#include "presenter/analysis_list.hpp"

#include <algorithm>
#include <utility>

#include "util/result_frame.hpp"

namespace lumice::presenter {
namespace {

std::optional<int> PoolForCoreId(const AnalysisDocumentValue& document, int core_id) {
  // Same first-reference numbering as scene assembly; unused pool crystals have
  // no core id. Never assume pool slot == the id in a histogram chain.
  std::vector<int> referenced;
  for (const auto& layer : document.layers) {
    for (const auto& entry : layer) {
      if (std::find(referenced.begin(), referenced.end(), entry.crystal_pool) == referenced.end()) {
        referenced.push_back(entry.crystal_pool);
      }
    }
  }
  if (core_id < 0 || core_id >= static_cast<int>(referenced.size())) {
    return std::nullopt;
  }
  const int pool = referenced[static_cast<size_t>(core_id)];
  return pool >= 0 && pool < static_cast<int>(document.crystals.size()) ? std::optional<int>{ pool } : std::nullopt;
}

struct FilterCensus {
  std::vector<int> out_slots;
  bool any_in = false;
  int unfiltered = 0;
};
FilterCensus Census(const AnalysisDocumentValue& document, int pool) {
  FilterCensus result;
  for (const auto& layer : document.layers) {
    for (const auto& entry : layer) {
      if (entry.crystal_pool != pool) {
        continue;
      }
      if (!entry.filter_slot) {
        ++result.unfiltered;
      } else if (*entry.filter_slot >= 0 && *entry.filter_slot < static_cast<int>(document.filters.size())) {
        const int slot = *entry.filter_slot;
        if (document.filters[static_cast<size_t>(slot)].action != 1) {
          result.any_in = true;
        } else if (std::find(result.out_slots.begin(), result.out_slots.end(), slot) == result.out_slots.end()) {
          result.out_slots.push_back(slot);
        }
      }
      // A dangling slot is neither an In/Out filter nor an unfiltered entry.
      // Do not silently repair or overwrite it during an Exclude click.
    }
  }
  return result;
}

std::string FacesText(const int* faces, int count) {
  std::string result;
  for (int i = 0; i < count; ++i) {
    if (i > 0) {
      result += '-';
    }
    result += std::to_string(faces[i]);
  }
  return result;
}
std::vector<std::vector<int>> ClassWords(const LUMICE_CrystalParam& crystal, const LUMICE_RaypathChainSegment& segment,
                                         std::uint8_t symmetry, int semantics) {
  const int n = segment.segment_len;
  if (n <= 0 || n > LUMICE_MAX_RAYPATH_SEGMENT_LEN) {
    return {};
  }
  std::vector<int> expanded(static_cast<size_t>(LUMICE_MAX_RAYPATH_CLASS_MEMBERS) * static_cast<size_t>(n));
  int count = 0;
  if (LUMICE_ExpandRaypathClass(&crystal, segment.segment, n, symmetry, semantics, expanded.data(), &count) !=
      LUMICE_OK) {
    return {};
  }
  std::vector<std::vector<int>> result;
  for (int i = 0; i < count; ++i) {
    result.emplace_back(expanded.begin() + i * n, expanded.begin() + (i + 1) * n);
  }
  return result;
}
std::vector<std::string> ClassMembers(const LUMICE_CrystalParam& crystal, const LUMICE_RaypathChainSegment& segment,
                                      std::uint8_t symmetry, int semantics) {
  std::vector<std::string> result;
  for (const auto& word : ClassWords(crystal, segment, symmetry, semantics)) {
    result.push_back(FacesText(word.data(), static_cast<int>(word.size())));
  }
  return result;
}

}  // namespace

bool AnalysisListInProgress(bool started, AnalysisRunStatus status) {
  return (started && status == AnalysisRunStatus::kRunning) || status == AnalysisRunStatus::kStopping;
}

void AnalysisList::BeginCapture(bool lamp, unsigned long long generation_floor) {
  run_status_ = AnalysisRunStatus::kRunning;
  lamp_capture_ = lamp;
  generation_floor_ = generation_floor;
}
const char* AnalysisList::RunStatusText() const {
  switch (run_status_) {
    case AnalysisRunStatus::kRunning:
      return payload_ ? "Analyze running: partial results." : "Analyze running: waiting for the first result.";
    case AnalysisRunStatus::kStopping:
      return "Analyze stopping: waiting for the final partial result.";
    case AnalysisRunStatus::kStopped:
      return payload_ ? "Analyze stopped: partial results." : "Analyze stopped: no result available.";
    case AnalysisRunStatus::kCompleted:
      return "Analyze completed.";
    case AnalysisRunStatus::kFailed:
      return payload_ ? "Analyze final read failed: last partial results retained." :
                        "Analyze final read failed: no result available.";
    case AnalysisRunStatus::kInterrupted:
      return payload_ ? "Analyze interrupted by a replacement run: partial results retained." :
                        "Analyze interrupted by a replacement run: no result available.";
    case AnalysisRunStatus::kNotStarted:
      return "Analyze has not started.";
  }
  return "";
}
void AnalysisList::SetRegion(AnalysisRegion region) {
  if (lamp_capture_ && region != parameters_.region) {
    selected_.reset();
  }
  parameters_.region = region;
}
void AnalysisList::SetReadSymmetry(std::uint8_t symmetry) {
  if (lamp_capture_ && symmetry != parameters_.symmetry) {
    selected_.reset();
  }
  parameters_.symmetry = symmetry;
}
void AnalysisList::SetConeCenter(const std::array<float, 3>& direction, bool valid) {
  if (lamp_capture_ && (parameters_.cone_center != direction || parameters_.cone_center_valid != valid)) {
    selected_.reset();
  }
  parameters_.cone_center = direction;
  parameters_.cone_center_valid = valid;
}
void AnalysisList::SetDisplayRadius(float radius_deg) {
  if (lamp_capture_ && parameters_.display_radius_deg != radius_deg) {
    selected_.reset();
  }
  parameters_.display_radius_deg = radius_deg;
  RecomputeDisplay();
}
void AnalysisList::SeedBudget(float millions, bool infinite) {
  if (!parameters_.budget_initialized) {
    SetBudget(millions, infinite);
  }
}
void AnalysisList::SetBudget(float millions, bool infinite) {
  parameters_.ray_num_millions = millions;
  parameters_.infinite = infinite;
  parameters_.budget_initialized = true;
}
LUMICE_RaypathAnalysisRequest AnalysisList::BuildRequest() const {
  LUMICE_RaypathAnalysisRequest request{};
  request.roi_mode =
      parameters_.region == AnalysisRegion::kPoint ? LUMICE_RAYPATH_ROI_CONE : LUMICE_RAYPATH_ROI_FULL_SKY;
  request.infinite = parameters_.infinite ? 1 : 0;
  request.ray_num = static_cast<LUMICE_RayCount>(static_cast<double>(parameters_.ray_num_millions) * 1e6);
  if (parameters_.region == AnalysisRegion::kPoint) {
    std::copy(parameters_.cone_center.begin(), parameters_.cone_center.end(), request.cone_center);
    request.cone_radius_rad = 15.0f * kDeg2Rad;
    request.cone_ring_count = kRaypathAnalysisConeRingCount;
  }
  return request;
}
void AnalysisList::ResetDocument(AnalysisDocumentReset reason) {
  if (reason != AnalysisDocumentReset::kRevert) {
    *this = AnalysisList{};
  }
}

bool AnalysisList::Adopt(const std::shared_ptr<const AnalysisListPayload>& payload) {
  const auto held = payload_ ? payload_->info.snapshot_generation : 0ULL;
  if (!payload || payload->info.snapshot_generation <= generation_floor_ || payload->info.snapshot_generation <= held) {
    return false;
  }
  payload_ = payload;
  selected_.reset();
  RecomputeDisplay();
  return true;
}
void AnalysisList::RecomputeDisplay() {
  display_ = payload_ ? ComputeRaypathDisplayOrder(payload_->entries, payload_->info.roi_mode,
                                                   payload_->info.cone_ring_count, payload_->info.cone_radius_rad,
                                                   parameters_.display_radius_deg, payload_->info.other_energy) :
                        RaypathDisplayOrder{};
}
double AnalysisList::OtherPct() const {
  return payload_ ? RaypathOtherPct(display_, payload_->info.other_energy) : 0.0;
}
bool AnalysisList::EntriesNeedRefresh() const {
  return payload_ && !(fetched_once_ && fetched_generation_ == payload_->info.snapshot_generation &&
                       fetched_symmetry_ == parameters_.symmetry);
}
void AnalysisList::RecordReadAttempt() {
  fetched_once_ = true;
  fetched_generation_ = payload_->info.snapshot_generation;
  fetched_symmetry_ = parameters_.symmetry;
}
bool AnalysisList::ApplyRead(const std::shared_ptr<const AnalysisListPayload>& payload) {
  if (!payload || !payload->info.present || !payload_ || payload->info.snapshot_generation <= generation_floor_ ||
      payload->info.snapshot_generation < payload_->info.snapshot_generation) {
    return false;
  }
  if (lamp_capture_ && (payload->info.snapshot_generation != payload_->info.snapshot_generation ||
                        payload->entries_symmetry != payload_->entries_symmetry)) {
    selected_.reset();
  }
  payload_ = payload;
  if (lamp_capture_ && !SelectedEntry()) {
    selected_.reset();
  }
  fetched_once_ = true;
  fetched_generation_ = payload_->info.snapshot_generation;
  fetched_symmetry_ = payload_->entries_symmetry;
  RecomputeDisplay();
  return true;
}
bool AnalysisList::RefreshEntries(LUMICE_Server* server) {
  if (server == nullptr || !EntriesNeedRefresh()) {
    return false;
  }
  RecordReadAttempt();
  return ApplyRead(ReadEntries(server, payload_->analyzed_cone_center));
}
std::shared_ptr<const AnalysisListPayload> AnalysisList::ReadEntries(LUMICE_Server* server,
                                                                     const std::array<float, 3>& cone_center) const {
  if (!server) {
    return {};
  }
  LUMICE_ResultFrame* raw_frame = nullptr;
  if (LUMICE_AcquireResultFrame(server, &raw_frame) != LUMICE_OK || raw_frame == nullptr) {
    return {};
  }
  ResultFramePtr frame(raw_frame);
  auto next = std::make_shared<AnalysisListPayload>();
  const auto symmetry = parameters_.symmetry;
  if (LUMICE_FrameGetRaypathAnalysisInfo(frame.get(), symmetry, &next->info) != LUMICE_OK) {
    return {};
  }
  if (!next->info.present) {
    return next;
  }
  next->entries.resize(static_cast<size_t>(std::max(next->info.entry_count, 0)) + 1);
  if (LUMICE_FrameGetRaypathAnalysis(frame.get(), symmetry, next->entries.data(), next->info.entry_count) !=
      LUMICE_OK) {
    return {};
  }
  const auto sentinel = std::find_if(next->entries.begin(), next->entries.end(),
                                     [](const LUMICE_RaypathHistogramEntry& entry) { return entry.count == 0; });
  next->entries.erase(sentinel, next->entries.end());
  if (lamp_capture_) {
    LUMICE_RaypathAnalysisInfo literal_info{};
    if (LUMICE_FrameGetRaypathAnalysisInfo(frame.get(), 0, &literal_info) != LUMICE_OK || !literal_info.present ||
        literal_info.snapshot_generation != next->info.snapshot_generation) {
      return {};
    }
    next->literal_entries.resize(static_cast<size_t>(std::max(literal_info.entry_count, 0)) + 1);
    if (LUMICE_FrameGetRaypathAnalysis(frame.get(), 0, next->literal_entries.data(), literal_info.entry_count) !=
        LUMICE_OK) {
      return {};
    }
    const auto end = std::find_if(next->literal_entries.begin(), next->literal_entries.end(),
                                  [](const auto& entry) { return entry.count == 0; });
    next->literal_entries.erase(end, next->literal_entries.end());
  }
  next->entries_symmetry = symmetry;
  next->analyzed_cone_center = cone_center;
  return next;
}

void AnalysisList::SetSceneDisplay(std::map<int, int> core_to_pool, std::vector<bool> layer_multi_crystal) {
  core_to_pool_ = std::move(core_to_pool);
  layer_multi_crystal_ = std::move(layer_multi_crystal);
}

std::string AnalysisList::RowLabel(const LUMICE_RaypathHistogramEntry& entry) const {
  if (entry.chain_len <= 0 || entry.chain_len > LUMICE_MAX_RAYPATH_CHAIN_LAYERS ||
      static_cast<size_t>(entry.chain_len) > layer_multi_crystal_.size()) {
    return entry.display;
  }
  std::string label;
  for (int i = 0; i < entry.chain_len; ++i) {
    const auto& segment = entry.chain[i];
    const auto pool = core_to_pool_.find(segment.crystal_id);
    if (pool == core_to_pool_.end() || pool->second < 0 || segment.segment_len <= 0 ||
        segment.segment_len > LUMICE_MAX_RAYPATH_SEGMENT_LEN) {
      return entry.display;
    }
    if (i > 0) {
      label += " -> ";
    }
    const bool multi_crystal = layer_multi_crystal_[static_cast<size_t>(i)];
    if (multi_crystal) {
      label += '#' + std::to_string(pool->second);
    }
    const bool parentheses = multi_crystal || entry.chain_len > 1;
    if (parentheses) {
      label += '(';
    }
    label += FacesText(segment.segment, segment.segment_len);
    if (parentheses) {
      label += ')';
    }
  }
  return label;
}

bool AnalysisList::MatchesSearch(const LUMICE_RaypathHistogramEntry& entry, std::string_view query) const {
  const auto label = RowLabel(entry);
  return query.empty() || std::search(label.begin(), label.end(), query.begin(), query.end(), [](char a, char b) {
                            const auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
                            return fold(a) == fold(b);
                          }) != label.end();
}

const LUMICE_RaypathHistogramEntry* AnalysisList::SelectedEntry() const {
  if (payload_ && selected_) {
    for (const auto& entry : payload_->entries) {
      if (*selected_ == entry.display) {
        return &entry;
      }
    }
  }
  return nullptr;
}
std::optional<AnalysisChainIdentity> AnalysisList::SelectedChain() const {
  const auto* entry = SelectedEntry();
  if (!entry) {
    return std::nullopt;
  }
  AnalysisChainIdentity result;
  result.symmetry = payload_->entries_symmetry;
  for (int i = 0; i < entry->chain_len; ++i) {
    const auto& segment = entry->chain[i];
    result.chain.push_back({ segment.crystal_id, { segment.segment, segment.segment + segment.segment_len } });
  }
  return result;
}

std::optional<LampPathIdentity> AnalysisList::LampIdentity(const LUMICE_RaypathHistogramEntry& entry,
                                                           const AnalysisDocumentValue& document) const {
  if (!lamp_capture_ || !payload_ || entry.chain_len != 1) {
    return std::nullopt;
  }
  const auto& segment = entry.chain[0];
  const auto found = core_to_pool_.find(segment.crystal_id);
  if (found == core_to_pool_.end() || found->second < 0 ||
      found->second >= static_cast<int>(document.crystals.size())) {
    return std::nullopt;
  }
  LampPathIdentity identity;
  identity.crystal_pool = found->second;
  identity.members = ClassWords(document.crystals[static_cast<size_t>(found->second)], segment,
                                payload_->entries_symmetry, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL);
  if (identity.members.empty()) {
    return std::nullopt;
  }
  std::sort(identity.members.begin(), identity.members.end());
  return identity;
}

std::optional<LampPathIdentity> AnalysisList::SelectedLampIdentity(const AnalysisDocumentValue& document) const {
  const auto* entry = SelectedEntry();
  return entry ? LampIdentity(*entry, document) : std::nullopt;
}

LampPathMatch AnalysisList::FindLampPath(const LampPathIdentity& identity,
                                         const AnalysisDocumentValue& document) const {
  if (!payload_ || EntriesNeedRefresh() || identity.members.empty()) {
    return {};
  }
  LampPathMatch result{ LampPathMatchStatus::kMissing, std::nullopt };
  for (const auto& entry : payload_->entries) {
    const auto candidate = LampIdentity(entry, document);
    if (!candidate) {
      return {};
    }
    if (candidate->crystal_pool != identity.crystal_pool) {
      continue;
    }
    if (candidate->members == identity.members) {
      if (result.selection) {
        return { LampPathMatchStatus::kAmbiguous, std::nullopt };
      }
      result = { LampPathMatchStatus::kMatched, entry.display };
    } else {
      for (const auto& word : candidate->members) {
        if (std::binary_search(identity.members.begin(), identity.members.end(), word)) {
          // A split/merged class cannot silently substitute one member for the old class.
          return { LampPathMatchStatus::kAmbiguous, std::nullopt };
        }
      }
    }
  }
  return result;
}
std::string AnalysisList::Csv(std::string_view exported_at) const {
  const std::string status =
      run_status_ == AnalysisRunStatus::kNotStarted ? "" : std::string("# run_status: ") + RunStatusText() + "\n";
  if (!payload_) {
    return status + "# Lumice raypath analysis\n# exported_at: " + std::string(exported_at) +
           "\n# region: none (no result)\nRaypath,Energy,Cumulative %,+/-\n";
  }
  RaypathAnalysisCsvInputs in;
  in.roi_mode = payload_->info.roi_mode;
  std::copy(payload_->analyzed_cone_center.begin(), payload_->analyzed_cone_center.end(), in.cone_center_dir);
  in.cone_request_radius_rad = payload_->info.cone_radius_rad;
  in.cone_ring_count = payload_->info.cone_ring_count;
  in.cone_display_radius_deg = parameters_.display_radius_deg;
  in.symmetry_bits = payload_->entries_symmetry;
  in.other_energy = payload_->info.other_energy;
  in.other_count = payload_->info.other_count;
  in.truncated_chain_count = payload_->info.truncated_chain_count;
  std::vector<std::string> labels;
  labels.reserve(payload_->entries.size());
  for (const auto& entry : payload_->entries) {
    labels.push_back(RowLabel(entry));
  }
  const auto csv = BuildRaypathAnalysisCsv(payload_->entries, display_, in, exported_at, labels);
  if (!lamp_capture_) {
    return status + csv;
  }
  return status + "# source: Lamp; independent CPU single-scattering discovery\n# snapshot_generation: " +
         std::to_string(payload_->info.snapshot_generation) +
         "\n# coverage: first scattering layer; ordinary chain tracing; direct integration bypassed; not "
         "Render-equivalent"
         "\n# uncertainty: counting heuristic only; weighted correlated events are not independent roots; zero hits do "
         "not prove zero light\n" +
         csv;
}

const char* AnalysisExcludeReason(AnalysisExcludeEligibility eligibility) {
  switch (eligibility) {
    case AnalysisExcludeEligibility::kNoSelection:
      return "Select a raypath in the list first.";
    case AnalysisExcludeEligibility::kMultiSegment:
      return "This chain crosses scattering layers. A filter belongs to one crystal, so the current filter "
             "model cannot express excluding a multi-layer chain.";
    case AnalysisExcludeEligibility::kCrystalNotInScene:
      return "The crystal this chain went through is not in the current document (the crystal list changed "
             "since the analysis). Run and analyze again.";
    case AnalysisExcludeEligibility::kEntryHasInFilter:
      return "An entry using this crystal already has an In filter (filter_in). Exclude can only add to an "
             "existing Out filter; edit that filter directly, or change its action to Out, to continue.";
    case AnalysisExcludeEligibility::kPhysicalClassUnavailable:
      return "Physical class expansion unavailable. No exclusion was written.";
    case AnalysisExcludeEligibility::kFilterClassMismatch:
      return "An existing Out filter's label symmetry would exclude additional physical members. "
             "Use an Out filter without symmetry or edit it directly.";
    default:
      return "";
  }
}
AnalysisExcludeEligibility AnalysisList::ExcludeEligibility(const AnalysisDocumentValue& document) const {
  const auto* entry = SelectedEntry();
  if (!entry) {
    return AnalysisExcludeEligibility::kNoSelection;
  }
  if (entry->chain_len != 1) {
    return AnalysisExcludeEligibility::kMultiSegment;
  }
  const auto pool = PoolForCoreId(document, entry->chain[0].crystal_id);
  if (!pool) {
    return AnalysisExcludeEligibility::kCrystalNotInScene;
  }
  const auto census = Census(document, *pool);
  if (census.any_in) {
    return AnalysisExcludeEligibility::kEntryHasInFilter;
  }
  if (lamp_capture_) {
    const auto& crystal = document.crystals[static_cast<size_t>(*pool)];
    auto physical =
        ClassWords(crystal, entry->chain[0], payload_->entries_symmetry, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL);
    if (physical.empty()) {
      return AnalysisExcludeEligibility::kPhysicalClassUnavailable;
    }
    std::sort(physical.begin(), physical.end());
    for (const int slot : census.out_slots) {
      // Each label orbit to be added must be a subset of the selected physical
      // class. Otherwise the existing filter grammar cannot express the union.
      for (const auto& member : physical) {
        LUMICE_RaypathChainSegment segment = entry->chain[0];
        std::copy(member.begin(), member.end(), segment.segment);
        const auto labels = ClassWords(crystal, segment, document.filters[static_cast<size_t>(slot)].symmetry,
                                       LUMICE_SYMMETRY_SEMANTICS_LABEL);
        if (labels.empty() || std::any_of(labels.begin(), labels.end(), [&](const auto& label) {
              return !std::binary_search(physical.begin(), physical.end(), label);
            })) {
          return AnalysisExcludeEligibility::kFilterClassMismatch;
        }
      }
    }
  }
  return AnalysisExcludeEligibility::kOk;
}
bool AnalysisList::Exclude(AnalysisDocumentValue& document) const {
  if (ExcludeEligibility(document) != AnalysisExcludeEligibility::kOk) {
    return false;
  }
  const auto& entry = *SelectedEntry();
  const int pool = *PoolForCoreId(document, entry.chain[0].crystal_id);
  const auto census = Census(document, pool);
  const auto& segment = entry.chain[0];
  const std::string token = FacesText(segment.segment, segment.segment_len);
  for (const int slot : census.out_slots) {
    auto& filter = document.filters[static_cast<size_t>(slot)];
    const auto additions = lamp_capture_ ?
                               ClassMembers(document.crystals[static_cast<size_t>(pool)], segment,
                                            payload_->entries_symmetry, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL) :
                               std::vector<std::string>{ token };
    for (const auto& addition : additions) {
      if (std::find(filter.rows.begin(), filter.rows.end(), addition) == filter.rows.end()) {
        filter.rows.push_back(addition);
      }
    }
  }
  if (census.unfiltered > 0) {
    AnalysisFilterValue filter;
    filter.name = "Exclude " + RowLabel(entry);
    filter.action = 1;
    const auto symmetry = payload_->entries_symmetry;
    auto physical = ClassMembers(document.crystals[static_cast<size_t>(pool)], segment, symmetry,
                                 LUMICE_SYMMETRY_SEMANTICS_PHYSICAL);
    auto label =
        ClassMembers(document.crystals[static_cast<size_t>(pool)], segment, symmetry, LUMICE_SYMMETRY_SEMANTICS_LABEL);
    auto sorted_physical = physical;
    std::sort(sorted_physical.begin(), sorted_physical.end());
    std::sort(label.begin(), label.end());
    if (!physical.empty() && sorted_physical == label) {
      filter.symmetry = symmetry;
      filter.rows = { token };
    } else {
      // Same honest fallback as the retained panel: failed expansion only excludes
      // this literal labelling, never an unproved larger label class.
      filter.rows = physical.empty() ? std::vector<std::string>{ token } : std::move(physical);
    }
    const int new_slot = static_cast<int>(document.filters.size());
    document.filters.push_back(std::move(filter));
    for (auto& layer : document.layers) {
      for (auto& item : layer) {
        if (item.crystal_pool == pool && !item.filter_slot) {
          item.filter_slot = new_slot;
        }
      }
    }
  }
  return true;
}

}  // namespace lumice::presenter
