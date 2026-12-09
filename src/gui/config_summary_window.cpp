#include "gui/config_summary_window.hpp"

#include <string>
#include <vector>

#include "gui/components/controls.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/config_summary.hpp"
#include "gui/copyable_text.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"

namespace lumice::gui {
namespace {
components::FloatingWindowState window;
void DrawGroup(const ConfigSummaryGroup& group, size_t index) {
  ImGui::TextUnformatted(group.title.c_str());
  ImGui::Separator();
  const components::Column columns[]{ { "label", "", ImGuiTableColumnFlags_WidthFixed, 170 }, { "value", "" } };
  const std::string id = "summary_group_" + std::to_string(index);
  components::DrawRecords(id.c_str(), { columns, 2 }, { false }, [&](components::RowCells& rows) {
    for (size_t i = 0; i < group.fields.size(); ++i) {
      const auto& field = group.fields[i];
      rows.Row(std::to_string(i).c_str(), [&](components::RowCells& row) {
        row.Text("label", field.label.c_str());
        row.Text("value", field.value.c_str());
      });
    }
  });
  ImGui::Spacing();
}
void DrawDocumentTable(const char* id, const ConfigSummaryTable& table) {
  if (table.rows.empty())
    return;
  std::vector<components::Column> columns;
  for (const auto& column : table.columns) {
    const bool stretch = column == "Crystal" || column == "Filter";
    columns.push_back({ column.c_str(), column.c_str(),
                        stretch ? ImGuiTableColumnFlags_WidthStretch : ImGuiTableColumnFlags_WidthFixed });
  }
  components::DrawRecords(id, { columns.data(), columns.size() }, {}, [&](components::RowCells& rows) {
    for (size_t i = 0; i < table.rows.size(); ++i) {
      const auto& record = table.rows[i];
      rows.Row(std::to_string(i).c_str(), [&](components::RowCells& row) {
        for (size_t c = 0; c < record.cells.size(); ++c) {
          row.Cell(table.columns[c].c_str(), [&] {
            ImGui::TextUnformatted(record.cells[c].c_str());
            if (static_cast<int>(c) == record.badge_cell && !record.badge_tooltip.empty()) {
              ImGui::SameLine();
              ImGui::TextUnformatted("!");
              components::ItemTooltip(record.badge_tooltip.c_str());
            }
          });
        }
      });
    }
  });
}
}  // namespace
void RenderConfigSummaryWindow(GuiState& state) {
  if (!state.config_summary_window_open)
    return;
  components::WindowSpec spec;
  spec.default_size = { 1200, 700 };
  spec.min_size = { 1200, 150 };
  spec.fixed_width = true;
  spec.height_follows_content = true;
  spec.max_height = 900;
  components::DrawFloatingWindow("ConfigSummary", "Summary", &state.config_summary_window_open, spec, window, [&] {
    const auto summary = BuildConfigSummary(state);
    ImGui::TextDisabled("Lumice %s", summary.version.c_str());
    const components::Command copy{ "copy_text", "Copy as text" };
    if (components::DrawCommands("summary_commands", { &copy, 1 }))
      CopyTextToClipboard(FormatConfigSummaryAsText(summary));
    ImGui::BeginChild("summary_settings", { UiPx(380), 0 },
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
    for (size_t i = 0; i < summary.settings.size(); ++i)
      DrawGroup(summary.settings[i], i);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("summary_document", { 0, 0 }, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
    for (size_t i = 0; i < summary.document.size(); ++i) {
      const auto& layer = summary.document[i];
      ImGui::TextUnformatted(layer.heading.c_str());
      ImGui::Separator();
      DrawDocumentTable(("##summary_crystals_" + std::to_string(i)).c_str(), layer.crystals);
      DrawDocumentTable(("##summary_shape_" + std::to_string(i)).c_str(), layer.shape);
      ImGui::Spacing();
    }
    if (!summary.document.empty())
      ImGui::TextDisabled("%s", DistributionLegend().c_str());
    ImGui::EndChild();
  });
}
void ResetConfigSummaryWindowTestState() {
  window = {};
}
}  // namespace lumice::gui
