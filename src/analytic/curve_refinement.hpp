#ifndef LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_
#define LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_

#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>

#include "analytic/axis_pose_density.hpp"
#include "analytic/pose_curve.hpp"

namespace lumice::analytic {

struct CurveRefinementParams {
  double tolerance = 0.025;  // decades above the per-channel peak-relative floor
  double min_step = 1e-4;    // original continuation arclength, radians
  int node_budget = 160;     // adaptive nodes only; resolved events do not consume this budget
  std::size_t max_nodes = std::numeric_limits<std::size_t>::max();  // total capacity; existing nodes are never removed
};

struct CurveRefinementCallbacks {
  // Return an on-manifold node with arclength strictly inside the original edge's coordinate interval.
  std::function<std::optional<PoseCurveNode>(const PoseCurveNode&, const PoseCurveNode&)> midpoint;
  // Four nonnegative channels; the engine fills channel 3 with optional pose density (otherwise NaN).
  // Finite values are floored per channel; a nonfinite endpoint/midpoint
  // skips that channel on the edge. An above/below-floor midpoint pocket gets at least 1 decade priority.
  std::function<std::array<double, 4>(const PoseCurveNode&)> quantities;
  std::function<std::optional<PoseCurveNode>(const CurveEvent&)> event_node;
  // Optional intrinsic distance for rebuilding arclength; otherwise retain the original coordinate.
  std::function<double(const PoseCurveNode&, const PoseCurveNode&)> distance;
};

// Worst-error-first post-continuation refinement. Non-fiber point-image edges/events are untouched.
// Existing nodes/segments are retained; only indices and event arclengths are remapped.
int RefinePoseCurve(PoseCurve* curve, const CurveRefinementCallbacks& callbacks,
                    const CurveRefinementParams& params = {}, const AxisPoseDensity* density = nullptr);

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_
