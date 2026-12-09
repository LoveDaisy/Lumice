#include "presenter/scene_document.hpp"

#include <set>

#include "presenter/filter_text.hpp"

namespace lumice::gui {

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

FilterConfig CompiledFilter(const FilterConfig& filter) {
  FilterConfig out = filter;
  out.param.erase(
      std::remove_if(out.param.begin(), out.param.end(), [](const SummandText& row) { return row.factors.empty(); }),
      out.param.end());
  for (auto& row : out.param) {
    row.text.clear();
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
