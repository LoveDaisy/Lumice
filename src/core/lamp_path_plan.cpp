#include "core/lamp_path_plan.hpp"

#include <algorithm>

#include "core/device_filter_desc.hpp"
#include "core/prism_path_geometry.hpp"
#include "core/trace_ops.hpp"

namespace lumice {
const char* MakeLampPlan(const CrystalParam& param, const Crystal& crystal, const DeviceFilterDesc& filter,
                         const std::vector<WlEntry>& pool, size_t populations, bool injected, prism::PathSet& plan) {
  plan.count = 0;
  if (injected || populations != 1) {
    return "requires one generated population";
  }
  if (filter.type != kDeviceFilterTypeRaypath || filter.action != FilterConfig::kFilterIn || filter.canonical_len < 2 ||
      filter.canonical_len > prism::kMaxHits || filter.canonical_bytes[0] < 3) {
    return "requires positive side-entry raypath of 2-7 hits";
  }
  float height;
  if (const auto* reason = CheckRegularPrism(param, crystal, pool, height)) {
    return reason;
  }
  // Keep the float unfolded-corridor proposal within its validated aspect ratios.
  // The parallel-face integral uses no corridor bounds.
  if (height < 0.05f || height > 5.0f) {
    return "height outside [0.05,5]";
  }
  const std::vector<IdType> rp(filter.canonical_bytes, filter.canonical_bytes + filter.canonical_len);
  if (*std::min_element(rp.begin(), rp.end()) < 1 || *std::max_element(rp.begin(), rp.end()) > 8 ||
      filter.fn_period != kHexagonalFnPeriod) {
    return "invalid prism labels";
  }
  // Invert the exact descriptor consumed by the emit gate, not a second
  // inference about symmetry from the sampled geometry or orientation.
  const GeometricSymmetry geom{ filter.shape_p_step, filter.shape_d_mirror_mask, filter.shape_b_applicable != 0 };
  auto paths = ExpandRaypathByPeriod(rp, filter.symmetry, filter.sigma_a, filter.d_applicable != 0,
                                     filter.p_applicable ? PRotationSet::Full() : PRotationSet::Identity(),
                                     filter.b_applicable != 0, filter.fn_period, geom);
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  if (paths.empty() || paths.size() > prism::kMaxPaths) {
    return "invalid orbit size";
  }
  for (size_t i = 0; i < paths.size(); ++i) {
    plan.paths[i] = {};
    if (!UnfoldPrismPath(paths[i], crystal, plan.paths[i])) {
      return "unresolved side corridor";
    }
  }
  plan.height = height;
  plan.count = static_cast<uint32_t>(paths.size());
  return nullptr;
}

}  // namespace lumice
