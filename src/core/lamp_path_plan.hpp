#ifndef LUMICE_LAMP_PATH_PLAN_HPP_
#define LUMICE_LAMP_PATH_PLAN_HPP_

#include <cstddef>
#include <vector>

#include "core/scene_values.hpp"
#include "core/shared/lamp_path_shared.h"

namespace lumice {
class Crystal;
struct DeviceFilterDesc;
struct WlEntry;

// Integer boundaries for a uniform ticket in [0, ticket_count). The caller
// supplies its RNG resolution, with at least 16 tickets per pool entry.
std::vector<uint32_t> LampWavelengthCdf(const std::vector<WlEntry>& pool, uint32_t ticket_count);

// Invert the piecewise-linear CDF at a CPU batch's stratified coordinate
// in [0,1). Pool midpoints guide the draw, but the spectrum stays continuous.
WlParam SampleLampIlluminant(const std::vector<uint32_t>& cdf, IlluminantType type, float unit);

// Common geometry and optical limits for all prism integrators.
const char* CheckLampPrism(const CrystalParam& param, const Crystal& crystal, const std::vector<WlEntry>& pool,
                           float& height);

// Only aimed roots and straight pairs require this validation window.
constexpr bool WithinLampPathHeight(float height) {
  return height >= 0.05f && height <= 5.0f;
}

// First-layer lamp dispatch only. Success returns nullptr; otherwise returns
// a static diagnostic and sets count to zero (ordinary tracing of the whole orbit).
const char* MakeLampPlan(const CrystalParam& param, const Crystal& crystal, const DeviceFilterDesc& filter,
                         const std::vector<WlEntry>& pool, size_t populations, bool injected,
                         divergent::LampPlan& plan);

}  // namespace lumice
#endif  // LUMICE_LAMP_PATH_PLAN_HPP_
