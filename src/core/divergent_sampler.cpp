#include "core/divergent_sampler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "config/config_compare.hpp"
#include "config/light_config.hpp"
#include "core/def.hpp"
#include "core/divergent_pose.hpp"
#include "core/math.hpp"
#include "core/shared/lat_path_selection.hpp"
#include "core/simulator.hpp"

namespace lumice {
// Batches revisit the same crystal laws on a worker. Keep a full rotation (a smaller FIFO
// can miss on every visit), keyed by value across scene changes. Return a copy so eviction
// cannot change a live sampler. Only the density is invariant, not the proposal or RNG.
AxisPoseDensity PreparedLampDensity(const AxisDistribution& axis) {
  struct Entry {
    AxisDistribution axis;
    AxisPoseDensity density;
  };
  static thread_local std::array<std::optional<Entry>, kMaxCrystalNum> entries;
  static thread_local size_t next = 0;
  for (const auto& entry : entries) {
    if (entry && entry->axis == axis) {
      return entry->density;
    }
  }
  const AxisPoseDensity density(axis);
  entries[next] = Entry{ axis, density };
  next = (next + 1) % entries.size();
  return density;
}

namespace {
float OpenUniform(RandomNumberGenerator& rng) {
  float u;
  do {
    u = rng.GetUniform();
  } while (!(u > 0 && u < 1));
  return u;
}
}  // namespace

DivergentEventSampler::DivergentEventSampler(const LampParam& lamp, const AxisDistribution& axis)
    : lamp_(MakeDivergentLamp(lamp)), beam_(MakeDivergentBeam(lamp)), medium_(MakeDivergentMedium(lamp)),
      kind_(divergent::SelectSampler(lamp_, DivergentOrientationSupport(axis))), proposal_axis_(axis),
      density_(PreparedLampDensity(axis)) {
  ValidateLamp(lamp);
  if (kind_ == divergent::Sampler::kUnsupported) {
    throw std::invalid_argument("unsupported divergent orientation law");
  }
  // Only azimuth is integrated by closure. Retain the sampled latitude fold sheet
  // so a nonuniform azimuth is evaluated conditional on that sheet, including +pi.
  proposal_axis_.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  if (kind_ == divergent::Sampler::kPose &&
      lat_path::SelectLatPath(proposal_axis_).kind == lat_path::LatPathKind::kLutInverseCdf) {
    lat_lut_ = GetSharedLatLut(proposal_axis_.latitude_dist);
  }
}

DivergentEventSampler::Samples DivergentEventSampler::Sample(divergent::Event event, RandomNumberGenerator& rng) const {
  Samples result;
  // Keep angular support boundaries on the compensated path.
  const bool allow_native = !beam_.enabled && !density_.ReadsAzimuth();
  event.weight /= kReuse;
  for (int reuse = 0; reuse < kReuse; ++reuse) {
    if (kind_ == divergent::Sampler::kToroid) {
      const auto point = divergent::SampleLamp(lamp_, OpenUniform(rng), OpenUniform(rng), OpenUniform(rng));
      divergent::Placement p{};
      if (divergent::SampleToroid(lamp_, beam_, medium_, point, event, OpenUniform(rng), OpenUniform(rng), p) !=
          divergent::Status::kOk) {
        continue;
      }
      // Invert the float pose's chart directly, in double; AxisPoseDensity::Evaluate
      // instead requires a double-precision SO(3) input, not a rounded float matrix.
      const auto& r = p.pose.m;
      const double latitude = std::atan2(static_cast<double>(r[8]), std::hypot(static_cast<double>(r[6]), r[7]));
      p.weight *=
          static_cast<float>(density_.EvaluateAngles(std::atan2(r[5], r[2]), latitude, std::atan2(-r[7], r[6])).value);
      if (p.weight > 0) {
        result.placements[result.count++] = p;
      }
    } else {
      float angles[3]{};
      bool flip = false;
      RandomSampler::SampleSphericalPointsSph(proposal_axis_, angles, 1, lat_lut_, &flip);
      const auto rotation = BuildCrystalRotation(angles[0], angles[1], angles[2]);
      divergent::Mat3 pose{};
      std::copy_n(rotation.GetMat(), 9, pose.m);
      // Preserve the three draws in the same argument positions, even on retry.
      const auto roots = lamp_.radius > 0 ?
                             divergent::PlaceCpuPose(lamp_, event, pose, angles[0], medium_, allow_native,
                                                     OpenUniform(rng), OpenUniform(rng), OpenUniform(rng)) :
                             divergent::PlaceCpuPose(lamp_, event, pose, angles[0], medium_, allow_native);
      for (int i = 0; i < roots.count; ++i) {
        auto p = roots.roots[i];
        const float az_density =
            static_cast<float>(density_.AzimuthFactor(roots.azimuth[i], flip).value / math::kTwoPi);
        p.weight = divergent::PoseWeight(lamp_, beam_, medium_, p, az_density);
        if (p.weight > 0) {
          result.placements[result.count++] = p;
        }
      }
    }
  }
  return result;
}

divergent::DeviceParams MakeDeviceDivergentParams(const LampParam& lamp, const AxisDistribution& axis,
                                                  lm_pcg::GenRootKernelParams proposal) {
  auto convert = [](const Distribution& d) -> divergent::DensityAxis {
    const double center = static_cast<double>(d.center) * math::kDegreeToRadD;
    const double spread = static_cast<double>(d.spread) * math::kDegreeToRadD;
    const float center_hi = static_cast<float>(center);
    const float spread_hi = static_cast<float>(spread);
    return { static_cast<uint32_t>(d.type), center_hi, spread_hi, static_cast<float>(center - center_hi),
             static_cast<float>(spread - spread_hi) };
  };
  const auto density = PreparedLampDensity(axis);
  return { 0u,
           MakeDivergentLamp(lamp),
           MakeDivergentBeam(lamp),
           MakeDivergentMedium(lamp),
           DivergentOrientationSupport(axis),
           { convert(axis.azimuth_dist), convert(axis.latitude_dist), convert(axis.roll_dist),
             static_cast<float>(density.LatitudeNormalizer()) },
           proposal };
}

}  // namespace lumice
