#include "gui/components/picture_input.hpp"

#include <algorithm>
#include <cmath>

#include "gui/analyze_region_wheel.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"

namespace lumice::gui::components {

PictureInput RoutePictureInput(CanvasRect rect, std::optional<ImVec2> marker, bool point, bool locked,
                               bool angular_pick, bool can_orbit, PressCapture& press, bool path_active) {
  const float radius = UiPx(10);
  const CanvasRect marker_hit =
      marker ? CanvasRect{ { marker->x - radius, marker->y - radius }, { marker->x + radius, marker->y + radius } } :
               CanvasRect{};
  const InputRoute routes[]{
    { "explicit", rect, ImGuiMouseButton_Left, 0, locked },
    { "direct", rect, ImGuiMouseButton_Left, ImGuiMod_Alt, point && !locked },
    { "marker", marker_hit, ImGuiMouseButton_Left, 0, point && marker.has_value() && !locked },
    { "path", rect, ImGuiMouseButton_Left, 0, path_active && !locked && !ImGui::GetIO().KeyAlt },
    { "orbit", rect, ImGuiMouseButton_Left, 0, can_orbit && !locked },
  };
  const auto event = RouteCanvasInput("mc_picture", rect,
                                      { { routes, 5 }, MainPictureWheelOwnerId(), locked ? nullptr : "zoom" }, press);
  const bool hovered = ImGui::IsItemHovered();
  const auto cursor = ImGui::GetIO().MousePos;
  if (!locked && point &&
      ((hovered && marker && cursor.x >= marker_hit.min.x && cursor.x < marker_hit.max.x &&
        cursor.y >= marker_hit.min.y && cursor.y < marker_hit.max.y) ||
       press.action == "marker")) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    SetWrappedTooltip("Drag the marker to move the cone. Alt/Option+click places it directly.");
  }
  return { event, hovered && angular_pick && (press.action.empty() || press.action == "explicit"), cursor,
           path_active && !locked && event.action == "path" && event.stationary_release, hovered };
}

void DrawPictureBusy(CanvasRect rect, bool hovered, ImVec2 cursor) {
  auto* ink = ImGui::GetWindowDrawList();
  const auto color = ImGui::GetColorU32(ImGuiCol_Text);
  auto spinner = [&](ImVec2 center) {
    const float phase = static_cast<float>(ImGui::GetTime() * 5);
    ink->PathClear();
    ink->PathArcTo(center, UiPx(6), phase, phase + 4.7f, 16);
    ink->PathStroke(color, 0, UiPx(2));
  };
  const float height = ImGui::GetFrameHeight();
  const float width = ImGui::CalcTextSize("Analyzing...").x + UiPx(36);
  const ImVec2 corner(rect.max.x - width - UiPx(8), rect.min.y + UiPx(8));
  ink->AddRectFilled(corner, ImVec2(corner.x + width, corner.y + height), ImGui::GetColorU32(ImGuiCol_PopupBg),
                     UiPx(4));
  spinner(ImVec2(corner.x + UiPx(12), corner.y + height / 2));
  ink->AddText(ImVec2(corner.x + UiPx(24), corner.y + ImGui::GetStyle().FramePadding.y), color, "Analyzing...");
  if (hovered) {
    ink = ImGui::GetForegroundDrawList(ImGui::GetWindowViewport());
    spinner(ImVec2(std::clamp(cursor.x + UiPx(20), rect.min.x + UiPx(8), rect.max.x - UiPx(8)),
                   std::clamp(cursor.y + UiPx(20), rect.min.y + UiPx(8), rect.max.y - UiPx(8))));
  }
}

void FocusPathInspector() {
  ImGui::SetWindowCollapsed("Path Inspector", false);
  ImGui::SetWindowFocus("Path Inspector");
}

float DrawWorkspaceSplitter(float x, float y, float width, float height, float min_x, float max_x) {
  const auto origin = PictureViewportOrigin();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::SetNextWindowPos(ImVec2(origin.x + x, origin.y + y));
  ImGui::SetNextWindowSize(ImVec2(width, height));
  constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus;
  ImGui::Begin("##AnalyzeDivider", nullptr, flags);
  ImGui::InvisibleButton("splitter", ImVec2(width, height));
  if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
  }
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    x += ImGui::GetIO().MouseDelta.x;
  }
  ImGui::GetWindowDrawList()->AddRectFilled(
      ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
      ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_SeparatorActive : ImGuiCol_Separator));
  ImGui::End();
  ImGui::PopStyleVar(2);
  return std::clamp(x, min_x, max_x);
}

ImVec2 PictureViewportOrigin() {
  return ImGui::GetMainViewport()->Pos;
}

void PrepareFloatingWindow(ImVec2 size, float& previous_scale) {
  ImGui::SetNextWindowSize(size, WindowResizeCondForScale(previous_scale, ImGuiCond_FirstUseEver));
}

}  // namespace lumice::gui::components
