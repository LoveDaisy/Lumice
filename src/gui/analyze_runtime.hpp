#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "gui/components/object_orbit.hpp"
#include "presenter/derived_query_node.hpp"
#include "presenter/inspector_presentation.hpp"
#include "presenter/lamp_distance_profile.hpp"
#include "presenter/lamp_preview.hpp"
#include "presenter/lamp_spatial_density.hpp"
#include "presenter/sky_raster_layer.hpp"
#include "util/dual_fisheye_grid.hpp"

namespace lumice::gui {

// T-session only. Neither these preferences nor the Inspector's camera enter a scene.
enum class InspectorProfile { kArc, kFiber };
struct InspectorDisplay {
  bool info = true, full_range = false, rgb_transmission = false;
  bool collapsed_density = false, sky_map = true;
  bool tir_markers = false, optical_bounds = false, corridor_walls = false;
  bool entry_grazing = false, exit_grazing = false;
  bool lamp_preview = false;
  bool lamp_preview_auto = false;
  presenter::LampDistanceScale distance_scale = presenter::LampDistanceScale::kLinear;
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
  presenter::SkyRasterLayer Layer() const {
    const auto view = map.View();
    presenter::SkyRasterLayer layer;
    layer.width = kWidth;
    layer.height = kHeight;
    if (view) {
      layer.pixels = view->brightness;
      layer.pixel_count = view->pixel_count;
      layer.identity = view->brightness;
      layer.valid = error == LUMICE_OK && !view->pinned && !view->truncated;
    }
    return layer;
  }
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
  using Kind = presenter::InspectorAction;
  Kind kind = Kind::kNone;
  int index = 0, node = 0;
  bool enabled = false;
  std::array<double, 3> vector{};
  std::vector<LUMICE_LampSelectionPlane> planes{};
};

// The owner pumps before drawing and applies edits afterward. Every query uses
// the same cancellable node lifecycle; analytic execution is serialized, spatial
// stages run independently, and the host merges
// independent payloads without rewinding the live cursor. Reset joins all nodes
// before releasing the model, snapshots, or borrowed query state.
class AnalyzeRuntime {
 public:
  AnalyzeRuntime();
  ~AnalyzeRuntime();
  AnalyzeRuntime(const AnalyzeRuntime&) = delete;
  AnalyzeRuntime& operator=(const AnalyzeRuntime&) = delete;

  void Open(presenter::InspectorInput input, std::uint64_t generation = 0, presenter::FrozenLampScene frozen_lamp = {});
  void SetLampPreviewEnabled(bool enabled);
  void CancelLampPreview();
  void RetryLampSample();
  void PickLampSample(std::optional<std::size_t> index);
  std::shared_ptr<const LUMICE_SelectedLampReplay> LampSample() const { return lamp_sample_.Value(); }
  bool LampSampleBusy() const { return lamp_sample_.Busy(); }
  std::optional<std::size_t> LampSampleIndex() const { return lamp_sample_index_; }
  bool LampPreviewCancelled() const { return lamp_cancelled_; }
  bool SelectedLampBusy() const { return selected_lamp_.Busy(); }
  bool LampQueryBusy() const {
    return lamp_sample_.Busy() || lamp_reference_.Busy() || lamp_query_.Busy() || lamp_density_.Busy() ||
           lamp_spatial_profile_.Busy();
  }
  void SetLampQuerySlice(presenter::LampQuerySlice slice);
  const presenter::LampQuerySlice& LampSlice() const { return lamp_slice_; }
  std::shared_ptr<const presenter::SelectedLampCapture> SelectedLampResult() const { return selected_lamp_.Value(); }
  std::shared_ptr<const presenter::LampPreview> LampQueryResult() const { return lamp_query_.Value(); }
  std::shared_ptr<const presenter::LampPathReference> LampReferenceResult() const { return lamp_reference_.Value(); }
  // Capture-owned reference data survives every downstream selection edit.
  const presenter::LampDistanceProfile* DistanceProfile() const {
    const auto reference = lamp_slice_.planes.empty() ? lamp_reference_.Value() : lamp_spatial_profile_.Value();
    if (!reference || reference->error != LUMICE_OK) {
      return nullptr;
    }
    const auto& profile = reference->Profile(lamp_slice_.distance_scale);
    return profile.available ? &profile : nullptr;
  }
  std::shared_ptr<const presenter::LampSpatialDensity> SpatialDensity() const { return lamp_density_.Value(); }
  lamp_scene::Vec3 DensityLamp() const {
    return { input_.sun[0] * input_.lamp->distance, input_.sun[1] * input_.lamp->distance,
             input_.sun[2] * input_.lamp->distance };
  }
  std::optional<double> DensityGround() const { return input_.lamp ? input_.lamp->ground : std::nullopt; }
  presenter::LampDensityCamera density_camera;
  LUMICE_AnnotationView density_eye{};
  bool density_selected_only = false;
  components::PressCapture density_press;
  presenter::SkyRasterLayer PathRaster() const;
  std::string LampPreviewStatus() const;
  std::string LampGeometryStatus() const;
  void SetBandSumEnabled(bool enabled);
  void SetInspectorOpen(bool open);
  void SetMainSkyOpen(bool open);
  bool MainViewBusy() const;
  std::string BandSumStatus() const;
  void Reset(bool preserve_display = false);
  void Poll();
  void Apply(const InspectorEdit& edit);
  void Cancel();
  bool PathQueryBusy() const { return pending_ || WorkerBusy(); }
  const char* ActivityLabel() const {
    const bool sample = SelectedLampBusy() || LampQueryBusy();
    return PathQueryBusy() && sample ? "Path query + MC sample..." : sample ? "MC sample..." : "Path query...";
  }
  bool Busy() const { return PathQueryBusy() || selected_lamp_.Busy() || LampQueryBusy(); }
  bool Cancelled() const { return cancelled_; }
  const presenter::AnalyzeViewModel& Model() const { return model_; }
  const presenter::InspectorInput& Input() const { return input_; }
  const InspectorSnapshot& Snapshot() const { return *snapshot_; }
  const InspectorDisplay& Display() const { return display_; }
  const std::string& Status() const { return status_; }
  presenter::InspectorCapabilities Capabilities() const {
    return presenter::DeriveInspectorCapabilities(input_, LampPreviewEligible());
  }
  std::uint64_t Revision() const { return revision_; }

  // Input latches belong to the host, not to the stateless views or immutable result.
  components::PressCapture crystal_press, profile_press, sphere_press;
  components::PressCapture distance_brush;
  presenter::LampQuerySlice distance_drag_start;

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
    kRandomRadial,
    kCount
  };
  struct Completion;
  struct QueryContext;
  struct Query;
  struct PathKey {
    presenter::InspectorInput input;
    std::uint64_t generation;
    presenter::SkeletonChoice skeleton;
    bool operator==(const PathKey& other) const;
  };
  struct SelectedLampKey {
    presenter::FrozenLampScene frozen;
    std::vector<int> faces;
    bool operator==(const SelectedLampKey& other) const { return frozen == other.frozen && faces == other.faces; }
  };
  struct LampReferenceKey {
    std::shared_ptr<const presenter::SelectedLampCapture> source;
    std::vector<double> edges;
    bool operator==(const LampReferenceKey& other) const { return source == other.source && edges == other.edges; }
  };
  struct LampSpatialProfileKey {
    LampReferenceKey reference;
    std::vector<LUMICE_LampSelectionPlane> planes{};
    bool operator==(const LampSpatialProfileKey& other) const {
      return reference == other.reference && presenter::SameLampPlanes(planes, other.planes);
    }
  };
  struct LampQueryKey {
    std::shared_ptr<const presenter::SelectedLampCapture> source;
    presenter::LampQuerySlice slice;
    bool operator==(const LampQueryKey& other) const { return source == other.source && slice == other.slice; }
  };
  struct LampSampleKey {
    std::shared_ptr<const presenter::SelectedLampCapture> source;
    LUMICE_RayCount run;
    std::size_t event;
    bool operator==(const LampSampleKey& b) const { return source == b.source && run == b.run && event == b.event; }
  };
  std::optional<std::size_t> lamp_sample_index_;
  presenter::DerivedQueryNode<LampSampleKey, LUMICE_SelectedLampReplay> lamp_sample_{
    presenter::CachePolicy::PinLatest()
  };
  struct CacheEntry {
    presenter::AnalyzeViewModel model;
    std::shared_ptr<InspectorSnapshot> snapshot;
    bool band_complete, terrain_complete;
    InspectorProfile profile;
    std::string status;
  };
  bool BandSumEnabled() const {
    return !input_.lamp && Capabilities().has_sky_raster &&
           (band_sum_enabled_ || (inspector_sky_requested_ && display_.sky_map));
  }
  bool LampPreviewEligible() const {
    return input_.lamp && frozen_lamp_.scene && !input_.faces.empty() && input_.faces.size() <= LUMICE_QUERY_MAX_HITS;
  }
  bool LampPreviewWanted() const;
  void StartLampPreview();
  void PollLampPreview();
  bool SpectralEnabled() const { return display_.rgb_transmission || display_.tir_markers; }
  bool WorkerBusy() const;
  Query& QueryFor(Work work);
  const Query& QueryFor(Work work) const;
  void RefreshPath();
  bool GrazingWanted() const;
  bool LampWanted() const;
  void WithdrawGrazing();
  void SaveCache();
  void ResetPointDerivedSnapshot();
  void Activate();
  void Request(Work work);
  void Start();
  bool NeedsEnrichment() const;
  presenter::InspectorInput input_;
  presenter::AnalyzeViewModel model_;
  InspectorDisplay display_;
  // Swap on source changes so each source retains its own manually adjusted layout.
  std::array<double, 3> other_source_splits_{ 0.77, 0.40, 0.5 };
  std::optional<presenter::NodeSelection> arc_context_;  // Return address within this path/skeleton epoch.
  std::shared_ptr<InspectorSnapshot> snapshot_ = std::make_shared<InspectorSnapshot>();
  // Cache the assembled analytic session once, with the original eight-entry LRU.
  // Individual work nodes transfer their payload to the session and retain none.
  presenter::DerivedQueryNode<PathKey, CacheEntry> path_{ presenter::CachePolicy::Lru(8) };
  presenter::FrozenLampScene frozen_lamp_;
  presenter::LampQuerySlice lamp_slice_;
  presenter::DerivedQueryNode<SelectedLampKey, presenter::SelectedLampCapture> selected_lamp_{
    presenter::CachePolicy::PinLatest()
  };
  presenter::DerivedQueryNode<LampReferenceKey, presenter::LampPathReference> lamp_reference_{
    presenter::CachePolicy::PinLatest()
  };
  presenter::DerivedQueryNode<std::shared_ptr<const presenter::SelectedLampCapture>, presenter::LampSpatialDensity>
      lamp_density_{ presenter::CachePolicy::PinLatest() };
  presenter::DerivedQueryNode<LampSpatialProfileKey, presenter::LampPathReference> lamp_spatial_profile_{
    presenter::CachePolicy::PinLatest()
  };
  presenter::DerivedQueryNode<LampQueryKey, presenter::LampPreview> lamp_query_{ presenter::CachePolicy::PinLatest() };
  std::array<std::unique_ptr<Query>, static_cast<std::size_t>(Work::kCount)> queries_;
  Query* active_ = nullptr;
  std::optional<Work> pending_;
  std::uint64_t revision_ = 0, generation_ = 0, lamp_raster_revision_ = 0;
  bool opened_ = false, cancelled_ = false, ready_ = false;
  bool main_sky_open_ = false, lamp_cancelled_ = false;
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
