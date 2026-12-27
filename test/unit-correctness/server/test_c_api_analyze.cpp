#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <set>
#include <vector>

#include "analytic/curve_profile.hpp"
#include "analytic/path_intrinsic.hpp"
#include "analytic/pose_curve.hpp"
#include "include/lumice_analyze.h"
#include "include/lumice_api_version.h"
#include "presenter/analyze_viewmodel.hpp"

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kN = 1.31;
// Independent evaluations need a conditioning bound, unlike one snapshot's factor product.
// For this four-interface n=1.31 fixture, entry sqrt(d) >= sqrt(1-1/n^2), and
// the two internal reflections are norm-preserving. gamma_512 conservatively budgets
// the two short chains' transforms/dots/refraction/reflections, including alternate FMA.
// d=1-rr^2*(1-c^2) then has absolute uncertainty <=4*(1+rr^2)*gamma_512.
// Propagate that interval THROUGH sqrt(max(d,0)): it is O(sqrt(eps)) at criticality,
// not O(eps). Fresnel R is invariant under t -> 1/t, t=sqrt(d)/c, so use
// z=min(c,sqrt(d))/max(c,sqrt(d)) to avoid a fake 1/c singularity at entry grazing.
// |dR/dz| <=2*(rr+1/rr); ratio perturbation <=2*(dc+ds)/lower_max.
// The 4*gamma_512 smooth-arithmetic floor is >10x the observed 2.298e-14 CI delta.
// This is a TEST uncertainty bound, never an epsilon added to a physical coefficient.
double ColumnFactorRoundoff(const LUMICE_AnalyzeInterface& face, double rr) {
  constexpr double eps = std::numeric_limits<double>::epsilon();
  constexpr double cosine_error = 512 * eps / (1 - 512 * eps);
  const double disc_error = 4 * (1 + rr * rr) * cosine_error;
  const double root = std::sqrt(std::max(0.0, face.discriminant));
  const double root_error = std::sqrt(std::max(0.0, face.discriminant + disc_error)) -
                            std::sqrt(std::max(0.0, face.discriminant - disc_error));
  const double lower_max = std::max(face.incidence, root) - cosine_error - root_error;
  EXPECT_GT(lower_max, 0);  // c and sqrt(d) cannot both vanish for this fixture's rr != 1.
  const double ratio_error = 2 * (cosine_error + root_error) / lower_max;
  return 4 * cosine_error + 2 * (rr + 1 / rr) * ratio_error;
}

// These are ABI tests, not a second sweep of the numerical solver's corpus. Fixed inputs
// and closed-form anchors below come from DPField.MinimumDeviationOfTheDirectPathMatchesTheClosedForm,
// CurveProfile.GoalOneColumnApexCliffAndLowitzBranchAnchors and SkyBlurField's pole identities.
LUMICE_AnalyzeCrystal Prism() {
  LUMICE_AnalyzeCrystal c{};
  c.height = 1;
  std::fill_n(c.face_distance, 6, 1.0);
  return c;
}
template <class T, void (*Release)(T**)>
struct Releaser {
  void operator()(T* value) const { Release(&value); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Releaser<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;
using Density = std::unique_ptr<LUMICE_AnalyzeDensity, Releaser<LUMICE_AnalyzeDensity, LUMICE_AnalyzeDensityDestroy>>;
using Result = std::unique_ptr<LUMICE_AnalyzeResult, Releaser<LUMICE_AnalyzeResult, LUMICE_AnalyzeResultDestroy>>;
Path MakePath(std::initializer_list<int> faces = { 3, 5 }, double n = kN, double height = 1) {
  auto crystal = Prism();
  crystal.height = height;
  LUMICE_AnalyzePath* p = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces.begin(), static_cast<int>(faces.size()), n, &p), LUMICE_OK);
  return Path(p);
}
Density MakeDensity(bool pole = false) {
  const LUMICE_AnalyzeAxisLaw law{ { 1, 0, 360 },
                                   pole ? LUMICE_AnalyzeDistribution{ 5, 90, 3 } :
                                          LUMICE_AnalyzeDistribution{ 1, 0, 180 },
                                   { 1, 0, 360 } };
  LUMICE_AnalyzeDensity* d = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeDensityCreate(&law, &d), LUMICE_OK);
  return Density(d);
}
std::array<double, 3> Sun(double altitude = 20) {
  const double angle = altitude * kPi / 180;
  return { std::cos(angle), 0, std::sin(angle) };
}

// Expansion directions are body-frame; the hot-seed target is world-frame sky.
LUMICE_AnalyzeNode FiberSeed(const LUMICE_AnalyzePath* path, const double pose[9], const double sun[3]) {
  LUMICE_AnalyzeNode node{};
  std::copy_n(pose, 9, node.pose);
  lumice::analytic::WorldToBody(pose, sun, node.u);
  lumice::analytic::PoseToEulerRad(pose, node.param);
  LUMICE_AnalyzeExpansion expansion{};
  EXPECT_EQ(LUMICE_AnalyzeExpandNode(path, &node, &expansion), LUMICE_OK);
  EXPECT_GT(expansion.direction_count, 0);
  if (expansion.direction_count > 0) {
    for (int k = 0; k < 3; ++k) {
      for (int j = 0; j < 3; ++j) {
        node.sky[k] -= pose[3 * k + j] * expansion.directions[expansion.direction_count - 1][j];
      }
    }
  }
  return node;
}

TEST(AnalyzeCapi, LifecycleAndErrorContracts) {
  auto c = Prism();
  const int faces[]{ 3, 5 };
  LUMICE_AnalyzePath* p = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(nullptr, faces, 2, kN, &p), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(p, nullptr);
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 0, kN, &p), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 65, kN, &p), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 2, 1, &p), LUMICE_ERR_INVALID_VALUE);
  c.kind = -1;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 2, kN, &p), LUMICE_ERR_INVALID_VALUE);
  c = Prism();
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 2, kN, &p), LUMICE_OK);
  ASSERT_NE(p, nullptr);
  // A live output slot is rejected, never silently replaced/leaked.
  auto* saved = p;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&c, faces, 2, kN, &p), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(p, saved);
  LUMICE_AnalyzePathDestroy(&p);
  EXPECT_EQ(p, nullptr);
  LUMICE_AnalyzePathDestroy(&p);
  LUMICE_AnalyzePathDestroy(nullptr);
  LUMICE_AnalyzeDensity* d = MakeDensity().release();
  LUMICE_AnalyzeDensityDestroy(&d);
  EXPECT_EQ(d, nullptr);
  LUMICE_AnalyzeDensityDestroy(&d);
  auto path = MakePath();
  const double invalid[3]{};
  LUMICE_AnalyzeFieldSample sample{};
  EXPECT_EQ(LUMICE_AnalyzePathEvaluateU(path.get(), invalid, &sample, nullptr), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(sample.margin_count, 0);
  LUMICE_AnalyzeManifold m{};
  int dimension = -1;
  EXPECT_EQ(LUMICE_AnalyzeManifoldFamily(99, 0, &m), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &m), LUMICE_OK);
  EXPECT_EQ(LUMICE_AnalyzeManifoldValidate(&m, &dimension), LUMICE_OK);
  EXPECT_EQ(dimension, 3);
  m.axes[1].periodic = 1;
  EXPECT_EQ(LUMICE_AnalyzeManifoldValidate(&m, &dimension), LUMICE_ERR_INVALID_VALUE);
  auto sun = Sun();
  LUMICE_AnalyzeResult* r = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun.data(), &m, nullptr, &r), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, nullptr);
  LUMICE_AnalyzeResultDestroy(&r);
  LUMICE_AnalyzeResultDestroy(&r);
}

TEST(AnalyzeCapi, IntrinsicClosedFormRecoveryAndFrozenBoundaryKinks) {
  auto path = MakePath();
  LUMICE_AnalyzeDecomposition d{};
  ASSERT_EQ(LUMICE_AnalyzePathDecompose(path.get(), &d), LUMICE_OK);
  EXPECT_NEAR(d.wedge_angle, kPi / 3, 1e-14);
  EXPECT_EQ(d.slab, 0);
  EXPECT_EQ(d.identity, 0);
  // Principal-plane minimum using the returned physical normals, not a recorded run result.
  const double dot = d.entry_normal[0] * d.unfolded_exit_normal[0] + d.entry_normal[1] * d.unfolded_exit_normal[1];
  double tangent[3];
  double norm = 0;
  for (int i = 0; i < 3; ++i) {
    tangent[i] = d.unfolded_exit_normal[i] - dot * d.entry_normal[i];
    norm += tangent[i] * tangent[i];
  }
  double u[3];
  for (int i = 0; i < 3; ++i) {
    u[i] = std::sqrt(1 - kN * kN / 4) * d.entry_normal[i] - (kN / 2) * tangent[i] / std::sqrt(norm);
  }
  LUMICE_AnalyzeFieldSample sample{};
  LUMICE_AnalyzeFieldJet jet{};
  ASSERT_EQ(LUMICE_AnalyzePathEvaluateU(path.get(), u, &sample, &jet), LUMICE_OK);
  EXPECT_EQ(sample.v_p, 1);
  EXPECT_EQ(sample.margin_count, 4);
  EXPECT_NEAR(sample.d_value, 2 * std::asin(kN / 2) - kPi / 3, 2e-14);
  EXPECT_NEAR(jet.d_p_dn, 1 / std::sqrt(1 - kN * kN / 4), 1e-12);
  LUMICE_AnalyzeRay ray{};
  ASSERT_EQ(LUMICE_AnalyzePathRecover(path.get(), u, &ray), LUMICE_OK);
  EXPECT_EQ(ray.status, 0);
  EXPECT_EQ(ray.contact_count, 2);
  EXPECT_GT(ray.area.value, 0);
  LUMICE_AnalyzeResult *b = nullptr, *k = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathBoundary(path.get(), &b), LUMICE_OK);
  Result boundary(b);
  ASSERT_EQ(LUMICE_AnalyzePathKinks(path.get(), &k), LUMICE_OK);
  Result kinks(k);
  LUMICE_AnalyzeBoundary bv{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundary(b, &bv), LUMICE_OK);
  EXPECT_EQ(bv.status, 0);
  ASSERT_GT(bv.piece_count, 0);
  const auto* borrow = bv.pieces;
  const double first = borrow[0].points[0];
  // Lifetime invariant: results keep their frozen data after their INPUT parent is released.
  // After RESULT release this borrow must NOT be dereferenced (documented UB boundary).
  path.reset();
  EXPECT_DOUBLE_EQ(borrow[0].points[0], first);
  const LUMICE_AnalyzeKink* kv = nullptr;
  int count = -1;
  EXPECT_EQ(LUMICE_AnalyzeGetKinks(k, &kv, &count), LUMICE_OK);
  EXPECT_EQ(count, 0);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundary(k, &bv), LUMICE_ERR_INVALID_VALUE);
  for (double index : { 1.307, 1.317 }) {
    auto comparison = MakePath({ 3, 1, 5 }, index);
    LUMICE_AnalyzeResult* raw = nullptr;
    EXPECT_EQ(LUMICE_AnalyzePathKinks(comparison.get(), &raw), LUMICE_OK);
    Result snapshot(raw);
    EXPECT_EQ(LUMICE_AnalyzeGetKinks(raw, &kv, &count), LUMICE_OK);
    EXPECT_EQ(count, 1);
    if (count == 1) {
      EXPECT_EQ(kv[0].coverage, 0);
      EXPECT_EQ(kv[0].step, 1);
      EXPECT_EQ(kv[0].margin, 3);
      EXPECT_EQ(kv[0].failed_seeds, 0);
      EXPECT_DOUBLE_EQ(kv[0].refractive_index, index);
    }
  }
  LUMICE_AnalyzeResult* released = boundary.release();
  LUMICE_AnalyzeResultDestroy(&released);
  EXPECT_EQ(released, nullptr);
  LUMICE_AnalyzeResultDestroy(&released);
}

TEST(AnalyzeCapi, CausticCurveProfileChromaticAndBorrowOwnership) {
  auto path = MakePath();
  auto density = MakeDensity();
  auto sun = Sun();
  LUMICE_AnalyzeManifold m{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &m), LUMICE_OK);
  LUMICE_AnalyzeResult* t = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, nullptr, &t), LUMICE_OK);
  Result trace(t);
  LUMICE_AnalyzeTraceInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(t, &info), LUMICE_OK);
  ASSERT_GT(info.curve_count, 0);
  EXPECT_EQ(info.generic_rank, 2);
  LUMICE_AnalyzeCurve curve{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(t, 0, &curve), LUMICE_OK);
  ASSERT_GT(curve.node_count, 0);
  EXPECT_EQ(curve.kind, LUMICE_ANALYZE_CAUSTIC_2D);
  int anchor_curve = -1, chosen = -1;
  double best_azimuth = std::numeric_limits<double>::infinity();
  for (int ci = 0; ci < info.curve_count; ++ci) {
    LUMICE_AnalyzeCurve current{};
    if (LUMICE_AnalyzeGetCurve(t, ci, &current) != LUMICE_OK) {
      ADD_FAILURE();
      continue;
    }
    for (int ni = 0; ni < current.node_count; ++ni) {
      const auto& n = current.nodes[ni];
      const double alt = std::asin(n.sky[2]);
      const double azimuth = std::abs(std::atan2(n.sky[1], n.sky[0]));
      if (azimuth < best_azimuth &&
          std::abs(alt - (20 * kPi / 180 + 2 * std::asin(kN / 2) - kPi / 3)) < 0.02 * kPi / 180) {
        best_azimuth = azimuth;
        anchor_curve = ci;
        chosen = ni;
      }
    }
  }
  ASSERT_GE(anchor_curve, 0);
  ASSERT_GE(chosen, 0);
  ASSERT_LT(best_azimuth, kPi / 180);
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(t, anchor_curve, &curve), LUMICE_OK);
  auto red = MakePath({ 3, 5 }, 1.307);
  auto blue = MakePath({ 3, 5 }, 1.317);
  const LUMICE_AnalyzePath* wavelengths[]{ red.get(), blue.get() };
  LUMICE_AnalyzeResult* p = nullptr;
  ASSERT_EQ(
      LUMICE_AnalyzeProfile(path.get(), t, anchor_curve, density.get(), &m, sun.data(), wavelengths, 2, nullptr, &p),
      LUMICE_OK);
  Result profile(p);
  const LUMICE_AnalyzeProfileNode* nodes = nullptr;
  LUMICE_AnalyzeCoverage coverage{};
  int count = 0;
  ASSERT_EQ(LUMICE_AnalyzeGetProfile(p, &nodes, &count, &coverage), LUMICE_OK);
  ASSERT_EQ(count, curve.node_count);
  ASSERT_TRUE(nodes[chosen].context_valid);
  ASSERT_TRUE(nodes[chosen].main.valid);
  ASSERT_GT(nodes[chosen].main.area.value, 0);
  ASSERT_EQ(nodes[chosen].geometry.status, 1);
  const auto& n = nodes[chosen];
  EXPECT_NEAR(n.rho.value, 1, 2e-12);
  EXPECT_NEAR(n.log_rho.value, 0, 2e-12);
  ASSERT_EQ(n.wavelength_count, 2);
  EXPECT_DOUBLE_EQ(n.wavelengths[0].refractive_index, 1.307);
  EXPECT_DOUBLE_EQ(n.wavelengths[1].refractive_index, 1.317);
  EXPECT_NEAR(n.geometry.fold_concentration * n.geometry.sigma1 * std::sqrt(std::abs(n.geometry.lateral_beta)), 1,
              2e-12);
  ASSERT_EQ(n.main.interface_count, 2);
  EXPECT_NEAR(n.main.transmission, n.main.interfaces[0].factor * n.main.interfaces[1].factor, 2e-12);
  LUMICE_AnalyzeChromaticShift shift{};
  ASSERT_EQ(LUMICE_AnalyzeComputeChromaticShift(red.get(), blue.get(), curve.kind, &m, sun.data(), &curve.nodes[chosen],
                                                -1, nullptr, &shift),
            LUMICE_OK);
  ASSERT_EQ(shift.available, 1) << shift.red.status << "," << shift.blue.status;
  EXPECT_NEAR(std::asin(shift.red.node.sky[2]), 20 * kPi / 180 + 2 * std::asin(1.307 / 2) - kPi / 3, 2e-5);
  EXPECT_NEAR(std::asin(shift.blue.node.sky[2]), 20 * kPi / 180 + 2 * std::asin(1.317 / 2) - kPi / 3, 2e-5);
  EXPECT_GT(shift.angle_rad, 0.005);
  LUMICE_AnalyzeExpansion expansion{};
  ASSERT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &curve.nodes[chosen], &expansion), LUMICE_OK);
  EXPECT_EQ(expansion.ray.status, 0);
  EXPECT_EQ(expansion.direction_count, 3);
  EXPECT_DOUBLE_EQ(expansion.directions[LUMICE_ANALYZE_MAX_FACES][2], 0);
  const double before = n.main.interfaces[0].factor;
  // All producers may die; the nested profile borrow remains owned by the profile result.
  path.reset();
  density.reset();
  trace.reset();
  red.reset();
  blue.reset();
  EXPECT_DOUBLE_EQ(nodes[chosen].main.interfaces[0].factor, before);
  EXPECT_NEAR(nodes[chosen].rho.value, 1, 2e-12);
}

TEST(AnalyzeCapi, FamilyAxesDensityAndPoleCovarianceAnchors) {
  auto density = MakeDensity();
  double pose[9];
  lumice::analytic::EulerPose(0.7, 0.8, 0.2, pose);
  LUMICE_AnalyzeDensityValue rho{}, log_rho{};
  ASSERT_EQ(LUMICE_AnalyzeDensityEvaluate(density.get(), pose, &rho, &log_rho), LUMICE_OK);
  EXPECT_NEAR(rho.value, 1, 1e-14);
  EXPECT_NEAR(log_rho.value, 0, 1e-14);
  LUMICE_AnalyzeVariances v{};
  ASSERT_EQ(LUMICE_AnalyzeDensityVariances(density.get(), &v), LUMICE_OK);
  EXPECT_NEAR(v.azimuth, kPi * kPi / 3, 1e-14);
  EXPECT_NEAR(v.roll, kPi * kPi / 3, 1e-14);
  auto pole_density = MakeDensity(true);
  const double identity[]{ 1., 0., 0., 0., 1., 0., 0., 0., 1. };
  LUMICE_AnalyzePoseCovariance covariance{};
  ASSERT_EQ(LUMICE_AnalyzeComputePoseCovariance(pole_density.get(), identity, &covariance), LUMICE_OK);
  EXPECT_EQ(covariance.status, 0);
  EXPECT_EQ(covariance.pole_marginal, 1);
  const double sigma2 = std::pow(3 * kPi / 180, 2);
  EXPECT_NEAR(covariance.sigma_pose[0], sigma2 / 2, 1e-14);
  EXPECT_NEAR(covariance.sigma_pose[4], sigma2 / 2, 1e-14);
  ASSERT_EQ(LUMICE_AnalyzeDensityVariances(pole_density.get(), &v), LUMICE_OK);
  EXPECT_NEAR(v.latitude, sigma2 * (1 - 2 / kPi), 1e-14);
  auto path = MakePath();
  auto sun = Sun();
  LUMICE_AnalyzeManifold m{};
  const int dimensions[]{ 3, 1, 2, 1, 2 };
  for (int family = 0; family < 5; ++family) {
    EXPECT_EQ(LUMICE_AnalyzeManifoldFamily(family, 0, &m), LUMICE_OK);
    int dim = -1;
    EXPECT_EQ(LUMICE_AnalyzeManifoldValidate(&m, &dim), LUMICE_OK);
    EXPECT_EQ(dim, dimensions[family]);
  }
  for (int family : { 3, 4 }) {
    const double roll = std::numeric_limits<double>::max();
    EXPECT_EQ(LUMICE_AnalyzeManifoldFamily(family, roll, &m), LUMICE_OK);
    EXPECT_EQ(m.axes[2].value, roll);
    int dim = -1;
    EXPECT_EQ(LUMICE_AnalyzeManifoldValidate(&m, &dim), LUMICE_OK);
    EXPECT_EQ(dim, dimensions[family]);
  }
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(1, 0, &m), LUMICE_OK);
  LUMICE_AnalyzeFamilyOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeTraceDefaults(&options, nullptr), LUMICE_OK);
  options.scan_samples = 72;
  LUMICE_AnalyzeCausticOptions caustic{};
  LUMICE_AnalyzeFiberOptions fiber{};
  LUMICE_AnalyzeAxisLaw bad_law{ { -1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  options.density_law = caustic.density_law = fiber.density_law = &bad_law;
  ASSERT_EQ(LUMICE_AnalyzeTraceDefaults(&options, &caustic), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&fiber), LUMICE_OK);
  EXPECT_EQ(options.density_law, nullptr);
  EXPECT_EQ(caustic.density_law, nullptr);
  EXPECT_EQ(fiber.density_law, nullptr);
  options.density_law = caustic.density_law = fiber.density_law = &bad_law;
  LUMICE_AnalyzeResult* t = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun.data(), &m, &options, &t), LUMICE_ERR_INVALID_VALUE);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &m), LUMICE_OK);
  EXPECT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, &caustic, &t), LUMICE_ERR_INVALID_VALUE);
  const LUMICE_AnalyzeNode seed{};
  EXPECT_EQ(LUMICE_AnalyzeLinkFiberControlled(path.get(), sun.data(), &seed, &fiber, nullptr, &t),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(t, nullptr);
  options.density_law = nullptr;
  options.scan_samples = 72;
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(1, 0, &m), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun.data(), &m, &options, &t), LUMICE_OK);
  Result trace(t);
  LUMICE_AnalyzeTraceInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(t, &info), LUMICE_OK);
  EXPECT_GT(info.curve_count, 0);
  options.max_step = -1;
  t = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun.data(), &m, &options, &t), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(t, nullptr);
}

TEST(AnalyzeCapi, SkyBlurReflectionClosedFormAndRefusalFlags) {
  auto path = MakePath({ 1 });
  double pose[9];
  lumice::analytic::EulerPose(0.7, 0.4, 0.2, pose);
  const double sun[]{ 0., 0., 1. };
  const double covariance[]{ 0.0001, 0., 0., 0., 0.0001, 0., 0., 0., 0.0001 };
  LUMICE_AnalyzeNode node{};
  std::copy_n(pose, 9, node.pose);
  node.param[0] = 0.7;
  node.param[1] = 0.4;
  node.param[2] = 0.2;
  node.tangent[0] = 1;
  LUMICE_AnalyzeBlur blur{};
  ASSERT_EQ(LUMICE_AnalyzeSkyBlur(path.get(), sun, pose, covariance, &node, LUMICE_ANALYZE_FAMILY_1D, &blur),
            LUMICE_OK);
  ASSERT_EQ(blur.status, 0);
  EXPECT_NEAR(blur.sigma_major, 0.02, 1e-14);
  EXPECT_NEAR(blur.sigma_minor, 0.02 * std::cos(0.4), 1e-14);
  EXPECT_EQ(blur.projection_available, 1);
  EXPECT_NEAR(blur.sigma_parallel, 0.02 * std::cos(0.4), 1e-14);
  EXPECT_NEAR(blur.sigma_perp, 0.02, 1e-14);
  const double bad[]{ -1., 0., 0., 0., 0., 0., 0., 0., 0. };
  EXPECT_EQ(LUMICE_AnalyzeSkyBlur(path.get(), sun, pose, bad, nullptr, 0, &blur), LUMICE_OK);
  EXPECT_EQ(blur.status, 1);
  EXPECT_NE(blur.error, nullptr);
}

TEST(AnalyzeCapi, FiberHotSeedBudgetPreservesIncompleteBranches) {
  // Fixed positive-corridor pose from PathIntrinsic.CorridorRecoveryRoundTripAndOwnedValueLifetime.
  auto path = MakePath();
  const auto sun = Sun(15);
  const double pose[]{ -0.0214067317528861,  -0.6662448270399101, -0.7454257724805471,
                       -0.35598205366005387, 0.7018108832951394,  -0.6170399189359362,
                       0.9342475738837273,   0.252149389313273,   -0.2521946790900098 };
  const auto node = FiberSeed(path.get(), pose, sun.data());
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 128;
  options.maximum_steps = 1;
  LUMICE_AnalyzeResult* r = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun.data(), &node, &options, &r), LUMICE_OK);
  Result fiber(r);
  LUMICE_AnalyzeFiberInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetFiberInfo(r, &info), LUMICE_OK);
  EXPECT_EQ(info.hot_seed_admitted, 1);
  EXPECT_EQ(info.status, 3);
  EXPECT_EQ(info.hot_component, -1);
  EXPECT_GT(info.incomplete_count, 0);
  LUMICE_AnalyzeCurve curve{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(r, 0, &curve), LUMICE_OK);
  EXPECT_EQ(curve.kind, LUMICE_ANALYZE_SKY_FIBER);
  EXPECT_EQ(curve.node_count, 2);  // seed plus the one accepted step; diagnostics are not refined
  LUMICE_AnalyzeFiberBranch branch{};
  ASSERT_EQ(LUMICE_AnalyzeGetFiberBranch(r, 0, &branch), LUMICE_OK);
  EXPECT_EQ(branch.incomplete, 1);
  EXPECT_EQ(curve.coverage.budget_truncated, 1);
  LUMICE_AnalyzeTraceInfo summary{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(r, &summary), LUMICE_OK);
  EXPECT_EQ(summary.generic_rank, -1);
  EXPECT_EQ(summary.stop_requested, info.stop_requested);
  EXPECT_EQ(summary.coverage.seed_grid_n, 0);
  EXPECT_GT(summary.curve_count, 0);
  bool any_truncated = false;
  bool any_closed = false;
  int unresolved = 0, failed_seeds = 0;
  for (int i = 0; i < summary.curve_count; ++i) {
    LUMICE_AnalyzeCurve member{};
    if (LUMICE_AnalyzeGetCurve(r, i, &member) != LUMICE_OK) {
      ADD_FAILURE() << "Missing fiber curve " << i;
      continue;
    }
    any_truncated = any_truncated || member.coverage.budget_truncated;
    any_closed = any_closed || member.coverage.closed;
    unresolved += member.coverage.unresolved_singularities;
    failed_seeds += member.coverage.failed_seeds;
  }
  EXPECT_EQ(summary.coverage.budget_truncated, any_truncated || info.stop_requested);
  EXPECT_EQ(summary.coverage.budget_truncated, 1);
  EXPECT_EQ(summary.coverage.closed, any_closed);
  EXPECT_EQ(summary.coverage.unresolved_singularities, unresolved);
  EXPECT_EQ(summary.coverage.failed_seeds, failed_seeds);
}
TEST(AnalyzeCapi, OpenColumnFiberStitchesBothOpticalBoundariesAcrossHotSeed) {
  auto path = MakePath({ 1, 3, 2 }, kN, 2);
  const auto sun = Sun();
  const double altitude = -4.2 * kPi / 180, azimuth = -35.9 * kPi / 180;
  const double sky[]{ std::cos(altitude) * std::cos(azimuth), std::cos(altitude) * std::sin(azimuth),
                      std::sin(altitude) };
  // Parallel basal refractions cancel: face 3 (body +x) reflects sun to sky.
  double x[3], z[3], pose[9];
  for (int k = 0; k < 3; ++k) {
    x[k] = sky[k] - sun[k];
    z[k] = sky[k] + sun[k];
  }
  const double nx = std::hypot(x[0], x[1], x[2]), nz = std::hypot(z[0], z[1], z[2]);
  for (int k = 0; k < 3; ++k) {
    x[k] /= nx;
    z[k] /= nz;
  }
  const double y[]{ z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
  for (int k = 0; k < 3; ++k) {
    pose[3 * k] = x[k];
    pose[3 * k + 1] = y[k];
    pose[3 * k + 2] = z[k];
  }
  const auto seed = FiberSeed(path.get(), pose, sun.data());
  for (int k = 0; k < 3; ++k) {
    EXPECT_NEAR(seed.sky[k], sky[k], 1e-12);
  }
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 2;
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun.data(), &seed, &options, &raw), LUMICE_OK);
  Result result(raw);
  LUMICE_AnalyzeFiberInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetFiberInfo(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.hot_seed_admitted, 1);
  EXPECT_EQ(info.component_count, 1);
  EXPECT_EQ(info.incomplete_count, 0);
  EXPECT_EQ(info.arc_stitched, 1);
  LUMICE_AnalyzeTraceInfo trace{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(raw, &trace), LUMICE_OK);
  ASSERT_EQ(trace.curve_count, 1);
  LUMICE_AnalyzeFiberBranch branch{};
  ASSERT_EQ(LUMICE_AnalyzeGetFiberBranch(raw, 0, &branch), LUMICE_OK);
  EXPECT_EQ(branch.incomplete, 0);
  EXPECT_EQ(branch.component_index, info.hot_component);
  EXPECT_EQ(branch.backward, 0);
  LUMICE_AnalyzeCurve curve{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(raw, 0, &curve), LUMICE_OK);
  ASSERT_GT(curve.node_count, 2);
  EXPECT_EQ(curve.kind, LUMICE_ANALYZE_SKY_FIBER);
  EXPECT_DOUBLE_EQ(curve.nodes[0].arclength, 0);
  EXPECT_EQ(curve.coverage.closed, 0);
  int seeds = 0;
  for (int i = 0; i < curve.node_count; ++i) {
    const auto& node = curve.nodes[i];
    if (std::equal(seed.pose, seed.pose + 9, node.pose)) {
      ++seeds;
      EXPECT_GT(i, 0);
      EXPECT_LT(i, curve.node_count - 1);
    }
    LUMICE_AnalyzeFieldSample optical{};
    EXPECT_EQ(LUMICE_AnalyzePathEvaluateU(path.get(), node.u, &optical, nullptr), LUMICE_OK);
    EXPECT_EQ(optical.v_p, 1);
    if (i > 0) {
      EXPECT_GT(node.arclength, curve.nodes[i - 1].arclength);
      EXPECT_NEAR(node.arclength - curve.nodes[i - 1].arclength,
                  lumice::analytic::so3::Distance(curve.nodes[i - 1].pose, node.pose), 1e-13);
    }
  }
  EXPECT_EQ(seeds, 1);
  for (const int endpoint : { 0, curve.node_count - 1 }) {
    const auto& node = curve.nodes[endpoint];
    EXPECT_EQ(std::count_if(curve.events, curve.events + curve.event_count,
                            [&](const LUMICE_AnalyzeEvent& e) {
                              return e.kind == LUMICE_ANALYZE_OPTICAL_BOUNDARY && e.arclength == node.arclength &&
                                     std::equal(e.pose, e.pose + 9, node.pose);
                            }),
              1);
  }
  // Same stitched native fiber, now refined against a one-degree latitude peak.
  // Parallel basal refractions cancel, so the SO(3) geodesic midpoint is an exact fiber pose.
  LUMICE_AnalyzeAxisLaw law{ { 1, 0, 360 },
                             { 2, static_cast<float>(std::asin(seed.pose[8]) * 180 / kPi), 1 },
                             { 1, 0, 360 } };
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&law, &raw_density), LUMICE_OK);
  Density density(raw_density);
  options.density_law = &law;
  LUMICE_AnalyzeResult* refined_raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeLinkFiberControlled(path.get(), sun.data(), &seed, &options, nullptr, &refined_raw),
            LUMICE_OK);
  Result refined(refined_raw);
  law.latitude.type = -1;  // the frozen result must not retain or re-read this input
  LUMICE_AnalyzeCurve fine{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(refined_raw, 0, &fine), LUMICE_OK);
  const auto rho = [&](const double rotation[9]) {
    LUMICE_AnalyzeDensityValue value{}, log_value{};
    EXPECT_EQ(LUMICE_AnalyzeDensityEvaluate(density.get(), rotation, &value, &log_value), LUMICE_OK);
    return value.value;
  };
  const double floor = std::max(rho(seed.pose) * 1e-6, 1e-12);
  const auto max_error = [&](const LUMICE_AnalyzeCurve& mesh) {
    double worst = 0;
    for (int i = 1; i < mesh.node_count; ++i) {
      const auto& left = mesh.nodes[i - 1];
      const auto& right = mesh.nodes[i];
      double relative[9], delta[3], step[9], midpoint[9];
      lumice::analytic::so3::MatTMul(left.pose, right.pose, relative);
      lumice::analytic::so3::Log(relative, delta);
      for (double& v : delta) {
        v *= 0.5;
      }
      lumice::analytic::so3::Exp(delta, step);
      lumice::analytic::so3::MatMul(left.pose, step, midpoint);
      const auto log_rho = [&](const double rotation[9]) { return std::log10(std::max(rho(rotation), floor)); };
      worst = std::max(worst, std::abs(log_rho(midpoint) - 0.5 * (log_rho(left.pose) + log_rho(right.pose))));
    }
    return worst;
  };
  const double coarse_error = max_error(curve), fine_error = max_error(fine);
  EXPECT_GT(coarse_error, 0.004);
  EXPECT_LT(fine_error, 0.02);
  EXPECT_LT(fine_error, 0.3 * coarse_error);
  namespace a = lumice::analytic;
  namespace p = lumice::presenter;
  p::CurveSet traces;
  traces.dimension = 3;
  auto* owned_trace = refined.release();
  ASSERT_EQ(p::AppendTrace(p::TakeResult(owned_trace), { 1, 3, 2 }, traces, true), LUMICE_OK);
  p::PointPayload payload;
  auto shape = Prism();
  shape.height = 2;
  ASSERT_EQ(p::ProfilePointPayload(traces, shape, kN, density.get(), sun.data(), payload), LUMICE_OK);
  ASSERT_EQ(payload.components.size(), 1);
  ASSERT_TRUE(payload.components[0].integral);
  a::CrystalShape crystal;
  crystal.height = 2;
  std::fill_n(crystal.face_distance, 6, 1.0);
  lumice::AxisDistribution native_law;
  native_law.azimuth_dist = native_law.roll_dist = { lumice::DistributionType::kUniform, 0, 360 };
  native_law.latitude_dist = { lumice::DistributionType::kGaussian, law.latitude.center, 1 };
  a::PoseCurve dense;
  dense.kind = a::PoseCurveKind::kSkyFiber;
  const double step_size = fine.nodes[fine.node_count - 1].arclength / 2048;
  double relative[9], direction[3];
  a::so3::MatTMul(fine.nodes[0].pose, fine.nodes[1].pose, relative);
  a::so3::Log(relative, direction);
  for (int i = 0; i < 2048; ++i) {
    auto& node = dense.nodes.emplace_back();
    const double rotation[]{ std::copysign(step_size * (i + 0.5), direction[0]), 0, 0 };
    double step[9];
    a::so3::Exp(rotation, step);
    a::so3::MatMul(fine.nodes[0].pose, step, node.pose);
    a::WorldToBody(node.pose, sun.data(), node.u);
    a::PoseToEulerRad(node.pose, node.param);
    std::copy_n(seed.sky, 3, node.sky);
  }
  const auto reference = a::EvaluateCurveProfile(dense, a::PathIntrinsic(crystal, { 1, 3, 2 }, kN),
                                                 a::AxisPoseDensity(native_law), {}, sun.data());
  double integral = 0;
  for (const auto& row : reference.nodes) {
    integral +=
        row.rho.value * row.main.area.value * row.main.transmission * row.geometry.inverse_normal_jacobian * step_size;
  }
  EXPECT_GT(integral, 0);
  RecordProperty("coarse_chord_error", std::to_string(coarse_error));
  RecordProperty("fine_chord_error", std::to_string(fine_error));
  RecordProperty("dense_integral", std::to_string(integral));
  RecordProperty("payload_integral", std::to_string(*payload.components[0].integral));
  EXPECT_NEAR(*payload.components[0].integral, integral, 0.02 * integral)
      << "coarse chord=" << coarse_error << ", fine chord=" << fine_error << ", dense integral=" << integral;
}

TEST(AnalyzeCapi, SpectralSkyFiberCoordinatesRoundTrip) {
  auto path = MakePath({ 3, 5, 7, 4 }, kN, 0.2), blue = MakePath({ 3, 5, 7, 4 }, 1.317, 0.2);
  auto red = MakePath({ 3, 5, 7, 4 }, 1.306, 0.2);
  const auto sun = Sun(60);
  double seed_pose[9];
  lumice::analytic::EulerPose(80 * kPi / 180, kPi / 2, 44 * kPi / 180, seed_pose);
  const auto seed = FiberSeed(path.get(), seed_pose, sun.data());
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 4;
  options.maximum_steps = 8;
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun.data(), &seed, &options, &raw), LUMICE_OK);
  Result fiber(raw);
  LUMICE_AnalyzeTraceInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(raw, &info), LUMICE_OK);
  LUMICE_AnalyzeManifold m{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &m), LUMICE_OK);
  const LUMICE_AnalyzePath* wavelengths[]{ red.get(), blue.get() };
  int count = 0;
  for (int i = 0; i < info.curve_count; ++i) {
    LUMICE_AnalyzeResult* scan = nullptr;
    EXPECT_EQ(LUMICE_AnalyzeScanCurveTirControlled(path.get(), raw, i, &m, sun.data(), wavelengths, 2, nullptr, &scan),
              LUMICE_OK);
    Result events(scan);
    LUMICE_AnalyzeSpectralTir view{};
    EXPECT_EQ(LUMICE_AnalyzeGetSpectralTir(scan, &view), LUMICE_OK);
    count += view.event_count;
    for (int j = 0; j < view.event_count; ++j) {
      const auto& node = view.events[j].node;
      double pose[9];
      lumice::analytic::EulerPose(node.param[0], node.param[1], node.param[2], pose);
      for (int k = 0; k < 9; ++k) {
        EXPECT_NEAR(pose[k], node.pose[k], 2e-12);
      }
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(node.sky[k], seed.sky[k], 2e-10);
      }
    }
  }
  EXPECT_GT(count, 0);
}

void CheckArea(const LUMICE_AnalyzeCollapsedSummary& s) {
  EXPECT_GE(s.area_integral, 0);
  EXPECT_GE(s.area_average, 0);
  if (s.area_integral > 0) {
    EXPECT_GE(s.effective_transmission, 0);
    EXPECT_LE(s.effective_transmission, 1);
    EXPECT_NEAR(s.average, s.area_average * s.effective_transmission, 1e-12);
  } else {
    EXPECT_TRUE(std::isnan(s.effective_transmission));
  }
}

TEST(AnalyzeCapi, FamilyArcJacobianAndStationaryReflection) {
  const auto sun = Sun();
  auto density = MakeDensity();
  const auto check = [&](bool stationary) {
    auto path = stationary ? MakePath({ 1 }) : MakePath({ 3, 1, 5, 7 }, kN, 2);
    LUMICE_AnalyzeManifold m{};
    ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(stationary ? 1 : 3, 0, &m), LUMICE_OK);
    LUMICE_AnalyzeResult* t = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeTraceFamily1D(path.get(), sun.data(), &m, nullptr, &t), LUMICE_OK);
    Result trace(t);
    LUMICE_AnalyzeCurve curve{};
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(t, 0, &curve), LUMICE_OK);
    LUMICE_AnalyzeResult* p = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeProfile(path.get(), t, 0, density.get(), &m, sun.data(), nullptr, 0, nullptr, &p),
              LUMICE_OK);
    Result profile(p);
    const LUMICE_AnalyzeProfileNode* nodes = nullptr;
    int count = 0;
    LUMICE_AnalyzeCoverage coverage{};
    ASSERT_EQ(LUMICE_AnalyzeGetProfile(p, &nodes, &count, &coverage), LUMICE_OK);
    ASSERT_GT(count, 0);
    for (int i = 0; i < count; ++i) {
      const auto& g = nodes[i].geometry;
      EXPECT_EQ(g.status, stationary ? 0 : 1);
      if (stationary) {
        EXPECT_TRUE(std::isnan(g.inverse_normal_jacobian));
      } else {
        EXPECT_NEAR(g.sigma1, curve.nodes[i].sky_speed, 1e-12);
        EXPECT_DOUBLE_EQ(g.inverse_normal_jacobian, 1 / g.sigma1);
      }
    }
  };
  check(false);
  check(true);
}

TEST(AnalyzeCapi, FiberReachabilityFromOneBandScan) {
  const auto sun = Sun();
  const auto check = [&](int scenario) {
    auto path = scenario == 1 ? MakePath({ 3, 1, 2, 5 }, kN, 100) : MakePath();
    LUMICE_AnalyzeNode seed{};
    seed.pose[0] = seed.pose[4] = seed.pose[8] = 1;
    const double delta = (scenario == 0 ? 0 : 32) * kPi / 180;
    seed.sky[0] = std::cos(delta) * sun[0];
    seed.sky[1] = std::sin(delta);
    seed.sky[2] = std::cos(delta) * sun[2];
    LUMICE_AnalyzeFiberOptions options{};
    ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
    options.sample_count = 4096;
    options.band_half_width = 0.02;
    options.maximum_steps = 8;
    LUMICE_AnalyzeResult* r = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun.data(), &seed, &options, &r), LUMICE_OK);
    Result result(r);
    LUMICE_AnalyzeFiberInfo info{};
    ASSERT_EQ(LUMICE_AnalyzeGetFiberInfo(r, &info), LUMICE_OK);
    EXPECT_EQ(info.reach_status, scenario == 0 ? 2 : scenario == 1 ? 3 : 5);
    EXPECT_GT(info.optical_valid_count, 0);
    EXPECT_NEAR(info.target_deviation_rad, delta, 2e-8);
    EXPECT_EQ(info.optical_band_count,
              info.closed_corridor_band_count + info.zero_transmission_band_count + info.pool_count);
    if (scenario == 0) {
      EXPECT_LT(delta, info.optical_deviation_min_rad);
    }
    if (scenario == 1) {
      EXPECT_GT(info.closed_corridor_band_count, 0);
    }
    if (scenario == 2) {
      EXPECT_GT(info.pool_count, 0);
    }
  };
  check(0);
  check(1);
  check(2);
}

TEST(AnalyzeCapi, MultiReflectionCollapsedArea) {
  const auto check = [&](std::initializer_list<int> faces) {
    auto path = MakePath(faces, kN, 2), red = MakePath(faces, 1.307, 2);
    const auto sun = Sun(30);
    auto density = MakeDensity();
    const LUMICE_AnalyzePath* wavelengths[]{ red.get() };
    LUMICE_AnalyzeManifold m{};
    ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &m), LUMICE_OK);
    LUMICE_AnalyzeResult* t = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, nullptr, &t), LUMICE_OK);
    Result trace(t);
    LUMICE_AnalyzeCurve curve{};
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(t, 0, &curve), LUMICE_OK);
    EXPECT_EQ(curve.kind, LUMICE_ANALYZE_COLLAPSED_2D);
    LUMICE_AnalyzeResult* r = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeEvaluateCollapsedFiberControlled(path.get(), t, 0, curve.node_count / 2, density.get(), &m,
                                                             sun.data(), wavelengths, 1, nullptr, &r),
              LUMICE_OK);
    Result result(r);
    LUMICE_AnalyzeCollapsedFiber view{};
    ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiber(r, &view), LUMICE_OK);
    CheckArea(view.main);
    ASSERT_EQ(view.wavelength_count, 1);
    CheckArea(view.wavelengths[0]);
    if (faces.size() == 1) {
      // Lower-basal {2} on Column: the basal normal (and thus full-chain T) is roll-invariant.
      ASSERT_GT(view.main.area_integral, 0);
      LUMICE_AnalyzeCollapsedSample sample{};
      ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiberSample(r, view.witness_index, &sample), LUMICE_OK);
      const double ci = -sample.node.u[2];  // lower-basal outward normal is -body Z
      const auto exact = [&](double n) {
        const double ct = std::sqrt(1 - (1 - ci * ci) / (n * n));
        const double rs = (ci - n * ct) / (ci + n * ct), rp = (n * ci - ct) / (n * ci + ct);
        return (rs * rs + rp * rp) / 2;
      };
      EXPECT_NEAR(view.main.effective_transmission, exact(kN), 1e-9);
      ASSERT_GT(view.wavelengths[0].area_integral, 0);
      EXPECT_NEAR(view.wavelengths[0].effective_transmission, exact(1.307), 1e-9);
    }
  };
  check({ 1, 3, 2, 5, 1 });
  check({ 2 });
}

TEST(AnalyzeCapi, LowitzMirrorWrapsNegativeZenithAcrossPi) {
  namespace a = lumice::analytic;
  const auto sun = Sun(20);
  auto path = MakePath({ 2, 3 }, 1.31, 0.5);
  LUMICE_AnalyzeManifold m{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(4, 0, &m), LUMICE_OK);
  EXPECT_EQ(m.axes[1].periodic, 1);
  EXPECT_DOUBLE_EQ(m.axes[1].min_val, -kPi);
  EXPECT_DOUBLE_EQ(m.axes[1].max_val, kPi);
  LUMICE_AnalyzeResult *raw = nullptr, *mapped = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, nullptr, &raw), LUMICE_OK);
  Result source(raw);
  const double g[]{ 1, 0, 0, 0, 1, 0, 0, 0, -1 };
  int compatible = 0;
  ASSERT_EQ(LUMICE_AnalyzeMirrorResult(raw, &m, sun.data(), g, &compatible, &mapped), LUMICE_OK);
  ASSERT_EQ(compatible, 1);
  Result mirror(mapped);
  LUMICE_AnalyzeTraceInfo info{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(raw, &info), LUMICE_OK);
  ASSERT_GT(info.curve_count, 0);
  bool wrapped = false;
  const auto check = [&](const auto& original, const auto& transformed) {
    wrapped = wrapped || original.param[1] < 0;
    EXPECT_GE(transformed.param[1], -kPi);
    EXPECT_LT(transformed.param[1], kPi);
    EXPECT_NEAR(std::remainder(transformed.param[1] - (kPi - original.param[1]), 2 * kPi), 0, 1e-12);
    double rebuilt[9];
    a::EulerPose(transformed.param[0], transformed.param[1], transformed.param[2], rebuilt);
    for (int k = 0; k < 9; ++k) {
      // Independent matrix action S * R * G^T: sky reflection flips row Y,
      // basal carrier flips column Z.
      const double sign = (k / 3 == 1 ? -1 : 1) * (k % 3 == 2 ? -1 : 1);
      EXPECT_NEAR(transformed.pose[k], sign * original.pose[k], 1e-12);
      EXPECT_NEAR(rebuilt[k], transformed.pose[k], 1e-12);
    }
    for (int k = 0; k < 3; ++k) {
      EXPECT_NEAR(transformed.sky[k], (k == 1 ? -1 : 1) * original.sky[k], 1e-12);
    }
  };
  const auto check_curve = [&](int i) {
    LUMICE_AnalyzeCurve c{}, d{};
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(raw, i, &c), LUMICE_OK);
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(mapped, i, &d), LUMICE_OK);
    ASSERT_EQ(c.node_count, d.node_count);
    ASSERT_EQ(c.event_count, d.event_count);
    for (int j = 0; j < c.node_count; ++j) {
      check(c.nodes[j], d.nodes[j]);
    }
    for (int j = 0; j < c.event_count; ++j) {
      check(c.events[j], d.events[j]);
    }
  };
  for (int i = 0; i < info.curve_count; ++i) {
    check_curve(i);
  }
  EXPECT_TRUE(wrapped);
}

TEST(AnalyzeCapi, NativeMirrorOwnsExactNodesEventsAndOpticalQueries) {
  namespace a = lumice::analytic;
  const auto sun = Sun();
  auto path = MakePath({ 1, 3, 5, 2 }), mirrored_path = MakePath({ 1, 3, 7, 2 });
  LUMICE_AnalyzeManifold m{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &m), LUMICE_OK);
  LUMICE_AnalyzeResult *raw = nullptr, *mirrored = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, nullptr, &raw), LUMICE_OK);
  Result source(raw);
  const double g[]{ 1, 0, 0, 0, -1, 0, 0, 0, 1 };
  int compatible = -1;
  ASSERT_EQ(LUMICE_AnalyzeMirrorResult(raw, &m, sun.data(), g, &compatible, &mirrored), LUMICE_OK);
  ASSERT_EQ(compatible, 1);
  Result mirror(mirrored);
  LUMICE_AnalyzeTraceInfo info{}, other{};
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(raw, &info), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetTraceInfo(mirrored, &other), LUMICE_OK);
  ASSERT_GT(info.curve_count, 0);
  ASSERT_EQ(info.curve_count, other.curve_count);
  int checked = 0;
  auto check_curve = [&](int ci) {
    LUMICE_AnalyzeCurve c{}, d{};
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(raw, ci, &c), LUMICE_OK);
    ASSERT_EQ(LUMICE_AnalyzeGetCurve(mirrored, ci, &d), LUMICE_OK);
    ASSERT_EQ(c.node_count, d.node_count);
    ASSERT_EQ(c.event_count, d.event_count);
    auto check_node = [&](int i) {
      const auto& n = d.nodes[i];
      double rebuilt[9];
      a::EulerPose(n.param[0], n.param[1], n.param[2], rebuilt);
      for (int k = 0; k < 9; ++k) {
        EXPECT_NEAR(rebuilt[k], n.pose[k], 1e-12);
      }
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(n.sky[k], (k == 1 ? -1 : 1) * c.nodes[i].sky[k], 1e-12);
        EXPECT_NEAR(n.u[k], (k == 1 ? -1 : 1) * c.nodes[i].u[k], 1e-12);
      }
      EXPECT_DOUBLE_EQ(n.sigma1, c.nodes[i].sigma1);
      EXPECT_DOUBLE_EQ(n.arclength, c.nodes[i].arclength);
      LUMICE_AnalyzeExpansion direct{}, original{};
      ASSERT_EQ(LUMICE_AnalyzeExpandNode(mirrored_path.get(), &n, &direct), LUMICE_OK);
      ASSERT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &c.nodes[i], &original), LUMICE_OK);
      EXPECT_EQ(direct.direction_count, original.direction_count);
      for (int k = 0; k < direct.interface_count; ++k) {
        EXPECT_NEAR(direct.interface_factors[k], original.interface_factors[k], 1e-10);
      }
      if (direct.direction_count == 0) {
        return;  // Optical endpoints may be refused on both literal paths.
      }
      const auto* outgoing = direct.directions[direct.direction_count - 1];
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(n.sky[k],
                    -(n.pose[3 * k] * outgoing[0] + n.pose[3 * k + 1] * outgoing[1] + n.pose[3 * k + 2] * outgoing[2]),
                    1e-10);
      }
      ++checked;
    };
    for (int i = 0; i < c.node_count; ++i) {
      check_node(i);
    }
    for (int i = 0; i < c.event_count; ++i) {
      EXPECT_EQ(d.events[i].kind, c.events[i].kind);
      EXPECT_EQ(d.events[i].detail_index, c.events[i].detail_index);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(d.events[i].sky[k], (k == 1 ? -1 : 1) * c.events[i].sky[k], 1e-12);
      }
    }
  };
  for (int ci = 0; ci < info.curve_count; ++ci) {
    check_curve(ci);
  }
  EXPECT_GT(checked, 0);
  LUMICE_AnalyzeResult* refused = nullptr;
  auto asymmetric = m;
  asymmetric.axes[0].periodic = 0;
  asymmetric.axes[0].min_val = 0.01;
  asymmetric.axes[0].max_val = 0.02;
  EXPECT_EQ(LUMICE_AnalyzeMirrorResult(raw, &asymmetric, sun.data(), g, &compatible, &refused), LUMICE_OK);
  EXPECT_EQ(compatible, 0);
  EXPECT_EQ(refused, nullptr);
  EXPECT_EQ(LUMICE_AnalyzeMirrorResult(raw, &m, sun.data(), g, &compatible, &mirrored), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(mirrored, mirror.get());
  source.reset();
  EXPECT_EQ(LUMICE_AnalyzeGetTraceInfo(mirror.get(), &other), LUMICE_OK);
}

TEST(AnalyzeCapi, SpectralEventsAndCollapsedSnapshots) {
  EXPECT_GE(LUMICE_API_VERSION, 477);
  auto path = MakePath({ 3, 1, 6 });
  auto red = MakePath({ 3, 1, 6 }, 1.307), blue = MakePath({ 3, 1, 6 }, 1.317);
  auto density = MakeDensity();
  const auto sun = Sun();
  const LUMICE_AnalyzePath* wavelengths[]{ red.get(), blue.get() };
  LUMICE_AnalyzeManifold m{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &m), LUMICE_OK);
  LUMICE_AnalyzeResult *t = nullptr, *r = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceCausticLocus(path.get(), sun.data(), &m, nullptr, &t), LUMICE_OK);
  Result trace(t);
  auto scan = [&](const LUMICE_AnalyzeControl* control) {
    return LUMICE_AnalyzeScanCurveTirControlled(path.get(), t, 0, &m, sun.data(), wavelengths, 2, control, &r);
  };
  ASSERT_EQ(scan(nullptr), LUMICE_OK);
  Result events(r);
  LUMICE_AnalyzeSpectralTir tir{};
  ASSERT_EQ(LUMICE_AnalyzeGetSpectralTir(r, &tir), LUMICE_OK);
  ASSERT_GT(tir.event_count, 0);
  const auto& e = tir.events[0];
  EXPECT_EQ(e.internal_step_index, 1);
  EXPECT_EQ(e.face_id, 1);
  ASSERT_TRUE(e.wavelength_index == 0 || e.wavelength_index == 1);
  EXPECT_DOUBLE_EQ(e.refractive_index, e.wavelength_index == 0 ? 1.307 : 1.317);
  EXPECT_TRUE(e.transition_direction == 0 || e.transition_direction == 1);
  EXPECT_EQ(e.attribution, 1);
  EXPECT_EQ(scan(nullptr), LUMICE_ERR_INVALID_VALUE);
  r = nullptr;
  auto other = MakePath();
  wavelengths[0] = other.get();
  EXPECT_EQ(scan(nullptr), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, nullptr);
  wavelengths[0] = red.get();
  LUMICE_AnalyzeControl* control = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  LUMICE_AnalyzeControlCancel(control);
  ASSERT_EQ(scan(control), LUMICE_OK);
  Result stopped(r);
  ASSERT_EQ(LUMICE_AnalyzeGetSpectralTir(r, &tir), LUMICE_OK);
  EXPECT_EQ(tir.stop_requested, 1);
  EXPECT_EQ(tir.event_count, 0);
  EXPECT_EQ(tir.events, nullptr);
  LUMICE_AnalyzeCurve curve{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(t, 0, &curve), LUMICE_OK);
  const int base = curve.node_count / 2;
  LUMICE_AnalyzeCollapsedSummary stored{};
  stored.integral = 123;
  EXPECT_EQ(LUMICE_AnalyzeGetCurveCollapsedSummary(t, 0, -1, &stored), LUMICE_ERR_INVALID_VALUE);
  EXPECT_DOUBLE_EQ(stored.integral, 0);
  EXPECT_EQ(LUMICE_AnalyzeGetCurveCollapsedSummary(nullptr, 0, base, &stored), LUMICE_ERR_NULL_ARG);
  ASSERT_EQ(LUMICE_AnalyzeGetCurveCollapsedSummary(t, 0, base, &stored), LUMICE_OK);
  EXPECT_TRUE(stored.available);
  CheckArea(stored);
  EXPECT_EQ(stored.integral > 0, static_cast<bool>(stored.witness_open));
  EXPECT_TRUE(std::isnan(stored.line_density));
  auto fiber = [&](int node, const LUMICE_AnalyzeControl* stop) {
    return LUMICE_AnalyzeEvaluateCollapsedFiberControlled(path.get(), t, 0, node, density.get(), &m, sun.data(),
                                                          wavelengths, 2, stop, &r);
  };
  r = nullptr;
  EXPECT_EQ(fiber(-1, nullptr), LUMICE_ERR_INVALID_VALUE);
  ASSERT_EQ(fiber(base, nullptr), LUMICE_OK);
  Result collapsed(r);
  LUMICE_AnalyzeCollapsedFiber view{};
  ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiber(r, &view), LUMICE_OK);
  ASSERT_EQ(view.wavelength_count, 2);
  CheckArea(view.main);
  for (int wi = 0; wi < 2; ++wi) {
    CheckArea(view.wavelengths[wi]);
  }
  LUMICE_AnalyzeCollapsedSample sample{};
  sample.coordinate = 123;
  EXPECT_EQ(LUMICE_AnalyzeGetCollapsedFiberSample(r, -1, &sample), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(sample.profile.wavelengths, nullptr);
  EXPECT_EQ(sample.coordinate, 0);
  ASSERT_GE(view.witness_index, 0);
  const int sample_index = view.witness_index, sample_count = view.sample_count;
  ASSERT_GT(sample_count, 1);
  ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiberSample(r, sample_index, &sample), LUMICE_OK);
  ASSERT_EQ(sample.profile.wavelength_count, 2);
  // Compare on-demand projection to the eager analytic profile authority, without a second fiber scan.
  namespace a = lumice::analytic;
  a::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  const a::PathIntrinsic main_path(shape, { 3, 1, 6 }, kN), red_path(shape, { 3, 1, 6 }, 1.307),
      blue_path(shape, { 3, 1, 6 }, 1.317);
  lumice::AxisDistribution law;
  law.azimuth_dist = law.roll_dist = { lumice::DistributionType::kUniform, 0, 360 };
  law.latitude_dist = { lumice::DistributionType::kUniform, 0, 180 };
  const auto manifold = a::PoseManifold::Column();
  a::PoseCurve eager_curve;
  eager_curve.kind = a::PoseCurveKind::kCollapsed2D;
  eager_curve.nodes.resize(1);
  auto& node = eager_curve.nodes.front();
  std::copy_n(sample.node.pose, 9, node.pose);
  std::copy_n(sample.node.param, 3, node.param);
  std::copy_n(sample.node.u, 3, node.u);
  std::copy_n(sample.node.sky, 3, node.sky);
  const auto eager = a::EvaluateCurveProfile(eager_curve, main_path, a::AxisPoseDensity(law), manifold, sun.data(),
                                             { &red_path, &blue_path })
                         .nodes.front();
  EXPECT_EQ(sample.profile.context_valid, eager.context_valid);
  EXPECT_DOUBLE_EQ(sample.profile.rho.value, eager.rho.value);
  auto same_number = [](double actual, double expected) {
    EXPECT_TRUE(std::isnan(expected) ? std::isnan(actual) : actual == expected) << actual << " != " << expected;
  };
  auto compare_optics = [&](const LUMICE_AnalyzeOptics& actual, const a::ProfileOptics& expected) {
    EXPECT_EQ(actual.valid, expected.valid);
    EXPECT_DOUBLE_EQ(actual.refractive_index, expected.refractive_index);
    EXPECT_DOUBLE_EQ(actual.transmission, expected.transmission);
    EXPECT_DOUBLE_EQ(actual.area.value, expected.area.value);
    ASSERT_EQ(actual.interface_count, expected.interfaces.size());
    for (int k = 0; k < actual.interface_count; ++k) {
      same_number(actual.interfaces[k].discriminant, expected.interfaces[k].discriminant);
      same_number(actual.interfaces[k].factor, expected.interfaces[k].factor);
      EXPECT_EQ(actual.interfaces[k].factor_available, expected.interfaces[k].factor_available);
    }
  };
  compare_optics(sample.profile.main, eager.main);
  compare_optics(sample.profile.wavelengths[0], eager.wavelengths[0]);
  compare_optics(sample.profile.wavelengths[1], eager.wavelengths[1]);
  r = nullptr;
  ASSERT_EQ(fiber(base, control), LUMICE_OK);
  Result stopped_fiber(r);
  ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiber(r, &view), LUMICE_OK);
  EXPECT_EQ(view.main.budget_truncated, 1);
  LUMICE_AnalyzeControlDestroy(&control);
  EXPECT_EQ(LUMICE_AnalyzeGetSpectralTir(r, &tir), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(tir.events, nullptr);
  EXPECT_EQ(tir.event_count, 0);
  path.reset();
  red.reset();
  blue.reset();
  density.reset();
  trace.reset();
  LUMICE_AnalyzeCollapsedSample other_sample{}, again{};
  ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiberSample(collapsed.get(), (sample_index + 1) % sample_count, &other_sample),
            LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetCollapsedFiberSample(collapsed.get(), sample_index, &again), LUMICE_OK);
  EXPECT_EQ(again.profile.wavelengths, sample.profile.wavelengths);
  EXPECT_EQ(again.profile.main.interfaces, sample.profile.main.interfaces);
  EXPECT_EQ(again.profile.wavelengths[0].interfaces, sample.profile.wavelengths[0].interfaces);
  EXPECT_DOUBLE_EQ(sample.profile.wavelengths[0].transmission, eager.wavelengths[0].transmission);
  same_number(sample.profile.wavelengths[0].interfaces[0].discriminant,
              eager.wavelengths[0].interfaces[0].discriminant);
  EXPECT_TRUE(sample.node.sky_speed > 0 && sample.node.sigma1 == sample.node.sky_speed);
  EXPECT_EQ(LUMICE_AnalyzeGetSpectralTir(nullptr, &tir), LUMICE_ERR_NULL_ARG);
}
TEST(AnalyzeCapi, RandomRadialFrozenViewsAndValidation) {
  EXPECT_GE(LUMICE_API_VERSION, 501);
  auto path = MakePath(), red = MakePath({ 3, 5 }, 1.307), blue = MakePath({ 3, 5 }, 1.317);
  const LUMICE_AnalyzePath* wavelengths[]{ red.get(), blue.get() };
  LUMICE_AnalyzeRandomRadialOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeRandomRadialDefaults(&options), LUMICE_OK);
  EXPECT_EQ(options.lattice_n, 20000);
  EXPECT_EQ(options.adaptive_lattice_n, 80000);
  EXPECT_EQ(options.adaptive_min_kept, 4000);
  EXPECT_EQ(options.bin_count, 256);
  EXPECT_EQ(options.include_chromatic_edges, 1);
  options.lattice_n = 2000;
  options.adaptive_lattice_n = 10000;
  options.bin_count = 32;
  options.include_chromatic_edges = 0;
  LUMICE_AnalyzeResult* r = nullptr;
  const auto query = [&](const LUMICE_AnalyzeControl* control) {
    return LUMICE_AnalyzeRandomRadialControlled(path.get(), wavelengths, 2, &options, control, &r);
  };
  ASSERT_EQ(query(nullptr), LUMICE_OK);
  Result result(r);
  LUMICE_AnalyzeRandomRadial view{};
  ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(r, &view), LUMICE_OK);
  EXPECT_EQ(view.bin_count, 32);
  EXPECT_EQ(view.wavelength_count, 2);
  ASSERT_NE(view.wavelength_bins, nullptr);
  EXPECT_EQ(view.stop_requested, 0);
  EXPECT_TRUE(view.boundary_complete);
  EXPECT_GT(view.kept_samples, 0);
  EXPECT_NEAR(view.optical_min_rad, 2 * std::asin(1.31 / 2) - kPi / 3, 1e-9);
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);  // live output slot retained
  EXPECT_EQ(r, result.get());
  r = nullptr;
  options.bin_count = 0;
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, nullptr);
  options.bin_count = 32;
  options.include_chromatic_edges = 2;
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  options.include_chromatic_edges = 0;
  options.adaptive_lattice_n = 1;
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  options.adaptive_lattice_n = 10000;
  auto wrong = MakePath({ 1, 3 });
  wavelengths[0] = wrong.get();
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  auto wrong_shape = MakePath({ 3, 5 }, 1.307, 0.2);
  wavelengths[0] = wrong_shape.get();
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  wavelengths[0] = nullptr;
  EXPECT_EQ(query(nullptr), LUMICE_ERR_INVALID_VALUE);
  wavelengths[0] = red.get();
  EXPECT_EQ(LUMICE_AnalyzeRandomRadialDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeRandomRadialControlled(nullptr, nullptr, 0, nullptr, nullptr, &r), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeRandomRadialControlled(path.get(), nullptr, 2, nullptr, nullptr, &r), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeRandomRadialControlled(path.get(), nullptr, -1, nullptr, nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetRandomRadial(nullptr, &view), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(view.bins, nullptr);
  EXPECT_EQ(view.bin_count, 0);
  LUMICE_AnalyzeResult* boundary = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathBoundary(path.get(), &boundary), LUMICE_OK);
  Result other(boundary);
  EXPECT_EQ(LUMICE_AnalyzeGetRandomRadial(boundary, &view), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeControl* control = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  LUMICE_AnalyzeControlCancel(control);
  ASSERT_EQ(query(control), LUMICE_OK);
  Result stopped(r);
  ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(r, &view), LUMICE_OK);
  EXPECT_EQ(view.stop_requested, 1);
  EXPECT_EQ(view.lattice_used, 0);
  EXPECT_EQ(view.bins, nullptr);
  EXPECT_EQ(view.features, nullptr);
  LUMICE_AnalyzeControlDestroy(&control);
  ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(result.get(), &view), LUMICE_OK);
  const auto* bins = view.bins;
  const auto* wbins = view.wavelength_bins;
  const double saved = bins[0].radiance;
  path.reset();
  red.reset();
  blue.reset();
  LUMICE_AnalyzeRandomRadial again{};
  ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(result.get(), &again), LUMICE_OK);
  EXPECT_EQ(again.bins, bins);
  EXPECT_EQ(again.wavelength_bins, wbins);
  EXPECT_DOUBLE_EQ(again.bins[0].radiance, saved);
  EXPECT_TRUE(std::isfinite(again.wavelength_bins[again.bin_count].radiance));
}

TEST(AnalyzeCapi, RandomRadialPhysicalCatalogAndNestedLocusOwnership) {
  const auto run = [](Path& path, const LUMICE_AnalyzePath* const* wavelengths = nullptr, int count = 0) {
    LUMICE_AnalyzeRandomRadialOptions options{ 2000, 12000, 500, 32, 1 };
    LUMICE_AnalyzeResult* r = nullptr;
    EXPECT_EQ(LUMICE_AnalyzeRandomRadialControlled(path.get(), wavelengths, count, &options, nullptr, &r), LUMICE_OK);
    return Result(r);
  };
  for (const auto faces :
       { std::initializer_list<int>{ 3, 1, 5, 7 }, { 3, 5, 1, 7 }, { 1, 3, 4, 2 }, { 1, 3 }, { 1, 2 }, { 3, 6 } }) {
    [&] {
      auto path = MakePath(faces);
      SCOPED_TRACE(::testing::Message() << "entry=" << *faces.begin() << " exit=" << *(faces.end() - 1));
      auto result = run(path);
      LUMICE_AnalyzeRandomRadial view{};
      ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(result.get(), &view), LUMICE_OK);
      ASSERT_GT(view.feature_count, 0);
      const int kind = faces.size() == 2 && *faces.begin() != 1       ? 0 :
                       faces.size() == 2 && *(faces.begin() + 1) == 2 ? 0 :
                       faces.size() == 4 && *faces.begin() == 3       ? 1 :
                                                                        2;
      const LUMICE_AnalyzeRandomRadialFeature* feature = nullptr;
      for (int i = 0; i < view.feature_count; ++i) {
        const bool expected_ring =
            kind != 2 || (faces.size() == 4 ? view.features[i].onset_source == 5 : view.features[i].onset_source == 0);
        if (view.features[i].kind == kind && expected_ring) {
          feature = &view.features[i];
          break;
        }
      }
      ASSERT_NE(feature, nullptr);
      if (kind == 2 && faces.size() == 4) {
        EXPECT_EQ(feature->onset_source, 5);
        EXPECT_EQ(feature->onset_profile, 2);
        EXPECT_NEAR(feature->delta_rad, 2 * kPi / 3, 1e-12);
        EXPECT_FALSE(feature->corridor_open);
        EXPECT_FALSE(feature->has_witness);
        EXPECT_EQ(feature->locus_count, 0);
        EXPECT_NEAR(view.optical_max_rad, 2 * kPi / 3, 1e-12);
        EXPECT_LT(view.corridor_max_rad, view.optical_max_rad);
      } else {
        EXPECT_TRUE(feature->corridor_open);
        EXPECT_TRUE(feature->has_witness);
      }
      if (kind == 1) {
        EXPECT_NEAR(feature->delta_rad, kPi, 1e-12);
        ASSERT_GT(feature->locus_count, 0);
        const auto* locus = feature->locus_u;
        const double coordinate = locus[0];
        path.reset();
        EXPECT_DOUBLE_EQ(feature->locus_u[0], coordinate);
        EXPECT_EQ(feature->locus_u, locus);
      } else if (kind == 0) {
        EXPECT_TRUE(view.rank_zero);
        EXPECT_DOUBLE_EQ(view.optical_max_rad, 0);
        EXPECT_GT(feature->mass, 0);
      }
    }();
  }
  auto path = MakePath({ 3, 1, 6 });
  auto red = MakePath({ 3, 1, 6 }, 1.307), blue = MakePath({ 3, 1, 6 }, 1.317);
  const LUMICE_AnalyzePath* wavelengths[]{ red.get(), blue.get() };
  auto result = run(path, wavelengths, 2);
  LUMICE_AnalyzeRandomRadial view{};
  ASSERT_EQ(LUMICE_AnalyzeGetRandomRadial(result.get(), &view), LUMICE_OK);
  bool found = false;
  for (int i = 0; i < view.feature_count; ++i) {
    const auto& f = view.features[i];
    if (f.kind == 3 && f.source_kind == 0) {
      found = true;
      EXPECT_EQ(f.color, 0);
      EXPECT_NEAR(f.delta_blue_rad, 2 * std::asin(std::sqrt(1.317 * 1.317 - 1)), 0.002);
      EXPECT_GT(f.shift_rad, 0);
      EXPECT_GT(f.lit_fraction, 0);
    }
  }
  EXPECT_TRUE(found);
}
Result BoundaryTrace(const Path& path, const LUMICE_AnalyzeManifold& m, double altitude = 20,
                     const LUMICE_AnalyzeBoundaryOptions* options = nullptr,
                     const LUMICE_AnalyzeControl* control = nullptr) {
  LUMICE_AnalyzeResult* r = nullptr;
  const auto sun = Sun(altitude);
  EXPECT_EQ(LUMICE_AnalyzeTraceCorridorBoundariesControlled(path.get(), sun.data(), &m, options, control, &r),
            LUMICE_OK);
  return Result(r);
}
LUMICE_AnalyzeManifold BoundaryManifold(int family = 2, double roll = 0) {
  LUMICE_AnalyzeManifold m{};
  EXPECT_EQ(LUMICE_AnalyzeManifoldFamily(family, roll, &m), LUMICE_OK);
  return m;
}

TEST(AnalyzeCapi, GrazingContoursAreOptInOwnedAndCancellable) {
  EXPECT_GE(LUMICE_API_VERSION, 507);
  auto path = MakePath({ 3, 5 });
  const auto m = BoundaryManifold();
  const auto sun = Sun(20);
  LUMICE_AnalyzeResult* raw = nullptr;
  LUMICE_AnalyzeControl* control = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  LUMICE_AnalyzeControlCancel(control);
  const auto stopped =
      LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun.data(), &m, nullptr, control, &raw);
  LUMICE_AnalyzeControlDestroy(&control);
  ASSERT_EQ(stopped, LUMICE_OK);
  LUMICE_AnalyzeBoundaryTrace info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_CANCELLED);
  LUMICE_AnalyzeResultDestroy(&raw);

  ASSERT_EQ(LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun.data(), &m, nullptr, nullptr, &raw),
            LUMICE_OK);
  Result result(raw);
  path.reset();
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(result.get(), &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(info.coverage.corridor_evaluations, 0);
  bool entry = false, exit = false;
  for (int i = 0; i < info.piece_count; ++i) {
    LUMICE_AnalyzeBoundaryArc arc{};
    EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(result.get(), i, &arc), LUMICE_OK);
    entry |= arc.kind == LUMICE_ANALYZE_ENTRY_GRAZING && arc.face == 3 && arc.step == 0;
    exit |= arc.kind == LUMICE_ANALYZE_EXIT_GRAZING && arc.face == 5 && arc.step == 1;
    EXPECT_GE(arc.node_count, 2);
    if (arc.node_count > 0) {
      EXPECT_FALSE(arc.nodes[0].regular);
      EXPECT_TRUE(std::isnan(arc.nodes[0].corridor_margin));
    }
  }
  EXPECT_TRUE(entry);
  EXPECT_TRUE(exit);
}

Path JointGrazingPath() {
  auto crystal = Prism();
  crystal.kind = 1;
  crystal.upper_h = crystal.lower_h = .25;
  crystal.upper_wedge_deg = 28;
  crystal.lower_wedge_deg = std::atan(1 / std::sqrt(kN * kN - 1)) * 180 / kPi;
  const int faces[] = { 1, 23, 6 };
  LUMICE_AnalyzePath* raw_path = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces, 3, kN, &raw_path), LUMICE_OK);
  return Path(raw_path);
}

TEST(AnalyzeCapi, GrazingUnresolvedCountsRefinedAdmissionsOnce) {
  auto path = JointGrazingPath();
  auto m = BoundaryManifold(4, 0);
  m.axes[1].periodic = 0;
  m.axes[1].min_val = (90 - 1e-6) * kPi / 180;
  m.axes[1].max_val = (90 + 1e-6) * kPi / 180;
  const double sun[] = { 0, 0, 1 };
  LUMICE_AnalyzeBoundaryOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.max_step = 10;  // One midpoint per mesh edge, without further subdivision.
  for (int grid_n : { 3, 4, 5, 12 }) {
    SCOPED_TRACE(grid_n);
    options.grid_n = grid_n;
    LUMICE_AnalyzeResult* raw = nullptr;
    const auto error = LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun, &m, &options, nullptr, &raw);
    Result result(raw);
    EXPECT_EQ(error, LUMICE_OK);
    LUMICE_AnalyzeBoundaryTrace info{};
    if (LUMICE_AnalyzeGetBoundaryTrace(result.get(), &info) != LUMICE_OK) {
      ADD_FAILURE() << "Missing boundary trace";
      continue;
    }
    EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
    EXPECT_EQ(info.piece_count, 0);
    // The equator crosses two triangle edges per periodic column for even n,
    // one for odd n (aligned vertices). Each edge adds one refined midpoint.
    // All these distinct sites have a quadratic witness below the roundoff
    // floor. The repeated origin and clipping's previous sample add no sites.
    const int sites = 2 * grid_n * (grid_n % 2 == 0 ? 2 : 1);
    EXPECT_EQ(info.coverage.unresolved_cells, sites);
    EXPECT_EQ(info.coverage.failed_projections, 0);
    EXPECT_EQ(info.coverage.corridor_evaluations, 0);
    EXPECT_EQ(info.coverage.globally_complete, 0);
  }
  // Every raw edge fails refinement here. The loop origin is also the last
  // restarted prefix, so its unresolved admission must survive branch splits.
  LUMICE_AnalyzeBoundaryOptions split = options;
  split.grid_n = 12;
  split.max_step = .5 * kPi / 180;
  split.max_refinement = 0;
  LUMICE_AnalyzeResult* split_raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun, &m, &split, nullptr, &split_raw),
            LUMICE_OK);
  Result split_result(split_raw);
  LUMICE_AnalyzeBoundaryTrace split_info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(split_result.get(), &split_info), LUMICE_OK);
  EXPECT_EQ(split_info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(split_info.piece_count, 0);
  EXPECT_EQ(split_info.coverage.unresolved_cells, 24);
  EXPECT_EQ(split_info.coverage.failed_projections, 24);
  // An open chart much narrower than q_tolerance still has distinct sites.
  // Its two edges and three roots give five admissions, with no loop seam.
  m.axes[0].periodic = 0;
  m.axes[0].min_val = .3;
  m.axes[0].max_val = .3 + 1e-10;
  options.grid_n = 3;
  LUMICE_AnalyzeResult* open_raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun, &m, &options, nullptr, &open_raw),
            LUMICE_OK);
  Result open(open_raw);
  LUMICE_AnalyzeBoundaryTrace open_info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(open.get(), &open_info), LUMICE_OK);
  EXPECT_EQ(open_info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(open_info.piece_count, 0);
  EXPECT_EQ(open_info.coverage.unresolved_cells, 5);
}

TEST(AnalyzeCapi, GrazingAdmissionReuseCompletesAConstrainedBudget) {
  auto path = JointGrazingPath();
  auto m = BoundaryManifold(4, 0);
  m.axes[1].periodic = 0;
  const double sun[] = { 0, 0, 1 };
  LUMICE_AnalyzeBoundaryOptions options{};
  // A resolved joint side needs three shrinking witnesses at each site.
  // Reusing their decisions leaves enough budget to emit the entire circle.
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.grid_n = 12;
  m.axes[1].min_val = 0;
  m.axes[1].max_val = kPi;
  Result traces[2];
  for (int i = 0; i < 2; ++i) {
    options.max_evaluations = i == 0 ? 20000 : 1000000;
    LUMICE_AnalyzeResult* raw = nullptr;
    EXPECT_EQ(LUMICE_AnalyzeTraceGrazingBoundariesControlled(path.get(), sun, &m, &options, nullptr, &raw), LUMICE_OK);
    traces[i].reset(raw);
  }
  LUMICE_AnalyzeBoundaryTrace limited{}, full{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(traces[0].get(), &limited), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(traces[1].get(), &full), LUMICE_OK);
  ASSERT_EQ(limited.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(limited.coverage.evaluations, full.coverage.evaluations);
  EXPECT_LT(limited.coverage.evaluations, 20000);
  EXPECT_EQ(limited.coverage.unresolved_cells, 0);
  ASSERT_EQ(limited.piece_count, 1);
  ASSERT_EQ(full.piece_count, 1);
  LUMICE_AnalyzeBoundaryArc a{}, b{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryArc(traces[0].get(), 0, &a), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryArc(traces[1].get(), 0, &b), LUMICE_OK);
  EXPECT_EQ(a.ends[0], LUMICE_ANALYZE_BOUNDARY_CLOSED);
  EXPECT_EQ(a.ends[1], LUMICE_ANALYZE_BOUNDARY_CLOSED);
  EXPECT_EQ(a.branch, b.branch);
  ASSERT_EQ(a.node_count, b.node_count);
  for (int j = 0; j < a.node_count; ++j) {
    const auto& x = a.nodes[j];
    const auto& y = b.nodes[j];
    EXPECT_DOUBLE_EQ(x.q[0], y.q[0]);
    EXPECT_DOUBLE_EQ(x.q[1], y.q[1]);
    EXPECT_DOUBLE_EQ(x.residual, y.residual);
    EXPECT_DOUBLE_EQ(x.geometry.arclength, y.geometry.arclength);
    EXPECT_TRUE(std::equal(x.geometry.param, x.geometry.param + 3, y.geometry.param));
    EXPECT_TRUE(std::equal(x.geometry.pose, x.geometry.pose + 9, y.geometry.pose));
    EXPECT_TRUE(std::equal(x.geometry.u, x.geometry.u + 3, y.geometry.u));
    EXPECT_TRUE(std::equal(x.geometry.sky, x.geometry.sky + 3, y.geometry.sky));
  }
}

TEST(AnalyzeCapi, GrazingValidityBudgetsKindsAndStableNestedViews) {
  static_assert(LUMICE_ANALYZE_MAX_FACES == 64);
  static_assert(LUMICE_ANALYZE_CORRIDOR_WALL == 0 && LUMICE_ANALYZE_INTERNAL_TIR == 1);
  auto path = MakePath();
  auto m = BoundaryManifold();
  const auto sun = Sun();
  LUMICE_AnalyzeBoundaryOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  LUMICE_AnalyzeResult* raw = nullptr;
  const auto query = [&](const LUMICE_AnalyzePath* p, const LUMICE_AnalyzeManifold* manifold, const double* light,
                         LUMICE_AnalyzeResult** out) {
    return LUMICE_AnalyzeTraceGrazingBoundariesControlled(p, light, manifold, &options, nullptr, out);
  };
  EXPECT_EQ(query(nullptr, &m, sun.data(), &raw), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(query(path.get(), nullptr, sun.data(), &raw), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(query(path.get(), &m, nullptr, &raw), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(query(path.get(), &m, sun.data(), nullptr), LUMICE_ERR_NULL_ARG);
  const double bad_sun[] = { 0, 0, 0 };
  EXPECT_EQ(query(path.get(), &m, bad_sun, &raw), LUMICE_ERR_INVALID_VALUE);
  for (int family : { 0, 1, 3 }) {
    const auto disallowed = BoundaryManifold(family);
    EXPECT_EQ(query(path.get(), &disallowed, sun.data(), &raw), LUMICE_ERR_INVALID_VALUE);
    EXPECT_EQ(raw, nullptr);
  }
  auto one_face = MakePath({ 3 });
  EXPECT_EQ(query(one_face.get(), &m, sun.data(), &raw), LUMICE_ERR_INVALID_VALUE);
  options.grid_n = 2;
  EXPECT_EQ(query(path.get(), &m, sun.data(), &raw), LUMICE_ERR_INVALID_VALUE);
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.max_evaluations = 7;
  ASSERT_EQ(query(path.get(), &m, sun.data(), &raw), LUMICE_OK);
  LUMICE_AnalyzeBoundaryTrace info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_BUDGET);
  EXPECT_EQ(info.coverage.evaluations, 7);
  EXPECT_EQ(info.piece_count, 0);
  LUMICE_AnalyzeResultDestroy(&raw);
  auto impossible = MakePath({ 3, 1, 1, 5 });
  ASSERT_EQ(query(impossible.get(), &m, sun.data(), &raw), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(info.piece_count, 0);
  LUMICE_AnalyzeResultDestroy(&raw);
  // The maximum supported literal word must remain accepted and bounded.
  auto crystal = Prism();
  std::array<int, LUMICE_ANALYZE_MAX_FACES> faces{};
  for (size_t i = 1; i + 1 < faces.size(); ++i) {
    faces[i] = i % 2 == 1 ? 1 : 2;
  }
  faces.front() = 3;
  faces.back() = 5;
  LUMICE_AnalyzePath* long_raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces.data(), static_cast<int>(faces.size()), kN, &long_raw), LUMICE_OK);
  Path long_path(long_raw);
  options.grid_n = 12;
  options.max_evaluations = 1000000;
  ASSERT_EQ(query(long_path.get(), &m, sun.data(), &raw), LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  bool long_exit = false;
  for (int i = 0; i < info.piece_count; ++i) {
    LUMICE_AnalyzeBoundaryArc piece{};
    if (LUMICE_AnalyzeGetBoundaryArc(raw, i, &piece) != LUMICE_OK) {
      ADD_FAILURE() << "64-hit boundary piece could not be read";
      continue;
    }
    long_exit |= piece.kind == LUMICE_ANALYZE_EXIT_GRAZING && piece.step == 63 && piece.face == 5;
  }
  EXPECT_TRUE(long_exit);
  LUMICE_AnalyzeResultDestroy(&raw);
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.grid_n = 48;
  ASSERT_EQ(query(path.get(), &m, sun.data(), &raw), LUMICE_OK);
  Result result(raw);
  EXPECT_EQ(query(path.get(), &m, sun.data(), &raw), LUMICE_ERR_INVALID_VALUE);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(result.get(), &info), LUMICE_OK);
  ASSERT_GT(info.piece_count, 0);
  auto density = MakeDensity();
  LUMICE_AnalyzeResult* rejected = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), result.get(), 0, density.get(), nullptr, nullptr, &rejected),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(rejected, nullptr);
  LUMICE_AnalyzeCurve curve{};
  EXPECT_EQ(LUMICE_AnalyzeGetCurve(result.get(), 0, &curve), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeBoundaryArc arc{};
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(result.get(), -1, &arc), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(result.get(), info.piece_count, &arc), LUMICE_ERR_INVALID_VALUE);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryArc(result.get(), 0, &arc), LUMICE_OK);
  ASSERT_GE(arc.node_count, 2);
  ASSERT_NE(arc.nodes, nullptr);
  const auto* nodes = arc.nodes;
  const double q = nodes[0].q[0];
  path.reset();
  long_path.reset();
  density.reset();
  for (int i = info.piece_count - 1; i >= 0; --i) {
    if (LUMICE_AnalyzeGetBoundaryArc(result.get(), i, &arc) != LUMICE_OK) {
      ADD_FAILURE() << "Owned boundary piece could not be read";
      continue;
    }
    EXPECT_EQ(arc.piece_index, i);
    EXPECT_GE(arc.node_count, 2);
  }
  EXPECT_EQ(arc.nodes, nodes);
  EXPECT_DOUBLE_EQ(nodes[0].q[0], q);
  EXPECT_TRUE(std::isnan(nodes[0].sky_jacobian));
  EXPECT_TRUE(std::isnan(nodes[0].geometry.sky_speed));
  EXPECT_TRUE(std::isnan(nodes[0].side_values[0]));
  EXPECT_TRUE(std::isnan(nodes[0].side_values[1]));
}

TEST(AnalyzeCapi, BoundaryColumnSignedJacobianTirPhysicsAndActualRays) {
  EXPECT_GE(LUMICE_API_VERSION, 502);
  auto path = MakePath({ 3, 5, 1, 7 });
  auto trace = BoundaryTrace(path, BoundaryManifold());
  LUMICE_AnalyzeBoundaryTrace info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(trace.get(), &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(info.free_axes[0], 0);
  EXPECT_EQ(info.free_axes[1], 2);
  EXPECT_FALSE(info.coverage.globally_complete);
  EXPECT_GT(info.coverage.unresolved_cells, 0);
  const LUMICE_AnalyzeAxisLaw law{ { 2, 13, 67 }, { 0, 0, 0 }, { 2, 21, 42 } };
  LUMICE_AnalyzeDensity* d = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&law, &d), LUMICE_OK);
  Density density(d);
  double min_rho = std::numeric_limits<double>::infinity(), max_rho = 0;
  int wall_nodes = 0, tir_nodes[2]{}, rays = 0, unavailable = 0, regular = 0, negative_j = 0, positive_j = 0;
  const auto sun = Sun();
  lumice::analytic::FaceNormalTable normals;
  lumice::analytic::FacePolygonTable polygons;
  lumice::analytic::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  ASSERT_EQ(lumice::analytic::BuildFaceNormals(shape, &normals, &polygons), lumice::analytic::Status::kOk);
  const int faces[] = { 3, 5, 1, 7 };
  int slots[4];
  ASSERT_EQ(lumice::analytic::ResolveFaceSequence(normals, faces, 4, slots), lumice::analytic::Status::kOk);
  for (int piece = 0; piece < info.piece_count; ++piece) {
    [&] {
      LUMICE_AnalyzeBoundaryArc arc{};
      ASSERT_EQ(LUMICE_AnalyzeGetBoundaryArc(trace.get(), piece, &arc), LUMICE_OK);
      EXPECT_EQ(arc.piece_index, piece);
      ASSERT_GT(arc.node_count, 1);
      LUMICE_AnalyzeResult* p = nullptr;
      if (arc.kind == LUMICE_ANALYZE_CORRIDOR_WALL) {
        wall_nodes += arc.node_count;
        EXPECT_EQ(arc.step, -1);
        EXPECT_EQ(arc.face, -1);
        EXPECT_EQ(
            LUMICE_AnalyzeTirProfileControlled(path.get(), trace.get(), piece, density.get(), nullptr, nullptr, &p),
            LUMICE_ERR_INVALID_VALUE);
        return;
      }
      ASSERT_TRUE(arc.step == 1 || arc.step == 2);
      EXPECT_EQ(arc.face, faces[arc.step]);
      tir_nodes[arc.step - 1] += arc.node_count;
      ASSERT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), trace.get(), piece, density.get(), nullptr, nullptr, &p),
                LUMICE_OK);
      Result profile(p);
      LUMICE_AnalyzeTirProfile view{};
      ASSERT_EQ(LUMICE_AnalyzeGetTirProfile(p, &view), LUMICE_OK);
      ASSERT_EQ(view.node_count, arc.node_count);
      EXPECT_FALSE(view.stop_requested);
      EXPECT_EQ(view.arc.branch, arc.branch);
      EXPECT_EQ(view.arc.piece_index, piece);
      EXPECT_EQ(view.arc.ends[0], arc.ends[0]);
      EXPECT_EQ(view.arc.ends[1], arc.ends[1]);
      for (int i = 0; i < view.node_count; ++i) {
        const auto& b = view.arc.nodes[i];
        const auto& g = b.geometry;
        const auto& n = view.nodes[i];
        EXPECT_EQ(n.node_index, i);
        EXPECT_TRUE(n.context_valid);
        EXPECT_GT(n.rho.value, 0);
        min_rho = std::min(min_rho, n.rho.value);
        max_rho = std::max(max_rho, n.rho.value);
        const double t = g.param[2] + kPi / 6;
        const double v[] = { std::sin(g.param[0]) * std::sin(t), -std::cos(g.param[0]) * std::sin(t), std::cos(t) };
        const double dot_in = -v[0] * sun[0] - v[2] * sun[2];
        const double expected_j = 4 * dot_in * std::sin(t);
        EXPECT_NEAR(n.sky_jacobian, expected_j, 2e-12);
        EXPECT_DOUBLE_EQ(b.sky_jacobian, n.sky_jacobian);
        negative_j += n.sky_jacobian < -.1;
        positive_j += n.sky_jacobian > .1;
        if (n.geometry_status == LUMICE_ANALYZE_SHEET_AVAILABLE) {
          EXPECT_NEAR(n.inverse_abs_jacobian * std::abs(expected_j), 1, 2e-10);
        } else {
          EXPECT_TRUE(std::isnan(n.inverse_abs_jacobian));
        }
        LUMICE_AnalyzeDensityValue rho{}, log_rho{};
        EXPECT_EQ(LUMICE_AnalyzeDensityEvaluate(density.get(), g.pose, &rho, &log_rho), LUMICE_OK);
        EXPECT_DOUBLE_EQ(n.rho.value, rho.value);
        EXPECT_DOUBLE_EQ(n.log_rho.value, log_rho.value);
        EXPECT_EQ(n.rho.flags, rho.flags);
        EXPECT_TRUE(n.optics.valid);
        EXPECT_EQ(n.optics.interface_count, 4);
        double product = 1;
        for (int k = 0; k < n.optics.interface_count; ++k) {
          EXPECT_TRUE(n.optics.interfaces[k].reached);
          EXPECT_TRUE(n.optics.interfaces[k].factor_available);
          product *= n.optics.interfaces[k].factor;
        }
        // Both ordered four-factor products of [0,1] have <=gamma_4 roundoff
        // (<9e-16 each), so 2e-15 bounds their difference without sqrt(d) disagreement.
        EXPECT_NEAR(n.optics.transmission, product, 2e-15);
        const auto& critical = n.optics.interfaces[arc.step];
        EXPECT_NEAR(critical.discriminant, -b.residual, 2e-14);
        // Fresnel departs from one as sqrt(discriminant), not linearly in the contour residual.
        EXPECT_LE(std::abs(1 - critical.factor), 30 * std::sqrt(std::abs(b.residual)) + 1e-6);
        if (b.regular) {
          EXPECT_LT(b.side_values[0], 0);
          EXPECT_GT(b.side_values[1], 0);
          ++regular;
        }
        if (i % 31 != 0 && n.optics.area.status == 0) {
          continue;
        }
        LUMICE_AnalyzeExpansion expansion{};
        EXPECT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &g, &expansion), LUMICE_OK);
        if (n.optics.area.status != 0) {
          EXPECT_GT(b.corridor_margin, 0);
          EXPECT_NE(expansion.ray.status, 0);
          EXPECT_EQ(expansion.ray.contact_count, 0);
          EXPECT_EQ(expansion.direction_count, 0);
          ++unavailable;
          continue;
        }
        EXPECT_EQ(expansion.ray.status, 0);
        EXPECT_EQ(expansion.ray.contact_count, 4);
        EXPECT_EQ(expansion.direction_count, 5);
        EXPECT_EQ(expansion.interface_count, 4);
        for (int k = 0; k < 4; ++k) {
          const auto* point = expansion.ray.contacts[k];
          const auto* normal = normals.normal[slots[k]];
          const auto* corner = polygons.corner[slots[k]][0];
          double plane = 0;
          for (int axis = 0; axis < 3; ++axis) {
            plane += normal[axis] * (point[axis] - corner[axis]);
          }
          EXPECT_NEAR(plane, 0, 2e-10);
          // Expansion is a separate evaluation; use the propagated Fresnel interval,
          // not the same-snapshot product ruler above (see ColumnFactorRoundoff).
          EXPECT_NEAR(expansion.interface_factors[k], n.optics.interfaces[k].factor,
                      ColumnFactorRoundoff(n.optics.interfaces[k], k == 0 ? 1 / kN : kN));
          if (k < 3) {
            double leg[3], cross[3];
            for (int axis = 0; axis < 3; ++axis) {
              leg[axis] = expansion.ray.contacts[k + 1][axis] - point[axis];
            }
            lumice::analytic::so3::Cross3(leg, expansion.directions[k + 1], cross);
            EXPECT_LT(lumice::analytic::so3::Norm3(cross), 2e-10);
            EXPECT_GT(lumice::analytic::so3::Dot3(leg, expansion.directions[k + 1]), 0);
          }
        }
        ++rays;
      }
    }();
  }
  EXPECT_GT(max_rho, 2 * min_rho);
  EXPECT_GT(wall_nodes, 50);
  EXPECT_GT(tir_nodes[0], 50);
  EXPECT_GT(tir_nodes[1], 50);
  EXPECT_GT(rays, 10);
  EXPECT_GT(unavailable, 0);
  EXPECT_GT(regular, 50);
  EXPECT_GT(negative_j, 50);
  EXPECT_GT(positive_j, 50);
  RecordProperty("wall_nodes", wall_nodes);
  RecordProperty("face5_nodes", tir_nodes[0]);
  RecordProperty("face1_nodes", tir_nodes[1]);
  RecordProperty("actual_rays", rays);
  RecordProperty("unavailable_rays", unavailable);
  RecordProperty("unresolved_cells", info.coverage.unresolved_cells);
}

TEST(AnalyzeCapi, BoundaryContextKindsCancellationAndNestedOwnership) {
  auto path = MakePath({ 3, 5, 1, 7 });
  auto m = BoundaryManifold();
  auto trace = BoundaryTrace(path, m);
  auto density = MakeDensity();
  LUMICE_AnalyzeBoundaryTrace info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(trace.get(), &info), LUMICE_OK);
  int selected = -1;
  for (int i = 0; i < info.piece_count; ++i) {
    LUMICE_AnalyzeBoundaryArc arc{};
    EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(trace.get(), i, &arc), LUMICE_OK);
    if (arc.kind == LUMICE_ANALYZE_INTERNAL_TIR) {
      selected = i;
      break;
    }
  }
  ASSERT_GE(selected, 0);
  LUMICE_AnalyzeResult* r = nullptr;
  auto different_n = MakePath({ 3, 5, 1, 7 }, 1.32);
  auto different_shape = MakePath({ 3, 5, 1, 7 }, kN, .3);
  auto different_word = MakePath({ 3, 1, 5, 7 });
  for (const auto* wrong : { different_n.get(), different_shape.get(), different_word.get() }) {
    EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(wrong, trace.get(), selected, density.get(), nullptr, nullptr, &r),
              LUMICE_ERR_INVALID_VALUE);
    EXPECT_EQ(r, nullptr);
  }
  LUMICE_AnalyzeControl* control = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  LUMICE_AnalyzeControlCancel(control);
  auto cancelled = BoundaryTrace(path, m, 20, nullptr, control);
  LUMICE_AnalyzeBoundaryTrace stopped{};
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryTrace(cancelled.get(), &stopped), LUMICE_OK);
  EXPECT_EQ(stopped.status, LUMICE_ANALYZE_BOUNDARY_CANCELLED);
  EXPECT_EQ(stopped.piece_count, 0);
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), trace.get(), selected, density.get(), nullptr, control, &r),
            LUMICE_OK);
  Result partial(r);
  r = nullptr;
  LUMICE_AnalyzeTirProfile view{};
  EXPECT_EQ(LUMICE_AnalyzeGetTirProfile(partial.get(), &view), LUMICE_OK);
  EXPECT_TRUE(view.stop_requested);
  EXPECT_EQ(view.node_count, 0);
  EXPECT_GT(view.arc.node_count, 1);
  LUMICE_AnalyzeControlDestroy(&control);
  LUMICE_AnalyzeBoundaryOptions options{};
  EXPECT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.max_evaluations = 7;
  auto budget = BoundaryTrace(path, m, 20, &options);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryTrace(budget.get(), &stopped), LUMICE_OK);
  EXPECT_EQ(stopped.status, LUMICE_ANALYZE_BOUNDARY_BUDGET);
  EXPECT_EQ(stopped.coverage.evaluations, 7);
  EXPECT_EQ(stopped.options.max_evaluations, 7);
  const auto sun = Sun();
  LUMICE_AnalyzeProfileOptions invalid_options{};
  EXPECT_EQ(LUMICE_AnalyzeProfileDefaults(&invalid_options), LUMICE_OK);
  invalid_options.rank_relative_tolerance = 1;
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), trace.get(), selected, density.get(), &invalid_options,
                                               nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), trace.get(), info.piece_count, density.get(), nullptr,
                                               nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(nullptr, trace.get(), selected, density.get(), nullptr, nullptr, &r),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeTraceCorridorBoundariesControlled(nullptr, sun.data(), &m, nullptr, nullptr, &r),
            LUMICE_ERR_NULL_ARG);
  auto* live = trace.get();
  EXPECT_EQ(LUMICE_AnalyzeTraceCorridorBoundariesControlled(path.get(), sun.data(), &m, nullptr, nullptr, &live),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(live, trace.get());
  options.grid_n = 2;
  EXPECT_EQ(LUMICE_AnalyzeTraceCorridorBoundariesControlled(path.get(), sun.data(), &m, &options, nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeBoundaryDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryTrace(nullptr, &stopped), LUMICE_ERR_NULL_ARG);
  LUMICE_AnalyzeBoundaryArc arc{};
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(trace.get(), -1, &arc), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(trace.get(), info.piece_count, &arc), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeCurve curve{};
  EXPECT_EQ(LUMICE_AnalyzeGetCurve(trace.get(), 0, &curve), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeTraceInfo legacy{};
  EXPECT_EQ(LUMICE_AnalyzeGetTraceInfo(trace.get(), &legacy), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(
      LUMICE_AnalyzeProfile(path.get(), trace.get(), selected, density.get(), &m, sun.data(), nullptr, 0, nullptr, &r),
      LUMICE_ERR_INVALID_VALUE);
  const double mirror[] = { 1, 0, 0, 0, -1, 0, 0, 0, 1 };
  int compatible = -1;
  EXPECT_EQ(LUMICE_AnalyzeMirrorResult(trace.get(), &m, sun.data(), mirror, &compatible, &r), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(compatible, 0);
  EXPECT_EQ(r, nullptr);
  EXPECT_EQ(LUMICE_AnalyzeGetTirProfile(trace.get(), &view), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryTrace(partial.get(), &stopped), LUMICE_ERR_INVALID_VALUE);
  auto equivalent_path = MakePath({ 3, 5, 1, 7 });
  EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(equivalent_path.get(), trace.get(), selected, density.get(), nullptr,
                                               nullptr, &r),
            LUMICE_OK);
  Result profile(r);
  ASSERT_EQ(LUMICE_AnalyzeGetTirProfile(r, &view), LUMICE_OK);
  ASSERT_GT(view.node_count, 1);
  const auto* interfaces = view.nodes[0].optics.interfaces;
  const auto* poses = view.arc.nodes;
  const double factor = interfaces[0].factor, q = poses[0].q[0];
  trace.reset();
  path.reset();
  equivalent_path.reset();
  density.reset();
  EXPECT_DOUBLE_EQ(interfaces[0].factor, factor);
  EXPECT_DOUBLE_EQ(poses[0].q[0], q);
  LUMICE_AnalyzeTirProfile again{};
  EXPECT_EQ(LUMICE_AnalyzeGetTirProfile(profile.get(), &again), LUMICE_OK);
  EXPECT_EQ(again.arc.nodes, poses);
  EXPECT_EQ(again.nodes[0].optics.interfaces, interfaces);
}

TEST(AnalyzeCapi, BoundaryLowitzClippedPiecesAndStationaryProjection) {
  LUMICE_AnalyzeBoundaryOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeBoundaryDefaults(&options), LUMICE_OK);
  options.grid_n = 72;
  auto path = MakePath({ 3, 5, 1, 7 });
  auto lowitz = BoundaryTrace(path, BoundaryManifold(4, 17 * kPi / 180), 20, &options);
  LUMICE_AnalyzeBoundaryTrace info{};
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(lowitz.get(), &info), LUMICE_OK);
  EXPECT_GT(info.piece_count, 0);
  EXPECT_EQ(info.free_axes[0], 0);
  EXPECT_EQ(info.free_axes[1], 1);
  auto stationary_path = MakePath({ 3, 6 }, kN, .3);
  auto stationary = BoundaryTrace(stationary_path, BoundaryManifold(), 20, &options);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(stationary.get(), &info), LUMICE_OK);
  EXPECT_GT(info.piece_count, 0);
  int stationary_nodes = 0;
  for (int i = 0; i < info.piece_count; ++i) {
    LUMICE_AnalyzeBoundaryArc arc{};
    EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(stationary.get(), i, &arc), LUMICE_OK);
    for (int j = 0; j < arc.node_count; ++j) {
      EXPECT_LT(std::abs(arc.nodes[j].sky_jacobian), 1e-12);
      EXPECT_LT(arc.nodes[j].geometry.sky_speed, 1e-12);
      ++stationary_nodes;
    }
  }
  EXPECT_GT(stationary_nodes, 20);
  auto clipped_path = MakePath({ 1, 3, 2 }, kN, 2);
  auto tilted = BoundaryManifold();
  tilted.axes[1].value = 50 * kPi / 180;
  auto clipped = BoundaryTrace(clipped_path, tilted, 70, &options);
  ASSERT_EQ(LUMICE_AnalyzeGetBoundaryTrace(clipped.get(), &info), LUMICE_OK);
  int same_branch_pieces = 0, clipped_ends = 0;
  std::vector<LUMICE_AnalyzeBoundaryArc> arcs;
  for (int i = 0; i < info.piece_count; ++i) {
    LUMICE_AnalyzeBoundaryArc arc{};
    EXPECT_EQ(LUMICE_AnalyzeGetBoundaryArc(clipped.get(), i, &arc), LUMICE_OK);
    if (arc.kind != LUMICE_ANALYZE_INTERNAL_TIR) {
      continue;
    }
    clipped_ends += arc.ends[0] == LUMICE_ANALYZE_BOUNDARY_CORRIDOR;
    clipped_ends += arc.ends[1] == LUMICE_ANALYZE_BOUNDARY_CORRIDOR;
    for (const auto& prior : arcs) {
      if (prior.branch == arc.branch) {
        EXPECT_NE(prior.piece_index, arc.piece_index);
        ++same_branch_pieces;
      }
    }
    arcs.push_back(arc);
  }
  EXPECT_GT(clipped_ends, 0);
  EXPECT_GT(same_branch_pieces, 0);
}

TEST(AnalyzeCapi, LampOutlineOwnedViewsControlsKindsAndIndexedReads) {
  static_assert(LUMICE_API_VERSION >= 508);
  static_assert(LUMICE_ANALYZE_MAX_FACES == 64);
  auto path = MakePath();
  auto m = BoundaryManifold();
  const auto lamp = Sun(10);
  LUMICE_AnalyzeLampOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeLampDefaults(&options), LUMICE_OK);
  EXPECT_EQ(LUMICE_AnalyzeLampDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  options.grid_n = 64;
  LUMICE_AnalyzeResult* r = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, &options, nullptr, &r), LUMICE_OK);
  Result result(r);
  LUMICE_AnalyzeLampOutline info{};
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(result.get(), &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  ASSERT_GT(info.line_count, 0);
  EXPECT_FALSE(info.collapsed);
  EXPECT_EQ(info.globally_complete, 0);
  EXPECT_EQ(info.max_distance_ratio, 1000);
  EXPECT_LE(info.evaluations, options.max_evaluations);
  LUMICE_AnalyzeLampLine line{};
  ASSERT_EQ(LUMICE_AnalyzeGetLampLine(result.get(), 0, &line), LUMICE_OK);
  ASSERT_GT(line.node_count, 1);
  const auto* nodes = line.nodes;
  const double distance = nodes[0].distance;
  EXPECT_EQ(LUMICE_AnalyzeGetLampLine(result.get(), -1, &line), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(line.nodes, nullptr);
  EXPECT_EQ(LUMICE_AnalyzeGetLampLine(result.get(), info.line_count, &line), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetLampLine(result.get(), 0, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeGetLampOutline(nullptr, &info), LUMICE_ERR_NULL_ARG);
  LUMICE_AnalyzeBoundaryTrace boundary{};
  EXPECT_EQ(LUMICE_AnalyzeGetBoundaryTrace(result.get(), &boundary), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeFiberInfo fiber{};
  EXPECT_EQ(LUMICE_AnalyzeGetFiberInfo(result.get(), &fiber), LUMICE_ERR_INVALID_VALUE);
  auto other = BoundaryTrace(path, m);
  EXPECT_EQ(LUMICE_AnalyzeGetLampOutline(other.get(), &info), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeGetLampLine(other.get(), 0, &line), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, &options, nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, result.get());
  r = nullptr;
  LUMICE_AnalyzeControl* control = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  LUMICE_AnalyzeControlCancel(control);
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, nullptr, control, &r), LUMICE_OK);
  Result cancelled(r);
  LUMICE_AnalyzeControlDestroy(&control);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(cancelled.get(), &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_CANCELLED);
  EXPECT_EQ(info.evaluations, 0);
  EXPECT_EQ(info.line_count, 0);
  r = nullptr;
  options.max_evaluations = 1;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, &options, nullptr, &r), LUMICE_OK);
  Result budget(r);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(budget.get(), &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_BUDGET);
  EXPECT_EQ(info.evaluations, 1);
  path.reset();
  other.reset();
  cancelled.reset();
  budget.reset();
  EXPECT_DOUBLE_EQ(nodes[0].distance, distance);
  ASSERT_EQ(LUMICE_AnalyzeGetLampLine(result.get(), 0, &line), LUMICE_OK);
  EXPECT_EQ(nodes, line.nodes);
  result.reset();
  r = nullptr;
  LUMICE_AnalyzeResultDestroy(&r);
  EXPECT_EQ(r, nullptr);
}

TEST(AnalyzeCapi, LampRefinementAndDegeneratePlacementRegressions) {
  auto path = MakePath({ 3, 1, 5, 8 });
  auto m = BoundaryManifold();
  const double lamp[]{ std::cos(.2), 0, std::sin(.2) };
  LUMICE_AnalyzeLampOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeLampDefaults(&options), LUMICE_OK);
  options.max_step = .05;
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp, &m, &options, nullptr, &raw), LUMICE_OK);
  Result result(raw);
  LUMICE_AnalyzeLampOutline info{};
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
  ASSERT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  ASSERT_GT(info.line_count, 0);
  size_t invalid = 0, nodes = 0;
  double max_gap = 0;
  for (int i = 0; i < info.line_count; ++i) {
    LUMICE_AnalyzeLampLine line{};
    EXPECT_EQ(LUMICE_AnalyzeGetLampLine(raw, i, &line), LUMICE_OK);
    for (int k = 0; k < line.node_count; ++k) {
      ++nodes;
      LUMICE_AnalyzeFieldSample optical{};
      EXPECT_EQ(LUMICE_AnalyzePathEvaluateU(path.get(), line.nodes[k].u, &optical, nullptr), LUMICE_OK);
      invalid += optical.v_p != 1;
      if (k > 0) {
        max_gap = std::max(max_gap, lumice::analytic::so3::AngleBetween(line.nodes[k - 1].sky, line.nodes[k].sky));
      }
    }
  }
  EXPECT_GT(nodes, 100u);
  EXPECT_EQ(invalid, 0u);
  EXPECT_LE(max_gap, options.max_sky_step * (1 + 1e-12));
  auto slab = MakePath({ 3, 1, 6 });
  const double horizontal[]{ 1, 0, 0 };
  raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(slab.get(), horizontal, &m, nullptr, nullptr, &raw), LUMICE_OK);
  Result continuum(raw);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(info.line_count, 0);
  EXPECT_GT(info.placement_continua, 0);
  EXPECT_GT(info.unresolved, 0);
  EXPECT_LT(info.evaluations, 1000000);
  auto direct = MakePath();
  raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(direct.get(), horizontal, &m, &options, nullptr, &raw), LUMICE_OK);
  Result arcs(raw);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  int entries = 0;
  for (int i = 0; i < info.line_count; ++i) {
    LUMICE_AnalyzeLampLine line{};
    EXPECT_EQ(LUMICE_AnalyzeGetLampLine(raw, i, &line), LUMICE_OK);
    entries += line.kind == LUMICE_ANALYZE_LAMP_ENTRY_GRAZING;
  }
  EXPECT_EQ(entries, 2);
}

TEST(AnalyzeCapi, LampRotatedAxialLowitzSlabsKeepEveryPoseAndPlacementValid) {
  // Side normals use sqrt(3)/2; Lowitz uses sin/cos of the pinned roll.
  // Their independently rounded components must still describe the same axis.
  for (int face : { 4, 5 }) {
    auto path = MakePath({ 1, face, 2 });
    const double sign = face == 4 ? 1 : -1;
    const double axis[]{ sign * .5, std::sqrt(3.) / 2, 0 };
    const auto m = BoundaryManifold(4, sign * kPi / 6);
    for (double altitude : { .2, -.2 }) {
      const double lamp[]{ std::cos(altitude), 0, std::sin(altitude) };
      int prefix_budget = 0;
      for (int budget : { 4000000, 150000, 0 }) {
        LUMICE_AnalyzeLampOptions options{};
        EXPECT_EQ(LUMICE_AnalyzeLampDefaults(&options), LUMICE_OK);
        options.max_evaluations = budget == 0 ? prefix_budget : budget;
        LUMICE_AnalyzeResult* raw = nullptr;
        EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp, &m, &options, nullptr, &raw), LUMICE_OK);
        Result result(raw);
        LUMICE_AnalyzeLampOutline info{};
        EXPECT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
        EXPECT_LE(info.evaluations, options.max_evaluations);
        EXPECT_TRUE(info.status == LUMICE_ANALYZE_BOUNDARY_SAMPLED || info.status == LUMICE_ANALYZE_BOUNDARY_BUDGET);
        if (budget == 0) {
          EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_BUDGET);
          EXPECT_EQ(info.evaluations, prefix_budget);
        }
        if (budget == 4000000) {
          EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
          EXPECT_GT(info.unresolved, 0);
          // Derive a real prefix budget from this context's work, rather than
          // relying on an architecture-specific continuation evaluation count.
          prefix_budget = info.evaluations - 1;
        }
        int nodes = 0, tir_lines = 0;
        double pose_error = 0, closure_error = 0, orthogonal_error = 0, optical_error = 0;
        for (int i = 0; i < info.line_count; ++i) {
          LUMICE_AnalyzeLampLine line{};
          EXPECT_EQ(LUMICE_AnalyzeGetLampLine(raw, i, &line), LUMICE_OK);
          tir_lines += line.kind == LUMICE_ANALYZE_LAMP_INTERNAL_TIR;
          for (int k = 0; k < line.node_count; ++k) {
            const auto& n = line.nodes[k];
            pose_error = std::max(pose_error, std::fabs(lumice::analytic::so3::Dot3(axis, n.pose + 6)));
            // The basal entry/exit Snell pair cancels around the side reflection:
            // v=(I-2*axis*axis^T)u. This oracle uses no path evaluator.
            const double axial = lumice::analytic::so3::Dot3(axis, n.u);
            double v[3];
            for (int j = 0; j < 3; ++j) {
              v[j] = n.u[j] - 2 * axial * axis[j];
            }
            double incident[3], position[3], displacement[3];
            for (int row = 0; row < 3; ++row) {
              optical_error =
                  std::max(optical_error, std::fabs(lumice::analytic::so3::Dot3(n.pose + 3 * row, v) - n.sky[row]));
              incident[row] = lumice::analytic::so3::Dot3(n.pose + 3 * row, n.u);
              position[row] = n.distance * n.sky[row];
              displacement[row] = lamp[row] - position[row];
              for (int col = 0; col < 3; ++col) {
                const double dot = lumice::analytic::so3::Dot3(n.pose + 3 * row, n.pose + 3 * col);
                orthogonal_error = std::max(orthogonal_error, std::fabs(dot - (row == col ? 1. : 0.)));
              }
            }
            const double distance = lumice::analytic::so3::Norm3(displacement);
            EXPECT_TRUE(std::isfinite(distance));
            double residual[3];
            for (int j = 0; j < 3; ++j) {
              residual[j] = position[j] + distance * incident[j] - lamp[j];
            }
            closure_error = std::max(closure_error, lumice::analytic::so3::Norm3(residual));
            EXPECT_GT(n.distance, 0);
            EXPECT_LT(n.distance, info.max_distance_ratio);
            ++nodes;
          }
        }
        std::printf(
            "LAMP_ROTATED_AXIAL face=%d altitude=%.17g budget=%d status=%d evaluations=%d lines=%d "
            "nodes=%d tir=%d pose_error=%.17g closure_error=%.17g orthogonal_error=%.17g optical_error=%.17g\n",
            face, altitude, options.max_evaluations, info.status, info.evaluations, info.line_count, nodes, tir_lines,
            pose_error, closure_error, orthogonal_error, optical_error);
        EXPECT_EQ(tir_lines, 0);
        EXPECT_GT(nodes, 100);
        EXPECT_LT(pose_error, 2e-12);
        EXPECT_LT(orthogonal_error, 2e-12);
        EXPECT_LT(optical_error, 2e-12);
        EXPECT_LT(closure_error, 2e-10);
      }
    }
  }
}

TEST(AnalyzeCapi, LampTinySignedHeightIsContinuousWithoutRepeatedPhysicalNodes) {
  auto path = MakePath();
  const auto m = BoundaryManifold();
  int baseline_lines = 0, baseline_nodes = 0;
  for (double height : { 0., 1e-20, -1e-20, 1e-150, -1e-150 }) {
    const double lamp[]{ 1, 0, height };
    LUMICE_AnalyzeResult* raw = nullptr;
    EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp, &m, nullptr, nullptr, &raw), LUMICE_OK);
    Result result(raw);
    LUMICE_AnalyzeLampOutline info{};
    EXPECT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
    EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
    std::set<std::vector<double>> physical_nodes;
    int nodes = 0, duplicates = 0;
    for (int i = 0; i < info.line_count; ++i) {
      LUMICE_AnalyzeLampLine line{};
      EXPECT_EQ(LUMICE_AnalyzeGetLampLine(raw, i, &line), LUMICE_OK);
      for (int k = 0; k < line.node_count; ++k) {
        const auto& n = line.nodes[k];
        std::vector<double> key{ static_cast<double>(line.kind), n.distance };
        key.insert(key.end(), n.sky, n.sky + 3);
        key.insert(key.end(), n.u, n.u + 3);
        key.insert(key.end(), n.pose, n.pose + 9);
        duplicates += !physical_nodes.insert(key).second;
        ++nodes;
      }
    }
    std::printf("LAMP_TINY_HEIGHT h=%.17g lines=%d nodes=%d repeated=%d\n", height, info.line_count, nodes, duplicates);
    EXPECT_EQ(duplicates, 0);
    if (height == 0) {
      baseline_lines = info.line_count;
      baseline_nodes = nodes;
    }
    EXPECT_GT(nodes, 100);
    EXPECT_LE(info.line_count, baseline_lines + 2);
    EXPECT_LE(std::abs(nodes - baseline_nodes), 10);
  }
}

TEST(AnalyzeCapi, LampNearPoleConesSurviveTheManifoldBridge) {
  auto path = MakePath({ 3, 1, 5, 8 });
  const double lamp[]{ 1, 0, 0 };
  for (double zenith : { 5e-9, kPi - 5e-9 }) {
    auto m = BoundaryManifold();
    m.axes[1].value = zenith;
    LUMICE_AnalyzeResult* raw = nullptr;
    EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp, &m, nullptr, nullptr, &raw), LUMICE_OK);
    Result result(raw);
    LUMICE_AnalyzeLampOutline info{};
    EXPECT_EQ(LUMICE_AnalyzeGetLampOutline(raw, &info), LUMICE_OK);
    EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
    EXPECT_GT(info.line_count, 0);
    double error = 0;
    for (int i = 0; i < info.line_count; ++i) {
      LUMICE_AnalyzeLampLine line{};
      EXPECT_EQ(LUMICE_AnalyzeGetLampLine(raw, i, &line), LUMICE_OK);
      for (int k = 0; k < line.node_count; ++k) {
        error = std::max(
            error, std::fabs(std::hypot(line.nodes[k].pose[6], line.nodes[k].pose[7]) - std::fabs(std::sin(zenith))));
      }
    }
    EXPECT_LT(error, 1e-22);
  }
}

TEST(AnalyzeCapi, LampUnsupportedEmptyCollapsedAndSixtyFourHitPathsAreDistinct) {
  auto path = MakePath();
  auto m = BoundaryManifold();
  const auto lamp = Sun(10);
  LUMICE_AnalyzeResult* r = nullptr;
  auto query = [&](const Path& p, const LUMICE_AnalyzeManifold& law) {
    return LUMICE_AnalyzeTraceLampOutlineControlled(p.get(), lamp.data(), &law, nullptr, nullptr, &r);
  };
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(nullptr, lamp.data(), &m, nullptr, nullptr, &r),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), nullptr, &m, nullptr, nullptr, &r),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), nullptr, nullptr, nullptr, &r),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, nullptr, nullptr, nullptr),
            LUMICE_ERR_NULL_ARG);
  const double vertical[]{ 0, 0, -1 }, invalid[]{ 2, 0, 0 };
  for (const auto* direction : { vertical, invalid }) {
    EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), direction, &m, nullptr, nullptr, &r),
              LUMICE_ERR_INVALID_VALUE);
  }
  auto one = MakePath({ 3 });
  EXPECT_EQ(query(one, m), LUMICE_ERR_INVALID_VALUE);
  auto partial = m;
  partial.axes[2].max_val = 1;
  EXPECT_EQ(query(path, partial), LUMICE_ERR_INVALID_VALUE);
  LUMICE_AnalyzeManifold random{};
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(0, 0, &random), LUMICE_OK);
  EXPECT_EQ(query(path, random), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, nullptr);
  LUMICE_AnalyzeLampOptions invalid_options{};
  ASSERT_EQ(LUMICE_AnalyzeLampDefaults(&invalid_options), LUMICE_OK);
  for (int grid : { 7, 513 }) {
    invalid_options.grid_n = grid;
    EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, &invalid_options, nullptr, &r),
              LUMICE_ERR_INVALID_VALUE);
  }
  ASSERT_EQ(LUMICE_AnalyzeLampDefaults(&invalid_options), LUMICE_OK);
  invalid_options.max_evaluations = 0;
  EXPECT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), lamp.data(), &m, &invalid_options, nullptr, &r),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(r, nullptr);
  auto straight = MakePath({ 1, 2 });
  ASSERT_EQ(query(straight, m), LUMICE_OK);
  Result collapsed(r);
  LUMICE_AnalyzeLampOutline info{};
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(r, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_TRUE(info.collapsed);
  EXPECT_EQ(info.line_count, 0);
  r = nullptr;
  auto dark = MakePath({ 3, 5, 6, 8 });
  ASSERT_EQ(query(dark, BoundaryManifold(3)), LUMICE_OK);
  Result empty(r);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(r, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_FALSE(info.collapsed);
  EXPECT_EQ(info.line_count, 0);
  r = nullptr;
  std::array<int, 64> faces{};
  for (size_t i = 0; i < faces.size(); ++i) {
    faces[i] = i % 2 == 0 ? 1 : 2;
  }
  auto crystal = Prism();
  LUMICE_AnalyzePath* raw_path = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&crystal, faces.data(), 64, kN, &raw_path), LUMICE_OK);
  Path long_path(raw_path);
  LUMICE_AnalyzeLampOptions bounded{};
  ASSERT_EQ(LUMICE_AnalyzeLampDefaults(&bounded), LUMICE_OK);
  bounded.max_evaluations = 8;
  ASSERT_EQ(LUMICE_AnalyzeTraceLampOutlineControlled(long_path.get(), lamp.data(), &m, &bounded, nullptr, &r),
            LUMICE_OK);
  Result long_result(r);
  ASSERT_EQ(LUMICE_AnalyzeGetLampOutline(r, &info), LUMICE_OK);
  EXPECT_EQ(info.status, LUMICE_ANALYZE_BOUNDARY_BUDGET);
  EXPECT_EQ(info.evaluations, 8);
}

}  // namespace
