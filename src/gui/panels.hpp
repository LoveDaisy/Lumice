#ifndef LUMICE_GUI_PANELS_HPP
#define LUMICE_GUI_PANELS_HPP

// Full include (not forward declaration) because RenderAxisDist takes AxisDist by reference,
// requiring the complete type definition. This propagates gui_state.hpp to all includers.
#include "gui/gui_state.hpp"

namespace lumice::gui {

// Slider scale modes for SliderWithInput
enum class SliderScale { kLinear, kSqrt, kLog, kLogLinear };

// ---- Trailing-label column ----

// The one place this repo decides how wide the gap between a row's last control and its
// row-trailing label is. Every consumer of that gap — the [slider][input] Label rows, the entry
// card's button rows, the combo rows, and the wedge-angle editor's mirror of the same layout —
// takes its value from here, so the gap is a single edit rather than a set of copies that happen
// to agree today.
//
// It forwards ImGui's ItemInnerSpacing.x rather than introducing a constant of its own, and that
// is deliberate: ImGui's own Combo hardcodes ItemInnerSpacing.x between the frame and the label
// inside BeginCombo, where no caller can reach it. A combo row and a row laid out here can only
// put their labels on the same vertical line if this side takes that value; a private constant
// would just be a second source that has to be kept equal to it by hand.
float LabelColumnGapX();

// PushItemWidth for a control that is followed by nothing but the row-trailing label: takes the
// full content width minus the label column and the gap above.
//
// This exists as a function rather than an expression repeated at each call site because it is
// the one shape where the whole expression, not just the gap, is identical everywhere it appears
// (the Spectrum combo, a no-op push around a Checkbox that reads no item width, and the Lens Type
// / Resolution combos). The [slider][input] Label rows compute a width from the same gap but also
// subtract the input column and the slider-to-input spacing, so they take LabelColumnGapX()
// directly and keep their own formula.
void PushLabelColumnItemWidth();

// One control per value: a single DragFloat where a [slider][input] pair would otherwise sit.
// Ctrl+click (or, with io.ConfigDragClickToInputText on, a plain click-release) types an exact
// value, so the input half is not lost, it is folded in. The item id is "##<label>", with no
// _slider / _input suffix, because there is no longer a pair to distinguish. Today's only call
// sites are the Overlays table's alpha cells (RenderOverlaysTab, app_panels.cpp), where a cell
// has room for exactly one control; SliderWithInput remains the default elsewhere.
//
// `scale` keeps meaning what it means for SliderWithInput, but a Drag has no track position
// to map, only a speed, so the three non-linear modes collapse onto ImGui's own logarithmic
// drag: kLog and kLogLinear are what it natively is, and kSqrt takes it as the closer of the
// two available approximations (a linear drag over a 0-360 domain moves ~1.6 deg per pixel,
// which cannot express the sub-degree spreads the sqrt mapping existed to make reachable).
// Dragging to either end still yields exactly min / max — ImGui special-cases the extents.
//
// The value is clamped to [min_val, max_val] UNCONDITIONALLY, not just when the widget moved it:
// ImGuiSliderFlags_AlwaysClamp constrains what the widget produces and leaves an out-of-range value
// it was handed alone, and fields do arrive here from outside any control (a hand-written .lmc, a
// lens switch that narrows a bound under a value that was legal a frame ago). Returns true when the
// value is not what it was — clamp included, since a clamp is a change the caller has to commit
// like any other. Both match what SliderWithInput does.
bool DragFloatField(const char* label, float* value, float min_val, float max_val, const char* fmt = "%.1f",
                    SliderScale scale = SliderScale::kLinear);

// Where SliderWithInput / SliderIntWithInput put the field's name relative to its controls.
//
//   kTrailing  [slider] [input] Label   the panel default (Axis / Sun / Simulation / View / Display)
//   kLeading   Label [slider] [input]   entry-card rows, whose label column is shared with three
//                                       plain-text rows above it
//   kNone      [slider] [input]         TABLE-CELL MODE — this is not a "neither of the above"
//                                       fallback: it is for a caller whose field name already has
//                                       a dedicated table column of its own (RenderShapeDistTableRow
//                                       and the defaults panel's field-editor registry), so drawing
//                                       one here would print the name twice. Dropping the label also
//                                       drops kLabelColWidth from the width, letting the pair fill
//                                       the cell.
//
// kLeading and kTrailing reserve the SAME geometry — one kLabelColWidth and the same two gaps — and
// differ only in draw order, so a row can switch between them without any other row moving.
enum class LabelPlacement { kTrailing, kLeading, kNone };

// Slider + InputFloat + label text, laid out per `label_placement` (default: [slider] [input] Label).
// Uses a fixed label column width so vertically stacked sliders align.
// Returns true if value changed.
//
// `committed` (optional out-param, defaults to nullptr so existing call sites are unaffected):
// set to `ImGui::IsItemDeactivatedAfterEdit()` semantics OR-ed across the slider AND the input
// sub-widget — true exactly on the frame interaction with either one ends, not on every frame a
// drag moves the value. The field-editor registry (`field_editor_registry.cpp`) needs this to
// gate its own commit-and-refresh at "once per edit" rather than "once per frame of a drag".
//
// `active` (optional out-param, same nullptr default and the same OR across both sub-widgets): set
// to `ImGui::IsItemActive()` semantics — whether the user is STILL holding either sub-widget this
// frame. It answers a different question from `committed`: not "did an edit just end" but "may I
// overwrite the value I passed in". A caller that keeps its own copy of the field (the field-editor
// registry does, so that a drag's intermediate frames never reach the document) must refresh that
// copy from its source only on frames where this is false — refreshed on the release frame, the
// copy would be reset to the pre-drag value before `committed` ever gets read, and the whole drag
// would be dropped. The distinction cannot be rebuilt at the call site: only this function sees
// both sub-widgets' `IsItemActive()`, and after it returns ImGui's "last item" is the input box
// alone.
//
// `avail_override` (0 = use the content region, the default): the width the row is allowed to
// occupy, when the caller owns a strip NARROWER than the content region and the widget cannot see
// where it ends. The entry card is the case: its right edge is reserved for an icon rail that is
// drawn by absolute position, so a row sized to the content region would run underneath it. Passing
// the number is what makes the card's four rows share one right edge by construction rather than by
// two formulas that have to agree.
//
// `focus_input_now` (false by default): submit the input box as the target of a
// SetKeyboardFocusHere(0) — i.e. give it the keyboard this frame. Only the function that submits
// the box can place that call, because it has to come immediately before the box and after the
// slider; a caller cannot reach in between. gui/table_focus_ring.hpp is what asks for it.
bool SliderWithInput(const char* label, float* value, float min_val, float max_val, const char* fmt = "%.1f",
                     SliderScale scale = SliderScale::kLinear,
                     LabelPlacement label_placement = LabelPlacement::kTrailing, bool* committed = nullptr,
                     bool* active = nullptr, float avail_override = 0.0f, bool focus_input_now = false);

// SliderInt + InputInt + label text — SliderWithInput's integer sibling, same layout and the same
// `label_placement` modes and the same optional `committed` / `active` out-params.
// Returns true if the value changed.
//
// Exported (it was file-static in panels.cpp) because the defaults panel's field-editor registry
// renders integer settings with it: an integer setting has to be edited by the SAME control the
// main UI uses, or the two disagree about what a valid value is — which is the whole point of that
// registry.
bool SliderIntWithInput(const char* label, int* value, int min_val, int max_val,
                        LabelPlacement label_placement = LabelPlacement::kTrailing, bool* committed = nullptr,
                        bool* active = nullptr);

// ---- Edit request (shared between panels.cpp and app_panels.cpp) ----
enum class EditTarget { kNone, kCrystal, kAxis, kFilter, kCard };

struct EditRequest {
  EditTarget target = EditTarget::kNone;
  int layer_idx = -1;
  int entry_idx = -1;
};

const EditRequest& GetEditRequest();
void ResetEditRequest();

// ---- Shared ImGui combo-popup fix (panels.cpp and edit_modals.cpp both call this) ----

// Mark the next combo's popup viewport as TopMost so it shares NSWindow level with a detached
// OS-viewport modal (see panels.cpp for the full mechanism writeup). Single definition — both
// modal-internal combos (edit_modals.cpp) and panel-internal combos (RenderShapeDistTypeCombo
// below) call this same function rather than each inlining their own copy.
void SetNextComboPopupTopMost();

// ---- Axis distribution controls (shared between panels and edit modals) ----

// Render axis distribution controls (combo + mean + std sliders).
// Returns true if any value changed. Does NOT call MarkDirty() — caller is responsible.
// `reload_active_inputs`: true on a frame `axis` was replaced from outside the widgets (the edit
// modal's pull from the pool) — see gui/input_text_reload.hpp for what that costs if omitted.
bool RenderAxisDist(const char* label, AxisDist& axis, float mean_min, float mean_max, bool reload_active_inputs);

// The reload-if-active helpers `reload_active_inputs` above refers to are declared in
// gui/input_text_reload.hpp, not here: this header is included by targets that never see ImGui
// (unit_correctness_test reaches it through shape_scalar_domain.hpp), and ImGuiID is an ImGui type.

// ---- Shape distribution controls (crystal geometry randomization) ----

// Default spread fraction applied when a shape field's randomization is first enabled: the
// distribution spread starts at 0.2 × center (i.e. roughly ±10% for uniform's center±spread/2).
// An arbitrary but reasonable seed value; the user adjusts from there. Shared between
// RenderShapeDist below and edit_modals.cpp's face_distance unified/per-face "enable" branches so
// all three sites agree on the same default heuristic.
constexpr float kShapeDistDefaultSpreadFraction = 0.2f;

// Column count of the crystal shape-parameter property table (see RenderCrystalModal). Single
// source shared by the structure-definition site (edit_modals.cpp TableSetupColumn) and the
// structure-consumption sites (RenderShapeDistTableRow / the wedge + face rows' TableNextColumn
// sequences). ImGui does NOT hard-assert when a row emits a different number of columns than the
// header declares — it silently misaligns — so keeping every site pinned to this one constant is
// how the "columns everywhere" invariant is enforced. Columns: Param | Value | Sync | Rand | Spread.
// (The GUI edits uniform-only — no distribution-type column; non-uniform types loaded from JSON are
// downgraded to uniform on load, see file_io.cpp ParseShapeDist.)
constexpr int kShapeTableColumnCount = 5;

// Emit the Parameter (first) column of a shape-table row: strip any "##id" suffix from `label` and
// show the human-readable name. Shared so the randomizable rows (RenderShapeDistTableRow) and the
// structurally-non-randomizable wedge rows (edit_modals.cpp) render their name column identically.
// Must be called right after TableNextColumn() for the Parameter column.
void ShapeTableParamLabel(const char* label);

// Render one crystal shape distribution as a property-table row:
//   [Param label] [center slider+input] [sync-group swatch] [Randomize checkbox] [spread input]
// The spread column is wrapped in BeginDisabled(!randomize) so a not-yet-randomized field still
// shows it (greyed = "available to turn on"), matching the owner's "everything on the surface"
// design — no hidden state, the table stays a regular rectangle. Enabling randomization sets the
// distribution to Uniform with spread = 0.2 × center (the GUI is uniform-only); disabling collapses
// to NO_RANDOM and zeroes the (now meaningless) spread. Must be called between BeginTable/EndTable,
// and advances exactly kShapeTableColumnCount columns — every row helper in this table (this one and
// the file-local wedge row) must honor that column count or ImGui silently misaligns the grid.
//
// Takes the whole `cr` plus the LUMICE_SHAPE_SCALAR_* `slot` this row edits, rather than the single
// ShapeDist& it used to: the Sync column's popup enumerates the OTHER scalars of the same crystal
// (group membership lists, leader lookup, next free group number), so the row needs to see its
// siblings. Resolution goes through gui_state.hpp's ShapeScalarAt — the one mapping authority —
// so no second slot→field table exists to drift.
// Callers MUST pass a named LUMICE_SHAPE_SCALAR_* constant, never a bare integer: the slot order is
// NOT CrystalConfig's field order (UPPER_H is slot 1, PRISM_H slot 2 — see the SLOT-ORDER TRAP note
// in gui_state.hpp), so a positional guess lands one pyramid height's grouping on the other.
// The center slider's range, format and scale are NOT passed in: they are a property of the slot,
// read from gui/shape_scalar_domain.hpp. They used to be four arguments spelled out at every call
// site, which made "what does Prism H allow" a fact about the caller rather than about the field.
// Returns true if any value changed. Does NOT call MarkDirty() — caller is responsible.
// `reload_active_inputs`: true on a frame the slot's ShapeDist was replaced from outside the widgets
// (the edit modal's pull from the pool) — see gui/input_text_reload.hpp.
// `ring`: the column-major Tab ring the row's Value box (always) and Spread box (while enabled)
// belong to — see gui/table_focus_ring.hpp. The row only registers its boxes and places the focus
// where the ring says; it never works out "which box is next" itself. Declared here as an
// incomplete type on purpose: this header stays ImGui-free (see the note above RenderAxisDist),
// and the ring's own header is not.
class TableFocusRing;
bool RenderShapeDistTableRow(const char* label, CrystalConfig& cr, int slot, bool reload_active_inputs,
                             TableFocusRing& ring);

// Render filter summary text consumed by entry-card rows. Exposed so unit /
// GUI tests can assert the rendered string directly. Format spec lives next
// to the implementation in panels.cpp.
std::string FilterSummary(const std::optional<FilterConfig>& f);

// ---- Panel rendering ----

// What a card asked its layer to do this frame. Structural changes are never applied inside the
// card: RenderLayer applies them after its loop over the cards, so no card is drawn under an index
// that has already shifted.
struct EntryCardAction {
  bool delete_requested = false;
  bool duplicate_requested = false;
  // A same-layer drop landed on this card: move the entry at move_from to move_to (final index,
  // MoveEntryWithinLayer semantics). -1 when nothing was dropped.
  int move_from = -1;
  int move_to = -1;
};

// Drag-and-drop payload type of an entry card's drag handle; the payload is a CardDragPayload.
inline constexpr const char* kCardDragPayloadType = "LUMICE_ENTRY_CARD";
struct CardDragPayload {
  int layer_idx;
  int entry_idx;
};

// Final index for a card dragged from `from_idx` and dropped into the gap `insert_before` (0..n:
// the gap above the card of that index, n = below the last card). Returns from_idx when the drop
// would leave the order unchanged (either gap adjacent to the dragged card).
int DropGapToMoveTarget(int from_idx, int insert_before);

// ---- Card ↔ modal shared control copy ----
//
// The Edit Entry modal's top entry bar mirrors the card's Weight row and participation toggle, so
// the strings both sites show live here — one authority, two readers (the card had the wording
// first; it is kept verbatim). These are plain string constants on purpose: panels.hpp stays
// ImGui-free, and a tooltip needs nothing more.

// Hover text for a Weight control whose entry is excluded: the number is currently inert but
// preserved, which is what makes re-enabling lossless.
constexpr char kWeightInertTooltip[] = "Weight is inert while this crystal is excluded. The value is kept.";

// The participation toggle's two-level tooltip — what clicking does from the current state. The
// excluded branch names why the glyph is not an eye: exclusion is "hand the ray share back on the
// next run", not display-time subtraction.
inline const char* ParticipationToggleTooltip(bool enabled) {
  return enabled ? "Participating. Click to exclude this crystal from the next run — its share of "
                   "the total ray count goes to the other crystals (they get more samples)." :
                   "Excluded from the next run. Its Weight is kept and takes effect again when you "
                   "turn it back on.";
}

// Render a single entry card within a layer.
EntryCardAction RenderEntryCard(GuiState& state, int layer_idx, int entry_idx);

// Render a full layer (collapsing header + entry cards + controls).
void RenderLayer(GuiState& state, int layer_idx);

// Scattering section (layer management, rendered inside left panel scroll area).
void RenderScatteringSection(GuiState& state);

// The "+ Layer" primitive: one new scattering layer with a fresh-pool seed entry, promoting a
// near-zero last layer to the continuation default (the footgun #2 guard). The cards' toolbar
// (RenderLeftPanel) and the Analyze workspace's crystal list (analyze_workspace.cpp) are the two
// callers — one implementation, so the two columns cannot drift.
void AddScatteringLayer(GuiState& state);

// Consume a pending EditRequest (a card or button queued it): open the entry editor modal on it,
// resolving a kCard request against an already-open modal (the active tab wins, so a second click
// while editing does not snap the modal back to the Crystal tab), then clear the request. The one
// processing point for both card hosts.
void ProcessEditRequest(GuiState& state);

// Queue the entry editor for one entry's card — the click a compact list row (analyze_workspace)
// turns into, the same request a card body click queues, processed by the same
// ProcessEditRequest at the host's end of frame.
void RequestEntryCardEdit(int layer_idx, int entry_idx);

// A row's (or card's) standing under an armed pick-link: disabled because it is the pick's own
// source or already shares the source's (crystal, filter) — a click would be a no-op — or a
// valid target. One predicate for the cards (RenderEntryCard) and the Analyze workspace's list
// rows, so the two hosts cannot disagree about what is clickable.
enum class PickLinkRowState { kDisabledSelfOrShared, kValidTarget };
PickLinkRowState PickLinkRowStateFor(const GuiState& state, int layer_idx, int entry_idx);

// Complete the share from the clicked row/card (the model) into the armed pick's source (the
// modified) — the cards' ApplyPickLink bind — and disarm the pick. False (nothing written) when
// the row is not a valid target per PickLinkRowStateFor.
void CancelPickLinkOnEscape(GuiState& state);
bool CompletePickLinkAtRow(GuiState& state, int layer_idx, int entry_idx);

// The host's post-pass after a pick completed this frame: re-open the entry editor on the pick's
// SOURCE entry (the entry whose modal armed the pick), so the user resumes editing where they
// started, with the singleton trackball view reset to that crystal's default. No-op when the
// pick is still armed (nothing completed) or no pick was armed at frame entry. RenderLeftPanel
// and the Analyze workspace's list host call it; one implementation.
void ReopenEditorOnPickCompletion(GuiState& state, const std::optional<GuiState::EntryRef>& pick_source_at_entry);

// Scene controls (Sun + Simulation) rendered in the right panel Scene group.
// The Scene group's two segments, split so the Analyze left column can compose them itself:
// Sun in place, Simulation behind a default-collapsed fold — the render budget stays an
// in-place entry there without flattening the column. The composition below keeps the Render
// right panel's shape byte-identical.
void RenderSunControls(GuiState& state);
void RenderSimulationControls(GuiState& state);
void RenderSceneControls(GuiState& state);

// Reset all panel editing state: edit request, selection indices.
// Name kept for GUI test teardown compatibility (was pending-delete only, now broader).
void ResetPendingDeleteState();

// ---- ID-pool sharing helpers (task-gui-linked-entries) ----

// Count how many entries (across all layers) reference (crystal_id, filter_id).
// "Sharing" predicate = both ids equal (filter_id compared including nullopt).
int CountEntriesSharing(const GuiState& state, int crystal_id, const std::optional<int>& filter_id);

// The angle-list editor the overlay section's fold hosts (presets, a custom-angle input, the
// per-entry delete list), opened by the defaults panel's two angle rows as a plain popup anchored
// at their cell. Same editor body, same cap and clamp band, editing the same list;
// `allow_pick=false` drops the crosshair button — it arms the preview picker, which cannot be
// clicked while the defaults modal covers the picture.
void RenderCircleAngleEditorPopup(AngularDistFamily family, bool allow_pick);

// Unlink the given entry from any shared crystal/filter pool slot: clone the
// current pool content into a fresh slot so the entry becomes independent.
// Returns true if the entry actually became disjoint from any other entry.
bool UnlinkEntryFromPool(GuiState& state, int layer_idx, int entry_idx);

// Complete a pick-mode share: copy source entry's (crystal_id, filter_id) onto
// the target entry. Returns true if any id actually changed.
bool ApplyPickLink(GuiState& state, GuiState::EntryRef source, GuiState::EntryRef target);

// ---- Structural edits of one layer's entry list ----
//
// The single primitive for putting an entry at a position other than the end: take the entry at
// from_idx out and reinsert it at to_idx (std::rotate semantics — everything in between shifts one
// step toward from_idx), then repair every positional binding into the layer through
// NotifyEntryMoved (edit_modals.hpp). Duplicate-below and drag-reorder both go through it, so the
// binding repair for a shifted entry is written once. Out-of-range indices and from == to are no-ops.
void MoveEntryWithinLayer(GuiState& state, int layer_idx, int from_idx, int to_idx);

// Duplicate the entry into an independent copy (its own crystal slot, and its own filter slot when
// it has one; `proportion` and `enabled` carried over) placed directly below the original.
// Returns the copy's index, or -1 when the indices are out of range.
int DuplicateEntryBelow(GuiState& state, int layer_idx, int entry_idx);

// Duplicate with the three-state focus semantics the owner ruled on (2026-11-22) — every product
// duplicate goes through this one entry, and it is also the production surface the GUI tests drive:
//
//   - The edit modal is bound to the card being duplicated: commit the modal's pending edit first
//     ("duplicate what you see" — the clone snapshots the pool AFTER the commit), then clone, then
//     rebind the editor to the clone (buffers reinstalled from the clone's fresh pool slots, the
//     section the user was on stays selected, active border migrates with the binding). A pending
//     edit that cannot commit whole (a half-typed filter row — the same gate that disables the
//     Staged OK button) REJECTS the whole duplicate before anything changes: the session stays on
//     the source, the existing row feedback does the talking.
//   - The edit modal is closed: no editor session to continue, so the focus gesture is the flash —
//     the clone's border fades once over kDuplicateFlashSeconds (GuiState::DuplicateFlash).
//   - The edit modal is bound to a DIFFERENT card: nothing about that session changes; the
//     positional compensation inside MoveEntryWithinLayer keeps its binding meaning the same
//     entry, and no flash is armed (the edit is not this card's).
//
// Returns the copy's index, -1 on out-of-range indices or on the reject path above. The plain
// DuplicateEntryBelow stays a pure state transform (unit tests drive it without an ImGui context);
// everything here that needs a frame clock or the modal lives in this wrapper.
int DuplicateEntryWithFocusFollow(GuiState& state, int layer_idx, int entry_idx);

// The fade factor the duplicate flash draws with, for THIS card: 1.0 at the arm frame decaying
// linearly to 0.0 over kDuplicateFlashSeconds, 0.0 when this entry is not the flash target or the
// flash has expired. Pure read over GuiState::duplicate_flash plus ImGui's frame clock — exported
// so a GUI test can assert the exact quantity the border draw consumes, not a parallel one.
// Requires an ImGui context (GetTime); production consumes it in RenderEntryCard.
float DuplicateFlashStrength(const GuiState& state, int layer_idx, int entry_idx);

// Expire an elapsed duplicate flash. Called once per frame from the layer-list render pass: the
// draw-side strength check would hide it anyway, but the state itself is what tests and the tick
// reason about, so the struct is dropped on the frame after its deadline, not kept as a zombie.
void TickDuplicateFlash(GuiState& state);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_PANELS_HPP
