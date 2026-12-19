#include "config/color_gate_table.hpp"

#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "config/component_table.hpp"
// config_compare.hpp provides operator== for each SimpleFilterParam
// alternative (NoneFilterParam / RaypathFilterParam / EntryExitFilterParam /
// DirectionFilterParam / CrystalFilterParam). std::variant's default operator==
// forwards to these; clangd's unused-includes check misses this transitive
// dependency, so the include is required despite the warning.
// NOLINTNEXTLINE(misc-include-cleaner)
#include "config/config_compare.hpp"
#include "config/proj_config.hpp"
#include "config/raypath_color_config.hpp"
#include "util/logger.hpp"

namespace lumice {

namespace {

std::string FormatRef(const RaypathColorRef& r) {
  return "(layer=" + std::to_string(r.layer_) + ", crystal_id=" + std::to_string(r.crystal_) + ")";
}

// Verify (ref.layer_, ref.crystal_) is unambiguous — Design 2 §3.2 decision 2(b)
// throw-on-ambiguity. Returns nothing (side-effect: throws on ill-formed refs);
// callers do NOT need the resolved ci index (predicate evaluation runs against
// the physically-parallel color_spec, keyed by CrystalConfig::id_, not by ci).
void VerifyRefPlacementIsUnambiguous(const RaypathColorRef& ref, const SceneConfig& scene) {
  if (ref.layer_ >= scene.ms_.size()) {
    throw std::invalid_argument("raypath_color: layer index out of range " + FormatRef(ref));
  }
  const auto& layer = scene.ms_[ref.layer_];
  size_t match_count = 0;
  for (const auto& setting : layer.setting_) {
    if (setting.crystal_.id_ == ref.crystal_) {
      ++match_count;
    }
  }
  if (match_count == 0) {
    throw std::invalid_argument("raypath_color: no scattering setting with crystal_id " + std::to_string(ref.crystal_) +
                                " on layer " + std::to_string(ref.layer_) + " " + FormatRef(ref));
  }
  if (match_count >= 2) {
    throw std::invalid_argument(
        "raypath_color: crystal_id " + std::to_string(ref.crystal_) + " matches " + std::to_string(match_count) +
        " scattering settings on layer " + std::to_string(ref.layer_) +
        " — Design 2 requires per-placement crystal_id to be unique; use distinct CrystalConfig::id_s (geometry may "
        "still be identical). " +
        FormatRef(ref));
  }
}

}  // namespace

ColorGateTable BuildColorGateTable(const RaypathColorConfig& color_cfg, const SceneConfig& scene) {
  ColorGateTable table;
  std::map<uint32_t, std::pair<IdType, IdType>> placements;
  if (color_cfg.exclusive_) {
    for (size_t i = 0; i < scene.ms_.size(); ++i)
      for (const auto& e : scene.ms_[i].setting_) {
        if (e.population_ &&
            !placements.emplace(e.population_, std::make_pair(static_cast<IdType>(i), e.crystal_.id_)).second)
          throw std::invalid_argument("Colors: duplicate population");
      }
  }
  std::map<uint32_t, std::set<uint8_t>> groups;
  std::map<std::pair<uint32_t, uint8_t>, unsigned> per_group;
  size_t next_bit = 0;
  size_t overflow_count = 0;

  for (const auto& cc : color_cfg.classes_) {
    for (const auto& ref : cc.match_) {
      auto layer = ref.layer_;
      auto crystal = ref.crystal_;
      if (color_cfg.exclusive_) {
        if (!placements.count(ref.population_))
          throw std::invalid_argument("Colors: missing population");
        std::tie(layer, crystal) = placements.at(ref.population_);
        auto& group = groups[ref.population_];
        group.insert(ref.symmetry_);
        if (group.size() > 4)
          throw std::invalid_argument("Colors: more than four symmetry groups on one population");
      } else {
        if (ref.population_)
          throw std::invalid_argument("Colors: population requires exclusive assignment");
        VerifyRefPlacementIsUnambiguous(ref, scene);
      }

      // Structural dedup: same (layer, crystal_id, predicate, symmetry) reuses
      // the same bit. Symmetry is part of the dedup key because two refs that
      // share predicate literal but differ in symmetry match different
      // equivalence classes of raypaths (semantically distinct color-matching
      // criteria) and must occupy separate bits — otherwise two color classes
      // would "contaminate" each other's hits. Deliberate O(N*M) linear scan —
      // bit budget is capped at 64, so this loop is tiny.
      bool duplicate = false;
      for (const auto& existing : table.entries_) {
        if (existing.population_ == ref.population_ && existing.layer_ == layer && existing.crystal_id_ == crystal &&
            existing.predicate_ == ref.predicate_ && existing.symmetry_ == ref.symmetry_) {
          duplicate = true;
          break;
        }
      }
      if (duplicate) {
        continue;
      }

      if (color_cfg.exclusive_ && (next_bit >= 16 || ++per_group[{ ref.population_, ref.symmetry_ }] > 8))
        throw std::invalid_argument("Colors: exceeds 16 distinct refs or 8 per symmetry group");
      ColorGateEntry entry{};
      entry.layer_ = layer;
      entry.crystal_id_ = crystal;
      entry.population_ = ref.population_;
      entry.predicate_ = ref.predicate_;
      entry.symmetry_ = ref.symmetry_;
      if (next_bit < ComponentTable::kMaxBits) {
        entry.bit_ = static_cast<uint8_t>(next_bit);
        ++next_bit;
      } else {
        entry.bit_ = ComponentTable::kNoBit;
        ++overflow_count;
      }
      table.entries_.push_back(std::move(entry));
    }
  }

  if (overflow_count > 0) {
    LOG_WARNING("ColorGateTable: {} predicate(s) exceeded the {}-bit component budget and were assigned kNoBit",
                overflow_count, ComponentTable::kMaxBits);
  }
  // task-gui-feedback-affordances Step 5 (AC1): carry the drop count out for
  // the GUI modal surfacing (ServerImpl::CommitConfig persists it, then
  // LUMICE_GetColorOverflowInfo exposes it). Existing LOG_WARNING behavior
  // unchanged — this counter is additive, not a replacement.
  table.component_overflow_count_ = overflow_count;
  return table;
}

ColorGatePlacement ColorGatePlacementFor(const ColorGateTable& table, IdType layer, IdType crystal_id,
                                         uint32_t population) {
  ColorGatePlacement out;
  for (const auto& e : table.entries_) {
    if (e.layer_ != layer || e.crystal_id_ != crystal_id || (e.population_ && e.population_ != population)) {
      continue;
    }
    out.predicates_.push_back(e.predicate_);
    out.bits_.push_back(e.bit_);
    out.symmetries_.push_back(e.symmetry_);
  }
  return out;
}

ColorPlacementGrouping GroupPlacementBySymmetry(const ColorGatePlacement& placement) {
  ColorPlacementGrouping grouping;
  size_t n = placement.predicates_.size();
  grouping.group_of_.assign(n, 0);
  grouping.group_symmetry_.reserve(n);
  for (size_t k = 0; k < n; ++k) {
    uint8_t sym = placement.symmetries_[k];
    size_t gi = grouping.group_symmetry_.size();
    for (size_t i = 0; i < grouping.group_symmetry_.size(); ++i) {
      if (grouping.group_symmetry_[i] == sym) {
        gi = i;
        break;
      }
    }
    if (gi == grouping.group_symmetry_.size()) {
      grouping.group_symmetry_.push_back(sym);
    }
    grouping.group_of_[k] = gi;
  }
  return grouping;
}

}  // namespace lumice
