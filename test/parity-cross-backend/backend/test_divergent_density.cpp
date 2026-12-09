#include <gtest/gtest.h>

#include <cmath>

#include "core/axis_pose_density.hpp"
#include "core/divergent_sampler.hpp"
#include "core/math.hpp"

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

}  // namespace
}  // namespace lumice
