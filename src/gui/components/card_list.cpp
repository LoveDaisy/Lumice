#include "gui/components/card_list.hpp"

#include <algorithm>
#include <cstring>

#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"

namespace lumice::gui::components {
namespace {
struct DragCard {
  ImGuiID list;
  uint64_t id;
};
constexpr const char* kPayload = "lumice.component.card";
}  // namespace

CardListEdit DrawCardList(const char* id, Rows<Card> cards, CardListSpec spec, CardListState& state) {
  CardListEdit edit;
  ImGui::PushID(id);
  const ImGuiID list = ImGui::GetID("list");
  if (spec.creation_sequence != state.last_creation_sequence) {
    state.last_creation_sequence = spec.creation_sequence;
    state.pulse_id = spec.creation_sequence ? spec.created_id : std::nullopt;
    state.pulse_remaining = state.pulse_id ? 0.8f : 0;
  }
  bool pulse_present = false;
  for (const auto& card : cards) {
    pulse_present |= state.pulse_id == card.id;
    const std::string key = std::to_string(card.id);
    ImGui::PushID(key.c_str());
    if (spec.child_cards) {
      ImGui::BeginChild("##card", ImVec2(0, UiPx(spec.height) + ImGui::GetStyle().WindowPadding.y * 2),
                        ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    }
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float full_width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = UiPx(spec.height);
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float toggle_width = spec.mode == CardMode::kReorderable ? ImGui::GetFrameHeight() + spacing : 0;
    float action_width = 0;
    if (spec.mode == CardMode::kReorderable) {
      for (const auto& action : card.actions) {
        const char* caption = spec.vertical_actions && action.icon ? action.icon : action.caption;
        const float width =
            (action.slot_width > 0 ? action.slot_width : ToolbarGroupButtonWidth({ caption })) + spacing;
        action_width = spec.vertical_actions ? std::max(action_width, width) : action_width + width;
      }
      bool enabled = card.enabled;
      if (Checkbox("###enabled", &enabled)) {
        edit.toggle = CardToggle{ card.id, enabled };
      }
      ImGui::SameLine();
    }
    const float content_width = std::max(1.0f, full_width - toggle_width - action_width);
    const ImVec2 content = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(!card.selectable);
    if (ImGui::InvisibleButton("###card", ImVec2(content_width, height - UiPx(spec.footer_height)),
                               spec.select_on_press ? ImGuiButtonFlags_PressedOnClick : 0)) {
      edit.selected = card.id;
    }
    ImGui::EndDisabled();
    const bool hovered = ImGui::IsItemHovered();
    if (spec.mode == CardMode::kReorderable) {
      if (ImGui::BeginDragDropSource()) {
        const DragCard payload{ list, card.id };
        ImGui::SetDragDropPayload(kPayload, &payload, sizeof(payload));
        ImGui::TextUnformatted(card.title);
        ImGui::EndDragDropSource();
      }
      if (ImGui::BeginDragDropTarget()) {
        if (const auto* payload = ImGui::AcceptDragDropPayload(kPayload)) {
          if (payload->DataSize == sizeof(DragCard)) {
            DragCard source{};
            std::memcpy(&source, payload->Data, sizeof(source));
            const bool exists =
                std::any_of(cards.begin(), cards.end(), [&](const Card& c) { return c.id == source.id; });
            if (source.list == list && exists && source.id != card.id) {
              edit.reorder = CardReorder{ source.id, card.id };
            }
          }
        }
        ImGui::EndDragDropTarget();
      }
    }
    const auto after = ImGui::GetCursorScreenPos();
    auto* ink = ImGui::GetWindowDrawList();
    const ImVec2 end(start.x + full_width, content.y + height);
    const bool selected = spec.selected == card.id;
    const bool pulsing = state.pulse_id == card.id && state.pulse_remaining > 0;
    const auto accent = AccentColor();
    const ImU32 border = selected || pulsing ?
                             ImGui::ColorConvertFloat4ToU32(accent) :
                             ImGui::GetColorU32(hovered ? ImGuiCol_SeparatorHovered : ImGuiCol_Border);
    ink->AddRect(start, end, border, UiPx(4), 0, UiPx(selected || pulsing ? 2 : 1));
    if (selected) {
      ink->AddLine(ImVec2(content.x + UiPx(3), content.y + UiPx(6)), ImVec2(content.x + UiPx(3), end.y - UiPx(6)),
                   border, UiPx(3));
    }
    if (pulsing) {
      ink->AddRect(ImVec2(start.x + UiPx(3), start.y + UiPx(3)), ImVec2(end.x - UiPx(3), end.y - UiPx(3)),
                   ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, state.pulse_remaining / 0.8f)), UiPx(3));
    }
    ink->PushClipRect(content, ImVec2(content.x + content_width, content.y + height), true);
    float text_x = content.x + UiPx(10);
    if (spec.thumbnail && spec.thumbnail_width > 0) {
      const CanvasRect slot{ ImVec2(text_x, content.y + UiPx(6)),
                             ImVec2(text_x + UiPx(spec.thumbnail_width), end.y - UiPx(6)) };
      ink->PushClipRect(slot.min, slot.max, true);
      spec.thumbnail(card, slot);
      ink->PopClipRect();
      text_x = slot.max.x + UiPx(8);
    }
    ImGui::SetCursorScreenPos(ImVec2(text_x, content.y + UiPx(6)));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(card.title);
    ImGui::TextDisabled("%s", card.subtitle);
    if (card.badges && *card.badges) {
      ImGui::TextUnformatted(card.badges);
    }
    ImGui::EndGroup();
    ink->PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(content.x + content_width + spacing, content.y));
    if (spec.mode == CardMode::kReorderable && card.actions.size) {
      CommandLayout layout;
      layout.columns = spec.vertical_actions ? 1 : 0;
      layout.show_text = !spec.vertical_actions;
      if (auto action = DrawCommands("actions", card.actions, layout)) {
        edit.action = CardAction{ card.id, *action };
      }
    }
    if (spec.footer && spec.footer_height > 0) {
      ImGui::SetCursorScreenPos(ImVec2(content.x + UiPx(8), end.y - UiPx(spec.footer_height)));
      ImGui::BeginChild("footer", ImVec2(std::max(1.0f, content_width - UiPx(16)), UiPx(spec.footer_height)),
                        ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
      spec.footer(card);
      ImGui::EndChild();
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, std::max(after.y - ImGui::GetStyle().ItemSpacing.y, end.y)));
    ImGui::Dummy(ImVec2(0, 0));
    if (spec.child_cards) {
      ImGui::EndChild();
    }
    ImGui::PopID();
  }
  if (!pulse_present) {
    state.pulse_remaining = 0;
    state.pulse_id.reset();
  } else {
    state.pulse_remaining = std::max(0.0f, state.pulse_remaining - ImGui::GetIO().DeltaTime);
    if (state.pulse_remaining == 0) {
      state.pulse_id.reset();
    }
  }
  ImGui::PopID();
  return edit;
}

}  // namespace lumice::gui::components
