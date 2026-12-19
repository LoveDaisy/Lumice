#include "gui/color_window.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/components/card_list.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/gui_logger.hpp"
#include "gui/symmetry_ui.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "include/lumice_engine.h"
#include "include/lumice_scene.h"

namespace lumice::gui {

const char* ColorsDisabledReason(const GuiState& state, bool no_visible_match) {
  if (IsPrintTone(state.renderer))
    return kColorsDisabledPrintModeTooltip;
  if (IsChannelBrDisplay(state.renderer))
    return kColorsDisabledChannelBrTooltip;
  if (!state.HasComposite())
    return "Assign a color first.";
  if (no_visible_match)
    return kColorsDisabledNoMatchTooltip;
  const auto& frame = state.retained.accepted;
  if (!frame || !frame->is_composite || frame->payload_epoch != state.committed_epoch ||
      frame->payload_epoch <= state.display_epoch_floor)
    return "Run to generate a colored preview before switching views.";
  if (state.last_uploaded_as_composite != state.EffectiveShowCompositePreview(state.renderer))
    return "Waiting for the selected preview.";
  return nullptr;
}

// Publication and polling remain host orchestration, never widget side effects.
bool PushDisplayState(const SceneDocument& state, LUMICE_Server* server) {
  if (server == nullptr || !state.HasComposite()) {
    return false;
  }
  if (CalibrationPending() || g_stop_inflight.load()) {
    return false;
  }
  const int n = static_cast<int>(state.raypath_color.size());
  std::vector<LUMICE_ColorClassDisplay> classes(static_cast<size_t>(n));
  std::vector<int> z_order(static_cast<size_t>(n));
  for (int i = 0; i < n; i++) {
    const auto& cls = state.raypath_color[i];
    LUMICE_ColorClassDisplay& d = classes[static_cast<size_t>(i)];
    d.color[0] = cls.color[0];
    d.color[1] = cls.color[1];
    d.color[2] = cls.color[2];
    d.visible = cls.visible ? 1 : 0;
    d.solo = cls.solo ? 1 : 0;
    z_order[static_cast<size_t>(i)] = cls.z_order;
  }
  const LUMICE_ErrorCode ec =
      LUMICE_SetRaypathColors(server, classes.data(), n, z_order.data(), state.raypath_color_mode);
  if (ec != LUMICE_OK) {
    GUI_LOG_DEBUG("[Colors] LUMICE_SetRaypathColors returned {} (class_count={}); waiting for next commit.",
                  static_cast<int>(ec), n);
    return false;
  }
  if (state.exclusive_colors && LUMICE_SetNaturalVisible(server, state.natural_visible) != LUMICE_OK)
    return false;
  g_server_poller.WakeForRefresh(server);
  return true;
}

namespace {
std::string BuildClassSummary(const GuiState& state, const ColorClassConfig& cls) {
  if (cls.match.empty()) {
    return "(no members)";
  }
  const char* sep = (cls.combine == LUMICE_COLOR_COMBINE_ALL) ? " AND " : " OR ";
  std::string out;
  for (size_t i = 0; i < cls.match.size(); i++) {
    if (i > 0) {
      out += sep;
    }
    const auto& ref = cls.match[i];
    char layer_tag[16];
    std::snprintf(layer_tag, sizeof(layer_tag), "L%d", DisplayLayerNumber(ref.layer_idx));
    out += layer_tag;
    out += "·";
    out += FormatCrystalIdentity(state, ref.crystal_pool_id);
    if (ref.match_all) {
      out += " · whole";
    } else if (!ref.predicate_text.empty()) {
      out += " · ";
      out += ref.predicate_text;
    }
  }
  return out;
}

struct WindowLocalState {
  std::vector<int> signal_flags;
  const std::chrono::steady_clock::time_point clock_origin = std::chrono::steady_clock::now();
  float last_poll_time = -1000.0f;
  components::FloatingWindowState shell;
  components::CardListState cards;
  std::optional<size_t> selected;
  LUMICE_Server* last_server = nullptr;
  uint64_t last_committed_epoch = 0;
};

WindowLocalState& GetLocalState() {
  static WindowLocalState s;
  return s;
}

}  // namespace
const char* CrystalDisplayName(const GuiState& state, int pool_id) {
  static thread_local std::string buf;
  buf = FormatCrystalIdentity(state, pool_id);
  return buf.c_str();
}
std::string FormatColorRefLayerLabel(const GuiState& state, const ColorClassRefConfig& ref) {
  std::string label = "Layer " + std::to_string(DisplayLayerNumber(ref.layer_idx));
  if (ResolveColorRef(state, ref) == ColorRefResolution::kLayerMissing) {
    label += " (deleted)";
  }
  return label;
}

std::string FormatColorRefCrystalLabel(const GuiState& state, const ColorClassRefConfig& ref) {
  std::string label = FormatCrystalIdentity(state, ref.crystal_pool_id);
  if (ResolveColorRef(state, ref) == ColorRefResolution::kCrystalNotInLayer) {
    label += " (not in this layer)";
  }
  return label;
}
void PollColorClassSignal(const GuiState& state, LUMICE_Server* server, std::vector<int>& out_flags) {
  const size_t n = state.raypath_color.size();
  out_flags.resize(n, 1);
  if (!state.HasLiveCommit() || server == nullptr || n == 0) {
    return;
  }
  std::vector<int> tmp(n, 0);
  const LUMICE_ErrorCode ec = LUMICE_GetColorClassSignal(server, tmp.data(), static_cast<int>(n));
  if (ec == LUMICE_OK) {
    out_flags = std::move(tmp);
  }
}

std::vector<int> RefreshColorClassSignals(const GuiState& state, LUMICE_Server* server) {
  if (state.server_session_is_analysis)
    return std::vector<int>(state.raypath_color.size(), 1);  // No render lanes to sample.
  auto& local = GetLocalState();
  // Throttle the expensive server query by elapsed time, independently of rendering/frame pacing.
  const float now = std::chrono::duration<float>(std::chrono::steady_clock::now() - local.clock_origin).count();

  const bool domain_changed = (server != local.last_server) || (state.committed_epoch != local.last_committed_epoch);
  if (domain_changed) {
    local.signal_flags.clear();
    local.last_poll_time = -1000.0f;  // force poll below the throttle
    local.last_server = server;
    local.last_committed_epoch = state.committed_epoch;
  }

  if (now - local.last_poll_time > kSignalPollIntervalSec) {
    PollColorClassSignal(state, server, local.signal_flags);
    local.last_poll_time = now;
  }
  local.signal_flags.resize(state.raypath_color.size(), 1);
  return local.signal_flags;
}

void GetColorClassSignalCacheKeysForTest(LUMICE_Server** server_out, uint64_t* epoch_out, size_t* flags_size_out,
                                         float* last_poll_time_out) {
  const auto& local = GetLocalState();
  if (server_out != nullptr) {
    *server_out = local.last_server;
  }
  if (epoch_out != nullptr) {
    *epoch_out = local.last_committed_epoch;
  }
  if (flags_size_out != nullptr) {
    *flags_size_out = local.signal_flags.size();
  }
  if (last_poll_time_out != nullptr) {
    *last_poll_time_out = local.last_poll_time;
  }
}

void ResetColorClassSignalCache() {
  ResetAssignmentSamples();
  auto& local = GetLocalState();
  local.signal_flags.clear();
  local.last_poll_time = -1000.0f;
  local.last_server = nullptr;
  local.last_committed_epoch = 0;
}

void ResetColorWindowView() {
  ResetColorsWorkspace();
  auto& local = GetLocalState();
  local.shell = {};
  local.cards = {};
  local.selected.reset();
}

namespace {
using components::Command;

std::optional<int> Select(const char* id, const std::string& preview, const std::vector<std::string>& captions,
                          float width) {
  std::vector<std::string> keys;
  keys.reserve(captions.size());
  for (size_t i = 0; i < captions.size(); ++i) {
    keys.push_back(std::to_string(i));
  }
  std::vector<Command> choices;
  for (size_t i = 0; i < captions.size(); ++i) {
    choices.push_back({ keys[i].c_str(), captions[i].c_str() });
  }
  return components::DrawSelector(id, preview.c_str(), { choices.data(), choices.size() }, UiPx(width));
}

void RenderImport(GuiState& state, ColorClassPresenter& presenter) {
  const auto placements = CollectPlacementsWithFilter(state);
  std::vector<std::string> labels, keys;
  for (size_t i = 0; i < placements.size(); ++i) {
    const auto& p = placements[i];
    const auto& filter = state.filters[p.filter_id];
    labels.push_back("L" + std::to_string(DisplayLayerNumber(p.layer_idx)) + " · " +
                     FormatCrystalIdentity(state, p.crystal_pool_id) + " · " +
                     (filter.name.empty() ? "filter" : filter.name));
    keys.push_back(std::to_string(i));
  }
  std::vector<Command> choices;
  for (size_t i = 0; i < labels.size(); ++i) {
    choices.push_back({ keys[i].c_str(), labels[i].c_str() });
  }
  if (auto choice = components::DrawSelector("import", ICON_FA_FILE_IMPORT " Import from filter",
                                             { choices.data(), choices.size() }, UiPx(200), !placements.empty(),
                                             "No entries with a filter in the scene.")) {
    int skipped = 0;
    GetLocalState().selected = presenter.ImportFilter(placements[static_cast<size_t>(*choice)], skipped);
    if (skipped) {
      AppendLoadNotice(
          std::to_string(skipped) +
          " composite filter row(s) skipped: color predicates are single-atom; use Combine all across refs.");
    }
  }
}

void RenderRef(GuiState& state, ColorClassPresenter& presenter, ColorClassRefConfig& ref, size_t index, bool& remove) {
  const auto key = std::to_string(index);
  ImGui::PushID(key.c_str());
  std::vector<std::string> layers;
  for (size_t i = 0; i < state.layers.size(); ++i) {
    layers.push_back("Layer " + std::to_string(DisplayLayerNumber(i)));
  }
  const auto resolution = ResolveColorRef(state, ref);
  if (auto layer = Select("layer", FormatColorRefLayerLabel(state, ref), layers, 130)) {
    presenter.SetRefLayer(ref, *layer);
  }
  if (resolution == ColorRefResolution::kLayerMissing) {
    components::ItemTooltip("This layer no longer exists. Pick a layer to repair the reference.");
  }
  ImGui::SameLine();
  const auto pools = CrystalPoolsInLayer(state, ref.layer_idx);
  std::vector<std::string> crystals;
  for (int pool : pools) {
    crystals.push_back(FormatCrystalIdentity(state, pool));
  }
  if (auto crystal = Select("crystal", FormatColorRefCrystalLabel(state, ref), crystals, 230)) {
    ref.crystal_pool_id = pools[static_cast<size_t>(*crystal)];
  }
  if (resolution == ColorRefResolution::kCrystalNotInLayer) {
    components::ItemTooltip("This crystal is not placed in the layer. Pick one to repair the reference.");
  }
  ImGui::SameLine();
  const Command whole{ "whole", "whole", nullptr, true, nullptr, Command::Role::kToggle, ref.match_all };
  if (components::DrawCommands("", { &whole, 1 })) {
    SetRefMatchAll(ref, !ref.match_all);
  }
  ImGui::SameLine();
  Command del{ "ref_del", ICON_FA_XMARK };
  del.tone = components::CommandLayout::Tone::kStop;
  remove = components::DrawCommands("", { &del, 1 }).has_value();

  char text[256];
  std::snprintf(text, sizeof(text), "%s", ref.predicate_text.c_str());
  components::ValidatedTextSpec spec;
  spec.hint = "3-5, entry:2, exit:4, len:2-3";
  spec.input_id = "##pred";
  spec.enabled = !ref.match_all;
  spec.action_width = 28;
  spec.trailing_action = [] {
    InfoIcon("predicate_help",
             "Single atom only: no ';' OR / '&' AND. Add another ref and use Combine for those.\n"
             "Whole freezes the predicate and symmetry without discarding either.");
  };
  spec.draft_error = [](const char* value) {
    const auto result = ValidateSingleAtomText(value);
    return result.state == LUMICE_RAYPATH_VALID ? std::string{} :
           result.message.empty()               ? std::string("Incomplete predicate") :
                                                  result.message;
  };
  if (components::DrawValidatedText("predicate", text, sizeof(text), spec).edited) {
    ColorClassPresenter::SetPredicate(ref, text);
  }
  SymmetryAvailability avail{ 1, true, false, false };
  if (state.crystals.Contains(ref.crystal_pool_id)) {
    avail = SymmetryAvailabilityFor(state.crystals[ref.crystal_pool_id]);
  }
  RenderSymmetryCheckboxes(ref.sym_p, ref.sym_b, ref.sym_d, avail, SymmetryCheckboxMeaning::kFilterLabel, "color_ref",
                           IsRefSymmetryEditable(ref));
  ImGui::PopID();
}

void RenderClassEditor(GuiState& state, ColorClassPresenter& presenter, size_t physical) {
  // Match the card's physical identity, not its display rank, for the whole editing transaction.
  const std::string editor_id = "class_editor_" + std::to_string(physical);
  ImGui::PushID(editor_id.c_str());
  auto& cls = state.raypath_color[physical];
  ImGui::Separator();
  if (auto color = components::DrawColorField("class_color", { cls.color[0], cls.color[1], cls.color[2] })) {
    std::copy(color->begin(), color->end(), cls.color);
  }
  ImGui::SameLine();
  ImGui::TextUnformatted("Class members");
  if (auto combine =
          Select("combine", cls.combine == LUMICE_COLOR_COMBINE_ALL ? "all" : "any", { "any", "all" }, 100)) {
    ColorClassPresenter::SetCombine(cls, *combine);
  }
  InfoIcon("combine_help", "any: match at least one ref (OR). all: match every ref (AND).");
  std::optional<size_t> pending_delete;
  for (size_t i = 0; i < cls.match.size(); ++i) {
    bool remove = false;
    RenderRef(state, presenter, cls.match[i], i, remove);
    if (remove) {
      pending_delete = i;
    }
    ImGui::Separator();
  }
  if (pending_delete) {
    ColorClassPresenter::DeleteRef(cls, *pending_delete);
  }
  const Command add{ "add_ref", ICON_FA_PLUS " Add Ref" };
  if (components::DrawCommands("", { &add, 1 })) {
    presenter.AddRef(cls);
  }
  ImGui::PopID();
}

void RenderLegacyBody(GuiState& state, LUMICE_Server* server) {
  ImGui::TextDisabled("Legacy colors: multiple matches, no natural layer");
  if (state.server_session_is_analysis)
    ImGui::TextUnformatted(kColorsAfterAnalyze);
  ColorClassPresenter presenter(state);
  auto& local = GetLocalState();
  const auto signals = RefreshColorClassSignals(state, server);
  if (auto mode =
          Select("mode",
                 std::vector<std::string>{ "dominant", "additive",
                                           "painter" }[static_cast<size_t>(std::clamp(state.raypath_color_mode, 0, 2))],
                 { "dominant", "additive", "painter" }, 120)) {
    state.raypath_color_mode = *mode;
  }
  InfoIcon("mode_help", "dominant: brightest class wins. additive: colors sum. painter: highest-priority class wins.");
  ImGui::SameLine();
  RenderImport(state, presenter);
  Command commands[]{ { "add_class", ICON_FA_PLUS " Add Class" },
                      { "clear", ICON_FA_TRASH " Remove All", nullptr, !state.raypath_color.empty(),
                        "No classes to remove." } };
  commands[1].tone = components::CommandLayout::Tone::kStop;
  if (auto action = components::DrawCommands("classes_toolbar", { commands, 2 })) {
    if (*action == "add_class") {
      local.selected = presenter.AddClass();
    } else {
      presenter.ClearClasses();
      local.selected.reset();
    }
  }
  const bool empty = NoVisibleMatchedColorClass(state, signals);
  const char* reason = ColorsDisabledReason(state, empty);
  const Command enable{
    "enable", "Enable colors", nullptr, !reason, reason, Command::Role::kToggle, state.last_uploaded_as_composite
  };
  ImGui::SameLine();
  if (components::DrawCommands("", { &enable, 1 })) {
    ToggleCompositePreview(state);
  }
  ImGui::Separator();

  const auto order = ColorClassDisplayOrder(state);
  std::vector<std::string> summaries;
  std::vector<std::array<Command, 4>> actions;
  summaries.reserve(order.size());
  actions.reserve(order.size());
  const bool any_solo = AnySolo(state.raypath_color);
  const float eye_width = ToolbarGroupButtonWidth({ ICON_FA_EYE, ICON_FA_EYE_SLASH });
  for (size_t rank = 0; rank < order.size(); ++rank) {
    const size_t physical = order[rank];
    const auto& cls = state.raypath_color[physical];
    summaries.push_back(BuildClassSummary(state, cls));
    actions.push_back(
        { Command{ "eye", EffectiveVisible(cls, any_solo) ? ICON_FA_EYE : ICON_FA_EYE_SLASH },
          Command{ "up", ICON_FA_ARROW_UP, nullptr, rank > 0, "Already highest priority." },
          Command{ "down", ICON_FA_ARROW_DOWN, nullptr, rank + 1 < order.size(), "Already lowest priority." },
          Command{ "delete", ICON_FA_XMARK } });
    auto& row = actions.back();
    row[0].alternate_key = "solo";
    row[0].slot_width = eye_width;
    row[0].notice = "Click: show/hide. Alt+Click: solo this class; Alt+Click again restores per-class visibility.";
    row[1].notice = "Raise priority (without moving physical server lanes).";
    row[2].notice = "Lower priority.";
    row[3].tone = components::CommandLayout::Tone::kStop;
  }
  std::vector<components::Card> cards;
  for (size_t i = 0; i < order.size(); ++i) {
    const size_t physical = order[i];
    const bool unmatched =
        physical < signals.size() && !state.raypath_color[physical].match.empty() && !signals[physical];
    cards.push_back({ physical,
                      summaries[i].c_str(),
                      unmatched ? "No rays matched this class" : "",
                      "",
                      true,
                      { actions[i].data(), actions[i].size() } });
  }
  if (!local.selected || *local.selected >= state.raypath_color.size()) {
    local.selected = order.empty() ? std::nullopt : std::optional<size_t>(order.front());
  }
  components::CardListSpec spec;
  spec.mode = components::CardMode::kReorderable;
  spec.height = 56;
  spec.selected = local.selected;
  spec.thumbnail_width = 28;
  spec.thumbnail = [&](const components::Card& card, components::CanvasRect rect) {
    const auto& color = state.raypath_color[card.id].color;
    ImGui::GetWindowDrawList()->AddRectFilled(rect.min, rect.max,
                                              ImGui::GetColorU32(ImVec4(color[0], color[1], color[2], 1)), UiPx(3));
  };
  const auto edit = components::DrawCardList("classes", { cards.data(), cards.size() }, spec, local.cards);
  if (edit.selected) {
    local.selected = *edit.selected;
  }
  if (edit.reorder) {
    presenter.InsertPriority(edit.reorder->from_id, edit.reorder->to_id, edit.reorder->insert_after);
  }
  if (edit.action) {
    const auto physical = static_cast<size_t>(edit.action->id);
    const auto& command = edit.action->command;
    if (command == "eye" || command == "solo") {
      HandleEyeClick(state.raypath_color, physical, command == "solo");
    } else if (command == "up" || command == "down") {
      presenter.MovePriority(physical, command == "up" ? -1 : 1);
    } else if (command == "delete") {
      presenter.DeleteClass(physical);
      local.selected.reset();
    }
  }
  if (local.selected && *local.selected < state.raypath_color.size()) {
    RenderClassEditor(state, presenter, *local.selected);
  }
}
}  // namespace

void RenderColorWindow(GuiState& state, LUMICE_Server* server) {
  components::WindowSpec spec;
  spec.default_size = { 720, 480 };
  spec.min_size = { 560, 260 };
  spec.flags = ImGuiWindowFlags_NoCollapse;
  components::DrawFloatingWindow(ICON_FA_PALETTE " Colors", ICON_FA_PALETTE " Colors", &state.color_window_open, spec,
                                 GetLocalState().shell, [&] {
                                   if (state.LegacyColors())
                                     RenderLegacyBody(state, server);
                                   else
                                     RenderColorsWorkspace(state);
                                 });
}

}  // namespace lumice::gui
