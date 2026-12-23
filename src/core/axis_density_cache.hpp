#ifndef LUMICE_CORE_AXIS_DENSITY_CACHE_HPP_
#define LUMICE_CORE_AXIS_DENSITY_CACHE_HPP_

#include "core/axis_pose_density.hpp"

namespace lumice {
// Shared per-worker cache for axis laws used by placement, prism optics and
// device preparation. Value-keyed across scenes; returned copies survive eviction.
AxisPoseDensity PreparedAxisDensity(const AxisDistribution& axis);
}  // namespace lumice
#endif  // LUMICE_CORE_AXIS_DENSITY_CACHE_HPP_
