#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

#include "analytic/caustic_continuation.hpp"
#include "analytic/curve_profile.hpp"
#include "analytic/jet2.hpp"
#include "analytic/path_chain.hpp"
#include "core/optics.hpp"

namespace lumice::analytic {
namespace {

constexpr double kRad = math::kDegreeToRadD;
constexpr double kFactorTolerance = 2e-11;

CrystalShape Prism(double height = 1.0) {
  CrystalShape shape;
  shape.height = height;
  std::fill_n(shape.face_distance, 6, 1.0);
  return shape;
}

struct Fixture {
  CrystalShape shape;
  FaceNormalTable normals;
  FacePolygonTable polygons;
  std::vector<int> slots;
  PathIntrinsic path;
  double sun[3];

  Fixture(std::vector<int> faces = { 3, 5 }, double height = 1.0, double altitude = 20.0,
          double n = IceRefractiveIndex::Get(550.0))
      : shape(Prism(height)), slots(faces.size()), path(shape, faces, n) {
    EXPECT_EQ(BuildFaceNormals(shape, &normals, &polygons), Status::kOk);
    EXPECT_EQ(ResolveFaceSequence(normals, faces.data(), static_cast<int>(faces.size()), slots.data()), Status::kOk);
    AltAzDegToSky(altitude, 0.0, sun);
  }

  PoseCurveNode Node(double az, double zenith, double roll) const {
    PoseCurveNode node;
    const double param[3] = { az * kRad, zenith * kRad, roll * kRad };
    std::copy_n(param, 3, node.param);
    EulerPose(param[0], param[1], param[2], node.pose);
    WorldToBody(node.pose, sun, node.u);
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    double outgoing[3];
    if (TracePathChain(normals, slots.data(), static_cast<int>(slots.size()), path.field().RefractiveIndex(), incident,
                       node.pose, outgoing, nullptr, nullptr)) {
      for (int i = 0; i < 3; ++i) {
        node.sky[i] = -outgoing[i];
      }
    } else {
      node.sky[2] = 1.0;
    }
    return node;
  }
};

AxisPoseDensity Density(bool non_gaussian = false) {
  AxisDistribution law;
  law.latitude_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  law.azimuth_dist = { non_gaussian ? DistributionType::kLaplacian : DistributionType::kUniform, 270.0f,
                       non_gaussian ? 12.0f : 360.0f };
  law.roll_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  return AxisPoseDensity(law);
}

AxisPoseDensity ColumnDensity() {
  AxisDistribution law;
  law.latitude_dist = { DistributionType::kGaussian, 0.0f, 1.0f };
  law.azimuth_dist = law.roll_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  return AxisPoseDensity(law);
}

// Direct authority comparison in world coordinates, independent of the profile's u/identity
// optical route. A finite corridor and all interface coefficients are checked, not only a product.
void CheckNode(const Fixture& f, const PoseCurveNode& node, const CurveProfileNode& value,
               const AxisPoseDensity& density) {
  ASSERT_TRUE(value.context_valid);
  std::array<double, 9> rotation;
  std::copy_n(node.pose, 9, rotation.begin());
  const auto rho = density.Evaluate(rotation), log_rho = density.LogDensity(rotation);
  EXPECT_EQ(value.rho.flags, rho.flags);
  EXPECT_EQ(value.log_rho.flags, log_rho.flags);
  if (std::isfinite(log_rho.value)) {
    EXPECT_NEAR(value.log_rho.value, log_rho.value, kFactorTolerance);
  } else if (std::isnan(log_rho.value)) {
    EXPECT_TRUE(std::isnan(value.log_rho.value));
  } else {
    EXPECT_EQ(value.log_rho.value, log_rho.value);
  }
  if (std::isfinite(rho.value)) {
    EXPECT_NEAR(value.rho.value, rho.value, kFactorTolerance * std::max(1.0, rho.value));
  } else {
    EXPECT_TRUE(std::isnan(value.rho.value));
  }
  const auto sample = f.path.EvaluateU(node.u);
  EXPECT_EQ(value.main.valid, sample.v_p);
  EXPECT_NEAR(value.main.transmission, sample.t_p, kFactorTolerance);
  const auto area = f.path.EvaluateAreaU(node.u);
  EXPECT_EQ(value.main.area.status, area.status);
  EXPECT_NEAR(value.main.area.value, area.value, kFactorTolerance);
  Corridor corridor(f.normals, f.polygons, f.slots.data(), static_cast<int>(f.slots.size()));
  const double incident_body[3] = { -node.u[0], -node.u[1], -node.u[2] };
  const auto direct_area = corridor.Evaluate(incident_body, f.path.field().RefractiveIndex());
  EXPECT_NEAR(value.main.area.value, direct_area.value, kFactorTolerance);
  const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
  double directions[3 * (kMaxFaceCount + 1)], factors[kMaxFaceCount];
  PathOutputs detail{};
  detail.segment_directions = directions;
  detail.interface_transmittances = factors;
  const bool valid = EvaluatePath(f.normals, f.slots.data(), static_cast<int>(f.slots.size()),
                                  f.path.field().RefractiveIndex(), incident, node.pose, &detail);
  EXPECT_EQ(value.main.valid, valid);
  if (valid) {
    bool ill_conditioned = value.main.grazing_accuracy_note;
    for (size_t i = 1; i + 1 < f.slots.size(); ++i) {
      ill_conditioned = ill_conditioned ||
                        std::abs(value.main.interfaces[i].discriminant) < CurveProfileOptions{}.grazing_discriminant;
    }
    if (!ill_conditioned) {
      EXPECT_NEAR(value.main.transmission, detail.fresnel_transmission, kFactorTolerance);
    }
    EXPECT_GE(value.main.transmission, 0.0);
    EXPECT_LE(value.main.transmission, 1.0);
    for (size_t i = 0; i < f.slots.size(); ++i) {
      EXPECT_TRUE(value.main.interfaces[i].factor_available);
      if (ill_conditioned) {
        // At Snell cliffs / internal TIR corners, two rotation evaluation routes differ
        // in d by roundoff; sqrt(d) degrades coefficient accuracy. The same-u authority
        // checks above still verify composition; cross-route checks here stay bounded.
        EXPECT_GE(value.main.interfaces[i].factor, 0.0);
        EXPECT_LE(value.main.interfaces[i].factor, 1.0);
      } else {
        EXPECT_NEAR(value.main.interfaces[i].factor, factors[i], kFactorTolerance);
      }
    }
  }
}

void CheckCurves(const Fixture& f, const CausticTraceResult& trace, const PoseManifold& manifold,
                 const AxisPoseDensity& density) {
  ASSERT_FALSE(trace.curves.empty());
  for (const auto& curve : trace.curves) {
    const auto profile = EvaluateCurveProfile(curve, f.path, density, manifold, f.sun);
    if (profile.nodes.size() != curve.nodes.size()) {
      ADD_FAILURE() << "Profile node count differs from curve";
      continue;
    }
    EXPECT_EQ(profile.coverage.budget_truncated, curve.coverage.budget_truncated);
    for (size_t i = 0; i < curve.nodes.size(); ++i) {
      CheckNode(f, curve.nodes[i], profile.nodes[i], density);
    }
  }
}

TEST(CurveProfile, GoalOneColumnApexCliffAndLowitzBranchAnchors) {
  const auto density = Density();
  for (double altitude : { 15.0, 20.0 }) {
    const Fixture f({ 3, 5 }, 1.0, altitude);
    for (const auto& manifold : { PoseManifold::Column(), PoseManifold::Lowitz() }) {
      const auto trace =
          TraceCausticLocus(f.normals, f.slots.data(), 2, f.path.field().RefractiveIndex(), f.sun, manifold);
      CheckCurves(f, trace, manifold, density);
      bool apex = false, cliff_tail = false, near_sun = false;
      for (const auto& curve : trace.curves) {
        for (const auto& node : curve.nodes) {
          double alt, az;
          SkyToAltAzDeg(node.sky, &alt, &az);
          if (manifold.axes[1].free) {
            near_sun = near_sun || (std::abs(az) > 25.0 && std::abs(alt - altitude) < 2.0);
          } else {
            const double expected =
                altitude + (2.0 * std::asin(f.path.field().RefractiveIndex() / 2.0) - math::kPiD / 3.0) / kRad;
            apex = apex || (std::abs(az) < 1.0 && std::abs(alt - expected) < 0.02);
            cliff_tail = cliff_tail || (std::abs(az) > 45.0 && alt < altitude && alt > 0.0);
          }
        }
      }
      if (manifold.axes[1].free) {
        EXPECT_TRUE(near_sun);
      } else {
        EXPECT_TRUE(apex);
        EXPECT_TRUE(cliff_tail);
      }
    }
  }
}

TEST(CurveProfile, MirrorCollapseParryNonGaussianNarrowCorridorAndTirTruncation) {
  const auto density = Density(true);
  const Fixture standard;
  PoseManifold mirror = PoseManifold::Column();
  mirror.axes[0] = PoseAxis::FreeDeg(25.713648, 25.913648);
  mirror.axes[2] = PoseAxis::FreeDeg(119.9, 120.1);
  const auto collapsed = TraceCausticLocus(standard.normals, standard.slots.data(), 2,
                                           standard.path.field().RefractiveIndex(), standard.sun, mirror);
  CheckCurves(standard, collapsed, mirror, density);
  bool midpoint = false;
  for (const auto& curve : collapsed.curves) {
    for (const auto& node : curve.nodes) {
      double alt, az;
      SkyToAltAzDeg(node.sky, &alt, &az);
      midpoint = midpoint || (std::abs(alt + 20.0) < 1e-6 && std::abs(az) < 1e-6);
    }
  }
  EXPECT_TRUE(midpoint);
  for (double height : { 1.0, 0.0001 }) {
    const Fixture f({ 3, 5 }, height);
    Corridor corridor(f.normals, f.polygons, f.slots.data(), 2);
    const auto trace = TraceFamily1D(f.normals, f.slots.data(), 2, f.path.field().RefractiveIndex(), f.sun,
                                     PoseManifold::Parry(), &corridor);
    CheckCurves(f, trace, PoseManifold::Parry(), density);
    if (height < 1.0) {
      int cutoffs = 0;
      for (const auto& curve : trace.curves) {
        for (const auto& event : curve.events) {
          cutoffs += event.kind == CurveEventKind::kCorridorCutoff ? 1 : 0;
        }
      }
      EXPECT_GE(cutoffs, 2);
    }
  }
  const Fixture tir({ 3, 1, 6 }, 0.8);
  Corridor corridor(tir.normals, tir.polygons, tir.slots.data(), 3);
  Family1DParams params;
  params.max_nodes_per_branch = 25;
  const auto truncated = TraceFamily1D(tir.normals, tir.slots.data(), 3, tir.path.field().RefractiveIndex(), tir.sun,
                                       PoseManifold::Parry(), &corridor, params);
  CheckCurves(tir, truncated, PoseManifold::Parry(), density);
  EXPECT_TRUE(truncated.coverage.budget_truncated);
}

TEST(CurveProfile, PointImageFoldIsInapplicableAndCuspCurvatureIsNotInverted) {
  for (const auto& faces : { std::vector<int>{ 3, 5, 1, 7 }, { 3, 1, 5, 7 }, { 1, 3, 4, 2 } }) {
    const Fixture f(faces, 2.0, 20.0, 1.31);
    const bool family = faces.front() == 1;
    const auto manifold = family ? PoseManifold::Plate() : PoseManifold::Column();
    CausticContinuationParams params;
    params.residual_tol = 1e-14;  // Separate constant-image segments from endpoint projection noise.
    const auto trace = family ? TraceFamily1D(f.normals, f.slots.data(), 4, 1.31, f.sun, manifold) :
                                TraceCausticLocus(f.normals, f.slots.data(), 4, 1.31, f.sun, manifold, nullptr, params);
    EXPECT_FALSE(trace.curves.empty());
    for (const auto& curve : trace.curves) {
      const auto profile = EvaluateCurveProfile(curve, f.path, ColumnDensity(), manifold, f.sun);
      for (const auto& node : profile.nodes) {
        EXPECT_EQ(node.geometry.status, ProfileGeometryStatus::kNotApplicable);
        EXPECT_TRUE(std::isnan(node.geometry.fold_concentration));
        EXPECT_TRUE(std::isnan(node.geometry.inverse_normal_jacobian));
        EXPECT_TRUE(std::isnan(node.geometry.lateral_beta));
        EXPECT_TRUE(node.context_valid && node.main.valid);
        EXPECT_TRUE(family || std::isfinite(node.rho.value));  // Plate's Euler-pole density is unavailable.
        EXPECT_TRUE(std::isfinite(node.main.area.value));
        EXPECT_TRUE(std::isfinite(node.main.transmission));
      }
    }
  }
  const Fixture f;
  PoseCurve cusp;
  cusp.kind = PoseCurveKind::kCaustic2D;
  cusp.nodes.push_back(f.Node(197.81628321, 13.831146705, 0));
  cusp.segments.push_back({ 0, 0, CurveSegmentKind::kArc, true });
  const auto geometry = EvaluateCurveProfile(cusp, f.path, Density(), PoseManifold::Lowitz(), f.sun).nodes[0].geometry;
  EXPECT_EQ(geometry.status, ProfileGeometryStatus::kDegenerate);
  EXPECT_LE(std::abs(geometry.lateral_beta), 1e-9 * std::max(1.0, geometry.sigma1));
  EXPECT_TRUE(std::isnan(geometry.fold_concentration));
}

TEST(CurveProfile, DirectJet2FoldCoefficientAndSameSeedCausticDispersion) {
  const Fixture f;
  const auto manifold = PoseManifold::Column();
  const auto traced =
      TraceCausticLocus(f.normals, f.slots.data(), 2, f.path.field().RefractiveIndex(), f.sun, manifold);
  PoseCurveNode apex;
  double best = std::numeric_limits<double>::infinity();
  int checked = 0;
  for (const auto& curve : traced.curves) {
    const auto profile = EvaluateCurveProfile(curve, f.path, Density(), manifold, f.sun);
    for (size_t index = 0; index < curve.nodes.size(); ++index) {
      const auto& node = curve.nodes[index];
      const auto& geometry = profile.nodes[index].geometry;
      if (geometry.status != ProfileGeometryStatus::kAvailable) {
        continue;
      }
      Jet2<2> pose[9];
      EulerPose(Jet2<2>::Variable(node.param[0], 0), Jet2<2>(node.param[1]), Jet2<2>::Variable(node.param[2], 1), pose);
      const Jet2<2> incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
      Jet2<2> outgoing[3];
      if (!TracePathChain(f.normals, f.slots.data(), 2, Jet2<2>(f.path.field().RefractiveIndex()), incident, pose,
                          outgoing, nullptr, nullptr)) {
        ADD_FAILURE() << "Tensor reference rejected an available caustic node";
        continue;
      }
      double a[3], b[3], x[3];
      for (int i = 0; i < 3; ++i) {
        a[i] = -outgoing[i].v[0];
        b[i] = -outgoing[i].v[1];
        x[i] = -outgoing[i].a;
      }
      const double aa = so3::Dot3(a, a), ab = so3::Dot3(a, b), bb = so3::Dot3(b, b);
      double kernel[2] = { ab, -aa };
      const double* image = a;
      if (bb > aa) {
        kernel[0] = bb;
        kernel[1] = -ab;
        image = b;
      }
      const double norm = std::hypot(kernel[0], kernel[1]);
      if (!(norm > 0.0)) {
        ADD_FAILURE() << "Reference kernel is degenerate";
        continue;
      }
      kernel[0] /= norm;
      kernel[1] /= norm;
      double normal[3];
      so3::Cross3(x, image, normal);
      const double normal_norm = so3::Norm3(normal);
      double beta = 0.0;
      for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 2; ++j) {
          for (int k = 0; k < 2; ++k) {
            beta -= 0.5 * normal[i] / normal_norm * outgoing[i].h[j][k] * kernel[j] * kernel[k];
          }
        }
      }
      // Tensor reference, not a singular-integrand contract. Avoid cliff-conditioned pointwise
      // comparisons: the separate optical anchor test still exercises every cliff-tail node.
      const auto sample = f.path.EvaluateU(node.u);
      if (sample.margins[3] > 1e-2 && std::abs(beta) > 1e-4) {
        EXPECT_NEAR(std::abs(geometry.lateral_beta) / std::abs(beta), 1.0, 2e-7);
        EXPECT_NEAR(geometry.fold_concentration * geometry.sigma1 * std::sqrt(std::abs(beta)), 1.0, 2e-7);
        ++checked;
      }
      double alt, az;
      SkyToAltAzDeg(node.sky, &alt, &az);
      if (alt > 40.0 && std::abs(az) < best) {
        best = std::abs(az);
        apex = node;
      }
    }
  }
  ASSERT_GT(checked, 10);
  ASSERT_LT(best, 1.0);
  const PathIntrinsic red(f.shape, { 3, 5 }, IceRefractiveIndex::Get(700.0));
  const PathIntrinsic blue(f.shape, { 3, 5 }, IceRefractiveIndex::Get(400.0));
  const auto shift = ProfileChromaticShift(red, blue, PoseCurveKind::kCaustic2D, manifold, f.sun, apex);
  ASSERT_TRUE(shift.available);
  EXPECT_GT(shift.angle_rad, 0.005);
  for (const auto* point : { &shift.red, &shift.blue }) {
    double alt, az;
    SkyToAltAzDeg(point->node.sky, &alt, &az);
    const double n = point == &shift.red ? red.field().RefractiveIndex() : blue.field().RefractiveIndex();
    const double expected = 20.0 + (2.0 * std::asin(n / 2.0) - math::kPiD / 3.0) / kRad;
    EXPECT_NEAR(alt, expected, 1e-3);
  }
}

TEST(CurveProfile, MultiLambdaTirTableAndDisplacementsAgainstDirectRetraces) {
  const Fixture f({ 3, 1, 6 }, 0.8);
  const auto manifold = PoseManifold::Parry();
  const PathIntrinsic red(f.shape, { 3, 1, 6 }, IceRefractiveIndex::Get(700.0));
  const PathIntrinsic blue(f.shape, { 3, 1, 6 }, IceRefractiveIndex::Get(400.0));
  const auto trace = TraceFamily1D(f.normals, f.slots.data(), 3, f.path.field().RefractiveIndex(), f.sun, manifold);
  bool found = false;
  for (const auto& curve : trace.curves) {
    const std::vector<const PathIntrinsic*> wavelengths = { &red, &f.path, &blue };
    const auto profile = EvaluateCurveProfile(curve, f.path, Density(), manifold, f.sun, wavelengths);
    for (size_t i = 0; i < curve.nodes.size(); ++i) {
      for (size_t w = 0; w < wavelengths.size(); ++w) {
        const auto& value = profile.nodes[i].wavelengths[w];
        const auto* path = wavelengths[w];
        double margins[2 * kMaxFaceCount];
        path->field().DomainMarginsAt(curve.nodes[i].u, margins);
        if (value.valid) {
          const auto state = margins[3] > 0.0 ? ProfileTirState::kTotal :
                             margins[3] < 0.0 ? ProfileTirState::kPartial :
                                                ProfileTirState::kCritical;
          EXPECT_EQ(value.interfaces[1].tir, state);
          EXPECT_NEAR(value.interfaces[1].discriminant, -margins[3], kFactorTolerance);
          const auto optical = path->EvaluateU(curve.nodes[i].u);
          EXPECT_NEAR(value.transmission, optical.t_p, kFactorTolerance);
          EXPECT_NEAR(value.area.value, optical.a_p, kFactorTolerance);
        }
      }
    }
    for (const auto& event : curve.events) {
      if (event.kind != CurveEventKind::kTirOnset) {
        continue;
      }
      auto seed = f.Node(event.param[0] / kRad, event.param[1] / kRad, event.param[2] / kRad);
      const auto tir = ProfileChromaticShift(red, blue, curve.kind, manifold, f.sun, seed, 1);
      if (!tir.available) {
        ADD_FAILURE() << "Red/blue TIR correction failed";
        continue;
      }
      EXPECT_GT(tir.angle_rad, 1e-4);
      const auto dispersion = ProfileChromaticShift(red, blue, curve.kind, manifold, f.sun, seed);
      if (!dispersion.available) {
        ADD_FAILURE() << "Red/blue position correction failed";
        continue;
      }
      // This basal-reflection path is a slab: fixed-pose position dispersion vanishes,
      // while its TIR-kink position moves. The caustic test pins nonzero position dispersion.
      EXPECT_LT(dispersion.angle_rad, kFactorTolerance);
      for (const auto* path : { &red, &blue }) {
        const auto direct =
            TraceFamily1D(f.normals, f.slots.data(), 3, path->field().RefractiveIndex(), f.sun, manifold);
        const auto& point = path == &red ? tir.red : tir.blue;
        double nearest = std::numeric_limits<double>::infinity();
        for (const auto& branch : direct.curves) {
          for (const auto& candidate : branch.events) {
            if (candidate.kind == CurveEventKind::kTirOnset) {
              nearest = std::min(nearest, so3::Distance(point.node.pose, candidate.pose));
            }
          }
        }
        EXPECT_LT(nearest, 5e-10);
        const auto& fixed = path == &red ? dispersion.red : dispersion.blue;
        EXPECT_NEAR(fixed.node.param[0], seed.param[0], 1e-13);
        const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
        double dirs[12], factors[3];
        PathOutputs detail{};
        detail.segment_directions = dirs;
        detail.interface_transmittances = factors;
        if (!EvaluatePath(f.normals, f.slots.data(), 3, path->field().RefractiveIndex(), incident, seed.pose,
                          &detail)) {
          ADD_FAILURE() << "Direct wavelength trace rejected a valid seed";
          continue;
        }
        for (int j = 0; j < 3; ++j) {
          EXPECT_NEAR(fixed.node.sky[j], -detail.outgoing_direction[j], kFactorTolerance);
        }
      }
      for (int j = 0; j < 3; ++j) {
        EXPECT_NEAR(tir.dx[static_cast<size_t>(j)], tir.blue.node.sky[j] - tir.red.node.sky[j], kFactorTolerance);
      }
      found = true;
      break;
    }
    if (found) {
      break;
    }
  }
  EXPECT_TRUE(found);
}

TEST(CurveProfile, SkyFiberRefinementPreservesSeedsAndResolvesPhysicalEvents) {
  int cutoffs = 0, tir = 0;
  for (bool reflected : { false, true }) {
    const Fixture f(reflected ? std::vector<int>{ 3, 5, 7, 4 } : std::vector<int>{ 3, 5 }, reflected ? 0.2 : 1.0,
                    reflected ? 60 : 20, 1.31);
    const auto seed =
        reflected ? f.Node(80, 90, 44) : f.Node(219.61688415673922, 104.60742007719101, 344.8959957058552);
    const auto& field = f.path.field();
    const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
    const double target[3] = { -seed.sky[0], -seed.sky[1], -seed.sky[2] };
    const IcePathMap map(field.table(), field.slots(), field.SlotCount(), 1.31, incident);
    const auto chart = MakeTargetChart(target);
    const auto check = [&](int sign) {
      ContinuationParams params;
      params.initial_tangent_sign = sign;
      const auto raw = PoseCurveFromFiber(TraceFiber(map, chart, seed.pose, params), f.sun, seed.sky);
      auto curve = raw;
      CurveRefinementParams refinement;
      refinement.tolerance = reflected ? 0.025 : 0.001;  // the smooth 3-5 loop is already below the default ruler
      RefineFiberPoseCurve(&curve, f.path, f.sun, seed.sky, params, refinement);
      ASSERT_GE(curve.nodes.size(), raw.nodes.size());
      EXPECT_LE(curve.nodes.size(), raw.nodes.size() + curve.events.size() + 160);
      EXPECT_TRUE(
          std::equal(std::begin(raw.nodes.front().pose), std::end(raw.nodes.front().pose), curve.nodes.front().pose));
      EXPECT_TRUE(
          std::equal(std::begin(raw.nodes.back().pose), std::end(raw.nodes.back().pose), curve.nodes.back().pose));
      EXPECT_DOUBLE_EQ(curve.nodes.front().arclength, 0);
      EXPECT_EQ(curve.coverage.closed, raw.coverage.closed);
      for (size_t i = 0; i < curve.nodes.size(); ++i) {
        double direction[3];
        map.Direction(curve.nodes[i].pose, direction);
        for (int k = 0; k < 3; ++k) {
          EXPECT_NEAR(direction[k], target[k], 1e-9);
        }
        if (i > 0) {
          EXPECT_GT(curve.nodes[i].arclength, curve.nodes[i - 1].arclength);
          EXPECT_NEAR(curve.nodes[i].arclength - curve.nodes[i - 1].arclength,
                      so3::Distance(curve.nodes[i - 1].pose, curve.nodes[i].pose), 1e-13);
        }
      }
      for (const auto& event : curve.events) {
        if (event.kind != CurveEventKind::kCorridorCutoff && event.kind != CurveEventKind::kTirOnset) {
          continue;
        }
        const auto node = std::find_if(curve.nodes.begin(), curve.nodes.end(), [&](const PoseCurveNode& n) {
          return std::equal(n.pose, n.pose + 9, event.pose);
        });
        if (node == curve.nodes.end()) {
          ADD_FAILURE() << "Event node missing";
          continue;
        }
        EXPECT_DOUBLE_EQ(node->arclength, event.arclength);
        if (event.kind == CurveEventKind::kCorridorCutoff) {
          ++cutoffs;
          EXPECT_DOUBLE_EQ(f.path.EvaluateAreaU(node->u).value, 0);
        } else {
          ++tir;
          double out[3];
          ChainInterfaceDiagnostics<double> diag;
          EXPECT_TRUE(TracePathChain(field.table(), field.slots(), field.SlotCount(), 1.31, incident, event.pose, out,
                                     nullptr, nullptr, &diag));
          EXPECT_NEAR(diag.discriminant[event.detail_index], 0, 1e-8);
        }
      }
      const auto profile = EvaluateCurveProfile(curve, f.path, Density(), {}, f.sun);
      for (size_t i = 0; i < curve.nodes.size(); ++i) {
        CheckNode(f, curve.nodes[i], profile.nodes[i], Density());
      }
      auto chord_error = [&](const PoseCurve& mesh) {
        const auto p = EvaluateCurveProfile(mesh, f.path, Density(), {}, f.sun);
        auto values = [](const CurveProfileNode& n) {
          return std::array<double, 3>{ n.main.area.value, n.main.transmission, n.geometry.inverse_normal_jacobian };
        };
        std::array<double, 3> peaks{};
        for (const auto& n : p.nodes) {
          for (int k = 0; k < 3; ++k) {
            peaks[k] = std::max(peaks[k], values(n)[k]);
          }
        }
        double error = 0;
        for (size_t i = 1; i < mesh.nodes.size(); ++i) {
          double rel[9], v[3], step[9], guess[9];
          so3::MatTMul(mesh.nodes[i - 1].pose, mesh.nodes[i].pose, rel);
          so3::Log(rel, v);
          for (double& x : v) {
            x *= 0.5;
          }
          so3::Exp(v, step);
          so3::MatMul(mesh.nodes[i - 1].pose, step, guess);
          PoseCurve mid;
          mid.kind = PoseCurveKind::kSkyFiber;
          mid.nodes.resize(1);
          auto& n = mid.nodes.front();
          NewtonCorrect(map, chart, 1e-13, guess, n.pose);
          WorldToBody(n.pose, f.sun, n.u);
          map.Direction(n.pose, n.sky);
          for (double& x : n.sky) {
            x = -x;
          }
          const auto m = values(EvaluateCurveProfile(mid, f.path, Density(), {}, f.sun).nodes.front());
          const auto a = values(p.nodes[i - 1]), b = values(p.nodes[i]);
          for (int k = 0; k < 3; ++k) {
            const double floor = std::max(1e-12, peaks[k] * 1e-6);
            if (std::min({ a[k], b[k], m[k] }) <= floor) {
              continue;
            }
            const auto log = [&](double x) { return std::log10(std::max(x, floor)); };
            error = std::max(error, std::abs(log(m[k]) - 0.5 * (log(a[k]) + log(b[k]))));
          }
        }
        return error;
      };
      std::printf("fiber reflected=%d sign=%d raw=%zu refined=%zu error=%g -> %g\n", reflected, sign, raw.nodes.size(),
                  curve.nodes.size(), chord_error(raw), chord_error(curve));
      EXPECT_LT(chord_error(curve), 0.5 * chord_error(raw));
    };
    check(-1);
    check(1);
  }
  EXPECT_GT(cutoffs, 0);
  EXPECT_GT(tir, 0);
}

TEST(CurveProfile, RepresentativeRoundTripAndFreshFiberJacobian) {
  const Fixture f;
  const auto node = f.Node(237.7, 60.0, 0.0);
  const auto expanded = ExpandProfileNode(f.path, node);
  ASSERT_EQ(expanded.status, RecoveryStatus::kOk);
  ASSERT_EQ(expanded.path.contact_count, 2);
  ASSERT_EQ(expanded.directions.size(), 3u);
  double leg[3];
  for (int i = 0; i < 3; ++i) {
    leg[i] = expanded.path.contacts[1][i] - expanded.path.contacts[0][i];
  }
  const double norm = so3::Norm3(leg);
  ASSERT_GT(norm, 0.0);
  for (int i = 0; i < 3; ++i) {
    EXPECT_NEAR(leg[i] / norm, expanded.directions[1][static_cast<size_t>(i)], kFactorTolerance);
  }
  CorridorDiagnostics diag;
  f.path.EvaluateAreaU(node.u, &diag);
  RepresentativePath direct;
  ASSERT_EQ(f.path.RecoverRepresentativePath(diag, &direct), RecoveryStatus::kOk);
  for (int i = 0; i < 2; ++i) {
    for (int j = 0; j < 3; ++j) {
      EXPECT_NEAR(expanded.path.contacts[i][j], direct.contacts[i][j], kFactorTolerance);
    }
  }
  PoseCurve curve;
  curve.kind = PoseCurveKind::kSkyFiber;
  curve.nodes = { node };
  const auto profile = EvaluateCurveProfile(curve, f.path, Density(), {}, f.sun);
  ASSERT_EQ(profile.nodes[0].geometry.status, ProfileGeometryStatus::kAvailable);
  const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
  const auto direct_j =
      EvaluatePathDiagnostics(f.normals, f.slots.data(), 2, f.path.field().RefractiveIndex(), incident, node.pose);
  EXPECT_NEAR(profile.nodes[0].geometry.inverse_normal_jacobian * direct_j.jacobian.value, 1.0, kFactorTolerance);
}

TEST(CurveProfile, HotSeedMatchesColdDiscoveryAndReportsNonConvergence) {
  const Fixture f({ 3, 5 }, 1.0, 15.0, 1.31);
  const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
  const double target[3] = { -0.987460586147287, -0.010383253351062983, 0.15752389931532262 };
  IceDiscovery discovery(f.normals, f.polygons, f.slots.data(), 2, 1.31, incident);
  ProfileFiberOptions options;
  const auto cold = discovery.Discover(target, options.sample_count, options.band_half_width, nullptr, 0,
                                       options.cluster_radius, options.dedup_distance, options.continuation);
  ASSERT_FALSE(cold.components.empty());
  PoseCurveNode node;
  std::copy_n(cold.components[0].seed, 9, node.pose);
  WorldToBody(node.pose, f.sun, node.u);
  for (int i = 0; i < 3; ++i) {
    node.sky[i] = -target[i];
  }
  const auto hot = LinkProfileFiber(discovery, node, options);
  ASSERT_EQ(hot.status, ProfileFiberStatus::kConverged);
  ASSERT_GE(hot.hot_component, 0);
  const auto& component = hot.output.components[static_cast<size_t>(hot.hot_component)];
  auto length = [](const DiscoveredComponent& c) {
    double sum = 0.0;
    for (double v : c.forward.arclength_increments) {
      sum += v;
    }
    for (double v : c.backward.arclength_increments) {
      sum += v;
    }
    return sum;
  };
  EXPECT_NEAR(length(component), length(cold.components[0]), 3e-5);
  options.continuation.maximum_accepted_steps = 1;
  const auto failed = LinkProfileFiber(discovery, node, options);
  EXPECT_TRUE(failed.hot_seed_admitted);
  EXPECT_EQ(failed.status, ProfileFiberStatus::kNotConverged);
  EXPECT_EQ(failed.hot_component, -1);
  EXPECT_FALSE(failed.output.incomplete.empty());
}

TEST(CurveProfile, CausticTirCorrectorUsesDiscriminantAndHonestBudgets) {
  const Fixture f({ 3, 1, 5 }, 0.8);
  const auto manifold = PoseManifold::Column();
  const auto trace = TraceCausticLocus(f.normals, f.slots.data(), 3, f.path.field().RefractiveIndex(), f.sun, manifold);
  const PathIntrinsic blue(f.shape, { 3, 1, 5 }, IceRefractiveIndex::Get(400.0));
  bool checked = false;
  for (const auto& curve : trace.curves) {
    for (const auto& event : curve.events) {
      if (event.kind != CurveEventKind::kTirOnset) {
        continue;
      }
      const auto seed = f.Node(event.param[0] / kRad, event.param[1] / kRad, event.param[2] / kRad);
      const auto point = RetraceProfileSeed(blue, curve.kind, manifold, f.sun, seed, 1);
      if (point.status != ProfileSolveStatus::kConverged) {
        ADD_FAILURE() << "Caustic TIR correction failed";
        continue;
      }
      double margins[2 * kMaxFaceCount];
      blue.field().DomainMarginsAt(point.node.u, margins);
      EXPECT_NEAR(margins[3], 0.0, 2e-10);
      // Independent full trace at blue: compare the actual discriminant-located TIR event,
      // not a Fresnel slope, and not the corrector's own residual report.
      const auto direct =
          TraceCausticLocus(f.normals, f.slots.data(), 3, blue.field().RefractiveIndex(), f.sun, manifold);
      double distance = std::numeric_limits<double>::infinity();
      for (const auto& branch : direct.curves) {
        for (const auto& blue_event : branch.events) {
          if (blue_event.kind == CurveEventKind::kTirOnset) {
            distance = std::min(distance, so3::Distance(point.node.pose, blue_event.pose));
          }
        }
      }
      EXPECT_LT(distance, 2e-8);
      ProfileChromaticOptions limited;
      limited.max_travel = 1e-12;
      EXPECT_EQ(RetraceProfileSeed(blue, curve.kind, manifold, f.sun, seed, 1, limited).status,
                ProfileSolveStatus::kTravelLimit);
      limited = {};
      limited.maximum_iterations = 1;
      EXPECT_EQ(RetraceProfileSeed(blue, curve.kind, manifold, f.sun, seed, 1, limited).status,
                ProfileSolveStatus::kIterationLimit);
      checked = true;
      break;
    }
    if (checked) {
      break;
    }
  }
  EXPECT_TRUE(checked);
}

TEST(CurveProfile, HonestyFlagsDeepTailGrazingAndInvalidInputs) {
  const Fixture f;
  PoseCurve curve;
  curve.kind = PoseCurveKind::kFamily1D;
  curve.nodes = { f.Node(237.7, 90.0, 0.0) };
  AxisDistribution law;
  law.latitude_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  law.roll_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  law.azimuth_dist = { DistributionType::kGaussian, 0.0f, 0.1f };
  const AxisPoseDensity density(law);
  auto profile = EvaluateCurveProfile(curve, f.path, density, PoseManifold::Parry(), f.sun);
  EXPECT_EQ(profile.nodes[0].rho.value, 0.0);
  EXPECT_TRUE(std::isfinite(profile.nodes[0].log_rho.value));
  EXPECT_LT(profile.nodes[0].log_rho.value, -10000.0);
  CurveProfileOptions warning;
  warning.grazing_discriminant = 1.0;
  profile = EvaluateCurveProfile(curve, f.path, density, PoseManifold::Parry(), f.sun, {}, warning);
  EXPECT_TRUE(profile.nodes[0].main.grazing_accuracy_note);
  EXPECT_GE(profile.nodes[0].main.transmission, 0.0);
  EXPECT_LE(profile.nodes[0].main.transmission, 1.0);
  curve.nodes[0].u[0] += 0.01;
  profile = EvaluateCurveProfile(curve, f.path, density, PoseManifold::Parry(), f.sun);
  EXPECT_FALSE(profile.nodes[0].context_valid);
  EXPECT_EQ(profile.nodes[0].geometry.status, ProfileGeometryStatus::kInvalidNode);
  EXPECT_THROW(EvaluateCurveProfile(curve, f.path, density, PoseManifold::Parry(), f.sun, { nullptr }),
               std::invalid_argument);
  const auto invalid = RetraceProfileSeed(f.path, curve.kind, PoseManifold::Parry(), f.sun, curve.nodes[0]);
  EXPECT_EQ(invalid.status, ProfileSolveStatus::kInvalidInput);
}

TEST(CurveProfile, BoundaryStationaryEndpointsAreNotInverted) {
  const auto manifold = PoseManifold::Plate();
  const auto check = [&](std::vector<int> faces, bool stationary_at_start, bool constant_speed) {
    const Fixture f(faces, 0.5, 20, 1.31);
    const auto trace =
        TraceFamily1D(f.normals, f.slots.data(), static_cast<int>(f.slots.size()), 1.31, f.sun, manifold);
    ASSERT_FALSE(trace.curves.empty());
    EXPECT_FALSE(trace.coverage.budget_truncated);
    const auto check_curve = [&](const PoseCurve& curve) {
      const auto profile = EvaluateCurveProfile(curve, f.path, Density(), manifold, f.sun);
      ASSERT_EQ(profile.nodes.size(), curve.nodes.size());
      ASSERT_GT(profile.nodes.size(), 2);
      const size_t endpoint = stationary_at_start ? 0 : profile.nodes.size() - 1;
      for (size_t i = 0; i < profile.nodes.size(); ++i) {
        const auto& geometry = profile.nodes[i].geometry;
        if (!constant_speed && i == endpoint) {
          EXPECT_EQ(geometry.status, ProfileGeometryStatus::kDegenerate);
          EXPECT_TRUE(std::isnan(geometry.inverse_normal_jacobian));
          EXPECT_LT(geometry.sigma1, 1e-9);
        } else {
          EXPECT_EQ(geometry.status, ProfileGeometryStatus::kAvailable);
          EXPECT_TRUE(std::isfinite(geometry.inverse_normal_jacobian));
          if (constant_speed) {
            EXPECT_NEAR(geometry.sigma1, 2 * std::cos(20 * kRad), 1e-10);
          }
        }
      }
    };
    for (const auto& curve : trace.curves) {
      check_curve(curve);
    }
  };
  check({ 3, 4, 5, 7 }, true, false);
  check({ 3, 5, 6, 7 }, false, false);
  check({ 3, 5, 6, 7, 3 }, false, true);
}

TEST(CurveProfile, FamilyArcJacobianAndStationaryReflection) {
  const Fixture f({ 3, 1, 5, 7 }, 2, 20, 1.31);
  const auto m = PoseManifold::Parry();
  const auto trace = TraceFamily1D(f.normals, f.slots.data(), 4, 1.31, f.sun, m, &f.path.corridor());
  ASSERT_FALSE(trace.curves.empty());
  for (const auto& curve : trace.curves) {
    const auto profile = EvaluateCurveProfile(curve, f.path, Density(), m, f.sun);
    for (size_t i = 0; i < curve.nodes.size(); ++i) {
      const auto& g = profile.nodes[i].geometry;
      EXPECT_EQ(g.status, ProfileGeometryStatus::kAvailable);
      EXPECT_NEAR(g.sigma1, curve.nodes[i].sky_speed, 1e-12);
      EXPECT_DOUBLE_EQ(g.sigma2, 0);
      EXPECT_DOUBLE_EQ(g.inverse_normal_jacobian, 1 / g.sigma1);
      EXPECT_TRUE(std::isfinite(g.inverse_normal_jacobian));
    }
  }
  const Fixture mirror({ 1 }, 1, 20, 1.31);
  PoseManifold stationary;
  stationary.axes[0] = stationary.axes[1] = PoseAxis::PinnedRad(0);
  stationary.axes[2] = PoseAxis::FreeRad(0, 0.1);
  PoseCurve curve;
  curve.nodes = { mirror.Node(0, 0, 0) };
  const auto g = EvaluateCurveProfile(curve, mirror.path, Density(), stationary, mirror.sun).nodes[0].geometry;
  EXPECT_DOUBLE_EQ(g.sigma1, 0);
  EXPECT_EQ(g.status, ProfileGeometryStatus::kDegenerate);
  EXPECT_TRUE(std::isnan(g.inverse_normal_jacobian));

  const Fixture pole({ 3, 5, 7, 4 }, 0.2, 60, 1.31);
  const auto parry = PoseManifold::Parry(44);
  const auto arcs = TraceFamily1D(pole.normals, pole.slots.data(), 4, 1.31, pole.sun, parry, &pole.path.corridor());
  int resolved = 0;
  for (const auto& arc : arcs.curves) {
    const auto profile = EvaluateCurveProfile(arc, pole.path, Density(), parry, pole.sun);
    for (size_t i = 0; i < arc.nodes.size(); ++i) {
      if (std::any_of(arc.events.begin(), arc.events.end(), [&](const CurveEvent& e) {
            return e.kind == CurveEventKind::kStationaryPoint && std::equal(e.pose, e.pose + 9, arc.nodes[i].pose);
          })) {
        ++resolved;
        EXPECT_EQ(profile.nodes[i].geometry.status, ProfileGeometryStatus::kDegenerate);
        EXPECT_TRUE(std::isnan(profile.nodes[i].geometry.inverse_normal_jacobian));
      }
    }
  }
  EXPECT_GT(resolved, 0);
  PoseCurve nearby;
  nearby.nodes = { pole.Node(270.000001, 90, 44) };
  CurveEvent claimed;
  claimed.kind = CurveEventKind::kStationaryPoint;
  std::copy_n(nearby.nodes[0].pose, 9, claimed.pose);
  nearby.events.push_back(claimed);  // a label alone cannot override a freshly resolvable derivative
  const auto finite = EvaluateCurveProfile(nearby, pole.path, Density(), parry, pole.sun).nodes[0].geometry;
  EXPECT_EQ(finite.status, ProfileGeometryStatus::kAvailable);
  EXPECT_GT(finite.inverse_normal_jacobian, 1e6);
}

void CheckSpectralFiber(const Fixture& f, const PoseCurveNode& base, const PathIntrinsic& red,
                        const PathIntrinsic& blue, int count, double tolerance,
                        const AxisPoseDensity& density = Density()) {
  const auto fiber = EvaluateCollapsedFiber(f.path, density, PoseManifold::Column(), f.sun, base, { &red, &blue });
  ASSERT_EQ(fiber.wavelengths.size(), 2u);
  for (int wi = -1; wi < 2; ++wi) {
    const auto& path = wi < 0 ? f.path : wi == 0 ? red : blue;
    const auto& summary = wi < 0 ? fiber.summary : fiber.wavelengths[wi];
    EXPECT_GE(summary.area_integral, 0);
    EXPECT_GE(summary.area_average, 0);
    if (summary.area_integral > 0) {
      EXPECT_GE(summary.effective_transmission, 0);
      EXPECT_LE(summary.effective_transmission, 1);
      EXPECT_NEAR(summary.average, summary.area_average * summary.effective_transmission, 1e-12);
    } else {
      EXPECT_TRUE(std::isnan(summary.effective_transmission));
    }
    // Independent uniform midpoint rules: Column's fiber is roll and its chart factor J=1.
    auto sweep = [&](int n) {
      std::array<double, 4> ref{ 0, 0, 1, 0 };  // mean AT, mean A, min/max open T
      for (int j = 0; j < n; ++j) {
        const auto node = f.Node(base.param[0] / kRad, 90, (j + 0.5) * 360 / n);
        const double incident[3] = { -f.sun[0], -f.sun[1], -f.sun[2] };
        const double body[3] = { -node.u[0], -node.u[1], -node.u[2] };
        double directions[3 * (kMaxFaceCount + 1)], factors[kMaxFaceCount];
        PathOutputs optics{};
        optics.segment_directions = directions;
        optics.interface_transmittances = factors;
        if (EvaluatePath(f.normals, f.slots.data(), static_cast<int>(f.slots.size()), path.field().RefractiveIndex(),
                         incident, node.pose, &optics)) {
          const double area = path.corridor().Evaluate(body, path.field().RefractiveIndex()).value;
          ref[0] += area * optics.fresnel_transmission / n;
          ref[1] += area / n;
          if (area > 0) {
            ref[2] = std::min(ref[2], optics.fresnel_transmission);
            ref[3] = std::max(ref[3], optics.fresnel_transmission);
          }
        }
      }
      return ref;
    };
    const auto coarse = sweep(count / 4), medium = sweep(count / 2), fine = sweep(count);
    EXPECT_TRUE(summary.available);
    EXPECT_FALSE(summary.budget_truncated);
    EXPECT_NEAR(summary.average, fine[0], tolerance);
    EXPECT_NEAR(summary.area_average, fine[1], 10 * tolerance);
    if (fine[1] > 0 && medium[1] > 0 && coarse[1] > 0) {
      const double reference = fine[0] / fine[1];
      // Absolute error is natural for a bounded [0,1] factor, including dark fibers.
      EXPECT_NEAR(reference, medium[0] / medium[1], 1e-5);
      EXPECT_NEAR(medium[0] / medium[1], coarse[0] / coarse[1], 1e-5);
      EXPECT_NEAR(summary.effective_transmission, reference, 1e-4);
      if (fine[3] - fine[2] > 1e-10) {
        EXPECT_GT(summary.effective_transmission, fine[2]);
        EXPECT_LT(summary.effective_transmission, fine[3]);
      } else {
        EXPECT_NEAR(summary.effective_transmission, fine[2], 1e-10);
      }
      std::printf(
          "fiber-reference faces=%zu az=%.17g n=%.17g N=%d/%d/%d T=%.17g/%.17g/%.17g shipped=%.17g "
          "range=[%.17g,%.17g]\n",
          f.slots.size(), base.param[0], path.field().RefractiveIndex(), count / 4, count / 2, count,
          coarse[0] / coarse[1], medium[0] / medium[1], reference, summary.effective_transmission, fine[2], fine[3]);
    } else {
      EXPECT_EQ(fine[1], 0);
    }
    EXPECT_NEAR(summary.integral, 2 * math::kPiD * fine[0], 10 * tolerance);
    if (wi < 0) {
      continue;
    }
    for (const auto& sample : fiber.samples) {
      EXPECT_EQ(sample.profile.wavelengths.size(), 2u);
      if (sample.profile.wavelengths.size() == 2u) {
        const double body[3] = { -sample.node.u[0], -sample.node.u[1], -sample.node.u[2] };
        EXPECT_NEAR(sample.profile.wavelengths[wi].area.value,
                    path.corridor().Evaluate(body, path.field().RefractiveIndex()).value, 1e-12);
        EXPECT_NEAR(sample.profile.wavelengths[wi].transmission, path.EvaluateU(sample.node.u).t_p, 1e-12);
      }
    }
  }
}

TEST(CurveProfile, SpectralCollapsedRootsSurviveWitnessDomainExit) {
  Fixture f({ 3, 1, 6 }, 1, 20, 1.31);
  const PathIntrinsic red(f.shape, { 3, 1, 6 }, 1.307);
  const auto manifold = PoseManifold::Column();
  constexpr double kRoot = 3.602642925347260;
  for (double roll : { 0.640535835481919, 0.0 }) {
    PoseCurve curve;
    curve.kind = PoseCurveKind::kCollapsed2D;
    curve.nodes = { f.Node((kRoot - 0.1) / kRad, 90, roll / kRad), f.Node((kRoot + 0.1) / kRad, 90, 0) };
    curve.nodes.back().arclength = 0.2;
    curve.nodes.back().param[0] += roll == 0 ? 2 * math::kPiD : 0;  // same pose, a different periodic lift
    const auto profile = EvaluateCurveProfile(curve, f.path, Density(), manifold, f.sun);
    for (const auto& node : profile.nodes) {
      EXPECT_TRUE(node.context_valid && node.main.valid);
      EXPECT_GT(node.main.area.value, 0);
    }
    EXPECT_FALSE(f.path.EvaluateU(f.Node((kRoot + 0.1) / kRad, 90, 0.640535835481919 / kRad).u).v_p);
    const auto events = ScanCurveTir(curve, f.path, manifold, f.sun, { &red });
    EXPECT_EQ(events.events.size(), 1u);
    for (const auto& event : events.events) {
      EXPECT_NEAR(event.node.arclength, 0.1, 2e-12);
      EXPECT_NEAR(event.node.param[0], kRoot, 2e-12);
      EXPECT_EQ(event.attribution, SpectralTirAttribution::kSharedFiber);
      const double incident[3]{ -f.sun[0], -f.sun[1], -f.sun[2] };
      double outgoing[3]{};
      EXPECT_TRUE(
          TracePathChain(f.normals, f.slots.data(), 3, 1.31, incident, event.node.pose, outgoing, nullptr, nullptr));
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(event.node.sky[k], -outgoing[k], 1e-12);
      }
      EXPECT_TRUE(red.EvaluateU(event.node.u).v_p);
      const double body[3] = { -event.node.u[0], -event.node.u[1], -event.node.u[2] };
      EXPECT_GT(red.corridor().Evaluate(body, 1.307).value, 0);
      const double sc = f.sun[0] * event.node.pose[2] + f.sun[2] * event.node.pose[8];
      EXPECT_NEAR(1 - 1.307 * 1.307 + sc * sc, 0, 2e-12);
    }
  }
  // The same optical critical fiber is not an event when finite geometry closes every corridor.
  Fixture thin({ 3, 1, 6 }, 0.01, 20, 1.31);
  const PathIntrinsic thin_red(thin.shape, { 3, 1, 6 }, 1.307);
  PoseCurve closed;
  closed.kind = PoseCurveKind::kCollapsed2D;
  closed.nodes = { thin.Node((kRoot - 0.1) / kRad, 90, 0), thin.Node((kRoot + 0.1) / kRad, 90, 0) };
  closed.nodes.back().arclength = 0.2;
  for (int roll = 0; roll < 360; roll += 3) {
    const auto node = thin.Node(kRoot / kRad, 90, roll);
    const double body[3] = { -node.u[0], -node.u[1], -node.u[2] };
    EXPECT_EQ(thin_red.corridor().Evaluate(body, 1.307).value, 0);
  }
  EXPECT_TRUE(ScanCurveTir(closed, thin.path, manifold, thin.sun, { &thin_red }).events.empty());
}

TEST(CurveProfile, SharedTirNarrowCorridorSurvivesPeriodicRollOriginShift) {
  Fixture f({ 3, 1, 6 }, 0.36442, 20, 1.31);
  const PathIntrinsic red(f.shape, { 3, 1, 6 }, 1.307);
  auto check = [&](double origin) {
    auto manifold = PoseManifold::Column();
    manifold.axes[2] = PoseAxis::FreeRad(origin, origin + 2 * math::kPiD, true);
    const auto trace = TraceCausticLocus(f.normals, f.slots.data(), 3, 1.31, f.sun, manifold, &f.path.corridor());
    EXPECT_FALSE(trace.coverage.budget_truncated);
    EXPECT_EQ(trace.coverage.unresolved_singularities, 0);
    std::vector<double> roots;
    for (const auto& curve : trace.curves) {
      EXPECT_EQ(curve.kind, PoseCurveKind::kCollapsed2D);
      const auto events = ScanCurveTir(curve, f.path, manifold, f.sun, { &red });
      EXPECT_FALSE(events.stop_requested);
      for (const auto& event : events.events) {
        EXPECT_EQ(event.attribution, SpectralTirAttribution::kSharedFiber);
        EXPECT_EQ(event.internal_step_index, 1);
        EXPECT_TRUE(f.path.EvaluateU(event.node.u).v_p);
        EXPECT_TRUE(red.EvaluateU(event.node.u).v_p);
        EXPECT_GT(f.path.EvaluateAreaU(event.node.u).value, 0);
        EXPECT_GT(red.EvaluateAreaU(event.node.u).value, 0);
        const double sc = f.sun[0] * event.node.pose[2] + f.sun[2] * event.node.pose[8];
        EXPECT_NEAR(1 - 1.307 * 1.307 + sc * sc, 0, 2e-12);
        roots.push_back(event.node.param[0]);
      }
    }
    std::sort(roots.begin(), roots.end());
    ASSERT_EQ(roots.size(), 2u);
    EXPECT_NEAR(roots[1], 3.602642925347260, 2e-12);
    EXPECT_NEAR(roots[0], 2 * math::kPiD - roots[1], 2e-12);
  };
  check(0);
  check(0.02);
}

TEST(CurveProfile, SpectralColumnCriticalEventsAndFiniteCorridorIntegrals) {
  Fixture f({ 3, 1, 6 });
  const PathIntrinsic red(f.shape, { 3, 1, 6 }, IceRefractiveIndex::Get(650));
  const PathIntrinsic blue(f.shape, { 3, 1, 6 }, IceRefractiveIndex::Get(450));
  const auto manifold = PoseManifold::Column();
  const auto density = Density();
  CausticContinuationParams options;
  options.seed_grid_n = 8;
  const auto traced = TraceCausticLocus(f.normals, f.slots.data(), 3, f.path.field().RefractiveIndex(), f.sun, manifold,
                                        &f.path.corridor(), options);
  int event_count = 0;
  for (const auto& curve : traced.curves) {
    EXPECT_EQ(curve.kind, PoseCurveKind::kCollapsed2D);
    const auto events = ScanCurveTir(curve, f.path, manifold, f.sun, { &red, &blue });
    EXPECT_FALSE(events.stop_requested);
    for (const auto& event : events.events) {
      ++event_count;
      const auto& node = event.node;
      const double n = event.wavelength_index == 0 ? red.field().RefractiveIndex() : blue.field().RefractiveIndex();
      const double c[3] = { node.pose[2], node.pose[5], node.pose[8] };
      const double sc = so3::Dot3(f.sun, c);
      EXPECT_DOUBLE_EQ(event.refractive_index, n);
      EXPECT_NEAR(1 - n * n + sc * sc, 0, 2e-12);  // independent closed-form oracle
      const double alpha = std::acos(std::sqrt(n * n - 1) / std::cos(20 * kRad));
      const double az = std::remainder(node.param[0], 2 * math::kPiD);
      EXPECT_NEAR(std::abs(az), math::kPiD - alpha, 2e-10);
      EXPECT_NEAR(node.arclength - curve.nodes.front().arclength,
                  node.fiber.base_coordinate - curve.nodes.front().fiber.base_coordinate, 2e-9);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(node.sky[k], f.sun[k] - 2 * sc * c[k], 2e-10);
      }
      EXPECT_EQ(event.internal_step_index, 1);
      EXPECT_EQ(event.face_id, 1);
      EXPECT_EQ(event.attribution, SpectralTirAttribution::kSharedFiber);
      EXPECT_EQ(event.transition_direction,
                std::sin(2 * az) < 0 ? SpectralTirDirection::kTotalToPartial : SpectralTirDirection::kPartialToTotal);
    }
  }
  ASSERT_EQ(event_count, 4);
  const double red_alpha = std::acos(std::sqrt(std::pow(red.field().RefractiveIndex(), 2) - 1) / std::cos(20 * kRad));
  const double blue_alpha = std::acos(std::sqrt(std::pow(blue.field().RefractiveIndex(), 2) - 1) / std::cos(20 * kRad));
  for (double alpha : { red_alpha + 0.005, (red_alpha + blue_alpha) / 2, blue_alpha - 0.005 }) {
    PoseCurveNode base;
    bool found = false;
    for (int ri = 0; ri < 360 && !found; ++ri) {
      base = f.Node((math::kPiD - alpha) / kRad, 90, ri);
      found = f.path.EvaluateU(base.u).v_p;
    }
    if (!found) {
      ADD_FAILURE() << "No reference optical pose";
      continue;
    }
    base.tangent[0] = 1;
    CheckSpectralFiber(f, base, red, blue, 32768, 2e-7);
    EXPECT_EQ(RetraceProfileSeed(red, PoseCurveKind::kCollapsed2D, manifold, f.sun, base).status,
              ProfileSolveStatus::kUnsupported);
  }
}

TEST(CurveProfile, CollapsedSpectralOpenArcHasNoQuadratureRefusals) {
  const Fixture f({ 1, 3, 2, 5, 1 }, 2, 20, 1.31);
  const PathIntrinsic red(f.shape, { 1, 3, 2, 5, 1 }, 1.307), blue(f.shape, { 1, 3, 2, 5, 1 }, 1.317);
  const auto manifold = PoseManifold::Column();
  const auto density = ColumnDensity();
  const auto start = std::chrono::steady_clock::now();
  std::vector<PoseCurve> curves;
  for (const auto* path : { &f.path, &red, &blue }) {
    const auto trace = TraceCausticLocus(f.normals, f.slots.data(), 5, path->field().RefractiveIndex(), f.sun, manifold,
                                         &path->corridor());
    if (path == &f.path) {
      for (const auto& curve : trace.curves) {
        const auto events = ScanCurveTir(curve, f.path, manifold, f.sun, { &red, &blue });
        EXPECT_FALSE(events.stop_requested);
        for (const auto& event : events.events) {
          EXPECT_EQ(event.attribution, SpectralTirAttribution::kSharedFiber);
          EXPECT_EQ(event.internal_step_index, 2);  // only the basal reflection is roll-invariant
        }
      }
    }
    curves.insert(curves.end(), trace.curves.begin(), trace.curves.end());
  }
  const auto traced = std::chrono::steady_clock::now();
  int nodes = 0, open = 0;
  for (const auto& curve : curves) {
    EXPECT_EQ(curve.kind, PoseCurveKind::kCollapsed2D);
    for (const auto& node : curve.nodes) {
      ++nodes;
      const auto fiber =
          EvaluateCollapsedFiber(f.path, density, manifold, f.sun, node, { &red, &blue }, nullptr, false);
      if (fiber.wavelengths.size() != 2) {
        ADD_FAILURE() << "Missing spectral summaries";
        continue;
      }
      if (!(fiber.wavelengths[0].area_integral > 0 && fiber.wavelengths[1].area_integral > 0)) {
        continue;
      }
      ++open;
      SCOPED_TRACE(node.param[0]);
      EXPECT_FALSE(node.fiber.budget_truncated);  // publishing scan has no density
      EXPECT_FALSE(fiber.summary.budget_truncated);
      for (const auto& spectral : fiber.wavelengths) {
        EXPECT_FALSE(spectral.budget_truncated);
        EXPECT_TRUE(std::isfinite(spectral.effective_transmission));
        EXPECT_TRUE(spectral.witness_open);
      }
      EXPECT_TRUE(
          std::isfinite(fiber.wavelengths[1].effective_transmission / fiber.wavelengths[0].effective_transmission));
    }
  }
  EXPECT_GT(open, 10);
  std::printf("spectral-arc nodes=%d open=%d trace_s=%g fiber_s=%g\n", nodes, open,
              std::chrono::duration<double>(traced - start).count(),
              std::chrono::duration<double>(std::chrono::steady_clock::now() - traced).count());
}

TEST(CurveProfile, CollapsedNarrowLobesAndInternalTirCornersMatchDenseRules) {
  const auto density = ColumnDensity();
  auto check = [&](double height) {
    const Fixture f({ 1, 3, 2, 5, 1 }, height, 20, 1.31);
    const PathIntrinsic red(f.shape, { 1, 3, 2, 5, 1 }, 1.307), blue(f.shape, { 1, 3, 2, 5, 1 }, 1.317);
    // The tall prism's cutoff lobe is narrow; the shorter prism admits the
    // side-reflection TIR corners at this Sun altitude.
    auto base = f.Node(height == 2 ? 0.6945 / kRad : 60, 90, 220);
    base.tangent[0] = 1;
    const auto fiber = EvaluateCollapsedFiber(f.path, density, PoseManifold::Column(), f.sun, base, { &red, &blue });
    ASSERT_FALSE(fiber.open_intervals.empty());
    ASSERT_EQ(fiber.wavelengths.size(), 2u);
    if (height == 2) {
      for (const auto& interval : fiber.open_intervals) {
        EXPECT_LE(interval[1] - interval[0], 0.03);
      }
    } else {
      int corners = 0;
      for (const auto& sample : fiber.samples) {
        if (!sample.corridor_open) {
          continue;
        }
        for (int step : { 1, 3 }) {
          const auto& optical_interface = sample.profile.main.interfaces[step];
          if (std::abs(optical_interface.discriminant) < 1e-12) {
            corners |= 1 << step;
          }
        }
      }
      EXPECT_EQ(corners, (1 << 1) | (1 << 3));  // both prism faces' roots must be retained as knots
    }
    std::array<double, 9> rotation;
    std::copy_n(base.pose, 9, rotation.begin());
    const auto rho = density.Evaluate(rotation);
    ASSERT_EQ(rho.flags, 0u);
    for (const auto& summary : { fiber.summary, fiber.wavelengths[0], fiber.wavelengths[1] }) {
      EXPECT_FALSE(summary.budget_truncated);
      EXPECT_NEAR(summary.weighted_integral, rho.value * summary.integral,
                  1e-8 * std::max(1e-12, std::abs(summary.weighted_integral)));
    }
    CheckSpectralFiber(f, base, red, blue, 65536, 2e-7, density);
  };
  check(2.0);
  check(1.0);
}

TEST(CurveProfile, SpectralFiniteCorridorClosureIsNotAnOpticalRefusal) {
  Fixture f({ 3, 5, 7, 4 }, 0.2, 60, 1.31);
  const PathIntrinsic red(f.shape, { 3, 5, 7, 4 }, 1.306), blue(f.shape, { 3, 5, 7, 4 }, 1.317);
  auto base = f.Node(80, 90, 44);
  base.tangent[0] = 1;
  ASSERT_TRUE(red.EvaluateU(base.u).v_p);
  ASSERT_TRUE(blue.EvaluateU(base.u).v_p);
  EXPECT_GT(red.EvaluateAreaU(base.u).value, 1e-5);
  EXPECT_EQ(blue.EvaluateAreaU(base.u).value, 0);
  CheckSpectralFiber(f, base, red, blue, 65536, 2e-8);
}

}  // namespace
}  // namespace lumice::analytic
