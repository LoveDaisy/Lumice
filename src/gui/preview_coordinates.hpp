#pragma once

#include <cmath>
#include <optional>

#include "gui/annotation_anchors.hpp"

namespace lumice::gui {
struct GuiState;
struct CanvasPixel {
  int px, py;
};

// Window points to a device-pixel index. Reject before conversion, including non-finite
// and off-canvas inputs, so no out-of-range float reaches an integer conversion.
inline std::optional<CanvasPixel> PreviewPointToCanvasPixel(float x, float y, float sx, float sy, int width,
                                                            int height) {
  const float fx = x * sx, fy = y * sy;
  if (!(fx >= 0 && fy >= 0 && fx < width && fy < height)) {
    return std::nullopt;
  }
  return CanvasPixel{ static_cast<int>(std::floor(fx)), static_cast<int>(std::floor(fy)) };
}
inline void CanvasPixelToPreviewPoint(int x, int y, float sx, float sy, float* out_x, float* out_y) {
  *out_x = (static_cast<float>(x) + 0.5f) / sx;
  *out_y = (static_cast<float>(y) + 0.5f) / sy;
}
LUMICE_AnnotationView PreviewAnnotationView(const GuiState& state, int width, int height);
}  // namespace lumice::gui
