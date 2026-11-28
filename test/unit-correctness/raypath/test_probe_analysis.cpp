#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

#include "include/lumice_base.h"
#include "include/lumice_raypath.h"
#include "include/lumice_scene.h"
#include "raypath/detail/input_scope.hpp"
#include "raypath/detail/measure_scope.hpp"
#include "raypath/detail/quantity/probe_line.hpp"
#include "raypath/detail/survey/config_fingerprint.hpp"
#include "raypath/detail/survey/survey_assembly.hpp"
#include "raypath/probe_analysis.hpp"
#include "raypath/probe_json.hpp"
#include "raypath/scene_to_analytic.hpp"
#include "raypath/single_path_json.hpp"
#include "raypath/survey_report.hpp"
#include "survey_test_fixtures.hpp"

namespace lumice::raypath {
namespace {
constexpr const char* kProbeCApiScene = R"({
  "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.0 } } ],
  "filter": [],
  "scene": {
    "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
    "ray_num": 1000,
    "max_hits": 7,
    "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
  },
  "render": []
})";

struct ProbeSceneDeleter {
  void operator()(LUMICE_Scene* s) const { LUMICE_SceneDestroy(s); }
};
using ProbeScenePtr = std::unique_ptr<LUMICE_Scene, ProbeSceneDeleter>;

ProbeScenePtr MakeProbeCApiScene() {
  LUMICE_Scene* s = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJson(kProbeCApiScene, &s), LUMICE_OK);
  return ProbeScenePtr(s);
}

struct ProbeReq {
  std::vector<int> faces{ 3, 5 };
  std::vector<int> layers{ 2 };
  LUMICE_PathProbeRequest c{};
  ProbeReq() {
    c.struct_size = sizeof(LUMICE_PathProbeRequest);
    c.crystal_id = 1;
    c.along = LUMICE_PATH_PROBE_ALONG_RADIAL;
    c.at_altitude_deg = -30.0;
    c.at_azimuth_deg = 0.0;
    c.faces = faces.data();
    c.face_count = static_cast<int>(faces.size());
    c.layer_face_counts = layers.data();
    c.layer_count = static_cast<int>(layers.size());
  }
};

TEST(ProbeCApi, WarmDocumentScopesReferenceAndPerProfileClassification) {
  const auto load = [](const char* name) {
    const std::string path = std::string(LUMICE_WARM_FIXTURE_DIR) + "/" + name;
    std::ifstream file(path);
    EXPECT_TRUE(file.is_open()) << path;
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  };
  const std::string scene_text = load("warm_random_scene.json");
  const std::string warm_text = load("warm_random_survey.json");
  LUMICE_Scene* raw = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJson(scene_text.c_str(), &raw), LUMICE_OK);
  const ProbeScenePtr scene(raw);
  ProbeReq request;
  const double wavelengths[] = { 450.0, 550.0 };
  request.c.wavelengths_nm = wavelengths;
  request.c.wavelength_count = 2;
  request.c.sample_count = 20000;
  request.c.warm_json = warm_text.c_str();
  request.c.warm_json_len = warm_text.size();
  LUMICE_PathProbe* raw_result = nullptr;
  char error[512]{};
  ASSERT_EQ(LUMICE_AnalyzePathProbe(scene.get(), &request.c, &raw_result, error, sizeof(error)), LUMICE_OK) << error;
  const std::unique_ptr<LUMICE_PathProbe, void (*)(LUMICE_PathProbe*)> result(raw_result, LUMICE_PathProbeDestroy);
  size_t length = 0;
  ASSERT_EQ(LUMICE_PathProbeToJson(result.get(), nullptr, 0, &length), LUMICE_OK);
  std::string text(length + 1, '\0');
  ASSERT_EQ(LUMICE_PathProbeToJson(result.get(), text.data(), text.size(), &length), LUMICE_OK);
  text.resize(length);
  const nlohmann::json document = nlohmann::json::parse(text);
  EXPECT_DOUBLE_EQ(document["context"]["reference_wavelength_nm"].get<double>(), 450.0);
  EXPECT_EQ(document["context"]["object"]["reason"], "scope_value_mismatch");
  EXPECT_EQ(document["profiles"][0]["dark_regions"]["segments"][0]["kind"], "unknown");
  EXPECT_EQ(document["profiles"][1]["dark_regions"]["segments"][0]["kind"], "outside_support");
}

TEST(ProbeCApi, NullArgumentsAreRejected) {
  const ProbeScenePtr scene = MakeProbeCApiScene();
  ProbeReq req;
  LUMICE_PathProbe* out = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathProbe(nullptr, &req.c, &out, nullptr, 0), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzePathProbe(scene.get(), nullptr, &out, nullptr, 0), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzePathProbe(scene.get(), &req.c, nullptr, nullptr, 0), LUMICE_ERR_NULL_ARG);
  LUMICE_PathProbeDestroy(nullptr);  // a no-op
}

TEST(ProbeCApi, StructSizeSmallerThanThisVersionIsRejected) {
  const ProbeScenePtr scene = MakeProbeCApiScene();
  ProbeReq req;
  // One byte below the smallest size this build reads — the reader gate's own anchor, not a
  // fixed offset from sizeof (appended fields grow sizeof, they never lower the floor).
  req.c.struct_size = offsetof(LUMICE_PathProbeRequest, interrupted) - 1;
  LUMICE_PathProbe* out = nullptr;
  char err[512];
  std::memset(err, 'x', sizeof(err));
  EXPECT_EQ(LUMICE_AnalyzePathProbe(scene.get(), &req.c, &out, err, sizeof(err)), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(out, nullptr);
  EXPECT_NE(std::string(err).find("struct_size"), std::string::npos) << err;
}

TEST(ProbeCApi, UnknownAlongFormIsRefusedByName) {
  const ProbeScenePtr scene = MakeProbeCApiScene();
  ProbeReq req;
  req.c.along = 99;
  LUMICE_PathProbe* out = nullptr;
  char err[512];
  std::memset(err, 'x', sizeof(err));
  EXPECT_NE(LUMICE_AnalyzePathProbe(scene.get(), &req.c, &out, err, sizeof(err)), LUMICE_OK);
  EXPECT_EQ(out, nullptr);
  EXPECT_NE(std::string(err).find("along"), std::string::npos) << err;
}

}  // namespace
}  // namespace lumice::raypath
