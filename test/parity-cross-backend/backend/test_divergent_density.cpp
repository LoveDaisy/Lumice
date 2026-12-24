#include <gtest/gtest.h>

#include <cmath>

#include "config/proj_config.hpp"
#include "config/render_config.hpp"
#include "core/axis_pose_density.hpp"
#include "core/backend/divergent_params.hpp"
#include "core/backend/trace_backend.hpp"
#include "core/math.hpp"
#include "core/simulator.hpp"
#if defined(__APPLE__)
#include "core/backend/metal_trace_backend.hpp"
#include "metal_test_helpers.hpp"
#endif
#if defined(LUMICE_CUDA_ENABLED)
#include "core/backend/cuda_trace_backend.hpp"
#endif

namespace lumice {
namespace {

TEST(DivergentDeviceDensity, WrappedFactorsAgreeWithIndependentDoubleHostAcrossLawsAndFoldSheets) {
  // Parameter-space endpoints are singular for zigzag. Test their interior and
  // exterior, not a float-vs-double decision at an ill-conditioned exact cusp.
  for (const auto type : { DistributionType::kUniform, DistributionType::kGaussian, DistributionType::kZigzag,
                           DistributionType::kLaplacian, DistributionType::kGaussianLegacy }) {
    for (const float spread : { 0.001f, 3.0f, 80.0f, 360.0f }) {
      AxisDistribution axis;
      axis.azimuth_dist = { type, 173.0f, spread };
      const auto params = MakeDeviceDivergentParams(LampParam{}, axis, {});
      const AxisPoseDensity host(axis);
      for (const bool flip : { false, true }) {
        for (int i = -19; i <= 19; ++i) {
          const float x =
              (173.0f + spread * (static_cast<float>(i) / 13.0f) + (flip ? 180.0f : 0.0f)) * math::kDegreeToRad;
          const double reference = host.AzimuthFactor(x, flip).value;
          const float actual = divergent::AngularDensityFactor(params.density.azimuth, x, flip);
          EXPECT_NEAR(actual, reference, 0.0003 * reference + 1e-30)
              << "type=" << static_cast<int>(type) << " spread=" << spread << " flip=" << flip << " x=" << x;
        }
      }
    }
  }
}

TEST(DivergentDeviceDensity, JointHaarDensityRetainsCorrelatedPoleFoldSheets) {
  for (const auto type : { DistributionType::kUniform, DistributionType::kGaussian, DistributionType::kZigzag,
                           DistributionType::kLaplacian, DistributionType::kGaussianLegacy }) {
    for (const float center : { -100.0f, 0.0f, 90.0f, 280.0f }) {
      AxisDistribution axis;
      axis.latitude_dist = { type, center, 32.0f };
      axis.azimuth_dist = { DistributionType::kGaussian, 20.0f, 65.0f };
      axis.roll_dist = { DistributionType::kLaplacian, -40.0f, 80.0f };
      const auto params = MakeDeviceDivergentParams(LampParam{}, axis, {});
      const AxisPoseDensity host(axis);
      for (int i = 0; i < 37; ++i) {
        const float lat = (-89.7f + 179.4f * static_cast<float>(i) / 36.0f) * math::kDegreeToRad;
        const float az = (-173.7f + static_cast<float>(i) * 13.13f) * math::kDegreeToRad;
        const float roll = (161.3f - static_cast<float>(i) * 7.37f) * math::kDegreeToRad;
        const double reference = host.EvaluateAngles(az, lat, roll).value;
        EXPECT_NEAR(divergent::DensityAngles(params.density, az, lat, roll), reference, reference * 0.0003 + 1e-25)
            << "type=" << static_cast<int>(type) << " latitude center=" << center << " lat=" << lat;
      }
    }
  }
}

TEST(DivergentDeviceDensity, IsotropicFactorAndReuseHaveAbsoluteAnchors) {
  AxisDistribution axis;
  axis.latitude_dist = axis.azimuth_dist = axis.roll_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  const auto params = MakeDeviceDivergentParams(LampParam{}, axis, {});
  for (int i = -89; i <= 89; ++i) {
    EXPECT_NEAR(divergent::DensityAngles(params.density, 0.37f, static_cast<float>(i) * math::kDegreeToRad, -0.82f),
                1.0f, 1e-6f);
  }
  EXPECT_EQ(divergent::kReuse, 4);
  lm_pcg::PcgStream rng{ 42u, 17u, 0u };
  for (int i = 0; i < 100; ++i) {
    const auto u = divergent::UniformIncident(rng);
    EXPECT_NEAR(divergent::Dot(u, u), 1.0f, 3e-7f);
  }
}

#if defined(__APPLE__) || defined(LUMICE_CUDA_ENABLED)
struct AllocationProbe {
  RayAllocationEntryTally tally;
  double landed;
};

template <class Backend>
AllocationProbe RunAllocationProbe(float distance, bool ordinary_d65) {
  SceneConfig scene{};
  scene.max_hits_ = 5;
  scene.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  LampParam lamp;
  lamp.altitude_ = 25.0f;
  lamp.distance_ = distance;
  scene.light_source_.lamp_ = lamp;
  scene.light_source_.spectrum_ = std::vector<WlParam>{ { 555.0f, 1.0f } };
  ScatteringSetting setting{};  // The pass-through filter needs a defined inclusive action.
  PrismCrystalParam prism;
  prism.h_ = { DistributionType::kNoRandom, 1.0f, 0.0f };
  for (auto& d : prism.d_) {
    d = { DistributionType::kNoRandom, 1.0f, 0.0f };
  }
  setting.crystal_.param_ = prism;
  setting.crystal_.axis_.latitude_dist = setting.crystal_.axis_.azimuth_dist =
      setting.crystal_.axis_.roll_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  if (ordinary_d65) {
    scene.light_source_.spectrum_ = IlluminantType::kD65;
    setting.crystal_.axis_.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  }
  setting.crystal_proportion_ = 7.25f;
  MsInfo ms;
  ms.prob_ = 0.0f;
  ms.setting_.push_back(setting);
  scene.ms_.push_back(ms);
  RenderConfig render{};
  render.lens_.type_ = LensParam::kDualFisheyeEqualArea;
  render.lens_.fov_ = 180.0f;
  render.resolution_[0] = 128;
  render.resolution_[1] = 64;
  RayAllocationSnapshot snapshot;
  snapshot.q = { { 1.0f } };
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 555.0f, 1.0f };
  spec.seed = 42;
  spec.ray_num = 8192;
  spec.ray_alloc = &snapshot;
  Backend backend;
  backend.BeginSession(spec);
  HostRayBatch roots{};
  roots.count = spec.ray_num;
  auto handle = backend.TraceLayer(RootRaySource::FromHost(roots));
  const auto tally = backend.GetLastBatchRayAllocationTally().at(0).at(0);
  std::vector<float> pixels(128 * 64 * 3);
  std::vector<XyzImageData> xyz{ { pixels.data(), 128, 64 } };
  std::vector<float> landed;
  backend.ReadbackXyzAccum(xyz, landed);
  backend.EndSession();
  return { tally, landed.at(0) };
}

template <class Backend>
void CheckAllocationDistanceLaw(bool ordinary_d65) {
  const auto a = RunAllocationProbe<Backend>(10.0f, ordinary_d65);
  const auto b = RunAllocationProbe<Backend>(20.0f, ordinary_d65);
  ASSERT_EQ(a.tally.rays, 8192u);
  ASSERT_EQ(b.tally.rays, a.tally.rays);
  ASSERT_GT(a.tally.sum_w, 0.0);
  ASSERT_GT(a.tally.sum_w2, 0.0);
  ASSERT_TRUE(std::isfinite(a.tally.sum_w2));
  // With no clipping/extinction, rescaling all lamp lengths by 2 leaves
  // placements unchanged and divides every event weight by 2. This independently
  // pins BOTH allocation moments, including the often-unobserved squared sum.
  EXPECT_NEAR(b.tally.sum_w / a.tally.sum_w, 0.5, 1e-5);
  EXPECT_NEAR(b.tally.sum_w2 / a.tally.sum_w2, 0.25, 1e-5);
  EXPECT_NEAR(a.tally.sum_w / a.landed, 1.0, 1e-4);
  EXPECT_NEAR(b.tally.sum_w / b.landed, 1.0, 1e-4);
}
#endif

#if defined(__APPLE__)
TEST(DivergentAllocation, MetalDeviceMomentsObeyDistanceScalingAndImageLedger) {
  if (metal_test::ShouldSkipMetalTests()) {
    GTEST_SKIP() << "Metal disabled";
  }
  CheckAllocationDistanceLaw<MetalTraceBackend>(false);
  CheckAllocationDistanceLaw<MetalTraceBackend>(true);
}
#endif
#if defined(LUMICE_CUDA_ENABLED)
TEST(DivergentAllocation, CudaDeviceMomentsObeyDistanceScalingAndImageLedger) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "CUDA unavailable";
  }
  CheckAllocationDistanceLaw<CudaTraceBackend>(false);
  CheckAllocationDistanceLaw<CudaTraceBackend>(true);
}
#endif

}  // namespace
}  // namespace lumice
