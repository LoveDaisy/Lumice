#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>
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

TEST(AnalyzeBandMap, InFlightControlStopsPostLatticeIntegrationWithoutPublishingPartialPixels) {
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
  std::atomic<bool> done{ false };
  std::thread canceller([&] {
    // The transition out of sampling and the first event itself both poll; wait for
    // quadrature rather than cancelling before the integration has actually begun.
    while (!done && token.PollCount(a::kPollBandEstimate) < 4) {
      std::this_thread::yield();
    }
    token.RequestCancel();
  });
  const auto pixel = HorizonPixel(1);
  std::array<double, 12> corners;
  for (int k = 0; k < 4; ++k) {
    std::copy_n(pixel.corners[k], 3, corners.data() + 3 * k);
  }
  const auto band = a::BandSum(normals, polygons, slots, 2, 1.31, incident, 8192,
                               { 1, pixel.centre, corners.data(), &pixel.solid_angle }, density, &stop);
  done = true;
  canceller.join();
  EXPECT_GT(token.PollCount(a::kPollBandEstimate), 0);
  EXPECT_EQ(band.completed_samples, 8192);
  EXPECT_TRUE(band.truncated);
  EXPECT_TRUE(band.pixels.empty());
}
}  // namespace
