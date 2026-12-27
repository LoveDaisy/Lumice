#include "core/lamp_transmission.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "config/proj_config.hpp"
#include "core/anchor_buffer.hpp"
#include "core/axis_density_cache.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/lat_lut.hpp"
#include "core/prism_path_geometry.hpp"
#include "core/prism_transmission.hpp"
#include "core/sample_transform.hpp"
#include "core/shared/divergent_shared.h"
#include "core/shared/filter_shared.h"
#include "core/shared/lat_path_selection.hpp"
#include "core/shared/ray_allocation_shared.hpp"
#include "core/trace_ops.hpp"

namespace lumice {
namespace {
namespace dv = divergent;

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
  const double c = prism_transmission::LatitudeCosine(origin, offset);
  const prism_transmission::AzimuthArc arc{ prism_transmission::Haversine((origin - center) + offset),
                                            c * prism_transmission::LatitudeCosine(center) };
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

uint32_t TransmissionMask(const Crystal& crystal, const DeviceFilterDesc& filter, uint32_t eligible,
                          const ComplexFilterParam* compound) {
  if (crystal.PolygonFaceCount() != 8) {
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
  auto top = filter;
  std::vector<DeviceFilterDesc> terms;
  std::vector<uint8_t> term_counts;
  if (filter.type == kDeviceFilterTypeComplex && compound) {
    top.sub_desc_start = top.and_terms_start = 0;
    detail::BuildComplexSubDescs(*compound, crystal, top, terms, term_counts);
  } else {
    terms.push_back(filter);
  }
  // The integral knows an exit by its faces only.
  if (!std::all_of(terms.begin(), terms.end(), [](const DeviceFilterDesc& term) {
        return term.type == kDeviceFilterTypeNone || term.type == kDeviceFilterTypeRaypath ||
               term.type == kDeviceFilterTypeEntryExit;
      })) {
    return 0;
  }
  uint32_t mask = 0;
  const float direction[3]{};
  for (uint8_t length = 1; length <= 3; ++length) {
    for (uint8_t i = 0; i < 8; ++i) {
      for (uint8_t j = 0; j < (length >= 2 ? 8 : 1); ++j) {
        for (uint8_t k = 0; k < (length == 3 ? 8 : 1); ++k) {
          const auto bit = dv::LampExitBit(length, labels[i], labels[j], labels[k]);
          const uint8_t path[] = { i, j, k };
          if ((eligible & bit) && lm_filter::DeviceFilterCheck(top, terms.data(), term_counts.data(), path, length,
                                                               labels, 0, direction, kInvalidId)) {
            mask |= bit;
          }
        }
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
                                  const std::vector<WlEntry>& pool, size_t roots, size_t entry, double correction,
                                  const ComplexFilterParam* compound) {
  if (!roots || scene.max_hits_ == 0 || !scene.light_source_.lamp_ || scene.ms_.size() != 1)
    return {};
  const auto& light = *scene.light_source_.lamp_;
  const auto& setting = scene.ms_[0].setting_.at(entry);
  if (setting.crystal_proportion_ <= 0)
    return {};
  const auto& cfg = setting.crystal_;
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
  uint32_t eligible = scene.max_hits_ >= 2 ? 255u : 0u;
  const auto& tilt = axis.latitude_dist;
  // Folding equivalent faces requires exact full turns, even when the
  // rotational symmetry checks above tolerate a small range error.
  if (light.radius_ == 0 && light.altitude_ == 0 && tilt.center == 0 &&
      (tilt.type == DistributionType::kNoRandom || tilt.spread == 0) && axis.azimuth_dist.spread == 360 &&
      axis.roll_dist.spread == 360) {
    eligible |= scene.max_hits_ >= 3 ? 0xffff00u : 0x300u;
  }
  const auto mask = TransmissionMask(crystal, filter, eligible, compound);
  if (!mask)
    return {};
  // Use more samples when this is the entire requested signal. The
  // denominator counts every draw, including empty overlaps and clips.
  const bool all = filter.type == kDeviceFilterTypeNone;
  const size_t straight = mask & 255u ? 1 + (roots - 1) / (all ? 512 : 8) : 0;
  const size_t equator = mask >> 8 ? 1 + (roots - 1) / (all ? 128 : 8) : 0;
  return { mask, height, roots, straight, equator, entry, correction };
}

std::vector<TransmissionSample> SampleTransmission(const SceneConfig& scene, const TransmissionPlan& plan,
                                                   const std::vector<WlEntry>& pool, uint32_t seed,
                                                   std::optional<RandomNumberGenerator>& stream,
                                                   RayAllocationEntryTally* tally) {
  std::vector<TransmissionSample> samples;
  if (!plan.mask)
    return samples;
  const auto& light = *scene.light_source_.lamp_;
  const auto& axis = scene.ms_[0].setting_.at(plan.entry).crystal_.axis_;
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
  // Only the partition counts roots. Moments exclude this entry's p/q correction.
  auto submit = [&](TransmissionSample sample) {
    if (tally) {
      tally->sum_w += sample.weight;
      tally->sum_w2 += sample.weight * sample.weight;
    }
    sample.weight *= plan.correction;
    samples.push_back(sample);
  };
  if (plan.equator_attempts) {
    const auto fractions = prism_transmission::Fractions(plan.mask);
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
                            prism_transmission::EquatorAperture(c, p, phase, plan.height, wl.n_idx, fractions);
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
  const double scale = double(plan.roots) / plan.attempts / (1.5 * (prism_transmission::kApothem + height));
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
        area += prism_transmission::SideAperture(std::abs(z), rho * std::abs(std::cos(angle)),
                                                 rho * std::abs(std::sin(angle)), height, n, false);
      }
      area *= sides / 6.;
    }
    // One circumdiameter bounds the transverse shift for base overlap.
    // Above this height the two refracted cones are disjoint for ice.
    // Sample their shrinking arcs directly to reduce variance.
    if (height <= 1) {
      if (plan.mask & (z > 0 ? 1u : 2u))
        area += prism_transmission::BasalArea(std::abs(z), std::sqrt(std::max(0., 1 - z * z)), phase, height, n);
    } else if (plan.mask & 3u) {
      const prism_transmission::BasalCone cone{ height, n, phase, roll_draw };
      const bool guide_lat = !fixed && cone.angle < latitude.spread * math::kDegreeToRadD;
      if (guide_lat && !density)
        density.emplace(PreparedAxisDensity(axis));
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
          area += cone.Area(elevation - phi, horizontal * prism_transmission::LatitudeCosine(elevation));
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
