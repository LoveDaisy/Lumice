// Unit tests for PoseManifold / PoseCurve (src/analytic/pose_curve.hpp) and 1D/2D continuous
// caustic continuation (src/analytic/caustic_continuation.hpp).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "analytic/caustic_continuation.hpp"
#include "analytic/caustic_internal.hpp"
#include "analytic/curve_profile.hpp"
#include "analytic/curve_refinement.hpp"
#include "analytic/entry_measure.hpp"
#include "analytic/euler_pose.hpp"
#include "analytic/fiber_continuation.hpp"
#include "analytic/jet.hpp"
#include "analytic/path_chain.hpp"
#include "analytic/path_evaluation.hpp"
#include "analytic/path_fiber.hpp"
#include "analytic/pose_curve.hpp"
#include "analytic/so3.hpp"
#include "core/math.hpp"
#include "core/optics.hpp"

namespace lumice::analytic {
namespace {

constexpr double kPi = math::kPiD;
constexpr double kDegToRad = math::kDegreeToRadD;
constexpr double kRadToDeg = 1.0 / math::kDegreeToRadD;

LUMICE_ANALYTIC_Crystal RegularPrism(double height = 1.0) {
  LUMICE_ANALYTIC_Crystal c{};
  c.kind = LUMICE_ANALYTIC_CRYSTAL_PRISM;
  c.height = height;
  for (int i = 0; i < 6; i++) {
    c.face_distance[i] = 1.0;
  }
  return c;
}

struct PrismFixture {
  FaceNormalTable normals;
  FacePolygonTable polygons;

  explicit PrismFixture(double height = 1.0) {
    EXPECT_EQ(BuildFaceNormals(RegularPrism(height), &normals, &polygons), Status::kOk);
  }

  void Resolve(const int* faces, int count, int* slots) const {
    ASSERT_EQ(ResolveFaceSequence(normals, faces, count, slots), Status::kOk);
  }
};

// Independently re-evaluates J(q) = x . (x_1 x x_2) at a 2D manifold node using Jet<2>.
// Optionally also returns the desingularized residual J_reg = entry_disc * exit_disc * J
// (whose gradient stays O(1) even as exit_disc -> 1e-8) and min(entry_disc, exit_disc).
bool IndependentSignedJacobian2D(const FaceNormalTable& table, const int* slots, int slot_count, double n,
                                 const double sun_dir[3], const PoseManifold& manifold, const double param[3],
                                 double* j_out, double* sigma1_out = nullptr, double* sigma2_out = nullptr,
                                 double* internal_disc_out = nullptr, double* j_reg_out = nullptr,
                                 double* min_snell_disc_out = nullptr) {
  int free_ax[3]{};
  if (manifold.FreeAxes(free_ax) != 2) {
    return false;
  }
  Jet<2> ang[3];
  for (int k = 0; k < 3; k++) {
    if (k == free_ax[0]) {
      ang[k] = Jet<2>::Variable(param[k], 0);
    } else if (k == free_ax[1]) {
      ang[k] = Jet<2>::Variable(param[k], 1);
    } else {
      ang[k] = Jet<2>(param[k]);
    }
  }
  Jet<2> pose[9];
  EulerPose(ang[0], ang[1], ang[2], pose);  // euler_pose.hpp's independent EulerPose via so3::Exp
  const Jet<2> incident[3] = { Jet<2>(-sun_dir[0]), Jet<2>(-sun_dir[1]), Jet<2>(-sun_dir[2]) };
  Jet<2> outgoing[3];
  ChainInterfaceDiagnostics<Jet<2>> diag;
  if (!TracePathChain<Jet<2>, ChainEvaluation::kFirstFailure>(table, slots, slot_count, Jet<2>(n), incident, pose,
                                                              outgoing, nullptr, nullptr, &diag)) {
    return false;
  }
  double sky[3];
  double x1[3];
  double x2[3];
  for (int i = 0; i < 3; i++) {
    sky[i] = -outgoing[i].a;
    x1[i] = -outgoing[i].v[0];
    x2[i] = -outgoing[i].v[1];
  }
  double cross[3];
  so3::Cross3(x1, x2, cross);
  *j_out = so3::Dot3(sky, cross);
  if (j_reg_out != nullptr) {
    const double w = (slot_count >= 2) ? (diag.discriminant[0].a * diag.discriminant[slot_count - 1].a) : 1.0;
    *j_reg_out = w * (*j_out);
  }
  if (min_snell_disc_out != nullptr) {
    *min_snell_disc_out =
        (slot_count >= 2) ? std::min(diag.discriminant[0].a, diag.discriminant[slot_count - 1].a) : 1.0;
  }
  if (sigma1_out != nullptr || sigma2_out != nullptr) {
    const so3::TwoByThreeSvd svd = so3::SvdTwoByThree(x1, x2);
    if (sigma1_out != nullptr) {
      *sigma1_out = svd.sigma1;
    }
    if (sigma2_out != nullptr) {
      *sigma2_out = svd.sigma2;
    }
  }
  if (internal_disc_out != nullptr) {
    for (int k = 1; k < slot_count - 1; k++) {
      internal_disc_out[k] = diag.discriminant[k].a;
    }
  }
  return true;
}

double WrapAngleDeg(double deg) {
  double r = std::fmod(deg, 360.0);
  if (r < 0.0) {
    r += 360.0;
  }
  return r;
}

double AngleDiffDeg(double a_deg, double b_deg) {
  double d = std::fmod(a_deg - b_deg + 180.0, 360.0);
  if (d < 0.0) {
    d += 360.0;
  }
  return d - 180.0;
}

// =================================================================================================
// 1. PoseManifold, Euler chart parity, and PoseCurveFromFiber adapter
// =================================================================================================

TEST(CausticContinuation, EulerChartRoundTripAndPoseManifoldConstructors) {
  // Verify EulerPose (euler_pose.hpp's single authority) round-trips through PoseToEulerRad
  // across generic poses and Euler poles.
  const double test_angles[][3] = {
    { 0.0, 0.0, 0.0 }, { 37.5, 59.75, 142.25 }, { 237.7, 90.0, 0.0 }, { 315.0, 135.0, 270.0 }, { 120.0, 180.0, 0.0 },
  };
  for (const auto& a : test_angles) {
    const double az = a[0] * kDegToRad;
    const double z = a[1] * kDegToRad;
    const double r = a[2] * kDegToRad;
    double pose[9];
    EulerPose(az, z, r, pose);
    EXPECT_TRUE(ValidateRotation(pose));

    double recovered[3];
    PoseToEulerRad(pose, recovered);
    double pose_rt[9];
    EulerPose(recovered[0], recovered[1], recovered[2], pose_rt);
    EXPECT_LT(so3::Distance(pose, pose_rt), 1e-13);
  }

  // Standard family convenience constructors.
  const PoseManifold plate = PoseManifold::Plate();
  EXPECT_TRUE(plate.IsValid());
  EXPECT_EQ(plate.Dimension(), 1);
  EXPECT_TRUE(plate.axes[PoseManifold::kAxisAzimuth].free);
  EXPECT_FALSE(plate.axes[PoseManifold::kAxisZenith].free);
  EXPECT_NEAR(plate.axes[PoseManifold::kAxisZenith].value, 0.0, 1e-15);

  const PoseManifold column = PoseManifold::Column();
  EXPECT_TRUE(column.IsValid());
  EXPECT_EQ(column.Dimension(), 2);
  EXPECT_NEAR(column.axes[PoseManifold::kAxisZenith].value, 0.5 * kPi, 1e-15);

  const PoseManifold parry = PoseManifold::Parry(15.0);
  EXPECT_TRUE(parry.IsValid());
  EXPECT_EQ(parry.Dimension(), 1);
  EXPECT_NEAR(parry.axes[PoseManifold::kAxisRoll].value, 15.0 * kDegToRad, 1e-15);

  const PoseManifold lowitz = PoseManifold::Lowitz(0.0);
  EXPECT_TRUE(lowitz.IsValid());
  EXPECT_EQ(lowitz.Dimension(), 2);
  EXPECT_TRUE(lowitz.axes[PoseManifold::kAxisZenith].periodic);
  EXPECT_DOUBLE_EQ(lowitz.axes[1].min_val, -kPi);
  EXPECT_DOUBLE_EQ(lowitz.axes[1].max_val, kPi);
  auto shifted = PoseManifold::Lowitz(17);
  shifted.axes[1] = PoseAxis::FreeRad(0, 2 * kPi, true);
  EXPECT_TRUE(shifted.IsValid());
  shifted.axes[0] = PoseAxis::PinnedRad(0);
  EXPECT_TRUE(shifted.IsValid());  // One-dimensional free-zenith circle.
  shifted.axes[1] = PoseAxis::FreeRad(-kPi, 0, true);
  EXPECT_FALSE(shifted.IsValid());  // A periodic half-circle is not a closed rotation.
  for (const auto& zenith :
       { PoseAxis::FreeRad(-kPi, kPi, true), PoseAxis::FreeRad(-0.1, kPi, false), PoseAxis::PinnedRad(-0.1) }) {
    auto free_roll = PoseManifold::TiltedSpin(35);
    free_roll.axes[1] = zenith;
    EXPECT_FALSE(free_roll.IsValid());
  }
  for (double zenith : { -kPi, 0.0, kPi }) {
    const double param[]{ 0.7, zenith, 0.0 };
    EXPECT_DOUBLE_EQ(caustic_detail::GeneratorCrossNorm2D(param, 0, 1), 1.0);
  }

  const PoseManifold spin = PoseManifold::TiltedSpin(35.0);
  EXPECT_TRUE(spin.IsValid());
  EXPECT_EQ(spin.Dimension(), 2);
  EXPECT_NEAR(spin.axes[PoseManifold::kAxisZenith].value, 35.0 * kDegToRad, 1e-15);
}

TEST(CausticContinuation, LowitzNegativeZenithAndGrazingOnlyPointImages) {
  const PrismFixture f(0.5);
  const int faces[]{ 2, 3 };
  int slots[2];
  f.Resolve(faces, 2, slots);
  const auto lowitz = PoseManifold::Lowitz();
  const auto check_altitude = [&](double altitude) {
    SCOPED_TRACE(altitude);
    double sun[3];
    AltAzDegToSky(altitude, 0, sun);
    const auto trace = TraceCausticLocus(f.normals, slots, 2, 1.31, sun, lowitz);
    ASSERT_FALSE(trace.curves.empty());
    double target[3];
    AltAzDegToSky(-25.74, 0, target);
    double closest = kPi;
    bool crosses_seam = false;
    for (const auto& curve : trace.curves) {
      for (size_t i = 0; i < curve.nodes.size(); ++i) {
        const auto& node = curve.nodes[i];
        EXPECT_GE(node.param[1], -kPi);
        EXPECT_LT(node.param[1], kPi);
        if (node.param[1] < 0) {
          closest = std::min(closest, so3::AngleBetween(node.sky, target));
        }
        if (i > 0 && std::abs(node.param[1] - curve.nodes[i - 1].param[1]) > kPi) {
          crosses_seam = true;
          EXPECT_LT(so3::Distance(node.pose, curve.nodes[i - 1].pose), 0.1);
        }
      }
      for (const auto& event : curve.events) {
        EXPECT_NE(event.kind, CurveEventKind::kDomainBoundary);
      }
    }
    if (altitude == 20) {
      EXPECT_FALSE(trace.coverage.budget_truncated);
      EXPECT_LT(closest * kRadToDeg, 0.15);
      EXPECT_TRUE(crosses_seam);
    } else {
      // Independent old chart of the omitted physical sheet: same rotations under
      // (az, zen, roll) -> (az + pi, -zen, roll + pi).
      auto old_sheet = PoseManifold::Lowitz(180);
      old_sheet.axes[1] = PoseAxis::FreeRad(0, kPi, false);
      const auto reference = TraceCausticLocus(f.normals, slots, 2, 1.31, sun, old_sheet);
      ASSERT_FALSE(reference.curves.empty());
      for (const auto& curve : reference.curves) {
        const auto& witness = curve.nodes[curve.nodes.size() / 2];
        double distance = kPi;
        for (const auto& found : trace.curves) {
          for (size_t i = 1; i < found.nodes.size(); ++i) {
            const auto* a = found.nodes[i - 1].sky;
            const auto* b = found.nodes[i].sky;
            const double delta[]{ b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            const double length2 = so3::Dot3(delta, delta);
            const double offset[]{ witness.sky[0] - a[0], witness.sky[1] - a[1], witness.sky[2] - a[2] };
            const double t = length2 > 0 ? std::clamp(so3::Dot3(offset, delta) / length2, 0.0, 1.0) : 0;
            const double chord[]{ a[0] + t * delta[0], a[1] + t * delta[1], a[2] + t * delta[2] };
            distance = std::min(distance, so3::AngleBetween(chord, witness.sky));
          }
        }
        EXPECT_LT(distance * kRadToDeg, 0.05);
      }
    }
  };
  check_altitude(20);
  check_altitude(30);

  const int grazing_faces[]{ 1, 4, 2 };
  int grazing_slots[3];
  f.Resolve(grazing_faces, 3, grazing_slots);
  double sun[3];
  AltAzDegToSky(20, 0, sun);
  Corridor corridor(f.normals, f.polygons, grazing_slots, 3);
  const auto trace = TraceCausticLocus(f.normals, grazing_slots, 3, 1.31, sun, lowitz, &corridor);
  ASSERT_FALSE(trace.curves.empty());
  EXPECT_FALSE(trace.coverage.budget_truncated);
  int arcs = 0;
  for (const auto& curve : trace.curves) {
    for (const auto& segment : curve.segments) {
      EXPECT_EQ(segment.kind, CurveSegmentKind::kArc);
      arcs += segment.kind == CurveSegmentKind::kArc;
    }
  }
  EXPECT_GT(arcs, 0);
}

TEST(CausticContinuation, PoseCurveFromFiberAdaptsTraceResult) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);

  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);
  const double incident[3] = { -sun_dir[0], -sun_dir[1], -sun_dir[2] };

  // Construct a valid seed pose on {3, 5} and trace a real sky fiber from it.
  double seed_pose[9];
  EulerPoseDeg(237.7, 60.0, 0.0, seed_pose);
  double seg_dirs[9]{};
  double trans[2]{};
  PathOutputs po{};
  po.segment_directions = seg_dirs;
  po.interface_transmittances = trans;
  ASSERT_TRUE(EvaluatePath(f.normals, slots, 2, n, incident, seed_pose, &po));
  const double target_out[3] = { po.outgoing_direction[0], po.outgoing_direction[1], po.outgoing_direction[2] };
  const double target_sky[3] = { -target_out[0], -target_out[1], -target_out[2] };

  const IcePathMap map(f.normals, slots, 2, n, incident);
  const TargetChart chart = MakeTargetChart(target_out);
  ContinuationParams cp;
  cp.maximum_accepted_steps = 200;
  const TraceResult fiber = TraceFiber(map, chart, seed_pose, cp);
  ASSERT_GT(fiber.PoseCount(), 5);

  const PoseCurve curve = PoseCurveFromFiber(fiber, sun_dir, target_sky);
  EXPECT_EQ(curve.kind, PoseCurveKind::kSkyFiber);
  ASSERT_EQ(static_cast<int>(curve.nodes.size()), fiber.PoseCount());
  ASSERT_EQ(curve.segments.size(), 1u);
  EXPECT_EQ(curve.segments[0].kind, CurveSegmentKind::kPointImage);
  EXPECT_EQ(curve.coverage.closed, fiber.status == FiberStatus::kClosed);

  for (size_t i = 0; i < curve.nodes.size(); i++) {
    const PoseCurveNode& node = curve.nodes[i];
    EXPECT_DOUBLE_EQ(node.sky_speed, 0.0);
    EXPECT_LT(so3::AngleBetween(node.sky, target_sky), 1e-12);
    double u_check[3];
    WorldToBody(node.pose, sun_dir, u_check);
    EXPECT_LT(so3::AngleBetween(node.u, u_check), 1e-12);
    if (i > 0) {
      EXPECT_GT(node.arclength, curve.nodes[i - 1].arclength);
    }
  }

  // Chart-boundary termination maps explicitly to kDomainBoundary with detail_index = -1.
  TargetChart tight_chart = MakeTargetChart(target_out);
  tight_chart.minimum_dot = 1.0 - 1e-8;
  const TraceResult chart_exit = TraceFiber(map, tight_chart, seed_pose, cp);
  ASSERT_EQ(chart_exit.status, FiberStatus::kEventTerminated);
  ASSERT_EQ(chart_exit.reason, FiberReason::kChartBoundary);
  const PoseCurve chart_curve = PoseCurveFromFiber(chart_exit, sun_dir, target_sky);
  ASSERT_EQ(chart_curve.events.size(), 1u);
  EXPECT_EQ(chart_curve.events[0].kind, CurveEventKind::kDomainBoundary);
  EXPECT_EQ(chart_curve.events[0].detail_index, -1);
}

// =================================================================================================
// 2. C16 Prism 3-5 Column: Upper & Lower Tangent Arcs, Apex, Cliff Tail, Mirror Point-Image
// =================================================================================================

TEST(CausticContinuation, C16ColumnTangentArcsAndMirrorPointImage) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  const PoseManifold column = PoseManifold::Column();
  CausticContinuationParams params;
  const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, column, nullptr, params);

  EXPECT_FALSE(res.stop_requested);
  EXPECT_EQ(res.generic_rank, 2);
  ASSERT_GE(res.curves.size(), 2u);

  // Exact closed-form upper tangent arc apex: sun_alt + D_min(60 deg prism, n(550)).
  const double d_min_deg = (2.0 * std::asin(n * 0.5) - kPi / 3.0) * kRadToDeg;
  const double expected_apex_deg = 20.0 + d_min_deg;  // ~41.9159 deg

  double best_upper_apex_deg = -90.0;
  double upper_max_abs_az_deg = 0.0;
  double upper_min_alt_deg = 90.0;
  bool found_upper_arc = false;
  bool found_lower_arc = false;
  bool found_mirror_point_image = false;
  int total_checked_nodes = 0;

  for (const PoseCurve& curve : res.curves) {
    EXPECT_EQ(curve.kind, PoseCurveKind::kCaustic2D);
    if (curve.nodes.empty() || curve.segments.empty()) {
      ADD_FAILURE() << "Empty curve nodes or segments";
      continue;
    }

    // Segments must contiguously partition [0, nodes.size() - 1].
    EXPECT_EQ(curve.segments.front().start_idx, 0);
    EXPECT_EQ(curve.segments.back().end_idx, static_cast<int>(curve.nodes.size()) - 1);
    for (size_t s = 1; s < curve.segments.size(); s++) {
      EXPECT_EQ(curve.segments[s].start_idx, curve.segments[s - 1].end_idx);
    }

    // Check O(1) desingularized |J_reg| <= 1e-12 everywhere (including grazing Snell cliffs)
    // and raw |J| <= 1e-11 on well-conditioned interior nodes via independent Jet<2> evaluation.
    for (size_t i = 0; i < curve.nodes.size(); i++) {
      const PoseCurveNode& node = curve.nodes[i];
      if (i > 0) {
        EXPECT_GE(node.arclength, curve.nodes[i - 1].arclength);
      }
      if (i > 0 && i + 1 < curve.nodes.size()) {
        double j_ind = 0.0;
        double j_reg = 0.0;
        double min_snell_disc = 0.0;
        if (!IndependentSignedJacobian2D(f.normals, slots, 2, n, sun_dir, column, node.param, &j_ind, nullptr, nullptr,
                                         nullptr, &j_reg, &min_snell_disc)) {
          ADD_FAILURE() << "Independent evaluation invalid at node " << i;
          continue;
        }
        EXPECT_LE(std::fabs(j_reg), 1e-12) << "node " << i << " |J_reg|=" << std::fabs(j_reg);
        if (min_snell_disc >= 1e-2) {
          EXPECT_LE(std::fabs(j_ind), 1e-11) << "node " << i << " |J|=" << std::fabs(j_ind);
        }
        total_checked_nodes++;
      }
    }

    // Check arc and point-image segments.
    for (const CurveSegment& seg : curve.segments) {
      if (seg.kind == CurveSegmentKind::kPointImage) {
        // Mirror / constant-image branch sits at (-20 deg, 0 deg).
        double max_dist_from_mirror_deg = 0.0;
        double mirror_sky[3];
        AltAzDegToSky(-20.0, 0.0, mirror_sky);
        for (int i = seg.start_idx; i <= seg.end_idx; i++) {
          const double d = so3::AngleBetween(curve.nodes[static_cast<size_t>(i)].sky, mirror_sky) * kRadToDeg;
          max_dist_from_mirror_deg = std::max(max_dist_from_mirror_deg, d);
        }
        if (max_dist_from_mirror_deg < 1e-3 && seg.end_idx - seg.start_idx >= 5) {
          found_mirror_point_image = true;
          // Constant-image mirror segments must emit zero spurious kCusp events.
          const double s_lo = curve.nodes[static_cast<size_t>(seg.start_idx)].arclength;
          const double s_hi = curve.nodes[static_cast<size_t>(seg.end_idx)].arclength;
          int mirror_cusps = 0;
          for (const CurveEvent& ev : curve.events) {
            if (ev.kind == CurveEventKind::kCusp && ev.arclength >= s_lo - 1e-9 && ev.arclength <= s_hi + 1e-9) {
              mirror_cusps++;
            }
          }
          EXPECT_EQ(mirror_cusps, 0) << "Constant-image mirror emitted spurious kCusp events";
        }
      } else {
        double seg_max_alt = -90.0;
        double seg_min_alt = 90.0;
        double seg_max_abs_az = 0.0;
        double apex_near_az0_alt = -90.0;
        for (int i = seg.start_idx; i <= seg.end_idx; i++) {
          double alt = 0.0;
          double az = 0.0;
          SkyToAltAzDeg(curve.nodes[static_cast<size_t>(i)].sky, &alt, &az);
          seg_max_alt = std::max(seg_max_alt, alt);
          seg_min_alt = std::min(seg_min_alt, alt);
          seg_max_abs_az = std::max(seg_max_abs_az, std::fabs(az));
          if (std::fabs(az) < 2.0) {
            apex_near_az0_alt = std::max(apex_near_az0_alt, alt);
          }
        }
        if (apex_near_az0_alt > 40.0) {
          found_upper_arc = true;
          // Find the discrete node closest to az = 0 (minimum altitude at the gull-wing apex) and
          // also check 3-point quadratic interpolation at az = 0.
          int best_i = seg.start_idx;
          double min_abs_az = 1e9;
          for (int i = seg.start_idx; i <= seg.end_idx; i++) {
            double alt = 0.0;
            double az = 0.0;
            SkyToAltAzDeg(curve.nodes[static_cast<size_t>(i)].sky, &alt, &az);
            if (std::fabs(az) < min_abs_az) {
              min_abs_az = std::fabs(az);
              best_i = i;
            }
          }
          double alt_node = 0.0;
          double az_node = 0.0;
          SkyToAltAzDeg(curve.nodes[static_cast<size_t>(best_i)].sky, &alt_node, &az_node);
          best_upper_apex_deg = alt_node;
          if (best_i > seg.start_idx && best_i < seg.end_idx) {
            double y[3];
            double x[3];
            for (int k = 0; k < 3; k++) {
              SkyToAltAzDeg(curve.nodes[static_cast<size_t>(best_i - 1 + k)].sky, &y[k], &x[k]);
            }
            const double l0 = (-x[1]) * (-x[2]) / ((x[0] - x[1]) * (x[0] - x[2]));
            const double l1 = (-x[0]) * (-x[2]) / ((x[1] - x[0]) * (x[1] - x[2]));
            const double l2 = (-x[0]) * (-x[1]) / ((x[2] - x[0]) * (x[2] - x[1]));
            const double alt_quad_at_0 = l0 * y[0] + l1 * y[1] + l2 * y[2];
            EXPECT_NEAR(alt_quad_at_0, expected_apex_deg, 1e-4);
          }
          upper_max_abs_az_deg = std::max(upper_max_abs_az_deg, seg_max_abs_az);
          upper_min_alt_deg = std::min(upper_min_alt_deg, seg_min_alt);
          // Both tails of the upper tangent arc must terminate cleanly at kOpticalBoundary right
          // on the Snell cliff (never prematurely at kLocusSingularity).
          int upper_opt_bnds = 0;
          int upper_sings = 0;
          const double inc[3] = { -sun_dir[0], -sun_dir[1], -sun_dir[2] };
          for (const CurveEvent& ev : curve.events) {
            if (ev.kind == CurveEventKind::kOpticalBoundary) {
              upper_opt_bnds++;
              EXPECT_GE(ev.detail_index, 0);
              double out_dir[3];
              ChainDomain dom;
              double mbuf[kMaxDomainMargins]{};
              dom.margins = mbuf;
              const bool ok = TracePathChain<double>(f.normals, slots, 2, n, inc, ev.pose, out_dir, nullptr, &dom);
              const OpticalMarginVerdict v = ClassifyChainMargins(ok, dom, 2);
              EXPECT_LT(v.min_effective_margin, 1e-4) << "Upper tangent arc tail stopped far from optical boundary";
            } else if (ev.kind == CurveEventKind::kLocusSingularity) {
              upper_sings++;
            }
          }
          EXPECT_EQ(upper_opt_bnds, 2) << "Both upper tangent arc tails must terminate at kOpticalBoundary";
          EXPECT_EQ(upper_sings, 0) << "Upper tangent arc must not falsely terminate at kLocusSingularity";
        }
        if (seg_min_alt < 0.0 && seg_max_alt > -15.0) {
          found_lower_arc = true;
        }
      }
    }
  }

  EXPECT_GT(total_checked_nodes, 100);
  EXPECT_TRUE(found_upper_arc) << "Upper tangent arc not recovered";
  EXPECT_TRUE(found_lower_arc) << "Lower tangent arc not recovered";
  EXPECT_TRUE(found_mirror_point_image) << "C16 constant-image mirror branch not segmented as kPointImage";
  EXPECT_NEAR(best_upper_apex_deg, 41.916, 1e-2);
  EXPECT_NEAR(best_upper_apex_deg, expected_apex_deg, 1e-3);
  // Full cliff-hugging tail of the upper tangent arc reaches far out in azimuth (> 45 deg) and
  // dips down below 20 deg altitude (near the grazing exit optical cliff).
  EXPECT_GT(upper_max_abs_az_deg, 45.0) << "Upper tangent arc cliff tail truncated prematurely";
  EXPECT_LT(upper_min_alt_deg, 20.0) << "Upper tangent arc cliff tail did not reach low altitude";
}

TEST(CausticContinuation, ColumnBasalReflectionCrossesTransverseJunction) {
  const PrismFixture f(2.0);
  const int faces[] = { 3, 1, 5 };
  int slots[3];
  f.Resolve(faces, 3, slots);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  double mirror[3];
  AltAzDegToSky(20.0, 180.0, mirror);
  // Shift both periodic charts as well as exercising refinement across the gradient reversal.
  for (int variant = 0; variant < 5; ++variant) {
    SCOPED_TRACE(variant);
    auto manifold = PoseManifold::Column();
    if (variant == 2) {
      for (int ax : { PoseManifold::kAxisAzimuth, PoseManifold::kAxisRoll }) {
        manifold.axes[ax].min_val = -kPi;
        manifold.axes[ax].max_val = kPi;
      }
    }
    if (variant == 4) {
      manifold.axes[PoseManifold::kAxisAzimuth].min_val = 0.01369;
      manifold.axes[PoseManifold::kAxisRoll].min_val = 0.02997;
      for (int ax : { PoseManifold::kAxisAzimuth, PoseManifold::kAxisRoll }) {
        manifold.axes[ax].max_val = manifold.axes[ax].min_val + 2.0 * kPi;
      }
    }
    CausticContinuationParams params;
    params.refine_chords = variant != 0;
    if (variant == 3) {
      params.seed_grid_n = 48;
      params.initial_step = 0.01;
      params.max_step = 0.02;
    }
    const caustic_detail::Context2D ctx{ f.normals, slots, 3, 1.31, sun, manifold, 0, 2, params };
    const auto result = TraceCausticLocus(f.normals, slots, 3, 1.31, sun, manifold, nullptr, params);
    int arc_count = 0, crossing_count = 0;
    for (const auto& curve : result.curves) {
      bool arc = false;
      for (const auto& segment : curve.segments) {
        arc |= segment.kind == CurveSegmentKind::kArc;
      }
      arc_count += arc;
      EXPECT_EQ(curve.kind, PoseCurveKind::kCaustic2D);
      if (curve.nodes.empty() || curve.segments.empty()) {
        ADD_FAILURE() << "Empty curve";
        continue;
      }
      EXPECT_EQ(curve.segments.front().start_idx, 0);
      EXPECT_EQ(curve.segments.back().end_idx, static_cast<int>(curve.nodes.size()) - 1);
      for (size_t i = 1; i < curve.segments.size(); ++i) {
        EXPECT_EQ(curve.segments[i - 1].end_idx, curve.segments[i].start_idx);
      }
      bool high = false, low = false, wrapped = false, crossed = false;
      double previous_velocity[3]{};
      for (size_t i = 0; i < curve.nodes.size(); ++i) {
        const auto& node = curve.nodes[i];
        const double q[] = { node.param[0], node.param[2] };
        const auto e = caustic_detail::Evaluate2DJet2(ctx, q, nullptr, false);
        if (!e.valid || !(e.grad_reg_norm > 0.0)) {
          ADD_FAILURE() << "Invalid or singular node " << i;
          continue;
        }
        EXPECT_LE(std::fabs(e.j_reg) / e.grad_reg_norm, params.residual_tol);
        double independent_j;
        EXPECT_TRUE(IndependentSignedJacobian2D(f.normals, slots, 3, 1.31, sun, manifold, node.param, &independent_j));
        if (i > 0) {
          EXPECT_GT(node.arclength, curve.nodes[i - 1].arclength);
        }
        const double roll = AngleDiffDeg(node.param[2] * kRadToDeg, 0.0);
        high |= roll > 35.0 && roll < 45.0;
        low |= roll < -25.0;
        wrapped |= std::fabs(roll) < 2.0;
        double velocity[3];
        for (int k = 0; k < 3; ++k) {
          velocity[k] = e.x1[k] * node.tangent[0] + e.x2[k] * node.tangent[2];
        }
        if (arc) {
          EXPECT_GT(node.sky_speed, params.speed_tol * node.sigma1);
          if (i > 0) {
            EXPECT_GT(so3::Dot3(previous_velocity, velocity), 0.0);
            const auto& prev = curve.nodes[i - 1];
            const double prev_roll = AngleDiffDeg(prev.param[2] * kRadToDeg, 0.0);
            if ((roll - 30.0) * (prev_roll - 30.0) < 0.0 && std::fabs(roll - prev_roll) < 5.0) {
              crossed = true;
              EXPECT_NEAR(WrapAngleDeg(node.param[0] * kRadToDeg), 203.2855, 3.0);
              EXPECT_LT(so3::AngleBetween(node.sky, mirror), 0.08);
              EXPECT_GT(node.tangent[0] * prev.tangent[0] + node.tangent[2] * prev.tangent[2],
                        std::cos(params.max_turning_angle));
            }
          }
        }
        so3::Copy3(velocity, previous_velocity);
      }
      if (arc) {
        // The nearby stationary arm is not covered by either moving arc, even near the crossing.
        caustic_detail::Seed2D mirror_seed;
        mirror_seed.q[0] = 3.5479817352882139;
        mirror_seed.q[1] = kPi / 6.0;
        mirror_seed.eval = caustic_detail::Evaluate2DJet2(ctx, mirror_seed.q, nullptr, false);
        EXPECT_TRUE(mirror_seed.eval.valid);
        EXPECT_GT(mirror_seed.eval.grad_reg_norm, params.grad_tol);
        EXPECT_FALSE(caustic_detail::IsSeedCoveredByCurves(ctx, mirror_seed, { curve }));
      }
      if (crossed) {
        ++crossing_count;
        EXPECT_TRUE(high && low && wrapped);
        EXPECT_FALSE(curve.coverage.closed);
        EXPECT_FALSE(curve.coverage.budget_truncated);
        for (const auto& segment : curve.segments) {
          EXPECT_EQ(segment.kind, CurveSegmentKind::kArc);
        }
        for (const auto& event : curve.events) {
          EXPECT_NE(event.kind, CurveEventKind::kLocusSingularity);
          EXPECT_GE(event.arclength, 0.0);
          EXPECT_LE(event.arclength, curve.nodes.back().arclength);
        }
      }
    }
    EXPECT_EQ(arc_count, 2);
    EXPECT_EQ(crossing_count, 1);
  }
}

TEST(CausticContinuation, LowitzPointImageArmsPairAcrossHessianSaddle) {
  const PrismFixture f;
  const int faces[] = { 4, 2, 8, 6 };
  int slots[4];
  f.Resolve(faces, 4, slots);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  for (int variant = 0; variant < 3; ++variant) {
    SCOPED_TRACE(variant);
    auto manifold = PoseManifold::Lowitz();
    CausticContinuationParams params;
    params.refine_chords = variant != 0;
    if (variant == 1) {
      for (int ax : { 0, 1 }) {
        manifold.axes[ax].min_val += 0.01369;
        manifold.axes[ax].max_val += 0.01369;
      }
    } else if (variant == 2) {
      params.seed_grid_n = 48;
      params.initial_step = 0.01;
      params.max_step = 0.02;
    }
    const auto result = TraceCausticLocus(f.normals, slots, 4, 1.31, sun, manifold, nullptr, params);
    EXPECT_FALSE(result.coverage.budget_truncated);
    EXPECT_EQ(result.coverage.unresolved_singularities, 0);
    int moving_crossings = 0, point_crossings = 0;
    for (const auto& curve : result.curves) {
      EXPECT_FALSE(curve.coverage.budget_truncated);
      EXPECT_EQ(curve.coverage.unresolved_singularities, 0);
      bool point = std::all_of(curve.segments.begin(), curve.segments.end(),
                               [](const CurveSegment& seg) { return seg.kind == CurveSegmentKind::kPointImage; });
      for (size_t i = 1; i < curve.nodes.size(); ++i) {
        const auto& a = curve.nodes[i - 1];
        const auto& b = curve.nodes[i];
        const double az_a = AngleDiffDeg(a.param[0] * kRadToDeg, 140.9192);
        const double az_b = AngleDiffDeg(b.param[0] * kRadToDeg, 140.9192);
        const double zen_a = AngleDiffDeg(a.param[1] * kRadToDeg, -90);
        const double zen_b = AngleDiffDeg(b.param[1] * kRadToDeg, -90);
        if (std::max(std::fabs(az_a), std::fabs(az_b)) > 2 || std::max(std::fabs(zen_a), std::fabs(zen_b)) > 2)
          continue;
        if (point && zen_a * zen_b < 0)
          ++point_crossings;
        if (!point && az_a * az_b < 0)
          ++moving_crossings;
      }
      for (const auto& event : curve.events)
        EXPECT_NE(event.kind, CurveEventKind::kLocusSingularity);
      if (point)
        for (const auto& node : curve.nodes) {
          // 1e-9 rad covers 2 * 200 nodes * (residual_tol + 64 eps) * sigma1<=2 of accumulated sky error.
          EXPECT_LT(so3::AngleBetween(node.sky, curve.nodes.front().sky), 1e-9);
        }
    }
    EXPECT_EQ(moving_crossings, 1);
    EXPECT_EQ(point_crossings, 1);
  }
}

TEST(CausticContinuation, JunctionHessianMatchesIndependentJacobianDifferences) {
  const PrismFixture f;
  double sun[3];
  AltAzDegToSky(20, 0, sun);
  for (bool slab : { false, true }) {
    SCOPED_TRACE(slab);
    const std::vector<int> faces = slab ? std::vector<int>{ 4, 2, 8, 6 } : std::vector<int>{ 3, 1, 5 };
    int slots[4];
    f.Resolve(faces.data(), static_cast<int>(faces.size()), slots);
    const auto manifold = slab ? PoseManifold::Lowitz() : PoseManifold::Column();
    const int ax1 = slab ? 1 : 2;
    CausticContinuationParams params;
    const caustic_detail::Context2D ctx{ f.normals, slots, static_cast<int>(faces.size()), 1.31, sun, manifold, 0,
                                         ax1,       params };
    const double q[] = { (slab ? 140.9 : 203.28) * kDegToRad, (slab ? -89.8 : 30.01) * kDegToRad };
    double hessian[2][2];
    if (!caustic_detail::EvaluateJunctionHessian(ctx, q, hessian)) {
      ADD_FAILURE() << "Exact junction Hessian unavailable";
      continue;
    }
    auto independent = [&](double x, double y) {
      double param[] = { x, manifold.axes[1].value, manifold.axes[2].value };
      param[ax1] = y;
      double j = 0, j_reg = 0, disc = 0;
      EXPECT_TRUE(IndependentSignedJacobian2D(f.normals, slots, static_cast<int>(faces.size()), 1.31, sun, manifold,
                                              param, &j, nullptr, nullptr, nullptr, &j_reg, &disc));
      // On this exact slab, min(entry_disc, exit_disc) is the canceled exit factor.
      return slab ? j_reg / disc : j_reg;
    };
    constexpr double h = 5e-4;
    const double center = independent(q[0], q[1]);
    // Fourth-order Richardson differences separate truncation error of the
    // independent first-order trace from the production exact-AD Hessian.
    for (int a = 0; a < 2; ++a) {
      auto diagonal = [&](double step) {
        double lo[] = { q[0], q[1] }, hi[] = { q[0], q[1] };
        lo[a] -= step;
        hi[a] += step;
        return (independent(lo[0], lo[1]) - 2 * center + independent(hi[0], hi[1])) / (step * step);
      };
      EXPECT_NEAR(hessian[a][a], (4 * diagonal(h / 2) - diagonal(h)) / 3, 2e-6);
    }
    auto mixed = [&](double step) {
      return (independent(q[0] + step, q[1] + step) - independent(q[0] + step, q[1] - step) -
              independent(q[0] - step, q[1] + step) + independent(q[0] - step, q[1] - step)) /
             (4 * step * step);
    };
    EXPECT_NEAR(hessian[0][1], (4 * mixed(h / 2) - mixed(h)) / 3, 2e-6);
    EXPECT_NEAR(hessian[0][1], hessian[1][0], 1e-12);
    EXPECT_LT(hessian[0][0] * hessian[1][1] - hessian[0][1] * hessian[1][0], 0);
  }
}

TEST(CausticContinuation, SlabQuadraticGrazingReachesOpticalBoundary) {
  const PrismFixture f;
  const int faces[] = { 4, 2, 8, 6 };
  int slots[4];
  f.Resolve(faces, 4, slots);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  const auto manifold = PoseManifold::Lowitz();
  CausticContinuationParams params;
  params.refine_chords = false;
  const caustic_detail::Context2D ctx{ f.normals, slots, 4, 1.31, sun, manifold, 0, 1, params };
  EXPECT_TRUE(ctx.exact_slab);
  const auto result = TraceCausticLocus(f.normals, slots, 4, 1.31, sun, manifold, nullptr, params);
  EXPECT_FALSE(result.coverage.budget_truncated);
  EXPECT_EQ(result.coverage.unresolved_singularities, 0);
  int quadratic_endpoints = 0;
  for (const auto& curve : result.curves) {
    for (const auto* node : { &curve.nodes.front(), &curve.nodes.back() }) {
      const double q[] = { node->param[0], node->param[1] };
      const auto e = caustic_detail::Evaluate2DJet2(ctx, q, nullptr, false);
      EXPECT_TRUE(e.valid);
      EXPECT_LE(e.margin.min_effective_margin, 1e-9);
      const double incidence = e.margin.margins[0];
      const double exit_disc = e.margin.margins[5];
      EXPECT_NEAR(exit_disc, incidence * incidence, 1e-15);
      if (incidence < 2e-4) {
        ++quadratic_endpoints;
        // The continuation reaches the declared Snell clearance, rather than
        // stopping at a spurious zero of a quadratic carrier in the interior.
        EXPECT_NEAR(exit_disc, kSnellEventTolerance, 1e-10);
        EXPECT_TRUE(std::isfinite(e.grad_reg_norm));
        EXPECT_GT(e.grad_reg_norm, params.grad_tol);
      }
    }
  }
  EXPECT_GE(quadratic_endpoints, 2);
}

TEST(CausticContinuation, ColumnMultipleReflectionsRemainPointImages) {
  const PrismFixture f(2.0);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  for (const auto& faces : { std::vector<int>{ 3, 5, 1, 7 }, std::vector<int>{ 3, 1, 5, 7 } }) {
    int slots[4];
    f.Resolve(faces.data(), 4, slots);
    CausticContinuationParams params;
    const auto production = TraceCausticLocus(f.normals, slots, 4, 1.31, sun, PoseManifold::Column(), nullptr, params);
    EXPECT_FALSE(production.curves.empty());
    for (const auto& curve : production.curves) {
      for (const auto& node : curve.nodes) {
        EXPECT_LT(so3::AngleBetween(node.sky, curve.nodes.front().sky), 1e-10);
      }
    }
    // Tight projection separates the stationary image from residual-driven tangent noise
    // near the singular endpoints of these mirror paths.
    params.residual_tol = 1e-14;
    const auto result = TraceCausticLocus(f.normals, slots, 4, 1.31, sun, PoseManifold::Column(), nullptr, params);
    EXPECT_FALSE(result.curves.empty());
    int point_edges = 0;
    for (const auto& curve : result.curves) {
      for (const auto& segment : curve.segments) {
        EXPECT_EQ(segment.kind, CurveSegmentKind::kPointImage)
            << "path second=" << faces[1] << " segment=" << segment.start_idx << ":" << segment.end_idx;
        point_edges += segment.end_idx - segment.start_idx;
      }
      for (const auto& event : curve.events) {
        EXPECT_NE(event.kind, CurveEventKind::kCusp);
      }
    }
    EXPECT_GT(point_edges, 0);
  }
}

// =================================================================================================
// 3. Lowitz 3-5 (sun 15 deg & 20 deg): Main + Near-Sun Branches & Antisymmetry about az = 270 deg
// =================================================================================================

TEST(CausticContinuation, LowitzMainAndNearSunBranchesAndAntisymmetry) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);
  const PoseManifold lowitz = PoseManifold::Lowitz(0.0);

  for (const double sun_alt_deg : { 15.0, 20.0 }) {
    double sun_dir[3];
    AltAzDegToSky(sun_alt_deg, 0.0, sun_dir);

    CausticContinuationParams params;
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, lowitz, nullptr, params);
    if (res.generic_rank != 2 || res.curves.size() < 2u) {
      ADD_FAILURE() << "Lowitz sun_alt=" << sun_alt_deg << " rank=" << res.generic_rank
                    << " curves=" << res.curves.size();
      continue;
    }

    // Collect all interior nodes to verify |J_reg| <= 1e-12 everywhere, raw |J| <= 1e-11 on
    // well-conditioned interior nodes, and branch coverage.
    std::vector<PoseCurveNode> all_nodes;
    bool has_main_fold = false;
    bool has_left_side_branch = false;
    bool has_right_side_branch = false;

    for (const PoseCurve& curve : res.curves) {
      EXPECT_EQ(curve.kind, PoseCurveKind::kCaustic2D);
      double c_min_az = 180.0;
      double c_max_az = -180.0;
      double c_max_alt = -90.0;
      for (size_t i = 1; i + 1 < curve.nodes.size(); i++) {
        const PoseCurveNode& node = curve.nodes[i];
        double j_ind = 0.0;
        double j_reg = 0.0;
        double min_snell_disc = 0.0;
        if (!IndependentSignedJacobian2D(f.normals, slots, 2, n, sun_dir, lowitz, node.param, &j_ind, nullptr, nullptr,
                                         nullptr, &j_reg, &min_snell_disc)) {
          ADD_FAILURE() << "Independent evaluation invalid at sun_alt=" << sun_alt_deg << " node " << i;
          continue;
        }
        EXPECT_LE(std::fabs(j_reg), 1e-12) << "sun_alt=" << sun_alt_deg << " |J_reg|=" << std::fabs(j_reg);
        if (min_snell_disc >= 1e-2) {
          EXPECT_LE(std::fabs(j_ind), 1e-11) << "sun_alt=" << sun_alt_deg << " |J|=" << std::fabs(j_ind);
        }
        all_nodes.push_back(node);

        double alt = 0.0;
        double az = 0.0;
        SkyToAltAzDeg(node.sky, &alt, &az);
        c_min_az = std::min(c_min_az, az);
        c_max_az = std::max(c_max_az, az);
        c_max_alt = std::max(c_max_alt, alt);
      }
      if (c_min_az < -15.0 && c_max_az > 15.0 && c_max_alt > sun_alt_deg + 20.0) {
        has_main_fold = true;
      }
      if (c_min_az > 25.0 && std::fabs(c_max_alt - sun_alt_deg) < 2.0) {
        has_right_side_branch = true;
      }
      if (c_max_az < -25.0 && std::fabs(c_max_alt - sun_alt_deg) < 2.0) {
        has_left_side_branch = true;
      }
    }

    EXPECT_TRUE(has_main_fold) << "Main Lowitz fold branch missing for sun_alt=" << sun_alt_deg;
    EXPECT_TRUE(has_left_side_branch && has_right_side_branch)
        << "Symmetric Lowitz side branches missing for sun_alt=" << sun_alt_deg;

    // Verify exact antisymmetry about azimuth = 270 deg:
    // For face sequence 3-5 at roll = 0, reflecting (az, zenith) -> (540 deg - az, 180 deg - zenith)
    // maps J(q) -> -J(q) (or +J(q) on the locus J = 0) and reflects sky azimuth az_sky -> -az_sky
    // while keeping sky altitude invariant! Check that every continued point's mirror partner is
    // also a valid J = 0 point (independent white-box check) AND is covered by a traced curve.
    int verified_symmetric = 0;
    for (size_t idx = 0; idx < all_nodes.size(); idx += std::max<size_t>(1, all_nodes.size() / 40)) {
      const PoseCurveNode& node = all_nodes[idx];
      const double az_deg = WrapAngleDeg(node.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
      const double z_deg = node.param[PoseManifold::kAxisZenith] * kRadToDeg;
      const double sym_az_deg = WrapAngleDeg(540.0 - az_deg);
      const double sym_z_deg = 180.0 - z_deg;

      // Test both candidate mirror maps: (540 - az, z) and (540 - az, 180 - z).
      double param_same_z[3] = { sym_az_deg * kDegToRad, z_deg * kDegToRad, 0.0 };
      double param_flip_z[3] = { sym_az_deg * kDegToRad, sym_z_deg * kDegToRad, 0.0 };
      double j_same = 1.0;
      double j_flip = 1.0;
      double j_reg_same = 1.0;
      double j_reg_flip = 1.0;
      const bool ok_same = IndependentSignedJacobian2D(f.normals, slots, 2, n, sun_dir, lowitz, param_same_z, &j_same,
                                                       nullptr, nullptr, nullptr, &j_reg_same);
      const bool ok_flip = IndependentSignedJacobian2D(f.normals, slots, 2, n, sun_dir, lowitz, param_flip_z, &j_flip,
                                                       nullptr, nullptr, nullptr, &j_reg_flip);
      const bool same_on_locus = ok_same && std::fabs(j_reg_same) < 1e-10;
      const bool flip_on_locus = ok_flip && std::fabs(j_reg_flip) < 1e-10;
      if (!(same_on_locus || flip_on_locus)) {
        ADD_FAILURE() << "No symmetric partner on J=0 for (az=" << az_deg << ", z=" << z_deg << ")";
        continue;
      }

      const double target_az_deg = sym_az_deg;
      const double target_z_deg = same_on_locus ? z_deg : sym_z_deg;

      // Verify the symmetric partner is covered by our traced curves within 2 deg in parameter space.
      double min_param_dist_deg = 1e9;
      for (const PoseCurveNode& other : all_nodes) {
        const double o_az = WrapAngleDeg(other.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
        const double o_z = other.param[PoseManifold::kAxisZenith] * kRadToDeg;
        const double d = std::hypot(AngleDiffDeg(o_az, target_az_deg), AngleDiffDeg(o_z, target_z_deg));
        min_param_dist_deg = std::min(min_param_dist_deg, d);
      }
      EXPECT_LT(min_param_dist_deg, 2.5) << "Symmetric partner (az=" << target_az_deg << ", z=" << target_z_deg
                                         << ") not recovered by continuation (sun_alt=" << sun_alt_deg << ")";
      verified_symmetric++;
    }
    EXPECT_GT(verified_symmetric, 10);
  }
}

// =================================================================================================
// 4. Parallel Collapsed Paths (kCollapsed2D) and Near-Degenerate Point-Image vs Arc Separation
// =================================================================================================

TEST(CausticContinuation, ParallelPathsAndPoleSpinClassifyAsCollapsed2D) {
  const PrismFixture f;
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  // Case A: Basal parallel slab {1, 2} on Column -> rank 0 collapse at the sun.
  {
    int slots[2];
    const int faces[2] = { 1, 2 };
    f.Resolve(faces, 2, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, PoseManifold::Column());
    EXPECT_EQ(res.generic_rank, 0);
    ASSERT_EQ(res.curves.size(), 1u);
    EXPECT_EQ(res.curves[0].kind, PoseCurveKind::kCollapsed2D);
    ASSERT_EQ(res.curves[0].segments.size(), 1u);
    EXPECT_EQ(res.curves[0].segments[0].kind, CurveSegmentKind::kPointImage);
    EXPECT_LT(so3::AngleBetween(res.curves[0].nodes[0].sky, sun_dir) * kRadToDeg, 1e-6);
  }

  // Case B: Opposite parallel prism faces {3, 6} on Lowitz -> rank 0 collapse at the sun.
  {
    int slots[2];
    const int faces[2] = { 3, 6 };
    f.Resolve(faces, 2, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, PoseManifold::Lowitz(0.0));
    EXPECT_EQ(res.generic_rank, 0);
    ASSERT_EQ(res.curves.size(), 1u);
    EXPECT_EQ(res.curves[0].kind, PoseCurveKind::kCollapsed2D);
    EXPECT_EQ(res.curves[0].segments[0].kind, CurveSegmentKind::kPointImage);
    EXPECT_LT(so3::AngleBetween(res.curves[0].nodes[0].sky, sun_dir) * kRadToDeg, 1e-6);
  }

  // Case C: Parallel-equivalent internal path {3, 5, 6, 8} (two reflections on 5,6 rotate entry 3
  // to exit 8) and basal-mirror path {3, 1, 6} on Column -> rank 1 kCollapsed2D.
  {
    int slots[4];
    const int faces[4] = { 3, 5, 6, 8 };
    f.Resolve(faces, 4, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 4, n, sun_dir, PoseManifold::Column());
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      EXPECT_EQ(c.kind, PoseCurveKind::kCollapsed2D);
    }
  }
  {
    int slots[3];
    const int faces[3] = { 3, 1, 6 };
    f.Resolve(faces, 3, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 3, n, sun_dir, PoseManifold::Column());
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      EXPECT_EQ(c.kind, PoseCurveKind::kCollapsed2D);
    }
    // Independent 2D coverage check: every valid pose on the original 2D Column manifold (including
    // poses like (az = 132 deg, roll = 70 deg) that are infeasible at the best-margin roll slice)
    // must map close to the returned rank-1 sky image.
    const double inc[3] = { -sun_dir[0], -sun_dir[1], -sun_dir[2] };
    auto check_pose_covered = [&](double az_deg, double roll_deg) {
      double pose[9];
      EulerPoseDeg(az_deg, 90.0, roll_deg, pose);
      double out_dir[3];
      if (!TracePathChain<double>(f.normals, slots, 3, n, inc, pose, out_dir, nullptr, nullptr)) {
        return;
      }
      const double sky[3] = { -out_dir[0], -out_dir[1], -out_dir[2] };
      double best_deg = 180.0;
      for (const PoseCurve& c : res.curves) {
        for (const PoseCurveNode& nd : c.nodes) {
          best_deg = std::min(best_deg, so3::AngleBetween(sky, nd.sky) * kRadToDeg);
        }
      }
      EXPECT_LT(best_deg, 3.0) << "Rank-1 image missed valid pose (az=" << az_deg << ", roll=" << roll_deg << ")";
    };
    check_pose_covered(132.0, 70.0);
    for (int ai = 0; ai < 36; ai++) {
      for (int ri = 0; ri < 18; ri++) {
        check_pose_covered(10.0 * ai + 2.0, 20.0 * ri + 5.0);
      }
    }
  }

  // Case D: Euler pole spin chart TiltedSpin(0.0) on {3, 5} -> generator rank loss explicitly
  // flagged via kDomainBoundary on kAxisZenith alongside the collapsed 1D image.
  {
    int slots[2];
    const int faces[2] = { 3, 5 };
    f.Resolve(faces, 2, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, PoseManifold::TiltedSpin(0.0));
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    int zenith_pole_events = 0;
    for (const PoseCurve& c : res.curves) {
      EXPECT_EQ(c.kind, PoseCurveKind::kCollapsed2D);
      EXPECT_GT(c.nodes.size(), 10u);
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kDomainBoundary && ev.detail_index == PoseManifold::kAxisZenith) {
          zenith_pole_events++;
        }
      }
    }
    EXPECT_GT(zenith_pole_events, 0) << "Euler pole singularity must emit kDomainBoundary on kAxisZenith";
  }

  // Case E: TiltedSpin(89.99) breaks the mirror identity on {3, 5}, so no kPointImage segment.
  {
    int slots[2];
    const int faces[2] = { 3, 5 };
    f.Resolve(faces, 2, slots);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, PoseManifold::TiltedSpin(89.99));
    EXPECT_EQ(res.generic_rank, 2);
    for (const PoseCurve& c : res.curves) {
      for (const CurveSegment& seg : c.segments) {
        EXPECT_EQ(seg.kind, CurveSegmentKind::kArc);
      }
    }
  }
}

// =================================================================================================
// 5. Parry 3-5 and Plate 3-5 1D Manifolds via TraceFamily1D
// =================================================================================================

TEST(CausticContinuation, ParryAndPlate1DManifoldsAndParhelionStationaryPoint) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  // Parry 3-5: ordered trajectory with optical boundary endpoints.
  {
    const CausticTraceResult res = TraceFamily1D(f.normals, slots, 2, n, sun_dir, PoseManifold::Parry(0.0));
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    int optical_boundaries = 0;
    for (const PoseCurve& curve : res.curves) {
      EXPECT_EQ(curve.kind, PoseCurveKind::kFamily1D);
      EXPECT_GT(curve.nodes.size(), 5u);
      for (size_t i = 1; i < curve.nodes.size(); i++) {
        EXPECT_GT(curve.nodes[i].arclength, curve.nodes[i - 1].arclength);
        EXPECT_LT(so3::AngleBetween(curve.nodes[i].sky, curve.nodes[i - 1].sky) * kRadToDeg, 10.0);
      }
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kOpticalBoundary) {
          optical_boundaries++;
          EXPECT_GE(ev.detail_index, 0);
        }
      }
    }
    EXPECT_GE(optical_boundaries, 2);
  }

  // Plate 3-5 (parhelion): ordered trajectory, optical boundary endpoints, and exact stationary
  // point at the parhelion inner edge (Bravais effective-index minimum deviation).
  {
    const CausticTraceResult res = TraceFamily1D(f.normals, slots, 2, n, sun_dir, PoseManifold::Plate());
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());

    const double sin_h = std::sin(20.0 * kDegToRad);
    const double cos_h = std::cos(20.0 * kDegToRad);
    const double n_eff = std::sqrt((n * n - sin_h * sin_h) / (cos_h * cos_h));
    const double expected_parhelion_az_deg = (2.0 * std::asin(n_eff * 0.5) - kPi / 3.0) * kRadToDeg;

    int optical_boundaries = 0;
    int stationary_points = 0;
    for (const PoseCurve& curve : res.curves) {
      EXPECT_EQ(curve.kind, PoseCurveKind::kFamily1D);
      for (const PoseCurveNode& node : curve.nodes) {
        double alt = 0.0;
        double az = 0.0;
        SkyToAltAzDeg(node.sky, &alt, &az);
        // Every parhelion ray from a horizontal plate sits on the parhelic circle at alt == sun_alt.
        EXPECT_NEAR(alt, 20.0, 1e-9);
      }
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kOpticalBoundary) {
          optical_boundaries++;
          EXPECT_GE(ev.detail_index, 0);
        } else if (ev.kind == CurveEventKind::kStationaryPoint) {
          stationary_points++;
          double alt = 0.0;
          double az = 0.0;
          SkyToAltAzDeg(ev.sky, &alt, &az);
          EXPECT_NEAR(alt, 20.0, 1e-6);
          EXPECT_NEAR(std::fabs(az), expected_parhelion_az_deg, 1e-4);
        }
      }
    }
    EXPECT_GE(optical_boundaries, 2);
    EXPECT_GE(stationary_points, 1) << "Parhelion inner-edge stationary point not detected";
  }
}

// =================================================================================================
// This oracle does not call the fiber kernel, PathIntrinsic's U route, or its quadrature.
// It integrates world-pose EvaluatePath + finite Corridor on a staggered uniform midpoint grid.
struct FiberOracle {
  double integral = 0.0, weighted = 0.0, peak = 0.0;
  int lobes = 0, partial = 0, total = 0;
};

FiberOracle DenseRollOracle(const PrismFixture& f, const std::vector<int>& slots, const double sun[3],
                            const PoseCurveNode& base, const PoseManifold& manifold, const AxisPoseDensity& density,
                            int cells = 8192, double index = 1.31) {
  Corridor corridor(f.normals, f.polygons, slots.data(), static_cast<int>(slots.size()));
  const double incident[3] = { -sun[0], -sun[1], -sun[2] };
  const auto& axis = manifold.axes[2];
  const double df = (axis.max_val - axis.min_val) / cells;
  FiberOracle result;
  bool first_open = false, last_open = false;
  for (int i = 0; i < cells; ++i) {
    double pose[9], body[3], directions[3 * (kMaxFaceCount + 1)], factors[kMaxFaceCount];
    EulerPose(base.param[0], base.param[1], axis.min_val + (i + 0.5) * df, pose);
    PathOutputs out{};
    out.segment_directions = directions;
    out.interface_transmittances = factors;
    const bool valid =
        EvaluatePath(f.normals, slots.data(), static_cast<int>(slots.size()), index, incident, pose, &out);
    WorldToBody(pose, incident, body);
    const double area = valid ? corridor.Evaluate(body, index).value : 0.0;
    const double weight = area * out.fresnel_transmission;
    const bool open = area > 0.0;
    result.lobes += open && !last_open;
    if (i == 0) {
      first_open = open;
    }
    last_open = open;
    result.integral += df * weight;
    std::array<double, 9> rotation;
    std::copy_n(pose, 9, rotation.begin());
    result.weighted += df * weight * density.Evaluate(rotation).value;
    result.peak = std::max(result.peak, weight);
    if (open && slots.size() > 2) {
      double outgoing[3];
      ChainInterfaceDiagnostics<double> diag;
      if (TracePathChain<double>(f.normals, slots.data(), static_cast<int>(slots.size()), index, incident, pose,
                                 outgoing, nullptr, nullptr, &diag)) {
        for (size_t k = 1; k + 1 < slots.size(); ++k) {
          result.partial += diag.discriminant[k] > 0.0;
          result.total += diag.discriminant[k] < 0.0;
        }
      }
    }
  }
  if (axis.periodic && first_open && last_open && result.lobes > 1) {
    --result.lobes;
  }
  return result;
}

CrystalShape FiberPrism(double height) {
  CrystalShape shape;
  shape.height = height;
  std::fill_n(shape.face_distance, 6, 1.0);
  return shape;
}

AxisPoseDensity FiberDensity(bool nonuniform = false) {
  AxisDistribution law;
  law.latitude_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  law.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  law.roll_dist = { nonuniform ? DistributionType::kLaplacian : DistributionType::kUniform, 25.0f,
                    nonuniform ? 30.0f : 360.0f };
  return AxisPoseDensity(law);
}

void CheckFiberOracle(const PrismFixture& f, const std::vector<int>& slots, const PathIntrinsic& path,
                      const double sun[3], const PoseManifold& manifold, const PoseCurveNode& node,
                      const AxisPoseDensity& density, int cells = 8192) {
  SCOPED_TRACE(::testing::Message() << "az=" << node.param[0] << " zenith=" << node.param[1]);
  auto oracle = DenseRollOracle(f, slots, sun, node, manifold, density, cells);
  auto coarse = DenseRollOracle(f, slots, sun, node, manifold, density, cells / 2);
  const double span = manifold.axes[2].Span();
  // Refined curves can land on narrower lobes; converge the independent ruler, not its tolerance.
  for (int i = 0; i < 3 && std::fabs(coarse.integral - oracle.integral) >
                               0.25 * (1e-9 * span * oracle.peak + 2e-4 * oracle.integral);
       ++i) {
    coarse = oracle;
    cells *= 2;
    oracle = DenseRollOracle(f, slots, sun, node, manifold, density, cells);
  }
  const auto fiber = EvaluateCollapsedFiber(path, density, manifold, sun, node);
  ASSERT_TRUE(fiber.summary.available);
  EXPECT_FALSE(fiber.summary.budget_truncated);
  // Midpoint refinement independently checks the oracle's discretization error. The looser
  // kernel ruler allows finite wall/peak localization but not a missing lobe or mean-as-integral.
  const double tolerance = 1e-9 * span * oracle.peak + 2e-4 * oracle.integral;
  const double weighted_tolerance = 1e-9 * span * oracle.peak + 2e-4 * oracle.weighted;
  EXPECT_NEAR(coarse.integral, oracle.integral, tolerance * 0.25);
  EXPECT_NEAR(fiber.summary.integral, oracle.integral, tolerance);
  EXPECT_NEAR(fiber.summary.average, oracle.integral / (manifold.axes[2].max_val - manifold.axes[2].min_val),
              tolerance);
  EXPECT_NEAR(fiber.summary.weighted_integral, oracle.weighted, weighted_tolerance);
  if (node.sky_speed > 1e-5) {
    EXPECT_NEAR(fiber.summary.line_density * node.sky_speed, oracle.weighted, weighted_tolerance);
  }
  EXPECT_EQ(fiber.summary.corridor_open, oracle.integral > 0.0);
  EXPECT_EQ(fiber.summary.witness_open, oracle.integral > 0.0);
  EXPECT_EQ(fiber.summary.open_lobe_count, oracle.lobes);
  if (oracle.integral == 0.0) {
    return;
  }
  ASSERT_GE(fiber.witness_index, 0);
  ASSERT_LT(static_cast<size_t>(fiber.witness_index), fiber.samples.size());
  const auto& witness = fiber.samples[static_cast<size_t>(fiber.witness_index)];
  EXPECT_TRUE(witness.corridor_open);
  EXPECT_GT(witness.profile.main.area.value, 0.0);
  EXPECT_NEAR(witness.weight, oracle.peak, 2e-3 * oracle.peak);
  EXPECT_EQ(ExpandProfileNode(path, witness.node).status, RecoveryStatus::kOk);
  for (const auto& sample : fiber.samples) {
    if (sample.profile.main.valid) {
      EXPECT_LT(so3::AngleBetween(sample.node.sky, node.sky), 1e-7);
    }
    EXPECT_NEAR(sample.weight, sample.profile.main.area.value * sample.profile.main.transmission, 1e-12);
  }
  for (const auto& interval : fiber.open_intervals) {
    EXPECT_LT(interval[0], interval[1]);
  }
}

TEST(CausticContinuation, CollapsedColumnFiberIntegralsRetainReopeningLobes) {
  const auto check = [&](const std::array<double, 2>& scene) {
    SCOPED_TRACE(::testing::Message() << "height=" << scene[0] << " sun=" << scene[1]);
    const PrismFixture f(scene[0]);
    const std::vector<int> faces{ 3, 1, 6 };
    std::vector<int> slots(3);
    f.Resolve(faces.data(), 3, slots.data());
    PathIntrinsic path(FiberPrism(scene[0]), faces, 1.31);
    double sun[3];
    AltAzDegToSky(scene[1], 0.0, sun);
    const auto manifold = PoseManifold::Column();
    Corridor corridor(f.normals, f.polygons, slots.data(), 3);
    const auto result = TraceCausticLocus(f.normals, slots.data(), 3, 1.31, sun, manifold, &corridor);
    ASSERT_EQ(result.generic_rank, 1);
    ASSERT_FALSE(result.curves.empty());
    int cutoffs = 0, left_open = 0, right_open = 0, closed = 0, evaluations = 0;
    for (const auto& curve : result.curves) {
      for (const auto& event : curve.events) {
        cutoffs += event.kind == CurveEventKind::kCorridorCutoff;
      }
      for (size_t i = 0; i < curve.nodes.size(); ++i) {
        const auto& node = curve.nodes[i];
        evaluations += node.fiber.evaluations;
        EXPECT_TRUE(node.fiber.available);
        EXPECT_EQ(node.fiber.corridor_open, node.fiber.witness_open);
        EXPECT_EQ(node.fiber.integral > 0.0, node.fiber.witness_open)
            << "az=" << node.param[0] << " roll=" << node.param[2] << " integral=" << node.fiber.integral;
        const double body[3] = { -node.u[0], -node.u[1], -node.u[2] };
        EXPECT_EQ(corridor.Evaluate(body, 1.31).value > 0.0, node.fiber.witness_open);
        const double az = WrapAngleDeg(node.param[0] * kRadToDeg);
        left_open += az < 170 && node.fiber.corridor_open;
        right_open += az > 190 && node.fiber.corridor_open;
        closed += !node.fiber.corridor_open;
        if (i % std::max<size_t>(1, curve.nodes.size() / 6) == 0) {
          CheckFiberOracle(f, slots, path, sun, manifold, node, FiberDensity());
          const auto demand = EvaluateCollapsedFiber(path, FiberDensity(), manifold, sun, node);
          // Reselection changes peak brackets and hence adaptive panels. Both
          // integrals must agree within the summed 1e-6 relative quadrature budget.
          EXPECT_NEAR(demand.summary.integral, node.fiber.integral, 1e-10 + 2e-6 * node.fiber.integral);
          if (node.fiber.witness_open) {
            if (demand.witness_index < 0 || static_cast<size_t>(demand.witness_index) >= demand.samples.size()) {
              ADD_FAILURE() << "Open fiber has no witness sample";
              continue;
            }
            EXPECT_LT(so3::Distance(node.pose, demand.samples[static_cast<size_t>(demand.witness_index)].node.pose),
                      1e-5);
          }
          CheckFiberOracle(f, slots, path, sun, manifold, node, FiberDensity(true));
        }
      }
    }
    // Optical image extent is independent of corridor closure and witness selection.
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    for (int ai = 0; ai < 36; ++ai) {
      for (int ri = 0; ri < 18; ++ri) {
        double pose[9], directions[12], factors[3];
        EulerPoseDeg(10.0 * ai + 2.0, 90.0, 20.0 * ri + 5.0, pose);
        PathOutputs out{};
        out.segment_directions = directions;
        out.interface_transmittances = factors;
        if (!EvaluatePath(f.normals, slots.data(), 3, 1.31, incident, pose, &out)) {
          continue;
        }
        const double sky[3] = { -out.outgoing_direction[0], -out.outgoing_direction[1], -out.outgoing_direction[2] };
        double closest = kPi;
        for (const auto& curve : result.curves) {
          for (const auto& node : curve.nodes) {
            closest = std::min(closest, so3::AngleBetween(sky, node.sky));
          }
        }
        EXPECT_LT(closest, 3.0 * kDegToRad);
      }
    }
    ::testing::Test::RecordProperty(
        "fiber_evaluations_h" + std::to_string(scene[0]) + "_sun" + std::to_string(scene[1]), evaluations);
    EXPECT_GT(left_open, 0);
    EXPECT_GT(right_open, 0);
    if (scene[0] == 0.25 && scene[1] == 30.0) {
      EXPECT_EQ(cutoffs, 4);
      EXPECT_GT(closed, 0);
    }
  };
  for (const auto scene : { std::array<double, 2>{ 1.0, 20.0 }, { 0.25, 30.0 }, { 0.25, 40.0 } }) {
    check(scene);
  }
}

TEST(CausticContinuation, CollapsedMultilobeAndInternalTirFiberMatchesDenseOracle) {
  // Independent raw-chain scans locate a six-lobe finite basal mirror and a
  // side-reflection slab with partial/TIR regions inside the same optical fiber.
  const auto check = [&](bool basal) {
    const double height = basal ? 0.45 : 1.0;
    const PrismFixture f(height);
    const std::vector<int> faces = basal ? std::vector<int>{ 1, 2, 1 } : std::vector<int>{ 3, 5, 7, 4 };
    std::vector<int> slots(faces.size());
    f.Resolve(faces.data(), static_cast<int>(faces.size()), slots.data());
    const PathIntrinsic path(FiberPrism(height), faces, 1.31);
    auto manifold = PoseManifold::Column();
    manifold.axes[1] = PoseAxis::PinnedDeg(basal ? 20.0 : 90.0);
    const auto density = FiberDensity();
    double sun[3];
    AltAzDegToSky(basal ? 40.0 : 20.0, 0.0, sun);
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    PoseCurveNode base;
    base.param[0] = (basal ? 182.0 : 122.0) * kDegToRad;
    base.param[1] = manifold.axes[1].value;
    base.tangent[0] = 1.0;
    bool valid = false;
    for (int ri = 0; ri < 72 && !valid; ++ri) {
      base.param[2] = (5.0 * ri + 2.5) * kDegToRad;
      EulerPose(base.param[0], base.param[1], base.param[2], base.pose);
      WorldToBody(base.pose, sun, base.u);
      double directions[15], factors[4];
      PathOutputs out{};
      out.segment_directions = directions;
      out.interface_transmittances = factors;
      valid = EvaluatePath(f.normals, slots.data(), static_cast<int>(slots.size()), 1.31, incident, base.pose, &out);
      for (int k = 0; k < 3; ++k) {
        base.sky[k] = -out.outgoing_direction[k];
      }
    }
    ASSERT_TRUE(valid);
    const auto oracle = DenseRollOracle(f, slots, sun, base, manifold, density);
    if (basal) {
      EXPECT_EQ(oracle.lobes, 6);
      const auto first = EvaluateCollapsedFiber(path, density, manifold, sun, base);
      ASSERT_GE(first.witness_index, 0);
      auto alternate = first.samples[static_cast<size_t>(first.witness_index)].node;
      alternate.param[2] += kPi;
      EulerPose(alternate.param[0], alternate.param[1], alternate.param[2], alternate.pose);
      WorldToBody(alternate.pose, sun, alternate.u);
      const auto switched = EvaluateCollapsedFiber(path, density, manifold, sun, alternate);
      ASSERT_GE(switched.witness_index, 0);
      const auto& switched_node = switched.samples[static_cast<size_t>(switched.witness_index)].node;
      // Choosing a different equal dominant lobe can jump the witness by pi;
      // this must leave the fiber integral unchanged, not demand a smooth section.
      EXPECT_GT(so3::Distance(first.samples[static_cast<size_t>(first.witness_index)].node.pose, switched_node.pose),
                3.0);
      EXPECT_NEAR(switched.summary.integral, first.summary.integral, 2e-6 * oracle.integral);
    } else {
      EXPECT_GT(oracle.partial, 0);
      EXPECT_GT(oracle.total, 0);
    }
    // The square-root TIR corner converges more slowly than a clipping tent:
    // use 65536/131072 independent midpoint cells for its convergence check.
    CheckFiberOracle(f, slots, path, sun, manifold, base, density, basal ? 8192 : 131072);
    if (!basal) {
      const auto fiber = EvaluateCollapsedFiber(path, density, manifold, sun, base);
      ASSERT_GE(fiber.witness_index, 0);
      const auto& witness = fiber.samples[static_cast<size_t>(fiber.witness_index)];
      double outgoing[3];
      ChainInterfaceDiagnostics<double> diag;
      ASSERT_TRUE(TracePathChain<double>(f.normals, slots.data(), 4, 1.31, incident, witness.node.pose, outgoing,
                                         nullptr, nullptr, &diag));
      // The dominant peak is at an internal critical reflection, not a smooth stationary point.
      EXPECT_LT(std::min(std::fabs(diag.discriminant[1]), std::fabs(diag.discriminant[2])), 1e-5);
    }
  };
  check(false);
  check(true);
}

TEST(CausticContinuation, CollapsedBasalReflectionHasClosedFormPlateau) {
  const PrismFixture f;
  const int face = 1;
  int slot;
  f.Resolve(&face, 1, &slot);
  const PathIntrinsic path(FiberPrism(1.0), { 1 }, 1.31);
  const auto manifold = PoseManifold::Column();
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  PoseCurveNode base;
  base.param[0] = 30.0 * kDegToRad;
  base.param[1] = 0.5 * kPi;
  EulerPose(base.param[0], base.param[1], 0.0, base.pose);
  WorldToBody(base.pose, sun, base.u);
  const double cosine = std::cos(20.0 * kDegToRad) * std::cos(base.param[0]);
  for (int k = 0; k < 3; ++k) {
    base.sky[k] = sun[k] - 2.0 * cosine * base.pose[3 * k + 2];
  }
  base.tangent[0] = 1.0;
  const double transmitted = std::sqrt(1.0 - (1.0 - cosine * cosine) / (1.31 * 1.31));
  const double rs = (cosine - 1.31 * transmitted) / (cosine + 1.31 * transmitted);
  const double rp = (1.31 * cosine - transmitted) / (1.31 * cosine + transmitted);
  // The regular hexagon has apothem sqrt(3)/4 and side 1/2, so area = 3 sqrt(3)/8.
  const double weight = 3.0 * std::sqrt(3.0) / 8.0 * cosine * 0.5 * (rs * rs + rp * rp);
  const auto fiber = EvaluateCollapsedFiber(path, FiberDensity(), manifold, sun, base);
  ASSERT_TRUE(fiber.summary.available);
  EXPECT_TRUE(fiber.summary.is_plateau);
  EXPECT_EQ(fiber.summary.open_lobe_count, 1);
  EXPECT_NEAR(fiber.summary.integral, 2.0 * kPi * weight, 2e-8);
  EXPECT_NEAR(fiber.summary.average, weight, 2e-8);
  ASSERT_GE(fiber.witness_index, 0);
  EXPECT_NEAR(std::remainder(fiber.samples[static_cast<size_t>(fiber.witness_index)].node.param[2], 2 * kPi), 0.0,
              1e-10);
  for (const auto& sample : fiber.samples) {
    EXPECT_NEAR(sample.weight, weight, 2e-8);
  }
  base.param[2] = 0.7;
  EulerPose(base.param[0], base.param[1], base.param[2], base.pose);
  WorldToBody(base.pose, sun, base.u);
  const auto reselection = EvaluateCollapsedFiber(path, FiberDensity(), manifold, sun, base);
  ASSERT_GE(reselection.witness_index, 0);
  EXPECT_NEAR(reselection.samples[static_cast<size_t>(reselection.witness_index)].node.param[2], 0.7, 1e-10);
  EXPECT_NEAR(reselection.summary.integral, fiber.summary.integral, 1e-12);
  // A normalized narrow roll law has integral rho df = 2pi, even when its
  // entire support falls between ordinary scan/Simpson nodes. w is constant.
  AxisDistribution narrow_law;
  narrow_law.latitude_dist = { DistributionType::kNoRandom, 0.0f, 0.0f };
  narrow_law.azimuth_dist = { DistributionType::kUniform, 0.0f, 360.0f };
  narrow_law.roll_dist = { DistributionType::kUniform, 0.1234f, 0.001f };
  const auto narrow = EvaluateCollapsedFiber(path, AxisPoseDensity(narrow_law), manifold, sun, base);
  EXPECT_FALSE(narrow.summary.budget_truncated);
  EXPECT_NEAR(narrow.summary.weighted_integral, 2.0 * kPi * weight, 2e-8);
  narrow_law.roll_dist = { DistributionType::kZigzag, 0.0f, 30.0f };
  const auto cusp = EvaluateCollapsedFiber(path, AxisPoseDensity(narrow_law), manifold, sun, base);
  // Measure-zero density endpoints must not poison the open Gaussian integral.
  EXPECT_EQ(cusp.summary.density_flags, 0u);
  EXPECT_TRUE(std::isfinite(cusp.summary.weighted_integral));
  narrow_law.roll_dist = { DistributionType::kGaussian, 13.4f, 1.0f };
  const AxisPoseDensity gaussian(narrow_law);
  const auto smooth = EvaluateCollapsedFiber(path, gaussian, manifold, sun, base);
  double rho_peak = 0, rho_error = 0;
  for (const auto& sample : smooth.samples) {
    rho_peak = std::max(rho_peak, sample.profile.rho.value);
  }
  const double rho_floor = std::max(1e-12, rho_peak * 1e-6);
  for (size_t i = 1; i < smooth.samples.size(); ++i) {
    const auto& a = smooth.samples[i - 1];
    const auto& b = smooth.samples[i];
    const double mid = 0.5 * (a.coordinate + b.coordinate);
    const double vm = gaussian.EvaluateAngles(base.param[0], 0, mid).value;
    const auto log = [&](double v) { return std::log10(std::max(v, rho_floor)); };
    rho_error = std::max(rho_error, std::fabs(log(vm) - 0.5 * (log(a.profile.rho.value) + log(b.profile.rho.value))));
  }
  EXPECT_LE(rho_error, 0.0251);
  EXPECT_NEAR(smooth.summary.weighted_integral, 2.0 * kPi * weight, 2e-8);
  StopToken token;
  token.RequestCancel();
  DiscoveryStop stop;
  stop.token = &token;
  const auto stopped = EvaluateCollapsedFiber(path, FiberDensity(), manifold, sun, base, {}, &stop);
  EXPECT_TRUE(stopped.summary.budget_truncated);
  EXPECT_FALSE(stopped.summary.available);
}

PoseCurveNode OpticalFiberNode(const PathIntrinsic& path, const double sun[3], const std::array<double, 3>& param) {
  PoseCurveNode node;
  std::copy(param.begin(), param.end(), node.param);
  EulerPose(param[0], param[1], param[2], node.pose);
  WorldToBody(node.pose, sun, node.u);
  double directions[3 * (kMaxFaceCount + 1)]{}, factors[kMaxFaceCount]{};
  PathOutputs optical{};
  optical.segment_directions = directions;
  optical.interface_transmittances = factors;
  const double incident[3] = { -sun[0], -sun[1], -sun[2] };
  const auto& field = path.field();
  EXPECT_TRUE(EvaluatePath(field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), incident,
                           node.pose, &optical));
  for (int k = 0; k < 3; ++k) {
    node.sky[k] = -optical.outgoing_direction[k];
  }
  return node;
}

TEST(CausticContinuation, CollapsedQuadratureMatchesRefinedMidpointReference) {
  // Independent midpoint refinement checks the optimized quadrature at clipping/TIR corners.
  const auto check = [&](const std::array<double, 3>& scene) {
    SCOPED_TRACE(::testing::Message() << "h=" << scene[0] << " sun=" << scene[1] << " length=" << scene[2]);
    const PrismFixture f(scene[0]);
    const std::vector<int> faces = scene[2] == 5 ? std::vector<int>{ 1, 3, 2, 5, 1 } : std::vector<int>{ 3, 1, 6 };
    const PathIntrinsic path(FiberPrism(scene[0]), faces, 1.31);
    const PathIntrinsic red(FiberPrism(scene[0]), faces, 1.307), blue(FiberPrism(scene[0]), faces, 1.317);
    std::vector<int> slots(faces.size());
    f.Resolve(faces.data(), static_cast<int>(faces.size()), slots.data());
    const auto manifold = PoseManifold::Column();
    const auto density = FiberDensity();
    double sun[3];
    AltAzDegToSky(scene[1], 0, sun);
    const auto trace = TraceCausticLocus(f.normals, slots.data(), static_cast<int>(slots.size()), 1.31, sun, manifold,
                                         &path.corridor());
    ASSERT_FALSE(trace.curves.empty());
    if (scene[2] == 5 && scene[1] == 20) {
      const auto& closed = trace.curves.front().nodes.front().fiber;
      EXPECT_EQ(closed.integral, 0);
      EXPECT_FALSE(closed.witness_open);
      EXPECT_LT(closed.evaluations, 512);
      // Full-integral cutoff anchors retain narrow subcell lobe detection.
      const auto& events = trace.curves.front().events;
      for (double azimuth : { 5.5850572353733812, 0.69813042646683776 }) {
        EXPECT_TRUE(std::any_of(events.begin(), events.end(),
                                [&](const CurveEvent& event) {
                                  return event.kind == CurveEventKind::kCorridorCutoff &&
                                         std::fabs(event.param[0] - azimuth) < 1e-6;
                                }))
            << "Missing corridor cutoff at azimuth " << azimuth;
      }
    } else if (scene[2] == 5) {
      EXPECT_FALSE(trace.coverage.budget_truncated);
    }
    int shared_onsets = 0;
    for (const auto& curve : trace.curves) {
      EXPECT_EQ(curve.kind, PoseCurveKind::kCollapsed2D);
      for (const auto& event : curve.events) {
        if (event.kind != CurveEventKind::kTirOnset) {
          continue;
        }
        // Prism reflections depend on roll; only the basal internal step is a base event.
        EXPECT_EQ(event.detail_index, scene[2] == 5 ? 2 : 1);
        ++shared_onsets;
        const double incident[3] = { -sun[0], -sun[1], -sun[2] };
        int reached = 0;
        for (int roll = 0; roll < 360; roll += 30) {
          double pose[9], outgoing[3];
          EulerPose(event.param[0], event.param[1], roll * kDegToRad, pose);
          ChainInterfaceDiagnostics<double> diag;
          if (TracePathChain(f.normals, slots.data(), static_cast<int>(slots.size()), 1.31, incident, pose, outgoing,
                             nullptr, nullptr, &diag)) {
            ++reached;
            EXPECT_NEAR(diag.discriminant[event.detail_index], 0, 1e-6);
          }
        }
        EXPECT_GT(reached, 1);
      }
    }
    if (scene[2] == 3 && scene[0] == 2.0) {
      EXPECT_GT(shared_onsets, 0);  // the tall crystal admits the basal critical fiber
    }
    const PoseCurveNode* peak = nullptr;
    for (const auto& curve : trace.curves) {
      for (const auto& node : curve.nodes) {
        EXPECT_EQ(node.fiber.integral > 0, node.fiber.witness_open);
        if (!peak || node.fiber.integral > peak->fiber.integral) {
          peak = &node;
        }
      }
    }
    ASSERT_NE(peak, nullptr);
    ASSERT_GT(peak->fiber.integral, 0);
    const auto fiber = EvaluateCollapsedFiber(path, density, manifold, sun, *peak, { &red, &blue });
    EXPECT_FALSE(fiber.summary.budget_truncated);
    EXPECT_LT(fiber.samples.size(), 300u);
    double area_peak = 0, area_error = 0;
    for (const auto& sample : fiber.samples) {
      area_peak = std::max(area_peak, sample.profile.main.area.value);
    }
    const auto log_area = [&](double a) { return std::log10(std::max(a, std::max(1e-12, area_peak * 1e-6))); };
    for (size_t i = 1; i < fiber.samples.size(); ++i) {
      const auto& a = fiber.samples[i - 1];
      const auto& b = fiber.samples[i];
      if (!a.main_valid || !b.main_valid || b.coordinate - a.coordinate <= 1e-4) {
        continue;
      }
      double pose[9], u[3];
      EulerPose(a.node.param[0], a.node.param[1], 0.5 * (a.coordinate + b.coordinate), pose);
      WorldToBody(pose, sun, u);
      area_error = std::max(
          area_error, std::abs(log_area(path.EvaluateAreaU(u).value) -
                               0.5 * (log_area(a.profile.main.area.value) + log_area(b.profile.main.area.value))));
    }
    EXPECT_LE(area_error, 0.0251);
    const std::array<CollapsedFiberSummary, 3> summaries{ fiber.summary, fiber.wavelengths[0], fiber.wavelengths[1] };
    const double indices[]{ 1.31, 1.307, 1.317 };
    for (size_t i = 0; i < summaries.size(); ++i) {
      const auto fine = DenseRollOracle(f, slots, sun, *peak, manifold, density, 65536, indices[i]);
      const auto coarse = DenseRollOracle(f, slots, sun, *peak, manifold, density, 32768, indices[i]);
      const double tolerance = std::max(1e-7, 1e-5 * fine.integral);
      EXPECT_NEAR(coarse.integral, fine.integral, tolerance * 0.25);
      EXPECT_NEAR(summaries[i].integral, fine.integral, tolerance);
      EXPECT_NEAR(summaries[i].weighted_integral, fine.weighted, tolerance);
      EXPECT_EQ(summaries[i].integral > 0, summaries[i].witness_open);
      EXPECT_EQ(summaries[i].open_lobe_count, fine.lobes);
    }
  };
  for (const auto scene : { std::array<double, 3>{ 2.0, 20.0, 5.0 },
                            { 2.0, 30.0, 5.0 },
                            { 0.25, 20.0, 3.0 },
                            { 0.25, 30.0, 3.0 },
                            { 2.0, 20.0, 3.0 },
                            { 2.0, 30.0, 3.0 } }) {
    check(scene);
  }
}

TEST(CausticContinuation, CollapsedFiberBudgetExhaustionRetainsContextAndWavelengths) {
  const PathIntrinsic path(FiberPrism(1.0), { 3, 5 }, 1.31);
  const PathIntrinsic red(FiberPrism(1.0), { 3, 5 }, 1.307);
  const PathIntrinsic blue(FiberPrism(1.0), { 3, 5 }, 1.317);
  double sun[3];
  AltAzDegToSky(12, 0, sun);
  const auto base = OpticalFiberNode(path, sun, { 0, 0, 1.5 * kPi });
  const auto fiber =
      EvaluateCollapsedFiber(path, FiberDensity(), PoseManifold::TiltedSpin(0), sun, base, { &red, &blue });
  EXPECT_TRUE(fiber.summary.budget_truncated);
  EXPECT_FALSE(fiber.summary.available);
  EXPECT_TRUE(std::isnan(fiber.summary.integral));
  EXPECT_TRUE(std::isnan(fiber.summary.area_integral));
  ASSERT_EQ(fiber.wavelengths.size(), 2u);
  for (const auto& channel : fiber.wavelengths) {
    EXPECT_TRUE(channel.budget_truncated);
    EXPECT_FALSE(channel.available);
    EXPECT_TRUE(std::isnan(channel.integral));
  }
  ASSERT_FALSE(fiber.samples.empty());
  ASSERT_GE(fiber.witness_index, 0);
  ASSERT_LT(static_cast<size_t>(fiber.witness_index), fiber.samples.size());
  const auto& diagnostic = fiber.samples[fiber.witness_index];
  EXPECT_TRUE(diagnostic.main_valid);
  EXPECT_TRUE(diagnostic.profile.context_valid);
  EXPECT_TRUE(std::isnan(diagnostic.weight));
  for (int k = 0; k < 3; ++k) {
    EXPECT_DOUBLE_EQ(diagnostic.node.sky[k], base.sky[k]);
  }
}

TEST(CausticContinuation, CollapsedFiberIrregularChartIsIncomplete) {
  // A parallel slab has a rank-zero image everywhere: force chart construction
  // without any regular transverse direction, rather than relying on a rare narrow strip.
  const PathIntrinsic path(FiberPrism(1.0), { 1, 2 }, 1.31);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  const auto base = OpticalFiberNode(path, sun, { 0.0, kPi / 2, 0.0 });
  const auto fiber = EvaluateCollapsedFiber(path, FiberDensity(), PoseManifold::Column(), sun, base);
  EXPECT_FALSE(fiber.summary.available);
  EXPECT_TRUE(fiber.summary.budget_truncated);
  EXPECT_EQ(fiber.witness_index, -1);
  EXPECT_TRUE(fiber.samples.empty());
}

TEST(CausticContinuation, CollapsedFiberComparisonWavelengthsPreserveOrder) {
  const PathIntrinsic main(FiberPrism(1.0), { 1 }, 1.31);
  const PathIntrinsic red(FiberPrism(1.0), { 1 }, 1.33);
  const PathIntrinsic blue(FiberPrism(1.0), { 1 }, 1.35);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  const auto base = OpticalFiberNode(main, sun, { 0.5, kPi / 2, 0.0 });
  const auto check = [&](const std::vector<const PathIntrinsic*>& comparisons) {
    const auto fiber = EvaluateCollapsedFiber(main, FiberDensity(), PoseManifold::Column(), sun, base, comparisons);
    ASSERT_TRUE(fiber.summary.available);
    ASSERT_FALSE(fiber.samples.empty());
    const auto expected = comparisons.empty() ? std::vector<const PathIntrinsic*>{ &main } : comparisons;
    for (const auto& sample : fiber.samples) {
      EXPECT_TRUE(sample.profile.context_valid);
      EXPECT_GT(sample.node.sky_speed, 0.0);
      EXPECT_DOUBLE_EQ(sample.node.sigma1, sample.node.sky_speed);
      if (sample.profile.wavelengths.size() != expected.size()) {
        ADD_FAILURE() << "Expected " << expected.size() << " wavelengths, got " << sample.profile.wavelengths.size();
        continue;
      }
      EXPECT_DOUBLE_EQ(sample.profile.main.refractive_index, 1.31);
      for (size_t i = 0; i < expected.size(); ++i) {
        const auto& value = sample.profile.wavelengths[i];
        const double n = expected[i]->field().RefractiveIndex();
        EXPECT_DOUBLE_EQ(value.refractive_index, n);
        // Independent air/ice Fresnel formula for the basal external reflection.
        const double c = std::cos(20.0 * kDegToRad) * std::cos(base.param[0]);
        const double ct = std::sqrt(1.0 - (1.0 - c * c) / (n * n));
        const double rs = (c - n * ct) / (c + n * ct);
        const double rp = (n * c - ct) / (n * c + ct);
        EXPECT_TRUE(value.valid);
        EXPECT_NEAR(value.transmission, 0.5 * (rs * rs + rp * rp), 1e-12);
      }
    }
  };
  check({});
  check({ &red });
  check({ &blue, &red });
}

TEST(CausticContinuation, CollapsedBoundedPoleFiberKeepsComparisonContext) {
  const PathIntrinsic main(FiberPrism(1.0), { 3 }, 1.31);
  const PathIntrinsic comparison(FiberPrism(1.0), { 3 }, 1.33);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  auto manifold = PoseManifold::Column();
  manifold.axes[0] = PoseAxis::FreeDeg(40.001, 80.0);
  manifold.axes[1] = PoseAxis::PinnedDeg(0.0);
  manifold.axes[2] = PoseAxis::FreeDeg(0.0, 180.0);
  const auto base = OpticalFiberNode(main, sun, { 60 * kDegToRad, 0.0, 60 * kDegToRad });
  // Check generated bounds before adding comparisons so the broken implementation
  // fails here instead of dereferencing its empty chromatic vector.
  const auto achromatic = EvaluateCollapsedFiber(main, FiberDensity(), manifold, sun, base);
  ASSERT_TRUE(achromatic.summary.available);
  bool admitted = true;
  for (const auto& sample : achromatic.samples) {
    EXPECT_GE(sample.node.param[0], manifold.axes[0].min_val);
    EXPECT_LE(sample.node.param[0], manifold.axes[0].max_val);
    EXPECT_GE(sample.node.param[2], manifold.axes[2].min_val);
    EXPECT_LE(sample.node.param[2], manifold.axes[2].max_val);
    EXPECT_TRUE(sample.profile.context_valid);
    admitted = admitted && sample.profile.context_valid;
  }
  ASSERT_TRUE(admitted);
  const auto fiber = EvaluateCollapsedFiber(main, FiberDensity(), manifold, sun, base, { &comparison });
  EXPECT_TRUE(fiber.summary.available);
  EXPECT_FALSE(fiber.summary.budget_truncated);
  ASSERT_GE(fiber.witness_index, 0);
  for (const auto& sample : fiber.samples) {
    EXPECT_TRUE(sample.profile.context_valid);
    if (sample.profile.wavelengths.size() != 1u) {
      ADD_FAILURE() << "Expected one comparison wavelength";
      continue;
    }
    EXPECT_DOUBLE_EQ(sample.profile.wavelengths[0].refractive_index, 1.33);
    EXPECT_TRUE(sample.profile.wavelengths[0].valid);
  }
  EXPECT_NEAR(fiber.summary.integral, achromatic.summary.integral, 1e-12);
}

TEST(CausticContinuation, CollapsedGrazingEnvelopeConvergesBeforeDeadline) {
  const PrismFixture f;
  const int faces[] = { 1, 2, 1 };
  int slots[3];
  f.Resolve(faces, 3, slots);
  double sun[3];
  AltAzDegToSky(40.0, 0.0, sun);
  auto manifold = PoseManifold::Column();
  manifold.axes[1] = PoseAxis::PinnedDeg(40.0);
  Corridor corridor(f.normals, f.polygons, slots, 3);
  DiscoveryStop stop;
  stop.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  const auto result = TraceCausticLocus(f.normals, slots, 3, 1.31, sun, manifold, &corridor, {}, &stop);
  EXPECT_FALSE(result.stop_requested);
  EXPECT_FALSE(result.coverage.budget_truncated);
  ASSERT_EQ(result.curves.size(), 1u);
  const auto& curve = result.curves.front();
  ASSERT_GT(curve.nodes.size(), 100u);
  EXPECT_FALSE(curve.coverage.closed);
  EXPECT_FALSE(curve.coverage.budget_truncated);
  // Independently measured optical endpoints of the unmodified literal-chain tracer.
  EXPECT_NEAR(std::remainder(curve.nodes.front().param[0], 2 * kPi), -3.12143863666, 1e-7);
  EXPECT_NEAR(std::remainder(curve.nodes.back().param[0], 2 * kPi), 3.12143863641, 1e-7);
  EXPECT_EQ(std::count_if(curve.events.begin(), curve.events.end(),
                          [](const CurveEvent& event) { return event.kind == CurveEventKind::kCorridorCutoff; }),
            2);
}

TEST(CausticContinuation, PoleSpinSideRefractionHasBoundedWorkAndExplicitCoverage) {
  const PrismFixture f;
  const int faces[] = { 3, 5 };
  int slots[2];
  f.Resolve(faces, 2, slots);
  double sun[3];
  AltAzDegToSky(12, 0, sun);
  Corridor corridor(f.normals, f.polygons, slots, 2);
  // Legal two-axis Euler-pole input, independently of any Presenter recommendation.
  const auto result = TraceCausticLocus(f.normals, slots, 2, 1.31, sun, PoseManifold::TiltedSpin(0), &corridor);
  EXPECT_EQ(result.generic_rank, 1);
  EXPECT_FALSE(result.stop_requested);
  if (result.coverage.budget_truncated) {
    EXPECT_GT(result.coverage.unresolved_singularities, 0);
  } else {
    ASSERT_FALSE(result.curves.empty());
    for (const auto& curve : result.curves) {
      for (const auto& node : curve.nodes) {
        EXPECT_LE(node.fiber.evaluations, kCollapsedMaxCacheEntries);
        EXPECT_TRUE(std::isfinite(node.fiber.integral));
      }
    }
  }
}

TEST(CausticContinuation, CollapsedTinyStepsBoundTheBaseCacheWithoutACallerStop) {
  const PrismFixture f;
  const int faces[]{ 3, 5 };
  int slots[2];
  f.Resolve(faces, 2, slots);
  double sun[3];
  AltAzDegToSky(12, 0, sun);
  CausticContinuationParams params;
  params.min_step = params.initial_step = params.max_step = 1e-6;
  params.max_steps_per_branch = 100000;
  params.refine_chords = false;
  ASSERT_TRUE(ValidateParams(params));
  // No corridor/integration: this isolates the outer base-coordinate cache.
  const auto result = TraceCausticLocus(f.normals, slots, 2, 1.31, sun, PoseManifold::TiltedSpin(0), nullptr, params);
  EXPECT_EQ(result.generic_rank, 1);
  EXPECT_FALSE(result.stop_requested);
  EXPECT_TRUE(result.coverage.budget_truncated);
  EXPECT_GT(result.coverage.unresolved_singularities, 0);
  ASSERT_FALSE(result.curves.empty());
  EXPECT_GT(result.curves.front().nodes.size(), 1u);
  EXPECT_TRUE(result.curves.front().coverage.budget_truncated);
}

TEST(CausticContinuation, CollapsedBasalGrazingAreaGateCompletesWithinProductBudgets) {
  const PrismFixture f(2);
  const int face = 2;
  int slot;
  f.Resolve(&face, 1, &slot);
  double sun[3];
  AltAzDegToSky(30, 0, sun);
  Corridor corridor(f.normals, f.polygons, &slot, 1);
  const auto trace = TraceCausticLocus(f.normals, &slot, 1, 1.31, sun, PoseManifold::Column(), &corridor);
  ASSERT_FALSE(trace.curves.empty());
  EXPECT_FALSE(trace.coverage.budget_truncated);
  EXPECT_FALSE(trace.stop_requested);
  for (const auto& curve : trace.curves) {
    EXPECT_FALSE(curve.coverage.budget_truncated);
    for (const auto& node : curve.nodes) {
      EXPECT_TRUE(std::isfinite(node.fiber.integral));
    }
  }
}

TEST(CausticContinuation, CollapsedBudgetExhaustionRetainsCurvesAndTracedNodes) {
  const PrismFixture f;
  const int faces[]{ 3, 5 };
  int slots[2];
  f.Resolve(faces, 2, slots);
  double sun[3];
  AltAzDegToSky(12, 0, sun);
  const auto check = [&](int entries, int evaluations, bool expect_partial_arc) {
    CausticContinuationParams params;
    params.collapsed_cache_entries = entries;
    params.collapsed_evaluations = evaluations;
    params.min_step = params.initial_step = params.max_step = 1e-6;
    params.refine_chords = false;
    ASSERT_TRUE(ValidateParams(params));
    const auto trace = TraceCausticLocus(f.normals, slots, 2, 1.31, sun, PoseManifold::TiltedSpin(0), nullptr, params);
    EXPECT_EQ(trace.generic_rank, 1);
    EXPECT_FALSE(trace.stop_requested);
    EXPECT_TRUE(trace.coverage.budget_truncated);
    EXPECT_GT(trace.coverage.unresolved_singularities, 0);
    ASSERT_FALSE(trace.curves.empty());
    const auto& curve = trace.curves.front();
    EXPECT_EQ(curve.kind, PoseCurveKind::kCollapsed2D);
    EXPECT_TRUE(curve.coverage.budget_truncated);
    EXPECT_FALSE(curve.coverage.closed);
    ASSERT_FALSE(curve.nodes.empty());
    if (expect_partial_arc) {
      EXPECT_GT(curve.nodes.size(), 1u);
      EXPECT_TRUE(std::none_of(curve.events.begin(), curve.events.end(), [&](const CurveEvent& event) {
        return event.kind == CurveEventKind::kOpticalBoundary && event.arclength == curve.nodes.back().arclength;
      }));
    } else {
      EXPECT_TRUE(curve.nodes.front().fiber.budget_truncated);
      EXPECT_TRUE(std::isnan(curve.nodes.front().fiber.integral));
    }
    for (const auto& node : curve.nodes) {
      EXPECT_TRUE(ValidateRotation(node.pose));
      const double incident[]{ -sun[0], -sun[1], -sun[2] };
      double outgoing[3]{};
      EXPECT_TRUE(TracePathChain(f.normals, slots, 2, 1.31, incident, node.pose, outgoing, nullptr, nullptr));
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(node.sky[k], -outgoing[k], 1e-10);
      }
    }
  };
  check(1, kCollapsedTraceMaxEvaluations, false);
  check(kCollapsedMaxCacheEntries, 1, false);
  check(4096, kCollapsedTraceMaxEvaluations, true);
}

TEST(CausticContinuation, CollapsedFullRollCircleKeepsCanonicalReference) {
  const PrismFixture f;
  const int faces[] = { 2 };
  int slot;
  f.Resolve(faces, 1, &slot);
  double sun[3];
  AltAzDegToSky(20.0, 0.0, sun);
  Corridor corridor(f.normals, f.polygons, &slot, 1);
  const auto check = [&](bool periodic) {
    PoseManifold manifold = PoseManifold::Column();
    manifold.axes[0] = PoseAxis::FreeDeg(120.0, 240.0, false);
    manifold.axes[2] = PoseAxis::FreeDeg(-180.0, 180.0, periodic);
    const auto result = TraceCausticLocus(f.normals, &slot, 1, 1.31, sun, manifold, &corridor);
    ASSERT_EQ(result.curves.size(), 1u);
    const auto& curve = result.curves.front();
    ASSERT_GT(curve.nodes.size(), 40u);
    EXPECT_FALSE(result.coverage.budget_truncated);
    EXPECT_NEAR(curve.nodes.front().param[0], 120.0 * kDegToRad, 1e-10);
    EXPECT_NEAR(curve.nodes.back().param[0], 240.0 * kDegToRad, 1e-10);
    const double reference = curve.nodes.front().param[2];
    for (const auto& node : curve.nodes) {
      EXPECT_NEAR(AngleDiffDeg(node.param[2] * kRadToDeg, reference * kRadToDeg), 0.0, 1e-7);
      EXPECT_NEAR(node.param[1], 0.5 * kPi, 1e-14);
      EXPECT_TRUE(node.fiber.available);
      EXPECT_TRUE(node.fiber.is_plateau);
      EXPECT_TRUE(node.fiber.witness_open);
      EXPECT_GT(node.fiber.integral, 0.0);
    }
  };
  for (bool periodic : { false, true }) {
    check(periodic);
  }
}

// 6. Internal TIR Onset & Finite Corridor Cutoff without Prematurely Terminating Continuation
// =================================================================================================

TEST(CausticContinuation, InternalTirOnsetAndCorridorCutoffDoNotStopGeometricContinuation) {
  const PrismFixture f(0.8);
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  // Path {3, 1, 6}: internal reflection on basal face 1 crosses TIR critical angle AND finite
  // crystal corridor A_P turns off while optical path remains geometrically valid.
  int slots[3];
  const int faces[3] = { 3, 1, 6 };
  f.Resolve(faces, 3, slots);
  Corridor corridor(f.normals, f.polygons, slots, 3);

  // 1D manifold: Parry(0.0) with {3, 1, 6}.
  {
    const CausticTraceResult res1d =
        TraceFamily1D(f.normals, slots, 3, n, sun_dir, PoseManifold::Parry(0.0), &corridor);
    ASSERT_FALSE(res1d.curves.empty());
    int tir_events = 0;
    int cutoff_events = 0;
    bool has_open_seg = false;
    bool has_closed_seg = false;
    for (const PoseCurve& curve : res1d.curves) {
      for (const CurveSegment& seg : curve.segments) {
        has_open_seg = has_open_seg || seg.corridor_open;
        has_closed_seg = has_closed_seg || !seg.corridor_open;
      }
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kTirOnset) {
          tir_events++;
          EXPECT_EQ(ev.detail_index, 1);
          // Independently verify internal reflection discriminant at the bisected TIR onset is ~0.
          const double inc[3] = { -sun_dir[0], -sun_dir[1], -sun_dir[2] };
          double out_dir[3];
          ChainInterfaceDiagnostics<double> diag;
          if (!TracePathChain<double>(f.normals, slots, 3, n, inc, ev.pose, out_dir, nullptr, nullptr, &diag)) {
            ADD_FAILURE() << "TracePathChain invalid at 1D TIR onset";
            continue;
          }
          EXPECT_NEAR(diag.discriminant[1], 0.0, 1e-7);
        } else if (ev.kind == CurveEventKind::kCorridorCutoff) {
          cutoff_events++;
          EXPECT_EQ(ev.detail_index, -1);
        }
      }
    }
    EXPECT_GT(tir_events, 0) << "Expected kTirOnset on {3, 1, 6} Parry 1D";
    EXPECT_GT(cutoff_events, 0) << "Expected kCorridorCutoff on {3, 1, 6} Parry 1D";
    EXPECT_TRUE(has_open_seg && has_closed_seg) << "Geometric continuation must span both open and closed corridor";
  }

  // 2D manifold: Column() with {3, 1, 5} (60-deg prism with internal basal reflection on face 1,
  // generic rank 2) and finite Corridor -> exact kTirOnset AND kCorridorCutoff on J = 0.
  {
    int slots315[3];
    const int faces315[3] = { 3, 1, 5 };
    f.Resolve(faces315, 3, slots315);
    Corridor corridor315(f.normals, f.polygons, slots315, 3);

    const CausticTraceResult res2d =
        TraceCausticLocus(f.normals, slots315, 3, n, sun_dir, PoseManifold::Column(), &corridor315);
    EXPECT_EQ(res2d.generic_rank, 2);
    ASSERT_FALSE(res2d.curves.empty());
    int tir_events = 0;
    int cutoff_events = 0;
    bool has_open_seg = false;
    bool has_closed_seg = false;
    for (const PoseCurve& curve : res2d.curves) {
      for (const CurveSegment& seg : curve.segments) {
        has_open_seg = has_open_seg || seg.corridor_open;
        has_closed_seg = has_closed_seg || !seg.corridor_open;
      }
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kTirOnset) {
          tir_events++;
          EXPECT_EQ(ev.detail_index, 1);
          double j_ind = 0.0;
          double discs[kMaxFaceCount]{};
          if (!IndependentSignedJacobian2D(f.normals, slots315, 3, n, sun_dir, PoseManifold::Column(), ev.param, &j_ind,
                                           nullptr, nullptr, discs)) {
            ADD_FAILURE() << "Independent evaluation invalid at 2D TIR onset";
            continue;
          }
          EXPECT_LE(std::fabs(j_ind), 1e-10);
          EXPECT_NEAR(discs[1], 0.0, 1e-6);
        } else if (ev.kind == CurveEventKind::kCorridorCutoff) {
          cutoff_events++;
          double j_ind = 0.0;
          if (!IndependentSignedJacobian2D(f.normals, slots315, 3, n, sun_dir, PoseManifold::Column(), ev.param,
                                           &j_ind)) {
            ADD_FAILURE() << "Independent evaluation invalid at 2D corridor cutoff";
            continue;
          }
          EXPECT_LE(std::fabs(j_ind), 1e-10);
        }
      }
    }
    EXPECT_GT(tir_events, 0) << "Expected kTirOnset on {3, 1, 5} Column 2D";
    EXPECT_GT(cutoff_events, 0) << "Expected kCorridorCutoff on {3, 1, 5} Column 2D";
    EXPECT_TRUE(has_open_seg && has_closed_seg)
        << "2D caustic continuation must continue geometrically past corridor cutoff";
  }

  // Multi-internal-reflection path {3, 5, 6, 7, 3} on Column: verifies multi-step kTirOnset tracking.
  {
    int slots5[5];
    const int faces5[5] = { 3, 5, 6, 7, 3 };
    f.Resolve(faces5, 5, slots5);
    const CausticTraceResult res5 = TraceCausticLocus(f.normals, slots5, 5, n, sun_dir, PoseManifold::Column());
    EXPECT_EQ(res5.generic_rank, 2);
    ASSERT_FALSE(res5.curves.empty());
    int tir_events = 0;
    for (const PoseCurve& curve : res5.curves) {
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kTirOnset) {
          tir_events++;
          if (ev.detail_index < 1 || ev.detail_index > 3) {
            ADD_FAILURE() << "Unexpected internal step index " << ev.detail_index;
            continue;
          }
          double j_ind = 0.0;
          double discs[kMaxFaceCount]{};
          if (!IndependentSignedJacobian2D(f.normals, slots5, 5, n, sun_dir, PoseManifold::Column(), ev.param, &j_ind,
                                           nullptr, nullptr, discs)) {
            ADD_FAILURE() << "Independent evaluation invalid at 5-face TIR onset";
            continue;
          }
          EXPECT_LE(std::fabs(j_ind), 1e-10);
          EXPECT_NEAR(discs[ev.detail_index], 0.0, 1e-6);
        }
      }
    }
    EXPECT_GT(tir_events, 0) << "Expected kTirOnset events on {3, 5, 6, 7, 3} Column 2D";
  }
}

// =================================================================================================
// 7. Tight Bounded PoseManifold (Compact-Support Bounds) -> Clean kDomainBoundary Stops
// =================================================================================================

TEST(CausticContinuation, TightBoundedManifoldStopsAtDomainBoundary) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  // 2D Lowitz with compact-support zenith box [45 deg, 75 deg] and non-periodic azimuth [200 deg, 260 deg]
  // enclosing the upper Lowitz witness (zenith ~59.8 deg, az ~237.7 deg).
  {
    PoseManifold bounded;
    bounded.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(200.0, 260.0, false);
    bounded.axes[PoseManifold::kAxisZenith] = PoseAxis::FreeDeg(45.0, 75.0, false);
    bounded.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);

    const CausticTraceResult res = TraceCausticLocus(f.normals, slots, 2, n, sun_dir, bounded);
    EXPECT_EQ(res.generic_rank, 2);
    ASSERT_FALSE(res.curves.empty());

    int domain_events = 0;
    for (const PoseCurve& curve : res.curves) {
      EXPECT_FALSE(curve.coverage.closed);
      for (const PoseCurveNode& node : curve.nodes) {
        EXPECT_GE(node.param[PoseManifold::kAxisAzimuth], 200.0 * kDegToRad - 1e-10);
        EXPECT_LE(node.param[PoseManifold::kAxisAzimuth], 260.0 * kDegToRad + 1e-10);
        EXPECT_GE(node.param[PoseManifold::kAxisZenith], 45.0 * kDegToRad - 1e-10);
        EXPECT_LE(node.param[PoseManifold::kAxisZenith], 75.0 * kDegToRad + 1e-10);
      }
      for (const CurveEvent& ev : curve.events) {
        if (ev.kind == CurveEventKind::kDomainBoundary) {
          domain_events++;
          if (ev.detail_index != PoseManifold::kAxisAzimuth && ev.detail_index != PoseManifold::kAxisZenith) {
            ADD_FAILURE() << "Unexpected domain boundary axis " << ev.detail_index;
            continue;
          }
          const PoseAxis& ax = bounded.axes[ev.detail_index];
          const double d_bound = std::min(std::fabs(ev.param[ev.detail_index] - ax.min_val),
                                          std::fabs(ev.param[ev.detail_index] - ax.max_val));
          EXPECT_LT(d_bound, 1e-7) << "Domain boundary event did not land on exact bound";
          double j_ind = 0.0;
          if (!IndependentSignedJacobian2D(f.normals, slots, 2, n, sun_dir, bounded, ev.param, &j_ind)) {
            ADD_FAILURE() << "Independent evaluation invalid at domain boundary";
            continue;
          }
          EXPECT_LE(std::fabs(j_ind), 1e-10);
        }
      }
    }
    EXPECT_GE(domain_events, 2) << "Expected domain boundary stops on compact-support 2D box";
  }

  // 1D Plate with compact azimuth window inside the valid parhelion interval -> 2 kDomainBoundary events.
  {
    const CausticTraceResult full_plate = TraceFamily1D(f.normals, slots, 2, n, sun_dir, PoseManifold::Plate());
    ASSERT_FALSE(full_plate.curves.empty());
    const PoseCurve& c = full_plate.curves[0];
    ASSERT_GT(c.nodes.size(), 10u);
    const double t_lo = c.nodes[c.nodes.size() / 4].param[PoseManifold::kAxisAzimuth];
    const double t_hi = c.nodes[(3 * c.nodes.size()) / 4].param[PoseManifold::kAxisAzimuth];
    if (t_hi > t_lo + 0.05) {
      PoseManifold tight_plate = PoseManifold::Plate();
      tight_plate.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(t_lo, t_hi, false);
      const CausticTraceResult res1d = TraceFamily1D(f.normals, slots, 2, n, sun_dir, tight_plate);
      ASSERT_EQ(res1d.curves.size(), 1u);
      int bnd_cnt = 0;
      for (const CurveEvent& ev : res1d.curves[0].events) {
        if (ev.kind == CurveEventKind::kDomainBoundary) {
          bnd_cnt++;
          EXPECT_EQ(ev.detail_index, PoseManifold::kAxisAzimuth);
        }
      }
      EXPECT_EQ(bnd_cnt, 2);
    }
  }
}

// =================================================================================================
// 8. Cooperative Cancellation via DiscoveryStop
// =================================================================================================

TEST(CausticContinuation, CooperativeStopHonored) {
  const PrismFixture f;
  int slots[2];
  const int faces[2] = { 3, 5 };
  f.Resolve(faces, 2, slots);
  const double n = IceRefractiveIndex::Get(550.0);
  double sun_dir[3];
  AltAzDegToSky(20.0, 0.0, sun_dir);

  StopToken token;
  token.RequestCancel();
  DiscoveryStop stop;
  stop.token = &token;

  const CausticTraceResult r1 =
      TraceFamily1D(f.normals, slots, 2, n, sun_dir, PoseManifold::Parry(0.0), nullptr, {}, &stop);
  EXPECT_TRUE(r1.stop_requested);
  EXPECT_TRUE(r1.curves.empty());

  const CausticTraceResult r2 =
      TraceCausticLocus(f.normals, slots, 2, n, sun_dir, PoseManifold::Column(), nullptr, {}, &stop);
  EXPECT_TRUE(r2.stop_requested);
  EXPECT_TRUE(r2.curves.empty());
}

// =================================================================================================
// 9. Edge-Case Regressions: Narrow 1D Gap, Exact Stationary Node, Truncated Loop, Small Rank-2,
//    Param Validation, and Exact max_curves Budget Honesty
// =================================================================================================

TEST(CausticContinuation, EdgeCaseRegressions) {
  const PrismFixture f;
  const double n = IceRefractiveIndex::Get(550.0);

  // 9a. Narrow optical gap inside an all-valid coarse 1D periodic scan: basal reflection {1},
  //     free azimuth, zenith 20.000005 deg, roll 0 deg, sun (20 deg, 0.481705 deg). Must recover
  //     both sides of the gap and stitch across the periodic seam without discarding half the loop.
  {
    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun_gap[3];
    AltAzDegToSky(20.0, 0.481705, sun_gap);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 2.0 * kPi, true);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(20.000005);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);
    const CausticTraceResult res = TraceFamily1D(f.normals, slots1, 1, n, sun_gap, m);
    ASSERT_EQ(res.curves.size(), 1u);
    const PoseCurve& c = res.curves[0];
    EXPECT_FALSE(c.coverage.closed);
    EXPECT_FALSE(c.coverage.budget_truncated);
    EXPECT_GT(c.nodes.back().arclength, 6.2) << "Narrow optical gap discarded valid poses";
    int opt_bnds = 0;
    for (const CurveEvent& ev : c.events) {
      if (ev.kind == CurveEventKind::kOpticalBoundary) {
        opt_bnds++;
      }
    }
    EXPECT_EQ(opt_bnds, 2);
  }

  // 9b. Exact node hit on parhelion stationary point: Plate {3, 5} compact interval +-0.016 rad
  //     centered directly on the minimum with max_step = 0.004 must still emit kStationaryPoint.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const CausticTraceResult full_plate = TraceFamily1D(f.normals, slots35, 2, n, sun20, PoseManifold::Plate());
    double stat_az = -1.0;
    for (const PoseCurve& c : full_plate.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kStationaryPoint) {
          stat_az = ev.param[PoseManifold::kAxisAzimuth];
          break;
        }
      }
    }
    ASSERT_GE(stat_az, 0.0);
    PoseManifold centered = PoseManifold::Plate();
    centered.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(stat_az - 0.016, stat_az + 0.016, false);
    Family1DParams fp;
    fp.max_step = 0.004;
    const CausticTraceResult res = TraceFamily1D(f.normals, slots35, 2, n, sun20, centered, nullptr, fp);
    ASSERT_EQ(res.curves.size(), 1u);
    int stat_cnt = 0;
    for (const CurveEvent& ev : res.curves[0].events) {
      if (ev.kind == CurveEventKind::kStationaryPoint) {
        stat_cnt++;
      }
    }
    EXPECT_EQ(stat_cnt, 1) << "Exact node hit on stationary point suppressed kStationaryPoint";
  }

  // 9c. Budget-truncated periodic 1D trace must NOT be marked closed.
  {
    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Family1DParams fp;
    fp.max_nodes_per_branch = 2;
    const CausticTraceResult res = TraceFamily1D(f.normals, slots1, 1, n, sun20, PoseManifold::Plate(), nullptr, fp);
    ASSERT_EQ(res.curves.size(), 1u);
    EXPECT_TRUE(res.curves[0].coverage.budget_truncated);
    EXPECT_FALSE(res.curves[0].coverage.closed);
    EXPECT_FALSE(res.coverage.closed);
  }

  // 9d. Small, well-conditioned rank-2 map (n = 1.000000001 on 3-5, sigma1 ~ 2.9e-8,
  //     sigma2/sigma1 ~ 0.15 >> rank_tol) must classify as generic_rank == 2, not rank 0.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold tiny_box;
    tiny_box.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(-1.0, 1.0, false);
    tiny_box.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    tiny_box.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(-1.0, 1.0, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, 1.000000001, sun20, tiny_box);
    EXPECT_EQ(res.generic_rank, 2);
  }

  // 9e. Invalid step parameters are rejected cleanly (never hanging in retry loop).
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);

    CausticContinuationParams bad_neg;
    bad_neg.min_step = -1e-6;
    EXPECT_FALSE(ValidateParams(bad_neg));
    const CausticTraceResult r_bad =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Column(), nullptr, bad_neg);
    EXPECT_TRUE(r_bad.curves.empty());

    CausticContinuationParams bad_order;
    bad_order.min_step = 0.1;
    bad_order.max_step = 0.05;
    EXPECT_FALSE(ValidateParams(bad_order));

    Family1DParams bad_1d;
    bad_1d.min_step = 0.0;
    EXPECT_FALSE(ValidateParams(bad_1d));
    const CausticTraceResult r_bad1d =
        TraceFamily1D(f.normals, slots35, 2, n, sun20, PoseManifold::Plate(), nullptr, bad_1d);
    EXPECT_TRUE(r_bad1d.curves.empty());
  }

  // 9f. Reaching exact curve count max_curves == 3 on Lowitz 3-5 at 20 deg must NOT mark
  //     budget_truncated = true (all remaining seeds are duplicates of the 3 traced curves).
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);

    CausticContinuationParams p3;
    p3.max_curves = 3;
    const CausticTraceResult r3 =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Lowitz(0.0), nullptr, p3);
    EXPECT_EQ(r3.curves.size(), 3u);
    EXPECT_FALSE(r3.coverage.budget_truncated);

    CausticContinuationParams p2;
    p2.max_curves = 2;
    const CausticTraceResult r2 =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Lowitz(0.0), nullptr, p2);
    EXPECT_EQ(r2.curves.size(), 2u);
    EXPECT_TRUE(r2.coverage.budget_truncated);
  }

  // 9g. 1D periodic trace must NOT close across an interior grazing optical gap missed by step
  //     endpoints: basal reflection {1}, zenith 20.000005 deg, roll 0 deg, sun (20 deg, 0.6 deg).
  {
    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun_gap[3];
    AltAzDegToSky(20.0, 0.6, sun_gap);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 2.0 * kPi, true);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(20.000005);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);
    const CausticTraceResult res = TraceFamily1D(f.normals, slots1, 1, n, sun_gap, m);
    ASSERT_EQ(res.curves.size(), 1u);
    EXPECT_FALSE(res.curves[0].coverage.closed);
    EXPECT_FALSE(res.coverage.closed);
    int opt_bnds = 0;
    for (const CurveEvent& ev : res.curves[0].events) {
      if (ev.kind == CurveEventKind::kOpticalBoundary) {
        opt_bnds++;
      }
    }
    EXPECT_EQ(opt_bnds, 2) << "1D trace closed across an optically invalid interior gap";
  }

  // 9h. Stitching preserves backward boundary events when the seed lands on a domain boundary:
  //     Column {3, 5} at 20 deg, azimuth [220, 224] deg, periodic roll [-180, 180).
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(220.0, 224.0, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(-180.0, 180.0, true);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m);
    ASSERT_FALSE(res.curves.empty());
    bool hit_220 = false;
    bool hit_224 = false;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kDomainBoundary && ev.detail_index == PoseManifold::kAxisAzimuth) {
          const double az_deg = ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg;
          if (std::fabs(az_deg - 220.0) < 1e-2) {
            hit_220 = true;
          }
          if (std::fabs(az_deg - 224.0) < 1e-2) {
            hit_224 = true;
          }
        }
      }
    }
    EXPECT_TRUE(hit_220) << "Missing 220 deg domain boundary event after stitching";
    EXPECT_TRUE(hit_224) << "Missing 224 deg domain boundary event after stitching";
  }

  // 9i. Base-space arclength/tangent and max_curves enforcement on rank-1
  //     collapsed Column {3, 1, 6}; witness roll is not a curve coordinate.
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);

    const CausticTraceResult res = TraceCausticLocus(f.normals, slots316, 3, n, sun20, PoseManifold::Column());
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      for (size_t i = 1; i < c.nodes.size(); i++) {
        const PoseCurveNode& a = c.nodes[i - 1];
        const PoseCurveNode& b = c.nodes[i];
        const double d_az = AngleDiffDeg(b.param[PoseManifold::kAxisAzimuth] * kRadToDeg,
                                         a.param[PoseManifold::kAxisAzimuth] * kRadToDeg) *
                            kDegToRad;
        EXPECT_NEAR(b.arclength - a.arclength, std::fabs(d_az), 1e-8);
        EXPECT_NEAR(std::fabs(b.tangent[0]), 1.0, 1e-10);
        EXPECT_NEAR(b.tangent[1], 0.0, 1e-10);
        EXPECT_NEAR(b.tangent[2], 0.0, 1e-10);
      }
    }

    // Nonperiodic [180, 540] deg with max_curves = 1 must truncate cleanly at 1 curve.
    PoseManifold nonper;
    nonper.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(180.0, 540.0, false);
    nonper.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    nonper.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(-180.0, 180.0, true);
    CausticContinuationParams p1;
    p1.max_curves = 1;
    const CausticTraceResult r_lim = TraceCausticLocus(f.normals, slots316, 3, n, sun20, nonper, nullptr, p1);
    EXPECT_EQ(r_lim.curves.size(), 1u);
    EXPECT_TRUE(r_lim.coverage.budget_truncated);
  }

  // 9j. Compact Euler pole TiltedSpin(0 deg) on face {3}, az [100, 120] deg, roll [0, 20] deg:
  //     must cover full attainable az + roll in [100, 140] deg (including pose (100, 0) deg)
  //     with all poses staying within both bounds.
  {
    int slots3[1];
    const int faces3[1] = { 3 };
    f.Resolve(faces3, 1, slots3);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold pole;
    pole.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(100.0, 120.0, false);
    pole.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(0.0);
    pole.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(0.0, 20.0, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots3, 1, n, sun20, pole);
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());

    // All emitted poses must stay within both axis bounds.
    bool saw_pole_ev = false;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kDomainBoundary && ev.detail_index == PoseManifold::kAxisZenith) {
          saw_pole_ev = true;
        }
      }
      for (const PoseCurveNode& nd : c.nodes) {
        const double az_d = nd.param[PoseManifold::kAxisAzimuth] * kRadToDeg;
        const double r_d = nd.param[PoseManifold::kAxisRoll] * kRadToDeg;
        EXPECT_GE(az_d, 100.0 - 1e-6);
        EXPECT_LE(az_d, 120.0 + 1e-6);
        EXPECT_GE(r_d, 0.0 - 1e-6);
        EXPECT_LE(r_d, 20.0 + 1e-6);
      }
    }
    EXPECT_TRUE(saw_pole_ev);

    // At the exact north pole every az+roll fiber is ONE physical rotation.
    // Its integral is the independent single-pose throughput times the clipped
    // roll interval length, not a full 2pi roll or a Euclidean sqrt(2) length.
    const auto& pole_curve = res.curves.front();
    ASSERT_FALSE(pole_curve.nodes.empty());
    const auto& pole_node = pole_curve.nodes[pole_curve.nodes.size() / 2];
    const PathIntrinsic pole_path(FiberPrism(1.0), { 3 }, n);
    const auto fiber = EvaluateCollapsedFiber(pole_path, FiberDensity(), pole, sun20, pole_node);
    const double spin = pole_node.param[0] + pole_node.param[2];
    const double lo = std::max(0.0, spin - 120.0 * kDegToRad);
    const double hi = std::min(20.0 * kDegToRad, spin - 100.0 * kDegToRad);
    const double body[3] = { -pole_node.u[0], -pole_node.u[1], -pole_node.u[2] };
    Corridor pole_corridor(f.normals, f.polygons, slots3, 1);
    double directions[6], factors[1];
    PathOutputs out{};
    out.segment_directions = directions;
    out.interface_transmittances = factors;
    const double pole_incident[3] = { -sun20[0], -sun20[1], -sun20[2] };
    ASSERT_TRUE(EvaluatePath(f.normals, slots3, 1, n, pole_incident, pole_node.pose, &out));
    const double weight = pole_corridor.Evaluate(body, n).value * out.fresnel_transmission;
    ASSERT_GT(hi, lo);
    EXPECT_TRUE(fiber.summary.available);
    EXPECT_NEAR(fiber.summary.integral, (hi - lo) * weight, 1e-10);
    EXPECT_NEAR(fiber.summary.average, weight, 1e-10);
    EXPECT_TRUE(std::isnan(fiber.summary.weighted_integral));
    EXPECT_NE(fiber.summary.density_flags & static_cast<uint32_t>(AxisDensityFlag::kUndefinedPole), 0u);
    for (const auto& sample : fiber.samples) {
      EXPECT_LT(so3::Distance(sample.node.pose, pole_node.pose), 1e-7);
    }

    // Check independent sky coverage for both corner poses (100, 0) and (120, 20).
    const double inc[3] = { -sun20[0], -sun20[1], -sun20[2] };
    for (const std::pair<double, double>& pt : { std::make_pair(100.0, 0.0), std::make_pair(120.0, 20.0) }) {
      double pose[9];
      EulerPoseDeg(pt.first, 0.0, pt.second, pose);
      double out_dir[3];
      if (!TracePathChain<double>(f.normals, slots3, 1, n, inc, pose, out_dir, nullptr, nullptr)) {
        ADD_FAILURE() << "Corner pose (" << pt.first << ", " << pt.second << ") unexpectedly invalid";
        continue;
      }
      const double sky_ref[3] = { -out_dir[0], -out_dir[1], -out_dir[2] };
      double min_ang_deg = 180.0;
      for (const PoseCurve& c : res.curves) {
        for (const PoseCurveNode& nd : c.nodes) {
          min_ang_deg = std::min(min_ang_deg, so3::AngleBetween(sky_ref, nd.sky) * kRadToDeg);
        }
      }
      EXPECT_LT(min_ang_deg, 1.0) << "Compact Euler pole missed sky direction for (" << pt.first << ", " << pt.second
                                  << ")";
    }
  }

  // 9k. Fine 1D step resolving the parhelion near-zero neighborhood with > 4 nodes must still
  //     emit kStationaryPoint: Plate {3, 5}, +-1.6e-6 rad centered on minimum, step = 1e-7.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const CausticTraceResult full_plate = TraceFamily1D(f.normals, slots35, 2, n, sun20, PoseManifold::Plate());
    double stat_az = -1.0;
    for (const PoseCurve& c : full_plate.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kStationaryPoint) {
          stat_az = ev.param[PoseManifold::kAxisAzimuth];
          break;
        }
      }
    }
    ASSERT_GE(stat_az, 0.0);
    PoseManifold fine = PoseManifold::Plate();
    fine.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(stat_az - 1.6e-6, stat_az + 1.6e-6, false);
    Family1DParams fp;
    fp.min_step = 1e-7;
    fp.max_step = 1e-7;
    const CausticTraceResult res = TraceFamily1D(f.normals, slots35, 2, n, sun20, fine, nullptr, fp);
    ASSERT_EQ(res.curves.size(), 1u);
    int stat_cnt = 0;
    for (const CurveEvent& ev : res.curves[0].events) {
      if (ev.kind == CurveEventKind::kStationaryPoint) {
        stat_cnt++;
      }
    }
    EXPECT_EQ(stat_cnt, 1) << "Fine 1D step suppressed parhelion kStationaryPoint";
  }

  // 9l. Partial-chain internal incidence failure must NOT be mislabeled as a Snell failure:
  //     Column {3, 1, 6} at (az = 0 deg, roll = 0 deg), sun 20 deg fails at internal face margin 2.
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const double inc[3] = { -sun20[0], -sun20[1], -sun20[2] };
    double pose[9];
    EulerPoseDeg(0.0, 90.0, 0.0, pose);
    double out_dir[3];
    ChainDomain dom;
    double mbuf[kMaxDomainMargins]{};
    dom.margins = mbuf;
    const bool ok = TracePathChain<double>(f.normals, slots316, 3, n, inc, pose, out_dir, nullptr, &dom);
    EXPECT_FALSE(ok);
    const OpticalMarginVerdict v = ClassifyChainMargins(ok, dom, 3);
    EXPECT_FALSE(v.valid);
    EXPECT_EQ(v.failing_index, 2);
    EXPECT_FALSE(v.failing_is_snell) << "Internal incidence failure was misclassified as Snell failure";
  }

  // 9m. Sun-azimuth rotation invariance on C16 Column {3, 5} at sun (alt=20 deg, az=5 deg):
  //     cliff-adjacent mixed-cell refinement must recover all 4 optical endpoints and both lower
  //     cliff tails, including (az=163.122062 deg, roll=135.482907 deg).
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun_rot[3];
    AltAzDegToSky(20.0, 5.0, sun_rot);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun_rot, PoseManifold::Column());
    EXPECT_EQ(res.generic_rank, 2);

    int total_opt_bnds = 0;
    double min_dist_target_deg = 180.0;
    const double target_az = 163.122062;
    const double target_roll = 135.482907;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kOpticalBoundary) {
          total_opt_bnds++;
        }
      }
      for (size_t i = 0; i + 1 < c.nodes.size(); i++) {
        const double a_az = c.nodes[i].param[PoseManifold::kAxisAzimuth] * kRadToDeg;
        const double a_r = c.nodes[i].param[PoseManifold::kAxisRoll] * kRadToDeg;
        const double b_az = c.nodes[i + 1].param[PoseManifold::kAxisAzimuth] * kRadToDeg;
        const double b_r = c.nodes[i + 1].param[PoseManifold::kAxisRoll] * kRadToDeg;
        const double sx = AngleDiffDeg(b_az, a_az);
        const double sy = AngleDiffDeg(b_r, a_r);
        const double px = AngleDiffDeg(target_az, a_az);
        const double py = AngleDiffDeg(target_roll, a_r);
        const double s2 = sx * sx + sy * sy;
        const double t = (s2 > 0.0) ? std::clamp((px * sx + py * sy) / s2, 0.0, 1.0) : 0.0;
        min_dist_target_deg = std::min(min_dist_target_deg, std::hypot(px - t * sx, py - t * sy));
      }
    }
    EXPECT_GE(total_opt_bnds, 4) << "Sun azimuth 5 deg lost C16 lower optical endpoints";
    EXPECT_LT(min_dist_target_deg, 1.0) << "Sun azimuth 5 deg missed lower C16 tail pose";
  }

  // 9n. Cliff-march corridor cutoff: C16 Column {3, 5} with prism heights 0.4461242675781 and
  //     0.4461253675781 has positive A_P at the penultimate nodes and empty A_P at both optical
  //     endpoints of the upper tangent arc -> must emit kCorridorCutoff on true segment splits
  //     near both ends, match direct Corridor::Evaluate on each side, and keep raw |J| <= cap.
  for (double short_h : { 0.4461242675781, 0.4461253675781 }) {
    const PrismFixture f_short(short_h);
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f_short.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f_short.normals, f_short.polygons, slots35, 2);
    const CausticTraceResult res =
        TraceCausticLocus(f_short.normals, slots35, 2, n, sun20, PoseManifold::Column(), &corr);
    bool found_upper_with_cutoffs = false;
    for (const PoseCurve& c : res.curves) {
      // Verify |J_reg| <= 1e-12 everywhere (including cliff cutoff splits) and raw |J| <= 1e-11
      // on well-conditioned interior nodes across ALL curves (upper and lower arcs).
      for (size_t i = 1; i + 1 < c.nodes.size(); i++) {
        double j_ind = 0.0;
        double j_reg = 0.0;
        double min_snell_disc = 0.0;
        if (!IndependentSignedJacobian2D(f_short.normals, slots35, 2, n, sun20, PoseManifold::Column(),
                                         c.nodes[i].param, &j_ind, nullptr, nullptr, nullptr, &j_reg,
                                         &min_snell_disc)) {
          ADD_FAILURE() << "Independent evaluation invalid at short-prism node " << i;
          continue;
        }
        EXPECT_LE(std::fabs(j_reg), 1e-12)
            << "Short-prism (h=" << short_h << ") interior node " << i << " |J_reg|=" << j_reg;
        if (min_snell_disc >= 1e-2) {
          EXPECT_LE(std::fabs(j_ind), 1e-11)
              << "Short-prism (h=" << short_h << ") interior node " << i << " |J|=" << j_ind;
        }
      }
      double max_alt = -90.0;
      for (const PoseCurveNode& nd : c.nodes) {
        double alt = 0.0;
        double az = 0.0;
        SkyToAltAzDeg(nd.sky, &alt, &az);
        max_alt = std::max(max_alt, alt);
      }
      if (max_alt > 40.0) {
        int cutoffs = 0;
        for (const CurveEvent& ev : c.events) {
          if (ev.kind == CurveEventKind::kCorridorCutoff) {
            cutoffs++;
            // Cutoff must sit on an actual segment boundary separating open and closed sides.
            bool at_seg_split = false;
            for (size_t s = 0; s + 1 < c.segments.size(); s++) {
              const double s_split = c.nodes[static_cast<size_t>(c.segments[s].end_idx)].arclength;
              if (std::fabs(s_split - ev.arclength) < 1e-7 &&
                  c.segments[s].corridor_open != c.segments[s + 1].corridor_open) {
                at_seg_split = true;
                break;
              }
            }
            EXPECT_TRUE(at_seg_split) << "Cliff kCorridorCutoff at h=" << short_h << " s=" << ev.arclength
                                      << " did not split segment corridor_open states";
          }
        }
        EXPECT_GE(cutoffs, 2) << "Upper arc cliff tails missed kCorridorCutoff events at h=" << short_h;
        if (c.segments.size() < 3u) {
          ADD_FAILURE() << "Expected open middle segment flanked by closed cliff segments at h=" << short_h;
          continue;
        }
        EXPECT_FALSE(c.segments.front().corridor_open);
        EXPECT_TRUE(c.segments[1].corridor_open);
        EXPECT_FALSE(c.segments.back().corridor_open);
        // Verify direct Corridor::Evaluate agrees with segment corridor_open on both sides of the
        // front and back cliff splits (midpoint of each terminal segment and interior of open seg).
        auto eval_open_at_pose = [&](const double pose[9]) {
          const double inc[3] = { -sun20[0], -sun20[1], -sun20[2] };
          double s_body[3];
          WorldToBody(pose, inc, s_body);
          const EntryMeasure em = corr.Evaluate(s_body, n);
          return em.status == EntryMeasureStatus::kOk && em.value > 0.0;
        };
        EXPECT_FALSE(eval_open_at_pose(c.nodes.front().pose));
        EXPECT_FALSE(eval_open_at_pose(c.nodes.back().pose));
        const int mid_open_idx = (c.segments[1].start_idx + c.segments[1].end_idx) / 2;
        EXPECT_TRUE(eval_open_at_pose(c.nodes[static_cast<size_t>(mid_open_idx)].pose));
        found_upper_with_cutoffs = (cutoffs >= 2);
      }
    }
    EXPECT_TRUE(found_upper_with_cutoffs) << "Missing upper arc cutoffs at h=" << short_h;
  }

  // 9o. Compact-bounds Lowitz cusp preservation: Lowitz {3, 5} at 20 deg bounded to +-0.02 deg
  //     around the genuine cusp (197.81628321, 13.831146705) deg must emit kCusp.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold compact = PoseManifold::Lowitz(0.0);
    compact.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(197.81628321 - 0.02, 197.81628321 + 0.02, false);
    compact.axes[PoseManifold::kAxisZenith] = PoseAxis::FreeDeg(13.831146705 - 0.02, 13.831146705 + 0.02, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, compact);
    ASSERT_FALSE(res.curves.empty());
    int cusp_cnt = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kCusp) {
          cusp_cnt++;
        }
      }
    }
    EXPECT_EQ(cusp_cnt, 1) << "Compact +-0.02 deg bounds suppressed a genuine Lowitz cusp";
  }

  // 9p. Narrow valid 1D branch between invalid scan samples: face {2}, zenith 20.000005 deg,
  //     roll 0 deg, sun (20 deg, 0.6 deg) at default 360 scan samples must recover [180.558, 180.642] deg.
  {
    int slots2[1];
    const int faces2[1] = { 2 };
    f.Resolve(faces2, 1, slots2);
    double sun_narrow[3];
    AltAzDegToSky(20.0, 0.6, sun_narrow);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 2.0 * kPi, true);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(20.000005);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);
    const CausticTraceResult res = TraceFamily1D(f.normals, slots2, 1, n, sun_narrow, m);
    ASSERT_EQ(res.curves.size(), 1u);
    EXPECT_FALSE(res.curves[0].coverage.closed);
    const double az_lo = res.curves[0].nodes.front().param[PoseManifold::kAxisAzimuth] * kRadToDeg;
    const double az_hi = res.curves[0].nodes.back().param[PoseManifold::kAxisAzimuth] * kRadToDeg;
    EXPECT_NEAR(az_lo, 180.558, 0.01);
    EXPECT_NEAR(az_hi, 180.642, 0.01);
    int opt_bnds = 0;
    for (const CurveEvent& ev : res.curves[0].events) {
      if (ev.kind == CurveEventKind::kOpticalBoundary) {
        opt_bnds++;
      }
    }
    EXPECT_EQ(opt_bnds, 2);
  }

  // 9q. Rank-one collapsed node sigma1 must match independent 2D manifold Jet<2> SVD even when
  //     the representative roll slides (Column {3, 1, 6} at 20 deg).
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const PoseManifold column = PoseManifold::Column();
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots316, 3, n, sun20, column);
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      for (size_t i = 0; i < c.nodes.size(); i += std::max<size_t>(1, c.nodes.size() / 20)) {
        const PoseCurveNode& nd = c.nodes[i];
        double j_ind = 0.0;
        double s1_ind = 0.0;
        double s2_ind = 0.0;
        if (!IndependentSignedJacobian2D(f.normals, slots316, 3, n, sun20, column, nd.param, &j_ind, &s1_ind,
                                         &s2_ind)) {
          ADD_FAILURE() << "Independent Jet<2> invalid on rank-1 node " << i;
          continue;
        }
        EXPECT_NEAR(nd.sigma1, s1_ind, 1e-6) << "Rank-1 collapsed node sigma1 deviated from 2D manifold SVD";
        EXPECT_NEAR(nd.sigma2, s2_ind, 1e-6);
      }
    }
  }

  // 9r. Collapsed rank-one continuation must obey params.max_steps_per_branch and report truncation.
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    CausticContinuationParams p_one;
    p_one.max_steps_per_branch = 1;
    const CausticTraceResult res =
        TraceCausticLocus(f.normals, slots316, 3, n, sun20, PoseManifold::Column(), nullptr, p_one);
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    EXPECT_TRUE(res.coverage.budget_truncated);
    for (const PoseCurve& c : res.curves) {
      EXPECT_LE(c.nodes.size(), 3u) << "Collapsed branch ignored max_steps_per_branch=1";
      EXPECT_TRUE(c.coverage.budget_truncated);
    }
  }

  // 9s. Rank-one segment/interval deduplication: Column face {2} at 20 deg, az [120, 240] deg,
  //     roll [0, 1] deg must emit 1 curve (no replay) and max_curves=1 must NOT falsely truncate.
  {
    int slots2[1];
    const int faces2[1] = { 2 };
    f.Resolve(faces2, 1, slots2);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(120.0, 240.0, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(0.0, 1.0, false);

    const CausticTraceResult r_def = TraceCausticLocus(f.normals, slots2, 1, n, sun20, m);
    EXPECT_EQ(r_def.generic_rank, 1);
    EXPECT_EQ(r_def.curves.size(), 1u);
    EXPECT_FALSE(r_def.coverage.budget_truncated);

    CausticContinuationParams p1;
    p1.max_curves = 1;
    const CausticTraceResult r_one = TraceCausticLocus(f.normals, slots2, 1, n, sun20, m, nullptr, p1);
    EXPECT_EQ(r_one.curves.size(), 1u);
    EXPECT_FALSE(r_one.coverage.budget_truncated);
  }

  // 9t. Periodic span validation: a compact angular interval marked periodic (span != 2*pi) must
  //     be rejected by PoseManifold::IsValid() before tracing.
  {
    PoseManifold bad_per = PoseManifold::Plate();
    bad_per.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(100.0, 120.0, true);
    EXPECT_FALSE(bad_per.IsValid());

    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const CausticTraceResult res = TraceFamily1D(f.normals, slots1, 1, n, sun20, bad_per);
    EXPECT_TRUE(res.curves.empty());
  }

  // 9u. Double internal TIR onset inside a single 1D step: Parry {3, 1, 6}, roll 0 deg,
  //     sun altitude 32.027351 deg has internal_disc[1] crossing - -> + -> - inside [178.8, 181.7] deg.
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun_tir[3];
    AltAzDegToSky(32.027351, 0.0, sun_tir);
    const CausticTraceResult res = TraceFamily1D(f.normals, slots316, 3, n, sun_tir, PoseManifold::Parry(0.0));
    int tir_in_window = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kTirOnset && ev.detail_index == 1) {
          const double az_d = WrapAngleDeg(ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
          if (az_d > 178.0 && az_d < 182.0) {
            tir_in_window++;
          }
        }
      }
    }
    EXPECT_GE(tir_in_window, 2) << "1D step skipped double internal TIR onset";
  }

  // 9v. Double corridor cutoff inside a single 1D step: Parry {3, 5}, sun 20 deg,
  //     prism height 0.00572556886455 opens and closes inside [268.9, 271.8] deg.
  {
    const PrismFixture f_thin(0.00572556886455);
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f_thin.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f_thin.normals, f_thin.polygons, slots35, 2);
    const CausticTraceResult res = TraceFamily1D(f_thin.normals, slots35, 2, n, sun20, PoseManifold::Parry(0.0), &corr);
    int cutoffs = 0;
    int open_segs = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kCorridorCutoff) {
          cutoffs++;
        }
      }
      for (const CurveSegment& seg : c.segments) {
        if (seg.corridor_open) {
          open_segs++;
        }
      }
    }
    EXPECT_GE(cutoffs, 2) << "1D step skipped double corridor cutoff";
    EXPECT_GE(open_segs, 1) << "1D step failed to split narrow open corridor segment";
  }

  // 9w. Euler-pole collapsed curve must report 2D manifold Jacobian sigma1 (not 1D slice speed):
  //     TiltedSpin(0 deg) on {3, 5}, sun 20 deg.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    const PoseManifold pole = PoseManifold::TiltedSpin(0.0);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, pole);
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      for (size_t i = 0; i < c.nodes.size(); i += std::max<size_t>(1, c.nodes.size() / 12)) {
        double j_ind = 0.0;
        double s1_ind = 0.0;
        double s2_ind = 0.0;
        if (!IndependentSignedJacobian2D(f.normals, slots35, 2, n, sun20, pole, c.nodes[i].param, &j_ind, &s1_ind,
                                         &s2_ind)) {
          ADD_FAILURE() << "Independent Jet<2> invalid at pole node " << i;
          continue;
        }
        EXPECT_NEAR(c.nodes[i].sigma1, s1_ind, 1e-5) << "Euler-pole node reported 1D speed instead of 2D sigma1";
        EXPECT_NEAR(c.nodes[i].sigma2, s2_ind, 1e-5);
      }
    }
  }

  // 9x. Bounded Euler pole with total spin > 360 deg must NOT invent a kDomainBoundary strictly
  //     inside both axis bounds: zenith=0, az=[140, 350] deg, roll=[80, 280] deg, {3, 5}, sun 20 deg.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(140.0, 350.0, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(0.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(80.0, 280.0, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m);
    EXPECT_EQ(res.generic_rank, 1);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kDomainBoundary && ev.detail_index == PoseManifold::kAxisAzimuth) {
          const double az_d = ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg;
          const bool at_bound = (std::fabs(az_d - 140.0) < 1e-3) || (std::fabs(az_d - 350.0) < 1e-3);
          EXPECT_TRUE(at_bound) << "Bounded pole emitted interior kDomainBoundary(az) at az=" << az_d;
        }
      }
    }
  }

  // 9y. Ultra-tight compact Lowitz cusp (+-0.00020 deg around (197.81628321, 13.831146705) deg)
  //     must still emit kCusp while C16 mirror keeps zero cusps even at residual_tol=1e-16.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold tight = PoseManifold::Lowitz(0.0);
    tight.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(197.81628321 - 0.00020, 197.81628321 + 0.00020, false);
    tight.axes[PoseManifold::kAxisZenith] = PoseAxis::FreeDeg(13.831146705 - 0.00020, 13.831146705 + 0.00020, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, tight);
    ASSERT_FALSE(res.curves.empty());
    int cusp_cnt = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kCusp) {
          cusp_cnt++;
        }
      }
    }
    EXPECT_EQ(cusp_cnt, 1) << "Tight +-0.00020 deg bounds suppressed genuine Lowitz cusp";

    // Also verify C16 mirror emits zero cusps at residual_tol = 1e-16.
    CausticContinuationParams p_tight;
    p_tight.residual_tol = 1e-16;
    const CausticTraceResult c16_tight =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Column(), nullptr, p_tight);
    for (const PoseCurve& c : c16_tight.curves) {
      for (const CurveSegment& seg : c.segments) {
        if (seg.kind == CurveSegmentKind::kPointImage) {
          const double s0 = c.nodes[static_cast<size_t>(seg.start_idx)].arclength;
          const double s1 = c.nodes[static_cast<size_t>(seg.end_idx)].arclength;
          for (const CurveEvent& ev : c.events) {
            if (ev.kind == CurveEventKind::kCusp) {
              EXPECT_FALSE(ev.arclength >= s0 - 1e-9 && ev.arclength <= s1 + 1e-9)
                  << "C16 mirror emitted spurious cusp at residual_tol=1e-16";
            }
          }
        }
      }
    }
  }

  // 9z. 1D corridor-split node budget enforcement & single-node closed corridor state:
  //     Parry {3, 1, 6}, height 0.8, sun 20 deg.
  {
    const PrismFixture f08(0.8);
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f08.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f08.normals, f08.polygons, slots316, 3);

    Family1DParams p21;
    p21.max_nodes_per_branch = 21;
    const CausticTraceResult r21 =
        TraceFamily1D(f08.normals, slots316, 3, n, sun20, PoseManifold::Parry(0.0), &corr, p21);
    ASSERT_FALSE(r21.curves.empty());
    for (const PoseCurve& c : r21.curves) {
      EXPECT_LE(c.nodes.size(), 21u) << "Corridor split exceeded max_nodes_per_branch=21";
    }

    Family1DParams p1;
    p1.max_nodes_per_branch = 1;
    const CausticTraceResult r1 =
        TraceFamily1D(f08.normals, slots316, 3, n, sun20, PoseManifold::Parry(0.0), &corr, p1);
    ASSERT_FALSE(r1.curves.empty());
    bool saw_closed_single = false;
    for (const PoseCurve& c : r1.curves) {
      EXPECT_EQ(c.nodes.size(), 1u);
      if (c.segments.size() == 1u) {
        double s_body[3];
        WorldToBody(c.nodes[0].pose, sun20, s_body);
        s_body[0] = -s_body[0];
        s_body[1] = -s_body[1];
        s_body[2] = -s_body[2];
        const EntryMeasure em = corr.Evaluate(s_body, n);
        const bool expected_open = (em.status == EntryMeasureStatus::kOk && em.value > 0.0);
        EXPECT_EQ(c.segments[0].corridor_open, expected_open);
        if (!expected_open) {
          saw_closed_single = true;
        }
      }
    }
    EXPECT_TRUE(saw_closed_single);
  }

  // 9aa. Continuous Corridor::OverlapMargin + ultra-narrow 1D double corridor cutoff:
  //      Parry {3, 5}, roll 0 deg, sun 20 deg, prism height 0.0001 has A_P = 0 at 269.90 and
  //      270.10 deg and A_P > 0 at 270.00 deg inside a single default step.
  {
    const PrismFixture f_ultra(0.0001);
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f_ultra.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f_ultra.normals, f_ultra.polygons, slots35, 2);

    auto eval_margin_at = [&](double az_deg) {
      double pose[9];
      EulerPoseDeg(az_deg, 90.0, 0.0, pose);
      const double inc[3] = { -sun20[0], -sun20[1], -sun20[2] };
      double s_body[3];
      WorldToBody(pose, inc, s_body);
      return corr.OverlapMargin(s_body, n);
    };
    EXPECT_LT(eval_margin_at(269.90), 0.0);
    EXPECT_GT(eval_margin_at(270.00), 0.0);
    EXPECT_LT(eval_margin_at(270.10), 0.0);

    // One-face external reflection OverlapMargin: positive when cos_i > 0, NaN on backface.
    int slots1[1];
    const int faces1[1] = { 1 };
    f_ultra.Resolve(faces1, 1, slots1);
    Corridor corr_ext(f_ultra.normals, f_ultra.polygons, slots1, 1);
    const double s_down[3] = { 0.0, 0.0, -1.0 };
    const double s_up[3] = { 0.0, 0.0, 1.0 };
    EXPECT_GT(corr_ext.OverlapMargin(s_down, n), 0.5);
    EXPECT_TRUE(std::isnan(corr_ext.OverlapMargin(s_up, n)));

    const CausticTraceResult res =
        TraceFamily1D(f_ultra.normals, slots35, 2, n, sun20, PoseManifold::Parry(0.0), &corr);
    int cutoffs_near_270 = 0;
    int open_segs_near_270 = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kCorridorCutoff) {
          const double az_d = WrapAngleDeg(ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
          if (std::fabs(AngleDiffDeg(az_d, 270.0)) < 1.0) {
            cutoffs_near_270++;
          }
        }
      }
      for (const CurveSegment& seg : c.segments) {
        if (seg.corridor_open) {
          const double az_lo = WrapAngleDeg(c.nodes[static_cast<size_t>(seg.start_idx)].param[0] * kRadToDeg);
          const double az_hi = WrapAngleDeg(c.nodes[static_cast<size_t>(seg.end_idx)].param[0] * kRadToDeg);
          if (std::fabs(AngleDiffDeg(az_lo, 270.0)) < 1.0 && std::fabs(AngleDiffDeg(az_hi, 270.0)) < 1.0) {
            open_segs_near_270++;
          }
        }
      }
    }
    EXPECT_GE(cutoffs_near_270, 2) << "1D continuous-margin probe missed ultra-narrow corridor cutoffs";
    EXPECT_GE(open_segs_near_270, 1) << "1D continuous-margin probe failed to split ultra-narrow open segment";
  }

  // 9ab. 2D rank-2 double corridor cutoff inside one accepted step: Column {3, 5}, sun 20 deg,
  //      prism height 0.0034822892640643 opens around (az=269.94966 deg, roll=330.95808 deg)
  //      inside a closed-to-closed step.
  {
    const PrismFixture f_2d_thin(0.0034822892640643);
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f_2d_thin.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f_2d_thin.normals, f_2d_thin.polygons, slots35, 2);
    const CausticTraceResult res =
        TraceCausticLocus(f_2d_thin.normals, slots35, 2, n, sun20, PoseManifold::Column(), &corr);
    EXPECT_EQ(res.generic_rank, 2);
    int cutoffs_near_target = 0;
    bool found_open_near_target = false;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kCorridorCutoff) {
          const double az_d = WrapAngleDeg(ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
          const double r_d = WrapAngleDeg(ev.param[PoseManifold::kAxisRoll] * kRadToDeg);
          if (std::fabs(AngleDiffDeg(az_d, 269.95)) < 2.0 && std::fabs(AngleDiffDeg(r_d, 330.96)) < 5.0) {
            cutoffs_near_target++;
          }
        }
      }
      for (const CurveSegment& seg : c.segments) {
        if (!seg.corridor_open) {
          continue;
        }
        for (int idx = seg.start_idx; idx <= seg.end_idx; idx++) {
          const double az_d = WrapAngleDeg(c.nodes[static_cast<size_t>(idx)].param[0] * kRadToDeg);
          const double r_d = WrapAngleDeg(c.nodes[static_cast<size_t>(idx)].param[2] * kRadToDeg);
          if (std::fabs(AngleDiffDeg(az_d, 269.95)) < 2.0 && std::fabs(AngleDiffDeg(r_d, 330.96)) < 5.0) {
            found_open_near_target = true;
          }
        }
      }
    }
    EXPECT_GE(cutoffs_near_target, 2) << "2D rank-2 step skipped double corridor cutoff";
    EXPECT_TRUE(found_open_near_target) << "2D rank-2 step failed to split narrow open corridor segment";
  }

  // 9ac. 2D rank-1 collapsed fiber double TIR onset inside one step: {3, 1, 6}, zenith=90 deg,
  //      roll in [-0.2, 0.2] deg, sun altitude 32.027351 deg exercises the unified TIR detector on
  //      TraceContinuousRank1AxisAligned.
  {
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f.Resolve(faces316, 3, slots316);
    double sun_tir[3];
    AltAzDegToSky(32.027351, 0.0, sun_tir);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 2.0 * kPi, true);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(-0.2, 0.2, false);
    const CausticTraceResult res = TraceCausticLocus(f.normals, slots316, 3, n, sun_tir, m);
    EXPECT_EQ(res.generic_rank, 1);
    int tir_in_window = 0;
    for (const PoseCurve& c : res.curves) {
      for (const CurveEvent& ev : c.events) {
        if (ev.kind == CurveEventKind::kTirOnset && ev.detail_index == 1) {
          const double az_d = WrapAngleDeg(ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
          if (az_d > 178.0 && az_d < 182.0) {
            tir_in_window++;
          }
        }
      }
    }
    EXPECT_GE(tir_in_window, 2) << "Rank-1 collapsed step skipped double internal TIR onset";
  }

  // 9ad. Node-budget truncation must never leave events past curve.nodes.back().arclength:
  //      Parry {3, 1, 6}, roll 0 deg, sun 20 deg, height 0.4, max_nodes_per_branch = 25.
  {
    const PrismFixture f04(0.4);
    int slots316[3];
    const int faces316[3] = { 3, 1, 6 };
    f04.Resolve(faces316, 3, slots316);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    Corridor corr(f04.normals, f04.polygons, slots316, 3);
    Family1DParams p25;
    p25.max_nodes_per_branch = 25;
    const CausticTraceResult res =
        TraceFamily1D(f04.normals, slots316, 3, n, sun20, PoseManifold::Parry(0.0), &corr, p25);
    ASSERT_FALSE(res.curves.empty());
    for (const PoseCurve& c : res.curves) {
      EXPECT_LE(c.nodes.size(), 25u);
      const double max_s = c.nodes.back().arclength;
      for (const CurveEvent& ev : c.events) {
        EXPECT_GE(ev.arclength, -1e-12);
        EXPECT_LE(ev.arclength, max_s + 1e-12)
            << "Truncated branch emitted event at s=" << ev.arclength << " past final node s=" << max_s;
      }
    }
  }

  // 9ae. Basal-reflection {1} grazing-gap fixture (zenith=20.000005 deg, roll=0 deg,
  //      sun=(20 deg, 0.6 deg)): (a) with unit-height prism corridor, the clipped step entering
  //      the optical gap must still emit its kCorridorCutoff (~180.50-180.51 deg) and close the
  //      terminal segment through 180.557778 deg alongside the right-side cutoff (~180.698 deg);
  //      (b) without corridor and max_nodes_per_branch=70, periodic seam stitching must enforce
  //      the per-branch node budget and retain only segments/events within the returned arclength.
  {
    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun_gap[3];
    AltAzDegToSky(20.0, 0.6, sun_gap);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 2.0 * kPi, true);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(20.000005);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);

    // (a) Corridor cutoffs on both sides of the grazing gap.
    Corridor corr(f.normals, f.polygons, slots1, 1);
    const CausticTraceResult res_corr = TraceFamily1D(f.normals, slots1, 1, n, sun_gap, m, &corr);
    ASSERT_EQ(res_corr.curves.size(), 1u);
    const PoseCurve& c_corr = res_corr.curves[0];
    EXPECT_FALSE(c_corr.coverage.closed);
    int left_cutoffs = 0;
    int right_cutoffs = 0;
    for (const CurveEvent& ev : c_corr.events) {
      if (ev.kind == CurveEventKind::kCorridorCutoff) {
        const double az_d = WrapAngleDeg(ev.param[PoseManifold::kAxisAzimuth] * kRadToDeg);
        if (az_d > 180.4 && az_d < 180.56) {
          left_cutoffs++;
        } else if (az_d > 180.64 && az_d < 180.8) {
          right_cutoffs++;
        }
      }
    }
    EXPECT_GE(left_cutoffs, 1) << "Missing corridor cutoff on the clipped left side of the grazing gap";
    EXPECT_GE(right_cutoffs, 1) << "Missing corridor cutoff on the right side of the grazing gap";
    ASSERT_GE(c_corr.segments.size(), 3u);
    EXPECT_FALSE(c_corr.segments.front().corridor_open);
    EXPECT_FALSE(c_corr.segments.back().corridor_open);

    // (b) Periodic seam stitching honors max_nodes_per_branch = 70.
    Family1DParams p70;
    p70.max_nodes_per_branch = 70;
    const CausticTraceResult res_cap = TraceFamily1D(f.normals, slots1, 1, n, sun_gap, m, nullptr, p70);
    ASSERT_EQ(res_cap.curves.size(), 1u);
    const PoseCurve& c_cap = res_cap.curves[0];
    EXPECT_LE(c_cap.nodes.size(), 70u);
    EXPECT_TRUE(c_cap.coverage.budget_truncated);
    EXPECT_TRUE(res_cap.coverage.budget_truncated);
    const double max_s = c_cap.nodes.back().arclength;
    for (const CurveEvent& ev : c_cap.events) {
      EXPECT_GE(ev.arclength, -1e-12);
      EXPECT_LE(ev.arclength, max_s + 1e-12);
    }
    for (const CurveSegment& seg : c_cap.segments) {
      EXPECT_GE(seg.start_idx, 0);
      EXPECT_LT(seg.end_idx, static_cast<int>(c_cap.nodes.size()));
    }
  }

  // 9af. Engineering valid-domain step floor: ValidateParams rejects min_step < 1e-10 rad for
  //      both 1D and 2D params, while min_step = max_step = 1e-10 rad makes finite bounded
  //      progress to max_nodes_per_branch = 3 without hanging.
  {
    int slots1[1];
    const int faces1[1] = { 1 };
    f.Resolve(faces1, 1, slots1);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(0.0, 0.001, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(0.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::PinnedDeg(0.0);

    Family1DParams p_sub_1d;
    p_sub_1d.min_step = 1e-14;
    p_sub_1d.max_step = 1e-14;
    EXPECT_FALSE(ValidateParams(p_sub_1d));
    p_sub_1d.min_step = 9.9e-11;
    p_sub_1d.max_step = 1e-9;
    EXPECT_FALSE(ValidateParams(p_sub_1d));
    EXPECT_TRUE(TraceFamily1D(f.normals, slots1, 1, n, sun20, m, nullptr, p_sub_1d).curves.empty());

    CausticContinuationParams p_sub_2d;
    p_sub_2d.min_step = 1e-14;
    EXPECT_FALSE(ValidateParams(p_sub_2d));
    p_sub_2d.min_step = 9.9e-11;
    EXPECT_FALSE(ValidateParams(p_sub_2d));

    Family1DParams p_floor;
    p_floor.min_step = 1e-10;
    p_floor.max_step = 1e-10;
    p_floor.max_nodes_per_branch = 3;
    EXPECT_TRUE(ValidateParams(p_floor));
    const CausticTraceResult res_floor = TraceFamily1D(f.normals, slots1, 1, n, sun20, m, nullptr, p_floor);
    EXPECT_FALSE(res_floor.stop_requested);
    ASSERT_EQ(res_floor.curves.size(), 1u);
    EXPECT_EQ(res_floor.curves[0].nodes.size(), 3u);
    EXPECT_TRUE(res_floor.curves[0].coverage.budget_truncated);

    // Non-periodic large-magnitude domain where t_curr + 1e-10 == t_curr in float64 must terminate
    // cleanly with budget_truncated = true rather than spinning forever.
    PoseManifold m_large = m;
    m_large.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeRad(2097152.0, 2097152.01, false);
    const CausticTraceResult res_large = TraceFamily1D(f.normals, slots1, 1, n, sun20, m_large, nullptr, p_floor);
    EXPECT_FALSE(res_large.stop_requested);
    ASSERT_EQ(res_large.curves.size(), 1u);
    EXPECT_TRUE(res_large.curves[0].coverage.budget_truncated);
    EXPECT_TRUE(res_large.coverage.budget_truncated);
    EXPECT_FALSE(res_large.curves[0].coverage.closed);
  }

  // 9ag. Seed deduplication in a compact 2D domain must not merge distinct parallel caustic
  //      branches separated by < 1e-3 rad: C16 Column 3-5, sun alt 20 deg, az [25.77, 25.83] deg,
  //      roll [120.02, 120.05] deg must recover BOTH branches reaching both roll bounds.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(25.77, 25.83, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(120.02, 120.05, false);

    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m);
    ASSERT_GE(res.curves.size(), 2u) << "Compact-domain dedup merged two distinct parallel caustic branches";
    int branches_spanning_roll = 0;
    for (const PoseCurve& c : res.curves) {
      double min_roll = 1e9;
      double max_roll = -1e9;
      for (const PoseCurveNode& nd : c.nodes) {
        const double rd = nd.param[PoseManifold::kAxisRoll] * kRadToDeg;
        min_roll = std::min(min_roll, rd);
        max_roll = std::max(max_roll, rd);
      }
      if (min_roll <= 120.021 && max_roll >= 120.049) {
        branches_spanning_roll++;
      }
    }
    EXPECT_GE(branches_spanning_roll, 2) << "Both parallel branches must reach both roll bounds [120.02, 120.05] deg";

    // Setting dedup_tol = 0 must also preserve both branches without any hidden distance shortcut.
    CausticContinuationParams p_nodedup;
    p_nodedup.dedup_tol = 0.0;
    const CausticTraceResult res_nodedup = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m, nullptr, p_nodedup);
    EXPECT_GE(res_nodedup.curves.size(), 2u);
  }

  // 9ah. Compact mirror branch around az [25.713648, 25.913648] deg, roll [119.9, 120.1] deg
  //      (C16 Column 3-5, sun alt 20 deg): the constant-image mirror branch must be segmented
  //      entirely as kPointImage and emit zero spurious kCusp events.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold m;
    m.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(25.713648, 25.913648, false);
    m.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
    m.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(119.9, 120.1, false);

    const CausticTraceResult res = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m);
    ASSERT_FALSE(res.curves.empty());
    bool found_mirror_point_image = false;
    for (const PoseCurve& c : res.curves) {
      double max_sky_spread = 0.0;
      for (size_t i = 1; i < c.nodes.size(); i++) {
        max_sky_spread = std::max(max_sky_spread, so3::AngleBetween(c.nodes[0].sky, c.nodes[i].sky));
      }
      if (max_sky_spread < 1e-6) {
        for (const CurveEvent& ev : c.events) {
          EXPECT_NE(ev.kind, CurveEventKind::kCusp)
              << "Constant-image mirror branch emitted spurious kCusp at s=" << ev.arclength;
        }
        EXPECT_FALSE(c.segments.empty());
        for (const CurveSegment& seg : c.segments) {
          EXPECT_EQ(seg.kind, CurveSegmentKind::kPointImage)
              << "Constant-image mirror branch must be segmented entirely as kPointImage";
        }
        found_mirror_point_image = true;
      }
    }
    EXPECT_TRUE(found_mirror_point_image);

    // Mirror segmentation must remain kPointImage (and cusp-free) even at loose residual_tol=1e-6.
    CausticContinuationParams p_loose;
    p_loose.residual_tol = 1e-6;
    const CausticTraceResult res_loose = TraceCausticLocus(f.normals, slots35, 2, n, sun20, m, nullptr, p_loose);
    ASSERT_FALSE(res_loose.curves.empty());
    bool found_loose_mirror = false;
    for (const PoseCurve& c : res_loose.curves) {
      double max_sky_spread = 0.0;
      for (size_t i = 1; i < c.nodes.size(); i++) {
        max_sky_spread = std::max(max_sky_spread, so3::AngleBetween(c.nodes[0].sky, c.nodes[i].sky));
      }
      if (max_sky_spread < 1e-6) {
        for (const CurveEvent& ev : c.events) {
          EXPECT_NE(ev.kind, CurveEventKind::kCusp);
        }
        EXPECT_FALSE(c.segments.empty());
        for (const CurveSegment& seg : c.segments) {
          EXPECT_EQ(seg.kind, CurveSegmentKind::kPointImage)
              << "Loose residual_tol=1e-6 flipped constant-image mirror branch to kArc";
        }
        found_loose_mirror = true;
      }
    }
    EXPECT_TRUE(found_loose_mirror);

    // Shrunken windows around the transverse crossing (+-0.02 deg and +-0.01 deg):
    // mirror arms must cover both sides, whether separate or Hessian-paired, and stay
    // kPointImage (and cusp-free) at both default
    // residual_tol=1e-12 and loose residual_tol=1e-6.
    for (double hw_deg : { 0.02, 0.01 }) {
      PoseManifold m_shrunk;
      m_shrunk.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(25.813648 - hw_deg, 25.813648 + hw_deg, false);
      m_shrunk.axes[PoseManifold::kAxisZenith] = PoseAxis::PinnedDeg(90.0);
      m_shrunk.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeDeg(120.0 - hw_deg, 120.0 + hw_deg, false);
      for (double rtol : { 1e-12, 1e-6 }) {
        CausticContinuationParams p_shrunk;
        p_shrunk.residual_tol = rtol;
        const CausticTraceResult res_shrunk =
            TraceCausticLocus(f.normals, slots35, 2, n, sun20, m_shrunk, nullptr, p_shrunk);
        int mirror_branch_count = 0;
        double mirror_min_roll = 180, mirror_max_roll = -180;
        for (const PoseCurve& c : res_shrunk.curves) {
          double max_sky_spread = 0.0;
          for (size_t i = 1; i < c.nodes.size(); i++) {
            max_sky_spread = std::max(max_sky_spread, so3::AngleBetween(c.nodes[0].sky, c.nodes[i].sky));
          }
          if (max_sky_spread < 1e-6) {
            mirror_branch_count++;
            for (const auto& node : c.nodes) {
              mirror_min_roll = std::min(mirror_min_roll, node.param[2] * kRadToDeg);
              mirror_max_roll = std::max(mirror_max_roll, node.param[2] * kRadToDeg);
            }
            for (const CurveEvent& ev : c.events) {
              EXPECT_NE(ev.kind, CurveEventKind::kCusp) << "hw=" << hw_deg << " rtol=" << rtol;
            }
            EXPECT_FALSE(c.segments.empty()) << "hw=" << hw_deg << " rtol=" << rtol;
            for (const CurveSegment& seg : c.segments) {
              EXPECT_EQ(seg.kind, CurveSegmentKind::kPointImage)
                  << "Shrunken mirror branch flipped to kArc at hw=" << hw_deg << " rtol=" << rtol;
            }
          }
        }
        EXPECT_GE(mirror_branch_count, 1) << "hw=" << hw_deg << " rtol=" << rtol;
        EXPECT_LT(mirror_min_roll, 120.0 - 0.5 * hw_deg);
        EXPECT_GT(mirror_max_roll, 120.0 + 0.5 * hw_deg);
      }
    }

    // Near-degenerate moving arc TiltedSpin(89.99) must stay kArc even at loose residual_tol=1e-6.
    const CausticTraceResult res_8999_loose =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::TiltedSpin(89.99), nullptr, p_loose);
    EXPECT_EQ(res_8999_loose.generic_rank, 2);
    ASSERT_FALSE(res_8999_loose.curves.empty());
    int arc_seg_count = 0;
    for (const PoseCurve& c : res_8999_loose.curves) {
      for (const CurveSegment& seg : c.segments) {
        EXPECT_EQ(seg.kind, CurveSegmentKind::kArc);
        if (seg.kind == CurveSegmentKind::kArc && seg.end_idx > seg.start_idx) {
          arc_seg_count++;
        }
      }
    }
    EXPECT_GT(arc_seg_count, 0);
  }

  // 9ai. Low-gradient seed rejection must be declared honestly in coverage (unresolved_singularities
  //      and failed_seeds > 0) rather than silently returning an empty result with zero failures.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    PoseManifold tight = PoseManifold::Lowitz(0.0);
    tight.axes[PoseManifold::kAxisAzimuth] = PoseAxis::FreeDeg(197.81628321 - 0.00020, 197.81628321 + 0.00020, false);
    tight.axes[PoseManifold::kAxisZenith] = PoseAxis::FreeDeg(13.831146705 - 0.00020, 13.831146705 + 0.00020, false);

    CausticContinuationParams p_high_grad;
    p_high_grad.residual_tol = 1e-7;
    p_high_grad.grad_tol = 1.0;
    const CausticTraceResult res_empty =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, tight, nullptr, p_high_grad);
    EXPECT_EQ(res_empty.generic_rank, 2);
    EXPECT_TRUE(res_empty.curves.empty());
    EXPECT_GT(res_empty.coverage.unresolved_singularities, 0);
    EXPECT_GT(res_empty.coverage.failed_seeds, 0);
  }

  // 9aj. Newton iteration budget exhaustion without gradient evidence must set budget_truncated
  //      and must NOT fabricate a geometric kLocusSingularity event.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    CausticContinuationParams p_budget;
    p_budget.min_step = 0.02;
    p_budget.initial_step = 0.02;
    p_budget.max_step = 0.02;
    p_budget.max_newton_iters = 1;
    const CausticTraceResult res_budget =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Column(), nullptr, p_budget);
    ASSERT_FALSE(res_budget.curves.empty());
    EXPECT_TRUE(res_budget.coverage.budget_truncated);
    bool found_truncated_without_singularity = false;
    for (const PoseCurve& c : res_budget.curves) {
      if (c.coverage.budget_truncated && c.nodes.size() == 1) {
        found_truncated_without_singularity = true;
      }
      for (const CurveEvent& ev : c.events) {
        EXPECT_NE(ev.kind, CurveEventKind::kLocusSingularity)
            << "Newton budget exhaustion emitted spurious kLocusSingularity at s=" << ev.arclength;
      }
    }
    EXPECT_TRUE(found_truncated_without_singularity);
  }

  // 9ak. max_steps_per_branch == INT_MAX must saturate max_nodes_per_branch without signed overflow
  //      and return the same pole curve as INT_MAX - 1 on TiltedSpin(0).
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    CausticContinuationParams p_max_minus_1;
    p_max_minus_1.max_steps_per_branch = std::numeric_limits<int>::max() - 1;
    CausticContinuationParams p_max;
    p_max.max_steps_per_branch = std::numeric_limits<int>::max();
    const CausticTraceResult res_m1 =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::TiltedSpin(0.0), nullptr, p_max_minus_1);
    const CausticTraceResult res_max =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::TiltedSpin(0.0), nullptr, p_max);
    ASSERT_FALSE(res_m1.curves.empty());
    ASSERT_EQ(res_max.curves.size(), res_m1.curves.size());
    for (size_t i = 0; i < res_m1.curves.size(); i++) {
      EXPECT_EQ(res_max.curves[i].nodes.size(), res_m1.curves[i].nodes.size());
      EXPECT_EQ(res_max.curves[i].coverage.closed, res_m1.curves[i].coverage.closed);
    }
  }

  // 9al. Pre-cancelled 1D/2D traces must return before allocating pre-scan arrays, and
  //      ValidateParams must reject seed_grid_n whose (n + 1)^2 overflows int indexing.
  {
    int slots35[2];
    const int faces35[2] = { 3, 5 };
    f.Resolve(faces35, 2, slots35);
    double sun20[3];
    AltAzDegToSky(20.0, 0.0, sun20);
    CausticContinuationParams p_large_grid;
    p_large_grid.seed_grid_n = 1024;
    StopToken token;
    token.RequestCancel();
    DiscoveryStop stop;
    stop.token = &token;
    const CausticTraceResult res_stopped =
        TraceCausticLocus(f.normals, slots35, 2, n, sun20, PoseManifold::Column(), nullptr, p_large_grid, &stop);
    EXPECT_TRUE(res_stopped.stop_requested);
    EXPECT_TRUE(res_stopped.coverage.budget_truncated);
    EXPECT_TRUE(res_stopped.curves.empty());

    Family1DParams p_large_1d;
    p_large_1d.scan_samples = 4194304;
    const CausticTraceResult res_1d_stopped =
        TraceFamily1D(f.normals, slots35, 2, n, sun20, PoseManifold::Plate(), nullptr, p_large_1d, &stop);
    EXPECT_TRUE(res_1d_stopped.stop_requested);
    EXPECT_TRUE(res_1d_stopped.coverage.budget_truncated);
    EXPECT_TRUE(res_1d_stopped.curves.empty());

    CausticContinuationParams p_overflow;
    p_overflow.seed_grid_n = 46341;
    EXPECT_FALSE(ValidateParams(p_overflow));
    p_overflow.seed_grid_n = 46340;
    EXPECT_FALSE(ValidateParams(p_overflow));
    p_overflow.seed_grid_n = 46339;
    EXPECT_TRUE(ValidateParams(p_overflow));
  }
}

TEST(CausticContinuation, HeapRefinementBalancesPeaksAndIgnoresInvisibleTails) {
  auto node = [](double t) {
    PoseCurveNode n;
    n.param[0] = n.arclength = t;
    return n;
  };
  PoseCurve coarse;
  coarse.nodes = { node(0), node(0.5), node(1) };
  coarse.segments = { { 0, 2, CurveSegmentKind::kArc, true } };
  CurveRefinementCallbacks cb;
  cb.midpoint = [&](const PoseCurveNode& a, const PoseCurveNode& b) { return node(0.5 * (a.arclength + b.arclength)); };
  cb.quantities = [](const PoseCurveNode& n) -> std::array<double, 4> {
    const double t = n.param[0];
    return { 0.01 + (t < 0.5 ? 1.0 : 0.2) * std::max(0.0, 1 - std::fabs(t - (t < 0.5 ? 0.25 : 0.75)) / 0.25),
             0.1 + std::sqrt(std::max(0.0, t - 0.6)), 0 };
  };
  auto curve = coarse;
  CurveRefinementParams params;
  params.node_budget = 2;
  EXPECT_EQ(RefinePoseCurve(&curve, cb, params), 2);
  EXPECT_EQ(curve.nodes.size(), 5u);
  EXPECT_EQ(curve.nodes[1].param[0], 0.25);
  EXPECT_EQ(curve.nodes[3].param[0], 0.75);  // the secondary peak beats another split at the first peak
  curve = coarse;
  params.node_budget = 160;
  EXPECT_LT(RefinePoseCurve(&curve, cb, params), 160);
  for (size_t i = 1; i < curve.nodes.size(); ++i) {
    const auto a = cb.quantities(curve.nodes[i - 1]), b = cb.quantities(curve.nodes[i]);
    const auto m = cb.quantities(*cb.midpoint(curve.nodes[i - 1], curve.nodes[i]));
    for (int k = 0; k < 2; ++k) {
      EXPECT_LE(std::fabs(std::log10(m[k]) - 0.5 * (std::log10(a[k]) + std::log10(b[k]))), 0.0251);
    }
  }
  curve.nodes = { node(0), node(1), node(2) };
  curve.segments = { { 0, 1, CurveSegmentKind::kPointImage, true }, { 1, 2, CurveSegmentKind::kArc, false } };
  cb.quantities = [](const PoseCurveNode& n) -> std::array<double, 4> {
    return { n.param[0] < 0.5 ? 1 : 3e-7 * (1 + 0.9 * std::sin(123 * n.param[0])), 1e-200, 0 };
  };
  EXPECT_EQ(RefinePoseCurve(&curve, cb), 0);
  EXPECT_EQ(curve.nodes.size(), 3u);
  EXPECT_EQ(curve.segments[1].start_idx, 1);
  EXPECT_FALSE(curve.segments[1].corridor_open);
  curve = coarse;
  for (double s : { 0.3, 0.30000001, 0.6 }) {
    CurveEvent e;
    e.kind = CurveEventKind::kCusp;
    e.arclength = s;
    curve.events.push_back(e);
  }
  cb.event_node = [&](const CurveEvent& e) { return node(e.arclength); };
  cb.distance = [](const PoseCurveNode& a, const PoseCurveNode& b) { return 2 * (b.param[0] - a.param[0]); };
  const auto event_curve = curve;
  params.node_budget = 0;
  EXPECT_EQ(RefinePoseCurve(&curve, cb, params), 0);
  EXPECT_EQ(curve.nodes.size(), 5u);  // duplicate event skipped, independent of the adaptive budget
  EXPECT_EQ(curve.segments[0].end_idx, 4);
  EXPECT_DOUBLE_EQ(curve.nodes[1].arclength, 0.6);
  EXPECT_DOUBLE_EQ(curve.events[2].arclength, 1.2);
  curve = event_curve;
  params.max_nodes = 6;
  params.node_budget = 160;
  EXPECT_EQ(RefinePoseCurve(&curve, cb, params), 1);  // events take two slots before adaptive allocation
  EXPECT_EQ(curve.nodes.size(), 6u);
  EXPECT_DOUBLE_EQ(curve.nodes[1].arclength, 0.6);
  EXPECT_DOUBLE_EQ(curve.events[2].arclength, 1.2);
  curve = event_curve;
  params.max_nodes = 4;
  EXPECT_EQ(RefinePoseCurve(&curve, cb, params), 0);
  EXPECT_EQ(curve.nodes.size(), 4u);
  EXPECT_DOUBLE_EQ(curve.nodes[1].param[0], 0.3);  // one remaining slot goes to a resolved event
  curve = event_curve;
  params.max_nodes = curve.nodes.size();
  EXPECT_EQ(RefinePoseCurve(&curve, cb, params), 0);
  EXPECT_EQ(curve.nodes.size(), 3u);
  EXPECT_EQ(curve.segments[0].end_idx, 2);
}

TEST(CausticContinuation, RefinedArcEventsAndChordErrors) {
  const PrismFixture f(2);
  double sun[3];
  AltAzDegToSky(20, 0, sun);
  const auto check = [&](const std::vector<int>& faces) {
    SCOPED_TRACE(::testing::PrintToString(faces));
    const bool family = faces == std::vector<int>({ 3, 1, 5, 7 });
    const auto manifold = family ? PoseManifold::Parry() : PoseManifold::Column();
    PathIntrinsic path(FiberPrism(2), faces, 1.31);
    const auto& field = path.field();
    AxisDistribution law;
    law.azimuth_dist = { DistributionType::kGaussian, 45.0f, 1.0f };
    const AxisPoseDensity density(law);
    CausticContinuationParams p;
    if (faces.size() == 3 || faces.size() == 5) {
      p.max_steps_per_branch = 130;  // collapsed curves fit, but less than 64 spare slots remain
    }
    if (faces.size() == 2) {
      p.initial_step = 0.2;
      p.max_step = 0.5;
      p.max_turning_angle = 1;
    }
    Family1DParams p1;
    p1.max_nodes_per_branch = 200;  // enough for the result, but not a full 160-node reservation
    auto trace = [&](bool refine) {
      p.refine_chords = p1.refine_chords = refine;
      return family ? TraceFamily1D(f.normals, field.slots(), field.SlotCount(), 1.31, sun, manifold, &path.corridor(),
                                    p1, nullptr, &density) :
                      TraceCausticLocus(f.normals, field.slots(), field.SlotCount(), 1.31, sun, manifold,
                                        &path.corridor(), p, nullptr, &density);
    };
    const auto coarse = trace(false);
    const auto started = std::chrono::steady_clock::now();
    const auto fine = trace(true);
    if (faces.size() == 5) {
      RecordProperty("collapsed_five_trace_seconds",
                     std::to_string(std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count()));
    }
    std::string key = family ? "parry_" : "column_";
    for (int face : faces) {
      key += std::to_string(face);
    }
    ASSERT_FALSE(fine.curves.empty());
    ASSERT_EQ(coarse.curves.size(), fine.curves.size());
    if (family) {
      EXPECT_FALSE(fine.coverage.budget_truncated);
      RecordProperty("family_200_node_count", static_cast<int>(fine.curves.front().nodes.size()));
    }
    for (const auto& c : fine.curves) {
      const size_t cap =
          family ? static_cast<size_t>(p1.max_nodes_per_branch) :
                   (c.kind == PoseCurveKind::kCaustic2D ? 2 : 1) * static_cast<size_t>(p.max_steps_per_branch) + 1;
      EXPECT_LE(c.nodes.size(), cap);
    }
    for (size_t i = 0; i < fine.curves.size(); ++i) {
      const auto& a = coarse.curves[i];
      const auto& b = fine.curves[i];
      if (a.segments.size() != b.segments.size()) {
        ADD_FAILURE() << "Segment count changed";
        continue;
      }
      EXPECT_EQ(a.events.size(), b.events.size());
      for (size_t j = 0; j < a.segments.size(); ++j) {
        if (a.segments[j].kind == CurveSegmentKind::kPointImage) {
          const int n = a.segments[j].end_idx - a.segments[j].start_idx;
          EXPECT_EQ(n, b.segments[j].end_idx - b.segments[j].start_idx);
          for (int k = 0; k <= n; ++k) {
            EXPECT_DOUBLE_EQ(
                so3::Distance(a.nodes[a.segments[j].start_idx + k].pose, b.nodes[b.segments[j].start_idx + k].pose), 0);
          }
        }
      }
    }
    double errors[2]{};
    for (int pass = 0; pass < 2; ++pass) {
      for (const auto& c : (pass ? fine : coarse).curves) {
        std::array<double, 4> peak{};
        auto values = [&](const PoseCurveNode& n) -> std::array<double, 4> {
          std::array<double, 9> pose;
          std::copy_n(n.pose, 9, pose.begin());
          const double rho = density.Evaluate(pose).value;
          if (c.kind == PoseCurveKind::kCollapsed2D) {
            return { n.fiber.average, n.fiber.area_average, n.fiber.effective_transmission, rho };
          }
          auto result = caustic_detail::OpticalRefinementQuantities(n, f.normals, field.slots(), field.SlotCount(),
                                                                    1.31, sun, &path.corridor());
          if (c.kind == PoseCurveKind::kCaustic2D) {
            PoseCurve sample;
            sample.kind = c.kind;
            sample.nodes.push_back(n);
            result[2] = EvaluateCurveProfile(sample, path, FiberDensity(), manifold, sun)
                            .nodes.front()
                            .geometry.fold_concentration;
          }
          result[3] = rho;
          return result;
        };
        for (const auto& n : c.nodes) {
          const auto v = values(n);
          for (int k = 0; k < 4; ++k) {
            peak[k] = std::max(peak[k], v[k]);
          }
        }
        for (size_t i = 1; i < c.nodes.size(); ++i) {
          const auto& a = c.nodes[i - 1];
          const auto& b = c.nodes[i];
          EXPECT_GT(b.arclength, a.arclength);
          if (c.kind == PoseCurveKind::kCaustic2D) {
            double j = 0, j_reg = 0, snell = 0;
            EXPECT_TRUE(IndependentSignedJacobian2D(f.normals, field.slots(), field.SlotCount(), 1.31, sun, manifold,
                                                    b.param, &j, nullptr, nullptr, nullptr, &j_reg, &snell));
            EXPECT_GE(
                caustic_detail::DeltaAxis(b.param[0], a.param[0], manifold.axes[0]) * (a.tangent[0] + b.tangent[0]) +
                    caustic_detail::DeltaAxis(b.param[2], a.param[2], manifold.axes[2]) * (a.tangent[2] + b.tangent[2]),
                -1e-9);
            EXPECT_LE(std::fabs(j_reg), 1e-12);
            if (snell >= 1e-2) {
              EXPECT_LE(std::fabs(j), 1e-11);
            }
          }
          const auto seg = std::find_if(c.segments.begin(), c.segments.end(), [&](const CurveSegment& s) {
            return s.start_idx < static_cast<int>(i) && s.end_idx >= static_cast<int>(i);
          });
          if (seg == c.segments.end()) {
            ADD_FAILURE() << "Unowned curve edge";
            continue;
          }
          if (seg->kind == CurveSegmentKind::kPointImage || b.arclength - a.arclength <= 1e-4) {
            continue;
          }
          PoseCurveNode mid = a;
          for (int k = 0; k < 3; ++k) {
            mid.param[k] += 0.5 * caustic_detail::DeltaAxis(b.param[k], a.param[k], manifold.axes[k]);
          }
          if (c.kind == PoseCurveKind::kCaustic2D) {
            const caustic_detail::Context2D ctx{ f.normals, field.slots(), field.SlotCount(), 1.31, sun, manifold, 0, 2,
                                                 p };
            const double q[2] = { mid.param[0], mid.param[2] };
            const auto projected = caustic_detail::ProjectOntoCaustic(ctx, q, b.arclength - a.arclength);
            if (projected.outcome != caustic_detail::ProjectOutcome::kConverged) {
              continue;
            }
            so3::Copy3(projected.eval.param, mid.param);
            so3::Copy3(projected.eval.sky, mid.sky);
            mid.sigma1 = projected.eval.sigma1;
          } else if (c.kind == PoseCurveKind::kFamily1D) {
            const auto e = caustic_detail::Evaluate1DAtPose(f.normals, field.slots(), field.SlotCount(), 1.31, sun,
                                                            mid.param, 0, nullptr, false);
            mid.sigma1 = e.sky_speed;
            so3::Copy3(e.sky, mid.sky);
          }
          EulerPose(mid.param[0], mid.param[1], mid.param[2], mid.pose);
          WorldToBody(mid.pose, sun, mid.u);
          if (c.kind == PoseCurveKind::kCollapsed2D) {
            mid.fiber.base_coordinate +=
                0.5 * caustic_detail::DeltaAxis(b.fiber.base_coordinate, a.fiber.base_coordinate, manifold.axes[0]);
            double directions[3 * (kMaxFaceCount + 1)]{}, factors[kMaxFaceCount]{};
            PathOutputs optics{};
            optics.segment_directions = directions;
            optics.interface_transmittances = factors;
            const double incident[3] = { -sun[0], -sun[1], -sun[2] };
            if (!EvaluatePath(f.normals, field.slots(), field.SlotCount(), 1.31, incident, mid.pose, &optics)) {
              continue;
            }
            for (int k = 0; k < 3; ++k) {
              mid.sky[k] = -optics.outgoing_direction[k];
            }
            mid.fiber = EvaluateCollapsedFiber(path, FiberDensity(), manifold, sun, mid, {}, nullptr, false).summary;
          }
          const auto va = values(a), vb = values(b), vm = values(mid);
          for (int k = 0; k < 4; ++k) {
            const double floor = std::max(1e-12, peak[k] * 1e-6);
            if (std::isfinite(va[k]) && std::isfinite(vb[k]) && std::isfinite(vm[k])) {
              errors[pass] =
                  std::max(errors[pass],
                           std::fabs(std::log10(std::max(vm[k], floor)) -
                                     0.5 * (std::log10(std::max(va[k], floor)) + std::log10(std::max(vb[k], floor)))));
            }
          }
        }
        for (const auto& e : c.events) {
          EXPECT_GE(e.arclength, c.nodes.front().arclength);
          EXPECT_LE(e.arclength, c.nodes.back().arclength);
          const bool arc_event = std::any_of(c.segments.begin(), c.segments.end(), [&](const CurveSegment& s) {
            return s.kind == CurveSegmentKind::kArc && e.arclength > c.nodes[s.start_idx].arclength &&
                   e.arclength < c.nodes[s.end_idx].arclength;
          });
          if (arc_event && (e.kind == CurveEventKind::kTirOnset || e.kind == CurveEventKind::kCusp ||
                            e.kind == CurveEventKind::kStationaryPoint)) {
            EXPECT_TRUE(std::any_of(c.nodes.begin(), c.nodes.end(),
                                    [&](const PoseCurveNode& n) { return so3::Distance(n.pose, e.pose) < 1e-5; }))
                << "event=" << static_cast<int>(e.kind) << " s=" << e.arclength
                << " budget=" << c.coverage.budget_truncated;
          }
        }
      }
    }
    RecordProperty("errors_" + key, std::to_string(errors[0]) + "/" + std::to_string(errors[1]));
    EXPECT_LE(errors[1], std::max(0.03, 0.8 * errors[0]));
  };
  for (const std::vector<int>& faces :
       { std::vector<int>{ 3, 1, 5, 7 }, { 3, 5 }, { 3, 1, 6 }, { 1, 3, 2, 5, 1 }, { 3, 5, 1, 7 } }) {
    check(faces);
  }
}

}  // namespace
}  // namespace lumice::analytic
