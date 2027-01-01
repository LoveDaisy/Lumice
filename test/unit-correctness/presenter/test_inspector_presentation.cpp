#include <gtest/gtest.h>

#include <limits>

#include "presenter/inspector_presentation.hpp"
#include "presenter/lamp_preview.hpp"
#include "presenter/sky_raster_layer.hpp"

namespace lumice::presenter {
namespace {
TEST(InspectorPresentation, CapabilitiesAndEditsFollowSupportedProducers) {
  InspectorInput input;
  const auto sun = DeriveInspectorCapabilities(input);
  EXPECT_TRUE(sun.HasInspectorPanes());
  EXPECT_TRUE(sun.has_analytic_profile);
  EXPECT_TRUE(sun.has_u_sphere);
  EXPECT_TRUE(sun.has_crystal_ray);
  EXPECT_TRUE(sun.has_text_readouts);
  EXPECT_TRUE(sun.has_sky_raster);
  EXPECT_TRUE(sun.has_grazing);
  EXPECT_TRUE(sun.can_select_sky);
  EXPECT_TRUE(sun.can_choose_skeleton);
  EXPECT_FALSE(sun.has_lamp_outline);
  EXPECT_FALSE(sun.has_eye_adjacent);
  EXPECT_FALSE(sun.has_distance_profile);
  EXPECT_FALSE(sun.has_spatial_density);
  for (int i = 0; i <= static_cast<int>(InspectorAction::kRetry); ++i) {
    const auto action = static_cast<InspectorAction>(i);
    const bool distance_only = action == InspectorAction::kLampPick || action == InspectorAction::kLampPickEvent ||
                               action == InspectorAction::kLampNext || action == InspectorAction::kLampClear ||
                               action == InspectorAction::kSpatialBox || action == InspectorAction::kSpatialClear ||
                               action == InspectorAction::kDistanceBrush || action == InspectorAction::kDistanceReset ||
                               action == InspectorAction::kDistanceComplement ||
                               action == InspectorAction::kLampPreviewAuto ||
                               action == InspectorAction::kDistanceScale || action == InspectorAction::kLampPreview;
    EXPECT_EQ(sun.Allows(action), !distance_only) << i;
  }
  input.lamp.emplace();
  const auto lamp = DeriveInspectorCapabilities(input);
  EXPECT_FALSE(lamp.HasInspectorPanes());
  EXPECT_FALSE(lamp.has_analytic_profile);
  EXPECT_FALSE(lamp.has_u_sphere);
  EXPECT_FALSE(lamp.has_crystal_ray);
  EXPECT_FALSE(lamp.has_text_readouts);
  EXPECT_FALSE(lamp.has_sky_raster);
  EXPECT_FALSE(lamp.has_grazing);
  EXPECT_FALSE(lamp.can_select_sky);
  EXPECT_FALSE(lamp.can_choose_skeleton);
  EXPECT_TRUE(lamp.has_lamp_outline);
  EXPECT_TRUE(lamp.has_eye_adjacent);
  EXPECT_FALSE(lamp.has_distance_profile);
  EXPECT_FALSE(lamp.has_spatial_density);
  for (int i = 0; i <= static_cast<int>(InspectorAction::kRetry); ++i) {
    const auto action = static_cast<InspectorAction>(i);
    const bool allowed = action == InspectorAction::kNone || action == InspectorAction::kLampOutline ||
                         action == InspectorAction::kEyeAdjacent || action == InspectorAction::kCancel ||
                         action == InspectorAction::kRetry;
    EXPECT_EQ(lamp.Allows(action), allowed) << i;
  }
  EXPECT_TRUE(DeriveInspectorCapabilities(input, true).has_crystal_ray);
  EXPECT_TRUE(DeriveInspectorCapabilities(input, true).Allows(InspectorAction::kLampPick));
  input.lamp->low = 1;
  EXPECT_FALSE(DeriveInspectorCapabilities(input).has_eye_adjacent);
  input.lamp->low = 0;
  input.lamp->high = -1;
  EXPECT_FALSE(DeriveInspectorCapabilities(input).has_eye_adjacent);
  EXPECT_EQ(InspectorSkyNotices(input).size(), 2u);
  input.lamp->beam_enabled = true;
  EXPECT_EQ(InspectorSkyNotices(input).size(), 3u);
  input.lamp.reset();
  EXPECT_TRUE(InspectorSkyNotices(input).empty());
}

TEST(InspectorPresentation, RasterMetadataValidityAndIdentity) {
  SkyRasterLayer layer;
  EXPECT_FALSE(layer.Valid());
  const double pixels[6]{ 0, 1, 2, 3, -1, std::numeric_limits<double>::quiet_NaN() };
  layer.pixels = pixels;
  layer.pixel_count = 6;
  layer.width = 3;
  layer.height = 2;
  layer.identity = pixels;
  layer.valid = true;
  EXPECT_EQ(layer.layout, SkyRasterLayout::kDualFisheye);
  EXPECT_TRUE(layer.Valid());  // Unavailable cells do not invalidate the layer.
  const auto original = layer;
  EXPECT_EQ(layer, original);
  ++layer.revision;
  EXPECT_NE(layer, original);
  layer = original;
  layer.identity = nullptr;
  EXPECT_NE(layer, original);
  layer = original;
  layer.valid = false;
  EXPECT_FALSE(layer.Valid());
  EXPECT_NE(layer, original);
  layer = original;
  layer.height = 3;
  EXPECT_FALSE(layer.Valid());
  layer = original;
  layer.layout = SkyRasterLayout::kEqualSolidAngleAtlas;
  EXPECT_NE(layer, original);
  EXPECT_TRUE(layer.Valid());
  const auto atlas = layer;
  layer.normalization_max = 42;
  EXPECT_NE(layer, atlas);
  EXPECT_TRUE(layer.Valid());
  layer = atlas;
  layer.rotation = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };
  EXPECT_TRUE(layer.Valid());
  EXPECT_NE(layer, atlas);
  layer.rotation[0] = std::numeric_limits<float>::quiet_NaN();
  EXPECT_FALSE(layer.Valid());
  layer = atlas;
  layer.rotation[0] = -1;  // Reflection is not a proper rotation.
  EXPECT_FALSE(layer.Valid());
  layer = atlas;
  layer.rotation[0] = 2;
  EXPECT_FALSE(layer.Valid());
}
}  // namespace
}  // namespace lumice::presenter

namespace lumice::presenter {
TEST(LampPreviewPresentation, FrozenSpatialIdentityAndSliceAreIndependentValues) {
  FrozenLampScene a, b;
  EXPECT_TRUE(a == b);
  b.capture_id = 1;
  EXPECT_FALSE(a == b);
  a = b;
  b.discovery_generation = 2;
  EXPECT_FALSE(a == b);
  a = b;
  b.crystal_id = 7;
  EXPECT_FALSE(a == b);
  a = b;
  b.physical_symmetry = 5;
  EXPECT_FALSE(a == b);
  a = b;
  b.roi.cone = 1;
  EXPECT_FALSE(a == b);
  a = b;
  b.roi.radius_rad = .2f;
  EXPECT_FALSE(a == b);
  a = b;
  b.roi.outgoing_center[1] = 1;
  EXPECT_FALSE(a == b);
  LampQuerySlice whole, slice;
  EXPECT_TRUE(whole == slice);
  slice.lower_m = 4;
  slice.upper_m = 10;
  slice.complement = true;
  slice.distance_edges_m = { 2, 4, 8 };
  EXPECT_FALSE(whole == slice);
  EXPECT_EQ(whole.lower_m, 0);
  EXPECT_TRUE(std::isinf(whole.upper_m));
  EXPECT_FALSE(whole.complement);
  EXPECT_TRUE(whole.distance_edges_m.empty());
  EXPECT_EQ(whole.distance_scale, LampDistanceScale::kLinear);
}

TEST(LampPreviewPresentation, FrozenRowEnablesDistanceAndSkyAndAtlasRequiresACompleteEstimate) {
  InspectorInput input;
  input.lamp.emplace();
  EXPECT_FALSE(DeriveInspectorCapabilities(input).has_sky_raster);
  const auto caps = DeriveInspectorCapabilities(input, true);
  EXPECT_TRUE(caps.has_sky_raster);
  EXPECT_TRUE(caps.HasInspectorPanes());
  EXPECT_TRUE(caps.has_text_readouts);
  EXPECT_FALSE(caps.can_select_sky);
  EXPECT_FALSE(caps.can_choose_skeleton);
  EXPECT_TRUE(caps.has_distance_profile);
  EXPECT_TRUE(caps.has_spatial_density);
  EXPECT_TRUE(caps.Allows(InspectorAction::kSpatialBox));
  EXPECT_TRUE(caps.Allows(InspectorAction::kSpatialClear));
  LampPreview preview;
  double values[]{ 0, 1, 2, 3 };
  preview.atlas = { nullptr, values, 4, 2, 2, 3.141592653589793 };
  EXPECT_FALSE(preview.Layer().Valid());
  // An aliasing lifetime token exercises presentation without fabricating an engine handle.
  auto token = std::make_shared<int>(0);
  preview.owner = std::shared_ptr<LUMICE_LampQuery>(token, reinterpret_cast<LUMICE_LampQuery*>(token.get()));
  preview.summary.has_estimate = 1;
  const auto layer = preview.Layer();
  EXPECT_TRUE(layer.Valid());
  EXPECT_EQ(layer.layout, SkyRasterLayout::kEqualSolidAngleAtlas);
  EXPECT_EQ(layer.pixels, values);
  EXPECT_EQ(layer.identity, preview.owner.get());
  for (auto status : { LUMICE_LAMP_QUERY_CANCELLED, LUMICE_LAMP_QUERY_MEMORY_LIMIT,
                       LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE, LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE }) {
    preview.summary.status = status;
    EXPECT_FALSE(preview.Layer().Valid());
  }
  preview.summary.status = LUMICE_LAMP_QUERY_COMPLETE;
  preview.atlas.sky_per_sr = nullptr;
  EXPECT_FALSE(preview.Layer().Valid());
}
}  // namespace lumice::presenter
