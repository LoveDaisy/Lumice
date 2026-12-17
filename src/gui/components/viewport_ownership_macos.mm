#import <Cocoa/Cocoa.h>

#include "gui/components/viewport_ownership.hpp"
#include "imgui.h"

namespace lumice::gui {
namespace {
id g_key_observer = nil;
}

void InstallNativeViewportOwnership() {
  g_key_observer =
      [[NSNotificationCenter defaultCenter] addObserverForName:NSWindowDidBecomeKeyNotification
                                                        object:nil
                                                         queue:nil
                                                    usingBlock:^(NSNotification* note) {
                                                      NSWindow* window = note.object;
                                                      if (!window.parentWindow) {
                                                        return;
                                                      }
                                                      for (const auto* viewport : ImGui::GetPlatformIO().Viewports) {
                                                        if (viewport->PlatformHandleRaw == window) {
                                                          // AppKit keeps child ordering when a child merely becomes
                                                          // key. Reinsert only the activated child above its siblings;
                                                          // never activate or focus a window here.
                                                          NSWindow* parent = window.parentWindow;
                                                          [parent removeChildWindow:window];
                                                          [parent addChildWindow:window ordered:NSWindowAbove];
                                                          [window orderFront:nil];
                                                          break;
                                                        }
                                                      }
                                                    }];
}

void RestoreNativeViewportOwnership() {
  [[NSNotificationCenter defaultCenter] removeObserver:g_key_observer];
  g_key_observer = nil;
}

void SetNativeViewportOwner(ImGuiViewport* viewport, ImGuiViewport* owner) {
  NSWindow* window = static_cast<NSWindow*>(viewport->PlatformHandleRaw);
  NSWindow* parent = owner ? static_cast<NSWindow*>(owner->PlatformHandleRaw) : nil;
  if (!window || window == parent || window.parentWindow == parent) {
    return;
  }
  [window.parentWindow removeChildWindow:window];
  if (parent) {
    // Child windows remain above their owner at the normal application level. AppKit carries
    // activation, minimization and sibling ordering; no app-activation observer raises windows.
    [parent addChildWindow:window ordered:NSWindowAbove];
  }
}

}  // namespace lumice::gui
