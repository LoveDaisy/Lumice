#ifndef LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_
#define LUMICE_CORE_BACKEND_LAMP_SAMPLING_HPP_

#include <cmath>
#include <variant>

#include "config/proj_config.hpp"
#include "core/device_filter_desc.hpp"
#include "core/lamp_transmission.hpp"
#include "core/shared/divergent_shared.h"
#include "core/trace_ops.hpp"

namespace lumice {

// Output compatibility is independent of the device memory model. Capture and
// grouped outputs need every ordinary exit; the independent integral has no
// per-ray identity or color mask to hand them.
struct LampOutputContext {
  size_t renderers = 0;
  bool first_generated_layer = false;
  bool capture = false;
  bool color_groups = false;
  size_t color_classes = 0;
  bool assignment = false;
};
inline bool AllowsLampTransmission(const SceneConfig& scene, const LampOutputContext& output) {
  return scene.light_source_.lamp_.has_value() && output.first_generated_layer && output.renderers == 1 &&
         !output.capture && !output.color_groups && !output.color_classes && !output.assignment;
}

// A CPU continuous proposal retains its validated D65/single-entry domain;
// GPU discrete wavelength pools support all illuminants and populations.
enum class LampWavelengthProposal { kDiscretePool, kContinuousCpu };
inline bool UseOrdinaryLampCdf(const SceneConfig& scene, const DeviceFilterDesc& filter, bool illuminant,
                               LampWavelengthProposal proposal = LampWavelengthProposal::kDiscretePool) {
  if (!scene.light_source_.lamp_ || !illuminant || filter.type != kDeviceFilterTypeNone ||
      filter.action != FilterConfig::kFilterIn) {
    return false;
  }
  const auto* spectrum = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
  return proposal == LampWavelengthProposal::kDiscretePool ||
         (HasSingleLampEntry(scene) && spectrum && *spectrum == IlluminantType::kD65);
}

// Limit the variance trade to the tested pose family. The caller also
// excludes capture and grouped outputs.
inline bool SupportsSingleExit(const SceneConfig& scene, bool beam_enabled, divergent::Sampler sampler) {
  const auto* spectrum = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
  if (!spectrum || *spectrum != IlluminantType::kD65 || !HasSingleLampEntry(scene) || scene.max_hits_ > 8 ||
      beam_enabled || sampler != divergent::Sampler::kPose) {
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
inline bool SupportsCpuSingleExit(const SceneConfig& scene, bool beam_enabled, divergent::Sampler sampler) {
  if (!SupportsSingleExit(scene, beam_enabled, sampler)) {
    return false;
  }
  const auto& crystal = scene.ms_.front().setting_.front().crystal_;
  const auto& tilt = crystal.axis_.latitude_dist;
  const float height = std::abs(std::get<PrismCrystalParam>(crystal.param_).h_.Value());
  return crystal.axis_.azimuth_dist.spread == 360 && crystal.axis_.roll_dist.spread == 360 && tilt.center == 0 &&
         tilt.Std() >= 0.5f && tilt.Std() <= 2.0f && height >= 0.5f && height <= 2.0f;
}

inline bool AllowsLampSingleExit(const SceneConfig& scene, const LampOutputContext& output, bool directed, bool beam,
                                 divergent::Sampler sampler, bool cpu = false) {
  return AllowsLampTransmission(scene, output) && !directed &&
         (cpu ? SupportsCpuSingleExit(scene, beam, sampler) : SupportsSingleExit(scene, beam, sampler));
}

}  // namespace lumice
#endif
