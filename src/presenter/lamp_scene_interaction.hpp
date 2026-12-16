#ifndef LUMICE_PRESENTER_LAMP_SCENE_INTERACTION_HPP_
#define LUMICE_PRESENTER_LAMP_SCENE_INTERACTION_HPP_

#include "presenter/lamp_scene_camera.hpp"

namespace lumice::lamp_scene {
struct DiskClip {
  Vec2 origin, normal;
  double offset;
  double Side(Vec2 p) const { return normal.x * (p.x - origin.x) + normal.y * (p.y - origin.y) + offset; }
};
struct Handle {
  Object object;
  Vec3 position;
  const char* unit;
  Vec2 screen;        // final canvas-local affordance, including overlap separation
  Vec2 anchor;        // physical projection; a displaced affordance has a visible leader
  double radius = 0;  // admitted disk radius in pixels, shared by hit and ink
  bool shaft = false;
  // Subpixel-flat extreme disk boundary, shared by bounded ink and picking.
  std::optional<DiskClip> disk_clip;
};
std::vector<Handle> Handles(const Scene& scene, const Camera& camera, Viewport viewport, double ui_scale = 1,
                            Object excluded = Object::kNone);
Object Pick(const std::vector<Handle>& handles, Vec2 pointer, double tolerance_pixels = 9);
Object Pick(const Scene& scene, const Camera& camera, Viewport viewport, Vec2 pointer, double tolerance_pixels = 9,
            Object excluded = Object::kNone);

// Absolute semantic values, not pixel deltas. Only present fields may be applied.
// Eye edits intentionally do not move the lamp or retained layer boundaries.
struct Edit {
  Object object = Object::kNone;
  std::optional<double> lamp_x, lamp_height, eye_height, layer_lower, layer_upper, range;
  std::optional<double> tilt, azimuth, half_angle;
  bool restore = false;
};
enum class DragConstraint { kFree, kDominant };
// No input key/button types here: the host maps its own gestures to this protocol.
// Begin locks target + pointer + original scene/camera. Move is relative to that
// capture, even if the host has applied prior edits. End returns the last move;
// Cancel returns original semantic values. A finished capture ignores later events.
// Lamp motion solves the y=0 half-plane, X>=0. Near edge-on views keep only
// the best-observed axis; Top never returns height edits. Dominant locking has
// a four-pixel dead zone and latches once for the whole gesture. Beam direction
// uses a normalized captured-depth ray-plane trackball; Top preserves tilt and solves azimuth
// only. Beam width follows its projected circular arc, not a pixel/degree ratio.
class Drag {
 public:
  bool Begin(const Scene& scene, const Camera& camera, Viewport viewport, Object object, Vec2 pointer,
             DragConstraint constraint = DragConstraint::kFree);
  Edit Move(Vec2 pointer);
  Edit End(Vec2 pointer);
  Edit Cancel();
  bool Active() const { return active_; }

 private:
  Scene scene_;
  Camera camera_;
  Viewport viewport_;
  Object object_ = Object::kNone;
  Vec2 start_;
  Vec3 anchor_;
  bool active_ = false;
  bool x_enabled_ = false, z_enabled_ = false;
  DragConstraint constraint_ = DragConstraint::kFree;
  Object dominant_ = Object::kNone;
};

// Host example (all distances m, beam angles deg):
// Scene s = /* read C2a world values, do not round displayed text */;
// Geometry geometry = BuildGeometry(s); Camera camera; Fit(camera, viewport, geometry);
// auto id = Pick(s, camera, viewport, local_pointer);
// drag.Begin(s, camera, viewport, id, local_pointer);
// auto edit = drag.Move(next_pointer); // apply present fields via C2a semantic setters
// auto restore = drag.Cancel();        // apply like any edit, not a view reset
// The host cancels on document replacement and suppresses beam-direction handles
// while its document's follow-observer policy owns the direction. Camera operations
// never produce an Edit. Draw strokes/markers/anchors with semantic IDs for hover.

}  // namespace lumice::lamp_scene
#endif
