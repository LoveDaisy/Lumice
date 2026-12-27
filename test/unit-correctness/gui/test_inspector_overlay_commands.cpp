#include <gtest/gtest.h>

#include <algorithm>
#include <array>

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
}  // namespace
