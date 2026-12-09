#pragma once

#include <cstddef>
#include <cstdint>

#include "imgui.h"
#include "imgui_internal.h"

namespace lumice::gui::components {

ImGuiID ControlIdentity(const char* label);
ImGuiID ActiveControl();
bool TextHandoffPending();
struct ViewTiming {
  double seconds;
  float delta_seconds;
  int frame;
};
ViewTiming ReadViewTiming();
size_t WrappedTextPrefix(const char* begin, const char* end, float width);

// Keyboard-only crossing between successive validated text controls. The host owns row identity,
// buffers, insertion/deletion and validation. This component owns only focus and parked keystrokes.
class TextHandoff {
 public:
  bool active = false;
  uint64_t target_uid = UINT64_MAX;
  ImGuiID target_id = 0;
  int settled_frame = -1;

  void Arm(uint64_t key, ImGuiID id);
  void Stop();
  void Deliver(char* buffer, size_t capacity);
  void BeginFrame();
  void TabAway(char* buffer, size_t capacity);
  enum class Event { kNone, kFocus, kCancel, kEnter };
  Event BeforeField(ImGuiID id, char* buffer, size_t capacity);
  void AfterField(ImGuiID id, char* buffer, size_t capacity);
  void EndFrame(bool focus_submitted, char* buffer, size_t capacity);

 private:
  void ConsumeCharacters(char* buffer, size_t capacity);
  ImVector<ImWchar> characters_;
};

}  // namespace lumice::gui::components
