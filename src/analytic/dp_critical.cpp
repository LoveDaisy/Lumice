#include "analytic/dp_critical.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace lumice::analytic {
namespace {
constexpr double kEps = std::numeric_limits<double>::epsilon();
constexpr double kPi = 3.14159265358979323846;

double Dot(const double* x, const double* y) {
  return x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
}

// Cholesky whitening of G=B B^T. The determinant test is normalized by the
// metric's own largest entry: no chart-scale-dependent determinant threshold.
bool Whiten(const FieldJet& jet, double h[2][2], double g[2]) {
  const auto& b = jet.tangent_basis;
  const double g00 = Dot(b[0], b[0]);
  const double g01 = Dot(b[0], b[1]);
  const double g11 = Dot(b[1], b[1]);
  const double scale = std::max(g00, g11);
  if (!(scale > 0) || !std::isfinite(scale)) {
    return false;
  }
  const double a = g00 / scale, c = g01 / scale, d = g11 / scale;
  if (!(a > 64 * kEps) || !(a * d - c * c > 64 * kEps)) {
    return false;
  }
  const double l00 = std::sqrt(g00), l10 = g01 / l00;
  const double l11 = std::sqrt(g11 - l10 * l10);
  const double w[2][2]{ { 1 / l00, 0 }, { -l10 / (l00 * l11), 1 / l11 } };
  const double covector[2]{ Dot(b[0], jet.tangent_gradient), Dot(b[1], jet.tangent_gradient) };
  for (int i = 0; i < 2; ++i) {
    g[i] = w[i][0] * covector[0] + w[i][1] * covector[1];
    for (int j = 0; j < 2; ++j) {
      h[i][j] = 0;
      for (int k = 0; k < 2; ++k) {
        for (int l = 0; l < 2; ++l) {
          h[i][j] += w[i][k] * jet.hessian[k][l] * w[j][l];
        }
      }
      if (!std::isfinite(h[i][j])) {
        return false;
      }
    }
    if (!std::isfinite(g[i])) {
      return false;
    }
  }
  return std::isfinite(jet.value);
}

std::array<double, 2> Eigenvalues(const double h[2][2]) {
  const double mid = 0.5 * h[0][0] + 0.5 * h[1][1];
  const double radius = std::hypot(0.5 * h[0][0] - 0.5 * h[1][1], 0.5 * h[0][1] + 0.5 * h[1][0]);
  return { mid - radius, mid + radius };
}

double HessianScale(const std::array<double, 2>& eig) {
  return std::max(std::abs(eig[0]), std::abs(eig[1]));
}

double GradientNorm(const FieldJet& jet) {
  return std::hypot(std::hypot(jet.tangent_gradient[0], jet.tangent_gradient[1]), jet.tangent_gradient[2]);
}

bool Interior(const FieldJet& jet) {
  double margins[kMaxFaceCount + 2];
  const int count = ValidityMargins(jet.margins, jet.margin_count, margins);
  // LocateByValidityMargins's domain boundary budget also excludes boundary roots
  // approached from the positive side. Those belong to the existing boundary walker.
  return count > 0 && LocateByValidityMargins(margins, count) == DomainLocation::kInterior;
}

double RelativeThreshold(const DeviationField& field, const FieldJet& jet, double requested) {
  // Differentiate evaluates sqrt(discriminant) and atan2(norm(cross),dot).
  // Their near-boundary conditioning must enter the relative eigenvalue budget.
  double conditioning = 1 / std::max(std::abs(std::sin(jet.value)), kEps);
  for (int i = 1; i < jet.margin_count; i += 2) {
    if (i == 1 || i == jet.margin_count - 1) {
      conditioning = std::max(conditioning, 1 / std::max(std::abs(jet.margins[i]), kEps));
    }
  }
  return std::max(requested, 64 * kEps * field.SlotCount() * conditioning);
}

class Search {
 public:
  Search(const DeviationField& field, const DpCriticalOptions& options, StopToken* token,
         const std::function<bool()>& stop)
      : field_(field), options_(options), token_(token ? token : &local_token_), stop_(stop) {}

  bool Stopped() {
    token_->NotePoll(kPollDpCritical);
    if (stop_ && stop_()) {
      token_->RequestCancel();
    }
    if (token_->CancelRequested()) {
      result.status = DpCriticalStatus::kStopped;
      return true;
    }
    return false;
  }

  bool Evaluate(const double u[3], FieldJet* jet) {
    if (Stopped()) {
      return false;
    }
    if (result.evaluations >= options_.maximum_evaluations) {
      result.status = DpCriticalStatus::kEvaluationLimit;
      return false;
    }
    ++result.evaluations;
    *jet = field_.Differentiate(u);
    if (!Interior(*jet)) {
      return false;
    }
    double h[2][2], g[2];
    if (!Whiten(*jet, h, g)) {
      ++result.nonfinite_jets;
      return false;
    }
    return true;
  }

  void Refine(std::array<double, 3> u) {
    FieldJet jet;
    if (!Evaluate(u.data(), &jet)) {
      if (result.status != DpCriticalStatus::kFinished) {
        return;
      }
      if (!Interior(jet)) {
        ++result.exterior_seeds;
      } else {
        ++result.failed_seeds;
      }
      return;
    }
    for (int iteration = 0; iteration < options_.maximum_iterations; ++iteration) {
      const auto point = ClassifyDpCriticalJet(u.data(), jet, options_.gradient_relative_tolerance,
                                               RelativeThreshold(field_, jet, options_.hessian_relative_tolerance));
      if (point.kind != DpCriticalKind::kUnavailable) {
        ++result.converged_seeds;
        // Do not merge nearby roots of different inertia, or a degenerate root with
        // a resolved one. Multistart deduplication is geometric, not a coverage proof.
        for (const auto& old : result.points) {
          const double distance = std::hypot(std::hypot(old.u[0] - u[0], old.u[1] - u[1]), old.u[2] - u[2]);
          if (old.kind == point.kind && distance <= options_.dedup_distance) {
            return;
          }
        }
        result.points.push_back(point);
        return;
      }
      const double merit = GradientNorm(jet);
      const double a = jet.hessian[0][0], b = 0.5 * (jet.hessian[0][1] + jet.hessian[1][0]);
      const double d = jet.hessian[1][1];
      const double angle = 0.5 * std::atan2(2 * b, a - d);
      const double c = std::cos(angle), s = std::sin(angle);
      const double eig[2]{ c * c * a + 2 * c * s * b + s * s * d, s * s * a - 2 * c * s * b + c * c * d };
      const double g[2]{ Dot(jet.tangent_basis[0], jet.tangent_gradient),
                         Dot(jet.tangent_basis[1], jet.tangent_gradient) };
      const double spectral = std::max(std::abs(eig[0]), std::abs(eig[1]));
      if (!(spectral > 0)) {
        break;
      }
      // Regularized inverse of the symmetric Hessian, retaining both signs so that
      // maxima and saddles are roots too. H/(H^2+mu^2) minimizes the linearized
      // gradient residual with a metric-isotropic Tikhonov penalty, not |raw J|.
      const double mu = options_.hessian_relative_tolerance;
      double inverse[2];
      for (int i = 0; i < 2; ++i) {
        const double normalized = eig[i] / spectral;
        inverse[i] = normalized / (normalized * normalized + mu * mu) / spectral;
      }
      const double principal[2]{ -(c * g[0] + s * g[1]) * inverse[0], -(-s * g[0] + c * g[1]) * inverse[1] };
      double step[2]{ c * principal[0] - s * principal[1], s * principal[0] + c * principal[1] };
      const double length = std::hypot(step[0], step[1]);
      if (!(length > 0) || !std::isfinite(length)) {
        break;
      }
      if (length > options_.maximum_step) {
        step[0] *= options_.maximum_step / length;
        step[1] *= options_.maximum_step / length;
      }
      bool accepted = false;
      for (int backtrack = 0; backtrack < 20; ++backtrack) {
        std::array<double, 3> candidate;
        for (int i = 0; i < 3; ++i) {
          candidate[i] = u[i] + step[0] * jet.tangent_basis[0][i] + step[1] * jet.tangent_basis[1][i];
        }
        const double norm = std::sqrt(Dot(candidate.data(), candidate.data()));
        for (double& value : candidate) {
          value /= norm;
        }
        FieldJet trial;
        if (Evaluate(candidate.data(), &trial) && GradientNorm(trial) < merit) {
          u = candidate;
          jet = trial;
          accepted = true;
          break;
        }
        if (result.status != DpCriticalStatus::kFinished) {
          return;
        }
        step[0] *= 0.5;
        step[1] *= 0.5;
      }
      if (!accepted) {
        break;
      }
    }
    ++result.failed_seeds;
  }

  DpCriticalResult result;

 private:
  const DeviationField& field_;
  const DpCriticalOptions& options_;
  StopToken local_token_;
  StopToken* token_;
  const std::function<bool()>& stop_;
};
}  // namespace

bool ValidateDpCriticalOptions(const DpCriticalOptions& o) {
  return o.seed_count > 0 && o.seed_count <= 1000000 && o.maximum_iterations > 0 && o.maximum_iterations <= 10000 &&
         o.maximum_evaluations > 0 && std::isfinite(o.gradient_relative_tolerance) &&
         o.gradient_relative_tolerance >= 64 * kEps && o.gradient_relative_tolerance < 1 &&
         std::isfinite(o.hessian_relative_tolerance) && o.hessian_relative_tolerance >= 64 * kEps &&
         o.hessian_relative_tolerance < 1 && std::isfinite(o.maximum_step) && o.maximum_step > 0 &&
         o.maximum_step <= 1 && std::isfinite(o.dedup_distance) && o.dedup_distance > 0 && o.dedup_distance < 1;
}

DpCriticalPoint ClassifyDpCriticalJet(const double u[3], const FieldJet& jet, double gradient_relative_tolerance,
                                      double hessian_relative_tolerance) {
  DpCriticalPoint out;
  std::copy_n(u, 3, out.u.begin());
  out.value = jet.value;
  out.relative_threshold = std::max(hessian_relative_tolerance, 64 * kEps);
  double h[2][2], g[2];
  if (!Whiten(jet, h, g)) {
    return out;
  }
  out.eigenvalues = Eigenvalues(h);
  out.gradient_norm = std::hypot(g[0], g[1]);
  const double spectral = HessianScale(out.eigenvalues);
  // D is a bounded radian angle; scale its gradient by that value, NOT by
  // curvature, which diverges at angle cusps and can fake stationarity there.
  const double scale = 1 + std::abs(jet.value);
  if (!(out.gradient_norm <= gradient_relative_tolerance * scale)) {
    return out;
  }
  if (!(spectral > 0) ||
      std::min(std::abs(out.eigenvalues[0]), std::abs(out.eigenvalues[1])) <= out.relative_threshold * spectral) {
    out.kind = DpCriticalKind::kDegenerate;
    return out;
  }
  out.kind = out.eigenvalues[0] > 0 ? DpCriticalKind::kMinimum :
             out.eigenvalues[1] < 0 ? DpCriticalKind::kMaximum :
                                      DpCriticalKind::kSaddle;
  out.singularity =
      out.kind == DpCriticalKind::kSaddle ? DpCriticalSingularity::kLogDivergence : DpCriticalSingularity::kFiniteJump;
  return out;
}

DpCriticalResult FindDpCriticalPoints(const DeviationField& field, const DpCriticalOptions& options, StopToken* token,
                                      const std::function<bool()>& stop) {
  if (!ValidateDpCriticalOptions(options)) {
    throw std::invalid_argument("invalid D_P critical-point options");
  }
  Search search(field, options, token, stop);
  auto& out = search.result;
  out.seeds_planned = options.seed_count + 1;
  if (search.Stopped()) {
    return out;
  }
  // With no internal reflection FoldMatrixOf initializes M=I and performs no
  // products. This is an algebraic identity, not a near-I floating-point guess.
  // General nearly-constant folds remain uncertified multistart searches.
  if (field.fold().degenerate && field.SlotCount() == 2) {
    out.constant_field = true;
    out.constant_value = 0;
    out.coverage_certified = true;
    return out;
  }
  // The entry normal explicitly probes the mirror's normal-incidence angle cusp.
  // All other seeds form an equal-area Fibonacci sphere, not an Euler-angle grid.
  for (int i = 0; i < out.seeds_planned; ++i) {
    if (search.Stopped()) {
      break;
    }
    std::array<double, 3> u;
    if (i == 0) {
      std::copy_n(field.EntryNormal(), 3, u.begin());
    } else {
      const double z = 1 - 2 * (i - 0.5) / options.seed_count;
      const double radius = std::sqrt(std::max(0.0, 1 - z * z));
      const double angle = i * kPi * (3 - std::sqrt(5.0));
      u = { radius * std::cos(angle), radius * std::sin(angle), z };
    }
    ++out.seeds_attempted;
    search.Refine(u);
    if (out.status != DpCriticalStatus::kFinished) {
      break;
    }
  }
  return out;
}

}  // namespace lumice::analytic
