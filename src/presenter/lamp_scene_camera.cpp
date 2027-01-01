#include "presenter/lamp_scene_camera.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "util/object_orbit.hpp"
#include "util/perspective.hpp"

namespace lumice::lamp_scene {
namespace {
constexpr double kDeg = 3.14159265358979323846 / 180;
bool Finite(Vec3 p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
// Metre-valued viewing volume, relative to stand-off, not the normalized crystal's
// fixed 0.1/10 band. No physical scene clipping or occlusion is implied.
std::array<double, 6> ClipDistances(const Camera& c, Viewport v, Vec3 p) {
  const auto f = CameraFrame(c);
  const auto d = p - c.target;
  const double depth = Depth(c, p), distance = CameraDistance(c);
  const double half = c.view == View::kOblique ? depth * perspective::HalfTangent<double>() : c.vertical_span * 0.5;
  const double x = Dot(d, f.right), y = Dot(d, f.up), horizontal = half * v.width / v.height;
  return { depth - distance * 1e-4, distance * 1e4 - depth, horizontal + x, horizontal - x, half + y, half - y };
}
}  // namespace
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
         Finite(c.target);
}
double CameraDistance(const Camera& c) {
  return perspective::Distance(c.vertical_span * 0.5);
}
double Depth(const Camera& c, Vec3 p) {
  return CameraDistance(c) + Dot(p - c.target, CameraFrame(c).forward);
}
bool Visible(const Camera& c, Viewport v, Vec3 p, double screen_radius) {
  if (!Valid(c, v) || !Finite(p) || !std::isfinite(screen_radius) || screen_radius < 0)
    return false;
  const auto distances = ClipDistances(c, v, p);
  if (!std::all_of(distances.begin(), distances.end(), [](double d) { return std::isfinite(d); }) || distances[0] < 0 ||
      distances[1] < 0)
    return false;
  if (screen_radius == 0)
    return std::all_of(distances.begin() + 2, distances.end(), [](double d) { return d >= 0; });
  const auto q = Project(c, v, p);
  return std::hypot(q.x - std::clamp(q.x, 0.0, v.width), q.y - std::clamp(q.y, 0.0, v.height)) <= screen_radius;
}
double PixelsPerMeter(const Camera& c, Viewport v, Vec3 p) {
  if (!Valid(c, v))
    return 0;
  if (c.view != View::kOblique)
    return v.height / c.vertical_span;
  const double depth = Depth(c, p);
  return depth > CameraDistance(c) * 0.5e-4 ? v.height / (2 * perspective::HalfTangent<double>() * depth) : 0;
}
Vec2 Project(const Camera& c, Viewport v, Vec3 p) {
  const double scale = PixelsPerMeter(c, v, p);
  if (scale == 0 || !Finite(p))
    return {};
  const auto f = CameraFrame(c);
  const Vec3 d = p - c.target;
  const Vec2 q{ v.width * 0.5 + Dot(d, f.right) * scale, v.height * 0.5 - Dot(d, f.up) * scale };
  return std::isfinite(q.x) && std::isfinite(q.y) ? q : Vec2{};
}
Vec2 ProjectTangent(const Camera& c, Viewport v, Vec3 p, Vec3 tangent) {
  const auto f = CameraFrame(c);
  const double scale = PixelsPerMeter(c, v, p);
  const double dz = c.view == View::kOblique && scale > 0 ? Dot(tangent, f.forward) / Depth(c, p) : 0;
  return { scale * (Dot(tangent, f.right) - Dot(p - c.target, f.right) * dz),
           -scale * (Dot(tangent, f.up) - Dot(p - c.target, f.up) * dz) };
}
Ray ScreenRay(const Camera& c, Viewport v, Vec2 p) {
  if (!Valid(c, v) || !std::isfinite(p.x) || !std::isfinite(p.y))
    return {};
  const auto f = CameraFrame(c);
  const auto target_point = Unproject(c, v, p);
  const auto eye = c.target - f.forward * CameraDistance(c);
  return c.view == View::kOblique ? Ray{ eye, Unit(target_point - eye) } : Ray{ target_point, f.forward };
}
std::optional<Vec3> OnPlane(const Camera& c, Viewport v, Vec2 p, Vec3 point, Vec3 normal) {
  const auto ray = ScreenRay(c, v, p);
  const double denominator = Dot(ray.direction, normal);
  // Both direction and normal are unit length: a dimensionless conditioning test.
  if (std::abs(denominator) < 1e-6)
    return std::nullopt;
  const auto hit = ray.origin + ray.direction * (Dot(point - ray.origin, normal) / denominator);
  const double depth = Depth(c, hit), distance = CameraDistance(c);
  if (!Finite(hit) || depth < distance * 1e-4 || depth > distance * 1e4)
    return std::nullopt;
  return hit;
}
Vec3 Unproject(const Camera& c, Viewport v, Vec2 p) {
  if (!Valid(c, v))
    return c.target;
  const auto f = CameraFrame(c);
  const double scale = c.vertical_span / v.height;
  return c.target + f.right * ((p.x - v.width * 0.5) * scale) + f.up * ((v.height * 0.5 - p.y) * scale);
}
bool ProjectSegment(const Camera& c, Viewport v, Vec3 a, Vec3 b, Vec2& screen_a, Vec2& screen_b) {
  if (!Valid(c, v) || !Finite(a) || !Finite(b))
    return false;
  const auto da = ClipDistances(c, v, a), db = ClipDistances(c, v, b);
  double first = 0, last = 1;
  for (size_t i = 0; i < da.size(); ++i) {
    if (da[i] < 0 && db[i] < 0)
      return false;
    if (da[i] < 0)
      first = std::max(first, da[i] / (da[i] - db[i]));
    if (db[i] < 0)
      last = std::min(last, da[i] / (da[i] - db[i]));
  }
  if (first > last)
    return false;
  const auto d = b - a;
  screen_a = Project(c, v, a + d * first);
  screen_b = Project(c, v, a + d * last);
  return true;
}
std::vector<Vec2> ProjectPolygon(const Camera& c, Viewport v, std::vector<Vec3> polygon) {
  if (!Valid(c, v) || std::any_of(polygon.begin(), polygon.end(), [](Vec3 p) { return !Finite(p); }))
    return {};
  for (size_t plane = 0; plane < 6 && !polygon.empty(); ++plane) {
    std::vector<Vec3> clipped;
    auto a = polygon.back();
    double da = ClipDistances(c, v, a)[plane];
    for (auto b : polygon) {
      const double db = ClipDistances(c, v, b)[plane];
      if ((da < 0) != (db < 0))
        clipped.push_back(a + (b - a) * (da / (da - db)));
      if (db >= 0)
        clipped.push_back(b);
      a = b;
      da = db;
    }
    polygon = std::move(clipped);
  }
  std::vector<Vec2> out;
  for (auto p : polygon)
    out.push_back(Project(c, v, p));
  return out;
}
void SetView(Camera& c, View view) {
  c.view = view;
}
void Orbit(Camera& c, Vec2 delta) {
  if (!std::isfinite(delta.x) || !std::isfinite(delta.y))
    return;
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
  if (!Valid(c, v) || !std::isfinite(delta.x) || !std::isfinite(delta.y))
    return;
  c.target = c.target - (Unproject(c, v, delta) - Unproject(c, v, {}));
}
void Zoom(Camera& c, Viewport v, Vec2 cursor, double factor) {
  if (!Valid(c, v) || !std::isfinite(factor) || factor <= 0 || !std::isfinite(cursor.x) || !std::isfinite(cursor.y))
    return;
  const Vec3 anchor = Unproject(c, v, cursor);
  c.vertical_span = std::clamp(c.vertical_span / factor, 1e-6, 1e12);
  c.target = c.target + anchor - Unproject(c, v, cursor);
}
void Fit(Camera& c, Viewport v, const Geometry& g, double inset_pixels) {
  if (!g.valid || !Valid(c, v) || !std::isfinite(inset_pixels) || inset_pixels < 0)
    return;
  const double usable_width = std::max(v.width * 0.5, v.width - 2 * inset_pixels);
  const double usable_height = std::max(v.height * 0.5, v.height - 2 * inset_pixels);
  const auto f = CameraFrame(c);
  double xmin = std::numeric_limits<double>::infinity(), xmax = -xmin, ymin = xmin, ymax = -xmin, zmin = xmin,
         zmax = -xmin;
  std::vector<std::pair<Vec3, double>> bounds;
  auto add = [&](Vec3 p, double radius) {
    const double x = Dot(p, f.right), y = Dot(p, f.up), z = Dot(p, f.forward);
    xmin = std::min(xmin, x - radius);
    xmax = std::max(xmax, x + radius);
    ymin = std::min(ymin, y - radius);
    ymax = std::max(ymax, y + radius);
    zmin = std::min(zmin, z - radius);
    zmax = std::max(zmax, z + radius);
    bounds.emplace_back(p, radius);
  };
  // Reference-plane perimeters are display clipping, not finite scene objects.
  // Fit physical anchors and local illustrations so distant lamps use the canvas.
  add({}, 0);
  for (const auto& anchor : g.anchors)
    add(anchor.position, 0);
  for (const auto& s : g.strokes) {
    if (s.object == Object::kGround || s.object == Object::kLayerLower || s.object == Object::kLayerUpper)
      continue;
    for (auto p : s.points)
      add(p, 0);
  }
  for (const auto& m : g.markers)
    add(m.position, m.radius);
  if (bounds.empty())
    return;
  c.target = f.right * ((xmin + xmax) * 0.5) + f.up * ((ymin + ymax) * 0.5) + f.forward * ((zmin + zmax) * 0.5);
  if (c.view == View::kOblique) {
    const double tangent = perspective::HalfTangent<double>();
    double distance = 1e-6;
    for (const auto& bound : bounds) {
      const auto d = bound.first - c.target;
      const double radius = bound.second;
      distance = std::max(distance, 1.15 *
                                            std::max((std::abs(Dot(d, f.right)) + radius) * v.height / usable_width,
                                                     (std::abs(Dot(d, f.up)) + radius) * v.height / usable_height) /
                                            tangent -
                                        Dot(d, f.forward) + radius);
    }
    c.vertical_span = 2 * tangent * distance;
  } else {
    c.vertical_span =
        std::max({ 1e-6, (ymax - ymin) * v.height / usable_height, (xmax - xmin) * v.height / usable_width }) * 1.15;
  }
}
void Reset(Camera& c, Viewport v, const Geometry& g, double inset_pixels) {
  c = Camera{};
  Fit(c, v, g, inset_pixels);
}
}  // namespace lumice::lamp_scene
