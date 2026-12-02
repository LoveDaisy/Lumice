#pragma once

#include <cstdint>
#include <future>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "gui/components/object_orbit.hpp"
#include "presenter/inspector_data.hpp"

namespace lumice::gui {

// T-session only. Neither these preferences nor the Inspector's camera enter a scene.
enum class InspectorLayout { kAuto, kWide, kCompact };
enum class InspectorProfile { kArc, kFiber };
struct InspectorDisplay {
  InspectorLayout layout = InspectorLayout::kAuto;
  int upper_tab = 0, lower_tab = 0, metric = 0;
  InspectorProfile profile = InspectorProfile::kArc;
  bool blur = true, chromatic = true, terrain = false;
  double camera_yaw = components::ObjectOrbitView::kDefaultYaw;
  double camera_pitch = components::ObjectOrbitView::kDefaultPitch;
  double camera_zoom = components::ObjectOrbitView::kDefaultZoom;
};
struct InspectorRaster {
  static constexpr int kWidth = 72, kHeight = 36;
  presenter::SkyBrightnessMap map;
  LUMICE_ErrorCode error = LUMICE_OK;
  bool requested = false;
};
struct InspectorSnapshot {
  std::map<int, presenter::CurveDetails> profiles;
  presenter::PointPayload point;
  presenter::NodeDetails selected;
  std::optional<presenter::NodeSelection> detail_selection;
  std::optional<LUMICE_AnalyzeDecomposition> decomposition;
  std::vector<presenter::Claim> terrain;
  InspectorRaster raster;
  LUMICE_CrystalMesh mesh{};
  std::string note;
};

// Draw adapters emit these commands; none of the four views mutates a model or runs a query.
struct InspectorEdit {
  enum class Kind {
    kNone,
    kArcNode,
    kSkyPoint,
    kLayer,
    kSkeleton,
    kFollow,
    kFiber,
    kLayout,
    kUpperTab,
    kLowerTab,
    kProfile,
    kBlur,
    kChromatic,
    kTerrain,
    kMetric,
    kOrbit,
    kZoom,
    kResetCamera,
    kCancel,
    kRetry
  } kind = Kind::kNone;
  int index = 0, node = 0;
  bool enabled = false;
  std::array<double, 3> vector{};
};

// The owner pumps once before drawing, then applies this frame's edits. One worker owns
// all query-local paths/densities. Replacement/cancel stops it; cursor adoption is
// revision-fenced, independent raster/terrain adoption is path/skeleton-epoch-fenced.
// Destruction cancels AND joins, enclosing every borrowed input and stop handle.
class AnalyzeRuntime {
 public:
  AnalyzeRuntime() = default;
  ~AnalyzeRuntime();
  AnalyzeRuntime(const AnalyzeRuntime&) = delete;
  AnalyzeRuntime& operator=(const AnalyzeRuntime&) = delete;

  void Open(presenter::InspectorInput input, std::uint64_t generation = 0);
  void SetBandSumEnabled(bool enabled);
  std::string BandSumStatus() const;
  void Reset();
  void Poll();
  void Apply(const InspectorEdit& edit);
  void Cancel();
  bool Busy() const { return pending_ || worker_.valid(); }
  bool Cancelled() const { return cancelled_; }
  const presenter::AnalyzeViewModel& Model() const { return model_; }
  const presenter::InspectorInput& Input() const { return input_; }
  const InspectorSnapshot& Snapshot() const { return *snapshot_; }
  const InspectorDisplay& Display() const { return display_; }
  const std::string& Status() const { return status_; }
  std::uint64_t Revision() const { return revision_; }

  // Input latches belong to the host, not to the stateless views or immutable result.
  components::PressCapture crystal_press, profile_press;

 private:
  enum class Work { kTrace, kSelection, kFiber, kTerrain, kBandSum };
  struct Completion;
  struct CacheEntry {
    presenter::InspectorInput input;
    std::uint64_t generation;
    presenter::SkeletonChoice skeleton;
    presenter::AnalyzeViewModel model;
    std::shared_ptr<InspectorSnapshot> snapshot;
    bool band_complete, terrain_complete;
    std::string status;
  };
  void SaveCache();
  void Activate();
  void Request(Work work);
  void Start();
  static Completion Compute(presenter::InspectorInput input, presenter::AnalyzeViewModel model,
                            std::shared_ptr<const InspectorSnapshot> previous, Work work,
                            std::shared_ptr<presenter::QueryTicket> ticket);
  presenter::InspectorInput input_;
  presenter::AnalyzeViewModel model_;
  InspectorDisplay display_;
  std::shared_ptr<InspectorSnapshot> snapshot_ = std::make_shared<InspectorSnapshot>();
  std::future<std::shared_ptr<Completion>> worker_;
  std::shared_ptr<presenter::QueryTicket> ticket_;
  std::optional<Work> pending_;
  std::list<CacheEntry> cache_;  // most recently used first; includes the active ready entry
  Work active_work_ = Work::kTrace;
  std::uint64_t revision_ = 0, generation_ = 0, epoch_ = 0, worker_epoch_ = 0;
  bool opened_ = false, cancelled_ = false, ready_ = false;
  bool band_sum_enabled_ = false, band_complete_ = false, terrain_complete_ = false;
  std::string status_ = "No path. Open a literal path to inspect it.";
};

bool InspectorIsWide(InspectorLayout mode, float width_in_design_units);
std::vector<LUMICE_AnalyzeSkyPixel> InspectorSkyPixels();

}  // namespace lumice::gui
