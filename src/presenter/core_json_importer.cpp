#include "presenter/core_json_importer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "include/lumice_scene.h"
#include "presenter/axis_presets.hpp"
#include "presenter/client_logger.hpp"
#include "presenter/color_class_presenter.hpp"
#include "presenter/document_json.hpp"
#include "presenter/document_semantics.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/project_codec.hpp"
#include "util/lens_focal.hpp"
#include "util/lens_fov_default.hpp"
#include "util/path_utils.hpp"
namespace lumice::gui {
using json = nlohmann::json;
// ========== Core JSON Deserialization (for JSON import) ==========
// Handles Core config JSON format: root has "crystal"/"filter"/"scene"/"render" keys.
// Crystal/filter are referenced by ID in scene.scattering entries; this function converts
// the ID references into the copy-model (EntryCard/Layer) by looking up each scatter entry's
// crystal/filter ID in the parsed maps.
// NOTE: This is NOT the .lmc GUI state format — see DeserializeSceneDocumentJson for that.

// Parse a core-JSON EE simple-filter entry's length fields into the GUI's
// (length_mode, min_len, max_len) triple. Shared by the simple-filter parse
// branch in DeserializeFromJson and by TryReconstructComplexFilter so both
// paths use the identical mapping of (has_min, has_max) → length_mode.
static void DecodeEELengthFromJson(const json& jf, int& length_mode, int& min_len_out, int& max_len_out) {
  const bool has_min = jf.contains("min_len") && !jf.at("min_len").is_null();
  const bool has_max = jf.contains("max_len") && !jf.at("max_len").is_null();
  const int min_v = has_min ? std::max(jf.at("min_len").get<int>(), 1) : 1;
  const int max_v = has_max ? std::max(jf.at("max_len").get<int>(), 1) : 1;
  if (!has_min && !has_max) {
    length_mode = 0;
  } else if (has_max && (min_v == max_v) && has_min) {
    length_mode = 1;  // strict
  } else if (has_max && !has_min) {
    length_mode = 2;  // upper bound only
  } else if (has_min && !has_max) {
    GUI_LOG_WARNING("[FileIO] entry_exit filter with min_len={} but no max_len; mapping to range mode with max={}",
                    min_v, kEELenAbsoluteMax);
    length_mode = 3;
  } else {
    length_mode = 3;
  }
  min_len_out = min_v;
  if (has_max) {
    max_len_out = max_v;
  } else if (has_min) {
    max_len_out = kEELenAbsoluteMax;
  } else {
    max_len_out = min_v;
  }
}

// Decode a core-JSON EE "entry"/"exit" face field into the GUI's text form.
// Wildcard is encoded by field-absence (the core emitter omits entry/exit when the
// LUMICE_FilterParam field is negative) — so absent/null → empty text. A defensive negative
// (legacy/hand-written explicit sentinel) is also treated as wildcard; any
// non-negative integer (including face 0) is a real face → its decimal text.
// Shared by the simple-filter parse branch and TryReconstructComplexFilter so
// both paths decode faces identically.
static std::string DecodeEEFaceFromJson(const json& jf, const char* key) {
  if (!jf.contains(key) || jf.at(key).is_null()) {
    return std::string{};
  }
  const int v = jf.at(key).get<int>();
  return (v < 0) ? std::string{} : std::to_string(v);
}

static bool ReadColorPredicate(const json& jr, ColorClassRefConfig& ref) {
  const auto sym = jr.value("symmetry", std::string{});
  ref.sym_p = sym.find('P') != std::string::npos;
  ref.sym_b = sym.find('B') != std::string::npos;
  ref.sym_d = sym.find('D') != std::string::npos;
  const auto type = jr.value("type", std::string("none"));
  if (type == "raypath") {
    for (const auto& face : jr.at("raypath")) {
      if (!ref.predicate_text.empty())
        ref.predicate_text += kRaypathSepStr;
      ref.predicate_text += std::to_string(face.get<int>());
    }
  } else if (type == "entry_exit") {
    EntryExitParams p;
    p.entry_text = DecodeEEFaceFromJson(jr, "entry");
    p.exit_text = DecodeEEFaceFromJson(jr, "exit");
    DecodeEELengthFromJson(jr, p.length_mode, p.min_len, p.max_len);
    ref.predicate_text = ColorFactorText(p);
  } else if (type != "none") {
    return false;
  }
  ref.match_all = ref.predicate_text.empty();
  return true;
}

bool ReadExclusiveColors(SceneDocument& state, const json& colors) {
  // Project files also use this reader; validate the color vocabulary through Core.
  const json probe = { { "crystal", json::array() },
                       { "filter", json::array() },
                       { "render", json::array() },
                       { "scene",
                         { { "ray_num", 1 },
                           { "max_hits", 8 },
                           { "scattering", json::array() },
                           { "light_source", { { "type", "sun" }, { "altitude", 0 }, { "spectrum", "D65" } } } } },
                       { "raypath_color", colors } };
  LUMICE_Scene* parsed = nullptr;
  LUMICE_SceneDiagnostic diagnostic{};
  if (LUMICE_SceneFromJsonWithDiagnostic(probe.dump().c_str(), &parsed, &diagnostic) != LUMICE_OK)
    return false;
  const ScenePtr checked(parsed);
  state.exclusive_colors = true;
  state.natural_visible = colors.value("natural", true);
  const auto mode = colors.value("mode", std::string("painter"));
  state.raypath_color_mode = mode == "dominant" ? kDocumentColorDominant :
                             mode == "additive" ? kDocumentColorAdditive :
                                                  kDocumentColorPainter;
  state.raypath_color.clear();
  std::set<uint32_t> ids;
  for (const auto& item : colors.at("classes")) {
    ColorClassConfig cls;
    cls.created = item.at("created").get<uint32_t>();
    if (!cls.created || !ids.insert(cls.created).second)
      return false;
    cls.population = item.value("population", uint32_t{});
    cls.z_order = static_cast<int>(state.raypath_color.size());
    cls.visible = item.value("visible", true);
    cls.solo = item.value("solo", false);
    for (int i = 0; i < 3; ++i)
      cls.color[i] = item.at("color").at(i).get<float>();
    if (!cls.IsPopulationBase()) {
      const auto combine = item.value("combine", std::string("any"));
      if (combine != "dnf" && combine != "all" && combine != "any")
        return false;
      cls.combine = combine == "dnf" ? kDocumentCombineDnf :
                    combine == "all" ? kDocumentCombineAll :
                                       kDocumentCombineAny;
      for (const auto& atom : item.at("match")) {
        auto ref = NewPopulationCondition(atom.at("population").get<uint32_t>(), {});
        ref.term = atom.value("term", uint32_t{});
        if (cls.IsDnf() != (ref.term != 0))
          return false;
        if (!ReadColorPredicate(atom, ref) || (ref.match_all && atom.value("type", std::string{}) == "raypath") ||
            (!ref.match_all && !ValidateColorCondition(ref.predicate_text).empty()))
          return false;
        cls.match.push_back(std::move(ref));
      }
    }
    state.raypath_color.push_back(std::move(cls));
  }
  return true;
}

// What core makes of a simple filter object's (`type`, `raypath`) pair.
//
// Stated once because two independent decoders below need the answer — DeserializeFromJson's
// Pass 2a, for a filter a scattering entry references directly, and TryReconstructComplexFilter,
// for one reachable only as a composition term. Each used to answer for itself, and they drifted
// apart on exactly this pair; a shape one of them called a wildcard the other called malformed.
// A single reading is the point of this function, not a convenience.
//
// The readings are core's, not this file's (config/filter_config.cpp from_json,
// core/filter_spec.cpp):
//
//   no `type` key            NoneFilterParam. Deliberate, and core says why where it does it:
//                            a Design-2 colour ref's only required wire fields are {layer,
//                            crystal}. NoneSpec::Match returns true -> every ray.
//   "type": "none"           NoneFilterParam again — core's own first-class spelling for it.
//   "type": "raypath", [..]  A raypath orbit compared against each ray's recorded path.
//   "type": "raypath", []    An orbit whose canonical sequence has length zero.
//                            RaypathOrbit::Contains rejects on the length compare before it reads
//                            a byte, and no real ray has length zero -> NO ray. Measured, not
//                            inferred: 200k rays through this shape render an all-black frame.
//   "type": "raypath", none  Malformed. `j.at("raypath")` throws in core's reader and the C API
//                            returns LUMICE_ERR_MISSING_FIELD, so core refuses the whole document
//                            and there is no core reading to mirror. Kept apart from the empty
//                            array above rather than folded into it, because they are not the
//                            same fact: one is a filter core runs and this editor cannot write,
//                            the other is a file core will not open at all.
enum class CoreRaypathForm {
  kMatchAll,            // core passes every ray through this filter
  kRaypathSequence,     // a real face sequence; `text_out` holds it in the editor's spelling
  kMatchesNoRay,        // core passes NO ray through this filter
  kRaypathWithNoArray,  // malformed; core refuses the document, so the editor degrades on its own
  kOtherType,           // entry_exit / direction / crystal / complex — the caller's branches own it
};

// Fills `*text_out` with the '-'-joined face list for kRaypathSequence, and leaves it alone
// otherwise (the other forms have no face list to spell).
static CoreRaypathForm ClassifyCoreRaypathForm(const json& jf, const std::string& type_str, std::string* text_out) {
  if (type_str.empty() || type_str == "none") {
    return CoreRaypathForm::kMatchAll;
  }
  if (type_str != "raypath") {
    return CoreRaypathForm::kOtherType;
  }
  if (!jf.contains("raypath") || !jf["raypath"].is_array()) {
    return CoreRaypathForm::kRaypathWithNoArray;
  }
  const json& rp = jf["raypath"];
  if (rp.empty()) {
    return CoreRaypathForm::kMatchesNoRay;
  }
  std::string text;
  for (size_t i = 0; i < rp.size(); i++) {
    if (i > 0) {
      text += kRaypathSepStr;
    }
    text += std::to_string(rp[i].get<int>());
  }
  *text_out = std::move(text);
  return CoreRaypathForm::kRaypathSequence;
}

// Reverse of ExpandFilterToScene — reconstruct a GUI FilterConfig from a core
// "complex" filter. The sum-of-products model (SoP schema migration)
// makes the GUI able to express a general OR-of-(AND-of-terms): each composition
// product (clause) becomes one SummandText, and each term id in the product
// becomes one Factor (raypath / entry_exit). This GENERALIZES the earlier
// legacy importer shape, which could only reverse a pure OR-of-singleton-products of
// one uniform child type (true AND / mixed type / non-factorizable EE were
// loudly rejected). Those are now reconstructed directly.
//
// Rejection is now reserved for genuinely non-representable inputs (GUI `Factor`
// has only raypath / entry_exit arms):
//   - a term id whose child type is not raypath/entry_exit (e.g. direction/crystal)
//   - a term id that points to another complex filter (nested complex)
//   - a term id with no matching child in the pool (dangling reference)
//   - a malformed / empty composition or non-integer term id
// On rejection returns false with fail_reason for the caller's loud warning
// (legacy importer anti-silent-miscull contract preserved for the unsupported cases).
static bool TryReconstructComplexFilter(const json& jf, const std::map<int, json>& raw, FilterConfig& out,
                                        std::string& fail_reason) {
  const int complex_id = jf.value("id", 0);

  if (!jf.contains("composition") || !jf["composition"].is_array() || jf["composition"].empty()) {
    fail_reason = "complex filter id=" + std::to_string(complex_id) + ": composition missing/empty";
    return false;
  }

  FilterConfig f;
  f.name = jf.value("name", FilterConfig{}.name);
  const auto action_str = jf.value("action", FilterActionToString(FilterConfig{}.action));
  f.action = (action_str == "filter_out") ? 1 : 0;
  // Deliberately NOT FilterConfig{}.sym_* (all true). That struct default is the GUI-native
  // answer, for documents this editor wrote; this branch reads core's format, and core states its
  // own answer outright — `f.symmetry_ = FilterConfig::kSymNone;` before the contains() check, in
  // config/filter_config.cpp's from_json. An absent `symmetry` means NO symmetry to the engine
  // that owns this wire format, and mirroring that is the whole job here.
  const auto sym = jf.value("symmetry", std::string{});
  f.sym_p = (sym.find('P') != std::string::npos);
  f.sym_b = (sym.find('B') != std::string::npos);
  f.sym_d = (sym.find('D') != std::string::npos);

  SumOfProducts sop;
  for (const auto& raw_product : jf["composition"]) {  // product = clause = AND of term ids
    // The core wire form writes a SINGLE-term clause as a bare id and a multi-term clause as an
    // array of ids (core filter_config.cpp to_json / scene_config_to_json.cpp CompositionArrayToJson); both are
    // legal and mean the same thing. Normalize to the array form before walking terms. Until
    // 399.5 the GUI read back only its own emitter's output, which always wrote the array form,
    // so the bare form was silently unsupported — a config written by the CLI/core (or now by
    // the GUI's own export, which goes through the core encoder) failed to reconstruct.
    const json product = raw_product.is_array() ? raw_product : json::array({ raw_product });
    if (product.empty()) {
      fail_reason = "complex filter id=" + std::to_string(complex_id) + ": composition clause is not a non-empty array";
      return false;
    }
    std::vector<Factor> factors;
    factors.reserve(product.size());
    for (const auto& term : product) {
      if (!term.is_number_integer()) {
        fail_reason = "complex filter id=" + std::to_string(complex_id) + ": composition entry is not an integer id";
        return false;
      }
      const int cid = term.get<int>();
      auto it = raw.find(cid);
      if (it == raw.end()) {
        fail_reason =
            "complex filter id=" + std::to_string(complex_id) + ": child id=" + std::to_string(cid) + " not found";
        return false;
      }
      const json& cj = it->second;
      const std::string ctype = cj.value("type", std::string{});
      std::string rp_text;
      const CoreRaypathForm form = ClassifyCoreRaypathForm(cj, ctype, &rp_text);
      if (form == CoreRaypathForm::kMatchesNoRay) {
        // The editor has no factor that matches no ray, and the nearest factor it has — one whose
        // raypath text is empty — is this term's exact opposite. A term also cannot be dropped
        // from a clause without changing what the clause says, so the refusal is of the whole
        // composition, on the same loud route the unrepresentable child types take.
        //
        // The entry then commits with no filter, which on its own admits every ray. That is what
        // refusing costs, not a claim that the file meant match-all: the difference from the
        // silent rewrite this replaces is that the user is told which filter was dropped and why.
        fail_reason = "complex filter id=" + std::to_string(complex_id) + ": child id=" + std::to_string(cid) +
                      " has an explicitly empty \"raypath\" array, which matches no ray at all — the editor has no "
                      "way to write that, and its empty row means the opposite, so the filter was dropped rather "
                      "than rebuilt into its reverse";
        return false;
      }
      // A term core passes every ray through becomes a factor with empty text, which is the
      // editor's own match-all. It survives the expansion path on the other side of this file
      // because of the SHAPE built here rather than any flag: ExpandSopToClauses drops only rows
      // with NO factors (the blank summand row a user left empty), and this is a row holding one
      // factor whose text happens to be empty. Folding it into a factor-less row would delete the
      // wildcard the file asked for.
      //
      // `none` and a missing `type` are handled here rather than refused. Refusing them was not a
      // second opinion about what they mean — it was written when the file believed an empty
      // `raypath` array was core's wildcard, which left no room for core's actual two. It also no
      // longer round-trips: since match-all commits as `{"type": "none"}`, refusing `none` here
      // would mean the GUI cannot read back a composition it wrote itself.
      if (form == CoreRaypathForm::kMatchAll || form == CoreRaypathForm::kRaypathWithNoArray ||
          form == CoreRaypathForm::kRaypathSequence) {
        factors.emplace_back(RaypathParams{ rp_text });
      } else if (ctype == "entry_exit") {
        EntryExitParams p;
        p.entry_text = DecodeEEFaceFromJson(cj, "entry");
        p.exit_text = DecodeEEFaceFromJson(cj, "exit");
        DecodeEELengthFromJson(cj, p.length_mode, p.min_len, p.max_len);
        factors.emplace_back(std::move(p));
      } else if (ctype == "complex") {
        fail_reason = "complex filter id=" + std::to_string(complex_id) + ": child id=" + std::to_string(cid) +
                      " is itself a complex filter (nested complex not representable in GUI)";
        return false;
      } else {
        fail_reason = "complex filter id=" + std::to_string(complex_id) + ": child id=" + std::to_string(cid) +
                      " has unsupported type '" + ctype + "' (GUI factors are raypath / entry_exit only)";
        return false;
      }
    }
    // Canonical text is derived from the reconstructed factors; factors is the
    // parse cache carried alongside it.
    sop.push_back(SummandText{ FormatDocumentSummand(factors), std::move(factors) });
  }

  f.param = std::move(sop);
  out = f;
  return true;
}

// Report a core field the GUI deliberately does not have, and never will.
//
// This is a DIFFERENT statement from the "states no X; loaded as Y" notices elsewhere in this
// function, even though it travels the same channel. Those describe a value the GUI can hold that
// the document declined to state, so the editor picked one and now says so. This one describes a
// value the GUI has nowhere to put: `SunConfig` has no azimuth, `SceneDocument::RenderConfig` has no
// lens shift, `SimConfig` has no geometry clock. The asymmetry with the CLI is intentional and
// stays — the owner ruling is that the GUI and the CLI need not match feature for feature, and the
// sun sitting at azimuth 0 is a fixed property of the GUI's world, not a control someone forgot to
// add. See doc/gui/gui-state-governance.md 9.3.
//
// What the notice buys is therefore not a chance to recover the value — nothing downstream can —
// but the difference between a picture that is quietly not the one the document asked for, and a
// picture the user knows is not the one the document asked for. The wording says all three parts:
// what the file asked for, what the GUI does instead, and that the gap is by design rather than a
// failure to read the file.
static void WarnUnsupportedByDesign(const std::string& field, const std::string& doc_value,
                                    const std::string& gui_behavior) {
  const std::string msg =
      field + " is set to " + doc_value + ", which this editor has no control for and does not " +
      "carry: " + gui_behavior + ". That is deliberate — the command-line renderer keeps the " +
      "freedom this editor does not, so the two are not expected to match field for field. The " +
      "value was dropped; the source file is untouched. Use the original config with the CLI to keep this setting.";
  GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
  AppendDocumentLoadNotice(msg);
}

bool DeserializeFromJson(const std::string& json_str, SceneDocument& out_state) try {
  json root;
  try {
    root = json::parse(json_str);
  } catch (...) {
    return false;
  }

  SceneDocument state;
  // Physical JSON retains its no-attenuation default, independently of GUI new-scene seeds.
  state.lamp.extinction_per_km = 0;
  const bool is_lamp = root.contains("scene") && root["scene"].contains("light_source") &&
                       root["scene"]["light_source"].value("type", std::string{}) == "lamp";
  if (is_lamp && root.contains("filter")) {
    for (const auto& filter : root["filter"]) {
      const auto type = filter.value("type", std::string{});
      if (type != "none" && !type.empty() && type != "raypath" && type != "entry_exit" && type != "complex") {
        const std::string message =
            "Lamp import refused: " + type + " filter id=" + filter.value("id", json(0)).dump() +
            " is unsupported in this Lamp editor. Your current scene and source file are unchanged.";
        AppendDocumentLoadNotice(message);
        GUI_LOG_WARNING("[FileIO] {}", message);
        return false;
      }
    }
  }

  if (is_lamp) {
    // Validate the complete authored structure before editor fallbacks can replace a dangling
    // reference. Scene decoding does not apply the solver's orientation compatibility checks.
    auto structural = root;
    if (!structural["scene"].contains("max_hits")) {
      structural["scene"]["max_hits"] = SimConfig{}.max_hits;
    }
    // Match the GUI's physical-import default without replacing authored values.
    if (!structural["scene"]["light_source"].contains("extinction")) {
      structural["scene"]["light_source"]["extinction"] = state.lamp.extinction_per_km / 1000.0f;
    }
    LUMICE_Scene* parsed = nullptr;
    const auto error = LUMICE_SceneFromJson(structural.dump().c_str(), &parsed);
    const ScenePtr checked(parsed);
    if (error != LUMICE_OK) {
      AppendDocumentLoadNotice("Lamp import refused: invalid scene structure or references. Current scene unchanged.");
      return false;
    }
  }

  LUMICE_Scene* canonical = nullptr;
  LUMICE_SceneDiagnostic diagnostic{};
  if (root.contains("crystal") && root.contains("filter") && root.contains("render") && root.contains("scene") &&
      LUMICE_SceneFromJsonWithDiagnostic(root.dump().c_str(), &canonical, &diagnostic) == LUMICE_OK) {
    const ScenePtr owner(canonical);
    size_t size = 0;
    LUMICE_SceneToJson(canonical, nullptr, 0, &size);
    std::string text(size + 1, '\0');
    if (LUMICE_SceneToJson(canonical, text.data(), text.size(), nullptr) != LUMICE_OK)
      return false;
    // Preserve editor notices for explicitly authored grid/tint fields, rather than default fields.
    auto normalized = json::parse(text.c_str());
    for (size_t i = 0; i < normalized["render"].size(); ++i) {
      for (const char* key : { "grid", "ray_color", "lens_shift" }) {
        if (i >= root["render"].size() || !root["render"][i].contains(key))
          normalized["render"][i].erase(key);
      }
    }
    for (size_t i = 0; i < normalized["render"].size() && i < root["render"].size(); ++i) {
      const auto& authored = root["render"][i];
      if (authored.contains("lens") && !authored["lens"].contains("fov") && !authored["lens"].contains("f"))
        normalized["render"][i]["lens"].erase("fov");
    }
    // The canonical values drive projection; authored spellings only drive import notices.
    for (const auto& crystal : root["crystal"]) {
      if (crystal.value("type", std::string{}) != "pyramid" || !crystal.contains("shape"))
        continue;
      const auto& shape = crystal["shape"];
      for (bool upper : { true, false }) {
        const char* indices_key = DocumentIndicesKey(upper);
        const char* angle_key = DocumentWedgeKey(upper);
        if (shape.contains(angle_key) || !shape.contains(indices_key) || !shape[indices_key].is_array())
          continue;
        const auto& indices = shape[indices_key];
        int hkl[3]{};
        bool integers = true;
        for (size_t i = 0; i < std::min(indices.size(), size_t(3)); ++i) {
          if (!indices[i].is_number_integer()) {
            integers = false;
            break;
          }
          hkl[i] = indices[i].get<int>();
        }
        auto verdict = DocumentMillerState::kInvalid;
        float angle = 0;
        int invalid = -1;
        if (integers)
          ConvertDocumentMiller(hkl[0], hkl[1], hkl[2], static_cast<int>(indices.size()), &verdict, &angle, &invalid);
        if (verdict == DocumentMillerState::kValid || verdict == DocumentMillerState::kNoCone)
          continue;
        for (const auto& value : normalized["crystal"]) {
          if (value["id"] != crystal["id"])
            continue;
          char kept[32];
          std::snprintf(kept, sizeof(kept), "%.2f", static_cast<double>(value["shape"][angle_key].get<float>()));
          AppendDocumentLoadNotice(std::string("shape.") + indices_key + " states " + indices.dump() +
                                   ", which Core could not convert; keeping " + kept + " degrees.");
        }
      }
    }
    for (const auto& renderer : root["render"]) {
      if (renderer.contains("lens") && renderer["lens"].contains("type") && renderer["lens"]["type"].is_string())
        (void)LensTypeFromString(renderer["lens"]["type"].get<std::string>());
      if (renderer.contains("tone") && renderer["tone"].is_string())
        (void)ToneFromString(renderer["tone"].get<std::string>());
      if (renderer.contains("display_mode") && renderer["display_mode"].is_string())
        (void)DisplayModeFromString(renderer["display_mode"].get<std::string>());
    }
    if (!root["scene"].contains("ray_allocation"))
      normalized["scene"].erase("ray_allocation");
    root = std::move(normalized);
  }

  // Parse crystals and filters into temporary ID-indexed maps for scatter entry lookup
  std::map<int, CrystalConfig> crystal_map;
  if (root.contains("crystal") && root["crystal"].is_array()) {
    for (auto& jc : root["crystal"]) {
      ParseCrystalIntoMap(jc, crystal_map);
    }
  }

  std::map<int, FilterConfig> filter_map;
  // Two-pass filter parse: Pass 1 indexes every filter JSON by id so Pass 2b
  // can rebuild a `complex` filter even when its referenced children appear
  // later in the array (GUI-emitted JSON always orders children first, but
  // hand-authored JSON makes no such promise). Pass 2a then runs the
  // pre-existing simple-filter decode verbatim, and Pass 2b reverse-maps
  // degenerate complex filters via TryReconstructComplexFilter.
  std::map<int, json> raw_filter_json;
  if (root.contains("filter") && root["filter"].is_array()) {
    for (auto& jf : root["filter"]) {
      raw_filter_json[jf.value("id", 0)] = jf;
    }

    // Pass 2a: parse non-complex filters into filter_map. Iterating the
    // id-keyed map walks filters in ascending-id order rather than JSON-array
    // order; this is intentional and semantically equivalent here (filter_map
    // is keyed by unique id, no ordering dependency in downstream consumers).
    for (const auto& entry : raw_filter_json) {
      const int id = entry.first;
      const json& jf = entry.second;
      const auto type_str = jf.value("type", std::string{});
      if (type_str == "complex") {
        continue;
      }
      FilterConfig f;
      f.name = jf.value("name", FilterConfig{}.name);
      auto action_str = jf.value("action", std::string{ FilterActionToString(FilterConfig{}.action) });
      f.action = (action_str == "filter_out") ? 1 : 0;
      // Same rule as the complex-filter decode above, for the same reason: absent `symmetry` is
      // core's kSymNone, not FilterConfig{}'s all-true GUI-native default.
      auto sym = jf.value("symmetry", std::string{});
      f.sym_p = (sym.find('P') != std::string::npos);
      f.sym_b = (sym.find('B') != std::string::npos);
      f.sym_d = (sym.find('D') != std::string::npos);

      std::string rp_text;
      const CoreRaypathForm form = ClassifyCoreRaypathForm(jf, type_str, &rp_text);
      if (form == CoreRaypathForm::kMatchesNoRay) {
        // Refused rather than shown, for the reason spelled out at the same branch in
        // TryReconstructComplexFilter: the editor's empty row is this filter's opposite, so
        // accepting it would hand the simulator the reverse of what the file asked for. The entry
        // referencing this id finds nothing in filter_map below and commits with no filter — a
        // consequence of the refusal, not a claim that the file meant match-all.
        const std::string msg =
            "Filter id=" + std::to_string(id) +
            " has an explicitly empty \"raypath\" array, which matches no ray at all — the editor has no way to "
            "write that, and its empty row means the opposite, so the filter was dropped rather than shown as its "
            "reverse. Any entry using it now has no filter. Use the original config with the CLI to keep this rule.";
        GUI_LOG_WARNING("[FileIO] {}", msg);
        AppendDocumentLoadNotice(msg);
        continue;
      }
      if (form == CoreRaypathForm::kMatchAll || form == CoreRaypathForm::kRaypathWithNoArray) {
        // An empty raypath row is the editor's match-all, which is what core's `none` and its
        // absent `type` both mean. `none` reaching this branch is the point of it: it used to fall
        // to the unknown-type warning below, which called core's own first-class spelling unknown
        // and — before make_term learned to encode a blank row as `none` — committed it as the
        // filter that passes nothing.
        f.SetRaypath(RaypathParams{});
      } else if (form == CoreRaypathForm::kRaypathSequence) {
        f.SetRaypath(RaypathParams{ rp_text });
      } else if (type_str == "entry_exit") {
        // core JSON keeps int "entry" / "exit" — translate to GUI's text
        // representation. Absent or explicit-null fields are the wildcard
        // form (post-uplift schema) and map to an empty string. min_len /
        // max_len are decoded into the four GUI length-mode buckets via the
        // shared DecodeEELengthFromJson helper (reused by complex EE rebuild).
        EntryExitParams p;
        p.entry_text = DecodeEEFaceFromJson(jf, "entry");
        p.exit_text = DecodeEEFaceFromJson(jf, "exit");
        DecodeEELengthFromJson(jf, p.length_mode, p.min_len, p.max_len);
        f.SetEntryExit(p);
      } else {
        GUI_LOG_WARNING("[FileIO] Unknown filter type '{}' on core JSON import, defaulting to empty raypath", type_str);
        f.SetRaypath(RaypathParams{});
      }
      filter_map[id] = f;
    }

    // Pass 2b: reverse-map complex filters into GUI sum-of-products (each
    // composition clause → a SummandText, each term id → a Factor). Only
    // genuinely non-representable inputs (child type not raypath/entry_exit,
    // nested complex, dangling reference) are rejected with a loud warning so
    // the user notices the silent culling instead of a wrong image (legacy importer).
    for (const auto& entry : raw_filter_json) {
      const int id = entry.first;
      const json& jf = entry.second;
      if (jf.value("type", std::string{}) != "complex") {
        continue;
      }
      FilterConfig rebuilt;
      std::string fail_reason;
      if (TryReconstructComplexFilter(jf, raw_filter_json, rebuilt, fail_reason)) {
        filter_map[id] = rebuilt;
      } else {
        GUI_LOG_WARNING("[FileIO] {}", fail_reason);
        AppendDocumentLoadNotice(
            fail_reason +
            ". This filter was omitted. Rebuild a supported rule in the Filter tab, or use the original "
            "config with the CLI.");
      }
    }
  }

  if (is_lamp && filter_map.size() != raw_filter_json.size()) {
    AppendDocumentLoadNotice(
        "Lamp import refused: a filter cannot be represented without deleting its rule. Current scene unchanged.");
    return false;
  }
  // Scene
  if (root.contains("scene")) {
    auto& js = root["scene"];

    if (js.contains("light_source")) {
      auto& jl = js["light_source"];
      state.use_lamp = is_lamp;
      if (is_lamp) {
        if (jl.contains("diameter") || jl.contains("points")) {
          throw std::invalid_argument("Lamp has no diameter or solver points field");
        }
        auto& l = state.lamp;
        l.altitude = jl.at("altitude").get<float>();
        l.distance = jl.at("distance").get<float>();
        l.radius = jl.at("radius").get<float>();
        l.range = jl.at("range").get<float>();
        l.extinction_per_km = jl.value("extinction", 0.0f) * 1000.0f;
        l.has_z_min = jl.contains("z_min");
        l.has_z_max = jl.contains("z_max");
        if (l.has_z_min)
          l.z_min = jl.at("z_min").get<float>();
        if (l.has_z_max)
          l.z_max = jl.at("z_max").get<float>();
        l.beam_enabled = jl.contains("beam");
        if (l.beam_enabled) {
          const auto& b = jl.at("beam");
          l.beam_half_angle = b.at("half_angle").get<float>();
          l.beam_tilt = b.at("tilt").get<float>();
          l.beam_azimuth = b.at("azimuth").get<float>();
        }
      } else {
        state.sun.altitude = jl.value("altitude", SunConfig{}.altitude);
        state.sun.diameter = jl.value("diameter", LUMICE_DEFAULT_SUN_DIAMETER_DEG);
      }
      // Exact comparison, no epsilon: an absent key and a written `0` both parse to exactly 0.0f,
      // and any other literal the user typed is a value they meant. There is no rounding here to
      // absorb — the number is not computed, it is read.
      const float sun_azimuth = jl.value("azimuth", 0.0f);
      if (sun_azimuth != 0.0f && !is_lamp) {
        // The document's own literal rather than a re-rendered float: std::to_string would print a
        // written `30` back as "30.000000", which reads as a precision the file never claimed.
        WarnUnsupportedByDesign("scene.light_source.azimuth", jl["azimuth"].dump() + " degrees",
                                "the sun is always due north (azimuth 0) here, so the whole sky is turned back by "
                                "that angle relative to the document");
      }
      if (jl.contains("spectrum")) {
        const auto& sp = jl["spectrum"];
        if (sp.is_string()) {
          if (is_lamp) {
            const auto name = sp.get<std::string>();
            if (std::find(std::begin(kSpectrumNames), std::end(kSpectrumNames), name) == std::end(kSpectrumNames)) {
              AppendDocumentLoadNotice("Unknown spectrum preset: " + name);
              return false;
            }
          }
          ActiveSpectrum(state).spectrum_index = SpectrumFromString(sp.get<std::string>());
          ActiveSpectrum(state).custom_spectrum.clear();
        } else if (sp.is_array()) {
          // Prior bug: silently dropped discrete arrays (no fallback log). Now imported into
          // ActiveSpectrum(state).custom_spectrum with the sentinel index.
          ActiveSpectrum(state).custom_spectrum = ParseWlWeightArray(sp);
          if (is_lamp && (sp.empty() || sp.size() != ActiveSpectrum(state).custom_spectrum.size() ||
                          sp.size() > kSpectrumHardMax)) {
            throw std::invalid_argument("Lamp spectrum must be a nonempty, representable wavelength/weight list");
          }
          ActiveSpectrum(state).spectrum_index =
              ActiveSpectrum(state).custom_spectrum.empty() ? 2 /* D65 */ : kCustomSpectrumIndex;
        } else if (is_lamp) {
          throw std::invalid_argument("Lamp spectrum must be a preset or wavelength/weight list");
        }
      } else {
        if (is_lamp)
          throw std::invalid_argument("Lamp source requires a spectrum");
        // `spectrum` discriminates how the rest of this reads (a string names a built-in, an array
        // is a discrete custom one), and no spectrum is the neutral one — D65 is a specific choice.
        // light_source is a singleton, so there is no unit to drop and nothing downstream to fall
        // back to: what changes here is that the choice is stated instead of made in silence.
        // state.sun already holds SunConfig{}'s default from the `state = SceneDocument{}` above.
        const std::string msg = std::string("scene.light_source states no \"spectrum\"; loaded as ") +
                                kSpectrumNames[SunConfig{}.spectrum_index] +
                                " (core rejects this document outright, since it requires it).";
        GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
        AppendDocumentLoadNotice(msg + " Set the intended spectrum in the source config or Sun panel.");
      }
    }

    if (js.contains("ray_num")) {
      if (js["ray_num"].is_string() && js["ray_num"].get<std::string>() == "infinite") {
        state.sim.infinite = true;
      } else if (js["ray_num"].is_number()) {
        state.sim.ray_num_millions = static_cast<float>(js["ray_num"].get<size_t>()) / 1e6;
      }
    }
    state.sim.max_hits = js.value("max_hits", SimConfig{}.max_hits);
    // The key has a home in the document now (SimConfig::ray_allocation_adaptive), so it is read,
    // not WarnUnsupportedByDesign'd. Absent → the GUI document default (SimConfig's factory value),
    // which is deliberately not core's proportional default: see the field's comment.
    if (js.contains("ray_allocation") && js["ray_allocation"].is_string()) {
      state.sim.ray_allocation_adaptive = RayAllocationFromJsonName(js["ray_allocation"].get<std::string>());
    } else {
      state.sim.ray_allocation_adaptive = SimConfig{}.ray_allocation_adaptive;
    }

    // 0 is core's own "pool disabled", which is what BuildScene commits unconditionally, so only a
    // request for a pool is worth a word.
    const int geom_clock = js.value("geom_clock", 0);
    if (geom_clock != 0) {
      WarnUnsupportedByDesign("scene.geom_clock", std::to_string(geom_clock),
                              "the shape pool stays disabled, so every ray is traced against a freshly sampled "
                              "crystal rather than one of a fixed pool");
    }

    // Convert ID-referenced scattering to copy-model layers.
    if (js.contains("scattering") && js["scattering"].is_array()) {
      const auto& jscattering = js["scattering"];

      // Import to ID-pool: dedupe by source JSON ids, so two entries with the
      // same crystal/filter reference share one pool slot (identity).
      std::map<int, int> crystal_id_to_pool;
      std::map<int, int> filter_id_to_pool;
      for (size_t layer_idx = 0; layer_idx < jscattering.size(); layer_idx++) {
        const auto& jlayer = jscattering[layer_idx];
        Layer layer;
        // `prob` is required by core, which rejects a config that omits it. The GUI is an editor,
        // not the engine, so it loads such a file anyway — but at core's own historical value
        // (0.0f, also Layer{}.probability), never at a value core never used. The user is told,
        // because a silently substituted probability is a physics change they did not ask for.
        // The same load-notice accumulator also carries texture and filter limitations.
        if (jlayer.contains("prob")) {
          layer.probability = jlayer.at("prob").get<float>();
        } else {
          layer.probability = 0.0f;
          const std::string msg = "Scattering layer " + std::to_string(layer_idx) +
                                  " is missing \"prob\"; loaded as 0 (the value core used before the "
                                  "field became required).";
          GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
          AppendDocumentLoadNotice(msg +
                                   " Set the intended scattering probability in the source config or layer editor.");
        }
        if (jlayer.contains("entries") && jlayer["entries"].is_array()) {
          const auto& jentries = jlayer["entries"];
          for (const auto& je : jentries) {
            EntryCard entry;
            int crystal_id_flat = je.value("crystal", -1);
            if (crystal_map.count(crystal_id_flat)) {
              auto it = crystal_id_to_pool.find(crystal_id_flat);
              if (it == crystal_id_to_pool.end()) {
                entry.crystal_id = state.crystals.NextKey();
                state.crystals.push_back(crystal_map[crystal_id_flat]);
                crystal_id_to_pool.emplace(crystal_id_flat, entry.crystal_id);
              } else {
                entry.crystal_id = it->second;
              }
            } else {
              // Unknown crystal reference — fall back to a fresh default pool
              // slot so entry.crystal_id stays valid (avoid OOB on render).
              entry.crystal_id = state.crystals.NextKey();
              state.crystals.emplace_back();
            }
            // Core seeds this field explicitly when it parses its own format —
            // `ScatteringSetting setting{ ..., 100.0f }` in config_manager.cpp's
            // ParseScatteringInfo — so 100.0f is what an absent `proportion` means to the engine
            // that owns the wire format, and EntryCard{} agrees. The literal here used to be 1.0f,
            // which read an absent share as ~1% of a sibling's on a 0-100 scale.
            entry.proportion = je.value("proportion", EntryCard{}.proportion);
            int filter_id = je.value("filter", -1);
            if (filter_id >= 0 && filter_map.count(filter_id)) {
              auto it = filter_id_to_pool.find(filter_id);
              if (it == filter_id_to_pool.end()) {
                int pool_id = state.filters.NextKey();
                state.filters.push_back(filter_map[filter_id]);
                filter_id_to_pool.emplace(filter_id, pool_id);
                entry.filter_id = pool_id;
              } else {
                entry.filter_id = it->second;
              }
            }
            layer.entries.push_back(entry);
          }
        }
        state.layers.push_back(layer);
      }

      // Raypath color Step 4: parse top-level raypath_color into state. Placed inside the
      // scattering block so crystal_id_to_pool (built above) is still in scope — GUI ref uses
      // pool ids (indices into state.crystals), not JSON crystal ids. Accepts both wire
      // shapes core RaypathColorConfig::from_json accepts: bare array (dominant-only) or
      // object {"mode": ..., "classes": [...]}. z_order defaults to physical index i (the
      // natural new-class placement) — the wire form has no z_order field (mirrors
      // LUMICE_ColorClass / scene_config_to_json.cpp ConfigToJson), so this default is what the plan's
      // roundtrip test relies on to compare equal via ColorClassConfig::operator==.
      if (root.contains("raypath_color") && root.at("raypath_color").contains("assignment")) {
        if (!RestoreColorBindings(state, jscattering, root.at("raypath_color")))
          return false;
      } else if (root.contains("raypath_color")) {
        const auto& jrc = root["raypath_color"];
        const json* classes_arr = nullptr;
        // Bare-array wire form / object with no "mode" field defaults to painter
        // — mirrors core RaypathColorConfig::from_json's default (doc §4.8).
        // GUI cannot include config/raypath_color_config.hpp per AGENTS.md, so
        // this literal is kept in sync by convention with kDefaultCompositeMode.
        std::string mode_str = "painter";
        if (jrc.is_array()) {
          classes_arr = &jrc;
        } else if (jrc.is_object()) {
          if (jrc.contains("mode") && jrc["mode"].is_string()) {
            mode_str = jrc["mode"].get<std::string>();
          }
          if (jrc.contains("classes") && jrc["classes"].is_array()) {
            classes_arr = &jrc["classes"];
          }
        }
        if (mode_str == "dominant") {
          state.raypath_color_mode = kDocumentColorDominant;
        } else if (mode_str == "additive") {
          state.raypath_color_mode = kDocumentColorAdditive;
        } else {
          // "painter" (default) + unknown fallback — matches core.
          state.raypath_color_mode = kDocumentColorPainter;
        }
        if (classes_arr != nullptr) {
          for (size_t ci = 0; ci < classes_arr->size(); ci++) {
            const auto& jc = (*classes_arr)[ci];
            if (!jc.is_object()) {
              continue;
            }
            // No colour is the neutral one — black and white both read as deliberate choices in a
            // composite, and a class whose colour is undefined has no rendering meaning at all — so
            // the class goes rather than getting one assigned. Core rejects the document outright
            // (`j.at("color")`). Dropping the whole class, not just the field, is the same move the
            // block above already makes for a filter and for a colour ref it cannot express.
            if (!jc.contains("color") || !jc["color"].is_array() || jc["color"].size() != 3) {
              const std::string msg = "raypath_color class " + std::to_string(ci) +
                                      " states no usable \"color\" (three numbers); the class is dropped rather "
                                      "than given one nobody chose (core rejects this document outright).";
              GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
              AppendDocumentLoadNotice(
                  msg + " Re-add the class with its intended colour in the Colors panel or source config.");
              continue;
            }
            ColorClassConfig cls;
            for (int k = 0; k < 3; k++) {
              cls.color[k] = jc["color"][k].get<float>();
            }
            if (jc.contains("combine") && jc["combine"].is_string() && jc["combine"].get<std::string>() == "all") {
              cls.combine = kDocumentCombineAll;
            } else {
              cls.combine = kDocumentCombineAny;
            }
            cls.visible = jc.value("visible", ColorClassConfig{}.visible);
            cls.solo = jc.value("solo", ColorClassConfig{}.solo);
            // The DESTINATION's current length, not the source index `ci`: z_order has to be a
            // compact permutation of [0, size) over the vector that actually holds the classes
            // (CompactZOrder exists to repair holes), and the two counters part company the moment a
            // class is dropped above. Where nothing is dropped they advance together, so this is the
            // same number the source index used to give.
            cls.z_order = static_cast<int>(state.raypath_color.size());
            if (jc.contains("match") && jc["match"].is_array()) {
              for (const auto& jr : jc["match"]) {
                if (!jr.is_object()) {
                  continue;
                }
                ColorClassRefConfig ref;
                ref.layer_idx = jr.value("layer", ColorClassRefConfig{}.layer_idx);
                const int crystal_json = jr.value("crystal", -1);
                auto it = crystal_id_to_pool.find(crystal_json);
                if (it == crystal_id_to_pool.end()) {
                  GUI_LOG_WARNING(
                      "[FileIO] DeserializeFromJson: raypath_color class {} references crystal id {} not present "
                      "in scattering; ref skipped.",
                      ci, crystal_json);
                  continue;
                }
                ref.crystal_pool_id = it->second;
                // Per-reference symmetry — decode per-ref symmetry ("PBD" subset; absent
                // string means kSymNone). Mirrors the filter/complex-filter
                // decode blocks above (file_io.cpp:1704-1707).
                if (!ReadColorPredicate(jr, ref)) {
                  const auto type_str = jr.value("type", std::string{});
                  if (is_lamp) {
                    AppendDocumentLoadNotice("Lamp import refused: color class " + std::to_string(ci) +
                                             " has unsupported predicate " + type_str + ". Current scene unchanged.");
                    return false;
                  }
                  // Unsupported types (crystal / direction / complex / none) are outside
                  // the GUI editor's expressible set (plan §2 Out of scope); skip loudly
                  // rather than degrade to match-all (which would silently WIDEN the class
                  // to the whole crystal).
                  GUI_LOG_WARNING(
                      "[FileIO] DeserializeFromJson: raypath_color class {} ref type '{}' unsupported in GUI; "
                      "ref skipped.",
                      ci, type_str);
                  continue;
                }
                cls.match.push_back(ref);
              }
            }
            state.raypath_color.push_back(cls);
          }
        }
      }
    }
  }

  // Render — GUI uses single renderer; ignore additional array entries and malformed keys.
  // If root["render"] is missing, not an array, or empty, keep state.renderer at defaults.
  if (root.contains("render") && root["render"].is_array() && !root["render"].empty()) {
    const auto& jr = root["render"][0];
    RenderConfig r;

    if (jr.contains("lens")) {
      const auto& jlens = jr["lens"];
      if (jlens.contains("type")) {
        r.lens_type = LensTypeFromString(jlens.at("type").get<std::string>());
      } else {
        // Same shape as light_source.spectrum above: `type` selects the whole projection branch the
        // preview inverts, `linear` is one specific projection rather than the absence of one, and a
        // single renderer means there is no unit to drop. `fov` beside it is optional to core too,
        // and gets the same treatment one branch down: an absent `fov` is a document saying nothing,
        // so it loads at a default — but a default the author is told about, exactly as here.
        r.lens_type = RenderConfig{}.lens_type;
        const std::string msg = std::string("render[0].lens states no \"type\"; loaded as ") +
                                kLensDefinitions[RenderConfig{}.lens_type].name +
                                " (core rejects this document outright, since it requires it).";
        GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
        AppendDocumentLoadNotice(msg + " Choose the intended lens in the GUI or correct the source config.");
      }
      if (jlens.contains("fov")) {
        r.fov = jlens.at("fov").get<float>();
      } else if (jlens.contains("f")) {
        // A converted `f` is silent, like a stated `fov`: the author wrote how wide the lens is.
        // Only the two families with a domain edge (equal-area below 6mm, orthographic below 12mm)
        // have nothing to convert to; core rejects such a document, and the GUI's import contract
        // is to keep what it can and say what it could not, so that case warns and lands on the
        // same default the no-`fov`-no-`f` branch below uses.
        const float f = jlens.at("f").get<float>();
        const auto formula = kLensDefinitions[r.lens_type].formula;
        const std::optional<float> fov = LensFocalLengthToFovDegrees(formula, f);
        if (fov.has_value()) {
          r.fov = *fov;
        } else {
          r.fov = LensDefaultFovDegrees(r.lens_type == kLensTypeGlobe);
          char f_text[32];
          std::snprintf(f_text, sizeof(f_text), "%g", static_cast<double>(f));
          const std::string msg = std::string("render[0].lens states \"f\"=") + f_text +
                                  "mm, too short for this lens type to convert to a fov; loaded as " +
                                  std::to_string(static_cast<int>(r.fov)) +
                                  " degrees (core's default for this lens type; core rejects this document outright).";
          GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
          AppendDocumentLoadNotice(msg + " Set the intended FOV in the GUI or correct the source config.");
        }
      } else {
        // The default is the one core's LensParam::from_json also takes, from the one function both
        // readers share (util/lens_fov_default.hpp) — so the CLI and the GUI load this document at
        // the same angle, 30 for `globe` and 90 for everything else. This is the value core
        // documents and warns about, not the GUI's own RenderConfig{}.fov, which is a flat 90 that
        // knows nothing about `globe`.
        r.fov = LensDefaultFovDegrees(r.lens_type == kLensTypeGlobe);
        // Both defaults are whole degrees, so the truncating cast prints them exactly.
        const std::string msg = std::string("render[0].lens states neither \"fov\" nor \"f\"; loaded as ") +
                                std::to_string(static_cast<int>(r.fov)) +
                                " degrees (core's default for this lens type, and what the CLI renders it at).";
        GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
        AppendDocumentLoadNotice(msg + " Set the intended FOV in the GUI or correct the source config.");
      }
    }

    if (jr.contains("resolution") && jr["resolution"].is_array() && jr["resolution"].size() == 2) {
      int h = jr["resolution"][1].get<int>();
      for (int i = 0; i < kSimResolutionCount; i++) {
        if (kSimResolutions[i] >= h) {
          r.sim_resolution_index = i;
          break;
        }
      }
    }

    // Core's lens_shift is int[2] pixels, defaulting to {0, 0}; either component alone is a shift.
    // A malformed value is left to the unknown-key silence the rest of this decoder gives — the
    // proposition here is about a shift that was asked for, not about the shape of the request.
    if (jr.contains("lens_shift") && jr["lens_shift"].is_array() && jr["lens_shift"].size() == 2) {
      const int dx = jr["lens_shift"][0].get<int>();
      const int dy = jr["lens_shift"][1].get<int>();
      if (dx != 0 || dy != 0) {
        WarnUnsupportedByDesign("render[0].lens_shift", "(" + std::to_string(dx) + ", " + std::to_string(dy) + ") px",
                                "the optical axis stays at the centre of the image");
      }
    }

    // `grid` sits next to lens_shift — a render-layer field the import arm refuses whole — but
    // only half-shaped: lens_shift has no control anywhere, while half of grid has a home (the
    // overlay's line/label/colour switches, which the export arm writes this very subtree from)
    // and half does not (the per-family angle lists have no editor form). That half-shape is why
    // this is a plain notice rather than WarnUnsupportedByDesign: that helper's subject is a value
    // the GUI has NOWHERE TO PUT, and two of its fixed sentences would be untrue here — "no
    // control for" (the overlay controls exist) and "use the original config with the CLI" (the
    // remedies are the overlay itself and a .lmc round-trip of the GUI state).
    //
    // The predicate is the whole key, never its subkeys: a document that never mentioned the field
    // asked for nothing (the ray_color rule below, mirrored), and a stated-but-empty grid object
    // is still a stated one.
    if (jr.contains("grid")) {
      const std::string msg =
          "render[0].grid is not read on import: the coordinate grid — its per-family angle lists "
          "in particular — has no editor equivalent, and the overlay keeps its current settings. "
          "Set the intended grid overlay in the GUI, or round-trip the GUI state through a .lmc file.";
      GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
      AppendDocumentLoadNotice(msg);
    }

    if (jr.contains("view")) {
      r.elevation = jr["view"].value("elevation", RenderConfig{}.elevation);
      r.azimuth = jr["view"].value("azimuth", RenderConfig{}.azimuth);
      r.roll = jr["view"].value("roll", RenderConfig{}.roll);
    }

    // Deliberately NOT RenderConfig{}.visible (2, "full"), unlike its GUI-native twin. Core
    // declares the default for its own format in the field itself — `VisibleRange visible_ =
    // kUpper` in config/render_config.hpp — and its parser only overwrites it when the key is
    // present. "upper" mirrors that. The struct default here is the GUI-native answer and applies
    // to documents this editor wrote, not to the format being read on this path.
    std::string vis_str = jr.value("visible", "upper");
    if (vis_str == "front") {
      r.visible = kVisibleFull;
      r.front = true;
    } else {
      r.visible = VisibleFromString(vis_str);
      r.front = jr.value("front", RenderConfig{}.front);
    }
    // Same key, same default and same clamp as core's ParseRenderConfig.
    r.globe_back_fade = std::max(0.0f, jr.value("globe_back_fade", RenderConfig{}.globe_back_fade));

    // sRGB, verbatim, for the reason given at SerializeRendererToGuiJson. Note this reader is on
    // the CORE-config path, where the same key crosses into a linear-RGB struct and the config
    // parsers therefore DO convert; it does not convert because its destination is the GUI's own
    // sRGB field, not that struct.
    if (jr.contains("background") && jr["background"].is_array() && jr["background"].size() == 3) {
      for (int i = 0; i < 3; i++)
        r.background[i] = jr["background"][i].get<float>();
    }
    // Same space and same non-conversion as "background" just above, and for the same reason: the
    // core config's "paper" key is sRGB and so is the GUI field it lands in. A missing key keeps
    // RenderConfig's default (white).
    if (jr.contains("paper") && jr["paper"].is_array() && jr["paper"].size() == 3) {
      for (int i = 0; i < 3; i++)
        r.paper[i] = jr["paper"][i].get<float>();
    }
    // An omitted key leaves the project default white. Explicit white requests a tint.
    if (jr.contains("ray_color") && jr["ray_color"].is_array() && jr["ray_color"].size() == 3) {
      for (int i = 0; i < 3; i++)
        r.ray_color[i] = jr["ray_color"][i].get<float>();
      if (!LUMICE_RAY_COLOR_IS_NATURAL(r.ray_color)) {
        const std::string msg =
            "GUI preview and Config JSON export ignore the render[0].ray_color tint in both Screen and Print. "
            "The project keeps the value. To apply it, set tone=screen in the original config and run it "
            "with the CLI.";
        GUI_LOG_WARNING("[FileIO] DeserializeFromJson: {}", msg);
        AppendDocumentLoadNotice(msg);
      }
    }
    // The wire carries a linear intensity factor, the struct an EV offset; the fallback is
    // therefore the struct default pushed through the same 2^x the reader inverts below.
    float ifactor = jr.value("intensity_factor", std::exp2(RenderConfig{}.exposure_offset));
    r.exposure_offset = std::log2(std::max(ifactor, 1e-6f));
    // Unlike "visible" just above, the fallback here IS the struct default: core's own default
    // for this field is kRelative, which is the same value, so the two answers coincide and there
    // is nothing to distinguish.
    r.ev_mode = EvModeFromString(jr.value("ev_mode", kEvModeJsonNames[RenderConfig{}.ev_mode]));
    // NOT silent, unlike ev_mode above: ToneFromString warns and posts an import notice. Core's
    // parser is not involved on this path at all — this function decodes the document itself, so
    // core's own warning for the same field never fires here and the GUI has to carry it.
    r.tone = ToneFromString(jr.value("tone", kToneJsonNames[RenderConfig{}.tone]));
    // Same shape and same reason as tone just above.
    r.display_mode =
        DisplayModeFromString(jr.value("display_mode", kDisplayModeJsonNames[RenderConfig{}.display_mode]));

    state.renderer = r;
  } else {
    GUI_LOG_WARNING("[GUI] DeserializeFromJson: no render entries; using default renderer");
  }

  if (is_lamp) {
    const float azimuth = root["scene"]["light_source"].at("azimuth").get<float>();
    if (!std::isfinite(azimuth))
      return false;
    const auto rotate = [=](float angle) { return std::remainder(angle - azimuth, 360.0f); };
    state.renderer.azimuth = rotate(state.renderer.azimuth);
    for (auto& crystal : state.crystals) {
      if (!(crystal.azimuth.type == AxisDistType::kUniform && crystal.azimuth.std >= 360.0f)) {
        crystal.azimuth.mean = rotate(crystal.azimuth.mean);
      }
    }
    if (!BuildScene(state, SceneIntent::kSimCommit)) {
      AppendDocumentLoadNotice(
          "Lamp import refused: invalid geometry, spectrum or unsupported configuration. Current scene unchanged.");
      return false;
    }
    if (azimuth != 0) {
      AppendDocumentLoadNotice(
          "Lamp azimuth normalized to 0: camera and crystal world azimuths rotated together; beam-local azimuth "
          "unchanged.");
    }
  }
  state.EnsureEntityIds();
  out_state = std::move(state);
  return true;
} catch (const std::exception& error) {
  GUI_LOG_ERROR("[FileIO] DeserializeFromJson rejected malformed document data: {}", error.what());
  return false;
}


}  // namespace lumice::gui
