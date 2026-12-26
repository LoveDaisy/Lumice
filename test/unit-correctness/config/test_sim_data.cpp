// Tests for src/config/sim_data.hpp — RayBuffer and SimData.
//
// SimData has 4 hand-written special member functions (copy/move ctor + assign).
// History: learnings.md records "manual copy/move easily miss new fields".
// When adding a field to SimData, you MUST update:
//   1. sim_data.cpp's static_assert(sizeof(SimData) == ...) — already exists
//   2. The 4 special member functions in sim_data.cpp
//   3. CopyConstructDeepCopy / CopyAssignmentDeepCopy / MoveConstruct* tests below
// The sizeof static_assert at the top of this file is a redundant mirror of
// (1), gated to the platform where the value was authored. This is NOT a true
// double-safeguard on other platforms — the source-side assert in sim_data.cpp
// is unconditional and remains the primary guarantee.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "config/sim_data.hpp"
#include "core/def.hpp"
#include "core/exit_seam.hpp"
#include "core/lamp_transmission.hpp"
#include "core/raypath.hpp"
#include "core/trace_ops.hpp"

namespace {

using lumice::kInfSize;
using lumice::RayBuffer;
using lumice::RaypathHash;
using lumice::RaypathRecorder;
using lumice::RaySeg;
using lumice::SimData;

// Redundant mirror of sim_data.cpp's static_assert, gated to the platform
// where the original assert was authored (macOS Apple Silicon, 64-bit).
// Other 64-bit ABIs may differ; the unconditional assert in sim_data.cpp is
// the primary guarantee — this mirror just adds an extra reminder on the
// authoring platform that this test file's per-field assertions need updating.
#if defined(__APPLE__) && defined(__aarch64__)
static_assert(sizeof(void*) == 8, "SimData layout assumes 64-bit pointers");
// Task 252.3 added backend_xyz_/backend_total_intensity_/is_backend_path_
// (28B + 7B padding) bumping 192 → 232 for the image-seam path. scrum-258.1
// Step 4 removes those fields (exit seam is the canonical out path),
// shrinking back to 192. scrum-258.2 adds exit_records_
// (vector<ExitRayRecord>, 24B), bumping 192 → 216. scrum-268.8 (DR-3) adds
// outgoing_wl_ (vector<float>, 24B) for per-ray wavelength, bumping 216 → 240.
// chore-292 (A2) removes the vestigial outgoing_indices_ (vector<size_t>, 24B)
// — content never read; count = outgoing_w_.size() — shrinking 240 → 216.
// S1 device-fused: adds xyz_pixel_data_ (vector<float>, 24B) + xyz_landed_weight_
// (float, 4B) + 4B padding = 32B, bumping 216 → 248. task-exit-seam-crystal-count
// adds crystal_count_ (size_t, 8B) for exit-seam stats, bumping 248 → 256.
// scrum-312 adds sim_scene_credit_ (size_t, 8B) for third-clock drain counter
// balance, bumping 256 → 264. task-331.1 adds outgoing_component_
// (vector<uint64_t>, 24B) + RayBuffer::components_ (unique_ptr, 8B),
// bumping 264 → 296.
// task-358.1 Step 4 adds lane_pixel_data_ (vector<float>, 24B) +
// lane_class_count_ (size_t, 8B) for the device-side per-color-class Y-lane
// drain, bumping 296 → 328.
// task-color-degrade-gui-surfacing adds color_degrade_counts_ (ColorDegradeCounts
// = 3 × size_t = 24B) for the GPU color-degrade tally, bumping 328 → 352.
// The crystal-sample-count contract splits crystal_count_ into an accumulated
// stochastic half and an overwritten deterministic half (+1 size_t, 8B),
// bumping 352 → 360. The orientation-sample-count statistic adds its own
// stochastic/deterministic pair (+2 size_t, 16B), bumping 360 → 376.
// The absolute-normalization denominator adds emitted_energy_ (float, 4B) next
// to root_ray_count_, padded to 8B by the size_t fields around it, bumping
// 376 → 384. The exposure anchor adds anchor_y_pixel_data_ (vector<float>, 24B)
// for the device-side anchor-plane drain, bumping 384 → 408.
// The all_data recycling change replaces the RayBuffer rays_ member (56B) with
// a single size_t ray_seg_count_ (8B) — the legacy CPU path recycles that
// buffer in Simulator::SimWorkspace instead of handing it over each batch —
// shrinking 408 → 360. The raypath-analysis foundation adds
// outgoing_chain_id_ (vector<uint32_t>, 24B) + chain_id_table_delta_
// (vector<ChainIdTableEntry>, 24B), bumping 360 → 408. The histogram
// consumer adds producer_effective_seed_ (uint32_t, padded to 8B between two
// vectors), bumping 408 → 416. The bounded chain record adds
// chain_id_overflow_count_ (uint32_t) into that padding: still 416. The
// multi-renderer seam makes xyz_pixel_data_ / lane_pixel_data_ vector<vector<float>>
// (unchanged 24B) and xyz_landed_weight_ a vector<float> (+16B over the padded
// float), one entry per renderer: 416 → 432.
// The legacy-CPU worker-side projection sidecars add projected_ (vector<ProjectedRayList>,
// 24B regardless of element type): 432 → 456; and anchor_projected_pixel_ /
// anchor_projected_y_ (two more 24B vectors): 456 → 504.
// The globe far side's own clip adds xyz_pixel_data_far_ (24B): 504 → 528.
// Shared single-view transmission projection (16B): 528 → 544.
static_assert(sizeof(SimData) == 544,
              "SimData layout changed — update test_sim_data.cpp DeepCopy/Move assertions "
              "and sim_data.cpp's static_assert.");
#endif

// Helper: build a RaySeg with an identifiable marker for assertions.
RaySeg MakeRay(int marker) {
  RaySeg r{};
  r.w_ = static_cast<float>(marker);
  // No fid-equivalent in the new RaySeg; keep both polygon-face fields at
  // kInvalidId. Test assertions only inspect w_, so this is sufficient.
  r.from_face_ = lumice::kInvalidId;
  r.to_face_ = lumice::kInvalidId;
  return r;
}

// Helper: build a fully populated SimData.
//
// `ray_seg_count_` used to be a whole RayBuffer (`rays_`) here, and this helper
// deliberately gave it size 5 < capacity 8 to catch a "memcpy size bytes
// instead of capacity bytes" truncation. That shape belongs to RayBuffer, which
// still owns it — see the RayBufferTest / RayBufferComponentTest groups above,
// which cover the deep-copy/move semantics directly. SimData now carries only
// the count, so what is left to assert here is plain value propagation.
SimData MakePopulatedSimData() {
  SimData s;
  s.curr_wl_ = 550.0f;
  s.generation_ = 42;
  s.root_ray_count_ = 7;
  // Deliberately not a whole number and not equal to any other marker in this
  // helper: a copy that mistakenly picked up a neighbouring field would still
  // read as "some value" and pass a mere non-zero check.
  s.emitted_energy_ = 615.375f;
  // Distinct from root_ray_count_ above: a copy/move that crossed the two
  // would still read as "some plausible count".
  s.ray_seg_count_ = 5;
  s.outgoing_d_ = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f };
  s.outgoing_w_ = { 0.5f, 0.7f };
  // scrum-268.8 (DR-3): outgoing_wl_ deep-copy / move coverage.
  s.outgoing_wl_ = { 550.0f, 600.0f };
  // task-331.1: outgoing_component_ deep-copy / move coverage (mirror of
  // outgoing_wl_ — the two share the same move-assign miss failure mode).
  s.outgoing_component_ = { 0x0102030405060708ull, 0x1122334455667788ull };
  // Raypath-analysis foundation: the chain-id pair rides the same four paths
  // and the same move-assign trap. Distinct values from every other vector.
  s.outgoing_chain_id_ = { 3u, 8u };
  s.chain_id_table_delta_.resize(1);
  s.chain_id_table_delta_[0].id = 8;
  s.chain_id_table_delta_[0].parent_id = 3;
  s.chain_id_table_delta_[0].crystal_id = 2;
  s.chain_id_table_delta_[0].segment = { 3, 5 };
  // The producer tag for those chain ids: a POD that rides all four paths.
  s.producer_effective_seed_ = 0xC0FFEEu;
  s.chain_id_overflow_count_ = 0xBEEFu;
  // scrum-258.2: exit_records_ — 2 distinct rich records to exercise the
  // deep-copy / move paths added to SimData's special members.
  s.exit_records_.resize(2);
  s.exit_records_[0].dir[0] = 1.0f;
  s.exit_records_[0].dir[1] = 2.0f;
  s.exit_records_[0].dir[2] = 3.0f;
  s.exit_records_[0].weight = 0.5f;
  s.exit_records_[0].crystal_id = 7;
  s.exit_records_[0].ms_layer_idx = 0;
  s.exit_records_[0].path.size_ = 2;
  s.exit_records_[0].path.data_[0] = 3;
  s.exit_records_[0].path.data_[1] = 5;
  s.exit_records_[1].dir[0] = 4.0f;
  s.exit_records_[1].dir[1] = 5.0f;
  s.exit_records_[1].dir[2] = 6.0f;
  s.exit_records_[1].weight = 0.7f;
  s.exit_records_[1].crystal_id = 9;
  s.exit_records_[1].ms_layer_idx = 1;
  s.exit_records_[1].path.size_ = 1;
  s.exit_records_[1].path.data_[0] = 11;
  // S1 device-fused: xyz_pixel_data_ + xyz_landed_weight_ coverage.
  // One plane per renderer; two entries so a copy/move that kept only [0] cannot pass.
  s.xyz_pixel_data_ = { { 0.1f, 0.2f, 0.3f }, { 0.4f, 0.5f, 0.6f } };
  s.xyz_pixel_data_far_ = { { 0.01f, 0.02f, 0.03f }, {} };
  s.xyz_landed_weight_ = { 1.5f, 2.5f };
  // task-358.1 Step 4: lane_pixel_data_ + lane_class_count_ deep-copy / move
  // coverage. Shares the same move-assign trap as outgoing_wl_ / outgoing_
  // component_ above — omitting the move in operator=(SimData&&) silently drops
  // the drained per-class Y lanes on the consumer queue's move path.
  s.lane_pixel_data_ = { { 0.11f, 0.22f, 0.33f, 0.44f }, { 0.55f, 0.66f } };
  s.lane_class_count_ = 2;
  // The exposure anchor plane, on the same footing and with the same move-assign trap.
  // Distinct values from lane_pixel_data_ above so a copy/move that crossed the two
  // vectors cannot pass by coincidence.
  s.anchor_y_pixel_data_ = { 1.5f, 2.5f, 3.5f };
  s.crystals_.emplace_back();
  // Propagation coverage for both halves of the crystal-geometry count. They
  // are distinct fields with distinct values on purpose: a copy/move that
  // dropped one and duplicated the other would still pass a single-value probe.
  s.stochastic_crystal_sample_count_ = 4;
  s.deterministic_crystal_count_ = 9;
  // Distinct from the crystal values above so a copy/move that crossed the two
  // pairs of fields cannot pass by coincidence.
  s.stochastic_orientation_sample_count_ = 6400;
  s.deterministic_orientation_count_ = 3;
  // scrum-312: third-clock drain counter-balance credit propagation coverage.
  s.sim_scene_credit_ = 11;
  // task-color-degrade-gui-surfacing: GPU color-degrade tally propagation coverage.
  s.color_degrade_counts_ = { 5u, 6u, 7u };
  // Worker-side projection sidecar (projected_) deep-copy / move coverage. One entry per
  // renderer, mirroring xyz_pixel_data_/lane_pixel_data_ above; distinct values in main_
  // vs overlap_ so a copy/move that crossed the two rings cannot pass by coincidence.
  s.transmission_ = std::make_shared<const lumice::TransmissionPlanes>();
  s.projected_.resize(2);
  s.projected_[0].main_pixel_ = { 10, 20 };
  s.projected_[0].main_w_ = { 0.3f, 0.4f };
  s.projected_[0].main_component_ = { 0x01ull, 0x02ull };
  s.projected_[0].landed_weight_ = 0.7f;
  s.projected_[0].overlap_pixel_ = { 30 };
  s.projected_[0].overlap_w_ = { 0.1f };
  s.projected_[0].overlap_component_ = { 0x03ull };
  s.projected_[1].main_pixel_ = { 40 };
  s.projected_[1].main_w_ = { 0.9f };
  s.projected_[1].main_component_ = { 0x04ull };
  s.projected_[1].landed_weight_ = 0.9f;
  // anchor_projected_pixel_/_y_ deep-copy / move coverage, same flat-list shape
  // AnchorConsumer::Consume reads.
  s.anchor_projected_pixel_ = { 100, 200, 300 };
  s.anchor_projected_y_ = { 0.5f, 0.6f, 0.7f };
  return s;
}

}  // namespace


// =============== RaypathRecorder / RayBuffer face-sequence Tests ===============
//
// A recorder is one self-contained value: the whole face sequence of a ray's
// current crystal travels inside it. These tests pin that at the three lengths
// where the retired two-level storage (15 bytes inline, the rest in a
// per-buffer arena of 16-bit-numbered slots) changed behaviour — the last byte
// that stayed inline (15), the first that did not (16), the cap (64) — and far
// past that arena's 65,534-slot limit.

// A path of `length` side faces (3..8, so no 0xff sentinel), rotated by `offset`.
RaypathRecorder MakePath(size_t length, uint8_t offset = 0) {
  RaypathRecorder rec;
  for (size_t i = 0; i < length; i++) {
    rec << static_cast<lumice::IdType>(3 + (offset + i) % 6);
  }
  return rec;
}

// Path k of slot idx: its own length in [16, 64] and its own face offset, so a
// slot reading another slot's path, a truncated path or a stale one all fail.
RaypathRecorder SlotPath(size_t idx) {
  return MakePath(16 + idx % 49, static_cast<uint8_t>(idx % 6));
}

void AppendTo(RayBuffer& buf, size_t idx, const RaypathRecorder& path) {
  buf.RecorderClear(idx);
  for (auto fn : path) {
    buf.RecorderAppend(idx, fn);
  }
}

// Every byte of a slot against the path it should hold. An AssertionResult so
// the EXPECT at the call site can add the circumstance and still be counted.
::testing::AssertionResult PathAtIs(const RayBuffer& buf, size_t idx, const RaypathRecorder& expected) {
  const RaypathRecorder& rec = buf.RecorderAt(idx);
  if (rec.size_ != expected.size_) {
    return ::testing::AssertionFailure() << "slot " << idx << ": size " << unsigned{ rec.size_ }
                                         << " != " << unsigned{ expected.size_ };
  }
  for (size_t i = 0; i < expected.size_; i++) {
    if (rec.data_[i] != expected.data_[i]) {
      return ::testing::AssertionFailure() << "slot " << idx << " byte " << i << ": " << unsigned{ rec.data_[i] }
                                           << " != " << unsigned{ expected.data_[i] };
    }
  }
  return ::testing::AssertionSuccess();
}

TEST(RaypathRecorderTest, IsOneSelfContainedValue) {
  static_assert(std::is_trivially_copyable_v<RaypathRecorder>, "a recorder is copied as plain bytes");
  static_assert(sizeof(RaypathRecorder) == 65, "the exit seam memcpy's this layout out of device buffers");
  static_assert(RaypathRecorder::kCap == lumice::kMaxHits, "a recorder holds every hit a crystal allows");
  static_assert(sizeof(lumice::ExitFaceSeq) == sizeof(RaypathRecorder));

  RaypathRecorder rec;
  EXPECT_EQ(rec.size_, 0u);
  for (uint8_t i = 1; i <= 64; i++) {
    SCOPED_TRACE("append " + std::to_string(i));
    rec << i;
    // The append lands in the byte it claims: the 15th, the 16th and the 64th alike.
    EXPECT_EQ(rec.size_, i);
    EXPECT_EQ(rec.data_[i - 1], i);
  }
  ASSERT_EQ(rec.size_, 64u) << "every append up to the cap landed";
  ASSERT_EQ(rec[14], 15);
  EXPECT_EQ(rec[63], 64);
  EXPECT_EQ(rec[64], lumice::kInvalidId) << "past the end";
  EXPECT_EQ(rec[999], lumice::kInvalidId);

  // A copy is the path: nothing is shared with the original.
  RaypathRecorder copy = rec;
  copy.data_[15] = 0xAA;
  copy.size_ = 63;
  EXPECT_EQ(rec.data_[15], 16);
  EXPECT_EQ(rec.size_, 64);
  EXPECT_NE(copy, rec);

  // Only the prefix is significant for equality, iteration and the hash.
  RaypathRecorder a = MakePath(40);
  RaypathRecorder b = a;
  std::fill(b.data_ + 40, b.data_ + 64, 0xEE);
  EXPECT_EQ(a, b);
  EXPECT_EQ(RaypathHash{}(a), RaypathHash{}(b));
  EXPECT_NE(RaypathHash{}(a), RaypathHash{}(MakePath(40, 1)));
  std::vector<lumice::IdType> iterated;
  for (auto fn : a) {
    iterated.push_back(fn);
  }
  ASSERT_EQ(iterated.size(), 40u);
  for (size_t i = 0; i < 40; i++) {
    EXPECT_EQ(iterated[i], a.data_[i]);
  }

  rec.Clear();
  EXPECT_EQ(rec.size_, 0u);
  EXPECT_EQ(rec, RaypathRecorder{});
}


TEST(RayBufferRecorderTest, AppendKeepsFacesContiguousAcrossTheOldInlineBoundary) {
  for (size_t length : { size_t(2), size_t(15), size_t(16), size_t(31), size_t(64) }) {
    SCOPED_TRACE("length " + std::to_string(length));
    RayBuffer buf(4);
    const RaypathRecorder expected = MakePath(length);
    for (auto fn : expected) {
      buf.RecorderAppend(0, fn);
    }
    EXPECT_EQ(buf.RecorderAt(0).size_, static_cast<uint8_t>(length));
    // One array from the first face to the last: nothing migrates at 16.
    EXPECT_TRUE(PathAtIs(buf, 0, expected));
  }
}


TEST(RayBufferRecorderTest, AppendBeyondMaxHitsIsNoop) {
  // size_ saturates at kMaxHits; further appends are ignored.
  RayBuffer buf(4);
  const RaypathRecorder full = MakePath(64);
  AppendTo(buf, 0, full);

  buf.RecorderAppend(0, static_cast<lumice::IdType>(99));
  EXPECT_TRUE(PathAtIs(buf, 0, full)) << "saturation must not mutate stored bytes";
}


TEST(RayBufferRecorderTest, ClearEmptiesTheSequence) {
  RayBuffer buf(4);
  AppendTo(buf, 0, MakePath(64));
  buf.RecorderClear(0);
  EXPECT_EQ(buf.RecorderAt(0).size_, 0u);

  // The next path starts from nothing: a short one after a long one leaves no
  // residue inside the significant prefix.
  AppendTo(buf, 0, MakePath(2));
  EXPECT_TRUE(PathAtIs(buf, 0, MakePath(2)));
}


// Each child gets the parent's whole path, long or short, and the three copies
// are independent: appending to one changes neither of the others.
TEST(RayBufferRecorderTest, FanOutCopiesTheFullPathToBothChildren) {
  for (size_t length : { size_t(2), size_t(15), size_t(16), size_t(20), size_t(64) }) {
    RayBuffer src(4);
    RayBuffer dst(8);
    AppendTo(src, 1, MakePath(length));
    src.size_ = 2;

    dst.RecorderFanOut(src, /*src_idx=*/1, /*dst0=*/2, /*dst1=*/3);

    const RaypathRecorder expected = MakePath(length);
    EXPECT_TRUE(PathAtIs(dst, 2, expected));
    EXPECT_TRUE(PathAtIs(dst, 3, expected));
    EXPECT_TRUE(PathAtIs(src, 1, expected));

    if (length < 64) {
      dst.RecorderAppend(2, static_cast<lumice::IdType>(9));
      EXPECT_TRUE(PathAtIs(dst, 3, expected)) << "child 1 must not follow child 0";
      EXPECT_TRUE(PathAtIs(src, 1, expected)) << "the parent must not follow its child";
    }
  }
}


TEST(RayBufferRecorderTest, EmplaceBackSingleRayCopiesTheWholePath) {
  for (size_t length : { size_t(16), size_t(64) }) {
    SCOPED_TRACE("length " + std::to_string(length));
    RayBuffer src(4);
    AppendTo(src, 1, MakePath(length));
    src.size_ = 2;

    RayBuffer dst(8);
    dst.EmplaceBack(MakeRay(7), src.RecorderAt(1));

    EXPECT_EQ(dst.size_, 1u);
    EXPECT_FLOAT_EQ(dst[0].w_, 7.0f);
    const RaypathRecorder expected = MakePath(length);
    EXPECT_TRUE(PathAtIs(dst, 0, expected));

    // A later hit on the source's slot is not the copy's hit.
    src.RecorderAppend(1, static_cast<lumice::IdType>(9));
    EXPECT_TRUE(PathAtIs(dst, 0, expected));
  }
}


// No-truncation contract for the exit seam: the record built the way
// CpuTraceBackend builds it carries the FULL recorded path up to kMaxHits.
TEST(RayBufferRecorderTest, ExitFaceSeqCarriesTheFullPathUpToTheCap) {
  static_assert(lumice::ExitFaceSeq::kCap == static_cast<uint8_t>(lumice::kMaxHits), "an exit path is never truncated");
  for (size_t length : { size_t(16), size_t(64) }) {
    SCOPED_TRACE("length " + std::to_string(length));
    RayBuffer buf(4);
    AppendTo(buf, 0, MakePath(length));
    const RaypathRecorder& rp = buf.RecorderAt(0);
    EXPECT_EQ(rp.size_, static_cast<uint8_t>(length)) << "the stored path is as long as asked";

    // Replicate the exit-record builder's copy (cpu_trace_backend.cpp).
    lumice::ExitFaceSeq seq{};
    auto seq_len = static_cast<uint8_t>(std::min<size_t>(rp.size_, lumice::ExitFaceSeq::kCap));
    seq.size_ = seq_len;
    std::memcpy(seq.data_, rp.data_, seq_len);

    EXPECT_EQ(seq.size_, length) << "exit-seam path truncated; kCap regression";
    // Every byte, including the ones the retired 15-byte inline array would have dropped.
    EXPECT_EQ(seq, rp);
  }
}


// Reset keeps the recorder slots it already has — the contract every other
// per-ray column of this class follows — and the layer entry's clear + append
// is what defines the next path. A recycled slot never leaks its old path.
TEST(RayBufferRecorderTest, ResetReusesSlotsAndTheNextPathStartsClean) {
  RayBuffer buf(4);
  const RaypathRecorder old = MakePath(64);
  for (size_t slot : { 0u, 1u, 2u }) {
    AppendTo(buf, slot, old);
  }

  buf.Reset(buf.capacity_);

  EXPECT_TRUE(PathAtIs(buf, 0, old)) << "Reset does not zero recorders in place";
  buf.RecorderClear(0);
  EXPECT_EQ(buf.RecorderAt(0).size_, 0u);
  AppendTo(buf, 0, MakePath(3));
  EXPECT_TRUE(PathAtIs(buf, 0, MakePath(3)));

  // Growth reallocates: the new slots are empty.
  buf.Reset(64);
  EXPECT_EQ(buf.RecorderAt(63).size_, 0u);
  AppendTo(buf, 63, MakePath(16));
  EXPECT_TRUE(PathAtIs(buf, 63, MakePath(16)));
}


// The capacity claim: a buffer holds as many long paths as it has slots. One
// buffer with more long-path slots than the retired arena ever had (65,534),
// every one copied out twice by fan-out and once more by the batch append, and
// every copy read back byte for byte. Then the same buffers are reused for a
// fresh round, so the second round proves no slot is a stale first-round path.
TEST(RayBufferRecorderTest, HoldsLongPathsFarBeyondTheOldSlotLimit) {
  constexpr size_t kSlots = 70000;  // > 65,534, and odd so the fan-out pairing is exercised
  RayBuffer src(kSlots);
  RayBuffer fan(2 * kSlots);
  RayBuffer appended(kSlots);
  ASSERT_TRUE(src.HasRecorders());

  auto round = [&](uint8_t round_id) {
    for (size_t i = 0; i < kSlots; i++) {
      src[i] = MakeRay(static_cast<int>(i % 1000));
      src.SetComponent(i, i + round_id);
      AppendTo(src, i, SlotPath(i + round_id * 7));
    }
    src.size_ = kSlots;
    fan.Reset(fan.capacity_);
    appended.Reset(appended.capacity_);
    for (size_t i = 0; i < kSlots; i++) {
      fan.RecorderFanOut(src, i, i * 2, i * 2 + 1);
    }
    appended.EmplaceBack(src);
    if (appended.size_ != kSlots) {
      ADD_FAILURE() << "round " << unsigned{ round_id } << ": the batch append stopped at " << appended.size_ << " of "
                    << kSlots << " slots";
      return;
    }

    // Count the slots that disagree rather than stopping at the first: a failure
    // reports how many of the 70,000 are wrong and names the first one.
    size_t wrong = 0;
    size_t first_wrong = kSlots;
    for (size_t i = 0; i < kSlots; i++) {
      const RaypathRecorder expected = SlotPath(i + round_id * 7);
      if (src.RecorderAt(i) != expected || fan.RecorderAt(i * 2) != expected || fan.RecorderAt(i * 2 + 1) != expected ||
          appended.RecorderAt(i) != expected || appended[i].w_ != static_cast<float>(i % 1000) ||
          appended.ComponentAt(i) != i + round_id) {
        if (wrong == 0) {
          first_wrong = i;
        }
        wrong++;
      }
    }
    EXPECT_EQ(wrong, 0u) << "round " << unsigned{ round_id } << ": first wrong slot is " << first_wrong
                         << " (source, both fan-out children and the appended copy are compared)";
  };
  round(0);
  round(1);
}


// =============== RayBuffer face-sequence column ==============================
//
// The column exists only where a path is read. These tests pin the every-call
// rule, the two copy directions across a column-less buffer, and that the
// column choice survives copy and move.

TEST(RayBufferRecorderColumnTest, EmptyCopiesAgreeOnColumnPresence) {
  RayBuffer empty(0);
  EXPECT_FALSE(empty.HasRecorders());
  empty.Reset(0, true);
  const RayBuffer copy(empty);
  EXPECT_FALSE(empty.HasRecorders());
  EXPECT_FALSE(empty.HasChainIds());
  EXPECT_EQ(copy.HasRecorders(), empty.HasRecorders());
  EXPECT_EQ(copy.HasChainIds(), empty.HasChainIds());
  empty.Reset(2, true);
  empty.Reset(0, true);
  EXPECT_TRUE(empty.HasRecorders());
  EXPECT_TRUE(empty.HasChainIds());
}

TEST(RayBufferRecorderColumnTest, TrackedUnlessAskedOtherwise) {
  RayBuffer fresh;
  EXPECT_FALSE(fresh.HasRecorders()) << "a default-constructed buffer has no storage at all";
  fresh.Reset(8);
  EXPECT_TRUE(fresh.HasRecorders()) << "default Reset tracks paths";

  RayBuffer sized(8);
  EXPECT_TRUE(sized.HasRecorders()) << "the capacity constructor tracks paths";

  // The hit-loop pair is where every path is read: both halves carry the column.
  RayBuffer pair[2];
  ResetHitLoopBuffers(pair, 8);
  EXPECT_TRUE(pair[0].HasRecorders());
  EXPECT_TRUE(pair[1].HasRecorders());
}

// The edge growth never meets: a recycled buffer whose capacity does NOT grow
// must still gain or lose the column when the request changes between Resets.
TEST(RayBufferRecorderColumnTest, ColumnFollowsEveryResetEvenWithoutGrowth) {
  using Column = RayBuffer::RecorderColumn;
  RayBuffer buf;
  buf.Reset(16, false, Column::kNone);
  ASSERT_FALSE(buf.HasRecorders());

  buf.Reset(16, false, Column::kTracked);  // same capacity: nothing grows
  ASSERT_TRUE(buf.HasRecorders()) << "kTracked at equal capacity must allocate";
  AppendTo(buf, 15, MakePath(16));
  EXPECT_TRUE(PathAtIs(buf, 15, MakePath(16)));

  buf.Reset(16, false, Column::kTracked);  // stays: the allocation is kept
  ASSERT_TRUE(buf.HasRecorders());
  EXPECT_TRUE(PathAtIs(buf, 15, MakePath(16))) << "a kept column keeps its slots, like every other column";

  buf.Reset(64, false, Column::kTracked);  // growth: a fresh column at the new capacity
  ASSERT_TRUE(buf.HasRecorders());
  EXPECT_EQ(buf.RecorderAt(63).size_, 0u);

  buf.Reset(64, false, Column::kNone);  // kNone at equal capacity: released
  EXPECT_FALSE(buf.HasRecorders()) << "kNone must release, or a path-less buffer would keep paying";
  EXPECT_EQ(buf.capacity_, 64u) << "releasing the column leaves the rays alone";

  buf.Reset(128, true, Column::kNone);  // growth without the column
  ASSERT_FALSE(buf.HasRecorders());
  ASSERT_TRUE(buf.HasChainIds()) << "the chain-id column follows its own flag";

  buf.Reset(128, false, Column::kTracked);  // the other two columns are untouched by the request
  ASSERT_TRUE(buf.HasRecorders());
  EXPECT_FALSE(buf.HasChainIds()) << "a default flag releases the chain-id column";
  AppendTo(buf, 127, MakePath(2));
  EXPECT_TRUE(PathAtIs(buf, 127, MakePath(2)));
}


// A buffer without the column takes the ray and drops the path; a buffer with
// the column that receives a path-less source records an empty path rather
// than whatever the recycled slot held.
TEST(RayBufferRecorderColumnTest, CopiesAcrossAColumnlessBufferDropThePath) {
  using Column = RayBuffer::RecorderColumn;
  RayBuffer tracked(8);
  RayBuffer plain;
  plain.Reset(8, false, Column::kNone);
  ASSERT_FALSE(plain.HasRecorders());

  AppendTo(tracked, 0, MakePath(64));
  tracked.EmplaceBack(MakeRay(5), tracked.RecorderAt(0));
  tracked.SetComponent(0, 77u);

  // Tracked -> column-less: single-ray and batch both carry ray and component, no path.
  plain.EmplaceBack(tracked[0], tracked.RecorderAt(0));
  plain.EmplaceBack(tracked, 0, 1);
  ASSERT_EQ(plain.size_, 2u);
  EXPECT_FLOAT_EQ(plain[0].w_, 5.0f);
  EXPECT_FLOAT_EQ(plain[1].w_, 5.0f);
  EXPECT_EQ(plain.ComponentAt(1), 77u);
  EXPECT_FALSE(plain.HasRecorders());

  // Column-less -> tracked: the destination slot held a long path; it must not keep it.
  AppendTo(tracked, 3, MakePath(64));
  const size_t before = tracked.size_;
  tracked.EmplaceBack(plain, 0, 2);
  ASSERT_EQ(tracked.size_, before + 2);
  for (size_t i = before; i < tracked.size_; i++) {
    EXPECT_EQ(tracked.RecorderAt(i).size_, 0u) << "slot " << i << " kept a stale path";
    EXPECT_FLOAT_EQ(tracked[i].w_, 5.0f);
  }
  tracked.EmplaceBack(plain[0], RaypathRecorder{});
  EXPECT_EQ(tracked.RecorderAt(tracked.size_ - 1).size_, 0u);

  // The paths `plain` dropped are not sitting in it: a later request for the
  // column gets a fresh, empty one.
  plain.Reset(plain.capacity_, false, Column::kTracked);
  ASSERT_TRUE(plain.HasRecorders());
  for (size_t i = 0; i < plain.capacity_; i++) {
    EXPECT_EQ(plain.RecorderAt(i).size_, 0u) << "slot " << i;
  }
}


TEST(RayBufferRecorderColumnTest, CopyAndMoveCarryTheColumnChoice) {
  using Column = RayBuffer::RecorderColumn;
  RayBuffer tracked(8);
  AppendTo(tracked, 2, MakePath(64));

  RayBuffer plain;
  plain.Reset(8, false, Column::kNone);
  plain.EmplaceBack(MakeRay(1), RaypathRecorder{});

  RayBuffer tracked_copy(tracked);
  ASSERT_TRUE(tracked_copy.HasRecorders());
  EXPECT_TRUE(PathAtIs(tracked_copy, 2, MakePath(64)));
  RayBuffer plain_copy(plain);
  ASSERT_FALSE(plain_copy.HasRecorders());
  ASSERT_EQ(plain_copy.size_, 1u);

  RayBuffer assigned(2);
  assigned = plain;
  EXPECT_FALSE(assigned.HasRecorders()) << "copy-assign must take the source's column choice";
  ASSERT_EQ(assigned.capacity_, 8u);
  assigned = tracked;
  ASSERT_TRUE(assigned.HasRecorders());
  EXPECT_TRUE(PathAtIs(assigned, 2, MakePath(64)));

  RayBuffer moved(std::move(plain));
  EXPECT_FALSE(moved.HasRecorders());
  ASSERT_EQ(moved.size_, 1u);
  EXPECT_FALSE(plain.HasRecorders());

  RayBuffer move_assigned(4);
  move_assigned = std::move(tracked_copy);
  ASSERT_TRUE(move_assigned.HasRecorders());
  EXPECT_TRUE(PathAtIs(move_assigned, 2, MakePath(64)));
  EXPECT_FALSE(tracked_copy.HasRecorders())
      << "moved-from must not keep the column";  // NOLINT(bugprone-use-after-move)
}


TEST(RayBufferRecorderColumnTest, SwapRayWithRecorderMovesThePathWithItsRay) {
  RayBuffer buf(4);
  AppendTo(buf, 0, MakePath(64));
  AppendTo(buf, 1, MakePath(2));
  buf[0] = MakeRay(10);
  buf[1] = MakeRay(11);

  buf.SwapRayWithRecorder(0, 1);

  EXPECT_FLOAT_EQ(buf[0].w_, 11.0f);
  EXPECT_TRUE(PathAtIs(buf, 0, MakePath(2)));
  EXPECT_TRUE(PathAtIs(buf, 1, MakePath(64)));

  // In-layer compaction on a column-less buffer is not a supported operation;
  // the layer shuffle is, and leaves the column alone.
  RayBuffer pool;
  pool.Reset(4, false, RayBuffer::RecorderColumn::kNone);
  pool[0] = MakeRay(20);
  pool[1] = MakeRay(21);
  pool.SwapRay(0, 1);
  EXPECT_FLOAT_EQ(pool[0].w_, 21.0f);
  EXPECT_FALSE(pool.HasRecorders());
}


// =============== RayBuffer Tests ===============

TEST(RayBufferTest, DefaultConstruction) {
  RayBuffer buf;
  EXPECT_EQ(buf.capacity_, 0u);
  EXPECT_EQ(buf.size_, 0u);
  EXPECT_TRUE(buf.Empty());
  EXPECT_EQ(buf.rays(), nullptr);
}


TEST(RayBufferTest, CapacityConstruction) {
  RayBuffer buf(10);
  EXPECT_EQ(buf.capacity_, 10u);
  EXPECT_EQ(buf.size_, 0u);
  EXPECT_TRUE(buf.Empty());
  EXPECT_NE(buf.rays(), nullptr);
}


// EmplaceBack(RaySeg) has a strict-less-than guard: `if (size_ + 1 < capacity_)`.
// This means a buffer of capacity N can only hold N-1 elements (the last slot is
// never written). This test pins that quirk in place by name and assertion.
TEST(RayBufferTest, EmplaceBackLosesOneSlot) {
  RayBuffer buf(5);

  for (int i = 0; i < 4; i++) {
    buf.EmplaceBack(MakeRay(i), RaypathRecorder{});
  }
  EXPECT_EQ(buf.size_, 4u);
  EXPECT_FALSE(buf.Empty());
  EXPECT_FLOAT_EQ(buf[0].w_, 0.0f);
  EXPECT_FLOAT_EQ(buf[1].w_, 1.0f);
  EXPECT_FLOAT_EQ(buf[2].w_, 2.0f);
  EXPECT_FLOAT_EQ(buf[3].w_, 3.0f);

  // Guard rejects further writes; size and existing data must remain unchanged.
  buf.EmplaceBack(MakeRay(99), RaypathRecorder{});
  EXPECT_EQ(buf.size_, 4u);
  EXPECT_FLOAT_EQ(buf[0].w_, 0.0f);
  EXPECT_FLOAT_EQ(buf[3].w_, 3.0f);

  // Repeated guard hits should also leave existing data intact.
  for (int i = 0; i < 5; i++) {
    buf.EmplaceBack(MakeRay(88), RaypathRecorder{});
  }
  EXPECT_EQ(buf.size_, 4u);
  EXPECT_FLOAT_EQ(buf[0].w_, 0.0f);
  EXPECT_FLOAT_EQ(buf[3].w_, 3.0f);
}


TEST(RayBufferTest, EmplaceBackBatchOnEmptyDst) {
  RayBuffer src(10);
  for (int i = 0; i < 5; i++) {
    // Identifiable recorder per src element: face id = i+1 so the batch-copy
    // codepath has functional coverage — if recorders_[size_] = buffer.recorders_[i]
    // is silently dropped, RecorderAt(j).size_ stays 0 on dst and assertions fire.
    RaypathRecorder rec;
    rec << static_cast<lumice::IdType>(i + 1);
    src.EmplaceBack(MakeRay(i), rec);
  }
  EXPECT_EQ(src.size_, 5u);

  RayBuffer dst(10);
  dst.EmplaceBack(src, 1, 3);
  EXPECT_EQ(dst.size_, 3u);
  EXPECT_FLOAT_EQ(dst[0].w_, 1.0f);
  EXPECT_FLOAT_EQ(dst[1].w_, 2.0f);
  EXPECT_FLOAT_EQ(dst[2].w_, 3.0f);

  // Recorder content: dst[0..2] originate from src[1..3] → face ids 2/3/4.
  EXPECT_EQ(dst.RecorderAt(0).size_, 1u);
  EXPECT_EQ(dst.RecorderAt(0).data_[0], static_cast<uint8_t>(2));
  EXPECT_EQ(dst.RecorderAt(1).size_, 1u);
  EXPECT_EQ(dst.RecorderAt(1).data_[0], static_cast<uint8_t>(3));
  EXPECT_EQ(dst.RecorderAt(2).size_, 1u);
  EXPECT_EQ(dst.RecorderAt(2).data_[0], static_cast<uint8_t>(4));

  // Calling with kInfSize (size_t::max) must be clamped by buffer.size_,
  // not propagate as an overflow.
  RayBuffer dst2(10);
  dst2.EmplaceBack(src, 0, kInfSize);
  EXPECT_EQ(dst2.size_, 5u);  // clamped to src.size_
  EXPECT_FLOAT_EQ(dst2[0].w_, 0.0f);
  EXPECT_FLOAT_EQ(dst2[4].w_, 4.0f);

  // Recorder content: dst2[0..4] mirror src[0..4] → face ids 1..5.
  EXPECT_EQ(dst2.RecorderAt(0).size_, 1u);
  EXPECT_EQ(dst2.RecorderAt(0).data_[0], static_cast<uint8_t>(1));
  EXPECT_EQ(dst2.RecorderAt(4).size_, 1u);
  EXPECT_EQ(dst2.RecorderAt(4).data_[0], static_cast<uint8_t>(5));
}


// Contract-locking test for a known quirk in batch EmplaceBack:
//   end = std::min({ start + len, capacity_, buffer.size_ });
// uses `capacity_` as the upper bound rather than `capacity_ - size_`. When
// `dst` already contains data, this can cause writes past the allocated end.
//
// This test is DISABLED_ — GoogleTest will skip it but emit a "YOU HAVE 1
// DISABLED TEST" reminder. It serves as a regression anchor: when the quirk
// is fixed in a future task, removing the DISABLED_ prefix will validate
// the fix. DO NOT delete this test; it documents the current behavior and
// the pending fix.
TEST(RayBufferTest, DISABLED_EmplaceBackBatchOnNonEmptyDstQuirk) {
  // Intentionally not executed by default. To run manually:
  //   ./unit_test --gtest_also_run_disabled_tests --gtest_filter='*Quirk*'
  //
  // TODO: when sim_data.cpp's batch EmplaceBack is fixed to use
  //       `capacity_ - size_` as the upper bound, remove the DISABLED_ prefix
  //       and replace the FAIL with the assertions sketched below.
  //
  // Target post-fix scenario:
  //   RayBuffer src(10);
  //   for (int i = 0; i < 10; i++) src.EmplaceBack(MakeRay(i));
  //   // src can hold 9 (strict-less-than guard); src.size_ == 9.
  //
  //   RayBuffer dst(10);
  //   for (int i = 0; i < 6; i++) dst.EmplaceBack(MakeRay(100 + i));
  //   // dst.size_ == 6 (also constrained to capacity-1 = 9).
  //
  //   dst.EmplaceBack(src, 0, /*len=*/kInfSize);
  //   // After fix, end = min(start+len, capacity_-size_, src.size_) = min(_, 4, 9) = 4
  //   // i.e. only 4 elements are copied (filling dst to capacity-1 = 9 minus 1 reserved slot).
  //
  // Target assertions (uncomment when fix lands and DISABLED_ is removed):
  //   EXPECT_EQ(dst.size_, 9u);  // pre-existing 6 + 3 new (or whatever the
  //                              //   fixed bound permits without overflow)
  //   EXPECT_FLOAT_EQ(dst[5].w_, 105.0f);  // last pre-existing element intact
  //   EXPECT_FLOAT_EQ(dst[6].w_, 0.0f);    // first appended element from src
  //
  // Until the fix lands, this test fails loudly when run manually so nobody
  // mistakes the DISABLED state for "passing".
  FAIL() << "Quirk anchor: batch EmplaceBack on non-empty dst writes past "
            "capacity. Awaiting fix in a future task. See target assertions "
            "in the comment block above.";
}


TEST(RayBufferTest, ResetGrowsButNeverShrinks) {
  RayBuffer buf(5);
  for (int i = 0; i < 3; i++) {
    buf.EmplaceBack(MakeRay(i), RaypathRecorder{});
  }
  EXPECT_EQ(buf.size_, 3u);

  // Same capacity: size resets, capacity unchanged.
  buf.Reset(5);
  EXPECT_EQ(buf.size_, 0u);
  EXPECT_EQ(buf.capacity_, 5u);
  EXPECT_TRUE(buf.Empty());

  // Larger capacity: grows.
  buf.Reset(20);
  EXPECT_EQ(buf.size_, 0u);
  EXPECT_EQ(buf.capacity_, 20u);
  EXPECT_NE(buf.rays(), nullptr);

  // Smaller capacity: ignored, capacity stays at 20 (only-grows semantics).
  buf.Reset(3);
  EXPECT_EQ(buf.size_, 0u);
  EXPECT_EQ(buf.capacity_, 20u);
  EXPECT_TRUE(buf.Empty());

  // From a default-constructed (capacity=0) buffer, Reset(N) must allocate.
  RayBuffer empty_buf;
  EXPECT_EQ(empty_buf.capacity_, 0u);
  empty_buf.Reset(10);
  EXPECT_EQ(empty_buf.capacity_, 10u);
  EXPECT_EQ(empty_buf.size_, 0u);
  EXPECT_NE(empty_buf.rays(), nullptr);
}


TEST(RayBufferTest, IterationAndIndexing) {
  RayBuffer buf(5);
  for (int i = 0; i < 4; i++) {
    buf.EmplaceBack(MakeRay(i), RaypathRecorder{});
  }

  // begin/end pointer arithmetic equals size.
  EXPECT_EQ(buf.end() - buf.begin(), 4);

  // Range-based iteration sees all elements in order.
  float sum = 0.0f;
  for (const auto& r : buf) {
    sum += r.w_;
  }
  EXPECT_FLOAT_EQ(sum, 6.0f);  // 0+1+2+3

  // operator[] direct access matches iterated values.
  EXPECT_FLOAT_EQ(buf[0].w_, 0.0f);
  EXPECT_FLOAT_EQ(buf[3].w_, 3.0f);
}


// =============== RayBuffer copy/move (self-owned value semantics) ===============
//
// These tests pin the contract that SimData's four special members now delegate
// to (see sim_data.cpp). Removing or weakening any of them would re-introduce
// the hand-syncing surface that the #246.2 / #247.1 split fixed.

namespace {

// Helper: build a populated RayBuffer with size < capacity, identifiable
// rays + recorders. capacity=6 / size=4 mirrors the size != capacity shape
// used by MakePopulatedSimData so copy-by-capacity is exercised.
RayBuffer MakePopulatedRayBuffer() {
  RayBuffer buf(6);
  for (int i = 0; i < 4; i++) {
    RaypathRecorder rec;
    rec << static_cast<lumice::IdType>(i + 1);
    buf.EmplaceBack(MakeRay(i), rec);
  }
  return buf;
}

}  // namespace


TEST(RayBufferTest, CopyConstructDeepCopy) {
  auto src = MakePopulatedRayBuffer();
  RayBuffer dst(src);

  EXPECT_EQ(dst.capacity_, 6u);
  EXPECT_EQ(dst.size_, 4u);
  ASSERT_NE(dst.rays(), nullptr);
  EXPECT_NE(dst.rays(), src.rays()) << "deep copy expected: pointers must differ";

  for (size_t i = 0; i < 4; i++) {
    EXPECT_FLOAT_EQ(dst[i].w_, src[i].w_);
    EXPECT_EQ(dst.RecorderAt(i).size_, 1u);
    EXPECT_EQ(dst.RecorderAt(i).data_[0], static_cast<uint8_t>(i + 1));
  }

  // Deep copy independence: mutating dst must not affect src.
  dst[0].w_ = 999.0f;
  EXPECT_FLOAT_EQ(src[0].w_, 0.0f);

  // Edge case: copy of a default-constructed (capacity=0) buffer must not
  // dereference nullptr in the memcpy path.
  RayBuffer empty;
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization) — the copy IS the test subject
  RayBuffer dst_empty(empty);
  EXPECT_EQ(dst_empty.capacity_, 0u);
  EXPECT_EQ(dst_empty.size_, 0u);
  EXPECT_EQ(dst_empty.rays(), nullptr);
}


TEST(RayBufferTest, CopyAssignDeepCopy) {
  auto src = MakePopulatedRayBuffer();
  RayBuffer dst(3);  // Different initial capacity — exercises realloc path.
  dst = src;

  EXPECT_EQ(dst.capacity_, 6u);
  EXPECT_EQ(dst.size_, 4u);
  EXPECT_NE(dst.rays(), src.rays());
  for (size_t i = 0; i < 4; i++) {
    EXPECT_FLOAT_EQ(dst[i].w_, src[i].w_);
    EXPECT_EQ(dst.RecorderAt(i).data_[0], static_cast<uint8_t>(i + 1));
  }

  // Self-assignment guard — alias via reference to bypass -Wself-assign-overloaded.
  const size_t kSrcCap = src.capacity_;
  const size_t kSrcSize = src.size_;
  const float kRay0W = src[0].w_;
  RayBuffer& self_alias = src;
  self_alias = src;
  EXPECT_EQ(src.capacity_, kSrcCap);
  EXPECT_EQ(src.size_, kSrcSize);
  EXPECT_FLOAT_EQ(src[0].w_, kRay0W);
}


TEST(RayBufferTest, CopyAssignSelfAssignKeepsLongPath) {
  // Regression guard: copy-assign self must leave ray and long path intact.
  RayBuffer buf(4);
  buf.EmplaceBack(MakeRay(1), RaypathRecorder{});
  for (uint8_t i = 0; i < 20; i++) {
    buf.RecorderAppend(0, static_cast<lumice::IdType>(i + 1));
  }
  const RaypathRecorder before = buf.RecorderAt(0);
  ASSERT_EQ(before.size_, 20u);

  RayBuffer& self_alias = buf;
  self_alias = buf;

  EXPECT_EQ(buf.size_, 1u);
  EXPECT_FLOAT_EQ(buf[0].w_, 1.0f);
  EXPECT_EQ(buf.RecorderAt(0), before) << "self-assign must preserve the path";
}

TEST(RayBufferTest, MoveConstructTransfersOwnership) {
  auto src = MakePopulatedRayBuffer();
  RaySeg* src_rays_ptr = src.rays();
  const RaypathRecorder* src_rec_ptr = &src.RecorderAt(0);

  RayBuffer dst(std::move(src));

  EXPECT_EQ(dst.capacity_, 6u);
  EXPECT_EQ(dst.size_, 4u);
  EXPECT_EQ(dst.rays(), src_rays_ptr) << "ownership transfer expected (no copy)";
  EXPECT_EQ(&dst.RecorderAt(0), src_rec_ptr) << "recorders_ ownership transfer expected";

  // Moved-from source zeroed by RayBuffer move ctor.
  EXPECT_EQ(src.capacity_, 0u);
  EXPECT_EQ(src.size_, 0u);
  EXPECT_EQ(src.rays_, nullptr);
  EXPECT_EQ(src.recorders_, nullptr);
}


TEST(RayBufferTest, MoveAssignTransfersOwnership) {
  auto src = MakePopulatedRayBuffer();
  RaySeg* src_rays_ptr = src.rays();
  RayBuffer dst(3);
  dst = std::move(src);

  EXPECT_EQ(dst.capacity_, 6u);
  EXPECT_EQ(dst.size_, 4u);
  EXPECT_EQ(dst.rays(), src_rays_ptr);
  EXPECT_EQ(src.capacity_, 0u);
  EXPECT_EQ(src.size_, 0u);
  EXPECT_EQ(src.rays_, nullptr);

  // Self-move-assignment must preserve all fields (source code has &other == this guard).
  auto self = MakePopulatedRayBuffer();
  const size_t kCap = self.capacity_;
  const size_t kSize = self.size_;
  RaySeg* snap_ptr = self.rays();
  const float kRay0W = self[0].w_;

  RayBuffer& self_ref = self;
  self_ref = std::move(self);

  EXPECT_EQ(self.capacity_, kCap);
  EXPECT_EQ(self.size_, kSize);
  EXPECT_EQ(self.rays(), snap_ptr);
  EXPECT_FLOAT_EQ(self[0].w_, kRay0W);
}


TEST(RayBufferTest, EmplaceBackBatchCopiesLongPathVerbatim) {
  // Build src: add one ray, then grow its recorder to 20 faces.
  RayBuffer src(4);
  src.EmplaceBack(MakeRay(7), RaypathRecorder{});
  for (uint8_t i = 0; i < 20; i++) {
    src.RecorderAppend(0, static_cast<lumice::IdType>(i + 1));
  }
  ASSERT_EQ(src.size_, 1u);
  ASSERT_EQ(src.RecorderAt(0).size_, 20u) << "precondition: a path past the old inline boundary";

  // EmplaceBack via the buffer-to-buffer overload copies slot 0 into dst.
  RayBuffer dst(4);
  dst.EmplaceBack(src, 0, 1);

  ASSERT_EQ(dst.size_, 1u);
  ASSERT_NE(&dst.RecorderAt(0), &src.RecorderAt(0)) << "dst must be independent of src";
  EXPECT_EQ(dst.RecorderAt(0), src.RecorderAt(0)) << "the long path must be faithfully copied";
  src.RecorderAppend(0, static_cast<lumice::IdType>(99));
  EXPECT_EQ(dst.RecorderAt(0).size_, 20u) << "a later hit on src is not dst's";
}

// =============== RayBuffer Component Mask Tests (task-331.1) ===============
//
// Coverage mirrors RayBufferTest/RayBufferRecorderTest above: components_ is a
// new parallel array (raypath-color foundation, T1) carrying a uint64 bitmask
// per ray across MS layers. Phase-1 leaves every runtime-produced value at 0;
// these tests only lock down the *transport* contract (storage / copy / move /
// fan-out / Reset), not any bit-production semantics — that is T2's job.

TEST(RayBufferComponentTest, DefaultConstructionAllZero) {
  RayBuffer buf(5);
  for (size_t i = 0; i < 5; i++) {
    EXPECT_EQ(buf.ComponentAt(i), 0u) << "slot " << i << " not zero on construction";
  }
}

TEST(RayBufferComponentTest, SetComponentRoundTrip) {
  RayBuffer buf(4);
  constexpr uint64_t kMarker = 0x0102030405060708ull;
  buf.SetComponent(2, kMarker);
  EXPECT_EQ(buf.ComponentAt(2), kMarker);
  // Untouched slots remain 0 — SetComponent must not have side effects on
  // neighboring slots.
  EXPECT_EQ(buf.ComponentAt(0), 0u);
  EXPECT_EQ(buf.ComponentAt(1), 0u);
  EXPECT_EQ(buf.ComponentAt(3), 0u);
}

TEST(RayBufferComponentTest, ComponentFanOutCopiesToBothChildSlots) {
  RayBuffer src(4);
  RayBuffer dst(8);
  constexpr uint64_t kMarker = 0xAABBCCDD11223344ull;
  src.SetComponent(1, kMarker);

  dst.ComponentFanOut(src, /*src_idx=*/1, /*dst0=*/2, /*dst1=*/3);

  EXPECT_EQ(dst.ComponentAt(2), kMarker) << "dst0 must inherit src's mask";
  EXPECT_EQ(dst.ComponentAt(3), kMarker) << "dst1 must inherit src's mask";
  // Fan-out must not disturb unrelated slots.
  EXPECT_EQ(dst.ComponentAt(0), 0u);
  EXPECT_EQ(dst.ComponentAt(1), 0u);
}

namespace {

// Helper: build a RayBuffer with 4 populated rays (rays_ + recorders_, mirrors
// MakePopulatedRayBuffer above) AND distinct nonzero component values per
// slot, for copy/move independence testing.
RayBuffer MakePopulatedComponentBuffer() {
  RayBuffer buf(6);  // capacity 6, size 4 — mirrors MakePopulatedRayBuffer's shape
  for (int i = 0; i < 4; i++) {
    RaypathRecorder rec;
    rec << static_cast<lumice::IdType>(i + 1);
    buf.EmplaceBack(MakeRay(i), rec);
  }
  for (size_t i = 0; i < 4; i++) {
    buf.SetComponent(i, 0x1000000000000000ull + i);
  }
  return buf;
}

}  // namespace

TEST(RayBufferComponentTest, CopyConstructDeepCopy) {
  auto src = MakePopulatedComponentBuffer();
  RayBuffer dst(src);

  for (size_t i = 0; i < 4; i++) {
    EXPECT_EQ(dst.ComponentAt(i), src.ComponentAt(i)) << "slot " << i;
  }

  // Deep-copy independence: mutating dst must not affect src.
  dst.SetComponent(0, 0xFFFFFFFFFFFFFFFFull);
  EXPECT_EQ(src.ComponentAt(0), 0x1000000000000000ull) << "component mask not deep-copied";
}

TEST(RayBufferComponentTest, CopyAssignDeepCopy) {
  auto src = MakePopulatedComponentBuffer();
  RayBuffer dst(3);  // Different initial capacity — exercises the realloc path.
  dst = src;

  for (size_t i = 0; i < 4; i++) {
    EXPECT_EQ(dst.ComponentAt(i), src.ComponentAt(i)) << "slot " << i;
  }

  dst.SetComponent(1, 0xFFFFFFFFFFFFFFFFull);
  EXPECT_EQ(src.ComponentAt(1), 0x1000000000000001ull) << "component mask not deep-assigned";
}

TEST(RayBufferComponentTest, MoveConstructTransfersOwnership) {
  auto src = MakePopulatedComponentBuffer();
  const uint64_t* src_components_ptr = src.components_.get();

  RayBuffer dst(std::move(src));

  EXPECT_EQ(dst.components_.get(), src_components_ptr) << "ownership transfer expected (no copy)";
  EXPECT_EQ(dst.ComponentAt(2), 0x1000000000000002ull);

  // Moved-from source: components_ ownership transferred out (nullptr).
  EXPECT_EQ(src.components_, nullptr);
}

TEST(RayBufferComponentTest, MoveAssignTransfersOwnership) {
  auto src = MakePopulatedComponentBuffer();
  const uint64_t* src_components_ptr = src.components_.get();
  RayBuffer dst(3);  // Different initial capacity.
  dst = std::move(src);

  EXPECT_EQ(dst.components_.get(), src_components_ptr);
  EXPECT_EQ(dst.ComponentAt(3), 0x1000000000000003ull);
  EXPECT_EQ(src.components_, nullptr);
}

TEST(RayBufferComponentTest, ResetGrowNewCapacityUsableNotGuaranteedZero) {
  RayBuffer buf(3);
  buf.SetComponent(0, 0x1111111111111111ull);
  buf.SetComponent(1, 0x2222222222222222ull);

  // Same-capacity Reset(): components_ is NOT reallocated, so old values
  // survive untouched. This mirrors the recorder contract already pinned by
  // RayBufferRecorderTest.ResetReusesSlotsAndTheNextPathStartsClean above —
  // Reset() only rewinds size_; it makes no promise about zeroing per-ray
  // payload arrays. The mask reset for MS-layer entry is InitRayFirstMs's
  // explicit job (simulator.cpp step 1.4), not Reset()'s.
  buf.Reset(3);
  EXPECT_EQ(buf.ComponentAt(0), 0x1111111111111111ull)
      << "Reset(same capacity) does not guarantee zeroing — this is expected, not a bug";
  EXPECT_EQ(buf.ComponentAt(1), 0x2222222222222222ull);

  // Growing capacity reallocates components_ from scratch (make_unique
  // value-initialises to all-zero), but that is an incidental consequence of
  // reallocation, not a documented zeroing guarantee of Reset() itself. What
  // this assertion actually locks down: the newly-grown capacity is usable
  // (writable/readable without crashing).
  buf.Reset(10);
  ASSERT_EQ(buf.capacity_, 10u);
  buf.SetComponent(9, 0x3333333333333333ull);
  EXPECT_EQ(buf.ComponentAt(9), 0x3333333333333333ull) << "grown capacity slot must be usable";
}


// =============== SimData Tests ===============

TEST(SimDataTest, CopyConstructDeepCopy) {
  auto original = MakePopulatedSimData();
  SimData copy(original);

  // Scalar field assertions, each with a failure message identifying which
  // field was missed (helps catch the "manual copy missed a field" bug class).
  EXPECT_FLOAT_EQ(copy.curr_wl_, 550.0f) << "curr_wl_ not copied";
  EXPECT_EQ(copy.generation_, 42u) << "generation_ not copied";
  EXPECT_EQ(copy.root_ray_count_, 7u) << "root_ray_count_ not copied";
  EXPECT_FLOAT_EQ(copy.emitted_energy_, 615.375f) << "emitted_energy_ not copied";

  EXPECT_EQ(copy.ray_seg_count_, 5u) << "ray_seg_count_ not copied";

  // Vector field equality.
  EXPECT_EQ(copy.outgoing_d_, original.outgoing_d_);
  EXPECT_EQ(copy.outgoing_w_, original.outgoing_w_);
  EXPECT_EQ(copy.outgoing_wl_, original.outgoing_wl_);                // scrum-268.8 (DR-3)
  EXPECT_EQ(copy.outgoing_component_, original.outgoing_component_);  // task-331.1
  EXPECT_EQ(copy.outgoing_chain_id_, original.outgoing_chain_id_) << "outgoing_chain_id_ not copied";
  ASSERT_EQ(copy.chain_id_table_delta_.size(), 1u) << "chain_id_table_delta_ not copied";
  EXPECT_EQ(copy.chain_id_table_delta_[0].segment, (std::vector<lumice::IdType>{ 3, 5 }));
  EXPECT_EQ(copy.producer_effective_seed_, 0xC0FFEEu) << "producer_effective_seed_ not copied";
  EXPECT_EQ(copy.chain_id_overflow_count_, 0xBEEFu) << "chain_id_overflow_count_ not copied";
  EXPECT_EQ(copy.crystals_.size(), original.crystals_.size());
  ASSERT_EQ(copy.exit_records_.size(), original.exit_records_.size());
  EXPECT_EQ(copy.exit_records_[0].crystal_id, 7u);
  EXPECT_EQ(copy.exit_records_[0].path.size_, 2u);
  EXPECT_EQ(copy.exit_records_[0].path.data_[1], 5u);
  EXPECT_EQ(copy.exit_records_[1].ms_layer_idx, 1u);
  EXPECT_EQ(copy.xyz_pixel_data_, original.xyz_pixel_data_);  // S1 device-fused
  EXPECT_EQ(copy.xyz_pixel_data_far_, original.xyz_pixel_data_far_) << "xyz_pixel_data_far_ not copied";
  EXPECT_EQ(copy.xyz_landed_weight_, original.xyz_landed_weight_);
  EXPECT_EQ(copy.lane_pixel_data_, original.lane_pixel_data_);  // task-358.1 Step 4
  EXPECT_EQ(copy.lane_class_count_, 2u) << "lane_class_count_ not copied";
  EXPECT_EQ(copy.anchor_y_pixel_data_, original.anchor_y_pixel_data_) << "anchor_y_pixel_data_ not copied";
  EXPECT_EQ(copy.stochastic_crystal_sample_count_, 4u) << "stochastic_crystal_sample_count_ not copied";
  EXPECT_EQ(copy.deterministic_crystal_count_, 9u) << "deterministic_crystal_count_ not copied";
  EXPECT_EQ(copy.stochastic_orientation_sample_count_, 6400u) << "stochastic_orientation_sample_count_ not copied";
  EXPECT_EQ(copy.deterministic_orientation_count_, 3u) << "deterministic_orientation_count_ not copied";
  EXPECT_EQ(copy.sim_scene_credit_, 11u) << "sim_scene_credit_ not copied";  // scrum-312
  EXPECT_EQ(copy.color_degrade_counts_.symmetry_group_overflow, 5u) << "color_degrade symmetry not copied";
  EXPECT_EQ(copy.color_degrade_counts_.or_summand_overflow, 6u) << "color_degrade or_summand not copied";
  EXPECT_EQ(copy.color_degrade_counts_.color_class_overflow, 7u) << "color_degrade color_class not copied";
  // Worker-side projection sidecar propagation.
  EXPECT_EQ(copy.transmission_, original.transmission_);
  ASSERT_EQ(copy.projected_.size(), 2u) << "projected_ not copied";
  EXPECT_EQ(copy.projected_[0].main_pixel_, original.projected_[0].main_pixel_);
  EXPECT_EQ(copy.projected_[0].overlap_pixel_, original.projected_[0].overlap_pixel_);
  EXPECT_FLOAT_EQ(copy.projected_[0].landed_weight_, 0.7f);
  EXPECT_EQ(copy.projected_[1].main_component_, original.projected_[1].main_component_);
  EXPECT_EQ(copy.anchor_projected_pixel_, original.anchor_projected_pixel_) << "anchor_projected_pixel_ not copied";
  EXPECT_EQ(copy.anchor_projected_y_, original.anchor_projected_y_) << "anchor_projected_y_ not copied";

  // Deep copy independence — each pointer/container field independently.
  // (ray_seg_count_ is a scalar: value semantics, nothing to alias.)
  copy.outgoing_d_.clear();
  EXPECT_EQ(original.outgoing_d_.size(), 6u) << "outgoing_d_ not deep-copied";

  copy.outgoing_w_.clear();
  EXPECT_EQ(original.outgoing_w_.size(), 2u) << "outgoing_w_ not deep-copied";

  copy.outgoing_wl_.clear();
  EXPECT_EQ(original.outgoing_wl_.size(), 2u) << "outgoing_wl_ not deep-copied";

  copy.outgoing_component_.clear();
  EXPECT_EQ(original.outgoing_component_.size(), 2u) << "outgoing_component_ not deep-copied";

  copy.outgoing_chain_id_.clear();
  EXPECT_EQ(original.outgoing_chain_id_.size(), 2u) << "outgoing_chain_id_ not deep-copied";
  copy.chain_id_table_delta_.clear();
  EXPECT_EQ(original.chain_id_table_delta_.size(), 1u) << "chain_id_table_delta_ not deep-copied";

  copy.lane_pixel_data_.clear();
  EXPECT_EQ(original.lane_pixel_data_.size(), 2u) << "lane_pixel_data_ not deep-copied";
  copy.xyz_pixel_data_.clear();
  EXPECT_EQ(original.xyz_pixel_data_.size(), 2u) << "xyz_pixel_data_ not deep-copied";
  copy.xyz_landed_weight_.clear();
  EXPECT_EQ(original.xyz_landed_weight_.size(), 2u) << "xyz_landed_weight_ not deep-copied";

  copy.anchor_y_pixel_data_.clear();
  EXPECT_EQ(original.anchor_y_pixel_data_.size(), 3u) << "anchor_y_pixel_data_ not deep-copied";

  copy.exit_records_.clear();
  EXPECT_EQ(original.exit_records_.size(), 2u) << "exit_records_ not deep-copied";

  copy.crystals_.clear();
  EXPECT_EQ(original.crystals_.size(), 1u) << "crystals_ not deep-copied";

  copy.projected_.clear();
  EXPECT_EQ(original.projected_.size(), 2u) << "projected_ not deep-copied";
  copy.anchor_projected_pixel_.clear();
  EXPECT_EQ(original.anchor_projected_pixel_.size(), 3u) << "anchor_projected_pixel_ not deep-copied";
}


TEST(SimDataTest, CopyAssignmentDeepCopy) {
  auto original = MakePopulatedSimData();
  SimData target;
  // Non-default prior value so the assignment has to overwrite, not merely
  // leave the default in place.
  target.ray_seg_count_ = 3;
  target = original;

  // Field completeness (mirror of copy ctor test).
  EXPECT_FLOAT_EQ(target.curr_wl_, 550.0f) << "curr_wl_ not assigned";
  EXPECT_EQ(target.generation_, 42u) << "generation_ not assigned";
  EXPECT_EQ(target.root_ray_count_, 7u) << "root_ray_count_ not assigned";
  EXPECT_FLOAT_EQ(target.emitted_energy_, 615.375f) << "emitted_energy_ not assigned";
  EXPECT_EQ(target.ray_seg_count_, 5u) << "ray_seg_count_ not assigned";
  EXPECT_EQ(target.outgoing_d_, original.outgoing_d_);
  EXPECT_EQ(target.outgoing_w_, original.outgoing_w_);
  EXPECT_EQ(target.outgoing_wl_, original.outgoing_wl_);                // scrum-268.8 (DR-3)
  EXPECT_EQ(target.outgoing_component_, original.outgoing_component_);  // task-331.1
  EXPECT_EQ(target.outgoing_chain_id_, original.outgoing_chain_id_) << "outgoing_chain_id_ not assigned";
  ASSERT_EQ(target.chain_id_table_delta_.size(), 1u) << "chain_id_table_delta_ not assigned";
  EXPECT_EQ(target.chain_id_table_delta_[0].id, 8u);
  EXPECT_EQ(target.producer_effective_seed_, 0xC0FFEEu) << "producer_effective_seed_ not assigned";
  EXPECT_EQ(target.chain_id_overflow_count_, 0xBEEFu) << "chain_id_overflow_count_ not assigned";
  EXPECT_EQ(target.crystals_.size(), 1u);
  ASSERT_EQ(target.exit_records_.size(), 2u);
  EXPECT_EQ(target.exit_records_[0].crystal_id, 7u);
  EXPECT_EQ(target.xyz_pixel_data_, original.xyz_pixel_data_);  // S1 device-fused
  EXPECT_EQ(target.xyz_pixel_data_far_, original.xyz_pixel_data_far_) << "xyz_pixel_data_far_ not copy-assigned";
  EXPECT_EQ(target.xyz_landed_weight_, original.xyz_landed_weight_);
  EXPECT_EQ(target.lane_pixel_data_, original.lane_pixel_data_);  // task-358.1 Step 4
  EXPECT_EQ(target.lane_class_count_, 2u) << "lane_class_count_ not assigned";
  EXPECT_EQ(target.anchor_y_pixel_data_, original.anchor_y_pixel_data_) << "anchor_y_pixel_data_ not assigned";
  EXPECT_EQ(target.stochastic_crystal_sample_count_, 4u) << "stochastic_crystal_sample_count_ not assigned";
  EXPECT_EQ(target.deterministic_crystal_count_, 9u) << "deterministic_crystal_count_ not assigned";
  EXPECT_EQ(target.stochastic_orientation_sample_count_, 6400u) << "stochastic_orientation_sample_count_ not assigned";
  EXPECT_EQ(target.deterministic_orientation_count_, 3u) << "deterministic_orientation_count_ not assigned";
  EXPECT_EQ(target.sim_scene_credit_, 11u) << "sim_scene_credit_ not assigned";  // scrum-312
  EXPECT_EQ(target.color_degrade_counts_.symmetry_group_overflow, 5u) << "color_degrade symmetry not assigned";
  EXPECT_EQ(target.color_degrade_counts_.or_summand_overflow, 6u) << "color_degrade or_summand not assigned";
  EXPECT_EQ(target.color_degrade_counts_.color_class_overflow, 7u) << "color_degrade color_class not assigned";
  // Worker-side projection sidecar propagation.
  EXPECT_EQ(target.transmission_, original.transmission_);
  ASSERT_EQ(target.projected_.size(), 2u) << "projected_ not assigned";
  EXPECT_EQ(target.projected_[0].main_pixel_, original.projected_[0].main_pixel_);
  EXPECT_EQ(target.anchor_projected_pixel_, original.anchor_projected_pixel_) << "anchor_projected_pixel_ not assigned";

  // Deep copy independence.
  target.exit_records_.clear();
  EXPECT_EQ(original.exit_records_.size(), 2u) << "exit_records_ not deep-assigned";
  target.crystals_.clear();
  EXPECT_EQ(original.crystals_.size(), 1u) << "crystals_ not deep-assigned";
  target.projected_.clear();
  EXPECT_EQ(original.projected_.size(), 2u) << "projected_ not deep-assigned";
  target.anchor_projected_pixel_.clear();
  EXPECT_EQ(original.anchor_projected_pixel_.size(), 3u) << "anchor_projected_pixel_ not deep-assigned";

  // Self-assignment must preserve all fields (source code has &other == this guard).
  // Snapshot → self-assign → assert preservation (NOT assert clearing).
  // Use an alias reference to bypass -Wself-assign-overloaded.
  auto orig = MakePopulatedSimData();
  const float kSnapCurrWl = orig.curr_wl_;
  const uint64_t kSnapGen = orig.generation_;
  const size_t kSnapRoot = orig.root_ray_count_;
  const float kSnapEmitted = orig.emitted_energy_;
  const size_t kSnapRaySegCount = orig.ray_seg_count_;
  const size_t kSnapCrystalsSize = orig.crystals_.size();

  SimData& self_alias = orig;
  self_alias = orig;

  EXPECT_FLOAT_EQ(orig.curr_wl_, kSnapCurrWl);
  EXPECT_EQ(orig.generation_, kSnapGen);
  EXPECT_EQ(orig.root_ray_count_, kSnapRoot);
  EXPECT_FLOAT_EQ(orig.emitted_energy_, kSnapEmitted);
  EXPECT_EQ(orig.ray_seg_count_, kSnapRaySegCount);
  EXPECT_EQ(orig.crystals_.size(), kSnapCrystalsSize);
}


TEST(SimDataTest, MoveConstructTransfersOwnership) {
  auto original = MakePopulatedSimData();

  SimData moved(std::move(original));

  EXPECT_EQ(moved.ray_seg_count_, 5u) << "ray_seg_count_ not moved";
  EXPECT_FLOAT_EQ(moved.curr_wl_, 550.0f);
  EXPECT_EQ(moved.generation_, 42u);
  EXPECT_EQ(moved.root_ray_count_, 7u);
  EXPECT_FLOAT_EQ(moved.emitted_energy_, 615.375f);
  EXPECT_EQ(moved.outgoing_d_.size(), 6u);
  EXPECT_EQ(moved.outgoing_w_.size(), 2u);
  EXPECT_EQ(moved.outgoing_component_.size(), 2u);  // task-331.1
  EXPECT_EQ(moved.outgoing_chain_id_.size(), 2u) << "outgoing_chain_id_ not moved";
  EXPECT_EQ(moved.chain_id_table_delta_.size(), 1u) << "chain_id_table_delta_ not moved";
  EXPECT_EQ(moved.producer_effective_seed_, 0xC0FFEEu) << "producer_effective_seed_ not moved";
  EXPECT_EQ(moved.chain_id_overflow_count_, 0xBEEFu) << "chain_id_overflow_count_ not moved";
  EXPECT_EQ(moved.exit_records_.size(), 2u);
  EXPECT_EQ(moved.crystals_.size(), 1u);
  ASSERT_EQ(moved.xyz_pixel_data_.size(), 2u);  // S1 device-fused, one plane per renderer
  EXPECT_EQ(moved.xyz_pixel_data_[1].size(), 3u);
  ASSERT_EQ(moved.xyz_pixel_data_far_.size(), 2u) << "xyz_pixel_data_far_ not moved";
  EXPECT_FLOAT_EQ(moved.xyz_pixel_data_far_[0][1], 0.02f);
  ASSERT_EQ(moved.xyz_landed_weight_.size(), 2u);
  EXPECT_FLOAT_EQ(moved.xyz_landed_weight_[1], 2.5f);
  ASSERT_EQ(moved.lane_pixel_data_.size(), 2u);  // device-side Y lanes, one region per renderer
  EXPECT_EQ(moved.lane_pixel_data_[0].size(), 4u);
  EXPECT_EQ(moved.lane_class_count_, 2u) << "lane_class_count_ not moved";
  EXPECT_EQ(moved.anchor_y_pixel_data_.size(), 3u) << "anchor_y_pixel_data_ not moved";
  EXPECT_EQ(moved.stochastic_crystal_sample_count_, 4u) << "stochastic_crystal_sample_count_ not moved";
  EXPECT_EQ(moved.deterministic_crystal_count_, 9u) << "deterministic_crystal_count_ not moved";
  EXPECT_EQ(moved.stochastic_orientation_sample_count_, 6400u) << "stochastic_orientation_sample_count_ not moved";
  EXPECT_EQ(moved.deterministic_orientation_count_, 3u) << "deterministic_orientation_count_ not moved";
  EXPECT_EQ(moved.sim_scene_credit_, 11u) << "sim_scene_credit_ not moved";  // scrum-312
  EXPECT_EQ(moved.color_degrade_counts_.symmetry_group_overflow, 5u) << "color_degrade symmetry not moved";
  EXPECT_EQ(moved.color_degrade_counts_.or_summand_overflow, 6u) << "color_degrade or_summand not moved";
  EXPECT_EQ(moved.color_degrade_counts_.color_class_overflow, 7u) << "color_degrade color_class not moved";
  // Worker-side projection sidecar propagation.
  EXPECT_TRUE(moved.transmission_);
  EXPECT_FALSE(original.transmission_);
  ASSERT_EQ(moved.projected_.size(), 2u) << "projected_ not moved";
  EXPECT_EQ(moved.projected_[0].main_pixel_.size(), 2u);
  EXPECT_FLOAT_EQ(moved.projected_[1].main_w_[0], 0.9f);
  ASSERT_EQ(moved.anchor_projected_pixel_.size(), 3u) << "anchor_projected_pixel_ not moved";
  EXPECT_FLOAT_EQ(moved.anchor_projected_y_[2], 0.7f);

  // Moved-from source contract — two categories:
  // (a) std::vector members are moved-from. The C++ standard only guarantees
  // "valid but unspecified" state, but libc++/libstdc++ both leave them empty.
  // This assertion locks the current observed behavior; if migrating to MSVC
  // STL or a future libc++ change, this may need to be relaxed.
  EXPECT_TRUE(original.crystals_.empty());
  EXPECT_TRUE(original.outgoing_d_.empty());
  EXPECT_TRUE(original.outgoing_w_.empty());
  EXPECT_TRUE(original.outgoing_component_.empty());  // task-331.1
  EXPECT_TRUE(original.outgoing_chain_id_.empty());
  EXPECT_TRUE(original.chain_id_table_delta_.empty());
  EXPECT_TRUE(original.exit_records_.empty());
  // task-358.1 Step 4 (code-review-01 Suggestion #3): pin the same
  // "moved-from empty, not merely target-correct" invariant this comment
  // block already exercises for the other vector fields — a copy instead of
  // std::move on lane_pixel_data_ would still pass the `moved.` assertions
  // above (this is exactly the "same move-assign trap as outgoing_wl_" the
  // Step 4 comment at sim_data.cpp warns about).
  EXPECT_TRUE(original.lane_pixel_data_.empty());
  EXPECT_TRUE(original.anchor_y_pixel_data_.empty());
  EXPECT_TRUE(original.projected_.empty());  // same move-assign trap
  EXPECT_TRUE(original.anchor_projected_pixel_.empty());

  // (b) POD scalar fields are NOT reset on move — this is the current
  // contract, and ray_seg_count_ joined that category when the ray buffer
  // stopped travelling on SimData. We deliberately do NOT assert
  // curr_wl_/generation_/ray_seg_count_/etc. to be zero. Future refactors that change this behavior should update both
  // sim_data.cpp and this comment.
}


TEST(SimDataTest, MoveAssignAndSelfMove) {
  // Normal move-assignment.
  auto src = MakePopulatedSimData();
  SimData dst;
  dst.ray_seg_count_ = 3;  // Non-default prior value; the move must overwrite it.
  dst = std::move(src);

  EXPECT_EQ(dst.ray_seg_count_, 5u) << "ray_seg_count_ not move-assigned";
  EXPECT_FLOAT_EQ(dst.curr_wl_, 550.0f);
  EXPECT_EQ(dst.generation_, 42u);
  EXPECT_EQ(dst.crystals_.size(), 1u);
  EXPECT_EQ(dst.stochastic_crystal_sample_count_, 4u) << "stochastic_crystal_sample_count_ not move-assigned";
  EXPECT_EQ(dst.deterministic_crystal_count_, 9u) << "deterministic_crystal_count_ not move-assigned";
  EXPECT_EQ(dst.stochastic_orientation_sample_count_, 6400u)
      << "stochastic_orientation_sample_count_ not move-assigned";
  EXPECT_EQ(dst.deterministic_orientation_count_, 3u) << "deterministic_orientation_count_ not move-assigned";
  EXPECT_EQ(dst.sim_scene_credit_, 11u) << "sim_scene_credit_ not move-assigned";  // scrum-312
  EXPECT_FLOAT_EQ(dst.emitted_energy_, 615.375f) << "emitted_energy_ not move-assigned";
  EXPECT_EQ(dst.color_degrade_counts_.symmetry_group_overflow, 5u) << "color_degrade symmetry not move-assigned";
  EXPECT_EQ(dst.color_degrade_counts_.or_summand_overflow, 6u) << "color_degrade or_summand not move-assigned";
  EXPECT_EQ(dst.color_degrade_counts_.color_class_overflow, 7u) << "color_degrade color_class not move-assigned";
  // task-331.1: the outgoing_wl_ move-assign trap (scrum-268.8) is the closest
  // precedent — assert outgoing_component_ survives move-assign so we don't
  // repeat that failure mode.
  ASSERT_EQ(dst.outgoing_component_.size(), 2u) << "outgoing_component_ not move-assigned";
  EXPECT_EQ(dst.outgoing_component_[0], 0x0102030405060708ull);
  EXPECT_EQ(dst.outgoing_component_[1], 0x1122334455667788ull);
  // Raypath-analysis foundation: same trap, same path, both fields.
  ASSERT_EQ(dst.outgoing_chain_id_.size(), 2u) << "outgoing_chain_id_ not move-assigned";
  EXPECT_EQ(dst.outgoing_chain_id_[1], 8u);
  ASSERT_EQ(dst.chain_id_table_delta_.size(), 1u) << "chain_id_table_delta_ not move-assigned";
  EXPECT_EQ(dst.chain_id_table_delta_[0].parent_id, 3u);
  EXPECT_EQ(dst.producer_effective_seed_, 0xC0FFEEu) << "producer_effective_seed_ not move-assigned";
  EXPECT_EQ(dst.chain_id_overflow_count_, 0xBEEFu) << "chain_id_overflow_count_ not move-assigned";
  // task-358.1 Step 4: lane_pixel_data_ move-assign coverage (same failure
  // mode as outgoing_wl_ / outgoing_component_).
  ASSERT_EQ(dst.lane_pixel_data_.size(), 2u) << "lane_pixel_data_ not move-assigned";
  ASSERT_EQ(dst.lane_pixel_data_[0].size(), 4u);
  EXPECT_FLOAT_EQ(dst.lane_pixel_data_[0][0], 0.11f);
  EXPECT_EQ(dst.lane_class_count_, 2u) << "lane_class_count_ not move-assigned";
  // The per-renderer XYZ planes + landed weights ride the same move-assign path.
  ASSERT_EQ(dst.xyz_pixel_data_.size(), 2u) << "xyz_pixel_data_ not move-assigned";
  EXPECT_FLOAT_EQ(dst.xyz_pixel_data_[1][0], 0.4f);
  ASSERT_EQ(dst.xyz_pixel_data_far_.size(), 2u) << "xyz_pixel_data_far_ not move-assigned";
  EXPECT_FLOAT_EQ(dst.xyz_pixel_data_far_[0][2], 0.03f);
  ASSERT_EQ(dst.xyz_landed_weight_.size(), 2u) << "xyz_landed_weight_ not move-assigned";
  EXPECT_FLOAT_EQ(dst.xyz_landed_weight_[1], 2.5f);
  // The anchor plane rides the same path: this is the move-assign the consumer queue
  // actually performs, so a plain copy here would drop it on exactly the GPU backends
  // that produce one.
  ASSERT_EQ(dst.anchor_y_pixel_data_.size(), 3u) << "anchor_y_pixel_data_ not move-assigned";
  EXPECT_FLOAT_EQ(dst.anchor_y_pixel_data_[0], 1.5f);
  // The worker-side projection sidecars ride the same move-assign path — the failure mode
  // this whole test guards against.
  EXPECT_TRUE(dst.transmission_);
  EXPECT_FALSE(src.transmission_);
  ASSERT_EQ(dst.projected_.size(), 2u) << "projected_ not move-assigned";
  EXPECT_EQ(dst.projected_[0].overlap_component_[0], 0x03ull);
  ASSERT_EQ(dst.anchor_projected_pixel_.size(), 3u) << "anchor_projected_pixel_ not move-assigned";

  // Source moved-from state.
  EXPECT_TRUE(src.crystals_.empty());
  // task-358.1 Step 4 (code-review-01 Suggestion #3): same rationale as
  // MoveConstructTransfersOwnership above.
  EXPECT_TRUE(src.lane_pixel_data_.empty());
  EXPECT_TRUE(src.anchor_y_pixel_data_.empty());
  EXPECT_TRUE(src.projected_.empty());
  EXPECT_TRUE(src.anchor_projected_pixel_.empty());

  // Self-move-assignment must preserve all fields (source code has
  // &other == this guard). Snapshot → self-move → assert preservation.
  auto self = MakePopulatedSimData();
  const float kSnapCurrWl = self.curr_wl_;
  const uint64_t kSnapGen = self.generation_;
  const size_t kSnapRaySegCount = self.ray_seg_count_;
  const size_t kSnapOutgoingWSize = self.outgoing_w_.size();
  const float kSnapEmitted = self.emitted_energy_;
  const size_t kSnapCrystalsSize = self.crystals_.size();

  // Use an alias reference to bypass -Wself-move warning.
  SimData& self_ref = self;
  self_ref = std::move(self);

  EXPECT_FLOAT_EQ(self.curr_wl_, kSnapCurrWl);
  EXPECT_EQ(self.generation_, kSnapGen);
  EXPECT_EQ(self.ray_seg_count_, kSnapRaySegCount);
  EXPECT_EQ(self.outgoing_w_.size(), kSnapOutgoingWSize);
  EXPECT_FLOAT_EQ(self.emitted_energy_, kSnapEmitted);
  EXPECT_EQ(self.crystals_.size(), kSnapCrystalsSize);
}
