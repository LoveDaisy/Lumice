#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "config/config_manager.hpp"
#include "include/lumice_base.h"
#include "include/lumice_raypath.h"
#include "include/lumice_scene.h"
#include "raypath/detail/survey/config_fingerprint.hpp"
#include "raypath/single_path_json.hpp"
#include "raypath/survey_reuse.hpp"
#include "server/c_api_scene_internal.hpp"  // SceneRoot (test-only exposure)
#include "server/server.hpp"                // ParseConfigManager
#include "util/logger.hpp"

namespace {

// A plain prism under a 20-degree sun; the D65 spectrum leaves the wavelength to the default.
constexpr const char* kScene = R"({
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

struct SceneDeleter {
  void operator()(LUMICE_Scene* s) const { LUMICE_SceneDestroy(s); }
};
struct ResultDeleter {
  void operator()(LUMICE_SinglePathResult* r) const { LUMICE_SinglePathResultDestroy(r); }
};
using ScenePtr = std::unique_ptr<LUMICE_Scene, SceneDeleter>;
using ResultPtr = std::unique_ptr<LUMICE_SinglePathResult, ResultDeleter>;

ScenePtr MakeScene(const char* json = kScene) {
  LUMICE_Scene* s = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJson(json, &s), LUMICE_OK);
  return ScenePtr(s);
}

// Owns the arrays a LUMICE_SinglePathRequest points into.
struct Req {
  std::vector<int> faces;
  std::vector<int> layers;
  std::string warm;
  LUMICE_SinglePathRequest c{};

  Req(std::vector<int> f, std::vector<int> layer_counts, double alt = 20.0, double az = 25.0)
      : faces(std::move(f)), layers(std::move(layer_counts)) {
    c.struct_size = sizeof(LUMICE_SinglePathRequest);
    c.crystal_id = 1;
    c.target_altitude_deg = alt;
    c.target_azimuth_deg = az;
    c.sample_count = 50000;
    c.sun_grid_lat_count = 4;
    Bind();
  }
  void Bind() {
    c.faces = faces.data();
    c.face_count = static_cast<int>(faces.size());
    c.layer_face_counts = layers.data();
    c.layer_count = static_cast<int>(layers.size());
    c.warm_json = warm.empty() ? nullptr : warm.data();
    c.warm_json_len = warm.size();
  }
};

struct Outcome {
  LUMICE_ErrorCode code;
  ResultPtr result;
  std::string error;
};

Outcome Analyse(const LUMICE_Scene* scene, const Req& req) {
  LUMICE_SinglePathResult* raw = reinterpret_cast<LUMICE_SinglePathResult*>(&raw);  // must be overwritten
  char err[512];
  std::memset(err, 'x', sizeof(err));
  const LUMICE_ErrorCode code = LUMICE_AnalyzeSinglePath(scene, &req.c, &raw, err, sizeof(err));
  return { code, ResultPtr(raw), std::string(err) };
}

std::string Json(const LUMICE_SinglePathResult* r) {
  size_t len = 0;
  EXPECT_EQ(LUMICE_SinglePathResultToJson(r, nullptr, 0, &len), LUMICE_OK);
  std::string out(len + 1, '\0');
  size_t len2 = 0;
  EXPECT_EQ(LUMICE_SinglePathResultToJson(r, out.data(), out.size(), &len2), LUMICE_OK);
  EXPECT_EQ(len, len2);
  out.resize(len);
  return out;
}

// The Parry-style axis (zenith gauss 90±1, azimuth full turn, roll gauss 0±1) spelled through the
// scene JSON's axis distributions: the closed-form density facts in log space, the ratio
// reference and the interpretive pose, all read through C (v4.64's pure append). Named apart
// from the local-class face's kParryScene below (this one rides the classic {3,5} fixture).
static std::string LoadWarmAsset(const char* name) {
  std::ifstream in(std::string(LUMICE_WARM_FIXTURE_DIR) + "/" + name);
  if (!in) {
    ADD_FAILURE() << "missing warm fixture: " << name;
    return "{}";
  }
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

class WarmContract : public ::testing::Test {
 protected:
  static constexpr const char* kWitnessScene = R"({
    "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.2 },
                   "axis": { "zenith": { "type": "uniform", "mean": 90, "std": 360 },
                             "azimuth": { "type": "uniform", "mean": 0, "std": 360 } } } ],
    "filter": [],
    "scene": {
      "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
      "ray_num": 1000, "max_hits": 7,
      "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
    },
    "render": []
  })";

  // The full-dimensional warm fixtures are byte-exact CLI products of the two scene configs
  // beside them (regenerate with the commands in the fixtures' PROVENANCE.md): producing that
  // survey runs the delta partition — seconds of CPU the unit layer must not pay every run.
  // The writer-integration side stays live-covered by the cheap refused arm above (kWitnessScene,
  // produced in-process in ~40 ms) and the schema-1 sheet test.
  static const std::string& RandomScene() {
    static const std::string s = LoadWarmAsset("warm_random_scene.json");
    return s;
  }
  static const std::string& RandomSurvey() {
    static const std::string s = LoadWarmAsset("warm_random_survey.json");
    return s;
  }
  static const std::string& Sun33Scene() {
    static const std::string s = LoadWarmAsset("warm_sun33_scene.json");
    return s;
  }
  static const std::string& Sun33Survey() {
    static const std::string s = LoadWarmAsset("warm_sun33_survey.json");
    return s;
  }

  // One production per scene text, cached: the T1 arms' 2M-event probes are the schema's own
  // cost, and the five probes below consume the same two documents.
  static const std::string& CachedSurvey(const char* scene_json) {
    static std::map<std::string, std::string> cache;
    auto it = cache.find(scene_json);
    if (it == cache.end()) {
      std::string text;
      SurveyInto(&text, scene_json);
      it = cache.emplace(scene_json, std::move(text)).first;
    }
    return it->second;
  }

  static void SurveyInto(std::string* text, const char* scene_json = kWitnessScene) {
    LUMICE_Scene* raw = nullptr;
    ASSERT_EQ(LUMICE_SceneFromJson(scene_json, &raw), LUMICE_OK);
    const ScenePtr scene(raw);
    LUMICE_PathSurveyRequest s{};
    s.struct_size = sizeof(s);
    s.crystal_id = 1;
    static const int faces[] = { 3, 5 };
    s.faces = faces;
    s.face_count = 2;
    static const int layers[] = { 2 };
    s.layer_face_counts = layers;
    s.layer_count = 1;
    s.budget_ms = 15000;
    LUMICE_PathSurvey* doc = nullptr;
    ASSERT_EQ(LUMICE_AnalyzePathSurvey(scene.get(), &s, &doc, nullptr, 0), LUMICE_OK);
    const std::unique_ptr<LUMICE_PathSurvey, void (*)(LUMICE_PathSurvey*)> owned(doc, LUMICE_PathSurveyDestroy);
    size_t len = 0;
    LUMICE_PathSurveyToJson(doc, nullptr, 0, &len);
    std::string out(len + 1, '\0');
    LUMICE_PathSurveyToJson(doc, out.data(), out.size(), &len);
    out.resize(len);
    *text = std::move(out);
  }
};

// The closed loop: the survey's warm_index travels back through the point query — seeds consumed
// (zero held on this arm: an honest `seeds: []`), the gates all pass, and the context reads the
// document's structure: the target inside the support, the edge distance, and the band-sum reading
// consumed under the passing scope gate.
TEST_F(WarmContract, ClosedLoopConsumesTheIndexAndAnswersTheContext) {
  const std::string& survey_text = RandomSurvey();
  const nlohmann::json doc = nlohmann::json::parse(survey_text);
  ASSERT_TRUE(doc.contains("warm_index"));
  EXPECT_EQ(doc["warm_index"]["seeds"], nlohmann::json::array());
  EXPECT_FALSE(doc["warm_index"]["config_fingerprint"].get<std::string>().empty());
  EXPECT_FALSE(doc["warm_index"]["reuse_scope"].get<std::string>().empty());
  EXPECT_FALSE(doc["warm_index"]["produced_for"].get<std::string>().empty());

  const ScenePtr scene = MakeScene(RandomScene().c_str());
  Req q({ 3, 5 }, { 2 });
  q.warm = survey_text;
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  EXPECT_EQ(nlohmann::json::parse(Json(o.result.get()))["meta"]["discovery_settings"]["warm_seed_count"], 0);
  const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
  EXPECT_EQ(context["source"], "warm");
  EXPECT_EQ(context["warm_index_absent"], false);
  EXPECT_EQ(context["object"]["state"], "certified");
  EXPECT_TRUE(context["object"]["members"].size() > 0);
  EXPECT_EQ(context["band_sum"]["state"], "finite");
  EXPECT_GT(context["band_sum"]["value"].get<double>(), 0.0);
  EXPECT_DOUBLE_EQ(context["band_sum"]["bin_deg"].get<double>(), 0.1);
  // The nearest sample sits within half a bin of the query's own deviation (the same ruler).
  const double delta_deg = nlohmann::json::parse(Json(o.result.get()))["meta"]["target"]["deviation_deg"].get<double>();
  EXPECT_LT(std::fabs(context["band_sum"]["delta_deg"].get<double>() - delta_deg), 0.05 + 1e-9);
}

// The structure gates go red on a config field inside the routing projection: the crystal
// geometry, the measure (whose echo is absent on this arm — only the fingerprint can catch it),
// and the scope the expansion ran under. Each probe changes exactly one axis and expects the
// refusal to name the warm index.
TEST_F(WarmContract, RoutingAxisMutationsAreRefusedByTheGates) {
  const std::string& survey_text = RandomSurvey();

  // Crystal geometry: height 1.0 -> 1.1.
  const char* taller = R"({
    "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.1 },
                   "axis": { "zenith": { "type": "uniform", "mean": 0, "std": 360 },
                             "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
                             "roll": { "type": "uniform", "mean": 0, "std": 360 } } } ],
    "filter": [],
    "scene": {
      "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
      "ray_num": 1000, "max_hits": 7,
      "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
    },
    "render": []
  })";
  {
    const ScenePtr scene = MakeScene(taller);
    Req q({ 3, 5 }, { 2 });
    q.warm = survey_text;
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    EXPECT_EQ(o.code, LUMICE_ERR_INVALID_VALUE) << o.error;
    EXPECT_NE(o.error.find("warm index"), std::string::npos) << o.error;
  }
  // Measure: roll 360 -> 90 (no family_routing echo on this arm; the fingerprint is the one gate
  // that can see it).
  const char* narrow_roll = R"({
    "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.0 },
                   "axis": { "zenith": { "type": "uniform", "mean": 0, "std": 360 },
                             "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
                             "roll": { "type": "uniform", "mean": 0, "std": 90 } } } ],
    "filter": [],
    "scene": {
      "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
      "ray_num": 1000, "max_hits": 7,
      "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
    },
    "render": []
  })";
  {
    const ScenePtr scene = MakeScene(narrow_roll);
    Req q({ 3, 5 }, { 2 });
    q.warm = survey_text;
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    EXPECT_EQ(o.code, LUMICE_ERR_INVALID_VALUE) << o.error;
    EXPECT_NE(o.error.find("warm index"), std::string::npos) << o.error;
  }
  // The path (the request echo's own gate).
  {
    const ScenePtr scene = MakeScene(RandomScene().c_str());
    Req q({ 3, 6 }, { 2 });
    q.warm = survey_text;
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    EXPECT_EQ(o.code, LUMICE_ERR_INVALID_VALUE) << o.error;
    EXPECT_NE(o.error.find("warm index"), std::string::npos) << o.error;
  }
}

// The reuse domain's positive face: the same warm document with ONLY the sun moved still passes
// every structure gate (sun is not a routing axis), and the band-sum reading falls to the named
// scope mismatch instead of being consumed.
TEST_F(WarmContract, MovedSunPassesTheStructureGatesAndNamesTheScopeMismatch) {
  const std::string& survey_text = RandomSurvey();
  const char* moved_sun = R"({
    "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.0 },
                   "axis": { "zenith": { "type": "uniform", "mean": 0, "std": 360 },
                             "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
                             "roll": { "type": "uniform", "mean": 0, "std": 360 } } } ],
    "filter": [],
    "scene": {
      "light_source": { "type": "sun", "altitude": 45.0, "spectrum": "D65" },
      "ray_num": 1000, "max_hits": 7,
      "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
    },
    "render": []
  })";
  const ScenePtr scene = MakeScene(moved_sun);
  Req q({ 3, 5 }, { 2 });
  q.warm = survey_text;
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
  EXPECT_EQ(context["source"], "warm");
  EXPECT_EQ(context["object"]["state"], "certified");  // the structure reused across the sun move
  EXPECT_EQ(context["band_sum"]["state"], "unevaluated");
  EXPECT_EQ(context["band_sum"]["reason"], "scope_value_mismatch");
}

// The degradation probes, on mutated documents: a truncated scope receipt names the missing
// field, and a stripped warm_index block degrades to the inline context (visible, not a refusal,
// not silent).
TEST_F(WarmContract, FieldMissingAndBlockAbsentDegradeWithNamedDeclarations) {
  const std::string& survey_text = RandomSurvey();
  {
    nlohmann::json doc = nlohmann::json::parse(survey_text);
    doc["scope"].erase("sun_azimuth_deg");
    const ScenePtr scene = MakeScene(RandomScene().c_str());
    Req q({ 3, 5 }, { 2 });
    q.warm = doc.dump();
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    ASSERT_EQ(o.code, LUMICE_OK) << o.error;
    const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
    EXPECT_EQ(context["band_sum"]["state"], "unevaluated");
    EXPECT_EQ(context["band_sum"]["reason"], "scope_field_missing");
    EXPECT_EQ(context["object"]["state"], "certified");
    EXPECT_EQ(context["edge"]["state"], "finite");
  }
  {
    nlohmann::json doc = nlohmann::json::parse(survey_text);
    doc["scope"].erase("wavelength_nm");
    const ScenePtr scene = MakeScene(RandomScene().c_str());
    Req q({ 3, 5 }, { 2 });
    q.warm = doc.dump();
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    ASSERT_EQ(o.code, LUMICE_OK) << o.error;
    const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
    EXPECT_EQ(context["object"]["reason"], "scope_field_missing");
    EXPECT_EQ(context["edge"]["reason"], "scope_field_missing");
    EXPECT_FALSE(context["object"].contains("target_inside_support"));
    EXPECT_EQ(context["band_sum"]["reason"], "scope_field_missing");
  }
  {
    // The block-absent degradation on the cheap refused arm (the full-dimensional inline context
    // runs on the dev-machine bench layer, not here): the stripped block degrades visibly to the
    // inline context, whose structure answers honestly — this arm's support is refused, so the
    // membership stays unevaluated with the named reason, never a silent zero.
    const std::string& witness_text = CachedSurvey(kWitnessScene);
    nlohmann::json doc = nlohmann::json::parse(witness_text);
    doc.erase("warm_index");
    const ScenePtr scene = MakeScene(kWitnessScene);
    Req q({ 3, 5 }, { 2 });
    q.warm = doc.dump();
    q.Bind();
    const Outcome o = Analyse(scene.get(), q);
    ASSERT_EQ(o.code, LUMICE_OK) << o.error;
    const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
    EXPECT_EQ(context["source"], "warm");
    EXPECT_EQ(context["warm_index_absent"], true);
    EXPECT_EQ(context["object"]["state"], "unevaluated");
    EXPECT_EQ(context["object"]["reason"], "survey_carries_no_support");
    EXPECT_EQ(context["band_sum"]["reason"], "warm_index_absent");
    EXPECT_EQ(nlohmann::json::parse(Json(o.result.get()))["meta"]["discovery_settings"]["warm_seed_count"], 0);
  }
}

// The empty-support red arm: a hand-edited (or truncated) document whose support_set carries an
// empty interval list used to pass the shape checks, set has_support, and crash the context on a
// null dereference. Now it reads as no support: the query answers, naming the cause, and never
// dereferences an interval that is not there.
TEST_F(WarmContract, EmptyIntervalListDegradesLikeNoSupport) {
  const std::string& survey_text = RandomSurvey();
  nlohmann::json doc = nlohmann::json::parse(survey_text);
  ASSERT_TRUE(doc.contains("objects") && !doc["objects"].empty());
  doc["objects"][0]["support_set"]["intervals"] = nlohmann::json::array();
  const ScenePtr scene = MakeScene(RandomScene().c_str());
  Req q({ 3, 5 }, { 2 });
  q.warm = doc.dump();
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
  EXPECT_EQ(context["object"]["state"], "unevaluated");
  EXPECT_EQ(context["object"]["reason"], "survey_carries_no_support");
  EXPECT_EQ(context["edge"]["state"], "unevaluated");
  EXPECT_EQ(context["edge"]["reason"], "survey_carries_no_support");
  // The unevaluated blocks carry no value fields (see §3.12): nothing reads as a certified 0.
  EXPECT_FALSE(context["object"].contains("distance_deg"));
  EXPECT_FALSE(context["edge"].contains("distance_deg"));
}

// The dual-arm oracle: the JSON-arm harvest (through DecodeWarmCandidate inside the bridge) and the
// in-memory harvest (inside the analysis's inline assembly) must read the same blocks of the
// same document — here the same config runs both arms, and the structural answers must come out
// field-for-field identical. Only band_sum differs by design (the warm reading exists, the
// inline one names why it does not).
TEST_F(WarmContract, BothHarvestArmsReadTheSameBlocks) {
  // On the cheap refused arm (the full-dimensional pair costs a delta partition per side and
  // runs on the dev-machine bench layer): the JSON-arm harvest (through DecodeWarmCandidate inside
  // the bridge) and the in-memory harvest (inside the analysis's inline assembly) must read the
  // same blocks of the same document — here the same config runs both arms, and the structural
  // answers must come out field-for-field identical.
  const std::string& survey_text = CachedSurvey(kWitnessScene);
  const ScenePtr scene = MakeScene(kWitnessScene);
  Req warm({ 3, 5 }, { 2 });
  warm.warm = survey_text;
  warm.Bind();
  const Outcome warm_out = Analyse(scene.get(), warm);
  ASSERT_EQ(warm_out.code, LUMICE_OK) << warm_out.error;
  Req inline_req({ 3, 5 }, { 2 });
  const Outcome inline_out = Analyse(scene.get(), inline_req);
  ASSERT_EQ(inline_out.code, LUMICE_OK) << inline_out.error;
  const nlohmann::json warm_doc = nlohmann::json::parse(Json(warm_out.result.get()))["survey_context"];
  const nlohmann::json inline_doc = nlohmann::json::parse(Json(inline_out.result.get()))["survey_context"];
  EXPECT_EQ(warm_doc["source"], "warm");
  EXPECT_EQ(inline_doc["source"], "inline");
  EXPECT_EQ(warm_doc["object"], inline_doc["object"]) << warm_doc.dump(1) << " vs " << inline_doc.dump(1);
  EXPECT_EQ(warm_doc["edge"], inline_doc["edge"]);
}

// The scope gate's bit-equality premise, on a value no double spells exactly: the document's sun
// and the query's sun travel the same parse path, so 33.3 arrives bit-identical on both sides
// and the reading is consumed. A parse path that broke that identity would fail this as a
// scope_value_mismatch on a same-config query.
TEST_F(WarmContract, NonExactlyRepresentableSunStillConsumesTheReading) {
  const std::string& survey_text = Sun33Survey();
  const nlohmann::json doc = nlohmann::json::parse(survey_text);
  // The config stores the sun as float: both sides promote the same 33.3f, which is exactly the
  // bit-level same-source identity the scope gate compares (a double 33.3 literal would differ
  // in the last bits and rightly fail the gate).
  ASSERT_DOUBLE_EQ(doc["scope"]["sun_altitude_deg"].get<double>(), static_cast<double>(33.3f));
  const ScenePtr scene = MakeScene(Sun33Scene().c_str());
  Req q({ 3, 5 }, { 2 });
  q.warm = survey_text;
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
  EXPECT_EQ(context["object"]["state"], "certified");  // the structure gates pass on the same config
  EXPECT_EQ(context["band_sum"]["state"], "finite");
  EXPECT_GT(context["band_sum"]["value"].get<double>(), 0.0);
}

TEST_F(WarmContract, ChangedLambdaNamesTheScopeMismatch) {
  const double edge_450 =
      2.0 * std::asin(1.3156924295898642 * std::sin(std::acos(-1.0) / 6.0)) * 180.0 / std::acos(-1.0) - 60.0;
  EXPECT_NEAR(edge_450, 22.27163802869244, 1e-6);
  EXPECT_LT(21.9161264398004, 22.1);
  EXPECT_LT(22.1, edge_450);

  const std::string& survey_text = RandomSurvey();
  const ScenePtr scene = MakeScene(RandomScene().c_str());
  Req q({ 3, 5 }, { 2 });
  q.c.wavelength_nm = 450.0;
  q.c.target_altitude_deg = -2.1;
  q.c.target_azimuth_deg = 0.0;
  q.warm = survey_text;
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  const nlohmann::json context = nlohmann::json::parse(Json(o.result.get()))["survey_context"];
  EXPECT_NEAR(nlohmann::json::parse(Json(o.result.get()))["meta"]["target"]["deviation_deg"].get<double>(), 22.1, 1e-5);
  EXPECT_EQ(context["source"], "warm");
  EXPECT_EQ(context["object"]["state"], "unevaluated");
  EXPECT_EQ(context["object"]["reason"], "scope_value_mismatch");
  EXPECT_FALSE(context["object"].contains("target_inside_support"));
  EXPECT_EQ(context["edge"]["state"], "unevaluated");
  EXPECT_EQ(context["edge"]["reason"], "scope_value_mismatch");
  EXPECT_EQ(context["band_sum"]["state"], "unevaluated");
  EXPECT_EQ(context["band_sum"]["reason"], "scope_value_mismatch");
}

// The seed retention's positive arm: a scene whose T0 routing refuses the delta partition hangs
// the witness argmax pose on the refused card, the warm_index carries it, and a point query
// consumes it as a discovery seed.
TEST_F(WarmContract, WitnessArgmaxSeedTravelsBackAsAWarmSeed) {
  const std::string& survey_text = CachedSurvey(kWitnessScene);
  const nlohmann::json doc = nlohmann::json::parse(survey_text);
  ASSERT_EQ(doc["warm_index"]["seeds"].size(), doc["warm_index"]["seed_sources"].size());
  // kWitnessScene is deterministic and deliberately routes the refused-support arm whose routing
  // holds a pose: an empty seeds block can only mean an upstream change dropped the retention —
  // the regression this test exists to catch — so assert, never skip.
  ASSERT_TRUE(doc["warm_index"]["seeds"].is_array());
  ASSERT_FALSE(doc["warm_index"]["seeds"].empty());
  for (const auto& source : doc["warm_index"]["seed_sources"]) {
    EXPECT_FALSE(source.get<std::string>().empty());
  }
  const ScenePtr scene = MakeScene(kWitnessScene);
  Req q({ 3, 5 }, { 2 });
  q.warm = survey_text;
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  ASSERT_EQ(o.code, LUMICE_OK) << o.error;
  EXPECT_EQ(nlohmann::json::parse(Json(o.result.get()))["meta"]["discovery_settings"]["warm_seed_count"],
            doc["warm_index"]["seeds"].size());
}

// The warm harvest's JSON arm, pinned on a real document: DecodeWarmCandidate reads the probe
// samples' k / k_eff and the lattice count off the asset — the probe tests' crafted in-memory
// sources never exercise this reader path.
TEST_F(WarmContract, WarmHarvestCarriesTheKappaFields) {
  const ScenePtr scene = MakeScene(RandomScene().c_str());
  lumice::ConfigManager config;
  ASSERT_FALSE(static_cast<bool>(lumice::ParseConfigManager(SceneRoot(scene.get()),
                                                            "WarmContract.WarmHarvestCarriesTheKappaFields",
                                                            lumice::GetGlobalLogger(), nullptr, &config)));
  namespace rp = lumice::raypath;
  rp::PathSelection selection;
  selection.crystal_id = 1;
  selection.path_layers = { { 3, 5 } };
  rp::WarmCandidate candidate;
  ASSERT_TRUE(rp::DecodeWarmCandidate(RandomSurvey(), &candidate).Ok());
  std::optional<rp::AdmittedWarmSource> admitted;
  const rp::Error e = rp::ValidateWarmCandidate(config, selection, candidate, &admitted);
  ASSERT_TRUE(e.Ok()) << e.message;
  const auto& harvest = admitted->Facts();
  EXPECT_TRUE(harvest.index_present);
  EXPECT_TRUE(harvest.has_probe);
  EXPECT_TRUE(harvest.has_probe_azimuth);
  EXPECT_DOUBLE_EQ(harvest.probe_azimuth_deg, 0.0);
  EXPECT_EQ(harvest.probe_sample_count, 2000000);
  ASSERT_FALSE(harvest.probe_samples.empty());
  long long total_k = 0;
  double max_k_eff = 0.0;
  for (const auto& sample : harvest.probe_samples) {
    total_k += sample.k;
    max_k_eff = std::max(max_k_eff, sample.k_eff);
  }
  EXPECT_GT(total_k, 0);
  EXPECT_GT(max_k_eff, 0.0);

  nlohmann::json legacy = nlohmann::json::parse(RandomSurvey());
  legacy["probes"][0]["spec"].erase("azimuth_deg");
  legacy["generator"]["lumice"] = "4.7.4-dev";
  rp::WarmCandidate older_candidate;
  ASSERT_TRUE(rp::DecodeWarmCandidate(legacy.dump(), &older_candidate).Ok());
  ASSERT_TRUE(rp::ValidateWarmCandidate(config, selection, older_candidate, &admitted).Ok());
  const auto& older = admitted->Facts();
  EXPECT_TRUE(older.has_probe_azimuth);
  EXPECT_DOUBLE_EQ(older.probe_azimuth_deg, 0.0);

  legacy["generator"]["lumice"] = "unknown-producer";
  rp::WarmCandidate unknown_candidate;
  ASSERT_TRUE(rp::DecodeWarmCandidate(legacy.dump(), &unknown_candidate).Ok());
  ASSERT_TRUE(rp::ValidateWarmCandidate(config, selection, unknown_candidate, &admitted).Ok());
  const auto& unknown = admitted->Facts();
  EXPECT_FALSE(unknown.has_probe_azimuth);
}

// The warm path's first gate: an id that is not in the config used to reach the fingerprint's
// FatalAbort before any existence check (the warm gates compare the document's echo, never the
// id against the config) — the refusal must keep the engine's unknown-crystal semantics.
TEST(SinglePathCapi, UnknownCrystalIdWithAWarmTextIsRefusedNotAborted) {
  const ScenePtr scene = MakeScene();
  Req q({ 3, 5 }, { 2 });
  q.c.crystal_id = 999;
  q.warm = "{}";  // any warm text: the existence gate fires before the text is parsed
  q.Bind();
  const Outcome o = Analyse(scene.get(), q);
  EXPECT_NE(o.code, LUMICE_OK);
  ASSERT_NE(o.error.find("no crystal entry with id 999"), std::string::npos) << o.error;
}

// ---- the local-class answer face ------------------------------------------------------------

// The Parry row scene: the canonical axis (zenith gauss 90±1, azimuth uniform, roll gauss 0±1),
// sun at azimuth 0 — the class partition the discussions pinned.
constexpr const char* kParryScene = R"({
  "crystal": [ { "id": 1, "type": "prism", "shape": { "height": 1.2 },
    "axis": { "zenith": { "type": "gauss", "mean": 90, "std": 1 },
              "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
              "roll": { "type": "gauss", "mean": 0, "std": 1 } } } ],
  "filter": [],
  "scene": {
    "light_source": { "type": "sun", "altitude": 20.0, "azimuth": 0.0, "spectrum": "D65" },
    "ray_num": 1000,
    "max_hits": 7,
    "scattering": [ { "prob": 0.0, "entries": [ { "crystal": 1, "proportion": 1 } ] } ]
  },
  "render": []
})";

TEST(LocalClassCApi, ParryRowAtMinus52HasTheTwoHalfTurnClasses) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_LocalClassRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;  // P | B | D: the analysis row's full bit set
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  LUMICE_LocalClass* result = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, nullptr, 0), LUMICE_OK);
  ASSERT_NE(result, nullptr);
  LUMICE_LocalClassInfo info{};
  info.struct_size = sizeof(info);
  ASSERT_EQ(LUMICE_LocalClassGetInfo(result, &info), LUMICE_PATH_READ_OK);
  ASSERT_EQ(info.class_count, 2);
  LUMICE_LocalClassDetail detail{};
  detail.struct_size = sizeof(detail);
  ASSERT_EQ(LUMICE_LocalClassGetClass(result, 0, &detail), LUMICE_PATH_READ_OK);
  EXPECT_EQ(detail.representative_face_count, 2);
  EXPECT_EQ(detail.representative_faces[0], 4);
  EXPECT_EQ(detail.representative_faces[1], 1);
  ASSERT_EQ(detail.member_count, 2);
  int total = 0;
  for (int i = 0; i < detail.member_count; ++i) {
    total += detail.member_face_counts[i];
  }
  EXPECT_EQ(total, detail.member_faces_total);
  EXPECT_EQ(total, 4);  // 4-1 and its H_0 sibling 8-2
  ASSERT_EQ(LUMICE_LocalClassGetClass(result, 1, &detail), LUMICE_PATH_READ_OK);
  EXPECT_EQ(detail.representative_faces[0], 4);
  EXPECT_EQ(detail.representative_faces[1], 2);  // the lit pair's representative 4-2
  ASSERT_EQ(detail.member_count, 2);
  EXPECT_EQ(detail.member_faces_total, 4);  // 4-2 and 8-1
  EXPECT_EQ(LUMICE_LocalClassGetClass(result, 2, &detail), LUMICE_PATH_READ_INVALID_INDEX);
  LUMICE_LocalClassDetail tiny{};
  tiny.struct_size = sizeof(tiny) - 1;
  EXPECT_EQ(LUMICE_LocalClassGetClass(result, 0, &tiny), LUMICE_PATH_READ_INVALID_SIZE);
  LUMICE_LocalClassDestroy(result);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(LocalClassCApi, NullArgumentsAndUnknownCrystalAreRejected) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_LocalClassRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  LUMICE_LocalClass* result = nullptr;
  char err[256];
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(nullptr, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, nullptr, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_NULL_ARG);
  request.crystal_id = 99;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  request.crystal_id = 1;
  request.struct_size = sizeof(request) - 1;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(result, nullptr);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(LocalClassCApi, IllegalCallerInputIsRefusedNotFatal) {
  // The element algebra answers illegal face numbers with an unrecoverable invariant, so the C
  // entry must refuse them BEFORE the algebra: a hostile face sequence once aborted the host
  // (SIGABRT through the boundary, uncatchable). The bit set is checked at full width before
  // the uint8 narrowing, and the sky point against the coordinate contract.
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_LocalClassRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  request.representative_face_count = 2;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  LUMICE_LocalClass* result = nullptr;
  char err[256];

  static const int illegal_faces[2] = { 9, 1 };
  request.representative_faces = illegal_faces;
  request.symmetry_bits = 7;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE)
      << err;
  EXPECT_NE(std::string(err).find("legal face"), std::string::npos);
  EXPECT_EQ(result, nullptr);

  static const int legal_faces[2] = { 4, 1 };
  request.representative_faces = legal_faces;
  request.symmetry_bits = 256;  // the narrowing trap: 256 must not become 0
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE)
      << err;
  EXPECT_NE(std::string(err).find("P|B|D mask"), std::string::npos);

  request.symmetry_bits = 7;
  request.target_azimuth_deg = std::nan("");
  EXPECT_EQ(LUMICE_PathWorkspaceQueryLocalClasses(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE)
      << err;
  EXPECT_NE(std::string(err).find("finite"), std::string::npos);
  EXPECT_EQ(result, nullptr);
  LUMICE_PathWorkspaceDestroy(workspace);
}

// ---- the interpretive-point answer face (v4.65) ----------------------------------------------

TEST(InterpretivePointCApi, ParryMinus52AnswersClassesSelectionAndTheMembersOwnPayload) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_InterpretivePointRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  request.sample_count = 100000;
  request.sun_grid_lat_count = 0;
  LUMICE_PathQueryOptions options{};
  options.struct_size = sizeof(options);
  options.include_context = 0;  // these tests read the pose facts, not the survey context leg
  LUMICE_InterpretivePoint* result = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, &options, &result, nullptr, 0), LUMICE_OK);
  ASSERT_NE(result, nullptr);

  // The selection: the lit pair's class wins; the shown member is 4-2, not auto-fixed.
  LUMICE_InterpretivePointSelection selection{};
  selection.struct_size = sizeof(selection);
  ASSERT_EQ(LUMICE_InterpretivePointGetSelection(result, &selection), LUMICE_PATH_READ_OK);
  EXPECT_EQ(selection.selected_class, 1);
  EXPECT_GE(selection.selected_member, 0);  // the faces below name the member, not the index
  ASSERT_EQ(selection.member_face_count, 2);
  EXPECT_EQ(selection.member_faces[0], 4);
  EXPECT_EQ(selection.member_faces[1], 2);
  EXPECT_EQ(selection.member_fixed, 0);

  // The class facts ride the existing readers on the borrowed handle.
  const LUMICE_LocalClass* classes = nullptr;
  ASSERT_EQ(LUMICE_InterpretivePointGetClasses(result, &classes), LUMICE_PATH_READ_OK);
  ASSERT_NE(classes, nullptr);
  LUMICE_LocalClassInfo info{};
  info.struct_size = sizeof(info);
  ASSERT_EQ(LUMICE_LocalClassGetInfo(classes, &info), LUMICE_PATH_READ_OK);
  EXPECT_EQ(info.class_count, 2);

  // The payload rides the point face's own readers: the interpretive pose exists with a finite
  // log density (the linear weight positivity is the typed chain test's assertion).
  const LUMICE_SinglePathResult* point = nullptr;
  ASSERT_EQ(LUMICE_InterpretivePointGetPoint(result, &point), LUMICE_PATH_READ_OK);
  ASSERT_NE(point, nullptr);
  LUMICE_PathPointInterpretive interpretive{};
  interpretive.struct_size = sizeof(interpretive);
  ASSERT_EQ(LUMICE_PathPointGetInterpretivePose(point, &interpretive), LUMICE_PATH_READ_OK);
  ASSERT_EQ(interpretive.available, 1);
  EXPECT_TRUE(std::isfinite(interpretive.log_density));

  LUMICE_InterpretivePointSelection tiny{};
  tiny.struct_size = sizeof(tiny) - 1;
  EXPECT_EQ(LUMICE_InterpretivePointGetSelection(result, &tiny), LUMICE_PATH_READ_INVALID_SIZE);
  LUMICE_InterpretivePointDestroy(result);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(InterpretivePointCApi, FixedMemberIsEvaluatedVerbatimAndForeignMembersAreRefused) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_InterpretivePointRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  request.sample_count = 100000;
  request.sun_grid_lat_count = 0;
  static const int dark[2] = { 4, 1 };
  request.fixed_member_faces = dark;
  request.fixed_member_face_count = 2;
  LUMICE_PathQueryOptions options{};
  options.struct_size = sizeof(options);
  options.include_context = 0;
  LUMICE_InterpretivePoint* result = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, &options, &result, nullptr, 0), LUMICE_OK);
  ASSERT_NE(result, nullptr);
  LUMICE_InterpretivePointSelection selection{};
  selection.struct_size = sizeof(selection);
  ASSERT_EQ(LUMICE_InterpretivePointGetSelection(result, &selection), LUMICE_PATH_READ_OK);
  EXPECT_EQ(selection.member_fixed, 1);
  EXPECT_EQ(selection.selected_class, 0);
  ASSERT_EQ(selection.member_face_count, 2);
  EXPECT_EQ(selection.member_faces[0], 4);
  EXPECT_EQ(selection.member_faces[1], 1);  // the fixed member itself, never swapped
  LUMICE_InterpretivePointDestroy(result);

  // A member outside the row is a refusal, not a silent substitution.
  static const int foreign[2] = { 3, 5 };
  request.fixed_member_faces = foreign;
  result = nullptr;
  char err[256];
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_NE(std::string(err).find("not a member of this row"), std::string::npos) << err;
  EXPECT_EQ(result, nullptr);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(InterpretivePointCApi, NoWinnerKeepsSelectionAndPayloadIdentityTogether) {
  // The honest not-found: the anchor payload's member identity must be the one the selection
  // spells — the reviewer's splice repro (selected -1, selection faces the first class's
  // representative, payload a later candidate's) is the contract this pins.
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_InterpretivePointRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;
  request.target_altitude_deg = -80.0;
  request.target_azimuth_deg = 25.0;
  request.sample_count = 20000;
  request.sun_grid_lat_count = 0;
  LUMICE_PathQueryOptions options{};
  options.struct_size = sizeof(options);
  options.include_context = 0;
  LUMICE_InterpretivePoint* result = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, &options, &result, nullptr, 0), LUMICE_OK);
  ASSERT_NE(result, nullptr);
  LUMICE_InterpretivePointSelection selection{};
  selection.struct_size = sizeof(selection);
  ASSERT_EQ(LUMICE_InterpretivePointGetSelection(result, &selection), LUMICE_PATH_READ_OK);
  EXPECT_EQ(selection.selected_class, -1);
  EXPECT_EQ(selection.search_outcome, LUMICE_PATH_OUTCOME_COMPLETED);
  const LUMICE_LocalClass* classes = nullptr;
  ASSERT_EQ(LUMICE_InterpretivePointGetClasses(result, &classes), LUMICE_PATH_READ_OK);
  LUMICE_LocalClassDetail detail{};
  detail.struct_size = sizeof(detail);
  ASSERT_EQ(LUMICE_LocalClassGetClass(classes, 0, &detail), LUMICE_PATH_READ_OK);
  // The selection's member faces ARE the first class's representative — and the point
  // payload's own meta.faces say the same member (the JSON is the payload's identity read).
  ASSERT_EQ(selection.member_face_count, detail.representative_face_count);
  for (int i = 0; i < selection.member_face_count; ++i) {
    EXPECT_EQ(selection.member_faces[i], detail.representative_faces[i]);
  }
  const LUMICE_SinglePathResult* point = nullptr;
  ASSERT_EQ(LUMICE_InterpretivePointGetPoint(result, &point), LUMICE_PATH_READ_OK);
  size_t len = 0;
  ASSERT_EQ(LUMICE_SinglePathResultToJson(point, nullptr, 0, &len), LUMICE_OK);
  std::string json(len, '\0');
  size_t written = 0;
  ASSERT_EQ(LUMICE_SinglePathResultToJson(point, json.data(), json.size(), &written), LUMICE_OK);
  json.resize(written);
  // meta.faces inside the payload names the anchor member: {4,1}.
  EXPECT_NE(json.find("\"faces\":[4,1]"), std::string::npos) << json.substr(0, 400);
  LUMICE_InterpretivePointDestroy(result);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(InterpretivePointCApi, FixedMemberCarriesTheRatioReferenceReadableThroughTheExistingReaders) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_InterpretivePointRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.representative_face_count = 2;
  request.symmetry_bits = 7;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  request.sample_count = 100000;
  request.sun_grid_lat_count = 0;
  static const int reference[2] = { 4, 2 };
  request.ratio_reference_faces = reference;
  request.ratio_reference_face_count = 2;
  static const int dark[2] = { 4, 1 };
  request.fixed_member_faces = dark;
  request.fixed_member_face_count = 2;
  LUMICE_PathQueryOptions options{};
  options.struct_size = sizeof(options);
  options.include_context = 0;
  LUMICE_InterpretivePoint* result = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, &options, &result, nullptr, 0), LUMICE_OK);
  ASSERT_NE(result, nullptr);
  const LUMICE_SinglePathResult* point = nullptr;
  ASSERT_EQ(LUMICE_InterpretivePointGetPoint(result, &point), LUMICE_PATH_READ_OK);
  // The reference identity freezes with the result (the v4.64 reader) and the verified
  // samples carry finite transported reads — AC4's ratio facts inside the one query.
  LUMICE_PathRatioReference ratio_ref{};
  ratio_ref.struct_size = sizeof(ratio_ref);
  ASSERT_EQ(LUMICE_PathPointGetRatioReference(point, &ratio_ref), LUMICE_PATH_READ_OK);
  ASSERT_EQ(ratio_ref.face_count, 2);
  EXPECT_EQ(ratio_ref.faces[0], 4);
  EXPECT_EQ(ratio_ref.faces[1], 2);
  LUMICE_PathPointInterpretive interpretive{};
  interpretive.struct_size = sizeof(interpretive);
  ASSERT_EQ(LUMICE_PathPointGetInterpretivePose(point, &interpretive), LUMICE_PATH_READ_OK);
  LUMICE_PathPointDensity density{};
  density.struct_size = sizeof(density);
  ASSERT_EQ(LUMICE_PathPointGetSampleDensity(point, interpretive.component_index, interpretive.point_index, &density),
            LUMICE_PATH_READ_OK);
  EXPECT_TRUE(std::isfinite(density.ref_log_density));
  EXPECT_TRUE(std::isfinite(density.log_ratio));
  LUMICE_InterpretivePointDestroy(result);
  LUMICE_PathWorkspaceDestroy(workspace);
}

TEST(InterpretivePointCApi, HostileInputIsRefusedBeforeTheAlgebra) {
  const ScenePtr scene = MakeScene(kParryScene);
  LUMICE_PathWorkspace* workspace = nullptr;
  ASSERT_EQ(LUMICE_PathWorkspaceCreate(scene.get(), &workspace, nullptr, 0), LUMICE_OK);
  LUMICE_InterpretivePointRequest request{};
  request.struct_size = sizeof(request);
  request.crystal_id = 1;
  request.representative_face_count = 2;
  request.target_altitude_deg = 36.0;
  request.target_azimuth_deg = -52.0;
  LUMICE_InterpretivePoint* result = nullptr;
  char err[256];

  static const int faces[2] = { 4, 1 };
  request.representative_faces = faces;
  request.symmetry_bits = 7;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(nullptr, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, nullptr, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_NULL_ARG);
  request.struct_size = sizeof(request) - 1;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  request.struct_size = sizeof(request);
  request.symmetry_bits = 256;  // full-width check before the narrowing cast
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  request.symmetry_bits = 7;
  static const int illegal[2] = { 9, 1 };
  request.representative_faces = illegal;
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_NE(std::string(err).find("legal face"), std::string::npos) << err;
  request.representative_faces = faces;
  request.target_azimuth_deg = std::nan("");
  EXPECT_EQ(LUMICE_PathWorkspaceQueryInterpretivePoint(workspace, &request, nullptr, &result, err, sizeof(err)),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_NE(std::string(err).find("finite"), std::string::npos) << err;
  EXPECT_EQ(result, nullptr);
  LUMICE_PathWorkspaceDestroy(workspace);
}

}  // namespace
