#include "config/sim_data.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace lumice {

// Guard: if SimData gains new fields, sizeof changes and this fires,
// reminding you to update the 4 special member functions below.
//
// Round 2 (#247.4) bumped RayBuffer from 32B to 48B (+16B for overflow_arena_
// unique_ptr + cap_/used_ + alignment padding), so SimData grew 176 → 192.
// Task 252.3 added backend_xyz_ (24B) + backend_total_intensity_ (4B) +
// is_backend_path_ (1B + 7B align padding) bumping 192 → 232 for the
// image-seam path. scrum-258.1 Step 4 removes that path entirely (exit
// seam is the canonical out path), shrinking back to 192. scrum-258.2 adds
// exit_records_ (vector<ExitRayRecord>, 24B) for rich exit metadata,
// bumping 192 → 216. scrum-268.8 (DR-3) adds outgoing_wl_ (vector<float>, 24B)
// for per-ray wavelength CMF, bumping 216 → 240. chore-292 (A2) removes the
// vestigial outgoing_indices_ (vector<size_t>, 24B) — its content was never
// read; the consumer's outgoing-ray count is outgoing_w_.size() — shrinking 240 → 216.
// S1 device-fused: adds xyz_pixel_data_ (vector<float>, 24B) + xyz_landed_weight_
// (float, 4B) + 4B padding = 32B total, bumping 216 → 248. task-exit-seam-
// crystal-count adds crystal_count_ (size_t, 8B) for exit-seam stats, bumping
// 248 → 256. scrum-312 adds sim_scene_credit_ (size_t, 8B) for third-clock drain
// counter balance, bumping 256 → 264. task-331.1 (raypath-color foundation)
// adds outgoing_component_ (vector<uint64_t>, 24B) for per-outgoing-ray
// component mask, bumping 264 → 288. task-331.1 also grows RayBuffer by 8B
// (components_ unique_ptr) so the rays_ member's contribution to sizeof(SimData)
// bumps by 8B → total 264 + 24 (outgoing_component_) + 8 (RayBuffer.components_)
// = 296.
// task-358.1 Step 4 adds lane_pixel_data_ (vector<float>, 24B) + lane_class_count_
// (size_t, 8B) for the device-side Y-lane drain, bumping 296 → 328.
// task-color-degrade-gui-surfacing adds color_degrade_counts_ (ColorDegradeCounts
// = 3 × size_t = 24B) for the GPU color-degrade tally, bumping 328 → 352.
// The crystal-sample-count contract splits crystal_count_ into an accumulated
// stochastic half and an overwritten deterministic half (+1 size_t, 8B),
// bumping 352 → 360. The orientation-sample-count statistic adds its own
// stochastic/deterministic pair (+2 size_t, 16B) — a separate statistic from the
// crystal one, not a widening of it — bumping 360 → 376.
// The absolute-normalization denominator adds emitted_energy_ (float, 4B) next
// to root_ray_count_; the 8-byte alignment of the size_t fields around it pads
// that to 8B, bumping 376 → 384.
// The exposure anchor adds anchor_y_pixel_data_ (vector<float>, 24B) for the device-side
// anchor-plane drain, bumping 384 → 408.
// The all_data recycling change replaces the `RayBuffer rays_` member with a
// single `size_t ray_seg_count_`: the legacy CPU path now keeps its ~1.9 MB
// accumulation buffer recycled in Simulator::SimWorkspace instead of moving it
// into SimData every batch, and no consumer ever read the segments' content.
// RayBuffer is 56B (2 size_t + 4 pointers + 2 uint16 + 4B tail padding), so the
// field shrinks 56B → 8B, shrinking 408 → 360.
// The raypath-analysis foundation adds outgoing_chain_id_ (vector<uint32_t>,
// 24B) and chain_id_table_delta_ (vector<ChainIdTableEntry>, 24B), bumping
// 360 → 408. Its histogram consumer adds producer_effective_seed_ (uint32_t,
// 4B) between two 8-aligned vectors, so it lands as 8B: 408 → 416. The bounded
// chain record adds chain_id_overflow_count_ (uint32_t) into those 4B of
// padding: still 416.
// The multi-renderer device-fused seam turns xyz_pixel_data_ / lane_pixel_data_ into
// vector<vector<float>> (same 24B each) and xyz_landed_weight_ from float (4B + 4B pad)
// into vector<float> (24B) — one entry per renderer — bumping 416 → 432.
// The legacy-CPU worker-side projection sidecars add projected_ (vector<ProjectedRayList>,
// 24B regardless of the element type): 432 → 456; and anchor_projected_pixel_ /
// anchor_projected_y_ (two more 24B vectors): 456 → 504.
// The globe far side's own `visible` clip adds xyz_pixel_data_far_ (vector<vector<float>>, 24B),
// the device-fused far-side share: 504 → 528.
// Shared single-view transmission projection (16B): 528 → 544.
static_assert(sizeof(SimData) == 544, "SimData size changed — update copy/move ctors and operators");

RayBuffer::RayBuffer() : capacity_(0), size_(0) {}

RayBuffer::RayBuffer(size_t capacity) : RayBuffer() {
  Reset(capacity);
}

RaySeg& RayBuffer::operator[](size_t idx) const {
  return rays_[idx];
}

const RaypathRecorder& RayBuffer::RecorderAt(size_t idx) const {
  assert(HasRecorders() && idx < capacity_);
  return recorders_[idx];
}

void RayBuffer::RecorderAppend(size_t idx, IdType fn) {
  assert(HasRecorders() && idx < capacity_);
  recorders_[idx] << fn;
}

void RayBuffer::RecorderClear(size_t idx) {
  assert(HasRecorders() && idx < capacity_);
  recorders_[idx].Clear();
}

void RayBuffer::RecorderFanOut(const RayBuffer& src, size_t src_idx, size_t dst0, size_t dst1) {
  assert(&src != this);  // src and dst must be different buffers
  assert(HasRecorders());
  assert(dst0 != dst1);
  assert(src_idx < src.capacity_);
  assert(dst0 < capacity_);
  assert(dst1 < capacity_);
  // Two plain value copies: from here on each child owns its path outright.
  recorders_[dst0] = src.RecorderAt(src_idx);
  recorders_[dst1] = src.RecorderAt(src_idx);
}

// Per-ray component mask parallel-array accessors + fan-out. Kept adjacent to
// the face-sequence helpers so future contributors treat components_ as the
// same style of hot-loop parallel column.
uint64_t RayBuffer::ComponentAt(size_t idx) const {
  assert(idx < capacity_);
  return components_[idx];
}

void RayBuffer::SetComponent(size_t idx, uint64_t v) {
  assert(idx < capacity_);
  components_[idx] = v;
}

void RayBuffer::ComponentFanOut(const RayBuffer& src, size_t src_idx, size_t dst0, size_t dst1) {
  assert(&src != this);
  assert(dst0 != dst1);
  assert(src_idx < src.capacity_);
  assert(dst0 < capacity_);
  assert(dst1 < capacity_);
  uint64_t v = src.components_[src_idx];
  components_[dst0] = v;
  components_[dst1] = v;
}

// Raypath chain id column (raypath-analysis foundation). Same shape as the
// components_ helpers above; every one of them is a no-op while the column is
// absent, which is how the disabled path stays free of both memory and copies.
uint32_t RayBuffer::ChainIdAt(size_t idx) const {
  assert(idx < capacity_);
  assert(chain_ids_ != nullptr);
  return chain_ids_[idx];
}

void RayBuffer::SetChainId(size_t idx, uint32_t v) {
  assert(idx < capacity_);
  assert(chain_ids_ != nullptr);
  chain_ids_[idx] = v;
}

void RayBuffer::ChainIdFanOut(const RayBuffer& src, size_t src_idx, size_t dst0, size_t dst1) {
  assert(&src != this);
  assert(dst0 != dst1);
  assert(src_idx < src.capacity_);
  assert(dst0 < capacity_);
  assert(dst1 < capacity_);
  if (chain_ids_ == nullptr || src.chain_ids_ == nullptr) {
    return;
  }
  uint32_t v = src.chain_ids_[src_idx];
  chain_ids_[dst0] = v;
  chain_ids_[dst1] = v;
}

void RayBuffer::SwapRay(size_t i, size_t j) {
  // Deliberately `capacity_`, not `size_` — adjudicated by task 490.2 rather
  // than left as an accident. Every physical-array accessor on this class
  // (SetComponent, ComponentFanOut, RecorderAt; operator[] asserts nothing at
  // all) bounds-checks against capacity_, because the class permits writing
  // past size_ while still inside the allocation — the hit loop fills dst0/dst1
  // before growing size_. So these asserts guard "did we leave the allocation",
  // and tightening only this one to size_ would put SwapRay out of step with
  // its siblings for no gain that is actually collected: an assert is a no-op
  // in Release, so it was never what protected the shuffle callers.
  //
  // What does protect them is that both Fisher-Yates call sites
  // (simulator.cpp, cpu_trace_backend.cpp) now derive j through
  // RandomNumberGenerator::GetUniformIndex, whose `>=` clamp makes j < size_
  // structurally unreachable-to-violate rather than assert-dependent. Before
  // 490.2 they computed `(size_t)(GetUniform() * (size_ - i)) + i`, which on
  // libc++'s exact-1.0f draws yielded j == size_ — a live slot swap with a
  // stale one, silent in Release AND in Debug, precisely because this assert
  // compares capacity_. That is the defect; the fix belongs at the index
  // source, not here.
  assert(i < capacity_);
  assert(j < capacity_);
  if (i == j) {
    return;
  }
  // Keep the RaySeg and its parallel component mask together — see the header
  // note. recorders_ intentionally excluded (cleared at layer entry).
  std::swap(rays_[i], rays_[j]);
  std::swap(components_[i], components_[j]);
  // The chain id is cross-layer-surviving per-ray state exactly like the
  // component mask, and decorrelates under the shuffle in exactly the same way
  // if left behind — this is the AC2 reorder point the whitebox test breaks
  // on purpose.
  if (chain_ids_ != nullptr) {
    std::swap(chain_ids_[i], chain_ids_[j]);
  }
}

void RayBuffer::SwapRayWithRecorder(size_t i, size_t j) {
  assert(HasRecorders());
  SwapRay(i, j);
  std::swap(recorders_[i], recorders_[j]);
}

void RayBuffer::Reset(size_t capacity, bool chain_id_enabled, RecorderColumn recorders) {
  ResetColumns(capacity, chain_id_enabled, recorders);
  size_ = 0;
}

void RayBuffer::ResetColumns(size_t capacity, bool chain_id_enabled, RecorderColumn recorders) {
  const bool grew = capacity > capacity_;
  if (grew) {
    rays_ = std::make_unique<RaySeg[]>(capacity);
    // The component mask column grows in lockstep with rays_. Grow-never-shrink
    // mirrors rays_ so pool reuse across MS layers pays no re-allocation cost.
    // Reset does NOT zero existing slots (only newly-allocated capacity is
    // value-initialised); the mask reset for MS-layer entry is done explicitly
    // in InitRayFirstMs — see doc/raypath/raypath-rayseg-architecture.md §3
    // "Reset Points Summary".
    components_ = std::make_unique<uint64_t[]>(capacity);
    capacity_ = capacity;
  }
  // The two on-demand columns follow their flags, not the growth: see the
  // header. Each is sized to capacity_ (the post-grow value) so it stays
  // parallel to the other arrays whether or not this call grew them.
  if (capacity_ == 0 || recorders == RecorderColumn::kNone) {
    recorders_.reset();
  } else if (grew || !HasRecorders()) {
    recorders_ = std::make_unique<RaypathRecorder[]>(capacity_);
  }
  if (capacity_ != 0 && chain_id_enabled) {
    if (grew || chain_ids_ == nullptr) {
      chain_ids_ = std::make_unique<uint32_t[]>(capacity_);
    }
  } else {
    chain_ids_.reset();
  }
}

bool RayBuffer::Empty() const {
  return size_ == 0;
}

void RayBuffer::EmplaceBack(RaySeg r, const RaypathRecorder& rec, size_t limit) {
  // N4 construction-time invariant gate. Debug only; noop in Release (NDEBUG).
  assert(r.IsValidComplete());
  if (size_ + 1 < std::min(capacity_, limit)) {
    rays_[size_] = r;
    if (HasRecorders()) {
      recorders_[size_] = rec;
    }
    ++size_;
  }
}

void RayBuffer::EmplaceBack(const RayBuffer& buffer, size_t start, size_t len) {
  // Note: batch condition is `size_ < capacity_` (can fill the last slot);
  // single-ray version uses `size_ + 1 < capacity_` (always leaves one empty).
  // The asymmetry is intentional (contract-locked by test_sim_data tests).
  size_t src_end = std::min(start + len, buffer.size_);
  // Hoisted out of the loop: each column's presence is a per-buffer constant
  // for the whole call, and a disabled path must not pay a per-ray branch.
  const bool carry_chain_ids = chain_ids_ != nullptr;
  const bool carry_recorders = HasRecorders();
  const bool source_has_recorders = buffer.HasRecorders();
  for (size_t i = start; i < src_end && size_ < capacity_; i++) {
    rays_[size_] = buffer.rays_[i];
    if (carry_recorders) {
      // A source without the column contributes an empty path rather than
      // leaving whatever the recycled destination slot held.
      if (source_has_recorders) {
        recorders_[size_] = buffer.recorders_[i];
      } else {
        recorders_[size_].Clear();
      }
    }
    // Carry the per-ray component mask alongside the ray+recorder pair so
    // MS-layer batch moves (InitRayOtherMs → EmplaceBack(init_data[0]) and the
    // hit-loop all_data.EmplaceBack(buffer_data[1])) don't drop the mask. The
    // single-ray EmplaceBack deliberately does NOT touch components_ — its
    // caller (CollectData) sets the component explicitly.
    components_[size_] = buffer.components_[i];
    if (carry_chain_ids) {
      // A source without the column contributes the root id rather than
      // leaving whatever the recycled destination slot held.
      chain_ids_[size_] = buffer.chain_ids_ != nullptr ? buffer.chain_ids_[i] : 0u;
    }
    size_++;
  }
}

RaySeg* RayBuffer::rays() const {
  return rays_.get();
}

RaySeg* RayBuffer::begin() const {
  return rays_.get();
}

RaySeg* RayBuffer::end() const {
  return rays_.get() + size_;
}

// Copy/move semantics over the parallel owning arrays. A copy reproduces every
// column the source has — rays, components, and the recorder and chain-id
// columns when present — through capacity_ (not size_), which preserves
// trailing slots exactly as SimData's copy convention always has. A move
// transfers each column's ownership and leaves the source empty.
RayBuffer::RayBuffer(const RayBuffer& other) : RayBuffer() {
  if (other.capacity_ == 0) {
    return;
  }
  ResetColumns(other.capacity_, other.HasChainIds(),
               other.HasRecorders() ? RecorderColumn::kTracked : RecorderColumn::kNone);
  size_ = other.size_;
  std::memcpy(rays_.get(), other.rays_.get(), sizeof(RaySeg) * capacity_);
  std::memcpy(components_.get(), other.components_.get(), sizeof(uint64_t) * capacity_);
  if (HasRecorders()) {
    std::memcpy(recorders_.get(), other.recorders_.get(), sizeof(RaypathRecorder) * capacity_);
  }
  if (HasChainIds()) {
    std::memcpy(chain_ids_.get(), other.chain_ids_.get(), sizeof(uint32_t) * capacity_);
  }
}

RayBuffer::RayBuffer(RayBuffer&& other) noexcept : RayBuffer() {
  *this = std::move(other);
}

RayBuffer& RayBuffer::operator=(const RayBuffer& other) {
  if (this != &other) {
    *this = RayBuffer(other);
  }
  return *this;
}

RayBuffer& RayBuffer::operator=(RayBuffer&& other) noexcept {
  if (this != &other) {
    capacity_ = std::exchange(other.capacity_, 0);
    size_ = std::exchange(other.size_, 0);
    rays_ = std::move(other.rays_);
    recorders_ = std::move(other.recorders_);
    components_ = std::move(other.components_);
    chain_ids_ = std::move(other.chain_ids_);
  }
  return *this;
}


SimData::SimData() : curr_wl_(0.0f) {}

SimData::SimData(const SimData& other)
    : curr_wl_(other.curr_wl_), generation_(other.generation_), ray_seg_count_(other.ray_seg_count_),
      crystals_(other.crystals_), crystal_axis_dists_(other.crystal_axis_dists_), outgoing_d_(other.outgoing_d_),
      outgoing_w_(other.outgoing_w_), outgoing_wl_(other.outgoing_wl_), outgoing_component_(other.outgoing_component_),
      outgoing_chain_id_(other.outgoing_chain_id_), chain_id_table_delta_(other.chain_id_table_delta_),
      producer_effective_seed_(other.producer_effective_seed_),
      chain_id_overflow_count_(other.chain_id_overflow_count_), exit_records_(other.exit_records_),
      transmission_(other.transmission_), projected_(other.projected_),
      anchor_projected_pixel_(other.anchor_projected_pixel_), anchor_projected_y_(other.anchor_projected_y_),
      xyz_pixel_data_(other.xyz_pixel_data_), xyz_pixel_data_far_(other.xyz_pixel_data_far_),
      xyz_landed_weight_(other.xyz_landed_weight_), lane_pixel_data_(other.lane_pixel_data_),
      lane_class_count_(other.lane_class_count_), anchor_y_pixel_data_(other.anchor_y_pixel_data_),
      root_ray_count_(other.root_ray_count_), emitted_energy_(other.emitted_energy_),
      stochastic_crystal_sample_count_(other.stochastic_crystal_sample_count_),
      deterministic_crystal_count_(other.deterministic_crystal_count_),
      stochastic_orientation_sample_count_(other.stochastic_orientation_sample_count_),
      deterministic_orientation_count_(other.deterministic_orientation_count_),
      sim_scene_credit_(other.sim_scene_credit_), color_degrade_counts_(other.color_degrade_counts_) {}

SimData::SimData(SimData&& other) noexcept
    : curr_wl_(other.curr_wl_), generation_(other.generation_), ray_seg_count_(other.ray_seg_count_),
      crystals_(std::move(other.crystals_)), crystal_axis_dists_(std::move(other.crystal_axis_dists_)),
      outgoing_d_(std::move(other.outgoing_d_)), outgoing_w_(std::move(other.outgoing_w_)),
      outgoing_wl_(std::move(other.outgoing_wl_)), outgoing_component_(std::move(other.outgoing_component_)),
      outgoing_chain_id_(std::move(other.outgoing_chain_id_)),
      chain_id_table_delta_(std::move(other.chain_id_table_delta_)),
      producer_effective_seed_(other.producer_effective_seed_),
      chain_id_overflow_count_(other.chain_id_overflow_count_), exit_records_(std::move(other.exit_records_)),
      transmission_(std::move(other.transmission_)), projected_(std::move(other.projected_)),
      anchor_projected_pixel_(std::move(other.anchor_projected_pixel_)),
      anchor_projected_y_(std::move(other.anchor_projected_y_)), xyz_pixel_data_(std::move(other.xyz_pixel_data_)),
      xyz_pixel_data_far_(std::move(other.xyz_pixel_data_far_)),
      xyz_landed_weight_(std::move(other.xyz_landed_weight_)), lane_pixel_data_(std::move(other.lane_pixel_data_)),
      lane_class_count_(other.lane_class_count_), anchor_y_pixel_data_(std::move(other.anchor_y_pixel_data_)),
      root_ray_count_(other.root_ray_count_), emitted_energy_(other.emitted_energy_),
      stochastic_crystal_sample_count_(other.stochastic_crystal_sample_count_),
      deterministic_crystal_count_(other.deterministic_crystal_count_),
      stochastic_orientation_sample_count_(other.stochastic_orientation_sample_count_),
      deterministic_orientation_count_(other.deterministic_orientation_count_),
      sim_scene_credit_(other.sim_scene_credit_), color_degrade_counts_(other.color_degrade_counts_) {}

SimData& SimData::operator=(const SimData& other) {
  if (&other == this) {
    return *this;
  }

  curr_wl_ = other.curr_wl_;
  generation_ = other.generation_;
  ray_seg_count_ = other.ray_seg_count_;
  crystals_ = other.crystals_;
  crystal_axis_dists_ = other.crystal_axis_dists_;
  outgoing_d_ = other.outgoing_d_;
  outgoing_w_ = other.outgoing_w_;
  outgoing_wl_ = other.outgoing_wl_;
  outgoing_component_ = other.outgoing_component_;  // task-331.1
  outgoing_chain_id_ = other.outgoing_chain_id_;
  chain_id_table_delta_ = other.chain_id_table_delta_;
  producer_effective_seed_ = other.producer_effective_seed_;
  chain_id_overflow_count_ = other.chain_id_overflow_count_;
  exit_records_ = other.exit_records_;
  transmission_ = other.transmission_;
  projected_ = other.projected_;
  anchor_projected_pixel_ = other.anchor_projected_pixel_;
  anchor_projected_y_ = other.anchor_projected_y_;
  xyz_pixel_data_ = other.xyz_pixel_data_;
  xyz_pixel_data_far_ = other.xyz_pixel_data_far_;
  xyz_landed_weight_ = other.xyz_landed_weight_;
  // task-358.1 Step 4: same move-assign trap as outgoing_wl_ / outgoing_component_ —
  // the copy path uses copy assignment which is safe; the move path (below) must
  // std::move to avoid dropping the drained per-class Y lanes.
  lane_pixel_data_ = other.lane_pixel_data_;
  lane_class_count_ = other.lane_class_count_;
  anchor_y_pixel_data_ = other.anchor_y_pixel_data_;
  root_ray_count_ = other.root_ray_count_;
  emitted_energy_ = other.emitted_energy_;
  stochastic_crystal_sample_count_ = other.stochastic_crystal_sample_count_;
  deterministic_crystal_count_ = other.deterministic_crystal_count_;
  stochastic_orientation_sample_count_ = other.stochastic_orientation_sample_count_;
  deterministic_orientation_count_ = other.deterministic_orientation_count_;
  sim_scene_credit_ = other.sim_scene_credit_;
  color_degrade_counts_ = other.color_degrade_counts_;  // task-color-degrade-gui-surfacing (POD)
  return *this;
}

SimData& SimData::operator=(SimData&& other) noexcept {
  if (&other == this) {
    return *this;
  }

  curr_wl_ = other.curr_wl_;
  generation_ = other.generation_;
  ray_seg_count_ = other.ray_seg_count_;
  crystals_ = std::move(other.crystals_);
  crystal_axis_dists_ = std::move(other.crystal_axis_dists_);
  outgoing_d_ = std::move(other.outgoing_d_);
  outgoing_w_ = std::move(other.outgoing_w_);
  outgoing_wl_ = std::move(other.outgoing_wl_);                // scrum-268.8 (DR-3): was missing
                                                               // here (present in copy/move ctor
                                                               // + copy assign) — the omission
                                                               // silently dropped per-ray wl on
                                                               // the move-assign path used by the
                                                               // consumer queue, collapsing the
                                                               // CMF onto per-batch curr_wl_.
  outgoing_component_ = std::move(other.outgoing_component_);  // task-331.1: same
                                                               // move-assign trap as
                                                               // outgoing_wl_ above.
  // Same move-assign trap again: the consumer queue takes this path, so a
  // missed std::move here would silently deliver empty chain ids.
  outgoing_chain_id_ = std::move(other.outgoing_chain_id_);
  chain_id_table_delta_ = std::move(other.chain_id_table_delta_);
  producer_effective_seed_ = other.producer_effective_seed_;
  chain_id_overflow_count_ = other.chain_id_overflow_count_;
  exit_records_ = std::move(other.exit_records_);
  // Same move-assign trap as outgoing_wl_ / lane_pixel_data_ above: every vector member
  // must be listed here or a move-assign silently leaves it behind.
  transmission_ = std::move(other.transmission_);
  projected_ = std::move(other.projected_);
  anchor_projected_pixel_ = std::move(other.anchor_projected_pixel_);
  anchor_projected_y_ = std::move(other.anchor_projected_y_);
  xyz_pixel_data_ = std::move(other.xyz_pixel_data_);
  xyz_pixel_data_far_ = std::move(other.xyz_pixel_data_far_);
  xyz_landed_weight_ = std::move(other.xyz_landed_weight_);
  lane_pixel_data_ = std::move(other.lane_pixel_data_);  // task-358.1 Step 4
  lane_class_count_ = other.lane_class_count_;
  // Same move-assign trap as outgoing_wl_ / lane_pixel_data_ above: this is the path the
  // consumer queue actually takes, so a plain copy here would silently drop the drained
  // anchor plane on exactly the backends that produce one.
  anchor_y_pixel_data_ = std::move(other.anchor_y_pixel_data_);
  root_ray_count_ = other.root_ray_count_;
  emitted_energy_ = other.emitted_energy_;
  stochastic_crystal_sample_count_ = other.stochastic_crystal_sample_count_;
  deterministic_crystal_count_ = other.deterministic_crystal_count_;
  stochastic_orientation_sample_count_ = other.stochastic_orientation_sample_count_;
  deterministic_orientation_count_ = other.deterministic_orientation_count_;
  sim_scene_credit_ = other.sim_scene_credit_;
  color_degrade_counts_ = other.color_degrade_counts_;  // task-color-degrade-gui-surfacing (POD)
  return *this;
}

}  // namespace lumice
