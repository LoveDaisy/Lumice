#pragma once

// Shared Analyze/Inspector fixtures. Keep the two probes and their frame clocks explicit:
// workspace tests drive the app; isolated Inspector tests draw a controlled runtime snapshot.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/analyze_runtime.hpp"
#include "gui/analyze_workspace.hpp"
#include "gui/angular_dist_picker.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/destructive_style.hpp"
#include "gui/edit_modals.hpp"
#include "gui/export_fbo_renderer.hpp"
#include "gui/gl_common.h"
#include "gui/group_swatch.hpp"
#include "gui/panorama_viewport.hpp"
#include "gui/preview_coordinates.hpp"
#include "gui/raypath_segments.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/server_poller.hpp"
#include "gui/theme.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "gui/viz_palette.hpp"
#include "imgui_internal.h"
#include "include/lumice_engine.h"
#include "include/lumice_render.h"
#include "presenter/analysis_list.hpp"
#include "presenter/entry_editor_presenter.hpp"
#include "support/gui/drawn_text.hpp"
#include "support/inspector_fixture.hpp"
#include "support/server_poller_test_peer.hpp"
#include "test_gui_shared.hpp"

namespace lumice::test::analyze {
namespace pres = lumice::presenter;
inline constexpr const char* kList = "//##AnalyzeShareList";
inline constexpr const char* kLeft = "//##AnalyzeLeftPanel";
inline constexpr const char* kSearch = "analysis_search/###search";
inline constexpr const char* kInspect = "analysis_actions/inspect/###command";
inline constexpr const char* kExclude = "analysis_actions/exclude/###command";
inline constexpr const char* kClear = "analysis_actions/clear/###command";
inline constexpr const char* kRun = "//##AnalyzePanorama/discovery_run/run/###command";
inline constexpr const char* kStop = "//##AnalyzePanorama/discovery_run/stop/###command";
inline constexpr const char* kWhole = "//##AnalyzePanorama/discovery_region/whole/###command";
inline constexpr const char* kPoint = "//##AnalyzePanorama/discovery_region/point/###command";
inline constexpr const char* kOptions = "//##AnalyzePanorama/###discovery_options";
inline constexpr const char* kLayers = "//##AnalyzePanorama/###canvas_layers";

inline void OpenOptions(ImGuiTestContext* ctx) {
  ctx->ItemClick(kOptions);
  ctx->SetRef("//$FOCUSED");
}

inline void ClosePopup(ImGuiTestContext* ctx) {
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->Yield(2);
  ctx->SetRef(kList);
}

inline void ToggleCanvasLayer(ImGuiTestContext* ctx, const char* id) {
  ctx->ItemClick(kLayers);
  ctx->SetRef("//$FOCUSED");
  ctx->ItemClick((std::string("**/###") + id).c_str());
  ClosePopup(ctx);
}

struct WorkspaceProbe {
  bool park_inspector = true;
  bool upload_picture = false;
  bool capture_text = false;
  bool picker_latch_on_release = false;
  std::string text;
  std::function<void()> settlement_tick;
};
inline WorkspaceProbe g_probe;

inline void DrawFixture(ImGuiTestContext*) {
  if (g_probe.settlement_tick) {
    g_probe.settlement_tick();
  }
  // Floating geometry belongs to this scene. The input harness may move a tool
  // aside to expose another item; that position must not clip later cases.
  if (g_probe.park_inspector && gui::g_state.analysis.inspector_open && ImGui::FindWindowByName("Path Inspector")) {
    const auto* viewport = ImGui::GetMainViewport();
    const ImVec2 size(std::min(gui::UiPx(1100), viewport->WorkSize.x - 40),
                      std::min(gui::UiPx(740), viewport->WorkSize.y - 80));
    ImGui::SetWindowSize("Path Inspector", size);
    ImGui::SetWindowPos("Path Inspector", ImVec2(viewport->WorkPos.x + (viewport->WorkSize.x - size.x) / 2,
                                                 viewport->WorkPos.y + (viewport->WorkSize.y - size.y) / 2));
    g_probe.park_inspector = false;
  }
  if (g_probe.picker_latch_on_release && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
    // Submit a completed Render pick's release latch immediately before the real
    // toolbar processes the workspace-switch release. It must not outlive its host.
    gui::g_state.armed_mode.FinishPress(ImGuiMouseButton_Left);
    g_probe.picker_latch_on_release = false;
  }
  if (g_probe.upload_picture) {
    InitSynthTexture();
    gui::g_preview.UploadTexture(g_synth_tex.data(), kSynthTexW, kSynthTexH);
    g_probe.upload_picture = false;
  }
  if (g_probe.capture_text && !ImGui::GetCurrentContext()->LogEnabled) {
    // GuiFunc runs before the product panels. LogToBuffer requires a current window;
    // release its default single-window scope so the real panels supply the text.
    ImGui::SetNextWindowPos(ImVec2(-10000, -10000), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(1, 1), ImGuiCond_Always);
    ImGui::Begin("##WorkspaceTextCapture", nullptr,
                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::LogToBuffer();
    ImGui::GetCurrentContext()->LogWindow = nullptr;
    ImGui::End();
  }
}

inline bool WaitFor(ImGuiTestContext* ctx, const std::function<bool()>& ready, float seconds = 180,
                    bool worker_completion = false) {
  const auto start = std::chrono::steady_clock::now();
  while (!ctx->IsError() && !ready() &&
         std::chrono::steady_clock::now() - start < std::chrono::duration<double>(seconds)) {
    if (worker_completion) {
      // Fixed-dt yields do not sleep. Give the async worker CPU time without skipping
      // the real workspace's Poll(), drawing, or frame-observer fixture hooks.
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ctx->Yield();
  }
  return !ctx->IsError() && ready();
}

inline bool WaitForWorker(ImGuiTestContext* ctx, const std::function<bool()>& ready) {
  // This per-condition safety net must not preempt the whole-case hang backstop.
  return WaitFor(ctx, ready, std::max(180.0f, ctx->EngineIO->ConfigWatchdogKillTest), true);
}

inline void StartWorkspace(ImGuiTestContext* ctx) {
  gui::JoinPendingStop();
  ResetTestState();
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kChromatic, 0, 0, true });
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kSkyMap, 0, 0, true });
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kTirMarkers });
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kRgb });
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kEntryGrazing });
  gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kExitGrazing });
  g_probe = {};
  gui::g_state.workspace.mode = gui::GuiState::WorkspaceMode::kAnalyze;
  ctx->Yield(3);
  ctx->SetRef(kList);
}

// Always close the worker/window, including fatal-check exits. No Inspector or
// asynchronous Stop is allowed to escape into a sibling test's shared app state.
struct WorkspaceCleanup {
  explicit WorkspaceCleanup(ImGuiTestContext* context) : ctx(context) {}
  ImGuiTestContext* ctx;
  ~WorkspaceCleanup() {
    g_probe.capture_text = false;
    g_probe.settlement_tick = {};
    g_frame_observer = {};
    if (ImGui::GetCurrentContext()->LogEnabled) {
      ImGui::LogFinish();
    }
    const auto reset = [] {
      gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kSkyMap });
      gui::ResetAnalyzeWorkspace(false);
    };
    g_frame_observer.before_swap = reset;  // Raster deletion needs the main thread's current GL context.
    ctx->Yield();
    g_frame_observer = {};
    gui::g_state.analysis.inspector_open = false;
    if (gui::g_state.analysis.started || gui::g_state.analysis_run_in_progress) {
      gui::DoStop();
    }
    gui::JoinPendingStop();
    gui::g_server_poller.Stop();
    if (gui::g_server) {
      LUMICE_StopServer(gui::g_server);
      LUMICE_DestroyServer(gui::g_server);
      gui::g_server = nullptr;
    }
    gui::ResetServerConstructionTrackers();
    gui::g_stop_inflight.store(false);
    gui::g_state.run_intent = gui::RunIntent::kNone;
  }
};

inline bool StartServer(ImGuiTestContext* ctx, bool completed_picture = false) {
  gui::g_server = LUMICE_CreateServer();
  gui::ResetServerConstructionTrackers();
  if (completed_picture) {
    // Layout/pick tests model a loaded picture through lifecycle input, not a
    // write to derived SimState. The real-run case separately covers Idle -> Done.
    gui::g_state.run_intent = gui::RunIntent::kLoaded;
    gui::g_state.dirty = false;
  }
  ctx->Yield(2);
  return gui::g_server != nullptr;
}

struct ScopedUiScale {
  explicit ScopedUiScale(ImGuiTestContext* ctx) : ctx(ctx), previous(gui::g_ui_scale_multiplier) {}
  ~ScopedUiScale() {
    gui::SetUiScaleMultiplierImmediate(previous);
    ctx->Yield(3);
  }
  ImGuiTestContext* ctx;
  float previous;
};

inline LUMICE_RaypathHistogramEntry Entry(const std::string& label, double energy, double error = 0, int core_id = 0,
                                          std::initializer_list<int> faces = { 3, 5 }) {
  LUMICE_RaypathHistogramEntry entry{};
  std::snprintf(entry.display, sizeof(entry.display), "%s", label.c_str());
  entry.energy = energy;
  entry.error_bound = error;
  entry.count = 100;
  entry.chain_len = 1;
  entry.chain[0].crystal_id = core_id;
  entry.chain[0].segment_len = static_cast<int>(faces.size());
  std::copy(faces.begin(), faces.end(), entry.chain[0].segment);
  return entry;
}

inline std::shared_ptr<const pres::AnalysisListPayload> Payload(std::vector<LUMICE_RaypathHistogramEntry> entries,
                                                                double other = 0, unsigned long long generation = 11) {
  auto payload = std::make_shared<pres::AnalysisListPayload>();
  payload->info.present = 1;
  payload->info.roi_mode = LUMICE_RAYPATH_ROI_FULL_SKY;
  payload->info.snapshot_generation = generation;
  payload->info.entry_count = static_cast<int>(entries.size());
  payload->info.other_energy = other;
  payload->info.other_count = other > 0 ? 10 : 0;
  payload->entries_symmetry = 7;
  payload->entries = std::move(entries);
  return payload;
}

inline bool InstallPayload(ImGuiTestContext* ctx, const std::shared_ptr<const pres::AnalysisListPayload>& payload) {
  auto& state = gui::g_state;
  // A completed full-sky fixture has an explicit discovery scope, independent of the UI default.
  if (payload->info.roi_mode == LUMICE_RAYPATH_ROI_FULL_SKY) {
    state.analysis.list.SetRegion(pres::AnalysisRegion::kWholeSky);
  }
  const auto request = state.analysis.list.BuildRequest();
  bool installed = false, captured = false;
  g_frame_observer.before_swap = [&] {
    if (captured) {
      return;
    }
    captured = true;
    // Install atomically: a frame boundary lets a live poller adopt the same generation first.
    gui::CaptureAnalysisScene(state, request);
    installed = gui::AdoptAnalysisSnapshot(state, payload);
    // This fixture represents a completed read, not a request to read an unrelated server.
    state.analysis.started = false;
    installed = installed && state.analysis.list.ApplyRead(state.analysis.list.Payload());
  };
  ctx->Yield();
  g_frame_observer = {};
  return installed;
}

inline void SeedMappedScene() {
  auto& state = gui::g_state;
  gui::CrystalConfig unused;
  unused.name = "Unused pool crystal";
  unused.height = 9.0f;
  gui::CrystalConfig plate;
  plate.name = "Captured plate";
  plate.height = 0.35f;
  plate.zenith = { gui::AxisDistType::kGauss, 0, 0 };
  plate.azimuth = { gui::AxisDistType::kUniform, 0, 360 };
  plate.roll = { gui::AxisDistType::kUniform, 0, 360 };
  plate.axis_preset = gui::AxisPreset::kPlate;
  gui::CrystalConfig other;
  other.name = "Other pool crystal";
  other.height = 1.5f;
  state.crystals = { unused, plate, other };
  state.filters.clear();
  state.layers = { gui::Layer{ 0, { gui::EntryCard{ 1 }, gui::EntryCard{ 1 }, gui::EntryCard{ 2 } } } };
  state.sun.altitude = 20;
}

inline ImGuiWindow* ActiveWindow(const char* name) {
  for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && std::strcmp(window->Name, name) == 0) {
      return window;
    }
  }
  return nullptr;
}

inline ImGuiWindow* CrystalScroll() {
  auto* parent = ActiveWindow("##AnalyzeLeftPanel");
  if (parent) {
    for (auto* child : parent->DC.ChildWindows) {
      if (child->ChildId == parent->GetID("##scene_crystal_scroll")) {
        return child;
      }
    }
  }
  return nullptr;
}

inline std::string RowRef(const char* label) {
  return std::string("**/") + label + "/path/###select";
}

inline bool FullyVisible(ImGuiTestContext* ctx, const char* ref) {
  const auto item = ctx->ItemInfo(ref, ImGuiTestOpFlags_NoError);
  return item.ID && item.Window && item.RectFull.GetWidth() > 0 && item.RectFull.GetHeight() > 0 &&
         item.Window->ClipRect.Contains(item.RectFull);
}

inline bool Enabled(ImGuiTestContext* ctx, const char* ref) {
  const auto item = ctx->ItemInfo(ref, ImGuiTestOpFlags_NoError);
  return item.ID && !(item.ItemFlags & ImGuiItemFlags_Disabled);
}

inline bool ButtonFill(ImGuiTestContext* ctx, const char* ref, bool destructive) {
  const auto item = ctx->ItemInfo(ref);
  if (destructive) {
    gui::PushDestructiveStyle();
  }
  const auto color = ImGui::GetColorU32(ImGuiCol_Button);
  if (destructive) {
    gui::PopDestructiveStyle();
  }
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  return item.Window && std::any_of(item.Window->DrawList->VtxBuffer.begin(), item.Window->DrawList->VtxBuffer.end(),
                                    [&](const auto& v) {
                                      return item.RectFull.Contains(v.pos) && v.uv.x == uv.x && v.uv.y == uv.y &&
                                             v.col == color;
                                    });
}

inline bool Resize(ImGuiTestContext* ctx, int width, int height) {
  g_window_size_test.apply_aspect = false;
  g_window_size_test.width = width;
  g_window_size_test.height = height;
  g_window_size_test.done.store(false);
  g_window_size_test.requested.store(true);
  if (!WaitFor(ctx, [] { return g_window_size_test.done.load(); }, 5)) {
    return false;
  }
  ctx->Yield(3);
  return true;
}

inline bool CaptureWorkspace(ImGuiTestContext* ctx, const char* filename, bool keep_hover = false) {
  if (!keep_hover) {
    ctx->MouseMoveToPos(ImVec2(-100, -100));
  }
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  if (!WaitFor(ctx, [] { return g_fullframe_capture.done.load(); }, 5)) {
    return false;
  }
  const std::string path = GuiTestTempPath(filename).string();
  const bool saved = lumice::test::SavePng(path.c_str(), g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                           g_fullframe_capture.height, 4);
  ctx->LogInfo("[workspace evidence] %s scale=%.2f display=%.0fx%.0f framebuffer=%dx%d", path.c_str(),
               gui::CurrentUiScale(), ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y,
               g_fullframe_capture.width, g_fullframe_capture.height);
  return saved;
}

inline std::string RenderedText(ImGuiTestContext* ctx) {
  g_probe.text.clear();
  g_probe.capture_text = true;
  g_frame_observer.before_swap = [] {
    auto& context = *ImGui::GetCurrentContext();
    if (context.LogEnabled) {
      g_probe.text = context.LogBuffer.c_str();
      ImGui::LogFinish();
    }
  };
  ctx->Yield(3);
  g_probe.capture_text = false;
  g_frame_observer = {};
  // Whitespace is layout, not data. Read the actual submitted strings without
  // prescribing line breaks or the automatic wide/narrow label choice.
  std::istringstream input(g_probe.text);
  std::string normalized, token;
  while (input >> token) {
    normalized += token + ' ';
  }
  return normalized;
}

inline bool OnboardingHelp(ImGuiTestContext* ctx, const char* ref, const char* expected) {
  if (!FullyVisible(ctx, ref)) {
    return false;
  }
  ctx->MouseMoveToPos(ctx->ItemInfo(ref).RectFull.GetCenter());
  ctx->Yield(3);
  const auto text = RenderedText(ctx);
  const auto* tooltip = ImGui::FindWindowByName("##Tooltip_00");
  const auto* viewport = ImGui::GetMainViewport();
  return tooltip && tooltip->Active && tooltip->Size.x <= gui::UiPx(400) + 2 * tooltip->WindowPadding.x + 1 &&
         tooltip->Pos.x >= viewport->Pos.x && tooltip->Pos.x + tooltip->Size.x <= viewport->Pos.x + viewport->Size.x &&
         text.find(expected) != std::string::npos && text.find("not a sum over") == std::string::npos;
}

inline bool PictureToolbarFits(ImGuiTestContext* ctx, bool path_active) {
  const auto* picture = ActiveWindow("##AnalyzePanorama");
  if (!picture) {
    return false;
  }
  for (const char* ref : { kWhole, kPoint, kOptions, kLayers }) {
    const auto item = ctx->ItemInfo(ref, ImGuiTestOpFlags_NoError);
    if (!FullyVisible(ctx, ref) || item.Window != picture) {
      return false;
    }
  }
  // Run and Stop share one slot, rather than two permanently submitted buttons.
  const bool running = ctx->ItemExists(kStop);
  if (ctx->ItemExists(kRun) == running || !FullyVisible(ctx, running ? kStop : kRun)) {
    return false;
  }
  // Quick raster toggles are optional at narrower widths; Layers stays available.
  const char* mc = "//##AnalyzePanorama/path_display/mc/###command";
  const char* density = "//##AnalyzePanorama/path_display/path/###command";
  if (ctx->ItemExists(mc) != ctx->ItemExists(density)) {
    return false;
  }
  if (ctx->ItemExists(mc) &&
      (!FullyVisible(ctx, mc) || !FullyVisible(ctx, density) || !Enabled(ctx, mc) ||
       Enabled(ctx, density) != path_active ||
       std::abs(ctx->ItemInfo(mc).RectFull.GetWidth() - ctx->ItemInfo(density).RectFull.GetWidth()) > 1)) {
    return false;
  }
  return !ctx->ItemExists("//##AnalyzePanorama/path_display/blend/###command") &&
         !ctx->ItemExists("//##AnalyzePanorama/Path Overlays") &&
         FullyVisible(ctx, "//##AnalyzePanorama/" ICON_FA_CIRCLE_INFO "##analyze_picture_gestures");
}

inline bool PictureIsFullBleed(ImGuiTestContext* ctx) {
  const auto item = ctx->ItemInfo("//##AnalyzePanorama/mc_picture", ImGuiTestOpFlags_NoError);
  const auto* picture = ActiveWindow("##AnalyzePanorama");
  return item.ID && picture && std::abs(item.RectFull.Min.x - picture->Pos.x) <= 1 &&
         std::abs(item.RectFull.Max.x - picture->Pos.x - picture->Size.x) <= 1 &&
         std::abs(item.RectFull.Max.y - picture->Pos.y - picture->Size.y) <= 1;
}

inline bool StaleWarningVisible(ImGuiTestContext* ctx) {
  const auto text = RenderedText(ctx);
  const auto* list = ActiveWindow("##AnalyzeShareList");
  const auto warning = ImGui::ColorConvertFloat4ToU32(gui::WarningTextColor());
  return list && text.find("Scene or ROI changed") != std::string::npos &&
         text.find(ICON_FA_TRIANGLE_EXCLAMATION) != std::string::npos &&
         std::any_of(ImGui::GetCurrentContext()->Windows.begin(), ImGui::GetCurrentContext()->Windows.end(),
                     [&](const auto* window) {
                       return window->Active && window->RootWindow == list &&
                              std::any_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                                          [&](const auto& vertex) { return vertex.col == warning; });
                     });
}

inline bool NumericColumnsFit() {
  auto* host = ActiveWindow("##AnalyzeShareList");
  const auto* table = host ? ImGui::TableFindByID(host->GetID("analysis_records")) : nullptr;
  if (!table || table->ColumnsCount != 4 || !(table->Columns[0].Flags & ImGuiTableColumnFlags_WidthStretch)) {
    return false;
  }
  for (int i = 1; i < 4; ++i) {
    const auto& column = table->Columns[i];
    const float content_end = std::max(column.ContentMaxXHeadersIdeal, column.ContentMaxXUnfrozen);
    const float slack = column.WorkMaxX - content_end;
    if (!(column.Flags & ImGuiTableColumnFlags_WidthFixed) || slack < -1 ||
        slack > 2 * ImGui::GetStyle().CellPadding.x + 2) {
      return false;
    }
  }
  return true;
}

inline bool LayoutFits(ImGuiTestContext* ctx) {
  auto* left = ActiveWindow("##AnalyzeLeftPanel");
  auto* picture = ActiveWindow("##AnalyzePanorama");
  auto* list = ActiveWindow("##AnalyzeShareList");
  if (!left || !picture || !list) {
    return false;
  }
  const auto* viewport = ImGui::GetMainViewport();
  const ImRect display(viewport->WorkPos,
                       ImVec2(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y));
  const ImRect left_rect(left->Pos, ImVec2(left->Pos.x + left->Size.x, left->Pos.y + left->Size.y));
  const ImRect picture_rect(picture->Pos, ImVec2(picture->Pos.x + picture->Size.x, picture->Pos.y + picture->Size.y));
  const ImRect list_rect(list->Pos, ImVec2(list->Pos.x + list->Size.x, list->Pos.y + list->Size.y));
  ctx->LogInfo("workspace layout: left %.0fx%.0f picture %.0fx%.0f list %.0fx%.0f", left->Size.x, left->Size.y,
               picture->Size.x, picture->Size.y, list->Size.x, list->Size.y);
  const float tolerance = 1.0f;
  return left_rect.Max.x <= picture_rect.Min.x + tolerance && picture_rect.Max.x <= list_rect.Min.x + tolerance &&
         std::abs(picture_rect.Min.y - list_rect.Min.y) <= tolerance &&
         std::abs(picture_rect.Max.y - list_rect.Max.y) <= tolerance && display.Contains(left_rect) &&
         display.Contains(picture_rect) && display.Contains(list_rect) && picture->Size.y > gui::UiPx(100) &&
         picture->Size.x >= gui::UiPx(239) && list->Size.x >= gui::UiPx(269);
}

inline bool CaretVisible(ImGuiTestContext* ctx, const char* ref) {
  const auto item = ctx->ItemInfo(ref);
  const float font = ImGui::GetFontSize();
  const ImRect glyph(ImVec2(item.RectFull.Max.x - ImGui::GetStyle().FramePadding.x - font,
                            item.RectFull.Min.y + ImGui::GetStyle().FramePadding.y),
                     ImVec2(item.RectFull.Max.x - ImGui::GetStyle().FramePadding.x,
                            item.RectFull.Max.y - ImGui::GetStyle().FramePadding.y));
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  return std::count_if(item.Window->DrawList->VtxBuffer.begin(), item.Window->DrawList->VtxBuffer.end(),
                       [&](const auto& v) { return glyph.Contains(v.pos) && v.uv.x == uv.x && v.uv.y == uv.y; }) >= 3;
}

struct FrameAnalysisSource : gui::AnalysisRunSource {
  std::optional<LUMICE_DrainResult> drain = LUMICE_DrainResult{ 40, 41 };
  std::shared_ptr<const pres::AnalysisListPayload> result;
  int reads = 0;
  bool busy_during_read = false;
  std::optional<LUMICE_DrainResult> Drain() override { return drain; }
  std::shared_ptr<const pres::AnalysisListPayload> Read() override {
    ++reads;
    busy_during_read = gui::g_state.analysis_run_in_progress;
    return result;
  }
};

inline bool FinishedAnalysis() {
  LUMICE_SimLifecycleResult lifecycle{};
  LUMICE_DrainResult drain{};
  return gui::g_server && LUMICE_GetSimLifecycle(gui::g_server, &lifecycle) == LUMICE_OK &&
         LUMICE_GetDrainStatus(gui::g_server, &drain) == LUMICE_OK &&
         lifecycle.lifecycle == LUMICE_LIFECYCLE_COMPLETED && drain.drained_epoch == drain.current_epoch &&
         gui::g_state.analysis.list.Payload() && !gui::g_state.analysis_run_in_progress &&
         gui::g_state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kCompleted;
}

inline bool SameRowsAsFrame(std::uint8_t symmetry) {
  LUMICE_ResultFrame* frame = nullptr;
  if (LUMICE_AcquireResultFrame(gui::g_server, &frame) != LUMICE_OK || !frame) {
    return false;
  }
  LUMICE_RaypathAnalysisInfo info{};
  const auto info_error = LUMICE_FrameGetRaypathAnalysisInfo(frame, symmetry, &info);
  std::vector<LUMICE_RaypathHistogramEntry> rows(static_cast<size_t>(std::max(0, info.entry_count)) + 1);
  const auto rows_error = LUMICE_FrameGetRaypathAnalysis(frame, symmetry, rows.data(), info.entry_count);
  LUMICE_ReleaseResultFrame(frame);
  const auto& payload = gui::g_state.analysis.list.Payload();
  if (info_error != LUMICE_OK || rows_error != LUMICE_OK || !payload || payload->entries_symmetry != symmetry ||
      payload->info.snapshot_generation != info.snapshot_generation ||
      payload->info.other_energy != info.other_energy || payload->info.other_count != info.other_count ||
      payload->entries.size() != static_cast<size_t>(info.entry_count)) {
    return false;
  }
  for (size_t i = 0; i < payload->entries.size(); ++i) {
    const auto& actual = payload->entries[i];
    const auto& expected = rows[i];
    if (std::strcmp(actual.display, expected.display) || actual.energy != expected.energy ||
        actual.error_bound != expected.error_bound || actual.count != expected.count ||
        actual.chain_len != expected.chain_len) {
      return false;
    }
    for (int segment = 0; segment < actual.chain_len; ++segment) {
      const auto& a = actual.chain[segment];
      const auto& b = expected.chain[segment];
      if (a.crystal_id != b.crystal_id || a.segment_len != b.segment_len ||
          !std::equal(a.segment, a.segment + a.segment_len, b.segment)) {
        return false;
      }
    }
  }
  return true;
}
inline bool DragLampMarkerAndCamera(ImGuiTestContext* ctx) {
  auto& state = gui::g_state;
  ctx->SetRef("//##AnalyzePanorama");
  const auto picture = ctx->ItemInfo("mc_picture").RectFull;
  const auto center = picture.GetCenter();
  ctx->MouseMoveToPos(center);
  ctx->KeyDown(ImGuiMod_Alt);
  ctx->MouseClick(0);
  ctx->KeyUp(ImGuiMod_Alt);
  ctx->Yield(2);
  const auto roi = state.analysis.list.Parameters().cone_center;
  const auto camera = std::make_pair(state.renderer.azimuth, state.renderer.elevation);
  ctx->MouseDown(0);
  ctx->Yield(3);
  ctx->MouseMoveToPos(ImVec2(center.x + 35, center.y + 12));
  ctx->Yield(3);
  const bool marker_moved = roi != state.analysis.list.Parameters().cone_center;
  const bool camera_fixed = camera == std::make_pair(state.renderer.azimuth, state.renderer.elevation);
  ctx->MouseUp(0);
  ctx->Yield(2);
  const auto moved = state.analysis.list.Parameters().cone_center;
  ctx->MouseMoveToPos(ImVec2(center.x - 65, center.y));
  ctx->MouseDown(0);
  ctx->Yield(3);
  ctx->MouseMoveToPos(ImVec2(center.x - 30, center.y - 20));
  ctx->Yield(3);
  const bool camera_moved = camera != std::make_pair(state.renderer.azimuth, state.renderer.elevation);
  const bool marker_fixed = moved == state.analysis.list.Parameters().cone_center;
  ctx->MouseUp(0);
  ctx->Yield(2);
  ctx->LogInfo("Lamp held gestures: marker_moved=%d camera_fixed=%d camera_moved=%d marker_fixed=%d", marker_moved,
               camera_fixed, camera_moved, marker_fixed);
  return !ctx->IsError() && marker_moved && camera_fixed && camera_moved && marker_fixed;
}

inline bool CheckStoppedAnalysis(ImGuiTestContext* ctx) {
  auto& list = gui::g_state.analysis.list;
  if (!list.Payload() || list.RunStatus() != pres::AnalysisRunStatus::kStopped ||
      !SameRowsAsFrame(list.Parameters().symmetry)) {
    return false;
  }
  const auto generation = list.Payload()->info.snapshot_generation;
  const auto count = [](const auto& payload) {
    LUMICE_RayCount total = payload.info.other_count;
    for (const auto& row : payload.entries) {
      total += row.count;
    }
    return total;
  };
  const auto total = count(*list.Payload());
  ctx->LogInfo("Stopped server/table: gen=%llu symmetry=%u count=%lld", generation, list.Payload()->entries_symmetry,
               static_cast<long long>(total));
  ctx->SetRef(kList);
  for (const char* bit : { "P", "B", "D" }) {
    ctx->ItemClick(bit);
    ctx->Yield(2);
    if (ctx->IsError() || !SameRowsAsFrame(list.Parameters().symmetry) ||
        list.Payload()->info.snapshot_generation != generation || count(*list.Payload()) != total) {
      return false;
    }
    ctx->LogInfo("Stopped regroup: gen=%llu symmetry=%u count=%lld", generation, list.Payload()->entries_symmetry,
                 static_cast<long long>(count(*list.Payload())));
  }
  const auto csv = list.Csv("stopped-evidence");
  return csv.find("# run_status: Discovery stopped: partial results.") != std::string::npos &&
         csv.find("# snapshot_generation: " + std::to_string(generation)) != std::string::npos &&
         csv.find("# total_rays: " + std::to_string(total) + "\n") != std::string::npos &&
         RenderedText(ctx).find("Discovery stopped: partial results.") != std::string::npos;
}
inline void CheckStopWithoutPayload(ImGuiTestContext* ctx, bool read_error) {
  StartWorkspace(ctx);
  const WorkspaceCleanup cleanup{ ctx };
  SeedMappedScene();
  auto& state = gui::g_state;
  state.use_lamp = true;
  state.sim.infinite = false;
  state.sim.ray_num_millions = 0.01f;
  IM_CHECK(StartServer(ctx, true));
  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 41, 10);
  state.analysis.started = false;
  state.analysis.list.SetRunStatus(pres::AnalysisRunStatus::kStopping);
  const char* top_run = "//##TopBar/" ICON_FA_PLAY " Run";
  ctx->Yield(3);
  IM_CHECK(!Enabled(ctx, top_run));
  IM_CHECK(!gui::DoRun(true));
  // Control the Stop barrier's final read, independent of worker scheduling.
  // The empty server supplies a real successful present=0 API read.
  const auto absent = state.analysis.list.ReadEntries(gui::g_server, {});
  IM_CHECK(absent);
  IM_CHECK(!absent->info.present);
  gui::FinishAnalysisRun(state, read_error ? nullptr : absent, true);
  ctx->Yield(3);
  const char* status =
      read_error ? "Discovery final read failed: no result available." : "Discovery stopped: no result available.";
  IM_CHECK(state.analysis.list.RunStatus() ==
           (read_error ? pres::AnalysisRunStatus::kFailed : pres::AnalysisRunStatus::kStopped));
  IM_CHECK(!state.analysis.started);
  IM_CHECK(!state.analysis_run_in_progress);
  IM_CHECK(!state.analysis.list.Payload());
  IM_CHECK(Enabled(ctx, top_run));
  IM_CHECK(RenderedText(ctx).find(status) != std::string::npos);
  const auto csv = state.analysis.list.Csv("stopped-before-first-result");
  IM_CHECK(csv.find(std::string("# run_status: ") + status) != std::string::npos);
  IM_CHECK(csv.find("# region: none (no result)") != std::string::npos);
  IM_CHECK(
      gui::ExportAnalysisResultsCsv(GuiTestTempPath(read_error ? "stop_read_error.csv" : "stop_no_result.csv"), csv));
  IM_CHECK(CaptureWorkspace(ctx, read_error ? "stop_read_error.png" : "stop_no_result.png"));
  ctx->ItemClick(top_run);
  state.dirty = false;
  IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
  IM_CHECK_EQ(state.analysis.list.Csv("stopped-before-first-result"), csv);
}


namespace views = lumice::gui::views;
namespace fixture = lumice::test;
using Kind = gui::InspectorEdit::Kind;
struct InspectorProbe {
  std::unique_ptr<gui::AnalyzeRuntime> runtime;
  ImVec2 size{ 1520, 840 };
  bool synthetic_profile = false, synthetic_crystal = false, capture_text = false;
  bool deterministic_waits = false, waiting_for_worker = false;
  int status_mode = 0, profile_kind = 0, reach_status = -1, pole_mode = 0;
  bool crossing_ink = false, lamp_sky = false;
  std::shared_ptr<const pres::LampOverlay> lamp_override;
  views::InspectorEdits crossing_edits;
  bool clip_profile = false, other_member_fiber = true, radial_sky = false;
  ImRect footer;
  std::string text;
  std::shared_ptr<const lumice::presenter::SphereData> sphere_override;
};
inline InspectorProbe g_inspector;

inline void DrawInspectorProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime) {
    return;
  }
  // Completion waits need the runtime clock, not repeated tessellation of unchanged panes.
  if (g_inspector.waiting_for_worker) {
    g_inspector.runtime->Poll();
    return;
  }
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(g_inspector.size, ImGuiCond_Always);
  ImGui::Begin("Inspector test", nullptr, ImGuiWindowFlags_NoSavedSettings);
  auto& runtime = *g_inspector.runtime;
  if (g_inspector.lamp_sky) {
    auto data = runtime.Snapshot();
    data.lamp = g_inspector.lamp_override;
    auto input = runtime.Input();
    if (g_inspector.status_mode == 2) {
      input.faces.resize(1);
    }
    const views::InspectorFrame frame{
      runtime.Model(), input, data, runtime.Display(), runtime.Status(), g_inspector.status_mode == 1
    };
    const auto rect = views::Canvas("Lamp sky");
    views::CanvasBackground(rect);
    LUMICE_AnnotationView view{};
    view.width = static_cast<int>(views::Width(rect));
    view.height = static_cast<int>(views::Height(rect));
    view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
    view.lens_fov = 360;
    view.visible = LUMICE_VISIBLE_FULL;
    views::InspectorEdits edits;
    views::DrawAnalyzeSky(frame, view, rect, 1, 1, {}, edits);
    views::ReserveCanvas(rect);
  } else if (g_inspector.synthetic_crystal) {
    auto data = runtime.Snapshot();
    if (data.selected.profile) {
      auto& p = *data.selected.profile;
      p.context_valid = p.main.valid = true;
      for (auto& interface : p.main.interfaces) {
        interface.factor = 0.25;
        interface.reached = interface.factor_available = 1;
      }
    }
    if (g_inspector.status_mode == 1) {
      data.detail_selection.reset();
    } else if (g_inspector.status_mode == 2) {
      data.selected.expansion.reset();
      data.selected.profile->main.area = 0;
    }
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  data,
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    views::InspectorEdits edits;
    const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
    const float height = available.y - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("crystal", ImVec2(0, height));
    views::DrawInspectorCrystal(frame, runtime.crystal_press, edits);
    ImGui::EndChild();
    g_inspector.footer = ImRect(ImVec2(origin.x, origin.y + height + ImGui::GetStyle().ItemSpacing.y),
                                ImVec2(origin.x + available.x, origin.y + available.y));
    views::DrawInspectorStatus(frame, { g_inspector.footer.Min, g_inspector.footer.Max });
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else if (g_inspector.sphere_override) {
    auto data = runtime.Snapshot();
    data.sphere = g_inspector.sphere_override;
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  data,
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    views::InspectorEdits edits;
    views::DrawInspectorSphere(frame, runtime.sphere_press, edits);
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else if (g_inspector.reach_status >= 0) {
    auto data = runtime.Snapshot();
    auto model = runtime.Model();
    auto curves = model.Curves();
    curves.curves.clear();
    curves.members.resize(2);
    curves.members[0].faces = runtime.Input().faces;
    curves.members[1].faces = { 4, 2 };
    if (g_inspector.other_member_fiber) {
      lumice::presenter::Curve curve;
      curve.member_index = 1;
      curve.kind = LUMICE_ANALYZE_SKY_FIBER;
      curve.layer = lumice::presenter::CurveLayer::kFiber;
      curve.nodes.resize(1);
      curve.fiber_branch.emplace();
      curves.curves.push_back(std::move(curve));
    }
    model.Adopt(curves);
    data.active_member = 0;
    data.point.traces = curves;
    for (auto& member : data.point.traces.members) {
      auto& info = member.fiber_info.emplace();
      info.reach_status = member.faces == runtime.Input().faces ? g_inspector.reach_status : 0;
      info.component_count = member.faces == runtime.Input().faces ? 0 : 1;
      info.target_deviation_rad = 0.2;
      info.optical_deviation_min_rad = 0.6;
      info.optical_deviation_max_rad = 0.8;
    }
    data.fiber_sky = std::array<double, 3>{ 0, 1, 0 };
    auto display = runtime.Display();
    display.profile = gui::InspectorProfile::kFiber;
    const views::InspectorFrame frame{ model, runtime.Input(), data, display, "Finite search", false };
    views::InspectorEdits edits;
    ImGui::LogToBuffer();
    views::DrawInspectorProfile(frame, runtime.profile_press, edits);
    g_inspector.text = ImGui::GetCurrentContext()->LogBuffer.c_str();
    ImGui::LogFinish();
  } else if (g_inspector.synthetic_profile) {
    auto data = runtime.Snapshot();
    auto model = runtime.Model();
    {
      auto curves = model.Curves();
      for (auto& curve : curves.curves) {
        if (g_inspector.profile_kind) {
          curve.kind = g_inspector.profile_kind;
        }
        // Controlled scale fixture: open, increasing-azimuth coordinates.
        curve.coverage.closed = 0;
        for (size_t i = 0; i < curve.nodes.size(); ++i) {
          curve.nodes[i].sky[0] = std::cos(i * 0.001);
          curve.nodes[i].sky[1] = std::sin(i * 0.001);
        }
      }
      model.Adopt(std::move(curves));
      const auto selected = *runtime.Model().Selection().arc;
      model.SelectArcNode(selected.curve, selected.node);
    }
    for (auto& [index, details] : data.profiles) {
      for (size_t i = 0; i < details.nodes.size(); ++i) {
        auto& node = details.nodes[i];
        node.profile.emplace();
        auto& p = *node.profile;
        p.context_valid = true;
        p.log_rho.value = -200 * std::log(10.0);
        p.main.valid = true;
        p.main.area_status = 0;
        p.main.area = 0.1;
        p.main.transmission = i > details.nodes.size() / 3 && i < 2 * details.nodes.size() / 3 ? 0 : 0.01;
        p.geometry.status = 1;
        p.geometry.inverse_normal_jacobian = 0.001;
        p.geometry.lateral_beta = -0.001;
        p.geometry.fold_concentration = 0.001;
        if (g_inspector.pole_mode) {
          p.log_rho.value = 0;
          p.main.transmission = 0.01;
          if (i == details.nodes.size() / 2) {
            p.geometry.status = g_inspector.pole_mode == 1 ? 5 : 2;
          }
        }
        if (g_inspector.clip_profile) {
          p.main.area = i == 2 ? 3e-10 : i == 3 ? 0.5e-10 : i == 8 ? 0.1 : std::numeric_limits<double>::quiet_NaN();
        }
      }
    }
    views::InspectorEdits edits;
    const views::InspectorFrame frame{
      model, runtime.Input(), data, runtime.Display(), runtime.Status(), runtime.Busy()
    };
    ImGui::BeginChild("profile", ImVec2(0, 0), ImGuiChildFlags_Borders);
    views::DrawInspectorProfile(frame, runtime.profile_press, edits);
    ImGui::EndChild();
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else {
    if (g_inspector.capture_text) {
      ImGui::LogToBuffer();
    }
    views::DrawPathInspector(
        runtime, g_inspector.radial_sky ?
                     views::InspectorSkyDraw{ [](const views::InspectorFrame& frame, gui::components::CanvasRect rect,
                                                 gui::components::PressCapture& press, views::InspectorEdits& edits) {
                       views::CanvasBackground(rect);
                       const gui::components::InputRoute route{ "pick", rect };
                       const auto event =
                           gui::components::RouteCanvasInput("radial_sky_pick", rect, { { &route, 1 } }, press);
                       const auto hover = gui::components::CanvasHover();
                       LUMICE_AnnotationView view{};
                       view.width = static_cast<int>(views::Width(rect));
                       view.height = static_cast<int>(views::Height(rect));
                       view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
                       view.lens_fov = 360;
                       view.visible = LUMICE_VISIBLE_FULL;
                       gui::components::PickRequest pick;
                       pick.position = hover ? *hover : event.position;
                       pick.hovered = hover.has_value();
                       pick.admitted = event.stationary_release;
                       views::DrawAnalyzeSky(frame, view, rect, 1, 1, pick, edits);
                     } } :
                     views::InspectorSkyDraw{});
    if (g_inspector.capture_text) {
      g_inspector.text = ImGui::GetCurrentContext()->LogBuffer.c_str();
      ImGui::LogFinish();
      if (g_inspector.deterministic_waits) {
        g_inspector.capture_text = false;
      }
    }
  }
  ImGui::End();
}
// A controlled coincidence probe: identical ordinary geometry with reference ink above it.
// Only the drawing input is synthetic; routing, projection and pick resolution are product code.
inline void DrawGrazingCrossingProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime)
    return;
  auto& runtime = *g_inspector.runtime;
  runtime.Poll();
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(1460, 800), ImGuiCond_Always);
  ImGui::Begin("Inspector crossing", nullptr, ImGuiWindowFlags_NoSavedSettings);
  auto model = runtime.Model();
  model.ChooseSkeleton(lumice::presenter::Skeleton::kLowitz);
  model.Adopt(runtime.Model().Curves());
  const auto selection = runtime.Model().Selection().arc;
  if (selection)
    model.SelectArcNode(selection->curve, selection->node);
  auto data = runtime.Snapshot();
  auto overlay = std::make_shared<lumice::presenter::GrazingOverlay>();
  auto& report = overlay->reports.emplace_back();
  for (const auto& curve : model.Curves().curves) {
    if (curve.tir)
      continue;
    for (int kind : { LUMICE_ANALYZE_ENTRY_GRAZING, LUMICE_ANALYZE_EXIT_GRAZING }) {
      auto piece = std::make_shared<lumice::presenter::BoundaryPiece>();
      piece->arc.kind = kind;
      piece->arc.step = kind == LUMICE_ANALYZE_ENTRY_GRAZING ? 0 : 1;
      for (const auto& node : curve.nodes) {
        LUMICE_AnalyzeBoundaryNode value{};
        value.geometry = node;
        piece->nodes.push_back(value);
      }
      report.pieces.push_back(std::move(piece));
    }
  }
  data.grazing = overlay;
  auto display = runtime.Display();
  display.entry_grazing = display.exit_grazing = g_inspector.crossing_ink;
  const views::InspectorFrame frame{ model, runtime.Input(), data, display, runtime.Status(), false };
  const auto rect = views::Canvas("Controlled coincident optical ink / ordinary selection");
  views::CanvasBackground(rect);
  const gui::components::InputRoute route{ "pick", rect };
  const auto event = gui::components::RouteCanvasInput("crossing_pick", rect, { { &route, 1 } }, runtime.sphere_press);
  const auto hover = gui::components::CanvasHover();
  LUMICE_AnnotationView view{};
  view.width = static_cast<int>(views::Width(rect));
  view.height = static_cast<int>(views::Height(rect));
  view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
  view.lens_fov = 360;
  view.visible = LUMICE_VISIBLE_FULL;
  gui::components::PickRequest pick;
  pick.position = hover ? *hover : event.position;
  pick.hovered = hover.has_value();
  pick.admitted = event.stationary_release;
  views::InspectorEdits edits;
  views::DrawAnalyzeSky(frame, view, rect, 1, 1, pick, edits);
  if (pick.admitted)
    g_inspector.crossing_edits = std::move(edits);
  ImGui::End();
}

using lumice::test::DrawnAscii;
// One submitted frame publishes layout/draw data; input helpers already submit their own events.
inline void InspectorFrame(ImGuiTestContext* ctx, int legacy_frames = 2) {
  if (g_inspector.deterministic_waits) {
    ctx->SleepNoSkip(1.0f / 60, 1.0f / 60);
  } else {
    ctx->Yield(legacy_frames);
  }
}
// MouseMove/Down/Up already submit their event frames; only legacy cases need extra settling.
inline void InspectorInputSettled(ImGuiTestContext* ctx) {
  if (!g_inspector.deterministic_waits) {
    ctx->Yield(2);
  }
}
template <typename Ready>
inline bool InspectorUntil(ImGuiTestContext* ctx, const char* condition, Ready ready) {
  // The whole-case watchdog owns the budget; this is only a per-condition hang safety net.
  const auto start = std::chrono::steady_clock::now();
  const auto timeout = std::chrono::duration<double>(std::max(180.0f, ctx->EngineIO->ConfigWatchdogKillTest));
  ctx->LogInfo("Inspector wait: %s", condition);
  while (!ctx->IsError() && !ready() && std::chrono::steady_clock::now() - start < timeout) {
    if (g_inspector.waiting_for_worker) {
      // Fixed-dt frame pumping is unthrottled; only async completion waits need
      // real pacing. Input, text and framebuffer waits retain their frame clock.
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    InspectorFrame(ctx);
  }
  return !ctx->IsError() && ready();
}
// Observe section cost without imposing another case budget or changing the frame clock.
struct InspectorSections {
  ImGuiTestContext* ctx;
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now(), previous = start;
  const char* section = "startup";
  void Next(const char* next) {
    const auto now = std::chrono::steady_clock::now();
    ctx->LogInfo("Inspector section: %s wall=%.3fs total=%.3fs", section,
                 std::chrono::duration<double>(now - previous).count(),
                 std::chrono::duration<double>(now - start).count());
    previous = now;
    section = next;
  }
  ~InspectorSections() { Next("finished"); }
};
inline bool WaitInspector(ImGuiTestContext* ctx) {
  bool ready = false;
  {
    struct WorkerWait {
      WorkerWait() { g_inspector.waiting_for_worker = true; }
      ~WorkerWait() { g_inspector.waiting_for_worker = false; }
    } wait;
    ready = InspectorUntil(ctx, "worker completion", [] { return !g_inspector.runtime->Busy(); });
  }
  if (ready) {
    InspectorFrame(ctx);  // Publish the completed snapshot before inspecting its ink.
  }
  return ready;
}
inline bool CaptureInspector(ImGuiTestContext* ctx, const char* name) {
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  if (g_inspector.deterministic_waits) {
    if (!InspectorUntil(ctx, "framebuffer capture", [] { return g_fullframe_capture.done.load(); })) {
      return false;
    }
  } else {
    for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
      ctx->Yield();
    }
  }
  if (!g_fullframe_capture.done.load()) {
    return false;
  }
  return lumice::test::SavePng(GuiTestTempPath(name).string().c_str(), g_fullframe_capture.pixels.data(),
                               g_fullframe_capture.width, g_fullframe_capture.height, 4);
}
inline std::string InspectorText(ImGuiTestContext* ctx) {
  g_inspector.capture_text = true;
  if (g_inspector.deterministic_waits) {
    InspectorUntil(ctx, "submitted text", [] { return !g_inspector.capture_text; });
  } else {
    ctx->Yield(2);
  }
  g_inspector.capture_text = false;
  return g_inspector.text;
}
inline bool ProfileCursor(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const auto& runtime = *g_inspector.runtime;
  const auto selected = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selected.curve];
  std::vector<lumice::presenter::InspectorPlotSample> samples;
  const auto& data = runtime.Snapshot().profiles.at(selected.curve);
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    samples.push_back(lumice::presenter::InspectorSample(curve, data, i, runtime.Display().collapsed_density));
  }
  const auto layout = lumice::presenter::MakeInspectorPlotLayout(curve, samples);
  const double fraction = layout.DisplayX(curve.nodes[selected.node].arclength) / layout.length;
  const double x = plot.RectFull.Min.x + fraction * plot.RectFull.GetWidth() + 0.5;
  bool top = false, bottom = false;
  for (const auto& v : plot.Window->DrawList->VtxBuffer) {
    if (v.col == ImGui::GetColorU32(ImGuiCol_Text) && std::abs(v.pos.x - x) < gui::UiPx(2)) {
      top |= std::abs(v.pos.y - plot.RectFull.Min.y) < gui::UiPx(2);
      bottom |= std::abs(v.pos.y - plot.RectFull.Max.y) < gui::UiPx(2);
    }
  }
  return top && bottom;
}
inline void StartInspector(ImGuiTestContext* ctx) {
  ResetTestState();
  g_inspector = {};
  g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
  auto input = fixture::InspectorPrism();
  input.wavelength_indices.resize(1);
  input.law.latitude = { 2, 0, 5 };
  input.law.roll = { 2, 0, 5 };
  g_inspector.runtime->Open(std::move(input));
  ctx->Yield(2);
  ctx->SetRef("Inspector test");
}
// Count actual profile ink, not just the short colored legend strokes.
inline int ProfileInk(ImGuiTestContext* ctx, ImU32 color) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return 0;
  }
  int count = 0;
  for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && plot.RectFull.Contains(vertex.pos)) {
      ++count;
    }
  }
  return count;
}
inline bool FactorAt(ImGuiTestContext* ctx, ImU32 color, double fraction) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  double sum = 0;
  int count = 0;
  for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && plot.RectFull.Contains(vertex.pos)) {
      sum += vertex.pos.y;
      ++count;
    }
  }
  // ImDrawList::AddLine applies its documented half-pixel stroke alignment.
  const double expected = plot.RectFull.Min.y + fraction * plot.RectFull.GetHeight() + 0.5;
  ctx->LogInfo("Factor %08x: vertices=%d; y=%g; expected=%g; window=%s", color, count, count ? sum / count : -1,
               expected, plot.Window->Name);
  return count > 8 && std::abs(sum / count - expected) < 0.1;
}
inline bool GapIsEmpty(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  const auto& runtime = *g_inspector.runtime;
  const auto selected = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selected.curve];
  const auto n = curve.nodes.size();
  if (n < 12) {
    return false;
  }
  const double first = curve.nodes.front().arclength, span = curve.nodes.back().arclength - first;
  const float left = plot.RectFull.Min.x + plot.RectFull.GetWidth() * (curve.nodes[n / 3 + 2].arclength - first) / span;
  const float right =
      plot.RectFull.Min.x + plot.RectFull.GetWidth() * (curve.nodes[2 * n / 3 - 2].arclength - first) / span;
  const auto& draw = *plot.Window->DrawList;
  const auto rgb = IM_COL32(0, 168, 136, 0);
  for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
    float lo = plot.RectFull.Max.x, hi = plot.RectFull.Min.x;
    bool factor = true;
    for (int j = 0; j < 3; ++j) {
      const auto& vertex = draw.VtxBuffer[draw.IdxBuffer[i + j]];
      factor &= (vertex.col & 0x00ffffffu) == rgb;
      lo = std::min(lo, vertex.pos.x);
      hi = std::max(hi, vertex.pos.x);
    }
    if (factor && ((lo < left && hi > right) || (lo > left && hi < right))) {
      return false;
    }
  }
  return true;
}
inline bool FiberHasProfileSegments(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  const auto& draw = *plot.Window->DrawList;
  const auto geometry_rgb = IM_COL32(210, 142, 5, 0);
  for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
    float lo = plot.RectFull.Max.x, hi = plot.RectFull.Min.x;
    bool geometry = true;
    for (int j = 0; j < 3; ++j) {
      const auto& vertex = draw.VtxBuffer[draw.IdxBuffer[i + j]];
      geometry &= (vertex.col & 0x00ffffffu) == geometry_rgb && plot.RectFull.Contains(vertex.pos);
      lo = std::min(lo, vertex.pos.x);
      hi = std::max(hi, vertex.pos.x);
    }
    // A real native interval spans more than a singleton glyph's diameter.
    if (geometry && hi - lo > gui::UiPx(8)) {
      return true;
    }
  }
  return false;
}
inline std::vector<ImVec2> MeshInk(ImGuiTestContext* ctx) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit");
  std::vector<ImVec2> result;
  if (!canvas.Window) {
    return result;
  }
  const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  for (const auto& vertex : canvas.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && canvas.RectFull.Contains(vertex.pos)) {
      result.emplace_back(vertex.pos.x - canvas.RectFull.Min.x, vertex.pos.y - canvas.RectFull.Min.y);
    }
  }
  return result;
}
// The three-color fixture has one straight segment per role. Its vertex cloud's
// principal axis recovers stroke width independently of the view's energy mapping.
inline double RayStrokeWidth(ImGuiTestContext* ctx, ImU32 color) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit");
  std::vector<ImVec2> points;
  ImVec2 center{};
  for (const auto& v : canvas.Window->DrawList->VtxBuffer) {
    if (v.col == color && canvas.RectFull.Contains(v.pos)) {
      points.push_back(v.pos);
      center.x += v.pos.x;
      center.y += v.pos.y;
    }
  }
  if (points.empty()) {
    return 0;
  }
  center.x /= points.size();
  center.y /= points.size();
  double xx = 0, yy = 0, xy = 0;
  for (const auto p : points) {
    const double x = p.x - center.x, y = p.y - center.y;
    xx += x * x;
    yy += y * y;
    xy += x * y;
  }
  const double angle = std::atan2(2 * xy, xx - yy) / 2;
  double lo = 1e10, hi = -lo;
  for (const auto p : points) {
    const double distance = -std::sin(angle) * (p.x - center.x) + std::cos(angle) * (p.y - center.y);
    lo = std::min(lo, distance);
    hi = std::max(hi, distance);
  }
  return hi - lo;
}

inline bool SameInk(const std::vector<ImVec2>& a, const std::vector<ImVec2>& b) {
  if (a.empty() || a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::abs(a[i].x - b[i].x) > 0.01 || std::abs(a[i].y - b[i].y) > 0.01) {
      return false;
    }
  }
  return true;
}
inline bool DragDivider(ImGuiTestContext* ctx, const char* id, ImVec2 delta, int ratio) {
  const double before = g_inspector.runtime->Display().splits[ratio];
  const auto divider = ctx->ItemInfo(id);
  if (!divider.Window) {
    return false;
  }
  const auto center = divider.RectFull.GetCenter();
  ctx->MouseMoveToPos(center);
  ctx->MouseDown(0);
  InspectorInputSettled(ctx);
  ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
  InspectorInputSettled(ctx);
  ctx->MouseUp(0);
  InspectorFrame(ctx);
  return std::abs(g_inspector.runtime->Display().splits[ratio] - before) > 0.01;
}

// Independent default-frame projection: only used after a real double-click reset.
inline ImVec2 SpherePosition(ImGuiTestContext* ctx, const double* u, double& depth) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit").RectFull;
  const auto& target = g_inspector.runtime->Snapshot().sphere->default_target;
  const int axis = static_cast<int>(
      std::min_element(target.begin(), target.end(), [](double a, double b) { return std::abs(a) < std::abs(b); }) -
      target.begin());
  std::array<double, 3> right{}, up{};
  right[(axis + 1) % 3] = -target[(axis + 2) % 3];
  right[(axis + 2) % 3] = target[(axis + 1) % 3];
  const double norm = std::hypot(right[0], right[1], right[2]);
  for (auto& v : right) {
    v /= norm;
  }
  for (int j = 0; j < 3; ++j) {
    up[j] = target[(j + 1) % 3] * right[(j + 2) % 3] - target[(j + 2) % 3] * right[(j + 1) % 3];
  }
  double x = 0, y = 0;
  depth = 0;
  for (int j = 0; j < 3; ++j) {
    x += right[j] * u[j];
    y += up[j] * u[j];
    depth += target[j] * u[j];
  }
  const float radius = 0.40f * std::min(sphere.GetWidth(), sphere.GetHeight());
  return ImVec2(sphere.GetCenter().x + radius * x, sphere.GetCenter().y - radius * y);
}
inline int SphereInk(ImGuiTestContext* ctx, ImU32 color) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit");
  int count = 0;
  for (const auto& vertex : sphere.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && sphere.RectFull.Contains(vertex.pos)) {
      ++count;
    }
  }
  return count;
}
inline void ToggleProfileOverlay(ImGuiTestContext* ctx) {
  ctx->ItemClick("**/###profile_overlays");
  ctx->SetRef("//$FOCUSED");
  ctx->ItemClick("###tir_markers");
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->SetRef("Inspector test");
  InspectorFrame(ctx);
}


inline bool DestructiveCommand(ImGuiTestContext* ctx, const char* ref, const char* caption) {
  const auto item = ctx->ItemInfo(ref);
  gui::PushDestructiveStyle();
  const auto color = ImGui::GetColorU32(ImGuiCol_Button);
  gui::PopDestructiveStyle();
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  return item.Window && std::string(item.DebugLabel).find(std::string(caption) + "###command") != std::string::npos &&
         std::any_of(item.Window->DrawList->VtxBuffer.begin(), item.Window->DrawList->VtxBuffer.end(),
                     [&](const auto& v) {
                       return item.RectFull.Contains(v.pos) && v.uv.x == uv.x && v.uv.y == uv.y && v.col == color;
                     });
}
inline void ToggleSphereOverlay(ImGuiTestContext* ctx, const char* key) {
  const auto canvas = ctx->ItemInfo("**/sphere_orbit");
  ctx->ItemClick(ImHashStr("Overlays", 0, canvas.Window->ID));
  ctx->SetRef("//$FOCUSED");
  ctx->ItemClick((std::string("###") + key).c_str());
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->SetRef("Inspector test");
  ctx->Yield(2);
}
inline bool SphereCursor(ImGuiTestContext* ctx, ImVec2 center) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit");
  const auto& draw = *sphere.Window->DrawList;
  const auto text = ImGui::GetColorU32(ImGuiCol_Text);
  // The filled cursor covers a disk, unlike a dense polyline whose vertices can
  // coincidentally lie on the marker's radius. Inspect opaque triangle coverage.
  for (int direction = 0; direction < 8; ++direction) {
    const double angle = direction * 3.14159265358979323846 / 4;
    const ImVec2 p(center.x + gui::UiPx(2) * std::cos(angle), center.y + gui::UiPx(2) * std::sin(angle));
    bool covered = false;
    for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
      const auto& a = draw.VtxBuffer[draw.IdxBuffer[i]];
      const auto& b = draw.VtxBuffer[draw.IdxBuffer[i + 1]];
      const auto& c = draw.VtxBuffer[draw.IdxBuffer[i + 2]];
      if (a.col != text || b.col != text || c.col != text) {
        continue;
      }
      const auto side = [](ImVec2 a, ImVec2 b, ImVec2 p) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
      };
      const float area = side(a.pos, b.pos, c.pos);
      if (std::abs(area) > 1e-5f && side(a.pos, b.pos, p) * area >= 0 && side(b.pos, c.pos, p) * area >= 0 &&
          side(c.pos, a.pos, p) * area >= 0) {
        covered = true;
        break;
      }
    }
    if (!covered) {
      return false;
    }
  }
  return true;
}

inline bool VerticalLegend(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const char* keys[]{ "rho", "area", "transmission", "geometry", "total", "rgb_tp" };
  float bottom = 0;
  for (const auto* key : keys) {
    const auto path = std::string("**/factors/") + key + "/" + key + "/###command";
    const auto chip = ctx->ItemInfo(path.c_str());
    if (!chip.Window || chip.RectFull.Min.x <= plot.RectFull.Max.x || chip.RectFull.Min.y < bottom ||
        !chip.Window->ClipRect.Contains(chip.RectFull)) {
      return false;
    }
    bottom = chip.RectFull.Max.y;
  }
  return true;
}
inline bool ScrubSized(ImGuiTestContext* ctx, ImVec2 size, float from, float to) {
  auto& runtime = *g_inspector.runtime;
  const auto previous = runtime.Model().Selection().arc;
  const auto revision = runtime.Revision();
  g_inspector.size = size;
  InspectorFrame(ctx, 3);
  if (!previous || !ctx->ItemExists("**/profile_scrub")) {
    return false;
  }
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  ctx->LogInfo("Inspector %.0fx%.0f: plot %.0fx%.0f; fully visible=%d", size.x, size.y, plot.RectFull.GetWidth(),
               plot.RectFull.GetHeight(), plot.Window && plot.Window->ClipRect.Contains(plot.RectFull));
  // A submitted but clipped/sliver-sized item is not an operable profile.
  if (!VerticalLegend(ctx) || !plot.Window || plot.RectFull.GetHeight() < gui::UiPx(80) ||
      plot.RectFull.GetWidth() < gui::UiPx(160) || !plot.Window->ClipRect.Contains(plot.RectFull)) {
    return false;
  }
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * from, plot.RectFull.GetCenter().y));
  ctx->MouseDown(0);
  InspectorInputSettled(ctx);
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * to, plot.RectFull.GetCenter().y));
  InspectorInputSettled(ctx);
  ctx->MouseUp(0);
  if (!WaitInspector(ctx)) {
    return false;
  }
  const auto selected = runtime.Model().Selection().arc;
  const auto details = runtime.Snapshot().detail_selection;
  if (!selected || selected->node == previous->node || runtime.Revision() <= revision || !details ||
      details->curve != selected->curve || details->node != selected->node) {
    return false;
  }
  const auto& node = runtime.Model().Curves().curves[selected->curve].nodes[selected->node];
  const std::array<double, 3> sky{ node.sky[0], node.sky[1], node.sky[2] };
  return runtime.Model().Selection().sky && *runtime.Model().Selection().sky == sky;
}
// Both collapsed scenes exercise the same scrub, spectral and fiber-return contract.
inline void CollapsedInspectorScene(ImGuiTestContext* ctx, InspectorSections& sections, double height, double altitude,
                                    const char* prefix) {
  auto& runtime = *g_inspector.runtime;
  auto input = fixture::InspectorPrism(true);
  input.shape.height = input.ensemble.height.center = height;
  input.faces = { 3, 1, 6 };
  input.law.latitude = { 0, 0, 0 };
  input.ensemble.zenith = { 0, 90, 0 };
  const double angle = altitude * 3.14159265358979323846 / 180;
  input.sun = { std::cos(angle), 0, std::sin(angle) };
  runtime.Open(input);
  IM_CHECK(WaitInspector(ctx));
  int ci = -1, open = -1, closed = -1;
  for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
    const auto& c = runtime.Model().Curves().curves[i];
    if (c.kind != LUMICE_ANALYZE_COLLAPSED_2D) {
      continue;
    }
    double peak = 0;
    open = closed = -1;
    for (int n = 0; n < static_cast<int>(c.nodes.size()); ++n) {
      LUMICE_AnalyzeCollapsedSummary s{};
      LUMICE_AnalyzeGetCurveCollapsedSummary(runtime.Model().Curves().members[c.member_index].source.get(),
                                             c.source_curve, n, &s);
      if (s.integral > peak) {
        peak = s.integral;
        open = n;
      }
      if (!s.corridor_open && (closed < 0 || std::abs(n - static_cast<int>(c.nodes.size() / 2)) <
                                                 std::abs(closed - static_cast<int>(c.nodes.size() / 2)))) {
        closed = n;
      }
    }
    if (open >= 0 && (height == 1 || closed >= 0)) {
      ci = i;
      break;
    }
  }
  IM_CHECK(ci >= 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, ci, open));
  IM_CHECK(WaitInspector(ctx));
  const auto scrub = [&](int node) {
    InspectorFrame(ctx);
    const auto item = ctx->ItemInfo("**/profile_scrub");
    if (!item.Window || !item.Window->ClipRect.Contains(item.RectFull)) {
      return false;
    }
    const auto& c = runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve];
    const double fraction =
        (c.nodes[node].arclength - c.nodes.front().arclength) / (c.nodes.back().arclength - c.nodes.front().arclength);
    const double target = c.nodes[node].arclength;
    const double pixel = (c.nodes.back().arclength - c.nodes.front().arclength) / item.RectFull.GetWidth();
    ctx->MouseMoveToPos(ImVec2(item.RectFull.Min.x + item.RectFull.GetWidth() * fraction, item.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    InspectorInputSettled(ctx);
    ctx->MouseUp(0);
    if (!WaitInspector(ctx)) {
      return false;
    }
    InspectorFrame(ctx);
    const auto selected = *runtime.Model().Selection().arc;
    const auto& updated = runtime.Model().Curves().curves[selected.curve];
    return std::abs(updated.nodes[selected.node].arclength - target) <= pixel && ProfileCursor(ctx);
  };
  sections.Next(height == 1 ? "column scrub, spectral events and Q2" : "thin column scrub and Q2");
  const auto capture = [&](const char* stage) {
    return CaptureInspector(ctx, (std::string(prefix) + stage + ".png").c_str());
  };
  if (height < 1) {
    IM_CHECK(scrub(closed));
    IM_CHECK(runtime.Snapshot().collapsed && !runtime.Snapshot().collapsed->summary.witness_open);
    IM_CHECK_EQ(runtime.Snapshot().collapsed->summary.integral, 0);
    IM_CHECK(!runtime.Snapshot().selected.expansion);
    IM_CHECK_EQ(RayStrokeWidth(ctx, gui::viz::kCrystalEntry), 0);
    IM_CHECK(capture("_closed"));
    const auto closed_arc = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].collapsed_fiber);
    IM_CHECK(runtime.Snapshot().fiber_sky.has_value());
    IM_CHECK(
        std::none_of(runtime.Model().Curves().curves.begin(), runtime.Model().Curves().curves.end(), [](const auto& c) {
          return c.kind == LUMICE_ANALYZE_SKY_FIBER && lumice::presenter::InspectorCurveSelectable(c);
        }));
    IM_CHECK(InspectorText(ctx).find("Fiber (Q^2)") != std::string::npos);
    IM_CHECK(!ctx->ItemInfo("**/factors/geometry/geometry/###command", ImGuiTestOpFlags_NoError).Window);
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(capture("_closed_fallback"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, closed_arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, closed_arc.node);
  }
  IM_CHECK(scrub(open));
  IM_CHECK(runtime.Snapshot().collapsed->summary.witness_open);
  IM_CHECK(runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0);
  IM_CHECK(RayStrokeWidth(ctx, gui::viz::kCrystalEntry) > 0);
  IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
  IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
  {
    const auto plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(plot.RectFull.GetCenter());
    InspectorFrame(ctx);
    const auto* tooltip = ImGui::FindWindowByName("##Tooltip_00");
    IM_CHECK(tooltip && tooltip->Active);
    const auto text = DrawnAscii(*tooltip->DrawList, tooltip->InnerRect);
    IM_CHECK(text.find("<A>=") != std::string::npos && text.find("T_bar_A=") != std::string::npos);
    IM_CHECK(text.find("1/J=") == std::string::npos);
    IM_CHECK(text.find("Whole-fiberaverages") != std::string::npos);
    IM_CHECK(text.find("notafiber-integratedcutoff") == std::string::npos);
  }
  if (height == 1) {
    IM_CHECK(runtime.Snapshot().sphere && !runtime.Snapshot().sphere->spectral_requested);
    ctx->ItemClick("**/bottom_view/sky/###command");
    ToggleProfileOverlay(ctx);
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(!runtime.Snapshot().profiles.at(ci).spectral_events.empty());
    const auto event = runtime.Snapshot().profiles.at(ci).spectral_events.front();
    const auto& curve = runtime.Model().Curves().curves[ci];
    const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
    const float x = plot.Min.x + plot.GetWidth() * (event.node.arclength - curve.nodes.front().arclength) /
                                     (curve.nodes.back().arclength - curve.nodes.front().arclength);
    ctx->MouseMoveToPos(ImVec2(x, plot.Min.y + gui::UiPx(7 + 12 * (event.wavelength_index % 2))));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->ItemClick("**/bottom_view/sphere/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && !runtime.Display().rgb_transmission);
    IM_CHECK(runtime.Snapshot().sphere->spectral_requested);
    IM_CHECK_EQ(runtime.Snapshot().sphere->wavelength_kinks.size(), 2u);
    // The other wavelength has no highlighted dot: its colored ink must be TIR rays.
    IM_CHECK(SphereInk(ctx, views::SpectralColor(1 - event.wavelength_index, 2)) > 8);
    ToggleProfileOverlay(ctx);
  }
  ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
  IM_CHECK(capture("_open"));
  if (height == 1) {
    const auto events = runtime.Snapshot().profiles.at(ci).spectral_events;
    IM_CHECK_EQ(events.size(), 4u);
    const auto& nodes = runtime.Model().Curves().curves[ci].nodes;
    const auto& mark = events.front();
    const auto event_position = [&] {
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      const float x = plot.Min.x + plot.GetWidth() * (mark.node.arclength - nodes.front().arclength) /
                                       (nodes.back().arclength - nodes.front().arclength);
      return ImVec2(x, plot.Min.y + gui::UiPx(7 + 12 * (mark.wavelength_index % 2)));
    };
    IM_CHECK(!runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().hovered_event, -1);
    const auto color = views::SpectralColor(mark.wavelength_index, 2);
    const int hidden_ink = ProfileInk(ctx, color);
    ToggleProfileOverlay(ctx);
    IM_CHECK(WaitInspector(ctx));
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    IM_CHECK(ProfileInk(ctx, color) > hidden_ink);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && !runtime.Display().rgb_transmission);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    IM_CHECK(ProfileInk(ctx, color) > hidden_ink);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().active_event >= 0);
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  runtime.Snapshot(),
                                       runtime.Display(), runtime.Status(), false };
    const auto* active = views::HighlightedEvent(frame);
    IM_CHECK(active && active->face_id == mark.face_id);
    IM_CHECK(InspectorText(ctx).find(views::SpectralLabel(*active, 2)) != std::string::npos);
    IM_CHECK(SphereInk(ctx, views::SpectralColor(active->wavelength_index, 2)) > 8);
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(capture("_spectral_event"));
    ToggleProfileOverlay(ctx);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    // Restore the open section before entering Q²; an event can be exactly at a closed corridor.
    IM_CHECK(scrub(open));
  }
  ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
  InspectorFrame(ctx);
  sections.Next(height == 1 ? "column Q2 and SO3 return" : "thin column Q2 and SO3 return");
  const auto arc = *runtime.Model().Selection().arc;
  const auto arc_sky = runtime.Model().Selection().sky;
  const auto inspect = ctx->ItemInfo("**/profile_context/fiber/###command");
  IM_CHECK(inspect.Window && inspect.Window->ClipRect.Contains(inspect.RectFull));
  ctx->MouseMoveToPos(inspect.RectFull.GetCenter());
  ctx->MouseClick(0);
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  const auto fiber_cursor = *runtime.Model().Selection().arc;
  const auto& fiber_curve = runtime.Model().Curves().curves[fiber_cursor.curve];
  IM_CHECK_EQ(fiber_curve.kind, LUMICE_ANALYZE_SKY_FIBER);
  IM_CHECK(fiber_curve.fiber_membership == lumice::presenter::FiberDomainMembership::kInFamily);
  IM_CHECK(!fiber_curve.collapsed_fiber);
  IM_CHECK(runtime.Snapshot().collapsed_origin.has_value());
  IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->curve, arc.curve);
  IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->node, arc.node);
  IM_CHECK(runtime.Snapshot().profiles.count(fiber_cursor.curve) == 1);
  IM_CHECK(InspectorText(ctx).find("Fiber (Q^2)") != std::string::npos);
  IM_CHECK(InspectorText(ctx).find("1/J") != std::string::npos);
  IM_CHECK(ctx->ItemInfo("**/factors/geometry/geometry/###command").Window);
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  IM_CHECK(!ctx->ItemInfo(ImHashStr("###selector", 0, ImHashStr("fiber_domain", 0, plot.Window->ID)),
                          ImGuiTestOpFlags_NoError)
                .Window);
  IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);  // Native 1/J ink, not just a legend.
  const auto close_sky = [&](const auto& sky) {
    return sky && std::equal(sky->begin(), sky->end(), arc_sky->begin(),
                             [](double a, double b) { return std::abs(a - b) < 1e-8; });
  };
  IM_CHECK(close_sky(runtime.Snapshot().fiber_sky));
  IM_CHECK(capture("_unified_fiber"));
  ctx->ItemClick("**/profile_context/arc/###command");
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  IM_CHECK_EQ(runtime.Model().Selection().arc->curve, arc.curve);
  IM_CHECK_EQ(runtime.Model().Selection().arc->node, arc.node);
  IM_CHECK(runtime.Model().Selection().sky == arc_sky);
  IM_CHECK(ProfileCursor(ctx));
  if (height == 1) {
    // A completed SO(3) query must not label a different base node's Q^2 section.
    const auto old_so3_sky = runtime.Snapshot().fiber_sky;
    IM_CHECK(old_so3_sky.has_value());
    const auto& target = runtime.Model().Curves().curves[arc.curve].nodes.at(20);
    const std::array<double, 3> target_sky{ target.sky[0], target.sky[1], target.sky[2] };
    IM_CHECK(std::abs(target_sky[0] - (*old_so3_sky)[0]) > 0.1);
    IM_CHECK(scrub(20));
    const auto next_arc = *runtime.Model().Selection().arc;
    IM_CHECK_EQ(next_arc.node, 20);
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].kind, LUMICE_ANALYZE_SKY_FIBER);
    IM_CHECK(runtime.Snapshot().fiber_sky != old_so3_sky);
    IM_CHECK(runtime.Snapshot().collapsed_origin.has_value());
    IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->curve, next_arc.curve);
    IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->node, next_arc.node);
    IM_CHECK(runtime.Model().Selection().sky.has_value());
    const auto& selected_sky = *runtime.Model().Selection().sky;
    const double error = std::hypot(std::hypot(selected_sky[0] - target_sky[0], selected_sky[1] - target_sky[1]),
                                    selected_sky[2] - target_sky[2]);
    IM_CHECK(error < 1e-8);
    char title[128];
    const double altitude =
        std::atan2(target_sky[2], std::hypot(target_sky[0], target_sky[1])) * 180 / 3.14159265358979323846;
    const double azimuth = std::atan2(target_sky[1], target_sky[0]) * 180 / 3.14159265358979323846;
    std::snprintf(title, sizeof(title), "Fiber (Q^2) @ alt %.1f\xC2\xB0, az %.1f\xC2\xB0", altitude, azimuth);
    IM_CHECK(InspectorText(ctx).find(title) != std::string::npos);
    IM_CHECK(capture("_q2_reentered"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, next_arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, next_arc.node);
  }
}


// Project the actual expanded body contact through the public camera math, independently
// of the view's hover candidates. The test then drives a real canvas mouse event.
inline ImVec2 CrystalContactPosition(ImGuiTestContext* ctx, int step) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit").RectFull;
  const auto& runtime = *g_inspector.runtime;
  const auto& data = runtime.Snapshot();
  const auto selected = *runtime.Model().Selection().arc;
  const auto& node = runtime.Model().Curves().curves[selected.curve].nodes[selected.node];
  double radius = 0;
  for (int i = 0; i < data.mesh.vertex_count; ++i) {
    const auto* v = data.mesh.vertices + 3 * i;
    radius = std::max<double>(radius, std::hypot(v[0], std::hypot(v[1], v[2])));
  }
  float model[16]{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      model[4 * j + i] = (runtime.Display().crystal_frame == 0 ? node.pose[3 * i + j] : (i == j ? 1.0 : 0.0)) / radius;
    }
  }
  model[15] = 1;
  const double yaw = runtime.Display().camera_yaw, pitch = runtime.Display().camera_pitch;
  const float c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  const float view[16]{ c, -sp * s, cp * s, 0, s, sp * c, -cp * c, 0, 0, cp, sp, 0, 0, 0, 0, 1 };
  float mvp[16];
  gui::CrystalRenderer::ComputeMvp(model, runtime.Display().camera_zoom, static_cast<int>(canvas.GetWidth()),
                                   static_cast<int>(canvas.GetHeight()), mvp, view);
  const auto* p = data.selected.expansion->ray.contacts[step];
  double clip[4]{};
  for (int row = 0; row < 4; ++row) {
    clip[row] = mvp[12 + row];
    for (int col = 0; col < 3; ++col) {
      clip[row] += mvp[col * 4 + row] * p[col];
    }
  }
  return ImVec2(canvas.Min.x + (1 + clip[0] / clip[3]) * canvas.GetWidth() / 2,
                canvas.Min.y + (1 - clip[1] / clip[3]) * canvas.GetHeight() / 2);
}

inline bool StepProfileInk(ImGuiTestContext* ctx, int step, ImU32 color) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const auto& runtime = *g_inspector.runtime;
  const auto selection = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selection.curve];
  const auto& data = runtime.Snapshot().profiles.at(selection.curve);
  std::vector<lumice::presenter::InspectorPlotSample> samples;
  std::vector<double> lengths;
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    samples.push_back(lumice::presenter::InspectorSample(curve, data, i, false));
    lengths.push_back(curve.nodes[i].arclength);
  }
  const auto layout = lumice::presenter::MakeInspectorPlotLayout(curve, samples);
  const auto axis = lumice::presenter::InspectorLeftAxis(samples, lengths, runtime.Display().factors, false);
  for (int i = 0; i < static_cast<int>(data.nodes.size()); ++i) {
    if (!data.nodes[i].profile || step >= static_cast<int>(data.nodes[i].profile->main.interfaces.size())) {
      continue;
    }
    const auto& factor = data.nodes[i].profile->main.interfaces[step];
    const double x =
        plot.RectFull.Min.x + layout.DisplayX(curve.nodes[i].arclength) / layout.length * plot.RectFull.GetWidth();
    const double y = plot.RectFull.Max.y - axis.Normalize(std::log10(factor.factor)) * plot.RectFull.GetHeight();
    if (!factor.reached || !factor.factor_available || factor.factor <= 0 || x < plot.RectFull.Min.x + 40 ||
        x > plot.RectFull.Max.x - 40 || (y < plot.RectFull.Min.y + 45 && x < plot.RectFull.Min.x + 430) ||
        y > plot.RectFull.Max.y - 2) {
      continue;
    }
    for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
      if (vertex.col == color && std::abs(vertex.pos.x - x) < gui::UiPx(3) &&
          std::abs(vertex.pos.y - y) < gui::UiPx(3)) {
        return true;
      }
    }
  }
  return false;
}
}  // namespace lumice::test::analyze
