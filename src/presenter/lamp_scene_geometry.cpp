#include "presenter/lamp_scene_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace lumice::lamp_scene {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180;
void Ring(Geometry& g, Object id, Vec3 center, Vec3 u, Vec3 v, double radius, int part) {
  Stroke s{ id, part, {}, true, true };
  for (int i = 0; i <= 64; ++i) {
    const double a = i * 2 * kPi / 64;
    s.points.push_back(center + (u * std::cos(a) + v * std::sin(a)) * radius);
  }
  g.strokes.push_back(s);
}
void ClipSegment(Geometry& g, const Scene& s, Vec3 l, Vec3 d, double end, Object object, int part) {
  const Vec3 offset = l - Eye(s);
  std::vector<double> cuts{ 0, end };
  auto cut = [&](double t) {
    if (t > 0 && t < end) {
      cuts.push_back(t);
    }
  };
  if (std::abs(d.z) > 1e-12) {
    if (s.layer_lower) {
      cut((*s.layer_lower - l.z) / d.z);
    }
    if (s.layer_upper) {
      cut((*s.layer_upper - l.z) / d.z);
    }
  }
  if (s.range > 0) {
    const double b = Dot(offset, d);
    // Perpendicular distance avoids subtracting two large squared lengths.
    const double perpendicular = Length(Cross(offset, d));
    if (perpendicular <= s.range) {
      const double root = std::sqrt((s.range - perpendicular) * (s.range + perpendicular));
      cut(-b - root);
      cut(-b + root);
    }
  }
  std::sort(cuts.begin(), cuts.end());
  cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
  for (size_t i = 1; i < cuts.size(); ++i) {
    const Vec3 mid = l + d * ((cuts[i - 1] + cuts[i]) * 0.5);
    const bool layer = (!s.layer_lower || mid.z >= *s.layer_lower) && (!s.layer_upper || mid.z <= *s.layer_upper);
    const bool range = s.range == 0 || Length(mid - Eye(s)) <= s.range;
    g.strokes.push_back({ object, part, { l + d * cuts[i - 1], l + d * cuts[i] }, layer, range });
  }
}
}  // namespace

Vec3 operator+(Vec3 a, Vec3 b) {
  return { a.x + b.x, a.y + b.y, a.z + b.z };
}
Vec3 operator-(Vec3 a, Vec3 b) {
  return { a.x - b.x, a.y - b.y, a.z - b.z };
}
Vec3 operator*(Vec3 a, double b) {
  return { a.x * b, a.y * b, a.z * b };
}
double Dot(Vec3 a, Vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 Cross(Vec3 a, Vec3 b) {
  return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
double Length(Vec3 a) {
  return std::hypot(a.x, a.y, a.z);
}
Vec3 Unit(Vec3 a) {
  const double n = Length(a);
  return n > 0 ? a * (1 / n) : Vec3{};
}
Vec3 Lamp(const Scene& s) {
  return { s.lamp_x, 0, s.lamp_height };
}
Vec3 Eye(const Scene& s) {
  return { 0, 0, s.eye_height };
}
Vec3 BeamDirection(const Scene& s) {
  const double t = s.tilt * kDeg, a = std::remainder(s.azimuth, 360) * kDeg;
  return { -std::sin(t) * std::cos(a), std::sin(t) * std::sin(a), -std::cos(t) };
}
Vec2 BeamAngles(Vec3 direction, double pole_azimuth) {
  const Vec3 d = Unit(direction);
  return { std::atan2(std::hypot(d.x, d.y), -d.z) / kDeg,
           std::hypot(d.x, d.y) > 1e-12 ? std::atan2(d.y, -d.x) / kDeg : pole_azimuth };
}
bool Valid(const Scene& s) {
  for (double v : { s.eye_height, s.lamp_x, s.lamp_height, s.lamp_radius, s.range, s.tilt, s.azimuth, s.half_angle }) {
    if (!std::isfinite(v)) {
      return false;
    }
  }
  return s.lamp_x >= 0 && s.lamp_radius >= 0 && s.range >= 0 && (!s.layer_lower || std::isfinite(*s.layer_lower)) &&
         (!s.layer_upper || std::isfinite(*s.layer_upper)) &&
         (!s.beam_enabled || (s.tilt >= 0 && s.tilt <= 180 && s.half_angle > 0 && s.half_angle < 180));
}
double DisplayExtent(const Scene& s) {
  double extent =
      std::max({ 1.0, s.lamp_x + s.lamp_radius, std::abs(s.lamp_height) + s.lamp_radius, std::abs(s.eye_height) });
  if (s.layer_lower) {
    extent = std::max(extent, std::abs(*s.layer_lower));
  }
  if (s.layer_upper) {
    extent = std::max(extent, std::abs(*s.layer_upper));
  }
  if (s.range > 0) {
    extent = std::max(extent, s.range + std::abs(s.eye_height));
  }
  return extent;
}
double BeamDisplayLength(const Scene& s) {
  // A local angle illustration, not the distance travelled by light. A far
  // observer, open layer or large range must not create a kilometre-long cone.
  return std::max({ 10.0, 2 * std::abs(s.lamp_height), 2 * std::abs(s.eye_height), 4 * s.lamp_radius });
}
Vec3 LayerAnchor(const Scene& s, bool upper) {
  const double horizontal_extent = std::max({ 1.0, s.lamp_x + s.lamp_radius, s.range });
  return { 0, horizontal_extent * (upper ? -0.5 : 0.5), (upper ? s.layer_upper : s.layer_lower).value_or(0) };
}
Geometry BuildGeometry(const Scene& s) {
  Geometry g;
  if (!Valid(s)) {
    return g;
  }
  g.valid = true;
  g.display_extent = DisplayExtent(s);
  const double e = g.display_extent;
  auto plane = [&](Object id, double z) {
    g.strokes.push_back(
        { id, 0, { { -e, -e, z }, { e, -e, z }, { e, e, z }, { -e, e, z }, { -e, -e, z } }, true, true });
  };
  plane(Object::kGround, 0);
  if (s.layer_lower) {
    plane(Object::kLayerLower, *s.layer_lower);
  }
  if (s.layer_upper) {
    plane(Object::kLayerUpper, *s.layer_upper);
  }
  g.markers = { { Object::kLamp, Lamp(s), s.lamp_radius }, { Object::kEye, Eye(s), 0 } };
  g.anchors = { { Object::kLamp, Lamp(s), "Lamp", "m" }, { Object::kEye, Eye(s), "Eye height", "m" } };
  g.strokes.push_back({ Object::kLamp, 0, { { s.lamp_x, 0, 0 }, Lamp(s) }, true, true });
  const Vec3 x{ 1, 0, 0 }, y{ 0, 1, 0 }, z{ 0, 0, 1 };
  if (s.range > 0) {
    Ring(g, Object::kRange, Eye(s), x, y, s.range, 0);
    Ring(g, Object::kRange, Eye(s), x, z, s.range, 1);
    Ring(g, Object::kRange, Eye(s), y, z, s.range, 2);
    g.anchors.push_back({ Object::kRange, Eye(s) + x * s.range, "Range", "m" });
  }
  if (s.layer_lower) {
    g.anchors.push_back({ Object::kLayerLower, LayerAnchor(s, false), "Lower layer", "m" });
  }
  if (s.layer_upper) {
    g.anchors.push_back({ Object::kLayerUpper, LayerAnchor(s, true), "Upper layer", "m" });
  }
  if (s.beam_enabled) {
    const Vec3 axis = BeamDirection(s);
    const Vec3 u = Unit(Cross(std::abs(axis.z) < 0.75 ? z : x, axis)), v = Cross(axis, u);
    const double length = BeamDisplayLength(s), a = s.half_angle * kDeg;
    Ring(g, Object::kBeamWidth, Lamp(s) + axis * (length * std::cos(a)), u, v, length * std::sin(a), 0);
    const auto rim = g.strokes.back().points;
    g.strokes.pop_back();
    for (size_t i = 1; i < rim.size(); ++i) {
      const Vec3 chord = rim[i] - rim[i - 1];
      const double chord_length = Length(chord);
      if (chord_length > 0) {
        ClipSegment(g, s, rim[i - 1], chord * (1 / chord_length), chord_length, Object::kBeamWidth, 0);
      }
    }
    for (int i = 0; i < 8; ++i) {
      const double phi = i * 2 * kPi / 8;
      const Vec3 edge = axis * std::cos(a) + (u * std::cos(phi) + v * std::sin(phi)) * std::sin(a);
      ClipSegment(g, s, Lamp(s), edge, length, Object::kBeamWidth, i + 1);
    }
    ClipSegment(g, s, Lamp(s), axis, length, Object::kBeamAxis, 0);
    g.anchors.push_back({ Object::kBeamAxis, Lamp(s) + axis * length, "Beam direction", "deg" });
  }
  return g;
}
}  // namespace lumice::lamp_scene
