#include <gtest/gtest.h>

#include <cmath>

#include "presenter/lamp_distance_profile.hpp"
#include "presenter/lamp_spatial_density.hpp"

namespace {
namespace vm = lumice::presenter;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

TEST(LampDistanceProfile, RetainsTailsAndNativeMetricWidthsWithoutRenormalization) {
  LUMICE_LampQuerySummary summary{};
  summary.status = LUMICE_LAMP_QUERY_COMPLETE;
  summary.has_estimate = 1;
  LUMICE_LampDistanceBin bins[4]{};
  bins[0] = { 0, 2, {}, kNaN, kNaN, kNaN };
  bins[1] = { 2, 6, {}, 5, 0.5, 0.1 };
  bins[2] = { 6, 16, {}, 3, 0.3, kNaN };
  bins[3] = { 16, kInf, {}, kNaN, kNaN, kNaN };
  bins[0].mass.y = 10;
  bins[3].mass.y = 40;
  bins[1].mass.y = 20;
  bins[1].mass.events = 7;
  bins[1].mass.fraction.value = 0.2;
  bins[1].mass.fraction.standard_error = 0.03;
  bins[2].mass.y = 30;
  summary.selected.y = 100;
  auto profile = vm::MakeLampDistanceProfile(bins, 4, summary);
  ASSERT_TRUE(profile.available);
  ASSERT_EQ(profile.interior.size(), 2u);
  EXPECT_EQ(profile.interior[0].lower_m, 2);
  EXPECT_EQ(profile.interior[0].upper_m, 6);
  EXPECT_EQ(profile.interior[0].mass.events, 7u);
  EXPECT_EQ(profile.lower_tail.mass.y, 10);
  EXPECT_EQ(profile.upper_tail.mass.y, 40);
  EXPECT_TRUE(std::isnan(profile.lower_tail.y_per_m));
  EXPECT_TRUE(std::isnan(profile.upper_tail.contribution_per_m));
  EXPECT_TRUE(std::isinf(profile.upper_tail.upper_m));
  double recovered = profile.lower_tail.mass.y + profile.upper_tail.mass.y;
  for (const auto& point : profile.interior) {
    recovered += point.y_per_m * (point.upper_m - point.lower_m);
  }
  EXPECT_DOUBLE_EQ(recovered, summary.selected.y);
  EXPECT_DOUBLE_EQ(vm::LampDistancePlotMaximum(profile, vm::LampDistanceMetric::kContributionPerMeter), 0.5 * 1.1);
  EXPECT_DOUBLE_EQ(vm::LampDistancePlotMaximum(profile, vm::LampDistanceMetric::kEnergy), 30 * 1.1);
  EXPECT_EQ(vm::LampDistancePlotMaximum({}, vm::LampDistanceMetric::kFraction), 1);
  // Numeric uncertainty is retained, but cannot squeeze the visible contribution curve.
  profile.interior[1].standard_error_per_m = 1000;
  EXPECT_DOUBLE_EQ(vm::LampDistancePlotMaximum(profile, vm::LampDistanceMetric::kContributionPerMeter), 0.5 * 1.1);
  const auto& point = profile.interior[0];
  auto value = vm::DistanceValue(point, vm::LampDistanceMetric::kContributionPerMeter);
  EXPECT_DOUBLE_EQ(value.value, 0.5);
  EXPECT_DOUBLE_EQ(value.standard_error, 0.1);
  value = vm::DistanceValue(point, vm::LampDistanceMetric::kFraction);
  EXPECT_DOUBLE_EQ(value.value, 0.2);
  EXPECT_DOUBLE_EQ(value.standard_error, 0.03);
  value = vm::DistanceValue(point, vm::LampDistanceMetric::kEnergy);
  EXPECT_DOUBLE_EQ(value.value, 20);
  EXPECT_TRUE(std::isnan(value.standard_error));
  value = vm::DistanceValue(point, vm::LampDistanceMetric::kYPerMeter);
  EXPECT_DOUBLE_EQ(value.value, 5);
  EXPECT_TRUE(std::isnan(value.standard_error));
  value = vm::DistanceValue(point, vm::LampDistanceMetric::kPathPercentPerMeter);
  EXPECT_DOUBLE_EQ(value.value, 5);  // 100 * 0.2 / four actual metres.
  EXPECT_DOUBLE_EQ(value.standard_error, 0.75);
  EXPECT_STREQ(vm::DistanceMetricLabel(vm::LampDistanceMetric::kPathPercentPerMeter), "Path % / m");
  EXPECT_STREQ(vm::DistanceMetricLabel(vm::LampDistanceMetric::kContributionPerMeter), "Contribution / m");
  EXPECT_STREQ(vm::DistanceMetricLabel(vm::LampDistanceMetric::kFraction), "Bin fraction");
  EXPECT_STREQ(vm::DistanceMetricLabel(vm::LampDistanceMetric::kEnergy), "Bin energy (raw Y)");
}

TEST(LampDistanceProfile, ZeroContributionUnavailableFractionAndMissingErrorStayDistinct) {
  LUMICE_LampQuerySummary summary{};
  summary.has_estimate = 1;
  LUMICE_LampDistanceBin bins[3]{};
  bins[1] = { 1, 11, {}, 0, 0, kNaN };
  bins[1].mass.fraction = { kNaN, kNaN, 8, 0, 0, LUMICE_LAMP_PRECISION_UNAVAILABLE };
  const auto empty = vm::MakeLampDistanceProfile(bins, 3, summary);
  ASSERT_TRUE(empty.available);
  ASSERT_EQ(empty.interior.size(), 1u);
  auto value = vm::DistanceValue(empty.interior[0], vm::LampDistanceMetric::kContributionPerMeter);
  EXPECT_EQ(value.value, 0);
  EXPECT_TRUE(std::isnan(value.standard_error));
  value = vm::DistanceValue(empty.interior[0], vm::LampDistanceMetric::kPathPercentPerMeter);
  EXPECT_TRUE(std::isnan(value.value));
  EXPECT_TRUE(std::isnan(value.standard_error));
  EXPECT_EQ(empty.interior[0].mass.fraction.precision, LUMICE_LAMP_PRECISION_UNAVAILABLE);
  bins[1].mass.fraction = { 0, kNaN, 8, 0, 8, LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES };
  const auto zero_bin = vm::MakeLampDistanceProfile(bins, 3, summary);
  value = vm::DistanceValue(zero_bin.interior[0], vm::LampDistanceMetric::kPathPercentPerMeter);
  EXPECT_EQ(value.value, 0);
  EXPECT_TRUE(std::isnan(value.standard_error));
  summary.has_estimate = 0;
  EXPECT_FALSE(vm::MakeLampDistanceProfile(bins, 3, summary).available);
  const vm::LampPathReference unavailable;
  EXPECT_TRUE(std::isnan(unavailable.sky_max_per_sr));
  EXPECT_FALSE(unavailable.Layer().Valid());
}

TEST(LampDistanceProfile, UnavailableAndMalformedInputsNeverInventDensity) {
  LUMICE_LampQuerySummary summary{};
  EXPECT_FALSE(vm::MakeLampDistanceProfile(nullptr, 0, summary).available);
  LUMICE_LampDistanceBin bins[5]{};
  bins[0] = { 0, 1, {}, kNaN, kNaN, kNaN };
  bins[1] = { 1, 1, {}, 99, 99, 99 };
  bins[2] = { -2, 2, {}, 99, 99, 99 };
  bins[3] = { 2, kInf, {}, 99, 99, 99 };
  bins[4] = { 3, kInf, {}, kNaN, kNaN, kNaN };
  summary.has_estimate = 1;
  EXPECT_TRUE(vm::MakeLampDistanceProfile(bins, 5, summary).interior.empty());
  for (auto status : { LUMICE_LAMP_QUERY_CANCELLED, LUMICE_LAMP_QUERY_MEMORY_LIMIT,
                       LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE, LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE }) {
    summary.status = status;
    EXPECT_FALSE(vm::MakeLampDistanceProfile(bins, 5, summary).available);
  }
}

TEST(LampDistanceProfile, LinearAndLogAxesUseOnlyFiniteInteriorEdges) {
  vm::LampDistanceProfile profile;
  EXPECT_FALSE(vm::LampDistanceAxisRange(profile, vm::LampDistanceScale::kLinear));
  profile.interior.push_back({ 0, 5, 1, 1, kNaN, {} });
  EXPECT_EQ(*vm::LampDistanceAxisRange(profile, vm::LampDistanceScale::kLinear), (std::array<double, 2>{ 0, 5 }));
  EXPECT_FALSE(vm::LampDistanceAxisRange(profile, vm::LampDistanceScale::kLog));
  profile.interior[0].lower_m = 0.001;
  EXPECT_EQ(*vm::LampDistanceAxisRange(profile, vm::LampDistanceScale::kLog), (std::array<double, 2>{ 0.001, 5 }));
}

TEST(LampDistanceProfile, AdaptiveEdgesFrameMetersAndKilometersInBothScales) {
  for (const auto extent : { std::array<double, 2>{ 2, 8 }, { 150, 250 }, { 1000, 5000 }, { 200, 200 } }) {
    LUMICE_SelectedLampSummary summary{};
    summary.min_b_m = extent[0];
    summary.max_b_m = extent[1];
    for (const auto scale : { vm::LampDistanceScale::kLinear, vm::LampDistanceScale::kLog }) {
      const auto edges = vm::AdaptiveLampDistanceEdges(summary, scale);
      if (edges.size() != 65u) {
        ADD_FAILURE() << "Expected 64 interior bins, got " << edges.size() << " edges";
        continue;
      }
      EXPECT_LT(edges.front(), extent[0]);
      EXPECT_GT(edges.back(), extent[1]);
      const auto coordinate = [&](double x) { return scale == vm::LampDistanceScale::kLog ? std::log(x) : x; };
      const double step = coordinate(edges[1]) - coordinate(edges[0]);
      for (std::size_t i = 1; i < edges.size(); ++i) {
        EXPECT_TRUE(std::isfinite(edges[i]));
        EXPECT_GT(edges[i], edges[i - 1]);
        EXPECT_NEAR(coordinate(edges[i]) - coordinate(edges[i - 1]), step, step * 1e-10);
      }
    }
  }
  for (const auto extent : { std::array<double, 2>{ kNaN, kNaN }, { 0, 0 }, { 0, 200 } }) {
    LUMICE_SelectedLampSummary summary{};
    summary.min_b_m = extent[0];
    summary.max_b_m = extent[1];
    for (const auto scale : { vm::LampDistanceScale::kLinear, vm::LampDistanceScale::kLog }) {
      const auto edges = vm::AdaptiveLampDistanceEdges(summary, scale);
      if (edges.size() != 65u) {
        ADD_FAILURE() << "Expected 64 interior bins, got " << edges.size() << " edges";
        continue;
      }
      EXPECT_GE(edges.front(), 0);
      if (scale == vm::LampDistanceScale::kLog) {
        EXPECT_GT(edges.front(), 0);
      }
      for (std::size_t i = 1; i < edges.size(); ++i) {
        EXPECT_TRUE(std::isfinite(edges[i]));
        EXPECT_GT(edges[i], edges[i - 1]);
      }
    }
  }
}

TEST(LampDistanceProfile, TranslationPreservesAxisWidthAndStopsTheWholeInterval) {
  auto slice = vm::BrushLampDistance({}, 2, 8);
  slice.complement = true;
  auto moved = vm::TranslateLampDistance(slice, 4, 7, { 1, 20 }, vm::LampDistanceScale::kLinear);
  EXPECT_DOUBLE_EQ(moved.lower_m, 5);
  EXPECT_DOUBLE_EQ(moved.upper_m, 11);
  EXPECT_TRUE(moved.complement);
  moved = vm::TranslateLampDistance(slice, 4, 100, { 1, 20 }, vm::LampDistanceScale::kLinear);
  EXPECT_DOUBLE_EQ(moved.lower_m, 14);
  EXPECT_DOUBLE_EQ(moved.upper_m, 20);
  moved = vm::TranslateLampDistance(slice, 4, 0, { 1, 20 }, vm::LampDistanceScale::kLinear);
  EXPECT_DOUBLE_EQ(moved.lower_m, 1);
  EXPECT_DOUBLE_EQ(moved.upper_m, 7);
  moved = vm::TranslateLampDistance(slice, 4, 8, { 1, 20 }, vm::LampDistanceScale::kLog);
  EXPECT_NEAR(moved.lower_m, 4, 1e-14);
  EXPECT_NEAR(moved.upper_m, 16, 1e-14);
  moved = vm::TranslateLampDistance(slice, 4, 100, { 1, 20 }, vm::LampDistanceScale::kLog);
  EXPECT_NEAR(moved.lower_m, 5, 1e-14);
  EXPECT_DOUBLE_EQ(moved.upper_m, 20);
  EXPECT_NEAR(moved.upper_m / moved.lower_m, 4, 1e-14);
  const auto back = vm::TranslateLampDistance(moved, 10, 5, { 1, 20 }, vm::LampDistanceScale::kLog);
  EXPECT_LT(back.upper_m, moved.upper_m);
  EXPECT_NEAR(back.upper_m / back.lower_m, 4, 1e-14);
  EXPECT_TRUE(vm::TranslateLampDistance({}, 1, 2, { 1, 20 }, vm::LampDistanceScale::kLinear) == vm::LampQuerySlice{});
  EXPECT_NE(vm::LampDistanceNumber(1e-20), "0");
  EXPECT_EQ(vm::LampDistanceNumber(kNaN), "unavailable");
}

TEST(LampDistanceProfile, HalfOpenBrushNormalizesPhysicalBoundsAndPreservesEdges) {
  vm::LampQuerySlice slice;
  const auto original = slice;
  slice = vm::BrushLampDistance(slice, 10, 4);
  EXPECT_EQ(slice.lower_m, 4);
  EXPECT_EQ(slice.upper_m, 10);
  EXPECT_EQ(slice.distance_edges_m, original.distance_edges_m);
  slice = vm::BrushLampDistance(slice, -10, 40);
  EXPECT_EQ(slice.lower_m, 0);
  EXPECT_EQ(slice.upper_m, 40);  // Display edge 18 is not a physical bound.
  slice = vm::ComplementLampDistance(slice, true);
  EXPECT_TRUE(slice.complement);
  EXPECT_TRUE(vm::ComplementLampDistance(slice, true) == slice);
  EXPECT_FALSE(vm::ComplementLampDistance(slice, false).complement);
  EXPECT_TRUE(vm::BrushLampDistance(slice, kNaN, 8) == slice);
  EXPECT_TRUE(vm::BrushLampDistance(slice, 0, kNaN) == slice);
  EXPECT_TRUE(vm::BrushLampDistance(slice, 4, 4) == slice);
  EXPECT_TRUE(vm::BrushLampDistance(slice, -10, -1) == slice);
  EXPECT_TRUE(vm::BrushLampDistance(slice, kInf, kInf) == slice);
  slice = vm::BrushLampDistance(slice, 20, kInf);
  EXPECT_EQ(slice.lower_m, 20);
  EXPECT_TRUE(std::isinf(slice.upper_m));
  slice = vm::ResetLampDistanceBrush(slice);
  EXPECT_TRUE(slice == original);
}

TEST(LampDistanceProfile, ReadoutsPreservePrecisionSupportCoverageAndMissingUncertainty) {
  EXPECT_STREQ(vm::LampPrecisionLabel(LUMICE_LAMP_PRECISION_UNAVAILABLE), "unavailable denominator");
  EXPECT_STREQ(vm::LampPrecisionLabel(LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES), "no useful samples");
  EXPECT_STREQ(vm::LampPrecisionLabel(LUMICE_LAMP_PRECISION_FEW_REPLICATIONS), "few replications");
  EXPECT_STREQ(vm::LampPrecisionLabel(LUMICE_LAMP_PRECISION_ESTIMATED), "estimated SE");
  LUMICE_LampQuerySummary summary{};
  summary.has_estimate = 1;
  summary.exposure = 123;
  summary.selected.y = 1e-20;
  summary.attempted_roots = 20;
  summary.initialized_roots = 18;
  summary.selected.contribution = { 0.25, kNaN, 8, 2, 0, LUMICE_LAMP_PRECISION_FEW_REPLICATIONS };
  summary.selected.fraction = { 0.5, 0.02, 8, 5, 4, LUMICE_LAMP_PRECISION_ESTIMATED };
  summary.identities_capped = 1;
  std::string text;
  for (const auto& line : vm::LampDistanceReadouts(summary)) {
    text += line + '\n';
  }
  for (const auto* expected :
       { "Single-layer CPU", "not a full Render", "Whole Sky in the frozen scene", "physical zero",
         "independent replications", "not a confidence bound", "18/20", "SE unavailable", "Y 1e-20", "few replications",
         "replications 8, useful 5, other-side useful 4", "Identity detail capped" }) {
    EXPECT_NE(text.find(expected), std::string::npos) << expected;
  }
  summary.has_estimate = 0;
  EXPECT_NE(vm::LampDistanceReadouts(summary).back().find("Estimate unavailable"), std::string::npos);
}
}  // namespace

namespace {
namespace spatial = lumice::lamp_scene;
TEST(LampSpatialDensity, OrthogonalBoxIsDepthUnboundedAndCameraInvariant) {
  vm::LampDensityCamera camera;
  const spatial::Viewport viewport{ 640, 320 };
  camera.spatial.target = { 12, -7, 4 };
  camera.spatial.vertical_span = 40;
  for (const auto view : { vm::LampDensityView::kSide, vm::LampDensityView::kTop }) {
    vm::SetLampDensityView(camera, view);
    const auto planes = vm::LampDensityBoxPlanes(camera, viewport, { 400, 240 }, { 200, 80 });
    if (planes.size() != 4) {
      ADD_FAILURE() << "Orthographic box must produce four planes";
      continue;
    }
    EXPECT_STREQ(vm::LampDensityBoxView(planes), view == vm::LampDensityView::kSide ? "Side" : "Top");
    vm::LampQuerySlice slice;
    slice.planes = planes;
    const auto frame = spatial::CameraFrame(camera.spatial);
    const auto center = spatial::Unproject(camera.spatial, viewport, { 300, 160 });
    EXPECT_TRUE(vm::LampPointSelected({ center + frame.forward * 1e6, 10, 1 }, slice));
    EXPECT_TRUE(vm::LampPointSelected({ center - frame.forward * 1e6, 10, 1 }, slice));
    for (const spatial::Vec2 outside : { spatial::Vec2{ 199, 160 }, { 401, 160 }, { 300, 79 }, { 300, 241 } }) {
      EXPECT_FALSE(vm::LampPointSelected({ spatial::Unproject(camera.spatial, viewport, outside), 10, 1 }, slice));
    }
    slice.lower_m = 10;
    slice.upper_m = 20;
    EXPECT_TRUE(vm::LampPointSelected({ center, 10, 1 }, slice));
    EXPECT_FALSE(vm::LampPointSelected({ center, 20, 1 }, slice));
    slice.complement = true;
    EXPECT_TRUE(vm::LampPointSelected({ center, 20, 1 }, slice));
    EXPECT_FALSE(vm::LampPointSelected({ center + frame.right * 100, 30, 1 }, slice));
    const auto copy = slice;
    spatial::Pan(camera.spatial, viewport, { 35, 15 });
    spatial::Zoom(camera.spatial, viewport, { 300, 160 }, 1.3);
    EXPECT_TRUE(slice == copy);
    EXPECT_TRUE(vm::LampPointSelected({ center, 20, 1 }, slice));
  }
  vm::SetLampDensityView(camera, vm::LampDensityView::kOrbit);
  EXPECT_TRUE(vm::LampDensityBoxPlanes(camera, viewport, { 100, 100 }, { 200, 200 }).empty());
  vm::SetLampDensityView(camera, vm::LampDensityView::kSide);
  EXPECT_TRUE(vm::LampDensityBoxPlanes(camera, viewport, { 100, 100 }, { 101, 200 }).empty());
}
TEST(LampSpatialDensity, EyeUsesExactSkyProjectionAndFitRetainsFarTail) {
  vm::LampSpatialDensity data;
  data.status = LUMICE_LAMP_POINT_COMPLETE;
  data.points = { { { 2, 0, 1 }, std::sqrt(5.), 2 }, { { 10000, 1, 8 }, 10000, 1 } };
  vm::LampDensityCamera camera;
  const spatial::Viewport viewport{ 700, 300 };
  vm::FitLampDensity(camera, viewport, data, { 20, 0, 6 });
  for (const auto& p : data.points) {
    EXPECT_TRUE(spatial::Visible(camera.spatial, viewport, p.position));
  }
  vm::SetLampDensityView(camera, vm::LampDensityView::kEye);
  LUMICE_AnnotationView eye{};
  eye.width = 400;
  eye.height = 400;
  eye.lens_type = LUMICE_LENS_TYPE_FISHEYE_EQUAL_AREA;
  eye.lens_fov = 180;
  eye.visible = LUMICE_VISIBLE_FULL;
  float direction[3]{};
  int inside = 0;
  ASSERT_EQ(LUMICE_UnprojectPixel(&eye, 250, 190, direction, &inside), LUMICE_OK);
  ASSERT_TRUE(inside);
  float x = 0, y = 0;
  int valid = 0;
  ASSERT_EQ(LUMICE_ProjectDirection(&eye, direction, &x, &y, &valid), LUMICE_OK);
  ASSERT_TRUE(valid);
  // UnprojectPixel returns travel toward O; world positions lie in the opposite direction.
  const spatial::Vec3 sky{ -direction[0], -direction[1], -direction[2] };
  const auto near_point = vm::ProjectLampDensity(camera, viewport, sky * 2, eye);
  const auto far_point = vm::ProjectLampDensity(camera, viewport, sky * 200, eye);
  ASSERT_TRUE(near_point && far_point);
  EXPECT_DOUBLE_EQ(near_point->x, far_point->x);
  EXPECT_DOUBLE_EQ(near_point->y, far_point->y);
  EXPECT_NEAR(near_point->x, 200 + x * 0.75, 1e-6);
  EXPECT_NEAR(near_point->y, y * 0.75, 1e-6);
  EXPECT_FALSE(vm::ProjectLampDensity(camera, viewport, {}, eye));
}
TEST(LampSpatialDensity, EyeProjectsForwardWorldPointsAndPicksAtSkyPixel) {
  vm::LampDensityCamera camera;
  vm::SetLampDensityView(camera, vm::LampDensityView::kEye);
  const spatial::Viewport viewport{ 600, 300 };
  LUMICE_AnnotationView eye{};
  eye.width = 400;
  eye.height = 400;
  eye.lens_type = LUMICE_LENS_TYPE_LINEAR;
  eye.lens_fov = 90;
  eye.visible = LUMICE_VISIBLE_FULL;
  // The default camera looks along world +X: light from these points travels toward O.
  const spatial::Vec3 crystal{ 10, 2, 1 }, lamp{ 20, 0, 0 };
  const auto direction = spatial::Unit(crystal) * -1;
  const float incoming[]{ static_cast<float>(direction.x), static_cast<float>(direction.y),
                          static_cast<float>(direction.z) };
  float x = 0, y = 0;
  int valid = 0;
  ASSERT_EQ(LUMICE_ProjectDirection(&eye, incoming, &x, &y, &valid), LUMICE_OK);
  ASSERT_TRUE(valid);
  const spatial::Vec2 expected{ 150 + x * .75, y * .75 };
  const auto point = vm::ProjectLampDensity(camera, viewport, crystal, eye);
  ASSERT_TRUE(point);
  EXPECT_NEAR(point->x, expected.x, 1e-6);
  EXPECT_NEAR(point->y, expected.y, 1e-6);
  const auto marker = vm::ProjectLampDensity(camera, viewport, lamp, eye);
  ASSERT_TRUE(marker);
  const float lamp_incoming[]{ -1, 0, 0 };
  ASSERT_EQ(LUMICE_ProjectDirection(&eye, lamp_incoming, &x, &y, &valid), LUMICE_OK);
  ASSERT_TRUE(valid);
  EXPECT_NEAR(marker->x, 150 + x * .75, 1e-6);
  EXPECT_NEAR(marker->y, y * .75, 1e-6);
  EXPECT_FALSE(vm::ProjectLampDensity(camera, viewport, crystal * -1, eye));
  vm::LampSpatialDensity data;
  data.status = LUMICE_LAMP_POINT_COMPLETE;
  data.points = { { crystal * -1, spatial::Length(crystal), 100 },
                  { crystal, spatial::Length(crystal), 2 },
                  { crystal * 2, spatial::Length(crystal) * 2, 3 } };
  vm::LampQuerySlice slice;
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye, expected, 1), 2u);
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye, expected, 1, 2), 1u);
  EXPECT_FALSE(vm::PickLampDensity(data, slice, camera, viewport, eye, spatial::Vec2{ 0, 0 }, 1));
}
TEST(LampSpatialDensity, PickingRanksActiveNearbyEventsAndCyclesStableStreamOrder) {
  vm::LampSpatialDensity data;
  data.status = LUMICE_LAMP_POINT_COMPLETE;
  data.points = { { { 0, 0, 0 }, 2, 1, 17, 8 },
                  { { 0, 0, 0 }, 3, 9, 17, 9 },
                  { { 100, 0, 0 }, 4, 100, 18, 1 },
                  { { 0, 0, 0 }, 5, 0, 18, 2 } };
  vm::LampQuerySlice slice;
  vm::LampDensityCamera camera;
  const lumice::lamp_scene::Viewport viewport{ 400, 300 };
  LUMICE_AnnotationView eye{};
  const auto center = vm::ProjectLampDensity(camera, viewport, {}, eye);
  ASSERT_TRUE(center);
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye, *center), 1u);
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye), 2u);
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye, {}, 10, 2), 0u);
  slice.upper_m = 3;
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye), 0u);
  slice.complement = true;
  EXPECT_EQ(vm::PickLampDensity(data, slice, camera, viewport, eye, *center), 1u);
  EXPECT_FALSE(vm::PickLampDensity(data, slice, camera, viewport, eye, lumice::lamp_scene::Vec2{ -1000, -1000 }));
  slice.planes = { { { 1, 0, 0 }, -1 } };
  EXPECT_FALSE(vm::PickLampDensity(data, slice, camera, viewport, eye));
}

TEST(LampSpatialDensity, StreamAndSpatialReductionsAgreeOnLinearMassWithoutRecapture) {
  LUMICE_Scene* raw = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJson(R"({"crystal":[{"id":7,"type":"prism","shape":{"height":1},
    "axis":{"zenith":90,"roll":0,"azimuth":{"type":"uniform","mean":0,"std":360}}}],
    "filter":[],"render":[],"scene":{"ray_num":2048,"max_hits":8,
    "light_source":{"type":"lamp","altitude":20,"azimuth":0,"distance":20,"radius":0.15,"range":0,"extinction":0,
    "spectrum":[{"wavelength":550.2,"weight":1}]},
    "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1}]}]}})",
                                 &raw),
            LUMICE_OK);
  vm::FrozenLampScene frozen;
  frozen.scene = { raw, [](const LUMICE_Scene* p) { LUMICE_SceneDestroy(const_cast<LUMICE_Scene*>(p)); } };
  frozen.crystal_id = 7;
  frozen.physical_symmetry = 7;
  const auto capture = vm::CaptureSelectedLamp(frozen, { 3, 5 }, nullptr);
  ASSERT_EQ(capture.error, LUMICE_OK);
  const auto points = vm::ReadLampSpatialDensity(capture, nullptr);
  ASSERT_EQ(points.error, LUMICE_OK);
  ASSERT_EQ(points.status, LUMICE_LAMP_POINT_COMPLETE);
  ASSERT_FALSE(points.points.empty());
  EXPECT_EQ(points.points.size(), capture.summary.events);
  double y = 0, maximum_relative_error = 0;
  for (const auto& point : points.points) {
    y += point.y;
    maximum_relative_error =
        std::max(maximum_relative_error, std::abs(spatial::Length(point.position) - point.b) / std::max(1., point.b));
  }
  // The engine's saved sky direction and distance originate in float sampling.
  EXPECT_LE(maximum_relative_error, 4 * std::numeric_limits<float>::epsilon());
  EXPECT_NEAR(y, capture.summary.y, 1e-10 * y);
  LUMICE_QueryControl* control = nullptr;
  ASSERT_EQ(LUMICE_QueryControlCreate(&control), LUMICE_OK);
  LUMICE_QueryControlCancel(control);
  const auto cancelled = vm::ReadLampSpatialDensity(capture, control);
  LUMICE_QueryControlDestroy(&control);
  EXPECT_EQ(cancelled.status, LUMICE_LAMP_POINT_CANCELLED);
  EXPECT_TRUE(cancelled.points.empty());
  vm::LampQuerySlice slice;
  slice.planes = { { { 1, 0, 0 }, 10 }, { { -1, 0, 0 }, 0 }, { { 0, 0, 1 }, 30 }, { { 0, 0, -1 }, 30 } };
  slice.lower_m = 4;
  slice.upper_m = 15;
  const auto reference = vm::MakeLampPathReference(capture, {}, nullptr, slice.planes);
  ASSERT_TRUE(reference.Profile(vm::LampDistanceScale::kLinear).available);
  for (const bool invert : { false, true }) {
    slice.complement = invert;
    const auto query = vm::ReduceSelectedLamp(capture, slice, nullptr);
    if (query.error != LUMICE_OK || query.summary.status != LUMICE_LAMP_QUERY_COMPLETE) {
      ADD_FAILURE() << "Spatial reduction did not complete";
      continue;
    }
    double selected = 0;
    std::size_t count = 0;
    for (const auto& point : points.points) {
      if (vm::LampPointSelected(point, slice)) {
        selected += point.y;
        ++count;
      }
    }
    EXPECT_NEAR(selected, query.summary.selected.y, 1e-10 * std::max(1., selected));
    EXPECT_EQ(query.summary.selected.events, count);
    EXPECT_EQ(query.summary.run, capture.summary.run);
    if (invert) {
      EXPECT_TRUE(query.spatial_distance_complement);
      EXPECT_TRUE(std::isnan(query.summary.selected.contribution.standard_error));
    }
    double bins = 0;
    for (std::size_t i = 0; i < query.bin_count; ++i) {
      bins += query.bins[i].mass.y;
    }
    EXPECT_NEAR(bins, selected, 1e-10 * std::max(1., selected));
    double atlas = 0;
    for (std::size_t i = 0; i < query.atlas.count; ++i) {
      atlas += query.atlas.sky_per_sr[i] * query.atlas.cell_steradians;
    }
    EXPECT_NEAR(atlas, query.summary.selected.contribution.value, 1e-10 * std::max(1., atlas));
  }
}
}  // namespace
