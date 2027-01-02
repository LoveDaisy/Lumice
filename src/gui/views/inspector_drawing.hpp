#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include "IconsFontAwesome6.h"
#include "gui/components/frame_compass.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/views/path_inspector.hpp"
#include "gui/viz_palette.hpp"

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
inline void DrawInfoToggle(const InspectorFrame& frame, InspectorEdits& edits, const char* id) {
  const comp::Command toggle{
    "toggle", frame.display.info ? ICON_FA_CHEVRON_RIGHT : ICON_FA_CHEVRON_LEFT,
    nullptr,  true,
    nullptr,  comp::Command::Role::kAction,
    false,    frame.display.info ? "Collapse information sidebar" : "Expand information sidebar"
  };
  if (comp::DrawCommands(id, { &toggle, 1 }, { true, UiPx(20) })) {
    auto edit = ModeEdit(InspectorEdit::Kind::kInfo, 0);
    edit.enabled = !frame.display.info;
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
inline const std::vector<int>& ActiveMemberFaces(const InspectorFrame& frame) {
  const auto& members = frame.model.Curves().members;
  const int index = frame.data.active_member;
  return index >= 0 && index < static_cast<int>(members.size()) ? members[index].faces : frame.input.faces;
}
inline bool ActiveMemberCurve(const InspectorFrame& frame, const presenter::Curve& curve) {
  return frame.model.Curves().members[curve.member_index].faces == ActiveMemberFaces(frame);
}
inline bool RadialMode(const InspectorFrame& frame) {
  return frame.model.EffectiveSkeleton().family == presenter::Skeleton::kRandom &&
         frame.display.profile != InspectorProfile::kFiber;
}
inline bool CurrentDetails(const InspectorFrame& frame) {
  if (RadialMode(frame)) {
    return frame.data.radial_node.has_value();
  }
  const auto selection = frame.model.Selection().arc;
  const auto details = frame.data.detail_selection;
  return selection && details && selection->curve == details->curve && selection->node == details->node;
}
inline std::string InspectorStatusText(const InspectorFrame& frame, bool& warning) {
  std::string notice;
  warning = frame.status.find("failed") != std::string::npos || frame.status.find("Stopped") != std::string::npos ||
            frame.status.find("stopped") != std::string::npos ||
            (!frame.input.lamp && frame.status.find("partial") != std::string::npos) ||
            (frame.input.lamp && (frame.status.find("incomplete") != std::string::npos ||
                                  frame.status.find("not available") != std::string::npos)) ||
            frame.status.find("unavailable") != std::string::npos;
  if (frame.model.Selection().arc) {
    if (!CurrentDetails(frame)) {
      notice = "Evaluating selected-node expansion; no previous node's ray is shown.";
    } else if (frame.data.selected.profile && frame.data.selected.profile->main.AreaAvailable() &&
               frame.data.selected.profile->main.area <= 0) {
      notice = "Closed corridor: orientation only / no ray.";
      warning = true;
    } else if (frame.data.selected.expansion && frame.data.selected.expansion->ray.status != 0) {
      notice = "Exact recovery refused: status=" + std::to_string(frame.data.selected.expansion->ray.status) +
               ", area status=" + std::to_string(frame.data.selected.expansion->ray.area.status) +
               ". No approximate ray drawn.";
      warning = true;
    }
  }
  const bool density_pending = !frame.input.lamp && frame.display.sky_map && frame.busy &&
                               frame.data.raster.error == LUMICE_OK && !frame.data.raster.map.View();
  return (density_pending ? "Path density (BandSum) pending | " : "") + frame.status +
         (notice.empty() ? "" : " | " + notice);
}
void DrawInspectorStatus(const InspectorFrame& frame, comp::CanvasRect rect);
inline const presenter::Curve* SelectedCurve(const InspectorFrame& frame) {
  const auto selection = frame.model.Selection().arc;
  const auto& curves = frame.model.Curves().curves;
  return selection && selection->curve >= 0 && selection->curve < static_cast<int>(curves.size()) ?
             &curves[selection->curve] :
             nullptr;
}
inline bool StepFactorsSupported(const InspectorFrame& frame) {
  if (RadialMode(frame)) {
    return false;
  }
  const auto selection = frame.model.Selection().arc;
  const auto* curve = SelectedCurve(frame);
  const auto found = selection ? frame.data.profiles.find(selection->curve) : frame.data.profiles.end();
  return curve && found != frame.data.profiles.end() && presenter::InspectorStepFactorsSupported(*curve, found->second);
}
inline std::string StepLabel(const std::vector<int>& faces, int step) {
  return "Step " + std::to_string(step + 1) + " / F" +
         (step >= 0 && step < static_cast<int>(faces.size()) ? std::to_string(faces[step]) : "?");
}
inline const presenter::CollapsedSection* CurrentCollapsed(const InspectorFrame& frame) {
  const auto selection = frame.model.Selection().arc;
  const auto origin = frame.data.collapsed_origin;
  const auto* curve = SelectedCurve(frame);
  return frame.data.collapsed && selection && origin && curve &&
                 (curve->collapsed_fiber || (selection->curve == origin->curve && selection->node == origin->node)) ?
             frame.data.collapsed.get() :
             nullptr;
}
inline ImU32 SpectralColor(int wave, size_t count) {
  return wave < 0                            ? kComparisonOrange :
         wave == 0                           ? viz::kDispersionRed :
         wave == static_cast<int>(count) - 1 ? viz::kDispersionBlue :
                                               kComparisonOrange;
}
inline const char* SpectralName(int wave, size_t count) {
  return wave < 0 ? "Reference" : wave == 0 ? "Red" : wave == static_cast<int>(count) - 1 ? "Blue" : "Comparison";
}
inline comp::EventKind SpectralGlyph(int wave, size_t count) {
  return wave == 0                                        ? comp::EventKind::kCircle :
         wave >= 0 && wave == static_cast<int>(count) - 1 ? comp::EventKind::kSquare :
                                                            comp::EventKind::kDiamond;
}
inline std::string SpectralLabel(const LUMICE_AnalyzeSpectralTirEvent& event, size_t count) {
  return "Face F" + std::to_string(event.face_id) + " / " + SpectralName(event.wavelength_index, count) +
         " (n=" + Number(event.refractive_index) + ") / " +
         (event.transition_direction == 0 ? "TIR -> Partial" : "Partial -> TIR") + " / " +
         (event.attribution == 1 ? "shared fiber (numerical)" :
          event.attribution == 2 ? "witness only" :
                                   "single pose");
}
inline const LUMICE_AnalyzeSpectralTirEvent* HighlightedEvent(const InspectorFrame& frame) {
  const auto selection = frame.model.Selection().arc;
  const auto found = selection ? frame.data.profiles.find(selection->curve) : frame.data.profiles.end();
  const int event = frame.display.hovered_event >= 0 ? frame.display.hovered_event : frame.display.active_event;
  return found != frame.data.profiles.end() && event >= 0 &&
                 event < static_cast<int>(found->second.spectral_events.size()) ?
             &found->second.spectral_events[event] :
             nullptr;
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
