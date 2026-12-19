// The field-tier reconciler, as a truth table over one input at a time.
//
// ReconcileGuiEffects answers one question per frame: given the document as it is now and the
// document as it was committed, which of three things must happen — re-run the simulation, tear the
// display down first, re-push the display state. Every widget in the GUI writes a field and leaves
// that decision to this one function, so a field wired into the wrong lane is not a local bug: it
// is either a simulation that restarts when the user drags the camera, or a change that never takes
// effect at all.
//
// No GL, no server. The reconciler is a pure function of two structs.

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>

#include "gui/gui_state.hpp"
#include "gui/gui_state_reconcile.hpp"
#include "gui/gui_state_tiers.hpp"
#include "gui/panels.hpp"  // DuplicateEntryBelow

namespace gui = lumice::gui;

namespace {

using gui::ApplyGuiEffects;
using gui::FieldTier;
using gui::GuiEffects;
using gui::GuiState;
using gui::ReconcileGuiEffects;

// A state whose two baselines both match it, so a bare reconcile is completely quiet. Each row
// below mutates exactly one thing on top of it; the quiet baseline is what makes "this row's
// mutation caused this effect" a true statement rather than a coincidence.
//
// The collections are non-empty on purpose: a vector-vs-vector comparison of two empty vectors is
// equal for reasons that have nothing to do with the fields inside them.
// Append entries to layer 0 as (crystal_id, filter_id) pairs, -1 meaning "no filter". The pools
// are grown to cover every id named, so each entry refers to a slot that exists.
gui::FilterConfig Rule() {
  gui::FilterConfig filter;
  filter.SetRaypath({ "3-5" });
  return filter;
}

void AddEntries(GuiState& s, std::initializer_list<std::pair<int, int>> entries) {
  for (const auto& [cid, fid] : entries) {
    while (static_cast<int>(s.crystals.size()) <= cid) {
      s.crystals.emplace_back();
    }
    while (fid >= 0 && static_cast<int>(s.filters.size()) <= fid) {
      s.filters.push_back(Rule());
    }
    gui::EntryCard e;
    e.crystal_id = cid;
    if (fid >= 0) {
      e.filter_id = fid;
    }
    s.layers[0].entries.push_back(e);
  }
  s.EnsureEntityIds();
}

GuiState MakeBaselineState() {
  GuiState s;
  s.crystals.emplace_back();
  s.filters.push_back(Rule());
  s.layers.emplace_back();
  s.raypath_color.emplace_back();
  s.last_committed_state = GuiState::ConfigSnapshot::From(s);
  GuiState::DisplayStateBaseline display;
  for (const auto& cls : s.raypath_color) {
    display.color_display.push_back(static_cast<const gui::ColorClassDisplayState&>(cls));
  }
  display.raypath_color_mode = s.raypath_color_mode;
  s.last_pushed_display_state = std::move(display);
  return s;
}

struct Row {
  const char* what_changed;
  // The kFieldTierTable entry this row's mutation belongs to. The structural table is read twice:
  // once as a truth table over effects, and once as the set of fields the reconciler is claimed to
  // diff. Two rows may name the same field (a struct with a structural half and a display half),
  // which is why the second reading collects a set.
  const char* registry_field;
  void (*mutate)(GuiState&);
  bool resim;
  bool hard_reset;
  bool display_push;
};

// Structural fields: the simulation itself would produce different rays, so it has to run again.
// `filters` and the structural half of `raypath_color` additionally need the display torn down
// first, because what is already on screen was accumulated under the old filter and cannot be
// carried forward.
const Row kStructuralRows[] = {
  { "crystals", "crystals", [](GuiState& s) { s.crystals.emplace_back(); }, true, false, false },
  { "layers", "layers", [](GuiState& s) { s.layers.emplace_back(); }, true, false, false },
  { "sun", "sun", [](GuiState& s) { s.sun.altitude += 1.0f; }, true, false, false },
  { "source switch", "use_lamp", [](GuiState& s) { s.use_lamp = true; }, true, false, false },
  { "active lamp", "lamp",
    [](GuiState& s) {
      s.use_lamp = true;
      s.last_committed_state = GuiState::ConfigSnapshot::From(s);
      s.lamp.distance += 1.0f;
    },
    true, false, false },
  { "sim", "sim", [](GuiState& s) { s.sim.ray_num_millions += 1.0f; }, true, false, false },
  // The one RenderConfig field that IS structural: it changes the grid the simulation renders
  // into. Stated here so the view exclusions below cannot be over-broadened to swallow the
  // whole struct.
  { "renderer.sim_resolution_index", "renderer", [](GuiState& s) { s.renderer.sim_resolution_index += 1; }, true, false,
    false },
  { "filters", "filters", [](GuiState& s) { s.filters.push_back(Rule()); }, true, true, false },
  { "exclusive assignment", "exclusive_colors",
    [](GuiState& s) { s.exclusive_colors = R"({"assignment":"exclusive","classes":[]})"; }, true, true, false },
  { "raypath_color cardinality", "raypath_color", [](GuiState& s) { s.raypath_color.emplace_back(); }, true, true,
    false },
  { "raypath_color combine rule", "raypath_color", [](GuiState& s) { s.raypath_color[0].combine = 1; }, true, true,
    false },
};

// Display-only fields: the same rays, shown differently. Re-running would throw away a finished
// simulation to arrive at the same numbers.
const Row kDisplayRows[] = {
  { "a class colour", "raypath_color", [](GuiState& s) { s.raypath_color[0].color[0] = 0.5f; }, false, false, true },
  { "the compositing mode", "raypath_color",
    [](GuiState& s) { s.raypath_color_mode = s.raypath_color_mode == 0 ? 1 : 0; }, false, false, true },
};

// Fields that must drive nothing at all.
//
// The seven view fields are the reason this group exists. The simulation renders a fixed full-sky
// image and the preview shader reprojects it, so lens, field of view, camera angles and the
// hemisphere clip are pure client-side maths. Before that was pinned, dragging the view restarted
// the simulation — silently in infinite-rays mode, and as a "configuration changed" banner in
// finite mode, over a change the user could not have meant as a configuration edit.
//
// Exposure is here for the same reason and is worth stating separately: it is the field a user is
// most likely to be dragging when a long run is nearly finished.
const Row kInertRows[] = {
  { "inactive lamp", "lamp", [](GuiState& s) { s.lamp.distance += 1.0f; }, false, false, false },
  { "renderer.lens_type", "renderer", [](GuiState& s) { s.renderer.lens_type = 1; }, false, false, false },
  { "renderer.fov", "renderer", [](GuiState& s) { s.renderer.fov = 45.0f; }, false, false, false },
  { "renderer.elevation", "renderer", [](GuiState& s) { s.renderer.elevation = 15.0f; }, false, false, false },
  { "renderer.azimuth", "renderer", [](GuiState& s) { s.renderer.azimuth = 30.0f; }, false, false, false },
  { "renderer.roll", "renderer", [](GuiState& s) { s.renderer.roll = 10.0f; }, false, false, false },
  { "renderer.visible", "renderer", [](GuiState& s) { s.renderer.visible = 0; }, false, false, false },
  { "renderer.front", "renderer", [](GuiState& s) { s.renderer.front = !s.renderer.front; }, false, false, false },
  { "renderer.exposure_offset", "renderer", [](GuiState& s) { s.renderer.exposure_offset = 2.0f; }, false, false,
    false },
  // Not a view field: the background colour is a real configuration value that Revert must undo.
  // It is here because editing it must not re-run a finished simulation — the rays are the same,
  // only what shows behind them changes. It stays out of the resim projection while remaining in
  // the Revert baseline through its own ConfigSnapshot slot (gui_state.hpp).
  { "renderer.background", "renderer", [](GuiState& s) { s.renderer.background[0] = 0.7f; }, false, false, false },
  // Same argument as exposure_offset above, one level up: ev_mode picks WHICH anchor the
  // client-side conversion divides by, and both anchors are computed from a snapshot the run has
  // already produced. Flipping it re-lights the picture on the next frame. A finished run that
  // went kModified over it would be offering to re-simulate its way to the same rays.
  { "renderer.ev_mode", "renderer", [](GuiState& s) { s.renderer.ev_mode = 1; }, false, false, false },
  // The print mode's two fields, one taking each of the two dispositions already on this list.
  // `tone` is the ev_mode case exactly: it picks WHICH operator converts an already-simulated
  // snapshot into pixels, so a finished run that went kModified over it would be offering to
  // re-simulate its way to the same rays. `paper` is the background case exactly: a real
  // configuration value Revert must undo (its own ConfigSnapshot slot), which nonetheless changes
  // only what shows behind the rays.
  { "renderer.tone", "renderer", [](GuiState& s) { s.renderer.tone = 1; }, false, false, false },
  { "renderer.paper", "renderer", [](GuiState& s) { s.renderer.paper[0] = 0.7f; }, false, false, false },
  // The channel-B-R display mode is the tone case again: it changes how an already-simulated
  // snapshot is SHOWN (a post-process in the preview shader), so it must drive nothing — no resim,
  // no reset, no push.
  { "renderer.display_mode", "renderer", [](GuiState& s) { s.renderer.display_mode = 1; }, false, false, false },
  // Not part of the committed snapshot at all, so it cannot participate in the diff even in
  // principle — the legacy wrapper owns it.
  { "use_gpu_backend", "use_gpu_backend", [](GuiState& s) { s.use_gpu_backend = !s.use_gpu_backend; }, false, false,
    false },
  // Same argument, and the observable consequence of its auto_diff_excluded bit: worker_count is a
  // construction-time server property outside ConfigSnapshot, so the generic reconciler has no
  // baseline to diff it against and must derive nothing from it. The server rebuild it does cause
  // is driven from DoRun, not from here.
  { "worker_count", "worker_count", [](GuiState& s) { s.worker_count = 2; }, false, false, false },
};

void CheckRows(const Row* rows, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const Row& row = rows[i];
    SCOPED_TRACE(row.what_changed);
    GuiState s = MakeBaselineState();
    if (ReconcileGuiEffects(s) != GuiEffects{}) {
      ADD_FAILURE() << row.what_changed << ": the baseline is not quiet, so this row proves nothing";
      continue;  // no clean baseline to mutate for this row; the rest still get checked
    }
    row.mutate(s);
    const GuiEffects e = ReconcileGuiEffects(s);
    EXPECT_EQ(e.need_resim, row.resim);
    EXPECT_EQ(e.need_hard_reset, row.hard_reset);
    EXPECT_EQ(e.need_display_push, row.display_push);
  }
}

}  // namespace

TEST(GuiStateReconcile, LampDiffConsumesOnlyEnabledGeometryAndActiveSpectrum) {
  GuiState state;
  state.use_lamp = true;
  state.last_committed_state = GuiState::ConfigSnapshot::From(state);
  state.sun.altitude = 61;
  state.lamp.beam_azimuth = 42;
  state.lamp.z_max = 99;
  state.lamp.custom_spectrum = { { 589, 1 } };
  EXPECT_FALSE(ReconcileGuiEffects(state).need_resim);
  state.lamp.distance += 1;
  EXPECT_TRUE(ReconcileGuiEffects(state).need_resim);
  state.last_committed_state->ApplyTo(state);
  state.lamp.beam_enabled = true;
  EXPECT_TRUE(ReconcileGuiEffects(state).need_resim);
}

TEST(GuiStateReconcile, StructuralChangesReRunTheSimulation) {
  CheckRows(kStructuralRows, std::size(kStructuralRows));
}

TEST(GuiStateReconcile, DisplayChangesArePushedWithoutReRunning) {
  CheckRows(kDisplayRows, std::size(kDisplayRows));
}

TEST(GuiStateReconcile, ViewAndExposureChangesDriveNothing) {
  CheckRows(kInertRows, std::size(kInertRows));
}

// Before the first commit there is no baseline to compare against, and the reconciler must be
// silent rather than treat "everything" as changed — otherwise the app would restart a simulation
// on its first frame.
TEST(GuiStateReconcile, WithNoCommittedBaselineNothingIsReported) {
  GuiState s;
  ASSERT_FALSE(s.last_committed_state.has_value());
  EXPECT_EQ(ReconcileGuiEffects(s), GuiEffects{});
}

// Attaching or detaching a filter is a structural change even when nothing else about the entry
// moved; re-binding one filter to another is not. The three rows are pinned together because the
// obvious over-correction — "any change to filter_id is hard" — passes the first two and fails the
// third, and the obvious under-correction passes the third and fails the first two.
TEST(GuiStateReconcile, AttachingOrDetachingAFilterIsHardButRebindingIsNot) {
  struct Case {
    const char* name;
    void (*setup)(GuiState&);   // runs before the baseline is taken
    void (*mutate)(GuiState&);  // runs after
    bool expect_hard;
  };
  const Case kCases[] = {
    { "none -> some", [](GuiState& s) { s.layers[0].entries.emplace_back(); },
      [](GuiState& s) { s.layers[0].entries[0].filter_id = 0; }, true },
    { "some -> none",
      [](GuiState& s) {
        s.layers[0].entries.emplace_back();
        s.layers[0].entries[0].filter_id = 0;
      },
      [](GuiState& s) { s.layers[0].entries[0].filter_id.reset(); }, true },
    { "some(A) -> some(B)",
      [](GuiState& s) {
        s.filters.push_back(Rule());
        s.layers[0].entries.emplace_back();
        s.layers[0].entries[0].filter_id = 0;
      },
      [](GuiState& s) { s.layers[0].entries[0].filter_id = 1; }, false },
    // A new entry with no filter changes the shape of the comparison itself. It is an ordinary
    // structural edit, and must not be mistaken for a presence toggle by a detector that reads
    // past the overlap.
    { "an added entry with no filter", [](GuiState& s) { s.layers[0].entries.emplace_back(); },
      [](GuiState& s) { s.layers[0].entries.emplace_back(); }, false },
    // Reordering a layer keeps its entry count, so the detector sees it — and a filtered card
    // swapping places with an unfiltered one is not a presence toggle on either. Matched by crystal
    // id (distinct here), the swap is soft.
    { "a filtered and an unfiltered card swap places", [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 1, -1 } }); },
      [](GuiState& s) { std::swap(s.layers[0].entries[0], s.layers[0].entries[1]); }, false },
    // The same swap, plus a real detach on one of the two: matching by identity must still see it.
    { "a swap that also detaches a filter", [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 1, -1 } }); },
      [](GuiState& s) {
        std::swap(s.layers[0].entries[0], s.layers[0].entries[1]);
        s.layers[0].entries[1].filter_id.reset();
      },
      true },
    // Shared crystal slots do not merge entry identity. A real attach/detach remains hard.
    { "a filter moved between two cards on one crystal", [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 0, -1 } }); },
      [](GuiState& s) {
        s.layers[0].entries[0].filter_id.reset();
        s.layers[0].entries[1].filter_id = 0;
      },
      true },
    // Reorder alone stays soft even when the cards share a crystal.
    { "two cards on one crystal swap places", [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 0, -1 } }); },
      [](GuiState& s) { std::swap(s.layers[0].entries[0], s.layers[0].entries[1]); }, false },
    { "an unrelated swap in a layer that also holds a linked pair",
      [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 0, -1 }, { 1, 0 }, { 2, -1 } }); },
      [](GuiState& s) { std::swap(s.layers[0].entries[2], s.layers[0].entries[3]); }, false },
    // Unlink/reorder still preserves entry identity and detects the accompanying detach.
    { "a linked pair unlinked, reordered and detached", [](GuiState& s) { AddEntries(s, { { 0, 0 }, { 0, -1 } }); },
      [](GuiState& s) {
        s.layers[0].entries[0].crystal_id = 1;
        s.layers[0].entries[0].filter_id.reset();
        std::swap(s.layers[0].entries[0], s.layers[0].entries[1]);
      },
      true },
  };

  for (const Case& c : kCases) {
    SCOPED_TRACE(c.name);
    GuiState s = MakeBaselineState();
    c.setup(s);
    s.EnsureEntityIds();
    s.last_committed_state = GuiState::ConfigSnapshot::From(s);
    c.mutate(s);
    const GuiEffects e = ReconcileGuiEffects(s);
    EXPECT_TRUE(e.need_resim) << "every one of these is at least a structural change";
    EXPECT_EQ(e.need_hard_reset, c.expect_hard);
  }
}

// Duplicate, through the real DuplicateEntryBelow, is classified by what it appends to the pools, not
// by what it means physically. The copy always gets a new crystal slot (soft: crystals/layers) and,
// only when the original carries a filter, a new filter slot — and a longer `filters` vector is a
// hard change under the whole-vector comparison, even though the new slot's content equals an
// existing one. The same copy of the same card is therefore soft or hard depending solely on whether
// a filter is attached; the "a copied card with a filter blanks the preview" report is this row.
TEST(GuiStateReconcile, DuplicatingACardIsHardExactlyWhenItCarriesAFilter) {
  struct Case {
    const char* name;
    std::initializer_list<std::pair<int, int>> entries;  // (crystal_id, filter_id), -1 = no filter
    int dup_idx;
    bool expect_hard;
  };
  const Case kCases[] = {
    { "the only card, no filter", { { 0, -1 } }, 0, false },
    { "the only card, filtered", { { 0, 0 } }, 0, true },
    { "the filtered one of two", { { 0, 0 }, { 1, -1 } }, 0, true },
    { "the unfiltered one of two", { { 0, 0 }, { 1, -1 } }, 1, false },
  };

  for (const Case& c : kCases) {
    SCOPED_TRACE(c.name);
    GuiState s;
    s.layers.emplace_back();
    AddEntries(s, c.entries);
    s.last_committed_state = GuiState::ConfigSnapshot::From(s);
    EXPECT_GE(gui::DuplicateEntryBelow(s, 0, c.dup_idx), 0);
    const GuiEffects e = ReconcileGuiEffects(s);
    EXPECT_TRUE(e.need_resim);
    EXPECT_EQ(e.need_hard_reset, c.expect_hard);
  }
}

// Clearing the display baseline is how a run, a revert or a backend swap forces the whole display
// state to be pushed again. It has to fire, it has to have something to push, and it must not
// disturb the commit baseline beside it — that one belongs to Run and Revert, and clearing it here
// would break Revert with no other symptom.
TEST(GuiStateReconcile, ClearingTheDisplayBaselineRePushesWithoutTouchingTheCommitBaseline) {
  GuiState s = MakeBaselineState();
  ASSERT_FALSE(s.raypath_color.empty());
  ASSERT_TRUE(s.last_pushed_display_state.has_value());

  s.InvalidateEffectsBaselines();
  EXPECT_FALSE(s.last_pushed_display_state.has_value());
  EXPECT_TRUE(s.last_committed_state.has_value()) << "the commit baseline was cleared along with the display one";

  GuiEffects e = ReconcileGuiEffects(s);
  EXPECT_TRUE(e.need_display_push);
  EXPECT_FALSE(e.need_resim);
  EXPECT_FALSE(e.need_hard_reset);

  // ...and with nothing to push, it stays quiet. Otherwise every reset would fire a push of an
  // empty list.
  GuiState empty = MakeBaselineState();
  empty.raypath_color.clear();
  empty.InvalidateEffectsBaselines();
  EXPECT_FALSE(ReconcileGuiEffects(empty).need_display_push);
}

// A display push is only meaningful when the live list and the pushed one have the same shape: the
// receiving API rejects a mismatched one, so firing here would be a push that silently does nothing.
TEST(GuiStateReconcile, ADisplayPushIsSuppressedWhileTheListLengthDisagrees) {
  GuiState s = MakeBaselineState();
  s.last_pushed_display_state = GuiState::DisplayStateBaseline{};  // pushed nothing; live holds one class
  EXPECT_FALSE(ReconcileGuiEffects(s).need_display_push);
}

// The reconciler's field set and the tier registry must be the same set, by NAME.
//
// Two ways to drift, and only one of them is caught here. Registering a field without wiring it in
// makes its mutation produce no effect, which is what the mutator list below detects. Wiring one in
// without registering it is caught at build time by the field-tier registration policy gate — there
// is no reflection available here to enumerate struct fields, and a check that pretended otherwise
// would be a check on a hand-written list, not on the code.
//
// The comparison is on names rather than counts on purpose: an equal-size swap — excluding one
// field while un-excluding another — passes a count and leaves the reconciler testing the wrong
// fields entirely.
// The mutations themselves are not repeated here: the structural truth table above already drives
// every one of them and already asserts that each produces a re-sim, which is exactly the "the
// reconciler does diff this field" half. What is left for this case is the SET comparison, so the
// table is read a second time for its registry names rather than re-stated as a second list.
TEST(GuiStateReconcile, EveryRegisteredStructuralFieldIsActuallyDiffed) {
  std::set<std::string> mutated;
  for (const Row& row : kStructuralRows) {
    mutated.insert(row.registry_field);
  }

  std::set<std::string> registered;
  int excluded_struct_fields = 0;
  for (const auto& entry : gui::kFieldTierTable) {
    if (entry.tier != FieldTier::kStructHard && entry.tier != FieldTier::kStructSoft) {
      continue;
    }
    if (entry.auto_diff_excluded) {
      ++excluded_struct_fields;
      continue;
    }
    registered.insert(entry.name);
  }
  EXPECT_TRUE(registered == mutated) << "the reconciler's field set and the tier registry have drifted apart";
  // Two structural fields are held out of the automatic diff, and for one reason: use_gpu_backend
  // and worker_count are construction-time server properties that are not in the committed
  // snapshot, so there is no baseline here to diff them against. Each has its hand-written
  // replacement — the server-reconstruction check DoRun performs before committing. A THIRD one
  // appearing means a field was excluded without such a replacement being wired up alongside.
  EXPECT_EQ(excluded_struct_fields, 2);
}

// Applying the effects: a hard reset is a superset of a re-run, so it takes over rather than
// running alongside. The distinction is the epoch floor, which is what stops the previous
// generation's late payloads being drawn. Neither clears what is already on screen: the
// accumulated intensity and anchor the exposure is derived from stay, so the displayed frame keeps
// its brightness until the new generation replaces it (blueprint §7). A hard edit after a finished
// run is not followed by any commit, so clearing here would leave the preview blank until the next
// Run.
TEST(GuiStateReconcile, ApplyingEffectsLetsAHardResetTakeOverFromAPlainReRun) {
  struct Case {
    const char* name;
    GuiEffects effects;
    bool expect_dirty;
    uint64_t expect_floor;
  };
  const auto Effects = [](bool resim, bool hard_reset) {
    GuiEffects e;
    e.need_resim = resim;
    e.need_hard_reset = hard_reset;
    return e;
  };
  const Case kCases[] = {
    { "nothing to do", GuiEffects{}, false, 0u },
    { "re-run only", Effects(true, false), true, 0u },
    { "hard reset", Effects(true, true), true, 5u },
  };

  for (const Case& c : kCases) {
    SCOPED_TRACE(c.name);
    GuiState s;
    s.committed_epoch = 5;
    s.display_epoch_floor = 0;
    s.p99_raw_y = 1.5f;
    s.snapshot_intensity = 2.5f;
    s.snapshot_emitted_energy = 7.0f;

    ApplyGuiEffects(s, nullptr, c.effects);

    EXPECT_EQ(s.dirty, c.expect_dirty);
    EXPECT_EQ(s.display_epoch_floor, c.expect_floor);
    EXPECT_FLOAT_EQ(s.p99_raw_y, 1.5f);
    EXPECT_FLOAT_EQ(s.snapshot_intensity, 2.5f);
    EXPECT_FLOAT_EQ(s.snapshot_emitted_energy, 7.0f);
  }
}

// Continue's document condition is the commit-baseline comparison with the ray budget held equal —
// not a second list of fields. Read over the same three tables: every structural row still blocks
// it except the one that only moves the budget, and every display / inert row leaves it open,
// which is what lets EV, the view or a class colour be adjusted on a finished run and the run
// still be continued. The budget's own two fields, and a field of the sim block beside them, are
// pinned by name: a comparison that skipped the whole sim block would pass the first two and fail
// the third.
TEST(GuiStateReconcile, ContinueIgnoresTheRayBudgetAndNothingElseTheReRunLaneReads) {
  using gui::MatchesCommitExceptRayBudget;
  {
    GuiState s;
    EXPECT_FALSE(MatchesCommitExceptRayBudget(s)) << "no commit yet: nothing a continuation could match";
  }
  {
    GuiState s = MakeBaselineState();
    EXPECT_TRUE(MatchesCommitExceptRayBudget(s));
  }
  for (const Row& row : kStructuralRows) {
    SCOPED_TRACE(row.what_changed);
    GuiState s = MakeBaselineState();
    row.mutate(s);
    const bool budget_only = std::string(row.what_changed) == "sim";  // that row edits ray_num_millions
    EXPECT_EQ(MatchesCommitExceptRayBudget(s), budget_only);
  }
  for (const Row* rows : { kDisplayRows, kInertRows }) {
    const size_t n = rows == kDisplayRows ? std::size(kDisplayRows) : std::size(kInertRows);
    for (size_t i = 0; i < n; ++i) {
      SCOPED_TRACE(rows[i].what_changed);
      GuiState s = MakeBaselineState();
      rows[i].mutate(s);
      EXPECT_TRUE(MatchesCommitExceptRayBudget(s));
    }
  }
  {
    GuiState s = MakeBaselineState();
    s.sim.infinite = !s.sim.infinite;
    EXPECT_TRUE(MatchesCommitExceptRayBudget(s)) << "toggling Infinite rays is a budget edit";
  }
  {
    GuiState s = MakeBaselineState();
    s.sim.max_hits += 1;
    EXPECT_FALSE(MatchesCommitExceptRayBudget(s)) << "max_hits changes the rays, not just how many";
  }
  {
    GuiState s = MakeBaselineState();
    s.sim.ray_allocation_adaptive = !s.sim.ray_allocation_adaptive;
    EXPECT_FALSE(MatchesCommitExceptRayBudget(s)) << "the allocation mode changes how rays are dealt";
  }
}
