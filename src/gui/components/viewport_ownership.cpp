#include "gui/components/viewport_ownership.hpp"

#include <unordered_map>

#include "imgui.h"

namespace lumice::gui {
namespace {
ImGuiContext* g_context = nullptr;
void (*g_update)(ImGuiViewport*) = nullptr;
void (*g_destroy)(ImGuiViewport*) = nullptr;
std::unordered_map<ImGuiID, void*> g_owners;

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
  // A popup's former viewport can disappear when its tool merges back into the main window.
  // Keep a live native root rather than a stale handle during that transition.
  if (!owner || owner == viewport || !owner->PlatformHandle) {
    owner = ImGui::GetMainViewport();
  }
  BindOwner(viewport, owner);
}

void DestroyOwnedWindow(ImGuiViewport* viewport) {
  if (viewport != ImGui::GetMainViewport()) {
    // ImGui may destroy an owner before its popup. Detach the surviving native child first;
    // the next update resolves its current parent without retaining an OS handle in app state.
    for (auto* child : ImGui::GetPlatformIO().Viewports) {
      if (child != viewport && child->ParentViewportId == viewport->ID && child->PlatformHandle) {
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
  InstallNativeViewportOwnership();
}

void RestoreViewportOwnership() {
  IM_ASSERT(g_context == ImGui::GetCurrentContext());
  // Run the wrapped destruction while the native owner chain and GLFW backend are still alive.
  RestoreNativeViewportOwnership();
  ImGui::DestroyPlatformWindows();
  auto& platform = ImGui::GetPlatformIO();
  platform.Platform_UpdateWindow = g_update;
  platform.Platform_DestroyWindow = g_destroy;
  g_owners.clear();
  g_context = nullptr;
  g_update = nullptr;
  g_destroy = nullptr;
}

}  // namespace lumice::gui
