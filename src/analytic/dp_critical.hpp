#ifndef LUMICE_ANALYTIC_DP_CRITICAL_HPP_
#define LUMICE_ANALYTIC_DP_CRITICAL_HPP_

#include <array>
#include <functional>
#include <vector>

#include "analytic/dp_field.hpp"
#include "analytic/stop.hpp"

namespace lumice::analytic {

enum class DpCriticalKind { kMinimum, kMaximum, kSaddle, kDegenerate, kUnavailable };
enum class DpCriticalSingularity { kUnavailable, kFiniteJump, kLogDivergence };
enum class DpCriticalStatus { kFinished, kStopped, kEvaluationLimit };

struct DpCriticalOptions {
  int seed_count = 256;
  int maximum_iterations = 40;
  int maximum_evaluations = 20000;
  double gradient_relative_tolerance = 1e-10;
  double hessian_relative_tolerance = 1e-8;
  double maximum_step = 0.25;    // tangent retraction length, radians to first order
  double dedup_distance = 1e-6;  // unit-sphere chord distance
};
bool ValidateDpCriticalOptions(const DpCriticalOptions& options);

struct DpCriticalPoint {
  std::array<double, 3> u{};
  double value = 0.0;
  std::array<double, 2> eigenvalues{};  // ascending, per orthonormal radian coordinates
  double gradient_norm = 0.0;
  double relative_threshold = 0.0;
  DpCriticalKind kind = DpCriticalKind::kUnavailable;
  DpCriticalSingularity singularity = DpCriticalSingularity::kUnavailable;
};

// At a stationary point H transforms by congruence and G=B B^T is the sphere metric.
// Solve H v=lambda G v, not an ordinary eigenproblem on a possibly stretched chart.
// FieldJet already includes the sphere's second-fundamental-form correction. Returns
// unavailable for nonfinite jets, an ill-conditioned metric, or a nonstationary jet.
// A finite jump / logarithmic singularity describes the LOCAL pushforward of smooth,
// nonzero area weight by D, not a claim about an arbitrary pose law or a vanishing weight.
DpCriticalPoint ClassifyDpCriticalJet(const double u[3], const FieldJet& jet, double gradient_relative_tolerance,
                                      double hessian_relative_tolerance);

struct DpCriticalResult {
  DpCriticalStatus status = DpCriticalStatus::kFinished;
  std::vector<DpCriticalPoint> points;
  int seeds_planned = 0;
  int seeds_attempted = 0;
  int converged_seeds = 0;
  int failed_seeds = 0;
  int exterior_seeds = 0;
  int nonfinite_jets = 0;
  int evaluations = 0;
  // Multistart is never a completeness certificate, even with no failed seeds.
  bool coverage_certified = false;
  // Only the no-reflection slab M=I certifies the whole degenerate critical set.
  // It has no isolated points and no nondegenerate singularity classification.
  bool constant_field = false;
  double constant_value = 0.0;
};

// No finite differences: every iteration reads the existing evaluated value/gradient/
// Riemannian Hessian. Stops/budgets retain previously found points. The callback is
// polled before evaluations; callers own its synchronization and lifetime during the call.
inline constexpr int kPollDpCritical = 7;
DpCriticalResult FindDpCriticalPoints(const DeviationField& field, const DpCriticalOptions& options = {},
                                      StopToken* token = nullptr, const std::function<bool()>& stop = {});

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_DP_CRITICAL_HPP_
