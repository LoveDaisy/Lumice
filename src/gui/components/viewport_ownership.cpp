#include "gui/components/viewport_ownership.hpp"

#include <GLFW/glfw3.h>

#include <unordered_map>

#include "imgui_internal.h"

namespace lumice::gui {
namespace {
ImGuiContext* g_context = nullptr;
void (*g_update)(ImGuiViewport*) = nullptr;
void (*g_destroy)(ImGuiViewport*) = nullptr;
std::unordered_map<ImGuiID, void*> g_owners;
std::unordered_map<GLFWwindow*, GLFWwindowfocusfun> g_focus_callbacks;

bool IsWithin(ImGuiViewport* viewport, ImGuiViewport* ancestor) {
  while (viewport) {
    if (viewport == ancestor) {
      return true;
    }
    auto* parent = ImGui::FindViewportByID(viewport->ParentViewportId);
    if (parent == viewport) {
      break;
    }
    viewport = parent;
  }
  return false;
}

void WindowFocused(GLFWwindow* window, int focused) {
  const auto found = g_focus_callbacks.find(window);
  if (found != g_focus_callbacks.end() && found->second) {
    found->second(window, focused);
  }
  if (!focused || ImGui::GetCurrentContext() != g_context) {
    return;
  }
  auto* viewport = ImGui::FindViewportByPlatformHandle(window);
  if (!viewport) {
    return;
  }
  // Native key-window changes happen before ImGui can reject a click below its modal. Keep
  // the blocking dialog visible, without changing keyboard focus or activating the app.
  const auto* modal = ImGui::GetTopMostPopupModal();
  if (modal && modal->ViewportOwned && modal->Viewport->PlatformHandle && !IsWithin(viewport, modal->Viewport)) {
    OrderNativeViewportAboveSiblings(modal->Viewport);
  } else if (viewport != ImGui::GetMainViewport()) {
    OrderNativeViewportAboveSiblings(viewport);
  }
}

void InstallFocusCallback(ImGuiViewport* viewport) {
  auto* window = static_cast<GLFWwindow*>(viewport->PlatformHandle);
  if (window && g_focus_callbacks.find(window) == g_focus_callbacks.end()) {
    g_focus_callbacks.emplace(window, glfwSetWindowFocusCallback(window, WindowFocused));
  }
}

void RestoreFocusCallback(ImGuiViewport* viewport) {
  auto* window = static_cast<GLFWwindow*>(viewport->PlatformHandle);
  const auto found = g_focus_callbacks.find(window);
  if (found != g_focus_callbacks.end()) {
    glfwSetWindowFocusCallback(window, found->second);
    g_focus_callbacks.erase(found);
  }
}

void BindOwner(ImGuiViewport* viewport, ImGuiViewport* owner) {
  const auto found = g_owners.find(viewport->ID);
  void* handle = owner ? owner->PlatformHandle : nullptr;
  if (found == g_owners.end() || found->second != handle) {
    SetNativeViewportOwner(viewport, owner);
    g_owners[viewport->ID] = handle;
  }
}

void UpdateOwner(ImGuiViewport* viewport) {
  if (g_update) {
    g_update(viewport);
  }
  auto* owner = ImGui::FindViewportByID(viewport->ParentViewportId);
  // A popup's former viewport can disappear during host destruction/recreation.
  // Keep a live native root rather than a stale handle during that transition.
  if (!owner || owner == viewport || !owner->PlatformHandle) {
    owner = ImGui::GetMainViewport();
  }
  BindOwner(viewport, owner);
  InstallFocusCallback(viewport);
}

void DestroyOwnedWindow(ImGuiViewport* viewport) {
  RestoreFocusCallback(viewport);
  if (viewport != ImGui::GetMainViewport()) {
    // ImGui may destroy an owner before its popup. Use the last NATIVE binding, since this
    // frame's ParentViewportId may already name another host that has not been bound yet.
    // Detach/reparent surviving children before releasing the old native handle.
    for (auto* child : ImGui::GetPlatformIO().Viewports) {
      const auto bound = g_owners.find(child->ID);
      if (child != viewport && child->PlatformHandle && bound != g_owners.end() &&
          bound->second == viewport->PlatformHandle) {
        BindOwner(child, ImGui::GetMainViewport());
      }
    }
    SetNativeViewportOwner(viewport, nullptr);
    g_owners.erase(viewport->ID);
  }
  g_destroy(viewport);
}
}  // namespace

void InstallViewportOwnership() {
  IM_ASSERT(!g_context);
  auto& platform = ImGui::GetPlatformIO();
  IM_ASSERT(platform.Platform_DestroyWindow);
  g_context = ImGui::GetCurrentContext();
  g_update = platform.Platform_UpdateWindow;
  g_destroy = platform.Platform_DestroyWindow;
  platform.Platform_UpdateWindow = UpdateOwner;
  platform.Platform_DestroyWindow = DestroyOwnedWindow;
  InstallFocusCallback(ImGui::GetMainViewport());
}

void RestoreViewportOwnership() {
  IM_ASSERT(g_context == ImGui::GetCurrentContext());
  // Run the wrapped destruction while the native owner chain and GLFW backend are still alive.
  ImGui::DestroyPlatformWindows();
  auto& platform = ImGui::GetPlatformIO();
  platform.Platform_UpdateWindow = g_update;
  platform.Platform_DestroyWindow = g_destroy;
  g_owners.clear();
  g_focus_callbacks.clear();
  g_context = nullptr;
  g_update = nullptr;
  g_destroy = nullptr;
}

}  // namespace lumice::gui
