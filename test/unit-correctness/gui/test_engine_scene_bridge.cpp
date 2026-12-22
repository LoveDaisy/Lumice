#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "presenter/engine_scene_bridge.hpp"
#include "presenter/filter_text.hpp"

namespace lumice::gui {
namespace {
using Json = nlohmann::json;
SceneDocument Document() {
  SceneDocument state;
  state.crystals.emplace_back();
  state.layers = { { 0, { { 0, std::nullopt, 100, true } } } };
  state.renderer.exposure_offset = 3;
  state.renderer.fov = 61;
  state.renderer.elevation = 12;
  state.renderer.azimuth = 23;
  state.renderer.roll = 34;
  return state;
}
Json SceneJson(const ScenePtr& scene) {
  size_t length = 0;
  if (!scene || LUMICE_SceneToJson(scene.get(), nullptr, 0, &length) != LUMICE_OK)
    return Json{};
  std::vector<char> bytes(length + 1);
  if (LUMICE_SceneToJson(scene.get(), bytes.data(), bytes.size(), nullptr) != LUMICE_OK)
    return Json{};
  return Json::parse(bytes.data());
}
TEST(EngineSceneBridge, CommitIsNeutralTextureAndExportBakesTheViewEv) {
  auto state = Document();
  const auto commit = SceneJson(BuildScene(state, SceneIntent::kSimCommit));
  const auto exported = SceneJson(BuildScene(state, SceneIntent::kJsonExport));
  ASSERT_TRUE(commit.contains("render"));
  ASSERT_TRUE(exported.contains("render"));
  const auto& c = commit["render"][0];
  const auto& e = exported["render"][0];
  EXPECT_EQ(c["intensity_factor"], 1);
  EXPECT_EQ(e["intensity_factor"], 8);
  EXPECT_EQ(c["lens"]["type"], "dual_fisheye_equal_area");
  EXPECT_EQ(c["lens"]["fov"], 180);
  EXPECT_EQ(e["lens"]["type"], "linear");
  EXPECT_EQ(e["lens"]["fov"], 61);
  EXPECT_EQ(c["view"]["elevation"], 0);
  EXPECT_EQ(e["view"]["elevation"], 12);
  EXPECT_EQ(c["view"]["azimuth"], 0);
  EXPECT_EQ(e["view"]["azimuth"], 23);
}
TEST(EngineSceneBridge, FixedLampAxesSurviveCommitAndExport) {
  auto state = Document();
  state.use_lamp = true;
  auto& crystal = state.crystals[0];
  crystal.zenith = { AxisDistType::kGauss, 90, 0 };
  crystal.roll = { AxisDistType::kGauss, 12, 0 };
  for (auto intent : { SceneIntent::kSimCommit, SceneIntent::kJsonExport }) {
    const auto json = SceneJson(BuildScene(state, intent));
    const auto& axis = json.at("crystal").at(0).at("axis");
    EXPECT_EQ(axis.at("zenith"), 90);
    EXPECT_EQ(axis.at("roll"), 12);
    EXPECT_EQ(axis.at("azimuth").at("std"), 360);
  }
  crystal.zenith.std = .001f;
  const auto spread = SceneJson(BuildScene(state, SceneIntent::kSimCommit));
  EXPECT_FLOAT_EQ(spread.at("crystal").at(0).at("axis").at("zenith").at("std").get<float>(), .001f);
  state.use_lamp = false;
  const auto sun = SceneJson(BuildScene(state, SceneIntent::kSimCommit));
  EXPECT_EQ(sun.at("crystal").at(0).at("axis").at("roll").at("type"), "gauss");
}

TEST(EngineSceneBridge, DraftOnlyFilterDoesNotExportAnExecutablePredicate) {
  auto state = Document();
  state.filters.emplace_back();
  state.filters[0].param = { { "3--5", {} } };
  state.layers[0].entries[0].filter_id = 0;
  EXPECT_EQ(SummarizeSopExpansion(state.filters[0]).clause_count, 0u);
  const auto json = SceneJson(BuildScene(state, SceneIntent::kJsonExport));
  ASSERT_TRUE(json.contains("scene"));
  EXPECT_TRUE(json["filter"].empty());
  EXPECT_FALSE(json["scene"]["scattering"][0]["entries"][0].contains("filter"));
}
TEST(EngineSceneBridge, SopCartesianOverflowReturnsFirstReferenceAndLeavesOutputUntouched) {
  auto state = Document();
  state.filters.emplace_back();
  auto& filter = state.filters[0];
  filter.name = "too many clauses";
  for (int i = 0; i <= LUMICE_MAX_CONFIG_CLAUSES; ++i)
    filter.param.push_back({ "3-5", { RaypathParams{ "3-5" } } });
  state.layers[0].entries[0].filter_id = 0;
  EXPECT_TRUE(SummarizeSopExpansion(filter).overflow);
  FilterOverflowInfo info;
  EXPECT_FALSE(BuildScene(state, SceneIntent::kSimCommit, &info));
  EXPECT_EQ(info.layer_index, 0);
  EXPECT_EQ(info.entry_index, 0);
  EXPECT_EQ(info.filter_name, filter.name);
  std::string json = "untouched", warning;
  EXPECT_FALSE(BuildExportJsonOrWarn(state, &json, &warning));
  EXPECT_EQ(json, "untouched");
  EXPECT_NE(warning.find(filter.name), std::string::npos);
}
TEST(EngineSceneBridge, ColorClassAndReferenceOverflowHaveDistinctLocators) {
  auto state = Document();
  state.raypath_color.resize(LUMICE_MAX_CONFIG_COLOR_CLASSES + 1);
  ColorClassOverflowInfo info;
  EXPECT_FALSE(BuildScene(state, SceneIntent::kJsonExport, nullptr, &info));
  EXPECT_TRUE(info.class_over_cap);
  EXPECT_EQ(info.ref_index, -1);
  state.raypath_color.resize(1);
  state.raypath_color[0].match.resize(LUMICE_MAX_CONFIG_COLOR_REFS + 1);
  info = {};
  EXPECT_FALSE(BuildScene(state, SceneIntent::kJsonExport, nullptr, &info));
  EXPECT_FALSE(info.class_over_cap);
  EXPECT_EQ(info.class_index, 0);
  EXPECT_EQ(info.ref_index, LUMICE_MAX_CONFIG_COLOR_REFS);
}
TEST(EngineSceneBridge, GridOverflowIsExportOnlyAndDoesNotTruncate) {
  auto state = Document();
  state.show_grid_line = true;
  state.renderer.fov = 20;
  GridOverflowInfo info;
  EXPECT_TRUE(BuildScene(state, SceneIntent::kSimCommit, nullptr, nullptr, &info));
  EXPECT_EQ(info.family, GridOverflowInfo::Family::kNone);
  EXPECT_FALSE(BuildScene(state, SceneIntent::kJsonExport, nullptr, nullptr, &info));
  EXPECT_EQ(info.family, GridOverflowInfo::Family::kLongitude);
  EXPECT_GT(info.count, LUMICE_MAX_CONFIG_GRID_LINES);
}
TEST(EngineSceneBridge, CrystalWireTranslationRetainsShapeGroupsAndAxes) {
  CrystalConfig crystal;
  crystal.type = CrystalType::kPyramid;
  crystal.height = { ShapeDistType::kUniform, 2, 0.5 };
  crystal.height.sync_group = 3;
  crystal.upper_alpha = 28;
  crystal.lower_alpha = 31;
  crystal.face_distance[2] = { ShapeDistType::kUniform, 1.2f, 0.2f };
  crystal.face_distance[2].sync_group = 4;
  crystal.zenith = { AxisDistType::kLaplacian, 90, 2 };
  LUMICE_CrystalParam wire{};
  FillCrystalParam(crystal, &wire);
  EXPECT_EQ(wire.zenith.type, LUMICE_DIST_LAPLACIAN);
  EXPECT_FLOAT_EQ(wire.zenith.center, 90);
  EXPECT_EQ(wire.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + 2], 4);
}
TEST(EngineSceneBridge, DisabledEntryKeepsItsDocumentWeightButExportsZero) {
  auto state = Document();
  state.layers[0].entries[0].enabled = false;
  const auto json = SceneJson(BuildScene(state, SceneIntent::kJsonExport));
  ASSERT_TRUE(json.contains("scene"));
  EXPECT_EQ(json["scene"]["scattering"][0]["entries"][0]["proportion"], 0);
  EXPECT_FLOAT_EQ(state.layers[0].entries[0].proportion, 100);
}
}  // namespace
}  // namespace lumice::gui
