#ifndef LUMICE_CORE_BACKEND_DIVERGENT_PARAMS_HPP_
#define LUMICE_CORE_BACKEND_DIVERGENT_PARAMS_HPP_

#include "core/scene_values.hpp"
#include "core/shared/divergent_shared.h"

namespace lumice {

// Device adapter: pack physical inputs, density and the backend's incident proposal.
// Eligibility consumes physical facts directly, independently of this wire payload.
divergent::DeviceParams MakeDeviceDivergentParams(const LampParam& lamp, const AxisDistribution& axis,
                                                  lm_pcg::GenRootKernelParams proposal);

}  // namespace lumice
#endif
