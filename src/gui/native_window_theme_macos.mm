#include "gui/native_window_theme.hpp"

#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#import <Cocoa/Cocoa.h>

namespace lumice::gui {

void ApplyNativeDarkTitlebar(GLFWwindow* window) {
  if (!window) {
    return;
  }
  NSWindow* ns_window = glfwGetCocoaWindow(window);
  if (!ns_window) {
    return;
  }
  if (@available(macOS 10.14, *)) {
    ns_window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    ns_window.titlebarAppearsTransparent = YES;
    // Match kIceTruePalette window_bg in the native titlebar's sRGB color space.
    ns_window.backgroundColor = [NSColor colorWithSRGBRed:0.063 green:0.067 blue:0.078 alpha:1.0];
  }
}

}  // namespace lumice::gui
