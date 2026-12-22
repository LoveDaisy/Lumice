#include "gui/defaults_panel.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "gui/app.hpp"
#include "gui/components/controls.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/edit_modals.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/theme.hpp"
#include "gui/user_defaults.hpp"
#include "presenter/defaults_presenter.hpp"

namespace lumice::gui {
namespace {
DefaultsPresenter model;
components::ModalDialogQueue dialogs;
char search[256]{};
int filter = 0;
bool presets_open = false;
bool settings_open = true;
bool external_edit = false;
std::string status;
std::array<int, 3> wedge{ 1, 0, 1 };
struct WedgeEditDraft {
  size_t index;
  WedgeMillerTriple value;
};
std::optional<WedgeEditDraft> wedge_edit;
bool wedge_edit_drawn = false;

using components::Command;
using components::RowCells;
using components::Rows;

bool Toggle(const char* id, const char* caption, bool value) {
  const Command command{ id, caption, nullptr, true, nullptr, Command::Role::kToggle, value };
  return components::DrawCommands(id, { &command, 1 }).has_value();
}
std::optional<int> Select(const char* id, int value, const char* const* names, int count) {
  std::vector<Command> choices;
  for (int i = 0; i < count; ++i) {
    choices.push_back({ names[i], names[i], nullptr, true, nullptr, Command::Role::kChoice, i == value });
  }
  return components::DrawSelector(id, value >= 0 && value < count ? names[value] : "Custom",
                                  { choices.data(), choices.size() }, ImGui::GetContentRegionAvail().x);
}
std::optional<float> Number(const char* id, const char* label, float value, float low = -FLT_MAX, float high = FLT_MAX,
                            const char* format = "%.7g") {
  return components::DrawDomainScalar(id,
                                      { label,
                                        low,
                                        high,
                                        format,
                                        SliderScale::kLinear,
                                        true,
                                        nullptr,
                                        nullptr,
                                        { components::LabelPlacement::kLeading },
                                        true },
                                      value);
}

void AppPreferences(const GuiState& state) {
  auto& doc = model.Working();
  ImGui::TextUnformatted("Application preferences");
  const bool gpu = ReadUseGpuBackendFromDoc(doc).value_or(GuiState{}.use_gpu_backend);
  if (Toggle("defaults_app_use_gpu", "New documents use GPU", gpu)) {
    WriteUseGpuBackendToDoc(doc, !gpu);
  }
  if (auto workers = components::DrawDomainInt("defaults_app_worker_count", "Simulation workers (0 = auto)",
                                               ReadWorkerCountFromDoc(doc).value_or(0), 0, INT_MAX)) {
    WriteWorkerCountToDoc(doc, *workers);
  }
  const char* scale_names[]{ "75%", "100%", "125%", "150%", "200%" };
  const float scale = ReadUiScaleMultiplierFromDoc(doc).value_or(kFactoryUiScaleMultiplier);
  int scale_index = 1;
  for (int i = 0; i < kAllowedUiScaleMultiplierCount; ++i) {
    if (scale == kAllowedUiScaleMultipliers[i])
      scale_index = i;
  }
  ImGui::TextUnformatted("UI scale");
  if (auto edit = Select("defaults_app_ui_scale", scale_index, scale_names, kAllowedUiScaleMultiplierCount)) {
    WriteUiScaleMultiplierToDoc(doc, kAllowedUiScaleMultipliers[*edit]);
    SetUiScaleMultiplierImmediate(kAllowedUiScaleMultipliers[*edit]);
  }
  ImGui::TextUnformatted("Lamp main panel startup coordinates");
  if (auto edit = Select("defaults_app_lamp_coordinates", static_cast<int>(ReadLampMainCoordinatesFromDoc(doc)),
                         kLampCoordinateModeNames, 2)) {
    WriteLampMainCoordinatesToDoc(doc, static_cast<LampCoordinateMode>(*edit));
  }
  ImGui::TextUnformatted("Lamp Scene startup coordinates");
  if (auto edit = Select("defaults_app_lamp_scene_coordinates", static_cast<int>(ReadLampSceneCoordinatesFromDoc(doc)),
                         kLampCoordinateModeNames, 2)) {
    WriteLampSceneCoordinatesToDoc(doc, static_cast<LampCoordinateMode>(*edit));
  }
  ImGui::TextUnformatted("Entry Edit startup style");
  const auto stored_style = ReadEntryEditPreviewStyleFromDoc(doc);
  const int style = stored_style.value_or(static_cast<int>(CrystalStyle::kHiddenLine));
  if (auto edit = Select("defaults_app_preview_style", style, kCrystalStyleNames, kCrystalStyleCount)) {
    WriteEntryEditPreviewStyleToDoc(doc, *edit);
  }
  const Command factory{ "defaults_app_preview_factory", "Factory preview style" };
  if (components::DrawCommands("app_factory", { &factory, 1 }))
    EraseEntryEditPreviewStyleFromDoc(doc);
  ImGui::TextDisabled("%s startup style; this window: GPU %s, %d workers, UI %d%%, preview %s.",
                      stored_style ? "Custom" : "Factory", state.use_gpu_backend ? "on" : "off", state.worker_count,
                      static_cast<int>(std::lround(g_ui_scale_multiplier * 100)),
                      kCrystalStyleNames[state.entry_edit_preview_style]);
}

void PublishWedgeEdit() {
  if (!wedge_edit)
    return;
  status = model.WedgeRefusal(wedge_edit->index, wedge_edit->value);
  model.SetWedge(wedge_edit->index, wedge_edit->value);
}

void PresetLibrary() {
  ImGui::TextWrapped(
      "Retune the library used for new crystals. Save keeps these presets; restoring a preset affects only it.");
  for (const auto& entry : kAxisPresets) {
    if (!entry.override_json_name)
      continue;
    const std::string id = std::string("preset_") + entry.label;
    const bool has_override = model.HasPresetOverride(entry.id);
    const std::string title = std::string(entry.label) + (has_override ? " (mine)" : "");
    if (!components::DrawDisclosure(id.c_str(), title.c_str()))
      continue;
    ImGui::PushID(static_cast<int>(entry.id));
    const components::Column columns[]{ { "axis", "Axis" }, { "type", "Type" }, { "mean", "Mean" }, { "std", "Std" } };
    components::DrawRecords("preset_table", { columns, 4 }, {}, [&](RowCells& rows) {
      const char* axes[]{ "Zenith", "Azimuth", "Roll" };
      for (int i = 0; i < kAxisSlotCount; ++i) {
        const auto slot = static_cast<AxisSlot>(i);
        const auto dist = model.PresetDist(entry, slot);
        rows.Row(axes[i], [&](RowCells& row) {
          row.Text("axis", axes[i]);
          row.Cell("type", [&] {
            const char* names[static_cast<int>(AxisDistType::kCount)];
            for (int j = 0; j < static_cast<int>(AxisDistType::kCount); ++j)
              names[j] = AxisDistTypeLabel(static_cast<AxisDistType>(j));
            if (auto edit =
                    Select("type", static_cast<int>(dist.type), names, static_cast<int>(AxisDistType::kCount))) {
              WriteAxisPresetTypeToDoc(model.Working(), entry.id, slot, static_cast<AxisDistType>(*edit));
            }
          });
          auto face = [&](const char* key, float value, bool mean) {
            row.Cell(key, [&] {
              char format[16];
              std::snprintf(format, sizeof(format), "%%.%dg", RoundTripPrecisionForAxisPresetFloat(value));
              if (auto edit = Number(key, "", value, -FLT_MAX, FLT_MAX, format)) {
                if (mean)
                  WriteAxisPresetMeanToDoc(model.Working(), entry.id, slot, *edit);
                else
                  WriteAxisPresetStdToDoc(model.Working(), entry.id, slot, *edit);
              }
            });
          };
          face("mean", dist.mean, true);
          face("std", dist.std, false);
        });
      }
    });
    const Command restore{ "restore", "Restore factory preset", nullptr, has_override,
                           "This preset already uses factory values." };
    if (components::DrawCommands("preset_restore", { &restore, 1 }))
      EraseAxisPresetOverridesFromDoc(model.Working(), entry.id);
    ImGui::PopID();
  }
  ImGui::Separator();
  ImGui::TextUnformatted("Wedge presets");
  auto saved = ReadWedgePresetsFromDoc(model.Working());
  int remove = -1;
  for (size_t i = 0; i < saved.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    auto& triple = saved[i];
    const auto feedback = EvaluateCustomWedgeInput(triple.h, triple.k, triple.l);
    const auto label = feedback.can_apply ? FormatWedgePresetLabel(triple.h, triple.l, feedback.angle_deg) :
                                            FormatMillerIndices(triple.h, triple.k, triple.l);
    ImGui::TextUnformatted(label.c_str());
    if (!feedback.can_apply)
      components::ItemTooltip(feedback.message.c_str());
    const Command remove_command{ "delete", "Delete" };
    components::DrawPopupMenu("edit_wedge", "Edit indices", [&] {
      wedge_edit_drawn = true;
      if (!wedge_edit || wedge_edit->index != i)
        wedge_edit = WedgeEditDraft{ i, triple };
      auto& pending = wedge_edit->value;
      bool committed = false;
      int* indices[]{ &pending.h, &pending.k, &pending.l };
      const char* labels[]{ "h", "k", "l" };
      for (int j = 0; j < 3; ++j) {
        bool ended = false;
        if (auto value = components::DrawDomainInt(labels[j], labels[j], *indices[j], INT_MIN, INT_MAX, &ended)) {
          *indices[j] = *value;
        }
        committed = committed || ended;
      }
      if (committed)
        PublishWedgeEdit();
    });
    if (auto action = components::DrawCommands("wedge_row", { &remove_command, 1 }))
      remove = static_cast<int>(i);
    ImGui::PopID();
  }
  if (remove >= 0) {
    wedge_edit.reset();
    auto next = ReadWedgePresetsFromDoc(model.Working());
    next.erase(next.begin() + remove);
    WriteWedgePresetsToDoc(model.Working(), next);
  }
  const char* labels[]{ "h", "k", "l" };
  for (int i = 0; i < 3; ++i) {
    if (auto edit = components::DrawDomainInt(labels[i], labels[i], wedge[i], INT_MIN, INT_MAX))
      wedge[i] = *edit;
  }
  const int h = wedge[0], k = wedge[1], l = wedge[2];
  const auto feedback = EvaluateCustomWedgeInput(h, k, l);
  const WedgeMillerTriple candidate{ h, k, l };
  const auto refusal = model.WedgeRefusal(std::nullopt, candidate);
  const Command add{ "wedge_preset_add", "Add preset", nullptr, refusal.empty(), refusal.c_str() };
  if (components::DrawCommands("wedge_add", { &add, 1 }))
    model.SetWedge(std::nullopt, candidate);

  if (!feedback.can_apply)
    ImGui::TextWrapped("%s", feedback.message.c_str());
  else
    ImGui::TextUnformatted(FormatWedgePresetLabel(h, l, feedback.angle_deg).c_str());
}

void SettingsTable(GuiState& state) {
  components::DrawSearchField("defaults_search", search, sizeof(search), ImGui::GetContentRegionAvail().x);
  const Command filters[]{
    { "all", "All", nullptr, true, nullptr, Command::Role::kChoice, filter == 0 },
    { "differs", "Differs from factory", nullptr, true, nullptr, Command::Role::kChoice, filter == 1 },
    { "edited", "Edited this session", nullptr, true, nullptr, Command::Role::kChoice, filter == 2 }
  };
  if (auto edit = components::DrawCommands("filters", { filters, 3 }))
    filter = *edit == "all" ? 0 : *edit == "differs" ? 1 : 2;
  const components::Column columns[]{ { "key", "Setting" },
                                      { "current", "Current value" },
                                      { "origin", "Origin value" },
                                      { "source", "Source", ImGuiTableColumnFlags_WidthFixed, 68 },
                                      { "note", "Note", ImGuiTableColumnFlags_WidthFixed, 40 },
                                      { "adopt", "Keep", ImGuiTableColumnFlags_WidthFixed, 55 } };
  bool refresh = false;
  components::TableLayout table_layout;
  table_layout.scroll_height = std::max(UiPx(100), ImGui::GetContentRegionAvail().y) / CurrentUiScale();
  components::DrawRecords("##defaults_settings_table", { columns, 6 }, table_layout, [&](RowCells& rows) {
    for (const auto& diff : model.Rows()) {
      if (search[0] && diff.key_path.find(search) == std::string::npos)
        continue;
      const auto* schema = FindFieldSchema(diff.key_path);
      const auto shown = schema && schema->read_float ? nlohmann::json(schema->ReadFloat(state)) : diff.current_value;
      const auto factory =
          schema && schema->read_float ? nlohmann::json(schema->ReadFloat(SceneDocument{})) : diff.factory_value;
      if (filter == 1 && shown == factory)
        continue;
      if (filter == 2 && !model.MembershipEdited(diff.key_path))
        continue;
      rows.Row(diff.key_path.c_str(), [&](RowCells& row) {
        row.Text("key", diff.key_path.c_str());
        row.Cell("current", [&] {
          if (const auto* editor = FindFieldEditor(diff.key_path)) {
            if (editor->Render(state, "value")) {
              model.SetChecked(diff.key_path, true);
              if ((diff.key_path == "sun.spectrum" || diff.key_path == "sun.custom_spectrum" ||
                   diff.key_path == "lamp.spectrum" || diff.key_path == "lamp.custom_spectrum") &&
                  ActiveSpectrum(state).spectrum_index == kCustomSpectrumIndex) {
                const std::string prefix = state.use_lamp ? "lamp." : "sun.";
                model.SetChecked(prefix + "spectrum", true);
                model.SetChecked(prefix + "custom_spectrum", true);
              }
              refresh = true;
            }
          } else
            ImGui::TextDisabled("%s", FormatDiffValue(diff.current_value).c_str());
        });
        row.Text("origin", FormatDiffValue(factory).c_str());
        row.Text("source", diff.has_saved_override ? "Mine" : "Factory");
        row.Cell("note", [&] {
          if (model.ValueEdited(diff))
            ImGui::TextUnformatted("Edited");
          for (const auto& warning : diff.warnings) {
            ImGui::TextUnformatted("!");
            components::ItemTooltip(warning.c_str());
          }
          const auto* field = FindFieldEditor(diff.key_path);
          if (!field || !shown.is_number())
            return;
          const auto domain = field->Constraint(state);
          if (domain.enabled && domain.has_numeric_domain &&
              (shown.get<double>() < domain.min_value || shown.get<double>() > domain.max_value)) {
            ImGui::TextUnformatted("!");
            components::ItemTooltip(
                "Loaded value is outside this field's domain. Edit it to restore the allowed range.");
          }
        });
        row.Cell("adopt", [&] {
          if (Toggle("adopt", "Keep", model.Checked(diff.key_path)))
            model.SetChecked(diff.key_path, !model.Checked(diff.key_path));
        });
      });
    }
  });
  if (refresh)
    model.Refresh(state);
}
}  // namespace

void OpenDefaultsPanel(GuiState& state, DefaultsPanelSection initial_section) {
  state.settings_circle_editors = {};
  wedge_edit.reset();
  model.Open(state, ReadActiveOverlayDoc());
  search[0] = 0;
  filter = 0;
  status.clear();
  presets_open = initial_section == DefaultsPanelSection::kPresets;
  settings_open = !presets_open;
  state.defaults_panel_open = true;
  dialogs.Clear();
  components::WindowSpec spec;
  spec.default_size = { kDefaultsPanelWidth, kDefaultsPanelDefaultHeight };
  spec.min_size = { kDefaultsPanelWidth, kDefaultsPanelMinHeight };
  spec.fixed_width = true;
  components::ModalDialog dialog{ 1, components::ModalKind::kCustom, "Settings", "" };
  dialog.window = spec;
  dialogs.Push(std::move(dialog));
}

void RenderDefaultsPanel(GuiState& state) {
  if (!state.defaults_panel_open) {
    wedge_edit.reset();
    dialogs.Clear();
    components::DrawModalDialog("Defaults", dialogs);
    return;
  }
  if (external_edit) {
    model.SetChecked("bg_path", true);
    model.Refresh(state);
    external_edit = false;
  }
  wedge_edit_drawn = false;
  const auto result =
      components::DrawModalDialog("Defaults", dialogs, [&](const auto&) -> std::optional<components::ModalOutcome> {
        ImGui::TextWrapped(
            "Choose your defaults. Save keeps checked current values. Closing discards unsaved defaults, not document "
            "edits.");
        const float body_height = std::max(100.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() -
                                                       ImGui::GetTextLineHeight() * 2 - UiPx(20));
        ImGui::BeginChild("defaults_body", { 0, body_height });
        AppPreferences(state);
        ImGui::Separator();
        if (Toggle("defaults_presets", "Presets", presets_open))
          presets_open = !presets_open;
        if (presets_open)
          PresetLibrary();
        ImGui::Separator();
        if (Toggle("defaults_settings", "Settings", settings_open))
          settings_open = !settings_open;
        if (settings_open)
          SettingsTable(state);
        ImGui::EndChild();
        if (!wedge_edit_drawn) {
          PublishWedgeEdit();
          wedge_edit.reset();
        }
        ImGui::Separator();
        ImGui::TextWrapped("%s", status.c_str());
        const Command commands[]{ { "defaults_save", "Save as my defaults" },
                                  { "defaults_close", "Close" },
                                  { "defaults_reset_all", "Reset all my defaults" } };
        if (auto action = components::DrawCommands("defaults_actions", { commands, 3 })) {
          if (*action == "defaults_close")
            return components::ModalOutcome::kCancelled;
          if (*action == "defaults_save")
            status = model.Commit(state) ? "Defaults saved." : "Could not save defaults. Pending edits were kept.";
          else {
            model.ResetRows();
            status = "Press Save to reset settings. Presets and application preferences are unchanged.";
          }
        }
        return std::nullopt;
      });
  if (!wedge_edit_drawn || result)
    wedge_edit.reset();
  if (result)
    state.defaults_panel_open = false;
}
void ResetDefaultsPanelTestState() {
  SetLampMainCoordinates(LampCoordinateMode::kGround);
  SetLampSceneCoordinates(LampCoordinateMode::kGround);
  components::ResetWindowLayout(kDefaultsPanelTitle, { kDefaultsPanelWidth, kDefaultsPanelDefaultHeight });
  dialogs.Clear();
  model = {};
  search[0] = 0;
  filter = 0;
  status.clear();
  external_edit = false;
  wedge = { 1, 0, 1 };
  wedge_edit.reset();
  wedge_edit_drawn = false;
}
void NotifyDefaultsBackgroundAdopted() {
  external_edit = true;
}
}  // namespace lumice::gui
