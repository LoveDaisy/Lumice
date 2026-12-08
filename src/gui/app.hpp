#ifndef LUMICE_GUI_APP_HPP
#define LUMICE_GUI_APP_HPP

#include <spdlog/sinks/basic_file_sink.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "gui/analyze_workspace.hpp"
#include "gui/annotation_anchors.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/diagnostics_report.hpp"
#include "gui/file_io.hpp"
#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"
#include "gui/log_sink.hpp"
#include "gui/overlay_labels.hpp"
#include "gui/preview_coordinates.hpp"
#include "gui/preview_renderer.hpp"
#include "gui/screenshot_export_options.hpp"
#include "gui/server_poller.hpp"
#include "gui/thumbnail_cache.hpp"
#include "include/lumice_base.h"
#include "include/lumice_engine.h"

struct GLFWwindow;

namespace lumice::gui {

// Stored preview viewport for deferred rendering (after ImGui::Render)
struct PreviewViewport {
  bool active = false;
  int vp_x = 0;
  int vp_y = 0;
  int vp_w = 0;
  int vp_h = 0;
  PreviewParams params;
  // Point-to-device-pixel ratio of the window the viewport above was measured in. Published here
  // because the deferred render needs it (the FBO is device pixels, the text inside it is points)
  // and because the screenshot export reads it to build its anchors in the same space the screen
  // does — the one place that decides the two are the same.
  float dpi_scale_x = 1.0f;
  float dpi_scale_y = 1.0f;
  // Overlay label anchors for this frame, in LOGICAL POINTS relative to the viewport's top-left.
  // Published, not drawn, by RenderPreviewPanel: the labels are part of the preview image now and
  // are rasterized with it in the deferred pass, not onto an ImGui window's draw list.
  //
  // LEVEL-TRIGGERED, exactly like `active` above and for the same reason: RenderPreviewPanel runs
  // unconditionally every frame and republishes both, so a stale set can never outlive the frame
  // that made it. Written only where `active` is set true, cleared where `active` is set false.
  std::vector<CurveLabelSet> curve_labels;
};

// The Analyze workspace's scene panorama: a second VIEW of the same committed texture the Render
// preview shows — the texture is always dual equal-area full-sky (gui-state-governance.md §9.1),
// so the panorama is that data through the existing reprojection family with the view fixed at
// Fisheye Equal Area / 180° and the hemisphere switch as the `visible` uniform. No second
// projection implementation: the deferred pass renders it through the very
// RenderPreviewFrameAndBlit the preview uses, into the region RenderAnalyzeWorkspace publishes
// here each frame. `params` is refreshed per frame from the same supply the preview's comes from
// (mono exposure, tone, source format) with only `view_proj` overridden; `bg` stays disabled —
// the photo-compare overlay is a Render-workspace affordance.
//
// LEVEL-TRIGGERED like PreviewViewport: the frame that draws the workspace publishes the
// panorama's rect (or nothing, when there is no texture to show), the frame that does not
// publishes neither — RenderAnalyzeWorkspace clears `active` at entry.
struct PanoramaViewport {
  bool active = false;
  int vp_x = 0;
  int vp_y = 0;
  int vp_w = 0;
  int vp_h = 0;
  PreviewParams params;
  float dpi_scale_x = 1.0f;
  float dpi_scale_y = 1.0f;
  // Overlay label anchors for this frame, in LOGICAL POINTS relative to the viewport's top-left —
  // the same field PreviewViewport carries, with the same contract. Added when the panorama's
  // picture assembly became the shared one: the labels are rasterized into the panorama's blit by
  // the deferred pass exactly as they are into the preview's. Cleared by RenderWorkspacePanels
  // alongside `active` — a stale set must not outlive the frame that made it.
  std::vector<CurveLabelSet> curve_labels;
  // This face's own annotation-anchor cache — one per publication, because the two faces
  // assemble with different lenses and canvases and a consumer must read the anchors of ITS
  // view, not of whichever face assembled last (the screenshot export renders the preview's
  // picture through PreviewAnnotationAnchors; the panorama's cache lives here and moves with
  // its own frame).
  AnnotationAnchors anchors;
};

// The canvas facts the shared picture assembly needs about the region it is assembling for —
// the quantities that are the HOST's to know (the preview panel's rectangle vs. the Analyze
// main view's) rather than derivable from GuiState. Two coordinate spaces on purpose, named
// apart: the LABELS live in logical points (the draw list's space; the DPI enters later, as
// the backend's FramebufferScale), while the ANCHOR cache and the marker positions are keyed
// and sized in device pixels (the GL viewport's). The assembly takes both so neither host
// re-derives the other's.
struct PreviewPictureTarget {
  float canvas_w_pt = 0.0f;
  float canvas_h_pt = 0.0f;
  int vp_w_px = 0;
  int vp_h_px = 0;
};

// Sky-Color eyedropper mode: while active, the preview shows the background photo alone and a
// click on it samples that photo's pixel into renderer.background.
//
// Deliberately NOT a GuiState field: the mode is display-time only, and the document must come
// out of it byte-identical to how it went in (the one write is the sampled colour, on confirm,
// through the same field the Sky Color swatch writes). Deliberately not a PreviewViewport field
// either, though that is the closest existing carrier: every member of that struct is republished
// unconditionally by RenderPreviewPanel each frame (level-triggered, see its comment), whereas
// this flag is edge-triggered by a user action and has to survive the frames in between.
struct BgColorPickState {
  bool active = false;
  // Set when a pick confirms, cleared when the left button comes back up. The confirm fires on the
  // mouse-DOWN frame — that is what makes the swatch under the cursor and the colour taken the same
  // thing — so without this latch the remainder of that same press, the few pixels of travel before
  // the user lets go, would reach the camera-orbit branch as an ordinary drag and swing the view.
  bool swallow_drag_until_release = false;
};

enum class PendingAction { kNone, kNew, kOpen, kQuit };

// task-cleanup-hardening AC4 (Save-偏离-E owner ruling = 提示需 Run):
// When the user invokes Save while sim_state == kModified (config edited since
// the last committed run), the on-screen preview is not a render of the
// current config. Rather than silently serialize "stale render + fresh config
// + dirty=false" and quietly clear Modified (the pre-353.5 behavior — the
// bug), we now front a prompt: "Config has been modified since the last run.
// Run first (to render the current config), Save anyway (freeze the last
// run's preview into the .lmc), or Cancel?" The kind identifies which
// deferred save path resumes after the user picks Save anyway.
enum class PendingSaveKind { kNone, kSave, kSaveAs };

// Global state — accessible for test engine
extern GuiState g_state;
extern PreviewRenderer g_preview;
extern CrystalRenderer g_crystal_renderer;
extern ThumbnailCache g_thumbnail_cache;
extern LUMICE_Server* g_server;
extern ServerPoller g_server_poller;
extern PreviewViewport g_preview_vp;
extern PanoramaViewport g_panorama_vp;

extern BgColorPickState g_bg_pick;

// Cancels the preview's in-flight roll press, if one is running. Called by ResetFrontendState
// (every New / Open / Revert routes through it): a right-drag roll belongs to the document and
// lens it was admitted under, and a document change ends it for the rest of that press — the
// button coming back up, or a fresh press, starts clean. Lives beside the gesture in
// app_panels.cpp because the gesture's state does.
void ResetPreviewRollDrag();

// "There is a background photo on screen to act on" — a photo is loaded AND it is being shown AND
// the mode is one that composites it (Screen; Print keeps the photograph out of the frame,
// doc/rendering/print-mode-subtractive-ink.md §7 instance 1). The single owner of that judgement, asked by
// three features: the frame itself (`PreviewParams::bg.enabled` is this predicate, not a second
// copy of it), the eyedropper (button disabled state, the preview panel's pick branch, the
// mid-mode bail-out) and the photo's own drag/wheel gestures. Sharing is deliberate — all ask the
// same question — but note what that makes this function: NOT "the eyedropper is available", which
// is why it is not named that.
//
// The Print term was added here, and not at the eyedropper's call sites only, on a decided answer
// to the question this comment used to leave open: yes, it also stops the user dragging and
// scaling the photo. Under Print the photo is not in the frame at all, so a drag would pan an
// image nobody can see and a pick would sample one the preview is not showing — the very thing
// the "photo alone while picking" override exists to rule out. Making the frame read the same
// predicate is what keeps that true by construction: whatever takes the photo off screen also
// takes the gestures and the pick with it, through the existing mid-mode bail-out. One thing is
// settled either way: the paper colour is emphatically NOT a second thing this picker may sample,
// because the whole reason sampling works is that `background` and the photo meet in the same lerp.
bool BgPhotoOnScreen(const GuiState& state);
// The construction-time properties the live g_server was actually built with (see app.cpp):
// whether it is a GPU backend (Metal/CUDA) vs CPU, and how many CPU workers it holds. Together
// they are what MaybeReconstructServerForConstructionProperties compares against to decide whether
// the live server still matches what the document asks for.
extern bool g_server_is_gpu;
extern int g_server_worker_count;

// The user's UI scale multiplier (app.ui_scale_multiplier in user_defaults.json; one of
// kAllowedUiScaleMultipliers) and the flag that asks the frame loop to rebuild the visual language
// for it. NOT a GuiState field: the scale describes this machine and the person at it, not the
// document, so it never enters an .lmc and is not in gui_state_tiers.hpp. The multiplier is one of
// the two INPUTS main.cpp combines (the other is the monitor's content scale, which main.cpp
// holds); the scale in force is theme.cpp's CurrentUiScale, and nothing else caches it.
//
// g_ui_scale_dirty is the one channel to the rebuild — the monitor callback and the Settings
// control both set it, and ui_scale.cpp's shared RebuildForUiScale clears it — so a scale change
// from either source takes exactly the same path in the product and gui_test.
extern float g_ui_scale_multiplier;
extern bool g_ui_scale_dirty;

// Change the multiplier for THIS session, now: sets g_ui_scale_multiplier and flags the rebuild,
// so the next frame is drawn at the new scale. It deliberately does not touch the defaults file —
// the Settings panel writes that through its own working copy, saved by "Save as my defaults" like
// every other preference — and the two are allowed to differ (a multiplier tried and not saved
// outlives the panel's discard; the panel's "(this window: N%)" note is where that shows).
// "Whoever changes the scale triggers the rebuild" therefore has exactly one implementation.
void SetUiScaleMultiplierImmediate(float multiplier);

// Put both trackers back to what LUMICE_CreateServer() constructs (CPU, the automatic worker count).
// MUST be called by any code that creates g_server DIRECTLY rather than through
// ConstructServerForState — e.g. the test harnesses — or the next DoRun
// compares the document against a server that no longer exists and either rebuilds one it did not
// need to or, worse, keeps one that does not match.
//
// It exists as a function rather than as two assignments at each such site so that the set of
// construction-time properties is stated in exactly one place: adding a third one is then a change
// to this body, and every direct-creation site inherits it without having to be found again.
void ResetServerConstructionTrackers();

// The GPU backend this host would run: Metal on Apple, CUDA on NVIDIA, else CPU (probed through
// the C API, cached on the core side, so it is cheap to ask repeatedly).
int ResolveGpuBackend();

// The server configuration a document asks for: its two construction-time properties, mapped to
// what LUMICE_CreateServerEx takes. A pure function of the state so the mapping can be asserted
// without a server, and the ONE place it is written — startup and the reconstruction on a
// property change both build from it, which is what makes "the server the calibration warmed up
// is the server the first Run uses" true by construction rather than by two call sites agreeing.
LUMICE_ServerConfig ServerConfigForState(const GuiState& state);

// Construct g_server for `state` and record what it was built with (the two trackers above). The
// caller owns whatever server was live before (destroy it first), the per-server log level (not
// re-applied here), and the display-generation reset a backend swap needs.
void ConstructServerForState(const GuiState& state);

// Rebuild g_server when the document's construction-time properties no longer match the two
// trackers; returns true iff it did (the caller must then treat the server as consumer-less:
// full rebuild + fresh poller Start). DoRun is the production caller; declared so the join it
// performs before destroying the old server can be exercised against a run still in flight.
bool MaybeReconstructServerForConstructionProperties();
// Does the live g_server still have the construction-time properties `state` asks for? The
// comparison MaybeReconstructServerForConstructionProperties acts on, exposed for Continue's gate:
// a server a Run would rebuild holds an accumulation the document no longer describes.
bool ServerMatchesConstructionProperties(const GuiState& state);

// Async Stop completion latch (blueprint §5/§8, 1.6). Set true synchronously by DoStop when it
// offloads the blocking `poller.Stop() + LUMICE_StopServer` sequence onto a background std::async
// thread; cleared by that thread when the backend has drained. Read (never written) by
// SyncFromPoller to advance run_intent kStopping→kStopped. JoinPendingStop() blocks until the
// background thread has returned and MUST run before any path that destroys/reconstructs the
// server or poller (use-after-free guard, R1).
extern std::atomic<bool> g_stop_inflight;
void JoinPendingStop();

// Block until the startup calibration run (CalibrateQualityThreshold) has finished on its
// background thread, releasing the future; idempotent / cheap when none is pending. MUST run
// before every path that destroys or reconstructs g_server (R1, as JoinPendingStop) AND before
// every path that starts or wakes g_server_poller on it — the calibration is a real run on the
// server that stays off the screen only because the poller is never woken while it is in flight.
// Where the second class of caller lives, and why, is spelled out at the definition.
void JoinPendingCalibration();
// True only while the background calibration task is still actually running (not merely
// "launched and not yet joined" — see definition). Non-blocking; display-time refresh paths use
// this to skip a wake instead of joining, so they never block the render thread on the
// calibration's up-to-2s worst case.
bool CalibrationPending();

// Aspect ratio state
// Settle resize provenance after a full GLFW event poll, before scale rebuilding or NewFrame.
void FinishWindowEventPoll();
void NotifyWindowContentScaleChanged();
unsigned int WindowContentScaleRevision();
void ResetWindowResizeEvents();
// Scope a programmatic operation whose callbacks may arrive during the next event poll.
void BeginProgrammaticWindowResize(bool resize_expected);
void EndProgrammaticWindowResize();

// Unsaved changes popup state
extern bool g_show_unsaved_popup;
extern PendingAction g_pending_action;

// task-cleanup-hardening AC4: Save-modified prompt state. Set by DoSave /
// DoSaveAs when sim_state == kModified; consumed by RenderSaveModifiedPopup.
// PerformSave / PerformSaveAs bypass the check directly — the only caller
// besides RenderSaveModifiedPopup's own "Save anyway" branch is DoSave /
// DoSaveAs themselves (non-kModified fallthrough). RenderUnsavedPopup's
// "Save" button routes through DoSave() (code-review-01 M1), so it defers to
// this popup rather than bypassing the check.
extern bool g_show_save_modified_popup;
extern PendingSaveKind g_pending_save_kind;

// Export-config-JSON overwrite prompt state. Set by RequestConfigJsonExport when the target
// already exists; consumed by RenderExportOverwriteConfirmPopup, which resolves it through
// ConfirmPendingConfigJsonExport / CancelPendingConfigJsonExport. The JSON is built BEFORE the
// prompt (it is what the user asked to export) and held here until they answer, so the document
// they confirm is the one that gets written even if the state changes underneath.
extern bool g_show_export_overwrite_confirm_popup;
extern std::filesystem::path g_pending_export_json_path;
extern std::string g_pending_export_json_content;

// Queue a user-visible notice surfaced by RenderLoadNoticePopup; consecutive calls within one
// load concatenate. Empty messages do nothing. Each message must carry its own impact and remedy.
void AppendLoadNotice(const std::string& msg);

// Decoded texture capability, not file version. Pure: no GL or queue mutation. Called only by
// file loading, never for the renderer's internal 1x1 blank texture.
std::string TextureLoadNotice(const LmcTexture& texture);

// Report whatever degraded while the personal-defaults override file was last read, through the
// same one-shot warning popup an import degradation uses. Call it immediately after a
// MakeNewDocumentState() whose result the user is actually shown.
//
// Why it is a call rather than something MakeNewDocumentState does itself: user_defaults.cpp sits
// below the app layer and must not reach up to a popup. The counters exist there; the decision to
// put them in front of a user is the app's.
void SurfaceUserDefaultsDowngrades();

// Test-only: read the pending warning text without opening the modal.
std::string PeekLoadNotice();

// Test-only: clear any queued warning (live path auto-consumes via the popup).
void ClearLoadNotice();

// Log sinks for GUI log panel
extern std::shared_ptr<ImGuiLogSink> g_imgui_log_sink;
extern std::shared_ptr<spdlog::sinks::basic_file_sink_mt> g_file_log_sink;
extern std::string g_log_file_path;

// GLFW callbacks
void GlfwErrorCallback(int error, const char* description);
void WindowSizeCallback(GLFWwindow* window, int width, int height);

// Aspect ratio helpers. GetAspectRatio itself lives in gui_state.hpp, next to the AspectPreset
// enum: it is a pure function of the preset and file_io.cpp's export path needs it too.
void ApplyAspectRatio(GLFWwindow* window, AspectPreset preset, bool portrait, float override_ratio = 0.0f);

// Apply the scaled content floor, current-monitor workarea and actual window frame from the same
// geometry snapshot used by ApplyAspectRatio. Programmatic correction preserves an active preset;
// the caller may re-apply that preset afterwards to restore its exact ratio at the new scale.
void ApplyWindowGeometryForScale(GLFWwindow* window, float layout_scale);

// The Render preview publication's annotation-anchor cache (app_panels.cpp computes into it
// once per preview frame, through its own AssemblePreviewPictureParams call), and the label
// sets built from what it holds for that frame. Exposed so the screenshot export renders the
// SAME anchors the preview is showing rather than recomputing them at its own moment — an
// export is a picture of what is on screen. Each publication owns its cache: the Analyze main
// view's lives on PanoramaViewport and never mixes with this one, so a screenshot stays bound
// to the preview's view even after Analyze frames have assembled with another lens.
AnnotationAnchors& PreviewAnnotationAnchors();
AnnotationViewInput AnnotationViewInputFor(const GuiState& state, const RenderConfig& rc);
// The same input with every curve family whose LABEL switch is off left out. What the shader draws
// is AnnotationViewInputFor's business; what core is asked to walk is only what will be read —
// the label anchors of the labelled families and the marker points — and the walk is what costs
// (a curve is ~360 forward projections, and the narrowest field of view expands the grid to a
// thousand curves). Same view, same sun, same marker list; only the three angle lists and the
// horizon flag are narrowed, so the anchors that are computed sit on the curves the shader draws.
AnnotationViewInput AnnotationAnchorRequestFor(const GuiState& state, const RenderConfig& rc);
// `vp_w`/`vp_h` are the target draw list's size; the anchors are scaled from the cache's own canvas
// into it, so a caller rendering at a size the cache was not built for still gets them in the right
// place (see the function's own note on the HiDPI case).
CurveLabelSet BuildSunCirclesLabelSet(const AnnotationAnchors& cache, const GuiState& state, float vp_w, float vp_h);
// The view circles' (about the optical axis): the sun circles' twin, reading the view-distance half
// of the same result and carrying this family's own colour, alpha and collision group.
CurveLabelSet BuildViewDistLabelSet(const AnnotationAnchors& cache, const GuiState& state, float vp_w, float vp_h);
// The coordinate grid's twin of the above: same anchors-to-draw-list conversion, reading the grid
// half of the same cache result and carrying the grid's own colour, alpha and collision group.
CurveLabelSet BuildGridLabelSet(const AnnotationAnchors& cache, const GuiState& state, float vp_w, float vp_h);
// The horizon's. Same conversion again, reading the horizon half of the same result. It joins the
// GRID's collision group (the horizon is the parallel at altitude 0) while carrying its own colour
// and alpha, which is why it is a third set rather than a third family folded into the grid's.
CurveLabelSet BuildHorizonLabelSet(const AnnotationAnchors& cache, const GuiState& state, float vp_w, float vp_h);
// The reference-point markers' names. A VECTOR of sets, unlike the three above, and that is the
// whole reason it is a separate function rather than a fourth Build*LabelSet: a set carries ONE
// colour, and these six points are told apart by colour. One set per marker whose label switch is
// on and whose point this view actually images; empty when none is.
std::vector<CurveLabelSet> BuildMarkerLabelSets(const AnnotationAnchors& cache, const GuiState& state, float vp_w,
                                                float vp_h);

// Pick the coordinate grid step (in degrees) for a given FOV. Single source of truth for every
// consumer that needs to know how dense the grid is: the annotation request the preview and the
// export both build from it (via the two expansions below), the exported config's grid arrays, and
// Caller guarantees fov > 0; the function does not validate.
float ComputeGridStep(float fov);

// Expand a grid step into the explicit angle list the coordinate grid draws — the parallels
// (constant elevation) and the meridians (constant azimuth), one function each.
//
// SINGLE SOURCE, and that is the whole point of them existing as functions. Three consumers need
// the same list: the live preview's annotation request, the off-screen export's, and the exported
// config's grid.elevation / grid.longitude arrays. If any two of them re-derived the range, the
// GUI would show one set of lines and the CLI would render another — precisely the divergence the
// annotation layer exists to close, and one no parity test would attribute to this decision.
//
// The ranges are the ones the GUI has always drawn: parallels over ±80° EXCLUDING 0° (the horizon
// owns that curve and is coloured separately), meridians over the half-open (-180°, 180°] so the
// anti-meridian appears once rather than twice.
// Caller guarantees step > 0; neither function validates.
std::vector<float> ComputeGridElevationAngles(float step);
std::vector<float> ComputeGridLongitudeAngles(float step);

// Business operations
//
// DoSave / DoSaveAs — the user-invoked save entry points (menu / keyboard
// shortcut). Gate on sim_state == kModified: if the last committed run does
// not reflect the current config, queue g_show_save_modified_popup and
// return; RenderSaveModifiedPopup resumes the actual serialization if the
// user picks Save anyway. When sim_state != kModified, fall through to
// PerformSave / PerformSaveAs directly (no popup).
//
// PerformSave / PerformSaveAs — internal, do the actual RefreshCpuTextureForSave
// + SaveLmcFile + dirty=false sequence. Exposed here (not just a .cpp static)
// because RenderSaveModifiedPopup's "Save anyway" branch calls them directly
// after the user has explicitly acknowledged the kModified warning.
// RenderUnsavedPopup's "Save" button does NOT call these directly — it routes
// through DoSave()/DoSaveAs() (code-review-01 M1) so the kModified gate still
// applies; when that defers to RenderSaveModifiedPopup, the pending
// New/Open/Quit action is threaded through g_pending_action and only resumes
// once "Save anyway" actually performs the save (see app_panels.cpp).
void DoSave();
void DoSaveAs();
void PerformSave();
void PerformSaveAs();
// Save > Screenshot...: opens the export options popup, prefilled from the panel. The file dialog
// and the render happen in PerformScreenshotExport, once the user confirms.
void DoExportPreviewPng();
// The file dialog, render and write for one Screenshot export, narrowed to `sel`.
void PerformScreenshotExport(const ScreenshotExportSelection& sel);
// The render half of PerformScreenshotExport, with no dialog and no file: the live viewport's
// device-pixel size, the preview's params and this frame's anchors, narrowed to `sel`. Separate so
// a test can read back exactly the pixels the command would write. Needs the GL context.
struct ScreenshotRender {
  std::vector<unsigned char> rgba;  // empty on failure
  int w = 0;
  int h = 0;
  bool has_labels = false;
};
ScreenshotRender RenderScreenshot(const ScreenshotExportSelection& sel);
// What the screenshot selection needs to know about the frame on screen that GuiState does not
// hold (background photo loaded, composite payload uploaded) — read off this module's globals.
ScreenshotFrameFacts CurrentScreenshotFrameFacts();
void DoExportDualFisheyeEqualAreaPng();
void DoExportEquirectangularPng();
// The no-dialog bodies of the two all-sky panorama exports (dialog → these, gui tests drive
// these directly since a native save dialog cannot be driven from a test). Return whether the
// file was written; every failure inside is logged and explicit (no file, never a truncated or
// pseudo-full-resolution delivery). Needs the GL context.
bool ExportDualFisheyeEqualAreaPng(const std::filesystem::path& path);
bool ExportEquirectangularPng(const std::filesystem::path& path);
void DoExportConfigJson();

// The half of DoExportConfigJson that is not the file dialog: write `json_str` to `path`, OR — when
// something is already at `path` (TextExportNeedsOverwriteConfirm) — hold both in the pending
// slots above and raise the confirmation prompt instead. Exporting is the one way the GUI can write
// over a document it did not author, and what it writes is only what the GUI can express, so that
// write is an explicit act rather than a side effect of picking a filename.
//
// Split out from the dialog wrapper so the decision is testable without NFD (the same shape as
// BuildExportJsonOrWarn). Does nothing on an empty path.
void RequestConfigJsonExport(const std::filesystem::path& path, const std::string& json_str);

// Resolve a pending export. Confirm writes the held JSON to the held path; Cancel drops both. Both
// clear the pending slots, and both are no-ops when nothing is pending.
void ConfirmPendingConfigJsonExport();
void CancelPendingConfigJsonExport();

// ---------------- The diagnostics report's export flow ----------------
//
// The "Export Diagnostics..." flow (Save menu). Same dialog → frozen content →
// overwrite-confirm shape as the config JSON export above; the additions are
// the per-export raw-log opt-in (its checkbox state lives in the popup, never
// persisted) and the diagnostics report assembly itself
// (BuildDiagnosticsReportJson — diagnostics_report.* holds the recorder and
// the JSON).

// The options popup (Save > Export Diagnostics...): raw-log checkbox +
// privacy note. Opened by the menu item; rendered beside the other export
// popups in app_panels.cpp. Not persisted — every export asks again.
extern bool g_show_diagnostics_export_popup;
extern bool g_diagnostics_include_logs;

// Diagnostics overwrite prompt state — same contract as the config JSON twins
// above: JSON frozen before the prompt, held until the answer, written
// verbatim whatever the user does to the document in between.
extern bool g_show_diagnostics_overwrite_confirm_popup;
extern std::filesystem::path g_pending_diagnostics_path;
extern std::string g_pending_diagnostics_json;
// The saved-report notice (success only — a write failure has its own modal,
// cancel raises nothing) and the one-shot save-dialog seam beside it: when
// the seam holds a path, the next export uses it as the dialog's answer
// instead of opening the native dialog, which would block a test harness.
// Production never sets the seam; every export consumes it once.
extern bool g_show_diagnostics_result_popup;
extern std::string g_diagnostics_result_path;
extern std::filesystem::path g_diagnostics_dialog_seam_path;

// Assembles the full report JSON from the live app state, the recorder's
// history and the export-time environment. `include_logs` decides whether the
// raw log ring is snapshotted in (the opt-in is explicit and per-export).
// Pure reads — no dirty/epoch/texture side effects.
std::string BuildDiagnosticsReportJson(bool include_logs);

// The export entry the popup's "Export..." button reaches: dialog, freeze,
// request. `include_logs` travels from the popup's checkbox.
void DoExportDiagnosticsReport(bool include_logs);

// The half of DoExportDiagnosticsReport that is not the file dialog: write the
// frozen report to `path`, or — when the target already exists — hold both and
// raise the confirm prompt instead. Test seam for the whole write chain
// (NFD cannot be driven from a test). Empty path does nothing.
void RequestDiagnosticsExport(std::filesystem::path path, std::string json_str);

// The caller's half of one upload event's diagnostics bracket (the closing
// call; the matching Begin is diagnostics::Diagnostics().BeginUpload). Every
// production upload action site closes its event through this — the action's
// structured UploadResult is the fact source, and the display facts are what
// the caller committed under the 814 policy. Exported for the witnesses that
// drive a real upload OUTSIDE the production sites (gui_test): a test
// bracketing an upload by hand must close it through the same translation
// production uses, never a private copy of it.
void CompleteUploadDiagnostics(const UploadResult& result, diagnostics::UploadPath path, bool display_advanced,
                               bool display_revoked);

// Resolve a pending diagnostics export; same contract as the config JSON twins.
void ConfirmPendingDiagnosticsExport();
void CancelPendingDiagnosticsExport();
void DoOpen();
void DoOpen(const std::filesystem::path& path);
void DoNew();
// Restore the background image named by `state.bg_path`, degrading gracefully when it cannot
// be loaded (path deleted, moved, or on a machine that never had it): background off, a
// kMatchBg aspect preset falls back to kFree, one warning logged — never a hard failure, since
// this runs on the startup path. No-op when bg_path is empty.
//
// Called after ResetFrontendState (which clears the background) by every path that can land a
// non-empty bg_path in the state: `.lmc` open, `.json` import, and New — the last of these
// only became reachable once bg_path could arrive from the user's personal defaults.
void LoadBackgroundWithDegrade(GuiState& state);
// Startup: build the default document's calibration scene on the calling thread and hand it to
// RunCalibrationInBackground. Also the startup warm-up of the server's backend — see the
// definition for both roles and why the scene build stays on the caller's thread.
void CalibrateQualityThreshold();
// Commit `scene` to g_server on a background thread, wait for it to finish (2 s cap), set the
// poller's quality-gate threshold from its throughput, and leave the server IDLE. The scene is
// the caller's to choose so a test can hand it a run that outlasts the assertion it makes;
// production has exactly one caller, CalibrateQualityThreshold. Joins any previous run first.
void RunCalibrationInBackground(ScenePtr scene);
// task-metal-gui-commit-backpressure: DoRun returns `true` when this call reached
// a terminal outcome that needs NO retry next tick — EITHER it issued a
// LUMICE_CommitScene, OR it hit an unrecoverable pre-commit validation
// failure (scene overflow) where retrying would not help. (So `true` is NOT
// strictly "CommitScene was called" — the overflow branch returns true
// without reaching it.) It returns `false` ONLY when the backpressure gate
// deferred this attempt because the current Run has not yet produced its first
// consumed batch (avoids the commit-outpaces-batch starvation that made Metal
// slider drag show 0 rays); the caller should keep g_state.dirty set so the next
// tick retries with the latest values.
// Callers that mirror main.cpp's 70ms throttle (dirty-clear / restart accounting)
// MUST gate those side effects on the returned bool — see main.cpp,
// test/gui/test_gui_main.cpp, test/gui/responsiveness/test_gui_perf.cpp.
//
// That gate applies to `user_initiated == false` ONLY, so `false` can never be
// returned to a user-initiated caller: an explicit Run always reaches either a
// commit or a pre-commit validation failure, and both of those are `true`. The
// gate defends against a machine cadence (a continuous 70ms re-submit while a
// slider is dragged), which a click does not have; and gating a click has a cost
// of its own — the commit is dropped silently, so a user who dismissed the
// overflow modal and deliberately pressed Run again would get nothing back at
// all. The mechanism is spelled out at the gate itself in app.cpp.
//
// The obligation that moves onto the caller: because nothing inside this function
// throttles a user-initiated call any more, a NEW user-initiated call site must
// itself ensure it cannot fire back-to-back into a Run that is still RUNNING with
// no batch consumed. Both call sites today do that the same way and it is the
// pattern to follow — the top-bar Run button and the Save-Modified popup's "Run
// first" are drawn only while no Run is in flight (see IsSimulating / IsStopping
// in sim_state_rules.hpp), so neither is clickable during that window. A caller
// that cannot make that guarantee (a key repeat, a scripted or batch entry point)
// needs its own throttle before it calls here; this function will not supply one.
//
// task-gui-feedback-affordances Step 2 (AC3) — `user_initiated` distinguishes
// user-clicked Run (top-bar Run button, "Run first" in the Save-Modified
// popup) from the main-loop 70ms auto-commit path. When true, DoRun calls
// ClearGuiWarning() BEFORE any conditional SetGuiWarning so a persistent
// overflow condition re-opens the warning modal on every explicit Run;
// when false, SetGuiWarning's identity-dedup is preserved so a slider drag
// producing a stuck-overflow commit each 70ms tick does not reopen the modal
// (which would freeze the UI). No default value — every call site must make
// this choice explicit so a future new caller cannot silently inherit the
// wrong dedup semantics.
bool DoRun(bool user_initiated);
void DoStop();
// Continue the render on screen: LUMICE_ContinueRender with the panel's ray budget as the
// increment (the whole of sim.ray_num_millions again, or unbounded under sim.infinite). The
// caller gates on CanContinue (sim_state_rules.hpp); `DocumentContinuable` is that gate's
// document half. On success the run reads like any other to the display — new epoch, kRunning
// intent, poller woken — except that the picture and the stats readouts are kept, since the
// continuation only adds to them. Returns whether the server accepted.
bool DoContinue();
// Continue's document condition: the panels still describe what the server accumulated, ray
// budget aside (MatchesCommitExceptRayBudget), on the server a Run would use.
bool DocumentContinuable(const GuiState& state);
// The scene a run submits, built from `state` under SceneIntent::kSimCommit — the ONE emitter
// DoRun and DoAnalyze both go through, so an analysis reports on byte-for-byte the document a
// Run would render. Returns null when the document exceeds the ABI bounds; the warning modal
// and the log line are raised here (with DoRun's `user_initiated` reopen rule), and the caller
// submits nothing. Exposed so the composition layer can pin that the two callers share it.
ScenePtr BuildCommitSceneOrWarn(const GuiState& state, bool user_initiated);
// Start an MC discovery run on the document (doc/gui/analyze-interaction-contract.md),
// with the ROI GuiState::analysis describes: the scene BuildCommitSceneOrWarn builds — the same
// one DoRun would commit — is handed to LUMICE_StartRaypathAnalysis, so no Run has to precede
// it and an edited document analyses as edited. Same poller, same lifecycle as a render run;
// what it writes is the analysis INTENT (analysis.started) and an empty result view — the
// render's intent, committed_epoch and last_committed_state are untouched, so sim_state and the
// picture on screen stay what they were (ReconcileSimState keys on the GUI's own epoch, which
// only DoRun advances; the server's epoch moving under the analysis does not reach it). Returns
// whether the server accepted the request. The v2 discovery controls gate backend busy state
// and Point-cone validity, not the presence of a rendered image; a server refusal is logged.
bool DoAnalyze();
void DoRevert();
// The Display panel's Load Bg flow, and the defaults panel's bg_path cell (deferred). Returns
// true exactly when the document actually changed: a picked image was loaded and the bg_* /
// aspect side effects landed. Cancel (no path chosen) and a failed load return false and leave
// the document untouched — callers that claim the edit into an adoption set gate on this, not on
// "a dialog happened".
bool DoLoadBackground(GLFWwindow* window);
void DoClearBackground();
void SyncFromPoller();
void CheckUnsavedAndDo(PendingAction action);

// Single frontend-reset owner (task-command-reset-owner, backlog #5; doc §4 "文档重置 owner",
// doc §5 I-reset-complete). Each command (`DoNew` / `DoOpen(.lmc±baked/.json)` / `DoRevert`)
// declares its intent via `FrontendResetReason` and delegates ALL preview / poller-staged /
// trackball / mesh-hash / effects-baseline resets to this owner instead of hand-picking a
// subset — cures the "each command resets a different subset, forgetting an adjacent layer"
// class of bug that led to task-349.1 → 350 → 351's three-round fix cycle.
//
// Subset per reason (逐条对照 as-built 精确复刻，see plan §3):
//   kNewDocument  : ClearTexture + ClearBackground + InvalidateStagedTexture +
//                   crystal_mesh_hash=0 + trackball reset + OnLayerStructureChanged
//   kOpenBaked    : Upload{Radiance,}Texture(baked) + ClearBackground + InvalidateStagedTexture +
//                   trackball reset + OnLayerStructureChanged
//   kOpenLmcBlank : ClearTexture + ClearBackground + InvalidateStagedTexture +
//                   trackball reset + OnLayerStructureChanged
//   kOpenJson     : ClearTexture + ClearBackground + InvalidateStagedTexture +
//                   trackball reset + OnLayerStructureChanged
//   kRevert       : InvalidateEffectsBaselines + OnLayerStructureChanged
//                   (no texture / staged / trackball / mesh-hash touch — Revert is
//                    config restore, not document switch)
//
// The `baked` texture payload MUST be non-null iff `reason == kOpenBaked` (owner asserts
// this invariant; passing an inconsistent pair is a caller bug). `bg_path` restore stays in
// `DoOpen(.lmc)` handler (it is per-file DATA recovery, not a document-switch reset).
enum class FrontendResetReason {
  kNewDocument,
  kOpenBaked,
  kOpenLmcBlank,
  kOpenJson,
  kRevert,
};

// `baked` is the decoded texture section for `kOpenBaked` (LoadLmcFile's output, owned by the
// caller). It must remain valid for the duration of the `ResetFrontendState` call and no longer:
// the owner uploads it and — for the kXyz half representation — takes the buffer itself by move
// (the one-complete-source rule: a v6 document's inflated half bits BECOME the CPU mirror
// instead of being copied beside the caller's copy, so the open never holds two full frames at
// once; a v5 float section is still copied, the legacy shape). Nothing retains a pointer into
// it, and the caller's vector is left empty for the moved representation. Its `mode` selects
// the PreviewRenderer upload entry point — see LmcTexture (file_io.hpp).
void ResetFrontendState(GuiState& state, FrontendResetReason reason, LmcTexture* baked = nullptr);

// Single-owner sim_state reconcile (I2, blueprint §4/§5). Pure function of the last user intent,
// the epoch the GUI committed, the last backend observation (may be null before the first poll),
// and whether the config is dirty. No globals / GL / server access — declared here (not in a .cpp
// anonymous namespace) so the §1.3 truth table can be unit-tested directly. Called once per frame
// by SyncFromPoller as the ONLY sim_state writer.
GuiState::SimState ReconcileSimState(RunIntent intent, uint64_t committed_epoch, const PreviewSnapshot* snap,
                                     bool dirty);

// Display upload gate (blueprint §7 / I1/I6). Pure predicate deciding whether a poller snapshot's
// payload should be uploaded to GL this frame: it must be a fresh (unseen serial) non-empty payload
// whose epoch clears the display_epoch_floor. Declared here so the anti-flicker mechanism (§3.3) is
// headless-testable without a GL context.
bool ShouldUploadPayload(const PreviewSnapshot& snap, unsigned long long last_uploaded_texture_serial,
                         uint64_t display_epoch_floor);

// Stats-apply gate. Pure predicate mirroring ShouldUploadPayload's texture-side pattern on the
// stats side: it keys on the stats' OWN generation stamp (snap.stats_epoch), not on the bundle
// epoch, because the bundle epoch is re-stamped on every poll while carried-forward stats are not.
// Without that distinction a restart republishes the previous run's ray/crystal/sampling counts
// under the newly committed epoch and the status bar shows them. The rays > 0 lower bound is
// retained unchanged — it is what keeps a zero from overwriting a value already on screen.
//
// The epoch parameter is spelled uint64_t while PreviewSnapshot::stats_epoch it is compared against
// is unsigned long long. That split is the module's existing convention, not an oversight: snapshot
// FIELDS follow epoch/payload_epoch (unsigned long long), while predicate epoch PARAMETERS follow
// ShouldUploadPayload's display_epoch_floor (uint64_t), because the argument sites are GuiState
// members and those are uint64_t. Same underlying type on every supported platform, so nothing
// narrows. Written down here because the convention is implicit enough that reviewing it twice
// produced the wrong answer once.
bool ShouldApplyStats(const PreviewSnapshot& snap, uint64_t committed_epoch);

// Effective per-frame composite/xyz upload decision (task-345.4). Folds server-side composite
// availability (`payload_is_composite`) with the user's display-time preference
// (`show_composite_preview`) into a single boolean the upload branch consumes. Pure predicate,
// no globals/GL — mirrors ShouldUploadPayload's testable-contract convention above so the
// truth-table can be unit-tested headlessly (asserted over its whole domain in
// test/composition-correctness/gui/test_run_lifecycle_chain.cpp; the payload and display-time
// contracts it feeds are in test/unit-correctness/gui/test_composite_preview.cpp).
bool ShouldUseCompositeUpload(bool payload_is_composite, bool show_composite_preview);

// task-345.4 fire-branch gate: single predicate that both the SyncFromPoller upload branch AND
// the regression test consume, so the test proves the exact decision production uses. Returns
// true when the upload branch should fire this frame, which is EITHER the standard serial-dedup
// gate (fresh snapshot, epoch clears the floor) OR a display-mode flip that alone produces no
// new poller snapshot (the OR-branch — see SyncFromPoller comment). Pure predicate, no globals.
// SyncFromPoller cannot be driven end-to-end from a functional-test coroutine (no GL context —
// the g_preview.Upload*Texture() call in the branch is a GL call and SIGILLs on the worker
// thread), so a headless regression pins the decision at THIS seam and leaves the actual GL
// upload to the on-screen visual/ integration tests + owner AC5.
bool ShouldFireCompositeUpload(const PreviewSnapshot& snap, unsigned long long last_uploaded_texture_serial,
                               uint64_t display_epoch_floor, bool show_composite_preview,
                               bool last_uploaded_as_composite);

// 814 upload failure latch: true while a failed upload's pause still applies to the CURRENT
// generation. SyncFromPoller sets upload_latched + upload_latch_epoch = committed_epoch when an
// upload returns !ok, and consults this before the fire gate — so a constrained machine is never
// made to re-attempt a giant allocation at the poll rate (a newly minted serial inside the same
// generation is not a new authorization). A new Run mints committed_epoch+1, which is what
// un-latches with no explicit unlock (the recorded epoch no longer matches); a document switch
// clears the latch outright in ResetFrontendState. Pure predicate, no globals, same testable-
// contract convention as the gates above (truth table in
// test/composition-correctness/gui/test_run_lifecycle_chain.cpp).
bool ShouldBlockUploadForLatch(bool upload_latched, unsigned long long latch_epoch, unsigned long long committed_epoch);

// ---- Preview recovery surface (814 §3.2/§3.3/§3.4) ----
//
// The ladder, its notice and its incident record live in app.cpp (runtime machine-resource state,
// same ownership class as the upload latch); these accessors are the panel's and the diagnostics
// exporter's whole view of it.

// What the preview panel's one-time notice should say right now: 0 = nothing to report (healthy
// or notice dismissed), 1 = degraded (the ladder established a reduced tier — the preview shows a
// smaller but valid picture), 2 = unavailable (the last authorized cycle ran out of candidates;
// an explicit retry or a new run is the way back). Dismissal only silences the notice; it never
// fakes recovery.
int PreviewRecoveryNoticeKind();

// The notice's text for the current kind (empty when kind == 0). Names what happened, what the
// user is looking at, and what the way back is.
const char* PreviewRecoveryNoticeText();

// Dismiss the notice. Deliberately not named "retry": dismissal hides the message only — it
// changes no upload state, triggers no allocation, and a NEW failure re-shows the notice.
void DismissPreviewRecoveryNotice();

// Whether an explicit retry currently has a target: the last cycle ended exhausted AND a
// retained newest-qualifying source exists. This is the Retry button's visibility predicate,
// deliberately independent of the notice text's kind/dismissal state — dismissing the notice
// must never take away the recovery exit, and a degraded-but-working display (kind 1, whose
// source was already promoted) has no retry target to offer.
bool PreviewRecoveryRetryAvailable();

// The explicit recovery entry (plan 814 §3.2: reachable near the unavailable/degraded notice,
// using the retained newest qualifying source — including a backend-completed terminal frame the
// poller self-paused on — without re-running the simulation). Re-authorizes ONE full ladder
// cycle, from candidate 0, against that retained source, on the caller's thread. With no
// retained source there is nothing to retry and this is a no-op (a new Run is the way back then).
// Main thread only (GL calls).
void RetryPreviewUpload();

// The minimal incident record of the last failed upload cycle (814 §3.4): the first failure's
// stage, raw GL error, requested size, the ladder tier being attempted when it happened, and the
// frame's serial. has_incident is false until a failure exists; a later success never erases the
// record. This is what the hardware-diagnostics task reads — no new report UI, no hardware
// enumeration, no dependency on that task landing first.
struct PreviewUploadIncident {
  bool has_incident = false;
  int stage = 0;
  int gl_error = 0;
  int request_width = 0;
  int request_height = 0;
  int tier_tried = 0;
  unsigned long long texture_serial = 0;
};
PreviewUploadIncident GetPreviewUploadIncident();

// The pixel count absolute EV normalization divides by (plan 814 §3.3: the ORIGINAL source's
// pixel count, never the display's). Priority: the accepted frame's payload — the authoritative
// source extent while it is held — then the save mirror's own dimensions, then, only when neither
// holds anything (a fresh document), the GPU display extent, which for an undegraded display IS
// the source extent. A degraded display alone (ladder tier > 0) must never shrink this number:
// using the displayed pixel count there is worth exactly -2 EV per halving of each axis.
long PreviewSourcePixelCount();

// The full source's own extent (payload first, then the save mirror, then the display — the same
// priority order as PreviewSourcePixelCount, whose count is this product). Zeroes when nothing
// holds a source.
void PreviewSourceExtent(int* out_w, int* out_h);

// task-348.3 AC3 (⑦): decide whether opening the Colors window should force
// show_composite_preview=true. True only when no color classes exist yet (nothing
// to remember, default to "on" so a newly-added first class is visible immediately);
// false when classes already exist (memory — caller must leave the existing preference
// untouched). Pure predicate; the caller is responsible for applying it ONLY on the
// false→true color_window_open transition (see RenderTopBar), not per-frame.
bool ShouldDefaultEnableColorsOnOpen(bool raypath_color_empty);

// task-gui-feedback-affordances Step 1 (AC2): decide whether the top-bar Colors
// button should render with a distinct tint. True iff at least one color class
// is configured (derived state; single source is `raypath_color.empty()` — no
// new state source per scrum-353 GUI state governance). Pure predicate; the
// caller in RenderTopBar wraps ImGui::Button with PushStyleColor when true.
bool ShouldTintColorsButton(bool raypath_color_empty);

// ---- Sampling-density readout (status bar) ----
//
// The two counters behind this readout are NOT comparable across backends: the GPU route draws one
// geometry per batch by design, so its shape count sits orders of magnitude below the CPU route's
// for the same scene. That difference IS the sampling-density difference, made visible — it is not
// a regression, and it must never be turned into a cross-backend parity assertion.
//
// This sentence is the only thing standing between a user and a false bug report, and plain tooltip
// prose is exactly what gets deleted by a passing refactor without any signal. Hence: a named
// constant, asserted by test/unit-correctness/gui/test_sampling_density_stats.cpp
// (SamplingDensity.cross_backend_note_present) to still be present in the assembled tooltip.
// Reword it freely; deleting it is the thing the test is there to catch.
inline constexpr const char* kSamplingCrossBackendNote =
    "Not comparable across backends: the GPU route reuses one\n"
    "geometry per batch by design, so shape reads lower on GPU.";

// Format one sampling counter as a density relative to the rays actually traced. Pure function;
// the whole numeric contract of the readout lives here so the render call site cannot drift.
//
//   rays == 0                -> "n/a"   (cold start: nothing has been traced yet)
//   draws == 0 && rays > 0   -> "n/a"   (would be the second division by zero, see below)
//   draws >= rays            -> "1.00/ray"          (this dimension is resampled per ray)
//   0 < draws < rays         -> "1 per 5.4 x10^6 rays"  (this dimension is barely sampled)
//
// Both zero branches are the function's own responsibility, not the caller's. The `draws == 0` one
// in particular cannot be waved off as unreachable: reaching it needs only the two-term counter
// convention in trace_backend.hpp to change, and that is a DIFFERENT module's invariant — it would
// change with no signal whatsoever arriving here.
std::string FormatSamplingDensity(LUMICE_RayCount draws, LUMICE_RayCount rays);

// Same reading without the trailing " rays" ("1 per 5.4 x10^6"). The status bar is a single
// non-wrapping SameLine run sharing one row with the Log button, and measurement put the verbose
// form 477 px wide in its worst case against a 1024 px enforced minimum window width -- it did not
// fit. The word is kept in the tooltip, which has the room. Both spellings come out of one
// implementation so the numbers cannot drift apart.
std::string FormatSamplingDensityCompact(LUMICE_RayCount draws, LUMICE_RayCount rays);

// The exact status-bar segment text, and the exact hover-tooltip text. Split out as pure functions
// so a test can pin what the status bar says without doing OCR on a screenshot, while the
// screenshot test independently pins that this text reaches actual pixels.
std::string FormatSamplingSegment(LUMICE_RayCount crystals, LUMICE_RayCount orientations, LUMICE_RayCount rays);
std::string FormatSamplingTooltip(LUMICE_RayCount crystals, LUMICE_RayCount orientations, LUMICE_RayCount rays);

// The status bar's background-query active segment (AC2 of the wait-feedback layer): "| Analyzing..."
// while any analysis query face owes an answer, and the empty string — the segment simply not
// there — once every face has settled. The text is fixed on purpose: the segment says that a
// query is live, the same single fact "Simulating..." says about a run, and the per-face waits'
// elapsed seconds live on the Analyze workspace's wait lines, not here — a fixed word also gives
// the width-budget leg a true worst case to register (the test's sample IS the whole text). Pure,
// like the segment formatters above.
std::string FormatQueryActiveSegment(bool queries_outstanding);

// task-348.3 AC1/AC2 shared writer: toggle the user preference `show_composite_preview`.
// Called from both the top-bar Colored checkbox (app_panels.cpp; icon-only Button in
// 348.3, reverted to a plain-text Checkbox in 349.3 #4) and the in-window "Enable
// colors" checkbox (color_window.cpp) so the two write sites cannot drift. Read side
// stays split (both sites read the ground truth `last_uploaded_as_composite` for
// their display state — see 345.4 read/write split contract).
void ToggleCompositePreview(GuiState& state);

// The frame's main-area panels — the Render-mode trio, or the Analyze workspace's discovery panels,
// by GuiState::workspace. ONE implementation for the app's frame loop (main.cpp) and the gui_test
// harness's frame loop (test_gui_main.cpp) alike: the panel sequence used to live as two copies,
// and the workspace branch is exactly the kind of change a second copy silently never sees.
void RenderWorkspacePanels(GLFWwindow* window, float window_width, float window_height);

// Submit the complete application UI in canonical order, after NewFrame and before effect
// reconciliation / ImGui::Render. Hosts own event polling, lifecycle ticks and deferred GL work;
// the test harness may suppress the log panel, but never maintains its own window/popup list.
void RenderAppFrame(GLFWwindow* window, float window_width, float window_height, bool submit_log_panel = true);

// ---- The shared picture assembly -----------------------------------------------------------------
//
// RenderPreviewPanel's picture body, extracted so the Analyze main view can publish the SAME
// picture the preview does — one assembly, two hosts ("单源装配、双面承载"). The hosts keep what
// is theirs: the viewport rectangle and DPI scales, the display-mode control, the interaction
// button and the gesture branches that need a window's hit-test. The assembly owns everything
// derived from GuiState about what the picture CONTAINS.

// Fill `pp`, `curve_labels` and `anchors` for one frame of the committed texture, as the current
// renderer state (lens, view, exposure, overlays, background photo) says the picture should
// look. The composite-mode exposure push rides inside it — one static baseline shared by every
// host, so the two faces cannot push against each other. Caller has already published the
// viewport geometry; the target carries only the canvas facts the assembly cannot derive, and
// `anchors` is the CALLER'S face's own cache — each publication keeps its own, so a consumer
// always reads the anchors of its view (the screenshot export reads the preview's through
// PreviewAnnotationAnchors) rather than of whichever face assembled last.
void AssemblePreviewPictureParams(GuiState& state, PreviewParams& pp, std::vector<CurveLabelSet>& curve_labels,
                                  const PreviewPictureTarget& target, AnnotationAnchors& anchors);

// The base parameters for the texture-level panorama exports (dual fisheye, equirectangular):
// the CURRENT renderer state through the shared assembly — tone, colours, display mode, mono
// exposure — at the texture-sized canvas. Each export then applies its own fixed projection
// preset on top. Not either face's cached publication: those answer for their own workspace's
// exports (RenderScreenshot), while these exports must carry whatever the user set most
// recently, whichever workspace set it in.
PreviewParams BuildTextureExportBase(int w, int h);

// The renderer's per-frame view invariants, previously spelled in RenderPreviewPanel: FOV never
// exceeds the lens' own maximum, and a full-sky lens pins the view angles to zero (its shader
// path skips the view matrix, so angles would be dead state). Every frame, host-independent.
void ClampRendererViewInvariants(RenderConfig& rc);

// The display mode's segmented control (Normal / Channel B-R), drawn in the top-right corner of
// whatever picture face hosts it. Display-time: writes renderer.display_mode, re-runs nothing.
// Must be submitted BEFORE the host's interaction button, and the returned flag (cursor over the
// control) is what the host masks its click-on-hover gesture branches with.
bool RenderDisplayModeControl();

// ---- The shared observation control groups -------------------------------------------------------
//
// The Render right panel's View / Display(display-time) / Overlay group bodies, extracted so the
// Analyze left column hosts the SAME controls on the SAME fields — one display-state source, one
// editing semantics; same ids, different windows (the two workspaces never render in one frame).
void RenderViewControlsGroup(GuiState& state);
// Render-only eyedropper: `host_bg_pick` says whether this face's picture carries the
// photo-sampling consumer the button arms (g_bg_pick). Only the Render preview does — the
// Analyze main view has no photo-sampling gesture, so the shared group must not offer that
// entry there: shared pick cancellation/locks do not make it a photo-sampling host.
void RenderDisplayTimeControlsGroup(GuiState& state, bool host_bg_pick);
void RenderOverlayControlsGroup(GuiState& state);

// One frame of camera-orbit drag: the preview panel's drag body (UnlockLookAt, the DPI/FOV-
// correct gain, the Globe sign flip, the azimuth wrap and the elevation clamp), shared with the
// Analyze main view's camera arm. `delta_pt` is ImGui's MouseDelta for this frame; the viewport
// sizes are the DEVICE pixels the gain is computed against.
// Camera wheel's one rule for both picture hosts: positive notches narrow FOV by 5 degrees,
// lens bounds apply, full-sky is a no-op. Zoom preserves Look At Lock.
void ReconcilePicturePickModes();
bool PictureCameraGesturesLocked(const GuiState& state);
void ApplyCameraWheelZoom(GuiState& state, float wheel);
void ApplyCameraOrbitDrag(GuiState& state, const ImVec2& delta_pt, int vp_w_px, int vp_h_px);

// The Angular Distance picker's gesture branch over a picture region — the body of the preview
// panel's armed-pick case (right-click cancel, the ring preview injected into THIS frame's
// overlay, the readout beside the cursor, the click that commits the angle), shared so the
// Analyze main view hosts the same mode. `cursor_rel_pt` is the cursor relative to the region's
// top-left. The host owns every gate around the call — the armed flag, the eyedropper
// exclusion, its own (masked) hover verdict, and the Esc and swallow latches at its frame
// entry — so the body below is the branch the preview panel runs once those gates have passed.
void ApplyAngularDistPickGesture(GuiState& state, PreviewParams& pp, const ImVec2& cursor_rel_pt, float dpi_scale_x,
                                 float dpi_scale_y, int vp_w_px, int vp_h_px);

// Panel rendering
void RenderTopBar(float window_width);
void RenderLeftPanel(float window_height);
void RenderRightPanel(GLFWwindow* window, float window_width, float window_height);
void RenderPreviewPanel(GLFWwindow* window, float window_width, float window_height);
// The Analyze workspace's discovery shell (analyze_workspace.cpp): the frame's layout when
// GuiState::workspace says Analyze, drawn instead of the three Render-mode panels. Same scene
// document, same editors — a different arrangement of them. Called only through
// RenderWorkspacePanels.
void RenderAnalyzeWorkspace(GLFWwindow* window, float window_width, float window_height);
// Pin a chrome panel to the main viewport (the definition in app_panels.cpp carries the why).
void SetNextPanelGeometry(float x, float y, float w, float h);
void RenderStatusBar(float window_width, float window_height);
void RenderUnsavedPopup(GLFWwindow* window);
// task-cleanup-hardening AC4: Save-modified prompt. Rendered once per frame
// after RenderUnsavedPopup. Opens iff g_show_save_modified_popup is true;
// resumes the deferred save according to g_pending_save_kind on "Save anyway",
// or clears the pending state on "Cancel". A "Run first" button (when a live
// server exists and no run is inflight) invokes DoRun so the user can produce
// a fresh render matching the current config, then re-invoke Save.
void RenderSaveModifiedPopup(GLFWwindow* window);
void RenderLoadNoticePopup();
// What that modal has to say, and why it is not a generic "file exists, overwrite?": the file being
// replaced may be a core config the GUI merely read, and what goes back is the GUI's own re-emission
// of it — everything the GUI cannot express is gone from the copy on disk. "Overwrite?" asks about a
// filename; the user has to be asked about the content.
//
// Screenshot export options (Save > Screenshot...). DoExportPreviewPng prefills the selection from
// the panel and raises the flag; RenderScreenshotExportOptionsPopup shows it, and its Export button
// hands the selection to PerformScreenshotExport. The selection is overwritten on every open, so it
// never outlives the export it was made for — see screenshot_export_options.hpp for why that is
// the shape.
extern bool g_show_screenshot_export_options_popup;
extern ScreenshotExportSelection g_screenshot_export_selection;

// Named and declared here rather than written inline at the ImGui call so the wording is one thing
// that can be asserted (ConfigJsonExportContractChain.TheOverwritePromptSaysWhatIsLost). That test
// pins the sentence; the gui_test case pins that the modal renders at all. What neither can state is
// the join — the renderer's single use of this constant is what makes it one proposition.
extern const char* const kExportOverwriteWarningText;

// Opens iff g_show_export_overwrite_confirm_popup is true. Must be called every frame, outside any
// Begin/End block, like the other Render*Popup above it — an export that raised the prompt and
// found nobody rendering it would sit pending forever, which is the same as losing the command.
void RenderExportOverwriteConfirmPopup();
// Opens iff g_show_screenshot_export_options_popup is true; every frame, like the one above.
void RenderScreenshotExportOptionsPopup();
// Diagnostics export, same every-frame contract as the two above:
// g_show_diagnostics_export_popup opens the options popup (raw-log checkbox +
// privacy note; the "Export..." button runs DoExportDiagnosticsReport with the
// checkbox's value), g_show_diagnostics_overwrite_confirm_popup opens the
// overwrite prompt resolving through ConfirmPendingDiagnosticsExport /
// CancelPendingDiagnosticsExport, and g_show_diagnostics_result_popup opens
// the saved notice naming the written path.
void RenderDiagnosticsExportPopup();
void RenderDiagnosticsOverwriteConfirmPopup();
void RenderDiagnosticsSavedPopup();
// Generic GUI warning modal (see app_panels.cpp). SetGuiWarning queues a message (idempotent
// while the same message is in-flight, so a persistent condition re-detected every debounced
// commit does not re-spam the modal). ClearGuiWarning re-arms it (called on a successful
// commit). RenderGuiWarningPopup shows it. Used e.g. when a filter edit exceeds the ABI bounds.
void SetGuiWarning(const std::string& msg);
void ClearGuiWarning();
std::string PeekGuiWarning();  // test accessor: current in-flight message ("" if none)
// task-gui-feedback-affordances Step 2 (AC3) test accessor: is a modal re-open
// pending on the next RenderGuiWarningPopup? True between SetGuiWarning (fresh
// or after ClearGuiWarning) and the frame that consumes it via OpenPopup. Lets
// tests observe DoRun(user_initiated=true)'s "force-reopen on every explicit
// Run" contract without spinning up a full ImGui frame.
bool IsGuiWarningPending();

// Rising-edge gate for the "GPU backend fell back to the CPU mid-run"
// warning. Returns true exactly once per false->true transition of `fell_back`,
// re-arming `warned_latch` on the way back down (the next Start() re-resolves the
// backend, so the flag clears on its own). An edge, not a level: SetGuiWarning is
// idempotent only while the SAME message is still in flight, so calling it every
// frame the condition holds would re-open a modal the user had just dismissed. The
// color-degrade poll next to it keys its dedup on the committed epoch instead; this
// condition has no such epoch — it persists across CommitConfig within one run and
// clears only at the next Start(). Free function so it is testable without a window
// or a GL context; the production caller is SyncFromPoller.
bool BackendFallbackWarningEdge(bool fell_back, bool& warned_latch);

namespace internal_test {
// task-gui-feedback-affordances Step 2 (AC3) test helper: consume the pending
// modal-open flag exactly as RenderGuiWarningPopup would on the next frame,
// without touching the in-flight message. Lets AC3 tests exercise the
// "OK dismissed the popup but the persistent overflow remains" state without
// running a full ImGui frame that would fight the popup's input capture.
void ConsumeGuiWarningPending();
}  // namespace internal_test
void RenderGuiWarningPopup();
void RenderLogPanel(float window_width, float window_height);

}  // namespace lumice::gui

#endif  // LUMICE_GUI_APP_HPP
