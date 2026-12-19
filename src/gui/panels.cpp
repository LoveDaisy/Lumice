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
#include "gui/color_window.hpp"
#include "gui/components/card_list.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/components/text_navigation.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/crystal_card.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/destructive_style.hpp"
#include "gui/edit_modals.hpp"
#include "gui/entry_delete.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/group_swatch.hpp"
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
#include "gui/views/lamp_scene.hpp"
#include "imgui.h"
#include "presenter/config_summary_presenter.hpp"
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

// Card layout: height is driven by ImGuiChildFlags_AutoResizeY so font/theme
// changes adapt automatically (kThumbnailSize lives in gui_constants.hpp).
// Destructive-button palette (delete/remove) lives in gui/destructive_style.hpp
// after task-color-window-controls-polish promoted the previously file-local copy.

}  // namespace


// ---- Axis distribution controls (shared with edit modals) ----
bool RenderAxisDist(const char* label, AxisDist& axis, float mean_min, float mean_max) {
  ImGui::PushID(label);
  ImGui::TextUnformatted(label);
  std::array<components::Command, static_cast<size_t>(AxisDistType::kCount)> choices;
  for (size_t i = 0; i < choices.size(); ++i) {
    const auto* name = AxisDistTypeLabel(static_cast<AxisDistType>(i));
    choices[i] = {
      name, name, nullptr, true, nullptr, components::Command::Role::kChoice, axis.type == static_cast<AxisDistType>(i)
    };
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
  const ImVec4 fill = GroupSwatchColor(group);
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
  if (components::DrawChoiceItem("None###sync_none") && dist.sync_group != 0) {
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
    if (components::DrawChoiceItem(item) && dist.sync_group != group) {
      JoinSyncGroup(cr, slot, group);
      changed = true;
    }
  }
  if (listed_any) {
    ImGui::Separator();
  }

  // An explicit item rather than a side effect of clicking through the swatch: "make a new group"
  // is a distinct intent from "pick an existing one" (D7 settled the popup as the single path).
  if (components::DrawChoiceItem("+  New group###sync_new")) {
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

  const ImVec4 fill = group != 0 ? GroupSwatchColor(group) : ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  bool clicked = false;
  {
    const components::ControlColors swatch_colors{
      { ImGuiCol_Button, fill },
      { ImGuiCol_ButtonHovered, ImVec4(fill.x, fill.y, fill.z, group != 0 ? 0.80f : 0.25f) },
      { ImGuiCol_ButtonActive, ImVec4(fill.x, fill.y, fill.z, group != 0 ? 0.60f : 0.40f) }
    };
    clicked = components::DrawAction(btn_id, ImVec2(side, side));
  }
  DrawSyncSwatch(p_min, side, group);

  char popup_id[96];
  snprintf(popup_id, sizeof(popup_id), "##sync_popup_%s", label);
  if (clicked) {
    components::RequestMenu(popup_id);
  }
  bool changed = false;
  if (const components::MenuPopup popup(popup_id); popup) {
    changed = RenderSyncPopupItems(cr, slot);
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
  components::RecordCursor{}.Row();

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
  components::RecordCursor{}.Next();
  if (visible && dist.sync_group != 0) {
    const ImVec4 tint = GroupSwatchColor(dist.sync_group);
    components::RecordCursor{}.Tint(ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.28f)));
  }
  ShapeTableParamLabel(label);

  // Col 1 — center value: slider + input, filling the (stretch) Value column. trailing_label=false
  // because the name already occupies Col 0.
  components::RecordCursor{}.Next();
  // The box's id is computed here, in the same ID scope SliderWithInput submits it in, by the one
  // rule that names it (FormatSliderInputId) — the same derivation ReloadSliderInputIfActive makes.
  // NoTabStop over the pair takes the slider AND the box out of ImGui's own row-by-row Tab walk;
  // the ring's SetKeyboardFocusHere still lands on the box (see gui/table_focus_ring.hpp).
  ImGui::PushID(label);
  const std::string domain_input = std::string("##") + label + "###scalar_input";
  const bool focus_value = ring.Register(RingColumn::kValue, components::ControlIdentity(domain_input.c_str()));
  ImGui::PopID();
  {
    const components::ControlFlag control_flags{ ImGuiItemFlags_NoTabStop, true };
    components::ScalarSpec center_spec{ label, center_min, center_max, center_fmt, center_scale };
    center_spec.layout.label = LabelPlacement::kNone;
    center_spec.focus_input_now = focus_value;
    if (auto value = components::DrawDomainScalar(label, center_spec, dist.center)) {
      dist.center = *value;
      changed = true;
    }
  }

  // Col 2 — sync group swatch + picker popup. Ahead of Rand/Spread because sync is not a property of
  // randomization: it constrains the row's final value and is equally usable with Rand off. Left
  // BLANK for a non-syncable scalar, the same way the wedge rows leave their inapplicable columns
  // blank (edit_modals.cpp RenderWedgeTableRow) — the column is still advanced so the grid stays a
  // rectangle.
  components::RecordCursor{}.Next();
  const bool group_changed = syncable && RenderSyncCell(label, cr, slot);

  // Col 3 — Randomize checkbox. The GUI is uniform-only, so enabling sets type=Uniform; NO_RANDOM is
  // expressed via this checkbox being off. Text-less (the header names the column); the ## suffix
  // embeds `label` so the id is unique.
  components::RecordCursor{}.Next();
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
  {
    const components::DisabledControls disabled{ !randomize };
    components::RecordCursor{}.Next();
    char sp_id[96];
    snprintf(sp_id, sizeof(sp_id), "##spread_%s", label);
    // A member of the Tab ring only while enabled: a disabled box cannot take the keyboard, and a
    // ring that named it would stall there. Not registered = not in the ring this frame, and the
    // disabled box keeps ImGui's own "not focusable" handling, with no flag of ours on it.
    ImGui::PushID(sp_id);
    const bool focus_spread =
        randomize && ring.Register(RingColumn::kSpread, components::ControlIdentity("###scalar_input"));
    ImGui::PopID();
    {
      const components::ControlFlag spread_tab_stop(ImGuiItemFlags_NoTabStop, true, randomize);
      if (focus_spread) {
        components::FocusNextControl();
      }
      components::NextControlWidth(-FLT_MIN);
      components::ScalarSpec spread_spec{ "", 0, center_max, center_fmt };
      spread_spec.layout.label = LabelPlacement::kNone;
      spread_spec.input_only = true;
      if (auto value = components::DrawDomainScalar(sp_id, spread_spec, dist.spread)) {
        dist.spread = *value;
        changed = true;
      }
    }
  }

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
  IM_ASSERT(components::RecordCursor{}.ColumnIndex() + 1 == kShapeTableColumnCount &&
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
  if (texture) {
    ink->AddImage(static_cast<ImTextureID>(texture), rect.min, end, { 0, 1 }, { 1, 0 },
                  ImGui::GetColorU32(IM_COL32_WHITE));
  } else {
    ink->AddRectFilled(rect.min, end, ImGui::GetColorU32(ImGuiCol_FrameBg));
  }
}
void RenderEntryCards(GuiState& state, int layer_idx) {
  const bool editable = ScatteringLayerEditable(state, layer_idx);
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
    if (!editable) {
      for (auto& action : actions.back()) {
        action.available = false;
        action.reason = kLampScatteringHelp;
      }
    }
  }
  std::vector<components::Card> cards;
  for (size_t i = 0; i < models.size(); ++i) {
    cards.push_back(models[i].Record({ actions[i].data(), actions[i].size() }));
    cards.back().selectable = editable;
    cards.back().enabled = editable && cards.back().enabled;
    actions[i][1].notice =
        models[i].link_group ? models[i].link_tooltip.c_str() : "Link to another entry's crystal and filter.";
  }
  components::CardListSpec spec;
  spec.mode = components::CardMode::kReorderable;
  spec.select_on_press = state.LinkSource().has_value();
  if (state.LinkSource()) {
    for (auto& card : cards) {
      const auto position = state.Locate(EntryId{ card.id });
      card.selectable = editable && PickLinkRowStateFor(state, position.layer_idx, position.entry_idx) ==
                                        PickLinkRowState::kValidTarget;
    }
  }
  spec.height = 108;
  spec.thumbnail_width = 96;
  spec.vertical_actions = true;
  spec.child_cards = true;
  spec.disabled_reason = editable ? nullptr : kLampScatteringHelp;
  ConfigureCrystalCardRelations(state, spec);
  spec.creation_sequence = state.created_entry_seq;
  spec.created_id =
      state.last_created_entry ? std::optional<uint64_t>{ state.last_created_entry->value } : std::nullopt;
  spec.thumbnail = [&](const components::Card& card, components::CanvasRect rect) {
    DrawCrystalCardThumbnail(state, card, rect);
  };
  spec.inset = [&](const components::Card& card, components::CanvasRect rect) {
    const EntryId id{ card.id };
    if (!state.LinkSource() && PopulationPaint(state, id)) {
      const float row = (rect.max.y - rect.min.y) / 3;
      ImGui::SetCursorScreenPos(
          { rect.max.x - ImGui::GetFrameHeight(), rect.min.y + (row - ImGui::GetFrameHeight()) * .5f });
      DrawHaloColor(state, id, false);
    }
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
      ImGui::TextUnformatted(labels[i]);
      ImGui::SetCursorScreenPos({ rect.min.x + UiPx(kLabelColWidth) + LabelColumnGapX(), y });
      const bool chip = i == 0 && !state.LinkSource() && PopulationPaint(state, entry->id);
      if (chip)
        ImGui::GetWindowDrawList()->PushClipRect(rect.min,
                                                 { rect.max.x - ImGui::GetFrameHeight() - UiPx(3), rect.max.y }, true);
      ImGui::TextUnformatted(values[i]);
      if (chip)
        ImGui::GetWindowDrawList()->PopClipRect();
      if (i == 1 && AxisLabelOutOfDomain(crystal.axis_preset, crystal.zenith, crystal.azimuth, crystal.roll)) {
        ImGui::SameLine(0, UiPx(4));
        ImGui::TextUnformatted(ICON_FA_TRIANGLE_EXCLAMATION);
        components::ItemTooltip(FormatAxisLabelMismatchTooltip(crystal.axis_preset, crystal.zenith, crystal.azimuth,
                                                               crystal.roll,
                                                               DescribeAxisPresetDomain(crystal.axis_preset))
                                    .c_str());
      }
      if (i == 2 && entry->filter_id) {
        const auto filter = CompiledFilter(state.filters[*entry->filter_id]);
        std::string sop;
        for (const auto& summand : filter.param) {
          if (!sop.empty()) {
            sop += " OR ";
          }
          const auto text = FormatSummandText(summand.factors);
          sop += text.empty() ? "*" : text;
        }
        components::ItemTooltip(sop.empty() ? "No active filter" : sop.c_str());
      }
    }
  };
  spec.footer_height = ImGui::GetFrameHeight() / CurrentUiScale();
  spec.footer = [&](const components::Card& card) {
    auto* entry = state.Find(EntryId{ card.id });
    components::ScalarSpec weight{ "Weight",
                                   0,
                                   100,
                                   "%.1f",
                                   SliderScale::kLinear,
                                   editable && entry->enabled,
                                   editable ? kWeightInertTooltip : kLampScatteringHelp };
    weight.layout.label = LabelPlacement::kLeading;
    if (auto value = components::DrawDomainScalar("weight", weight, entry->proportion)) {
      presenter.SetProportion(entry->id, *value);
      if (!state.LinkSource()) {
        presenter.Select(entry->id);
      }
    }
  };
  const auto edit =
      components::DrawCardList("crystal_cards", { cards.data(), cards.size() }, spec, g_card_views[layer_id.value]);
  if (edit.selected) {
    const auto id = EntryId{ *edit.selected };
    const auto p = state.Locate(id);
    if (state.LinkSource()) {
      CompletePickLinkAtRow(state, p.layer_idx, p.entry_idx);
    } else {
      presenter.Select(id);
      g_edit_request = { EditTarget::kCard, p.layer_idx, p.entry_idx };
    }
  }
  if (edit.toggle) {
    const auto id = EntryId{ edit.toggle->id };
    presenter.SetEnabled(id, edit.toggle->enabled);
    if (!state.LinkSource()) {
      presenter.Select(id);
    }
  }
  if (edit.reorder) {
    const auto from = state.Locate(EntryId{ edit.reorder->from_id });
    const auto to = state.Locate(EntryId{ edit.reorder->to_id });
    const int gap = to.entry_idx + (edit.reorder->insert_after ? 1 : 0);
    presenter.ReorderEntry(EntryId{ edit.reorder->from_id }, gap - (from.entry_idx < gap ? 1 : 0));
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

  const bool editable = ScatteringLayerEditable(state, layer_idx);
  bool header_open = false;
  {
    const components::ControlColors inactive_color(
        { { ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) } }, !editable);
    header_open =
        components::DrawDisclosure(header_label, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowItemOverlap);
  }
  if (!editable) {
    components::ItemTooltip(kLampScatteringHelp);
  }

  // Right-aligned delete button on the header row. Only enabled when more than
  // one layer exists (the scattering model requires at least one layer).
  char layer_del_id[32];
  snprintf(layer_del_id, sizeof(layer_del_id), ICON_FA_XMARK "##layer_%d", layer_idx);
  bool can_delete_layer = ScatteringSequenceEditable(state) && state.layers.size() > 1;
  float layer_del_w = ImGui::CalcTextSize(ICON_FA_XMARK).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  ImGui::SameLine(components::ReadLayout().content_max.x - layer_del_w);
  bool layer_delete_clicked = false;
  {
    const components::DisabledControls deletion_unavailable(!can_delete_layer);
    if (can_delete_layer) {
      PushDestructiveStyle();
    }
    layer_delete_clicked = components::DrawInlineAction(layer_del_id);
    if (can_delete_layer) {
      PopDestructiveStyle();
    }
  }
  if (!ScatteringSequenceEditable(state)) {
    components::ItemTooltip(kLampScatteringHelp);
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
    const bool continuation_available = ScatteringSequenceEditable(state);
    bool disable_slider = !continuation_available || (is_last_layer && prob_is_zero);
    {
      const components::DisabledControls disabled{ disable_slider };

      const components::ControlGroup control_group{};
      float probability = layer.probability;
      if (SliderWithInput(prob_id, &probability, 0.0f, 1.0f, "%.2f") && !disable_slider && editable) {
        layer.probability = probability;
      }
    }
    const char* prob_tip = nullptr;
    if (!continuation_available) {
      prob_tip = kLampScatteringHelp;
    } else if (disable_slider) {
      prob_tip = "Last layer: all filter-pass rays are effective output; prob does not apply.";
    } else if (is_last_layer && !prob_is_zero) {
      prob_tip =
          "Last layer has prob > 0: that fraction of rays will be discarded (no next layer to receive them). Set to 0.";
    } else if (!is_last_layer && prob_is_zero) {
      prob_tip = "prob = 0 means no rays reach the next scattering layer (it will be effectively dead).";
    } else {
      prob_tip = "Fraction of rays continuing to the next layer.";
    }
    if (components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
      SetWrappedTooltip("%s", prob_tip);
    }
    bool show_warning_icon =
        continuation_available && ((is_last_layer && !prob_is_zero) || (!is_last_layer && prob_is_zero));
    if (show_warning_icon) {
      ImGui::SameLine();
      components::DrawStatusText(WarningTextColor(), ICON_FA_CIRCLE_EXCLAMATION);
      if (components::InspectItem().hovered) {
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
    if (editable && LayerProducesNoRays(layer)) {
      // Its own line rather than SameLine on the prob row: that row may already be showing a
      // CIRCLE_EXCLAMATION for the prob footguns, and two identical glyphs side by side saying
      // different things is worse than no icon at all.
      components::DrawStatusText(WarningTextColor(), ICON_FA_CIRCLE_EXCLAMATION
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
    {
      const components::DisabledControls unavailable(!editable);
      if (components::DrawInlineAction(add_id)) {
        EntryEditorPresenter(state, state).AddEntry(layer.id);
        g_thumbnail_cache.OnLayerStructureChanged();
      }
    }
    if (!editable) {
      components::ItemTooltip(kLampScatteringHelp);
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
  if (!ScatteringSequenceEditable(state)) {
    return;
  }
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
  if (!ScatteringLayerEditable(state, layer_idx) ||
      (state.LinkSource() && !ScatteringLayerEditable(state, state.Locate(*state.LinkSource()).layer_idx))) {
    return PickLinkRowState::kDisabledSelfOrShared;
  }
  if (!state.LinkSource().has_value()) {
    // No pick armed: every row is a plain editor-opening target; the state's only consumer
    // checks it under an armed pick, and kValidTarget is the answer that keeps that call site
    // branch-free.
    return PickLinkRowState::kValidTarget;
  }
  const auto src_ref = state.Locate(*state.LinkSource());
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

bool CompletePickLinkAtRow(GuiState& state, int layer_idx, int entry_idx) {
  if (PickLinkRowStateFor(state, layer_idx, entry_idx) != PickLinkRowState::kValidTarget) {
    return false;
  }
  // "Link A to B" semantics: A (the entry whose modal opened the picker — the armed link source)
  // adopts B's (the clicked row/card's) crystal/filter ids. So the *clicked* entry is the source
  // (model) and the armed link source is the target (modified).
  const auto pick_source_ref = *state.LinkSource();
  const bool changed = ApplyPickLink(state, state.layers[layer_idx].entries[entry_idx].id, pick_source_ref);
  state.armed_mode.Disarm();
  // Effects derived centrally by ReconcileGuiEffects (see the cards' completion site for the
  // soft/hard split).
  return changed;
}

void ReopenEditorOnPickCompletion(GuiState& state, const std::optional<EntryId>& pick_source_at_entry) {
  if (!pick_source_at_entry.has_value() || state.LinkSource().has_value()) {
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
  components::DrawSectionHeading("Light Source");
  using Role = components::Command::Role;
  const components::Command sources[]{ { "sun", "Sun", nullptr, true, nullptr, Role::kChoice, !state.use_lamp },
                                       { "lamp", "Lamp", nullptr, true, nullptr, Role::kChoice, state.use_lamp,
                                         "Switch to the retained Lamp scene; Sun geometry and spectrum are kept." } };
  if (auto source = components::DrawCommands("light_source", { sources, 2 })) {
    state.use_lamp = *source == "lamp";
    if (state.use_lamp)
      state.workspace.mode = GuiState::WorkspaceMode::kRender;
  }
  if (state.use_lamp) {
    const auto scalar = [&](const char* key) {
      const auto* schema = FindFieldSchema(key);
      if (auto edit = components::DrawScalar(key, components::BindField(key, state), schema->ReadFloat(state))) {
        schema->EditFloat(state, *edit);
      }
    };
    if (LampMainCoordinates() == LampCoordinateMode::kGround) {
      scalar("lamp.ground_distance");
      scalar("lamp.height");
    } else {
      scalar("lamp.distance");
      scalar("lamp.altitude");
    }
    scalar("lamp.radius");
    if (state.lamp.distance <= state.lamp.radius) {
      const components::ControlColors warning{ ImGuiCol_Text, WarningTextColor() };
      ImGui::TextWrapped(
          "Eye distance must be greater than the lamp radius. Values kept; Run will reject this geometry.");
    }
    if (components::DrawAction("Lamp Scene (3D)..."))
      views::OpenLampScene();
    components::ItemTooltip("Open or focus Lamp Scene to edit lamp, observer, beam and atmosphere together.");
    InfoIcon("lamp_coordinates", "%s", kLampCoordinatesHelp);
    {
      const components::ControlColors secondary{ ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) };
      ImGui::TextWrapped("%s", views::LampSceneSummary(state.lamp).c_str());
    }
    if (state.lamp.has_z_min && state.lamp.has_z_max && state.lamp.z_min > state.lamp.z_max) {
      const components::ControlColors warning{ ImGuiCol_Text, WarningTextColor() };
      ImGui::TextWrapped("Invalid layer order: lower exceeds upper; correct before Run.");
    }
  } else {
    {
      const components::ControlGroup control_group{};
      // The widget only writes state.sun.altitude; the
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
    }
    if (components::InspectItem().hovered) {
      SetWrappedTooltip("Sun elevation angle above the horizon");
    }
    {
      const components::ControlGroup control_group{};
      // AC2 migration path: same rationale as sun.altitude above.
      const FieldEditorConstraint dia_c = ConstraintFor("sun.diameter", state);
      SliderWithInput(PanelLabel("sun.diameter").c_str(), &state.sun.diameter, static_cast<float>(dia_c.min_value),
                      static_cast<float>(dia_c.max_value), dia_c.fmt, dia_c.scale);
    }
    if (components::InspectItem().hovered) {
      SetWrappedTooltip("Angular diameter of the sun disk. 0 = point source.");
    }
  }
  auto& spectrum = ActiveSpectrum(state);
  {
    const components::ControlWidth control_width{ -(UiPx(kLabelColWidth) + LabelColumnGapX()) };
    // Combo carries kSpectrumCount presets + "Custom..." tail (item count = kSpectrumComboItemCount).
    // Built once from kSpectrumNames so adding/renaming a preset only requires editing kSpectrumNames.
    static const char* const* kSpectrumComboItems = [] {
      static const char* items[kSpectrumComboItemCount];
      for (int i = 0; i < kSpectrumCount; i++)
        items[i] = kSpectrumNames[i];
      items[kSpectrumCount] = "Custom...";
      return items;
    }();
    // Custom opens an immediate editor and selects its retained probes.
    int combo_sel = spectrum.spectrum_index;
    if (components::DrawNamedChoice((state.use_lamp ? PanelLabel("lamp.spectrum") : PanelLabel("sun.spectrum")).c_str(),
                                    &combo_sel, kSpectrumComboItems, kSpectrumComboItemCount)) {
      if (combo_sel == kCustomSpectrumIndex) {
        OpenSpectrumWindow(state);  // Select custom and open its immediate editor.
      } else {
        spectrum.spectrum_index = combo_sel;
        // Keep custom_spectrum intact — it is only read when spectrum_index==kCustomSpectrumIndex, so
        // switching to a preset and back restores the user's edits instead of silently discarding them.
      }
    }
    if (components::InspectItem().hovered) {
      SetWrappedTooltip(
          "Light source spectrum for wavelength-dependent refraction.\n"
          "\"Custom...\" opens an editor for a discrete wavelength/weight list.");
    }
  }
  if (spectrum.spectrum_index == kCustomSpectrumIndex) {
    if (components::DrawInlineAction("Edit spectrum...##spectrum_edit")) {
      OpenSpectrumWindow(state);  // re-open editor for the existing custom spectrum
    }
  }
}

void RenderSimulationControls(GuiState& state) {
  components::DrawSectionHeading("Simulation");
  Checkbox(PanelLabel("sim.infinite").c_str(), &state.sim.infinite);
  if (components::InspectItem().hovered) {
    SetWrappedTooltip("Run simulation continuously until manually stopped");
  }
  {
    const components::ControlGroup control_group{};
    // One call, not one per branch. The two branches were identical apart from the BeginDisabled
    // wrapper, and `enabled` (the registry's "infinite rays is on, so no ray total applies") is
    // exactly the condition they split on — so the split has nothing left to express, and collapsing
    // it removes the only way this field could still hold two constraints that disagree.
    const FieldEditorConstraint rays_c = ConstraintFor("sim.ray_num_millions", state);
    {
      const components::DisabledControls disabled{ !rays_c.enabled };
      SliderWithInput(PanelLabel("sim.ray_num_millions").c_str(), &state.sim.ray_num_millions,
                      static_cast<float>(rays_c.min_value), static_cast<float>(rays_c.max_value), rays_c.fmt,
                      rays_c.scale);
    }
  }
  if (components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
    SetWrappedTooltip(
        "Total rays across all spectrum wavelengths, in millions.\n"
        "The server distributes the total to each wavelength as\n"
        "ceil(total / N_wavelengths) per wavelength.");
  }
  {
    const components::ControlGroup control_group{};
    // An int field has no fmt/scale to read — SliderIntWithInput takes neither.
    const FieldEditorConstraint hits_c = ConstraintFor("sim.max_hits", state);
    SliderIntWithInput(PanelLabel("sim.max_hits").c_str(), &state.sim.max_hits, static_cast<int>(hits_c.min_value),
                       static_cast<int>(hits_c.max_value));
  }
  if (components::InspectItem().hovered) {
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
    const components::DisabledControls backend_busy(busy);
    if (Checkbox("Use GPU", &state.use_gpu_backend)) {
      state.MarkDirty();
    }
    if (components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
      SetWrappedTooltip("Use the GPU for simulation (falls back to CPU if incompatible)");
    }
  }
}

void RenderSceneControls(GuiState& state) {
  RenderSunControls(state);
  RenderSimulationControls(state);
}

}  // namespace lumice::gui
