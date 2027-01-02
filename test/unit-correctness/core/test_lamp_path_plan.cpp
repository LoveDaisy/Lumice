#include "core/prism_path_geometry.hpp"
#include "core/prism_transmission.hpp"

#if defined(LUMICE_DIVERGENT_SHARED_H_) || defined(LM_PCG_SHARED_H_)
#error "Prism geometry must not depend on finite-source sampling or RNG"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numeric>
#include <set>
#include <vector>

#include "analytic/entry_measure.hpp"
#include "config/proj_config.hpp"
#include "core/anchor_buffer.hpp"
#include "core/backend/lamp_sampling.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/camera_rotation.hpp"
#include "core/device_filter_desc.hpp"
#include "core/filter_spec.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/lamp_transmission.hpp"
#include "core/math.hpp"
#include "core/optics.hpp"
#include "core/ray_allocation.hpp"
#include "core/shared/filter_shared.h"
#include "core/shared/lamp_path_shared.h"
#include "core/simulator.hpp"
#include "core/spectral_sampling.hpp"

namespace lumice {
namespace {
namespace dv = divergent;
constexpr uint8_t kPbd = sym::kSymP | sym::kSymB | sym::kSymD;

struct Scene {
  Crystal crystal = Crystal::CreatePrism(1);
  PrismCrystalParam prism{};
  AxisDistribution axis{};
  FilterConfig filter{};
  std::vector<WlEntry> pool{ WlEntry{ 1.31f, 1, 1, 1, 1 } };
  prism::PathSet plan{};

  explicit Scene(std::vector<IdType> path) {
    for (auto& d : prism.d_) {
      d.center = 1;
    }
    axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
    axis.roll_dist = axis.azimuth_dist;
    axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
    filter.symmetry_ = kPbd;
    filter.param_ = SimpleFilterParam{ RaypathFilterParam{ path } };
  }

  DeviceFilterDesc Descriptor() const { return detail::BuildDeviceFilterDesc(filter, crystal, axis); }
  const char* Build() { return MakeLampPlan(prism, crystal, Descriptor(), pool, 1, false, plan); }
};

TEST(LampTransmission, DirectedOwnershipUsesTheWholeFilter) {
  Scene s({ 3, 6 });
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 252u);
  s.filter.symmetry_ = sym::kSymNone;
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 4u);
  s.filter.action_ = FilterConfig::kFilterOut;
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 251u);
  s.filter.action_ = FilterConfig::kFilterIn;
  s.filter.param_ = SimpleFilterParam{ EntryExitFilterParam{ 3, 6, 2, 8 } };
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 4u);
  s.filter.param_ = SimpleFilterParam{ EntryExitFilterParam{ 3, 6, 3, 8 } };
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 0u);
  s.filter.param_ = SimpleFilterParam{ DirectionFilterParam{ 0, 0, 5 } };
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 0u);
  s.filter.param_ = SimpleFilterParam{ CrystalFilterParam{ 1 } };
  EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 0u);
  s.filter.param_ = SimpleFilterParam{ NoneFilterParam{} };
  const auto all = TransmissionMask(s.crystal, s.Descriptor());
  EXPECT_EQ(all, 255u);
  for (const auto& path : std::vector<std::vector<IdType>>{
           { 3, 5 }, { 3, 1, 6 }, { 1, 2, 1 }, { 2, 1, 2 }, { 3, 6, 3, 6 }, { 3, 1, 5, 8, 2 } }) {
    Scene other(path);
    EXPECT_EQ(TransmissionMask(other.crystal, other.Descriptor()), 0u);
    EXPECT_FALSE(dv::OwnsTransmission(all, path.size(), path.front(), path.back()));
  }
  Scene bases({ 1, 2 });
  EXPECT_EQ(TransmissionMask(bases.crystal, bases.Descriptor()), 3u);
  EXPECT_TRUE(dv::OwnsTransmission(2, 2, 2, 1));
  EXPECT_FALSE(dv::OwnsTransmission(2, 2, 1, 2));
}

TEST(LampTransmission, CompoundOwnershipEvaluatesEveryClause) {
  Scene s({ 3, 6 });
  s.filter.symmetry_ = sym::kSymNone;
  const std::pair<IdType, SimpleFilterParam> straight{ 1, RaypathFilterParam{ { 3, 6 } } };
  const std::pair<IdType, SimpleFilterParam> bent{ 2, RaypathFilterParam{ { 3, 5 } } };
  const std::pair<IdType, SimpleFilterParam> bases{ 3, RaypathFilterParam{ { 1, 2 } } };
  const std::pair<IdType, SimpleFilterParam> ends{ 4, EntryExitFilterParam{ 3, 6, 2, 8 } };
  const std::pair<IdType, SimpleFilterParam> heading{ 5, DirectionFilterParam{ 0, 0, 5 } };
  const auto mask = [&](std::vector<std::vector<std::pair<IdType, SimpleFilterParam>>> clauses) {
    const ComplexFilterParam compound{ std::move(clauses) };
    s.filter.param_ = compound;
    // The descriptor alone does not hold the clauses.
    EXPECT_EQ(TransmissionMask(s.crystal, s.Descriptor()), 0u);
    return TransmissionMask(s.crystal, s.Descriptor(), 255u, &compound);
  };
  EXPECT_EQ(mask({ { straight }, { bent } }), 4u);
  EXPECT_EQ(mask({ { straight }, { bases } }), 5u);
  EXPECT_EQ(mask({ { straight }, { straight, ends }, { ends } }), 4u);
  EXPECT_EQ(mask({}), 0u);
  EXPECT_EQ(mask({ {} }), 255u);
  EXPECT_EQ(mask({ { straight, ends } }), 4u);
  EXPECT_EQ(mask({ { straight, bases } }), 0u);
  EXPECT_EQ(mask({ { bent } }), 0u);
  EXPECT_EQ(mask({ { straight }, { heading } }), 0u);
  s.filter.action_ = FilterConfig::kFilterOut;
  EXPECT_EQ(mask({ { straight }, { bent } }), 251u);
  s.filter.action_ = FilterConfig::kFilterIn;
  s.filter.symmetry_ = kPbd;
  EXPECT_EQ(mask({ { straight }, { bent } }), 252u);
}

TEST(LampTransmission, EquatorialExitPartition) {
  Scene s({ 3, 1, 6 });
  s.prism.h_ = { DistributionType::kNoRandom, 1, 0 };
  s.axis.latitude_dist = { DistributionType::kNoRandom, 0, 0 };
  SceneConfig scene{};
  scene.ms_.resize(1);
  auto& setting = scene.ms_[0].setting_.emplace_back();
  setting.crystal_proportion_ = 7.25f;
  auto& crystal = setting.crystal_;
  crystal.param_ = s.prism;
  crystal.axis_ = s.axis;
  auto& lamp = scene.light_source_.lamp_.emplace();
  lamp.distance_ = 20;
  auto mask = [&](size_t hits = 4) {
    scene.max_hits_ = hits;
    return PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65).mask;
  };
  EXPECT_EQ(mask(2), 0u);
  EXPECT_EQ(mask(9), 0xfff000u);
  EXPECT_EQ(mask(64), 0xfff000u);
  EXPECT_EQ(mask(3), 0xfff000u);
  s.filter.symmetry_ = sym::kSymP | sym::kSymD;
  EXPECT_EQ(mask(), 0x555000u);
  s.filter.symmetry_ = sym::kSymNone;
  uint32_t seen = 0;
  for (IdType first = 1; first <= 8; ++first) {
    for (IdType middle = 1; middle <= 8; ++middle) {
      for (IdType last = 1; last <= 8; ++last) {
        const auto bit = dv::LampExitBit(3, first, middle, last);
        const bool axial = first <= 2 && middle == 3 - first && last == first;
        const bool side = first >= 3 && middle <= 2 && last >= 3 && std::abs(int(first) - int(last)) == 3;
        EXPECT_EQ(bit != 0, axial || side);
        if (bit) {
          EXPECT_EQ(seen & bit, 0u);
          seen |= bit;
          s.filter.param_ = SimpleFilterParam{ RaypathFilterParam{ { first, middle, last } } };
          EXPECT_EQ(mask(), bit);
        }
      }
    }
  }
  EXPECT_EQ(seen, 0xfffc00u);
  EXPECT_EQ(dv::LampExitBit(1, 3, 0, 0), 0u);
  EXPECT_EQ(dv::LampExitBit(2, 3, 5, 0), 0u);
  EXPECT_EQ(dv::LampExitBit(4, 3, 1, 2), 0u);
  EXPECT_EQ(dv::LampExitBit(4, 3, 6, 3), 0u);
  s.filter.param_ = SimpleFilterParam{ EntryExitFilterParam{ 3, 6, 2, 4 } };
  EXPECT_EQ(mask(), 4u | 0x3000u);
  s.filter.param_ = SimpleFilterParam{ NoneFilterParam{} };
  EXPECT_EQ(mask(0), 0u);
  EXPECT_EQ(mask(1), 0x300u);
  EXPECT_EQ(mask(2), 0x3ffu);
  EXPECT_EQ(mask(8), 0xffffffu);
  EXPECT_EQ(mask(9), 0xffffffu);
  EXPECT_EQ(mask(64), 0xffffffu);
  EXPECT_EQ(mask(), 0xffffffu);
  lamp.altitude_ = 1e-8f;
  EXPECT_EQ(mask(), 255u);
  lamp.altitude_ = 0;
  lamp.radius_ = 1e-8f;
  EXPECT_EQ(mask(), 255u);
  lamp.radius_ = 0;
  auto& axis = crystal.axis_;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1e-8f };
  EXPECT_EQ(mask(), 255u);
  axis.latitude_dist = { DistributionType::kNoRandom, -1e-8f, 0 };
  EXPECT_EQ(mask(), 255u);
  axis.latitude_dist = s.axis.latitude_dist;
  axis.roll_dist = { DistributionType::kNoRandom, 0, 0 };
  EXPECT_EQ(mask(), 255u);
}

TEST(LampTransmission, DeviceMomentBandsSpanFinitePlacementWeights) {
  for (float weight : { std::numeric_limits<float>::min(), std::nextafter(0x1p-62f, 0.0f), 0x1p-62f, 1.0f,
                        std::nextafter(0x1p34f, 0.0f), 0x1p34f, std::numeric_limits<float>::max() }) {
    dv::PlacementMoments sums{};
    dv::TallyPlacement(sums, weight);
    double sum = 0, squares = 0;
    for (uint32_t b = 0; b < dv::kMomentBands; ++b) {
      const double scale = dv::MomentScale(b);
      sum += sums.w[b] / scale;
      squares += sums.w2[b] / (scale * scale);
    }
    EXPECT_EQ(sum, weight);
    const double expected = static_cast<double>(weight) * weight;
    EXPECT_NEAR(squares, expected, expected * std::numeric_limits<float>::epsilon());
  }
}

TEST(LampTransmission, SingleEntryShareIsIndependentOfMomentRange) {
  RayAllocationEntryTally stats{};
  stats.rays = 32768;
  for (double square : { 0.0, std::numeric_limits<double>::max(), std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::quiet_NaN() }) {
    stats.sum_w2 = square;
    EXPECT_EQ(ComputeAdaptiveRayAllocationWeights({ 7.25f }, { stats }).at(0), 1);
    EXPECT_EQ(ComputeAdaptiveRayAllocationWeights({ 0 }, { stats }).at(0), 0);
  }
}

TEST(LampTransmission, AdaptiveSingleEntryCountsActualSamplesAndOnlyDealtRoots) {
  Scene s({ 3, 6 });
  s.prism.h_ = { DistributionType::kNoRandom, 1, 0 };
  s.axis.latitude_dist = { DistributionType::kNoRandom, 0, 0 };
  s.filter.param_ = SimpleFilterParam{ NoneFilterParam{} };
  SceneConfig scene{};
  scene.max_hits_ = 8;
  scene.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  scene.light_source_.lamp_.emplace().distance_ = 20;
  auto& layer = scene.ms_.emplace_back();
  auto& setting = layer.setting_.emplace_back();
  setting.crystal_proportion_ = 7.25f;
  setting.crystal_.param_ = s.prism;
  setting.crystal_.axis_ = s.axis;
  RayAllocationOnline online(scene);
  std::optional<RandomNumberGenerator> stream;
  std::vector<double> carry(1);
  size_t total = 0;
  double sum = 0, squares = 0;
  for (size_t n : { 65536u, 3u }) {
    const auto snapshot = online.Load();
    const auto alloc = ResolveLayerRayAllocation(scene.ray_allocation_, layer, &snapshot->q[0]);
    EXPECT_TRUE(alloc.adaptive);
    EXPECT_EQ(alloc.corrections.at(0), 1);
    const auto dealt = PartitionCrystalRayNum(alloc.partition_weights, n, carry);
    EXPECT_EQ(dealt[0], n);
    const auto plan = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, n);
    EXPECT_EQ(plan.mask, 0xffffffu);
    RayAllocationEntryTally delta{};
    delta.rays = dealt[0];
    const auto samples = SampleTransmission(scene, plan, s.pool, 42, stream, &delta);
    for (const auto& sample : samples) {
      sum += sample.weight;
      squares += sample.weight * sample.weight;
    }
    total += n;
    online.Accumulate({ { delta } });
    const auto actual = online.Cumulative().at(0).at(0);
    EXPECT_EQ(actual.rays, total);
    EXPECT_GT(actual.sum_w, 0);
    EXPECT_DOUBLE_EQ(actual.sum_w, sum);
    EXPECT_DOUBLE_EQ(actual.sum_w2, squares);
    EXPECT_EQ(online.Load()->q.at(0).at(0), 1);
  }
  setting.crystal_proportion_ = 0;
  EXPECT_FALSE(HasSingleLampEntry(scene));
  setting.crystal_proportion_ = 7.25f;
  auto changed = scene;
  changed.ms_[0].setting_[0].crystal_proportion_ = 1;
  EXPECT_TRUE(RayAllocationInputsChanged(scene, changed));
  changed = scene;
  changed.ms_.emplace_back();
  EXPECT_FALSE(HasSingleLampEntry(changed));
  changed = scene;
  changed.ms_[0].setting_.emplace_back();
  EXPECT_FALSE(HasSingleLampEntry(changed));
  EXPECT_TRUE(RayAllocationInputsChanged(scene, changed));
}

TEST(LampTransmission, MixtureEntryKeepsItsOwnAxisCorrectionAndMoments) {
  Scene s({ 3, 6 });
  s.prism.h_ = { DistributionType::kNoRandom, 1, 0 };
  SceneConfig scene{};
  scene.max_hits_ = 64;
  scene.light_source_.lamp_.emplace().distance_ = 20;
  scene.light_source_.lamp_->altitude_ = 15;
  auto& settings = scene.ms_.emplace_back().setting_;
  settings.resize(2);
  for (auto& entry : settings) {
    entry.crystal_proportion_ = 1;
    entry.crystal_.param_ = s.prism;
    entry.crystal_.axis_ = s.axis;
  }
  // A general-pose sibling must not supply the folded entry's axis.
  settings[0].crystal_.axis_.roll_dist.spread = 180;
  settings[1].crystal_.axis_.latitude_dist = { DistributionType::kNoRandom, 90, 0 };
  EXPECT_EQ(PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65, 0).mask, 252u);
  for (size_t roots : { 0u, 1u, 7u, 65u, 65536u }) {
    const auto plan = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, roots, 1, .25);
    if (!roots) {
      EXPECT_EQ(plan.mask, 0u);
      continue;
    }
    EXPECT_EQ(plan.entry, 1u);
    EXPECT_EQ(plan.roots, roots);
    EXPECT_EQ(plan.mask, 252u);
    auto uncorrected = plan;
    uncorrected.correction = 1;
    std::optional<RandomNumberGenerator> a, b;
    RayAllocationEntryTally actual{};
    const auto samples = SampleTransmission(scene, plan, s.pool, 42, a, &actual);
    const auto reference = SampleTransmission(scene, uncorrected, s.pool, 42, b);
    EXPECT_EQ(samples.size(), reference.size());
    EXPECT_FALSE(samples.empty());
    double sum = 0, squares = 0;
    for (size_t i = 0; i < std::min(samples.size(), reference.size()); ++i) {
      EXPECT_DOUBLE_EQ(samples[i].weight, .25 * reference[i].weight);
      EXPECT_EQ(samples[i].wavelength, reference[i].wavelength);
      sum += reference[i].weight;
      squares += reference[i].weight * reference[i].weight;
    }
    EXPECT_EQ(actual.rays, 0u);  // Sampling never counts roots a second time.
    EXPECT_DOUBLE_EQ(actual.sum_w, sum);
    EXPECT_DOUBLE_EQ(actual.sum_w2, squares);
  }
  settings[1].crystal_proportion_ = 0;
  EXPECT_EQ(PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65, 1).mask, 0u);
}

TEST(LampTransmission, OnlyDirectedIncidenceRequiresModerateHeight) {
  Scene s({ 3, 6 });
  s.axis.latitude_dist = { DistributionType::kNoRandom, 0, 0 };
  SceneConfig scene{};
  scene.max_hits_ = 4;
  scene.ms_.resize(1);
  auto& setting = scene.ms_[0].setting_.emplace_back();
  setting.crystal_proportion_ = 7.25f;
  auto& crystal = setting.crystal_;
  crystal.axis_ = s.axis;
  scene.light_source_.lamp_.emplace().distance_ = 20;
  FilterConfig all{};
  all.param_ = SimpleFilterParam{ NoneFilterParam{} };
  for (const float h : { math::kFloatEps, std::nextafter(math::kFloatEps, 1.f), -.04f, .04f, std::nextafter(.05f, 0.f),
                         .05f, std::nextafter(.05f, 1.f), std::nextafter(5.f, 0.f), 5.f, std::nextafter(5.f, 6.f), 5.1f,
                         -5.1f, std::numeric_limits<float>::max() }) {
    SCOPED_TRACE(h);
    s.prism.h_ = { DistributionType::kNoRandom, h, 0 };
    crystal.param_ = s.prism;
    s.crystal = Crystal::CreatePrism(std::abs(h));
    const bool valid = std::abs(h) > math::kFloatEps;
    EXPECT_EQ(s.crystal.PolygonFaceCount(), valid ? 8u : 0u);
    const bool aimed = std::abs(h) >= .05f && std::abs(h) <= 5.f;
    EXPECT_EQ(s.Build() == nullptr, aimed);
    EXPECT_EQ(s.plan.count != 0, aimed);
    const auto desc = detail::BuildDeviceFilterDesc(all, s.crystal, s.axis);
    const auto plan = PlanTransmission(scene, s.crystal, desc, s.pool, 65);
    EXPECT_EQ(plan.mask, valid ? 0xffffffu : 0u);
    EXPECT_EQ(plan.attempts, valid ? 1u : 0u);
    EXPECT_EQ(plan.equator_attempts, valid ? 1u : 0u);
    const auto selected = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65);
    EXPECT_EQ(selected.mask, valid ? 252u : 0u);
    EXPECT_EQ(selected.attempts, valid ? 9u : 0u);
    EXPECT_EQ(selected.equator_attempts, 0u);
  }
}

TEST(LampTransmission, HighBudgetKeepsPhysicalEligibility) {
  Scene s({ 3, 6 });
  s.prism.h_ = { DistributionType::kNoRandom, 1, 0 };
  SceneConfig base{};
  base.max_hits_ = 64;
  base.light_source_.lamp_.emplace().distance_ = 20;
  auto& setting = base.ms_.emplace_back().setting_.emplace_back();
  setting.crystal_proportion_ = 1;
  setting.crystal_.param_ = s.prism;
  setting.crystal_.axis_ = s.axis;
  const auto mask = [&](const SceneConfig& scene) {
    return PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65).mask;
  };
  EXPECT_EQ(mask(base), 252u);
  for (int constraint = 0; constraint < 7; ++constraint) {
    SCOPED_TRACE(constraint);
    auto scene = base;
    auto& crystal = scene.ms_[0].setting_[0].crystal_;
    switch (constraint) {
      case 0:
        scene.light_source_.lamp_->beam_.emplace();
        break;
      case 1:
        scene.light_source_.lamp_->radius_ = 2.1f;
        break;
      case 2:
        crystal.axis_.roll_dist.spread = 180;
        break;
      case 3:
        crystal.axis_.latitude_dist.type = DistributionType::kUniform;
        break;
      case 4:
        scene.ms_[0].setting_.emplace_back();
        break;
      case 5:
        scene.ms_.emplace_back();
        break;
      case 6:
        std::get<PrismCrystalParam>(crystal.param_).d_[0].center = 1.1f;
        break;
    }
    EXPECT_EQ(mask(scene), constraint == 2 || constraint == 3 || constraint == 4 || constraint == 6 ? 252u : 0u);
  }
  base.light_source_.spectrum_ = IlluminantType::kD65;
  base.ms_[0].setting_[0].filter_.param_ = SimpleFilterParam{ NoneFilterParam{} };
  for (size_t hits : { 8u, 9u, 32u, 64u }) {
    base.max_hits_ = hits;
    EXPECT_EQ(SupportsSingleExit(base, false, dv::Sampler::kPose), hits <= 8);
    EXPECT_EQ(SupportsCpuSingleExit(base, false, dv::Sampler::kPose), hits <= 8);
  }
}

TEST(LampTransmission, GeneralPosesAndParallelPyramidFaces) {
  Scene s({ 13, 26 });
  s.filter.symmetry_ = sym::kSymNone;
  SceneConfig scene{};
  scene.max_hits_ = 64;
  scene.light_source_.lamp_.emplace().distance_ = 20;
  auto& setting = scene.ms_.emplace_back().setting_.emplace_back();
  setting.crystal_proportion_ = 1;
  setting.crystal_.axis_ = s.axis;
  PyramidCrystalParam pyramid{};
  pyramid.h_prs_.center = .2f;
  pyramid.h_pyr_u_.center = pyramid.h_pyr_l_.center = .8f;
  for (auto& d : pyramid.d_)
    d.center = 1;
  const auto plan = [&]() {
    setting.crystal_.param_ = pyramid;
    RandomNumberGenerator rng{ 0u };
    s.crystal = MakeCrystal(rng, setting.crystal_.param_);
    return PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 65);
  };
  uint64_t seen = 0;
  for (uint32_t first : { 13u, 14u, 15u, 16u, 17u, 18u, 23u, 24u, 25u, 26u, 27u, 28u }) {
    const auto second = (first < 20 ? 23u : 13u) + (first % 10) % 6;
    const auto bit = dv::LampExitBit(2, first, second, 0);
    EXPECT_NE(bit, 0u);
    EXPECT_EQ(seen & bit, 0u);
    seen |= bit;
    EXPECT_EQ(dv::LampExitBit(3, first, second, first), 0u);
  }
  EXPECT_EQ(seen, uint64_t(0xfff) << 24);
  auto direct = plan();
  EXPECT_EQ(direct.mask, uint64_t(1) << 24);
  ASSERT_TRUE(direct.faces);
  // Normal incidence on 13: two centrally inverted trapezoids overlap in
  // a symmetric strip. Integrate its linear width independently of clipping.
  setting.crystal_.axis_.latitude_dist = { DistributionType::kNoRandom, 90, 0 };
  setting.crystal_.axis_.azimuth_dist = setting.crystal_.axis_.roll_dist = { DistributionType::kNoRandom, 0, 0 };
  scene.light_source_.lamp_->altitude_ = 28;
  scene.light_source_.lamp_->azimuth_ = 180;
  direct = plan();
  std::optional<RandomNumberGenerator> stream;
  const auto samples = SampleTransmission(scene, direct, s.pool, 42, stream);
  const double w = 28 * math::kDegreeToRadD, a = std::sqrt(3.) / 4, h = .2, f = .8;
  const double u0 = -a * std::sin(w) + h / 2 * std::cos(w);
  const double u1 = u0 + a * f / (std::sin(w));
  const double limit = std::min(-u0, u1), offset = a * std::cos(w) + h / 2 * std::sin(w);
  const double overlap = 4 / std::sqrt(3.) * (std::cos(w) * offset * limit - .5 * std::sin(w) * limit * limit);
  const double hex_area = 3 * std::sqrt(3.) / 8;
  const double surface = 3 * h + 2 * hex_area * ((1 - f) * (1 - f) + (1 - (1 - f) * (1 - f)) / std::sin(w));
  const double expected = overlap * prism_transmission::ProjectedTransmission(1, s.pool[0].n_idx) / (surface / 2) / 20;
  double sum = 0;
  for (const auto& sample : samples)
    sum += sample.weight;
  EXPECT_NEAR(sum / direct.roots, expected, expected * 2e-6);
  s.filter.action_ = FilterConfig::kFilterOut;
  EXPECT_EQ(plan().mask, (uint64_t(0xfff) << 24 | 255u) ^ direct.mask);
  s.filter.action_ = FilterConfig::kFilterIn;
  pyramid.wedge_angle_l_ = 35;
  EXPECT_EQ(plan().mask, 0u);
  pyramid.wedge_angle_l_ = std::nextafter(pyramid.wedge_angle_u_, 90.f);
  EXPECT_EQ(plan().mask, 0u);
  pyramid.wedge_angle_l_ = pyramid.wedge_angle_u_;
  pyramid.h_pyr_l_.center = 0;
  EXPECT_EQ(plan().mask, 0u);
  pyramid.h_pyr_l_.center = .8f;
  scene.max_hits_ = 1;
  EXPECT_EQ(plan().mask, 0u);
}

TEST(LampTransmission, FixedPoseParallelFluxMatchesRectangleOverlap) {
  Scene s({ 3, 6 });
  s.filter.symmetry_ = sym::kSymNone;
  s.axis.latitude_dist = { DistributionType::kNoRandom, 0, 0 };
  s.axis.azimuth_dist = s.axis.roll_dist = { DistributionType::kNoRandom, 0, 0 };
  s.prism.h_.center = 2;
  s.crystal = Crystal::CreatePrism(2);
  SceneConfig scene{};
  scene.max_hits_ = 2;
  auto& light = scene.light_source_.lamp_.emplace();
  light.distance_ = 20;
  light.altitude_ = 60;
  auto& setting = scene.ms_.emplace_back().setting_.emplace_back();
  setting.crystal_proportion_ = 1;
  setting.crystal_.param_ = s.prism;
  setting.crystal_.axis_ = s.axis;
  const auto plan = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 512);
  EXPECT_EQ(plan.mask, 4u);
  ASSERT_TRUE(plan.faces);
  std::optional<RandomNumberGenerator> stream;
  const auto samples = SampleTransmission(scene, plan, s.pool, 42, stream);
  ASSERT_EQ(samples.size(), plan.attempts);
  const double mu = std::sin(math::kPiD / 3), axial = .5, n = s.pool[0].n_idx;
  const double expected =
      prism_transmission::SideAperture(axial, mu, 0, 2, n, false) / (1.5 * (prism_transmission::kApothem + 2)) / 20;
  double sum = 0;
  for (const auto& sample : samples)
    sum += sample.weight;
  EXPECT_NEAR(sum / plan.roots, expected, expected * 2e-6);
  light.altitude_ = 0;
  for (float roll : { 0.f, 180.f, -180.f }) {
    setting.crystal_.axis_.roll_dist.center = roll;
    const auto grazing = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 512);
    EXPECT_TRUE(SampleTransmission(scene, grazing, s.pool, 42, stream).empty());
  }
}

TEST(LampTransmission, DecimalRadiusLimitSeparatesAdjacentFloats) {
  Scene s({ 3, 6 });
  s.prism.h_ = { DistributionType::kNoRandom, 1, 0 };
  SceneConfig scene{};
  scene.max_hits_ = 4;
  scene.ms_.resize(1);
  auto& setting = scene.ms_[0].setting_.emplace_back();
  setting.crystal_proportion_ = 7.25f;
  setting.crystal_.param_ = s.prism;
  setting.crystal_.axis_ = s.axis;
  auto& light = scene.light_source_.lamp_.emplace();
  const auto filter = s.Descriptor();
  auto mask = [&](float radius) {
    light.radius_ = radius;
    return PlanTransmission(scene, s.crystal, filter, s.pool, 64).mask;
  };
  // Round each decimal independently, as the scene codec does. Sweep
  // both sides of the inclusive limit across decimal and binary powers.
  for (int i = 1; i <= 1000; ++i) {
    light.distance_ = static_cast<float>(i / 10.);
    const float limit = static_cast<float>(i / 100.);
    EXPECT_EQ(mask(std::nextafter(limit, 0.f)), 252u) << i;
    EXPECT_EQ(mask(limit), 252u) << i;
    EXPECT_EQ(mask(std::nextafter(limit, light.distance_)), 0u) << i;
  }
}

TEST(LampTransmission, OnlyFixedPolesLoseAllGrazingSupport) {
  Scene s({ 1, 2 });
  SceneConfig scene{};
  scene.ms_.resize(1);
  auto& axis = scene.ms_[0].setting_.emplace_back().crystal_.axis_;
  axis = s.axis;
  auto& light = scene.light_source_.lamp_.emplace();
  light.distance_ = 20;
  light.radius_ = 0;
  auto emits = [&](uint32_t mask, float altitude) {
    light.altitude_ = altitude;
    std::optional<RandomNumberGenerator> rng;
    return !SampleTransmission(scene, { mask, .35f, 512, 64 }, s.pool, 43, rng).empty();
  };
  for (const auto type :
       { DistributionType::kNoRandom, DistributionType::kGaussian, DistributionType::kGaussianLegacy }) {
    axis.latitude_dist = { type, -90, 0 };
    EXPECT_FALSE(emits(3, 0));
    EXPECT_FALSE(emits(1, 1e-6f));
    EXPECT_TRUE(emits(2, 1e-6f));
  }
  axis.latitude_dist = { DistributionType::kNoRandom, std::nextafter(90.f, 0.f), 0 };
  EXPECT_TRUE(emits(3, 0));
  axis.latitude_dist = { DistributionType::kGaussian, 90, .1f };
  EXPECT_TRUE(emits(3, 0));
}

TEST(LampTransmission, ClippedVolumeAndDestructivePlaneDrains) {
  Scene s({ 3, 6 });
  s.crystal = Crystal::CreatePrism(.35f);
  s.prism.h_ = { DistributionType::kNoRandom, .35f, 0 };
  s.axis.latitude_dist = { DistributionType::kNoRandom, 90, 0 };
  SceneConfig scene{};
  scene.max_hits_ = 4;
  scene.ms_.resize(1);
  auto& setting = scene.ms_[0].setting_.emplace_back();
  setting.crystal_proportion_ = 7.25f;
  setting.crystal_.param_ = s.prism;
  setting.crystal_.axis_ = s.axis;
  auto& light = scene.light_source_.lamp_.emplace();
  light.distance_ = 20;
  light.radius_ = .15f;
  light.altitude_ = 15;
  light.range_ = 11;
  light.z_min_ = 1;
  light.z_max_ = 3;
  light.extinction_ = .08f;
  RenderConfig render{};
  render.lens_.type_ = LensParam::kRectangular;
  render.lens_.fov_ = 180;
  render.resolution_[0] = 720;
  render.resolution_[1] = 360;
  const auto proj = BuildProjParams(render, MakeCameraRotation(render), 360);
  s.pool = { { s.crystal.GetRefractiveIndex(555), 1, 2, 1, 3 } };
  TransmissionWindow window;
  for (const size_t roots : { 120001u, 79997u, 2u }) {
    const auto plan = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, roots);
    EXPECT_EQ(plan.mask, 252u);
    EXPECT_GT(plan.attempts, 0u);
    const auto stats = window.Accumulate(scene, plan, s.pool, 43, proj, false);
    EXPECT_NEAR(stats.weight, stats.landed, 1e-6);
  }
  std::vector<float> xyz(720 * 360 * 3);
  std::vector<float> anchor(kAnchorWidth * kAnchorHeight);
  float landed = 0;
  window.DrainImage(xyz.data(), landed);
  window.DrainAnchor(anchor);
  // Independent chord quadrature, scaled from two million incident rays.
  EXPECT_NEAR(landed, 33.2818, .1);
  EXPECT_NEAR(std::accumulate(anchor.begin(), anchor.end(), 0.), landed, 1e-4);
  for (int j = 0; j < 3; ++j) {
    double total = 0;
    for (size_t i = j; i < xyz.size(); i += 3)
      total += xyz[i];
    EXPECT_NEAR(total, landed * (j == 0 ? 2 : j == 1 ? 1 : 3), 1e-4);
  }
  std::fill(xyz.begin(), xyz.end(), 0);
  std::fill(anchor.begin(), anchor.end(), 0);
  landed = 0;
  // A simulator drain takes the whole projection in double. The subsequent
  // float readbacks must have no lamp contribution left to deliver.
  const auto plan = PlanTransmission(scene, s.crystal, s.Descriptor(), s.pool, 4096);
  const auto stats = window.Accumulate(scene, plan, s.pool, 43, proj, false);
  std::shared_ptr<const TransmissionPlanes> projection;
  window.DrainImage(xyz.data(), landed, &projection);
  ASSERT_TRUE(projection);
  EXPECT_GT(stats.landed, 0);
  EXPECT_EQ(projection->landed, stats.landed);
  double image_y = 0;
  for (const auto& entry : projection->image)
    image_y += entry.second[1];
  double anchor_y = 0;
  for (const auto& entry : projection->anchor_y)
    anchor_y += entry.second;
  EXPECT_NEAR(image_y, stats.landed, 1e-12);
  EXPECT_NEAR(anchor_y, stats.landed, 1e-12);
  window.DrainImage(xyz.data(), landed);
  window.DrainAnchor(anchor);
  EXPECT_EQ(landed, 0);
  EXPECT_EQ(std::accumulate(anchor.begin(), anchor.end(), 0.), 0);
  EXPECT_EQ(std::accumulate(xyz.begin(), xyz.end(), 0.), 0);
}

// Enumerate actual polygon strings, not group actions. In particular D may be
// inactive, rotate the mirror axis, or stabilize a word already reached by P.
void CheckOrbit(Scene& s) {
  ASSERT_EQ(s.Build(), nullptr);
  const auto desc = s.Descriptor();
  const auto spec = FilterSpec::Create(s.filter, s.crystal, s.axis);
  const auto fn = detail::BuildDeviceGetFnBytes(s.crystal);
  std::set<uint32_t> expected, actual;
  for (uint32_t i = 0; i < s.plan.count; ++i) {
    actual.insert(s.plan.paths[i].polygons);
  }
  ASSERT_EQ(actual.size(), s.plan.count);
  const auto len = std::get<RaypathFilterParam>(std::get<SimpleFilterParam>(s.filter.param_)).raypath_.size();
  ASSERT_LE(len, prism::kMaxHits);
  for (uint32_t word = 0; word < (1u << (3 * len)); ++word) {
    uint32_t packed = 0;
    uint8_t poly[prism::kMaxHits]{};
    RaypathRecorder rec;
    rec.Clear();
    for (size_t i = 0; i < len; ++i) {
      poly[i] = (word >> (3 * i)) & 7u;
      packed |= (poly[i] + 1u) << (4 * i);
      rec << s.crystal.GetFn(poly[i]);
    }
    const bool accepted = spec->Check(RaySeg{}, rec);
    if (accepted != lm_filter::DeviceFilterCheck(desc, nullptr, nullptr, poly, static_cast<uint32_t>(len), fn.data(), 0,
                                                 nullptr, 0)) {
      ADD_FAILURE() << "CPU/device filter disagreement at " << packed;
      continue;
    }
    if (accepted) {
      expected.insert(packed);
    }
  }
  EXPECT_EQ(actual, expected);
}

TEST(LampPathPlan, LiteralOwnershipMatchesBothGates) {
  Scene column({ 3, 1, 5, 8, 2 });
  for (uint8_t mask = 0; mask <= kPbd; ++mask) {
    column.filter.symmetry_ = mask;
    CheckOrbit(column);
  }
  EXPECT_EQ(column.plan.count, 24u);
  column.axis.roll_dist = { DistributionType::kGaussian, 17, 1 };
  CheckOrbit(column);
  EXPECT_EQ(column.plan.count, 12u);
  column.axis.roll_dist.center = 30;
  CheckOrbit(column);
  Scene fixed({ 3, 1, 6 });
  CheckOrbit(fixed);
  EXPECT_EQ(fixed.plan.count, 12u);
}

// Follow the refracted child at entry, then the reflected child until
// transmission at the last face. The CPU finds the next face among ALL planes.
bool Follows(const Crystal& crystal, uint32_t word, float n, float* dir, float* point) {
  float outgoing[6], weights[2], pos[3], unit = 1;
  auto face = static_cast<IdType>((word & 15u) - 1);
  bool entering = true;
  while (word) {
    if (face + 1u != (word & 15u)) {
      return false;
    }
    word >>= 4;
    HitSurface(crystal, n, 1, float_bf_t(dir), float_bf_t(&unit), id_bf_t(&face), { outgoing, 3 * sizeof(float) },
               float_bf_t(weights));
    if (!word) {
      return weights[1] > 0;
    }
    std::copy_n(outgoing + (entering ? 3 : 0), 3, dir);
    entering = false;
    IdType next;
    Propagate(crystal, 1, 1, float_bf_t(dir), float_bf_t(point), float_bf_t(&unit), id_bf_t(&face), float_bf_t(pos),
              id_bf_t(&next));
    if (next == kInvalidId) {
      return false;
    }
    face = next;
    std::copy_n(pos, 3, point);
  }
  return false;
}

bool Contains(prism::Range range, float x) {
  return x >= range.lo && x <= range.hi;
}

void CheckSupport(const Scene& s, const prism::Path& path, float n) {
  analytic::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  analytic::FaceNormalTable normals;
  analytic::FacePolygonTable polygons;
  ASSERT_EQ(analytic::BuildFaceNormals(shape, &normals, &polygons), analytic::Status::kOk);
  std::vector<int> faces;
  for (auto word = path.polygons; word; word >>= 4) {
    faces.push_back(s.crystal.GetFn((word & 15u) - 1));
  }
  int slots[prism::kMaxHits];
  const int len = static_cast<int>(faces.size());
  ASSERT_EQ(analytic::ResolveFaceSequence(normals, faces.data(), len, slots), analytic::Status::kOk);
  analytic::Corridor corridor(normals, polygons, slots, len);
  const int entry = faces.front() - 3;
  const double nx = kHexFaceCos[entry], ny = kHexFaceSin[entry];
  ASSERT_FLOAT_EQ(path.nx, static_cast<float>(nx));
  ASSERT_FLOAT_EQ(path.ny, static_cast<float>(ny));
  int directions = 0, points = 0;
  // Coarse air disk plus both signs of the rare side-to-basal band. Neither
  // grid is derived from the proposal, so shrinking it cannot hide the loss.
  for (int grid = 0; grid < (len == 5 ? 2 : 1); ++grid) {
    for (int i = -10; i < 10; ++i) {
      const float z = grid == 0 ? (i + 0.5f) / 10 : std::copysign(.834f + .004f * std::abs(i + .5f), i + .5f);
      for (int j = -10; j < 10; ++j) {
        const float t = grid == 0 ? (j + .5f) / 10 : std::copysign(.487f + .005f * std::abs(j + .5f), j + .5f);
        const double x2 = 1. - double(z) * z - double(t) * t;
        if (x2 <= 0) {
          continue;
        }
        const double x = -std::sqrt(x2);
        const double u[] = { x * nx - t * ny, x * ny + t * nx, z };
        const bool covered =
            Contains(prism::ZRange(path, n), path.z_sign < 0 ? -z : z) && Contains(prism::TRange(path, n, z), t);
        if (corridor.OverlapMargin(u, n) > 0) {
          ++directions;
          if (!covered) {
            ADD_FAILURE() << "lost direction z=" << z << " t=" << t;
          }
        }
        const auto yr = prism::YRange(path, n, z, t);
        // Probe outside each proposed edge as well as across the full face.
        for (float y :
             { -.245f, -.225f, -.145f, -.041f, .041f, .145f, .225f, .245f, yr.lo - .00005f, yr.hi + .00005f }) {
          if (std::abs(y) >= prism::kHalfWidth) {
            continue;
          }
          const auto band = prism::HeightRange(path, 1, n, z, t, y);
          for (float h : { -.42f, -.16f, .08f, .29f, .47f }) {
            float dir[] = { float(u[0]), float(u[1]), z };
            float p[] = { float(prism::kApothem * nx - y * ny), float(prism::kApothem * ny + y * nx), h };
            if (Follows(s.crystal, path.polygons, n, dir, p)) {
              ++points;
              if (!covered || !Contains(yr, y) || !Contains(band, z < 0 ? -h : h)) {
                ADD_FAILURE() << "lost point " << z << ' ' << t << ' ' << y << ' ' << h;
              }
            }
          }
        }
      }
    }
  }
  EXPECT_GT(directions, 0);
  EXPECT_GT(points, 0);
}

TEST(LampPathPlan, ProposalContainsIndependentCorridorAndCpuHits) {
  for (const auto& path : std::vector<std::vector<IdType>>{
           { 3, 1, 5, 8, 2 }, { 3, 5 }, { 3, 1, 6 }, { 3, 5, 7, 1, 3, 5 }, { 3, 5, 7, 3, 5, 7, 3 } }) {
    Scene s(path);
    if (const auto* error = s.Build()) {
      ADD_FAILURE() << error;
      continue;
    }
    CheckOrbit(s);
    for (uint32_t i = 0; i < s.plan.count; ++i) {
      SCOPED_TRACE(s.plan.paths[i].polygons);
      for (float wl : { 410.f, 710.f }) {
        CheckSupport(s, s.plan.paths[i], s.crystal.GetRefractiveIndex(wl));
      }
    }
  }
}

TEST(LampPathPlan, HeightUsesMixtureDensityAndKeepsFullSupport) {
  // A vertical unfolded segment one unit inwards. With z/normal=3/4,
  // the band switches ends after a basal reflection.
  prism::Path path{};
  path.sides = 1;
  path.bounds[0][0] = path.bounds[0][2] = -1;
  path.bounds[0][1] = -.25f;
  path.bounds[0][3] = .25f;
  const auto band = prism::HeightRange(path, 1, 1.25f, -.75f, 0, 0);
  EXPECT_FLOAT_EQ(band.lo, -.5f);
  EXPECT_NEAR(band.hi, -.25f + prism::kGuard, 1e-6f);
  path.basal_before[0] = 1;
  const auto reflected = prism::HeightRange(path, 1, 1.25f, .75f, 0, 0);
  EXPECT_NEAR(reflected.lo, -.25f - prism::kGuard, 1e-6f);
  EXPECT_FLOAT_EQ(reflected.hi, .5f);

  int outside = 0, full_inside = 0;
  for (uint32_t i = 0; i < 4096; ++i) {
    lm_pcg::PcgStream rng{ 51, i, 0 };
    auto branch = rng;
    float h;
    const float weight = dv::DrawLampHeight(band, 1, rng, h);
    EXPECT_LE(std::abs(h), .5f);
    if (h > band.hi) {
      ++outside;
      EXPECT_FLOAT_EQ(weight, 32);
    } else {
      full_inside += lm_pcg::pcg_uniform(branch) < 1.f / 32;
      EXPECT_NEAR(weight, 32 / (1 + 31 / (band.hi - band.lo)), 1e-6);
    }
  }
  EXPECT_GT(outside, 0);
  EXPECT_GT(full_inside, 0);
  for (auto cut : { prism::Range{ .4f, -.1f }, prism::Range{ 0, .5f * prism::kGuard } }) {
    lm_pcg::PcgStream rng{ 53, 1, 0 };
    auto reference = rng;
    float h;
    EXPECT_FLOAT_EQ(dv::DrawLampHeight(cut, 2, rng, h), 2);
    EXPECT_FLOAT_EQ(h, 2 * dv::OpenUniform(reference) - 1);
  }
}

// End-to-end check of the shared draw, including the reciprocal proposal
// density. Undo A_proj/(S/2) to recover the old uniform-sphere hit probability.
// Reproduce the 32^3 midpoint count with test/support/lamp_31582_oracle.py.
// This is a geometry count before Fresnel attenuation.
void CheckGeometricMeasure(bool guide_height) {
  Scene s({ 3, 1, 5, 8, 2 });
  ASSERT_EQ(s.Build(), nullptr);
  constexpr uint32_t kDraws = 131072;
  double sum = 0;
  for (uint32_t i = 0; i < kDraws; ++i) {
    lm_pcg::PcgStream rng{ 1387, i, 0 };
    const float n = s.crystal.GetRefractiveIndex(380.f + (i % 64 + .5f) * 6.25f);
    float d[3]{}, p[3]{};
    uint32_t word = 0;
    const float weight = dv::SampleLampPath(s.plan, n, rng, d, p, word, guide_height);
    if (!word) {
      if (weight != 0) {
        ADD_FAILURE() << "miss has weight";
      }
      continue;
    }
    const auto polygon = prism::EntryPolygon(word);
    if (polygon >= 8 || weight <= 0) {
      ADD_FAILURE() << "invalid directed root";
      continue;
    }
    const float* normal = s.crystal.GetPolygonFaceNormal() + 3 * polygon;
    const float radial = normal[0] * p[0] + normal[1] * p[1];
    if (std::abs(radial - prism::kApothem) > 1e-6f || std::abs(p[2]) > .5f) {
      ADD_FAILURE() << "off entry face";
      continue;
    }
    double projected = 1.5 * prism::kApothem * std::abs(d[2]);
    for (int j = 0; j < 6; ++j) {
      projected += .5 * std::max(0., -kHexFaceCos[j] * d[0] - kHexFaceSin[j] * d[1]);
    }
    if (Follows(s.crystal, word, n, d, p)) {
      sum += weight * 1.5 * (1 + prism::kApothem) / projected;
    }
  }
  // Roughly 16k hits; allow 6% for MC noise and the discretized wavelength pool.
  EXPECT_NEAR(sum * 2e8 / kDraws, 402.55, 24.);
  EXPECT_EQ(prism::EntryPolygon(0), 0xffffffffu);
}

TEST(LampPathPlan, DrawRecoversOrdinaryGeometricMeasure) {
  CheckGeometricMeasure(false);
  CheckGeometricMeasure(true);
}

TEST(PrismPathGeometry, PhysicalPreconditionsDoNotImposeCallerAspectRatios) {
  Scene s({ 3, 5 });
  const auto check_height = [&](float h) {
    s.prism.h_ = { DistributionType::kNoRandom, h, 0 };
    float height = -7;
    ASSERT_EQ(CheckRegularPrism(s.prism, s.crystal, s.pool, height), nullptr);
    EXPECT_EQ(height, std::abs(h));
    if (std::abs(h) < .05f || std::abs(h) > 5.f) {
      EXPECT_STREQ(s.Build(), "height outside [0.05,5]");
      EXPECT_EQ(s.plan.count, 0u);
    } else {
      ASSERT_EQ(s.Build(), nullptr);
    }
  };
  for (float h : { .04f, .05f, 5.f, 5.1f, -1.f }) {
    check_height(h);
  }
  for (float h : { 0.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() }) {
    s.prism.h_.center = h;
    float height;
    EXPECT_STREQ(CheckRegularPrism(s.prism, s.crystal, s.pool, height), "requires finite nonzero prism height");
  }
}

TEST(PrismPathGeometry, LiteralUnfoldingMatchesDispatchWithoutASampler) {
  const auto check_literal = [](const std::vector<IdType>& labels) {
    Scene s(labels);
    s.filter.symmetry_ = sym::kSymNone;
    ASSERT_EQ(s.Build(), nullptr);
    ASSERT_EQ(s.plan.count, 1u);
    prism::Path literal{};
    ASSERT_TRUE(UnfoldPrismPath(labels, s.crystal, literal));
    EXPECT_EQ(literal.polygons, s.plan.paths[0].polygons);
    EXPECT_EQ(literal.sides, s.plan.paths[0].sides);
    EXPECT_EQ(literal.sin_lo, s.plan.paths[0].sin_lo);
    EXPECT_EQ(literal.sin_hi, s.plan.paths[0].sin_hi);
    EXPECT_EQ(literal.z_sign, s.plan.paths[0].z_sign);
    EXPECT_EQ(literal.basal_exit, s.plan.paths[0].basal_exit);
  };
  for (const auto& labels : std::vector<std::vector<IdType>>{ { 3, 5 }, { 3, 1, 6 }, { 3, 1, 5, 8, 2 } }) {
    check_literal(labels);
  }
  EXPECT_EQ(sizeof(prism::Path), 152u);
  EXPECT_EQ(sizeof(prism::PathSet), 3656u);
  EXPECT_EQ(prism::EntryPolygon(0), 0xffffffffu);
}

TEST(LampPathPlan, UnsupportedDispatchClearsPreviousLiteralSet) {
  Scene s({ 3, 5 });
  ASSERT_EQ(s.Build(), nullptr);
  auto reject = [&](const CrystalParam& param, DeviceFilterDesc filter, size_t populations = 1, bool injected = false) {
    s.plan.count = 1;
    EXPECT_NE(MakeLampPlan(param, s.crystal, filter, s.pool, populations, injected, s.plan), nullptr);
    EXPECT_EQ(s.plan.count, 0u);
  };
  const auto f = s.Descriptor();
  reject(s.prism, f, 2);
  reject(s.prism, f, 1, true);
  reject(PyramidCrystalParam{}, f);
  auto prism = s.prism;
  prism.h_.type = DistributionType::kUniform;
  reject(prism, f);
  prism = s.prism;
  prism.sync_group_[0] = prism.sync_group_[kShapeScalarFace0] = 1;
  reject(prism, f);
  prism = s.prism;
  prism.d_[1].center = .9f;
  reject(prism, f);
  prism = s.prism;
  for (float h : { .04f, 5.1f }) {
    prism.h_.center = h;
    reject(prism, f);
  }
  auto desc = f;
  desc.action = 1;
  reject(s.prism, desc);
  desc = f;
  desc.type = kDeviceFilterTypeComplex;
  reject(s.prism, desc);
  desc = f;
  desc.canonical_bytes[0] = 1;
  reject(s.prism, desc);
  desc = f;
  desc.canonical_bytes[1] = 9;
  reject(s.prism, desc);
  desc = f;
  desc.fn_period = -1;
  reject(s.prism, desc);
  desc = f;
  for (int len : { 1, 8 }) {
    desc.canonical_len = static_cast<uint8_t>(len);
    reject(s.prism, desc);
  }
  s.pool.push_back(s.pool.front());
  for (float n : { 1.2f, 1.4f }) {
    s.pool.back().n_idx = n;
    reject(s.prism, f);
  }
  s.pool.clear();
  reject(s.prism, f);
}
}  // namespace
}  // namespace lumice
