#pragma once
#include "gui/gui_state.hpp"
#include "presenter/defaults_presenter.hpp"
namespace lumice::gui {
void ApplyAppPreferencesOverride(GuiState& state, const nlohmann::json& doc);
// Reset session defaults first; only the explicit app namespace may then override them.
void ResetIneligibleScalarsThenApplyAppOverride(GuiState& state, const nlohmann::json& doc, bool has_dir);
GuiState MakeNewDocumentState(std::optional<std::filesystem::path> dir = std::nullopt);
}  // namespace lumice::gui
