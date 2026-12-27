#include "core/divergent_sampler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "config/light_config.hpp"
#include "core/axis_density_cache.hpp"
#include "core/def.hpp"
#include "core/divergent_pose.hpp"
#include "core/math.hpp"
#include "core/shared/lat_path_selection.hpp"
#include "core/trace_ops.hpp"

namespace lumice {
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
      density_(PreparedAxisDensity(axis)) {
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

DivergentEventSampler::Samples DivergentEventSampler::Sample(divergent::Event event, RandomNumberGenerator& rng,
                                                             Provenance* provenance) const {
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
        if (provenance) {
          provenance->sources[result.count] = { point, {} };
          provenance->reuse[result.count] = reuse;
          provenance->branch[result.count] = 0;
        }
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
      divergent::LampPoint source{};
      const auto roots =
          lamp_.radius > 0 ?
              divergent::PlaceCpuPose(lamp_, event, pose, angles[0], medium_, allow_native, OpenUniform(rng),
                                      OpenUniform(rng), OpenUniform(rng), provenance ? &source : nullptr) :
              divergent::PlaceCpuPose(lamp_, event, pose, angles[0], medium_, allow_native, 0, 0, 0,
                                      provenance ? &source : nullptr);
      for (int i = 0; i < roots.count; ++i) {
        auto p = roots.roots[i];
        const float az_density =
            static_cast<float>(density_.AzimuthFactor(roots.azimuth[i], flip).value / math::kTwoPi);
        p.weight = divergent::PoseWeight(lamp_, beam_, medium_, p, az_density);
        if (p.weight > 0) {
          if (provenance) {
            provenance->sources[result.count] = source;
            provenance->reuse[result.count] = reuse;
            provenance->branch[result.count] = i;
          }
          result.placements[result.count++] = p;
        }
      }
    }
  }
  return result;
}

}  // namespace lumice
