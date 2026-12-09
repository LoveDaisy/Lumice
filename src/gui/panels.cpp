#include "gui/panels.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/axis_presets.hpp"
#include "gui/components/card_list.hpp"
#include "gui/crystal_card.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/destructive_style.hpp"
#include "gui/edit_modals.hpp"
#include "gui/entry_delete.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"
#include "gui/input_text_reload.hpp"
#include "gui/raypath_segments.hpp"  // FormatSummandText (non-degenerate SoP summary)
#include "gui/semantic_colors.hpp"
#include "gui/shape_scalar_domain.hpp"
#include "gui/slider_format_rules.hpp"
#include "gui/slider_mapping.hpp"
#include "gui/table_focus_ring.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"  // DescribeAxisPresetDomain — the badge tooltip's second line
#include "imgui.h"
#include "presenter/entry_editor_presenter.hpp"
// imgui_internal.h for two things. ReloadInputTextIfActive: GetActiveID / GetInputTextState /
// ReloadUserBufAndSelectAll have no public-header spelling (the reload is ImGui's own WIP remedy,
// imgui_internal.h "Reload user buf (WIP #2890)"). ItemProbe: ItemSize / ItemAdd /
// IMGUI_TEST_ENGINE_ITEM_INFO are the same three internals InvisibleButton is built from, and the
// probe needs exactly those three without the ButtonBehavior that comes with them. An ImGui
// upgrade that promotes or renames any of these must update those call sites.
#include "imgui_internal.h"
#include "lumice_editor.h"
#include "lumice_engine.h"
#include "lumice_scene.h"

namespace lumice::gui {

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

// ---- Edit request state ----
EditRequest g_edit_request;

}  // namespace

// ---- ID-pool sharing helpers (task-gui-linked-entries) ----

int CountEntriesSharing(const GuiState& state, int crystal_id, const std::optional<int>& filter_id) {
  int count = 0;
  for (const auto& layer : state.layers) {
    for (const auto& e : layer.entries) {
      if (e.crystal_id == crystal_id && e.filter_id == filter_id) {
        ++count;
      }
    }
  }
  return count;
}

namespace {
EntryId EntryAt(GuiState& state, int layer, int entry) {
  state.EnsureEntityIds();
  if (layer < 0 || layer >= static_cast<int>(state.layers.size()) || entry < 0 ||
      entry >= static_cast<int>(state.layers[layer].entries.size())) {
    return EntryId{};
  }
  return state.layers[layer].entries[entry].id;
}
std::unordered_map<uint64_t, components::CardListState> g_card_views;
components::CardRelations g_card_relations;
}  // namespace

bool UnlinkEntryFromPool(GuiState& state, int layer_idx, int entry_idx) {
  return EntryEditorPresenter(state, state).UnlinkEntry(EntryAt(state, layer_idx, entry_idx));
}

bool ApplyPickLink(GuiState& state, EntryId source, EntryId target) {
  return EntryEditorPresenter(state, state).LinkEntry(target, source);
}

int DropGapToMoveTarget(int from_idx, int insert_before) {
  return insert_before > from_idx ? insert_before - 1 : insert_before;
}

void MoveEntryWithinLayer(GuiState& state, int layer_idx, int from_idx, int to_idx) {
  EntryEditorPresenter(state, state).ReorderEntry(EntryAt(state, layer_idx, from_idx), to_idx);
}

bool DeleteLayerEntry(GuiState& state, int layer_idx, int entry_idx) {
  return EntryEditorPresenter(state, state).DeleteEntry(EntryAt(state, layer_idx, entry_idx));
}

int DuplicateEntryBelow(GuiState& state, int layer_idx, int entry_idx) {
  const auto copy = EntryEditorPresenter(state, state).DuplicateEntry(EntryAt(state, layer_idx, entry_idx));
  if (!copy) {
    return -1;
  }
  g_thumbnail_cache.OnLayerStructureChanged();
  if (IsEditModalOpen()) {
    const auto p = state.Locate(*copy);
    OpenEditModal({ GetActiveTabAsEditTarget(), p.layer_idx, p.entry_idx }, state);
  }
  return state.Locate(*copy).entry_idx;
}


namespace {

// Append " <In|Out>[ <sym>]" suffix shared by every filter type's summary.
std::string FilterSummarySuffix(const FilterConfig& fc) {
  std::string suffix = (fc.action == 0) ? " In" : " Out";
  std::string sym;
  if (fc.sym_p) {
    sym += "P";
  }
  if (fc.sym_b) {
    sym += "B";
  }
  if (fc.sym_d) {
    sym += "D";
  }
  if (!sym.empty()) {
    suffix += " " + sym;
  }
  return suffix;
}

}  // namespace

// Generate filter summary text from filter config.
//
// Format dispatched by FilterParamVariant alternative:
//   - Raypath:    "<raypath_text or *> <In|Out>[ <sym>]"        (e.g. "3-1-5 In PBD")
//   - EntryExit:  "EE:<entry>-><exit> <In|Out>[ <sym>]"
//
// kFilterSummaryBodyChars-character truncation on the raypath body keeps the card text inside its
// row. The number is a measurement of the card's value column, not a preference, so it moved when
// the column did: the column was 121px while an Edit button shared the row with it, and is 151px
// now that the button is gone, which is 16 body characters plus the ellipsis and the longest
// direction/symmetry suffix. That is the whole reason the truncation is worth revisiting at all —
// the button was spending a quarter of the row on making the filter less readable.
//
// Approximate on purpose, in both directions: the widest suffix (" Out PBD") overruns by about a
// pixel, and an EntryExit body can be far longer than any of this, because what actually keeps a
// value out of the icon rail is the card's clip rect. Truncation only decides where a long value
// reads as CUT rather than as running off the edge.
//
// Pinned by `SceneCommitChain.ALongRaypathIsCutToTheCardsBodyLimit` in
// test/composition-correctness/gui/test_scene_commit_chain.cpp. Other types
// emit short prefixes that fit comfortably without truncation; if they ever
// need truncation, add it per-type.
//
// Externally linked (declared in panels.hpp) so unit / GUI tests can assert
// the rendered summary string directly. Implementation depends on
// FilterSummarySuffix above (file-internal helper) — this is fine even
// though the helper sits inside an anonymous namespace closed just above:
// both live in the same TU.
std::string FilterSummary(const std::optional<FilterConfig>& f) {
  if (!f.has_value()) {
    return "None";
  }
  const auto& fc = f.value();

  std::string body;
  if (fc.IsDegenerateSingleFactor()) {
    body = std::visit(
        [](const auto& p) -> std::string {
          using T = std::decay_t<decltype(p)>;
          if constexpr (std::is_same_v<T, RaypathParams>) {
            if (p.raypath_text.empty()) {
              return "*";
            }
            if (p.raypath_text.size() > kFilterSummaryBodyChars) {
              return p.raypath_text.substr(0, kFilterSummaryBodyChars) + "...";
            }
            return p.raypath_text;
          } else if constexpr (std::is_same_v<T, EntryExitParams>) {
            // Format each end as "*" (wildcard / empty), the raw text (single
            // value), or "{a,b,...}" (multi-value list). Length suffix encodes
            // the four mode choices so the summary roundtrips with the edit
            // modal's dropdown.
            auto format_side = [](const std::string& t) -> std::string {
              if (t.empty()) {
                return "*";
              }
              if (t.find(',') == std::string::npos) {
                return t;
              }
              return std::string("{") + t + "}";
            };
            std::string body = std::string("EE:") + format_side(p.entry_text) + "-" + format_side(p.exit_text);
            switch (p.length_mode) {
              case 1:
                body += " L=" + std::to_string(p.min_len);
                break;
              case 2:
                body += " L<=" + std::to_string(p.max_len);
                break;
              case 3:
                body += " L=[" + std::to_string(p.min_len) + "," + std::to_string(p.max_len) + "]";
                break;
              case 0:
              default:
                break;
            }
            return body;
          } else {
            return "*";
          }
        },
        fc.DegenerateFactor());
  } else {
    // Non-degenerate sum-of-products (multiple OR rows and/or AND factors).
    // DegenerateFactor() would assert/UB here, so summarize without it: show the
    // first row's canonical text (truncated) + "(+N more)" when more rows exist.
    // This is the minimal non-crash display (333.3); the full multi-summand
    // editor UI is 333.4.
    std::string first = fc.param.empty() ? std::string{} : FormatSummandText(fc.param[0].factors);
    if (first.empty()) {
      first = "*";
    }
    if (first.size() > kFilterSummaryBodyChars) {
      first = first.substr(0, kFilterSummaryBodyChars) + "...";
    }
    body = first;
    if (fc.param.size() > 1) {
      body += " (+" + std::to_string(fc.param.size() - 1) + " more)";
    }
  }

  return body + FilterSummarySuffix(fc);
}

namespace {

// Card layout: height is driven by ImGuiChildFlags_AutoResizeY so font/theme
// changes adapt automatically (kThumbnailSize lives in gui_constants.hpp).
// Destructive-button palette (delete/remove) lives in gui/destructive_style.hpp
// after task-color-window-controls-polish promoted the previously file-local copy.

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
// panels.hpp.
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
  // LabelColumnGapX() (see panels.hpp for why that value and not ItemSpacing.x). It must stay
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
                     bool focus_input_now) {
  char display_buf[64];
  char slider_id[64];
  char input_id[64];
  char label_id[64];
  bool stacked = false;
  float slider_w =
      PrepareSliderLayout(label, display_buf, sizeof(display_buf), slider_id, sizeof(slider_id), input_id,
                          sizeof(input_id), label_id, sizeof(label_id), label_placement, avail_override, &stacked);

  const float old_value = *value;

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
    RenderNonlinearSlider(slider_id, value, min_val, max_val, fmt, scale);
    const bool slider_committed = ImGui::IsItemDeactivatedAfterEdit();
    const bool slider_active = ImGui::IsItemActive();
    ImGui::PopItemWidth();

    ImGui::PushItemWidth(std::min(UiPx(kInputWidth), budget));
    if (focus_input_now) {
      ImGui::SetKeyboardFocusHere(0);
    }
    ImGui::InputFloat(input_id, value, 0, 0, fmt);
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
  RenderNonlinearSlider(slider_id, value, min_val, max_val, fmt, scale);
  const bool slider_committed = ImGui::IsItemDeactivatedAfterEdit();
  const bool slider_active = ImGui::IsItemActive();
  ImGui::PopItemWidth();

  ImGui::SameLine();
  ImGui::PushItemWidth(UiPx(kInputWidth));
  if (focus_input_now) {
    ImGui::SetKeyboardFocusHere(0);  // 0 = the very next item, which is this box; never a count
  }
  ImGui::InputFloat(input_id, value, 0, 0, fmt);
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
  FormatSliderInputId(label, input_id, sizeof(input_id));
  ReloadInputTextIfActive(ImGui::GetID(input_id));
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

// ---- Shared combo-popup fix (see panels.hpp) ----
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

// ---- Axis distribution controls (shared with edit modals) ----
//
// CALLER CONTRACT: when invoked from a context where the parent window may
// become a detached OS viewport (currently: Edit Entry modal in multi-viewport
// mode), the caller must precede this call with `SetNextComboPopupTopMost()`.
// Without that, the internal `##dist` Combo's popup defaults to NSWindow
// layer=0 and gets rendered behind the modal at layer=3.
//
// IMPLEMENTATION CONTRACT: this function MUST NOT introduce a `Begin` /
// `BeginChild` call before the Combo at line 297 — doing so would consume
// the caller's queued NextWindowData (WindowClass) prematurely. If layout
// wrapping is ever required, the SetNextComboPopupTopMost call must be moved
// inside RenderAxisDist (after any wrapping Begin/BeginChild, immediately
// before the Combo).
bool RenderAxisDist(const char* label, AxisDist& axis, float mean_min, float mean_max) {
  ImGui::PushID(label);
  ImGui::TextUnformatted(label);
  std::array<components::Command, static_cast<size_t>(AxisDistType::kCount)> choices;
  const char* labels[]{ "Gauss", "Uniform", "Zigzag", "Laplacian", "Gauss (legacy)" };
  for (size_t i = 0; i < choices.size(); ++i) {
    choices[i] = { labels[i],
                   labels[i],
                   nullptr,
                   true,
                   nullptr,
                   components::Command::Role::kChoice,
                   axis.type == static_cast<AxisDistType>(i) };
  }
  bool changed = false;
  components::CommandLayout layout;
  layout.wrap_width = ImGui::GetContentRegionAvail().x / CurrentUiScale();
  if (auto type = components::DrawCommands("axis_distribution", { choices.data(), choices.size() }, layout)) {
    const auto choice = std::find_if(choices.begin(), choices.end(), [&](const auto& c) { return *type == c.key; });
    axis.type = static_cast<AxisDistType>(std::distance(choices.begin(), choice));
    axis.std = std::min(axis.std, AxisSpreadMax(axis.type));
    changed = true;
  }
  if (auto value = components::DrawDomainScalar("mean", { "Mean", mean_min, mean_max, "%.1f" }, axis.mean)) {
    axis.mean = *value;
    changed = true;
  }
  if (auto value = components::DrawDomainScalar(
          "spread", { AxisDistSpreadLabel(axis.type), 0, AxisSpreadMax(axis.type), "%.3g", SliderScale::kSqrt },
          axis.std)) {
    axis.std = *value;
    changed = true;
  }
  ImGui::PopID();
  return changed;
}


void ShapeTableParamLabel(const char* label) {
  const char* hash_pos = strstr(label, "##");
  if (hash_pos) {
    ImGui::TextUnformatted(label, hash_pos);
  } else {
    ImGui::TextUnformatted(label);
  }
}


// ---- Sync column: shape-scalar sync groups (the Sync cell of a shape-table row) ----
namespace {

// The row names the popup's membership lists print are kShapeScalarLabels (shape_scalar_domain.hpp),
// indexed by LUMICE_SHAPE_SCALAR_* — see the SLOT-ORDER TRAP note there.

// Group colors are DERIVED from the group number, never stored (D7): a stored color would have to
// round-trip through JSON, the C API and the .lmc format for a purely cosmetic property. Low
// saturation so a filled cell stays readable behind the group number and does not fight the table's
// own row striping. Groups beyond the table length wrap — a 7th group reusing group 1's color is a
// cosmetic collision, not an error state, and the number in the swatch remains unambiguous (this is
// also why the number is drawn at all: color alone is not accessible).
const ImVec4 kSyncGroupPalette[] = {
  ImVec4(0.36f, 0.55f, 0.75f, 1.00f),  // blue
  ImVec4(0.75f, 0.55f, 0.36f, 1.00f),  // amber
  ImVec4(0.45f, 0.68f, 0.48f, 1.00f),  // green
  ImVec4(0.70f, 0.48f, 0.66f, 1.00f),  // orchid
  ImVec4(0.42f, 0.66f, 0.70f, 1.00f),  // teal
  ImVec4(0.76f, 0.52f, 0.48f, 1.00f),  // terracotta
};
constexpr int kSyncGroupPaletteCount = static_cast<int>(sizeof(kSyncGroupPalette) / sizeof(kSyncGroupPalette[0]));

// Swatch fill for a non-zero group. Group 0 (independent) has no color — it renders as an outline.
ImVec4 SyncGroupColor(int group) {
  return kSyncGroupPalette[(group - 1) % kSyncGroupPaletteCount];
}

// Comma-separated names of `group`'s members as the current type draws them, empty if the group has
// none. Scoped by IsShapeScalarVisible, so a row that is drawn but carries no Sync control (a prism
// Height in a hand-authored group) IS listed: the popup item is a description of the group the user
// is about to join, and omitting a member whose value the group carries would understate what
// joining costs. A member belonging to the other crystal type stays absent — it is not drawn at all,
// and core does not count it either (CanonicalizeSyncGroups zeroes those slots).
std::string SyncGroupMemberList(const CrystalConfig& cr, int group) {
  std::string members;
  for (int s = 0; s < LUMICE_SHAPE_SCALAR_COUNT; ++s) {
    if (!IsShapeScalarVisible(cr.type, s) || ShapeScalarAt(cr, s).sync_group != group) {
      continue;
    }
    if (!members.empty()) {
      members += ", ";
    }
    members += kShapeScalarLabels[s];
  }
  return members;
}

// Draw the group swatch: filled + numbered for a group, hollow outline for independent. Purely
// visual — the click is owned by the caller's Button, which this paints over.
void DrawSyncSwatch(const ImVec2& p_min, float side, int group) {
  ImDrawList* draw_list = ImGui::GetWindowDrawList();
  if (group == 0) {
    // Independent: a hollow outline. Distinct at a glance from any filled group cell, and it still
    // reads as a clickable target rather than an empty cell.
    draw_list->AddRect(p_min, ImVec2(p_min.x + side, p_min.y + side), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                       UiPx(2.0f));
    return;
  }
  // Number centered in the swatch, in whichever of black/white contrasts with the fill. Derived
  // from the fill's luminance rather than fixed, so a later palette edit cannot silently produce
  // an unreadable cell.
  const ImVec4 fill = SyncGroupColor(group);
  const float luma = 0.299f * fill.x + 0.587f * fill.y + 0.114f * fill.z;
  const ImU32 text_col = luma > 0.55f ? IM_COL32(0, 0, 0, 255) : IM_COL32(255, 255, 255, 255);
  char num[16];
  snprintf(num, sizeof(num), "%d", group);
  const ImVec2 text_size = ImGui::CalcTextSize(num);
  draw_list->AddText(ImVec2(p_min.x + (side - text_size.x) * 0.5f, p_min.y + (side - text_size.y) * 0.5f), text_col,
                     num);
}

// Body of the group picker popup (caller owns Begin/EndPopup). Returns true if the row's group
// changed. Item ids are anchored with "###" so they stay put as membership text changes.
bool RenderSyncPopupItems(CrystalConfig& cr, int slot) {
  ShapeDist& dist = ShapeScalarAt(cr, slot);
  bool changed = false;

  // "None" first: leaving a group is selecting None, because a group is an equivalence relation
  // and not an object — there is nothing to delete, and the last member leaving is what makes a
  // group disappear (D7). Leaving does NOT restore the pre-join value: no shadow copy is kept,
  // and the modal's Cancel is the undo path.
  if (ImGui::Selectable("None###sync_none") && dist.sync_group != 0) {
    dist.sync_group = 0;
    changed = true;
  }

  // Existing groups, with their membership spelled out: the decision the user is making is "join
  // the group that has Face 3 and Face 5 in it", not "join group 1".
  bool listed_any = false;
  const int group_upper_bound = NextUnusedSyncGroup(cr);  // exclusive: one past the largest id in use
  for (int group = 1; group < group_upper_bound; ++group) {
    const std::string members = SyncGroupMemberList(cr, group);
    if (members.empty()) {
      continue;
    }
    listed_any = true;
    // "###sync_group_N" anchors the id to the group number alone: the visible part carries the
    // membership list, which changes as rows join and leave, and an id derived from it would change
    // with it.
    char item[192];
    snprintf(item, sizeof(item), "%d  (%s)###sync_group_%d", group, members.c_str(), group);
    // Re-selecting the row's current group is a no-op, not a re-snapshot: the row IS the value the
    // group would hand it back, and treating it as a join would be a needless self-overwrite.
    if (ImGui::Selectable(item) && dist.sync_group != group) {
      JoinSyncGroup(cr, slot, group);
      changed = true;
    }
  }
  if (listed_any) {
    ImGui::Separator();
  }

  // An explicit item rather than a side effect of clicking through the swatch: "make a new group"
  // is a distinct intent from "pick an existing one" (D7 settled the popup as the single path).
  if (ImGui::Selectable("+  New group###sync_new")) {
    JoinSyncGroup(cr, slot, NextUnusedSyncGroup(cr));
    changed = true;
  }
  return changed;
}

// Sync cell: a group-colored square button that opens the group picker. Returns true if the row's
// group (and hence, via the snapshot, possibly its value) changed.
//
// The button's visible label is EMPTY and its id is "##sync_<label>" — the group number is drawn
// on top by hand rather than being part of the label. That is not decoration: ImGui hashes the
// whole id string (only "###" restarts the hash — imgui.cpp ImHashStr), so a number in the label
// would make the widget's id change every time the user regrouped, and every test path addressing
// it would drift out from under them. Same reason the swatch is a Button and not a ColorButton:
// Button registers with the test engine, so the cell is reachable by a real click.
bool RenderSyncCell(const char* label, CrystalConfig& cr, int slot) {
  const int group = ShapeScalarAt(cr, slot).sync_group;

  char btn_id[96];
  snprintf(btn_id, sizeof(btn_id), "##sync_%s", label);

  // Square, exactly one frame tall: the swatch must not be what sets the row height, or the modal's
  // fixed-height content pane (edit_modals.cpp kModalContentHeight, budgeted in rows) would need a
  // scrollbar once Face Distance is expanded.
  const float side = ImGui::GetFrameHeight();
  const ImVec2 p_min = ImGui::GetCursorScreenPos();

  const ImVec4 fill = group != 0 ? SyncGroupColor(group) : ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Button, fill);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(fill.x, fill.y, fill.z, group != 0 ? 0.80f : 0.25f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(fill.x, fill.y, fill.z, group != 0 ? 0.60f : 0.40f));
  const bool clicked = ImGui::Button(btn_id, ImVec2(side, side));
  ImGui::PopStyleColor(3);
  DrawSyncSwatch(p_min, side, group);

  char popup_id[96];
  snprintf(popup_id, sizeof(popup_id), "##sync_popup_%s", label);
  if (clicked) {
    ImGui::OpenPopup(popup_id);
  }
  // Same detached-modal contract as the wedge preset dropdown (see SetNextComboPopupTopMost and
  // the wedge arming in SliderWithPresetEdit): this popup's width grows with the membership text
  // and its height with the group count, so once the editor is detached into its own OS viewport
  // a popup opened near an edge can outgrow that viewport — Begin then late-creates the popup's
  // own OS viewport without TopMost, and it lands behind the editor's TopMost window. Queued here,
  // between OpenPopup and BeginPopup: both of BeginPopup's early-out paths clear NextWindowData,
  // so the class is consumed or dropped within this statement pair and cannot leak into an
  // unrelated window on frames where the popup stays closed.
  SetNextComboPopupTopMost();
  bool changed = false;
  if (ImGui::BeginPopup(popup_id)) {
    changed = RenderSyncPopupItems(cr, slot);
    ImGui::EndPopup();
  }
  return changed;
}

}  // namespace

bool RenderShapeDistTableRow(const char* label, EntryEditorPresenter& presenter, int slot, TableFocusRing& ring) {
  CrystalConfig cr = *presenter.ActiveCrystal();                 // frame-local proposal, never a retained mirror
  const ShapeScalarDomain& domain = ShapeScalarDomainFor(slot);  // single domain authority
  const float center_min = domain.min_value;
  const float center_max = domain.max_value;
  const char* center_fmt = domain.fmt;
  const SliderScale center_scale = domain.scale;
  ShapeDist& dist = ShapeScalarAt(cr, slot);  // single mapping authority (gui_state.hpp)
  bool changed = false;
  // No PushID wrapper: the center slider keeps its original `label`-derived id (so existing
  // ItemInputValue paths — e.g. "##Height##modal_cr_input" — stay valid), and each extra widget
  // gets a `label`-suffixed unique id so multiple rows do not collide and GUI tests can target each.
  ImGui::TableNextRow();

  // The two sides of the Sync widget, kept as separate variables on purpose (see the predicates'
  // comments): `syncable` is the CREATION affordance and gates the Sync cell alone; `visible` is the
  // MIRROR scope core's rules are evaluated over, and gates the Param-name tint below.
  const bool syncable = IsShapeScalarSyncable(cr.type, slot);
  const bool visible = IsShapeScalarVisible(cr.type, slot);

  // Col 0 — Parameter name. A grouped row also gets its name cell tinted in the group's color (at
  // low alpha, so the text stays readable): together with the filled Sync swatch this makes group
  // membership pre-attentive — the eye finds the rows that move together without reading numbers.
  // CellBg draws above the table's RowBg striping, so the two do not fight.
  //
  // Tinting on `visible`, not `syncable`, is what keeps that promise complete: a row with no Sync
  // control can still be a group member (hand-authored), and PropagateToSyncGroup does move its
  // value with the group. Tinting on the narrower predicate would leave that one row changing with
  // nothing on screen to attribute it to — the tint IS the visible cause. The cell has no swatch, so
  // it still reads as "in this group, but not editable from here".
  //
  // `visible` is true at every present call site (edit_modals.cpp only emits a row inside the type
  // branch that draws it), so the guard is currently a tautology. It is spelled out anyway: this is
  // the mirror scope, naming it keeps the two sides of the widget symmetrical at the point of use,
  // and a caller that ever emits rows unconditionally does not silently start tinting dormant groups.
  ImGui::TableNextColumn();
  if (visible && dist.sync_group != 0) {
    const ImVec4 tint = SyncGroupColor(dist.sync_group);
    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.28f)));
  }
  ShapeTableParamLabel(label);

  // Col 1 — center value: slider + input, filling the (stretch) Value column. trailing_label=false
  // because the name already occupies Col 0.
  ImGui::TableNextColumn();
  // The box's id is computed here, in the same ID scope SliderWithInput submits it in, by the one
  // rule that names it (FormatSliderInputId) — the same derivation ReloadSliderInputIfActive makes.
  // NoTabStop over the pair takes the slider AND the box out of ImGui's own row-by-row Tab walk;
  // the ring's SetKeyboardFocusHere still lands on the box (see gui/table_focus_ring.hpp).
  char value_input_id[64];
  FormatSliderInputId(label, value_input_id, sizeof(value_input_id));
  ImGui::PushID(label);
  const std::string domain_input = std::string("##") + label + "###scalar_input";
  const bool focus_value = ring.Register(RingColumn::kValue, ImGui::GetID(domain_input.c_str()));
  ImGui::PopID();
  ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
  components::ScalarSpec center_spec{ label, center_min, center_max, center_fmt, center_scale };
  center_spec.layout.label = LabelPlacement::kNone;
  center_spec.focus_input_now = focus_value;
  if (auto value = components::DrawDomainScalar(label, center_spec, dist.center)) {
    dist.center = *value;
    changed = true;
  }
  ImGui::PopItemFlag();

  // Col 2 — sync group swatch + picker popup. Ahead of Rand/Spread because sync is not a property of
  // randomization: it constrains the row's final value and is equally usable with Rand off. Left
  // BLANK for a non-syncable scalar, the same way the wedge rows leave their inapplicable columns
  // blank (edit_modals.cpp RenderWedgeTableRow) — the column is still advanced so the grid stays a
  // rectangle.
  ImGui::TableNextColumn();
  const bool group_changed = syncable && RenderSyncCell(label, cr, slot);

  // Col 3 — Randomize checkbox. The GUI is uniform-only, so enabling sets type=Uniform; NO_RANDOM is
  // expressed via this checkbox being off. Text-less (the header names the column); the ## suffix
  // embeds `label` so the id is unique.
  ImGui::TableNextColumn();
  char ck_id[96];
  snprintf(ck_id, sizeof(ck_id), "##rnd_%s", label);
  bool randomize = dist.type != ShapeDistType::kNoRandom;
  if (Checkbox(ck_id, &randomize)) {
    if (randomize) {
      dist.type = ShapeDistType::kUniform;                          // GUI edits uniform only
      dist.spread = kShapeDistDefaultSpreadFraction * dist.center;  // default spread heuristic
    } else {
      dist.type = ShapeDistType::kNoRandom;
      dist.spread = 0.0f;  // spread is meaningless for NO_RANDOM; zero it so operator==/round-trip stay clean
    }
    changed = true;
  }

  // Col 4 — spread input. Rendered even when not randomized, but wrapped in BeginDisabled so it greys
  // out ("available to enable") and cannot be interacted with while dist is NO_RANDOM (spread==0),
  // preserving the disabled-state semantics. A plain number input (not a slider — saves horizontal
  // space in the narrow vertical layout). Same units as center; clamped to [0, center_max].
  ImGui::BeginDisabled(!randomize);
  ImGui::TableNextColumn();
  char sp_id[96];
  snprintf(sp_id, sizeof(sp_id), "##spread_%s", label);
  // A member of the Tab ring only while enabled: a disabled box cannot take the keyboard, and a
  // ring that named it would stall there. Not registered = not in the ring this frame, and the
  // disabled box keeps ImGui's own "not focusable" handling, with no flag of ours on it.
  ImGui::PushID(sp_id);
  const bool focus_spread = randomize && ring.Register(RingColumn::kSpread, ImGui::GetID("###scalar_input"));
  ImGui::PopID();
  if (randomize) {
    ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
  }
  if (focus_spread) {
    ImGui::SetKeyboardFocusHere(0);
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  components::ScalarSpec spread_spec{ "", 0, center_max, center_fmt };
  spread_spec.layout.label = LabelPlacement::kNone;
  spread_spec.input_only = true;
  if (auto value = components::DrawDomainScalar(sp_id, spread_spec, dist.spread)) {
    dist.spread = *value;
    changed = true;
  }
  if (randomize) {
    ImGui::PopItemFlag();
  }

  ImGui::EndDisabled();

  // A value edit on a row that is in a group writes through to the whole group. Evaluated after ALL
  // the cells, hence after the Sync cell, so an edit made in the same frame the row joined a group
  // propagates the joined value rather than the discarded one — the reason this lives at the end of
  // the function rather than next to the Value column, and the reason moving the Sync cell earlier in
  // the column order does not disturb it. Joining itself does not go through here: that path
  // snapshots FROM the leader (JoinSyncGroup), it does not push TO the group.
  changed |= group_changed;
  if (changed) {
    presenter.SetShapeScalar(slot, ShapeScalarAt(cr, slot));
  }

  // Make kShapeTableColumnCount load-bearing at the consumption site, not just a comment: assert the
  // row consumed exactly that many columns. Bumping the constant + adding a TableSetupColumn without
  // updating this helper then trips here instead of silently misaligning the grid (the drift mode the
  // constant exists to stop; ImGui does not assert on a column-count mismatch on its own).
  IM_ASSERT(ImGui::TableGetColumnIndex() + 1 == kShapeTableColumnCount &&
            "RenderShapeDistTableRow must advance exactly kShapeTableColumnCount columns");
  return changed;
}


// ---- Selection and edit accessors ----

const EditRequest& GetEditRequest() {
  return g_edit_request;
}

void ResetEditRequest() {
  g_edit_request = EditRequest{};
}

void ResetPendingDeleteState() {
  g_edit_request = EditRequest{};
  g_card_views.clear();
  g_card_relations = {};
}


// ========== Entry Card ==========


CrystalCard DescribeCrystalCard(const GuiState& state, const EntryCard& entry) {
  const auto& crystal = state.crystals[entry.crystal_id];
  char weight[48];
  std::snprintf(weight, sizeof(weight), "Weight %.1f%s", entry.proportion, entry.enabled ? "" : " / Excluded");
  std::optional<FilterConfig> filter;
  if (entry.filter_id) {
    filter = state.filters[*entry.filter_id];
  }
  CrystalCard result{ entry.id, FormatCrystalIdentity(state, entry.crystal_id),
                      std::string(AxisPresetLabel(crystal.axis_preset)) + " / " + weight, FilterSummary(filter),
                      entry.enabled };
  std::map<std::pair<int, int>, int> groups;
  for (const auto& layer : state.layers) {
    for (const auto& sibling : layer.entries) {
      ++groups[{ sibling.crystal_id, sibling.filter_id.value_or(-1) }];
    }
  }
  int group_count = 0;
  for (const auto& group : groups) {
    if (group.second < 2) {
      continue;
    }
    ++group_count;
    if (group.first == std::make_pair(entry.crystal_id, entry.filter_id.value_or(-1))) {
      result.link_group = group_count;
    }
  }
  result.number_link_group = group_count >= 2;
  if (result.link_group) {
    result.link_tooltip = "Shared with:";
    for (size_t ly = 0; ly < state.layers.size(); ++ly) {
      for (size_t en = 0; en < state.layers[ly].entries.size(); ++en) {
        const auto& sibling = state.layers[ly].entries[en];
        if (sibling.id != entry.id && sibling.crystal_id == entry.crystal_id && sibling.filter_id == entry.filter_id) {
          result.link_tooltip += "\nLayer " + std::to_string(ly + 1) + " / Entry " + std::to_string(en + 1);
        }
      }
    }
  }
  return result;
}
void ConfigureCrystalCardRelations(const GuiState& state, components::CardListSpec& spec) {
  spec.relations = &g_card_relations;
  spec.selected = state.active_entry ? std::optional<uint64_t>{ state.active_entry->value } : std::nullopt;
  spec.editing = IsEditModalOpen();
  if (state.active_entry) {
    if (const auto* entry = state.Find(*state.active_entry)) {
      spec.selected_link_group = DescribeCrystalCard(state, *entry).link_group;
    }
  }
}
void DrawCrystalCardThumbnail(const GuiState& state, const components::Card& card, components::CanvasRect rect) {
  const auto* entry = state.Find(EntryId{ card.id });
  if (!entry) {
    return;
  }
  auto* ink = ImGui::GetWindowDrawList();
  const auto texture = g_thumbnail_cache.GetTexture(entry->crystal_id);
  const float side = std::min(rect.max.x - rect.min.x, rect.max.y - rect.min.y);
  const ImVec2 end(rect.min.x + side, rect.min.y + side);
  const float alpha = entry->enabled ? 1 : kExcludedThumbAlpha;
  if (texture) {
    ink->AddImage(static_cast<ImTextureID>(texture), rect.min, end, { 0, 1 }, { 1, 0 },
                  ImGui::GetColorU32(IM_COL32_WHITE, alpha));
  } else {
    ink->AddRectFilled(rect.min, end, ImGui::GetColorU32(ImGuiCol_FrameBg, alpha));
  }
}
void RenderEntryCards(GuiState& state, int layer_idx) {
  auto presenter = EntryEditorPresenter(state, state);
  const auto layer_id = state.layers[layer_idx].id;
  std::vector<CrystalCard> models;
  std::vector<std::array<components::Command, 4>> actions;
  for (const auto& entry : state.layers[layer_idx].entries) {
    models.push_back(DescribeCrystalCard(state, entry));
    actions.push_back(
        { components::Command{ "toggle", entry.enabled ? "Participates" : "Excluded",
                               entry.enabled ? ICON_FA_TOGGLE_ON : ICON_FA_TOGGLE_OFF },
          components::Command{ "link", "Link to...", ICON_FA_LINK },
          components::Command{ "duplicate", "Duplicate", ICON_FA_COPY },
          components::Command{ "delete", "Delete", ICON_FA_XMARK, state.layers[layer_idx].entries.size() > 1,
                               "A layer must keep at least one crystal." } });
    actions.back()[3].tone = components::CommandLayout::Tone::kStop;
  }
  std::vector<components::Card> cards;
  for (size_t i = 0; i < models.size(); ++i) {
    cards.push_back(models[i].Record({ actions[i].data(), actions[i].size() }));
    actions[i][1].notice =
        models[i].link_group ? models[i].link_tooltip.c_str() : "Link to another entry's crystal and filter.";
  }
  components::CardListSpec spec;
  spec.mode = components::CardMode::kReorderable;
  spec.select_on_press = state.pick_link_source.has_value();
  if (state.pick_link_source) {
    for (auto& card : cards) {
      const auto position = state.Locate(EntryId{ card.id });
      card.selectable =
          PickLinkRowStateFor(state, position.layer_idx, position.entry_idx) == PickLinkRowState::kValidTarget;
    }
  }
  spec.height = 108;
  spec.thumbnail_width = 96;
  spec.vertical_actions = true;
  spec.child_cards = true;
  ConfigureCrystalCardRelations(state, spec);
  spec.creation_sequence = state.created_entry_seq;
  spec.created_id =
      state.last_created_entry ? std::optional<uint64_t>{ state.last_created_entry->value } : std::nullopt;
  spec.thumbnail = [&](const components::Card& card, components::CanvasRect rect) {
    DrawCrystalCardThumbnail(state, card, rect);
  };
  spec.body = [&](const components::Card& card, components::CanvasRect rect) {
    const auto* entry = state.Find(EntryId{ card.id });
    const auto& crystal = state.crystals[entry->crystal_id];
    const char* labels[]{ "Crystal", "Axis", "Filter" };
    const auto model = DescribeCrystalCard(state, *entry);
    const char* values[]{ model.title.c_str(), AxisPresetLabel(crystal.axis_preset), model.badges.c_str() };
    const float row = (rect.max.y - rect.min.y) / 3;
    for (int i = 0; i < 3; ++i) {
      const float y = rect.min.y + row * i + (row - ImGui::GetTextLineHeight()) * .5f;
      ImGui::SetCursorScreenPos({ rect.min.x, y });
      ImGui::TextDisabled("%s", labels[i]);
      ImGui::SetCursorScreenPos({ rect.min.x + UiPx(kLabelColWidth) + LabelColumnGapX(), y });
      ImGui::TextUnformatted(values[i]);
      if (i == 1 && AxisLabelOutOfDomain(crystal.axis_preset, crystal.zenith, crystal.azimuth, crystal.roll)) {
        ImGui::SameLine(0, UiPx(4));
        ImGui::TextUnformatted(ICON_FA_TRIANGLE_EXCLAMATION);
        components::ItemTooltip(FormatAxisLabelMismatchTooltip(crystal.axis_preset, crystal.zenith, crystal.azimuth,
                                                               crystal.roll,
                                                               DescribeAxisPresetDomain(crystal.axis_preset))
                                    .c_str());
      }
      if (i == 2 && entry->filter_id) {
        const auto& filter = state.filters[*entry->filter_id];
        std::string sop;
        for (const auto& summand : filter.param) {
          if (!sop.empty()) {
            sop += " OR ";
          }
          sop += FormatSummandText(summand.factors);
        }
        components::ItemTooltip(sop.c_str());
      }
    }
  };
  spec.footer_height = ImGui::GetFrameHeight() / CurrentUiScale();
  spec.footer = [&](const components::Card& card) {
    auto* entry = state.Find(EntryId{ card.id });
    components::ScalarSpec weight{
      "Weight", 0, 100, "%.1f", SliderScale::kLinear, entry->enabled, kWeightInertTooltip
    };
    weight.layout.label = LabelPlacement::kLeading;
    if (auto value = components::DrawDomainScalar("weight", weight, entry->proportion)) {
      presenter.SetProportion(entry->id, *value);
      if (!state.pick_link_source) {
        presenter.Select(entry->id);
      }
    }
  };
  const auto edit =
      components::DrawCardList("crystal_cards", { cards.data(), cards.size() }, spec, g_card_views[layer_id.value]);
  if (edit.selected) {
    const auto id = EntryId{ *edit.selected };
    const auto p = state.Locate(id);
    if (state.pick_link_source) {
      CompletePickLinkAtRow(state, p.layer_idx, p.entry_idx);
    } else {
      presenter.Select(id);
      g_edit_request = { EditTarget::kCard, p.layer_idx, p.entry_idx };
    }
  }
  if (edit.toggle) {
    const auto id = EntryId{ edit.toggle->id };
    presenter.SetEnabled(id, edit.toggle->enabled);
    if (!state.pick_link_source) {
      presenter.Select(id);
    }
  }
  if (edit.reorder) {
    presenter.ReorderEntry(EntryId{ edit.reorder->from_id }, state.Locate(EntryId{ edit.reorder->to_id }).entry_idx);
  }
  if (edit.action) {
    const auto id = EntryId{ edit.action->id };
    const auto p = state.Locate(id);
    if (edit.action->command == "link") {
      StartLinkPickMode(state, p.layer_idx, p.entry_idx);
    }
    if (edit.action->command == "duplicate") {
      DuplicateEntryBelow(state, p.layer_idx, p.entry_idx);
    }
    if (edit.action->command == "delete" && presenter.DeleteEntry(id)) {
      g_thumbnail_cache.OnLayerStructureChanged();
    }
  }
}

// ========== Layer ==========

void RenderLayer(GuiState& state, int layer_idx) {
  auto& layer = state.layers[layer_idx];

  ImGui::PushID(layer_idx);

  char header_label[32];
  snprintf(header_label, sizeof(header_label), "Layer %d", layer_idx + 1);

  bool header_open =
      ImGui::CollapsingHeader(header_label, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowItemOverlap);

  // Right-aligned delete button on the header row. Only enabled when more than
  // one layer exists (the scattering model requires at least one layer).
  char layer_del_id[32];
  snprintf(layer_del_id, sizeof(layer_del_id), ICON_FA_XMARK "##layer_%d", layer_idx);
  bool can_delete_layer = state.layers.size() > 1;
  float layer_del_w = ImGui::CalcTextSize(ICON_FA_XMARK).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  ImGui::SameLine(ImGui::GetContentRegionMax().x - layer_del_w);
  if (can_delete_layer) {
    PushDestructiveStyle();
  } else {
    ImGui::BeginDisabled();
  }
  bool layer_delete_clicked = ImGui::SmallButton(layer_del_id);
  if (can_delete_layer) {
    PopDestructiveStyle();
  } else {
    ImGui::EndDisabled();
  }
  if (layer_delete_clicked && can_delete_layer) {
    g_card_views.erase(layer.id.value);
    state.layers.erase(state.layers.begin() + layer_idx);
    NotifyLayerDeleted(state, layer_idx);
    g_thumbnail_cache.OnLayerStructureChanged();
    ImGui::PopID();
    return;  // Skip rendering the rest; layer has been erased.
  }

  if (header_open) {
    // Multi-scatter probability slider — four states covering both footguns:
    //   (a) last layer & prob≈0  → slider disabled (locked at correct 0)
    //   (b) last layer & prob>0  → slider enabled + warning icon (came from a
    //       hand-written config; we don't silently rewrite the file value, so
    //       let the user drag it back to 0)
    //   (c) non-last layer & prob≈0 → slider enabled + warning icon (the next
    //       layer will receive no rays — footgun #2)
    //   (d) otherwise → plain slider
    // Zero-detection uses IsProbZero (epsilon) rather than == 0.0f — slider
    // drags can produce sub-step floats that would sneak past a strict check.
    char prob_id[32];
    snprintf(prob_id, sizeof(prob_id), "Prob.##layer_%d", layer_idx);
    bool is_last_layer = layer_idx == static_cast<int>(state.layers.size()) - 1;
    bool prob_is_zero = IsProbZero(layer.probability);
    bool disable_slider = is_last_layer && prob_is_zero;
    ImGui::BeginDisabled(disable_slider);
    ImGui::BeginGroup();
    SliderWithInput(prob_id, &layer.probability, 0.0f, 1.0f, "%.2f");
    ImGui::EndGroup();
    ImGui::EndDisabled();
    const char* prob_tip = nullptr;
    if (disable_slider) {
      prob_tip = "Last layer: all filter-pass rays are effective output; prob does not apply.";
    } else if (is_last_layer && !prob_is_zero) {
      prob_tip =
          "Last layer has prob > 0: that fraction of rays will be discarded (no next layer to receive them). Set to 0.";
    } else if (!is_last_layer && prob_is_zero) {
      prob_tip = "prob = 0 means no rays reach the next scattering layer (it will be effectively dead).";
    } else {
      prob_tip = "Fraction of rays continuing to the next layer.";
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip("%s", prob_tip);
    }
    bool show_warning_icon = (is_last_layer && !prob_is_zero) || (!is_last_layer && prob_is_zero);
    if (show_warning_icon) {
      ImGui::SameLine();
      ImGui::TextColored(WarningTextColor(), ICON_FA_CIRCLE_EXCLAMATION);
      if (ImGui::IsItemHovered()) {
        SetWrappedTooltip("%s", prob_tip);
      }
    }

    // No crystal in this layer contributes anything to the next run — whether the user excluded
    // them all, dropped every Weight to zero, or did some of each. The three are one state to the
    // engine (BuildScene emits `enabled ? proportion : 0`), so they get one notice; the text names
    // both controls because the user cannot tell from the message alone which one they are holding.
    // Non-blocking on purpose — it is a legitimate transient state while the user edits cards
    // one at a time, and the engine already handles it (PartitionCrystalRayNum returns an
    // all-zero allocation for a zero total; see its AllZeroProportions unit test), so there is
    // nothing to guard against, only something to point out.
    if (LayerProducesNoRays(layer)) {
      // Its own line rather than SameLine on the prob row: that row may already be showing a
      // CIRCLE_EXCLAMATION for the prob footguns, and two identical glyphs side by side saying
      // different things is worse than no icon at all.
      ImGui::TextColored(WarningTextColor(), ICON_FA_CIRCLE_EXCLAMATION
                         " Every crystal is excluded or has Weight 0 — layer produces no rays");
    }

    RenderEntryCards(state, layer_idx);

    // Add entry button. Bind the new entry to a fresh pool slot so it is
    // independent by default — using EntryCard's default (crystal_id = 0)
    // would silently link the new entry to whichever entry already references
    // slot 0, making +Crystal look like "implicit Link to entry 0".
    ImGui::Spacing();
    char add_id[32];
    snprintf(add_id, sizeof(add_id), "+ Crystal##layer_%d", layer_idx);
    if (ImGui::SmallButton(add_id)) {
      EntryEditorPresenter(state, state).AddEntry(layer.id);
      g_thumbnail_cache.OnLayerStructureChanged();
    }
  }

  ImGui::PopID();
}


// ========== Scattering Section (layer management) ==========

void RenderScatteringSection(GuiState& state) {
  state.EnsureEntityIds();
  for (int i = 0; i < static_cast<int>(state.layers.size()); i++) {
    RenderLayer(state, i);
    ImGui::Spacing();
  }
}

void AddScatteringLayer(GuiState& state) {
  // Bind the new layer's seed entry to a fresh pool slot — see the "+ Crystal"
  // handler for the same rationale (avoid implicit link to slot 0).
  Layer new_layer;
  // Footgun #2 guard: the layer that WAS the last layer is about to become
  // an intermediate layer. If its prob is (near-)zero, no rays will reach the
  // new layer — the newly added layer would be silently dead. Promote to a
  // sensible continuation default so the user sees rays in the new layer by
  // default. This is a user-initiated state transition (not a load), so it
  // is not covered by the "don't silently rewrite loaded values" rule.
  // Zero-detection MUST use IsProbZero — a raw == 0.0f would let a
  // slider-dragged 1e-7 sneak past this promotion.
  if (!state.layers.empty() && IsProbZero(state.layers.back().probability)) {
    state.layers.back().probability = kDefaultContinuationProb;
  }
  state.layers.push_back(std::move(new_layer));
  state.EnsureEntityIds();
  EntryEditorPresenter(state, state).AddEntry(state.layers.back().id);
  g_thumbnail_cache.OnLayerStructureChanged();
}

void ProcessEditRequest(GuiState& state) {
  if (GetEditRequest().target == EditTarget::kNone) {
    return;
  }
  const EditRequest& req = GetEditRequest();
  if (req.target == EditTarget::kCard) {
    const EditModalTarget modal_tgt = GetEditModalTarget();
    if (!IsEditModalOpen() || modal_tgt.layer_idx != req.layer_idx || modal_tgt.entry_idx != req.entry_idx) {
      EditRequest resolved = req;
      resolved.target = IsEditModalOpen() ? GetActiveTabAsEditTarget() : EditTarget::kCrystal;
      OpenEditModal(resolved, state);
    }
  } else {
    OpenEditModal(req, state);
  }
  ResetEditRequest();
}

void RequestEntryCardEdit(int layer_idx, int entry_idx) {
  g_edit_request = { EditTarget::kCard, layer_idx, entry_idx };
}

PickLinkRowState PickLinkRowStateFor(const GuiState& state, int layer_idx, int entry_idx) {
  if (!state.pick_link_source.has_value()) {
    // No pick armed: every row is a plain editor-opening target; the state's only consumer
    // checks it under an armed pick, and kValidTarget is the answer that keeps that call site
    // branch-free.
    return PickLinkRowState::kValidTarget;
  }
  const auto src_ref = state.Locate(*state.pick_link_source);
  if (src_ref.layer_idx == layer_idx && src_ref.entry_idx == entry_idx) {
    return PickLinkRowState::kDisabledSelfOrShared;  // can't link to self
  }
  if (src_ref.layer_idx >= 0 && src_ref.layer_idx < static_cast<int>(state.layers.size()) && src_ref.entry_idx >= 0 &&
      src_ref.entry_idx < static_cast<int>(state.layers[src_ref.layer_idx].entries.size())) {
    const auto& src_entry = state.layers[src_ref.layer_idx].entries[src_ref.entry_idx];
    const auto& entry = state.layers[layer_idx].entries[entry_idx];
    if (entry.crystal_id == src_entry.crystal_id && entry.filter_id == src_entry.filter_id) {
      return PickLinkRowState::kDisabledSelfOrShared;  // already shared
    }
  }
  return PickLinkRowState::kValidTarget;
}

void CancelPickLinkOnEscape(GuiState& state) {
  if (state.pick_link_source && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    state.pick_link_source.reset();
  }
}

bool CompletePickLinkAtRow(GuiState& state, int layer_idx, int entry_idx) {
  if (PickLinkRowStateFor(state, layer_idx, entry_idx) != PickLinkRowState::kValidTarget) {
    return false;
  }
  // "Link A to B" semantics: A (the entry whose modal opened the picker — pick_link_source)
  // adopts B's (the clicked row/card's) crystal/filter ids. So the *clicked* entry is the source
  // (model) and pick_link_source is the target (modified).
  const auto pick_source_ref = *state.pick_link_source;
  const bool changed = ApplyPickLink(state, state.layers[layer_idx].entries[entry_idx].id, pick_source_ref);
  state.pick_link_source.reset();
  // Effects derived centrally by ReconcileGuiEffects (see the cards' completion site for the
  // soft/hard split).
  return changed;
}

void ReopenEditorOnPickCompletion(GuiState& state, const std::optional<EntryId>& pick_source_at_entry) {
  if (!pick_source_at_entry.has_value() || state.pick_link_source.has_value()) {
    return;  // nothing was armed, or the pick is still waiting for its target
  }
  const auto src = state.Locate(*pick_source_at_entry);
  if (src.layer_idx < 0 || src.layer_idx >= static_cast<int>(state.layers.size())) {
    return;
  }
  const auto& entries = state.layers[src.layer_idx].entries;
  if (src.entry_idx < 0 || src.entry_idx >= static_cast<int>(entries.size())) {
    return;
  }
  // A different linked crystal starts at the representative observation.
  ResetCrystalViewToRepresentative();
  EditRequest reopen;
  reopen.target = EditTarget::kCrystal;
  reopen.layer_idx = src.layer_idx;
  reopen.entry_idx = src.entry_idx;
  OpenEditModal(reopen, state);
}


// ========== Scene Controls (Render right panel's Scene group; the Analyze left column composes
// the two segments itself, with Simulation default-collapsed) ==========

void RenderSunControls(GuiState& state) {
  ImGui::SeparatorText("Sun");
  ImGui::BeginGroup();
  // AC2 migration path (scrum-gui-state-reconcile T0): widget only writes state.sun.altitude; the
  // resulting dirty is derived by ReconcileGuiEffects in SyncFromPoller (diff on state.sun vs.
  // last_committed_state.sun). The pre-migration DIRTY_IF wrapper is retired at this call site.
  // Domain and format read from the field editor registry, not written here. `fmt` is passed
  // explicitly even though it currently equals SliderWithInput's own default: relying on the
  // default would leave the display precision as a second statement this call site makes on its
  // own, which is the thing being removed. The LABEL comes from the same registry (PanelLabel),
  // for the same reason and with one more reader: the Summary window prints the registry's word,
  // so a control spelled here by hand could drift from the page a user holds up beside it.
  const FieldEditorConstraint alt_c = ConstraintFor("sun.altitude", state);
  SliderWithInput(PanelLabel("sun.altitude").c_str(), &state.sun.altitude, static_cast<float>(alt_c.min_value),
                  static_cast<float>(alt_c.max_value), alt_c.fmt, alt_c.scale);
  ImGui::EndGroup();
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Sun elevation angle above the horizon");
  }
  ImGui::BeginGroup();
  // AC2 migration path: same rationale as sun.altitude above.
  const FieldEditorConstraint dia_c = ConstraintFor("sun.diameter", state);
  SliderWithInput(PanelLabel("sun.diameter").c_str(), &state.sun.diameter, static_cast<float>(dia_c.min_value),
                  static_cast<float>(dia_c.max_value), dia_c.fmt, dia_c.scale);
  ImGui::EndGroup();
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Angular diameter of the sun disk. 0 = point source.");
  }
  PushLabelColumnItemWidth();
  // Combo carries kSpectrumCount presets + "Custom..." tail (item count = kSpectrumComboItemCount).
  // Built once from kSpectrumNames so adding/renaming a preset only requires editing kSpectrumNames.
  static const char* const* kSpectrumComboItems = [] {
    static const char* items[kSpectrumComboItemCount];
    for (int i = 0; i < kSpectrumCount; i++)
      items[i] = kSpectrumNames[i];
    items[kSpectrumCount] = "Custom...";
    return items;
  }();
  // Bind the combo to a local, NOT state.sun.spectrum_index: picking "Custom..." must not commit the
  // custom index before the modal confirms. spectrum_index is only advanced to kCustomSpectrumIndex
  // inside the modal's OK (single transactional commit), so dismissing via Escape / click-outside /
  // Cancel leaves it at the prior valid preset. The combo re-reads spectrum_index each frame, so it
  // shows the prior preset while the editor is open and flips to "Custom..." once OK commits.
  int combo_sel = state.sun.spectrum_index;
  if (ImGui::Combo(PanelLabel("sun.spectrum").c_str(), &combo_sel, kSpectrumComboItems, kSpectrumComboItemCount)) {
    if (combo_sel == kCustomSpectrumIndex) {
      OpenSpectrumModal(state);  // intent-only: open the editor; OK is the sole commit point
    } else {
      state.sun.spectrum_index = combo_sel;
      // Keep custom_spectrum intact — it is only read when spectrum_index==kCustomSpectrumIndex, so
      // switching to a preset and back restores the user's edits instead of silently discarding them.
    }
  }
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip(
        "Light source spectrum for wavelength-dependent refraction.\n"
        "\"Custom...\" opens an editor for a discrete wavelength/weight list.");
  }
  ImGui::PopItemWidth();
  if (state.sun.spectrum_index == kCustomSpectrumIndex) {
    if (ImGui::SmallButton("Edit spectrum...##spectrum_edit")) {
      OpenSpectrumModal(state);  // re-open editor for the existing custom spectrum
    }
  }
}

void RenderSimulationControls(GuiState& state) {
  ImGui::SeparatorText("Simulation");
  Checkbox(PanelLabel("sim.infinite").c_str(), &state.sim.infinite);
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Run simulation continuously until manually stopped");
  }
  ImGui::BeginGroup();
  // One call, not one per branch. The two branches were identical apart from the BeginDisabled
  // wrapper, and `enabled` (the registry's "infinite rays is on, so no ray total applies") is
  // exactly the condition they split on — so the split has nothing left to express, and collapsing
  // it removes the only way this field could still hold two constraints that disagree.
  const FieldEditorConstraint rays_c = ConstraintFor("sim.ray_num_millions", state);
  ImGui::BeginDisabled(!rays_c.enabled);
  SliderWithInput(PanelLabel("sim.ray_num_millions").c_str(), &state.sim.ray_num_millions,
                  static_cast<float>(rays_c.min_value), static_cast<float>(rays_c.max_value), rays_c.fmt, rays_c.scale);
  ImGui::EndDisabled();
  ImGui::EndGroup();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip(
        "Total rays across all spectrum wavelengths, in millions.\n"
        "The server distributes the total to each wavelength as\n"
        "ceil(total / N_wavelengths) per wavelength.");
  }
  ImGui::BeginGroup();
  // An int field has no fmt/scale to read — SliderIntWithInput takes neither.
  const FieldEditorConstraint hits_c = ConstraintFor("sim.max_hits", state);
  SliderIntWithInput(PanelLabel("sim.max_hits").c_str(), &state.sim.max_hits, static_cast<int>(hits_c.min_value),
                     static_cast<int>(hits_c.max_value));
  ImGui::EndGroup();
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Maximum number of crystal face hits per ray path");
  }

  // GPU backend toggle (Metal on Apple, CUDA on NVIDIA). Marked dirty explicitly so
  // the next Apply/Run reconstructs the server for the chosen backend
  // (MaybeReconstructServerForConstructionProperties in app.cpp) — CPU N-worker vs GPU single
  // engine are different orchestration topologies, so the server is rebuilt and the
  // accumulated image resets on toggle. Falls back to CPU silently if the active
  // config is not GPU-compatible.
  // use_gpu_backend is intentionally excluded from ConfigSnapshot (session/view field,
  // see gui_state.hpp field-sync scope comment), so it cannot participate in the
  // reconciler auto-diff — the manual MarkDirty call below is the T0 documented exception.
  // Runtime gate: only show the checkbox when a GPU backend is actually available
  // (Metal device on Apple / NVIDIA device + usable CUDA on Windows-Linux), so it
  // never appears on CPU-only hosts or machines with very old hardware / broken GPU
  // drivers, where selecting it would otherwise fail in EnsureDevice. The probe is
  // cached, so the per-frame cost is a plain memory read.
  // ImGui::Checkbox renders its label to the right and ignores the item-width
  // stack, so no PushItemWidth wrapper is needed here.
  if (LUMICE_IsBackendAvailable(LUMICE_BACKEND_METAL) || LUMICE_IsBackendAvailable(LUMICE_BACKEND_CUDA)) {
    // Disable the toggle while busy (simulating OR async Stop draining): the backend switch
    // reconstructs the server on the next DoRun, and an in-flight stop still holds it (R1).
    bool busy = state.sim_state == GuiState::SimState::kSimulating || state.sim_state == GuiState::SimState::kStopping;
    if (busy) {
      ImGui::BeginDisabled();
    }
    if (Checkbox("Use GPU", &state.use_gpu_backend)) {
      state.MarkDirty();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip("Use the GPU for simulation (falls back to CPU if incompatible)");
    }
    if (busy) {
      ImGui::EndDisabled();
    }
  }
}

void RenderSceneControls(GuiState& state) {
  RenderSunControls(state);
  RenderSimulationControls(state);
}

}  // namespace lumice::gui
