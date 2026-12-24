#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <nlohmann/json.hpp>
#include <numeric>
#include <thread>
#include <vector>

#include "config/config_manager.hpp"
#include "config/light_config.hpp"
#include "core/axis_density_cache.hpp"
#include "core/axis_pose_density.hpp"
#include "core/backend/cpu_trace_backend.hpp"
#include "core/backend/divergent_params.hpp"
#include "core/backend/lamp_sampling.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/def.hpp"
#include "core/divergent_sampler.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/ray_allocation.hpp"
#include "core/simulator.hpp"
#include "core/spectral_sampling.hpp"
#include "core/trace_ops.hpp"
#include "core/wl_stratifier.hpp"
#include "util/illuminant.hpp"
#include "util/queue.hpp"

namespace {
namespace dv = lumice::divergent;
using Json = nlohmann::json;

lumice::SceneConfig MakeLampScene() {
  const auto root = Json::parse(R"({"crystal":[{"id":1,"type":"prism","shape":{"height":1},
      "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
      "scene":{"ray_num":256,"max_hits":8,"light_source":{"type":"lamp","altitude":15,"azimuth":27,
      "distance":20,"radius":0,"range":0,"extinction":0,"spectrum":[{"wavelength":550,"weight":1}]},
      "scattering":[{"prob":0,"entries":[{"crystal":1,"proportion":1}]}]}})");
  return root.get<lumice::ConfigManager>().scene_;
}

struct RunOutput {
  std::vector<lumice::SimData> batches;
  lumice::RayBuffer history;
  std::vector<lumice::RayAllocationTally> tallies;
  std::vector<float> first_entry_heights;
};
void CaptureHistory(void* ctx, const lumice::RayBuffer& history) {
  auto& result = *static_cast<RunOutput*>(ctx);
  result.history = history;
  if (history.size_ > 0) {
    result.first_entry_heights.push_back(history[0].p_[2]);
  }
}
RunOutput RunScenes(std::initializer_list<lumice::SceneConfig> scenes, bool chain_ids, size_t physics_rays,
                    bool render = false, bool exclusive = false) {
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, 9137);
  simulator.SetAnalysisChainId(chain_ids, lumice::FilterConfig::kSymNone);
  RunOutput result;
  simulator.SetAllDataObserverForTest(CaptureHistory, &result);
  std::vector<std::shared_ptr<lumice::RayAllocationOnline>> online;
  for (const auto& scene : scenes) {
    lumice::SimBatch batch;
    batch.ray_num_ = scene.ray_num_;
    batch.physics_ray_num_ = physics_rays;
    if (render) {
      auto views = std::make_shared<std::vector<lumice::RenderConfig>>(1);
      views->front().resolution_[0] = 64;
      views->front().resolution_[1] = 32;
      batch.renders_ = views;
    }
    if (exclusive) {
      auto color = std::make_shared<lumice::RaypathColorConfig>();
      color->exclusive_ = true;
      batch.raypath_color_ = color;
    }
    batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
    if (scene.ray_allocation_ == lumice::SceneConfig::RayAllocationMode::kAdaptive) {
      batch.ray_alloc_online_ = std::make_shared<lumice::RayAllocationOnline>(scene);
      online.push_back(batch.ray_alloc_online_);
    }
    input->Emplace(std::move(batch));
  }
  input->Emplace(lumice::SimBatch{});
  std::thread worker([&] { simulator.Run(); });
  worker.join();
  for (const auto& tally : online) {
    result.tallies.push_back(tally->Cumulative());
  }
  while (!output->Empty()) {
    result.batches.push_back(output->Get());
  }
  return result;
}

RunOutput RunLamp(const lumice::SceneConfig& scene, bool chain_ids = false, size_t physics_rays = 0) {
  return RunScenes({ scene }, chain_ids, physics_rays);
}

double Mass(const lumice::SimData& data) {
  return std::accumulate(data.outgoing_w_.begin(), data.outgoing_w_.end(), 0.0);
}

// Integrate the independent pointwise BandSum formula over all sky angles:
// L = w/(2*pi*D*sin(alpha)*sin(delta)), 0<alpha<delta;
// dOmega = sin(alpha) dAlpha dPhi -> w*delta/(D*sin(delta)).
// This is exact for EACH captured event, so no seed/MC-convergence threshold is needed.
double IntegratedBandSum(const lumice::RayBuffer& history, double distance) {
  double total = 0;
  for (size_t i = 0; i < history.size_; ++i) {
    const auto& r = history[i];
    if (!r.IsOutgoing()) {
      continue;
    }
    const auto& root = history[r.root_ray_idx_];
    const double cx = static_cast<double>(root.d_[1]) * r.d_[2] - static_cast<double>(root.d_[2]) * r.d_[1];
    const double cy = static_cast<double>(root.d_[2]) * r.d_[0] - static_cast<double>(root.d_[0]) * r.d_[2];
    const double cz = static_cast<double>(root.d_[0]) * r.d_[1] - static_cast<double>(root.d_[1]) * r.d_[0];
    const double sd = std::sqrt(cx * cx + cy * cy + cz * cz);
    const double dot = static_cast<double>(root.d_[0]) * r.d_[0] + static_cast<double>(root.d_[1]) * r.d_[1] +
                       static_cast<double>(root.d_[2]) * r.d_[2];
    if (sd > 0) {
      total += r.w_ * std::atan2(sd, dot) / (distance * sd);
    }
  }
  return total;
}
}  // namespace

TEST(DivergentSimulator, IsotropicEventMassMatchesIntegratedBandSumIncludingOverheadLamp) {
  for (float altitude : { 15.0f, 90.0f }) {
    auto scene = MakeLampScene();
    scene.light_source_.lamp_->altitude_ = altitude;
    const auto result = RunLamp(scene);
    if (result.batches.size() != 1) {
      ADD_FAILURE() << "expected one wavelength batch";
      continue;
    }
    const auto& data = result.batches[0];
    EXPECT_EQ(data.root_ray_count_, scene.ray_num_);
    EXPECT_FLOAT_EQ(data.emitted_energy_, static_cast<float>(scene.ray_num_));
    EXPECT_GT(data.outgoing_w_.size(), 0u);
    const double expected = IntegratedBandSum(result.history, 20);
    EXPECT_NEAR(Mass(data), expected, expected * 3e-5);
    EXPECT_EQ(data.outgoing_d_.size(), 3 * data.outgoing_w_.size());
    for (size_t i = 0; i < data.outgoing_w_.size(); ++i) {
      EXPECT_TRUE(std::isfinite(data.outgoing_w_[i]));
      const auto* d = data.outgoing_d_.data() + 3 * i;
      EXPECT_NEAR(d[0] * d[0] + d[1] * d[1] + d[2] * d[2], 1, 2e-5);
    }
  }
}

TEST(DivergentSimulator, DirectedLampUsesFreshRootsForEachSpectrumEntryAndChargesEveryAttempt) {
  auto scene = MakeLampScene();
  scene.ray_num_ = 4096;
  auto& filter = scene.ms_[0].setting_[0].filter_;
  filter.action_ = lumice::FilterConfig::kFilterIn;
  const std::vector<lumice::IdType> literal{ 3, 1, 5, 8, 2 };
  filter.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ literal } };
  filter.symmetry_ = lumice::FilterConfig::kSymNone;
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 450, 1 }, { 650, 2 } };
  const auto result = RunLamp(scene, true);
  ASSERT_EQ(result.batches.size(), 2u);
  // Hold the optical index fixed: different indices can yield different
  // conditional heights even with an accidentally replayed proposal cursor.
  auto repeated = scene;
  repeated.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 450, 1 }, { 450, 1 } };
  const auto same_color = RunLamp(repeated);
  ASSERT_EQ(same_color.first_entry_heights.size(), 2u);
  EXPECT_NE(same_color.first_entry_heights[0], same_color.first_entry_heights[1]);
  const auto& blue = result.batches.front();
  const auto& red = result.batches.back();
  EXPECT_EQ(blue.curr_wl_, 450);
  EXPECT_EQ(red.curr_wl_, 650);
  EXPECT_EQ(blue.root_ray_count_, scene.ray_num_);
  EXPECT_EQ(red.root_ray_count_, scene.ray_num_);
  EXPECT_EQ(blue.emitted_energy_, 4096);
  EXPECT_EQ(red.emitted_energy_, 8192);
  ASSERT_EQ(blue.chain_id_table_delta_.size(), 1u);
  EXPECT_EQ(blue.chain_id_table_delta_[0].segment, literal);
  EXPECT_TRUE(red.chain_id_table_delta_.empty());
  for (const auto& batch : result.batches) {
    EXPECT_GT(Mass(batch), 0);
    EXPECT_EQ(batch.outgoing_chain_id_.size(), batch.outgoing_w_.size());
    for (auto id : batch.outgoing_chain_id_) {
      EXPECT_EQ(id, blue.chain_id_table_delta_[0].id);
    }
  }
  // Count distinct crystal exits before spatial reuse. The history observer
  // captures the last wavelength only. Every surviving root can exit once.
  std::vector<bool> seen(result.history.size_);
  size_t exits = 0;
  for (size_t i = 0; i < result.history.size_; ++i) {
    const auto& ray = result.history[i];
    if (ray.IsOutgoing()) {
      EXPECT_FALSE(seen.at(ray.root_ray_idx_));
      seen.at(ray.root_ray_idx_) = true;
      ++exits;
    }
  }
  EXPECT_GT(exits, 100u);
  EXPECT_LT(exits, scene.ray_num_);
  EXPECT_EQ(red.stochastic_orientation_sample_count_, exits * lumice::DivergentEventSampler::kReuse);
}

TEST(DivergentSimulator, DirectedIlluminantRemapsButExclusionKeepsTheStratifiedDraw) {
  auto scene = MakeLampScene();
  constexpr auto kType = lumice::IlluminantType::kA;
  scene.light_source_.spectrum_ = kType;
  scene.ray_num_ = 15 * 128 + 7;
  auto& filter = scene.ms_[0].setting_[0].filter_;
  filter.action_ = lumice::FilterConfig::kFilterIn;
  filter.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } };
  const auto directed = RunLamp(scene, true, 128);
  filter.action_ = lumice::FilterConfig::kFilterOut;
  const auto ordinary = RunLamp(scene, true, 128);
  ASSERT_EQ(directed.batches.size(), 16u);
  ASSERT_EQ(ordinary.batches.size(), 16u);

  lumice::Logger logger{ "Test" };
  std::vector<lumice::WlEntry> pool;
  lumice::ComputeWlPool(lumice::Crystal::CreatePrism(1), true, kType, 0, 0, lumice::ResolveWlPoolSize(logger), pool);
  const auto cdf = lumice::spectral::WavelengthCdf(pool, 1u << 24);
  lumice::RandomNumberGenerator rng(9137);
  lumice::WavelengthStratifier sequence;
  for (size_t i = 0; i < directed.batches.size(); ++i) {
    const auto u = sequence.NextUnit(rng);
    const auto& batch = directed.batches[i];
    EXPECT_FLOAT_EQ(batch.curr_wl_, lumice::spectral::SampleContinuousWavelength(cdf, u).wavelength);
    EXPECT_FLOAT_EQ(ordinary.batches[i].curr_wl_, 380 + 400 * u);
    const size_t roots = i == 15 ? 7 : 128;
    EXPECT_EQ(batch.root_ray_count_, roots);
    EXPECT_FLOAT_EQ(batch.emitted_energy_, roots * lumice::MeanIlluminantWeight(kType));
  }
}

TEST(DivergentSimulator, OrdinaryD65KeepsFullSupportAndCorrectsActualRootWeights) {
  constexpr auto kType = lumice::IlluminantType::kD65;
  constexpr unsigned kTickets = 1u << 24;
  lumice::Logger logger{ "Test" };
  const auto bins = lumice::ResolveWlPoolSize(logger);
  std::vector<lumice::WlEntry> pool;
  lumice::ComputeWlPool(lumice::Crystal::CreatePrism(1), true, kType, 0, 0, bins, pool);
  const auto cdf = lumice::spectral::WavelengthCdf(pool, kTickets);
  ASSERT_EQ(cdf.size(), bins + 1);
  ASSERT_EQ(cdf.front(), 0u);
  ASSERT_EQ(cdf.back(), kTickets);
  ASSERT_EQ(std::adjacent_find(cdf.begin(), cdf.end(), std::greater_equal<>()), cdf.end());
  for (size_t j = 0; j < bins; ++j) {
    const double width = cdf[j + 1] - cdf[j];
    const float u = static_cast<float>((cdf[j] + width * .5) / kTickets);
    const auto sample = lumice::spectral::SampleContinuousWavelength(cdf, u);
    EXPECT_NEAR(sample.wavelength, 380 + 400 * (j + .5) / bins, .001);
    EXPECT_NEAR(lumice::GetIlluminantSpd(kType, sample.wavelength) * sample.correction * width / kTickets * bins,
                lumice::GetIlluminantSpd(kType, sample.wavelength), 3e-5);
  }

  // Root history includes projected area. A unit-SPD control at the same
  // seed has identical incidence and thus the same geometric factor.
  auto scene = MakeLampScene();
  scene.ray_num_ = 1;
  scene.light_source_.spectrum_ = lumice::IlluminantType::kE;
  const auto unit = RunLamp(scene);
  scene.light_source_.spectrum_ = kType;
  const auto sampled = RunLamp(scene);
  ASSERT_GE(unit.history.size_, scene.ray_num_);
  ASSERT_GE(sampled.history.size_, scene.ray_num_);
  ASSERT_EQ(sampled.batches.size(), 1u);
  lumice::RandomNumberGenerator rng(9137);
  const double position = rng.GetUniform() * double(kTickets);
  const auto right = std::upper_bound(cdf.begin(), cdf.end(), position);
  const double width = *right - right[-1];
  const double bin = (right - cdf.begin() - 1) + (position - right[-1]) / width;
  const float wl = static_cast<float>(380 + 400 * bin / bins);
  EXPECT_FLOAT_EQ(sampled.batches.front().curr_wl_, wl);
  const float spd = lumice::GetIlluminantSpd(kType, wl);
  EXPECT_GT(unit.history[0].w_, 0);
  EXPECT_NEAR(sampled.history[0].w_ * width / kTickets * bins, unit.history[0].w_ * spd, 3e-5);
}

TEST(DivergentSimulator, OrdinaryD65SwitchesProposalWithDirectedLampsInOneRun) {
  using Type = lumice::IlluminantType;
  auto ordinary = MakeLampScene();
  ordinary.light_source_.spectrum_ = Type::kD65;
  ordinary.light_source_.lamp_->radius_ = .15f;
  ordinary.ray_num_ = 128 * 8 + 7;
  auto directed = ordinary;
  directed.light_source_.spectrum_ = Type::kA;
  directed.ms_[0].setting_[0].filter_.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } };

  const auto result = RunScenes({ ordinary, directed, ordinary }, false, 128);
  ASSERT_EQ(result.batches.size(), 27u);
  lumice::RandomNumberGenerator rng(9137);
  lumice::WavelengthStratifier sequence;
  lumice::Logger logger{ "Test" };
  size_t index = 0;
  for (auto type : { Type::kD65, Type::kA, Type::kD65 }) {
    std::vector<lumice::WlEntry> pool;
    lumice::ComputeWlPool(lumice::Crystal::CreatePrism(1), true, type, 0, 0, lumice::ResolveWlPoolSize(logger), pool);
    const auto cdf = lumice::spectral::WavelengthCdf(pool, 1u << 24);
    for (size_t j = 0; j < 9; ++j, ++index) {
      SCOPED_TRACE(index);
      const auto& batch = result.batches[index];
      EXPECT_FLOAT_EQ(batch.curr_wl_,
                      lumice::spectral::SampleContinuousWavelength(cdf, sequence.NextUnit(rng)).wavelength);
      const auto roots = j == 8 ? 7u : 128u;
      EXPECT_EQ(batch.root_ray_count_, roots);
      EXPECT_FLOAT_EQ(batch.emitted_energy_, roots * lumice::MeanIlluminantWeight(type));
    }
  }
}

TEST(DivergentSimulator, OrdinaryProposalLeavesOtherScenesUniform) {
  using Type = lumice::IlluminantType;
  auto scene = MakeLampScene();
  auto check_uniform = [](const lumice::SceneConfig& config) {
    const auto result = RunLamp(config);
    ASSERT_EQ(result.batches.size(), 1u);
    lumice::RandomNumberGenerator rng(9137);
    const float wl = 380 + 400 * rng.GetUniform();
    EXPECT_FLOAT_EQ(result.batches.front().curr_wl_, wl);
  };
  for (auto type : { Type::kA, Type::kE, Type::kD50, Type::kD55, Type::kD75 }) {
    scene.light_source_.spectrum_ = type;
    check_uniform(scene);
  }
  scene.light_source_.spectrum_ = Type::kD65;
  auto sun = scene;
  sun.light_source_.lamp_.reset();
  check_uniform(sun);
  auto layers = scene;
  layers.ms_.push_back(scene.ms_.front());
  check_uniform(layers);
  auto mixture = scene;
  mixture.ms_[0].setting_.push_back(scene.ms_[0].setting_.front());
  check_uniform(mixture);
  auto& filter = scene.ms_[0].setting_[0].filter_;
  filter.action_ = lumice::FilterConfig::kFilterOut;
  check_uniform(scene);
  filter.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } };
  check_uniform(scene);
  filter.action_ = lumice::FilterConfig::kFilterIn;
  filter.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 1, 3 } } };
  check_uniform(scene);  // Rejected basal entry must discard the candidate.
  filter.param_ = lumice::SimpleFilterParam{ lumice::EntryExitFilterParam{} };
  check_uniform(scene);
}

TEST(DivergentSimulator, SingleScatteringIgnoresContinuationProbabilityAndNeverTracesLayerTwo) {
  auto scene = MakeLampScene();
  const auto one = RunLamp(scene, true);
  const auto capacity = lumice::ComputeAllDataCapacity(scene, scene.ray_num_);
  scene.ms_[0].prob_ = 1;
  auto extra = scene.ms_[0];
  extra.setting_[0].crystal_.id_ = 99;
  scene.ms_.push_back(extra);
  EXPECT_EQ(lumice::ComputeAllDataCapacity(scene, scene.ray_num_), capacity);
  EXPECT_EQ(lumice::DeterministicCrystalCount(scene), 1u);
  const auto two = RunLamp(scene, true);
  ASSERT_EQ(one.batches.size(), 1u);
  ASSERT_EQ(two.batches.size(), 1u);
  EXPECT_EQ(two.batches[0].outgoing_w_, one.batches[0].outgoing_w_);
  EXPECT_EQ(two.batches[0].outgoing_d_, one.batches[0].outgoing_d_);
  EXPECT_EQ(two.batches[0].ray_seg_count_, one.batches[0].ray_seg_count_);
  EXPECT_EQ(two.batches[0].crystals_.size(), 1u);
  EXPECT_EQ(two.batches[0].deterministic_crystal_count_, 1u);
  EXPECT_EQ(two.batches[0].stochastic_orientation_sample_count_, one.batches[0].stochastic_orientation_sample_count_);
  const auto& ids = two.batches[0].outgoing_chain_id_;
  EXPECT_EQ(ids.size(), two.batches[0].outgoing_w_.size());
  EXPECT_EQ(ids, one.batches[0].outgoing_chain_id_);
  EXPECT_FALSE(two.batches[0].chain_id_table_delta_.empty());
  for (auto id : ids) {
    EXPECT_NE(id, lumice::ChainIdInterningTable::kRootChainId);
  }
}

TEST(DivergentSimulator, EmptySpatialSupportDoesNotConsumeAnalysisChainCapacity) {
  auto scene = MakeLampScene();
  auto& lamp = *scene.light_source_.lamp_;
  lamp.range_ = 1;
  lamp.z_min_ = 1000;
  lamp.z_max_ = 1001;
  const auto result = RunLamp(scene, true);
  ASSERT_EQ(result.batches.size(), 1u);
  EXPECT_EQ(result.batches[0].root_ray_count_, scene.ray_num_);
  EXPECT_TRUE(result.batches[0].outgoing_w_.empty());
  EXPECT_TRUE(result.batches[0].outgoing_chain_id_.empty());
  EXPECT_TRUE(result.batches[0].chain_id_table_delta_.empty());
}

TEST(DivergentSimulator, NarrowPlateColumnParryAndSmoothAzimuthProduceWeightedAnalyzableExits) {
  for (int family = 0; family < 3; ++family) {
    auto scene = MakeLampScene();
    scene.light_source_.lamp_->radius_ = 0.15f;
    auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
    axis.latitude_dist = { lumice::DistributionType::kGaussian, family == 0 ? 90.0f : 0.0f, 2 };
    if (family == 2) {
      axis.roll_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
    }
    axis.azimuth_dist = { lumice::DistributionType::kGaussian, 30, 50 };
    const auto result = RunLamp(scene, true);
    if (result.batches.size() != 1) {
      ADD_FAILURE() << "expected one wavelength batch";
      continue;
    }
    const auto& data = result.batches[0];
    EXPECT_GT(Mass(data), 0);
    EXPECT_EQ(data.outgoing_chain_id_.size(), data.outgoing_w_.size());
    for (auto w : data.outgoing_w_) {
      EXPECT_TRUE(std::isfinite(w));
      EXPECT_GT(w, 0);
    }
  }
}

TEST(DivergentSampler, DeviceNormalizersFollowFullCrystalRotationsAndReconfiguredWorkers) {
  const auto scene = MakeLampScene();
  const auto& lamp = *scene.light_source_.lamp_;
  auto rotate = [&](float center) {
    auto saved_axis = scene.ms_[0].setting_[0].crystal_.axis_;
    saved_axis.latitude_dist = { lumice::DistributionType::kGaussian, center, 2.0f };
    const auto saved = lumice::PreparedAxisDensity(saved_axis);
    const double normalizer = saved.LatitudeNormalizer();
    auto axis = scene.ms_[0].setting_[0].crystal_.axis_;
    // Reuse the same config storage across batches and then change one parameter on restart.
    for (float spread : { 1.0f, 1.0f, 3.0f, 1.0f }) {
      for (size_t i = 0; i < lumice::kMaxCrystalNum; ++i) {
        axis.latitude_dist = { lumice::DistributionType::kGaussian, center + static_cast<float>(i), spread };
        axis.azimuth_dist = { lumice::DistributionType::kGaussian, static_cast<float>(i), 30.0f };
        axis.roll_dist = { lumice::DistributionType::kGaussian, 0, 10.0f + spread };
        const lumice::AxisPoseDensity fresh(axis);
        const auto cached = lumice::PreparedAxisDensity(axis);
        EXPECT_EQ(cached.LatitudeNormalizer(), fresh.LatitudeNormalizer());
        EXPECT_EQ(cached.EvaluateAngles(.3, .2, .4).value, fresh.EvaluateAngles(.3, .2, .4).value);
        EXPECT_EQ(saved.LatitudeNormalizer(), normalizer);
        const auto params = lumice::MakeDeviceDivergentParams(lamp, axis, {});
        EXPECT_EQ(params.density.latitude_normalizer, static_cast<float>(fresh.LatitudeNormalizer()));
      }
    }
  };
  std::thread worker(rotate, 75.0f);
  rotate(10.0f);
  worker.join();
}

TEST(DivergentSampler, BeamAndNonuniformAzimuthIndependentlyDisableNativePose) {
  // Opposite vertical components give a = b = 20 / (2 * .8) = 12.5.
  // The tiny transverse component makes the two arithmetic paths observable
  // in sky.y without relying on a particular rounding or FMA convention.
  constexpr dv::Event event{ { -.8f, 1e-10f, .6f }, { -.8f, 0, -.6f }, 1 };
  const auto sample = [&](float range, bool beam, bool gaussian) {
    lumice::LampParam lamp{};
    lamp.distance_ = 20;
    lamp.range_ = range;
    if (beam) {
      lamp.beam_ = lumice::LampBeam{ 170, 90, 0 };
    }
    lumice::AxisDistribution axis;
    axis.azimuth_dist = gaussian ? lumice::Distribution{ lumice::DistributionType::kGaussian, 0, 60 } :
                                   lumice::Distribution{ lumice::DistributionType::kUniform, 0, 360 };
    const lumice::DivergentEventSampler sampler(lamp, axis);
    EXPECT_EQ(sampler.Kind(), dv::Sampler::kPose);
    lumice::RandomNumberGenerator rng(123);
    lumice::RandomNumberGenerator::GetInstance().SetSeed(987);
    const auto result = sampler.Sample(event, rng);
    EXPECT_EQ(result.count, sampler.kReuse);
    std::array<float, lumice::DivergentEventSampler::kReuse> y{};
    for (int i = 0; i < sampler.kReuse; ++i) {
      y[i] = result.placements[i].sky.y;
    }
    return y;
  };

  // A range just beyond b independently forces compensated replay without
  // removing any placements. Verify the unguarded control can distinguish it.
  const auto compensated = sample(12.5005f, false, false);
  EXPECT_NE(sample(0, false, false), compensated);
  EXPECT_EQ(sample(0, true, false), compensated);
  EXPECT_EQ(sample(0, false, true), compensated);
}

TEST(DivergentSampler, ClosedAzimuthDensityIncludesTwoPiAndTheLatitudeFoldSheet) {
  for (bool flipped : { false, true }) {
    for (float radius : { 0.0f, 0.15f }) {
      auto scene = MakeLampScene();
      auto lamp = *scene.light_source_.lamp_;
      lamp.radius_ = radius;
      auto axis = scene.ms_[0].setting_[0].crystal_.axis_;
      axis.latitude_dist = { lumice::DistributionType::kUniform, flipped ? 110.0f : 30.0f, 10 };
      axis.roll_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
      lumice::DivergentEventSampler uniform(lamp, axis);
      axis.azimuth_dist = { lumice::DistributionType::kGaussian, 30, 50 };
      lumice::DivergentEventSampler gaussian(lamp, axis);
      EXPECT_EQ(uniform.Kind(), dv::Sampler::kPose);
      const dv::Event event{ { 0, 1, 0 }, { 0, 0, -1 }, 1 };
      lumice::RandomNumberGenerator rng_a(123), rng_b(123);
      lumice::RandomNumberGenerator::GetInstance().SetSeed(987);
      const auto a = uniform.Sample(event, rng_a);
      lumice::RandomNumberGenerator::GetInstance().SetSeed(987);
      const auto b = gaussian.Sample(event, rng_b);
      // The Gaussian azimuth law forces compensated closure. Retrying a sphere
      // must reuse the same three variates and leave the next draw untouched.
      EXPECT_EQ(rng_a.GetUniform(), rng_b.GetUniform());
      EXPECT_GT(a.count, 0);
      EXPECT_EQ(a.count, b.count);
      const double sigma = 50 * lumice::math::kDegreeToRadD;
      const double mean = 30 * lumice::math::kDegreeToRadD;
      for (int i = 0; i < std::min(a.count, b.count); ++i) {
        const auto& p = a.placements[i];
        const double azimuth = std::atan2(p.pose.m[5], p.pose.m[2]) - (flipped ? lumice::math::kPiD : 0);
        double wrapped = 0;
        for (int image = -4; image <= 4; ++image) {
          const double x = (azimuth - mean + image * lumice::math::kTwoPi) / sigma;
          wrapped += std::exp(-0.5 * x * x);
        }
        const double factor = std::sqrt(lumice::math::kTwoPi) / sigma * wrapped;
        EXPECT_NEAR(b.placements[i].weight, p.weight * factor, p.weight * factor * 2e-5);
        EXPECT_FLOAT_EQ(b.placements[i].sky.x, p.sky.x);
        EXPECT_FLOAT_EQ(b.placements[i].sky.y, p.sky.y);
        EXPECT_FLOAT_EQ(b.placements[i].sky.z, p.sky.z);
      }
    }
  }
}

TEST(DivergentSampler, WideToroidEvaluatesSmoothAzimuthOnTheReconstructedWorldPose) {
  auto scene = MakeLampScene();
  auto lamp = *scene.light_source_.lamp_;
  lamp.radius_ = 0.15f;
  auto axis = scene.ms_[0].setting_[0].crystal_.axis_;
  lumice::DivergentEventSampler uniform(lamp, axis);
  axis.azimuth_dist = { lumice::DistributionType::kGaussian, 30, 50 };
  lumice::DivergentEventSampler gaussian(lamp, axis);
  EXPECT_EQ(gaussian.Kind(), dv::Sampler::kToroid);
  axis.roll_dist = { lumice::DistributionType::kGaussian, 20, 80 };
  const lumice::AxisPoseDensity fresh(axis);
  const lumice::DivergentEventSampler rolled(lamp, axis);
  // Force eviction before drawing: already constructed samplers must retain their own laws.
  for (size_t i = 0; i < lumice::kMaxCrystalNum; ++i) {
    axis.roll_dist.center = static_cast<float>(i);
    lumice::MakeDeviceDivergentParams(lamp, axis, {});
  }
  const dv::Event event{ { 1, 0, 0 }, { 0, 1, 0 }, 1 };
  lumice::RandomNumberGenerator rng_a(456), rng_b(456), rng_c(456);
  const auto a = uniform.Sample(event, rng_a);
  const auto b = gaussian.Sample(event, rng_b);
  const auto c = rolled.Sample(event, rng_c);
  ASSERT_EQ(a.count, lumice::DivergentEventSampler::kReuse);
  ASSERT_EQ(b.count, a.count);
  ASSERT_EQ(c.count, a.count);
  for (int i = 0; i < a.count; ++i) {
    const auto& p = a.placements[i];
    const double azimuth = std::atan2(p.pose.m[5], p.pose.m[2]);
    const double sigma = 50 * lumice::math::kDegreeToRadD;
    double wrapped = 0;
    for (int image = -4; image <= 4; ++image) {
      const double x = (azimuth - 30 * lumice::math::kDegreeToRadD + image * lumice::math::kTwoPi) / sigma;
      wrapped += std::exp(-0.5 * x * x);
    }
    const double expected = p.weight * std::sqrt(lumice::math::kTwoPi) / sigma * wrapped;
    EXPECT_NEAR(b.placements[i].weight, expected, expected * 2e-5);
    EXPECT_FLOAT_EQ(b.placements[i].sky.x, p.sky.x);
    const auto& r = p.pose.m;
    const double latitude = std::atan2(static_cast<double>(r[8]), std::hypot(static_cast<double>(r[6]), r[7]));
    const auto density = fresh.EvaluateAngles(azimuth, latitude, std::atan2(-r[7], r[6]));
    EXPECT_FLOAT_EQ(c.placements[i].weight, p.weight * static_cast<float>(density.value));
  }
}

TEST(DivergentSampler, SpatialClippingConicalBeamAndExtinctionUseClosedPhysicalPlacements) {
  auto scene = MakeLampScene();
  auto lamp = *scene.light_source_.lamp_;
  lamp.range_ = 100;
  lamp.z_min_ = -1.6f;
  lamp.z_max_ = 30;
  lamp.extinction_ = 0.01f;
  lamp.beam_ = lumice::LampBeam{ 70, 20, 90 };
  const auto axis = scene.ms_[0].setting_[0].crystal_.axis_;
  lumice::DivergentEventSampler sampler(lamp, axis);
  lumice::RandomNumberGenerator rng(42);
  const dv::Event event{ { 0, 0, 1 }, { 0.6f, 0, 0.8f }, 1 };
  const auto physical_lamp = lumice::MakeDivergentLamp(lamp);
  const auto beam = lumice::MakeDivergentBeam(lamp);
  int accepted = 0;
  for (int i = 0; i < 100; ++i) {
    const auto samples = sampler.Sample(event, rng);
    for (int j = 0; j < samples.count; ++j) {
      const auto& p = samples.placements[j];
      ++accepted;
      EXPECT_LE(p.b, lamp.range_);
      EXPECT_GE(p.b * p.sky.z, *lamp.z_min_);
      EXPECT_LE(p.b * p.sky.z, *lamp.z_max_);
      EXPECT_GE(dv::Dot(p.incident, dv::BeamAxis(physical_lamp, beam)), std::cos(beam.half_angle));
      const double expected =
          std::atan2(0.6, 0.8) / (20 * 0.6 * sampler.kReuse) * std::exp(-lamp.extinction_ * (p.a + p.b));
      EXPECT_NEAR(p.weight, expected, expected * 2e-5);
    }
  }
  EXPECT_GT(accepted, 0);
  lamp.z_min_ = 1000;
  lamp.z_max_.reset();
  lumice::DivergentEventSampler empty(lamp, axis);
  EXPECT_EQ(empty.Sample(event, rng).count, 0);
  lumice::CpuTraceBackend backend;
  EXPECT_FALSE(backend.SupportsDivergent());
}

TEST(DivergentSimulator, CpuColumnResidualSelectionPreservesRootsAcrossTailBatches) {
  auto scene = MakeLampScene();
  scene.ray_num_ = 8195;
  scene.light_source_.spectrum_ = lumice::IlluminantType::kD65;
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.latitude_dist = { lumice::DistributionType::kGaussian, 0, 1 };
  axis.azimuth_dist = { lumice::DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  scene.ray_allocation_ = lumice::SceneConfig::RayAllocationMode::kAdaptive;
  const auto selected = RunScenes({ scene, scene }, false, 128, true);
  const auto analysis = RunScenes({ scene }, true, 128, true);
  size_t roots = 0, orientations = 0, full_orientations = 0;
  double energy = 0;
  double residual_mass = 0;
  for (const auto& batch : selected.batches) {
    roots += batch.root_ray_count_;
    residual_mass += Mass(batch);
    energy += batch.emitted_energy_;
    orientations += batch.stochastic_orientation_sample_count_;
    EXPECT_LE(batch.stochastic_orientation_sample_count_, 4 * batch.root_ray_count_ + 1);
    EXPECT_EQ(batch.outgoing_d_.size(), 3 * batch.outgoing_w_.size());
    EXPECT_EQ(batch.outgoing_component_.size(), batch.outgoing_w_.size());
    EXPECT_TRUE(std::all_of(batch.outgoing_component_.begin(), batch.outgoing_component_.end(),
                            [](auto component) { return component == 0; }));
  }
  for (const auto& batch : analysis.batches) {
    full_orientations += batch.stochastic_orientation_sample_count_;
  }
  EXPECT_EQ(roots, 2 * scene.ray_num_);
  EXPECT_EQ(selected.tallies.size(), 2u);
  for (const auto& tally : selected.tallies) {
    EXPECT_EQ(tally[0][0].rays, scene.ray_num_);
    EXPECT_GT(tally[0][0].sum_w, 0);
    EXPECT_GT(tally[0][0].sum_w2, 0);
  }
  EXPECT_GT(energy, 0);
  EXPECT_GT(residual_mass, 0);
  EXPECT_LT(orientations, 2 * full_orientations);
  EXPECT_EQ(selected.batches.back().root_ray_count_, 3u);
}

TEST(DivergentSimulator, CpuSingleExitPositivelyIdentifiesHorizontalColumnDomain) {
  auto scene = MakeLampScene();
  scene.light_source_.spectrum_ = lumice::IlluminantType::kD65;
  auto& crystal = scene.ms_[0].setting_[0].crystal_;
  crystal.axis_.latitude_dist = { lumice::DistributionType::kGaussian, 0, 1 };
  crystal.axis_.azimuth_dist = { lumice::DistributionType::kUniform, 0, 360 };
  crystal.axis_.roll_dist = crystal.axis_.azimuth_dist;
  const auto eligible = [](const auto& cfg) {
    const auto params =
        lumice::MakeDeviceDivergentParams(*cfg.light_source_.lamp_, cfg.ms_[0].setting_[0].crystal_.axis_, {});
    return lumice::SupportsCpuSingleExit(cfg, params.beam.enabled, dv::SelectSampler(params.lamp, params.support));
  };
  EXPECT_TRUE(eligible(scene));
  crystal.axis_.latitude_dist.center = 90;
  EXPECT_FALSE(eligible(scene));
  crystal.axis_.latitude_dist.center = 0;
  crystal.axis_.latitude_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
  EXPECT_FALSE(eligible(scene));
  crystal.axis_.latitude_dist = { lumice::DistributionType::kGaussian, 0, .49f };
  EXPECT_FALSE(eligible(scene));
  crystal.axis_.latitude_dist.spread = 2.01f;
  EXPECT_FALSE(eligible(scene));
  crystal.axis_.latitude_dist.spread = 1;
  crystal.axis_.roll_dist.spread = std::nextafter(360.f, 0.f);
  EXPECT_FALSE(eligible(scene));
  crystal.axis_.roll_dist.spread = 360;
  auto extra = scene.ms_[0].setting_[0];
  extra.crystal_proportion_ = 0;
  scene.ms_[0].setting_.push_back(extra);
  EXPECT_FALSE(eligible(scene));
}

TEST(DivergentSimulator, CpuEmptyExclusiveGroupsKeepAllExitsInBothAllocations) {
  for (const auto allocation :
       { lumice::SceneConfig::RayAllocationMode::kProportional, lumice::SceneConfig::RayAllocationMode::kAdaptive }) {
    SCOPED_TRACE(static_cast<int>(allocation));
    auto scene = MakeLampScene();
    scene.ray_num_ = 8195;
    scene.ray_allocation_ = allocation;
    scene.light_source_.spectrum_ = lumice::IlluminantType::kD65;
    auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
    axis.latitude_dist = { lumice::DistributionType::kGaussian, 0, 1 };
    axis.azimuth_dist = { lumice::DistributionType::kUniform, 0, 360 };
    axis.roll_dist = axis.azimuth_dist;
    const auto selected = RunScenes({ scene }, false, 128, true);
    const auto grouped = RunScenes({ scene }, false, 128, true, true);
    const auto orientations = [](const auto& result) {
      size_t count = 0;
      for (const auto& batch : result.batches) {
        count += batch.stochastic_orientation_sample_count_;
      }
      return count;
    };
    // One residual placement attempt per root is the single-exit upper bound.
    // Empty exclusive groups must still take the original all-exit route.
    EXPECT_LE(orientations(selected), 4 * scene.ray_num_ + selected.batches.size());
    EXPECT_GT(orientations(grouped), 4 * scene.ray_num_ + grouped.batches.size());
    size_t roots = 0;
    double residual_mass = 0;
    for (const auto& batch : grouped.batches) {
      roots += batch.root_ray_count_;
      residual_mass += Mass(batch);
    }
    EXPECT_EQ(roots, scene.ray_num_);
    EXPECT_GT(residual_mass, 0);
  }
}

namespace lumice {
namespace {
bool ParentSupportsSingleExit(const SceneConfig& scene, const dv::DeviceParams& params) {
  const auto* spectrum = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
  if (!spectrum || *spectrum != IlluminantType::kD65 || !HasSingleLampEntry(scene) || scene.max_hits_ > 8 ||
      params.beam.enabled || dv::SelectSampler(params.lamp, params.support) != dv::Sampler::kPose) {
    return false;
  }
  const auto& setting = scene.ms_.front().setting_.front();
  const auto* filter = std::get_if<SimpleFilterParam>(&setting.filter_.param_);
  if (!filter || !std::holds_alternative<NoneFilterParam>(*filter) ||
      setting.filter_.action_ != FilterConfig::kFilterIn) {
    return false;
  }
  const auto& crystal = setting.crystal_;
  const auto& axis = crystal.axis_;
  return std::holds_alternative<PrismCrystalParam>(crystal.param_) && IsDeterministic(crystal.param_) &&
         axis.IsAzRotationallySymmetric() && axis.IsRollRotationallySymmetric() &&
         axis.latitude_dist.type == DistributionType::kGaussian && axis.latitude_dist.Std() > 0;
}

// CPU placement is expensive enough to trade exit coverage for more roots per
// second only for horizontal columns. Independent transmission additionally
// validates the realized regular prism and medium before the caller enables it.
bool ParentSupportsCpuSingleExit(const SceneConfig& scene, const dv::DeviceParams& params) {
  if (!ParentSupportsSingleExit(scene, params)) {
    return false;
  }
  const auto& crystal = scene.ms_.front().setting_.front().crystal_;
  const auto& tilt = crystal.axis_.latitude_dist;
  const float height = std::abs(std::get<PrismCrystalParam>(crystal.param_).h_.Value());
  return crystal.axis_.azimuth_dist.spread == 360 && crystal.axis_.roll_dist.spread == 360 && tilt.center == 0 &&
         tilt.Std() >= 0.5f && tilt.Std() <= 2.0f && height >= 0.5f && height <= 2.0f;
}


TEST(DivergentSimulator, PreparedPhysicalFactsMatchParentEligibility) {
  auto baseline = MakeLampScene();
  baseline.light_source_.spectrum_ = IlluminantType::kD65;
  auto& base_axis = baseline.ms_[0].setting_[0].crystal_.axis_;
  base_axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  base_axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  base_axis.roll_dist = base_axis.azimuth_dist;
  const auto check = [](const SceneConfig& scene) {
    const auto& lamp = *scene.light_source_.lamp_;
    const auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
    if (AxisPoseDensityError(axis)) {
      EXPECT_THROW(MakeDeviceDivergentParams(lamp, axis, {}), std::invalid_argument);
      EXPECT_THROW((DivergentEventSampler{ lamp, axis }), std::invalid_argument);
      return;
    }
    const auto params = MakeDeviceDivergentParams(lamp, axis, {});
    const auto kind = dv::SelectSampler(params.lamp, params.support);
    EXPECT_EQ(SupportsSingleExit(scene, params.beam.enabled, kind), ParentSupportsSingleExit(scene, params));
    EXPECT_EQ(SupportsCpuSingleExit(scene, params.beam.enabled, kind), ParentSupportsCpuSingleExit(scene, params));
    if (kind != dv::Sampler::kUnsupported) {
      const DivergentEventSampler sampler(lamp, axis);
      EXPECT_EQ(sampler.Kind(), kind);
      EXPECT_EQ(sampler.HasBeam(), params.beam.enabled != 0);
      EXPECT_EQ(SupportsCpuSingleExit(scene, sampler.HasBeam(), sampler.Kind()),
                ParentSupportsCpuSingleExit(scene, params));
    } else {
      EXPECT_THROW((DivergentEventSampler{ lamp, axis }), std::invalid_argument);
    }
  };
  check(baseline);
  for (auto type : { DistributionType::kNoRandom, DistributionType::kUniform, DistributionType::kGaussian,
                     DistributionType::kGaussianLegacy, DistributionType::kZigzag, DistributionType::kLaplacian }) {
    for (int component = 0; component < 3; ++component) {
      for (float center : { 0.f, 30.f, 90.f }) {
        for (float spread : { 0.f, .49f, .5f, 1.f, 2.f, 2.01f, 15.f, 16.f, 360.f }) {
          auto scene = baseline;
          auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
          auto& dist = component == 0 ? axis.latitude_dist : component == 1 ? axis.roll_dist : axis.azimuth_dist;
          dist = { type, center, spread };
          check(scene);
        }
      }
    }
  }
  for (float radius : { 0.f, .1f }) {
    for (bool beam : { false, true }) {
      auto scene = baseline;
      auto& lamp = *scene.light_source_.lamp_;
      lamp.radius_ = radius;
      if (beam) {
        lamp.beam_ = LampBeam{ 30, 0, 0 };
      }
      check(scene);
    }
  }
  for (float altitude : { -90.f, -89.91f, -89.89f, 0.f, 89.89f, 89.91f, 90.f }) {
    auto scene = baseline;
    scene.light_source_.lamp_->altitude_ = altitude;
    check(scene);
  }
  for (float height : { -.5f, .49f, .5f, 1.f, 2.f, 2.01f }) {
    auto scene = baseline;
    std::get<PrismCrystalParam>(scene.ms_[0].setting_[0].crystal_.param_).h_.center = height;
    check(scene);
  }
  {
    auto scene = baseline;
    scene.ms_[0].setting_[0].crystal_.param_ = PyramidCrystalParam{};
    check(scene);
    scene = baseline;
    std::get<PrismCrystalParam>(scene.ms_[0].setting_[0].crystal_.param_).h_ = { DistributionType::kUniform, 1, .1f };
    check(scene);
    scene = baseline;
    scene.ms_[0].setting_[0].filter_.action_ = FilterConfig::kFilterOut;
    check(scene);
    scene = baseline;
    scene.ms_[0].setting_.push_back(scene.ms_[0].setting_.front());
    check(scene);
  }
  for (int hits : { 1, 8, 9 }) {
    auto scene = baseline;
    scene.max_hits_ = hits;
    check(scene);
  }
  auto scene = baseline;
  scene.light_source_.spectrum_ = IlluminantType::kA;
  check(scene);
}
}  // namespace
}  // namespace lumice
