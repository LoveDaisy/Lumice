#include "config/config_manager.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "config/filter_config.hpp"
#include "config/light_config.hpp"
#include "config/render_config.hpp"
#include "core/axis_pose_density.hpp"
#include "core/crystal.hpp"
#include "core/def.hpp"
#include "util/color_space.hpp"
#include "util/logger.hpp"

namespace lumice {

void to_json(nlohmann::json& j, const ConfigManager& m) {
  // Crystals
  for (const auto& [_, v] : m.crystals_) {
    j["crystal"].emplace_back(v);
  }

  // Filters
  for (const auto& [_, v] : m.filters_) {
    j["filter"].emplace_back(v);
  }

  // Scene (single object, light_source inlined)
  j["scene"] = m.scene_;

  // Renderers
  for (const auto& [_, v] : m.renderers_) {
    j["render"].emplace_back(v);
  }

  // Raypath color (task-336.1 / 339.2). Emit only when non-empty to preserve
  // the "empty container ⇒ no key" convention used by crystal/filter/render
  // and to keep round-trips of pre-336 configs byte-identical in the missing
  // case.
  if (m.raypath_color_.exclusive_ || !m.raypath_color_.classes_.empty()) {
    j["raypath_color"] = m.raypath_color_;
  }
}

RenderConfig ParseRenderConfig(const nlohmann::json& j_render, const ConfigManager& /*m*/) {
  RenderConfig render{};

  j_render.at("id").get_to(render.id_);
  j_render.at("resolution").get_to(render.resolution_);

  if (j_render.contains("lens")) {
    j_render.at("lens").get_to(render.lens_);
  }
  if (j_render.contains("lens_shift")) {
    j_render.at("lens_shift").get_to(render.lens_shift_);
  }
  if (j_render.contains("view")) {
    j_render.at("view").get_to(render.view_);
  }
  if (j_render.contains("visible")) {
    j_render.at("visible").get_to(render.visible_);
  }
  // Independent of "visible" and ANDed with it — deliberately its own key rather than a fourth
  // "visible" enumerator, because NLOHMANN_JSON_SERIALIZE_ENUM maps an unregistered string to the
  // FIRST table entry (kUpper) without an error, so "visible": "front" would silently render the
  // upper hemisphere instead.
  if (j_render.contains("front")) {
    j_render.at("front").get_to(render.front_);
  }
  // "background_color" is not, and never was, a schema key — but it is a very natural guess next to
  // ray_color, and the repo's own e2e corpus has written it
  // by mistake in a dozen files across several commits. Unknown keys are otherwise ignored in
  // silence, which is exactly why the mistake kept recurring; the value it carries is dropped either
  // way, so the warning is the only thing that can tell the author. Kept per-parser rather than
  // factored out: the two parsers are independent implementations by design.
  if (j_render.contains("background_color")) {
    LOG_WARNING(
        "render[id={}]: unknown key \"background_color\" is ignored; the background color key is "
        "\"background\" (sRGB triple)",
        render.id_);
  }
  // The JSON key is sRGB (what a color picker shows); RenderConfig::background_ is linear (what
  // PostSnapshot's additive blend needs). The conversion lives here, at the parser boundary, and
  // has a twin on the encode side in render_config.cpp's to_json.
  if (j_render.contains("background")) {
    j_render.at("background").get_to(render.background_);
    for (float& c : render.background_) {
      c = SrgbToLinear(c);
    }
  }
  // The twin of the "background" block above, key for key: the JSON value is sRGB (what a colour
  // picker shows), RenderConfig::paper_ is linear, and the conversion happens here at the parser
  // boundary. A missing key keeps the member's own default — white — which is what makes an
  // existing config render exactly as it did.
  if (j_render.contains("paper")) {
    j_render.at("paper").get_to(render.paper_);
    for (float& c : render.paper_) {
      c = SrgbToLinear(c);
    }
  }
  if (j_render.contains("ray_color")) {
    j_render.at("ray_color").get_to(render.ray_color_);
  }
  if (j_render.contains("intensity_factor")) {
    j_render.at("intensity_factor").get_to(render.intensity_factor_);
  }
  if (j_render.contains("overlap")) {
    render.overlap_ = std::max(0.0f, j_render.at("overlap").get<float>());
  }
  if (j_render.contains("globe_back_fade")) {
    render.globe_back_fade_ = std::max(0.0f, j_render.at("globe_back_fade").get<float>());
  }
  if (j_render.contains("ev_mode")) {
    j_render.at("ev_mode").get_to(render.ev_mode_);
  }
  // No unknown-value branch here on purpose: get_to reaches RenderConfig::Tone's hand-written
  // from_json (render_config.cpp), which owns both halves of that decision — the warning and the
  // fall back to "screen". Repeating either here would give the rule two owners.
  if (j_render.contains("tone")) {
    j_render.at("tone").get_to(render.tone_);
  }
  // Same shape as "tone": the warning and the fall back live in DisplayMode's from_json.
  if (j_render.contains("display_mode")) {
    j_render.at("display_mode").get_to(render.display_mode_);
  }

  if (j_render.contains("grid")) {
    const auto& j_grid = j_render.at("grid");
    // "central" is the pre-rename spelling of "angular_dist" (both mean "angular distance from
    // the sun"). Read unconditionally with the new key winning, NOT behind a schema-version
    // branch. A version branch is what a rename needs when the same spelling means different
    // things on either side of it; here the old key's value is exactly the new key's value, so
    // there is no version at which it has to be read differently and a branch would only add a
    // way to get it wrong. Only the new key is ever written (to_json in render_config.cpp).
    if (j_grid.contains("angular_dist")) {
      j_grid.at("angular_dist").get_to(render.angular_dist_grid_);
    } else if (j_grid.contains("central")) {
      j_grid.at("central").get_to(render.angular_dist_grid_);
    }
    // The axis-referenced twin. No legacy spelling: the key was born with this name.
    if (j_grid.contains("view_dist")) {
      j_grid.at("view_dist").get_to(render.view_dist_grid_);
    }
    if (j_grid.contains("elevation")) {
      j_grid.at("elevation").get_to(render.elevation_grid_);
    }
    if (j_grid.contains("longitude")) {
      j_grid.at("longitude").get_to(render.longitude_grid_);
    }
    if (j_grid.contains("display_overlay"))
      j_grid.at("display_overlay").get_to(render.display_overlay_);
    if (j_grid.contains("horizon_style"))
      j_grid.at("horizon_style").get_to(render.horizon_style_);
    if (j_grid.contains("horizon")) {
      j_grid.at("horizon").get_to(render.horizon_);
    }
    // The other three families' line switches. Nothing is written when the key is absent: the
    // members already default to true, which is what makes a document that predates these keys
    // render exactly as it did. Twin of the same three reads in scene_json_to_config.cpp.
    if (j_grid.contains("elevation_line")) {
      j_grid.at("elevation_line").get_to(render.elevation_grid_line_);
    }
    if (j_grid.contains("longitude_line")) {
      j_grid.at("longitude_line").get_to(render.longitude_grid_line_);
    }
    if (j_grid.contains("angular_dist_line")) {
      j_grid.at("angular_dist_line").get_to(render.angular_dist_grid_line_);
    }
    if (j_grid.contains("view_dist_line")) {
      j_grid.at("view_dist_line").get_to(render.view_dist_grid_line_);
    }
    // The three text-label switches. Read next to the lines they annotate rather than under a
    // "labels" object of their own: "grid.label" is a property of the grid, and nesting it one
    // level deeper would give one concept two paths into the same object.
    if (j_grid.contains("horizon_label")) {
      j_grid.at("horizon_label").get_to(render.horizon_label_);
    }
    if (j_grid.contains("label")) {
      j_grid.at("label").get_to(render.grid_label_);
    }
    if (j_grid.contains("angular_dist_label")) {
      j_grid.at("angular_dist_label").get_to(render.angular_dist_label_);
    }
    if (j_grid.contains("view_dist_label")) {
      j_grid.at("view_dist_label").get_to(render.view_dist_label_);
    }
    if (j_grid.contains("zenith_nadir")) {
      j_grid.at("zenith_nadir").get_to(render.zenith_nadir_);
    }
    // The marker family. Note what is NOT here: no rewriting of "zenith_nadir" into two markers_
    // entries. The arbitration between the two lives in RenderConsumer, so that every path which
    // produces a RenderConfig — this parser, scene_json_to_config.cpp's, and direct C++ construction — gets the
    // same rule instead of each producer having to remember to apply it.
    if (j_grid.contains("markers")) {
      // get_to appends element by element and rethrows on the first bad one, so a list whose third
      // entry names an unknown id leaves the first two behind. Cleared on the way out rather than
      // reasoned about: ParseRenderConfig's exception does abort the whole document today, but that
      // makes "no half-parsed markers_ escapes" a property of a caller several frames up instead of
      // of this function.
      try {
        j_grid.at("markers").get_to(render.markers_);
      } catch (...) {
        render.markers_.clear();
        throw;
      }
      // An array-level rule, so it cannot live in MarkerStyleParam::from_json. Rejected rather than
      // deduplicated: one marker has one colour, so a list naming a marker twice is a question with
      // no answer, and answering it silently by keeping either occurrence is the failure mode this
      // schema avoids everywhere else.
      MarkerRefId dup{};
      if (HasDuplicateMarkerId(render.markers_, &dup)) {
        render.markers_.clear();
        throw nlohmann::detail::out_of_range::create(404, "duplicate marker id in grid.markers", j_grid);
      }
    }
    if (j_grid.contains("markers_opacity")) {
      j_grid.at("markers_opacity").get_to(render.markers_opacity_);
    }
    if (j_grid.contains("markers_radius_px")) {
      j_grid.at("markers_radius_px").get_to(render.markers_radius_px_);
    }
  }

  // Design A: renderer-side ms_filter_ was removed (filter is applied
  // simulator-side via scattering.entries[].filter). Legacy renderer.filter
  // JSON keys are silently ignored for backward compatibility.

  return render;
}

// A filter naming a face its crystal's shape never has matches nothing through that face — which
// used to be silent. Warn, once per face, and leave the matching exactly as it is. A face whose
// label orbit under the filter's own P/B/D reaches a present face is not warned about: the filter
// matches through that face (CouldFilterMatchFace), so "3-6, symmetry P" on a rhombic section is a
// legitimate way to write the path.
static void WarnFilterFacesTheCrystalLacks(const ScatteringSetting& setting, IdType crystal_id, IdType filter_id,
                                           size_t layer_index) {
  const uint8_t symmetry = setting.filter_.symmetry_;
  const AxisDistribution& axis = setting.crystal_.axis_;
  for (IdType face : FilterFaceNumbers(setting.filter_)) {
    const bool could_match = std::visit(
        [&](const auto& param) { return CouldFilterMatchFace(param, axis, face, symmetry); }, setting.crystal_.param_);
    if (!could_match) {
      LOG_WARNING(
          "scene.scattering[{}]: filter {} names face {}, which crystal {} never has (its shape leaves that face "
          "no area, and the filter's symmetry maps it onto no face that has any); the filter matches no ray "
          "through it",
          layer_index, filter_id, face, crystal_id);
    }
  }
}

static MsInfo ParseScatteringInfo(const nlohmann::json& j_s, const ConfigManager& m, size_t layer_index) {
  static const FilterConfig kDefaultNoneFilter{ kInvalidId, FilterConfig::kSymNone, FilterConfig::kFilterIn,
                                                NoneFilterParam{} };
  MsInfo ms{};
  // A "filter" key HERE (on the layer, not on an entry) is ignored as an unknown key — but it is
  // the likeliest typo around filters, because the binding spelling "filter" lives one level down
  // on each entry and sits right next to the layer's own fields. Ignored-in-silence is exactly the
  // failure mode ParseRenderConfig's "background_color" comment describes; same disposition: say
  // it, change nothing.
  if (j_s.contains("filter")) {
    LOG_WARNING(
        "scene.scattering[{}]: key \"filter\" has no effect here — filters are declared top-level and bound per "
        "entry, on scene.scattering[{}].entries[].\"filter\"",
        layer_index, layer_index);
  }
  // "prob" is required. It used to be optional, silently taking MsInfo's value-initialized 0.0f —
  // an implicit default that was never a written contract, which is exactly how a downstream
  // loader came to mirror a different value. The message names the layer because a config can
  // have several, and states the historical default because this is a contract narrowing: a
  // hand-written config outside this repo cannot be enumerated, so the error is the only
  // migration guidance its author will ever get.
  if (!j_s.contains("prob")) {
    throw std::invalid_argument("scene.scattering[" + std::to_string(layer_index) +
                                "] is missing required field \"prob\" (multi-scattering probability). "
                                "The historical default was 0.0; add \"prob\": 0 explicitly to keep that behavior.");
  }
  j_s.at("prob").get_to(ms.prob_);

  for (const auto& j_entry : j_s.at("entries")) {
    IdType crystal_id = j_entry.at("crystal").get<IdType>();
    ScatteringSetting setting{ kDefaultNoneFilter, m.crystals_.at(crystal_id), 100.0f };

    if (j_entry.contains("population"))
      setting.population_ = ColorId(j_entry.at("population"));
    if (j_entry.contains("proportion")) {
      j_entry.at("proportion").get_to(setting.crystal_proportion_);
    }
    if (j_entry.contains("filter")) {
      IdType filter_id = j_entry.at("filter").get<IdType>();
      setting.filter_ = m.filters_.at(filter_id);
      WarnFilterFacesTheCrystalLacks(setting, crystal_id, filter_id, layer_index);
    }

    ms.setting_.emplace_back(std::move(setting));
  }

  return ms;
}

SceneConfig ParseSceneConfig(const nlohmann::json& j_scene, const ConfigManager& m) {
  SceneConfig scene{};

  // Twin of the layer-level check in ParseScatteringInfo: a "filter" key on the scene object is
  // ignored as an unknown key, and writing it here is the natural hand-authoring mistake of
  // declaring filters one level too deep. The value is dropped either way; the warning is the
  // only thing that can tell the author.
  if (j_scene.contains("filter")) {
    LOG_WARNING(
        "scene: key \"filter\" has no effect here — declare filters top-level and bind them per entry, on "
        "scene.scattering[].entries[].\"filter\"");
  }

  const auto& j_ray_num = j_scene.at("ray_num");
  if (j_ray_num.is_string() && j_ray_num.get<std::string>() == "infinite") {
    scene.ray_num_ = kInfSize;
  } else if (j_ray_num.is_number_integer() &&
             (j_ray_num.is_number_unsigned() ? j_ray_num.get<uint64_t>() > 0 : j_ray_num.get<int64_t>() > 0)) {
    scene.ray_num_ = j_ray_num.get<size_t>();
  } else {
    throw std::invalid_argument("scene.ray_num must be \"infinite\" or a positive integer (> 0)");
  }

  j_scene.at("max_hits").get_to(scene.max_hits_);
  if (scene.max_hits_ == 0 || scene.max_hits_ > kMaxHits) {
    throw std::invalid_argument("max_hits must be in [1, " + std::to_string(kMaxHits) + "]");
  }

  // Optional GPU K-shape pool clock. Absent -> keeps the member default (0 =
  // disabled). Read into a signed type first so a negative literal is rejected
  // rather than wrapping to a huge size_t. Safe domain is {0} U [1, kGeomClockMax];
  // out-of-range values are rejected (not silently clamped) so an over-large
  // request surfaces at parse time instead of quietly running at a different K.
  if (j_scene.contains("geom_clock")) {
    long long geom_clock = j_scene.at("geom_clock").get<long long>();
    if (geom_clock < 0 || geom_clock > static_cast<long long>(kGeomClockMax)) {
      throw std::invalid_argument("geom_clock must be 0 (disabled) or in [1, " + std::to_string(kGeomClockMax) + "]");
    }
    scene.geom_clock_ = static_cast<size_t>(geom_clock);
  }

  // Optional ray-allocation mode. Absent -> proportional (today's behavior). The enum codec
  // maps an unrecognized string to proportional as well, silently — and because "adaptive" is
  // the only thing anyone would type here on purpose, a typo hands back exactly the noisy
  // image the author was trying to leave. Falling back stays the behavior (a malformed value
  // must not make the config unloadable), but it is announced.
  if (j_scene.contains("ray_allocation")) {
    const auto& j_alloc = j_scene.at("ray_allocation");
    const std::string alloc_str = j_alloc.is_string() ? j_alloc.get<std::string>() : std::string{};
    if (alloc_str != "proportional" && alloc_str != "adaptive") {
      LOG_WARNING(
          "scene.ray_allocation: unrecognized value {} ignored; falling back to \"proportional\" "
          "(accepted values: \"proportional\", \"adaptive\")",
          j_alloc.dump());
    }
    j_alloc.get_to(scene.ray_allocation_);
  }

  scene.light_source_ = j_scene.at("light_source").get<LightSourceConfig>();

  const auto& j_scattering = j_scene.at("scattering");
  for (size_t i = 0; i < j_scattering.size(); i++) {
    scene.ms_.emplace_back(ParseScatteringInfo(j_scattering[i], m, i));
  }

  if (scene.light_source_.lamp_) {
    // All layers have already been parsed and their references resolved. Solver-specific
    // compatibility applies only to participating layers; dormant definitions remain authored data.
    const auto lamp = MakeDivergentLamp(*scene.light_source_.lamp_);
    for (size_t layer_index = 0; layer_index < scene.ActiveLayerCount(); ++layer_index) {
      const auto& layer = scene.ms_[layer_index];
      for (size_t entry_index = 0; entry_index < layer.setting_.size(); ++entry_index) {
        const auto& setting = layer.setting_[entry_index];
        const auto& axis = setting.crystal_.axis_;
        const std::string location =
            " (Layer " + std::to_string(layer_index + 1) + ", Entry " + std::to_string(entry_index + 1) + ")";
        const auto has_direction = [](const SimpleFilterParam& param) {
          return std::holds_alternative<DirectionFilterParam>(param);
        };
        bool direction = false;
        if (const auto* simple = std::get_if<SimpleFilterParam>(&setting.filter_.param_)) {
          direction = has_direction(*simple);
        } else {
          for (const auto& clause : std::get<ComplexFilterParam>(setting.filter_.param_).filters_) {
            for (const auto& term : clause) {
              direction |= has_direction(term.second);
            }
          }
        }
        if (direction) {
          throw std::invalid_argument("lamp scenes do not support direction filters" + location);
        }
        const char* error = AxisPoseDensityError(axis);
        if (*error != '\0') {
          throw std::invalid_argument(std::string("lamp orientation: ") + error + location);
        }
        if (divergent::SelectSampler(lamp, DivergentOrientationSupport(axis)) == divergent::Sampler::kUnsupported) {
          throw std::invalid_argument(std::string("lamp orientation unsupported: azimuth must be continuous; "
                                                  "near-overhead lamps require free zenith and roll") +
                                      location);
        }
      }
    }
  }
  return scene;
}


void from_json(const nlohmann::json& j, ConfigManager& m) {
  // Crystals
  for (const auto& j_crystal : j.at("crystal")) {
    IdType id = j_crystal.at("id").get<IdType>();
    // The parsers below know which FIELD they rejected but not which crystal it belonged to — the
    // id is only in scope here, and an ADL-dispatched from_json takes no extra argument to carry
    // it down. So the id is prepended on the way out instead. Only our own std::invalid_argument
    // is relabelled: nlohmann's exceptions pass through untouched, keeping every other
    // malformed-config path exactly as it was.
    try {
      m.crystals_.emplace(id, j_crystal.get<CrystalConfig>());
    } catch (const std::invalid_argument& e) {
      throw std::invalid_argument("crystal[id=" + std::to_string(id) + "]: " + e.what());
    }
  }

  // Filters (two passes: simple first, then complex)
  for (const auto& j_filter : j.at("filter")) {
    if (j_filter.at("type") == "complex") {
      continue;
    }
    IdType id = j_filter.at("id").get<IdType>();
    m.filters_.emplace(id, j_filter.get<FilterConfig>());
  }
  for (const auto& j_filter : j.at("filter")) {
    if (j_filter.at("type") != "complex") {
      continue;
    }
    IdType id = j_filter.at("id").get<IdType>();
    auto complex_filter = j_filter.get<FilterConfig>();

    const auto& cmp = j_filter.at("composition");
    ComplexFilterParam p;
    for (const auto& c : cmp) {
      std::vector<std::pair<IdType, SimpleFilterParam>> f;
      for (const auto& cc : c) {
        IdType fid = cc.get<IdType>();
        const auto& p = m.filters_.at(fid).param_;
        f.emplace_back(fid, std::get<SimpleFilterParam>(p));
      }
      p.filters_.emplace_back(f);
    }
    complex_filter.param_ = p;
    m.filters_.emplace(id, complex_filter);
  }

  // Renderers
  for (const auto& j_render : j.at("render")) {
    auto renderer = ParseRenderConfig(j_render, m);
    m.renderers_.emplace(renderer.id_, renderer);
  }

  // Scene (single object, light_source inlined)
  m.scene_ = ParseSceneConfig(j.at("scene"), m);

  // Raypath color (task-336.1) — optional. Missing key ⇒ empty entries_ (zero
  // regression on pre-336 configs).
  if (j.contains("raypath_color")) {
    j.at("raypath_color").get_to(m.raypath_color_);
  }
  if (m.scene_.light_source_.lamp_) {
    for (const auto& cls : m.raypath_color_.classes_) {
      for (const auto& match : cls.match_) {
        if (match.layer_ < m.scene_.ActiveLayerCount() &&
            std::holds_alternative<DirectionFilterParam>(match.predicate_)) {
          throw std::invalid_argument("lamp scenes do not support direction predicates in raypath_color (Layer " +
                                      std::to_string(match.layer_ + 1) + ")");
        }
      }
    }
  }

  // A top-level filter nothing binds is inert: the config loads, renders, and its output is
  // byte-identical to the same document without the filter — with no line anywhere saying so.
  // "Bound" means REACHABLE, not mentioned: roots are the entries' own filter bindings, edges are
  // bound complex filters to their members, so a simple filter referenced only by an unbound
  // complex filter is just as inert as one never named at all. The walk is one hop wide in effect
  // but written as a plain BFS because the graph it walks is exactly this shallow: pass 2 above
  // resolves complex members through filters_.at into SimpleFilterParam, so a loadable config
  // cannot contain complex-to-complex references. Aggregated into a single line on purpose — a
  // library-style config declares several filters at once, and one per id would turn one mistake
  // into a wall. A config cannot say whether an unbound filter is a forgotten binding or a
  // deliberate library entry; the warning states the fact either way, and both authors need it.
  {
    std::set<IdType> reachable;
    std::deque<IdType> pending;
    for (const auto& ms : m.scene_.ms_) {
      for (const auto& setting : ms.setting_) {
        if (setting.filter_.id_ != kInvalidId && reachable.insert(setting.filter_.id_).second) {
          pending.push_back(setting.filter_.id_);
        }
      }
    }
    while (!pending.empty()) {
      const auto it = m.filters_.find(pending.front());
      pending.pop_front();
      if (it == m.filters_.end()) {
        continue;
      }
      if (const auto* complex_param = std::get_if<ComplexFilterParam>(&it->second.param_)) {
        for (const auto& group : complex_param->filters_) {
          for (const auto& member : group) {
            if (reachable.insert(member.first).second) {
              pending.push_back(member.first);
            }
          }
        }
      }
    }
    std::vector<IdType> unbound;
    for (const auto& entry : m.filters_) {
      if (reachable.count(entry.first) == 0) {
        unbound.push_back(entry.first);
      }
    }
    if (!unbound.empty()) {
      std::string ids;
      for (IdType id : unbound) {
        if (!ids.empty()) {
          ids += ", ";
        }
        ids += std::to_string(id);
      }
      LOG_WARNING(
          "config: {} filter(s) declared but never bound: [{}] — a filter only takes effect when bound via "
          "scene.scattering[].entries[].\"filter\"; remove it if it is an unused library entry",
          unbound.size(), ids);
    }
  }
}

}  // namespace lumice
