#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <nlohmann/json.hpp>

#include "include/lumice_api_version.h"
#include "include/lumice_engine.h"
#include "include/lumice_scene.h"
#include "server/c_api_scene_internal.hpp"

namespace {
using ScenePtr = std::unique_ptr<LUMICE_Scene, decltype(&LUMICE_SceneDestroy)>;
ScenePtr MakeScene() {
  return ScenePtr(LUMICE_SceneCreate(), &LUMICE_SceneDestroy);
}
LUMICE_LightGeometry LampGeometry() {
  LUMICE_LightGeometry g{};
  g.type = LUMICE_LIGHT_LAMP;
  g.u.lamp.distance = 20;
  return g;
}
}  // namespace

TEST(LightGeometryApi, VersionZeroInitializationAndLosslessJsonRoundTrip) {
  static_assert(LUMICE_API_VERSION >= 500, "lamp API requires version 500 or later");
  auto scene = MakeScene();
  ASSERT_EQ(LUMICE_SceneSetSimParams(scene.get(), 0, 100, 8, 0), LUMICE_OK);
  auto geometry = LampGeometry();
  ASSERT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &geometry), LUMICE_OK);
  const auto& light = SceneRoot(scene.get()).at("scene").at("light_source");
  EXPECT_EQ(light.at("type"), "lamp");
  EXPECT_EQ(light.at("distance"), 20);
  EXPECT_FALSE(light.contains("beam"));
  EXPECT_FALSE(light.contains("z_min"));
  EXPECT_FALSE(light.contains("z_max"));
  EXPECT_FALSE(light.contains("diameter"));
  LUMICE_LightGeometry read{};
  ASSERT_EQ(LUMICE_SceneGetLightGeometry(scene.get(), &read), LUMICE_OK);
  EXPECT_EQ(read.type, LUMICE_LIGHT_LAMP);
  EXPECT_EQ(read.u.lamp.distance, 20);
  EXPECT_EQ(read.u.lamp.radius, 0);
  EXPECT_EQ(read.u.lamp.medium.range, 0);
  EXPECT_EQ(read.u.lamp.beam.enabled, 0);
  EXPECT_EQ(read.u.lamp.medium.has_z_min, 0);

  geometry.u.lamp.altitude = 22;
  geometry.u.lamp.azimuth = 45;
  geometry.u.lamp.radius = 0.2f;
  geometry.u.lamp.beam = { 1, 70, 25, 90 };
  geometry.u.lamp.medium = { 100, 1, -1.6f, 1, 20, 0.01f };
  ASSERT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &geometry), LUMICE_OK);
  LUMICE_Scene* restored_raw = nullptr;
  const auto json = SceneRoot(scene.get()).dump();
  ASSERT_EQ(LUMICE_SceneFromJson(json.c_str(), &restored_raw), LUMICE_OK);
  ScenePtr restored(restored_raw, &LUMICE_SceneDestroy);
  ASSERT_EQ(LUMICE_SceneGetLightGeometry(restored.get(), &read), LUMICE_OK);
  EXPECT_EQ(LightGeometryToJson(read), LightGeometryToJson(geometry));
  EXPECT_EQ(SceneRoot(restored.get()), SceneRoot(scene.get()));
}

TEST(LightGeometryApi, GeometryAndEitherSpectrumSetterCommuteAndAreIdempotent) {
  const LUMICE_SpectrumEntry entries[] = { { 450, 0.3f }, { 610, 0.7f } };
  const auto geometry = LampGeometry();
  for (bool custom : { false, true }) {
    auto a = MakeScene();
    auto b = MakeScene();
    const auto set_spectrum = [&](LUMICE_Scene* scene) {
      return custom ? LUMICE_SceneSetCustomSpectrum(scene, entries, 2) : LUMICE_SceneSetSpectrumPreset(scene, "A");
    };
    EXPECT_EQ(set_spectrum(a.get()), LUMICE_OK);
    EXPECT_EQ(LUMICE_SceneSetLightGeometry(a.get(), &geometry), LUMICE_OK);
    EXPECT_EQ(LUMICE_SceneSetLightGeometry(b.get(), &geometry), LUMICE_OK);
    EXPECT_EQ(set_spectrum(b.get()), LUMICE_OK);
    const auto frozen = SceneRoot(a.get());
    EXPECT_EQ(SceneRoot(b.get()), frozen);
    EXPECT_EQ(set_spectrum(a.get()), LUMICE_OK);
    EXPECT_EQ(LUMICE_SceneSetLightGeometry(a.get(), &geometry), LUMICE_OK);
    EXPECT_EQ(SceneRoot(a.get()), frozen);
  }
  auto scene = MakeScene();
  EXPECT_EQ(LUMICE_SceneSetCustomSpectrum(scene.get(), entries, 2), LUMICE_OK);
  EXPECT_EQ(LUMICE_SceneSetSpectrumPreset(scene.get(), "D50"), LUMICE_OK);
  EXPECT_EQ(SceneRoot(scene.get())["scene"]["light_source"]["spectrum"], "D50");
}

TEST(LightGeometryApi, SwitchingBackToLegacySunErasesLampFieldsButPreservesCustomSpectrum) {
  auto scene = MakeScene();
  const auto lamp = LampGeometry();
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &lamp), LUMICE_OK);
  const LUMICE_SpectrumEntry entry{ 550, 1 };
  EXPECT_EQ(LUMICE_SceneSetCustomSpectrum(scene.get(), &entry, 1), LUMICE_OK);
  EXPECT_EQ(LUMICE_SceneSetLightSource(scene.get(), 10, 20, 0.5f, "D65"), LUMICE_OK);
  const auto& light = SceneRoot(scene.get())["scene"]["light_source"];
  EXPECT_EQ(light["type"], "sun");
  EXPECT_FALSE(light.contains("distance"));
  EXPECT_TRUE(light["spectrum"].is_array());
  LUMICE_LightGeometry read{};
  EXPECT_EQ(LUMICE_SceneGetLightGeometry(scene.get(), &read), LUMICE_OK);
  EXPECT_FLOAT_EQ(read.u.sun.altitude, 10);
  EXPECT_FLOAT_EQ(read.u.sun.azimuth, 20);
  EXPECT_FLOAT_EQ(read.u.sun.diameter, 0.5f);
}

TEST(LightGeometryApi, InvalidGeometryAndPresetAreAtomicAndOptionalFieldsAreNotSentinels) {
  auto scene = MakeScene();
  ASSERT_EQ(LUMICE_SceneSetSimParams(scene.get(), 0, 100, 8, 0), LUMICE_OK);
  auto lamp = LampGeometry();
  const auto old = SceneRoot(scene.get());
  lamp.u.lamp.distance = 0;
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &lamp), LUMICE_ERR_INVALID_VALUE);
  lamp.u.lamp.distance = 20;
  lamp.u.lamp.medium.has_z_min = 2;
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &lamp), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_SceneSetSpectrumPreset(scene.get(), "unknown"), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(SceneRoot(scene.get()), old);
  for (float invalid : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity() }) {
    for (int field = 0; field < 3; ++field) {
      LUMICE_LightGeometry sun{};
      sun.u.sun = { 10, 20, 0.5f };
      if (field == 0) {
        sun.u.sun.altitude = invalid;
      } else if (field == 1) {
        sun.u.sun.azimuth = invalid;
      } else {
        sun.u.sun.diameter = invalid;
      }
      EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &sun), LUMICE_ERR_INVALID_VALUE);
      EXPECT_EQ(SceneRoot(scene.get()), old);
    }
  }
  // The positional setter retains its legacy permissive contract.
  EXPECT_EQ(LUMICE_SceneSetLightSource(scene.get(), std::numeric_limits<float>::quiet_NaN(), 20, 0.5f, "D65"),
            LUMICE_OK);
  LUMICE_LightGeometry sun{};
  sun.u.sun = { 10, 20, 0.5f };
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &sun), LUMICE_OK);
  LUMICE_Scene* restored_raw = nullptr;
  const auto json = SceneRoot(scene.get()).dump();
  EXPECT_EQ(LUMICE_SceneFromJson(json.c_str(), &restored_raw), LUMICE_OK);
  ScenePtr restored(restored_raw, &LUMICE_SceneDestroy);
  LUMICE_LightGeometry restored_geometry{};
  EXPECT_EQ(LUMICE_SceneGetLightGeometry(restored.get(), &restored_geometry), LUMICE_OK);
  EXPECT_EQ(LightGeometryToJson(restored_geometry), LightGeometryToJson(sun));
  lamp.u.lamp.medium.has_z_min = 0;
  lamp.u.lamp.medium.z_min = std::numeric_limits<float>::quiet_NaN();
  lamp.u.lamp.beam.half_angle = std::numeric_limits<float>::quiet_NaN();
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), &lamp), LUMICE_OK);
  LUMICE_LightGeometry read{};
  EXPECT_EQ(LUMICE_SceneGetLightGeometry(scene.get(), &read), LUMICE_OK);
  EXPECT_EQ(read.u.lamp.medium.z_min, 0);
  EXPECT_EQ(read.u.lamp.beam.half_angle, 0);
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(nullptr, &lamp), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneSetLightGeometry(scene.get(), nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneGetLightGeometry(nullptr, &read), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneGetLightGeometry(scene.get(), nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SceneSetSpectrumPreset(scene.get(), nullptr), LUMICE_ERR_NULL_ARG);
}
