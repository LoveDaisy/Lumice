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
  int link_group = 0;  // zero = unshared; positive indices are assigned by the host
  bool number_link_group = false;
  const char* link_tooltip = nullptr;
};
// Shared across lists in a workspace. Hover is buffered once per frame so traversal order
// cannot favor siblings drawn before or after the hovered card.
struct CardRelations {
  int frame = -1;
  std::optional<uint64_t> hovered{}, next_hovered{};
  int group = 0, next_group = 0;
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
  float inner_padding = 6;  // design units, on all four sides
  // Optional body replaces title/subtitle/badges within the padded middle column.
  // Submitted before the card hit target so an inset control owns its press, including link-pick mode.
  std::function<void(const Card&, CanvasRect)> inset{};
  std::optional<uint64_t> reveal{};
  std::function<void(const Card&, CanvasRect)> body{};
  // Non-child rows can grow to fit a wrapped body. Both width and height are in screen units.
  std::function<float(const Card&, float)> measure_body{};
  float footer_height = 0;  // interactive footer, below body and strictly inside the middle column
  std::function<void(const Card&)> footer{};
  CardRelations* relations = nullptr;
  int selected_link_group = 0;
  bool editing = false;
  const char* disabled_reason = nullptr;  // help for a nonselectable card, outside its dimmed ink scope
};
struct CardListState {
  uint64_t last_creation_sequence = 0;
  std::optional<uint64_t> pulse_id{};
  float pulse_remaining = 0;  // view-local seconds; never a model frame clock
};
struct CardReorder {
  uint64_t from_id, to_id;
  bool insert_after = false;  // target gap in the current (pre-removal) list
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
