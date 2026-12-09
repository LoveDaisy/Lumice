#pragma once
#ifndef LUMICE_GUI_USER_DEFAULTS_HPP
#define LUMICE_GUI_USER_DEFAULTS_HPP

// User-level default values: field eligibility + the sparse override-file contract.
//
// Two orthogonal halves live here:
//
//   1. Eligibility (header-only, pure). "May this SceneDocument top-level field be stored as a
//      personal default?" is DERIVED from the field-tier registry in gui_state_tiers.hpp —
//      the single source that scripts/check_policies.py already forces every SceneDocument field
//      into. There is deliberately NO hand-written "fields that may be defaults" list here:
//      a second schema would drift the first time someone adds a field and forgets it.
//
//   2. The override store (declared here, defined in user_defaults.cpp). The on-disk artifact
//      is a PARTIAL SceneDocument JSON plus a sibling "presets" section, living in the OS user
//      config directory. The SceneDocument half needs no new merge logic: the existing
//      deserializer is already "missing key = factory value" (file_io.cpp
//      ParseRendererFromGuiJson et al.), so a sparse document read through it yields exactly
//      "factory defaults with the user's keys applied".
//
// The split is not cosmetic. Half 1 has no dependency on file_io.cpp, so it is unit-testable
// from unit_correctness_test (which links lumice_obj only); half 2 calls into file_io.cpp and
// is therefore exercised from a target that links lumice_gui_obj — gui_unit_test for the cases
// that need no frame, gui_test for the ones that do.

#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "presenter/axis_presets.hpp"
#include "presenter/scene_document.hpp"
#include "presenter/state_tiers.hpp"

namespace lumice::gui {

// ==================================================================================================
// Part 1 — eligibility (pure, header-only)
// ==================================================================================================

enum class DefaultEligibility {
  kEligible,     // may be stored as a personal default
  kIneligible,   // may NOT — see IneligibleReason
  kUnregistered  // name is in neither governance table; only reachable via a typo or a field that
                 // escaped scripts/check_policies.py. Never a legitimate verdict.
};

enum class IneligibleReason {
  kNone,            // paired with kEligible / kUnregistered
  kDerivedRuntime,  // kDerivedFieldsExcludeList: outputs / runtime-derived state
  kSessionOnly,     // FieldTier::kSession: explicitly not persisted
  kCollection,      // namespace 4: crystals / layers / filters / raypath_color — a key path into
                    // these contains a document-local index, which is meaningless as a default
  kNotSerialized,   // in no persisted schema at all (FieldTier::kDisplay)
  kAppPreference,   // an application preference (the log-level trio, the log panel's open state,
                    // the left panel's collapsed state) rather than anything the document
                    // expresses, and with no storage channel of its own yet. NOT the verdict for
                    // an app preference that HAS one: use_gpu_backend is stored under the `app`
                    // root key and is therefore kEligible — see kFieldTierTable's
                    // app_preference_eligible bit.
};

// Fields the user override file must never be able to fill in, keyed by the mechanism that
// makes them ineligible rather than by an enumerated name list (the list IS kFieldTierTable).
inline constexpr const char* kCollectionFields[] = {
  "crystals",
  "layers",
  "filters",
  "raypath_color",
};

// FieldTier::kView members that SerializeGuiStateJson does NOT emit a root key for, i.e.
// `kView \ serialized`. These are app preferences (namespace 3), not document view state.
//
// This list is a one-hand recomputation against SerializeGuiStateJson, NOT a transcription of
// the design doc: test_user_defaults_ac2_kview_difference_set (test/gui/functional/
// test_gui_user_defaults.cpp) re-derives it at test time by serializing a factory SceneDocument and
// probing for each kView field's expected root key, so a future change that starts (or stops)
// serializing one of these turns the test red instead of silently widening eligibility.
inline constexpr const char* kUnserializedViewFields[] = {
  "left_panel_collapsed", "gui_log_level",  "core_log_level",
  "log_to_file",          "log_panel_open", "entry_edit_preview_style",
};

struct EligibilityVerdict {
  DefaultEligibility eligibility = DefaultEligibility::kUnregistered;
  IneligibleReason reason = IneligibleReason::kNone;
};

namespace user_defaults_detail {

template <std::size_t N>
constexpr bool Contains(const char* const (&list)[N], std::string_view name) {
  for (std::size_t i = 0; i < N; ++i) {
    if (name == list[i]) {
      return true;
    }
  }
  return false;
}

}  // namespace user_defaults_detail

// Resolve whether a SceneDocument top-level field may be stored as a personal default.
// Total over the governance union (kFieldTierTable + kDerivedFieldsExcludeList); anything else
// returns kUnregistered, which the AC1 test treats as a failure.
inline EligibilityVerdict ResolveDefaultEligibility(std::string_view field_name) {
  if (user_defaults_detail::Contains(kDerivedFieldsExcludeList, field_name)) {
    return { DefaultEligibility::kIneligible, IneligibleReason::kDerivedRuntime };
  }
  for (const auto& entry : kFieldTierTable) {
    if (field_name != entry.name) {
      continue;
    }
    switch (entry.tier) {
      case FieldTier::kSession:
        return { DefaultEligibility::kIneligible, IneligibleReason::kSessionOnly };
      case FieldTier::kStructHard:
        // Both current members (filters / raypath_color) are collections.
        return { DefaultEligibility::kIneligible, IneligibleReason::kCollection };
      case FieldTier::kStructSoft:
        if (user_defaults_detail::Contains(kCollectionFields, field_name)) {
          return { DefaultEligibility::kIneligible, IneligibleReason::kCollection };
        }
        // sun / sim / renderer — the singleton document config (namespace 1) — and
        // use_gpu_backend, whose channel is the `app` root key (namespace 3) instead. This
        // verdict says WHETHER the field may be a personal default, not THROUGH WHICH half of
        // the override file: nothing consumes it to route a write, and a field's channel is
        // registered on its kFieldTierTable row (app_preference_eligible). It used to read
        // `auto_diff_excluded` here to hold use_gpu_backend back, which was a proxy for a
        // question that bit does not answer — that is the coupling this branch no longer has.
        return { DefaultEligibility::kEligible, IneligibleReason::kNone };
      case FieldTier::kDisplay:
        // Currently only raypath_color_mode. Neither SerializeGuiStateJson nor
        // DeserializeGuiStateJson touches it, so it is not in the persisted schema this
        // override file reuses. Making it default-able would first require extending the .lmc
        // format itself to persist it — an orthogonal, larger decision.
        return { DefaultEligibility::kIneligible, IneligibleReason::kNotSerialized };
      case FieldTier::kView:
        if (!entry.app_preference_eligible && user_defaults_detail::Contains(kUnserializedViewFields, field_name)) {
          return { DefaultEligibility::kIneligible, IneligibleReason::kAppPreference };
        }
        return { DefaultEligibility::kEligible, IneligibleReason::kNone };
    }
  }
  return { DefaultEligibility::kUnregistered, IneligibleReason::kNone };
}

inline const char* IneligibleReasonLabel(IneligibleReason reason) {
  switch (reason) {
    case IneligibleReason::kNone:
      return "none";
    case IneligibleReason::kDerivedRuntime:
      return "derived-runtime";
    case IneligibleReason::kSessionOnly:
      return "session-only";
    case IneligibleReason::kCollection:
      return "collection";
    case IneligibleReason::kNotSerialized:
      return "not-serialized";
    case IneligibleReason::kAppPreference:
      return "app-preference";
  }
  return "unknown";
}

// Number of fields ResetIneligibleScalarFields() (user_defaults.cpp) explicitly restores to
// their factory value after the DOCUMENT half of an overlay is applied. Those are the fields the
// document half must never decide, but which are nonetheless structurally ordinary serializable
// scalars — i.e. a hand-edited override file could put one at the top level and have the
// deserializer read it. Predicate: app_preference_eligible, the bit that says a field's only
// legitimate default channel is the `app` root key.
// A coverage assertion in the AC1 test ties this constant to that predicate's population, so
// adding another such field turns the test red instead of silently leaving a hole.
// The predicate used to be `tier == kStructSoft && auto_diff_excluded`, which named the same one
// field for a reason unrelated to defaults; a second app preference registered under any other
// tier would have slipped straight past it.
inline constexpr std::size_t kIneligibleScalarResetFieldCount = 3;

// --------------------------------------------------------------------------------------------------
// Where a process reads personal defaults from — the CLI surface (pure, header-only)
// --------------------------------------------------------------------------------------------------
//
// Everything down to ResolveUserConfigSource() is pure argv/enum arithmetic with no dependency on
// GetUserConfigDir(), so it stays in Part 1 and is unit-testable from unit_correctness_test. The
// process-wide setter that consumes the result lives in Part 2 (it has to call GetUserConfigDir()).

enum class UserConfigSource {
  kAutoDetect,   // GetUserConfigDir() — the interactive application's default
  kDisabled,     // --no-user-config: skip the directory lookup entirely, factory values only
  kExplicitDir,  // --user-config <path>: use the caller-supplied directory
};

enum class UserConfigArgPresence {
  kAbsent,        // neither --user-config nor --no-user-config appeared
  kDisableFlag,   // --no-user-config
  kExplicitFlag,  // --user-config <path>
};

struct ParsedUserConfigArg {
  UserConfigArgPresence presence = UserConfigArgPresence::kAbsent;
  std::filesystem::path explicit_dir;  // meaningful only when presence == kExplicitFlag
  // A bare trailing `--user-config` with no path after it. Presence stays kAbsent (the flag
  // cannot be honored), but the caller must be able to SAY so: silently starting in auto-detect
  // while the user believes an explicit directory took effect is the expensive failure here —
  // the startup log would even print "auto-detect", actively pointing away from the typo.
  bool missing_value = false;
};

// Shared by LumiceGUI's main() and gui_test's main() so the two binaries cannot drift on CLI
// syntax. Deliberately does NOT decide what "no flag at all" means — that differs per binary and
// belongs to ResolveUserConfigSource() below. When both flags appear the last one wins, matching
// the tolerant style of the other argv loops in those two files (no hard error).
inline ParsedUserConfigArg ParseUserConfigArg(int argc, char** argv) {
  ParsedUserConfigArg result;
  for (int i = 1; i < argc; ++i) {
    std::string_view arg(argv[i]);
    if (arg == "--no-user-config") {
      result.presence = UserConfigArgPresence::kDisableFlag;
      result.missing_value = false;
    } else if (arg == "--user-config") {
      if (i + 1 < argc) {
        result.presence = UserConfigArgPresence::kExplicitFlag;
        result.explicit_dir = argv[++i];
        result.missing_value = false;
      } else {
        result.missing_value = true;
      }
    }
  }
  return result;
}

// The default each binary falls back to when neither flag was passed. These are named constants
// rather than literals inlined in the two main() bodies because the second one is this whole
// task's only behavior change, and a literal there would have no automated regression signal:
// CI machines carry no user_defaults.json, so silently reverting the test harness to kAutoDetect
// would stay green on CI and only surface as drifted reference images on a developer's machine —
// exactly the failure mode the isolation switch exists to remove. As constants they are asserted
// in test/unit-correctness/gui/test_user_defaults_eligibility.cpp.
inline constexpr UserConfigSource kInteractiveAppUserConfigDefault = UserConfigSource::kAutoDetect;
inline constexpr UserConfigSource kTestHarnessUserConfigDefault = UserConfigSource::kDisabled;

// Map a parsed flag onto the source a binary should install, given that binary's own default for
// "no flag passed". Pure, so both mains share one mapping and it can be asserted directly.
inline UserConfigSource ResolveUserConfigSource(UserConfigArgPresence presence, UserConfigSource default_source) {
  switch (presence) {
    case UserConfigArgPresence::kDisableFlag:
      return UserConfigSource::kDisabled;
    case UserConfigArgPresence::kExplicitFlag:
      return UserConfigSource::kExplicitDir;
    case UserConfigArgPresence::kAbsent:
      return default_source;
  }
  return default_source;
}

// ==================================================================================================
// Part 2 — the override store (defined in user_defaults.cpp)
// ==================================================================================================

inline constexpr const char* kUserDefaultsFileName = "user_defaults.json";

// Provenance stamp for the override file: which generation of this program's key space wrote it.
// Stamped by WriteUserDefaultsFile (the single write owner), so every writer gets it without
// knowing it exists.
//
// It RECORDS, it does not gate and it does not migrate. Nothing in the load path branches on it:
// a file from a newer build still has every one of its other keys applied, because an overlay is
// a bag of independent hints that each already fall back to the factory value when absent, so
// rejecting the bag over one key from the future is strictly worse than today's "ignore the keys
// you don't know". (That is the opposite of the `.lmc` policy, where a document read only in part
// must not be displayed as if it were whole.) The one thing a stamp mismatch produces is a notice
// through NoteUserDefaultsDowngrade.
//
// Its point is future-facing: a key whose NAME and VALUE stay the same while its MEANING moves is
// invisible to the key-existence/value-shape probing every migration in this codebase actually
// uses. `presets.axis.*` stores a bare zenith-std whose meaning depends on ClassifyAxisPreset's
// threshold constants — move those and a stored value silently maps to a different preset. The
// discriminator has to be in the stored files BEFORE that change, which is why it is written now
// while nothing reads it.
//
// ⚠️ Coupling with kGuiStateSchemaVersion (file_io.hpp) — the `.lmc`/SceneDocument payload version.
// TWO INDEPENDENT COUNTERS, deliberately NOT aligned; do not assume they move together, and do
// not renumber one to match the other. They answer different questions over overlapping but
// unequal key spaces (`presets.*` is overlay-only; `layers` is `.lmc`-only and is excluded from
// the overlay wholesale). A semantic change to a field BOTH can carry must be evaluated against
// both counters.
inline constexpr const char* kUserDefaultsOverlaySchemaVersionKey = "defaults_schema_version";
inline constexpr int kUserDefaultsOverlaySchemaVersion = 1;

// Pure OS config-directory computation — no environment reads, no filesystem IO, so all three
// are testable on any host regardless of which platform it actually is. An absent OR EMPTY
// input string counts as "unset" (the XDG spec says so explicitly, and an empty %APPDATA% /
// $HOME would otherwise produce a relative path next to the CWD).
inline std::optional<std::filesystem::path> ComputeWindowsConfigDir(const std::optional<std::string>& appdata) {
  if (!appdata || appdata->empty()) {
    return std::nullopt;
  }
  return std::filesystem::path(*appdata) / "Lumice";
}

inline std::optional<std::filesystem::path> ComputeMacConfigDir(const std::optional<std::string>& home) {
  if (!home || home->empty()) {
    return std::nullopt;
  }
  return std::filesystem::path(*home) / "Library" / "Application Support" / "Lumice";
}

inline std::optional<std::filesystem::path> ComputeLinuxConfigDir(const std::optional<std::string>& xdg_config_home,
                                                                  const std::optional<std::string>& home) {
  if (xdg_config_home && !xdg_config_home->empty()) {
    return std::filesystem::path(*xdg_config_home) / "lumice";
  }
  if (home && !home->empty()) {
    return std::filesystem::path(*home) / ".config" / "lumice";
  }
  return std::nullopt;
}

// The real per-user config directory for this platform, created on demand. Returns nullopt
// (after a GUI_LOG_WARNING) when the environment gives us nothing to anchor to or the
// directory cannot be created — callers must degrade, never abort.
std::optional<std::filesystem::path> GetUserConfigDir();

// The directory the CURRENT process reads and writes personal defaults in, per the source
// installed by SetUserConfigSourceForProcess (nullopt under --no-user-config, or when the OS gave
// us no config directory to anchor to).
//
// Public so that the defaults panel's diff/write layer (defaults_diff.cpp) resolves the SAME
// directory LoadDefaultDocument() reads from. Re-deriving the directory there instead would let
// "the defaults the panel shows" and "the defaults a New document gets" drift apart silently,
// which is exactly the split invariant I1 exists to prevent.
std::optional<std::filesystem::path> GetActiveUserConfigDir();

// Install the process-wide source that LoadDefaultDocument()'s no-arg path resolves against.
// All three production call sites (main.cpp startup, DoNew(), DoOpen()'s JSON import) call it
// with no argument, so this one setting covers them without threading a directory through each.
//
// Call it once, in main(), before the first LoadDefaultDocument(). It is not built for repeated
// runtime switching: a test that needs a different source for its own scope must save and restore
// (see ScopedUserConfigSource in test/gui/functional/test_gui_user_defaults.cpp). Left unset, the
// source is kAutoDetect — i.e. a binary that never calls this behaves exactly as before the
// switch existed.
void SetUserConfigSourceForProcess(UserConfigSource source, std::filesystem::path explicit_dir = {});

// Read `<dir>/user_defaults.json`. Three distinct outcomes, deliberately not collapsed:
//   - file absent      → empty object, downgrade counter untouched (this is the FIRST-RUN path
//                        and by far the most common one; counting it would make the notice
//                        fire for every user who has never saved a default)
//   - file unreadable / not valid JSON / not a JSON object → empty object, ONE downgrade counted
//   - file parses      → the parsed object
nlohmann::json ReadOverlayJsonIfPresent(const std::filesystem::path& dir);

// Apply the SceneDocument half of an override document.
//
// Contract note: this REPLACES `state` with "factory defaults + the document's keys"; it does
// not merge into whatever `state` happened to hold. That is what the reuse of
// DeserializeGuiStateJson buys us (it resets to SceneDocument{} then fills), and the sole
// production caller passes a freshly constructed SceneDocument, so the two are equivalent there.
// On a field-level type error the whole overlay is discarded (`state` untouched) and one
// downgrade is counted — a partially applied overlay would be worse than none.
void ApplyUserDefaultsOverlay(SceneDocument& state, const nlohmann::json& doc);

// --------------------------------------------------------------------------------------------------
// The preset-library override store, generalized to all three axes.
//
// One axis of one preset carries THREE face values — distribution type, mean, spread ("std") — and
// each face is stored and adopted INDEPENDENTLY: a user may retune only Column's zenith mean and
// leave its std and type at the factory values, so presence is per face, never per axis or per
// preset. The face family below is the ONE spelling of that store; the former zenith-only pair of
// families (std, type) was folded into it when azimuth/roll joined — two families for the same
// question was the shape that would have drifted.
//
// Storable population: every built-in preset whose kAxisPresets row carries an override_json_name —
// Column/Plate/Parry/Lowitz AND Random (whose three uniform-360 axes are storable parameters like
// any other; old override files that predate its key simply resolve to the factory definition).
// Custom is not a built-in identity and stores nothing. Face VALUES are free — since the axis label
// went sticky, a preset may be retuned outside what ClassifyAxisPreset would keep it under (the
// crystal carrying it shows the out-of-domain badge), so the only refusals left are the sanity
// ones: a non-finite number, a type the table cannot spell.
// --------------------------------------------------------------------------------------------------

// Which axis of a preset a face call addresses. Named because `1` or `2` at a call site answers
// "which axis?" to nobody; the value IS the AxisTriple index (AxisPresetsMemorySlots, g_axis_buf),
// and the panel walks the axes by casting this enum.
enum class AxisSlot { kZenith = 0, kAzimuth = 1, kRoll = 2 };

// The axis count the slot arrays ride on — the same "table size follows the enum" discipline the
// preset slots keep with kAxisPresetSlotCount, at the axis grain.
inline constexpr std::size_t kAxisSlotCount = 3;
static_assert(kAxisSlotCount == static_cast<std::size_t>(AxisSlot::kRoll) + 1,
              "kAxisSlotCount must track AxisSlot's enumerators");

// One axis' stored override, as presence-per-face optionals. The type's payload is the AxisDistType
// itself; the numeric faces carry their floats raw — verbatim, however far outside the classifier's
// usual range (the sticky-label reasoning above).
struct AxisDistOverride {
  std::optional<AxisDistType> type;
  std::optional<float> mean;
  std::optional<float> std;
};

// All three axes of one preset, as the parse and the wholesale adopt spell it. Indexed by
// static_cast<int>(AxisSlot).
struct AxisPresetOverride {
  AxisDistOverride axes[kAxisSlotCount];
};

// The user's stored override for ONE face, if any. nullopt means "use the factory value". Prefer
// EffectiveAxisPresetDist at consumption sites — these raw accessors exist for the tests and for
// the panel's "is anything saved for this face" questions.
//
// THEY CANNOT BE FOLDED INTO EffectiveAxisPresetDist, and the zenith pair was mistaken for dead
// code twice on the assumption that it can. That function returns the COMPOSED AxisDist, in which
// "nothing stored" and "stored a number that happens to equal the factory value" are
// indistinguishable — the two produce the same struct. Only these accessors answer the question
// the panel and the tests actually ask, which is about the OVERRIDE's existence and not about the
// resulting distribution: the same presence-vs-value distinction DefaultDiffRow::has_saved_override
// draws for the settings half of the file.
std::optional<float> GetUserAxisPresetStdOverride(AxisPreset preset, AxisSlot slot);
std::optional<float> GetUserAxisPresetMeanOverride(AxisPreset preset, AxisSlot slot);
std::optional<AxisDistType> GetUserAxisPresetTypeOverride(AxisPreset preset, AxisSlot slot);

// --------------------------------------------------------------------------------------------------
// Preset-library write side.
//
// The read side could already resolve an override; nothing could PRODUCE one. These close that
// loop. All of them are surgical edits of the existing override document — the SceneDocument half of the
// file and every other preset survive by construction, not by each call site remembering to
// preserve them. One axis' node holds up to three keys — <axis>_type, <axis>_mean, <axis>_std —
// and each write/erase touches exactly its own key.
// --------------------------------------------------------------------------------------------------

// The preset library's half of an override DOCUMENT, with no IO: read / write / erase
// presets.axis.<preset>.<axis>_std.
//
// One owner for that document shape, so the panel's in-memory copy and the file it is eventually
// written back as cannot spell the same setting two ways. The erase prunes the parents it empties,
// so a file someone opens by hand does not accumulate `"presets": {"axis": {}}` skeletons. A
// preset with no override key stores nothing at all, so all of these are no-ops (read: nullopt)
// for it.
//
// The read is deliberately RAW: it reports what the document says. Since the axis label went
// sticky, an out-of-range value is an ordinary stored state — the crystal carrying it shows the
// out-of-domain badge — so there is no "what is in effect" folding to avoid: what is stored IS
// what is in effect.
std::optional<float> ReadAxisPresetStdFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot);
void WriteAxisPresetStdToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, float stored_value);
void EraseAxisPresetStdFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot);

// The mean face — same contract, sibling key <axis>_mean.
std::optional<float> ReadAxisPresetMeanFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot);
void WriteAxisPresetMeanToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, float stored_value);
void EraseAxisPresetMeanFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot);

// The type face, sibling key <axis>_type. The type is spelled on disk with AxisDistTypeJsonName —
// the table the .lmc writer uses — and the read is RAW like the numeric faces: any recognised
// spelling comes back, whatever the classifier would keep the preset under; a spelling the table
// does not know has no AxisDistType to return and reads as absent.
std::optional<AxisDistType> ReadAxisPresetTypeFromDoc(const nlohmann::json& doc, AxisPreset preset, AxisSlot slot);
void WriteAxisPresetTypeToDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot, AxisDistType stored_type);
void EraseAxisPresetTypeFromDoc(nlohmann::json& doc, AxisPreset preset, AxisSlot slot);

// Erase EVERY face of one preset — the node, then `axis`, then `presets`, each pruned when it
// empties. "Restore to factory" means every face this preset exposes, so the Restore button calls
// this once instead of walking nine erasers.
void EraseAxisPresetOverridesFromDoc(nlohmann::json& doc, AxisPreset preset);

// Point the in-memory preset cache at `override` (whole slot, all three axes) without touching any
// file. Whole-struct assignment — never "clear the parts that look stale" — because a partial
// update to this exact global has cost this scrum three code-review rounds before.
//
// For a caller that has ALREADY committed the document itself — the defaults panel writes its
// whole working copy in one go, so by the time it calls this the value is on disk. Nothing else
// should: memory that leads disk is exactly how "what this session resolves" and "what the next
// launch reads" drift apart. That ordering is the panel's own to keep, and it says so at the call
// site (defaults_panel.cpp's CommitCopy, "ORDER IS PART OF THE CONTRACT").
void AdoptAxisPresetFacesInMemory(AxisPreset preset, const AxisPresetOverride& override);

// The factory distribution of one preset's axis — the value every absent face falls back to, and
// the one spelling of the slot->field selection (entry.zenith/azimuth/roll spelled out per call
// site is exactly the index-mistake family this header keeps closed).
AxisDist FactoryAxisDist(const AxisPresetEntry& entry, AxisSlot slot);

// One axis' EFFECTIVE distribution: the factory row, with each face's stored value substituted
// where one is present. Single source for that resolution — the axis modal's chip switch and Reset
// button and the library panel all call it, so "what Column gives you" cannot differ between the
// place you press it and the place you configure it.
AxisDist EffectiveAxisPresetDist(const AxisPresetEntry& entry, AxisSlot slot);

// The whole override document -> one preset's slot, as the adopter spells it: every face the
// document holds, absence included (nullopt = factory). One spelling of the nine-face read loop —
// the panel's Save adopts through this, and so does any test staging "cache := document".
AxisPresetOverride ReadAxisPresetOverridesFromDoc(const nlohmann::json& doc, AxisPreset preset);

// The zenith spelling of the same question — axis 0. Kept as a named form because the call sites
// and tests that only ever meant the zenith read better saying so.
inline AxisDist EffectiveAxisPresetZenith(const AxisPresetEntry& entry) {
  return EffectiveAxisPresetDist(entry, AxisSlot::kZenith);
}

// Human-readable form of the domain a preset's zenith std must stay inside, e.g.
// "greater than 0 and less than 10". For UI copy only.
std::string DescribeAxisPresetZenithStdDomain(AxisPreset preset);

// Human-readable form of the set a preset's zenith type must stay inside, e.g.
// "Gauss, Uniform, Laplacian or Gauss (legacy)". Oracle-side since the sticky-label task — the
// preset library no longer gates on this set — kept as the sentence form of
// AcceptedZenithTypesForPreset for copy that wants it. For UI copy only; empty for a preset with
// no adjustable face.
std::string DescribeAxisPresetZenithTypeDomain(AxisPreset preset);

// Human-readable description of a preset's USUAL parameter range — what the axis label's
// out-of-domain tooltip quotes as "<Label> usually means: ...". Every number in it comes from the
// existing sources (the preset table's own rows, DescribeAxisPresetZenithStdDomain, the classifier's
// epsilon) — this assembles the sentence, it does not restate a threshold. For UI copy only.
std::string DescribeAxisPresetDomain(AxisPreset preset);

// The shortest %g precision (6..9) that still reads back as exactly this float via strtof. Shared
// by FormatAxisPresetFloat below and by the §1 panel's InputFloat display format so both places pick
// precision the same way: a fixed digit count anywhere renders the tuned values a user types
// correctly (0.3 stays "0.3") but collapses a clamp target that happens to need one more digit —
// nextafter(10, 0) needs 7 ("9.999999"), nextafter(15, +inf) needs 8 ("15.000001") — and a value
// that reads as the boundary itself contradicts the "must stay less/greater than N" text next to
// it. Escalating only when the shorter form is lossy keeps the common case short everywhere.
int RoundTripPrecisionForAxisPresetFloat(float value);

// Display form of a preset numeric face (spread or mean), via RoundTripPrecisionForAxisPresetFloat. Shared so the
// panel, the modal gesture and the load-time notice print "0.3" and "9.99999" the same way; std::to_string would render
// both as a run of trailing zeros or digits that reads like precision the value does not carry.
std::string FormatAxisPresetFloat(float value);

// Drop every loaded preset override. LoadDefaultDocument() no longer needs this itself (it
// replaces the whole override set with one unconditional assignment on every call — see its
// definition in user_defaults.cpp), but tests still call it directly between cases in the same
// process: without it, one test's overrides would leak into the next.
void ResetUserAxisPresetOverrides();

// --------------------------------------------------------------------------------------------------
// Preset library, second namespace-2 member: presets.wedge — the user's own wedge-angle shortcuts.
//
// Same RECIPE as presets.axis above (a set of named Read/Write/Erase*FromDoc primitives plus one
// process-wide cache, rather than a generic per-field registry — gui-state-governance.md §8.3 puts
// the re-evaluation of a registry at the THIRD member, and this is the second). Three structural
// differences make it a different SHAPE, so nothing below is a copy of the axis code:
//
//   1. presets.axis overrides a scalar on a FIXED set of built-in rows, indexed by enum. This is a
//      variable-length list the user adds to and deletes from, so the stored form is an ARRAY, not
//      a keyed object, and the write primitive replaces the whole subtree instead of one leaf.
//   2. There is no clamp. An axis std outside its domain is pulled to the nearest value that keeps
//      the preset recognisable; a Miller triple either names a buildable cone face or it does not,
//      and the verdict belongs to LUMICE_ConvertMillerIndexToWedgeAngle (reached through
//      EvaluateCustomWedgeInput, edit_modals.hpp) rather than to a rule restated here.
//   3. ⭐ NO SEMANTIC-DRIFT DISCRIMINATOR IS NEEDED HERE, and adding one later would be cargo cult.
//      The warning on kUserDefaultsOverlaySchemaVersionKey above is about presets.axis storing a
//      BARE VALUE whose meaning is decided elsewhere: a stored 0.7 means "Column" only because
//      ClassifyAxisPreset's thresholds say so today, so moving those thresholds silently re-reads
//      every stored file. These entries store the IDENTITY ITSELF. {h,k,l} is what the user picked;
//      the angle is derived on every read. Should kIceCrystalC be corrected, a stored triple
//      automatically means the new, correct angle — which is the point of storing indices rather
//      than degrees, and is why no probe bit has to be planted ahead of that change.
// --------------------------------------------------------------------------------------------------

// One saved wedge-angle shortcut, as Miller indices. k is stored even though every buildable triple
// has k == 0 (the {h,0,-h,l} notation the labels use says so) — the owner's C API takes all three
// and refuses the ones it cannot build, and dropping k here would mean this struct could not carry
// what a hand-edited file actually contains, i.e. the panel could not show the user the bad row it
// is being asked to delete.
//
// A named struct rather than a tuple or a bare int[3] because it crosses the .hpp/.cpp boundary and
// appears in test assertions; an anonymous shape there has already cost this scrum one round.
struct WedgeMillerTriple {
  int h = 0;
  int k = 0;
  int l = 0;
};

inline bool operator==(const WedgeMillerTriple& a, const WedgeMillerTriple& b) {
  return a.h == b.h && a.k == b.k && a.l == b.l;
}
inline bool operator!=(const WedgeMillerTriple& a, const WedgeMillerTriple& b) {
  return !(a == b);
}

// The wedge half of an override DOCUMENT, with no IO: read / write / erase presets.wedge.
//
// The read is RAW, in the same sense ReadAxisPresetStdFromDoc is raw and for a sharper
// reason: it validates JSON SHAPE (an array of objects with three integer fields) and nothing else.
// It does NOT ask whether a triple converts, and it does NOT call NoteUserDefaultsDowngrade. The
// defaults panel calls it every frame it paints the list, and a notice channel driven from a render
// path would file the same complaint sixty times a second — one visible bug used to cover another.
// Deciding which triples are usable is the load path's job (see MakeNewDocumentState), and showing
// the unusable ones is the panel's.
//
// The write replaces the whole presets.wedge subtree in one assignment. Still surgical in the sense
// that matters: presets.axis, the app preferences and the SceneDocument half of the document survive by
// construction. An empty list ERASES the key instead of writing `[]`, so a file that has been
// cleared does not keep a `"presets": {"wedge": []}` skeleton — the same pruning
// EraseAxisPresetStdFromDoc does for its parents.
std::vector<WedgeMillerTriple> ReadWedgePresetsFromDoc(const nlohmann::json& doc);
void WriteWedgePresetsToDoc(nlohmann::json& doc, const std::vector<WedgeMillerTriple>& presets);
void EraseWedgePresetsFromDoc(nlohmann::json& doc);

// The user's saved wedge shortcuts for THIS session: what the last load or the last Save put in the
// process-wide cache. GetWedgePresets() (edit_modals.hpp) appends these to the four built-ins.
const std::vector<WedgeMillerTriple>& GetUserWedgePresets();

// Point the cache at a new list without touching any file. Whole-list replacement, never a partial
// edit — for a caller that has ALREADY committed the document (the defaults panel writes its whole
// working copy in one go, so by the time it calls this the list is on disk). The same "disk first,
// then memory" contract AdoptAxisPresetFacesInMemory states, and for the same reason:
// memory that leads disk is how "what this session resolves" and "what the next launch reads" drift
// apart.
void AdoptWedgePresetOverridesInMemory(std::vector<WedgeMillerTriple> presets);

// Drop the loaded wedge shortcuts. Same role as ResetUserAxisPresetOverrides: LoadDefaultDocument()
// replaces the list unconditionally on every call and so does not need this, but a single-process
// test binary does — without it one case's list leaks into the next.
void ResetUserWedgePresets();

// Write `doc` to `<dir>/user_defaults.json`, creating `dir` if needed. WHAT goes in `doc` is
// the caller's business (the defaults panel decides which keys the user adopted); this only
// owns "given a document, put it on disk". Returns false + GUI_LOG_WARNING on failure.
bool WriteUserDefaultsFile(const std::filesystem::path& dir, const nlohmann::json& doc);

namespace detail {

// Layer a sparse override document over the factory document and hand back the merged JSON, one
// step short of deserializing it. Pure: no IO, no globals.
//
// Exposed in detail:: for unit testing; not part of the stable public surface. Intended callers:
// ApplyUserDefaultsOverlay's own body, and gui_unit_test. Production code must NOT call this to
// assemble an overlay of its own — ApplyUserDefaultsOverlay orchestrates a fixed sequence around
// it (classify the stamp, then the effectively-empty early return, THEN merge), and reaching
// straight for the merge step skips the first two. The detail:: namespace makes that boundary
// structural rather than comment-only: it keeps the function out of lumice::gui's public surface
// (and IDE autocomplete there) while still leaving it reachable for gui_unit_test.
//
// It exists as a separate, header-visible function only because the invariant below is otherwise
// untestable. DeserializeGuiStateJson does not read `schema_version` at all, so a polluted value
// in the merged document produces NO observable difference in the resulting SceneDocument — a black-box
// test through ApplyUserDefaultsOverlay stays green with the protection deleted. Testing it
// requires looking at the merged document itself, before it is consumed.
//
// The invariant: the `schema_version` in the returned document is ALWAYS this build's
// kGuiStateSchemaVersion, whatever the disk file said. A hand-edited overlay may carry a root
// `schema_version` of its own (nothing stops a user adding one; the diff engine merely never
// writes it), and merge_patch would then overwrite the factory value with it — or, for a JSON
// `null`, delete the key outright. Harmless today because nothing downstream reads it; it is
// precisely the thing that starts biting on the day something does, which is the day a version
// number exists to serve.
nlohmann::json BuildMergedOverlayDocument(const nlohmann::json& doc);

}  // namespace detail

// Number of override-file degradations since the last call, then resets — same shape as
// TakeShapeDistDowngradeCount(), so the load-time notice can be surfaced through the same
// one-shot import-warning path. Counts: unreadable/invalid file, field-level type error,
// non-numeric or non-finite preset value, a preset value clamped into the tolerance domain, and
// a hand-edited path node that had to be replaced to honor a write.
int TakeUserDefaultsDowngradeCount();

// Human-readable descriptions of the degradations counted above, then resets. A plain counter
// would not satisfy the requirement that the user can tell WHICH key degraded and how.
//
// Named "downgrade" rather than "clamp" because clamping is only one of the things that lands
// here; the channel is deliberately singular (scrum invariant I3: a degradation leaves a trace,
// and one trace is one place to look).
std::vector<std::string> TakeUserDefaultsDowngradeNotices();

// Record one degradation: bumps the counter above and files `notice` for the same load's report.
// THE way another translation unit contributes to this channel — defaults_diff.cpp writes here
// rather than reaching for a counter of its own, so a user sees one list, not two.
void NoteUserDefaultsDowngrade(std::string notice);

// --------------------------------------------------------------------------------------------------
// The app-preferences half of an override DOCUMENT (namespace 3), with no IO.
//
// A THIRD root key, `app`, beside the SceneDocument half and `presets`. Structurally a sibling of the
// preset library and for the same reason: SerializeGuiStateJson / DeserializeGuiStateJson never
// emit or read this key, BuildMergedOverlayDocument's merge_patch is inert on it, and
// BuildDefaultDiffRows' generative walk — which enumerates the keys SerializeGuiStateJson produces
// — cannot see it. So a field stored here is reachable ONLY through the functions below, which is
// what makes "the document half must never decide use_gpu_backend" a structural fact rather than a
// rule someone has to keep.
//
// Three SceneDocument-backed preferences have named read/write/erase trios: use_gpu_backend,
// worker_count and entry_edit_preview_style. The first two are server construction properties;
// the third is a startup-only client view input. Reconsidered at the third member: retain named
// readers rather than hiding these different application times behind a generic registry.
// UI scale has no SceneDocument field. Each preference describes the application/person, not the halo,
// and applies at either the next new document or the next application start.
//
// The read is tolerant because the file is user-editable: a missing key, a non-object `app`, or a
// value of the wrong JSON type all read as nullopt, i.e. "nothing stored", and NO downgrade is
// counted. That is the one place this half deliberately diverges from the document half's "one
// field-level type error discards the whole overlay": `app` is independent of the document half, so
// a typo in it must not cost the user their document defaults, nor vice versa.
std::optional<bool> ReadUseGpuBackendFromDoc(const nlohmann::json& doc);
void WriteUseGpuBackendToDoc(nlohmann::json& doc, bool value);
// Prunes the parents it empties, like EraseAxisPresetOverridesFromDoc, so a file opened by hand
// does not accumulate an empty `"app": {}` skeleton.
//
// No production caller today — the panel writes both states explicitly rather than erasing, so
// "saved false" and "never saved" stay distinguishable in the file. This is kept for symmetry with
// the read/write/erase trio the presets namespace already has, and as the channel a second member
// of this namespace would need. It is neither dead code to delete on sight nor a call site someone
// forgot to add.
void EraseUseGpuBackendFromDoc(nlohmann::json& doc);

// The worker-count trio, structurally identical to the three above (same root key, same tolerant
// read, same parent pruning on erase). The one difference is the type predicate: is_number_integer,
// which rejects `1.5` and `"4"` as well as a bool — JSON has one number type and a worker count of
// 1.5 is not a value the user can have meant, so it reads as nothing stored rather than being
// truncated into a number they did not type.
//
// A stored 0 means "let the program pick" (one per physical core on Linux/macOS, one per logical
// core on Windows, capped per platform — see ServerImpl::AutomaticWorkerBaseAndCap() in
// server.cpp), the same as SceneDocument's factory value and the same as
// LUMICE_ServerConfig::num_workers's own 0. It is nonetheless a STORED answer, distinct
// from an absent key, for the same reason WriteUseGpuBackendToDoc writes false explicitly: the two
// resolve alike only while the factory value stays where it is.
std::optional<int> ReadWorkerCountFromDoc(const nlohmann::json& doc);
void WriteWorkerCountToDoc(nlohmann::json& doc, int value);
void EraseWorkerCountFromDoc(nlohmann::json& doc);

// Discrete CrystalStyle index, validated before narrowing. Explicit Hidden Line is a stored
// preference; erasing it restores the factory default on the next application startup.
std::optional<int> ReadEntryEditPreviewStyleFromDoc(const nlohmann::json& doc);
void WriteEntryEditPreviewStyleToDoc(nlohmann::json& doc, int value);
void EraseEntryEditPreviewStyleFromDoc(nlohmann::json& doc);

// The third member of the `app` namespace, and the first that is NOT a construction-time server
// property: the UI scale multiplier the user chose on top of the monitor's own content scale
// (doc/gui/gui-visual-language.md §4.1). It qualifies for this namespace on the same criterion as the
// other two — it describes the machine and the person at it, not the halo — and unlike them it
// has NO SceneDocument field at all: it is read here at startup, held by app.cpp's
// g_ui_scale_multiplier, and applied by theme.cpp; it never enters a document, and it is not
// registered in gui_state_tiers.hpp, because that table classifies SceneDocument fields.
//
// Discrete steps rather than a free float: five multipliers a user can name ("125%"), and a
// stored value that is not one of them (a hand-edited 1.3, a string, a bool) reads as nothing
// stored — the same reject-don't-clamp stance as the worker count, since a number the user never
// chose is not theirs to have silently applied.
inline constexpr float kAllowedUiScaleMultipliers[] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
inline constexpr int kAllowedUiScaleMultiplierCount =
    static_cast<int>(sizeof(kAllowedUiScaleMultipliers) / sizeof(*kAllowedUiScaleMultipliers));
inline constexpr float kFactoryUiScaleMultiplier = 1.0f;
std::optional<float> ReadUiScaleMultiplierFromDoc(const nlohmann::json& doc);
void WriteUiScaleMultiplierToDoc(nlohmann::json& doc, float value);
void EraseUiScaleMultiplierFromDoc(nlohmann::json& doc);

// The multiplier to start the process with: the stored value if the active config directory holds
// a legal one, kFactoryUiScaleMultiplier otherwise (no directory, no file, malformed or out-of-set
// value). Called by main.cpp BEFORE the window is created — the creation size is scaled by it — so
// it cannot ride on MakeNewDocumentState, which needs a GL context to have been set up first. The
// three lines it wraps (directory → overlay → field) are named so the three outcomes can be pinned
// without a window. `override_dir` is the test seam MakeNewDocumentState has, for the same reason.
float LoadUiScaleMultiplierAtStartup(std::optional<std::filesystem::path> override_dir = std::nullopt);

// Resolve document defaults and refresh preset caches from one overlay read. The GUI adapter
// owns session preferences and standard seed contents. Return that same payload to the adapter
// when requested, so malformed files cannot produce duplicate diagnostics from a second read.
SceneDocument LoadDefaultDocument(std::optional<std::filesystem::path> override_dir = std::nullopt,
                                  nlohmann::json* loaded_overlay = nullptr);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_USER_DEFAULTS_HPP

#ifndef LUMICE_GUI_DEFAULTS_DIFF_HPP
#define LUMICE_GUI_DEFAULTS_DIFF_HPP

// The row set behind the "save current settings as my defaults" panel, plus the write-back
// operation that panel commits (one rule for the whole row set: keep what is checked, drop what is
// not).
//
// GENERATED, NEVER ENUMERATED. A row set is produced by walking two JSON trees — the CURRENT
// SceneDocument and the EFFECTIVE DEFAULT (factory SceneDocument + the saved sparse override) — both
// serialized through SerializeGuiStateJson. There is deliberately no per-field metadata table and
// no hand-written key list: a second schema drifts the first time someone adds a SceneDocument field
// and forgets it, and this panel's entire job is to show the user every field that COULD be a
// default. A new serialized field appears here with zero changes to this file.
//
// The only hand-maintained knowledge is kDiffEngineExcludedRootKeys below, which is not a field
// list (see its own comment).
//
// Layering: this half calls into file_io.cpp (SerializeGuiStateJson) and user_defaults.cpp
// (GetActiveUserConfigDir / ReadOverlayJsonIfPresent / ApplyUserDefaultsOverlay /
// WriteUserDefaultsFile), so it links with lumice_gui_obj and is exercised from gui_test, not
// from unit_correctness_test — the same split user_defaults.hpp documents. It has NO ImGui
// dependency, though: the panel (defaults_panel.hpp) is a separate layer on top, and every
// assertion below can be made without rendering a frame.

#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

#include "presenter/scene_document.hpp"

namespace lumice::gui {

// One candidate default: a leaf of the serialized SceneDocument document.
//
// `key_path` is dot-separated in the SERIALIZED shape ("renderer.lens_type", "overlay_grid_alpha"),
// not the C++ field shape — that is what the user sees in the override file, and several root keys
// are renames of their field ("aspect_ratio" <- aspect_preset, "overlay_grid_alpha" <- grid_alpha).
//
// Arrays are leaves: "renderer.background" is ONE row carrying the whole triple, never three rows.
// A single color edit must not flood the panel with three lines of noise.
struct DefaultDiffRow {
  std::string key_path;
  nlohmann::json current_value;
  // The EFFECTIVE default: factory value with the saved override layered over it. This is what a
  // new document would actually start from, which is why it is the one the panel shows.
  nlohmann::json default_value;
  // The LITERAL factory value — SceneDocument{} serialized, with nothing layered on top.
  //
  // Equal to default_value exactly while this key has no saved override, which is why the two can
  // be confused. They must not be: once a user has saved a non-factory default for a key,
  // default_value IS that saved value, so "does this differ from factory" asked of default_value
  // answers "no" for every key the user has ever customised — the precise rows the question is
  // being asked about. The panel's "Differs from factory" filter compares against THIS field.
  nlohmann::json factory_value;
  // Whether this key path is present in the saved override document ITSELF (not whether its value
  // happens to differ from factory). The two are independent: a user may deliberately save a value
  // that equals the factory one, and that is still "my default" — an explicit intent the panel has
  // to keep showing, otherwise the user cannot see (or revert) what they once saved.
  bool has_saved_override = false;
  // Interface reserved for 405.5 (preset-range clamp notices). Contract for that task, so it does
  // not have to be reverse-engineered from the panel: entries are already user-facing sentences,
  // ORDER IS PRIORITY (the panel shows the first one next to the row and the rest on hover), and
  // an empty vector means "no warning" — never a placeholder string. Always empty in this task;
  // the panel builds the column but has nothing to put in it yet.
  std::vector<std::string> warnings;
};

// Root keys the walk skips. This is NOT the "which fields may be defaults" list — that question is
// answered structurally by what SerializeGuiStateJson emits, and the answer for every OTHER root
// key is "yes". Exactly three special cases live here:
//   layers          — the whole of namespace 4. crystals / filters have no root key of their own
//                     (they are serialized inline under layers[].entries[]), and raypath_color is
//                     not serialized at all, so excluding this one key excludes the namespace.
//                     A key path into it would carry a document-local index, which cannot be a
//                     personal default.
//   schema_version  — a format version constant, not a SceneDocument field at all. It is identical on
//                     both sides, so it can never differ; excluding it keeps it out of the list,
//                     where it would only read as "is this a setting?".
//   app_version     — the product version that wrote the document, a provenance stamp and, like
//                     schema_version, not a SceneDocument field at all. Unlike schema_version it CAN
//                     differ between the two sides (a file saved by an older build), which is
//                     exactly why it must be excluded: that difference is not a setting the user
//                     could adopt.
inline constexpr const char* kDiffEngineExcludedRootKeys[] = { "layers", "schema_version", "app_version" };

// The raw (un-merged) override document in the active user-config directory. Empty object when
// personal defaults are disabled or unavailable, which is also what "nothing saved" looks like.
//
// Public so the panel takes its opening snapshot through the SAME directory resolution the diff
// engine and LoadDefaultDocument() use. Re-deriving it there from GetActiveUserConfigDir() +
// ReadOverlayJsonIfPresent() would put a second copy of the "no directory ⇒ empty" degradation
// rule in the panel, and two resolution paths for one question is the drift invariant I1 exists
// to prevent (see the note on GetActiveUserConfigDir in user_defaults.hpp).
nlohmann::json ReadActiveOverlayDoc();

// Writes `doc` verbatim to the active user-config directory's override file. Public for the same
// reason ReadActiveOverlayDoc is: the panel's Save is a whole-document commit (it builds the next
// document in memory, then writes it), so it needs that directory resolution once, in one place.
// A second inline GetActiveUserConfigDir() + WriteUserDefaultsFile() at the call site would be the
// same drift risk ReadActiveOverlayDoc's comment already flags for the read side.
//
// THE ONLY WRITER of the override file outside user_defaults.cpp's own WriteUserDefaultsFile, and
// meant to stay that way: a second write path is a second answer to "what did the user save", and
// this file has already carried one (an unreachable set of read-mutate-write wrappers left behind
// by the panel's move to the copy model, complete with its own "this is the only place…" comment).
// scripts/check_policies.py enforces the call-site count.
bool WriteActiveOverlayDoc(const nlohmann::json& doc);

// The whole row set for `current`, against the currently effective defaults (factory + whatever is
// saved in the active user-config directory). Sorted by key_path for a stable panel order.
//
// Reads the override file, so it is a "call on open / call after a write" operation, not a
// per-frame one (see defaults_panel.cpp, which caches the result for the life of the modal).
std::vector<DefaultDiffRow> BuildDefaultDiffRows(const SceneDocument& current);

// Same, against an EXPLICIT override document instead of whatever is on disk right now.
//
// This is the overload the panel uses. The panel is a pure editor: it takes one snapshot of the
// file when it opens and compares against that frozen document for the whole session, so nothing
// the user has not committed yet can move a row's "Source" or its opening checkbox state underneath
// them. The single-argument version above is exactly this one applied to ReadActiveOverlayDoc().
std::vector<DefaultDiffRow> BuildDefaultDiffRows(const SceneDocument& current, const nlohmann::json& overlay_doc);

// Whether `key_path` is written in `doc` itself (the in-document form of
// DefaultDiffRow::has_saved_override — see that field's comment for why presence, not value
// equality, is the question).
bool DocHasKeyPath(const nlohmann::json& doc, const std::string& key_path);

// Every leaf under root key `root_key` of a serialized SceneDocument document, as (key_path, value)
// pairs in the same dot-path shape and with the same leaf rule as DefaultDiffRow (objects recurse,
// everything else — arrays included — is one leaf). `node` is the value at that root key.
//
// This IS the walk BuildDefaultDiffRows is built on, run over one document instead of two, and it
// is exported for exactly one consumer: the Summary window's settings section (config_summary.cpp),
// which shows current values with no default to compare against. It exists so that "what counts as
// a leaf" has one definition — a second walk in the summary would be the drift this header's
// GENERATED, NEVER ENUMERATED rule is about, only one level down (a colour triple that is one row
// here and three rows there).
std::vector<std::pair<std::string, nlohmann::json>> CollectJsonLeaves(const std::string& root_key,
                                                                      const nlohmann::json& node);

// Display form of a JSON leaf. DISPLAY ONLY — comparison is done on the raw json values
// (RowNeedsAdoption below), so no amount of formatting loss can make two different values look
// (or be judged) equal.
std::string FormatDiffValue(const nlohmann::json& value);

// Whether this row's current value differs from the default a new document would resolve for it.
//
// Was the §2/§3 partition when the panel had two sections; it is now one half of the OR that
// decides a row's INITIAL checkbox state (the other half is has_saved_override). Still a total,
// two-valued predicate over one row set, which is the property test_defaults_diff.cpp asserts.
bool RowNeedsAdoption(const DefaultDiffRow& row);

// Whether pressing Save right now would change what the override file holds for this key, given
// the row's current checkbox state. The panel tints such rows, so "the thing this panel is for" is
// visible per row instead of only through a filter that hides the others.
//
// A DIFFERENT question from both filters, and the distinction is the whole reason it exists:
//   "Differs from factory"  — compares the value with the built-in one. A key the user saved long
//                             ago and has not touched since differs from factory forever, yet
//                             saving would not move it.
//   "Edited this session"   — compares the checkbox with its state at open. Says nothing about a
//                             value edited in place while the checkbox stayed put.
//   this predicate          — compares what Save would write with what is on disk. That is the
//                             copy-vs-disk judgement the panel is built around.
//
// Both sides are "present with a value, or absent": checked means Save writes current_value,
// unchecked means Save removes the key, and has_saved_override says whether the file holds one
// today (in which case default_value IS that stored value — see the field's comment). Presence has
// to be compared as well as value, otherwise checking a key whose value already equals the stored
// one would read as no change when it would in fact ADD the key to the file, and vice versa.
bool RowWouldChangeOnSave(const DefaultDiffRow& row, bool checked);

// ------------------------------------------------------------------------------------------------
// The panel's write-back rule. Surgical key-level edits of an existing document, never a wholesale
// replacement: the override file also carries the "presets" subtree, and a full rewrite here would
// silently delete a user's preset overrides.
//
// Pure — it takes a document and changes it, it does no IO. That is what lets the panel's in-memory
// copy and the on-disk document be edited by the SAME code: the panel applies it to its working
// copy and writes once on Save.
// ------------------------------------------------------------------------------------------------

// Fold the panel's checkbox state into `doc`: every checked row gets its CURRENT value written,
// every unchecked row is removed. ONE rule over the WHOLE row set, which is what the checkbox now
// means — "this key is (not) in my defaults" — rather than two paths ("adopt this pending change"
// vs "revert this stored key") whose combined effect the user had to work out for themselves.
//
// A checked key path that is absent from the serialized current state (an optional key such as
// sun.custom_spectrum) is REMOVED instead — "adopt what I have now" reads the same either way.
//
// Keys `rows` does not mention are left alone. That is how the "presets" subtree survives (it never
// produces a row), and it also means a key some older version wrote is not swept up by a rule that
// never displayed it to the user.
//
// Returns false (leaving `doc` untouched) when `current` could not be serialized. The caller must
// not commit in that case: writing a document that is missing the very keys it was asked to adopt,
// while reporting a successful save, is a silent wrong answer. That failure is raised BEFORE the
// first mutation, which is what makes the whole call all-or-nothing.
bool ApplyCheckedRowsToDoc(nlohmann::json& doc, const std::vector<DefaultDiffRow>& rows,
                           const std::set<std::string>& checked_key_paths, const SceneDocument& current);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_DEFAULTS_DIFF_HPP

namespace lumice::gui {
// One Settings transaction. Snapshot anchors diff provenance; working holds unsaved preferences.
// Failed saves preserve every pending edit. Reset changes only row membership, not app/presets.
class DefaultsPresenter {
 public:
  void Open(const SceneDocument& current, nlohmann::json stored);
  void Refresh(const SceneDocument& current);
  void SetChecked(const std::string& key, bool checked);
  bool Checked(const std::string& key) const;
  bool MembershipEdited(const std::string& key) const;
  bool ValueEdited(const DefaultDiffRow& row) const;
  void ResetRows();
  AxisDist PresetDist(const AxisPresetEntry& entry, AxisSlot slot) const;
  bool HasPresetOverride(AxisPreset preset) const;
  std::string WedgeRefusal(std::optional<size_t> index, WedgeMillerTriple triple) const;
  bool SetWedge(std::optional<size_t> index, WedgeMillerTriple triple);
  bool Preview(const SceneDocument& current, nlohmann::json& out) const;
  bool Commit(const SceneDocument& current);
  const std::vector<DefaultDiffRow>& Rows() const { return rows_; }
  nlohmann::json& Working() { return working_; }
  const nlohmann::json& Snapshot() const { return snapshot_; }

 private:
  void Anchor(const SceneDocument& current);
  nlohmann::json snapshot_, working_;
  std::vector<DefaultDiffRow> rows_;
  std::set<std::string> checked_, initial_checked_;
  std::map<std::string, nlohmann::json> opening_values_;
};
}  // namespace lumice::gui
