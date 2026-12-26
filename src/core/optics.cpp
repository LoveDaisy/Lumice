#include "optics.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "core/math.hpp"
#include "core/shared/optics_shared.h"
#include "core/shared/traversal_shared.h"


namespace lumice {

float GetReflectRatio(float delta, float rr) {
  return lm_optics::GetReflectRatio(delta, rr);
}

void CrystalPlanes::Split(const float* d, float weight, IdType face, float index, float* reflected, float& reflection,
                          float* transmitted, float& transmission) const {
  assert(face < count);
  const float* normal = normals + face * 3;
  const float cosine = Dot3(d, normal);
  const float rr = cosine > 0 ? index : 1.0f / index;
  const float delta = (1.0f - rr * rr) / (cosine * cosine) + rr * rr;
  const bool tir = delta <= 0.0f;
  reflection = GetReflectRatio(std::max(delta, 0.0f), rr) * weight;
  transmission = tir ? -1 : weight - reflection;
  for (int j = 0; j < 3; ++j) {
    reflected[j] = d[j] - 2 * cosine * normal[j];
    transmitted[j] = tir ? reflected[j] : rr * d[j] - (rr - std::sqrt(delta)) * cosine * normal[j];
  }
}

void HitSurface(const Crystal& crystal, float n, size_t num,                             // input
                const float_bf_t d_in, const float_bf_t w_in, const id_bf_t to_face_in,  // input
                float_bf_t d_out, float_bf_t w_out) {                                    // output
  const CrystalPlanes planes(crystal);
  for (size_t i = 0; i < num; i++) {
    if (to_face_in[i] == kInvalidId) {
      // No valid hit face — zero both output weights (and leave directions unchanged).
      w_out[2 * i + 0] = 0.0f;
      w_out[2 * i + 1] = 0.0f;
      continue;
    }
    planes.Split(d_in.Ptr(i), w_in[i], to_face_in[i], n, d_out.Ptr(2 * i), w_out[2 * i], d_out.Ptr(2 * i + 1),
                 w_out[2 * i + 1]);
  }
}

namespace {
constexpr float kNoHit = 1e30f;

bool LeavesSource(const float* d, const float* normals, int source) {
  if (source < 0) {
    return false;
  }
  const auto* n = normals + 3 * source;
  return d[0] * n[0] + d[1] * n[1] + d[2] * n[2] > 0.0f;
}

// Strict comparison preserves polygon order at equal distances.
void ConsiderPlane(float t, int face, float& best, int& selected) {
  if (t < best) {
    best = t;
    selected = face;
  }
}

// Allow t near zero at a different face (TIR at an edge), never at the source.
IdType FinishSlab(bool outward, int source, int face, float t, float px, float py, float pz, float dx, float dy,
                  float dz, float* endpoint) {
  const float threshold = source >= 0 && face != source ? -math::kFloatEps : math::kFloatEps;
  if (!outward && face >= 0 && t > threshold) {
    endpoint[0] = px + t * dx;
    endpoint[1] = py + t * dy;
    endpoint[2] = pz + t * dz;
    return static_cast<IdType>(face);
  }
  endpoint[0] = px;
  endpoint[1] = py;
  endpoint[2] = pz;
  return kInvalidId;
}
}  // namespace

IdType CrystalPlanes::PropagateOne(const float* d, const float* p, IdType source, float* endpoint) const {
  const int src = source == kInvalidId ? -1 : source;
  const bool outward = LeavesSource(d, normals, src);
  float best = kNoHit;
  int selected = -1;
  if (!outward) {
    for (size_t i = 0; i < count; ++i) {
      const auto* n = normals + 3 * i;
      const float t = lm_traversal::SlabFaceT(d[0], d[1], d[2], p[0], p[1], p[2], n[0], n[1], n[2], distances[i]);
      ConsiderPlane(t, static_cast<int>(i), best, selected);
    }
  }
  return FinishSlab(outward, src, selected, best, p[0], p[1], p[2], d[0], d[1], d[2], endpoint);
}

constexpr size_t kMaxSlabRays = 128;
// Chunk boundary in Propagate() must be a multiple of the position-sharing
// stride (step=1 or step=2 in practice). Keeping kMaxSlabRays even guarantees
// `offset / step` stays integer-aligned across chunks.
static_assert(kMaxSlabRays % 2 == 0, "kMaxSlabRays must be even for step=2 chunk alignment");

// Per-polygon-face half-space interval method with face-outer/ray-inner SoA loop.
// NOLINTNEXTLINE(readability-function-size,readability-function-cognitive-complexity)
static void PropagateSlab(const Crystal& crystal, size_t num, size_t step, const float_bf_t d_in, const float_bf_t p_in,
                          const float_bf_t w_in, const id_bf_t from_face_in, float_bf_t p_out, id_bf_t to_face_out) {
  auto poly_cnt = crystal.PolygonFaceCount();
  const auto* pn = crystal.GetPolygonFaceNormal();
  const auto* pd = crystal.GetPolygonFaceDist();

  // Gather strided BufferWrapper data into contiguous SoA arrays
  alignas(64) float dx[kMaxSlabRays], dy[kMaxSlabRays], dz[kMaxSlabRays];
  alignas(64) float px[kMaxSlabRays], py[kMaxSlabRays], pz[kMaxSlabRays];
  alignas(64) float t_far[kMaxSlabRays];
  int far_face[kMaxSlabRays];
  int src_poly[kMaxSlabRays];
  size_t slot[kMaxSlabRays];

  // Compact only the slab scratch arrays. The caller still sees the original
  // sibling slots, including untouched negative-weight transmission slots.
  size_t count = 0;
  for (size_t i = 0; i < num; i++) {
    if (w_in[i] < 0) {
      continue;
    }
    const float* d = d_in.Ptr(i);
    const float* p = p_in.Ptr(i / step);
    const IdType source = from_face_in[i / step];
    const int src = source == kInvalidId ? -1 : source;
    if (LeavesSource(d, pn, src)) {
      to_face_out[i] = FinishSlab(true, src, -1, kNoHit, p[0], p[1], p[2], d[0], d[1], d[2], p_out.Ptr(i));
      continue;
    }
    slot[count] = i;
    src_poly[count] = src;
    dx[count] = d[0];
    dy[count] = d[1];
    dz[count] = d[2];
    px[count] = p[0];
    py[count] = p[1];
    pz[count] = p[2];
    t_far[count] = kNoHit;
    far_face[count] = -1;
    ++count;
  }

  // Face-outer, ray-inner: find minimum t among exit faces (denom > eps)
  //
  // CONVEXITY ASSUMPTION (latent — keep in mind before adding crystal types):
  // This "nearest plane the ray is exiting" next-face search is only correct for a
  // CONVEX crystal whose every polygon plane bounds a real (non-degenerate) face,
  // and its "min-t = exit face" invariant presupposes a ray that STARTS INSIDE the
  // crystal. Outward-going children exit at birth (denom_src > 0.0f in the
  // gather loop), before the scan. Feeding them to this search was the source of
  // phantom re-hits: a real birth point sits a few ulp INSIDE the source plane
  // (δ < 0), and a grazing outward denominator inflates t = |δ|/denom past the
  // +kFloatEps self-hit guard (a guard with the wrong dimensions — it compares a
  // length against 1e-5 while the failing quantity is the ~1 ulp residual), while
  // the convex half-space property hands positive t to other faces as well —
  // either way the child "hit" a plane it cannot reach, chains grew adjacent
  // duplicate faces (impossible inside a convex crystal), and the grazing re-hit
  // forced TIR back inside, producing non-physical exits (stray sky dots).
  // The convexity argument leans on two further invariants:
  //   (1) all configured crystals are convex (CreateConcavePyramidMesh exists in
  //       geo3d but is NOT wired to the config/Crystal factory; if a concave
  //       type is ever wired through here, outward rays CAN legitimately re-hit
  //       and the birth classification must be revisited along with this search);
  //   (2) no degenerate / zero-area plane leaks into the polygon-face set —
  //       ensured by the numerical-robustness rework (#133), which kills the
  //       fake-basal face at extreme wedge that previously made outward
  //       first-bounce reflections select a phantom plane (the B-ring bug).
  // (An earlier defensive `d·n_src > 0` outward-skip prototype (#132,
  // PropagateSlab) was not merged at the time; the birth classification that
  // now stands is its constructive landing, aligned with CUDA's semantics.)
  for (size_t fi = 0; fi < poly_cnt; fi++) {
    float nx = pn[fi * 3 + 0];
    float ny = pn[fi * 3 + 1];
    float nz = pn[fi * 3 + 2];
    float fd = pd[fi];

    // Per-face intersect via cross-backend single-source helper
    // (lm_traversal::SlabFaceT, see core/shared/traversal_shared.h). Non-
    // candidate faces (denom ≤ kSlabEps) return 1e30f and lose the `t < t_far[i]`
    // comparison because t_far[i] is initialised to 1e30f — equivalent to the
    // prior explicit `denom > kFloatEps` gate. SoA face-outer/ray-inner shape
    // preserved for the inner loop to remain vectorisable.
    for (size_t i = 0; i < count; i++) {
      float t = lm_traversal::SlabFaceT(dx[i], dy[i], dz[i], px[i], py[i], pz[i], nx, ny, nz, fd);
      ConsiderPlane(t, static_cast<int>(fi), t_far[i], far_face[i]);
    }
  }

  for (size_t i = 0; i < count; ++i) {
    to_face_out[slot[i]] = FinishSlab(false, src_poly[i], far_face[i], t_far[i], px[i], py[i], pz[i], dx[i], dy[i],
                                      dz[i], p_out.Ptr(slot[i]));
  }
}

// Polygon-only tracing dispatcher. Chunks the ray batch so each PropagateSlab
// invocation stays within its fixed-size scratch arrays (kMaxSlabRays).
// NOLINTNEXTLINE(readability-function-size)
void Propagate(const Crystal& crystal, size_t num, size_t step,                      // input
               const float_bf_t d_in, const float_bf_t p_in, const float_bf_t w_in,  // input, d, p, w
               const id_bf_t from_face_in,                                           // source polygon face ids
               float_bf_t p_out, id_bf_t to_face_out) {                              // output, p, to_face
  for (size_t offset = 0; offset < num; offset += kMaxSlabRays) {
    size_t chunk = std::min(num - offset, kMaxSlabRays);
    PropagateSlab(crystal, chunk, step,                                          //
                  float_bf_t(d_in.Ptr(offset), d_in.step_),                      //
                  float_bf_t(p_in.Ptr(offset / step), p_in.step_),               //
                  float_bf_t(w_in.Ptr(offset), w_in.step_),                      //
                  id_bf_t(from_face_in.Ptr(offset / step), from_face_in.step_),  //
                  float_bf_t(p_out.Ptr(offset), p_out.step_),                    //
                  id_bf_t(to_face_out.Ptr(offset), to_face_out.step_));
  }
}


double IceRefractiveIndex::Get(double wave_length) {
  /* Shellmeier's equation:
   *
   *   n^2 = 1 + B1 * lambda^2 / (lambda^2 - C1)
   *           + B2 * lambda^2 / (lambda^2 - C2)
   *   lambda in micrometer, B * 1e-2, C * 1e2
   */
  if (wave_length < kMinWaveLength || wave_length > kMaxWaveLength) {
    return 1.0f;
  }

  wave_length /= 1e3;

  double n = 1.0;
  n += kCoefAvr[0] / (1 - kCoefAvr[2] * 1e-2f / wave_length / wave_length);
  n += kCoefAvr[1] / (1 - kCoefAvr[3] * 1e2f / wave_length / wave_length);

  return std::sqrt(n);
}

}  // namespace lumice
