#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "gui/inspector_overlay_commands.hpp"

namespace {
namespace gui = lumice::gui;
namespace overlays = gui::inspector_overlays;
using Kind = gui::InspectorEdit::Kind;

TEST(InspectorOverlayCommands, DispatchSurvivesEveryOrderAndRejectsDisabledAbsentAndLocalRows) {
  const gui::InspectorDisplay display;
  const lumice::presenter::AnalyzeViewModel model;
  std::array<gui::components::Command, 4> rows{ overlays::Describe(Kind::kLayer, display, model),
                                                overlays::Describe(Kind::kTirMarkers, display, model),
                                                overlays::Describe(Kind::kCorridorWalls, display, model),
                                                gui::components::Command{ "mc", "MC Image" } };
  const auto less = [](const auto& a, const auto& b) { return std::string_view(a.key) < b.key; };
  std::sort(rows.begin(), rows.end(), less);
  int permutations = 0;
  do {
    const gui::components::Rows<gui::components::Command> offered{ rows.data(), rows.size() };
    const auto tir = overlays::Edit("tir_arcs", offered);
    ASSERT_TRUE(tir);
    EXPECT_EQ(tir->kind, Kind::kLayer);
    EXPECT_EQ(tir->index, static_cast<int>(lumice::presenter::CurveLayer::kTir));
    EXPECT_EQ(tir->enabled, !model.LayerVisible(lumice::presenter::CurveLayer::kTir));
    EXPECT_EQ(overlays::Edit("tir_markers", offered)->kind, Kind::kTirMarkers);
    EXPECT_EQ(overlays::Edit("corridor_walls", offered)->kind, Kind::kCorridorWalls);
    EXPECT_FALSE(overlays::Edit("mc", offered));
    EXPECT_FALSE(overlays::Edit("optical_bounds", offered));
    EXPECT_FALSE(overlays::Edit("unknown", offered));
    ++permutations;
  } while (std::next_permutation(rows.begin(), rows.end(), less));
  EXPECT_EQ(permutations, 24);
  auto unavailable = overlays::Describe(Kind::kLayer, display, model, "Notice", false, "No active path");
  EXPECT_FALSE(overlays::Edit("tir_arcs", { &unavailable, 1 }));
  EXPECT_STREQ(unavailable.reason, "No active path");
  EXPECT_STREQ(unavailable.notice, "Notice");
  EXPECT_FALSE(overlays::Edit("tir_arcs", {}));
}

TEST(InspectorOverlayCommands, EveryExistingIdentityKeepsItsDefaultAndTargetsOnlyItsOwnAction) {
  struct Expected {
    Kind kind;
    const char* key;
    const char* caption;
    bool selected;
  };
  const Expected expected[]{
    { Kind::kBlur, "blur", "Blur Band", true },
    { Kind::kChromatic, "dispersion", "Dispersion", true },
    { Kind::kTirMarkers, "tir_markers", "TIR Markers", false },
    { Kind::kLayer, "tir_arcs", "TIR Arcs", true },
    { Kind::kCorridorWalls, "corridor_walls", "Corridor Walls", false },
    { Kind::kEntryGrazing, "entry_grazing", "Entry Grazing", false },
    { Kind::kExitGrazing, "exit_grazing", "Exit Grazing", false },
    { Kind::kOpticalBounds, "optical_bounds", "Optical Bounds", false },
    { Kind::kSphereContours, "contours", "Contours", true },
    { Kind::kSphereTir, "tir", "TIR", true },
    { Kind::kSphereTrajectory, "trajectory", "Trajectory", true },
    { Kind::kCrystalFaceLabels, "faces", "Face labels", false },
    { Kind::kCrystalEnergy, "energy", "Energy %", true },
  };
  const gui::InspectorDisplay display;
  const lumice::presenter::AnalyzeViewModel model;
  for (const auto& value : expected) {
    SCOPED_TRACE(value.key);
    const auto command = overlays::Describe(value.kind, display, model);
    EXPECT_STREQ(command.key, value.key);
    EXPECT_STREQ(command.caption, value.caption);
    EXPECT_EQ(command.selected, value.selected);
    const auto edit = overlays::Edit(value.key, { &command, 1 });
    if (!edit) {
      ADD_FAILURE() << "Missing command: " << value.key;
      continue;
    }
    EXPECT_EQ(edit->kind, value.kind);
    EXPECT_EQ(edit->enabled, !value.selected);
  }
}

TEST(InspectorOverlayCommands, GrazingKeysSurviveOmissionReorderingAndDisabledRows) {
  gui::InspectorDisplay display;
  const lumice::presenter::AnalyzeViewModel model;
  display.exit_grazing = true;
  std::array<gui::components::Command, 3> rows{ overlays::Describe(Kind::kExitGrazing, display, model),
                                                overlays::Describe(Kind::kLayer, display, model),
                                                overlays::Describe(Kind::kEntryGrazing, display, model) };
  const auto less = [](const auto& a, const auto& b) { return std::string_view(a.key) < b.key; };
  std::sort(rows.begin(), rows.end(), less);
  do {
    const gui::components::Rows<gui::components::Command> offered{ rows.data(), rows.size() };
    ASSERT_TRUE(overlays::Edit("entry_grazing", offered));
    EXPECT_EQ(overlays::Edit("entry_grazing", offered)->kind, Kind::kEntryGrazing);
    EXPECT_TRUE(overlays::Edit("entry_grazing", offered)->enabled);
    EXPECT_EQ(overlays::Edit("exit_grazing", offered)->kind, Kind::kExitGrazing);
    EXPECT_FALSE(overlays::Edit("exit_grazing", offered)->enabled);
    EXPECT_EQ(overlays::Edit("tir_arcs", offered)->kind, Kind::kLayer);
  } while (std::next_permutation(rows.begin(), rows.end(), less));
  const auto exit = overlays::Describe(Kind::kExitGrazing, display, model, nullptr, false, "Not Q^2");
  EXPECT_STREQ(exit.reason, "Not Q^2");
  EXPECT_FALSE(overlays::Edit("exit_grazing", { &exit, 1 }));
  EXPECT_FALSE(overlays::Edit("entry_grazing", { &exit, 1 }));
}

TEST(InspectorOverlayCommands, DistinctCanvasControlsKeepTheirOwnStateAndExplicitEditKinds) {
  gui::InspectorDisplay display;
  const lumice::presenter::AnalyzeViewModel model;
  display.tir_markers = true;
  display.sphere_tir = false;
  display.crystal_energy = false;
  const auto markers = overlays::Describe(Kind::kTirMarkers, display, model);
  const auto sphere = overlays::Describe(Kind::kSphereTir, display, model);
  const auto energy = overlays::Describe(Kind::kCrystalEnergy, display, model);
  EXPECT_TRUE(markers.selected);
  EXPECT_FALSE(sphere.selected);
  EXPECT_FALSE(energy.selected);
  EXPECT_EQ(overlays::Edit("tir_markers", { &markers, 1 })->kind, Kind::kTirMarkers);
  EXPECT_FALSE(overlays::Edit("tir_markers", { &markers, 1 })->enabled);
  EXPECT_EQ(overlays::Edit("tir", { &sphere, 1 })->kind, Kind::kSphereTir);
  EXPECT_TRUE(overlays::Edit("tir", { &sphere, 1 })->enabled);
  EXPECT_EQ(overlays::Edit("energy", { &energy, 1 })->kind, Kind::kCrystalEnergy);
  EXPECT_TRUE(overlays::Edit("energy", { &energy, 1 })->enabled);
  EXPECT_FALSE(overlays::Edit("tir_arcs", { &sphere, 1 }));
}

TEST(InspectorOverlayCommands, LampKeysAndEyeLayerGateKeepIndependentDefaults) {
  namespace pres = lumice::presenter;
  pres::InspectorInput input;
  input.lamp = pres::InspectorLamp{};
  input.lamp->distance = 20;
  input.faces = { 3, 5 };
  input.sun = { 1, 0, 0 };
  input.law.azimuth = { 1, 0, 360 };
  input.law.latitude = { 0, 0, 0 };
  input.law.roll = { 0, 0, 0 };
  pres::AnalyzeViewModel model;
  model.SetRecommendation(input.law);
  gui::InspectorDisplay display;
  auto rows = overlays::Lamp(display, model, input);
  EXPECT_STREQ(rows[0].key, "lamp_outline");
  EXPECT_TRUE(rows[0].available && rows[0].selected);
  EXPECT_STREQ(rows[1].key, "eye_adjacent");
  EXPECT_TRUE(rows[1].available);
  EXPECT_FALSE(rows[1].selected);
  EXPECT_EQ(overlays::Edit("lamp_outline", { rows.data(), rows.size() })->kind, Kind::kLampOutline);
  EXPECT_EQ(overlays::Edit("eye_adjacent", { rows.data(), rows.size() })->kind, Kind::kEyeAdjacent);
  input.lamp->low = 1;
  rows = overlays::Lamp(display, model, input);
  EXPECT_FALSE(rows[1].available);
  EXPECT_FALSE(overlays::Edit("eye_adjacent", { rows.data(), rows.size() }));
  EXPECT_NE(std::string(rows[1].reason).find("does not contain the observer"), std::string::npos);
  input.lamp->low = -2;
  input.lamp->high = -1;
  EXPECT_FALSE(pres::InspectorEyeAdjacentAvailable(input));
  input.lamp->high = 0;
  EXPECT_TRUE(pres::InspectorEyeAdjacentAvailable(input));
  input.lamp->beam_enabled = true;
  rows = overlays::Lamp(display, model, input);
  EXPECT_NE(std::string(rows[0].notice).find("enabled beam cone"), std::string::npos);
  model.ChooseSkeleton(pres::Skeleton::kRandom);
  EXPECT_FALSE(overlays::Lamp(display, model, input)[0].available);
}

TEST(InspectorOverlayCommands, LampSpatialClippingKeepsCrossingsAndNeverConnectsExcludedStretches) {
  namespace pres = lumice::presenter;
  // A native line is a sampled spatial polyline. Both endpoints can be outside
  // a convex clip volume even when its middle crosses the observer's layer/range.
  LUMICE_AnalyzeLampNode nodes[4]{};
  const auto set = [&](int i, double x, double y, double z) {
    const double distance = std::hypot(x, y, z);
    nodes[i].distance = distance / 10;
    nodes[i].sky[0] = x / distance;
    nodes[i].sky[1] = y / distance;
    nodes[i].sky[2] = z / distance;
  };
  pres::InspectorLamp lamp;
  lamp.distance = 10;
  lamp.low = -1;
  lamp.high = 1;
  lamp.range = 3;
  LUMICE_AnalyzeLampLine native{ LUMICE_ANALYZE_LAMP_INTERNAL_TIR, 1, 4, nodes, 2 };
  set(0, 1, 0, -4);
  set(1, 1, 0, 4);
  std::vector<pres::LampLine> lines;
  pres::AppendClippedLampLine(native, 7, lamp, lines);
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].member, 7);
  EXPECT_EQ(lines[0].step, 1);
  EXPECT_EQ(lines[0].face, 4);
  EXPECT_NEAR(lines[0].distance.front(), std::sqrt(2), 1e-12);
  EXPECT_NEAR(lines[0].sky.front()[2] * lines[0].distance.front(), -1, 1e-12);
  EXPECT_NEAR(lines[0].sky.back()[2] * lines[0].distance.back(), 1, 1e-12);
  // Two range crossings, a fully excluded middle stretch, then another crossing.
  lamp.low = -INFINITY;
  lamp.high = INFINITY;
  set(0, -5, 1, 0);
  set(1, 5, 1, 0);
  set(2, 5, -1, 0);
  set(3, -5, -1, 0);
  native.node_count = 4;
  lines.clear();
  pres::AppendClippedLampLine(native, 0, lamp, lines);
  ASSERT_EQ(lines.size(), 2u);
  for (const auto& line : lines) {
    EXPECT_NEAR(line.distance.front(), 3, 1e-12);
    EXPECT_NEAR(line.distance.back(), 3, 1e-12);
    EXPECT_NEAR(line.sky.front()[0] * line.distance.front(), std::sqrt(8) * (line.sky.front()[1] > 0 ? -1 : 1), 1e-12);
  }
  lamp.range = INFINITY;
  lines.clear();
  pres::AppendClippedLampLine(native, 0, lamp, lines);
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].sky.size(), 4u);
  nodes[1].distance = NAN;
  lines.clear();
  pres::AppendClippedLampLine(native, 0, lamp, lines);
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].sky.size(), 2u);
}

}  // namespace
