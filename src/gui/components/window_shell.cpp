#include "gui/components/window_shell.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "gui/components/controls.hpp"
#include "gui/components/picture_input.hpp"
#include "gui/theme.hpp"

namespace lumice::gui::components {

bool DrawFloatingWindow(const char* id, const char* title, bool* open, WindowSpec spec, FloatingWindowState& state,
                        const std::function<void()>& body) {
  if (open && !*open) {
    return false;
  }
  const std::string name = std::string(title) == id ? std::string(title) : std::string(title) + "###" + id;
  const bool scale_changed = state.previous_scale != CurrentUiScale();
  if (scale_changed) {
    ResetHeightFollow(state.height);
    state.flex = {};
  }
  PrepareFloatingWindow(ImVec2(UiPx(spec.default_size.x), UiPx(spec.default_size.y)), state.previous_scale);
  const auto* viewport = ImGui::GetMainViewport();
  const float max_w = std::max(1.0f, viewport->WorkSize.x);
  const float max_h = std::max(
      1.0f, spec.max_height > 0 ? UiPx(spec.max_height) : ClampedSecondaryWindowMaxHeight(viewport->WorkSize.y));
  const float min_w = std::min(UiPx(spec.min_size.x), max_w);
  const float min_h = std::min(std::max(UiPx(spec.min_size.y), state.flex.fixed_height + state.flex.minimum), max_h);
  const float width = std::clamp(UiPx(spec.default_size.x), min_w, max_w);
  ImGui::SetNextWindowSizeConstraints(ImVec2(spec.fixed_width ? width : min_w, min_h),
                                      ImVec2(spec.fixed_width ? width : max_w, max_h));
  if (spec.height_follows_content) {
    const float requested = BeginHeightFollow(state.height, name.c_str(), min_h, max_h);
    // The first frame keeps PrepareFloatingWindow's useful default footprint, then follows the
    // measured content. Auto-fitting an empty first frame would starve a flexible body's budget.
    if (requested > 0) {
      const auto* existing = ImGui::FindWindowByName(name.c_str());
      const float retained_width = !scale_changed && existing ? existing->Size.x : width;
      ImGui::SetNextWindowSize(ImVec2(spec.fixed_width ? width : retained_width, requested), ImGuiCond_Always);
    }
  }
  state.flex.maximum_height = max_h;
  state.flex.fill_available = !spec.height_follows_content || !state.height.follows_content;
  const bool visible = ImGui::Begin(name.c_str(), open, spec.flags | ImGuiWindowFlags_NoDocking);
  if (visible) {
    state.flex.pane_height = 0;
    body();
    const float measured = MeasureCurrentWindowContentHeight();
    if (state.flex.pane_height > 0) {
      state.flex.fixed_height = measured - state.flex.pane_height;
    }
    if (spec.height_follows_content) {
      EndHeightFollow(state.height);
    }
  }
  ImGui::End();
  return visible;
}

void DrawFlexPane(const char* id, FlexPaneState& state, float preferred_height, float minimum_height,
                  float footer_height, const std::function<void()>& body) {
  state.minimum = UiPx(minimum_height);
  const float available = ImGui::GetContentRegionAvail().y - UiPx(footer_height);
  // Once measured, fixed chrome includes the real footer. Reusing the first-frame reserve
  // while following measured content would shrink the window by reserve-minus-footer every frame.
  const float room = state.fixed_height > 0 ?
                         (state.fill_available ? ImGui::GetWindowHeight() : state.maximum_height) - state.fixed_height :
                         available;
  state.pane_height =
      std::floor(std::max(state.minimum, state.fill_available ? room : std::min(UiPx(preferred_height), room)));
  if (ImGui::BeginChild(id, ImVec2(0, state.pane_height))) {
    body();
  }
  ImGui::EndChild();
}

void ModalDialogQueue::Push(ModalDialog dialog) {
  // Repeated command submission is idempotent while the request is already queued.
  for (const auto& pending : pending_) {
    if (pending.id == dialog.id) {
      return;
    }
  }
  pending_.push_back(std::move(dialog));
}

std::optional<ModalResult> DrawModalDialog(
    const char* id, ModalDialogQueue& queue,
    const std::function<std::optional<ModalOutcome>(const ModalDialog&)>& custom_body) {
  const auto* front = queue.Front();
  const std::string name = front ? front->title + "###" + id + "/" + std::to_string(front->id) : "";
  const ImGuiID popup_id = front ? ImGui::GetID(name.c_str()) : 0;
  if (queue.active_popup_id_ && queue.active_popup_id_ != popup_id) {
    const auto& stack = ImGui::GetCurrentContext()->OpenPopupStack;
    for (int level = 0; level < stack.Size; ++level) {
      if (stack[level].PopupId == queue.active_popup_id_) {
        ImGui::ClosePopupToLevel(level, true);
        break;
      }
    }
  }
  if (queue.active_popup_id_ != popup_id) {
    queue.escape_claimed_frame_ = -1;
  }
  queue.active_popup_id_ = popup_id;
  if (!front) {
    return std::nullopt;
  }
  const auto& dialog = *front;
  if (!ImGui::IsPopupOpen(name.c_str())) {
    ImGui::OpenPopup(name.c_str());
  }
  ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking;
  if (dialog.window) {
    const auto& spec = *dialog.window;
    ImGui::SetNextWindowSizeConstraints(
        { UiPx(spec.min_size.x), UiPx(spec.min_size.y) },
        { spec.fixed_width ? UiPx(spec.default_size.x) : FLT_MAX, ImGui::GetMainViewport()->WorkSize.y });
    ImGui::SetNextWindowSize({ UiPx(spec.default_size.x), UiPx(spec.default_size.y) }, ImGuiCond_FirstUseEver);
    flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | spec.flags;
  } else {
    ImGui::SetNextWindowSizeConstraints(ImVec2(UiPx(280), 0), ImVec2(UiPx(640), ImGui::GetMainViewport()->WorkSize.y));
  }
  bool open = true;
  std::optional<ModalOutcome> outcome;
  if (ImGui::BeginPopupModal(name.c_str(), &open, flags)) {
    const bool editing = ImGui::GetActiveID() != 0;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + UiPx(400));
    ImGui::TextUnformatted(dialog.message.c_str());
    ImGui::PopTextWrapPos();
    if (dialog.kind == ModalKind::kCustom && custom_body) {
      outcome = custom_body(dialog);
    } else if (dialog.kind != ModalKind::kCustom) {
      const Command commands[] = { { "accept", dialog.kind == ModalKind::kNotice ? "OK" : "Confirm" },
                                   { "cancel", "Cancel" } };
      if (auto action = DrawCommands("actions", { commands, dialog.kind == ModalKind::kNotice ? 1u : 2u })) {
        outcome = *action == "accept" ? ModalOutcome::kAccepted : ModalOutcome::kCancelled;
      }
    }
    // NewFrame may already have closed a child popup or cleared an editor's active ID for Esc.
    // Preserve that prior-frame claim so the same key edge cannot cancel this modal as well.
    const int frame = ImGui::GetFrameCount();
    const bool claimed_before_frame = queue.escape_claimed_frame_ == frame - 1;
    const bool claimed_now =
        editing || ImGui::GetActiveID() != 0 || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    if (claimed_now) {
      queue.escape_claimed_frame_ = frame;
    }
    if (!claimed_before_frame && !claimed_now && ImGui::GetTopMostPopupModal() == ImGui::GetCurrentWindow() &&
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      outcome = ModalOutcome::kCancelled;
    }
    if (!open) {
      outcome = ModalOutcome::kCancelled;
    }
    if (outcome) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  } else if (!open) {
    outcome = ModalOutcome::kCancelled;
  }
  if (!outcome) {
    return std::nullopt;
  }
  const ModalResult result{ dialog.id, *outcome };
  queue.pending_.pop_front();
  return result;
}

void ResetWindowLayout(const char* name, ImVec2 size) {
  if (auto* window = ImGui::FindWindowByName(name)) {
    window->Size = window->SizeFull = { UiPx(size.x), UiPx(size.y) };
    window->SetWindowSizeAllowFlags |= ImGuiCond_FirstUseEver;
  }
}

}  // namespace lumice::gui::components
