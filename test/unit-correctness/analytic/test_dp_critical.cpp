#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "analytic/dp_critical.hpp"
#include "analytic/jet2.hpp"
#include "analytic/path_intrinsic.hpp"
#include "include/lumice_analyze.h"

namespace {
namespace a = lumice::analytic;
constexpr double kPi = 3.14159265358979323846;
constexpr double kN = 1.31;

a::CrystalShape Prism() {
  a::CrystalShape shape;
  shape.kind = a::CrystalShapeKind::kPrism;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  return shape;
}

// Differentiate a normalized quadratic with Jet2. Its independent closed-form
// anchor at coordinate k is Hess_S2 eigenvalues 2(q_i-q_k), i != k.
a::FieldJet QuadraticJet(const double u[3], const double q[3]) {
  using J = a::Jet2<3>;
  const J x[3]{ J::Variable(u[0], 0), J::Variable(u[1], 1), J::Variable(u[2], 2) };
  const J norm2 = x[0] * x[0] + x[1] * x[1] + x[2] * x[2];
  const J f = (q[0] * x[0] * x[0] + q[1] * x[1] * x[1] + q[2] * x[2] * x[2]) / norm2;
  a::FieldJet jet;
  jet.value = f.a;
  a::TangentBasis(u, jet.tangent_basis);
  double radial = 0;
  for (int i = 0; i < 3; ++i) {
    radial += u[i] * f.v[i];
  }
  for (int i = 0; i < 3; ++i) {
    jet.tangent_gradient[i] = f.v[i] - radial * u[i];
  }
  for (int i = 0; i < 2; ++i) {
    for (int j = 0; j < 2; ++j) {
      for (int k = 0; k < 3; ++k) {
        for (int l = 0; l < 3; ++l) {
          jet.hessian[i][j] += jet.tangent_basis[i][k] * (f.h[k][l] - (k == l ? radial : 0)) * jet.tangent_basis[j][l];
        }
      }
    }
  }
  return jet;
}

a::DpCriticalPoint Classify(const double u[3], const a::FieldJet& jet) {
  return a::ClassifyDpCriticalJet(u, jet, 1e-10, 1e-8);
}

TEST(DpCritical, ExactJetInertiaAndMetricAreCoordinateIndependent) {
  const double q[3]{ -1, 0, 2 };
  const double positions[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
  const a::DpCriticalKind kinds[3]{ a::DpCriticalKind::kMinimum, a::DpCriticalKind::kSaddle,
                                    a::DpCriticalKind::kMaximum };
  const double eigenvalues[3][2]{ { 2, 6 }, { -2, 4 }, { -6, -4 } };
  for (int k = 0; k < 3; ++k) {
    const auto jet = QuadraticJet(positions[k], q);
    const auto point = Classify(positions[k], jet);
    EXPECT_EQ(point.kind, kinds[k]);
    EXPECT_EQ(point.singularity,
              k == 1 ? a::DpCriticalSingularity::kLogDivergence : a::DpCriticalSingularity::kFiniteJump);
    EXPECT_NEAR(point.eigenvalues[0], eigenvalues[k][0], 1e-13);
    EXPECT_NEAR(point.eigenvalues[1], eigenvalues[k][1], 1e-13);
    // Nonorthogonal chart: B'=C B, H'=C H C^T. Ordinary eigenvalues
    // would change; generalized eigenvalues against G'=C C^T must not.
    const double c[2][2]{ { 3, 1 }, { 0, 0.2 } };
    auto chart = jet;
    for (int i = 0; i < 2; ++i) {
      for (int j = 0; j < 3; ++j) {
        chart.tangent_basis[i][j] = c[i][0] * jet.tangent_basis[0][j] + c[i][1] * jet.tangent_basis[1][j];
      }
      for (int j = 0; j < 2; ++j) {
        chart.hessian[i][j] = 0;
        for (int l = 0; l < 2; ++l) {
          for (int m = 0; m < 2; ++m) {
            chart.hessian[i][j] += c[i][l] * jet.hessian[l][m] * c[j][m];
          }
        }
      }
    }
    const auto transformed = Classify(positions[k], chart);
    EXPECT_EQ(transformed.kind, point.kind);
    EXPECT_NEAR(transformed.eigenvalues[0], eigenvalues[k][0], 2e-12);
    EXPECT_NEAR(transformed.eigenvalues[1], eigenvalues[k][1], 2e-12);
  }
  // A Householder reflection's Rayleigh quotient is -1 at its normal (minimum)
  // and +1 on the equator (a degenerate maximum circle), not a Morse maximum.
  const double mirror[3]{ 1, 1, -1 };
  const double normal[3]{ 0, 0, 1 }, equator[3]{ 1, 0, 0 };
  EXPECT_EQ(Classify(normal, QuadraticJet(normal, mirror)).kind, a::DpCriticalKind::kMinimum);
  const auto degenerate = Classify(equator, QuadraticJet(equator, mirror));
  EXPECT_EQ(degenerate.kind, a::DpCriticalKind::kDegenerate);
  EXPECT_EQ(degenerate.singularity, a::DpCriticalSingularity::kUnavailable);
  auto singular_metric = QuadraticJet(normal, mirror);
  std::copy_n(singular_metric.tangent_basis[0], 3, singular_metric.tangent_basis[1]);
  EXPECT_EQ(Classify(normal, singular_metric).kind, a::DpCriticalKind::kUnavailable);
  // The inertia predicate is scale-relative, including tiny Hessians.
  auto tiny = QuadraticJet(normal, mirror);
  for (auto& row : tiny.hessian) {
    for (double& value : row) {
      value *= 1e-180;
    }
  }
  EXPECT_EQ(Classify(normal, tiny).kind, a::DpCriticalKind::kMinimum);
}

TEST(DpCritical, WedgeSearchFindsIndependentlyDerivedMinimumAndSphereHessian) {
  const a::PathIntrinsic path(Prism(), { 3, 5 }, kN);
  auto options = a::DpCriticalOptions{};
  options.seed_count = 64;
  const auto result = a::FindDpCriticalPoints(path.field(), options);
  EXPECT_EQ(result.status, a::DpCriticalStatus::kFinished);
  EXPECT_FALSE(result.coverage_certified);
  ASSERT_EQ(result.points.size(), 1u);
  const auto& p = result.points[0];
  EXPECT_EQ(p.kind, a::DpCriticalKind::kMinimum);
  EXPECT_EQ(p.singularity, a::DpCriticalSingularity::kFiniteJump);
  const double half_wedge = kPi / 6;
  const double sin_half = std::sin(half_wedge), cos_half = std::cos(half_wedge);
  const double cos_incidence = std::sqrt(1 - kN * kN * sin_half * sin_half);
  const double deviation = 2 * std::asin(kN * sin_half) - 2 * half_wedge;
  // Principal direction: differentiate i(r)+i(A-r)-A, then dr/di.
  const double principal = 2 * sin_half * (kN * kN - 1) / (kN * cos_half * cos_half * cos_incidence);
  // Transverse: n_eff^2=(n^2-z^2)/(1-z^2), cos D=z^2+(1-z^2)cos D_horizontal.
  const double transverse = 2 * sin_half * (kN * kN - 1) / (kN * cos_incidence) - 2 * std::tan(deviation / 2);
  EXPECT_NEAR(p.value, deviation, 2e-12);
  EXPECT_NEAR(p.eigenvalues[0], transverse, 2e-9);
  EXPECT_NEAR(p.eigenvalues[1], principal, 2e-9);
  EXPECT_NEAR(p.u[2], 0, 2e-9);
  EXPECT_LT(p.gradient_norm, 1e-9);
  EXPECT_GT(result.converged_seeds, 0);

  a::StopToken token;
  int polls = 0;
  const auto stopped = a::FindDpCriticalPoints(path.field(), options, &token, [&] { return ++polls == 12; });
  EXPECT_EQ(stopped.status, a::DpCriticalStatus::kStopped);
  EXPECT_GT(stopped.evaluations, 0);
  EXPECT_TRUE(token.CancelRequested());
  EXPECT_EQ(token.PollCount(a::kPollDpCritical), polls);
  options.maximum_evaluations = 1;
  const auto exhausted = a::FindDpCriticalPoints(path.field(), options);
  EXPECT_EQ(exhausted.status, a::DpCriticalStatus::kEvaluationLimit);
  EXPECT_EQ(exhausted.evaluations, 1);
}

TEST(DpCritical, ConstantSlabAndNonsmoothReflectionDoNotInventMorseSingularities) {
  const a::PathIntrinsic slab(Prism(), { 3, 6 }, kN);
  const auto constant = a::FindDpCriticalPoints(slab.field());
  EXPECT_TRUE(constant.constant_field);
  EXPECT_TRUE(constant.coverage_certified);
  EXPECT_DOUBLE_EQ(constant.constant_value, 0);
  EXPECT_TRUE(constant.points.empty());
  const a::PathIntrinsic mirror(Prism(), { 1 }, kN);
  auto options = a::DpCriticalOptions{};
  options.seed_count = 16;
  options.maximum_evaluations = 2000;
  const auto result = a::FindDpCriticalPoints(mirror.field(), options);
  // D=2 asin(u.n), u.n>0: infimum 0 is on the boundary, maximum pi
  // is a cusp at u=n; neither is an interior twice-differentiable Morse point.
  EXPECT_TRUE(result.points.empty());
  EXPECT_FALSE(result.coverage_certified);
  EXPECT_GT(result.nonfinite_jets, 0);
  const auto* n = mirror.field().EntryNormal();
  EXPECT_NEAR(mirror.EvaluateU(n).d_value, kPi, 1e-14);
  auto invalid = options;
  invalid.hessian_relative_tolerance = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(a::ValidateDpCriticalOptions(invalid));
  EXPECT_THROW(a::FindDpCriticalPoints(mirror.field(), invalid), std::invalid_argument);
}

TEST(DpCriticalCapi, SnapshotBorrowNegativePathsAndRealCooperativeStop) {
  LUMICE_AnalyzeCrystal crystal{};
  crystal.height = 1;
  std::fill_n(crystal.face_distance, 6, 1.0);
  const int faces[2]{ 3, 5 };
  LUMICE_AnalyzePath* path = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces, 2, kN, &path), LUMICE_OK);
  LUMICE_AnalyzeCriticalOptions options{};
  EXPECT_EQ(LUMICE_AnalyzeCriticalDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  ASSERT_EQ(LUMICE_AnalyzeCriticalDefaults(&options), LUMICE_OK);
  options.seed_count = 32;
  LUMICE_AnalyzeResult* result = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCriticalPoints(path, &options, &result), LUMICE_OK);
  auto* saved = result;
  EXPECT_EQ(LUMICE_AnalyzePathCriticalPoints(path, &options, &result), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(result, saved);
  LUMICE_AnalyzeCriticalPoints view{};
  ASSERT_EQ(LUMICE_AnalyzeGetCriticalPoints(result, &view), LUMICE_OK);
  ASSERT_EQ(view.point_count, 1);
  const auto* borrow = view.points;
  const double value = borrow[0].value;
  LUMICE_AnalyzeResult* wrong = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathKinks(path, &wrong), LUMICE_OK);
  EXPECT_EQ(LUMICE_AnalyzeGetCriticalPoints(wrong, &view), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(view.points, nullptr);
  EXPECT_EQ(view.point_count, 0);
  LUMICE_AnalyzeResultDestroy(&wrong);
  EXPECT_EQ(LUMICE_AnalyzeGetCriticalPoints(nullptr, &view), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeGetCriticalPoints(result, nullptr), LUMICE_ERR_NULL_ARG);
  LUMICE_AnalyzeResult* stopped = nullptr;
  int polls = 0;
  options.should_stop = [](void* context) -> int { return ++*static_cast<int*>(context) >= 12; };
  options.stop_context = &polls;
  ASSERT_EQ(LUMICE_AnalyzePathCriticalPoints(path, &options, &stopped), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetCriticalPoints(stopped, &view), LUMICE_OK);
  EXPECT_EQ(view.status, 1);
  EXPECT_GT(view.evaluations, 0);
  EXPECT_EQ(polls, 12);
  LUMICE_AnalyzeResultDestroy(&stopped);
  polls = 12;
  ASSERT_EQ(LUMICE_AnalyzePathCriticalPoints(path, &options, &stopped), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetCriticalPoints(stopped, &view), LUMICE_OK);
  EXPECT_EQ(view.status, 1);
  EXPECT_EQ(view.evaluations, 0);
  LUMICE_AnalyzeResultDestroy(&stopped);
  options.seed_count = 0;
  EXPECT_EQ(LUMICE_AnalyzePathCriticalPoints(path, &options, &stopped), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(stopped, nullptr);
  EXPECT_EQ(LUMICE_AnalyzePathCriticalPoints(nullptr, nullptr, &stopped), LUMICE_ERR_NULL_ARG);
  LUMICE_AnalyzePathDestroy(&path);
  // The first result's borrow survives all subsequent queries and input destruction.
  EXPECT_DOUBLE_EQ(borrow[0].value, value);
  LUMICE_AnalyzeResultDestroy(&result);
  EXPECT_EQ(result, nullptr);
  LUMICE_AnalyzeResultDestroy(&result);
  // No borrow use after its owning result is destroyed: that boundary is documented UB.
}
}  // namespace
