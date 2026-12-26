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
#include "analytic/dp_field.hpp"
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

// Light-point construction on the radius-n sphere. This is independent of the
// propagation chain, its derivatives, and its Snell discriminant convention.
TEST(GrazingBoundary, ColumnEntryAndExitRespectAllReflections) {
  const Fixture f;
  const double k = std::sqrt(kN * kN - 1);
  bool entry = false, exit = false;
  for (const auto& word : std::vector<std::vector<int>>{ { 3, 5 }, { 3, 1, 5 }, { 3, 1, 5, 8, 2 } }) {
    const int count = static_cast<int>(word.size());
    int slots[5]{};
    EXPECT_EQ(ResolveFaceSequence(f.normals, word.data(), count, slots), Status::kOk);
    const auto trace = TraceGrazingBoundaries(f.normals, f.polygons, slots, count, kN, f.sun, PoseManifold::Column());
    EXPECT_EQ(trace.status, BoundaryStatus::kSampled);
    EXPECT_EQ(trace.coverage.corridor_evaluations, 0);
    EXPECT_FALSE(trace.arcs.empty()) << word.size();
    auto normal = [&](int step) { return f.normals.normal[slots[step]]; };
    for (const auto& arc : trace.arcs) {
      EXPECT_EQ(arc.face, word.at(arc.step));
      const bool at_entry = arc.kind == BoundaryKind::kEntryGrazing;
      const bool at_exit = arc.kind == BoundaryKind::kExitGrazing;
      EXPECT_EQ(at_entry, arc.step == 0);
      EXPECT_EQ(at_exit, arc.step == count - 1);
      entry |= at_entry;
      exit |= at_exit;
      EXPECT_TRUE(at_entry || at_exit);
      for (const auto& node : arc.nodes) {
        const auto& g = node.geometry;
        const double c = so3::Dot3(g.u, normal(0));
        EXPECT_GE(c, -3e-9);
        if (at_entry) {
          EXPECT_NEAR(c, 0, 3e-9);
        }
        double p[3];
        for (int i = 0; i < 3; ++i) {
          p[i] = g.u[i] + (std::sqrt(c * c + k * k) - c) * normal(0)[i];
        }
        for (int step = 1; step < count - 1; ++step) {
          const double q = so3::Dot3(p, normal(step));
          EXPECT_LE(q, 4e-9);
          for (int i = 0; i < 3; ++i) {
            p[i] -= 2 * q * normal(step)[i];
          }
        }
        const double q = so3::Dot3(p, normal(count - 1));
        EXPECT_LE(q, -k + 4e-9);
        if (at_exit) {
          EXPECT_NEAR(q, -k, 4e-9);
        }
        const double root = at_exit ? 0 : std::sqrt(std::max(0., q * q - k * k));
        double body[3];
        WorldToBody(g.pose, g.sky, body);
        EXPECT_NEAR(so3::Norm3(g.sky), 1, 1e-12);
        for (int i = 0; i < 3; ++i) {
          EXPECT_NEAR(body[i], p[i] - (q + root) * normal(count - 1)[i], 1e-7);
        }
      }
    }
  }
  EXPECT_TRUE(entry);
  EXPECT_TRUE(exit);
}

TEST(GrazingBoundary, ParallelSlabHasOneLimitAndNoArtificialHalo) {
  const Fixture f;
  const int faces[] = { 3, 6 };
  int slots[2]{};
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 2, slots), Status::kOk);
  const auto trace = TraceGrazingBoundaries(f.normals, f.polygons, slots, 2, kN, f.sun, PoseManifold::Column());
  ASSERT_FALSE(trace.arcs.empty());
  for (const auto& arc : trace.arcs) {
    EXPECT_EQ(arc.kind, BoundaryKind::kEntryGrazing);
    for (const auto& node : arc.nodes) {
      for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(node.geometry.sky[i], f.sun[i], 1e-12);
      }
    }
  }
}

TEST(GrazingBoundary, AlignedDomainEdgeBelongsToTransmittingSide) {
  const Fixture f;
  const int faces[] = { 1, 2 };
  int slots[2]{};
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 2, slots), Status::kOk);
  const double sun[] = { 0, 0, 1 };
  PoseManifold m;
  m.axes[2] = PoseAxis::PinnedRad(0);
  for (int domain = 0; domain < 3; ++domain) {
    m.axes[1] = PoseAxis::FreeDeg(domain == 1 ? 90 : 0, domain == 0 ? 90 : 180);
    const auto r = TraceGrazingBoundaries(f.normals, f.polygons, slots, 2, kN, sun, m);
    EXPECT_EQ(r.status, BoundaryStatus::kSampled);
    EXPECT_EQ(r.arcs.size(), domain == 1 ? 0u : 1u) << domain;
    for (const auto& arc : r.arcs) {
      EXPECT_EQ(arc.kind, BoundaryKind::kEntryGrazing);
      EXPECT_EQ(arc.ends[0], BoundaryEnd::kClosed);
      EXPECT_EQ(arc.ends[1], BoundaryEnd::kClosed);
      for (const auto& node : arc.nodes) {
        EXPECT_NEAR(node.geometry.param[1], math::kPiD / 2, 1e-8);
      }
    }
  }
}

TEST(GrazingBoundary, IdenticallyTangentIntermediateReflectionHasNoApproachingPath) {
  const Fixture f;
  const double sun[] = { 0, 1, 0 };
  PoseManifold m;
  m.axes[0] = PoseAxis::PinnedRad(math::kPiD);
  for (const auto& faces : std::vector<std::vector<int>>{ { 3, 5 }, { 3, 1, 5 }, { 3, 2, 5 } }) {
    int slots[3]{};
    EXPECT_EQ(ResolveFaceSequence(f.normals, faces.data(), static_cast<int>(faces.size()), slots), Status::kOk);
    const auto r = TraceGrazingBoundaries(f.normals, f.polygons, slots, static_cast<int>(faces.size()), kN, sun, m);
    EXPECT_EQ(r.status, BoundaryStatus::kSampled);
    EXPECT_EQ(r.arcs.empty(), faces.size() == 3);
  }
}

TEST(GrazingBoundary, TangentOnlyEntryCannotAdmitExitContours) {
  const Fixture f;
  for (int basal : { 1, 2 }) {
    const int faces[] = { basal, 3 };
    int slots[2]{};
    EXPECT_EQ(ResolveFaceSequence(f.normals, faces, 2, slots), Status::kOk);
    for (bool column : { false, true }) {
      PoseManifold m = column ? PoseManifold::Column() : PoseManifold{};
      if (!column) {
        m.axes[0] = PoseAxis::PinnedRad(math::kPiD);
      }
      const double sun[] = { 0, column ? 0.0 : 1.0, column ? 1.0 : 0.0 };
      const auto tangent = TraceGrazingBoundaries(f.normals, f.polygons, slots, 2, kN, sun, m);
      EXPECT_EQ(tangent.status, BoundaryStatus::kSampled);
      EXPECT_TRUE(tangent.arcs.empty()) << basal << ", column=" << column;
      // Tilt into the positive entry hemisphere for each basal normal.
      const int pinned_axis = column ? 1 : 0;
      m.axes[pinned_axis].value -= basal == 1 ? .01 : -.01;
      const auto feasible = TraceGrazingBoundaries(f.normals, f.polygons, slots, 2, kN, sun, m);
      EXPECT_EQ(feasible.status, BoundaryStatus::kSampled);
      EXPECT_FALSE(feasible.arcs.empty()) << basal << ", column=" << column;
      int exits = 0;
      for (const auto& arc : feasible.arcs) {
        if (arc.kind != BoundaryKind::kExitGrazing) {
          continue;  // Entry limits at isolated zenith endpoints remain meaningful.
        }
        ++exits;
        for (const auto& node : arc.nodes) {
          EXPECT_GT(so3::Dot3(node.geometry.u, f.normals.normal[slots[0]]), 0);
        }
      }
      EXPECT_GT(exits, 0);
    }
  }
}

BoundaryTrace CheckJointPyramidEntrySide(double offset, PoseManifold m = {}, bool below_resolution = false) {
  LUMICE_ANALYTIC_Crystal crystal{};
  crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PYRAMID;
  crystal.height = 1;
  for (double& distance : crystal.face_distance) {
    distance = 1;
  }
  crystal.upper_h = crystal.lower_h = .25;
  crystal.upper_wedge_deg = 28;
  const double critical_wedge = std::atan(1 / std::sqrt(kN * kN - 1)) / kRad;
  m.axes[2] = PoseAxis::PinnedRad(0);
  const double sun[] = { 0, 0, 1 };
  // At criticality mirror incidence is 5.908578e-7 at h=1e-3 and
  // 5.908581e-11 at h=1e-5: a strict one-sided path approaches the circle.
  // d(mirror)/dw = +1/radian at h=0. Offsets +/-0.01 degrees give
  // +/-1.745329e-4 there; only the negative offset closes the limit.
  crystal.lower_wedge_deg = critical_wedge + offset;
  FaceNormalTable normals;
  FacePolygonTable polygons;
  EXPECT_EQ(BuildFaceNormals(crystal, &normals, &polygons), Status::kOk);
  const int faces[] = { 1, 23, 6 };
  int slots[3]{};
  EXPECT_EQ(ResolveFaceSequence(normals, faces, 3, slots), Status::kOk);
  const auto trace = TraceGrazingBoundaries(normals, polygons, slots, 3, kN, sun, m);
  EXPECT_EQ(trace.status, BoundaryStatus::kSampled);
  const auto entries = std::count_if(trace.arcs.begin(), trace.arcs.end(),
                                     [](const BoundaryArc& arc) { return arc.kind == BoundaryKind::kEntryGrazing; });
  EXPECT_EQ(entries > 0, offset >= 0 && !below_resolution) << offset;
  if (offset < 0) {
    EXPECT_TRUE(trace.arcs.empty());
  }
  // The direct light-point formula uses only the physical planes, independent
  // of the tracer, its margin field and derivative implementation.
  for (long double h : { 1e-3L, 1e-4L, 1e-5L }) {
    const long double w = static_cast<long double>(crystal.lower_wedge_deg) * kRad;
    const long double n = kN;
    const long double mirror =
        (std::sqrt(n * n - 1 + std::sin(h) * std::sin(h)) * std::sin(w) - std::cos(h) * std::cos(w)) / n;
    if (offset >= 0 || offset <= -.01) {
      EXPECT_EQ(mirror > 0, offset >= 0) << offset << ", h=" << static_cast<double>(h);
    }
  }
  return trace;
}

TEST(GrazingBoundary, JointPyramidCriticalityHasAnApproachingEntrySide) {
  CheckJointPyramidEntrySide(0);
}

TEST(GrazingBoundary, JointPyramidClosingWedgeHasNoEntrySide) {
  CheckJointPyramidEntrySide(-.01);
}

TEST(GrazingBoundary, JointPyramidOpeningWedgeRetainsEntrySide) {
  CheckJointPyramidEntrySide(.01);
}

TEST(GrazingBoundary, JointPyramidEntrySurvivesNarrowZenithChart) {
  PoseManifold m;
  m.axes[1] = PoseAxis::FreeDeg(90 - .005, 90 + .005);
  // Mirror margin grows as 0.590858*h^2. A 1.091e-7 rad witness gives
  // only 7.04e-15, below Sign's 64*epsilon = 1.42e-14 double band.
  // Its resolvable radius is 1.55e-7 rad, well inside this open half-chart.
  const auto trace = CheckJointPyramidEntrySide(0, m);
  ASSERT_EQ(trace.arcs.size(), 1U);
  EXPECT_EQ(trace.arcs[0].ends[0], BoundaryEnd::kClosed);
  EXPECT_EQ(trace.arcs[0].ends[1], BoundaryEnd::kClosed);
  EXPECT_GT(trace.arcs[0].nodes.size(), 2000U);
}

TEST(GrazingBoundary, JointPyramidEntrySurvivesNarrowAzimuthChart) {
  PoseManifold m;
  m.axes[0] = PoseAxis::FreeRad(0, 1e-4);
  // The available inward zenith distance is unchanged by azimuth clipping.
  const auto trace = CheckJointPyramidEntrySide(0, m);
  ASSERT_EQ(trace.arcs.size(), 1U);
  EXPECT_EQ(trace.arcs[0].ends[0], BoundaryEnd::kDomain);
  EXPECT_EQ(trace.arcs[0].ends[1], BoundaryEnd::kDomain);
}

TEST(GrazingBoundary, JointPyramidEntryWindowTailAndClosedSideControls) {
  for (double shift : { 0.0, .3 }) {
    for (double half_span : { .01, .005, .001, .0001 }) {
      SCOPED_TRACE(::testing::Message() << "zenith half-span=" << half_span << ", shift=" << shift);
      PoseManifold m;
      m.axes[1] = PoseAxis::FreeDeg(90 - (1 - shift) * half_span, 90 + (1 + shift) * half_span);
      CheckJointPyramidEntrySide(0, m);
      CheckJointPyramidEntrySide(-.01, m);
    }
    for (double span : { 1e-4, 1e-6, 1e-8 }) {
      SCOPED_TRACE(::testing::Message() << "azimuth span=" << span << ", shift=" << shift);
      PoseManifold m;
      m.axes[0] = PoseAxis::FreeRad(shift, shift + span);
      CheckJointPyramidEntrySide(0, m);
      CheckJointPyramidEntrySide(-.01, m);
    }
  }
}

TEST(GrazingBoundary, JointPyramidEntryBelowWitnessResolutionIsExplicitlyUnresolved) {
  PoseManifold m;
  // Even the whole half-chart (1.745e-8 rad) gives a mirror margin below
  // 1.81e-16. Double precision cannot resolve its sign against the 64*epsilon
  // band. An empty result must expose the ambiguity in coverage.
  m.axes[1] = PoseAxis::FreeDeg(90 - 1e-6, 90 + 1e-6);
  const auto trace = CheckJointPyramidEntrySide(0, m, true);
  EXPECT_TRUE(trace.arcs.empty());
  EXPECT_GT(trace.coverage.unresolved_cells, 0);
}

TEST(GrazingBoundary, JointPyramidFiniteGapAndPeriodicTranslation) {
  // A -3e-12 degree wedge offset leaves mirror cosine -5.246e-14 at
  // h=0 and -2.881e-14 at h=2e-7 rad. Feasibility starts only near
  // h=2.98e-7 rad, so this is not a limit at q_tolerance=1e-9.
  const long double n = kN;
  const double wedge = std::atan(1 / std::sqrt(kN * kN - 1)) / kRad - 3e-12;
  const long double w = static_cast<long double>(wedge) * kRad;
  for (long double h : { 0.0L, 2e-7L, 4e-7L }) {
    const long double mirror =
        (std::sqrt(n * n - 1 + std::sin(h) * std::sin(h)) * std::sin(w) - std::cos(h) * std::cos(w)) / n;
    EXPECT_EQ(mirror > 0, h > 3e-7L);
  }
  for (double turns : { 0.0, 1.0, -1.0, 4.0 }) {
    PoseManifold m;
    m.axes[0] = PoseAxis::FreeRad(turns * 2 * math::kPiD, (turns + 1) * 2 * math::kPiD, true);
    CheckJointPyramidEntrySide(-3e-12, m);
    CheckJointPyramidEntrySide(0, m);
    CheckJointPyramidEntrySide(3e-12, m);
  }
}

TEST(GrazingBoundary, JointPrismTangencyHasNoOpenSide) {
  const Fixture f;
  const int faces[] = { 1, 3 };
  int slots[2]{};
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 2, slots), Status::kOk);
  PoseManifold m;
  m.axes[2] = PoseAxis::PinnedRad(std::acos(-.75));
  const double sun[] = { 0, 0, 1 };
  // Entry requires cos(zenith)>0, whereas exit requires
  // .75*sin(zenith)>=.75. Their common equality has no joint open side.
  const auto trace = TraceGrazingBoundaries(f.normals, f.polygons, slots, 2, 1.25, sun, m);
  EXPECT_EQ(trace.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(trace.arcs.empty());
}

// Let t=asin(sin(zenith)/n). Mirror requires t>19 degrees,
// exit requires t<19 degrees+offset. Only positive offsets have an open interval.
void CheckCompetingExitGates(double offset) {
  LUMICE_ANALYTIC_Crystal crystal{};
  crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PYRAMID;
  crystal.height = 1;
  for (double& distance : crystal.face_distance) {
    distance = 1;
  }
  crystal.upper_h = crystal.lower_h = .25;
  crystal.upper_wedge_deg = 19;
  crystal.lower_wedge_deg = std::acos(1 / kN) / kRad - 19 + offset;
  FaceNormalTable normals;
  FacePolygonTable polygons;
  ASSERT_EQ(BuildFaceNormals(crystal, &normals, &polygons), Status::kOk);
  const int faces[] = { 1, 16, 26 };
  int slots[3]{};
  ASSERT_EQ(ResolveFaceSequence(normals, faces, 3, slots), Status::kOk);
  PoseManifold m;
  m.axes[2] = PoseAxis::PinnedRad(0);
  const double sun[] = { 0, 0, 1 };
  for (double tolerance : { 1e-9, 1e-10, 1e-12 }) {
    BoundaryOptions options;
    options.q_tolerance = tolerance;
    const auto trace = TraceGrazingBoundaries(normals, polygons, slots, 3, kN, sun, m, options);
    EXPECT_EQ(trace.status, BoundaryStatus::kSampled);
    const auto exits = std::count_if(trace.arcs.begin(), trace.arcs.end(),
                                     [](const BoundaryArc& arc) { return arc.kind == BoundaryKind::kExitGrazing; });
    EXPECT_EQ(exits > 0, offset > 0) << offset << ", tolerance=" << tolerance;
    if (offset <= 0) {
      EXPECT_TRUE(trace.arcs.empty());
    }
  }
}
TEST(GrazingBoundary, CompetingExitGatesAtCriticalityHaveNoOpenSide) {
  CheckCompetingExitGates(0);
}
TEST(GrazingBoundary, CompetingExitGatesBelowCriticalityHaveNoOpenSide) {
  CheckCompetingExitGates(-1e-9);
}
TEST(GrazingBoundary, CompetingExitGatesAboveCriticalityRetainNarrowOpenSide) {
  CheckCompetingExitGates(1e-9);
}

// An independent radius-n light-point construction keeps all arithmetic before
// the exit square root in long double. No production chain, margin, derivative,
// or slab helper participates in this reference.
struct GrazingReference {
  long double incidence[kMaxFaceCount]{};
  long double exit_residual = 0;
  long double sky[3]{};
};
GrazingReference LightPoint(const double u[3], const FaceNormalTable& table, const int* slots, int count,
                            bool exit_limit) {
  GrazingReference out;
  constexpr long double n = 1.31L;
  constexpr long double k2 = n * n - 1;
  const auto dot = [](const long double* v, const double* w) { return v[0] * w[0] + v[1] * w[1] + v[2] * w[2]; };
  long double point[3] = { u[0], u[1], u[2] };
  const auto* entry = table.normal[slots[0]];
  const long double c = dot(point, entry);
  out.incidence[0] = c;
  for (int j = 0; j < 3; ++j) {
    point[j] += (std::sqrt(c * c + k2) - c) * entry[j];
  }
  for (int i = 1; i < count - 1; ++i) {
    const auto* normal = table.normal[slots[i]];
    const auto q = dot(point, normal);
    out.incidence[i] = -q / n;
    for (int j = 0; j < 3; ++j) {
      point[j] -= 2 * q * normal[j];
    }
  }
  const auto* normal = table.normal[slots[count - 1]];
  const auto q = dot(point, normal);
  out.incidence[count - 1] = -q / n;
  out.exit_residual = -q / n - std::sqrt(k2) / n;
  const auto root = exit_limit ? 0 : std::sqrt(std::max(0.L, q * q - k2));
  for (int j = 0; j < 3; ++j) {
    out.sky[j] = point[j] - (q + root) * normal[j];
  }
  return out;
}

void CheckGrazingReference(const BoundaryTrace& trace, const FaceNormalTable& normals, const int* slots, int count) {
  ASSERT_EQ(trace.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(trace.arcs.empty());
  EXPECT_EQ(trace.coverage.corridor_evaluations, 0);
  EXPECT_FALSE(trace.coverage.globally_complete);
  bool entry = false, exit = false;
  for (const auto& arc : trace.arcs) {
    const bool at_exit = arc.kind == BoundaryKind::kExitGrazing;
    entry |= arc.kind == BoundaryKind::kEntryGrazing;
    exit |= at_exit;
    EXPECT_EQ(arc.step, at_exit ? count - 1 : 0);
    EXPECT_EQ(arc.face, normals.face_number[slots[at_exit ? count - 1 : 0]]);
    if (arc.nodes.size() < 2) {
      ADD_FAILURE() << "A boundary piece requires at least two nodes";
      continue;
    }
    double previous = -1;
    for (const auto& node : arc.nodes) {
      const auto ref = LightPoint(node.geometry.u, normals, slots, count, at_exit);
      for (int i = 0; i < count; ++i) {
        EXPECT_GE(ref.incidence[i], -4e-9L) << "step=" << i;
      }
      EXPECT_GE(ref.exit_residual, -4e-9L);
      const auto residual = at_exit ? ref.exit_residual : ref.incidence[0];
      EXPECT_NEAR(residual, 0, 4e-9);
      EXPECT_NEAR(node.residual, residual, 3e-14);
      for (int j = 0; j < 3; ++j) {
        long double body_sky = 0;
        for (int k = 0; k < 3; ++k) {
          body_sky += node.geometry.pose[3 * k + j] * node.geometry.sky[k];
        }
        // Entry endpoints can also approach the exit singularity: direction
        // error grows as sqrt(residual), not linearly with the root tolerance.
        EXPECT_NEAR(body_sky, ref.sky[j], 2e-7);
      }
      EXPECT_FALSE(node.regular);
      EXPECT_TRUE(std::isnan(node.corridor_margin));
      EXPECT_TRUE(std::isnan(node.sky_jacobian));
      EXPECT_TRUE(std::isnan(node.geometry.sigma1));
      EXPECT_TRUE(std::isnan(node.geometry.sigma2));
      EXPECT_TRUE(std::isnan(node.geometry.sky_speed));
      EXPECT_TRUE(std::isnan(node.side_values[0]));
      EXPECT_TRUE(std::isnan(node.side_values[1]));
      EXPECT_EQ(node.side_probe_rad, 0);
      EXPECT_GE(node.geometry.arclength, previous);
      previous = node.geometry.arclength;
    }
  }
  EXPECT_TRUE(entry);
  EXPECT_TRUE(exit);
}

TEST(GrazingBoundary, PyramidAndLowitzMatchIndependentPropagation) {
  Fixture f;
  LUMICE_ANALYTIC_Crystal crystal{};
  crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PYRAMID;
  crystal.height = .5;
  std::fill_n(crystal.face_distance, 6, 1.0);
  crystal.upper_h = .25;
  crystal.lower_h = .6;
  crystal.upper_wedge_deg = 27.996455531220374;
  crystal.lower_wedge_deg = 38.5704386184827;
  ASSERT_EQ(BuildFaceNormals(crystal, &f.normals, &f.polygons), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 72;
  for (const auto& word : std::vector<std::vector<int>>{ { 13, 25 }, { 13, 24, 26 } }) {
    SCOPED_TRACE(::testing::PrintToString(word));
    int slots[3]{};
    const int count = static_cast<int>(word.size());
    if (ResolveFaceSequence(f.normals, word.data(), count, slots) != Status::kOk) {
      ADD_FAILURE() << "Pyramid face sequence did not resolve";
      continue;
    }
    for (const auto& manifold : { PoseManifold::Column(), PoseManifold::Lowitz(17 * kRad) }) {
      const auto trace = TraceGrazingBoundaries(f.normals, f.polygons, slots, count, kN, f.sun, manifold, options);
      CheckGrazingReference(trace, f.normals, slots, count);
    }
  }
}

TEST(GrazingBoundary, UnfoldedReflectedSlabDeduplicatesButNearSlabDoesNot) {
  Fixture f;
  const int faces[] = { 3, 1, 6 };
  int slots[3]{};
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 3, slots), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 72;
  const auto slab = TraceGrazingBoundaries(f.normals, f.polygons, slots, 3, kN, f.sun, PoseManifold::Column(), options);
  ASSERT_FALSE(slab.arcs.empty());
  for (const auto& arc : slab.arcs) {
    EXPECT_EQ(arc.kind, BoundaryKind::kEntryGrazing);
    for (const auto& node : arc.nodes) {
      const auto& g = node.geometry;
      const auto* mirror = f.normals.normal[slots[1]];
      const double cosine = so3::Dot3(g.u, mirror);
      double body_sky[3];
      WorldToBody(g.pose, g.sky, body_sky);
      for (int j = 0; j < 3; ++j) {
        EXPECT_NEAR(body_sky[j], g.u[j] - 2 * cosine * mirror[j], 1e-12);
      }
    }
  }
  // A small wedge is not a parallel slab: retain both distinct limits.
  auto* normal = f.normals.normal[slots[2]];
  const double a = 0.01;
  const double x = normal[0], y = normal[1];
  normal[0] = std::cos(a) * x - std::sin(a) * y;
  normal[1] = std::sin(a) * x + std::cos(a) * y;
  const auto wedge =
      TraceGrazingBoundaries(f.normals, f.polygons, slots, 3, kN, f.sun, PoseManifold::Column(), options);
  CheckGrazingReference(wedge, f.normals, slots, 3);
}

TEST(GrazingBoundary, FiniteApertureDoesNotClipAndOpposedReflectionsHaveNoOpenPath) {
  const Fixture tall(10), thin(.001);
  const int faces[] = { 3, 1, 5 };
  int slots[3]{};
  ASSERT_EQ(ResolveFaceSequence(tall.normals, faces, 3, slots), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 48;
  const auto a =
      TraceGrazingBoundaries(tall.normals, tall.polygons, slots, 3, kN, tall.sun, PoseManifold::Column(), options);
  const auto b =
      TraceGrazingBoundaries(thin.normals, thin.polygons, slots, 3, kN, thin.sun, PoseManifold::Column(), options);
  CheckGrazingReference(a, tall.normals, slots, 3);
  ASSERT_EQ(a.arcs.size(), b.arcs.size());
  for (size_t i = 0; i < a.arcs.size(); ++i) {
    if (a.arcs[i].nodes.size() != b.arcs[i].nodes.size()) {
      ADD_FAILURE() << "Optical piece node count changed with the finite aperture";
      continue;
    }
    for (size_t j = 0; j < a.arcs[i].nodes.size(); ++j) {
      EXPECT_DOUBLE_EQ(a.arcs[i].nodes[j].q[0], b.arcs[i].nodes[j].q[0]);
      EXPECT_DOUBLE_EQ(a.arcs[i].nodes[j].q[1], b.arcs[i].nodes[j].q[1]);
    }
  }
  // Reflecting twice consecutively off the same plane requires opposite
  // incidence signs before/after the first reflection; no open branch exists.
  const int impossible[] = { 3, 1, 1, 5 };
  int repeated[4]{};
  ASSERT_EQ(ResolveFaceSequence(tall.normals, impossible, 4, repeated), Status::kOk);
  const auto empty =
      TraceGrazingBoundaries(tall.normals, tall.polygons, repeated, 4, kN, tall.sun, PoseManifold::Column(), options);
  EXPECT_EQ(empty.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(empty.arcs.empty());
}

TEST(GrazingBoundary, InvalidManifoldsInputsAndEvaluationBudget) {
  const Fixture f;
  BoundaryOptions options;
  options.grid_n = 12;
  const auto trace = [&](const PoseManifold& m, const int* slots, int count, double n, const double* sun) {
    return TraceGrazingBoundaries(f.normals, f.polygons, slots, count, n, sun, m, options);
  };
  for (const auto& m : { PoseManifold{}, PoseManifold::Plate(), PoseManifold::Parry() }) {
    EXPECT_EQ(trace(m, f.slots, 4, kN, f.sun).status, BoundaryStatus::kInvalidInput);
  }
  const auto m = PoseManifold::Column();
  EXPECT_EQ(trace(m, f.slots, 1, kN, f.sun).status, BoundaryStatus::kInvalidInput);
  EXPECT_EQ(trace(m, nullptr, 4, kN, f.sun).status, BoundaryStatus::kInvalidInput);
  EXPECT_EQ(trace(m, f.slots, kMaxFaceCount + 1, kN, f.sun).status, BoundaryStatus::kInvalidInput);
  EXPECT_EQ(trace(m, f.slots, 4, 1, f.sun).status, BoundaryStatus::kInvalidInput);
  const double invalid_sun[] = { 0, 0, 0 };
  EXPECT_EQ(trace(m, f.slots, 4, kN, invalid_sun).status, BoundaryStatus::kInvalidInput);
  for (const int budget : { 1, 144, 500 }) {
    options.max_evaluations = budget;
    const auto stopped = trace(m, f.slots, 4, kN, f.sun);
    EXPECT_EQ(stopped.status, BoundaryStatus::kBudget);
    EXPECT_LE(stopped.coverage.evaluations, budget);
  }
}

TEST(GrazingBoundary, SignedResidualSeparatesPhysicalAndForbiddenSides) {
  const Fixture f;
  const int faces[] = { 3, 1, 5 };
  int slots[3]{};
  ASSERT_EQ(ResolveFaceSequence(f.normals, faces, 3, slots), Status::kOk);
  BoundaryOptions options;
  options.grid_n = 48;
  const auto trace =
      TraceGrazingBoundaries(f.normals, f.polygons, slots, 3, kN, f.sun, PoseManifold::Column(), options);
  DeviationField field(f.normals, f.polygons, slots, 3, kN);
  int witnesses[2]{};
  int partial_reflections = 0;
  for (const auto& arc : trace.arcs) {
    const bool exit = arc.kind == BoundaryKind::kExitGrazing;
    for (size_t i = 3; i + 3 < arc.nodes.size(); i += 19) {
      const auto& u = arc.nodes[i].geometry.u;
      const auto value = [&](const double* direction) {
        const auto r = LightPoint(direction, f.normals, slots, 3, false);
        return static_cast<double>(exit ? r.exit_residual : r.incidence[0]);
      };
      const auto center = LightPoint(u, f.normals, slots, 3, false);
      if (center.incidence[1] < 1e-3 || (exit ? center.incidence[0] : center.exit_residual) < 1e-3) {
        continue;
      }
      double grad[3]{};
      constexpr double h = 1e-6;
      for (int j = 0; j < 3; ++j) {
        double a[3], b[3];
        std::copy_n(u, 3, a);
        std::copy_n(u, 3, b);
        a[j] += h;
        b[j] -= h;
        so3::Normalize3(a);
        so3::Normalize3(b);
        grad[j] = (value(a) - value(b)) / (2 * h);
      }
      if (so3::Norm3(grad) < 1e-3) {
        continue;
      }
      so3::Normalize3(grad);
      for (int sign : { -1, 1 }) {
        double side[3];
        for (int j = 0; j < 3; ++j) {
          side[j] = u[j] + sign * 1e-5 * grad[j];
        }
        so3::Normalize3(side);
        const auto r = LightPoint(side, f.normals, slots, 3, false);
        EXPECT_GT(sign * value(side), 0);
        const auto sample = field.SampleOptical(side);
        EXPECT_EQ(sample.v_p, sign > 0);
        const double residual = sample.margins[exit ? 4 : 0] - (exit ? std::sqrt(1 - 1 / (kN * kN)) : 0);
        EXPECT_NEAR(residual, value(side), 3e-14);
        if (exit) {
          EXPECT_GT(sign * sample.margins[5], 0);  // exit Snell discriminant
        }
        // A positive transmitting-side exit margin does not require the
        // internal reflection to be total. Both Fresnel branches are valid.
        partial_reflections += sign > 0 && r.incidence[1] > std::sqrt(1 - 1 / (kN * kN));
      }
      ++witnesses[exit ? 1 : 0];
    }
  }
  EXPECT_GT(witnesses[0], 10);
  EXPECT_GT(witnesses[1], 10);
  EXPECT_GT(partial_reflections, 0);
}

TEST(GrazingBoundary, CancellationBetweenClosedWalkAndFirstRefinement) {
  StopToken token;
  DiscoveryStop stop;
  stop.token = &token;
  const std::vector<int> raw{ 0, 1, 0 };
  std::vector<int> fine;
  int refinements = 0;
  int failures = 0;
  const bool completed = boundary_detail::RefineWalk(
      raw, fine,
      [&] {
        token.RequestCancel();  // Closed walk has arrived, first refinement has not started.
        return !stop.Stopped();
      },
      [&](int, int) {
        ++refinements;
        return true;
      },
      [&] { ++failures; });
  EXPECT_FALSE(completed);
  EXPECT_EQ(fine.size(), 1u);
  EXPECT_EQ(refinements, 0);
  EXPECT_EQ(failures, 0);
  EXPECT_EQ(stop.Why(), StopReason::kCancelled);
}

TEST(GrazingBoundary, CooperativeStopDuringWorkAndExpiredDeadline) {
  const Fixture f;
  StopToken token;
  DiscoveryStop stop;
  stop.token = &token;
  BoundaryOptions options;
  options.grid_n = 512;
  options.stop = &stop;
  BoundaryTrace result;
  std::thread worker([&] {
    result = TraceGrazingBoundaries(f.normals, f.polygons, f.slots, 4, kN, f.sun, PoseManifold::Column(), options);
  });
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (token.TotalPolls() < 100 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  token.RequestCancel();
  worker.join();
  EXPECT_GE(token.TotalPolls(), 100);
  EXPECT_EQ(result.status, BoundaryStatus::kCancelled);
  EXPECT_LT(result.coverage.evaluations, options.max_evaluations);
  stop.token = nullptr;
  stop.deadline = std::chrono::steady_clock::now();
  result = TraceGrazingBoundaries(f.normals, f.polygons, f.slots, 4, kN, f.sun, PoseManifold::Column(), options);
  EXPECT_EQ(result.status, BoundaryStatus::kDeadline);
  EXPECT_EQ(result.coverage.evaluations, 0);
}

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
