#pragma once
#include "gui/gui_state.hpp"
namespace lumice::gui {
void OpenSpectrumWindow(GuiState& state);
void RenderSpectrumWindow(GuiState& state);
void ResetSpectrumWindowState();
// Borrows the document's actual list. No staging buffer or second commit policy.
bool DrawSpectrumEditor(LightSpectrum& spectrum);
inline bool DrawSpectrumEditor(GuiState& state) {
  return DrawSpectrumEditor(ActiveSpectrum(state));
}
}  // namespace lumice::gui
