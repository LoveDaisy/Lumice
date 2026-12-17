#pragma once

struct ImGuiViewport;

namespace lumice::gui {

// Install after ImGui_ImplGlfw_InitForOpenGL; restore before backend shutdown. All secondary
// viewports follow ImGui's parent chain, including tools outside the floating-window component.
// Native ownership, never a global topmost level or periodic focus/raise, carries the ordering.
void InstallViewportOwnership();
void RestoreViewportOwnership();

// Platform seam. A null owner detaches a viewport before its GLFW window is destroyed.
void InstallNativeViewportOwnership();
void RestoreNativeViewportOwnership();
void SetNativeViewportOwner(ImGuiViewport* viewport, ImGuiViewport* owner);

}  // namespace lumice::gui
