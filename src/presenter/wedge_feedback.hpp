#pragma once
#include <string>

#include "include/lumice_editor.h"
namespace lumice::gui {
inline constexpr struct WedgePresetIndices {
  int h;
  int l;
} kWedgePresetIndices[] = { { 1, 1 }, { 2, 1 }, { 1, 3 }, { 1, 2 } };
inline constexpr int kWedgePresetCount = sizeof(kWedgePresetIndices) / sizeof(kWedgePresetIndices[0]);
bool IsBuiltInWedgeMillerIndex(int h, int k, int l);
std::string FormatMillerIndices(int h, int k, int l);
std::string FormatWedgePresetLabel(int h, int l, float angle_deg);

struct CustomWedgeInputFeedback {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INCOMPLETE;
  // Meaningful for LUMICE_MILLER_VALID and LUMICE_MILLER_NO_CONE only; 0 elsewhere means "no
  // opinion", not "zero degrees" -- the same contract the C API states for its out_angle_deg.
  float angle_deg = 0.0f;
  // True for LUMICE_MILLER_VALID alone. NO_CONE is excluded deliberately, not by omission: its
  // honest answer is 0 degrees, and the wedge slider's domain starts at 0.1, so writing it would
  // be silently clamped up into a different crystal. See edit_modals.cpp.
  bool can_apply = false;
  // Empty exactly when there is nothing to tell the user (LUMICE_MILLER_VALID).
  std::string message;
};

// Declared here rather than left file-local so the unit test calls the very function the popup
// calls. A test-only second copy of the mapping would be a second thing that can be right while
// the one users see is wrong.
CustomWedgeInputFeedback EvaluateCustomWedgeInput(int h, int k, int l);

}  // namespace lumice::gui
