#ifndef CONFIG_LIGHT_CONFIG_H_
#define CONFIG_LIGHT_CONFIG_H_

#include <nlohmann/json.hpp>
#include <variant>
#include <vector>

#include "core/scene_values.hpp"
#include "core/shared/divergent_shared.h"
#include "util/illuminant_data.hpp"

namespace lumice {

// convert to/from json object
void to_json(nlohmann::json& j, const LightSourceConfig& l);
void from_json(const nlohmann::json& j, LightSourceConfig& l);

// Geometry adapters only: the shared math owns sampling and support decisions.
void ValidateLamp(const LampParam& lamp);
divergent::Lamp MakeDivergentLamp(const LampParam& lamp);
divergent::Beam MakeDivergentBeam(const LampParam& lamp);
divergent::Medium MakeDivergentMedium(const LampParam& lamp);
divergent::OrientationSupport DivergentOrientationSupport(const AxisDistribution& axis);

}  // namespace lumice

#endif  // CONFIG_LIGHT_CONFIG_H_
