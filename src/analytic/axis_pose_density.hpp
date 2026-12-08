#ifndef LUMICE_ANALYTIC_AXIS_POSE_DENSITY_HPP_
#define LUMICE_ANALYTIC_AXIS_POSE_DENSITY_HPP_

#include "core/axis_pose_density.hpp"

// Analytic consumers share the foundation implementation with the simulator.
namespace lumice::analytic {
using ::lumice::AxisDensityFlag;
using ::lumice::AxisDensityValue;
using ::lumice::AxisDensityWindow;
using ::lumice::AxisPoseDensity;
using ::lumice::AxisPoseDensityError;
using ::lumice::AxisPoseVariances;
using ::lumice::AxisZenithPoleRawMoment;
}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_AXIS_POSE_DENSITY_HPP_
