#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <set>

#include "include/lumice_engine.h"
#include "presenter/analyze_viewmodel.hpp"
#include "presenter/inspector_data.hpp"
#include "presenter/inspector_presentation.hpp"

namespace {
namespace vm = lumice::presenter;
constexpr double kPi = 3.14159265358979323846;
constexpr double kN = 1.31;
TEST(InspectorPlot, TirLocalSheetDistinguishesZeroFlaggedDensityAndRankDegeneracy) {
  vm::Curve curve;
  curve.kind = -1;
  curve.layer = vm::CurveLayer::kTir;
  curve.tir = std::make_shared<vm::BoundaryPiece>();
  curve.nodes.resize(3);
  curve.segments = { { 0, 2, 0 } };
  for (int i = 0; i < 3; ++i) {
    curve.nodes[i].arclength = i * .2;
    curve.nodes[i].sky[0] = std::cos(.1 * i);
    curve.nodes[i].sky[1] = -std::sin(.1 * i);
  }
  vm::CurveDetails data;
  data.nodes.resize(3);
  auto& p = data.nodes[0].profile.emplace();
  p.context_valid = p.main.valid = true;
  p.main.area_status = 0;
  p.main.area = 2;
  p.main.transmission = .5;
  p.rho.value = 3;
  p.log_rho.value = std::log(3.0);
  p.geometry.status = 1;
  p.geometry.inverse_normal_jacobian = 4;
  auto sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_NEAR(sample.log_values[4], std::log10(12.0), 1e-14);
  p.main.area = 0;
  EXPECT_EQ(vm::InspectorSample(curve, data, 0, false).log_values[4], -INFINITY);
  p.geometry.status = 3;
  sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_TRUE(std::isnan(sample.log_values[3]));
  EXPECT_TRUE(std::isnan(sample.log_values[4]));
  EXPECT_FALSE(sample.divergent[3]);
  p.geometry.status = 1;
  p.main.area = 2;
  p.rho.flags = 1;
  sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_TRUE(std::isnan(sample.log_values[0]));
  EXPECT_TRUE(std::isnan(sample.log_values[4]));
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 2, false).log_values[4]));
  const auto layout = vm::MakeInspectorPlotLayout(curve, { sample, sample, sample });
  EXPECT_FALSE(layout.reversed);  // Native Q-coordinate direction, not increasing sky azimuth.
  EXPECT_EQ(layout.NativeIndex(.2), 1);
}

TEST(InspectorPlot, LiteralStepFactorsRetainNativeOrderZerosAndMissingAcrossSixtyFourInterfaces) {
  vm::Curve curve;
  curve.kind = LUMICE_ANALYZE_FAMILY_1D;
  curve.nodes.resize(5);
  curve.segments = { { 0, 4, 0 } };
  vm::CurveDetails data;
  data.nodes.resize(5);
  std::vector<vm::InspectorPlotSample> samples(5, { { 0, 0, 0, 0, 0 }, 0, 0, 0 });
  samples[1].log_values[4] = 2;
  for (int node = 0; node < 5; ++node) {
    curve.nodes[node].arclength = node * 0.25;
    curve.nodes[node].sky[0] = std::cos(node * 0.1);
    curve.nodes[node].sky[1] = -std::sin(node * 0.1);
    auto& p = data.nodes[node].profile.emplace();
    p.context_valid = p.main.valid = true;
    p.main.interfaces.resize(64);
    // All interfaces may refer to the same face. Only the literal step is identity.
    for (int step = 0; step < 64; ++step) {
      auto& interface = p.main.interfaces[step];
      interface.reached = interface.factor_available = 1;
      interface.factor = (node * 64 + step + 1) / 400.0;
    }
  }
  ASSERT_TRUE(vm::InspectorStepFactorsSupported(curve, data));
  auto layout = vm::MakeInspectorPlotLayout(curve, samples);
  ASSERT_TRUE(layout.reversed);
  for (const auto& slot : layout.slots) {
    for (int step : { 0, 1, 62, 63 }) {
      EXPECT_DOUBLE_EQ(vm::InspectorStepFactor(data, slot.native_index, step),
                       (slot.native_index * 64 + step + 1) / 400.0);
      EXPECT_NEAR(vm::InspectorStepLogValue(data, slot, step), std::log10((slot.native_index * 64 + step + 1) / 400.0),
                  1e-14);
    }
  }
  curve.coverage.closed = 1;
  curve.nodes[3].arclength = 0.8;  // Display seam falls inside a native segment.
  layout = vm::MakeInspectorPlotLayout(curve, samples);
  ASSERT_GE(layout.slots.front().other_index, 0);
  const auto seam = layout.slots.front();
  const double a = vm::InspectorStepFactor(data, seam.native_index, 63);
  const double b = vm::InspectorStepFactor(data, seam.other_index, 63);
  EXPECT_NEAR(vm::InspectorStepLogValue(data, seam, 63), std::log10(a) + seam.mix * (std::log10(b) - std::log10(a)),
              1e-14);
  auto& interface = data.nodes[seam.other_index].profile->main.interfaces[63];
  interface.factor = 0;
  EXPECT_DOUBLE_EQ(vm::InspectorStepFactor(data, seam.other_index, 63), 0);
  EXPECT_TRUE(std::isnan(vm::InspectorStepLogValue(data, seam, 63)));
  for (int mode = 0; mode < 5; ++mode) {
    interface.factor = mode == 0 ? -0.1 : mode == 1 ? 1.1 : mode == 2 ? INFINITY : 0.5;
    interface.reached = mode != 3;
    interface.factor_available = mode != 4;
    EXPECT_TRUE(std::isnan(vm::InspectorStepFactor(data, seam.other_index, 63)));
    EXPECT_TRUE(std::isnan(vm::InspectorStepLogValue(data, seam, 63)));
  }
  EXPECT_TRUE(std::isnan(vm::InspectorStepFactor(data, 0, 64)));
  EXPECT_TRUE(std::isnan(vm::InspectorStepFactor(data, -1, 0)));
  auto& reference = data.nodes[0].profile->main;
  reference.interfaces[0].factor = reference.interfaces[1].factor = 1;
  auto& comparison = data.nodes[0].profile->wavelengths.emplace_back(reference);
  comparison.interfaces[0].factor = 0.001;
  EXPECT_DOUBLE_EQ(vm::InspectorStepFactor(data, 0, 0), 1);
  EXPECT_DOUBLE_EQ(vm::InspectorStepFactor(data, 0, 1), 1);
  EXPECT_DOUBLE_EQ(vm::InspectorStepLogValue(data, { 0, 0 }, 0), 0);
  EXPECT_DOUBLE_EQ(vm::InspectorStepLogValue(data, { 0, 0 }, 1), 0);
  for (const int kind : { LUMICE_ANALYZE_FAMILY_1D, LUMICE_ANALYZE_CAUSTIC_2D, LUMICE_ANALYZE_SKY_FIBER }) {
    curve.kind = kind;
    EXPECT_TRUE(vm::InspectorStepFactorsSupported(curve, data));
  }
  curve.kind = LUMICE_ANALYZE_COLLAPSED_2D;
  EXPECT_FALSE(vm::InspectorStepFactorsSupported(curve, data));
  curve.collapsed_fiber = true;
  EXPECT_TRUE(vm::InspectorStepFactorsSupported(curve, data));
  data.nodes[0].profile->context_valid = false;
  EXPECT_TRUE(std::isnan(vm::InspectorStepFactor(data, 0, 0)));
  data.error = LUMICE_ERR_INVALID_VALUE;
  EXPECT_FALSE(vm::InspectorStepFactorsSupported(curve, data));
  data.error = LUMICE_OK;
  for (auto& node : data.nodes) {
    node.profile.reset();
  }
  EXPECT_FALSE(vm::InspectorStepFactorsSupported(curve, data));
  EXPECT_TRUE(std::isnan(vm::InspectorStepFactor(data, 0, 0)));
}

TEST(InspectorPlot, BoundedDecadesIgnoreTailsAndClipParametrically) {
  vm::InspectorPlotSample sample{ { -200, -1, -2, -3, -206 }, 0.8, 0.84, std::log10(1.05) };
  const auto fit = vm::InspectorLeftAxis({ sample, sample }, { 0, 1 }, 31, false);
  const auto full = vm::InspectorLeftAxis({ sample, sample }, { 0, 1 }, 31, true);
  EXPECT_DOUBLE_EQ(fit.upper, 0);
  EXPECT_DOUBLE_EQ(fit.lower, -10);
  EXPECT_DOUBLE_EQ(full.lower, -16);
  EXPECT_DOUBLE_EQ(vm::InspectorRatioSpan({ sample }), std::log10(1.25));
  std::array<double, 2> a{ 2, vm::InspectorLogAxis{ -6, 0 }.Normalize(std::log10(3e-6)) },
      b{ 5, vm::InspectorLogAxis{ -6, 0 }.Normalize(std::log10(0.5e-6)) };
  ASSERT_TRUE(vm::ClipInspectorSegment(a, b));
  EXPECT_NEAR(b[0], 2 + 3 * std::log(3.0) / std::log(6.0), 1e-12);
  EXPECT_DOUBLE_EQ(b[1], 0);
  a = { 0, -20 };
  b = { 10, 2 };
  ASSERT_TRUE(vm::ClipInspectorSegment(a, b));
  EXPECT_NEAR(a[0], 100.0 / 11, 1e-12);
  EXPECT_NEAR(b[0], 105.0 / 11, 1e-12);
  EXPECT_DOUBLE_EQ(a[1], 0);
  EXPECT_DOUBLE_EQ(b[1], 1);
  a = { 0, -1 };
  b = { 1, -200 };
  EXPECT_FALSE(vm::ClipInspectorSegment(a, b));
  a = { 0, 0.5 };
  b = { 1, std::numeric_limits<double>::quiet_NaN() };
  EXPECT_FALSE(vm::ClipInspectorSegment(a, b));
  auto pole = sample;
  pole.log_values[3] = 100;
  EXPECT_DOUBLE_EQ(vm::InspectorLeftAxis({ sample, sample, pole, sample }, { 0, 1, 1.0001, 1.0002 }, 31, false).upper,
                   0);
}

TEST(InspectorPlot, AdaptivePeaksUseArclengthNotRefinementCount) {
  vm::InspectorPlotSample peak{ { 3, -1, std::log10(0.02), 0, 0 }, 0, 0, 0 };
  EXPECT_DEATH(vm::InspectorLeftAxis({ peak }, {}, 31, false), "samples/arclengths size mismatch");
  auto tail = peak;
  tail.log_values[0] = -300;
  const auto fit = vm::InspectorLeftAxis({ tail, peak, tail }, { 0, 0.5, 1 }, 7, false);
  EXPECT_DOUBLE_EQ(fit.lower, -2);  // floor(log10(0.02) - 0.2), with T visible.
  EXPECT_DOUBLE_EQ(fit.upper, 4);
  const auto hidden = vm::InspectorLeftAxis({ tail, peak, tail }, { 0, 0.5, 1 }, 6, false);
  EXPECT_DOUBLE_EQ(hidden.upper - hidden.lower, 3);
  std::vector<vm::InspectorPlotSample> samples{ tail, tail };
  std::vector<double> lengths{ 0, 0.999 };
  for (int i = 0; i < 100; ++i) {
    auto spike = tail;
    spike.log_values[3] = spike.log_values[4] = 15;
    samples.push_back(spike);
    lengths.push_back(1 + i * 1e-7);
  }
  samples.push_back(tail);
  lengths.push_back(1.001);
  samples.push_back(tail);
  lengths.push_back(2);
  for (bool full : { false, true }) {
    const auto axis = vm::InspectorLeftAxis(samples, lengths, 30, full);
    EXPECT_EQ(axis.upper, 2);
    EXPECT_LT(axis.lower, tail.log_values[2]);
    EXPECT_LE(axis.upper - axis.lower, full ? 16 : 10);
    EXPECT_EQ(
        vm::InspectorLeftAxis({ peak }, { 0 }, 6, full).upper - vm::InspectorLeftAxis({ peak }, { 0 }, 6, full).lower,
        3);
  }
}

TEST(InspectorPlot, DisplayProjectionCentersLoopsAndPreservesNativeIdentity) {
  vm::Curve curve;
  curve.kind = LUMICE_ANALYZE_SKY_FIBER;
  curve.layer = vm::CurveLayer::kFiber;
  curve.coverage.closed = 1;
  curve.nodes.resize(9);
  curve.segments = { { 0, 8, 0 } };
  std::vector<vm::InspectorPlotSample> samples(9, { { 0, -1, -2, 0, -3 }, 0, 0, 0 });
  for (int i = 0; i < 9; ++i) {
    curve.nodes[i].arclength = i * 0.125;
    curve.nodes[i].param[0] = i;
  }
  samples[1].log_values[4] = 4;
  const auto layout = vm::MakeInspectorPlotLayout(curve, samples);
  EXPECT_EQ(layout.peak, 1);
  EXPECT_DOUBLE_EQ(layout.DisplayX(0.125), 0.5);
  EXPECT_DOUBLE_EQ(layout.slots.front().display_x, 0);
  EXPECT_DOUBLE_EQ(layout.slots.back().display_x, 1);
  EXPECT_DOUBLE_EQ(layout.DisplayX(0.25), 0.625);  // Native and spectral events share this transform.
  for (int i = 0; i < 8; ++i) {
    EXPECT_EQ(layout.NativeIndex(layout.DisplayX(curve.nodes[i].arclength)), i);
    EXPECT_DOUBLE_EQ(curve.nodes[i].param[0], i);
  }
  curve.nodes[5].arclength = 0.64;  // Antipodal seam is between retained nodes.
  const auto between = vm::MakeInspectorPlotLayout(curve, samples);
  EXPECT_GE(between.slots.front().other_index, 0);
  EXPECT_DOUBLE_EQ(between.slots.front().display_x, 0);
  EXPECT_DOUBLE_EQ(between.slots.back().display_x, 1);
  EXPECT_EQ(between.NativeIndex(0), 5);
  EXPECT_EQ(between.NativeIndex(0.11), 6);
  EXPECT_NEAR(between.slots.front().mix, (0.64 - 0.625) / (0.64 - 0.5), 1e-12);
  curve.coverage.closed = 0;
  curve.kind = LUMICE_ANALYZE_CAUSTIC_2D;
  curve.layer = vm::CurveLayer::kCaustic;
  for (int i = 0; i < 9; ++i) {
    curve.nodes[i].sky[0] = std::cos(0.4 - i * 0.1);
    curve.nodes[i].sky[1] = std::sin(0.4 - i * 0.1);
  }
  const auto arc = vm::MakeInspectorPlotLayout(curve, samples);
  EXPECT_TRUE(arc.reversed);
  EXPECT_DOUBLE_EQ(arc.DisplayX(1), 0);
  EXPECT_DOUBLE_EQ(arc.DisplayX(0), 1);
  EXPECT_EQ(arc.NativeIndex(0.25), 6);
  for (auto& node : curve.nodes) {
    node.sky[1] *= -1;
  }
  EXPECT_FALSE(vm::MakeInspectorPlotLayout(curve, samples).reversed);
  for (int i = 0; i < 9; ++i) {
    curve.nodes[i].sky[0] = std::cos(i * 0.1);
    curve.nodes[i].sky[1] = 0;
    curve.nodes[i].sky[2] = std::sin(i * 0.1);
  }
  EXPECT_FALSE(vm::MakeInspectorPlotLayout(curve, samples).reversed);
}

TEST(InspectorPlot, DecimalClosedEndpointsKeepBothPeakEdgesAndCompleteSpan) {
  for (bool reversed : { false, true }) {
    for (double origin : { 0.0, 0.3 }) {
      vm::Curve curve;
      curve.kind = reversed ? LUMICE_ANALYZE_CAUSTIC_2D : LUMICE_ANALYZE_SKY_FIBER;
      curve.layer = reversed ? vm::CurveLayer::kCaustic : vm::CurveLayer::kFiber;
      curve.coverage.closed = 1;
      curve.segments = { { 0, 5, 0 } };
      for (double coordinate : { 0.0, 0.02, 0.04, 0.06, 0.08, 0.1 }) {
        LUMICE_AnalyzeNode node{};
        node.arclength = origin + coordinate;
        node.sky[0] = std::cos(coordinate);
        node.sky[1] = -std::sin(coordinate);
        curve.nodes.push_back(node);
      }
      std::vector<vm::InspectorPlotSample> samples(6, { { 0, 0, 0, 0, 0 }, 0, 0, 0 });
      samples.front().log_values[4] = samples.back().log_values[4] = 1;
      const auto layout = vm::MakeInspectorPlotLayout(curve, samples);
      EXPECT_EQ(layout.reversed, reversed);
      EXPECT_EQ(layout.DisplayX(curve.nodes.front().arclength), layout.DisplayX(curve.nodes.back().arclength));
      double span = 0;
      bool first_edge = false, last_edge = false;
      for (size_t i = 1; i < layout.slots.size(); ++i) {
        const auto& a = layout.slots[i - 1];
        const auto& b = layout.slots[i];
        if (b.connect) {
          span += b.display_x - a.display_x;
          const auto pair = std::minmax(a.native_index, b.native_index);
          first_edge |= a.other_index < 0 && b.other_index < 0 && pair.first == 0 && pair.second == 1;
          last_edge |= a.other_index < 0 && b.other_index < 0 && pair.first == 4 && pair.second == 5;
        }
      }
      EXPECT_NEAR(span, layout.length, 1e-15);
      EXPECT_TRUE(first_edge && last_edge);
    }
  }
}

TEST(InspectorPlot, NativeFactorsCollapsedMeansAndSpectralZeroLimits) {
  vm::Curve curve;
  curve.kind = LUMICE_ANALYZE_FAMILY_1D;
  vm::CurveDetails data;
  data.nodes.resize(1);
  auto& p = data.nodes[0].profile.emplace();
  p.context_valid = p.main.valid = true;
  p.main.area = 0.2;
  p.main.transmission = 0.5;
  p.log_rho.value = std::log(3.0);
  p.geometry.status = 1;
  p.geometry.inverse_normal_jacobian = 4;
  p.geometry.lateral_beta = -0.25;
  p.geometry.fold_concentration = 8;
  auto sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_NEAR(sample.log_values[4], std::log10(1.2), 1e-12);
  p.log_rho.value = -std::numeric_limits<double>::infinity();
  EXPECT_EQ(vm::InspectorSample(curve, data, 0, false).log_values[4], -std::numeric_limits<double>::infinity());
  p.log_rho.value = std::numeric_limits<double>::quiet_NaN();
  EXPECT_NEAR(vm::InspectorSample(curve, data, 0, false).log_values[4], std::log10(0.4), 1e-12);
  curve.kind = LUMICE_ANALYZE_CAUSTIC_2D;
  EXPECT_DOUBLE_EQ(vm::InspectorSample(curve, data, 0, false).log_values[3], std::log10(8.0));
  curve.kind = LUMICE_ANALYZE_SKY_FIBER;
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 0, false).log_values[4]));
  p.log_rho.value = std::log(3.0);
  EXPECT_NEAR(vm::InspectorSample(curve, data, 0, false).log_values[4], std::log10(1.2), 1e-12);
  curve.kind = LUMICE_ANALYZE_CAUSTIC_2D;
  curve.segments = { { 0, 0, 1, 1 }, { 0, 0, 0, 1 } };
  p.geometry.status = 0;
  sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_TRUE(std::isnan(sample.log_values[3]));
  EXPECT_NEAR(sample.log_values[4], std::log10(0.3), 1e-12);  // rho*A*T, no fictitious Fold.
  curve.segments.clear();
  p.geometry.status = 5;  // Positive poles are distinct from missing data.
  sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_TRUE(sample.divergent[3]);
  EXPECT_TRUE(sample.divergent[4]);
  p.main.transmission = 0;
  EXPECT_FALSE(vm::InspectorSample(curve, data, 0, false).divergent[4]);
  p.main.transmission = 0.5;
  p.log_rho.value = -std::numeric_limits<double>::infinity();
  EXPECT_FALSE(vm::InspectorSample(curve, data, 0, false).divergent[4]);
  p.log_rho.value = std::log(3.0);
  curve.kind = LUMICE_ANALYZE_COLLAPSED_2D;
  auto& c = data.nodes[0].collapsed.emplace();
  c.available = 1;
  c.integral = 20;
  c.average = 0.1;
  c.area_average = 0.25;
  c.effective_transmission = 0.4;
  c.line_density = 2;
  sample = vm::InspectorSample(curve, data, 0, false);
  EXPECT_DOUBLE_EQ(sample.log_values[4], -1);
  EXPECT_DOUBLE_EQ(sample.log_values[1], std::log10(0.25));
  EXPECT_DOUBLE_EQ(sample.log_values[2], std::log10(0.4));
  EXPECT_DOUBLE_EQ(vm::InspectorSample(curve, data, 0, true).log_values[4], std::log10(2.0));
  data.spectral_integrals = { { c, c } };
  data.spectral_integrals[0][1].effective_transmission = 0;
  EXPECT_DOUBLE_EQ(vm::InspectorSample(curve, data, 0, false).log_ratio, -std::log10(50.0));
  c.budget_truncated = 1;
  c.available = 0;
  c.integral = c.average = c.area_integral = c.area_average = std::numeric_limits<double>::quiet_NaN();
  const auto incomplete = vm::InspectorSample(curve, data, 0, false);
  EXPECT_TRUE(std::isnan(incomplete.log_values[1]));
  EXPECT_TRUE(std::isnan(incomplete.log_values[2]));
  EXPECT_TRUE(std::isnan(incomplete.log_values[4]));
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 0, true).log_values[4]));
  data.spectral_integrals[0][0].budget_truncated = 1;
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 0, false).log_ratio));
  data.spectral_integrals[0][0].budget_truncated = 0;
  data.spectral_integrals[0][1].budget_truncated = 1;
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 0, false).log_ratio));
  curve.collapsed_fiber = true;
  p.wavelengths = { p.main, p.main };
  p.wavelengths[0].transmission = 0;
  sample = vm::InspectorSample(curve, data, 0, false, 0.07);
  EXPECT_DOUBLE_EQ(sample.log_values[4], std::log10(0.07));
  EXPECT_DOUBLE_EQ(sample.log_ratio, std::log10(50.0));
  EXPECT_DOUBLE_EQ(vm::InspectorRatioSpan({ sample }), std::log10(50.0));
  p.wavelengths[1].transmission = 0;
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, data, 0, false).log_ratio));
}

LUMICE_AnalyzeCrystal Shape() {
  LUMICE_AnalyzeCrystal c{};
  c.height = 1;
  std::fill_n(c.face_distance, 6, 1.0);
  return c;
}
LUMICE_CrystalShape Ensemble() {
  LUMICE_CrystalShape c{};
  c.height.center = 1;
  for (auto& d : c.face_distance) {
    d.center = 1;
  }
  c.azimuth = { LUMICE_DIST_UNIFORM, 0, 360 };
  c.zenith = { LUMICE_DIST_UNIFORM, 90, 180 };
  c.roll = { LUMICE_DIST_UNIFORM, 0, 360 };
  return c;
}
template <class T, void (*Destroy)(T**)>
struct Release {
  void operator()(T* p) const { Destroy(&p); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Release<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;
using Density = std::unique_ptr<LUMICE_AnalyzeDensity, Release<LUMICE_AnalyzeDensity, LUMICE_AnalyzeDensityDestroy>>;
std::array<double, 9> Pose(double azimuth, double zenith, double roll) {
  const double a = azimuth - kPi, t = -zenith;
  const double ca = std::cos(a), sa = std::sin(a), ct = std::cos(t), st = std::sin(t);
  const double cr = std::cos(roll), sr = std::sin(roll);
  return { ca * ct * cr - sa * sr,
           -ca * ct * sr - sa * cr,
           ca * st,
           sa * ct * cr + ca * sr,
           -sa * ct * sr + ca * cr,
           sa * st,
           -st * cr,
           st * sr,
           ct };
}
TEST(AnalyzeViewModel, FiberMembershipUsesPoseAndBothLowitzSheetsWithoutPoleGauges) {
  LUMICE_AnalyzeManifold column{}, lowitz{}, parry{}, plate{}, random{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &column), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(4, 0.3, &lowitz), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(3, 0.3, &parry), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(1, 0, &plate), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &random), LUMICE_OK);
  const auto belongs = [](const auto& manifold, double az, double zen, double roll) {
    return vm::PoseLiesInManifold(Pose(az, zen, roll).data(), manifold);
  };
  EXPECT_TRUE(belongs(column, 0.7, kPi / 2, -1.2));
  EXPECT_FALSE(belongs(column, 0.7, kPi / 2 + 0.02, -1.2));
  EXPECT_TRUE(belongs(column, 0.7, kPi / 2 + 5e-5, -1.2));
  EXPECT_FALSE(vm::PoseLiesInManifold(Pose(0.7, kPi / 2 + 5e-5, -1.2).data(), column, 1e-6));
  for (double zen : { -2.7, -0.4, -1e-10, 0.0, 1e-10, 0.4, 2.7, kPi }) {
    EXPECT_TRUE(belongs(lowitz, 0.8, zen, 0.3)) << zen;
  }
  EXPECT_FALSE(belongs(lowitz, 0.8, -0.4, 0.5));
  EXPECT_TRUE(belongs(parry, 0.8, kPi / 2, 0.3 + 2 * kPi));
  EXPECT_FALSE(belongs(parry, 0.8, kPi / 2, 0.3 + kPi));  // A plane alone cannot identify signed roll.
  EXPECT_FALSE(belongs(parry, 0.8, 0.4, 0.3));
  EXPECT_TRUE(belongs(plate, -2.4, 0, 1.7));
  EXPECT_TRUE(belongs(plate, 1.2, 1e-10, -0.6));
  EXPECT_FALSE(belongs(plate, 1.2, 0.01, -0.6));
  EXPECT_TRUE(belongs(random, 1.2, 0.4, -0.6));

  // Column 2 fixes azimuth with the production az-pi convention, not its antipode.
  auto bounded = column;
  bounded.axes[0] = { 0, 0.7, 0, 0, 0 };
  EXPECT_TRUE(belongs(bounded, 0.7, kPi / 2, 0.2));
  EXPECT_FALSE(belongs(bounded, 0.7 + kPi, kPi / 2, 0.2));
  bounded.axes[1] = { 1, 0, 0.2, 0.8, 0 };
  EXPECT_TRUE(belongs(bounded, 0.7, 0.5, 0.2));
  EXPECT_FALSE(belongs(bounded, 0.7, 1.0, 0.2));
  auto pole = plate;
  pole.axes[0] = { 0, 0.7, 0, 0, 0 };
  pole.axes[2] = { 0, 0.2, 0, 0, 0 };
  EXPECT_TRUE(belongs(pole, 0.4, 0, 0.5));  // Same az+roll at the north pole.
  EXPECT_FALSE(belongs(pole, 0.4, 0, 0.6));
  pole.axes[1].value = kPi;
  EXPECT_TRUE(belongs(pole, 0.4, kPi, -0.1));  // Same az-roll at the south pole.
  EXPECT_FALSE(belongs(pole, 0.4, kPi, 0.1));

  vm::Curve curve;
  EXPECT_EQ(vm::ClassifyFiberMembership(curve, column), vm::FiberDomainMembership::kUnknown);
  for (double zen : { -0.4, 0.4, kPi, 0.0 }) {
    LUMICE_AnalyzeNode node{};
    const auto pose = Pose(0.8, zen, 0.3);
    std::copy(pose.begin(), pose.end(), node.pose);
    std::fill_n(node.param, 3, 999);  // Membership must not read native chart parameters.
    curve.nodes.push_back(node);
  }
  EXPECT_EQ(vm::ClassifyFiberMembership(curve, lowitz), vm::FiberDomainMembership::kInFamily);
  EXPECT_EQ(vm::ClassifyFiberMembership(curve, random), vm::FiberDomainMembership::kUnknown);
  EXPECT_EQ(vm::ClassifyFiberMembership(curve, column), vm::FiberDomainMembership::kOffFamily);
  const auto tilted = Pose(0.8, 0.4, 0.5);
  std::copy(tilted.begin(), tilted.end(), curve.nodes.back().pose);
  EXPECT_EQ(vm::ClassifyFiberMembership(curve, lowitz), vm::FiberDomainMembership::kOffFamily);
  for (const auto& manifold : { column, parry, plate }) {
    curve.nodes.resize(1);
    const auto pose = Pose(0.8, manifold.axes[1].value, manifold.axes[2].free_axis ? 1.7 : manifold.axes[2].value);
    std::copy(pose.begin(), pose.end(), curve.nodes[0].pose);
    EXPECT_EQ(vm::ClassifyFiberMembership(curve, manifold), vm::FiberDomainMembership::kInFamily);
    curve.nodes[0].pose[8] = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(vm::ClassifyFiberMembership(curve, manifold), vm::FiberDomainMembership::kOffFamily);
  }
}

TEST(AnalyzeViewModel, FamilyFibersPrecedeOffFamilyBranchesWithExplicitLabels) {
  vm::Curve off;
  off.kind = LUMICE_ANALYZE_SKY_FIBER;
  off.layer = vm::CurveLayer::kFiber;
  off.segments = { { 0, 1, 0 } };
  off.fiber_membership = vm::FiberDomainMembership::kOffFamily;
  auto family = off;
  family.fiber_membership = vm::FiberDomainMembership::kInFamily;
  family.segments.clear();  // Even incomplete diagnostics keep the family grouping priority.
  auto unknown = off;
  unknown.fiber_membership = vm::FiberDomainMembership::kUnknown;
  const std::vector<vm::Curve> curves{ off, family, unknown, family };
  EXPECT_EQ(vm::InspectorCurveOrder(curves), (std::vector<int>{ 1, 3, 2, 0 }));
  EXPECT_EQ(vm::InspectorCurveLabel(curves, 1), "Family (Q^2) / Sky-point fiber #1");
  EXPECT_EQ(vm::InspectorCurveLabel(curves, 0), "Off-family SO(3) / Sky-point fiber #4");
  EXPECT_EQ(vm::InspectorCurveLabel(unknown, 2), "Sky-point fiber #2");
}

Path MakePath(double n = kN, std::vector<int> faces = { 3, 5 }) {
  const auto shape = Shape();
  LUMICE_AnalyzePath* raw = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&shape, faces.data(), static_cast<int>(faces.size()), n, &raw), LUMICE_OK);
  return Path(raw);
}

TEST(AnalyzeViewModel, PhysicalExpansionKeepsLabelClassesOutAndRetainsThePoleFoldSubgroup) {
  // raypath-symmetry.md §1.1/§2a/§2b/§3. Exact member anchors from
  // ExpandRaypathClassApi.LabelAndPhysicalClassesDifferWhereTheCrystalLacksTheSymmetry
  // and .LowitzAxisPhysicalPBDExpandsToTheFourMemberClass (test_c_api.cpp).
  auto c = Ensemble();
  c.zenith = { LUMICE_DIST_NO_RANDOM, 90, 0 };
  c.roll = { LUMICE_DIST_NO_RANDOM, 0, 0 };
  for (int i = 1; i < 6; i += 2) {
    c.face_distance[i].center = 1.2f;
  }
  std::vector<std::vector<int>> members;
  ASSERT_EQ(vm::ExpandPhysicalMembers(c, { 3, 5 }, LUMICE_RAYPATH_SYMMETRY_P, members), LUMICE_OK);
  EXPECT_EQ(members, (std::vector<std::vector<int>>{ { 3, 5 } }));
  int label[LUMICE_MAX_RAYPATH_CLASS_MEMBERS * 2]{}, count = 0;
  const int word[]{ 3, 5 };
  ASSERT_EQ(
      LUMICE_ExpandRaypathClass(&c, word, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_LABEL, label, &count),
      LUMICE_OK);
  EXPECT_EQ(count, 6);
  c.roll = { LUMICE_DIST_UNIFORM, 0, 360 };
  ASSERT_EQ(vm::ExpandPhysicalMembers(c, { 3, 5 }, LUMICE_RAYPATH_SYMMETRY_P, members), LUMICE_OK);
  EXPECT_EQ((std::set<std::vector<int>>(members.begin(), members.end())),
            (std::set<std::vector<int>>{ { 3, 5 }, { 5, 7 }, { 7, 3 } }));
  c = Ensemble();
  c.zenith = { LUMICE_DIST_GAUSS, 0, 40 };
  c.roll = { LUMICE_DIST_GAUSS, 0, 0.3f };
  ASSERT_EQ(vm::ExpandPhysicalMembers(c, { 3, 5 }, 7, members), LUMICE_OK);
  EXPECT_EQ((std::set<std::vector<int>>(members.begin(), members.end())),
            (std::set<std::vector<int>>{ { 3, 5 }, { 3, 7 }, { 6, 8 }, { 6, 4 } }));
}

TEST(AnalyzeViewModel, SkyDistinctMembersUseProperRetainedOrbitsAndPreserveRawMultiplicity) {
  // raypath-elements.md §4/§5: P_k and H_a have identity sky action;
  // B and D separately mirror the sky, but their retained composite H_0 does not.
  auto c = Ensemble();
  c.zenith = { LUMICE_DIST_GAUSS, 90, 1 };
  c.roll = { LUMICE_DIST_GAUSS, 0, 1 };
  const auto check = [&](const std::vector<int>& faces, int symmetry, const std::vector<std::vector<int>>& expected,
                         const std::vector<int>& multiplicities) {
    std::vector<vm::SkyDistinctMember> members;
    ASSERT_EQ(vm::ExpandSkyDistinctMembers(c, faces, symmetry, members), LUMICE_OK);
    ASSERT_EQ(members.size(), expected.size());
    int total = 0;
    for (size_t i = 0; i < members.size(); ++i) {
      EXPECT_EQ(members[i].faces, expected[i]);
      EXPECT_EQ(members[i].multiplicity, multiplicities[i]);
      total += members[i].multiplicity;
    }
    std::vector<std::vector<int>> raw;
    ASSERT_EQ(vm::ExpandPhysicalMembers(c, faces, symmetry, raw), LUMICE_OK);
    EXPECT_EQ(total, static_cast<int>(raw.size()));
  };
  check({ 4, 1 }, 2, { { 4, 1 }, { 4, 2 } }, { 1, 1 });
  check({ 4, 1 }, 4, { { 4, 1 }, { 8, 1 } }, { 1, 1 });
  check({ 4, 1 }, 6, { { 4, 1 }, { 4, 2 } }, { 2, 2 });
  check({ 8, 2 }, 0, { { 8, 2 } }, { 1 });
  c.zenith = { LUMICE_DIST_NO_RANDOM, 0, 0 };
  c.roll = { LUMICE_DIST_UNIFORM, 0, 360 };
  check({ 3, 5 }, 5, { { 3, 5 }, { 3, 7 } }, { 6, 6 });
  c.zenith = { LUMICE_DIST_NO_RANDOM, 90, 0 };
  check({ 3, 5 }, 7, { { 3, 5 } }, { 12 });
  c = Ensemble();
  c.zenith = { LUMICE_DIST_GAUSS, 0, 40 };
  c.roll = { LUMICE_DIST_GAUSS, 0, 0.3f };
  check({ 3, 5 }, 7, { { 3, 5 }, { 3, 7 } }, { 2, 2 });  // exact pole-fold P_3 only
}

TEST(AnalyzeViewModel, SkyDistinctMembersRefuseUnprovenShapeAndPoseMerges) {
  auto c = Ensemble();
  c.zenith = { LUMICE_DIST_GAUSS, 90, 1 };
  c.roll = { LUMICE_DIST_GAUSS, 0, 1 };
  const auto separate = [&] {
    std::vector<std::vector<int>> raw;
    std::vector<vm::SkyDistinctMember> members;
    ASSERT_EQ(vm::ExpandPhysicalMembers(c, { 4, 1 }, 7, raw), LUMICE_OK);
    ASSERT_EQ(vm::ExpandSkyDistinctMembers(c, { 4, 1 }, 7, members), LUMICE_OK);
    std::sort(raw.begin(), raw.end());
    ASSERT_EQ(members.size(), raw.size());
    for (size_t i = 0; i < members.size(); ++i) {
      EXPECT_EQ(members[i].faces, raw[i]);
      EXPECT_EQ(members[i].multiplicity, 1);
    }
  };
  c.roll.type = LUMICE_DIST_ZIGZAG;  // no proof of roll-reflection invariance
  separate();
  c.roll = { LUMICE_DIST_GAUSS, 0.000001f, 1 };
  separate();  // frozen bit-level D tolerance is not an exact retention proof
  c.roll.center = 0;
  c.zenith.center = 90.00001f;
  separate();  // same distinction for the equator/half-turn
  c.zenith.center = 90;
  c.azimuth = { LUMICE_DIST_GAUSS, 0, 1 };
  separate();
  c.azimuth = { LUMICE_DIST_UNIFORM, 0, 360 };
  for (int i = 0; i < 6; ++i) {
    c.face_distance[i].center = 1 + 0.000001f * i;
  }
  separate();  // Approximate geometric gates cannot justify an exact sky-map quotient.
  for (int i = 0; i < 6; ++i) {
    c.face_distance[i].center = 1 + 0.03f * i;
  }
  separate();  // no prism reflection, hence no H_a, even though B survives
  std::vector<vm::SkyDistinctMember> members;
  EXPECT_EQ(vm::ExpandSkyDistinctMembers(c, {}, 7, members), LUMICE_ERR_INVALID_VALUE);
}

TEST(AnalyzeViewModel, ClassBandMapWeightsLiteralPowerAndRetainsImmutableUnavailableStates) {
  const LUMICE_AnalyzeAxisLaw law{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&law, &raw_density), LUMICE_OK);
  Density density(raw_density);
  const std::array<double, 3> sun{ 1, 0, 0 };
  std::vector<LUMICE_AnalyzeSkyPixel> pixels(2);
  for (int i = 0; i < 2; ++i) {
    auto& p = pixels[i];
    p.centre[0] = i == 0 ? 1 : -1;
    for (int k = 0; k < 4; ++k) {
      const double y = k == 0 || k == 3 ? -0.05 : 0.05, z = k < 2 ? -0.1 : 0.1;
      const double length = std::hypot(1., y, z);
      p.corners[k][0] = p.centre[0] / length;
      p.corners[k][1] = y / length;
      p.corners[k][2] = z / length;
    }
    p.solid_angle = 4 * std::atan(0.005 / std::hypot(1., 0.05, 0.1));
  }
  std::vector<vm::MemberTrace> members(2);
  members[0].faces = { 3, 6 };
  members[0].multiplicity = 2;
  members[1].faces = { 4, 7 };
  members[1].multiplicity = 3;
  double mass = 0, error = 0, brightness = 0;
  const auto add_literal = [&](const vm::MemberTrace& member) {
    auto path = MakePath(kN, member.faces);
    vm::SkyBrightnessMap literal;
    ASSERT_EQ(literal.Query(path.get(), density.get(), sun, 32, pixels), LUMICE_OK);
    const auto view = literal.View();
    ASSERT_TRUE(view && view->rank_zero && view->pixel_count == 2);
    mass += member.multiplicity * view->mass;
    error += member.multiplicity * view->mass_error;
    brightness += member.multiplicity * view->brightness[0];
  };
  for (const auto& member : members) {
    add_literal(member);
  }
  vm::SkyBrightnessMap map;
  ASSERT_EQ(map.QueryClass(Shape(), members, kN, density.get(), sun, 64, pixels), LUMICE_OK);
  const auto frozen = map;
  auto view = map.View();
  ASSERT_TRUE(view && view->rank_zero && view->pixel_count == 2);
  EXPECT_EQ(view->completed_samples, 64);  // Shared class budget; multiplicity is not a sample count.
  EXPECT_EQ(view->point_mass_pixel, 0);
  EXPECT_TRUE(view->mass_converged);
  EXPECT_GT(view->mass, 0);
  EXPECT_DOUBLE_EQ(view->mass, mass);
  EXPECT_DOUBLE_EQ(view->mass_error, error);
  EXPECT_DOUBLE_EQ(view->brightness[0], brightness);
  EXPECT_DOUBLE_EQ(view->brightness[1], 0);
  vm::QueryTicket stop;
  stop.RequestStop();
  ASSERT_EQ(map.QueryClass(Shape(), members, kN, density.get(), sun, 64, pixels, stop.Control()), LUMICE_OK);
  view = map.View();
  ASSERT_TRUE(view);
  EXPECT_TRUE(view->truncated);
  EXPECT_EQ(view->pixel_count, 0);
  EXPECT_EQ(view->brightness, nullptr);
  EXPECT_TRUE(std::isnan(view->mass));
  EXPECT_FALSE(view->mass_converged);
  auto pinned_law = law;
  pinned_law.roll = { 0, 0, 0 };
  raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&pinned_law, &raw_density), LUMICE_OK);
  Density pinned(raw_density);
  ASSERT_EQ(map.QueryClass(Shape(), members, kN, pinned.get(), sun, 64, pixels), LUMICE_OK);
  ASSERT_TRUE(map.View());
  EXPECT_TRUE(map.View()->pinned);
  EXPECT_EQ(map.View()->brightness, nullptr);
  auto path = MakePath();
  EXPECT_EQ(map.Query(path.get(), density.get(), sun, 0, pixels), LUMICE_ERR_INVALID_VALUE);
  EXPECT_FALSE(map.View());
  EXPECT_EQ(map.QueryClass(Shape(), {}, kN, density.get(), sun, 64, pixels), LUMICE_ERR_INVALID_VALUE);
  EXPECT_FALSE(map.View());
  ASSERT_TRUE(frozen.View() && frozen.View()->pixel_count == 2);
  EXPECT_DOUBLE_EQ(frozen.View()->brightness[0], brightness);
}

TEST(AnalyzeViewModel, SkeletonHintsAreOverridableAndNeverRewriteTheLaw) {
  // Manifold dimensions: spec §2.2A and AnalyzeCapi.FamilyAxesDensityAndPoleCovarianceAnchors.
  struct Row {
    LUMICE_AnalyzeDistribution latitude, roll;
    vm::Skeleton expected;
    int dimension;
  };
  const Row rows[]{
    { { 1, 0, 180 }, { 1, 0, 360 }, vm::Skeleton::kRandom, 3 },
    // The default Random zenith (uniform, 0, 360) maps to latitude center 90.
    { { LUMICE_DIST_UNIFORM, 90, 360 }, { LUMICE_DIST_UNIFORM, 0, 360 }, vm::Skeleton::kRandom, 3 },
    { { LUMICE_DIST_UNIFORM, 0, 360 }, { LUMICE_DIST_UNIFORM, 0, 360 }, vm::Skeleton::kRandom, 3 },
    { { LUMICE_DIST_UNIFORM, 90, 360 }, { LUMICE_DIST_NO_RANDOM, 30, 0 }, vm::Skeleton::kLowitz, 2 },
    { { 5, 90, 3 }, { 1, 0, 360 }, vm::Skeleton::kPlate, 1 },
    { { 5, 0, 3 }, { 1, 0, 360 }, vm::Skeleton::kColumn, 2 },
    { { 5, 0, 3 }, { 0, 30, 0 }, vm::Skeleton::kParry, 1 },
    { { 5, 90, 3 }, { 0, 30, 0 }, vm::Skeleton::kLowitz, 2 },
  };
  vm::AnalyzeViewModel model;
  for (const auto& row : rows) {
    const LUMICE_AnalyzeAxisLaw law{ { 1, 0, 360 }, row.latitude, row.roll };
    EXPECT_EQ(vm::RecommendSkeleton(law).family, row.expected);
    model.SetRecommendation(law);
    EXPECT_EQ(model.Recommendation().family, row.expected);
    LUMICE_AnalyzeManifold manifold{};
    EXPECT_EQ(model.Manifold(manifold), LUMICE_OK);
    int dimension = -1;
    EXPECT_EQ(LUMICE_AnalyzeManifoldValidate(&manifold, &dimension), LUMICE_OK);
    EXPECT_EQ(dimension, row.dimension);
    EXPECT_FLOAT_EQ(law.latitude.spread, row.latitude.spread);
    EXPECT_FALSE(model.HasSkeletonOverride());
  }
  model.ChooseSkeleton(vm::Skeleton::kParry, kPi / 6);
  const LUMICE_AnalyzeAxisLaw random{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  model.SetRecommendation(random);
  EXPECT_EQ(model.Recommendation().family, vm::Skeleton::kRandom);
  EXPECT_EQ(model.EffectiveSkeleton().family, vm::Skeleton::kParry);
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(model.Manifold(manifold), LUMICE_OK);
  EXPECT_NEAR(manifold.axes[2].value, kPi / 6, 1e-14);
  model.FollowRecommendation();
  EXPECT_EQ(model.EffectiveSkeleton().family, vm::Skeleton::kRandom);
  EXPECT_FALSE(model.HasSkeletonOverride());
}

TEST(AnalyzeViewModel, LampFullDomainNeverBecomesFixedTiltAndKeepsMonteCarloCapabilities) {
  vm::InspectorInput input;
  input.lamp.emplace();
  input.ensemble = Ensemble();
  input.faces = { 3, 5 };
  input.sun = { 1, 0, 0 };
  const auto check = [&](float center, float spread) {
    SCOPED_TRACE(::testing::Message() << "center=" << center << " spread=" << spread);
    input.law = { { LUMICE_DIST_UNIFORM, 0, 360 },
                  { LUMICE_DIST_UNIFORM, center, spread },
                  { LUMICE_DIST_UNIFORM, 0, 360 } };
    vm::AnalyzeViewModel model;
    model.SetRecommendation(input.law);
    LUMICE_AnalyzeManifold manifold{};
    ASSERT_EQ(vm::InspectorLampManifold(input, model, manifold), LUMICE_OK);
    int dimension = -1;
    ASSERT_EQ(LUMICE_AnalyzeManifoldValidate(&manifold, &dimension), LUMICE_OK);
    EXPECT_EQ(dimension, 3);
    EXPECT_EQ(model.EffectiveSkeleton().family, vm::Skeleton::kRandom);
    ASSERT_NE(vm::InspectorLampUnavailable(input, model), nullptr);
    EXPECT_NE(std::string(vm::InspectorLampUnavailable(input, model)).find("MC Path Preview"), std::string::npos);
    const auto capabilities = vm::DeriveInspectorCapabilities(input, true);
    EXPECT_TRUE(capabilities.has_sky_raster);
    EXPECT_TRUE(capabilities.has_distance_profile);
    vm::CurveSet paths;
    ASSERT_EQ(vm::PrepareInspectorLampPaths(input, manifold, paths), LUMICE_OK);
    ASSERT_FALSE(paths.members.empty());
    EXPECT_TRUE(paths.curves.empty());
    EXPECT_EQ(paths.dimension, 3);
    for (const auto& member : paths.members) {
      EXPECT_FALSE(member.source);
    }
  };
  for (float center : { 0.0f, 37.0f, 90.0f }) {
    for (float spread : { 180.0f, 360.0f }) {
      check(center, spread);
    }
  }
  // A genuinely fixed noncanonical tilt still has two periodic axes.
  input.law.latitude = { LUMICE_DIST_NO_RANDOM, 37, 0 };
  vm::AnalyzeViewModel model;
  model.SetRecommendation(input.law);
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(vm::InspectorLampManifold(input, model, manifold), LUMICE_OK);
  int dimension = -1;
  ASSERT_EQ(LUMICE_AnalyzeManifoldValidate(&manifold, &dimension), LUMICE_OK);
  EXPECT_EQ(dimension, 2);
  EXPECT_NEAR(manifold.axes[1].value, 53 * kPi / 180, 1e-14);
  EXPECT_EQ(vm::InspectorLampUnavailable(input, model), nullptr);
  input.law.latitude = { LUMICE_DIST_NO_RANDOM, 90, 0 };
  model.SetRecommendation(input.law);
  ASSERT_EQ(vm::InspectorLampManifold(input, model, manifold), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeManifoldValidate(&manifold, &dimension), LUMICE_OK);
  EXPECT_EQ(dimension, 1);
}

TEST(AnalyzeViewModel, AssemblyPreservesPointImagesEventsAndCoverageWithoutInventingBreaks) {
  // Spec §2.2B is the value-schema oracle, not a solver run: a closed corridor
  // is metadata, not permission to delete a segment; parameter length is not sky length.
  LUMICE_AnalyzeNode nodes[2]{};
  nodes[0].sky[0] = 1;
  nodes[1].sky[0] = 1;
  nodes[1].arclength = kPi;
  const LUMICE_AnalyzeSegment segments[]{ { 0, 1, 1, 0 } };
  LUMICE_AnalyzeEvent events[7]{};
  const char* labels[]{ "Optical boundary [0]",
                        "Parameter domain boundary [1]",
                        "Finite-crystal corridor cutoff [2]",
                        "Total internal reflection onset [3]",
                        "Caustic cusp [4]",
                        "Stationary sky point [5]",
                        "Locus singularity [6]" };
  for (int i = 0; i < 7; ++i) {
    events[i].kind = i;
    events[i].detail_index = i;
    events[i].arclength = kPi;
    events[i].sky[0] = 1;
  }
  LUMICE_AnalyzeCurve source{};
  source.nodes = nodes;
  source.node_count = 2;
  source.segments = segments;
  source.segment_count = 1;
  source.events = events;
  source.event_count = 7;
  source.coverage.budget_truncated = 1;
  source.coverage.unresolved_singularities = 1;
  const vm::CurveLayer layers[]{ vm::CurveLayer::kFamily, vm::CurveLayer::kCaustic, vm::CurveLayer::kCollapsed,
                                 vm::CurveLayer::kFiber };
  const char* curve_names[]{ "Family trajectory", "Caustic locus", "Collapsed sky image", "Sky-point fiber" };
  const auto check_kind = [&](int kind) {
    source.kind = kind;
    const auto curve = vm::AssembleCurve(source, 0, 0);
    EXPECT_EQ(curve.layer, layers[kind]);
    EXPECT_STREQ(vm::CurveName(kind), curve_names[kind]);
    ASSERT_EQ(curve.nodes.size(), 2u);
    EXPECT_DOUBLE_EQ(curve.nodes[1].arclength, kPi);
    ASSERT_EQ(curve.segments.size(), 1u);
    EXPECT_EQ(curve.segments[0].kind, 1);
    EXPECT_EQ(curve.segments[0].corridor_open, 0);
    EXPECT_EQ(curve.coverage.budget_truncated, 1);
    EXPECT_EQ(curve.coverage.unresolved_singularities, 1);
    ASSERT_EQ(curve.events.size(), 7u);
    for (int i = 0; i < 7; ++i) {
      EXPECT_EQ(curve.events[i].label, labels[i]);
      EXPECT_DOUBLE_EQ(curve.events[i].value.arclength, kPi);
    }
  };
  for (int kind = 0; kind < 4; ++kind) {
    check_kind(kind);
  }
  auto point = vm::AssembleCurve(source, 0, 0);
  EXPECT_FALSE(vm::InspectorPointImage(point));  // SO(3) fibers keep their 1/J factor.
  point.kind = LUMICE_ANALYZE_CAUSTIC_2D;
  point.layer = vm::CurveLayer::kCaustic;
  const auto set_sky = [&](double az) {
    point.nodes.front().sky[0] = std::cos(20 * kPi / 180) * std::cos(az * kPi / 180);
    point.nodes.front().sky[1] = std::cos(20 * kPi / 180) * std::sin(az * kPi / 180);
    point.nodes.front().sky[2] = std::sin(20 * kPi / 180);
  };
  set_sky(180);
  EXPECT_EQ(vm::InspectorCurveLabel(point, 3), "Point singularity (+20.0\xC2\xB0, 180.0\xC2\xB0)");
  const std::vector<vm::Curve> duplicates{ point, point };
  EXPECT_EQ(vm::InspectorCurveLabel(duplicates, 0), vm::InspectorCurveLabel(point, 1) + " #1");
  EXPECT_EQ(vm::InspectorCurveLabel(duplicates, 1), vm::InspectorCurveLabel(point, 1) + " #2");
  auto arc = point;
  arc.segments.front().kind = 0;
  const auto order = vm::InspectorCurveOrder({ point, arc, arc });
  EXPECT_EQ(order, (std::vector<int>{ 1, 2, 0 }));
  EXPECT_EQ(vm::InspectorCurveLabel(arc, 1), "Caustic arc #1");
  EXPECT_EQ(vm::InspectorCurveLabel(arc, 2), "Caustic arc #2");
  auto collapsed = arc;
  collapsed.kind = LUMICE_ANALYZE_COLLAPSED_2D;
  collapsed.layer = vm::CurveLayer::kCollapsed;
  EXPECT_EQ(vm::InspectorCurveLabel(std::vector<vm::Curve>{ arc, collapsed }, 1), "Collapsed arc #2");
  point.kind = LUMICE_ANALYZE_FAMILY_1D;
  set_sky(120);
  EXPECT_EQ(vm::InspectorCurveLabel(point, 1), "Point halo (+20.0\xC2\xB0, 120.0\xC2\xB0)");
  point.nodes.front().pose[0] = -1;
  point.nodes.back().pose[0] = 1;
  EXPECT_EQ(vm::InspectorNearestPose(point, point.nodes.back()), 1);
}

TEST(AnalyzeViewModel, DefaultPointImagesKeepSemanticIdentityAndNativeFactorTotals) {
  const auto check = [](std::vector<int> faces, bool plate, bool all_point) {
    SCOPED_TRACE(::testing::PrintToString(faces));
    vm::InspectorInput input;
    input.shape = Shape();
    input.shape.height = 2;
    input.ensemble = Ensemble();
    input.faces = faces;
    input.sun = { std::cos(20 * kPi / 180), 0, std::sin(20 * kPi / 180) };
    input.law = { { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
    LUMICE_AnalyzeManifold manifold{};
    ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(plate ? 1 : 2, 0, &manifold), LUMICE_OK);
    vm::CurveSet curves;
    ASSERT_EQ(vm::TracePhysicalClass(input.ensemble, input.shape, faces, 0, kN, input.sun.data(), manifold, curves),
              LUMICE_OK);
    ASSERT_FALSE(curves.curves.empty());
    int positive = 0, moving = 0;
    for (int ci = 0; ci < static_cast<int>(curves.curves.size()); ++ci) {
      const auto& curve = curves.curves[ci];
      const bool point = vm::InspectorPointImage(curve);
      EXPECT_TRUE(point || !all_point);
      moving += !point;
      EXPECT_EQ(vm::InspectorCurveLabel(curves.curves, ci)
                    .find(point ? (plate ? "Point halo" : "Point singularity") : "Caustic arc"),
                0u);
      vm::CurveDetails details;
      if (vm::QueryCurveDetails(input, curves, ci, manifold, details) != LUMICE_OK) {
        ADD_FAILURE() << "Default profile failed";
        continue;
      }
      for (int i = 0; i < static_cast<int>(details.nodes.size()); ++i) {
        const auto& p = *details.nodes[i].profile;
        if (point) {
          EXPECT_EQ(p.geometry.status, 0);
          EXPECT_TRUE(std::isnan(p.geometry.inverse_normal_jacobian));
          EXPECT_TRUE(std::isnan(p.geometry.fold_concentration));
        }
        if (p.main.area > 0 && p.main.transmission > 0) {
          const auto sample = vm::InspectorSample(curve, details, i, false);
          if (point) {
            EXPECT_NEAR(sample.log_values[4],
                        p.log_rho.value / std::log(10.0) + std::log10(p.main.area * p.main.transmission), 1e-12);
          }
          positive += std::isfinite(sample.log_values[4]);
        }
      }
    }
    EXPECT_EQ(moving, all_point ? 0 : 2);
    EXPECT_TRUE(plate || positive > 0);
  };
  check({ 3, 5, 1, 7 }, false, true);
  check({ 3, 1, 5, 7 }, false, true);
  check({ 1, 3, 4, 2 }, true, true);
  check({ 3, 1, 5 }, false, false);
}

TEST(AnalyzeViewModel, PhysicalClassAssemblyRetainsSkyDistinctLiteralCurveIdentity) {
  auto ensemble = Ensemble();
  ensemble.zenith = { LUMICE_DIST_NO_RANDOM, 0, 0 };
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(1, 0, &manifold), LUMICE_OK);
  const double sun[]{ std::cos(20 * kPi / 180), 0, std::sin(20 * kPi / 180) };
  LUMICE_AnalyzeFamilyOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeTraceDefaults(&options, nullptr), LUMICE_OK);
  options.scan_samples = 72;  // AnalyzeCapi.FamilyAxesDensityAndPoleCovarianceAnchors.
  vm::CurveSet curves;
  ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 5, kN, sun, manifold, curves, &options), LUMICE_OK);
  ASSERT_EQ(curves.members.size(), 2u);  // Plate keeps opposite sky images, six rotations each.
  EXPECT_NE(curves.members[0].source.get(), curves.members[1].source.get());
  ASSERT_FALSE(curves.curves.empty());
  int expected_count = 0;
  for (int mi = 0; mi < static_cast<int>(curves.members.size()); ++mi) {
    const auto& member = curves.members[mi];
    EXPECT_EQ(member.multiplicity, 6);
    expected_count += member.info.curve_count;
    const auto count = std::count_if(curves.curves.begin(), curves.curves.end(),
                                     [mi](const vm::Curve& curve) { return curve.member_index == mi; });
    EXPECT_EQ(count, member.info.curve_count);
  }
  EXPECT_EQ(curves.curves.size(), static_cast<size_t>(expected_count));
  for (const auto& curve : curves.curves) {
    EXPECT_EQ(curve.layer, vm::CurveLayer::kFamily);
    LUMICE_AnalyzeCurve source{};
    const auto& member = curves.members[curve.member_index];
    EXPECT_EQ(LUMICE_AnalyzeGetCurve(member.source.get(), curve.source_curve, &source), LUMICE_OK);
    EXPECT_EQ(curve.nodes.size(), static_cast<size_t>(source.node_count));
    EXPECT_EQ(curve.coverage.closed, source.coverage.closed);
  }
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &manifold), LUMICE_OK);
  ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 1, kN, sun, manifold, curves), LUMICE_OK);
  EXPECT_TRUE(curves.point_query_required);
  EXPECT_TRUE(curves.curves.empty());
  ASSERT_EQ(curves.members.size(), 1u);
  EXPECT_EQ(curves.members[0].multiplicity, 6);
  manifold = {};  // dimension zero retains the same identity and weight without tracing
  ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 1, kN, sun, manifold, curves), LUMICE_OK);
  ASSERT_EQ(curves.members.size(), 1u);
  EXPECT_EQ(curves.members[0].multiplicity, 6);
  EXPECT_FALSE(curves.members[0].source);
}

TEST(AnalyzeViewModel, SceneAxisLawPinsZeroWidthAndPreservesPositiveWidth) {
  auto ensemble = Ensemble();
  ensemble.azimuth = { LUMICE_DIST_GAUSS, 17, 0 };
  ensemble.zenith = { LUMICE_DIST_UNIFORM, 71, 0 };
  ensemble.roll = { LUMICE_DIST_NO_RANDOM, -13, 0 };
  const auto pinned = vm::AxisLawFromScene(ensemble);
  EXPECT_EQ(pinned.azimuth.type, LUMICE_DIST_NO_RANDOM);
  EXPECT_EQ(pinned.latitude.type, LUMICE_DIST_NO_RANDOM);
  EXPECT_EQ(pinned.roll.type, LUMICE_DIST_NO_RANDOM);
  EXPECT_DOUBLE_EQ(pinned.azimuth.center, 17);
  EXPECT_DOUBLE_EQ(pinned.latitude.center, 19);
  EXPECT_DOUBLE_EQ(pinned.roll.center, -13);
  EXPECT_DOUBLE_EQ(pinned.azimuth.spread, 0);
  EXPECT_DOUBLE_EQ(pinned.latitude.spread, 0);
  EXPECT_DOUBLE_EQ(pinned.roll.spread, 0);
  EXPECT_EQ(ensemble.azimuth.type, LUMICE_DIST_GAUSS);
  EXPECT_EQ(ensemble.zenith.type, LUMICE_DIST_UNIFORM);
  EXPECT_FLOAT_EQ(ensemble.zenith.center, 71);
  ensemble.azimuth.spread = .4f;
  ensemble.zenith.spread = 180;
  ensemble.roll = { LUMICE_DIST_ZIGZAG, -13, 2 };
  const auto continuous = vm::AxisLawFromScene(ensemble);
  EXPECT_EQ(continuous.azimuth.type, LUMICE_DIST_GAUSS);
  EXPECT_EQ(continuous.latitude.type, LUMICE_DIST_UNIFORM);
  EXPECT_EQ(continuous.roll.type, LUMICE_DIST_ZIGZAG);
  EXPECT_DOUBLE_EQ(continuous.azimuth.center, 17);
  EXPECT_DOUBLE_EQ(continuous.latitude.center, 19);
  EXPECT_DOUBLE_EQ(continuous.roll.center, -13);
  EXPECT_DOUBLE_EQ(continuous.azimuth.spread, static_cast<double>(.4f));
  EXPECT_DOUBLE_EQ(continuous.latitude.spread, 180);
  EXPECT_DOUBLE_EQ(continuous.roll.spread, 2);
}

TEST(AnalyzeViewModel, PinnedSceneLawKeepsSkyQuotientButRealOverridesDoNot) {
  auto ensemble = Ensemble();
  ensemble.zenith = { LUMICE_DIST_GAUSS, 90, 0 };
  LUMICE_AnalyzeAxisLaw law{ { LUMICE_DIST_UNIFORM, 0, 360 },
                             { LUMICE_DIST_NO_RANDOM, 0, 0 },
                             { LUMICE_DIST_UNIFORM, 0, 360 } };
  LUMICE_AnalyzeCausticOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeTraceDefaults(nullptr, &options), LUMICE_OK);
  options.density_law = &law;
  // A full-dimensional reference assembles identities without running a curve solver.
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &manifold), LUMICE_OK);
  const double sun[]{ 1, 0, 0 };
  const auto check = [&](size_t count, int multiplicity) {
    const auto original_type = ensemble.zenith.type;
    vm::CurveSet curves;
    ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 7, kN, sun, manifold, curves, nullptr, &options),
              LUMICE_OK);
    ASSERT_EQ(curves.members.size(), count);
    for (const auto& member : curves.members) {
      EXPECT_EQ(member.multiplicity, multiplicity);
    }
    EXPECT_TRUE(curves.point_query_required);
    EXPECT_TRUE(curves.curves.empty());
    EXPECT_EQ(ensemble.zenith.type, original_type);
    EXPECT_FLOAT_EQ(ensemble.zenith.spread, 0);
  };
  check(1, 12);
  ensemble.zenith.type = LUMICE_DIST_UNIFORM;
  check(1, 12);
  const auto original = law;
  law.latitude.center = 1;
  check(12, 1);
  law = original;
  law.latitude = { LUMICE_DIST_GAUSS, 0, .1f };
  check(12, 1);
  law = original;
  law.azimuth.center = 1;
  check(12, 1);
  law = original;
  law.roll.spread = 359;
  check(12, 1);
  law = original;
  law.roll.type = LUMICE_DIST_GAUSS;
  check(12, 1);
}

TEST(AnalyzeViewModel, ChiralMembersReuseNativeTracesAndKeepCollapsedQueries) {
  vm::InspectorInput input;
  input.ensemble = Ensemble();
  input.shape = Shape();
  input.faces = { 1, 3, 5, 2 };
  input.sun = { std::cos(20 * kPi / 180), 0, std::sin(20 * kPi / 180) };
  input.law = { { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  input.wavelength_indices = { 1.307, 1.317 };
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &manifold), LUMICE_OK);
  vm::CurveSet curves;
  LUMICE_AnalyzeCausticOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeTraceDefaults(nullptr, &options), LUMICE_OK);
  options.density_law = &input.law;
  ASSERT_EQ(vm::TracePhysicalClass(input.ensemble, input.shape, input.faces, 7, kN, input.sun.data(), manifold, curves,
                                   nullptr, &options),
            LUMICE_OK);
  ASSERT_EQ(curves.members.size(), 2u);
  EXPECT_EQ(curves.members[1].faces, (std::vector<int>{ 1, 3, 7, 2 }));
  EXPECT_EQ(curves.members[0].info.curve_count, curves.members[1].info.curve_count);
  const auto chosen = std::find_if(curves.curves.begin(), curves.curves.end(), [](const vm::Curve& c) {
    return c.member_index == 1 && c.kind == LUMICE_ANALYZE_COLLAPSED_2D;
  });
  ASSERT_NE(chosen, curves.curves.end());
  const int ci = static_cast<int>(chosen - curves.curves.begin());
  const auto& c = *chosen;
  const auto original = std::find_if(curves.curves.begin(), curves.curves.end(), [&](const auto& curve) {
    return curve.member_index == 0 && curve.source_curve == c.source_curve;
  });
  ASSERT_NE(original, curves.curves.end());
  const auto direct_layout = vm::MakeInspectorPlotLayout(*original, {});
  const auto mirror_layout = vm::MakeInspectorPlotLayout(c, {});
  EXPECT_NE(direct_layout.reversed, mirror_layout.reversed);
  EXPECT_FALSE(direct_layout.closed);
  EXPECT_EQ(original->nodes.size(), c.nodes.size());
  EXPECT_NEAR(
      direct_layout.DisplayX(original->nodes.front().arclength) + mirror_layout.DisplayX(c.nodes.front().arclength),
      mirror_layout.length, 1e-10);
  {
    vm::CurveDetails details;
    ASSERT_EQ(vm::QueryCurveDetails(input, curves, ci, manifold, details), LUMICE_OK);
    vm::QueryCurveSpectrum(input, curves, ci, manifold, details, nullptr);
    EXPECT_EQ(details.spectral_error, LUMICE_OK);
    ASSERT_EQ(vm::QueryCollapsedLineDensity(input, curves, ci, manifold, details, nullptr, true), LUMICE_OK);
    const int ni = static_cast<int>(c.nodes.size() / 2);
    EXPECT_TRUE(details.nodes[ni].profile->context_valid);
    vm::CollapsedSection section;
    ASSERT_EQ(vm::QueryCollapsedSection(input, curves, ci, ni, manifold, section, nullptr, true), LUMICE_OK);
    EXPECT_NEAR(section.summary.average, details.nodes[ni].collapsed->average, 1e-10);
    vm::CollapsedSection direct_section;
    ASSERT_EQ(vm::QueryCollapsedSection(input, curves, c.source_curve, ni, manifold, direct_section), LUMICE_OK);
    EXPECT_NEAR(section.summary.average, direct_section.summary.average, 1e-10);
    EXPECT_NEAR(section.summary.area_average, direct_section.summary.area_average, 1e-10);
    EXPECT_NEAR(section.summary.line_density, direct_section.summary.line_density, 1e-10);
    EXPECT_TRUE(details.collapsed_density_complete && details.collapsed_spectral_complete);
  }
  manifold.axes[0].periodic = 0;
  manifold.axes[0].min_val = 0.01;
  manifold.axes[0].max_val = 0.02;
  ASSERT_EQ(vm::TracePhysicalClass(input.ensemble, input.shape, input.faces, 7, kN, input.sun.data(), manifold, curves),
            LUMICE_OK);
  const int mirror_faces[]{ 1, 3, 7, 2 };
  LUMICE_AnalyzePath* raw_path = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&input.shape, mirror_faces, 4, kN, &raw_path), LUMICE_OK);
  Path direct_path(raw_path);
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(direct_path.get(), input.sun.data(), &manifold, nullptr, &raw), LUMICE_OK);
  const auto direct = vm::TakeResult(raw);
  LUMICE_AnalyzeTraceInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(direct.get(), &info), LUMICE_OK);
  EXPECT_EQ(curves.members[1].info.curve_count, info.curve_count);
  input.law.azimuth = { LUMICE_DIST_GAUSS, 0, 1 };
  ASSERT_EQ(vm::TracePhysicalClass(input.ensemble, input.shape, input.faces, 7, kN, input.sun.data(), manifold, curves,
                                   nullptr, &options),
            LUMICE_OK);
  EXPECT_GT(curves.members.size(), 2u);  // An asymmetric override cannot reuse the ensemble's sky quotient.
  for (const auto& member : curves.members) {
    EXPECT_EQ(member.multiplicity, 1);
  }
}

TEST(AnalyzeViewModel, ProfileAndChromaticSummariesRetainTheExistingColumnApexAnchors) {
  // Numerical oracle: AnalyzeCapi.CausticCurveProfileChromaticAndBorrowOwnership,
  // ultimately CurveProfile.GoalOneColumnApexCliffAndLowitzBranchAnchors. No RNG.
  auto path = MakePath();
  auto red = MakePath(1.307);
  auto blue = MakePath(1.317);
  const LUMICE_AnalyzeAxisLaw law{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&law, &raw_density), LUMICE_OK);
  Density density(raw_density);
  const double sun[]{ std::cos(20 * kPi / 180), 0, std::sin(20 * kPi / 180) };
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &manifold), LUMICE_OK);
  vm::CurveSet curves;
  ASSERT_EQ(vm::TracePhysicalClass(Ensemble(), Shape(), { 3, 5 }, 0, kN, sun, manifold, curves), LUMICE_OK);
  int chosen_curve = -1, chosen_node = -1;
  double best_azimuth = std::numeric_limits<double>::infinity();
  for (int ci = 0; ci < static_cast<int>(curves.curves.size()); ++ci) {
    const auto& curve = curves.curves[ci];
    for (int ni = 0; ni < static_cast<int>(curve.nodes.size()); ++ni) {
      const auto& node = curve.nodes[ni];
      const double azimuth = std::abs(std::atan2(node.sky[1], node.sky[0]));
      if (azimuth < best_azimuth &&
          std::abs(std::asin(node.sky[2]) - (20 * kPi / 180 + 2 * std::asin(kN / 2) - kPi / 3)) < 0.02 * kPi / 180) {
        chosen_curve = ci;
        chosen_node = ni;
        best_azimuth = azimuth;
      }
    }
  }
  ASSERT_GE(chosen_curve, 0);
  ASSERT_GE(chosen_node, 0);
  ASSERT_LT(best_azimuth, kPi / 180);
  std::vector<vm::ProfileSummary> summaries;
  LUMICE_AnalyzeCoverage coverage{};
  ASSERT_EQ(vm::ProfileCurve(curves, chosen_curve, path.get(), density.get(), manifold, sun, { red.get(), blue.get() },
                             summaries, coverage),
            LUMICE_OK);
  ASSERT_EQ(summaries.size(), curves.curves[chosen_curve].nodes.size());
  const auto& summary = summaries[chosen_node];
  EXPECT_TRUE(summary.context_valid);
  EXPECT_NEAR(summary.rho.value, 1, 2e-12);
  EXPECT_NEAR(summary.log_rho.value, 0, 2e-12);
  ASSERT_EQ(summary.wavelengths.size(), 2u);
  EXPECT_DOUBLE_EQ(summary.wavelengths[0].refractive_index, 1.307);
  EXPECT_DOUBLE_EQ(summary.wavelengths[1].refractive_index, 1.317);
  ASSERT_EQ(summary.main.interfaces.size(), 2u);
  EXPECT_NEAR(summary.main.transmission, summary.main.interfaces[0].factor * summary.main.interfaces[1].factor, 2e-12);
  EXPECT_NEAR(summary.geometry.fold_concentration * summary.geometry.sigma1 *
                  std::sqrt(std::abs(summary.geometry.lateral_beta)),
              1, 2e-12);
  EXPECT_NE(summary.text.find("free Euler dq, not Haar"), std::string::npos);
  EXPECT_NE(summary.text.find("n=1.307"), std::string::npos);
  EXPECT_NE(summary.text.find("n=1.317"), std::string::npos);
  const auto& node = curves.curves[chosen_curve].nodes[chosen_node];
  LUMICE_AnalyzeChromaticShift shift{};
  ASSERT_EQ(LUMICE_AnalyzeComputeChromaticShift(red.get(), blue.get(), LUMICE_ANALYZE_CAUSTIC_2D, &manifold, sun, &node,
                                                -1, nullptr, &shift),
            LUMICE_OK);
  const auto chromatic = vm::SummarizeChromatic(shift, -1);
  ASSERT_TRUE(chromatic.separation_deg.has_value());
  EXPECT_GT(*chromatic.separation_deg, 0.005 * 180 / kPi);
  EXPECT_NEAR(std::asin(shift.red.node.sky[2]), 20 * kPi / 180 + 2 * std::asin(1.307 / 2) - kPi / 3, 2e-5);
  EXPECT_NEAR(std::asin(shift.blue.node.sky[2]), 20 * kPi / 180 + 2 * std::asin(1.317 / 2) - kPi / 3, 2e-5);
  EXPECT_NE(chromatic.text.find("position dispersion"), std::string::npos);
  EXPECT_NE(chromatic.text.find("not global discovery"), std::string::npos);
  shift.available = 0;
  shift.blue.status = 3;  // Header's optical refusal; summary does not turn it into zero width.
  const auto tir = vm::SummarizeChromatic(shift, 1);
  EXPECT_FALSE(tir.separation_deg.has_value());
  EXPECT_NE(tir.text.find("TIR onset"), std::string::npos);
  EXPECT_NE(tir.text.find("blue status 3"), std::string::npos);

  vm::InspectorInput input;
  input.shape = Shape();
  input.law = law;
  input.faces = { 1 };  // deliberately not the selected member's literal path
  std::copy_n(sun, 3, input.sun.begin());
  input.wavelength_indices = { 1.307, 1.317 };
  // Inspector queries must retain the profile source, not trust a view's polyline.
  auto draw_copy = curves;
  draw_copy.curves[chosen_curve].nodes.clear();
  vm::CurveDetails details;
  ASSERT_EQ(vm::QueryCurveDetails(input, draw_copy, chosen_curve, manifold, details), LUMICE_OK);
  ASSERT_EQ(details.nodes.size(), summaries.size());
  ASSERT_TRUE(details.decomposition.has_value());
  EXPECT_FALSE(details.nodes[chosen_node].expansion.has_value());
  // Curve-wide queries never run local chromatic correctors; selection owns them.
  for (const auto& detail : details.nodes) {
    EXPECT_TRUE(detail.chromatic.empty());
  }
  ASSERT_TRUE(details.nodes[chosen_node].profile.has_value());
  const auto& profiled = *details.nodes[chosen_node].profile;
  ASSERT_EQ(profiled.wavelengths.size(), 2u);
  EXPECT_DOUBLE_EQ(profiled.wavelengths[0].refractive_index, 1.307);
  EXPECT_DOUBLE_EQ(profiled.wavelengths[1].refractive_index, 1.317);
  EXPECT_NEAR(profiled.rho.value, 1, 2e-12);
  ASSERT_EQ(profiled.main.interfaces.size(), 2u);
  EXPECT_TRUE(details.nodes[chosen_node].raw_blur.has_value());

  auto selected = vm::QueryNodeDetails(input, draw_copy, chosen_curve, chosen_node, manifold, &profiled);
  ASSERT_EQ(selected.error, LUMICE_OK);
  ASSERT_TRUE(selected.expansion.has_value());
  EXPECT_EQ(selected.expansion->interface_count, 2);
  EXPECT_TRUE(selected.profile.has_value());
  ASSERT_EQ(selected.chromatic.size(), 1u);
  EXPECT_EQ(selected.chromatic[0].internal_index, -1);
  ASSERT_TRUE(selected.chromatic[0].raw.has_value());
  EXPECT_NEAR(std::asin(selected.chromatic[0].raw->red.node.sky[2]),
              20 * kPi / 180 + 2 * std::asin(1.307 / 2) - kPi / 3, 2e-5);

  // Nonuniform azimuth is supported away from the pole; do not invent a refusal.
  input.law.azimuth = { 2, 0, 1 };
  selected = vm::QueryNodeDetails(input, draw_copy, chosen_curve, chosen_node, manifold);
  ASSERT_EQ(selected.error, LUMICE_OK);
  EXPECT_FALSE(selected.profile.has_value());
  ASSERT_TRUE(selected.covariance.has_value());
  EXPECT_EQ(selected.covariance->status, 0);
  EXPECT_TRUE(selected.raw_blur.has_value());
  EXPECT_TRUE(selected.blur.has_value());
  EXPECT_FALSE(selected.notes.empty());

  EXPECT_EQ(vm::QueryCurveDetails(input, curves, -1, manifold, details), LUMICE_ERR_INVALID_VALUE);
  EXPECT_TRUE(details.nodes.empty());  // a failed replacement cannot retain the old curve
  EXPECT_FALSE(details.decomposition.has_value());
  EXPECT_EQ(vm::QueryNodeDetails(input, curves, chosen_curve, -1, manifold).error, LUMICE_ERR_INVALID_VALUE);
  input.faces.clear();
  LUMICE_AnalyzeDecomposition decomposition{};
  EXPECT_NE(vm::QueryInspectorDecomposition(input, decomposition), LUMICE_OK);
}

TEST(AnalyzeViewModel, CollapsedColumnArcRetainsIntegralWitnessAndClosedFiber) {
  const auto check = [](double height, double altitude) {
    vm::InspectorInput input;
    input.shape = Shape();
    input.shape.height = height;
    input.ensemble = Ensemble();
    input.ensemble.height.center = height;
    input.faces = { 3, 1, 6 };
    input.law = { { 1, 0, 360 }, { 0, 0, 0 }, { 1, 0, 360 } };
    input.sun = { std::cos(altitude * kPi / 180), 0, std::sin(altitude * kPi / 180) };
    LUMICE_AnalyzeManifold manifold{};
    ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &manifold), LUMICE_OK);
    vm::CurveSet curves;
    ASSERT_EQ(
        vm::TracePhysicalClass(input.ensemble, input.shape, input.faces, 0, kN, input.sun.data(), manifold, curves),
        LUMICE_OK);
    int open_curve = -1, open_node = -1, closed_curve = -1, closed_node = -1;
    double peak = 0;
    const auto inspect = [&](int ci) {
      const auto& curve = curves.curves[ci];
      ASSERT_EQ(curve.kind, LUMICE_ANALYZE_COLLAPSED_2D);
      vm::CurveDetails details;
      ASSERT_EQ(vm::QueryCurveDetails(input, curves, ci, manifold, details), LUMICE_OK);
      ASSERT_EQ(details.nodes.size(), curve.nodes.size());
      for (int ni = 0; ni < static_cast<int>(details.nodes.size()); ++ni) {
        if (!details.nodes[ni].collapsed) {
          ADD_FAILURE() << "Missing native collapsed summary";
          continue;
        }
        const auto& summary = *details.nodes[ni].collapsed;
        EXPECT_TRUE(summary.available);
        EXPECT_TRUE(std::isnan(summary.weighted_integral));
        EXPECT_EQ(summary.integral > 0, summary.witness_open != 0);
        const auto selected = vm::QueryNodeDetails(input, curves, ci, ni, manifold, &*details.nodes[ni].profile);
        EXPECT_EQ(summary.integral > 0, selected.expansion && selected.expansion->ray.status == 0 &&
                                            selected.expansion->ray.contact_count == 3)
            << "curve=" << ci << " node=" << ni;
        if (summary.integral == 0) {
          EXPECT_FALSE(selected.expansion);
        }
        if (summary.integral > peak) {
          peak = summary.integral;
          open_curve = ci;
          open_node = ni;
        } else if (!summary.corridor_open) {
          closed_curve = ci;
          closed_node = ni;
          EXPECT_DOUBLE_EQ(summary.integral, 0);
        }
      }
    };
    for (int ci = 0; ci < static_cast<int>(curves.curves.size()); ++ci) {
      inspect(ci);
    }
    ASSERT_GT(peak, 0);
    ASSERT_GE(closed_curve, 0);
    vm::CollapsedSection section;
    ASSERT_EQ(vm::QueryCollapsedSection(input, curves, open_curve, open_node, manifold, section), LUMICE_OK);
    EXPECT_NEAR(section.summary.integral, peak, 1e-10 + 2e-6 * peak);
    EXPECT_TRUE(section.curve.collapsed_fiber);
    EXPECT_TRUE(vm::InspectorCurveSelectable(section.curve));
    ASSERT_GE(section.witness, 0);
    ASSERT_LT(static_cast<size_t>(section.witness), section.throughput.size());
    ASSERT_EQ(section.profile.nodes.size(), section.throughput.size());
    ASSERT_TRUE(section.profile.nodes[section.witness].profile);
    const auto& optics = section.profile.nodes[section.witness].profile->main;
    EXPECT_GT(optics.area, 0);
    EXPECT_NEAR(section.throughput[section.witness], optics.area * optics.transmission, 1e-12);
    EXPECT_GT(section.throughput[section.witness], section.summary.average);
    ASSERT_EQ(vm::QueryCollapsedSection(input, curves, closed_curve, closed_node, manifold, section), LUMICE_OK);
    EXPECT_FALSE(section.summary.witness_open);
    EXPECT_DOUBLE_EQ(section.summary.integral, 0);
    // The native index may retain a fallback orientation; witness_open, not its index, owns openness.
    if (section.witness >= 0) {
      EXPECT_DOUBLE_EQ(section.throughput.at(section.witness), 0);
    }
    EXPECT_TRUE(std::none_of(section.throughput.begin(), section.throughput.end(), [](double x) { return x > 0; }));
  };
  check(1, 20);
  check(0.25, 30);
}

TEST(AnalyzeViewModel, InspectorKeepsIncompleteFiberBranchesDiagnosticOnly) {
  vm::Curve curve;
  EXPECT_FALSE(vm::InspectorCurveSelectable(curve));
  curve.nodes.emplace_back();
  EXPECT_TRUE(vm::InspectorCurveSelectable(curve));
  curve.layer = vm::CurveLayer::kFiber;
  EXPECT_FALSE(vm::InspectorCurveSelectable(curve));
  curve.fiber_branch = LUMICE_AnalyzeFiberBranch{};
  EXPECT_TRUE(vm::InspectorCurveSelectable(curve));
  curve.fiber_branch->incomplete = 1;
  EXPECT_FALSE(vm::InspectorCurveSelectable(curve));
}

TEST(AnalyzeViewModel, InspectorPoleCovarianceRefusalCannotBecomeAZeroBlur) {
  auto path = MakePath(1.31, { 1, 2 });
  const double sun[]{ std::cos(20 * kPi / 180), 0, std::sin(20 * kPi / 180) };
  LUMICE_AnalyzeManifold manifold{};
  manifold.axes[0] = { 1, 0, 0, 2 * kPi, 1 };
  manifold.axes[1] = { 0, 0, 0, 0, 0 };
  manifold.axes[2] = { 0, 0, 0, 0, 0 };
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun, &manifold, nullptr, &raw), LUMICE_OK);
  const auto result = vm::TakeResult(raw);
  vm::CurveSet curves;
  ASSERT_EQ(vm::AppendTrace(result, { 1, 2 }, curves), LUMICE_OK);
  ASSERT_FALSE(curves.curves.empty());
  ASSERT_FALSE(curves.curves.front().nodes.empty());
  vm::InspectorInput input;
  input.shape = Shape();
  input.faces = { 1, 2 };
  std::copy_n(sun, 3, input.sun.begin());
  input.law.azimuth = { 2, 0, 1 };
  input.law.latitude = { 0, 90, 0 };
  input.law.roll = { 0, 0, 0 };
  const auto selected = vm::QueryNodeDetails(input, curves, 0, 0, manifold);
  ASSERT_TRUE(selected.covariance);
  EXPECT_EQ(selected.covariance->status, 2);
  EXPECT_FALSE(selected.raw_blur);
  EXPECT_FALSE(selected.blur);
  EXPECT_FALSE(selected.notes.empty());
}

TEST(AnalyzeViewModel, BlurSummaryUsesDegreesAndDoesNotInventAnUnavailableProjection) {
  // Existing reflection closed form from AnalyzeCapi.SkyBlurReflectionClosedFormAndRefusalFlags.
  // EulerPose(0.7,0.4,0.2) below is a literal row-major matrix construction, not an internal include.
  const auto pose = Pose(0.7, 0.4, 0.2);
  LUMICE_AnalyzeNode node{};
  std::copy_n(pose.data(), 9, node.pose);
  node.param[0] = 0.7;
  node.param[1] = 0.4;
  node.param[2] = 0.2;
  node.tangent[0] = 1;
  const double covariance[]{ 0.0001, 0, 0, 0, 0.0001, 0, 0, 0, 0.0001 };
  const double sun[]{ 0, 0, 1 };
  auto path = MakePath(kN, { 1 });
  LUMICE_AnalyzeBlur blur{};
  ASSERT_EQ(LUMICE_AnalyzeSkyBlur(path.get(), sun, pose.data(), covariance, &node, LUMICE_ANALYZE_FAMILY_1D, &blur),
            LUMICE_OK);
  auto summary = vm::SummarizeBlur(blur);
  EXPECT_NEAR(summary.major_deg, 0.02 * 180 / kPi, 1e-12);
  EXPECT_NEAR(summary.minor_deg, 0.02 * std::cos(0.4) * 180 / kPi, 1e-12);
  ASSERT_TRUE(summary.perpendicular_deg.has_value());
  ASSERT_TRUE(summary.parallel_deg.has_value());
  EXPECT_NEAR(*summary.perpendicular_deg, 0.02 * 180 / kPi, 1e-12);
  EXPECT_NEAR(*summary.parallel_deg, 0.02 * std::cos(0.4) * 180 / kPi, 1e-12);
  EXPECT_NE(summary.text.find("1-sigma"), std::string::npos);
  EXPECT_EQ(summary.text.find("Sky blur (linear, 1-sigma)\n"), 0u);
  EXPECT_NE(summary.text.find("Local first-order tangent-plane sensitivity, not a physical full-sky width."),
            std::string::npos);
  EXPECT_EQ(summary.text.find("envelope hidden"), std::string::npos);
  blur.projection_available = 0;
  blur.azimuth_available = 0;
  summary = vm::SummarizeBlur(blur);
  EXPECT_FALSE(summary.perpendicular_deg.has_value());
  EXPECT_FALSE(summary.azimuth_deg.has_value());
  EXPECT_NE(summary.text.find("projection unavailable"), std::string::npos);
}

TEST(AnalyzeViewModel, BlurEnvelopeRequiresAnAvailableSmallAngleProjection) {
  LUMICE_AnalyzeBlur blur{};
  blur.projection_available = 1;
  const double radians = kPi / 180;
  EXPECT_DOUBLE_EQ(vm::kMaxLinearBlurEnvelopeRad, 30 * radians);
  for (double sigma : { 0.0, 15 * radians, vm::kMaxLinearBlurEnvelopeRad }) {
    blur.sigma_perp = sigma;
    EXPECT_TRUE(vm::InspectorBlurEnvelopeValid(blur)) << sigma;
  }
  for (double sigma : { std::nextafter(vm::kMaxLinearBlurEnvelopeRad, 1.0), 30.1 * radians, 90 * radians, 120 * radians,
                        -0.001, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() }) {
    blur.sigma_perp = sigma;
    EXPECT_FALSE(vm::InspectorBlurEnvelopeValid(blur)) << sigma;
  }
  blur.sigma_perp = 0;
  blur.status = 1;
  EXPECT_FALSE(vm::InspectorBlurEnvelopeValid(blur));
  blur.status = 0;
  blur.projection_available = 0;
  EXPECT_FALSE(vm::InspectorBlurEnvelopeValid(blur));
}

TEST(AnalyzeViewModel, WideBlurSummaryRetainsAnglesAndExplainsHiddenEnvelope) {
  LUMICE_AnalyzeBlur blur{};
  blur.projection_available = blur.azimuth_available = 1;
  blur.sigma_major = 2;
  blur.sigma_minor = 0.25;
  blur.sigma_perp = 120 * kPi / 180;
  blur.sigma_parallel = 0.5;
  blur.major_azimuth = 0.75;
  const auto summary = vm::SummarizeBlur(blur);
  EXPECT_TRUE(summary.projection_available && summary.azimuth_available);
  EXPECT_DOUBLE_EQ(summary.major_deg, 2 * 180 / kPi);
  EXPECT_DOUBLE_EQ(summary.minor_deg, 0.25 * 180 / kPi);
  ASSERT_TRUE(summary.perpendicular_deg && summary.parallel_deg && summary.azimuth_deg);
  EXPECT_NEAR(*summary.perpendicular_deg, 120, 1e-12);
  EXPECT_DOUBLE_EQ(*summary.parallel_deg, 0.5 * 180 / kPi);
  EXPECT_DOUBLE_EQ(*summary.azimuth_deg, 0.75 * 180 / kPi);
  EXPECT_NE(summary.text.find("perpendicular=120 deg"), std::string::npos);
  const char* note = "Perpendicular exceeds 30 deg display bound (envelope hidden).";
  EXPECT_NE(summary.text.find(note), std::string::npos);
  EXPECT_DOUBLE_EQ(blur.sigma_perp, 120 * kPi / 180);
  for (double sigma : { 0.0, vm::kMaxLinearBlurEnvelopeRad, std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity() }) {
    blur.sigma_perp = sigma;
    EXPECT_EQ(vm::SummarizeBlur(blur).text.find(note), std::string::npos);
  }
  blur.sigma_perp = 2;
  blur.projection_available = 0;
  EXPECT_EQ(vm::SummarizeBlur(blur).text.find(note), std::string::npos);
  blur.projection_available = 1;
  blur.status = 1;
  EXPECT_EQ(vm::SummarizeBlur(blur).text.find(note), std::string::npos);
}

TEST(AnalyzeViewModel, LinearBlurQualificationDoesNotDependOnPerpendicularOrProjection) {
  LUMICE_AnalyzeBlur blur{};
  blur.sigma_major = 474571.66 * kPi / 180;
  blur.sigma_minor = 8.3316348e-7 * kPi / 180;
  blur.sigma_parallel = blur.sigma_major;
  blur.sigma_perp = 6.8322228e-5 * kPi / 180;
  for (int projection : { 1, 0 }) {
    blur.projection_available = projection;
    const auto summary = vm::SummarizeBlur(blur);
    EXPECT_DOUBLE_EQ(summary.major_deg, blur.sigma_major * 180 / kPi);
    EXPECT_DOUBLE_EQ(summary.minor_deg, blur.sigma_minor * 180 / kPi);
    EXPECT_NE(summary.text.find("major=474571.66 deg"), std::string::npos);
    EXPECT_NE(summary.text.find("minor=8.3316348e-07 deg"), std::string::npos);
    EXPECT_NE(summary.text.find("Local first-order tangent-plane sensitivity, not a physical full-sky width."),
              std::string::npos);
    EXPECT_EQ(summary.text.find("envelope hidden"), std::string::npos);
    EXPECT_EQ(summary.perpendicular_deg.has_value(), projection != 0);
    EXPECT_EQ(summary.parallel_deg.has_value(), projection != 0);
    if (projection) {
      EXPECT_TRUE(vm::InspectorBlurEnvelopeValid(blur));
      EXPECT_NE(summary.text.find("parallel=474571.66 deg"), std::string::npos);
    } else {
      EXPECT_NE(summary.text.find("projection unavailable"), std::string::npos);
      EXPECT_EQ(summary.text.find("parallel="), std::string::npos);
    }
  }
  blur.status = 4;
  blur.error = "path invalid";
  blur.projection_available = blur.azimuth_available = 1;
  const auto unavailable = vm::SummarizeBlur(blur);
  EXPECT_EQ(unavailable.text, "Sky blur unavailable (status 4): path invalid");
  EXPECT_FALSE(unavailable.projection_available || unavailable.azimuth_available);
  EXPECT_FALSE(unavailable.perpendicular_deg || unavailable.parallel_deg || unavailable.azimuth_deg);
}

TEST(AnalyzeViewModel, EmptyCorridorRetainsAnAvailableZeroFactorAndProduct) {
  vm::ProfileSummary profile;
  profile.context_valid = profile.main.valid = true;
  profile.main.area_status = 3;
  profile.geometry.status = 1;
  profile.rho.value = profile.main.transmission = profile.geometry.inverse_normal_jacobian = 1;
  const auto row = vm::AssembleFactorSample(0, 0, profile);
  EXPECT_EQ(row.area, std::make_optional(0.0));
  EXPECT_EQ(row.product, std::make_optional(0.0));
  profile.main.area_status = 1;
  EXPECT_FALSE(vm::AssembleFactorSample(0, 0, profile).area);
}

TEST(AnalyzeViewModel, LogDensityAndDiscreteTirStatesStayReadableWithoutInventingAColorDerivative) {
  // Deep-tail anchor: CurveProfile.HonestyFlagsDeepTailGrazingAndInvalidInputs.
  const LUMICE_AnalyzeAxisLaw law{ { 2, 0, 0.1f }, { 0, 0, 0 }, { 0, 0, 0 } };
  LUMICE_AnalyzeDensity* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&law, &raw), LUMICE_OK);
  Density density(raw);
  const auto pose = Pose(237.7 * kPi / 180, kPi / 2, 0);
  LUMICE_AnalyzeProfileNode node{};
  ASSERT_EQ(LUMICE_AnalyzeDensityEvaluate(density.get(), pose.data(), &node.rho, &node.log_rho), LUMICE_OK);
  // The interface table is a presentation fixture using the published enum contract:
  // red partial / blue total is not positional dispersion and is not dT/dlambda.
  LUMICE_AnalyzeInterface red_interface{}, blue_interface{};
  red_interface.tir = 1;
  blue_interface.tir = 3;
  red_interface.reached = blue_interface.reached = 1;
  LUMICE_AnalyzeOptics wavelengths[2]{};
  wavelengths[0].refractive_index = 1.307;
  wavelengths[0].interfaces = &red_interface;
  wavelengths[1].refractive_index = 1.317;
  wavelengths[1].interfaces = &blue_interface;
  wavelengths[0].interface_count = wavelengths[1].interface_count = 1;
  node.wavelengths = wavelengths;
  node.wavelength_count = 2;
  node.log_rho.flags |= 32;  // Published quadrature-accuracy flag; must remain a visible qualifier.
  node.geometry.status = 3;
  const auto summary = vm::SummarizeProfile(node);
  EXPECT_DOUBLE_EQ(summary.rho.value, 0);
  EXPECT_TRUE(std::isfinite(summary.log_rho.value));
  EXPECT_LT(summary.log_rho.value, -10000);
  EXPECT_NE(summary.text.find("log(rho)="), std::string::npos);
  ASSERT_EQ(summary.wavelengths.size(), 2u);
  EXPECT_NE(summary.wavelengths[0].text.find("partial reflection"), std::string::npos);
  EXPECT_NE(summary.wavelengths[1].text.find("total internal reflection"), std::string::npos);
  EXPECT_NE(summary.text.find("Pose context unavailable"), std::string::npos);
  EXPECT_NE(summary.text.find("quadrature accuracy"), std::string::npos);
  EXPECT_NE(summary.text.find("geometry unavailable"), std::string::npos);
}

TEST(AnalyzeViewModel, CursorTransitionsUseOneSkyPointAndTheSelectedLiteralMemberAsFiberSeed) {
  // Fixed positive-corridor pose: AnalyzeCapi.FiberHotSeedBudgetPreservesIncompleteBranches.
  const double pose[]{ -0.0214067317528861,  -0.6662448270399101, -0.7454257724805471,
                       -0.35598205366005387, 0.7018108832951394,  -0.6170399189359362,
                       0.9342475738837273,   0.252149389313273,   -0.2521946790900098 };
  const double sun[]{ std::cos(15 * kPi / 180), 0, std::sin(15 * kPi / 180) };
  LUMICE_AnalyzeNode node{};
  std::copy_n(pose, 9, node.pose);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      node.u[i] += pose[3 * j + i] * sun[j];
    }
  }
  auto path = MakePath();
  LUMICE_AnalyzeExpansion expansion{};
  ASSERT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &node, &expansion), LUMICE_OK);
  ASSERT_EQ(expansion.ray.status, 0);
  ASSERT_EQ(expansion.direction_count, 3);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      node.sky[i] -= pose[3 * i + j] * expansion.directions[2][j];
    }
  }
  vm::CurveSet curves;
  curves.members.push_back({ { 3, 5 }, {}, {}, {}, 6 });
  vm::Curve curve;
  curve.nodes.push_back(node);
  curves.curves.push_back(curve);
  vm::AnalyzeViewModel model;
  // Transition table: none -> arc -> sky-only -> arc -> none on adopt;
  // invalid index is no-op; layer hide preserves selection; same skeleton is no-op.
  model.Adopt(curves);
  EXPECT_FALSE(model.Selection().sky.has_value());
  ASSERT_TRUE(model.SelectArcNode(0, 0));
  ASSERT_TRUE(model.Selection().sky.has_value());
  EXPECT_DOUBLE_EQ((*model.Selection().sky)[0], node.sky[0]);
  model.SetLayerVisible(vm::CurveLayer::kFamily, false);
  EXPECT_FALSE(model.LayerVisible(vm::CurveLayer::kFamily));
  EXPECT_TRUE(model.Selection().arc.has_value());
  EXPECT_FALSE(model.SelectArcNode(1, 0));
  EXPECT_TRUE(model.Selection().arc.has_value());
  model.ChooseSkeleton(vm::Skeleton::kRandom);
  EXPECT_TRUE(model.Selection().arc.has_value());
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 128;
  options.maximum_steps = 1;
  vm::CurveSet fiber;
  ASSERT_EQ(model.LinkSelectedFiber(Shape(), kN, sun, fiber, &options), LUMICE_OK);
  ASSERT_EQ(fiber.members.size(), 1u);
  ASSERT_TRUE(fiber.members[0].fiber_info.has_value());
  EXPECT_EQ(fiber.members[0].fiber_info->hot_seed_admitted, 1);
  EXPECT_EQ(fiber.members[0].faces, curves.members[0].faces);
  EXPECT_EQ(fiber.members[0].multiplicity, 6);
  ASSERT_FALSE(fiber.curves.empty());
  EXPECT_EQ(fiber.curves[0].layer, vm::CurveLayer::kFiber);
  EXPECT_TRUE(fiber.curves[0].fiber_branch.has_value());
  // Incomplete coverage is carried into presentation, never relabelled as complete.
  EXPECT_EQ(fiber.curves[0].coverage.budget_truncated, 1);
  model.SelectSkyPoint({ 1, 0, 0 });
  EXPECT_FALSE(model.Selection().arc.has_value());
  EXPECT_EQ(model.LinkSelectedFiber(Shape(), kN, sun, fiber, &options), LUMICE_ERR_INVALID_VALUE);
  ASSERT_TRUE(model.SelectArcNode(0, 0));
  model.Adopt(curves);
  EXPECT_FALSE(model.Selection().arc.has_value());
  EXPECT_FALSE(model.Selection().sky.has_value());
  EXPECT_FALSE(model.LayerVisible(vm::CurveLayer::kFamily));
  ASSERT_TRUE(model.SelectArcNode(0, 0));
  model.ChooseSkeleton(vm::Skeleton::kColumn);
  EXPECT_TRUE(model.Curves().curves.empty());
  EXPECT_FALSE(model.Selection().sky.has_value());
  model.Adopt(curves);
  ASSERT_TRUE(model.SelectArcNode(0, 0));
  const LUMICE_AnalyzeAxisLaw random{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  model.SetRecommendation(random);
  EXPECT_TRUE(model.Selection().arc.has_value());  // Explicit Column still owns the choice.
  model.FollowRecommendation();
  EXPECT_TRUE(model.Curves().curves.empty());
  EXPECT_FALSE(model.Selection().sky.has_value());
}
TEST(AnalyzeViewModel, RadialMeridianFrameIsProperAndPoleTwistIsContinuous) {
  const vm::SpherePoint u{ 0, 0, 1 };
  const double delta = 0.7;
  const vm::SpherePoint outgoing{ -std::sin(delta), 0, -std::cos(delta) };
  const auto check = [&](const vm::RadialPose& r, const vm::SpherePoint& sun) {
    double worst = 0;
    for (int i = 0; i < 3; ++i) {
      EXPECT_NEAR(r[i * 3 + 2], sun[i], 1e-12);
      for (int j = 0; j < 3; ++j) {
        double dot = 0;
        for (int k = 0; k < 3; ++k) {
          dot += r[k * 3 + i] * r[k * 3 + j];
        }
        worst = std::max(worst, std::abs(dot - (i == j ? 1 : 0)));
      }
    }
    EXPECT_LT(worst, 1e-12);
    const double det =
        r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]);
    EXPECT_NEAR(det, 1, 1e-12);
  };
  for (const auto& sun : { vm::SpherePoint{ 0.8, 0, 0.6 }, vm::SpherePoint{ 0, 0, 1 }, vm::SpherePoint{ 0, 0, -1 } }) {
    const auto pose = vm::BuildRadialMeridianPose(u, outgoing, sun);
    if (!pose) {
      ADD_FAILURE();
      continue;
    }
    check(*pose, sun);
    vm::SpherePoint sky{};
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) {
        sky[i] -= (*pose)[i * 3 + j] * outgoing[j];
      }
    }
    if (sun[0] != 0) {
      EXPECT_NEAR(sky[1], 0, 1e-12);
      EXPECT_GT(sky[2], std::cos(delta) * sun[2]);
    } else {
      EXPECT_GT(sky[0], 0);  // x-hat fallback at zenith/nadir.
    }
    for (double pole : { 0.0, 1e-14, kPi - 1e-14, kPi }) {
      const vm::SpherePoint d{ -std::sin(pole), 0, -std::cos(pole) };
      const auto next = vm::BuildRadialMeridianPose(u, d, sun, pose);
      if (!next) {
        ADD_FAILURE();
        continue;
      }
      check(*next, sun);
      for (int i = 0; i < 9; ++i) {
        EXPECT_NEAR((*next)[i], (*pose)[i], 1e-12);
      }
      const auto minimal = vm::BuildRadialMeridianPose(u, d, sun);
      if (!minimal) {
        ADD_FAILURE();
        continue;
      }
      check(*minimal, sun);
    }
  }
  EXPECT_FALSE(vm::BuildRadialMeridianPose({}, outgoing, u));
}

TEST(AnalyzeViewModel, RadialVisibilityDedupAndGapsRespectFeatureKinds) {
  vm::RandomRadialData data;
  data.summary.has_corridor_open = data.summary.has_optical_domain = 1;
  data.summary.optical_min_rad = 20 * kPi / 180;
  data.summary.optical_max_rad = 160 * kPi / 180;
  data.summary.corridor_min_rad = 20.2 * kPi / 180;
  data.summary.corridor_max_rad = 158 * kPi / 180;
  data.features.resize(4);
  auto& critical = data.features[0].value;
  critical.kind = 2;
  critical.corridor_open = 1;
  critical.delta_rad = 20 * kPi / 180;
  data.features[1].value.kind = 3;  // corridor_open deliberately false.
  data.features[2].value.kind = 0;
  data.features[3].value.kind = 2;
  EXPECT_EQ(vm::RadialCoincidentRing(data, 20.25 * kPi / 180), 0);
  EXPECT_EQ(vm::RadialCoincidentRing(data, 20.26 * kPi / 180), -1);
  EXPECT_NE(vm::RadialFeatureLabel(data, 0).find("corridor min"), std::string::npos);
  EXPECT_TRUE(vm::RadialFeatureVisible(data.features[1].value, false));
  EXPECT_TRUE(vm::RadialFeatureVisible(data.features[2].value, false));
  auto pole = data.features[2].value;
  pole.kind = 1;
  EXPECT_TRUE(vm::RadialFeatureVisible(pole, false));
  EXPECT_FALSE(vm::RadialFeatureVisible(data.features[3].value, false));
  EXPECT_TRUE(vm::RadialFeatureVisible(data.features[3].value, true));
  const auto gaps = vm::RadialGaps(data);
  EXPECT_NEAR(gaps[0] * 180 / kPi, 0.2, 1e-12);
  EXPECT_NEAR(gaps[1] * 180 / kPi, 2, 1e-12);
  data.summary.has_corridor_open = 0;
  EXPECT_TRUE(std::isnan(vm::RadialGaps(data)[0]));
}

TEST(AnalyzeViewModel, SphereOwnsBoundaryTerrainAndFeasibleContourSegments) {
  vm::InspectorInput input;
  input.shape = Shape();
  input.faces = { 3, 5 };
  auto sphere = vm::QueryInspectorSphere(input);
  ASSERT_EQ(sphere.error, LUMICE_OK);
  ASSERT_EQ(sphere.boundary_status, 0);
  ASSERT_FALSE(sphere.boundary_pieces.empty());
  ASSERT_FALSE(sphere.corners.empty());
  ASSERT_FALSE(sphere.extrema.empty());
  EXPECT_FALSE(sphere.constant_field);
  EXPECT_EQ(sphere.critical_coverage_certified, 0);
  ASSERT_FALSE(sphere.critical_points.empty());
  // Independent 60-degree prism minimum; the returned classification remains
  // multistart evidence, not a completeness claim.
  EXPECT_EQ(sphere.critical_points[0].kind, 0);
  EXPECT_NEAR(sphere.critical_points[0].value, 2 * std::asin(kN / 2) - kPi / 3, 1e-9);
  vm::SpherePoint centroid{};
  for (const auto& piece : sphere.boundary_pieces) {
    EXPECT_EQ(piece.points.size(), piece.values.size());
    for (const auto& u : piece.points) {
      for (int j = 0; j < 3; ++j) {
        centroid[j] += u[j];
      }
    }
  }
  const double norm = std::hypot(centroid[0], centroid[1], centroid[2]);
  for (int j = 0; j < 3; ++j) {
    EXPECT_NEAR(sphere.default_target[j], centroid[j] / norm, 1e-12);
  }
  // Query temporaries have already died. A moved/copied payload retains geometry
  // and each corner's variable-size classifications, not dangling result borrows.
  const auto retained = sphere;
  sphere = {};
  auto path = MakePath();
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathBoundary(path.get(), &raw), LUMICE_OK);
  auto result = vm::TakeResult(raw);
  LUMICE_AnalyzeBoundary boundary{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundary(result.get(), &boundary), LUMICE_OK);
  ASSERT_EQ(retained.corners.size(), static_cast<std::size_t>(boundary.corner_count));
  const auto& corner = boundary.corners[0];
  EXPECT_EQ(retained.corners[0].margins, std::vector<int>(corner.margins, corner.margins + corner.margin_count));
  EXPECT_DOUBLE_EQ(retained.corners[0].residual, corner.residual);
  EXPECT_DOUBLE_EQ(retained.extrema[0].value, boundary.extrema[0].value);
  ASSERT_FALSE(retained.contours.empty());
  EXPECT_EQ(retained.grid.width, 37);
  ASSERT_EQ(retained.grid.samples.size(), 37u * 37u);
  const double live_level = 30 * kPi / 180;
  const auto live = vm::ExtractSphereContour(retained.grid, live_level);
  ASSERT_FALSE(live.empty());
  double live_error = 0;
  for (const auto& segment : live) {
    for (const auto& u : segment.points) {
      LUMICE_AnalyzeFieldSample field{};
      EXPECT_EQ(LUMICE_AnalyzePathEvaluateU(path.get(), u.data(), &field, nullptr), LUMICE_OK);
      live_error = std::max(live_error, std::abs(field.d_value - live_level));
    }
  }
  // The central stereographic cells span about 6 degrees; linear retained-grid
  // interpolation resolves this level within 2 degrees, not the refined-query tolerance.
  EXPECT_LT(live_error, 2 * kPi / 180);
  EXPECT_TRUE(vm::ExtractSphereContour({}, live_level).empty());
  EXPECT_NE(retained.contour_status.find("uncertified"), std::string::npos);
  int invalid_points = 0;
  double worst_level_error = 0;
  for (const auto& contour : retained.contours) {
    if (contour.points.size() != 2) {
      ++invalid_points;
      continue;
    }
    vm::SpherePoint midpoint{};
    for (int j = 0; j < 3; ++j) {
      midpoint[j] = contour.points[0][j] + contour.points[1][j];
    }
    const double length = std::hypot(midpoint[0], midpoint[1], midpoint[2]);
    for (double& v : midpoint) {
      v /= length;
    }
    for (const auto& u : { contour.points[0], midpoint, contour.points[1] }) {
      LUMICE_AnalyzeFieldSample field{};
      const auto error = LUMICE_AnalyzePathEvaluateU(path.get(), u.data(), &field, nullptr);
      invalid_points += error != LUMICE_OK || field.location != 0 || !std::isfinite(field.d_value);
      EXPECT_NEAR(std::hypot(u[0], u[1], u[2]), 1, 1e-12);
      if (u != midpoint) {
        worst_level_error = std::max(worst_level_error, std::abs(field.d_value - contour.level));
      }
    }
  }
  EXPECT_EQ(invalid_points, 0);
  EXPECT_LT(worst_level_error, 0.002);  // ten bisections of a coarse spherical edge
}

TEST(AnalyzeViewModel, SphereKeepsTirStepCoverageAndConstantSlabHonest) {
  vm::InspectorInput input;
  input.shape = Shape();
  for (const auto& faces : { std::vector<int>{ 3, 1, 5 }, std::vector<int>{ 3, 7, 5 } }) {
    input.faces = faces;
    const auto sphere = vm::QueryInspectorSphere(input);
    EXPECT_EQ(sphere.error, LUMICE_OK);
    if (sphere.kinks.size() != 1) {
      ADD_FAILURE() << "Expected the one internal TIR turn";
      continue;
    }
    const auto& kink = sphere.kinks[0];
    EXPECT_EQ(kink.step, 1);
    EXPECT_EQ(kink.margin, 3);
    EXPECT_EQ(kink.coverage, faces[1] == 1 ? 0 : 1);
    EXPECT_EQ(kink.status, 0);
    EXPECT_FALSE(kink.arcs.empty());
    for (const auto& arc : kink.arcs) {
      EXPECT_EQ(arc.points.size(), arc.values.size());
      EXPECT_FALSE(arc.points.empty());
    }
  }
  input.faces = { 3, 6 };
  const auto constant = vm::QueryInspectorSphere(input);
  EXPECT_EQ(constant.error, LUMICE_OK);
  EXPECT_TRUE(constant.constant_field);
  EXPECT_DOUBLE_EQ(constant.constant_value, 0);
  EXPECT_EQ(constant.critical_coverage_certified, 1);
  EXPECT_TRUE(constant.critical_points.empty());
  EXPECT_TRUE(constant.contours.empty());
  EXPECT_NE(constant.contour_status.find("Constant"), std::string::npos);
}

TEST(AnalyzeViewModel, SphereRefusalUsesEntryNormalAndCancellationNeverInventsGeometry) {
  vm::InspectorInput input;
  input.shape = Shape();
  input.faces = { 3, 5 };
  input.refractive_index = 3;  // 2 asin(1/n) < 60 degrees: the prism domain is empty.
  const auto refused = vm::QueryInspectorSphere(input);
  EXPECT_NE(refused.boundary_status, 0);
  EXPECT_FALSE(refused.boundary_message.empty());
  EXPECT_TRUE(refused.boundary_pieces.empty());
  EXPECT_TRUE(refused.contours.empty());
  EXPECT_FALSE(refused.constant_field);
  EXPECT_EQ(refused.default_target, refused.entry_normal);
  EXPECT_NEAR(std::hypot(refused.entry_normal[0], refused.entry_normal[1], refused.entry_normal[2]), 1, 1e-12);
  vm::QueryTicket ticket;
  ticket.RequestStop();
  const auto cancelled = vm::QueryInspectorSphere(input, &ticket);
  EXPECT_TRUE(cancelled.cancelled);
  EXPECT_TRUE(cancelled.boundary_pieces.empty());
  EXPECT_TRUE(cancelled.contours.empty());
  EXPECT_EQ(cancelled.critical_status, -1);
  input.faces.clear();
  const auto invalid = vm::QueryInspectorSphere(input);
  EXPECT_NE(invalid.error, LUMICE_OK);
  EXPECT_FALSE(invalid.notes.empty());
  EXPECT_EQ(invalid.boundary_status, -1);
  EXPECT_TRUE(invalid.critical_points.empty());
}
}  // namespace
