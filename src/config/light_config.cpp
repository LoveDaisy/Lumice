#include "config/light_config.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "core/math.hpp"
#include "include/lumice_scene.h"
#include "util/logger.hpp"

namespace lumice {

static void LightParamToJson(nlohmann::json& j, const SunParam& p) {
  j["type"] = "sun";
  j["altitude"] = p.altitude_;
  j["azimuth"] = p.azimuth_;
  j["diameter"] = p.diameter_;
}

struct SpectrumToJson {
  nlohmann::json& j_;

  void operator()(const std::vector<WlParam>& wl_params) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& w : wl_params) {
      arr.push_back({ { "wavelength", w.wl_ }, { "weight", w.weight_ } });
    }
    j_["spectrum"] = std::move(arr);
  }

  void operator()(IlluminantType type) {
    nlohmann::json type_json = type;  // uses NLOHMANN_JSON_SERIALIZE_ENUM
    j_["spectrum"] = type_json;
  }
};

void to_json(nlohmann::json& j, const LightSourceConfig& l) {
  j = nlohmann::json::object();
  std::visit(SpectrumToJson{ j }, l.spectrum_);
  if (!l.lamp_) {
    LightParamToJson(j, l.param_);
    return;
  }
  const auto& p = *l.lamp_;
  j["type"] = "lamp";
  j["altitude"] = p.altitude_;
  j["azimuth"] = p.azimuth_;
  j["distance"] = p.distance_;
  j["radius"] = p.radius_;
  j["range"] = p.range_;
  j["extinction"] = p.extinction_;
  if (p.z_min_) {
    j["z_min"] = *p.z_min_;
  }
  if (p.z_max_) {
    j["z_max"] = *p.z_max_;
  }
  if (p.beam_) {
    j["beam"] = { { "half_angle", p.beam_->half_angle_ },
                  { "tilt", p.beam_->tilt_ },
                  { "azimuth", p.beam_->azimuth_ } };
  }
}

void from_json(const nlohmann::json& j, LightSourceConfig& l) {
  const auto& j_spectrum = j.at("spectrum");
  if (j_spectrum.is_string()) {
    l.spectrum_ = j_spectrum.get<IlluminantType>();
  } else if (j_spectrum.is_array()) {
    std::vector<WlParam> wl_params;
    for (const auto& item : j_spectrum) {
      WlParam w{};
      item.at("wavelength").get_to(w.wl_);
      item.at("weight").get_to(w.weight_);
      wl_params.emplace_back(w);
    }
    l.spectrum_ = std::move(wl_params);
  } else {
    // Rejecting rather than logging: neither branch runs, so `spectrum_` keeps its
    // default-constructed alternative — an EMPTY wavelength table, i.e. a light source that emits
    // nothing. There is no neutral value to fall back on here, so there is nothing to degrade to.
    // Unlike a crystal, a scene has exactly one light source, so no caller adds an id prefix and
    // the field has to name itself.
    throw std::invalid_argument("light_source.spectrum is neither a string nor an array: " + j_spectrum.dump() +
                                ". Write either an illuminant name (e.g. \"D65\") or an array of "
                                "{\"wavelength\": ..., \"weight\": ...} objects.");
  }

  const auto& j_type = j.at("type");
  if (j_type == "sun") {
    SunParam p{};
    j.at("altitude").get_to(p.altitude_);
    if (j.contains("azimuth")) {
      j.at("azimuth").get_to(p.azimuth_);
    }
    p.diameter_ = j.value("diameter", LUMICE_DEFAULT_SUN_DIAMETER_DEG);
    l.param_ = p;
    l.lamp_.reset();
  } else if (j_type == "lamp") {
    if (j.contains("diameter") || j.contains("points")) {
      throw std::invalid_argument("light_source lamp has no diameter or solver points field");
    }
    LampParam p{};
    j.at("altitude").get_to(p.altitude_);
    j.at("azimuth").get_to(p.azimuth_);
    j.at("distance").get_to(p.distance_);
    j.at("radius").get_to(p.radius_);
    j.at("range").get_to(p.range_);
    j.at("extinction").get_to(p.extinction_);
    if (j.contains("z_min")) {
      p.z_min_ = j.at("z_min").get<float>();
    }
    if (j.contains("z_max")) {
      p.z_max_ = j.at("z_max").get<float>();
    }
    if (j.contains("beam")) {
      const auto& b = j.at("beam");
      p.beam_ = LampBeam{ b.at("half_angle").get<float>(), b.at("tilt").get<float>(), b.at("azimuth").get<float>() };
    }
    ValidateLamp(p);
    l.param_ = {};
    l.lamp_ = p;
  } else {
    LOG_ERROR("Unknown light source type: {}", j_type.get<std::string>());
  }
}

void ValidateLamp(const LampParam& p) {
  const auto finite = [](float v) { return std::isfinite(v); };
  if (!finite(p.altitude_) || p.altitude_ < -90 || p.altitude_ > 90 || !finite(p.azimuth_) || !finite(p.distance_) ||
      !(p.distance_ > 0) || !finite(p.radius_) || p.radius_ < 0 || !(p.distance_ > p.radius_) || !finite(p.range_) ||
      p.range_ < 0 || !finite(p.extinction_) || p.extinction_ < 0 || (p.z_min_ && !finite(*p.z_min_)) ||
      (p.z_max_ && !finite(*p.z_max_)) || (p.z_min_ && p.z_max_ && *p.z_min_ > *p.z_max_)) {
    throw std::invalid_argument(
        "light_source lamp: finite altitude in [-90,90], distance > radius >= 0, range/extinction >= 0 and ordered "
        "height bounds required");
  }
  if (p.beam_) {
    const auto& b = *p.beam_;
    if (!finite(b.half_angle_) || !(b.half_angle_ > 0 && b.half_angle_ < 180) || !finite(b.tilt_) || b.tilt_ < 0 ||
        b.tilt_ > 180 || !finite(b.azimuth_)) {
      throw std::invalid_argument(
          "light_source lamp beam: half_angle must be in (0,180), tilt in [0,180], all angles finite");
    }
  }
}

divergent::Lamp MakeDivergentLamp(const LampParam& p) {
  const double alt = p.altitude_ * math::kDegreeToRadD;
  const double az = std::remainder(static_cast<double>(p.azimuth_), 360.0) * math::kDegreeToRadD;
  const double h = p.distance_ * std::cos(alt);
  return { { static_cast<float>(h * std::cos(az)), static_cast<float>(h * std::sin(az)),
             static_cast<float>(p.distance_ * std::sin(alt)) },
           p.radius_ };
}

divergent::Beam MakeDivergentBeam(const LampParam& p) {
  if (!p.beam_) {
    return {};
  }
  return { 1, p.beam_->half_angle_ * math::kDegreeToRad, p.beam_->tilt_ * math::kDegreeToRad,
           static_cast<float>(std::remainder(static_cast<double>(p.beam_->azimuth_), 360.0) * math::kDegreeToRadD) };
}

divergent::Medium MakeDivergentMedium(const LampParam& p) {
  return { p.range_,     p.z_min_.has_value(), p.z_min_.value_or(0), p.z_max_.has_value(), p.z_max_.value_or(0),
           p.extinction_ };
}

divergent::OrientationSupport DivergentOrientationSupport(const AxisDistribution& axis) {
  const auto width = [](const Distribution& d) {
    return d.type == DistributionType::kNoRandom ? 0.0f : d.spread * math::kDegreeToRad;
  };
  return { width(axis.latitude_dist), width(axis.roll_dist), axis.azimuth_dist.type == DistributionType::kNoRandom };
}

}  // namespace lumice
