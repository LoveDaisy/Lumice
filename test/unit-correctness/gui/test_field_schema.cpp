#include <gtest/gtest.h>

#include <cmath>

#include "presenter/config_summary_presenter.hpp"
#include "presenter/field_schema.hpp"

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
        EXPECT_TRUE(field->float_slot);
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
}  // namespace lumice::gui
