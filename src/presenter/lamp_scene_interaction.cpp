#include "presenter/lamp_scene_interaction.hpp"

#include <algorithm>
#include <cmath>

namespace lumice::lamp_scene {
namespace {
constexpr double kDeg = 3.14159265358979323846 / 180;
// Dimensionless conditioning floor: do not amplify screen motion by >20x.
constexpr double kObservable = 0.05;
Vec2 ScreenVector(const Camera& c, Viewport v, Vec3 point, Vec3 tangent) {
  const auto gradient = ProjectTangent(c, v, point, tangent);
  const double scale = PixelsPerMeter(c, v, point);
  return scale > 0 ? Vec2{ gradient.x / scale, gradient.y / scale } : Vec2{};
}
double Dot2(Vec2 a, Vec2 b) {
  return a.x * b.x + a.y * b.y;
}
Vec2 Sub(Vec2 a, Vec2 b) {
  return { a.x - b.x, a.y - b.y };
}
struct Components {
  bool x, z;
};
Components Observable(const Camera& c, Viewport v, Vec3 point) {
  const auto x = ScreenVector(c, v, point, { 1, 0, 0 }), z = ScreenVector(c, v, point, { 0, 0, 1 });
  const double xx = Dot2(x, x), zz = Dot2(z, z), det = x.x * z.y - x.y * z.x;
  if (xx > kObservable * kObservable && zz > kObservable * kObservable &&
      std::abs(det) > kObservable * std::sqrt(xx * zz)) {
    return { true, true };
  }
  return { xx >= zz && xx > kObservable * kObservable, zz > xx && zz > kObservable * kObservable };
}
Vec2 Solve(const Camera& c, Viewport v, Vec3 anchor, Vec2 pixels, bool x_enabled, bool z_enabled) {
  const auto start = Project(c, v, anchor);
  if (x_enabled && z_enabled) {
    const auto point = OnPlane(c, v, { start.x + pixels.x, start.y + pixels.y }, anchor, { 0, 1, 0 });
    return point ? Vec2{ point->x - anchor.x, point->z - anchor.z } : Vec2{};
  }
  const Vec3 axis = x_enabled ? Vec3{ 1, 0, 0 } : Vec3{ 0, 0, 1 };
  const auto gradient = ProjectTangent(c, v, anchor, axis);
  const double norm = Dot2(gradient, gradient);
  if ((!x_enabled && !z_enabled) || norm == 0)
    return {};
  // A projected 3D line is straight but its parameter is rational, not linear.
  // Orthogonally project pointer motion onto that line before inverting its depth.
  const double linear = Dot2(pixels, gradient) / norm;
  const double denominator =
      c.view == View::kOblique ? 1 - linear * Dot(axis, CameraFrame(c).forward) / Depth(c, anchor) : 1;
  if (denominator < kObservable)
    return {};
  const double amount = linear / denominator;
  const Vec3 point = anchor + axis * amount;
  if (PixelsPerMeter(c, v, point) == 0 || Depth(c, point) > CameraDistance(c) * 1e4)
    return {};
  return x_enabled ? Vec2{ amount, 0 } : Vec2{ 0, amount };
}
Vec3 WidthTransverse(const Scene& s, const Camera& c) {
  const Vec3 d = BeamDirection(s);
  const auto f = CameraFrame(c);
  if (c.view == View::kTop && std::hypot(d.x, d.y) > kObservable) {
    return Unit(Vec3{ -d.y, d.x, 0 });
  }
  Vec3 u = f.up - d * Dot(f.up, d);
  if (Length(u) < kObservable) {
    u = f.right - d * Dot(f.right, d);
  }
  return Unit(u);
}
Vec3 WidthPoint(const Scene& s, const Camera& c, double angle) {
  const double length = BeamDisplayLength(s);
  return Lamp(s) +
         (BeamDirection(s) * std::cos(angle * kDeg) + WidthTransverse(s, c) * std::sin(angle * kDeg)) * length;
}
Edit Original(const Scene& s, Object id, bool x, bool z) {
  Edit e;
  e.object = id;
  switch (id) {
    case Object::kLamp:
      if (x) {
        e.lamp_x = s.lamp_x;
      }
      if (z) {
        e.lamp_height = s.lamp_height;
      }
      break;
    case Object::kLampX:
      e.lamp_x = s.lamp_x;
      break;
    case Object::kLampHeight:
      e.lamp_height = s.lamp_height;
      break;
    case Object::kEye:
      e.eye_height = s.eye_height;
      break;
    case Object::kLayerLower:
      e.layer_lower = s.layer_lower;
      break;
    case Object::kLayerUpper:
      e.layer_upper = s.layer_upper;
      break;
    case Object::kRange:
      e.range = s.range;
      break;
    case Object::kBeamAxis:
      e.tilt = s.tilt;
      e.azimuth = s.azimuth;
      break;
    case Object::kBeamWidth:
      e.half_angle = s.half_angle;
      break;
    default:
      break;
  }
  return e;
}
}  // namespace
std::vector<Handle> Handles(const Scene& s, const Camera& c, Viewport v, double ui_scale, Object excluded) {
  if (!Valid(s) || !Valid(c, v) || !std::isfinite(ui_scale) || ui_scale <= 0) {
    return {};
  }
  const auto available = Observable(c, v, Lamp(s));
  std::vector<Handle> out{ { Object::kLamp, Lamp(s), "m" } };
  if (available.x) {
    out.push_back({ Object::kLampX, Lamp(s), "m" });
  }
  if (available.z) {
    out.push_back({ Object::kLampHeight, Lamp(s), "m" });
  }
  if (Observable(c, v, Eye(s)).z) {
    out.push_back({ Object::kEye, Eye(s), "m" });
  }
  if (s.layer_lower && Observable(c, v, LayerAnchor(s, false)).z) {
    out.push_back({ Object::kLayerLower, LayerAnchor(s, false), "m" });
  }
  if (s.layer_upper && Observable(c, v, LayerAnchor(s, true)).z) {
    out.push_back({ Object::kLayerUpper, LayerAnchor(s, true), "m" });
  }
  if (s.range > 0 && Observable(c, v, Eye(s) + Vec3{ s.range, 0, 0 }).x) {
    out.push_back({ Object::kRange, Eye(s) + Vec3{ s.range, 0, 0 }, "m" });
  }
  if (s.beam_enabled) {
    if (c.view != View::kTop || std::hypot(BeamDirection(s).x, BeamDirection(s).y) > kObservable) {
      out.push_back({ Object::kBeamAxis, Lamp(s) + BeamDirection(s) * (BeamDisplayLength(s)), "deg" });
    }
    const Vec3 tangent =
        BeamDirection(s) * (-std::sin(s.half_angle * kDeg)) + WidthTransverse(s, c) * std::cos(s.half_angle * kDeg);
    const auto gradient = ScreenVector(c, v, WidthPoint(s, c, s.half_angle), tangent);
    if (Dot2(gradient, gradient) > kObservable * kObservable) {
      out.push_back({ Object::kBeamWidth, WidthPoint(s, c, s.half_angle), "deg" });
    }
  }
  const double lamp_radius = std::max(5 * ui_scale, s.lamp_radius * PixelsPerMeter(c, v, Lamp(s)));
  out.erase(std::remove_if(out.begin(), out.end(),
                           [&](const Handle& h) {
                             // Axis dots are schematic screen affordances attached to the physical
                             // lamp; never let an off-camera lamp leave a detached pick target.
                             const bool shaft = h.object == Object::kLampX || h.object == Object::kLampHeight;
                             return h.object == excluded || !Visible(c, v, shaft ? Lamp(s) : h.position,
                                                                     h.object == Object::kLamp ? lamp_radius : 0);
                           }),
            out.end());
  const auto lamp = Project(c, v, Lamp(s));
  for (size_t i = 0; i < out.size(); ++i) {
    auto& h = out[i];
    h.screen = h.anchor = Project(c, v, h.position);
    h.radius = h.object == Object::kLamp ? lamp_radius : 5 * ui_scale;
    // The center may be outside. By the triangle inequality this bound exceeds
    // every center-to-canvas distance, retaining full coverage without huge radii.
    const double center_distance = std::hypot(h.screen.x - v.width * 0.5, h.screen.y - v.height * 0.5);
    const double covering_radius = center_distance + std::hypot(v.width, v.height);
    // Do not round the safety margin away when the center is astronomically far.
    if (covering_radius > center_distance)
      h.radius = std::min(h.radius, covering_radius);
    // Beyond this radius the visible arc departs from its tangent by <0.25px.
    // Keep the bounded boundary shared by ink and picking, avoiding float overflow
    // and subtraction of a pointer-sized offset from an astronomical radius.
    const double diagonal = std::hypot(v.width, v.height);
    if (h.radius > std::max(diagonal, diagonal * diagonal) && center_distance > 0)
      h.disk_clip =
          DiskClip{ { v.width * 0.5, v.height * 0.5 },
                    { (h.screen.x - v.width * 0.5) / center_distance, (h.screen.y - v.height * 0.5) / center_distance },
                    h.radius - center_distance };
    h.shaft = h.object == Object::kLampX || h.object == Object::kLampHeight;
    if (h.shaft) {
      h.anchor = lamp;
      const auto delta = ProjectTangent(c, v, Lamp(s), h.object == Object::kLampX ? Vec3{ 1, 0, 0 } : Vec3{ 0, 0, 1 });
      const double length = std::hypot(delta.x, delta.y);
      if (length > 0) {
        h.screen = { lamp.x + delta.x * 28 * ui_scale / length, lamp.y + delta.y * 28 * ui_scale / length };
      }
    }
    // Separate only the affordance, never the scene's metre-valued anchor. Disks
    // take precedence over leaders; overlapping Side layer/eye handles stay distinct.
    for (size_t step = 0; step < out.size(); ++step) {
      const bool overlap = std::any_of(out.begin(), out.begin() + i, [&](const Handle& other) {
        return std::hypot(h.screen.x - other.screen.x, h.screen.y - other.screen.y) < 22 * ui_scale;
      });
      if (!overlap)
        break;
      h.screen.x += h.anchor.x < v.width * 0.5 ? 24 * ui_scale : -24 * ui_scale;
    }
  }
  return out;
}
Object Pick(const std::vector<Handle>& handles, Vec2 pointer, double tolerance) {
  if (!std::isfinite(pointer.x) || !std::isfinite(pointer.y) || !std::isfinite(tolerance) || tolerance < 0) {
    return Object::kNone;
  }
  Object best = Object::kNone;
  double distance = 0;
  for (const auto& h : handles) {
    const auto delta = Sub(h.screen, pointer);
    const double d = std::hypot(delta.x, delta.y);
    const bool inside = h.disk_clip ? h.disk_clip->Side(pointer) >= 0 : d <= std::max(tolerance, h.radius);
    if (inside && (best == Object::kNone || d < distance)) {
      distance = d;
      best = h.object;
    }
  }
  if (best != Object::kNone)
    return best;
  distance = tolerance;
  for (const auto& h : handles) {
    if (!h.shaft)
      continue;
    const auto segment = Sub(h.screen, h.anchor), delta = Sub(pointer, h.anchor);
    const double norm = Dot2(segment, segment);
    if (norm <= 0)
      continue;
    const double t = std::clamp(Dot2(delta, segment) / norm, 0.0, 1.0);
    const double d = std::hypot(delta.x - segment.x * t, delta.y - segment.y * t);
    if (d <= distance) {
      distance = d;
      best = h.object;
    }
  }
  return best;
}
Object Pick(const Scene& s, const Camera& c, Viewport v, Vec2 pointer, double tolerance, Object excluded) {
  return Pick(Handles(s, c, v, 1, excluded), pointer, tolerance);
}
bool Drag::Begin(const Scene& s, const Camera& c, Viewport v, Object id, Vec2 p, DragConstraint constraint) {
  if (active_ || !std::isfinite(p.x) || !std::isfinite(p.y)) {
    return false;
  }
  const auto handles = Handles(s, c, v);
  if (std::none_of(handles.begin(), handles.end(), [&](const Handle& h) { return h.object == id; })) {
    return false;
  }
  scene_ = s;
  camera_ = c;
  viewport_ = v;
  object_ = id;
  start_ = p;
  constraint_ = constraint;
  anchor_ = std::find_if(handles.begin(), handles.end(), [&](const Handle& h) { return h.object == id; })->position;
  if (id == Object::kLampX || id == Object::kLampHeight)
    anchor_ = Lamp(s);
  const auto available = Observable(c, v, anchor_);
  x_enabled_ = available.x;
  z_enabled_ = available.z;
  dominant_ = Object::kNone;
  active_ = true;
  return true;
}
Edit Drag::Move(Vec2 p) {
  if (!active_ || !std::isfinite(p.x) || !std::isfinite(p.y)) {
    return {};
  }
  Edit e = Original(scene_, object_, x_enabled_, z_enabled_);
  if (dominant_ != Object::kNone)
    e.object = dominant_;
  const Vec2 pixels = Sub(p, start_);
  if (pixels.x == 0 && pixels.y == 0) {
    return e;
  }
  bool x = x_enabled_, z = z_enabled_;
  if (object_ == Object::kLampX || object_ == Object::kRange) {
    z = false;
  }
  if (object_ == Object::kLampHeight || object_ == Object::kEye || object_ == Object::kLayerLower ||
      object_ == Object::kLayerUpper) {
    x = false;
  }
  Vec2 motion = Solve(camera_, viewport_, anchor_, pixels, x, z);
  if (object_ == Object::kLamp && constraint_ == DragConstraint::kDominant) {
    if (dominant_ == Object::kNone && std::hypot(pixels.x, pixels.y) < 4) {
      return e;
    }
    if (dominant_ == Object::kNone) {
      dominant_ = std::abs(motion.x) >= std::abs(motion.y) ? Object::kLampX : Object::kLampHeight;
    }
    e.object = dominant_;
    motion = Solve(camera_, viewport_, anchor_, pixels, dominant_ == Object::kLampX, dominant_ == Object::kLampHeight);
  }
  if (e.lamp_x) {
    e.lamp_x = std::max(0.0, scene_.lamp_x + motion.x);
  }
  if (e.lamp_height) {
    e.lamp_height = scene_.lamp_height + motion.y;
  }
  if (e.eye_height) {
    e.eye_height = scene_.eye_height + motion.y;
  }
  if (e.layer_lower) {
    e.layer_lower = *scene_.layer_lower + motion.y;
  }
  if (e.layer_upper) {
    e.layer_upper = *scene_.layer_upper + motion.y;
  }
  if (e.range) {
    e.range = std::max(0.0, scene_.range + motion.x);
  }
  if (object_ == Object::kBeamAxis) {
    const auto f = CameraFrame(camera_);
    const double length = BeamDisplayLength(scene_);
    const Vec3 d = BeamDirection(scene_);
    const auto screen = Project(camera_, viewport_, anchor_);
    const auto point = OnPlane(camera_, viewport_, { screen.x + pixels.x, screen.y + pixels.y }, anchor_, f.forward);
    if (!point)
      return e;
    Vec3 direction = d + (*point - anchor_) * (1 / length);
    if (camera_.view == View::kTop) {
      const double n = std::hypot(direction.x, direction.y), old = std::hypot(d.x, d.y);
      if (n < kObservable) {
        return e;
      }
      direction = { direction.x * old / n, direction.y * old / n, d.z };
    }
    if (Length(direction) > kObservable) {
      const auto angles = BeamAngles(direction, scene_.azimuth);
      e.tilt = camera_.view == View::kTop ? scene_.tilt : angles.x;
      e.azimuth = scene_.azimuth + std::remainder(angles.y - scene_.azimuth, 360);
    }
  }
  if (object_ == Object::kBeamWidth) {
    // Invert the projected angular arc, seeded at the captured angle. Off-center
    // grabs use endpoint+pointer-delta, so pressing never snaps to a new angle.
    const Vec2 target = Project(camera_, viewport_, WidthPoint(scene_, camera_, scene_.half_angle));
    const Vec2 desired{ target.x + pixels.x, target.y + pixels.y };
    double angle = scene_.half_angle;
    const Vec3 d = BeamDirection(scene_), u = WidthTransverse(scene_, camera_);
    for (int i = 0; i < 24; ++i) {
      const Vec2 position = Project(camera_, viewport_, WidthPoint(scene_, camera_, angle));
      const Vec3 tangent =
          (d * (-std::sin(angle * kDeg)) + u * std::cos(angle * kDeg)) * (BeamDisplayLength(scene_) * kDeg);
      const auto point = WidthPoint(scene_, camera_, angle);
      if (PixelsPerMeter(camera_, viewport_, point) == 0 || Depth(camera_, point) > CameraDistance(camera_) * 1e4)
        break;
      const auto gradient = ProjectTangent(camera_, viewport_, point, tangent);
      const double norm = Dot2(gradient, gradient);
      const double angular_scale = BeamDisplayLength(scene_) * kDeg * PixelsPerMeter(camera_, viewport_, point);
      if (norm < angular_scale * angular_scale * kObservable * kObservable) {
        break;
      }
      const double step = std::clamp(Dot2(Sub(desired, position), gradient) / norm, -15.0, 15.0);
      // Stay in the float-backed physical open interval, without a UI angle floor.
      const double next = std::clamp(angle + step, static_cast<double>(std::nextafter(0.0f, 180.0f)),
                                     static_cast<double>(std::nextafter(180.0f, 0.0f)));
      const auto next_point = WidthPoint(scene_, camera_, next);
      const double depth = Depth(camera_, next_point), distance = CameraDistance(camera_);
      if (depth < distance * 1e-4 || depth > distance * 1e4)
        break;
      angle = next;
      if (std::abs(step) < 1e-9) {
        break;
      }
    }
    e.half_angle = angle;
  }
  return e;
}
Edit Drag::End(Vec2 p) {
  Edit e = Move(p);
  active_ = false;
  return e;
}
Edit Drag::Cancel() {
  if (!active_) {
    return {};
  }
  Edit e = Original(scene_, object_, x_enabled_, z_enabled_);
  e.restore = true;
  active_ = false;
  return e;
}
}  // namespace lumice::lamp_scene
