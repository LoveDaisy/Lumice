#include <gtest/gtest.h>

#include <memory>
#include <nlohmann/json.hpp>

#include "include/lumice_scene.h"
#include "server/c_api_scene_internal.hpp"

namespace {
class LampJson : public testing::TestWithParam<bool> {};
TEST_P(LampJson, CanonicalLightRetainsOptionalGeometryAndSpectrum) {
  nlohmann::json light = { { "type", "lamp" }, { "altitude", 22 }, { "azimuth", 45 },   { "distance", 20 },
                           { "radius", .2 },   { "range", 0 },     { "extinction", 0 }, { "spectrum", "D50" } };
  if (GetParam()) {
    light["beam"] = { { "half_angle", 70 }, { "tilt", 25 }, { "azimuth", 90 } };
    light["z_min"] = -1.6;
    light["z_max"] = 20;
    light["extinction"] = .01;
    light["range"] = 100;
    light["spectrum"] = { { { "wavelength", 450 }, { "weight", .3 } }, { { "wavelength", 610 }, { "weight", .7 } } };
  }
  nlohmann::json root = {
    { "crystal", nlohmann::json::array() },
    { "filter", nlohmann::json::array() },
    { "render", nlohmann::json::array() },
    { "scene",
      { { "light_source", light }, { "ray_num", 100 }, { "max_hits", 8 }, { "scattering", nlohmann::json::array() } } }
  };
  LUMICE_Scene* raw = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJson(root.dump().c_str(), &raw), LUMICE_OK);
  const std::unique_ptr<LUMICE_Scene, decltype(&LUMICE_SceneDestroy)> scene(raw, LUMICE_SceneDestroy);
  const auto& actual = SceneRoot(scene.get())["scene"]["light_source"];
  EXPECT_EQ(actual["type"], "lamp");
  EXPECT_EQ(actual["distance"], 20);
  EXPECT_EQ(actual.contains("beam"), GetParam());
  EXPECT_EQ(actual.contains("z_min"), GetParam());
  EXPECT_EQ(actual["spectrum"].is_array(), GetParam());
}
INSTANTIATE_TEST_SUITE_P(OptionalFields, LampJson, testing::Bool());
}  // namespace
