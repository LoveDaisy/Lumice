#pragma once

#include <optional>
#include <utility>

#include "presenter/wedge_feedback.hpp"
#include "util/slider_scale.hpp"

namespace lumice::gui::components {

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
                     bool* active = nullptr, float avail_override = 0.0f, bool focus_input_now = false,
                     std::optional<std::pair<float, float>> slider_domain = {}, bool compact_exact = false,
                     const char* compact_format = nullptr);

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

// ---- Shared ImGui combo-popup fix (panels.cpp and edit_modals.cpp both call this) ----

// Mark the next combo's popup viewport as TopMost so it shares NSWindow level with a detached
// OS-viewport modal (see panels.cpp for the full mechanism writeup). Single definition — both
// modal-internal combos (edit_modals.cpp) and panel-internal combos (RenderShapeDistTypeCombo
// below) call this same function rather than each inlining their own copy.
void SetNextComboPopupTopMost();

// The three Miller-index boxes plus their live feedback line, with no confirm button of its own.
//
// Split out of the dropdown's custom-input row so the Settings panel's "add a preset" row is the
// SAME control rather than a second one that looks like it: what a triple means, which grade its
// message carries and when it may be committed are decided here once, and the caller only decides
// what its own button does with the verdict (write an angle into a crystal, or append a saved
// preset).
//
// `storage_prefix` keys the boxes' contents in ImGui's per-window storage. Every concurrently live
// caller must pass a distinct one — Upper A and Lower A already do, because SliderWithPresetEdit
// runs twice per frame and a shared key would make what the user typed under one reappear under the
// other.
//
// `out_h` / `out_k` / `out_l` receive what is in the boxes right now (never null); the return value
// is that triple's verdict.
CustomWedgeInputFeedback RenderMillerIndexInputRow(const char* storage_prefix, int* out_h, int* out_k, int* out_l);


}  // namespace lumice::gui::components
