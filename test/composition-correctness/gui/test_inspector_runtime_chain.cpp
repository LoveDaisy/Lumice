#include <gtest/gtest.h>

#include "gui/views/inspector_drawing.hpp"
#include "support/inspector_fixture.hpp"

namespace {
namespace gui = lumice::gui;
namespace vm = lumice::presenter;
namespace fixture = lumice::test;
using Kind = gui::InspectorEdit::Kind;

TEST(InspectorRuntimeChain, NativeCursorProfilesAndDisplayOnlyEditsKeepTheQueryIdentity) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().curves.empty()) << runtime.Status();
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto first = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[first.curve];
  ASSERT_GT(curve.nodes.size(), 2u);
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  ASSERT_TRUE(runtime.Snapshot().selected.profile);
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_EQ(runtime.Snapshot().selected.profile->wavelengths.size(), 2u);
  const auto raster = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(raster);
  EXPECT_TRUE(raster->pinned);
  EXPECT_EQ(raster->pixel_count, 0);

  const auto revision = runtime.Revision();
  for (auto layout : { gui::InspectorLayout::kCompact, gui::InspectorLayout::kWide, gui::InspectorLayout::kAuto }) {
    runtime.Apply(fixture::InspectorCommand(Kind::kLayout, static_cast<int>(layout)));
    runtime.Apply(fixture::InspectorCommand(Kind::kUpperTab, 1));
    runtime.Apply(fixture::InspectorCommand(Kind::kLowerTab, 1));
    runtime.Apply(fixture::InspectorCommand(Kind::kCanvas, 2));
    runtime.Apply(fixture::InspectorCommand(Kind::kMetric, 2));
    EXPECT_EQ(runtime.Revision(), revision);
    EXPECT_FALSE(runtime.Busy());
    if (!runtime.Model().Selection().arc) {
      ADD_FAILURE() << "Display-only edit lost the shared cursor";
      continue;
    }
    EXPECT_EQ(runtime.Model().Selection().arc->curve, first.curve);
    EXPECT_EQ(runtime.Model().Selection().arc->node, first.node);
  }
  auto layer = fixture::InspectorCommand(Kind::kLayer, static_cast<int>(curve.layer));
  layer.enabled = false;
  runtime.Apply(layer);
  EXPECT_FALSE(runtime.Model().LayerVisible(curve.layer));
  EXPECT_EQ(runtime.Revision(), revision);
  EXPECT_EQ(runtime.Model().Selection().arc->node, first.node);

  const int node = static_cast<int>(curve.nodes.size() / 2);
  const auto expected_sky =
      std::array<double, 3>{ curve.nodes[node].sky[0], curve.nodes[node].sky[1], curve.nodes[node].sky[2] };
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, first.curve, node));
  ASSERT_TRUE(runtime.Model().Selection().sky);
  EXPECT_EQ(*runtime.Model().Selection().sky, expected_sky);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, node);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  const auto after = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, first.curve, node));
  EXPECT_EQ(runtime.Revision(), after);  // stationary held scrub is not a new query
}

TEST(InspectorRuntimeChain, CancelReplaceAndResetNeverAdoptTheWithdrawnWorker) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism(true));
  const auto old_revision = runtime.Revision();
  runtime.Cancel();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Cancelled());
  EXPECT_GT(runtime.Revision(), old_revision);
  EXPECT_FALSE(runtime.Snapshot().raster.map.View());
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto prior_source = runtime.Model().Curves().members[0].source;
  runtime.Apply(fixture::InspectorCommand(Kind::kRetry));
  auto replacement = fixture::InspectorPrism();
  replacement.faces = { 1, 6, 2 };  // C13: a different literal path, not another label of 3-5
  runtime.Open(replacement);        // cancels + joins the old future before replacing inputs
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().members.empty());
  EXPECT_EQ(runtime.Model().Curves().members[0].faces, replacement.faces);
  EXPECT_NE(runtime.Model().Curves().members[0].source, prior_source);
  runtime.Reset();
  EXPECT_FALSE(runtime.Busy());
  EXPECT_FALSE(runtime.Model().Selection().sky);
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  EXPECT_TRUE(runtime.Snapshot().profiles.empty());
  EXPECT_TRUE(runtime.Snapshot().terrain.empty());
}

TEST(InspectorRuntimeChain, SameEffectiveSkeletonOverrideSurvivesInFlightCompletionWithoutChangingDensity) {
  gui::AnalyzeRuntime runtime;
  const auto input = fixture::InspectorPrism();
  runtime.Open(input);
  const auto family = runtime.Model().EffectiveSkeleton().family;
  const auto before = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(family)));
  EXPECT_TRUE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Revision(), before);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Input().law.latitude.type, input.law.latitude.type);
  EXPECT_EQ(runtime.Input().law.roll.spread, input.law.roll.spread);
  const auto selected = runtime.Model().Selection().arc;
  runtime.Apply(fixture::InspectorCommand(Kind::kFollow));
  EXPECT_FALSE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Revision(), before);
  ASSERT_TRUE(selected);
  EXPECT_EQ(runtime.Model().Selection().arc->node, selected->node);
  runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(vm::Skeleton::kRandom)));
  EXPECT_FALSE(runtime.Model().Selection().arc);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().Curves().point_query_required);
  EXPECT_EQ(runtime.Model().Curves().dimension, 3);
  EXPECT_TRUE(runtime.Model().Curves().curves.empty());
  const auto raster = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(raster);
  EXPECT_TRUE(raster->pinned);  // changing a reference manifold never unpins the true measure
}

TEST(InspectorRuntimeChain, ContinuousBandSumAndRankZeroRetainTheirPhysicalPayload) {
  gui::AnalyzeRuntime runtime;
  auto input = fixture::InspectorPrism(true);
  input.faces = { 1, 2 };  // C14 geometry with continuous axes: rank zero is NOT empty brightness.
  input.wavelength_indices.clear();
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto map = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(map) << runtime.Status();
  EXPECT_FALSE(map->pinned);
  EXPECT_FALSE(map->truncated);
  EXPECT_TRUE(map->rank_zero);
  EXPECT_GT(map->mass, 0);
  EXPECT_TRUE(std::isfinite(map->mass_error));
  ASSERT_GT(map->point_mass_pixel, -1);
  EXPECT_GT(map->brightness[map->point_mass_pixel], 0);
  const auto pixels = gui::InspectorSkyPixels();
  double mass = 0;
  for (int i = 0; i < map->pixel_count; ++i) {
    mass += map->brightness[i] * pixels[i].solid_angle;
  }
  EXPECT_NEAR(mass, map->mass, map->mass * 1e-12);
  EXPECT_FALSE(runtime.Model().Selection().arc);
}

TEST(InspectorRuntimeChain, StandaloneSkyAndHotSeedFibersKeepTheirOwnNativeSources) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto arc = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[arc.curve];
  const int middle = static_cast<int>(curve.nodes.size() / 2);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, arc.curve, middle));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto sky = *runtime.Model().Selection().sky;
  runtime.Apply(fixture::InspectorCommand(Kind::kFiber));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, arc.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, middle);
  const auto first_members = runtime.Model().Curves().members.size();
  EXPECT_GT(first_members, 1u);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.empty());
  ASSERT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info);
  EXPECT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info->hot_seed_admitted);

  runtime.Apply(fixture::InspectorCommand(Kind::kFiber));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Curves().members.size(), first_members);  // replacement, not accumulated old sources
  auto independent = fixture::InspectorCommand(Kind::kSkyPoint);
  independent.vector = sky;
  runtime.Apply(independent);  // independent even on a restricted reference skeleton
  EXPECT_TRUE(runtime.Snapshot().point.components.empty());
  EXPECT_TRUE(runtime.Snapshot().point.traces.members.empty());
  for (const auto& pending_curve : runtime.Model().Curves().curves) {
    EXPECT_NE(pending_curve.layer, vm::CurveLayer::kFiber);
  }
  EXPECT_FALSE(runtime.Model().Selection().arc);
  EXPECT_EQ(*runtime.Model().Selection().sky, sky);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Model().Selection().arc);
  EXPECT_FALSE(runtime.Snapshot().detail_selection);
  ASSERT_FALSE(runtime.Snapshot().point.traces.members.empty());
  ASSERT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.front().fiber_info->hot_seed_admitted);

  int fiber_index = -1;
  const auto& curves = runtime.Model().Curves().curves;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    if (curves[i].layer == vm::CurveLayer::kFiber && vm::InspectorCurveSelectable(curves[i])) {
      fiber_index = i;
      break;
    }
  }
  ASSERT_GE(fiber_index, 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, fiber_index, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->curve, fiber_index);
  EXPECT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_TRUE(runtime.Snapshot().selected.profile);
  const auto& fiber = runtime.Model().Curves().curves[fiber_index];
  ASSERT_TRUE(fiber.fiber_branch);
  ASSERT_TRUE(runtime.Model().Curves().members[fiber.member_index].source);
  const auto revision = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kLayout, static_cast<int>(gui::InspectorLayout::kCompact)));
  EXPECT_EQ(runtime.Revision(), revision);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, fiber_index);
}

TEST(InspectorRuntimeChain, SkyPickDuringInitialTraceAndOrthogonalTerrainBothSurvive) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto selection = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selection.curve];
  const auto& seed = curve.nodes[curve.nodes.size() / 2];
  const std::array<double, 3> sky{ seed.sky[0], seed.sky[1], seed.sky[2] };
  runtime.Open(fixture::InspectorPrism(true));
  auto pick = fixture::InspectorCommand(Kind::kSkyPoint);
  pick.vector = sky;
  runtime.Apply(pick);  // no base result yet: the pending trace must retain this sky intent
  const auto revision = runtime.Revision();
  auto terrain = fixture::InspectorCommand(Kind::kTerrain);
  terrain.enabled = true;
  runtime.Apply(terrain);
  EXPECT_EQ(runtime.Revision(), revision);  // terrain may not cancel the independent point request
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().Curves().point_query_required);
  EXPECT_FALSE(runtime.Model().Selection().arc);
  ASSERT_TRUE(runtime.Model().Selection().sky);
  EXPECT_EQ(*runtime.Model().Selection().sky, sky);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.empty());
  EXPECT_FALSE(runtime.Snapshot().terrain.empty());
  const auto map = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(map);
  EXPECT_FALSE(map->pinned);
  EXPECT_FALSE(map->truncated);
  EXPECT_EQ(map->pixel_count, gui::InspectorRaster::kWidth * gui::InspectorRaster::kHeight);
}

TEST(InspectorRuntimeChain, DrawingProjectionHasIndependentDirectionAndAreaAnchors) {
  EXPECT_FALSE(gui::InspectorIsWide(gui::InspectorLayout::kAuto, 1199));
  EXPECT_TRUE(gui::InspectorIsWide(gui::InspectorLayout::kAuto, 1200));
  EXPECT_TRUE(gui::InspectorIsWide(gui::InspectorLayout::kWide, 500));
  EXPECT_FALSE(gui::InspectorIsWide(gui::InspectorLayout::kCompact, 2000));
  const auto pixels = gui::InspectorSkyPixels();
  ASSERT_EQ(pixels.size(), gui::InspectorRaster::kWidth * gui::InspectorRaster::kHeight);
  double area = 0;
  for (const auto& pixel : pixels) {
    area += pixel.solid_angle;
    EXPECT_GT(pixel.solid_angle, 0);
    const auto& v = pixel.centre;
    EXPECT_NEAR(v[0] * v[0] + v[1] * v[1] + v[2] * v[2], 1, 1e-12);
  }
  EXPECT_NEAR(area, 4 * 3.14159265358979323846, 1e-11);
  const gui::components::CanvasRect rect{ ImVec2(10, 20), ImVec2(810, 420) };
  const double positive_x[]{ 1, 0, 0 }, positive_y[]{ 0, 1, 0 }, positive_z[]{ 0, 0, 1 };
  auto x = gui::views::SkyProject(rect, positive_x);
  EXPECT_FLOAT_EQ(x.x, 410);
  EXPECT_FLOAT_EQ(x.y, 220);
  auto y = gui::views::SkyProject(rect, positive_y);
  EXPECT_FLOAT_EQ(y.x, 610);
  EXPECT_FLOAT_EQ(y.y, 220);
  auto z = gui::views::SkyProject(rect, positive_z);
  EXPECT_FLOAT_EQ(z.y, 20);
  for (const auto& pixel : pixels) {
    const auto point = gui::views::SkyProject(rect, pixel.centre);
    const auto recovered = gui::views::SkyUnproject(rect, point);
    for (int i = 0; i < 3; ++i) {
      EXPECT_NEAR(recovered[i], pixel.centre[i], 1e-6);
    }
  }
}
}  // namespace
