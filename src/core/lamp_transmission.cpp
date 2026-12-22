#include "core/lamp_transmission.hpp"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "config/proj_config.hpp"
#include "core/anchor_buffer.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/lat_lut.hpp"
#include "core/shared/filter_shared.h"
#include "core/shared/lat_path_selection.hpp"
#include "core/shared/optics_shared.h"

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

double ProjectedTransmission(double mu, double n) {
  if (mu == 0) {
    return 0;
  }
  const double rr = 1 / n;
  const double t = 1 - lm_optics::GetReflectRatioT((1 - rr * rr) / (mu * mu) + rr * rr, rr);
  return mu * t * t;
}

// q points from eye to emitter. z is its projection on the crystal axis.
// Free roll makes the in-plane phase uniform even conditional on z. Average
// over the six cyclic rotations of each draw: every directed side receives
// exactly one sixth of the sum. The two bases are NOT interchangeable.
double Aperture(double z, double phase, double height, double n, uint32_t mask, double side_fraction) {
  const double rho = std::sqrt(std::max(0., 1 - z * z));
  const double axial_scale = height / std::sqrt(n * n - 1 + z * z);
  double sides = 0;
  std::array<double, 3> strips{};
  for (int j = 0; j < 3; ++j) {
    const double angle = phase + j * math::kPiD / 3;
    const double mu = rho * std::abs(std::cos(angle));
    // Center the overlap of two translated hexagons. Each opposite
    // pair of edges gives a strip narrowed by the projected shift.
    strips[j] = std::max(0., kApothem - .5 * axial_scale * mu);
    if (side_fraction > 0) {
      const double scale = 2 * kApothem / std::sqrt(n * n - 1 + mu * mu);
      const double width = std::max(0., .5 - scale * rho * std::abs(std::sin(angle)));
      const double overlap = width * std::max(0., height - scale * std::abs(z));
      sides += overlap * ProjectedTransmission(mu, n);
    }
  }
  double area = sides * side_fraction;
  if (mask & (z > 0 ? 1u : 2u)) {
    std::sort(strips.begin(), strips.end());
    const auto [u, v, w] = strips;
    // The widest strip cuts two equal corners off the parallelogram.
    const double cut = std::max(0., u + v - w);
    area += ProjectedTransmission(std::abs(z), n) * (4 * u * v - cut * cut) * 2 / kRoot3;
  }
  return area / (1.5 * (kApothem + height));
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

uint32_t TransmissionMask(const Crystal& crystal, const DeviceFilterDesc& filter) {
  const bool all = filter.type == kDeviceFilterTypeNone;
  if (filter.action != FilterConfig::kFilterIn || crystal.PolygonFaceCount() != 8 ||
      (!all && (filter.type != kDeviceFilterTypeRaypath || filter.canonical_len != 2))) {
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
  uint32_t mask = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    for (uint8_t j = 0; j < 8; ++j) {
      const uint8_t pair[] = { i, j };
      if (!all && !lm_filter::DeviceFilterMatchRaypath(filter, pair, 2, labels, 0))
        continue;
      if (dv::OwnsTransmission(seen, 2, labels[i], labels[j])) {
        mask |= 1u << (labels[i] - 1);
      } else if (!all) {
        return 0;  // Never split a mixed filter orbit.
      }
    }
  }
  return mask;
}

TransmissionPlan PlanTransmission(const SceneConfig& scene, const Crystal& crystal, const DeviceFilterDesc& filter,
                                  const std::vector<WlEntry>& pool, size_t roots) {
  if (!roots || scene.ms_.size() != 1 || scene.ms_[0].setting_.size() != 1 || scene.max_hits_ < 2 ||
      scene.max_hits_ > 8 || scene.ray_allocation_ != SceneConfig::RayAllocationMode::kProportional ||
      !scene.light_source_.lamp_)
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
      !axis.IsRollRotationallySymmetric() || CheckLampPrism(cfg.param_, crystal, pool, height))
    return {};
  const auto mask = TransmissionMask(crystal, filter);
  if (!mask)
    return {};
  // Use more samples when this is the entire requested signal. The
  // denominator counts every draw, including empty overlaps and clips.
  const size_t stride = filter.type == kDeviceFilterTypeNone ? 512 : 8;
  return { mask, height, roots, 1 + (roots - 1) / stride };
}

std::vector<TransmissionSample> SampleTransmission(const SceneConfig& scene, const TransmissionPlan& plan,
                                                   const std::vector<WlEntry>& pool, uint32_t seed,
                                                   std::optional<RandomNumberGenerator>& stream) {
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
  samples.reserve(plan.attempts);
  const double scale = double(plan.roots) / plan.attempts;
  for (size_t i = 0; i < plan.attempts; ++i) {
    const float radius = uniform();
    const float polar = uniform();
    const auto point = dv::SampleLamp(lamp, radius, polar, uniform());
    const auto sky = dv::Unit(point);
    const double d = std::sqrt(double(point.x) * point.x + double(point.y) * point.y + double(point.z) * point.z);
    float angles[3];
    RandomSampler::SampleSphericalPointsSph(axis, angles, 1, lut, nullptr, rng);
    const double lat = fixed ? degrees * math::kDegreeToRadD : angles[1];
    const double az = angles[0];
    const double z =
        pole ? (degrees > 0 ? point.z : -point.z) / d :
               (point.z * std::sin(lat) + std::cos(lat) * (point.x * std::cos(az) + point.y * std::sin(az))) / d;
    // Reflection symmetry halves the 60-degree sector. Jitter each
    // stratum anew, independent of the light, axis and spectrum.
    const double phase = (i + double(uniform())) / plan.attempts * (math::kPiD / 6);
    const size_t index = pool.size() == 1 ? 0 : rng.GetUniformIndex(pool.size());
    const auto& wl = pool[index];
    const double weight = scale * wl.spd_weight * Segment(d, point.z / d, medium) *
                          Aperture(z, phase, plan.height, wl.n_idx, plan.mask, sides / 6.);
    if (weight > 0)
      samples.push_back({ -sky.x, -sky.y, -sky.z, static_cast<float>(weight), index });
  }
  return samples;
}

TransmissionStats TransmissionWindow::Accumulate(const SceneConfig& scene, const TransmissionPlan& plan,
                                                 const std::vector<WlEntry>& pool, uint32_t seed,
                                                 const lm_proj::ProjParams& view, bool far_shadow) {
  const auto samples = SampleTransmission(scene, plan, pool, seed, stream_);
  TransmissionStats stats{ samples.size() };
  const auto anchor = BuildAnchorProjParams();
  for (const auto& s : samples) {
    const auto& wl = pool[s.wavelength];
    stats.weight += s.weight;
    ProjectAndClassifyRay(view, view.img_w, view.img_h, s.x, s.y, s.z, [&](int pixel, bool primary, float factor) {
      const double weight = double(s.weight) * factor;
      auto add = [&](Plane& plane) {
        auto& xyz = plane[pixel];
        xyz[0] += weight * wl.cmf_x;
        xyz[1] += weight * wl.cmf_y;
        xyz[2] += weight * wl.cmf_z;
      };
      add(image_);
      if (primary)
        stats.landed += weight;
      else if (far_shadow)
        add(far_image_);
    });
    ProjectAndClassifyRay(anchor, anchor.img_w, anchor.img_h, s.x, s.y, s.z, [&](int pixel, bool, float factor) {
      anchor_[pixel] += double(s.weight) * wl.cmf_y * factor;
    });
  }
  landed_ += stats.landed;
  return stats;
}

void TransmissionWindow::Drain(Plane& plane, float* xyz) {
  for (const auto& [pixel, value] : plane) {
    for (int j = 0; j < 3; ++j)
      xyz[3 * pixel + j] += static_cast<float>(value[j]);
  }
  plane.clear();
}
void TransmissionWindow::DrainImage(float* xyz, float& landed) {
  Drain(image_, xyz);
  landed += static_cast<float>(landed_);
  landed_ = 0;
}
void TransmissionWindow::DrainFar(float* xyz) {
  Drain(far_image_, xyz);
}
void TransmissionWindow::DrainAnchor(std::vector<float>& anchor) {
  for (const auto& [pixel, y] : anchor_)
    anchor[pixel] += static_cast<float>(y);
  anchor_.clear();
}
}  // namespace lumice
