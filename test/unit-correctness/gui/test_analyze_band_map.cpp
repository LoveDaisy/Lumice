#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <vector>

#include "analytic/axis_pose_density.hpp"
#include "analytic/band_sum.hpp"
#include "presenter/analyze_viewmodel.hpp"

namespace {
namespace a = lumice::analytic;
using lumice::presenter::SkyBrightnessMap;
using Vec = std::array<double, 3>;
constexpr Vec kZenith{ 0, 0, 1 };
constexpr LUMICE_AnalyzeAxisLaw kRandom{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };

struct Inputs {
  LUMICE_AnalyzePath* path = nullptr;
  LUMICE_AnalyzeDensity* density = nullptr;
  Inputs(std::vector<int> faces, const LUMICE_AnalyzeAxisLaw& law) {
    LUMICE_AnalyzeCrystal crystal{};
    crystal.height = 1;
    std::fill_n(crystal.face_distance, 6, 1.0);
    EXPECT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces.data(), static_cast<int>(faces.size()), 1.31, &path), LUMICE_OK);
    EXPECT_EQ(LUMICE_AnalyzeDensityCreate(&law, &density), LUMICE_OK);
  }
  ~Inputs() {
    LUMICE_AnalyzeDensityDestroy(&density);
    LUMICE_AnalyzePathDestroy(&path);
  }
};

LUMICE_AnalyzeSkyPixel HorizonPixel(double sign) {
  LUMICE_AnalyzeSkyPixel p{};
  p.centre[0] = sign;
  const double y[4] = { -0.05, 0.05, 0.05, -0.05 }, z[4] = { -0.1, -0.1, 0.1, 0.1 };
  for (int k = 0; k < 4; ++k) {
    const double n = std::hypot(1., y[k], z[k]);
    p.corners[k][0] = sign / n;
    p.corners[k][1] = y[k] / n;
    p.corners[k][2] = z[k] / n;
  }
  p.solid_angle = 4 * std::atan(0.005 / std::hypot(1., 0.05, 0.1));
  return p;
}

TEST(AnalyzeBandMap, LiteralSkyPixelsMatchIndependentLiFixture) {
  std::ifstream file(std::filesystem::path(LUMICE_LI_PARITY_FIXTURE_DIR) / "3-5__band_sum_random.json");
  ASSERT_TRUE(file);
  const auto fixture = nlohmann::json::parse(file);
  const auto& input = fixture.at("input");
  const auto& grid = input.at("pixels");
  std::vector<LUMICE_AnalyzeSkyPixel> pixels(grid.at("centre").size());
  auto sight = [](const auto& direction, double* out) {
    for (int i = 0; i < 3; ++i) {
      out[i] = -direction.at(i).template get<double>();
    }
  };
  Vec sun{};
  sight(input.at("incident_direction"), sun.data());
  for (size_t i = 0; i < pixels.size(); ++i) {
    sight(grid.at("centre").at(i), pixels[i].centre);
    for (int k = 0; k < 4; ++k) {
      sight(grid.at("corners").at(i).at(k), pixels[i].corners[k]);
    }
    pixels[i].solid_angle = grid.at("solid_angle").at(i);
  }
  SkyBrightnessMap map;
  const int samples = input.at("sample").at("n");
  {
    Inputs args(input.at("faces").get<std::vector<int>>(), kRandom);
    ASSERT_EQ(map.Query(args.path, args.density, sun, samples, pixels), LUMICE_OK);
  }
  const auto view = map.View();
  ASSERT_TRUE(view);
  ASSERT_EQ(view->pixel_count, static_cast<int>(pixels.size()));
  ASSERT_NE(view->brightness, nullptr);
  EXPECT_EQ(view->completed_samples, samples);
  EXPECT_FALSE(view->pinned || view->truncated || view->rank_zero);
  const double rel = fixture.at("tolerance").at("value_relative").at("value");
  for (size_t i = 0; i < pixels.size(); ++i) {
    const auto& oracle = fixture.at("expected").at("pixels").at(i);
    if (oracle.at("value").is_null()) {
      EXPECT_TRUE(std::isnan(view->brightness[i]));
    } else {
      const double value = oracle.at("value");
      EXPECT_NEAR(view->brightness[i], value, rel * value + oracle.at("allowance").at("value_layer2").get<double>());
    }
  }
}

TEST(AnalyzeBandMap, BasalMirrorSeparatesAzimuthAndDoesNotRasterizePinnedLaw) {
  // With sun at zenith the top-face mirror normal bisects sun and OUTGOING. Thus its
  // azimuth at the -X sight line is 0 regardless of lattice latitude; +X asks for pi.
  // A half-turn uniform azimuth doubles the former and excludes the latter exactly.
  auto half = kRandom;
  half.azimuth.spread = 180;
  Inputs uniform({ 1 }, kRandom), directed({ 1 }, half);
  const std::vector<LUMICE_AnalyzeSkyPixel> pixels{ HorizonPixel(-1), HorizonPixel(1) };
  SkyBrightnessMap map;
  ASSERT_EQ(map.Query(uniform.path, uniform.density, kZenith, 512, pixels), LUMICE_OK);
  const auto original = map;
  ASSERT_TRUE(original.View());
  ASSERT_EQ(original.View()->pixel_count, 2);
  const double haar = original.View()->brightness[0];
  ASSERT_GT(haar, 0);
  ASSERT_EQ(map.Query(directed.path, directed.density, kZenith, 512, pixels), LUMICE_OK);
  ASSERT_TRUE(map.View());
  ASSERT_EQ(map.View()->pixel_count, 2);
  EXPECT_NEAR(map.View()->brightness[0], 2 * haar, 1e-12 * haar);
  EXPECT_EQ(map.View()->brightness[1], 0);
  const auto nonuniform = map;
  ASSERT_EQ(map.Query(directed.path, directed.density, kZenith, 512, pixels), LUMICE_OK);
  ASSERT_TRUE(map.View() && map.View()->pixel_count == 2);
  EXPECT_EQ(map.View()->brightness[0], nonuniform.View()->brightness[0]);
  half.roll = { 0, 17, 0 };
  Inputs pinned({ 1 }, half);
  ASSERT_EQ(map.Query(pinned.path, pinned.density, kZenith, 512, pixels), LUMICE_OK);
  ASSERT_TRUE(map.View());
  EXPECT_TRUE(map.View()->pinned);
  EXPECT_FALSE(map.View()->truncated);
  EXPECT_EQ(map.View()->completed_samples, 0);
  EXPECT_EQ(map.View()->brightness, nullptr);
  EXPECT_EQ(map.View()->pixel_count, 0);
  EXPECT_EQ(original.View()->brightness[0], haar);

  lumice::presenter::QueryTicket ticket;
  ticket.RequestStop();
  ASSERT_EQ(map.Query(uniform.path, uniform.density, kZenith, 512, pixels, ticket.Control()), LUMICE_OK);
  ASSERT_TRUE(map.View());
  EXPECT_TRUE(map.View()->truncated);
  EXPECT_FALSE(map.View()->pinned);
  EXPECT_EQ(map.View()->brightness, nullptr);
  EXPECT_EQ(map.Query(uniform.path, uniform.density, kZenith, 0, pixels), LUMICE_ERR_INVALID_VALUE);
  EXPECT_FALSE(map.View());
}

TEST(AnalyzeBandMap, RankZeroAveragesTwistAndDepositsMassAtSunNotAntisun) {
  auto az = kRandom;
  az.azimuth = { 1, 42, 0.01f };  // much narrower than a coarse twist panel
  Inputs uniform({ 3, 6 }, kRandom), directional({ 3, 6 }, az);
  const std::vector<LUMICE_AnalyzeSkyPixel> pixels{ HorizonPixel(-1), HorizonPixel(1) };
  SkyBrightnessMap map;
  ASSERT_EQ(map.Query(uniform.path, uniform.density, kZenith, 256, pixels), LUMICE_OK);
  const auto unplaced = map.View();
  ASSERT_TRUE(unplaced && unplaced->rank_zero);
  ASSERT_GT(unplaced->mass, 0);
  EXPECT_EQ(unplaced->point_mass_pixel, -1);
  // A twist about vertical traverses the full azimuth at constant latitude and roll.
  // A normalized azimuth law must have mean one on that circle, independent of width.
  ASSERT_EQ(map.Query(directional.path, directional.density, kZenith, 256, pixels), LUMICE_OK);
  ASSERT_TRUE(map.View());
  EXPECT_TRUE(map.View()->mass_converged);
  EXPECT_NEAR(map.View()->mass, unplaced->mass, 1e-9 * unplaced->mass);
  ASSERT_EQ(map.Query(uniform.path, uniform.density, { 1, 0, 0 }, 256, pixels), LUMICE_OK);
  const auto placed = map.View();
  ASSERT_TRUE(placed);
  ASSERT_EQ(placed->pixel_count, 2);
  EXPECT_EQ(placed->point_mass_pixel, 1);
  EXPECT_EQ(placed->brightness[0], 0);
  EXPECT_DOUBLE_EQ(placed->brightness[1] * pixels[1].solid_angle, unplaced->mass);
}

TEST(AnalyzeBandMap, PrearmedControlStopsRankZeroWithoutPublishingPartialPixels) {
  a::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  a::FaceNormalTable normals;
  a::FacePolygonTable polygons;
  ASSERT_EQ(a::BuildFaceNormals(shape, &normals, &polygons), a::Status::kOk);
  const int faces[] = { 3, 6 };
  int slots[2];
  ASSERT_EQ(a::ResolveFaceSequence(normals, faces, 2, slots), a::Status::kOk);
  lumice::AxisDistribution law;
  law.azimuth_dist = { lumice::DistributionType::kGaussian, 32, 5 };
  law.latitude_dist = { lumice::DistributionType::kUniform, 0, 180 };
  law.roll_dist = { lumice::DistributionType::kUniform, 0, 360 };
  const a::AxisPoseDensity density(law);
  const double incident[] = { 0, 0, -1 };
  a::StopToken token;
  a::DiscoveryStop stop;
  stop.token = &token;
  // A stop present at a checkpoint truncates without partial pixels. After the last
  // poll a request may legally yield a complete result, so pre-arm rather than race.
  token.RequestCancel();
  a::IceDiscovery sampler(normals, polygons, slots, 2, 1.31, incident);
  int completed = 0;
  sampler.BuildEvents(8192, &stop, &completed);
  EXPECT_EQ(completed, 1023);  // First sampler poll precedes lattice index 1023.
  EXPECT_EQ(token.PollCount(a::kPollEventsLattice), 1);
  const auto pixel = HorizonPixel(1);
  std::array<double, 12> corners;
  for (int k = 0; k < 4; ++k) {
    std::copy_n(pixel.corners[k], 3, corners.data() + 3 * k);
  }
  const auto band = a::BandSum(normals, polygons, slots, 2, 1.31, incident, 8192,
                               { 1, pixel.centre, corners.data(), &pixel.solid_angle }, density, &stop);
  EXPECT_EQ(token.PollCount(a::kPollBandEstimate), 0);
  EXPECT_EQ(band.completed_samples, 0);  // Axis-density entry checks stop before sampling/quadrature.
  EXPECT_TRUE(band.truncated);
  EXPECT_TRUE(band.pixels.empty());
}
TEST(AnalyzeBandMap, SmoothOptionsValidateAndPreserveStrictDefault) {
  Inputs input({ 1 }, kRandom);
  const std::vector<LUMICE_AnalyzeSkyPixel> pixels{ HorizonPixel(1) };
  LUMICE_AnalyzeBandOptions options{ 1, 1 };
  ASSERT_EQ(LUMICE_AnalyzeBandDefaults(&options), LUMICE_OK);
  EXPECT_EQ(options.min_half_width_rad, 0);
  EXPECT_EQ(options.smooth_kernel, 0);
  SkyBrightnessMap strict, defaults;
  ASSERT_EQ(strict.Query(input.path, input.density, kZenith, 512, pixels), LUMICE_OK);
  ASSERT_EQ(defaults.Query(input.path, input.density, kZenith, 512, pixels, nullptr, &options), LUMICE_OK);
  EXPECT_DOUBLE_EQ(strict.View()->brightness[0], defaults.View()->brightness[0]);
  for (double bad : { -0.1, 3.14159265358979323846, std::numeric_limits<double>::infinity(),
                      std::numeric_limits<double>::quiet_NaN() }) {
    options.min_half_width_rad = bad;
    EXPECT_EQ(defaults.Query(input.path, input.density, kZenith, 512, pixels, nullptr, &options),
              LUMICE_ERR_INVALID_VALUE);
    EXPECT_FALSE(defaults.View());
  }
}

TEST(AnalyzeBandMap, TentNormalizationClippingAndThreadParityOnDensePixels) {
  a::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  a::FaceNormalTable normals;
  a::FacePolygonTable polygons;
  ASSERT_EQ(a::BuildFaceNormals(shape, &normals, &polygons), a::Status::kOk);
  const int face = 1;
  int slot;
  ASSERT_EQ(a::ResolveFaceSequence(normals, &face, 1, &slot), a::Status::kOk);
  lumice::AxisDistribution law;
  law.azimuth_dist = { lumice::DistributionType::kUniform, 0, 360 };
  law.latitude_dist = { lumice::DistributionType::kUniform, 0, 180 };
  law.roll_dist = { lumice::DistributionType::kUniform, 0, 360 };
  const a::AxisPoseDensity density(law);
  const double incident[]{ 0, 0, -1 };
  constexpr int n = 512, count = 200;
  std::vector<double> centres, corners, omega(count, 1);
  auto direction = [](double d, double az) {
    return Vec{ std::sin(d) * std::cos(az), std::sin(d) * std::sin(az), -std::cos(d) };
  };
  for (int p = 0; p < count; ++p) {
    const double delta = p == 0 ? 0.03 : p == 1 ? 3.11 : 1.0 + 0.001 * p;
    const auto centre = direction(delta, 0);
    centres.insert(centres.end(), centre.begin(), centre.end());
    for (const auto da :
         { std::array<double, 2>{ -0.0001, -0.001 }, { 0.0001, -0.001 }, { 0.0001, 0.001 }, { -0.0001, 0.001 } }) {
      const auto v = direction(delta + da[0], da[1]);
      corners.insert(corners.end(), v.begin(), v.end());
    }
  }
  const a::PixelTable grid{ count, centres.data(), corners.data(), omega.data() };
  const a::BandSumOptions options{ 0.1, true, 1 };
  const auto serial = a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, density, options);
  auto parallel_options = options;
  parallel_options.thread_count = 4;
  const auto parallel = a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, density, parallel_options);
  const auto strict = a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, density);
  ASSERT_EQ(serial.pixels.size(), count);
  ASSERT_EQ(parallel.pixels.size(), count);
  a::IceDiscovery sampler(normals, polygons, &slot, 1, 1.31, incident);
  const auto events = sampler.BuildEvents(n);
  double rough_smooth = 0, rough_strict = 0;
  for (int p = 0; p < count; ++p) {
    const auto& pixel = serial.pixels[p];
    EXPECT_EQ(pixel.status, a::PixelStatus::kOk);
    EXPECT_DOUBLE_EQ(parallel.pixels[p].value, pixel.value);
    EXPECT_DOUBLE_EQ(parallel.pixels[p].k_eff, pixel.k_eff);
    // Independent finite-sample oracle: normalize a tent by subtracting the two
    // clipped triangle areas, rather than the implementation's antiderivative.
    const double d = pixel.delta, h = options.min_half_width_rad;
    const double left = std::max(0.0, h - d), right = std::max(0.0, d + h - 3.14159265358979323846);
    const double area = h - (left * left + right * right) / (2 * h);
    double expected = 0;
    for (const auto& event : events) {
      expected += event.weight * std::max(0.0, 1 - std::abs(event.event.deviation - d) / h);
    }
    expected /= 2 * 3.14159265358979323846 * n * std::sin(d) * area;
    EXPECT_NEAR(pixel.value, expected, 1e-12 * expected + 1e-18);
    if (p > 2) {
      rough_smooth += std::abs(pixel.value - serial.pixels[p - 1].value);
      rough_strict += std::abs(strict.pixels[p].value - strict.pixels[p - 1].value);
    }
  }
  EXPECT_LT(rough_smooth, rough_strict);  // Dense-grid shell ringing, identical event sample.
  // Nonuniform full-SO(3) evaluation exercises thread-local flag reduction too.
  law.azimuth_dist = { lumice::DistributionType::kGaussian, 12, 15 };
  const a::AxisPoseDensity directed(law);
  const auto one = a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, directed, options);
  const auto many = a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, directed, parallel_options);
  EXPECT_EQ(one.density_flags, many.density_flags);
  for (int p = 0; p < count; ++p)
    EXPECT_DOUBLE_EQ(one.pixels[p].value, many.pixels[p].value);
  a::StopToken token;
  a::DiscoveryStop stop;
  stop.token = &token;
  // Only requests present at a checkpoint guarantee truncation; a request after the
  // last poll may legally return a complete raster. Pre-arm to remove scheduler timing.
  token.RequestCancel();
  const auto cancelled =
      a::BandSum(normals, polygons, &slot, 1, 1.31, incident, n, grid, directed, parallel_options, &stop);
  EXPECT_EQ(token.PollCount(a::kPollBandEstimate), 0);  // Entry checkpoint precedes worker launch.
  EXPECT_EQ(cancelled.completed_samples, 0);
  EXPECT_TRUE(cancelled.truncated);
  EXPECT_TRUE(cancelled.pixels.empty());
}
}  // namespace
