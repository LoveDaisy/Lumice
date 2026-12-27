#include "presenter/scene_document.hpp"

#include <cmath>
#include <limits>
#include <set>

#include "presenter/filter_text.hpp"

namespace lumice::gui {

namespace {
constexpr double kLampDegrees = 180.0 / 3.14159265358979323846;
}
LampGroundCoordinates ReadLampGroundCoordinates(const LampConfig& lamp) {
  const double angle = lamp.altitude / kLampDegrees;
  return { std::abs(lamp.altitude) == 90 ? 0 : lamp.distance * std::cos(angle),
           lamp.eye_height + lamp.distance * std::sin(angle), lamp.eye_height, double(lamp.eye_height) + lamp.z_min,
           double(lamp.eye_height) + lamp.z_max };
}
void UpdateLampAim(LampConfig& lamp) {
  if (lamp.aim_at_observer) {
    lamp.beam_tilt = 90.0f - lamp.altitude;
    lamp.beam_azimuth = 0;
  }
}

const char* LampMediumNotice(const SceneDocument& scene) {
  if (!scene.use_lamp)
    return nullptr;
  const auto& lamp = scene.lamp;
  if (lamp.has_z_min && lamp.has_z_max && lamp.z_min > lamp.z_max)
    return "Invalid layer order: lower height exceeds upper height. Values kept; correct before Run.";
  if (lamp.range != 0 || lamp.extinction_per_km != 0 || (lamp.has_z_min && lamp.has_z_max))
    return nullptr;
  // BeamAxis.z = -cos(tilt). A cone strictly below/above the horizontal, together with
  // the opposing height bound, encloses a finite illuminated region even for a finite ball lamp.
  // Keep tangency conservative. This advisory is not an exhaustive support or convergence test:
  // two height bounds still permit horizontal reach, and crystal paths may exclude the far field.
  if (lamp.beam_enabled && ((lamp.has_z_min && lamp.beam_tilt + lamp.beam_half_angle < 90) ||
                            (lamp.has_z_max && lamp.beam_tilt - lamp.beam_half_angle > 90)))
    return nullptr;
  return "Unlimited reach without extinction: distant crystals may produce sparse, bright contributions. "
         "In Lamp Scene, try Range 100 m or realistic Extinction (e.g. 1 /km); height bounds or beam direction "
         "can also help. These change the physical scene.";
}
bool EditLampCoordinate(LampConfig& lamp, LampCoordinate coordinate, double value) {
  const auto representable = [](double v) {
    return std::isfinite(v) && std::abs(v) <= std::numeric_limits<float>::max();
  };
  if (!representable(value))
    return false;
  auto ground = ReadLampGroundCoordinates(lamp);
  LampConfig next = lamp;
  bool position = false;
  switch (coordinate) {
    case LampCoordinate::kGroundDistance:
      if (value < 0 || value == ground.distance)
        return false;
      ground.distance = value;
      position = true;
      break;
    case LampCoordinate::kHeight:
      if (value == ground.height)
        return false;
      ground.height = value;
      position = true;
      break;
    case LampCoordinate::kEyeHeight:
      next.eye_height = static_cast<float>(value);
      if (next.eye_height == lamp.eye_height)
        return false;
      if (!representable(ground.lower_height - next.eye_height) ||
          !representable(ground.upper_height - next.eye_height))
        return false;
      // Translate retained disabled bounds too, so enabling one never moves the layer.
      next.z_min = ground.lower_height - next.eye_height;
      next.z_max = ground.upper_height - next.eye_height;
      position = true;
      break;
    case LampCoordinate::kAltitude:
      if (value < -90 || value > 90 || value == lamp.altitude)
        return false;
      next.altitude = value;
      break;
    case LampCoordinate::kEyeDistance:
      if (value < 0 || value == lamp.distance)
        return false;
      next.distance = value;
      break;
    case LampCoordinate::kLowerHeight:
      if (!representable(value - lamp.eye_height))
        return false;
      next.z_min = value - lamp.eye_height;
      break;
    case LampCoordinate::kUpperHeight:
      if (!representable(value - lamp.eye_height))
        return false;
      next.z_max = value - lamp.eye_height;
      break;
  }
  if (position) {
    const double vertical = ground.height - next.eye_height;
    const double distance = std::hypot(ground.distance, vertical);
    if (distance > std::numeric_limits<float>::max())
      return false;
    next.distance = distance;
    // At the eye the direction is undefined; retain the last explicit altitude.
    if (distance != 0)
      next.altitude = std::atan2(vertical, ground.distance) * kLampDegrees;
  }
  if (!std::isfinite(next.eye_height) || !std::isfinite(next.distance) || !std::isfinite(next.altitude) ||
      !std::isfinite(next.z_min) || !std::isfinite(next.z_max))
    return false;
  if (next.eye_height == lamp.eye_height && next.distance == lamp.distance && next.altitude == lamp.altitude &&
      next.z_min == lamp.z_min && next.z_max == lamp.z_max)
    return false;
  UpdateLampAim(next);
  lamp = std::move(next);
  return true;
}

void SceneDocument::AssignLinkedFilter(int crystal_id, std::optional<int> previous, std::optional<int> next) {
  for (auto& layer : layers) {
    for (auto& entry : layer.entries) {
      if (entry.crystal_id == crystal_id && entry.filter_id == previous) {
        entry.filter_id = next;
      }
    }
  }
}

void SceneDocument::EnsureEntityIds() {
  for (const auto& layer : layers) {
    next_layer_id = std::max(next_layer_id, layer.id.value + 1);
    for (const auto& entry : layer.entries) {
      next_entry_id = std::max(next_entry_id, entry.id.value + 1);
    }
  }
  std::set<LayerId> layer_ids;
  std::set<EntryId> entry_ids;
  for (auto& layer : layers) {
    if (layer.id.value == 0 || !layer_ids.insert(layer.id).second) {
      layer.id = LayerId{ next_layer_id++ };
      layer_ids.insert(layer.id);
    }
    for (auto& entry : layer.entries) {
      if (entry.id.value == 0 || !entry_ids.insert(entry.id).second) {
        entry.id = NewEntryId();
        entry_ids.insert(entry.id);
      }
    }
  }
}

SceneDocument::Position SceneDocument::Locate(EntryId id) const {
  if (id.value == 0) {
    return {};
  }
  for (size_t li = 0; li < layers.size(); ++li) {
    for (size_t ei = 0; ei < layers[li].entries.size(); ++ei) {
      if (layers[li].entries[ei].id == id) {
        return { static_cast<int>(li), static_cast<int>(ei) };
      }
    }
  }
  return {};
}

const EntryCard* SceneDocument::Find(EntryId id) const {
  const auto p = Locate(id);
  return p.layer_idx < 0 ? nullptr : &layers[p.layer_idx].entries[p.entry_idx];
}

EntryCard* SceneDocument::Find(EntryId id) {
  return const_cast<EntryCard*>(static_cast<const SceneDocument&>(*this).Find(id));
}

SummandText CompileSummand(std::string text, int kind) {
  const bool valid = ValidateSummandText(text, static_cast<LUMICE_CrystalKind>(kind)).state == LUMICE_RAYPATH_VALID;
  auto factors = valid ? ParseSummandText(text) : std::vector<Factor>{};
  return { std::move(text), std::move(factors) };
}

std::vector<Layer> CompiledLayers(const std::vector<Layer>& layers,
                                  const StableIdPool<FilterId, FilterConfig>& filters) {
  auto out = layers;
  for (auto& layer : out) {
    for (auto& entry : layer.entries) {
      if (entry.filter_id &&
          (!filters.Contains(*entry.filter_id) || CompiledFilter(filters[*entry.filter_id]).param.empty())) {
        entry.filter_id.reset();
      }
    }
  }
  return out;
}

FilterConfig FilterForProject(const FilterConfig& filter) {
  FilterConfig out = filter;
  const bool omitted_solo = std::any_of(out.param.begin(), out.param.end(),
                                        [](const auto& row) { return row.participation.solo && row.factors.empty(); });
  out.param.erase(
      std::remove_if(out.param.begin(), out.param.end(), [](const auto& row) { return row.factors.empty(); }),
      out.param.end());
  if (omitted_solo) {
    for (auto& row : out.param) {
      row.participation = { false, false, row.participation.enabled || row.participation.restore_enabled };
    }
  }
  return out;
}

FilterConfig CompiledFilter(const FilterConfig& filter) {
  FilterConfig out = filter;
  const bool solo = HasFilterSolo(out.param);
  out.param.erase(
      std::remove_if(out.param.begin(), out.param.end(), [solo](const SummandText& row) { return !row.Active(solo); }),
      out.param.end());
  for (auto& row : out.param) {
    row.text.clear();
    row.participation = {};
  }
  return out;
}

bool CompiledFiltersEqual(const StableIdPool<FilterId, FilterConfig>& a,
                          const StableIdPool<FilterId, FilterConfig>& b) {
  const auto project = [](const auto& pool) {
    std::vector<FilterConfig> values;
    for (const auto& f : pool) {
      auto compiled = CompiledFilter(f);
      if (!compiled.param.empty()) {
        values.push_back(std::move(compiled));
      }
    }
    return values;
  };
  const auto left = project(a);
  const auto right = project(b);
  if (left.size() != right.size()) {
    return false;
  }
  for (size_t i = 0; i < left.size(); ++i) {
    if (left[i] != right[i]) {
      return false;
    }
    for (size_t j = 0; j < left[i].param.size(); ++j) {
      if (left[i].param[j].factors != right[i].param[j].factors) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace lumice::gui
