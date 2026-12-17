#import <Cocoa/Cocoa.h>

#include "gui/components/viewport_ownership.hpp"
#include "imgui.h"

namespace lumice::gui {

void OrderNativeViewportAboveSiblings(ImGuiViewport* viewport) {
  NSWindow* window = static_cast<NSWindow*>(viewport->PlatformHandleRaw);
  NSWindow* parent = window.parentWindow;
  if (parent) {
    // AppKit keeps child ordering when a child merely becomes key. Reinsert the selected
    // child above its siblings; neither operation activates the app or changes focus.
    [parent removeChildWindow:window];
    [parent addChildWindow:window ordered:NSWindowAbove];
    [window orderFront:nil];
  }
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
    // application activation and minimization; no app-activation polling raises windows.
    [parent addChildWindow:window ordered:NSWindowAbove];
  }
}

}  // namespace lumice::gui
