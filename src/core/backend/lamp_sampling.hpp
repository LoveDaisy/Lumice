#ifndef LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_
#define LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_

#include <cmath>
#include <variant>

#include "config/proj_config.hpp"
#include "core/lamp_transmission.hpp"
#include "core/shared/divergent_shared.h"
#include "core/trace_ops.hpp"

namespace lumice {

// Limit the variance trade to the tested pose family. The caller also
// excludes capture and grouped outputs.
inline bool SupportsSingleExit(const SceneConfig& scene, const divergent::DeviceParams& params) {
  const auto* spectrum = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
  if (!spectrum || *spectrum != IlluminantType::kD65 || !HasSingleLampEntry(scene) || scene.max_hits_ > 8 ||
      params.beam.enabled || divergent::SelectSampler(params.lamp, params.support) != divergent::Sampler::kPose) {
    return false;
  }
  const auto& setting = scene.ms_.front().setting_.front();
  const auto* filter = std::get_if<SimpleFilterParam>(&setting.filter_.param_);
  if (!filter || !std::holds_alternative<NoneFilterParam>(*filter) ||
      setting.filter_.action_ != FilterConfig::kFilterIn) {
    return false;
  }
  const auto& crystal = setting.crystal_;
  const auto& axis = crystal.axis_;
  return std::holds_alternative<PrismCrystalParam>(crystal.param_) && IsDeterministic(crystal.param_) &&
         axis.IsAzRotationallySymmetric() && axis.IsRollRotationallySymmetric() &&
         axis.latitude_dist.type == DistributionType::kGaussian && axis.latitude_dist.Std() > 0;
}

// CPU placement is expensive enough to trade exit coverage for more roots per
// second only for horizontal columns. Independent transmission additionally
// validates the realized regular prism and medium before the caller enables it.
inline bool SupportsCpuSingleExit(const SceneConfig& scene, const divergent::DeviceParams& params) {
  if (!SupportsSingleExit(scene, params)) {
    return false;
  }
  const auto& crystal = scene.ms_.front().setting_.front().crystal_;
  const auto& tilt = crystal.axis_.latitude_dist;
  const float height = std::abs(std::get<PrismCrystalParam>(crystal.param_).h_.Value());
  return crystal.axis_.azimuth_dist.spread == 360 && crystal.axis_.roll_dist.spread == 360 && tilt.center == 0 &&
         tilt.Std() >= 0.5f && tilt.Std() <= 2.0f && height >= 0.5f && height <= 2.0f;
}

}  // namespace lumice
#endif
