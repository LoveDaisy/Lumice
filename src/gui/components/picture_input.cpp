#include "gui/components/picture_input.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "gui/analyze_region_wheel.hpp"
#include "gui/gui_constants.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"

namespace lumice::gui::components {

RenderPictureInput RouteRenderPictureInput(CanvasRect rect, bool covered, bool locked, bool bg_active, bool bg_pick,
                                           bool angular_pick, bool can_orbit, const FieldBinding& roll,
                                           PressCapture& press) {
  const bool alt = ImGui::GetIO().KeyAlt;
  const InputRoute routes[] = {
    { "bg_pick", rect, ImGuiMouseButton_Left, 0, bg_pick },
    { "angular_pick", rect, ImGuiMouseButton_Left, 0, angular_pick },
    { "cancel_pick", rect, ImGuiMouseButton_Right, 0, angular_pick },
    { "background_pan", rect, ImGuiMouseButton_Left, ImGuiMod_Alt, !locked && bg_active },
    { "orbit", rect, ImGuiMouseButton_Left, 0, !locked && !alt && can_orbit },
    { "roll", rect, ImGuiMouseButton_Right, 0, !locked && !alt, RouteKind::kRoll, &roll },
  };
  const char* wheel = locked ? nullptr : alt ? (bg_active ? "background_zoom" : nullptr) : "zoom";
  const auto event =
      RouteCanvasInput("##preview_interact", rect,
                       { { routes, std::size(routes) }, RenderPictureWheelOwnerId(), wheel, !covered }, press);
  return { event, ImGui::GetIO().MousePos, ImGui::IsItemHovered() && !covered,
           ImGui::IsMouseDown(ImGuiMouseButton_Right) };
}

void ReconcileArmedPress(ArmedMode& mode) {
  if (auto button = mode.SwallowedButton(); button && !ImGui::IsMouseDown(*button)) {
    mode.Release(*button);
  }
}
bool UnclaimedPrimaryPress() {
  return ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}
bool PointerOver(CanvasRect rect) {
  return ImGui::IsMouseHoveringRect(rect.min, rect.max);
}
ImVec2 MainViewportSize() {
  return ImGui::GetMainViewport()->Size;
}
void DrawCursorReadout(const std::string& text, ImVec2 offset) {
  const auto cursor = ImGui::GetIO().MousePos;
  const ImVec2 at(cursor.x + offset.x, cursor.y + offset.y), size = ImGui::CalcTextSize(text.c_str());
  const float pad = UiPx(2);
  auto* ink = ImGui::GetWindowDrawList();
  ink->AddRectFilled({ at.x - pad, at.y - pad }, { at.x + size.x + pad, at.y + size.y + pad }, IM_COL32(0, 0, 0, 170),
                     2);
  ink->AddText(at, IM_COL32_WHITE, text.c_str());
}
void DrawCursorSwatch(std::array<float, 3> rgb, float size, float offset) {
  const auto cursor = ImGui::GetIO().MousePos;
  const ImVec2 min(cursor.x + offset, cursor.y + offset), max(min.x + size, min.y + size);
  auto* ink = ImGui::GetForegroundDrawList();
  ink->AddRectFilled(min, max, ImGui::ColorConvertFloat4ToU32({ rgb[0], rgb[1], rgb[2], 1 }));
  ink->AddRect(min, max, IM_COL32(255, 255, 255, 220));
}

PictureInput RoutePictureInput(CanvasRect rect, std::optional<ImVec2> marker, bool point, bool locked,
                               bool angular_pick, bool can_orbit, PressCapture& press, bool path_active) {
  const float radius = UiPx(10);
  const CanvasRect marker_hit =
      marker ? CanvasRect{ { marker->x - radius, marker->y - radius }, { marker->x + radius, marker->y + radius } } :
               CanvasRect{};
  const InputRoute routes[]{
    { "explicit", rect, ImGuiMouseButton_Left, 0, locked },
    { "explicit_cancel", rect, ImGuiMouseButton_Right, 0, angular_pick },
    { "direct", rect, ImGuiMouseButton_Left, ImGuiMod_Alt, point && !locked },
    { "marker", marker_hit, ImGuiMouseButton_Left, 0, point && marker.has_value() && !locked },
    { "path", rect, ImGuiMouseButton_Left, 0, path_active && !locked && !ImGui::GetIO().KeyAlt },
    { "orbit", rect, ImGuiMouseButton_Left, 0, can_orbit && !locked },
  };
  const auto event = RouteCanvasInput("mc_picture", rect,
                                      { { routes, 6 }, MainPictureWheelOwnerId(), locked ? nullptr : "zoom" }, press);
  const bool hovered = ImGui::IsItemHovered();
  const auto cursor = ImGui::GetIO().MousePos;
  if (!locked && point &&
      ((hovered && marker && cursor.x >= marker_hit.min.x && cursor.x < marker_hit.max.x &&
        cursor.y >= marker_hit.min.y && cursor.y < marker_hit.max.y) ||
       press.action == "marker")) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    SetWrappedTooltip("Drag the marker to move the cone. Alt/Option+click places it directly.");
  }
  return { event,
           hovered && angular_pick &&
               (press.action.empty() || press.action == "explicit" || press.action == "explicit_cancel"),
           cursor, path_active && !locked && event.action == "path" && event.stationary_release, hovered };
}

void DrawPictureBusy(CanvasRect rect, bool hovered, ImVec2 cursor, const char* activity) {
  auto* ink = ImGui::GetWindowDrawList();
  const auto color = ImGui::GetColorU32(ImGuiCol_Text);
  auto spinner = [&](ImVec2 center) {
    const float phase = static_cast<float>(ImGui::GetTime() * 5);
    ink->PathClear();
    ink->PathArcTo(center, UiPx(6), phase, phase + 4.7f, 16);
    ink->PathStroke(color, 0, UiPx(2));
  };
  const float height = ImGui::GetFrameHeight();
  const float width = ImGui::CalcTextSize(activity).x + UiPx(36);
  const ImVec2 corner(rect.max.x - width - UiPx(8), rect.min.y + UiPx(8));
  ink->AddRectFilled(corner, ImVec2(corner.x + width, corner.y + height), ImGui::GetColorU32(ImGuiCol_PopupBg),
                     UiPx(4));
  spinner(ImVec2(corner.x + UiPx(12), corner.y + height / 2));
  ink->AddText(ImVec2(corner.x + UiPx(24), corner.y + ImGui::GetStyle().FramePadding.y), color, activity);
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

void PreparePictureCompanionWindow(ImVec2 size, float& previous_scale) {
  // Seed only the first layout. Saved geometry, user drags and detached viewports
  // remain owned by ImGui across path changes and repeated discovery runs.
  const auto* viewport = ImGui::GetMainViewport();
  const auto area = viewport->WorkSize;
  size.x = std::min(size.x, std::max(1.0f, area.x * 0.75f));
  size.y = std::min(size.y, std::max(1.0f, area.y * 0.65f));
  ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
  previous_scale = CurrentUiScale();
  ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + std::min(UiPx(12), std::max(0.0f, area.x - size.x)),
                                 viewport->WorkPos.y + std::max(0.0f, area.y - size.y - UiPx(kStatusBarHeight + 12))),
                          ImGuiCond_FirstUseEver);
}

}  // namespace lumice::gui::components
