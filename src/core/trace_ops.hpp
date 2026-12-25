#ifndef CORE_TRACE_OPS_H_
#define CORE_TRACE_OPS_H_

#include <algorithm>
#include <cstddef>

#include "config/light_config.hpp"
#include "config/proj_config.hpp"
#include "config/sim_data.hpp"
#include "core/chain_id_table.hpp"
#include "core/crystal.hpp"
#include "core/filter_spec.hpp"
#include "core/math.hpp"
#include "core/shape_sample.hpp"
namespace lumice {

class FilterSpec;

// Non-owning append view. A null records pointer counts saturated batch appends
// without allocating storage; observed callers retain the complete RayBuffer.
class SegmentHistory {
 public:
  SegmentHistory(RayBuffer& records) : length_(records.size_), capacity_(records.capacity_), records_(&records) {}
  SegmentHistory(size_t& length, size_t capacity) : length_(length), capacity_(capacity), records_(nullptr) {}
  size_t Size() const { return length_; }
  void EmplaceBack(const RayBuffer& source) const {
    if (records_ != nullptr) {
      records_->EmplaceBack(source);
    } else {
      length_ += std::min(source.size_, capacity_ - length_);
    }
  }

 private:
  size_t& length_;
  size_t capacity_;
  RayBuffer* records_;
};


// Internal trace-pipeline primitives shared between Simulator and the
// alternative seam implementations (e.g. CpuTraceBackend).
//
// IMPORTANT: this header is NOT part of the public C API. It is intentionally
// not included from simulator.hpp — backends that need these primitives
// include it directly to keep simulator.hpp's TU set unpolluted.
//
// Free-function bodies live in trace_ops.cpp. Session storage belongs to the
// caller; SegmentHistory only borrows it for the duration of a trace call.

// Sample crystal origin (p, from_face_, to_face_). Direction d MUST already
// be set on the buffer. Returns whether entry misses may need compaction.
bool InitRay_p_fid(const Crystal& curr_crystal, RayBuffer* ray_buf_ptr, const FilterSpec* entry_filter = nullptr);

// Set initial direction d (sampled from light source), weight w, and
// prev_ray_idx for `ray_num` rays. `weight_correction` is the ray-allocation
// correction of the entry these rays are born into (see
// ResolveLayerRayAllocation in core/ray_allocation.hpp); 1.0f — the default,
// and the value every proportional layer resolves to — is an IEEE identity.
void InitRay_d_w_previdx(const SunParam& light_param, const WlParam& wl_param, size_t ray_num, RayBuffer* ray_buf_ptr,
                         float weight_correction = 1.0f);

// Sample per-ray crystal-orientation rotation matrices, writing into
// buffer_data[0]. buffer_data[1] is unused.
void InitRay_rot(RandomNumberGenerator& rng, const AxisDistribution& crystal_axis, RayBuffer buffer_data[2]);

// Fill crystal_idx_/crystal_config_id_/root_ray_idx_/recorder state for the
// rays in buffer_data[0]. `all_data_idx` is the index where buffer_data[0]
// will be EmplaceBack'd into all_data; root_ray_idx_ counts from there.
void InitRay_other_info(const Crystal& curr_crystal, size_t curr_crystal_id, size_t all_data_idx,
                        RayBuffer buffer_data[2]);

// First-MS-layer init: sample direction from sun, sample p on crystal,
// orient the crystal, fill bookkeeping, and EmplaceBack into all_data.
// `weight_correction`: see InitRay_d_w_previdx.
bool InitRayFirstMs(RandomNumberGenerator& rng, const SunParam& light_param, const WlParam& wl_param,
                    size_t curr_ray_num, const Crystal& curr_crystal, size_t curr_crystal_id,
                    const AxisDistribution& crystal_axis, RayBuffer buffer_data[2], SegmentHistory all_data,
                    float weight_correction = 1.0f, const FilterSpec* entry_filter = nullptr);

// Non-first MS layer init: copy continuation rays from init_data, sample a
// fresh crystal orientation per ray, rotate d into crystal-local, sample p,
// fill bookkeeping, EmplaceBack into all_data. `init_ray_offset` is advanced
// by curr_ray_num. `weight_correction` scales the carried-in weight of every
// copied ray — the continuation layer re-deals rays across ITS entries, so the
// correction is this layer's, compounding with whatever earlier layers applied.
bool InitRayOtherMs(RandomNumberGenerator& rng, const RayBuffer init_data[2], size_t curr_ray_num,
                    const Crystal& curr_crystal, size_t curr_crystal_id, const AxisDistribution& crystal_axis,
                    RayBuffer buffer_data[2], SegmentHistory all_data, size_t& init_ray_offset,
                    float weight_correction = 1.0f, const FilterSpec* entry_filter = nullptr);

// One hit: refract+reflect (HitSurface) -> propagate, fan out into
// buffer_data[1] (2x input size). buffer_data[0] is consumed (size_=0).
void TraceRayBasicInfo(const Crystal& curr_crystal, float refractive_index, size_t curr_ray_num,
                       RayBuffer* buffer_data);

// Append the new to_face_ id onto every recorder slot in buffer_data[1].
void FillRayOtherInfo(const Crystal& curr_crystal, RayBuffer buffer_data[2]);

// Raypath-analysis foundation: everything needed to fold ONE layer's
// traversal of ONE crystal into a ray's chain id. Built per (layer, crystal)
// batch by SimulateOneWavelength while analysis mode is on; nullptr otherwise,
// which is the whole of the disabled path's cost at the two intern points.
struct ChainIdLayerContext {
  ChainIdInterningTable* table = nullptr;
  const Crystal* crystal = nullptr;
  IdType crystal_id = kInvalidId;  // CrystalConfig::id_, see ChainIdTableEntry
  uint8_t symmetry = 0;            // FilterConfig::kSym* flags
  int sigma_a = 0;
  // The orientation ensemble's D / P / B conditions (DeriveSymmetryGating for P: the retained
  // rotation set, already intersected with the shape).
  bool d_applicable = false;
  PRotationSet p_retained{};
  bool b_applicable = false;
};

// sigma_a / d_applicable derive from `axis` exactly the way FilterSpec::Create
// derives them for a filter on the same crystal. P and B do not: a chain id
// names a physical class (SymmetrySemantics::kPhysical, the crystal's real
// shape and the ensemble's own P/B conditions), while a filter's P/B/D is a
// label equivalence (kLabel), so under P or B a chain segment's canonical form
// can differ from the one a filter on that crystal matches against.
//
// Reducing each layer's segment on its own — with that layer's crystal, that
// layer's axis distribution, and nothing from any other layer — is legitimate
// because the layers' orientations are sampled independently: InitRayFirstMs
// and InitRayOtherMs each call InitRay_rot afresh for every ray of the layer,
// drawing from that layer's AxisDistribution with no memory of the orientation
// the ray had one crystal earlier. Each segment's symmetry equivalence class
// is therefore a property of its own layer's crystal ensemble alone, which is
// the single-layer case doc/raypath/raypath-symmetry.md §2b argues for (that document
// says nothing about cross-layer independence; the independence rests on the
// two InitRay_rot call sites, not on the document).
ChainIdLayerContext MakeChainIdLayerContext(ChainIdInterningTable& table, const Crystal& crystal, IdType crystal_id,
                                            const AxisDistribution& axis, uint8_t symmetry);

// The ONE rule for turning "chain id carried into this layer" into "chain id
// carried out of it", used at both intern points (continuation hand-off and
// true exit): intern (buf.ChainIdAt(idx), ctx.crystal_id, reduce(recorder of
// idx)) and return the child id. Reads only; the caller stores the result
// where it belongs (back into the slot for a continuation, into the outgoing
// list for an exit). Requires buf.HasChainIds().
uint32_t InternRayChainId(const ChainIdLayerContext& ctx, const RayBuffer& buf, size_t idx);

// Expected total-ray capacity of the all_data buffer for a session. Pure
// function of the scene and the session's root ray count: split out of
// AllocateAllData so a caller that RECYCLES a buffer across batches can ask
// for the capacity without being handed a freshly allocated one.
size_t ComputeAllDataCapacity(const SceneConfig& config, size_t ray_num);

// Allocate the all_data buffer with expected total-ray capacity for a session.
// Thin wrapper over ComputeAllDataCapacity for the call sites that genuinely
// want a fresh buffer (the TraceBackend seam paths).
RayBuffer AllocateAllData(const SceneConfig& config, size_t ray_num);


// Build a Crystal from a CrystalParam variant using the given RNG. Matches
// the file-local CrystalMaker visitor used by Simulator (for non-deterministic
// params each call samples a fresh shape using the RNG).
Crystal MakeCrystal(RandomNumberGenerator& rng, const CrystalParam& param);

// Predicate: is `param` deterministic (no stochastic shape distribution on any
// of prism `h_`/`d_[6]` or pyramid `h_prs_`/`h_pyr_u_`/`h_pyr_l_`/`d_[6]`)?
// Deterministic params never consume the RNG in MakeCrystal, so callers use
// this to decide whether a cached Crystal/geometry upload may be reused across
// draws. Definition lives in trace_ops.cpp (single source shared by the worker and backends).
bool IsDeterministic(const CrystalParam& param);

// How many (layer, ci) slots of `config` carry deterministic shape params —
// the config-constant half of the reported crystal-geometry count (the other
// half being TraceBackend::GetLastBatchStochasticCrystalSampleCount, where the
// contract is documented in full). Counts scene slots, NOT slots that a given
// run happened to trace: being a pure function of the committed config is
// precisely what makes the reported count immune to the dispatch grain and to
// the worker-pool size.
size_t DeterministicCrystalCount(const SceneConfig& config);

// How many (layer, ci) slots of `config` carry a deterministic axis — the
// config-constant half of the reported ORIENTATION count, mirroring
// DeterministicCrystalCount's contract for the shape half (scene slots, not
// slots a given run happened to trace; that is what buys immunity to the
// dispatch grain and the worker count). The predicate is
// AxisDistribution::IsAxisDeterministic, NOT IsDeterministic(CrystalParam):
// shape and axis are independent, and the commonest halo setup is
// deterministic on one and stochastic on the other.
size_t DeterministicOrientationCount(const SceneConfig& config);

// Single owner of the hit-loop buffer-pair capacity contract. The pair is a
// producer/consumer ping-pong (buffer_data[0] holds a hit's input rays,
// buffer_data[1] receives their two-child fan-out), so their sizes are NOT
// independent: buffer_data[1] must absorb twice whatever buffer_data[0] can
// hold. Sizing the two separately is what let a fan-out write past the end of
// buffer_data[1] — see the definition in trace_ops.cpp for the full mechanism.
//
// `chain_id_enabled` is forwarded to both RayBuffer::Reset calls — the
// per-ray chain-id column exists on both halves of the pair or on neither.
//
// Internal: exposed for unit testing; not part of the public C API.
void ResetHitLoopBuffers(RayBuffer buffer_data[2], size_t ray_num, bool chain_id_enabled = false);

// Per-batch ray dispatcher: classifies each ray via derived predicates
// (IsNormal() / IsOutgoing() / IsContinue() / IsTir()) and routes
// IsContinue() rays into the next ms init buffer. Design A filter semantics:
// filter-fail = ray terminates (w_ set negative); filter-pass + prob-pass =
// continue; filter-pass + prob-fail = emit outgoing.
//
// Internal: exposed for unit testing; not part of the public C API.
//
// Design 2 (2026-07-08, doc/gui/gui-custom-spectrum-and-raypath-color.md §4.0):
// the emit gate has two decoupled predicates, evaluated on the same ray:
//   - `spec` (physical filter) — decides whether the ray survives.
//   - `color_spec` (color predicate, non-destructive pass) — decides which
//     color component bits get OR'd into the ray's carried mask.
// Both come from `FilterSpec::Create` with `action_=kFilterIn`; the ONLY
// difference is which JSON they were built from (physical `filter` vs the
// synthetic ComplexFilterParam we assemble from `raypath_color[].match[]`).
// A null `color_spec` (default) leaves the mask untouched — zero cost when
// no `raypath_color` is configured (AC3/AC4 anchors). `color_bits[k]` is the
// global component bit for OR-summand k of the color spec (or
// ComponentTable::kNoBit for budget-overflowed predicates).
void CollectData(RandomNumberGenerator& rng, const MsInfo& ms_info, const FilterSpec* spec,  // input
                 RayBuffer* buffer_data, RayBuffer* init_data,                               // output
                 const FilterSpec* color_spec = nullptr,                                     // input
                 const std::vector<uint8_t>* color_bits = nullptr);                          // input

// Non-owning view of one per-symmetry color spec group produced by
// `BuildColorSpecGroups`. Referenced by the multi-group `CollectData` overload
// so the CPU emit gate can evaluate several symmetry-scoped color passes on
// each surviving ray, with physical-filter check + prob roll still done once.
struct ColorSpecGroup {
  const FilterSpec* spec;
  const std::vector<uint8_t>* bits;
};

// Multi-group overload of `CollectData` — same contract as the two-parameter
// overload above, except the non-destructive color pass runs `color_groups`
// (one per symmetry value produced by `BuildColorSpecGroups`) instead of a
// single `color_spec`/`color_bits` pair. Each group contributes its matched
// summand bits into the ray's carried component mask via OR.
//
// The physical filter check (`spec->Check`) and the MS `prob_` roll
// (`rng.GetUniform() < ms_info.prob_`) still execute exactly once per ray —
// they must not depend on `color_groups`, otherwise the RNG stream (and hence
// continue/emit routing) would drift with the color config.
//
// A null `color_groups` behaves identically to a null `color_spec` in the
// two-parameter overload (AC3 zero-cost path when no color predicates apply).
void CollectData(RandomNumberGenerator& rng, const MsInfo& ms_info, const FilterSpec* spec,  // input
                 RayBuffer* buffer_data, RayBuffer* init_data,                               // output
                 const std::vector<ColorSpecGroup>* color_groups);                           // input

// Build the local-to-world rotation matrix for a crystal sample.
// Implements the chain  R = Rz(az - pi) * Ry(-zenith) * Rz(roll),
// where zenith = pi/2 - latitude. Inputs are in radians and follow the convention
// produced by RandomSampler::SampleSphericalPointsSph: azimuth around +z,
// latitude = asin(u) ∈ [-pi/2, +pi/2]. See doc/geometry/coordinate-convention.md.
//
// Internal: exposed for unit testing; not part of the public C API.
Rotation BuildCrystalRotation(float azimuth_rad, float latitude_rad, float roll_rad);

namespace detail {
// One fan sub-triangle of a present polygon face, built once per entry-sampler
// setup (CPU InitRay_p_fid per call, or a GPU backend's per-crystal host upload)
// from cf_geom_ corners. Carries its geometry (for the per-ray projected weight
// + point sampling) and the compact present-face id it belongs to (== the
// RaySeg::to_face_ value, matching PopulateFromCfGeom's numbering). Also exposed
// for unit-test access (constructing a synthetic CrystalGeom with a degenerate
// fan sub-triangle); not part of the public C API.
struct EntrySubTri {
  float v[9];      // 3 corners (fanned from corner 0)
  float n[3];      // unit winding normal Cross3(v1-v0, v2-v0), normalized (zero if area == 0)
  float area;      // 0.5 * |Cross3(v1-v0, v2-v0)|
  IdType face_id;  // compact present-face id (0..PolygonFaceCount()-1)
};

// Count the fan sub-triangles the present faces expand into (Σ max(vtx-2, 0)).
size_t CountEntrySubTris(const CrystalGeom& cf);

// Expand present faces into a flat fan sub-triangle table. Fan (0, k, k+1) for
// k = 1..vtx_cnt-2, matching BuildMeshFromCfGeom and the T1 analytic oracle
// (test/support/incidence_sampling_oracle.hpp). A sub-triangle whose corners
// are degenerate (collapsed/collinear, area == 0) gets a zero normal instead
// of a NaN one — its area already zeroes its selection weight downstream.
void BuildEntrySubTris(const CrystalGeom& cf, EntrySubTri* out);

// Tag excluded physical areas negative only when entry support is nonempty
// and proper. The shared entry sampler interprets this internal wire format.
bool RestrictEntryAreas(const Crystal& crystal, const FilterSpec* filter, EntrySubTri* triangles, size_t count);
}  // namespace detail


// One crystal-local hit followed by world-frame classification and continuation
// routing. Selection runs after propagation and before recording; an empty
// operation is used for unrestricted transport. Exit observation and chain
// folding remain with the caller, with full geometry, paths and weights alive.
struct CrystalHitSpec {
  const Crystal& crystal;
  float refractive_index;
  const MsInfo& ms;
  const FilterSpec* filter;
  const std::vector<ColorSpecGroup>* colors;
  bool compact_entry_misses = false;
};

template <class SelectChildren>
void TraceCrystalHit(RandomNumberGenerator& rng, const CrystalHitSpec& spec, RayBuffer buffers[2],
                     RayBuffer init_data[2], SelectChildren&& select_children) {
  // History already retains every launched root. Drop exact zero-weight
  // entry misses from active transport before fan-out, retaining denominators.
  if (spec.compact_entry_misses) {
    auto& active = buffers[0];
    for (size_t i = 0; i < active.size_;) {
      if (active[i].w_ == 0 && active[i].to_face_ == kInvalidId) {
        active.SwapRayWithRecorder(i, active.size_ - 1);
        --active.size_;
      } else {
        ++i;
      }
    }
  }
  TraceRayBasicInfo(spec.crystal, spec.refractive_index, buffers[0].size_, buffers);
  select_children(buffers[1]);
  FillRayOtherInfo(spec.crystal, buffers);
  CollectData(rng, spec.ms, spec.filter, buffers, init_data, spec.colors);
}

}  // namespace lumice

#endif  // CORE_TRACE_OPS_H_
