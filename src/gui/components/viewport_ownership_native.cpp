#include "gui/components/viewport_ownership.hpp"
#include "imgui.h"

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#else
#define GLFW_EXPOSE_NATIVE_X11
#endif
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

namespace lumice::gui {

void OrderNativeViewportAboveSiblings(ImGuiViewport* viewport) {
  // These platforms already keep native owned tools above main without reordering it.
  if (viewport == ImGui::GetMainViewport()) {
    return;
  }
#ifdef _WIN32
  const auto window = static_cast<HWND>(viewport->PlatformHandleRaw);
  if (window) {
    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
#else
  if (viewport->PlatformHandle && glfwGetPlatform() == GLFW_PLATFORM_X11) {
    XRaiseWindow(glfwGetX11Display(), glfwGetX11Window(static_cast<GLFWwindow*>(viewport->PlatformHandle)));
  }
#endif
}

void SetNativeViewportOwner(ImGuiViewport* viewport, ImGuiViewport* owner) {
  if (!viewport->PlatformHandle) {
    return;
  }
#ifdef _WIN32
  const auto window = static_cast<HWND>(viewport->PlatformHandleRaw);
  const auto parent = owner ? static_cast<HWND>(owner->PlatformHandleRaw) : nullptr;
  if (window && window != parent && GetWindow(window, GW_OWNER) != parent) {
    // GWLP_HWNDPARENT sets the owner of a top-level window, not WS_CHILD parenting. Owned tools
    // keep desktop coordinates and stay above their owner without WS_EX_TOPMOST.
    SetWindowLongPtrW(window, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(parent));
  }
#else
  // The GLFW ImGui multi-viewport backend requires desktop window positioning (X11, not Wayland).
  if (glfwGetPlatform() != GLFW_PLATFORM_X11) {
    return;
  }
  const auto window = glfwGetX11Window(static_cast<GLFWwindow*>(viewport->PlatformHandle));
  auto* display = glfwGetX11Display();
  if (owner && owner->PlatformHandle) {
    XSetTransientForHint(display, window, glfwGetX11Window(static_cast<GLFWwindow*>(owner->PlatformHandle)));
  } else {
    XDeleteProperty(display, window, XInternAtom(display, "WM_TRANSIENT_FOR", False));
  }
#endif
}

}  // namespace lumice::gui
