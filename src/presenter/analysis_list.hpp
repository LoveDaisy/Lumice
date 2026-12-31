#ifndef LUMICE_PRESENTER_ANALYSIS_LIST_HPP_
#define LUMICE_PRESENTER_ANALYSIS_LIST_HPP_

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "include/lumice_editor.h"
#include "include/lumice_engine.h"
#include "util/raypath_analysis_display.hpp"

namespace lumice::presenter {

// A frozen read of one analysis frame. The centre is captured when Analyze is
// requested: the frame's info does not carry it. No GUI or configuration types.
struct AnalysisListPayload {
  LUMICE_RaypathAnalysisInfo info{};
  std::vector<LUMICE_RaypathHistogramEntry> entries;
  // Lamp reads retain unreduced observed words from the SAME immutable frame.
  // A physical class may also contain legal members never observed in this run.
  std::vector<LUMICE_RaypathHistogramEntry> literal_entries;
  std::uint8_t entries_symmetry = 7;
  std::array<float, 3> analyzed_cone_center{};
};

enum class AnalysisRegion { kWholeSky, kPoint };
enum class AnalysisDocumentReset { kNew, kOpenJson, kOpenBlank, kOpenBaked, kRevert };
struct AnalysisListParameters {
  AnalysisRegion region = AnalysisRegion::kPoint;
  bool cone_center_valid = false;
  std::array<float, 3> cone_center{};
  float display_radius_deg = 2.0f;
  float ray_num_millions = 5.0f;
  bool infinite = false;
  bool budget_initialized = false;
  std::uint8_t symmetry = 7;
};

struct AnalysisChainSegment {
  int crystal_id = 0;
  std::vector<int> faces;
};
struct AnalysisChainIdentity {
  // Root first, preserving EVERY layer's crystal id and face sequence.
  std::vector<AnalysisChainSegment> chain;
  std::uint8_t symmetry = 0;
};

// Document-stable crystal identity plus the complete physical class, including
// unobserved legal words. Display text and first-reference engine IDs are not identity.
struct LampPathIdentity {
  int crystal_pool = -1;
  std::vector<std::vector<int>> members;
};
enum class LampPathMatchStatus { kMatched, kMissing, kAmbiguous, kUnavailable };
struct LampPathMatch {
  LampPathMatchStatus status = LampPathMatchStatus::kUnavailable;
  std::optional<std::string> selection;
};

// A projection of document slots, NOT a second document model. The adapter supplies
// crystals in pool order, entries in layer order and filter rows in their canonical
// editor text form (one OR summand per string, including non-raypath summands).
// Applying Exclude edits only these values; the adapter owns actual document writes.
struct AnalysisFilterValue {
  std::string name;
  int action = 0;  // 0 = In, 1 = Out
  std::uint8_t symmetry = 0;
  std::vector<std::string> rows;
};
struct AnalysisDocumentEntry {
  int crystal_pool = 0;
  std::optional<int> filter_slot;
};
struct AnalysisDocumentValue {
  std::vector<LUMICE_CrystalParam> crystals;
  std::vector<std::vector<AnalysisDocumentEntry>> layers;
  std::vector<AnalysisFilterValue> filters;
};
enum class AnalysisExcludeEligibility {
  kOk,
  kNoSelection,
  kMultiSegment,
  kCrystalNotInScene,
  kEntryHasInFilter,
  kPhysicalClassUnavailable,
  kFilterClassMismatch
};
const char* AnalysisExcludeReason(AnalysisExcludeEligibility eligibility);
enum class AnalysisRunStatus { kNotStarted, kRunning, kStopping, kStopped, kCompleted, kFailed, kInterrupted };
// Producer completion alone does not settle the result. The owner changes status
// only after its matching drain/final read or an explicit terminal failure.
bool AnalysisListInProgress(bool started, AnalysisRunStatus status);

class AnalysisList {
 public:
  const AnalysisListParameters& Parameters() const { return parameters_; }
  void BeginCapture(bool lamp, unsigned long long generation_floor = 0);
  void SetRunStatus(AnalysisRunStatus status) { run_status_ = status; }
  AnalysisRunStatus RunStatus() const { return run_status_; }
  const char* RunStatusText() const;
  void SetRegion(AnalysisRegion region);
  void SetConeCenter(const std::array<float, 3>& direction, bool valid);
  void SetDisplayRadius(float radius_deg);
  void SetReadSymmetry(std::uint8_t symmetry);
  void SeedBudget(float millions, bool infinite);
  void SetBudget(float millions, bool infinite);
  LUMICE_RaypathAnalysisRequest BuildRequest() const;
  void ResetDocument(AnalysisDocumentReset reason);

  // Poll adoption is strictly monotonic and clears selection only for a NEW
  // generation. Published payloads must have no mutable aliases after publication.
  bool Adopt(const std::shared_ptr<const AnalysisListPayload>& payload);
  const std::shared_ptr<const AnalysisListPayload>& Payload() const { return payload_; }
  const RaypathDisplayOrder& Display() const { return display_; }
  double OtherPct() const;
  bool EntriesNeedRefresh() const;
  // Re-read the current server frame under the selected read symmetry. A failed
  // attempt is remembered, leaving the old immutable result and its symmetry intact.
  bool RefreshEntries(LUMICE_Server* server);
  // One complete immutable read, including Lamp literal rows from the same frame.
  // Unlike RefreshEntries, this also works before the first poll and always reads,
  // even when a partial read already used this generation/symmetry.
  // Null means read failure; non-null with info.present=0 means successful absence.
  std::shared_ptr<const AnalysisListPayload> ReadEntries(LUMICE_Server* server,
                                                         const std::array<float, 3>& cone_center) const;
  // Value entry for a completed read (also usable by a future asynchronous adapter).
  // Sun retains text selection; absent text resolves to no selected row. Lamp
  // withdraws selection on generation/symmetry changes and removes absent keys.
  // A newer read moves the generation cursor ahead of the poller.
  bool ApplyRead(const std::shared_ptr<const AnalysisListPayload>& payload);

  // Frozen at capture, never derived from the live document while displaying old rows.
  void SetSceneDisplay(std::map<int, int> core_to_pool, std::vector<bool> layer_multi_crystal);
  std::string RowLabel(const LUMICE_RaypathHistogramEntry& entry) const;
  bool MatchesSearch(const LUMICE_RaypathHistogramEntry& entry, std::string_view query) const;

  // Raw engine text is the key, independent of the GUI-facing crystal labels.
  void Select(std::optional<std::string> display) { selected_ = std::move(display); }
  const std::optional<std::string>& Selection() const { return selected_; }
  const LUMICE_RaypathHistogramEntry* SelectedEntry() const;
  std::optional<AnalysisChainIdentity> SelectedChain() const;
  std::optional<LampPathIdentity> SelectedLampIdentity(const AnalysisDocumentValue& document) const;
  LampPathMatch FindLampPath(const LampPathIdentity& identity, const AnalysisDocumentValue& document) const;
  std::string Csv(std::string_view exported_at) const;

  AnalysisExcludeEligibility ExcludeEligibility(const AnalysisDocumentValue& document) const;
  // An idempotent successful click returns true even when it changes no values.
  bool Exclude(AnalysisDocumentValue& document) const;

 private:
  std::optional<LampPathIdentity> LampIdentity(const LUMICE_RaypathHistogramEntry& entry,
                                               const AnalysisDocumentValue& document) const;
  void RecomputeDisplay();
  void RecordReadAttempt();
  AnalysisRunStatus run_status_ = AnalysisRunStatus::kNotStarted;
  bool lamp_capture_ = false;
  unsigned long long generation_floor_ = 0;
  AnalysisListParameters parameters_;
  std::shared_ptr<const AnalysisListPayload> payload_;
  RaypathDisplayOrder display_;
  std::optional<std::string> selected_;
  std::map<int, int> core_to_pool_;
  std::vector<bool> layer_multi_crystal_;
  bool fetched_once_ = false;
  unsigned long long fetched_generation_ = 0;
  std::uint8_t fetched_symmetry_ = 0;
};

}  // namespace lumice::presenter
#endif  // LUMICE_PRESENTER_ANALYSIS_LIST_HPP_
