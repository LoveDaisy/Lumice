#include "presenter/color_class_presenter.hpp"

#include <algorithm>
#include <numeric>

#include "include/lumice_scene.h"
#include "presenter/document_json.hpp"

namespace lumice::gui {
namespace {
bool SingleColorAtom(const SummandText& row) {
  return row.factors.size() == 1 && CountFactorAlternatives(row.factors.front()) == 1;
}

ColorClassRefConfig NewRef(int layer, int crystal) {
  ColorClassRefConfig ref;
  ref.layer_idx = layer;
  ref.crystal_pool_id = crystal;
  // Creation defaults differ deliberately from missing-key legacy deserialization.
  ref.sym_p = ref.sym_b = ref.sym_d = true;
  return ref;
}
}  // namespace

void CompactZOrder(SceneDocument& state) {
  const auto phys_by_rank = ColorClassDisplayOrder(state);
  const size_t n = phys_by_rank.size();
  for (size_t rank = 0; rank < n; rank++) {
    state.raypath_color[phys_by_rank[rank]].z_order = static_cast<int>(rank);
  }
}

void SwapZOrder(SceneDocument& state, size_t a, size_t b) {
  if (a >= state.raypath_color.size() || b >= state.raypath_color.size() || a == b) {
    return;
  }
  std::swap(state.raypath_color[a].z_order, state.raypath_color[b].z_order);
}

void SetRefMatchAll(ColorClassRefConfig& ref, bool match_all) {
  ref.match_all = match_all;
}

bool IsRefSymmetryEditable(const ColorClassRefConfig& ref) {
  return !ref.match_all;
}

void HandleEyeClick(std::vector<ColorClassConfig>& classes, size_t phys, bool alt_down) {
  if (phys >= classes.size()) {
    return;
  }
  if (!alt_down) {
    classes[phys].visible = !classes[phys].visible;
    return;
  }
  const bool was_solo = classes[phys].solo;
  for (auto& c : classes) {
    c.solo = false;
  }
  if (!was_solo) {
    classes[phys].solo = true;
  }
}

GuiValidationResult ValidateSingleAtomText(const std::string& text) {
  const std::string trimmed = TrimRaypathSegment(text);
  if (trimmed.empty()) {
    return GuiValidationResult{ LUMICE_RAYPATH_VALID, {} };
  }
  // A class can span crystal kinds; validate the union of legal faces, not one placement's kind.
  auto base = ValidateSummandText(trimmed, LUMICE_CRYSTAL_PYRAMID);
  if (base.state != LUMICE_RAYPATH_VALID) {
    return base;
  }
  const auto factors = ParseSummandText(trimmed);
  if (factors.size() != 1 || CountFactorAlternatives(factors[0]) != 1) {
    return GuiValidationResult{ LUMICE_RAYPATH_INVALID, "single-atom only — use combine:all across refs for AND" };
  }
  return GuiValidationResult{ LUMICE_RAYPATH_VALID, {} };
}

ColorClassConfig BuildClassFromFilter(int layer_idx, int crystal_pool_id, const FilterConfig& f, int& skipped_rows) {
  ColorClassConfig cls;
  cls.combine = LUMICE_COLOR_COMBINE_ANY;
  skipped_rows = 0;
  const bool solo = HasFilterSolo(f.param);
  for (const auto& row : f.param) {
    if (!row.Active(solo)) {
      continue;
    }
    if (!SingleColorAtom(row)) {
      skipped_rows++;
      continue;
    }
    auto ref = NewRef(layer_idx, crystal_pool_id);
    ref.match_all = row.text.empty();
    ref.predicate_text = row.text;
    cls.match.push_back(ref);
  }
  return cls;
}

std::vector<int> CrystalPoolsInLayer(const SceneDocument& state, int layer_idx) {
  std::vector<int> out;
  if (layer_idx < 0 || static_cast<size_t>(layer_idx) >= state.layers.size()) {
    return out;
  }
  for (const auto& entry : state.layers[static_cast<size_t>(layer_idx)].entries) {
    if (std::find(out.begin(), out.end(), entry.crystal_id) == out.end()) {
      out.push_back(entry.crystal_id);
    }
  }
  return out;
}

ColorRefResolution ResolveColorRef(const SceneDocument& state, const ColorClassRefConfig& ref) {
  if (ref.layer_idx < 0 || static_cast<size_t>(ref.layer_idx) >= state.layers.size()) {
    return ColorRefResolution::kLayerMissing;
  }
  const auto pools = CrystalPoolsInLayer(state, ref.layer_idx);
  if (std::find(pools.begin(), pools.end(), ref.crystal_pool_id) == pools.end()) {
    return ColorRefResolution::kCrystalNotInLayer;
  }
  return ColorRefResolution::kResolved;
}

bool NoVisibleMatchedColorClass(const SceneDocument& state, const std::vector<int>& signal_flags) {
  const bool any_solo = AnySolo(state.raypath_color);
  bool any_configured_known = false;
  for (size_t i = 0; i < state.raypath_color.size(); i++) {
    const auto& cls = state.raypath_color[i];
    if (cls.match.empty()) {
      continue;
    }
    if (i >= signal_flags.size()) {
      continue;
    }
    any_configured_known = true;
    if (signal_flags[i] != 0 && EffectiveVisible(cls, any_solo)) {
      return false;
    }
  }
  return any_configured_known;
}

std::vector<size_t> ColorClassDisplayOrder(const SceneDocument& document) {
  std::vector<size_t> order(document.raypath_color.size());
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return document.raypath_color[a].z_order < document.raypath_color[b].z_order;
  });
  return order;
}

bool AnySolo(const std::vector<ColorClassConfig>& classes) {
  return std::any_of(classes.begin(), classes.end(), [](const auto& cls) { return cls.solo; });
}
bool EffectiveVisible(const ColorClassConfig& cls, bool any_solo) {
  return any_solo ? cls.solo : cls.visible;
}

std::vector<ColorFilterPlacement> CollectPlacementsWithFilter(const SceneDocument& document) {
  std::vector<ColorFilterPlacement> out;
  for (size_t li = 0; li < document.layers.size(); ++li) {
    const auto& entries = document.layers[li].entries;
    for (size_t ei = 0; ei < entries.size(); ++ei) {
      const auto& entry = entries[ei];
      if (entry.filter_id && document.filters.Contains(*entry.filter_id) &&
          !CompiledFilter(document.filters[*entry.filter_id]).param.empty()) {
        out.push_back({ static_cast<int>(li), static_cast<int>(ei), entry.crystal_id, *entry.filter_id });
      }
    }
  }
  return out;
}

std::optional<size_t> PopulationPaint(const SceneDocument& document, EntryId id) {
  std::optional<size_t> result;
  if (id.value && document.exclusive_colors) {
    for (size_t i = 0; i < document.raypath_color.size(); ++i) {
      const auto& cls = document.raypath_color[i];
      if (cls.IsPopulationBase() && cls.population == id.value &&
          (!result || cls.created > document.raypath_color[*result].created))
        result = i;
    }
  }
  return result;
}

std::optional<size_t> FindPaint(const SceneDocument& document, uint32_t created) {
  for (size_t i = 0; i < document.raypath_color.size(); ++i)
    if (document.raypath_color[i].created == created)
      return i;
  return std::nullopt;
}

std::string ColorFactorText(const Factor& factor) {
  if (const auto* ee = std::get_if<EntryExitParams>(&factor))
    return FormatEntryExitFactorText(*ee, /*omit_wildcard_entry=*/true);
  return FormatFactor(factor);
}

std::string ValidateColorCondition(const std::string& text) {
  if (TrimRaypathSegment(text).empty())
    return "Enter a condition or select Whole.";
  const auto validation = ValidateSingleAtomText(text);
  if (validation.state != LUMICE_RAYPATH_VALID)
    return validation.message.empty() ? "Incomplete condition" : validation.message;
  const auto factors = ParseSummandText(text);
  if (const auto* path = std::get_if<RaypathParams>(&factors.front())) {
    const auto paths = ParseRaypathTextMultiSegment(path->raypath_text);
    if (paths.empty() || paths.front().empty())
      return "Enter a valid path.";
    if (paths.front().size() > kExclusiveMaxFaces)
      return "Colors supports paths of up to " + std::to_string(kExclusiveMaxFaces) + " faces.";
  } else {
    const auto& ee = std::get<EntryExitParams>(factors.front());
    if (ee.min_len > kEELenAbsoluteMax || ee.max_len > kEELenAbsoluteMax)
      return "Length must be between 1 and " + std::to_string(kEELenAbsoluteMax) + ".";
  }
  return {};
}

ColorClassRefConfig NewPopulationCondition(uint32_t population, std::string predicate) {
  auto ref = NewRef(-1, -1);
  ref.population = population;
  ref.match_all = predicate.empty();
  ref.predicate_text = std::move(predicate);
  return ref;
}

std::string CopyFilterConditions(const FilterConfig& filter, uint32_t population, ColorClassConfig& result) {
  if (filter.action != 0)
    return "Filter Out excludes these paths. Use population color instead.";
  // Invalid drafts do not participate in the engine. Refuse a selected draft
  // explicitly rather than making a partial copy look complete.
  const bool solo = HasFilterSolo(filter.param);
  for (const auto& row : filter.param) {
    if (row.participation.Selected(solo) && row.factors.empty())
      return "Finish the filter draft in Edit Entry before copying.";
  }
  ColorClassConfig copy;
  const auto active = CompiledFilter(filter);
  for (const auto& row : active.param) {
    if (!SingleColorAtom(row))
      return "Compound filter rows cannot be copied as single conditions. Use population color instead.";
    auto ref = NewPopulationCondition(population, ColorFactorText(row.factors.front()));
    ref.sym_p = filter.sym_p;
    ref.sym_b = filter.sym_b;
    ref.sym_d = filter.sym_d;
    if (!ref.match_all) {
      const auto error = ValidateColorCondition(ref.predicate_text);
      if (!error.empty())
        return error + " Use population color instead.";
    }
    copy.match.push_back(std::move(ref));
  }
  if (copy.match.empty())
    return "No filter conditions to copy. Use population color instead.";
  if (copy.match.size() > kExclusiveMaxPerGroup)
    return "Too many filter rows. Use population color instead.";
  result = std::move(copy);
  return {};
}

std::string ColorClassPresenter::CheckCapacity(size_t count) const {
  if (document_.LegacyColors())
    return "Legacy multi-match colors: edit classes in Colors. Population paint requires exclusive assignment.";
  if (document_.raypath_color.size() + count > kExclusiveMaxClasses)
    return "Colors supports " + std::to_string(kExclusiveMaxClasses) +
           " rules including population colors. Remove a rule first.";
  for (const auto& cls : document_.raypath_color)
    if (cls.created > UINT32_MAX - count)
      return "No creation IDs left.";
  return {};
}

size_t ColorClassPresenter::Assign(ColorClassConfig cls, HaloColor color) {
  assert(CheckCapacity().empty());
  document_.exclusive_colors = true;
  cls.created = 1;
  for (const auto& existing : document_.raypath_color)
    cls.created = std::max(cls.created, existing.created + 1);
  std::copy(color.begin(), color.end(), cls.color);
  return AddClass(std::move(cls));
}

void ColorClassPresenter::RestoreNatural(EntryId id) {
  if (!document_.exclusive_colors || !id.value)
    return;
  // Imported projects can have multiple bases for one population. Removing only
  // the current winner would reveal an older base instead of natural light.
  auto& classes = document_.raypath_color;
  classes.erase(std::remove_if(classes.begin(), classes.end(),
                               [&](const auto& cls) { return cls.IsPopulationBase() && cls.population == id.value; }),
                classes.end());
  CompactZOrder(document_);
}

void ColorClassPresenter::RemoveMissingBases() {
  auto& classes = document_.raypath_color;
  for (size_t i = classes.size(); i-- > 0;) {
    if (classes[i].IsPopulationBase() && !document_.Find(EntryId{ classes[i].population }))
      DeleteClass(i);
  }
  // A custom condition is never dropped: that could silently broaden an AND.
}

size_t ColorClassPresenter::AddClass(ColorClassConfig cls) {
  assert(!document_.exclusive_colors || cls.created != 0);
  cls.z_order = static_cast<int>(document_.raypath_color.size());
  document_.raypath_color.push_back(std::move(cls));
  return document_.raypath_color.size() - 1;
}
bool ColorClassPresenter::DeleteClass(size_t physical) {
  if (physical >= document_.raypath_color.size()) {
    return false;
  }
  document_.raypath_color.erase(document_.raypath_color.begin() + static_cast<std::ptrdiff_t>(physical));
  CompactZOrder(document_);
  return true;
}
void ColorClassPresenter::ClearClasses() {
  document_.raypath_color.clear();
}
bool ColorClassPresenter::MovePriority(size_t physical, int delta) {
  const auto order = ColorClassDisplayOrder(document_);
  const auto it = std::find(order.begin(), order.end(), physical);
  if (it == order.end()) {
    return false;
  }
  const auto destination = std::distance(order.begin(), it) + delta;
  if (destination < 0 || static_cast<size_t>(destination) >= order.size()) {
    return false;
  }
  return delta != 0 && InsertPriority(physical, order[static_cast<size_t>(destination)], delta > 0);
}
bool ColorClassPresenter::InsertPriority(size_t physical, size_t target, bool insert_after) {
  auto order = ColorClassDisplayOrder(document_);
  const auto from = std::find(order.begin(), order.end(), physical);
  const auto to = std::find(order.begin(), order.end(), target);
  if (from == order.end() || to == order.end()) {
    return false;
  }
  const auto gap = to + (insert_after ? 1 : 0);
  if (gap == from || gap == from + 1) {
    return false;
  }
  if (gap > from) {
    std::rotate(from, from + 1, gap);
  } else {
    std::rotate(gap, from, from + 1);
  }
  for (size_t rank = 0; rank < order.size(); ++rank) {
    document_.raypath_color[order[rank]].z_order = static_cast<int>(rank);
  }
  return true;
}
void ColorClassPresenter::AddRef(ColorClassConfig& cls) const {
  const auto pools = CrystalPoolsInLayer(document_, 0);
  cls.match.push_back(NewRef(0, pools.empty() ? 0 : pools.front()));
}
bool ColorClassPresenter::DeleteRef(ColorClassConfig& cls, size_t index) {
  if (index >= cls.match.size()) {
    return false;
  }
  cls.match.erase(cls.match.begin() + static_cast<std::ptrdiff_t>(index));
  return true;
}
bool ColorClassPresenter::SetCombine(ColorClassConfig& cls, int combine) {
  if (combine != LUMICE_COLOR_COMBINE_ANY && combine != LUMICE_COLOR_COMBINE_ALL) {
    return false;
  }
  cls.combine = combine;
  return true;
}
bool ColorClassPresenter::SetRefLayer(ColorClassRefConfig& ref, int layer) const {
  if (layer < 0 || static_cast<size_t>(layer) >= document_.layers.size()) {
    return false;
  }
  ref.layer_idx = layer;
  const auto pools = CrystalPoolsInLayer(document_, layer);
  if (!pools.empty() && std::find(pools.begin(), pools.end(), ref.crystal_pool_id) == pools.end()) {
    ref.crystal_pool_id = pools.front();
  }
  return true;
}
bool ColorClassPresenter::SetPredicate(ColorClassRefConfig& ref, const std::string& text) {
  if (ref.match_all || ValidateSingleAtomText(text).state != LUMICE_RAYPATH_VALID) {
    return false;
  }
  ref.predicate_text = text;
  return true;
}
size_t ColorClassPresenter::ImportFilter(const ColorFilterPlacement& placement, int& skipped_rows) {
  return AddClass(BuildClassFromFilter(placement.layer_idx, placement.crystal_pool_id,
                                       document_.filters[placement.filter_id], skipped_rows));
}

}  // namespace lumice::gui
