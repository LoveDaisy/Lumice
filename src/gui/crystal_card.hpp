#pragma once

#include <string>

#include "gui/components/card_list.hpp"
#include "gui/gui_state.hpp"

namespace lumice::gui {

// Shared display projection for the same scene entry in either workspace.
struct CrystalCard {
  EntryId id;
  std::string title, subtitle, badges;
  bool enabled;
  int link_group = 0;
  bool number_link_group = false;
  std::string link_tooltip{};
  components::Card Record(components::Rows<components::Command> actions = {}) const {
    components::Card card{ id.value, title.c_str(), subtitle.c_str(), badges.c_str(), enabled, actions };
    card.link_group = link_group;
    card.number_link_group = number_link_group;
    card.link_tooltip = link_tooltip.c_str();
    return card;
  }
};
CrystalCard DescribeCrystalCard(const GuiState& state, const EntryCard& entry);
void ConfigureCrystalCardRelations(const GuiState& state, components::CardListSpec& spec);
void DrawCrystalCardThumbnail(const GuiState& state, const components::Card& card, components::CanvasRect rect);

}  // namespace lumice::gui
