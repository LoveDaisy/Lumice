#ifndef LUMICE_GUI_EDIT_MODAL_RULES_HPP
#define LUMICE_GUI_EDIT_MODAL_RULES_HPP

// The Edit-Entry modal's list-editing rules: the OR-row list's caps and delete gate, the custom
// spectrum's caps, and which validation states block a commit.
//
// Each of these stood as an inline expression in a draw function, reachable only by opening the
// modal and clicking through to the state in question. They are pure functions of their arguments
// — no globals, no ImGui — so a test can check each cap at cap-1 / cap / cap+1 directly.
//
// Validation is shared by the per-frame committer and Duplicate's draft-loss guard.

#include <algorithm>
#include <cstddef>

#include "gui/gui_state.hpp"        // kSpectrumHardMax
#include "include/lumice_editor.h"  // LUMICE_RaypathValidationState
#include "presenter/entry_editor_presenter.hpp"

namespace lumice::gui {

// Which validation verdicts stop a row from being committed. Blank rows validate as kValid and so
// pass here — "empty ≡ no filter" is resolved by stripping them at commit time, not by this gate.
inline bool SummandRowBlocksCommit(LUMICE_RaypathValidationState state) {
  return state != LUMICE_RAYPATH_VALID;
}

// The custom-spectrum editor's "Add row" button has run out of room. kSpectrumHardMax mirrors
// core's wl_pool.hpp::kWlPoolSizeMax (gui_state.hpp).
inline bool AtSpectrumRowCap(int row_count) {
  return row_count >= kSpectrumHardMax;
}

// The custom-spectrum editor's OK button. An empty list cannot become a spectrum, and committing
// one would break the invariant "spectrum_index == custom ⟹ buffer non-empty".
inline bool SpectrumCommitBlocked(std::size_t row_count) {
  return row_count == 0;
}

// The visible band a custom-spectrum wavelength is held to. Two sites need it — the seed for a
// newly added row and the sanitize pass on OK — and they must agree, or "Add row" can propose a
// value the commit then silently moves.
constexpr float kSpectrumWavelengthMinNm = 380.0f;
constexpr float kSpectrumWavelengthMaxNm = 780.0f;

inline float ClampSpectrumWavelengthNm(float wavelength_nm) {
  return std::clamp(wavelength_nm, kSpectrumWavelengthMinNm, kSpectrumWavelengthMaxNm);
}

// Weights are amplitudes, so a negative one is not a dim row — it is a row that subtracts light.
inline float ClampSpectrumWeight(float weight) {
  return std::max(weight, 0.0f);
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_EDIT_MODAL_RULES_HPP
