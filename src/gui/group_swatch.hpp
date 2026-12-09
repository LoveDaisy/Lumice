#ifndef LUMICE_GUI_GROUP_SWATCH_HPP
#define LUMICE_GUI_GROUP_SWATCH_HPP

#include "imgui.h"

namespace lumice::gui {

// Shared identity colours for shape-sync swatches and linked-crystal cues, not
// content-semantic grades or interaction accents. Derived from the 1-based group
// number, never stored. Group 0 (independent) has no fill; callers draw its outline.
// Muted fills keep numbers readable. Groups beyond the palette wrap: the number
// remains the unambiguous identity, since colour alone is not accessible.
inline ImVec4 GroupSwatchColor(int group) {
  IM_ASSERT(group > 0);
  constexpr ImVec4 kPalette[]{
    { 0.36f, 0.55f, 0.75f, 1.00f },  // blue
    { 0.75f, 0.55f, 0.36f, 1.00f },  // amber
    { 0.45f, 0.68f, 0.48f, 1.00f },  // green
    { 0.70f, 0.48f, 0.66f, 1.00f },  // orchid
    { 0.42f, 0.66f, 0.70f, 1.00f },  // teal
    { 0.76f, 0.52f, 0.48f, 1.00f },  // terracotta
  };
  return kPalette[(group - 1) % IM_ARRAYSIZE(kPalette)];
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_GROUP_SWATCH_HPP
