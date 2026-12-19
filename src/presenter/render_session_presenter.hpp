#ifndef LUMICE_PRESENTER_RENDER_SESSION_PRESENTER_HPP
#define LUMICE_PRESENTER_RENDER_SESSION_PRESENTER_HPP

#include <optional>

#include "include/lumice_engine.h"
#include "presenter/render_session_snapshot.hpp"
#include "presenter/scene_document.hpp"

namespace lumice::gui {

// Commands and observations are separate: only a successful engine response advances intent.
enum class RunIntent { kNone, kLoaded, kRunning, kStopping, kStopped, kRunCompleted };

struct EngineCommit {
  LUMICE_ErrorCode error = LUMICE_OK;
  bool reused = false;
  uint64_t epoch = 0;
};

// The adapter owns threads, server and GL lifetimes. Stop is an asynchronous request; its
// completion is supplied separately to Observe. A prepared scene belongs to the adapter.
class IEngineSession {
 public:
  virtual ~IEngineSession() = default;
  virtual EngineCommit Commit() = 0;
  virtual EngineCommit Continue(bool infinite, LUMICE_RayCount rays) = 0;
  virtual void PausePolling() = 0;
  virtual void StartPolling() = 0;
  virtual void WakeForRestart() = 0;
  virtual void Stop() = 0;
  virtual bool PushDisplay(const SceneDocument& document) = 0;
};

struct GuiEffects {
  bool need_resim = false;
  bool need_hard_reset = false;
  bool need_display_push = false;
  friend bool operator==(const GuiEffects& a, const GuiEffects& b) {
    return a.need_resim == b.need_resim && a.need_hard_reset == b.need_hard_reset &&
           a.need_display_push == b.need_display_push;
  }
  friend bool operator!=(const GuiEffects& a, const GuiEffects& b) { return !(a == b); }
};

// Session-only values: never serialized into SceneDocument. GuiState inherits this owner,
// not a mirror of it. All methods are framework-free and run on the display thread.
struct RenderSessionPresenter {
  enum class SimState { kIdle, kSimulating, kStopping, kDone, kModified };
  SimState sim_state = SimState::kIdle;
  RunIntent run_intent = RunIntent::kNone;
  bool dirty = false;
  uint64_t committed_epoch = 0;
  // The last render's epoch still identifies its picture after Analyze replaces
  // the consumer. Only the render consumer can recolor or continue it.
  bool server_session_is_analysis = false;
  void ObserveConsumer(uint64_t epoch, int session_kind);
  bool HasLiveCommit() const { return committed_epoch != 0 && !server_session_is_analysis; }
  uint64_t display_epoch_floor = 0;
  unsigned long long last_uploaded_texture_serial = 0;
  bool upload_latched = false;
  unsigned long long upload_latch_epoch = 0;
  LUMICE_RayCount stats_ray_seg_num = 0;
  LUMICE_RayCount stats_sim_ray_num = 0;
  LUMICE_RayCount stats_crystal_num = 0;
  LUMICE_RayCount stats_orientation_num = 0;
  float snapshot_intensity = 0;
  float snapshot_emitted_energy = 0;
  int effective_pixels = 0;
  unsigned long long texture_upload_count = 0;
  // Mono: source solid angle times sky radiance. Composite: participating-lane P99.
  float p99_raw_y = 0;
  float ev_auto = 0;
  float target_white = 135;
  bool show_composite_preview = true;
  bool last_uploaded_as_composite = false;
  // Print needs linear Y and B-R measures the spectrum, not a chosen palette. Both
  // temporarily override the toggle, including for a proposed screenshot mode.
  bool EffectiveShowCompositePreview(const RenderConfig& target) const {
    return show_composite_preview && !IsPrintTone(target) && !IsChannelBrDisplay(target);
  }
  struct RetainedFrames {
    std::shared_ptr<const TexturePayload> accepted;
    std::shared_ptr<const TexturePayload> pending;
    unsigned long long pending_serial = 0;
  };
  RetainedFrames retained;
  struct CommitGate {
    uint64_t epoch = 0;
    std::optional<double> since_ms;
  };
  CommitGate commit_gate;

  // Injected monotonic time keeps machine-cadence backpressure deterministic in tests.
  bool DeferAutoCommit(bool user_initiated, uint64_t epoch, int lifecycle, LUMICE_RayCount rays, double now_ms,
                       int timeout_ms);

  struct ConfigSnapshot {
    StableIdPool<CrystalId, CrystalConfig> crystals;
    StableIdPool<FilterId, FilterConfig> filters;
    std::vector<Layer> layers;
    SunConfig sun;
    LampConfig lamp;
    bool use_lamp = false;
    SimConfig sim;
    RenderConfigResimFields renderer_resim;
    float renderer_background[3];
    float renderer_paper[3];
    std::vector<ColorClassConfig> raypath_color;
    int raypath_color_mode = kDocumentColorPainter;
    bool exclusive_colors = false;
    bool natural_visible = true;
    // Kept inline: engine-only snapshot tests use this value projection without the GUI object library.
    static ConfigSnapshot From(const SceneDocument& state) {
      // Capture and restore the same resimulation projection; view preferences stay live.
      ConfigSnapshot s;
      s.crystals = state.crystals;
      s.filters = state.filters;
      s.layers = state.layers;
      s.sun = state.sun;
      s.lamp = state.lamp;
      s.use_lamp = state.use_lamp;
      s.sim = state.sim;
      s.renderer_resim = RenderConfigResimFields::From(state.renderer);
      std::copy(std::begin(state.renderer.background), std::end(state.renderer.background), s.renderer_background);
      std::copy(std::begin(state.renderer.paper), std::end(state.renderer.paper), s.renderer_paper);
      s.raypath_color = state.raypath_color;
      s.exclusive_colors = state.exclusive_colors;
      s.raypath_color_mode = state.raypath_color_mode;
      s.natural_visible = state.natural_visible;
      return s;
    }
    void ApplyTo(SceneDocument& state) const {
      state.crystals = crystals;
      state.filters = filters;
      state.layers = layers;
      state.sun = sun;
      state.lamp = lamp;
      state.use_lamp = use_lamp;
      state.sim = sim;
      renderer_resim.ApplyTo(state.renderer);
      std::copy(std::begin(renderer_background), std::end(renderer_background), state.renderer.background);
      std::copy(std::begin(renderer_paper), std::end(renderer_paper), state.renderer.paper);
      state.raypath_color = raypath_color;
      state.exclusive_colors = exclusive_colors;
      state.raypath_color_mode = raypath_color_mode;
      state.natural_visible = natural_visible;
    }
  };
  // Revert and exposure interpret the retained picture, including a baked file.
  // Server operations instead need the current render consumer's configuration.
  std::optional<ConfigSnapshot> last_committed_state;
  const ConfigSnapshot* LiveCommitConfig() const {
    return HasLiveCommit() && last_committed_state ? &*last_committed_state : nullptr;
  }
  struct DisplayStateBaseline {
    std::vector<ColorClassDisplayState> color_display;
    int raypath_color_mode = 0;
    bool natural_visible = true;

    friend bool operator==(const DisplayStateBaseline& a, const DisplayStateBaseline& b) {
      return a.natural_visible == b.natural_visible && a.color_display == b.color_display &&
             a.raypath_color_mode == b.raypath_color_mode;
    }
    friend bool operator!=(const DisplayStateBaseline& a, const DisplayStateBaseline& b) { return !(a == b); }
  };
  std::optional<DisplayStateBaseline> last_pushed_display_state;
  std::optional<float> last_pushed_composite_ev;

  void MarkDirty() { dirty = true; }
  // A hard edit fences late old pixels, but MUST NOT clear the accepted picture or exposure.
  void MarkStructHardDirty() {
    MarkDirty();
    display_epoch_floor = committed_epoch;
  }
  void InvalidateEffectsBaselines() { last_pushed_display_state.reset(); }
  void ResetDisplayGenerationForBackendSwap();
  void ResetDocument(const SceneDocument* baked_document, bool document_dirty);
  EngineCommit Run(IEngineSession& engine, const SceneDocument& document, bool expect_rebuild);
  bool Continue(IEngineSession& engine, const SceneDocument& document);
  bool RequestStop(IEngineSession& engine);
  bool Revert(SceneDocument& document);
  void Observe(const PreviewSnapshot* snapshot, bool stop_inflight);
  bool UploadRequested(const PreviewSnapshot& snapshot, bool show_composite) const;
  // Called ONLY after the real upload returns. Failure may latch but cannot advance display facts.
  void RetainPending(const PreviewSnapshot& snapshot);
  void CompleteDisplay(bool as_composite, bool success);
  void AdoptExposure(float intensity, float emitted_energy, int pixels, float anchor);
  void CompleteUpload(const PreviewSnapshot& snapshot, bool as_composite, bool success);
  void ApplyEffects(const SceneDocument& document, IEngineSession* engine, const GuiEffects& effects);
  static DisplayStateBaseline SnapshotDisplayState(const SceneDocument& document);
  static std::optional<unsigned long long> CalibrationThreshold(LUMICE_RayCount rays, double elapsed_ms, int window_ms,
                                                                unsigned long long floor);
};

RenderSessionPresenter::SimState ReconcileSimState(RunIntent intent, uint64_t committed_epoch,
                                                   const PreviewSnapshot* snapshot, bool dirty);
bool ShouldUploadPayload(const PreviewSnapshot& snapshot, unsigned long long last_serial, uint64_t floor);
bool ShouldBlockUploadForLatch(bool latched, unsigned long long latch_epoch, unsigned long long committed_epoch);
bool ShouldApplyStats(const PreviewSnapshot& snapshot, uint64_t committed_epoch);
bool ShouldUseCompositeUpload(bool is_composite, bool show_composite);
bool ShouldFireCompositeUpload(const PreviewSnapshot& snapshot, unsigned long long last_serial, uint64_t floor,
                               bool show_composite, bool last_as_composite);
GuiEffects ReconcileGuiEffects(const SceneDocument& document, const RenderSessionPresenter& session);
bool MatchesCommitExceptRayBudget(const SceneDocument& document, const RenderSessionPresenter& session);

}  // namespace lumice::gui
#endif
