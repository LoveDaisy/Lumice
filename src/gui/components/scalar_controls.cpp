#include "gui/components/scalar_controls.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gui/components/controls.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/gui_constants.hpp"
#include "gui/input_text_reload.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/slider_mapping.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "util/compact_number.hpp"

namespace lumice::gui::components {

namespace {
// Render a slider with nonlinear scale mapping (sqrt/log/loglinear/linear).
// Must be called between PushItemWidth/PopItemWidth. Does NOT clamp — caller must clamp after.
// Note: `fmt` is only used for kLinear mode; nonlinear modes display a blank slider label.
static bool RenderNonlinearSlider(const char* slider_id, float* value, float min_val, float max_val, const char* fmt,
                                  SliderScale scale) {
  bool changed = false;
  // ImGuiSliderFlags_NoInput disables Ctrl+Click → InputText across all
  // SliderFloat / SliderInt calls to work around a macOS Screen Recording bug
  // that pollutes modifier state and traps sliders in text-edit mode. Users
  // enter values via the paired InputFloat on the right side of SliderWithInput.
  if (scale == SliderScale::kSqrt && min_val >= 0.0f) {
    float sqrt_val = std::sqrt(std::max(*value, 0.0f));
    float sqrt_max = std::sqrt(max_val);
    if (ImGui::SliderFloat(slider_id, &sqrt_val, 0.0f, sqrt_max, "", ImGuiSliderFlags_NoInput)) {
      // The *Snapped inverses here are load-bearing, not tidiness: at a slider stop the plain
      // round trip lands a few ULP short of the bound, which core's absolute-epsilon predicates
      // read as a different value entirely. See slider_mapping.hpp for the full account.
      *value = slider_mapping::SqrtNormToValueSnapped(sqrt_val, sqrt_max, max_val);
      changed = true;
    }
  } else if (scale == SliderScale::kLog && min_val > 0.0f) {
    float norm = slider_mapping::LogValueToNorm(*value, min_val, max_val);
    if (ImGui::SliderFloat(slider_id, &norm, 0.0f, 1.0f, "", ImGuiSliderFlags_NoInput)) {
      *value = slider_mapping::LogNormToValueSnapped(norm, min_val, max_val);
      changed = true;
    }
  } else if (scale == SliderScale::kLogLinear && min_val >= 0.0f) {
    // Any non-negative floor, not just exactly 0: the law's linear segment now runs
    // [min_val, kLogLinearX0]. Its upper limit (min_val < kLogLinearX0) is not re-checked here
    // because it is checked where the floors are written -- shape_scalar_domain.hpp static_asserts
    // it over every kLogLinear row -- and a runtime test here could only fail after the value had
    // already been drawn.
    float norm = slider_mapping::LogLinearValueToNorm(*value, min_val, max_val);
    if (ImGui::SliderFloat(slider_id, &norm, 0.0f, 1.0f, "", ImGuiSliderFlags_NoInput)) {
      *value = slider_mapping::LogLinearNormToValueSnapped(norm, min_val, max_val);
      changed = true;
    }
  } else {
    // Linear: no *Snapped counterpart, and none is needed. The three branches above snap because
    // they round-trip the value through a transform and its inverse, which lands a few ULP short
    // of the bound at a stop. This branch hands `value` to ImGui untransformed, and ImGui itself
    // special-cases the extents -- ScaleValueFromRatioT (imgui_widgets.cpp) opens with
    // `if (t <= 0.0f ...) return v_min; if (t >= 1.0f) return v_max;`, so a stop yields the bound
    // bit-for-bit. Verified against the vendored copy rather than inferred from the other
    // branches, because it matters here: the Mean slider runs through this branch, and its value
    // feeds the same family of absolute-epsilon predicates (IsRollMeanAtMultipleOf30, and the
    // 90-degree latitude center inside IsFullSphereUniform) that a few ULP would flip exactly as
    // the Range slider's drift once flipped IsFullSphereUniform.
    changed |= ImGui::SliderFloat(slider_id, value, min_val, max_val, fmt, ImGuiSliderFlags_NoInput);
  }
  return changed;
}

}  // namespace

// The horizontal gap between a field's controls and its name — the input->label gap under
// kTrailing, the label->controls gap under kLeading, and the entry card's value-column offset.
// One named quantity rather than a literal at each site, for two reasons: the placements are then
// GUARANTEED to reserve the same width (a row switching between them cannot shift its
// neighbours), and the choice of style constant lands in one place rather than four.
//
// That single-owner property, not the numeric value, is what stops a second convention from
// existing — which is why the value could be settled independently of the layout work that
// consumes it. It is settled: ItemInnerSpacing.x, because ImGui's own Combo hardcodes its label at
// `bb.Max.x + ItemInnerSpacing.x` inside BeginCombo where no caller can reach it, so a hand-built
// row can only share a vertical line with a combo row by following it. Full rationale in
// scalar_controls.hpp.
float LabelColumnGapX() {
  return ImGui::GetStyle().ItemInnerSpacing.x;
}

void PushLabelColumnItemWidth() {
  ImGui::PushItemWidth(-(UiPx(kLabelColWidth) + LabelColumnGapX()));
}

// Compute slider width and prepare IDs for the [slider] [input] Label layout.
// Writes slider_id and input_id buffers, returns the computed slider width.
// The id string of the input box SliderWithInput / SliderIntWithInput submit for `label`. The one
// owner of that rule: PrepareSliderLayout builds the widget's id from it, and
// ReloadSliderInputIfActive (input_text_reload.hpp) asks it which widget to reload.
static void FormatSliderInputId(const char* label, char* input_id, size_t input_id_size) {
  snprintf(input_id, input_id_size, "##%s_input", label);
}

// Under LabelPlacement::kNone the text label is omitted (table-cell mode): the width no longer
// reserves kLabelColWidth nor its gap, so the [slider][input] pair fills the whole cell
// (GetContentRegionAvail() == column width inside a BeginTable cell). kLeading and kTrailing return
// the SAME width — the label column is reserved either way, only the draw order differs.
static float PrepareSliderLayout(const char* label, char* display_label_out, size_t display_buf_size, char* slider_id,
                                 size_t slider_id_size, char* input_id, size_t input_id_size, char* label_id,
                                 size_t label_id_size, LabelPlacement label_placement = LabelPlacement::kTrailing,
                                 float avail_override = 0.0f, bool* stacked_out = nullptr) {
  // Strip ImGui ID suffix (e.g. "Azimuth##view" → display "Azimuth")
  const char* hash_pos = strstr(label, "##");
  if (hash_pos) {
    auto len = static_cast<size_t>(hash_pos - label);
    if (len >= display_buf_size)
      len = display_buf_size - 1;
    memcpy(display_label_out, label, len);
    display_label_out[len] = '\0';
  } else {
    snprintf(display_label_out, display_buf_size, "%s", label);
  }

  snprintf(slider_id, slider_id_size, "##%s_slider", label);
  FormatSliderInputId(label, input_id, input_id_size);
  snprintf(label_id, label_id_size, "##%s_label", label);

  float spacing = ImGui::GetStyle().ItemSpacing.x;
  float label_gap = LabelColumnGapX();
  float avail_w = avail_override > 0.0f ? avail_override : ImGui::GetContentRegionAvail().x;
  // With a label (either side): subtract kLabelColWidth + the slider->input spacing + the
  // control<->label gap. Without one (kNone, table-cell mode): only the slider->input spacing.
  //
  // The two gaps are different constants on purpose. The control<->label gap comes from
  // LabelColumnGapX() (see scalar_controls.hpp for why that value and not ItemSpacing.x). It must stay
  // paired with FinishSliderLayout's SameLine below and with BeginLeadingLabelLayout's cursor
  // jump: the label's x is (right edge - kLabelColWidth) whatever value the pair takes -- the term
  // cancels -- but the CONTROL's right edge is this value, so a mismatched pair moves the controls
  // out of their column while leaving the labels looking correct.
  const float reserved = label_placement == LabelPlacement::kNone ?
                             (UiPx(kInputWidth) + spacing) :
                             (UiPx(kInputWidth) + UiPx(kLabelColWidth) + spacing + label_gap);
  // The stacked flag: the line cannot hold slider + input (+ label) with a usable track — the
  // floor below would paper over it while the fixed parts rode past the clip. The caller (see
  // SliderWithInput) then moves the label and the input to their own lines, one implementation,
  // ids unchanged; wide layouts never arm it — only widths that previously overflowed do.
  if (stacked_out != nullptr) {
    *stacked_out = avail_w - reserved < UiPx(40.0f);
  }
  float slider_w = avail_w - reserved;
  if (slider_w < UiPx(40.0f))
    slider_w = UiPx(40.0f);
  return slider_w;
}

// Submit a MEASUREMENT item: the layout advance, the item rect and the test-engine registration an
// InvisibleButton of this size would produce, without the button behaviour.
//
// Why not simply InvisibleButton. "Invisible" is a statement about drawing, not about the pointer:
// ButtonBehavior claims HoveredId for the item's whole rect, and ImGui then refuses hover to every
// later item whose rect overlaps a hovered one (ItemHoverable, imgui.cpp). A probe sitting over a
// row's text therefore took the pointer from whatever is drawn after that text, silently. On the
// entry card that is the icon rail, which is submitted after all three text rows: a value wider
// than its column — the clip rect shortens the picture and nothing else — left the Duplicate button
// dead under the part the text had run into, with nothing on screen to explain it. The same
// HoveredId also made the card's own click handler, which asks IsAnyItemHovered() before treating a
// press as "the card was clicked", read bare text as a widget, so pressing a row's text stopped
// opening the editor.
//
// What the probe is FOR is its rect: text is submitted under id 0, so a test cannot ask where a
// row's label or value sits, and that position is exactly what the label-column and value-column
// invariants are about (deriving it from a neighbouring widget plus a spacing constant would
// compare the layout code against itself). ItemAdd supplies that rect and takes no pointer state
// at all — it is the one of InvisibleButton's three internals that the test engine reads.
//
// The layout is submitted identically (CalcItemSize, then ItemSize, then ItemAdd), because these
// probes are pixel-neutral by contract: a row must not change height depending on whether it
// carries one. ImGuiItemFlags_NoNav is what InvisibleButton passes by default, so the probe also
// takes no Tab stop and no nav focus, and the keyboard traversal order of every panel built from
// these rows is unchanged.
static void ItemProbe(const char* probe_id, const ImVec2& size) {
  if (size.x <= 0.0f || size.y <= 0.0f) {  // nothing to measure (and no useful rect to register)
    return;
  }
  ImGuiContext& g = *ImGui::GetCurrentContext();
  ImGuiWindow* window = g.CurrentWindow;
  const ImVec2 item_size = ImGui::CalcItemSize(size, 0.0f, 0.0f);
  const ImVec2 item_min = window->DC.CursorPos;
  const ImRect bb(item_min, ImVec2(item_min.x + item_size.x, item_min.y + item_size.y));
  ImGui::ItemSize(item_size);
  if (!ImGui::ItemAdd(bb, window->GetID(probe_id), nullptr, ImGuiItemFlags_NoNav)) {
    return;  // clipped: InvisibleButton also reported nothing for this frame
  }
  IMGUI_TEST_ENGINE_ITEM_INFO(g.LastItemData.ID, probe_id, g.LastItemData.StatusFlags);
}

// Draw a row's label at its own position, with a probe over it so the GUI test engine can locate it.
//
// The probe's horizontal extent is the text's, exactly — same cursor x, same CalcTextSize — which
// is the axis the label-column invariant is stated on; vertically it sits on the line box rather
// than on the glyph box, because the text's baseline offset is only applied inside TextEx.
//
// Order matters and is not interchangeable. ImGui derives a line's height from the LAST item
// submitted on it (ItemSize reads DC.CurrLineSize, which the previous ItemSize zeroed), so a
// probe submitted after the text ends the row on the probe's text-height box instead of the
// row's frame-height box — one pixel per row, accumulating down the panel into a visible shift.
// Submitting the probe first and then handing the line back (SameLine restores CurrLineSize and
// the baseline offset from the probe's PrevLine values; SetCursorScreenPos puts x back) leaves
// TextUnformatted as the item that closes the line, exactly as before.
static void TextWithLabelProbe(const char* display_label, const char* probe_id) {
  const ImVec2 size = ImGui::CalcTextSize(display_label);
  if (size.x > 0.0f && size.y > 0.0f) {  // nothing to probe for an empty label
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ItemProbe(probe_id, size);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorScreenPos(pos);
  }
  ImGui::TextUnformatted(display_label);
}

// Draw the label BEFORE slider + input, then park the cursor at the start of the control column.
// The jump is by absolute position rather than SameLine's advance so that a short label and a long
// one put their controls in the same place — which is the entire reason the label column has a
// fixed width. Returns nothing; the caller draws the controls at the cursor it leaves behind.
//
// The gap term is LabelColumnGapX(), the same owner FinishSliderLayout's SameLine takes: a leading
// row and a trailing row reserve the same width, so switching a row between them cannot move its
// neighbours' controls.
static void BeginLeadingLabelLayout(const char* display_label, const char* label_id) {
  const ImVec2 line_start = ImGui::GetCursorScreenPos();
  // Centres the label text against the frame-height controls that follow it, the same way an ImGui
  // widget's own label is centred. Without it the label sits at the top of the row while the
  // slider fills it, and a column of leading labels reads as drifting upward.
  ImGui::AlignTextToFramePadding();
  TextWithLabelProbe(display_label, label_id);
  ImGui::SameLine();
  ImGui::SetCursorScreenPos(ImVec2(line_start.x + UiPx(kLabelColWidth) + LabelColumnGapX(), line_start.y));
}

// Render the label text after slider + input.
static void FinishSliderLayout(const char* display_label, const char* label_id) {
  ImGui::SameLine(0.0f, LabelColumnGapX());  // paired with PrepareSliderLayout
  TextWithLabelProbe(display_label, label_id);
}

bool SliderWithInput(const char* label, float* value, float min_val, float max_val, const char* fmt, SliderScale scale,
                     LabelPlacement label_placement, bool* committed, bool* active, float avail_override,
                     bool focus_input_now, std::optional<std::pair<float, float>> slider_domain, bool compact_exact,
                     const char* compact_format) {
  char display_buf[64];
  char slider_id[64];
  char input_id[64];
  char label_id[64];
  bool stacked = false;
  float slider_w =
      PrepareSliderLayout(label, display_buf, sizeof(display_buf), slider_id, sizeof(slider_id), input_id,
                          sizeof(input_id), label_id, sizeof(label_id), label_placement, avail_override, &stacked);

  const float old_value = *value;
  const auto draw_input = [&] {
    // Hover/focus use the exact format BEFORE InputFloat captures its activation text.
    // Resting precision must never become the starting value of a subsequent edit.
    auto& g = *ImGui::GetCurrentContext();
    const ImGuiID id = ImGui::GetID(input_id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool exact =
        g.ActiveId == id || g.NavActivateId == id || focus_input_now ||
        ImGui::IsMouseHoveringRect(p, ImVec2(p.x + ImGui::CalcItemWidth(), p.y + ImGui::GetFrameHeight()));
    const char* resting_format = compact_format ? compact_format : CompactNumberFormat(*value);
    const char* input_format = compact_exact ? (exact ? "%.9g" : resting_format) : fmt;
    float input_value = *value == 0 ? 0.0f : *value;
    if (ImGui::InputFloat(input_id, &input_value, 0, 0, input_format))
      *value = input_value;
  };
  const auto draw_slider = [&] {
    const auto bounds = slider_domain.value_or(std::make_pair(min_val, max_val));
    float track_value = std::clamp(*value, bounds.first, bounds.second);
    if (RenderNonlinearSlider(slider_id, &track_value, bounds.first, bounds.second, compact_exact ? "" : fmt, scale))
      *value = track_value;
  };

  if (stacked) {
    // The line cannot hold slider + input + label with a usable track: the label owns the line
    // above (wrapped at the same budget the width decision consumed — an avail_override caller's
    // right edge holds here too, not a freshly re-read region), the slider takes that budget,
    // the input drops below at its own width. kNone means the name already lives in another
    // column — it stays undrawn here as everywhere else. Same widgets, same ids, same
    // committed/active aggregation; only the geometry answers the width.
    const float budget = avail_override > 0.0f ? avail_override : ImGui::GetContentRegionAvail().x;
    if (label_placement != LabelPlacement::kNone) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + budget);
      ImGui::TextWrapped("%s", display_buf);
      ImGui::PopTextWrapPos();
    }
    ImGui::PushItemWidth(budget);
    draw_slider();
    const bool slider_committed = ImGui::IsItemDeactivatedAfterEdit();
    const bool slider_active = ImGui::IsItemActive();
    ImGui::PopItemWidth();

    ImGui::PushItemWidth(std::min(UiPx(kInputWidth), budget));
    if (focus_input_now) {
      ImGui::SetKeyboardFocusHere(0);
    }
    draw_input();
    const bool input_committed = ImGui::IsItemDeactivatedAfterEdit();
    const bool input_active = ImGui::IsItemActive();
    ImGui::PopItemWidth();

    *value = std::clamp(*value, min_val, max_val);
    if (committed) {
      *committed = slider_committed || input_committed;
    }
    if (active) {
      *active = slider_active || input_active;
    }
    return *value != old_value;
  }

  if (label_placement == LabelPlacement::kLeading) {
    BeginLeadingLabelLayout(display_buf, label_id);
  }
  ImGui::PushItemWidth(slider_w);
  draw_slider();
  const bool slider_committed = ImGui::IsItemDeactivatedAfterEdit();
  const bool slider_active = ImGui::IsItemActive();
  ImGui::PopItemWidth();

  ImGui::SameLine();
  ImGui::PushItemWidth(UiPx(kInputWidth));
  if (focus_input_now) {
    ImGui::SetKeyboardFocusHere(0);  // 0 = the very next item, which is this box; never a count
  }
  draw_input();
  const bool input_committed = ImGui::IsItemDeactivatedAfterEdit();
  const bool input_active = ImGui::IsItemActive();
  ImGui::PopItemWidth();

  *value = std::clamp(*value, min_val, max_val);

  if (committed) {
    *committed = slider_committed || input_committed;
  }
  if (active) {
    *active = slider_active || input_active;
  }

  if (label_placement == LabelPlacement::kTrailing) {
    FinishSliderLayout(display_buf, label_id);
  }
  return *value != old_value;
}

bool DragFloatField(const char* label, float* value, float min_val, float max_val, const char* fmt, SliderScale scale) {
  char drag_id[80];
  snprintf(drag_id, sizeof(drag_id), "##%s", label);

  ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
  if (scale != SliderScale::kLinear) {
    flags |= ImGuiSliderFlags_Logarithmic;
  }
  // Full domain per kDragTrackReferenceWidth pixels of drag, in both modes: ImGui divides a
  // logarithmic drag's delta by (max - min) before applying it, which cancels the numerator here.
  const float speed = (max_val - min_val) / UiPx(kDragTrackReferenceWidth);
  const float old_value = *value;
  ImGui::DragFloat(drag_id, value, speed, min_val, max_val, fmt, flags);

  // ImGui does not give DragFloat a resize cursor on its own (unlike a window border or a table
  // column boundary), so the affordance has to be set explicitly for hover and drag alike.
  if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
  }

  // Unconditional, and NOT redundant with ImGuiSliderFlags_AlwaysClamp: that flag constrains the
  // values the widget itself produces, and deliberately leaves a value it was handed out of range
  // alone. SliderWithInput ends with exactly this line, and things depend on it — a .lmc written by
  // hand, or a lens switch that narrows a bound under a value that was legal a frame ago (the
  // globe's elevation limit), reach the field without going through any control, and the control is
  // what pulls them back in. Without it the page renders an out-of-domain value as if it were fine.
  *value = std::clamp(*value, min_val, max_val);
  // Same return contract as SliderWithInput: "the value is not what it was", clamp included, since
  // a clamp is a change the caller has to commit like any other.
  return *value != old_value;
}

// SliderInt + InputInt + label text, same layout as SliderWithInput.
// Returns true if value changed.
bool SliderIntWithInput(const char* label, int* value, int min_val, int max_val, LabelPlacement label_placement,
                        bool* committed, bool* active) {
  char display_buf[64];
  char slider_id[64];
  char input_id[64];
  char label_id[64];
  bool stacked = false;
  float slider_w = PrepareSliderLayout(label, display_buf, sizeof(display_buf), slider_id, sizeof(slider_id), input_id,
                                       sizeof(input_id), label_id, sizeof(label_id), label_placement, 0.0f, &stacked);

  const int old_value = *value;

  if (stacked) {
    // The stacked twin of SliderWithInput's narrow form: label above (at the same budget the
    // width decision consumed, and only when the placement draws a label at all), full-width
    // track, the input on its own line — one shared shape, kNone stays label-free.
    const float budget = ImGui::GetContentRegionAvail().x;
    if (label_placement != LabelPlacement::kNone) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + budget);
      ImGui::TextWrapped("%s", display_buf);
      ImGui::PopTextWrapPos();
    }
    ImGui::PushItemWidth(budget);
    ImGui::SliderInt(slider_id, value, min_val, max_val, "%d", ImGuiSliderFlags_NoInput);
    const bool slider_committed_s = ImGui::IsItemDeactivatedAfterEdit();
    const bool slider_active_s = ImGui::IsItemActive();
    ImGui::PopItemWidth();

    ImGui::PushItemWidth(std::min(UiPx(kInputWidth), budget));
    ImGui::InputInt(input_id, value, 0, 0);
    const bool input_committed_s = ImGui::IsItemDeactivatedAfterEdit();
    const bool input_active_s = ImGui::IsItemActive();
    ImGui::PopItemWidth();

    *value = std::clamp(*value, min_val, max_val);
    if (committed) {
      *committed = slider_committed_s || input_committed_s;
    }
    if (active) {
      *active = slider_active_s || input_active_s;
    }
    return *value != old_value;
  }

  if (label_placement == LabelPlacement::kLeading) {
    BeginLeadingLabelLayout(display_buf, label_id);
  }
  ImGui::PushItemWidth(slider_w);
  ImGui::SliderInt(slider_id, value, min_val, max_val, "%d", ImGuiSliderFlags_NoInput);
  const bool slider_committed = ImGui::IsItemDeactivatedAfterEdit();
  const bool slider_active = ImGui::IsItemActive();
  ImGui::PopItemWidth();

  ImGui::SameLine();
  ImGui::PushItemWidth(UiPx(kInputWidth));
  ImGui::InputInt(input_id, value, 0, 0);
  const bool input_committed = ImGui::IsItemDeactivatedAfterEdit();
  const bool input_active = ImGui::IsItemActive();
  ImGui::PopItemWidth();

  *value = std::clamp(*value, min_val, max_val);

  if (committed) {
    *committed = slider_committed || input_committed;
  }
  if (active) {
    *active = slider_active || input_active;
  }

  if (label_placement == LabelPlacement::kTrailing) {
    FinishSliderLayout(display_buf, label_id);
  }
  return *value != old_value;
}

// ---- Shared combo-popup fix (see scalar_controls.hpp) ----
//
// Mark the next popup's viewport as TopMost so it shares NSWindow level with the
// modal when the modal is detached into its own OS viewport. Without this,
// popups default to normal level (0) while the detached modal sits at
// NSFloatingWindowLevel (3, set via the modal's own SetNextWindowClass /
// ImGuiViewportFlags_TopMost in RenderEditModals), causing the popup to render
// behind the modal — invisible and click-throughable. Must be called before
// every modal-internal `BeginCombo` / `Combo` / `RenderAxisDist` call site, and
// before every modal-internal `BeginPopup` whose window can outgrow its host
// (currently the wedge preset dropdown in SliderWithPresetEdit, edit_modals.cpp,
// and the sync-group picker in RenderSyncCell, panels.cpp below) — Begin
// late-creates such a popup's own OS viewport without
// TopMost (imgui.cpp:7794-7806 of v1.91.8-docking), the same level inversion.
//
// MAINTAINER: any new Combo / BeginCombo inside modal rendering functions
// (RenderCrystalPreviewPane / RenderCrystalModal / RenderAxisModal /
// RenderFilterModal, all in edit_modals.cpp) MUST be preceded by a call to
// this helper. Forgetting the call has no compile-time error and silently
// regresses to the original bug — only visible in detached-modal state which
// CI cannot reproduce (hidden GLFW window pins GetMainViewport()->Pos to (0,0)).
//
// Mechanism: BeginCombo internally backs up and restores g.NextWindowData (see
// imgui_widgets.cpp:1837/1906), so the flags set here propagate through to the
// combo popup's `Begin` call inside `BeginComboPopup`. Validated against
// macOS GLFW backend (CGWindowListCopyWindowInfo reports popup layer=3 after
// applying this; without it layer=0). See ocornut/imgui#6216.
//
// For a direct `BeginPopup` call site the propagation is simpler: Begin itself
// consumes g.NextWindowData, and the WindowClass override is applied when the
// split-off viewport's flags are recomputed in WindowSyncOwnedViewport
// (imgui.cpp:16352-16353). Queue the class after OpenPopup and immediately
// before BeginPopup — both of BeginPopup's early-out paths clear NextWindowData
// (imgui.cpp:12362 and BeginPopupEx's IsPopupOpen early-out), so the queued
// class is consumed or dropped within the pair and never leaks to another
// window. Pinned by the edit_modal wedge_preset_popup_* and
// sync_group_popup_topmost_arm gui_test cases.
//
// UPGRADE NOTE: re-verify the NextWindowData backup/restore path in
// imgui_widgets.cpp::BeginCombo when upgrading ImGui past v1.91.8-docking.
// `ImGuiWindowClass.ViewportFlagsOverrideSet` is alpha API (per ocornut in
// #7105) and the backup/restore pair (lines 1837/1906 above) may shift across
// versions; if combo popups regress to layer=0 after an upgrade, audit those
// two sites first. For the BeginPopup leg, re-verify imgui.cpp:7794-7806 and
// WindowSyncOwnedViewport instead.
void SetNextComboPopupTopMost() {
  ImGuiWindowClass wc;
  wc.ViewportFlagsOverrideSet = ImGuiViewportFlags_TopMost;
  ImGui::SetNextWindowClass(&wc);
}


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
  components::NextControlWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_h", &h, 0, 0);
  ImGui::SameLine();
  components::NextControlWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_k", &k, 0, 0);
  ImGui::SameLine();
  // i is shown, never typed. It is the redundant Miller-Bravais index, defined as -(h+k) — the C
  // API says so and refuses to accept it for exactly that reason, since a passed i can contradict
  // the other two. Displaying the derived value keeps the four-index notation the preset labels
  // use while leaving no state in which i disagrees with h and k.
  int i_derived = -(h + k);
  {
    const components::DisabledControls disabled{};
    components::NextControlWidth(UiPx(kIndexInputWidth));
    ImGui::InputInt("##custom_wedge_i", &i_derived, 0, 0);
  }
  ImGui::SameLine();
  components::NextControlWidth(UiPx(kIndexInputWidth));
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
    components::DrawStatusText(grade, "= %.3f\xc2\xb0", static_cast<double>(fb.angle_deg));
  } else {
    components::DrawStatusText(grade, "= --");
  }

  if (!fb.message.empty()) {
    {
      const components::TextWrap wrap{ components::ReadLayout().cursor_x + UiPx(kMessageWrapWidth) };

      const components::ControlColors control_colors{ ImGuiCol_Text, grade };
      ImGui::TextUnformatted(fb.message.c_str());
    }
  }

  *out_h = h;
  *out_k = k;
  *out_l = l;
  return fb;
}


}  // namespace lumice::gui::components

namespace lumice::gui {
void ReloadInputTextIfActive(ImGuiID id) {
  // Only the active widget holds an edit in flight; GetInputTextState also answers for the LAST
  // active box after it deactivated (ImGui keeps that state around to recycle the cursor), and a
  // reload request parked on an inactive state would fire the next time the box is clicked into.
  if (id == 0 || ImGui::GetActiveID() != id) {
    return;
  }
  if (ImGuiInputTextState* state = ImGui::GetInputTextState(id)) {
    state->ReloadUserBufAndSelectAll();
  }
}

void ReloadSliderInputIfActive(const char* label) {
  char input_id[64];
  components::FormatSliderInputId(label, input_id, sizeof(input_id));
  ReloadInputTextIfActive(ImGui::GetID(input_id));
}

}  // namespace lumice::gui
