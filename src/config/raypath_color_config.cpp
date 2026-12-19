#include "config/raypath_color_config.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <variant>

#include "config/filter_config.hpp"

namespace lumice {
uint32_t ColorId(const nlohmann::json& value) {
  if (!value.is_number_integer() || value <= 0 || value > UINT32_MAX)
    throw std::invalid_argument("Colors: expected positive uint32 id");
  return value.get<uint32_t>();
}

void to_json(nlohmann::json& j, const RaypathColorRef& r) {
  j = nlohmann::json::object();
  if (r.population_) {
    j["population"] = r.population_;
    if (r.term_)
      j["term"] = r.term_;
  } else {
    j["layer"] = r.layer_;
    j["crystal"] = r.crystal_;
  }
  // Match-all default (NoneFilterParam) is written as "no predicate fields on
  // the wire" to keep the minimal Design-2 whole-crystal ref compact: just
  // {layer, crystal}. Any other predicate emits its type-tagged fields inline.
  if (!std::holds_alternative<NoneFilterParam>(r.predicate_)) {
    to_json(j, r.predicate_);
  }
  // Symmetry: emit only when non-default (kSymNone) — keeps legacy JSON stable
  // (unchanged wire form when the color pass is not symmetry-aware) and honours
  // the AC4 "default omitted" contract. Encoding is shared with FilterConfig's
  // `symmetry` field via FilterSymmetryToString (single home).
  if (r.symmetry_ != FilterConfig::kSymNone) {
    j["symmetry"] = FilterSymmetryToString(r.symmetry_);
  }
}

void from_json(const nlohmann::json& j, RaypathColorRef& r) {
  r = {};
  if (j.contains("population")) {
    if (j.contains("layer") || j.contains("crystal"))
      throw std::invalid_argument("Colors: mixed placement keys");
    r.population_ = ColorId(j.at("population"));
    const auto type = j.value("type", std::string("none"));
    if (type != "none" && type != "entry_exit" && type != "raypath")
      throw std::invalid_argument("Colors: unsupported predicate");
    if ((type == "raypath") != j.contains("raypath") ||
        (type != "entry_exit" &&
         (j.contains("entry") || j.contains("exit") || j.contains("min_len") || j.contains("max_len"))))
      throw std::invalid_argument("Colors: predicate fields do not match type");
    if (j.value("symmetry", std::string{}).find_first_not_of("PBD") != std::string::npos)
      throw std::invalid_argument("Colors: invalid symmetry");
    if (j.contains("term"))
      r.term_ = ColorId(j.at("term"));
    auto check_face = [](const nlohmann::json& v) {
      auto f = ColorId(v);
      if (!(f <= 8 || (f >= 13 && f <= 18) || (f >= 23 && f <= 28)))
        throw std::invalid_argument("Colors: invalid face label");
    };
    if (j.contains("raypath"))
      for (const auto& f : j.at("raypath"))
        check_face(f);
    for (auto key : { "entry", "exit" })
      if (j.contains(key) && !j.at(key).is_null())
        check_face(j.at(key));
    for (auto key : { "min_len", "max_len" })
      if (j.contains(key) && !j.at(key).is_null() && ColorId(j.at(key)) > kMaxHits)
        throw std::invalid_argument("Colors: invalid length");
  } else {
    j.at("layer").get_to(r.layer_);
    j.at("crystal").get_to(r.crystal_);
  }
  // SimpleFilterParam::from_json treats a missing `type` key as match-all
  // (NoneFilterParam) — matches Design-2's whole-crystal default.
  from_json(j, r.predicate_);
  r.symmetry_ = FilterConfig::kSymNone;
  if (j.contains("symmetry")) {
    r.symmetry_ = FilterSymmetryFromString(j.at("symmetry").get<std::string>());
  }
}

void to_json(nlohmann::json& j, const ColorClassConfig& c) {
  j = nlohmann::json::object();
  j["color"] = { c.color_[0], c.color_[1], c.color_[2] };
  if (c.combine_ != "any") {
    j["combine"] = c.combine_;
  }
  if (!c.visible_) {
    j["visible"] = c.visible_;
  }
  if (c.solo_) {
    j["solo"] = c.solo_;
  }
  if (c.created_)
    j["created"] = c.created_;
  if (c.whole_) {
    j["population"] = c.match_.at(0).population_;
    return;
  }
  j["match"] = nlohmann::json::array();
  for (const auto& r : c.match_) {
    j["match"].emplace_back(r);
  }
}

void from_json(const nlohmann::json& j, ColorClassConfig& c) {
  const auto& jc = j.at("color");
  c.color_[0] = jc.at(0).get<float>();
  c.color_[1] = jc.at(1).get<float>();
  c.color_[2] = jc.at(2).get<float>();
  c.combine_ = j.value("combine", std::string("any"));
  c.visible_ = j.value("visible", true);
  c.solo_ = j.value("solo", false);
  c.match_.clear();
  c.created_ = j.contains("created") ? ColorId(j.at("created")) : 0;
  c.whole_ = j.contains("population");
  if (c.whole_) {
    if (j.contains("match") || j.contains("combine"))
      throw std::invalid_argument("Colors: population cannot have conditions");
    c.match_.emplace_back().population_ = ColorId(j.at("population"));
    return;
  }
  for (const auto& jr : j.at("match")) {
    c.match_.emplace_back(jr.get<RaypathColorRef>());
  }
}

// Wire format:
//   - default mode (kDefaultCompositeMode): bare array of ColorClassConfig — minimal.
//   - non-default mode: { "mode": ..., "classes": [ ... ] } object form.
// from_json accepts both shapes so either version parses.
void to_json(nlohmann::json& j, const RaypathColorConfig& c) {
  if (!c.exclusive_ && c.mode_ == kDefaultCompositeMode) {
    j = nlohmann::json::array();
    for (const auto& cls : c.classes_) {
      j.emplace_back(cls);
    }
    return;
  }
  j = nlohmann::json::object();
  if (c.exclusive_) {
    j["assignment"] = "exclusive";
    j["natural"] = c.natural_;
  }
  j["mode"] = c.mode_;
  j["classes"] = nlohmann::json::array();
  for (const auto& cls : c.classes_) {
    j["classes"].emplace_back(cls);
  }
}

void from_json(const nlohmann::json& j, RaypathColorConfig& c) {
  c = {};
  c.mode_ = kDefaultCompositeMode;
  if (j.is_object()) {
    if (j.contains("assignment")) {
      if (j.at("assignment") != "exclusive" || !j.at("classes").is_array())
        throw std::invalid_argument("Colors: invalid assignment or classes");
      c.exclusive_ = true;
      c.natural_ = j.value("natural", true);
    }
    c.mode_ = j.value("mode", std::string(kDefaultCompositeMode));
    if (c.exclusive_ && c.mode_ != "dominant" && c.mode_ != "additive" && c.mode_ != "painter")
      throw std::invalid_argument("Colors: invalid mode");
    if (j.contains("classes")) {
      for (const auto& jc : j.at("classes")) {
        if (c.exclusive_) {
          for (auto key :
               { "type", "raypath", "entry", "exit", "min_len", "max_len", "symmetry", "term", "layer", "crystal" })
            if (jc.contains(key))
              throw std::invalid_argument(std::string("Colors: misplaced class field '") + key +
                                          "'; predicates belong in match refs");
          if (!jc.at("color").is_array() || jc.at("color").size() != 3)
            throw std::invalid_argument("Colors: expected RGB");
          for (const auto& v : jc.at("color"))
            if (!v.is_number() || v < 0 || v > 1)
              throw std::invalid_argument("Colors: RGB out of range");
          if (!jc.contains("population") && !jc.at("match").is_array())
            throw std::invalid_argument("Colors: expected match array");
        }
        c.classes_.emplace_back(jc.get<ColorClassConfig>());
      }
    }
    return;
  }
  for (const auto& jc : j) {
    c.classes_.emplace_back(jc.get<ColorClassConfig>());
  }
}

}  // namespace lumice
