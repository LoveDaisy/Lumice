#pragma once

#include <initializer_list>
#include <utility>

#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "imgui.h"
#include "imgui_internal.h"

namespace lumice::gui::components {

// Balanced presentation scopes. No widget, model, session state or input admission lives here.
class DisabledControls {
 public:
  explicit DisabledControls(bool disabled = true) { ImGui::BeginDisabled(disabled); }
  ~DisabledControls() { ImGui::EndDisabled(); }
  DisabledControls(const DisabledControls&) = delete;
  DisabledControls& operator=(const DisabledControls&) = delete;
};
class ControlWidth {
 public:
  explicit ControlWidth(float width) { ImGui::PushItemWidth(width); }
  ~ControlWidth() { ImGui::PopItemWidth(); }
  ControlWidth(const ControlWidth&) = delete;
  ControlWidth& operator=(const ControlWidth&) = delete;
};
class ControlGroup {
 public:
  ControlGroup() { ImGui::BeginGroup(); }
  ~ControlGroup() { ImGui::EndGroup(); }
  ControlGroup(const ControlGroup&) = delete;
  ControlGroup& operator=(const ControlGroup&) = delete;
};
class TextWrap {
 public:
  explicit TextWrap(float right = 0) { ImGui::PushTextWrapPos(right); }
  ~TextWrap() { ImGui::PopTextWrapPos(); }
  TextWrap(const TextWrap&) = delete;
  TextWrap& operator=(const TextWrap&) = delete;
};
class ControlColors {
 public:
  ControlColors(ImGuiCol key, ImVec4 value) : count_(1) { ImGui::PushStyleColor(key, value); }
  ControlColors(std::initializer_list<std::pair<ImGuiCol, ImVec4>> colors, bool enabled = true)
      : count_(enabled ? static_cast<int>(colors.size()) : 0) {
    if (enabled) {
      for (const auto& color : colors) {
        ImGui::PushStyleColor(color.first, color.second);
      }
    }
  }
  ~ControlColors() { ImGui::PopStyleColor(count_); }
  ControlColors(const ControlColors&) = delete;
  ControlColors& operator=(const ControlColors&) = delete;

 private:
  int count_;
};
class CurrentSegmentStyle {
 public:
  explicit CurrentSegmentStyle(bool selected = true) : selected_(selected) {
    if (selected_) {
      PushCurrentSegmentStyle();
    }
  }
  ~CurrentSegmentStyle() {
    if (selected_) {
      ImGui::PopStyleColor(4);
    }
  }
  CurrentSegmentStyle(const CurrentSegmentStyle&) = delete;
  CurrentSegmentStyle& operator=(const CurrentSegmentStyle&) = delete;

 private:
  bool selected_;
};
class ControlFlag {
 public:
  ControlFlag(ImGuiItemFlags flag, bool value, bool enabled = true) : enabled_(enabled) {
    if (enabled_) {
      ImGui::PushItemFlag(flag, value);
    }
  }
  ~ControlFlag() {
    if (enabled_) {
      ImGui::PopItemFlag();
    }
  }
  ControlFlag(const ControlFlag&) = delete;
  ControlFlag& operator=(const ControlFlag&) = delete;

 private:
  bool enabled_;
};
class LayoutStyle {
 public:
  LayoutStyle(ImGuiStyleVar key, float value) { ImGui::PushStyleVar(key, value); }
  LayoutStyle(ImGuiStyleVar key, ImVec2 value) { ImGui::PushStyleVar(key, value); }
  ~LayoutStyle() { ImGui::PopStyleVar(); }
  LayoutStyle(const LayoutStyle&) = delete;
  LayoutStyle& operator=(const LayoutStyle&) = delete;
};
struct ItemPresentation {
  bool hovered, active, committed;
  ImVec2 min, max, size;
};
inline ItemPresentation InspectItem(ImGuiHoveredFlags flags = 0) {
  return { ImGui::IsItemHovered(flags), ImGui::IsItemActive(),   ImGui::IsItemDeactivatedAfterEdit(),
           ImGui::GetItemRectMin(),     ImGui::GetItemRectMax(), ImGui::GetItemRectSize() };
}
struct LayoutMetrics {
  float width, cursor_x, cursor_y;
  ImVec2 content_max;
  float line_with_spacing;
};
inline LayoutMetrics ReadLayout() {
  return { ImGui::GetWindowWidth(), ImGui::GetCursorPosX(), ImGui::GetCursorPosY(), ImGui::GetContentRegionMax(),
           ImGui::GetFrameHeightWithSpacing() };
}
inline void PlaceControl(ImVec2 local) {
  ImGui::SetCursorPos(local);
}
inline void PlaceControlX(float x) {
  ImGui::SetCursorPosX(x);
}
inline void PlaceControlY(float y) {
  ImGui::SetCursorPosY(y);
}
inline void NextControlWidth(float width) {
  ImGui::SetNextItemWidth(width);
}
// Keep the current geometry until a click outside the editor reaches its release target.
inline bool CanCollapseInlineEdit() {
  return !ImGui::IsItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
}
inline void FocusNextControl() {
  ImGui::SetKeyboardFocusHere(0);
}
inline ImVec4 ControlColor(ImGuiCol color) {
  return ImGui::GetStyleColorVec4(color);
}
inline void DrawSectionHeading(const char* text) {
  ImGui::SeparatorText(text);
}
inline void DrawSectionHeading(const char* text, const char* help_id, const char* help) {
  ImGui::SeparatorTextEx(0, text, nullptr, InfoIconAdvance());
  InfoIcon(help_id, "%s", help);
}
template <typename... Args>
void DrawStatusText(ImVec4 color, const char* format, Args... args) {
  const ControlColors colors{ { ImGuiCol_Text, color } };
  if constexpr (sizeof...(Args) == 0) {
    ImGui::TextUnformatted(format);
  } else {
    ImGui::Text(format, args...);
  }
}
inline void SetDisclosureOpen(bool open, ImGuiCond condition = 0) {
  ImGui::SetNextItemOpen(open, condition);
}
// Align a newly inserted section with the top of its scrolling form. Call after its heading.
inline void RevealFormSection() {
  ImGui::SetScrollHereY(0);
}
inline void FollowLogTail(float tolerance = 20) {
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - tolerance) {
    ImGui::SetScrollHereY(1);
  }
}

}  // namespace lumice::gui::components
