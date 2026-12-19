#include "presenter/defaults_presenter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

#include "presenter/client_logger.hpp"
#include "presenter/preview_style.hpp"
#include "presenter/project_codec.hpp"
#include "presenter/wedge_feedback.hpp"
#include "util/path_utils.hpp"

namespace lumice::gui {

namespace {

// Degradation bookkeeping for the current load. Same shape as project_codec.cpp's
// g_shape_dist_downgrade_count: a TU-local counter consumed (and zeroed) by its Take* function.
// Override-file loading is single-threaded (startup / New / import), so no synchronization is
// needed and no accumulator has to be threaded through every helper.
int g_downgrade_count = 0;
std::vector<std::string> g_downgrade_notices;

// Loaded preset-library overrides, indexed by AxisPreset. Only the presets whose kAxisPresets row
// carries an override key can ever be populated. The element type — one preset's three axes, each
// axis' three faces present-or-absent — is defaults_presenter.hpp's AxisPresetOverride; the store's
// only write shape is a wholesale slot replacement (never a per-face patch against the old
// value), because a partial update to this exact global has cost this scrum three code-review
// rounds before.
constexpr std::size_t kAxisPresetSlotCount = 6;  // AxisPreset has 6 enumerators
static_assert(kAxisPresetSlotCount == static_cast<std::size_t>(AxisPreset::kCustom) + 1,
              "kAxisPresetSlotCount must track AxisPreset's enumerator count (kCustom is its "
              "last member) so the g_axis_overrides index never goes out of bounds silently");

// Value type (not a bare array) so LoadDefaultDocument() can replace the whole thing with one
// unconditional assignment instead of a loop gated behind a branch. code-review round 4: gating
// the reset inside `if (dir)` was the second time a branch wrapped around this reset produced a
// stale-slot leak (round 2's Major, fixed by 806eff19, was the first) — the fix this time is to
// make the assignment itself unconditional rather than adding another conditional reset.
struct AxisPresetOverrides {
  AxisPresetOverride slots[kAxisPresetSlotCount];
};
AxisPresetOverrides g_axis_overrides;

// The user's saved wedge-angle shortcuts, in the order the file lists them. A plain vector rather
// than the fixed slot array above because this list has no built-in rows to index into: every
// element is one the user added. Replaced wholesale by LoadDefaultDocument(), for the same reason
// the struct above is a value type — an unconditional assignment cannot leave a stale element the
// way a loop behind a branch can.
std::vector<WedgeMillerTriple> g_user_wedge_presets;

// Process-wide personal-defaults source, installed once from argv by each binary's main() (see
// SetUserConfigSourceForProcess). kAutoDetect is the unset value, so a binary that never calls
// the setter keeps the pre-switch behavior.
UserConfigSource g_process_user_config_source = UserConfigSource::kAutoDetect;
std::filesystem::path g_process_user_config_explicit_dir;

std::optional<std::string> ReadEnv(const char* key) {
  const char* value = std::getenv(key);
  if (value == nullptr || *value == '\0') {
    return std::nullopt;
  }
  return std::string(value);
}

// "Does this document say anything the user chose?" — the provenance stamp does not count.
//
// The stamp is written by WriteUserDefaultsFile on every save, so a user who reverts every
// personal default back to factory ends up with a file holding exactly one key instead of the
// `{}` that meant "nothing saved" before. Anything answering "are there personal defaults?" with
// a plain emptiness test would flip its answer over a field the user never set and cannot see.
// Only one such test exists today (ApplyUserDefaultsOverlay's early return, below); this states
// the rule where the next one will find it, instead of leaving it to be re-derived.
bool IsOverlayDocEffectivelyEmpty(const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return true;
  }
  for (const auto& item : doc.items()) {
    if (item.key() != kUserDefaultsOverlaySchemaVersionKey) {
      return false;
    }
  }
  return true;
}

// Classify the overlay's provenance stamp and report anything worth telling the user about. It
// returns nothing and gates nothing: the caller proceeds identically whatever this finds, which
// is the mechanical form of "record, never refuse" (see kUserDefaultsOverlaySchemaVersion).
//
//   absent          — every file written before the stamp existed. Silent, NOT a degradation:
//                     that is the same reason ReadOverlayJsonIfPresent short-circuits a missing
//                     file rather than counting it, and folding it in would hand every existing
//                     user a warning the first time they upgraded.
//   malformed       — string / null / negative / fractional. Treated as absent, but noticed: the
//                     file says something about itself that cannot be true, and the legal domain
//                     is positive integers only (0 was never written by any build, the counter
//                     starts at 1).
//   newer than this build — noticed, and that is ALL. The other keys are applied in full; see
//                     AC5 in the issue and the header note for why refusing them would be worse
//                     than the pre-stamp behavior it replaces.
//   at or below this build — the ordinary case (a file this build or an older one wrote). Silent:
//                     reading an older file is the design's daily job, not an anomaly.
void ReportSchemaVersionStampIssues(const nlohmann::json& doc) {
  const auto stamp = doc.find(kUserDefaultsOverlaySchemaVersionKey);
  if (stamp == doc.end()) {
    return;
  }

  // The classification below reads a value from a document that need not have come from a
  // text file this build's own parser validated. `dump()` (used to render the malformed-shape
  // notice) independently re-validates UTF-8 and throws (nlohmann::json type_error 316) on a
  // string built in-memory from raw invalid bytes — e.g. `nlohmann::json{}["k"] =
  // std::string("\xC0\x80")`, which bypasses json::parse()'s own strict UTF-8 checking (that
  // checking is why a hand-edited FILE containing such a string, like an unpaired UTF-16
  // surrogate escape `\uD800`, never reaches here at all: parse() rejects it upstream in
  // ReadOverlayJsonIfPresent, well before this doc exists). This exception would otherwise
  // escape this function and, since it runs before ApplyUserDefaultsOverlay's own try/catch
  // (see the call site), abort loading the ENTIRE overlay — turning "an oddly-shaped version
  // stamp" into exactly the kind of hard failure B3/AC5/AC6 rule out. A malformed stamp must
  // never do worse than being ignored-and-reported.
  try {
    if (!stamp->is_number_integer() || stamp->get<long long>() <= 0) {
      NoteUserDefaultsDowngrade(std::string("'") + kUserDefaultsOverlaySchemaVersionKey +
                                "' is not a positive integer (" + stamp->dump() +
                                "); treating the file as unstamped and loading it anyway");
      return;
    }

    const long long version = stamp->get<long long>();
    if (version > kUserDefaultsOverlaySchemaVersion) {
      // COPY CONSTRAINT for every downgrade sentence in this file: the sentence
      // must not assert something the user cannot check and that may well be false. A higher
      // stamp says only which build wrote the file — it does NOT imply the file holds any key
      // this build fails to recognize, and the common case is that it holds none (the stamp
      // rises on every format generation, whether or not the user's own settings changed shape).
      // "settings it does not recognize are ignored" told every such user their settings had
      // been dropped, on a load where nothing was. State what always holds: known keys applied,
      // unknown ones (if any) skipped.
      NoteUserDefaultsDowngrade("personal defaults were written by a newer version of Lumice (format " +
                                std::to_string(version) + ", this build understands " +
                                std::to_string(kUserDefaultsOverlaySchemaVersion) +
                                "); every setting this build recognizes was applied as usual, and any it does "
                                "not recognize were skipped");
    }
  } catch (const std::exception&) {
    NoteUserDefaultsDowngrade(std::string("'") + kUserDefaultsOverlaySchemaVersionKey +
                              "' could not be interpreted; treating the file as unstamped and loading it anyway");
  }
}

}  // namespace

int TakeUserDefaultsDowngradeCount() {
  int n = g_downgrade_count;
  g_downgrade_count = 0;
  return n;
}

std::vector<std::string> TakeUserDefaultsDowngradeNotices() {
  std::vector<std::string> notices;
  notices.swap(g_downgrade_notices);
  return notices;
}

void NoteUserDefaultsDowngrade(std::string notice) {
  ++g_downgrade_count;
  GUI_LOG_WARNING("[GUI] User defaults: {}", notice);
  g_downgrade_notices.push_back(std::move(notice));
}

std::optional<std::filesystem::path> GetUserConfigDir() {
  std::optional<std::filesystem::path> dir;
#if defined(_WIN32)
  dir = ComputeWindowsConfigDir(ReadEnv("APPDATA"));
#elif defined(__APPLE__)
  dir = ComputeMacConfigDir(ReadEnv("HOME"));
#else
  dir = ComputeLinuxConfigDir(ReadEnv("XDG_CONFIG_HOME"), ReadEnv("HOME"));
#endif
  if (!dir) {
    GUI_LOG_WARNING(
        "[GUI] GetUserConfigDir: no per-user config directory available from the environment; "
        "user defaults are disabled for this session");
    return std::nullopt;
  }

  std::error_code ec;
  std::filesystem::create_directories(*dir, ec);
  if (!std::filesystem::is_directory(*dir)) {
    GUI_LOG_WARNING("[GUI] GetUserConfigDir: cannot create '{}' ({}); user defaults are disabled for this session",
                    PathToU8(*dir), ec.message());
    return std::nullopt;
  }
  return dir;
}

std::optional<std::filesystem::path> GetActiveUserConfigDir() {
  switch (g_process_user_config_source) {
    case UserConfigSource::kDisabled:
      return std::nullopt;
    case UserConfigSource::kExplicitDir:
      return g_process_user_config_explicit_dir;
    case UserConfigSource::kAutoDetect:
      return GetUserConfigDir();
  }
  return GetUserConfigDir();  // unreachable; silences -Wreturn-type on some compilers
}

void SetUserConfigSourceForProcess(UserConfigSource source, std::filesystem::path explicit_dir) {
  g_process_user_config_source = source;
  g_process_user_config_explicit_dir = std::move(explicit_dir);
}

nlohmann::json ReadOverlayJsonIfPresent(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / kUserDefaultsFileName;

  // Short-circuit BEFORE the try/catch: "the user has never saved a default" is the normal
  // first-run state, not a degradation. Folding it into the failure path would make the
  // load-time notice fire for every fresh install.
  std::error_code ec;
  if (!std::filesystem::exists(file, ec) || ec) {
    return nlohmann::json::object();
  }

  std::ifstream in(file);
  if (!in.is_open()) {
    ++g_downgrade_count;
    GUI_LOG_WARNING("[GUI] User defaults: cannot open '{}'; ignoring it", PathToU8(file));
    return nlohmann::json::object();
  }

  try {
    nlohmann::json doc = nlohmann::json::parse(in);
    if (!doc.is_object()) {
      ++g_downgrade_count;
      GUI_LOG_WARNING("[GUI] User defaults: '{}' is not a JSON object; ignoring it", PathToU8(file));
      return nlohmann::json::object();
    }
    return doc;
  } catch (const std::exception& e) {
    ++g_downgrade_count;
    GUI_LOG_WARNING("[GUI] User defaults: '{}' is not valid JSON ({}); ignoring it", PathToU8(file), e.what());
    return nlohmann::json::object();
  }
}

namespace detail {

// Layer the sparse override onto a full factory document rather than handing the fragment
// straight to the deserializer. Both routes end at the same values (the deserializer is
// already "missing key = factory value"), but this one keeps the deserializer's own
// "no renderer key found" diagnostic honest: it is meant to flag a malformed .lmc, and it
// would otherwise fire on every startup for a user whose defaults touch no renderer setting.
nlohmann::json BuildMergedOverlayDocument(const nlohmann::json& doc) {
  nlohmann::json merged = nlohmann::json::parse(SerializeGuiStateJson(SceneDocument{}));
  merged.merge_patch(doc);

  // Unconditional, after the merge and before anyone reads the result: whatever the overlay said
  // about `schema_version` describes the file it came from, never the document being assembled
  // here. merge_patch has already either overwritten this build's value with the file's, or —
  // for a `null` — deleted the key; one assignment repairs both. See the header for why this
  // cannot be observed through the resulting SceneDocument, and therefore why this function is
  // separately visible at all.
  merged["schema_version"] = kGuiStateSchemaVersion;
  return merged;
}

}  // namespace detail

void ApplyUserDefaultsOverlay(SceneDocument& state, const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return;
  }

  // Before the emptiness check, not after: a document whose ONLY key is a malformed stamp is
  // still a file making a false claim about itself, and the user is owed the notice even though
  // there is nothing left to apply.
  ReportSchemaVersionStampIssues(doc);

  if (IsOverlayDocEffectivelyEmpty(doc)) {
    return;
  }

  nlohmann::json merged;
  SceneDocument overlaid;
  try {
    merged = detail::BuildMergedOverlayDocument(doc);
    if (!DeserializeGuiStateJson(merged.dump(), overlaid)) {
      ++g_downgrade_count;
      GUI_LOG_WARNING("[GUI] User defaults: override document could not be applied; using factory defaults");
      return;
    }
  } catch (const std::exception& e) {
    // A field-level type error (`"bg_alpha": "not a number"`) throws out of the middle of the
    // merge. Discard the whole overlay: a half-applied set of defaults is harder to reason
    // about than none, and `state` is left exactly as the caller had it.
    ++g_downgrade_count;
    GUI_LOG_WARNING("[GUI] User defaults: override document has a malformed value ({}); using factory defaults",
                    e.what());
    return;
  }

  state = std::move(overlaid);
}

// JSON key names for one axis of one stored preset. Spelled once so the reader, the writer and
// the tests cannot disagree about the document shape; the face suffix joins the axis prefix into
// the stored key ("<axis>_mean" etc.). The zenith spellings are the pre-existing wire format —
// files saved before azimuth/roll joined keep reading without migration.
constexpr const char* kAxisSlotJsonPrefixes[] = { "zenith", "azimuth", "roll" };

const char* AxisSlotJsonPrefix(AxisSlot slot) {
  const auto index = static_cast<int>(slot);
  if (index < 0 || index > 2) {
    return "zenith";  // unreachable through the enum; keeps the array read total
  }
  return kAxisSlotJsonPrefixes[index];
}

// One face of one stored preset axis. Returns false when the key is absent or malformed — the
// caller decides whether a malformed face is a silent absence (the panel's raw reads) or a
// counted downgrade (the load path).
bool ReadAxisPresetFloatFace(const nlohmann::json& node, const char* key, float& out) {
  const auto it = node.find(key);
  if (it == node.end() || !it->is_number()) {
    return false;
  }
  const float value = it->get<float>();
  if (!std::isfinite(value)) {
    return false;
  }
  out = value;
  return true;
}

bool ReadAxisPresetTypeFace(const nlohmann::json& node, const char* key, AxisDistType& out) {
  const auto it = node.find(key);
  if (it == node.end() || !it->is_string()) {
    return false;
  }
  const auto parsed = AxisDistTypeFromJsonName(it->get<std::string>());
  if (!parsed) {
    return false;
  }
  out = *parsed;
  return true;
}


// Parse the preset-library half of an override document: root["presets"]["axis"]["<preset>"], up
// to three face keys per axis. Pure function — it neither reads nor writes g_axis_overrides; the
// caller (LoadDefaultDocument()) decides how the result replaces the global, unconditionally on
// every call.
//
// The three faces of one axis are parsed independently: a bad zenith_mean must not take a good
// zenith_std down with it, and so across all nine keys. Each face lands in the slot only once its
// own checks have passed. Numeric faces are stored verbatim, however far outside what the
// classifier would keep — since the axis label went sticky, an out-of-range retune is an ordinary
// state (the crystal carrying it shows the out-of-domain badge) — so the only refusals left are
// the sanity ones: a non-number, a non-finite value, an unknown type spelling. Each refusal is
// one downgrade notice; a silent drop is a silent data loss.
AxisPresetOverrides ParseAxisPresetOverrides(const nlohmann::json& root) {
  AxisPresetOverrides result{};

  if (!root.is_object() || !root.contains("presets")) {
    return result;
  }
  const nlohmann::json& presets = root["presets"];
  if (!presets.is_object() || !presets.contains("axis")) {
    return result;
  }
  const nlohmann::json& axis = presets["axis"];
  if (!axis.is_object()) {
    return result;
  }

  for (const auto& entry : kAxisPresets) {
    if (entry.override_json_name == nullptr) {
      continue;  // no key on disk for this preset — see AxisPresetEntry's field comments
    }
    if (!axis.contains(entry.override_json_name)) {
      continue;
    }
    const nlohmann::json& node = axis[entry.override_json_name];
    if (!node.is_object()) {
      continue;
    }

    // One judgement for both numeric faces: the four outcomes a stored float can be in (absent is
    // silence, not degradation; a non-number and a non-finite each refuse with one counted notice;
    // anything else stores verbatim). Spelled once, so the mean and std faces cannot drift into
    // two wordings of one rule — this replaces the line-twin blocks the faces used to carry.
    const auto parse_numeric_face = [&](const std::string& key) -> std::optional<float> {
      const auto it = node.find(key);
      if (it == node.end()) {
        return std::nullopt;
      }
      if (!it->is_number()) {
        ++g_downgrade_count;
        GUI_LOG_WARNING("[GUI] User defaults: presets.axis.{}.{} is not a number; ignoring it",
                        entry.override_json_name, key);
        return std::nullopt;
      }
      const float value = it->get<float>();
      if (!std::isfinite(value)) {
        ++g_downgrade_count;
        GUI_LOG_WARNING("[GUI] User defaults: presets.axis.{}.{} is not finite; ignoring it", entry.override_json_name,
                        key);
        return std::nullopt;
      }
      return value;
    };

    AxisPresetOverride slot{};
    for (int axis_index = 0; axis_index < kAxisSlotCount; ++axis_index) {
      const AxisSlot axis = static_cast<AxisSlot>(axis_index);
      const std::string prefix = AxisSlotJsonPrefix(axis);

      if (const auto mean = parse_numeric_face(prefix + "_mean")) {
        slot.axes[axis_index].mean = *mean;
      }
      if (const auto spread = parse_numeric_face(prefix + "_std")) {
        slot.axes[axis_index].std = *spread;
      }

      const std::string type_key = prefix + "_type";
      const auto type_it = node.find(type_key);
      if (type_it != node.end()) {
        // Two outcomes: a spelling the shared table knows is stored verbatim — in or out of what
        // the classifier would keep this preset under, same sticky reasoning as the numeric faces
        // above — and a spelling it does not know has no distribution to name, so it is refused
        // whole (the built-in type stands) and reported.
        if (!type_it->is_string()) {
          ++g_downgrade_count;
          GUI_LOG_WARNING("[GUI] User defaults: presets.axis.{}.{} is not a string; ignoring it",
                          entry.override_json_name, type_key);
        } else {
          const auto parsed = AxisDistTypeFromJsonName(type_it->get<std::string>());
          if (parsed) {
            slot.axes[axis_index].type = *parsed;
          } else {
            NoteUserDefaultsDowngrade(std::string("Preset '") + entry.label + "' (presets.axis." +
                                      entry.override_json_name + "): a " + type_key + " of '" +
                                      type_it->get<std::string>() +
                                      "' is not a known distribution type, so it was ignored and the built-in " +
                                      AxisDistTypeLabel(FactoryAxisDist(entry, axis).type) + " stays in effect.");
          }
        }
      }
    }

    result.slots[static_cast<std::size_t>(entry.id)] = slot;
  }
  return result;
}

// JSON key names for one stored wedge shortcut. Spelled once so the reader, the writer and the
// tests cannot disagree about the document shape.
constexpr const char* kWedgePresetsKey = "wedge";
constexpr const char* kWedgeIndexKeyH = "h";
constexpr const char* kWedgeIndexKeyK = "k";
constexpr const char* kWedgeIndexKeyL = "l";

// One integer field of a stored triple. Returns false when the key is missing or is not an integer
// — a float 1.0 is refused rather than truncated, because a Miller index that arrived as a
// non-integer is a hand-edit whose intent nobody can recover, and silently rounding it would invent
// one.
bool ReadWedgeIndexField(const nlohmann::json& node, const char* key, int& out) {
  const auto it = node.find(key);
  if (it == node.end() || !it->is_number_integer()) {
    return false;
  }
  out = it->get<int>();
  return true;
}

// Does `list` already hold this triple? The three de-duplication sites in this feature (load-time
// filter below, the merged dropdown table in edit_modals.cpp, the panel's Add button) each answer
// this over a different list with different consequences, so they are not one authority split three
// ways; this helper only spares THIS file from spelling the scan twice.
bool ContainsWedgeTriple(const std::vector<WedgeMillerTriple>& list, const WedgeMillerTriple& candidate) {
  for (const WedgeMillerTriple& existing : list) {
    if (existing == candidate) {
      return true;
    }
  }
  return false;
}

// Parse the wedge half of an override document: root["presets"]["wedge"], an array of {h,k,l}.
// Pure with respect to the cache — it neither reads nor writes g_user_wedge_presets; the caller
// (LoadDefaultDocument()) decides how the result replaces the global, unconditionally on every
// call.
//
// This is the load path, so unlike ReadWedgePresetsFromDoc it DOES judge each triple and DOES leave
// a trace. Two things get dropped, each with one notice: a triple the owner cannot build a cone
// face from (k != 0 is the common hand-edit, but h == 0 and a zero l are refused for their own
// reasons — the verdict is entirely EvaluateCustomWedgeInput's, which is entirely
// LUMICE_ConvertMillerIndexToWedgeAngle's), and a triple that repeats one already accepted. A
// silently shortened list would be indistinguishable from the file never having held those rows.
//
// The refusal wording is EvaluateCustomWedgeInput's own, not a second phrasing written here: the
// dropdown's live feedback and this notice describe the same verdict, and two wordings of one
// verdict drift the first time either is edited.
std::vector<WedgeMillerTriple> ParseWedgePresetOverrides(const nlohmann::json& root) {
  std::vector<WedgeMillerTriple> result;
  for (const WedgeMillerTriple& candidate : ReadWedgePresetsFromDoc(root)) {
    const CustomWedgeInputFeedback fb = EvaluateCustomWedgeInput(candidate.h, candidate.k, candidate.l);
    if (!fb.can_apply) {
      NoteUserDefaultsDowngrade("saved wedge preset {" + std::to_string(candidate.h) + "," +
                                std::to_string(candidate.k) + "," + std::to_string(candidate.l) +
                                "} was dropped: " + fb.message);
      continue;
    }
    if (ContainsWedgeTriple(result, candidate)) {
      NoteUserDefaultsDowngrade("saved wedge preset {" + std::to_string(candidate.h) + "," +
                                std::to_string(candidate.k) + "," + std::to_string(candidate.l) +
                                "} was listed more than once; the duplicate was dropped.");
      continue;
    }
    result.push_back(candidate);
  }
  return result;
}

int RoundTripPrecisionForAxisPresetFloat(float value) {
  char buffer[40];
  for (int precision = 6; precision < 9; ++precision) {
    std::snprintf(buffer, sizeof(buffer), "%.*g", precision, static_cast<double>(value));
    if (std::strtof(buffer, nullptr) == value) {
      return precision;
    }
  }
  return 9;
}

std::string FormatAxisPresetFloat(float value) {
  // Shortest form that reads back as the same float, not a fixed precision. A fixed %.6g renders
  // the tuned values a user types correctly (0.3 stays "0.3") but collapses the clamp target —
  // nextafter(10, 0) is 9.99999905, which %.6g rounds to "10" and turns the notice into a
  // contradiction: "10 was stored instead. Allowed: less than 10." Escalating only when the short
  // form is lossy keeps the common case short AND the boundary case honest.
  char buffer[40];
  std::snprintf(buffer, sizeof(buffer), "%.*g", RoundTripPrecisionForAxisPresetFloat(value),
                static_cast<double>(value));
  return buffer;
}

std::string DescribeAxisPresetZenithStdDomain(AxisPreset preset) {
  if (preset == AxisPreset::kLowitz) {
    return "greater than " + FormatAxisPresetFloat(kLowitzZenithStdLowerBound);
  }
  return "greater than 0 and less than " + FormatAxisPresetFloat(kColumnPlateParryZenithStdUpperBound);
}

std::string DescribeAxisPresetZenithTypeDomain(AxisPreset preset) {
  const auto choices = AcceptedZenithTypesForPreset(preset);
  std::string out;
  for (std::size_t i = 0; i < choices.size(); ++i) {
    if (i > 0) {
      out += (i + 1 == choices.size()) ? " or " : ", ";
    }
    out += choices[i].label;
  }
  return out;
}

// Assembled, not restated: the mean and its tolerance come from the preset table's own row and the
// classifier's epsilon, the spread domain is the std-domain sentence above, roll free/locked
// reads the table's roll row through the classifier's own full-uniform predicate, and the zenith
// distribution family is the accepted-type list (a Column label over a Zigzag zenith is out of
// domain with every other clause satisfied, so the sentence must name that face too). No number in
// the output has a second copy here — drift between this text and the badge predicate is a change
// to one of those sources, visible everywhere at once.
std::string DescribeAxisPresetDomain(AxisPreset preset) {
  if (preset == AxisPreset::kRandom) {
    return "all three axes uniform over the full 360";
  }
  if (preset == AxisPreset::kCustom) {
    return "anything; Custom has no usual range";
  }
  const AxisPresetEntry& entry = AxisPresetEntryFor(preset);
  std::string out = "zenith mean within ";
  out += FormatAxisPresetFloat(axis_preset_detail::kEpsilon);
  out += " of ";
  out += FormatAxisPresetFloat(entry.zenith.mean);
  out += " with spread ";
  out += DescribeAxisPresetZenithStdDomain(preset);
  out += "; azimuth a full-circle uniform; roll ";
  out += axis_preset_detail::IsFullUniform360(entry.roll) ? "free" : "locked near 0";
  out += "; zenith distribution ";
  out += DescribeAxisPresetZenithTypeDomain(preset);
  return out;
}

// The preset node of one override face, found defensively: the document is user-editable, and
// operator[] on a non-object throws a type_error that would take the caller down over a
// hand-edit. nullptr means "no storable preset" or "the document does not hold that node" — the
// callers answer both as "nothing stored" / "nothing to do".
const nlohmann::json* FindAxisPresetNode(const nlohmann::json& doc, AxisPreset preset) {
  const AxisPresetEntry& entry = AxisPresetEntryFor(preset);
  if (entry.override_json_name == nullptr || !doc.is_object()) {
    return nullptr;
  }
  const auto presets = doc.find("presets");
  if (presets == doc.end() || !presets->is_object()) {
    return nullptr;
  }
  const auto axis = presets->find("axis");
  if (axis == presets->end() || !axis->is_object()) {
    return nullptr;
  }
  const auto node = axis->find(entry.override_json_name);
  if (node == axis->end() || !node->is_object()) {
    return nullptr;
  }
  return &(*axis)[entry.override_json_name];
}

// The factory distribution of one preset's axis — the value every absent face falls back to.
// Named because the load-time type-refusal notice and the effective resolution both need it, and
// because entry.zenith/azimuth/roll spelled out per call site is exactly the index-mistake family
// this file keeps closed.
AxisDist FactoryAxisDist(const AxisPresetEntry& entry, AxisSlot slot) {
  switch (slot) {
    case AxisSlot::kZenith:
      return entry.zenith;
    case AxisSlot::kAzimuth:
      return entry.azimuth;
    case AxisSlot::kRoll:
      return entry.roll;
  }
  return entry.zenith;  // unreachable; silences -Wreturn-type
}

std::optional<float> ReadAxisPresetStdFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  const nlohmann::json* node = FindAxisPresetNode(doc, preset);
  if (node == nullptr) {
    return std::nullopt;
  }
  float value = 0.0f;
  if (!ReadAxisPresetFloatFace(*node, (std::string(AxisSlotJsonPrefix(slot)) + "_std").c_str(), value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<float> ReadAxisPresetMeanFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  const nlohmann::json* node = FindAxisPresetNode(doc, preset);
  if (node == nullptr) {
    return std::nullopt;
  }
  float value = 0.0f;
  if (!ReadAxisPresetFloatFace(*node, (std::string(AxisSlotJsonPrefix(slot)) + "_mean").c_str(), value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<AxisDistType> ReadAxisPresetTypeFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  const nlohmann::json* node = FindAxisPresetNode(doc, preset);
  if (node == nullptr) {
    return std::nullopt;
  }
  AxisDistType value = AxisDistType::kGauss;
  if (!ReadAxisPresetTypeFace(*node, (std::string(AxisSlotJsonPrefix(slot)) + "_type").c_str(), value)) {
    return std::nullopt;
  }
  return value;
}

namespace {

// The write-side node accessor: same lookup as FindAxisPresetNode, but the callers start from a
// document this process controls (the panel's working copy), so operator[] normalization is fine
// on the write path — the same stance WriteAxisPresetStdToDoc already took.
nlohmann::json& WriteAxisPresetNode(nlohmann::json& doc, AxisPreset preset) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  return doc["presets"]["axis"][AxisPresetEntryFor(preset).override_json_name];
}

}  // namespace

void WriteAxisPresetStdToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, float stored_value) {
  if (AxisPresetEntryFor(preset).override_json_name == nullptr) {
    return;
  }
  // Surgical: ONE key is touched. The SceneDocument half of the document and every other preset survive
  // by construction rather than by each caller remembering to preserve them.
  WriteAxisPresetNode(doc, preset)[std::string(AxisSlotJsonPrefix(slot)) + "_std"] = stored_value;
}

void WriteAxisPresetMeanToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, float stored_value) {
  if (AxisPresetEntryFor(preset).override_json_name == nullptr) {
    return;
  }
  WriteAxisPresetNode(doc, preset)[std::string(AxisSlotJsonPrefix(slot)) + "_mean"] = stored_value;
}

void WriteAxisPresetTypeToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, AxisDistType stored_type) {
  if (AxisPresetEntryFor(preset).override_json_name == nullptr) {
    return;
  }
  if (static_cast<int>(stored_type) < 0 || stored_type >= AxisDistType::kCount) {
    return;  // kCount has no spelling, so there is no document value it could name
  }
  // ONE key, spelled with the table the .lmc writer spells its axis types with
  // (AxisDistTypeJsonName), so the two documents cannot disagree on a name.
  WriteAxisPresetNode(doc, preset)[std::string(AxisSlotJsonPrefix(slot)) + "_type"] = AxisDistTypeJsonName(stored_type);
}

std::vector<WedgeMillerTriple> ReadWedgePresetsFromDoc(const nlohmann::json& doc) {
  std::vector<WedgeMillerTriple> result;
  if (!doc.is_object()) {
    return result;
  }
  // find() rather than the operator[] chain, for the same reason as ReadAxisPresetStdFromDoc:
  // the document is user-editable, and operator[] on a non-object throws a type_error that would
  // take the caller down over a hand-edit.
  const auto presets = doc.find("presets");
  if (presets == doc.end() || !presets->is_object()) {
    return result;
  }
  const auto wedge = presets->find(kWedgePresetsKey);
  if (wedge == presets->end() || !wedge->is_array()) {
    return result;
  }
  for (const nlohmann::json& node : *wedge) {
    if (!node.is_object()) {
      continue;  // shape-only rejection; see this function's declaration for why it stays silent
    }
    WedgeMillerTriple triple;
    if (!ReadWedgeIndexField(node, kWedgeIndexKeyH, triple.h) ||
        !ReadWedgeIndexField(node, kWedgeIndexKeyK, triple.k) ||
        !ReadWedgeIndexField(node, kWedgeIndexKeyL, triple.l)) {
      continue;
    }
    result.push_back(triple);
  }
  return result;
}

namespace {

// Drop presets.wedge and prune the parent it empties. Shared by the writer's empty-list path and by
// EraseWedgePresetsFromDoc so "cleared the list" and "erased the key" cannot leave two different
// documents behind.
void ErasePresetsWedgeSubtree(nlohmann::json& doc) {
  const auto presets_it = doc.find("presets");
  if (presets_it == doc.end() || !presets_it->is_object()) {
    return;
  }
  presets_it->erase(kWedgePresetsKey);
  if (presets_it->empty()) {
    doc.erase("presets");
  }
}

}  // namespace

void WriteWedgePresetsToDoc(nlohmann::json& doc, const std::vector<WedgeMillerTriple>& presets) {
  // Same normalization the axis writer owes its callers: a malformed top-level document must become
  // a valid empty object rather than being written back to disk unchanged.
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  if (presets.empty()) {
    // An empty list is the absence of the key, not a `[]` under it. Writing the empty array would
    // leave a skeleton behind for anyone who opens the file by hand, and would make "the user
    // cleared their list" and "this file predates the feature" two states the reader has to tell
    // apart for no benefit.
    ErasePresetsWedgeSubtree(doc);
    return;
  }
  nlohmann::json array = nlohmann::json::array();
  for (const WedgeMillerTriple& triple : presets) {
    array.push_back(nlohmann::json{
        { kWedgeIndexKeyH, triple.h },
        { kWedgeIndexKeyK, triple.k },
        { kWedgeIndexKeyL, triple.l },
    });
  }
  // Surgical in the sense that matters: ONE key under `presets` is replaced. presets.axis, the app
  // preferences and the SceneDocument half of the document survive by construction.
  doc["presets"][kWedgePresetsKey] = std::move(array);
}

void EraseWedgePresetsFromDoc(nlohmann::json& doc) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  ErasePresetsWedgeSubtree(doc);
}

const std::vector<WedgeMillerTriple>& GetUserWedgePresets() {
  return g_user_wedge_presets;
}

void AdoptWedgePresetOverridesInMemory(std::vector<WedgeMillerTriple> presets) {
  // Whole-list assignment, never "clear then refill". Same discipline as
  // AdoptAxisPresetFacesInMemory, which this scrum's predecessor spent three
  // code-review rounds arriving at.
  g_user_wedge_presets = std::move(presets);
}

void ResetUserWedgePresets() {
  g_user_wedge_presets.clear();
}

// The one eraser both faces call, keyed by which of the preset node's two keys to drop. Each face
// erases ONLY its own key — Restore to factory calls both, one after the other — and the node is
// pruned when its last key goes, then `axis`, then `presets`, so the two faces never leave each
// other a skeleton and never take each other's value away.
namespace {

// One face-key eraser, shared by all three faces. Erases ONLY its own key, and the node is pruned
// when its last key goes, then `axis`, then `presets`, so no face ever leaves another a skeleton
// and none takes another's value away.
void EraseAxisPresetKeyFromDoc(nlohmann::json& doc, AxisPreset preset, const std::string& key) {
  const AxisPresetEntry& entry = AxisPresetEntryFor(preset);
  if (entry.override_json_name == nullptr) {
    return;
  }
  // Same normalization as the writers: a malformed top-level document (hand-edited, truncated, or
  // a bare null/array) must become a valid empty object rather than being written back to disk
  // unchanged by the caller. Reachability, stated rather than implied: no production caller gets
  // here — every one of them passes the panel's working copy, which is an object by construction.
  // The branch is reached only by the unit test that hands it a json::array() on purpose. It is
  // kept because the normalization is the same shape the writers already owe their callers, not
  // because a real path was observed producing a non-object root.
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  const auto presets_it = doc.find("presets");
  if (presets_it == doc.end() || !presets_it->is_object()) {
    return;
  }
  const auto axis_it = presets_it->find("axis");
  if (axis_it != presets_it->end() && axis_it->is_object()) {
    const auto node_it = axis_it->find(entry.override_json_name);
    if (node_it != axis_it->end()) {
      if (node_it->is_object()) {
        node_it->erase(key);
      }
      // A node that is not an object cannot hold this key and is not this face's to keep: a
      // hand-edit that replaced the node with a bare number is dropped along with the override.
      if (!node_it->is_object() || node_it->empty()) {
        axis_it->erase(entry.override_json_name);
      }
    }
    if (axis_it->empty()) {
      presets_it->erase("axis");
    }
  }
  if (presets_it->empty()) {
    doc.erase("presets");
  }
}

}  // namespace

void EraseAxisPresetStdFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  EraseAxisPresetKeyFromDoc(doc, preset, std::string(AxisSlotJsonPrefix(slot)) + "_std");
}

void EraseAxisPresetMeanFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  EraseAxisPresetKeyFromDoc(doc, preset, std::string(AxisSlotJsonPrefix(slot)) + "_mean");
}

void EraseAxisPresetTypeFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot) {
  EraseAxisPresetKeyFromDoc(doc, preset, std::string(AxisSlotJsonPrefix(slot)) + "_type");
}

void EraseAxisPresetOverridesFromDoc(nlohmann::json& doc, AxisPreset preset) {
  // Spelled as the three per-key erasers rather than a second walk of the prune: the parent
  // pruning invariant (node empty -> `axis` empty -> `presets` empty, each pruned when it empties)
  // has one owner in EraseAxisPresetKeyFromDoc, and a whole-node walker beside it would be the
  // parallel implementation that drifts the day the rule moves. Three no-op-safe calls compose to
  // exactly "the node and its emptied parents are gone".
  for (const AxisSlot slot : { AxisSlot::kZenith, AxisSlot::kAzimuth, AxisSlot::kRoll }) {
    EraseAxisPresetStdFromDoc(doc, preset, slot);
    EraseAxisPresetMeanFromDoc(doc, preset, slot);
    EraseAxisPresetTypeFromDoc(doc, preset, slot);
  }
}

// ------------------------------------------------------------------------------------------------
// The `app` root key (namespace 3). See defaults_presenter.hpp for why it is a third root key rather
// than another SceneDocument field in the document half.
// ------------------------------------------------------------------------------------------------

namespace {
constexpr const char* kAppRootKey = "app";
constexpr const char* kUseGpuBackendKey = "use_gpu_backend";
constexpr const char* kWorkerCountKey = "worker_count";
constexpr const char* kEntryEditPreviewStyleKey = "entry_edit_preview_style";
constexpr const char* kUiScaleMultiplierKey = "ui_scale_multiplier";

// Settings edits a copy of a user-editable file, not necessarily a well-formed app object.
// Repair only this namespace on write; leave document defaults and presets untouched.
nlohmann::json& AppObjectForWrite(nlohmann::json& doc) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  auto& app = doc[kAppRootKey];
  if (!app.is_object()) {
    app = nlohmann::json::object();
  }
  return app;
}
}  // namespace

std::optional<bool> ReadUseGpuBackendFromDoc(const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return std::nullopt;
  }
  // find() rather than the operator[] chain, for the same reason as ReadAxisPresetStdFromDoc:
  // the document is user-editable and operator[] on a non-object throws.
  const auto app = doc.find(kAppRootKey);
  if (app == doc.end() || !app->is_object()) {
    return std::nullopt;
  }
  const auto value = app->find(kUseGpuBackendKey);
  if (value == app->end() || !value->is_boolean()) {
    return std::nullopt;
  }
  return value->get<bool>();
}

void WriteUseGpuBackendToDoc(nlohmann::json& doc, bool value) {
  AppObjectForWrite(doc)[kUseGpuBackendKey] = value;
}

void EraseUseGpuBackendFromDoc(nlohmann::json& doc) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  const auto app_it = doc.find(kAppRootKey);
  if (app_it == doc.end() || !app_it->is_object()) {
    return;
  }
  app_it->erase(kUseGpuBackendKey);
  if (app_it->empty()) {
    doc.erase(kAppRootKey);
  }
}

std::optional<int> ReadWorkerCountFromDoc(const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return std::nullopt;
  }
  const auto app = doc.find(kAppRootKey);
  if (app == doc.end() || !app->is_object()) {
    return std::nullopt;
  }
  const auto value = app->find(kWorkerCountKey);
  // is_number_integer() rather than is_number(): a stored 1.5 is not a worker count anyone meant, so
  // it reads as nothing stored instead of being truncated into a number the user never typed. A
  // JSON bool is not a number under either predicate, so `true` is rejected here too.
  if (value == app->end() || !value->is_number_integer()) {
    return std::nullopt;
  }
  // A hand-edited file can carry an integer literal outside int's range (e.g. 99999999999).
  // get<int>() on that is an implementation-defined narrowing conversion — it could come back as a
  // sign-flipped negative or another out-of-range value instead of failing. Read as the widest
  // integer type nlohmann exposes and reject anything that would not round-trip through int.
  const auto wide = value->get<std::int64_t>();
  if (wide < std::numeric_limits<int>::min() || wide > std::numeric_limits<int>::max()) {
    return std::nullopt;
  }
  return static_cast<int>(wide);
}

void WriteWorkerCountToDoc(nlohmann::json& doc, int value) {
  AppObjectForWrite(doc)[kWorkerCountKey] = value;
}

void EraseWorkerCountFromDoc(nlohmann::json& doc) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  const auto app_it = doc.find(kAppRootKey);
  if (app_it == doc.end() || !app_it->is_object()) {
    return;
  }
  app_it->erase(kWorkerCountKey);
  if (app_it->empty()) {
    doc.erase(kAppRootKey);
  }
}

LampCoordinateMode ReadLampMainCoordinatesFromDoc(const nlohmann::json& doc) {
  if (doc.is_object()) {
    const auto app = doc.find("app");
    if (app != doc.end() && app->is_object()) {
      const auto value = app->find("lamp_main_coordinates");
      if (value != app->end() && *value == "eye")
        return LampCoordinateMode::kEye;
    }
  }
  return LampCoordinateMode::kGround;
}
void WriteLampMainCoordinatesToDoc(nlohmann::json& doc, LampCoordinateMode mode) {
  AppObjectForWrite(doc)["lamp_main_coordinates"] = mode == LampCoordinateMode::kEye ? "eye" : "ground";
}
namespace {
LampCoordinateMode lamp_main_coordinates = LampCoordinateMode::kGround;
}
LampCoordinateMode LampMainCoordinates() {
  return lamp_main_coordinates;
}
void SetLampMainCoordinates(LampCoordinateMode mode) {
  lamp_main_coordinates = mode;
}
void LoadLampMainCoordinatesAtStartup(std::optional<std::filesystem::path> override_dir) {
  const auto dir = override_dir ? override_dir : GetActiveUserConfigDir();
  SetLampMainCoordinates(ReadLampMainCoordinatesFromDoc(dir ? ReadOverlayJsonIfPresent(*dir) : nlohmann::json{}));
}

LampCoordinateMode ReadLampSceneCoordinatesFromDoc(const nlohmann::json& doc) {
  if (doc.is_object()) {
    const auto app = doc.find("app");
    if (app != doc.end() && app->is_object()) {
      const auto value = app->find("lamp_scene_coordinates");
      if (value != app->end() && *value == "eye")
        return LampCoordinateMode::kEye;
    }
  }
  return LampCoordinateMode::kGround;
}
void WriteLampSceneCoordinatesToDoc(nlohmann::json& doc, LampCoordinateMode mode) {
  AppObjectForWrite(doc)["lamp_scene_coordinates"] = mode == LampCoordinateMode::kEye ? "eye" : "ground";
}
namespace {
LampCoordinateMode lamp_scene_coordinates = LampCoordinateMode::kGround;
}
LampCoordinateMode LampSceneCoordinates() {
  return lamp_scene_coordinates;
}
void SetLampSceneCoordinates(LampCoordinateMode mode) {
  lamp_scene_coordinates = mode;
}
void LoadLampSceneCoordinatesAtStartup(std::optional<std::filesystem::path> override_dir) {
  const auto dir = override_dir ? override_dir : GetActiveUserConfigDir();
  SetLampSceneCoordinates(ReadLampSceneCoordinatesFromDoc(dir ? ReadOverlayJsonIfPresent(*dir) : nlohmann::json{}));
}

std::optional<int> ReadEntryEditPreviewStyleFromDoc(const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return std::nullopt;
  }
  const auto app = doc.find(kAppRootKey);
  if (app == doc.end() || !app->is_object()) {
    return std::nullopt;
  }
  const auto value = app->find(kEntryEditPreviewStyleKey);
  // Compare in JSON's wide domain before conversion: even UINT64_MAX must not wrap into a style.
  if (value == app->end() || !value->is_number_integer() || *value < 0 || *value >= kCrystalStyleCount) {
    return std::nullopt;
  }
  return value->get<int>();
}

void WriteEntryEditPreviewStyleToDoc(nlohmann::json& doc, int value) {
  AppObjectForWrite(doc)[kEntryEditPreviewStyleKey] = value;
}

void EraseEntryEditPreviewStyleFromDoc(nlohmann::json& doc) {
  if (!doc.is_object()) {
    return;
  }
  const auto app = doc.find(kAppRootKey);
  if (app == doc.end() || !app->is_object()) {
    return;
  }
  app->erase(kEntryEditPreviewStyleKey);
  if (app->empty()) {
    doc.erase(app);
  }
}

std::optional<float> ReadUiScaleMultiplierFromDoc(const nlohmann::json& doc) {
  if (!doc.is_object()) {
    return std::nullopt;
  }
  const auto app = doc.find(kAppRootKey);
  if (app == doc.end() || !app->is_object()) {
    return std::nullopt;
  }
  const auto value = app->find(kUiScaleMultiplierKey);
  // is_number() — integral 1 and 2 are legal spellings of 1.0 and 2.0 — but a bool is not a number
  // under it, so `true` is rejected here like everywhere else in this namespace.
  if (value == app->end() || !value->is_number()) {
    return std::nullopt;
  }
  const auto stored = value->get<double>();
  for (const float allowed : kAllowedUiScaleMultipliers) {
    // A tolerance rather than exact equality: 1.25 round-trips through JSON text exactly, but the
    // file is user-editable and "1.250" or a value typed with a stray digit should still snap to
    // the step it obviously means, while 1.3 must not.
    if (std::fabs(stored - static_cast<double>(allowed)) < 1e-4) {
      return allowed;
    }
  }
  return std::nullopt;
}

void WriteUiScaleMultiplierToDoc(nlohmann::json& doc, float value) {
  AppObjectForWrite(doc)[kUiScaleMultiplierKey] = value;
}

void EraseUiScaleMultiplierFromDoc(nlohmann::json& doc) {
  if (!doc.is_object()) {
    doc = nlohmann::json::object();
  }
  const auto app_it = doc.find(kAppRootKey);
  if (app_it == doc.end() || !app_it->is_object()) {
    return;
  }
  app_it->erase(kUiScaleMultiplierKey);
  if (app_it->empty()) {
    doc.erase(kAppRootKey);
  }
}

float LoadUiScaleMultiplierAtStartup(std::optional<std::filesystem::path> override_dir) {
  const std::optional<std::filesystem::path> dir = override_dir ? std::move(override_dir) : GetActiveUserConfigDir();
  if (!dir) {
    return kFactoryUiScaleMultiplier;
  }
  // The second read of the same file in a startup (MakeNewDocumentState reads it again once the
  // GL context exists). An unreadable file is therefore counted twice in g_downgrade_count and
  // warned about twice in the log; the user-facing notice collapses to the one generic sentence
  // either way (SurfaceUserDefaultsDowngrades prints no count), so the cost is one log line.
  return ReadUiScaleMultiplierFromDoc(ReadOverlayJsonIfPresent(*dir)).value_or(kFactoryUiScaleMultiplier);
}

void AdoptAxisPresetFacesInMemory(AxisPreset preset, const AxisPresetOverride& override) {
  const auto slot = static_cast<std::size_t>(preset);
  if (slot >= kAxisPresetSlotCount) {
    return;
  }
  // Whole-struct assignment, never "clear the fields then refill them". This scrum has already
  // spent three code-review rounds on partial updates to this exact global.
  g_axis_overrides.slots[slot] = override;
}

AxisDist EffectiveAxisPresetDist(const AxisPresetEntry& entry, AxisSlot slot) {
  AxisDist dist = FactoryAxisDist(entry, slot);
  const AxisDistOverride& stored =
      g_axis_overrides.slots[static_cast<std::size_t>(entry.id)].axes[static_cast<int>(slot)];
  // Trusted as stored: the cache is only ever filled by ParseAxisPresetOverrides, which refuses
  // a non-finite value and an out-of-set type before it gets here, and by the panel's commit,
  // which validates first.
  if (stored.mean.has_value()) {
    dist.mean = *stored.mean;
  }
  if (stored.std.has_value()) {
    dist.std = *stored.std;
  }
  if (stored.type.has_value()) {
    dist.type = *stored.type;
  }
  return dist;
}

AxisPresetOverride ReadAxisPresetOverridesFromDoc(const nlohmann::json& doc, AxisPreset preset) {
  AxisPresetOverride faces{};
  for (int axis_index = 0; axis_index < kAxisSlotCount; ++axis_index) {
    const auto slot = static_cast<AxisSlot>(axis_index);
    faces.axes[axis_index].std = ReadAxisPresetStdFromDoc(doc, preset, slot);
    faces.axes[axis_index].mean = ReadAxisPresetMeanFromDoc(doc, preset, slot);
    faces.axes[axis_index].type = ReadAxisPresetTypeFromDoc(doc, preset, slot);
  }
  return faces;
}

std::optional<float> GetUserAxisPresetStdOverride(AxisPreset preset, AxisSlot slot) {
  const auto preset_slot = static_cast<std::size_t>(preset);
  if (preset_slot >= kAxisPresetSlotCount) {
    return std::nullopt;
  }
  return g_axis_overrides.slots[preset_slot].axes[static_cast<int>(slot)].std;
}

std::optional<float> GetUserAxisPresetMeanOverride(AxisPreset preset, AxisSlot slot) {
  const auto preset_slot = static_cast<std::size_t>(preset);
  if (preset_slot >= kAxisPresetSlotCount) {
    return std::nullopt;
  }
  return g_axis_overrides.slots[preset_slot].axes[static_cast<int>(slot)].mean;
}

std::optional<AxisDistType> GetUserAxisPresetTypeOverride(AxisPreset preset, AxisSlot slot) {
  const auto preset_slot = static_cast<std::size_t>(preset);
  if (preset_slot >= kAxisPresetSlotCount) {
    return std::nullopt;
  }
  return g_axis_overrides.slots[preset_slot].axes[static_cast<int>(slot)].type;
}

void ResetUserAxisPresetOverrides() {
  g_axis_overrides = AxisPresetOverrides{};
}

bool WriteUserDefaultsFile(const std::filesystem::path& dir, const nlohmann::json& doc) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (!std::filesystem::is_directory(dir)) {
    GUI_LOG_WARNING("[GUI] User defaults: cannot create '{}' ({}); nothing was saved", PathToU8(dir), ec.message());
    return false;
  }

  const std::filesystem::path file = dir / kUserDefaultsFileName;
  std::ofstream out(file, std::ios::trunc);
  if (!out.is_open()) {
    GUI_LOG_WARNING("[GUI] User defaults: cannot write '{}'; nothing was saved", PathToU8(file));
    return false;
  }

  // Stamp here, in the single write owner, so every writer is stamped without knowing it exists —
  // and so no caller can choose otherwise. Overwriting any stamp the caller supplied is the point:
  // "this file was written by this build" has no legitimate caller-chosen value. A test that needs
  // a file claiming something else writes it raw, outside this owner (WriteRawOverlay).
  //
  // A non-object `doc` is left exactly as given. The only thing that hands one over is a test
  // staging a deliberately malformed file; stamping it would turn it into a well-formed-but-odd
  // file and quietly retire the case.
  nlohmann::json stamped = doc;
  if (stamped.is_object()) {
    stamped[kUserDefaultsOverlaySchemaVersionKey] = kUserDefaultsOverlaySchemaVersion;
  }
  out << stamped.dump(2) << '\n';
  out.flush();
  if (!out.good()) {
    GUI_LOG_WARNING("[GUI] User defaults: write to '{}' failed; the file may be incomplete", PathToU8(file));
    return false;
  }
  return true;
}

SceneDocument LoadDefaultDocument(std::optional<std::filesystem::path> override_dir, nlohmann::json* loaded_overlay) {
  SceneDocument state{};

  // An explicit override_dir still outranks everything (tests inject one directly); only the
  // no-arg production path consults the process-wide source installed from argv.
  std::optional<std::filesystem::path> dir = override_dir ? std::move(override_dir) : GetActiveUserConfigDir();
  const nlohmann::json doc = dir ? ReadOverlayJsonIfPresent(*dir) : nlohmann::json{};
  if (loaded_overlay)
    *loaded_overlay = doc;
  if (dir) {
    ApplyUserDefaultsOverlay(state, doc);
  }
  // Deliberately NOT gated behind the `if (dir)` above (code-review round 4 Major): `state` is a
  // fresh local, so it is zero-residue on every call regardless of `dir`, but g_axis_overrides is
  // a persistent global across LoadDefaultDocument()'s repeated production calls (startup,
  // every DoNew(), every DoOpen() .json import). GetUserConfigDir() can flip from available to
  // unavailable within one process (its own doc comment: the directory can become uncreatable at
  // runtime) — reusing the same `if (dir)` to guard this assignment would leave a prior call's
  // overrides live on exactly that flip, the one case this function exists to degrade from.
  g_axis_overrides = dir ? ParseAxisPresetOverrides(doc) : AxisPresetOverrides{};
  // Same rule, same reason, for the second namespace-2 member: unconditional whole-value assignment
  // rather than a loop gated on `dir`, so a directory that becomes unavailable mid-process cannot
  // leave a prior call's shortcuts live.
  g_user_wedge_presets = dir ? ParseWedgePresetOverrides(doc) : std::vector<WedgeMillerTriple>{};

  // The override file is user-editable, so the read path — not just the write path — has to
  // enforce eligibility. Otherwise "which fields may be defaults" would be advisory metadata
  // that anyone can step around with a text editor. The same call also applies the `app` root
  // key, which is the ONLY channel that may decide those fields — the two are one function
  // because their order is what makes both halves true (see its declaration).


  // Namespace 4 (collections): a key path into these carries a document-local index, so they
  // are never written as defaults — but clear them anyway so a hand-edited file cannot make a
  // new document start with someone else's crystals/layers/filters/raypath_color. Must track
  // kCollectionFields (defaults_presenter.hpp) exactly — that list, not this line count, is the
  // single source of truth for which containers are namespace 4.
  state.crystals.clear();
  state.layers.clear();
  state.filters.clear();
  state.raypath_color.clear();
  state.exclusive_colors = false;
  state.raypath_color_mode = kDocumentColorPainter;
  state.natural_visible = true;


  return state;
}

}  // namespace lumice::gui

namespace lumice::gui {

namespace {

using nlohmann::json;

bool IsExcludedRootKey(std::string_view key) {
  for (const char* excluded : kDiffEngineExcludedRootKeys) {
    if (key == excluded) {
      return true;
    }
  }
  return false;
}

// Split "renderer.lens_type" into {"renderer", "lens_type"}.
//
// Deliberately NOT nlohmann's json_pointer: that form needs '/' separators plus ~0/~1 escaping,
// so every call site would have to convert and stay correct about escaping for keys that may
// grow. Walking a token vector has no escape rules to get wrong, and the panel already speaks
// dot-paths because that is what the user reads in the file.
std::vector<std::string> SplitKeyPath(const std::string& key_path) {
  std::vector<std::string> tokens;
  std::string current;
  for (const char c : key_path) {
    if (c == '.') {
      tokens.push_back(current);
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  tokens.push_back(current);
  return tokens;
}

const json* FindByPath(const json& root, const std::vector<std::string>& tokens) {
  const json* node = &root;
  for (const auto& token : tokens) {
    if (!node->is_object()) {
      return nullptr;
    }
    const auto it = node->find(token);
    if (it == node->end()) {
      return nullptr;
    }
    node = &(*it);
  }
  return node;
}

void SetByPath(json& root, const std::vector<std::string>& tokens, const json& value) {
  json* node = &root;
  std::string walked;
  for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
    walked += (i == 0 ? "" : ".") + tokens[i];
    json& child = (*node)[tokens[i]];
    if (!child.is_object()) {
      // A scalar (or a stale array) sitting where an object belongs would make the assignment
      // below throw. The override file is hand-editable, so this is reachable; replacing the
      // node is the only way to honor the write the user just asked for.
      //
      // Replacing it DISCARDS whatever was there, which is a data loss — so it goes through the
      // one degradation channel rather than happening quietly. Silent discard is the failure
      // family this scrum's invariant I3 exists to close (the GUI dropping randomization data was
      // the same shape), and a user who hand-edited this file is exactly the user who would
      // otherwise never learn their edit was overwritten.
      //
      // Only when something was actually THERE, though: operator[] default-constructs a null for
      // a key the document does not have yet, and that is the ordinary path for every first write
      // to a nested key. Reporting it would fire a data-loss notice on a document that lost
      // nothing — and a warning that cries wolf on the common case is how the real one gets
      // dismissed unread.
      if (!child.is_null()) {
        NoteUserDefaultsDowngrade("'" + walked +
                                  "' in your personal defaults file held a value where a group of "
                                  "settings was expected, so it was replaced and its contents were lost.");
      }
      child = json::object();
    }
    node = &child;
  }
  (*node)[tokens.back()] = value;
}

// Erase `tokens` from `root`, then prune every parent object the erase left empty. Returns true
// when something was actually removed.
bool ErasePath(json& root, const std::vector<std::string>& tokens) {
  if (!root.is_object()) {
    return false;
  }
  const std::string& head = tokens.front();
  const auto it = root.find(head);
  if (it == root.end()) {
    return false;
  }
  if (tokens.size() == 1) {
    root.erase(it);
    return true;
  }
  const std::vector<std::string> rest(tokens.begin() + 1, tokens.end());
  if (!ErasePath(*it, rest)) {
    return false;
  }
  if (it->is_object() && it->empty()) {
    root.erase(it);
  }
  return true;
}

// The recursive comparison itself (plan §3.2 ②). Objects recurse over the UNION of both sides'
// keys, so a key present on only one side still produces a row (with json() — i.e. null — on the
// missing side). Everything else, arrays included, is a leaf and becomes exactly one row.
void WalkDiff(const std::string& key_prefix, const json& node_a, const json& node_b,
              std::vector<DefaultDiffRow>& out_rows) {
  if (node_a.is_object() && node_b.is_object()) {
    std::vector<std::string> keys;
    for (auto it = node_a.begin(); it != node_a.end(); ++it) {
      keys.push_back(it.key());
    }
    for (auto it = node_b.begin(); it != node_b.end(); ++it) {
      if (node_a.find(it.key()) == node_a.end()) {
        keys.push_back(it.key());
      }
    }
    for (const auto& key : keys) {
      const auto a_it = node_a.find(key);
      const auto b_it = node_b.find(key);
      WalkDiff(key_prefix + "." + key, a_it != node_a.end() ? *a_it : json(), b_it != node_b.end() ? *b_it : json(),
               out_rows);
    }
    return;
  }

  DefaultDiffRow row;
  row.key_path = key_prefix;
  row.current_value = node_a;
  row.default_value = node_b;
  out_rows.push_back(std::move(row));
}

// The effective defaults a NEW document would start from: factory values with the saved sparse
// override applied. Deliberately reuses ApplyUserDefaultsOverlay — the same function
// LoadDefaultDocument() applies — so the panel can never show a "default" the New path would not
// actually produce (invariant I1's failure mode is exactly two divergent resolution paths).
SceneDocument EffectiveDefaultState(const json& overlay_doc) {
  SceneDocument defaults{};
  ApplyUserDefaultsOverlay(defaults, overlay_doc);
  return defaults;
}

// Serialize `current` into `out`. False (with `out` untouched) when the serializer threw — see the
// callers for why that must not be turned into a partial write.
bool SerializeCurrentState(const SceneDocument& current, json& out) {
  try {
    out = json::parse(SerializeGuiStateJson(current));
  } catch (const std::exception& e) {
    // SerializeGuiStateJson builds its document programmatically, so this is not expected; log
    // rather than abort, because a panel that cannot serialize must still not take the app down.
    GUI_LOG_WARNING("[GUI] Defaults panel: could not serialize the current state ({}); nothing was changed", e.what());
    return false;
  }
  return true;
}

// Drop one key path from `doc`, so it falls back to the factory value. Empty parent objects left
// behind are pruned, keeping the file readable by hand.
void EraseKeyPath(json& doc, const std::string& key_path) {
  ErasePath(doc, SplitKeyPath(key_path));
}

}  // namespace

json ReadActiveOverlayDoc() {
  const auto dir = GetActiveUserConfigDir();
  if (!dir) {
    return json::object();
  }
  return ReadOverlayJsonIfPresent(*dir);
}

bool WriteActiveOverlayDoc(const json& doc) {
  const auto dir = GetActiveUserConfigDir();
  if (!dir) {
    GUI_LOG_WARNING("[GUI] User defaults: no user-config directory available; nothing was saved");
    return false;
  }
  return WriteUserDefaultsFile(*dir, doc);
}

std::vector<DefaultDiffRow> BuildDefaultDiffRows(const SceneDocument& current) {
  return BuildDefaultDiffRows(current, ReadActiveOverlayDoc());
}

std::vector<DefaultDiffRow> BuildDefaultDiffRows(const SceneDocument& current, const nlohmann::json& overlay_doc) {
  json current_json;
  json default_json;
  // The literal factory document, serialized ONCE for the whole walk rather than re-derived per
  // row: SceneDocument{} with nothing layered over it, which is what factory_value reports.
  json factory_json;
  try {
    current_json = json::parse(SerializeGuiStateJson(current));
    default_json = json::parse(SerializeGuiStateJson(EffectiveDefaultState(overlay_doc)));
    factory_json = json::parse(SerializeGuiStateJson(SceneDocument{}));
  } catch (const std::exception& e) {
    // SerializeGuiStateJson builds its document programmatically, so this is not expected; log
    // rather than abort, because a panel that cannot list rows must still not take the app down.
    GUI_LOG_WARNING("[GUI] Defaults panel: could not serialize state for comparison ({})", e.what());
    return {};
  }

  std::vector<DefaultDiffRow> rows;
  for (auto it = current_json.begin(); it != current_json.end(); ++it) {
    if (IsExcludedRootKey(it.key())) {
      continue;
    }
    const auto default_it = default_json.find(it.key());
    WalkDiff(it.key(), *it, default_it != default_json.end() ? *default_it : json(), rows);
  }

  for (auto& row : rows) {
    row.has_saved_override = DocHasKeyPath(overlay_doc, row.key_path);
    // Absent from the factory document reads as null, the same convention WalkDiff already uses
    // for a key only one side has (FormatDiffValue renders it as "(absent)").
    const json* factory = FindByPath(factory_json, SplitKeyPath(row.key_path));
    row.factory_value = factory != nullptr ? *factory : json();
  }

  std::sort(rows.begin(), rows.end(),
            [](const DefaultDiffRow& a, const DefaultDiffRow& b) { return a.key_path < b.key_path; });
  return rows;
}

std::string FormatDiffValue(const nlohmann::json& value) {
  if (value.is_null()) {
    // Only reachable for a key one side does not have (an optional key such as
    // sun.custom_spectrum). "null" would read as a value; this reads as what it is.
    return "(absent)";
  }
  if (value.is_string()) {
    return value.get<std::string>();
  }
  if (value.is_boolean()) {
    return value.get<bool>() ? "true" : "false";
  }
  if (value.is_number_integer()) {
    return std::to_string(value.get<long long>());
  }
  if (value.is_number_float()) {
    // %.6g keeps 0.1 as "0.1" instead of "0.100000" while still separating values that differ in
    // the 6th significant digit. Display only — see the header note on comparison being raw.
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.6g", value.get<double>());
    return buffer;
  }
  if (value.is_array()) {
    // Element-wise rather than dump(): a color triple stored as float and widened to double comes
    // back out of dump() as "[0.800000011920929, 0.20000000298023224, ...]", which is unreadable
    // and — worse — invites the reader to believe the extra digits are the setting. Recursing
    // through this same function keeps one formatting rule for a value whether it stands alone or
    // sits in an array.
    std::string out = "[";
    for (std::size_t i = 0; i < value.size(); ++i) {
      if (i != 0) {
        out += ", ";
      }
      out += FormatDiffValue(value[i]);
    }
    out += "]";
    return out;
  }
  return value.dump();
}

bool RowNeedsAdoption(const DefaultDiffRow& row) {
  return row.current_value != row.default_value;
}

bool RowWouldChangeOnSave(const DefaultDiffRow& row, bool checked) {
  if (checked != row.has_saved_override) {
    // Save would add the key, or remove it. Either way the file moves.
    return true;
  }
  if (!checked) {
    // Absent before, absent after.
    return false;
  }
  // Present on both sides: it comes down to the value Save would write.
  return row.current_value != row.default_value;
}

bool DocHasKeyPath(const nlohmann::json& doc, const std::string& key_path) {
  return FindByPath(doc, SplitKeyPath(key_path)) != nullptr;
}

std::vector<std::pair<std::string, nlohmann::json>> CollectJsonLeaves(const std::string& root_key,
                                                                      const nlohmann::json& node) {
  // The same node on both sides: WalkDiff's union-of-keys recursion degenerates to a plain leaf
  // walk, and reusing it (rather than writing the three-line recursion again) is the point — the
  // leaf rule stays defined in one place.
  std::vector<DefaultDiffRow> rows;
  WalkDiff(root_key, node, node, rows);
  std::vector<std::pair<std::string, nlohmann::json>> leaves;
  leaves.reserve(rows.size());
  for (auto& row : rows) {
    leaves.emplace_back(std::move(row.key_path), std::move(row.current_value));
  }
  return leaves;
}

bool ApplyCheckedRowsToDoc(nlohmann::json& doc, const std::vector<DefaultDiffRow>& rows,
                           const std::set<std::string>& checked_key_paths, const SceneDocument& current) {
  json current_json;
  // Deliberately before the first mutation, which is what makes this all-or-nothing: it is the
  // only way this function can fail, so once the loop starts there is no half-applied state to
  // roll back. Same mechanism ApplyAcceptedDefaultsToDoc used before it was folded into this one.
  if (!SerializeCurrentState(current, current_json)) {
    return false;
  }
  for (const auto& row : rows) {
    const auto tokens = SplitKeyPath(row.key_path);
    if (tokens.empty() || IsExcludedRootKey(tokens.front())) {
      // Defense in depth: BuildDefaultDiffRows never emits an excluded key, but this is the only
      // place that turns a row into a written key, and a namespace-4 key path in the file would
      // be read back by MakeNewDocumentState.
      continue;
    }
    if (checked_key_paths.find(row.key_path) == checked_key_paths.end()) {
      EraseKeyPath(doc, row.key_path);
    } else if (const json* value = FindByPath(current_json, tokens)) {
      SetByPath(doc, tokens, *value);
    } else {
      ErasePath(doc, tokens);
    }
  }
  return true;
}

}  // namespace lumice::gui

namespace lumice::gui {
CustomWedgeInputFeedback EvaluateCustomWedgeInput(int h, int k, int l) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = 0.0f;
  int invalid_index = -1;
  // The one documented failure of this call is a NULL out-pointer, and both are addresses of
  // locals here, so there is no error path to translate. The locals are initialised above anyway,
  // which is what makes ignoring the code safe rather than merely convenient.
  (void)LUMICE_ConvertMillerIndexToWedgeAngle(h, k, l, 3, &state, &angle, &invalid_index);

  CustomWedgeInputFeedback fb;
  fb.state = state;
  fb.angle_deg = angle;
  fb.can_apply = (state == LUMICE_MILLER_VALID);

  // Everything below is a lookup on (state, invalid_index). No branch reads h, k or l.
  switch (state) {
    case LUMICE_MILLER_VALID:
      break;  // Nothing to say: the angle beside the boxes is the whole answer.
    case LUMICE_MILLER_NO_CONE:
      fb.message =
          "h = 0 means this side has no pyramidal cap. A wedge angle cannot express that; set the pyramid height to 0 "
          "instead.";
      break;
    case LUMICE_MILLER_INCOMPLETE:
      // Unreachable from three integer boxes; kept so the mapping covers the enum rather than the
      // subset today's caller happens to produce.
      fb.message = "Enter all three of h, k and l.";
      break;
    case LUMICE_MILLER_INVALID:
      switch (invalid_index) {
        case 0:
          fb.message = "h must not be negative.";
          break;
        case 1:
          fb.message =
              "k must be 0. A second-order pyramidal face is rotated off the prism edges, which is not a shape this "
              "crystal model can express.";
          break;
        case 2:
          fb.message = "l must not be negative.";
          break;
        default:
          // -1. Deliberately names no box: both integers are well formed on their own
          // and it is their RATIO that lands outside the buildable range, so highlighting either
          // would point at a number that is not wrong.
          fb.message =
              "The h:l ratio makes a face outside the buildable range, so no wedge angle can be built from it.";
          break;
      }
      break;
  }
  return fb;
}


}  // namespace lumice::gui

namespace lumice::gui {
void DefaultsPresenter::Open(const SceneDocument& current, nlohmann::json stored) {
  snapshot_ = stored.is_object() ? std::move(stored) : nlohmann::json::object();
  working_ = snapshot_;
  Anchor(current);
}
void DefaultsPresenter::Refresh(const SceneDocument& current) {
  rows_ = BuildDefaultDiffRows(current, snapshot_);
}
void DefaultsPresenter::Anchor(const SceneDocument& current) {
  Refresh(current);
  checked_.clear();
  opening_values_.clear();
  for (const auto& row : rows_) {
    if (RowNeedsAdoption(row) || row.has_saved_override)
      checked_.insert(row.key_path);
    opening_values_.emplace(row.key_path, row.current_value);
  }
  initial_checked_ = checked_;
}
void DefaultsPresenter::SetChecked(const std::string& key, bool checked) {
  if (checked)
    checked_.insert(key);
  else
    checked_.erase(key);
}
bool DefaultsPresenter::Checked(const std::string& key) const {
  return checked_.count(key) != 0;
}
bool DefaultsPresenter::MembershipEdited(const std::string& key) const {
  return Checked(key) != (initial_checked_.count(key) != 0);
}
bool DefaultsPresenter::ValueEdited(const DefaultDiffRow& row) const {
  const auto it = opening_values_.find(row.key_path);
  return it != opening_values_.end() && it->second != row.current_value;
}
void DefaultsPresenter::ResetRows() {
  checked_.clear();
}
bool DefaultsPresenter::Preview(const SceneDocument& current, nlohmann::json& out) const {
  out = working_;
  return ApplyCheckedRowsToDoc(out, rows_, checked_, current);
}
bool DefaultsPresenter::Commit(const SceneDocument& current) {
  nlohmann::json next;
  if (!Preview(current, next) || !WriteActiveOverlayDoc(next))
    return false;
  for (const auto& entry : kAxisPresets)
    AdoptAxisPresetFacesInMemory(entry.id, ReadAxisPresetOverridesFromDoc(next, entry.id));
  AdoptWedgePresetOverridesInMemory(ReadWedgePresetsFromDoc(next));
  SetLampMainCoordinates(ReadLampMainCoordinatesFromDoc(next));
  SetLampSceneCoordinates(ReadLampSceneCoordinatesFromDoc(next));
  working_ = next;
  snapshot_ = std::move(next);
  Anchor(current);
  return true;
}
}  // namespace lumice::gui

namespace lumice::gui {
bool IsBuiltInWedgeMillerIndex(int h, int k, int l) {
  if (k != 0) {
    return false;  // no built-in has one; {h,0,-h,l} is what the labels say
  }
  for (const auto& entry : kWedgePresetIndices) {
    if (entry.h == h && entry.l == l) {
      return true;
    }
  }
  return false;
}

bool DefaultsPresenter::HasPresetOverride(AxisPreset preset) const {
  const auto stored = ReadAxisPresetOverridesFromDoc(working_, preset);
  for (const auto& axis : stored.axes)
    if (axis.mean || axis.std || axis.type)
      return true;
  return false;
}
AxisDist DefaultsPresenter::PresetDist(const AxisPresetEntry& entry, AxisSlot slot) const {
  AxisDist dist = FactoryAxisDist(entry, slot);
  if (auto value = ReadAxisPresetMeanFromDoc(working_, entry.id, slot))
    dist.mean = *value;
  if (auto value = ReadAxisPresetStdFromDoc(working_, entry.id, slot))
    dist.std = *value;
  if (auto value = ReadAxisPresetTypeFromDoc(working_, entry.id, slot))
    dist.type = *value;
  return dist;
}
std::string DefaultsPresenter::WedgeRefusal(std::optional<size_t> index, WedgeMillerTriple triple) const {
  const auto saved = ReadWedgePresetsFromDoc(working_);
  if (index && *index >= saved.size())
    return "The preset no longer exists.";
  const auto feedback = EvaluateCustomWedgeInput(triple.h, triple.k, triple.l);
  if (!feedback.can_apply)
    return feedback.message;
  if (IsBuiltInWedgeMillerIndex(triple.h, triple.k, triple.l))
    return "That preset is already available.";
  for (size_t i = 0; i < saved.size(); ++i) {
    if (index && i == *index)
      continue;
    if (saved[i].h == triple.h && saved[i].k == triple.k && saved[i].l == triple.l)
      return "That preset is already available.";
  }
  return {};
}
bool DefaultsPresenter::SetWedge(std::optional<size_t> index, WedgeMillerTriple triple) {
  if (!WedgeRefusal(index, triple).empty())
    return false;
  auto saved = ReadWedgePresetsFromDoc(working_);
  if (index)
    saved[*index] = triple;
  else
    saved.push_back(triple);
  WriteWedgePresetsToDoc(working_, saved);
  return true;
}
}  // namespace lumice::gui

namespace lumice::gui {
std::string FormatMillerIndices(int h, int k, int l) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "{%d,%d,%lld,%d}", h, k, -(static_cast<long long>(h) + k), l);
  return buf;
}

std::string FormatWedgePresetLabel(int h, int l, float angle_deg) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%s %.3f\xc2\xb0", FormatMillerIndices(h, 0, l).c_str(),
                static_cast<double>(angle_deg));
  return buf;
}


}  // namespace lumice::gui
