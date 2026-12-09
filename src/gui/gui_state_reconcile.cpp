#include "gui/gui_state_reconcile.hpp"

#include "gui/gui_state.hpp"

namespace lumice::gui {
GuiEffects ReconcileGuiEffects(const GuiState& state) {
  return ReconcileGuiEffects(state, state);
}
bool MatchesCommitExceptRayBudget(const GuiState& state) {
  return MatchesCommitExceptRayBudget(state, state);
}
}  // namespace lumice::gui
