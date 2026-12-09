#ifndef LUMICE_GUI_STATE_RECONCILE_HPP
#define LUMICE_GUI_STATE_RECONCILE_HPP

#include "include/lumice_base.h"
#include "presenter/render_session_presenter.hpp"

namespace lumice::gui {

struct GuiState;

// GUI convenience overloads: the document and render session are bases of the same shell.
// The comparison and acknowledgement rules have one implementation in RenderSessionPresenter.
GuiEffects ReconcileGuiEffects(const GuiState& state);
bool MatchesCommitExceptRayBudget(const GuiState& state);

// Frame-tail adapter. Hard shadows soft; display push is orthogonal. A rejected/deferred
// display push leaves the baseline intact for a later retry, without restarting the run.
void ApplyGuiEffects(GuiState& state, LUMICE_Server* server, const GuiEffects& effects);

}  // namespace lumice::gui
#endif  // LUMICE_GUI_STATE_RECONCILE_HPP
