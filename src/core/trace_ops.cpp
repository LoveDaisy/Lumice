#include "core/trace_ops.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <memory>
#include <type_traits>
#include <variant>

#include "config/component_table.hpp"
#include "core/filter_spec.hpp"
#include "core/lat_lut.hpp"
#include "core/optics.hpp"
#include "core/sample_transform.hpp"
#include "core/shared/lat_path_selection.hpp"
#include "core/shared/pcg_shared.h"
#include "core/shared/sun_entry_shared.h"
#include "util/fatal.hpp"

namespace lumice {

/**
 * @brief Sample on crystal & init origin (p, from_face_, to_face_) of rays.
 *        NOTE: direction of rays should be given.
 */
namespace detail {

// Single source of truth for "how many fan sub-triangles does a face with
// this many corners contribute" — shared by CountEntrySubTris (sizing) and
// BuildEntrySubTris (filling) so the two can never disagree on which faces
// are skipped.
static constexpr int SubTriCountForFace(int vtx_cnt) {
  return vtx_cnt >= 3 ? vtx_cnt - 2 : 0;
}

size_t CountEntrySubTris(const CrystalGeom& cf) {
  size_t cnt = 0;
  for (int slot = 0; slot < cf.face_cnt; slot++) {
    if (cf.face_present[slot]) {
      cnt += static_cast<size_t>(SubTriCountForFace(cf.face_vtx_cnt[slot]));
    }
  }
  return cnt;
}

// Fan (0, k, k+1) for k = 1..vtx_cnt-2, matching BuildMeshFromCfGeom and the
// T1 analytic oracle (test/support/incidence_sampling_oracle.hpp): raw
// winding normal from the triangle's own corners (no outward reorientation),
// area from the same cross product. The compact present-face id is assigned
// by iterating slots in ascending order and skipping absent ones — the same
// rule PopulateFromCfGeom uses to number poly_face_n_/poly_face_fn_, so
// to_face_ indexes them correctly. This is the single fan/winding
// implementation shared by all three entry-sampler consumers — CPU
// InitRay_p_fid plus the Metal and CUDA host upload paths, which call
// BuildEntrySubTris directly to build their device entry-sampler triangle SoA
// (they do NOT re-implement the convention per backend). It stays distinct from
// BuildMeshFromCfGeom (crystal.cpp) because the two serve different output
// shapes — a persistent triangle Mesh vs. this one-shot fan table; if a future
// consumer needs the same convention in yet another shape, extracting a shared
// helper with BuildMeshFromCfGeom should be reconsidered.
void BuildEntrySubTris(const CrystalGeom& cf, EntrySubTri* out) {
  size_t t = 0;
  IdType present_id = 0;
  for (int slot = 0; slot < cf.face_cnt; slot++) {
    if (!cf.face_present[slot]) {
      continue;
    }
    const IdType face_id = present_id++;
    const int vtx_cnt = cf.face_vtx_cnt[slot];
    if (SubTriCountForFace(vtx_cnt) == 0) {
      // Degenerate/collapsed face: contributes no sub-triangle and thus no
      // selection weight — the zero-weight discard convention, no new mechanism.
      continue;
    }
    const float* base = cf.face_vtx + static_cast<size_t>(slot) * kCrystalGeomMaxVtxPerFace * 3;
    for (int k = 1; k + 1 < vtx_cnt; k++) {
      EntrySubTri& st = out[t++];
      std::memcpy(st.v + 0, base + 0, 3 * sizeof(float));
      std::memcpy(st.v + 3, base + k * 3, 3 * sizeof(float));
      std::memcpy(st.v + 6, base + (k + 1) * 3, 3 * sizeof(float));
      float e1[3]{ st.v[3] - st.v[0], st.v[4] - st.v[1], st.v[5] - st.v[2] };
      float e2[3]{ st.v[6] - st.v[0], st.v[7] - st.v[1], st.v[8] - st.v[2] };
      Cross3(e1, e2, st.n);
      const float raw_len = Norm3(st.n);
      st.area = raw_len / 2.0f;
      if (raw_len > 0.0f) {
        // Guard the division, not a fuzzy closeness check: this is the exact
        // singular case (zero-length cross product from collapsed/collinear
        // corners within an otherwise-valid vtx_cnt>=3 face), not a tolerance
        // band — any positive raw_len normalizes safely regardless of scale.
        st.n[0] /= raw_len;
        st.n[1] /= raw_len;
        st.n[2] /= raw_len;
      } else {
        st.n[0] = st.n[1] = st.n[2] = 0.0f;
      }
      st.face_id = face_id;
    }
  }
}

bool RestrictEntryAreas(const Crystal& crystal, const FilterSpec* filter, EntrySubTri* triangles, size_t count) {
  if (!filter) {
    return false;
  }
  const auto labels = filter->EntryFaces();
  if (!labels || labels->empty()) {
    return false;
  }
  bool admitted = false, excluded = false;
  float total = 0;
  for (size_t i = 0; i < count; ++i) {
    const auto& triangle = triangles[i];
    if (!std::isfinite(triangle.area) || triangle.area < 0) {
      return false;
    }
    total += triangle.area;
    if (triangle.area == 0) {
      continue;
    }
    const bool in = std::binary_search(labels->begin(), labels->end(), crystal.GetFn(triangle.face_id));
    admitted = admitted || in;
    excluded = excluded || !in;
  }
  if (!admitted || !excluded || !std::isfinite(total) || total <= 0) {
    return false;
  }
  for (size_t i = 0; i < count; ++i) {
    auto& triangle = triangles[i];
    if (!std::binary_search(labels->begin(), labels->end(), crystal.GetFn(triangle.face_id))) {
      triangle.area = -triangle.area;
    }
  }
  // A proper subset always has an excluded positive-area triangle. Put it
  // first as the O(1) proposal tag; polygon ids travel with each triangle.
  const auto first_excluded =
      std::find_if(triangles, triangles + count, [](const auto& triangle) { return triangle.area < 0; });
  std::iter_swap(triangles, first_excluded);
  return true;
}

}  // namespace detail

void InitRay_p_fid(const Crystal& curr_crystal, RayBuffer* ray_buf_ptr, const FilterSpec* entry_filter) {
  if (!ray_buf_ptr) {
    return;
  }

  RayBuffer& ray_buf = *ray_buf_ptr;
  // p & to_face_: sample directly on the closed-form polygon geometry
  // (cf_geom_), not the triangle Mesh. Expand present faces into a flat fan
  // sub-triangle table ONCE per call, then do a single area-weighted
  // RandomSample per ray over that table — the per-ray FLOP count matches the
  // old triangle sampler (same sub-triangles), but the geometry now comes from
  // cf_geom_ corners and each sub-triangle carries its own compact present-face
  // id, so to_face_ is read directly (no PolygonFaceOfTri reverse lookup).
  const CrystalGeom& cf = curr_crystal.CfGeom();
  const size_t subtri_cnt = detail::CountEntrySubTris(cf);

  if (subtri_cnt == 0) {
    // No present face with >=3 corners (empty/degenerate crystal — only the
    // Mesh(0,0) reject path reaches here in production). Zero every ray's weight
    // so it contributes nothing downstream; HitSurface also guards kInvalidId.
    for (auto& r : ray_buf) {
      r.from_face_ = kInvalidId;
      r.to_face_ = kInvalidId;
      r.w_ = 0.0f;
    }
    return;
  }

  // Sub-triangle table + per-ray projected-weight buffer, both built once.
  // Worst case is 20 faces * 30 fan-tris = 600, well past the stack size, so
  // fall back to the heap (same stack+heap pattern the old sampler used).
  constexpr size_t kMaxSubTris = 64;
  detail::EntrySubTri subtri_buf[kMaxSubTris];
  float proj_prob_buf[kMaxSubTris];
  std::unique_ptr<detail::EntrySubTri[]> subtri_heap;
  std::unique_ptr<float[]> proj_prob_heap;
  detail::EntrySubTri* subtri = subtri_buf;
  float* proj_prob = proj_prob_buf;
  if (subtri_cnt > kMaxSubTris) {
    subtri_heap = std::make_unique<detail::EntrySubTri[]>(subtri_cnt);
    proj_prob_heap = std::make_unique<float[]>(subtri_cnt);
    subtri = subtri_heap.get();
    proj_prob = proj_prob_heap.get();
  }
  detail::BuildEntrySubTris(cf, subtri);

  if (detail::RestrictEntryAreas(curr_crystal, entry_filter, subtri, subtri_cnt)) {
    float area_stack[kMaxSubTris];
    std::unique_ptr<float[]> area_heap;
    float* areas = area_stack;
    if (subtri_cnt > kMaxSubTris) {
      area_heap = std::make_unique<float[]>(subtri_cnt);
      areas = area_heap.get();
    }
    for (size_t i = 0; i < subtri_cnt; ++i) {
      areas[i] = subtri[i].area;
    }
    const auto measure = sun_entry::Prepare(areas, 0u, static_cast<uint32_t>(subtri_cnt));
    auto& random = RandomNumberGenerator::GetInstance();
    sun_entry::Bits bits{};
    bool first = true;
    for (auto& ray : ray_buf) {
      // Reserve the stock categorical slot on every root. Refinement uses its
      // own batch-local stream; the native two point draws retain their slots.
      const uint32_t seed = random.GetRawBits();
      if (first) {
        bits = sun_entry::MakeBits(seed ^ 0x4cf5ad43u);
        first = false;
      }
      const auto selected = measure.total_mass ?
                                sun_entry::ChooseFromWord(seed, areas, 0u, static_cast<uint32_t>(subtri_cnt), measure) :
                                sun_entry::Choose(bits, areas, 0u, static_cast<uint32_t>(subtri_cnt), measure);
      SampleTrianglePoint(subtri[selected].v, ray.p_);
      ray.w_ *= sun_entry::Weight(ray.d_, subtri[selected].n, measure);
      ray.from_face_ = kInvalidId;
      ray.to_face_ = ray.w_ == 0 ? kInvalidId : subtri[selected].face_id;
    }
    return;
  }

  // Projected-area entry weight. A ray born with a fixed weight hits orientation
  // o of shape g with probability proportional to p(o)·p(g)·A(o,g,d), where A is
  // the crystal's area projected along d — and A is exactly Σ proj_prob below,
  // already computed per ray for the face selection. Multiplying each ray's
  // weight by A / (S/2) supplies that missing marginal factor. S/2 bounds A for
  // every convex body in every direction (divergence theorem: the lit and the
  // unlit sides project to the same A, and together they are at most S), so the
  // factor never exceeds 1 and needs no per-family calibration; S is summed per
  // call, i.e. per sampled shape, which is what makes the g factor come out
  // right without a separate allocation mechanism.
  //
  // This is the conditional expectation of keeping the ray with probability
  // A / (S/2) and discarding it otherwise: the same expectation at every pixel,
  // no higher variance, and every ray dealt to this entry is traced — which is
  // what keeps GPU lanes from idling on rejected rays. It multiplies w_ in
  // place, so it relies on w_ already holding the ray's birth weight
  // (InitRay_d_w_previdx on the first layer, the carried-in weight on later
  // ones); both callers set it before calling here.
  float s_total = 0.0f;
  for (size_t j = 0; j < subtri_cnt; j++) {
    s_total += subtri[j].area;
  }
  for (auto& r : ray_buf) {
    const auto* d = r.d_;
    float proj_sum = 0.0f;
    for (size_t j = 0; j < subtri_cnt; j++) {
      proj_prob[j] = std::max(-Dot3(d, subtri[j].n) * subtri[j].area, 0.0f);
      proj_sum += proj_prob[j];
    }
    // Same formula the Metal / CUDA entry kernels call (single source).
    r.w_ *= lm_pcg::entry_weight(proj_sum, s_total);
    int tri_id = 0;
    RandomSample(static_cast<int>(subtri_cnt), proj_prob, &tri_id);
    SampleTrianglePoint(subtri[tri_id].v, r.p_);
    // Initial entry segment: no source face, hit face = the sampled sub-tri's
    // polygon face (compact present id, read directly — no reverse lookup).
    r.from_face_ = kInvalidId;
    r.to_face_ = subtri[tri_id].face_id;
  }
}

static void SampleRayDir(const SunParam& p, float* d, size_t num, size_t step) {
  SampleSphCapPoint(p.azimuth_ + 180.0f, -p.altitude_, p.diameter_ / 2.0f, d, num, step);
}

/**
 * @brief Set initial value of d & w (direction and intensity) for rays.
 */
void InitRay_d_w_previdx(const SunParam& light_param, const WlParam& wl_param, size_t ray_num,  // input
                         RayBuffer* ray_buf_ptr,                                                // output
                         float weight_correction) {                                             // input
  if (!ray_buf_ptr) {
    return;
  }
  const auto& ray_buf = *ray_buf_ptr;

  // w, prev_ray_idx: set init weight & previous ray index. The allocation
  // correction is folded in at birth — the one moment every ray of this entry
  // passes through — so nothing downstream needs to know which entry dealt it.
  const float init_weight = wl_param.weight_ * weight_correction;
  for (auto& r : ray_buf) {
    r.w_ = init_weight;
    r.prev_ray_idx_ = kInfSize;
  }

  // d: sample direction
  SampleRayDir(light_param, ray_buf[0].d_, ray_num, sizeof(RaySeg));

  // Then rotate
  for (auto& r : ray_buf) {
    r.crystal_rot_.ApplyInverse(r.d_);
  }
}


Rotation BuildCrystalRotation(float azimuth_rad, float latitude_rad, float roll_rad) {
  static constexpr float kEy[3] = { 0, 1, 0 };
  static constexpr float kEz[3] = { 0, 0, 1 };
  // Chain reads inner-to-outer (Rotation::Chain left-multiplies):
  //   inner Rz(roll) -> middle Ry(latitude - pi/2) = Ry(-zenith) -> outer Rz(azimuth - pi).
  // Resulting matrix: R = Rz(azimuth - pi) * Ry(-zenith) * Rz(roll).
  const auto angles = PoseEulerFactors(azimuth_rad, latitude_rad, roll_rad);
  return Rotation(kEz, angles[0]).Chain(kEy, angles[1]).Chain(kEz, angles[2]);
}


void InitRay_rot(RandomNumberGenerator& rng, const AxisDistribution& crystal_axis,  // input
                 RayBuffer buffer_data[2]) {                                        // output
  float lon_lat_roll[3]{};
  // Resolve the shared latitude LUT ONCE per crystal-batch: crystal_axis is
  // constant across this buffer, so a per-ray cache lookup (the old CachedLatLut)
  // is wasteful, and — worse — pulling the shared build-once cache on every ray
  // would serialize all worker threads on its mutex. Resolve here, pass the
  // pointer into the per-ray sampler (one lookup per batch). Only the LUT-routed families
  // need it; full-sphere / legacy-gauss / no-random take their own sampler
  // branch and ignore a nullptr.
  const bool full_sphere = crystal_axis.IsFullSphereUniform();
  const LatLut* lat_lut = nullptr;
  if (!full_sphere && lat_path::SelectLatPath(crystal_axis).kind == lat_path::LatPathKind::kLutInverseCdf) {
    lat_lut = GetSharedLatLut(crystal_axis.latitude_dist);
  }
  for (auto& r : buffer_data[0]) {
    if (!full_sphere) {
      RandomSampler::SampleSphericalPointsSph(crystal_axis, lon_lat_roll, 1, lat_lut);
    } else {
      // Randomly sample on sphere (with asin(u) Jacobian correction); roll sampled separately below.
      RandomSampler::SampleSphericalPointsSph(lon_lat_roll);
      lon_lat_roll[2] = rng.Get(crystal_axis.roll_dist) * math::kDegreeToRad;
    }
    r.crystal_rot_ = BuildCrystalRotation(lon_lat_roll[0], lon_lat_roll[1], lon_lat_roll[2]);
  }
}


void InitRay_other_info(const Crystal& curr_crystal, size_t curr_crystal_id, size_t all_data_idx,  // input
                        RayBuffer buffer_data[2]) {                                                // output
  for (size_t i = 0; i < buffer_data[0].size_; i++) {
    auto& r = buffer_data[0][i];
    r.crystal_idx_ = curr_crystal_id;
    r.crystal_config_id_ = curr_crystal.config_id_;
    r.root_ray_idx_ = all_data_idx++;
    buffer_data[0].RecorderClear(i);
    buffer_data[0].RecorderAppend(i, curr_crystal.GetFn(r.to_face_));
  }
}


// NOLINTNEXTLINE(readability-function-size)
void InitRayFirstMs(RandomNumberGenerator& rng, const SunParam& light_param, const WlParam& wl_param,
                    size_t curr_ray_num,                                                                        // input
                    const Crystal& curr_crystal, size_t curr_crystal_id, const AxisDistribution& crystal_axis,  // input
                    RayBuffer buffer_data[2], SegmentHistory all_data,          // output
                    float weight_correction, const FilterSpec* entry_filter) {  // input
  buffer_data[0].size_ = curr_ray_num;

  // 1.0 init crystal_rot
  InitRay_rot(rng, crystal_axis, buffer_data);

  // 1.1 init d & w & (prev_ray_idx)
  InitRay_d_w_previdx(light_param, wl_param, curr_ray_num, buffer_data + 0, weight_correction);

  // 1.2 init p & fid
  InitRay_p_fid(curr_crystal, buffer_data + 0, entry_filter);

  // 1.3 init crystal_id, root_ray_idx, rp, state
  InitRay_other_info(curr_crystal, curr_crystal_id, all_data.Size(), buffer_data);

  // 1.4 First-MS reset of the per-ray component mask (first-layer initialization). The mask is
  // the only cross-MS-layer per-ray state added since removal of
  // is_prior_filter_failed_/anchor lane. Reset MUST happen here and NOT inside
  // InitRay_other_info: the latter is shared with InitRayOtherMs, and zeroing
  // the mask on subsequent layers would break the "first-layer reset, then OR
  // forward" semantics that T2/T3 rely on.
  for (size_t i = 0; i < buffer_data[0].size_; i++) {
    buffer_data[0].SetComponent(i, 0);
  }
  // 1.5 First-MS reset of the per-ray chain id to the root (raypath-analysis
  // foundation): same reasoning as the mask above — the column only exists in
  // analysis mode, and it must NOT be reset on later layers (InitRayOtherMs
  // carries it in through the batch EmplaceBack), because the value carried
  // in IS the parent the next intern hangs off.
  if (buffer_data[0].HasChainIds()) {
    for (size_t i = 0; i < buffer_data[0].size_; i++) {
      buffer_data[0].SetChainId(i, ChainIdInterningTable::kRootChainId);
    }
  }

  all_data.EmplaceBack(buffer_data[0]);
}


void InitRayOtherMs(RandomNumberGenerator& rng, const RayBuffer init_data[2], size_t curr_ray_num,              // input
                    const Crystal& curr_crystal, size_t curr_crystal_id, const AxisDistribution& crystal_axis,  // input
                    RayBuffer buffer_data[2], SegmentHistory all_data, size_t& init_ray_offset,  // output
                    float weight_correction, const FilterSpec* entry_filter) {                   // input
  buffer_data[0].size_ = 0;

  // 1.0 copy previous rays.
  buffer_data[0].EmplaceBack(init_data[0], init_ray_offset, curr_ray_num);
  init_ray_offset += curr_ray_num;
  // 1.0.1 this layer's allocation correction on the carried-in weight. Right
  // after the copy and before anything reads w_: the multiply is an identity
  // at 1.0f (every proportional layer), so the RNG order and every other field
  // are untouched either way.
  if (weight_correction != 1.0f) {
    for (auto& r : buffer_data[0]) {
      r.w_ *= weight_correction;
    }
  }

  // 1.1 init crystal_rot
  InitRay_rot(rng, crystal_axis, buffer_data);
  // Then rotate d
  for (auto& r : buffer_data[0]) {
    r.crystal_rot_.ApplyInverse(r.d_);
  }

  // 1.2 init p & fid
  InitRay_p_fid(curr_crystal, buffer_data + 0, entry_filter);

  // 1.3 init crystal_id, crystal_config_id, root_ray_idx, rp, state
  InitRay_other_info(curr_crystal, curr_crystal_id, all_data.Size(), buffer_data);

  // 1.4 reset is_continue_ (pool-reuse guard: init_data carries is_continue_=true
  // from CollectData; must reset before entering the new MS layer's hit loop)
  // See doc/raypath/raypath-rayseg-architecture.md §3 "Reset Points Summary".
  for (auto& r : buffer_data[0]) {
    r.is_continue_ = false;
  }

  all_data.EmplaceBack(buffer_data[0]);
}


// Every drawn instance carries the symmetry of the ENSEMBLE it was drawn from, not of its own
// values: filters and chain ids reduce raypaths across the whole ensemble, and a randomized shape is
// almost never symmetric draw by draw even when the ensemble is (i.i.d. face distances). For a
// deterministic param both derivations agree, so this only changes randomized shapes.
struct CrystalMaker {
  RandomNumberGenerator& rng_;

  Crystal operator()(const PrismCrystalParam& p) {
    float dist[6]{};
    const float h = SamplePrismShapeScalars(rng_, p, dist);
    return Crystal::CreatePrism(h, dist, DeriveGeometricSymmetry(p));
  }

  Crystal operator()(const PyramidCrystalParam& p) {
    float h1 = 0.f;
    float h2 = 0.f;
    float h3 = 0.f;
    float dist[6]{};
    SamplePyramidShapeScalars(rng_, p, h1, h2, h3, dist);
    return Crystal::CreatePyramid(p.wedge_angle_u_, p.wedge_angle_l_, h1, h2, h3, dist, DeriveGeometricSymmetry(p));
  }
};


Crystal MakeCrystal(RandomNumberGenerator& rng, const CrystalParam& param) {
  return std::visit(CrystalMaker{ rng }, param);
}


bool IsDeterministic(const CrystalParam& param) {
  // sync_group_ deliberately plays no part here: the predicate asks whether the
  // RNG is consumed at all, and a group whose members are all kNoRandom consumes
  // nothing either way. Verified, not overlooked.
  auto all_no_random = [](const Distribution* d, size_t n) {
    return !std::any_of(d, d + n, [](const auto& x) { return x.type != DistributionType::kNoRandom; });
  };
  return std::visit(
      [&](const auto& p) {
        if constexpr (std::is_same_v<std::decay_t<decltype(p)>, PrismCrystalParam>) {
          return p.h_.type == DistributionType::kNoRandom && all_no_random(p.d_, 6);
        } else {
          return p.h_prs_.type == DistributionType::kNoRandom &&  //
                 p.h_pyr_u_.type == DistributionType::kNoRandom && p.h_pyr_l_.type == DistributionType::kNoRandom &&
                 all_no_random(p.d_, 6);
        }
      },
      param);
}

size_t DeterministicCrystalCount(const SceneConfig& config) {
  size_t n = 0;
  for (const auto& ms : config.ms_) {
    for (const auto& setting : ms.setting_) {
      if (IsDeterministic(setting.crystal_.param_)) {
        n++;
      }
    }
    if (config.light_source_.lamp_) {
      break;
    }
  }
  return n;
}

size_t DeterministicOrientationCount(const SceneConfig& config) {
  size_t n = 0;
  for (const auto& ms : config.ms_) {
    for (const auto& setting : ms.setting_) {
      if (setting.crystal_.axis_.IsAxisDeterministic()) {
        n++;
      }
    }
    if (config.light_source_.lamp_) {
      break;
    }
  }
  return n;
}


size_t ComputeAllDataCapacity(const SceneConfig& config, size_t ray_num) {
  // Calculate total rays (expected value) used in the whole simulation.
  // total = n * (2 * k + 1) * (1 + k * p1 + k^2 * p1 * p2 + k^3 * p1 * p2 * p3 + ...)
  // where k = max_hits
  size_t total_ray_num = ray_num * (2 * config.max_hits_ + 1);
  if (config.light_source_.lamp_) {
    return total_ray_num;  // Single-scattering storage cannot depend on untraced continuation layers.
  }
  float x = 1;
  float y = 1;
  float x_max = 1;
  float y_max = 1;
  for (size_t i = 0; i + 1 < config.ms_.size(); i++) {
    y *= config.max_hits_ * config.ms_[i].prob_;
    x += y;
    y_max *= config.max_hits_;
    x_max += y_max;
  }
  return static_cast<size_t>(total_ray_num * std::min(x * 1.5f, x_max));
}


RayBuffer AllocateAllData(const SceneConfig& config, size_t ray_num) {
  return RayBuffer(ComputeAllDataCapacity(config, ray_num));
}


// Single owner of the hit-loop buffer-pair capacity contract.
//
// The pair is a producer/consumer ping-pong: buffer_data[0] holds the rays that
// enter a hit, buffer_data[1] receives their two-child fan-out (reflect +
// refract), and CollectData feeds the surviving children back into
// buffer_data[0] for the next hit. So the sizes are NOT independent —
// buffer_data[1] must be able to absorb 2x whatever buffer_data[0] can hold.
//
// Until this function existed both were reset to `ray_num * 2` at the call
// site, which sized buffer_data[1] for the NOMINAL fan-out (`curr_ray_num` is
// capped by geom_clock_, so `2 * curr_ray_num <= 2 * ray_num` fits exactly) and
// left ZERO margin. The nominal case rests on an assumption nothing enforces:
// that each parent yields at most one "normal" child (the reflected one stays
// inside, the refracted one exits). A single ray violating it — a grazing /
// near-edge hit whose refracted child still finds a next face — pushed
// buffer_data[0].size_ to curr_ray_num + 1, and the next hit's fan-out then
// wrote 2 slots past the end of buffer_data[1]'s rays_/recorders_/components_
// arrays. Measured: LUMICE_DISPATCH_RAY_NUM=32 on an ms-1 scene reached
// batch=33 with both capacities at 64, corrupting the adjacent heap and
// surfacing much later as a wild RaypathRecorder::overflow_idx_ in
// DupOverflowSlot. The crash was dispatch-size-dependent for exactly this
// reason: curr_ray_num = min(geom_clock_, ...) = min(32, ray_num), so only
// ray_num <= 32 hit the zero-margin regime; larger batches got
// 2 * ray_num - 64 slots of accidental slack and survived.
//
// The bound below closes that: RayBuffer::EmplaceBack's `size_ + 1 < capacity_`
// guard caps buffer_data[0].size_ at capacity_ - 1, so a fan-out needs at most
// 2 * capacity_ - 2 slots, which twice buffer_data[0]'s capacity covers with two
// slots to spare. The relationship holds regardless of how many extra normal
// children a hit produces, and no ray is dropped to achieve it.
//
// Both the default CPU workers and CpuTraceBackend call this helper, so their
// workspace pairs share the same capacity bound.
void ResetHitLoopBuffers(RayBuffer buffer_data[2], size_t ray_num, bool chain_id_enabled) {
  buffer_data[0].Reset(ray_num * 2, chain_id_enabled);
  // Read the capacity back rather than recomputing `ray_num * 2`: Reset is
  // grow-never-shrink, so a buffer recycled from a larger batch keeps the
  // larger capacity, and the invariant must hold against the capacity that
  // actually bounds buffer_data[0].size_.
  buffer_data[1].Reset(buffer_data[0].capacity_ * 2, chain_id_enabled);
}


void TraceRayBasicInfo(const Crystal& curr_crystal, float refractive_index, size_t curr_ray_num,
                       RayBuffer* buffer_data) {
  // Release-judgable fan-out capacity gate, at the single owner of the fan-out.
  // Everything below writes indices [0, curr_ray_num * 2) of buffer_data[1]
  // through raw strided views (HitSurface / Propagate) and RecorderFanOut,
  // none of which bounds-check in Release. ResetHitLoopBuffers makes this
  // unreachable; the gate is what keeps a future regression in the sizing
  // contract from degrading back into silent heap corruption diagnosed three
  // frames away from its cause.
  if (curr_ray_num * 2 > buffer_data[1].capacity_) {
    FatalAbort(
        "TraceRayBasicInfo: fan-out of %zu rays needs %zu slots but buffer_data[1] holds %zu "
        "(buffer_data[0] capacity_=%zu size_=%zu). The hit-loop buffer-pair capacity contract "
        "(see ResetHitLoopBuffers) was violated.",
        curr_ray_num, curr_ray_num * 2, buffer_data[1].capacity_, buffer_data[0].capacity_, buffer_data[0].size_);
  }

  // 1 HitSurface.
  {
    float_bf_t d_in{ buffer_data[0][0].d_, sizeof(RaySeg) };
    float_bf_t w_in{ &buffer_data[0][0].w_, sizeof(RaySeg) };
    id_bf_t to_face_in{ &buffer_data[0][0].to_face_, sizeof(RaySeg) };
    float_bf_t d_out{ buffer_data[1][0].d_, sizeof(RaySeg) };
    float_bf_t w_out{ &buffer_data[1][0].w_, sizeof(RaySeg) };
    HitSurface(curr_crystal, refractive_index, curr_ray_num,  // Input
               d_in, w_in, to_face_in,                        // Input, d, w, to_face
               d_out, w_out);                                 // Output, d, w
  }

  // 2 Propagate.
  // Source-face guard reuses the input segment's to_face_ as the next segment's
  // from_face_ (the face the ray just hit). step=2 is shared by reflect+refract
  // (both children have the same source face).
  {
    float_bf_t d_in{ buffer_data[1][0].d_, sizeof(RaySeg) };
    float_bf_t w_in{ &buffer_data[1][0].w_, sizeof(RaySeg) };
    float_bf_t p_in{ buffer_data[0][0].p_, sizeof(RaySeg) };
    id_bf_t from_face_in{ &buffer_data[0][0].to_face_, sizeof(RaySeg) };
    float_bf_t p_out{ buffer_data[1][0].p_, sizeof(RaySeg) };
    id_bf_t to_face_out{ &buffer_data[1][0].to_face_, sizeof(RaySeg) };
    Propagate(curr_crystal, curr_ray_num * 2, 2,  // Input
              d_in, p_in, w_in,                   // Input, d, w, p(1/2)
              from_face_in,                       // Source face ids (step=2, shared by reflect+refract pair)
              p_out, to_face_out);                // Output, p, to_face
  }

  for (size_t i = 0; i < curr_ray_num; i++) {
    // Fan-out hot path (#247.4 Round 2): RecorderFanOut routes the trivial-POD
    // copy in-place (recorders_ memcpy ×2) and only takes the arena dup branch
    // for overflow rays — cold under bench(max_hits=8).
    buffer_data[1].RecorderFanOut(buffer_data[0], i, i * 2 + 0, i * 2 + 1);
    // Component hand-off: mirror the recorder fan-out for the per-ray component mask.
    // Both child segments inherit the parent's mask verbatim (T2/T3 OR-produce
    // bits later; this fan-out keeps the mask propagating through the hit
    // loop). Currently a no-op semantically (all masks are 0 in T1), but wiring
    // it now means T2 doesn't have to touch simulator.cpp fan-out code.
    buffer_data[1].ComponentFanOut(buffer_data[0], i, i * 2 + 0, i * 2 + 1);
    // Raypath-analysis foundation: the chain id carried into this layer fans
    // out to both children unchanged (it only changes at the layer boundary).
    // No-op unless the column is allocated, i.e. outside analysis mode.
    buffer_data[1].ChainIdFanOut(buffer_data[0], i, i * 2 + 0, i * 2 + 1);
    // Each child segment's from_face_ = parent's to_face_ (the face just hit).
    buffer_data[1][i * 2 + 0].from_face_ = buffer_data[0][i].to_face_;
    buffer_data[1][i * 2 + 1].from_face_ = buffer_data[0][i].to_face_;
    buffer_data[1][i * 2 + 0].crystal_idx_ = buffer_data[0][i].crystal_idx_;
    buffer_data[1][i * 2 + 1].crystal_idx_ = buffer_data[0][i].crystal_idx_;
    buffer_data[1][i * 2 + 0].crystal_config_id_ = buffer_data[0][i].crystal_config_id_;
    buffer_data[1][i * 2 + 1].crystal_config_id_ = buffer_data[0][i].crystal_config_id_;
    buffer_data[1][i * 2 + 0].crystal_rot_ = buffer_data[0][i].crystal_rot_;
    buffer_data[1][i * 2 + 1].crystal_rot_ = buffer_data[0][i].crystal_rot_;
    buffer_data[1][i * 2 + 0].root_ray_idx_ = buffer_data[0][i].root_ray_idx_;
    buffer_data[1][i * 2 + 1].root_ray_idx_ = buffer_data[0][i].root_ray_idx_;
  }

  buffer_data[0].size_ = 0;
  buffer_data[1].size_ = curr_ray_num * 2;
}


void FillRayOtherInfo(const Crystal& curr_crystal, RayBuffer buffer_data[2]) {
  for (size_t j = 0; j < buffer_data[1].size_; j++) {
    auto& r = buffer_data[1][j];
    if (r.to_face_ != kInvalidId) {
      buffer_data[1].RecorderAppend(j, curr_crystal.GetFn(r.to_face_));
    }
  }
}


// Design A filter semantics: filter-fail = ray terminates (not outgoing, not continue).
// See doc/raypath/raypath-rayseg-architecture.md §3 for the segment state-machine transition rules.
//
// Multi-group implementation (per-symmetry groups): `color_groups`
// carries one entry per distinct color-predicate symmetry value at this
// placement. Physical filter check + prob roll still happen exactly once per
// ray (outside the group loop) so RNG order is invariant to color-config
// changes. Each group contributes its matched summand bits into the ray's
// mask via OR; distinct groups are additive.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void CollectData(RandomNumberGenerator& rng, const MsInfo& ms_info, const FilterSpec* spec,  // input
                 RayBuffer* buffer_data, RayBuffer* init_data,                               // output
                 const std::vector<ColorSpecGroup>* color_groups) {                          // input
  // Raypath-analysis foundation: whether the per-ray chain id rides along
  // with the mask on the two explicit hand-offs below. Hoisted: a per-buffer
  // constant, and the disabled path must not pay a per-ray branch.
  const bool carry_chain_ids = buffer_data[1].HasChainIds();
  for (size_t idx = 0; idx < buffer_data[1].size_; idx++) {
    auto& r = buffer_data[1][idx];
    const auto& rec = buffer_data[1].RecorderAt(idx);
    // Explicit reset: guard against stale bool from pool-reused buffer slots.
    r.is_continue_ = false;

    if (r.w_ < 0) {
      // 0. Total reflection — rotate to world space.
      r.crystal_rot_.Apply(r.d_);
      r.crystal_rot_.Apply(r.p_);
    } else if (r.to_face_ == kInvalidId) {
      // 1. Outgoing candidates. Rotate to world space first so filter operates in world coordinates.
      r.crystal_rot_.Apply(r.d_);
      r.crystal_rot_.Apply(r.p_);

      // Design 2: gate decision is pure `spec->Check()` (physical filter);
      // color predicates are a SEPARATE `color_spec->MatchSummandMask()` pass
      // evaluated only AFTER the physical filter admits the ray. The two
      // predicates are decoupled — physical filter decides survival, color
      // spec decides tagging (never touches `w_` / `is_continue_`).
      const uint8_t* arena = buffer_data[1].OverflowArena();
      bool filter_pass = (spec == nullptr) ? true : spec->Check(r, rec, arena);
      if (filter_pass) {
        // Non-destructive color pass: for each symmetry-group color spec,
        // evaluate its per-summand mask and OR the mapped bits into the ray's
        // carried mask. Zero-cost when color_groups is null / empty (AC3).
        if (color_groups != nullptr && !color_groups->empty()) {
          uint64_t produced = 0;
          for (const auto& g : *color_groups) {
            if (g.spec == nullptr || g.bits == nullptr) {
              continue;
            }
            uint64_t summand_mask = 0;
            (void)g.spec->CheckSummandMask(r, rec, arena, &summand_mask);
            if (summand_mask == 0) {
              continue;
            }
            const std::vector<uint8_t>& cb = *g.bits;
            for (size_t k = 0; k < cb.size() && k < 64; k++) {
              if ((summand_mask & (1ull << k)) != 0) {
                uint8_t bit = cb[k];
                if (bit < ComponentTable::kMaxBits) {
                  produced |= (1ull << bit);
                }
              }
            }
          }
          if (produced != 0) {
            buffer_data[1].SetComponent(idx, buffer_data[1].ComponentAt(idx) | produced);
          }
        }
        if (rng.GetUniform() < ms_info.prob_) {
          // 1.1 filter-pass + prob-pass → continue to next MS level.
          r.is_continue_ = true;
        }
        // 1.2 filter-pass + prob-fail → emit outgoing (IsOutgoing() = true).
      } else {
        // 1.3 filter-fail → ray terminates. Reuse TIR sentinel (w_<0) so the ray
        // is excluded from IsOutgoing() and IsContinue(). Direction/position are
        // already in world space from the Apply() above, matching real-TIR layout.
        r.w_ = -1.0f;
      }
    }
    // 2. Normal rays (to_face_ != kInvalidId && w_ >= 0) stay in crystal-local coordinates.

    // Component hand-off: capture the source mask once. Single-ray EmplaceBack
    // deliberately does not touch components_ (its signature stays untouched
    // to avoid ripple-changing every caller); the mask hand-off is explicit
    // here so T2 has an obvious insertion point for the "OR in this layer's
    // hit bits" step and so pool-reused destination slots don't leak stale
    // values from earlier iterations.
    uint64_t src_component = buffer_data[1].ComponentAt(idx);
    // The chain id is handed over VERBATIM at both sites: within a layer it
    // never changes, and for a continuation the caller interns the child id
    // over the carried parent right after this pass (it needs the crystal and
    // the symmetry settings, which this function has no business knowing).
    const uint32_t src_chain_id = carry_chain_ids ? buffer_data[1].ChainIdAt(idx) : 0u;
    if (r.IsNormal()) {
      // rec comes from buffer_data[1]; pass it as arena_src so overflow slots
      // get duped into buffer_data[0]'s own arena (fix for max_hits>kInlineCap
      // null-deref: the 2-arg overload would copy overflow_idx_ pointing at the
      // wrong arena and crash the next RecorderFanOut).
      size_t dst_idx = buffer_data[0].size_;  // read before EmplaceBack mutates size_.
      buffer_data[0].EmplaceBack(r, rec, buffer_data[1]);
      // EmplaceBack loses one slot when size_+1==capacity_ — replay that guard
      // so we don't SetComponent past size_. size_ moved iff the ray was
      // actually appended.
      if (buffer_data[0].size_ > dst_idx) {
        buffer_data[0].SetComponent(dst_idx, src_component);
        if (carry_chain_ids) {
          buffer_data[0].SetChainId(dst_idx, src_chain_id);
        }
      }
    }
    if (r.IsContinue()) {
      size_t dst_idx = init_data[1].size_;
      init_data[1].EmplaceBack(r, rec, buffer_data[1]);
      if (init_data[1].size_ > dst_idx) {
        init_data[1].SetComponent(dst_idx, src_component);
        if (carry_chain_ids) {
          init_data[1].SetChainId(dst_idx, src_chain_id);
        }
      }
    }
  }
}

// Raypath-analysis foundation — see the declarations in trace_ops.hpp.
ChainIdLayerContext MakeChainIdLayerContext(ChainIdInterningTable& table, const Crystal& crystal, IdType crystal_id,
                                            const AxisDistribution& axis, uint8_t symmetry) {
  ChainIdLayerContext ctx;
  ctx.table = &table;
  ctx.crystal = &crystal;
  ctx.crystal_id = crystal_id;
  ctx.symmetry = symmetry;
  // Chain ids name physical classes, so this is the SymmetrySemantics::kPhysical regime (the same
  // one the server's read-time reduction uses): the P/B ensemble conditions here, and the crystal's
  // real shape through Crystal::ReduceRaypath's GeomSymmetry(). A filter on the same crystal is the
  // kLabel regime and does not share this derivation. Today the only production caller passes
  // kSymNone (server.cpp's analysis run records chains at their finest and reduces on read), so
  // the gating below is inert there; tests exercise the other bit sets.
  auto d_params = detail::DeriveDSymmetryParams(axis);
  ctx.d_applicable = d_params.d_applicable;
  ctx.sigma_a = d_params.sigma_a;
  const SymmetryGating gating = DeriveSymmetryGating(SymmetrySemantics::kPhysical, crystal.GeomSymmetry(), axis);
  ctx.p_retained = gating.p_retained;
  ctx.b_applicable = gating.b_applicable;
  return ctx;
}

uint32_t InternRayChainId(const ChainIdLayerContext& ctx, const RayBuffer& buf, size_t idx) {
  assert(ctx.table != nullptr && ctx.crystal != nullptr);
  const auto& rec = buf.RecorderAt(idx);
  const uint8_t* data = buf.RecorderDataPtr(idx);  // inline or arena, either way
  std::vector<IdType> segment(data, data + rec.size_);
  // Crystal::ReduceRaypath reduces under the crystal's real shape (the kPhysical regime; a filter
  // on this crystal reduces under the kLabel regime instead — see MakeChainIdLayerContext).
  segment = ctx.crystal->ReduceRaypath(segment, ctx.symmetry, ctx.sigma_a, ctx.d_applicable, ctx.p_retained,
                                       ctx.b_applicable);
  return ctx.table->Intern(buf.ChainIdAt(idx), ctx.crystal_id, std::move(segment));
}

// Two-parameter overload preserved so existing single-spec / single-bits-vector
// call sites (unit tests + any consumer that has not migrated to the multi-group
// path) keep compiling. Forwards to the multi-group implementation by wrapping
// the pair into a single-element ColorSpecGroup, or by passing null when the
// caller signalled "no color pass".
void CollectData(RandomNumberGenerator& rng, const MsInfo& ms_info, const FilterSpec* spec,  // input
                 RayBuffer* buffer_data, RayBuffer* init_data,                               // output
                 const FilterSpec* color_spec, const std::vector<uint8_t>* color_bits) {     // input
  if (color_spec == nullptr || color_bits == nullptr) {
    CollectData(rng, ms_info, spec, buffer_data, init_data, static_cast<const std::vector<ColorSpecGroup>*>(nullptr));
    return;
  }
  std::vector<ColorSpecGroup> groups{ { color_spec, color_bits } };
  CollectData(rng, ms_info, spec, buffer_data, init_data, &groups);
}


}  // namespace lumice
