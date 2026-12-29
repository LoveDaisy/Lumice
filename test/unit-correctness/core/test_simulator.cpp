#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "config/filter_config.hpp"
#include "config/light_config.hpp"
#include "config/proj_config.hpp"
#include "config/sim_data.hpp"
#include "core/backend/cpu_trace_backend.hpp"
#include "core/crystal.hpp"
#include "core/filter_spec.hpp"
#include "core/geo3d.hpp"
#include "core/math.hpp"
#include "core/optics.hpp"
#include "core/ray_allocation.hpp"
#include "core/raypath.hpp"
#include "core/scatter_accum.hpp"
#include "core/shared/lat_path_selection.hpp"
#include "core/simulator.hpp"
#include "core/trace_ops.hpp"
#include "support/env_var.hpp"
#include "support/incidence_sampling_oracle.hpp"
#include "util/illuminant.hpp"
#include "util/queue.hpp"

namespace lumice {
namespace {

size_t SumAlloc(const size_t* alloc, size_t n) {
  size_t sum = 0;
  for (size_t i = 0; i < n; i++) {
    sum += alloc[i];
  }
  return sum;
}

// ---- ResetHitLoopBuffers: the hit-loop buffer-pair capacity contract ----
//
// buffer_data[0] holds a hit's input rays; TraceRayBasicInfo fans each of them
// into two slots of buffer_data[1]. RayBuffer::EmplaceBack's `size_ + 1 <
// capacity_` guard is what bounds buffer_data[0].size_, so the contract that
// keeps the fan-out in bounds is
//
//     buffer_data[1].capacity_ >= 2 * (buffer_data[0].capacity_ - 1)
//
// stated against the CAPACITIES, not against the ray_num of the current batch.
// These cases are the deterministic half of the guard: the e2e sentinel over the
// reported scene can only trip when a ray actually violates the "at most one
// normal child per parent" assumption, which is a stochastic event, whereas the
// contract itself is checkable directly and always.
size_t MaxFanOutSlots(const RayBuffer buffer_data[2]) {
  // EmplaceBack fills at most capacity_ - 1 slots; each of those fans out to 2.
  return 2 * (buffer_data[0].capacity_ - 1);
}

TEST(ResetHitLoopBuffers, SecondBufferAbsorbsFullFanOut) {
  for (size_t ray_num : { size_t{ 1 }, size_t{ 2 }, size_t{ 8 }, size_t{ 24 }, size_t{ 32 }, size_t{ 40 },
                          size_t{ 128 }, size_t{ 1024 } }) {
    RayBuffer buffer_data[2];
    ResetHitLoopBuffers(buffer_data, ray_num);
    EXPECT_GE(buffer_data[1].capacity_, MaxFanOutSlots(buffer_data))
        << "ray_num=" << ray_num << ": buffer_data[1] cannot absorb a full buffer_data[0] fan-out";
  }
}

TEST(ResetHitLoopBuffers, ContractHoldsAcrossShrinkingBatches) {
  // RayBuffer::Reset is grow-never-shrink, so a workspace recycled from a large
  // batch keeps the large capacity_. The contract must therefore be stated
  // against buffer_data[0]'s ACTUAL capacity, not against the current batch's
  // ray_num — a formula that recomputes `ray_num * 2` for both buffers leaves
  // buffer_data[0] oversized from the earlier batch while buffer_data[1] is
  // sized for the small one.
  RayBuffer buffer_data[2];
  ResetHitLoopBuffers(buffer_data, 1024);
  const size_t grown_capacity = buffer_data[0].capacity_;
  ResetHitLoopBuffers(buffer_data, 8);
  EXPECT_EQ(buffer_data[0].capacity_, grown_capacity) << "Reset is expected to be grow-never-shrink";
  EXPECT_GE(buffer_data[1].capacity_, MaxFanOutSlots(buffer_data));
}

TEST(ResetHitLoopBuffers, InputBufferStillHoldsTheBatch) {
  // Guard against "fix" the contract by shrinking buffer_data[0]: it must still
  // be able to hold the batch it is given (with the one slot EmplaceBack keeps
  // free), or rays would be dropped at the hit-loop entry instead.
  for (size_t ray_num : { size_t{ 1 }, size_t{ 32 }, size_t{ 128 } }) {
    RayBuffer buffer_data[2];
    ResetHitLoopBuffers(buffer_data, ray_num);
    EXPECT_GT(buffer_data[0].capacity_, ray_num) << "ray_num=" << ray_num;
  }
}


// Case 1: Equal proportions
TEST(PartitionCrystalRayNum, EqualProportions) {
  std::vector<float> proportions = { 0.5f, 0.5f };
  std::vector<double> carry(2, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 100, carry);

  EXPECT_EQ(result[0], 50u);
  EXPECT_EQ(result[1], 50u);
  EXPECT_EQ(SumAlloc(result.get(), 2), 100u);

  // Carry should be zero for exact division
  EXPECT_DOUBLE_EQ(carry[0], 0.0);
  EXPECT_DOUBLE_EQ(carry[1], 0.0);
}

// Case 2: Many crystals with small proportions — each should get >=1 when ray_num is large enough
TEST(PartitionCrystalRayNum, SmallProportionsLargeRayNum) {
  // 9 crystals at 0.01, 1 crystal at 0.91 → sum=1.0
  std::vector<float> proportions(9, 0.01f);
  proportions.push_back(0.91f);
  std::vector<double> carry(10, 0.0);

  auto result = PartitionCrystalRayNum(proportions, 1000, carry);

  // Each 0.01 crystal: 0.01 * 1000 = 10 → should get >=1
  for (size_t i = 0; i < 9; i++) {
    EXPECT_GE(result[i], 1u) << "Crystal " << i << " with proportion 0.01 got 0 rays";
  }
  EXPECT_EQ(SumAlloc(result.get(), 10), 1000u);
}

// Case 3: Three crystals with small proportions
TEST(PartitionCrystalRayNum, ThreeCrystalsSmallProportions) {
  std::vector<float> proportions = { 0.01f, 0.01f, 0.98f };
  std::vector<double> carry(3, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 1000, carry);

  EXPECT_GE(result[0], 1u);
  EXPECT_GE(result[1], 1u);
  EXPECT_EQ(SumAlloc(result.get(), 3), 1000u);
}

// Case 4: Single crystal
TEST(PartitionCrystalRayNum, SingleCrystal) {
  std::vector<float> proportions = { 1.0f };
  std::vector<double> carry(1, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 1000, carry);

  EXPECT_EQ(result[0], 1000u);
}

// Case 5: ray_num = 0
TEST(PartitionCrystalRayNum, ZeroRays) {
  std::vector<float> proportions = { 0.5f, 0.5f };
  std::vector<double> carry(2, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 0, carry);

  EXPECT_EQ(result[0], 0u);
  EXPECT_EQ(result[1], 0u);
}

// Case 6: Empty proportions list
TEST(PartitionCrystalRayNum, EmptyProportions) {
  std::vector<float> proportions;
  std::vector<double> carry;
  auto result = PartitionCrystalRayNum(proportions, 100, carry);

  // Should not crash, result is a valid (empty) unique_ptr
  EXPECT_NE(result, nullptr);
}

// Case 7: Boundary — proportion * ray_num < 1, some crystals legitimately get 0
TEST(PartitionCrystalRayNum, BoundarySmallProportionSmallRayNum) {
  // 9 crystals at 0.001, 1 crystal at 0.991 → sum=1.0
  std::vector<float> proportions(9, 0.001f);
  proportions.push_back(0.991f);
  std::vector<double> carry(10, 0.0);

  auto result = PartitionCrystalRayNum(proportions, 100, carry);

  // Total must be exact
  EXPECT_EQ(SumAlloc(result.get(), 10), 100u);

  // Last crystal should get the bulk
  EXPECT_GE(result[9], 90u);
}

// Case 8: All-zero proportions — should not crash (total_prop == 0)
TEST(PartitionCrystalRayNum, AllZeroProportions) {
  std::vector<float> proportions = { 0.0f, 0.0f, 0.0f };
  std::vector<double> carry(3, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 100, carry);

  // All zero proportions → all allocations zero (total_prop guard)
  EXPECT_EQ(SumAlloc(result.get(), 3), 0u);
}

// Determinism: same input should always produce same output
TEST(PartitionCrystalRayNum, Deterministic) {
  std::vector<float> proportions = { 0.3f, 0.5f, 0.2f };

  std::vector<double> carry1(3, 0.0);
  std::vector<double> carry2(3, 0.0);
  auto r1 = PartitionCrystalRayNum(proportions, 1000, carry1);
  auto r2 = PartitionCrystalRayNum(proportions, 1000, carry2);

  EXPECT_EQ(r1[0], r2[0]);
  EXPECT_EQ(r1[1], r2[1]);
  EXPECT_EQ(r1[2], r2[2]);
}

// Verify carry output values after a single call (lock down carry semantics)
TEST(PartitionCrystalRayNum, CarryOutputValues) {
  std::vector<float> proportions = { 0.3f, 0.5f, 0.2f };
  std::vector<double> carry(3, 0.0);
  auto result = PartitionCrystalRayNum(proportions, 100, carry);

  EXPECT_EQ(SumAlloc(result.get(), 3), 100u);

  // Under exact double normalization this deal fires the deficit branch: the
  // shares sum to 100 rays minus ~4.5e-5, so the floor pass deals 97 and the
  // three grants leave each carry at frac - 1, a small debt the next batch
  // repays through its own floor. The reachable carry range after any deal is
  // therefore [-1, 1): floor remainders are [0, 1) and each grant takes one.
  for (size_t i = 0; i < 3; i++) {
    EXPECT_GE(carry[i], -1.0) << "carry[" << i << "] < -1";
    EXPECT_LT(carry[i], 1.0) << "carry[" << i << "] >= 1.0";
  }
  // The conserved mass stays at the origin: Σcarry' = Σcarry + (Σshare − 1)·ray_num
  // with Σshare = 1 up to double rounding, so a fresh carry vector stays at ~0.
  EXPECT_NEAR(carry[0] + carry[1] + carry[2], 0.0, 1e-9);
  EXPECT_EQ(result[0], 30u);
  EXPECT_EQ(result[1], 50u);
  EXPECT_EQ(result[2], 20u);
}

// Cross-batch fairness: 0.5% crystals must get rays within 10 batches
TEST(PartitionCrystalRayNum, CrossBatchFairness) {
  // 9 crystals at 0.5%, 1 crystal at 95.5%
  std::vector<float> proportions(9, 0.005f);
  proportions.push_back(0.955f);
  std::vector<double> carry(10, 0.0);

  std::vector<size_t> total_alloc(10, 0);
  for (int batch = 0; batch < 10; batch++) {
    auto result = PartitionCrystalRayNum(proportions, 128, carry);
    EXPECT_EQ(SumAlloc(result.get(), 10), 128u) << "Batch " << batch << " total mismatch";
    for (size_t i = 0; i < 10; i++) {
      total_alloc[i] += result[i];
    }
  }

  // After 10 batches (1280 total rays), each 0.5% crystal should have > 0 rays
  for (size_t i = 0; i < 9; i++) {
    EXPECT_GT(total_alloc[i], 0u) << "Crystal " << i << " (0.5%) got 0 rays after 10 batches";
  }
}

// Same-proportion crystals should have allocation difference <= 1 after N batches
TEST(PartitionCrystalRayNum, PositionIndependence) {
  // 9 crystals all at 0.5%, 1 at 95.5%
  std::vector<float> proportions(9, 0.005f);
  proportions.push_back(0.955f);
  std::vector<double> carry(10, 0.0);

  std::vector<size_t> total_alloc(10, 0);
  for (int batch = 0; batch < 20; batch++) {
    auto result = PartitionCrystalRayNum(proportions, 128, carry);
    for (size_t i = 0; i < 10; i++) {
      total_alloc[i] += result[i];
    }
  }

  // Among the 9 equal-proportion crystals, max-min difference should be <= 1
  size_t min_alloc = *std::min_element(total_alloc.begin(), total_alloc.begin() + 9);
  size_t max_alloc = *std::max_element(total_alloc.begin(), total_alloc.begin() + 9);
  EXPECT_LE(max_alloc - min_alloc, 1u);
}

// Carry reset: clearing and re-initializing should behave like first call
TEST(PartitionCrystalRayNum, CarryReset) {
  std::vector<float> proportions = { 0.3f, 0.5f, 0.2f };

  // Run a few batches to accumulate carry
  std::vector<double> carry(3, 0.0);
  for (int i = 0; i < 5; i++) {
    PartitionCrystalRayNum(proportions, 100, carry);
  }

  // Reset carry
  carry.assign(3, 0.0);
  auto result_after_reset = PartitionCrystalRayNum(proportions, 100, carry);

  // Should be identical to a fresh call
  std::vector<double> fresh_carry(3, 0.0);
  auto result_fresh = PartitionCrystalRayNum(proportions, 100, fresh_carry);

  for (size_t i = 0; i < 3; i++) {
    EXPECT_EQ(result_after_reset[i], result_fresh[i]);
    EXPECT_DOUBLE_EQ(carry[i], fresh_carry[i]);
  }
}

// Variable ray_num across batches: carry should still work correctly
TEST(PartitionCrystalRayNum, VariableRayNum) {
  std::vector<float> proportions = { 0.005f, 0.995f };
  std::vector<double> carry(2, 0.0);

  size_t total_alloc_0 = 0;
  size_t total_rays = 0;
  std::vector<size_t> ray_nums = { 128, 64, 200, 10, 300, 50, 128, 128, 128, 128 };
  for (auto rn : ray_nums) {
    auto result = PartitionCrystalRayNum(proportions, rn, carry);
    EXPECT_EQ(SumAlloc(result.get(), 2), rn);
    total_alloc_0 += result[0];
    total_rays += rn;
  }

  // After 1264 total rays, 0.5% crystal should have gotten some
  EXPECT_GT(total_alloc_0, 0u);
  // And the ratio should be approximately correct
  double actual_ratio = static_cast<double>(total_alloc_0) / total_rays;
  EXPECT_NEAR(actual_ratio, 0.005, 0.005);  // Within 0.5% absolute
}

// ============================================================================
// BuildCrystalRotation chain math verification
//
// Validates the 4 chain cases listed in
//   scratchpad/scrum-coordinate-system-overhaul/explore-clarify-coordinate-convention/
//   coordinate_convention_v1.md, Appendix A.
//
// Chain under test: R = Rz(az - pi) * Ry(-zenith) * Rz(roll), with
//                   zenith = pi/2 - latitude.
// Verifies the world directions of crystal local basis vectors:
//   N1 (= local +z, the c-axis) and N3 (= local +x).
// ============================================================================

namespace {

constexpr float kChainTolDot = 1.0f - 1e-5f;

void ApplyRotation(const Rotation& r, float v[3]) {
  r.Apply(v);
}

float Dot(const float a[3], const float b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Rotation BuildFromDeg(float az_deg, float zenith_deg, float roll_deg) {
  float az_rad = az_deg * math::kDegreeToRad;
  float lat_rad = (90.0f - zenith_deg) * math::kDegreeToRad;
  float roll_rad = roll_deg * math::kDegreeToRad;
  return BuildCrystalRotation(az_rad, lat_rad, roll_rad);
}

void ExpectAlignedWith(const float actual[3], const float expected[3], const char* label) {
  EXPECT_GT(Dot(actual, expected), kChainTolDot)
      << label << ": (" << actual[0] << ", " << actual[1] << ", " << actual[2] << ") vs expected (" << expected[0]
      << ", " << expected[1] << ", " << expected[2] << ")";
}

}  // namespace

// Case A: (az=0, zenith=0, roll=0)
// Validates the az - 180 degree offset term: with no other rotation
// in play, N3 is rotated by Rz(-pi) and ends up at world -x.
TEST(BuildCrystalRotation, CaseA_AzOffsetOnly) {
  Rotation r = BuildFromDeg(0.0f, 0.0f, 0.0f);
  float n1[3] = { 0, 0, 1 };
  float n3[3] = { 1, 0, 0 };
  ApplyRotation(r, n1);
  ApplyRotation(r, n3);
  constexpr float kExpN1[3] = { 0, 0, 1 };
  constexpr float kExpN3[3] = { -1, 0, 0 };
  ExpectAlignedWith(n1, kExpN1, "Case A N1 (expect +z)");
  ExpectAlignedWith(n3, kExpN3, "Case A N3 (expect -x)");
}

// Case B: (az=0, zenith=90, roll=0)
// Validates the Ry(-zenith) sign: this is the "Parry default" pose
// where N3 should point to world +z.
TEST(BuildCrystalRotation, CaseB_ParryLikePose) {
  Rotation r = BuildFromDeg(0.0f, 90.0f, 0.0f);
  float n1[3] = { 0, 0, 1 };
  float n3[3] = { 1, 0, 0 };
  ApplyRotation(r, n1);
  ApplyRotation(r, n3);
  constexpr float kExpN1[3] = { 1, 0, 0 };
  constexpr float kExpN3[3] = { 0, 0, 1 };
  ExpectAlignedWith(n1, kExpN1, "Case B N1 (expect +x)");
  ExpectAlignedWith(n3, kExpN3, "Case B N3 (expect +z)");
}

// Case C: (az=90, zenith=90, roll=0)
// Validates the Rz(az - pi) term with non-trivial azimuth: N1 lands on
// world +y, while N3 still points to world +z (independent of az when
// zenith=90).
TEST(BuildCrystalRotation, CaseC_NonTrivialAz) {
  Rotation r = BuildFromDeg(90.0f, 90.0f, 0.0f);
  float n1[3] = { 0, 0, 1 };
  float n3[3] = { 1, 0, 0 };
  ApplyRotation(r, n1);
  ApplyRotation(r, n3);
  constexpr float kExpN1[3] = { 0, 1, 0 };
  constexpr float kExpN3[3] = { 0, 0, 1 };
  ExpectAlignedWith(n1, kExpN1, "Case C N1 (expect +y)");
  ExpectAlignedWith(n3, kExpN3, "Case C N3 (expect +z)");
}

// Case D: (az=0, zenith=0, roll=90)
// Validates the Rz(roll) term: roll rotates around the local c-axis,
// keeping N1 unchanged but moving N3 around.
TEST(BuildCrystalRotation, CaseD_RollAroundCAxis) {
  Rotation r = BuildFromDeg(0.0f, 0.0f, 90.0f);
  float n1[3] = { 0, 0, 1 };
  float n3[3] = { 1, 0, 0 };
  ApplyRotation(r, n1);
  ApplyRotation(r, n3);
  constexpr float kExpN1[3] = { 0, 0, 1 };
  constexpr float kExpN3[3] = { 0, -1, 0 };
  ExpectAlignedWith(n1, kExpN1, "Case D N1 (expect +z)");
  ExpectAlignedWith(n3, kExpN3, "Case D N3 (expect -y)");
}

// ray_num=0 should not change carry
TEST(PartitionCrystalRayNum, ZeroRayNumPreservesCarry) {
  std::vector<float> proportions = { 0.3f, 0.7f };
  std::vector<double> carry(2, 0.0);

  // Accumulate some carry
  PartitionCrystalRayNum(proportions, 100, carry);
  auto carry_before = carry;

  // Call with ray_num=0
  auto result = PartitionCrystalRayNum(proportions, 0, carry);

  // Carry should be unchanged
  EXPECT_DOUBLE_EQ(carry[0], carry_before[0]);
  EXPECT_DOUBLE_EQ(carry[1], carry_before[1]);
  EXPECT_EQ(result[0], 0u);
  EXPECT_EQ(result[1], 0u);
}

// ============================================================================
// CollectData filter dispatch (Design A — filter-fail = ray kill)
//
// Design A branch table for outgoing candidates:
//   filter-pass + prob-pass → IsContinue() (next MS scatter)
//   filter-pass + prob-fail → IsOutgoing() (emit)
//   filter-fail             → ray terminates (w_ set negative; neither outgoing nor continue)
// ============================================================================

class AlwaysRejectSpec : public FilterSpec {
 public:
  bool Match(const RaySeg& /*ray*/, const RaypathRecorder& /*rec*/) const override { return false; }
};

class AlwaysAcceptSpec : public FilterSpec {
 public:
  bool Match(const RaySeg& /*ray*/, const RaypathRecorder& /*rec*/) const override { return true; }
};

namespace {

RaySeg MakeOutgoingCandidate() {
  RaySeg r{};
  r.d_[0] = 1.0f;
  r.d_[1] = 0.0f;
  r.d_[2] = 0.0f;
  r.p_[0] = 0.0f;
  r.p_[1] = 0.0f;
  r.p_[2] = 0.0f;
  r.w_ = 0.5f;  // positive (not TIR)
  r.from_face_ = kInvalidId;
  r.to_face_ = kInvalidId;  // outgoing candidate marker
  r.crystal_rot_ = Rotation{};
  return r;
}

}  // namespace

TEST(CollectDataFilterDispatch, FilterFailTerminatesRay) {
  RandomNumberGenerator rng(42);
  AlwaysRejectSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 0.0f;

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeOutgoingCandidate(), RaypathRecorder{});

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(buffer_data[1].size_, 1u);
  const auto& r = buffer_data[1].rays_[0];
  EXPECT_FALSE(r.IsOutgoing()) << "filter-fail must not reach outgoing";
  EXPECT_FALSE(r.IsContinue()) << "filter-fail must not continue";
  EXPECT_LT(r.w_, 0.0f) << "filter-fail terminates ray (w_ set negative)";
  EXPECT_EQ(init_data[1].size_, 0u);
}

TEST(CollectDataFilterDispatch, FilterFailTerminatesEvenWithProbPass) {
  RandomNumberGenerator rng(42);
  AlwaysRejectSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 1.0f;

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeOutgoingCandidate(), RaypathRecorder{});

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(buffer_data[1].size_, 1u);
  const auto& r = buffer_data[1].rays_[0];
  EXPECT_FALSE(r.IsContinue()) << "Design A: filter-fail must not continue even with prob=1";
  EXPECT_FALSE(r.IsOutgoing());
  EXPECT_LT(r.w_, 0.0f);
  EXPECT_EQ(init_data[1].size_, 0u);
}

TEST(CollectDataFilterDispatch, FilterPassWithProbContinues) {
  RandomNumberGenerator rng(42);
  AlwaysAcceptSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 1.0f;

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeOutgoingCandidate(), RaypathRecorder{});

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(buffer_data[1].size_, 1u);
  EXPECT_TRUE(buffer_data[1].rays_[0].IsContinue());
  EXPECT_EQ(init_data[1].size_, 1u);
}

TEST(CollectDataFilterDispatch, FilterPassNoProbEmitsOutgoing) {
  RandomNumberGenerator rng(42);
  AlwaysAcceptSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 0.0f;

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeOutgoingCandidate(), RaypathRecorder{});

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(buffer_data[1].size_, 1u);
  EXPECT_TRUE(buffer_data[1].rays_[0].IsOutgoing());
  EXPECT_EQ(init_data[1].size_, 0u);
}

// ============================================================================
// ComponentMaskPropagation (task-331.1): T1 transport-only coverage for the
// per-ray component mask added to RayBuffer. All assertions here are about
// *transport* (reset / fan-out / pass-through), not production — the mask
// value is always either 0 or a hand-injected test marker; T2 will start
// setting real bits and the CollectData assertions below will need updating
// (see the inline notes at each one).
// ============================================================================

// --- Orientation-count predicate: behavioral pin + config aggregation ---

// Sample `n` orientations for `axis` through the production path and return
// the raw 3x3 matrices, so a caller can compare them bit-for-bit.
std::vector<std::array<float, 9>> SampleOrientations(const AxisDistribution& axis, size_t n, uint32_t seed) {
  RandomNumberGenerator rng(seed);
  RayBuffer buffer_data[2];
  buffer_data[0].Reset(n);
  buffer_data[1].Reset(n);
  buffer_data[0].size_ = n;
  InitRay_rot(rng, axis, buffer_data);

  std::vector<std::array<float, 9>> out;
  out.reserve(n);
  for (size_t i = 0; i < n; i++) {
    std::array<float, 9> m{};
    const float* mat = buffer_data[0].rays_[i].crystal_rot_.GetMat();
    std::copy(mat, mat + 9, m.begin());
    out.push_back(m);
  }
  return out;
}

// The pin AxisDistribution::IsAxisDeterministic's doc comment names. It binds
// the predicate to what InitRay_rot ACTUALLY PRODUCES, not to another pure
// predicate: an assertion like "a full-sphere axis is not axis-deterministic"
// reads the same dist.type fields both predicates read, so it is true by
// construction and cannot fail.
//
// Scope, established by mutation rather than assumed. This catches a change that
// makes kNoRandom stop meaning "no draw" at runtime — jittering the kNoRandom
// latitude branch turns the first case red while all five truth-table cases in
// test_math.cpp stay green, which is the gap this test exists to fill. It does
// NOT catch InitRay_rot's full_sphere branch being decoupled from
// IsFullSphereUniform.
//
// This comment used to justify that last sentence by asserting the two sampler
// paths were "statistically equivalent since the unified area-measure LatLut, so
// nothing observable changes", and told the reader not to weaken these
// assertions into a distributional check because "there is no difference to
// detect". That was wrong. The difference is real and lives in roll: the
// full_sphere fast path never applies the pole-crossing `roll += pi` that the
// LatLut path applies on a flip. The measurement the old claim rested on — the
// fraction of samples with |world z| < 0.5 — reads the sampled axis direction
// only, so it is structurally blind to roll and would have reported agreement no
// matter how far apart the two paths were (a16: the yardstick has to reach the
// quantity under test). RollFlipDivergence.* below measures roll itself.
TEST(AxisDeterminismMatchesRuntimeOrientation, DeterministicAxisYieldsOneFixedRotation) {
  AxisDistribution axis;  // default ctor: all three kNoRandom
  ASSERT_TRUE(axis.IsAxisDeterministic());

  constexpr size_t kN = 16;
  auto mats = SampleOrientations(axis, kN, /*seed=*/1234);
  ASSERT_EQ(mats.size(), kN);
  for (size_t i = 1; i < kN; i++) {
    EXPECT_EQ(mats[i], mats[0]) << "ray " << i << " got a different rotation from a deterministic axis";
  }
}

TEST(AxisDeterminismMatchesRuntimeOrientation, FullSphereAxisIsStochasticAndVaries) {
  // roll stays kNoRandom on purpose: this is the combination most likely to be
  // misjudged by a predicate that stops short of all three fields. It used to be
  // misjudged — this assertion was ASSERT_TRUE, which is exactly how the defect
  // this test now guards was pinned as expected behavior. An axis whose roll is
  // fixed cannot take the fast path: that path drops the pole-crossing
  // `roll += pi`, so on the ~50% of rays that cross a pole it produces a crystal
  // rotated a further 180 deg about its own c axis relative to what the config
  // asks for. See RollFlipDivergence.* below for the measurement.
  AxisDistribution axis;
  axis.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  axis.latitude_dist = { DistributionType::kUniform, 90.0f, 360.0f };
  ASSERT_FALSE(axis.IsFullSphereUniform());
  EXPECT_FALSE(axis.IsAxisDeterministic());

  constexpr size_t kN = 16;
  auto mats = SampleOrientations(axis, kN, /*seed=*/1234);
  ASSERT_EQ(mats.size(), kN);
  size_t distinct_from_first = 0;
  for (size_t i = 1; i < kN; i++) {
    if (mats[i] != mats[0]) {
      distinct_from_first++;
    }
  }
  EXPECT_EQ(distinct_from_first, kN - 1) << "predicate says stochastic but InitRay_rot repeated a rotation";
}

// --- RollFlipDivergence: the yardstick that can see roll ---
//
// Why this suite exists. IsFullSphereUniform dispatches InitRay_rot to a fast
// path that samples the axis direction directly and never applies the
// pole-crossing correction detail::NormalizeLatitude reports; the general
// kLutInverseCdf path adds pi to BOTH azimuth and roll whenever it flips. The
// two therefore agree on the axis DIRECTION under any roll, and disagree on the
// crystal's rotation about that axis unless roll's own distribution is
// unchanged by a +180 deg shift. A criterion built on the sampled direction
// (the fraction of |world z| < 0.5 that the comments here used to cite) cannot
// separate them at all. These cases read roll itself.
//
// Recovering roll. BuildCrystalRotation composes
//   M = Rz(azimuth - pi) * Ry(latitude - pi/2) * Rz(roll),
// a ZYZ Euler triple whose third row is
//   (-sin(b)*cos(roll), sin(b)*sin(roll), cos(b)),  b = latitude - pi/2.
// So atan2(M[2][1], -M[2][0]) recovers roll up to a constant pi offset --
// b ranges over [-pi, 0], where sin(b) <= 0, so the sign never varies mid-run.
// Every assertion below is about how the recovered values CLUSTER, never about
// an absolute angle, so that constant offset is immaterial.
//
// Near the poles sin(b) -> 0 and the recovery is ill-conditioned (roll and
// azimuth become the same rotation there). Samples inside that band are
// dropped; the retained fraction is asserted so a change that pushed most
// samples to the poles could not quietly empty the measurement.
constexpr float kPoleGuardSinB = 0.05f;

// Recovered roll angles for `n` production-sampled orientations, one entry per
// ray outside the pole guard band.
std::vector<float> SampleRecoveredRolls(const AxisDistribution& axis, size_t n, uint32_t seed) {
  auto mats = SampleOrientations(axis, n, seed);
  std::vector<float> out;
  out.reserve(mats.size());
  for (const auto& m : mats) {
    const float m20 = m[6];
    const float m21 = m[7];
    if (std::hypot(m20, m21) <= kPoleGuardSinB) {
      continue;
    }
    out.push_back(std::atan2(m21, -m20));
  }
  return out;
}

// The defect the user reported, at the smallest scale that still shows it: an
// axis whose azimuth and latitude span the full sphere but whose roll is fixed.
// Before IsFullSphereUniform grew its roll conjunct this axis took the fast
// path, and both assertions below failed -- the path was kFullSphere, and every
// ray came back with the same roll instead of the half-and-half split the config
// actually describes. Latitude is uniform over 360 deg, i.e. it spans the far
// side of the sphere too, so detail::NormalizeLatitude reflects roughly half the
// draws back and the general path adds pi to their roll.
TEST(RollFlipDivergence, FixedRollAxisTakesLutPathAndSplitsRollAcrossHalfTurn) {
  AxisDistribution axis;
  axis.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  axis.latitude_dist = { DistributionType::kUniform, 90.0f, 360.0f };
  // roll_dist stays the kNoRandom default: one fixed roll for every ray.

  ASSERT_EQ(lat_path::SelectLatPath(axis).kind, lat_path::LatPathKind::kLutInverseCdf)
      << "an axis with a fixed roll must not take the fast path: that path drops the pole-crossing roll += pi";

  constexpr size_t kN = 2000;
  auto rolls = SampleRecoveredRolls(axis, kN, /*seed=*/20260829);
  ASSERT_GT(rolls.size(), kN * 95 / 100) << "pole guard dropped an implausible share of the samples";

  // rng.Get on a kNoRandom roll returns the same constant every time, so the
  // only thing that can move roll is the flip: the recovered angles must sit on
  // exactly two points half a turn apart, not spread between them.
  size_t upper = 0;
  size_t lower = 0;
  size_t off_cluster = 0;
  float worst_c = 1.0f;
  for (float roll : rolls) {
    const float c = std::cos(roll);
    if (std::abs(c) <= 0.99f) {
      off_cluster++;
      worst_c = std::min(worst_c, std::abs(c));
    }
    (c > 0.0f ? upper : lower)++;
  }
  EXPECT_EQ(off_cluster, 0u) << off_cluster << " recovered rolls sit between the two discrete values (worst |cos| "
                             << worst_c << ")";
  const double upper_frac = static_cast<double>(upper) / static_cast<double>(rolls.size());
  // A latitude uniform over the full 360 deg crosses a pole on half its draws,
  // so the split is 50/50. The window is ~4.5 sigma wide at this sample count.
  EXPECT_GT(upper_frac, 0.45) << "roll flip fires too rarely (" << upper << " of " << rolls.size() << ")";
  EXPECT_LT(upper_frac, 0.55) << "roll flip fires too often (" << upper << " of " << rolls.size() << ")";
  EXPECT_EQ(upper + lower, rolls.size());
}

// The positive half of the same proposition, and the reason the fast path is
// kept rather than deleted: when roll is uniform over a full turn, adding pi to
// half the rays is invisible in distribution, so dropping the correction costs
// nothing and IsFullSphereUniform still routes here.
TEST(RollFlipDivergence, UniformRollAxisKeepsFastPathAndRollStaysUniform) {
  AxisDistribution axis;
  axis.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  axis.latitude_dist = { DistributionType::kUniform, 90.0f, 360.0f };
  axis.roll_dist = { DistributionType::kUniform, 0.0f, 360.0f };

  ASSERT_TRUE(axis.IsFullSphereUniform());
  ASSERT_EQ(lat_path::SelectLatPath(axis).kind, lat_path::LatPathKind::kFullSphere);

  constexpr size_t kN = 4000;
  auto rolls = SampleRecoveredRolls(axis, kN, /*seed=*/20260829);
  ASSERT_GT(rolls.size(), kN * 95 / 100) << "pole guard dropped an implausible share of the samples";

  constexpr size_t kBins = 8;
  std::array<size_t, kBins> hist{};
  for (float roll : rolls) {
    float t = roll;
    while (t < 0.0f) {
      t += 2.0f * math::kPi;
    }
    auto bin = static_cast<size_t>(t / (2.0f * math::kPi) * kBins);
    hist[std::min(bin, kBins - 1)]++;
  }
  // Uniform over 8 bins is 0.125 each; sigma is ~0.005 at this sample count, so
  // the window below is wide enough to be stable and narrow enough that a roll
  // pinned to one or two values (the failure mode this guards) blows straight
  // through it.
  for (size_t i = 0; i < kBins; i++) {
    const double frac = static_cast<double>(hist[i]) / static_cast<double>(rolls.size());
    EXPECT_GT(frac, 0.10) << "roll bin " << i << " underfilled: " << hist[i];
    EXPECT_LT(frac, 0.15) << "roll bin " << i << " overfilled: " << hist[i];
  }
}

TEST(DeterministicOrientationCountTest, CountsAxisDeterministicSlotsAcrossLayers) {
  auto make_setting = [](bool axis_random) {
    ScatteringSetting s;
    s.crystal_.id_ = 0;
    s.crystal_.param_ = PrismCrystalParam{};
    if (axis_random) {
      s.crystal_.axis_.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
    }
    s.crystal_proportion_ = 1.0f;
    return s;
  };

  SceneConfig config{};
  MsInfo layer0;
  layer0.prob_ = 0.0f;
  layer0.setting_.push_back(make_setting(/*axis_random=*/false));
  layer0.setting_.push_back(make_setting(/*axis_random=*/true));
  layer0.setting_.push_back(make_setting(/*axis_random=*/false));
  MsInfo layer1;
  layer1.prob_ = 0.0f;
  layer1.setting_.push_back(make_setting(/*axis_random=*/true));
  layer1.setting_.push_back(make_setting(/*axis_random=*/false));
  config.ms_.push_back(std::move(layer0));
  config.ms_.push_back(std::move(layer1));

  // 3 of the 5 (layer, ci) slots carry a deterministic axis, across BOTH layers.
  EXPECT_EQ(DeterministicOrientationCount(config), 3u);
}

TEST(DeterministicOrientationCountTest, IsIndependentOfTheShapePredicate) {
  // The task in one assertion: the commonest halo setup is deterministic on the
  // shape axis and stochastic on the orientation axis. Wiring the orientation
  // count to IsDeterministic(CrystalParam) would make these two counts equal.
  ScatteringSetting s;
  s.crystal_.id_ = 0;
  s.crystal_.param_ = PrismCrystalParam{};  // fixed shape
  s.crystal_.axis_.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  s.crystal_proportion_ = 1.0f;

  SceneConfig config{};
  MsInfo layer;
  layer.prob_ = 0.0f;
  layer.setting_.push_back(std::move(s));
  config.ms_.push_back(std::move(layer));

  EXPECT_EQ(DeterministicCrystalCount(config), 1u) << "shape is fixed";
  EXPECT_EQ(DeterministicOrientationCount(config), 0u) << "axis is random";
}

TEST(ComponentMaskPropagation, InitRayFirstMsZeroesComponentSlots) {
  Crystal crystal = Crystal::CreatePrism(1.0f);
  RandomNumberGenerator rng(42);
  SunParam sun{ 90.0f, 0.0f, 0.5f };
  WlParam wl{ 550.0f, 1.0f };
  AxisDistribution axis;

  RayBuffer buffer_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  RayBuffer all_data;
  all_data.Reset(16);

  // Pre-poison every slot so the "zeroed by InitRayFirstMs" assertion below is
  // load-bearing (not vacuously true because of a fresh-allocation zero-init).
  for (size_t i = 0; i < 8; i++) {
    buffer_data[0].SetComponent(i, 0xFFFFFFFFFFFFFFFFull);
  }

  constexpr size_t kRayNum = 4;
  InitRayFirstMs(rng, sun, wl, kRayNum, crystal, /*curr_crystal_id=*/0, axis, buffer_data, all_data);

  ASSERT_EQ(buffer_data[0].size_, kRayNum);
  for (size_t i = 0; i < kRayNum; i++) {
    EXPECT_EQ(buffer_data[0].ComponentAt(i), 0u) << "slot " << i << " not zeroed by InitRayFirstMs";
  }
}

TEST(ComponentMaskPropagation, TraceRayBasicInfoFanOutInheritsMask) {
  Crystal crystal = Crystal::CreatePrism(1.0f);
  float refractive_index = crystal.GetRefractiveIndex(550.0f);
  RandomNumberGenerator rng(7);
  SunParam sun{ 90.0f, 0.0f, 0.5f };
  WlParam wl{ 550.0f, 1.0f };
  AxisDistribution axis;

  RayBuffer buffer_data[2];
  buffer_data[0].Reset(4);
  buffer_data[1].Reset(4);
  RayBuffer all_data;
  all_data.Reset(16);

  constexpr size_t kRayNum = 1;
  InitRayFirstMs(rng, sun, wl, kRayNum, crystal, /*curr_crystal_id=*/0, axis, buffer_data, all_data);
  ASSERT_EQ(buffer_data[0].size_, kRayNum);

  // Inject a nonzero test value AFTER InitRayFirstMs (which resets to 0) —
  // this is the marker the fan-out below must propagate.
  constexpr uint64_t kMarker = 0x123456789abcdef0ull;
  buffer_data[0].SetComponent(0, kMarker);

  TraceRayBasicInfo(crystal, refractive_index, kRayNum, buffer_data);

  ASSERT_EQ(buffer_data[1].size_, kRayNum * 2);
  EXPECT_EQ(buffer_data[1].ComponentAt(0), kMarker) << "reflect child did not inherit parent mask";
  EXPECT_EQ(buffer_data[1].ComponentAt(1), kMarker) << "refract child did not inherit parent mask";
}

namespace {

// Build a RaySeg shaped like MakeOutgoingCandidate() but with to_face_ set to
// a real (non-sentinel) face id, so IsNormal() is true (to_face_ !=
// kInvalidId && w_ >= 0) instead of IsOutgoing()/IsContinue().
RaySeg MakeNormalCandidate() {
  RaySeg r{};
  r.d_[0] = 1.0f;
  r.d_[1] = 0.0f;
  r.d_[2] = 0.0f;
  r.p_[0] = 0.0f;
  r.p_[1] = 0.0f;
  r.p_[2] = 0.0f;
  r.w_ = 0.5f;  // positive (not TIR)
  r.from_face_ = kInvalidId;
  r.to_face_ = 3;  // non-sentinel face id -> IsNormal() candidate
  r.crystal_rot_ = Rotation{};
  return r;
}

}  // namespace

// T1 pass-through contract: CollectData copies buffer_data[1]'s mask verbatim
// into buffer_data[0] for IsNormal() rays (no OR-combine yet). T2 will change
// this to "new = old OR produced-bit" — when that lands, this assertion is
// EXPECTED to need updating (from plain equality to the OR relationship); a
// mismatch here after T2 lands is not, by itself, a regression.
TEST(ComponentMaskPropagation, CollectDataNormalBranchPassesThroughUnchanged) {
  RandomNumberGenerator rng(42);
  AlwaysAcceptSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 0.0f;

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeNormalCandidate(), RaypathRecorder{});
  constexpr uint64_t kMarker = 0x00ff00ff00ff00ffull;
  buffer_data[1].SetComponent(0, kMarker);

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(buffer_data[0].size_, 1u);
  ASSERT_TRUE(buffer_data[0].rays_[0].IsNormal());
  EXPECT_EQ(buffer_data[0].ComponentAt(0), kMarker)
      << "T1 pass-through: destination mask must equal source verbatim (no OR yet)";
}

// Mirror of the IsNormal() case above for the IsContinue() branch — same T1
// pass-through contract, same "will become OR-combine under T2" caveat.
TEST(ComponentMaskPropagation, CollectDataContinueBranchPassesThroughUnchanged) {
  RandomNumberGenerator rng(42);
  AlwaysAcceptSpec filter;
  MsInfo ms_info;
  ms_info.prob_ = 1.0f;  // force filter-pass + prob-pass -> IsContinue()

  RayBuffer buffer_data[2];
  RayBuffer init_data[2];
  buffer_data[0].Reset(8);
  buffer_data[1].Reset(8);
  init_data[0].Reset(8);
  init_data[1].Reset(8);

  buffer_data[1].EmplaceBack(MakeOutgoingCandidate(), RaypathRecorder{});
  constexpr uint64_t kMarker = 0xaaaabbbbccccddddull;
  buffer_data[1].SetComponent(0, kMarker);

  CollectData(rng, ms_info, &filter, buffer_data, init_data);

  ASSERT_EQ(init_data[1].size_, 1u);
  ASSERT_TRUE(buffer_data[1].rays_[0].IsContinue());
  EXPECT_EQ(init_data[1].ComponentAt(0), kMarker)
      << "T1 pass-through: destination mask must equal source verbatim (no OR yet)";
}


// ---- AC-5: derived-helper unit tests for RaySeg segment-kind predicates ----

namespace {

RaySeg MakeRaySegBase() {
  RaySeg r{};
  r.d_[0] = 1.0f;
  r.d_[1] = 0.0f;
  r.d_[2] = 0.0f;
  r.p_[0] = 0.0f;
  r.p_[1] = 0.0f;
  r.p_[2] = 0.0f;
  r.from_face_ = kInvalidId;
  r.crystal_rot_ = Rotation{};
  return r;
}

}  // namespace

// TC-1: to_face_ != kInvalidId && w_ >= 0  →  IsNormal()
TEST(RaySegDerivedKind, NormalWhenHasFaceAndPositiveWeight) {
  RaySeg r = MakeRaySegBase();
  r.w_ = 0.5f;
  r.to_face_ = 3;  // any non-sentinel face id
  r.is_continue_ = false;

  EXPECT_TRUE(r.IsNormal());
  EXPECT_FALSE(r.IsTir());
  EXPECT_FALSE(r.IsOutgoing());
  EXPECT_FALSE(r.IsContinue());
}

// TC-2: w_ < 0  →  IsTir()  (overrides to_face_ value)
TEST(RaySegDerivedKind, TirWhenNegativeWeight) {
  RaySeg r = MakeRaySegBase();
  r.w_ = -1.0f;
  r.to_face_ = kInvalidId;  // also exercises that w_<0 wins over to_face_ branches
  r.is_continue_ = false;

  EXPECT_TRUE(r.IsTir());
  EXPECT_FALSE(r.IsNormal());
  EXPECT_FALSE(r.IsOutgoing());
  EXPECT_FALSE(r.IsContinue());
}

// TC-3: to_face_ == kInvalidId && w_ >= 0 && !is_continue_  →  IsOutgoing()
TEST(RaySegDerivedKind, OutgoingWhenNoFaceAndNotContinue) {
  RaySeg r = MakeRaySegBase();
  r.w_ = 0.5f;
  r.to_face_ = kInvalidId;
  r.is_continue_ = false;

  EXPECT_TRUE(r.IsOutgoing());
  EXPECT_FALSE(r.IsNormal());
  EXPECT_FALSE(r.IsTir());
  EXPECT_FALSE(r.IsContinue());
}

// TC-4: to_face_ == kInvalidId && w_ >= 0 && is_continue_  →  IsContinue() (not IsOutgoing)
TEST(RaySegDerivedKind, ContinueWhenOutgoingCandidateBranchGated) {
  RaySeg r = MakeRaySegBase();
  r.w_ = 0.5f;
  r.to_face_ = kInvalidId;
  r.is_continue_ = true;

  EXPECT_TRUE(r.IsContinue());
  EXPECT_FALSE(r.IsOutgoing());  // is_continue_ excludes IsOutgoing
  EXPECT_FALSE(r.IsNormal());
  EXPECT_FALSE(r.IsTir());
}

// ---- AC-3: RaySeg::IsValidComplete() — N4 construction-time invariants ----

namespace {

// Build a fully N4-compliant RaySeg as the positive baseline. Each negative
// test below mutates one field to exercise a single invariant in isolation.
RaySeg MakeValidRaySeg() {
  RaySeg r = MakeRaySegBase();
  r.w_ = 0.5f;
  r.to_face_ = 3;
  r.is_continue_ = false;
  r.crystal_idx_ = 0;
  return r;
}

}  // namespace

TEST(RaySegValidate, ValidRayPassesAllChecks) {
  RaySeg r = MakeValidRaySeg();
  EXPECT_TRUE(r.IsValidComplete());
}

TEST(RaySegValidate, TirSentinelWeightPasses) {
  // w_ == -1.0f exactly is the TIR sentinel and must be accepted by N4-2.
  RaySeg r = MakeValidRaySeg();
  r.w_ = -1.0f;
  r.to_face_ = kInvalidId;
  EXPECT_TRUE(r.IsValidComplete());
}

TEST(RaySegValidate, InvalidWeightNotMinusOne) {
  // N4-2 violation: negative weight other than the TIR sentinel.
  RaySeg r = MakeValidRaySeg();
  r.w_ = -0.5f;
  EXPECT_FALSE(r.IsValidComplete());
}

TEST(RaySegValidate, ContinueWithValidFace) {
  // N4-3 violation: is_continue_ ray must have to_face_ == kInvalidId.
  RaySeg r = MakeValidRaySeg();
  r.is_continue_ = true;
  r.to_face_ = 3;
  EXPECT_FALSE(r.IsValidComplete());
}

TEST(RaySegValidate, CrystalIdxOutOfRange) {
  // N4-4 violation: crystal_idx_ must be < kMaxCrystalNum or == kInvalidId.
  RaySeg r = MakeValidRaySeg();
  r.crystal_idx_ = static_cast<IdType>(kMaxCrystalNum);  // == 16, out of [0, 15]
  EXPECT_FALSE(r.IsValidComplete());
}

TEST(RaySegValidate, DirectionNaN) {
  // N4-5 violation: direction component is NaN.
  RaySeg r = MakeValidRaySeg();
  r.d_[0] = std::numeric_limits<float>::quiet_NaN();
  EXPECT_FALSE(r.IsValidComplete());
}

TEST(RaySegValidate, PositionInf) {
  // N4-5 violation: position component is Inf.
  RaySeg r = MakeValidRaySeg();
  r.p_[1] = std::numeric_limits<float>::infinity();
  EXPECT_FALSE(r.IsValidComplete());
}

// --- Simulator::effective_seed_ --------------------------------------- //
// When the user-facing seed is 0 (default multi-worker random mode), the
// Simulator must hand the backend a non-zero, per-instance, pairwise-distinct
// seed so the Metal device-gen path activates (gated on `gen_seed_ != 0`).

TEST(SimulatorEffectiveSeed, ZeroSeedYieldsNonZero) {
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, /*seed=*/0);
  uint32_t derived = sim.GetEffectiveSeed();
  RecordProperty("effective_seed", std::to_string(derived));
  EXPECT_NE(derived, 0u);
  // Stable across repeated reads — required so backend's `seeded_` idempotency
  // gate stays consistent across BeginSession calls.
  EXPECT_EQ(derived, sim.GetEffectiveSeed());
}

TEST(SimulatorEffectiveSeed, FixedSeedPreserved) {
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  for (uint32_t seed : { 1u, 42u, 0x80000000u, std::numeric_limits<uint32_t>::max() }) {
    Simulator sim(config_queue, data_queue, seed);
    Simulator replay(config_queue, data_queue, seed);
    EXPECT_EQ(sim.GetEffectiveSeed(), seed);
    EXPECT_EQ(replay.GetEffectiveSeed(), seed);
  }
}

TEST(SimulatorEffectiveSeed, ConcurrentZeroSeedInstancesDistinct) {
  constexpr size_t kThreads = 8;
  constexpr size_t kPerThread = 64;
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  std::array<std::array<uint32_t, kPerThread>, kThreads> seeds{};
  std::vector<std::thread> threads;
  for (size_t i = 0; i < kThreads; ++i) {
    threads.emplace_back([&, i] {
      for (auto& seed : seeds[i]) {
        Simulator sim(config_queue, data_queue, /*seed=*/0);
        seed = sim.GetEffectiveSeed();
      }
    });
  }
  for (auto& thread : threads) {
    thread.join();
  }
  std::set<uint32_t> unique;
  for (const auto& group : seeds) {
    unique.insert(group.begin(), group.end());
  }
  EXPECT_EQ(unique.count(0u), 0u);
  EXPECT_EQ(unique.size(), kThreads * kPerThread);
}

TEST(SimulatorEffectiveSeed, TwoZeroSeedInstancesDistinct) {
  // Global atomic counter monotonically increments per construction; pairwise
  // distinctness is deterministic, not probabilistic.
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator a(config_queue, data_queue, /*seed=*/0);
  Simulator b(config_queue, data_queue, /*seed=*/0);
  EXPECT_NE(a.GetEffectiveSeed(), b.GetEffectiveSeed());
  EXPECT_NE(a.GetEffectiveSeed(), 0u);
  EXPECT_NE(b.GetEffectiveSeed(), 0u);
}

// Regression sentinel that started life as a guard against the
// PolygonFaceOfTri argmax fix (a first-match `dot > 1-1e-3` collapsed ≥2
// upper-pyramid faces onto the lowest polygon index on ~≥87.4° wedge because
// adjacent upper-face normals dot to ~0.9994). Step 4 of the closed-form
// representation swap replaced the whole argmax reversal with a parametric
// slot→poly-face id carried directly by each fan sub-triangle
// (detail::EntrySubTri::face_id, derived from cf_geom_ presence). The original
// failure mode is *structurally* unreachable through the closed-form path —
// the map is not rediscovered per call. This sentinel is kept as a
// higher-level end-to-end assertion (extreme-wedge crystals expose 6 distinct
// upper-pyramid polygon faces to the CPU consumer surface) so a future
// refactor that regresses either (a) parametric face-number assignment or
// (b) the slot→poly-face table under move/copy still fails loudly.
//
// Identification: upper-pyramid faces carry Fn ∈ {13..18} (per
// crystal.cpp::CreatePyramid Miller-axis numbering).
constexpr IdType kUpperPyramidFnLo = 13;
constexpr IdType kUpperPyramidFnHi = 18;

size_t CountDistinctUpperPolyFaces(const Crystal& crystal, bool* any_invalid_out = nullptr) {
  // Rebuild the fan sub-triangles from cf_geom_ (the same helper the CPU/GPU
  // entry samplers use); each sub-triangle carries the compact present-face id
  // it belongs to (== the old PolygonFaceOfTri result).
  const CrystalGeom& cf = crystal.CfGeom();
  std::vector<detail::EntrySubTri> sub(detail::CountEntrySubTris(cf));
  if (!sub.empty()) {
    detail::BuildEntrySubTris(cf, sub.data());
  }
  std::set<IdType> polys;
  bool any_invalid = false;
  for (size_t t = 0; t < sub.size(); t++) {
    IdType poly = sub[t].face_id;
    if (poly == kInvalidId) {
      any_invalid = true;
      continue;
    }
    IdType fn = crystal.GetFn(poly);
    if (fn < kUpperPyramidFnLo || fn > kUpperPyramidFnHi) {
      continue;
    }
    polys.insert(poly);
  }
  if (any_invalid_out) {
    *any_invalid_out = any_invalid;
  }
  return polys.size();
}

TEST(UpperPyramidPolyFaceCoverage, ExtremeWedge88SixDistinctUpperFaces) {
  // Extreme wedge 88° — six distinct upper-pyramid polygon faces must be
  // exposed at the CPU consumer surface (parametric layout guarantee).
  auto crystal = Crystal::CreatePyramid(88.0f, 88.0f, 1.0f, 0.0f, 1.0f);
  bool any_invalid = false;
  size_t distinct = CountDistinctUpperPolyFaces(crystal, &any_invalid);
  EXPECT_EQ(distinct, 6u) << "extreme-wedge 88°: upper-pyramid triangles must map to 6 distinct "
                             "polygon faces (parametric slot→poly-face table)";
  EXPECT_FALSE(any_invalid) << "no upper-pyramid triangle should return kInvalidId on a "
                               "closed-form-built crystal";
}

TEST(UpperPyramidPolyFaceCoverage, NormalWedge87SixDistinctUpperFaces) {
  auto crystal = Crystal::CreatePyramid(87.0f, 87.0f, 1.0f, 0.0f, 1.0f);
  bool any_invalid = false;
  size_t distinct = CountDistinctUpperPolyFaces(crystal, &any_invalid);
  EXPECT_EQ(distinct, 6u);
  EXPECT_FALSE(any_invalid) << "no upper-pyramid triangle should return kInvalidId at wedge 87°";
}

// ---- InitRay_p_fid polygon-granularity sampler ----
//
// White-box self-proof of the compact present-face numbering that the rewritten
// InitRay_p_fid assigns to RaySeg::to_face_. The oracle suite
// (test/golden-analytic/core/test_incidence_sampling_polygon_oracle.cpp) already
// gates the sampled *distribution*; these are faster, direct checks that the
// compact id the sampler writes is the same numbering GetFn/poly_face_n_ use —
// the failure mode risk-4 warns about (a numbering drift silently indexes the
// wrong face normal downstream). Expectations are derived independently from
// CfGeom (slot ascending, skip absent), not from the sampler under test.
namespace {

// Drive the real production sampler for `n` rays, all with crystal-local
// direction `d`. Mirrors the oracle's DriveEntrySampling but kept local so this
// unit test does not depend on the golden-analytic support header.
// Every ray starts at weight 1, so `weights_out` receives the entry weight
// InitRay_p_fid multiplied in.
std::vector<IdType> DriveToFaces(const Crystal& crystal, const float d[3], size_t n, uint32_t seed,
                                 std::vector<std::array<float, 3>>* points_out = nullptr,
                                 std::vector<float>* weights_out = nullptr) {
  RandomNumberGenerator::GetInstance().SetSeed(seed);
  RayBuffer buf(n);
  buf.size_ = n;
  for (size_t i = 0; i < n; i++) {
    RaySeg& r = buf[i];
    r.d_[0] = d[0];
    r.d_[1] = d[1];
    r.d_[2] = d[2];
    r.w_ = 1.0f;
    r.from_face_ = kInvalidId;
    r.to_face_ = kInvalidId;
  }
  InitRay_p_fid(crystal, &buf);
  std::vector<IdType> faces(n);
  if (points_out) {
    points_out->resize(n);
  }
  if (weights_out) {
    weights_out->resize(n);
  }
  for (size_t i = 0; i < n; i++) {
    faces[i] = buf[i].to_face_;
    if (points_out) {
      (*points_out)[i] = { buf[i].p_[0], buf[i].p_[1], buf[i].p_[2] };
    }
    if (weights_out) {
      (*weights_out)[i] = buf[i].w_;
    }
  }
  return faces;
}

// The projected-area entry weight InitRay_p_fid applies to a ray of direction d:
// A(d) / (S/2), with A the fan sub-triangles' projected area and S their total
// area, recomputed here in double from the corners (not from the sampler's own
// table).
double ExpectedEntryAcceptance(const CrystalGeom& cf, const float d[3]) {
  double a = 0.0;
  double s = 0.0;
  for (int slot = 0; slot < cf.face_cnt; slot++) {
    if (!cf.face_present[slot]) {
      continue;
    }
    const float* v = cf.face_vtx + static_cast<size_t>(slot) * kCrystalGeomMaxVtxPerFace * 3;
    for (int k = 1; k + 1 < cf.face_vtx_cnt[slot]; k++) {
      double e1[3];
      double e2[3];
      for (int c = 0; c < 3; c++) {
        e1[c] = static_cast<double>(v[k * 3 + c]) - v[c];
        e2[c] = static_cast<double>(v[(k + 1) * 3 + c]) - v[c];
      }
      // Half the cross product: area times unit normal.
      const double an[3] = { 0.5 * (e1[1] * e2[2] - e1[2] * e2[1]), 0.5 * (e1[2] * e2[0] - e1[0] * e2[2]),
                             0.5 * (e1[0] * e2[1] - e1[1] * e2[0]) };
      s += std::sqrt(an[0] * an[0] + an[1] * an[1] + an[2] * an[2]);
      a += std::max(-(an[0] * d[0] + an[1] * d[1] + an[2] * d[2]), 0.0);
    }
  }
  return s > 0.0 ? std::min(1.0, a / (0.5 * s)) : 0.0;
}

// Every ray of one direction on one crystal shares A and S, so each must enter
// (no ray is discarded) with exactly the weight A/(S/2) — an equality up to the
// sampler's float accumulation, not a rate.
void ExpectExactEntryWeight(const std::vector<IdType>& faces, const std::vector<float>& weights, double expected,
                            const std::string& label) {
  ASSERT_EQ(faces.size(), weights.size());
  size_t discarded = 0;
  size_t off_weight = 0;
  double max_dev = 0.0;
  for (size_t i = 0; i < faces.size(); i++) {
    discarded += faces[i] == kInvalidId ? 1u : 0u;
    const double dev = std::abs(static_cast<double>(weights[i]) - expected);
    off_weight += dev > 1e-5 ? 1u : 0u;
    max_dev = std::max(max_dev, dev);
  }
  EXPECT_EQ(discarded, 0u) << label << ": rays discarded at entry";
  EXPECT_EQ(off_weight, 0u) << label << ": rays off the entry weight " << expected << ", max |dev| " << max_dev;
}

}  // namespace

// The compact numbering InitRay_p_fid assigns (slot ascending, skip absent) must
// agree with the numbering PopulateFromCfGeom fed into GetFn: for every present
// slot, GetFn(compact_id) must equal that slot's parametric face_number.
TEST(InitRayPolygonSampling, CompactFaceIdMatchesGetFn) {
  const float kUnitDist[6] = { 1, 1, 1, 1, 1, 1 };
  const float kDrop[6] = { 1.0f, 0.4f, 1.0f, 0.5f, 1.0f, 1.0f };  // known face-drop pyramid
  std::vector<std::pair<const char*, Crystal>> fixtures;
  fixtures.emplace_back("prism_h1.2", Crystal::CreatePrism(1.2f));
  fixtures.emplace_back("pyr_shoulder", Crystal::CreatePyramid(28.0f, 28.0f, 0.6f, 1.0f, 0.6f, kUnitDist));
  fixtures.emplace_back("pyr_drop", Crystal::CreatePyramid(30.0f, 30.0f, 1.0f, 0.5f, 1.0f, kDrop));

  for (auto& [label, crystal] : fixtures) {
    const CrystalGeom& cf = crystal.CfGeom();
    IdType compact = 0;
    for (int slot = 0; slot < cf.face_cnt; slot++) {
      if (!cf.face_present[slot]) {
        continue;
      }
      EXPECT_EQ(crystal.GetFn(compact), static_cast<IdType>(cf.face_number[slot]))
          << label << ": compact id " << compact << " (slot " << slot << ") face-number mismatch";
      compact++;
    }
    EXPECT_EQ(static_cast<size_t>(compact), crystal.PolygonFaceCount()) << label << ": present-count mismatch";
  }
}

// A direction that illuminates exactly one face: every ray must land on that
// face's compact id (in range, single-valued), the point must lie on that face's
// plane, and GetFn(to_face_) must equal the illuminated face's parametric number.
TEST(InitRayPolygonSampling, SingleFaceDirectionHitsExpectedFace) {
  Crystal crystal = Crystal::CreatePrism(1.2f);
  const CrystalGeom& cf = crystal.CfGeom();

  // Independently pick the "top basal" face: present slot whose outward normal
  // has the most-positive z. A ray travelling -z illuminates only it.
  int top_slot = -1;
  IdType top_compact = kInvalidId;
  IdType compact = 0;
  float best_nz = -2.0f;
  for (int slot = 0; slot < cf.face_cnt; slot++) {
    if (!cf.face_present[slot]) {
      continue;
    }
    const float nz = cf.face_normal[slot * 3 + 2];
    if (nz > best_nz) {
      best_nz = nz;
      top_slot = slot;
      top_compact = compact;
    }
    compact++;
  }
  ASSERT_GE(top_slot, 0);
  ASSERT_GT(best_nz, 0.9f) << "expected a basal face with near-+z normal";

  // Expected z of the top face (all its corners share it for a flat basal face).
  const float expect_z = cf.face_vtx[static_cast<size_t>(top_slot) * kCrystalGeomMaxVtxPerFace * 3 + 2];

  const float d[3] = { 0.0f, 0.0f, -1.0f };
  std::vector<std::array<float, 3>> pts;
  std::vector<float> weights;
  const std::vector<IdType> faces = DriveToFaces(crystal, d, 4000, 12345, &pts, &weights);
  // Only the basal face is lit, so A is the basal area and well under S/2: every
  // ray enters with that non-trivial weight, and all must land on the basal face.
  const double expected_weight = ExpectedEntryAcceptance(cf, d);
  ASSERT_LT(expected_weight, 0.9) << "the fixture no longer exercises a non-trivial entry weight";
  ExpectExactEntryWeight(faces, weights, expected_weight, "prism_h1.2 -z");

  for (size_t i = 0; i < faces.size(); i++) {
    ASSERT_LT(faces[i], static_cast<IdType>(crystal.PolygonFaceCount()));
    EXPECT_EQ(faces[i], top_compact) << "ray " << i << " selected a non-illuminated face";
    EXPECT_NEAR(pts[i][2], expect_z, 1e-4f) << "sampled point off the top-basal plane";
  }
  EXPECT_EQ(crystal.GetFn(top_compact), static_cast<IdType>(cf.face_number[top_slot]));
}

// Across several directions and fixtures, every sampled to_face_ must be in range
// and correspond to a genuinely front-facing face (outward normal·d < 0) — a
// zero-/back-weight face must never be selected. Directly catches a numbering
// drift that would point to_face_ at the wrong (e.g. back) face.
TEST(InitRayPolygonSampling, SelectedFacesAreFrontFacing) {
  const float kUnitDist[6] = { 1, 1, 1, 1, 1, 1 };
  std::vector<std::pair<const char*, Crystal>> fixtures;
  fixtures.emplace_back("prism_h1.2", Crystal::CreatePrism(1.2f));
  fixtures.emplace_back("pyr_shoulder", Crystal::CreatePyramid(28.0f, 28.0f, 0.6f, 1.0f, 0.6f, kUnitDist));

  const float s = 1.0f / std::sqrt(3.0f);
  const std::vector<std::array<float, 3>> dirs = {
    { 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { s, s, s }, { -s, s, -s },
  };

  for (auto& [label, crystal] : fixtures) {
    const CrystalGeom& cf = crystal.CfGeom();
    // Build compact-id → slot map (same rule the sampler uses).
    std::vector<int> compact_to_slot;
    for (int slot = 0; slot < cf.face_cnt; slot++) {
      if (cf.face_present[slot]) {
        compact_to_slot.push_back(slot);
      }
    }
    for (const auto& d : dirs) {
      std::vector<float> weights;
      const std::vector<IdType> faces = DriveToFaces(crystal, d.data(), 2000, 777, nullptr, &weights);
      ExpectExactEntryWeight(faces, weights, ExpectedEntryAcceptance(cf, d.data()), label);
      for (IdType f : faces) {
        ASSERT_LT(static_cast<size_t>(f), compact_to_slot.size()) << label;
        const int slot = compact_to_slot[f];
        const float* n = cf.face_normal + slot * 3;
        const float n_dot_d = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
        // Front-facing = outward normal opposes the ray direction. Allow a tiny
        // grazing margin (fan sub-tri normals of near-planar faces jitter ~1e-3).
        EXPECT_LT(n_dot_d, 1e-2f) << label << ": selected a back-facing face (compact " << f << ", slot " << slot
                                  << ", n·d=" << n_dot_d << ")";
      }
    }
  }
}

// A face with vtx_cnt>=3 (not the whole-face degenerate case already handled
// by CountEntrySubTris/BuildEntrySubTris skipping vtx_cnt<3) can still contain
// one collapsed fan sub-triangle if two of its corners coincide. Before the
// fix, Cross3 on the collapsed pair gave a zero vector, area correctly came
// out 0, but Normalize3 on that same zero vector produced NaN — poisoning the
// per-ray projected-weight table even though the sub-tri's area already
// should have zeroed its selection weight. Regression guard: the degenerate
// sub-tri's normal must be a finite zero, not NaN, and must not corrupt its
// non-degenerate neighbor.
TEST(InitRayPolygonSampling, DegenerateSubTriProducesFiniteZeroNotNaN) {
  CrystalGeom cf{};
  cf.face_cnt = 1;
  cf.face_present[0] = true;
  cf.face_vtx_cnt[0] = 4;
  // Corners 0 and 1 coincide -> fan sub-tri (0,1,2) collapses to zero area.
  // Corners 0,2,3 form a valid non-degenerate triangle.
  const float corners[4][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 } };
  for (int k = 0; k < 4; k++) {
    std::memcpy(cf.face_vtx + static_cast<size_t>(k) * 3, corners[k], 3 * sizeof(float));
  }

  const size_t subtri_cnt = detail::CountEntrySubTris(cf);
  ASSERT_EQ(subtri_cnt, 2u);
  std::vector<detail::EntrySubTri> subtri(subtri_cnt);
  detail::BuildEntrySubTris(cf, subtri.data());

  // Degenerate sub-tri (0,1,2): area exactly 0, normal finite zero (not NaN).
  EXPECT_FLOAT_EQ(subtri[0].area, 0.0f);
  for (float c : subtri[0].n) {
    ASSERT_TRUE(std::isfinite(c)) << "degenerate sub-tri produced a non-finite normal component";
    EXPECT_FLOAT_EQ(c, 0.0f);
  }
  EXPECT_EQ(subtri[0].face_id, 0);

  // Its non-degenerate neighbor (0,2,3) must be unaffected: positive area,
  // finite unit normal.
  EXPECT_GT(subtri[1].area, 0.0f);
  for (float c : subtri[1].n) {
    EXPECT_TRUE(std::isfinite(c));
  }
  EXPECT_EQ(subtri[1].face_id, 0);

  // The per-ray weight InitRay_p_fid actually computes from this sub-tri must
  // come out exactly 0.0f (not NaN) for any direction, so collapsed geometry
  // is silently discarded via zero weight rather than corrupting the sampler.
  const float d[3] = { 0.0f, 0.0f, -1.0f };
  const float w0 = std::max(-Dot3(d, subtri[0].n) * subtri[0].area, 0.0f);
  ASSERT_TRUE(std::isfinite(w0));
  EXPECT_FLOAT_EQ(w0, 0.0f);
}

// --- Emitted energy: the absolute-normalization denominator ---------------- //
//
// Simulator is the sole producer of SimData::emitted_energy_, and it writes it
// on four different code paths. The end-to-end oracle downstream can only say
// the total came out wrong, not which path wrote it — so drive Run() directly
// and check the total against a weight sum that is known before the simulation
// starts. It is knowable in advance precisely because emitted energy is an a
// priori quantity: it depends on the source and the ray budget, never on what
// the rays go on to do.
//
// A discrete two-wavelength spectrum is the case that has teeth: the two
// WlParams carry different weights, so a path that charged the wrong wavelength
// (or charged one twice) lands on a different total than the right one, which a
// single-wavelength scene could not distinguish.

namespace {

SceneConfig MakeTwoWavelengthScene(const std::vector<WlParam>& spectrum) {
  SceneConfig scene;
  scene.ray_num_ = 0;
  scene.max_hits_ = 4;
  scene.light_source_.param_ = SunParam{ 30.0f, 0.0f, 0.5f };
  scene.light_source_.spectrum_ = spectrum;

  MsInfo ms;
  ms.prob_ = 0.0f;
  ScatteringSetting s;
  s.crystal_.id_ = 0;
  PrismCrystalParam prism;
  prism.h_ = Distribution{ DistributionType::kNoRandom, 1.0f, 0.0f };
  for (auto& d : prism.d_) {
    d = Distribution{ DistributionType::kNoRandom, 1.0f, 0.0f };
  }
  s.crystal_.param_ = prism;
  s.crystal_proportion_ = 1.0f;
  ms.setting_.push_back(std::move(s));
  scene.ms_.push_back(std::move(ms));
  return scene;
}

// Drive Run() over `batches` batches of `ray_num` rays each and return the sum
// of emitted_energy_ (and of root_ray_count_, its unweighted sibling) over every
// SimData that came out.
struct EmittedTotals {
  double emitted = 0.0;
  size_t root_rays = 0;
  size_t sim_data_count = 0;
};

EmittedTotals RunAndSumEmitted(const SceneConfig& scene, size_t ray_num, size_t batches) {
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, /*seed=*/1234);

  auto shared_scene = std::make_shared<const SceneConfig>(scene);
  for (size_t b = 0; b < batches; ++b) {
    SimBatch batch;
    batch.ray_num_ = ray_num;
    batch.scene_ = shared_scene;
    batch.generation_ = 1;
    config_queue->Emplace(std::move(batch));
  }
  config_queue->Emplace(SimBatch{});  // ray_num_ == 0 → Run() exits

  std::thread runner([&] { sim.Run(); });
  runner.join();

  // Drain by emptiness, NOT by shutting the queue down first: Queue::Shutdown
  // discards whatever is still queued, which here is the entire measurement.
  EmittedTotals totals;
  while (!data_queue->Empty()) {
    auto data = data_queue->Get();
    totals.emitted += data.emitted_energy_;
    totals.root_rays += data.root_ray_count_;
    totals.sim_data_count++;
  }
  return totals;
}

}  // namespace

TEST(SimulatorEmittedEnergy, DiscreteSpectrumChargesEachWavelengthItsOwnWeight) {
  // Run() calls SimulateOneWavelength once per WlParam per batch, so over
  // `batches` batches of `ray_num` rays the source emitted
  //     Σ_wavelengths weight · ray_num · batches
  // and nothing about the crystals, the filter, or the geometry may change it.
  constexpr size_t kRayNum = 512;
  constexpr size_t kBatches = 3;
  const std::vector<WlParam> kSpectrum = { { 450.0f, 0.25f }, { 650.0f, 1.75f } };

  auto totals = RunAndSumEmitted(MakeTwoWavelengthScene(kSpectrum), kRayNum, kBatches);

  double expected = 0.0;
  for (const auto& wl : kSpectrum) {
    expected += static_cast<double>(wl.weight_) * static_cast<double>(kRayNum) * static_cast<double>(kBatches);
  }
  ASSERT_GT(totals.sim_data_count, 0u) << "no SimData produced — the probe measured nothing";
  EXPECT_NEAR(totals.emitted, expected, expected * 1e-5);

  // Its unweighted sibling must agree on the ray count, which is what pins the
  // two to the same aggregation grain. If a future path accumulates one and
  // overwrites the other, the ratio moves off the weight mean and this fails.
  EXPECT_EQ(totals.root_rays, kRayNum * kBatches * kSpectrum.size());
}

TEST(SimulatorEmittedEnergy, EmittedEnergyIsProportionalToTheRayBudget) {
  // Doubling the rays doubles the energy emitted. Stated as a ratio so it holds
  // without knowing the absolute weights — the guard against a path that writes
  // a per-batch constant instead of weight × ray_num.
  const std::vector<WlParam> kSpectrum = { { 550.0f, 1.0f } };
  auto small = RunAndSumEmitted(MakeTwoWavelengthScene(kSpectrum), 256, 1);
  auto large = RunAndSumEmitted(MakeTwoWavelengthScene(kSpectrum), 512, 1);

  ASSERT_GT(small.emitted, 0.0);
  EXPECT_NEAR(large.emitted / small.emitted, 2.0, 1e-4);
}

TEST(SimulatorEmittedEnergy, IlluminantChargesTheBandExpectationNotTheSampledWeight) {
  // An illuminant batch draws its wavelength at random, and the SPD weight of
  // that draw varies by ~20% batch to batch. The charge must be the band
  // expectation instead, so that the same config at two different seeds
  // normalizes identically — otherwise "absolute" would still wobble with the
  // seed. Assert the exact expectation, which also pins that the sampled weight
  // is NOT what is being summed (it would land somewhere else with probability
  // essentially one).
  constexpr size_t kRayNum = 256;
  constexpr size_t kBatches = 4;
  auto scene = MakeTwoWavelengthScene({});
  scene.light_source_.spectrum_ = IlluminantType::kD65;

  auto totals = RunAndSumEmitted(scene, kRayNum, kBatches);

  const double expected = static_cast<double>(MeanIlluminantWeight(IlluminantType::kD65)) *
                          static_cast<double>(kRayNum) * static_cast<double>(kBatches);
  ASSERT_GT(totals.sim_data_count, 0u);
  EXPECT_NEAR(totals.emitted, expected, expected * 1e-5);
}

namespace {

// The curr_wl_ of every SimData one Run() of `physics_batches` D65 physics batches puts
// out, in trace order (one worker, so queue order is trace order). Runs `sim` itself so a
// caller can hand the same Simulator in twice.
std::vector<float> RunD65AndCollectWavelengths(Simulator& sim, Queue<SimBatch>& config_queue,
                                               Queue<SimData>& data_queue, size_t physics_batches) {
  auto scene = MakeTwoWavelengthScene({});
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  constexpr size_t kPhysicsRayNum = 16;
  SimBatch batch;
  batch.ray_num_ = physics_batches * kPhysicsRayNum;
  batch.physics_ray_num_ = kPhysicsRayNum;
  batch.scene_ = std::make_shared<const SceneConfig>(std::move(scene));
  batch.generation_ = 1;
  config_queue.Emplace(std::move(batch));
  config_queue.Emplace(SimBatch{});  // ray_num_ == 0 → Run() exits
  std::thread runner([&] { sim.Run(); });
  runner.join();
  std::vector<float> wl;
  while (!data_queue.Empty()) {
    wl.push_back(data_queue.Get().curr_wl_);
  }
  return wl;
}

}  // namespace

TEST(SimulatorIlluminantWavelength, PhysicsBatchesAreStratifiedAcrossTheBandAndReplayPerRun) {
  // One wavelength per physics batch, but not independent ones: 64 consecutive batches
  // must put 4 +- 1 wavelengths in each 25 nm sixteenth of [380, 780] (independent draws
  // meet that with probability ~1e-4). And the schedule belongs to the Run(), like the
  // RNG it draws its shift from: a second Run() of the same fixed-seed Simulator replays
  // it rather than continuing where the first one stopped.
  constexpr size_t kBatches = 64;
  constexpr size_t kBins = 16;
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, /*seed=*/4321);

  const auto first = RunD65AndCollectWavelengths(sim, *config_queue, *data_queue, kBatches);
  ASSERT_EQ(first.size(), kBatches);
  std::vector<int> count(kBins, 0);
  size_t outside = 0;
  for (float wl : first) {
    if (wl < 380.0f || wl >= 780.0f) {
      outside++;
      continue;
    }
    count[std::min(static_cast<size_t>((wl - 380.0f) / 400.0f * kBins), kBins - 1)]++;
  }
  EXPECT_EQ(outside, 0u) << "every batch wavelength must lie in [380, 780) nm";
  for (size_t b = 0; b < kBins; ++b) {
    EXPECT_GE(count[b], 3) << "bin " << b;
    EXPECT_LE(count[b], 5) << "bin " << b;
  }

  const auto second = RunD65AndCollectWavelengths(sim, *config_queue, *data_queue, kBatches);
  EXPECT_EQ(second, first);
}


// ============================================================================
// Handoff grain vs physics grain (SimBatch::physics_ray_num_)
// ============================================================================
//
// A CPU-route handoff carries several physics batches. The claim that lets the
// server do that without touching what gets traced: one SimBatch of R rays split
// at P is the same trace, SimData for SimData, as the ceil(R/P) batches of P rays
// (and the short remainder) it replaces, queued one after another to the same
// worker. A fixed seed makes that checkable to the bit.

namespace {

std::vector<SimData> RunBatchesAndCollect(const SceneConfig& scene, const std::vector<SimBatch>& shapes,
                                          bool backend = false) {
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, /*seed=*/4321);
  RenderConfig render{};
  render.lens_.type_ = LensParam::kFisheyeEqualArea;
  render.lens_.fov_ = 180.f;
  render.resolution_[0] = render.resolution_[1] = 64;
  render.view_.el_ = 90.f;
  auto renders = std::make_shared<const std::vector<RenderConfig>>(std::vector<RenderConfig>{ render });
  auto shared_scene = std::make_shared<const SceneConfig>(scene);
  for (const auto& shape : shapes) {
    SimBatch batch;
    batch.ray_num_ = shape.ray_num_;
    batch.physics_ray_num_ = shape.physics_ray_num_;
    batch.scene_ = shared_scene;
    if (backend) {
      batch.renders_ = renders;
    }
    batch.generation_ = 1;
    config_queue->Emplace(std::move(batch));
  }
  config_queue->Emplace(SimBatch{});  // ray_num_ == 0 → Run() exits
  std::thread runner([&] { sim.Run(); });
  runner.join();
  if (backend) {
    EXPECT_TRUE(sim.BackendActive());
  }
  std::vector<SimData> out;
  while (!data_queue->Empty()) {
    out.push_back(data_queue->Get());
  }
  return out;
}

SimBatch Shape(size_t ray_num, size_t physics_ray_num = 0) {
  SimBatch b;
  b.ray_num_ = ray_num;
  b.physics_ray_num_ = physics_ray_num;
  return b;
}

}  // namespace

TEST(SimBatchGrain, PhysicsBatchArithmetic) {
  EXPECT_EQ(Shape(2048, 128).PhysicsRayNum(), 128u);
  EXPECT_EQ(Shape(2048, 128).PhysicsBatchCount(), 16u);
  EXPECT_EQ(Shape(677, 128).PhysicsBatchCount(), 6u) << "a short tail is a physics batch of its own";
  EXPECT_EQ(Shape(100, 128).PhysicsRayNum(), 100u) << "a handoff smaller than the grain is one physics batch";
  EXPECT_EQ(Shape(100, 128).PhysicsBatchCount(), 1u);
  EXPECT_EQ(Shape(262144).PhysicsRayNum(), 262144u) << "0 = unsplit (every GPU-route batch)";
  EXPECT_EQ(Shape(262144).PhysicsBatchCount(), 1u);
}

TEST(SimBatchGrain, SplitHandoffIsTheSameTraceAsItsPhysicsBatchesQueuedOneByOne) {
  // 677 = 5 x 128 + 37: the tail must come out as its own short physics batch, in
  // the same place in the RNG stream as the short batch it replaces.
  const SceneConfig scene = MakeTwoWavelengthScene({ { 450.0f, 0.25f }, { 650.0f, 1.75f } });
  const auto one_by_one =
      RunBatchesAndCollect(scene, { Shape(128), Shape(128), Shape(128), Shape(128), Shape(128), Shape(37) });
  const auto split = RunBatchesAndCollect(scene, { Shape(677, 128) });

  ASSERT_EQ(one_by_one.size(), 6u * 2u) << "one SimData per physics batch per wavelength";
  ASSERT_EQ(split.size(), one_by_one.size());
  for (size_t i = 0; i < split.size(); ++i) {
    SCOPED_TRACE("SimData #" + std::to_string(i));
    EXPECT_EQ(split[i].root_ray_count_, one_by_one[i].root_ray_count_);
    EXPECT_EQ(split[i].curr_wl_, one_by_one[i].curr_wl_);
    EXPECT_EQ(split[i].emitted_energy_, one_by_one[i].emitted_energy_);
    EXPECT_EQ(split[i].ray_seg_count_, one_by_one[i].ray_seg_count_);
    EXPECT_EQ(split[i].outgoing_w_, one_by_one[i].outgoing_w_) << "same rays, same RNG stream, same exits";
    EXPECT_EQ(split[i].outgoing_d_, one_by_one[i].outgoing_d_);
  }
}

TEST(SimBatchGrain, StopMidHandoffEndsItAtThePhysicsBatchBoundary) {
  // A handoff is many physics batches long, so Stop() must not wait for the rest of
  // it: the worker ends the handoff at the next physics-batch boundary, which keeps
  // Stop()'s latency at one physics batch, where it was when each was queued on its
  // own. (What happens to the data is the queue's business, not the handoff's:
  // Simulator::Stop shuts both queues down, which discards whatever they hold —
  // finished physics batches included, split or not.)
  struct StopAfter {
    Simulator* sim = nullptr;
    int calls = 0;
  } ctl;
  auto observer = [](void* ctx, const RayBuffer&) {
    auto* c = static_cast<StopAfter*>(ctx);
    if (++c->calls == 2) {
      c->sim->Stop();
    }
  };
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, /*seed=*/4321);
  ctl.sim = &sim;
  sim.SetAllDataObserverForTest(observer, &ctl);
  SimBatch batch = Shape(16 * 128, 128);
  // Single wavelength so "one physics batch" is "one observer call".
  batch.scene_ = std::make_shared<const SceneConfig>(MakeTwoWavelengthScene({ { 550.0f, 1.0f } }));
  batch.generation_ = 1;
  config_queue->Emplace(std::move(batch));
  std::thread runner([&] { sim.Run(); });
  runner.join();  // Stop() shut the config queue, so Run() returns rather than waiting for more

  EXPECT_EQ(ctl.calls, 2) << "the 14 physics batches after the Stop() must not be traced";
}


}  // namespace

// --- Ray allocation: dealing by q while charging by p ---------------------- //
//
// Under scene.ray_allocation = adaptive a layer deals its rays by the q_i of the
// RayAllocationSnapshot the batch Loaded instead of by p_i, and every ray born into
// entry i is scaled by (p_i/ΣP)/(q_i/ΣQ) so that the expected image is unchanged.
// Pinned here, all on the legacy CPU path (Simulator::Run with no renders_, so no
// backend can be selected):
//   1. the correction formula itself (normalized shares, not raw ratios);
//   2. Σ_i n_i · w · correction_i == N · w up to the partition's ±1-ray rounding,
//      read off the RAW root segments (every ray's w_ at birth) AND off the
//      emitted_energy_ the batch charges — the two must agree, and both must
//      equal the a-priori budget;
//   3. the cold-start deal (uniform over the live entries) is BIT-IDENTICAL to
//      proportional when p is itself uniform — the strongest "the new path has no
//      hidden side effect" statement available, and the one the mode's default
//      rests on; and a batch with no snapshot at all (an analysis session's shape)
//      deals by p whatever the mode says.
// The multi-layer case pins that a continuation layer's correction is its own
// (AC4) and that continuation hops are not charged as emissions (AC3).
//
// q is never written into the scene: a test that wants a particular q hands the
// RayAllocationOnline a synthetic tally whose Neyman solution IS that q (SeedQ
// below), which is the same door the render's own batches come through.

TEST(RayAllocationCorrection, EqualVectorsAtAnyScaleAreIdentity) {
  // q == p exactly.
  auto c = ComputeRayAllocationCorrection({ 100.0f, 100.0f, 0.2f }, { 100.0f, 100.0f, 0.2f });
  ASSERT_EQ(c.size(), 3u);
  for (float v : c) {
    EXPECT_EQ(v, 1.0f);
  }
  // Same shares, different scale: still identity — the shares are what count.
  c = ComputeRayAllocationCorrection({ 1.0f, 1.0f }, { 10.0f, 10.0f });
  EXPECT_EQ(c[0], 1.0f);
  EXPECT_EQ(c[1], 1.0f);
}

TEST(RayAllocationCorrection, ComparesNormalizedSharesNotRawRatios) {
  // p shares (1/2, 1/2); q shares (3/4, 1/4) → corrections (2/3, 2). A raw
  // p_i/q_i would read (1/30, 1/10) here: the q vector is deliberately on a
  // different scale from p, which is exactly the input the online loop delivers
  // (ComputeAdaptiveRayAllocationWeights returns q unnormalized past the floor).
  auto c = ComputeRayAllocationCorrection({ 1.0f, 1.0f }, { 30.0f, 10.0f });
  ASSERT_EQ(c.size(), 2u);
  EXPECT_NEAR(c[0], 2.0f / 3.0f, 1e-6f);
  EXPECT_NEAR(c[1], 2.0f, 1e-6f);
  // Σ share_q · correction == 1: the weighted mean of the corrections over the
  // dealt shares is what makes the total emitted weight come out at N·w.
  EXPECT_NEAR(0.75 * c[0] + 0.25 * c[1], 1.0, 1e-6);
}

TEST(RayAllocationCorrection, UndealtEntriesStayFiniteAndNegativesAreClamped) {
  // q_1 == 0 with p_1 > 0: the entry is dealt no rays, so the slot is never read
  // — it must simply not be NaN. p_0 == 0 with q_0 > 0 is the mirror case (a
  // switched-off crystal handed a weight): finite, zero, harmless.
  auto c = ComputeRayAllocationCorrection({ 0.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, 1.0f });
  ASSERT_EQ(c.size(), 3u);
  EXPECT_TRUE(std::isfinite(c[0]));
  EXPECT_EQ(c[0], 0.0f);
  EXPECT_EQ(c[1], 1.0f);
  // Entry 2: p share 1/2 (of the clamped ΣP = 2), q share 1/2 (ΣQ = 2) → 1.
  EXPECT_TRUE(std::isfinite(c[2]));
  EXPECT_NEAR(c[2], 1.0f, 1e-6f);
  // Negative entries are clamped to 0 on both sides, matching PartitionCrystalRayNum.
  c = ComputeRayAllocationCorrection({ -5.0f, 1.0f }, { -5.0f, 1.0f });
  EXPECT_EQ(c[0], 1.0f);
  EXPECT_EQ(c[1], 1.0f);
  // Degenerate: nothing dealt at all. Finite, no throw.
  c = ComputeRayAllocationCorrection({ 0.0f, 0.0f }, { 0.0f, 0.0f });
  EXPECT_EQ(c[0], 1.0f);
  EXPECT_EQ(c[1], 1.0f);
}

TEST(RayAllocationCorrection, AllZeroEnergyShareWithDealtRaysIsZeroNotIdentity) {
  // total_p <= 0 while total_q > 0: every entry's energy share is zero (a
  // proportional-fallback layer whose crystal_proportion_ is entirely 0) yet
  // some entries were dealt real rays (a 537.3 q epsilon floor can raise q
  // above 0 without touching p). Those dealt entries must contribute zero
  // energy — the same "p_i == 0 ⇒ correction == 0" rule already pinned above
  // for the single-entry case — not the 1.0f identity, which would inject the
  // nominal weight for entries the scene declared as carrying none.
  auto c = ComputeRayAllocationCorrection({ 0.0f, 0.0f }, { 1.0f, 3.0f });
  ASSERT_EQ(c.size(), 2u);
  EXPECT_EQ(c[0], 0.0f);
  EXPECT_EQ(c[1], 0.0f);
}

namespace {

// Deterministic hexagonal prism of height `h`; two different heights make two
// distinguishable crystals without any of them being stochastic.
ScatteringSetting MakePrismEntry(IdType id, float h, float proportion) {
  ScatteringSetting s;
  // FilterConfig has no default member initializers: leave it default-initialized and
  // action_ is stack garbage, which can read as kFilterOut and silently terminate every ray.
  s.filter_ = FilterConfig{ kInvalidId, FilterConfig::kSymNone, FilterConfig::kFilterIn, NoneFilterParam{} };
  s.crystal_.id_ = id;
  PrismCrystalParam prism;
  prism.h_ = Distribution{ DistributionType::kNoRandom, h, 0.0f };
  for (auto& d : prism.d_) {
    d = Distribution{ DistributionType::kNoRandom, 1.0f, 0.0f };
  }
  s.crystal_.param_ = prism;
  s.crystal_proportion_ = proportion;
  return s;
}

// Two-entry single layer: p = (1, 1).
SceneConfig MakeTwoEntryScene(SceneConfig::RayAllocationMode mode, float prob = 0.0f) {
  SceneConfig scene;
  scene.ray_num_ = 0;
  scene.max_hits_ = 4;
  scene.ray_allocation_ = mode;
  scene.light_source_.param_ = SunParam{ 30.0f, 0.0f, 0.5f };
  scene.light_source_.spectrum_ = std::vector<WlParam>{ { 550.0f, 1.0f } };
  MsInfo ms;
  ms.prob_ = prob;
  ms.setting_.push_back(MakePrismEntry(0, 1.0f, 1.0f));
  ms.setting_.push_back(MakePrismEntry(1, 0.3f, 1.0f));
  scene.ms_.push_back(std::move(ms));
  return scene;
}

// Drive `online` to publish exactly the shares `q` on every layer: a synthetic tally
// with rays = 1 and Σw² = q_i² per entry has raw_i = p_i · q_i, so with p uniform
// on the layer Neyman returns q itself — provided every share q_i / Σq sits at or
// above both floors, 0.01/K and the relative p_norm_i / R = 1/(R·K); a share under
// them would be lifted, and the test would run under a q it did not ask for.
// The synthetic tally stays in the cumulative afterwards — a test that then runs
// batches reads the q those batches Loaded, not the one this seeded.
void SeedQ(RayAllocationOnline& online, const std::vector<std::vector<float>>& q) {
  RayAllocationTally tally(q.size());
  for (size_t mi = 0; mi < q.size(); mi++) {
    tally[mi].resize(q[mi].size());
    for (size_t ci = 0; ci < q[mi].size(); ci++) {
      tally[mi][ci].rays = 1;
      tally[mi][ci].sum_w = q[mi][ci];
      tally[mi][ci].sum_w2 = static_cast<double>(q[mi][ci]) * q[mi][ci];
    }
  }
  online.Accumulate(tally);
}

std::shared_ptr<RayAllocationOnline> MakeOnline(const SceneConfig& scene, const std::vector<std::vector<float>>& q) {
  auto online = std::make_shared<RayAllocationOnline>(scene);
  SeedQ(*online, q);
  return online;
}

struct AllocRunOutput {
  size_t ordered_roots = 0;
  std::vector<RayBuffer> all_data;  // one snapshot per batch
  std::vector<SimData> batches;
};

void SnapshotAllDataForAlloc(void* ctx, const RayBuffer& all_data) {
  static_cast<std::vector<RayBuffer>*>(ctx)->emplace_back(all_data);
}

// `online` null = the batch binds no RayAllocationOnline (a proportional scene, or
// an analysis session's shape under an adaptive one).
AllocRunOutput RunLegacy(const SceneConfig& scene, size_t ray_num, size_t batches, uint32_t seed,
                         std::shared_ptr<RayAllocationOnline> online = nullptr, bool observe = true,
                         bool analysis = false, const std::vector<size_t>& schedule = {}) {
  auto config_queue = std::make_shared<Queue<SimBatch>>();
  auto data_queue = std::make_shared<Queue<SimData>>();
  Simulator sim(config_queue, data_queue, seed);
  AllocRunOutput out;
  sim.SetAnalysisChainId(analysis, FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
  if (observe) {
    sim.SetAllDataObserverForTest(&SnapshotAllDataForAlloc, &out.all_data);
  }
  auto shared_scene = std::make_shared<const SceneConfig>(scene);
  for (size_t b = 0; b < batches; ++b) {
    SimBatch batch;
    batch.ray_num_ = schedule.empty() ? ray_num : schedule.at(b);
    batch.scene_ = shared_scene;
    batch.generation_ = 1;
    batch.ray_alloc_online_ = online;
    config_queue->Emplace(std::move(batch));
  }
  config_queue->Emplace(SimBatch{});  // ray_num_ == 0 → Run() exits
  std::thread runner([&] { sim.Run(); });
  runner.join();
  out.ordered_roots = sim.OrderedSunRootsForTest();
  while (!data_queue->Empty()) {
    out.batches.push_back(data_queue->Get());
  }
  return out;
}

// A root segment is one InitRay_other_info stamped: its root_ray_idx_ is its
// own all_data index, which every traced child inherits unchanged, so the
// predicate is exact.
bool IsRootSegmentAt(const RayBuffer& all_data, size_t i) {
  return all_data[i].root_ray_idx_ == i;
}

// The crystals the scenes below create, indexed by crystal_idx_: MakePrismEntry
// prisms with unit face distances, so Crystal::CreatePrism(h) rebuilds each one.
std::vector<Crystal> PrismsOfHeights(const std::vector<float>& heights) {
  std::vector<Crystal> crystals;
  crystals.reserve(heights.size());
  for (float h : heights) {
    crystals.push_back(Crystal::CreatePrism(h));
  }
  return crystals;
}

// A root's weight before InitRay_p_fid multiplied in the projected-area entry
// weight A/(S/2): the weight it was born (or carried in) with, times its entry's
// allocation correction. The entry weight is recomputed independently from the
// root's crystal-local direction and its crystal's corners.
double BirthWeightOf(const RaySeg& r, const std::vector<Crystal>& crystals) {
  const double a = ExpectedEntryAcceptance(crystals.at(r.crystal_idx_).CfGeom(), r.d_);
  return a > 0.0 ? r.w_ / a : 0.0;
}

struct RootTally {
  std::map<IdType, size_t> count;  // dealt roots, by crystal_idx_ (== per-(layer,ci) crystal instance here)
  std::map<IdType, double> birth;  // Σ birth weight (BirthWeightOf), by the same key
};

RootTally TallyRoots(const RayBuffer& all_data, const std::vector<Crystal>& crystals,
                     const SceneConfig* scene = nullptr) {
  RootTally t;
  std::map<IdType, std::pair<double, size_t>> restricted_birth;
  for (size_t i = 0; i < all_data.size_; i++) {
    if (!IsRootSegmentAt(all_data, i)) {
      continue;
    }
    const auto& r = all_data[i];
    t.count[r.crystal_idx_]++;
    if (scene) {
      const auto& crystal = crystals.at(r.crystal_idx_);
      const auto& setting = scene->ms_[0].setting_.at(r.crystal_idx_);
      const auto filter = FilterSpec::Create(setting.filter_, crystal, setting.crystal_.axis_);
      const auto support = filter->EntryFaces();
      if (support && !support->empty()) {
        const auto faces = test_support::BuildPresentFaceGeom(crystal.CfGeom());
        double admitted = 0;
        const double surface = test_support::ComputeSurfaceArea(faces);
        for (size_t f = 0; f < faces.size(); ++f) {
          if (std::find(support->begin(), support->end(), crystal.GetFn(static_cast<IdType>(f))) != support->end()) {
            for (const auto& triangle : faces[f].tris) {
              admitted += triangle.area3d;
            }
          }
        }
        if (admitted > 0 && admitted < surface) {
          auto& observed = restricted_birth[r.crystal_idx_];
          if (r.to_face_ != kInvalidId && r.w_ > 0) {
            const auto& normal = faces.at(r.to_face_).normal;
            const double cosine = -(normal[0] * r.d_[0] + normal[1] * r.d_[1] + normal[2] * r.d_[2]);
            const double factor = std::max(0., cosine) * admitted / (surface * .5);
            EXPECT_GT(factor, 0.);
            if (factor > 0) {
              observed.first += r.w_ / factor;
              ++observed.second;
            }
          } else {
            EXPECT_EQ(r.w_, 0);
          }
          continue;
        }
      }
    }
    t.birth[r.crystal_idx_] += BirthWeightOf(r, crystals);
  }
  // Allocation birth weight is constant within each entry of these one-line
  // spectrum fixtures. Recover it from positive roots; zero-projection attempts
  // still carry that emitted charge, although their transport weight is zero.
  for (const auto& [id, observed] : restricted_birth) {
    EXPECT_GT(observed.second, 0u);
    if (observed.second) {
      t.birth[id] = t.count.at(id) * observed.first / observed.second;
    }
  }
  return t;
}

// Σ w_ over the true exits (IsOutgoing) of one crystal instance, off the raw
// segments — the per-entry view of outgoing_w_ that SimData itself does not keep.
double OutgoingWeightOf(const RayBuffer& all_data, IdType crystal_idx) {
  double s = 0.0;
  for (size_t i = 0; i < all_data.size_; i++) {
    const auto& r = all_data[i];
    if (r.IsOutgoing() && r.crystal_idx_ == crystal_idx) {
      s += r.w_;
    }
  }
  return s;
}

// The shares a snapshot deals one layer by (Σ over the layer = 1).
std::vector<double> SharesOf(const RayAllocationSnapshot& snapshot, size_t mi) {
  double total = 0.0;
  for (float q : snapshot.q[mi]) {
    total += q;
  }
  std::vector<double> shares;
  for (float q : snapshot.q[mi]) {
    shares.push_back(total > 0.0 ? q / total : 0.0);
  }
  return shares;
}

}  // namespace

TEST(FullFaceSunEntrySimulator, SceneCapReachesBothCpuRoutes) {
  for (bool explicit_backend : { false, true }) {
    test::SetEnvVar("LUMICE_TRACE_BACKEND", explicit_backend ? "cpu_backend" : "legacy");
    auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional);
    scene.ms_[0].setting_.resize(1);
    scene.max_hits_ = 8;
    auto& filter = scene.ms_[0].setting_[0].filter_;
    filter.action_ = FilterConfig::kFilterOut;
    filter.symmetry_ = FilterConfig::kSymB;
    EntryExitFilterParam entry{};
    entry.entry_ = 1;
    filter.param_ = SimpleFilterParam{ entry };
    const auto omitted = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    entry.max_len_ = 8;
    filter.param_ = SimpleFilterParam{ entry };
    const auto covered = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    auto low = entry;
    low.max_len_ = 4;
    entry.min_len_ = 5;
    ComplexFilterParam expression{};
    expression.filters_ = { { { 1, SimpleFilterParam{ low } } }, { { 2, SimpleFilterParam{ entry } } } };
    filter.param_ = expression;
    const auto split = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    entry.min_len_ = 6;
    expression.filters_[1][0].second = entry;
    filter.param_ = expression;
    const auto hole = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    entry.min_len_ = 1;
    entry.max_len_ = 7;
    filter.param_ = SimpleFilterParam{ entry };
    const auto shorter = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    expression.filters_.clear();
    filter.symmetry_ = FilterConfig::kSymP | FilterConfig::kSymB;
    entry.min_len_ = 1;
    entry.max_len_ = scene.max_hits_;
    for (IdType exit = 1; exit <= 3; ++exit) {
      entry.exit_ = exit;
      expression.filters_.push_back({ { exit, entry } });
    }
    filter.param_ = expression;
    const auto all_exits = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    expression.filters_.pop_back();
    filter.param_ = expression;
    const auto missing_exit = RunBatchesAndCollect(scene, { Shape(8192) }, explicit_backend);
    EXPECT_FALSE(omitted.empty());
    EXPECT_EQ(covered.size(), omitted.size());
    EXPECT_EQ(split.size(), omitted.size());
    EXPECT_EQ(hole.size(), omitted.size());
    EXPECT_EQ(shorter.size(), omitted.size());
    EXPECT_EQ(all_exits.size(), omitted.size());
    EXPECT_EQ(missing_exit.size(), omitted.size());
    for (size_t i = 0; i < std::min(omitted.size(), covered.size()); ++i) {
      EXPECT_EQ(covered[i].outgoing_w_, omitted[i].outgoing_w_);
      EXPECT_EQ(covered[i].outgoing_d_, omitted[i].outgoing_d_);
      if (i < split.size()) {
        EXPECT_EQ(split[i].outgoing_w_, omitted[i].outgoing_w_);
        EXPECT_EQ(split[i].outgoing_d_, omitted[i].outgoing_d_);
      }
      if (i < all_exits.size()) {
        EXPECT_EQ(all_exits[i].outgoing_w_, omitted[i].outgoing_w_);
        EXPECT_EQ(all_exits[i].outgoing_d_, omitted[i].outgoing_d_);
      }
      if (i < missing_exit.size()) {
        EXPECT_NE(missing_exit[i].outgoing_d_, omitted[i].outgoing_d_);
      }
      if (i < hole.size()) {
        EXPECT_NE(hole[i].outgoing_d_, omitted[i].outgoing_d_);
      }
      if (i < shorter.size()) {
        EXPECT_NE(shorter[i].outgoing_d_, omitted[i].outgoing_d_);
      }
    }
  }
  test::UnsetEnvVar("LUMICE_TRACE_BACKEND");
}

TEST(RayAllocationLegacyPath, AdaptiveDealsByQAndChargesByP) {
  // p = (1, 1), q = (1, 2): the partition must deal 1000 rays as (333, 667) —
  // the partition's own rounding of (333.3, 666.7) — and the corrections are
  // (0.5/(1/3), 0.5/(2/3)) = (1.5, 0.75), so Σ n_i·c_i = 499.5 + 500.25 = 999.75:
  // N up to one ray at the larger correction, which is the stated tolerance.
  constexpr size_t kN = 1000;
  const float kW = 1.0f;
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive);
  auto out = RunLegacy(scene, kN, 1, 7, MakeOnline(scene, { { 1.0f, 2.0f } }));
  ASSERT_EQ(out.batches.size(), 1u);
  ASSERT_EQ(out.all_data.size(), 1u);

  const auto tally = TallyRoots(out.all_data[0], PrismsOfHeights({ 1.0f, 0.3f }));
  ASSERT_EQ(tally.count.size(), 2u) << "both entries must be dealt rays";
  // Dealt by q, not by p (proportional would deal 500/500).
  EXPECT_EQ(tally.count.at(0), 333u);
  EXPECT_EQ(tally.count.at(1), 667u);
  // Every root of entry i was born at w · c_i (before its projected-area entry
  // weight): the per-entry birth-weight sum is n_i · w · c_i to float rounding.
  EXPECT_NEAR(tally.birth.at(0), 333.0 * kW * 1.5, 1e-5 * 333.0 * 1.5);
  EXPECT_NEAR(tally.birth.at(1), 667.0 * kW * 0.75, 1e-5 * 667.0 * 0.75);
  // AC6: Σ n_i · w · c_i == N · w within one ray at the largest correction.
  const double dealt_charge = 333.0 * kW * 1.5 + 667.0 * kW * 0.75;
  EXPECT_NEAR(dealt_charge, static_cast<double>(kN) * kW, 1.5);
  // And the batch charges exactly what it dealt — not `w · N`, and not the
  // weight that entered after the projected-area entry weight.
  EXPECT_NEAR(out.batches[0].emitted_energy_, dealt_charge, 1e-3);
  EXPECT_EQ(out.batches[0].root_ray_count_, kN);
}

TEST(RayAllocationLegacyPath, ColdStartOnUniformPIsBitIdenticalToProportional) {
  // The default's zero-regression claim, stated as the strongest thing it can
  // be: same seed, same scene, adaptive on a fresh RayAllocationOnline (the
  // cold-start uniform deal, which on p = (1, 1) IS p) vs proportional — every
  // root weight, every traced segment, every outgoing ray, and the charged
  // energy are the same bits. Both arms deal (500, 500) and multiply by 1.0f.
  // One batch, because the second adaptive batch deals by what the first
  // measured, and the two prisms do not land the same energy.
  constexpr size_t kN = 1000;
  auto prop = RunLegacy(MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional), kN, 1, 11);
  auto adap_scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive);
  auto adap = RunLegacy(adap_scene, kN, 1, 11, std::make_shared<RayAllocationOnline>(adap_scene));
  ASSERT_EQ(prop.batches.size(), 1u);
  ASSERT_EQ(adap.batches.size(), 1u);
  ASSERT_EQ(prop.all_data.size(), adap.all_data.size());
  EXPECT_EQ(prop.batches[0].emitted_energy_, adap.batches[0].emitted_energy_);
  EXPECT_EQ(prop.batches[0].outgoing_w_, adap.batches[0].outgoing_w_);
  EXPECT_EQ(prop.batches[0].outgoing_d_, adap.batches[0].outgoing_d_);
  const auto& a = prop.all_data[0];
  const auto& c = adap.all_data[0];
  EXPECT_EQ(a.size_, c.size_);
  // Segment-level mismatches are counted, not asserted per row: the first
  // differing segment would otherwise hide every one after it.
  size_t mismatched = 0;
  for (size_t i = 0; i < std::min(a.size_, c.size_); i++) {
    if (a[i].w_ != c[i].w_ || a[i].crystal_idx_ != c[i].crystal_idx_) {
      mismatched++;
    }
  }
  EXPECT_EQ(mismatched, 0u);
  // Positive control on the comparison itself: q != p does move the bits.
  auto skew = RunLegacy(adap_scene, kN, 1, 11, MakeOnline(adap_scene, { { 1.0f, 3.0f } }));
  const auto prisms = PrismsOfHeights({ 1.0f, 0.3f });
  EXPECT_NE(TallyRoots(skew.all_data[0], prisms).count.at(0), TallyRoots(prop.all_data[0], prisms).count.at(0));
}

TEST(RayAllocationLegacyPath, NoSnapshotMakesTheLayerProportional) {
  // adaptive mode, but the batch binds no RayAllocationOnline — the shape of an
  // analysis session (doc/archive/raypath-analysis-panel.md §10): the layer deals by p,
  // whole. Pinned by the dealt counts (500/500) and by every correction being
  // exactly 1.0f (root birth weights == w, emitted == N).
  constexpr size_t kN = 1000;
  auto out = RunLegacy(MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive), kN, 1, 5, nullptr);
  const auto prisms = PrismsOfHeights({ 1.0f, 0.3f });
  const auto tally = TallyRoots(out.all_data[0], prisms);
  EXPECT_EQ(tally.count.at(0), 500u);
  EXPECT_EQ(tally.count.at(1), 500u);
  size_t roots_off_nominal = 0;
  for (size_t i = 0; i < out.all_data[0].size_; i++) {
    if (IsRootSegmentAt(out.all_data[0], i) && std::abs(BirthWeightOf(out.all_data[0][i], prisms) - 1.0) > 1e-5) {
      roots_off_nominal++;
    }
  }
  EXPECT_EQ(roots_off_nominal, 0u);
  EXPECT_EQ(out.batches[0].emitted_energy_, static_cast<float>(kN));
}

TEST(RayAllocationLegacyPath, ContinuationLayerUsesItsOwnCorrectionAndIsNotCharged) {
  // Two layers, both adaptive with DIFFERENT q: layer 0 q = (1, 3), layer 1
  // q = (7, 3). prob = 1 on layer 0 so every filter-pass exit continues.
  //   AC3: emitted_energy_ is layer 0's Σ n_i·c_i·w only — the continuation
  //        hops (which re-deal the SAME rays) add nothing.
  //   AC4: layer 1's roots are the continuation segments re-dealt by ITS q and
  //        scaled by ITS corrections. Each layer-1 root is one continuation
  //        segment times c_1[ci], so Σ_{layer-1 roots} w_/c_1[ci] equals
  //        Σ_{continuation segments} w_ EXACTLY (to summation rounding),
  //        whatever random subset each entry was dealt. Detection power: with
  //        layer 1 left uncorrected the left side reads ≈1.16× the right; with
  //        layer 0's (2, 2/3) applied instead of layer 1's (5/7, 5/3) it reads
  //        ≈2.08× — both far outside the 1e-4 tolerance.
  constexpr size_t kN = 1000;
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive, /*prob=*/1.0f);
  MsInfo second;
  second.prob_ = 0.0f;
  second.setting_.push_back(MakePrismEntry(2, 1.0f, 1.0f));
  second.setting_.push_back(MakePrismEntry(3, 0.3f, 1.0f));
  scene.ms_.push_back(std::move(second));

  auto out = RunLegacy(scene, kN, 1, 3, MakeOnline(scene, { { 1.0f, 3.0f }, { 7.0f, 3.0f } }));
  ASSERT_EQ(out.batches.size(), 1u);
  const auto& all_data = out.all_data[0];

  // Layer-0 crystals are instances 0 and 1 (created in ci order on the first
  // layer); layer-1 crystals are 2 and 3. Corrections per layer:
  //   layer 0: shares p (1/2, 1/2) vs q (1/4, 3/4) → (2, 2/3)
  //   layer 1: shares p (1/2, 1/2) vs q (7/10, 3/10) → (5/7, 5/3)
  const auto c0 = ComputeRayAllocationCorrection({ 1.0f, 1.0f }, { 1.0f, 3.0f });
  const auto c1 = ComputeRayAllocationCorrection({ 1.0f, 1.0f }, { 7.0f, 3.0f });
  const auto prisms = PrismsOfHeights({ 1.0f, 0.3f, 1.0f, 0.3f });
  const auto tally = TallyRoots(all_data, prisms);
  ASSERT_EQ(tally.count.size(), 4u) << "every (layer, entry) must be dealt rays";
  EXPECT_EQ(tally.count.at(0), 250u);
  EXPECT_EQ(tally.count.at(1), 750u);

  // AC3: charged = layer 0 only.
  const double layer0_weight = tally.birth.at(0) + tally.birth.at(1);
  EXPECT_NEAR(layer0_weight, 250.0 * c0[0] + 750.0 * c0[1], 1e-5 * kN);
  EXPECT_NEAR(out.batches[0].emitted_energy_, 250.0 * c0[0] + 750.0 * c0[1], 1e-3);
  EXPECT_NEAR(out.batches[0].emitted_energy_, static_cast<double>(kN), 2.0);

  // AC4: layer 1 re-deals the continuation weight by its own corrections.
  double continuation_weight = 0.0;
  for (size_t i = 0; i < all_data.size_; i++) {
    if (all_data[i].IsContinue()) {
      continuation_weight += all_data[i].w_;
    }
  }
  ASSERT_GT(continuation_weight, 0.0) << "prob=1 on layer 0 must produce continuations";
  const size_t layer1_roots = tally.count.at(2) + tally.count.at(3);
  // Layer 1 deals its (continuation count) rays as (7/10, 3/10) of that count.
  EXPECT_NEAR(static_cast<double>(tally.count.at(2)), 0.7 * static_cast<double>(layer1_roots), 1.0);
  // Each layer-1 root carries one continuation segment's weight times c_1[ci]
  // times its own projected-area entry weight; BirthWeightOf divides the entry
  // weight out, leaving the corrected continuation weight.
  const double undone = tally.birth.at(2) / c1[0] + tally.birth.at(3) / c1[1];
  EXPECT_NEAR(undone, continuation_weight, continuation_weight * 1e-4);
}


// --- Ray allocation: the online loop that delivers q ------------------------ //
//
// The pieces the loop is made of, each pinned on its own, then the loop as a whole:
//   1. the tally hook inside SimulateOneWavelength counts what the partition dealt
//      and sums what truly exited — the SAME rays, at the same point, that the
//      batch hands the consumer, with the entry's own correction divided out;
//   2. ComputeAdaptiveRayAllocationWeights: p_i = 0 stays 0 whatever the tally says,
//      a zero-exit live entry lands on the floor, the floor's K counts live entries
//      only, and the design's calibration numbers reproduce its .30/.50/.20;
//   3. RayAllocationOnline: the cold start is uniform over the live entries (AC3),
//      and every batch deals by the q the batches before it measured (AC4: the
//      charge is what that batch emitted under ITS q);
//   4. on a scene with a real energy skew the running q moves in the Neyman
//      direction and a rare entry never falls under the floor (AC3);
//   5. AC8, the starvation fixed point: without the floor a zero-exit entry is dealt
//      nothing forever, with it the entry keeps its 1%/K;
//   6. RayAllocationInputsChanged: the fields a recommit may change without a cold
//      start, and the ones it may not.

namespace {

// A raypath filter on a prism: `path` in the user's 1-based face numbering.
FilterConfig RaypathFilterIn(const std::vector<IdType>& path) {
  return FilterConfig{ kInvalidId, FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD,
                       FilterConfig::kFilterIn, RaypathFilterParam{ path } };
}

// Entry A: every raypath (p = 1); entry B: only the 3-5-7-3 path (a small fraction of
// B's rays exit at all, so E[e²]_B per dealt ray is far below A's). Under Neyman the
// rare-exit entry's share must drop below its energy share, and a small-p copy of the
// unfiltered crystal must rise above its energy share — the two directions the user's
// 120° halo scene turns on (there the rare entry carried 246× the energy per exit).
SceneConfig MakeSkewedScene(float p_a, float p_b, float p_c) {
  SceneConfig scene;
  scene.ray_num_ = 0;
  scene.max_hits_ = 6;
  scene.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  scene.light_source_.param_ = SunParam{ 20.0f, 0.0f, 0.5f };
  scene.light_source_.spectrum_ = std::vector<WlParam>{ { 550.0f, 1.0f } };
  MsInfo ms;
  ms.prob_ = 0.0f;
  ms.setting_.push_back(MakePrismEntry(0, 1.0f, p_a));
  auto b = MakePrismEntry(1, 1.0f, p_b);
  b.filter_ = RaypathFilterIn({ 3, 5, 7, 3 });
  ms.setting_.push_back(std::move(b));
  ms.setting_.push_back(MakePrismEntry(2, 1.0f, p_c));
  scene.ms_.push_back(std::move(ms));
  return scene;
}

}  // namespace

TEST(RayAllocationOnlineTally, TalliesTheDealtRaysAndTheTrueExits) {
  // Cold start on p = (1, 1) deals (N/2, N/2) at correction 1, so the tally's Σw
  // per entry is exactly Σ over that entry's outgoing segments, and the two
  // entries together are exactly the batch's outgoing_w_ — the same rays, read at
  // the same point. Not "within 5%": the same numbers.
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive);
  auto online = std::make_shared<RayAllocationOnline>(scene);
  constexpr size_t kRays = 40'000;
  auto out = RunLegacy(scene, kRays, 1, 91, online);
  ASSERT_EQ(out.batches.size(), 1u);
  const auto tally = online->Cumulative();
  ASSERT_EQ(tally.size(), 1u);
  ASSERT_EQ(tally[0].size(), 2u);
  EXPECT_EQ(tally[0][0].rays, kRays / 2);
  EXPECT_EQ(tally[0][1].rays, kRays / 2);
  double outgoing = 0.0;
  for (float w : out.batches[0].outgoing_w_) {
    outgoing += w;
  }
  ASSERT_GT(outgoing, 0.0);
  EXPECT_NEAR(tally[0][0].sum_w + tally[0][1].sum_w, outgoing, outgoing * 1e-9);
  EXPECT_NEAR(tally[0][0].sum_w, OutgoingWeightOf(out.all_data[0], 0), 1e-6);
  EXPECT_NEAR(tally[0][1].sum_w, OutgoingWeightOf(out.all_data[0], 1), 1e-6);
  // Σw² ≤ (Σw)² and > 0: the second moment is of the same rays, not of a
  // different set.
  EXPECT_GT(tally[0][0].sum_w2, 0.0);
  EXPECT_LE(tally[0][0].sum_w2, tally[0][0].sum_w * tally[0][0].sum_w);
}

TEST(RayAllocationOnlineTally, DividesTheEntrysOwnCorrectionOut) {
  // q = (1, 3) on p = (1, 1): corrections (2, 2/3). Every exit of entry i was
  // accumulated at w · c_i; the tally must hold w, so Σw_tally · c_i equals the
  // Σ of the entry's outgoing segments as traced. The two ways to get this wrong
  // read 2× / 1.5× on one entry and 2/3× / 0.67× on the other.
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive);
  auto online = MakeOnline(scene, { { 1.0f, 3.0f } });
  const auto seeded = online->Cumulative();  // the synthetic seed, to subtract
  auto out = RunLegacy(scene, 20'000, 1, 17, online);
  const auto tally = online->Cumulative();
  const auto c = ComputeRayAllocationCorrection({ 1.0f, 1.0f }, { 1.0f, 3.0f });
  for (size_t ci = 0; ci < 2; ci++) {
    const double measured = tally[0][ci].sum_w - seeded[0][ci].sum_w;
    const double traced = OutgoingWeightOf(out.all_data[0], static_cast<IdType>(ci));
    ASSERT_GT(traced, 0.0) << "entry " << ci;
    EXPECT_NEAR(measured * c[ci], traced, traced * 1e-5) << "entry " << ci;
  }
}

TEST(AdaptiveRayAllocationWeights, ASwitchedOffEntryStaysOffWhateverTheTallySays) {
  // p_0 = 0 with a fat tally (a misuse the code must be indifferent to): q_0 == 0
  // exactly, no floor. K counts the two live entries, so the floor is 0.005.
  std::vector<RayAllocationEntryTally> stats(3);
  stats[0] = { 100.0, 100.0, 1000 };
  stats[1] = { 10.0, 10.0, 1000 };
  stats[2] = { 10.0, 10.0, 1000 };
  auto q = ComputeAdaptiveRayAllocationWeights({ 0.0f, 0.5f, 0.5f }, stats);
  ASSERT_EQ(q.size(), 3u);
  EXPECT_EQ(q[0], 0.0f);
  EXPECT_NEAR(q[1], 0.5f, 1e-6f);
  EXPECT_NEAR(q[2], 0.5f, 1e-6f);
}

TEST(AdaptiveRayAllocationWeights, AZeroExitLiveEntryLandsOnTheFloorNotOnZero) {
  // Entry 1 was dealt rays and none exited: raw = 0, so Neyman alone would deal it
  // nothing. Entry 2 was dealt nothing at all (a deep layer no ray reached): same —
  // nothing measured is not "measured to be zero", and both are dealt something.
  // What they are dealt is the relative floor p_norm / R, which here exceeds the
  // absolute 0.01/K: K = 2 → p_norm = 0.5, q = 0.25 (not 0.005); K = 3 → p_norm =
  // 1/3, q = 1/6 (not 0.01/3). A zero-exit entry with an ordinary p keeps half its
  // proportional share — that is the relative floor doing its job, not a side effect.
  static_assert(kRayAllocationRelativeFloorRatio == 2.0, "expected values below are for R = 2");
  std::vector<RayAllocationEntryTally> stats(3);
  stats[0] = { 10.0, 10.0, 1000 };
  stats[1] = { 0.0, 0.0, 1000 };
  stats[2] = {};
  auto q = ComputeAdaptiveRayAllocationWeights({ 0.5f, 0.5f, 0.0f }, stats);
  EXPECT_NEAR(q[0], 1.0f, 1e-6f);
  EXPECT_FLOAT_EQ(q[1], 0.25f);
  EXPECT_EQ(q[2], 0.0f);
  auto q3 = ComputeAdaptiveRayAllocationWeights({ 0.5f, 0.5f, 0.5f }, stats);
  EXPECT_NEAR(q3[0], 1.0f, 1e-6f);
  EXPECT_NEAR(q3[1], 1.0f / 6.0f, 1e-6f);
  EXPECT_NEAR(q3[2], 1.0f / 6.0f, 1e-6f);
}

TEST(AdaptiveRayAllocationWeights, RelativeFloorProtectsANeymanSuppressedParryLikeEntry) {
  // The shape the relative floor was introduced for: a filter_in entry at an
  // ordinary p whose narrow raypath almost never passes, so its per-dealt-ray E[e²]
  // is tiny (entry 1), next to an unfiltered crystal at the same p (entry 0), plus a
  // rare, high-energy entry Neyman RAISES far above its p (entry 2, the design
  // calibration's). Pinned: (a) Neyman alone would push entry 1 under p_norm / R —
  // so the floor is what the assertion measures, not a vacuous bound; (b) with the
  // floor it is dealt at least p_norm / R, i.e. its normalized share is ≥ p_norm /
  // (R · Σq); (c) the entries Neyman keeps at or above their floor carry their
  // Neyman value unchanged; (d) their normalized share is diluted by at most
  // 1 / (1 + 1/R + 0.01) — bounded, not zero.
  const std::vector<float> p = { 0.4995f, 0.4995f, 0.001f };
  const double e2[3] = { 1.0e-3, 1.0e-7, 1.1e-2 };
  std::vector<RayAllocationEntryTally> stats(3);
  for (size_t i = 0; i < 3; i++) {
    stats[i].rays = 100'000;
    stats[i].sum_w2 = e2[i] * 100'000.0;
  }
  double raw[3];
  double raw_total = 0.0;
  for (size_t i = 0; i < 3; i++) {
    raw[i] = static_cast<double>(p[i]) * std::sqrt(e2[i]);
    raw_total += raw[i];
  }
  const double sum_p = static_cast<double>(p[0]) + p[1] + p[2];
  const auto q = ComputeAdaptiveRayAllocationWeights(p, stats);
  const double q_total = static_cast<double>(q[0]) + q[1] + q[2];

  const double p_norm1 = p[1] / sum_p;
  const double rel_floor1 = p_norm1 / kRayAllocationRelativeFloorRatio;
  ASSERT_LT(raw[1] / raw_total, rel_floor1) << "(a) the input must put Neyman under the relative floor";
  ASSERT_GT(rel_floor1, 0.01 / 3.0) << "(a) and the relative floor, not the absolute one, must be what binds";
  EXPECT_FLOAT_EQ(q[1], static_cast<float>(rel_floor1)) << "(b)";
  EXPECT_GE(q[1] / q_total, p_norm1 / (kRayAllocationRelativeFloorRatio * q_total)) << "(b), normalized";
  for (size_t i : { size_t{ 0 }, size_t{ 2 } }) {
    const double share = raw[i] / raw_total;
    if (share < (p[i] / sum_p) / kRayAllocationRelativeFloorRatio) {
      ADD_FAILURE() << "(c) entry " << i << " must be one the floor does not bind";
      continue;
    }
    EXPECT_FLOAT_EQ(q[i], static_cast<float>(share)) << "(c) entry " << i;
    EXPECT_GE(q[i] / q_total, share / (1.0 + 1.0 / kRayAllocationRelativeFloorRatio + 0.01)) << "(d) entry " << i;
  }
  EXPECT_GT(raw[2] / raw_total, 5.0 * p[2] / sum_p) << "entry 2 is one Neyman raises, far above its p";
}

TEST(AdaptiveRayAllocationWeights, ReproducesTheDesignCalibration) {
  // The three entries the design was calibrated on (E[e²] per emitted ray from
  // 5×20k-ray probes of the user's scene): p = (.4995, .4995, .001), E[e²] =
  // (1.0e-7, 2.8e-7, 1.1e-2) → Neyman q = (.30, .50, .20). The rare entry's share
  // rises 200× over its energy share; that is the number the whole scrum is for.
  // The relative floor p_norm / R does not bind anywhere here (0.25, 0.25, 0.0005
  // against 0.30, 0.50, 0.20): an entry Neyman raises is never floored.
  std::vector<RayAllocationEntryTally> stats(3);
  const double e2[3] = { 1.0e-7, 2.8e-7, 1.1e-2 };
  for (size_t i = 0; i < 3; i++) {
    stats[i].rays = 100'000;
    stats[i].sum_w2 = e2[i] * 100'000.0;
  }
  auto q = ComputeAdaptiveRayAllocationWeights({ 0.4995f, 0.4995f, 0.001f }, stats);
  const float total = q[0] + q[1] + q[2];
  EXPECT_NEAR(q[0] / total, 0.30f, 0.01f);
  EXPECT_NEAR(q[1] / total, 0.50f, 0.01f);
  EXPECT_NEAR(q[2] / total, 0.20f, 0.01f);
}

TEST(RayAllocationOnline, ColdStartDealsTheLiveEntriesUniformly) {
  // AC3. Before any batch is measured the snapshot deals every p_i > 0 entry the
  // same share and a p_i = 0 entry nothing — not p (the small-sample pilot's
  // failure was dealing a rare entry by its tiny p), not anything else. Two
  // layers with different live counts pin that K is per layer.
  auto scene = MakeSkewedScene(0.5f, 0.3f, 0.0f);
  MsInfo second;
  second.prob_ = 0.0f;
  second.setting_.push_back(MakePrismEntry(3, 1.0f, 0.9f));
  second.setting_.push_back(MakePrismEntry(4, 0.3f, 0.1f));
  scene.ms_.push_back(std::move(second));
  RayAllocationOnline online(scene);
  const auto snapshot = online.Load();
  ASSERT_NE(snapshot, nullptr);
  ASSERT_EQ(snapshot->q.size(), 2u);
  const auto s0 = SharesOf(*snapshot, 0);
  EXPECT_DOUBLE_EQ(s0[0], 0.5);
  EXPECT_DOUBLE_EQ(s0[1], 0.5);
  EXPECT_DOUBLE_EQ(s0[2], 0.0);
  const auto s1 = SharesOf(*snapshot, 1);
  EXPECT_DOUBLE_EQ(s1[0], 0.5);
  EXPECT_DOUBLE_EQ(s1[1], 0.5);
  // And that IS what the first batch deals by: p = (1, 1) on the two-entry scene
  // is uniform already, so use p = (3, 1) — proportional would deal 750/250,
  // the cold start 500/500.
  auto two = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive);
  two.ms_[0].setting_[0].crystal_proportion_ = 3.0f;
  auto out = RunLegacy(two, 1000, 1, 5, std::make_shared<RayAllocationOnline>(two));
  const auto roots = TallyRoots(out.all_data[0], PrismsOfHeights({ 1.0f, 0.3f }));
  EXPECT_EQ(roots.count.at(0), 500u);
  EXPECT_EQ(roots.count.at(1), 500u);
  // Dealt uniformly but charged by p: corrections (0.75/0.5, 0.25/0.5) = (1.5, 0.5).
  EXPECT_NEAR(roots.birth.at(0), 500.0 * 1.5, 1e-5 * 500.0 * 1.5);
  EXPECT_NEAR(roots.birth.at(1), 500.0 * 0.5, 1e-5 * 500.0 * 0.5);
  EXPECT_NEAR(out.batches[0].emitted_energy_, 1000.0, 1e-3);
}

TEST(RayAllocationOnline, EachBatchDealsByWhatTheBatchesBeforeItMeasuredAndChargesWhatItEmitted) {
  // AC4. Three batches on the skewed scene through ONE RayAllocationOnline. Batch
  // 0 deals uniformly (nothing measured yet); batch 1 deals by what batch 0
  // measured; batch 2 by batches 0+1. Pinned per batch: the deal changed between
  // batch 0 and batch 1 (the loop is live), and emitted_energy_ equals Σ over the
  // batch's roots of w at birth — the charge follows the q THAT batch was dealt
  // by, whatever it was, to the partition's ±1-ray rounding at the largest
  // correction.
  auto scene = MakeSkewedScene(1.0f, 1.0f, 0.05f);
  auto online = std::make_shared<RayAllocationOnline>(scene);
  constexpr size_t kN = 6000;
  auto out = RunLegacy(scene, kN, 3, 23, online);
  ASSERT_EQ(out.batches.size(), 3u);
  ASSERT_EQ(out.all_data.size(), 3u);
  const auto prisms = PrismsOfHeights({ 1.0f, 1.0f, 1.0f });
  std::vector<RootTally> roots;
  for (const auto& all_data : out.all_data) {
    roots.push_back(TallyRoots(all_data, prisms, &scene));
  }
  // Batch 0: the cold start, 2000 each.
  EXPECT_EQ(roots[0].count.at(0), 2000u);
  EXPECT_EQ(roots[0].count.at(1), 2000u);
  EXPECT_EQ(roots[0].count.at(2), 2000u);
  // Batch 1: no longer uniform — the filtered entry got fewer, the unfiltered more.
  EXPECT_LT(roots[1].count.at(1), 2000u);
  EXPECT_GT(roots[1].count.at(0), 2000u);
  for (size_t b = 0; b < 3; b++) {
    double charged = 0.0;
    for (const auto& [id, w] : roots[b].birth) {
      charged += w;
    }
    EXPECT_NEAR(out.batches[b].emitted_energy_, charged, 1e-2) << "batch " << b;
    // Σ n_i·c_i = N + Σ δ_i·c_i with |δ_i| < 1 the partition's rounding, so the
    // slack is a couple of rays at the largest correction — the floored entry's,
    // bounded by (p_i/ΣP)/(0.01/K) = (1/2.05)/(0.01/3) ≈ 146.
    EXPECT_NEAR(charged, static_cast<double>(kN), 300.0) << "batch " << b;
  }
  // The cumulative tally counts every dealt ray of every batch.
  const auto tally = online->Cumulative();
  EXPECT_EQ(tally[0][0].rays + tally[0][1].rays + tally[0][2].rays, 3 * kN);
}

TEST(RayAllocationOnline, EmittedEnergyIsTheExactChargeWhenTheRelativeFloorBinds) {
  // The charge must not care which floor shaped q: emitted_energy_ is Σ n_i · c_i
  // over what the partition actually dealt, c_i = (p_i/ΣP)/(q_i/ΣQ), whatever q
  // is. Pinned bit for bit on a batch the relative floor does bind: the tally is
  // seeded so Neyman alone would deal the filtered entry 1 a share of 0.05/2.05 ≈
  // 0.024, under its p_norm / R = 1/6, so the batch is dealt by the floored q —
  // and the unfloored entries' ΣQ-normalized shares are diluted by it.
  static_assert(kRayAllocationRelativeFloorRatio == 2.0, "the seeded shares below assume R = 2");
  auto scene = MakeSkewedScene(1.0f, 1.0f, 1.0f);
  auto online = MakeOnline(scene, { { 1.0f, 0.05f, 1.0f } });
  const auto snapshot = online->Load();
  ASSERT_EQ(snapshot->q.size(), 1u);
  const std::vector<float> q = snapshot->q[0];
  ASSERT_EQ(q.size(), 3u);
  ASSERT_FLOAT_EQ(q[1], static_cast<float>((1.0 / 3.0) / kRayAllocationRelativeFloorRatio))
      << "the relative floor, not Neyman's 0.024, must be what entry 1 is dealt by";
  EXPECT_FLOAT_EQ(q[0], static_cast<float>(1.0 / 2.05)) << "an unfloored entry keeps its Neyman value";

  constexpr size_t kN = 6000;
  auto out = RunLegacy(scene, kN, 1, 31, online);
  ASSERT_EQ(out.batches.size(), 1u);
  const auto roots = TallyRoots(out.all_data[0], PrismsOfHeights({ 1.0f, 1.0f, 1.0f }), &scene);
  ASSERT_EQ(roots.count.size(), 3u);
  const double q_total = static_cast<double>(q[0]) + q[1] + q[2];
  EXPECT_NEAR(static_cast<double>(roots.count.at(1)), kN * q[1] / q_total, 1.0) << "dealt by the floored q";

  // The charge, from the definition: N + Σ n_i · (c_i − 1) on the first layer
  // (Σ n_i = N, so this is Σ n_i · c_i), times the source's weight — 1 for this
  // one-line spectrum, as the proportional test pins.
  const std::vector<float> p = { 1.0f, 1.0f, 1.0f };
  const auto c = ComputeRayAllocationCorrection(p, q);
  double expected = static_cast<double>(kN);
  size_t dealt = 0;
  for (size_t i = 0; i < 3; i++) {
    expected += static_cast<double>(roots.count.at(i)) * (static_cast<double>(c[i]) - 1.0);
    dealt += roots.count.at(i);
  }
  ASSERT_EQ(dealt, kN);
  EXPECT_EQ(out.batches[0].emitted_energy_, static_cast<float>(expected)) << "bit for bit";
  // And it is what the roots were actually born with, to summation rounding.
  double charged = 0.0;
  for (const auto& [id, w] : roots.birth) {
    charged += w;
  }
  EXPECT_NEAR(out.batches[0].emitted_energy_, charged, 1e-2);
  // Unbiased to the partition's rounding: |Σ n_i·c_i − N| < Σ c_i (|δ_i| < 1).
  EXPECT_LT(std::abs(expected - static_cast<double>(kN)), static_cast<double>(c[0]) + c[1] + c[2]);
}

TEST(RayAllocationOnline, MovesQInTheNeymanDirectionOnARealEnergySkew) {
  // Energy shares p = (1, 1, 0.05). Entry B keeps one raypath of A's crystal, so
  // per dealt ray it lands a small fraction of A's energy: its q share must fall
  // below its p share. Entry C is A's crystal at 1/20 the share: per ray it lands
  // what A does, so Neyman keeps q_C/q_A == p_C/p_A — the small share alone is not
  // a reason to move (only a per-ray energy difference is; the user's scene had
  // both, which is why its rare entry rose 200×). Ten batches of 6000 rays — the
  // budget the pilot used to converge on, now spent by the render itself.
  auto scene = MakeSkewedScene(1.0f, 1.0f, 0.05f);
  auto online = std::make_shared<RayAllocationOnline>(scene);
  (void)RunLegacy(scene, 6000, 10, 29, online);
  const auto shares = SharesOf(*online->Load(), 0);
  const double qa = shares[0];
  const double qb = shares[1];
  const double qc = shares[2];
  EXPECT_LT(qb / qa, 0.5) << "the filtered entry lands far less per ray; Neyman must deal it less than p does";
  EXPECT_GT(qb, 0.0) << "but never nothing: the floor is what keeps a rare entry alive";
  EXPECT_NEAR(qc / qa, 0.05, 0.015) << "same crystal, same per-ray energy: the share is p's";
  // The tally behind it, as the design's own diagnostic: B lands far less per
  // dealt ray than A.
  const auto tally = online->Cumulative();
  EXPECT_LT(tally[0][1].sum_w / static_cast<double>(tally[0][1].rays),
            0.5 * tally[0][0].sum_w / static_cast<double>(tally[0][0].rays));
}

TEST(RayAllocationOnline, ARareEntryNeverFallsUnderTheFloorAcrossBatches) {
  // AC3, the online half: the floor is applied to every published snapshot, so a
  // rare entry is dealt at least 1%/K of every batch — and is therefore measured
  // every batch, which is what keeps the loop from the starvation fixed point
  // (pinned in the abstract by the test after this one). The filtered entry at
  // p = 0.02 is the rare one; K = 3. The floor is on q as published (the vector
  // is returned unnormalized past the floor, see ComputeAdaptiveRayAllocationWeights),
  // which is what the partition is handed.
  auto scene = MakeSkewedScene(1.0f, 0.02f, 1.0f);
  auto online = std::make_shared<RayAllocationOnline>(scene);
  // The absolute floor — a sufficient bound, not the exact one: here the relative
  // floor p_norm / R = (0.02 / 2.02) / 2 ≈ 0.005 is the tighter of the two.
  const float floor = 0.01f / 3.0f;
  size_t min_dealt = std::numeric_limits<size_t>::max();
  for (int b = 0; b < 8; b++) {
    const auto before = online->Cumulative();
    auto out = RunLegacy(scene, 3000, 1, static_cast<uint32_t>(101 + b), online);
    EXPECT_GE(online->Load()->q[0][1], floor) << "batch " << b;
    const auto after = online->Cumulative();
    min_dealt = std::min(min_dealt, after[0][1].rays - before[0][1].rays);
  }
  EXPECT_GT(min_dealt, 0u) << "the rare entry must be dealt rays on every batch";
}

TEST(RayAllocationOnline, TheFloorIsWhatKeepsAZeroExitEntryFromStarvingForever) {
  // AC8. A tally-then-reallocate loop without a floor has an absorbing state: an
  // entry the tally saw no exit from gets q = 0, is dealt nothing next round, and
  // so records no exit next round either — Σw²/n = 0 → q = 0, forever. Modelled
  // here exactly as the design's Monte Carlo did: three rounds of "deal by q,
  // tally, recompute q" on a synthetic entry whose exits arrive at rate h per dealt
  // ray, once with the floor (the shipped ComputeAdaptiveRayAllocationWeights) and
  // once with the floor stripped (the same normalization with ε = 0).
  const float p[3] = { 0.5f, 0.5f, 0.001f };
  const double h[3] = { 0.2, 0.2, 0.05 };  // exit rate per dealt ray; entry 2 is rare
  auto no_floor = [](const std::vector<float>& pv, const std::vector<RayAllocationEntryTally>& st) {
    std::vector<float> q(3, 0.0f);
    double total = 0.0;
    double raw[3] = { 0.0, 0.0, 0.0 };
    for (size_t i = 0; i < 3; i++) {
      if (pv[i] > 0.0f && st[i].rays > 0 && st[i].sum_w2 > 0.0) {
        raw[i] = pv[i] * std::sqrt(st[i].sum_w2 / static_cast<double>(st[i].rays));
        total += raw[i];
      }
    }
    for (size_t i = 0; i < 3; i++) {
      q[i] = total > 0.0 ? static_cast<float>(raw[i] / total) : 0.0f;
    }
    return q;
  };
  auto simulate = [&](bool with_floor) {
    // Round 0: a deal so small the rare entry (p = 0.001 → 1 ray of 1000) sees
    // no exit. Deterministic tally: exits = floor(h · rays), each at w = 1.
    std::vector<float> q = { p[0], p[1], p[2] };
    std::vector<size_t> dealt_last(3, 0);
    for (int round = 0; round < 3; round++) {
      std::vector<double> carry(3, 0.0);
      auto n = PartitionCrystalRayNum(q, 1000, carry);
      std::vector<RayAllocationEntryTally> st(3);
      for (size_t i = 0; i < 3; i++) {
        st[i].rays = n[i];
        const auto exits = static_cast<size_t>(h[i] * static_cast<double>(n[i]));
        st[i].sum_w = st[i].sum_w2 = static_cast<double>(exits);
        dealt_last[i] = n[i];
      }
      q = with_floor ? ComputeAdaptiveRayAllocationWeights({ p[0], p[1], p[2] }, st) :
                       no_floor({ p[0], p[1], p[2] }, st);
    }
    return std::make_pair(q, dealt_last);
  };
  auto [q_none, dealt_none] = simulate(false);
  EXPECT_EQ(q_none[2], 0.0f) << "without a floor the rare entry is absorbed at q = 0";
  EXPECT_EQ(dealt_none[2], 0u) << "and dealt nothing — the fixed point";
  auto [q_floor, dealt_floor] = simulate(true);
  // p = 0.001 puts the relative floor (p_norm / R ≈ 0.0005) under the absolute one,
  // so this pins the absolute floor; the relative floor's zero-exit case is
  // AZeroExitLiveEntryLandsOnTheFloorNotOnZero.
  EXPECT_FLOAT_EQ(q_floor[2], 0.01f / 3.0f) << "the floor holds the rare entry at 1%/K";
  EXPECT_GT(dealt_floor[2], 0u) << "so it keeps being dealt rays, and can be measured";
}

TEST(RayAllocationInputsChanged, IndifferentFieldsDoNotRestartTheTallyAndTheOthersDo) {
  // The fields a recommit may change while the tally is carried forward are the
  // ones the statistic cannot depend on: the ray budget, the GPU geometry clock
  // and the mode switch itself. Anything else — a proportion, the sun, a
  // crystal, a filter, a layer — is a new statistic.
  const auto base = MakeSkewedScene(1.0f, 1.0f, 0.05f);
  auto same = base;
  same.ray_num_ = 123456;
  same.geom_clock_ = 64;
  same.ray_allocation_ = SceneConfig::RayAllocationMode::kProportional;
  EXPECT_FALSE(RayAllocationInputsChanged(base, same));
  auto proportion = base;
  proportion.ms_[0].setting_[2].crystal_proportion_ = 0.2f;
  EXPECT_TRUE(RayAllocationInputsChanged(base, proportion));
  auto sun = base;
  sun.light_source_.param_ = SunParam{ 40.0f, 0.0f, 0.5f };
  EXPECT_TRUE(RayAllocationInputsChanged(base, sun));
  auto layer = base;
  layer.ms_.push_back(layer.ms_[0]);
  EXPECT_TRUE(RayAllocationInputsChanged(base, layer));
  auto filter = base;
  filter.ms_[0].setting_[1].filter_ = RaypathFilterIn({ 3, 5, 7 });
  EXPECT_TRUE(RayAllocationInputsChanged(base, filter));
}

}  // namespace lumice

TEST(LayerRayDeal, CarryClocksAndFirstLayerCharge) {
  lumice::MsInfo layer;
  layer.setting_.resize(3);
  layer.setting_[0].crystal_proportion_ = 1.0f;
  layer.setting_[1].crystal_proportion_ = 3.0f;
  layer.setting_[2].crystal_proportion_ = 0.0f;
  const std::vector<float> q{ 3.0f, 1.0f, 0.0f };
  std::vector<double> carry(3, 0.0);
  size_t totals[3]{};
  double charge = 0.0;
  for (int batch = 0; batch < 4; ++batch) {
    const auto deal = DealLayerRays(lumice::SceneConfig::RayAllocationMode::kAdaptive, layer, &q, 1, carry, true);
    EXPECT_TRUE(deal.allocation.adaptive);
    EXPECT_EQ(deal.counts[0] + deal.counts[1] + deal.counts[2], 1u);
    EXPECT_EQ(deal.counts[2], 0u);
    for (size_t ci = 0; ci < 3; ++ci) {
      totals[ci] += deal.counts[ci];
    }
    charge += 1.0 + deal.emitted_equivalent_delta;
  }
  EXPECT_EQ(totals[0], 3u);
  EXPECT_EQ(totals[1], 1u);
  EXPECT_DOUBLE_EQ(charge, 3.0 * static_cast<double>(1.0f / 3.0f) + 3.0);
  EXPECT_EQ(carry, (std::vector<double>{ 0.0, 0.0, 0.0 }));
  for (size_t budget : { 0u, 1u, 7u, 19u }) {
    std::vector<double> fresh(3, 0.0);
    const auto deal =
        DealLayerRays(lumice::SceneConfig::RayAllocationMode::kProportional, layer, &q, budget, fresh, false);
    EXPECT_FALSE(deal.allocation.adaptive);
    EXPECT_EQ(deal.counts[0] + deal.counts[1] + deal.counts[2], budget);
    EXPECT_DOUBLE_EQ(deal.emitted_equivalent_delta, 0.0);
    EXPECT_EQ(deal.allocation.corrections, (std::vector<float>{ 1.0f, 1.0f, 1.0f }));
  }
}

TEST(LampRayAllocation, DiscreteLinesRetainIndependentCounts) {
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 16383.0f;
  layer.setting_[1].crystal_proportion_ = 1.0f;
  lumice::LampRayAllocation allocation;
  std::array<size_t, 2> bright{};
  for (size_t batch = 0; batch < 8; ++batch) {
    for (size_t line = 0; line < 2; ++line) {
      const auto deal =
          allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, 8192, line);
      EXPECT_EQ(deal.counts[0] + deal.counts[1], 8192u);
      bright[line] += deal.counts[1];
    }
  }
  EXPECT_EQ(bright, (std::array<size_t, 2>{ 4, 4 }));
}

TEST(LampRayAllocation, WorkersShareRemainderWithoutSharingTraceLifetime) {
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 65535.0f;
  layer.setting_[1].crystal_proportion_ = 1.0f;
  lumice::LampRayAllocation allocation;
  std::atomic<size_t> bright{ 0 };
  std::vector<std::thread> workers;
  std::array<lumice::LayerRayDeal, 8> deals;
  for (size_t worker = 0; worker < deals.size(); ++worker) {
    workers.emplace_back([&, worker]() {
      deals[worker] = allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, 8192, 0);
      bright.fetch_add(deals[worker].counts[1]);
    });
  }
  for (auto& worker : workers) {
    worker.join();
  }
  EXPECT_EQ(bright.load(), 1u);
  // Deals remain usable after every worker has finished and the allocator has
  // advanced. A backend and its CPU replay borrow these same immutable values.
  for (const auto& deal : deals) {
    EXPECT_EQ(deal.counts[0] + deal.counts[1], 8192u);
    EXPECT_DOUBLE_EQ(deal.emitted_equivalent_delta, 0.0);
  }
}

TEST(LampRayAllocation, PendingDealKeepsItsAdaptiveSnapshotAndCharge) {
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 1.0f;
  layer.setting_[1].crystal_proportion_ = 3.0f;
  lumice::LampRayAllocation allocation;
  const std::vector<float> cold{ 1.0f, 1.0f };
  const auto pending = allocation.Deal(lumice::SceneConfig::RayAllocationMode::kAdaptive, layer, &cold, 8, 0);
  const std::vector<float> next{ 3.0f, 1.0f };
  const auto other = allocation.Deal(lumice::SceneConfig::RayAllocationMode::kAdaptive, layer, &next, 8, 0);
  EXPECT_EQ(pending.counts[0], 4u);
  EXPECT_EQ(pending.counts[1], 4u);
  EXPECT_EQ(pending.allocation.corrections, (std::vector<float>{ 0.5f, 1.5f }));
  EXPECT_DOUBLE_EQ(pending.emitted_equivalent_delta, 0.0);
  EXPECT_EQ(other.counts[0], 6u);
  EXPECT_EQ(other.counts[1], 2u);
  EXPECT_EQ(other.allocation.corrections, (std::vector<float>{ 1.0f / 3.0f, 3.0f }));
  EXPECT_DOUBLE_EQ(8.0 + other.emitted_equivalent_delta, 6.0 * static_cast<double>(1.0f / 3.0f) + 6.0);
}

// ---- Persistent-carry precision contract ----
//
// The Lamp mixture deal keeps one carry vector alive across every physics
// batch and worker (LampRayAllocation), so PartitionCrystalRayNum's
// normalization error compounds batch after batch. Summing the proportions in
// float made Σshare deviate from 1 by up to the float epsilon relative; each
// deal conserves carry mass as Σcarry' = Σcarry + (Σshare − 1)·ray_num, so
// that error pumped the conserved carry unboundedly: with [1.f, 0.2f] at 8192
// rays/batch the deficit outgrew the two-entry index vector and partial_sort
// walked off its end (ASan heap-buffer-overflow at ~30.2M cumulative roots,
// ~3687 batches), and with [1.f, 5e-8f] the drift mass locked whole rays in a
// grant/reclaim vortex that starved the rare entry (1 dealt where 2.097 had
// accumulated). The cases below pin the double-sum normalization contract
// with long in-process batch loops over the real deal path; each also checks
// every batch's exact total and the telescoped identity
//   cum_i = share_i · total − carry_i(final),
// which bounds the cumulative deviation of every entry by one ray over any
// batch count, except entries inside a surplus reclaim's ledger-repayment
// window (see PartitionCrystalRayNum.SurplusReclaimRanksByCumulativeBurden).

namespace {

// Drives `batches` deals of `ray_num` rays through `allocation` on line 0,
// asserting each batch's dealt total is exactly `ray_num`, and returns the
// per-entry cumulative counts.
std::vector<unsigned long long> DealLongSequence(lumice::LampRayAllocation& allocation, const lumice::MsInfo& layer,
                                                 size_t ray_num, size_t batches) {
  std::vector<unsigned long long> cumulative(layer.setting_.size(), 0ULL);
  for (size_t batch = 0; batch < batches; ++batch) {
    const auto deal =
        allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, ray_num, 0);
    size_t total = 0;
    for (size_t ci = 0; ci < layer.setting_.size(); ++ci) {
      total += deal.counts[ci];
      cumulative[ci] += deal.counts[ci];
    }
    EXPECT_EQ(total, ray_num) << "batch " << batch << " dealt " << total << " of " << ray_num;
  }
  return cumulative;
}

// The telescoped identity above holds for any batch count; on a scene whose
// deals never fire the surplus branch (every two-entry scene, and every scene
// these tests drive — see the burden-rank regression for one that does), the
// cumulative count must track the normalized share to within one ray.
void ExpectTracksShare(const std::vector<unsigned long long>& cumulative, const std::vector<float>& proportions,
                       unsigned long long total_roots) {
  double sum = 0.0;
  for (float p : proportions) {
    sum += static_cast<double>(std::max(0.0f, p));
  }
  ASSERT_EQ(cumulative.size(), proportions.size());
  for (size_t ci = 0; ci < proportions.size(); ++ci) {
    const double share = static_cast<double>(std::max(0.0f, proportions[ci])) / sum;
    EXPECT_NEAR(static_cast<double>(cumulative[ci]), share * static_cast<double>(total_roots), 1.0)
        << "entry " << ci << " drifted from its share over " << total_roots << " roots";
  }
}

}  // namespace

TEST(LampRayAllocation, LongSequenceDoesNotOverflowDeficitIndex) {
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 1.0f;
  layer.setting_[1].crystal_proportion_ = 0.2f;
  lumice::LampRayAllocation allocation;
  // 4000 x 8192 = 32,768,000 roots, past the batch (~3687) where the float
  // share-sum drift drove deficit past the entry count and partial_sort read
  // past the index vector's end. Reaching the end at all — with exact totals
  // throughout — is the regression.
  const std::vector<unsigned long long> cumulative = DealLongSequence(allocation, layer, 8192, 4000);
  ExpectTracksShare(cumulative, { 1.0f, 0.2f }, 32768000ULL);
}

TEST(LampRayAllocation, LongSequenceRareShareReceivesItsAccumulatedCount) {
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 1.0f;
  layer.setting_[1].crystal_proportion_ = 5e-8f;
  lumice::LampRayAllocation allocation;
  // 5120 x 8192 = 41,943,040 roots: the rare entry's accumulated share is
  // ~2.097 rays (a deterministic count — the third ray needs ~2.09 accumulated
  // and is not reached). Under the float share sum the whole drift mass locked
  // into a grant/reclaim vortex and the entry stayed at 1 forever; the double
  // sum must let its second largest-remainder ray land.
  const std::vector<unsigned long long> cumulative = DealLongSequence(allocation, layer, 8192, 5120);
  EXPECT_EQ(cumulative[1], 2ULL);
  EXPECT_EQ(cumulative[0] + cumulative[1], 41943040ULL);
  ExpectTracksShare(cumulative, { 1.0f, 5e-8f }, 41943040ULL);
}

TEST(PartitionCrystalRayNum, ExactTotalsAndShareIdentityAcrossBatchSizes) {
  // Adversarial normalization weights plus the retained controls: the two
  // long-run red shapes, a three-entry set whose float sum rounds up, and a
  // dark sibling that must never be dealt and never disturb the deal.
  const std::vector<std::vector<float>> weight_sets = {
    { 1.0f, 0.2f },
    { 1.0f, 5e-8f },
    { 0.1f, 0.7f, 1.9f },
    { 1.0f, 0.0f },
  };
  for (const auto& proportions : weight_sets) {
    for (size_t ray_num : { size_t{ 0 }, size_t{ 1 }, size_t{ 2 }, size_t{ 3 }, size_t{ 7 }, size_t{ 8191 },
                            size_t{ 8192 }, size_t{ 32768 } }) {
      std::vector<double> carry(proportions.size(), 0.0);
      std::vector<unsigned long long> cumulative(proportions.size(), 0ULL);
      unsigned long long dealt_roots = 0;
      for (size_t batch = 0; batch < 64; ++batch) {
        const auto counts = lumice::PartitionCrystalRayNum(proportions, ray_num, carry);
        size_t total = 0;
        for (size_t ci = 0; ci < proportions.size(); ++ci) {
          total += counts[ci];
          cumulative[ci] += counts[ci];
        }
        EXPECT_EQ(total, ray_num) << "weights " << proportions.size() << " entries, ray_num " << ray_num << ", batch "
                                  << batch;
        dealt_roots += ray_num;
      }
      ExpectTracksShare(cumulative, proportions, dealt_roots);
    }
  }
}

TEST(PartitionCrystalRayNum, DarkSiblingNeverDealtWhileShareEntryCarriesTheBatch) {
  std::vector<float> proportions = { 1.0f, 0.0f };
  std::vector<double> carry(2, 0.0);
  for (size_t batch = 0; batch < 256; ++batch) {
    const auto counts = lumice::PartitionCrystalRayNum(proportions, 100, carry);
    EXPECT_EQ(counts[1], 0u) << "batch " << batch;
    EXPECT_EQ(counts[0] + counts[1], 100u);
  }
  EXPECT_DOUBLE_EQ(carry[1], 0.0);
}

namespace {

// Drives `batches` deals of `ray_num` rays on line 0, asserting each batch's
// exact total and the cumulative-quota contract at every prefix: no entry may
// run more than one ray ahead (the floor pass always lands the deviation back
// in [0, 1) and deficit grants push it one ray into (−1, 0]), none but the
// largest-share entry may fall more than one ray behind its running quota (a
// surplus reclaim moves its payer at most one ray further, so the bound is
// two), and any episode at or past one ray must be back inside it within two
// further deals. The largest-share entry is exempt from the behind bound and
// the episode window, bounded instead by the whole-batch surplus (k + 3): the
// reclaim re-selects per ray by post-surrender burden, so the dominant entry
// legitimately absorbs a multi-ray surplus in one deal and may keep the
// ledger credit across repeated overshoots. `cumulative` and `quota` carry
// across calls so a continuation sees the run's real deviations.
void DealAndTrackQuotaContract(lumice::LampRayAllocation& allocation, const lumice::MsInfo& layer,
                               const std::vector<float>& dealt_weights, size_t ray_num, size_t batches,
                               std::vector<unsigned long long>& cumulative, std::vector<double>& quota) {
  const size_t k = dealt_weights.size();
  double sum = 0.0;
  for (float w : dealt_weights) {
    sum += static_cast<double>(std::max(0.0f, w));
  }
  ASSERT_GT(sum, 0.0);
  size_t dominant = 0;
  double dominant_share = -1.0;
  for (size_t ci = 0; ci < k; ++ci) {
    const double share = static_cast<double>(std::max(0.0f, dealt_weights[ci]));
    if (share > dominant_share) {
      dominant = ci;
      dominant_share = share;
    }
  }
  std::vector<bool> in_episode(k, false);
  std::vector<size_t> episode_budget(k, 0);
  for (size_t ci = 0; ci < k; ++ci) {
    if (std::abs(quota[ci] - static_cast<double>(cumulative[ci])) >= 1.0) {
      in_episode[ci] = true;
      episode_budget[ci] = 2;
    }
  }
  for (size_t batch = 0; batch < batches; ++batch) {
    const auto deal =
        allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, ray_num, 0);
    size_t total = 0;
    for (size_t ci = 0; ci < k; ++ci) {
      total += deal.counts[ci];
      cumulative[ci] += deal.counts[ci];
      quota[ci] += static_cast<double>(std::max(0.0f, dealt_weights[ci])) / sum * static_cast<double>(ray_num);
    }
    EXPECT_EQ(total, ray_num) << "batch " << batch << " dealt " << total << " of " << ray_num;
    for (size_t ci = 0; ci < k; ++ci) {
      const double deviation = quota[ci] - static_cast<double>(cumulative[ci]);
      EXPECT_GE(deviation, -1.0 - 1e-9) << "entry " << ci << " ahead of quota at batch " << batch;
      if (ci == dominant) {
        EXPECT_LT(deviation, static_cast<double>(k) + 3.0 + 1e-9)
            << "dominant entry " << ci << " behind quota at batch " << batch;
        continue;
      }
      EXPECT_LT(deviation, 2.0 + 1e-9) << "entry " << ci << " behind quota at batch " << batch;
      if (std::abs(deviation) >= 1.0) {
        if (in_episode[ci]) {
          EXPECT_GT(episode_budget[ci], size_t{ 0 })
              << "entry " << ci << " episode exceeded its heal window at batch " << batch;
          if (episode_budget[ci] > 0) {
            episode_budget[ci]--;
          }
        } else {
          in_episode[ci] = true;
          episode_budget[ci] = 2;
        }
      } else {
        in_episode[ci] = false;
        episode_budget[ci] = 0;
      }
    }
  }
}

}  // namespace

TEST(PartitionCrystalRayNum, SurplusReclaimRanksByCumulativeBurdenNotBatchFraction) {
  // Review round 4: seven entries, one dominant, 128 rays x 29 batches. At
  // batch 29 the rare entries' clamped ahead-mass exceeds the batch's
  // fractional mass and the deal goes one ray surplus. Ranking the reclaim by
  // within-batch fractional part handed that ray back to entry 0 — which had
  // just floored up to its quota of 3.005 rays — leaving it 1.005 rays behind,
  // past the contract bound, and making the mixture's filtered energy depend
  // on which same-weight entry holds the pass filter (a [2, 3710] vs
  // [3, 3709] deal difference). The per-ray post-surrender burden ranking
  // gives the ray back to the dominant entry (relative burden ~0.03%, and its
  // own quota is repaid by the next deals) and pins the whole deal outcome;
  // the surplus here is a single ray, so this scenario deals identically
  // under every ranking the reclaim has ever used, which is what makes it the
  // stable pin for the victim choice itself.
  lumice::MsInfo layer;
  layer.setting_.resize(7);
  const std::vector<float> proportions = { 20.f, 20.f, 4.f, 4.f, 1.f, 4.f, 24651.f };
  for (size_t ci = 0; ci < proportions.size(); ++ci) {
    layer.setting_[ci].crystal_proportion_ = proportions[ci];
  }
  lumice::LampRayAllocation allocation;
  std::vector<unsigned long long> cumulative(proportions.size(), 0ULL);
  std::vector<double> quota(proportions.size(), 0.0);
  DealAndTrackQuotaContract(allocation, layer, proportions, 128, 29, cumulative, quota);
  // Entry 0 keeps the ray it floored at batch 29; the surplus lands on the
  // dominant entry, whose one-ray debt is repaid by the next deals.
  const std::vector<unsigned long long> expected = { 3, 3, 1, 1, 0, 1, 3703 };
  EXPECT_EQ(cumulative, expected);
  // A rare entry is never the reclaim target here: at every prefix its
  // cumulative count stayed within one ray of its quota (the dominant entry is
  // the only one past the bound, and only in its one-deal repayment window).
  double sum = 0.0;
  for (float p : proportions) {
    sum += static_cast<double>(p);
  }
  for (size_t ci = 0; ci + 1 < proportions.size(); ++ci) {
    const double rare_quota = static_cast<double>(proportions[ci]) / sum * 3712.0;
    EXPECT_LT(std::abs(rare_quota - static_cast<double>(cumulative[ci])), 1.0 + 1e-9) << "rare entry " << ci;
  }
  // The repayment window closes: after three more deals every entry is back
  // inside one ray of its quota.
  DealAndTrackQuotaContract(allocation, layer, proportions, 128, 3, cumulative, quota);
  for (size_t ci = 0; ci < proportions.size(); ++ci) {
    const double final_quota = static_cast<double>(proportions[ci]) / sum * 4096.0;
    EXPECT_LT(std::abs(final_quota - static_cast<double>(cumulative[ci])), 1.0 + 1e-9)
        << "entry " << ci << " not healed after the reclaim";
  }
}

TEST(PartitionCrystalRayNum, MultiRaySurplusReclaimsReSelectPerRayByPostSurrenderBurden) {
  // Fifteen entries, one dominant, 8192 rays x 8 batches. At batch 8 the
  // clamped ahead-mass of the rare entries exceeds the batch's fractional
  // mass by TWO rays. A reclaim that caps each candidate at one surrendered
  // ray forces the second ray out of the next-least-burdened candidate —
  // rare entry 5, whose cumulative quota is 3.038516 rays: it ends at 2
  // while the dominant entry, thousands of rays ahead of need, returns only
  // one. That makes the mixture's bright-filtered energy depend on which
  // same-weight entry happens to sit at the victim index (a [2, 3, ...] vs
  // [3, 3, ...] deal split across the ten equal-weight entries). Re-selecting
  // per ray by post-surrender burden hands BOTH rays to the dominant entry
  // (its burden stays ~2/65504 after two surrenders, while one ray lifts a
  // rare entry past burden 1) and every rare entry
  // keeps its full accumulated count.
  lumice::MsInfo layer;
  layer.setting_.resize(15);
  const std::vector<float> proportions = { 819200.f, 5.f,  5.f,  5.f,  5.f,  38.f, 38.f, 38.f,
                                           38.f,     38.f, 38.f, 38.f, 38.f, 38.f, 38.f };
  for (size_t ci = 0; ci < proportions.size(); ++ci) {
    layer.setting_[ci].crystal_proportion_ = proportions[ci];
  }
  lumice::LampRayAllocation allocation;
  std::vector<unsigned long long> cumulative(proportions.size(), 0ULL);
  std::vector<double> quota(proportions.size(), 0.0);
  // Exact totals and per-prefix bounds throughout, including the batch-8
  // multi-ray reclaim and the dominant entry's ledger credit.
  DealAndTrackQuotaContract(allocation, layer, proportions, 8192, 8, cumulative, quota);
  const std::vector<unsigned long long> expected = { 65502, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 };
  EXPECT_EQ(cumulative, expected);
  // The reclaim victim keeps its full quota: the bright-filtered entry's
  // contribution no longer depends on which equal-weight sibling pays.
  double sum = 0.0;
  for (float p : proportions) {
    sum += static_cast<double>(p);
  }
  for (size_t ci = 1; ci < proportions.size(); ++ci) {
    const double rare_quota = static_cast<double>(proportions[ci]) / sum * 65536.0;
    EXPECT_LT(std::abs(rare_quota - static_cast<double>(cumulative[ci])), 1.0 + 1e-9) << "rare entry " << ci;
  }
  // The ledger window closes: after three more deals every rare entry is back
  // inside one ray and the dominant entry's credits are repaid.
  DealAndTrackQuotaContract(allocation, layer, proportions, 8192, 3, cumulative, quota);
  for (size_t ci = 0; ci < proportions.size(); ++ci) {
    const double final_quota = static_cast<double>(proportions[ci]) / sum * 90112.0;
    EXPECT_LT(std::abs(final_quota - static_cast<double>(cumulative[ci])), 1.0 + 1e-9)
        << "entry " << ci << " not healed after the reclaim";
  }
}

TEST(LampRayAllocation, AdaptiveShareChangesKeepTheQuotaContract) {
  // Adaptive scenes re-derive the partition weights from the running tally, so
  // the shares a deal sees change batch to batch; the cumulative-deviation
  // contract must survive that too. The weights below swing between a
  // rare-entry-boosting q and the energy shares — the same structural shape an
  // adaptive snapshot produces — and the prefix contract is checked against
  // the weights actually dealt each batch.
  lumice::MsInfo layer;
  layer.setting_.resize(4);
  const std::vector<float> p = { 2.f, 1.f, 1.f, 8.f };
  for (size_t ci = 0; ci < p.size(); ++ci) {
    layer.setting_[ci].crystal_proportion_ = p[ci];
  }
  const std::vector<float> q_boost = { 30.f, 20.f, 10.f, 40.f };
  lumice::LampRayAllocation allocation;
  std::vector<unsigned long long> cumulative(p.size(), 0ULL);
  std::vector<double> quota(p.size(), 0.0);
  std::vector<bool> in_episode(p.size(), false);
  std::vector<size_t> episode_budget(p.size(), 0);
  for (size_t batch = 0; batch < 220; ++batch) {
    const std::vector<float>& dealt = (batch / 7) % 2 == 0 ? q_boost : p;
    double sum = 0.0;
    for (float w : dealt) {
      sum += static_cast<double>(w);
    }
    const auto deal = allocation.Deal(lumice::SceneConfig::RayAllocationMode::kAdaptive, layer, &dealt, 96, 0);
    size_t total = 0;
    for (size_t ci = 0; ci < p.size(); ++ci) {
      total += deal.counts[ci];
      cumulative[ci] += deal.counts[ci];
      quota[ci] += static_cast<double>(dealt[ci]) / sum * 96.0;
    }
    EXPECT_EQ(total, 96u) << "batch " << batch;
    for (size_t ci = 0; ci < p.size(); ++ci) {
      const double deviation = quota[ci] - static_cast<double>(cumulative[ci]);
      EXPECT_GE(deviation, -1.0 - 1e-9) << "entry " << ci << " ahead at batch " << batch;
      if (ci == 3) {
        // The largest-share entry absorbs the surplus reclaim's consecutive
        // rays, so its behind-deviation may reach the whole-batch surplus
        // (see DealAndTrackQuotaContract for the bound derivation).
        EXPECT_LT(deviation, static_cast<double>(p.size()) + 3.0 + 1e-9) << "dominant behind at batch " << batch;
        continue;
      }
      EXPECT_LT(deviation, 2.0 + 1e-9) << "entry " << ci << " behind at batch " << batch;
      if (std::abs(deviation) >= 1.0) {
        if (in_episode[ci]) {
          EXPECT_GT(episode_budget[ci], size_t{ 0 })
              << "entry " << ci << " episode exceeded its heal window at batch " << batch;
          if (episode_budget[ci] > 0) {
            episode_budget[ci]--;
          }
        } else {
          in_episode[ci] = true;
          episode_budget[ci] = 2;
        }
      } else {
        in_episode[ci] = false;
        episode_budget[ci] = 0;
      }
    }
  }
}

namespace {

// The equal-weight ordering probes: exact shares make the correction branches'
// carries tie exactly, and the tie-break (index order) decides who receives or
// donates each batch's marginal ray. The telescoped identity bounds whatever
// pattern emerges to sub-ray cumulative drift; these tests pin the pattern
// itself so a future edit that turns it into an anchored bias fails loudly.
std::vector<unsigned long long> DealShapedSequence(lumice::LampRayAllocation& allocation,
                                                   const std::vector<float>& weights, size_t ray_num, size_t batches,
                                                   size_t line) {
  lumice::MsInfo layer;
  layer.setting_.resize(weights.size());
  for (size_t ci = 0; ci < weights.size(); ++ci) {
    layer.setting_[ci].crystal_proportion_ = weights[ci];
  }
  std::vector<unsigned long long> cumulative(weights.size(), 0ULL);
  for (size_t batch = 0; batch < batches; ++batch) {
    const auto deal =
        allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, ray_num, line);
    size_t total = 0;
    for (size_t ci = 0; ci < weights.size(); ++ci) {
      total += deal.counts[ci];
      cumulative[ci] += deal.counts[ci];
    }
    EXPECT_EQ(total, ray_num) << "batch " << batch << " dealt " << total << " of " << ray_num;
  }
  return cumulative;
}

}  // namespace

TEST(LampRayAllocation, EqualWeightMarginalGrantsAlternateInsteadOfAnchoring) {
  lumice::LampRayAllocation allocation;
  // Odd batches carry exactly one marginal ray per deal. The tie-break hands
  // the first one to the lower index, which flips the carry states and forces
  // the next marginal to the other entry: the grant pattern must alternate,
  // never settle on one entry.
  size_t first_entry_marginals = 0;
  size_t second_entry_marginals = 0;
  lumice::MsInfo layer;
  layer.setting_.resize(2);
  layer.setting_[0].crystal_proportion_ = 100.0f;
  layer.setting_[1].crystal_proportion_ = 100.0f;
  for (size_t batch = 0; batch < 512; ++batch) {
    const auto deal = allocation.Deal(lumice::SceneConfig::RayAllocationMode::kProportional, layer, nullptr, 127, 0);
    EXPECT_EQ(deal.counts[0] + deal.counts[1], 127u) << "batch " << batch;
    first_entry_marginals += deal.counts[0] > deal.counts[1] ? 1u : 0u;
    second_entry_marginals += deal.counts[1] > deal.counts[0] ? 1u : 0u;
  }
  EXPECT_GT(first_entry_marginals, 0u);
  EXPECT_GT(second_entry_marginals, 0u);
  EXPECT_LE(first_entry_marginals > second_entry_marginals ? first_entry_marginals - second_entry_marginals :
                                                             second_entry_marginals - first_entry_marginals,
            2u);
}

TEST(LampRayAllocation, DualSceneShapedDealsKeepEveryEntryWithinOneRayOfItsShare) {
  lumice::LampRayAllocation allocation;
  // The dual fixture's exact deal shape at the legacy arm's dispatch grain and
  // full batch count (156250 x 128 = 20M roots): two equal-weight entries and
  // one rare entry. Measured realization: both equal entries land on the same
  // cumulative count, and the rare entry receives its accumulated share
  // (19980) — a donation monopoly between the equal pair (which batches donate
  // the rare grant) may exist, but it must never translate into a count gap.
  const auto cumulative = DealShapedSequence(allocation, { 100.0f, 100.0f, 0.2f }, 128, 156250, 0);
  EXPECT_EQ(cumulative[0], cumulative[1]);
  ExpectTracksShare(cumulative, { 100.0f, 100.0f, 0.2f }, 156250ULL * 128);
}

TEST(LampRayAllocation, PermutedEntryOrderKeepsEveryEntryAtItsShare) {
  // The same weights in rotated entry order, each rotation its own allocation
  // (a permuted scene is a different scene generation): per-entry cumulative
  // must be order-invariant — the identity is position-symmetric, so no
  // rotation may move an entry more than the sub-ray carry bound from its own
  // share, and the same weight at two different positions must read the same
  // count (the equal pair is interchangeable within that bound).
  const std::vector<std::vector<float>> rotations = {
    { 100.0f, 100.0f, 0.2f },
    { 0.2f, 100.0f, 100.0f },
    { 100.0f, 0.2f, 100.0f },
  };
  std::vector<std::vector<unsigned long long>> cumulative_by_rotation;
  for (const auto& weights : rotations) {
    lumice::LampRayAllocation allocation;
    cumulative_by_rotation.push_back(DealShapedSequence(allocation, weights, 128, 4096, 0));
    ExpectTracksShare(cumulative_by_rotation.back(), weights, 4096ULL * 128);
  }
  for (size_t rotation = 1; rotation < rotations.size(); ++rotation) {
    // Positions of the rare (smallest) weight in the base rotation and this one.
    const size_t rare_base = std::min_element(rotations[0].begin(), rotations[0].end()) - rotations[0].begin();
    const size_t rare_here =
        std::min_element(rotations[rotation].begin(), rotations[rotation].end()) - rotations[rotation].begin();
    EXPECT_NEAR(static_cast<double>(cumulative_by_rotation[rotation][rare_here]),
                static_cast<double>(cumulative_by_rotation[0][rare_base]), 1.0)
        << "rotation " << rotation << ": the rare entry's count moved with its position";
  }
}

TEST(LampRayAllocation, DiscreteLinesDealIndependentlyWithoutCrossLineAnchoring) {
  // Two discrete lines of one allocation, dealt the way the product interleaves
  // them: each line keeps its own carry set (its own budget here), and each
  // line's per-entry cumulative tracks that line's share identity — no entry may
  // be anchored to a spectral line through the shared allocation.
  lumice::LampRayAllocation allocation;
  std::vector<unsigned long long> line0(3, 0ULL);
  std::vector<unsigned long long> line1(3, 0ULL);
  const std::vector<float> weights = { 100.0f, 100.0f, 0.2f };
  for (size_t batch = 0; batch < 4096; ++batch) {
    const auto deal0 = DealShapedSequence(allocation, weights, 128, 1, 0);
    const auto deal1 = DealShapedSequence(allocation, weights, 64, 1, 1);
    for (size_t ci = 0; ci < weights.size(); ++ci) {
      line0[ci] += deal0[ci];
      line1[ci] += deal1[ci];
    }
  }
  ExpectTracksShare(line0, weights, 4096ULL * 128);
  ExpectTracksShare(line1, weights, 4096ULL * 64);
}

namespace lumice {
TEST(SegmentHistory, SaturationIncludesFinalSlotAndDoesNotReadRecords) {
  RayBuffer source;
  source.Reset(33, true);
  source.size_ = 33;
  for (size_t i = 0; i < source.size_; ++i) {
    source[i].root_ray_idx_ = i;
    source.SetComponent(i, i + 10);
    source.SetChainId(i, static_cast<uint32_t>(i + 20));
    for (size_t j = 0; j < 40; ++j) {
      source.RecorderAppend(i, static_cast<uint8_t>(j));
    }
  }
  for (size_t capacity : { 0u, 1u, 31u, 32u, 33u, 34u, 65u }) {
    RayBuffer records;
    records.Reset(capacity, true);
    size_t length = 0;
    SegmentHistory counted(length, capacity);
    SegmentHistory observed(records);
    for (size_t batch = 0; batch < 4; ++batch) {
      counted.EmplaceBack(source);
      observed.EmplaceBack(source);
      EXPECT_EQ(counted.Size(), records.size_);
      EXPECT_EQ(length, std::min(capacity, (batch + 1) * source.size_));
    }
    for (size_t i = 0; i < records.size_; ++i) {
      EXPECT_EQ(records[i].root_ray_idx_, i % 33);
      EXPECT_EQ(records.ComponentAt(i), i % 33 + 10);
      EXPECT_EQ(records.ChainIdAt(i), i % 33 + 20);
      EXPECT_EQ(records.RecorderAt(i).size_, 40u);
      for (size_t j = 0; j < 40; ++j) {
        EXPECT_EQ(records.RecorderAt(i).data_[j], j);
      }
    }
  }
}

TEST(SegmentHistory, ObserverDoesNotChangeMultipleLayersOrFollowingBatches) {
  for (size_t roots : { 1u, 31u, 32u, 33u, 103u }) {
    auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional);
    scene.ms_[0].prob_ = 0.4f;
    scene.ms_.push_back(scene.ms_[0]);
    scene.ms_[1].prob_ = 0;
    auto observed = RunLegacy(scene, roots, 3, 137, nullptr, true, true, { roots, 1, roots * 2 });
    auto counted = RunLegacy(scene, roots, 3, 137, nullptr, false, true, { roots, 1, roots * 2 });
    if (observed.batches.size() != counted.batches.size() || observed.batches.size() != 3u) {
      ADD_FAILURE() << "incomplete paired batches";
      continue;
    }
    for (size_t i = 0; i < observed.batches.size(); ++i) {
      const auto& a = observed.batches[i];
      const auto& b = counted.batches[i];
      EXPECT_EQ(a.root_ray_count_, b.root_ray_count_);
      EXPECT_EQ(a.ray_seg_count_, b.ray_seg_count_);
      EXPECT_EQ(a.ray_seg_count_, observed.all_data[i].size_);
      EXPECT_EQ(a.outgoing_d_, b.outgoing_d_);
      EXPECT_EQ(a.outgoing_w_, b.outgoing_w_);
      EXPECT_EQ(a.outgoing_component_, b.outgoing_component_);
      EXPECT_EQ(a.outgoing_chain_id_, b.outgoing_chain_id_);
      EXPECT_EQ(a.chain_id_overflow_count_, b.chain_id_overflow_count_);
      EXPECT_EQ(a.emitted_energy_, b.emitted_energy_);
    }
  }
}

TEST(SegmentHistory, SaturatedRootOffsetsAndNextRandomValuesAreExact) {
  const auto crystal = Crystal::CreatePrism(1.0f);
  const SunParam sun{ 30.0f, 0.0f, 0.5f };
  const WlParam wl{ 550.0f, 1.0f };
  const AxisDistribution axis{};
  std::vector<size_t> offsets[2];
  std::vector<float> next[2];
  for (int mode = 0; mode < 2; ++mode) {
    RandomNumberGenerator rng(137);
    RandomNumberGenerator::GetInstance().SetSeed(137);
    RayBuffer records(35);
    size_t length = 0;
    SegmentHistory history = mode == 0 ? SegmentHistory(records) : SegmentHistory(length, 35);
    RayBuffer workspace[2];
    ResetHitLoopBuffers(workspace, 33);
    for (size_t count : { 31u, 1u, 33u, 3u }) {
      const auto base = history.Size();
      InitRayFirstMs(rng, sun, wl, count, crystal, 0, axis, workspace, history);
      for (size_t i = 0; i < count; ++i) {
        EXPECT_EQ(workspace[0][i].root_ray_idx_, base + i);
        offsets[mode].push_back(workspace[0][i].root_ray_idx_);
      }
      next[mode].push_back(rng.GetUniform());
      next[mode].push_back(RandomNumberGenerator::GetInstance().GetUniform());
    }
    EXPECT_EQ(history.Size(), 35u);
    if (mode == 1) {
      EXPECT_EQ(records.size_, 0u);
    }
  }
  size_t full_length = std::numeric_limits<size_t>::max() - 1;
  SegmentHistory full(full_length, std::numeric_limits<size_t>::max());
  RayBuffer last_two(2);
  last_two.size_ = 2;
  full.EmplaceBack(last_two);
  EXPECT_EQ(full_length, std::numeric_limits<size_t>::max());
  full.EmplaceBack(last_two);
  EXPECT_EQ(full_length, std::numeric_limits<size_t>::max());
  EXPECT_EQ(offsets[0], offsets[1]);
  EXPECT_EQ(next[0], next[1]);
}
}  // namespace lumice

namespace lumice {
TEST(SegmentHistory, CountOnlyAppendNeedsNoPopulatedSourceStorage) {
  RayBuffer source;
  size_t length = 0;
  SegmentHistory history(length, 34);
  history.EmplaceBack(source);
  EXPECT_EQ(length, 0u);
  source.size_ = 33;
  history.EmplaceBack(source);
  EXPECT_EQ(length, 33u);
  history.EmplaceBack(source);
  EXPECT_EQ(length, 34u);
  history.EmplaceBack(source);
  EXPECT_EQ(length, 34u);
  EXPECT_EQ(source.rays(), nullptr);
}
}  // namespace lumice

namespace lumice {
TEST(SegmentHistory, DisablingObserverKeepsWorkerHighWaterAndOutputs) {
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional);
  scene.ms_[0].prob_ = 0.4f;
  scene.ms_.push_back(scene.ms_[0]);
  scene.ms_[1].prob_ = 0;
  const std::vector<size_t> schedule{ 103, 1, 33, 207 };
  const auto reference = RunLegacy(scene, 103, schedule.size(), 137, nullptr, true, true, schedule);
  auto configs = std::make_shared<Queue<SimBatch>>();
  auto data = std::make_shared<Queue<SimData>>();
  Simulator sim(configs, data, 137);
  sim.SetAnalysisChainId(true, FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
  struct Context {
    Simulator* sim;
    std::vector<RayBuffer> records;
  } ctx{ &sim, {} };
  sim.SetAllDataObserverForTest(
      [](void* opaque, const RayBuffer& records) {
        auto& c = *static_cast<Context*>(opaque);
        c.records.emplace_back(records);
        c.sim->SetAllDataObserverForTest(nullptr, nullptr);
      },
      &ctx);
  for (size_t count : schedule) {
    SimBatch batch;
    batch.ray_num_ = count;
    batch.scene_ = std::make_shared<const SceneConfig>(scene);
    batch.generation_ = 1;
    configs->Emplace(std::move(batch));
  }
  configs->Emplace(SimBatch{});
  sim.Run();
  EXPECT_EQ(ctx.records.size(), 1u);
  size_t index = 0;
  while (!data->Empty()) {
    const auto actual = data->Get();
    if (index >= reference.batches.size()) {
      ADD_FAILURE() << "unexpected batch";
      break;
    }
    const auto& expected = reference.batches[index++];
    EXPECT_EQ(actual.ray_seg_count_, expected.ray_seg_count_);
    EXPECT_EQ(actual.root_ray_count_, expected.root_ray_count_);
    EXPECT_EQ(actual.emitted_energy_, expected.emitted_energy_);
    EXPECT_EQ(actual.outgoing_d_, expected.outgoing_d_);
    EXPECT_EQ(actual.outgoing_w_, expected.outgoing_w_);
    EXPECT_EQ(actual.outgoing_chain_id_, expected.outgoing_chain_id_);
    EXPECT_EQ(actual.outgoing_component_, expected.outgoing_component_);
  }
  EXPECT_EQ(index, reference.batches.size());
}

TEST(SegmentHistory, EnablingRecordsAfterUnobservedGrowthStartsWithEmptyFullBuffer) {
  RayBuffer records;
  RayBuffer source(33);
  source.size_ = 33;
  for (size_t i = 0; i < source.size_; ++i) {
    source[i].root_ray_idx_ = i + 17;
  }
  size_t capacity = 0;
  for (bool observed : { false, true, false, true }) {
    capacity += 17;
    size_t length = 0;
    if (observed) {
      records.Reset(capacity);
    }
    SegmentHistory history = observed ? SegmentHistory(records) : SegmentHistory(length, capacity);
    EXPECT_EQ(history.Size(), 0u);
    history.EmplaceBack(source);
    EXPECT_EQ(history.Size(), std::min(capacity, source.size_));
    if (observed) {
      for (size_t i = 0; i < records.size_; ++i) {
        EXPECT_EQ(records[i].root_ray_idx_, i + 17);
      }
    }
  }
}
namespace {

TEST(OrderedSun, OnlyUnobservedMacArmPoolUsesFusion) {
#if defined(__APPLE__) && defined(__aarch64__) && defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__)
  EXPECT_EQ(DefaultPoolSchedule(false, false, false, false), HitSchedule::kOrderedSun);
#else
  EXPECT_EQ(DefaultPoolSchedule(false, false, false, false), HitSchedule::kBatch);
#endif
  EXPECT_EQ(DefaultPoolSchedule(true, false, false, false), HitSchedule::kBatch);
  EXPECT_EQ(DefaultPoolSchedule(false, true, false, false), HitSchedule::kBatch);
  EXPECT_EQ(DefaultPoolSchedule(false, false, true, false), HitSchedule::kBatch);
  EXPECT_EQ(DefaultPoolSchedule(false, false, false, true), HitSchedule::kBatch);
}

RaySeg SideHit(const Crystal& crystal, float dx, size_t root) {
  RaySeg ray{};
  ray.root_ray_idx_ = root;
  ray.w_ = 1;
  ray.d_[0] = dx;
  ray.d_[1] = std::sqrt(1 - dx * dx);
  ray.to_face_ = kInvalidId;
  for (IdType i = 0; i < crystal.PolygonFaceCount(); ++i) {
    if (crystal.GetPolygonFaceNormal()[3 * i] > 0.99999f) {
      ray.to_face_ = i;
      ray.p_[0] = -crystal.GetPolygonFaceDist()[i];
      break;
    }
  }
  return ray;
}

TEST(OrderedSun, InwardSiblingsOwnDistinctPathsAndRespectRecycledCapacity) {
  const auto crystal = Crystal::CreatePrism(1.0f);
  const CrystalPlanes planes(crystal);
  const auto parent = SideHit(crystal, -1, 0);
  ASSERT_NE(parent.to_face_, kInvalidId);
  RaypathRecorder path;
  path << crystal.GetFn(parent.to_face_);
  RandomNumberGenerator rng(137);
  MsInfo ms{};
  const CrystalHitSpec spec{ crystal, 1.31f, ms, nullptr, nullptr };
  RayBuffer buffers[2], pool(8);
  ResetHitLoopBuffers(buffers, 2, true);
  ResetHitLoopBuffers(buffers, 1, false, HitSchedule::kOrderedSun);
  ASSERT_EQ(buffers[0].capacity_, 4u);
  ASSERT_EQ(buffers[1].capacity_, 8u);
  EXPECT_FALSE(buffers[1].HasChainIds());
  const SunEventSink reject = [](const auto&, const auto&) { ADD_FAILURE() << "unexpected exit"; };
  const detail::SunWave wave{ rng, spec, planes, pool, reject, &buffers[1], buffers[0].capacity_ };
  // Prescribe the split at the optical boundary, so neither compiler
  // rounding nor the rarity of a grazing birth determines coverage.
  const float directions[2][3] = { { -1, 0, 0 }, { -0.6f, 0.8f, 0 } };
  const float weights[] = { 0.25f, 0.75f };
  wave.Transport(parent, path, directions, weights);
  auto& next = buffers[1];
  ASSERT_EQ(next.size_, 2u);
  EXPECT_EQ(next[0].w_, weights[0]);
  EXPECT_EQ(next[1].w_, weights[1]);
  EXPECT_NE(next[0].to_face_, next[1].to_face_);
  for (size_t i = 0; i < 2; ++i) {
    EXPECT_EQ(next.RecorderAt(i).size_, 2);
    EXPECT_EQ(next.RecorderAt(i)[0], path[0]);
    EXPECT_EQ(next.RecorderAt(i)[1], crystal.GetFn(next[i].to_face_));
  }
  EXPECT_EQ(path.size_, 1);
  wave.Transport(parent, path, directions, weights);
  ASSERT_EQ(next.size_, 3u);
  EXPECT_EQ(next[2].w_, weights[0]);
  ResetHitLoopBuffers(buffers, 1, true);
  EXPECT_TRUE(buffers[1].HasChainIds());
  EXPECT_EQ(buffers[1].capacity_, 2 * buffers[0].capacity_);
}

struct SunEvent {
  RaySeg ray;
  RaypathRecorder path;
};

void ExpectEventRay(const RaySeg& a, const RaySeg& b) {
  EXPECT_EQ(a.root_ray_idx_, b.root_ray_idx_);
  EXPECT_EQ(a.from_face_, b.from_face_);
  EXPECT_EQ(a.to_face_, b.to_face_);
  EXPECT_EQ(a.IsContinue(), b.IsContinue());
  EXPECT_EQ(a.w_, b.w_);
  for (int i = 0; i < 3; ++i) {
    EXPECT_EQ(a.d_[i], b.d_[i]);
    EXPECT_EQ(a.p_[i], b.p_[i]);
  }
}

TEST(OrderedSun, AcceptedSequenceAndFollowingDrawMatchBatchThroughHit64) {
  const auto crystal = Crystal::CreatePrism(1.0f);
  constexpr float kIndex = 1.31f;
  const float critical = std::sqrt(1 - 1 / (kIndex * kIndex));
  // Miss, two grazes, edge birth, TIR, just transmitting, axial bounce.
  const float dx[] = { -1, -0.003f, -0.000003f, -std::sqrt(0.75f), critical - 0.0001f, critical + 0.0001f, -1 };
  MsInfo ms{};
  ms.prob_ = 0.47f;
  RayBuffer batch[2], fused[2], pool[2], carry;
  const CrystalHitSpec spec{ crystal, kIndex, ms, nullptr, nullptr, true };
  for (uint32_t seed : { 17u, 197u, 541u }) {
    ResetHitLoopBuffers(batch, std::size(dx));
    ResetHitLoopBuffers(fused, std::size(dx), false, HitSchedule::kOrderedSun);
    for (size_t i = 0; i < std::size(dx); ++i) {
      auto ray = SideHit(crystal, dx[i], i);
      EXPECT_NE(ray.to_face_, kInvalidId);
      if (i == 0) {
        ray.to_face_ = kInvalidId;
        ray.w_ = 0;
      } else if (i <= 2) {
        ray.p_[0] -= 1e-7f;
      } else if (i == 3) {
        ray.p_[0] -= 2.4e-7f;
        ray.p_[1] = 0.25f;
      }
      RaypathRecorder path;
      path << crystal.GetFn(ray.to_face_);
      batch[0].EmplaceBack(ray, path);
      fused[0].EmplaceBack(ray, path);
    }
    pool[1].Reset(11);
    carry.Reset(11, false, RayBuffer::RecorderColumn::kNone);
    RandomNumberGenerator reference(seed), actual(seed);
    std::vector<SunEvent> expected, events;
    size_t count = std::size(dx), length = count;
    SegmentHistory history(length, 10000);
    for (size_t hit = 0; hit < kMaxHits && !batch[0].Empty(); ++hit) {
      auto step = spec;
      step.compact_entry_misses = hit == 0;
      TraceCrystalHit(reference, step, batch, pool, [](RayBuffer&) {});
      count += batch[1].size_;
      for (size_t i = 0; i < batch[1].size_; ++i) {
        const auto& ray = batch[1][i];
        if (ray.IsOutgoing() || ray.IsContinue()) {
          expected.push_back({ ray, batch[1].RecorderAt(i) });
        }
      }
    }
    const std::atomic_bool stop{ false };
    TraceOrderedSun(actual, spec, fused, carry, history, kMaxHits, stop,
                    [&](const auto& ray, const auto& path) { events.push_back({ ray, path }); });
    EXPECT_EQ(actual.GetRawBits(), reference.GetRawBits());
    EXPECT_EQ(count, length);
    EXPECT_EQ(events.size(), expected.size());
    EXPECT_EQ(carry.size_, pool[1].size_);
    EXPECT_EQ(carry.size_, 10u);
    for (size_t i = 0; i < std::min(carry.size_, pool[1].size_); ++i) {
      ExpectEventRay(carry[i], pool[1][i]);
      EXPECT_EQ(carry.ComponentAt(i), 0u);
    }
    std::vector<size_t> first;
    size_t longest = 0;
    for (size_t i = 0; i < std::min(events.size(), expected.size()); ++i) {
      SCOPED_TRACE(i);
      ExpectEventRay(events[i].ray, expected[i].ray);
      EXPECT_EQ(events[i].path, expected[i].path);
      EXPECT_NE(events[i].ray.root_ray_idx_, 0u);
      longest = std::max<size_t>(longest, events[i].path.size_);
      if (events[i].path.size_ == 1)
        first.push_back(events[i].ray.root_ray_idx_);
    }
    EXPECT_EQ(longest, kMaxHits);
    EXPECT_EQ(first, (std::vector<size_t>{ 6, 1, 2, 3, 5 }));
  }
}

TEST(OrderedSun, FilterChecksWorldExitAndDrawsOnlyOnPass) {
  struct SecondFace final : FilterSpec {
    bool Match(const RaySeg& ray, const RaypathRecorder& path) const override {
      EXPECT_EQ(ray.to_face_, kInvalidId);
      EXPECT_NEAR(std::abs(ray.d_[1]), 1.0f, 1e-6f);
      return path.size_ == 2;
    }
  } filter;
  const auto crystal = Crystal::CreatePrism(1.0f);
  RayBuffer buffers[2], pool(8);
  ResetHitLoopBuffers(buffers, 1, false, HitSchedule::kOrderedSun);
  auto ray = SideHit(crystal, -1, 0);
  const float axis[] = { 0, 0, 1 };
  ray.crystal_rot_ = Rotation(axis, math::kPi / 2);
  RaypathRecorder path;
  path << crystal.GetFn(ray.to_face_);
  buffers[0].EmplaceBack(ray, path);
  std::atomic_bool stop{ false };
  RandomNumberGenerator rng(17), expected(17);
  MsInfo ms{};
  size_t length = 1, accepted = 0;
  TraceOrderedSun(rng, { crystal, 1.31f, ms, &filter, nullptr }, buffers, pool, SegmentHistory(length, 12), 3, stop,
                  [&](const RaySeg& event, const RaypathRecorder& sequence) {
                    EXPECT_TRUE(event.IsOutgoing());
                    EXPECT_EQ(sequence.size_, 2);
                    ++accepted;
                  });
  EXPECT_EQ(accepted, 1u);
  EXPECT_EQ(length, 7u);
  (void)expected.GetUniform();
  EXPECT_EQ(rng.GetRawBits(), expected.GetRawBits());
}

TEST(OrderedSun, StopIsObservedBetweenWavesEvenWithSaturatedPath) {
  const auto crystal = Crystal::CreatePrism(1.0f);
  RayBuffer buffers[2], pool(8);
  ResetHitLoopBuffers(buffers, 2, false, HitSchedule::kOrderedSun);
  RaypathRecorder full;
  for (size_t i = 0; i < kMaxHits; ++i)
    full << 3;
  buffers[0].EmplaceBack(SideHit(crystal, -1, 0), full);
  buffers[0].EmplaceBack(SideHit(crystal, -1, 1), full);
  std::atomic_bool stop{ false };
  RandomNumberGenerator rng(17);
  MsInfo ms{};
  size_t length = 2;
  std::vector<size_t> roots;
  TraceOrderedSun(rng, { crystal, 1.31f, ms, nullptr, nullptr }, buffers, pool, SegmentHistory(length, 9), 8, stop,
                  [&](const RaySeg& ray, const auto&) {
                    roots.push_back(ray.root_ray_idx_);
                    if (roots.size() == 3)
                      stop = true;
                  });
  EXPECT_EQ(roots, (std::vector<size_t>{ 0, 1, 0, 1 }));
  EXPECT_EQ(length, 9u);
}

void ExpectSameSunBatch(const SimData& a, const SimData& b) {
  EXPECT_EQ(a.root_ray_count_, b.root_ray_count_);
  EXPECT_EQ(a.ray_seg_count_, b.ray_seg_count_);
  EXPECT_EQ(a.emitted_energy_, b.emitted_energy_);
  EXPECT_EQ(a.outgoing_d_, b.outgoing_d_);
  EXPECT_EQ(a.outgoing_w_, b.outgoing_w_);
  EXPECT_EQ(a.outgoing_component_, b.outgoing_component_);
  EXPECT_EQ(a.stochastic_crystal_sample_count_, b.stochastic_crystal_sample_count_);
  EXPECT_EQ(a.stochastic_orientation_sample_count_, b.stochastic_orientation_sample_count_);
  EXPECT_EQ(a.deterministic_crystal_count_, b.deterministic_crystal_count_);
  EXPECT_EQ(a.deterministic_orientation_count_, b.deterministic_orientation_count_);
}

// At one hit every root has exactly one eligible exit: its external reflection.
// Layer zero continues all of them and layer one emits all of them.
SceneConfig MakeOneHitContinuationScene() {
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional, 1.0f);
  scene.max_hits_ = 1;
  scene.ms_[0].setting_.resize(1);
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  axis.roll_dist = axis.azimuth_dist;
  scene.ms_.push_back(scene.ms_.front());
  scene.ms_[1].prob_ = 0.0f;
  return scene;
}

TEST(OrderedSun, OneHitContinuationKeepsEveryRootOnFreshAndReusedWorkspaces) {
  const auto scene = MakeOneHitContinuationScene();
  RenderConfig render;
  render.lens_ = { LensParam::kRectangular, 0.0f };
  render.resolution_[0] = 32;
  render.resolution_[1] = 16;
  render.visible_ = RenderConfig::kFull;
  for (bool observe : { true, false }) {
    SCOPED_TRACE(observe);
    // The observer forces batch tracing; the unobserved pool uses ordered Sun
    // on macOS ARM64 and batch tracing on the other CPU platforms.
    for (const auto& schedule :
         std::vector<std::vector<size_t>>{ { 1 }, { 2 }, { 32 }, { 256 }, { 1, 2, 32, 256, 32, 2, 1 } }) {
      const auto run = RunLegacy(scene, 0, schedule.size(), 17, nullptr, observe, false, schedule);
      if (run.batches.size() != schedule.size()) {
        ADD_FAILURE() << "Expected " << schedule.size() << " batches, got " << run.batches.size();
        continue;
      }
      size_t roots = 0;
      for (size_t i = 0; i < schedule.size(); ++i) {
        SCOPED_TRACE(i);
        const auto n = schedule[i];
        const auto& batch = run.batches[i];
        roots += n;
        EXPECT_EQ(batch.root_ray_count_, n);
        EXPECT_EQ(batch.stochastic_orientation_sample_count_, 2 * n);
        EXPECT_EQ(batch.outgoing_w_.size(), n);
        EXPECT_EQ(batch.outgoing_d_.size(), 3 * n);
        for (float weight : batch.outgoing_w_) {
          EXPECT_GT(weight, 0.0f);
        }
        std::vector<float> xyz(32 * 16 * 3);
        ScatterOutgoingToXyz(batch.outgoing_d_.data(), batch.outgoing_w_.data(), batch.outgoing_w_.size(), render,
                             MakeCameraRotation(render), batch.curr_wl_, xyz.data());
        EXPECT_GT(std::accumulate(xyz.begin(), xyz.end(), 0.0f), 0.0f);
      }
      if (DefaultPoolSchedule(false, observe, false, false) == HitSchedule::kOrderedSun) {
        EXPECT_EQ(run.ordered_roots, 2 * roots);
      } else {
        EXPECT_EQ(run.ordered_roots, 0u);
      }
    }
  }
}

TEST(OrderedSun, CpuBackendOneHitContinuationKeepsEveryRootAcrossSessions) {
  const auto scene = MakeOneHitContinuationScene();
  RenderConfig render;
  render.lens_ = { LensParam::kRectangular, 0.0f };
  render.resolution_[0] = 32;
  render.resolution_[1] = 16;
  render.visible_ = RenderConfig::kFull;
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 550.0f, 1.0f };
  spec.seed = 17;
  const auto check = [&](CpuTraceBackend& cpu, size_t n) {
    SCOPED_TRACE(n);
    cpu.BeginSession(spec);
    HostRayBatch host;
    host.count = n;
    auto layer = cpu.TraceLayer(RootRaySource::FromHost(host));
    EXPECT_EQ(layer->ContinuationCount(), n);
    const auto continuation = cpu.Recombine(std::move(layer), RecombineSpec{});
    EXPECT_EQ(continuation.device.count, n);
    layer = cpu.TraceLayer(continuation);
    EXPECT_EQ(layer->ContinuationCount(), 0u);
    EXPECT_EQ(cpu.GetLastBatchStochasticOrientationSampleCount(), 2 * n);
    std::vector<ExitRayRecord> records;
    EXPECT_EQ(cpu.ReadbackExitRays(records), n);
    for (const auto& record : records) {
      EXPECT_EQ(record.ms_layer_idx, 1u);
      EXPECT_GT(record.weight, 0.0f);
    }
    std::vector<float> xyz(32 * 16 * 3);
    XyzImageData image{ xyz.data(), 32, 16 };
    cpu.ReadbackImage(image);
    EXPECT_GT(std::accumulate(xyz.begin(), xyz.end(), 0.0f), 0.0f);
    cpu.EndSession();
  };
  for (size_t n : { 1u, 2u, 32u, 256u }) {
    CpuTraceBackend fresh;
    check(fresh, n);
  }
  CpuTraceBackend reused;
  for (size_t n : { 1u, 2u, 32u, 256u, 32u, 2u, 1u }) {
    check(reused, n);
  }
}

TEST(OrderedSun, UnobservedPoolPreservesLayerReplayWithoutAnalysis) {
  for (uint32_t seed : { 17u, 541u }) {
    auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kProportional);
    scene.max_hits_ = 64;
    scene.ms_[0].prob_ = 0.4f;
    scene.ms_.push_back(scene.ms_[0]);
    scene.ms_[1].prob_ = 0;
    auto observed = RunLegacy(scene, 33, 3, seed, nullptr, true, false, { 33, 1, 65 });
    auto plain = RunLegacy(scene, 33, 3, seed, nullptr, false, false, { 33, 1, 65 });
    EXPECT_EQ(plain.batches.size(), 3u);
    EXPECT_EQ(observed.batches.size(), 3u);
    for (size_t i = 0; i < std::min(plain.batches.size(), observed.batches.size()); ++i) {
      ExpectSameSunBatch(observed.batches[i], plain.batches[i]);
    }
  }
}

TEST(OrderedSun, AdaptiveReplayWithRestrictedEntriesAcrossLayers) {
  // No renders, colour gates or analysis. The history observer alone selects
  // the materialized reference. Do not credit two batch runs as a differential.
  if (DefaultPoolSchedule(false, false, false, false) != HitSchedule::kOrderedSun) {
    GTEST_SKIP() << "This pool only uses the batch schedule";
  }
  ASSERT_EQ(DefaultPoolSchedule(false, true, false, false), HitSchedule::kBatch);
  auto scene = MakeTwoEntryScene(SceneConfig::RayAllocationMode::kAdaptive, 0.5f);
  EntryExitFilterParam basal{};
  basal.entry_ = 1;
  basal.min_len_ = 2;  // Reject direct reflections even on admitted entries.
  auto& restricted = scene.ms_[0].setting_[1];
  restricted.filter_.param_ = SimpleFilterParam{ basal };
  // Turn the basal normal through both lit and unlit hemispheres.
  restricted.crystal_.axis_.latitude_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  restricted.crystal_.axis_.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  scene.ms_.push_back(scene.ms_.front());
  scene.ms_[1].prob_ = 0;
  auto reference = std::make_shared<RayAllocationOnline>(scene);
  auto replay = std::make_shared<RayAllocationOnline>(scene);

  // Hold the online state across runs, with fresh partition carry each time.
  // This exposes the exact q consumed by the second deal on both layers.
  constexpr size_t kRoots = 1024;
  const auto check_deal = [&](uint32_t seed) {
    SCOPED_TRACE(seed);
    const auto before = reference->Cumulative();
    const auto deal = reference->Load();
    const auto observed = RunLegacy(scene, kRoots, 1, seed, reference, true);
    const auto plain = RunLegacy(scene, kRoots, 1, seed, replay, false);
    ASSERT_EQ(observed.all_data.size(), 1u);
    ASSERT_TRUE(plain.all_data.empty());
    ASSERT_EQ(observed.batches.size(), 1u);
    ASSERT_EQ(plain.batches.size(), 1u);
    const auto& batch = observed.batches.front();
    const auto& history = observed.all_data.front();
    EXPECT_EQ(batch.root_ray_count_, kRoots);
    EXPECT_EQ(batch.ray_seg_count_, history.size_);
    EXPECT_GT(batch.emitted_energy_, 0);
    EXPECT_FALSE(batch.outgoing_w_.empty());
    ExpectSameSunBatch(batch, plain.batches.front());

    // The restricted setting on each layer must generate real entry misses
    // AND valid roots on the requested face. Count the actual hand-offs too.
    ASSERT_EQ(batch.crystals_.size(), 4u);
    std::array<size_t, 4> misses{}, hits{};
    size_t continued = 0;
    for (size_t i = 0; i < history.size_; ++i) {
      const auto& r = history[i];
      continued += r.IsContinue();
      if (IsRootSegmentAt(history, i) && (r.crystal_idx_ == 1 || r.crystal_idx_ == 3)) {
        if (r.to_face_ == kInvalidId) {
          EXPECT_EQ(r.w_, 0);
          ++misses[r.crystal_idx_];
        } else {
          EXPECT_EQ(batch.crystals_[r.crystal_idx_].GetFn(r.to_face_), 1);
          ++hits[r.crystal_idx_];
        }
      }
    }
    EXPECT_GT(continued, 0u);
    EXPECT_EQ(observed.ordered_roots, 0u);
    EXPECT_EQ(plain.ordered_roots, kRoots + continued);
    const auto expected = reference->Cumulative();
    const auto actual = replay->Cumulative();
    const auto next = reference->Load();
    EXPECT_EQ(next->q, replay->Load()->q);
    for (size_t layer = 0; layer < 2; ++layer) {
      SCOPED_TRACE(layer);
      EXPECT_GT(misses[2 * layer + 1], 0u);
      EXPECT_GT(hits[2 * layer + 1], 0u);
      const size_t roots = layer == 0 ? kRoots : continued;
      std::vector<double> carry(2);
      const auto counts = PartitionCrystalRayNum(deal->q.at(layer), roots, carry);
      if (before.at(layer).at(0).rays == 0) {
        EXPECT_NE(next->q.at(layer).at(0), next->q.at(layer).at(1));
      } else {
        EXPECT_LT(counts[1], roots / 2);
      }
      for (size_t ci = 0; ci < 2; ++ci) {
        const auto& a = expected.at(layer).at(ci);
        const auto& b = actual.at(layer).at(ci);
        const auto& old = before.at(layer).at(ci);
        EXPECT_EQ(a.rays, old.rays + counts[ci]);
        EXPECT_GT(a.sum_w, old.sum_w);
        EXPECT_GT(a.sum_w2, old.sum_w2);
        EXPECT_EQ(a.rays, b.rays);
        EXPECT_EQ(a.sum_w, b.sum_w);
        EXPECT_EQ(a.sum_w2, b.sum_w2);
      }
    }
  };
  check_deal(17);
  check_deal(541);
}

}  // namespace
}  // namespace lumice
