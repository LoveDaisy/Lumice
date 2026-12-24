#ifndef LUMICE_CORE_BACKEND_GPU_ROOT_PARAMS_HPP_
#define LUMICE_CORE_BACKEND_GPU_ROOT_PARAMS_HPP_

#include "core/lat_lut.hpp"
#include "core/math.hpp"
#include "core/scene_values.hpp"
#include "core/shared/lat_path_selection.hpp"
#include "core/shared/pcg_shared.h"

namespace lumice {

// Physical orientation and representative geometry only. Dispatch identity,
// pool size and per-entry allocation overrides belong to the backend session.
inline lm_pcg::GenRootKernelParams MakeGpuRootOrientationParams(const AxisDistribution& axis_dist, uint32_t tri_count,
                                                                uint32_t num_rays) {
  lm_pcg::GenRootKernelParams gp{};
  gp.tri_count = tri_count;
  gp.num_rays = num_rays;
  auto decision = lat_path::SelectLatPath(axis_dist);
  // The GenRootKernelParams wire fields keep their `*_mean_rad` / `*_std_rad` names (see the note
  // at their declaration in pcg_shared.h); on the host side they are fed from the type-erased
  // `center` / `spread` slots, which is exactly what the device kernels re-interpret per type.
  float lat_mean_rad = axis_dist.latitude_dist.center * math::kDegreeToRad;
  float lat_std_rad = axis_dist.latitude_dist.spread * math::kDegreeToRad;

  gp.lat_path = lat_path::ToWireValue(decision.kind);
  gp.lat_dist_type = static_cast<uint32_t>(axis_dist.latitude_dist.type);
  gp.lat_mean_rad = lat_mean_rad;
  gp.lat_std_rad = lat_std_rad;
  gp.lat_rejection_m = decision.rejection_m;
  // Node count is the device signal that the LUT buffers hold valid
  // data (0 on every non-LUT path). The arrays themselves are passed as separate
  // kernel pointer args. Mirrors Metal BuildGenRootParams.
  gp.lat_lut_n = (decision.kind == lat_path::LatPathKind::kLutInverseCdf) ? LatLut::kNodes : 0u;

  gp.az_type = static_cast<uint32_t>(axis_dist.azimuth_dist.type);
  gp.az_mean_rad = axis_dist.azimuth_dist.center * math::kDegreeToRad;
  gp.az_std_rad = axis_dist.azimuth_dist.spread * math::kDegreeToRad;
  gp.az_pad = 0.0f;

  gp.roll_type = static_cast<uint32_t>(axis_dist.roll_dist.type);
  gp.roll_mean_rad = axis_dist.roll_dist.center * math::kDegreeToRad;
  gp.roll_std_rad = axis_dist.roll_dist.spread * math::kDegreeToRad;
  gp.roll_pad = 0.0f;
  gp.alloc_correction = 1.0f;
  return gp;
}

// Preserve float operations and their order from both host builders.
inline void SetGpuIncidentCone(lm_pcg::GenRootKernelParams& gp, const SunParam& sun, uint32_t wl_pool_size) {
  gp.sun_lon = (sun.azimuth_ + 180.0f) * math::kDegreeToRad;
  gp.sun_lat = -sun.altitude_ * math::kDegreeToRad;
  gp.sun_half_angle = (sun.diameter_ * 0.5f) * math::kDegreeToRad;
  gp.wl_pool_size = wl_pool_size;
}

}  // namespace lumice

#endif
