#ifndef LUMICE_CORE_LAMP_QUERY_HPP_
#define LUMICE_CORE_LAMP_QUERY_HPP_

#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

#include "core/selected_lamp.hpp"

namespace lumice {

// Independent replications, not placements or optical exits, are the sampling units.
struct LampRatioBlock {
  double numerator = 0, denominator = 0;
};
enum class LampPrecision { kUnavailable, kNoUsefulSamples, kFewReplications, kEstimated };
struct LampRatio {
  double value = std::numeric_limits<double>::quiet_NaN();
  double standard_error = std::numeric_limits<double>::quiet_NaN();
  size_t replications = 0, useful_replications = 0;
  // Conditional fractions only: positive replication support outside numerator.
  size_t complement_useful_replications = 0;
  LampPrecision precision = LampPrecision::kUnavailable;
};
LampRatio EstimateLampRatio(const std::vector<LampRatioBlock>& blocks);

// Convex world-space selection, normal dot X <= offset, in metres, at fixed O=0.
// A viewing adapter can construct a box or a through-screen prism with these planes.
struct LampSelectionPlane {
  std::array<double, 3> normal{};
  double offset = 0;
};
struct LampSkyGrid {
  static constexpr size_t kMaxCells = 32768;
  size_t columns = 64, rows = 32;
  // Proper orthonormal world-to-display rotation. Does not change the observer.
  std::array<double, 9> rotation{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
};
namespace detail {
// Internal atlas binning, shared by the reduction and its geometric regression.
size_t LampSkyCell(const LampSkyGrid& grid, divergent::Vec3 sky);
}  // namespace detail

struct LampDiscoveryDiagnostics {
  bool available = false;
  uint64_t capture = 0, generation = 0;
  size_t chain_overflow = 0;
  // Discovery's own raw Y units; never combine with this independently sampled estimate.
  double takeover_bound_y = 0, other_y = 0;
};
struct LampQueryRequest {
  SelectedLampRoi roi;
  // Half-open [lower, upper), including an infinite upper endpoint.
  double lower_m = 0, upper_m = std::numeric_limits<double>::infinity();
  std::vector<LampSelectionPlane> planes;
  // Complement of distance AND spatial selection, within roi.
  bool complement = false;
  // Strictly increasing finite edges, in metres. Always retain both tails.
  std::vector<double> distance_edges_m{ 1, 4, 10, 15, 18 };
  LampSkyGrid sky;
  size_t identity_limit = 262144;
  size_t memory_bytes = 16 * 1024 * 1024;
  LampDiscoveryDiagnostics discovery;
};
struct LampMass {
  double y = 0;
  size_t events = 0;
  LampRatio contribution;  // Y / actual emitted exposure
  LampRatio fraction;      // Y / selected Y (ROI Y for selected and complement)
};
struct LampDistanceMass {
  double lower_m = 0, upper_m = 0;
  LampMass mass;
  // Only finite interior bins have a density. Tails retain mass, not fictitious widths.
  double y_per_m = std::numeric_limits<double>::quiet_NaN();
  double contribution_per_m = std::numeric_limits<double>::quiet_NaN();
  double standard_error_per_m = std::numeric_limits<double>::quiet_NaN();
};
enum class LampQueryStatus { kComplete, kCancelled, kMemoryLimit, kCoverageUnavailable, kSourceIncomplete };
class LampQueryJob;
class LampQuerySession;
class LampQueryPointStream;
struct LampQueryResult {
  LampQueryResult() = default;
  // Job provenance belongs to this object; never transfer it to a mutable copy.
  LampQueryResult(const LampQueryResult&) = delete;
  LampQueryResult& operator=(const LampQueryResult&) = delete;
  LampQueryResult(LampQueryResult&&) = delete;
  LampQueryResult& operator=(LampQueryResult&&) = delete;

  std::shared_ptr<const SelectedLampResult> source;
  LampQueryRequest request;
  uint64_t revision = 0;
  LampQueryStatus status = LampQueryStatus::kSourceIncomplete;
  LampMass roi, selected, complement;
  std::vector<LampDistanceMass> distance;
  // Row-major equal-solid-angle atlas: longitude [-pi,pi), display z [-1,1].
  // Entries are bin masses, never inclusion proxies. No tone mapping or smoothing.
  std::vector<LampMass> sky;
  double cell_steradians = 0;
  // Available only for whole-sky sampling; same atlas order, normalized Y / sr.
  std::vector<double> sky_per_sr;
  std::vector<SelectedLampIdentity> identities;
  bool identities_capped = false;
  double exposure = 0;
  size_t attempted_roots = 0, initialized_roots = 0;
  size_t payload_bytes = 0;
  bool HasEstimate() const { return status == LampQueryStatus::kComplete; }

 private:
  friend class LampQueryJob;
  friend class LampQuerySession;
  friend class LampQueryPointStream;
  std::shared_ptr<const uint8_t> token_;
  SelectedLampRoi roi_;  // The job's once-normalized predicate, not the submitted echo.
};

// Small owning values, never borrowed events. Position is the producer's float
// b * sky in world metres at O=0; Y is its original linear contribution.
struct LampQueryPoint {
  SelectedLampIdentity identity;
  divergent::Vec3 position{}, sky{};
  double b = 0, y = 0;
};
enum class LampPointStatus { kMore, kComplete, kCancelled, kUnavailable, kStaleView };
struct LampPointPage {
  LampPointStatus status = LampPointStatus::kUnavailable;
  size_t count = 0, scanned = 0;
};

// Single-reader cursor with independent cross-thread cancellation. Pins exactly
// one complete query/source; session replacement does not mutate retained views.
// Each call must name that exact view, fencing accidental mixed-view consumption.
class LampQueryPointStream {
 public:
  static constexpr size_t kMaxPoints = 4096;
  static constexpr size_t kMaxScan = 65536;
  explicit LampQueryPointStream(const std::weak_ptr<const LampQueryResult>& query);
  LampPointPage Read(const std::shared_ptr<const LampQueryResult>& view, LampQueryPoint* points, size_t capacity,
                     size_t scan_limit = kMaxScan, const std::atomic<bool>* cancel = nullptr);
  void Cancel() const { cancelled_.store(true, std::memory_order_relaxed); }

 private:
  std::shared_ptr<const LampQueryResult> query_;
  size_t next_ = 0;
  mutable std::atomic<bool> cancelled_{ false };
};

// No worker is created here. Run on a caller-owned worker. A job retains its exact
// source and request; replacement cancels the old job and fences late publication.
class LampQueryJob {
 public:
  LampQueryJob(std::shared_ptr<const SelectedLampResult> source, LampQueryRequest request, uint64_t revision);
  std::shared_ptr<const LampQueryResult> Run() const;
  void Cancel() const { cancelled_.store(true, std::memory_order_relaxed); }

 private:
  friend class LampQuerySession;
  std::shared_ptr<const SelectedLampResult> source_;
  LampQueryRequest request_;
  SelectedLampRoi roi_;  // Derived once; never written back into the retained request.
  uint64_t revision_;
  mutable std::atomic<bool> cancelled_{ false };
  std::shared_ptr<const uint8_t> token_ = std::make_shared<const uint8_t>(0);
};
class LampQuerySession {
 public:
  ~LampQuerySession() { Cancel(); }
  std::shared_ptr<const LampQueryJob> Replace(std::shared_ptr<const SelectedLampResult> source,
                                              LampQueryRequest request);
  void Cancel();
  bool Publish(const std::shared_ptr<const LampQueryJob>& job, std::shared_ptr<const LampQueryResult> result);
  std::shared_ptr<const LampQueryResult> Retained() const;

 private:
  mutable std::mutex mutex_;
  uint64_t revision_ = 0;
  std::shared_ptr<const LampQueryJob> current_;
  std::shared_ptr<const LampQueryResult> retained_;
};

}  // namespace lumice
#endif
