#include "presenter/entry_editor_presenter.hpp"

#include <cmath>
#include <nlohmann/json.hpp>

#include "include/lumice_editor.h"
#include "presenter/color_class_presenter.hpp"
#include "presenter/filter_text.hpp"
#include "presenter/shape_scalar_domain.hpp"

namespace lumice::gui {

bool ScatteringLayerEditable(const SceneDocument& document, int layer_index) {
  const auto count = LUMICE_GetActiveScatteringLayerCount(document.use_lamp ? LUMICE_LIGHT_LAMP : LUMICE_LIGHT_SUN,
                                                          document.layers.size());
  return layer_index >= 0 && static_cast<size_t>(layer_index) < count;
}
bool ScatteringSequenceEditable(const SceneDocument& document) {
  return LUMICE_GetActiveScatteringLayerCount(document.use_lamp ? LUMICE_LIGHT_LAMP : LUMICE_LIGHT_SUN, 2) == 2;
}

EntryId DocumentOps::AddEntry(LayerId layer_id, CrystalConfig crystal) {
  for (auto& layer : document_.layers) {
    if (layer.id == layer_id &&
        ScatteringLayerEditable(document_, static_cast<int>(&layer - document_.layers.data()))) {
      EntryCard entry;
      entry.id = document_.NewEntryId();
      entry.crystal_id = static_cast<int>(document_.crystals.Insert(std::move(crystal)).value);
      layer.entries.push_back(entry);
      return entry.id;
    }
  }
  return EntryId{};
}

bool DocumentOps::DeleteEntry(EntryId id) {
  const auto p = document_.Locate(id);
  if (!ScatteringLayerEditable(document_, p.layer_idx)) {
    return false;
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  if (entries.size() <= 1) {
    return false;
  }
  entries.erase(entries.begin() + p.entry_idx);
  return true;
}

bool DocumentOps::ReorderEntry(EntryId id, int destination) {
  const auto p = document_.Locate(id);
  if (!ScatteringLayerEditable(document_, p.layer_idx)) {
    return false;
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  if (destination < 0 || destination >= static_cast<int>(entries.size()) || destination == p.entry_idx) {
    return false;
  }
  if (destination > p.entry_idx) {
    std::rotate(entries.begin() + p.entry_idx, entries.begin() + p.entry_idx + 1, entries.begin() + destination + 1);
  } else {
    std::rotate(entries.begin() + destination, entries.begin() + p.entry_idx, entries.begin() + p.entry_idx + 1);
  }
  return true;
}

std::optional<EntryId> DocumentOps::CloneEntry(EntryId source) {
  const auto p = document_.Locate(source);
  if (!ScatteringLayerEditable(document_, p.layer_idx)) {
    return std::nullopt;
  }
  EntryCard copy = *document_.Find(source);
  // Snapshot every value before mutating either collection.
  const auto crystal = document_.crystals[copy.crystal_id];
  const auto filter = copy.filter_id ? std::optional<FilterConfig>{ document_.filters[*copy.filter_id] } : std::nullopt;
  copy.id = document_.NewEntryId();
  copy.crystal_id = static_cast<int>(document_.crystals.Insert(crystal).value);
  if (filter) {
    copy.filter_id = static_cast<int>(document_.filters.Insert(*filter).value);
  }
  auto& entries = document_.layers[p.layer_idx].entries;
  entries.insert(entries.begin() + p.entry_idx + 1, copy);
  return copy.id;
}

int DocumentOps::SharingCount(EntryId id) const {
  const auto* entry = document_.Find(id);
  if (!entry) {
    return 0;
  }
  int count = 0;
  for (const auto& layer : document_.layers) {
    for (const auto& other : layer.entries) {
      count += entry->crystal_id == other.crystal_id && entry->filter_id == other.filter_id;
    }
  }
  return count;
}

bool DocumentOps::LinkEntry(EntryId target, EntryId source) {
  if (!ScatteringLayerEditable(document_, document_.Locate(target).layer_idx) ||
      !ScatteringLayerEditable(document_, document_.Locate(source).layer_idx)) {
    return false;
  }
  auto* dst = document_.Find(target);
  const auto* src = document_.Find(source);
  if (!dst || !src || (dst->crystal_id == src->crystal_id && dst->filter_id == src->filter_id)) {
    return false;
  }
  dst->crystal_id = src->crystal_id;
  dst->filter_id = src->filter_id;
  return true;
}

bool DocumentOps::UnlinkEntry(EntryId id) {
  if (!ScatteringLayerEditable(document_, document_.Locate(id).layer_idx) || SharingCount(id) < 2) {
    return false;
  }
  auto& entry = *document_.Find(id);
  const auto crystal = document_.crystals[entry.crystal_id];
  const auto filter =
      entry.filter_id ? std::optional<FilterConfig>{ document_.filters[*entry.filter_id] } : std::nullopt;
  entry.crystal_id = static_cast<int>(document_.crystals.Insert(crystal).value);
  if (filter) {
    entry.filter_id = static_cast<int>(document_.filters.Insert(*filter).value);
  }
  return true;
}

bool EntryEditorPresenter::Select(EntryId id) {
  if (!ScatteringLayerEditable(document_, document_.Locate(id).layer_idx)) {
    return false;
  }
  session_.active_entry = id;
  return true;
}

void EntryEditorPresenter::Created(EntryId id) {
  session_.active_entry = id;
  session_.last_created_entry = id;
  ++session_.created_entry_seq;
}

EntryId EntryEditorPresenter::AddEntry(LayerId layer, CrystalConfig crystal) {
  const auto id = ops_.AddEntry(layer, std::move(crystal));
  if (id.value != 0) {
    Created(id);
  }
  return id;
}

std::optional<EntryId> EntryEditorPresenter::DuplicateEntry(EntryId source) {
  const auto id = ops_.CloneEntry(source);
  if (id) {
    Created(*id);
  }
  return id;
}

bool EntryEditorPresenter::DeleteEntry(EntryId id) {
  const auto p = document_.Locate(id);
  if (!ops_.DeleteEntry(id)) {
    return false;
  }
  ColorClassPresenter(document_).RemoveMissingBases();
  if (session_.active_entry == id) {
    const auto& entries = document_.layers[p.layer_idx].entries;
    session_.active_entry = entries[std::min(static_cast<size_t>(p.entry_idx), entries.size() - 1)].id;
  }
  if (session_.LinkSource() == id) {
    session_.armed_mode.Disarm();
  }
  return true;
}

const EntryCard* EntryEditorPresenter::ActiveEntry() const {
  return session_.active_entry ? document_.Find(*session_.active_entry) : nullptr;
}


EntryCard* EntryEditorPresenter::ActiveEntry() {
  return session_.active_entry &&
                 ScatteringLayerEditable(document_, document_.Locate(*session_.active_entry).layer_idx) ?
             document_.Find(*session_.active_entry) :
             nullptr;
}
CrystalConfig* EntryEditorPresenter::ActiveCrystal() {
  const auto* entry = ActiveEntry();
  return entry ? &document_.crystals[entry->crystal_id] : nullptr;
}
const FilterConfig* EntryEditorPresenter::ActiveFilter() const {
  const auto* entry = ActiveEntry();
  return entry && entry->filter_id ? &document_.filters[*entry->filter_id] : nullptr;
}
void EntryEditorPresenter::SetFilter(FilterConfig filter) {
  auto* entry = ActiveEntry();
  if (!entry) {
    return;
  }
  const auto kind = ActiveCrystal()->type == CrystalType::kPrism ? LUMICE_CRYSTAL_PRISM : LUMICE_CRYSTAL_PYRAMID;
  for (auto& row : filter.param) {
    if (!row.text.empty() || row.factors.empty()) {
      row.factors = CompileSummand(row.text, kind).factors;
    }
  }
  if (entry->filter_id) {
    document_.filters[*entry->filter_id] = std::move(filter);
  } else {
    const auto id = static_cast<int>(document_.filters.Insert(std::move(filter)).value);
    const auto crystal_id = entry->crystal_id;
    for (auto& layer : document_.layers) {
      for (auto& other : layer.entries) {
        if (other.crystal_id == crystal_id && !other.filter_id) {
          other.filter_id = id;
        }
      }
    }
  }
}
void EntryEditorPresenter::RemoveFilter() {
  const auto* entry = ActiveEntry();
  if (!entry || !entry->filter_id) {
    return;
  }
  const auto old = *entry;
  for (auto& layer : document_.layers) {
    for (auto& other : layer.entries) {
      if (other.crystal_id == old.crystal_id && other.filter_id == old.filter_id) {
        other.filter_id.reset();
      }
    }
  }
}
bool EntryEditorPresenter::SetEnabled(EntryId id, bool enabled) {
  if (!ScatteringLayerEditable(document_, document_.Locate(id).layer_idx)) {
    return false;
  }
  auto* entry = document_.Find(id);
  if (!entry || entry->enabled == enabled) {
    return false;
  }
  entry->enabled = enabled;
  return true;
}
bool EntryEditorPresenter::SetProportion(EntryId id, float proportion) {
  if (!ScatteringLayerEditable(document_, document_.Locate(id).layer_idx)) {
    return false;
  }
  auto* entry = document_.Find(id);
  if (!entry || !std::isfinite(proportion)) {
    return false;
  }
  proportion = std::clamp(proportion, 0.0f, 100.0f);
  if (entry->proportion == proportion) {
    return false;
  }
  entry->proportion = proportion;
  return true;
}
bool EntryEditorPresenter::SetShapeScalar(int slot, ShapeDist value) {
  auto* crystal = ActiveCrystal();
  if (!crystal || slot < 0 || slot >= LUMICE_SHAPE_SCALAR_COUNT || !std::isfinite(value.center) ||
      !std::isfinite(value.spread)) {
    return false;
  }
  const auto& domain = ShapeScalarDomainFor(slot);
  value.center = std::clamp(value.center, domain.min_value, domain.max_value);
  value.spread = value.type == ShapeDistType::kNoRandom ? 0 : std::clamp(value.spread, 0.0f, domain.max_value);
  if (ShapeScalarAt(*crystal, slot) == value) {
    return false;
  }
  ShapeScalarAt(*crystal, slot) = value;
  PropagateToSyncGroup(*crystal, slot);
  return true;
}
bool EntryEditorPresenter::SetAxis(int slot, AxisDist value) {
  auto* crystal = ActiveCrystal();
  if (!crystal || slot < 0 || slot > 2 || !std::isfinite(value.mean) || !std::isfinite(value.std)) {
    return false;
  }
  value.mean = std::clamp(value.mean, 0.0f, slot == 0 ? 180.0f : 360.0f);
  value.std = std::clamp(value.std, 0.0f, AxisSpreadMax(value.type));
  AxisDist* axes[]{ &crystal->zenith, &crystal->azimuth, &crystal->roll };
  if (*axes[slot] == value) {
    return false;
  }
  *axes[slot] = value;
  return true;
}
void EntryEditorPresenter::ResetShape() {
  auto* crystal = ActiveCrystal();
  if (!crystal) {
    return;
  }
  const CrystalConfig defaults;
  crystal->height = defaults.height;
  crystal->prism_h = defaults.prism_h;
  crystal->upper_h = defaults.upper_h;
  crystal->lower_h = defaults.lower_h;
  crystal->upper_alpha = defaults.upper_alpha;
  crystal->lower_alpha = defaults.lower_alpha;
  std::copy(std::begin(defaults.face_distance), std::end(defaults.face_distance), std::begin(crystal->face_distance));
}
bool EntryEditorPresenter::ChooseAxisPreset(AxisPreset target, const std::optional<AxisTriple>& definition,
                                            EntryEditorView& view) {
  auto* crystal = ActiveCrystal();
  if (!crystal || target == crystal->axis_preset) {
    return false;
  }
  const auto press = SwitchAxisChip(view.axis_memory[ActiveEntry()->crystal_id], crystal->axis_preset,
                                    { crystal->zenith, crystal->azimuth, crystal->roll }, target, definition);
  if (press.loads) {
    ResetAxis(press.triple);
  }
  crystal->axis_preset = target;
  return true;
}
void EntryEditorPresenter::ResetAxis(const AxisTriple& definition) {
  if (auto* crystal = ActiveCrystal()) {
    crystal->zenith = definition[0];
    crystal->azimuth = definition[1];
    crystal->roll = definition[2];
  }
}
std::vector<FilterRowEdit> EntryEditorPresenter::FilterRows(EntryEditorView& view) const {
  const auto* filter = ActiveFilter();
  const size_t count = filter ? filter->param.size() : 0;
  if (view.entry != session_.active_entry || view.document_rows != count) {
    view.entry = session_.active_entry;
    view.rows.clear();
    for (size_t i = 0; i < count; ++i) {
      view.rows.push_back({ view.next_row_uid++, UINT64_MAX, i });
    }
    view.document_rows = count;
  }
  if (view.rows.empty()) {
    view.rows.push_back({ view.next_row_uid++, UINT64_MAX, std::nullopt });
  }
  std::vector<FilterRowEdit> out;
  for (const auto& row : view.rows) {
    if (row.document_row) {
      const auto& source = filter->param[*row.document_row];
      // Give imported match-all factors an editable, non-blank spelling.
      out.push_back({ row.uid, row.source_uid, source.text.empty() && !source.factors.empty() ? "entry:" : source.text,
                      source.participation });
    } else {
      out.push_back({ row.uid, row.source_uid, "", {} });
    }
  }
  return out;
}
void EntryEditorPresenter::EditFilterRows(const std::vector<FilterRowEdit>& rows, EntryEditorView& view) {
  if (!ActiveEntry()) {
    return;
  }
  FilterConfig filter = ActiveFilter() ? *ActiveFilter() : FilterConfig{};
  // Editing another row must not turn an imported match-all factor into
  // a different predicate (or a blank) just because its UI spelling is entry:.
  std::unordered_map<uint64_t, SummandText> wildcards;
  for (const auto& previous : view.rows) {
    if (previous.document_row && *previous.document_row < filter.param.size()) {
      const auto& source = filter.param[*previous.document_row];
      if (source.text.empty() && !source.factors.empty()) {
        wildcards.emplace(previous.uid, source);
      }
    }
  }
  filter.param.clear();
  view.rows.clear();
  view.entry = session_.active_entry;
  for (const auto& row : rows) {
    std::optional<size_t> index;
    if (!TrimRaypathSegment(row.text).empty()) {
      index = filter.param.size();
      const auto wildcard = wildcards.find(row.uid);
      if (row.text == "entry:" && wildcard != wildcards.end()) {
        filter.param.push_back(wildcard->second);
        filter.param.back().participation = row.participation;
      } else {
        filter.param.push_back({ row.text, {}, row.participation });
      }
    }
    view.rows.push_back({ row.uid, row.source_uid, index });
  }
  view.document_rows = filter.param.size();
  if (filter.param.empty()) {
    RemoveFilter();
  } else {
    SetFilter(std::move(filter));
  }
}
std::string LiteralPathText(const std::vector<int>& faces) {
  std::string text;
  for (int face : faces) {
    text += (text.empty() ? "" : "-") + std::to_string(face);
  }
  return text;
}

EquivalentRow DescribeEquivalentRow(const std::string& text, LUMICE_CrystalKind kind) {
  EquivalentRow result;
  if (ValidateSummandText(text, kind).state != LUMICE_RAYPATH_VALID) {
    return result;
  }
  const std::string row(text);
  for (size_t begin = 0; begin < row.size();) {
    const size_t separator = row.find('&', begin);
    const size_t end = separator == std::string::npos ? row.size() : separator;
    const std::string token = TrimRaypathSegment(row.substr(begin, end - begin));
    if (token.find(':') == std::string::npos) {
      if (!result.path.empty() || token.find(';') != std::string::npos || ParseRaypathSegment(token).size() < 2) {
        return {};
      }
      result.path = LiteralPathText(ParseRaypathSegment(token));
      result.begin = row.find(token, begin);
      result.end = result.begin + token.size();
    } else {
      result.endpoints |= token.find("entry:") == 0 || token.find("exit:") == 0;
    }
    begin = end + 1;
  }
  // Parse BEFORE removing the path: it separates independent EE accumulation runs, so
  // len:4 & path & len:5 must retain both predicates rather than become first-wins len:4.
  std::vector<std::string> residual_factors;
  for (const auto& factor : ParseSummandText(row)) {
    if (!std::holds_alternative<RaypathParams>(factor)) {
      residual_factors.push_back(FormatFactor(factor));
    }
  }
  std::sort(residual_factors.begin(), residual_factors.end());
  for (const auto& factor : residual_factors) {
    if (!result.residual.empty()) {
      result.residual += " & ";
    }
    result.residual += factor;
  }
  return result;
}

std::string ReplaceEquivalentPath(const std::string& text, const EquivalentRow& desc, const std::string& path) {
  return text.substr(0, desc.begin) + path + text.substr(desc.end);
}


EquivalentExpansion ExpandEquivalentPaths(const LUMICE_CrystalParam& crystal, const std::string& path, unsigned flags,
                                          int symmetry) {
  EquivalentExpansion out;
  size_t required = 0;
  auto error = LUMICE_ExpandEquivalentRaypathText(&crystal, path.c_str(), flags, symmetry, nullptr, 0, &required);
  if (error != LUMICE_OK || !required) {
    return out;
  }
  std::vector<char> bytes(required);
  error = LUMICE_ExpandEquivalentRaypathText(&crystal, path.c_str(), flags, symmetry, bytes.data(), bytes.size(),
                                             &required);
  if (error != LUMICE_OK) {
    return out;
  }
  const auto data = nlohmann::json::parse(bytes.data(), nullptr, false);
  if (!data.is_object()) {
    return out;
  }
  out.paths = data.at("commuting").get<std::vector<std::string>>();
  const auto parallel = data.at("parallel_sub").get<std::vector<std::string>>();
  out.paths.insert(out.paths.end(), parallel.begin(), parallel.end());
  out.covered_by_pbd = data.at("covered_by_pbd").get<std::vector<bool>>();
  out.overflow = data.at("overflow").get<bool>();
  out.available = true;
  return out;
}
const char* EquivalentInsertionRefusal(size_t row_count, const std::vector<std::string>& additions, bool overflow) {
  if (overflow) {
    return "More than 64 variants: insertion refused (no partial list).";
  }
  if (row_count > kMaxSummandRows || additions.size() > kMaxSummandRows - row_count) {
    return "Maximum OR rows would be exceeded.";
  }
  if (std::any_of(additions.begin(), additions.end(),
                  [](const std::string& row) { return row.size() >= kFilterTextCapacity; })) {
    return "A selected row exceeds the editor text capacity.";
  }
  return nullptr;
}
bool HasEquivalentPath(const SumOfProducts& rows, const std::string& path, LUMICE_CrystalKind kind) {
  for (const auto& row : rows) {
    if (ValidateSummandText(row.text, kind).state != LUMICE_RAYPATH_VALID) {
      continue;
    }
    for (const auto& factor : ParseSummandText(row.text)) {
      if (const auto* raypath = std::get_if<RaypathParams>(&factor)) {
        for (const auto& segment : SplitRaypathSegments(raypath->raypath_text)) {
          if (LiteralPathText(ParseRaypathSegment(segment)) == path) {
            return true;
          }
        }
      }
    }
  }
  return false;
}
}  // namespace lumice::gui
