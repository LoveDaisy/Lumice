// Real GL integration witnesses only. Session transitions, epoch fences, retention and
// exposure acknowledgement are tested headlessly with FakeEngineSession. The retained
// matrices exercise driver errors, actual texel parity, recovery storage and file/server glue.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gui/export_fbo_renderer.hpp"
#include "gui/gl_common.h"
#include "gui/gui_state.hpp"
#include "gui/preview_downgrade.hpp"
#include "support/gui_readiness.hpp"
#include "test_gui_shared.hpp"

// Local spellings for the run-driven cases (same shape as test_run_lifecycle.cpp's).
using SimState = gui::GuiState::SimState;
using RunIntent = gui::RunIntent;

namespace {

// Hand `pixels` to the renderer and return once the upload has landed.
void UploadAndWait(ImGuiTestContext* ctx, const std::vector<unsigned char>& pixels, int w, int h) {
  g_capture.Reset();
  g_capture.pixels = pixels;
  g_capture.width = w;
  g_capture.height = h;
  g_capture.capture_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_capture.capture_done);
}

// The fault-injection workbench: one GuiFunc that services hook installs, hook clears, uint8
// uploads and XYZ uploads on the main thread, each behind a request/ack pair the TestFunc drives
// through Yield()s — the same shape ScreenshotCapture uses, because the same boundary applies
// (TestFunc is the coroutine, GuiFunc holds the GL context). The hook routes through
// PreviewRenderer::SetUploadFaultHookForTest, whose contract is that a forced failure takes the
// SAME production failure branch the real GL error would take.
struct FaultUploadRequest {
  std::atomic<bool> hook_requested{ false };
  std::atomic<int> hook_stage{ 0 };     // UploadResult::Stage value to force-fail
  std::atomic<int> hook_gl_error{ 0 };  // GLenum the hook synthesizes at that stage
  std::atomic<bool> hook_installed{ false };
  std::atomic<bool> hook_clear_requested{ false };
  std::atomic<bool> hook_cleared{ false };
  std::atomic<bool> upload8_requested{ false };
  std::atomic<bool> upload8_done{ false };
  std::atomic<bool> uploadxyz_requested{ false };
  std::atomic<bool> uploadxyz_done{ false };
  std::atomic<bool> uploadnstaging_requested{ false };
  std::atomic<bool> uploadnstaging_done{ false };
  std::atomic<bool> uploadhalf_requested{ false };
  std::atomic<bool> uploadhalf_done{ false };
  std::atomic<bool> uploadhalfnstaging_requested{ false };
  std::atomic<bool> uploadhalfnstaging_done{ false };
  std::atomic<bool> strip_rows_requested{ false };
  std::atomic<bool> strip_rows_done{ false };
  int strip_rows_value = 0;
  bool dirty_unpack = false;
  gui::UploadResult uploadhalf_result;
  gui::UploadResult uploadhalfnstaging_result;
  const std::vector<uint16_t>* half = nullptr;
  float half_scale = 1.0f;
  std::atomic<bool> bg_requested{ false };
  std::atomic<bool> bg_done{ false };
  std::atomic<bool> custom_hook_requested{ false };
  std::atomic<bool> custom_hook_installed{ false };
  std::atomic<bool> init_probe_requested{ false };
  std::atomic<bool> init_probe_done{ false };
  bool init_probe_result = false;
  bool init_probe_upload_ok = false;
  bool init_probe_has_texture = false;
  std::atomic<bool> retry_requested{ false };
  std::atomic<bool> retry_done{ false };
  // Captured INSIDE the retry request, on the main thread, before the next SyncFromPoller runs:
  // what the retry committed is observable here without a normal sync being able to re-fire the
  // mode-change branch and correct the record first.
  std::atomic<int> retry_snap_tex_mode{ -1 };
  std::atomic<int> retry_snap_as_composite{ -1 };
  std::atomic<unsigned long long> retry_snap_upload_count{ 0 };
  std::atomic<int> retry_snap_show_composite{ -1 };
  std::atomic<int> retry_snap_display_mode{ -1 };
  std::atomic<bool> dfe_requested{ false };  // dual-fisheye equal-area export (no-dialog seam)
  std::atomic<bool> dfe_done{ false };
  bool dfe_result = false;
  std::string dfe_path;
  // Captured INSIDE the export request, on the main thread, before the next SyncFromPoller can
  // run: what the target-OOM rebuild committed is observable here without a normal sync being
  // able to re-fire the mode-change branch first (same shape as retry_snap_*).
  std::atomic<int> dfe_snap_tex_mode{ -1 };
  std::atomic<int> dfe_snap_as_composite{ -1 };
  std::atomic<int> dfe_snap_notice_kind{ -1 };
  std::atomic<unsigned long long> dfe_snap_serial{ 0 };
  std::atomic<unsigned long long> dfe_snap_upload_count{ 0 };
  std::atomic<bool> equi_requested{ false };  // equirectangular export (no-dialog seam)
  std::atomic<bool> equi_done{ false };
  bool equi_result = false;
  std::string equi_path;
  std::atomic<bool> storage_fault_requested{ false };  // RGBA8 target-allocation fault (main thread)
  std::atomic<bool> storage_fault_done{ false };
  int storage_fault_count = 0;
  gui::UploadResult upload8_result;
  gui::UploadResult uploadxyz_result;
  const std::vector<unsigned char>* srgb = nullptr;
  const std::vector<float>* xyz = nullptr;
  std::vector<unsigned char> bg_pixels;
  int bg_width = 0;
  int bg_height = 0;
  int width = 0;
  int height = 0;

  void Reset() {
    hook_requested = false;
    hook_stage = 0;
    hook_gl_error = 0;
    hook_installed = false;
    hook_clear_requested = false;
    hook_cleared = false;
    upload8_requested = false;
    upload8_done = false;
    dirty_unpack = false;
    uploadxyz_requested = false;
    uploadxyz_done = false;
    uploadnstaging_requested = false;
    uploadnstaging_done = false;
    uploadhalf_requested = false;
    uploadhalf_done = false;
    uploadhalfnstaging_requested = false;
    uploadhalfnstaging_done = false;
    strip_rows_requested = false;
    strip_rows_done = false;
    strip_rows_value = 0;
    bg_requested = false;
    bg_done = false;
    custom_hook_requested = false;
    custom_hook_installed = false;
    init_probe_requested = false;
    init_probe_done = false;
    init_probe_result = false;
    init_probe_upload_ok = false;
    init_probe_has_texture = false;
    retry_requested = false;
    retry_done = false;
    retry_snap_tex_mode = -1;
    retry_snap_as_composite = -1;
    retry_snap_upload_count = 0;
    retry_snap_show_composite = -1;
    retry_snap_display_mode = -1;
    dfe_requested = false;
    dfe_done = false;
    dfe_result = false;
    dfe_path.clear();
    dfe_snap_tex_mode = -1;
    dfe_snap_as_composite = -1;
    dfe_snap_notice_kind = -1;
    dfe_snap_serial = 0;
    dfe_snap_upload_count = 0;
    equi_requested = false;
    equi_done = false;
    equi_result = false;
    equi_path.clear();
    storage_fault_requested = false;
    storage_fault_done = false;
    storage_fault_count = 0;
    srgb = nullptr;
    xyz = nullptr;
    bg_pixels.clear();
    bg_width = 0;
    bg_height = 0;
    width = 0;
    height = 0;
  }
};

FaultUploadRequest g_fault;

// The custom hook's factory slot: TestFunc fills it BEFORE raising custom_hook_requested, the
// GuiFunc (main thread) installs it. The function object itself EXECUTES on the main thread like
// every hook — side effects it makes on GL or on plain captured counters are main-thread facts;
// counters a TestFunc later reads are atomics for that reason only.
std::function<int(gui::UploadResult::Stage)> g_custom_hook;

// DoOpen request channel, same shape as test_file_ops' baked-preview open: the open's GL upload
// branch must run on the render thread, so the TestFunc posts a path and the GuiFunc executes it.
bool g_open_requested = false;
bool g_open_done = false;
std::string g_open_path;

// Raw GLenum spellings for the synthesized errors. Kept numeric so this TU does not need the GL
// headers: GL_OUT_OF_MEMORY (0x0505), GL_INVALID_VALUE (0x0500). GL_WAIT_FAILED (0x911D) is a
// glClientWaitSync RETURN STATUS, not a driver error flag — the fence-wait witness leans on
// exactly that difference.
constexpr int kGlOutOfMemory = 0x0505;
constexpr int kGlInvalidValue = 0x0500;
constexpr int kGlWaitFailed = 0x911D;

void FaultUploadGuiFunc(ImGuiTestContext* /*ctx*/) {
  if (g_fault.hook_requested && !g_fault.hook_installed) {
    const auto stage = static_cast<gui::UploadResult::Stage>(g_fault.hook_stage.load());
    const int err = g_fault.hook_gl_error.load();
    gui::g_preview.SetUploadFaultHookForTest(
        [stage, err](gui::UploadResult::Stage s) -> int { return s == stage ? err : 0; });
    g_fault.hook_installed = true;
  }
  if (g_fault.custom_hook_requested && !g_fault.custom_hook_installed) {
    gui::g_preview.SetUploadFaultHookForTest(g_custom_hook);
    g_fault.custom_hook_installed = true;
  }
  if (g_fault.init_probe_requested && !g_fault.init_probe_done) {
    // A THROWAWAY renderer: Init's partial-failure exits must leave a context the next Init can
    // build a fully working renderer in. Destroy runs on EVERY exit path while the main thread
    // still holds the context — a successful probe that skipped Destroy would leak its
    // programs/VAO/VBO/textures into the suite's shared context, the exact defect the witness
    // exists to reject.
    gui::PreviewRenderer probe;
    g_fault.init_probe_result = probe.Init();
    if (g_fault.init_probe_result) {
      static const float px[3] = { 0.25f, 0.5f, 0.75f };
      g_fault.init_probe_upload_ok = probe.UploadXyzTexture(px, 1, 1).ok;
      g_fault.init_probe_has_texture = probe.HasTexture();
    }
    probe.Destroy();
    g_fault.init_probe_done = true;
  }
  if (g_fault.hook_clear_requested && !g_fault.hook_cleared) {
    gui::g_preview.SetUploadFaultHookForTest(nullptr);
    g_fault.hook_cleared = true;
  }
  if (g_fault.retry_requested && !g_fault.retry_done) {
    gui::RetryPreviewUpload();
    g_fault.retry_snap_tex_mode = static_cast<int>(gui::g_preview.GetTextureMode());
    g_fault.retry_snap_as_composite = gui::g_state.last_uploaded_as_composite ? 1 : 0;
    g_fault.retry_snap_upload_count = gui::g_state.texture_upload_count;
    g_fault.retry_snap_show_composite = gui::g_state.show_composite_preview ? 1 : 0;
    g_fault.retry_snap_display_mode = gui::g_state.renderer.display_mode;
    g_fault.retry_done = true;
  }
  if (g_fault.dfe_requested && !g_fault.dfe_done) {
    g_fault.dfe_result = gui::ExportDualFisheyeEqualAreaPng(g_fault.dfe_path);
    // Captured before the handler returns: the next SyncFromPoller cannot have run yet, so the
    // commit snapshot below is what the export's rebuild left, not a later correction.
    g_fault.dfe_snap_tex_mode = static_cast<int>(gui::g_preview.GetTextureMode());
    g_fault.dfe_snap_as_composite = gui::g_state.last_uploaded_as_composite ? 1 : 0;
    g_fault.dfe_snap_notice_kind = gui::PreviewRecoveryNoticeKind();
    g_fault.dfe_snap_serial = gui::g_state.last_uploaded_texture_serial;
    g_fault.dfe_snap_upload_count = gui::g_state.texture_upload_count;
    g_fault.dfe_done = true;
  }
  if (g_fault.equi_requested && !g_fault.equi_done) {
    g_fault.equi_result = gui::ExportEquirectangularPng(g_fault.equi_path);
    g_fault.equi_done = true;
  }

  if (g_fault.storage_fault_requested && !g_fault.storage_fault_done) {
    gui::SetRgba8StorageFaultForTest(g_fault.storage_fault_count);
    g_fault.storage_fault_done = true;
  }
  if (g_fault.upload8_requested && !g_fault.upload8_done) {
    g_fault.upload8_result = gui::g_preview.UploadTexture(g_fault.srgb->data(), g_fault.width, g_fault.height);
    g_fault.upload8_done = true;
  }
  if (g_fault.uploadxyz_requested && !g_fault.uploadxyz_done) {
    if (g_fault.dirty_unpack) {
      glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
      glPixelStorei(GL_UNPACK_ROW_LENGTH, g_fault.width + 3);
      glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
      glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
      glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    }
    g_fault.uploadxyz_result = gui::g_preview.UploadXyzTexture(g_fault.xyz->data(), g_fault.width, g_fault.height);
    g_fault.uploadxyz_done = true;
  }
  if (g_fault.uploadnstaging_requested && !g_fault.uploadnstaging_done) {
    if (g_fault.dirty_unpack) {
      glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
      glPixelStorei(GL_UNPACK_ROW_LENGTH, g_fault.width + 3);
      glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
      glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
      glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    }
    g_fault.uploadxyz_result =
        gui::g_preview.UploadXyzTextureNoStaging(g_fault.xyz->data(), g_fault.width, g_fault.height);
    g_fault.uploadnstaging_done = true;
  }
  if (g_fault.uploadhalf_requested && !g_fault.uploadhalf_done) {
    if (g_fault.dirty_unpack) {
      glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
      glPixelStorei(GL_UNPACK_ROW_LENGTH, g_fault.width + 3);
      glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
      glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
      glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    }
    g_fault.uploadhalf_result =
        gui::g_preview.UploadXyzHalfTexture(g_fault.half->data(), g_fault.width, g_fault.height, g_fault.half_scale);
    g_fault.uploadhalf_done = true;
  }
  if (g_fault.uploadhalfnstaging_requested && !g_fault.uploadhalfnstaging_done) {
    if (g_fault.dirty_unpack) {
      glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
      glPixelStorei(GL_UNPACK_ROW_LENGTH, g_fault.width + 3);
      glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
      glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
      glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    }
    g_fault.uploadhalfnstaging_result = gui::g_preview.UploadXyzHalfTextureNoStaging(
        g_fault.half->data(), g_fault.width, g_fault.height, g_fault.half_scale);
    g_fault.uploadhalfnstaging_done = true;
  }
  if (g_fault.strip_rows_requested && !g_fault.strip_rows_done) {
    gui::PreviewRenderer::SetXyzStripRowsForTest(g_fault.strip_rows_value);
    g_fault.strip_rows_done = true;
  }
  if (g_fault.bg_requested && !g_fault.bg_done) {
    gui::g_preview.UploadBgTexture(g_fault.bg_pixels.data(), g_fault.bg_width, g_fault.bg_height);
    g_fault.bg_done = true;
  }
  if (g_open_requested && !g_open_done) {
    gui::DoOpen(g_open_path);
    g_open_done = true;
  }
  if (g_capture.capture_requested && !g_capture.capture_done) {
    gui::g_preview.UploadTexture(g_capture.pixels.data(), g_capture.width, g_capture.height);
    g_capture.capture_done = true;
  }
}

// Drive the hook install (or clear) to completion. Every fault test starts here so a hook that a
// previously-aborted case left behind can never leak into this one.
void SetFaultAndWait(ImGuiTestContext* ctx, int stage, int gl_error) {
  g_fault.Reset();
  if (stage < 0) {
    // Negative stage means "clear the hook".
    g_fault.hook_clear_requested = true;
    ctx->Yield(2);
    IM_CHECK(g_fault.hook_cleared);
  } else {
    g_fault.hook_requested = true;
    g_fault.hook_stage = stage;
    g_fault.hook_gl_error = gl_error;
    ctx->Yield(2);
    IM_CHECK(g_fault.hook_installed);
  }
}

// Install a caller-built hook — the shape for witnesses that need more than one stage's
// synthesized return value: per-candidate counters, side effects on real GL state, or
// pass-after-N-fails ladders. The hook body runs on the main thread; anything it mutates that
// the TestFunc later reads is an atomic captured through the shared pointer.
void SetCustomHookAndWait(ImGuiTestContext* ctx, std::function<int(gui::UploadResult::Stage)> hook) {
  g_fault.Reset();
  g_custom_hook = std::move(hook);
  g_fault.custom_hook_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.custom_hook_installed);
}

// Arm (or clear) the RGBA8 target-allocation fault through the main-thread channel — the same
// boundary every GL-adjacent seam here crosses (the counter lives behind the export renderer's
// FBO creation and is consumed on the render thread).
void SetStorageFaultAndWait(ImGuiTestContext* ctx, int remaining_failures) {
  g_fault.Reset();
  if (remaining_failures > 0) {
    g_fault.storage_fault_count = remaining_failures;
    g_fault.storage_fault_requested = true;
    ctx->Yield(2);
    IM_CHECK(g_fault.storage_fault_done);
  }
}

// Drive the no-dialog equirectangular export body on the main thread (same shape as
// ExportDualFisheyeAndWait).
bool ExportEquirectAndWait(ImGuiTestContext* ctx, const std::string& path) {
  g_fault.equi_path = path;
  g_fault.equi_result = false;
  g_fault.equi_requested = true;
  g_fault.equi_done = false;
  for (int i = 0; i < 6 && !g_fault.equi_done.load(); ++i) {
    ctx->Yield(1);
  }
  return g_fault.equi_done && g_fault.equi_result;
}

// Run Init on a THROWAWAY renderer on the main thread and report what happened (Init result and,
// when it succeeded, whether the renderer then takes a verified upload).
struct InitProbeResult {
  bool ran = false;
  bool init_ok = false;
  bool upload_ok = false;
  bool has_texture = false;
};
InitProbeResult RunInitProbe(ImGuiTestContext* ctx) {
  g_fault.init_probe_requested = true;
  g_fault.init_probe_done = false;
  ctx->Yield(2);
  InitProbeResult out;
  out.ran = g_fault.init_probe_done;
  out.init_ok = g_fault.init_probe_result;
  out.upload_ok = g_fault.init_probe_upload_ok;
  out.has_texture = g_fault.init_probe_has_texture;
  return out;
}

// Drive one explicit retry through the production entry on the main thread (the ladder and the
// uploads it performs are GL work; the TestFunc coroutine must not touch them).
void RetryAndWait(ImGuiTestContext* ctx) {
  g_fault.retry_requested = true;
  g_fault.retry_done = false;
  ctx->Yield(2);
  IM_CHECK(g_fault.retry_done);
}

// Drive the no-dialog dual-fisheye export body on the main thread and report whether it wrote
// the file. Waits by bounded yield loop rather than IM_CHECK: this helper returns a value, and
// the check macro's failure path is a bare `return;`.
bool ExportDualFisheyeAndWait(ImGuiTestContext* ctx, const std::string& path) {
  g_fault.dfe_path = path;
  g_fault.dfe_result = false;
  g_fault.dfe_requested = true;
  g_fault.dfe_done = false;
  for (int i = 0; i < 6 && !g_fault.dfe_done.load(); ++i) {
    ctx->Yield(1);
  }
  return g_fault.dfe_done && g_fault.dfe_result;
}

// Write an XYZ-baked .lmc whose texture section carries `xyz` at `w`x`h` and whose metadata
// carries `meta`. The document state written alongside is whatever the current one holds — the
// readers of this file only assert on the texture section and its meta.
bool WriteXyzLmcFile(const std::string& path, const std::vector<float>& xyz, int w, int h,
                     const gui::XyzTextureMeta& meta) {
  gui::g_preview.UpdateCpuXyzTextureData(xyz.data(), w, h, meta);
  return gui::SaveLmcFile(path, gui::g_state, gui::g_preview, /*save_texture=*/true).status ==
         gui::ProjectSaveResult::kSaved;
}

// The whole live viewport capture as one byte buffer (RGBA, top-down), for cases that compare
// WHOLE frames rather than one centre pixel (the degraded-tier τ=0 round trip).
std::vector<unsigned char> CapturePreviewFullFrame(ImGuiTestContext* ctx) {
  const int vp_w = gui::g_preview_vp.vp_w;
  const int vp_h = gui::g_preview_vp.vp_h;
  if (!gui::g_preview_vp.active || vp_w <= 0 || vp_h <= 0) {
    return {};
  }
  g_fullframe_capture.Reset();
  g_fullframe_capture.rect_x = gui::g_preview_vp.vp_x;
  g_fullframe_capture.rect_y = gui::g_preview_vp.vp_y;
  g_fullframe_capture.rect_w = vp_w;
  g_fullframe_capture.rect_h = vp_h;
  g_fullframe_capture.requested.store(true);
  for (int i = 0; i < 4 && !g_fullframe_capture.done.load(); ++i) {
    ctx->Yield(1);
  }
  if (!g_fullframe_capture.done.load()) {
    return {};
  }
  return g_fullframe_capture.pixels;
}

// A hook that fails the FIRST `fail_count` calls of `stage` (with `gl_error`) and lets every
// later call through — the shape that drives a walk to a specific candidate: the first two
// kTexImage failures kill the two full-size tiers and the walk establishes the first prefiltered
// one. The counter is main-thread-only (the hook runs there); the atomic is for the TestFunc.
std::function<int(gui::UploadResult::Stage)> FailFirstNThenPass(gui::UploadResult::Stage stage, int fail_count,
                                                                int gl_error) {
  auto counter = std::make_shared<std::atomic<int>>(0);
  return [stage, fail_count, gl_error, counter](gui::UploadResult::Stage s) -> int {
    if (s != stage) {
      return 0;
    }
    return counter->fetch_add(1) < fail_count ? gl_error : 0;
  };
}

// Fail ONLY the Nth consult of `stage` (1-based) and let every other call through. The strip
// core consults per-strip stages once per strip, so "the Nth consult" names one strip of one
// attempt — the pin the mid-attempt failure witnesses need (a failure at strip 2 of 4 must see
// strips 0 and 1 already accepted, which fail-first-N would prevent by killing the attempt at
// strip 0). The counter is main-thread-only (the hook runs there); the atomic is for the TestFunc.
std::function<int(gui::UploadResult::Stage)> FailOnlyNthConsult(gui::UploadResult::Stage stage, int n, int gl_error) {
  auto counter = std::make_shared<std::atomic<int>>(0);
  return [stage, n, gl_error, counter](gui::UploadResult::Stage s) -> int {
    if (s != stage) {
      return 0;
    }
    return counter->fetch_add(1) + 1 == n ? gl_error : 0;
  };
}

// The smallest scene that still produces a real frame, at a chosen simulation resolution index
// (0 = 512x256 all-sky) and a finite budget, for the cases that must drive SyncFromPoller
// through a real run. `millions` is dyadic so the ray count is exact.
void SeedFiniteRun(float millions) {
  gui::g_state.sim.infinite = false;
  gui::g_state.sim.ray_num_millions = millions;
  gui::g_state.sim.max_hits = 8;
  gui::g_state.renderer.sim_resolution_index = 0;
}

// Live ray totals can reach the budget before the final render frame is materialized. After
// drain, acquire that final generation, then require the poller AND the upload cursor to catch
// up. Quiet frames (or a complete ray count on an older frame) are not a completion handshake.
bool AwaitConsumedTerminalPreview(ImGuiTestContext* ctx, unsigned long long expected_rays) {
  if (!lumice::test::AwaitGuiReady(ctx, [] {
        LUMICE_DrainResult drain{};
        return gui::g_state.sim_state == SimState::kDone && gui::g_state.run_intent == RunIntent::kRunCompleted &&
               LUMICE_GetDrainStatus(gui::g_server, &drain) == LUMICE_OK &&
               drain.current_epoch == gui::g_state.committed_epoch && drain.drained_epoch == drain.current_epoch;
      })) {
    return false;
  }
  LUMICE_ResultFrame* raw_frame = nullptr;
  if (LUMICE_AcquireResultFrame(gui::g_server, &raw_frame) != LUMICE_OK) {
    return false;
  }
  const std::unique_ptr<LUMICE_ResultFrame, decltype(&LUMICE_ReleaseResultFrame)> final_frame(
      raw_frame, LUMICE_ReleaseResultFrame);
  LUMICE_RawXyzResult final_xyz[2]{};
  if (LUMICE_FrameGetRawXyz(final_frame.get(), final_xyz, 1) != LUMICE_OK || final_xyz[0].xyz_buffer == nullptr) {
    return false;
  }
  return lumice::test::AwaitGuiReady(ctx, [&] {
    const auto snap = gui::g_server_poller.LoadSnapshot();
    if (!lumice::test::ConsumedPreviewPayload(snap, gui::g_state.committed_epoch,
                                              gui::g_state.last_uploaded_texture_serial, expected_rays) ||
        !snap->payload->frame) {
      return false;
    }
    LUMICE_RawXyzResult uploaded_xyz[2]{};
    return LUMICE_FrameGetRawXyz(snap->payload->frame.get(), uploaded_xyz, 1) == LUMICE_OK &&
           uploaded_xyz[0].snapshot_generation >= final_xyz[0].snapshot_generation;
  });
}

// Pump frames until `pred` holds or the wall-clock budget runs out (same contract as
// test_run_lifecycle.cpp's DriveUntil: --fixed-dt decouples frames from seconds, so only the
// clock bounds a hang).
template <typename Pred>
bool DriveUntil(ImGuiTestContext* ctx, Pred pred, int timeout_s) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout_s);
  while (!pred()) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    ctx->Yield();
  }
  return true;
}

// A color class whose ref matches every ray of the default document's only placement — the
// minimal raypath_color configuration that makes a real server produce composite payloads (same
// shape as the color-window suite's class factory).
gui::ColorClassRefConfig MakeColorMatchAllRef() {
  gui::ColorClassRefConfig ref;
  ref.layer_idx = 0;
  ref.crystal_pool_id = gui::g_state.layers[0].entries[0].crystal_id;
  ref.match_all = true;
  return ref;
}

gui::ColorClassConfig MakeColorMatchAllClass(float r, float g, float b, int z_order) {
  gui::ColorClassConfig cls;
  cls.color[0] = r;
  cls.color[1] = g;
  cls.color[2] = b;
  cls.visible = true;
  cls.solo = false;
  cls.z_order = z_order;
  cls.match.push_back(MakeColorMatchAllRef());
  return cls;
}

// A real server scope for the run-driven cases (same borrow-set as test_run_lifecycle.cpp's
// ScopedRunScene: the stop latch and the four epoch fields have no other owner, so the scope
// gives them back explicitly on every exit path).
struct ScopedRunServer {
  ScopedRunServer() {
    gui::JoinPendingStop();
    ResetTestState();
    gui::g_server = LUMICE_CreateServer();
    gui::ResetServerConstructionTrackers();
  }
  ~ScopedRunServer() {
    gui::g_server_poller.Stop();
    gui::JoinPendingStop();
    if (gui::g_server != nullptr) {
      LUMICE_StopServer(gui::g_server);
      LUMICE_DestroyServer(gui::g_server);
      gui::g_server = nullptr;
    }
    gui::ResetServerConstructionTrackers();
    gui::g_stop_inflight.store(false);
    gui::g_state.run_intent = RunIntent::kNone;
    gui::g_state.committed_epoch = 0;
    gui::g_state.display_epoch_floor = 0;
    gui::g_state.dirty = false;
  }
  ScopedRunServer(const ScopedRunServer&) = delete;
  ScopedRunServer& operator=(const ScopedRunServer&) = delete;
  bool ok() const { return gui::g_server != nullptr; }
};

// The XYZ float frame every fault case uploads: a coordinate pattern so two frames of the same
// size are still distinguishable by content, and small enough that the PBO double-buffer stays
// trivially exercised.
std::vector<float> XyzCoordinatePattern(int w, int h, int seed) {
  std::vector<float> tex(static_cast<size_t>(w) * h * 3);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const size_t idx = (static_cast<size_t>(y) * w + x) * 3;
      tex[idx + 0] = static_cast<float>((x * 7 + y * 3 + seed) % 251) / 251.0f;
      tex[idx + 1] = static_cast<float>((x * 11 + y * 5 + seed) % 241) / 241.0f;
      tex[idx + 2] = static_cast<float>(((x ^ y) * 13 + seed) % 239) / 239.0f;
    }
  }
  return tex;
}

// A solid RGB frame — every texel the same colour, so what the LENS does to the mapping is
// invisible and a screen capture's centre pixel names the texel directly.
std::vector<unsigned char> SolidPattern(int w, int h, unsigned char r, unsigned char g, unsigned char b) {
  std::vector<unsigned char> tex(static_cast<size_t>(w) * h * 3);
  for (size_t i = 0; i < tex.size(); i += 3) {
    tex[i + 0] = r;
    tex[i + 1] = g;
    tex[i + 2] = b;
  }
  return tex;
}

// Capture the LIVE preview viewport's pixels through the harness's full-frame hook (served by
// test_gui_main after the render pass — no per-test wiring), and return the centre pixel as
// {r,g,b}. Returns {0,0,0} with the capture failed flag set when the viewport is not active or
// the hook never completed.
struct CenterPixel {
  unsigned char r = 0;
  unsigned char g = 0;
  unsigned char b = 0;
  bool captured = false;
};

CenterPixel CapturePreviewCenterPixel(ImGuiTestContext* ctx) {
  CenterPixel out;
  const int vp_w = gui::g_preview_vp.vp_w;
  const int vp_h = gui::g_preview_vp.vp_h;
  if (!gui::g_preview_vp.active || vp_w <= 0 || vp_h <= 0) {
    return out;
  }
  g_fullframe_capture.Reset();
  g_fullframe_capture.rect_x = gui::g_preview_vp.vp_x;
  g_fullframe_capture.rect_y = gui::g_preview_vp.vp_y;
  g_fullframe_capture.rect_w = vp_w;
  g_fullframe_capture.rect_h = vp_h;
  g_fullframe_capture.requested.store(true);
  // ONE yield is the expectation: the request is consumed after this frame's render pass. The
  // loop bound is a safety net, not the mechanism (same contract as the annotation suite).
  for (int i = 0; i < 4 && !g_fullframe_capture.done.load(); ++i) {
    ctx->Yield(1);
  }
  if (!g_fullframe_capture.done.load()) {
    return out;
  }
  const int w = g_fullframe_capture.width;
  const int h = g_fullframe_capture.height;
  const size_t px = (static_cast<size_t>(h) / 2 * w + w / 2) * 4;
  if (g_fullframe_capture.pixels.size() < px + 4) {
    return out;
  }
  out.r = g_fullframe_capture.pixels[px + 0];
  out.g = g_fullframe_capture.pixels[px + 1];
  out.b = g_fullframe_capture.pixels[px + 2];
  out.captured = true;
  return out;
}

void UploadXyzAndWait(ImGuiTestContext* ctx, const std::vector<float>& xyz, int w, int h, bool dirty_unpack = false) {
  g_fault.Reset();
  g_fault.xyz = &xyz;
  g_fault.dirty_unpack = dirty_unpack;
  g_fault.width = w;
  g_fault.height = h;
  g_fault.uploadxyz_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.uploadxyz_done);
}

// The half-bits twin of UploadXyzAndWait: drives UploadXyzHalfTexture (staged) on the main
// thread through the shared request channel.
void UploadXyzHalfAndWait(ImGuiTestContext* ctx, const std::vector<uint16_t>& bits, float scale, int w, int h,
                          bool dirty_unpack = false) {
  g_fault.Reset();
  g_fault.dirty_unpack = dirty_unpack;
  g_fault.half = &bits;
  g_fault.half_scale = scale;
  g_fault.width = w;
  g_fault.height = h;
  g_fault.uploadhalf_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.uploadhalf_done);
}

// Same channel, for the client-memory half entry (recovery tier 1's representation).
void UploadXyzHalfNoStagingAndWait(ImGuiTestContext* ctx, const std::vector<uint16_t>& bits, float scale, int w, int h,
                                   bool dirty_unpack = false) {
  g_fault.Reset();
  g_fault.dirty_unpack = dirty_unpack;
  g_fault.half = &bits;
  g_fault.half_scale = scale;
  g_fault.width = w;
  g_fault.height = h;
  g_fault.uploadhalfnstaging_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.uploadhalfnstaging_done);
}

// Cap the strip staging's rows per strip through the main-thread channel (0 = the production
// size rule). Every case that raises the cap clears it on the way out — the seam is
// process-static, and a leaked cap would re-cut every later case's uploads.
void SetStripRowsAndWait(ImGuiTestContext* ctx, int max_rows) {
  g_fault.Reset();
  g_fault.strip_rows_value = max_rows;
  g_fault.strip_rows_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.strip_rows_done);
}

// The exposure premise the direct-upload pixel witnesses need: after a bare DoNew the GuiState
// carries snapshot_intensity 0, the relative-EV branch divides by it, and the shader's XYZ term
// multiplies by ZERO — every arm would compare an empty source contribution and a strip-row
// error could not turn the picture. Seeding intensity 2.0 with ev_auto 1.0 puts the applied
// intensity_scale at exactly 1.0 (2^(0+1)/2), so the ±1.0 coordinate patterns render inside the
// gamut with nothing saturating.
void SeedVisibleExposure() {
  gui::g_state.snapshot_intensity = 2.0f;
  gui::g_state.ev_auto = 1.0f;
}

// The premise check proper: the preview params the live frames render with must carry a POSITIVE
// scale, and the capture must actually carry the frame's content (a different pattern produces a
// different picture). Both arms of every pixel comparison below ride this.
void ExpectVisibleExposurePremise(ImGuiTestContext* ctx, const std::vector<float>& frame, int w, int h) {
  SeedVisibleExposure();
  UploadXyzAndWait(ctx, frame, w, h);
  IM_CHECK(g_fault.uploadxyz_result.ok);
  ctx->Yield(1);  // let the preview params recompute from the seeded state
  if (!(gui::g_preview_vp.params.exposure.intensity_scale > 0.0f)) {
    IM_ERRORF("%s",
              "premise: the rendered frame applies a non-zero exposure, or the captures below are empty of "
              "source");
  }
}

void UploadUint8ViaFaultAndWait(ImGuiTestContext* ctx, const std::vector<unsigned char>& srgb, int w, int h) {
  g_fault.Reset();
  g_fault.srgb = &srgb;
  g_fault.width = w;
  g_fault.height = h;
  g_fault.upload8_requested = true;
  ctx->Yield(2);
  IM_CHECK(g_fault.upload8_done);
}

// Yield until the open has executed or the budget is out; the flag is written by the render
// thread, so every check races a frame boundary the same way test_file_ops' helper does.
void YieldUntilOpenDone(ImGuiTestContext* ctx) {
  for (int i = 0; i < 50 && !g_open_done; ++i) {
    ctx->Yield(1);
  }
}

// A synthetic RGB frame whose value at every pixel is a function of its coordinates. The point is
// that no two pixels share a value pattern: a mirror that dropped a row, transposed the image, or
// wrote the first row everywhere would still be the right SIZE, and only per-pixel content says so.
std::vector<unsigned char> CoordinatePattern(int w, int h, int seed) {
  std::vector<unsigned char> tex(static_cast<size_t>(w) * h * 3);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const size_t idx = (static_cast<size_t>(y) * w + x) * 3;
      tex[idx + 0] = static_cast<unsigned char>((x * 7 + y * 3 + seed) % 256);
      tex[idx + 1] = static_cast<unsigned char>((x * 11 + y * 5 + seed) % 256);
      tex[idx + 2] = static_cast<unsigned char>(((x ^ y) * 13 + seed) % 256);
    }
  }
  return tex;
}

// Byte equality with a diagnostic that says how far off it was, since "not equal" on a quarter of a
// megabyte is not an answer anyone can act on. PSNR separates "one channel is swapped" (finite,
// low) from "the buffer is a different image entirely".
void ExpectSamePixels(const char* tag, const unsigned char* actual, const std::vector<unsigned char>& expected, int w,
                      int h) {
  const bool match = std::memcmp(actual, expected.data(), expected.size()) == 0;
  if (!match) {
    fprintf(stderr, "[preview_texture] %s: mismatch, PSNR = %.2f dB\n", tag,
            lumice::test::ComputePsnr(actual, expected.data(), w, h, 3));
  }
  IM_CHECK(match);
}

}  // namespace

void RegisterPreviewTextureTests(ImGuiTestEngine* engine) {
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "upload_fault_matrix_preserves_source_and_recovers");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      using Stage = gui::UploadResult::Stage;
      struct Row {
        Stage stage;
        int error;
        bool success;
        bool retained;
        bool byte_update;
      };
      const Row rows[] = {
        { Stage::kTexImage, kGlOutOfMemory, false, false, false },
        { Stage::kTexUpdate, kGlOutOfMemory, false, false, true },
        { Stage::kTexUpdate, kGlInvalidValue, false, true, true },
        { Stage::kPboMap, kGlOutOfMemory, false, false, false },
        { Stage::kPboAllocate, kGlOutOfMemory, false, false, false },
        { Stage::kFenceCreate, kGlInvalidValue, true, false, false },
        { Stage::kFenceCreate, kGlOutOfMemory, false, false, false },
        { Stage::kStorageMismatch, 0x0555, false, false, false },
      };
      const auto good = CoordinatePattern(128, 128, 7);
      for (const auto& row : rows) {
        const auto check_row = [&] {
          SetFaultAndWait(ctx, -1, 0);
          const int side = 64 + static_cast<int>(&row - rows);
          UploadAndWait(ctx, good, 128, 128);
          IM_CHECK(gui::g_preview.HasTexture());
          ExpectSamePixels("accepted_mirror", gui::g_preview.GetTextureData(), good, 128, 128);
          SetFaultAndWait(ctx, static_cast<int>(row.stage), row.error);
          const auto xyz = XyzCoordinatePattern(side, side, 19);
          const auto bytes = CoordinatePattern(128, 128, 8);
          if (row.byte_update) {
            UploadUint8ViaFaultAndWait(ctx, bytes, 128, 128);
          } else {
            UploadXyzAndWait(ctx, xyz, side, side);
          }
          const auto result = row.byte_update ? g_fault.upload8_result : g_fault.uploadxyz_result;
          IM_CHECK_EQ(result.ok, row.success);
          if (!row.success) {
            IM_CHECK(result.stage == row.stage);
            IM_CHECK_EQ(result.old_frame_retained, row.retained);
            IM_CHECK_EQ(gui::g_preview.HasTexture(), row.retained);
            ExpectSamePixels("failed_upload_keeps_save_source", gui::g_preview.GetTextureData(), good, 128, 128);
          }
          SetFaultAndWait(ctx, -1, 0);
          UploadXyzAndWait(ctx, xyz, side, side);
          IM_CHECK(g_fault.uploadxyz_result.ok);
        };
        ctx->LogInfo("GL fault matrix stage=%d error=%d", static_cast<int>(row.stage), row.error);
        check_row();
        if (ctx->IsError()) {
          return;
        }
      }
      {
        constexpr int kOldW = 256;
        constexpr int kOldH = 256;
        UploadAndWait(ctx, CoordinatePattern(kOldW, kOldH, /*seed=*/3), kOldW, kOldH);
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kOldW);
        IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kOldH);
        IM_CHECK_EQ(gui::g_preview.GetCpuTextureWidth(), kOldW);
        IM_CHECK_EQ(gui::g_preview.GetCpuTextureHeight(), kOldH);
        constexpr int kNewW = 128;
        constexpr int kNewH = 128;
        const std::vector<unsigned char> refreshed = CoordinatePattern(kNewW, kNewH, /*seed=*/61);
        gui::g_preview.UpdateCpuTextureData(refreshed.data(), kNewW, kNewH);
        IM_CHECK_EQ(gui::g_preview.GetCpuTextureWidth(), kNewW);
        IM_CHECK_EQ(gui::g_preview.GetCpuTextureHeight(), kNewH);
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kOldW);
        IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kOldH);
        IM_CHECK(gui::g_preview.HasCpuTexture());
        IM_CHECK(gui::g_preview.HasTexture());
        const std::string tmp_path = GuiTestTempPath("lumice_preview_texture_dims.lmc").string();
        IM_CHECK(gui::SaveLmcFile(tmp_path, gui::g_state, gui::g_preview, /*include_texture=*/true));
        gui::GuiState loaded_state;
        gui::LmcTexture loaded;
        IM_CHECK(gui::LoadLmcFile(tmp_path, loaded_state, loaded));
        IM_CHECK_EQ(loaded.width, kNewW);
        IM_CHECK_EQ(loaded.height, kNewH);
        IM_CHECK_EQ(loaded.srgb.size(), static_cast<size_t>(kNewW) * kNewH * 3);
        ExpectSamePixels("refresh_dimensions", loaded.srgb.data(), refreshed, kNewW, kNewH);
        std::remove(tmp_path.c_str());
      }
      {
        SetFaultAndWait(ctx, -1, 0);
        constexpr int kSide = 96;
        const std::vector<float> xyz = XyzCoordinatePattern(kSide, kSide, /*seed=*/31);
        g_fault.Reset();
        g_fault.xyz = &xyz;
        g_fault.width = kSide;
        g_fault.height = kSide;
        g_fault.uploadnstaging_requested = true;
        ctx->Yield(2);
        IM_CHECK(g_fault.uploadnstaging_done);
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kSide);
        IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kXyz);
        SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlOutOfMemory);
        constexpr int kNextSide = 128;
        const std::vector<float> next = XyzCoordinatePattern(kNextSide, kNextSide, /*seed=*/32);
        g_fault.Reset();
        g_fault.xyz = &next;
        g_fault.width = kNextSide;
        g_fault.height = kNextSide;
        g_fault.uploadnstaging_requested = true;
        ctx->Yield(2);
        IM_CHECK(g_fault.uploadnstaging_done);
        IM_CHECK(!g_fault.uploadxyz_result.ok);
        IM_CHECK(g_fault.uploadxyz_result.stage == gui::UploadResult::Stage::kTexImage);
        IM_CHECK(!gui::g_preview.HasTexture());
        SetFaultAndWait(ctx, -1, 0);
        UploadXyzAndWait(ctx, next, kNextSide, kNextSide);
        IM_CHECK(g_fault.uploadxyz_result.ok);
        IM_CHECK(gui::g_preview.HasTexture());
        SetFaultAndWait(ctx, -1, 0);
      }
      {
        SetFaultAndWait(ctx, -1, 0);
        gui::PreviewRenderer::SetShaderCompileFaultForTest(/*remaining_failures=*/1);
        const InitProbeResult failed = RunInitProbe(ctx);
        IM_CHECK(failed.ran);
        IM_CHECK(!failed.init_ok);
        gui::PreviewRenderer::SetShaderCompileFaultForTest(/*remaining_failures=*/0);
        const InitProbeResult recovered = RunInitProbe(ctx);
        IM_CHECK(recovered.ran);
        IM_CHECK(recovered.init_ok);
        IM_CHECK(recovered.upload_ok);
        IM_CHECK(recovered.has_texture);
      }
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "file_recovery_preserves_owned_sources_and_modes");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      constexpr int kW = 256;
      constexpr int kH = 128;
      const std::vector<float> baked = XyzCoordinatePattern(kW, kH, /*seed=*/34);
      gui::XyzTextureMeta meta;
      meta.snapshot_intensity = 7.0f;
      meta.emitted_energy = 11.0f;
      meta.mono_anchor = 13.0f;
      meta.effective_pixels = 3;
      const std::string path = GuiTestTempPath("lumice_preview_texture_open_retry.lmc").string();
      IM_CHECK(WriteXyzLmcFile(path, baked, kW, kH, meta));
      auto attempts = std::make_shared<std::atomic<int>>(0);
      SetCustomHookAndWait(ctx, [attempts](gui::UploadResult::Stage stage) {
        if (stage == gui::UploadResult::Stage::kTexImage) {
          ++*attempts;
          return kGlOutOfMemory;
        }
        return 0;
      });
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK(!gui::g_preview.HasTexture());
      IM_CHECK(gui::g_preview.HasCpuTexture());
      IM_CHECK_EQ(gui::g_preview.GetCpuTextureWidth(), kW);
      IM_CHECK_EQ(gui::g_state.snapshot_intensity, 0.0f);  // failure committed no exposure
      IM_CHECK(gui::PreviewRecoveryRetryAvailable());
      IM_CHECK_EQ(attempts->load(), 3);
      const unsigned long long baseline = gui::g_state.texture_upload_count;
      RetryAndWait(ctx);
      IM_CHECK(!gui::g_preview.HasTexture());
      IM_CHECK_EQ(gui::g_state.texture_upload_count, baseline);
      const gui::PreviewUploadIncident failed_retry = gui::GetPreviewUploadIncident();
      IM_CHECK(failed_retry.has_incident);
      IM_CHECK(failed_retry.stage == static_cast<int>(gui::UploadResult::Stage::kTexImage));
      IM_CHECK_EQ(failed_retry.gl_error, kGlOutOfMemory);
      IM_CHECK_EQ(failed_retry.request_width, kW);
      IM_CHECK_EQ(failed_retry.request_height, kH);
      SetFaultAndWait(ctx, -1, 0);
      RetryAndWait(ctx);
      IM_CHECK(gui::g_preview.HasTexture());
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
      IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kH);
      IM_CHECK_EQ(gui::g_state.snapshot_intensity, 7.0f);
      IM_CHECK_EQ(gui::g_state.texture_upload_count, baseline + 1);
      IM_CHECK(!gui::PreviewRecoveryRetryAvailable());
      IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
      const std::string path2 = GuiTestTempPath("lumice_preview_texture_open_retry_saved.lmc").string();
      IM_CHECK(gui::SaveLmcFile(path2, gui::g_state, gui::g_preview, /*save_texture=*/true));
      {
        gui::GuiState scratch;
        gui::LmcTexture tex;
        IM_CHECK(gui::LoadLmcFile(path2, scratch, tex));
        IM_CHECK_EQ(tex.width, kW);
        IM_CHECK_EQ(tex.height, kH);
        IM_CHECK_EQ(tex.meta.snapshot_intensity, 7.0f);
      }
      std::remove(path.c_str());
      std::remove(path2.c_str());
      {
        SetFaultAndWait(ctx, -1, 0);
        constexpr int kSide = 16;
        const std::vector<unsigned char> rad = SolidPattern(kSide, kSide, 90, 160, 30);
        gui::g_preview.UpdateCpuTextureData(rad.data(), kSide, kSide, gui::PreviewRenderer::TextureMode::kSrgbRadiance);
        const std::string rad_path = GuiTestTempPath("lumice_preview_texture_uint8_retry_rad.lmc").string();
        IM_CHECK(gui::SaveLmcFile(rad_path, gui::g_state, gui::g_preview, /*save_texture=*/true));
        SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlOutOfMemory);
        g_open_requested = true;
        g_open_done = false;
        g_open_path = rad_path;
        YieldUntilOpenDone(ctx);
        IM_CHECK(g_open_done);
        ctx->Yield(2);
        IM_CHECK(!gui::g_preview.HasTexture());
        IM_CHECK(gui::g_preview.HasCpuTexture());
        const gui::PreviewUploadIncident rad_incident = gui::GetPreviewUploadIncident();
        IM_CHECK(rad_incident.has_incident);
        IM_CHECK(rad_incident.stage == static_cast<int>(gui::UploadResult::Stage::kTexImage));
        IM_CHECK(gui::PreviewRecoveryRetryAvailable());
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 2);
        gui::DismissPreviewRecoveryNotice();
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
        IM_CHECK(gui::PreviewRecoveryRetryAvailable());  // Dismiss hides the notice, not the exit
        SetFaultAndWait(ctx, -1, 0);
        RetryAndWait(ctx);
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kSrgbRadiance);
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
        const std::vector<unsigned char> comp = SolidPattern(kSide, kSide, 30, 90, 200);
        gui::g_preview.UpdateCpuTextureData(comp.data(), kSide, kSide,
                                            gui::PreviewRenderer::TextureMode::kSrgbComposited);
        const std::string comp_path = GuiTestTempPath("lumice_preview_texture_uint8_retry_comp.lmc").string();
        IM_CHECK(gui::SaveLmcFile(comp_path, gui::g_state, gui::g_preview, /*save_texture=*/true));
        SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlOutOfMemory);
        g_open_requested = true;
        g_open_done = false;
        g_open_path = comp_path;
        YieldUntilOpenDone(ctx);
        IM_CHECK(g_open_done);
        ctx->Yield(2);
        IM_CHECK(!gui::g_preview.HasTexture());
        IM_CHECK(gui::GetPreviewUploadIncident().has_incident);
        IM_CHECK(gui::PreviewRecoveryRetryAvailable());
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 2);
        SetFaultAndWait(ctx, -1, 0);
        RetryAndWait(ctx);
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kSrgbComposited);
        std::remove(rad_path.c_str());
        std::remove(comp_path.c_str());
      }
      {
        SetFaultAndWait(ctx, -1, 0);
        constexpr int kW = 256;
        constexpr int kH = 128;
        const std::vector<float> baked = XyzCoordinatePattern(kW, kH, /*seed=*/35);
        const std::string path = GuiTestTempPath("lumice_preview_texture_open_degraded.lmc").string();
        gui::XyzTextureMeta meta;
        meta.snapshot_intensity = 7.0f;
        IM_CHECK(WriteXyzLmcFile(path, baked, kW, kH, meta));
        SetCustomHookAndWait(ctx,
                             FailFirstNThenPass(gui::UploadResult::Stage::kTexImage, /*fail_count=*/2, kGlOutOfMemory));
        g_open_requested = true;
        g_open_done = false;
        g_open_path = path;
        YieldUntilOpenDone(ctx);
        IM_CHECK(g_open_done);
        ctx->Yield(2);
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW / 2);
        IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kH / 2);
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 1);
        IM_CHECK(gui::PreviewRecoveryRetryAvailable());
        IM_CHECK_EQ(gui::g_preview.StagingSlotByteCountForTest(0), 0u);
        IM_CHECK_EQ(gui::g_preview.StagingSlotByteCountForTest(1), 0u);
        SetFaultAndWait(ctx, -1, 0);
        RetryAndWait(ctx);
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
        IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kH);
        IM_CHECK(!gui::PreviewRecoveryRetryAvailable());
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
        IM_CHECK(gui::g_preview.StagingSlotByteCountForTest(0) > 0);
        std::remove(path.c_str());
      }
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "a_revoked_display_never_shows_the_old_or_failed_frame");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      g_fault.Reset();
      g_fault.bg_pixels = SolidPattern(32, 32, 60, 60, 60);
      g_fault.bg_width = 32;
      g_fault.bg_height = 32;
      g_fault.bg_requested = true;
      ctx->Yield(2);
      IM_CHECK(g_fault.bg_done);
      IM_CHECK(gui::g_preview.HasBackground());
      constexpr int kSide = 128;
      const std::vector<unsigned char> red = SolidPattern(kSide, kSide, 240, 20, 20);
      UploadAndWait(ctx, red, kSide, kSide);
      IM_CHECK(gui::g_preview.HasTexture());
      const CenterPixel baseline = CapturePreviewCenterPixel(ctx);
      IM_CHECK(baseline.captured);
      IM_CHECK(baseline.r > 200);
      IM_CHECK(baseline.g < 60);
      IM_CHECK(baseline.b < 60);
      SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlOutOfMemory);
      const std::vector<float> xyz = XyzCoordinatePattern(64, 64, /*seed=*/23);
      UploadXyzAndWait(ctx, xyz, 64, 64);
      IM_CHECK(!g_fault.uploadxyz_result.ok);
      IM_CHECK(!gui::g_preview.HasTexture());
      const CenterPixel revoked = CapturePreviewCenterPixel(ctx);
      IM_CHECK(revoked.captured);
      IM_CHECK(revoked.r < 8);
      IM_CHECK(revoked.g < 8);
      IM_CHECK(revoked.b < 8);
      const CenterPixel blank_failed = CapturePreviewCenterPixel(ctx);
      IM_CHECK(blank_failed.captured);
      IM_CHECK(blank_failed.r < 8);
      IM_CHECK(blank_failed.g < 8);
      IM_CHECK(blank_failed.b < 8);
      IM_CHECK(!gui::g_preview.HasTexture());
      SetFaultAndWait(ctx, -1, 0);
      ctx->Yield(2);
      const CenterPixel blanked = CapturePreviewCenterPixel(ctx);
      IM_CHECK(blanked.captured);
      IM_CHECK(blanked.r < 8);
      IM_CHECK(blanked.g < 8);
      IM_CHECK(blanked.b < 8);
      IM_CHECK(!gui::g_preview.HasTexture());
      const std::vector<unsigned char> green = SolidPattern(kSide, kSide, 20, 240, 20);
      UploadAndWait(ctx, green, kSide, kSide);
      IM_CHECK(gui::g_preview.HasTexture());
      const CenterPixel recovered = CapturePreviewCenterPixel(ctx);
      IM_CHECK(recovered.captured);
      IM_CHECK(recovered.g > 200);
      IM_CHECK(recovered.r < 60);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture",
                                    "a_fence_wait_failure_reads_the_real_error_and_falls_back_to_client_memory");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      const std::vector<float> arm = XyzCoordinatePattern(32, 32, /*seed=*/31);
      UploadXyzAndWait(ctx, arm, 32, 32);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      UploadXyzAndWait(ctx, arm, 32, 32);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      SetCustomHookAndWait(ctx, [](gui::UploadResult::Stage s) -> int {
        if (s == gui::UploadResult::Stage::kFenceWait) {
          gui::PreviewRenderer::RaiseRealGlInvalidOperationForTest();
          return kGlWaitFailed;
        }
        return 0;
      });
      constexpr int kW = 256;
      constexpr int kH = 128;
      const std::vector<float> baked = XyzCoordinatePattern(kW, kH, /*seed=*/32);
      gui::XyzTextureMeta meta;
      meta.snapshot_intensity = 7.0f;
      const std::string path = GuiTestTempPath("lumice_preview_texture_fence_wait.lmc").string();
      IM_CHECK(WriteXyzLmcFile(path, baked, kW, kH, meta));
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK(gui::g_preview.HasTexture());
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
      IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), kH);
      const gui::PreviewUploadIncident incident = gui::GetPreviewUploadIncident();
      IM_CHECK(incident.has_incident);
      IM_CHECK(incident.stage == static_cast<int>(gui::UploadResult::Stage::kFenceWait));
      IM_CHECK(incident.gl_error >= 0x0500 && incident.gl_error <= 0x0503);
      SetFaultAndWait(ctx, -1, 0);
      std::remove(path.c_str());
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture",
                                    "a_degraded_live_frame_roundtrips_tau_zero_through_save_and_reopen");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunServer scene;
      IM_CHECK(scene.ok());
      SetFaultAndWait(ctx, -1, 0);
      SetCustomHookAndWait(ctx,
                           FailFirstNThenPass(gui::UploadResult::Stage::kTexImage, /*fail_count=*/2, kGlOutOfMemory));
      SeedFiniteRun(/*millions=*/0.1f);
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(AwaitConsumedTerminalPreview(ctx, ExpectedSimRayNum(0.1f)));
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), 512);
      IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), 256);
      const std::vector<unsigned char> live_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK(!live_frame.empty());
      const std::string path = GuiTestTempPath("lumice_preview_texture_degraded_rt.lmc").string();
      gui::g_state.current_file_path = path;
      gui::PerformSave();
      {
        gui::GuiState scratch;
        gui::LmcTexture tex;
        IM_CHECK(gui::LoadLmcFile(path, scratch, tex));
        IM_CHECK_EQ(tex.width, 1024);
        IM_CHECK_EQ(tex.height, 512);
      }
      SetCustomHookAndWait(ctx,
                           FailFirstNThenPass(gui::UploadResult::Stage::kTexImage, /*fail_count=*/2, kGlOutOfMemory));
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), 512);
      IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), 256);
      const std::vector<unsigned char> reopen_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK(!reopen_frame.empty());
      IM_CHECK_EQ(live_frame.size(), reopen_frame.size());
      IM_CHECK(std::memcmp(live_frame.data(), reopen_frame.data(), live_frame.size()) == 0);
      SetFaultAndWait(ctx, -1, 0);
      std::remove(path.c_str());
    };
  }
  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "preview_texture", "the_degraded_all_sky_export_matches_the_full_source_render");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      constexpr int kW = 256;
      constexpr int kH = 128;
      const std::vector<float> baked = XyzCoordinatePattern(kW, kH, /*seed=*/37);
      const std::string path = GuiTestTempPath("lumice_preview_texture_degraded_export.lmc").string();
      gui::XyzTextureMeta meta;
      meta.snapshot_intensity = 7.0f;
      IM_CHECK(WriteXyzLmcFile(path, baked, kW, kH, meta));
      SetCustomHookAndWait(ctx,
                           FailFirstNThenPass(gui::UploadResult::Stage::kTexImage, /*fail_count=*/2, kGlOutOfMemory));
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW / 2);  // degraded on screen
      IM_CHECK_EQ(gui::PreviewSourcePixelCount(), static_cast<long>(kW) * kH);
      const int gl_baseline = gui::PreviewRenderer::LiveGlObjectCountForTest();
      const std::string png_a = GuiTestTempPath("lumice_preview_texture_degraded_export_a.png").string();
      std::remove(png_a.c_str());
      IM_CHECK(ExportDualFisheyeAndWait(ctx, png_a));
      std::vector<unsigned char> img_a;
      int w_a = 0;
      int h_a = 0;
      int ch_a = 0;
      IM_CHECK(lumice::test::LoadPng(png_a.c_str(), img_a, w_a, h_a, ch_a));
      IM_CHECK_EQ(w_a, kW);
      IM_CHECK_EQ(h_a, kH);
      IM_CHECK_EQ(gui::PreviewRenderer::LiveGlObjectCountForTest(), gl_baseline);
      IM_CHECK(ExportDualFisheyeAndWait(ctx, png_a));
      IM_CHECK_EQ(gui::PreviewRenderer::LiveGlObjectCountForTest(), gl_baseline);
      SetFaultAndWait(ctx, -1, 0);
      RetryAndWait(ctx);
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
      const std::string png_b = GuiTestTempPath("lumice_preview_texture_degraded_export_b.png").string();
      std::remove(png_b.c_str());
      IM_CHECK(ExportDualFisheyeAndWait(ctx, png_b));
      std::vector<unsigned char> img_b;
      int w_b = 0;
      int h_b = 0;
      int ch_b = 0;
      IM_CHECK(lumice::test::LoadPng(png_b.c_str(), img_b, w_b, h_b, ch_b));
      IM_CHECK_EQ(w_b, kW);
      IM_CHECK_EQ(h_b, kH);
      IM_CHECK_EQ(img_a.size(), img_b.size());
      IM_CHECK(std::memcmp(img_a.data(), img_b.data(), img_a.size()) == 0);
      {
        unsigned long long count_before = gui::g_state.texture_upload_count;
        SetStorageFaultAndWait(ctx, 1);
        const std::string png_a = GuiTestTempPath("lumice_preview_texture_allsky_target_oom_a.png").string();
        std::remove(png_a.c_str());
        IM_CHECK(!ExportDualFisheyeAndWait(ctx, png_a));
        IM_CHECK(!std::filesystem::exists(png_a));
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);  // rebuilt in full from the file source
        IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kXyz);
        IM_CHECK_EQ(gui::g_state.texture_upload_count, count_before + 1);
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
        {
          const gui::PreviewUploadIncident incident = gui::GetPreviewUploadIncident();
          IM_CHECK(incident.has_incident);
          IM_CHECK(incident.stage == static_cast<int>(gui::UploadResult::Stage::kRenderTargetAllocation));
          IM_CHECK_EQ(incident.request_width, kW);
          IM_CHECK_EQ(incident.request_height, kH);
        }
        count_before = gui::g_state.texture_upload_count;
        SetStorageFaultAndWait(ctx, 1);
        const std::string png_b = GuiTestTempPath("lumice_preview_texture_allsky_target_oom_b.png").string();
        std::remove(png_b.c_str());
        IM_CHECK(!ExportEquirectAndWait(ctx, png_b));
        IM_CHECK(!std::filesystem::exists(png_b));
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
        IM_CHECK_EQ(gui::g_state.texture_upload_count, count_before + 1);
        IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
        {
          const gui::PreviewUploadIncident incident = gui::GetPreviewUploadIncident();
          IM_CHECK(incident.has_incident);
          IM_CHECK(incident.stage == static_cast<int>(gui::UploadResult::Stage::kRenderTargetAllocation));
          IM_CHECK_EQ(incident.request_width, kW);
          IM_CHECK_EQ(incident.request_height, kH);
        }
      }
      std::remove(path.c_str());
      std::remove(png_a.c_str());
      std::remove(png_b.c_str());
    };
  }
  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "preview_texture", "a_retry_prefers_the_spectrum_when_the_br_diagnostic_is_on_screen");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunServer scene;
      IM_CHECK(scene.ok());
      SetFaultAndWait(ctx, -1, 0);
      gui::g_state.raypath_color.push_back(MakeColorMatchAllClass(1.0f, 0.0f, 0.0f, /*z_order=*/0));
      gui::g_state.show_composite_preview = true;
      gui::g_state.renderer.display_mode = LUMICE_DISPLAY_MODE_NORMAL;
      SeedFiniteRun(/*millions=*/0.1f);
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(AwaitConsumedTerminalPreview(ctx, ExpectedSimRayNum(0.1f)));
      IM_CHECK(gui::g_state.last_uploaded_as_composite);
      IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kSrgbRadiance);
      {
        SetStorageFaultAndWait(ctx, 1);
        const unsigned long long serial_before = gui::g_state.last_uploaded_texture_serial;
        const unsigned long long count_before = gui::g_state.texture_upload_count;
        const int disp_w_before = gui::g_preview.GetTextureWidth();
        const int disp_h_before = gui::g_preview.GetTextureHeight();
        const std::string png = GuiTestTempPath("lumice_preview_texture_composite_target_oom.png").string();
        std::remove(png.c_str());
        IM_CHECK(!ExportDualFisheyeAndWait(ctx, png));
        IM_CHECK(!std::filesystem::exists(png));
        IM_CHECK_EQ(g_fault.dfe_snap_tex_mode.load(),
                    static_cast<int>(gui::PreviewRenderer::TextureMode::kSrgbRadiance));
        IM_CHECK_EQ(g_fault.dfe_snap_as_composite.load(), 1);
        IM_CHECK_EQ(g_fault.dfe_snap_serial.load(), serial_before);  // the same accepted frame
        IM_CHECK_EQ(g_fault.dfe_snap_upload_count.load(), count_before + 1);
        IM_CHECK_EQ(g_fault.dfe_snap_notice_kind.load(), 0);
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), disp_w_before);
        IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), disp_h_before);
        ctx->Yield(5);
        IM_CHECK_EQ(gui::g_state.texture_upload_count, count_before + 1);
        IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kSrgbRadiance);
        IM_CHECK(gui::g_state.last_uploaded_as_composite);
      }
      SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlInvalidValue);
      gui::g_state.renderer.display_mode = LUMICE_DISPLAY_MODE_CHANNEL_BR;
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.upload_latched; }, 20));
      SetFaultAndWait(ctx, -1, 0);  // the failure is over: the retry may succeed
      const unsigned long long before_retry = gui::g_state.texture_upload_count;
      RetryAndWait(ctx);
      IM_CHECK_EQ(g_fault.retry_snap_show_composite.load(), 1);
      IM_CHECK_EQ(g_fault.retry_snap_display_mode.load(), LUMICE_DISPLAY_MODE_CHANNEL_BR);
      IM_CHECK_EQ(g_fault.retry_snap_tex_mode.load(), static_cast<int>(gui::PreviewRenderer::TextureMode::kXyz));
      IM_CHECK_EQ(g_fault.retry_snap_as_composite.load(), 0);
      IM_CHECK_EQ(g_fault.retry_snap_upload_count.load(), before_retry + 1);
      ctx->Yield(5);
      IM_CHECK_EQ(gui::g_state.texture_upload_count, before_retry + 1);
      IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kXyz);
      IM_CHECK(!gui::g_state.last_uploaded_as_composite);
      IM_CHECK(gui::g_preview.GetTextureWidth() == 1024);
      IM_CHECK(gui::g_preview.GetTextureHeight() == 512);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "an_accepted_live_frame_retires_the_file_source");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunServer scene;
      IM_CHECK(scene.ok());
      SetFaultAndWait(ctx, -1, 0);
      constexpr int kFW = 8;
      constexpr int kFH = 8;
      const std::vector<float> baked = XyzCoordinatePattern(kFW, kFH, /*seed=*/61);
      gui::XyzTextureMeta meta;
      meta.snapshot_intensity = 2.0f;
      const std::string path = GuiTestTempPath("lumice_preview_texture_file_source_retire.lmc").string();
      IM_CHECK(WriteXyzLmcFile(path, baked, kFW, kFH, meta));
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK(gui::g_preview.HasTexture());
      if (!(gui::g_preview.CpuMirrorCapacityBytesForTest() > 0)) {
        IM_ERRORF("%s", "premise: the open mirrored the file bits");
      }
      SeedFiniteRun(/*millions=*/0.1f);
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(AwaitConsumedTerminalPreview(ctx, ExpectedSimRayNum(0.1f)));
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), 1024);
      if (gui::g_preview.CpuMirrorCapacityBytesForTest() != 0u) {
        IM_ERRORF("%s", "the accepted live frame retired the file source's mirror storage");
      }
      const std::string saved = GuiTestTempPath("lumice_preview_texture_file_source_retire_saved.lmc").string();
      gui::g_state.current_file_path = saved;
      gui::PerformSave();
      {
        gui::GuiState scratch;
        gui::LmcTexture tex;
        IM_CHECK(gui::LoadLmcFile(saved, scratch, tex));
        if (tex.width != 1024) {
          IM_ERRORF("%s", "the save source is the accepted live frame, not the opened file");
        }
      }
      SetFaultAndWait(ctx, -1, 0);
      g_open_requested = true;
      g_open_done = false;
      g_open_path = path;
      YieldUntilOpenDone(ctx);
      IM_CHECK(g_open_done);
      ctx->Yield(2);
      IM_CHECK(gui::g_preview.GetTextureWidth() == kFW);
      IM_CHECK(gui::g_preview.CpuMirrorCapacityBytesForTest() > 0);
      SetFaultAndWait(ctx, static_cast<int>(gui::UploadResult::Stage::kTexImage), kGlInvalidValue);
      SeedFiniteRun(/*millions=*/0.1f);
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(DriveUntil(
          ctx,
          [] {
            return gui::g_state.sim_state == SimState::kDone && gui::g_state.run_intent == RunIntent::kRunCompleted;
          },
          20));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.upload_latched);
      if (!(gui::g_preview.CpuMirrorCapacityBytesForTest() > 0)) {
        IM_ERRORF("%s", "a failed live acceptance keeps the file source's bytes");
      }
      if (gui::PreviewSourcePixelCount() != static_cast<long>(kFW) * kFH) {
        IM_ERRORF("%s", "the resolver still names the file frame");
      }
      SetFaultAndWait(ctx, -1, 0);
      IM_CHECK(gui::DoContinue());
      IM_CHECK(AwaitConsumedTerminalPreview(ctx, ExpectedSimRayNum(0.1f) * 2));
      IM_CHECK_EQ(gui::PreviewRecoveryNoticeKind(), 0);
      IM_CHECK(!gui::PreviewRecoveryRetryAvailable());
      SetFaultAndWait(ctx, -1, 0);
      std::remove(path.c_str());
      std::remove(saved.c_str());
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "a_multi_strip_cut_lands_the_frame_the_single_cut_does");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      constexpr int kW = 16;
      constexpr int kH = 10;
      const std::vector<float> frame = XyzCoordinatePattern(kW, kH, /*seed=*/41);
      SetStripRowsAndWait(ctx, 0);
      ExpectVisibleExposurePremise(ctx, frame, kW, kH);
      const float single_scale = gui::g_preview.GetXyzTextureScale();
      const std::vector<unsigned char> single_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK(!single_frame.empty());
      std::vector<float> other(frame.size());
      for (size_t i = 0; i < other.size(); ++i) {
        other[i] = -frame[i];
      }
      UploadXyzAndWait(ctx, other, kW, kH);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      const std::vector<unsigned char> other_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(other_frame.size(), single_frame.size());
      if (std::memcmp(other_frame.data(), single_frame.data(), other_frame.size()) == 0) {
        IM_ERRORF("%s", "witness premise broken: a different pattern rendered an identical picture");
      }
      SetStripRowsAndWait(ctx, 2);
      gui::g_preview.ClearTexture();
      ctx->Yield(2);
      UploadXyzAndWait(ctx, frame, kW, kH);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), kW);
      const std::vector<unsigned char> multi_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(multi_frame.size(), single_frame.size());
      if (std::memcmp(multi_frame.data(), single_frame.data(), multi_frame.size()) != 0) {
        IM_ERRORF("%s", "the strip cut changed the picture");
      }
      IM_CHECK_EQ(gui::g_preview.GetXyzTextureScale(), single_scale);
      std::vector<float> wrong(frame);
      for (int strip = 1; strip < 5; ++strip) {
        std::copy_n(frame.begin(), 2 * kW * 3, wrong.begin() + strip * 2 * kW * 3);
      }
      {
        const size_t differing =
            static_cast<size_t>(std::mismatch(wrong.begin(), wrong.end(), frame.begin()).first - wrong.begin());
        if (differing == wrong.size()) {
          IM_ERRORF("%s", "red-state construction broken: the wrong-content frame equals the correct frame");
        }
      }
      UploadXyzAndWait(ctx, wrong, kW, kH);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      const std::vector<unsigned char> wrong_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(wrong_frame.size(), multi_frame.size());
      if (std::memcmp(wrong_frame.data(), multi_frame.data(), wrong_frame.size()) == 0) {
        gui::WriteRgbaBufferToPng(GuiTestTempPath("redstate_multi.png").string(), gui::g_preview_vp.vp_w,
                                  gui::g_preview_vp.vp_h, multi_frame);
        gui::WriteRgbaBufferToPng(GuiTestTempPath("redstate_wrong.png").string(), gui::g_preview_vp.vp_w,
                                  gui::g_preview_vp.vp_h, wrong_frame);
        IM_ERRORF("%s", "red-state premise broken: a wrong-row frame rendered identically to the correct one");
      }
      const size_t slot0 = gui::g_preview.StagingSlotByteCountForTest(0);
      const size_t slot1 = gui::g_preview.StagingSlotByteCountForTest(1);
      IM_CHECK(slot0 > 0);
      if (!(slot1 > 0)) {
        IM_ERRORF("%s", "a 5-strip attempt writes slots 0 and 1 in turn; both must be allocated");
      }
      IM_CHECK(slot0 <= gui::kXyzStagingSlotTargetBytes);
      IM_CHECK(slot1 <= gui::kXyzStagingSlotTargetBytes);
      const size_t frame_bytes = static_cast<size_t>(kW) * kH * 3 * sizeof(uint16_t);
      if (!(slot0 < frame_bytes)) {
        IM_ERRORF("%s", "a staging slot is a fraction of the frame, not a second full-size copy");
      }
      IM_CHECK(slot1 < frame_bytes);
      std::vector<float> brighter(frame.size());
      for (size_t i = 0; i < frame.size(); ++i) {
        brighter[i] = frame[i] * 100.0f;
      }
      SetStripRowsAndWait(ctx, 0);
      UploadXyzAndWait(ctx, brighter, kW, kH);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      const float brighter_single_scale = gui::g_preview.GetXyzTextureScale();
      if (!(brighter_single_scale != single_scale)) {
        IM_ERRORF("%s", "each attempt rules its own scale");
      }
      const std::vector<unsigned char> brighter_single = CapturePreviewFullFrame(ctx);
      IM_CHECK(!brighter_single.empty());
      SetStripRowsAndWait(ctx, 2);
      UploadXyzAndWait(ctx, brighter, kW, kH);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      IM_CHECK_EQ(gui::g_preview.GetXyzTextureScale(), brighter_single_scale);
      const std::vector<unsigned char> brighter_multi = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(brighter_multi.size(), brighter_single.size());
      if (std::memcmp(brighter_multi.data(), brighter_single.data(), brighter_multi.size()) != 0) {
        IM_ERRORF("%s", "the strip cut changed the brighter frame's picture");
      }
      IM_CHECK(gui::g_preview.StagingSlotByteCountForTest(0) > 0);
      if (!(gui::g_preview.StagingSlotByteCountForTest(1) > 0)) {
        IM_ERRORF("%s", "the brighter frame's multi-strip attempt wrote both slots");
      }
      SetStripRowsAndWait(ctx, 0);
      SetFaultAndWait(ctx, -1, 0);
      {
        SetFaultAndWait(ctx, -1, 0);
        constexpr int kW = 15;
        constexpr int kH = 9;
        const std::vector<float> frame = XyzCoordinatePattern(kW, kH, /*seed=*/43);
        SetStripRowsAndWait(ctx, 0);
        ExpectVisibleExposurePremise(ctx, frame, kW, kH);
        const std::vector<unsigned char> single_frame = CapturePreviewFullFrame(ctx);
        IM_CHECK(!single_frame.empty());
        SetStripRowsAndWait(ctx, 2);
        gui::g_preview.ClearTexture();
        ctx->Yield(2);
        UploadXyzAndWait(ctx, frame, kW, kH);
        IM_CHECK(g_fault.uploadxyz_result.ok);
        const std::vector<unsigned char> multi_frame = CapturePreviewFullFrame(ctx);
        IM_CHECK_EQ(multi_frame.size(), single_frame.size());
        if (std::memcmp(multi_frame.data(), single_frame.data(), multi_frame.size()) != 0) {
          IM_ERRORF("%s", "the odd-width strip cut (tail strip included) changed the picture");
        }
        SetStripRowsAndWait(ctx, 0);
        SetFaultAndWait(ctx, -1, 0);
      }
      {
        SetFaultAndWait(ctx, -1, 0);
        SetStripRowsAndWait(ctx, 2);
        constexpr int kW = 8;
        constexpr int kH = 8;  // 4 strips of 2 rows
        const std::vector<float> first = XyzCoordinatePattern(kW, kH, /*seed=*/47);
        UploadXyzAndWait(ctx, first, kW, kH);
        IM_CHECK(g_fault.uploadxyz_result.ok);
        const unsigned long long first_width = static_cast<unsigned long long>(gui::g_preview.GetTextureWidth());
        SetCustomHookAndWait(ctx, FailOnlyNthConsult(gui::UploadResult::Stage::kTexUpdate, /*n=*/3, kGlInvalidValue));
        const std::vector<float> second = XyzCoordinatePattern(kW, kH, /*seed=*/48);
        UploadXyzAndWait(ctx, second, kW, kH);
        SetFaultAndWait(ctx, -1, 0);
        IM_CHECK(!g_fault.uploadxyz_result.ok);
        IM_CHECK(g_fault.uploadxyz_result.stage == gui::UploadResult::Stage::kTexUpdate);
        IM_CHECK(g_fault.uploadxyz_result.gl_error == kGlInvalidValue);
        if (!(!g_fault.uploadxyz_result.old_frame_retained)) {
          IM_ERRORF("%s", "two strips of the new frame are in the texture; the old frame cannot be called retained");
        }
        if (!(!gui::g_preview.HasTexture())) {
          IM_ERRORF("%s", "the mixed candidate was revoked, not displayed");
        }
        UploadXyzAndWait(ctx, first, kW, kH);
        IM_CHECK(g_fault.uploadxyz_result.ok);
        SetCustomHookAndWait(ctx, FailOnlyNthConsult(gui::UploadResult::Stage::kFenceWait, /*n=*/3, kGlWaitFailed));
        UploadXyzAndWait(ctx, second, kW, kH);
        SetFaultAndWait(ctx, -1, 0);
        IM_CHECK(!g_fault.uploadxyz_result.ok);
        IM_CHECK(g_fault.uploadxyz_result.stage == gui::UploadResult::Stage::kFenceWait);
        IM_CHECK(!g_fault.uploadxyz_result.old_frame_retained);
        IM_CHECK(!gui::g_preview.HasTexture());
        UploadXyzAndWait(ctx, first, kW, kH);
        IM_CHECK(g_fault.uploadxyz_result.ok);
        SetCustomHookAndWait(ctx, FailOnlyNthConsult(gui::UploadResult::Stage::kFenceWait, /*n=*/1, kGlWaitFailed));
        UploadXyzAndWait(ctx, second, kW, kH);
        SetFaultAndWait(ctx, -1, 0);
        IM_CHECK(!g_fault.uploadxyz_result.ok);
        IM_CHECK(g_fault.uploadxyz_result.stage == gui::UploadResult::Stage::kFenceWait);
        if (!(g_fault.uploadxyz_result.old_frame_retained)) {
          IM_ERRORF("%s", "strip 0 had not written when the wait failed; the accepted frame stands");
        }
        IM_CHECK(gui::g_preview.HasTexture());
        IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), first_width);
        SetStripRowsAndWait(ctx, 0);
        SetFaultAndWait(ctx, -1, 0);
      }
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "preview_texture", "a_half_source_upload_is_the_bits_it_was_handed");
    t->GuiFunc = FaultUploadGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      SetFaultAndWait(ctx, -1, 0);
      SetStripRowsAndWait(ctx, 2);  // every arm multi-strip: the representation, not the cut, is under test
      constexpr int kW = 13;
      constexpr int kH = 9;
      const std::vector<float> frame = XyzCoordinatePattern(kW, kH, /*seed=*/53);
      const size_t components = frame.size();
      const float scale = gui::ComputeXyzHalfScale(frame.data(), components);
      std::vector<uint16_t> bits(components);
      gui::QuantizeXyzToHalf(frame.data(), components, scale, bits.data());
      gui::g_preview.ClearTexture();
      ctx->Yield(2);
      ExpectVisibleExposurePremise(ctx, frame, kW, kH);
      const std::vector<unsigned char> float_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK(!float_frame.empty());
      // Contaminated unpack state must not alter either definitions or same-size updates.
      UploadXyzAndWait(ctx, frame, kW, kH, true);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      IM_CHECK_EQ(g_fault.uploadxyz_result.actual_internal_format, static_cast<unsigned int>(GL_RGBA16F));
      IM_CHECK(CapturePreviewFullFrame(ctx) == float_frame);
      g_fault.Reset();
      g_fault.xyz = &frame;
      g_fault.width = kW;
      g_fault.height = kH;
      g_fault.dirty_unpack = true;
      g_fault.uploadnstaging_requested = true;
      ctx->Yield(2);
      IM_CHECK(g_fault.uploadnstaging_done);
      IM_CHECK(g_fault.uploadxyz_result.ok);
      IM_CHECK_EQ(g_fault.uploadxyz_result.actual_internal_format, static_cast<unsigned int>(GL_RGBA16F));
      IM_CHECK(CapturePreviewFullFrame(ctx) == float_frame);
      gui::g_preview.ClearTexture();
      ctx->Yield(2);
      UploadXyzHalfAndWait(ctx, bits, scale, kW, kH, true);
      IM_CHECK(g_fault.uploadhalf_result.ok);
      if (!((gui::g_preview.GetXyzTextureScale()) == (scale))) {
        IM_ERRORF("%s", "the held scale is the display scale, unchanged");
      }
      const std::vector<unsigned char> half_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(half_frame.size(), float_frame.size());
      if (std::memcmp(half_frame.data(), float_frame.data(), half_frame.size()) != 0) {
        IM_ERRORF("%s", "the half upload sampled different GPU texels than the float one");
      }
      gui::g_preview.ClearTexture();
      ctx->Yield(2);
      UploadXyzHalfNoStagingAndWait(ctx, bits, scale, kW, kH, true);
      IM_CHECK(g_fault.uploadhalfnstaging_result.ok);
      const std::vector<unsigned char> half_client_frame = CapturePreviewFullFrame(ctx);
      IM_CHECK_EQ(half_client_frame.size(), float_frame.size());
      IM_CHECK(std::memcmp(half_client_frame.data(), float_frame.data(), half_client_frame.size()) == 0);
      gui::XyzTextureMeta meta;
      meta.snapshot_intensity = 3.0f;
      gui::g_preview.UpdateCpuXyzHalfTextureData(bits.data(), kW, kH, scale, meta);
      IM_CHECK(gui::g_preview.CpuXyzStorageIsHalf());
      IM_CHECK_EQ(gui::g_preview.GetXyzHalfTextureScale(), scale);
      if (!(gui::g_preview.GetXyzTextureData() == nullptr)) {
        IM_ERRORF("%s", "the float mirror is cleared, not kept alongside");
      }
      const std::string path = GuiTestTempPath("lumice_preview_texture_half_mirror.lmc").string();
      IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, /*save_texture=*/true));
      {
        gui::GuiState scratch;
        gui::LmcTexture tex;
        IM_CHECK(gui::LoadLmcFile(path, scratch, tex));
        IM_CHECK(tex.XyzStorageIsHalf());
        if (!((tex.xyz_half) == (bits))) {
          IM_ERRORF("%s", "the saved file holds exactly the bits the mirror held");
        }
        IM_CHECK_EQ(tex.xyz_half_scale, scale);
        IM_CHECK(tex.xyz.empty());
        IM_CHECK_EQ(tex.meta.snapshot_intensity, 3.0f);
      }
      std::remove(path.c_str());
      SetStripRowsAndWait(ctx, 0);
      SetFaultAndWait(ctx, -1, 0);
    };
  }
}
