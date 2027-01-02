#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>

#include "config/light_config.hpp"
#include "config/raypath_color_config.hpp"
#include "core/axis_density_cache.hpp"
#include "core/backend/divergent_params.hpp"
#include "core/backend/gpu_root_params.hpp"
#include "core/backend/gpu_scene_pack.hpp"
#include "core/backend/lamp_sampling.hpp"
#include "core/trace_ops.hpp"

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

TEST(GpuScenePack, ByteRegionsRemainAlignedAndStableIncludingEmptyTables) {
  GpuPackedBytes bytes;
  const auto empty = bytes.Reserve(0);
  const auto odd = bytes.Append(std::vector<uint8_t>{ 1, 2, 3 });
  const std::vector<uint64_t> values{ 0x123456789abcdef0ull, 0xfedcba9876543210ull };
  const auto words = bytes.Append(values);
  const auto tail = bytes.Reserve(17);
  for (auto offset : { empty, odd, words, tail }) {
    EXPECT_EQ(offset % 16, 0u);
  }
  EXPECT_GE(odd, empty + 16u);
  EXPECT_GE(words, odd + 3u);
  EXPECT_GE(tail, words + values.size() * sizeof(uint64_t));
  EXPECT_EQ(bytes.data[odd + 2], 3u);
  std::vector<uint64_t> decoded(2);
  std::memcpy(decoded.data(), bytes.data.data() + words, values.size() * sizeof(uint64_t));
  EXPECT_EQ(decoded, values);
  EXPECT_THROW(bytes.Reserve(size_t{ UINT32_MAX } + 1u), std::length_error);
}

TEST(GpuScenePack, CrystalPoolKeepsPerInstanceGeometryAndLocalFaceNumbers) {
  const std::vector<Crystal> crystals{ Crystal::CreatePrism(.2f), Crystal::CreatePrism(1.7f) };
  GpuCrystalPack pack;
  for (const auto& crystal : crystals) {
    pack.Append(crystal, nullptr, 8);
  }
  ASSERT_EQ(pack.shapes.size(), 2u);
  EXPECT_GT(pack.shapes[1][0], 0u);
  EXPECT_GT(pack.shapes[1][2], 0u);
  for (size_t i = 0; i < crystals.size(); ++i) {
    const auto& crystal = crystals[i];
    const auto& shape = pack.shapes[i];
    EXPECT_EQ(shape[1], crystal.PolygonFaceCount());
    EXPECT_EQ(shape[3], detail::CountEntrySubTris(crystal.CfGeom()));
    for (size_t f = 0; f < shape[1]; ++f) {
      EXPECT_EQ(pack.poly_d[shape[0] + f], crystal.GetPolygonFaceDist()[f]);
      EXPECT_EQ(pack.poly_fn[shape[0] + f], crystal.GetFn(f));
      for (size_t axis = 0; axis < 3; ++axis) {
        EXPECT_EQ(pack.poly_n[3 * (shape[0] + f) + axis], crystal.GetPolygonFaceNormal()[3 * f + axis]);
      }
    }
    std::vector<detail::EntrySubTri> sub(shape[3]);
    detail::BuildEntrySubTris(crystal.CfGeom(), sub.data());
    for (size_t t = 0; t < shape[3]; ++t) {
      EXPECT_EQ(pack.tri_to_poly[shape[2] + t], sub[t].face_id);
      EXPECT_LT(pack.tri_to_poly[shape[2] + t], shape[1]);
      EXPECT_EQ(pack.tri_area[shape[2] + t], sub[t].area);
      for (size_t v = 0; v < 9; ++v) {
        EXPECT_EQ(pack.tri_vtx[9 * (shape[2] + t) + v], sub[t].v[v]);
      }
    }
  }
}

TEST(GpuScenePack, ComplexAndColorTablesShareFinalSubDescriptorIndices) {
  SceneConfig scene;
  auto& setting = scene.ms_.emplace_back().setting_.emplace_back();
  setting.crystal_.id_ = 7;
  for (auto& d : std::get<PrismCrystalParam>(setting.crystal_.param_).d_) {
    d.center = 1;
  }
  ComplexFilterParam complex;
  for (size_t i = 0; i < 11; ++i) {
    complex.filters_.push_back({ { kInvalidId, RaypathFilterParam{ { 3, 5 } } } });
    if (i % 2) {
      complex.filters_.back().push_back({ kInvalidId, RaypathFilterParam{ { 3, 6 } } });
    }
  }
  setting.filter_.param_ = complex;
  RaypathColorConfig color;
  ColorClassConfig cls;
  RaypathColorRef ref;
  ref.crystal_ = 7;
  cls.match_.push_back(ref);
  color.classes_.push_back(cls);
  const auto pack = BuildGpuFilterColorPack(&scene, &color, GetGlobalLogger());
  ASSERT_EQ(pack.filters.size(), 1u);
  EXPECT_EQ(pack.max_ci, 1u);
  EXPECT_EQ(pack.class_count, 1u);
  EXPECT_TRUE(pack.has_color_groups);
  const auto& physical = pack.filters[0];
  EXPECT_EQ(physical.type, kDeviceFilterTypeComplex);
  EXPECT_EQ(physical.or_clause_count, 11u);
  EXPECT_EQ(physical.sub_desc_start, 0u);
  EXPECT_EQ(physical.and_terms_start, 0u);
  ASSERT_GE(pack.and_term_counts.size(), 11u);
  for (size_t i = 0; i < 11; ++i) {
    EXPECT_EQ(pack.and_term_counts[i], 1 + i % 2);
  }
  const auto& painted = pack.colors[0];
  EXPECT_EQ(painted.type, kDeviceFilterTypeComplex);
  EXPECT_EQ(painted.sub_desc_start, 16u);
  EXPECT_EQ(painted.and_terms_start, 11u);
  EXPECT_LT(painted.sub_desc_start, pack.sub_descs.size());
  EXPECT_LT(painted.and_terms_start, pack.and_term_counts.size());
  EXPECT_LT(pack.component_bits[0], 64u);
  const auto empty = BuildGpuFilterColorPack(nullptr, nullptr, GetGlobalLogger());
  EXPECT_TRUE(empty.filters.empty());
  EXPECT_FALSE(empty.has_color_groups);
  EXPECT_EQ(empty.class_count, 0u);
}

TEST(LampPlanningGuards, OutputCompatibilityAndWavelengthProposalDomains) {
  SceneConfig scene;
  scene.light_source_.lamp_.emplace();
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  scene.max_hits_ = 8;
  auto& setting = scene.ms_.emplace_back().setting_.emplace_back();
  setting.crystal_proportion_ = 1;
  for (auto& d : std::get<PrismCrystalParam>(setting.crystal_.param_).d_) {
    d.center = 1;
  }
  setting.filter_.param_ = SimpleFilterParam{ NoneFilterParam{} };
  setting.filter_.action_ = FilterConfig::kFilterIn;
  setting.crystal_.axis_.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  setting.crystal_.axis_.roll_dist = { DistributionType::kUniform, 0, 360 };
  setting.crystal_.axis_.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  for (uint32_t bits = 0; bits < 64; ++bits) {
    const LampOutputContext output{ bits & 1u ? 2u : 1u, !(bits & 2u),         bool(bits & 4u),
                                    bool(bits & 8u),     bits & 16u ? 1u : 0u, bool(bits & 32u) };
    EXPECT_EQ(AllowsLampTransmission(scene, output), bits == 0);
    EXPECT_EQ(AllowsLampSingleExit(scene, output, false, false, divergent::Sampler::kPose), bits == 0);
    EXPECT_FALSE(AllowsLampSingleExit(scene, output, true, false, divergent::Sampler::kPose));
  }
  DeviceFilterDesc desc{};
  desc.type = kDeviceFilterTypeNone;
  desc.action = FilterConfig::kFilterIn;
  EXPECT_TRUE(UseOrdinaryLampCdf(scene, desc, true));
  EXPECT_TRUE(UseOrdinaryLampCdf(scene, desc, true, LampWavelengthProposal::kContinuousCpu));
  EXPECT_FALSE(UseOrdinaryLampCdf(scene, desc, false));
  desc.action = FilterConfig::kFilterOut;
  EXPECT_FALSE(UseOrdinaryLampCdf(scene, desc, true));
  desc.action = FilterConfig::kFilterIn;
  desc.type = kDeviceFilterTypeRaypath;
  EXPECT_FALSE(UseOrdinaryLampCdf(scene, desc, true));
  desc.type = kDeviceFilterTypeNone;
  scene.ms_.emplace_back();
  EXPECT_TRUE(UseOrdinaryLampCdf(scene, desc, true));
  EXPECT_FALSE(UseOrdinaryLampCdf(scene, desc, true, LampWavelengthProposal::kContinuousCpu));
  scene.light_source_.lamp_.reset();
  EXPECT_FALSE(UseOrdinaryLampCdf(scene, desc, true));
  EXPECT_FALSE(AllowsLampTransmission(scene, LampOutputContext{ 1, true }));
}
}  // namespace
}  // namespace lumice
