#include <GLFW/glfw3.h>

// clang-format off
#ifdef _WIN32
#include <windows.h>  // Must precede timeapi.h (provides UINT, DWORD, etc.)
#include <timeapi.h>
#else
#include <unistd.h>  // getpid, for the per-process scratch directory
#endif
// clang-format on

#include <cfloat>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "gui/gl_common.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui/analyze_workspace.hpp"
#include "gui/app.hpp"
#include "gui/color_window.hpp"
#include "gui/config_summary_test_hooks.hpp"
#include "gui/config_summary_window.hpp"
#include "gui/defaults_panel.hpp"
#include "gui/edit_modals.hpp"
#include "gui/export_fbo_renderer.hpp"
#include "gui/gl_capture.hpp"
#include "gui/gl_init.h"
#include "gui/gui_constants.hpp"
#include "gui/gui_logger.hpp"
#include "gui/gui_state_reconcile.hpp"
#include "gui/log_sink.hpp"
#include "gui/panels.hpp"
#include "gui/theme.hpp"
#include "gui/theme_test_hooks.hpp"
#include "gui/ui_scale.hpp"
#include "gui/user_defaults.hpp"
#include "gui/window_sizing.hpp"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "imgui_te_engine.h"
#include "imgui_te_exporters.h"
// For ImGuiTestEngine::TestContext: the case-entry window-basis audit names the running test's
// Category/Name, and that field lives in the engine struct, not the public context header.
#include "imgui_te_internal.h"
// For ImOsIsDebuggerPresent: the engine's own watchdog skips firing under a debugger, and the
// real-clock watchdog below keeps the same bypass.
#include "imgui_te_utils.h"
#include "support/gui_server_lifetime.hpp"
#include "support/scoped_result_frame.hpp"
#include "test_gui_shared.hpp"

// ========== Global variable definitions ==========

ScreenshotCapture g_capture;
ExportTestState g_export_test;
BgOverlayTestState g_bg_test;
LeftPanelCaptureState g_left_panel_capture;
FullFrameCaptureState g_fullframe_capture;
AutoEvExportState g_auto_ev_export;
WindowSizeTestState g_window_size_test;
WindowBasisAudit g_window_basis_audit;
int g_core_log_level = LUMICE_LOG_INFO;
int g_gui_log_level = LUMICE_LOG_INFO;
GuiFrameObserver g_frame_observer;
bool g_enable_visible = false;
bool g_enable_vsync = false;
bool g_enable_frame_limit = true;
bool g_enable_main_loop_commit = false;
bool g_enable_log_panel = false;
int g_dorun_delay_ms = 0;
int g_main_loop_restart_count = 0;
unsigned long g_main_loop_cumulative_rays = 0;
// Set by --keep-export-png; used by scripts/regen_gui_test_refs.py to collect per-run PNGs.
bool g_keep_export_png = false;
// Set by --export-dir <path>: where GuiTestTempPath() puts scratch files. See that function.
const char* g_export_dir = nullptr;
// Set once main() has finished reading argv. GuiTestTempPath() latches its directory on first
// call and must not do that before --export-dir has been seen; this makes that ordering a
// checked precondition instead of a comment (see the assert there).
bool g_args_parsed = false;
// Set by --fixed-dt: inject a deterministic per-frame dt (1/60s) and skip the
// frame-limit sleep. Decouples VSync frame-budget semantics from wall-clock cost
// so correctness tests run at full speed. See scratchpad/task-gui-test-fixed-dt.
bool g_enable_fixed_dt = false;
// Set by --export-junit <path>: emit per-test results as JUnit XML (general
// CI/regression-diff capability, not throwaway scaffolding).
const char* g_export_junit_path = nullptr;

// Synthetic texture for export tests
std::vector<unsigned char> g_synth_tex;

// ========== Shared function definitions ==========

// See the declaration in test_gui_shared.hpp for why this exists and who consumes it.
std::filesystem::path GuiTestTempPath(const std::string& filename) {
  // The directory is latched on the FIRST call and reused for the rest of the process, so a call
  // that precedes argv parsing would pin the fallback path for everything afterwards — silently,
  // writing to the wrong place with nothing to indicate it. Every call today comes from a test
  // body, which runs long after main() parses; this check is what keeps that true rather than
  // merely currently-so.
  //
  // Deliberately NOT assert(): this binary is built Release (CMAKE_CXX_FLAGS_RELEASE carries
  // -DNDEBUG), where assert compiles to nothing — the check would be absent from the only
  // configuration anyone builds gui_test in, which is worse than no check because it reads like
  // one. Failing loudly costs a branch on a path that runs a handful of times per test.
  if (!g_args_parsed) {
    fprintf(stderr,
            "[FATAL] GuiTestTempPath() called before argv was parsed — the scratch directory\n"
            "        would latch to the fallback path and --export-dir would be ignored.\n");
    std::abort();
  }

  static const std::filesystem::path dir = [] {
    if (g_export_dir != nullptr) {
      return std::filesystem::path(g_export_dir);
    }
    // Per-process, so two concurrent gui_test processes cannot collide on a fixed filename.
    // Computed once: a second call must land in the same place the first one wrote to.
    const auto pid = static_cast<unsigned long long>(
#ifdef _WIN32
        GetCurrentProcessId()
#else
        getpid()
#endif
    );
    return std::filesystem::temp_directory_path() / ("lumice_gui_test_" + std::to_string(pid));
  }();

  // Created here rather than at startup so a run that writes nothing leaves nothing behind.
  // Errors are swallowed deliberately: the caller's own open/write is the real check, and it
  // reports a far more useful failure than a directory-creation error would.
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return dir / filename;
}

ImGuiWindow* CardWindow(int index) {
  ImGuiContext& g = *ImGui::GetCurrentContext();
  int seen = 0;
  for (ImGuiWindow* w : g.Windows) {
    if (w->WasActive && (w->Flags & ImGuiWindowFlags_ChildWindow) != 0 && std::strstr(w->Name, "##card") != nullptr) {
      if (seen == index) {
        return w;
      }
      ++seen;
    }
  }
  return nullptr;
}

ImVec2 CardBlankSpot(int index) {
  ImGuiWindow* w = CardWindow(index);
  IM_CHECK_RETV(w != nullptr, ImVec2(0, 0));
  return ImVec2(w->Pos.x + 30.0f, w->Pos.y + w->Size.y * 0.75f);
}

void OpenCardEditor(ImGuiTestContext* ctx, int index, const char* tab_ref) {
  ctx->MouseMoveToPos(CardBlankSpot(index));
  ctx->MouseClick(ImGuiMouseButton_Left);
  // Four, not one: the click sets an EditRequest that the next frame's app_panels pass turns into
  // an open modal, and the modal's first frame is when its tab bar is first submitted — the tab
  // click below has nothing to hit before then.
  ctx->Yield(4);
  // A card clicked while the modal is CLOSED always resolves to the Crystal tab (app_panels.cpp
  // pins EditTarget::kCrystal on that branch), so clicking the tab would be a no-op. Skipping it is
  // not just tidiness: every frame spent here is a frame the modal is up, and the crystal preview's
  // animation ticker runs off frame time — the cases that assert on its FIRST built frame have
  // roughly a tick's worth of budget between opening the modal and reading the mesh.
  if (std::strcmp(tab_ref, kCrystalTabRef) != 0) {
    ctx->ItemClick(tab_ref);
    ctx->Yield(2);
  }
}

// The process-local clipboard every copy in this binary lands in (see the install site in
// main()). A std::string rather than the OS clipboard so a case reads back exactly what the GUI
// wrote, on a headless leg as much as on a desktop, and never what some other process put there.
namespace {
std::string g_test_clipboard;
}  // namespace

void ResetTestState() {
  g_frame_observer = {};
  // A withdrawn intent is not task completion; join before resetting state or dropping g_server.
  lumice::test::JoinGuiServerTasksForTeardown();
  // Document state (delegates to DoNew: g_state, g_preview, g_crystal_mesh_id/hash)
  gui::DoNew();
  // Process-static renderer test seams belong to the case boundary the same way the fault hook
  // does (cleared per-case by the suites' own discipline) — but a seam a case leaves RAISED on
  // an early return must not silently re-cut every later case's uploads: the strip override is
  // reset here, at the one cleanup boundary every case passes through, so a leaked cap cannot
  // outlive the case that armed it.
  gui::PreviewRenderer::SetXyzStripRowsForTest(0);
  // What the previous case copied must not be what this case's copy assertion reads back.
  g_test_clipboard.clear();

  // UI view state: unlike a document command, a case boundary starts a fresh workspace choice.
  gui::g_state.workspace.mode = gui::GuiState::WorkspaceMode::kRender;
  gui::ResetCrystalViewToRepresentative();
  gui::ResetAxisGizmoSnapshot();
  gui::InitializeCrystalPreviewSession(gui::g_state);
  gui::g_state.left_panel_collapsed = false;
  gui::g_state.right_panel_collapsed = false;
  // Modal view preferences: pin to Compact + the factory editing mode for test determinism.
  // Compact is the layout that has a tab bar, which is what the bulk of the edit_modal cases
  // address their clicks through (OpenCardEditor and friends reach for ###crystal_tab /
  // ###filter_tab); the Expanded layout has no tab bar at all, so a case that wants it says so
  // explicitly. The mode is the SAVED PREFERENCE, not the session field: every open adopts it at
  // the close→open boundary (OpenEditModal), so pinning the holder to factory (Immediate) is what
  // gives a case the default user path; a case that wants Staged for its editor says so through
  // the same holder (SetEditEntryStagedModePreference).
  gui::g_state.modal_layout_compact = true;
  gui::SetEditEntryStagedModePreference(false);
  gui::g_preview_vp.active = false;
  gui::g_preview_vp.curve_labels.clear();
  gui::ResetWindowResizeEvents();
  // The user's UI scale multiplier is process-wide. The harness runs the product rebuild at the
  // frame boundary, while every reference still begins at the 1x basis. A case that changes the
  // dial must restore it or the next case would inherit both its style and status note.
  gui::g_ui_scale_multiplier = gui::kFactoryUiScaleMultiplier;
  gui::g_ui_scale_dirty = gui::CurrentUiScale() != 1.0f;
  g_window_size_test.Reset();
  // The shared GLFW window's geometry is suite-global state that nothing above owned: a case
  // whose ui-scale rebuild raises the window minimum hands the grown size to every later case's
  // captures (the product deliberately leaves an already-grown window alone once the multiplier
  // returns to 1x). Ask the main loop to put the window back at the kInit basis before this
  // case's first capture — same per-case-boundary responsibility as the ImGui storage/scroll
  // clears elsewhere in this function. A restore is also a leak by some earlier case: the audit
  // names the mutator and the run's exit code answers for it. Queued after DoNew() so the
  // restore's resize callback sees a freshly reset g_state (aspect preset back at kFree), not
  // whatever the previous case left behind.
  g_window_basis_audit.requested.store(true);

  // Runtime state
  gui::g_show_unsaved_popup = false;
  gui::g_pending_action = gui::PendingAction::kNone;
  gui::g_show_save_modified_popup = false;
  gui::g_pending_save_kind = gui::PendingSaveKind::kNone;
  // The warning modal's in-flight message is a file-scope string in app_panels.cpp with its own
  // de-duplication key, so a message left in flight by one case decides whether the next case's
  // identical warning opens at all. Now that the harness renders the modal, that would also leave
  // a modal open across cases.
  gui::ClearGuiWarning();
  // Same shape, the import-warning sibling: a queued message left behind by one case would open
  // its modal on top of whatever the next case is driving. Several suites import configurations
  // that queue one as a side effect, which is why this is a reset rather than each case's job.
  gui::ClearLoadNotice();
  // The queued half is only half the notice's cross-case surface: the app opens the popup on the
  // frame that draws it, and frames run between one case's last line and this one — so a modal
  // materialized in that gap is past ClearLoadNotice() above, sitting on ImGui's OpenPopupStack,
  // and blocks every hover the next case makes (a whole group went red this way behind three
  // cases that imported a grid-bearing config and never studied the modal). Any popup open at a
  // case entry is by definition a leftover — this case has not acted yet — so hand the whole
  // stack back, the same exit ScopedPopups takes at a case tail.
  ImGuiContext& g_notice_stack = *ImGui::GetCurrentContext();
  if (g_notice_stack.OpenPopupStack.Size > 0) {
    ImGui::ClosePopupToLevel(0, /*restore_focus_to_window_under_popup=*/false);
  }
  // Same shape again, for the export-overwrite prompt: a pending export left unanswered by one
  // case would raise its modal over the next one, and — worse than a stray warning — the next
  // case's stray click on "Overwrite" would write a file.
  gui::g_show_export_overwrite_confirm_popup = false;
  gui::CancelPendingConfigJsonExport();
  // And for the screenshot export options: an options popup left open by one case would sit over
  // the next. The selection is cleared too, although every open prefills it afresh from the panel —
  // what this guards is a case reading g_screenshot_export_selection without having opened it.
  gui::g_show_screenshot_export_options_popup = false;
  gui::g_screenshot_export_selection = gui::ScreenshotExportSelection{};
  gui::g_server_poller.Stop();  // Stop poller before nulling server
  // task-349.4: Stop() only kPaused the worker — the last published PreviewSnapshot
  // survives (production keeps it on purpose for slider-scrub carry-forward, see
  // server_poller.hpp:113). But `g_state = InitDefaultState()` above just zeroed
  // last_uploaded_texture_serial / display_epoch_floor / committed_epoch, so if a
  // prior test's snapshot is still valid with a non-zero texture_serial, the very
  // next SyncFromPoller() would re-upload it and any test that expects
  // g_preview.HasTexture() to reflect this test's own CPU-side ClearTexture()
  // observes the leaked prior texture instead. Use the dedicated test seam to drop
  // the payload (valid stays true → ReconcileSimState still runs correctly).
  gui::g_server_poller.InvalidateStagedTexture();
  gui::g_server = nullptr;
  gui::ResetPendingDeleteState();
  // task-cleanup-hardening S5: the RefreshColorClassSignals cache is a static
  // WindowLocalState inside color_window.cpp. Its (server, epoch) invalidation
  // keys survive across tests via a leaked stale server pointer or committed_epoch
  // if not reset here, which can mask AC2 behavior (either false-positive
  // "invalidated" because the prior test's server is now dangling, or false-
  // negative "hit throttle" because the prior test's keys happen to match).
  // Deterministic per-test reset restores the same-invariant as g_state.
  gui::ResetColorClassSignalCacheForTest();

  // Modal state (edit_modals.cpp / defaults_panel.cpp file-scope statics)
  gui::ResetModalState();
  gui::ResetDefaultsPanelTestState();
  gui::ResetConfigSummaryWindowTestState();
  // The Summary page prints the product version, and the config_summary_layout references capture
  // that line's pixels — so without a pin, every `project(VERSION ...)` bump turns that group red
  // for a reason unrelated to the layout under test. Pinned here rather than per-scene, so it is
  // process-wide across every case: nothing in this suite asserts a literal version string (the
  // two tests that read ConfigSummary::version at all live in other binaries and compare against
  // the live value), and a deliberately fake string is the right thing for any capture to carry.
  gui::SetConfigSummaryVersionForTest("0.0.0-test");

  // A widget left ACTIVE by the previous case, which is a leak of the same class as the file-scope
  // statics above and reaches further than any of them. ImGui keeps a drag's working value inside
  // the active item, and re-renders it on the next frame the widget is drawn — so the first frame
  // of THIS case writes that stale value back into whatever the widget is bound to, silently
  // undoing a field the case had just seeded. Measured instance: the CLI/GUI export-parity scenes
  // set g_state.grid_alpha and read it back at 0.3 one frame later, but only under the full-suite
  // invocation, because only there has anything dragged that control. That produced a 2.4 dB PSNR
  // difference between `--filter` and the full pool with no other symptom.
  //
  // Cleared here rather than in any one case: nothing a case does wants the previous case's active
  // widget, and a per-case clear would have to be added by whoever next gets bitten — which is the
  // shape of leak this function exists to end.
  ImGui::ClearActiveID();
  // ClearActiveID queues InputText's final buffer for a deferred copy-back.
  // A new case can submit the same widget id before that copy is consumed,
  // resurrecting the previous case's search even after DoNew replaced the data.
  // Discard only this pending copy; product document transitions are unchanged.
  ImGui::GetCurrentContext()->InputTextDeactivatedState.ClearFreeMemory();

  // The per-window state ImGui keeps for the life of the process — every window's ImGuiStorage
  // (TreeNode fold flags, and whatever production code parks there through GetStateStorage(), such
  // as the wedge add row's typed triple) and its scroll offset. Neither is torn down when the window
  // stops being submitted, so a case that unfolds a node, types into a storage-backed box or scrolls
  // a list hands that state to whichever case draws the same window next. Measured instances, each
  // of them a reference that agreed with itself only under one test order: the presets library
  // handed on unfolded (16.8 dB on presets_expanded), the add row's rejected
  // triple sitting under those two scenes' fold and reaching the pixels through the child's
  // scrollbar thumb (53.45 dB under --filter, inf under the pool), and ##RightPanel handed to the
  // fullframe capture at Scroll.y=145.
  //
  // Cleared for EVERY window rather than for the ones this suite is known to write, because that
  // list cannot be kept: the writes happen inside production code the case only reaches by typing
  // or clicking, so the harness does not know which windows a case touched — the last enumeration
  // pinned one of three preset scenes and missed the other two. "Every window" corresponds to a
  // state with a definition, the one a fresh process starts in, which is the only state any
  // reference can claim to have been shot in. A case whose scene wants a node open or a list
  // scrolled still says so itself, as before; what it no longer has to do is undo the previous
  // case. Window position and size are deliberately NOT reset here: the fixed-layout panels are
  // re-pinned by the app every frame, and the floating windows are parked by the scenes that
  // capture them (modal_layout's WindowMove) because the park spot is part of the scene, not a
  // default to return to. The two exceptions are the semi-variable windows, Settings and Summary
  // (doc/gui/gui-visual-language.md §9): each has a default height that IS the rectangle its reference
  // group is shot at, and each keeps a user's drag for the process on purpose — so each puts its
  // own size back through its ResetXxxTestState() above, and this loop still does not touch Size.
  //
  // Safe to do from here: the test coroutine runs from the engine's PostNewFrame hook, i.e. after
  // NewFrame() and before any Begin() of this frame, so no widget holds a pointer into a storage
  // that is being cleared. Scroll is written directly and the target reset to "none" (FLT_MAX is
  // ImGui's own sentinel, see ImGuiWindow::ScrollTarget), so the rewind takes effect on the
  // window's next Begin() with no frame in between where an old target could reapply.
  ImGuiContext& g = *ImGui::GetCurrentContext();
  for (ImGuiWindow* w : g.Windows) {
    w->StateStorage.Clear();
    w->Scroll = ImVec2(0.0f, 0.0f);
    w->ScrollTarget = ImVec2(FLT_MAX, FLT_MAX);
  }

  // Test state
  g_capture.Reset();
  g_export_test.Reset();
  g_bg_test.Reset();
}

// See the contract note in test_gui_shared.hpp. Lives here because this is the TU that already
// includes imgui_internal.h, where ImGuiItemFlags_Disabled is declared.
bool IsDisabled(const ImGuiTestItemInfo& info) {
  return (info.ItemFlags & ImGuiItemFlags_Disabled) != 0;
}

// See the contract note in test_gui_shared.hpp for why this is a destructor rather than three
// statements at the end of a case body.
ScopedPopups::~ScopedPopups() {
  // The gui side first, so the popup stops being submitted: RenderEditModals and
  // RenderSpectrumModal only call BeginPopupModal while these statics say one is open. One call
  // covers both — ResetModalState delegates to ResetSpectrumModalStateGlobals. The sun-circles
  // editor has no statics of its own: it is opened straight from its button and needs only the
  // stack pop below.
  gui::ResetModalState();
  // The two view preferences a case may have flipped to reach a layout or a mode, pinned back to
  // the values ResetTestState() hands every case. Listed so this object is a complete statement of
  // what it borrowed, not a list of what ResetTestState() happens to miss today. The mode goes
  // through the preference holder (what the next open adopts), not the session field.
  gui::g_state.modal_layout_compact = true;
  gui::SetEditEntryStagedModePreference(false);
  // ImGui's own stack is the part nothing else reaches. Level 0 rather than a search for our entry:
  // by the time a case is leaving, every popup on the stack was opened by it (a sync-group popup
  // nested inside the modal is the common second one), and restore_focus=false keeps this to a
  // resize of the stack — the focus path is the only thing in ClosePopupToLevel that would care
  // that we are running between frames rather than inside one.
  ImGuiContext& g = *ImGui::GetCurrentContext();
  if (g.OpenPopupStack.Size > 0) {
    ImGui::ClosePopupToLevel(0, /*restore_focus_to_window_under_popup=*/false);
  }
  // One frame for the window to go away with it. Yield is the only ImGuiTestContext call that still
  // does anything once the case has failed.
  ctx_->Yield(2);
}

// See the contract note in test_gui_shared.hpp. The restore is the handshake idiom the aspect and
// defaults-panel suites used to hand-write at their tails: apply_aspect=false so this is a plain
// resize — whose product callback cancels a still-active aspect preset — aimed at the kInit
// basis, wait for the reply, then let two frames settle. ResetTestState()'s audit restore is the
// catch-all for cases that do not carry this guard; a case that moves the window declares one of
// these so the restore survives its own early returns.
ScopedWindowBasis::~ScopedWindowBasis() {
  g_window_size_test.apply_aspect = false;
  g_window_size_test.content_scale_change = false;
  g_window_size_test.width = gui::kInitWindowWidth;
  g_window_size_test.height = gui::kInitWindowHeight;
  g_window_size_test.done.store(false);
  g_window_size_test.requested.store(true);
  while (!g_window_size_test.done.load()) {
    ctx_->Yield();
  }
  ctx_->Yield(2);
}

// See the contract note in test_gui_shared.hpp. Unlike its neighbour below, this one needs nothing
// this TU owns — it lives here only because a shared helper needs one definition and this is where
// the suite's shared definitions are. Moving it costs nothing but a build-file line.
bool WaitForSimRestartAtLeast(ImGuiTestContext* ctx, unsigned long long baseline_upload_count, int timeout_ms) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    ctx->Yield();  // let the main thread run SyncFromPoller()
    if (gui::g_state.texture_upload_count >= baseline_upload_count + 1) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

// See the contract note in test_gui_shared.hpp. Lives here because this TU owns
// g_auto_ev_export and the main-loop hook that services it.
bool RequestAndWaitPreviewExport(ImGuiTestContext* ctx, const gui::PreviewViewport& vp, const std::string& path) {
  g_auto_ev_export.export_path = path;
  g_auto_ev_export.custom_vp = vp;
  g_auto_ev_export.done.store(false);
  g_auto_ev_export.requested.store(true);
  for (int i = 0; i < 10 && !g_auto_ev_export.done.load(); ++i) {
    ctx->Yield(1);
  }
  return g_auto_ev_export.done.load() && g_auto_ev_export.result;
}

void InitSynthTexture() {
  if (g_synth_tex.empty()) {
    g_synth_tex.resize(kSynthTexW * kSynthTexH * 3);
    for (int y = 0; y < kSynthTexH; ++y) {
      for (int x = 0; x < kSynthTexW; ++x) {
        int idx = (y * kSynthTexW + x) * 3;
        g_synth_tex[idx + 0] = static_cast<unsigned char>(x * 4);        // R
        g_synth_tex[idx + 1] = static_cast<unsigned char>(y * 4);        // G
        g_synth_tex[idx + 2] = static_cast<unsigned char>((x ^ y) * 4);  // B
      }
    }
  }
}

// ========== Fixed-dt real-clock watchdog ==========

// Under --fixed-dt the engine's own watchdog measures SIMULATED time: each frame it injects the
// fixed dt and accumulates it into TestContext::RunningTime, then compares the warning/kill
// thresholds against that sum (imgui_te_engine.cpp PreNewFrame — injection and accumulation are
// atomic inside the NewFrame hook, so the harness cannot re-time the accumulation without
// polluting every IO.DeltaTime consumer in ImGui's NewFrame body: g.Time, DownDuration, hover
// timers, key repeat). At the full speed that the skipped frame-limit buys, 60 simulated seconds
// pass in roughly 8 real ones, so the default kill fired mid-wait on tests whose legal waits are
// bounded in REAL seconds — the deterministic verdict_anchor red this watchdog exists to fix
// (re-cast introduced in 8b7437a0d): the survey completes ~5.6s real, the kill landed ~6s real.
//
// This struct re-implements the protection on the wall clock for the fixed-dt mode only:
//   - Same threshold fields: per-test guards keep writing ConfigWatchdogWarning/KillTest, and
//     their values are honored live (read every tick), now meaning real seconds.
//   - Same per-test reset: TestContext is non-null exactly while a test runs (RunTest sets it,
//     RunTest's tail clears it) — the same window the engine's own accumulation uses, so queue
//     gaps stay excluded and each test starts from zero.
//   - Same warning/kill semantics: the warning logs once per test; the kill fires once and goes
//     through ImGuiTestEngine_Check — the same exported function the engine's IM_CHECK(false)
//     kill uses — so it marks Output.Status = Error, logs into the test log, bumps ErrorCounter,
//     lets the suspended TestFunc unwind on its own, and the queue continues with the next case
//     (engine->Abort stays untouched).
//   - Same debugger bypass: ImOsIsDebuggerPresent(), as in the engine's UpdateWatchdog.
// The engine side is disabled structurally for this mode: tests are queued with
// ImGuiTestRunFlags_RunFromGui, whose only semantic footprint in the engine is the watchdog
// bypass. That keeps the threshold fields meaningful for this struct (the engine's 30/60/FLT_MAX
// defaults are the real-clock baseline here) while preventing the engine from re-consuming a
// guard-written value as simulated seconds. Non-fixed-dt runs never tick this struct and keep
// the engine's native (already real-time) watchdog.
//
// Threshold changes mid-run use the engine's own crossing compare (t0 < thr && t1 >= thr, on
// the real clock): a crossing fires exactly once, at the first tick whose previous elapsed sits
// below the threshold and whose current elapsed sits at or past it. This is deliberately the
// same semantics as the engine's UpdateWatchdog — including what it does NOT do. A naive live
// re-read (elapsed >= thr against the CURRENT field every tick) re-judges the full elapsed time
// whenever a per-test guard's RAII restore puts the baseline back at TestFunc return, while the
// engine is still inside RunTest's tail yields with the test context still set — a slow-but-
// passing test (guard raised mid-run, total past the baseline kill) would be corrupted into
// Error by its own tail, and any failed test gets spurious warning/kill lines after its own
// first error. Crossing comparisons alone do not protect the tail if a blocking TestFunc spans
// the restored threshold between ticks. RunTest stamps EndTime after TestFunc returns and before
// its result-tail yields; that completed window is excluded below. A mere Error status is NOT
// completion: a failed TestFunc may still be stuck and must retain emergency-exit protection.
// Mid-run raises remain honored: the lens/parity guards raise at their wait site, and the
// crossing fires when elapsed reaches the raised value. One documented consequence: a threshold
// set BELOW the already-elapsed time never fires here (the crossing was missed) — the same
// behavior as the engine, and the reason the reset-detection leg pins the per-test window via a
// warning crossing's presence rather than a kill.
struct FixedDtWatchdog {
  ImGuiTest* current_test = nullptr;
  std::chrono::steady_clock::time_point test_started{};
  double prev_elapsed_s = 0.0;

  void Tick(ImGuiTestEngine* engine, ImGuiTestEngineIO& io) {
    ImGuiTest* running = engine->TestContext != nullptr ? engine->TestContext->Test : nullptr;
    if (running != current_test) {
      current_test = running;
      test_started = std::chrono::steady_clock::now();
      prev_elapsed_s = 0.0;
    }
    if (running == nullptr) {
      return;
    }
    // EndTime belongs to this invocation only once it reaches StartTime (an older run's stamp
    // can remain in Output). RunTest publishes it before its two result-tail yields, whereas an
    // active-test assertion/watchdog Error does not publish it and keeps hang protection armed.
    if (running->Output.EndTime >= running->Output.StartTime) {
      return;
    }
    if (ImOsIsDebuggerPresent()) {
      // The bypass means the watchdog never fires while a debugger is attached; re-anchor the
      // start here too, so wall time spent paused under the debugger does not count either.
      // On detach after a long pause, a frozen prev against a large elapsed would otherwise
      // fire a crossing for time the test never ran (the engine's per-frame accumulation is
      // immune to the same shape because no frames run while the process is stopped).
      test_started = std::chrono::steady_clock::now();
      prev_elapsed_s = 0.0;
      return;
    }
    ImGuiTestContext* ctx = engine->TestContext;
    const double elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - test_started).count();
    // Warning and kill-test messages go through the test's own log (engine parity: the engine's
    // UpdateWatchdog logs from outside the coroutine the same way), so the JUnit/test-log capture
    // surface sees them; ConfigLogToTTY echoes them to stderr.
    if (prev_elapsed_s < io.ConfigWatchdogWarning && elapsed_s >= io.ConfigWatchdogWarning) {
      ctx->LogWarning("[Watchdog] Running time (real clock) for '%s' is >%.0f seconds, may be excessive.",
                      running->Name, static_cast<double>(io.ConfigWatchdogWarning));
    }
    if (prev_elapsed_s < io.ConfigWatchdogKillTest && elapsed_s >= io.ConfigWatchdogKillTest) {
      char message[192];
      snprintf(message, sizeof(message), "[Watchdog] Running time (real clock) for '%s' is >%.0f seconds, aborting.",
               running->Name, static_cast<double>(io.ConfigWatchdogKillTest));
      // v1.91.8's ImGuiTestEngine_Check takes expr as plain data — the engine logs it through
      // its own LogError format as a %s argument (imgui_te_engine.cpp:2385) — so a '%' inside a
      // test name cannot be misparsed as a conversion; there is no format-string surface here.
      ImGuiTestEngine_Check("test_gui_main.cpp", "FixedDtWatchdog::Tick", __LINE__, ImGuiTestCheckFlags_None, false,
                            message);
    }
    // Emergency exit, engine parity (imgui_te_engine.cpp:783-787): threshold+5s against the same
    // clock, then exit(1) — the branch for a test that never returns. Default FLT_MAX disables it
    // in both modes (the engine's own default); a guard that configures it gets identical
    // real-clock semantics here and in non-fixed-dt runs, so the shared three-field channel stays
    // symmetric across modes. Note exit(1) traverses atexit/static destruction — including the
    // poller-join hazard the harness teardown documents — so a future KillApp consumer inherits
    // that caveat (the default leaves the path unexercised).
    if (prev_elapsed_s < io.ConfigWatchdogKillApp + 5.0f && elapsed_s >= io.ConfigWatchdogKillApp + 5.0f) {
      ctx->LogError("[Watchdog] Emergency process exit as the test didn't return: '%s'.", running->Name);
      fprintf(stderr, "[Watchdog] Emergency process exit (real clock) as the test didn't return: '%s'.\n",
              running->Name);
      exit(1);
    }
    prev_elapsed_s = elapsed_s;
  }
};
FixedDtWatchdog g_fixed_dt_watchdog;

// ScopedWatchdogThreshold — declared in test_gui_shared.hpp as the single save-overwrite-restore
// authority for the whole-test watchdog thresholds; defined here like IsDisabled above (a header
// every suite includes is the wrong place for the definition).
ScopedWatchdogThreshold::ScopedWatchdogThreshold(ImGuiTestEngineIO* engine_io, float warn_s, float kill_s)
    : io(engine_io), saved_warn(engine_io->ConfigWatchdogWarning), saved_kill(engine_io->ConfigWatchdogKillTest) {
  io->ConfigWatchdogWarning = warn_s;
  io->ConfigWatchdogKillTest = kill_s;
}
ScopedWatchdogThreshold::~ScopedWatchdogThreshold() {
  io->ConfigWatchdogWarning = saved_warn;
  io->ConfigWatchdogKillTest = saved_kill;
}

// ========== Main ==========

int main(int argc, char** argv) {
  // Parse CLI arguments
  const char* test_filter = nullptr;
  const char* list_tests_path = nullptr;
  const char* run_tests_path = nullptr;
  int core_log_level = LUMICE_LOG_INFO;  // Default: INFO
  int gui_log_level = LUMICE_LOG_INFO;
  // --theme-palette contrast swaps in theme.cpp's test palette after the visual language is
  // applied, so the same test can be captured twice and the two PNGs diffed. Off by default:
  // every committed reference image is shot under the production palette.
  bool use_contrast_palette = false;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
      test_filter = argv[++i];
    } else if (strcmp(argv[i], "--list-tests") == 0 && i + 1 < argc) {
      list_tests_path = argv[++i];
    } else if (strcmp(argv[i], "--run-tests") == 0 && i + 1 < argc) {
      run_tests_path = argv[++i];
    } else if (strcmp(argv[i], "--visible") == 0) {
      g_enable_visible = true;
    } else if (strcmp(argv[i], "--vsync") == 0) {
      g_enable_vsync = true;
      g_enable_visible = true;  // VSync requires visible window
    } else if (strcmp(argv[i], "--frame-limit") == 0) {
      g_enable_frame_limit = true;
    } else if (strcmp(argv[i], "--no-frame-limit") == 0) {
      g_enable_frame_limit = false;
    } else if (strcmp(argv[i], "--main-loop-commit") == 0) {
      g_enable_main_loop_commit = true;
    } else if (strcmp(argv[i], "--log-panel") == 0) {
      g_enable_log_panel = true;
    } else if (strcmp(argv[i], "--dorun-delay") == 0 && i + 1 < argc) {
      g_dorun_delay_ms = atoi(argv[++i]);
    } else if (strcmp(argv[i], "--keep-export-png") == 0) {
      // Suppress std::remove in CheckAgainstReference so regen_gui_test_refs.py can collect PNGs.
      g_keep_export_png = true;
    } else if (strcmp(argv[i], "--export-dir") == 0 && i + 1 < argc) {
      // Pin where GuiTestTempPath() writes, so a collector does not have to guess it.
      g_export_dir = argv[++i];
    } else if (strcmp(argv[i], "--theme-palette") == 0 && i + 1 < argc) {
      const char* which = argv[++i];
      if (strcmp(which, "contrast") == 0) {
        use_contrast_palette = true;
      } else if (strcmp(which, "default") != 0) {
        fprintf(stderr, "[FATAL] --theme-palette expects 'default' or 'contrast', got '%s'\n", which);
        return 1;
      }
    } else if (strcmp(argv[i], "--fixed-dt") == 0) {
      // Inject deterministic 16.67ms per-frame dt via the test engine and skip
      // the frame-limit sleep (decouples VSync frame-budget semantics from
      // wall-clock cost). Used by the build.sh correctness pool.
      g_enable_fixed_dt = true;
      g_enable_frame_limit = false;
    } else if (strcmp(argv[i], "--export-junit") == 0 && i + 1 < argc) {
      // Emit per-test results as JUnit XML for per-case pass/fail diffing.
      g_export_junit_path = argv[++i];
    } else if (strcmp(argv[i], "--log-level") == 0 && i + 1 < argc) {
      // Set both core and GUI log level: trace/debug/info/warning/error/off
      const char* level = argv[++i];
      int lvl = LUMICE_LOG_INFO;
      if (strcmp(level, "trace") == 0)
        lvl = LUMICE_LOG_TRACE;
      else if (strcmp(level, "debug") == 0)
        lvl = LUMICE_LOG_DEBUG;
      else if (strcmp(level, "verbose") == 0)
        lvl = LUMICE_LOG_VERBOSE;
      else if (strcmp(level, "info") == 0)
        lvl = LUMICE_LOG_INFO;
      else if (strcmp(level, "warning") == 0)
        lvl = LUMICE_LOG_WARNING;
      else if (strcmp(level, "error") == 0)
        lvl = LUMICE_LOG_ERROR;
      else if (strcmp(level, "off") == 0)
        lvl = LUMICE_LOG_OFF;
      core_log_level = lvl;
      gui_log_level = lvl;
    }
  }
  g_core_log_level = core_log_level;
  g_gui_log_level = gui_log_level;
  // argv is fully read; GuiTestTempPath() may now latch its directory.
  g_args_parsed = true;

  // Personal defaults: this binary's no-flag default is DISABLED (kTestHarnessUserConfigDefault),
  // unlike LumiceGUI's auto-detect. Every scenario reaches MakeNewDocumentState() through
  // ResetTestState() -> gui::DoNew(), so without this a reference-image comparison would depend on
  // whichever user_defaults.json the developer running it happens to have saved — green here, red
  // on the next machine, and only ever as a slightly-low PSNR. --user-config stays available for a
  // test that deliberately wants a controlled override directory.
  {
    const auto parsed = gui::ParseUserConfigArg(argc, argv);
    if (parsed.missing_value) {
      fprintf(stderr, "[DIAG] User config: '--user-config' given without a directory after it; ignoring that flag\n");
    }
    const gui::UserConfigSource source =
        gui::ResolveUserConfigSource(parsed.presence, gui::kTestHarnessUserConfigDefault);
    gui::SetUserConfigSourceForProcess(source, parsed.explicit_dir);
    // Report what was actually installed, never what the default is assumed to be. A red-state
    // probe that flipped kTestHarnessUserConfigDefault to kAutoDetect caught an earlier version of
    // this line still printing "disabled": the isolation was genuinely broken and the one
    // diagnostic a reader would consult was asserting the opposite.
    switch (source) {
      case gui::UserConfigSource::kExplicitDir:
        fprintf(stderr, "[DIAG] User config: explicit directory '%s' (--user-config)\n",
                parsed.explicit_dir.string().c_str());
        break;
      case gui::UserConfigSource::kDisabled:
        fprintf(stderr, "[DIAG] User config: disabled (isolated from this machine's saved defaults)\n");
        break;
      case gui::UserConfigSource::kAutoDetect:
        fprintf(stderr, "[DIAG] User config: AUTO-DETECT — reference comparisons are NOT isolated\n");
        break;
    }
  }

#ifdef _WIN32
  // Match real app's timer resolution (main.cpp:40).
  // Without this, cv_.wait_for() rounds up to 15.6ms ticks.
  timeBeginPeriod(1);
#endif

  // GLFW init
  glfwSetErrorCallback(gui::GlfwErrorCallback);
  if (!glfwInit()) {
    fprintf(stderr, "Failed to initialize GLFW\n");
    return 1;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  // Lock to non-Retina framebuffer on macOS so framebuffer size == window size
  // (1600x980) regardless of cold/warm start or visible/hidden state. Visual
  // regression tests (e.g. visual/left_panel) need deterministic
  // capture dimensions; without this hint, hidden windows may yield 400x912
  // on one run and 800x1824 on the next.
  glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
#endif
  if (!g_enable_visible) {
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);  // Hidden window mode
  }

  GLFWwindow* window =
      glfwCreateWindow(gui::kInitWindowWidth, gui::kInitWindowHeight, "LumiceGUITests", nullptr, nullptr);
  if (!window) {
    fprintf(stderr, "Failed to create GLFW window\n");
    glfwTerminate();
    return 1;
  }

  glfwSetWindowSizeCallback(window, gui::WindowSizeCallback);
  glfwMakeContextCurrent(window);
  glfwSwapInterval(g_enable_vsync ? 1 : 0);
  if (g_enable_visible) {
    fprintf(stderr, "[DIAG] Visible window mode enabled\n");
  }
  if (g_enable_vsync) {
    fprintf(stderr, "[DIAG] VSync mode enabled: swapInterval(1)\n");
  }
  if (g_enable_frame_limit) {
    fprintf(stderr, "[DIAG] Frame limit mode enabled: %dms target frame time (simulates VSync)\n",
            gui::kTargetFrameTimeMs);
  }
  if (g_enable_fixed_dt) {
    fprintf(stderr, "[DIAG] Fixed-dt mode enabled: dt=16.67ms injected per frame, frame-limit sleep skipped\n");
  }

  if (!gui::InitGLLoader()) {
    glfwDestroyWindow(window);
    glfwTerminate();
    return 1;
  }

  // ImGui setup
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.IniFilename = nullptr;

  // Pinned at 1.0 / 1.0, never read from the display: every reference image is a capture at the
  // 1x design basis, and the harness's window is created and compared at that size. The product
  // reads the monitor here (main.cpp); the harness deliberately does not.
  gui::ApplyUiScaleInputs(io, /*monitor_scale_x=*/1.0f, /*monitor_scale_y=*/1.0f);
  if (use_contrast_palette) {
    gui::ApplyContrastPaletteForTest(ImGui::GetStyle());
  }

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");
  // Clipboard stand-in, installed AFTER the GLFW backend has set its own so this one wins. The
  // hooks live on ImGuiPlatformIO since ImGui 1.91.1 — the legacy io.SetClipboardTextFn pair is
  // only consulted when the platform slot is still ImGui's own default, and GLFW's backend has
  // just filled that slot, so setting the io pair here would be a silent no-op. GetClipboardText
  // reads this string back, which is how a case asserts what a "Copy" put there.
  {
    ImGuiPlatformIO& platform_io = ImGui::GetPlatformIO();
    platform_io.Platform_SetClipboardTextFn = [](ImGuiContext* /*ctx*/, const char* text) {
      g_test_clipboard = text != nullptr ? text : "";
    };
    platform_io.Platform_GetClipboardTextFn = [](ImGuiContext* /*ctx*/) -> const char* {
      return g_test_clipboard.c_str();
    };
    platform_io.Platform_ClipboardUserData = nullptr;
  }

  // Initialize GUI state
  gui::g_state = gui::InitDefaultState();

  if (!gui::g_preview.Init()) {
    fprintf(stderr, "Failed to initialize picture renderers\n");
    return 1;
  }
  if (!gui::g_crystal_renderer.Init(256, 256)) {
    fprintf(stderr, "Failed to initialize crystal renderer\n");
    return 1;
  }
  if (!gui::g_thumbnail_cache.Init()) {
    fprintf(stderr, "Failed to initialize thumbnail cache\n");
    return 1;
  }
  gui::ResetCrystalViewToRepresentative();

  // Initialize ImGui log sink for --log-panel and set up core log callback.
  // Matches real app's main.cpp log initialization so RenderLogPanel has data to render.
  if (g_enable_log_panel) {
    gui::g_imgui_log_sink = std::make_shared<gui::ImGuiLogSink>();
    LUMICE_SetLogCallback([](LUMICE_LogLevel level, const char* /*name*/, const char* message) {
      if (gui::g_imgui_log_sink) {
        auto spd_level = static_cast<spdlog::level::level_enum>(level);
        gui::g_imgui_log_sink->ReceiveExternal(spd_level, message);
      }
    });
    fprintf(stderr, "[DIAG] Log panel enabled with ImGui sink\n");
  }

  if (g_dorun_delay_ms > 0) {
    fprintf(stderr, "[DIAG] DoRun delay: %dms injected after each DoRun (simulates environment lag)\n",
            g_dorun_delay_ms);
  }

  if (g_enable_main_loop_commit) {
    fprintf(stderr, "[DIAG] Main-loop-commit enabled: DoRun on main thread (matches real app)\n");
  }

  // Setup test engine
  ImGuiTestEngine* engine = ImGuiTestEngine_CreateContext();
  ImGuiTestEngineIO& test_io = ImGuiTestEngine_GetIO(engine);
  test_io.ConfigVerboseLevel = ImGuiTestVerboseLevel_Info;
  test_io.ConfigVerboseLevelOnError = ImGuiTestVerboseLevel_Debug;
  // Stream test engine diagnostics to stderr so failing tests surface their
  // IM_CHECK errors on the build log (default discards them).
  test_io.ConfigLogToTTY = true;
  test_io.ConfigRunSpeed = ImGuiTestRunSpeed_Fast;
  test_io.ConfigNoThrottle = true;
  // Fixed-dt mode: inject a deterministic 1/60s dt every frame (applied via
  // PostSwap's ConfigFixedDeltaTime path) instead of deriving dt from the real
  // frame clock. Paired with the skipped frame-limit sleep, correctness tests get
  // production-faithful 60fps frame-budget semantics at full wall-clock speed.
  if (g_enable_fixed_dt) {
    test_io.ConfigFixedDeltaTime = 1.0f / 60.0f;
  }
  // JUnit XML export (opt-in via --export-junit). ImGuiTestEngine_Export() runs
  // automatically at batch end / engine stop, so setting these fields suffices.
  if (g_export_junit_path != nullptr) {
    test_io.ExportResultsFilename = g_export_junit_path;
    test_io.ExportResultsFormat = ImGuiTestEngineExportFormat_JUnitXml;
  }

  ImGuiTestEngine_Start(engine, ImGui::GetCurrentContext());
  ImGuiTestEngine_InstallDefaultCrashHandler();

  // Register and queue all tests
  RegisterComponentTests(engine);
  RegisterInspectorTests(engine);
  RegisterExportPreviewTests(engine);
  RegisterScreenshotExportOptionsTests(engine);
  RegisterPreviewPixelTests(engine);
  RegisterPreviewTextureTests(engine);
  RegisterFullArchiveAcceptanceTests(engine);
  RegisterPreviewBackgroundTests(engine);
  RegisterPreviewGlobeBackFadeTests(engine);
  RegisterPreviewPrintModeTests(engine);
  RegisterContrastHeadroomNoticeTests(engine);
  RegisterPreviewDualFisheyeGatherTests(engine);
  RegisterBackgroundMainUiControlTests(engine);
  RegisterEntryManagementTests(engine);
  RegisterBackgroundOverlayTests(engine);
  RegisterBgColorPickerModeTests(engine);
  RegisterFileOpsTests(engine);
  RegisterDiagnosticsTests(engine);
  RegisterColorWindowTests(engine);
  RegisterFilterEditorTests(engine);
  RegisterEditModalTests(engine);
  RegisterSceneControlTests(engine);
  RegisterShellChromeTests(engine);
  RegisterLogPanelTests(engine);
  RegisterOverlayControlTests(engine);
  RegisterMarkerPanelTests(engine);
  RegisterLensBorderTests(engine);
  RegisterAngularDistCircleTests(engine);
  RegisterViewDistCircleTests(engine);
  RegisterAnnotationLineTrackingTests(engine);
  RegisterAnnotationLineSeamTests(engine);
  RegisterPreviewViewportTests(engine);
  RegisterPreviewDisplayModeControlTests(engine);
  RegisterPerfTests(engine);
  RegisterFaceNumberOverlayTests(engine);
  RegisterRunLifecycleTests(engine);
  RegisterConfigChangePreviewTests(engine);
  RegisterStatusBarTests(engine);
  RegisterPreviewAnimationTests(engine);
  RegisterCaptureHarnessTests(engine);
  RegisterSimE2eSmokeTests(engine);
  RegisterAnalyzeWorkspaceV2Tests(engine);
  RegisterDefaultsPanelTests(engine);
  RegisterDefaultsPanelLayoutTests(engine);
  RegisterConfigSummaryWindowTests(engine);
  RegisterConfigSummaryLayoutTests(engine);
  RegisterLensProjectionTests(engine);
  RegisterModalLayoutTests(engine);
  RegisterThemeCoverageTests(engine);
  RegisterBodyFontGlyphCoverageTests(engine);
  RegisterThemeScanTests(engine);
  RegisterExportParityTests(engine);
  RegisterPreviewExportParityTests(engine);
  RegisterLmcRoundtripParityTests(engine);
  // The fixed-dt clock contract's own legs: three green regressions (always registered, run in
  // the correctness pool) and deliberately-red probes that exist only when the --filter equals a
  // probe's full name, so no pool ever carries them. The contract TU's file header is the single
  // authority on the leg inventory. Definition in functional/test_fixed_dt_clock_contract.cpp.
  RegisterFixedDtClockContractTests(engine, test_filter, g_enable_fixed_dt);
  // In fixed-dt the engine's own watchdog must never fire: it consumes the INJECTED dt
  // (simulated time — 60 "seconds" ≈ 8 real ones at full speed), so any threshold a per-test
  // guard writes for the real-clock watchdog below would be re-consumed by the engine as sim
  // seconds and re-create the mis-kill at a larger budget. Queueing with RunFromGui disables
  // the engine's watchdog for every test — that flag's only semantic footprint in the engine
  // is the watchdog bypass (imgui_te_engine.cpp UpdateWatchdog early return) — which leaves the
  // threshold fields as a real-clock channel between the guards and the harness watchdog, with
  // the engine's 30/60 defaults as the baseline. Non-fixed-dt runs keep the engine's native
  // watchdog (its time base is already real) and queue without the flag.
  const ImGuiTestRunFlags queue_run_flags =
      g_enable_fixed_dt ? ImGuiTestRunFlags_RunFromGui : static_cast<ImGuiTestRunFlags>(0);
  bool selection_error = false;
  if (list_tests_path || run_tests_path) {
    // Keep registration and filter semantics in the engine. A manifest narrows that
    // selection by exact identity, never by constructing another substring filter.
    ImVector<ImGuiTest*> registered_tests;
    ImGuiTestEngine_GetTestList(engine, &registered_tests);
    std::set<std::string> requested;
    if (run_tests_path) {
      std::ifstream input(run_tests_path);
      std::string id;
      while (std::getline(input, id)) {
        if (id.empty() || !requested.insert(id).second) {
          selection_error = true;
        }
      }
      selection_error = selection_error || input.bad() || !input.eof() || requested.empty();
    }
    std::ofstream output;
    if (list_tests_path) {
      output.open(list_tests_path);
    }
    std::set<std::string> discovered;
    for (auto* test : registered_tests) {
      if (test->Group != ImGuiTestGroup_Tests || (test_filter && !ImGuiTestEngine_PassFilter(test, test_filter))) {
        continue;
      }
      const std::string id = std::string(test->Category) + "/" + test->Name;
      if (!discovered.insert(id).second || id.find_first_of("\r\n") != std::string::npos) {
        selection_error = true;
      }
      if (list_tests_path) {
        output << id << '\n';
      } else if (requested.erase(id)) {
        ImGuiTestEngine_QueueTest(engine, test, queue_run_flags);
      }
    }
    if (list_tests_path) {
      output.close();
      selection_error = selection_error || !output || discovered.empty();
    }
    selection_error = selection_error || !requested.empty();
    if (selection_error) {
      fprintf(stderr, "[GUI Tests] invalid or incomplete test manifest\n");
    }
  } else {
    ImGuiTestEngine_QueueTests(engine, ImGuiTestGroup_Tests, test_filter, queue_run_flags);
  }

  // Main loop — runs until all tests complete
  bool window_size_reply_pending = false;
  // Names whoever last moved the shared window, for the case-entry audit's leak line below; both
  // geometry-mutation throat points in this loop record through it before mutating. Category/Name
  // are static literals owned by the registered test; between tests the tag degrades to
  // "startup", which carries the mechanism string — enough for one grep.
  const auto record_mutator = [engine](const char* mechanism, ...) {
    char detail[128];
    va_list args;
    va_start(args, mechanism);
    vsnprintf(detail, sizeof(detail), mechanism, args);
    va_end(args);
    const ImGuiTest* running = engine->TestContext != nullptr ? engine->TestContext->Test : nullptr;
    if (running == nullptr || running->Category == nullptr || running->Name == nullptr) {
      snprintf(g_window_basis_audit.last_mutator, sizeof(g_window_basis_audit.last_mutator), "startup (%s)", detail);
    } else {
      snprintf(g_window_basis_audit.last_mutator, sizeof(g_window_basis_audit.last_mutator), "%s/%s (%s)",
               running->Category, running->Name, detail);
    }
  };
  while (!list_tests_path && !selection_error) {
    glfwPollEvents();
    gui::FinishWindowEventPoll();
    if (window_size_reply_pending) {
      glfwGetWindowSize(window, &g_window_size_test.width, &g_window_size_test.height);
      const auto limits = gui::GetCurrentWindowGeometryConstraints(window, gui::CurrentUiScale());
      g_window_size_test.min_width = limits.min_w;
      g_window_size_test.min_height = limits.min_h;
      g_window_size_test.max_width = limits.max_w;
      g_window_size_test.max_height = limits.max_h;
      g_window_size_test.done.store(true);
      window_size_reply_pending = false;
    }
    gui::SyncFromPoller();  // Sync server data for perf tests (no-op when g_server is null)

    // Case-entry window-basis audit (see WindowBasisAudit in test_gui_shared.hpp). Serviced once
    // per ResetTestState() request, ahead of the handshake service below so the audit's restore
    // can never overwrite a resize the same iteration's handshake applies, and before every
    // capture hook this frame could serve. A restore only fires when a leak exists, so
    // steady-state runs inject no resize events between ResetTestState()'s
    // ResetWindowResizeEvents() and the case body.
    if (g_window_basis_audit.requested.exchange(false)) {
      int basis_w = 0;
      int basis_h = 0;
      glfwGetWindowSize(window, &basis_w, &basis_h);
      if (basis_w != gui::kInitWindowWidth || basis_h != gui::kInitWindowHeight) {
        g_window_basis_audit.leaks_seen++;
        fprintf(stderr,
                "[window-basis-leak] case entry found the shared window at %dx%d (basis %dx%d); last geometry "
                "mutator: %s — restoring\n",
                basis_w, basis_h, gui::kInitWindowWidth, gui::kInitWindowHeight, g_window_basis_audit.last_mutator);
        glfwSetWindowSize(window, gui::kInitWindowWidth, gui::kInitWindowHeight);
      }
    }

    if (g_window_size_test.requested.exchange(false)) {
      record_mutator("window_size_test handshake (apply_aspect=%d, target %dx%d)",
                     g_window_size_test.apply_aspect ? 1 : 0, g_window_size_test.width, g_window_size_test.height);
      if (g_window_size_test.apply_aspect) {
        gui::ApplyAspectRatio(window, gui::g_state.aspect_preset, gui::g_state.aspect_portrait);
      } else {
        if (g_window_size_test.adjusted_async_resize) {
          // Inject an asynchronous transaction, optionally its target callback, then let the real
          // GLFW adjustment below deliver the final actual size through the product callback.
          gui::BeginProgrammaticWindowResize(/*resize_expected=*/true);
          gui::EndProgrammaticWindowResize();
          if (g_window_size_test.report_target_first) {
            gui::WindowSizeCallback(window, g_window_size_test.width + 64, g_window_size_test.height + 32);
            g_window_size_test.report_target_first = false;
          }
          g_window_size_test.adjusted_async_resize = false;
        }
        glfwSetWindowSize(window, g_window_size_test.width, g_window_size_test.height);
      }
      if (g_window_size_test.content_scale_change) {
        // Reproduce GLFW's Win32 size-before-content-scale order on the owning thread.
        gui::NotifyWindowContentScaleChanged();
      }
      window_size_reply_pending = true;
    }

    // The same frame-boundary rebuild the product runs: Settings tests exercise atlas/style,
    // window geometry and active aspect reconciliation rather than stopping at the dirty flag.
    if (gui::g_ui_scale_dirty) {
      int rebuild_w = 0;
      int rebuild_h = 0;
      glfwGetWindowSize(window, &rebuild_w, &rebuild_h);
      if (gui::RebuildForUiScale(window, io, /*monitor_scale_x=*/1.0f, /*monitor_scale_y=*/1.0f) &&
          use_contrast_palette) {
        // This harness-only palette is deliberately applied after the product language, at startup
        // and after every runtime rebuild, so a scale case cannot change later contrast snapshots.
        gui::ApplyContrastPaletteForTest(ImGui::GetStyle());
      }
      int rebuilt_w = 0;
      int rebuilt_h = 0;
      glfwGetWindowSize(window, &rebuilt_w, &rebuilt_h);
      if (rebuilt_w != rebuild_w || rebuilt_h != rebuild_h) {
        record_mutator("ui-scale rebuild (multiplier=%.2f)", static_cast<double>(gui::g_ui_scale_multiplier));
      }
    }

    // Auto-commit on main thread (matches real app's main.cpp:284-301).
    // When enabled, DoRun() blocks the main loop just like in the real app,
    // so VSync frame budget effects are faithfully reproduced.
    // ⚠️ MIRROR of src/gui/main.cpp:284-301 — if that throttle/accounting block
    // changes (dirty-clear timing, restart counting, DoRun return-value handling),
    // MIRROR the change here. task-metal-gui-commit-backpressure §4 Step 4.
    if (g_enable_main_loop_commit && gui::g_server) {
      static auto last_commit = std::chrono::steady_clock::now();
      if (gui::g_state.dirty) {
        auto ss = gui::g_state.sim_state;
        // Mirrors main.cpp: only auto-commit while simulating (kDone&&dirty reconciles to kModified).
        if (ss == gui::GuiState::SimState::kSimulating) {
          auto now = std::chrono::steady_clock::now();
          auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_commit).count();
          if (elapsed >= gui::kCommitIntervalMs) {
            // task-metal-gui-commit-backpressure: only account/clear-dirty when DoRun
            // actually pushed the commit. When the backpressure gate defers (Metal
            // first batch not landed), DoRun returns false; a false-return path must
            // NOT count as a restart nor accumulate stats[0].sim_ray_num (the sim
            // never restarted, so its counter is still growing under the previous
            // epoch — double-counting would appear as inflated cumulative rays).
            // `last_commit` always advances so the 70ms cadence check is unchanged.
            LUMICE_StatsResult stats{};
            {
              lumice::test::ScopedResultFrame frame(gui::g_server);
              LUMICE_FrameGetStats(frame.get(), &stats);
            }
            unsigned long snapshot_rays = stats.sim_ray_num;

            bool committed = gui::DoRun(/*user_initiated=*/false);
            if (committed) {
              g_main_loop_cumulative_rays += snapshot_rays;
              g_main_loop_restart_count++;
              gui::g_state.dirty = false;
            }
            if (g_dorun_delay_ms > 0) {
              std::this_thread::sleep_for(std::chrono::milliseconds(g_dorun_delay_ms));
            }
            last_commit = now;
          }
        }
      }
    }

    if (glfwWindowShouldClose(window)) {
      if (ImGuiTestEngine_TryAbortEngine(engine)) {
        break;
      }
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (g_frame_observer.before_new_frame)
      g_frame_observer.before_new_frame();
    ImGui::NewFrame();

    // Render GUI panels (needed for test engine to find widgets)
    // Must match src/gui/main.cpp main loop render calls
    int win_w = 0;
    int win_h = 0;
    glfwGetWindowSize(window, &win_w, &win_h);
    auto layout_width = static_cast<float>(win_w);
    auto layout_height = static_cast<float>(win_h);

    gui::RenderTopBar(layout_width);
    // One implementation with the app's frame loop (main.cpp): the Render-mode trio or the
    // Analyze workspace's four columns, by GuiState::workspace.
    gui::RenderWorkspacePanels(window, layout_width, layout_height);
    if (g_enable_log_panel) {
      gui::RenderLogPanel(layout_width, layout_height);
    }
    // task-345.5: Colors window was previously never rendered by the harness
    // main loop, leaving its ImGui-level widgets (including new tooltips) zero-
    // covered. Adding it here mirrors src/gui/main.cpp:346. RenderColorWindow
    // early-returns when color_window_open is false, so cost for existing
    // tests is negligible.
    gui::RenderColorWindow(gui::g_state, gui::g_server);
    // (The Raypath Analysis floating window is retired: its sections are the Analyze workspace's
    // share-list region, drawn through RenderWorkspacePanels above.)
    // The Summary window, mirrored from src/gui/main.cpp like the Colors window above; a no-op
    // while config_summary_window_open is false.
    gui::RenderConfigSummaryWindow(gui::g_state);
    gui::RenderAnalyzeInspectorWindow(gui::g_state);
    gui::RenderStatusBar(layout_width, layout_height);
    // Intentional deviation from plan (which suggested nullptr): the test
    // harness owns a real GLFW window (hidden in CI), so passing it yields
    // a realistic monitor-aware size clamp when a display server is present.
    // In fully headless CI `glfwGetMonitors` returns 0 → helper returns false
    // → caller falls back to FLT_MAX, matching the plan-intended behavior.
    gui::RenderEditModals(gui::g_state, window);
    gui::RenderSpectrumModal(gui::g_state);
    gui::RenderUnsavedPopup(window);
    // task-cleanup-hardening code-review-01 M1: RenderSaveModifiedPopup was
    // added to src/gui/main.cpp's frame loop (AC4) but never mirrored here,
    // so its widgets (Run first / Save anyway / Cancel) were unreachable by
    // any UI-driven gui_test — the existing p2_modal AC4 tests could only
    // exercise DoSave()/PerformSave() directly. Mirrors main.cpp:352.
    gui::RenderSaveModifiedPopup(window);
    // Same omission, found again from the other end: the generic warning modal was in the
    // product's frame loop and not in this one, so the only proposition about it that gui_test
    // could state was about a flag.
    gui::RenderGuiWarningPopup();
    // Its import-specific sibling, absent here for the same reason and added with the rewrite of
    // the suites that queue one. Two things make that safe now. The message it opens on is a
    // file-scope string in app_panels.cpp, and ResetTestState() clears it, so an import performed
    // by one case cannot open a modal in the middle of the next one. What a reset cannot close is
    // a modal already on screen, so the case that opens this one dismisses it through its own OK
    // button — an open modal swallows every subsequent ItemClick in the process.
    gui::RenderLoadNoticePopup();
    // The export-overwrite prompt, mirrored here from the same block of src/gui/main.cpp. A
    // confirmation modal that only the product's loop renders is a confirmation no test can drive
    // — and "the prompt never appeared, so the export silently did not happen" is precisely the
    // failure mode it exists to prevent, so it has to be reachable from here.
    gui::RenderExportOverwriteConfirmPopup();
    gui::RenderScreenshotExportOptionsPopup();
    // Mirrors src/gui/main.cpp's diagnostics popups for the same reason as the
    // two above: an export prompt only the product renders cannot be driven.
    gui::RenderDiagnosticsExportPopup();
    gui::RenderDiagnosticsOverwriteConfirmPopup();
    // The saved notice, same mirror: the full-chain case's last assertion is
    // that the user who just chose a location sees the outcome and the path.
    gui::RenderDiagnosticsSavedPopup();
    // Mirrors src/gui/main.cpp: a Render*Panel that only the production loop calls is
    // unreachable for every gui_test ("Unable to locate item"), a failure this repo has
    // already paid for twice.
    gui::RenderDefaultsPanel(gui::g_state);

    // Field-tier effect reconcile at frame TAIL — mirrors src/gui/main.cpp M6 placement so widget
    // edits driven by ImGuiTestEngine land in state.dirty within the same frame (rather than one
    // frame late as they would if this were folded into SyncFromPoller). Required for AC2
    // same-frame regression coverage.
    gui::ApplyGuiEffects(gui::g_state, gui::g_server, gui::ReconcileGuiEffects(gui::g_state));

    ImGui::Render();

    int display_w = 0;
    int display_h = 0;
    glfwGetFramebufferSize(window, &display_w, &display_h);
    // Viewport/clear, the preview render+blit, and ImGui's draw-data submission run through the
    // production function (src/gui/export_fbo_renderer.cpp) rather than through a copy of it here.
    // That is the point: this harness is where the on-screen reference-image groups and every
    // full-frame capture get their pixels, so any divergence from the app's own frame loop would
    // mean testing a frame loop the app does not have — and a copy kept in step by a comment is
    // exactly how the preview call once ended up in only one of the two.
    gui::RunSharedFrameRenderPass(display_w, display_h);

    // Left-panel default-framebuffer capture hook (task-left-panel-visual-regression).
    // Must run AFTER ImGui_ImplOpenGL3_RenderDrawData and BEFORE glfwSwapBuffers,
    // per ReadbackGlRegionToRgba contract for default-framebuffer capture.
    //
    // Rect formula stays in sync with RenderLeftPanel's SetNextWindowPos/Size
    // (src/gui/app_panels.cpp). Modifying left-panel geometry requires updating
    // this block too. Retina scale is resolved at runtime via GLFW and validated
    // by IM_CHECK_EQ(ref_w, capture.width) in the test.
    if (g_left_panel_capture.requested.exchange(false)) {
      int fb_w = 0;
      int fb_h = 0;
      glfwGetFramebufferSize(window, &fb_w, &fb_h);
      int win_w2 = 0;
      int win_h2 = 0;
      glfwGetWindowSize(window, &win_w2, &win_h2);
      // Locals intentionally non-const: project's clang-tidy ConstantCase=CamelCase+k
      // would force kSx/kRx etc. which is worse for short runtime-computed values.
      float sx = win_w2 > 0 ? static_cast<float>(fb_w) / static_cast<float>(win_w2) : 1.0f;
      float sy = win_h2 > 0 ? static_cast<float>(fb_h) / static_cast<float>(win_h2) : 1.0f;
      int rx = 0;
      int ry = static_cast<int>(gui::kStatusBarHeight * sy);
      int rw = static_cast<int>(gui::kLeftPanelWidth * sx);
      int rh = fb_h - static_cast<int>((gui::kTopBarHeight + gui::kStatusBarHeight) * sy);
      if (lumice::gui::ReadbackGlRegionToRgba(rx, ry, rw, rh, g_left_panel_capture.pixels)) {
        g_left_panel_capture.width = rw;
        g_left_panel_capture.height = rh;
        g_left_panel_capture.done.store(true);
      } else {
        // fprintf matches diagnostic style used elsewhere in this file
        // (glfwInit failure, DIAG messages); not a log-framework path.
        fprintf(stderr, "[LeftPanelCapture] ReadbackGlRegionToRgba failed (rx=%d ry=%d rw=%d rh=%d fb=%dx%d)\n", rx, ry,
                rw, rh, fb_w, fb_h);
      }
    }

    // Generic default-framebuffer capture hook (whole frame or caller-selected rect).
    // Same timing contract as the left-panel hook above: AFTER RenderDrawData, BEFORE
    // glfwSwapBuffers. Unlike that hook, the rectangle comes from the requesting test
    // (see FullFrameCaptureState), so no panel geometry is hard-coded here.
    if (g_fullframe_capture.requested.exchange(false)) {
      int fb_w = 0;
      int fb_h = 0;
      glfwGetFramebufferSize(window, &fb_w, &fb_h);
      // Locals intentionally non-const: matches the left-panel hook's rationale
      // (project clang-tidy would force kRx/kRy naming on const locals).
      int rx = g_fullframe_capture.rect_x;
      int ry = g_fullframe_capture.rect_y;
      int rw = g_fullframe_capture.rect_w;
      int rh = g_fullframe_capture.rect_h;
      if (rw <= 0 || rh <= 0) {
        rx = 0;
        ry = 0;
        rw = fb_w;
        rh = fb_h;
      }
      if (lumice::gui::ReadbackGlRegionToRgba(rx, ry, rw, rh, g_fullframe_capture.pixels)) {
        g_fullframe_capture.width = rw;
        g_fullframe_capture.height = rh;
        g_fullframe_capture.done.store(true);
      } else {
        fprintf(stderr, "[FullFrameCapture] ReadbackGlRegionToRgba failed (rx=%d ry=%d rw=%d rh=%d fb=%dx%d)\n", rx, ry,
                rw, rh, fb_w, fb_h);
      }
    }

    // Auto-EV preview export hook (task-visual-regression).
    // ExportPreviewPng renders to a separate off-screen FBO, so placement here
    // (after RenderDrawData, before SwapBuffers) is safe — no default-framebuffer
    // dependency unlike the left-panel capture above.
    if (g_auto_ev_export.requested.exchange(false)) {
      g_auto_ev_export.result =
          gui::ExportPreviewPng(g_auto_ev_export.export_path, gui::g_preview, g_auto_ev_export.custom_vp);
      g_auto_ev_export.done.store(true);
    }

    if (g_frame_observer.before_swap)
      g_frame_observer.before_swap();
    glfwSwapBuffers(window);
    if (g_frame_observer.after_swap)
      g_frame_observer.after_swap();

    ImGuiTestEngine_PostSwap(engine);

    // Fixed-dt clock contract: the harness real-clock watchdog takes over the engine's
    // (RunFromGui-bypassed) simulated-time protection for this mode. See FixedDtWatchdog above.
    if (g_enable_fixed_dt) {
      g_fixed_dt_watchdog.Tick(engine, test_io);
    }

    // Fallback frame rate limit (same as main.cpp) — simulates VSync timing without needing a real display
    if (g_enable_frame_limit) {
      static auto frame_start = std::chrono::steady_clock::now();
      auto frame_end = std::chrono::steady_clock::now();
      auto frame_ms = std::chrono::duration_cast<std::chrono::milliseconds>(frame_end - frame_start).count();
      if (frame_ms < gui::kTargetFrameTimeMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(gui::kTargetFrameTimeMs - frame_ms));
      }
      frame_start = std::chrono::steady_clock::now();
    }

    // Exit when all tests are done
    if (!ImGuiTestEngine_IsTestQueueEmpty(engine)) {
      continue;
    }
    if (!test_io.IsRunningTests) {
      break;
    }
  }

  // Get results
  ImGuiTestEngine_PrintResultSummary(engine);
  int count_tested = 0;
  int count_success = 0;
  ImGuiTestEngine_GetResult(engine, count_tested, count_success);
  fprintf(stderr, "[GUI Tests] %d/%d tests passed\n", count_success, count_tested);

  // Cleanup
  // Stop the background poller before global static destructors run, mirroring the real app's exit
  // teardown (src/gui/main.cpp:413-414). The M6 frame-tail ApplyGuiEffects can leave the poller
  // RUNNING (display-push WakeForRefresh) after the final test; without an explicit Stop() here the
  // static g_server_poller dtor's worker-join hangs at process exit — gui_test runs every test,
  // prints the summary, then never returns.
  gui::JoinPendingStop();
  gui::ResetAnalyzeWorkspace(false);
  gui::g_server_poller.Stop();

  ImGuiTestEngine_Stop(engine);

  gui::g_thumbnail_cache.Destroy();
  gui::g_crystal_renderer.Destroy();
  gui::g_preview.Destroy();
  gui::DestroyPreviewFrameFbo();

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGuiTestEngine_DestroyContext(engine);
  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();

#ifdef _WIN32
  timeEndPeriod(1);
#endif
  // A window-basis leak is a run-level red, deliberately: the per-case results already passed
  // because the audit restored the geometry before any capture read it, so the only place left
  // to fail the run is here. Note this also stops a regen driver's full-suite run — that is the
  // intended order (fix the leak first, then reshoot), not a regen malfunction.
  return (!selection_error && count_tested == count_success && g_window_basis_audit.leaks_seen == 0) ? 0 : 1;
}
