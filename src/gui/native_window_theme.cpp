#include "gui/native_window_theme.hpp"

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <windows.h>

namespace lumice::gui {

void ApplyNativeDarkTitlebar(GLFWwindow* window) {
  if (!window) {
    return;
  }
  HWND hwnd = glfwGetWin32Window(window);
  if (!hwnd) {
    return;
  }
  HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
  if (!dwm) {
    return;
  }
  using SetWindowAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
  const auto set_attribute = reinterpret_cast<SetWindowAttribute>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
  if (set_attribute) {
    // Numeric attributes keep this optional styling compatible with older Windows SDKs.
    const BOOL dark = TRUE;
    if (FAILED(set_attribute(hwnd, 20, &dark, sizeof(dark)))) {
      set_attribute(hwnd, 19, &dark, sizeof(dark));
    }
    // Win11 caption color; unsupported attributes are harmless on older Windows versions.
    const COLORREF caption_color = RGB(16, 17, 20);  // kIceTruePalette window_bg
    set_attribute(hwnd, 35, &caption_color, sizeof(caption_color));
  }
  FreeLibrary(dwm);
}

}  // namespace lumice::gui

#elif !defined(__APPLE__)

namespace lumice::gui {

void ApplyNativeDarkTitlebar(GLFWwindow* window) {
  (void)window;
}

}  // namespace lumice::gui

#endif
