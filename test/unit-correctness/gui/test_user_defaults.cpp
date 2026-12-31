// User-defaults store tests.
//
// Covers the half of src/gui/user_defaults.hpp that calls into file_io.cpp, which is only
// linkable from a target that pulls in lumice_gui_obj (unit_correctness_test links lumice_obj
// alone). Nothing here needs a window, a GL context or an ImGui frame, so gui_unit_test — the
// windowless target of this same layer — is its home:
//   AC2 — one-hand recomputation of `kView \ SerializeGuiStateJson` against the real serializer
//   AC3 — sparse override round-trip (singleton config + preset library), untouched keys stay factory
//   AC4 — invariant I1: personal defaults reach New, never a value present in a loaded file
//   AC5 — a broken override file degrades (unknown key / wrong type / invalid JSON), never crashes
//   D8  — load-time preset values stored verbatim (sticky labels ended the clamp), never announced
//   bg_path — a personal default pointing at a missing image degrades instead of blocking startup
//
// The eligibility resolver and the platform config-dir helpers are pure and header-only; they
// are covered in test/unit-correctness/gui/test_user_defaults_eligibility.cpp.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gui/app.hpp"
#include "gui/axis_presets.hpp"
#include "gui/file_io.hpp"
#include "gui/gui_state_reconcile.hpp"
#include "gui/gui_state_tiers.hpp"
#include "gui/user_defaults.hpp"
#include "support/user_defaults_test_env.hpp"
#include "util/annotation_line_width.hpp"

namespace {

using nlohmann::json;

// Isolation policy (fresh temp directory per case, scope guards that restore the harness
// baseline) lives in one place for every test source that touches the store; see
// user_defaults_test_env.hpp for why it is shared rather than copied.
using lumice::test_user_defaults::FreshOverlayDir;
using lumice::test_user_defaults::ResetUserDefaultsChannels;
using lumice::test_user_defaults::ScopedNoUserConfigDirEnv;
using lumice::test_user_defaults::ScopedUserConfigSource;
using lumice::test_user_defaults::WriteRawOverlay;

// Compare two states over the fields a personal default is allowed to reach. Written against the
// serializer rather than as a field list so it cannot go stale: SerializeGuiStateJson is the same
// surface the override file itself is expressed in, so "the overlay changed nothing observable"
// and "the two documents serialize identically" are the same statement.
bool SerializesIdentically(const gui::GuiState& a, const gui::GuiState& b) {
  return gui::SerializeGuiStateJson(a) == gui::SerializeGuiStateJson(b);
}

// Read presets.axis.<name>.zenith_std, reporting an absent or malformed key as nullopt.
//
// Not defensiveness for its own sake: `doc["presets"]["axis"]["column"]["zenith_std"].get<float>()`
// on a document that LOST the key throws an uncaught json type_error, which aborts this
// single-process binary and takes every case after it with it — measured, while red-probing the
// surgical-write assertion below. The regression these cases exist to catch is exactly "the key
// is gone", so the read has to survive it and report.
std::optional<float> ReadPresetStd(const json& doc, const char* name) {
  const auto presets = doc.find("presets");
  if (presets == doc.end() || !presets->is_object()) {
    return std::nullopt;
  }
  const auto axis = presets->find("axis");
  if (axis == presets->end() || !axis->is_object()) {
    return std::nullopt;
  }
  const auto node = axis->find(name);
  if (node == axis->end() || !node->is_object()) {
    return std::nullopt;
  }
  const auto value = node->find("zenith_std");
  if (value == node->end() || !value->is_number()) {
    return std::nullopt;
  }
  return value->get<float>();
}

// presets.axis.<name>.zenith_type as the STRING on disk, with the same tolerance for an absent or
// malformed key. Returned raw rather than through AxisDistTypeFromJsonName so the on-disk spelling
// itself — the thing shared with the .lmc writer — is what a case asserts on.
std::optional<std::string> ReadPresetTypeSpelling(const json& doc, const char* name) {
  const auto presets = doc.find("presets");
  if (presets == doc.end() || !presets->is_object()) {
    return std::nullopt;
  }
  const auto axis = presets->find("axis");
  if (axis == presets->end() || !axis->is_object()) {
    return std::nullopt;
  }
  const auto node = axis->find(name);
  if (node == axis->end() || !node->is_object()) {
    return std::nullopt;
  }
  const auto value = node->find("zenith_type");
  if (value == node->end() || !value->is_string()) {
    return std::nullopt;
  }
  return value->get<std::string>();
}

// Read the override file from disk directly, bypassing the production reader. The write-side
// cases assert on what LANDED, and going through ReadOverlayJsonIfPresent would let a reader bug
// and a writer bug cancel out into a passing test.
json ReadOverlayDoc(const std::filesystem::path& dir) {
  std::ifstream in(dir / gui::kUserDefaultsFileName);
  if (!in.is_open()) {
    return json::object();
  }
  try {
    return json::parse(in);
  } catch (const std::exception&) {
    return json::object();
  }
}

// Put one preset override on disk, the way the panel's Save does: read the whole document, touch
// the one key through its production owner, write the whole document back.
//
// The cases below use this to STAGE a precondition rather than to assert on it — the thing under
// test is what happens next (a reload, a revert, a classification). It deliberately goes through
// WriteAxisPresetStdToDoc instead of spelling the JSON path by hand: a test that hardcoded
// `doc["presets"]["axis"][...]` would keep passing after the document shape moved, staging a file
// the production reader no longer looks at.
//
// No clamp: callers pass in-domain values, and routing the staging through the clamp would make a
// case that meant to stage 0.3 quietly stage something else if a domain ever moved.
bool SeedPresetOverrideOnDisk(const std::filesystem::path& dir, gui::AxisPreset preset, float stored_value) {
  json doc = ReadOverlayDoc(dir);
  gui::WriteAxisPresetStdToDoc(doc, preset, gui::AxisSlot::kZenith, stored_value);
  return gui::WriteUserDefaultsFile(dir, doc);
}

// Drop one preset override the way the panel's Restore button and Save do: erase the key from the
// working document through its production owner, write the whole document, and only THEN let the
// process-wide cache follow — disk first, memory second, the order defaults_panel.cpp's CommitCopy
// calls out as part of the contract.
//
// Spelled out here rather than called through one store-side function because there is no longer
// one: the disk-side revert wrapper this file used to call was a second write path that the panel
// itself never went through, and the live path composes these three primitives at its own call
// site. The assertions below are about the DOCUMENT shape the erase leaves behind, which is
// EraseAxisPresetStdFromDoc's own contract and the half a wholesale rewrite would break.
//
// ⛔ Do NOT reuse this helper to assert the disk-first ORDER itself. It reproduces that order to
// build a starting state, so an assertion about ordering made through it would be checking this
// file's copy of the sequence, not the panel's. The order contract belongs to CommitCopy and is
// pinned in gui_test (defaults_panel/a_save_that_could_not_write_leaves_the_preset_cache_alone) —
// a second place asserting
// it here is exactly the parallel-implementation shape this task deleted.
bool RestoreOnePresetOnDisk(const std::filesystem::path& dir, gui::AxisPreset preset) {
  json doc = ReadOverlayDoc(dir);
  gui::EraseAxisPresetStdFromDoc(doc, preset, gui::AxisSlot::kZenith);
  if (!gui::WriteUserDefaultsFile(dir, doc)) {
    return false;
  }
  // Wholesale slot adopt, rebuilt FROM the document — the store's own whole-slot reader, which
  // is the same shape the panel's CommitCopy uses, so this helper cannot drift from the live
  // memory-follows-disk path it is staging. The azimuth/roll faces are cleared after: this
  // helper's staged documents hold only zenith faces by construction, and a cache slot pointing
  // at faces no staged file ever held would leak a neighbouring case's state into the claim.
  gui::AxisPresetOverride faces = gui::ReadAxisPresetOverridesFromDoc(doc, preset);
  for (int axis = 1; axis < gui::kAxisSlotCount; ++axis) {
    faces.axes[axis] = gui::AxisDistOverride{};
  }
  gui::AdoptAxisPresetFacesInMemory(preset, faces);
  return true;
}

// Stage ONE zenith face into the process-wide cache through the store's only adopt shape: a
// wholesale slot replacement holding exactly that face. The per-face adopt wrappers the store
// used to carry are gone with the zenith-only store; cases that need two faces staged build the
// AxisPresetOverride themselves.
void AdoptZenithStdFace(gui::AxisPreset preset, std::optional<float> value) {
  gui::AxisPresetOverride faces{};
  faces.axes[0].std = value;
  gui::AdoptAxisPresetFacesInMemory(preset, faces);
}

void AdoptZenithTypeFace(gui::AxisPreset preset, std::optional<gui::AxisDistType> value) {
  gui::AxisPresetOverride faces{};
  faces.axes[0].type = value;
  gui::AdoptAxisPresetFacesInMemory(preset, faces);
}

}  // namespace

// Every case starts from drained channels: the downgrade counter and the notice list are
// consumed-on-read, so a leftover from a previous case reads as this one's own degradation.
class UserDefaults : public ::testing::Test {
 protected:
  void SetUp() override { ResetUserDefaultsChannels(); }

  // A fresh, empty override directory plus the document to find in it. Staging the precondition is
  // one statement in every case below; what is under test is always what happens next.
  static std::filesystem::path DirWith(const char* name, const json& doc) {
    const auto dir = FreshOverlayDir(name);
    EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
    return dir;
  }
};
TEST_F(UserDefaults, OverlayStylesRestartAndDocumentOverridesStaySeparate) {
  json defaults = { { "overlay_grid_width_px", 2.f },
                    { "overlay_grid_alpha", .45f },
                    { "overlay_horizon_width_px", 6.f },
                    { "overlay_horizon_alpha", .75f } };
  for (const auto& spec : gui::kCircleSpecs) {
    defaults[spec.Key("width_px")] = std::max(lumice::kMinStrokePx, 1.f + static_cast<int>(spec.family));
    defaults[spec.Key("alpha")] = .1f * (1 + static_cast<int>(spec.family));
  }
  const auto dir = DirWith("circle_styles", defaults);
  auto state = gui::MakeNewDocumentState(dir);
  EXPECT_FLOAT_EQ(state.grid_alpha, .45f);
  EXPECT_FLOAT_EQ(state.grid_width_px, 2);
  EXPECT_FLOAT_EQ(state.horizon_alpha, .75f);
  EXPECT_FLOAT_EQ(state.horizon_width_px, 6);
  for (const auto& spec : gui::kCircleSpecs) {
    const auto& c = state.circles[spec.family];
    EXPECT_EQ(c.width_px, defaults.at(spec.Key("width_px")).get<float>());
    EXPECT_EQ(c.alpha, defaults.at(spec.Key("alpha")).get<float>());
  }
  auto& group = state.circles[gui::AngularDistFamily::kAnthelion];
  group.line = true;
  group.width_px = 8;
  group.alpha = .8f;
  group.angles = { 22.5f, 50 };
  gui::GuiState loaded;
  ASSERT_TRUE(gui::DeserializeGuiStateJson(gui::SerializeGuiStateJson(state), loaded));
  const auto& saved = loaded.circles[gui::AngularDistFamily::kAnthelion];
  EXPECT_EQ(saved.angles, group.angles);
  EXPECT_TRUE(saved.line);
  EXPECT_FALSE(saved.label);
  EXPECT_EQ(saved.width_px, 8);
  EXPECT_EQ(saved.alpha, .8f);
  const auto fresh = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(fresh.circles[gui::AngularDistFamily::kAnthelion].width_px, 4);
  EXPECT_FALSE(fresh.circles[gui::AngularDistFamily::kAnthelion].line);
  EXPECT_EQ(loaded.circles[gui::AngularDistFamily::kAntisolar].width_px, 3);
}

// ================================================================================
// AC2 — `kView \ serialized` recomputed against the real serializer
// ================================================================================
TEST_F(UserDefaults, ac2_kview_difference_set_recomputed) {
  // Expected JSON root key for each FieldTier::kView field, or nullptr when the field is
  // expected to have NO serialized representation. This table is the recomputation: it is
  // checked in both directions against a real SerializeGuiStateJson output, so a field that
  // starts (or stops) being serialized flips a verdict here rather than silently widening
  // or narrowing what may be stored as a personal default.
  //
  // The field->key mapping is not identity everywhere (aspect_preset -> "aspect_ratio",
  // show_* -> "overlay_*"), which is exactly why this cannot be a name-equality check.
  struct ViewFieldKey {
    const char* field;
    const char* json_key;  // nullptr = expected to be absent from the schema
  };
  static constexpr ViewFieldKey kViewFieldKeys[] = {
    { "aspect_preset", "aspect_ratio" },
    { "aspect_portrait", "aspect_portrait" },
    { "bg_path", "bg_path" },
    { "bg_show", "bg_show" },
    { "bg_alpha", "bg_alpha" },
    { "bg_offset_x", "bg_offset_x" },
    { "bg_offset_y", "bg_offset_y" },
    { "bg_scale", "bg_scale" },
    { "show_horizon_line", "overlay_horizon_line" },
    { "show_horizon_label", "overlay_horizon_label" },
    { "show_grid_line", "overlay_grid_line" },
    { "show_grid_label", "overlay_grid_label" },
    { "circles", "overlay_sun_circle_angles" },
    { "horizon_width_px", "overlay_horizon_width_px" },
    { "grid_width_px", "overlay_grid_width_px" },
    { "horizon_color", "overlay_horizon_color" },
    { "grid_color", "overlay_grid_color" },
    { "horizon_alpha", "overlay_horizon_alpha" },
    { "grid_alpha", "overlay_grid_alpha" },
    { "angular_dist_section_open", "overlay_angular_dist_section_open" },
    // `markers` is the one field whose mapping is not one-to-one: the array serializes as THREE
    // root keys PER MARKER (eighteen in all), and this table has a column for one. The named key is
    // a representative — enough for the question this table asks, which is "is this field
    // serialized at all", since that is what eligibility is derived from. That the other seventeen
    // are all emitted, and each editable, is asserted where it can be asserted properly:
    // DefaultsDiff.registry_covers_every_row enumerates the REAL row set of a factory document and
    // compares it against a spelled-out list of all twenty-one marker keys.
    { "markers", "overlay_marker_zenith_line" },
    { "markers_alpha", "overlay_markers_alpha" },
    { "markers_radius_px", "overlay_markers_radius_px" },
    { "markers_section_open", "overlay_markers_section_open" },
    { "show_lens_border_line", "overlay_lens_border_line" },
    { "lens_border_color", "overlay_lens_border_color" },
    { "lens_border_alpha", "overlay_lens_border_alpha" },
    { "right_panel_collapsed", "right_panel_collapsed" },
    { "modal_layout_compact", "modal_layout_vertical" },
    { "entry_edit_preview_style", nullptr },
    { "left_panel_collapsed", nullptr },
    { "gui_log_level", nullptr },
    { "core_log_level", nullptr },
    { "log_to_file", nullptr },
    { "log_panel_open", nullptr },
  };

  const json root = json::parse(gui::SerializeGuiStateJson(gui::GuiState{}));
  EXPECT_TRUE(root.is_object());

  // 1. The table must enumerate the kView tier exactly — no field skipped, none invented.
  std::set<std::string> table_fields;
  for (const auto& row : kViewFieldKeys) {
    table_fields.insert(row.field);
  }
  std::set<std::string> tier_view_fields;
  for (const auto& entry : gui::kFieldTierTable) {
    if (entry.tier == gui::FieldTier::kView) {
      tier_view_fields.insert(entry.name);
    }
  }
  EXPECT_EQ(table_fields.size(), tier_view_fields.size());
  EXPECT_TRUE(table_fields == tier_view_fields);

  // 2. Each claim holds against the actual serializer output.
  std::set<std::string> recomputed_difference;
  for (const auto& row : kViewFieldKeys) {
    if (row.json_key == nullptr) {
      recomputed_difference.insert(row.field);
      continue;
    }
    EXPECT_TRUE(root.contains(row.json_key));
  }

  // 3. The recomputed difference set must equal the production constant that eligibility
  //    is derived from. This is the assertion the design doc's hand-eyeballed list is
  //    replaced by.
  std::set<std::string> constant_difference;
  for (const char* name : gui::kUnserializedViewFields) {
    constant_difference.insert(name);
  }
  EXPECT_TRUE(recomputed_difference == constant_difference);
  EXPECT_EQ(recomputed_difference.size(), static_cast<size_t>(6));
}

// ================================================================================
// AC3 — sparse round-trip
// ================================================================================
TEST_F(UserDefaults, ac3_sparse_overlay_round_trip) {
  const auto dir = FreshOverlayDir("ac3");

  // A genuinely sparse document: one namespace-1 singleton key, one namespace-1 kView key,
  // and one namespace-2 preset-library entry. Everything else must come back factory.
  json doc;
  doc["renderer"]["lens_type"] = "fisheye_equal_area";
  doc["bg_alpha"] = 0.25f;
  doc["presets"]["axis"]["column"]["zenith_std"] = 0.3f;  // the tighter value users asked for
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  const gui::GuiState state = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(state.renderer.lens_type, gui::kLensTypeFisheyeEqualArea);
  EXPECT_EQ(state.bg_alpha, 0.25f);

  // An untouched key reads back as the factory value, not as whatever the writer omitted.
  const gui::GuiState factory{};
  EXPECT_EQ(state.aspect_portrait, factory.aspect_portrait);
  EXPECT_EQ(state.sun.altitude, factory.sun.altitude);
  EXPECT_EQ(state.renderer.fov, factory.renderer.fov);

  // Preset-library half, read through its own query interface.
  const auto column = gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
  ASSERT_TRUE(column.has_value());
  EXPECT_EQ(*column, 0.3f);
  // A preset with no entry stays "no override" rather than defaulting to something.
  EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kLowitz, gui::AxisSlot::kZenith).has_value());

  // A well-formed file is not a degradation, and a stored value is not announced.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeNotices().size(), static_cast<size_t>(0));

  // The most common path of all: no override file yet. It must be a silent no-op, NOT a
  // degradation — counting it would fire the "your defaults were downgraded" notice on every
  // fresh install.
  const gui::GuiState untouched = gui::MakeNewDocumentState(FreshOverlayDir("absent"));
  const gui::GuiState seeded = gui::InitDefaultState();
  EXPECT_EQ(untouched.renderer.lens_type, seeded.renderer.lens_type);
  EXPECT_EQ(untouched.bg_alpha, seeded.bg_alpha);
  EXPECT_EQ(untouched.crystals.size(), seeded.crystals.size());
  EXPECT_EQ(untouched.layers.size(), seeded.layers.size());
  EXPECT_FLOAT_EQ(untouched.lamp.extinction_per_km, 1);
  EXPECT_FLOAT_EQ(factory.lamp.extinction_per_km, 1);
  // A sparse unrelated overlay uses the new seed; existing explicit overrides still win.
  EXPECT_FLOAT_EQ(state.lamp.extinction_per_km, 1);
  for (float extinction : { 0.0f, 0.25f, 7.0f }) {
    json overlay;
    overlay["lamp"]["extinction_per_km"] = extinction;
    EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, overlay));
    EXPECT_FLOAT_EQ(gui::MakeNewDocumentState(dir).lamp.extinction_per_km, extinction);
  }
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
}

// Eligibility must be enforced on the READ path, not merely recorded as metadata: the
// override file is a text file the user can hand-edit. One case per namespace would be three
// copies of the same staging; the point is that NONE of them reaches a new document, so they
// are smuggled together and the document is checked against the seeded contents as a whole.
//
// raypath_color is included because it is namespace 4 (kCollectionFields) exactly like
// layers/crystals/filters, but MakeNewDocumentState only cleared the other three, so a
// hand-edited file could put a colour-class list in every new document.
TEST_F(UserDefaults, ac3_ineligible_keys_cannot_be_smuggled_in) {
  const auto dir = FreshOverlayDir("ineligible");

  json doc;
  // namespace 3: ordinary serializable scalars the deserializer would happily read.
  doc["use_gpu_backend"] = true;
  doc["worker_count"] = 8;
  // namespace 4: collections. A hand-edited file must not make New start with someone
  // else's scene. Bare-array wire form for raypath_color (DeserializeGuiStateJson accepts it
  // directly under that key; see file_io.cpp's parse block).
  doc["layers"] = json::array();
  doc["layers"].push_back({ { "prob", 0.5f }, { "entries", json::array() } });
  doc["layers"].push_back({ { "prob", 0.5f }, { "entries", json::array() } });
  doc["legacy_colors"] = { { "mode", gui::kDocumentColorAdditive }, { "classes", json::array() } };
  doc["raypath_color"] = json::array();
  doc["raypath_color"].push_back({ { "color", { 1.0f, 0.0f, 0.0f } } });
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  const gui::GuiState state = gui::MakeNewDocumentState(dir);
  // The TOP-LEVEL key stays inert. This field does have a legitimate personal-default channel —
  // the `app` root key, covered by AppPreferencesRoundTripThroughTheAppRootKey below and by the
  // composition chain — and the two assertions are the two halves of one proposition: exactly one
  // of the two places this name can appear in the file decides the field.
  EXPECT_EQ(state.use_gpu_backend, gui::GuiState{}.use_gpu_backend);
  EXPECT_EQ(state.worker_count, gui::GuiState{}.worker_count);
  // Seeded contents only: exactly one layer with one entry, one crystal, no filters, no colours.
  EXPECT_EQ(state.layers.size(), static_cast<size_t>(1));
  EXPECT_EQ(state.layers[0].entries.size(), static_cast<size_t>(1));
  EXPECT_EQ(state.crystals.size(), static_cast<size_t>(1));
  EXPECT_EQ(state.filters.size(), static_cast<size_t>(0));
  EXPECT_EQ(state.raypath_color.size(), static_cast<size_t>(0));
  EXPECT_EQ(state.raypath_color_mode, gui::kDocumentColorPainter);
}

// The `app` root key: read / write / erase, and — the part that is easy to get backwards — that it
// is a DIFFERENT place in the file from the top-level key of the same name. The pair of assertions
// about those two locations is the point of the case: an implementation that wrote the top-level
// key would pass a naive round-trip through its own reader and fail here.
TEST_F(UserDefaults, LampCoordinatePreferenceAppliesAtStartupWithoutDocumentEffects) {
  const auto dir = FreshOverlayDir("lamp_coordinates");
  ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
  struct Restore {
    gui::LampCoordinateMode previous = gui::LampMainCoordinates();
    ~Restore() { gui::SetLampMainCoordinates(previous); }
  } restore;
  gui::LoadLampMainCoordinatesAtStartup(dir);
  EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kGround);
  gui::GuiState scene = gui::MakeNewDocumentState(dir);
  scene.use_lamp = true;
  scene.last_committed_state = gui::GuiState::ConfigSnapshot::From(scene);
  const auto before = gui::SerializeGuiStateJson(scene);
  gui::DefaultsPresenter settings;
  settings.Open(scene, gui::ReadActiveOverlayDoc());
  gui::WriteLampMainCoordinatesToDoc(settings.Working(), gui::LampCoordinateMode::kEye);
  EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kGround);
  settings.Open(scene, gui::ReadActiveOverlayDoc());  // Cancel/discard the unsaved draft.
  EXPECT_EQ(gui::ReadLampMainCoordinatesFromDoc(settings.Working()), gui::LampCoordinateMode::kGround);
  gui::WriteLampMainCoordinatesToDoc(settings.Working(), gui::LampCoordinateMode::kEye);
  ASSERT_TRUE(settings.Commit(scene));
  EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kGround);
  EXPECT_EQ(ReadOverlayDoc(dir)["app"]["lamp_main_coordinates"], "eye");
  gui::SetLampMainCoordinates(gui::LampCoordinateMode::kGround);
  gui::LoadLampMainCoordinatesAtStartup(dir);
  EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kEye);
  EXPECT_EQ(gui::SerializeGuiStateJson(scene), before);
  EXPECT_FALSE(scene.dirty);
  EXPECT_FALSE(gui::ReconcileGuiEffects(scene).need_resim);
  for (const auto& bad : std::vector<json>{ nullptr, true, 0, 1.5, "invalid", json::array() }) {
    EXPECT_EQ(gui::ReadLampMainCoordinatesFromDoc(bad), gui::LampCoordinateMode::kGround);
    WriteRawOverlay(dir, json{ { "app", { { "lamp_main_coordinates", bad } } } }.dump());
    gui::LoadLampMainCoordinatesAtStartup(dir);
    EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kGround);
  }
}

TEST_F(UserDefaults, LampEditorsShareCurrentChoiceAndUseOneStartupDefault) {
  const auto dir = FreshOverlayDir("lamp_window_coordinates");
  ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
  struct Restore {
    ~Restore() {
      gui::SetLampMainCoordinates(gui::LampCoordinateMode::kGround);
      gui::SetLampSceneCoordinates(gui::LampCoordinateMode::kGround);
    }
  } restore;
  gui::GuiState scene;
  const auto before = gui::SerializeGuiStateJson(scene);
  for (auto main_mode : { gui::LampCoordinateMode::kGround, gui::LampCoordinateMode::kEye }) {
    for (auto tool_mode : { gui::LampCoordinateMode::kGround, gui::LampCoordinateMode::kEye }) {
      gui::DefaultsPresenter settings;
      settings.Open(scene, gui::ReadActiveOverlayDoc());
      gui::WriteLampMainCoordinatesToDoc(settings.Working(), main_mode);
      gui::WriteLampSceneCoordinatesToDoc(settings.Working(), tool_mode);
      EXPECT_TRUE(settings.Commit(scene));
      const auto opposite = [](gui::LampCoordinateMode mode) {
        return mode == gui::LampCoordinateMode::kGround ? gui::LampCoordinateMode::kEye :
                                                          gui::LampCoordinateMode::kGround;
      };
      gui::SetLampMainCoordinates(opposite(main_mode));
      gui::SetLampSceneCoordinates(opposite(tool_mode));
      settings.Open(scene, gui::ReadActiveOverlayDoc());
      gui::WriteWorkerCountToDoc(settings.Working(), 3);
      EXPECT_TRUE(settings.Commit(scene));
      EXPECT_EQ(gui::LampMainCoordinates(), opposite(tool_mode));
      EXPECT_EQ(gui::LampSceneCoordinates(), opposite(tool_mode));
      gui::LoadLampMainCoordinatesAtStartup(dir);
      gui::LoadLampSceneCoordinatesAtStartup(dir);
      EXPECT_EQ(gui::LampMainCoordinates(), main_mode);
      EXPECT_EQ(gui::LampSceneCoordinates(), main_mode);
    }
  }
  EXPECT_EQ(gui::SerializeGuiStateJson(scene), before);
  WriteRawOverlay(dir, json{ { "app", { { "lamp_scene_coordinates", "eye" } } } }.dump());
  gui::LoadLampMainCoordinatesAtStartup(dir);
  EXPECT_EQ(gui::LampMainCoordinates(), gui::LampCoordinateMode::kEye);
  EXPECT_EQ(gui::LampSceneCoordinates(), gui::LampCoordinateMode::kEye);
  EXPECT_EQ(gui::ReadLampSceneCoordinatesFromDoc(json{ { "app", { { "lamp_scene_coordinates", 17 } } } }),
            gui::LampCoordinateMode::kGround);
}

TEST_F(UserDefaults, EntryEditPreviewStyleHasADiscreteAppOnlyDomain) {
  json doc = { { "bg_alpha", 0.7 }, { "app", { { "worker_count", 6 } } } };
  const json siblings = doc;
  EXPECT_FALSE(gui::ReadEntryEditPreviewStyleFromDoc(doc).has_value());
  for (int style = 0; style < gui::kCrystalStyleCount; ++style) {
    gui::WriteEntryEditPreviewStyleToDoc(doc, style);
    EXPECT_EQ(gui::ReadEntryEditPreviewStyleFromDoc(json::parse(doc.dump())), style);
    EXPECT_FALSE(doc.contains("entry_edit_preview_style"));
  }
  gui::WriteEntryEditPreviewStyleToDoc(doc, 1);
  EXPECT_EQ(gui::ReadEntryEditPreviewStyleFromDoc(doc), 1);
  gui::EraseEntryEditPreviewStyleFromDoc(doc);
  EXPECT_EQ(doc, siblings);
  for (const auto& bad :
       std::vector<json>{ true, 1.5, "2", nullptr, -1, 4, std::numeric_limits<std::uint64_t>::max(), 4294967297ULL }) {
    doc["app"]["entry_edit_preview_style"] = bad;
    EXPECT_FALSE(gui::ReadEntryEditPreviewStyleFromDoc(doc).has_value()) << bad;
  }
  for (const auto& bad : std::vector<json>{ nullptr, true, 3, "app", json::array() }) {
    EXPECT_FALSE(gui::ReadEntryEditPreviewStyleFromDoc(bad).has_value());
    EXPECT_FALSE(gui::ReadEntryEditPreviewStyleFromDoc(json{ { "app", bad } }).has_value());
  }
  doc = json::object();
  gui::WriteEntryEditPreviewStyleToDoc(doc, 0);
  gui::EraseEntryEditPreviewStyleFromDoc(doc);
  EXPECT_TRUE(doc.empty());
}

TEST_F(UserDefaults, AppWritersRepairMalformedParentsWithoutLosingOtherNamespaces) {
  struct Writer {
    const char* key;
    void (*write)(json&);
    json value;
  };
  const Writer writers[] = {
    { "use_gpu_backend", [](json& doc) { gui::WriteUseGpuBackendToDoc(doc, true); }, true },
    { "worker_count", [](json& doc) { gui::WriteWorkerCountToDoc(doc, 6); }, 6 },
    { "entry_edit_preview_style", [](json& doc) { gui::WriteEntryEditPreviewStyleToDoc(doc, 3); }, 3 },
    { "ui_scale_multiplier", [](json& doc) { gui::WriteUiScaleMultiplierToDoc(doc, 1.5f); }, 1.5 },
  };
  for (const auto& bad : std::vector<json>{ json::array(), true, 42, "invalid", nullptr }) {
    for (const auto& writer : writers) {
      SCOPED_TRACE(writer.key);
      json doc = { { "app", bad }, { "bg_alpha", 0.7 }, { "presets", { { "keep", 12 } } } };
      const json before = doc;
      EXPECT_NO_THROW(writer.write(doc));
      EXPECT_EQ(doc["bg_alpha"], before["bg_alpha"]);
      EXPECT_EQ(doc["presets"], before["presets"]);
      if (!doc["app"].is_object()) {
        ADD_FAILURE() << "app was not repaired: " << bad;
        continue;
      }
      EXPECT_EQ(doc["app"][writer.key], writer.value);
      doc = bad;
      EXPECT_NO_THROW(writer.write(doc));
      EXPECT_EQ(doc["app"][writer.key], writer.value);
    }
  }
}

TEST_F(UserDefaults, AppPreferencesRoundTripThroughTheAppRootKey) {
  json doc = json::object();
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(doc).has_value()) << "an empty document stores nothing";

  gui::WriteUseGpuBackendToDoc(doc, true);
  ASSERT_TRUE(gui::ReadUseGpuBackendFromDoc(doc).has_value());
  EXPECT_TRUE(*gui::ReadUseGpuBackendFromDoc(doc));
  EXPECT_TRUE(doc.contains("app"));
  EXPECT_TRUE(doc["app"].contains("use_gpu_backend"));
  EXPECT_FALSE(doc.contains("use_gpu_backend")) << "the value must NOT land at the document half's top level";

  gui::WriteUseGpuBackendToDoc(doc, false);
  ASSERT_TRUE(gui::ReadUseGpuBackendFromDoc(doc).has_value());
  EXPECT_FALSE(*gui::ReadUseGpuBackendFromDoc(doc)) << "false is a stored value, not an absent one";

  // Erase prunes the parent it empties, like the preset library's erase: a file opened by hand
  // must not accumulate `"app": {}` skeletons.
  gui::EraseUseGpuBackendFromDoc(doc);
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(doc).has_value());
  EXPECT_FALSE(doc.contains("app"));

  // A sibling key under `app` keeps the parent alive — the prune must be conditional, not a
  // wholesale erase of the section. (Nothing writes such a key today; this pins the shape the
  // section is meant to grow into.)
  doc["app"]["something_else"] = 1;
  gui::WriteUseGpuBackendToDoc(doc, true);
  gui::EraseUseGpuBackendFromDoc(doc);
  EXPECT_TRUE(doc.contains("app"));
  EXPECT_TRUE(doc["app"].contains("something_else"));
}

// The second member of the `app` namespace, asserted on its own rather than folded into the case
// above: the two fields share a root key but not a reader, so a trio that wrote the right key with
// the wrong parent — or pruned `app` while a sibling still lived there — would pass every assertion
// written about use_gpu_backend.
TEST_F(UserDefaults, WorkerCountRoundTripThroughTheAppRootKey) {
  json doc = json::object();
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(doc).has_value()) << "an empty document stores nothing";

  gui::WriteWorkerCountToDoc(doc, 2);
  ASSERT_TRUE(gui::ReadWorkerCountFromDoc(doc).has_value());
  EXPECT_EQ(*gui::ReadWorkerCountFromDoc(doc), 2);
  EXPECT_TRUE(doc.contains("app"));
  EXPECT_TRUE(doc["app"].contains("worker_count"));
  EXPECT_FALSE(doc.contains("worker_count")) << "the value must NOT land at the document half's top level";

  // 0 is the factory value AND a legal stored answer ("let the program pick, explicitly"). The two
  // resolve alike only while the factory value stays where it is, which is why the write path
  // records it rather than treating it as an erase — same argument as `false` above.
  gui::WriteWorkerCountToDoc(doc, 0);
  ASSERT_TRUE(gui::ReadWorkerCountFromDoc(doc).has_value());
  EXPECT_EQ(*gui::ReadWorkerCountFromDoc(doc), 0) << "0 is a stored value, not an absent one";

  gui::EraseWorkerCountFromDoc(doc);
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(doc).has_value());
  EXPECT_FALSE(doc.contains("app"));

  // The two members are independent: erasing one must not take the other with it, and the parent
  // survives as long as either is present. This is the sibling-key case the use_gpu_backend test
  // could only state with an invented key, now stated with the real second member.
  gui::WriteUseGpuBackendToDoc(doc, true);
  gui::WriteWorkerCountToDoc(doc, 4);
  gui::EraseWorkerCountFromDoc(doc);
  EXPECT_TRUE(doc.contains("app"));
  ASSERT_TRUE(gui::ReadUseGpuBackendFromDoc(doc).has_value());
  EXPECT_TRUE(*gui::ReadUseGpuBackendFromDoc(doc));
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(doc).has_value());
}

// Same malformed-shape sweep as the bool field's, plus the arms only a numeric field has: a
// non-integral number and a bool, both of which a naive is_number()/get<int>() reader would take.
TEST_F(UserDefaults, AMalformedWorkerCountReadsAsNothingStored) {
  json not_an_object = json::array();
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(not_an_object).has_value());

  json app_not_an_object = json::object();
  app_not_an_object["app"] = "4";
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(app_not_an_object).has_value());

  json value_is_a_string = json::object();
  value_is_a_string["app"]["worker_count"] = "4";
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(value_is_a_string).has_value());

  json value_is_fractional = json::object();
  value_is_fractional["app"]["worker_count"] = 1.5;
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(value_is_fractional).has_value())
      << "a fractional worker count is a hand-edit, not a number to truncate";

  json value_is_a_bool = json::object();
  value_is_a_bool["app"]["worker_count"] = true;
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(value_is_a_bool).has_value());

  // A same-type-but-out-of-range integer (a hand-edited file, not a type mismatch): must not
  // narrow into a sign-flipped or otherwise nonsensical int (code-review round 1, Minor 1).
  json value_is_too_large = json::object();
  value_is_too_large["app"]["worker_count"] = static_cast<std::int64_t>(99999999999LL);
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(value_is_too_large).has_value())
      << "an out-of-int-range worker count must read as nothing stored, not a narrowed value";

  json value_is_too_negative = json::object();
  value_is_too_negative["app"]["worker_count"] = static_cast<std::int64_t>(-99999999999LL);
  EXPECT_FALSE(gui::ReadWorkerCountFromDoc(value_is_too_negative).has_value());

  // Same as the bool field: a type error here costs the app half nothing beyond itself.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);

  json bad_root = json::array();
  gui::WriteWorkerCountToDoc(bad_root, 3);
  EXPECT_TRUE(bad_root.is_object());
  ASSERT_TRUE(gui::ReadWorkerCountFromDoc(bad_root).has_value());
  EXPECT_EQ(*gui::ReadWorkerCountFromDoc(bad_root), 3);
}

// The third member of the `app` namespace, and the first with no GuiState field behind it: the UI
// scale multiplier is read at startup, before any document exists, so its contract is stated on
// the document trio and on the startup loader rather than through MakeNewDocumentState.
TEST_F(UserDefaults, UiScaleMultiplierRoundTripThroughTheAppRootKey) {
  json doc = json::object();
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(doc).has_value()) << "an empty document stores nothing";

  for (const float step : gui::kAllowedUiScaleMultipliers) {
    gui::WriteUiScaleMultiplierToDoc(doc, step);
    const std::optional<float> back = gui::ReadUiScaleMultiplierFromDoc(doc);
    if (!back.has_value()) {
      ADD_FAILURE() << "step " << step << " did not round-trip";
      continue;
    }
    EXPECT_FLOAT_EQ(*back, step);
  }
  EXPECT_TRUE(doc["app"].contains("ui_scale_multiplier"));
  EXPECT_FALSE(doc.contains("ui_scale_multiplier")) << "the value must NOT land at the document half's top level";

  // 1.0 is the factory value AND a legal stored answer, recorded rather than erased — the same
  // argument as worker_count's 0.
  gui::WriteUiScaleMultiplierToDoc(doc, 1.0f);
  ASSERT_TRUE(gui::ReadUiScaleMultiplierFromDoc(doc).has_value());
  EXPECT_FLOAT_EQ(*gui::ReadUiScaleMultiplierFromDoc(doc), 1.0f);

  // The integral spellings a hand edit is likely to produce read as the step they mean.
  doc["app"]["ui_scale_multiplier"] = 2;
  ASSERT_TRUE(gui::ReadUiScaleMultiplierFromDoc(doc).has_value());
  EXPECT_FLOAT_EQ(*gui::ReadUiScaleMultiplierFromDoc(doc), 2.0f);

  gui::EraseUiScaleMultiplierFromDoc(doc);
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(doc).has_value());
  EXPECT_FALSE(doc.contains("app"));

  // Independent of its two siblings, in both directions.
  gui::WriteWorkerCountToDoc(doc, 4);
  gui::WriteUiScaleMultiplierToDoc(doc, 1.5f);
  gui::EraseWorkerCountFromDoc(doc);
  ASSERT_TRUE(gui::ReadUiScaleMultiplierFromDoc(doc).has_value());
  EXPECT_FLOAT_EQ(*gui::ReadUiScaleMultiplierFromDoc(doc), 1.5f);
  gui::EraseUiScaleMultiplierFromDoc(doc);
  EXPECT_FALSE(doc.contains("app"));
}

// Reject, don't clamp: a value outside the five steps is a hand edit the panel could never have
// written, and snapping it to a neighbour would apply a scale the user never chose.
TEST_F(UserDefaults, AUiScaleMultiplierOutsideTheStepsReadsAsNothingStored) {
  json off_step = json::object();
  off_step["app"]["ui_scale_multiplier"] = 1.3;
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(off_step).has_value()) << "1.3 is not a step";

  json out_of_range = json::object();
  out_of_range["app"]["ui_scale_multiplier"] = 3.0;
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(out_of_range).has_value());

  json value_is_a_string = json::object();
  value_is_a_string["app"]["ui_scale_multiplier"] = "1.5";
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(value_is_a_string).has_value());

  json value_is_a_bool = json::object();
  value_is_a_bool["app"]["ui_scale_multiplier"] = true;
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(value_is_a_bool).has_value());

  json app_not_an_object = json::object();
  app_not_an_object["app"] = 1.5;
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(app_not_an_object).has_value());

  json not_an_object = json::array();
  EXPECT_FALSE(gui::ReadUiScaleMultiplierFromDoc(not_an_object).has_value());

  // Same as its siblings: a type error in the app half costs nothing beyond itself.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
}

// The startup loader over its three outcomes — no file, a legal value, an illegal value — plus the
// "no directory" arm. Each must resolve to a number the window can be created with; the factory
// 1.0 is that number for every arm but the legal one.
TEST_F(UserDefaults, TheStartupLoaderResolvesTheMultiplierOrFallsBackToFactory) {
  EXPECT_FLOAT_EQ(gui::LoadUiScaleMultiplierAtStartup(std::nullopt), gui::kFactoryUiScaleMultiplier)
      << "the harness baseline has no config directory";

  const std::filesystem::path dir = FreshOverlayDir("ui_scale_startup");
  EXPECT_FLOAT_EQ(gui::LoadUiScaleMultiplierAtStartup(dir), 1.0f) << "no file yet: factory";

  WriteRawOverlay(dir, R"({"app": {"ui_scale_multiplier": 1.5}})");
  EXPECT_FLOAT_EQ(gui::LoadUiScaleMultiplierAtStartup(dir), 1.5f);

  WriteRawOverlay(dir, R"({"app": {"ui_scale_multiplier": 1.3}})");
  EXPECT_FLOAT_EQ(gui::LoadUiScaleMultiplierAtStartup(dir), 1.0f) << "off-step: factory, not the nearest step";

  // A malformed FILE is the one arm that is a degradation rather than an absence, and it is the
  // document half's business to report it; the loader still has to come back with a usable number.
  WriteRawOverlay(dir, "{ not json");
  EXPECT_FLOAT_EQ(gui::LoadUiScaleMultiplierAtStartup(dir), 1.0f);
  EXPECT_GT(gui::TakeUserDefaultsDowngradeCount(), 0);
}

// Removed edit-policy keys are ordinary unknown hints, including malformed legacy values.
// Loading them must preserve independent defaults and must not produce a downgrade notice.
TEST_F(UserDefaults, RetiredEditPolicyKeysAreIgnoredSilently) {
  const auto dir = FreshOverlayDir("retired_edit_policy");
  WriteRawOverlay(dir, R"({"modal_immediate_mode": false,
                          "app": {"edit_entry_staged_mode": "obsolete", "worker_count": 2}})");
  const auto state = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(state.worker_count, 2);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
  EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty());
}

// The file is user-editable, so every malformed shape has to read as "nothing stored" rather than
// throw. Each arm is a different node of the path being the wrong type, because they fail in
// different places in the reader.
TEST_F(UserDefaults, AMalformedAppSectionReadsAsNothingStored) {
  json not_an_object = json::array();
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(not_an_object).has_value());

  json app_not_an_object = json::object();
  app_not_an_object["app"] = "yes";
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(app_not_an_object).has_value());

  json value_not_a_bool = json::object();
  value_not_a_bool["app"]["use_gpu_backend"] = "true";
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(value_not_a_bool).has_value());

  json value_is_a_number = json::object();
  value_is_a_number["app"]["use_gpu_backend"] = 1;
  EXPECT_FALSE(gui::ReadUseGpuBackendFromDoc(value_is_a_number).has_value())
      << "JSON 1 is not JSON true; a number here is a hand-edit, not a value";

  // A type error in the app half costs the app half and nothing else — no downgrade is counted
  // and, unlike the document half, no other section is discarded over it.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);

  // The write path normalizes a malformed root instead of leaving it for the caller to write back.
  json bad_root = json::array();
  gui::WriteUseGpuBackendToDoc(bad_root, true);
  EXPECT_TRUE(bad_root.is_object());
  ASSERT_TRUE(gui::ReadUseGpuBackendFromDoc(bad_root).has_value());
  EXPECT_TRUE(*gui::ReadUseGpuBackendFromDoc(bad_root));
}

// --no-user-config and --user-config <empty dir> must be the same document. Both are "the
// user has saved nothing", reached by two different routes, and a user who cannot get the
// same result twice has no way to establish a factory baseline.
TEST_F(UserDefaults, switch_disabled_equals_empty_explicit_dir) {
  const auto empty_dir = FreshOverlayDir("switch_empty");

  gui::GuiState disabled;
  {
    ScopedUserConfigSource guard(gui::UserConfigSource::kDisabled);
    disabled = gui::MakeNewDocumentState();
  }
  gui::GuiState empty_explicit;
  {
    ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, empty_dir);
    empty_explicit = gui::MakeNewDocumentState();
  }
  EXPECT_TRUE(SerializesIdentically(disabled, empty_explicit));
  // Asserted separately because SerializesIdentically cannot see these fields: neither
  // use_gpu_backend nor worker_count has a key in SerializeGuiStateJson's output at all (their
  // channel is the `app` root key), so the comparison above is blind to them and would stay green
  // if the app-preferences path started handing out a non-factory value on a route where the user
  // has stored nothing.
  EXPECT_FALSE(disabled.use_gpu_backend);
  EXPECT_FALSE(empty_explicit.use_gpu_backend);
  EXPECT_EQ(disabled.worker_count, 0);
  EXPECT_EQ(empty_explicit.worker_count, 0);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);

  // ...and the comparison above is not vacuous: the SAME directory holding a real override
  // produces a DIFFERENT document through the same code path. Without this arm, a broken
  // switch that ignored explicit_dir would satisfy the equality assertion perfectly.
  json doc;
  doc["renderer"]["lens_type"] = "fisheye_equal_area";
  doc["bg_alpha"] = 0.25f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(empty_dir, doc));
  gui::GuiState overridden;
  {
    ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, empty_dir);
    overridden = gui::MakeNewDocumentState();
  }
  EXPECT_TRUE(!SerializesIdentically(disabled, overridden));
  EXPECT_EQ(overridden.renderer.lens_type, gui::kLensTypeFisheyeEqualArea);
  EXPECT_EQ(overridden.bg_alpha, 0.25f);

  // And with the switch back to disabled, that same on-disk file is invisible again.
  gui::GuiState disabled_again;
  {
    ScopedUserConfigSource guard(gui::UserConfigSource::kDisabled);
    disabled_again = gui::MakeNewDocumentState();
  }
  EXPECT_TRUE(SerializesIdentically(disabled, disabled_again));
  EXPECT_FALSE(disabled_again.use_gpu_backend);
  EXPECT_EQ(disabled_again.worker_count, 0);

  // Last, the harness's own baseline, asserted from inside the harness with NO guard in force.
  // This binary installs kTestHarnessUserConfigDefault before any test runs (gui_unit_test_env.cpp;
  // gui_test does the same from its main()); were that install dropped or flipped, the developer's
  // real config directory would reach this document instead. It is read through the switch's only
  // observable effect, since the source enum has no getter by design (one owner). The `overridden`
  // arm above is this line's detection power: a real file IS reachable through this same call when
  // the switch says so, so agreeing with `disabled` here is a fact about the baseline, not about
  // MakeNewDocumentState being inert.
  EXPECT_TRUE(SerializesIdentically(disabled, gui::MakeNewDocumentState()));
}

// Two ways of pointing --user-config somewhere unusable. Both must land on the factory document
// rather than on a crash: a corrupt file routes into the existing degradation path instead of
// around it, and a path to a REGULAR FILE (the flag takes a directory, and users point it at the
// user_defaults.json itself) is survivable — it simply has nothing to read.
TEST_F(UserDefaults, switch_explicit_dir_that_cannot_be_read_degrades_to_the_factory_document) {
  const auto broken = FreshOverlayDir("switch_broken");
  WriteRawOverlay(broken, "{ this is not json");
  const auto not_a_dir_parent = FreshOverlayDir("switch_not_a_dir");
  const std::filesystem::path not_a_dir = not_a_dir_parent / "plain_file.txt";
  {
    std::ofstream out(not_a_dir, std::ios::trunc);
    out << "not a directory";
  }

  struct Case {
    const char* name;
    std::filesystem::path path;
    int expect_downgrades;  // a file that parses as nothing is not a degradation to report
  };
  const Case kCases[] = {
    { "a corrupt override file", broken, 1 },
    { "a path to a regular file", not_a_dir, 0 },
  };

  const gui::GuiState factory = gui::InitDefaultState();
  for (const Case& c : kCases) {
    ResetUserDefaultsChannels();
    gui::GuiState state;
    {
      ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, c.path);
      state = gui::MakeNewDocumentState();
    }
    EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), c.expect_downgrades) << c.name;
    EXPECT_EQ(state.renderer.lens_type, factory.renderer.lens_type) << c.name;
    EXPECT_EQ(state.bg_alpha, factory.bg_alpha) << c.name;
    EXPECT_EQ(state.crystals.size(), factory.crystals.size()) << c.name;
  }
}

// ================================================================================
// AC4 — invariant I1
// ================================================================================
TEST_F(UserDefaults, ac4_file_value_beats_personal_default) {
  const auto dir = FreshOverlayDir("ac4");

  // Personal default: X.
  json doc;
  doc["renderer"]["lens_type"] = "fisheye_equal_area";
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  // Sanity: the personal default really does reach a NEW document (otherwise the negative
  // assertions below would pass vacuously).
  const gui::GuiState fresh = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(fresh.renderer.lens_type, gui::kLensTypeFisheyeEqualArea);

  // Forward: a file that states Y explicitly loads as Y, never as the personal default X.
  // This is invariant I1 — otherwise a .lmc someone sends you renders differently on your
  // machine, silently.
  json file_doc = json::parse(gui::SerializeGuiStateJson(gui::InitDefaultState()));
  file_doc["renderer"]["lens_type"] = "linear";
  gui::GuiState loaded;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(file_doc.dump(), loaded));
  EXPECT_EQ(loaded.renderer.lens_type, gui::kLensTypeLinear);

  // Reverse: an OLD file that is simply MISSING the key falls back to the FACTORY value,
  // not to the personal default.
  //
  // This is the "must not be left ambiguous" call in the AC, and it goes this way because
  // the alternative breaks reproducibility in a way nothing surfaces: if a missing key fell
  // back to the personal default, two people opening the same old file would render
  // different images with no indication why. "New document" is a decision the user just
  // made; "opened an old file" is not. Only the former takes personal defaults.
  json old_doc = file_doc;
  old_doc["renderer"].erase("lens_type");
  gui::GuiState old_loaded;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(old_doc.dump(), old_loaded));
  EXPECT_EQ(old_loaded.renderer.lens_type, gui::RenderConfig{}.lens_type);
  EXPECT_TRUE(old_loaded.renderer.lens_type != gui::kLensTypeFisheyeEqualArea);

  // The same pair on a second, differently-shaped key (a root scalar rather than a nested enum),
  // which is also the programmatic form of the manual walkthrough this feature used to be signed
  // off by: "set a user_defaults.json, start the GUI, observe New picking up the default and .lmc
  // Open unaffected". A one-time human check leaves no trace and has to be redone by hand every
  // time this file changes.
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, json{ { "bg_alpha", 0.33f } }));
  EXPECT_EQ(gui::MakeNewDocumentState(dir).bg_alpha, 0.33f);
  json lmc_doc = json::parse(gui::SerializeGuiStateJson(gui::InitDefaultState()));
  lmc_doc.erase("bg_alpha");
  gui::GuiState opened;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(lmc_doc.dump(), opened));
  EXPECT_EQ(opened.bg_alpha, gui::GuiState{}.bg_alpha);
  EXPECT_TRUE(opened.bg_alpha != 0.33f);
}

// The sky colour as a personal default, and the reason it gets its own case rather than riding on
// the coverage above: every probe field the round-trip cases already use is a SCALAR leaf
// (`renderer.lens_type` an enum, `bg_alpha` a float). `renderer.background` is an array leaf — "one
// row carrying the whole triple", as the defaults diff puts it — and the overlay is applied by
// nlohmann's merge_patch, whose treatment of the two shapes differs: objects merge key by key,
// arrays are REPLACED whole. A partial override of a scalar is not expressible; a partial override
// of an array is, which is why the third block below exists.
//
// It is also the field this whole scrum exists for. "I always want a blue sky" is the archetypal
// personal preference, and the eligibility verdict that permits it is inherited: `renderer` is a
// kStructSoft non-collection field, so ResolveDefaultEligibility("renderer") is kEligible (pinned
// in test_user_defaults_eligibility.cpp) and every one of its sub-fields rides along inside the
// single serialized `renderer` object. Nothing about `background` is decided separately — that
// inheritance IS the verdict, and this case is what shows it reaching a document.
TEST_F(UserDefaults, a_personal_sky_colour_reaches_new_documents_but_never_overrides_a_file) {
  const auto dir = FreshOverlayDir("sky_colour");

  // Three distinct channels, none of them 0 or 1: a swapped or dropped channel is then visible,
  // and none sits on a clamp boundary where an error would be absorbed. Same triple the rest of
  // this scrum probes with (test_preview_background.cpp, background_srgb_contract.json).
  constexpr float kSky[3] = { 0.2f, 0.35f, 0.6f };
  const gui::GuiState factory{};
  ASSERT_NE(factory.renderer.background[0], kSky[0]) << "probe colour equals the factory value; it proves nothing";

  json doc;
  doc["renderer"]["background"] = { kSky[0], kSky[1], kSky[2] };
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  const gui::GuiState fresh = gui::MakeNewDocumentState(dir);
  for (int j = 0; j < 3; ++j) {
    EXPECT_EQ(fresh.renderer.background[j], kSky[j]) << "channel " << j;
  }
  // The other half of merge_patch's object rule, asserted on the same document: naming one
  // sub-key of `renderer` must not blank the siblings the user did not mention.
  EXPECT_EQ(fresh.renderer.fov, factory.renderer.fov);
  EXPECT_EQ(fresh.renderer.lens_type, factory.renderer.lens_type);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);

  // Invariant I1, on an array leaf. A .lmc that states its own sky loads with that sky, and one
  // that is missing the key falls back to FACTORY — not to the personal default. Otherwise the
  // same file renders a different picture on two machines, which is precisely the property a
  // shared document is for.
  json file_doc = json::parse(gui::SerializeGuiStateJson(gui::InitDefaultState()));
  file_doc["renderer"]["background"] = { 0.9f, 0.05f, 0.42f };
  gui::GuiState loaded;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(file_doc.dump(), loaded));
  EXPECT_EQ(loaded.renderer.background[0], 0.9f);
  EXPECT_EQ(loaded.renderer.background[1], 0.05f);
  EXPECT_EQ(loaded.renderer.background[2], 0.42f);

  json old_doc = file_doc;
  old_doc["renderer"].erase("background");
  gui::GuiState old_loaded;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(old_doc.dump(), old_loaded));
  for (int j = 0; j < 3; ++j) {
    EXPECT_EQ(old_loaded.renderer.background[j], factory.renderer.background[j]) << "channel " << j;
    EXPECT_NE(old_loaded.renderer.background[j], kSky[j]) << "channel " << j << " came from the personal default";
  }

  // The array-shape hazard, pinned as it currently behaves rather than as it ought to: merge_patch
  // REPLACES the factory triple with whatever the file holds, so a hand-edited two-element array
  // reaches the deserializer with no third channel to fall back on. The `size() == 3` guard in
  // file_io.cpp then skips the key entirely and the document comes back factory-black — silently,
  // with no downgrade notice, because the guard predates the notice channel. That is a defect in
  // the READ path (469.3's territory, not this task's), and it is written down here so that a
  // future fix turns this assertion red instead of going unnoticed.
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, json{ { "renderer", { { "background", { 0.9f, 0.1f } } } } }));
  // Non-vacuity: the malformed value really is what the store now holds. Without this, the
  // factory-black assertion below would also pass on a write that silently dropped the key.
  const json stored = json::parse(std::ifstream(dir / gui::kUserDefaultsFileName));
  ASSERT_TRUE(stored["renderer"]["background"].is_array());
  ASSERT_EQ(stored["renderer"]["background"].size(), static_cast<size_t>(2));
  const gui::GuiState truncated = gui::MakeNewDocumentState(dir);
  for (int j = 0; j < 3; ++j) {
    EXPECT_EQ(truncated.renderer.background[j], factory.renderer.background[j])
        << "channel " << j << ": a malformed override must not half-apply";
  }
}

// ================================================================================
// AC5 — degradation, never a crash
// ================================================================================
// A broken override file must cost the user their personal defaults and nothing else: the app still
// opens on a usable document, and the fact that something was dropped is reported. The line the
// rows below draw is between "this build does not understand it" and "nobody could" — a key from a
// NEWER build is the normal shape of a file that has travelled, so ignoring it is correct and is
// not a degradation. Everything else is, and the whole overlay goes, including well-formed siblings:
// a half-applied set of defaults is harder to reason about, and to revert, than none at all.
TEST_F(UserDefaults, ABrokenOverrideFileCostsTheDefaultsAndSaysSoWithoutBreakingTheDocument) {
  struct DegradeCase {
    const char* name;
    const char* raw;
    bool expect_bg_alpha_applied;
    int expect_downgrades;
  };
  const DegradeCase kCases[] = {
    { "a key this build does not know", R"({"totally_unknown_key": 1, "bg_alpha": 0.75})", true, 0 },
    // bg_alpha is a float, so a string there makes the deserializer throw mid-merge — and the
    // well-formed sibling beside it goes too.
    { "a value of the wrong type", R"({"bg_alpha": "not_a_number", "aspect_portrait": true})", false, 1 },
    { "a truncated document", R"({"bg_alpha": 0.5, )", false, 1 },
    { "an array where an object belongs", "[1, 2, 3]", false, 1 },
    // The preset-library half degrades down the same channel. It is a row rather than a case of
    // its own because the verdict it needs is the one every row already carries.
    { "a preset value of the wrong type", R"({"presets": {"axis": {"column": {"zenith_std": "wide"}}}})", false, 1 },
  };

  const gui::GuiState factory{};
  for (const DegradeCase& c : kCases) {
    ResetUserDefaultsChannels();
    const auto dir = FreshOverlayDir("degrade");
    WriteRawOverlay(dir, c.raw);

    const gui::GuiState state = gui::MakeNewDocumentState(dir);
    EXPECT_EQ(state.bg_alpha, c.expect_bg_alpha_applied ? 0.75f : factory.bg_alpha) << c.name;
    EXPECT_EQ(state.aspect_portrait, factory.aspect_portrait) << c.name;
    EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), c.expect_downgrades) << c.name;
    // Still a usable new document, whatever was thrown away.
    EXPECT_EQ(state.layers.size(), static_cast<size_t>(1)) << c.name;
    // Nothing here leaves a preset override behind, and a REJECTED value is a drop rather than a
    // clamp: it is counted, but it must not also arrive as a "we adjusted this for you" notice.
    EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value())
        << c.name;
    EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty()) << c.name;
  }
}

// ================================================================================
// D9 — the badge tooltip's domain sentence names the zenith type family
// ================================================================================
// A Column label over a Zigzag zenith is out of domain while the mean, spread, azimuth and roll
// clauses of Column's sentence are all satisfied — without the distribution-family clause the
// tooltip would list four satisfied conditions and leave the actual reason unsaid. The family
// text comes from DescribeAxisPresetZenithTypeDomain, the same accepted-set list the preset
// library's type combo draws from, so the sentence cannot drift from what the classifier reads.
TEST_F(UserDefaults, AxisPresetDomainSentenceNamesTheZenithTypeFamily) {
  const std::string column = gui::DescribeAxisPresetDomain(gui::AxisPreset::kColumn);
  EXPECT_NE(column.find("zenith distribution"), std::string::npos);
  EXPECT_NE(column.find("Gauss"), std::string::npos);
  EXPECT_EQ(column.find("Zigzag"), std::string::npos) << "Zigzag is not in Column's accepted set";
  const std::string lowitz = gui::DescribeAxisPresetDomain(gui::AxisPreset::kLowitz);
  EXPECT_NE(lowitz.find("Zigzag"), std::string::npos) << "Zigzag is in Lowitz's accepted set";
}

// ================================================================================
// D8 — load-time out-of-domain preset values are stored verbatim, silently
// ================================================================================
// Since the axis label went sticky, an out-of-domain retune is an ordinary personal default: the
// value comes back exactly as stored — in both directions, and at both ends of what used to be
// Column's clamp domain — and nothing is filed as a degradation. The drift it creates is reported
// by the crystal badge's predicate, which is where "this no longer reads as Column" lives now.
TEST_F(UserDefaults, AnOutOfDomainPresetValueIsStoredVerbatimAndUnannounced) {
  struct VerbatimCase {
    const char* name;
    const char* preset_key;
    gui::AxisPreset preset;
    float stored;
  };
  const VerbatimCase kCases[] = {
    // Hand-edited, or written by a build whose classifier was wider.
    { "above Column's upper bound", "column", gui::AxisPreset::kColumn, 25.0f },
    // Zero and below are outside what Column/Plate/Parry used to clamp to; stored as-is now.
    { "below Plate's lower end of zero", "plate", gui::AxisPreset::kPlate, -3.0f },
    { "below Lowitz's lower bound", "lowitz", gui::AxisPreset::kLowitz, 5.0f },
  };

  for (const VerbatimCase& c : kCases) {
    ResetUserDefaultsChannels();
    json doc;
    doc["presets"]["axis"][c.preset_key]["zenith_std"] = c.stored;
    gui::MakeNewDocumentState(DirWith("verbatim", doc));

    const auto stored = gui::GetUserAxisPresetStdOverride(c.preset, gui::AxisSlot::kZenith);
    if (!stored.has_value()) {
      ADD_FAILURE() << c.name << ": no stored override for this preset";
      continue;  // no value to compare for this row; the rest still get checked
    }
    EXPECT_EQ(*stored, c.stored) << c.name << ": the load path bent the value";
    // And silently: an ordinary retune must not read as a degradation. The channel is
    // consumed-on-read, like the downgrade counter it mirrors.
    EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty()) << c.name;
  }
}

// code-review round 2 Major: ApplyAxisPresetOverridesFromJson only ever added/updated slots,
// never cleared one whose entry disappeared from the file. MakeNewDocumentState() is called
// repeatedly within one process (main.cpp startup, every DoNew(), every DoOpen() .json
// import), so a stale g_axis_overrides slot would keep answering with a deleted override
// until the process restarts. Both cases below call MakeNewDocumentState() twice against the
// same directory within a single test case (deliberately not draining the channels between the
// two calls) to reproduce the same-process, file-changed-underneath scenario. The second case
// covers a distinct branch from the first: passing an explicit override_dir means `dir`
// is truthy on both calls and never exercises the branch where GetUserConfigDir() ITSELF
// resolves to nullopt — the fix resets g_axis_overrides only inside `if (dir)`, so a
// process whose config directory becomes unavailable mid-run (removed out from under it,
// permissions revoked, disk full — its own doc comment lists these) would keep answering with
// the first call's override forever.
TEST_F(UserDefaults, d8_preset_override_does_not_leak_across_calls) {
  struct Case {
    const char* name;
    bool via_unavailable_config_dir;
  };
  const Case kCases[] = {
    { "the override disappears from the file", false },
    { "the config directory becomes unavailable", true },
  };

  for (const Case& c : kCases) {
    ResetUserDefaultsChannels();
    const auto dir = FreshOverlayDir("d8_leak");
    json doc;
    doc["presets"]["axis"]["column"]["zenith_std"] = 3.0f;
    EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
    gui::MakeNewDocumentState(dir);
    const auto first = gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    if (!first.has_value()) {
      ADD_FAILURE() << c.name << ": no stored override after the first call";
      continue;  // no value to compare for this row; the rest still get checked
    }
    EXPECT_EQ(*first, 3.0f) << c.name;

    if (c.via_unavailable_config_dir) {
      // The no-arg production call path (main.cpp / DoNew() / DoOpen() all call
      // MakeNewDocumentState() with no argument), with GetUserConfigDir() forced to nullopt.
      //
      // The kAutoDetect guard is what keeps this arm testing what it says. The harness baseline
      // is kDisabled, and under kDisabled the no-arg path returns nullopt without ever calling
      // GetUserConfigDir() — the arm would still pass (same verdict, by a different route) while
      // silently no longer exercising "GetUserConfigDir() went unavailable mid-process", the
      // regression it was written for. Restoring kAutoDetect for this scope re-arms
      // ScopedNoUserConfigDirEnv, which only has an effect on that branch.
      ScopedUserConfigSource auto_detect(gui::UserConfigSource::kAutoDetect);
      ScopedNoUserConfigDirEnv no_config_dir;
      gui::MakeNewDocumentState(std::nullopt);
    } else {
      // The user edits the file underneath the running process and removes the override — no
      // call to ResetUserAxisPresetOverrides() here, matching production (only
      // ApplyAxisPresetOverridesFromJson's internal reset should apply).
      EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, json::object()));
      gui::MakeNewDocumentState(dir);
    }
    EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value())
        << c.name;
  }
}

// AC2 — the core claim of D8, MEASURED rather than reasoned about: a retuned preset is still
// the same preset to ClassifyAxisPreset, which is what keeps its button highlighted and its
// preview on the typical-view branch. Four presets, each at a value inside its own domain
// (the domains point in opposite directions, so one example would prove nothing about the
// other side).
TEST_F(UserDefaults, preset_identity_survives_retuning) {
  const auto dir = FreshOverlayDir("preset_identity");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  struct Case {
    gui::AxisPreset preset;
    float tuned_std;
  };
  // Column / Plate / Parry at 0.3 (the beta user's habit, tighter than factory); Lowitz at 20,
  // which is inside its (15, inf) domain and well away from the factory 40.
  const Case cases[] = {
    { gui::AxisPreset::kColumn, 0.3f },
    { gui::AxisPreset::kPlate, 0.3f },
    { gui::AxisPreset::kParry, 0.3f },
    { gui::AxisPreset::kLowitz, 20.0f },
  };

  for (const auto& c : cases) {
    const auto& entry = gui::AxisPresetEntryFor(c.preset);
    // Staged straight into the in-memory cache: every tuned_std here sits inside its own
    // domain, so this is the same state a committed edit would leave behind, minus the IO the
    // claim under test does not involve.
    AdoptZenithStdFace(c.preset, c.tuned_std);

    // Exactly what the modal's preset button assembles into its edit buffer.
    const gui::AxisDist zenith = gui::EffectiveAxisPresetZenith(entry);
    EXPECT_EQ(zenith.std, c.tuned_std);
    EXPECT_EQ(static_cast<int>(gui::ClassifyAxisPreset(zenith, entry.azimuth, entry.roll)), static_cast<int>(c.preset));

    // The preview's typical-view branch is selected by the classified preset, so it follows
    // from the line above; asserted anyway because "preview goes somewhere else" is the
    // symptom a user would report, and it should fail HERE rather than as a screenshot.
    float rotation[16] = {};
    float typical[16] = {};
    gui::DefaultPreviewRotation(gui::ClassifyAxisPreset(zenith, entry.azimuth, entry.roll), nullptr, rotation);
    gui::DefaultPreviewRotation(c.preset, nullptr, typical);
    for (int i = 0; i < 16; ++i) {
      EXPECT_EQ(rotation[i], typical[i]);
    }
  }
}

// AC5 (store half) — an out-of-domain retune is stored VERBATIM and raises nothing: since the axis
// label went sticky, "Column with a wide zenith" is an ordinary personal default, and the crystal
// carrying it is where the drift shows (the out-of-domain badge), not the store. Asserted through
// the load path, not just the in-memory adopt, so the file round trip is inside the case.
TEST_F(UserDefaults, preset_write_stores_out_of_domain_values_verbatim) {
  const auto dir = FreshOverlayDir("preset_write_verbatim");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json doc = json::object();
  doc["presets"]["axis"]["column"]["zenith_std"] = 25.0f;  // above Column's usual (0, 10)
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
  gui::MakeNewDocumentState(dir);

  EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith),
            std::optional<float>(25.0f))
      << "the store bent the value back into the classifier's domain";
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0) << "an ordinary retune must not read as a degradation";

  const auto& column = gui::AxisPresetEntryFor(gui::AxisPreset::kColumn);
  const gui::AxisDist zenith = gui::EffectiveAxisPresetZenith(column);
  EXPECT_FLOAT_EQ(zenith.std, 25.0f);
  // And the honest statement of what that means: the composed zenith no longer reads as Column —
  // exactly the state AxisLabelOutOfDomain exists to report on the crystal.
  EXPECT_EQ(static_cast<int>(gui::ClassifyAxisPreset(zenith, column.azimuth, column.roll)),
            static_cast<int>(gui::AxisPreset::kCustom));
}

// AC1 + AC5 — the whole life of a preset override on one staging: retune Column to the value the
// beta user asked for and confirm a fresh process reads it back (AC1), then restore it to factory
// and confirm the revert was surgical (AC5) — byte-identical to kAxisPresets, key gone from the
// file with its empty parents pruned, and NOTHING else disturbed, neither the other preset nor the
// GuiState half of the same file. That last part is what a wholesale rewrite would break.
//
// MakeNewDocumentState() is the "restart" throughout: it is the exact call startup makes, and it
// re-reads the file from disk. Write and revert share one file and one session on purpose — they
// are one user's sequence, and staging them separately said the same setup twice.
TEST_F(UserDefaults, preset_override_round_trips_across_a_reload_and_reverting_one_is_surgical) {
  const auto dir = FreshOverlayDir("preset_lifecycle");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  // A file that already carries a GuiState default, so the write path has a neighbour to
  // preserve rather than an empty document to overwrite.
  json seed;
  seed["bg_alpha"] = 0.42f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, seed));

  // Two independent read-modify-write cycles through WriteAxisPresetStdToDoc, the owner
  // of the document shape the panel's Save also goes through.
  EXPECT_TRUE(SeedPresetOverrideOnDisk(dir, gui::AxisPreset::kColumn, 0.3f));
  EXPECT_TRUE(SeedPresetOverrideOnDisk(dir, gui::AxisPreset::kPlate, 0.5f));

  // What LANDED, read through this file's own raw reader rather than the production one so a
  // writer bug and a reader bug cannot cancel out into a pass. Taken after the SECOND write, which
  // is also how this says the second write did not take the first one with it: without that, the
  // whole case still passes when the write is a wholesale rewrite of the presets subtree —
  // measured with exactly that mutation.
  {
    const json after_two_writes = ReadOverlayDoc(dir);
    const auto kept_column = ReadPresetStd(after_two_writes, "column");
    const auto kept_plate = ReadPresetStd(after_two_writes, "plate");
    ASSERT_TRUE(kept_column.has_value());
    ASSERT_TRUE(kept_plate.has_value());
    EXPECT_EQ(*kept_column, 0.3f);
    EXPECT_EQ(*kept_plate, 0.5f);
    EXPECT_TRUE(after_two_writes.contains("bg_alpha"));
    EXPECT_EQ(after_two_writes.value("bg_alpha", 0.0f), 0.42f);
  }

  // The session picks the file up the way startup does — which is also what loads the value the
  // memory-side assertion after the revert is about, so that one is about a value that was really
  // there rather than one which never arrived.
  gui::MakeNewDocumentState(dir);
  const auto loaded = gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(*loaded, 0.3f);
  // ...and that is what pressing the Column button would write into the crystal.
  EXPECT_EQ(gui::EffectiveAxisPresetZenith(gui::AxisPresetEntryFor(gui::AxisPreset::kColumn)).std, 0.3f);

  // Drop the in-memory state the way a restart would, then re-resolve: the value has to come back
  // off the disk rather than out of the cache the write left warm.
  gui::ResetUserAxisPresetOverrides();
  EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
  gui::MakeNewDocumentState(dir);
  const auto reloaded = gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
  ASSERT_TRUE(reloaded.has_value());
  EXPECT_EQ(*reloaded, 0.3f);

  EXPECT_TRUE(RestoreOnePresetOnDisk(dir, gui::AxisPreset::kColumn));

  // Factory again, field by field against the table itself.
  const auto& column = gui::AxisPresetEntryFor(gui::AxisPreset::kColumn);
  EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
  const gui::AxisDist restored = gui::EffectiveAxisPresetZenith(column);
  EXPECT_EQ(static_cast<int>(restored.type), static_cast<int>(column.zenith.type));
  EXPECT_EQ(restored.mean, column.zenith.mean);
  EXPECT_EQ(restored.std, column.zenith.std);

  const json doc = ReadOverlayDoc(dir);
  EXPECT_TRUE(!ReadPresetStd(doc, "column").has_value());
  // Untouched: the other preset and the GuiState key sharing the file.
  const auto survivor = ReadPresetStd(doc, "plate");
  ASSERT_TRUE(survivor.has_value());
  EXPECT_EQ(*survivor, 0.5f);
  EXPECT_EQ(doc.value("bg_alpha", 0.0f), 0.42f);

  // Reverting the last preset prunes the now-empty parents, so a hand-opened file does not
  // accumulate `"presets": {"axis": {}}` skeletons.
  EXPECT_TRUE(RestoreOnePresetOnDisk(dir, gui::AxisPreset::kPlate));
  const json pruned = ReadOverlayDoc(dir);
  EXPECT_TRUE(!pruned.contains("presets"));
  EXPECT_EQ(pruned.value("bg_alpha", 0.0f), 0.42f);
}

// Custom is the classifier's "none of the above", not a built-in identity, so nothing about it
// may reach the file. Asserted at the STORE, not only at the UI: the UI not drawing an input is
// the first defense, and a defense that exists only in a widget is one a future refactor removes
// without noticing. (Random used to share this no-op status; since the defaults-panel unlock task
// it stores its three axes like any other storable preset — see
// preset_random_is_storable_and_old_files_resolve_to_factory.)
TEST_F(UserDefaults, preset_custom_stores_nothing) {
  const auto dir = FreshOverlayDir("preset_custom");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json working = json::object();
  const auto preset = gui::AxisPreset::kCustom;
  EXPECT_TRUE(!gui::GetUserAxisPresetStdOverride(preset, gui::AxisSlot::kZenith).has_value());
  // Both document mutators are no-ops for it, asserted in both directions: a write must not invent
  // a key, and an erase must not leave a `presets`/`axis` skeleton behind. They are the primitives
  // the panel's §1 controls call, so this is the store-level defense in the place the panel would
  // actually hit it.
  // One assertion per direction, not one after both: checking only the net effect of write+erase
  // would still pass if a future write DID invent a key, so long as the erase removed it again.
  gui::WriteAxisPresetStdToDoc(working, preset, gui::AxisSlot::kZenith, 3.0f);
  EXPECT_TRUE(working.empty());  // a write must not invent a key
  gui::EraseAxisPresetStdFromDoc(working, preset, gui::AxisSlot::kZenith);
  EXPECT_TRUE(working.empty());  // an erase must not leave a skeleton behind

  // Nothing reached the file either.
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, working));
  const json doc = ReadOverlayDoc(dir);
  EXPECT_TRUE(!doc.contains("presets"));

  // And the table itself agrees about which presets those are, so this test cannot pass by
  // testing a set that has quietly stopped matching the one the UI renders.
  int storable = 0;
  for (const auto& entry : gui::kAxisPresets) {
    if (entry.override_json_name != nullptr) {
      ++storable;
    } else {
      EXPECT_EQ(static_cast<int>(entry.id), static_cast<int>(gui::AxisPreset::kCustom));
    }
  }
  EXPECT_EQ(storable, 5);  // Column / Plate / Parry / Lowitz / Random
}

// ================================================================================================
// The zenith-TYPE face of the same override. Each case mirrors the std case of the same name
// above; the two families are parallel by design (see AxisPresetOverride in user_defaults.cpp).
// ================================================================================================

// The document primitives, per adjustable preset: a write lands as the .lmc spelling of the type,
// reads back as the enumerator, and the erase takes only its own key — the std beside it stays.
TEST_F(UserDefaults, preset_zenith_type_override_write_and_read) {
  for (const auto& entry : gui::kAxisPresets) {
    if (entry.override_json_name == nullptr) {
      continue;
    }
    json doc = json::object();
    gui::WriteAxisPresetStdToDoc(doc, entry.id, gui::AxisSlot::kZenith, 0.3f);
    gui::WriteAxisPresetTypeToDoc(doc, entry.id, gui::AxisSlot::kZenith, gui::AxisDistType::kLaplacian);

    // What LANDED, through this file's raw readers: the spelling is the shared table's, which is
    // also what SerializeAxisDist writes into an .lmc — pinned as the literal so a re-spelling of
    // either side shows up here.
    EXPECT_EQ(ReadPresetTypeSpelling(doc, entry.override_json_name), std::optional<std::string>("laplacian"))
        << entry.label;
    EXPECT_EQ(ReadPresetStd(doc, entry.override_json_name), std::optional<float>(0.3f)) << entry.label;

    const auto read = gui::ReadAxisPresetTypeFromDoc(doc, entry.id, gui::AxisSlot::kZenith);
    if (!read.has_value()) {
      ADD_FAILURE() << entry.label << ": the type that was just written does not read back";
      continue;
    }
    EXPECT_EQ(static_cast<int>(*read), static_cast<int>(gui::AxisDistType::kLaplacian)) << entry.label;

    // Erase is per key: the type goes, the std beside it does not, and the node survives because
    // it still has a key.
    gui::EraseAxisPresetTypeFromDoc(doc, entry.id, gui::AxisSlot::kZenith);
    EXPECT_TRUE(!gui::ReadAxisPresetTypeFromDoc(doc, entry.id, gui::AxisSlot::kZenith).has_value()) << entry.label;
    EXPECT_EQ(ReadPresetStd(doc, entry.override_json_name), std::optional<float>(0.3f)) << entry.label;
    EXPECT_TRUE(doc.contains("presets")) << entry.label;

    // ...and the other way round: erasing the std leaves the type.
    gui::WriteAxisPresetTypeToDoc(doc, entry.id, gui::AxisSlot::kZenith, gui::AxisDistType::kUniform);
    gui::EraseAxisPresetStdFromDoc(doc, entry.id, gui::AxisSlot::kZenith);
    EXPECT_TRUE(!ReadPresetStd(doc, entry.override_json_name).has_value()) << entry.label;
    EXPECT_EQ(ReadPresetTypeSpelling(doc, entry.override_json_name), std::optional<std::string>("uniform"))
        << entry.label;

    // Last key out prunes the node and its parents.
    gui::EraseAxisPresetTypeFromDoc(doc, entry.id, gui::AxisSlot::kZenith);
    EXPECT_TRUE(doc.empty()) << entry.label;
  }

  // The read is raw: a recognised type outside this preset's set still reads back (the judgement
  // is the validator's), while a spelling the shared table does not know reads as absent.
  json hand_edited = json::object();
  hand_edited["presets"]["axis"]["column"]["zenith_type"] = "zigzag";
  const auto raw = gui::ReadAxisPresetTypeFromDoc(hand_edited, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
  ASSERT_TRUE(raw.has_value());
  EXPECT_EQ(static_cast<int>(*raw), static_cast<int>(gui::AxisDistType::kZigzag));
  hand_edited["presets"]["axis"]["column"]["zenith_type"] = "Gauss";  // display name, not the JSON one
  EXPECT_TRUE(
      !gui::ReadAxisPresetTypeFromDoc(hand_edited, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
  hand_edited["presets"]["axis"]["column"]["zenith_type"] = 3;  // not even a string
  EXPECT_TRUE(
      !gui::ReadAxisPresetTypeFromDoc(hand_edited, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
}

// AC3 — the mechanical proof that a type override stays inside the classifier's legal domain:
// every adjustable preset × every type its accepted set lists, pushed through the same cache and
// the same resolution the modal's preset button uses, still classifies as itself. The factory std
// is left in place so the claim is about the type alone.
// The NON-zenith axis faces: the document primitives land per axis and per face, read back, and
// each erase takes only its own key. The store's face family is one spelling for all three axes —
// this is where a wrong-slot write (azimuth landing under zenith, the mis-wiring family the panel's
// per-axis cells make reachable) shows up as a failed read-back rather than silently working.
TEST_F(UserDefaults, preset_axis_faces_are_independent_per_axis) {
  for (const auto& entry : gui::kAxisPresets) {
    if (entry.override_json_name == nullptr) {
      continue;
    }
    json doc = json::object();
    gui::WriteAxisPresetMeanToDoc(doc, entry.id, gui::AxisSlot::kAzimuth, 45.0f);
    gui::WriteAxisPresetStdToDoc(doc, entry.id, gui::AxisSlot::kRoll, 2.5f);
    gui::WriteAxisPresetTypeToDoc(doc, entry.id, gui::AxisSlot::kRoll, gui::AxisDistType::kZigzag);

    // What LANDED: the keys are the axis-prefixed ones, spelled per the document contract.
    EXPECT_EQ(doc["presets"]["axis"][entry.override_json_name]["azimuth_mean"].get<float>(), 45.0f) << entry.label;
    EXPECT_EQ(doc["presets"]["axis"][entry.override_json_name]["roll_std"].get<float>(), 2.5f) << entry.label;
    EXPECT_EQ(doc["presets"]["axis"][entry.override_json_name]["roll_type"].get<std::string>(), "zigzag")
        << entry.label;

    // The reads answer per axis; the zenith faces of the same node are untouched.
    EXPECT_EQ(gui::ReadAxisPresetMeanFromDoc(doc, entry.id, gui::AxisSlot::kAzimuth), std::optional<float>(45.0f));
    EXPECT_EQ(gui::ReadAxisPresetStdFromDoc(doc, entry.id, gui::AxisSlot::kRoll), std::optional<float>(2.5f));
    EXPECT_EQ(gui::ReadAxisPresetTypeFromDoc(doc, entry.id, gui::AxisSlot::kRoll),
              std::optional<gui::AxisDistType>(gui::AxisDistType::kZigzag));
    EXPECT_FALSE(gui::ReadAxisPresetMeanFromDoc(doc, entry.id, gui::AxisSlot::kRoll).has_value());
    EXPECT_FALSE(gui::ReadAxisPresetStdFromDoc(doc, entry.id, gui::AxisSlot::kAzimuth).has_value());
    EXPECT_FALSE(gui::ReadAxisPresetMeanFromDoc(doc, entry.id, gui::AxisSlot::kZenith).has_value());

    // Each erase takes only its own key; the other axes' faces survive.
    gui::EraseAxisPresetMeanFromDoc(doc, entry.id, gui::AxisSlot::kAzimuth);
    EXPECT_FALSE(gui::ReadAxisPresetMeanFromDoc(doc, entry.id, gui::AxisSlot::kAzimuth).has_value());
    EXPECT_EQ(gui::ReadAxisPresetStdFromDoc(doc, entry.id, gui::AxisSlot::kRoll), std::optional<float>(2.5f));
  }
}

// Random stores its three uniform-360 axes like any other storable preset, and a file that predates
// its key resolves to the factory definition — the old-format compatibility the panel's Random rows
// rely on.
TEST_F(UserDefaults, preset_random_is_storable_and_old_files_resolve_to_factory) {
  const auto dir = FreshOverlayDir("preset_random_faces");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  // An OLD file: only Column's zenith std. Nothing for Random.
  json seed;
  seed["presets"]["axis"]["column"]["zenith_std"] = 0.3f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, seed));
  gui::MakeNewDocumentState(dir);

  const auto& random = gui::AxisPresetEntryFor(gui::AxisPreset::kRandom);
  ASSERT_NE(random.override_json_name, nullptr) << "Random must carry an override key";
  EXPECT_FALSE(gui::GetUserAxisPresetMeanOverride(gui::AxisPreset::kRandom, gui::AxisSlot::kZenith).has_value());
  EXPECT_FALSE(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kRandom, gui::AxisSlot::kRoll).has_value());
  const gui::AxisDist effective = gui::EffectiveAxisPresetDist(random, gui::AxisSlot::kZenith);
  EXPECT_EQ(effective.mean, random.zenith.mean);
  EXPECT_EQ(effective.std, random.zenith.std);

  // Store Random faces through the production owners, reload, and the effective definition follows.
  json doc = ReadOverlayDoc(dir);
  gui::WriteAxisPresetMeanToDoc(doc, gui::AxisPreset::kRandom, gui::AxisSlot::kZenith, 30.0f);
  gui::WriteAxisPresetStdToDoc(doc, gui::AxisPreset::kRandom, gui::AxisSlot::kRoll, 5.0f);
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
  gui::MakeNewDocumentState(dir);
  EXPECT_EQ(gui::EffectiveAxisPresetDist(random, gui::AxisSlot::kZenith).mean, 30.0f);
  EXPECT_EQ(gui::EffectiveAxisPresetDist(random, gui::AxisSlot::kRoll).std, 5.0f);
  // Column's staged std survived the reload beside Random's new keys.
  EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith),
            std::optional<float>(0.3f));
}

// The chip's definition assembly resolves EVERY axis through the stored faces — the modal's chip
// switch and Reset All build the loaded triple from these three calls, so a per-axis composition
// miss here is a wrong distribution on the crystal.
TEST_F(UserDefaults, effective_definition_resolves_every_axis_face) {
  gui::AxisPresetOverride faces{};
  faces.axes[0].std = 4.0f;                            // zenith std
  faces.axes[1].mean = 120.0f;                         // azimuth mean
  faces.axes[2].type = gui::AxisDistType::kLaplacian;  // roll type
  gui::AdoptAxisPresetFacesInMemory(gui::AxisPreset::kColumn, faces);

  const auto& column = gui::AxisPresetEntryFor(gui::AxisPreset::kColumn);
  const gui::AxisDist zenith = gui::EffectiveAxisPresetDist(column, gui::AxisSlot::kZenith);
  const gui::AxisDist azimuth = gui::EffectiveAxisPresetDist(column, gui::AxisSlot::kAzimuth);
  const gui::AxisDist roll = gui::EffectiveAxisPresetDist(column, gui::AxisSlot::kRoll);
  EXPECT_EQ(zenith.std, 4.0f);
  EXPECT_EQ(zenith.mean, column.zenith.mean);  // unstored faces stay factory
  EXPECT_EQ(azimuth.mean, 120.0f);
  EXPECT_EQ(azimuth.std, column.azimuth.std);
  EXPECT_EQ(static_cast<int>(roll.type), static_cast<int>(gui::AxisDistType::kLaplacian));
  EXPECT_EQ(roll.mean, column.roll.mean);
  gui::AdoptAxisPresetFacesInMemory(gui::AxisPreset::kColumn, gui::AxisPresetOverride{});
}

TEST_F(UserDefaults, preset_identity_survives_type_retuning) {
  const auto dir = FreshOverlayDir("preset_type_identity");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  int combinations = 0;
  for (const auto& entry : gui::kAxisPresets) {
    if (entry.override_json_name == nullptr) {
      continue;
    }
    for (const auto& choice : gui::AcceptedZenithTypesForPreset(entry.id)) {
      AdoptZenithTypeFace(entry.id, choice.type);
      const gui::AxisDist zenith = gui::EffectiveAxisPresetZenith(entry);
      EXPECT_EQ(static_cast<int>(zenith.type), static_cast<int>(choice.type)) << entry.label << " / " << choice.label;
      EXPECT_EQ(zenith.mean, entry.zenith.mean);
      EXPECT_EQ(zenith.std, entry.zenith.std);
      EXPECT_EQ(static_cast<int>(gui::ClassifyAxisPreset(zenith, entry.azimuth, entry.roll)),
                static_cast<int>(entry.id))
          << entry.label << " / " << choice.label;
      ++combinations;
    }
    gui::AdoptAxisPresetFacesInMemory(entry.id, gui::AxisPresetOverride{});
  }
  EXPECT_EQ(combinations,
            4 + 4 + 4 + 5);  // Column / Plate / Parry gauss-like; Lowitz + zigzag (Random's accepted set is empty)
}

// Since the axis label went sticky, a stored type is adopted whatever the classifier would keep
// the preset under — Column + zigzag is an ordinary retune, reported by the crystal's badge, not
// refused. The only refusal left is a spelling the table does not know: it has no distribution to
// name, loads as no override, and says so through the downgrade channel.
TEST_F(UserDefaults, preset_zenith_type_stores_any_recognisable_spelling) {
  const auto dir = FreshOverlayDir("preset_type_any");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json doc = json::object();
  doc["presets"]["axis"]["column"]["zenith_type"] = "zigzag";     // outside the classifier's set for Column
  doc["presets"]["axis"]["column"]["zenith_std"] = 0.3f;          // a good std in the same node is kept
  doc["presets"]["axis"]["plate"]["zenith_type"] = "triangular";  // not a spelling at all
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
  AdoptZenithTypeFace(gui::AxisPreset::kColumn, gui::AxisDistType::kLaplacian);  // stale
  gui::MakeNewDocumentState(dir);

  const auto& column = gui::AxisPresetEntryFor(gui::AxisPreset::kColumn);
  const auto stored_type = gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
  ASSERT_TRUE(stored_type.has_value()) << "a recognisable spelling outside the accepted set was refused";
  EXPECT_EQ(static_cast<int>(*stored_type), static_cast<int>(gui::AxisDistType::kZigzag));
  EXPECT_EQ(static_cast<int>(gui::EffectiveAxisPresetZenith(column).type),
            static_cast<int>(gui::AxisDistType::kZigzag));
  EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith),
            std::optional<float>(0.3f));
  EXPECT_TRUE(!gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith).has_value());

  // Exactly one notice: the unspellable "triangular". The Column retune is not a degradation.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 1);
  const auto notices = gui::TakeUserDefaultsDowngradeNotices();
  ASSERT_EQ(notices.size(), static_cast<size_t>(1));
  EXPECT_NE(notices[0].find("presets.axis.plate"), std::string::npos) << notices[0];
  EXPECT_NE(notices[0].find("triangular"), std::string::npos) << notices[0];

  // Custom keeps its no-override status: the document primitives are no-ops for it in both
  // directions, as for the std face. (Random's type face is storable since the unlock task and is
  // covered by the per-axis face test.)
  {
    json working = json::object();
    gui::WriteAxisPresetTypeToDoc(working, gui::AxisPreset::kCustom, gui::AxisSlot::kZenith,
                                  gui::AxisDistType::kUniform);
    EXPECT_TRUE(working.empty());
    gui::EraseAxisPresetTypeFromDoc(working, gui::AxisPreset::kCustom, gui::AxisSlot::kZenith);
    EXPECT_TRUE(working.empty());
    EXPECT_TRUE(!gui::ReadAxisPresetTypeFromDoc(working, gui::AxisPreset::kCustom, gui::AxisSlot::kZenith).has_value());
  }
}

// The sticky end of the same road: a full-uniform-360 zenith retuned onto Plate is STORED as 360 —
// and the composed preset stops reading as Plate, which is the crystal badge's job to report.
// Pinned end-to-end so "uniform means range, let it go to 360" being allowed is a decision someone
// can find, not an accident.
TEST_F(UserDefaults, preset_plate_full_360_uniform_retune_is_stored_verbatim) {
  const auto dir = FreshOverlayDir("preset_plate_uniform_360");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json doc = json::object();
  doc["presets"]["axis"]["plate"]["zenith_type"] = "uniform";
  doc["presets"]["axis"]["plate"]["zenith_std"] = 360.0f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
  gui::MakeNewDocumentState(dir);

  const auto& plate = gui::AxisPresetEntryFor(gui::AxisPreset::kPlate);
  const auto type = gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith);
  ASSERT_TRUE(type.has_value());
  EXPECT_EQ(static_cast<int>(*type), static_cast<int>(gui::AxisDistType::kUniform));
  EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith),
            std::optional<float>(360.0f));

  const gui::AxisDist zenith = gui::EffectiveAxisPresetZenith(plate);
  EXPECT_EQ(static_cast<int>(zenith.type), static_cast<int>(gui::AxisDistType::kUniform));
  EXPECT_TRUE(gui::axis_preset_detail::IsFullUniform360(zenith));
  EXPECT_EQ(static_cast<int>(gui::ClassifyAxisPreset(zenith, plate.azimuth, plate.roll)),
            static_cast<int>(gui::AxisPreset::kRandom));
  // The drift is reportable by the one predicate the badge surfaces call.
  EXPECT_TRUE(gui::AxisLabelOutOfDomain(gui::AxisPreset::kPlate, zenith, plate.azimuth, plate.roll));
  // And an ordinary retune files no downgrade: zero notices.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
}

// Mirror of preset_override_round_trips_across_a_reload_and_reverting_one_is_surgical for the type
// face: a stored type survives a reload off disk, and restoring it is surgical — its own std, the
// other preset and the GuiState half of the file all stay.
TEST_F(UserDefaults, preset_zenith_type_override_round_trips_across_a_reload_and_restore_is_surgical) {
  const auto dir = FreshOverlayDir("preset_type_lifecycle");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json seed;
  seed["bg_alpha"] = 0.42f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, seed));

  // Stage through the production owners of the document shape: Column carries both faces, Plate
  // only a type.
  {
    json doc = ReadOverlayDoc(dir);
    gui::WriteAxisPresetStdToDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith, 0.3f);
    gui::WriteAxisPresetTypeToDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith, gui::AxisDistType::kLaplacian);
    gui::WriteAxisPresetTypeToDoc(doc, gui::AxisPreset::kPlate, gui::AxisSlot::kZenith, gui::AxisDistType::kUniform);
    EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
  }

  gui::MakeNewDocumentState(dir);
  const auto& column = gui::AxisPresetEntryFor(gui::AxisPreset::kColumn);
  {
    const auto loaded = gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(static_cast<int>(*loaded), static_cast<int>(gui::AxisDistType::kLaplacian));
    const gui::AxisDist effective = gui::EffectiveAxisPresetZenith(column);
    EXPECT_EQ(static_cast<int>(effective.type), static_cast<int>(gui::AxisDistType::kLaplacian));
    EXPECT_EQ(effective.std, 0.3f);  // both faces compose into the one distribution
  }

  // Drop the cache the way a restart would; the value has to come back off the disk.
  gui::ResetUserAxisPresetOverrides();
  EXPECT_TRUE(!gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
  gui::MakeNewDocumentState(dir);
  ASSERT_TRUE(gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());

  // Restore Column's TYPE only, disk first then memory, as the panel's Restore + Save do. The
  // cache side is the wholesale slot adopt rebuilt from the document, so the std face the node
  // still holds is carried by the document, not by the store.
  {
    json doc = ReadOverlayDoc(dir);
    gui::EraseAxisPresetTypeFromDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));
    gui::AxisPresetOverride faces{};
    faces.axes[0].std = gui::ReadAxisPresetStdFromDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    faces.axes[0].mean = gui::ReadAxisPresetMeanFromDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    faces.axes[0].type = gui::ReadAxisPresetTypeFromDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    gui::AdoptAxisPresetFacesInMemory(gui::AxisPreset::kColumn, faces);
  }
  EXPECT_TRUE(!gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kColumn, gui::AxisSlot::kZenith).has_value());
  {
    const gui::AxisDist restored = gui::EffectiveAxisPresetZenith(column);
    EXPECT_EQ(static_cast<int>(restored.type), static_cast<int>(column.zenith.type));
    EXPECT_EQ(restored.std, 0.3f);  // the std face was not taken along
  }
  const json doc = ReadOverlayDoc(dir);
  EXPECT_TRUE(!ReadPresetTypeSpelling(doc, "column").has_value());
  EXPECT_EQ(ReadPresetStd(doc, "column"), std::optional<float>(0.3f));
  EXPECT_EQ(ReadPresetTypeSpelling(doc, "plate"), std::optional<std::string>("uniform"));
  EXPECT_EQ(doc.value("bg_alpha", 0.0f), 0.42f);
  EXPECT_EQ(static_cast<int>(*gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith)),
            static_cast<int>(gui::AxisDistType::kUniform));

  // The wholesale adopt REPLACES the whole slot — there is no per-face carry-over inside the
  // store. The carrier of the other faces is the document (CommitCopy and the helpers above read
  // it back and adopt wholesale), which is why a face-only edit that skipped the document would
  // drop its siblings: the discipline lives in reading the document, not in the store.
  {
    gui::AxisPresetOverride both{};
    both.axes[0].std = 0.5f;
    both.axes[0].type = gui::AxisDistType::kUniform;
    gui::AdoptAxisPresetFacesInMemory(gui::AxisPreset::kPlate, both);
    EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith),
              std::optional<float>(0.5f));
    EXPECT_EQ(static_cast<int>(*gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith)),
              static_cast<int>(gui::AxisDistType::kUniform));

    gui::AxisPresetOverride std_only{};
    std_only.axes[0].std = 0.5f;
    gui::AdoptAxisPresetFacesInMemory(gui::AxisPreset::kPlate, std_only);
    EXPECT_EQ(gui::GetUserAxisPresetStdOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith),
              std::optional<float>(0.5f));
    EXPECT_TRUE(!gui::GetUserAxisPresetTypeOverride(gui::AxisPreset::kPlate, gui::AxisSlot::kZenith).has_value());
  }

  // Emptying the last key of the last preset prunes the skeleton, as for the std face.
  {
    json pruned_doc = ReadOverlayDoc(dir);
    gui::EraseAxisPresetStdFromDoc(pruned_doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith);
    gui::EraseAxisPresetTypeFromDoc(pruned_doc, gui::AxisPreset::kPlate, gui::AxisSlot::kZenith);
    EXPECT_TRUE(!pruned_doc.contains("presets"));
    EXPECT_EQ(pruned_doc.value("bg_alpha", 0.0f), 0.42f);
  }
}

// MOVED, not retired: "a failed write leaves the in-memory preset value alone" now lives in
// test/gui/functional/test_defaults_panel.cpp as
// defaults_panel/a_save_that_could_not_write_leaves_the_preset_cache_alone.
//
// It used to be asserted here against a disk-side revert wrapper the panel never called. The
// contract is not a property of any one function — it is the ORDER in which the panel's Save
// composes two of them (write the document, and only if that succeeded push the values into the
// process-wide cache), so the only place it can be observed is the composition itself. See the
// comment on that case for why it is driven through the real Save button.

// AC4's successor — an ordinary out-of-domain retune must be QUIET at load. The clamp notice this
// test used to assert is gone with the clamp: since the axis label went sticky, "Column at std 25"
// is a value the user chose, and a startup dialog telling them it was adjusted would be describing
// an adjustment that no longer happens. Pinned in the same both-directions sweep, because the
// opposite failure — a notice that fires on every New with a retuned library — would train the
// user to dismiss the dialog unread, which is the same as not having one.
TEST_F(UserDefaults, AnOrdinaryRetuneIsQuietAtLoad) {
  struct QuietCase {
    const char* name;
    const char* preset_key;
    float stored;
  };
  const QuietCase kCases[] = {
    { "above Column's upper bound", "column", 25.0f },
    // The mirror direction: Lowitz with a narrow zenith, outside its usual > 15.
    { "below Lowitz's lower bound", "lowitz", 5.0f },
  };

  for (const QuietCase& c : kCases) {
    ResetUserDefaultsChannels();
    gui::ClearLoadNotice();
    json doc;
    doc["presets"]["axis"][c.preset_key]["zenith_std"] = c.stored;
    const auto dir = DirWith("retune_quiet", doc);
    ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

    gui::DoNew();

    EXPECT_TRUE(gui::PeekLoadNotice().empty())
        << c.name << ": an ordinary retune surfaced a load warning: \"" << gui::PeekLoadNotice() << "\"";
    EXPECT_EQ(gui::GetUserAxisPresetStdOverride(
                  c.preset_key == std::string("column") ? gui::AxisPreset::kColumn : gui::AxisPreset::kLowitz,
                  gui::AxisSlot::kZenith),
              std::optional<float>(c.stored))
        << c.name;
    gui::ClearLoadNotice();
  }

  // The quiet halves this test always held: a clean override file, and a first run with no file at
  // all, must produce NO popup.
  json clean;
  clean["presets"]["axis"]["column"]["zenith_std"] = 0.3f;  // inside the domain
  clean["bg_alpha"] = 0.42f;
  for (const auto& quiet_dir : { DirWith("clamp_quiet", clean), FreshOverlayDir("clamp_quiet_empty") }) {
    ResetUserDefaultsChannels();
    gui::ClearLoadNotice();
    ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, quiet_dir);
    gui::DoNew();
    EXPECT_TRUE(gui::PeekLoadNotice().empty()) << quiet_dir;
  }
}

// The JSON-import path reads the override file too, but DeserializeFromJson opens with
// `state = GuiState{}` — so nothing of the personal defaults survives it. Reporting a
// degradation there would describe a document the user is not getting; leaving the counters
// filled would misattribute them to the NEXT New. Draining is the only correct handling, and
// this pins it: the import must leave the channel empty.
TEST_F(UserDefaults, json_import_does_not_leak_downgrades_into_the_next_new) {
  gui::ClearLoadNotice();
  const auto dir = FreshOverlayDir("import_leak");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);

  json doc;
  doc["presets"]["axis"]["column"]["zenith_std"] = 25.0f;
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  // A minimal but valid CLI config, so DoOpen takes the import branch to completion.
  const std::filesystem::path config = dir / "imported.json";
  {
    std::ofstream out(config, std::ios::trunc);
    out << R"({"sun": {"altitude": 25.0}})";
  }
  gui::DoOpen(config);
  // Whatever the import path read is gone, reported or not.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
  EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty());

  // The decisive part: the NEXT New reports its own load, and the file is clean by then. HOW the
  // file gets cleaned is not the subject here, so it is emptied directly rather than through a
  // preset-shaped edit.
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, json::object()));
  gui::ClearLoadNotice();
  gui::DoNew();
  EXPECT_TRUE(gui::PeekLoadNotice().empty());
}

// ================================================================================
// bg_path as a personal default
// ================================================================================
TEST_F(UserDefaults, bg_path_default_degrades_when_missing) {
  const auto dir = FreshOverlayDir("bg");

  json doc;
  doc["bg_path"] = (dir / "no_such_background.png").string();
  doc["bg_show"] = true;
  doc["aspect_ratio"] = "match_background";
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  gui::GuiState state = gui::MakeNewDocumentState(dir);
  EXPECT_TRUE(!state.bg_path.empty());  // the default did land in the state...
  EXPECT_EQ(state.bg_show, true);       // ...and asked for the background to be shown
  EXPECT_EQ(static_cast<int>(state.aspect_preset), static_cast<int>(gui::AspectPreset::kMatchBg));

  // ...but the file is gone. The New path must degrade rather than throw or hang: this runs
  // during startup, where a personal default pointing at a since-deleted image would
  // otherwise be able to stop the app from opening.
  gui::LoadBackgroundWithDegrade(state);
  EXPECT_EQ(state.bg_show, false);
  EXPECT_EQ(static_cast<int>(state.aspect_preset), static_cast<int>(gui::AspectPreset::kFree));

  // An empty bg_path is a plain no-op — the overwhelmingly common case must not be made to
  // pay for the degrade path (and must not clobber an unrelated aspect preset).
  gui::GuiState empty{};
  empty.bg_show = true;
  empty.aspect_preset = gui::AspectPreset::kMatchBg;
  gui::LoadBackgroundWithDegrade(empty);
  EXPECT_EQ(empty.bg_show, true);
  EXPECT_EQ(static_cast<int>(empty.aspect_preset), static_cast<int>(gui::AspectPreset::kMatchBg));
}

// Structural gate: the degrade step must be wired into every path that can land a non-empty
// bg_path. Calling the helper directly (above) proves it works; this proves it is reached.
// Same technique as the reset-primitive single-owner gate, which now lives in
// test/composition-correctness/gui/test_document_switch_chain.cpp as
// DocumentSwitchChain.TheResetPrimitivesHaveExactlyOneCallSite.
TEST_F(UserDefaults, bg_degrade_is_wired_into_every_document_path) {
  std::ifstream in(LUMICE_GUI_APP_CPP_PATH);
  EXPECT_TRUE(in.is_open());
  const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT_TRUE(!src.empty());

  int calls = 0;
  size_t pos = 0;
  const std::string needle = "LoadBackgroundWithDegrade(g_state);";
  while ((pos = src.find(needle, pos)) != std::string::npos) {
    ++calls;
    pos += needle.size();
  }
  // Three document-entry paths: DoOpen(.lmc), DoOpen(.json import), DoNew.
  EXPECT_EQ(calls, 3);

  // And the old inline copy must be gone — LoadAndUploadBgImage should now only be reached
  // from the shared helper and from the explicit "Load Background..." command.
  int raw_loads = 0;
  pos = 0;
  const std::string raw = "LoadAndUploadBgImage(";
  while ((pos = src.find(raw, pos)) != std::string::npos) {
    ++raw_loads;
    pos += raw.size();
  }
  EXPECT_EQ(raw_loads, 3);  // 1 definition + LoadBackgroundWithDegrade + DoLoadBackground
}

// ================================================================================
// The override file's own provenance stamp (`defaults_schema_version`)
// ================================================================================
// Prefix these `schema_version_` rather than continuing the `ac2_`/`ac3_` numbering above: those
// belong to an older effort's own acceptance list, and reusing the numerals would read as the
// same list continuing.
//
// The stamp RECORDS which generation of the key space wrote a file. It never gates: no branch
// below rejects, discards or downgrades anything on account of it. The cases are grouped around
// that claim — every one that reports something also asserts the rest of the document still
// arrived.

// The stamp comes from the write owner, so no writer has to know it exists and none can opt out.
// The non-object half guards the deliberate "write a malformed file" staging other cases in this
// suite rely on: stamping that would make it well-formed and quietly retire them.
TEST_F(UserDefaults, schema_version_write_owner_stamps_every_document) {
  const auto dir = FreshOverlayDir("stamp_write_owner");

  ASSERT_TRUE(gui::WriteUserDefaultsFile(dir, json{ { "bg_alpha", 0.25f } }));
  const json stamped = ReadOverlayDoc(dir);
  ASSERT_TRUE(stamped.contains(gui::kUserDefaultsOverlaySchemaVersionKey))
      << "a document written through the owner reached disk without a stamp";
  EXPECT_EQ(stamped[gui::kUserDefaultsOverlaySchemaVersionKey].get<int>(), gui::kUserDefaultsOverlaySchemaVersion);
  EXPECT_EQ(stamped["bg_alpha"].get<float>(), 0.25f) << "stamping must not disturb what the caller wrote";

  // A caller-supplied stamp is overwritten, not honored: "which build wrote this file" is not a
  // value any caller gets to choose. (A test that needs a file claiming otherwise writes it raw.)
  ASSERT_TRUE(gui::WriteUserDefaultsFile(dir, json{ { gui::kUserDefaultsOverlaySchemaVersionKey, 4242 } }));
  EXPECT_EQ(ReadOverlayDoc(dir)[gui::kUserDefaultsOverlaySchemaVersionKey].get<int>(),
            gui::kUserDefaultsOverlaySchemaVersion);

  ASSERT_TRUE(gui::WriteUserDefaultsFile(dir, json::array({ 1, 2, 3 })));
  std::ifstream in(dir / gui::kUserDefaultsFileName);
  const json non_object = json::parse(in);
  EXPECT_TRUE(non_object.is_array()) << "a non-object document must land exactly as handed over";
}

// AC3 — the merged document handed to the deserializer always carries THIS build's
// kGuiStateSchemaVersion, whatever the file on disk said.
//
// Asserted on the merged JSON rather than on the resulting GuiState because there is no assertion
// available on the GuiState: DeserializeGuiStateJson does not read `schema_version` at all, so a
// polluted value produces no observable difference downstream and an end-to-end check stays green
// with the protection deleted. That is the whole reason BuildMergedOverlayDocument is reachable
// from here.
//
// `null` gets its own row because merge_patch treats it as "delete this key", so the failure it
// would cause is an ABSENT `schema_version`, not a wrong one — a different defect from the same
// unprotected line.
TEST_F(UserDefaults, schema_version_stale_root_key_is_stripped_before_deserialize) {
  const json kPolluted[] = {
    json{ { "schema_version", 1 }, { "bg_alpha", 0.5f } },        // an older build's value
    json{ { "schema_version", 999 }, { "bg_alpha", 0.5f } },      // a value from the future
    json{ { "schema_version", nullptr }, { "bg_alpha", 0.5f } },  // merge_patch would DELETE the key
    json{ { "bg_alpha", 0.5f } },                                 // the ordinary file: nothing to repair
  };

  for (const json& doc : kPolluted) {
    const json merged = gui::detail::BuildMergedOverlayDocument(doc);
    // Non-fatal + `continue` rather than ASSERT: this loop's rows are independent defects, and a
    // fatal report on the first would hide whether the others also regressed.
    if (!merged.contains("schema_version")) {
      ADD_FAILURE() << "the merged document lost `schema_version` entirely: " << doc.dump();
      continue;
    }
    EXPECT_EQ(merged["schema_version"].get<int>(), gui::kGuiStateSchemaVersion) << doc.dump();
    EXPECT_EQ(merged["bg_alpha"].get<float>(), 0.5f)
        << "repairing the version must not cost the overlay its actual content: " << doc.dump();
  }
}

// AC4 — every file written before the stamp existed. Silent, and specifically NOT counted as a
// degradation: otherwise every existing user collects a warning the first time they upgrade, for
// a file that is in no way wrong.
TEST_F(UserDefaults, schema_version_missing_key_is_silent) {
  const auto dir = FreshOverlayDir("stamp_missing");
  WriteRawOverlay(dir, R"({"bg_alpha": 0.4})");

  const gui::GuiState state = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(state.bg_alpha, 0.4f) << "an unstamped file is an ordinary file and must load in full";
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
  EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty());
}

// AC5 — a file from a newer build is REPORTED and then applied in full. Both halves are the point:
// the notice alone would be satisfied by an implementation that also discarded the document, and
// discarding it is exactly what this design refuses to do (an overlay is a bag of independent
// hints, so dropping all of them over one key from the future is worse than ignoring that key).
TEST_F(UserDefaults, schema_version_newer_than_build_reports_but_still_applies_other_keys) {
  const auto dir = FreshOverlayDir("stamp_newer");
  WriteRawOverlay(dir, R"({"defaults_schema_version": 9999, "bg_alpha": 0.77, "aspect_portrait": true})");

  const gui::GuiState state = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 1) << "a file from the future must say so exactly once";
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeNotices().size(), static_cast<size_t>(1))
      << "and the user must be able to read WHICH degradation it was, not just that there was one";
  EXPECT_EQ(state.bg_alpha, 0.77f) << "the notice must not have cost the overlay its content";
  EXPECT_TRUE(state.aspect_portrait);
}

// AC6 — a stamp that cannot mean anything is treated as no stamp, noticed, and costs the file
// nothing. The legal domain is positive integers: a negative or fractional generation counter has
// no reading, and 0 was never written by any build (the counter starts at 1).
//
// `1e9` is spelled as a JSON float on purpose — it is a perfectly plausible hand-edit that is
// numerically enormous AND fractionally typed, so an implementation testing only `is_number()`
// would take it as a version from the future and report the wrong thing.
TEST_F(UserDefaults, schema_version_malformed_shape_is_ignored_and_reported) {
  struct MalformedCase {
    const char* name;
    const char* raw;
  };
  const MalformedCase kCases[] = {
    { "a string", R"({"defaults_schema_version": "1", "bg_alpha": 0.31})" },
    { "a negative integer", R"({"defaults_schema_version": -1, "bg_alpha": 0.31})" },
    { "zero", R"({"defaults_schema_version": 0, "bg_alpha": 0.31})" },
    { "a fraction", R"({"defaults_schema_version": 1.5, "bg_alpha": 0.31})" },
    { "a large float", R"({"defaults_schema_version": 1e9, "bg_alpha": 0.31})" },
    { "null", R"({"defaults_schema_version": null, "bg_alpha": 0.31})" },
    { "an object", R"({"defaults_schema_version": {"v": 1}, "bg_alpha": 0.31})" },
  };

  for (const MalformedCase& c : kCases) {
    ResetUserDefaultsChannels();
    const auto dir = FreshOverlayDir("stamp_malformed");
    WriteRawOverlay(dir, c.raw);

    const gui::GuiState state = gui::MakeNewDocumentState(dir);
    EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 1) << c.name;
    EXPECT_EQ(gui::TakeUserDefaultsDowngradeNotices().size(), static_cast<size_t>(1)) << c.name;
    EXPECT_EQ(state.bg_alpha, 0.31f) << "a stamp nobody can read must not cost the file its keys: " << c.name;
  }
}

// A malformed stamp with NOTHING beside it. The two predicates disagree about this document on
// purpose — IsOverlayDocEffectivelyEmpty keys off the NAME (so this is "empty" and the merge is
// skipped), while the stamp check keys off the VALUE (so this is a false claim worth reporting) —
// and the notice only survives because the classification runs BEFORE the early return. Swap the
// two lines and this is the only case that notices.
TEST_F(UserDefaults, schema_version_malformed_stamp_alone_is_still_reported) {
  const auto dir = FreshOverlayDir("stamp_malformed_alone");
  WriteRawOverlay(dir, R"({"defaults_schema_version": "nonsense"})");

  const gui::GuiState state = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 1)
      << "nothing was left to apply, but the file still says something untrue about itself";
  EXPECT_TRUE(SerializesIdentically(state, gui::MakeNewDocumentState(FreshOverlayDir("stamp_alone_factory"))));
}

// code-review round 1's Major: nlohmann::json's `dump()` throws (type_error 316) on a string
// holding a raw invalid UTF-8 byte sequence, and the malformed-shape branch calls `dump()` to
// render the stamp into its notice text. That call used to run before ApplyUserDefaultsOverlay's
// own try/catch, so — for a document whose stamp value carries that kind of poison — the
// exception would escape uncaught and abort loading the ENTIRE overlay, turning "an odd version
// stamp" into a hard crash on GUI startup / New / Open, exactly what B3/AC5/AC6 rule out.
//
// This is NOT reachable through a file on disk: nlohmann::json::parse() validates UTF-8 strictly
// by default and already rejects malformed byte sequences (including an unpaired UTF-16 surrogate
// escape like `\ud800`) at parse time, and that rejection is caught by ReadOverlayJsonIfPresent's
// existing try/catch — so a hand-edited file with such a stamp never reaches this code at all
// (verified: json::parse(R"({"v":"\ud800"})") throws parse_error.101 in this build's nlohmann_json
// version). The poison value can only appear via an in-memory nlohmann::json constructed directly
// from a raw std::string, which bypasses parse()'s validation — dump() re-validates independently
// and is where it actually throws. Exercised here by calling ApplyUserDefaultsOverlay directly
// with such a document, skipping the disk round trip that would otherwise mask the scenario.
//
// The poisoned value is reported, not stripped, so it survives into BuildMergedOverlayDocument's
// own merge_patch/dump() further down — the pre-existing try/catch there (not new in this fix)
// catches that second throw and discards the whole overlay, same as any other field-level type
// error. So the outcome here is coarser than an ordinary malformed stamp (which never poisons
// that later dump()): two notices instead of one, and bg_alpha falls back to the factory value
// instead of surviving. What this test actually pins is narrower and is exactly what the review
// asked for — no uncaught exception, i.e. loading never aborts outright.
TEST_F(UserDefaults, schema_version_unprintable_stamp_does_not_throw) {
  ResetUserDefaultsChannels();
  json doc;
  doc["defaults_schema_version"] = std::string("\xC0\x80");  // invalid UTF-8 (overlong encoding)
  doc["bg_alpha"] = 0.42f;

  gui::GuiState state{};
  EXPECT_NO_THROW(gui::ApplyUserDefaultsOverlay(state, doc));
  EXPECT_GE(gui::TakeUserDefaultsDowngradeCount(), 1)
      << "a stamp nobody can read must still be reported, not silently swallowed";
  EXPECT_EQ(state.bg_alpha, gui::GuiState{}.bg_alpha)
      << "the poisoned value survives into the later merge/dump step and takes the whole overlay "
         "down with it (pre-existing fallback: factory defaults) — this test only pins that "
         "nothing throws uncaught, see the comment above";
}

// AC7 — the stamp must not answer "does this user have personal defaults?".
//
// Before the stamp, a user who reverted every default was left with `{}`. Now they are left with a
// file holding exactly one key they never set and cannot see, and any emptiness test that counted
// it would flip its answer on that alone.
TEST_F(UserDefaults, schema_version_stamp_only_document_is_effectively_empty) {
  const auto dir = FreshOverlayDir("stamp_only");
  WriteRawOverlay(dir, R"({"defaults_schema_version": 1})");
  const gui::GuiState stamped_only = gui::MakeNewDocumentState(dir);
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0) << "a well-formed stamp of this build's own is not news";

  const gui::GuiState truly_empty = gui::MakeNewDocumentState(FreshOverlayDir("stamp_only_empty"));
  EXPECT_TRUE(SerializesIdentically(stamped_only, truly_empty))
      << "a document carrying only the stamp must produce the same state as one carrying nothing";
}

// The exposure mode as a personal default, which is the one field where "personal default" and
// "the document decides" pull hardest against each other.
//
// Absolute mode is a working preference: someone comparing scenes wants every NEW document to
// start on the absolute scale, and having to flip the combo each time is the friction the
// defaults namespace exists to remove. But it is also a field that changes what a picture LOOKS
// like, so the reverse direction has to hold just as firmly — a .lmc that predates the key, or
// one written by someone who works in relative, must open the way its author saw it and not get
// silently re-exposed by the reader's preference. That is invariant I1 again, on a field where
// violating it would be visible as a wrong-looking image rather than as an error.
TEST_F(UserDefaults, the_exposure_mode_is_adoptable_as_a_personal_default_without_reaching_opened_files) {
  const auto dir = FreshOverlayDir("ev_mode");

  // Factory is relative — the premise the rest of the case rests on, asserted rather than assumed.
  EXPECT_EQ(gui::RenderConfig{}.ev_mode, 0);

  json doc;
  doc["renderer"]["ev_mode"] = "absolute";
  EXPECT_TRUE(gui::WriteUserDefaultsFile(dir, doc));

  // Forward: a new document starts in absolute.
  EXPECT_EQ(gui::MakeNewDocumentState(dir).renderer.ev_mode, 1);

  // Reverse: a document that never mentions the key opens relative, NOT absolute. The personal
  // default must not reach it.
  json lmc_doc = json::parse(gui::SerializeGuiStateJson(gui::InitDefaultState()));
  lmc_doc["renderer"].erase("ev_mode");
  gui::GuiState opened;
  opened.renderer.ev_mode = 1;  // seed non-default so a no-op read cannot pass
  EXPECT_TRUE(gui::DeserializeGuiStateJson(lmc_doc.dump(), opened));
  EXPECT_EQ(opened.renderer.ev_mode, 0);

  // And a document that states relative explicitly stays relative, with the same default in place.
  lmc_doc["renderer"]["ev_mode"] = "relative";
  gui::GuiState explicit_relative;
  explicit_relative.renderer.ev_mode = 1;
  EXPECT_TRUE(gui::DeserializeGuiStateJson(lmc_doc.dump(), explicit_relative));
  EXPECT_EQ(explicit_relative.renderer.ev_mode, 0);
}

// ================================================================================
// presets.wedge — the user's saved wedge-angle shortcuts (523.5)
// ================================================================================

// AC1 + AC4 + AC8 in one round trip.
//
// AC4 is what the field-by-field comparison is FOR, and why it is not written as "the angle comes
// back the same": the stored form is the identity the user picked, and a test that read it back as
// degrees would keep passing on the day someone "simplified" the store into holding degrees, which
// is exactly the change this feature exists to refuse.
TEST_F(UserDefaults, wedge_presets_round_trip_as_indices_and_leave_the_schema_stamp_alone) {
  json doc = json::object();
  doc["bg_alpha"] = 0.42f;
  doc[gui::kUserDefaultsOverlaySchemaVersionKey] = gui::kUserDefaultsOverlaySchemaVersion;
  gui::WriteAxisPresetStdToDoc(doc, gui::AxisPreset::kColumn, gui::AxisSlot::kZenith, 0.3f);

  const std::vector<gui::WedgeMillerTriple> saved = { { 2, 0, 1 }, { 1, 0, 3 } };
  gui::WriteWedgePresetsToDoc(doc, saved);

  const std::vector<gui::WedgeMillerTriple> read_back = gui::ReadWedgePresetsFromDoc(doc);
  ASSERT_EQ(read_back.size(), saved.size());
  for (size_t i = 0; i < saved.size(); ++i) {
    SCOPED_TRACE(testing::Message() << "entry " << i);
    EXPECT_EQ(read_back[i].h, saved[i].h);
    EXPECT_EQ(read_back[i].k, saved[i].k);
    EXPECT_EQ(read_back[i].l, saved[i].l);
  }

  // AC8 — a new subtree is a key-existence change, so the overlay's counter does not move. The two
  // counters in this codebase are deliberately unaligned (see kUserDefaultsOverlaySchemaVersionKey);
  // this asserts the one this feature touches, mechanically, rather than leaving it to review.
  EXPECT_EQ(doc.value(gui::kUserDefaultsOverlaySchemaVersionKey, -1), gui::kUserDefaultsOverlaySchemaVersion);

  // Surgical: the GuiState half and the sibling preset namespace survive the write by construction.
  EXPECT_EQ(doc.value("bg_alpha", 0.0f), 0.42f);
  const auto axis_survivor = ReadPresetStd(doc, "column");
  ASSERT_TRUE(axis_survivor.has_value());
  EXPECT_EQ(*axis_survivor, 0.3f);

  // ...and so do they across the erase, which also prunes the parent it empties rather than
  // leaving a `"presets": {"wedge": []}` skeleton.
  gui::EraseWedgePresetsFromDoc(doc);
  EXPECT_TRUE(gui::ReadWedgePresetsFromDoc(doc).empty());
  EXPECT_TRUE(doc.contains("presets"));
  EXPECT_TRUE(!doc["presets"].contains("wedge"));
  EXPECT_EQ(doc.value("bg_alpha", 0.0f), 0.42f);
  EXPECT_TRUE(ReadPresetStd(doc, "column").has_value());
  EXPECT_EQ(doc.value(gui::kUserDefaultsOverlaySchemaVersionKey, -1), gui::kUserDefaultsOverlaySchemaVersion);
}

// Writing an empty list is the ABSENCE of the key, not `[]` under it — and it prunes `presets`
// itself once nothing else lives there. Same rule the axis eraser follows, asserted separately
// because it is the writer's own path, not the eraser's.
TEST_F(UserDefaults, writing_an_empty_wedge_list_erases_the_key_and_prunes_the_parent) {
  json doc = json::object();
  gui::WriteWedgePresetsToDoc(doc, { { 2, 0, 1 } });
  ASSERT_TRUE(doc.contains("presets"));
  ASSERT_TRUE(doc["presets"].contains("wedge"));

  gui::WriteWedgePresetsToDoc(doc, {});
  EXPECT_TRUE(!doc.contains("presets"));
}

// The raw reader validates SHAPE and nothing else, and says so by surviving every malformed row a
// hand-edit can produce. It must NOT judge whether a triple converts: the defaults panel calls it
// on every frame it paints the list, so a verdict here would be recomputed sixty times a second and
// (if it filed a notice) would bury the notice channel.
TEST_F(UserDefaults, raw_wedge_reader_keeps_unbuildable_rows_and_drops_only_malformed_ones) {
  const json doc = json::parse(R"({
    "presets": {
      "wedge": [
        {"h": 1, "k": 1, "l": 1},
        {"h": 2, "k": 0},
        {"h": 1, "k": 0, "l": "3"},
        {"h": 1.5, "k": 0, "l": 1},
        "not an object",
        {"h": 2, "k": 0, "l": 1}
      ]
    }
  })");

  const std::vector<gui::WedgeMillerTriple> rows = gui::ReadWedgePresetsFromDoc(doc);
  // {1,1,1} survives although the owner refuses it: it IS in the file, and the panel has to be able
  // to show the user the row it is asking them to delete.
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_EQ(rows[0].h, 1);
  EXPECT_EQ(rows[0].k, 1);
  EXPECT_EQ(rows[0].l, 1);
  EXPECT_EQ(rows[1].h, 2);
  EXPECT_EQ(rows[1].l, 1);

  // Nothing was reported: judging is the load path's job, and this reader has no channel of its own.
  EXPECT_EQ(gui::TakeUserDefaultsDowngradeCount(), 0);
  EXPECT_TRUE(gui::TakeUserDefaultsDowngradeNotices().empty());
}

// A non-object root must be normalized rather than written back to disk unchanged, the same
// guarantee the axis writer owes its callers.
TEST_F(UserDefaults, wedge_writer_normalizes_a_malformed_root) {
  json doc = json::array();
  gui::WriteWedgePresetsToDoc(doc, { { 2, 0, 1 } });
  ASSERT_TRUE(doc.is_object());
  EXPECT_EQ(gui::ReadWedgePresetsFromDoc(doc).size(), 1u);

  json other = json::array();
  gui::EraseWedgePresetsFromDoc(other);
  EXPECT_TRUE(other.is_object());
}

// The LOAD path is where judging belongs, and where a drop must leave a trace: at load time the
// user is not looking at the panel, so a silently shortened list is indistinguishable from the file
// never having held those rows.
TEST_F(UserDefaults, loading_drops_unbuildable_and_duplicate_wedge_presets_and_says_so) {
  const auto dir = FreshOverlayDir("wedge_load_filter");
  ScopedUserConfigSource guard(gui::UserConfigSource::kExplicitDir, dir);
  WriteRawOverlay(dir, R"({
    "presets": {
      "wedge": [
        {"h": 2, "k": 0, "l": 1},
        {"h": 1, "k": 1, "l": 1},
        {"h": 2, "k": 0, "l": 1},
        {"h": 0, "k": 0, "l": 1}
      ]
    }
  })");

  gui::MakeNewDocumentState(dir);

  const std::vector<gui::WedgeMillerTriple>& live = gui::GetUserWedgePresets();
  ASSERT_EQ(live.size(), 1u);
  EXPECT_EQ(live[0].h, 2);
  EXPECT_EQ(live[0].k, 0);
  EXPECT_EQ(live[0].l, 1);

  // One notice per dropped row: the k != 0 face, the repeat, and the h == 0 "no cone" row.
  const std::vector<std::string> notices = gui::TakeUserDefaultsDowngradeNotices();
  EXPECT_EQ(notices.size(), 3u);
  int mentioning_wedge = 0;
  for (const std::string& notice : notices) {
    if (notice.find("wedge preset") != std::string::npos) {
      ++mentioning_wedge;
    }
  }
  EXPECT_EQ(mentioning_wedge, 3);
}

// D8's shape, for the second namespace-2 member: the assignment in MakeNewDocumentState() is
// UNCONDITIONAL, so a directory that becomes unavailable mid-process cannot leave a previous call's
// list live. Gating it behind `if (dir)` is the exact defect this scrum's predecessor fixed twice
// on the axis half.
TEST_F(UserDefaults, wedge_presets_do_not_leak_across_calls) {
  const auto dir = FreshOverlayDir("wedge_no_leak");
  WriteRawOverlay(dir, R"({"presets": {"wedge": [{"h": 2, "k": 0, "l": 1}]}})");

  gui::MakeNewDocumentState(dir);
  ASSERT_EQ(gui::GetUserWedgePresets().size(), 1u);

  // The no-directory path production takes when GetUserConfigDir() reports nothing.
  {
    ScopedNoUserConfigDirEnv no_config_dir;
    ScopedUserConfigSource guard(gui::UserConfigSource::kAutoDetect);
    gui::MakeNewDocumentState(std::nullopt);
  }
  EXPECT_TRUE(gui::GetUserWedgePresets().empty());
}
