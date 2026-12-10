#ifndef LUMICE_GUI_NATIVE_WINDOW_THEME_HPP_
#define LUMICE_GUI_NATIVE_WINDOW_THEME_HPP_

struct GLFWwindow;

namespace lumice::gui {

// Best-effort native styling for the main desktop window. A null window is a no-op.
void ApplyNativeDarkTitlebar(GLFWwindow* window);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_NATIVE_WINDOW_THEME_HPP_
