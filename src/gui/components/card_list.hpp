#pragma once

#include "gui/components/controls.hpp"

namespace lumice::gui::components {

enum class CardMode { kCompact, kReorderable };
struct Card {
  uint64_t id;
  const char* title;
  const char* subtitle = "";
  const char* badges = "";
  bool enabled = true;
  Rows<Command> actions{};
  bool selectable = true;
};
struct CardListSpec {
  CardMode mode = CardMode::kCompact;
  std::optional<uint64_t> selected{};
  float height = 72;  // design units per card
  float thumbnail_width = 0;
  // Passive ink only, clipped to the reserved slot. Callback and cards are borrowed for this draw.
  std::function<void(const Card&, CanvasRect)> thumbnail{};
  uint64_t creation_sequence = 0;  // zero = no creation request
  std::optional<uint64_t> created_id{};
  bool select_on_press = false;
  bool vertical_actions = false;
  bool child_cards = false;
  float footer_height = 0;  // interactive footer is excluded from the card selection target
  std::function<void(const Card&)> footer{};
};
struct CardListState {
  uint64_t last_creation_sequence = 0;
  std::optional<uint64_t> pulse_id{};
  float pulse_remaining = 0;  // view-local seconds; never a model frame clock
};
struct CardReorder {
  uint64_t from_id, to_id;
};
struct CardToggle {
  uint64_t id;
  bool enabled;
};
struct CardAction {
  uint64_t id;
  std::string command;
};
struct CardListEdit {
  std::optional<uint64_t> selected;
  std::optional<CardReorder> reorder;
  std::optional<CardToggle> toggle;
  std::optional<CardAction> action;
};
CardListEdit DrawCardList(const char* id, Rows<Card> cards, CardListSpec spec, CardListState& state);

}  // namespace lumice::gui::components
