#include <gtest/gtest.h>
#include <spdlog/sinks/ostream_sink.h>

#include <nlohmann/json.hpp>
#include <sstream>

#include "presenter/client_logger.hpp"
#include "presenter/core_json_importer.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/project_codec.hpp"

namespace lumice::gui {
namespace {
using Json = nlohmann::json;
Json ImportedScene() {
  return Json::parse(R"({
    "crystal":[{"id":900,"type":"prism","shape":{"height":2}},
               {"id":7,"type":"pyramid","shape":{"prism_h":3,"upper_alpha":28,"lower_alpha":28}}],
    "filter":[{"id":500,"type":"complex","composition":[[93,21],93],"symmetry":"PB"},
              {"id":21,"type":"entry_exit","entry":3,"exit":5,"min_len":2,"max_len":4},
              {"id":93,"type":"raypath","raypath":[3,5]}],
    "scene":{"light_source":{"altitude":35,"diameter":0.4,"spectrum":"D65"},"ray_num":1200000,
      "max_hits":7,"ray_allocation":"proportional",
      "scattering":[{"prob":0.4,"entries":[{"crystal":900,"filter":500,"proportion":25},
                                             {"crystal":7,"filter":93,"proportion":75}]},
                    {"prob":0,"entries":[{"crystal":900,"filter":500}]}]},
    "render":[{"lens":{"type":"linear","fov":61},"resolution":[2048,1024],
               "view":{"elevation":12,"azimuth":23,"roll":34},"intensity_factor":4}],
    "raypath_color":{"mode":"painter","classes":[{"color":[1,0,0],"match":[{"layer":0,"crystal":900}]}]}
  })");
}
TEST(CoreJsonImporter, DiagnosticsStayOnTheFrontendLoggerChannel) {
  std::ostringstream output;
  auto& logger = GetGuiLogger();
  const auto old_sinks = logger.sinks();
  const auto old_level = logger.level();
  struct Restore {
    spdlog::logger& logger;
    std::vector<spdlog::sink_ptr> sinks;
    spdlog::level::level_enum level;
    ~Restore() {
      logger.sinks() = std::move(sinks);
      logger.set_level(level);
    }
  } restore{ logger, old_sinks, old_level };
  logger.sinks() = { std::make_shared<spdlog::sinks::ostream_sink_mt>(output) };
  logger.set_level(spdlog::level::trace);
  SceneDocument state;
  EXPECT_TRUE(DeserializeFromJson(R"({"crystal":[{}]})", state));
  logger.flush();
  EXPECT_NE(output.str().find("states no"), std::string::npos);
  TakeDocumentLoadNotices();
}
TEST(CoreJsonImporter, MalformedTypedValuesReturnFailureInsteadOfEscapingTheBoundary) {
  SceneDocument state;
  state.sun.altitude = 73;
  const auto before = SerializeGuiStateJson(state);
  EXPECT_FALSE(DeserializeFromJson(R"({"scene":5})", state));
  EXPECT_EQ(SerializeGuiStateJson(state), before);
  EXPECT_FALSE(DeserializeFromJson(R"({"crystal":[{"id":2,"type":"prism","shape":{"height":{"mean":[]}}}]})", state));
  EXPECT_EQ(SerializeGuiStateJson(state), before);
  EXPECT_FALSE(DeserializeGuiStateJson(R"({"renderer":{"fov":[]}})", state));
  EXPECT_EQ(SerializeGuiStateJson(state), before);
  TakeDocumentLoadNotices();
}
TEST(CoreJsonImporter, NonContiguousIdsBecomeSharedStablePoolReferences) {
  SceneDocument state;
  ASSERT_TRUE(DeserializeFromJson(ImportedScene().dump(), state));
  ASSERT_EQ(state.crystals.size(), 2u);
  ASSERT_EQ(state.filters.size(), 2u);
  ASSERT_EQ(state.layers.size(), 2u);
  const auto& first = state.layers[0].entries[0];
  const auto& repeated = state.layers[1].entries[0];
  EXPECT_EQ(first.crystal_id, repeated.crystal_id);
  EXPECT_EQ(first.filter_id, repeated.filter_id);
  EXPECT_NE(first.crystal_id, state.layers[0].entries[1].crystal_id);
  EXPECT_FLOAT_EQ(state.crystals[first.crystal_id].height.center, 2);
  const auto& filter = state.filters[*first.filter_id];
  ASSERT_EQ(filter.param.size(), 2u);
  EXPECT_EQ(filter.param[0].factors.size(), 2u);
  EXPECT_EQ(filter.param[1].factors.size(), 1u);
  EXPECT_TRUE(filter.sym_p);
  EXPECT_TRUE(filter.sym_b);
  EXPECT_FALSE(filter.sym_d);
  ASSERT_EQ(state.raypath_color.size(), 1u);
  EXPECT_EQ(state.raypath_color[0].match[0].crystal_pool_id, first.crystal_id);
  EXPECT_FLOAT_EQ(state.renderer.exposure_offset, 2);
  EXPECT_FALSE(state.sim.ray_allocation_adaptive);
  EXPECT_NE(first.id, repeated.id);
}
TEST(CoreJsonImporter, ExportImportPreservesExecutableCoreJson) {
  SceneDocument state, again;
  ASSERT_TRUE(DeserializeFromJson(ImportedScene().dump(), state));
  std::string first, second, warning;
  ASSERT_TRUE(BuildExportJsonOrWarn(state, &first, &warning)) << warning;
  ASSERT_TRUE(DeserializeFromJson(first, again));
  ASSERT_TRUE(BuildExportJsonOrWarn(again, &second, &warning)) << warning;
  EXPECT_EQ(Json::parse(first), Json::parse(second));
}
TEST(CoreJsonImporter, UnsupportedComplexFilterIsDroppedWithOwnedDiagnostic) {
  TakeDocumentLoadNotices();
  auto json = ImportedScene();
  json["filter"][0]["composition"] = Json::array({ Json::array({ 12345 }) });
  SceneDocument state;
  ASSERT_TRUE(DeserializeFromJson(json.dump(), state));
  EXPECT_FALSE(state.layers[0].entries[0].filter_id.has_value());
  const auto notices = TakeDocumentLoadNotices();
  EXPECT_TRUE(std::any_of(notices.begin(), notices.end(),
                          [](const std::string& text) { return text.find("12345") != std::string::npos; }));
  EXPECT_TRUE(TakeDocumentLoadNotices().empty());
}
TEST(CoreJsonImporter, MissingCrystalAndFilterRemainValidDocumentReferences) {
  auto json = ImportedScene();
  json["scene"]["scattering"][0]["entries"][0]["crystal"] = 1234;
  json["scene"]["scattering"][0]["entries"][0]["filter"] = 1234;
  SceneDocument state;
  ASSERT_TRUE(DeserializeFromJson(json.dump(), state));
  const auto& entry = state.layers[0].entries[0];
  EXPECT_TRUE(state.crystals.Contains(entry.crystal_id));
  EXPECT_FALSE(entry.filter_id.has_value());
}
TEST(CoreJsonImporter, LegacyFilterRowsMigrateButMalformedDraftsDoNotAcquireMeaning) {
  TakeRaypathCommaMigratedCount();
  TakeInvalidSummandRowCount();
  SceneDocument state;
  ASSERT_TRUE(DeserializeGuiStateJson(R"({"layers":[{"entries":[{"crystal":{"type":"prism"},
    "filter":{"type":"sop","summands":["3,5","3--5","","entry:3 & exit:5 & len:2-4"]}}]}]})",
                                      state));
  ASSERT_EQ(state.filters.size(), 1u);
  EXPECT_EQ(state.filters[0].param.size(), 3u);
  EXPECT_TRUE(state.filters[0].param[1].factors.empty());
  EXPECT_EQ(state.filters[0].param[0].text, "3-5");
  EXPECT_EQ(TakeRaypathCommaMigratedCount(), 1);
  EXPECT_GE(TakeInvalidSummandRowCount(), 1);
}
TEST(CoreJsonImporter, AbsentAndExplicitNoneAreWildcardsButEmptyPathIsNot) {
  auto json = ImportedScene();
  json["filter"] = Json::array(
      { { { "id", 500 }, { "type", "none" } }, { { "id", 93 }, { "type", "raypath" }, { "raypath", Json::array() } } });
  SceneDocument state;
  ASSERT_TRUE(DeserializeFromJson(json.dump(), state));
  ASSERT_TRUE(state.layers[0].entries[0].filter_id.has_value());
  EXPECT_FALSE(state.layers[0].entries[1].filter_id.has_value());
  EXPECT_EQ(state.filters[*state.layers[0].entries[0].filter_id].param[0].factors.size(), 1u);
}
}  // namespace
}  // namespace lumice::gui
