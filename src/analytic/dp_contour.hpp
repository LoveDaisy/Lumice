#ifndef LUMICE_ANALYTIC_DP_CONTOUR_HPP_
#define LUMICE_ANALYTIC_DP_CONTOUR_HPP_

// Analytic quadrature rules, orbit streams and curve mappings. Curves carry their own parameter
// weights, geometry and separate area/transmission factors. The producer tests compare these
// values directly against analytic examples and independently assembled path/corridor reads.
// These are standalone internal value types, not an external measure-layer compatibility promise.
// No cross-layer adapter or docking-test drift guard is provided.
// Dependency direction: dp_contour -> dp_boundary / dp_weight_kink / dp_focus /
// dp_field / entry_measure / path_evaluation.

#include <string>
#include <vector>

#include "analytic/dp_boundary.hpp"
#include "analytic/dp_field.hpp"
#include "analytic/dp_focus.hpp"
#include "analytic/dp_weight_kink.hpp"
#include "analytic/entry_measure.hpp"
#include "analytic/path_evaluation.hpp"
#include "analytic/pose_density.hpp"
#include "analytic/support_types.hpp"

namespace lumice::analytic {

// ---- declared quadrature rules ---------------------------------------------------------------------------

// The three rules. The declared order is for a SMOOTH integrand on each smooth piece; 0 means
// spectral (the periodic rule on a smooth periodic integrand).
enum class CurveRule {
  // Closed curve: the trapezoid over the parameter circle (wrap-around). On a uniform grid —
  // the orbit producer's midpoint grid — every weight is 2 pi / N, and the rule is the periodic
  // midpoint rule: exact for trigonometric polynomials of degree < N, geometric error decay for
  // every smooth periodic integrand. A kink (C^0 only) caps it at O(h^2).
  kPeriodicMidpoint,
  // Open curve: the trapezoid over the parameter interval. O(h^2), Euler-Maclaurin constants.
  kChordTrapezoid,
  // Kink marks cut the parameter domain at the marked points; each segment is integrated by the
  // open rule, restoring the declared order within segments (the kink cell's first-order
  // contamination is removed; the seam terms remain, with their Euler-Maclaurin constants).
  kKinkSegmented,
};
const char* CurveRuleName(CurveRule rule);
int DeclaredCurveRuleOrder(CurveRule rule);

// Per-point PARAMETER weights w_i with sum_i w_i f(theta_i) ~= integral f dtheta.
//   `params`: the parameter values, strictly ascending (kKinkSegmented also allows them
//   piecewise-ascending per segment? no — strictly ascending overall; a kink may sit ON a point,
//   which then bounds two segments and carries the sum of its two half-weights).
//   `closed`: the params cover one full 2 pi-period circle and the weight of the seam interval
//   [theta_{N-1}, theta_0 + 2 pi] wraps onto its endpoints (the only closed parameterization v1
//   produces: spin orbits and latitude circles — a non-2pi period would extend this signature).
//   The coverage is a precondition, not a check: a params list whose total span falls short of
//   2 pi passes silently and the weights sum to that shorter span.
//   `kink`: per-point marks; read only under kKinkSegmented (ignored, not validated, otherwise —
//   the rule choice itself is the caller's structural statement).
// A kink rule on a closed curve cuts at every marked point; the segments between consecutive
// kinks are integrated by the open rule, so a closed kink rule needs at least one mark (the cut
// makes the circle a list of open arcs). An empty `params` returns empty weights.
std::vector<double> SampleCurveWeights(CurveRule rule, const std::vector<double>& params, bool closed,
                                       const std::vector<char>& kink);

// The chord-measure line integral over a polyline on the sphere:
//   I = sum_i (f_i + f_{i+1}) / 2 * |u_{i+1} - u_i|   (closed curves wrap; `u` is 3N packed).
// The rule integrates this polyline, not a reconstruction of an underlying smooth curve.
// `f` is N values; sizes must match. NaN-free for finite inputs.
double ChordLineIntegral(const std::vector<double>& u, const std::vector<double>& f, bool closed);

// The declared error tier: |I_N - I_2N|. The naming of the convention is the product — the
// consumer integrates twice and reports the difference as the error band.
double RefinementErrorEstimate(double integral_n, double integral_2n);

// Stream classifications are declared in analytic/support_types.hpp.

// ---- the orbit fiber-stream producer (M1 feedstock) ------------------------------------------------------

// Orbit points carry separate area/transmission factors and body/world-frame directions.

// One member's spin integral feedstock: a periodic midpoint grid of grid points over the
// Rz(theta) R0 poses, R0 the identity when the family axis is +e3 (the plate family — the
// physical configs of the anchors) and otherwise the minimal rotation taking the axis to e3.
// Every pose: EvaluatePath (T, outgoing) + Corridor::Evaluate (A) + u = R^T s_hat. A and T
// depend on the pose through u alone (the reduction theorem), so the R0 choice moves no value;
// the world-frame outgoing is evaluated at the actual posed rotation.
// `sun_hat` points AT the sun; incident propagation is -sun_hat. The orbit is collapsed when
// s_x^2 + s_y^2 < 2e-12, the producer's squared pole-distance tolerance.
// Input domain: `grid` must be >= 1 (the sample count is cast to size_t — a non-positive value
// wraps and fails far from this signature; a non-positive grid is a caller bug, not a verdict).
OrbitFiberStream MakeOrbitFiberStream(const FaceNormalTable& normals, const FacePolygonTable& polygons,
                                      const int* slots, int slot_count, const PoseDensitySpec& spec,
                                      const double sun_hat[3], double refractive_index, int grid);

// ---- the restricted family curve (the canonical closed kind-1 curve) ------------------------------------

// The family's latitude circle: the
// circle of u about the family axis at the sun's polar angle, with D_P sampled along it at the
// base index (`d_p`, the exit-Snell closure routing of 660.3 — RoutedDeviation, the single
// authority) and re-sampled per wavelength (`critical_d_p` row k at `indices[k]`, the 660.4
// n-continuation convention: the index table is the caller's, full-precision literals in tests).
struct RestrictedFamilyCurve {
  bool closed = true;           // the latitude circle is a loop by construction
  std::vector<double> u;        // 3N
  std::vector<double> tangent;  // 3N, unit, the theta-derivative of the circle
  std::vector<double> d_p;      // N, routed D_P at the base index
  std::vector<double> wavelengths_nm;
  std::vector<double> indices;        // parallel to wavelengths_nm, the caller's per-wavelength n
  std::vector<double> critical_d_p;   // N * wavelengths_nm.size(), row-major (point i, index k)
  std::vector<double> support_param;  // N: theta, the orbit parameter of each point
  CurveExistence existence = CurveExistence::kComputed;
  // Points whose routed D_P was non-finite even under the closure routing (off the closure of
  // U_P): their d_p / critical_d_p entries are NaN, and this count makes them visible — the
  // circle is sampled where the field does not exist, which is data, not a silent zero.
  int routed_nonfinite = 0;
  std::string note;  // the degenerate/no-axis verdict, in the producer's own words
};

// `grid` points of one period, the same circle the orbit producer walks (built directly about
// the family axis; no poses are evaluated — the field is a function of u alone). A spec without
// a family axis or a pole sun returns the same verdicts as the orbit producer (empty / all
// degenerate is not applicable here — there is no orbit to restrict to), as an EMPTY curve with
// the reason in `note`.
// Input domain: `grid` must be >= 1 (same wrap hazard as the orbit producer). The wavelength
// tables `wavelengths_nm` / `indices` are PARALLEL arrays of `wavelength_count` entries — both
// must be non-null when the count is > 0; with count 0 both may be null and no chromatic rows
// are produced.
RestrictedFamilyCurve MakeRestrictedFamilyCurve(const FaceNormalTable& normals, const FacePolygonTable& polygons,
                                                const int* slots, int slot_count, const PoseDensitySpec& spec,
                                                const double sun_hat[3], double base_index,
                                                const double* wavelengths_nm, const double* indices,
                                                int wavelength_count, int grid);

// ---- kind-2 / kind-3 chain mapping -----------------------------------------------------------------------

// A mapped chain carries its geometry and source D_P values without recomputation.
struct ChainCurve {
  bool is_gate_boundary = false;  // kind-2 (from a boundary walk) vs kind-3 (kink arcs)
  CurveExistence existence = CurveExistence::kComputed;
  std::vector<double> u;      // 3N
  std::vector<double> param;  // N: cumulative chord arclength from point 0
  std::vector<char> kink;     // N: corners (kind-2) / arc starts (kind-3) marked 1
  std::vector<int> event;     // N: -1 everywhere (v1; see the mapping notes below)
  bool closed = false;
  std::vector<double> values;  // N: D_P passthrough, copied from the source objects
  std::string note;            // the walk message / kink bookkeeping, when there is one
};

// The mapping table (every decision in one place — a different verdict changes THIS, not the
// data): WalkStatus kOk -> kComputed; EVERY other value -> kWalkTruncated (a walk refusal is a
// truncation of the walk) with `message` carried in `note`. `param` is cumulative chord arclength — the
// parameter convention here; kind-2/3 curves have no source parameterization of their
// own, this is the declared one. `event` is -1 everywhere: these points carry no ray-chain
// event semantics.
// `closed` is the walk's own closure certificate (kOk closes the loop). The record's u and
// values are COPIED — same source, no recomputation; a status != kOk with a non-empty record
// cannot arise from WalkBoundary (its mechanical invariant), and the mapping trusts the status
// and ignores the record in that case.
ChainCurve ChainFromBoundaryPieces(const BoundaryWalkRecord& record, WalkStatus status,
                                   const std::string& message = "");

// The kind-3 mapping: the curve's arcs in order, concatenated (each arc's first point is marked
// kink=1 — the TIR onset — so a consumer can re-split the components), values copied from the
// arcs. `closed` is true iff every arc is closed (the 3-1-6 single-circle case; a curve with no
// arcs is an empty chain with the curve's own status and note). The arc completeness vocabulary
// (KinkCurve::Complete, coverage) rides in `note`: existence is the WALK's status, the arcs'
// uncertified completeness is 660.3's honesty rule and is not flattened into existence.
// `param` semantics under concatenation: cumulative chord arclength from point 0 over the WHOLE
// polyline, so the jump from one arc's end to the next arc's first point is counted as if it
// were a real chord — per-component differences are faithful, ACROSS components the absolute
// values are not comparable (each later arc's params carry the accumulated jumps before it). A
// consumer must re-split at the kink marks and read within-segment differences (the declared
// within-segment consumption).
ChainCurve ChainFromKinkArcs(const KinkCurve& curve);

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_DP_CONTOUR_HPP_
