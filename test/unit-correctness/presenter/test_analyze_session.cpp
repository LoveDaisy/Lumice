#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <thread>

#include "analytic/curve_profile.hpp"
#include "analytic/discovery.hpp"
#include "analytic/path_intrinsic.hpp"
#include "analytic/pose_curve.hpp"
#include "include/lumice_scene.h"
#include "presenter/analysis_list.hpp"
#include "presenter/analyze_viewmodel.hpp"
#include "presenter/inspector_data.hpp"

namespace {
namespace vm = lumice::presenter;
constexpr double kPi = 3.14159265358979323846;
constexpr double kN = 1.31;
template <class T, void (*Destroy)(T**)>
struct Release {
  void operator()(T* value) const { Destroy(&value); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Release<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;
using Density = std::unique_ptr<LUMICE_AnalyzeDensity, Release<LUMICE_AnalyzeDensity, LUMICE_AnalyzeDensityDestroy>>;

LUMICE_AnalyzeCrystal Shape() {
  LUMICE_AnalyzeCrystal shape{};
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  return shape;
}
Path MakePath(const std::vector<int>& faces = { 3, 5 }, double height = 1) {
  auto shape = Shape();
  shape.height = height;
  LUMICE_AnalyzePath* raw = nullptr;
  EXPECT_EQ(LUMICE_AnalyzePathCreate(&shape, faces.data(), static_cast<int>(faces.size()), kN, &raw), LUMICE_OK);
  return Path(raw);
}
Density MakeDensity() {
  const LUMICE_AnalyzeAxisLaw uniform{ { 1, 0, 360 }, { 1, 0, 180 }, { 1, 0, 360 } };
  LUMICE_AnalyzeDensity* raw = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeDensityCreate(&uniform, &raw), LUMICE_OK);
  return Density(raw);
}

// Input witness from AnalyzeCapi.FiberHotSeedBudgetPreservesIncompleteBranches,
// not an output captured from this presenter. ExpandNode supplies its optical image.
LUMICE_AnalyzeNode Witness(const Path& path, const double sun[3]) {
  const double pose[]{ -0.0214067317528861,  -0.6662448270399101, -0.7454257724805471,
                       -0.35598205366005387, 0.7018108832951394,  -0.6170399189359362,
                       0.9342475738837273,   0.252149389313273,   -0.2521946790900098 };
  LUMICE_AnalyzeNode node{};
  std::copy_n(pose, 9, node.pose);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      node.u[i] += pose[3 * j + i] * sun[j];
    }
  }
  LUMICE_AnalyzeExpansion expansion{};
  EXPECT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &node, &expansion), LUMICE_OK);
  EXPECT_EQ(expansion.ray.status, 0);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      node.sky[i] -= pose[3 * i + j] * expansion.directions[2][j];
    }
  }
  return node;
}

double RotationDistance(const LUMICE_AnalyzeNode& a, const LUMICE_AnalyzeNode& b) {
  // Independent SO(3) principal angle: atan2 of the skew norm and trace.
  // Does not read any stored arclength or analytic/so3 helper.
  double relative[9]{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      for (int k = 0; k < 3; ++k) {
        relative[3 * i + j] += a.pose[3 * k + i] * b.pose[3 * k + j];
      }
    }
  }
  const double x = relative[7] - relative[5], y = relative[2] - relative[6], z = relative[3] - relative[1];
  return std::atan2(std::sqrt(x * x + y * y + z * z) / 2, (relative[0] + relative[4] + relative[8] - 1) / 2);
}

TEST(AnalyzeSession, EvidenceStatesAndMcAnnotationsRemainOrthogonalPerClaim) {
  // diagnostic-pipeline.md §5.1–5.4: no card routing or inference from mixed renderings.
  vm::Claim edge{ vm::EvidenceState::kCertified, vm::McAnnotation::kSilent, "edge exists", "algebra", {}, {} };
  auto text = vm::SummarizeClaim(edge);
  EXPECT_NE(text.find("certified: edge exists"), std::string::npos);
  EXPECT_NE(text.find("method=algebra"), std::string::npos);
  EXPECT_NE(text.find("not zero support"), std::string::npos);
  EXPECT_EQ(edge.state, vm::EvidenceState::kCertified);
  vm::Claim zero{ vm::EvidenceState::kFinite, vm::McAnnotation::kAgrees, "weight=0", "quadrature", "N=32", {} };
  text = vm::SummarizeClaim(zero);
  EXPECT_NE(text.find("N=32"), std::string::npos);
  EXPECT_NE(text.find("finite zero does not prove absence"), std::string::npos);
  EXPECT_NE(text.find("MC agrees"), std::string::npos);
  zero.mc = vm::McAnnotation::kConflicts;
  EXPECT_NE(vm::SummarizeClaim(zero).find("conflicts: check"), std::string::npos);
  EXPECT_EQ(zero.state, vm::EvidenceState::kFinite);
  vm::Claim refused{ vm::EvidenceState::kRefused, vm::McAnnotation::kNotRun, "weight=0", {}, {}, "touching" };
  text = vm::SummarizeClaim(refused);
  EXPECT_NE(text.find("refused: touching"), std::string::npos);
  EXPECT_EQ(text.find("weight=0"), std::string::npos);
  EXPECT_NE(text.find("not-run"), std::string::npos);
  refused.state = vm::EvidenceState::kUnevaluated;
  refused.reason = "question not asked";
  EXPECT_NE(vm::SummarizeClaim(refused).find("unevaluated: question not asked"), std::string::npos);
}

TEST(AnalyzeSession, StopHandshakeKeepsStorageAliveRejectsLateResultsAndLatchesTheKey) {
  // Interaction contract §8: cancel withdraws intent, late completions lose the
  // identity gate; same selection cannot cause an automatic level-trigger retry.
  // GOAL4-HANDOFF's stop guard is independent of the retired query-control suite.
  vm::QuerySession session;
  auto first = session.Begin("class=3-5;sky=A");
  ASSERT_TRUE(first);
  EXPECT_TRUE(session.Outstanding());
  EXPECT_EQ(vm::QueryTicket::ShouldStop(first.get()), 0);
  EXPECT_FALSE(session.Begin(first->key));
  session.Cancel();
  EXPECT_TRUE(session.Cancelled());
  EXPECT_FALSE(session.Outstanding());
  EXPECT_EQ(vm::QueryTicket::ShouldStop(first.get()), 1);
  EXPECT_FALSE(session.Begin(first->key));
  auto retry = session.Begin(first->key, true);
  ASSERT_TRUE(retry);
  EXPECT_GT(retry->sequence, first->sequence);
  EXPECT_EQ(vm::QueryTicket::ShouldStop(retry.get()), 0);
  EXPECT_EQ(vm::QueryTicket::ShouldStop(first.get()), 1);
  auto path = MakePath();
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathBoundary(path.get(), &raw), LUMICE_OK);
  auto result = vm::TakeResult(raw);
  EXPECT_FALSE(session.Complete(first, result));
  EXPECT_TRUE(session.Outstanding());
  EXPECT_TRUE(session.Complete(retry, result));
  EXPECT_EQ(session.Result(), result);
  EXPECT_FALSE(session.Complete(retry, result));
  auto next = session.Begin("class=3-5;sky=B");
  ASSERT_TRUE(next);
  EXPECT_FALSE(session.Result());
  session.Reset();
  EXPECT_EQ(vm::QueryTicket::ShouldStop(next.get()), 1);
  EXPECT_FALSE(session.Complete(next, result));
  EXPECT_FALSE(session.Cancelled());
}

TEST(AnalyzeSession, FactorAvailabilityPreservesLegalZeroDeepTailAndUnusableGaps) {
  // fiber-arclength-payload-audit.md §3/§5 gates: flags, never zero tests.
  vm::ProfileSummary p;
  p.context_valid = p.main.valid = true;
  p.main.area_status = 0;
  p.main.area = 0;
  p.main.transmission = 0.5;
  p.geometry.status = 1;
  p.geometry.inverse_normal_jacobian = 2;
  p.rho.value = 0;
  p.log_rho.value = -2000;  // a finite log, not an unavailable linear zero
  auto row = vm::AssembleFactorSample(7, 1.25, p);
  EXPECT_EQ(row.original_index, 7);
  EXPECT_DOUBLE_EQ(row.arclength_rad, 1.25);
  ASSERT_TRUE(row.area);
  EXPECT_DOUBLE_EQ(*row.area, 0);
  ASSERT_TRUE(row.product);
  EXPECT_DOUBLE_EQ(*row.product, 0);
  EXPECT_DOUBLE_EQ(row.log_rho, -2000);
  p.geometry.status = 3;
  row = vm::AssembleFactorSample(8, 1.5, p);
  EXPECT_TRUE(row.area);
  EXPECT_TRUE(row.transmission);
  EXPECT_FALSE(row.inverse_jacobian);
  EXPECT_FALSE(row.product);
  EXPECT_DOUBLE_EQ(row.arclength_rad, 1.5);
  p.geometry.status = 1;
  p.main.valid = false;
  row = vm::AssembleFactorSample(9, 1.75, p);
  EXPECT_FALSE(row.area);
  EXPECT_FALSE(row.transmission);
  EXPECT_TRUE(row.inverse_jacobian);  // geometry availability is its own gate
  EXPECT_FALSE(row.product);
  p.main.valid = true;
  p.rho.value = std::numeric_limits<double>::quiet_NaN();
  row = vm::AssembleFactorSample(10, 2, p);
  EXPECT_FALSE(row.product);
  EXPECT_EQ(row.original_index, 10);
  p.log_rho.value = -std::numeric_limits<double>::infinity();
  EXPECT_EQ(vm::AssembleFactorSample(11, 2.25, p).log_rho, -std::numeric_limits<double>::infinity());
}

TEST(AnalyzeSession, PendingFullDimensionalPointRequestIsConsumedWithoutInventingAnArcSeed) {
  // spec §2.2/§2.3 and 3b-1's pending point-query handoff. A query beyond the
  // C01 support cone must remain honest discovery data, not an invented locus.
  vm::CurveSet paths, queried;
  paths.dimension = 3;
  paths.point_query_required = true;
  paths.members.push_back({ { 3, 5 }, {}, {} });
  const double sun[]{ 1, 0, 0 };
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 32;
  options.maximum_steps = 1;
  ASSERT_EQ(vm::QuerySkyPoint(paths, Shape(), kN, sun, { 1, 0, 0 }, queried, &options), LUMICE_OK);
  EXPECT_FALSE(queried.point_query_required);
  ASSERT_EQ(queried.members.size(), 1u);
  EXPECT_EQ(queried.members[0].faces, paths.members[0].faces);
  ASSERT_TRUE(queried.members[0].fiber_info);
  EXPECT_EQ(queried.members[0].fiber_info->hot_seed_admitted, 0);
  EXPECT_TRUE(queried.curves.empty());  // D_min=2asin(n/2)-pi/3 > 0 excludes zero deviation
  auto density = MakeDensity();
  vm::PointPayload payload;
  ASSERT_EQ(vm::ProfilePointPayload(queried, Shape(), kN, density.get(), sun, payload), LUMICE_OK);
  EXPECT_TRUE(payload.components.empty());
  EXPECT_NE(payload.text.find("not a proof of absence"), std::string::npos);
  EXPECT_EQ(vm::QuerySkyPoint(queried, Shape(), kN, sun, { 1, 0, 0 }, paths, &options), LUMICE_ERR_INVALID_VALUE);
  paths.dimension = 2;
  EXPECT_EQ(vm::QuerySkyPoint(paths, Shape(), kN, sun, { 1, 0, 0 }, queried, &options), LUMICE_ERR_INVALID_VALUE);
}

TEST(AnalyzeSession, RealFiberProfileUsesOriginalSo3CoordinatesAndLeftEndpointFactors) {
  namespace a = lumice::analytic;
  const auto check = [&](int scene) {
    const bool open = scene == 1, thin = scene == 2;
    const std::vector<int> faces = open ? std::vector<int>{ 1, 3, 2 } : std::vector<int>{ 3, 5 };
    auto shape = Shape();
    shape.height = thin ? 1e-4 : open ? 2 : 1;
    auto path = MakePath(faces, shape.height);
    const double altitude = 20 * kPi / 180;
    const double sun[]{ std::cos(altitude), 0, std::sin(altitude) }, incident[]{ -sun[0], -sun[1], -sun[2] };
    a::CrystalShape native_shape;
    native_shape.height = shape.height;
    std::fill_n(native_shape.face_distance, 6, 1.0);
    const a::PathIntrinsic native(native_shape, faces, kN);
    const auto& field = native.field();
    const a::IcePathMap map(field.table(), field.slots(), field.SlotCount(), kN, incident);
    LUMICE_AnalyzeNode seed{};
    if (open) {
      // Parallel basal refractions cancel: the side reflection fixes x along sky-sun.
      a::AltAzDegToSky(-4.2, -35.9, seed.sky);
      double x[3], y[3], z[3];
      for (int i = 0; i < 3; ++i) {
        x[i] = seed.sky[i] - sun[i];
        z[i] = seed.sky[i] + sun[i];
      }
      const double nx = a::so3::Norm3(x), nz = a::so3::Norm3(z);
      for (int i = 0; i < 3; ++i) {
        x[i] /= nx;
        z[i] /= nz;
      }
      a::so3::Cross3(z, x, y);
      for (int i = 0; i < 3; ++i) {
        seed.pose[3 * i] = x[i];
        seed.pose[3 * i + 1] = y[i];
        seed.pose[3 * i + 2] = z[i];
      }
      a::WorldToBody(seed.pose, sun, seed.u);
    } else if (thin) {
      a::EulerPose(4.848203725280766, 1.9273553719561087, 5.3717404373687, seed.pose);
      a::WorldToBody(seed.pose, sun, seed.u);
      map.Direction(seed.pose, seed.sky);
      for (double& x : seed.sky) {
        x = -x;
      }
    } else {
      seed = Witness(path, sun);
    }
    LUMICE_AnalyzeFiberOptions options{};
    ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
    options.sample_count = 32;
    LUMICE_AnalyzeResult* raw = nullptr;
    ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun, &seed, &options, &raw), LUMICE_OK);
    if (thin) {
      LUMICE_AnalyzeFiberInfo info{};
      ASSERT_EQ(LUMICE_AnalyzeGetFiberInfo(raw, &info), LUMICE_OK);
      EXPECT_EQ(info.hot_seed_admitted, 1);
      EXPECT_EQ(info.status, 0);
      EXPECT_EQ(info.component_count, 1);
      EXPECT_EQ(info.incomplete_count, 0);
    }
    auto source = vm::TakeResult(raw);
    vm::CurveSet traces;
    traces.dimension = 3;
    ASSERT_EQ(vm::AppendTrace(source, faces, traces, true), LUMICE_OK);
    ASSERT_FALSE(traces.curves.empty());
    if (thin) {
      const auto& curve = traces.curves.front();
      EXPECT_EQ(std::count_if(curve.events.begin(), curve.events.end(),
                              [](const vm::CurveEvent& e) { return e.value.kind == LUMICE_ANALYZE_CORRIDOR_CUTOFF; }),
                4);
      for (const auto& event : curve.events) {
        if (event.value.kind != LUMICE_ANALYZE_CORRIDOR_CUTOFF) {
          continue;
        }
        EXPECT_TRUE(std::any_of(curve.nodes.begin(), curve.nodes.end(), [&](const LUMICE_AnalyzeNode& n) {
          return n.arclength == event.value.arclength && std::equal(n.pose, n.pose + 9, event.value.pose);
        }));
      }
    }
    auto density = MakeDensity();
    vm::PointPayload payload;
    ASSERT_EQ(vm::ProfilePointPayload(traces, shape, kN, density.get(), sun, payload), LUMICE_OK);
    ASSERT_FALSE(payload.components.empty());
    const auto& component = payload.components.front();
    ASSERT_GE(component.samples.size(), 2u);
    EXPECT_DOUBLE_EQ(component.samples.front().arclength_rad, 0);
    double expected_integral = 0;
    int skipped = 0;
    bool any = false;
    for (size_t i = 0; i < component.samples.size(); ++i) {
      const auto& row = component.samples[i];
      EXPECT_EQ(row.original_index, static_cast<int>(i));
      if (row.product) {
        EXPECT_DOUBLE_EQ(*row.product, row.profile.rho.value * *row.area * *row.transmission * *row.inverse_jacobian);
      }
      if (i + 1 < component.samples.size()) {
        const double step = component.samples[i + 1].arclength_rad - row.arclength_rad;
        EXPECT_GE(step, 0);
        if (row.product) {
          expected_integral += *row.product * step;
          any = true;
        } else {
          ++skipped;
        }
      }
    }
    EXPECT_EQ(component.skipped_segments, skipped);
    EXPECT_EQ(component.integral.has_value(), any);
    if (component.integral) {
      EXPECT_NEAR(*component.integral, expected_integral, 1e-13 * std::max(1.0, std::abs(expected_integral)));
    }
    // Reconstruct the actual ordered pose list independently of the factor rows.
    std::vector<LUMICE_AnalyzeNode> poses;
    for (const auto& curve : traces.curves) {
      if (curve.fiber_branch && !curve.fiber_branch->incomplete &&
          curve.fiber_branch->component_index == component.component_index && curve.fiber_branch->backward &&
          !component.closed) {
        for (int i = static_cast<int>(curve.nodes.size()) - 1; i > 0; --i) {
          poses.push_back(curve.nodes[i]);
        }
      }
    }
    for (const auto& curve : traces.curves) {
      if (curve.fiber_branch && !curve.fiber_branch->incomplete &&
          curve.fiber_branch->component_index == component.component_index && !curve.fiber_branch->backward) {
        poses.insert(poses.end(), curve.nodes.begin(), curve.nodes.end());
      }
    }
    ASSERT_EQ(poses.size(), component.samples.size());
    const int seed_index = vm::InspectorNearestPose(traces.curves.front(), seed);
    EXPECT_GE(seed_index, 0);
    EXPECT_TRUE(std::equal(seed.pose, seed.pose + 9, poses[seed_index].pose));
    if (open) {
      EXPECT_EQ(traces.curves.size(), 1u);
      EXPECT_GT(seed_index, 0);
      EXPECT_LT(seed_index, static_cast<int>(poses.size()) - 1);
    }
    for (const auto& node : poses) {
      double direction[3];
      map.Direction(node.pose, direction);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(direction[k], -seed.sky[k], 1e-9);
      }
    }
    double arclength = 0;
    for (size_t i = 1; i < poses.size(); ++i) {
      arclength += RotationDistance(poses[i - 1], poses[i]);
      EXPECT_NEAR(component.samples[i].arclength_rad, arclength, 1e-11);
    }
    if (component.closed) {
      EXPECT_EQ(component.seed_index, 0);
      EXPECT_NEAR(RotationDistance(poses.front(), poses.back()), 0, 1e-10);
    }
    EXPECT_EQ(component.closed, !open);
    // Independent fine-step continuation plus trapezoids, not the display mesh's left rule.
    std::array<double, 2> references{};
    for (int resolution = 0; resolution < 2; ++resolution) {
      double& reference = references[resolution];
      const double target[]{ -seed.sky[0], -seed.sky[1], -seed.sky[2] };
      for (int direction = 0; direction < (open ? 2 : 1); ++direction) {
        a::ContinuationParams p;
        p.initial_tangent_sign = direction ? -1 : 1;
        p.initial_step = p.maximum_step = (thin ? 5e-5 : 0.002) / (resolution + 1);
        p.maximum_accepted_steps = thin ? 300000 : 10000;
        p.maximum_evaluations = thin ? 3000000 : 100000;
        const auto dense =
            a::PoseCurveFromFiber(a::TraceFiber(map, a::MakeTargetChart(target), seed.pose, p), sun, seed.sky);
        EXPECT_EQ(dense.coverage.closed, !open);
        EXPECT_FALSE(dense.coverage.budget_truncated);
        double previous = 0;
        for (size_t i = 0; i < dense.nodes.size(); ++i) {
          const auto& n = dense.nodes[i];
          const auto jac =
              a::EvaluatePathDiagnostics(field.table(), field.slots(), field.SlotCount(), kN, incident, n.pose)
                  .jacobian;
          // The uniform axis law is exactly one relative to normalized Haar measure.
          const double value = native.EvaluateAreaU(n.u).value * native.EvaluateU(n.u).t_p / jac.value;
          if (i > 0) {
            reference += 0.5 * (previous + value) * a::so3::Distance(dense.nodes[i - 1].pose, n.pose);
          }
          previous = value;
        }
      }
    }
    ASSERT_TRUE(component.integral.has_value());
    const double reference = references[1];
    EXPECT_GT(reference, 0);
    EXPECT_NEAR(references[0], reference, (thin ? 0.003 : 0.001) * reference);
    std::printf("integral scene=%d mesh=%zu skipped=%d integral=%.12g reference=%.12g coarse=%.12g\n", scene,
                component.samples.size(), component.skipped_segments, *component.integral, reference, references[0]);
    // Three percent bounds the retained first-order rule, independently of its exact-sum check above.
    EXPECT_NEAR(*component.integral, reference, 0.03 * reference);
    if (thin) {
      // Move the nearest closed coarse node to the seam: both endpoint sections must be searched.
      const double target[]{ -seed.sky[0], -seed.sky[1], -seed.sky[2] };
      auto rotated =
          a::PoseCurveFromFiber(a::TraceFiber(map, a::MakeTargetChart(target), seed.pose, {}), sun, seed.sky);
      ASSERT_TRUE(rotated.coverage.closed);
      rotated.nodes.pop_back();
      const auto margin = [&](const a::PoseCurveNode& n) {
        const double body[]{ -n.u[0], -n.u[1], -n.u[2] };
        return native.EvaluateAreaU(n.u).value > 0 ? -std::numeric_limits<double>::infinity() :
                                                     native.corridor().OverlapMargin(body, kN);
      };
      const auto seam = std::max_element(rotated.nodes.begin(), rotated.nodes.end(),
                                         [&](const auto& a, const auto& b) { return margin(a) < margin(b); });
      std::rotate(rotated.nodes.begin(), seam, rotated.nodes.end());
      rotated.nodes.push_back(rotated.nodes.front());
      std::array<double, 9> seam_pose;
      std::copy_n(rotated.nodes.front().pose, 9, seam_pose.begin());
      double s = 0;
      for (size_t i = 0; i < rotated.nodes.size(); ++i) {
        if (i > 0) {
          s += a::so3::Distance(rotated.nodes[i - 1].pose, rotated.nodes[i].pose);
        }
        rotated.nodes[i].arclength = s;
      }
      a::RefineFiberPoseCurve(&rotated, native, sun, seed.sky, {}, a::CurveRefinementParams{ 0.001 });
      EXPECT_TRUE(std::equal(seam_pose.begin(), seam_pose.end(), rotated.nodes.front().pose));
      EXPECT_TRUE(std::equal(seam_pose.begin(), seam_pose.end(), rotated.nodes.back().pose));
      EXPECT_EQ(std::count_if(rotated.events.begin(), rotated.events.end(),
                              [](const auto& e) { return e.kind == a::CurveEventKind::kCorridorCutoff; }),
                4);
      EXPECT_EQ(std::count_if(rotated.segments.begin(), rotated.segments.end(),
                              [](const auto& s) { return s.corridor_open; }),
                2);
    }
    source.reset();
    traces = {};
    EXPECT_TRUE(payload.traces.members[0].source);  // genuine retained result share
    EXPECT_NE(payload.text.find("normalized Haar/free-coordinate"), std::string::npos);
  };
  check(0);
  check(1);
  check(2);
}

TEST(AnalyzeSession, BudgetIncompleteBranchesDoNotPretendToBeOrdinaryFactorCurves) {
  auto path = MakePath();
  const double sun[]{ std::cos(15 * kPi / 180), 0, std::sin(15 * kPi / 180) };
  const auto seed = Witness(path, sun);
  LUMICE_AnalyzeFiberOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeFiberDefaults(&options), LUMICE_OK);
  options.sample_count = 32;
  options.maximum_steps = 1;
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeLinkFiber(path.get(), sun, &seed, &options, &raw), LUMICE_OK);
  auto source = vm::TakeResult(raw);
  vm::CurveSet traces;
  traces.dimension = 3;
  ASSERT_EQ(vm::AppendTrace(source, { 3, 5 }, traces, true), LUMICE_OK);
  auto density = MakeDensity();
  vm::PointPayload payload;
  ASSERT_EQ(vm::ProfilePointPayload(traces, Shape(), kN, density.get(), sun, payload), LUMICE_OK);
  EXPECT_GT(payload.incomplete_branches, 0);
  EXPECT_TRUE(payload.components.empty());
}
TEST(AnalyzeSession, TerrainFeedsPerClaimExplanationAndCancellationReachesTheKernel) {
  // Wedge anchor: spec §2.1 and PathIntrinsic's regular prism 3-5, A=pi/3.
  // D_min = 2asin(n sin(A/2))-A, independent of this root search.
  auto path = MakePath();
  LUMICE_AnalyzeCriticalOptions options{};
  ASSERT_EQ(LUMICE_AnalyzeCriticalDefaults(&options), LUMICE_OK);
  options.seed_count = 64;
  std::vector<vm::Claim> claims;
  ASSERT_EQ(vm::QueryTerrain(path.get(), claims, &options), LUMICE_OK);
  ASSERT_FALSE(claims.empty());
  bool found_minimum = false;
  for (const auto& claim : claims) {
    const auto text = vm::SummarizeClaim(claim);
    EXPECT_NE(text.find("finite"), std::string::npos);
    EXPECT_NE(text.find("no completeness certificate"), std::string::npos);
    EXPECT_NE(text.find("MC not-run"), std::string::npos);
    if (text.find("Interior D_P minimum") != std::string::npos) {
      found_minimum = true;
      EXPECT_NE(text.find("finite jump"), std::string::npos);
      EXPECT_NE(text.find("metric-regularized Riemannian Hessian"), std::string::npos);
      EXPECT_NE(text.find("not a visibility"), std::string::npos);
    }
  }
  EXPECT_TRUE(found_minimum);
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCriticalPoints(path.get(), &options, &raw), LUMICE_OK);
  auto result = vm::TakeResult(raw);
  LUMICE_AnalyzeCriticalPoints points{};
  ASSERT_EQ(LUMICE_AnalyzeGetCriticalPoints(result.get(), &points), LUMICE_OK);
  const double minimum = 2 * std::asin(kN / 2) - kPi / 3;
  bool numerical_anchor = false;
  for (int i = 0; i < points.point_count; ++i) {
    if (points.points[i].kind == 0) {
      EXPECT_NEAR(points.points[i].value, minimum, 1e-9);
      numerical_anchor = true;
    }
  }
  EXPECT_TRUE(numerical_anchor);
  // The exact slab certificate must not be downgraded to a finite seed search.
  const int slab_faces[]{ 1, 2 };
  const auto shape = Shape();
  LUMICE_AnalyzePath* raw_slab = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&shape, slab_faces, 2, kN, &raw_slab), LUMICE_OK);
  Path slab(raw_slab);
  ASSERT_EQ(vm::QueryTerrain(slab.get(), claims, &options), LUMICE_OK);
  ASSERT_EQ(claims.size(), 1u);
  EXPECT_EQ(claims[0].state, vm::EvidenceState::kCertified);
  EXPECT_NE(claims[0].coverage.find("whole degenerate critical set"), std::string::npos);
  EXPECT_EQ(vm::SummarizeClaim(claims[0]).find("no completeness certificate"), std::string::npos);
  EXPECT_NE(vm::SummarizeClaim(claims[0]).find("not isolated"), std::string::npos);

  // A recorded handoff, not scheduler sampling or a wall-clock race: the worker
  // announces an actual cooperative poll, the owner cancels, then permits it to
  // continue. The callback's storage and the ticket both outlive the C call.
  vm::QuerySession session;
  auto ticket = session.Begin("terrain=3-5");
  struct Handoff {
    vm::QueryTicket* ticket;
    std::promise<void> polled, release;
    std::future<void> released;
    bool announced = false;
  } handoff{ ticket.get(), {}, {}, {} };
  handoff.released = handoff.release.get_future();
  auto polled = handoff.polled.get_future();
  options.stop_context = &handoff;
  options.should_stop = [](void* context) -> int {
    auto& h = *static_cast<Handoff*>(context);
    if (!h.announced) {
      h.announced = true;
      h.polled.set_value();
      h.released.get();
    }
    return vm::QueryTicket::ShouldStop(h.ticket);
  };
  auto worker = std::async(std::launch::async, [&] {
    LUMICE_AnalyzeResult* value = nullptr;
    const auto error = LUMICE_AnalyzePathCriticalPoints(path.get(), &options, &value);
    return std::make_pair(error, vm::TakeResult(value));
  });
  polled.get();
  session.Cancel();
  handoff.release.set_value();
  auto completion = worker.get();
  ASSERT_EQ(completion.first, LUMICE_OK);
  ASSERT_EQ(LUMICE_AnalyzeGetCriticalPoints(completion.second.get(), &points), LUMICE_OK);
  EXPECT_EQ(points.status, 1);
  EXPECT_FALSE(session.Complete(ticket, completion.second));
  EXPECT_FALSE(session.Result());
  EXPECT_TRUE(session.Cancelled());
  EXPECT_FALSE(session.Begin(ticket->key));
  ASSERT_EQ(vm::ExplainTerrain(completion.second, claims), LUMICE_OK);
  ASSERT_FALSE(claims.empty());
  EXPECT_EQ(claims.back().state, vm::EvidenceState::kRefused);
  EXPECT_NE(vm::SummarizeClaim(claims.back()).find("cancelled: partial"), std::string::npos);
}
TEST(AnalyzeSession, PresenterCancellationControlsFamilyCausticAndPointQueries) {
  // GOAL4-HANDOFF stop obligation: keep the existing analytic StopToken alive
  // through every long query face. Pre-cancel is deterministic and tests wiring,
  // not whether a scheduler happened to sample a transient worker state.
  LUMICE_AnalyzeControl* control = nullptr;
  EXPECT_EQ(LUMICE_AnalyzeControlCreate(nullptr), LUMICE_ERR_NULL_ARG);
  ASSERT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_OK);
  auto* held = control;
  EXPECT_EQ(LUMICE_AnalyzeControlCreate(&control), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(control, held);
  LUMICE_AnalyzeControlCancel(control);
  LUMICE_AnalyzeControlCancel(control);
  LUMICE_AnalyzeControlDestroy(&control);
  EXPECT_EQ(control, nullptr);
  LUMICE_AnalyzeControlDestroy(&control);
  LUMICE_AnalyzeControlCancel(nullptr);

  vm::QuerySession session;
  auto ticket = session.Begin("class=3-5");
  session.Cancel();
  LUMICE_CrystalShape ensemble{};
  ensemble.height.center = 1;
  for (auto& face : ensemble.face_distance) {
    face.center = 1;
  }
  ensemble.azimuth = { 1, 0, 360 };
  ensemble.zenith = { 1, 90, 180 };
  ensemble.roll = { 1, 0, 360 };
  const double sun[]{ 1, 0, 0 };
  LUMICE_AnalyzeManifold manifold{};
  vm::CurveSet curves;
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(3, 0, &manifold), LUMICE_OK);
  ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 7, kN, sun, manifold, curves, nullptr, nullptr,
                                   ticket->Control()),
            LUMICE_OK);
  EXPECT_TRUE(curves.stop_requested);
  EXPECT_TRUE(curves.curves.empty());
  ASSERT_EQ(curves.members.size(), 1u);  // remaining members are not searched after cancellation
  EXPECT_EQ(curves.members[0].info.stop_requested, 1);
  ASSERT_EQ(LUMICE_AnalyzeManifoldFamily(2, 0, &manifold), LUMICE_OK);
  ASSERT_EQ(vm::TracePhysicalClass(ensemble, Shape(), { 3, 5 }, 0, kN, sun, manifold, curves, nullptr, nullptr,
                                   ticket->Control()),
            LUMICE_OK);
  EXPECT_TRUE(curves.stop_requested);
  EXPECT_TRUE(curves.curves.empty());
  vm::CurveSet pending;
  pending.dimension = 3;
  pending.point_query_required = true;
  pending.members.push_back({ { 3, 5 }, {}, {} });
  ASSERT_EQ(vm::QuerySkyPoint(pending, Shape(), kN, sun, { 0, 1, 0 }, curves, nullptr, ticket->Control()), LUMICE_OK);
  EXPECT_TRUE(curves.stop_requested);
  ASSERT_EQ(curves.members.size(), 1u);
  ASSERT_TRUE(curves.members[0].fiber_info);
  EXPECT_EQ(curves.members[0].fiber_info->status, 4);
  auto density = MakeDensity();
  vm::PointPayload payload;
  ASSERT_EQ(vm::ProfilePointPayload(curves, Shape(), kN, density.get(), sun, payload), LUMICE_OK);
  EXPECT_TRUE(payload.components.empty());
  EXPECT_NE(payload.text.find("Cancelled: partial search"), std::string::npos);
}
TEST(AnalyzeSession, ListRefreshReadsOneRealFrozenFrameAndDoesNotRepollItsGeneration) {
  // AnalysisPanelLogic's read cursor contract on the actual C frame path. Wait
  // for the recorded drain, not a scheduler sample or a stochastic row count.
  const char* json = R"({
    "crystal":[{"id":1,"type":"prism","shape":{"height":1.2}}],"filter":[],
    "scene":{"light_source":{"type":"sun","altitude":20,"spectrum":"D65"},
      "ray_num":100,"max_hits":7,"scattering":[{"prob":0,"entries":[{"crystal":1,"proportion":1}]}]},
    "render":[{"id":1,"lens":{"type":"fisheye_equal_area","fov":120},
      "resolution":[64,64],"view":{"elevation":20}}]})";
  LUMICE_Scene* raw_scene = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJson(json, &raw_scene), LUMICE_OK);
  std::unique_ptr<LUMICE_Scene, decltype(&LUMICE_SceneDestroy)> scene(raw_scene, LUMICE_SceneDestroy);
  const LUMICE_ServerConfig config{ 1, 17, 0 };
  std::unique_ptr<LUMICE_Server, decltype(&LUMICE_DestroyServer)> server(LUMICE_CreateServerEx(&config),
                                                                         LUMICE_DestroyServer);
  ASSERT_TRUE(server);
  vm::AnalysisList list;
  // The read-cursor contract uses full sky explicitly; the presenter now defaults to Point.
  list.SetRegion(vm::AnalysisRegion::kWholeSky);
  list.SetBudget(0.001f, false);
  const auto request = list.BuildRequest();
  ASSERT_EQ(LUMICE_StartRaypathAnalysis(server.get(), scene.get(), &request), LUMICE_OK);
  LUMICE_DrainResult drain{};
  do {
    if (LUMICE_GetDrainStatus(server.get(), &drain) != LUMICE_OK) {
      ADD_FAILURE() << "Could not read the consumer drain";
      return;
    }
    std::this_thread::yield();
  } while (drain.drained_epoch != drain.current_epoch);
  LUMICE_StopServer(server.get());
  LUMICE_ResultFrame* raw_frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server.get(), &raw_frame), LUMICE_OK);
  std::unique_ptr<LUMICE_ResultFrame, decltype(&LUMICE_ReleaseResultFrame)> frame(raw_frame, LUMICE_ReleaseResultFrame);
  auto payload = std::make_shared<vm::AnalysisListPayload>();
  ASSERT_EQ(LUMICE_FrameGetRaypathAnalysisInfo(frame.get(), 7, &payload->info), LUMICE_OK);
  ASSERT_EQ(payload->info.present, 1);
  ASSERT_TRUE(list.Adopt(payload));
  EXPECT_TRUE(list.EntriesNeedRefresh());
  ASSERT_TRUE(list.RefreshEntries(server.get()));
  EXPECT_FALSE(list.EntriesNeedRefresh());
  EXPECT_FALSE(list.RefreshEntries(server.get()));
  EXPECT_EQ(list.Payload()->entries.size(), static_cast<size_t>(payload->info.entry_count));
  std::vector<LUMICE_RaypathHistogramEntry> rows(static_cast<size_t>(payload->info.entry_count) + 1);
  ASSERT_EQ(LUMICE_FrameGetRaypathAnalysis(frame.get(), 7, rows.data(), payload->info.entry_count), LUMICE_OK);
  double expected_energy = payload->info.other_energy;
  for (int i = 0; i < payload->info.entry_count; ++i) {
    expected_energy += rows[i].energy;
  }
  EXPECT_DOUBLE_EQ(list.Display().display_total, expected_energy);
  EXPECT_NE(list.Csv("t").find("# total_rays: "), std::string::npos);
  list.SetReadSymmetry(0);
  ASSERT_TRUE(list.RefreshEntries(server.get()));
  EXPECT_EQ(list.Payload()->entries_symmetry, 0);
  EXPECT_FALSE(list.EntriesNeedRefresh());
}
TEST(AnalyzeSession, CollapsedSectionFramesOpticalSupportAndKeepsPeriodicNativeIdentity) {
  const auto make = [](std::initializer_list<int> invalid, double period, int witness) {
    vm::CollapsedSection section;
    section.curve.kind = LUMICE_ANALYZE_COLLAPSED_2D;
    section.curve.collapsed_fiber = true;
    section.curve.layer = vm::CurveLayer::kFiber;
    section.period = period;
    section.witness = witness;
    for (int i = 0; i <= 8; ++i) {
      LUMICE_AnalyzeNode node{};
      node.arclength = i * kPi / 4;
      node.param[0] = i;  // Native identity independent of display x.
      section.curve.nodes.push_back(node);
      vm::NodeDetails detail;
      detail.profile.emplace();
      detail.profile->context_valid = true;
      detail.profile->main.valid = std::find(invalid.begin(), invalid.end(), i) == invalid.end();
      detail.profile->main.area = i;
      section.profile.nodes.push_back(detail);
      section.throughput.push_back(i);
    }
    return section;
  };
  auto trimmed = make({ 0, 3, 8 }, 0, 6);
  vm::FrameCollapsedSection(trimmed);
  ASSERT_EQ(trimmed.curve.nodes.size(), 7u);
  EXPECT_DOUBLE_EQ(trimmed.curve.nodes.front().arclength, kPi / 4);
  EXPECT_DOUBLE_EQ(trimmed.curve.nodes.back().arclength, 7 * kPi / 4);
  EXPECT_FALSE(trimmed.profile.nodes[2].profile->main.valid);  // Never bridge an internal gap.
  EXPECT_EQ(trimmed.witness, 5);
  for (int witness : { 0, 8 }) {
    auto wrapped = make({ 2, 3, 4, 6 }, 2 * kPi, witness);
    vm::FrameCollapsedSection(wrapped);
    if (wrapped.curve.nodes.size() != 5u) {
      ADD_FAILURE() << "Wrong wrapped sample count";
      continue;
    }
    EXPECT_DOUBLE_EQ(wrapped.curve.nodes.front().arclength, 5 * kPi / 4);
    EXPECT_DOUBLE_EQ(wrapped.curve.nodes.back().arclength, 9 * kPi / 4);
    EXPECT_FALSE(wrapped.profile.nodes[1].profile->main.valid);
    EXPECT_EQ(wrapped.witness, 3);
    EXPECT_DOUBLE_EQ(wrapped.curve.nodes[3].param[0], witness);
    EXPECT_EQ(vm::CollapsedSectionCursor(wrapped, 0), 3);
    EXPECT_EQ(vm::CollapsedSectionCursor(wrapped, 2 * kPi), 3);
    EXPECT_EQ(vm::CollapsedSectionCursor(wrapped, -2 * kPi), 3);
    EXPECT_EQ(vm::CollapsedSectionCursor(wrapped, kPi / 4), 4);
    for (int i = 0; i < 5; ++i) {
      EXPECT_DOUBLE_EQ(wrapped.curve.nodes[i].param[0], wrapped.throughput[i]);
      EXPECT_DOUBLE_EQ(wrapped.profile.nodes[i].profile->main.area, wrapped.throughput[i]);
    }
  }
  // Same endpoint validity is insufficient without a native periodic domain.
  auto finite = make({ 2, 3, 4 }, 0, 0);
  vm::FrameCollapsedSection(finite);
  EXPECT_EQ(finite.curve.nodes.size(), 9u);
  EXPECT_EQ(vm::CollapsedSectionCursor(finite, -kPi / 4), 0);
  auto full = make({}, 2 * kPi, 8);
  vm::FrameCollapsedSection(full);
  EXPECT_EQ(full.curve.nodes.size(), 9u);
  EXPECT_EQ(full.witness, 8);
  EXPECT_TRUE(full.curve.coverage.closed);
  std::vector<vm::InspectorPlotSample> samples;
  for (int i = 0; i < 9; ++i) {
    samples.push_back(vm::InspectorSample(full.curve, full.profile, i, false, full.throughput[i]));
  }
  const auto layout = vm::MakeInspectorPlotLayout(full.curve, samples, full.witness);
  EXPECT_NEAR(layout.DisplayX(full.curve.nodes[layout.peak].arclength), kPi, 1e-12);
  EXPECT_EQ(vm::CollapsedSectionCursor(full, 2 * kPi), 8);
  EXPECT_EQ(vm::CollapsedSectionCursor(full, 0), 0);
  auto empty = make({ 0, 1, 2, 3, 4, 5, 6, 7, 8 }, 2 * kPi, -1);
  vm::FrameCollapsedSection(empty);
  EXPECT_EQ(empty.curve.nodes.size(), 9u);  // Diagnostic refusal remains inspectable.
}

TEST(AnalyzeSession, FiberFocusUsesWeightedMemberIntegralsThenComponentPowerNotNodeCount) {
  vm::PointPayload point;
  point.traces.members.resize(2);
  point.traces.members[1].multiplicity = 2;
  for (int i = 0; i < 3; ++i) {
    vm::Curve curve;
    curve.layer = vm::CurveLayer::kFiber;
    curve.member_index = i == 0 ? 0 : 1;
    curve.fiber_branch.emplace();
    curve.fiber_branch->component_index = i;
    curve.nodes.resize(i == 0 ? 100 : 2);
    point.traces.curves.push_back(curve);
    vm::FiberComponent component;
    component.member_index = curve.member_index;
    component.component_index = i;
    component.integral = i == 0 ? 5 : i == 1 ? 2 : 3;
    component.samples.resize(2);
    component.samples[1].product = 1;
    point.components.push_back(component);
  }
  auto focus = vm::RankFiberContributions(point);
  ASSERT_TRUE(focus.selection);
  EXPECT_EQ(focus.selection->curve, 2);  // Member 1's total 10 beats 5; component 3 beats 2.
  EXPECT_EQ(focus.selection->node, 1);
  EXPECT_EQ(focus.contributions[1], 10);
  point.components[2].skipped_segments = 1;
  focus = vm::RankFiberContributions(point);
  EXPECT_FALSE(focus.contributions[1]);  // No false percentage for a partial integral.
  ASSERT_TRUE(focus.selection);
  EXPECT_EQ(focus.selection->curve, 0);
  for (auto& component : point.components) {
    component.integral.reset();
  }
  focus = vm::RankFiberContributions(point);
  ASSERT_TRUE(focus.selection);
  EXPECT_EQ(focus.selection->curve, 0);  // Stable fallback, independent of node count.
}
}  // namespace
