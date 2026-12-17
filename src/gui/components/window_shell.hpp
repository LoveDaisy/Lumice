#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>

#include "gui/secondary_window_sizing.hpp"
#include "presenter/armed_mode.hpp"

namespace lumice::gui::components {

// Explicit per-window view state. Reset on a host/layout lifetime boundary, never serialize.
struct FlexPaneState {
  float fixed_height = 0;
  float pane_height = 0;
  float minimum = 0;
  bool fill_available = false;
  float maximum_height = 0;
};
struct FloatingWindowState {
  float previous_scale = 0;
  HeightFollowsContentState height;
  FlexPaneState flex;
};
struct WindowSpec {
  ImVec2 default_size{ 600, 500 };  // all sizes in design units
  ImVec2 min_size{ 320, 180 };
  bool height_follows_content = false;
  bool fixed_width = false;
  ImGuiWindowFlags flags = 0;
  float max_height = 0;  // optional host work-area bound in design units; zero uses the main viewport
  bool focus = false;    // one-shot host open-or-focus request
};
// Tools and true modals keep a native viewport even inside the main window. Otherwise a merged
// tool could never rise above a detached sibling owned by the main native window.
void SetNextOwnedToolViewport();

bool DrawFloatingWindow(const char* id, const char* title, bool* open, WindowSpec spec, FloatingWindowState& state,
                        const std::function<void()>& body);
// One flexible scrolling pane per shell. Reserves a host-specified footer on the first frame;
// subsequent frames measure the shell's actual fixed chrome. Dimensions are design units.
void DrawFlexPane(const char* id, FlexPaneState& state, float preferred_height, float minimum_height,
                  float footer_height, const std::function<void()>& body);

// Reset retained framework geometry at a host/test lifetime boundary. Sizes are design units.
void ResetWindowLayout(const char* name, ImVec2 default_size);

// Balanced transient menus. Unlike confirmation dialogs these are ordinary popup navigation;
// the component owns pairing; native viewport ownership carries detached-window ordering.
class MenuPopup {
 public:
  explicit MenuPopup(const char* id);
  ~MenuPopup();
  explicit operator bool() const { return open_; }
  MenuPopup(const MenuPopup&) = delete;
  MenuPopup& operator=(const MenuPopup&) = delete;

 private:
  bool open_;
};
class ChoicePopup {
 public:
  ChoicePopup(const char* label, const char* preview, ImGuiComboFlags flags = 0);
  ~ChoicePopup();
  explicit operator bool() const { return open_; }
  ChoicePopup(const ChoicePopup&) = delete;
  ChoicePopup& operator=(const ChoicePopup&) = delete;

 private:
  bool open_;
};
void RequestMenu(const char* id);
void DismissMenu();
void BoundNextMenu(ImVec2 min_size, ImVec2 max_size);

// Called exactly once at the app frame entry, before any view submits input or dialogs.
struct EscapeInput {
  bool pressed = false;
  bool text_claim = false;
  bool modal_claim = false;
};
EscapeInput ReadFrameEscape();
void SetFrameEscapeLayer(EscapeLayer layer);
bool TextEscapeRequested();
void RememberPopupEscapeOwner();

enum class ModalKind { kConfirmation, kNotice, kCustom };
enum class ModalOutcome { kAccepted, kCancelled };
struct ModalDialog {
  uint64_t id;
  ModalKind kind = ModalKind::kConfirmation;
  std::string title;
  std::string message;
  std::optional<WindowSpec> window{};
};
struct ModalResult {
  uint64_t id;
  ModalOutcome outcome;
};
class ModalDialogQueue {
 public:
  void Push(ModalDialog dialog);
  void UpdateMessage(uint64_t id, std::string message);
  const ModalDialog* Front() const { return pending_.empty() ? nullptr : &pending_.front(); }
  size_t Size() const { return pending_.size(); }
  void Clear() { pending_.clear(); }

 private:
  friend std::optional<ModalResult> DrawModalDialog(
      const char*, ModalDialogQueue&, const std::function<std::optional<ModalOutcome>(const ModalDialog&)>&);
  std::deque<ModalDialog> pending_;
  ImGuiID active_popup_id_ = 0;  // presentation only; lets Clear close exactly this host's popup
};
// Custom body is borrowed for this frame only. Every kind routes Esc and the title close to cancel;
// no scene mutations, callbacks, buffers or model pointers are queued.
std::optional<ModalResult> DrawModalDialog(
    const char* id, ModalDialogQueue& queue,
    const std::function<std::optional<ModalOutcome>(const ModalDialog&)>& custom_body = {});

}  // namespace lumice::gui::components
