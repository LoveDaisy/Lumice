#include "gui/components/text_navigation.hpp"

#include <cstring>

#include "gui/components/window_shell.hpp"

namespace lumice::gui::components {
namespace {
ImGuiID g_pending_text = 0;
void AppendCharacters(char* buffer, size_t capacity, const ImVector<ImWchar>& characters) {
  if (!buffer || capacity == 0) {
    return;
  }
  size_t used = std::strlen(buffer);
  for (const auto character : characters) {
    if (!character) {
      continue;
    }
    char utf8[5];
    const char* encoded = ImTextCharToUtf8(utf8, static_cast<unsigned>(character));
    const size_t length = std::strlen(encoded);
    if (used + length + 1 > capacity) {
      break;
    }
    std::memcpy(buffer + used, encoded, length);
    used += length;
  }
  buffer[used] = '\0';
}
}  // namespace
ImGuiID ControlIdentity(const char* label) {
  return ImGui::GetID(label);
}
ImGuiID ActiveControl() {
  return ImGui::GetActiveID();
}
bool TextHandoffPending() {
  return g_pending_text != 0;
}
ViewTiming ReadViewTiming() {
  return { ImGui::GetTime(), ImGui::GetIO().DeltaTime, ImGui::GetFrameCount() };
}
size_t WrappedTextPrefix(const char* begin, const char* end, float width) {
  auto* font = ImGui::GetFont();
  return static_cast<size_t>(font->CalcWordWrapPositionA(ImGui::GetFontSize() / font->FontSize, begin, end, width) -
                             begin);
}
void TextHandoff::Stop() {
  if (auto* context = ImGui::GetCurrentContext()) {
    if (active && context->NavActivateId == target_id) {
      context->NavActivateId = context->NavActivateDownId = context->NavActivatePressedId = 0;
      context->NavActivateFlags = ImGuiActivateFlags_None;
    }
    if (settled_frame >= 0) {
      if (auto* input = ImGui::GetInputTextState(target_id)) {
        if (input->WantReloadUserBuf) {
          input->ReloadUserBufAndKeepSelection();
        }
      } else {
        context->InputTextState.WantReloadUserBuf = false;
      }
    }
  }
  if (g_pending_text == target_id) {
    g_pending_text = 0;
  }
  active = false;
  target_uid = UINT64_MAX;
  target_id = 0;
  settled_frame = -1;
  characters_.clear();
}
void TextHandoff::Arm(uint64_t key, ImGuiID id) {
  Stop();
  active = true;
  target_uid = key;
  target_id = g_pending_text = id;
}
void TextHandoff::Deliver(char* buffer, size_t capacity) {
  AppendCharacters(buffer, capacity, characters_);
  characters_.clear();
}
void TextHandoff::ConsumeCharacters(char* buffer, size_t capacity) {
  auto& queued = ImGui::GetIO().InputQueueCharacters;
  AppendCharacters(buffer, capacity, queued);
  queued.resize(0);
}
void TextHandoff::BeginFrame() {
  if (active && ActiveControl() == 0) {
    auto& context = *ImGui::GetCurrentContext();
    if (context.NavActivateId && context.NavActivateId != target_id) {
      context.NavActivateId = context.NavActivateDownId = context.NavActivatePressedId = 0;
      context.NavActivateFlags = ImGuiActivateFlags_None;
    }
  }
}
void TextHandoff::TabAway(char* buffer, size_t capacity) {
  if (!active || ActiveControl() != 0 || !ImGui::IsKeyPressed(ImGuiKey_Tab)) {
    return;
  }
  Deliver(buffer, capacity);
  ConsumeCharacters(buffer, capacity);
  const auto anchor = target_id;
  Stop();
  auto& context = *ImGui::GetCurrentContext();
  ImGui::SetFocusID(anchor, context.CurrentWindow);
  ImGui::NavMoveRequestCancel();
  context.NavTabbingDir = ImGui::GetIO().KeyShift ? -1 : 1;
  ImGui::NavMoveRequestSubmit(ImGuiDir_None, context.NavTabbingDir < 0 ? ImGuiDir_Up : ImGuiDir_Down,
                              ImGuiNavMoveFlags_IsTabbing | ImGuiNavMoveFlags_Activate,
                              ImGuiScrollFlags_KeepVisibleEdgeX | ImGuiScrollFlags_KeepVisibleEdgeY);
  context.NavTabbingCounter = -1;
}
TextHandoff::Event TextHandoff::BeforeField(ImGuiID id, char* buffer, size_t capacity) {
  if (!active || target_id != id) {
    return Event::kNone;
  }
  const auto active_id = ActiveControl();
  if ((active_id != 0 && active_id != id) || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    Deliver(buffer, capacity);
    Stop();
  } else if (active_id == 0) {
    if (TextEscapeRequested()) {
      Stop();
      return Event::kCancel;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
      Deliver(buffer, capacity);
      ConsumeCharacters(buffer, capacity);
      Stop();
      return Event::kEnter;
    }
    auto& queued = ImGui::GetIO().InputQueueCharacters;
    for (const auto character : queued) {
      characters_.push_back(character);
    }
    queued.resize(0);
    if (ImGui::GetCurrentContext()->NavActivateId != id) {
      ImGui::SetKeyboardFocusHere(0);
      return Event::kFocus;
    }
  }
  return Event::kNone;
}
void TextHandoff::AfterField(ImGuiID id, char* buffer, size_t capacity) {
  if (active && settled_frame < 0 && target_id == id && ActiveControl() == id) {
    Deliver(buffer, capacity);
    if (auto* input = ImGui::GetInputTextState(id)) {
      input->ReloadUserBufAndMoveToEnd();
    }
    ImGui::SetShortcutRouting(ImGuiKey_Escape, ImGuiInputFlags_Repeat, id);
    settled_frame = ImGui::GetFrameCount();
  }
}
void TextHandoff::EndFrame(bool focus_submitted, char* buffer, size_t capacity) {
  if (focus_submitted && active && ActiveControl() != 0 && ActiveControl() != target_id) {
    ImGui::NavMoveRequestCancel();
    Deliver(buffer, capacity);
    Stop();
  }
  if (active && settled_frame >= 0 && ImGui::GetFrameCount() != settled_frame) {
    Stop();
  }
}

}  // namespace lumice::gui::components
