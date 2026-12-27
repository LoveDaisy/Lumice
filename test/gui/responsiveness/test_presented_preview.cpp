// Opt-in desktop-composition benchmark. Nothing is registered in ordinary test/CI runs.
// Capture is an observation upper bound, not a physical scanout or swap-completion timestamp.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <GLFW/glfw3.h>

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "gui/export_fbo_renderer.hpp"
#include "gui/gl_capture.hpp"
#include "gui/gl_common.h"
#include "gui/xyz_half_codec.hpp"
#include "support/preview_presentation.hpp"
#include "test_gui_shared.hpp"

#if defined(__APPLE__)
#include <ApplicationServices/ApplicationServices.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
using json = nlohmann::json;
using Signature = lumice::test::PreviewSignature;
using lumice::test::PreviewDistance;

// Captures the composed desktop rectangle, including occluders. Window-backing images and GL_FRONT
// reads would not prove desktop composition. The caller must have an existing interactive session
// and existing capture permission; this code never requests permission or changes session setup.
bool CaptureDesktop(int x, int y, int w, int h, std::vector<unsigned char>& rgba, int& image_w, int& image_h) {
#if defined(__APPLE__)
  if (!CGPreflightScreenCaptureAccess())
    return false;
  CGImageRef image = CGWindowListCreateImage(CGRectMake(x, y, w, h), kCGWindowListOptionOnScreenOnly, kCGNullWindowID,
                                             kCGWindowImageBestResolution);
  if (!image)
    return false;
  image_w = static_cast<int>(CGImageGetWidth(image));
  image_h = static_cast<int>(CGImageGetHeight(image));
  rgba.resize(static_cast<size_t>(image_w) * image_h * 4);
  CGColorSpaceRef colour = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef context = CGBitmapContextCreate(rgba.data(), image_w, image_h, 8, image_w * 4, colour,
                                               kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
  if (context) {
    CGContextDrawImage(context, CGRectMake(0, 0, image_w, image_h), image);
    CGContextRelease(context);
  }
  CGColorSpaceRelease(colour);
  CGImageRelease(image);
  return context != nullptr;
#elif defined(_WIN32)
  HDC desktop = GetDC(nullptr);
  HDC memory = CreateCompatibleDC(desktop);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = w;
  info.bmiHeader.biHeight = -h;  // top-down
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void* pixels = nullptr;
  HBITMAP bitmap = CreateDIBSection(desktop, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
  HGDIOBJ previous = bitmap ? SelectObject(memory, bitmap) : nullptr;
  const bool ok = bitmap && BitBlt(memory, 0, 0, w, h, desktop, x, y, SRCCOPY | CAPTUREBLT) && GdiFlush();
  if (ok) {
    const auto* bgra = static_cast<const unsigned char*>(pixels);
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) {
      rgba[i] = bgra[i + 2];
      rgba[i + 1] = bgra[i + 1];
      rgba[i + 2] = bgra[i];
      rgba[i + 3] = 255;
    }
    image_w = w;
    image_h = h;
  }
  if (previous)
    SelectObject(memory, previous);
  if (bitmap)
    DeleteObject(bitmap);
  DeleteDC(memory);
  ReleaseDC(nullptr, desktop);
  return ok;
#else
  (void)x;
  (void)y;
  (void)w;
  (void)h;
  (void)rgba;
  (void)image_w;
  (void)image_h;
  return false;
#endif
}

struct DrawnFrame {
  uint64_t epoch = 0, serial = 0;
  double draw_ms = 0, swap_ms = 0;
  bool overridden = false;
  Signature expected{};
  Signature drawn{};
  Signature submitted{};
};

struct DesktopProbe {
  Clock::time_point start = Clock::now();
  std::ofstream trace;
  std::deque<DrawnFrame> frames;
  Signature old_picture{};
  std::vector<unsigned char> reference, drawn, desktop;
  std::unique_ptr<gui::PreviewRenderer> reference_renderer;
  std::unique_ptr<gui::PreviewRenderer> upload_renderer;
  std::shared_ptr<const gui::TexturePayload> upload_source;
  uint64_t reference_serial = ~uint64_t{ 0 };
  uint64_t target_epoch = 0;
  bool freeze = false, capture_ok = true, backend_ok = true;
  bool have_old = false;
  bool frame_ready = false;
  int upload_reps = 0;
  bool measure_uploads = false;
  uint64_t saved_epoch = 0;
  int observations = 0, matches = 0, new_matches = 0, frozen_new_matches = 0;
  int x = 0, y = 0, width = 0, height = 0, roi_x = 0, roi_y = 0, frame_number = 0;
  double tolerance = 4.0;  // RGB block-mean RMS; raw distances and images are retained for audit.
  double first_observed_ms = -1;
  double freeze_until_ms = 0;
  GLuint saved_fbo = 0, saved_texture = 0;
  int saved_w = 0, saved_h = 0;
  int desktop_width = 0, desktop_height = 0;
  std::string phase = "warmup";
  uint64_t input_sequence = 0, final_arm_sequence = 0, applied_epoch = 0;
  double input_ms = 0, input_value = 0, applied_ms = 0, final_value = 0, final_before_value = 0;
  ImVec2 input_position{}, final_position{};
  bool input_down = false, final_armed = false, final_applied = false, committing_final = false;

  explicit DesktopProbe(const std::string& path) : trace(path) {}
  double Now() const { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
  double ControlValue() const { return gui::g_state.use_lamp ? gui::g_state.lamp.distance : gui::g_state.sun.altitude; }
  const char* ControlName() const { return gui::g_state.use_lamp ? "lamp_distance" : "sun_altitude"; }
  void Event(const char* event) {
    trace << json{ { "event", event },
                   { "ms", Now() },
                   { "phase", phase },
                   { "epoch", gui::g_state.committed_epoch },
                   { "target_epoch", target_epoch },
                   { "uploads", gui::g_state.texture_upload_count },
                   { "control", ControlName() },
                   { "control_value", ControlValue() },
                   { "wanted_mouse_x", final_position.x },
                   { "wanted_mouse_y", final_position.y },
                   { "sun_altitude", gui::g_state.sun.altitude },
                   { "lamp_distance", gui::g_state.lamp.distance } }
                 .dump()
          << '\n';
    trace.flush();
  }
  void ObserveInput() {
    const auto& io = ImGui::GetIO();
    input_ms = Now();
    input_value = ControlValue();
    input_position = io.MousePos;
    input_down = io.MouseDown[0];
    ++input_sequence;
    std::vector<unsigned int> characters;
    for (ImWchar c : io.InputQueueCharacters)
      characters.push_back(c);
    trace << json{ { "event", "input_consumed" },
                   { "ms", input_ms },
                   { "input_seq", input_sequence },
                   { "phase", phase },
                   { "mouse_x", input_position.x },
                   { "mouse_y", input_position.y },
                   { "mouse_down", input_down },
                   { "characters", characters },
                   { "control", ControlName() },
                   { "control_value", input_value },
                   { "enter_pressed", ImGui::IsKeyPressed(ImGuiKey_Enter) },
                   { "epoch", gui::g_state.committed_epoch } }
                 .dump()
          << '\n';
  }
  void ObserveEditor() {
    // The before-swap observer runs after widgets/effect reconciliation and before the next
    // loop's auto-commit. A successful commit before this snapshot belongs to earlier input.
    const double now = Now(), value = ControlValue();
    trace << json{ { "event", "editor_state" },     { "ms", now },
                   { "input_seq", input_sequence }, { "phase", phase },
                   { "control", ControlName() },    { "control_value", value },
                   { "dirty", gui::g_state.dirty }, { "epoch", gui::g_state.committed_epoch } }
                 .dump()
          << '\n';
    if (final_armed && !final_applied && input_sequence > final_arm_sequence && input_down &&
        std::abs(input_position.x - final_position.x) <= .5f && std::abs(input_position.y - final_position.y) <= .5f &&
        value != input_value && value != final_before_value && gui::g_state.dirty) {
      final_applied = true;
      final_value = value;
      applied_ms = now;
      applied_epoch = gui::g_state.committed_epoch;
      Event("final_input_applied");
    }
  }
  void BeginCommit() {
    committing_final = final_applied && Now() > applied_ms && ControlValue() == final_value;
    Event("commit_begin");
  }
  void EndCommit(bool committed) {
    if (committed && committing_final && !target_epoch && gui::g_state.committed_epoch > applied_epoch &&
        ControlValue() == final_value)
      target_epoch = gui::g_state.committed_epoch;
    Event(committed ? "commit_end" : "commit_deferred");
  }
  void SaveOldCanvas() {
    glGenFramebuffers(1, &saved_fbo);
    glGenTextures(1, &saved_texture);
    glBindTexture(GL_TEXTURE_2D, saved_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, saved_texture, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBlitFramebuffer(roi_x, roi_y, roi_x + width, roi_y + height, 0, 0, width, height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    saved_w = width;
    saved_h = height;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  }
  bool Fence() {
    GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!fence)
      return false;
    const GLenum status = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 2'000'000'000ULL);
    glDeleteSync(fence);
    return status == GL_ALREADY_SIGNALED || status == GL_CONDITION_SATISFIED;
  }
  void MeasureUpload(const gui::TexturePayload& source) {
    if (!upload_renderer) {
      upload_renderer = std::make_unique<gui::PreviewRenderer>();
      if (!upload_renderer->Init()) {
        capture_ok = false;
        return;
      }
      // Warm both routes on this SAME retained frame before comparing their completed cost.
      const auto staged = upload_renderer->UploadXyzTexture(source.xyz_buffer, source.width, source.height);
      const bool staged_complete = Fence();
      const auto client = upload_renderer->UploadXyzTextureNoStaging(source.xyz_buffer, source.width, source.height);
      const bool client_complete = Fence();
      if (!staged.ok || !staged_complete || !client.ok || !client_complete) {
        capture_ok = false;
        return;
      }
    }
    if (!source.xyz_buffer || !Fence()) {
      capture_ok = false;
      return;
    }
    const size_t components = static_cast<size_t>(source.width) * source.height * 3;
    std::vector<uint16_t> half(components);
    const double t0 = Now();
    const float scale = gui::ComputeXyzHalfScale(source.xyz_buffer, components);
    const double t1 = Now();
    gui::QuantizeXyzToHalf(source.xyz_buffer, components, scale, half.data());
    const double t2 = Now();
    uint64_t checksum = 0;
    for (uint16_t h : half)
      checksum += h;
    const double t3 = Now();
    const bool staged = upload_reps % 2 == 0;
    const auto result = staged ?
                            upload_renderer->UploadXyzTexture(source.xyz_buffer, source.width, source.height) :
                            upload_renderer->UploadXyzTextureNoStaging(source.xyz_buffer, source.width, source.height);
    const double t4 = Now();
    const bool complete = Fence();
    const double t5 = Now();
    capture_ok = capture_ok && result.ok && complete;
    trace << json{ { "event", "upload_bench" },
                   { "ms", t5 },
                   { "rep", upload_reps++ },
                   { "valid", result.ok && complete },
                   { "staged", staged },
                   { "scale_ms", t1 - t0 },
                   { "quantize_ms", t2 - t1 },
                   { "submit_ms", t4 - t3 },
                   { "complete_ms", t5 - t3 },
                   { "width", source.width },
                   { "height", source.height },
                   { "checksum", checksum },
                   { "epoch", source.payload_epoch } }
                 .dump()
          << '\n';
  }
  void BeforeSwap() {
    ObserveEditor();
    frame_ready = false;
    const auto& vp = gui::g_preview_vp;
    const auto accepted = gui::g_state.retained.accepted;
    if (!vp.active || vp.vp_w < 32 || vp.vp_h < 24 || !accepted)
      return;
    if (measure_uploads && upload_reps < 14)
      MeasureUpload(*upload_source);
    if (frame_number == 0) {
      const char* raw_renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
      std::string renderer_name = raw_renderer ? raw_renderer : "";
      std::transform(renderer_name.begin(), renderer_name.end(), renderer_name.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      backend_ok = backend_ok && !renderer_name.empty() && renderer_name.find("software") == std::string::npos &&
                   renderer_name.find("llvmpipe") == std::string::npos &&
                   renderer_name.find("softpipe") == std::string::npos &&
                   renderer_name.find("gdi generic") == std::string::npos;
      trace << json{ { "event", "context" },
                     { "evidence_version", 2 },
                     { "ms", Now() },
                     { "gl_vendor", reinterpret_cast<const char*>(glGetString(GL_VENDOR)) },
                     { "gl_renderer", reinterpret_cast<const char*>(glGetString(GL_RENDERER)) },
                     { "gl_version", reinterpret_cast<const char*>(glGetString(GL_VERSION)) } }
                   .dump()
            << '\n';
    }
    const double begin = Now();
    // Stay inside the lens and away from panel borders/overlay labels. The export clears outside
    // the lens to black, while the desktop clears it to the shell colour; neither is a picture.
    width = vp.vp_w * 65 / 100;
    height = vp.vp_h * 65 / 100;
    roi_x = vp.vp_x + (vp.vp_w - width) / 2;
    roi_y = vp.vp_y + (vp.vp_h - height) / 2;
    if (!reference_renderer) {
      reference_renderer = std::make_unique<gui::PreviewRenderer>();
      if (!reference_renderer->Init()) {
        capture_ok = false;
        return;
      }
    }
    if (reference_serial != gui::g_state.last_uploaded_texture_serial) {
      // Upload the retained SOURCE into a separate renderer. Reusing the live GPU texture as
      // the oracle would bless a stale upload or an incorrect display/source association.
      const auto upload = reference_renderer->UploadXyzTexture(accepted->xyz_buffer, accepted->width, accepted->height);
      if (!upload.ok || accepted->is_composite) {
        capture_ok = false;
        return;
      }
      reference_serial = gui::g_state.last_uploaded_texture_serial;
    }
    // Independent of the shared on-screen pass: skipping that pass must not make its stale pixels
    // become their own reference. This renders the accepted texture through a fresh export FBO.
    const auto full_reference = gui::RenderExportToRgba(*reference_renderer, vp.params, vp.vp_w, vp.vp_h,
                                                        vp.curve_labels, vp.dpi_scale_x, vp.dpi_scale_y);
    reference.resize(static_cast<size_t>(width) * height * 4);
    if (full_reference.size() == static_cast<size_t>(vp.vp_w) * vp.vp_h * 4) {
      for (int row = 0; row < height; ++row) {
        const size_t offset = (static_cast<size_t>((vp.vp_h - height) / 2 + row) * vp.vp_w + (vp.vp_w - width) / 2) * 4;
        std::copy_n(full_reference.data() + offset, width * 4, reference.data() + static_cast<size_t>(row) * width * 4);
      }
    }
    const bool read_ok = !full_reference.empty() && gui::ReadbackGlRegionToRgba(roi_x, roi_y, width, height, drawn);
    capture_ok = capture_ok && read_ok && !reference.empty();
    if (!capture_ok)
      return;
    DrawnFrame frame;
    frame.expected = lumice::test::SignPreview(reference, width, height);
    frame.drawn = lumice::test::SignPreview(drawn, width, height);
    frame.submitted = frame.drawn;
    frame.epoch = accepted->payload_epoch;
    frame.serial = gui::g_state.last_uploaded_texture_serial;
    frame.draw_ms = Now();
    if (freeze && frame.epoch == target_epoch && freeze_until_ms == 0)
      freeze_until_ms = Now() + 400;  // start only AFTER new pixels really uploaded
    const bool holding = freeze && (freeze_until_ms == 0 || Now() < freeze_until_ms);
    if (holding && saved_fbo && saved_w == width && saved_h == height) {
      glBindFramebuffer(GL_READ_FRAMEBUFFER, saved_fbo);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
      glBlitFramebuffer(0, 0, width, height, roi_x, roi_y, roi_x + width, roi_y + height, GL_COLOR_BUFFER_BIT,
                        GL_NEAREST);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      frame.overridden = true;
      capture_ok = capture_ok && gui::ReadbackGlRegionToRgba(roi_x, roi_y, width, height, drawn);
      if (!capture_ok)
        return;
      frame.submitted = lumice::test::SignPreview(drawn, width, height);
    }
    int win_x = 0, win_y = 0, win_w = 0, win_h = 0, fb_w = 0, fb_h = 0;
    auto* window = glfwGetCurrentContext();
    glfwGetWindowPos(window, &win_x, &win_y);
    glfwGetWindowSize(window, &win_w, &win_h);
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    x = win_x + roi_x * win_w / fb_w;
    y = win_y + (fb_h - roi_y - height) * win_h / fb_h;
    frames.push_back(frame);
    frame_ready = true;
    trace << json{ { "event", "draw" },
                   { "ms", frame.draw_ms },
                   { "phase", phase },
                   { "frame", frame_number },
                   { "epoch", frame.epoch },
                   { "serial", frame.serial },
                   { "holding_old", frame.overridden },
                   { "overridden", frame.overridden },
                   { "hold_until_ms", freeze_until_ms },
                   { "reference", frame.expected },
                   { "drawn", frame.drawn },
                   { "submitted", frame.submitted },
                   { "instrument_ms", Now() - begin },
                   { "width", width },
                   { "height", height },
                   { "uploads", gui::g_state.texture_upload_count },
                   { "source_width", accepted->width },
                   { "source_height", accepted->height } }
                 .dump()
          << '\n';
  }
  void AfterSwap() {
    if (!frame_ready || frames.empty() || !capture_ok)
      return;
    frames.back().swap_ms = Now();
    const double capture_begin = Now();
    int win_w = 0, win_h = 0, fb_w = 0, fb_h = 0, image_w = 0, image_h = 0;
    auto* window = glfwGetCurrentContext();
    glfwGetWindowSize(window, &win_w, &win_h);
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    const bool ok = CaptureDesktop(x, y, width * win_w / fb_w, height * win_h / fb_h, desktop, image_w, image_h);
    desktop_width = image_w;
    desktop_height = image_h;
    const double observed_ms = Now();
    capture_ok = capture_ok && ok;
    int backend = -1, fallback = 1;
    backend_ok = backend_ok && LUMICE_GetActiveBackend(gui::g_server, &backend) == LUMICE_OK &&
                 LUMICE_GetBackendFallbackFlag(gui::g_server, &fallback) == LUMICE_OK && !fallback &&
                 backend != LUMICE_BACKEND_CPU;
    const Signature observed = lumice::test::SignPreview(desktop, image_w, image_h);
    ++observations;
    const DrawnFrame* matched = nullptr;
    double best = 1e9;
    // A compositor may still show a previous submission. Associate against history, never stamp
    // the current epoch onto whatever pixels the desktop happened to return.
    for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
      if (it->overridden || it->swap_ms <= 0)
        continue;
      const double d = PreviewDistance(it->expected, observed);
      if (lumice::test::PreviewHasSignal(it->expected) && lumice::test::PreviewHasSignal(it->submitted) &&
          PreviewDistance(it->drawn, it->expected) <= tolerance &&
          PreviewDistance(it->submitted, it->expected) <= tolerance && d < best) {
        best = d;
        matched = &*it;
      }
    }
    bool matched_pixels = ok && matched && best <= tolerance && lumice::test::PreviewHasSignal(observed);
    bool epoch_ambiguous = false, serial_ambiguous = false;
    // A signature cannot distinguish nearly identical submissions. Do not assign their newest
    // identity to an old display; keep every earlier epoch for this check, even during long drags.
    for (const auto& frame : frames) {
      if (matched_pixels && !frame.overridden && frame.swap_ms > 0 &&
          PreviewDistance(frame.expected, observed) <= tolerance) {
        epoch_ambiguous = epoch_ambiguous || frame.epoch != matched->epoch;
        serial_ambiguous = serial_ambiguous || frame.serial != matched->serial;
      }
    }
    matched_pixels = matched_pixels && !epoch_ambiguous;
    if (matched_pixels)
      ++matches;
    const bool after_hold = !freeze || (freeze_until_ms > 0 && matched && matched->draw_ms >= freeze_until_ms);
    const bool new_picture = matched_pixels && have_old && after_hold &&
                             lumice::test::IsNewPresentedPreview(matched->epoch, target_epoch, matched->expected,
                                                                 observed, old_picture, tolerance);
    const bool holding = frames.back().overridden;
    if (new_picture) {
      ++new_matches;
      if (holding)
        ++frozen_new_matches;
      if (first_observed_ms < 0)
        first_observed_ms = observed_ms;
    }
    trace << json{ { "event", "desktop" },
                   { "ms", observed_ms },
                   { "capture_begin_ms", capture_begin },
                   { "swap_return_ms", frames.back().swap_ms },
                   { "phase", phase },
                   { "frame", frame_number },
                   { "ok", ok },
                   { "focused", glfwGetWindowAttrib(window, GLFW_FOCUSED) != 0 },
                   { "iconified", glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0 },
                   { "desktop_rect", { x, y, width * win_w / fb_w, height * win_h / fb_h } },
                   { "backend", backend },
                   { "fallback", fallback },
                   { "distance", best },
                   { "matched_epoch", matched_pixels ? matched->epoch : 0 },
                   { "matched_serial", matched_pixels && !serial_ambiguous ? matched->serial : 0 },
                   { "epoch_ambiguous", epoch_ambiguous },
                   { "serial_ambiguous", serial_ambiguous },
                   { "matched_draw_ms", matched_pixels ? matched->draw_ms : 0 },
                   { "new_picture", new_picture },
                   { "holding_old", holding },
                   { "signature", observed } }
                 .dump()
          << '\n';
    if (frame_number == 0 || (matched_pixels && (!have_old || (new_picture && saved_epoch != target_epoch)))) {
      if (matched_pixels)
        saved_epoch = matched->epoch;
      const std::string stem = "presented-" + std::to_string(frame_number);
      const bool desktop_saved =
          gui::WriteRgbaBufferToPng(GuiTestTempPath(stem + "-desktop.png").string(), image_w, image_h, desktop);
      const bool reference_saved =
          gui::WriteRgbaBufferToPng(GuiTestTempPath(stem + "-reference.png").string(), width, height, reference);
      capture_ok = capture_ok && desktop_saved && reference_saved;
    }
    trace << json{ { "event", "observer_end" }, { "ms", Now() }, { "frame", frame_number } }.dump() << '\n';
    ++frame_number;
    trace.flush();
  }
};

struct ProbeScope {
  DesktopProbe& probe;
  ImGuiTestContext* ctx;
  ProbeScope(DesktopProbe& p, ImGuiTestContext* c) : probe(p), ctx(c) {
    g_frame_observer.before_swap = [&] { probe.BeforeSwap(); };
    g_frame_observer.before_commit = [&] { probe.BeginCommit(); };
    g_frame_observer.after_commit = [&](bool committed) { probe.EndCommit(committed); };
    g_frame_observer.after_new_frame = [&] { probe.ObserveInput(); };
    g_frame_observer.after_swap = [&] { probe.AfterSwap(); };
  }
  ~ProbeScope() {
    g_frame_observer = {};
    // Teardown the GL objects on the main thread, before the stack-backed callback is removed.
    g_frame_observer.before_swap = [&] {
      const bool desktop_saved = gui::WriteRgbaBufferToPng(GuiTestTempPath("last-desktop.png").string(),
                                                           probe.desktop_width, probe.desktop_height, probe.desktop);
      const bool reference_saved = gui::WriteRgbaBufferToPng(GuiTestTempPath("last-reference.png").string(),
                                                             probe.width, probe.height, probe.reference);
      probe.trace << json{
        { "event", "artifacts" }, { "ms", probe.Now() }, { "ok", desktop_saved && reference_saved }
      }.dump() << '\n';
      glDeleteFramebuffers(1, &probe.saved_fbo);
      glDeleteTextures(1, &probe.saved_texture);
      probe.saved_fbo = probe.saved_texture = 0;
      if (probe.reference_renderer)
        probe.reference_renderer->Destroy();
      probe.reference_renderer.reset();
      if (probe.upload_renderer)
        probe.upload_renderer->Destroy();
      probe.upload_renderer.reset();
    };
    ctx->Yield();
    g_frame_observer = {};
  }
};

bool PumpUntil(ImGuiTestContext* ctx, DesktopProbe& probe, const std::function<bool()>& predicate, double budget_ms) {
  const double deadline = probe.Now() + budget_ms;
  while (!predicate() && probe.Now() < deadline && probe.capture_ok && probe.backend_ok && !ctx->IsError())
    ctx->Yield();
  return predicate();
}

}  // namespace

void RegisterPresentedPreviewTests(ImGuiTestEngine* engine) {
  const char* enabled = std::getenv("LUMICE_PRESENTED_PREVIEW");
  if (!enabled || std::string(enabled) != "1")
    return;
  ImGuiTest* t = IM_REGISTER_TEST(engine, "presented_preview", "scene_change_drag_and_delayed_canvas");
  t->TestFunc = [](ImGuiTestContext* ctx) {
    IM_CHECK(g_enable_visible && g_enable_vsync && !g_enable_fixed_dt && g_enable_main_loop_commit);
    IM_CHECK(g_export_dir != nullptr);
    const char* config = std::getenv("LUMICE_PERF_CONFIG");
    IM_CHECK(config && std::ifstream(config).good());
    ResetTestState();
    DesktopProbe probe(GuiTestTempPath("presented-preview.jsonl").string());
    IM_CHECK(probe.trace.good());
    probe.Event("start");
    probe.Event("initial_commit_begin");
    StartPerfSimulation();
    probe.Event("initial_commit_end");
    struct ServerScope {
      ~ServerScope() { StopPerfSimulation(); }
    } server_scope;
    ProbeScope scope(probe, ctx);
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.matches >= 4; }, 15000));
    IM_CHECK(probe.capture_ok && probe.backend_ok);
    probe.old_picture = probe.frames.back().expected;
    probe.have_old = true;
    probe.phase = "upload_bench";
    probe.upload_source = gui::g_state.retained.accepted;
    probe.measure_uploads = true;
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.upload_reps == 14; }, 14 * 2 * 2000 + 15000));
    probe.measure_uploads = false;
    probe.upload_source.reset();
    probe.old_picture = probe.frames.back().expected;
    probe.have_old = true;
    const bool lamp = gui::g_state.use_lamp;
    const char* input = lamp ? "**/lamp.ground_distance/###scalar_input" : "**/##Altitude_input";
    const char* track = lamp ? "**/lamp.ground_distance/###scalar_slider" : "**/##Altitude_slider";
    // Field identities are the product's real text input and slider, not direct state writes.
    if (const char* p = std::getenv("LUMICE_PRESENTED_INPUT"))
      input = p;
    if (const char* p = std::getenv("LUMICE_PRESENTED_TRACK"))
      track = p;
    probe.phase = "scene_change";
    probe.target_epoch = 0;
    probe.Event("input_begin");
    ctx->ItemInputValue(input, lamp ? 5.0f : 40.0f);
    probe.target_epoch = gui::g_state.committed_epoch + (gui::g_state.dirty ? 1 : 0);
    probe.Event("input_return");
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.new_matches > 0; }, 15000));
    probe.Event("scene_presented");
    probe.old_picture = probe.frames.back().expected;
    probe.new_matches = 0;
    // Preserve the OLD canvas independently of subsequent production uploads.
    g_frame_observer.before_swap = [&] {
      probe.BeforeSwap();
      if (!probe.saved_fbo)
        probe.SaveOldCanvas();
    };
    ctx->Yield();
    g_frame_observer.before_swap = [&] { probe.BeforeSwap(); };
    probe.phase = "delayed_scene_change";
    probe.freeze = true;
    probe.target_epoch = 0;
    const auto uploads = gui::g_state.texture_upload_count;
    probe.Event("delay_input_begin");
    ctx->ItemInputValue(input, lamp ? 100.0f : 10.0f);
    probe.target_epoch = gui::g_state.committed_epoch + (gui::g_state.dirty ? 1 : 0);
    probe.Event("delay_input_return");
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.new_matches > 0; }, 15000));
    probe.Event("delay_presented");
    IM_CHECK(probe.freeze_until_ms > 0);
    IM_CHECK_EQ(probe.frozen_new_matches, 0);
    IM_CHECK_GT(gui::g_state.texture_upload_count, uploads);
    probe.freeze = false;
    probe.phase = "steady";
    probe.Event("steady_begin");
    const double steady_end = probe.Now() + 2000;
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.Now() >= steady_end; }, 5000));
    probe.Event("steady_end");
    probe.phase = "drag";
    probe.Event("drag_begin");
    const Signature before_drag = probe.frames.back().expected;
    const auto rect = ctx->ItemInfo(track).RectFull;
    IM_CHECK(!ctx->IsError());
    ctx->MouseMoveToPos(ImVec2(rect.Min.x + .35f * rect.GetWidth(), rect.GetCenter().y));
    ctx->MouseDown(0);
    const double drag_start = probe.Now();
    while (probe.Now() - drag_start < 3000 && !ctx->IsError()) {
      const double phase = std::fmod((probe.Now() - drag_start) / 1000.0, 2.0);
      const float fraction = .35f + .3f * static_cast<float>(phase < 1 ? phase : 2 - phase);
      ctx->MouseMoveToPos(ImVec2(rect.Min.x + fraction * rect.GetWidth(), rect.GetCenter().y));
      probe.Event("drag_input");
      ctx->Yield();
    }
    // Make the release position visibly distinct from the preceding smooth sweep. Teleport is
    // one real IO position event, avoiding interpolation-generated intermediate scene commits.
    probe.old_picture = before_drag;
    probe.new_matches = 0;
    probe.target_epoch = 0;
    probe.final_position =
        ImVec2(std::floor(rect.Min.x + (lamp ? .14f : .85f) * rect.GetWidth()), std::floor(rect.GetCenter().y));
    probe.final_before_value = probe.ControlValue();
    probe.final_arm_sequence = probe.input_sequence;
    probe.final_armed = true;
    probe.Event("final_pointer_begin");
    ctx->MouseTeleportToPos(probe.final_position);
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.final_applied; }, 15000));
    probe.phase = "release";
    probe.Event("release_begin");
    ctx->MouseUp(0);
    probe.Event("release_return");
    IM_CHECK(PumpUntil(ctx, probe, [&] { return probe.target_epoch && probe.new_matches > 0; }, 15000));
    probe.Event("final_presented");
    IM_CHECK(probe.capture_ok && probe.backend_ok);
    IM_CHECK(!gui::GetPreviewUploadIncident().has_incident);
    fprintf(stderr, "[PRESENTED] observations=%d matches=%d delayed_false_accepts=%d trace=%s\n", probe.observations,
            probe.matches, probe.frozen_new_matches, GuiTestTempPath("presented-preview.jsonl").string().c_str());
  };
}
