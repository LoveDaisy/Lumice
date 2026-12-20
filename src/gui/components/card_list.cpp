#include "gui/components/card_list.hpp"

#include <algorithm>
#include <cstring>

#include "IconsFontAwesome6.h"
#include "gui/group_swatch.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "imgui_internal.h"

namespace lumice::gui::components {
namespace {
struct DragCard {
  ImGuiID list;
  uint64_t id;
};
constexpr const char* kPayload = "lumice.component.card";
void Border(ImDrawList* ink, CanvasRect rect, bool dashed, ImU32 color, float thickness) {
  rect.min.x += UiPx(1);
  rect.min.y += UiPx(1);
  rect.max.x -= UiPx(1);
  rect.max.y -= UiPx(1);
  if (!dashed) {
    ink->AddRect(rect.min, rect.max, color, UiPx(4), 0, UiPx(thickness));
    return;
  }
  const ImVec2 corners[]{ rect.min, { rect.max.x, rect.min.y }, rect.max, { rect.min.x, rect.max.y }, rect.min };
  for (int i = 0; i < 4; ++i) {
    DrawDashedCanvasLine(rect, corners[i], corners[i + 1], color, UiPx(thickness));
  }
}
}  // namespace

CardListEdit DrawCardList(const char* id, Rows<Card> cards, CardListSpec spec, CardListState& state) {
  CardListEdit edit;
  ImGui::PushID(id);
  const ImGuiID list = ImGui::GetID("list");
  if (spec.relations && spec.relations->frame != ImGui::GetFrameCount()) {
    auto& r = *spec.relations;
    r.frame = ImGui::GetFrameCount();
    r.hovered = r.next_hovered;
    r.group = r.next_group;
    r.next_hovered.reset();
    r.next_group = 0;
  }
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
    auto* gap_ink = ImGui::GetWindowDrawList();
    if (spec.child_cards) {
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
      ImGui::BeginChild(
          "##card", ImVec2(0, UiPx(spec.height)), ImGuiChildFlags_None,
          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
      ImGui::PopStyleVar();
    }
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float full_width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = UiPx(spec.height), padding = UiPx(spec.inner_padding);
    ImVec2 end(start.x + full_width, start.y + height);
    CanvasRect inner{ { start.x + padding, start.y + padding }, { end.x - padding, end.y - padding } };
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    float action_width = 0;
    if (spec.mode == CardMode::kReorderable) {
      for (const auto& action : card.actions) {
        const char* caption = spec.vertical_actions && action.icon ? action.icon : action.caption;
        const float width = action.slot_width > 0 ? action.slot_width : ToolbarGroupButtonWidth({ caption });
        action_width = spec.vertical_actions ? std::max(action_width, width) : action_width + width + spacing;
      }
    }
    const float body_right = inner.max.x - (action_width > 0 ? action_width + spacing : 0);
    const bool has_thumbnail = spec.thumbnail && spec.thumbnail_width > 0;
    const float side = has_thumbnail ? std::min(UiPx(spec.thumbnail_width), inner.max.y - inner.min.y) : 0;
    const std::string badge =
        card.link_group && action_width == 0 ?
            std::string(ICON_FA_LINK) + (card.number_link_group ? " " + std::to_string(card.link_group) : "") :
            "";
    const float badge_space = badge.empty() ? 0 : ImGui::CalcTextSize(badge.c_str()).x + spacing;
    if (spec.measure_body && !spec.child_cards) {
      const float left = inner.min.x + (has_thumbnail ? side + spacing : 0);
      const float needed = spec.measure_body(card, body_right - badge_space - left) + UiPx(spec.footer_height);
      inner.max.y = std::max(inner.max.y, inner.min.y + needed);
      end.y = inner.max.y + padding;
    }
    const float top = inner.min.y + (inner.max.y - inner.min.y - side) * .5f;
    const ImRect handle = has_thumbnail ? ImRect({ inner.min.x, top }, { inner.min.x + side, top + side }) :
                                          ImRect(inner.min, { body_right, inner.max.y });
    if (spec.reveal == card.id)
      ImGui::ScrollToRect(ImGui::GetCurrentWindow(), ImRect(start, end), ImGuiScrollFlags_KeepVisibleEdgeY);
    if (spec.inset) {
      spec.inset(card, { { has_thumbnail ? handle.Max.x + spacing : inner.min.x, inner.min.y },
                         { body_right, inner.max.y - UiPx(spec.footer_height) } });
    }
    const bool reorderable = spec.mode == CardMode::kReorderable && card.selectable && !spec.select_on_press;
    ImGui::SetCursorScreenPos(inner.min);
    ImGui::BeginDisabled(!card.selectable);
    if (ImGui::InvisibleButton(
            "###card", ImVec2(std::max(1.0f, body_right - inner.min.x), std::max(1.0f, inner.max.y - inner.min.y)),
            spec.select_on_press ? ImGuiButtonFlags_PressedOnClick : 0)) {
      edit.selected = card.id;
    }
    ImGui::EndDisabled();
    if (reorderable) {
      // Classify the press origin relative to the item, so scrolling cannot move the
      // handle away from its own captured press. Crossing from body to handle never reclassifies it.
      const auto offset = ImGui::GetCurrentContext()->ActiveIdClickOffset;
      const ImVec2 press(inner.min.x + offset.x, inner.min.y + offset.y);
      bool dragging = false;
      if (handle.Contains(press) && ImGui::BeginDragDropSource()) {
        const DragCard payload{ list, card.id };
        ImGui::SetDragDropPayload(kPayload, &payload, sizeof(payload));
        ImGui::TextUnformatted(card.title);
        ImGui::EndDragDropSource();
        dragging = true;
      }
      if (dragging || (ImGui::IsItemHovered() && handle.Contains(ImGui::GetIO().MousePos))) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        SetWrappedTooltip("Drag to reorder. Click to edit.");
      }
      if (ImGui::BeginDragDropTargetCustom(ImRect(start, { body_right, end.y }), ImGui::GetID("drop"))) {
        const auto* payload = ImGui::GetDragDropPayload();
        if (payload && payload->IsDataType(kPayload) && payload->DataSize == sizeof(DragCard)) {
          DragCard source{};
          std::memcpy(&source, payload->Data, sizeof(source));
          const auto from = std::find_if(cards.begin(), cards.end(), [&](const Card& c) { return c.id == source.id; });
          const bool after = ImGui::GetIO().MousePos.y >= (start.y + end.y) * .5f;
          const auto gap = &card - cards.begin() + (after ? 1 : 0);
          if (source.list == list && from != cards.end() && gap != from - cards.begin() &&
              gap != from - cards.begin() + 1) {
            constexpr auto flags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
            if (const auto* accepted = ImGui::AcceptDragDropPayload(kPayload, flags)) {
              const float half_gap = ImGui::GetStyle().ItemSpacing.y * .5f;
              const float y = after ? end.y + half_gap : start.y - half_gap;
              gap_ink->AddLine({ start.x + UiPx(2), y }, { end.x - UiPx(2), y }, ImGui::GetColorU32(AccentColor()),
                               UiPx(2));
              if (accepted->IsDelivery()) {
                edit.reorder = CardReorder{ source.id, card.id, after };
              }
            }
          }
        }
        ImGui::EndDragDropTarget();
      }
    }
    auto* ink = ImGui::GetWindowDrawList();
    if (!card.enabled) {
      ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ImGui::GetStyle().DisabledAlpha);
    }
    float text_x = inner.min.x;
    if (has_thumbnail) {
      const CanvasRect slot{ handle.Min, handle.Max };
      ink->PushClipRect(slot.min, slot.max, true);
      spec.thumbnail(card, slot);
      ink->PopClipRect();
      text_x = slot.max.x + spacing;
    }
    const CanvasRect body{ { text_x, inner.min.y },
                           { body_right - badge_space, inner.max.y - UiPx(spec.footer_height) } };
    ink->PushClipRect(body.min, body.max, true);
    if (spec.body) {
      spec.body(card, body);
    } else {
      const int rows = card.badges && *card.badges ? 3 : 2;
      const float text_height = rows * ImGui::GetTextLineHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y;
      ImGui::SetCursorScreenPos({ text_x, body.min.y + std::max(0.0f, (body.max.y - body.min.y - text_height) * .5f) });
      ImGui::BeginGroup();
      ImGui::TextUnformatted(card.title);
      ImGui::TextDisabled("%s", card.subtitle);
      if (rows == 3) {
        ImGui::TextUnformatted(card.badges);
      }
      ImGui::EndGroup();
    }
    ink->PopClipRect();
    if (!card.enabled) {
      ImGui::PopStyleVar();
    }
    // The interactive footer owns its availability and disabled-control alpha.
    // Keep it outside the passive-body scope so unavailable controls dim exactly once.
    if (spec.footer && spec.footer_height > 0) {
      ImGui::SetCursorScreenPos({ text_x, body.max.y });
      ImGui::BeginChild(
          "footer", { std::max(1.0f, body_right - text_x), UiPx(spec.footer_height) }, ImGuiChildFlags_None,
          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
      spec.footer(card);
      ImGui::EndChild();
    }
    if (spec.mode == CardMode::kReorderable && card.actions.size) {
      ImGui::SetCursorScreenPos({ body_right + spacing, inner.min.y });
      ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, UiPx(2)));
      ImGui::PushID("actions");
      float action_x = body_right + spacing;
      for (size_t i = 0; i < card.actions.size; ++i) {
        ImGui::SetCursorScreenPos(
            { action_x, inner.min.y + (spec.vertical_actions ? i * (ImGui::GetFrameHeight() + UiPx(2)) : 0) });
        const auto& command = card.actions.data[i];
        const bool link = card.link_group && std::strcmp(command.key, "link") == 0;
        const bool dim = !card.enabled && std::strcmp(command.key, "toggle") == 0;
        if (link || dim) {
          ImGui::PushStyleColor(ImGuiCol_Text, link ? GroupSwatchColor(card.link_group) :
                                                      ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        }
        if (auto action = DrawCommands("", { &command, 1 },
                                       { !spec.vertical_actions, spec.vertical_actions ? action_width : 0 })) {
          if (*action == "toggle") {
            edit.toggle = CardToggle{ card.id, !card.enabled };
          } else {
            edit.action = CardAction{ card.id, *action };
          }
        }
        if (link) {
          ink->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                       ImGui::GetColorU32(GroupSwatchColor(card.link_group)), UiPx(3));
        }
        if (link || dim) {
          ImGui::PopStyleColor();
        }
        if (!spec.vertical_actions) {
          action_x = ImGui::GetItemRectMax().x + spacing;
        }
      }
      ImGui::PopID();
      ImGui::PopStyleVar();
    } else if (!badge.empty()) {
      ImGui::SetCursorScreenPos({ inner.max.x - ImGui::CalcTextSize(badge.c_str()).x, inner.min.y });
      ImGui::PushStyleColor(ImGuiCol_Text, GroupSwatchColor(card.link_group));
      ImGui::TextUnformatted(badge.c_str());
      ImGui::PopStyleColor();
      ItemTooltip(card.link_tooltip);
    }
    const bool hovered =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(start, end);
    if (hovered && !card.selectable && spec.disabled_reason) {
      SetWrappedTooltip("%s", spec.disabled_reason);
    }
    if (hovered && spec.relations) {
      spec.relations->next_hovered = card.id;
      spec.relations->next_group = card.link_group;
    }
    const bool selected = spec.selected == card.id;
    const bool sibling = card.link_group && spec.selected && !selected && card.link_group == spec.selected_link_group;
    const bool hover_sibling = card.link_group && spec.relations && spec.relations->group == card.link_group &&
                               spec.relations->hovered != card.id && !hovered;
    float alpha = 0, thickness = 1;
    bool dashed = false;
    if (hovered || hover_sibling) {
      alpha = hovered ? .55f : .40f;
      thickness = 1.5f;
      dashed = !hovered;
    }
    if (selected || sibling) {
      alpha = spec.editing ? (selected ? 1.0f : .65f) : (selected ? .75f : .50f);
      thickness = selected || spec.editing ? 2 : 1.5f;
      dashed = sibling;
    }
    // Final pass; every content slot and child clip is inset from this frame.
    Border(ink, { start, end }, dashed,
           alpha ? ImGui::GetColorU32(AccentColor(alpha)) : ImGui::GetColorU32(ImGuiCol_Border), thickness);
    if (state.pulse_id == card.id && state.pulse_remaining > 0) {
      ink->AddRect({ start.x + UiPx(3), start.y + UiPx(3) }, { end.x - UiPx(3), end.y - UiPx(3) },
                   ImGui::GetColorU32(AccentColor(state.pulse_remaining / .8f)), UiPx(3));
    }
    ImGui::SetCursorScreenPos({ start.x, end.y });
    ImGui::Dummy({ 0, 0 });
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
