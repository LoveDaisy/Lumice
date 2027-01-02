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
#include "core/device_filter_desc.hpp"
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
// Construction geometry is immutable and shared by all sampling calls.
struct ParallelFaces {
  using Vec = std::array<double, 3>;
  struct Face {
    Vec normal;
    std::vector<Vec> corners;
  };
  std::vector<Face> faces;
  std::vector<std::array<size_t, 2>> pairs;
  double half_surface = 0;
};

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
double Dot(const ParallelFaces::Vec& a, const ParallelFaces::Vec& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Translate the exit polygon back onto the entry plane along the refracted
// line. Convexity makes their intersection exactly the admissible entry area.
// This two-face integral has no analytic-library link dependency or area gate.
double ParallelAperture(const ParallelFaces::Face& entry, const ParallelFaces::Face& exit,
                        const ParallelFaces::Vec& through, double index) {
  const double mu = -Dot(through, entry.normal);
  if (mu <= 0)
    return 0;
  const auto& normal = entry.normal;
  const double depth = std::sqrt(index * index - 1 + mu * mu);
  ParallelFaces::Vec internal;
  for (int j = 0; j < 3; ++j)
    internal[j] = (through[j] + (mu - depth) * normal[j]) / index;
  const double xy = std::hypot(normal[0], normal[1]);
  const ParallelFaces::Vec tangent =
      xy > 0 ? ParallelFaces::Vec{ -normal[1] / xy, normal[0] / xy, 0 } : ParallelFaces::Vec{ 1, 0, 0 };
  const ParallelFaces::Vec up{ normal[1] * tangent[2] - normal[2] * tangent[1],
                               normal[2] * tangent[0] - normal[0] * tangent[2],
                               normal[0] * tangent[1] - normal[1] * tangent[0] };
  using Point = std::array<double, 2>;
  using Polygon = std::vector<Point>;
  const auto signed_area = [](const Polygon& p) {
    double sum = 0;
    for (size_t i = 0; i < p.size(); ++i) {
      const auto& q = p[(i + 1) % p.size()];
      sum += p[i][0] * q[1] - p[i][1] * q[0];
    }
    return .5 * sum;
  };
  const auto project = [&](const ParallelFaces::Face& face) {
    Polygon p;
    for (const auto& corner : face.corners) {
      ParallelFaces::Vec offset;
      for (int j = 0; j < 3; ++j)
        offset[j] = corner[j] - entry.corners[0][j];
      const double distance = Dot(offset, normal) / Dot(internal, normal);
      for (int j = 0; j < 3; ++j)
        offset[j] -= distance * internal[j];
      p.push_back({ Dot(offset, tangent), Dot(offset, up) });
    }
    if (signed_area(p) < 0)
      std::reverse(p.begin(), p.end());
    return p;
  };
  auto polygon = project(entry);
  const auto clip = project(exit);
  Polygon next;
  for (size_t i = 0; i < clip.size() && !polygon.empty(); ++i) {
    const auto& a = clip[i];
    const auto& b = clip[(i + 1) % clip.size()];
    const auto side = [&](const Point& p) { return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]); };
    next.clear();
    auto from = polygon.back();
    double f = side(from);
    for (const auto& to : polygon) {
      const double t = side(to);
      if ((f >= 0) != (t >= 0)) {
        const double fraction = f / (f - t);
        next.push_back({ from[0] + fraction * (to[0] - from[0]), from[1] + fraction * (to[1] - from[1]) });
      }
      if (t >= 0)
        next.push_back(to);
      from = to;
      f = t;
    }
    polygon.swap(next);
  }
  return std::max(0., signed_area(polygon)) * prism_transmission::ProjectedTransmission(mu, index);
}

// Keep exact cardinal atoms exact. In particular, evaluating cos(pi/2)
// from a float Euler angle creates a false positive footprint at grazing.
std::array<double, 2> AxisSinCos(const Distribution& law, float sampled, bool flip = false) {
  if (law.type != DistributionType::kNoRandom && law.spread != 0)
    return { std::sin(double(sampled)), std::cos(double(sampled)) };
  const double degrees = std::remainder(double(law.center), 360.);
  std::array<double, 2> result;
  if (degrees == 0 || std::abs(degrees) == 180)
    result = { 0, degrees == 0 ? 1. : -1. };
  else if (std::abs(degrees) == 90)
    result = { degrees > 0 ? 1. : -1., 0 };
  else
    result = { std::sin(degrees * math::kDegreeToRadD), std::cos(degrees * math::kDegreeToRadD) };
  if (flip)
    for (auto& value : result)
      value = -value;
  return result;
}

// The direct integral knows a path by its faces, never its exit direction.
class FaceGate {
 public:
  FaceGate(const Crystal& crystal, const DeviceFilterDesc& filter, const ComplexFilterParam* compound) : top_(filter) {
    for (size_t i = 0; i < crystal.PolygonFaceCount(); ++i)
      labels_.push_back(static_cast<uint8_t>(crystal.GetFn(static_cast<IdType>(i))));
    if (filter.type == kDeviceFilterTypeComplex && compound) {
      top_.sub_desc_start = top_.and_terms_start = 0;
      detail::BuildComplexSubDescs(*compound, crystal, top_, terms_, term_counts_);
    } else {
      terms_.push_back(filter);
    }
  }
  bool Usable() const {
    return std::all_of(terms_.begin(), terms_.end(), [](const DeviceFilterDesc& term) {
      return term.type == kDeviceFilterTypeNone || term.type == kDeviceFilterTypeRaypath ||
             term.type == kDeviceFilterTypeEntryExit;
    });
  }
  bool Passes(const uint8_t* path, uint8_t length) const {
    const float direction[3]{};
    return lm_filter::DeviceFilterCheck(top_, terms_.data(), term_counts_.data(), path, length, labels_.data(), 0,
                                        direction, kInvalidId);
  }
  uint8_t Label(size_t i) const { return labels_[i]; }

 private:
  DeviceFilterDesc top_;
  std::vector<DeviceFilterDesc> terms_;
  std::vector<uint8_t> term_counts_;
  std::vector<uint8_t> labels_;
};

TransmissionPlan PlanParallelFaces(const CrystalParam& param, const Crystal& crystal, const DeviceFilterDesc& filter,
                                   size_t roots, size_t entry, double correction, const ComplexFilterParam* compound) {
  const FaceGate gate(crystal, filter, compound);
  if (!IsDeterministic(param) || !gate.Usable() || crystal.PolygonFaceCount() == 0)
    return {};
  // Synchronized scalars can realize a shape different from their own values.
  if (std::visit(
          [](const auto& p) {
            return std::any_of(std::begin(p.sync_group_), std::end(p.sync_group_), [](int g) { return g != 0; });
          },
          param))
    return {};
  auto shape = std::make_shared<ParallelFaces>();
  const auto& geom = crystal.CfGeom();
  for (int slot = 0; slot < geom.face_cnt; ++slot) {
    if (!geom.face_present[slot])
      continue;
    const size_t polygon = shape->faces.size();
    if (polygon >= crystal.PolygonFaceCount() || gate.Label(polygon) != geom.face_number[slot])
      return {};
    auto& face = shape->faces.emplace_back();
    double norm = 0;
    for (int j = 0; j < 3; ++j)
      norm += double(geom.face_normal[3 * slot + j]) * geom.face_normal[3 * slot + j];
    if (!(norm > 0))
      return {};
    for (int j = 0; j < 3; ++j)
      face.normal[j] = geom.face_normal[3 * slot + j] / std::sqrt(norm);
    const int count = geom.face_vtx_cnt[slot];
    if (count < 3)
      return {};
    face.corners.resize(count);
    for (int i = 0; i < count; ++i) {
      for (int j = 0; j < 3; ++j)
        face.corners[i][j] = geom.face_vtx[3 * (slot * kCrystalGeomMaxVtxPerFace + i) + j];
    }
    const auto& origin = face.corners[0];
    for (int i = 0; i < count; ++i) {
      const auto& a = face.corners[i];
      const auto& b = face.corners[(i + 1) % count];
      const double u[3]{ a[0] - origin[0], a[1] - origin[1], a[2] - origin[2] };
      const double v[3]{ b[0] - origin[0], b[1] - origin[1], b[2] - origin[2] };
      shape->half_surface +=
          .25 * std::hypot(u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]);
    }
  }
  if (shape->faces.size() != crystal.PolygonFaceCount() || !(shape->half_surface > 0) ||
      !std::isfinite(shape->half_surface))
    return {};
  TransmissionPlan plan;
  const auto* pyramid = std::get_if<PyramidCrystalParam>(&param);
  for (uint8_t i = 0; i < shape->faces.size(); ++i) {
    for (uint8_t j = 0; j < shape->faces.size(); ++j) {
      const auto bit = dv::LampExitBit(2, gate.Label(i), gate.Label(j), 0);
      if (!bit || (bit >> 24 && (!pyramid || pyramid->wedge_angle_u_ != pyramid->wedge_angle_l_)))
        continue;
      double sum = 0;
      for (int k = 0; k < 3; ++k) {
        const double s = shape->faces[i].normal[k] + shape->faces[j].normal[k];
        sum += s * s;
      }
      const uint8_t path[]{ i, j };
      if (sum < 1e-10 && gate.Passes(path, 2)) {
        plan.mask |= bit;
        shape->pairs.push_back({ i, j });
      }
    }
  }
  if (plan.mask) {
    plan.roots = roots;
    plan.attempts = 1 + (roots - 1) / (filter.type == kDeviceFilterTypeNone ? 512 : 8);
    plan.entry = entry;
    plan.correction = correction;
    plan.faces = std::move(shape);
  }
  return plan;
}
}  // namespace

uint32_t TransmissionMask(const Crystal& crystal, const DeviceFilterDesc& filter, uint32_t eligible,
                          const ComplexFilterParam* compound) {
  if (crystal.PolygonFaceCount() != 8) {
    return 0;
  }
  const FaceGate gate(crystal, filter, compound);
  uint32_t seen = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    const auto label = gate.Label(i);
    if (label < 1 || label > 8 || (seen & (1u << (label - 1))))
      return 0;
    seen |= 1u << (label - 1);
  }
  if (!gate.Usable())
    return 0;
  uint32_t mask = 0;
  for (uint8_t length = 1; length <= 3; ++length) {
    for (uint8_t i = 0; i < 8; ++i) {
      for (uint8_t j = 0; j < (length >= 2 ? 8 : 1); ++j) {
        for (uint8_t k = 0; k < (length == 3 ? 8 : 1); ++k) {
          const auto bit = dv::LampExitBit(length, gate.Label(i), gate.Label(j), gate.Label(k));
          const uint8_t path[] = { i, j, k };
          if ((eligible & bit) && gate.Passes(path, length)) {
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
  if (light.beam_ || !WithinTransmissionRadius(light))
    return {};
  const auto latitude = axis.latitude_dist.type;
  float height;
  if ((latitude != DistributionType::kNoRandom && latitude != DistributionType::kGaussian &&
       latitude != DistributionType::kGaussianLegacy) ||
      !axis.IsAzRotationallySymmetric() || !axis.IsRollRotationallySymmetric() ||
      CheckRegularPrism(cfg.param_, crystal, pool, height)) {
    return scene.max_hits_ >= 2 && !pool.empty() &&
                   std::all_of(pool.begin(), pool.end(),
                               [](const WlEntry& w) { return w.n_idx > 1.2f && w.n_idx < 1.4f; }) ?
               PlanParallelFaces(cfg.param_, crystal, filter, roots, entry, correction, compound) :
               TransmissionPlan{};
  }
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
  return { mask, height, roots, straight, equator, entry, correction, {} };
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
  if (plan.faces) {
    const auto& shape = *plan.faces;
    const auto* lut = lat_path::SelectLatPath(axis).kind == lat_path::LatPathKind::kLutInverseCdf ?
                          GetSharedLatLut(axis.latitude_dist) :
                          nullptr;
    const double scale = double(plan.roots) / plan.attempts / plan.faces->half_surface;
    for (size_t i = 0; i < plan.attempts; ++i) {
      const float radius = uniform(), polar = uniform(), longitude = uniform();
      const auto point = dv::SampleLamp(lamp, radius, polar, longitude);
      const double d = std::hypot(double(point.x), double(point.y), double(point.z));
      const auto sky = dv::Unit(point);
      float angles[3];
      bool flip;
      RandomSampler::SampleSphericalPointsSph(axis, angles, 1, lut, &flip, rng);
      const auto az = AxisSinCos(axis.azimuth_dist, angles[0], flip);
      const auto roll = AxisSinCos(axis.roll_dist, angles[2], flip);
      auto lat = AxisSinCos(axis.latitude_dist, angles[1]);
      if (axis.latitude_dist.type == DistributionType::kGaussianLegacy && axis.latitude_dist.spread == 0)
        lat[1] = std::abs(lat[1]);
      // R = Rz(az-pi) Ry(lat-pi/2) Rz(roll), evaluated from latitude
      // itself rather than subtracting a float half-pi. Lamp-to-eye is -sky.
      const double horizontal = -(az[1] * sky.x + az[0] * sky.y);
      const double tangent = az[0] * sky.x - az[1] * sky.y;
      const double x = lat[0] * horizontal + lat[1] * sky.z;
      ParallelFaces::Vec through{ -(roll[1] * x + roll[0] * tangent), roll[0] * x - roll[1] * tangent,
                                  lat[1] * horizontal - lat[0] * sky.z };
      const double norm = std::hypot(through[0], through[1], through[2]);
      for (auto& v : through)
        v /= norm;
      const size_t index = pool.size() == 1 ? 0 : rng.GetUniformIndex(pool.size());
      const double n = pool[index].n_idx;
      double area = 0;
      for (const auto& pair : shape.pairs)
        area += ParallelAperture(shape.faces[pair[0]], shape.faces[pair[1]], through, n);
      const double weight = scale * pool[index].spd_weight * Segment(d, point.z / d, medium) * area;
      if (weight > 0)
        submit({ -sky.x, -sky.y, -sky.z, weight, index });
    }
    return samples;
  }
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
