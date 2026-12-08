#include "gui/edit_modals.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/axis_presets.hpp"
#include "gui/config_summary.hpp"
#include "gui/copyable_text.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/destructive_style.hpp"
#include "gui/edit_modal_rules.hpp"
#include "gui/face_number_overlay.hpp"
#include "gui/file_io.hpp"  // SummarizeSopExpansion (Step 3 AC4 live preview)
#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"
#include "gui/input_text_reload.hpp"
#include "gui/panels.hpp"
#include "gui/raypath_segments.hpp"
#include "gui/secondary_window_sizing.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/shape_scalar_domain.hpp"
#include "gui/symmetry_ui.hpp"
#include "gui/table_focus_ring.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"
#include "gui/window_sizing.hpp"
#include "imgui.h"
// imgui_internal.h for the row keyboard flow's needs beyond the public API: ImTextCharToUtf8
// (parking the input queue's chars into a row buffer); ImGui::GetInputTextState /
// ImGuiInputTextState::ReloadUserBufAndMoveToEnd (appending to a box that is already the active
// editor — the same remedy input_text_reload.hpp wraps for pull reloads, with the cursor kept at
// the end so the next keystroke appends instead of replacing); and the ImGuiContext nav fields
// (NavActivateId/DownId/PressedId/Flags) that carry an in-flight programmatic activation — the
// handoff transaction reads its own target's id there and revokes it there when it ends, so a
// cancelled or superseded crossing cannot steal the focus on a later frame.
#include "imgui_internal.h"
#include "include/lumice_base.h"
#include "include/lumice_editor.h"
#include "include/lumice_engine.h"
#include "include/lumice_scene.h"

namespace lumice::gui {

namespace {

// Resets the Crystal tab's shape parameters in `c` to CrystalConfig{} defaults.
// Explicitly enumerates the 7 fields rather than `c = CrystalConfig{}` + restore
// metadata: a future field added to CrystalConfig is *not* silently swept into
// the reset (the developer must add a line here or accept the omission).
// Does not touch name / type / zenith / azimuth / roll — type lives in a radio
// button above, name is layer-scoped metadata, axis lives in a sibling tab.
// A ShapeDist's sync_group needs no line of its own: every statement below assigns or copies a
// whole ShapeDist, so the group rides along and lands back on the default 0 (independent). It is
// listed here only because the "one line per field" discipline above would otherwise make its
// absence read as an oversight.
void ResetCrystalShapeParams(CrystalConfig& c) {
  CrystalConfig defaults;
  c.height = defaults.height;
  c.prism_h = defaults.prism_h;
  c.upper_h = defaults.upper_h;
  c.lower_h = defaults.lower_h;
  c.upper_alpha = defaults.upper_alpha;
  c.lower_alpha = defaults.lower_alpha;
  std::copy(std::begin(defaults.face_distance), std::end(defaults.face_distance), std::begin(c.face_distance));
}

}  // namespace

// ============================================================
// Modal state (file scope — not shared via gui_state.hpp)
// ============================================================

enum class ActiveModal { kNone, kOpen };
enum class ActiveTab { kCrystal, kAxis, kFilter };

// Compact layout (modal_layout_compact=true): the tab content is stacked below the preview rather
// than beside it, so the width floor only has to fit the tab body. Height follows the content until
// the user drags it (see the window-height machinery below RenderEditModals' statics).
//
// Held at 420 for the Crystal-tab shape property table. Fixed columns
// (Param kShapeParamColWidth=52 + Sync kShapeSyncColWidth=29 + Rand
// kShapeRandColWidth=29 + Spread kShapeSpreadColWidth=60) sum to ~170; the stretch Value column then
// gets a long slider + input(kInputWidth=60) pair with the "%.4f" Prism-H number
// readable, plus inner borders / cell padding. (The GUI is uniform-only, so there
// is no Type column; that reclaimed width goes to the Value slider.)
constexpr float kEditModalMinWidthVertical = 420.0f;
// The fewest rows of scrolling content the flexible pane (see g_edit_modal_height) keeps when the
// window is dragged short: enough to still see which tab or section it is and a row or two of it.
// A UX floor against a pane collapsed to a sliver, not a layout constant anything else derives from.
constexpr float kEditModalFlexPaneMinRows = 4.0f;

// ---- Expanded layout: "everything expanded, no tab bar" ----
// The other half of the two-shape pair (modal_layout_compact=false): Axis stacked over Filter
// beside a preview+Crystal column. Sized to fit each content function's widest control without
// clipping. Note the left column is the NARROWEST place the shape table is ever drawn — ~14px
// tighter than Compact's 420 window — which is what test_edit_modal.cpp's Expanded column-width
// case pins.
constexpr float kModalColumnWidthCrystal = 390.0f;  // preview pane (~340-348) + margin for the shape table
constexpr float kModalColumnWidthAxisOrFilter = 400.0f;
constexpr float kModalColumnSpacing = 16.0f;  // one ItemSpacing.x-ish gap between columns
// Left(Crystal) + right(Axis/Filter) + one inter-column gap + popup padding.
constexpr float kEditModalMinWidthTwoColumn =
    kModalColumnWidthCrystal + kModalColumnWidthAxisOrFilter + kModalColumnSpacing + 16.0f;

// Shape property-table fixed column widths; the Value column is WidthStretch and
// takes the remainder. Tuned so the narrowest layout gives the Value slider real
// length instead of starving it: Rand only needs the checkbox + "Rand" header,
// Spread fits "100.0000" (%.4f). Shared by the main params table and the Face
// Distance table so their columns line up.
//
// Settled by measuring the owner-walkthrough references rather than by eye: ImGui renders each of
// these ~9 px wider than declared (cell padding ×2 + inner border), and what actually sets the floor
// for all three narrow columns is TEXT — the header string or the longest row label — never the
// control. Param fits its widest label ("Prism H" / "Upper H" / "Lower A", 7 chars ≈ 48 px) with
// symmetric ~6 px margins; the 26 px reclaimed from the three of them all goes to the Value slider
// (Compact layout: 181 → 207 px). Anything that lengthens a header or a row label has to revisit
// these — `edit_modal/the_fixed_columns_fit_their_text_in_both_layouts` in
// test/gui/functional/test_edit_modal.cpp is what notices, by comparing each fixed column's
// ContentMaxXHeadersIdeal against its WorkMaxX rather than against a pixel constant.
//
// Re-measured after the body font became Roboto Medium 15 px (it was ProggyClean 13 px when these
// were first settled). Widening the glyphs is exactly the "lengthens a header" case above, and it
// pushed Rand past its budget. Measured needs/has per column at the new font, both tables:
//   Param  needs 48 / has 52     Sync   needs 28 / has 29
//   Rand   needs 30 / has 29 ✗   Spread needs 60 / has 60
// Only Rand is widened here, to the smallest value that restores a margin rather than a hairline
// fit. Sync and Spread are left alone deliberately: they still satisfy the invariant, and rebalancing
// four columns that merely sit close to their bound is type-setting work, not a repair. Their
// margins (1 px and 0 px) are recorded here so that work starts from measurements instead of by eye.
constexpr float kShapeParamColWidth = 52.0f;
constexpr float kShapeRandColWidth = 32.0f;
constexpr float kShapeSpreadColWidth = 60.0f;
// Sync (shape-scalar sync group): a square swatch button one frame tall (~19 px), so like Rand this
// column is sized by its 4-character header, not by its control. That it lands on the SAME number as
// kShapeRandColWidth is a coincidence of two identical constraints, not evidence that they are one
// concept — kept as two constants so a later header rename on either column cannot silently drag the
// other along.
constexpr float kShapeSyncColWidth = 29.0f;

static ActiveModal g_active_modal = ActiveModal::kNone;
static int g_modal_layer_idx = -1;
// Tracks the crystal_id currently loaded into the preview trackball state so we
// can detect card-to-card switches inside OpenEditModal (see Bug 2 fix). -1 =
// no crystal loaded yet; cleared in ResetModalState alongside layer/entry idx.
static int g_modal_view_crystal_id = -1;
static int g_modal_entry_idx = -1;

// The Label chips' per-crystal preset memory (SwitchAxisChip in axis_presets.hpp): for each pool
// crystal, one triple per label — the parameters the crystal last held when the user left that
// label. Written at the chip press that leaves a label (edge-triggered, so the slot always equals
// the last triple seen under it and can never be stale); read by the press that arrives at one.
// Keyed by pool crystal id, not by (layer, entry) position: two entries linked to one pool slot
// are one crystal with one editing history. Session-level interaction glue, deliberately NOT
// document state — nothing here reaches the .lmc, the export JSON or user_defaults; "keep this
// retune for good" is the preset library's retune channel, not this map. Cleared by
// ClearAxisPresetMemory(): ResetModalState() (test teardown) and unconditionally by
// ResetFrontendState() (every reason replaces or restores the pool the ids point into). Cancel /
// OK / closing the modal keep it — Cancel undoes the document write, not the exploration.
static std::unordered_map<int, AxisPresetMemorySlots> g_axis_preset_memory;

// The open modal's own crystal id, for keying g_axis_preset_memory. -1 when the modal's positional
// binding points outside the pool; on the real path the Axis tab only renders after OpenEditModal
// bound a valid (layer, entry), so the guard is defensive rather than a known gap (mirrors
// IsCurrentModalDApplicable's). Deliberately a fresh derivation, not g_modal_view_crystal_id —
// that one is the trackball's open-time cache for card-switch pose resets, while keying the
// memory wants the binding read at each press.
static int AxisMemoryCrystalId(const GuiState& state) {
  const int ly = g_modal_layer_idx;
  const int en = g_modal_entry_idx;
  const bool has_valid_entry = ly >= 0 && ly < static_cast<int>(state.layers.size()) && en >= 0 &&
                               en < static_cast<int>(state.layers[ly].entries.size());
  return has_valid_entry ? state.layers[ly].entries[en].crystal_id : -1;
}

// ---- Window height: semi-variable (doc/gui/gui-visual-language.md §9) ----
// Width is pinned per layout; height follows the content (HeightFollowsContentState, shared with the
// Summary window) until the user drags it, then it is theirs for the session. Dragging only helps if
// something inside gives way, so each layout has ONE flexible pane that absorbs the difference
// between the window's height and everything else in it: Compact's tab body, Expanded's two columns.
// Everything else (title bar, sharing row, preview, bottom action row) keeps its height, so the
// action row stays on screen at any height the window can take.
static HeightFollowsContentState g_edit_modal_height;
// The window's height minus the flexible pane, as measured at the end of the last frame the modal
// was drawn — i.e. what the pane cannot take away. 0 until measured once (a fresh process, a reset,
// a layout switch or a UI scale change), in which case the pane gets its full budget.
static float g_edit_modal_fixed_part_h = 0.0f;
// The flexible pane's height as drawn this frame; turned into g_edit_modal_fixed_part_h at frame end.
static float g_edit_modal_flex_pane_h = 0.0f;
// The shortest the flexible pane may get, as last drawn; with g_edit_modal_fixed_part_h it gives
// the window's own height floor.
static float g_edit_modal_flex_pane_min_h = 0.0f;
// WindowResizeCondForScale's per-window tracker (theme.hpp): a scale change re-fits the window.
static float g_edit_modal_sized_for_scale = 0.0f;
// Test-only override for the monitor-derived max_h (see TestSetEditModalMaxHeightOverride);
// negative means "use the real monitor". Lets a gui_test exercise the work-area clamp path
// (EditModalFlexPaneHeight's `!user_owns` branch) without a physical small display.
static float g_test_edit_modal_max_h_override = -1.0f;

// The Expanded layout's three section headers, in the order they are drawn: Crystal (left column),
// Axis and Filter (right column). Index into g_modal_section_header_y.
static constexpr std::array<const char*, 3> kModalSectionTitles = { "Crystal", "Axis", "Filter" };
// Screen y of each section header's top edge as last drawn; -1 until drawn. Read only by
// TestGetModalSectionHeaderY — a SeparatorText item has no id, so a test cannot find it.
static std::array<float, 3> g_modal_section_header_y = { -1.0f, -1.0f, -1.0f };

// The actual wrapped height RenderCrystalPreviewPane's summary text needed this frame, measured
// from the real cursor advance at the real wrap width in effect there (not reconstructed from
// external constants) -- -1 until drawn. Read only by TestGetSummaryMeasuredWrappedHeight, so a
// test can compare a worst-case summary string's real size against PreviewSummaryReservedHeight()
// instead of eyeballing a screenshot (code-review round 1 Major).
static float g_summary_measured_wrapped_height = -1.0f;

// Active tab is updated each frame inside the corresponding BeginTabItem true-branch
// (ImGui doesn't auto-write user state). The OpenEditModal path always sets it
// explicitly together with g_pending_tab_select=true to drive first-frame selection;
// at other times its value reflects the ImGui TabBar's currently active tab.
static ActiveTab g_active_tab = ActiveTab::kCrystal;
static bool g_pending_tab_select = false;

// Edit buffers
static CrystalConfig g_crystal_buf;
static AxisDist g_axis_buf[3];  // zenith, azimuth, roll
// The Axis tab's label buffer: the sticky label being edited. Like the axis triple, it is pulled
// from the pool each frame and pushed on commit; pressing a Label chip is a full context switch —
// it writes this buffer, writes the parameters (g_axis_buf) when the target's memory or
// definition loads, and resets observation O. Physical pose follows the live triple. One
// parameter cache still serves the whole modal: its writers are the sliders, the chip row's
// loads, Reset All's definition reload, the modal-open refill, and the Unlink re-read.
// g_crystal_buf's own axis_preset copy is dead while the modal is open (CrystalTabFieldsEqual
// never compares it; the commit writes the buffer's value).
static AxisPreset g_axis_label_buf = AxisPreset::kRandom;

// The column-major Tab ring over the Crystal tab's two property tables (gui/table_focus_ring.hpp).
// One instance, like g_crystal_buf: only one Edit Entry window is ever open. Its membership is
// rebuilt every frame the tab is drawn, so switching tab or entry needs no reset — the ids it last
// recorded simply never match a widget outside those tables, and it stands aside.
static TableFocusRing g_crystal_table_focus_ring;

// Filter modal — H5 sum-of-products editor (task-composition-editor-ui / 333.4).
// One row per OR summand; each row is a single small-domain AND text box driven
// by ValidateSummandText / ParseSummandText (raypath_segments.hpp). The prior
// "FilterEditType + Raypath/EntryExit sub-panels + per-type buffers" scheme is
// gone — every row can independently be raypath, entry-exit, or an AND mix.
constexpr size_t kSummandRowBufSize = 256;
// The row cap itself (kMaxSummandRows), its rationale and its regression sentinel live in
// gui/edit_modal_rules.hpp next to the predicates that read it. Lifting the cap properly needs a
// virtualized / big-list row renderer, which this editor does not have.

// Sentinel for "no row" in the Filter tab's keyboard session state. Uids come from a running
// counter that starts at 0 (g_next_summand_row_uid), so it never collides with a real row.
constexpr uint64_t kNoSummandRowUid = static_cast<uint64_t>(-1);

struct SummandRowBuf {
  uint64_t uid;
  // The row this one was created from by Enter (the row the cursor was on) — kNoSummandRowUid for
  // rows from anywhere else: the committed filter, the Add button, the ≥1-row refills, an external
  // pull. Esc on a cancelled-empty row hands focus back to this survivor first; it is session
  // state, never serialized (BuildSopFromRows reads `text` only).
  uint64_t source_uid = kNoSummandRowUid;
  char text[kSummandRowBufSize];
};

static std::vector<SummandRowBuf> g_summand_rows;
// Presentation only: never copied into the document, snapshot or serializer.
static std::unordered_map<uint64_t, bool> g_equiv_open;
static std::unordered_map<uint64_t, double> g_equiv_flash;
static std::vector<uint64_t> g_equiv_reveal;
static uint64_t g_equiv_edit_uid = kNoSummandRowUid;
struct EquivalentPicker {
  bool commuting = true;
  bool parallel_sub = false;
  std::unordered_map<std::string, bool> selected;
};
static EquivalentPicker g_equiv_picker;
static SumOfProducts g_summand_rows_snapshot;
static uint64_t g_next_summand_row_uid = 0;

// The row keyboard flow's ONE open handoff transaction (plan §3.1): the crossing between "some
// row should now hold the keyboard" and "that row's box is the settled editor consuming input".
// It carries what a crossing needs and nothing else — which row the keyboard is being handed to
// (its uid and its resolved widget id, the latter being the scope key for revoking whatever
// activation the flow submitted to ImGui), and the keystrokes typed while the focus was still
// crossing (parked here because no editor can consume them yet; delivered exactly once, or
// dropped as cancelled input when the transaction is cancelled). Armed when Enter inserts a
// blank row and when an Esc-deleted row's survivor takes the keyboard back; the two origins are
// told apart by the target row's own `source_uid` (the Enter source) — never by the transaction's
// existence, which is why nothing here reads as a delete authorization: any deletion is authorized
// by the post-cancel text judgment of the very row it would remove.
struct SummandHandoff {
  bool active = false;
  uint64_t target_uid = kNoSummandRowUid;
  ImGuiID target_id = 0;   // resolved at arm time; stable while the same tab renders the list
  int settled_frame = -1;  // the frame the target's box reported active; -1 until then. The
                           // transaction stays armed one frame PAST this (see the settle note
                           // in RenderSummandRowList): the activation frame skips key
                           // processing, so the editor's own Escape shortcut route only
                           // exists from the frame after — the transaction owns the keyboard
                           // until that route is live, and one further frame is the last one
                           // an Esc can arrive on without it.
};
static SummandHandoff g_summand_handoff;
static ImVector<ImWchar> g_summand_handoff_chars;

void AppendCharsToRowBuffer(char* row_text, const ImVector<ImWchar>& chars);  // defined beside the row renderer

// Find a row buffer by uid, or null when the uid is not in this frame's list.
static SummandRowBuf* FindSummandRow(uint64_t uid) {
  for (SummandRowBuf& r : g_summand_rows) {
    if (r.uid == uid) {
      return &r;
    }
  }
  return nullptr;
}

// Resolve the InputText widget id of a row uid exactly the way the row loop does (same window,
// same PushID(uid) + "##row_text_<uid>" chain), so the stored target_id compares equal to the
// in-loop `input_id`. Only meaningful while the Filter tab is the one rendering.
static ImGuiID ResolveSummandRowInputId(uint64_t uid) {
  char text_id[64];
  snprintf(text_id, sizeof(text_id), "##row_text_%llu", static_cast<unsigned long long>(uid));
  ImGui::PushID(static_cast<int>(uid));
  const ImGuiID id = ImGui::GetID(text_id);
  ImGui::PopID();
  return id;
}

// End the open transaction, if any, and revoke what it submitted to ImGui: the activation armed
// for its own target is cleared by the stored target_id, so a cancelled or session-dead crossing
// can never steal the focus on a later frame. The scope is exactly this transaction's id — a
// user's freshly chosen control, or any other pending request, is untouched (plan §3.2).
// (Imgui internals: NavActivateId/DownId/PressedId are the in-flight activation state the frame's
// widgets consume — see the imgui_internal.h include note at the top of this file.)
static void EndSummandHandoff() {
  if (ImGuiContext* g = ImGui::GetCurrentContext()) {
    if (g_summand_handoff.active && g->NavActivateId == g_summand_handoff.target_id) {
      g->NavActivateId = g->NavActivateDownId = g->NavActivatePressedId = 0;
      g->NavActivateFlags = ImGuiActivateFlags_None;
    }
    // The settle frame arms a deferred buffer reload on the (single, global) InputTextState for
    // the target's next call. Two effects ride on it, and they die differently when the
    // transaction ends first (plan §3.3: the row-end policy is for auto handoffs only, never for
    // ordinary mouse focus). The TEXT SYNC — the delivered keystrokes live in the row buffer and
    // reach the editor's internal copy through that reload — must complete while the target
    // still owns the shared state: withdrawn, the state's stale internal copy would overwrite
    // the delivered characters on its next call. Its row-end CARET policy must not: a plain
    // click has since decided the caret, so the conversion keeps the current selection instead
    // of forcing the end. When the state has already moved to another box, none of the pending
    // reload may fire there — withdraw it entirely (a pull reload landing inside this one-frame
    // window would be dropped with it; the pull re-arms on its next diff, an edge accepted for
    // keeping the ownership clean).
    if (g_summand_handoff.settled_frame >= 0) {
      if (ImGuiInputTextState* state = ImGui::GetInputTextState(g_summand_handoff.target_id)) {
        if (state->WantReloadUserBuf) {
          state->ReloadUserBufAndKeepSelection();
        }
      } else {
        g->InputTextState.WantReloadUserBuf = false;
      }
    }
  }
  g_summand_handoff = {};
  g_summand_handoff_chars.clear();
}

// Arm a new transaction, replacing any open one. One crossing at a time: the intercepted
// crossing-Enter and the post-delete refocus both end the previous transaction first.
static void ArmSummandHandoff(uint64_t target_uid) {
  EndSummandHandoff();
  g_summand_handoff.active = true;
  g_summand_handoff.target_uid = target_uid;
  g_summand_handoff.target_id = ResolveSummandRowInputId(target_uid);
}

// Deliver the transaction's parked keystrokes into a row buffer, exactly once, and clear them.
static void DeliverSummandHandoffChars(char* row_text) {
  AppendCharsToRowBuffer(row_text, g_summand_handoff_chars);
  g_summand_handoff_chars.clear();
}

// One reset for everything the row keyboard flow parks between frames. Every session boundary
// calls this (open, close, document reset, Remove Filter's uid rewind, leaving the Filter tab) so
// no parked state can outlive the session it was parked in; the RenderSummandRowList sweep
// additionally clears targets that vanished mid-session (an external pull deleting them).
void ClearSummandKeyboardSession() {
  EndSummandHandoff();
}

// Shared filter fields (name / action / sym_*). `param` is never mutated on
// g_filter_top — it stays at the default-constructed SoP so operator== reduces
// to the top fields (payload lives in g_summand_rows).
static FilterConfig g_filter_top;
static FilterConfig g_filter_top_snapshot;

// Whether the bound entry HAD a filter the last time the buffers were synced with the pool (see
// the baseline note below). Used by ApplyBuffersToEntry so an untouched OK on a previously-empty
// filter does not silently materialize a default-constructed filter into entry.filter. Combined
// with the "effectively-empty → nullopt" commit rule this also closes the "Remove Filter" button
// path together with g_filter_remove_intent.
static bool g_filter_present_baseline = false;
static bool g_filter_remove_intent = false;

// ---- The baseline: the pool value each buffer was last synced with ----
//
// Every edit buffer above has a `_snapshot` twin (g_filter_top_snapshot / g_summand_rows_snapshot
// sit next to their buffers; Crystal / Axis here). A snapshot is NOT "the value at modal open" —
// it is the value the buffer was last synced with the POOL at, and the pull that runs every frame
// (PullBuffersFromPool) moves it forward. Three readers depend on that meaning:
//   - the per-frame three-way merge (PullField / PullSummandRows): `base`, against which both the
//     buffer (`ours`) and the pool (`theirs`) are compared to decide whose change a field carries;
//   - the tab labels' " *" mark and IsFilterDirty: "does the buffer differ from what the pool had
//     when we last looked", which under Staged mode is exactly "is there uncommitted work";
//   - ApplyBuffersToEntry's `buf_changed` gate, through IsFilterDirty.
// The buffers used to be synced with the pool exactly once, at open, and written back every frame
// under Immediate mode — so anything else that wrote the same pool slot while the modal was up
// (the analysis window's "Exclude this raypath", any code path at all) was overwritten by the
// stale copy the next frame, and the "only synced at open" contract silently depended on a lock
// nobody had declared. doc/gui/gui-state-governance.md §11 states the rule this now follows.
static CrystalConfig g_crystal_buf_snapshot;
static AxisDist g_axis_buf_snapshot[3];
static AxisPreset g_axis_label_buf_snapshot = AxisPreset::kRandom;

// Entry-private scalars (weight / participation) — the fourth buffer group. Unlike crystal/axis/
// filter these do NOT edit a pool-shared object: `proportion` and `enabled` live on the EntryCard
// itself, the sharing predicate (CountEntriesSharing) never reads them, and so the pull's `theirs`
// is the entry struct, not a pool slot. The widget side is the modal's top entry bar; the card
// keeps its own copy of both controls, and every outside write to the entry (the card's slider and
// toggle, a Duplicate) is adopted through the same per-frame pull as everything else.
struct EntryEditBuf {
  float proportion = 100.0f;
  bool enabled = true;
};
static EntryEditBuf g_entry_buf;
static EntryEditBuf g_entry_buf_snapshot;

// Which text-backed fields the pull adopted from the pool THIS frame (a clean buffer field replaced
// by a changed pool value). Read by the tab bodies, which pass each flag to the widget that edits
// the field so it can reload its private edit copy if it is the active one — see panels.hpp
// ReloadInputTextIfActive for why a value replaced under an active InputText is otherwise undone.
// Lifetime is one frame, and that rests on an ORDER: PullBuffersFromPool writes every flag, and the
// tab bodies read them later in the same frame. The generation counter beside it is what makes that
// order a checked fact rather than a convention — RenderModalTabBar asserts the pull ran this frame.
// Fields with no edit-in-flight widget (crystal type, filter action / symmetry) need no flag.
struct PullAdoptedFlags {
  bool crystal_name = false;
  bool wedge_upper_alpha = false;
  bool wedge_lower_alpha = false;
  bool shape_slot[LUMICE_SHAPE_SCALAR_COUNT] = {};
  bool axis[3] = {};              // zenith, azimuth, roll — one flag per AxisDist, the merge unit
  bool entry_proportion = false;  // the entry bar's Weight box is an InputFloat (in-flight copy);
                                  // the participation toggle is a button, no flag — same reasoning
                                  // as crystal type / filter action above
};
static PullAdoptedFlags g_pull_adopted;
// ImGui::GetFrameCount() at the last PullBuffersFromPool; ImGui's own counter rather than one of
// ours, so there is no second "which frame is it" to keep in step.
static int g_pull_generation = -1;

// Crystal modal: trackball state saved on open, restored on Cancel
static float g_saved_rotation[16];
static float g_saved_zoom;

// Crystal modal: mesh hash for edit buffer change detection
static int g_modal_mesh_hash = 0;
// Crystal modal: sample_seed the cached mesh was last built with. Paired with g_modal_mesh_hash to
// form a two-field rebuild gate (param OR seed changed) — kept separate from the param hash rather
// than XOR-merged, because distinct (hash, seed) pairs could collide to one int and drop a rebuild.
static unsigned long long g_modal_mesh_seed_built = kPreviewFixedSampleSeed;
// Crystal modal: preview lifecycle epoch. Bumped on every OpenEditModal / ResetModalState (the two
// "new preview session" boundaries) so the animation ticker resets its accumulated time + seed
// instead of carrying a stale value across sessions (see gui-state-governance: local static timers
// must be epoch-keyed, not bare timestamps).
static unsigned long long g_modal_preview_epoch = 0;

// Flag: the OpenPopup call must happen exactly once per modal open,
// on the frame following the EditRequest.
static bool g_pending_open = false;

// ============================================================
// Wedge angle presets for edit modal
// ============================================================

namespace {

// The presets, as Miller indices only. {1,0,-1,0} is deliberately absent: it is a PRISM face, not a
// pyramidal one, so the owner rules it unbuildable as a wedge angle — and "this side has no cone"
// is already said by setting the pyramid height to 0, which is what the old 90.000 row actually
// produced. {1,0,-1,3} takes its slot: a real cone face, and one the table did not otherwise reach.
constexpr struct {
  int h;
  int l;
} kWedgePresetIndices[] = {
  { 1, 1 },
  { 2, 1 },
  { 1, 3 },
  { 1, 2 },
};
constexpr int kWedgePresetCount = static_cast<int>(std::size(kWedgePresetIndices));

}  // namespace

// See edit_modals.hpp for the contract. The `storage_prefix` rule stated there is what makes this
// function reusable at all: SliderWithPresetEdit runs twice per frame — once for Upper A, once for
// Lower A — so a plain `static int` triple here would be one set of boxes shared by both rows, and
// what the user typed under Upper would silently reappear under Lower. ImGui's per-window state
// storage gives each caller its own copy for free, and keeps it across a close/reopen without any
// reset bookkeeping of ours.
CustomWedgeInputFeedback RenderMillerIndexInputRow(const char* storage_prefix, int* out_h, int* out_k, int* out_l) {
  constexpr float kIndexInputWidth = 46.0f;
  constexpr float kMessageWrapWidth = 260.0f;

  ImGuiStorage* storage = ImGui::GetStateStorage();
  char key_buf[96];
  auto slot_key = [&](const char* suffix) {
    std::snprintf(key_buf, sizeof(key_buf), "%s_custom_%s", storage_prefix, suffix);
    return ImGui::GetID(key_buf);
  };
  const ImGuiID h_key = slot_key("h");
  const ImGuiID k_key = slot_key("k");
  const ImGuiID l_key = slot_key("l");

  // {1,0,-1,1} is the first built-in preset, so the row opens on a triple that already converts —
  // the angle line below is never blank on the first frame, and the user edits from a worked
  // example rather than from zeros that read as an error.
  int h = storage->GetInt(h_key, 1);
  int k = storage->GetInt(k_key, 0);
  int l = storage->GetInt(l_key, 1);

  ImGui::TextUnformatted("Custom {h,k,i,l}");

  bool edited = false;
  // step = 0 suppresses InputInt's -/+ buttons: four of those would be wider than the popup and
  // the boxes are typed into, not stepped through.
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_h", &h, 0, 0);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_k", &k, 0, 0);
  ImGui::SameLine();
  // i is shown, never typed. It is the redundant Miller-Bravais index, defined as -(h+k) — the C
  // API says so and refuses to accept it for exactly that reason, since a passed i can contradict
  // the other two. Displaying the derived value keeps the four-index notation the preset labels
  // use while leaving no state in which i disagrees with h and k.
  int i_derived = -(h + k);
  ImGui::BeginDisabled();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  ImGui::InputInt("##custom_wedge_i", &i_derived, 0, 0);
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_l", &l, 0, 0);

  if (edited) {
    storage->SetInt(h_key, h);
    storage->SetInt(k_key, k);
    storage->SetInt(l_key, l);
  }

  const CustomWedgeInputFeedback fb = EvaluateCustomWedgeInput(h, k, l);

  // Grade the whole block by what the verdict is, per gui/semantic_colors.hpp's three grades:
  // VALID is the good answer, INVALID is an error, and NO_CONE / INCOMPLETE are neither — they are
  // well-formed input this particular field cannot carry, which is what the warning grade is for.
  const ImVec4 grade = (fb.state == LUMICE_MILLER_VALID)   ? GoodTextColor() :
                       (fb.state == LUMICE_MILLER_INVALID) ? DestructiveTextColor() :
                                                             WarningTextColor();

  // Live preview: recomputed every frame from whatever is in the boxes right now, and deliberately
  // NOT written to *value — seeing an angle and choosing it are two separate acts, so a triple
  // being typed through cannot leave a half-finished number in the crystal.
  if (fb.state == LUMICE_MILLER_VALID || fb.state == LUMICE_MILLER_NO_CONE) {
    ImGui::TextColored(grade, "= %.3f\xc2\xb0", static_cast<double>(fb.angle_deg));
  } else {
    ImGui::TextColored(grade, "= --");
  }

  if (!fb.message.empty()) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + UiPx(kMessageWrapWidth));
    ImGui::PushStyleColor(ImGuiCol_Text, grade);
    ImGui::TextUnformatted(fb.message.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
  }

  *out_h = h;
  *out_k = k;
  *out_l = l;
  return fb;
}

namespace {

// The custom Miller-index row at the bottom of the wedge-angle dropdown: the shared input row above,
// plus the one thing that is specific to this caller — an Apply button that writes the converted
// angle into `*value`. Returns true on the frame the user applies one.
bool RenderCustomWedgeInput(const char* popup_id, float* value) {
  int h = 0;
  int k = 0;
  int l = 0;
  const CustomWedgeInputFeedback fb = RenderMillerIndexInputRow(popup_id, &h, &k, &l);

  bool applied = false;
  ImGui::BeginDisabled(!fb.can_apply);
  if (ImGui::Button("Apply##custom_wedge")) {
    *value = fb.angle_deg;
    applied = true;
    // A Selectable inside a popup closes it by itself; a Button does not. Without this the angle
    // lands but the popup stays put, which reads as nothing having happened.
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
  return applied;
}

// Render a slider + input + preset dropdown for wedge angle.
// Edit-buffer context: cannot call MarkDirty internally, so this is a standalone impl.
// `trailing_label = false` (table-cell mode): mirrors SliderWithInput's switch — omit the
// trailing text label and drop kLabelColWidth from the width so the [slider][input][▼] group
// fills the whole table cell (the field name lives in the Parameter column instead).
// `reload_active_input`: true on a frame `*value` was replaced from outside the widgets (the edit
// modal's pull from the pool) — see panels.hpp ReloadInputTextIfActive.
// `focus_input_now`: give the input box the keyboard this frame — same contract as
// SliderWithInput's parameter of that name (panels.hpp), for the same reason: only the function
// submitting the box can put the SetKeyboardFocusHere(0) immediately before it.
//
// The input box's id, "##<label>_input", is the same rule FormatSliderInputId (panels.cpp) applies
// to SliderWithInput's box, so a caller reasoning about either kind of row derives it the same way.
static void FormatPresetEditInputId(const char* label, char* input_id, size_t input_id_size) {
  snprintf(input_id, input_id_size, "##%s_input", label);
}

bool SliderWithPresetEdit(const char* label, float* value, float min_val, float max_val, const char* fmt,
                          SliderScale scale, const WedgePreset* presets, int preset_count, bool trailing_label = true,
                          bool reload_active_input = false, bool focus_input_now = false) {
  char display_buf[64];
  char slider_id[64];
  char input_id[64];
  constexpr float kArrowBtnWidth = 20.0f;
  float input_w = UiPx(kInputWidth) - UiPx(kArrowBtnWidth);

  const char* hash_pos = strstr(label, "##");
  if (hash_pos) {
    auto len = static_cast<size_t>(hash_pos - label);
    if (len >= sizeof(display_buf))
      len = sizeof(display_buf) - 1;
    memcpy(display_buf, label, len);
    display_buf[len] = '\0';
  } else {
    snprintf(display_buf, sizeof(display_buf), "%s", label);
  }
  snprintf(slider_id, sizeof(slider_id), "##%s_slider", label);
  FormatPresetEditInputId(label, input_id, sizeof(input_id));

  float spacing = ImGui::GetStyle().ItemSpacing.x;
  float avail_w = ImGui::GetContentRegionAvail().x;
  // mirrors PrepareSliderLayout: reserve the label column + the slider->input spacing + the
  // input->label gap (LabelColumnGapX(), see panels.hpp) with a trailing label; without it, still
  // reserve the one slider->input spacing (SameLine at the input below adds it) — omitting it
  // overflows the cell by one ItemSpacing.x and clips the arrow.
  float slider_w = trailing_label ? (avail_w - UiPx(kInputWidth) - UiPx(kLabelColWidth) - spacing - LabelColumnGapX()) :
                                    (avail_w - UiPx(kInputWidth) - spacing);
  if (slider_w < UiPx(40.0f))
    slider_w = UiPx(40.0f);

  bool changed = false;

  ImGui::PushItemWidth(slider_w);
  // ImGuiSliderFlags_NoInput: see panels.cpp::RenderNonlinearSlider for rationale.
  if (scale == SliderScale::kSqrt && min_val >= 0.0f) {
    float sqrt_val = std::sqrt(std::max(*value, 0.0f));
    float sqrt_max = std::sqrt(max_val);
    if (ImGui::SliderFloat(slider_id, &sqrt_val, 0.0f, sqrt_max, "", ImGuiSliderFlags_NoInput)) {
      *value = sqrt_val * sqrt_val;
      changed = true;
    }
  } else {
    changed |= ImGui::SliderFloat(slider_id, value, min_val, max_val, fmt, ImGuiSliderFlags_NoInput);
  }
  ImGui::PopItemWidth();

  ImGui::SameLine();
  ImGui::PushItemWidth(input_w);
  if (reload_active_input) {
    ReloadInputTextIfActive(ImGui::GetID(input_id));
  }
  if (focus_input_now) {
    ImGui::SetKeyboardFocusHere(0);  // 0 = the very next item, which is this box; never a count
  }
  changed |= ImGui::InputFloat(input_id, value, 0, 0, fmt);
  ImGui::PopItemWidth();

  char popup_id[64];
  snprintf(popup_id, sizeof(popup_id), "##%s_presets", label);
  ImGui::SameLine(0, 0);
  char arrow_id[64];
  snprintf(arrow_id, sizeof(arrow_id), "##%s_arrow", label);
  if (ImGui::ArrowButton(arrow_id, ImGuiDir_Down)) {
    ImGui::OpenPopup(popup_id);
  }
  // Same detached-modal contract as the native combos (see SetNextComboPopupTopMost): whenever
  // this popup does not fit its host window's viewport, Begin late-creates its own OS viewport
  // (imgui.cpp:7794-7806 of v1.91.8-docking) — which happens when the editor is dragged
  // partly outside the main window (it stops being merged into the main viewport at the same
  // containment test, imgui.cpp:15709) and this dropdown opens near an edge. Without the
  // WindowClass that new viewport carries no TopMost, so the popup's OS window lands at
  // NSNormalWindowLevel behind the detached editor's own TopMost window (RenderEditModals
  // arms it for Immediate mode) and the dropdown becomes invisible and unselectable.
  // Queued here, between OpenPopup and BeginPopup: both of BeginPopup's early-out paths clear
  // NextWindowData, so the class is consumed or dropped within this statement pair and cannot
  // leak into an unrelated window on frames where the popup stays closed.
  SetNextComboPopupTopMost();
  if (ImGui::BeginPopup(popup_id)) {
    for (int i = 0; i < preset_count; i++) {
      bool selected = std::abs(*value - presets[i].value) < 0.05f;
      if (ImGui::Selectable(presets[i].label, selected)) {
        *value = presets[i].value;
        changed = true;
      }
    }
    ImGui::Separator();
    changed |= RenderCustomWedgeInput(popup_id, value);
    ImGui::EndPopup();
  }

  *value = std::clamp(*value, min_val, max_val);

  if (trailing_label) {
    // Same gap as the width formula above reserved. A bare SameLine() would use ItemSpacing.x and
    // land this label a few pixels off the column every other trailing label sits in.
    ImGui::SameLine(0.0f, LabelColumnGapX());
    ImGui::TextUnformatted(display_buf);
  }
  return changed;
}

}  // namespace

std::string FormatMillerIndices(int h, int k, int l) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "{%d,%d,%d,%d}", h, k, -(h + k), l);
  return buf;
}

std::string FormatWedgePresetLabel(int h, int l, float angle_deg) {
  char buf[64];
  // Precision must match the fmt SliderWithPresetEdit is called with (currently "%.3f"), so the
  // number in the dropdown and the number in the input box agree once a preset is picked. The
  // degree sign is written as its UTF-8 bytes; it is inside the default font's glyph range, unlike
  // an em dash (see EvaluateCustomWedgeInput's messages).
  std::snprintf(buf, sizeof(buf), "%s %.3f\xc2\xb0", FormatMillerIndices(h, 0, l).c_str(),
                static_cast<double>(angle_deg));
  return buf;
}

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

namespace {

// Fill one row from its indices. The angle and the label both come from this single conversion, so
// a row whose label disagrees with its value is not representable.
void FillWedgePresetRow(WedgePreset& row, int h, int l, float angle_deg) {
  row.h = h;
  row.l = l;
  row.value = angle_deg;
  const std::string label = FormatWedgePresetLabel(h, l, angle_deg);
  std::snprintf(row.label, sizeof(row.label), "%s", label.c_str());
}

}  // namespace

std::vector<WedgePreset> GetWedgePresets() {
  std::vector<WedgePreset> presets;
  presets.reserve(static_cast<size_t>(kWedgePresetCount) + GetUserWedgePresets().size());

  for (int i = 0; i < kWedgePresetCount; ++i) {
    const int h = kWedgePresetIndices[i].h;
    const int l = kWedgePresetIndices[i].l;
    LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
    float angle = 0.0f;
    const LUMICE_ErrorCode err = LUMICE_ConvertMillerIndexToWedgeAngle(h, 0, l, 3, &state, &angle, nullptr);
    // A built-in preset naming indices the owner will not build is a typo in the table above, not
    // a runtime condition: there is no user input on this path and nothing to degrade to. The
    // unit test is the defence that survives NDEBUG; this assert just fails it loudly and early
    // in a debug build. Both read the same table, so neither can be right while the other is not.
    assert(err == LUMICE_OK && state == LUMICE_MILLER_VALID && "built-in wedge preset must be buildable");
    (void)err;
    (void)state;
    presets.emplace_back();
    FillWedgePresetRow(presets.back(), h, l, angle);
  }

  // The user's saved shortcuts, appended — never substituted for the built-ins. If a factory value
  // is ever corrected again the user follows it, and no list can be emptied into an unusable state.
  for (const WedgeMillerTriple& triple : GetUserWedgePresets()) {
    LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
    float angle = 0.0f;
    (void)LUMICE_ConvertMillerIndexToWedgeAngle(triple.h, triple.k, triple.l, 3, &state, &angle, nullptr);
    if (state != LUMICE_MILLER_VALID) {
      // NOT the assert the built-in loop uses, and the difference is the point: these indices came
      // from a file a user can edit, so an unbuildable one is input rather than a typo in this
      // source. The load path (ParseWedgePresetOverrides) already drops them with a notice, which
      // makes this branch unreachable in practice — but "unreachable because another layer filters
      // it" is a reason to skip the row, not a reason to abort the process if that layer changes.
      //
      // It is also what makes the (h, l) de-duplication below sound: VALID implies k == 0, so a row
      // reaching it cannot be a distinct triple that merely shares h and l.
      continue;
    }
    // De-duplicate against everything already listed: the built-ins first (a file repeating a
    // factory row must not show it twice), then the surviving user rows against each other.
    const bool already_listed = std::any_of(
        presets.begin(), presets.end(), [&](const WedgePreset& row) { return row.h == triple.h && row.l == triple.l; });
    if (already_listed) {
      continue;
    }
    presets.emplace_back();
    FillWedgePresetRow(presets.back(), triple.h, triple.l, angle);
  }
  return presets;
}

namespace {

// The slots LUMICE_ConvertMillerIndexToWedgeAngle's out_invalid_index names, spelled out.
//
// The C API documents them as bare integers (0 = h, 1 = k, 2 = l, -1 = no single slot), so a
// mapping written against the literals would be three magic numbers whose meaning lives in another
// file's comment. Should the owner ever reorder them, a literal 1 here would keep compiling and
// start pointing the user at the wrong box; a name at least makes the coupling visible at the one
// place that depends on it.
constexpr int kMillerSlotH = 0;
constexpr int kMillerSlotK = 1;
constexpr int kMillerSlotL = 2;
constexpr int kMillerSlotNone = -1;

// The custom-input row always hands the owner all three indices: the boxes are integers, so there
// is no "half typed" state for it to report as LUMICE_MILLER_INCOMPLETE.
constexpr int kCustomWedgeProvidedCount = 3;

}  // namespace

CustomWedgeInputFeedback EvaluateCustomWedgeInput(int h, int k, int l) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = 0.0f;
  int invalid_index = kMillerSlotNone;
  // The one documented failure of this call is a NULL out-pointer, and both are addresses of
  // locals here, so there is no error path to translate. The locals are initialised above anyway,
  // which is what makes ignoring the code safe rather than merely convenient.
  (void)LUMICE_ConvertMillerIndexToWedgeAngle(h, k, l, kCustomWedgeProvidedCount, &state, &angle, &invalid_index);

  CustomWedgeInputFeedback fb;
  fb.state = state;
  fb.angle_deg = angle;
  fb.can_apply = (state == LUMICE_MILLER_VALID);

  // Everything below is a lookup on (state, invalid_index). No branch reads h, k or l.
  switch (state) {
    case LUMICE_MILLER_VALID:
      break;  // Nothing to say: the angle beside the boxes is the whole answer.
    case LUMICE_MILLER_NO_CONE:
      // Not an error, which is why the wording does not call it one. h = 0 is the owner's way of
      // saying "no pyramidal cap on this side", and a wedge angle is the wrong field to say it in:
      // the honest value is 0 degrees and this slider starts at 0.1.
      //
      // ASCII only, in this message and every one below. theme.cpp loads the body font without a
      // glyph range, so it gets ImGui's default one: Basic Latin plus Latin-1. The degree sign in
      // the angle line above is inside it; an em dash is not, and comes out as a "?" mid-sentence.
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
        case kMillerSlotH:
          fb.message = "h must not be negative.";
          break;
        case kMillerSlotK:
          fb.message =
              "k must be 0. A second-order pyramidal face is rotated off the prism edges, which is not a shape this "
              "crystal model can express.";
          break;
        case kMillerSlotL:
          fb.message = "l must not be negative.";
          break;
        default:
          // kMillerSlotNone. Deliberately names no box: both integers are well formed on their own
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

namespace {

// Build a SumOfProducts from the current row buffers. Each row's text is
// re-parsed via ParseSummandText (tolerant parser: invalid tokens are dropped
// so a mid-typing row still produces a coherent Factor vector).
SumOfProducts BuildSopFromRows(const std::vector<SummandRowBuf>& rows) {
  SumOfProducts out;
  out.reserve(rows.size());
  for (const auto& row : rows) {
    std::string text = row.text;
    auto factors = ParseSummandText(text);
    out.push_back(SummandText{ std::move(text), std::move(factors) });
  }
  return out;
}

// The one shape of "a fresh blank OR row". Every site that must uphold the editor's ≥1 row
// invariant (or reset to exactly one blank row) constructs it through here, so the shape never
// drifts between call sites. It only builds and appends the row: whether the caller clears the
// list or rewinds the uid counter first is that caller's own semantics.
void AppendBlankSummandRow() {
  SummandRowBuf row{};
  row.uid = g_next_summand_row_uid++;
  row.text[0] = '\0';
  g_summand_rows.push_back(row);
}

// Load an incoming SoP into the row buffers, resetting the uid counter. Always
// ensures at least one row exists (mirrors FilterConfig's ≥1 row invariant).
void SetRowsFromSop(const SumOfProducts& sop) {
  g_equiv_open.clear();
  g_equiv_flash.clear();
  g_equiv_reveal.clear();
  g_equiv_edit_uid = kNoSummandRowUid;
  g_equiv_picker = {};
  g_summand_rows.clear();
  g_next_summand_row_uid = 0;
  if (sop.empty()) {
    AppendBlankSummandRow();
    return;
  }
  for (const auto& s : sop) {
    SummandRowBuf row{};
    row.uid = g_next_summand_row_uid++;
    snprintf(row.text, sizeof(row.text), "%s", s.text.c_str());
    g_summand_rows.push_back(row);
  }
}

// The rows that would reach the pool: BuildSopFromRows with the blank / whitespace-only rows
// dropped. A blank row carries no predicate and must NOT lower to a match-all clause (which would
// make an OR filter a silent no-op, or under filter_out hide every ray — the black-render footgun);
// this generalizes the "empty ≡ no filter" UX from a single blank row to interior / extra blank
// rows in a multi-row SoP. Blank rows validate as kValid, so they never gate OK; stripping them
// here is the single point that keeps a forgotten empty row from corrupting the committed filter.
// The one definition of "what the buffer says", used by the commit AND by the dirty comparison —
// a blank row the user added is not a change to the filter, so it must not read as one.
SumOfProducts BuildCommittableSop(const std::vector<SummandRowBuf>& rows) {
  SumOfProducts sop = BuildSopFromRows(rows);
  sop.erase(
      std::remove_if(sop.begin(), sop.end(), [](const SummandText& s) { return TrimRaypathSegment(s.text).empty(); }),
      sop.end());
  return sop;
}

// The top-level fields of a filter (name / action / sym_*) as a FilterConfig whose `param` is the
// default (empty) SoP — the shape g_filter_top and its snapshot are held in, so operator== on the
// pair reduces to those fields.
FilterConfig TopFieldsOf(const FilterConfig& src) {
  FilterConfig out;
  out.name = src.name;
  out.action = src.action;
  out.sym_p = src.sym_p;
  out.sym_b = src.sym_b;
  out.sym_d = src.sym_d;
  return out;
}

// The Crystal tab's fields, compared WITHOUT the axis triple CrystalConfig also carries.
// g_crystal_buf.zenith/azimuth/roll are copies from open time that no widget ever edits (the Axis
// tab edits g_axis_buf), so CrystalConfig::operator== would report the Crystal tab dirty for an
// axis change that reached the pool from elsewhere. The field list is the one the pull merges.
bool CrystalTabFieldsEqual(const CrystalConfig& a, const CrystalConfig& b) {
  if (a.name != b.name || a.type != b.type || a.upper_alpha != b.upper_alpha || a.lower_alpha != b.lower_alpha) {
    return false;
  }
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; ++slot) {
    if (ShapeScalarAt(a, slot) != ShapeScalarAt(b, slot)) {
      return false;
    }
  }
  return true;
}

// Re-base every buffer's baseline on the pool as it is NOW (see the baseline note at the
// declarations). Used by OpenEditModal (the first baseline) and Unlink (a new pool slot underneath
// the same buffers). Does NOT touch the trackball save — that keeps its open-time value.
//
// The baseline is taken from the POOL, never copied from the buffers, because the two differ
// exactly when the difference matters: a row the commit gate refused (kIncomplete) is in the
// buffer and not in the pool, and a baseline copied from the buffer would read that row as
// "deleted externally" on the next pull and remove it from under the user.
//
// Any new edit-buffer field added in the future must be appended here, in PullBuffersFromPool AND
// in ApplyBuffersToEntry, to keep the baseline / pull / commit paths symmetric.
void SyncBaselineFromPool(const GuiState& state) {
  const int ly = g_modal_layer_idx;
  const int en = g_modal_entry_idx;
  if (ly < 0 || ly >= static_cast<int>(state.layers.size()) || en < 0 ||
      en >= static_cast<int>(state.layers[ly].entries.size())) {
    return;
  }
  const EntryCard& entry = state.layers[ly].entries[en];
  const CrystalConfig& pool_crystal = state.crystals[entry.crystal_id];
  g_crystal_buf_snapshot = pool_crystal;
  g_axis_buf_snapshot[0] = pool_crystal.zenith;
  g_axis_buf_snapshot[1] = pool_crystal.azimuth;
  g_axis_buf_snapshot[2] = pool_crystal.roll;
  g_axis_label_buf_snapshot = pool_crystal.axis_preset;
  const FilterConfig pool_filter = entry.filter_id.has_value() ? state.filters[*entry.filter_id] : FilterConfig{};
  g_filter_top_snapshot = TopFieldsOf(pool_filter);
  g_summand_rows_snapshot = pool_filter.param;
  g_filter_present_baseline = entry.filter_id.has_value();
  g_entry_buf_snapshot = { entry.proportion, entry.enabled };
}

// ---- The per-frame pull: pool → buffers, as a three-way merge ----
//
// The rule, per field (doc/gui/gui-state-governance.md §11): base = the value the buffer was last
// synced with the pool at, ours = the buffer, theirs = the pool now.
//   theirs == base             → the pool did not move; leave ours alone, dirty or not.
//   theirs != base, ours == base → ours is clean; adopt theirs. (Returns true: the caller may need
//                                  to reload a widget that is mid-edit on this field.)
//   theirs != base, ours != base → both moved; keep ours (the user's), and base still follows
//                                  theirs so the next frame compares against the pool as it is.
// One rule for both modes. Under Immediate the buffer is pushed every frame, so ours == base holds
// for everything but a row the commit gate refused, and an outside write is always adopted; under
// Staged the user's uncommitted fields are kept and the clean ones follow the document, which is
// what " *" means. The push→pull round trip is the third branch too: a frame after ours reached
// the pool, theirs == ours != base, and base catches up with nothing adopted.
template <typename T>
bool PullField(T& ours, T& base, const T& theirs) {
  if (theirs == base) {
    return false;
  }
  const bool was_clean = (ours == base);
  if (was_clean) {
    ours = theirs;
  }
  base = theirs;
  return was_clean;
}

// The same merge over the OR-row list, per row TEXT with multiplicity (a filter may hold two equal
// rows, and the pool keeps them). Rows are added or removed, never rewritten in place: an outside
// change to a row's text is a removal plus an addition, and a row the user has since edited no
// longer matches the removed text and so is kept — which is the "both moved → keep ours" branch
// in row form. Per text, with c = how many rows carry it:
//   c_theirs == c_base            → nothing;
//   c_ours != c_base              → the user touched this text; keep ours (also what stops a row
//                                   we pushed last frame from coming back as a second copy);
//   c_theirs > c_base             → append the difference, each as a new row with a fresh uid;
//   c_theirs < c_base             → drop the difference, first matching rows.
// Blank rows are the editor's affordance, not rows (BuildCommittableSop), and never take part;
// when the buffer holds nothing BUT blanks and the pool gains rows, the blanks give way to them,
// so a filter arriving on a filter-less entry shows as that filter and not as it plus an empty
// line. New rows get uids from the running counter, never a recycled one: an InputText whose id a
// removed blank row used to own may still be the active widget, and a new row under the same id
// would inherit its edit in flight (the leak RenderModalTabBar's per-entry scope exists to stop).
void PullSummandRows(const SumOfProducts& theirs) {
  const SumOfProducts& base = g_summand_rows_snapshot;
  if (theirs == base) {
    return;
  }
  std::unordered_map<std::string, int> c_base;
  std::unordered_map<std::string, int> c_theirs;
  std::unordered_map<std::string, int> c_ours;
  for (const SummandText& row : base) {
    ++c_base[row.text];
  }
  for (const SummandText& row : theirs) {
    ++c_theirs[row.text];
  }
  bool ours_all_blank = true;
  for (const SummandRowBuf& row : g_summand_rows) {
    if (TrimRaypathSegment(row.text).empty()) {
      continue;
    }
    ours_all_blank = false;
    ++c_ours[row.text];
  }
  const auto count_in = [](const std::unordered_map<std::string, int>& m, const std::string& text) {
    const auto it = m.find(text);
    return it == m.end() ? 0 : it->second;
  };
  // Walk theirs' texts then base's, each text once (the second walk skips what the first saw).
  std::vector<std::string> texts;
  for (const SummandText& row : theirs) {
    texts.push_back(row.text);
  }
  for (const SummandText& row : base) {
    texts.push_back(row.text);
  }
  std::sort(texts.begin(), texts.end());
  texts.erase(std::unique(texts.begin(), texts.end()), texts.end());
  for (const std::string& text : texts) {
    const int nb = count_in(c_base, text);
    const int nt = count_in(c_theirs, text);
    const int no = count_in(c_ours, text);
    if (nt == nb || no != nb) {
      continue;
    }
    if (nt > nb) {
      if (ours_all_blank) {
        g_summand_rows.clear();
        ours_all_blank = false;  // the affordance is gone; later additions append to real rows
      }
      for (int i = nb; i < nt; ++i) {
        SummandRowBuf row{};
        row.uid = g_next_summand_row_uid++;
        snprintf(row.text, sizeof(row.text), "%s", text.c_str());
        g_summand_rows.push_back(row);
      }
    } else {
      int to_drop = nb - nt;
      for (auto it = g_summand_rows.begin(); it != g_summand_rows.end() && to_drop > 0;) {
        if (text == it->text) {
          it = g_summand_rows.erase(it);
          --to_drop;
        } else {
          ++it;
        }
      }
    }
  }
  g_summand_rows_snapshot = theirs;
  if (g_summand_rows.empty()) {
    // The ≥1 row invariant SetRowsFromSop keeps: the editor always shows a line to type into.
    AppendBlankSummandRow();
  }
}

// Pull the pool into the buffers for this frame. Called once per frame from RenderEditModals,
// ABOVE the tab bar and independent of which tab is showing: the push (CommitAllBuffersImmediate)
// writes all three buffers back whether or not their tab is up, so the pull has to keep all three
// current or the push overwrites a slot the user is not even looking at. The indices are valid by
// the caller's guard.
void PullBuffersFromPool(GuiState& state) {
  const EntryCard& entry = state.layers[g_modal_layer_idx].entries[g_modal_entry_idx];
  const CrystalConfig& pool_crystal = state.crystals[entry.crystal_id];

  g_pull_adopted.crystal_name = PullField(g_crystal_buf.name, g_crystal_buf_snapshot.name, pool_crystal.name);
  PullField(g_crystal_buf.type, g_crystal_buf_snapshot.type, pool_crystal.type);
  g_pull_adopted.wedge_upper_alpha =
      PullField(g_crystal_buf.upper_alpha, g_crystal_buf_snapshot.upper_alpha, pool_crystal.upper_alpha);
  g_pull_adopted.wedge_lower_alpha =
      PullField(g_crystal_buf.lower_alpha, g_crystal_buf_snapshot.lower_alpha, pool_crystal.lower_alpha);
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; ++slot) {
    g_pull_adopted.shape_slot[slot] =
        PullField(ShapeScalarAt(g_crystal_buf, slot), ShapeScalarAt(g_crystal_buf_snapshot, slot),
                  ShapeScalarAt(pool_crystal, slot));
  }
  // The axis triple lives in g_axis_buf; g_crystal_buf's own copy is dead (CrystalTabFieldsEqual).
  // The label lives in g_axis_label_buf for the same reason. Neither enum/struct field carries an
  // in-flight text widget, so no pull-adopted flag is needed: the chips re-derive from the buffer
  // every frame.
  g_pull_adopted.axis[0] = PullField(g_axis_buf[0], g_axis_buf_snapshot[0], pool_crystal.zenith);
  g_pull_adopted.axis[1] = PullField(g_axis_buf[1], g_axis_buf_snapshot[1], pool_crystal.azimuth);
  g_pull_adopted.axis[2] = PullField(g_axis_buf[2], g_axis_buf_snapshot[2], pool_crystal.roll);
  PullField(g_axis_label_buf, g_axis_label_buf_snapshot, pool_crystal.axis_preset);

  const FilterConfig theirs_filter = entry.filter_id.has_value() ? state.filters[*entry.filter_id] : FilterConfig{};
  // Action and the symmetry bits are radio buttons / checkboxes (no edit in flight), and the
  // name has no widget in this modal at all, so none of these returns a flag anyone reads.
  PullField(g_filter_top.name, g_filter_top_snapshot.name, theirs_filter.name);
  PullField(g_filter_top.action, g_filter_top_snapshot.action, theirs_filter.action);
  PullField(g_filter_top.sym_p, g_filter_top_snapshot.sym_p, theirs_filter.sym_p);
  PullField(g_filter_top.sym_b, g_filter_top_snapshot.sym_b, theirs_filter.sym_b);
  PullField(g_filter_top.sym_d, g_filter_top_snapshot.sym_d, theirs_filter.sym_d);
  PullSummandRows(theirs_filter.param);
  g_filter_present_baseline = entry.filter_id.has_value();

  // Entry-private scalars: `theirs` is the entry itself (weight / participation are not part of
  // any pool slot — see the buffer declaration). The card's slider and toggle are the outside
  // writers the pull adopts from.
  g_pull_adopted.entry_proportion =
      PullField(g_entry_buf.proportion, g_entry_buf_snapshot.proportion, entry.proportion);
  PullField(g_entry_buf.enabled, g_entry_buf_snapshot.enabled, entry.enabled);

  g_pull_generation = ImGui::GetFrameCount();
}

}  // namespace

// ============================================================
// OpenEditModal — called from RenderLeftPanel on EditRequest
// ============================================================

void OpenEditModal(const EditRequest& req, GuiState& state) {
  if (req.target == EditTarget::kNone) {
    return;
  }

  // Validate index
  int ly = req.layer_idx;
  int en = req.entry_idx;
  if (ly < 0 || ly >= static_cast<int>(state.layers.size())) {
    return;
  }
  if (en < 0 || en >= static_cast<int>(state.layers[ly].entries.size())) {
    return;
  }

  // Adopt the saved editing-mode preference exactly at a real close→open boundary. The mode is a
  // property of the SESSION, not of the open call: a card click that re-binds an already-open
  // editor (Immediate mode routes cross-card requests through here; app_panels.cpp) must not
  // re-read the preference, and neither may the preference a Save publishes reach an editor that
  // is already open — Settings promises "editors opened afterwards". Pick completion reopens
  // through this same path after StartLinkPickMode genuinely closed the modal: a real boundary,
  // and it adopts like one. Document replacement is covered by construction: every reset reason
  // closes the modal (CloseEditModalOnDocumentReset), so the next open re-adopts whatever the
  // holder holds — and the holder is outside GuiState, so no reset can rewrite it.
  if (g_active_modal != ActiveModal::kOpen) {
    state.modal_immediate_mode = !GetEditEntryStagedModePreference();
  }

  auto& entry = state.layers[ly].entries[en];
  g_modal_layer_idx = ly;
  g_modal_entry_idx = en;

  // Initialize all three buffers (regardless of req.target) so any tab the user
  // switches to shows the entry's current values. Modal-level OK commits all
  // three atomically; Cancel discards all.
  //
  // Reallocation note: do NOT call state.crystals.reserve() here. External
  // callers may hold const references into the pool (e.g. tests that bind
  // `auto& cr = state.crystals[...]` across a modal-open boundary); growing
  // the vector would invalidate those. The modal's own reads below copy into
  // local buffers immediately, so no long-lived pool reference is needed.
  // Pick-mode push_back paths (Link / Unlink / Duplicate) happen *after* the
  // modal closes, when no external references are held.
  const CrystalConfig& src_crystal = state.crystals[entry.crystal_id];

  // Bug 2 fix: card-to-card switch must reset preview pose to the target
  // crystal's axis default. Compare crystal_id (not layer/entry index) so that
  // two linked entries backed by the same pool crystal don't spuriously reset
  // (their trackball history is meaningful shared state). Skip when opening
  // the same crystal_id we already had loaded — preserves the trackball state
  // for "close then re-open the same entry" flows and keeps this idempotent
  // relative to the existing pick-link-completion reset in app_panels.cpp:429.
  if (entry.crystal_id != g_modal_view_crystal_id) {
    ResetCrystalViewToRepresentative();
    g_modal_view_crystal_id = entry.crystal_id;
  }

  g_crystal_buf = src_crystal;
  g_axis_buf[0] = src_crystal.zenith;
  g_axis_buf[1] = src_crystal.azimuth;
  g_axis_buf[2] = src_crystal.roll;
  g_axis_label_buf = src_crystal.axis_preset;
  // Filter buffers (H5 sum-of-products): top-level shared fields (name / action
  // / sym_*) go into g_filter_top; per-row SoP text goes into g_summand_rows,
  // keyed by stable uid. A default-constructed FilterConfig states nothing — its
  // SoP is empty. The "no filter" case still opens with exactly one blank row,
  // but that row comes from SetRowsFromSop, which supplies one for an empty SoP:
  // the blank row is an editor affordance, not the model's default value. The
  // two were the same object back when the default was a 1-row empty-raypath
  // SoP, and reading them as one is how that shape came to be constructed in
  // places that meant "no filter" and got a match-all.
  const FilterConfig src = entry.filter_id.has_value() ? state.filters[*entry.filter_id] : FilterConfig{};
  g_filter_top = FilterConfig{};
  g_filter_top.name = src.name;
  g_filter_top.action = src.action;
  g_filter_top.sym_p = src.sym_p;
  g_filter_top.sym_b = src.sym_b;
  g_filter_top.sym_d = src.sym_d;
  // A new editor session (including a card-to-card switch in Immediate mode): any parked keyboard
  // focus request belonged to the previous target.
  ClearSummandKeyboardSession();
  SetRowsFromSop(src.param);
  g_filter_remove_intent = false;
  // Entry-private scalars (weight / participation) — the entry bar's buffers. Copied from the
  // entry itself, not from any pool slot; the baseline below pins the snapshot to the same values.
  g_entry_buf = { entry.proportion, entry.enabled };
  // The first baseline (Crystal/Axis/Filter + filter presence) — the buffers were just copied
  // from the pool, so buffer == baseline == pool on this frame. Trackball save is initialized
  // separately below — it is Open-time state, not a baseline.
  SyncBaselineFromPool(state);

  // Save trackball state for Cancel restoration
  std::memcpy(g_saved_rotation, g_crystal_rotation, sizeof(g_saved_rotation));
  g_saved_zoom = g_crystal_zoom;
  g_modal_mesh_hash = 0;    // Force mesh update on first frame
  g_modal_preview_epoch++;  // New preview session: reset the animation ticker (epoch-keyed)

  switch (req.target) {
    case EditTarget::kCrystal:
      g_active_tab = ActiveTab::kCrystal;
      break;
    case EditTarget::kAxis:
      g_active_tab = ActiveTab::kAxis;
      break;
    case EditTarget::kFilter:
      g_active_tab = ActiveTab::kFilter;
      break;
    default:
      return;
  }

  g_active_modal = ActiveModal::kOpen;
  g_pending_open = true;
  g_pending_tab_select = true;
}


// ============================================================
// Crystal Modal
// ============================================================

static void HandleCrystalPreviewInteraction(bool hovered, bool active) {
  ImGuiIO& io = ImGui::GetIO();
  if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    ApplyTrackballRotation(io.MouseDelta.x, io.MouseDelta.y);
  }
  if (hovered) {
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    if (io.MouseWheel != 0.0f) {
      g_crystal_zoom *= (1.0f - io.MouseWheel * 0.1f);
      g_crystal_zoom = std::max(0.5f, std::min(10.0f, g_crystal_zoom));
    }
  }
}

// Constant: 3D preview image size in the Compact layout's top pane. WindowPadding is applied by the
// surrounding child; see the dynamic child-size computation in RenderEditModals. The Expanded
// layout does not use it: there the image size is derived (RenderModalTwoColumn).
constexpr float kModalPreviewImageSize = 320.0f;

// Height reserved under the preview's tool row for the summary line (FormatCrystalPreviewSummary):
// the Spacing before it, two wrapped lines (a wrapped line advances by the font size alone, with no
// ItemSpacing between lines), and the ItemSpacing after it. Always two lines, whether this frame's
// text takes one or two — RenderCrystalPreviewPane pads a one-line summary up to this — so neither
// layout's height formula moves from frame to frame as the user edits. Two
// consumers, and they must spend the SAME amount: Compact adds it to the top pane's height
// (kPreviewChildHeight in RenderEditModals); Expanded takes it out of the derived image size and
// adds it back in the column budget (RenderModalTwoColumn), so the Crystal header stays level
// with the Filter header — test_edit_modal.cpp's alignment case is what goes red if the two
// ever stop agreeing.
static float PreviewSummaryReservedHeight() {
  return 2.0f * ImGui::GetTextLineHeight() + 2.0f * ImGui::GetStyle().ItemSpacing.y;
}

// Advances (or resets, on a new epoch) the preview animation ticker and returns the sample_seed to
// build this frame. Kept separate from RenderCrystalPreviewPane so the render function stays focused
// on rendering. When has_random is false the seed is pinned to kPreviewFixedSampleSeed and the
// accumulator is held at 0, so the caller's rebuild gate degenerates to a pure param comparison —
// byte-for-byte the pre-animation behavior (the "static when no randomization" contract). Uses
// ImGui::GetIO().DeltaTime (overridden to a constant under gui_test --fixed-dt) rather than a raw
// wall clock, so tests can cross a tick deterministically with Yield(N) in the fast fixed-dt pool.
static unsigned long long AdvancePreviewAnimSeed(bool has_random) {
  static unsigned long long s_anim_epoch = 0;
  static float s_anim_accum_s = 0.0f;
  static unsigned long long s_anim_seed = kPreviewFixedSampleSeed;
  if (s_anim_epoch != g_modal_preview_epoch) {
    s_anim_epoch = g_modal_preview_epoch;
    s_anim_accum_s = 0.0f;
    s_anim_seed = kPreviewFixedSampleSeed;
  }
  if (!has_random) {
    s_anim_accum_s = 0.0f;
    s_anim_seed = kPreviewFixedSampleSeed;
    return s_anim_seed;
  }
  s_anim_accum_s += ImGui::GetIO().DeltaTime;
  constexpr float kIntervalS = static_cast<float>(kCrystalPreviewAnimIntervalMs) / 1000.0f;
  if (s_anim_accum_s >= kIntervalS) {
    s_anim_accum_s -= kIntervalS;
    s_anim_seed++;
  }
  return s_anim_seed;
}

// Render the persistent crystal preview pane (3D image + drag interaction +
// style selector + reset view). Called from the left BeginChild during modal
// rendering so the preview stays visible across Crystal / Axis / Filter tabs.
// `preview_px`: the image's on-screen edge, already scaled. The FBO behind it stays 512²
// (main.cpp), so past ~1.6x the draw catches up with the texture and the supersampling margin is
// spent. Compact passes UiPx(kModalPreviewImageSize); Expanded derives it (RenderModalTwoColumn).
// `label` is the crystal's STORED axis label, passed by the caller (the modal shows what is being
// edited); it is not re-derived from `axis`, whose values the user may have moved off it.
std::string FormatCrystalPreviewSummaryBody(const CrystalConfig& crystal, const AxisDist axis[3]) {
  std::string out = " · zenith ";
  out += FormatAxisDistCell(axis[0]);
  out += " · ";
  out += CrystalTypeName(crystal.type);
  for (const HeightScalarField& field : HeightScalarFieldsForCrystal(crystal)) {
    out += " · ";
    out += kShapeScalarLabels[field.slot];
    out += " ";
    out += FormatShapeDistCell(*field.dist, field.slot);
  }
  return out;
}

std::string FormatCrystalPreviewSummary(const CrystalConfig& crystal, const AxisDist axis[3], AxisPreset label) {
  return std::string(AxisPresetLabel(label)) + FormatCrystalPreviewSummaryBody(crystal, axis);
}

static void RenderCrystalPreviewPane(GuiState& /*state*/, float preview_px) {
  auto& cr = g_crystal_buf;

  // Advance the animation ticker; a randomized shape re-samples every tick, an unrandomized one
  // stays pinned to kPreviewFixedSampleSeed (static preview).
  const bool has_random = HasActiveShapeRandomization(cr);
  const unsigned long long sample_seed = AdvancePreviewAnimSeed(has_random);

  // Rebuild gate: param OR seed changed (two fields compared separately, not merged into one hash —
  // XOR-merge could collide distinct (hash, seed) pairs and drop a rebuild). When !has_random the
  // seed is constant, so this reduces to the original param-only comparison.
  int hash = CrystalParamHash(cr);
  if (hash != g_modal_mesh_hash || sample_seed != g_modal_mesh_seed_built) {
    int result = BuildAndUploadCrystalMesh(cr, sample_seed);
    if (result != 0) {
      g_modal_mesh_hash = result;
      g_modal_mesh_seed_built = sample_seed;
    }
  }

  // Render to FBO (F8: only caller of g_crystal_renderer.Render in production;
  // no double-write with panels.cpp / thumbnail_cache.cpp).
  auto crystal_style = static_cast<CrystalStyle>(g_crystal_style);
  const auto portrait = ComputeEulerPortrait(g_axis_buf);
  float render_rotation[16];
  ComposeCrystalPreviewRotation(g_crystal_rotation, portrait.physical_rotation, render_rotation);
  // Equivalent to model=R, view=tilt*O, retaining the renderer's native camera.
  g_crystal_renderer.Render(render_rotation, g_crystal_zoom, crystal_style);

  // -- 3D Preview (horizontally centered inside the left pane) --
  auto tex_id = static_cast<ImTextureID>(g_crystal_renderer.GetTextureId());
  float avail_w = ImGui::GetContentRegionAvail().x;
  float offset_x = (avail_w - preview_px) * 0.5f;
  if (offset_x > 0.0f) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offset_x);
  }
  ImVec2 preview_pos = ImGui::GetCursorScreenPos();
  ImGui::Image(tex_id, ImVec2(preview_px, preview_px), ImVec2(0, 1), ImVec2(1, 0));

  DrawAxisGizmo(portrait, g_crystal_rotation, g_crystal_zoom, GetLastCrystalMesh(), preview_pos,
                ImVec2(preview_px, preview_px), ImGui::GetWindowDrawList());

  // Face-number overlay: use the same rotation/zoom/size used by the GL render
  // pass above so screen coords align pixel-for-pixel with the FBO texture.
  if (const auto* m = GetLastCrystalMesh(); m != nullptr) {
    float mvp[16];
    CrystalRenderer::ComputeMvp(render_rotation, g_crystal_zoom, static_cast<int>(preview_px),
                                static_cast<int>(preview_px), mvp);
    DrawFaceNumberOverlay(m, render_rotation, mvp, g_crystal_zoom, preview_pos, ImVec2(preview_px, preview_px),
                          ImGui::GetWindowDrawList(), crystal_style);
  }

  // Overlay InvisibleButton to consume mouse clicks and prevent modal window drag.
  ImGui::SetCursorScreenPos(preview_pos);
  ImGui::InvisibleButton("##modal_preview_interact", ImVec2(preview_px, preview_px));
  HandleCrystalPreviewInteraction(ImGui::IsItemHovered(), ImGui::IsItemActive());

  // Style combo + Reset View (single row — Combo / SameLine / SmallButton).
  // SetNextComboPopupTopMost: see RenderAxisModal for rationale (combo popups
  // need same NSWindow level as the detached modal viewport).
  ImGui::PushItemWidth(UiPx(120.0f));
  SetNextComboPopupTopMost();
  ImGui::Combo("##ModalCrystalStyle", &g_crystal_style, kCrystalStyleNames, kCrystalStyleCount);
  ImGui::PopItemWidth();
  ImGui::SameLine();
  if (ImGui::SmallButton("Reset View##modal")) {
    // Reset observation only; the live parameter buffers still determine R.
    ResetCrystalViewToRepresentative();
  }
  ImGui::SameLine();
  Checkbox("Axes", &g_crystal_axes);

  // The state summary, from the edit buffers (what is being edited, not what the pool holds), so
  // it follows every slider before OK. Wrapped to the pane, and always exactly
  // PreviewSummaryReservedHeight() tall: a one-line summary is padded to two lines' worth, because
  // the caller has already budgeted that much and the Expanded header alignment depends on it.
  //
  // Drawn in segments rather than one TextDisabled: the label prefix, then the out-of-domain badge
  // between it and the body when the buffers have drifted from the label, then the body. The badge
  // lives here — the one line in the modal that shows the label AND the parameters together, with
  // a budgeted height in both layouts — rather than at the chip row's end, where neither layout's
  // width left it visible. It reads the edit buffers too, so it lights while the user is still
  // editing. A Selectable rather than plain text — text registers no item, so the badge could be
  // neither explained on hover nor asserted by a test (defaults_panel's RenderNoteCell is the same
  // move); the size is pinned to the glyph and the text colour is pushed explicitly, so the
  // visible pixels are the warning-coloured glyph.
  //
  // The body's FIRST line is wrapped by hand. A Text item carries one wrap width for every line it
  // renders, so a body item starting mid-line would wrap ALL of its lines at the first line's
  // remainder — measured, the worst-case summary loses ~63 px that way and spills onto a clipped
  // third line even though the pane's own wrap fits it in two. Splitting the body at the first
  // line's break (the font's own word-wrap answer, the function RenderTextWrapped itself drives)
  // keeps the pre-badge wrap semantics: a short first line, then full-width lines. The body opens
  // with " · ", so the joined run reads exactly like the one string this used to be, and with the
  // badge absent the line is pixel-identical to the old single TextDisabled draw.
  const float summary_top_y = ImGui::GetCursorPosY();
  ImGui::Spacing();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
  ImGui::TextDisabled("%s", AxisPresetLabel(g_axis_label_buf));
  if (AxisLabelOutOfDomain(g_axis_label_buf, g_axis_buf[0], g_axis_buf[1], g_axis_buf[2])) {
    // Zero-width joins rather than SameLine's ItemSpacing.x gap: this line is budgeted at two
    // wrapped lines in both layouts, and the worst-case summary has no 16 px of margin to spend
    // on two gaps (measured: the default gap wraps it onto a third line, which the pane clips).
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, WarningTextColor());
    const std::string badge_id = ICON_FA_TRIANGLE_EXCLAMATION "###axis_label_mismatch";
    // Height pinned to the text line height as well: the icon font's own line is a couple of px
    // taller than the text's, and the summary's two-line budget counts text lines (measured, the
    // icon's natural height alone pushed the wrapped height 2 px past it).
    ImGui::Selectable(badge_id.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups,
                      ImVec2(ImGui::CalcTextSize(ICON_FA_TRIANGLE_EXCLAMATION).x, ImGui::GetTextLineHeight()));
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip("%s", FormatAxisLabelMismatchTooltip(g_axis_label_buf, g_axis_buf[0], g_axis_buf[1],
                                                             g_axis_buf[2], DescribeAxisPresetDomain(g_axis_label_buf))
                                  .c_str());
    }
  }
  const std::string body = FormatCrystalPreviewSummaryBody(g_crystal_buf, g_axis_buf);
  ImGui::SameLine(0.0f, 0.0f);
  const float line1_tail_w = ImGui::GetContentRegionAvail().x;
  ImFont* font = ImGui::GetFont();
  const char* body_begin = body.c_str();
  const char* body_end = body_begin + body.size();
  const char* break1 =
      font->CalcWordWrapPositionA(ImGui::GetFontSize() / font->FontSize, body_begin, body_end, line1_tail_w);
  if (break1 == body_end) {
    ImGui::TextDisabled("%s", body_begin);
    ImGui::PopTextWrapPos();
  } else {
    ImGui::TextDisabled("%.*s", static_cast<int>(break1 - body_begin), body_begin);
    ImGui::PopTextWrapPos();
    // The remainder flows from the new line's start, so its wrap width is the pane's full width.
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
    ImGui::TextDisabled("%s", break1);
    ImGui::PopTextWrapPos();
    // A wrapped line inside one Text item advances by the font size alone, but the item boundary
    // this split introduced pays an ItemSpacing.y between the two halves. Give it back, so the
    // line's height arithmetic stays the pre-badge one (measured, keeping it pushed the wrapped
    // height 2 px past the two-line budget).
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y);
  }
  // Real cursor advance at the real wrap width, before the pad-up-to-budget logic below can hide a
  // genuine overrun by forcing the cursor back down to summary_bottom_y.
  g_summary_measured_wrapped_height = ImGui::GetCursorPosY() - summary_top_y;
  const float summary_bottom_y = summary_top_y + PreviewSummaryReservedHeight();
  if (ImGui::GetCursorPosY() < summary_bottom_y) {
    // A zero-height item advances by ItemSpacing, so it is placed one ItemSpacing short of the end.
    ImGui::SetCursorPosY(summary_bottom_y - ImGui::GetStyle().ItemSpacing.y);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
  }
}

// Render a wedge-angle parameter (upper_alpha / lower_alpha) as one property-table row. These are
// structurally NOT randomizable (owner: "no need, don't do it"), so only the Parameter + Value
// columns are filled; the Sync / Rand / Spread columns are advanced but left BLANK. Blank here
// means "not applicable" — visually distinct from the greyed-but-present state a randomizable row
// shows when its Randomize checkbox is off. Advances all kShapeTableColumnCount columns.
// `ring`: the same column-major Tab ring the RenderShapeDistTableRow rows of this table are in
// (gui/table_focus_ring.hpp). This row is a member of its Value column only — it has no Spread
// box to register.
static bool RenderWedgeTableRow(const char* label, float* value, bool reload_active_input, TableFocusRing& ring) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();  // Parameter
  ShapeTableParamLabel(label);
  ImGui::TableNextColumn();  // Value — slider + input + preset dropdown, filling the cell.
  // Fetched fresh every frame this row paints: the list now carries the user's saved shortcuts, so
  // it can change between frames (see GetWedgePresets in edit_modals.hpp).
  const std::vector<WedgePreset> presets = GetWedgePresets();
  // Same shape as RenderShapeDistTableRow's Value column: the box's id derived in this ID scope
  // by the rule that names it, the [slider][box][▼] group taken out of ImGui's own Tab walk.
  char value_input_id[64];
  FormatPresetEditInputId(label, value_input_id, sizeof(value_input_id));
  const bool focus_value = ring.Register(RingColumn::kValue, ImGui::GetID(value_input_id));
  ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
  bool changed = SliderWithPresetEdit(label, value, 0.1f, 90.0f, "%.3f", SliderScale::kLinear, presets.data(),
                                      static_cast<int>(presets.size()),
                                      /*trailing_label=*/false, reload_active_input, focus_value);
  ImGui::PopItemFlag();
  // Wedge angles are non-randomizable: advance the remaining (kShapeTableColumnCount - content)
  // columns as intentionally-empty cells (Sync / Rand / Spread). Driven by the shared constant
  // rather than a hardcoded 3, so the blank count tracks any column-count change automatically —
  // kShapeTableColumnCount is load-bearing here, not just asserted in a comment. Empty (not skipped)
  // keeps the grid a rectangle and the headers aligned.
  constexpr int kWedgeContentColumns = 2;  // Parameter + Value
  for (int col = kWedgeContentColumns; col < kShapeTableColumnCount; ++col) {
    ImGui::TableNextColumn();
  }
  IM_ASSERT(ImGui::TableGetColumnIndex() + 1 == kShapeTableColumnCount &&
            "RenderWedgeTableRow must advance exactly kShapeTableColumnCount columns");
  return changed;
}

// Crystal tab body: type radio + a single shape-parameter property table + a zero-indent Face
// Distance collapsible section (also inside the table). Preview / style / reset live in the
// persistent left pane (see RenderCrystalPreviewPane) so they remain visible on Axis / Filter tabs.
static void RenderCrystalModal(GuiState& /*state*/) {
  auto& cr = g_crystal_buf;

  // -- Name --
  // CrystalConfig::name has been read and written by the document format since long before this
  // control existed, but nothing in the GUI ever set it, so every crystal created here was
  // nameless — and the Colours window, which addresses crystals by name, had nothing to show but a
  // pool index for all of them. This box is the missing half.
  //
  // No dirty / commit plumbing is needed for it: g_crystal_buf is a whole CrystalConfig held by
  // value, and CrystalConfig::operator== already compares `name`, so the existing snapshot-diff
  // picks the field up on both the staged and immediate paths.
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Name");
  ImGui::SameLine();
  {
    char name_buf[64];
    snprintf(name_buf, sizeof(name_buf), "%s", cr.name.c_str());
    if (g_pull_adopted.crystal_name) {
      ReloadInputTextIfActive(ImGui::GetID("##crystal_name"));
    }
    // The fill width leaves room for the joined help icon, so the row stays inside the column
    // (no horizontal scroll; the_sync_column_leaves_the_slider_room pins that).
    ImGui::SetNextItemWidth(-FLT_MIN - InfoIconAdvance());
    if (ImGui::InputTextWithHint("##crystal_name", "unnamed — shown as its pool id everywhere", name_buf,
                                 sizeof(name_buf))) {
      cr.name = name_buf;
    }
    InfoIcon("crystal_name_help",
             "A name for this crystal, shown on its card and wherever a colour class refers to it.\n"
             "Names need not be unique — the pool id stays visible alongside so two crystals sharing\n"
             "a name are still tellable apart.");
  }

  ImGui::Spacing();

  // -- Crystal type --
  int type_int = static_cast<int>(cr.type);
  if (ImGui::RadioButton("Prism##modal", &type_int, 0)) {
    cr.type = CrystalType::kPrism;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Pyramid##modal", &type_int, 1)) {
    cr.type = CrystalType::kPyramid;
  }

  ImGui::Spacing();

  // The Tab ring spans BOTH tables below (shape parameters and Face Distance): one BeginFrame
  // before the first, one EndFrame after the second, so Face Distance's boxes sort behind the
  // shape rows' in each column. The Name box and the type radios above are outside it on purpose.
  g_crystal_table_focus_ring.BeginFrame();

  // -- Shape parameters (property table) --
  // Every randomizable shape scalar is one RenderShapeDistTableRow (5 aligned columns:
  // Param | Value | Sync | Rand | Spread); the two Pyramid wedge angles are non-randomizable
  // RenderWedgeTableRow rows (Sync/Rand/Spread blank). See gui/slider_mapping.hpp for the
  // three-H-mapping conventions, and gui/shape_scalar_domain.hpp for each slot's actual range /
  // format / scale — the rows no longer restate them here. Column count is pinned to
  // kShapeTableColumnCount (panels.hpp) so the TableSetupColumn declarations and the
  // TableNextColumn sequences in the row helpers cannot drift (ImGui silently misaligns rather
  // than asserting on a mismatch).
  const ImGuiTableFlags kTableFlags =
      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;
  // Shared column setup: identical fixed widths in the main params table and the Face Distance table
  // below, so the 6 face rows line up column-for-column with the parameter rows. Value is the only
  // WidthStretch column, so a narrow table (Compact, or the Expanded layout's Crystal column,
  // which is narrower still) compresses the slider first rather than
  // clipping the fixed Sync/Rand/Spread cells.
  const auto setup_shape_columns = []() {
    ImGui::TableSetupColumn("Param", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeParamColWidth));
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    // Sync sits BEFORE Rand, not after Spread: sync is not a randomization sub-property. It forces
    // the final value of a geometric parameter to be shared, and works with randomization off just
    // as well as on — placing it after the Rand/Spread pair read as "a third knob of the randomizer".
    ImGui::TableSetupColumn("Sync", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSyncColWidth));
    ImGui::TableSetupColumn("Rand", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeRandColWidth));
    ImGui::TableSetupColumn("Spread", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSpreadColWidth));
  };

  if (ImGui::BeginTable("##shape_params", kShapeTableColumnCount, kTableFlags)) {
    setup_shape_columns();
    ImGui::TableHeadersRow();

    // Slots are named constants, never bare integers or field order — see the SLOT-ORDER TRAP note
    // on ShapeScalarAt (UPPER_H is slot 1, PRISM_H slot 2, the reverse of the rows' visual order).
    // Each row is handed this frame's pull verdict for its own field (g_pull_adopted), so a box
    // mid-edit on a value that just arrived from the pool reloads instead of writing the old
    // text back — see panels.hpp ReloadInputTextIfActive.
    if (cr.type == CrystalType::kPrism) {
      RenderShapeDistTableRow("Height##modal_cr", cr, LUMICE_SHAPE_SCALAR_HEIGHT,
                              g_pull_adopted.shape_slot[LUMICE_SHAPE_SCALAR_HEIGHT], g_crystal_table_focus_ring);
    } else {
      RenderShapeDistTableRow("Prism H##modal_cr", cr, LUMICE_SHAPE_SCALAR_PRISM_H,
                              g_pull_adopted.shape_slot[LUMICE_SHAPE_SCALAR_PRISM_H], g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Upper H##modal_cr", cr, LUMICE_SHAPE_SCALAR_UPPER_H,
                              g_pull_adopted.shape_slot[LUMICE_SHAPE_SCALAR_UPPER_H], g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Lower H##modal_cr", cr, LUMICE_SHAPE_SCALAR_LOWER_H,
                              g_pull_adopted.shape_slot[LUMICE_SHAPE_SCALAR_LOWER_H], g_crystal_table_focus_ring);
      RenderWedgeTableRow("Upper A##modal_cr", &cr.upper_alpha, g_pull_adopted.wedge_upper_alpha,
                          g_crystal_table_focus_ring);
      RenderWedgeTableRow("Lower A##modal_cr", &cr.lower_alpha, g_pull_adopted.wedge_lower_alpha,
                          g_crystal_table_focus_ring);
    }
    ImGui::EndTable();
  }

  // -- Face distance --
  // A full-width CollapsingHeader (OUTSIDE the table) instead of an in-table SpanAllColumns tree
  // node: inside a table the header label was clipped to the narrow Param cell and truncated "Face
  // Distance". The 6 faces then render in a SECOND table with the SAME column setup, so they still
  // line up column-for-column with the parameter rows above. Default-collapsed. Each face is an
  // independent RenderShapeDistTableRow — there is NO "broadcast to all faces" control (owner
  // rejected it), so the old unified/mixed-state machinery (and its self-contradiction warning) is
  // gone.
  if (ImGui::CollapsingHeader("Face Distance##modal")) {
    if (ImGui::BeginTable("##face_dist_params", kShapeTableColumnCount, kTableFlags)) {
      setup_shape_columns();  // no TableHeadersRow — the params table above already labels the columns
      for (int i = 0; i < 6; i++) {
        char label[32];
        snprintf(label, sizeof(label), "Face %d##modal_fd", i + 3);
        RenderShapeDistTableRow(label, cr, LUMICE_SHAPE_SCALAR_FACE_0 + i,
                                g_pull_adopted.shape_slot[LUMICE_SHAPE_SCALAR_FACE_0 + i], g_crystal_table_focus_ring);
      }
      ImGui::EndTable();
    }
  }
  g_crystal_table_focus_ring.EndFrame();

  // -- Reset All (Crystal tab) --
  // Resets shape parameters to defaults. Preserves type/name/axis (axis lives
  // in a sibling tab; the OK/Cancel atomicity contract still applies — Reset
  // All only mutates g_crystal_buf, OK commits, Cancel discards).
  ImGui::Spacing();
  if (ImGui::Button("Reset All##modal_cr", ImVec2(UiPx(120.0f), 0.0f))) {
    ResetCrystalShapeParams(cr);
  }

  // OK / Cancel handled at modal level (RenderEditModals).
}


// ============================================================
// Axis Modal
// ============================================================

// The preset table (AxisPresetEntry / kAxisPresets) moved to gui/axis_presets.hpp: the preset
// library panel and the override store read the same rows, and three copies of "what Column is"
// would be three chances for the modal's buttons and the panel's editor to disagree.

// This modal READS the preset library and never writes to it. It used to also carry a row of
// "Save this zenith std as the <preset> default" buttons — the reasoning being that a preset is
// not a GuiState field, so nothing in the session distinguishes "I want Column to mean 0.3 from
// now on" from "this one crystal happens to be 0.3", and the user therefore had to state that
// intent here. The conclusion that the intent is not inferable still holds; what changed is the
// answer to it. Rather than ask for the distinction at the point of confusion — inside a modal
// about ONE crystal, where a control that quietly edits a global library reads as a mistake —
// the product answers it by not inferring at all: presets are retuned where they are listed, in
// the defaults panel's preset library, and this modal stays a pure consumer of them.
static void RenderAxisModal(GuiState& state) {
  // Label row — six chips, all listed (Custom included). The highlighted one is the label
  // buffer's, with the palette's accent and lettered in the window background colour; both colours
  // are read back from the live style (AccentColor, ImGuiCol_WindowBg), so a different palette
  // moves them with it. The dark label is not decoration: the accent is a mid-luminance blue, and
  // the palette's light body text on it sits near 1.8:1, where the window background reaches about
  // 6:1. Hovered / Active are filled with the same accent so pointing at the selected chip does
  // not flip it back to unselected.
  //
  // A chip press is this row's single gesture — switch: the parameters currently in the buffers
  // are remembered under the label being left, the target label's memory loads (its definition
  // when nothing is remembered; a Custom target with neither renames only), the label follows,
  // and observation O resets to its default oblique view; R follows the resulting live triple.
  // The chip is a full context change. In contrast, parameter edits must not
  // move the pose is editing parameters, and that is still true). One gesture, one writer: the
  // sticky label never moves on its own, and pressing the already-highlighted chip does nothing.
  // (This row has carried two earlier semantics — "load definition" and "rename only"; both were
  // removed because a rename-only press read as "no reaction" in this modal, and a separate
  // load-only control spelled the chips' own words with different behavior.)
  const AxisPreset active = g_axis_label_buf;
  const ImVec4 active_color = AccentColor();
  const ImVec4 active_text_color = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);

  // One note, two hover homes: the caption and every chip below. The chips are the high-frequency
  // path, so the switch contract belongs where the pointer actually lands, not only on the small
  // print. This row stays tooltip-carried (not an info icon): the axis modal's width is pinned
  // (compact min == max) and the chip chain has no wrap path, so the icon's advance would clip
  // the trailing chip — the width-exact class the two-tier rule carves out.
  constexpr const char* kChipSwitchNote =
      "Switches to this label: remembers the current parameters under the one you leave, then "
      "loads this label's memory — or its definition when nothing is remembered. The preview "
      "view resets; the crystal pose follows the loaded parameters.";
  // Font pixels round independently of the scaled window/style; a vertical scrollbar can
  // consume the remaining slack. Budget the six gaps from live content width, not the modal's
  // nominal width. Text and button padding are already in window coordinates, so do not scale
  // them again. Flooring the gap prevents per-item pixel snapping from accumulating overflow.
  const ImGuiStyle& style = ImGui::GetStyle();
  float fixed_width = ImGui::CalcTextSize("Label:").x;
  for (const auto& entry : kAxisPresets) {
    fixed_width += ImGui::CalcTextSize(entry.label).x + 2.0f * style.FramePadding.x;
  }
  const float chip_gap =
      std::min(style.ItemSpacing.x, std::max(0.0f, std::floor((ImGui::GetContentRegionAvail().x - fixed_width) /
                                                              static_cast<float>(kAxisPresetCount))));
  ImGui::Text("Label:");
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("%s", kChipSwitchNote);
  }
  for (const auto& entry : kAxisPresets) {
    ImGui::SameLine(0.0f, chip_gap);
    bool highlighted = entry.id == active;
    if (highlighted) {
      ImGui::PushStyleColor(ImGuiCol_Button, active_color);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active_color);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, active_color);
      ImGui::PushStyleColor(ImGuiCol_Text, active_text_color);
    }
    // The ##axis_label_chip suffix keeps this row's buttons one addressable population for tests
    // and clicks; the visible label is the preset name alone.
    const std::string chip_id = std::string(entry.label) + "##axis_label_chip";
    if (ImGui::SmallButton(chip_id.c_str())) {
      if (entry.id != active) {
        const int crystal_id = AxisMemoryCrystalId(state);
        if (crystal_id >= 0) {
          const AxisTriple leaving = { g_axis_buf[0], g_axis_buf[1], g_axis_buf[2] };
          std::optional<AxisTriple> definition;
          if (entry.id != AxisPreset::kCustom) {
            definition = AxisTriple{ EffectiveAxisPresetDist(entry, AxisSlot::kZenith),
                                     EffectiveAxisPresetDist(entry, AxisSlot::kAzimuth),
                                     EffectiveAxisPresetDist(entry, AxisSlot::kRoll) };
          }
          AxisPresetMemorySlots& slots = g_axis_preset_memory[crystal_id];
          const AxisChipSwitch press = SwitchAxisChip(slots, active, leaving, entry.id, definition);
          if (press.loads) {
            g_axis_buf[0] = press.triple[0];
            g_axis_buf[1] = press.triple[1];
            g_axis_buf[2] = press.triple[2];
          }
          g_axis_label_buf = entry.id;
          ResetCrystalViewToRepresentative();
        }
      }
    }
    if (highlighted) {
      ImGui::PopStyleColor(4);
    }
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip("%s", kChipSwitchNote);
    }
  }

  ImGui::Separator();

  // Axis distribution controls (zenith: 0-180, azimuth: 0-360, roll: 0-360).
  // Return values intentionally ignored: modal operates on edit buffer, dirty state
  // is only committed on OK button press (not on each slider change).
  //
  // SetNextComboPopupTopMost() before each combo: see helper definition for
  // mechanism + maintainer rules. Cross-file contract assumption:
  // RenderAxisDist (panels.cpp) must not call Begin/BeginChild before its
  // internal Combo, otherwise the WindowClass we just queued would be consumed
  // prematurely by that intermediate Begin instead of the combo popup. Verified
  // for the current implementation; if RenderAxisDist is ever refactored to
  // wrap its body in BeginChild for layout purposes, this propagation will
  // silently break (popup regresses to layer=0).
  // Each row is handed this frame's pull verdict for its axis (g_pull_adopted) — see the same
  // note in RenderCrystalModal.
  AxisGizmoFocus hovered = AxisGizmoFocus::kNone, active_focus = AxisGizmoFocus::kNone;
  const char* names[] = { "Zenith", "Azimuth", "Roll" };
  for (int i = 0; i < 3; ++i) {
    SetNextComboPopupTopMost();
    ImGui::BeginGroup();
    const auto label_pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(label_pos.x + ImGui::CalcTextSize(names[i]).x + UiPx(9.0f),
                                                       label_pos.y + ImGui::GetTextLineHeight() * 0.5f),
                                                UiPx(3.0f), kAxisGizmoColors[i]);
    RenderAxisDist(names[i], g_axis_buf[i], 0.0f, i == 0 ? 180.0f : 360.0f, g_pull_adopted.axis[i]);
    ImGui::EndGroup();
    // EndGroup forwards activity from any contained widget (combo/slider/input).
    if (ImGui::IsItemHovered()) {
      hovered = static_cast<AxisGizmoFocus>(i);
    }
    if (ImGui::IsItemActive()) {
      active_focus = static_cast<AxisGizmoFocus>(i);
    }
    // BeginCombo's popup outlives its button's active id. Its id is derived from
    // that button by the pinned ImGui implementation, not from the popup window name.
    ImGui::PushID(names[i]);
    const auto popup_id = ImHashStr("##ComboPopup", 0, ImGui::GetID("##dist"));
    if (ImGui::IsPopupOpen(popup_id, ImGuiPopupFlags_None)) {
      active_focus = static_cast<AxisGizmoFocus>(i);
    }
    ImGui::PopID();
  }
  SetAxisGizmoFocus(active_focus != AxisGizmoFocus::kNone ? active_focus : hovered);

  // -- Reset All (Axis tab) --
  // Reloads the CURRENT label's definition into the three rows above, every axis through
  // EffectiveAxisPresetDist (the user's retuned values from the preset library where one is
  // stored). It is "pull this label's parameters back", nothing more: the label is not touched
  // (the chips are its only writer), the memory is not cleared, and observation O
  // is untouched. Physical pose R and the distribution arcs follow the new buffers.
  // Like the Crystal tab's Reset All, this action resets only the parameter group.
  // The old "Reset:" caption + Reload small button spelled one action
  // with two words, and was the axis tab's only style outlier). Sits directly under the parameter
  // rows on purpose: the control is where its effects land. (The row's earlier predecessor loaded
  // a preset's definition through a dropdown whose items repeated the chips' own words with a
  // different behavior; the chips' switch gesture covers that path, so the dropdown is gone.)
  ImGui::Spacing();
  const bool custom_label = active == AxisPreset::kCustom;
  if (custom_label) {
    ImGui::BeginDisabled();
  }
  if (ImGui::Button("Reset All##axis_reset", ImVec2(UiPx(120.0f), 0.0f))) {
    const auto& entry = AxisPresetEntryFor(active);
    g_axis_buf[0] = EffectiveAxisPresetDist(entry, AxisSlot::kZenith);
    g_axis_buf[1] = EffectiveAxisPresetDist(entry, AxisSlot::kAzimuth);
    g_axis_buf[2] = EffectiveAxisPresetDist(entry, AxisSlot::kRoll);
  }
  // AllowWhenDisabled so the Custom case can still say why its button is inert.
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("%s", custom_label ? "Custom has no definition to reset to." :
                                           "Resets this label's parameters to its definition (as retuned in the "
                                           "preset library). The label, the memory and the view are unchanged.");
  }
  if (custom_label) {
    ImGui::EndDisabled();
  }

  // OK / Cancel handled at modal level (RenderEditModals).
}


// ============================================================
// Filter Modal
// ============================================================

// Forward declaration — CurrentValidationKind() is defined in the anonymous
// namespace further down (next to ApplyBuffersToEntry). Single source of truth
// for "what crystal kind should the raypath validator use"; both this Filter
// sub-panel and the modal-level OK gate consume it.
namespace {
LUMICE_CrystalKind CurrentValidationKind();
}

// The three validation states are exactly the three semantic grades, so they take the shared muted
// fills from gui/semantic_colors.hpp rather than a private set. This function previously carried its
// own three literals, which is how a grade ends up with two owners that drift.
static ImVec4 ValidationFrameBgColor(LUMICE_RaypathValidationState state) {
  switch (state) {
    case LUMICE_RAYPATH_VALID:
      return GoodFillColor(0.5f);
    case LUMICE_RAYPATH_INCOMPLETE:
      return WarningFillColor(0.5f);
    case LUMICE_RAYPATH_INVALID:
      return DestructiveFillColor(0.5f);
  }
  return ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
}

// Destructive-button palette (delete/remove) lives in gui/destructive_style.hpp
// after task-color-window-controls-polish promoted the previously file-local copy
// so the spectrum-row / summand-row delete and the color-window class/ref delete
// share one source.

// Row-list editor for the sum-of-products (H5). Each row is one OR summand
// expressed in the small AND grammar (`3-5 & entry:2 & len:3-5`), validated
// with ValidateSummandText / ParseSummandText (raypath_segments.hpp). Stable
// per-row `uid` is baked into both the InputText and the delete-button IDs so
// removing a middle row cannot re-collide ImGui's internal id stack with a
// leftover buffer.
// The first face a valid row names that the crystal being edited can never have (its shape
// leaves the face no area) and that the filter's own P/B/D does not relabel onto a face it has, or
// 0 when there is none. The engine's own answer (LUMICE_CouldFilterMatchFace), asked of the live
// crystal buffer and checkbox state so the note follows edits as they are made.
static int FirstFaceTheCrystalLacks(const char* row_text, const LUMICE_CrystalParam& crystal, int symmetry) {
  for (const auto& factor : ParseSummandText(row_text)) {
    for (int face : FactorFaceNumbers(factor)) {
      // A number outside the hexagonal grammar's face domain (basal 1-2, prism 3-8, cone
      // 13-18/23-28 — the same domain core's band lookup assumes) names a face NO crystal can
      // have. The engine's CouldFilterMatchFace reads the number through the D6h element
      // algebra, whose band lookup is an internal invariant — it aborts rather than answer — so
      // the caller owes it a legal face, and the answer here is the face itself, without the
      // call. (The raypath-arithmetic engine this note used to ask predates that algebra and
      // multiplied any number through; the aborting band lookup is why the guard is needed.)
      const bool legal = face == 1 || face == 2 || (face >= 3 && face <= 8) || (face >= 13 && face <= 18) ||
                         (face >= 23 && face <= 28);
      if (!legal || LUMICE_CouldFilterMatchFace(&crystal, face, symmetry) == 0) {
        // face <= 0 can only reach !legal through a malformed EE token bailing to 0
        // downstream (ParseFaceNumberOrZero; a negative is impossible there — '-' is a
        // non-digit). "No crystal has face 0" is true, but 0 is also this function's
        // none-found sentinel, so returning it suppresses the caller's warning row below.
        // That suppression is the accepted worst case: text with a bail-to-0 token is what
        // the commit path's own validator rejects, so the note path loses a hint line, not
        // a commit — and misreporting the number (to keep the note visible) would be worse.
        return face;
      }
    }
  }
  return 0;
}

// Append the input queue's characters to a row buffer, UTF-8 encoded, clamped at the row's
// capacity. Called on delivery of the focus-handoff park: the chars would otherwise be dropped
// (no active box to consume them) or eaten (the box that just activated skips char processing
// while still clearing the queue). Appending — not replacing — is what makes the delivered text
// identical to the same keystrokes typed right after the handoff settles: an activation that
// recycles a previous editor's state skips the select-all, so later typing appends too. One
// ImWchar per codepoint — the queue carries UTF-16 units and surrogate pairs are not recombined
// here; row texts are the small AND grammar, ASCII in practice.
void AppendCharsToRowBuffer(char* row_text, const ImVector<ImWchar>& chars) {
  size_t used = std::strlen(row_text);
  for (const ImWchar c : chars) {
    if (c == 0) {
      continue;
    }
    char utf8[5];
    const char* encoded = ImTextCharToUtf8(utf8, static_cast<unsigned int>(c));
    const size_t len = std::strlen(encoded);
    if (used + len + 1 > kSummandRowBufSize) {
      break;
    }
    std::memcpy(row_text + used, encoded, len);
    used += len;
  }
  row_text[used] = '\0';
}

// The Tab half of the crossing's keyboard ownership. Two call sites, one authoritative body: the
// Compact pane child ahead of its tab bar (RenderEditModals) and the Expanded filter child ahead
// of its row list (RenderModalTwoColumn) — each inside the window whose items the re-issued
// request must score, before that window's first candidate submits. Navigation is the user's
// gesture and outranks the auto-focus: the crossing ends, the keystrokes already accepted into it
// land in the target row, and the user's Tab proceeds — re-issued in the anchored form, for two
// reasons. First, nav's own request (created at this frame's start, in its init mode when no
// editor is active) scores the transaction's own target as its result and would re-activate the
// very row being tabbed away from. Second, the scoring anchor is the item matching g.NavId, which
// during the crossing may still be the pre-handoff row — a Tab on the first crossing frame would
// then navigate from the SOURCE while the same Tab at the activation boundary or after settling
// navigates from the TARGET. Anchoring on the transaction's logical target makes the destination
// identical at every stage. In Compact, running ahead of the tab bar also keeps the full
// candidate set scoreable, so backward tabbing can still reach the tab headers ahead of the list
// instead of wrapping past them; Expanded has no tab bar, and its filter child's top is the same
// "nav window of the rows, ahead of every candidate" point.
static void RenderSummandTabGuard() {
  if (!g_summand_handoff.active || ImGui::GetActiveID() != 0 || !ImGui::IsKeyPressed(ImGuiKey_Tab)) {
    return;
  }
  if (SummandRowBuf* target = FindSummandRow(g_summand_handoff.target_uid)) {
    // The keystrokes already accepted into the crossing land in the row (their content must read
    // as if typed right before navigating away); this frame's own characters are part of the same
    // round and land with them. Then the crossing ends and the user's Tab proceeds.
    ImGuiIO& io = ImGui::GetIO();
    DeliverSummandHandoffChars(target->text);
    AppendCharsToRowBuffer(target->text, io.InputQueueCharacters);
    io.InputQueueCharacters.resize(0);
  }
  const ImGuiID anchor_id = g_summand_handoff.target_id;  // read before End: it zeroes the transaction
  EndSummandHandoff();
  // Kill nav's own tabbing request ONLY when it is anchored on the wrong row. On the crossing's
  // first frame the global NavId is still the pre-handoff row (and in the request's init form it
  // even scores the transaction's own target, re-activating the row being tabbed away from) —
  // there the request is cancelled and re-issued from the target. At the activation boundary the
  // frame's ApplyResult has already pointed NavId at the target before the widgets ran, so nav's
  // own request was created from the correct anchor and has scored the full candidate set —
  // cancelling it here would discard exactly the candidates ahead of the list that backward
  // tabbing needs. THIS call site is what makes the re-issue complete: it runs before the pane
  // child has submitted any item, so the re-issued request scores the whole candidate set — the
  // tab headers included, which is what backward tabbing from the first row lands on — while
  // g.NavWindow (this child) keeps the rows and their delete buttons scoreable too.
  ImGuiContext* g = ImGui::GetCurrentContext();
  // Two independent reasons to replace nav's own request, by handoff stage. On the CROSSING
  // frames the request is anchored on the global NavId, which is by construction not the
  // transaction's target yet — the pre-handoff row, or (after an Esc-deleted row) the row just
  // removed — and a backward scan from such an anchor collects no candidate before it and wraps
  // past the whole list. On the ACTIVATION boundary the frame's ApplyResult has already anchored
  // NavId on the target and the full candidate set has scored, so a directional request is left
  // untouched (cancelling it would discard the candidates behind the list that backward tabbing
  // needs); the init-form request (Dir 0: no nav cursor, no active editor) however resolves to
  // the target itself and would re-activate the very row being tabbed away from — it is
  // re-issued from the target so that Tab actually leaves the row.
  if (g_summand_handoff.settled_frame < 0 || g->NavTabbingDir == 0) {
    ImGui::SetFocusID(anchor_id, g->CurrentWindow);
    ImGui::NavMoveRequestCancel();
    g->NavTabbingDir = ImGui::GetIO().KeyShift ? -1 : +1;
    ImGui::NavMoveRequestSubmit(ImGuiDir_None, g->NavTabbingDir < 0 ? ImGuiDir_Up : ImGuiDir_Down,
                                ImGuiNavMoveFlags_IsTabbing | ImGuiNavMoveFlags_Activate,
                                ImGuiScrollFlags_KeepVisibleEdgeX | ImGuiScrollFlags_KeepVisibleEdgeY);
    g->NavTabbingCounter = -1;
  }
}

// A single literal token plus its verbatim replacement span and canonical residual predicate.
// Comparing residuals ignores factor order/spacing; insertion changes ONLY the path token.
struct EquivalentRow {
  std::string path;
  std::string residual;
  size_t begin = 0;
  size_t end = 0;
  bool endpoints = false;
};

static std::string LiteralPathText(const std::vector<int>& faces) {
  std::string text;
  for (int face : faces) {
    text += (text.empty() ? "" : "-") + std::to_string(face);
  }
  return text;
}

static EquivalentRow DescribeEquivalentRow(const char* text) {
  EquivalentRow result;
  if (ValidateSummandText(text, CurrentValidationKind()).state != LUMICE_RAYPATH_VALID) {
    return result;
  }
  const std::string row(text);
  for (size_t begin = 0; begin < row.size();) {
    const size_t separator = row.find('&', begin);
    const size_t end = separator == std::string::npos ? row.size() : separator;
    const std::string token = TrimRaypathSegment(row.substr(begin, end - begin));
    if (token.find(':') == std::string::npos) {
      if (!result.path.empty() || token.find(';') != std::string::npos || ParseRaypathSegment(token).size() < 2) {
        return {};
      }
      result.path = LiteralPathText(ParseRaypathSegment(token));
      result.begin = row.find(token, begin);
      result.end = result.begin + token.size();
    } else {
      result.endpoints |= token.find("entry:") == 0 || token.find("exit:") == 0;
    }
    begin = end + 1;
  }
  // Parse BEFORE removing the path: it separates independent EE accumulation runs, so
  // len:4 & path & len:5 must retain both predicates rather than become first-wins len:4.
  std::vector<std::string> residual_factors;
  for (const auto& factor : ParseSummandText(row)) {
    if (!std::holds_alternative<RaypathParams>(factor)) {
      residual_factors.push_back(FormatFactor(factor));
    }
  }
  std::sort(residual_factors.begin(), residual_factors.end());
  for (const auto& factor : residual_factors) {
    if (!result.residual.empty()) {
      result.residual += " & ";
    }
    result.residual += factor;
  }
  return result;
}

static std::string ReplaceEquivalentPath(const SummandRowBuf& row, const EquivalentRow& desc, const std::string& path) {
  const std::string text(row.text);
  return text.substr(0, desc.begin) + path + text.substr(desc.end);
}

static bool EquivalentPathPresent(const std::string& path) {
  return std::any_of(g_summand_rows.begin(), g_summand_rows.end(), [&](const SummandRowBuf& row) {
    if (ValidateSummandText(row.text, CurrentValidationKind()).state != LUMICE_RAYPATH_VALID) {
      return false;
    }
    for (const auto& factor : ParseSummandText(row.text)) {
      if (const auto* rp = std::get_if<RaypathParams>(&factor)) {
        for (const auto& segment : SplitRaypathSegments(rp->raypath_text)) {
          if (LiteralPathText(ParseRaypathSegment(segment)) == path) {
            return true;
          }
        }
      }
    }
    return false;
  });
}

static void MarkEquivalentJoin(uint64_t uid) {
  g_equiv_flash[uid] = ImGui::GetTime() + 1.2;
  g_equiv_reveal.push_back(uid);
}

// Called under a stable row UID, outside the iteration's mutation boundary. The popup returns
// proposed strings; its caller inserts them after all borrowed row references have expired.
static void RenderEquivalentActions(const SummandRowBuf& row, const EquivalentRow& desc,
                                    const LUMICE_CrystalParam& crystal, int symmetry,
                                    std::vector<std::string>& additions, bool& reverse_insert) {
  bool open_picker = false;
  const std::string action_id = ICON_FA_ELLIPSIS "##row_actions_" + std::to_string(row.uid);
  if (ImGui::SmallButton(action_id.c_str())) {
    ImGui::OpenPopup("row_actions");
  }
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Path actions");
  }
  if (ImGui::BeginPopup("row_actions")) {
    open_picker = ImGui::MenuItem("Expand equivalent paths...");
    auto faces = ParseRaypathSegment(desc.path);
    std::reverse(faces.begin(), faces.end());
    const std::string reversed = LiteralPathText(faces);
    const char* reason = nullptr;
    if (reversed == desc.path) {
      reason = "This path is a palindrome.";
    } else if (EquivalentPathPresent(reversed)) {
      reason = "The reversed path is already in the filter.";
    } else if (desc.endpoints && faces.front() != faces.back()) {
      reason = "Unequal endpoints conflict with this row's entry:/exit: factors.";
    } else if (AtSummandRowCap(g_summand_rows.size())) {
      reason = "Maximum OR rows reached.";
    } else if (ReplaceEquivalentPath(row, desc, reversed).size() >= kSummandRowBufSize) {
      reason = "The reversed row exceeds the editor text capacity.";
    }
    if (ImGui::MenuItem("Insert reversed path", nullptr, false, reason == nullptr)) {
      additions.push_back(ReplaceEquivalentPath(row, desc, reversed));
      reverse_insert = true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip(
          "%sQuick-input shortcut (not an equivalent path). Reversing entry and exit faces generally produces a "
          "different halo on oriented crystals.",
          reason ? (std::string(reason) + "\n").c_str() : "");
    }
    ImGui::EndPopup();
  }
  if (open_picker) {
    g_equiv_picker = {};
    ImGui::OpenPopup("equivalent_paths");
  }
  ImGui::SetNextWindowSizeConstraints(ImVec2(UiPx(340), 0), ImVec2(UiPx(580), UiPx(550)));
  if (!ImGui::BeginPopup("equivalent_paths")) {
    return;
  }
  ImGui::TextUnformatted("Equivalent raypaths");
  InfoIcon("equivalent_help",
           "Same outgoing halo position/shape at every crystal orientation; energy and visibility may differ. "
           "Distinct from P/B/D crystal symmetry and path reversal.");
  const bool commuting_changed = Checkbox("Reorder commuting reflections", &g_equiv_picker.commuting);
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip(
        "Reorder perpendicular or parallel internal reflections, such as basal faces 1/2 across "
        "prism faces 3–8.");
  }
  const bool parallel_changed = Checkbox("Swap parallel opposite faces", &g_equiv_picker.parallel_sub);
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Replace internal reflections with parallel opposite faces, such as 1 <-> 2 or 3 <-> 6.");
  }
  if (commuting_changed || parallel_changed) {
    g_equiv_picker.selected.clear();
  }
  const unsigned flags = (g_equiv_picker.commuting ? LUMICE_RAYPATH_EXPAND_COMMUTING : 0u) |
                         (g_equiv_picker.parallel_sub ? LUMICE_RAYPATH_EXPAND_PARALLEL_SUB : 0u);
  size_t required = 0;
  auto err = LUMICE_ExpandEquivalentRaypathText(&crystal, desc.path.c_str(), flags, symmetry, nullptr, 0, &required);
  std::vector<char> buffer(required);
  if (err == LUMICE_OK) {
    err = LUMICE_ExpandEquivalentRaypathText(&crystal, desc.path.c_str(), flags, symmetry, buffer.data(), buffer.size(),
                                             &required);
  }
  auto data = err == LUMICE_OK ? nlohmann::json::parse(buffer.data(), nullptr, false) : nlohmann::json();
  if (!data.is_object()) {
    ImGui::TextWrapped("Equivalent paths are unavailable for this path/crystal configuration.");
    ImGui::EndPopup();
    return;
  }
  std::vector<std::string> paths = data.at("commuting").get<std::vector<std::string>>();
  const auto parallel = data.at("parallel_sub").get<std::vector<std::string>>();
  paths.insert(paths.end(), parallel.begin(), parallel.end());
  const auto covered = data.at("covered_by_pbd").get<std::vector<bool>>();
  std::vector<std::string> selected;
  bool too_long = false;
  // Keep refusal/Insert visible even for an overflowing 64-member answer.
  ImGui::BeginChild("##equiv_variants",
                    ImVec2(UiPx(400), std::min(UiPx(240), paths.size() * ImGui::GetFrameHeightWithSpacing())),
                    ImGuiChildFlags_Borders);
  for (size_t i = 0; i < paths.size(); ++i) {
    const auto& path = paths[i];
    const bool present = EquivalentPathPresent(path);
    auto [it, inserted] = g_equiv_picker.selected.emplace(path, !present && !covered.at(i));
    ImGui::PushID(path.c_str());
    ImGui::BeginDisabled(present);
    Checkbox(path.c_str(), &it->second);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip("%s%s", path.c_str(),
                        present       ? "\nAlready in filter" :
                        covered.at(i) ? "\nCovered by P/B/D" :
                                        "");
    }
    if (present || covered.at(i)) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", present ? "Already in filter" : "Covered by P/B/D");
    }
    if (!present && it->second) {
      selected.push_back(ReplaceEquivalentPath(row, desc, path));
      too_long |= selected.back().size() >= kSummandRowBufSize;
    }
    ImGui::PopID();
  }
  ImGui::EndChild();
  const bool overflow = data.at("overflow").get<bool>();
  const bool over_cap = selected.size() + g_summand_rows.size() > kMaxSummandRows;
  if (overflow || over_cap || too_long) {
    ImGui::TextColored(WarningTextColor(), "%s",
                       overflow ? "More than 64 variants: insertion refused (no partial list)." :
                       over_cap ? "Maximum OR rows would be exceeded." :
                                  "A selected row exceeds the editor text capacity.");
  }
  ImGui::BeginDisabled(overflow || over_cap || too_long || selected.empty());
  if (ImGui::Button("Insert##equivalent_insert")) {
    additions = std::move(selected);
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
  ImGui::EndPopup();
}

static void RenderSummandRowList() {
  const auto kind = CurrentValidationKind();
  LUMICE_CrystalParam crystal_param{};
  FillCrystalParam(g_crystal_buf, &crystal_param);
  const int filter_symmetry = (g_filter_top.sym_p ? LUMICE_RAYPATH_SYMMETRY_P : 0) |
                              (g_filter_top.sym_b ? LUMICE_RAYPATH_SYMMETRY_B : 0) |
                              (g_filter_top.sym_d ? LUMICE_RAYPATH_SYMMETRY_D : 0);
  size_t delete_idx = static_cast<size_t>(-1);
  // The keyboard flow's per-frame events, applied after the loop like delete_idx: inserting or
  // erasing mid-iteration would invalidate `row` and shift the ids under the remaining rows.
  size_t enter_insert_idx = static_cast<size_t>(-1);
  uint64_t enter_insert_source = kNoSummandRowUid;
  size_t esc_delete_idx = static_cast<size_t>(-1);
  // Whether THIS frame's row loop submitted the handoff's focus request. A control the user
  // clicked can take the active id later in the same frame than that submission (its widget
  // renders after the target row) — the post-loop ownership check then cancels the request while
  // it is still unapplied, before the next frame's ApplyResult would clear the user's control.
  bool handoff_submitted_this_frame = false;

  // While a handoff is crossing and no editor is active, the keyboard belongs to the transaction
  // (plan §3.1): nav's own Space/Enter manual activation — polled unowned at frame start, since
  // no editor is active to have routed those keys — would arm an activation for whatever g.NavId
  // points at and hand the user's in-flight keystroke to a box the transaction was never crossing
  // into. Revoke it here, before any row renders (an earlier row's InputText would otherwise
  // consume it first). The transaction's own transfer — the activation aimed at its target — is
  // kept: that one is the handoff doing its job. (Tab is handled even earlier — see
  // RenderSummandTabGuard, which runs in the rows' nav window ahead of its candidates: in the
  // pane child before the tab bar in Compact, at the top of the filter child in Expanded.)
  if (g_summand_handoff.active && ImGui::GetActiveID() == 0) {
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (g->NavActivateId != 0 && g->NavActivateId != g_summand_handoff.target_id) {
      g->NavActivateId = g->NavActivateDownId = g->NavActivatePressedId = 0;
      g->NavActivateFlags = ImGuiActivateFlags_None;
    }
  }

  // Reserve exactly the width the trailing "x" SmallButton needs (glyph + horizontal
  // FramePadding on each side) plus one ItemSpacing for SameLine(). Formula mirrors
  // panels.cpp's crystal-card hover-button sizing so per-row layout stays consistent
  // across fonts/DPI without a hard-coded magic number.
  const float frame_pad_x = ImGui::GetStyle().FramePadding.x;
  const float item_spacing_x = ImGui::GetStyle().ItemSpacing.x;
  const float del_btn_w = ImGui::CalcTextSize(ICON_FA_XMARK).x + frame_pad_x * 2.0f;
  const float action_btn_w = ImGui::CalcTextSize(ICON_FA_ELLIPSIS).x + frame_pad_x * 2.0f;
  const float row_item_width = -(del_btn_w + item_spacing_x);
  std::vector<std::string> additions;
  bool reverse_insert = false;
  size_t addition_source = 0;

  if (g_equiv_edit_uid != kNoSummandRowUid && ImGui::GetActiveID() != ResolveSummandRowInputId(g_equiv_edit_uid) &&
      !(g_summand_handoff.active && g_summand_handoff.target_uid == g_equiv_edit_uid)) {
    MarkEquivalentJoin(g_equiv_edit_uid);
    g_equiv_edit_uid = kNoSummandRowUid;
  }
  // Preserve the departing editor's identity even if a different InputText renders first and
  // takes focus this frame. Its blur must still reveal/flash the cluster it joins.
  const uint64_t editing_uid = g_equiv_edit_uid;
  std::vector<EquivalentRow> descriptions;
  std::unordered_map<std::string, std::vector<size_t>> buckets;
  for (size_t i = 0; i < g_summand_rows.size(); ++i) {
    const auto& row = g_summand_rows[i];
    descriptions.push_back(DescribeEquivalentRow(row.text));
    // A focused editor (and a crossing into it) stays an ordinary row until blur/commit.
    if (!descriptions.back().path.empty() && ImGui::GetActiveID() != ResolveSummandRowInputId(row.uid) &&
        !(g_summand_handoff.active && g_summand_handoff.target_uid == row.uid)) {
      buckets[descriptions.back().residual].push_back(i);
    }
  }
  std::vector<size_t> representatives(g_summand_rows.size());
  std::vector<std::vector<size_t>> clusters(g_summand_rows.size());
  for (size_t i = 0; i < representatives.size(); ++i) {
    representatives[i] = i;
  }
  for (const auto& [residual, indices] : buckets) {
    std::vector<const char*> paths;
    for (size_t index : indices) {
      paths.push_back(descriptions[index].path.c_str());
    }
    std::vector<int> groups(indices.size(), -1);
    if (LUMICE_GroupEquivalentRaypathTexts(&crystal_param, paths.data(), static_cast<int>(paths.size()),
                                           groups.data()) == LUMICE_OK) {
      for (size_t j = 0; j < indices.size(); ++j) {
        if (groups[j] >= 0) {
          representatives[indices[j]] = indices[static_cast<size_t>(groups[j])];
        }
      }
    }
  }
  for (size_t i = 0; i < representatives.size(); ++i) {
    clusters[representatives[i]].push_back(i);
  }
  for (uint64_t uid : g_equiv_reveal) {
    for (size_t i = 0; i < g_summand_rows.size(); ++i) {
      if (g_summand_rows[i].uid == uid && clusters[representatives[i]].size() >= 2) {
        g_equiv_open[g_summand_rows[representatives[i]].uid] = true;
      }
    }
  }
  g_equiv_reveal.clear();

  for (size_t i = 0; i < g_summand_rows.size(); ++i) {
    if (representatives[i] != i) {
      continue;
    }
    auto& row = g_summand_rows[i];
    ImGui::PushID(static_cast<int>(row.uid));
    const auto& desc = descriptions[i];
    if (clusters[i].size() >= 2) {
      bool& open = g_equiv_open[row.uid];
      const std::string label = std::string(open ? ICON_FA_CHEVRON_DOWN " " : ICON_FA_CHEVRON_RIGHT " ") + desc.path +
                                " (" + std::to_string(clusters[i].size()) + " equiv)" +
                                (desc.residual.empty() ? "" : " & " + desc.residual) + "###equiv_cluster";
      if (ImGui::Button(
              label.c_str(),
              ImVec2(std::max(UiPx(40), ImGui::GetContentRegionAvail().x - action_btn_w - item_spacing_x), 0))) {
        open = !open;
      }
      ImGui::SameLine();
      const size_t previous_additions = additions.size();
      RenderEquivalentActions(row, desc, crystal_param, filter_symmetry, additions, reverse_insert);
      if (additions.size() != previous_additions) {
        addition_source = i;
      }
      if (open) {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        bool first_chip = true;
        for (size_t member : clusters[i]) {
          const auto& chip = g_summand_rows[member];
          const std::string chip_label = ICON_FA_XMARK "###equiv_chip_" + std::to_string(chip.uid);
          const float width = ImGui::CalcTextSize(descriptions[member].path.c_str()).x + del_btn_w +
                              ImGui::GetStyle().ItemInnerSpacing.x;
          if (!first_chip && ImGui::GetItemRectMax().x + item_spacing_x + width <= right) {
            ImGui::SameLine();
          }
          const auto flash = g_equiv_flash.find(chip.uid);
          const bool flashing = flash != g_equiv_flash.end() && flash->second > ImGui::GetTime();
          // The path is a read-only chip; only its trailing cross deletes the OR member.
          ImGui::BeginGroup();
          ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                                 std::max(UiPx(20), right - ImGui::GetCursorScreenPos().x - del_btn_w -
                                                        ImGui::GetStyle().ItemInnerSpacing.x));
          ImGui::TextUnformatted(descriptions[member].path.c_str());
          ImGui::PopTextWrapPos();
          ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
          PushDestructiveStyle();
          if (ImGui::SmallButton(chip_label.c_str())) {
            delete_idx = member;
          }
          PopDestructiveStyle();
          ImGui::EndGroup();
          if (flashing) {
            ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                ImGui::GetColorU32(ImGuiCol_NavCursor), UiPx(3));
          }
          first_chip = false;
        }
      }
      ImGui::PopID();
      continue;
    }

    const auto v = ValidateSummandText(row.text, kind);
    // Empty row keeps a neutral FrameBg (wildcard, matches "no filter" semantic).
    const bool is_empty = (row.text[0] == '\0');
    if (!is_empty) {
      ImGui::PushStyleColor(ImGuiCol_FrameBg, ValidationFrameBgColor(v.state));
    }
    char text_id[64];
    snprintf(text_id, sizeof(text_id), "##row_text_%llu", static_cast<unsigned long long>(row.uid));
    const ImGuiID input_id = ImGui::GetID(text_id);
    ImGui::PushItemWidth(desc.path.empty() ? row_item_width : row_item_width - action_btn_w - item_spacing_x);
    const ImGuiID active_id = ImGui::GetActiveID();
    // The crossing's keyboard ownership (plan §3.1): while this row's handoff is still crossing
    // boxes, the keystrokes and commands the user types belong to IT — no other box may consume
    // them, and none of them may fall into the gap (the toolkit's activation frame skips key and
    // char processing while clearing the queue, so anything reaching that frame unserved is lost).
    // Everything here runs BEFORE this row's InputText call — the only point that can act on the
    // crossing frames, because the call itself will not process keys on them.
    const bool handoff_row = g_summand_handoff.active && g_summand_handoff.target_id == input_id;
    // Supersession is not only "another control is already active entering this call": a mouse
    // click anywhere is the user's selection intent too, and the control they clicked may render
    // AFTER this row — its activation happens later in the frame, while this row's own
    // programmatic activation (which sets ActiveIdAllowOverlap false) would block it. Either way
    // the user's choice wins over the auto-focus (plan §3.2).
    if (handoff_row && ((active_id != 0 && active_id != input_id) || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
      // The user chose another control while the crossing was in flight: their choice wins. The
      // in-flight activation dies here — before this row's own InputText call could consume it
      // and steal the focus back — the crossing ends, and the keystrokes already accepted into
      // it are delivered into the row's buffer exactly once (the same text as if they had been
      // typed right before navigating away). Nothing is deleted, nothing is grabbed back, and
      // this frame's own keystrokes belong to the control the user picked.
      DeliverSummandHandoffChars(row.text);
      EndSummandHandoff();
    } else if (handoff_row && active_id == 0) {
      ImGuiIO& io = ImGui::GetIO();
      if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        // Esc mid-crossing belongs to the transaction it undoes. The crossing dies here — the
        // in-flight activation included, so a row that was never the editor cannot become one on
        // the very frame it is deleted — and the parked keystrokes die with it as cancelled
        // input. The row command below is then the SAME post-cancel emptiness judgment a settled
        // Esc runs: identity never authorizes a delete, so a non-empty refocus target keeps its
        // text and its uid. Same-frame characters are cancelled input too: dropping them (and
        // letting the frame-end queue clear take them) is the settled behavior's own rule.
        EndSummandHandoff();
        if (TrimRaypathSegment(row.text).empty()) {
          esc_delete_idx = i;
        }
      } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
        // Enter mid-crossing accepts the row's edit as it stands — parked and same-frame
        // keystrokes included — and creates the next blank below it: the outcome typing after
        // the handoff settled would have had. The key is consumed here because the activation
        // frame would never process it (just-activated editors skip key handling entirely), and
        // the in-flight activation is revoked so the row stays inactive and cannot swallow the
        // new handoff's crossing into a supersession.
        DeliverSummandHandoffChars(row.text);
        AppendCharsToRowBuffer(row.text, io.InputQueueCharacters);
        io.InputQueueCharacters.resize(0);
        EndSummandHandoff();
        if (!AtSummandRowCap(g_summand_rows.size())) {
          enter_insert_idx = i + 1;
          enter_insert_source = row.uid;
        }
      } else {
        // Still crossing. Keystrokes would be dropped — no editor is active to consume them, and
        // the char queue is cleared at frame end regardless — so park them for the settle frame.
        // The focus request goes out exactly once per crossing: on the frame the activation is
        // already in flight (this very call consumes it) re-arming would make the next frame's
        // ApplyResult ClearActiveID whatever the user focused meanwhile and re-activate this row
        // over their choice.
        if (io.InputQueueCharacters.size() > 0) {
          for (const ImWchar c : io.InputQueueCharacters) {
            g_summand_handoff_chars.push_back(c);
          }
          io.InputQueueCharacters.resize(0);
        }
        ImGuiContext* g = ImGui::GetCurrentContext();
        if (g->NavActivateId != input_id) {
          ImGui::SetKeyboardFocusHere(0);
          handoff_submitted_this_frame = true;
        }
      }
    }
    // EnterReturnsTrue makes the return value the Enter event itself: true only on the frame this
    // box, while active, processed the key. A row navigation already left can never claim it
    // (code-review round 1, Major 2).
    const ImGuiID active_before_input = active_id;  // this frame's owner of the box, entering the call
    const bool enter_accepted =
        ImGui::InputText(text_id, row.text, sizeof(row.text), ImGuiInputTextFlags_EnterReturnsTrue);
    if (g_summand_handoff.active && g_summand_handoff.settled_frame < 0 && g_summand_handoff.target_id == input_id &&
        ImGui::IsItemActive()) {
      // The handoff settled: the box IS the active editor. Deliver the parked keystrokes into
      // this same editable transaction and normalize the caret to the row end with no selection —
      // the unified row-end/no-selection policy every auto handoff runs (plan §3.3), whether the
      // activation recycled a previous editor's state (cursor restored wherever it was) or
      // started fresh (select-all, which would turn the next keystroke into a replace).
      // ReloadUserBufAndMoveToEnd is consumed by the next call's init block: cursor to the end,
      // selection cleared, the undo stack reconciled with the appended text — and TextToRevertTo
      // (snapshotted at activation, before any of this) untouched, so a later Esc still restores
      // the pre-handoff text and the emptiness judgment reads the row's own baseline.
      DeliverSummandHandoffChars(row.text);
      if (ImGuiInputTextState* state = ImGui::GetInputTextState(input_id)) {
        state->ReloadUserBufAndMoveToEnd();
      }
      // The transaction does NOT end here. This frame skipped key handling (just-activated), so
      // the box has not registered its Escape shortcut route yet — an Esc on the very next frame
      // would otherwise be consumed by the navigation cancel first (ClearActiveID without a
      // revert, cancel lost). Claim the route for this box now; the routing table applies it at
      // the next frame's NewFrame, exactly the one-frame gap the call's own per-frame
      // registration misses, and the box's own Shortcut() keeps it alive from there (stock
      // behavior). One frame later the transaction ends (post-loop guard below): past that, the
      // settled editor owns every key through its own routes.
      ImGui::SetShortcutRouting(ImGuiKey_Escape, ImGuiInputFlags_Repeat, input_id);
      g_summand_handoff.settled_frame = ImGui::GetFrameCount();
    }
    if (ImGui::IsItemActive()) {
      g_equiv_edit_uid = row.uid;
    } else if (editing_uid == row.uid && !(g_summand_handoff.active && g_summand_handoff.target_uid == row.uid)) {
      MarkEquivalentJoin(row.uid);
      if (g_equiv_edit_uid == row.uid) {
        g_equiv_edit_uid = kNoSummandRowUid;
      }
    }
    ImGui::PopItemWidth();

    // The row keyboard flow's settled half. Enter accepts this row and inserts a blank one right
    // below it, its own identity, with a handoff parked on the blank. Cap-full Enter is a no-op —
    // the same predicate the Add button reads. Esc is attributed by the call boundary: the box
    // was the active editor ENTERING its own InputText call and the active id is gone right after
    // — a cancel only the box's own processing can have performed, the revert included. A
    // deactivation ImGui applied from outside (navigation above all) happens before the call, so
    // the box is no longer the owner entering it and cannot claim any key, whichever order the
    // two landed in (code-review rounds 1-2). The crossing half above owns every command typed
    // while the focus was still in flight; from this frame on, the box's own InputText owns the
    // keyboard again. The revert has already rewritten row.text inside the call, so an empty
    // post-cancel text deletes the row and a non-empty one keeps it (the revert is the whole
    // undo). The owner's gesture vocabulary is one word one meaning: Enter creates, Esc undoes a
    // creation, navigation neither creates nor deletes.
    if (enter_accepted) {
      if (!AtSummandRowCap(g_summand_rows.size())) {
        enter_insert_idx = i + 1;
        enter_insert_source = row.uid;
      }
    } else if (active_before_input == input_id && ImGui::GetActiveID() == 0 && ImGui::IsKeyPressed(ImGuiKey_Escape) &&
               !ImGui::IsMouseClicked(ImGuiMouseButton_Left) && TrimRaypathSegment(row.text).empty()) {
      esc_delete_idx = i;
    }
    if (!is_empty) {
      ImGui::PopStyleColor();
    }

    if (!desc.path.empty()) {
      ImGui::SameLine();
      const size_t previous_additions = additions.size();
      RenderEquivalentActions(row, desc, crystal_param, filter_symmetry, additions, reverse_insert);
      if (additions.size() != previous_additions) {
        addition_source = i;
      }
    }
    ImGui::SameLine();
    char del_id[64];
    snprintf(del_id, sizeof(del_id), ICON_FA_XMARK "##row_delete_%llu", static_cast<unsigned long long>(row.uid));
    // Match crystal-card / spectrum-row convention: red destructive style. Always live, the last
    // row included — deleting it lands on the same one-blank-row state as clearing its text, and
    // the refill below is what keeps the list from ever being empty.
    PushDestructiveStyle();
    if (ImGui::SmallButton(del_id)) {
      delete_idx = i;
    }
    PopDestructiveStyle();

    // Per-row inline validation hint (first non-valid across the list is
    // enough to gate OK; still show every offending row so the user can fix
    // them in any order).
    if (!is_empty) {
      switch (v.state) {
        case LUMICE_RAYPATH_VALID:
          // Valid text can still name a face this shape does not have: the row then matches
          // nothing through it. A warning, not an error — the filter commits as written.
          if (const int face = FirstFaceTheCrystalLacks(row.text, crystal_param, filter_symmetry); face != 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, WarningTextColor());
            ImGui::TextWrapped("Row %zu: face %d does not exist on this crystal's shape, so this row matches nothing.",
                               i + 1, face);
            ImGui::PopStyleColor();
          }
          break;
        case LUMICE_RAYPATH_INCOMPLETE:
          ImGui::TextColored(WarningTextColor(), "Row %zu: incomplete", i + 1);
          break;
        case LUMICE_RAYPATH_INVALID: {
          const char* msg = v.message.empty() ? "Invalid" : v.message.c_str();
          ImGui::PushStyleColor(ImGuiCol_Text, DestructiveTextColor());
          ImGui::TextWrapped("Row %zu: %s", i + 1, msg);
          ImGui::PopStyleColor();
          break;
        }
      }
    }

    ImGui::PopID();
  }

  // Ownership holds for the WHOLE frame, not just the target row's pre-call moment: a control the
  // user clicked can take the active id later in this frame than the focus request the crossing
  // submitted (its widget renders after the target row). Our request is still unapplied at this
  // point — the next frame's ApplyResult would ClearActiveID(the user's control) and arm our
  // target over their choice. Cancel the request we own, hand the accepted keystrokes to the
  // row, and end; the user's freshly active control is untouched. (The request in flight is
  // provably ours: the top-of-function Tab handling ends the transaction before any submission
  // when the user navigates, so a surviving submission cannot collide with a user request.)
  if (handoff_submitted_this_frame && g_summand_handoff.active) {
    const ImGuiID active_now = ImGui::GetActiveID();
    if (active_now != 0 && active_now != g_summand_handoff.target_id) {
      ImGui::NavMoveRequestCancel();
      if (SummandRowBuf* target = FindSummandRow(g_summand_handoff.target_uid)) {
        DeliverSummandHandoffChars(target->text);
      }
      EndSummandHandoff();
    }
  }

  // The guard frame has passed: the editor's own Escape route is live from here on (registered
  // per frame by its active key handling), so the settled box owns every key through stock
  // ImGui and the transaction has nothing left to own.
  if (g_summand_handoff.active && g_summand_handoff.settled_frame >= 0 &&
      ImGui::GetFrameCount() != g_summand_handoff.settled_frame) {
    EndSummandHandoff();
  }

  // Esc-delete first: its focus fallback reads positions in the pre-erase list. The Enter source
  // wins when it survived the session (identity, not position), then the nearest surviving
  // previous row, then the next one; a list emptied by the delete refills one blank and the
  // refill takes the focus (the ≥1-row invariant keeps, through the one shared constructor).
  if (esc_delete_idx != static_cast<size_t>(-1)) {
    const uint64_t dying_source = g_summand_rows[esc_delete_idx].source_uid;
    uint64_t refocus_uid = kNoSummandRowUid;
    if (dying_source != kNoSummandRowUid) {
      for (const SummandRowBuf& candidate : g_summand_rows) {
        if (candidate.uid == dying_source) {
          refocus_uid = dying_source;
          break;
        }
      }
    }
    if (refocus_uid == kNoSummandRowUid) {
      if (esc_delete_idx > 0) {
        refocus_uid = g_summand_rows[esc_delete_idx - 1].uid;
      } else if (esc_delete_idx + 1 < g_summand_rows.size()) {
        refocus_uid = g_summand_rows[esc_delete_idx + 1].uid;
      }
    }
    g_summand_rows.erase(g_summand_rows.begin() + static_cast<std::ptrdiff_t>(esc_delete_idx));
    if (g_summand_rows.empty()) {
      AppendBlankSummandRow();
      refocus_uid = g_summand_rows.back().uid;
    }
    // The surviving row takes the keyboard back: a refocus handoff, same crossing machinery as a
    // creation. The dying row's own `source_uid` is what made the survivor "the Enter source" —
    // the transaction needs no identity of its own beyond the target.
    if (refocus_uid != kNoSummandRowUid) {
      ArmSummandHandoff(refocus_uid);
    }
    // A mouse delete of another row in the same frame is pathological (the click itself ends the
    // edit without an Esc key), but compensating the index keeps that frame defined anyway.
    if (delete_idx != static_cast<size_t>(-1)) {
      delete_idx = (delete_idx > esc_delete_idx) ? delete_idx - 1 : static_cast<size_t>(-1);
    }
  }

  if (delete_idx != static_cast<size_t>(-1)) {
    g_summand_rows.erase(g_summand_rows.begin() + static_cast<std::ptrdiff_t>(delete_idx));
    if (g_summand_rows.empty()) {
      // The ≥1 row invariant SetRowsFromSop / the pull-merge path already keep — refilled through
      // the one shared constructor, not a third hand-rolled copy.
      AppendBlankSummandRow();
    }
  }

  if (enter_insert_idx != static_cast<size_t>(-1)) {
    SummandRowBuf blank{};
    blank.uid = g_next_summand_row_uid++;
    blank.source_uid = enter_insert_source;
    blank.text[0] = '\0';
    g_summand_rows.insert(g_summand_rows.begin() + static_cast<std::ptrdiff_t>(enter_insert_idx), blank);
    ArmSummandHandoff(blank.uid);
  }

  // Apply popup proposals atomically, after the borrowed rows and cluster indices are finished.
  if (!additions.empty()) {
    size_t position = reverse_insert ? addition_source + 1 : g_summand_rows.size();
    for (const auto& text : additions) {
      SummandRowBuf added{};
      added.uid = g_next_summand_row_uid++;
      std::snprintf(added.text, sizeof(added.text), "%s", text.c_str());
      if (!reverse_insert) {
        MarkEquivalentJoin(added.uid);
      }
      g_summand_rows.insert(g_summand_rows.begin() + static_cast<std::ptrdiff_t>(position++), added);
    }
  }

  // A handoff whose target is not in this frame's list is dead — an external pull deleted the
  // row (uids are never recycled within a session, and every recycling boundary clears the
  // transaction explicitly), and letting it survive would hand the keyboard to whichever future
  // row reuses the id.
  {
    const auto uid_alive = [](uint64_t uid) { return [uid](const SummandRowBuf& r) { return r.uid == uid; }; };
    if (g_summand_handoff.active &&
        std::none_of(g_summand_rows.begin(), g_summand_rows.end(), uid_alive(g_summand_handoff.target_uid))) {
      ClearSummandKeyboardSession();
    }
  }

  // Add-row button: capped at kMaxSummandRows (soft UI cap; hard cap enforced by
  // BuildScene / BuildExportJsonOrWarn at the ABI boundary).
  const bool at_cap = AtSummandRowCap(g_summand_rows.size());
  ImGui::BeginDisabled(at_cap);
  if (ImGui::Button("+ Add OR row##summand_add", ImVec2(UiPx(140.0f), 0.0f))) {
    AppendBlankSummandRow();
  }
  ImGui::EndDisabled();
  if (at_cap && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("Maximum OR rows reached (%zu)", kMaxSummandRows);
  }

  // Static hint — includes ';' example post-334.3 (H-A). Kept as one line so
  // it does not compete with the live-preview block below.
  ImGui::TextDisabled("e.g. 3-5  or  1-3;3-5 (OR)  or  entry:2 & exit:4  or  3-5 & len:2-3");

  // Token syntax reference: the shared info icon (gui/tooltip.hpp) is the stable hover target.
  InfoIcon("summand_token_help",
           "Token syntax:\n"
           "  3-5           face path (a raypath token)\n"
           "  1-3;3-5       raypath OR alternatives (';' distributes over '&')\n"
           "  entry:2       enter through face 2\n"
           "  exit:4        exit through face 4\n"
           "  len:2-3       ray length range\n"
           "  entry:1,2     comma-list = 'entry:1 OR entry:2' (expanded at filter apply)\n"
           "  & (AND)       within a row\n"
           "  new row       = OR alternative (sum-of-products)\n"
           "  blank row     = states nothing, dropped (all rows blank = no filter)");

  // Live preview of the sum-of-products the current row buffers would
  // expand to on commit. Uses the SAME parse/format helpers as the commit
  // path (BuildSopFromRows -> FormatSopExpansionPreview) so what the user
  // sees IS what will be serialized. Skipped when the row set is the
  // trivial "single blank row" (no filter) state — otherwise the preview
  // just repeats the hint line above with no new information.
  const bool show_live_preview =
      g_summand_rows.size() > 1 || (g_summand_rows.size() == 1 && g_summand_rows[0].text[0] != '\0');
  if (show_live_preview) {
    SumOfProducts live_sop = BuildSopFromRows(g_summand_rows);
    // Row count here is small (soft cap = kMaxSummandRows, typically single
    // digits). Per-frame re-parse cost is negligible for immediate-mode UI;
    // no caching needed. If the cap ever grows materially, revisit.
    ImGui::Separator();
    ImGui::TextDisabled("Preview:");
    const std::string preview_text = FormatSopExpansionPreview(live_sop);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(preview_text.c_str());
    ImGui::PopTextWrapPos();
    // Right-click "Copy" over the preview. Plain text has no item id to hang a popup on
    // (copyable_text.hpp), so an InvisibleButton is laid over the text's own rect — it draws
    // nothing — and the cursor is then put back exactly where the text had left it, so the
    // "Clauses" line below and everything after it sit where they did before the overlay
    // existed (modal_layout's filter_raypath / filter_ee references are the mechanical check).
    const ImVec2 preview_min = ImGui::GetItemRectMin();
    const ImVec2 preview_max = ImGui::GetItemRectMax();
    const ImVec2 cursor_after_text = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(preview_min);
    ImGui::InvisibleButton("##filter_preview_copy_target",
                           ImVec2(preview_max.x - preview_min.x, preview_max.y - preview_min.y));
    CopyMenuForLastItem(preview_text.c_str());
    ImGui::SetCursorScreenPos(cursor_after_text);

    // task-gui-feedback-affordances Step 3 (AC4): show the post-Cartesian
    // expanded clause count against LUMICE_MAX_CONFIG_CLAUSES so the user
    // learns early — before hitting OK / Run — that a ';'-heavy row will
    // trip the ABI cap. Delegates to SummarizeSopExpansion, which shares
    // ExpandSopToClauses with the commit path (file_io.hpp — single source).
    // The commit path (DoRun's BuildScene branch) remains the ABI
    // enforcement point; this preview is diagnostic-only (issue.md D "越界
    // 有可见提示"; plan §2/§3 D "仅标红，不禁用 OK").
    FilterConfig probe;  // throwaway wrapper — SummarizeSopExpansion only reads .param
    probe.param = live_sop;
    const SopExpansionSummary sop_summary = SummarizeSopExpansion(probe);
    char clause_line[128] = { 0 };
    std::snprintf(clause_line, sizeof(clause_line), "Clauses: %zu / %d", sop_summary.clause_count,
                  LUMICE_MAX_CONFIG_CLAUSES);
    if (sop_summary.overflow) {
      ImGui::PushStyleColor(ImGuiCol_Text, DestructiveTextColor());
      ImGui::TextUnformatted(clause_line);
      ImGui::SameLine();
      ImGui::TextUnformatted("(exceeds limit — the previous config will be kept on OK)");
      ImGui::PopStyleColor();
    } else {
      ImGui::TextDisabled("%s", clause_line);
    }
  }
}

// Shared filter controls (Action radio + P/B/D), rendered after the
// type-specific dispatch. Always uses g_filter_top so type switches don't
// reset shared user preferences.
//
// task-356.3 — P/B/D rendering and IsDApplicableGuiAxis moved to
// gui/symmetry_ui.hpp so color_window.cpp (per-ref row) can reuse them (a12).
static void RenderSharedFilterControls(const SymmetryAvailability& avail) {
  // Action: two RadioButtons (was Combo pre-task; aligns with Crystal tab style).
  // Always rendered — filter_in / filter_out semantics apply to every type.
  if (ImGui::RadioButton("Filter In##filter_action", g_filter_top.action == 0)) {
    g_filter_top.action = 0;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Filter Out##filter_action", g_filter_top.action == 1)) {
    g_filter_top.action = 1;
  }
  InfoIcon("filter_action_help", "Filter In: show only rays matching the filter.\nFilter Out: hide them.");

  RenderSymmetryCheckboxes(g_filter_top.sym_p, g_filter_top.sym_b, g_filter_top.sym_d, avail,
                           SymmetryCheckboxMeaning::kFilterLabel, "filter_modal");
}

// Remove Filter — arms g_filter_remove_intent so ApplyBuffersToEntry writes
// `filter_id = nullopt` on OK regardless of row validation state, and resets
// the row buffers to a single blank row (matches the "empty ≡ no filter" UX).
// Delayed-commit pattern (intent flag preserved across Cancel restore path) —
// see imgui-modal-test.md.
static void RenderRemoveFilterButton() {
  if (ImGui::Button("Remove Filter##filter", ImVec2(UiPx(120.0f), 0.0f))) {
    // Recycle row identities only together with their keyboard and presentation session.
    ClearSummandKeyboardSession();
    SetRowsFromSop({});
    g_filter_remove_intent = true;
  }
}

static void RenderFilterModal() {
  RenderSummandRowList();

  ImGui::Spacing();

  // No valid entry: the D hint alone, as before shape was consulted.
  SymmetryAvailability avail{ 1, true, false, false };
  {
    const int ly = g_modal_layer_idx;
    const int en = g_modal_entry_idx;
    if (ly >= 0 && ly < static_cast<int>(g_state.layers.size()) && en >= 0 &&
        en < static_cast<int>(g_state.layers[ly].entries.size())) {
      const auto& entry_ref = g_state.layers[ly].entries[en];
      avail = SymmetryAvailabilityFor(g_state.crystals[entry_ref.crystal_id]);
    }
  }
  RenderSharedFilterControls(avail);

  ImGui::Spacing();

  RenderRemoveFilterButton();

  // OK / Cancel handled at modal level (RenderEditModals).
}


// ============================================================
// Public API
// ============================================================

// True when the unified edit modal is open (any tab). Used by visual-smoke
// tests to skip FBO drive while the modal owns the FBO via its per-frame
// g_crystal_renderer.Render() call. Since the preview pane is now always
// visible (shared across Crystal / Axis / Filter tabs), the gate condition
// is modal-open rather than crystal-tab-active.
bool IsEditModalOpen() {
  return g_active_modal == ActiveModal::kOpen;
}

EditModalTarget GetEditModalTarget() {
  if (!IsEditModalOpen()) {
    return { -1, -1 };
  }
  return { g_modal_layer_idx, g_modal_entry_idx };
}

namespace {
// Three-state positional-index compensation shared by every consumer that holds an index into a
// vector an element was just erased from — a layer_idx into state.layers, an entry_idx into a
// layer's entries: the referenced element is gone (-1), shifted down (decremented), or unaffected.
// The -1 is deliberate rather than "leave it and let it fall out of range": only a deleted LAST
// element goes out of range on its own; a deleted middle one leaves the old index in range and
// pointing at whichever element moved into that slot.
int CompensatePositionalIndexForDeletion(int idx, int deleted_idx) {
  if (idx == deleted_idx) {
    return -1;
  }
  if (idx > deleted_idx) {
    return idx - 1;
  }
  return idx;
}

// The move counterpart of the deletion rule above, for an element taken out at from_idx and
// reinserted at to_idx (std::rotate semantics): the moved element follows itself to to_idx, every
// element strictly between the two positions shifts one step toward from_idx, the rest stay put.
// Nothing is removed, so unlike the deletion rule there is no -1 outcome.
int CompensatePositionalIndexForMove(int idx, int from_idx, int to_idx) {
  if (idx == from_idx) {
    return to_idx;
  }
  if (from_idx < to_idx && idx > from_idx && idx <= to_idx) {
    return idx - 1;
  }
  if (from_idx > to_idx && idx >= to_idx && idx < from_idx) {
    return idx + 1;
  }
  return idx;
}
}  // namespace

void NotifyEntryDeleted(GuiState& state, int layer_idx, int deleted_entry_idx) {
  if (g_active_modal == ActiveModal::kOpen && layer_idx == g_modal_layer_idx) {
    const int compensated = CompensatePositionalIndexForDeletion(g_modal_entry_idx, deleted_entry_idx);
    if (compensated < 0) {
      // Same close as the bounds guard in RenderEditModals performs — one behaviour, reached from
      // the two directions a delete can come from.
      g_active_modal = ActiveModal::kNone;
    } else {
      g_modal_entry_idx = compensated;
    }
  }
  // Independent of the modal: the armed "Link to..." source names an entry by position too.
  if (state.pick_link_source.has_value() && state.pick_link_source->layer_idx == layer_idx) {
    const int compensated = CompensatePositionalIndexForDeletion(state.pick_link_source->entry_idx, deleted_entry_idx);
    if (compensated < 0) {
      state.pick_link_source.reset();  // the armed entry is gone: end pick mode (see edit_modals.hpp)
    } else {
      state.pick_link_source->entry_idx = compensated;
    }
  }
  // And the duplicate flash names an entry by position too (GuiState::DuplicateFlash). Same rule
  // as the pick source: the deleted target ends the flash, a target after the erase follows its
  // entry down — a flash that stayed behind would light the card that moved into the slot.
  if (state.duplicate_flash.has_value() && state.duplicate_flash->layer_idx == layer_idx) {
    const int compensated = CompensatePositionalIndexForDeletion(state.duplicate_flash->entry_idx, deleted_entry_idx);
    if (compensated < 0) {
      state.duplicate_flash.reset();
    } else {
      state.duplicate_flash->entry_idx = compensated;
    }
  }
}

void NotifyEntryMoved(GuiState& state, int layer_idx, int from_idx, int to_idx) {
  if (from_idx == to_idx) {
    return;
  }
  if (g_active_modal == ActiveModal::kOpen && layer_idx == g_modal_layer_idx) {
    g_modal_entry_idx = CompensatePositionalIndexForMove(g_modal_entry_idx, from_idx, to_idx);
  }
  if (state.pick_link_source.has_value() && state.pick_link_source->layer_idx == layer_idx) {
    state.pick_link_source->entry_idx =
        CompensatePositionalIndexForMove(state.pick_link_source->entry_idx, from_idx, to_idx);
  }
  // The duplicate flash rides the same rule (see NotifyEntryDeleted): it denotes the entry, not
  // the slot, so a reorder keeps the fade on the card it armed on.
  if (state.duplicate_flash.has_value() && state.duplicate_flash->layer_idx == layer_idx) {
    state.duplicate_flash->entry_idx =
        CompensatePositionalIndexForMove(state.duplicate_flash->entry_idx, from_idx, to_idx);
  }
}

void NotifyLayerDeleted(GuiState& state, int deleted_layer_idx) {
  if (g_active_modal == ActiveModal::kOpen) {
    const int compensated = CompensatePositionalIndexForDeletion(g_modal_layer_idx, deleted_layer_idx);
    if (compensated < 0) {
      // Every entry the modal could have been editing went with the layer.
      g_active_modal = ActiveModal::kNone;
    } else {
      g_modal_layer_idx = compensated;
    }
  }
  // Independent of the modal: the armed "Link to..." source and the colour-class refs name layers
  // by position too, and both outlive any modal, so they follow the erase every time.
  if (state.pick_link_source.has_value()) {
    const int compensated = CompensatePositionalIndexForDeletion(state.pick_link_source->layer_idx, deleted_layer_idx);
    if (compensated < 0) {
      state.pick_link_source.reset();  // the armed entry went with its layer: end pick mode
    } else {
      state.pick_link_source->layer_idx = compensated;
    }
  }
  // The duplicate flash follows a surviving layer the same way; its own layer going away ends it.
  if (state.duplicate_flash.has_value()) {
    const int compensated = CompensatePositionalIndexForDeletion(state.duplicate_flash->layer_idx, deleted_layer_idx);
    if (compensated < 0) {
      state.duplicate_flash.reset();
    } else {
      state.duplicate_flash->layer_idx = compensated;
    }
  }
  for (ColorClassConfig& cls : state.raypath_color) {
    for (ColorClassRefConfig& ref : cls.match) {
      ref.layer_idx = CompensatePositionalIndexForDeletion(ref.layer_idx, deleted_layer_idx);
    }
  }
}

namespace {
// Defined further down, in the same anonymous namespace as the modal edit buffers it applies.
void CommitAllBuffersImmediate(GuiState& state);

// The one question the Staged OK button's disabled state and Duplicate's reject path both ask:
// does the Filter tab hold a draft the commit refuses to write? A blank row validates kValid (the
// "empty ≡ no filter" rule lives in the committer, not here); a half-typed or malformed row
// blocks. `g_filter_remove_intent` short-circuits it: an explicit removal always commits.
//
// Single predicate, two consumers, so the OK button and the reject path can never disagree — that
// is the same "must never disagree" pairing SummandRowBlocksCommit was extracted for, one level
// up. Returns the 0-based index of the first blocking row with its verdict (the OK gate spells the
// tooltip from it), or index -1 when every row commits. CurrentValidationKind is the forward
// declaration near the top of the file; its definition sits with the filter commit body below.
struct BlockingSummandRow {
  int index = -1;
  GuiValidationResult verdict;
};
BlockingSummandRow FirstBlockingSummandRow() {
  if (g_filter_remove_intent) {
    return {};
  }
  const auto kind = CurrentValidationKind();
  for (size_t i = 0; i < g_summand_rows.size(); ++i) {
    const auto v = ValidateSummandText(g_summand_rows[i].text, kind);
    if (SummandRowBlocksCommit(v.state)) {
      return { static_cast<int>(i), v };
    }
  }
  return {};
}
}  // namespace

void StartLinkPickMode(GuiState& state, int layer_idx, int entry_idx) {
  if (g_active_modal == ActiveModal::kOpen) {
    // Commit whichever entry the modal is bound to — that is the one whose buffers are in flight.
    //
    // Today it is always `entry_idx`: the modal is a blocking popup, so a click aimed at another
    // card behind it never reaches that card, and the only caller that can run with a modal open is
    // the modal's own "Link to..." button, which passes the entry the modal is bound to. The commit
    // is written against g_modal_* rather than against `entry_idx` anyway, because THAT is where
    // the in-flight buffers belong — reading the argument here would make this correct only for as
    // long as the two cannot diverge, which is a property of the popup being blocking rather than
    // of anything in this function.
    CommitAllBuffersImmediate(state);
    g_active_modal = ActiveModal::kNone;
  }
  state.pick_link_source = GuiState::EntryRef{ layer_idx, entry_idx };
}

bool ModalEditCommittable() {
  // No modal open: nothing in flight, nothing a rebind could lose. With one open, the answer is
  // the OK button's own gate — see FirstBlockingSummandRow.
  return g_active_modal != ActiveModal::kOpen || FirstBlockingSummandRow().index < 0;
}

void CommitModalEditBuffers(GuiState& state) {
  if (g_active_modal != ActiveModal::kOpen) {
    return;
  }
  // The shared commit body (diff-gated: an untouched editor commits nothing). Deliberately NOT
  // StartLinkPickMode's shape — that one also closes the modal and arms pick mode; Duplicate
  // commits and keeps the editor, because its next step rebinds it to the clone.
  CommitAllBuffersImmediate(state);
}

EditTarget GetActiveTabAsEditTarget() {
  switch (g_active_tab) {
    case ActiveTab::kCrystal:
      return EditTarget::kCrystal;
    case ActiveTab::kAxis:
      return EditTarget::kAxis;
    case ActiveTab::kFilter:
      return EditTarget::kFilter;
  }
  return EditTarget::kCrystal;
}

namespace {
// Defined further down alongside the spectrum-modal statics (same anonymous namespace, this TU).
void ResetSpectrumModalStateGlobals();
}  // namespace

void CloseEditModalOnDocumentReset() {
  g_active_modal = ActiveModal::kNone;
  g_modal_layer_idx = -1;
  g_modal_entry_idx = -1;
  g_modal_view_crystal_id = -1;
  g_crystal_buf = {};
  g_crystal_buf_snapshot = {};
  g_axis_buf[0] = {};
  g_axis_buf[1] = {};
  g_axis_buf[2] = {};
  g_axis_buf_snapshot[0] = {};
  g_axis_buf_snapshot[1] = {};
  g_axis_buf_snapshot[2] = {};
  g_axis_label_buf = AxisPreset::kRandom;  // the field default; {} would spell kColumn
  g_axis_label_buf_snapshot = AxisPreset::kRandom;
  g_filter_top = {};
  g_filter_top_snapshot = {};
  g_summand_rows.clear();
  g_summand_rows_snapshot.clear();
  // The rows went with the document; the keyboard session state is not a survivor.
  ClearSummandKeyboardSession();
  g_filter_present_baseline = false;
  g_filter_remove_intent = false;
  g_entry_buf = {};  // {} is the field default (100.0 / enabled) via the struct's member initializers
  g_entry_buf_snapshot = {};
  g_pull_adopted = {};
  // A deferred open was for the modal that just closed.
  g_pending_open = false;
  g_pending_tab_select = false;
  g_modal_mesh_hash = 0;
  g_modal_preview_epoch++;  // New preview session: reset the animation ticker (epoch-keyed)
}

void ResetModalState() {
  ResetSpectrumModalStateGlobals();  // clear the spectrum-editor statics too (Major: test isolation)
  CloseEditModalOnDocumentReset();
  g_active_tab = ActiveTab::kCrystal;
  // No mode reset here, and none is needed: modal_immediate_mode is re-adopted from the saved
  // preference at every open boundary (OpenEditModal), so a stale session value cannot leak into
  // the next case's editor. The preference holder itself is the harness's to reset
  // (ResetUserDefaultsChannels), not this production teardown's.
  g_next_summand_row_uid = 0;
  std::memset(g_saved_rotation, 0, sizeof(g_saved_rotation));
  g_saved_zoom = 1.0f;
  // The window's height, which a user's drag keeps for the process; in a single-process suite that
  // is a case handing its drag to the next one. Following the content again is enough to undo it:
  // the next request is made with ImGuiCond_Always, which (unlike FirstUseEver) is never used up.
  ResetHeightFollow(g_edit_modal_height);
  g_edit_modal_fixed_part_h = 0.0f;
  g_edit_modal_flex_pane_min_h = 0.0f;
  g_test_edit_modal_max_h_override = -1.0f;
  // Mirrors the height-state reset above: without this, a test that reads a header's y before the
  // Expanded layout has redrawn this process would see a previous case's stale coordinate instead
  // of the "not drawn yet" sentinel (code-review round 1 Minor-1).
  g_modal_section_header_y = { -1.0f, -1.0f, -1.0f };
  g_summary_measured_wrapped_height = -1.0f;
  // The axis chips' per-crystal memory would otherwise leak a case's exploration into the next
  // one running in this process (see g_axis_preset_memory's comment for the production clear).
  ClearAxisPresetMemory();
}

void ClearAxisPresetMemory() {
  g_axis_preset_memory.clear();
}

EditModalBuffers GetEditModalBuffers() {
  EditModalBuffers out;
  if (g_active_modal != ActiveModal::kOpen) {
    return out;
  }
  out.crystal = g_crystal_buf;
  out.axis[0] = g_axis_buf[0];
  out.axis[1] = g_axis_buf[1];
  out.axis[2] = g_axis_buf[2];
  out.axis_preset = g_axis_label_buf;
  // The crystal copy carries the label too, so a test reading buffers.crystal never sees the
  // stale open-time value.
  out.crystal.axis_preset = g_axis_label_buf;
  out.filter_top = g_filter_top;
  out.filter_rows.reserve(g_summand_rows.size());
  for (const SummandRowBuf& row : g_summand_rows) {
    out.filter_rows.emplace_back(row.text);
  }
  out.entry_proportion = g_entry_buf.proportion;
  out.entry_enabled = g_entry_buf.enabled;
  return out;
}

float TestGetModalSectionHeaderY(const char* title) {
  for (size_t i = 0; i < kModalSectionTitles.size(); ++i) {
    if (std::strcmp(kModalSectionTitles[i], title) == 0) {
      return g_modal_section_header_y[i];
    }
  }
  return -1.0f;
}

void TestSetEditModalMaxHeightOverride(float max_h) {
  g_test_edit_modal_max_h_override = max_h;
}

float TestPreviewSummaryReservedHeight() {
  return PreviewSummaryReservedHeight();
}

float TestGetSummaryMeasuredWrappedHeight() {
  return g_summary_measured_wrapped_height;
}

bool IsCurrentModalDApplicable() {
  const int ly = g_modal_layer_idx;
  const int en = g_modal_entry_idx;
  if (ly < 0 || ly >= static_cast<int>(g_state.layers.size())) {
    return false;
  }
  if (en < 0 || en >= static_cast<int>(g_state.layers[ly].entries.size())) {
    return false;
  }
  const auto& entry_ref = g_state.layers[ly].entries[en];
  return SymmetryAvailabilityFor(g_state.crystals[entry_ref.crystal_id]).d;
}

// See edit_modals.hpp. Propagate a filter_id change from one entry to all entries that were
// "linked" with it before the change — the same (crystal_id, old_filter_id) pair. Preserves the
// "linked group is an atomic share unit" semantic when a filter is added or removed: editing one
// card's filter must also flip the linked siblings' filter_id so the group stays coherent
// (otherwise the fa-link badge disappears the moment a filter is added to a previously
// filter-less linked group). Mutating pool slot contents in-place (filter edit on an already-bound
// slot) is unaffected — siblings see the new content via the shared filter_id.
void PropagateFilterIdToLinked(GuiState& state, int crystal_id, std::optional<int> old_filter_id,
                               std::optional<int> new_filter_id) {
  if (new_filter_id == old_filter_id) {
    return;  // nothing changed; in-place edit, siblings already see it
  }
  for (auto& layer : state.layers) {
    for (auto& other : layer.entries) {
      if (other.crystal_id == crystal_id && other.filter_id == old_filter_id) {
        other.filter_id = new_filter_id;
      }
    }
  }
}

// See edit_modals.hpp. Write the materialized FilterConfig into the pool, updating entry.filter_id
// (existing slot or new append). When append is needed (entry had no filter), propagate the new
// filter_id to entries that were linked with `entry` at (crystal_id, None) so the group stays
// coherent.
void WriteFilterToPool(GuiState& state, EntryCard& entry, const FilterConfig& filter) {
  if (entry.filter_id.has_value()) {
    state.filters[*entry.filter_id] = filter;
  } else {
    const std::optional<int> old_filter_id = entry.filter_id;
    entry.filter_id = static_cast<int>(state.filters.size());
    state.filters.push_back(filter);
    PropagateFilterIdToLinked(state, entry.crystal_id, old_filter_id, entry.filter_id);
  }
}

namespace {

// Validation kind based on the in-flight Crystal-tab buffer (not the entry),
// because the user may switch crystal type before committing — the validator
// should match what will actually be written on OK. Single source of truth
// for the Filter sub-panel and the modal-level OK gate.
LUMICE_CrystalKind CurrentValidationKind() {
  return (g_crystal_buf.type == CrystalType::kPrism) ? LUMICE_CRYSTAL_PRISM : LUMICE_CRYSTAL_PYRAMID;
}

// Filter-tab dirty predicate. Compares the shared top fields (name / action /
// sym_*) and the committable SoP (the row texts, blanks dropped) against the
// baseline — the pool's own filter as of the last sync, which holds no blank
// rows either. Since SummandText::operator== only compares `.text`, the parsed
// factors cache is intentionally excluded — text is the single canonical form.
//
// Used by both the tab-label dirty mark in RenderEditModals AND the
// `buf_changed` gate inside ApplyBuffersToEntry (commit decision) so both
// consumers share one definition.
bool IsFilterDirty() {
  if (g_filter_top != g_filter_top_snapshot) {
    return true;
  }
  return BuildCommittableSop(g_summand_rows) != g_summand_rows_snapshot;
}

// Result of applying edit buffers back to the entry. Used by both commit paths
// to decide which dirty-notification side effects to fire.
//
// ID-pool model: "entry_changed" covers both pool-content mutation (writing the
// edited buffer back to state.crystals[entry.crystal_id]) AND entry-ref id
// changes; the commit path computes it by comparing the pool slot before vs
// after the write, plus the entry's own id fields.
struct ApplyBuffersResult {
  bool valid;          // false if g_modal_layer_idx / g_modal_entry_idx out of range
  bool entry_changed;  // crystal/axis/filter content or entry ids changed
};

// Single source of truth for buffer→entry field assignment. Both
// CommitAllBuffers (Staged OK) and CommitAllBuffersImmediate (Immediate
// per-frame) delegate here. Post task-classic-params-migration (T2) both callers
// only branch on `entry_changed` (as a local early-return gate for GUI-cache
// invalidation) — the resim/hard-reset lane is derived centrally by
// gui_state_reconcile.cpp from field diffs, so neither caller writes MarkDirty /
// MarkStructHardDirty here anymore.
//
// Adding a new edit-buffer field? Update this function, SyncBaselineFromPool AND
// PullBuffersFromPool in the same change (the three drive the commit path, the baseline and the
// per-frame pull; a field missing from the pull is a field the push overwrites blind).
ApplyBuffersResult ApplyBuffersToEntry(GuiState& state) {
  const int ly = g_modal_layer_idx;
  const int en = g_modal_entry_idx;
  if (ly < 0 || ly >= static_cast<int>(state.layers.size()) || en < 0 ||
      en >= static_cast<int>(state.layers[ly].entries.size())) {
    return { false, false };
  }
  auto& entry = state.layers[ly].entries[en];

  // Diff-gate (ID-pool model): the entry struct itself only carries ids; the
  // crystal/filter content lives in the pool. Compare pool-slot content (and
  // entry's filter_id) before vs after the write to detect "anything changed"
  // for MarkDirty / render-invalidation decisions.
  const EntryCard old_entry = entry;
  const CrystalConfig old_crystal = state.crystals[entry.crystal_id];
  const std::optional<FilterConfig> old_filter =
      entry.filter_id.has_value() ? std::optional<FilterConfig>{ state.filters[*entry.filter_id] } : std::nullopt;

  // Write Crystal-tab buffer back into the pool slot referenced by entry.
  // Every entry sharing entry.crystal_id will observe this on next render.
  CrystalConfig& pool_crystal = state.crystals[entry.crystal_id];
  pool_crystal = g_crystal_buf;
  pool_crystal.zenith = g_axis_buf[0];
  pool_crystal.azimuth = g_axis_buf[1];
  pool_crystal.roll = g_axis_buf[2];
  pool_crystal.axis_preset = g_axis_label_buf;

  // Entry-private scalars (weight / participation) — the entry bar's buffers. No pool slot, no
  // propagation: these land on the entry struct itself, and the `entry != old_entry` diff below
  // picks them up through EntryCard::operator==, so no second change channel is needed.
  entry.proportion = g_entry_buf.proportion;
  entry.enabled = g_entry_buf.enabled;

  // The pool writes below go through PropagateFilterIdToLinked / WriteFilterToPool (edit_modals.hpp),
  // the two primitives this function used to hold as local lambdas — promoted so the analysis
  // panel's "Exclude this raypath" binds a filter the same way the OK button does.

  // H5 sum-of-products commit. Three exit paths:
  //   1. Explicit Remove Filter (intent flag): drop filter_id unconditionally,
  //      skip row validation.
  //   2. Effectively-empty SoP (no non-blank rows): drop filter_id — matches
  //      the pre-task "empty raypath ≡ no filter" UX under H5 semantics.
  //   3. At least one non-blank row, all rows validate as kValid: materialize
  //      the (blank-stripped) SoP into the pool. Rows that are kIncomplete /
  //      kInvalid gate the write out (mirrors the pre-task per-type kValid gate).
  if (g_filter_remove_intent) {
    const std::optional<int> old_filter_id = entry.filter_id;
    entry.filter_id = std::nullopt;
    PropagateFilterIdToLinked(state, entry.crystal_id, old_filter_id, entry.filter_id);
    g_filter_remove_intent = false;
  } else {
    const bool buf_changed = IsFilterDirty();
    // Blank rows are dropped on the way to the pool — see BuildCommittableSop for why.
    SumOfProducts sop = BuildCommittableSop(g_summand_rows);
    if (sop.empty()) {
      // No non-blank rows ≡ no filter.
      const std::optional<int> old_filter_id = entry.filter_id;
      entry.filter_id = std::nullopt;
      PropagateFilterIdToLinked(state, entry.crystal_id, old_filter_id, entry.filter_id);
    } else if (g_filter_present_baseline || buf_changed) {
      const auto kind = CurrentValidationKind();
      bool all_valid = true;
      for (const auto& row : g_summand_rows) {
        const auto v = ValidateSummandText(row.text, kind);
        if (SummandRowBlocksCommit(v.state)) {
          all_valid = false;
          break;
        }
      }
      if (all_valid) {
        FilterConfig out;
        out.name = g_filter_top.name;
        out.action = g_filter_top.action;
        out.sym_p = g_filter_top.sym_p;
        out.sym_b = g_filter_top.sym_b;
        out.sym_d = g_filter_top.sym_d;
        out.param = std::move(sop);
        WriteFilterToPool(state, entry, out);
      }
    }
  }

  // Recompute filter content post-write to compare against the pre-write
  // snapshot. The entry-ref filter_id may have flipped (set/cleared) and/or
  // its pool slot content may have changed.
  const std::optional<FilterConfig> new_filter =
      entry.filter_id.has_value() ? std::optional<FilterConfig>{ state.filters[*entry.filter_id] } : std::nullopt;
  const bool crystal_changed = pool_crystal != old_crystal;
  const bool filter_changed = new_filter != old_filter;
  const bool entry_changed = crystal_changed || filter_changed || entry != old_entry;
  return { true, entry_changed };
}

// Staged OK path and Immediate per-frame path share the same commit body: apply
// the buffer to the pool, then invalidate GUI-side caches (thumbnail + crystal
// mesh hash). The resim/hard-reset lane is derived centrally by
// gui_state_reconcile.cpp — pool content diffs promote to soft, filter pool /
// presence changes promote to hard. That covers what the pre-T2 code did via
// unconditional MarkDirty+MarkStructHardDirty (staged) and the local
// filter_changed-gated MarkStructHardDirty (immediate); those two paths now share a
// single source of truth, closing S6.
void CommitAllBuffers(GuiState& state) {
  const auto r = ApplyBuffersToEntry(state);
  if (!r.valid || !r.entry_changed) {
    return;
  }
  // Invalidate by crystal_id: all entries sharing this crystal get a fresh thumbnail.
  g_thumbnail_cache.Invalidate(state.layers[g_modal_layer_idx].entries[g_modal_entry_idx].crystal_id);
  g_crystal_mesh_hash = -1;
}

void CommitAllBuffersImmediate(GuiState& state) {
  const auto r = ApplyBuffersToEntry(state);
  if (!r.valid || !r.entry_changed) {
    return;
  }
  g_thumbnail_cache.Invalidate(state.layers[g_modal_layer_idx].entries[g_modal_entry_idx].crystal_id);
  g_crystal_mesh_hash = -1;
}

// Centralized cleanup for every path that causes BeginPopup* to return false
// on the frame after a close was requested. Two branches:
//   1. Immediate normal close (bottom Close / Esc / click-outside): changes
//      are already committed every frame, so just clear g_active_modal.
//      Trackball edits are user-intentional in Immediate mode — don't revert.
//   2. Staged close (Cancel button / title-bar × / Esc): revert trackball to
//      the Open-time snapshot and clear g_active_modal. This branch also
//      covers the deleted-entry race (the in-body guard calls
//      CloseCurrentPopup when indices go out of range); the trackball restore
//      is idempotent and harmless when the entry is already gone.
void HandlePopupClosed(GuiState& state) {
  if (state.modal_immediate_mode) {
    g_active_modal = ActiveModal::kNone;
    // Terminal close: the keyboard session ends with it.
    ClearSummandKeyboardSession();
    return;
  }
  std::memcpy(g_crystal_rotation, g_saved_rotation, sizeof(g_crystal_rotation));
  g_crystal_zoom = g_saved_zoom;
  g_crystal_mesh_hash = -1;
  g_active_modal = ActiveModal::kNone;
  ClearSummandKeyboardSession();
}

// Renders the TabBar and the three tab bodies. Drawn only by the Compact layout (the Expanded
// layout has no tab bar and calls the three content functions directly); layout-dependent geometry
// is handled by the caller's BeginChild sizing.
void RenderModalTabBar(GuiState& state, const char* crystal_label, const char* axis_label, const char* filter_label,
                       ImGuiTabItemFlags crystal_flags, ImGuiTabItemFlags axis_flags, ImGuiTabItemFlags filter_flags) {
  // Note: the layout selector lives on the bottom button row (a view preference
  // beside the mode badge in Staged; gui-polish-v15 round 2 UX feedback). See
  // RenderEditModals below.
  //
  // task-fix-modal-edit-state-leak — per-entry ID scope for all tab *content*.
  // The "Edit Entry" window is a single persistent ImGui window reused for every
  // entry, and the content widgets carry entry-agnostic IDs: filter rows reset
  // their uid counter to 0 on each OpenEditModal (so the first row is always
  // "##row_text_0"), and Crystal/Axis fields use fixed labels ("##Height##..").
  // In Immediate mode the "Edit Entry" window is non-blocking, so a crystal-card
  // click (a raw hit-test in panels.cpp — never a real ImGui widget) can switch
  // the modal to another entry while an InputText is still mid-edit. Because the
  // new entry's widget reuses the SAME ImGuiID, ImGui treats it as the same
  // control and replays the previous entry's edit into it via
  // g.InputTextDeactivatedState (the deferred deactivation-writeback path,
  // imgui_widgets.cpp: "Handle reapplying final data on deactivation") — the
  // uncommitted text leaks into the newly selected entry. Scoping each tab's
  // content by (layer, entry) makes the IDs differ across entries, so none of
  // ImGui's per-ID caches (ActiveId / InputTextState / InputTextDeactivatedState)
  // can bleed one entry's edit into another. The TabBar / TabItem IDs are left
  // unscoped on purpose — the tab-selection state machine (g_pending_tab_select
  // + ImGuiTabItemFlags_SetSelected) is delicate and must keep a stable identity.
  const int entry_layer = g_modal_layer_idx;
  const int entry_index = g_modal_entry_idx;
  // The tab bodies below read g_pull_adopted; it is only meaningful if this frame's pull wrote it.
  assert(g_pull_generation == ImGui::GetFrameCount() && "PullBuffersFromPool must run before the tab bar each frame");
  const ActiveTab tab_before_render = g_active_tab;
  if (ImGui::BeginTabBar("##edit_modal_tabs")) {
    if (ImGui::BeginTabItem(crystal_label, nullptr, crystal_flags)) {
      g_active_tab = ActiveTab::kCrystal;
      ImGui::PushID(entry_layer);
      ImGui::PushID(entry_index);
      RenderCrystalModal(state);
      ImGui::PopID();
      ImGui::PopID();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(axis_label, nullptr, axis_flags)) {
      g_active_tab = ActiveTab::kAxis;
      ImGui::PushID(entry_layer);
      ImGui::PushID(entry_index);
      RenderAxisModal(state);
      ImGui::PopID();
      ImGui::PopID();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(filter_label, nullptr, filter_flags)) {
      g_active_tab = ActiveTab::kFilter;
      ImGui::PushID(entry_layer);
      ImGui::PushID(entry_index);
      RenderFilterModal();
      ImGui::PopID();
      ImGui::PopID();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    // Consumed pending selection after BeginTabItem reads the flag.
    g_pending_tab_select = false;
    // A parked keyboard focus request belongs to the tab that armed it: leaving Filter parks it
    // for good (the rows and their source semantics survive; the request does not). The Expanded
    // layout has no tab bar and renders all three sections, so it has no switch to guard.
    if (tab_before_render != g_active_tab && g_active_tab != ActiveTab::kFilter) {
      ClearSummandKeyboardSession();
    }
  }
}

// ---- Expanded layout: "everything expanded, no tab bar" ----
// The tab-bar substitute for modal_layout_compact=false, counterpart to RenderModalTabBar above.
// RenderCrystalModal / RenderAxisModal / RenderFilterModal are called exactly as RenderModalTabBar
// calls them (same PushID(layer)/PushID(entry) scoping): those three functions know nothing about
// which layout is drawing them.

// Rows budgeted for the Axis section's label row + Reset row + its (up to) three AxisDist
// controls (~11 rows) plus a small margin, so it gets a fixed short height and Filter (the content
// that actually grows, up to kMaxSummandRows) gets the rest of the column.
constexpr float kModalAxisSectionRows = 12.0f;

// Dirty-mark equivalent of RenderModalTabBar's " *"-suffixed tab labels: with no tab bar here to
// carry the mark, it moves into the section header's own label. The header is the app's standard
// one (ImGui::SeparatorText, as the right panel's groups and the Summary page use) — not a tab
// look-alike: the three sections are all on screen at once, and a tab would promise a switch that
// clicking it never makes.
static void RenderModalSectionHeader(const char* title, bool dirty, bool show_dirty) {
  const bool marked = show_dirty && dirty;
  const std::string marked_label = marked ? std::string(title) + " *" : std::string();
  ImGui::SeparatorText(marked ? marked_label.c_str() : title);
  for (size_t i = 0; i < kModalSectionTitles.size(); ++i) {
    if (std::strcmp(kModalSectionTitles[i], title) == 0) {
      g_modal_section_header_y[i] = ImGui::GetItemRectMin().y;
    }
  }
}

// The height RenderModalSectionHeader advances the cursor by: SeparatorText's own item height
// (imgui_widgets.cpp SeparatorTextEx — one text line plus SeparatorTextPadding.y both sides, at
// least the border's thickness) and the ItemSpacing after it. Kept next to the function it
// describes so a change of header style changes both.
static float ModalSectionHeaderHeight() {
  const ImGuiStyle& style = ImGui::GetStyle();
  return std::max(ImGui::GetTextLineHeight() + style.SeparatorTextPadding.y * 2.0f, style.SeparatorTextBorderSize) +
         style.ItemSpacing.y;
}

// Column content height: same 17-row "tallest crystal layout" budget as RenderEditModals's own
// kModalContentHeight, minus that constant's tab-bar row (kToolRow) — the Expanded layout draws no
// tab bar, so nothing accounts for its height here.
static float ModalTwoColumnContentHeight() {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float row_h = ImGui::GetFrameHeightWithSpacing();
  const float v_pad = style.WindowPadding.y * 2.0f + style.ItemSpacing.y;
  return 17.0f * row_h + v_pad;
}

// The flexible pane's height this frame (see g_edit_modal_height). `budget` is what the pane asks
// for when there is room — its content-sized height, the one it had while the window was
// AlwaysAutoResize. While the window follows its content the pane takes its budget unless the work
// area (`max_h`) cannot fit it, in which case it gives up the overflow and the window fits without
// scrolling; once the user owns the height, the pane is whatever the window has left, above or
// below the budget, down to `floor_h`. Must be called from the Edit Entry window itself, not from
// inside a child.
static float EditModalFlexPaneHeight(float budget, float floor_h, float max_h) {
  float h = budget;
  if (g_edit_modal_fixed_part_h > 0.0f) {
    const bool user_owns = !g_edit_modal_height.follows_content;
    const float room = (user_owns ? ImGui::GetWindowHeight() : max_h) - g_edit_modal_fixed_part_h;
    h = user_owns ? room : std::min(budget, room);
  }
  // Floored so the window's content never measures half a pixel past its height (a scrollbar
  // appearing would take width from the pinned layout).
  h = std::floor(std::max(h, floor_h));
  g_edit_modal_flex_pane_h = h;
  g_edit_modal_flex_pane_min_h = floor_h;
  return h;
}

// Expanded layout: preview+Crystal in a left column; Axis (short, fixed) stacked over Filter (gets
// the remaining height) in a right column. No tab bar.
static void RenderModalTwoColumn(GuiState& state, bool crystal_dirty, bool axis_dirty, bool filter_dirty,
                                 bool show_dirty, float max_h) {
  const int entry_layer = g_modal_layer_idx;
  const int entry_index = g_modal_entry_idx;
  assert(g_pull_generation == ImGui::GetFrameCount() &&
         "PullBuffersFromPool must run before the Expanded column layout each frame");
  const ImGuiStyle& style = ImGui::GetStyle();
  const float row_h = ImGui::GetFrameHeightWithSpacing();
  const float header_h = ModalSectionHeaderHeight();
  const float axis_h = kModalAxisSectionRows * row_h + style.WindowPadding.y * 2.0f;
  // The Crystal header sits level with the Filter header, by construction rather than by three
  // constants happening to agree: the preview image takes exactly the height the right column
  // spends above its Filter header (Axis header + Axis section), less the tool row the left column
  // has under its image. Both columns start at the same y and put one ItemSpacing after their last
  // block (image's tool row / Axis child), so equal heights here are equal header y there — which
  // test_edit_modal.cpp's alignment case checks on screen. A change to the Axis rows, the font or
  // the UI scale moves both headers together.
  const float above_filter_h = header_h + axis_h;
  // The summary line under the tool row is paid for out of the image, not added on top of it: the
  // left column's block above its Crystal header stays exactly above_filter_h tall. The 1 px floor
  // is not reached — the Axis section alone is several rows, far above two text lines.
  const float summary_h = PreviewSummaryReservedHeight();
  const float preview_px = std::max(1.0f, above_filter_h - row_h - summary_h);
  // Budget: the preview block (+ the child-padding allowance Compact's top pane carries), then the
  // same 17-row Crystal content budget as Compact. Floor: everything above the Filter header plus
  // a few Filter rows; below that the left column's Crystal table scrolls inside its child.
  const float column_budget_h = preview_px + row_h + summary_h + style.WindowPadding.y * 2.0f +
                                style.ItemSpacing.y * 2.0f + ModalTwoColumnContentHeight();
  const float column_floor_h = above_filter_h + style.ItemSpacing.y + header_h + kEditModalFlexPaneMinRows * row_h;
  const float column_h = EditModalFlexPaneHeight(column_budget_h, column_floor_h, max_h);

  // Column widths are 1x design units, like the outer window's fixed width. Convert once
  // to layout coordinates; the live style spacing and font metrics are already scaled.
  ImGui::BeginChild("##modal_expanded_left", ImVec2(UiPx(kModalColumnWidthCrystal), column_h), ImGuiChildFlags_None);
  RenderCrystalPreviewPane(state, preview_px);
  RenderModalSectionHeader("Crystal", crystal_dirty, show_dirty);
  ImGui::PushID(entry_layer);
  ImGui::PushID(entry_index);
  RenderCrystalModal(state);
  ImGui::PopID();
  ImGui::PopID();
  ImGui::EndChild();

  ImGui::SameLine();

  ImGui::BeginChild("##modal_expanded_right", ImVec2(UiPx(kModalColumnWidthAxisOrFilter), column_h),
                    ImGuiChildFlags_None);
  RenderModalSectionHeader("Axis", axis_dirty, show_dirty);
  ImGui::BeginChild("##modal_expanded_axis", ImVec2(-FLT_MIN, axis_h), ImGuiChildFlags_None);
  ImGui::PushID(entry_layer);
  ImGui::PushID(entry_index);
  RenderAxisModal(state);
  ImGui::PopID();
  ImGui::PopID();
  ImGui::EndChild();
  RenderModalSectionHeader("Filter", filter_dirty, show_dirty);
  const float filter_h = std::max(0.0f, column_h - above_filter_h - style.ItemSpacing.y - header_h);
  ImGui::BeginChild("##modal_expanded_filter", ImVec2(-FLT_MIN, filter_h), ImGuiChildFlags_None);
  // The crossing's Tab ownership, Expanded's half of the pair: inside the rows' own nav window
  // (this child), before its first candidate (the row list's first row) has submitted. There is
  // no tab bar in this layout, so this point is the Expanded form of the same invariant the
  // Compact call site up in ##modal_bottom_pane satisfies — one authoritative handler, one call
  // per frame, each inside the window whose items the re-issued request is meant to score.
  RenderSummandTabGuard();
  ImGui::PushID(entry_layer);
  ImGui::PushID(entry_index);
  RenderFilterModal();
  ImGui::PopID();
  ImGui::PopID();
  ImGui::EndChild();
  ImGui::EndChild();
}

}  // namespace

void RenderEditModals(GuiState& state, GLFWwindow* window) {
  // Deferred OpenPopup: only Staged mode uses the popup stack. Immediate mode
  // drives visibility directly via g_active_modal → title_x_open (see below),
  // so it neither opens nor consults the popup stack.
  if (g_pending_open && g_active_modal == ActiveModal::kOpen) {
    if (!state.modal_immediate_mode) {
      ImGui::OpenPopup("Edit Entry");
    }
    g_pending_open = false;
  }

  // Index validity guard: if the target entry was deleted while modal is open, close it.
  if (g_active_modal == ActiveModal::kOpen) {
    bool valid = g_modal_layer_idx >= 0 && g_modal_layer_idx < static_cast<int>(state.layers.size()) &&
                 g_modal_entry_idx >= 0 &&
                 g_modal_entry_idx < static_cast<int>(state.layers[g_modal_layer_idx].entries.size());
    if (!valid) {
      g_active_modal = ActiveModal::kNone;
    }
  }

  // Pull: pool → buffers, before anything is drawn and before the Immediate push below. Every
  // frame the modal is open, whichever mode and whichever tab — see PullBuffersFromPool.
  if (g_active_modal == ActiveModal::kOpen) {
    PullBuffersFromPool(state);
  }

  // Size constraints: clamp modal max to the workarea of the monitor containing
  // the window center, so it cannot overflow a small secondary display. When
  // the helper cannot identify a monitor (headless tests, nullptr window), fall
  // back to an unbounded max rather than a primary-monitor default (avoids the
  // multi-monitor "primary bias" anti-pattern). That per-monitor bound is why this window does not
  // use ClampedSecondaryWindowMaxHeight (secondary_window_sizing.hpp), which reads the main
  // viewport only: Edit Entry is the one secondary window that routinely lives on another screen.
  // Width is pinned to each layout's own floor (Compact's tab body vs. the Expanded layout's two
  // columns); height is semi-variable — see g_edit_modal_height.
  const float min_w = UiPx(state.modal_layout_compact ? kEditModalMinWidthVertical : kEditModalMinWidthTwoColumn);
  // A layout switch changes what the content is, and a UI scale change changes how tall all of it
  // is: either way the window goes back to fitting its content, and the last frame's measurement
  // describes something that is no longer drawn. The width snaps with it (the constraint below
  // pins it; the request makes it happen this frame rather than on the next resize).
  static bool s_prev_modal_layout_compact = state.modal_layout_compact;
  const bool layout_switched = s_prev_modal_layout_compact != state.modal_layout_compact;
  s_prev_modal_layout_compact = state.modal_layout_compact;
  const bool scale_changed = WindowResizeCondForScale(g_edit_modal_sized_for_scale, ImGuiCond_None) == ImGuiCond_Always;
  if (layout_switched || scale_changed) {
    ResetHeightFollow(g_edit_modal_height);
    g_edit_modal_fixed_part_h = 0.0f;
    g_edit_modal_flex_pane_min_h = 0.0f;
  }
  float max_h = FLT_MAX;
  MonitorRect mon{};
  if (GetCurrentMonitorWorkArea(window, &mon)) {
    max_h = std::max(static_cast<float>(kMinWindowHeight), static_cast<float>(mon.h - kWindowDecorationMargin));
  }
  // Test-only: lets a gui_test force the work-area clamp path (EditModalFlexPaneHeight's
  // `!user_owns` branch) deterministically, standing in for a physical small-screen regression
  // (AC 1b) that this suite cannot otherwise exercise. See TestSetEditModalMaxHeightOverride.
  if (g_test_edit_modal_max_h_override >= 0.0f) {
    max_h = g_test_edit_modal_max_h_override;
  }
  // The shortest the user may drag it: everything that is not the flexible pane, plus the pane's own
  // floor — so the action row is always reachable without the window itself scrolling.
  const float min_h = std::min(max_h, g_edit_modal_fixed_part_h + g_edit_modal_flex_pane_min_h);
  // Called every frame this modal is open (fresh UiPx() each frame): ImGui clamps the live window
  // size into this bound at every Begin(), and a scale change also re-fits the height (above).
  ImGui::SetNextWindowSizeConstraints(ImVec2(min_w, min_h), ImVec2(min_w, max_h));
  const float requested_h = BeginHeightFollow(g_edit_modal_height, "Edit Entry", min_h, max_h);
  if (requested_h >= 0.0f) {
    ImGui::SetNextWindowSize(ImVec2(min_w, requested_h), ImGuiCond_Always);
  }
  // Mode dispatch: Staged → BeginPopupModal (blocks background, exposes title-bar ×
  // via p_open). Immediate → ImGui::Begin (regular window — external clicks pass
  // through, hover/focus work on background UI, window stays visible until an
  // explicit close via the bottom Close button or the title-bar ×).
  //
  // title_x_open initialization is load-bearing for Immediate: Begin uses it as
  // p_open, so code-driven close paths (Close button, title-bar ×)
  // set g_active_modal = kNone → next frame title_x_open = false → Begin returns
  // false → cleanup via HandlePopupClosed's !window_open branch. If this were
  // kept as `true` unconditionally, code-driven close in Immediate would fail
  // silently (window re-renders every frame with no assertion). Staged branch
  // is neutral: BeginPopupModal's visibility is governed by the popup stack,
  // p_open only controls whether the title-bar × renders.
  // Dual semantics:
  //   Immediate: doubles as Begin's p_open — drives window visibility. Initial
  //              value (g_active_modal==kOpen) → true while modal is open,
  //              → false the frame after any code-driven close (Close button /
  //              title ×), cleanly triggering !window_open cleanup.
  //   Staged:    governs only whether the title-bar × glyph renders;
  //              BeginPopupModal's visibility is determined by the popup stack.
  bool title_x_open = (g_active_modal == ActiveModal::kOpen);
  bool window_open = false;
  // Pin the dispatch mode for this frame: End/EndPopup must pair with the container we actually
  // opened here, whatever the field reads later in the frame.
  const bool dispatched_immediate = state.modal_immediate_mode;
  // H0 outer guard: the Immediate path uses ImGui::Begin, which — unlike
  // BeginPopupModal — keeps a registered ImGuiWindow in g.Windows and
  // continues rendering a tomb-stone title bar even when *p_open==false,
  // until the window is fully garbage-collected across frames. The standard
  // ImGui pattern for closing a window is to skip the entire Begin/End block
  // at the call site. Guard only the Immediate branch; Staged
  // BeginPopupModal on an empty popup stack already returns false without
  // leaving a stray title bar. Once this guard is in effect, the inner
  // race-case exit (dispatched_immediate && g_active_modal != kOpen →
  // End+return) is unreachable; it is retained as an idempotent safety net
  // for deleted-entry paths and will become reachable again only if this
  // guard is ever relaxed.
  if (dispatched_immediate && !title_x_open) {
    return;
  }
  if (dispatched_immediate) {
    // Keep the window always-on-top when dragged out to an independent OS
    // viewport. Without this, losing focus to the main GLFW window would
    // let the host window cover the detached modal. ViewportFlagsOverrideSet
    // applies only when the window actually becomes its own viewport; it is
    // a no-op while docked to the main viewport.
    ImGuiWindowClass window_class;
    window_class.ViewportFlagsOverrideSet = ImGuiViewportFlags_TopMost;
    ImGui::SetNextWindowClass(&window_class);
    // Center the modal on the main viewport ONLY on the very first creation
    // of this window within the process. After that, ImGui's in-memory
    // window settings remember the user's dragged position across close/
    // reopen cycles. ImGuiCond_Appearing would re-center every time the
    // window re-appears, which is not what we want.
    const ImGuiViewport* main_vp = ImGui::GetMainViewport();
    ImVec2 center(main_vp->Pos.x + main_vp->Size.x * 0.5f, main_vp->Pos.y + main_vp->Size.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    // NoDocking: with ImGuiConfigFlags_ViewportsEnable, this flag prevents docking into
    // the main window while still allowing the window to live in its own OS viewport when
    // dragged outside. Without NoDocking, users could accidentally dock the editor into a
    // main-window split which is not the intended layout.
    window_open = ImGui::Begin("Edit Entry", &title_x_open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse);
  } else {
    window_open = ImGui::BeginPopupModal("Edit Entry", &title_x_open, ImGuiWindowFlags_None);
  }
  if (!window_open) {
    // ImGui contract: Begin always pairs with End regardless of return value.
    // BeginPopupModal when it returns false must NOT be paired with EndPopup.
    if (dispatched_immediate) {
      ImGui::End();
    }
    // Either the container was never opened, or it was closed on the previous
    // frame. If the latter, run centralized cleanup so trackball restore /
    // g_active_modal reset converge through HandlePopupClosed.
    if (g_active_modal == ActiveModal::kOpen) {
      HandlePopupClosed(state);
    }
    return;
  }
  // Title-bar × close:
  //   Staged: CloseCurrentPopup → next-frame !window_open → HandlePopupClosed's
  //           Staged-cancel branch (trackball restore + g_active_modal reset).
  //           Cancel button / × / Esc share this single path.
  //   Immediate: no popup-stack entry to close — directly reset g_active_modal.
  //           Next frame Begin returns false → !window_open cleanup branch.
  if (!title_x_open) {
    if (dispatched_immediate) {
      g_active_modal = ActiveModal::kNone;
    } else {
      ImGui::CloseCurrentPopup();
    }
  }
  // Race case: the entry was deleted (index guard above set kNone) or user
  // just clicked the title-bar × in Immediate mode. Close the container body
  // for this frame; next frame's !window_open path runs HandlePopupClosed.
  if (g_active_modal != ActiveModal::kOpen) {
    if (dispatched_immediate) {
      ImGui::End();
    } else {
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    return;
  }

  // Snapshot the SetSelected flags BEFORE any BeginTabItem body runs —
  // each body writes g_active_tab, which would otherwise overwrite the
  // pending selection before later tabs (e.g. Filter) read it.
  const ImGuiTabItemFlags crystal_flags = (g_pending_tab_select && g_active_tab == ActiveTab::kCrystal) ?
                                              ImGuiTabItemFlags_SetSelected :
                                              ImGuiTabItemFlags_None;
  const ImGuiTabItemFlags axis_flags = (g_pending_tab_select && g_active_tab == ActiveTab::kAxis) ?
                                           ImGuiTabItemFlags_SetSelected :
                                           ImGuiTabItemFlags_None;
  const ImGuiTabItemFlags filter_flags = (g_pending_tab_select && g_active_tab == ActiveTab::kFilter) ?
                                             ImGuiTabItemFlags_SetSelected :
                                             ImGuiTabItemFlags_None;

  // ---- Sharing status row (Link to... / Unlink) ----
  // Header above the tab bar showing how many entries share this card's
  // (crystal_id, filter_id) pair. "Link to..." starts pick-mode; "Unlink"
  // forks the pool slots so this entry becomes independent.
  {
    const int ly = g_modal_layer_idx;
    const int en = g_modal_entry_idx;
    if (ly >= 0 && ly < static_cast<int>(state.layers.size()) && en >= 0 &&
        en < static_cast<int>(state.layers[ly].entries.size())) {
      const auto& cur_entry = state.layers[ly].entries[en];
      const int shared_with = CountEntriesSharing(state, cur_entry.crystal_id, cur_entry.filter_id) - 1;
      if (shared_with > 0) {
        ImGui::TextDisabled("Shared with %d other entr%s", shared_with, shared_with == 1 ? "y" : "ies");
      } else {
        ImGui::TextDisabled("Not shared");
      }
      ImGui::SameLine();
      // "Link to..." — commit current buffer, arm pick-mode, close modal.
      if (ImGui::SmallButton("Link to...##share")) {
        StartLinkPickMode(state, ly, en);
        if (!state.modal_immediate_mode) {
          ImGui::CloseCurrentPopup();
        }
      }
      if (shared_with > 0) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Unlink##share")) {
          // Commit pending edits BEFORE forking pool slots so the active edit
          // doesn't carry over to the other entries we were sharing with.
          CommitAllBuffersImmediate(state);
          if (UnlinkEntryFromPool(state, ly, en)) {
            // Re-read the just-cloned slot into the modal buffer so g_crystal_buf
            // (etc.) match the new entry, not the stale shared slot.
            const auto& fresh_entry = state.layers[ly].entries[en];
            const CrystalConfig& src_crystal = state.crystals[fresh_entry.crystal_id];
            g_crystal_buf = src_crystal;
            g_axis_buf[0] = src_crystal.zenith;
            g_axis_buf[1] = src_crystal.azimuth;
            g_axis_buf[2] = src_crystal.roll;
            SyncBaselineFromPool(state);
            // No manual MarkDirty: UnlinkEntryFromPool appends to state.crystals/
            // state.filters pool, so the reconciler's crystals/filters diff catches
            // the change on the next frame's ReconcileGuiEffects tick.
          }
        }
      }
      ImGui::Separator();
    }
  }

  // ---- Entry bar: this entry's own weight / participation (the card's other two controls) ----
  // One full-window-width row between the sharing block and the layout dispatch, so both layouts
  // move their content down as a whole and the Expanded columns' separator lines stay aligned —
  // the bar is drawn OUTSIDE the two column children, never inside ##modal_expanded_left (which
  // would break the preview_px derivation). Data plane is the g_entry_buf pair: pulled every
  // frame (the card's slider and toggle are the outside writers), pushed by the commit path like
  // every other buffer. Staged shows no dirty mark here — the OK/Cancel row below IS the commit
  // semantics; a second indicator would be a second place to disagree.
  {
    // "###": the visible glyph flips with the state — with "##" the id would hash the whole label
    // and the button would become a different widget the instant it is clicked (card slot 0's
    // rationale). Fixed width from the wider glyph so the Weight slider does not shift on flip.
    const float toggle_w =
        std::max(ImGui::CalcTextSize(ICON_FA_TOGGLE_ON).x, ImGui::CalcTextSize(ICON_FA_TOGGLE_OFF).x) +
        ImGui::GetStyle().FramePadding.x * 2.0f;
    char toggle_id[40];
    snprintf(toggle_id, sizeof(toggle_id), "%s###modal_entry_enabled",
             g_entry_buf.enabled ? ICON_FA_TOGGLE_ON : ICON_FA_TOGGLE_OFF);
    if (!g_entry_buf.enabled) {
      // Theme-owned disabled tone, card slot 0's exact convention.
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    }
    const bool toggle_clicked = ImGui::Button(toggle_id, ImVec2(toggle_w, ImGui::GetFrameHeight()));
    if (!g_entry_buf.enabled) {
      ImGui::PopStyleColor();
    }
    if (toggle_clicked) {
      g_entry_buf.enabled = !g_entry_buf.enabled;
    }
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip("%s", ParticipationToggleTooltip(g_entry_buf.enabled));
    }
    ImGui::SameLine();
    if (g_pull_adopted.entry_proportion) {
      // The pull adopted a new weight (the card's slider is the outside writer): reload the
      // input box's private edit copy BEFORE the widget submits, or an active box writes the
      // stale value back over the adopted one (gui/input_text_reload.hpp). Same ID scope and
      // same just-before-the-widget order as SliderWithPresetEdit above.
      ReloadSliderInputIfActive("Weight##modal_entry");
    }
    // Greyed while excluded — the number is inert, and the tooltip says the value is kept
    // (BeginDisabled only blocks interaction; the buffer keeps its value, card Weight row's
    // convention). The grey predicate reads the BUFFER, not the entry: an uncommitted Staged
    // toggle must grey the row immediately.
    ImGui::BeginDisabled(!g_entry_buf.enabled);
    SliderWithInput("Weight##modal_entry", &g_entry_buf.proportion, 0.0f, 100.0f, "%.1f", SliderScale::kLinear,
                    LabelPlacement::kLeading);
    ImGui::EndDisabled();
    if (!g_entry_buf.enabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip("%s", kWeightInertTooltip);
    }
    ImGui::Separator();
  }

  // Per-tab dirty detection. The label picks up a trailing " *" when the
  // in-flight buffer differs from the baseline (the pool as of the last sync). All
  // labels share a fixed `###` suffix — with three hashes ImGui derives the
  // internal ID purely from the `###suffix` portion, so the display string
  // can vary ("Crystal" vs "Crystal *") without changing the tab's hash
  // (otherwise the tab would lose its SelectedTabId the moment dirty flips,
  // falling back to the first tab and hiding the user's work-in-progress).
  // filter_dirty: delegate to IsFilterDirty() so the tab-label "*" and the
  // commit-time `buf_changed` predicate share a single source of truth. Row
  // text edits go directly through InputText → row.text (no separate char
  // buffer to mirror any more under H5), so no pre-sync is needed here.
  const bool crystal_dirty = !CrystalTabFieldsEqual(g_crystal_buf, g_crystal_buf_snapshot);
  const bool axis_dirty = g_axis_buf[0] != g_axis_buf_snapshot[0] || g_axis_buf[1] != g_axis_buf_snapshot[1] ||
                          g_axis_buf[2] != g_axis_buf_snapshot[2] || g_axis_label_buf != g_axis_label_buf_snapshot;
  const bool filter_dirty = IsFilterDirty();
  // Immediate mode: changes apply every frame, so "dirty" is not a meaningful
  // state — suppress the * mark on all tabs regardless of buffer vs snapshot.
  const bool show_dirty = !state.modal_immediate_mode;
  const char* crystal_label = (show_dirty && crystal_dirty) ? "Crystal *###crystal_tab" : "Crystal###crystal_tab";
  const char* axis_label = (show_dirty && axis_dirty) ? "Axis *###axis_tab" : "Axis###axis_tab";
  const char* filter_label = (show_dirty && filter_dirty) ? "Filter *###filter_tab" : "Filter###filter_tab";

  // Layout dispatch. Compact: preview on top (full width), tab bar below (full width, scrollable).
  // Expanded: two columns, no tab bar (RenderModalTwoColumn).
  const ImGuiStyle& style = ImGui::GetStyle();
  const float kToolRow = ImGui::GetFrameHeightWithSpacing();
  const float kVPad = style.WindowPadding.y * 2.0f + style.ItemSpacing.y;
  const float kPreviewChildHeight = UiPx(kModalPreviewImageSize) + kToolRow + PreviewSummaryReservedHeight() + kVPad;
  // Content pane height (tab bar + the tallest tab body). Sized to fit the tallest crystal layout —
  // Pyramid + all 6 Face Distance rows expanded (~16 rows + tab bar) — so that case no longer needs a
  // scrollbar. Kept a FIXED height (not ImGuiChildFlags_AutoResizeY): a content-driven size grows the
  // modal downward past the screen bottom as sections/rows expand and it drops the scroll fallback
  // that genuinely tall content (e.g. a many-row filter, up to kMaxSummandRows) still relies on — so
  // content taller than this still scrolls, while the fixed size keeps the modal centered on appear.
  const float kModalContentHeight = kToolRow + 17.0f * ImGui::GetFrameHeightWithSpacing() + kVPad;

  if (state.modal_layout_compact) {
    // Upper pane: preview, full modal width, fixed height.
    ImGui::BeginChild("##modal_top_pane", ImVec2(-FLT_MIN, kPreviewChildHeight), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    RenderCrystalPreviewPane(state, UiPx(kModalPreviewImageSize));
    ImGui::EndChild();
    // Lower pane: tab bar + body, at kModalContentHeight so the tallest crystal layout fits without a
    // scrollbar (taller content still scrolls; see the constant's rationale).
    ImGui::BeginChild(
        "##modal_bottom_pane",
        ImVec2(-FLT_MIN, EditModalFlexPaneHeight(kModalContentHeight, kEditModalFlexPaneMinRows * kToolRow, max_h)),
        ImGuiChildFlags_None, ImGuiWindowFlags_None);
    // The crossing's Tab ownership is settled here, Compact's half of the pair: inside the pane
    // child, before its first item (the tab bar's included) has submitted — see
    // RenderSummandTabGuard's comment for why the re-issued request has to precede every
    // candidate it is meant to score. (The Expanded counterpart runs at the top of that layout's
    // filter child — RenderModalTwoColumn.)
    RenderSummandTabGuard();
    RenderModalTabBar(state, crystal_label, axis_label, filter_label, crystal_flags, axis_flags, filter_flags);
    ImGui::EndChild();
  } else {
    RenderModalTwoColumn(state, crystal_dirty, axis_dirty, filter_dirty, show_dirty, max_h);
  }

  // Immediate mode: push buffer→entry every frame (diff-gated inside
  // CommitAllBuffersImmediate; no-op when nothing changed). Esc / click-outside
  // close are default BeginPopup behaviors — no explicit handling needed.
  if (state.modal_immediate_mode) {
    CommitAllBuffersImmediate(state);
  }

  ImGui::Separator();
  // Bottom row: mode-specific buttons + the view-preference group (layout
  // selector, and in Staged the read-only mode badge) anchored to the right edge.
  if (state.modal_immediate_mode) {
    // Immediate: single Close (no Cancel semantics — changes are already applied).
    // No CloseCurrentPopup: we are inside ImGui::Begin (regular window), the
    // popup stack has no "Edit Entry" entry. Setting g_active_modal=kNone
    // drives the next-frame cleanup via title_x_open=false → Begin returns
    // false → !window_open branch.
    if (ImGui::Button("Close##edit_modal", ImVec2(UiPx(80.0f), 0.0f))) {
      g_active_modal = ActiveModal::kNone;
    }
  } else {
    // Staged: OK / Cancel.
    // OK gate: empty raypath is treated as "no filter" (ApplyBuffersToEntry
    // writes nullopt), so validation only applies when the user actually
    // typed something. This subsumes the previous "Remove intent" gating
    // branch without a dedicated flag.
    bool ok_disabled = false;
    // ok_tooltip_storage owns the row-index-templated string; ok_tooltip points
    // into it (or into a static literal). SetTooltip("%s", ok_tooltip) is only
    // called after `.c_str()` is valid for the duration of the frame — the
    // storage outlives the IsItemHovered check below.
    std::string ok_tooltip_storage;
    const char* ok_tooltip = nullptr;
    // The gate reads the shared predicate (FirstBlockingSummandRow) rather than its own copy of
    // the walk, so the button and Duplicate's reject path answer from one source.
    const auto blocked = FirstBlockingSummandRow();
    if (blocked.index >= 0) {
      ok_disabled = true;
      ok_tooltip_storage = SummandRowOkTooltip(static_cast<size_t>(blocked.index), blocked.verdict);
      ok_tooltip = ok_tooltip_storage.c_str();
    }

    ImGui::BeginDisabled(ok_disabled);
    // Use the wider of the two labels for both buttons so the OK/Cancel pair
    // stays visually balanced regardless of glyph-width differences.
    const char* kOkLabel = ICON_FA_CHECK " OK##edit_modal";
    const char* kCancelLabel = ICON_FA_XMARK " Cancel##edit_modal";
    float ok_cancel_width =
        std::max(ImGui::CalcTextSize(kOkLabel, nullptr, true).x, ImGui::CalcTextSize(kCancelLabel, nullptr, true).x) +
        ImGui::GetStyle().FramePadding.x * 2.0f;
    if (ImGui::Button(kOkLabel, ImVec2(ok_cancel_width, 0))) {
      CommitAllBuffers(state);
      g_active_modal = ActiveModal::kNone;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if (ok_disabled && ok_tooltip != nullptr && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip("%s", ok_tooltip);
    }
    ImGui::SameLine();
    if (ImGui::Button(kCancelLabel, ImVec2(ok_cancel_width, 0))) {
      // Cleanup (trackball restore, g_active_modal reset) is delegated to
      // HandlePopupClosed on the next frame via the !window_open path, so
      // Cancel / title-bar × / Esc all share a single code path.
      ImGui::CloseCurrentPopup();
    }
  }

  // View-preference toggles (layout selector + Immediate), right-aligned on the button row.
  // Neither marks the file dirty, both affect UI presentation only.
  //
  // Right-aligned by moving the cursor to (content right edge - group width), NOT by reserving the
  // gap with a Dummy first. The Dummy spelling has a feedback loop in it that this one does not:
  // the reserve is computed from the CURRENT width, so any shortfall between the reserve and the
  // real content widens the window, which widens the next frame's reserve, without bound — 4 px of
  // shortfall (one ItemSpacing) grew the modal 4 px per frame, 72 px over the ~18 frames a test
  // spends with the modal open, and an earlier 40 px shortfall drove it past 1300. Placing the
  // cursor instead makes the row end exactly at the content edge whatever the window width is, so
  // the window neither grows nor shrinks and the layout's own floor stays its actual width.
  //
  // The two widths below are exact rather than estimated: the combo is given its width explicitly,
  // and the Staged badge's is its own measured text. Both follow font, DPI and style
  // automatically, which a hand-tuned constant cannot.
  ImGui::SameLine();
  // Two-shape layout selector. Compact keeps most of the halo preview visible at the cost of one
  // tab click per section; Expanded shows Crystal, Axis and Filter at once and leaves almost no
  // preview. The names are what the user reads — no letter codes.
  static const char* kModalLayoutNames[] = { "Compact", "Expanded" };
  static const char* kModalLayoutTooltips[] = {
    "Compact — preview on top, one tab per section.\nKeeps most of the halo preview visible.",
    "Expanded — Crystal, Axis and Filter side by side, no tabs.\nNo tab switching; almost no preview left.",
  };
  // Widest preview text + the combo's own arrow button + frame padding: the closed control never
  // clips either name, at any font scale.
  float layout_combo_w = 0.0f;
  for (const char* name : kModalLayoutNames) {
    layout_combo_w = std::max(layout_combo_w, ImGui::CalcTextSize(name).x);
  }
  layout_combo_w += ImGui::GetFrameHeight() + style.FramePadding.x * 2.0f;
  // The in-window mode checkbox retired with the Settings move (AC1: one entry, in Settings): the
  // mode a session runs in is adopted at its open boundary and shown read-only. Immediate keeps
  // no badge at all — the absence IS the default's presentation, and a permanent "Immediate"
  // label would spend width on a state the user has no reason to inspect. Staged is the
  // deprecated minority mode, and its window says so where the checkbox used to sit (AC4: the
  // window must state its mode) — visible text, not a tooltip-only fact, because the deprecation
  // is a statement about the feature's future that a user who never hovers must still see.
  static constexpr const char* kStagedBadge = "Staged (deprecated)";
  const float staged_badge_w = ImGui::CalcTextSize(kStagedBadge).x;
  const float mode_badge_w = dispatched_immediate ? 0.0f : staged_badge_w;
  const float view_toggle_group_x =
      ImGui::GetContentRegionMax().x -
      (layout_combo_w + (mode_badge_w > 0.0f ? style.ItemSpacing.x + mode_badge_w : 0.0f));
  if (view_toggle_group_x > ImGui::GetCursorPosX()) {
    ImGui::SetCursorPosX(view_toggle_group_x);
  }
  int layout_selector_idx = state.modal_layout_compact ? 0 : 1;
  ImGui::SetNextItemWidth(layout_combo_w);
  if (ImGui::BeginCombo("##modal_layout", kModalLayoutNames[layout_selector_idx])) {
    for (int i = 0; i < static_cast<int>(sizeof(kModalLayoutNames) / sizeof(kModalLayoutNames[0])); ++i) {
      const bool selected = (i == layout_selector_idx);
      if (ImGui::Selectable(kModalLayoutNames[i], selected)) {
        state.modal_layout_compact = (i == 0);
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  // The layouts' semantics ride one associated info icon (both entries' text); the combo's own
  // hover and the popup items' hover stay quiet per the two-tier rule.
  InfoIcon("modal_layout_help", "%s\n%s", kModalLayoutTooltips[0], kModalLayoutTooltips[1]);
  if (mode_badge_w > 0.0f) {
    ImGui::SameLine();
    ImGui::TextDisabled("%s", kStagedBadge);
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip(
          "This editor is in Staged mode: OK commits all sections, Cancel / Esc / the title-bar "
          "close discard uncommitted changes. Staged is deprecated and is planned for removal in "
          "5.0.0 — switch back in Settings, Application preferences (takes effect for editors "
          "opened after you save).");
    }
  }

  // Next frame's height request, and what of it the flexible pane cannot take away.
  EndHeightFollow(g_edit_modal_height);
  g_edit_modal_fixed_part_h = MeasureCurrentWindowContentHeight() - g_edit_modal_flex_pane_h;

  if (dispatched_immediate) {
    ImGui::End();
  } else {
    ImGui::EndPopup();
  }
}

// ========== Custom Spectrum Modal ==========
//
// Separate from the per-entry Crystal/Axis/Filter modal above: spectrum is a global light-source
// property with no entry index, so it does not share g_modal_layer_idx / g_active_modal state.
// See plan.md §3 #2 for the rationale (avoid coupling the per-entry index invariants).

namespace {

bool g_spectrum_modal_open_pending = false;
std::vector<WlWeight> g_spectrum_edit_buf;
// NOTE: no g_spectrum_prev_index / g_spectrum_modal_active. spectrum_index is committed to
// kCustomSpectrumIndex ONLY inside the OK button (transactionally with custom_spectrum), so Escape /
// Cancel / click-outside all leave spectrum_index at its prior valid value — no per-exit-path restore
// bookkeeping is needed.

// Hard-coded uniform starting point (equal-weight probes across visible band). Not the actual
// illuminant SPD — the GUI cannot include core light_config headers per the API boundary rule
// (AGENTS.md). Real SPD resampling would need a new C API function; see plan.md §2 default #1.
std::vector<WlWeight> BuildPresetSeed() {
  constexpr int kSeedCount = 9;
  constexpr float kLo = 400.0f, kHi = 720.0f;
  std::vector<WlWeight> out;
  out.reserve(kSeedCount);
  for (int i = 0; i < kSeedCount; i++) {
    float t = static_cast<float>(i) / static_cast<float>(kSeedCount - 1);
    out.push_back({ kLo + t * (kHi - kLo), 1.0f });
  }
  return out;
}

// Reset spectrum-modal statics on test teardown (called from ResetModalState via forward decl).
// These globals live in a later anonymous-namespace block than ResetModalState; both blocks are the
// same anonymous namespace in this TU, so the forward declaration below resolves here.
void ResetSpectrumModalStateGlobals() {
  g_spectrum_modal_open_pending = false;
  g_spectrum_edit_buf.clear();
}

}  // namespace

void SeedSpectrumEditor(GuiState& state) {
  // Seed the edit buffer with the current custom spectrum, if any; otherwise the preset seed.
  if (!state.sun.custom_spectrum.empty()) {
    g_spectrum_edit_buf = state.sun.custom_spectrum;
  } else {
    g_spectrum_edit_buf = BuildPresetSeed();
  }
}

void OpenSpectrumModal(GuiState& state) {
  g_spectrum_modal_open_pending = true;
  SeedSpectrumEditor(state);
}

void RenderSpectrumModal(GuiState& state) {
  if (g_spectrum_modal_open_pending) {
    ImGui::OpenPopup("Custom Spectrum##spectrum_modal");
    g_spectrum_modal_open_pending = false;
  }

  // Width hint only — height 0 means "auto-fit". AlwaysAutoResize below means this whole call is
  // exempt from the WindowResizeCondForScale (theme.hpp) audit: only the true appearing frame ever
  // has "set by API" survive, so a scale change on a later frame falls straight through to content
  // auto-fit, same as every frame's height already does.
  ImGui::SetNextWindowSize(ImVec2(UiPx(480.0f), 0.0f), ImGuiCond_Appearing);
  // p_open (re-armed to true each frame) renders the title-bar × for style parity with the Edit Entry
  // modal; clicking it sets title_x_open false and is handled as a Cancel-equivalent below.
  bool title_x_open = true;
  if (!ImGui::BeginPopupModal("Custom Spectrum##spectrum_modal", &title_x_open, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }

  ImGui::TextUnformatted("Discrete wavelength/weight list");
  ImGui::Separator();
  RenderSpectrumEditorBody(state);

  // Title-bar × = Cancel-equivalent: discard the edit buffer without committing. spectrum_index was
  // never mutated on open, so there is nothing to restore — same exit path as Cancel/Escape.
  if (!title_x_open) {
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

bool RenderSpectrumEditorBody(GuiState& state, SpectrumCommitMode mode) {
  // No in-modal "import preset": this editor does discrete wavelength editing only. Preset spectra
  // (D65 etc.) are chosen from the Sun-panel Spectrum combo, not here — that avoids a misleading
  // in-modal preset picker that couldn't reproduce a real illuminant SPD anyway (GUI can't include
  // core SPD headers per the API boundary). A fresh custom spectrum still opens seeded with a uniform
  // grid (BuildPresetSeed) as an editable starting point.

  // The one transactional write, shared by both callers that need to land the buffer now: the
  // modal's OK, and the cell popup's per-edit deactivation. Sanitize first, then write the state —
  // index rides along only from the modal (the popup is only ever REACHED while index is already
  // custom, so it has nothing to change).
  auto commit_buffer = [&]() {
    for (auto& e : g_spectrum_edit_buf) {
      e.wavelength = ClampSpectrumWavelengthNm(e.wavelength);
      e.weight = ClampSpectrumWeight(e.weight);
    }
    if (g_spectrum_edit_buf.empty()) {
      return false;
    }
    state.sun.custom_spectrum = g_spectrum_edit_buf;
    state.sun.spectrum_index = kCustomSpectrumIndex;
    return true;
  };

  // Editable rows.
  bool committed = false;
  int remove_idx = -1;
  for (int i = 0; i < static_cast<int>(g_spectrum_edit_buf.size()); i++) {
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(UiPx(80.0f));
    ImGui::InputFloat("wl(nm)##wl", &g_spectrum_edit_buf[i].wavelength, 0.0f, 0.0f, "%.1f");
    const bool wl_ended = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(UiPx(80.0f));
    ImGui::InputFloat("weight##wt", &g_spectrum_edit_buf[i].weight, 0.0f, 0.0f, "%.3f");
    const bool weight_ended = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SameLine();
    PushDestructiveStyle();
    const bool remove_clicked = ImGui::SmallButton(ICON_FA_XMARK "##rm");
    PopDestructiveStyle();
    if (remove_clicked) {
      remove_idx = i;
    }
    ImGui::PopID();
    // The cell popup's commit shape: each ended edit lands the whole (sanitized) buffer — the
    // panel's Save stays the one write to disk, same as every other cell in that panel.
    if (mode == SpectrumCommitMode::kOnDeactivation && (wl_ended || weight_ended)) {
      committed = commit_buffer() || committed;
    }
  }
  if (remove_idx >= 0) {
    g_spectrum_edit_buf.erase(g_spectrum_edit_buf.begin() + remove_idx);
    if (mode == SpectrumCommitMode::kOnDeactivation) {
      committed = commit_buffer() || committed;
    }
  }

  // Add row.
  const int cur_count = static_cast<int>(g_spectrum_edit_buf.size());
  const bool add_disabled = AtSpectrumRowCap(cur_count);
  ImGui::BeginDisabled(add_disabled);
  if (ImGui::Button(ICON_FA_PLUS " Add row")) {
    float next_wl = 550.0f;
    if (!g_spectrum_edit_buf.empty()) {
      next_wl = ClampSpectrumWavelengthNm(g_spectrum_edit_buf.back().wavelength + 40.0f);
    }
    g_spectrum_edit_buf.push_back({ next_wl, 1.0f });
    if (mode == SpectrumCommitMode::kOnDeactivation) {
      committed = commit_buffer() || committed;
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::Text("%d / %d entries", cur_count, kSpectrumHardMax);

  if (cur_count > kSpectrumSoftWarnCount) {
    ImGui::TextColored(WarningTextColor(), "Warning: %d > %d wavelengths — per-wavelength sampling becomes noisier.",
                       cur_count, kSpectrumSoftWarnCount);
  }

  ImGui::Separator();

  if (mode == SpectrumCommitMode::kOnDeactivation) {
    // No OK/Cancel here: the edits already landed in the document as they ended, so Cancel would
    // be a lie, and the panel's Save is the only write to disk. This line is the whole action
    // row — plus the refusal sentence, because an empty buffer is the one edit this shape
    // silently drops (the modal says it under its OK; the popup needs it where the OK would be).
    ImGui::TextWrapped("Edits apply as you leave each box. Press Save in the panel to keep them.");
    if (g_spectrum_edit_buf.empty()) {
      ImGui::TextColored(WarningTextColor(),
                         "At least one wavelength row is needed — nothing was applied while the list is empty.");
    }
    return committed;
  }

  // Action row: OK / Cancel (dialog-terminating) on the left; Reset (a non-terminating edit action)
  // right-aligned on the same row so it reads as a distinct class and resists being mis-clicked as a
  // third confirm button.
  const bool ok_disabled = SpectrumCommitBlocked(g_spectrum_edit_buf.size());
  ImGui::BeginDisabled(ok_disabled);
  if (ImGui::Button(ICON_FA_CHECK " OK##spec_ok", ImVec2(UiPx(80.0f), 0.0f))) {
    // Single transactional commit of the custom-spectrum state: this is the ONLY site that sets
    // spectrum_index to kCustomSpectrumIndex, keeping the invariant (index==custom ⟹ buf non-empty)
    // — OK is gated on a non-empty buffer (ok_disabled) above.
    if (commit_buffer()) {
      committed = true;
      ImGui::CloseCurrentPopup();
    }
  }
  ImGui::EndDisabled();
  if (ok_disabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("Need at least one wavelength row before OK.");
  }
  ImGui::SameLine();
  if (ImGui::Button(ICON_FA_XMARK " Cancel##spec_cancel", ImVec2(UiPx(80.0f), 0.0f))) {
    // Nothing to restore: spectrum_index was never mutated on open (only OK commits it), so Cancel /
    // Escape / click-outside all naturally leave it at the prior valid preset. Just discard the buffer.
    ImGui::CloseCurrentPopup();
  }

  // Reset##spec_reset, right-aligned on the same row. Reset-to-default (not revert-to-open-time):
  // re-seed with the same uniform preset a freshly opened custom spectrum starts from. Only mutates
  // the edit buffer — OK stays the sole commit point (see g_spectrum_edit_buf contract above).
  // When the window is too narrow to right-align without overlapping Cancel, fall back to normal
  // same-line placement (this converges in one frame under AlwaysAutoResize).
  ImGui::SameLine();
  constexpr float kResetBtnW = 80.0f;
  const float reset_x = ImGui::GetWindowContentRegionMax().x - UiPx(kResetBtnW);
  if (reset_x > ImGui::GetCursorPosX()) {
    ImGui::SetCursorPosX(reset_x);
  }
  if (ImGui::Button("Reset##spec_reset", ImVec2(UiPx(kResetBtnW), 0))) {
    g_spectrum_edit_buf = BuildPresetSeed();
  }
  return committed;
}

}  // namespace lumice::gui
