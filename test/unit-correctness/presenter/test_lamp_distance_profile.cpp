#include <gtest/gtest.h>

#include <cmath>

#include "presenter/lamp_distance_profile.hpp"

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
