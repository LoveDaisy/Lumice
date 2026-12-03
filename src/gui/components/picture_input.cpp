#include "gui/components/picture_input.hpp"

#include <algorithm>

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
           path_active && !locked && event.action == "path" && event.stationary_release };
}

void DrawPathOverlayMenu(const std::function<void()>& body, bool enabled) {
  ImGui::BeginDisabled(!enabled);
  if (ImGui::Button("Path Overlays")) {
    ImGui::OpenPopup("path_overlays");
  }
  ImGui::EndDisabled();
  if (!enabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("Select a path on the current analyzed scene to show path overlays.");
  }
  if (ImGui::BeginPopup("path_overlays")) {
    ImGui::BeginDisabled(!enabled);
    if (enabled) {
      body();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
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
