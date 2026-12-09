#ifndef LUMICE_GUI_ENTRY_DELETE_HPP
#define LUMICE_GUI_ENTRY_DELETE_HPP

#include "gui/gui_state.hpp"

namespace lumice::gui {

// Stable-ID presenter deletion, including the last-entry guard and adjacent selection fallback.
bool DeleteLayerEntry(GuiState& state, int layer_idx, int entry_idx);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_ENTRY_DELETE_HPP
