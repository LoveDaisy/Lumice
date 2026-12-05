#ifndef LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_
#define LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_

#include <array>
#include <functional>
#include <optional>

#include "analytic/pose_curve.hpp"

namespace lumice::analytic {

struct CurveRefinementParams {
  double tolerance = 0.025;  // decades above the per-channel peak-relative floor
  double min_step = 1e-4;    // original continuation arclength, radians
  int node_budget = 160;     // adaptive nodes only; resolved events do not consume this budget
};

struct CurveRefinementCallbacks {
  // Return an on-manifold node with arclength strictly inside the original edge's coordinate interval.
  std::function<std::optional<PoseCurveNode>(const PoseCurveNode&, const PoseCurveNode&)> midpoint;
  std::function<std::array<double, 3>(const PoseCurveNode&)> quantities;
  std::function<std::optional<PoseCurveNode>(const CurveEvent&)> event_node;
  // Optional intrinsic distance for rebuilding arclength; otherwise retain the original coordinate.
  std::function<double(const PoseCurveNode&, const PoseCurveNode&)> distance;
};

// Worst-error-first post-continuation refinement. Point-image edges and their events are untouched.
// Existing nodes/segments are retained; only indices and event arclengths are remapped.
int RefinePoseCurve(PoseCurve* curve, const CurveRefinementCallbacks& callbacks,
                    const CurveRefinementParams& params = {});

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_CURVE_REFINEMENT_HPP_
