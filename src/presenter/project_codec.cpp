#include "presenter/project_codec.hpp"

#include <stb_image.h>
#include <stb_image_write.h>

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

#include "presenter/axis_presets.hpp"
#include "presenter/client_logger.hpp"
#include "presenter/core_json_importer.hpp"
#include "presenter/document_json.hpp"
#include "presenter/document_semantics.hpp"
#include "presenter/xyz_half_codec.hpp"
#include "util/lens_focal.hpp"
#include "util/lens_fov_default.hpp"
#include "util/path_utils.hpp"
extern "C" unsigned char* stbi_zlib_compress(unsigned char*, int, int*, int);
namespace lumice::gui {
using json = nlohmann::json;
namespace {
std::vector<std::string> load_notices;
}
void AppendDocumentLoadNotice(const std::string& message) {
  load_notices.push_back(message);
}
std::vector<std::string> TakeDocumentLoadNotices() {
  auto out = std::move(load_notices);
  load_notices.clear();
  return out;
}
// Serialize a discrete wl/weight spectrum to a JSON array of {wavelength, weight} objects.
nlohmann::json WlWeightArrayToJson(const std::vector<WlWeight>& spec) {
  nlohmann::json arr = nlohmann::json::array();
  for (const auto& e : spec) {
    arr.push_back({ { "wavelength", e.wavelength }, { "weight", e.weight } });
  }
  return arr;
}

// Parses a JSON array of {wavelength, weight} objects into WlWeight entries.
// Skips malformed elements. Returns the parsed vector (caller sets spectrum_index).
std::vector<WlWeight> ParseWlWeightArray(const nlohmann::json& arr) {
  std::vector<WlWeight> out;
  for (const auto& e : arr) {
    if (e.is_object() && e.contains("wavelength") && e.contains("weight")) {
      WlWeight w;
      w.wavelength = e.at("wavelength").get<float>();
      w.weight = e.at("weight").get<float>();
      out.push_back(w);
    }
  }
  return out;
}

// ========== Shared helpers ==========

// Thin wrappers over the shared AxisDistType <-> JSON name table (axis_presets.hpp), which the
// user-defaults preset override also spells its zenith_type with. What stays here is this file's
// own policy for a value the table does not know: an out-of-range enum is logged and written as
// gauss, an unrecognised spelling is logged and read as gauss.
static const char* AxisDistTypeToString(AxisDistType t) {
  if (static_cast<int>(t) < 0 || t >= AxisDistType::kCount) {
    GUI_LOG_ERROR("[FileIO] Unknown AxisDistType: {}", static_cast<int>(t));
    return AxisDistTypeJsonName(AxisDistType::kGauss);
  }
  return AxisDistTypeJsonName(t);
}

static json SerializeAxisDist(const AxisDist& a) {
  json j;
  j["type"] = AxisDistTypeToString(a.type);
  j["mean"] = a.mean;
  j["std"] = a.std;
  return j;
}

const char* ShapeDistTypeToString(ShapeDistType t) {
  switch (t) {
    case ShapeDistType::kNoRandom:
      return "no_random";
    case ShapeDistType::kUniform:
      return "uniform";
    case ShapeDistType::kGauss:
      return "gauss";
    case ShapeDistType::kZigzag:
      return "zigzag";
    case ShapeDistType::kLaplacian:
      return "laplacian";
    case ShapeDistType::kGaussLegacy:
      return "gauss_legacy";
    default:
      GUI_LOG_ERROR("[FileIO] Unknown ShapeDistType: {}", static_cast<int>(t));
      return "no_random";
  }
}

// Serialize a crystal shape distribution. A NO_RANDOM value collapses to a bare number (its
// center) so default (non-random) crystals produce byte-identical JSON to the pre-upgrade format
// (`"height": 1.0`) — no noise added to the common case. A randomized field writes the full
// {type, mean, std} object (keys mirror SerializeAxisDist and the core on-disk format).
static json SerializeShapeDist(const ShapeDist& d) {
  if (d.type == ShapeDistType::kNoRandom) {
    return json(d.center);
  }
  json j;
  j["type"] = ShapeDistTypeToString(d.type);
  j["mean"] = d.center;
  j["std"] = d.spread;
  return j;
}

// The sync_group schema key names come from core, read through DocumentShapeKey.
// The GUI may not include core/config headers (public-API boundary), so this file used to carry a
// third hand-maintained copy of the {key, slot} table, kept in step with core's and the C API's by
// comment alone. Drift had no symptom to notice: a .lmc the GUI wrote would declare a group under a
// key core never reads, and the declaration would silently degenerate to "all independent".
// The face slots all answer "face_distance", whose value is one 6-element array, so they are
// handled as a block rather than per slot.

// Write shape.sync_group. Emits nothing when nothing is synced, so every .lmc written before
// v4.13 (and every all-independent crystal today) keeps its byte-identical wire form — the same
// "non-default only" convention face_distance already follows here.
static void WriteSyncGroupJson(json& shape_j, const int sync_group[kShapeScalarCount], CrystalType kind) {
  json sg = json::object();
  for (int slot = 0; slot < kShapeScalarFace0; slot++) {
    // A null key means the slot does not apply to this type, so an inapplicable declaration never
    // reaches the file in the first place.
    const char* key = DocumentShapeKey(kind, slot);
    if (key != nullptr && sync_group[slot] != 0) {
      sg[key] = sync_group[slot];
    }
  }
  bool any_face = false;
  for (int i = 0; i < 6; i++) {
    any_face = any_face || sync_group[kShapeScalarFace0 + i] != 0;
  }
  const char* face_key = DocumentShapeKey(kind, kShapeScalarFace0);
  if (any_face && face_key != nullptr) {
    // All six, zeros included — matching how face_distance itself serializes.
    sg[face_key] = std::vector<int>(sync_group + kShapeScalarFace0, sync_group + kShapeScalarFace0 + 6);
  }
  if (!sg.empty()) {
    shape_j["sync_group"] = sg;
  }
}

// Read shape.sync_group. An absent key leaves every slot 0 (all independent), which is why an
// older .lmc needs no migration. The is_number_integer / is_array guards are this file's standing
// tolerance for hand-edited or damaged .lmc files, unrelated to where the key names come from.
static void ReadSyncGroupJson(const json& shape_j, int sync_group[kShapeScalarCount], CrystalType kind) {
  for (int i = 0; i < kShapeScalarCount; i++) {
    sync_group[i] = 0;
  }
  if (!shape_j.contains("sync_group") || !shape_j.at("sync_group").is_object()) {
    return;
  }
  const auto& sg = shape_j.at("sync_group");
  for (int slot = 0; slot < kShapeScalarFace0; slot++) {
    const char* key = DocumentShapeKey(kind, slot);
    if (key != nullptr && sg.contains(key) && sg.at(key).is_number_integer()) {
      sync_group[slot] = sg.at(key).get<int>();
    }
  }
  const char* face_key = DocumentShapeKey(kind, kShapeScalarFace0);
  if (face_key != nullptr && sg.contains(face_key) && sg.at(face_key).is_array()) {
    size_t i = 0;
    for (const auto& elem : sg.at(face_key)) {
      if (i >= 6) {
        break;
      }
      if (elem.is_number_integer()) {
        sync_group[kShapeScalarFace0 + i] = elem.get<int>();
      }
      i++;
    }
  }
}

// Key of the sticky axis label inside the axis block. GUI-internal on purpose — the engine-side
// shared key table (DocumentAxisKey) stays untouched because the export path and the C
// API have no preset concept. Field-name counterpart: CrystalConfig::axis_preset.
static constexpr const char* kAxisLabelKey = "label";

// Field-sync guard for SerializeCrystal.
// If CrystalConfig gains/loses a field, sizeof changes and this fires. Developer must then
// audit BOTH SerializeCrystal (below) and FillCrystalParam (further down this file) for
// same-file sync. Platform-gated because std::string size varies across C++ stdlib impls;
// this mirror is a "Apple Silicon + libc++ reminder", not a cross-platform contract.
//
// Audited fields (2026-07 snapshot, shape scalars promoted to ShapeDist):
//   name (serialize: yes, c-api: no), type (yes/yes),
//   height, prism_h, upper_h, lower_h (now ShapeDist; serialize + c-api yes),
//   upper_alpha, lower_alpha (bare float, pyramid-only/yes),
//   face_distance[6] (now ShapeDist[6]; conditional serialize / c-api yes),
//   ShapeDist::sync_group (v4.13; conditional serialize via WriteSyncGroupJson / c-api yes
//     via FillSyncGroupArray — one int in each of the ten ShapeDist members),
//   zenith, azimuth, roll (AxisDist, yes/yes),
//   axis_preset (sticky label, serialize .lmc yes as axis."label" / c-api no — one name, two
//     forms: field `axis_preset` ⇄ key axis.label; grep both when tracing this field).
// Size grew 112 → 192 when the five shape scalars became ShapeDist (12 B each: +80 B total),
// then 192 → 232 when ShapeDist gained sync_group (+4 B × 10 ShapeDist members),
// then 232 → 240 when CrystalConfig gained axis_preset (+4 B payload, +8 B as padded).
#if defined(__APPLE__) && defined(__aarch64__)
static_assert(sizeof(CrystalConfig) == 240,
              "CrystalConfig size changed; audit SerializeCrystal and FillCrystalParam for new/renamed fields");
#endif
json SerializeCrystal(const CrystalConfig& c, int id) {
  json j;
  j["id"] = id;
  if (!c.name.empty()) {
    j["name"] = c.name;
  }

  const CrystalType kind = (c.type == CrystalType::kPrism) ? CrystalType::kPrism : CrystalType::kPyramid;
  if (c.type == CrystalType::kPrism) {
    j["type"] = "prism";
    j["shape"][DocumentShapeKey(kind, kShapeScalarHeight)] = SerializeShapeDist(c.height);
  } else {
    j["type"] = "pyramid";
    j["shape"][DocumentShapeKey(kind, kShapeScalarPrismH)] = SerializeShapeDist(c.prism_h);
    j["shape"][DocumentShapeKey(kind, kShapeScalarUpperH)] = SerializeShapeDist(c.upper_h);
    j["shape"][DocumentShapeKey(kind, kShapeScalarLowerH)] = SerializeShapeDist(c.lower_h);
    j["shape"][DocumentWedgeKey(true)] = c.upper_alpha;
    j["shape"][DocumentWedgeKey(false)] = c.lower_alpha;
  }

  // face_distance: only write when non-default. The default is the deterministic unit distance
  // ShapeDist{kNoRandom, 1.0, 0.0}; compare all three components via ShapeDist::operator== so a
  // face that is randomized but happens to have center 1.0 is NOT mistaken for the default.
  const ShapeDist default_fd = 1.0f;  // {kNoRandom, 1.0, 0.0}
  bool is_default_fd = true;
  for (int i = 0; i < 6; i++) {
    if (c.face_distance[i] != default_fd) {
      is_default_fd = false;
      break;
    }
  }
  if (!is_default_fd) {
    j["shape"][DocumentShapeKey(kind, kShapeScalarFace0)] = {
      SerializeShapeDist(c.face_distance[0]), SerializeShapeDist(c.face_distance[1]),
      SerializeShapeDist(c.face_distance[2]), SerializeShapeDist(c.face_distance[3]),
      SerializeShapeDist(c.face_distance[4]), SerializeShapeDist(c.face_distance[5])
    };
  }

  // shape.sync_group: the embedded per-ShapeDist groups gathered back into the wire form's
  // parallel array. Only the keys applicable to this crystal type are consulted, matching how the
  // shape scalars themselves are written above.
  int sg[kShapeScalarCount];
  FillSyncGroupArray(c, sg);
  WriteSyncGroupJson(j["shape"], sg, kind);

  j["axis"][DocumentAxisKey(0)] = SerializeAxisDist(c.zenith);
  j["axis"][DocumentAxisKey(1)] = SerializeAxisDist(c.azimuth);
  j["axis"][DocumentAxisKey(2)] = SerializeAxisDist(c.roll);
  // Sticky label: written UNCONDITIONALLY, unlike name/face_distance's default-value elision. A
  // "skip when kRandom" shortcut would drop the key exactly in the state this field exists to
  // protect — label=Random with parameters that classify elsewhere — and derive-once on reload
  // would then flip the label to the classifier's answer. Written by the GUI .lmc writer only;
  // LUMICE_SceneToJson (export path) has no preset concept and must not grow this key.
  j["axis"][kAxisLabelKey] = AxisPresetJsonName(c.axis_preset);

  return j;
}

// Compose the action string used by both GUI and core JSON.
const char* FilterActionToString(int action) {
  return action == 0 ? "filter_in" : "filter_out";
}

// GUI .lmc payload: per-filter JSON object.
//
// Schema v=3 (SoP schema migration): a filter carries its full
// sum-of-products as an array of canonical summand text rows under "summands"
// (type discriminator "sop"). Each row string is the canonical AND grammar
// (see raypath_segments.hpp). We store the SummandText.text verbatim — that is
// the operator== identity (text-only), so this is lossless with respect to the
// GUI's equality contract. v=1/v=2 forms (type "raypath"/"entry_exit") are still
// READ by ParseFilterFromGuiJson for backward compatibility.
json SerializeFilterForGui(const FilterConfig& f, int id) {
  json j;
  j["id"] = id;
  if (!f.name.empty()) {
    j["name"] = f.name;
  }
  j["action"] = FilterActionToString(f.action);
  j["sym_p"] = f.sym_p;
  j["sym_b"] = f.sym_b;
  j["sym_d"] = f.sym_d;

  j["type"] = "sop";
  json summands = json::array();
  for (const auto& s : FilterForProject(f).param) {
    std::string text = FormatDocumentSummand(s.factors);
    // Keep a valid equivalent spelling, but never let stale/draft text override compiled values.
    if (ValidateDocumentSummand(s.text).state == DocumentValidation::kValid &&
        ParseDocumentSummand(s.text) == s.factors) {
      text = s.text;
    }
    // An imported wildcard has one empty raypath factor, unlike a blank editor row.
    if (text.empty()) {
      text = "entry:";
    }
    if (!(s.participation == FilterParticipation{})) {
      json row = { { "text", text }, { "enabled", s.participation.enabled }, { "solo", s.participation.solo } };
      if (s.participation.restore_enabled) {
        // Older v10 readers see disabled rows, never an unintended live rule.
        row["restore_enabled"] = true;
      }
      summands.push_back(std::move(row));
    } else {
      summands.push_back(text);
    }
  }
  j["summands"] = std::move(summands);

  return j;
}

static AxisDistType ParseAxisDistType(const std::string& t) {
  if (const auto parsed = AxisDistTypeFromJsonName(t)) {
    return *parsed;
  }
  GUI_LOG_ERROR("[FileIO] Unknown axis dist type '{}', falling back to gauss", t);
  return AxisDistType::kGauss;
}

static ShapeDistType ParseShapeDistType(const std::string& t) {
  if (t == "no_random")
    return ShapeDistType::kNoRandom;
  if (t == "uniform")
    return ShapeDistType::kUniform;
  if (t == "gauss")
    return ShapeDistType::kGauss;
  if (t == "zigzag")
    return ShapeDistType::kZigzag;
  if (t == "laplacian")
    return ShapeDistType::kLaplacian;
  if (t == "gauss_legacy")
    return ShapeDistType::kGaussLegacy;
  GUI_LOG_ERROR("[FileIO] Unknown shape dist type '{}', falling back to uniform", t);
  return ShapeDistType::kUniform;
}

// Count of shape distributions downgraded to uniform during the current parse (see ParseShapeDist).
// Consumed + reset by TakeShapeDistDowngradeCount() so the GUI open handler can surface a one-time
// "some distributions were simplified" notice. GUI file loading is single-threaded, so a TU-local
// counter is safe and avoids threading an accumulator through every ParseCrystal call site.
static int g_shape_dist_downgrade_count = 0;

int TakeShapeDistDowngradeCount() {
  int n = g_shape_dist_downgrade_count;
  g_shape_dist_downgrade_count = 0;
  return n;
}

// Parse a crystal shape distribution. A bare number → {NO_RANDOM, v, 0}; an object → {type, mean,
// std}. `default_center` supplies the center for an absent/typeless value, mirroring each field's
// historical parse fallback (height/prism_h = 1.0; upper_h/lower_h = 0.0).
//
// The GUI edits UNIFORM distributions only, so any other randomized family (gauss/zigzag/laplacian/
// gauss_legacy) is downgraded to uniform here, keeping the spread value as-is. This is a deliberate,
// user-notified capability downgrade (JSON/CLI carry the full distribution set; the GUI is the
// simplified editor), surfaced via a load-complete notice — NOT a silent loss (contrast the earlier
// bug where loading collapsed a distribution to its bare mean and dropped type/std with no notice).
// NO_RANDOM (off) and UNIFORM pass through unchanged. Downgrades bump g_shape_dist_downgrade_count.
//
// `crystal_label` / `slot_key` say WHICH slot of WHICH crystal a warning is about, same as
// ParseAxisDist's — and for the same reason, since core states `type`'s requirement once for both
// halves and only the axis half used to report it.
//
// `enforce_type_field` == false holds one slot out of that report: a `type`-less object still lands
// on the same value, silently. It exists for `prism_h`, whose requiredness core has not settled —
// changing what the GUI makes of it before core does would move a value from underneath the answer
// core is about to give. Re-evaluate whether this parameter is still needed once core states
// whether `prism_h` is optional.
// Why the conversion owner refused a Miller triple, in the words the person who typed it needs.
//
// Deliberately NOT a wrapper over core's `MillerConversionStateName`: that one produces the short
// slug a log line wants ("invalid"), and it is not reachable from here anyway -- the GUI talks to
// core only through the C API, which exports the verdict but no name for it. What a popup needs is
// a sentence saying which rule the input broke.
//
// The reachable verdicts are exactly two. The caller takes DocumentMillerState::kValid and
// DocumentMillerState::kNoCone on the other side of the `if`, so this sees the complement of a four-value
// enum. A verdict added to DocumentMillerState later needs a sentence here too.
//
// `invalid_index` is what separates the three ways one slot can be wrong; the owner leaves it at -1
// for the two failures no single slot can be blamed for -- a wrong index count, and an h:l ratio
// that names no buildable face -- so those two share the last sentence.
static std::string MillerRefusalReason(DocumentMillerState state, int invalid_index, size_t provided) {
  if (state == DocumentMillerState::kIncomplete || provided != 3) {
    std::string reason =
        "a wedge angle is made from exactly three indices (h, k, l), and this array holds " + std::to_string(provided);
    if (provided > 3) {
      // The four-index label is the crystal editor's own, so copying it into a document is the way
      // this is most often reached, and naming it is what turns the count into an instruction.
      reason +=
          " — the four-index form {h, k, i, l} the crystal editor shows is the same face written "
          "differently, with i = -(h + k) derived rather than stored, so it is not written here";
    }
    return reason;
  }
  switch (invalid_index) {
    case 0:
      return "h must not be negative";
    case 1:
      return "k must be 0 -- a pyramidal face turned off the prism edges is not a shape this crystal model can "
             "take, so there is no angle to convert this to";
    case 2:
      return "l must not be negative";
    default:
      return "the ratio h:l has to make an angle strictly between 0 and 90 degrees, and this one does not, so no "
             "pyramidal face would be built from it";
  }
}

// Two decimals, the same precision the log line beside it prints, so the popup and the log panel
// cannot disagree about the angle that was kept.
static std::string FormatAngleDegrees(float deg) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(deg));
  return buf;
}

static ShapeDist ParseShapeDist(const json& j, float default_center, const std::string& crystal_label,
                                const char* slot_key, bool enforce_type_field = true) {
  ShapeDist d;
  d.center = default_center;
  if (j.is_number()) {
    d.type = ShapeDistType::kNoRandom;
    d.center = j.get<float>();
    d.spread = 0.0f;
  } else if (j.is_object()) {
    if (enforce_type_field && !j.contains("type")) {
      d.type = ShapeDist{}.type;
      const std::string msg = crystal_label + " shape." + slot_key +
                              " is written as an object with no \"type\"; loaded as " +
                              ShapeDistTypeToString(ShapeDist{}.type) +
                              " (core rejects this document outright, since Distribution requires \"type\").";
      GUI_LOG_WARNING("[FileIO] ParseShapeDist: {}", msg);
      AppendDocumentLoadNotice(msg +
                               " Re-enter the intended shape distribution in the source config before loading it.");
    } else {
      d.type = ParseShapeDistType(j.value("type", ShapeDistTypeToString(ShapeDist{}.type)));
    }
    d.center = j.value("mean", default_center);
    d.spread = j.value("std", ShapeDist{}.spread);
  }
  if (d.type != ShapeDistType::kNoRandom && d.type != ShapeDistType::kUniform) {
    d.type = ShapeDistType::kUniform;
    ++g_shape_dist_downgrade_count;
  }
  return d;
}

// `crystal_label` and `slot_key` only ever reach a warning message; they say WHICH slot of WHICH
// crystal was rewritten on the way in, which is the whole point of surfacing it at all.
static AxisDist ParseAxisDist(const json& j, const std::string& crystal_label, const char* slot_key) {
  AxisDist a;
  if (j.is_number()) {
    a.type = AxisDistType::kGauss;
    a.mean = j.get<float>();
    a.std = 0.0f;
  } else if (j.is_object()) {
    // `type` is required by core, which rejects an axis slot written as an object without it. The
    // GUI is an editor, not the engine, so it loads such a document anyway — but at AxisDist's own
    // default, and it says so. The old "gauss" literal is gone: it matched neither this struct nor
    // either of core's two former pre-seeds, and there is no longer a core default to mirror.
    //
    // For `zenith` this IS a visible change, not just better wording: core's old silent answer
    // there was kNoRandom (a fixed angle), so a typeless zenith that used to open as a fixed value
    // now opens as AxisDist{}.type. `azimuth` and `roll` already defaulted to that same type.
    if (!j.contains("type")) {
      a.type = AxisDist{}.type;
      const std::string msg = crystal_label + " axis." + slot_key +
                              " is written as an object with no \"type\"; loaded as " +
                              AxisDistTypeToString(AxisDist{}.type) +
                              " (core rejects this document outright now that \"type\" is required).";
      GUI_LOG_WARNING("[FileIO] ParseAxisDist: {}", msg);
      AppendDocumentLoadNotice(
          msg + " Re-enter the intended orientation distribution in the source config before loading it.");
    } else {
      a.type = ParseAxisDistType(j.at("type").get<std::string>());
    }
    a.mean = j.value("mean", AxisDist{}.mean);
    a.std = j.value("std", AxisDist{}.std);
  }
  return a;
}

// `crystal_label` names this crystal in any import warning raised while parsing it — "crystal
// id=3" where the document numbers its crystals, or a positional stand-in where it does not.
//
// nullopt = this crystal states no `type`, so there is no crystal here to load. `type` is the
// discriminant for everything below it: it decides whether `shape` is read as a prism's keys or a
// pyramid's, and neither of the two is the neutral answer. Core rejects such a document outright
// (`.at("type")`); the GUI is an editor and loads the rest of the document, minus this crystal.
std::optional<CrystalConfig> ParseCrystal(const json& j, const std::string& crystal_label) {
  CrystalConfig c;
  c.name = j.value("name", CrystalConfig{}.name);

  if (!j.contains("type")) {
    const std::string msg = crystal_label +
                            " states no \"type\"; the crystal is dropped rather than "
                            "loaded as a prism (core rejects this document outright, "
                            "since \"type\" decides how the rest of the crystal reads).";
    GUI_LOG_WARNING("[FileIO] ParseCrystal: {}", msg);
    AppendDocumentLoadNotice(msg + " Set the intended crystal type in the source config before loading it.");
    return std::nullopt;
  }

  // Only "pyramid" selects the non-default arm; an unrecognised `type` lands on CrystalConfig's own
  // default rather than on a literal that could drift away from it. That is a present-but-unknown
  // VALUE, which core answers the same way (it logs and carries on) — a different case from the
  // absent key refused above.
  const auto type_str = j.at("type").get<std::string>();
  c.type = (type_str == "pyramid") ? CrystalType::kPyramid : CrystalConfig{}.type;
  const CrystalType kind = (c.type == CrystalType::kPrism) ? CrystalType::kPrism : CrystalType::kPyramid;

  if (j.contains("shape")) {
    auto& s = j.at("shape");
    if (c.type == CrystalType::kPrism) {
      const char* height_key = DocumentShapeKey(kind, kShapeScalarHeight);
      if (s.contains(height_key)) {
        c.height = ParseShapeDist(s[height_key], CrystalConfig{}.height.center, crystal_label, height_key);
      }
    } else {
      // prism_h takes CrystalConfig's own default when absent. upper_h/lower_h deliberately do
      // NOT: they keep a historical 0.0 fallback that differs from CrystalConfig's 0.2, so the
      // literals stay, spelled out, rather than being folded into the derived form around them.
      const char* prism_h_key = DocumentShapeKey(kind, kShapeScalarPrismH);
      const char* upper_h_key = DocumentShapeKey(kind, kShapeScalarUpperH);
      const char* lower_h_key = DocumentShapeKey(kind, kShapeScalarLowerH);
      // prism_h alone passes enforce_type_field=false: it is the one slot held out of the
      // missing-`type` report, because core has not yet settled whether it requires the field at
      // all. See ParseShapeDist's own comment.
      c.prism_h = s.contains(prism_h_key) ?
                      ParseShapeDist(s[prism_h_key], CrystalConfig{}.prism_h.center, crystal_label, prism_h_key,
                                     /*enforce_type_field=*/false) :
                      CrystalConfig{}.prism_h;
      c.upper_h =
          s.contains(upper_h_key) ? ParseShapeDist(s[upper_h_key], 0.0f, crystal_label, upper_h_key) : ShapeDist(0.0f);
      c.lower_h =
          s.contains(lower_h_key) ? ParseShapeDist(s[lower_h_key], 0.0f, crystal_label, lower_h_key) : ShapeDist(0.0f);
      // Wedge angle: prefer the explicit angle, fallback to the Miller-index conversion
      for (int upper = 1; upper >= 0; upper--) {
        float& alpha = upper ? c.upper_alpha : c.lower_alpha;
        const char* angle_key = DocumentWedgeKey(upper);
        const char* indices_key = DocumentIndicesKey(upper);
        if (s.contains(angle_key) && s[angle_key].is_number()) {
          alpha = s[angle_key].get<float>();
        } else if (s.contains(indices_key) && s[indices_key].is_array()) {
          // Any array enters here, not just a three-element one — the same shape as the CLI's own
          // reader (config/crystal_config.cpp, server/scene_json_to_config.cpp): a wrong length is a verdict the
          // C API makes, not a reason to leave the branch and let the default pass for a value.
          const auto& idx = s[indices_key];
          int hkl[3]{ 0, 0, 0 };
          bool all_integers = true;
          for (size_t n = 0; n < idx.size() && n < 3; n++) {
            if (!idx[n].is_number_integer()) {
              all_integers = false;
              break;
            }
            hkl[n] = idx[n].get<int>();
          }
          auto state = DocumentMillerState::kInvalid;
          float angle_deg = 0.0f;
          int invalid_index = -1;
          if (all_integers) {
            ConvertDocumentMiller(hkl[0], hkl[1], hkl[2], static_cast<int>(idx.size()), &state, &angle_deg,
                                  &invalid_index);
          }
          if (state == DocumentMillerState::kValid || state == DocumentMillerState::kNoCone) {
            alpha = angle_deg;
          } else {
            // Queued for the import popup as well as logged, the way every other downgrade in this
            // function is. A refused triple leaves the angle at a default the document never stated,
            // which is indistinguishable from a stated one in the editor -- so the log panel alone is
            // not where this can be allowed to live.
            const std::string reason = all_integers ? MillerRefusalReason(state, invalid_index, idx.size()) :
                                                      std::string("every index has to be a whole number");
            const std::string msg = crystal_label + " shape." + indices_key + " states " + idx.dump() +
                                    ", which is not a usable wedge angle: " + reason + ". Keeping " +
                                    FormatAngleDegrees(alpha) + " degrees.";
            GUI_LOG_WARNING("[FileIO] ParseCrystal: {}", msg);
            AppendDocumentLoadNotice(msg + " Correct the wedge angle in the source config or the crystal editor.");
          }
        }
      }
    }
    // face_distance: common to both Prism and Pyramid
    const char* fd_key = DocumentShapeKey(kind, kShapeScalarFace0);
    if (s.contains(fd_key) && s[fd_key].is_array()) {
      size_t n = std::min(s[fd_key].size(), static_cast<size_t>(6));
      for (size_t i = 0; i < n; i++) {
        // Six slots share one key, so the index goes in the slot name: "which face" is the part a
        // reader needs and the array key alone does not say.
        const std::string fd_slot = std::string(fd_key) + "[" + std::to_string(i) + "]";
        c.face_distance[i] =
            ParseShapeDist(s[fd_key][i], CrystalConfig{}.face_distance[i].center, crystal_label, fd_slot.c_str());
      }
    }
    // shape.sync_group: read into the wire form's parallel array, then scatter back into each
    // ShapeDist. Must come AFTER the shape parses above — those assign whole ShapeDist values and
    // would overwrite an already-scattered group with the default 0.
    int sg[kShapeScalarCount];
    ReadSyncGroupJson(s, sg, kind);
    ApplySyncGroupArray(sg, c);
  }

  if (j.contains("axis")) {
    auto& ax = j.at("axis");
    const char* zenith_key = DocumentAxisKey(0);
    const char* azimuth_key = DocumentAxisKey(1);
    const char* roll_key = DocumentAxisKey(2);
    if (ax.contains(zenith_key))
      c.zenith = ParseAxisDist(ax[zenith_key], crystal_label, zenith_key);
    if (ax.contains(azimuth_key))
      c.azimuth = ParseAxisDist(ax[azimuth_key], crystal_label, azimuth_key);
    if (ax.contains(roll_key))
      c.roll = ParseAxisDist(ax[roll_key], crystal_label, roll_key);
  } else {
    // `axis` omitted ENTIRELY (not the same case as a present `axis` missing a slot, handled
    // above). Core's AxisDistribution() default constructor (math.cpp) is one fixed orientation —
    // zenith/azimuth/roll all kNoRandom at 0, consuming no RNG — not a full-sphere spin. Leaving
    // the three slots at CrystalConfig{}'s own default here (kUniform 0/360) inverted core's
    // answer for every crystal that omits `axis`, examples/config_example.json's crystal 1
    // included: the same file rendered one thing from the CLI and another from the GUI. That
    // default is right where it comes from — a NEW crystal in the editor — and wrong as a stand-in
    // for a value the document declined to state, which only core gets to define.
    //
    // AxisDistType has no kNoRandom counterpart for an axis slot, so the fixed value is spelled
    // the way ParseAxisDist's own bare-number branch already spells one: kGauss with std=0.
    // zenith, not latitude: core stores latitude (default 90 == zenith 0), the GUI stores zenith
    // itself, so the literal here is 0 on all three. Pinned by AxisAbsentAlignment.*, which
    // compares against core's parse rather than against these literals.
    constexpr AxisDist kCoreAlignedFixedAxis{ AxisDistType::kGauss, 0.0f, 0.0f };
    c.zenith = kCoreAlignedFixedAxis;
    c.azimuth = kCoreAlignedFixedAxis;
    c.roll = kCoreAlignedFixedAxis;
  }

  // Sticky label: after both axis branches above, so derive-once sees the FINAL parameter triple
  // (an absent `axis` block leaves the core-aligned fixed axes, which classify as Custom). The
  // stored label wins when present and spelled recognisably; derive-once — the one legal
  // production write of ClassifyAxisPreset — covers every other case, and covers it ONCE here:
  // after load the field is plain document state no classifier ever overwrites again.
  // Both load paths that carry crystals (inline .lmc crystals and the core-config `crystals`
  // array) funnel through this function, so this single block migrates every document shape.
  std::optional<AxisPreset> stored_label;
  bool label_malformed = false;
  std::string label_as_written;
  if (j.contains("axis") && j.at("axis").contains(kAxisLabelKey)) {
    const auto& node = j.at("axis").at(kAxisLabelKey);
    if (node.is_string()) {
      label_as_written = node.get<std::string>();
      stored_label = AxisPresetFromJsonName(label_as_written);
    } else {
      label_as_written = node.dump();
    }
    label_malformed = !stored_label.has_value();
  }
  if (stored_label) {
    c.axis_preset = *stored_label;
  } else {
    if (label_malformed) {
      const std::string msg = crystal_label + " axis.label states " + label_as_written +
                              ", which is not a known axis preset; deriving it from the parameters instead.";
      GUI_LOG_WARNING("[FileIO] ParseCrystal: {}", msg);
      AppendDocumentLoadNotice(msg);
    }
    c.axis_preset = ClassifyAxisPreset(c.zenith, c.azimuth, c.roll);
  }

  return c;
}

// The one place a document's crystal array becomes an id-keyed map. Both wire formats that carry
// such an array (the core config JSON and the legacy pool-shaped .lmc) go through here, because the
// `id` refusal below is a property of the map, not of either format — and the two loops used to hold
// a verbatim copy of it each, which is how one of them would get fixed and the other left behind.
//
// `id` is refused rather than defaulted because it is the map's KEY: an absent one is not a guessed
// value but a collision. Two crystals that both omit it both land on key 0, where the second
// destroys the first — a crystal the document did state, gone, with a Save-As able to freeze the
// loss. No integer is the neutral "unspecified" (0 is a legal id in its own right), so there is
// nothing to fall back to. Core rejects the document outright (`.at("id")`).
void ParseCrystalIntoMap(const json& jc, std::map<int, CrystalConfig>& crystal_map) {
  if (!jc.contains("id")) {
    const std::string msg =
        "A crystal states no \"id\"; it is dropped rather than filed under a "
        "guessed one (core rejects this document outright, and the id is what "
        "the scattering entries reference).";
    GUI_LOG_WARNING("[FileIO] ParseCrystalIntoMap: {}", msg);
    AppendDocumentLoadNotice(msg +
                             " Give this crystal an id and repair its scattering references in the source config.");
    return;
  }
  const int id = jc.at("id").get<int>();
  // ParseCrystal reports its own refusal, so nullopt is simply not filed.
  if (std::optional<CrystalConfig> c = ParseCrystal(jc, "crystal id=" + std::to_string(id))) {
    crystal_map[id] = *std::move(c);
  }
}

// kLensTypeCount is the loop bound rather than sizeof(kLensTypeJsonNames)/sizeof(...) on purpose:
// the static_assert beside that table makes the two the same number at compile time, and spelling
// the external count keeps this reader in the shape its two sibling tables already use
// (kVisibleJsonNames / kAspectPresetJsonNames). The count was never the defect — the table was
// short, and a self-referential bound would have hidden that by silently walking eight entries
// while the writer walked eleven.
//
// Unknown text falls back to linear, which is also the missing-key answer, and says so out loud.
// The notice is the point: a document written by a build where the short table read out of bounds
// carries whatever bytes happened to sit past the array, and that string is unpredictable by
// construction, so no key-driven migration can recognise it. What CAN be done is refuse to lose the
// setting silently — the fallback stays, the silence does not.
int LensTypeFromString(const std::string& s) {
  for (int i = 0; i < kLensTypeCount; i++) {
    if (s == kLensTypeJsonNames[i])
      return i;
  }
  GUI_LOG_WARNING("[FileIO] Unrecognized renderer.lens_type \"{}\"; loading as linear.", s);
  AppendDocumentLoadNotice("renderer.lens_type states an unrecognized value \"" + s +
                           "\"; loaded as linear. Choose the intended lens in the GUI or correct the source config.");
  return 0;  // default: linear
}

// Unknown text falls back to relative, which is also the missing-key answer — the same rule core's
// enum table follows for its own unrecognized strings, so a typo cannot mean different things on
// the two sides of the boundary.
int EvModeFromString(const std::string& s) {
  for (int i = 0; i < static_cast<int>(sizeof(kEvModeJsonNames) / sizeof(kEvModeJsonNames[0])); i++) {
    if (s == kEvModeJsonNames[i])
      return i;
  }
  return 0;
}

// Unknown text falls back to screen, and SAYS SO — grouped with LensTypeFromString above rather
// than with the silent EvModeFromString / VisibleFromString beside it, and the split is the one
// that function's own comment draws: refuse to lose a setting silently.
//
// Two reasons it lands on that side. Dropping `print` back to `screen` without a word leaves a
// picture that looks fine and is not the one the document asked for, which is the failure mode a
// silent fallback is worst at. And core's own decoder already warns on this exact field
// (render_config.cpp's hand-written RenderConfig::Tone codec), so a silent GUI would mean the same
// malformed document reports differently depending on which side opened it — the GUI/CLI
// divergence this file spends most of its comments avoiding.
//
// Both callers warn, deliberately. The .lmc caller is this application's own output, where an
// unrecognized value means a file from a NEWER build — worth saying precisely because the setting
// it carries is about to be dropped on the next save.
int ToneFromString(const std::string& s) {
  for (int i = 0; i < kToneCount; i++) {
    if (s == kToneJsonNames[i])
      return i;
  }
  GUI_LOG_WARNING("[FileIO] Unrecognized renderer.tone \"{}\"; loading as screen.", s);
  AppendDocumentLoadNotice("renderer.tone states an unrecognized value \"" + s +
                           "\"; loaded as screen. Choose Screen or Print in the GUI or correct the source config.");
  return 0;
}

// ToneFromString's twin, warning for the same reasons: core's decoder warns on this field too, and a
// silent fallback to "normal" would hand back exactly the picture the document asked to leave.
int DisplayModeFromString(const std::string& s) {
  for (int i = 0; i < kDisplayModeCount; i++) {
    if (s == kDisplayModeJsonNames[i])
      return i;
  }
  GUI_LOG_WARNING("[FileIO] Unrecognized renderer.display_mode \"{}\"; loading as normal.", s);
  AppendDocumentLoadNotice(
      "renderer.display_mode states an unrecognized value \"" + s +
      "\"; loaded as normal. Choose a supported display mode in the GUI or correct the source config.");
  return 0;
}

int VisibleFromString(const std::string& s) {
  for (int i = 0; i < kVisibleCount; i++) {
    if (s == kVisibleJsonNames[i])
      return i;
  }
  return 2;  // default: full
}

int SpectrumFromString(const std::string& s) {
  for (int i = 0; i < kSpectrumCount; i++) {
    if (s == kSpectrumNames[i])
      return i;
  }
  return 2;  // default: D65
}

AspectPreset AspectPresetFromString(const std::string& s) {
  for (int i = 0; i < kAspectPresetCount; i++) {
    if (s == kAspectPresetJsonNames[i]) {
      return static_cast<AspectPreset>(i);
    }
  }
  return AspectPreset::kFree;  // default: free
}

int SimResolutionIndexFromValue(int value) {
  for (int i = 0; i < kSimResolutionCount; i++) {
    if (kSimResolutions[i] == value)
      return i;
  }
  return 1;  // default: 1024
}

// ========== GUI JSON Renderer Helpers ==========
// Shared between SerializeSceneDocumentJson and DeserializeSceneDocumentJson.

json SerializeRendererForGui(const RenderConfig& r) {
  json jr;
  jr["lens_type"] = kLensTypeJsonNames[r.lens_type];
  jr["fov"] = r.fov;
  jr["elevation"] = r.elevation;
  jr["azimuth"] = r.azimuth;
  jr["roll"] = r.roll;
  jr["sim_resolution"] = kSimResolutions[r.sim_resolution_index];
  jr["visible"] = kVisibleJsonNames[r.visible];
  jr["front"] = r.front;
  // This document's "background" is sRGB — the numbers a colour picker shows — and is written and
  // read back verbatim, because RenderConfig::background is sRGB too. Same space as the
  // config-JSON contract's "background" key, but for a different reason and by a different
  // mechanism: there the key crosses into a struct that holds LINEAR RGB, so both config parsers
  // convert at the boundary (config_manager.cpp, scene_json_to_config.cpp); here the key and the field are one
  // and the same value, so there is nothing to convert and no second candidate space it could be
  // in. The conversion for this side happens later and elsewhere — at the point of use, where the
  // preview shader's uniform and the .lmc bake each ask for linear (app_panels.cpp, app.cpp).
  jr["background"] = { r.background[0], r.background[1], r.background[2] };
  // sRGB and verbatim, for exactly the reasons the paragraph above gives for "background".
  jr["paper"] = { r.paper[0], r.paper[1], r.paper[2] };
  jr["ray_color"] = { r.ray_color[0], r.ray_color[1], r.ray_color[2] };
  jr["exposure_offset"] = r.exposure_offset;
  jr["ev_mode"] = kEvModeJsonNames[r.ev_mode];
  jr["tone"] = kToneJsonNames[r.tone];
  jr["globe_back_fade"] = r.globe_back_fade;
  jr["display_mode"] = kDisplayModeJsonNames[r.display_mode];
  return jr;
}

RenderConfig ParseRendererFromGuiJson(const json& jr) {
  RenderConfig r;
  // The three string/index-mapped fields below route their fallback through the SAME name/value
  // table the serializer writes with, so the absent-key default is RenderConfig's default rather
  // than a spelling of it that has to be kept in step by hand.
  r.lens_type = LensTypeFromString(jr.value("lens_type", kLensTypeJsonNames[RenderConfig{}.lens_type]));
  r.fov = jr.value("fov", RenderConfig{}.fov);
  r.elevation = jr.value("elevation", RenderConfig{}.elevation);
  r.azimuth = jr.value("azimuth", RenderConfig{}.azimuth);
  r.roll = jr.value("roll", RenderConfig{}.roll);
  r.sim_resolution_index =
      SimResolutionIndexFromValue(jr.value("sim_resolution", kSimResolutions[RenderConfig{}.sim_resolution_index]));
  std::string vis_str = jr.value("visible", kVisibleJsonNames[RenderConfig{}.visible]);
  if (vis_str == "front") {
    r.visible = kVisibleFull;
    r.front = true;
  } else {
    r.visible = VisibleFromString(vis_str);
    r.front = jr.value("front", RenderConfig{}.front);
  }
  // sRGB in, sRGB out — see the note at the writer (SerializeRendererToGuiJson). No conversion
  // here: the value the picker produced is the value this field holds and the value the key
  // carries, and the sRGB->linear step happens at the point of use instead (the shader uniform in
  // app_panels.cpp, the .lmc bake in app.cpp).
  if (jr.contains("background") && jr["background"].is_array() && jr["background"].size() == 3) {
    for (int i = 0; i < 3; i++)
      r.background[i] = jr["background"][i].get<float>();
  }
  // sRGB in, sRGB out, same as "background" above. A missing key keeps RenderConfig's own default
  // (white), which is what makes a .lmc written before this key loads unchanged.
  if (jr.contains("paper") && jr["paper"].is_array() && jr["paper"].size() == 3) {
    for (int i = 0; i < 3; i++)
      r.paper[i] = jr["paper"][i].get<float>();
  }
  if (jr.contains("ray_color") && jr["ray_color"].is_array() && jr["ray_color"].size() == 3) {
    for (int i = 0; i < 3; i++)
      r.ray_color[i] = jr["ray_color"][i].get<float>();
  }
  r.exposure_offset = jr.value("exposure_offset", RenderConfig{}.exposure_offset);
  r.ev_mode = EvModeFromString(jr.value("ev_mode", kEvModeJsonNames[RenderConfig{}.ev_mode]));
  r.tone = ToneFromString(jr.value("tone", kToneJsonNames[RenderConfig{}.tone]));
  // A missing key keeps the default (0, near side only), which is how a .lmc written before the
  // field loads unchanged. Clamped like core's own parser: a negative range has no meaning.
  r.globe_back_fade = std::max(0.0f, jr.value("globe_back_fade", RenderConfig{}.globe_back_fade));
  r.display_mode = DisplayModeFromString(jr.value("display_mode", kDisplayModeJsonNames[RenderConfig{}.display_mode]));
  // Older .lmc payloads carry an "adaptive_brightness_mode" key; nlohmann's value(...) ignores
  // unknown keys, so no migration code is needed — the field becomes a silent no-op.
  return r;
}

// ========== GUI JSON Filter Helper ==========
// Shared between new-format and old-format .lmc deserialization paths.
//
// Two on-disk shapes are read:
//   - v=3 (SoP schema migration): filter carries "summands" (array
//     of canonical AND-grammar text rows) → parsed into a full SumOfProducts.
//   - v=1/v=2 (legacy): a `type` discriminator ("raypath"/"entry_exit"; missing
//     defaults to "raypath"). Read losslessly and UPGRADED to a SoP via the
//     canonical DocumentLegacyRaypath / DocumentLegacyEntryExit converters (';' fan-out
//     for raypath, single EE row otherwise).

// Count of filters dropped on load because the file described no predicate for them (see
// NoFilterIfNoPredicate). Consumed + reset by TakeFilterNoPredicateDowngradeCount(), the same shape
// as g_shape_dist_downgrade_count above and for the same reason: GUI file loading is single-
// threaded, so a TU-local counter beats threading an accumulator through every parse call site.
static int g_filter_no_predicate_downgrade_count = 0;

int TakeFilterNoPredicateDowngradeCount() {
  int n = g_filter_no_predicate_downgrade_count;
  g_filter_no_predicate_downgrade_count = 0;
  return n;
}

// Count of raypath texts rewritten off the retired ',' connector on load. Same TU-local counter
// shape and same call discipline as the two above.
static int g_raypath_comma_migrated_count = 0;

int TakeRaypathCommaMigratedCount() {
  int n = g_raypath_comma_migrated_count;
  g_raypath_comma_migrated_count = 0;
  return n;
}

// Count of `summands` rows dropped on load because the text was not a valid filter expression (an
// empty face-path token such as "3--5", a face number no crystal has, a malformed entry:/exit:/len:
// factor). Same TU-local counter shape as the three above, and the same "drain once before a load
// to discard any stale count, read again after it" discipline the Shape / FilterNoPredicate pair
// follows in DoOpen -- this is a third member of that family, not a new concept.
static int g_invalid_summand_row_count = 0;

int TakeInvalidSummandRowCount() {
  int n = g_invalid_summand_row_count;
  g_invalid_summand_row_count = 0;
  return n;
}

// The single place that decides both "how is a legacy ',' rewritten" and "does that count". Both
// readers below need the pair, and they need the same answer; a second spelling of it is a second
// thing to keep in sync. The two call sites keep their own downstream construction (a SummandText
// row vs a DocumentLegacyRaypath fan-out) — those are different types and do not belong in here.
std::string MigrateAndCountRaypathComma(const std::string& text) {
  std::string migrated = MigrateDocumentComma(text);
  if (migrated != text) {
    ++g_raypath_comma_migrated_count;
  }
  return migrated;
}

// The single disposition point for "the file's filter object states no predicate".
//
// Both readers below can end there — a v3 `summands` array that yields no rows (either because the
// array was empty, or because every row in it was refused by the syntax gate in the reader below),
// and a legacy form whose `raypath_text` is absent or empty (including an unknown/removed `type`
// that falls through to the raypath arm). Both used to answer it by writing a 1-row / 1-factor SoP
// holding an empty RaypathParams. That shape is NOT "no filter": a row carrying a factor whose text
// is empty is the editor's match-all and commits as core's `none`, so under filter_out the entry
// excluded every ray and the render was black, with nothing on screen saying why. Under filter_in
// it admitted everything, so the same shape was harmless there — the harm is asymmetric in
// `action`, while having no filter at all is harmless under both.
//
// Removing the predicate rather than picking a value for it is the disposition the load-degrade
// contract settled on for a filter the GUI's own format left underspecified. Returning
// std::nullopt rather than an empty-param FilterConfig is what keeps it from having to be
// re-decided at each call site: there is no "forgot to check" spelling of the caller.
static std::optional<FilterConfig> NoFilterIfNoPredicate(FilterConfig f) {
  if (f.param.empty()) {
    ++g_filter_no_predicate_downgrade_count;
    GUI_LOG_WARNING("[FileIO] Filter '{}' describes no rule; loading the entry without a filter.", f.name);
    return std::nullopt;
  }
  return f;
}

std::optional<FilterConfig> ParseFilterFromGuiJson(const json& jf) {
  FilterConfig f;
  f.name = jf.value("name", FilterConfig{}.name);
  auto action_str = jf.value("action", FilterActionToString(FilterConfig{}.action));
  f.action = (action_str == "filter_out") ? 1 : 0;
  f.sym_p = jf.value("sym_p", FilterConfig{}.sym_p);
  f.sym_b = jf.value("sym_b", FilterConfig{}.sym_b);
  f.sym_d = jf.value("sym_d", FilterConfig{}.sym_d);

  // New sum-of-products form: reconstruct each SummandText from its canonical
  // text (factors are a parse cache derived from text).
  if (jf.contains("summands") && jf["summands"].is_array()) {
    SumOfProducts sop;
    for (const auto& js : jf["summands"]) {
      // v7 stored {text, group}; only the predicate survives the retired fold metadata.
      const auto* text_value = &js;
      if (js.is_object() && js.contains("text")) {
        text_value = &js["text"];
      }
      if (!text_value->is_string()) {
        GUI_LOG_WARNING("[FileIO] Filter summands entry has no string text; skipping row.");
        continue;
      }
      std::string text = MigrateAndCountRaypathComma(text_value->get<std::string>());
      // The load path's syntax gate, and the only one this row ever meets. ParseDocumentSummand below
      // is deliberately tolerant -- it skips what it cannot read so a half-typed row in the editor
      // still shows the part that parses -- and the editor pairs that tolerance with
      // ValidateSummandText on its OK button. This reader had the tolerance and not the pairing, so
      // a row spelling an empty face-path token ("3--5", "-3-5", "3-5-") came back as the path 3-5:
      // a path that looks entirely reasonable and is not the one the file states, with nothing said
      // about it. Validating here is what pairs them, using the editor's own validator rather than
      // a second spelling of "what is a legal row".
      //
      // The judgement is local (`state != DocumentValidation::kValid`) rather than
      // edit_modal_rules.hpp's SummandRowBlocksCommit: that function answers "may the OK button be
      // pressed", which happens to agree here but is a different question asked in a different
      // language. kIncomplete is refused alongside kInvalid -- in the editor it means "still
      // typing", but a file is not still typing.
      //
      // kind = PYRAMID because this call site has no crystal in hand and the pyramid legal-face set
      // is the union over every kind (see raypath_validation.cpp), i.e. the widest baseline
      // available. PRISM would refuse face numbers that are legal on a pyramid.
      const DocumentValidation v = ValidateDocumentSummand(text);
      if (v.state != DocumentValidation::kValid) {
        ++g_invalid_summand_row_count;
        // kIncomplete carries no message: in the editor it is not an error, only a row the user has
        // not finished, so there is nothing to say to them yet. Here it is a finished file that ends
        // or starts on a separator, and a log line reading "(...)" would name no reason at all.
        const std::string reason = !v.message.empty() ? v.message :
                                                        (v.state == DocumentValidation::kIncomplete ?
                                                             std::string("the row starts or ends on a path separator") :
                                                             std::string("invalid"));
        GUI_LOG_WARNING("[FileIO] Filter '{}' row \"{}\" is not a valid filter expression ({}); skipping row.", f.name,
                        text, reason);
        continue;
      }
      FilterParticipation participation;
      if (js.is_object()) {
        participation.enabled = js.value("enabled", true);
        participation.solo = js.value("solo", false);
        participation.restore_enabled = js.value("restore_enabled", false);
      }
      sop.push_back(SummandText{ text, ParseDocumentSummand(text), participation });
    }
    // An empty summands array is not a valid state, and the disposition is the one at the bottom
    // of this function: no predicate means no filter. It used to be backfilled here with a 1-row /
    // 1-factor empty-raypath SoP, which is the editor's match-all — see the return below.
    f.param = std::move(sop);
    return NoFilterIfNoPredicate(std::move(f));
  }

  // Legacy type-discriminated form → upgrade to SoP.
  std::string type = jf.value("type", "raypath");
  if (type == "entry_exit") {
    // Prefer text fields (post-text-field schema); fall
    // back to legacy v2 int "entry" / "exit" for older .lmc files. An int
    // 0 → empty string keeps the user-visible "no value typed yet" state
    // distinguishable from "user typed 0".
    EntryExitParams p;
    if (jf.contains("entry_text")) {
      p.entry_text = jf.value("entry_text", EntryExitParams{}.entry_text);
    } else if (jf.contains("entry")) {
      int v = jf.value("entry", 0);
      p.entry_text = (v == 0) ? std::string{} : std::to_string(v);
    }
    if (jf.contains("exit_text")) {
      p.exit_text = jf.value("exit_text", EntryExitParams{}.exit_text);
    } else if (jf.contains("exit")) {
      int v = jf.value("exit", 0);
      p.exit_text = (v == 0) ? std::string{} : std::to_string(v);
    }
    // Length-mode trio: missing in pre-uplift .lmc files; defaults keep the
    // old "no constraint" behaviour. length_mode is clamped to [0,3] so a
    // corrupt value does not crash the UI Combo.
    p.length_mode = jf.value("length_mode", EntryExitParams{}.length_mode);
    if (p.length_mode < 0 || p.length_mode > 3) {
      p.length_mode = 0;
    }
    p.min_len = jf.value("min_len", EntryExitParams{}.min_len);
    p.max_len = jf.value("max_len", EntryExitParams{}.max_len);
    if (p.min_len < 1) {
      p.min_len = 1;
    }
    if (p.max_len < 1) {
      p.max_len = 1;
    }
    f.param = DocumentLegacyEntryExit(p);
  } else {
    if (type != "raypath") {
      GUI_LOG_WARNING("[FileIO] Unknown filter type '{}', defaulting to raypath", type);
    }
    // DocumentLegacyRaypath splits ';' multi-segment sugar into canonical OR rows.
    f.param = DocumentLegacyRaypath(
        RaypathParams{ MigrateAndCountRaypathComma(jf.value("raypath_text", RaypathParams{}.raypath_text)) });
  }
  return NoFilterIfNoPredicate(std::move(f));
}


void ResetRaypathCommaMigrationCount() {
  g_raypath_comma_migrated_count = 0;
}
int RaypathCommaMigrationCount() {
  return g_raypath_comma_migrated_count;
}

static json ProjectJson(const SceneDocument& state) {
  json root;

  if (state.exclusive_colors) {
    root["exclusive_colors"] = ExclusiveColorsJson(state, true);
    root["next_population"] = state.next_entry_id;
  }
  // Inline values remain readable by older projects. Optional link keys preserve pool identity;
  // without them old inline entries remain independent even when their values happen to match.
  root["layers"] = json::array();
  int ser_crystal_id = 1;
  int ser_filter_id = 1;
  std::map<int, int> crystal_links, filter_links;
  for (auto& layer : state.layers) {
    json jl;
    jl["prob"] = layer.probability;
    jl["entries"] = json::array();
    for (auto& entry : layer.entries) {
      json je;
      je["crystal"] = SerializeCrystal(state.crystals[entry.crystal_id], ser_crystal_id++);
      je["crystal_link"] =
          crystal_links.emplace(entry.crystal_id, static_cast<int>(crystal_links.size())).first->second;
      je["proportion"] = entry.proportion;
      je["enabled"] = entry.enabled;
      if (state.exclusive_colors && entry.PopulationId())
        je["population"] = entry.PopulationId();
      if (entry.filter_id) {
        auto filter = SerializeFilterForGui(state.filters[*entry.filter_id], ser_filter_id);
        const auto& rows = filter.at("summands");
        if (!rows.empty()) {
          je["filter"] = std::move(filter);
          ++ser_filter_id;
          je["filter_link"] =
              filter_links.emplace(*entry.filter_id, static_cast<int>(filter_links.size())).first->second;
        }
      }
      jl["entries"].push_back(je);
    }
    root["layers"].push_back(jl);
  }

  if (state.LegacyColors()) {
    // Like the layer records, use the file's crystal links, not sparse in-memory pool handles.
    // Keep inactive predicate text and empty classes editable, without running an engine export.
    json classes = json::array();
    for (const auto& cls : state.raypath_color) {
      json refs = json::array();
      for (const auto& ref : cls.match) {
        const auto link = crystal_links.find(ref.crystal_pool_id);
        refs.push_back({ { "layer", ref.layer_idx },
                         { "crystal_link", link == crystal_links.end() ? -1 : link->second },
                         { "whole", ref.match_all },
                         { "predicate", ref.predicate_text },
                         { "p", ref.sym_p },
                         { "b", ref.sym_b },
                         { "d", ref.sym_d } });
      }
      classes.push_back({ { "match", std::move(refs) },
                          { "combine", cls.combine },
                          { "visible", cls.visible },
                          { "solo", cls.solo },
                          { "rank", cls.z_order },
                          { "color", { cls.color[0], cls.color[1], cls.color[2] } } });
    }
    root["legacy_colors"] = { { "mode", state.raypath_color_mode }, { "classes", std::move(classes) } };
  }

  // Sun
  json sun;
  sun["altitude"] = state.sun.altitude;
  sun["diameter"] = state.sun.diameter;
  if (state.sun.spectrum_index == kCustomSpectrumIndex && !state.sun.custom_spectrum.empty()) {
    // "custom" sentinel (lowercase, distinct from preset names) + parallel array field.
    sun["spectrum"] = "custom";
    sun["custom_spectrum"] = WlWeightArrayToJson(state.sun.custom_spectrum);
  } else if (state.sun.spectrum_index >= 0 && state.sun.spectrum_index < kSpectrumCount) {
    sun["spectrum"] = kSpectrumNames[state.sun.spectrum_index];
  } else {
    sun["spectrum"] = "D65";
  }
  if (!state.sun.custom_spectrum.empty()) {
    sun["custom_spectrum"] = WlWeightArrayToJson(state.sun.custom_spectrum);
  }
  root["sun"] = sun;
  root["use_lamp"] = state.use_lamp;
  const auto& l = state.lamp;
  root["lamp"] = { { "eye_height", l.eye_height },
                   { "altitude", l.altitude },
                   { "distance", l.distance },
                   { "radius", l.radius },
                   { "beam_enabled", l.beam_enabled },
                   { "aim_at_observer", l.aim_at_observer },
                   { "beam_half_angle", l.beam_half_angle },
                   { "beam_tilt", l.beam_tilt },
                   { "beam_azimuth", l.beam_azimuth },
                   { "has_z_min", l.has_z_min },
                   { "z_min", l.z_min },
                   { "has_z_max", l.has_z_max },
                   { "z_max", l.z_max },
                   { "range", l.range },
                   { "extinction_per_km", l.extinction_per_km },
                   { "spectrum", l.spectrum_index == kCustomSpectrumIndex ?
                                     "custom" :
                                     kSpectrumNames[std::clamp(l.spectrum_index, 0, kSpectrumCount - 1)] },
                   { "custom_spectrum", WlWeightArrayToJson(l.custom_spectrum) } };

  // Sim
  json sim;
  sim["ray_num_millions"] = state.sim.ray_num_millions;
  sim["max_hits"] = state.sim.max_hits;
  sim["infinite"] = state.sim.infinite;
  sim["ray_allocation"] = RayAllocationJsonName(state.sim.ray_allocation_adaptive);
  root["sim"] = sim;

  // Renderer (copy model: single renderer embedded directly)
  root["renderer"] = SerializeRendererForGui(state.renderer);

  // Aspect ratio (view preference)
  auto preset_idx = static_cast<int>(state.aspect_preset);
  root["aspect_ratio"] = kAspectPresetJsonNames[preset_idx];
  root["aspect_portrait"] = state.aspect_portrait;

  // Background image overlay
  root["bg_path"] = PathToU8(state.bg_path);
  root["bg_show"] = state.bg_show;
  root["bg_alpha"] = state.bg_alpha;
  root["bg_offset_x"] = state.bg_offset_x;
  root["bg_offset_y"] = state.bg_offset_y;
  root["bg_scale"] = state.bg_scale;

  // Auxiliary line overlay (line / label visibility split since the line/label split).
  // Old key `overlay_<x>` (single visibility) is no longer written; readers fall back to it
  // when the new keys are absent.
  root["overlay_horizon_line"] = state.show_horizon_line;
  root["overlay_horizon_label"] = state.show_horizon_label;
  root["overlay_grid_line"] = state.show_grid_line;
  root["overlay_grid_label"] = state.show_grid_label;
  root["overlay_sun_circles_line"] = state.show_sun_circles_line;
  root["overlay_sun_circles_label"] = state.show_sun_circles_label;
  root["overlay_sun_circle_angles"] = state.sun_circle_angles;
  root["overlay_horizon_color"] = { state.horizon_color[0], state.horizon_color[1], state.horizon_color[2] };
  root["overlay_grid_color"] = { state.grid_color[0], state.grid_color[1], state.grid_color[2] };
  root["overlay_sun_circles_color"] = { state.sun_circles_color[0], state.sun_circles_color[1],
                                        state.sun_circles_color[2] };
  root["overlay_horizon_alpha"] = state.horizon_alpha;
  root["overlay_grid_alpha"] = state.grid_alpha;
  root["overlay_sun_circles_alpha"] = state.sun_circles_alpha;
  // The view circles: the sun circles' keys with the family's own prefix, plus the fold state of
  // the section that holds them (a view preference like markers_section_open below).
  root["overlay_view_dist_line"] = state.show_view_dist_line;
  root["overlay_view_dist_label"] = state.show_view_dist_label;
  root["overlay_view_dist_angles"] = state.view_dist_angles;
  root["overlay_view_dist_color"] = { state.view_dist_color[0], state.view_dist_color[1], state.view_dist_color[2] };
  root["overlay_view_dist_alpha"] = state.view_dist_alpha;
  root[kAngularDistSectionOpenKey] = state.angular_dist_section_open;
  // The reference-point markers: THREE FLAT KEYS PER MARKER, not one array key holding six
  // objects. The shape is forced by what reads this document downstream — defaults_diff.cpp walks
  // it into the personal-defaults panel and treats an ARRAY AS ONE LEAF (see its header), so an
  // "overlay_markers" array would collapse the whole family into a single unencodable row that
  // field_editor_registry.cpp cannot offer an editor for, silently making six colours and twelve
  // switches read-only. Flat leaves keep each one its own editable row, exactly as the
  // zenith/nadir pair these generalize already had.
  //
  // Every key here is spelled by MarkerFieldKey, which the reader below and the editor registry
  // also call; there is no literal "overlay_marker_sun_color" anywhere in the tree.
  for (int i = 0; i < kDocumentMarkerCount; ++i) {
    root[MarkerFieldKey(i, MarkerKeyPart::kLine)] = state.markers[i].show;
    root[MarkerFieldKey(i, MarkerKeyPart::kLabel)] = state.markers[i].label;
    root[MarkerFieldKey(i, MarkerKeyPart::kColor)] = { state.markers[i].color[0], state.markers[i].color[1],
                                                       state.markers[i].color[2] };
  }
  root[kMarkersAlphaKey] = state.markers_alpha;
  root[kMarkersRadiusKey] = state.markers_radius_px;
  root[kMarkersSectionOpenKey] = state.markers_section_open;
  root["overlay_lens_border_line"] = state.show_lens_border_line;
  root["overlay_lens_border_color"] = { state.lens_border_color[0], state.lens_border_color[1],
                                        state.lens_border_color[2] };
  root["overlay_lens_border_alpha"] = state.lens_border_alpha;

  // Panel state
  root["right_panel_collapsed"] = state.right_panel_collapsed;
  // JSON key deliberately keeps the old spelling while the member is modal_layout_compact;
  // see SceneDocument::modal_layout_compact for why (zero-migration read of existing .lmc files).
  root["modal_layout_vertical"] = state.modal_layout_compact;

  // Schema version. v=2 added the filter `type` discriminator; v=3
  // (SoP schema migration) replaces the per-filter degenerate form
  // with the full sum-of-products "summands" array. v=4 retires the ',' raypath-token
  // connector: a ',' inside a raypath token is rejected by the validator, and one found on
  // load is rewritten to '-' (see MigrateDocumentComma). Loader is tolerant of
  // older forms (v=1/v=2/v=3 all still migrate correctly), so this is a soft signal, not a
  // load gate — the binary version header is the actual gate (see §2.7).
  //
  // The constant carries the coupling note with the overlay's own independent counter; read it
  // (file_io.hpp) before bumping this.
  root["schema_version"] = kGuiStateSchemaVersion;
  // The product version that wrote this document -- pure provenance for the person opening the
  // file next to another build's; ignored on load and never a dispatch key. Like schema_version
  // it is not a SceneDocument field a user can set, so it must stay listed in
  // kDiffEngineExcludedRootKeys (defaults_diff.hpp): drop it from that table and the Settings
  // panel grows a "difference" row reading "this build vs. the build that saved the file".
  root["app_version"] = ProjectWriterVersion();

  return root;
}

std::string SerializeGuiStateJson(const SceneDocument& state) {
  return ProjectJson(state).dump(2);
}

std::string ProjectBaseline(const SceneDocument& state) {
  try {
    auto root = ProjectJson(state);
    // Revert intentionally retires allocated IDs. Keep all actual IDs and bindings
    // in the comparison, and still write the high-water mark on every real save.
    root.erase("next_population");
    return root.dump();
  } catch (const json::exception&) {
    return {};  // Never authorize discarding an unencodable edit.
  }
}


// ========== Full SceneDocument JSON Deserialization ==========

bool DeserializeGuiStateJson(const std::string& json_str, SceneDocument& out_state) try {
  json root;
  try {
    root = json::parse(json_str);
  } catch (...) {
    return false;
  }

  SceneDocument state;
  if (root.contains("exclusive_colors")) {
    state.next_entry_id = root.at("next_population").get<uint64_t>();
  }
  // Absent project fields retain the historical wire default, not the new-scene seed.
  state.lamp.extinction_per_km = 0;
  ResetRaypathCommaMigrationCount();

  // Link keys describe identity, not value equality. Legacy inline files without them retain
  // independent entries. Conflicting definitions of one link are rejected, never first-wins.
  if (root.contains("layers") && root["layers"].is_array()) {
    std::map<int, int> crystal_links, filter_links;
    for (auto& jl : root["layers"]) {
      Layer layer;
      layer.probability = jl.value("prob", Layer{}.probability);
      if (jl.contains("entries") && jl["entries"].is_array()) {
        for (auto& je : jl["entries"]) {
          EntryCard entry;
          // The GUI-native form inlines each crystal in its entry and carries no id, so the warning
          // names it by where it sits instead. A refused crystal (no `type`) lands in the same place
          // an entry with no inline crystal at all does: a default pool slot, so entry.crystal_id
          // stays valid. The document said nothing usable about this crystal either way.
          entry.crystal_id = state.crystals.NextKey();
          std::optional<CrystalConfig> inline_crystal;
          if (je.contains("crystal")) {
            inline_crystal = ParseCrystal(je["crystal"], "layer " + std::to_string(state.layers.size()) + " entry " +
                                                             std::to_string(layer.entries.size()) + "'s crystal");
          }
          if (je.contains("crystal_link")) {
            if (!je["crystal_link"].is_number_integer()) {
              return false;
            }
            const int link = je.at("crystal_link").get<int>();
            if (link < 0 || !inline_crystal) {
              return false;
            }
            const auto [it, inserted] = crystal_links.emplace(link, entry.crystal_id);
            if (!inserted) {
              if (state.crystals[it->second] != *inline_crystal) {
                return false;
              }
              entry.crystal_id = it->second;
            } else {
              state.crystals.push_back(*std::move(inline_crystal));
            }
          } else if (inline_crystal) {
            state.crystals.push_back(*std::move(inline_crystal));
          } else {
            state.crystals.emplace_back();
          }
          entry.proportion = je.value("proportion", EntryCard{}.proportion);
          // Absent key = a document written before the toggle existed; those entries all
          // participated, which is exactly EntryCard{}.enabled.
          entry.enabled = je.value("enabled", EntryCard{}.enabled);
          if (je.contains("filter") && !je["filter"].is_null()) {
            // nullopt = the file's filter object stated no predicate, so the entry gets no filter
            // and nothing enters the pool (NoFilterIfNoPredicate). Same end state as an entry whose
            // file carried no "filter" key at all, which is what the document actually says.
            if (std::optional<FilterConfig> fc = ParseFilterFromGuiJson(je["filter"])) {
              entry.filter_id = state.filters.NextKey();
              if (je.contains("filter_link")) {
                if (!je["filter_link"].is_number_integer()) {
                  return false;
                }
                const int link = je.at("filter_link").get<int>();
                if (link < 0) {
                  return false;
                }
                const auto [it, inserted] = filter_links.emplace(link, *entry.filter_id);
                if (!inserted) {
                  if (!(state.filters[it->second] == *fc)) {
                    return false;
                  }
                  entry.filter_id = it->second;
                } else {
                  state.filters.push_back(*std::move(fc));
                }
              } else {
                state.filters.push_back(*std::move(fc));
              }
            }
          }
          if (je.contains("filter_link") && !entry.filter_id) {
            return false;
          }
          layer.entries.push_back(entry);
        }
      }
      state.layers.push_back(layer);
    }
    if (root.contains("legacy_colors")) {
      if (root.contains("exclusive_colors"))
        return false;
      const auto& legacy = root.at("legacy_colors");
      state.raypath_color_mode = legacy.at("mode").get<int>();
      for (const auto& item : legacy.at("classes")) {
        auto& cls = state.raypath_color.emplace_back();
        cls.combine = item.at("combine").get<int>();
        cls.z_order = item.at("rank").get<int>();
        cls.visible = item.at("visible").get<bool>();
        cls.solo = item.at("solo").get<bool>();
        for (int k = 0; k < 3; ++k)
          cls.color[k] = item.at("color").at(k).get<float>();
        for (const auto& atom : item.at("match")) {
          auto& ref = cls.match.emplace_back();
          const int link = atom.at("crystal_link").get<int>();
          ref.crystal_pool_id = link < 0 ? -1 : crystal_links.at(link);
          ref.layer_idx = atom.at("layer").get<int>();
          ref.match_all = atom.at("whole").get<bool>();
          ref.predicate_text = atom.at("predicate").get<std::string>();
          ref.sym_p = atom.at("p").get<bool>();
          ref.sym_b = atom.at("b").get<bool>();
          ref.sym_d = atom.at("d").get<bool>();
        }
      }
    }
  } else if (root.contains("crystals") && root.contains("scattering")) {
    // Legacy v1 .lmc format: pool-shaped already (top-level crystals/filters
    // arrays, scattering entries reference by id). Dedupe by source id so
    // entries that share crystal_id collapse to the same pool slot.
    std::map<int, CrystalConfig> crystal_map;
    if (root["crystals"].is_array()) {
      for (auto& jc : root["crystals"]) {
        ParseCrystalIntoMap(jc, crystal_map);
      }
    }
    std::map<int, FilterConfig> filter_map;
    if (root.contains("filters") && root["filters"].is_array()) {
      for (auto& jf : root["filters"]) {
        int id = jf.value("id", 0);
        // A pool filter that states no predicate is simply not put in the map: the consuming
        // entries below look it up by `filter_map.count(filter_id)` and leave their filter_id unset
        // when it is absent, so they land in the same "no filter" state the v2 arm above produces.
        if (std::optional<FilterConfig> fc = ParseFilterFromGuiJson(jf)) {
          filter_map[id] = *std::move(fc);
        }
      }
    }
    if (root["scattering"].is_array()) {
      std::map<int, int> crystal_id_to_pool;
      std::map<int, int> filter_id_to_pool;
      for (auto& jl : root["scattering"]) {
        Layer layer;
        layer.probability = jl.value("prob", Layer{}.probability);
        if (jl.contains("entries") && jl["entries"].is_array()) {
          for (auto& je : jl["entries"]) {
            EntryCard entry;
            int crystal_id = je.value("crystal_id", -1);
            if (crystal_map.count(crystal_id)) {
              auto it = crystal_id_to_pool.find(crystal_id);
              if (it == crystal_id_to_pool.end()) {
                entry.crystal_id = state.crystals.NextKey();
                state.crystals.push_back(crystal_map[crystal_id]);
                crystal_id_to_pool.emplace(crystal_id, entry.crystal_id);
              } else {
                entry.crystal_id = it->second;
              }
            } else {
              entry.crystal_id = state.crystals.NextKey();
              state.crystals.emplace_back();
            }
            entry.proportion = je.value("proportion", EntryCard{}.proportion);
            // Same backward-compatible default as the v2 branch above. Both read paths must be
            // patched together: a document reaching the GUI through only one of them would
            // silently lose the toggle state.
            entry.enabled = je.value("enabled", EntryCard{}.enabled);
            int filter_id = je.value("filter_id", -1);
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
    }
  }

  // Sun
  if (root.contains("sun")) {
    auto& js = root["sun"];
    state.sun.altitude = js.value("altitude", SunConfig{}.altitude);
    state.sun.diameter = js.value("diameter", SunConfig{}.diameter);
    const auto spec_str = js.value("spectrum", std::string(kSpectrumNames[SunConfig{}.spectrum_index]));
    if (spec_str == "custom" && js.contains("custom_spectrum") && js["custom_spectrum"].is_array()) {
      state.sun.custom_spectrum = ParseWlWeightArray(js["custom_spectrum"]);
      state.sun.spectrum_index = state.sun.custom_spectrum.empty() ? 2 : kCustomSpectrumIndex;
    } else {
      state.sun.spectrum_index = SpectrumFromString(spec_str);
      state.sun.custom_spectrum =
          js.contains("custom_spectrum") ? ParseWlWeightArray(js["custom_spectrum"]) : std::vector<WlWeight>{};
    }
  }
  state.use_lamp = root.value("use_lamp", false);
  if (root.contains("lamp")) {
    const auto& j = root["lamp"];
    auto& l = state.lamp;
    const LampConfig d;
    const auto eye = j.find("eye_height");
    l.eye_height = eye != j.end() && eye->is_number() && std::isfinite(eye->get<double>()) &&
                           std::abs(eye->get<double>()) <= std::numeric_limits<float>::max() ?
                       eye->get<float>() :
                       d.eye_height;
    l.altitude = j.value("altitude", d.altitude);
    l.distance = j.value("distance", d.distance);
    l.radius = j.value("radius", d.radius);
    l.beam_enabled = j.value("beam_enabled", d.beam_enabled);
    l.beam_half_angle = j.value("beam_half_angle", d.beam_half_angle);
    l.beam_tilt = j.value("beam_tilt", d.beam_tilt);
    l.beam_azimuth = j.value("beam_azimuth", d.beam_azimuth);
    l.aim_at_observer = j.value("aim_at_observer", false);
    UpdateLampAim(l);
    l.has_z_min = j.value("has_z_min", d.has_z_min);
    l.z_min = j.value("z_min", d.z_min);
    l.has_z_max = j.value("has_z_max", d.has_z_max);
    l.z_max = j.value("z_max", d.z_max);
    l.range = j.value("range", d.range);
    l.extinction_per_km = j.value("extinction_per_km", 0.0f);
    const auto spec = j.value("spectrum", std::string("D65"));
    l.custom_spectrum =
        j.contains("custom_spectrum") ? ParseWlWeightArray(j["custom_spectrum"]) : std::vector<WlWeight>{};
    l.spectrum_index = spec == "custom" && !l.custom_spectrum.empty() ? kCustomSpectrumIndex : SpectrumFromString(spec);
  }

  // Sim
  if (root.contains("sim")) {
    auto& js = root["sim"];
    state.sim.ray_num_millions = js.value("ray_num_millions", SimConfig{}.ray_num_millions);
    state.sim.max_hits = js.value("max_hits", SimConfig{}.max_hits);
    state.sim.infinite = js.value("infinite", SimConfig{}.infinite);
    // A document saved before the key existed lands on SimConfig's factory value, as `infinite` and
    // `max_hits` do; no schema bump (file_io.hpp: the counter moves only when data needs migrating).
    state.sim.ray_allocation_adaptive = RayAllocationFromJsonName(
        js.value("ray_allocation", std::string(RayAllocationJsonName(SimConfig{}.ray_allocation_adaptive))));
  }

  // Renderer (copy model).
  // New format: root["renderer"] is a single object.
  // Legacy format: root["renderers"] is an array; take first element; ignore
  // selected_renderer_id/next_renderer_id (no longer meaningful).
  if (root.contains("renderer") && root["renderer"].is_object()) {
    state.renderer = ParseRendererFromGuiJson(root["renderer"]);
  } else if (root.contains("renderers") && root["renderers"].is_array() && !root["renderers"].empty()) {
    state.renderer = ParseRendererFromGuiJson(root["renderers"][0]);
  } else {
    // Neither new-format "renderer" object nor legacy "renderers" array with data found.
    // Symmetric with DeserializeFromJson's empty-render-array branch, so that malformed or
    // legacy files leave an observable trace for debugging.
    GUI_LOG_WARNING("[GUI] DeserializeGuiStateJson: no renderer key found; using default renderer");
  }

  // Aspect ratio (view preference, defaults to Free for old files)
  state.aspect_preset = AspectPresetFromString(
      root.value("aspect_ratio", kAspectPresetJsonNames[static_cast<int>(SceneDocument{}.aspect_preset)]));
  state.aspect_portrait = root.value("aspect_portrait", SceneDocument{}.aspect_portrait);

  // Background image overlay (backward compatible: missing fields use defaults)
  state.bg_path = PathFromU8(root.value("bg_path", PathToU8(SceneDocument{}.bg_path)));
  state.bg_show = root.value("bg_show", SceneDocument{}.bg_show);
  state.bg_alpha = root.value("bg_alpha", SceneDocument{}.bg_alpha);
  // Clamped on the way in, not merely on the way out of a slider. The three interactive writers
  // (the Display sliders, the modifier-drag and the modifier-wheel) each clamp what THEY produce,
  // but a value arriving from a file was produced by none of them: a hand-edited .lmc — or a
  // hand-edited user-defaults overlay, which merges through this very function — can carry
  // bg_scale = 0, and that reaches ComputeBgUvTransform as a divisor. The result is Inf/NaN UV
  // uniforms and a background of garbage pixels, with no error, no degraded path, and no way back
  // except touching the slider or reloading the image. Domains come from ConstraintFor so this
  // cannot drift from the editors' bounds — the registry stays the one home for them.
  state.bg_offset_x = ClampBackgroundOffset(root.value("bg_offset_x", SceneDocument{}.bg_offset_x));
  state.bg_offset_y = ClampBackgroundOffset(root.value("bg_offset_y", SceneDocument{}.bg_offset_y));
  state.bg_scale = ClampBackgroundScale(root.value("bg_scale", SceneDocument{}.bg_scale));

  // Auxiliary line overlay (backward compatible: legacy `overlay_<x>` key maps to
  // both line and label = legacy_value; new keys override per-axis when present).
  // Each new key falls back to the legacy key, which in turn falls back to that field's OWN
  // struct default — so the legacy key is read twice per pair rather than being latched into a
  // local seeded with a literal. That extra read is what keeps line and label independent: with
  // one shared local, whichever field seeded it would silently dictate the other's default.
  state.show_horizon_line =
      root.value("overlay_horizon_line", root.value("overlay_horizon", SceneDocument{}.show_horizon_line));
  state.show_horizon_label =
      root.value("overlay_horizon_label", root.value("overlay_horizon", SceneDocument{}.show_horizon_label));
  state.show_grid_line = root.value("overlay_grid_line", root.value("overlay_grid", SceneDocument{}.show_grid_line));
  state.show_grid_label = root.value("overlay_grid_label", root.value("overlay_grid", SceneDocument{}.show_grid_label));
  state.show_sun_circles_line =
      root.value("overlay_sun_circles_line", root.value("overlay_sun_circles", SceneDocument{}.show_sun_circles_line));
  state.show_sun_circles_label = root.value("overlay_sun_circles_label",
                                            root.value("overlay_sun_circles", SceneDocument{}.show_sun_circles_label));
  if (root.contains("overlay_sun_circle_angles") && root["overlay_sun_circle_angles"].is_array()) {
    state.sun_circle_angles.clear();
    for (const auto& v : root["overlay_sun_circle_angles"]) {
      if (v.is_number() && static_cast<int>(state.sun_circle_angles.size()) < kMaxAnnotationCircles) {
        float angle = std::clamp(v.get<float>(), 0.1f, 180.0f);
        state.sun_circle_angles.push_back(angle);
      }
    }
    std::sort(state.sun_circle_angles.begin(), state.sun_circle_angles.end());
  }
  auto read_color3 = [&root](const char* key, float* out) {
    if (root.contains(key) && root[key].is_array() && root[key].size() == 3) {
      for (int i = 0; i < 3; i++) {
        out[i] = root[key][i].get<float>();
      }
    }
  };
  read_color3("overlay_horizon_color", state.horizon_color);
  read_color3("overlay_grid_color", state.grid_color);
  read_color3("overlay_sun_circles_color", state.sun_circles_color);
  state.horizon_alpha = root.value("overlay_horizon_alpha", SceneDocument{}.horizon_alpha);
  state.grid_alpha = root.value("overlay_grid_alpha", SceneDocument{}.grid_alpha);
  state.sun_circles_alpha = root.value("overlay_sun_circles_alpha", SceneDocument{}.sun_circles_alpha);
  // The view circles. No legacy single-visibility key to fall back to — the family postdates the
  // line/label split — so each key reads straight to its own struct default. The angle list is
  // read through the same cap-and-sort the sun circles' list is: a hand-edited document past the
  // cap is truncated rather than refused, exactly as for its twin.
  state.show_view_dist_line = root.value("overlay_view_dist_line", SceneDocument{}.show_view_dist_line);
  state.show_view_dist_label = root.value("overlay_view_dist_label", SceneDocument{}.show_view_dist_label);
  if (root.contains("overlay_view_dist_angles") && root["overlay_view_dist_angles"].is_array()) {
    state.view_dist_angles.clear();
    for (const auto& v : root["overlay_view_dist_angles"]) {
      if (v.is_number() && static_cast<int>(state.view_dist_angles.size()) < kMaxAnnotationCircles) {
        state.view_dist_angles.push_back(std::clamp(v.get<float>(), 0.1f, 180.0f));
      }
    }
    std::sort(state.view_dist_angles.begin(), state.view_dist_angles.end());
  }
  read_color3("overlay_view_dist_color", state.view_dist_color);
  state.view_dist_alpha = root.value("overlay_view_dist_alpha", SceneDocument{}.view_dist_alpha);
  // Read the current key, then the legacy one (the section was "View Circles" before both
  // angular-distance families moved under one header), then the struct default; only the current
  // key is ever written back.
  state.angular_dist_section_open =
      root.value(kAngularDistSectionOpenKey,
                 root.value(kLegacyAngularDistSectionOpenKey, SceneDocument{}.angular_dist_section_open));
  // The reference-point markers, with the legacy zenith/nadir pair as the fallback source.
  //
  // WHICH SOURCE WINS is decided PER MARKER by whether this document carries that marker's own new
  // key — not by a document-level "is this an old file" verdict. The finer grain is what makes a
  // hand-edited or partially-migrated document behave: a file carrying only the new zenith keys
  // still picks up nothing spurious for the sun, and a file carrying both gets the new value for
  // the two the old keys could speak for. Everything else falls to the factory value, which is the
  // same rule every key above follows.
  {
    const SceneDocument kFactory;
    for (int i = 0; i < kDocumentMarkerCount; ++i) {
      const std::string line_key = MarkerFieldKey(i, MarkerKeyPart::kLine);
      const std::string color_key = MarkerFieldKey(i, MarkerKeyPart::kColor);
      state.markers[i].show = root.value(line_key, kFactory.markers[i].show);
      state.markers[i].label = root.value(MarkerFieldKey(i, MarkerKeyPart::kLabel), kFactory.markers[i].label);
      std::copy(std::begin(kFactory.markers[i].color), std::end(kFactory.markers[i].color),
                std::begin(state.markers[i].color));
      read_color3(color_key.c_str(), state.markers[i].color);
      // The legacy pair spoke for these two ids and no others, with ONE switch and ONE colour
      // covering both — which is why the same two values land in both entries here. `label` has no
      // legacy source at all (the old marker drew no name), so it keeps the factory false.
      const bool legacy_applies = (i == kDocumentMarkerZenith || i == kDocumentMarkerNadir) && !root.contains(line_key);
      if (legacy_applies) {
        state.markers[i].show = root.value("overlay_zenith_nadir_line", kFactory.markers[i].show);
      }
      if ((i == kDocumentMarkerZenith || i == kDocumentMarkerNadir) && !root.contains(color_key)) {
        read_color3("overlay_zenith_nadir_color", state.markers[i].color);
      }
    }
    state.markers_alpha =
        root.value(kMarkersAlphaKey, root.value("overlay_zenith_nadir_alpha", kFactory.markers_alpha));
    state.markers_radius_px =
        root.value(kMarkersRadiusKey, root.value("overlay_zenith_nadir_radius_px", kFactory.markers_radius_px));
    state.markers_section_open = root.value(kMarkersSectionOpenKey, kFactory.markers_section_open);
  }
  state.show_lens_border_line = root.value("overlay_lens_border_line", SceneDocument{}.show_lens_border_line);
  read_color3("overlay_lens_border_color", state.lens_border_color);
  state.lens_border_alpha = root.value("overlay_lens_border_alpha", SceneDocument{}.lens_border_alpha);

  // Panel state
  state.right_panel_collapsed = root.value("right_panel_collapsed", SceneDocument{}.right_panel_collapsed);
  // Old key, new member name (see the writer above). A document saved as false by a version that
  // still had the side-by-side tab layout now opens as Expanded, its closest successor.
  state.modal_layout_compact = root.value("modal_layout_vertical", SceneDocument{}.modal_layout_compact);

  // One line per load, not per rewritten row — the count is in the text. Reported here rather than
  // in each caller so that adding a caller cannot silently drop the notice; this function has
  // exactly two exits, and the other one (JSON parse failure) precedes any migration.
  if (RaypathCommaMigrationCount() > 0) {
    GUI_LOG_WARNING(
        "[FileIO] This data used the retired ',' raypath connector in {} place(s); rewritten to "
        "'-' on load (the original path is unchanged). Re-save to store the new spelling.",
        RaypathCommaMigrationCount());
  }

  if (root.contains("exclusive_colors") && !RestoreColorBindings(state, root.at("layers"), root.at("exclusive_colors")))
    return false;
  state.EnsureEntityIds();
  out_state = std::move(state);
  return true;
} catch (const std::exception& error) {
  GUI_LOG_ERROR("[FileIO] DeserializeGuiStateJson rejected malformed document data: {}", error.what());
  return false;
}


// ========== .lmc Binary File I/O ==========

// Header: 44 bytes, little-endian
// magic[4] = "LMC\0"
// version: uint32 = 1
// flags: uint32 (bit 0: has_texture)
// json_offset: uint64
// json_size: uint64
// tex_offset: uint64
// tex_size: uint64

static constexpr uint32_t kLmcMagic = 0x00434D4C;  // "LMC\0" as little-endian uint32
// v=1 → v=2 bump introduced the FilterConfig variant + per-filter `type` field.
// v=2 → v=3 bump (SoP schema migration) replaces the per-filter
// degenerate form with the sum-of-products "summands" array. v=1/v=2 files are
// still loadable (their filters upgrade to a SoP via DocumentLegacyRaypath /
// DocumentLegacyEntryExit); newer files are rejected by older binaries (they reject
// any unsupported version). The bump is mandatory: without it an old binary
// (gate=2) would pass a v=3 file's header and then silently load empty filters
// (the summands array carries no legacy `type`/`raypath_text`). .lmc is a
// GUI-internal git-ignored format with no external release contract.
//
// v=3 → v=4 bump: the texture section stopped carrying the sky colour. Up to v=3 it was baked
// with the background summed into every texel, which left the reopened document unable to receive
// the target lens's relative illumination at display time — scaling a composited texel dims the
// sky too. From v=4 the texture is the halo's radiance alone and the shader adds both, so a
// reopened document renders the picture that was on screen when it was saved. The flag below says
// which of the two a given file holds; the version bump is what stops an older binary from
// displaying a v=4 texture with no sky at all.
//
// v=4 → v=5 bump: the texture section stopped carrying an exposed 8-bit bake at all. Up to v=4 it
// was the halo's radiance multiplied by the exposure in effect at save time, clipped to [0,1] and
// quantized to sRGB bytes — which threw away every texel brighter than white, so a reopened
// document blurred across a hot spot where the live view (bilinear on the UNCLIPPED energy, then
// exposure) stayed sharp, and its EV / exposure mode / print controls could no longer re-light
// pixels whose exposure was baked in. From v=5 the section holds the unexposed linear XYZ energy
// the live preview itself uploads (LUMICE_FrameGetRawXyz's xyz_buffer, zlib-deflated float32),
// with the per-snapshot measurements that expose it, so a reopened document takes the SAME shader
// branch as a live run and "what was saved is what reopens" holds by construction rather than to
// within a threshold. The flag below says which encoding a file holds; the bump is what stops a
// v=4 binary from handing a deflate stream to the PNG decoder.
//
// v=5 → v=6 bump: the texture section's floats became float16 with one global scale. Not a
// loosening of v5's "what was saved is what reopens": the live preview's OWN GPU texture is now
// GL_RGB16F, quantized by the same codec on the same floats before upload
// (src/gui/xyz_half_codec.hpp, PreviewRenderer::UploadXyzTexture), so the file holds exactly the
// bits the screen was sampling and the byte identity still holds by construction — at half the
// bytes on disk and half the texture memory. Monte-Carlo noise is spatially white, so a lossless
// coder only ever recovered the zero pixels; the bit width was the one lever left. A v5 file is
// still read (float32, then quantized on upload like any live frame, so it shows what a v6 re-save
// of it shows); the bump is what stops a v=5 binary from inflating half the bytes it expects and
// reading them as floats.
// Choose the oldest reader that can reproduce every feature in the payload.
// v9 ignores row switches; v10 readers can silently discard legacy_colors.
static constexpr uint32_t kLmcLegacyVersion = 8;
static constexpr uint32_t kLmcExclusiveColorsVersion = 9;
static constexpr uint32_t kLmcFilterSwitchVersion = 10;
static constexpr uint32_t kLmcLegacyColorsVersion = 11;

static bool IsReadableLmcVersion(uint32_t version) {
  return version >= 1 && version <= kLmcLegacyColorsVersion;
}

static uint32_t RequiredLmcVersion(const json& root) {
  if (root.contains("legacy_colors"))
    return kLmcLegacyColorsVersion;
  for (const auto& layer : root.at("layers")) {
    for (const auto& entry : layer.at("entries")) {
      if (entry.contains("filter")) {
        const auto& rows = entry.at("filter").at("summands");
        if (std::any_of(rows.begin(), rows.end(), [](const json& row) { return row.is_object(); })) {
          return kLmcFilterSwitchVersion;
        }
      }
    }
  }
  return root.contains("exclusive_colors") ? kLmcExclusiveColorsVersion : kLmcLegacyVersion;
}

static constexpr uint32_t kLmcHeaderSize = 44;
static constexpr uint32_t kLmcFlagHasTexture = 0x1;
// Set iff the texture section holds radiance-only pixels (v >= 4). Read rather than inferred from
// the version: the version answers "what did the writer know", this answers the one question the
// display path actually asks. Absent on every v <= 3 file, which is exactly the right answer for
// them.
static constexpr uint32_t kLmcFlagTextureRadianceOnly = 0x2;
// Set iff the texture section is the v>=5 linear-XYZ float encoding (LmcXyzTextureHeader + zlib
// stream) rather than a PNG. Always set together with kLmcFlagTextureRadianceOnly — linear energy
// carries no sky by definition — but read on its own: it selects the DECODER, the other flag
// selects the display semantics, and a reader that conflated the two would have to infer one
// from the other.
static constexpr uint32_t kLmcFlagTextureXyzFloat = 0x4;
// Set iff the texture section is the v>=6 linear-XYZ float16 encoding (the same LmcXyzTextureHeader,
// its last field now the storage scale, + zlib stream of binary16 triplets). Mutually exclusive
// with kLmcFlagTextureXyzFloat — each selects its own decoder — and, like it, always set together
// with kLmcFlagTextureRadianceOnly. This is the only encoding the writer produces.
static constexpr uint32_t kLmcFlagTextureXyzHalf = 0x8;

// Layout of the v>=5 texture section: this 32-byte header, little-endian, followed by one zlib
// stream (stbi_zlib_compress's output, with header and adler32) that inflates to exactly
// `raw_byte_count` bytes of row-major XYZ triplets: width*height*3*sizeof(float) of float32 under
// kLmcFlagTextureXyzFloat (v5), width*height*3*sizeof(uint16_t) of binary16 under
// kLmcFlagTextureXyzHalf (v6) — in both cases the bytes the GPU texture was built from, byte for
// byte. Width/height are here rather than recovered from the stream because a deflate stream,
// unlike a PNG, does not know its own dimensions. The exposure fields are what SyncFromPoller
// (app.cpp) wrote into SceneDocument from the same result frame the pixels came from; a reopened
// document writes them back so ComputeMonoExposure has a non-zero denominator. Written and read
// field by field (no struct memcpy) so the on-disk layout does not depend on padding.
//
// The last 4 bytes were `reserved` (written 0u, never read) through v5 and hold the float16
// storage scale from v6 — the header now has NO spare bytes; the next field added here means
// bumping kLmcXyzTextureHeaderSize and the format version together. A v5 reader never looked at
// those bytes, and the v5 decoder below still does not, so the reuse costs nothing on either side.
static constexpr uint32_t kLmcXyzTextureHeaderSize = 32;
struct LmcXyzTextureHeader {
  uint32_t width = 0;
  uint32_t height = 0;
  float snapshot_intensity = 0.0f;
  float emitted_energy = 0.0f;
  float mono_anchor = 0.0f;
  uint32_t effective_pixels = 0;
  uint32_t raw_byte_count = 0;
  float scale = 0.0f;  // v6: ComputeXyzHalfScale over the frame; v5: the reserved 0u, unread
};

static void WriteU32(std::ofstream& out, uint32_t val) {
  out.write(reinterpret_cast<const char*>(&val), sizeof(val));
}

static void WriteU64(std::ofstream& out, uint64_t val) {
  out.write(reinterpret_cast<const char*>(&val), sizeof(val));
}

static bool ReadU32(std::ifstream& in, uint32_t& val) {
  return static_cast<bool>(in.read(reinterpret_cast<char*>(&val), sizeof(val)));
}

static bool ReadU64(std::ifstream& in, uint64_t& val) {
  return static_cast<bool>(in.read(reinterpret_cast<char*>(&val), sizeof(val)));
}

// stb_image_write callback: appends to std::vector<unsigned char>
static void StbWriteCallback(void* context, void* data, int size) {
  auto* buf = static_cast<std::vector<unsigned char>*>(context);
  auto* bytes = static_cast<unsigned char*>(data);
  buf->insert(buf->end(), bytes, bytes + size);
}

// stb's own PNG compression level. Kept at stb's default: the compressor's quality knob trades
// wall-clock for size in a hash-chain length, and this value is the one every PNG this file has
// ever written was produced under.
static constexpr int kLmcXyzZlibQuality = 8;

static void AppendU32(std::vector<unsigned char>& buf, uint32_t val) {
  unsigned char bytes[4];
  std::memcpy(bytes, &val, sizeof(val));
  buf.insert(buf.end(), bytes, bytes + sizeof(val));
}

static void AppendF32(std::vector<unsigned char>& buf, float val) {
  unsigned char bytes[4];
  std::memcpy(bytes, &val, sizeof(val));
  buf.insert(buf.end(), bytes, bytes + sizeof(val));
}

static uint32_t PeekU32(const unsigned char* p) {
  uint32_t val = 0;
  std::memcpy(&val, p, sizeof(val));
  return val;
}

static float PeekF32(const unsigned char* p) {
  float val = 0.0f;
  std::memcpy(&val, p, sizeof(val));
  return val;
}

// Encodes the v>=6 texture section (LmcXyzTextureHeader + zlib stream of binary16) into `out`.
// The quantization is xyz_half_codec.hpp's, the same call UploadXyzTexture makes on the same
// floats. Returns false when stb's compressor fails (allocation), in which case `out` is left empty.
static bool EncodeXyzHalfTextureSection(const float* xyz, int w, int h, const XyzTextureMeta& meta,
                                        std::vector<unsigned char>& out) {
  out.clear();
  const size_t component_count = static_cast<size_t>(w) * h * 3;
  const size_t raw_bytes = component_count * sizeof(uint16_t);
  if (raw_bytes > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return false;  // stb's API takes int lengths
  }
  const float scale = ComputeXyzHalfScale(xyz, component_count);
  std::vector<uint16_t> half(component_count);
  QuantizeXyzToHalf(xyz, component_count, scale, half.data());
  int zlen = 0;
  // stbi_zlib_compress reads its input only; the non-const parameter is stb's C heritage.
  unsigned char* zdata = stbi_zlib_compress(reinterpret_cast<unsigned char*>(half.data()), static_cast<int>(raw_bytes),
                                            &zlen, kLmcXyzZlibQuality);
  if (!zdata) {
    return false;
  }
  out.reserve(kLmcXyzTextureHeaderSize + static_cast<size_t>(zlen));
  AppendU32(out, static_cast<uint32_t>(w));
  AppendU32(out, static_cast<uint32_t>(h));
  AppendF32(out, meta.snapshot_intensity);
  AppendF32(out, meta.emitted_energy);
  AppendF32(out, meta.mono_anchor);
  AppendU32(out, static_cast<uint32_t>(meta.effective_pixels));
  AppendU32(out, static_cast<uint32_t>(raw_bytes));
  AppendF32(out, scale);
  out.insert(out.end(), zdata, zdata + zlen);
  std::free(zdata);  // stb_impl.cpp builds stb with the default allocator, so this is STBIW_FREE
  return true;
}

// Encodes the v>=6 texture section from bits the renderer ALREADY holds as binary16 + scale — a
// v6 document's mirror (UpdateCpuXyzHalfTextureData). The quantize step of
// EncodeXyzHalfTextureSection is absent on purpose: these bits ARE quantized, by the same codec
// at the scale riding with them, and dequantizing them just to re-quantize would rebuild the
// full-float mirror this representation exists to never create. Same header, same zlib
// discipline; a save-reopen-save cycle reproduces the same texels and the same scale (and, the
// compressor being deterministic on identical input, the same stream — though only the texels
// and metadata are the contract, per the format comment above).
static bool EncodeHeldXyzHalfTextureSection(const uint16_t* half, int w, int h, float scale, const XyzTextureMeta& meta,
                                            std::vector<unsigned char>& out) {
  out.clear();
  const size_t component_count = static_cast<size_t>(w) * h * 3;
  const size_t raw_bytes = component_count * sizeof(uint16_t);
  if (raw_bytes > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return false;  // stb's API takes int lengths
  }
  int zlen = 0;
  // stbi_zlib_compress reads its input only; the non-const parameter is stb's C heritage, and the
  // const_cast mirrors the same call above.
  unsigned char* zdata = stbi_zlib_compress(reinterpret_cast<unsigned char*>(const_cast<uint16_t*>(half)),
                                            static_cast<int>(raw_bytes), &zlen, kLmcXyzZlibQuality);
  if (!zdata) {
    return false;
  }
  out.reserve(kLmcXyzTextureHeaderSize + static_cast<size_t>(zlen));
  AppendU32(out, static_cast<uint32_t>(w));
  AppendU32(out, static_cast<uint32_t>(h));
  AppendF32(out, meta.snapshot_intensity);
  AppendF32(out, meta.emitted_energy);
  AppendF32(out, meta.mono_anchor);
  AppendU32(out, static_cast<uint32_t>(meta.effective_pixels));
  AppendU32(out, static_cast<uint32_t>(raw_bytes));
  AppendF32(out, scale);
  out.insert(out.end(), zdata, zdata + zlen);
  std::free(zdata);
  return true;
}

// The two halves both XYZ decoders share: the 32-byte header, validated, and the inflate into a
// caller-sized buffer. What differs between v5 and v6 — how many bytes a texel is and what to do
// with them once inflated — stays in the two decoders below. Every failure returns false having
// written nothing the caller keeps, so the loader's all-or-nothing contract holds through here.
static bool ParseXyzTextureHeader(const std::vector<unsigned char>& section, size_t bytes_per_component,
                                  LmcXyzTextureHeader& hdr) {
  if (section.size() < kLmcXyzTextureHeaderSize) {
    GUI_LOG_ERROR("[LMC] XYZ texture section shorter than its header ({} bytes)", section.size());
    return false;
  }
  const unsigned char* p = section.data();
  hdr.width = PeekU32(p + 0);
  hdr.height = PeekU32(p + 4);
  hdr.snapshot_intensity = PeekF32(p + 8);
  hdr.emitted_energy = PeekF32(p + 12);
  hdr.mono_anchor = PeekF32(p + 16);
  hdr.effective_pixels = PeekU32(p + 20);
  hdr.raw_byte_count = PeekU32(p + 24);
  hdr.scale = PeekF32(p + 28);

  // Dimensions bounded well below anything a preview texture reaches, so a corrupt header cannot
  // ask for a multi-gigabyte inflate buffer.
  constexpr uint32_t kMaxDim = 1u << 15;
  if (hdr.width == 0 || hdr.height == 0 || hdr.width > kMaxDim || hdr.height > kMaxDim) {
    GUI_LOG_ERROR("[LMC] XYZ texture header declares invalid dimensions {}x{}", hdr.width, hdr.height);
    return false;
  }
  const uint64_t expected_bytes = static_cast<uint64_t>(hdr.width) * hdr.height * 3 * bytes_per_component;
  if (hdr.raw_byte_count != expected_bytes || expected_bytes > static_cast<uint64_t>(std::numeric_limits<int>::max())) {
    GUI_LOG_ERROR("[LMC] XYZ texture header raw_byte_count {} does not match {}x{}x3 components of {} bytes",
                  hdr.raw_byte_count, hdr.width, hdr.height, bytes_per_component);
    return false;
  }
  if (section.size() == kLmcXyzTextureHeaderSize) {
    GUI_LOG_ERROR("[LMC] XYZ texture section has no zlib stream");
    return false;
  }
  return true;
}

static bool InflateXyzTextureStream(const std::vector<unsigned char>& section, void* dst, size_t expected_bytes) {
  const size_t zlen = section.size() - kLmcXyzTextureHeaderSize;
  if (zlen > static_cast<size_t>(std::numeric_limits<int>::max())) {
    GUI_LOG_ERROR("[LMC] XYZ texture zlib stream too long ({} bytes)", zlen);
    return false;
  }
  const int inflated = stbi_zlib_decode_buffer(static_cast<char*>(dst), static_cast<int>(expected_bytes),
                                               reinterpret_cast<const char*>(section.data() + kLmcXyzTextureHeaderSize),
                                               static_cast<int>(zlen));
  if (inflated < 0 || static_cast<size_t>(inflated) != expected_bytes) {
    GUI_LOG_ERROR("[LMC] XYZ texture zlib stream inflated to {} bytes, expected {}", inflated, expected_bytes);
    return false;
  }
  return true;
}

static void FillXyzTexture(const LmcXyzTextureHeader& hdr, std::vector<float>&& xyz, LmcTexture& tex) {
  tex.width = static_cast<int>(hdr.width);
  tex.height = static_cast<int>(hdr.height);
  tex.mode = TextureMode::kXyz;
  tex.xyz = std::move(xyz);
  tex.xyz_half.clear();
  tex.xyz_half_scale = 0.0f;
  tex.meta.snapshot_intensity = hdr.snapshot_intensity;
  tex.meta.emitted_energy = hdr.emitted_energy;
  tex.meta.mono_anchor = hdr.mono_anchor;
  tex.meta.effective_pixels = static_cast<int>(hdr.effective_pixels);
}

static void FillXyzHalfTexture(const LmcXyzTextureHeader& hdr, std::vector<uint16_t>&& half, float scale,
                               LmcTexture& tex) {
  tex.width = static_cast<int>(hdr.width);
  tex.height = static_cast<int>(hdr.height);
  tex.mode = TextureMode::kXyz;
  tex.xyz.clear();
  tex.xyz_half = std::move(half);
  tex.xyz_half_scale = scale;
  tex.meta.snapshot_intensity = hdr.snapshot_intensity;
  tex.meta.emitted_energy = hdr.emitted_energy;
  tex.meta.mono_anchor = hdr.mono_anchor;
  tex.meta.effective_pixels = static_cast<int>(hdr.effective_pixels);
}

// Decodes a v5 (float32) texture section into `tex`. Read-only compatibility: no writer produces
// this any more. The floats go to the caller as they were stored; the upload quantizes them
// exactly as it quantizes a live frame, so the picture is the one a v6 re-save of this file
// shows.
static bool DecodeXyzFloatTextureSection(const std::vector<unsigned char>& section, LmcTexture& tex) {
  LmcXyzTextureHeader hdr;
  if (!ParseXyzTextureHeader(section, sizeof(float), hdr)) {
    return false;
  }
  std::vector<float> xyz(static_cast<size_t>(hdr.width) * hdr.height * 3);
  if (!InflateXyzTextureStream(section, xyz.data(), xyz.size() * sizeof(float))) {
    return false;
  }
  FillXyzTexture(hdr, std::move(xyz), tex);
  return true;
}

// Decodes a v>=6 (float16 + scale) texture section into `tex` — as the half bits and the scale
// they were stored with, NOT dequantized to float: the file's own bits are the document's
// complete source from here on. The upload consumes them directly
// (PreviewRenderer::UploadXyzHalfTexture), so a reopened document's GPU texture is bit-identical
// to the live frame's without the load ever building a full-float mirror (+384 MiB at
// 8192x4096) or re-quantizing anything. Consumers that genuinely need linear values (the
// recovery ladder's downgrade) read them out one bounded row at a time
// (DowngradeXyzHalfPlaneBounded) instead of through a whole-frame expansion.
static bool DecodeXyzHalfTextureSection(const std::vector<unsigned char>& section, LmcTexture& tex) {
  LmcXyzTextureHeader hdr;
  if (!ParseXyzTextureHeader(section, sizeof(uint16_t), hdr)) {
    return false;
  }
  if (!(hdr.scale > 0.0f) || !std::isfinite(hdr.scale)) {
    GUI_LOG_ERROR("[LMC] XYZ float16 texture header declares invalid scale {}", hdr.scale);
    return false;
  }
  const size_t component_count = static_cast<size_t>(hdr.width) * hdr.height * 3;
  std::vector<uint16_t> half(component_count);
  if (!InflateXyzTextureStream(section, half.data(), component_count * sizeof(uint16_t))) {
    return false;
  }
  FillXyzHalfTexture(hdr, std::move(half), hdr.scale, tex);
  return true;
}

ProjectSaveResult SaveLmcFile(const std::filesystem::path& path, const SceneDocument& state,
                              const ProjectTextureView& preview) {
  // Check the exact payload before opening (and truncating) an existing project.
  uint32_t version;
  std::string json_payload;
  try {
    const auto root = ProjectJson(state);
    if (root.contains("exclusive_colors")) {
      const auto& colors = root.at("exclusive_colors");
      if (colors.is_null())
        return { ProjectSaveResult::kInvalidColors };
      if (!ValidColorBindings(root.at("layers"), colors)) {
        GUI_LOG_ERROR("[LMC] Cannot save: invalid or missing population binding in exclusive Colors");
        return { ProjectSaveResult::kInvalidBindings };
      }
      // Use the same engine grammar and typed projection as Open. Successful ID
      // binding alone says nothing about RGB, predicate or creation-ID validity.
      SceneDocument decoded;
      if (!ReadExclusiveColors(decoded, colors)) {
        GUI_LOG_ERROR("[LMC] Cannot save: unreadable exclusive Colors");
        return { ProjectSaveResult::kInvalidColors };
      }
    }
    version = RequiredLmcVersion(root);
    json_payload = root.dump(2);
  } catch (const json::exception& error) {
    GUI_LOG_ERROR("[LMC] Cannot serialize project: {}", error.what());
    return { ProjectSaveResult::kSerialize };
  }

  // Encode the texture section in memory if requested. The renderer's CPU mirror says which of
  // the three encodings it holds (PreviewRenderer::GetCpuTextureMode), and the flags written
  // below follow the mirror rather than a constant: a pre-v4 document re-saved without a run
  // still carries composited pixels, and declaring them radiance-only would paint its sky twice.
  // Since 814 the save eligibility AND the serialized dimensions come off the mirror itself
  // (HasCpuTexture / GetCpuTextureWidth/Height) — the save source's own facts — not off the GPU
  // display, which a failed upload can revoke or resize without touching the mirror.
  std::vector<unsigned char> tex_bytes;
  bool has_texture = false;
  uint32_t tex_flags = 0;
  if (preview.width > 0 && preview.height > 0) {
    const int w = preview.width;
    const int h = preview.height;
    switch (preview.mode) {
      case TextureMode::kXyz:
        if (preview.xyz_half != nullptr) {
          // A v6 document reopened and re-saved: the mirror holds the file's own half bits, and
          // they are written back as they stand — no dequantize, no re-quantize, no second
          // full-frame float copy. Save stays a pure storage read off the held representation.
          if (preview.xyz_half != nullptr &&
              EncodeHeldXyzHalfTextureSection(preview.xyz_half, w, h, preview.xyz_half_scale, preview.meta,
                                              tex_bytes)) {
            has_texture = true;
            tex_flags = kLmcFlagHasTexture | kLmcFlagTextureRadianceOnly | kLmcFlagTextureXyzHalf;
          }
        } else if (preview.xyz != nullptr && EncodeXyzHalfTextureSection(preview.xyz, w, h, preview.meta, tex_bytes)) {
          has_texture = true;
          tex_flags = kLmcFlagHasTexture | kLmcFlagTextureRadianceOnly | kLmcFlagTextureXyzHalf;
        }
        break;
      case TextureMode::kSrgbRadiance:
      case TextureMode::kSrgbComposited:
        if (preview.srgb != nullptr &&
            stbi_write_png_to_func(StbWriteCallback, &tex_bytes, w, h, 3, preview.srgb, w * 3) != 0) {
          has_texture = true;
          tex_flags = kLmcFlagHasTexture;
          if (preview.mode == TextureMode::kSrgbRadiance) {
            tex_flags |= kLmcFlagTextureRadianceOnly;
          }
        }
        break;
    }
  }

  std::ofstream out(path, std::ios::binary);
  if (!out.is_open()) {
    GUI_LOG_ERROR("[LMC] Cannot open for writing: {}", PathToU8(path));
    return { ProjectSaveResult::kIo };
  }

  // Compute offsets
  uint64_t json_offset = kLmcHeaderSize;
  auto json_size = static_cast<uint64_t>(json_payload.size());
  uint64_t tex_offset = has_texture ? json_offset + json_size : 0;
  auto tex_size = static_cast<uint64_t>(tex_bytes.size());

  // Write header
  uint32_t flags = has_texture ? tex_flags : 0;
  WriteU32(out, kLmcMagic);
  WriteU32(out, version);
  WriteU32(out, flags);
  WriteU64(out, json_offset);
  WriteU64(out, json_size);
  WriteU64(out, tex_offset);
  WriteU64(out, tex_size);

  // Write JSON payload
  out.write(json_payload.data(), static_cast<std::streamsize>(json_payload.size()));

  // Write texture section
  if (has_texture) {
    out.write(reinterpret_cast<const char*>(tex_bytes.data()), static_cast<std::streamsize>(tex_bytes.size()));
  }

  out.close();  // A buffered write can still fail at close. Do not advance the file baseline on failure.
  if (!out.good()) {
    GUI_LOG_ERROR("[LMC] Cannot finish writing: {}", PathToU8(path));
    return { ProjectSaveResult::kIo };
  }
  return { ProjectSaveResult::kSaved };
}

bool LoadLmcFile(const std::filesystem::path& path, SceneDocument& state, LmcTexture& tex) try {
  tex = LmcTexture{};

  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    GUI_LOG_ERROR("[LMC] Cannot open file: {}", PathToU8(path));
    return false;
  }

  // Read header
  uint32_t magic = 0;
  uint32_t version = 0;
  uint32_t flags = 0;
  uint64_t json_offset = 0;
  uint64_t json_size = 0;
  uint64_t tex_offset = 0;
  uint64_t tex_size = 0;

  if (!ReadU32(in, magic) || !ReadU32(in, version) || !ReadU32(in, flags) || !ReadU64(in, json_offset) ||
      !ReadU64(in, json_size) || !ReadU64(in, tex_offset) || !ReadU64(in, tex_size)) {
    GUI_LOG_ERROR("[LMC] Failed to read header");
    return false;
  }

  if (magic != kLmcMagic) {
    GUI_LOG_ERROR("[LMC] Invalid magic: 0x{:08x}", magic);
    return false;
  }

  if (!IsReadableLmcVersion(version)) {
    GUI_LOG_ERROR("[LMC] Unsupported file version {}", version);
    return false;
  }
  // v=1 files are read via the same DeserializeGuiStateJson path: the parser is
  // tolerant of missing `type` field (defaults to "raypath") and missing
  // `schema_version` (treated as v=1 fallback). No separate code path needed.

  // Check the physical file before allocating from untrusted section lengths.
  in.seekg(0, std::ios::end);
  const auto end = in.tellg();
  if (end < 0) {
    return false;
  }
  const auto file_size = static_cast<uint64_t>(end);
  const auto section_fits = [file_size](uint64_t offset, uint64_t size) {
    return offset >= kLmcHeaderSize && offset <= file_size && size <= file_size - offset &&
           size <= static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max());
  };
  if (!section_fits(json_offset, json_size) ||
      ((flags & kLmcFlagHasTexture) != 0 && !section_fits(tex_offset, tex_size))) {
    GUI_LOG_ERROR("[LMC] Section lies outside the file");
    return false;
  }

  // Read JSON
  std::string json_payload(json_size, '\0');
  in.seekg(static_cast<std::streamoff>(json_offset));
  in.read(json_payload.data(), static_cast<std::streamsize>(json_size));
  if (!in) {
    GUI_LOG_ERROR("[LMC] Failed to read JSON section");
    return false;
  }

  // Into a local, not into `state`: DeserializeGuiStateJson opens by clearing the document it is
  // given, and the texture section below still has three ways to fail. Deserializing in place
  // would mean a load that reports failure has already replaced the caller's document with the
  // contents of the file it could not load — while the caller, reading only the false, keeps
  // showing the previous file's name. `state` is assigned once, at the bottom, after the last
  // failure branch.
  SceneDocument new_state;
  if (!DeserializeGuiStateJson(json_payload, new_state)) {
    GUI_LOG_ERROR("[LMC] Failed to parse JSON");
    return false;
  }

  // Read texture if present. Three decoders, selected by the encoding flags: the two XYZ ones
  // share their header/inflate steps but not a line with the PNG one, so a v<=4 file takes
  // exactly the path it always took, and a v5 file the path it took before the float16 bump.
  const bool flag_has_tex = (flags & kLmcFlagHasTexture) != 0;
  const bool flag_radiance_only = (flags & kLmcFlagTextureRadianceOnly) != 0;
  const bool flag_xyz_float = (flags & kLmcFlagTextureXyzFloat) != 0;
  const bool flag_xyz_half = (flags & kLmcFlagTextureXyzHalf) != 0;
  if (flag_has_tex) {
    if (tex_size == 0) {
      GUI_LOG_ERROR("[LMC] Texture flag set but size is 0");
      return false;
    }
    std::vector<unsigned char> tex_buf(tex_size);
    in.seekg(static_cast<std::streamoff>(tex_offset));
    in.read(reinterpret_cast<char*>(tex_buf.data()), static_cast<std::streamsize>(tex_size));
    if (!in) {
      GUI_LOG_ERROR("[LMC] Failed to read texture section");
      return false;
    }

    if (flag_xyz_half) {
      if (!DecodeXyzHalfTextureSection(tex_buf, tex)) {
        return false;
      }
    } else if (flag_xyz_float) {
      if (!DecodeXyzFloatTextureSection(tex_buf, tex)) {
        return false;
      }
    } else {
      int channels = 0;
      int tex_w = 0;
      int tex_h = 0;
      unsigned char* decoded =
          stbi_load_from_memory(tex_buf.data(), static_cast<int>(tex_buf.size()), &tex_w, &tex_h, &channels, 3);
      if (!decoded) {
        GUI_LOG_ERROR("[LMC] Failed to decode texture PNG");
        return false;
      }
      size_t byte_count = static_cast<size_t>(tex_w) * tex_h * 3;
      tex.srgb.assign(decoded, decoded + byte_count);
      stbi_image_free(decoded);
      tex.width = tex_w;
      tex.height = tex_h;
      tex.mode = flag_radiance_only ? TextureMode::kSrgbRadiance : TextureMode::kSrgbComposited;
    }
  }

  // The single point where the caller's document changes. Every failure branch above returns
  // before this line, so a false return means `state` was never touched.
  state = std::move(new_state);
  return true;
} catch (const std::exception& error) {
  GUI_LOG_ERROR("[FileIO] LoadLmcFile rejected malformed document data: {}", error.what());
  return false;
}


}  // namespace lumice::gui
