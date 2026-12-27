#ifndef LUMICE_CORE_DIVERGENT_POSE_HPP_
#define LUMICE_CORE_DIVERGENT_POSE_HPP_

#include <algorithm>
#include <cmath>

#include "core/shared/divergent_shared.h"

namespace lumice::divergent {

// Host-only speculative arithmetic for the shared Pose equations. All inputs
// to the direction transforms are floats, so their products fit in a double.
struct NativePoseMath {
  using Real = double;
  struct Vector {
    double x, y, z;
  };
  static double From(float x) { return x; }
  static double Sum(float x, float y) { return double(x) + y; }
  static double Add(double x, double y) { return x + y; }
  static double Sub(double x, double y) { return x - y; }
  static double Mul(double x, double y) { return x * y; }
  static double Div(double x, double y) { return x / y; }
  static double Min(double x, double y) { return std::min(x, y); }
  static double Max(double x, double y) { return std::max(x, y); }
  static double Abs(double x) { return std::abs(x); }
  static double Neg(double x) { return -x; }
  static double Sqrt(double x) { return std::sqrt(x); }
  static double Norm(Vector v) { return Sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
  static double Horizontal(double x, double y) { return Sqrt(x * x + y * y); }
  static float Round(double x) { return static_cast<float>(x); }
  static Vec3 Round(Vector v) { return { Round(v.x), Round(v.y), Round(v.z) }; }
  static float ScaleOf(Vector v) { return Round(Max(Abs(v.x), Abs(v.y))); }
  static Vector Apply(Mat3 r, Vec3 v) {
    const auto row = [&](int i) { return double(r.m[i]) * v.x + double(r.m[i + 1]) * v.y + double(r.m[i + 2]) * v.z; };
    return { row(0), row(3), row(6) };
  }
  static Vector Normal(Event event, Mat3 pose) {
    const Vector s = Apply(pose, event.u), t = Apply(pose, event.v);
    return { s.y * t.z - s.z * t.y, s.z * t.x - s.x * t.z, s.x * t.y - s.y * t.x };
  }
  static Vector Rotate(Vector v, double c, double sn) { return { c * v.x - sn * v.y, sn * v.x + c * v.y, v.z }; }

  // Absolute errors from unit-vector dot and cross products scale with lamp
  // distance in the fold equation. Stay well inside a single smooth region,
  // including at BOTH ends of a chord. Allow clearly disjoint intervals too.
  // Empirical dispatch margin, not a root tolerance. Check both signed
  // numerators against the original scale even when a root looks negative:
  // cancellation in a transformed direction can spoil both small terms.
  static constexpr double kMargin = 1e-4;
  static float LampScale(Lamp lamp) {
    return std::max({ std::abs(lamp.center.x), std::abs(lamp.center.y), std::abs(lamp.center.z) });
  }
  static bool ResolveChord(double denom, double nz, Lamp lamp, float c) {
    const double scale = LampScale(lamp);
    return nz > kMargin && c > 1e-6 * scale && Abs(denom - nz * Abs(lamp.center.z)) > nz * c + kMargin * scale;
  }
  static bool ResolveGap(double gap, float distance) { return Abs(gap) > kMargin * distance; }
  static bool ResolveLengths(double a, double b, float distance) { return Min(Abs(a), Abs(b)) > kMargin * distance; }
};

inline bool ResolvedPose(const PoseRoots& roots, Medium medium) {
  if (roots.status == Status::kEmpty) {
    return true;
  }
  if (roots.status != Status::kOk) {
    return false;
  }
  for (int i = 0; i < roots.count; ++i) {
    const auto& p = roots.roots[i];
    const float z = p.b * p.sky.z;
    const double margin = NativePoseMath::kMargin * std::max(p.light_distance, p.b);
    if ((medium.range > 0 && std::abs(p.b - medium.range) <= margin) ||
        (medium.has_z_min && std::abs(z - medium.z_min) <= margin) ||
        (medium.has_z_max && std::abs(z - medium.z_max) <= margin)) {
      return false;
    }
  }
  return true;
}

inline PoseRoots PlaceCpuPose(Lamp lamp, Event event, Mat3 pose, float azimuth, Medium medium, bool allow_native,
                              float disk = 0, float phi = 0, float height = 0, LampPoint* used_source = nullptr) {
  const bool sphere = lamp.radius > 0;
  const float scale = NativePoseMath::LampScale(lamp);
  // Restrict the trial to ordinary scales and small, resolved lamps. This
  // also keeps float intermediates (including the normalized chord span)
  // away from exponent limits. Every other scale retains the original solve.
  if (allow_native && scale >= 1e-8f && scale <= 1e8f &&
      (!sphere || (lamp.radius >= 1e-4f * scale && lamp.radius <= .02f * scale))) {
    const auto chord = sphere ? SamplePoseLampT<NativePoseMath>(lamp, event, pose, disk, phi, height) : LampChord{};
    const auto roots = sphere ?
                           ClosePoseLampT<NativePoseMath>(chord, event, pose, azimuth) :
                           ClosePoseGeometryT<NativePoseMath>({ lamp.center, {} }, event, pose, azimuth, 0, false, 0);
    if (ResolvedPose(roots, medium)) {
      if (used_source) {
        *used_source = sphere ? chord.point : LampPoint{ lamp.center, {} };
      }
      return roots;
    }
  }
  // Retry the whole draw before publishing either root. Never combine a
  // speculative phase, point or importance factor with compensated closure.
  const auto chord = sphere ? SamplePoseLamp(lamp, event, pose, disk, phi, height) : LampChord{};
  if (used_source) {
    *used_source = sphere ? chord.point : LampPoint{ lamp.center, {} };
  }
  return sphere ? ClosePoseLamp(chord, event, pose, azimuth) : ClosePose(lamp.center, event, pose, azimuth, 0);
}
}  // namespace lumice::divergent
#endif
