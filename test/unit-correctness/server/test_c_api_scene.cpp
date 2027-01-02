#include <gtest/gtest.h>

#include <cstring>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "config/config_manager.hpp"
#include "include/lumice_scene.h"
#include "server/c_api_scene_internal.hpp"

namespace {
using Json = nlohmann::json;
using Scene = std::unique_ptr<LUMICE_Scene, decltype(&LUMICE_SceneDestroy)>;
const char* kScene = R"({"crystal":[{"id":7,"type":"prism","shape":{"height":1}}],"filter":[],
"render":[{"id":3,"resolution":[64,32],"lens":{"type":"linear","fov":60}}],
"scene":{"light_source":{"type":"sun","altitude":20,"spectrum":"D65"},"ray_num":4294967297,
"max_hits":8,"scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":100}]}]}})";

Scene Parse(const Json& root) {
  LUMICE_Scene* raw = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJson(root.dump().c_str(), &raw), LUMICE_OK);
  return Scene(raw, LUMICE_SceneDestroy);
}

class CanonicalScene : public testing::TestWithParam<const char*> {};
TEST_P(CanonicalScene, ExportUsesCoreNormalizationAndCanBeReadAgain) {
  auto root = Json::parse(kScene);
  const std::string kind = GetParam();
  if (kind == "legacy") {
    root["crystal"][0]["type"] = "pyramid";
    root["crystal"][0]["shape"] = { { "prism_h", 1 },
                                    { "upper_h", .2 },
                                    { "lower_h", .2 },
                                    { "upper_indices", { 1, 0, 1 } },
                                    { "lower_indices", { 1, 0, 1 } } };
  } else if (kind == "lamp") {
    root["scene"]["light_source"] = {
      { "type", "lamp" }, { "altitude", 20 }, { "distance", 20 },  { "azimuth", 0 },
      { "radius", 0 },    { "range", 0 },     { "extinction", 0 }, { "spectrum", "D65" }
    };
  }
  if (kind == "lamp")
    root["crystal"][0]["axis"] = { { "zenith", 90 },
                                   { "azimuth", { { "type", "uniform" }, { "mean", 0 }, { "std", 360 } } },
                                   { "roll", 0 } };
  const auto scene = Parse(root);
  ASSERT_TRUE(scene);
  const auto expected = root.get<lumice::ConfigManager>();
  Json normalized = expected;
  normalized["scene"]["ray_allocation"] = expected.scene_.ray_allocation_;
  for (auto& crystal : normalized["crystal"])
    crystal["type"] = root["crystal"][0]["type"];
  if (!normalized.contains("filter"))
    normalized["filter"] = Json::array();
  EXPECT_EQ(SceneRoot(scene.get()), normalized);
  size_t length = 0;
  ASSERT_EQ(LUMICE_SceneToJson(scene.get(), nullptr, 0, &length), LUMICE_OK);
  std::string text(length + 1, '\0');
  ASSERT_EQ(LUMICE_SceneToJson(scene.get(), text.data(), text.size(), nullptr), LUMICE_OK);
  EXPECT_EQ(std::strlen(text.c_str()), length);
  EXPECT_TRUE(Parse(Json::parse(text.c_str())));
  char short_buffer[2]{ 'x', 'x' };
  EXPECT_EQ(LUMICE_SceneToJson(scene.get(), short_buffer, sizeof(short_buffer), nullptr), LUMICE_OK);
  EXPECT_EQ(short_buffer[1], '\0');
  EXPECT_EQ(SceneRoot(scene.get())["scene"]["ray_num"], 4294967297ULL);
  LUMICE_SceneRendererInfo renderer{};
  ASSERT_EQ(LUMICE_SceneGetRenderer(scene.get(), 0, &renderer), LUMICE_OK);
  EXPECT_EQ(renderer.id, 3);
  EXPECT_EQ(renderer.resolution_w, 64);
  EXPECT_FLOAT_EQ(renderer.lens_fov, 60);
  EXPECT_EQ(LUMICE_SceneRendererCount(scene.get()), 1);
  EXPECT_EQ(LUMICE_SceneGetRenderer(scene.get(), 1, &renderer), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_SceneGetRenderer(scene.get(), -1, &renderer), LUMICE_ERR_INVALID_VALUE);
}
INSTANTIATE_TEST_SUITE_P(CoreForms, CanonicalScene, testing::Values("sun", "legacy", "lamp"));

TEST(SceneJson, MergePatchIsAtomicAndCloneIsIndependent) {
  const auto scene = Parse(Json::parse(kScene));
  ASSERT_TRUE(scene);
  const Json before = SceneRoot(scene.get());
  LUMICE_SceneDiagnostic diagnostic{};
  LUMICE_Scene* raw = nullptr;
  ASSERT_EQ(LUMICE_SceneMergePatch(scene.get(), R"({"scene":{"ray_num":17}})", &raw, &diagnostic), LUMICE_OK);
  const Scene patched(raw, LUMICE_SceneDestroy);
  EXPECT_EQ(diagnostic.code, LUMICE_OK);
  EXPECT_EQ(SceneRoot(scene.get()), before);
  EXPECT_EQ(SceneRoot(patched.get())["scene"]["ray_num"], 17);
  EXPECT_EQ(SceneRoot(patched.get())["scene"]["max_hits"], before["scene"]["max_hits"]);
  const Scene clone(LUMICE_SceneClone(patched.get()), LUMICE_SceneDestroy);
  ASSERT_TRUE(clone);
  EXPECT_EQ(SceneRoot(clone.get()), SceneRoot(patched.get()));
  raw = scene.get();
  EXPECT_NE(LUMICE_SceneMergePatch(scene.get(), R"({"crystal":null})", &raw, &diagnostic), LUMICE_OK);
  EXPECT_EQ(raw, nullptr);
  EXPECT_EQ(SceneRoot(scene.get()), before);
  EXPECT_NE(diagnostic.message[0], '\0');
}

struct InvalidScene {
  const char* text;
  LUMICE_ErrorCode code;
};
class SceneDiagnostics : public testing::TestWithParam<InvalidScene> {};
TEST_P(SceneDiagnostics, ReturnsStructuredErrorAndNoHandle) {
  const auto input = GetParam();
  LUMICE_Scene* scene = reinterpret_cast<LUMICE_Scene*>(1);
  LUMICE_SceneDiagnostic diagnostic{};
  EXPECT_EQ(LUMICE_SceneFromJsonWithDiagnostic(input.text, &scene, &diagnostic), input.code);
  EXPECT_EQ(scene, nullptr);
  EXPECT_EQ(diagnostic.code, input.code);
  EXPECT_NE(diagnostic.message[0], '\0');
  EXPECT_EQ(diagnostic.byte_offset != 0, input.code == LUMICE_ERR_INVALID_JSON);
}
INSTANTIATE_TEST_SUITE_P(Errors, SceneDiagnostics,
                         testing::Values(InvalidScene{ "{", LUMICE_ERR_INVALID_JSON },
                                         InvalidScene{ "{}", LUMICE_ERR_MISSING_FIELD },
                                         InvalidScene{ nullptr, LUMICE_ERR_NULL_ARG }));

TEST(SceneJson, RendererQueriesPreserveTheAuthoredDefaultFrame) {
  auto root = Json::parse(kScene);
  auto renderer = root["render"][0];
  renderer["id"] = 1;
  renderer["resolution"] = { 32, 16 };
  root["render"].push_back(renderer);
  const auto scene = Parse(root);
  ASSERT_TRUE(scene);
  LUMICE_SceneRendererInfo info{};
  EXPECT_EQ(LUMICE_SceneRendererCount(scene.get()), 2);
  ASSERT_EQ(LUMICE_SceneGetRenderer(scene.get(), 0, &info), LUMICE_OK);
  EXPECT_EQ(info.id, 3);
  EXPECT_EQ(info.resolution_w, 64);
  ASSERT_EQ(LUMICE_SceneGetRenderer(scene.get(), 1, &info), LUMICE_OK);
  EXPECT_EQ(info.id, 1);
  EXPECT_EQ(SceneRoot(scene.get())["render"][0]["id"], 3);
}

TEST(SceneJson, NullAndFileContracts) {
  LUMICE_SceneDiagnostic diagnostic{};
  LUMICE_Scene* scene = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJson(kScene, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneFromJsonFileWithDiagnostic("nonexistent-scene-config.json", &scene, &diagnostic),
            LUMICE_ERR_FILE_NOT_FOUND);
  EXPECT_EQ(scene, nullptr);
  EXPECT_EQ(diagnostic.code, LUMICE_ERR_FILE_NOT_FOUND);
  EXPECT_EQ(LUMICE_SceneToJson(nullptr, nullptr, 0, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneClone(nullptr), nullptr);
  LUMICE_SceneDestroy(nullptr);
}
}  // namespace
