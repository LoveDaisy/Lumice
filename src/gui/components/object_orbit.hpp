#pragma once

#include "gui/components/controls.hpp"
#include "util/object_orbit.hpp"

namespace lumice::gui::components {

// Borrowed T-session view values, never the object's physical pose. Angles are radians;
// zoom is a camera stand-off multiplier (smaller means a larger object).
struct ObjectOrbitView {
  static constexpr double kDefaultYaw = 0.45;
  static constexpr double kDefaultPitch = -0.35;
  static constexpr double kDefaultZoom = 1;
  static constexpr double kPitchLimit = object_orbit::kPitchLimit;  // stay clear of both poles
  double yaw = kDefaultYaw, pitch = kDefaultPitch, zoom = kDefaultZoom;
};
struct ObjectOrbitEdit {
  enum class Kind { kNone, kDrag, kZoom, kReset } kind = Kind::kNone;
  double horizontal = 0, vertical = 0;  // drag in radians, positive right/down
  double zoom_factor = 1;
};

// Outside-in basis: right=(cos(yaw),sin(yaw),0),
// up=(-sin(pitch)*sin(yaw),sin(pitch)*cos(yaw),cos(pitch)).
// The visible near surface follows the pointer, as in Render's Globe camera.
ObjectOrbitView ApplyObjectOrbit(ObjectOrbitView view, const ObjectOrbitEdit& edit);

struct TrackballInput {
  ImVec2 delta{};
  float wheel = 0;
};
// Render's mesh preview applies its own quaternion trackball law to these admitted deltas.
TrackballInput RouteTrackballInput(const char* id, CanvasRect rect, PressCapture& press);

// Reuses canvas capture/cancellation and the existing manual wheel-region owner.
// The host retains the capture, applies edits, and supplies an established wheel owner ID.
// Optional event exposes the same admitted stationary release for source-node picking;
// it does not sample input twice or reclassify a drag as a click.
ObjectOrbitEdit RouteObjectOrbitInput(const char* id, CanvasRect rect, PressCapture& press, ImGuiID wheel_owner,
                                      CanvasEvent* routed_event = nullptr);

}  // namespace lumice::gui::components
