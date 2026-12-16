#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace lumice::object_orbit {

using Axis = std::array<double, 3>;
struct Basis {
  Axis right, up, front;  // front points toward the viewer, screen y is minus up
};
constexpr double kPitchLimit = 1.5;
constexpr double kDragPixelsPerRadian = 180;

struct Angles {
  double yaw, pitch;
};
inline Angles Drag(Angles view, double horizontal, double vertical) {
  if (std::isfinite(horizontal) && std::isfinite(vertical)) {
    view.yaw -= horizontal;
    view.pitch = std::clamp(view.pitch + vertical, -kPitchLimit, kPitchLimit);
  }
  return view;
}
inline Angles PixelDrag(double x, double y, double ui_scale) {
  return { x / (kDragPixelsPerRadian * ui_scale), y / (kDragPixelsPerRadian * ui_scale) };
}

// Reference axes are orthonormal and right-handed. The default reproduces the
// Inspector camera; another reference changes the orbit's pole, not its gesture.
inline Basis ViewBasis(double yaw, double pitch, Axis x = { 1, 0, 0 }, Axis y = { 0, 1, 0 }, Axis z = { 0, 0, 1 }) {
  const double c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Basis b;
  for (int i = 0; i < 3; ++i) {
    b.right[i] = c * x[i] + s * y[i];
    b.up[i] = -sp * s * x[i] + sp * c * y[i] + cp * z[i];
    b.front[i] = cp * s * x[i] - cp * c * y[i] + sp * z[i];
  }
  return b;
}
inline std::array<float, 16> ViewMatrix(const Basis& basis) {
  std::array<float, 16> view{};
  for (int axis = 0; axis < 3; ++axis) {
    view[axis * 4] = static_cast<float>(basis.right[axis]);
    view[axis * 4 + 1] = static_cast<float>(basis.up[axis]);
    view[axis * 4 + 2] = static_cast<float>(basis.front[axis]);
  }
  view[15] = 1;
  return view;
}

}  // namespace lumice::object_orbit
