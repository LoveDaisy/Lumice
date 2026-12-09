#pragma once

#include <string>

#include "gui/components/card_list.hpp"

namespace lumice::gui {

// Shared display projection for the same scene entry in either workspace.
struct CrystalCard {
  EntryId id;
  std::string title, subtitle, badges;
  bool enabled;
  components::Card Record(components::Rows<components::Command> actions = {}) const {
    return { id.value, title.c_str(), subtitle.c_str(), badges.c_str(), enabled, actions };
  }
};
CrystalCard DescribeCrystalCard(const GuiState& state, const EntryCard& entry);
void DrawCrystalCardThumbnail(const GuiState& state, const components::Card& card, components::CanvasRect rect);

}  // namespace lumice::gui
