#ifndef LUMICE_CORE_SELECTED_LAMP_HPP_
#define LUMICE_CORE_SELECTED_LAMP_HPP_

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "config/proj_config.hpp"
#include "core/backend/backend_kind.hpp"
#include "core/crystal.hpp"
#include "core/raypath.hpp"
#include "core/shared/divergent_shared.h"
#include "core/shared/prism_path_shared.h"

namespace lumice {

// Internal CPU observation contract. Directions use the discovery convention:
// outgoing propagation = -sky. No Render decomposition or GPU capture is implied.
struct SelectedLampRoi {
  bool cone = false;
  std::array<float, 3> outgoing_center{ 0, 0, 1 };
  float radius_rad = 0;
  void Normalize();
  bool Contains(divergent::Vec3 outgoing) const;
};

enum class SelectedLampSampling { kAuto, kOrdinary };
enum class SelectedLampStatus { kComplete, kCancelled, kMemoryLimit, kUnsupported };

struct SelectedLampRequest {
  uint64_t capture_id = 0;
  uint64_t discovery_generation = 0;
  IdType crystal_id = kInvalidId;
  std::vector<IdType> representative;
  uint8_t physical_symmetry = 0;
  SelectedLampRoi roi;
  uint32_t seed = 73;
  size_t replications = 8;
  size_t roots_per_replication = 2048;
  size_t batch_roots = 256;
  size_t memory_bytes = 32 * 1024 * 1024;
  SelectedLampSampling sampling = SelectedLampSampling::kAuto;
  BackendKind backend = BackendKind::kCpu;
};

struct SelectedLampIdentity {
  uint64_t run = 0;
  size_t event = 0;
};

// One actual accepted placement. Reuses of an optical exit share optical_index;
// exits from one emitted root share (batch, entry, root_attempt). Neither is an
// independent sample. Y is the exact float photometry delivered to discovery.
struct SelectedLampEvent {
  divergent::Placement placement{};
  divergent::LampPoint source{};
  uint32_t reuse = 0, branch = 0;
  size_t optical_index = 0;
  size_t outgoing_index = 0;
  uint32_t placement_index = 0;
  float wavelength = 0;
  double y = 0;
};

struct SelectedLampOptical {
  divergent::Event optical{};
  divergent::Vec3 entry_point{};
  divergent::Vec3 exit_point{};
  float root_weight = 0;
  float refractive_index = 0;
  size_t entry_polygon = 0;
  size_t batch = 0;
  size_t entry = 0;
  size_t root_attempt = 0;
  size_t geometry = 0;
  ExitFaceSeq literal{};
};

struct SelectedLampGeometry {
  CrystalGeom body{};
  std::array<float, kCrystalGeomMaxFaces * 3> normals{};
  std::array<float, kCrystalGeomMaxFaces> distances{};
  std::array<IdType, kCrystalGeomMaxFaces> labels{};
  size_t count = 0;
};

struct SelectedLampEntry {
  size_t entry = 0;
  size_t attempts = 0;
  size_t initialized = 0;
  float correction = 1;
  bool directed = false;
};

struct SelectedLampBatch {
  size_t replication = 0;
  uint32_t seed = 0;
  float wavelength = 0;
  size_t roots = 0;
  double emitted_energy = 0;
  size_t event_begin = 0, event_count = 0;
  size_t optical_begin = 0, optical_count = 0;
  size_t geometry_begin = 0, geometry_count = 0;
  size_t entry_begin = 0, entry_count = 0;
};

struct SelectedLampReplay {
  std::array<divergent::Vec3, kMaxHits> points{};
  size_t count = 0;
  divergent::Vec3 outgoing{};
  float optical_weight = 0;
  bool valid = false;
};

// Captured observer distances in metres, including committed prefixes of failed
// runs. Support includes zero-Y events; empty support is NaN. Positive-Y bounds
// are inverse empirical CDFs (smallest b reaching 1%/99% of raw Y), with no
// interpolation. Both are NaN without positive Y. These are not confidence bounds.
struct SelectedLampDistanceBounds {
  double min_b_m = std::numeric_limits<double>::quiet_NaN();
  double max_b_m = std::numeric_limits<double>::quiet_NaN();
  double y_p01_b_m = std::numeric_limits<double>::quiet_NaN();
  double y_p99_b_m = std::numeric_limits<double>::quiet_NaN();
};

class SelectedLampCollector;
class SelectedLampResult {
 public:
  SelectedLampStatus Status() const { return status_; }
  bool HasEstimate() const { return status_ == SelectedLampStatus::kComplete && batch_count_ > 0 && Exposure() > 0; }
  uint64_t RunId() const { return run_id_; }
  const SceneConfig& Scene() const { return scene_; }
  const SelectedLampRequest& Request() const { return request_; }
  const std::vector<ExitFaceSeq>& LegalMembers() const { return members_; }
  size_t EventCount() const { return event_count_; }
  size_t OpticalCount() const { return optical_count_; }
  size_t GeometryCount() const { return geometry_count_; }
  size_t BatchCount() const { return batch_count_; }
  size_t EntryCount() const { return entry_count_; }
  const SelectedLampEvent& EventAt(size_t i) const;
  const SelectedLampOptical& OpticalAt(size_t i) const;
  const SelectedLampGeometry& GeometryAt(size_t i) const;
  const SelectedLampBatch& BatchAt(size_t i) const;
  const SelectedLampEntry& EntryAt(size_t i) const;
  const SelectedLampEvent* Find(SelectedLampIdentity id) const;
  SelectedLampReplay Replay(SelectedLampIdentity id) const;
  divergent::Vec3 Position(SelectedLampIdentity id) const;
  // Actual sampled source; center + offset are summed in double.
  std::array<double, 3> Source(SelectedLampIdentity id) const;
  double SumY() const;
  double Exposure() const;
  double EstimateY() const;  // NaN for incomplete/unsupported/zero-exposure runs.
  double ReplicationY(size_t replication) const;
  const SelectedLampDistanceBounds& DistanceBounds() const { return distance_bounds_; }
  size_t RetainedBytes() const { return retained_bytes_; }
  size_t UsedBytes() const;
  // All records, including provenance, are charged. Allocator and trace-workspace
  // overhead are separately measured; this is a managed-payload budget. Capture
  // also reserves one index per event for publication scratch, not retained here.
  bool CompleteRenderDecomposition() const { return false; }

 private:
  friend class SelectedLampCollector;
  SceneConfig scene_{};
  SelectedLampRequest request_;
  std::vector<ExitFaceSeq> members_;
  uint64_t run_id_ = 0;
  SelectedLampStatus status_ = SelectedLampStatus::kComplete;
  std::unique_ptr<SelectedLampEvent[]> events_;
  std::unique_ptr<SelectedLampOptical[]> optical_;
  std::unique_ptr<SelectedLampGeometry[]> geometry_;
  std::unique_ptr<SelectedLampBatch[]> batches_;
  std::unique_ptr<SelectedLampEntry[]> entries_;
  size_t event_count_ = 0, optical_count_ = 0, geometry_count_ = 0, batch_count_ = 0, entry_count_ = 0;
  size_t event_capacity_ = 0, optical_capacity_ = 0, geometry_capacity_ = 0, batch_capacity_ = 0, entry_capacity_ = 0;
  size_t retained_bytes_ = 0, fixed_bytes_ = 0;
  SelectedLampDistanceBounds distance_bounds_;
  double sum_y_ = 0;
  void SummarizeDistances();
};

// Producer-thread only; cancellation is the sole cross-thread channel. Publication
// seals ownership. Aborting an active wavelength invalidates the whole run and
// rolls back all its records together; restart requires a new collector.
class SelectedLampCollector {
 public:
  SelectedLampCollector(const SceneConfig& scene, SelectedLampRequest request,
                        const std::atomic<bool>* cancel = nullptr);
  SelectedLampCollector(const SelectedLampCollector&) = delete;
  SelectedLampCollector& operator=(const SelectedLampCollector&) = delete;
  SelectedLampCollector(SelectedLampCollector&&) = delete;
  SelectedLampCollector& operator=(SelectedLampCollector&&) = delete;
  // False means terminal stop at a valid boundary; malformed sequencing throws.
  bool BeginReplication(size_t replication, uint32_t seed);
  void BeginBatch();
  void AbortBatch();
  // Producer-thread poll: latches any observed cancellation, even after reset.
  bool StopRequested() const;
  std::shared_ptr<const SelectedLampResult> Finish();
  const SceneConfig& Scene() const;

 private:
  friend class Simulator;
  void CheckScope(const SceneConfig& scene, uint64_t generation, uint32_t session_seed, size_t roots) const;
  void Entry(size_t entry, size_t attempts, size_t initialized, float correction, bool directed);
  bool Matches(IdType crystal, const RaypathRecorder& word) const;
  bool MakePlan(const CrystalConfig& config, const Crystal& crystal, float index, float weight, size_t populations,
                prism::PathSet& plan) const;
  void Add(const Crystal& crystal, size_t& geometry, const SelectedLampOptical& optical,
           const divergent::Placement& placement, divergent::LampPoint source, uint32_t reuse, uint32_t branch,
           size_t placement_index, size_t outgoing_index, float wavelength, size_t& optical_index);
  void CommitBatch(size_t roots, float wavelength, float emitted_energy);
  void BeginRun(uint32_t seed);
  void EndRun(bool completed);
  void RequireWritable() const;
  void RequireActiveBatch() const;
  std::unique_ptr<SelectedLampResult> result_;
  const std::atomic<bool>* cancel_;
  SelectedLampBatch pending_{};
  bool active_ = false, sealed_ = false;
  bool replication_ready_ = false, run_active_ = false;
  size_t next_replication_ = 0;
};

// Synchronous, bounded CPU run. Call from a worker and flip cancel from its owner.
// Independent replications retain complete wavelength batches and their failures.
std::shared_ptr<const SelectedLampResult> RunSelectedLamp(const SceneConfig& scene, SelectedLampRequest request,
                                                          const std::atomic<bool>* cancel = nullptr);

}  // namespace lumice
#endif
