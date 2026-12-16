#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include "presenter/lamp_scene_interaction.hpp"

namespace lumice::lamp_scene {
namespace {
constexpr Viewport kViewport{ 800, 600 };
Camera Side() {
  Camera c;
  c.view = View::kSide;
  c.vertical_span = 60;
  return c;
}
Vec2 Position(const Scene& s, const Camera& c, Object id) {
  for (const auto& h : Handles(s, c, kViewport)) {
    if (h.object == id) {
      return h.screen;
    }
  }
  ADD_FAILURE() << "Missing handle " << static_cast<int>(id);
  return {};
}
bool Has(const Scene& s, const Camera& c, Object id) {
  const auto handles = Handles(s, c, kViewport);
  return std::any_of(handles.begin(), handles.end(), [&](const Handle& h) { return h.object == id; });
}
void ExpectVector(Vec3 actual, Vec3 expected) {
  EXPECT_NEAR(actual.x, expected.x, 1e-10);
  EXPECT_NEAR(actual.y, expected.y, 1e-10);
  EXPECT_NEAR(actual.z, expected.z, 1e-10);
}
TEST(LampScene, VisibleShaftsAndCoincidentEyeLayerDotsHaveDistinctHits) {
  Scene s;
  s.layer_lower = s.layer_upper = s.eye_height;
  const auto c = Side();
  for (double scale : { 1.0, 1.5 }) {
    const auto handles = Handles(s, c, kViewport, scale);
    const auto lamp = Project(c, kViewport, Lamp(s));
    // Independent Side ruler: the two single-axis endpoints are 28 design pixels
    // right/up. Every point between the center and the endpoint remains actionable.
    for (int pixel = 0; pixel <= 28; ++pixel) {
      EXPECT_NE(Pick(handles, { lamp.x + pixel * scale, lamp.y }, 9 * scale), Object::kNone);
      EXPECT_NE(Pick(handles, { lamp.x, lamp.y - pixel * scale }, 9 * scale), Object::kNone);
    }
    for (const auto& h : handles) {
      EXPECT_EQ(Pick(handles, h.screen, 9 * scale), h.object);
      if (h.object != Object::kEye && h.object != Object::kLayerLower && h.object != Object::kLayerUpper)
        continue;
      Drag drag;
      EXPECT_TRUE(drag.Begin(s, c, kViewport, h.object, h.screen));
      const auto e = drag.End({ h.screen.x, h.screen.y - 10 });
      EXPECT_EQ(e.eye_height.has_value(), h.object == Object::kEye);
      EXPECT_EQ(e.layer_lower.has_value(), h.object == Object::kLayerLower);
      EXPECT_EQ(e.layer_upper.has_value(), h.object == Object::kLayerUpper);
      EXPECT_FALSE(e.lamp_height);
    }
  }
}
TEST(LampScene, OrbitNearPointFollowsPointerFromObliqueSideAndTop) {
  for (auto mode : { View::kOblique, View::kSide, View::kTop }) {
    Camera start;
    start.view = mode;
    // Physical near point, independent of the post-gesture yaw/pitch conversion.
    const auto f = CameraFrame(start);
    const auto point = start.target - f.forward * 10;
    const auto before = Project(start, kViewport, point);
    auto horizontal = start, vertical = start;
    Orbit(horizontal, { 1.0 / 6, 0 });
    Orbit(vertical, { 0, 1.0 / 6 });
    EXPECT_GT(Project(horizontal, kViewport, point).x, before.x);
    EXPECT_GT(Project(vertical, kViewport, point).y, before.y);
    if (mode != View::kOblique)
      EXPECT_NEAR(Project(horizontal, kViewport, point).y, before.y, 1e-10);
    EXPECT_NEAR(Project(vertical, kViewport, point).x, before.x, 1e-10);
    EXPECT_NEAR(Length(CameraFrame(horizontal).right), 1, 1e-12);
    EXPECT_NEAR(Dot(CameraFrame(horizontal).right, CameraFrame(horizontal).up), 0, 1e-12);
  }
}
TEST(LampScene, SideProjectionAndOffsetGrabHaveAnalyticCoordinates) {
  Scene s;
  Camera c = Side();
  // Independent orthographic ruler: 600/60=10 px/m, target=(10,0,5).
  const auto p = Project(c, kViewport, Lamp(s));
  EXPECT_DOUBLE_EQ(p.x, 500);
  EXPECT_DOUBLE_EQ(p.y, 290);
  const Vec2 press{ p.x + 5, p.y - 3 };
  EXPECT_EQ(Pick(s, c, kViewport, press), Object::kLamp);
  Drag drag;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, press));
  auto e = drag.Move(press);
  ASSERT_TRUE(e.lamp_x);
  ASSERT_TRUE(e.lamp_height);
  EXPECT_DOUBLE_EQ(*e.lamp_x, 20);
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  e = drag.Move({ press.x - 100, press.y });
  EXPECT_DOUBLE_EQ(*e.lamp_x, 10);
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  // Crossing another object cannot retarget an active drag.
  e = drag.Move(Project(c, kViewport, Eye(s)));
  EXPECT_EQ(e.object, Object::kLamp);
  EXPECT_FALSE(e.eye_height);
  e = drag.Cancel();
  EXPECT_TRUE(e.restore);
  EXPECT_DOUBLE_EQ(*e.lamp_x, 20);
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  EXPECT_FALSE(drag.Active());
  EXPECT_EQ(drag.Move(press).object, Object::kNone);
}
TEST(LampScene, CaptureReplaysAndReleaseLatchesTheSameFinalEdit) {
  Scene s;
  Camera c = Side();
  const auto p = Position(s, c, Object::kLamp);
  Drag first, second;
  ASSERT_TRUE(first.Begin(s, c, kViewport, Object::kLamp, p));
  ASSERT_TRUE(second.Begin(s, c, kViewport, Object::kLamp, p));
  first.Move({ p.x - 40, p.y - 50 });
  const auto a = first.End({ p.x - 100, p.y });
  const auto b = second.End({ p.x - 100, p.y });
  EXPECT_EQ(a.lamp_x, b.lamp_x);
  EXPECT_EQ(a.lamp_height, b.lamp_height);
  EXPECT_DOUBLE_EQ(*a.lamp_x, 10);
  EXPECT_FALSE(first.Active());
  EXPECT_FALSE(first.Cancel().restore);
}
TEST(LampScene, SingleAxisDominantAndHalfPlaneConstraints) {
  Scene s;
  Camera c = Side();
  const auto p = Position(s, c, Object::kLamp);
  Drag drag;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLampX, p));
  auto e = drag.End({ p.x - 400, p.y - 100 });
  EXPECT_DOUBLE_EQ(*e.lamp_x, 0);
  EXPECT_FALSE(e.lamp_height);
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, p, DragConstraint::kDominant));
  e = drag.Move({ p.x - 2, p.y - 1 });
  EXPECT_DOUBLE_EQ(*e.lamp_x, 20);
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  e = drag.Move({ p.x - 100, p.y - 10 });
  EXPECT_DOUBLE_EQ(*e.lamp_x, 10);
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  e = drag.End({ p.x - 100, p.y - 200 });
  EXPECT_DOUBLE_EQ(*e.lamp_height, 6);
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLampHeight, p));
  e = drag.End({ p.x + 100, p.y + 100 });
  EXPECT_FALSE(e.lamp_x);
  EXPECT_DOUBLE_EQ(*e.lamp_height, -4);
}
TEST(LampScene, TopAndNearDegenerateViewsDoNotInventHeight) {
  Scene s;
  Camera c = Side();
  c.view = View::kTop;
  EXPECT_FALSE(Has(s, c, Object::kLampHeight));
  EXPECT_FALSE(Has(s, c, Object::kEye));
  EXPECT_FALSE(Has(s, c, Object::kLayerLower));
  const auto p = Position(s, c, Object::kLamp);
  Drag drag;
  EXPECT_FALSE(drag.Begin(s, c, kViewport, Object::kLampHeight, p));
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, p));
  const auto e = drag.End({ p.x - 100, p.y - 250 });
  EXPECT_DOUBLE_EQ(*e.lamp_x, 10);
  EXPECT_FALSE(e.lamp_height);
  c.view = View::kOblique;
  c.yaw = -90;
  c.elevation = 89.999999;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, p));
  EXPECT_FALSE(drag.End({ p.x - 100, p.y - 250 }).lamp_height);
  c.yaw = 0;
  c.elevation = 0;  // Looking along x: only height is observable.
  EXPECT_FALSE(Has(s, c, Object::kLampX));
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, p));
  const auto z = drag.End({ p.x + 100, p.y - 10 });
  EXPECT_FALSE(z.lamp_x);
  EXPECT_DOUBLE_EQ(*z.lamp_height, 7);
}
TEST(LampScene, EyeLayersAndRangeUseMetresAndReturnOnlyTheirSemanticField) {
  Scene s;
  s.range = 12;
  Camera c = Side();
  for (auto id : { Object::kEye, Object::kLayerLower, Object::kLayerUpper, Object::kRange }) {
    const auto p = Position(s, c, id);
    EXPECT_EQ(Pick(s, c, kViewport, p, 1), id);
    Drag drag;
    EXPECT_TRUE(drag.Begin(s, c, kViewport, id, p));
    const auto e = drag.Move({ p.x + 20, p.y - 40 });
    if (id == Object::kEye) {
      EXPECT_NEAR(*e.eye_height, 5.6, 1e-12);
    }
    if (id == Object::kLayerLower) {
      EXPECT_DOUBLE_EQ(*e.layer_lower, 4);
    }
    if (id == Object::kLayerUpper) {
      EXPECT_DOUBLE_EQ(*e.layer_upper, 34);
    }
    if (id == Object::kRange) {
      EXPECT_DOUBLE_EQ(*e.range, 14);
    }
    EXPECT_FALSE(e.lamp_x);
    EXPECT_FALSE(e.lamp_height);
    EXPECT_TRUE(drag.Cancel().restore);
  }
  EXPECT_DOUBLE_EQ(s.lamp_height, 6);
  EXPECT_DOUBLE_EQ(*s.layer_lower, 0);
}
TEST(LampScene, BeamHasIndependentPositiveYTruthAndPoleConvention) {
  Scene s;
  s.beam_enabled = true;
  s.tilt = 90;
  s.azimuth = 90;
  ExpectVector(BeamDirection(s), { 0, 1, 0 });
  const auto a = BeamAngles({ 0, 1, 0 }, 0);
  EXPECT_DOUBLE_EQ(a.x, 90);
  EXPECT_DOUBLE_EQ(a.y, 90);
  s.tilt = 0;
  ExpectVector(BeamDirection(s), { 0, 0, -1 });
  s.tilt = 180;
  ExpectVector(BeamDirection(s), { 0, 0, 1 });
  EXPECT_DOUBLE_EQ(BeamAngles({ 0, 0, 1 }, 123).y, 123);
  s.lamp_x = 0;
  s.lamp_radius = 0;
  EXPECT_TRUE(BuildGeometry(s).valid);
  ExpectVector(BeamDirection(s), { 0, 0, 1 });
}
TEST(LampScene, BeamAxisSideInverseAndTopAzimuthAreCapturedWithoutSnap) {
  Scene s;
  s.beam_enabled = true;
  s.tilt = 45;
  Camera c = Side();
  Drag drag;
  auto p = Position(s, c, Object::kBeamAxis);
  EXPECT_EQ(Pick(s, c, kViewport, p, 1), Object::kBeamAxis);
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamAxis, { p.x + 3, p.y - 2 }));
  EXPECT_NEAR(*drag.Move({ p.x + 3, p.y - 2 }).tilt, 45, 1e-12);
  const double length = DisplayExtent(s) * 0.65;
  const auto q = Project(c, kViewport, Lamp(s) + Vec3{ -1, 0, 0 } * length);
  auto e = drag.End({ q.x + 3, q.y - 2 });
  EXPECT_NEAR(*e.tilt, 90, 1e-10);
  EXPECT_NEAR(*e.azimuth, 0, 1e-10);
  c.view = View::kTop;
  s.tilt = 60;
  s.azimuth = 0;
  p = Position(s, c, Object::kBeamAxis);
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamAxis, p));
  const auto y = Project(c, kViewport, Lamp(s) + Vec3{ 0, std::sqrt(3.0) * 0.5, -0.5 } * length);
  e = drag.Move(y);
  EXPECT_DOUBLE_EQ(*e.tilt, 60);
  EXPECT_NEAR(*e.azimuth, 90, 1e-10);
  EXPECT_DOUBLE_EQ(*drag.Cancel().azimuth, 0);
  s.tilt = 0;
  EXPECT_FALSE(Has(s, c, Object::kBeamAxis));
}
TEST(LampScene, BeamWidthPickSolveAndCancelAreAngularNotLinear) {
  Scene s;
  s.beam_enabled = true;
  s.tilt = 0;
  s.half_angle = 20;
  Camera c = Side();
  const auto p = Position(s, c, Object::kBeamWidth);
  EXPECT_EQ(Pick(s, c, kViewport, p, 1), Object::kBeamWidth);
  Drag drag;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamWidth, { p.x + 4, p.y + 3 }));
  EXPECT_NEAR(*drag.Move({ p.x + 4, p.y + 3 }).half_angle, 20, 1e-10);
  // Downward axis, transverse +x: the known 60-degree edge is (sqrt(3)/2,0,-1/2).
  const auto q = Project(c, kViewport, Lamp(s) + Vec3{ std::sqrt(3.0) / 2, 0, -0.5 } * (DisplayExtent(s) * 0.65));
  EXPECT_NEAR(*drag.Move({ q.x + 4, q.y + 3 }).half_angle, 60, 1e-8);
  EXPECT_DOUBLE_EQ(*drag.Cancel().half_angle, 20);
}
TEST(LampScene, BeamWidthPreservesLegalAnglesBeyondMillidegreeDisplayResolution) {
  auto solve = [](double initial, double requested) {
    Scene s;
    s.beam_enabled = true;
    s.half_angle = initial;
    Camera c = Side();
    const auto p = Position(s, c, Object::kBeamWidth);
    const double a = requested * std::acos(-1.0) / 180;
    const auto q = Project(c, kViewport, Lamp(s) + Vec3{ std::sin(a), 0, -std::cos(a) } * (DisplayExtent(s) * 0.65));
    Drag drag;
    ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamWidth, p));
    const auto e = drag.End(q);
    ASSERT_TRUE(e.half_angle);
    EXPECT_NEAR(*e.half_angle, requested, 1e-8);
  };
  solve(20, 0.0002);
  solve(160, 179.9998);
}
TEST(LampScene, CenterAxisClipsAtAnalyticSlabAndSphereCrossings) {
  Scene s;
  s.lamp_x = 0;
  s.lamp_height = 10;
  s.eye_height = 1;
  s.beam_enabled = true;
  s.layer_lower = 2;
  s.layer_upper = 8;
  s.range = 5;
  const auto g = BuildGeometry(s);
  std::vector<Stroke> axis;
  for (const auto& stroke : g.strokes) {
    if (stroke.object == Object::kBeamAxis) {
      axis.push_back(stroke);
    }
  }
  ASSERT_EQ(axis.size(), 5u);
  EXPECT_DOUBLE_EQ(axis[0].points.back().z, 8);
  EXPECT_FALSE(axis[0].inside_layer);
  EXPECT_DOUBLE_EQ(axis[1].points.back().z, 6);
  EXPECT_TRUE(axis[1].inside_layer);
  EXPECT_FALSE(axis[1].inside_range);
  EXPECT_DOUBLE_EQ(axis[2].points.back().z, 2);
  EXPECT_TRUE(axis[2].inside_layer);
  EXPECT_TRUE(axis[2].inside_range);
  EXPECT_DOUBLE_EQ(axis[3].points.back().z, -4);
  EXPECT_FALSE(axis[3].inside_layer);
  EXPECT_TRUE(axis[3].inside_range);
  EXPECT_FALSE(axis[4].inside_range);
}
TEST(LampScene, ConeRimAndGeneratorsUseTheSamePhysicalClippingAsItsAxis) {
  Scene s;
  s.lamp_radius = 0;
  s.lamp_x = 0;
  s.lamp_height = 10;
  s.eye_height = 0;
  s.beam_enabled = true;
  s.half_angle = 60;
  s.layer_lower = 2;
  s.layer_upper = 8;
  s.range = 5;
  const auto g = BuildGeometry(s);
  std::vector<Stroke> generator;
  int rim_count = 0;
  for (const auto& stroke : g.strokes) {
    if (stroke.object != Object::kBeamWidth) {
      continue;
    }
    if (stroke.part == 1) {
      generator.push_back(stroke);
    }
    if (stroke.part == 0) {
      ++rim_count;
      // Rim z=10-6.5*cos(60)=6.75: inside the slab, outside the radius-5 sphere.
      EXPECT_TRUE(stroke.inside_layer);
      EXPECT_FALSE(stroke.inside_range);
      EXPECT_NEAR(stroke.points.front().z, 6.75, 1e-10);
    }
  }
  EXPECT_EQ(rim_count, 64);
  ASSERT_EQ(generator.size(), 2u);
  EXPECT_NEAR(generator[0].points.back().z, 8, 1e-10);
  EXPECT_FALSE(generator[0].inside_layer);
  EXPECT_TRUE(generator[1].inside_layer);
  EXPECT_FALSE(generator[0].inside_range);
  EXPECT_FALSE(generator[1].inside_range);
}
TEST(LampScene, HorizontalTangentAndInvertedLayerRemainExplicit) {
  Scene s;
  s.lamp_x = 10;
  s.lamp_height = 5;
  s.eye_height = 0;
  s.range = 5;
  s.beam_enabled = true;
  s.tilt = 90;
  s.layer_lower = 6;
  s.layer_upper = 4;
  const auto g = BuildGeometry(s);
  EXPECT_TRUE(g.valid);
  for (const auto& stroke : g.strokes) {
    for (const auto& p : stroke.points) {
      EXPECT_TRUE(std::isfinite(p.x + p.y + p.z));
    }
    if (stroke.object == Object::kBeamAxis) {
      EXPECT_FALSE(stroke.inside_layer);
    }
  }
}
TEST(LampScene, UnlimitedFitAndCameraOperationsNeverProducePhysicalEdits) {
  Scene s;
  s.layer_lower.reset();
  s.layer_upper.reset();
  s.range = 0;
  s.lamp_radius = 0;
  s.lamp_x = 0;
  const auto g = BuildGeometry(s);
  ASSERT_TRUE(g.valid);
  Camera c;
  Fit(c, kViewport, g);
  EXPECT_TRUE(Valid(c, kViewport));
  for (const auto& stroke : g.strokes) {
    for (const auto& p : stroke.points) {
      const auto q = Project(c, kViewport, p);
      EXPECT_GE(q.x, 0);
      EXPECT_LE(q.x, 800);
      EXPECT_GE(q.y, 0);
      EXPECT_LE(q.y, 600);
    }
  }
  const Vec2 cursor{ 137, 426 };
  const auto anchor = Unproject(c, kViewport, cursor);
  Zoom(c, kViewport, cursor, 2);
  ExpectVector(Unproject(c, kViewport, cursor), anchor);
  const auto before = Project(c, kViewport, Lamp(s));
  Pan(c, kViewport, { 20, -30 });
  const auto after = Project(c, kViewport, Lamp(s));
  EXPECT_NEAR(after.x - before.x, 20, 1e-10);
  EXPECT_NEAR(after.y - before.y, -30, 1e-10);
  SetView(c, View::kTop);
  Orbit(c, { 12, -5 });
  EXPECT_EQ(c.view, View::kOblique);
  Reset(c, kViewport, g);
  EXPECT_EQ(c.yaw, Camera{}.yaw);
  EXPECT_DOUBLE_EQ(s.range, 0);
  EXPECT_FALSE(s.layer_upper);
  EXPECT_FALSE(s.layer_lower);
}
TEST(LampScene, ObliqueLampSolveUsesTheWorldHalfPlaneAndFrozenCamera) {
  Scene s;
  Camera c;
  c.vertical_span = 60;
  const auto p = Project(c, kViewport, Lamp(s));
  const auto q = Project(c, kViewport, { 10, 0, -3 });
  Drag drag;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, p));
  Orbit(c, { 20, 10 });  // Host view changes cannot change a captured constraint.
  const auto e = drag.End(q);
  EXPECT_NEAR(*e.lamp_x, 10, 1e-10);
  EXPECT_NEAR(*e.lamp_height, -3, 1e-10);
}
TEST(LampScene, TopWidthSolverHidesItsSingularityAndPreservesAngleWinding) {
  Scene s;
  s.beam_enabled = true;
  s.half_angle = 20;
  Camera c = Side();
  c.view = View::kTop;
  const auto p = Position(s, c, Object::kBeamWidth);
  Drag drag;
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamWidth, p));
  const double angle = 40 * std::acos(-1.0) / 180;
  const auto q =
      Project(c, kViewport, Lamp(s) + Vec3{ 0, std::sin(angle), -std::cos(angle) } * (DisplayExtent(s) * 0.65));
  EXPECT_NEAR(*drag.End(q).half_angle, 40, 1e-8);
  s.half_angle = 90;
  EXPECT_FALSE(Has(s, c, Object::kBeamWidth));
  s.tilt = 60;
  s.azimuth = 720;
  const auto axis = Position(s, c, Object::kBeamAxis);
  ASSERT_TRUE(drag.Begin(s, c, kViewport, Object::kBeamAxis, axis));
  EXPECT_DOUBLE_EQ(*drag.Move(axis).azimuth, 720);
  EXPECT_GT(*drag.End({ axis.x, axis.y - 1 }).azimuth, 720);
}
TEST(LampScene, PointLampAndGeometryIdentitiesSurviveViewChanges) {
  Scene s;
  s.lamp_x = 0;
  s.lamp_radius = 0;
  s.layer_lower = -10;
  const auto g = BuildGeometry(s);
  ASSERT_EQ(g.markers.size(), 2u);
  EXPECT_EQ(g.markers[0].object, Object::kLamp);
  EXPECT_DOUBLE_EQ(g.markers[0].radius, 0);
  ExpectVector(g.markers[0].position, { 0, 0, 6 });
  Camera c;
  SetView(c, View::kTop);
  Fit(c, kViewport, g);
  const auto again = BuildGeometry(s);
  ASSERT_EQ(g.strokes.size(), again.strokes.size());
  for (size_t i = 0; i < g.strokes.size(); ++i) {
    EXPECT_EQ(g.strokes[i].object, again.strokes[i].object);
    EXPECT_EQ(g.strokes[i].part, again.strokes[i].part);
  }
  EXPECT_TRUE(Has(s, c, Object::kLamp));
}
TEST(LampScene, InvalidInputsDoNotStartGesturesOrYieldInvalidGeometry) {
  Scene s;
  Camera c = Side();
  Drag drag;
  EXPECT_FALSE(drag.Begin(s, c, { 0, 600 }, Object::kLamp, {}));
  s.lamp_x = -1;
  EXPECT_FALSE(BuildGeometry(s).valid);
  s.lamp_x = 0;
  s.lamp_radius = std::numeric_limits<double>::quiet_NaN();
  EXPECT_TRUE(Handles(s, c, kViewport).empty());
  s.lamp_radius = 0;
  s.beam_enabled = true;
  s.half_angle = 180;
  EXPECT_FALSE(Valid(s));
  s.half_angle = 20;
  EXPECT_TRUE(drag.Begin(s, c, kViewport, Object::kLamp, {}));
  EXPECT_EQ(drag.Move({ std::numeric_limits<double>::infinity(), 0 }).object, Object::kNone);
  EXPECT_TRUE(drag.Cancel().restore);
}
}  // namespace
}  // namespace lumice::lamp_scene
