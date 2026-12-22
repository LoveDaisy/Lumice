#ifndef LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_
#define LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_

#include <variant>

#include "config/proj_config.hpp"
#include "core/shared/divergent_shared.h"
#include "core/trace_ops.hpp"

namespace lumice {

// Limit the variance trade to the tested pose family. The caller also
// excludes capture, adaptive second moments and grouped outputs.
inline bool SupportsSingleExit(const SceneConfig& scene, const divergent::DeviceParams& params) {
  const auto* spectrum = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
  if (!spectrum || *spectrum != IlluminantType::kD65 || scene.ms_.size() != 1 ||
      scene.ms_.front().setting_.size() != 1 || scene.max_hits_ > 8 ||
      scene.ray_allocation_ != SceneConfig::RayAllocationMode::kProportional || params.beam.enabled ||
      divergent::SelectSampler(params.lamp, params.support) != divergent::Sampler::kPose) {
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

}  // namespace lumice
#endif
