#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

#include "analytic/corridor_boundary.hpp"
#include "analytic/discovery.hpp"
#include "analytic/entry_measure.hpp"

namespace lumice::analytic {
namespace {

std::string Precise(double value) {
  std::ostringstream out;
  out << std::setprecision(17) << value;
  return out.str();
}

constexpr double kN = 1.31;
constexpr double kRad = math::kDegreeToRadD;

struct Fixture {
  FaceNormalTable normals;
  FacePolygonTable polygons;
  int slots[4]{};
  double sun[3]{};
  explicit Fixture(double height = 1, double altitude = 20) {
    LUMICE_ANALYTIC_Crystal crystal{};
    crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PRISM;
    crystal.height = height;
    for (double& d : crystal.face_distance) {
      d = 1;
    }
    EXPECT_EQ(BuildFaceNormals(crystal, &normals, &polygons), Status::kOk);
    const int faces[] = { 3, 5, 1, 7 };
    EXPECT_EQ(ResolveFaceSequence(normals, faces, 4, slots), Status::kOk);
    AltAzDegToSky(altitude, 0, sun);
  }
  BoundaryTrace Trace(const PoseManifold& manifold = PoseManifold::Column(), BoundaryOptions options = {}) const {
    return TraceCorridorBoundaries(normals, polygons, slots, 4, kN, sun, manifold, options);
  }
};

// Independent Snell/vector reflection construction, no chain/domain/TIR helper.
// Returns LI-sign discriminants and the internal-face physical incidence gates.
struct Physical {
  double disc[2]{};
  bool valid = false;
};
Physical Direct(const double u[3], const Fixture& f) {
  Physical out;
  const double* entry = f.normals.normal[f.slots[0]];
  const double cosine = so3::Dot3(u, entry);
  const double refracted_cosine = std::sqrt(1 - (1 - cosine * cosine) / (kN * kN));
  double dir[3];
  for (int i = 0; i < 3; ++i) {
    dir[i] = -u[i] / kN + (cosine / kN - refracted_cosine) * entry[i];
  }
  bool valid = cosine > 0;
  for (int k = 1; k <= 2; ++k) {
    const double* normal = f.normals.normal[f.slots[k]];
    const double c = so3::Dot3(dir, normal);
    valid &= c > 0;
    out.disc[k - 1] = kN * kN * (1 - c * c) - 1;
    for (int i = 0; i < 3; ++i) {
      dir[i] -= 2 * c * normal[i];
    }
  }
  const double exit_cos = so3::Dot3(dir, f.normals.normal[f.slots[3]]);
  out.valid = valid && exit_cos > 0 && 1 - kN * kN * (1 - exit_cos * exit_cos) > 0;
  return out;
}

// Independent special-case inverse used only to locate horizon anchors. All four
// v/t branches are tested physically; no trace output is fed into this oracle.
bool HorizonU(double offset, const Fixture& f, double u[3]) {
  double sky[3];
  AltAzDegToSky(0, 180 + offset, sky);
  double v[3];
  for (int i = 0; i < 3; ++i) {
    v[i] = sky[i] + f.sun[i];
  }
  const double norm = so3::Norm3(v);
  for (int sign : { -1, 1 }) {
    const double z = std::clamp(sign * v[2] / norm, -1.0, 1.0);
    for (int branch : { -1, 1 }) {
      const double t = branch * std::acos(z);
      const double az = std::atan2(sign * v[0] / std::sin(t), -sign * v[1] / std::sin(t));
      double pose[9];
      EulerPose(az, math::kPiD / 2, t - math::kPiD / 6, pose);
      WorldToBody(pose, f.sun, u);
      if (Direct(u, f).valid) {
        return true;
      }
    }
  }
  return false;
}

double HorizonCritical(const Fixture& f, int step, double lo, double hi) {
  double u[3];
  EXPECT_TRUE(HorizonU(lo, f, u));
  const double first = Direct(u, f).disc[step - 1];
  EXPECT_TRUE(HorizonU(hi, f, u));
  EXPECT_LT(first * Direct(u, f).disc[step - 1], 0);
  for (int i = 0; i < 48; ++i) {
    const double mid = .5 * (lo + hi);
    EXPECT_TRUE(HorizonU(mid, f, u));
    if (Direct(u, f).disc[step - 1] * first > 0) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return .5 * (lo + hi);
}

double Offset(const double sky[3]) {
  return std::atan2(-sky[1], -sky[0]) / kRad;
}

std::vector<double> HorizonCrossings(const BoundaryTrace& trace, int step) {
  std::vector<double> crossings;
  for (const auto& arc : trace.arcs) {
    if (arc.step != step) {
      continue;
    }
    for (size_t i = 1; i < arc.nodes.size(); ++i) {
      const auto& a = arc.nodes[i - 1].geometry;
      const auto& b = arc.nodes[i].geometry;
      if (a.sky[2] * b.sky[2] <= 0 && a.sky[2] != b.sky[2]) {
        const double t = a.sky[2] / (a.sky[2] - b.sky[2]);
        const double sky[] = { a.sky[0] + t * (b.sky[0] - a.sky[0]), a.sky[1] + t * (b.sky[1] - a.sky[1]), 0 };
        crossings.push_back(Offset(sky));
      }
    }
  }
  return crossings;
}

struct Baseline {
  Fixture fixture;
  BoundaryTrace trace;
  double trace_ms = 0;
  Baseline() {
    const auto start = std::chrono::steady_clock::now();
    trace = fixture.Trace();
    trace_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  }
};
const Baseline& Base() {
  static const Baseline baseline;
  return baseline;
}

TEST(CorridorBoundary, ColumnAnchorsIndependentProjectionAndPhysicalSides) {
  const auto& f = Base().fixture;
  const auto& trace = Base().trace;
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(trace.arcs.empty());
  EXPECT_FALSE(trace.coverage.globally_complete);
  Corridor corridor(f.normals, f.polygons, f.slots, 4);
  int walls = 0, tir[2]{}, sides = 0, seams = 0;
  double max_projection_error = 0, max_disc_error = 0, max_wall_error = 0;
  for (const auto& arc : trace.arcs) {
    if (arc.step >= 0) {
      EXPECT_EQ(arc.face, arc.step == 1 ? 5 : 1);
    }
    for (size_t i = 0; i < arc.nodes.size(); ++i) {
      const auto& n = arc.nodes[i];
      const auto& p = n.geometry;
      // F = 2(v.s)v-s with v's explicit coordinate expression, independent of
      // Euler matrix multiplication, Snell and production sky projection.
      const double t = p.param[2] + math::kPiD / 6;
      const double v[] = { std::sin(p.param[0]) * std::sin(t), -std::cos(p.param[0]) * std::sin(t), std::cos(t) };
      const double dot = so3::Dot3(v, f.sun);
      for (int k = 0; k < 3; ++k) {
        max_projection_error = std::max(max_projection_error, std::fabs(p.sky[k] - (2 * dot * v[k] - f.sun[k])));
      }
      EXPECT_TRUE(Direct(p.u, f).valid);
      if (arc.step < 0) {
        ++walls;
        max_wall_error = std::max(max_wall_error, std::fabs(n.residual));
      } else {
        ++tir[arc.step - 1];
        EXPECT_GT(n.corridor_margin, 0);
        max_disc_error = std::max(max_disc_error, std::fabs(Direct(p.u, f).disc[arc.step - 1]));
      }
      if (i > 0) {
        EXPECT_GT(p.arclength, arc.nodes[i - 1].geometry.arclength);
        for (int k = 0; k < 2; ++k) {
          seams += std::fabs(n.q[k] - arc.nodes[i - 1].q[k]) > math::kPiD;
        }
      }
      if (n.regular) {
        EXPECT_LT(n.side_values[0], 0);
        EXPECT_GT(n.side_values[1], 0);
      }
      if (!n.regular || i % 19 != 7) {
        continue;
      }
      double u_side[2][3], area[2]{};
      Physical physical[2];
      for (int sign = 0; sign < 2; ++sign) {
        const double delta = sign == 0 ? -1e-3 : 1e-3;  // rad; clear of numerical area gate
        double pose[9];
        EulerPose(p.param[0] + delta * n.positive_q[0], math::kPiD / 2, p.param[2] + delta * n.positive_q[1], pose);
        WorldToBody(pose, f.sun, u_side[sign]);
        physical[sign] = Direct(u_side[sign], f);
        const double incident[] = { -u_side[sign][0], -u_side[sign][1], -u_side[sign][2] };
        CorridorDiagnostics diagnostic;
        corridor.Evaluate(incident, kN, &diagnostic);
        area[sign] = diagnostic.raw_area;
      }
      if (!physical[0].valid || !physical[1].valid) {
        continue;  // this probe reaches an independent optical endpoint
      }
      if (arc.step < 0) {
        if (!(area[1] > 20 * corridor.Eps())) {
          continue;  // corner/near-endpoint, not a regular area-side witness
        }
        EXPECT_LT(area[0], 1e-12);
        EXPECT_GT(area[1], 20 * corridor.Eps());
      } else {
        EXPECT_LT(physical[0].disc[arc.step - 1], 0);
        EXPECT_GT(physical[1].disc[arc.step - 1], 0);
      }
      ++sides;
    }
  }
  EXPECT_GT(walls, 50);
  EXPECT_GT(tir[0], 50);
  EXPECT_GT(tir[1], 50);
  EXPECT_GT(sides, 10);
  EXPECT_GT(seams, 0);
  EXPECT_LT(max_projection_error, 2e-12);
  EXPECT_LT(max_disc_error, 1e-7);
  EXPECT_LT(max_wall_error, 1e-7);
  for (int step : { 1, 2 }) {
    const double expected = step == 1 ? HorizonCritical(f, step, -5.5, -4.5) : HorizonCritical(f, step, -7, -6);
    const auto crossings = HorizonCrossings(trace, step);
    if (crossings.empty()) {
      ADD_FAILURE() << "No horizon crossing for internal step " << step;
      continue;
    }
    double error = 360;
    for (double crossing : crossings) {
      error = std::min(error, std::fabs(crossing - expected));
    }
    EXPECT_LT(error, .005);  // <=0.5-degree pose chords, second-order sky interpolation
    RecordProperty(step == 1 ? "face5_horizon_deg" : "face1_horizon_deg", Precise(expected));
    RecordProperty(step == 1 ? "face5_horizon_error_deg" : "face1_horizon_error_deg", Precise(error));
  }
  const auto walls_at_horizon = HorizonCrossings(trace, -1);
  ASSERT_FALSE(walls_at_horizon.empty());
  double error = 360;
  for (double crossing : walls_at_horizon) {
    error = std::min(error, std::fabs(crossing + 12.35));
  }
  EXPECT_LT(error, .03);  // experimental location only, area-side tests carry correctness
  RecordProperty("trace_ms", Precise(Base().trace_ms));
  RecordProperty("wall_nodes", walls);
  RecordProperty("side_witnesses", sides);
  RecordProperty("max_projection_error", Precise(max_projection_error));
  RecordProperty("max_disc_error", Precise(max_disc_error));
  RecordProperty("max_wall_error", Precise(max_wall_error));
  RecordProperty("face5_nodes", tir[0]);
  RecordProperty("face1_nodes", tir[1]);
  RecordProperty("failed_projections", trace.coverage.failed_projections);
  RecordProperty("corridor_evaluations", trace.coverage.corridor_evaluations);
  RecordProperty("evaluations", trace.coverage.evaluations);
  RecordProperty("unresolved_cells", trace.coverage.unresolved_cells);
}

TEST(CorridorBoundary, ThinCrystalClipsCriticalHorizonButRetainsFiniteCorridor) {
  Fixture f(.3);
  const auto trace = f.Trace();
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(trace.arcs.empty());
  for (int step : { 1, 2 }) {
    for (double crossing : HorizonCrossings(trace, step)) {
      EXPECT_FALSE(crossing < -2 && crossing > -10);
    }
    double u[3];
    const double critical = step == 1 ? HorizonCritical(f, step, -5.5, -4.5) : HorizonCritical(f, step, -7, -6);
    if (!HorizonU(critical, f, u)) {
      ADD_FAILURE() << "Independent horizon inverse refused step " << step;
      continue;
    }
    Corridor corridor(f.normals, f.polygons, f.slots, 4);
    const double incident[] = { -u[0], -u[1], -u[2] };
    EXPECT_LT(corridor.OverlapMargin(incident, kN), 0);
  }
  double u[3];
  ASSERT_TRUE(HorizonU(-1, f, u));
  Corridor corridor(f.normals, f.polygons, f.slots, 4);
  const double incident[] = { -u[0], -u[1], -u[2] };
  EXPECT_EQ(corridor.Evaluate(incident, kN).status, EntryMeasureStatus::kOk);
  int clipped = 0;
  for (const auto& arc : trace.arcs) {
    for (auto end : arc.ends) {
      clipped += end == BoundaryEnd::kCorridor;
      if (end == BoundaryEnd::kClosed) {
        EXPECT_EQ(arc.ends[0], BoundaryEnd::kClosed);
        EXPECT_EQ(arc.ends[1], BoundaryEnd::kClosed);
        for (int k = 0; k < 9; ++k) {
          EXPECT_NEAR(arc.nodes.front().geometry.pose[k], arc.nodes.back().geometry.pose[k], 1e-8);
        }
      }
    }
  }
  EXPECT_GT(clipped, 0);
}

TEST(CorridorBoundary, HighSunRemovesBasalOnsetNotSideFace) {
  Fixture f(1, 35);
  const auto trace = f.Trace();
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  EXPECT_LT(std::cos(35 * kRad), std::sqrt(kN * kN - 1));
  int side_nodes = 0, basal_nodes = 0;
  for (const auto& arc : trace.arcs) {
    if (arc.step == 1) {
      side_nodes += static_cast<int>(arc.nodes.size());
    }
    if (arc.step == 2) {
      basal_nodes += static_cast<int>(arc.nodes.size());
    }
  }
  EXPECT_GT(side_nodes, 50);
  EXPECT_EQ(basal_nodes, 0);
}

TEST(CorridorBoundary, LowitzFreeAxesPeriodicTranslationAndDistinctPoseBranches) {
  Fixture f;
  auto manifold = PoseManifold::Lowitz(17);
  BoundaryOptions options;
  options.grid_n = 72;
  const auto original = f.Trace(manifold, options);
  ASSERT_EQ(original.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(original.arcs.empty());
  for (int axis : { 0, 1 }) {
    manifold.axes[axis].min_val += 2 * math::kPiD;
    manifold.axes[axis].max_val += 2 * math::kPiD;
  }
  const auto shifted = f.Trace(manifold, options);
  ASSERT_EQ(shifted.status, BoundaryStatus::kSampled);
  ASSERT_EQ(original.arcs.size(), shifted.arcs.size());
  int compared = 0;
  for (size_t a = 0; a < original.arcs.size(); ++a) {
    const auto& left = original.arcs[a];
    const auto& right = shifted.arcs[a];
    if (left.nodes.size() != right.nodes.size()) {
      ADD_FAILURE() << "Periodic translation changed the node count of branch " << a;
      continue;
    }
    EXPECT_EQ(left.step, right.step);
    for (size_t i = 0; i < left.nodes.size(); i += 23) {
      const auto& l = left.nodes[i];
      const auto& r = right.nodes[i];
      EXPECT_NEAR(l.geometry.param[2], 17 * kRad, 1e-15);
      for (int k = 0; k < 2; ++k) {
        EXPECT_NEAR(r.q[k] - l.q[k], 2 * math::kPiD, 2e-8);
      }
      for (int k = 0; k < 9; ++k) {
        EXPECT_NEAR(l.geometry.pose[k], r.geometry.pose[k], 2e-8);
      }
      // This inverse direction check is independent of the node's u computation.
      double world[3];
      BodyToWorld(l.geometry.pose, l.geometry.u, world);
      // Slab fold F=2(v.s)v-s also holds for Lowitz; it does not use the
      // production refract/reflect/project chain or the curve's tangent.
      const double axis[] = { std::sqrt(3.0) / 2, .5, 0 };
      double v[3];
      BodyToWorld(l.geometry.pose, axis, v);
      const double dot = so3::Dot3(v, f.sun);
      EXPECT_TRUE(Direct(l.geometry.u, f).valid);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(world[k], f.sun[k], 2e-12);
        EXPECT_NEAR(l.geometry.sky[k], r.geometry.sky[k], 2e-8);
        EXPECT_NEAR(l.geometry.sky[k], 2 * dot * v[k] - f.sun[k], 2e-12);
      }
      ++compared;
    }
  }
  EXPECT_GT(compared, 10);
  // In Column, azimuth-reflected poses with the same u must survive separately.
  const auto& baseline = Base().trace;
  int same_u_distinct_q = 0;
  for (const auto& left : baseline.arcs) {
    if (left.nodes.empty()) {
      continue;
    }
    const auto& l = left.nodes[left.nodes.size() / 2];
    for (const auto& right : baseline.arcs) {
      if (left.branch == right.branch || left.step != right.step) {
        continue;
      }
      for (const auto& r : right.nodes) {
        double du[3];
        for (int k = 0; k < 3; ++k) {
          du[k] = l.geometry.u[k] - r.geometry.u[k];
        }
        if (so3::Norm3(du) < .01 && std::fabs(l.q[0] - r.q[0]) > .1) {
          ++same_u_distinct_q;
          break;
        }
      }
    }
  }
  EXPECT_GT(same_u_distinct_q, 0);
}

TEST(CorridorBoundary, ZeroPlatformIsUnresolvedNotInventedWall) {
  FaceNormalTable table;
  FacePolygonTable polygons;
  table.slot_cnt = 2;
  table.present[0] = table.present[1] = true;
  table.normal[0][2] = 1;
  table.normal[1][2] = -1;
  polygons.min_edge_length = 1;
  polygons.corner_cnt[0] = polygons.corner_cnt[1] = 4;
  const double xy[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
  for (int i = 0; i < 4; ++i) {
    polygons.corner[0][i][0] = xy[i][0];
    polygons.corner[0][i][1] = xy[i][1];
    polygons.corner[0][i][2] = .5;
    polygons.corner[1][i][0] = xy[3 - i][0] + 1;
    polygons.corner[1][i][1] = xy[3 - i][1];
    polygons.corner[1][i][2] = -.5;
  }
  const int slots[] = { 0, 1 };
  const double sun[] = { 0, 0, 1 };
  auto manifold = PoseManifold::TiltedSpin(0);
  BoundaryOptions options;
  options.grid_n = 12;
  const auto result = TraceCorridorBoundaries(table, polygons, slots, 2, kN, sun, manifold, options);
  EXPECT_EQ(result.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(result.arcs.empty());
  EXPECT_GT(result.coverage.degenerate_cells, 0);
  EXPECT_FALSE(result.coverage.globally_complete);
}

TEST(CorridorBoundary, FiniteDomainEndsAndAreaGateRemainDistinct) {
  const auto& f = Base().fixture;
  const BoundaryNode* seed = nullptr;
  int exact_walls_rejected = 0, narrow_tir_retained = 0;
  Corridor corridor(f.normals, f.polygons, f.slots, 4);
  for (const auto& arc : Base().trace.arcs) {
    for (const auto& node : arc.nodes) {
      const auto& p = node.geometry;
      const double incident[] = { -p.u[0], -p.u[1], -p.u[2] };
      const auto measure = corridor.Evaluate(incident, kN);
      exact_walls_rejected += arc.step < 0 && measure.status == EntryMeasureStatus::kCorridorEmpty;
      narrow_tir_retained +=
          arc.step > 0 && node.corridor_margin > 0 && measure.status == EntryMeasureStatus::kCorridorEmpty;
      if (arc.step == 1 && node.corridor_margin > .02 && node.regular) {
        seed = &node;
      }
    }
  }
  EXPECT_GT(exact_walls_rejected, 50);
  EXPECT_GT(narrow_tir_retained, 0);
  ASSERT_NE(seed, nullptr);
  auto manifold = PoseManifold::Column();
  manifold.axes[0] = PoseAxis::FreeRad(seed->q[0] - .021, seed->q[0] + .029);
  manifold.axes[2] = PoseAxis::FreeRad(seed->q[1] - .024, seed->q[1] + .027);
  BoundaryOptions options;
  options.grid_n = 17;
  const auto patch = f.Trace(manifold, options);
  ASSERT_EQ(patch.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(patch.arcs.empty());
  int domain_ends = 0;
  for (const auto& arc : patch.arcs) {
    for (int end = 0; end < 2; ++end) {
      if (arc.ends[end] != BoundaryEnd::kDomain) {
        continue;
      }
      const auto& node = end == 0 ? arc.nodes.front() : arc.nodes.back();
      double distance = 1;
      for (int k = 0; k < 2; ++k) {
        const auto& axis = manifold.axes[k == 0 ? 0 : 2];
        distance = std::min({ distance, std::fabs(node.q[k] - axis.min_val), std::fabs(node.q[k] - axis.max_val) });
      }
      EXPECT_LT(distance, options.q_tolerance);
      ++domain_ends;
    }
  }
  EXPECT_GE(domain_ends, 2);
}

TEST(CorridorBoundary, StationarySkyImageDoesNotEraseGeometricWall) {
  Fixture f(.3, 20);
  const int faces[] = { 3, 6 };
  int slots[2];
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 2, slots), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 72;
  const auto trace =
      TraceCorridorBoundaries(f.normals, f.polygons, slots, 2, kN, f.sun, PoseManifold::Column(), options);
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(trace.arcs.empty());
  int checked = 0;
  for (const auto& arc : trace.arcs) {
    EXPECT_EQ(arc.kind, BoundaryKind::kCorridorWall);
    for (const auto& node : arc.nodes) {
      EXPECT_LT(node.geometry.sky_speed, 1e-12);
      EXPECT_LT(std::fabs(node.sky_jacobian), 1e-12);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(node.geometry.sky[k], f.sun[k], 1e-12);
      }
      ++checked;
    }
  }
  EXPECT_GT(checked, 20);
}

TEST(CorridorBoundary, ClosedTirLoopsSplitAtCorridorRatherThanMeshOrigin) {
  Fixture f(2, 70);
  const int faces[] = { 1, 3, 2 };
  int slots[3];
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 3, slots), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 72;
  const auto trace =
      TraceCorridorBoundaries(f.normals, f.polygons, slots, 3, kN, f.sun, PoseManifold::TiltedSpin(50), options);
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(trace.arcs.empty());
  int clipped = 0;
  std::ostringstream evidence;
  for (const auto& arc : trace.arcs) {
    evidence << " step=" << arc.step << " nodes=" << arc.nodes.size() << " ends=" << static_cast<int>(arc.ends[0])
             << ',' << static_cast<int>(arc.ends[1]);
    for (auto end : arc.ends) {
      clipped += arc.step == 1 && end == BoundaryEnd::kCorridor;
      if (end == BoundaryEnd::kClosed) {
        EXPECT_EQ(arc.ends[0], BoundaryEnd::kClosed);
        EXPECT_EQ(arc.ends[1], BoundaryEnd::kClosed);
        for (int k = 0; k < 9; ++k) {
          EXPECT_NEAR(arc.nodes.front().geometry.pose[k], arc.nodes.back().geometry.pose[k], 1e-8);
        }
      }
    }
  }
  EXPECT_GT(clipped, 0) << evidence.str();
}

TEST(CorridorBoundary, CooperativeCancellationBudgetAndInvalidDimensionAreExplicit) {
  Fixture f;
  BoundaryOptions options;
  options.max_evaluations = 7;
  auto result = f.Trace(PoseManifold::Column(), options);
  EXPECT_EQ(result.status, BoundaryStatus::kBudget);
  EXPECT_EQ(result.coverage.evaluations, 7);
  StopToken token;
  DiscoveryStop stop;
  stop.token = &token;
  options.max_evaluations = 1000000;
  options.stop = &stop;
  std::thread canceller([&] {
    while (token.TotalPolls() < 100) {
      std::this_thread::yield();
    }
    token.RequestCancel();
  });
  result = f.Trace(PoseManifold::Column(), options);
  canceller.join();
  EXPECT_EQ(result.status, BoundaryStatus::kCancelled);
  EXPECT_GE(token.TotalPolls(), 100);
  EXPECT_LT(result.coverage.evaluations, 1000000);
  options.stop = nullptr;
  stop.deadline = std::chrono::steady_clock::now();
  stop.token = nullptr;
  options.stop = &stop;
  EXPECT_EQ(f.Trace(PoseManifold::Column(), options).status, BoundaryStatus::kDeadline);
  options.stop = nullptr;
  EXPECT_EQ(f.Trace(PoseManifold::Plate(), options).status, BoundaryStatus::kInvalidInput);
  EXPECT_EQ(f.Trace(PoseManifold{}, options).status, BoundaryStatus::kInvalidInput);
}

}  // namespace
}  // namespace lumice::analytic
