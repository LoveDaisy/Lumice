#ifndef LUMICE_GUI_STATE_HPP
#define LUMICE_GUI_STATE_HPP

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "gui/crystal_renderer.hpp"
#include "gui/gui_constants.hpp"
#include "gui/view_look_at_types.hpp"
#include "include/lumice_base.h"    // LUMICE_RayCount (64-bit ray-count type)
#include "include/lumice_engine.h"  // LUMICE_RayCount (64-bit ray-count type)
#include "include/lumice_render.h"  // LUMICE_RayCount (64-bit ray-count type)
#include "include/lumice_scene.h"   // LUMICE_RayCount (64-bit ray-count type)
#include "presenter/analysis_list.hpp"
#include "presenter/engine_scene_bridge.hpp"
#include "presenter/scene_document.hpp"
#include "util/contrast_headroom.hpp"

namespace lumice::gui {

// Last user run-intent (blueprint §5 CQS "last command" channel). This is one of the two
// inputs to ReconcileSimState (the other being the last backend observation). The GUI sets
// this on DoRun/DoStop/DoOpen; SyncFromPoller derives sim_state from it each frame.
//   kNone         — fresh session / CLI-JSON import / .lmc with no baked texture (→ kIdle)
//   kLoaded       — .lmc loaded with a baked result texture (static result, no run → kDone)
//   kRunning      — Run committed; sim_state follows the fresh backend lifecycle
//   kStopping     — Stop issued but the backend is still draining the in-flight batch (async, 1.6).
//                   Optimistic intent-latched display state (→ kStopping); advanced to kStopped by
//                   SyncFromPoller once the background stop completes (g_stop_inflight clears).
//   kStopped      — Stop drained; intent-latched terminal state (→ kStopEndState = kDone, app.cpp)
//   kRunCompleted — Run reached a natural (finite) completion. Intent-latched terminal state
//                   mirroring the kStopping→kStopped Mealy pattern: SyncFromPoller advances
//                   kRunning→kRunCompleted the first time it observes a fresh COMPLETED snapshot
//                   at the current committed_epoch. Once latched, ReconcileSimState maps this
//                   directly to kDone regardless of subsequent snapshot volatility (e.g. a
//                   transient valid=false observation) — closing off AC1's root cause (b)
//                   "completion state not latched, recomputed each frame from volatile inputs"
//                   (doc/gui/gui-state-governance.md §4 支柱 2).
//                   DoRun writes run_intent = kRunning unconditionally on a successful commit
//                   (app.cpp), naturally re-arming the latch for the next run.
enum class RunIntent { kNone, kLoaded, kRunning, kStopping, kStopped, kRunCompleted };

struct GuiState : SceneDocument, EntryEditorSession {
  // Named camera target and follow intent. Session-only: files persist the resulting pose, not the
  // instruction to keep rewriting it as scene inputs change.
  LookAtSession look_at;


  // Runtime-derived aspect clamp info — populated by ApplyAspectRatio when an
  // aspect preset cannot be honored on the current monitor (e.g. picking 2:1
  // on a 1280×720 work area). Drives the warning text rendered next to the
  // aspect-ratio combo. NOT serialized into .lmc view-prefs (it's a derived
  // signal, recomputed on every preset change / window-size callback).
  struct AspectClampInfo {
    bool was_clamped = false;
    float requested_preview_ratio = 0.0f;
    float achieved_preview_ratio = 0.0f;
  };
  AspectClampInfo aspect_clamp{};

  // CPU-readable copy of the pixels currently in the background TEXTURE — RGB, row-major,
  // top-down (stbi's native order, which ComputeBgUvTransform's negative scale_y is the single
  // owner of flipping), and the DOWNSAMPLED size, not the file's: it is the same buffer that was
  // handed to UploadBgTexture, so what the eyedropper reads and what the screen shows can never
  // be two different images. Derived runtime cache, not document state: never serialized, never
  // diffed, cleared wherever the texture is (ResetFrontendState's document-switch branches and
  // DoClearBackground). Bounded by the 4096 downsample cap at 4096*4096*3 ~= 50 MB.
  std::vector<unsigned char> bg_pixels;
  int bg_pixel_w = 0;
  int bg_pixel_h = 0;


  // File management
  std::filesystem::path current_file_path;
  bool dirty = false;
  bool save_texture = true;  // Whether to include texture in .lmc save (UI-only, not serialized)

  // Request a GPU trace backend (Metal on Apple, CUDA on NVIDIA). Toggling this
  // reconstructs the server on the next DoRun via MaybeReconstructServerForConstructionProperties
  // (backend is a construction-time topology property: CPU N-worker vs GPU single
  // engine), so the accumulated image resets on toggle. UI-only: not serialized into a
  // document (.lmc) and not in the Revert baseline (ConfigSnapshot).
  //
  // WHY THE FACTORY VALUE IS false, i.e. why a fresh install simulates on the legacy CPU path
  // even on a machine with a perfectly good GPU. This is a settled decision, recorded here
  // because it had been re-argued from scratch more than once with nothing written down:
  //   1. Correctness baseline. This program traced on the CPU for eight years before a GPU
  //      backend existed (first commit 473ef759, 2018-02-23; the TraceBackend seam and the first
  //      device backend arrived in 6b10ba43 / 6cb5857e, 2026-06-04), so every correctness
  //      standard the project has is stated against that path. doc/gpu-single-engine-
  //      implementation.md §3 says the same thing from the GPU side: legacy is ground truth.
  //   2. Division of labour, and the one a user feels. The GPU path is for high-quality output
  //      at large ray counts; the CPU path is for ADJUSTING — dragging a slider, retrying a sun
  //      elevation. A GPU batch is enormous, so its response to a parameter change lags; on the
  //      CPU it does not. Whichever path a first-run user is dropped into is the one they form
  //      their impression of the program's responsiveness from.
  //   3. Interface philosophy. The default trace path is not flipped implicitly.
  // Reason 3 is what this field's PERSONAL DEFAULT does not violate: a user who ticks the box in
  // the Settings panel and saves has made exactly the explicit choice reason 3 asks for, and
  // storing it is honouring that choice rather than the program making one for them. The stored
  // value lives under the override file's `app` root key — never the document half — see
  // user_defaults.hpp's app-preferences block and doc/gui/gui-state-governance.md §8.
  bool use_gpu_backend = false;

  // Number of CPU simulation workers a NEW server is constructed with. 0 = automatic: one per
  // physical core on Linux/macOS, one per logical core on Windows, capped per platform
  // (LUMICE_ServerConfig::num_workers's own meaning for 0, server.cpp —
  // deliberately the same convention rather than a second answer to "what does 0 mean here"). Like use_gpu_backend this
  // is a construction-time property, so changing it reconstructs the server on the next DoRun via
  // MaybeReconstructServerForConstructionProperties. On the GPU route the render engine is a single
  // Simulator whatever this says; there the value sizes the server's standing CPU analysis pool
  // instead (the workers a raypath analysis runs on), so it is not ignored on that route either.
  // UI-only: not serialized into a document (.lmc) and not in the Revert baseline (ConfigSnapshot).
  //
  // WHY IT IS AN app PREFERENCE AND NOT A DOCUMENT FIELD. A worker count is a property of the
  // MACHINE, not of the halo being simulated: the same document opened on a laptop and on a
  // workstation wants different numbers, and neither number is a statement about the scene. Put it
  // in the document and it travels with the file — which is precisely the "silent per-machine
  // drift" doc/env-var-policy.md refuses to accept from environment variables, arriving through a
  // different carrier. So its only storage channel is the override file's `app` root key, the same
  // one use_gpu_backend uses, where a value stays on the machine that chose it. See
  // user_defaults.hpp's app-preferences block and doc/gui/gui-state-governance.md §8.
  //
  // No upper bound is enforced here, and that stays true now that the AUTOMATIC value has a
  // measured one (ServerImpl::AutomaticWorkerBaseAndCap(), server.cpp): the cap answers "what
  // should the program pick when nobody said", and a number typed into the Settings panel is
  // somebody saying. Clamping it here would also put a second copy of that cap in a second file, where the
  // two would drift. Oversubscribing threads is slow, not unsafe.
  int worker_count = 0;

  // Startup input only: the preview's live session selection is g_crystal_style. Stored under
  // user_defaults' app root, never in a document or ConfigSnapshot. New/Open/Revert must not
  // re-seed the live selection from this field.
  int entry_edit_preview_style = static_cast<int>(CrystalStyle::kHiddenLine);

  // Mark the config dirty. sim_state is NOT touched here — it is derived once per frame by
  // the single owner ReconcileSimState (I2). A dirty edit on top of a kDone result surfaces as
  // kModified via that reconcile (base kDone + dirty), not via a direct write.
  void MarkDirty() { dirty = true; }

  // Mark a struct-tier hard change. Any struct-tier field diff (filter topology, MS layer
  // count, projection, ray_num, etc. — see gui_state_tiers.hpp T-struct·hard) requires the
  // next struct commit to rebuild the server (epoch++) rather than reuse consumers. Named
  // "struct-hard" to align with doc/gui/gui-state-governance.md §档位表 T-struct·hard; the
  // pre-353.5 name `MarkFilterDirty` was misleading (it never was filter-only — any struct
  // hard-reset routed through here). Beyond MarkDirty it raises display_epoch_floor to the
  // current committed_epoch, so any payload still being produced by the OLD generation
  // (epoch <= committed_epoch) is blocked by the upload gate (payload_epoch > floor). The next
  // commit mints epoch+1, whose payloads clear the floor and reach the screen. This replaces the
  // old intensity_locked boolean with a monotone epoch key (blueprint §7 / I1).
  //
  // It deliberately does NOT clear the display (snapshot_intensity / snapshot_emitted_energy /
  // p99_raw_y stay as they are). The frame on screen stays up until the new generation replaces
  // it under blueprint §7's rules — quality gate, 500 ms timeout fallback, terminal frame always
  // uploaded — which is also how a zero-ray new config still turns the preview black once it
  // runs. An immediate clear used to live here; it assumed a new commit always follows within
  // the 70 ms live-edit debounce, which is false once a run has finished (no auto-commit on
  // kModified), so a hard edit after a finished run blanked the preview until the next Run —
  // and a Revert then restored "Done" over a black preview. The "config changed, not re-run"
  // cue is the top bar's Modified state + Revert, not a blank frame.
  // MarkDirty (crystal/sun scrub) does not raise the floor, so the previous generation's
  // late payloads keep flowing for soft edits (carry-forward, §3.3).
  void MarkStructHardDirty() {
    MarkDirty();
    display_epoch_floor = committed_epoch;
  }

  // Backend swap (CPU<->GPU) destroys the live server and constructs a fresh one whose epoch
  // authority (server-side committed_epoch_) resets to 0 — the next commit mints epoch 1. The
  // display epoch fence (display_epoch_floor) and the epoch bookkeeping below belong to the OLD
  // server's epoch space; carried across the swap they would fence out the new backend's low-epoch
  // payloads (the upload gate payload_epoch > display_epoch_floor fails whenever the old floor was
  // raised to >=1 by any prior filter edit), freezing the previous backend's texture on screen. A
  // reconstructed server also has no old-generation payloads in flight (the old server is destroyed),
  // so the fence has nothing legitimate left to guard. Reset the display generation to epoch 0 and
  // clear the carried-forward texture so the new backend's first frame reaches the screen. Called by
  // MaybeReconstructServerForConstructionProperties (the sole owner of server reconstruction). The epoch fields are
  // re-established from the fresh server via DoRun's post-commit LUMICE_GetSimLifecycle readback.
  void ResetDisplayGenerationForBackendSwap() {
    committed_epoch = 0;
    display_epoch_floor = 0;
    last_uploaded_texture_serial = 0;
    // A reconstructed server is a new world for uploads too: a latch recorded against the old
    // backend's generation must not suppress the fresh backend's first frame.
    upload_latched = false;
    upload_latch_epoch = 0;
    snapshot_intensity = 0;  // immediate clear; the new backend's first payload fills it back in
    snapshot_emitted_energy = 0;
    p99_raw_y = 0.0f;
    // task-345.4: the new backend has not uploaded anything yet — clear the ground-truth mode
    // record. show_composite_preview is deliberately NOT reset (it is a user preference; a
    // backend swap must not silently flip the user's chosen display mode).
    last_uploaded_as_composite = false;
    // task-color-migration §4 M6 (repush discipline): a backend swap constructs a fresh server
    // with no display state — reset the edge-trigger baseline so the reconciler re-pushes the
    // full display payload on the next reconcile. Routed through the single-entry
    // InvalidateEffectsBaselines() member (code-review round-1 Minor-3) so a future third
    // baseline only needs to be added there, not chased across every reset call site. A member
    // method (rather than a free function) sidesteps the forward-reference problem entirely —
    // sibling member functions may call each other regardless of declaration order within the
    // class body (code-review round-1 Minor-2), so no out-of-class definition is needed.
    InvalidateEffectsBaselines();
  }

  // Panel state (view preference — does not call MarkDirty)
  // not persisted to .lmc (unlike right_panel_collapsed)
  bool left_panel_collapsed = false;

  // Log panel state (view preference — does not call MarkDirty)
  int gui_log_level = 3;   // Index into log level names: 0=trace,1=debug,2=verbose,3=info,4=warning,5=error,6=off
  int core_log_level = 3;  // Same mapping
  bool log_to_file = false;
  bool log_panel_open = false;

  // Color window (task-342.3, view preference, session-only, NOT serialized).
  bool color_window_open = false;

  // "Save current settings as my defaults" panel (defaults_panel.cpp). Session-only for the same
  // reason as color_window_open: which panels are open is not part of the document. The panel's
  // own contents (search text, which rows are unchecked) do NOT live here — they are TU-local to
  // defaults_panel.cpp, are rebuilt every time the panel opens, and have no Revert semantics.
  bool defaults_panel_open = false;

  // The read-only "Summary" window (config_summary_window.cpp): one page of the current document
  // for a screenshot. Session-only like the two above. Unlike the analysis tool's selection, which stays
  // open across a Revert, this one is closed by EVERY FrontendResetReason (app.cpp
  // ResetFrontendState) — the window is a picture of one document, and a reset replaces or
  // restores that document under it.
  bool config_summary_window_open = false;

  // Analyze v2 discovery state. The presenter owns list interpretation; this adapter holds
  // only run intent and the immutable scene values that give a selected literal path meaning.
  // Session-only: never serialized, dirty-diffed, or restored from ConfigSnapshot.
  struct RaypathAnalysisSession {
    presenter::AnalysisList list;
    bool started = false;
    StableIdPool<CrystalId, CrystalConfig> frozen_crystals;
    std::map<int, int> frozen_core_to_pool;
    float frozen_sun_altitude = 20.0f;
    std::array<float, 3> analyzed_cone_center{};
    std::array<char, 256> search{};
    std::optional<std::string> scroll_to;
    std::string message;
    std::string summary_key, summary;  // frozen-selection cache, not another query result owner
    bool inspector_open = false;
  };
  RaypathAnalysisSession analysis;

  enum class WorkspaceMode { kRender, kAnalyze };
  struct AnalyzeWorkspaceSession {
    WorkspaceMode mode = WorkspaceMode::kRender;
  };
  AnalyzeWorkspaceSession workspace;

  // The Angular Distance section's "pick a radius on the preview" mode (angular_dist_picker.hpp).
  // While armed, the preview's left click belongs to the pick — camera orbit and zoom, the
  // background gestures and the analysis window's point pick are all locked out — and the cursor
  // carries a preview ring about `family`'s centre through its own direction. A click on the sky
  // adds that ring's radius to the family's list and disarms; Esc or a right click over the
  // preview disarms with the list untouched.
  //
  // Session tier and not serialized: an armed pick is a gesture in flight, not a property of the
  // document. It lives here rather than in a file-scope global (the eyedropper's g_bg_pick shape)
  // so that every path that rebuilds GuiState — DoNew and therefore ResetTestState — drops it with
  // the rest; ResetFrontendState additionally disarms it by name for the reasons that keep the
  // struct (Open, Revert).
  //
  // Mutually exclusive with the eyedropper (g_bg_pick). The Analyze host also preserves
  // any main-picture press already owned when this picker is armed.
  struct AngularDistPicker {
    bool armed = false;
    AngularDistFamily family = AngularDistFamily::kSun;
    // The eyedropper's latch (BgColorPickState::swallow_drag_until_release) for the same reason:
    // the click that adds the ring fires on the mouse-DOWN frame, and the rest of that press must
    // not reach the camera-orbit branch as a drag once the mode is off. Cleared on release.
    bool swallow_drag_until_release = false;
    // WHICH button's press the latch is holding off — the left click that confirms a pick, or the
    // right click that cancels the armed mode (a plain int, not ImGui's type: this header is also
    // compiled by unit TUs with no imgui include path; the values are the ImGuiMouseButton_Left /
    // _Right constants, pinned by static_assert where imgui.h is present, in app_panels.cpp). The
    // latch ends when THAT button comes up: the release that ends the press that set it, wherever
    // the release happens. Keying the clear to the owning button is what keeps the two spellings
    // independent — a right-click cancel followed by a left release (or the reverse order of
    // buttons) must not clear the other press's latch early, and the left-confirm latch must keep
    // clearing on left release exactly as it always did.
    int swallow_button = 0;
  };
  AngularDistPicker angular_dist_picker;

  // The scene an analysis result DESCRIBES, as DoAnalyze saw it — the identity the panel's
  // freshness line compares against the live document each frame. Exactly the fields that
  // change which raypaths exist and how much energy each carries: crystals / layers / filters /
  // sun / sim, plus the resim projection of the renderer (sim_resolution_index, the one render
  // field that reaches the simulation). Every T-view field is absent — the analysis is over the
  // sphere and a camera move does not re-run it — and so is `raypath_color`: colour classes only
  // classify raypaths that were already traced (the commit's own overflow warning says as much:
  // "the underlying filtering/geometry is unaffected — only color assignment degrades"), so a
  // colour edit leaves the list as true as it was.
  //
  // Not ConfigSnapshot, deliberately: that one is the Revert baseline and so carries
  // `raypath_color`, `background` and `paper` — display fields whose edit must be revertible but
  // must not read as "the list is stale". Not the reconciler's commit-baseline diff either: its
  // hard-reset special cases (a filter's presence flipping, a colour struct edit) serve epoch
  // accounting, not this question. A narrower struct with one question is cheaper than either
  // coupling.
  //
  // CrystalConfig's sticky axis label rides along inside `crystals` (the whole struct is compared
  // by operator==), so a pure relabel — OK on an edit that changed only the label — reads as
  // stale here. That is accepted, conservative overreach: the label is document state, the list's
  // banner is allowed to over-report, and exempting one field would need a second comparator whose
  // every future field would have to be weighed again. Not written as a special case on purpose.
  struct AnalysisSceneIdentity {
    StableIdPool<CrystalId, CrystalConfig> crystals;
    std::vector<Layer> layers;
    StableIdPool<FilterId, FilterConfig> filters;
    SunConfig sun;
    SimConfig sim;
    RenderConfigResimFields renderer_resim;

    static AnalysisSceneIdentity From(const GuiState& state);
    // Does the live document still describe the scene this was captured from?
    bool Matches(const GuiState& state) const;
  };

  // Frozen document identity only. Histogram values, sorting, selection and symmetry
  // belong exclusively to analysis.list.
  struct AnalysisResultView {
    std::optional<AnalysisSceneIdentity> analyzed_scene;
  };
  AnalysisResultView analysis_result;
  // DERIVED each frame from analysis.started and the poller's lifecycle observation
  // (presenter::AnalysisListInProgress). Gates the top bar's Run / New / Open the
  // same way IsBusy does, and the panel's own Analyze button.
  bool analysis_run_in_progress = false;
  // DERIVED each frame from the poller's session_kind observation (SyncFromPoller): the server's
  // current session is a raypath analysis. Continue's gate (WhyCannotContinue) — an analysis
  // session holds no render accumulation to add to. False before the first observation, which is
  // also before any run, when Continue is shut for another reason anyway.
  bool server_session_is_analysis = false;

  // Simulation state — DERIVED, not directly written. ReconcileSimState (app.cpp) is the single
  // owner (I2): it maps (run_intent, committed_epoch, last backend observation, dirty) → sim_state
  // once per frame in SyncFromPoller. The three inputs below are what business ops (DoRun/DoStop/
  // DoOpen) write instead of poking sim_state.
  // kStopping is the optimistic "Stopping…" display state shown while the async Stop drains the
  // in-flight backend batch (1.6). It sits between kSimulating and the terminal state and is NOT
  // demoted by dirty (a draining run is not an editable completed result).
  enum class SimState { kIdle, kSimulating, kStopping, kDone, kModified };
  SimState sim_state = SimState::kIdle;

  // Reconcile inputs (I1/I2). Written by DoRun/DoStop/DoOpen; read by ReconcileSimState.
  RunIntent run_intent = RunIntent::kNone;  // last user command channel (blueprint §5)
  uint64_t committed_epoch = 0;             // epoch the GUI last committed (DoRun reads it back)
  // Epoch floor for the display upload gate (blueprint §7). A payload uploads only when
  // payload_epoch > display_epoch_floor. Raised by MarkStructHardDirty to committed_epoch to fence
  // off the old generation's late payloads (the texture already on screen stays up); monotone. Replaces the old
  // intensity_locked boolean.
  uint64_t display_epoch_floor = 0;
  // Consumer-side exact-once upload cursor (migrated from a SyncFromPoller file-scope static in
  // 1.4). SyncFromPoller uploads a payload only when its snapshot texture_serial differs.
  unsigned long long last_uploaded_texture_serial = 0;

  // Upload failure latch (814): the last auto-upload attempt failed, and auto-uploads stay paused
  // so a constrained machine is not made to re-attempt a giant allocation at the poll rate. The
  // latch is bound to the generation it failed in (upload_latch_epoch = committed_epoch at
  // failure): SyncFromPoller skips the upload branch while both hold, and a new Run (which mints
  // committed_epoch+1) or a document switch re-authorizes exactly one cycle. Explicit retries and
  // the recovery ladder that consumes this state are 814 Step 3. Like the cursor above this is
  // consumer runtime state, not document state — never persisted.
  bool upload_latched = false;
  unsigned long long upload_latch_epoch = 0;

  // Stats from last poll
  LUMICE_RayCount stats_ray_seg_num = 0;
  LUMICE_RayCount stats_sim_ray_num = 0;
  // Sampling-density counters, mirroring LUMICE_StatsResult::crystal_num / ::orientation_num. Same
  // snapshot and staleness semantics as the two above — they travel the identical poller path, epoch gate and
  // DoRun reset, so "updates as the run progresses" holds by construction rather than by a second
  // update path. NOT comparable across backends (see lumice_engine.h: the GPU route reuses one geometry
  // per batch by design); the status-bar tooltip carries that caveat.
  LUMICE_RayCount stats_crystal_num = 0;
  LUMICE_RayCount stats_orientation_num = 0;
  float snapshot_intensity = 0;  // Per-pixel landed intensity for XYZ→RGB normalization
  // Total EMITTED spectral energy behind the displayed snapshot (LUMICE_RawXyzResult::emitted_energy).
  // Not a rescaling of snapshot_intensity above: that one measures what landed on a pixel, this
  // one measures what the source put in, and they differ by every ray a filter, an absorption or
  // a miss removed. It is the denominator absolute exposure mode divides by, and dividing by an
  // input rather than an output is what makes brightness comparable between two documents.
  float snapshot_emitted_energy = 0;
  int effective_pixels = 0;                     // Non-zero pixel count (for stats display)
  unsigned long long texture_upload_count = 0;  // Cumulative texture uploads (diagnostic counter)

  // Auto-EV runtime state (display layer only, not persisted, not in ConfigSnapshot)
  //
  // p99_raw_y holds whichever anchor the CURRENT display mode uses, and the two are different
  // quantities rather than two measurements of one: mono carries the server's
  // anchor_l99_sky (a sky RADIANCE per steradian, measured on the fixed full-sky anchor plane and
  // shared with the CLI), composite carries composite_p99_y (a P99 over the participating class
  // lanes of THIS view). The name predates the split and is kept because it is what the readout
  // and the tests already call it; SyncFromPoller is the single place that picks.
  float p99_raw_y = 0.0f;       // Anchor for the displayed mode; updated each texture upload
  float ev_auto = 0.0f;         // Anchor-derived auto-EV in stops; recomputed from p99_raw_y
  float target_white = 135.0f;  // Target P99 brightness on 0-255 sRGB scale

  // task-345.4: display-time raypath-color composite vs full-spectrum toggle.
  // Neither field triggers MarkDirty/MarkStructHardDirty — this is a display-time
  // choice on which already-produced payload buffer to upload, orthogonal to
  // the sim/dirty/Revert lifecycle (blueprint §4.0).
  // Ownership contract (single-writer discipline, review Suggestion #1):
  //   - `show_composite_preview`: user preference. WRITTEN ONLY by the top-bar
  //     checkbox in RenderTopBar (src/gui/app_panels.cpp; relocated from
  //     RenderStatusBar by task-colored-toggle-to-topbar / 346.3). READ by
  //     SyncFromPoller (folded into effective_composite via
  //     ShouldUseCompositeUpload) and RenderTopBar (checkbox label/highlight
  //     computed from `last_uploaded_as_composite`, not this field directly, to
  //     avoid the transient-hallucination race described in the plan §3 keypoint 2).
  //   - `last_uploaded_as_composite`: ground truth. WRITTEN ONLY by SyncFromPoller
  //     (src/gui/app.cpp) after a successful upload. READ by RenderTopBar to
  //     drive the persistent mode indicator.
  bool show_composite_preview = true;
  bool last_uploaded_as_composite = false;

  // Last committed config snapshot (for Revert — config fields only, no runtime state).
  //
  // Field-sync scope (audited 2026-04; raypath_color added 2026-07 by task-349.2):
  //   Fields mirrored here must be the subset of GuiState classified as "configuration"
  //   (i.e. those reached by MarkDirty, contributing to the dirty/Revert lifecycle).
  //   raypath_color IS configuration: structural color-class edits go through
  //   MarkStructHardDirty, so Revert must restore them; the field was missing from the
  //   original 2026-04 audit and re-added by task-349.2 (Step 2 of plan §3.4).
  //   View preferences (aspect_preset, bg_*, horizon/grid/sun circles, log levels,
  //   left_panel_collapsed, right_panel_collapsed, show_composite_preview,
  //   raypath_color_mode — display state via PushDisplayState, not through MarkDirty),
  //   runtime state (sim_state, run_intent, committed_epoch, display_epoch_floor,
  //   last_uploaded_texture_serial, last_uploaded_as_composite, stats_*, snapshot_intensity,
  //   snapshot_emitted_energy, texture_upload_count), and file management (current_file_path,
  //   dirty, save_texture)
  //   are intentionally excluded.
  //
  // Protection model (plan.md S1):
  //   - sizeof(ConfigSnapshot) guard below fires when THIS struct's fields change,
  //     forcing the developer to update From()/ApplyTo() bodies below.
  //   - It does NOT fire when GuiState gains a new configuration field — that requires
  //     discipline (code review + the field-sync audit comment above). Stronger
  //     protection was deferred (see plan.md S5b) as disproportionate to risk.
  struct ConfigSnapshot {
    StableIdPool<CrystalId, CrystalConfig> crystals;
    StableIdPool<FilterId, FilterConfig> filters;
    std::vector<Layer> layers;
    SunConfig sun;
    SimConfig sim;
    // Deliberately NOT a whole RenderConfig. Two slots, and the split is the point:
    // `renderer_resim` holds exactly the fields whose change counts as a change, so Revert
    // restores that set and nothing wider. The T-view fields (lens_type / fov / elevation /
    // azimuth / roll / visible / front) and exposure_offset are absent *structurally* — not
    // captured-then-skipped-on-restore, which would leave From and ApplyTo asymmetric and the
    // omission easy to lose track of.
    RenderConfigResimFields renderer_resim;
    // background sits outside the resim projection (see RenderConfigResimFields' comment block)
    // yet inside the Revert baseline: editing it must not dirty the document or re-run a finished
    // simulation, but Revert must still put the previous colour back. RenderConfigResimFields
    // cannot express that combination — membership there binds capture, restore and compare
    // together — hence a slot of its own.
    //
    // A bare array rather than a named type, unlike the other "excluded from resim but still
    // Revert-tracked" precedent in this file (ColorClassDisplayState, the display half of
    // raypath_color): that one splits a struct with a dozen mixed-semantics fields, this one is a
    // single colour. If a second RenderConfig field ever needs the same treatment, that is the
    // point to reconsider extracting a named RenderConfigDisplayFields — not before.
    float renderer_background[3];
    // `paper` needs the identical treatment for the identical reason (v4.27): outside the resim
    // projection, inside the Revert baseline.
    //
    // THE SECOND FIELD HAS NOW ARRIVED — the condition the paragraph above names as the point to
    // reconsider extracting a named RenderConfigDisplayFields. Reconsidered, and deliberately not
    // done: the two are still two bare colour triples with nothing to say to each other, so a
    // wrapper would add a type and a From/ApplyTo indirection while removing no duplication worth
    // the name. What would change the answer is a member of this set that is NOT a colour, or a
    // rule the set has to enforce as a whole — either gives the type something to own.
    float renderer_paper[3];
    std::vector<ColorClassConfig> raypath_color;

    // Build a snapshot from the configuration fields of `state`. Implementation is
    // out-of-class (after GuiState is complete) because GuiState is incomplete here.
    static ConfigSnapshot From(const GuiState& state);

    // Restore configuration fields of `state` from this snapshot.
    // IMPORTANT: pure field assignment, no GUI side effects. Callers that need
    // OnLayerStructureChanged(), MarkDirty(), sim_state transitions, etc. must
    // invoke them AFTER ApplyTo() returns.
    void ApplyTo(GuiState& state) const;
  };
  static_assert(std::is_copy_constructible_v<ConfigSnapshot>, "ConfigSnapshot must be copyable");
  static_assert(std::is_copy_assignable_v<ConfigSnapshot>, "ConfigSnapshot must be copy-assignable");
  std::optional<ConfigSnapshot> last_committed_state;

  // task-color-migration (T1) — edge-trigger baseline for the display-state push (plan §3 D3).
  // The frame-tail reconciler diffs the ColorClassDisplayState sub-part of every raypath_color
  // entry + raypath_color_mode against this baseline; a change fires need_display_push,
  // ApplyGuiEffects invokes PushDisplayState, and on success the baseline is updated to the
  // current value — so an idle frame between edits produces zero pushes.
  //
  // Independent from last_committed_state so that (a) pure display edits between two commits
  // still push, (b) commits do not spuriously push if nothing display-side changed. Cleared to
  // nullopt by DoRun success / DoRevert / backend swap via InvalidateEffectsBaselines
  // (plan §4 Step 6): the next frame's reconcile then unconditionally re-pushes the full display
  // state (repush discipline; fixes 偏离 B' — z_order lost after Run). Same-cardinality gate
  // (see gui_state_reconcile.cpp) skips pushing while structural class-count edits settle so we
  // do not spam LUMICE_SetRaypathColors with reject-on-mismatch retries.
  struct DisplayStateBaseline {
    std::vector<ColorClassDisplayState> color_display;
    int raypath_color_mode = 0;

    friend bool operator==(const DisplayStateBaseline& a, const DisplayStateBaseline& b) {
      return a.color_display == b.color_display && a.raypath_color_mode == b.raypath_color_mode;
    }
    friend bool operator!=(const DisplayStateBaseline& a, const DisplayStateBaseline& b) { return !(a == b); }
  };
  std::optional<DisplayStateBaseline> last_pushed_display_state;

  // task-color-migration (T1) — collapse all edge-trigger baselines behind a single reset entry
  // (plan §4 Step 6 / Round 1 review Suggestion 2). Callers reset all baselines via this one
  // method so a future third baseline does not require chasing three DoRun/DoRevert/backend-swap
  // call sites separately (a12：统一原理优先于分类打补丁). A member method (not a free function,
  // code-review round-1 Minor-2) — sibling member functions may reference each other regardless
  // of declaration order within the class body, so this needs no forward declaration and no
  // out-of-class definition, unlike the free-function form this replaced.
  void InvalidateEffectsBaselines() {
    // last_committed_state is deliberately NOT reset here — it is Revert's snapshot, its
    // lifecycle is owned by DoRun (writes) / DoRevert (reads); commingling it with the
    // display-baseline reset would silently break Revert.
    last_pushed_display_state.reset();
  }
};

// ---- Sky reference-point marker predicates (single owner) ----
//
// "Is any marker asking for X" is answered here because three call sites ask it — the preview's
// per-frame cache Update (app_panels.cpp), the off-screen export's own refresh (file_io.cpp) and
// the label block — and each of them writing its own six-way disjunction is three chances for one
// to be updated and the others not. That is the same drift the array replaced six named fields to
// prevent, one level up.
//
// TWO predicates, not one, because the two questions are genuinely different: whether core has to
// PROJECT anything, and whether any NAME has to be drawn. A marker with only its label switched on
// needs the projection (a name is placed at a point) but draws no ring, so collapsing them would
// make one of the two call sites wrong.
//
// A third, `AnyMarkerShown` (below), was deliberately absent until something asked it: the
// Screenshot export options treat the six rings as one family, and "is any ring on screen" is what
// decides whether that family's line box can be ticked at all. The panel's per-row clipping notice
// still reads that marker's own switch, and [All]/[None] still assign rather than test.
inline bool AnyMarkerLabelShown(const GuiState& s) {
  return std::any_of(s.markers.begin(), s.markers.end(), [](const MarkerAppearance& m) { return m.label; });
}
// Whether ANY marker's ring is switched on — the line half of AnyMarkerLabelShown.
inline bool AnyMarkerShown(const GuiState& s) {
  return std::any_of(s.markers.begin(), s.markers.end(), [](const MarkerAppearance& m) { return m.show; });
}
// Whether core has to project ANY marker for this frame. Either switch counts, exactly like the
// horizon's two: a user drawing only the names still needs the positions the names are placed at.
inline bool AnyMarkerRequested(const GuiState& s) {
  return std::any_of(s.markers.begin(), s.markers.end(), [](const MarkerAppearance& m) { return m.show || m.label; });
}

// ---- Display-side identity / numbering formatters (single owner) ----
//
// These four live here rather than in each renderer because every one of them had ALREADY drifted
// across its call sites before being collected: the layer number was written 1-based in the panel
// header and file_io's overflow locator but 0-based in three places in the Colors window and in the
// link badge's tooltip, and the crystal's display name was spelled one way in the Colors window and
// not spelled at all on the card. A `+ 1` re-typed at each site is what let them disagree; the fix
// is that no site types it.
//
// Placement note for whoever adds the next one: gui_state.hpp is "state structures", and
// FormatCrystalIdentity is not a pure predicate on a struct the way IsProbZero / LayerProducesNoRays
// are — it reads GuiState and returns a display string. Four of them is still within what this file
// carries comfortably. If a fifth and sixth formatting free function want in here, that is the
// signal to split them out into a gui_formatting.{hpp,cpp} instead of letting this file become
// "state + formatting toolbox". This sentence is the search anchor for that moment; do not delete it.

inline const char* CrystalTypeName(CrystalType type) {
  return type == CrystalType::kPrism ? "Prism" : "Pyramid";
}

// The one spelling of "which crystal is this": `#N` (pool id), then the user's name when it has
// one, then the type. Both the entry card's first row and the Colors window's crystal combos /
// class summaries render it, so a user reading `#2 · plate · Prism` in the Colors window can find
// the same string on a card.
//
// `#N` is ALWAYS present and is never replaced by the name, even when there is one: nothing stops
// two crystals from carrying the same name, and two identical entries in a combo are worse than an
// id-only label. N is the pool index (GuiState::crystals), which is the key the color refs actually
// store — it is sparse (the pool is append-only; deleting a card never reclaims its slot) but
// stable, and compacting it to make the numbers prettier would rewrite every ref's key and make the
// number move whenever an unrelated card is deleted.
inline std::string FormatCrystalIdentity(const GuiState& state, int pool_id) {
  std::string out = "#" + std::to_string(pool_id);
  if (!state.crystals.Contains(pool_id)) {
    // The id still leads: a dangling ref's whole diagnostic value is WHICH id dangles.
    return out + " <missing>";
  }
  const CrystalConfig& cr = state.crystals[static_cast<size_t>(pool_id)];
  if (!cr.name.empty()) {
    out += " · " + cr.name;
  }
  out += " · ";
  out += CrystalTypeName(cr.type);
  return out;
}

// Size guard for ConfigSnapshot. If any field changes here, From/ApplyTo below must
// be audited for matching changes. Apple Silicon + libc++ only (std::vector size varies
// across stdlib implementations).
#if defined(__APPLE__) && defined(__aarch64__)
// Size bumped from 160 → 192 by task-gui-custom-spectrum: SunConfig gained a
// std::vector<WlWeight> field (custom_spectrum). From()/ApplyTo() copy `sun`
// wholesale, so this addition is covered without further field-level audit.
// Size bumped from 192 → 216 by task-349.2: added `raypath_color` field
// (std::vector<ColorClassConfig>) so Revert restores color-class edits that
// go through MarkStructHardDirty (Revert-completeness fix, plan §3.4).
// Size then shrank when the Revert baseline narrowed from a full RenderConfig to
// RenderConfigResimFields: it now holds exactly the fields that count as a change.
// The number then held at 184 when `background` moved out of RenderConfigResimFields into its own
// `renderer_background` slot: the projection lost 12 bytes and the snapshot gained 12 back, so an
// unchanged size here is the expected outcome of that move, not evidence it was a no-op. Both
// numbers were read off the compiler rather than hand-computed.
// Size then shrank 184 → 176 when `opacity` left RenderConfigResimFields with the field itself
// (it had no drawing consumer anywhere in the tree). The projection lost only 4 bytes; the
// snapshot lost 8, because the 4 came out of what had been exactly-fitting padding ahead of
// `raypath_color`. Read off the compiler, not hand-computed — the arithmetic does not predict it.
// Size then shrank 176 → 168 when `ray_color` left RenderConfigResimFields with the field itself:
// it lost its only editor (field_editor_registry.cpp no longer registers it), so nothing can ever
// change it again and it stopped being a resim-eligible field to track. Read off the compiler.
// Size then grew 168 -> 176 by the `renderer_paper` slot (v4.27), and the number is worth reading:
// the slot is 12 bytes and the struct grew by 8, so 4 of the 12 came out of padding that was
// already there. Read off the compiler, not hand-computed — the arithmetic does not predict it,
// which is the same lesson the two shrinks above record.
// Size then held at 176 when SimConfig gained `ray_allocation_adaptive` (v4.37): the bool sits in
// the padding that followed `infinite`, so the snapshot did not move. Read off the compiler.
static_assert(sizeof(GuiState::ConfigSnapshot) == 192,
              "GuiState::ConfigSnapshot size changed; audit From()/ApplyTo() implementations below");
#endif

inline GuiState::ConfigSnapshot GuiState::ConfigSnapshot::From(const GuiState& state) {
  // Explicit per-field assignment (symmetric with ApplyTo). Avoids aggregate
  // initialization so that when ConfigSnapshot gains a field, the sizeof guard
  // above fires AND reviewers see the obvious gap between From and ApplyTo.
  ConfigSnapshot s;
  s.crystals = state.crystals;
  s.filters = state.filters;
  s.layers = state.layers;
  s.sun = state.sun;
  s.sim = state.sim;
  s.renderer_resim = RenderConfigResimFields::From(state.renderer);
  std::copy(std::begin(state.renderer.background), std::end(state.renderer.background), s.renderer_background);
  std::copy(std::begin(state.renderer.paper), std::end(state.renderer.paper), s.renderer_paper);
  s.raypath_color = state.raypath_color;
  return s;
}

inline void GuiState::ConfigSnapshot::ApplyTo(GuiState& state) const {
  state.crystals = crystals;
  state.filters = filters;
  state.layers = layers;
  state.sun = sun;
  state.sim = sim;
  renderer_resim.ApplyTo(state.renderer);
  std::copy(std::begin(renderer_background), std::end(renderer_background), state.renderer.background);
  std::copy(std::begin(renderer_paper), std::end(renderer_paper), state.renderer.paper);
  state.raypath_color = raypath_color;
}

inline GuiState::AnalysisSceneIdentity GuiState::AnalysisSceneIdentity::From(const GuiState& state) {
  AnalysisSceneIdentity id;
  id.crystals = state.crystals;
  id.layers = state.layers;
  id.filters = state.filters;
  id.sun = state.sun;
  id.sim = state.sim;
  id.renderer_resim = RenderConfigResimFields::From(state.renderer);
  return id;
}

inline bool GuiState::AnalysisSceneIdentity::Matches(const GuiState& state) const {
  return crystals == state.crystals && CompiledLayers(layers, filters) == CompiledLayers(state.layers, state.filters) &&
         CompiledFiltersEqual(filters, state.filters) && sun == state.sun && sim == state.sim &&
         renderer_resim.Matches(state.renderer);
}

// Convenience helpers (intended for tests + ad-hoc call sites). Production
// code prefers explicit `state.crystals[entry.crystal_id]` because the
// indirection should be visible at the call site.
inline CrystalConfig& CrystalOf(GuiState& s, EntryCard& e) {
  return s.crystals[e.crystal_id];
}
inline const CrystalConfig& CrystalOf(const GuiState& s, const EntryCard& e) {
  return s.crystals[e.crystal_id];
}
inline std::optional<FilterConfig> FilterOf(const GuiState& s, const EntryCard& e) {
  return e.filter_id.has_value() ? std::optional<FilterConfig>{ s.filters[*e.filter_id] } : std::nullopt;
}
// Write a filter back to the pool — reuses the existing pool slot if the
// entry already references one, otherwise appends.
inline void SetFilter(GuiState& s, EntryCard& e, const FilterConfig& f) {
  if (e.filter_id.has_value()) {
    s.filters[*e.filter_id] = f;
  } else {
    e.filter_id = s.filters.NextKey();
    s.filters.push_back(f);
  }
}

// Populate the collection half of a brand-new document: one crystal in the pool, one layer
// holding one entry that references it. Factored out of InitDefaultState() because
// MakeNewDocumentState() (src/gui/user_defaults.hpp) needs the identical seed after applying
// the user's personal defaults — two hand-kept copies of these four lines would be a
// comment-maintained invariant, i.e. one that eventually breaks silently.
//
// Precondition: the collections are empty (both callers either start from a fresh GuiState or
// clear them first). This seeds, it does not reset.
inline void SeedDefaultDocumentContents(GuiState& s) {
  // Seed the crystal pool with the default-constructed CrystalConfig (prism,
  // height=1, uniform random orientation). filter pool starts empty (default
  // entry has no filter).
  s.crystals.emplace_back();

  // One default layer with one entry referencing crystal pool slot 0
  Layer layer;
  EntryCard entry;  // crystal_id = 0, filter_id = nullopt, proportion = 100
  layer.entries.push_back(entry);
  s.layers.push_back(layer);
  s.EnsureEntityIds();
}

inline GuiState InitDefaultState() {
  GuiState s;

  SeedDefaultDocumentContents(s);

  // Default renderer is the default-constructed GuiState::renderer; no ID or index needed.

  return s;
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_STATE_HPP
