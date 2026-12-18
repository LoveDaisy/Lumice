#import <Cocoa/Cocoa.h>

#include <unordered_map>

#include "gui/components/viewport_ownership.hpp"
#include "imgui.h"

namespace lumice::gui {
namespace {
// AppKit children can be listed as visible but neither composited nor hittable on another
// display with separate Spaces. All viewports stay independent; owners are only logical.
std::unordered_map<NSWindow*, NSWindow*> g_owners;
id g_active_observer = nil;
id g_inactive_observer = nil;

void UpdateLevels(bool active) {
  // Preserve back-to-front sibling order when changing levels during application activation.
  NSArray<NSWindow*>* windows = [[NSApp orderedWindows] copy];
  const NSWindowLevel level = active ? NSNormalWindowLevel + 1 : NSNormalWindowLevel;
  // orderedWindows omits ordered-out windows. They must not retain a foreground level and
  // reappear above another application if shown before the next activation transition.
  for (const auto& entry : g_owners) {
    if (![windows containsObject:entry.first]) {
      entry.first.level = level;
    }
  }
  for (NSWindow* window in [windows reverseObjectEnumerator]) {
    if (g_owners.find(window) != g_owners.end()) {
      window.level = level;
    }
  }
  [windows release];
}

void OrderChildren(NSWindow* owner) {
  NSArray<NSWindow*>* windows = [[NSApp orderedWindows] copy];
  for (NSWindow* window in [windows reverseObjectEnumerator]) {
    const auto found = g_owners.find(window);
    if (found != g_owners.end() && found->second == owner && window.visible) {
      [window orderFront:nil];
      OrderChildren(window);
    }
  }
  [windows release];
}
}  // namespace

void OrderNativeViewportAboveSiblings(ImGuiViewport* viewport) {
  NSWindow* window = static_cast<NSWindow*>(viewport->PlatformHandleRaw);
  if (!window) {
    return;
  }
  const NSInteger number = window.windowNumber;
  dispatch_async(dispatch_get_main_queue(), ^{
    // GLFW finishes makeKeyAndOrderFront AFTER its focus callback. Repair ordering after
    // that operation. Resolve a live window; queued work cannot retain/revive a destroyed one.
    NSWindow* target = [NSApp windowWithWindowNumber:number];
    if (!target || !NSApp.active) {
      return;
    }
    if (g_owners.find(target) != g_owners.end()) {
      [target orderFront:nil];
    }
    OrderChildren(target);
  });
}

void SetNativeViewportOwner(ImGuiViewport* viewport, ImGuiViewport* owner) {
  NSWindow* window = static_cast<NSWindow*>(viewport->PlatformHandleRaw);
  NSWindow* parent = owner ? static_cast<NSWindow*>(owner->PlatformHandleRaw) : nil;
  if (!window || window == parent) {
    return;
  }
  auto* center = [NSNotificationCenter defaultCenter];
  if (parent) {
    if (g_owners.empty()) {
      g_active_observer = [center addObserverForName:NSApplicationDidBecomeActiveNotification
                                              object:NSApp
                                               queue:nil
                                          usingBlock:^(NSNotification*) {
                                            UpdateLevels(true);
                                          }];
      g_inactive_observer = [center addObserverForName:NSApplicationWillResignActiveNotification
                                                object:NSApp
                                                 queue:nil
                                            usingBlock:^(NSNotification*) {
                                              UpdateLevels(false);
                                            }];
    }
    g_owners[window] = parent;
    // Above main even when it is already key (so clicking it produces no focus callback).
    // Only tools, only while active: never raise the app or change keyboard focus.
    window.level = NSApp.active ? NSNormalWindowLevel + 1 : NSNormalWindowLevel;
  } else {
    const auto found = g_owners.find(window);
    if (found != g_owners.end() && NSApp.active && NSApp.keyWindow == window && found->second.visible) {
      // AppKit no longer has a child relationship to return keyboard focus on close. Hand it
      // back only when destroying the current key viewport; never activate or raise the owner.
      [found->second makeKeyWindow];
    }
    g_owners.erase(window);
    window.level = NSNormalWindowLevel;
    if (g_owners.empty() && g_active_observer) {
      [center removeObserver:g_active_observer];
      [center removeObserver:g_inactive_observer];
      g_active_observer = nil;
      g_inactive_observer = nil;
    }
  }
}

}  // namespace lumice::gui
