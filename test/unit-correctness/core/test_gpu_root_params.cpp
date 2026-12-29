#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>

#include "config/light_config.hpp"
#include "core/axis_density_cache.hpp"
#include "core/backend/divergent_params.hpp"
#include "core/backend/gpu_root_params.hpp"

namespace lumice {
namespace {
// Frozen parent host builder is an independent field-by-field oracle.
lm_pcg::GenRootKernelParams ParentTransit(const AxisDistribution& axis_dist, uint32_t tri_count, uint32_t num_rays) {
  lm_pcg::GenRootKernelParams gp{};
  gp.tri_count = tri_count;
  gp.num_rays = num_rays;


  gp.sun_lon = 0.0f;
  gp.sun_lat = 0.0f;
  gp.sun_half_angle = 0.0f;
  gp.wl_pool_size = 1u;


  auto decision = lat_path::SelectLatPath(axis_dist);


  float lat_mean_rad = axis_dist.latitude_dist.center * math::kDegreeToRad;
  float lat_std_rad = axis_dist.latitude_dist.spread * math::kDegreeToRad;

  gp.lat_path = lat_path::ToWireValue(decision.kind);
  gp.lat_dist_type = static_cast<uint32_t>(axis_dist.latitude_dist.type);
  gp.lat_mean_rad = lat_mean_rad;
  gp.lat_std_rad = lat_std_rad;
  gp.lat_rejection_m = decision.rejection_m;


  gp.lat_lut_n = (decision.kind == lat_path::LatPathKind::kLutInverseCdf) ? LatLut::kNodes : 0u;

  gp.az_type = static_cast<uint32_t>(axis_dist.azimuth_dist.type);
  gp.az_mean_rad = axis_dist.azimuth_dist.center * math::kDegreeToRad;
  gp.az_std_rad = axis_dist.azimuth_dist.spread * math::kDegreeToRad;
  gp.az_pad = 0.0f;

  gp.roll_type = static_cast<uint32_t>(axis_dist.roll_dist.type);
  gp.roll_mean_rad = axis_dist.roll_dist.center * math::kDegreeToRad;
  gp.roll_std_rad = axis_dist.roll_dist.spread * math::kDegreeToRad;
  gp.roll_pad = 0.0f;


  gp.alloc_correction = 1.0f;
  return gp;
}


lm_pcg::GenRootKernelParams ParentGen(const AxisDistribution& axis_dist, uint32_t tri_count, uint32_t num_rays,
                                      const SunParam& sun, uint32_t wl_pool_size) {
  lm_pcg::GenRootKernelParams gp = ParentTransit(axis_dist, tri_count, num_rays);
  gp.sun_lon = (sun.azimuth_ + 180.0f) * math::kDegreeToRad;
  gp.sun_lat = -sun.altitude_ * math::kDegreeToRad;
  gp.sun_half_angle = (sun.diameter_ * 0.5f) * math::kDegreeToRad;
  gp.wl_pool_size = wl_pool_size;
  return gp;
}


TEST(GpuRootParams, ParentFieldsAndFreshDefaultsAcrossLatitudeTransitions) {
  for (auto type : { DistributionType::kUniform, DistributionType::kGaussian, DistributionType::kZigzag,
                     DistributionType::kLaplacian, DistributionType::kGaussianLegacy }) {
    for (float center : { -90.0f, -13.7f, 0.0f, 90.0f }) {
      for (float spread : { 0.0f, 0.001f, 3.0f, 90.0f, 360.0f }) {
        AxisDistribution axis;
        axis.latitude_dist = { type, center, spread };
        axis.azimuth_dist = { type, 23.75f, 70.0f };
        axis.roll_dist = { type, -31.2f, 12.0f };
        for (uint32_t count : { 1u, 64u }) {
          const auto expected = ParentTransit(axis, count, 131073u);
          auto actual = MakeGpuRootOrientationParams(axis, count, 131073u);
          actual.wl_pool_size = 1u;
          EXPECT_EQ(std::memcmp(&expected, &actual, sizeof(actual)), 0);
          SunParam sun{ 12.3f, -42.0f, 0.53f };
          const auto gen = ParentGen(axis, count, 131073u, sun, 64u);
          SetGpuIncidentCone(actual, sun, 64u);
          EXPECT_EQ(std::memcmp(&gen, &actual, sizeof(actual)), 0);
          actual.alloc_correction = 0.125f;
          actual.lat_lut_n = 123;
          actual = MakeGpuRootOrientationParams(axis, count, 1u);
          EXPECT_EQ(actual.alloc_correction, 1.0f);
          EXPECT_EQ(actual.gen_seed, 0u);
          EXPECT_EQ(actual.gen_ray_base_hi, 0u);
          EXPECT_EQ(actual.pool_shape_count, 0u);
          EXPECT_EQ(actual.divergent, 0u);
        }
      }
    }
  }
}

divergent::DeviceParams ParentDeviceDivergentParams(const LampParam& lamp, const AxisDistribution& axis,
                                                    lm_pcg::GenRootKernelParams proposal) {
  auto convert = [](const Distribution& d) -> divergent::DensityAxis {
    const double center = static_cast<double>(d.center) * math::kDegreeToRadD;
    const double spread = static_cast<double>(d.spread) * math::kDegreeToRadD;
    const float center_hi = static_cast<float>(center);
    const float spread_hi = static_cast<float>(spread);
    return { static_cast<uint32_t>(d.type), center_hi, spread_hi, static_cast<float>(center - center_hi),
             static_cast<float>(spread - spread_hi) };
  };
  const auto density = PreparedAxisDensity(axis);
  return { 0u,
           MakeDivergentLamp(lamp),
           MakeDivergentBeam(lamp),
           MakeDivergentMedium(lamp),
           DivergentOrientationSupport(axis),
           { convert(axis.azimuth_dist), convert(axis.latitude_dist), convert(axis.roll_dist),
             static_cast<float>(density.LatitudeNormalizer()) },
           proposal };
}

TEST(GpuRootParams, DivergentPackingMatchesParentIncludingResidualsAndProposal) {
  for (auto type : { DistributionType::kUniform, DistributionType::kGaussian, DistributionType::kGaussianLegacy,
                     DistributionType::kZigzag, DistributionType::kLaplacian }) {
    AxisDistribution axis;
    axis.azimuth_dist = { type, -31.23456f, 71.2345f };
    axis.latitude_dist = { type, 87.12345f, 1.23456f };
    axis.roll_dist = { type, 13.76543f, 17.89012f };
    LampParam lamp{ 15, 27, 20, .1f, 30, -1.f, 5.f, .01f, LampBeam{ 30, 45, 17 } };
    auto proposal = MakeGpuRootOrientationParams(axis, 12, 131073);
    proposal.gen_seed = 0x12345678;
    proposal.gen_ray_base_hi = 0x87654321;
    const auto expected = ParentDeviceDivergentParams(lamp, axis, proposal);
    const auto actual = MakeDeviceDivergentParams(lamp, axis, proposal);
    // Compare every field byte, excluding unspecified tail padding after proposal.
    constexpr size_t packed_size = offsetof(divergent::DeviceParams, proposal) + sizeof(actual.proposal);
    EXPECT_EQ(std::memcmp(&expected, &actual, packed_size), 0);
    EXPECT_NE(actual.density.latitude.center_lo, 0);
    EXPECT_NE(actual.density.latitude.spread_lo, 0);
  }
}

TEST(GpuRootParams, DensityHighLowIndependentOfIncidentProposal) {
  AxisDistribution axis;
  axis.latitude_dist = { DistributionType::kGaussian, 87.12345f, 1.23456f };
  auto gp = MakeGpuRootOrientationParams(axis, 12u, 4u);
  const auto a = MakeDeviceDivergentParams(LampParam{}, axis, gp);
  gp.lat_mean_rad = -3.0f;
  gp.gen_seed = 0x12345678u;
  gp.gen_ray_base_hi = 123u;
  const auto b = MakeDeviceDivergentParams(LampParam{}, axis, gp);
  EXPECT_EQ(std::memcmp(&a.density, &b.density, sizeof(a.density)), 0);
}
}  // namespace
}  // namespace lumice
