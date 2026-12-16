#ifndef LUMICE_PRESENTER_LAMP_SCENE_CAMERA_HPP_
#define LUMICE_PRESENTER_LAMP_SCENE_CAMERA_HPP_

#include "presenter/lamp_scene_geometry.hpp"

namespace lumice::lamp_scene {

enum class View { kOblique, kSide, kTop };
struct Viewport {
  double width = 1, height = 1;
};
// Orthographic for all modes, with a default oblique 3D orientation. Camera state
// has no access to scene edits. Screen coordinates are canvas-local pixels, y down.
struct Camera {
  View view = View::kOblique;
  Vec3 target{ 10, 0, 5 };
  double yaw = -60, elevation = 25;  // degrees in the active orbit reference
  // Top starts a pole-centered orbit chart, avoiding a dead yaw axis or a view jump.
  bool top_orbit = false;
  double vertical_span = 50;
};
struct Frame {
  Vec3 right, up, forward;
};
Frame CameraFrame(const Camera& camera);
bool Valid(const Camera& camera, Viewport viewport);
Vec2 Project(const Camera& camera, Viewport viewport, Vec3 world);
// A point on the screen ray at camera-target depth (not an arbitrary scene hit).
Vec3 Unproject(const Camera& camera, Viewport viewport, Vec2 screen);
void SetView(Camera& camera, View view);
void Orbit(Camera& camera, Vec2 delta_radians);
void Pan(Camera& camera, Viewport viewport, Vec2 delta_pixels);
void Zoom(Camera& camera, Viewport viewport, Vec2 cursor, double factor);
void Fit(Camera& camera, Viewport viewport, const Geometry& geometry);
void Reset(Camera& camera, Viewport viewport, const Geometry& geometry);

}  // namespace lumice::lamp_scene
#endif
