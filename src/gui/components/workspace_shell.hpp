#pragma once

#include <functional>

#include "imgui.h"

namespace lumice::gui::components {

// Derived window-coordinate geometry; preferred expanded widths are design pixels.
struct WorkspaceShell {
  float top, height;
  float left_width, middle_width, right_width, divider_width;
  float MiddleX() const { return left_width; }
  float RightX() const { return left_width + middle_width + divider_width; }
};
WorkspaceShell ComputeWorkspaceShell(float width, float height, float left_width, float right_width,
                                     bool left_collapsed, bool right_collapsed, float divider_width = 0);
void RenderCollapsedStrip(const char* label, float x, float y, float height, bool* collapsed);

void SetNextPanelGeometry(float x, float y, float w, float h);

// Balanced Begin/End pair: only the picture host loses padding, never its neighboring panels.
void BeginWorkspacePicture(const char* name, const WorkspaceShell& shell, ImGuiWindowFlags flags);
void EndWorkspacePicture();
void DrawPictureToolbar(const std::function<void(float available_width)>& body);
void DrawWorkspaceWarning(const char* text);

}  // namespace lumice::gui::components
