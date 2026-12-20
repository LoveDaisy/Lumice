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

// First-layer lamp dispatch only. Success returns nullptr; otherwise returns
// a static diagnostic and sets count to zero (ordinary tracing of the whole orbit).
const char* MakeLampPlan(const CrystalParam& param, const Crystal& crystal, const DeviceFilterDesc& filter,
                         const std::vector<WlEntry>& pool, size_t populations, bool injected,
                         divergent::LampPlan& plan);

}  // namespace lumice
#endif  // LUMICE_LAMP_PATH_PLAN_HPP_
