#ifndef LUMICE_PRESENTER_LAMP_SCENE_CAMERA_HPP_
#define LUMICE_PRESENTER_LAMP_SCENE_CAMERA_HPP_

#include "presenter/lamp_scene_geometry.hpp"

namespace lumice::lamp_scene {

enum class View { kOblique, kSide, kTop };
struct Viewport {
  double width = 1, height = 1;
};
// Free 3D is perspective; Side/Top are strictly orthographic. The target-depth
// span derives stand-off, never a second camera state. Coordinates are canvas-local
// pixels, y down; camera operations have no access to scene edits.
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
double CameraDistance(const Camera& camera);
double Depth(const Camera& camera, Vec3 world);
// A screen disk may overlap the canvas even when its center is outside. Depth
// clipping still applies to the center; radius zero retains point admission.
bool Visible(const Camera& camera, Viewport viewport, Vec3 world, double screen_radius = 0);
// Finite projection; callers admit points through Visible, strokes through clipping.
Vec2 Project(const Camera& camera, Viewport viewport, Vec3 world);
Vec2 ProjectTangent(const Camera& camera, Viewport viewport, Vec3 world, Vec3 tangent);
double PixelsPerMeter(const Camera& camera, Viewport viewport, Vec3 world);
struct Ray {
  Vec3 origin, direction;
};
Ray ScreenRay(const Camera& camera, Viewport viewport, Vec2 screen);
std::optional<Vec3> OnPlane(const Camera& camera, Viewport viewport, Vec2 screen, Vec3 point, Vec3 unit_normal);
bool ProjectSegment(const Camera& camera, Viewport viewport, Vec3 a, Vec3 b, Vec2& screen_a, Vec2& screen_b);
std::vector<Vec2> ProjectPolygon(const Camera& camera, Viewport viewport, std::vector<Vec3> polygon);
// A point on the screen ray at camera-target depth (not an arbitrary scene hit).
Vec3 Unproject(const Camera& camera, Viewport viewport, Vec2 screen);
void SetView(Camera& camera, View view);
void Orbit(Camera& camera, Vec2 delta_radians);
void Pan(Camera& camera, Viewport viewport, Vec2 delta_pixels);
void Zoom(Camera& camera, Viewport viewport, Vec2 cursor, double factor);
// Fit finite geometry and anchors, excluding reference-plane perimeters.
// The host supplies scaled affordance padding; no UI scale is retained here.
void Fit(Camera& camera, Viewport viewport, const Geometry& geometry, double inset_pixels = 40);
void Reset(Camera& camera, Viewport viewport, const Geometry& geometry, double inset_pixels = 40);

}  // namespace lumice::lamp_scene
#endif
