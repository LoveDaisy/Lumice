#ifndef LUMICE_GUI_PANELS_HPP
#define LUMICE_GUI_PANELS_HPP

// Full include (not forward declaration) because RenderAxisDist takes AxisDist by reference,
// requiring the complete type definition. This propagates gui_state.hpp to all includers.
#include "gui/components/scalar_controls.hpp"
#include "gui/gui_state.hpp"

namespace lumice::gui {

using components::DragFloatField;
using components::LabelColumnGapX;
using components::LabelPlacement;
using components::PushLabelColumnItemWidth;
using components::SetNextComboPopupTopMost;
using components::SliderIntWithInput;
using components::SliderWithInput;

// ---- Edit request (shared between panels.cpp and app_panels.cpp) ----
enum class EditTarget { kNone, kCrystal, kAxis, kFilter, kCard };

struct EditRequest {
  EditTarget target = EditTarget::kNone;
  int layer_idx = -1;
  int entry_idx = -1;
};

const EditRequest& GetEditRequest();
void ResetEditRequest();

// ---- Axis distribution controls (shared between panels and edit modals) ----

// Render axis distribution controls (combo + mean + std sliders).
// Returns true if any value changed. Does NOT call MarkDirty() — caller is responsible.
// Shared domain fields reload active toolkit input on external document changes.
bool RenderAxisDist(const char* label, AxisDist& axis, float mean_min, float mean_max);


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
// Reads a live crystal through the presenter, edits a frame-local proposal and publishes only
// the accepted scalar change through its domain operation. No retained document copy.
// The center slider's range, format and scale are NOT passed in: they are a property of the slot,
// read from gui/shape_scalar_domain.hpp. They used to be four arguments spelled out at every call
// site, which made "what does Prism H allow" a fact about the caller rather than about the field.
// Returns true if any value changed. Does NOT call MarkDirty() — caller is responsible.
// `ring`: the column-major Tab ring the row's Value box (always) and Spread box (while enabled)
// belong to — see gui/table_focus_ring.hpp. The row only registers its boxes and places the focus
// where the ring says; it never works out "which box is next" itself. Declared here as an
// incomplete type on purpose: this header stays ImGui-free (see the note above RenderAxisDist),
// and the ring's own header is not.
class TableFocusRing;
class EntryEditorPresenter;
bool RenderShapeDistTableRow(const char* label, EntryEditorPresenter& presenter, int slot, TableFocusRing& ring);

// ---- Panel rendering ----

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
bool CompletePickLinkAtRow(GuiState& state, int layer_idx, int entry_idx);

// The host's post-pass after a pick completed this frame: re-open the entry editor on the pick's
// SOURCE entry (the entry whose modal armed the pick), so the user resumes editing where they
// started, with the singleton trackball view reset to that crystal's default. No-op when the
// pick is still armed (nothing completed) or no pick was armed at frame entry. RenderLeftPanel
// and the Analyze workspace's list host call it; one implementation.
void ReopenEditorOnPickCompletion(GuiState& state, const std::optional<EntryId>& pick_source_at_entry);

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
bool ApplyPickLink(GuiState& state, EntryId source, EntryId target);

// Positional adapters resolve stable identities before delegating to the presenter.
void MoveEntryWithinLayer(GuiState& state, int layer_idx, int from_idx, int to_idx);
int DuplicateEntryBelow(GuiState& state, int layer_idx, int entry_idx);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_PANELS_HPP
