#ifndef LUMICE_CORE_PRISM_TRANSMISSION_HPP_
#define LUMICE_CORE_PRISM_TRANSMISSION_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "core/axis_pose_density.hpp"
#include "core/math.hpp"
#include "core/shared/optics_shared.h"

// Host double-precision prism apertures. Unit circumdiameter, independent of
// emitter position, propagation medium, random streams and accumulation.
namespace lumice::prism_transmission {
namespace {
// Keep the original TU-local, non-inline declarations. GCC can contract
// operations differently when these helpers are declared inline.
constexpr double kRoot3 = 1.7320508075688772935;
constexpr double kApothem = kRoot3 / 4;

[[maybe_unused]] double Reflection(double mu, double n) {
  if (mu == 0) {
    return 1;
  }
  const double rr = 1 / n;
  return lm_optics::GetReflectRatioT((1 - rr * rr) / (mu * mu) + rr * rr, rr);
}

[[maybe_unused]] double ProjectedTransmission(double mu, double n) {
  const double t = 1 - Reflection(mu, n);
  return mu * t * t;
}

[[maybe_unused]] double HexOverlap(std::array<double, 3> strips) {
  std::sort(strips.begin(), strips.end());
  const auto [u, v, w] = strips;
  // The widest strip cuts two equal corners off the parallelogram.
  const double cut = std::max(0., u + v - w);
  return (4 * u * v - cut * cut) * 2 / kRoot3;
}

// Unfold a side-to-opposite-side ray. Its translated exit rectangle
// must intersect the original height interval (straight) or exactly
// the first reflected copy [h,2h] (one basal reflection).
[[maybe_unused]] double SideAperture(double axial, double mu, double tangent, double height, double n, bool reflected) {
  const double scale = 2 * kApothem / std::sqrt(n * n - 1 + mu * mu);
  const double width = std::max(0., .5 - scale * tangent);
  const double shift = scale * axial;
  const double overlap = reflected ? std::min(shift, 2 * height - shift) : height - shift;
  return width * std::max(0., overlap) * ProjectedTransmission(mu, n);
}

[[maybe_unused]] double BasalArea(double axial, double transverse, double phase, double height, double n) {
  const double shift = height * transverse / std::sqrt(n * n - 1 + axial * axial);
  std::array<double, 3> strips{};
  // Center the overlap of the translated hexagons. Each opposite
  // pair of edges gives a strip narrowed by the projected shift.
  for (int j = 0; j < 3; ++j) {
    strips[j] = std::max(0., kApothem - .5 * shift * std::abs(std::cos(phase + j * math::kPiD / 3)));
  }
  return ProjectedTransmission(axial, n) * HexOverlap(strips);
}

// Subtract the origin from the pole before applying a possibly much
// smaller offset. This also gives exactly zero at either pole.
[[maybe_unused]] double LatitudeCosine(double origin, double offset = 0) {
  return std::sin((math::kHalfPi - std::abs(origin)) - (origin < 0 ? -offset : offset));
}

// Squared half-chord on the unit sphere.
// The offset is kept relative even when adding it to a latitude or
// subtracting the squared axial projection from one would erase it.
[[maybe_unused]] double Haversine(double angle) {
  const double s = std::sin(.5 * angle);
  return s * s;
}

// At fixed latitudes the haversine of the separation is
// hav(delta_lat) + cos(lat1) cos(lat2) hav(delta_az).
struct AzimuthArc {
  double minimum;
  double scale;

  double HalfWidth(double cap) const {
    const double room = Haversine(cap) - minimum;
    if (room <= 0)
      return 0;
    return room >= scale ? math::kPiD : 2 * std::asin(std::sqrt(room / scale));
  }

  double Separation(double az) const { return minimum + scale * Haversine(az); }
};

// The basal displacement must be shorter than one circumdiameter:
// h sin(gamma) / sqrt(n^2 - sin^2(gamma)) < 1. For h > 1 and n < 1.4
// the cones about the two signed axes are disjoint.
struct BasalCone {
  double height;
  double n;
  double phase;
  double unit_az;
  double angle = std::asin(n / std::sqrt(1 + height * height));

  double Area(double latitude_offset, double cosine_product) const {
    const AzimuthArc arc{ Haversine(latitude_offset), cosine_product };
    const double width = arc.HalfWidth(angle);
    if (width == 0)
      return 0;
    // Both signs give the same separation. Restore the fraction of the
    // full turn and retain sin(gamma) even when cos(gamma) rounds to one.
    const double t = arc.Separation(unit_az * width);
    return width / math::kPiD * BasalArea(1 - 2 * t, 2 * std::sqrt(t * (1 - t)), phase, height, n);
  }

  double SpreadArea(const AxisPoseDensity& density, int sign, double elevation, double unit_lat) const {
    // Integrate the narrower latitude interval under both fold sheets.
    const double lo = std::max(-angle, -math::kHalfPi - elevation);
    const double hi = std::min(angle, math::kHalfPi - elevation);
    const double offset = lo + (hi - lo) * unit_lat;
    const double phi = sign * (elevation + offset);
    const double c = LatitudeCosine(elevation, offset);
    const double mass = (hi - lo) * density.GaussianLatitudeMarginal(phi, c);
    return mass * Area(offset, c * LatitudeCosine(elevation));
  }
};

// Fold both signs of the horizontal axial component and all six cyclic
// choices of entry. Each selected directed path has the same roll-averaged
// aperture within its family. The outgoing angle is independent of roll.
struct EquatorFractions {
  double external, internal, side;
};

[[maybe_unused]] EquatorFractions Fractions(uint32_t mask) {
  const auto count = [mask](unsigned start, unsigned n) {
    unsigned total = 0;
    for (unsigned j = start; j < start + n; ++j)
      total += (mask >> j) & 1u;
    return double(total) / n;
  };
  return { count(8, 2), count(10, 2), count(12, 12) };
}

[[maybe_unused]] double EquatorAperture(double c, double p, double phase, double h, double n, EquatorFractions f) {
  const double r = Reflection(c, n);
  double area = f.external * c * r * (1.5 * kApothem);
  // Unfold 121/212 into two prism heights. Parallel entry and exit
  // have reciprocal transmittance, with a single reflection in between.
  const double shift = 2 * h * p / std::sqrt(n * n - p * p);
  std::array<double, 3> strips{};
  double sides = 0;
  for (int j = 0; j < 3; ++j) {
    const double angle = phase + j * math::kPiD / 3;
    const double cosine = std::abs(std::cos(angle));
    strips[j] = std::max(0., kApothem - .5 * shift * cosine);
    if (f.side > 0) {
      sides += SideAperture(c, p * cosine, p * std::abs(std::sin(angle)), h, n, true);
    }
  }
  if (f.internal > 0)
    area += f.internal * c * r * (1 - r) * (1 - r) * HexOverlap(strips);
  if (sides > 0) {
    // Internal axial wave vector is c. Keep total internal reflection
    // on the entire subcritical side of the outgoing Snell radical.
    const double radical = c * c - (n * n - 1);
    const double bounce = radical <= 0 ? 1 : lm_optics::GetReflectRatioT(n * n * radical / (c * c), n);
    area += f.side * sides * bounce;
  }
  return area / (1.5 * (kApothem + h));
}

}  // namespace
}  // namespace lumice::prism_transmission
#endif  // LUMICE_CORE_PRISM_TRANSMISSION_HPP_
