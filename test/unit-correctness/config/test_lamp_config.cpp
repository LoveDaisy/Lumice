#include <gtest/gtest.h>

#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "config/config_compare.hpp"
#include "config/config_manager.hpp"
#include "config/light_config.hpp"

namespace {
using Json = nlohmann::json;

Json LampJson() {
  return { { "type", "lamp" },  { "altitude", 15 }, { "azimuth", 37 },   { "distance", 20 },
           { "radius", 0.15f }, { "range", 100 },   { "extinction", 0 }, { "spectrum", "D65" } };
}

Json SceneJson(const Json& light) {
  auto root = Json::parse(R"({"crystal":[{"id":1,"type":"prism","shape":{"height":1},
      "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
      "scene":{"ray_num":128,"max_hits":8,"scattering":[{"prob":0,"entries":[{"crystal":1,"proportion":1}]}]}})");
  root["scene"]["light_source"] = light;
  return root;
}
}  // namespace

TEST(LampConfig, OptionalPhysicsAndSpectrumRoundTripWithoutSolarOrSolverFields) {
  for (int options = 0; options < 8; ++options) {
    auto input = LampJson();
    if (options & 1) {
      input["z_min"] = -1.6f;
    }
    if (options & 2) {
      input["z_max"] = 12;
    }
    if (options & 4) {
      input["beam"] = { { "half_angle", 70 }, { "tilt", 12 }, { "azimuth", 90 } };
    }
    for (const Json spectrum : { Json("D50"), Json::parse(R"([{"wavelength":550,"weight":1}])") }) {
      input["spectrum"] = spectrum;
      const auto value = input.get<lumice::LightSourceConfig>();
      EXPECT_EQ(Json(value), input);
      EXPECT_EQ(value, Json(value).get<lumice::LightSourceConfig>());
      EXPECT_EQ(value.lamp_->z_min_.has_value(), (options & 1) != 0);
      EXPECT_EQ(value.lamp_->z_max_.has_value(), (options & 2) != 0);
      EXPECT_EQ(value.lamp_->beam_.has_value(), (options & 4) != 0);
      EXPECT_FALSE(Json(value).contains("diameter"));
      EXPECT_FALSE(Json(value).contains("points"));
    }
  }
}

TEST(LampConfig, RejectsInvalidPhysicalParameters) {
  for (const auto& bad :
       { Json{ { "distance", 0 } }, Json{ { "distance", -1 } }, Json{ { "radius", -1 } }, Json{ { "radius", 20 } },
         Json{ { "range", -1 } }, Json{ { "extinction", -1 } }, Json{ { "z_min", 3 }, { "z_max", 2 } },
         Json{ { "altitude", 91 } }, Json{ { "distance", std::numeric_limits<float>::infinity() } },
         Json{ { "azimuth", std::numeric_limits<float>::quiet_NaN() } },
         Json{ { "beam", { { "half_angle", 0 }, { "tilt", 0 }, { "azimuth", 0 } } } },
         Json{ { "beam", { { "half_angle", 180 }, { "tilt", 0 }, { "azimuth", 0 } } } },
         Json{ { "beam", { { "half_angle", 70 }, { "tilt", 181 }, { "azimuth", 0 } } } }, Json{ { "points", 4 } },
         Json{ { "diameter", 1 } } }) {
    auto input = LampJson();
    input.update(bad);
    EXPECT_THROW(input.get<lumice::LightSourceConfig>(), std::invalid_argument) << input;
  }
}

TEST(LampConfig, RejectsDirectionFiltersButSolarPathStillAcceptsThem) {
  auto root = SceneJson(LampJson());
  root["filter"] = Json::parse(R"([{"id":2,"type":"direction","az":0,"el":20,"radii":5}])");
  root["scene"]["scattering"][0]["entries"][0]["filter"] = 2;
  EXPECT_THROW(root.get<lumice::ConfigManager>(), std::invalid_argument);
  root["scene"]["light_source"] = { { "type", "sun" }, { "altitude", 20 }, { "spectrum", "D65" } };
  EXPECT_NO_THROW(root.get<lumice::ConfigManager>());
}

TEST(LampConfig, SharedSamplerPolicyRejectsAtomsAndSingularOverheadButAcceptsNarrowAndSmoothAzimuth) {
  auto root = SceneJson(LampJson());
  auto& axis = root["crystal"][0]["axis"];
  axis = { { "zenith", 0 }, { "azimuth", 0 }, { "roll", 0 } };
  EXPECT_THROW(root.get<lumice::ConfigManager>(), std::invalid_argument);
  axis["azimuth"] = { { "type", "gauss" }, { "mean", 30 }, { "std", 20 } };
  EXPECT_NO_THROW(root.get<lumice::ConfigManager>());
  root["scene"]["light_source"]["altitude"] = 90;
  EXPECT_THROW(root.get<lumice::ConfigManager>(), std::invalid_argument);
  axis["zenith"] = { { "type", "gauss" }, { "mean", 0 }, { "std", 2 } };
  axis["roll"] = { { "type", "uniform" }, { "mean", 0 }, { "std", 360 } };
  EXPECT_NO_THROW(root.get<lumice::ConfigManager>());
  axis["roll"]["std"] = 0;
  EXPECT_THROW(root.get<lumice::ConfigManager>(), std::invalid_argument);
}
