#include "gui/components/workspace_shell.hpp"

#include "IconsFontAwesome6.h"
#include "gui/gui_constants.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"

namespace lumice::gui::components {
namespace {
constexpr float kCollapseBtnSize = 20.0f;

ImVec2 MainVpPos(float x, float y) {
  const auto origin = ImGui::GetMainViewport()->Pos;
  return { origin.x + x, origin.y + y };
}

// Foreground-only strips have no window to gate hover; floating windows own capture first.
bool OverlayButton(const char* label, float x, float y) {
  const float size = UiPx(kCollapseBtnSize);
  const auto pos = MainVpPos(x, y);
  const ImVec2 max{ pos.x + size, pos.y + size };
  const auto& io = ImGui::GetIO();
  const bool hovered = !io.WantCaptureMouse && io.MousePos.x >= pos.x && io.MousePos.x <= max.x &&
                       io.MousePos.y >= pos.y && io.MousePos.y <= max.y;
  const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  auto* draw = ImGui::GetForegroundDrawList();
  draw->AddRectFilled(pos, max,
                      ImGui::GetColorU32(clicked ? ImGuiCol_ButtonActive :
                                         hovered ? ImGuiCol_ButtonHovered :
                                                   ImGuiCol_Button),
                      UiPx(3));
  const auto text = ImGui::CalcTextSize(label);
  draw->AddText({ pos.x + (size - text.x) * 0.5f, pos.y + (size - text.y) * 0.5f }, ImGui::GetColorU32(ImGuiCol_Text),
                label);
  return clicked;
}
}  // namespace

WorkspaceShell ComputeWorkspaceShell(float width, float height, float left_width, float right_width,
                                     bool left_collapsed, bool right_collapsed, float divider_width) {
  const float left = UiPx(left_collapsed ? kCollapseBtnSize : left_width);
  const float right = UiPx(right_collapsed ? kCollapseBtnSize : right_width);
  const float divider = right_collapsed ? 0 : UiPx(divider_width);
  return { UiPx(kTopBarHeight),
           height - UiPx(kTopBarHeight) - UiPx(kStatusBarHeight),
           left,
           width - left - right - divider,
           right,
           divider };
}

void RenderCollapsedStrip(const char* label, float x, float y, float height, bool* collapsed) {
  const auto pos = MainVpPos(x, y);
  ImGui::GetForegroundDrawList()->AddRectFilled(pos, { pos.x + UiPx(kCollapseBtnSize), pos.y + height },
                                                ImGui::GetColorU32(ImGuiCol_WindowBg));
  if (OverlayButton(label, x, y + (height - UiPx(kCollapseBtnSize)) * 0.5f)) {
    *collapsed = false;
  }
}

void BeginWorkspacePicture(const char* name, const WorkspaceShell& shell, ImGuiWindowFlags flags) {
  const auto* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(MainVpPos(shell.MiddleX(), shell.top));
  ImGui::SetNextWindowSize({ shell.middle_width, shell.height });
  ImGui::SetNextWindowViewport(vp->ID);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin(name, nullptr, flags);
  // Begin caches host padding; restore the theme before any popup or tooltip begins.
  ImGui::PopStyleVar();
}
void EndWorkspacePicture() {
  ImGui::End();
}

void DrawPictureToolbar(const std::function<void(float)>& body) {
  const auto pos = ImGui::GetWindowPos();
  const auto size = ImGui::GetWindowSize();
  const float padding = UiPx(6);
  const float height = ImGui::GetFrameHeight() + 2 * padding;
  ImGui::GetWindowDrawList()->AddRectFilled(pos, { pos.x + size.x, pos.y + height },
                                            ImGui::GetColorU32(ImGuiCol_WindowBg));
  ImGui::SetCursorScreenPos({ pos.x + padding, pos.y + padding });
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(UiPx(4), ImGui::GetStyle().ItemSpacing.y));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(UiPx(4), ImGui::GetStyle().FramePadding.y));
  body(size.x - 2 * padding);
  ImGui::PopStyleVar(2);
  ImGui::SetCursorScreenPos({ pos.x, pos.y + height });
}

void DrawWorkspaceWarning(const char* text) {
  ImGui::PushStyleColor(ImGuiCol_Text, WarningTextColor());
  ImGui::TextWrapped(ICON_FA_TRIANGLE_EXCLAMATION " %s", text);
  ImGui::PopStyleColor();
  ImGui::Separator();
}
}  // namespace lumice::gui::components

namespace lumice::gui {
void SetNextPanelGeometry(float x, float y, float w, float h) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + x, vp->Pos.y + y));
  ImGui::SetNextWindowSize(ImVec2(w, h));
  ImGui::SetNextWindowViewport(vp->ID);
}


}  // namespace lumice::gui
