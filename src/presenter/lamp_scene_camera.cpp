#include "presenter/lamp_scene_camera.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "util/object_orbit.hpp"

namespace lumice::lamp_scene {
namespace {
constexpr double kDeg = 3.14159265358979323846 / 180;
}
Frame CameraFrame(const Camera& c) {
  if (c.view == View::kSide) {
    return { { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } };
  }
  if (c.view == View::kTop) {
    return { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } };
  }
  const auto b = c.top_orbit ? object_orbit::ViewBasis(c.yaw * kDeg + 3.14159265358979323846 / 2, c.elevation * kDeg,
                                                       { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }) :
                               object_orbit::ViewBasis(c.yaw * kDeg + 3.14159265358979323846 / 2, c.elevation * kDeg);
  return { { b.right[0], b.right[1], b.right[2] },
           { b.up[0], b.up[1], b.up[2] },
           { -b.front[0], -b.front[1], -b.front[2] } };
}
bool Valid(const Camera& c, Viewport v) {
  return std::isfinite(v.width) && std::isfinite(v.height) && v.width > 0 && v.height > 0 &&
         std::isfinite(c.vertical_span) && c.vertical_span > 0 && std::isfinite(c.yaw) && std::isfinite(c.elevation) &&
         std::isfinite(c.target.x) && std::isfinite(c.target.y) && std::isfinite(c.target.z);
}
Vec2 Project(const Camera& c, Viewport v, Vec3 p) {
  if (!Valid(c, v)) {
    return {};
  }
  const auto f = CameraFrame(c);
  const Vec3 d = p - c.target;
  const double scale = v.height / c.vertical_span;
  return { v.width * 0.5 + Dot(d, f.right) * scale, v.height * 0.5 - Dot(d, f.up) * scale };
}
Vec3 Unproject(const Camera& c, Viewport v, Vec2 p) {
  if (!Valid(c, v)) {
    return c.target;
  }
  const auto f = CameraFrame(c);
  const double scale = c.vertical_span / v.height;
  return c.target + f.right * ((p.x - v.width * 0.5) * scale) + f.up * ((v.height * 0.5 - p.y) * scale);
}
void SetView(Camera& c, View view) {
  c.view = view;
}
void Orbit(Camera& c, Vec2 delta) {
  if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) {
    return;
  }
  if (c.view == View::kSide || c.view == View::kTop) {
    c.top_orbit = c.view == View::kTop;
    c.yaw = -90;
    c.elevation = 0;
  }
  c.view = View::kOblique;
  const auto angles =
      object_orbit::Drag({ c.yaw * kDeg + 3.14159265358979323846 / 2, c.elevation * kDeg }, delta.x, delta.y);
  c.yaw = std::remainder(angles.yaw / kDeg - 90, 360);
  c.elevation = angles.pitch / kDeg;
}
void Pan(Camera& c, Viewport v, Vec2 delta) {
  if (!Valid(c, v) || !std::isfinite(delta.x) || !std::isfinite(delta.y)) {
    return;
  }
  c.target = c.target - (Unproject(c, v, delta) - Unproject(c, v, {}));
}
void Zoom(Camera& c, Viewport v, Vec2 cursor, double factor) {
  if (!Valid(c, v) || !std::isfinite(factor) || factor <= 0 || !std::isfinite(cursor.x) || !std::isfinite(cursor.y)) {
    return;
  }
  const Vec3 anchor = Unproject(c, v, cursor);
  c.vertical_span = std::clamp(c.vertical_span / factor, 1e-6, 1e12);
  c.target = c.target + anchor - Unproject(c, v, cursor);
}
void Fit(Camera& c, Viewport v, const Geometry& g) {
  if (!g.valid || !Valid(c, v)) {
    return;
  }
  const auto f = CameraFrame(c);
  double xmin = std::numeric_limits<double>::infinity(), xmax = -xmin, ymin = xmin, ymax = -xmin;
  Vec3 center{};
  size_t count = 0;
  auto add = [&](Vec3 p, double radius) {
    const double x = Dot(p, f.right), y = Dot(p, f.up);
    xmin = std::min(xmin, x - radius);
    xmax = std::max(xmax, x + radius);
    ymin = std::min(ymin, y - radius);
    ymax = std::max(ymax, y + radius);
    center = center + p;
    ++count;
  };
  for (const auto& s : g.strokes) {
    for (auto p : s.points) {
      add(p, 0);
    }
  }
  for (const auto& m : g.markers) {
    add(m.position, m.radius);
  }
  if (count == 0) {
    return;
  }
  c.target = center * (1.0 / static_cast<double>(count));
  c.target = c.target + f.right * ((xmin + xmax) * 0.5 - Dot(c.target, f.right)) +
             f.up * ((ymin + ymax) * 0.5 - Dot(c.target, f.up));
  c.vertical_span = std::max({ 1e-6, ymax - ymin, (xmax - xmin) * v.height / v.width }) * 1.15;
}
void Reset(Camera& c, Viewport v, const Geometry& g) {
  c = Camera{};
  Fit(c, v, g);
}
}  // namespace lumice::lamp_scene
