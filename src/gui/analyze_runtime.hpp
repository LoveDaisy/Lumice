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
#include "util/dual_fisheye_grid.hpp"

namespace lumice::gui {

// T-session only. Neither these preferences nor the Inspector's camera enter a scene.
enum class InspectorProfile { kArc, kFiber };
struct InspectorDisplay {
  bool info = true, full_range = false, rgb_transmission = false;
  bool collapsed_density = false, sky_map = true;
  bool tir_markers = false, optical_bounds = false, corridor_walls = false;
  bool entry_grazing = false, exit_grazing = false;
  bool lamp_outline = true, eye_adjacent = false;  // Independent Lamp-only display preferences.
  bool ShowGrazing() const { return entry_grazing || exit_grazing; }
  int active_event = -1, hovered_event = -1;  // Transient indices in the selected curve's spectral snapshot.
  int pinned_step = -1, preview_step = -1;    // Literal interface indices; not cached with query results.
  unsigned factors = 31;
  int crystal_frame = 0;                            // 0: world, 1: crystal body
  std::array<double, 3> splits{ 0.77, 0.32, 0.5 };  // workspace width, curve height, bottom-left width
  InspectorProfile profile = InspectorProfile::kArc;
  bool blur = true, chromatic = true, terrain = false;
  double camera_yaw = components::ObjectOrbitView::kDefaultYaw;
  double camera_pitch = components::ObjectOrbitView::kDefaultPitch;
  double camera_zoom = components::ObjectOrbitView::kDefaultZoom;
  // Sphere angles orbit in the path's default-target frame, including polar targets.
  double sphere_yaw = 0, sphere_pitch = 0, sphere_zoom = 1;
  bool sphere_contours = true, sphere_tir = true, sphere_trajectory = true;
  bool crystal_face_labels = false, crystal_energy = true;
};
struct InspectorRaster {
  static constexpr int kWidth = DualFisheyeGrid::kWidth, kHeight = DualFisheyeGrid::kHeight;
  presenter::SkyBrightnessMap map;
  LUMICE_ErrorCode error = LUMICE_OK;
  bool requested = false;
};
struct InspectorSnapshot {
  std::shared_ptr<const presenter::GrazingOverlay> grazing;
  std::shared_ptr<const presenter::LampOverlay> lamp;
  std::map<int, presenter::CurveDetails> profiles;
  presenter::PointPayload point;
  std::shared_ptr<const presenter::CollapsedSection> collapsed;
  std::optional<presenter::NodeSelection> collapsed_origin;
  std::optional<std::array<double, 3>> fiber_sky;  // Identity of the completed query, including empty results.
  presenter::NodeDetails selected;
  std::optional<presenter::NodeSelection> detail_selection;
  std::optional<LUMICE_AnalyzeDecomposition> decomposition;
  std::shared_ptr<const presenter::SphereData> sphere;
  std::map<std::vector<int>, std::shared_ptr<const presenter::SphereData>> spheres;
  std::shared_ptr<const presenter::RandomRadialData> radial;
  std::map<std::vector<int>, std::shared_ptr<const presenter::RandomRadialData>> radials;
  int radial_bin = -1, radial_feature = -1;
  double radial_delta_rad = 0;
  bool radial_initialized = false;
  std::optional<LUMICE_AnalyzeNode> radial_node;
  std::optional<presenter::RadialPose> radial_pose;
  std::optional<std::array<double, 3>> radial_sky;
  int active_member = 0;  // Base sky-distinct representative, never an appended Fiber source.
  std::vector<std::optional<double>> member_contributions;  // Weighted integrals at the queried sky point.
  std::vector<presenter::Claim> terrain;
  InspectorRaster raster;
  LUMICE_CrystalMesh mesh{};
  std::string note;
};

// Draw adapters emit these commands; no view mutates a model or runs a query.
struct InspectorEdit {
  enum class Kind {
    kNone,
    kArcNode,
    kRadialCursor,
    kOpticalBounds,
    kMember,
    kSkyPoint,
    kLayer,
    kSkeleton,
    kFollow,
    kFiber,
    kCollapsedDensity,
    kInfo,
    kSplit,
    kCrystalFrame,
    kCrystalFaceLabels,
    kCrystalEnergy,
    kProfile,
    kBlur,
    kChromatic,
    kTerrain,
    kFactor,
    kRange,
    kRgb,
    kTirMarkers,
    kCorridorWalls,
    kEntryGrazing,
    kExitGrazing,
    kLampOutline,
    kEyeAdjacent,
    kActiveEvent,
    kHoveredEvent,
    kPinStep,
    kPreviewStep,
    kOrbit,
    kZoom,
    kResetCamera,
    kSphereOrbit,
    kSphereZoom,
    kSphereReset,
    kSphereContours,
    kSphereTir,
    kSphereTrajectory,
    kSkyMap,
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
  void SetInspectorOpen(bool open);
  void SetMainSkyOpen(bool open);
  bool MainViewBusy() const;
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
  components::PressCapture crystal_press, profile_press, sphere_press;

 private:
  enum class Work {
    kTrace,
    kBoundaries,
    kGrazing,
    kLampOutline,
    kSelection,
    kFiber,
    kDensityProfile,
    kTerrain,
    kBandSum,
    kSphere,
    kRandomRadial
  };
  struct Completion;
  struct CacheEntry {
    presenter::InspectorInput input;
    std::uint64_t generation;
    presenter::SkeletonChoice skeleton;
    presenter::AnalyzeViewModel model;
    std::shared_ptr<InspectorSnapshot> snapshot;
    bool band_complete, terrain_complete;
    InspectorProfile profile;
    std::string status;
  };
  bool BandSumEnabled() const {
    return !input_.lamp && (band_sum_enabled_ || (inspector_sky_requested_ && display_.sky_map));
  }
  bool SpectralEnabled() const { return display_.rgb_transmission || display_.tir_markers; }
  bool IndependentWork() const;
  bool GrazingWanted() const;
  bool LampWanted() const;
  void WithdrawGrazing();
  void SaveCache();
  void ResetPointDerivedSnapshot();
  void Activate();
  void Request(Work work);
  void Start();
  bool NeedsEnrichment() const;
  static Completion Compute(presenter::InspectorInput input, presenter::AnalyzeViewModel model,
                            std::shared_ptr<const InspectorSnapshot> previous, Work work,
                            std::shared_ptr<presenter::QueryTicket> ticket, bool focus_fiber, bool enrich_collapsed,
                            bool spectral);
  presenter::InspectorInput input_;
  presenter::AnalyzeViewModel model_;
  InspectorDisplay display_;
  std::optional<presenter::NodeSelection> arc_context_;  // Return address within this path/skeleton epoch.
  std::shared_ptr<InspectorSnapshot> snapshot_ = std::make_shared<InspectorSnapshot>();
  std::future<std::shared_ptr<Completion>> worker_;
  std::shared_ptr<presenter::QueryTicket> ticket_;
  std::optional<Work> pending_;
  std::list<CacheEntry> cache_;  // most recently used first; includes the active ready entry
  Work active_work_ = Work::kTrace;
  std::vector<int> worker_faces_;
  std::uint64_t revision_ = 0, generation_ = 0, epoch_ = 0, worker_epoch_ = 0;
  bool opened_ = false, cancelled_ = false, ready_ = false;
  bool main_sky_open_ = false;
  bool inspector_open_ = true;  // Standalone runtimes prefetch sphere data; workspace supplies its window state.
  bool inspector_sky_requested_ = false;  // A display preference alone is not a visible raster consumer.
  bool band_sum_enabled_ = false, band_complete_ = false, terrain_complete_ = false;
  std::string status_ = "No path. Open a literal path to inspect it.";
};

// The worker preloads the same native curve that the profile view will display.
int InspectorProfileCurveIndex(const presenter::AnalyzeViewModel& model, InspectorProfile profile,
                               const std::vector<int>& active_faces);
std::vector<LUMICE_AnalyzeSkyPixel> InspectorSkyPixels(std::vector<int>* raster_indices = nullptr,
                                                       bool lower_first = false);

}  // namespace lumice::gui
