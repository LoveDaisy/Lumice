#ifndef LUMICE_ANALYTIC_CORRIDOR_BOUNDARY_HPP_
#define LUMICE_ANALYTIC_CORRIDOR_BOUNDARY_HPP_

#include <limits>
#include <vector>

#include "analytic/pose_curve.hpp"

namespace lumice::analytic {

struct DiscoveryStop;

namespace boundary_detail {
// Walk output is refined only while running. A false return forbids treating
// the partial prefix as a completed loop (even when it contains one point).
template <class Samples, class Running, class Refine, class Failed>
bool RefineWalk(const Samples& raw, Samples& fine, Running running, Refine refine, Failed failed) {
  fine.push_back(raw.front());
  for (size_t i = 1; i < raw.size(); ++i) {
    if (!running()) {
      return false;
    }
    if (!refine(raw[i - 1], raw[i])) {
      if (!running()) {
        return false;
      }
      failed();
      fine.clear();
      fine.push_back(raw[i]);
    }
  }
  return running();
}
}  // namespace boundary_detail


// Internal Q^2 contours, deliberately NOT PoseCurveKind additions: these are neither
// caustics nor inputs to existing Profile/C enum dispatch. No representative ray is
// implied at a wall (Evaluate's positive-area gate is intentionally not used).
enum class BoundaryKind { kCorridorWall, kInternalTir, kEntryGrazing, kExitGrazing };
enum class BoundaryEnd { kClosed, kDomain, kOptical, kCorridor, kUnresolved, kBudget, kCancelled, kDeadline };
enum class BoundaryStatus { kSampled, kInvalidInput, kBudget, kCancelled, kDeadline };

struct BoundaryNode {
  PoseCurveNode geometry;
  // q uses FreeAxes order, in radians, canonical on the specified periodic chart.
  // Arclength is accumulated shortest-chart angular chord length, not sky length.
  double q[2]{};
  double residual = 0;  // crystal length for walls, dimensionless for TIR
  double corridor_margin = 0;
  // Unit normal in the Euclidean metric dq1^2+dq2^2 toward g>0 (wall),
  // or d_k>0 (TIR). TIR means total reflection, NOT the brighter side.
  // At corners this is a selected subgradient, not a unique two-sided normal.
  double positive_q[2]{};
  // regular means both local scalar sides were resolved at +/-side_probe_rad.
  // Corners or endpoint probes that meet another gate may leave it false.
  bool regular = false;
  double side_probe_rad = 0;
  double side_values[2] = { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN() };
  // dF(positive_q), unnormalized. It need not be perpendicular to the image
  // tangent. No sky normal is fabricated at a singular projection.
  double positive_sky[3]{};
  double sky_tangent[3]{};  // dF(unit parameter tangent), unnormalized
  double sky_jacobian = std::numeric_limits<double>::quiet_NaN();
};

struct BoundaryArc {
  BoundaryKind kind = BoundaryKind::kCorridorWall;
  int step = -1;    // literal sequence index, entry=0; walls have no step
  int face = -1;    // physical face number, repeated faces retain distinct steps
  int branch = -1;  // result-local identity in Q, never deduplicated in u or sky
  std::vector<BoundaryNode> nodes;
  BoundaryEnd ends[2] = { BoundaryEnd::kUnresolved, BoundaryEnd::kUnresolved };
};

struct BoundaryCoverage {
  int grid_n = 0;
  int evaluations = 0;
  int corridor_evaluations = 0;
  int unresolved_cells = 0;
  int degenerate_cells = 0;
  int failed_projections = 0;
  // A sampled triangulation can miss subcell loops, tangencies and paired gate
  // crossings. These counters are evidence, NEVER a global coverage certificate.
  bool globally_complete = false;
};

struct BoundaryOptions {
  int grid_n = 144;               // samples per free axis (periodic axes have grid_n cells)
  int max_evaluations = 1000000;  // includes grid, corrections and clipping
  // Angular contour sampling and Newton correction tolerances, in radians.
  double max_step = 0.5 * math::kDegreeToRadD;
  double q_tolerance = 1e-9;
  int max_refinement = 18;
  const DiscoveryStop* stop = nullptr;
};

struct BoundaryTrace {
  BoundaryStatus status = BoundaryStatus::kInvalidInput;
  std::vector<BoundaryArc> arcs;
  BoundaryCoverage coverage;
};

// Tables/slots have the same borrowed lifetime and resolved-slot contract as
// DeviationField; n>1, normalized sun, valid two-free-axis manifold required.
// Shared finite-grid geometry, correction, optical clipping and corridor clipping
// for walls and every internal TIR step. Optical gates never become wall arcs.
// Failure/ambiguous cells terminate connectivity instead of guessing topology.
BoundaryTrace TraceCorridorBoundaries(const FaceNormalTable& normals, const FacePolygonTable& polygons,
                                      const int* slots, int slot_count, double refractive_index, const double sun[3],
                                      const PoseManifold& manifold, const BoundaryOptions& options = {});

// Optical closure only, with partial reflections allowed and no finite-face gate.
// Nodes carry limiting sky positions, not regular two-sided derivatives or flux.
BoundaryTrace TraceGrazingBoundaries(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots,
                                     int slot_count, double refractive_index, const double sun[3],
                                     const PoseManifold& manifold, const BoundaryOptions& options = {});

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_CORRIDOR_BOUNDARY_HPP_
