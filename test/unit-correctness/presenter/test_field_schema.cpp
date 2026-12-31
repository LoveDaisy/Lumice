#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "presenter/config_summary_presenter.hpp"
#include "presenter/field_schema.hpp"
#include "util/compact_number.hpp"
#include "util/slider_mapping.hpp"

namespace lumice::gui {
TEST(FieldSchema, RegisteredLeavesHaveTypedSlotsAndFiniteDomains) {
  SceneDocument scene;
  const auto keys = RegisteredFieldEditorKeyPaths();
  ASSERT_GT(keys.size(), 50u);
  for (const auto& key : keys) {
    SCOPED_TRACE(key);
    const auto* field = FindFieldSchema(key);
    if (field == nullptr) {
      ADD_FAILURE() << "Registered key has no schema entry";
      continue;
    }
    const auto constraint = SchemaConstraintFor(key, scene);
    if (constraint.has_numeric_domain) {
      EXPECT_TRUE(std::isfinite(constraint.min_value));
      EXPECT_TRUE(std::isfinite(constraint.max_value));
      EXPECT_LT(constraint.min_value, constraint.max_value);
      EXPECT_NE(constraint.fmt, nullptr);
    }
    if (field->control != FieldControl::kPrimitive)
      continue;
    switch (field->kind) {
      case FieldEditorKind::kFloatSlider:
        EXPECT_TRUE(field->float_slot || (field->read_float && field->edit_float));
        break;
      case FieldEditorKind::kIntSlider:
        EXPECT_TRUE(field->int_slot);
        break;
      case FieldEditorKind::kCheckbox:
        EXPECT_TRUE(field->bool_slot);
        break;
      case FieldEditorKind::kColor:
        EXPECT_TRUE(field->color_slot);
        break;
      case FieldEditorKind::kCombo:
        EXPECT_TRUE(field->int_slot);
        EXPECT_GT(field->choice_count, 0);
        break;
      case FieldEditorKind::kListEditor:
        FAIL() << key;
        break;
    }
  }
  EXPECT_EQ(FindFieldSchema("renderer.ray_color"), nullptr);
  EXPECT_EQ(LabelFor("unknown"), nullptr);
  EXPECT_STREQ(LabelFor("sun.altitude"), "Altitude");
  EXPECT_EQ(PanelLabel("sun.altitude", "probe"), "Altitude##probe");
}
TEST(FieldSchema, DynamicGatesDistinguishDisabledAndInactive) {
  SceneDocument scene;
  auto constraint = SchemaConstraintFor("sun.diameter", scene);
  EXPECT_EQ(constraint.min_value, 0);
  EXPECT_EQ(constraint.max_value, 5);
  scene.renderer.lens_type = kLensTypeGlobe;
  EXPECT_FALSE(SchemaConstraintFor("renderer.roll", scene).enabled);
  EXPECT_EQ(SchemaConstraintFor("renderer.elevation", scene).max_value, 89);
  scene.sim.infinite = true;
  EXPECT_FALSE(SchemaConstraintFor("sim.ray_num_millions", scene).enabled);
  scene.bg_show = true;
  EXPECT_FALSE(SchemaConstraintFor("bg_alpha", scene, false).enabled);
  EXPECT_TRUE(SchemaConstraintFor("bg_alpha", scene, true).enabled);
  scene.bg_show = false;
  EXPECT_FALSE(SchemaConstraintFor("bg_alpha", scene, true).enabled);
  scene.renderer.tone = 1;
  EXPECT_FALSE(SchemaConstraintFor("overlay_grid_color", scene).enabled);
  constraint = SchemaConstraintFor("renderer.background", scene);
  EXPECT_TRUE(constraint.enabled);
  EXPECT_NE(constraint.inactive_note, nullptr);
  EXPECT_NE(SchemaConstraintFor("bg_alpha", scene, true).disabled_reason, nullptr);
}
TEST(FieldSchema, LampGroundEditsKeepTheIndependentWorldCoordinateAndRetainedBounds) {
  SceneDocument scene;
  scene.use_lamp = true;
  const auto edit = [&](const char* key, float value) { return FindFieldSchema(key)->EditFloat(scene, value); };
  ASSERT_TRUE(edit("lamp.height", 6));
  ASSERT_TRUE(edit("lamp.ground_distance", 20));
  EXPECT_NEAR(scene.lamp.distance, 20.4782811779, 2e-6);
  EXPECT_NEAR(scene.lamp.altitude, 12.4074185274, 2e-6);
  EXPECT_FLOAT_EQ(scene.lamp.eye_height, 1.6f);
  ASSERT_TRUE(edit("lamp.ground_distance", 10));
  EXPECT_NEAR(ReadLampGroundCoordinates(scene.lamp).height, 6, 2e-6);
  EXPECT_NEAR(scene.lamp.distance, 10.925200226998, 2e-6);
  EXPECT_NEAR(scene.lamp.altitude, 23.7494944929, 3e-6);
  ASSERT_TRUE(edit("lamp.eye_height", 2));
  const auto ground = ReadLampGroundCoordinates(scene.lamp);
  EXPECT_NEAR(ground.distance, 10, 2e-6);
  EXPECT_NEAR(ground.height, 6, 2e-6);
  EXPECT_NEAR(ground.lower_height, 0, 1e-6);
  EXPECT_NEAR(ground.upper_height, 30, 2e-6);  // Disabled upper bound also stays in the world.
  EXPECT_FALSE(scene.lamp.has_z_max);
  EXPECT_FLOAT_EQ(scene.lamp.z_min, -2);
  EXPECT_FLOAT_EQ(scene.lamp.z_max, 28);
  const float distance = scene.lamp.distance;
  ASSERT_TRUE(edit("lamp.altitude", -90));
  EXPECT_FLOAT_EQ(scene.lamp.distance, distance);
  EXPECT_EQ(ReadLampGroundCoordinates(scene.lamp).distance, 0);
  ASSERT_TRUE(edit("lamp.distance", 50));
  EXPECT_FLOAT_EQ(scene.lamp.altitude, -90);
  EXPECT_NEAR(ReadLampGroundCoordinates(scene.lamp).height, -48, 1e-6);
  ASSERT_TRUE(edit("lamp.height", -6));
  EXPECT_NEAR(ReadLampGroundCoordinates(scene.lamp).height, -6, 1e-6);
  EXPECT_EQ(ReadLampGroundCoordinates(scene.lamp).distance, 0);
}
TEST(FieldSchema, LampMediumNoticeIsAdvisoryAndRespectsDirectionalReach) {
  SceneDocument scene;
  scene.use_lamp = true;
  EXPECT_EQ(LampMediumNotice(scene), nullptr);  // Fresh GUI attenuation remains 1 /km.
  scene.lamp.extinction_per_km = 0;
  const auto check = [&](bool expected) {
    const auto before = scene.lamp;
    const char* notice = LampMediumNotice(scene);
    EXPECT_EQ(notice != nullptr, expected);
    const auto range = SchemaConstraintFor("lamp.range", scene);
    const auto extinction = SchemaConstraintFor("lamp.extinction_per_km", scene);
    EXPECT_TRUE(range.enabled);
    EXPECT_TRUE(extinction.enabled);
    EXPECT_EQ(range.inactive_note, notice);
    EXPECT_EQ(extinction.inactive_note, notice);
    EXPECT_EQ(scene.lamp, before);
  };
  for (const auto bounds : { 0, 1, 2, 3 }) {
    scene.lamp.has_z_min = (bounds & 1) != 0;
    scene.lamp.has_z_max = (bounds & 2) != 0;
    check(bounds != 3);
  }
  scene.lamp.z_min = 30;
  scene.lamp.z_max = 20;
  EXPECT_STREQ(LampMediumNotice(scene),
               "Invalid layer order: lower height exceeds upper height. Values kept; correct before Run.");
  EXPECT_EQ(SchemaConstraintFor("lamp.range", scene).inactive_note, LampMediumNotice(scene));
  scene.lamp.has_z_max = false;
  scene.lamp.range = 100;
  check(false);
  scene.lamp.range = std::numeric_limits<float>::denorm_min();
  check(false);
  scene.lamp.range = 0;
  scene.lamp.extinction_per_km = std::numeric_limits<float>::denorm_min();
  check(false);  // Positive attenuation is not treated as zero by an arbitrary epsilon.
  scene.lamp.extinction_per_km = 0;
  scene.lamp.beam_enabled = true;
  scene.lamp.beam_half_angle = 70;
  scene.lamp.beam_tilt = 0;
  check(false);  // Strict down cone plus lower plane bounds the illuminated volume.
  scene.lamp.beam_azimuth = 137;
  scene.lamp.radius = 0;
  check(false);
  scene.lamp.beam_half_angle = 90;
  check(true);  // Tangency is conservative; nearly horizontal rays can reach far away.
  scene.lamp.beam_half_angle = 70;
  scene.lamp.beam_tilt = 180;
  check(true);
  scene.lamp.has_z_min = false;
  scene.lamp.has_z_max = true;
  check(false);  // Strict up cone plus upper plane.
  scene.lamp.beam_tilt = 90;
  check(true);
  scene.lamp.has_z_max = false;
  scene.lamp.beam_tilt = 0;
  check(true);  // A beam alone imposes no distance cutoff.
  scene.use_lamp = false;
  EXPECT_EQ(LampMediumNotice(scene), nullptr);
  EXPECT_FALSE(SchemaConstraintFor("lamp.range", scene).enabled);
  EXPECT_EQ(SchemaConstraintFor("lamp.range", scene).inactive_note, nullptr);
}

TEST(FieldSchema, LampPolesPointSourceInvalidAndReadOnlyRoundTrips) {
  SceneDocument scene;
  scene.use_lamp = true;
  scene.lamp.radius = 0;
  for (float altitude : { -90.0f, 0.0f, 90.0f }) {
    scene.lamp.altitude = altitude;
    const auto before = scene.lamp;
    for (int i = 0; i < 100; ++i) {
      for (const char* key : { "lamp.height", "lamp.ground_distance", "lamp.eye_height", "lamp.z_min", "lamp.z_max",
                               "lamp.altitude", "lamp.distance" }) {
        const auto* field = FindFieldSchema(key);
        EXPECT_FALSE(field->EditFloat(scene, field->ReadFloat(scene)));
        EXPECT_FALSE(SchemaConstraintFor(key, scene).input_only);
        EXPECT_TRUE(SchemaConstraintFor(key, scene).slider_domain.has_value());
      }
    }
    EXPECT_EQ(scene.lamp, before);
    EXPECT_FLOAT_EQ(scene.lamp.z_max, before.z_max);
  }
  const auto before = scene.lamp;
  for (double invalid : { std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::max() }) {
    EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kHeight, invalid));
    EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kEyeHeight, invalid));
  }
  EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kGroundDistance, -1));
  EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kAltitude, 91));
  EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kEyeDistance, -1));
  EXPECT_EQ(scene.lamp, before);
  EXPECT_FALSE(EditLampCoordinate(scene.lamp, LampCoordinate::kGroundDistance, 0));
  EXPECT_EQ(ReadLampGroundCoordinates(scene.lamp).distance, 0);
  EXPECT_TRUE(EditLampCoordinate(scene.lamp, LampCoordinate::kHeight, scene.lamp.eye_height));
  EXPECT_FLOAT_EQ(scene.lamp.distance, 0);  // Conflict is retained and warned, never repaired.
  EXPECT_FLOAT_EQ(scene.lamp.radius, 0);
}
TEST(FieldSchema, LampFollowOwnsDirectionAndTracksCanonicalCoordinateEdits) {
  SceneDocument scene;
  scene.use_lamp = true;
  scene.lamp.beam_enabled = true;
  EXPECT_TRUE(FindFieldSchema("lamp.aim_at_observer")->EditBool(scene, true));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 78);
  EXPECT_FLOAT_EQ(scene.lamp.beam_azimuth, 0);
  EXPECT_FALSE(SchemaConstraintFor("lamp.beam_tilt", scene).enabled);
  EXPECT_TRUE(FindFieldSchema("lamp.altitude")->EditFloat(scene, 30));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 60);
  EXPECT_TRUE(FindFieldSchema("lamp.aim_at_observer")->EditBool(scene, false));
  EXPECT_TRUE(FindFieldSchema("lamp.altitude")->EditFloat(scene, 40));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 0);
  EXPECT_FLOAT_EQ(scene.lamp.beam_azimuth, 0);
  const auto c = SchemaConstraintFor("lamp.distance", scene);
  ASSERT_TRUE(c.slider_domain);
  EXPECT_EQ(c.slider_domain->second, 2000);
  EXPECT_GT(c.max_value, 1e30);
  EXPECT_TRUE(FindFieldSchema("lamp.distance")->EditFloat(scene, 2000));
  EXPECT_FLOAT_EQ(scene.lamp.distance, 2000);
}
TEST(FieldSchema, LampOmniRejectsFollowEditsAndPresetsRespectDirectionOwnership) {
  SceneDocument scene;
  scene.use_lamp = true;
  const auto* aim = FindFieldSchema("lamp.aim_at_observer");
  EXPECT_FALSE(SchemaConstraintFor("lamp.aim_at_observer", scene).enabled);
  EXPECT_FALSE(aim->EditBool(scene, true));
  scene.lamp.beam_enabled = true;
  scene.lamp.beam_half_angle = 37.12345f;
  EXPECT_TRUE(aim->EditBool(scene, true));
  EXPECT_TRUE(FindFieldSchema("lamp.height")->EditFloat(scene, 6));
  const auto following = scene.lamp;
  scene.lamp.beam_enabled = false;
  EXPECT_FALSE(aim->EditBool(scene, false));
  EXPECT_TRUE(scene.lamp.aim_at_observer);
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, following.beam_tilt);
  EXPECT_FALSE(ApplyLampBeamPreset(scene, "down"));
  EXPECT_TRUE(ApplyLampBeamPreset(scene, "spot"));
  EXPECT_TRUE(scene.lamp.beam_enabled);
  EXPECT_TRUE(scene.lamp.aim_at_observer);
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, following.beam_tilt);
  scene.use_lamp = false;
  EXPECT_FALSE(aim->EditBool(scene, false));
  EXPECT_FALSE(ApplyLampBeamPreset(scene, "spot"));
  scene.use_lamp = true;
  const auto position = ReadLampGroundCoordinates(scene.lamp);
  EXPECT_TRUE(aim->EditBool(scene, false));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 0);
  EXPECT_FLOAT_EQ(scene.lamp.beam_azimuth, 0);
  EXPECT_FLOAT_EQ(scene.lamp.beam_half_angle, 20);
  EXPECT_EQ(ReadLampGroundCoordinates(scene.lamp).distance, position.distance);
  EXPECT_FALSE(aim->EditBool(scene, false));
  EXPECT_TRUE(ApplyLampBeamPreset(scene, "up"));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 180);
  EXPECT_TRUE(ApplyLampBeamPreset(scene, "street"));
  EXPECT_FLOAT_EQ(scene.lamp.beam_tilt, 0);
  EXPECT_FLOAT_EQ(scene.lamp.beam_half_angle, 70);
}
TEST(FieldSchema, LampCompactPresentationDoesNotReplaceIdentityOrPhysicalDomain) {
  SceneDocument scene;
  scene.use_lamp = true;
  EXPECT_STREQ(LabelFor("lamp.ground_distance"), "Ground distance (m)");
  EXPECT_STREQ(LabelFor("lamp.distance"), "Eye distance (m)");
  EXPECT_STRNE(FindFieldSchema("lamp.ground_distance")->panel_label, FindFieldSchema("lamp.distance")->panel_label);
  const auto radius = SchemaConstraintFor("lamp.radius", scene);
  EXPECT_EQ(radius.scale, SliderScale::kSqrt);
  EXPECT_TRUE(radius.compact_exact);
  EXPECT_STREQ(radius.compact_format, "%.3g");
  EXPECT_EQ(SchemaConstraintFor("lamp.distance", scene).compact_format, nullptr);
  EXPECT_FLOAT_EQ(radius.slider_domain->second, 1);
  EXPECT_GT(radius.max_value, 2000);
  EXPECT_EQ(FormatCompactNumber(12.3456), "12.35");
  EXPECT_EQ(FormatCompactNumber(-0.0), "0.00");
  EXPECT_EQ(FormatCompactNumber(0.001), "0.001");
  EXPECT_EQ(FormatCompactNumber(-0.00001), "-1e-05");
  EXPECT_EQ(FormatCompactNumber(2000), "2000.00");
}
TEST(ConfigSummaryPresenter, EmptyDocumentSettingsAndClipboardAreLive) {
  SceneDocument scene;
  const auto before = BuildConfigSummary(scene);
  ASSERT_FALSE(before.settings.empty());
  EXPECT_GT(CountConfigSummaryFields(before), 0);
  const auto text = FormatConfigSummaryAsText(before);
  EXPECT_NE(text.find("Altitude"), std::string::npos);
  EXPECT_NE(text.find(before.version), std::string::npos);
  EXPECT_FALSE(DistributionLegend().empty());
  scene.sun.altitude = 37;
  const auto after = FormatConfigSummaryAsText(BuildConfigSummary(scene));
  EXPECT_NE(after, text);
  EXPECT_NE(after.find("37"), std::string::npos);
}

TEST(FieldSchema, LampDistanceTracksResolveNearAndKilometreValuesWithoutLimitingExactInput) {
  SceneDocument scene;
  scene.use_lamp = true;
  for (const char* key : { "lamp.ground_distance", "lamp.distance", "lamp.range" }) {
    const auto c = SchemaConstraintFor(key, scene);
    if (!c.slider_domain) {
      ADD_FAILURE() << "Missing distance track " << key;
      continue;
    }
    EXPECT_EQ(*c.slider_domain, std::make_pair(0.0f, 2000.0f));
    EXPECT_EQ(c.scale, SliderScale::kLogOffset);
    EXPECT_EQ(c.min_value, 0);
    EXPECT_GT(c.max_value, 2000);
    EXPECT_TRUE(c.compact_exact);
    const auto* field = FindFieldSchema(key);
    EXPECT_TRUE(field->EditFloat(scene, 3456.789f));
    EXPECT_NEAR(field->ReadFloat(scene), 3456.789f, 0.001f);
  }
  float previous = -1;
  for (float d : { 0.0f, 0.001f, 5.0f, 20.0f, 50.0f, 300.0f, 1000.0f, 2000.0f }) {
    const float t = slider_mapping::LogOffsetValueToNorm(d, 0, 2000);
    EXPECT_GT(t, previous);
    EXPECT_NEAR(t, std::log1p(static_cast<double>(d)) / std::log(2001.0), 1e-7);
    EXPECT_NEAR(slider_mapping::LogOffsetNormToValueSnapped(t, 0, 2000), d, std::max(1e-8f, d * 5e-7f));
    previous = t;
  }
  EXPECT_FLOAT_EQ(slider_mapping::LogOffsetNormToValueSnapped(0, 0, 2000), 0);
  EXPECT_FLOAT_EQ(slider_mapping::LogOffsetNormToValueSnapped(1, 0, 2000), 2000);
  EXPECT_NEAR(slider_mapping::LogOffsetNormToValueSnapped(0.5f, 0, 2000), std::sqrt(2001.0) - 1, 1e-5);
  for (const char* key : { "lamp.height", "lamp.eye_height", "lamp.z_min", "lamp.z_max" })
    EXPECT_EQ(SchemaConstraintFor(key, scene).scale, SliderScale::kLinear);
  EXPECT_EQ(*SchemaConstraintFor("lamp.height", scene).slider_domain, std::make_pair(-10.0f, 30.0f));
  EXPECT_TRUE(FindFieldSchema("lamp.range")->EditFloat(scene, 0));
  EXPECT_EQ(scene.lamp.range, 0);
}
}  // namespace lumice::gui
