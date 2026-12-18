#pragma once

struct ImGuiViewport;

namespace lumice::gui {

// Install after ImGui_ImplGlfw_InitForOpenGL; restore before backend shutdown. All secondary
// viewports follow ImGui's parent chain, including tools outside the floating-window component.
// Platform ownership/activation carries ordering, never a permanent global topmost level
// or periodic focus/raise. macOS retains logical owners rather than AppKit child windows.
void InstallViewportOwnership();
void RestoreViewportOwnership();

// Platform seam. Ordering never activates a window. A null owner detaches before destruction.
void OrderNativeViewportAboveSiblings(ImGuiViewport* viewport);
void SetNativeViewportOwner(ImGuiViewport* viewport, ImGuiViewport* owner);

}  // namespace lumice::gui
