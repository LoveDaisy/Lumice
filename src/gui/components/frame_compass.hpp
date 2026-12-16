#pragma once

#include <algorithm>
#include <array>

#include "gui/components/controls.hpp"
#include "gui/theme.hpp"

namespace lumice::gui::components {

inline void DrawFrameCompass(CanvasRect rect, const float view[16], bool world_frame) {
  const float extent = UiPx(40), length = UiPx(24);
  if ((rect.max.x - rect.min.x) < 2 * extent || (rect.max.y - rect.min.y) < 2 * extent) {
    return;
  }
  auto* ink = ImGui::GetWindowDrawList();
  const ImVec2 origin(rect.max.x - extent, rect.max.y - extent);
  ink->AddCircleFilled(origin, extent - UiPx(2), ImGui::GetColorU32(ImGuiCol_FrameBg));
  std::array<int, 3> axes{ 0, 1, 2 };
  std::sort(axes.begin(), axes.end(), [&](int a, int b) { return view[a * 4 + 2] < view[b * 4 + 2]; });
  const auto bg = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
  const bool light = bg.x + bg.y + bg.z > 1.5f;
  const ImU32 colors[]{ light ? IM_COL32(214, 83, 96, 255) : IM_COL32(240, 101, 114, 255),
                        light ? IM_COL32(9, 99, 50, 255) : IM_COL32(12, 128, 66, 255),
                        light ? IM_COL32(40, 98, 196, 255) : IM_COL32(81, 140, 240, 255) };
  const char* world_names[]{ "X", "Y", "Z" };
  const char* crystal_names[]{ "x", "y", "c" };
  // Unit axes of the active display frame: apply only the camera, never the crystal pose.
  for (int axis : axes) {
    const auto end = ImVec2(origin.x + length * view[axis * 4], origin.y - length * view[axis * 4 + 1]);
    ink->AddLine(origin, end, colors[axis], UiPx(1.5));
    ink->AddCircleFilled(end, UiPx(2), colors[axis]);
    ink->AddText(ImVec2(end.x + UiPx(4), end.y - ImGui::GetTextLineHeight() / 2), ImGui::GetColorU32(ImGuiCol_Text),
                 world_frame ? world_names[axis] : crystal_names[axis]);
  }
}

}  // namespace lumice::gui::components
