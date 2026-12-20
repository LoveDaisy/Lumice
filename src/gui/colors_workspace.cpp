#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/color_window.hpp"
#include "gui/components/card_list.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/components/text_navigation.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/edit_modals.hpp"
#include "gui/panels.hpp"
#include "gui/sim_state_rules.hpp"
#include "gui/symmetry_ui.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "include/lumice_engine.h"
#include "presenter/axis_presets.hpp"
#include "presenter/config_summary_presenter.hpp"
#include "presenter/entry_editor_presenter.hpp"

namespace lumice::gui {
namespace {
using components::Command;
using components::DrawAction;

constexpr HaloColor kPalette[] = { { 1, .12f, .09f }, { 1, .48f, .06f }, { 1, .88f, .08f }, { .17f, .85f, .36f },
                                   { .09f, .78f, 1 }, { .27f, .43f, 1 }, { .81f, .32f, 1 }, { 1, .33f, .59f } };

struct Workspace {
  // created == 0 selects an unpainted entry. A custom rule has no entry of its own:
  // its condition targets must never become the selection's population.
  uint32_t created = 0;
  EntryId entry;
  bool reveal = false;
  bool reset_detail = false;
  bool reveal_condition = false;
  unsigned edit_generation = 0;
  components::CardListState stack, natural;
  EntryId draft_entry;
  bool menu_draft = false;
  HaloColor draft{ 1, 1, 1 };
  struct LaneSample {
    std::weak_ptr<const TexturePayload> frame;
    uint64_t epoch = 0;
    double next_scan = 0;
    bool matched = false;
  };
  std::array<LaneSample, kExclusiveMaxClasses> lanes{};

  void Select(EntryId id, uint32_t rule = 0) {
    reveal_condition = false;
    reset_detail = true;
    reveal = true;
    entry = id;
    created = rule;
    ++edit_generation;
  }
  void Select(const ColorClassConfig& rule) { Select(EntryId{ rule.population }, rule.created); }
};
Workspace view;

std::string PopulationName(const GuiState& state, EntryId id) {
  const auto pos = state.Locate(id);
  if (pos.layer_idx < 0)
    return "Deleted population " + std::to_string(id.value);
  return "L" + std::to_string(DisplayLayerNumber(pos.layer_idx)) + " / " +
         std::to_string(DisplayEntryNumber(pos.entry_idx)) + "  " +
         FormatCrystalIdentity(state, state.Find(id)->crystal_id);
}

std::string RuleName(const GuiState& state, const ColorClassConfig& cls) {
  return cls.IsPopulationBase() ? PopulationName(state, EntryId{ cls.population }) :
                                  "Custom rule " + std::to_string(cls.created);
}

const FilterConfig* FilterFor(const GuiState& state, const EntryCard& entry) {
  return entry.filter_id && state.filters.Contains(*entry.filter_id) ? &state.filters[*entry.filter_id] : nullptr;
}

std::string FilterDescription(const GuiState& state, const EntryCard& entry) {
  return FullFilterSummary(FilterFor(state, entry));
}

std::string Summary(const GuiState& state, const ColorClassConfig& cls) {
  if (cls.IsPopulationBase()) {
    const auto* entry = state.Find(EntryId{ cls.population });
    return entry ? FilterDescription(state, *entry) : "Deleted population";
  }
  std::string result;
  std::map<uint32_t, std::string> terms;
  for (const auto& ref : cls.match) {
    auto& group = cls.IsDnf() ? terms[ref.term] : result;
    if (!group.empty())
      group += cls.combine == kDocumentCombineAny ? "\nOR " : "\nAND ";
    group += ref.match_all ? "Whole" : ref.predicate_text;
    if (!ref.match_all) {
      const auto sym = SymmetryLetters(ref.sym_p, ref.sym_b, ref.sym_d);
      if (!sym.empty())
        group += " [" + sym + "]";
    }
    group += "  " + PopulationName(state, EntryId{ ref.population });
  }
  for (const auto& term : terms) {
    if (!result.empty())
      result += "\nOR ";
    result += "[" + term.second + "]";
  }
  return result;
}

bool Toggle(const char* id, const char* label, bool active, const char* reason = nullptr) {
  const Command command{ id, label, nullptr, !reason, reason, Command::Role::kToggle, active };
  return components::DrawCommands("", { &command, 1 }).has_value();
}

bool Chip(const char* id, const float* rgb) {
  const float side = ImGui::GetFrameHeight();
  const auto start = ImGui::GetCursorScreenPos();
  const bool clicked = DrawAction(id, { side, side });
  const ImVec2 a{ start.x + UiPx(2), start.y + UiPx(2) }, b{ start.x + side - UiPx(2), start.y + side - UiPx(2) };
  auto* ink = ImGui::GetWindowDrawList();
  if (rgb)
    ink->AddRectFilled(a, b, ImGui::GetColorU32({ rgb[0], rgb[1], rgb[2], 1 }), UiPx(3));
  else
    ink->AddLine({ a.x, b.y }, { b.x, a.y }, ImGui::GetColorU32(ImGuiCol_TextDisabled), UiPx(1.5f));
  ink->AddRect(a, b, ImGui::GetColorU32(ImGuiCol_TextDisabled), UiPx(3));
  return clicked;
}

std::optional<HaloColor> Palette(const float* rgb, EntryId id, bool menu = false) {
  std::optional<HaloColor> result;
  for (size_t i = 0; i < std::size(kPalette); ++i) {
    if (i)
      ImGui::SameLine(0, UiPx(4));
    if (Chip(("##paint_" + std::to_string(i)).c_str(), kPalette[i].data()))
      result = kPalette[i];
  }
  if (result && menu)
    components::DismissMenu();
  // A first custom pick must outlive the drag. Moving the row on its first intermediate
  // RGB would destroy the picker under the mouse. Existing colors can update immediately.
  const bool drafting = !rgb && view.draft_entry == id && view.menu_draft == menu;
  const HaloColor current = rgb ? HaloColor{ rgb[0], rgb[1], rgb[2] } : drafting ? view.draft : HaloColor{ 1, 1, 1 };
  ImGui::PushID(std::to_string(id.value).c_str());
  if (auto color = components::DrawColorField("custom_rgb", current, "Custom…")) {
    if (rgb)
      result = color;
    else {
      view.draft_entry = id;
      view.menu_draft = menu;
      view.draft = *color;
    }
  }
  components::ItemTooltip("Custom color");
  if (!rgb) {
    ImGui::SameLine();
    if (DrawAction("Apply")) {
      result = current;
      if (menu)
        components::DismissMenu();
    }
    components::ItemTooltip("Use this custom color for the population.");
  }
  ImGui::PopID();
  return result;
}

std::string PaintLimit(GuiState& state, EntryId id) {
  if (!id.value || id.value > UINT32_MAX)
    return "No population IDs left.";
  return ColorClassPresenter(state).CheckCapacity();
}

void Paint(GuiState& state, EntryId id, std::optional<size_t> index, HaloColor rgb) {
  view.draft_entry = {};
  if (index) {
    auto& cls = state.raypath_color[*index];
    std::copy(rgb.begin(), rgb.end(), cls.color);
    if (view.created != cls.created)
      view.Select(cls);
  } else {
    ColorClassConfig cls;
    cls.population = static_cast<uint32_t>(id.value);
    const auto slot = ColorClassPresenter(state).Assign(std::move(cls), rgb);
    view.Select(state.raypath_color[slot]);
  }
}

void Remove(GuiState& state, size_t index) {
  const EntryId id{ state.raypath_color[index].population };
  ColorClassPresenter presenter(state);
  if (state.raypath_color[index].IsPopulationBase())
    presenter.RestoreNatural(id);
  else
    presenter.DeleteClass(index);
  view.Select(id);
}

void PaintMenu(GuiState& state, EntryId id, std::optional<size_t> index) {
  const float* rgb = index ? state.raypath_color[*index].color : nullptr;
  if (Chip("##halo_color", rgb)) {
    view.draft_entry = {};
    components::RequestMenu("paint_menu");
  }
  components::ItemTooltip(rgb ? "Change halo color" : "Natural spectrum. Click to assign a halo color.");
  if (const components::MenuPopup menu("paint_menu"); menu) {
    const auto limit = index ? std::string{} : PaintLimit(state, id);
    if (!limit.empty()) {
      ImGui::TextUnformatted(limit.c_str());
      return;
    }
    ImGui::TextUnformatted("Halo color");
    if (state.server_session_is_analysis)
      ImGui::TextDisabled("%s", kColorsAfterAnalyze);
    if (auto chosen = Palette(rgb, id, true)) {
      Paint(state, id, index, *chosen);
    } else if (index && state.raypath_color[*index].IsPopulationBase() && DrawAction("Restore natural color")) {
      Remove(state, *index);
      components::DismissMenu();
    }
  }
}

bool AvailableAction(const char* caption, bool enabled) {
  const components::DisabledControls disabled(!enabled);
  return DrawAction(caption);
}

void EditSource(GuiState& state, EntryId id) {
  const auto p = state.Locate(id);
  if (p.layer_idx < 0)
    return;
  const bool editable = ScatteringLayerEditable(state, p.layer_idx);
  if (AvailableAction("Edit Entry", editable)) {
    OpenEditModal({ EditTarget::kFilter, p.layer_idx, p.entry_idx, /*request_focus=*/true }, state);
  }
}

void NewRule(GuiState& state, EntryId id, ColorClassConfig cls = {}) {
  if (cls.match.empty())
    cls.match.push_back(NewPopulationCondition(static_cast<uint32_t>(id.value)));
  const auto index =
      ColorClassPresenter(state).Assign(std::move(cls), kPalette[state.raypath_color.size() % std::size(kPalette)]);
  view.Select(state.raypath_color[index]);
}

void PopulationDetail(GuiState& state, const EntryCard& entry) {
  const auto id = entry.id;
  ImGui::TextWrapped("%s", PopulationName(state, id).c_str());
  ImGui::Text("Axis: %s", AxisPresetLabel(state.crystals[entry.crystal_id].axis_preset));
  ImGui::TextWrapped("Filter: %s", FilterDescription(state, entry).c_str());
  EditSource(state, id);
  const auto reason = PaintLimit(state, id);
  if (const auto* filter = FilterFor(state, entry)) {
    ImGui::SameLine();
    ColorClassConfig copy;
    const auto error = CopyFilterConditions(*filter, entry.PopulationId(), copy);
    const bool clicked = AvailableAction("Copy filter", error.empty() && reason.empty());
    components::ItemTooltip("Copy only active rows, including their current P/B/D settings. The copy is independent.");
    if (!error.empty())
      ImGui::TextWrapped("%s", error.c_str());
    if (clicked) {
      NewRule(state, id, std::move(copy));
      return;
    }
  }
  ImGui::Separator();
  const bool add = AvailableAction(ICON_FA_PLUS " Add rule", reason.empty());
  if (add) {
    NewRule(state, id);
    return;
  }
  if (!reason.empty())
    ImGui::TextWrapped("%s", reason.c_str());
  for (const auto& cls : state.raypath_color) {
    if (!std::any_of(cls.match.begin(), cls.match.end(), [&](const auto& ref) { return ref.population == id.value; }))
      continue;
    if (DrawAction(RuleName(state, cls).c_str()))
      view.Select(cls);
    ImGui::SameLine();
    ImGui::TextWrapped("%s", Summary(state, cls).c_str());
  }
}

void Condition(GuiState& state, ColorClassRefConfig& ref, const std::vector<EntryId>& entries) {
  std::vector<std::string> labels, keys;
  for (auto id : entries) {
    labels.push_back(PopulationName(state, id));
    keys.push_back(std::to_string(id.value));
  }
  std::vector<Command> choices;
  for (size_t i = 0; i < entries.size(); ++i)
    choices.push_back({ keys[i].c_str(), labels[i].c_str(), nullptr, entries[i].value <= UINT32_MAX });
  if (auto picked = components::DrawSelector("population", PopulationName(state, EntryId{ ref.population }).c_str(),
                                             { choices.data(), choices.size() }, ImGui::GetContentRegionAvail().x)) {
    ref.population = static_cast<uint32_t>(entries[*picked].value);
    ++view.edit_generation;
  }
  const auto* entry = state.Find(EntryId{ ref.population });
  if (!entry)
    ImGui::TextWrapped("Population deleted. Choose a replacement or remove this condition before saving or running.");
  if (Toggle("whole", "Whole", ref.match_all)) {
    ref.match_all = !ref.match_all;
    if (!ref.match_all && ref.predicate_text.empty())
      ref.predicate_text = kDefaultColorPredicate;
  }
  ImGui::SameLine();
  EditSource(state, EntryId{ ref.population });
  if (ref.match_all)
    return;
  char text[256];
  std::snprintf(text, sizeof(text), "%s", ref.predicate_text.c_str());
  components::ValidatedTextSpec spec;
  spec.hint = "3-5 or entry:3 & exit:5 & len:2-4";
  spec.input_id = "##pred";
  spec.draft_error = [](const char* value) { return ValidateColorCondition(value); };
  ImGui::PushID(static_cast<int>(view.edit_generation));
  if (components::DrawValidatedText("predicate", text, sizeof(text), spec).edited &&
      ValidateColorCondition(text).empty())
    ref.predicate_text = text;
  ImGui::PopID();
  if (entry)
    RenderSymmetryCheckboxes(ref.sym_p, ref.sym_b, ref.sym_d,
                             SymmetryAvailabilityFor(state.crystals[entry->crystal_id]),
                             SymmetryCheckboxMeaning::kFilterLabel, "condition");
}

void RuleDetail(GuiState& state, ColorClassConfig& cls, const std::vector<EntryId>& entries) {
  ImGui::TextDisabled("Independent conditions");
  if (cls.IsDnf()) {
    ImGui::TextWrapped("All conditions in each term must match. Any term is enough.");
  } else {
    if (DrawAction(ICON_FA_PLUS " Condition")) {
      cls.match.push_back(cls.match.back());
      view.reveal_condition = true;
    }
    if (cls.match.size() > 1) {
      ImGui::SameLine();
      const Command combine[] = { { "any", "Any" }, { "all", "All" } };
      if (auto selected = components::DrawSelector("combine", cls.combine == kDocumentCombineAny ? "Any" : "All",
                                                   { combine, 2 }, UiPx(90)))
        ColorClassPresenter::SetCombine(cls, *selected);
    }
  }
  std::optional<size_t> remove;
  for (size_t i = 0; i < cls.match.size(); ++i) {
    ImGui::PushID(std::to_string(i).c_str());
    ImGui::Separator();
    if (view.reveal_condition && i + 1 == cls.match.size()) {
      components::RevealFormSection();
      view.reveal_condition = false;
    }
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Condition %zu", i + 1);
    if (cls.IsDnf()) {
      ImGui::SameLine();
      ImGui::Text("Term %u", cls.match[i].term);
    }
    if (cls.match.size() > 1) {
      ImGui::SameLine();
      if (DrawAction(ICON_FA_XMARK "##remove"))
        remove = i;
    }
    Condition(state, cls.match[i], entries);
    ImGui::PopID();
  }
  if (remove) {
    ColorClassPresenter::DeleteRef(cls, *remove);
    ++view.edit_generation;
  }
}

// Only describe the accepted texture's frame. Never join a live class index to a different epoch.
struct Facts {
  bool pending = false, ready = false;
  LUMICE_ColorAssignment data{};
};
Facts ReadFacts(const GuiState& state) {
  Facts facts;
  facts.pending = state.dirty || ReconcileGuiEffects(state, state).need_resim;
  const auto& payload = state.retained.accepted;
  if (facts.pending || !state.exclusive_colors || !state.LiveCommitConfig() || !state.last_uploaded_texture_serial ||
      !payload || !payload->frame || payload->payload_epoch != state.committed_epoch)
    return facts;
  // Stop clears the server's has_valid_data, not the assignment on a same-epoch
  // display refresh. The poller already fenced pre-consumption frames of a new Run.
  if (LUMICE_FrameGetColorAssignment(payload->frame.get(), &facts.data, 1) != LUMICE_OK || !facts.data.natural_xyz[0] ||
      facts.data.class_count != static_cast<int>(state.raypath_color.size()))
    return facts;
  for (int i = 0; i < facts.data.class_count; ++i)
    if (!facts.data.class_y[i] || facts.data.created[i] != state.raypath_color[i].created)
      return facts;
  facts.ready = true;
  return facts;
}

void Outcome(const GuiState& state, const Facts& facts, size_t index) {
  if (!facts.ready)
    return;
  const auto& cls = state.raypath_color[index];
  const auto& frame = state.retained.accepted;
  const float* y = facts.data.class_y[index];
  // A miss scans the entire plane. Sample live hits at the signal cadence, but
  // inspect a new epoch or a final/stopped frame immediately. Ties are never sampled.
  auto& sample = view.lanes[index];
  const double now = components::ReadViewTiming().seconds;
  if (sample.frame.lock() != frame &&
      (sample.epoch != frame->payload_epoch || state.run_intent != RunIntent::kRunning || now >= sample.next_scan)) {
    sample.frame = frame;
    sample.epoch = frame->payload_epoch;
    sample.next_scan = now + kSignalPollIntervalSec;
    sample.matched =
        std::any_of(y, y + static_cast<size_t>(frame->width) * frame->height, [](float value) { return value > 0; });
  }
  const bool matched = sample.matched;
  ImGui::Text("%s  /  %s", matched ? "Received rays" : "No assigned rays",
              cls.solo                                            ? "Solo" :
              EffectiveVisible(cls, AnySolo(state.raypath_color)) ? "Visible" :
                                                                    "Hidden");
  for (size_t j = 0; j < state.raypath_color.size(); ++j) {
    const bool won = facts.data.defeated[index] & (1u << j);
    if (!won && !(facts.data.defeated[j] & (1u << index)))
      continue;
    ImGui::TextWrapped("Overlap with %s: shared rays went to %s (newer).",
                       RuleName(state, state.raypath_color[j]).c_str(),
                       won ? "this rule" : RuleName(state, state.raypath_color[j]).c_str());
  }
}

void Details(GuiState& state, const std::vector<EntryId>& entries, const Facts& facts) {
  const auto index = FindPaint(state, view.created);
  const auto* entry = state.Find(view.entry);
  if (!index && !entry)
    return;
  auto* cls = index ? &state.raypath_color[*index] : nullptr;
  ImGui::TextUnformatted(cls && !cls->IsPopulationBase() ? RuleName(state, *cls).c_str() : "Population color");
  if (view.reset_detail) {
    components::RevealFormSection();
    view.reset_detail = false;
  }
  if (cls) {
    for (int delta : { -1, 1 }) {
      if (delta > 0 || components::InspectItem().size.x + UiPx(132) < ImGui::GetContentRegionAvail().x)
        ImGui::SameLine();
      const int rank = cls->z_order + delta;
      const components::DisabledControls disabled(rank < 0 || rank >= static_cast<int>(state.raypath_color.size()));
      if (DrawAction(delta < 0 ? ICON_FA_ARROW_UP "##up" : ICON_FA_ARROW_DOWN "##down")) {
        ColorClassPresenter(state).MovePriority(*index, delta);
        view.reveal = true;
      }
    }
    ImGui::SameLine();
    if (DrawAction(cls->IsPopulationBase() ? "Natural" : "Delete")) {
      Remove(state, *index);
      return;
    }
    components::ItemTooltip(cls->IsPopulationBase() ? "Restore natural color. Keep custom rules." :
                                                      "Delete this custom rule.");
  }
  const auto limit = cls ? std::string{} : PaintLimit(state, view.entry);
  std::optional<HaloColor> color;
  {
    const components::DisabledControls disabled(!limit.empty());
    color = Palette(cls ? cls->color : nullptr, view.entry);
  }
  if (color)
    Paint(state, view.entry, index, *color);
  if (cls)
    Outcome(state, facts, *index);
  else if (!color)
    ImGui::TextDisabled("No base color");
  ImGui::Separator();
  if (cls && !cls->IsPopulationBase())
    RuleDetail(state, *cls, entries);
  else if (entry)
    PopulationDetail(state, *entry);
}

void List(GuiState& state, const std::vector<EntryId>& entries, const Facts& facts) {
  const auto order = ColorClassDisplayOrder(state);
  std::vector<EntryId> unpainted;
  for (auto id : entries)
    if (!PopulationPaint(state, id))
      unpainted.push_back(id);
  const bool solo = AnySolo(state.raypath_color);
  std::vector<std::string> titles, summaries;
  std::vector<Command> actions;
  std::vector<components::Card> cards;
  for (auto i : order) {
    const auto& cls = state.raypath_color[i];
    bool conflict = facts.ready && facts.data.defeated[i];
    if (facts.ready)
      for (const auto mask : facts.data.defeated)
        conflict |= (mask & (1u << i)) != 0;
    titles.push_back((conflict ? ICON_FA_TRIANGLE_EXCLAMATION " " : "") + RuleName(state, cls));
    summaries.push_back(Summary(state, cls));
    Command eye{ "eye", cls.solo ? "S" : EffectiveVisible(cls, solo) ? ICON_FA_EYE : ICON_FA_EYE_SLASH };
    eye.alternate_key = "solo";
    eye.notice = "Show or hide. Alt-click to solo; repeat to restore visibility.";
    actions.push_back(eye);
  }
  for (size_t i = 0; i < order.size(); ++i)
    cards.push_back({ state.raypath_color[order[i]].created,
                      titles[i].c_str(),
                      summaries[i].c_str(),
                      "",
                      true,
                      { &actions[i], 1 } });
  components::CardListSpec spec;
  spec.mode = components::CardMode::kReorderable;
  spec.height = 54;
  spec.thumbnail_width = 16;
  spec.inner_padding = 4;
  spec.selected = view.created;
  if (view.reveal)
    spec.reveal = view.created;
  const bool reveal_natural = view.reveal && !view.created;
  view.reveal = false;
  spec.thumbnail = [](const auto&, components::CanvasRect rect) {
    ImGui::GetWindowDrawList()->AddText(rect.min, ImGui::GetColorU32(ImGuiCol_TextDisabled), ICON_FA_GRIP_VERTICAL);
  };
  spec.inset = [&](const auto& card, components::CanvasRect rect) {
    ImGui::SetCursorScreenPos({ rect.min.x, (rect.min.y + rect.max.y - ImGui::GetFrameHeight()) * .5f });
    const auto index = FindPaint(state, static_cast<uint32_t>(card.id));
    if (index)
      PaintMenu(state, EntryId{ state.raypath_color[*index].population }, index);
  };
  // Rule paths and their symmetry can differ only in the last condition. Wrap within
  // the actual text slot rather than hiding that distinction behind a tooltip.
  const float inset = ImGui::GetFrameHeight() + UiPx(6);
  const float subtitle_y = UiPx(3) + components::ReadLayout().line_with_spacing;
  const auto rule_card = [&](const components::Card& card) {
    if (spec.mode != components::CardMode::kReorderable)
      return false;
    const auto index = FindPaint(state, static_cast<uint32_t>(card.id));
    return index && !state.raypath_color[*index].IsPopulationBase();
  };
  spec.measure_body = [&](const components::Card& card, float width) {
    if (!rule_card(card))
      return 0.0f;
    const float wrap = std::max(1.0f, width - inset);
    return subtitle_y + ImGui::CalcTextSize(card.subtitle, nullptr, false, wrap).y + UiPx(3);
  };
  spec.body = [&](const components::Card& card, components::CanvasRect rect) {
    const ImVec2 start{ rect.min.x + inset, rect.min.y + UiPx(3) };
    auto* ink = ImGui::GetWindowDrawList();
    ink->AddText(start, ImGui::GetColorU32(ImGuiCol_Text), card.title);
    const ImVec2 subtitle{ start.x, rect.min.y + subtitle_y };
    if (rule_card(card)) {
      ImGui::SetCursorScreenPos(subtitle);
      const components::TextWrap wrap(components::ReadLayout().cursor_x + rect.max.x - start.x);
      ImGui::TextDisabled("%s", card.subtitle);
    } else {
      ink->AddText(subtitle, ImGui::GetColorU32(ImGuiCol_TextDisabled), card.subtitle);
    }
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy({ std::max(0.0f, rect.max.x - start.x), rect.max.y - start.y });
    components::ItemTooltip(card.subtitle);
  };
  if (!cards.empty()) {
    ImGui::TextDisabled("Blend order  /  top first");
    auto edit = components::DrawCardList("stack", { cards.data(), cards.size() }, spec, view.stack);
    if (edit.selected) {
      if (auto i = FindPaint(state, static_cast<uint32_t>(*edit.selected)))
        view.Select(state.raypath_color[*i]);
    }
    if (edit.reorder) {
      const auto from = FindPaint(state, static_cast<uint32_t>(edit.reorder->from_id));
      const auto to = FindPaint(state, static_cast<uint32_t>(edit.reorder->to_id));
      if (from && to) {
        ColorClassPresenter(state).InsertPriority(*from, *to, edit.reorder->insert_after);
        view.Select(state.raypath_color[*from]);
      }
    }
    if (edit.action) {
      if (auto i = FindPaint(state, static_cast<uint32_t>(edit.action->id)))
        HandleEyeClick(state.raypath_color, *i, edit.action->command == "solo");
    }
  }
  if (unpainted.empty())
    return;
  ImGui::Separator();
  ImGui::TextDisabled("No base color");
  const auto reason = ColorClassPresenter(state).CheckCapacity(unpainted.size());
  const bool assign = AvailableAction(
      "Assign colors", reason.empty() && std::all_of(unpainted.begin(), unpainted.end(),
                                                     [](EntryId id) { return id.value && id.value <= UINT32_MAX; }));
  if (assign) {
    for (auto id : unpainted)
      Paint(state, id, {}, kPalette[state.raypath_color.size() % std::size(kPalette)]);
    return;
  }
  components::ItemTooltip(reason.empty() ? "Assign colors only to populations with no base color." : reason.c_str());
  cards.clear();
  titles.clear();
  summaries.clear();
  for (auto id : unpainted) {
    titles.push_back(PopulationName(state, id));
    summaries.push_back(FilterDescription(state, *state.Find(id)));
  }
  for (size_t i = 0; i < unpainted.size(); ++i)
    cards.push_back({ unpainted[i].value, titles[i].c_str(), summaries[i].c_str() });
  spec.measure_body = {};
  spec.mode = components::CardMode::kCompact;
  spec.thumbnail_width = 0;
  spec.selected = view.created ? 0 : view.entry.value;
  spec.reveal = reveal_natural ? spec.selected : std::nullopt;
  spec.inset = [&](const auto& card, components::CanvasRect rect) {
    ImGui::SetCursorScreenPos({ rect.min.x, (rect.min.y + rect.max.y - ImGui::GetFrameHeight()) * .5f });
    DrawHaloColor(state, EntryId{ card.id }, false);
  };
  const auto edit = components::DrawCardList("natural", { cards.data(), cards.size() }, spec, view.natural);
  if (edit.selected)
    view.Select(EntryId{ *edit.selected });
}
}  // namespace

void DrawHaloColor(GuiState& state, EntryId id, bool label) {
  ImGui::PushID(std::to_string(id.value).c_str());
  if (label) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Halo color");
    ImGui::SameLine();
  }
  PaintMenu(state, id, PopulationPaint(state, id));
  ImGui::PopID();
}

void ResetAssignmentSamples() {
  view.lanes = {};
}

void ResetColorsWorkspace() {
  const auto next = view.edit_generation + 1;
  view = {};
  view.edit_generation = next;
}

void RenderColorsWorkspace(GuiState& state) {
  std::vector<EntryId> entries;
  for (const auto& layer : state.layers)
    for (const auto& entry : layer.entries)
      entries.push_back(entry.id);
  if (entries.empty()) {
    ImGui::TextDisabled("Add a crystal to assign colors.");
    return;
  }
  if (!FindPaint(state, view.created)) {
    if (!state.Find(view.entry)) {
      if (!state.raypath_color.empty())
        view.Select(state.raypath_color[ColorClassDisplayOrder(state).front()]);
      else
        view.Select(entries.front());
    } else if (auto base = PopulationPaint(state, view.entry))
      view.Select(state.raypath_color[*base]);
    else
      view.created = 0;
  }
  auto target = view.entry;
  if (auto selected = FindPaint(state, view.created); selected && !target.value) {
    target = EntryId{ state.raypath_color[*selected].match.front().population };
  }
  if (!state.Find(target))
    target = entries.front();
  const auto limit = PaintLimit(state, target);
  if (AvailableAction(ICON_FA_PLUS " Custom rule", limit.empty()))
    NewRule(state, target);
  if (!limit.empty())
    components::ItemTooltip(limit.c_str());
  ImGui::SameLine();
  const char* disabled = ColorsDisabledReason(state, false);
  if (Toggle("enable", "Enable colors", state.last_uploaded_as_composite, disabled))
    ToggleCompositePreview(state);
  ImGui::SameLine();
  ImGui::TextUnformatted("Blend");
  ImGui::SameLine();
  const Command modes[] = { { "dominant", "Dominant" }, { "additive", "Additive" }, { "painter", "Painter" } };
  if (auto mode = components::DrawSelector("mode", modes[std::clamp(state.raypath_color_mode, 0, 2)].caption,
                                           { modes, 3 }, UiPx(116), state.HasComposite(), "Assign a color first."))
    state.raypath_color_mode = *mode;
  ImGui::Separator();
  const auto area = ImGui::GetContentRegionAvail();
  const float height =
      std::max(UiPx(80), area.y - components::ReadLayout().line_with_spacing - ImGui::GetStyle().ItemSpacing.y * 2);
  ImGui::BeginChild("paint_list", { area.x * .4f, height });
  const auto order_size = state.raypath_color.size();
  auto facts = ReadFacts(state);
  List(state, entries, facts);
  if (order_size != state.raypath_color.size())
    facts = {};
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("paint_detail", { 0, height });
  // Scope transient combos and custom pickers by selection, independent of display order.
  const auto scope =
      view.created ? "class_" + std::to_string(view.created) : "entry_" + std::to_string(view.entry.value);
  ImGui::PushID(scope.c_str());
  Details(state, entries, facts);
  ImGui::PopID();
  ImGui::EndChild();
  ImGui::Separator();
  if (Toggle("natural_visible", "Show unpainted rays", state.natural_visible,
             state.exclusive_colors ? nullptr : "Assign a color first. Until then the preview is Full Spectrum.")) {
    state.natural_visible = !state.natural_visible;
  }
  ImGui::SameLine();
  const bool conflict = facts.ready && std::any_of(std::begin(facts.data.defeated), std::end(facts.data.defeated),
                                                   [](auto mask) { return mask != 0; });
  const bool can_revert = IsModified(state.sim_state) && state.last_committed_state.has_value();
  ImGui::TextDisabled("%s", state.server_session_is_analysis && state.HasComposite() ? kColorsAfterAnalyze :
                            facts.pending && can_revert      ? "Changes pending - Run or Revert" :
                            !facts.ready                     ? "Run to see assignments" :
                            disabled                         ? "Colors unavailable in this display" :
                            AnySolo(state.raypath_color)     ? "Solo - natural layer hidden" :
                            conflict                         ? "Overlap - select a marked rule for ownership" :
                            state.last_uploaded_as_composite ? "Live display" :
                                                               "Full Spectrum");
}
}  // namespace lumice::gui
