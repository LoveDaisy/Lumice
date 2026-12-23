#include "core/lamp_transmission.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "config/proj_config.hpp"
#include "core/anchor_buffer.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/divergent_sampler.hpp"
#include "core/lat_lut.hpp"
#include "core/prism_path_geometry.hpp"
#include "core/sample_transform.hpp"
#include "core/shared/filter_shared.h"
#include "core/shared/lat_path_selection.hpp"
#include "core/shared/optics_shared.h"
#include "core/shared/ray_allocation_shared.hpp"

namespace lumice {
namespace {
namespace dv = divergent;
constexpr double kRoot3 = 1.7320508075688772935;
constexpr double kApothem = kRoot3 / 4;

// Scene import and the C API round distance and radius to float independently.
// Compare their shortest round-trip decimals: 3.3 / 10 must admit .33, but
// 1.2 / 10 must exclude the float just above .12. Shift the decimal exponent
// instead of rounding a binary quotient or widening the boundary.
bool WithinTransmissionRadius(const LampParam& light) {
  if (light.radius_ == 0)
    return true;
  const auto decimal_key = [](float value, int shift) {
    // The bundled fmt provides Dragonbox on all targets, including macOS
    // 13.0 without floating-point to_chars. Pad to nine digits for ordering.
    static_assert(std::numeric_limits<float>::max_digits10 == 9);
    auto decimal = fmt::detail::dragonbox::to_decimal(value);
    while (decimal.significand != 0 && decimal.significand < 100'000'000u) {
      decimal.significand *= 10;
      --decimal.exponent;
    }
    return std::pair{ decimal.exponent + shift, decimal.significand };
  };
  return decimal_key(light.radius_, 0) <= decimal_key(light.distance_, -1);
}

double Reflection(double mu, double n) {
  if (mu == 0) {
    return 1;
  }
  const double rr = 1 / n;
  return lm_optics::GetReflectRatioT((1 - rr * rr) / (mu * mu) + rr * rr, rr);
}

double ProjectedTransmission(double mu, double n) {
  const double t = 1 - Reflection(mu, n);
  return mu * t * t;
}

double HexOverlap(std::array<double, 3> strips) {
  std::sort(strips.begin(), strips.end());
  const auto [u, v, w] = strips;
  // The widest strip cuts two equal corners off the parallelogram.
  const double cut = std::max(0., u + v - w);
  return (4 * u * v - cut * cut) * 2 / kRoot3;
}

// Unfold a side-to-opposite-side ray. Its translated exit rectangle
// must intersect the original height interval (straight) or exactly
// the first reflected copy [h,2h] (one basal reflection).
double SideAperture(double axial, double mu, double tangent, double height, double n, bool reflected) {
  const double scale = 2 * kApothem / std::sqrt(n * n - 1 + mu * mu);
  const double width = std::max(0., .5 - scale * tangent);
  const double shift = scale * axial;
  const double overlap = reflected ? std::min(shift, 2 * height - shift) : height - shift;
  return width * std::max(0., overlap) * ProjectedTransmission(mu, n);
}

double BasalArea(double axial, double transverse, double phase, double height, double n) {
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
double LatitudeCosine(double origin, double offset = 0) {
  return std::sin((math::kHalfPi - std::abs(origin)) - (origin < 0 ? -offset : offset));
}

// Squared half-chord on the unit sphere.
// The offset is kept relative even when adding it to a latitude or
// subtracting the squared axial projection from one would erase it.
double Haversine(double angle) {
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

// Draw sky directions in the intersection of the emitter and the
// allowed latitude band, then distance uniformly along the sphere chord.
struct BasalPoint {
  dv::Vec3 sky;
  double distance;
  double elevation;
  double latitude_offset;
  double mass;
};

BasalPoint SampleBasalBall(const LampParam& light, double lat, double cone, double u, double v, double w) {
  const double ratio = double(light.radius_) / light.distance_;
  const double radius = std::asin(ratio);
  const double center = light.altitude_ * math::kDegreeToRadD;
  // Center coordinates on the narrower interval so neither a tiny lamp
  // nor a tiny cone disappears in the subtraction of absolute latitudes.
  const double origin = radius < cone ? center : lat;
  const double lo = std::max({ lat - origin - cone, center - origin - radius, -math::kHalfPi - origin });
  const double hi = std::min({ lat - origin + cone, center - origin + radius, math::kHalfPi - origin });
  if (hi <= lo)
    return {};
  const double offset = lo + (hi - lo) * u;
  const double elevation = origin + offset;
  const double c = LatitudeCosine(origin, offset);
  const AzimuthArc arc{ Haversine((origin - center) + offset), c * LatitudeCosine(center) };
  const double width = arc.HalfWidth(radius);
  const double az = width * (2 * v - 1);
  const double t = arc.Separation(az);
  // Lengths in units of lamp distance. The volume element is
  // r^2 cos(elevation) dr d(elevation) d(az), divided by 4 pi R^3 / 3.
  const double half = std::sqrt(std::max(0., ratio * ratio - 4 * t * (1 - t)));
  const double r = 1 - 2 * t + (2 * w - 1) * half;
  const double mass = 3 * (hi - lo) * width * half * r * r * c / (math::kPiD * ratio * ratio * ratio);
  const double bearing = std::remainder(double(light.azimuth_), 360.) * math::kDegreeToRadD + az;
  return { { float(c * std::cos(bearing)), float(c * std::sin(bearing)), float(std::sin(elevation)) },
           r * light.distance_,
           elevation,
           (origin - lat) + offset,
           mass };
}

// Fold both signs of the horizontal axial component and all six cyclic
// choices of entry. Each selected directed path has the same roll-averaged
// aperture within its family. The outgoing angle is independent of roll.
struct EquatorFractions {
  double external, internal, side;
};

EquatorFractions Fractions(uint32_t mask) {
  const auto count = [mask](unsigned start, unsigned n) {
    unsigned total = 0;
    for (unsigned j = start; j < start + n; ++j)
      total += (mask >> j) & 1u;
    return double(total) / n;
  };
  return { count(8, 2), count(10, 2), count(12, 12) };
}

double EquatorAperture(double c, double p, double phase, double h, double n, EquatorFractions f) {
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

// Along the closed ray the scattering point is b*q. Clipping affects
// the length of its allowed interval, extinction sees the whole segment.
double Segment(double d, double z, const dv::Medium& medium) {
  double lo = 0, hi = medium.range > 0 ? std::min<double>(d, medium.range) : d;
  if (z == 0) {
    if ((medium.has_z_min && medium.z_min > 0) || (medium.has_z_max && medium.z_max < 0)) {
      return 0;
    }
  } else {
    if (medium.has_z_min) {
      const double b = medium.z_min / z;
      if (z > 0)
        lo = std::max(lo, b);
      else
        hi = std::min(hi, b);
    }
    if (medium.has_z_max) {
      const double b = medium.z_max / z;
      if (z > 0)
        hi = std::min(hi, b);
      else
        lo = std::max(lo, b);
    }
  }
  return std::max(0., hi - lo) * std::exp(-medium.extinction * d) / (d * d);
}
}  // namespace

uint32_t TransmissionMask(const Crystal& crystal, const DeviceFilterDesc& filter, uint32_t eligible) {
  const bool all = filter.type == kDeviceFilterTypeNone;
  if (filter.action != FilterConfig::kFilterIn || crystal.PolygonFaceCount() != 8 ||
      (!all && (filter.type != kDeviceFilterTypeRaypath || filter.canonical_len < 1 || filter.canonical_len > 3))) {
    return 0;
  }
  uint8_t labels[8];
  uint32_t seen = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    const auto label = crystal.GetFn(i);
    if (label < 1 || label > 8 || (seen & (1u << (label - 1))))
      return 0;
    labels[i] = static_cast<uint8_t>(label);
    seen |= 1u << (label - 1);
  }
  if (all)
    return eligible;
  const auto length = filter.canonical_len;
  if ((length == 2 && !(eligible & 255u)) || (length != 2 && !(eligible >> 8)))
    return 0;
  uint32_t mask = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    for (uint8_t j = 0; j < (length >= 2 ? 8 : 1); ++j) {
      for (uint8_t k = 0; k < (length == 3 ? 8 : 1); ++k) {
        // Prism rotations, mirrors and basal swaps all preserve these
        // families. A complete positive raypath cannot span families.
        const auto bit = dv::LampExitBit(length, labels[i], labels[j], labels[k]);
        if (!(eligible & bit))
          continue;
        const uint8_t path[] = { i, j, k };
        if (!lm_filter::DeviceFilterMatchRaypath(filter, path, length, labels, 0))
          continue;
        mask |= bit;
      }
    }
  }
  return mask;
}

bool HasSingleLampEntry(const SceneConfig& scene) {
  return scene.light_source_.lamp_ && scene.ms_.size() == 1 && scene.ms_[0].setting_.size() == 1 &&
         scene.ms_[0].setting_[0].crystal_proportion_ > 0;
}

TransmissionPlan PlanTransmission(const SceneConfig& scene, const Crystal& crystal, const DeviceFilterDesc& filter,
                                  const std::vector<WlEntry>& pool, size_t roots) {
  if (!roots || scene.max_hits_ == 0 || !HasSingleLampEntry(scene))
    return {};
  const auto& light = *scene.light_source_.lamp_;
  const auto& cfg = scene.ms_[0].setting_[0].crystal_;
  const auto& axis = cfg.axis_;
  const auto latitude = axis.latitude_dist.type;
  if (latitude != DistributionType::kNoRandom && latitude != DistributionType::kGaussian &&
      latitude != DistributionType::kGaussianLegacy) {
    return {};
  }
  float height;
  if (light.beam_ || !WithinTransmissionRadius(light) || !axis.IsAzRotationallySymmetric() ||
      !axis.IsRollRotationallySymmetric() || CheckRegularPrism(cfg.param_, crystal, pool, height))
    return {};
  uint32_t eligible = scene.max_hits_ >= 2 && scene.max_hits_ <= 8 ? 255u : 0u;
  const auto& tilt = axis.latitude_dist;
  // Folding equivalent faces requires exact full turns, even when the
  // rotational symmetry checks above tolerate a small range error.
  if (light.radius_ == 0 && light.altitude_ == 0 && tilt.center == 0 &&
      (tilt.type == DistributionType::kNoRandom || tilt.spread == 0) && axis.azimuth_dist.spread == 360 &&
      axis.roll_dist.spread == 360) {
    eligible |= scene.max_hits_ >= 3 ? 0xffff00u : 0x300u;
  }
  const auto mask = TransmissionMask(crystal, filter, eligible);
  if (!mask)
    return {};
  // Use more samples when this is the entire requested signal. The
  // denominator counts every draw, including empty overlaps and clips.
  const bool all = filter.type == kDeviceFilterTypeNone;
  const size_t straight = mask & 255u ? 1 + (roots - 1) / (all ? 512 : 8) : 0;
  const size_t equator = mask >> 8 ? 1 + (roots - 1) / (all ? 128 : 8) : 0;
  return { mask, height, roots, straight, equator };
}

std::vector<TransmissionSample> SampleTransmission(const SceneConfig& scene, const TransmissionPlan& plan,
                                                   const std::vector<WlEntry>& pool, uint32_t seed,
                                                   std::optional<RandomNumberGenerator>& stream,
                                                   RayAllocationEntryTally* tally) {
  std::vector<TransmissionSample> samples;
  if (!plan.mask)
    return samples;
  const auto& light = *scene.light_source_.lamp_;
  const auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  if (!stream)
    stream.emplace(seed ^ 0xa1c74835u);
  auto& rng = *stream;
  auto uniform = [&]() {
    float u;
    do {
      u = rng.GetUniform();
    } while (!(u > 0 && u < 1));
    return u;
  };
  const auto lamp = MakeDivergentLamp(light);
  const auto medium = MakeDivergentMedium(light);
  samples.reserve(plan.TotalAttempts());
  // Count each submitted weight once, before any camera or anchor projection.
  // Only the partition counts roots. The sole entry's correction is exactly one.
  auto submit = [&](const TransmissionSample& sample) {
    samples.push_back(sample);
    if (tally) {
      tally->sum_w += sample.weight;
      tally->sum_w2 += sample.weight * sample.weight;
    }
  };
  if (plan.equator_attempts) {
    const auto fractions = Fractions(plan.mask);
    const double scale = double(plan.roots) / plan.equator_attempts;
    const double az = std::remainder(double(light.azimuth_), 360.) * math::kDegreeToRadD;
    const double x = std::cos(az), y = std::sin(az);
    for (size_t i = 0; i < plan.equator_attempts; ++i) {
      // World-horizontal incidence, folded to a quadrant. Compute p
      // independently even when c rounds to one near the crystal axis.
      const double angle = (i + double(uniform())) / plan.equator_attempts * (math::kPiD / 2);
      const double c = std::sin(angle), p = std::cos(angle);
      // H = (1-lambda)s + lambda*t, t = s - 2(s.e)e. The distance
      // Jacobian 1/(D |H|) becomes U/(D c) for u uniform in (-U,U)
      // with (2 lambda - 1)c = p sinh(u). L is the entire optical path.
      const double limit = std::asinh(c / p);
      const double u = (2 * double(uniform()) - 1) * limit;
      const double sh = std::sinh(u), ch = std::cosh(u);
      const double length = light.distance_ / (p * ch);
      const double b = length * .5 * (1 + p * sh / c);
      const double phase = uniform() * (math::kPiD / 6);
      const double sign = uniform() < .5f ? -1 : 1;
      const size_t index = pool.size() == 1 ? 0 : rng.GetUniformIndex(pool.size());
      if ((medium.range > 0 && b > medium.range) || (medium.has_z_min && medium.z_min > 0) ||
          (medium.has_z_max && medium.z_max < 0))
        continue;
      const auto& wl = pool[index];
      const double weight = scale * wl.spd_weight * limit / (light.distance_ * c) *
                            std::exp(-medium.extinction * length) *
                            EquatorAperture(c, p, phase, plan.height, wl.n_idx, fractions);
      if (weight > 0) {
        // Rotate H onto the lamp-to-eye vector and apply that same
        // rotation to t. Its world vertical component is exactly zero.
        const double cs = (p + c * sh) / ch, sn = sign * (c - p * sh) / ch;
        submit({ static_cast<float>(y * sn - x * cs), static_cast<float>(-x * sn - y * cs), 0, weight, index });
      }
    }
  }
  if (!plan.attempts)
    return samples;
  // A fixed pole has no horizontal component. Taking cos of a float
  // half-pi would give grazing light an arbitrary azimuth-dependent sign.
  const auto& latitude = axis.latitude_dist;
  const bool fixed = latitude.type == DistributionType::kNoRandom || latitude.spread == 0;
  const double degrees = std::remainder(double(latitude.center), 360.);
  const bool pole = fixed && std::abs(degrees) == 90;
  const auto* lut = lat_path::SelectLatPath(axis).kind == lat_path::LatPathKind::kLutInverseCdf ?
                        GetSharedLatLut(axis.latitude_dist) :
                        nullptr;
  int sides = 0;
  for (int j = 2; j < 8; ++j)
    sides += (plan.mask >> j) & 1u;
  // Keep the two full-turn uniforms before conversion to absolute float
  // angles. The side integral uses the original azimuth and independent
  // phase. The basal cone reuses the same draws without advancing the RNG.
  auto tilt = axis;
  tilt.azimuth_dist = tilt.roll_dist = { DistributionType::kNoRandom, 0, 0 };
  std::optional<AxisPoseDensity> density;
  const double height = plan.height;
  // EquatorAperture includes this same surface normalization internally.
  const double scale = double(plan.roots) / plan.attempts / (1.5 * (kApothem + height));
  for (size_t i = 0; i < plan.attempts; ++i) {
    const float radius = uniform();
    const float polar = uniform();
    const float longitude = uniform();
    const auto point = dv::SampleLamp(lamp, radius, polar, longitude);
    const auto sky = dv::Unit(point);
    const double d = std::sqrt(double(point.x) * point.x + double(point.y) * point.y + double(point.z) * point.z);
    float angles[3];
    bool flip;
    RandomSampler::SampleSphericalPointsSph(tilt, angles, 1, lut, &flip, rng);
    // The original azimuth and roll slots double as cone latitude and azimuth.
    const float azimuth_draw = rng.GetUniform();
    const float roll_draw = rng.GetUniform();
    const double lat = fixed ? degrees * math::kDegreeToRadD : angles[1];
    const float azimuth = TransformDistribution(axis.azimuth_dist, { azimuth_draw });
    const double az = ComposeAxisAngles({ angles[1], flip }, azimuth, 0)[0];
    const double z =
        pole ? (degrees > 0 ? point.z : -point.z) / d :
               (point.z * std::sin(lat) + std::cos(lat) * (point.x * std::cos(az) + point.y * std::sin(az))) / d;
    // Reflection symmetry halves the 60-degree sector. Jitter each
    // stratum anew, independent of the light, axis and spectrum.
    const double phase = (i + double(uniform())) / plan.attempts * (math::kPiD / 6);
    const size_t index = pool.size() == 1 ? 0 : rng.GetUniformIndex(pool.size());
    const auto& wl = pool[index];
    const double n = wl.n_idx;
    auto emit = [&](dv::Vec3 direction, double d_eye, double vertical, double area) {
      const double weight = scale * wl.spd_weight * Segment(d_eye, vertical, medium) * area;
      if (weight > 0)
        submit({ -direction.x, -direction.y, -direction.z, weight, index });
    };

    // Free roll gives each directed side one sixth of the cyclic sum.
    double area = 0;
    if (sides) {
      const double rho = std::sqrt(std::max(0., 1 - z * z));
      for (int j = 0; j < 3; ++j) {
        const double angle = phase + j * math::kPiD / 3;
        area += SideAperture(std::abs(z), rho * std::abs(std::cos(angle)), rho * std::abs(std::sin(angle)), height, n,
                             false);
      }
      area *= sides / 6.;
    }
    // One circumdiameter bounds the transverse shift for base overlap.
    // Above this height the two refracted cones are disjoint for ice.
    // Sample their shrinking arcs directly to reduce variance.
    if (height <= 1) {
      if (plan.mask & (z > 0 ? 1u : 2u))
        area += BasalArea(std::abs(z), std::sqrt(std::max(0., 1 - z * z)), phase, height, n);
    } else if (plan.mask & 3u) {
      const BasalCone cone{ height, n, phase, roll_draw };
      const bool guide_lat = !fixed && cone.angle < latitude.spread * math::kDegreeToRadD;
      if (guide_lat && !density)
        density.emplace(PreparedLampDensity(axis));
      const double elevation = light.radius_ == 0 ?
                                   light.altitude_ * math::kDegreeToRadD :
                                   std::atan2(double(point.z), std::hypot(double(point.x), double(point.y)));
      for (unsigned base = 0; base < 2; ++base) {
        if (!(plan.mask & (1u << base)))
          continue;
        const int sign = base == 0 ? 1 : -1;
        const double phi = sign * lat;
        const double horizontal = pole ? 0 : std::cos(phi);
        if (fixed && light.radius_ > 0) {
          // A different source point also needs its own segment and pixel.
          const auto q = SampleBasalBall(light, phi, cone.angle, radius, polar, longitude);
          if (q.mass > 0)
            emit(q.sky, q.distance, std::sin(q.elevation),
                 q.mass * cone.Area(q.latitude_offset, horizontal * std::cos(q.elevation)));
        } else if (guide_lat) {
          area += cone.SpreadArea(*density, sign, elevation, azimuth_draw);
        } else {
          area += cone.Area(elevation - phi, horizontal * LatitudeCosine(elevation));
        }
      }
    }
    emit(sky, d, point.z / d, area);
  }
  return samples;
}

TransmissionStats TransmissionWindow::Accumulate(const SceneConfig& scene, const TransmissionPlan& plan,
                                                 const std::vector<WlEntry>& pool, uint32_t seed,
                                                 const lm_proj::ProjParams& view, bool far_shadow,
                                                 RayAllocationEntryTally* tally) {
  const auto samples = SampleTransmission(scene, plan, pool, seed, stream_, tally);
  return planes_.Project(samples, pool, view, far_shadow);
}

TransmissionStats TransmissionPlanes::Project(const std::vector<TransmissionSample>& samples,
                                              const std::vector<WlEntry>& pool, const lm_proj::ProjParams& view,
                                              bool far_shadow) {
  TransmissionStats stats{ samples.size() };
  const auto anchor = BuildAnchorProjParams();
  for (const auto& s : samples) {
    const auto& wl = pool.at(s.wavelength);
    stats.weight += s.weight;
    ProjectAndClassifyRay(view, view.img_w, view.img_h, s.x, s.y, s.z, [&](int pixel, bool primary, float factor) {
      const double weight = s.weight * factor;
      auto add = [&](Plane& plane) {
        auto& xyz = plane[pixel];
        xyz[0] += weight * wl.cmf_x;
        xyz[1] += weight * wl.cmf_y;
        xyz[2] += weight * wl.cmf_z;
      };
      add(image);
      if (primary)
        stats.landed += weight;
      else if (far_shadow)
        add(far_image);
    });
    ProjectAndClassifyRay(anchor, anchor.img_w, anchor.img_h, s.x, s.y, s.z,
                          [&](int pixel, bool, float factor) { anchor_y[pixel] += s.weight * wl.cmf_y * factor; });
  }
  landed += stats.landed;
  return stats;
}

void TransmissionWindow::DrainImage(float* xyz, float& landed,
                                    std::shared_ptr<const TransmissionPlanes>* transmission) {
  if (transmission) {
    transmission->reset();
    // Far hits are also in image. The independent sky anchor can be the
    // only nonempty plane when the lamp is outside the camera view.
    if (!planes_.image.empty() || !planes_.anchor_y.empty())
      *transmission = std::make_shared<const TransmissionPlanes>(std::exchange(planes_, TransmissionPlanes{}));
    return;
  }
  TransmissionPlanes::AddTo(planes_.image, xyz);
  planes_.image.clear();
  landed += static_cast<float>(planes_.landed);
  planes_.landed = 0;
}
void TransmissionWindow::DrainFar(float* xyz) {
  TransmissionPlanes::AddTo(planes_.far_image, xyz);
  planes_.far_image.clear();
}
void TransmissionWindow::DrainAnchor(std::vector<float>& anchor) {
  for (const auto& [pixel, y] : planes_.anchor_y)
    anchor[pixel] += static_cast<float>(y);
  planes_.anchor_y.clear();
}
}  // namespace lumice
