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
#include "presenter/render_session_presenter.hpp"
#include "presenter/scene_document.hpp"
#include "util/contrast_headroom.hpp"

namespace lumice::gui {

struct GuiState : SceneDocument, EntryEditorSession, RenderSessionPresenter {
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
  bool spectrum_window_open = false;  // Immediate tool window; session-only.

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

// Frozen identity of the document that produced the current analysis list.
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
