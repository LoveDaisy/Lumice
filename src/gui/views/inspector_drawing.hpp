#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include "gui/theme.hpp"
#include "gui/views/path_inspector.hpp"

namespace lumice::gui::views {
namespace comp = components;
constexpr double kInspectorPi = 3.14159265358979323846;
// Fixed scientific comparison colors, not success/warning states. Identity is also
// explicit in headings, n labels and readout tables; no color-only refusal signal.
constexpr ImU32 kComparisonBlue = IM_COL32(51, 140, 237, 255);
constexpr ImU32 kComparisonOrange = IM_COL32(231, 102, 36, 255);
inline ImVec2 Plus(ImVec2 a, ImVec2 b) {
  return ImVec2(a.x + b.x, a.y + b.y);
}
inline float Width(comp::CanvasRect rect) {
  return rect.max.x - rect.min.x;
}
inline float Height(comp::CanvasRect rect) {
  return rect.max.y - rect.min.y;
}
inline bool Finite(ImVec2 point) {
  return std::isfinite(point.x) && std::isfinite(point.y);
}
inline bool Contains(comp::CanvasRect rect, ImVec2 point) {
  return point.x >= rect.min.x && point.x <= rect.max.x && point.y >= rect.min.y && point.y <= rect.max.y;
}
inline std::string Number(double value, const char* unit = "") {
  if (std::isnan(value)) {
    return "unavailable";
  }
  if (std::isinf(value)) {
    return value < 0 ? "-inf" : "+inf";
  }
  char buffer[96];
  std::snprintf(buffer, sizeof(buffer), "%.6g%s", value, unit);
  return buffer;
}
inline InspectorEdit ModeEdit(InspectorEdit::Kind kind, int index) {
  InspectorEdit edit;
  edit.kind = kind;
  edit.index = index;
  return edit;
}
inline void Toggle(const char* key, const char* caption, bool value, InspectorEdit::Kind kind, InspectorEdits& edits) {
  const comp::Command command{ key, caption, nullptr, true, nullptr, comp::Command::Role::kAction };
  const std::string shown = std::string(value ? "[on] " : "[off] ") + caption;
  auto item = command;
  item.caption = shown.c_str();
  if (comp::DrawCommands(key, { &item, 1 })) {
    auto edit = ModeEdit(kind, 0);
    edit.enabled = !value;
    edits.push_back(edit);
  }
}
inline comp::CanvasRect Canvas(const char* title, float reserved_height = 0) {
  ImGui::TextUnformatted(title);
  const auto origin = ImGui::GetCursorScreenPos();
  const auto available = ImGui::GetContentRegionAvail();
  return { origin,
           Plus(origin, ImVec2(std::max(UiPx(32), available.x), std::max(UiPx(32), available.y - reserved_height))) };
}
inline void CanvasBackground(comp::CanvasRect rect) {
  auto* ink = ImGui::GetWindowDrawList();
  ink->AddRectFilled(rect.min, rect.max, ImGui::GetColorU32(ImGuiCol_FrameBg));
  ink->AddRect(rect.min, rect.max, ImGui::GetColorU32(ImGuiCol_Border));
}
inline void CanvasText(comp::CanvasRect rect, const std::string& text, float offset_y = 8) {
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  ink->AddText(nullptr, 0, Plus(rect.min, ImVec2(UiPx(8), UiPx(offset_y))), ImGui::GetColorU32(ImGuiCol_Text),
               text.c_str(), nullptr, std::max(1.0f, Width(rect) - UiPx(16)));
  ink->PopClipRect();
}
inline void ReserveCanvas(comp::CanvasRect rect) {
  ImGui::SetCursorScreenPos(rect.min);
  ImGui::Dummy(ImVec2(Width(rect), Height(rect)));
}
inline ImVec2 SkyProject(comp::CanvasRect rect, const double* sky) {
  if (!std::isfinite(sky[0]) || !std::isfinite(sky[1]) || !std::isfinite(sky[2])) {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    return ImVec2(nan, nan);
  }
  const double azimuth = std::atan2(sky[1], sky[0]);
  return Plus(rect.min, ImVec2(static_cast<float>((azimuth + kInspectorPi) / (2 * kInspectorPi) * Width(rect)),
                               static_cast<float>((1 - std::clamp(sky[2], -1.0, 1.0)) / 2 * Height(rect))));
}
inline std::array<double, 3> SkyUnproject(comp::CanvasRect rect, ImVec2 point) {
  const double azimuth = (point.x - rect.min.x) / Width(rect) * 2 * kInspectorPi - kInspectorPi;
  const double z = std::clamp(1.0 - 2 * (point.y - rect.min.y) / Height(rect), -1.0, 1.0);
  const double radius = std::sqrt(std::max(0.0, 1 - z * z));
  return { radius * std::cos(azimuth), radius * std::sin(azimuth), z };
}
inline bool CurrentDetails(const InspectorFrame& frame) {
  const auto selection = frame.model.Selection().arc;
  const auto details = frame.data.detail_selection;
  return selection && details && selection->curve == details->curve && selection->node == details->node;
}
inline const presenter::Curve* SelectedCurve(const InspectorFrame& frame) {
  const auto selection = frame.model.Selection().arc;
  const auto& curves = frame.model.Curves().curves;
  return selection && selection->curve >= 0 && selection->curve < static_cast<int>(curves.size()) ?
             &curves[selection->curve] :
             nullptr;
}
inline const char* TirName(int status) {
  constexpr const char* names[]{ "unavailable", "partial reflection", "critical", "TIR", "not internal" };
  return status >= 0 && status < 5 ? names[status] : "unknown TIR status";
}
inline void Readout(const char* key, const char* heading, const std::string& value) {
  const comp::Column columns[]{ { "quantity", "Quantity" }, { "value", "Value" } };
  comp::DrawRecords(key, { columns, 2 }, { false }, [&](comp::RowCells& rows) {
    rows.Row(key, [&](comp::RowCells& row) {
      row.Text("quantity", heading);
      row.Text("value", value.c_str());
    });
  });
}
}  // namespace lumice::gui::views
