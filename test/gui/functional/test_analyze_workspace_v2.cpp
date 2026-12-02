// Fixtures for exercising the real Analyze workspace with captured histogram values.
// Registration is intentionally empty until the workspace validation cases are added.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gui/analyze_runtime.hpp"
#include "gui/analyze_workspace.hpp"
#include "gui/panorama_viewport.hpp"
#include "gui/server_poller.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "include/lumice_engine.h"
#include "include/lumice_render.h"
#include "presenter/analysis_list.hpp"
#include "test_gui_shared.hpp"

namespace {
namespace pres = lumice::presenter;
constexpr const char* kList = "//##AnalyzeShareList";
constexpr const char* kLeft = "//##AnalyzeLeftPanel";
constexpr const char* kSearch = "analysis_search/###search";
constexpr const char* kInspect = "analysis_actions/inspect/###command";
constexpr const char* kExclude = "analysis_actions/exclude/###command";
constexpr const char* kRun = "discovery_run/run/###command";
constexpr const char* kStop = "discovery_run/stop/###command";

struct WorkspaceProbe {
  bool upload_picture = false;
};
WorkspaceProbe g_probe;

void DrawFixture(ImGuiTestContext*) {
  if (g_probe.upload_picture) {
    InitSynthTexture();
    gui::g_preview.UploadTexture(g_synth_tex.data(), kSynthTexW, kSynthTexH);
    g_probe.upload_picture = false;
  }
}

bool WaitFor(ImGuiTestContext* ctx, const std::function<bool()>& ready, int seconds = 20) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
  while (!ready() && std::chrono::steady_clock::now() < deadline) {
    ctx->Yield();
  }
  return ready();
}

void StartWorkspace(ImGuiTestContext* ctx) {
  gui::JoinPendingStop();
  ResetTestState();
  g_probe = {};
  gui::g_state.workspace.mode = gui::GuiState::WorkspaceMode::kAnalyze;
  ctx->Yield(3);
  ctx->SetRef(kList);
}

LUMICE_RaypathHistogramEntry Entry(const std::string& label, double energy, double error = 0, int core_id = 0,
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

std::shared_ptr<const pres::AnalysisListPayload> Payload(std::vector<LUMICE_RaypathHistogramEntry> entries,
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

bool InstallPayload(const std::shared_ptr<const pres::AnalysisListPayload>& payload) {
  auto& state = gui::g_state;
  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest());
  if (!gui::AdoptAnalysisSnapshot(state, payload)) {
    return false;
  }
  // The immutable fixture is already a completed read; do not replace it from an unrelated server.
  return state.analysis.list.ApplyRead(state.analysis.list.Payload());
}

void SeedMappedScene() {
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

ImGuiWindow* ActiveWindow(const char* name) {
  for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && std::strcmp(window->Name, name) == 0) {
      return window;
    }
  }
  return nullptr;
}

std::string RowRef(const char* label) {
  return std::string("analysis_records/") + label + "/path/###select";
}

bool CaptureWorkspace(ImGuiTestContext* ctx, const char* filename) {
  ctx->MouseMoveToPos(ImVec2(-100, -100));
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

}  // namespace

void RegisterAnalyzeWorkspaceV2Tests(ImGuiTestEngine* engine) {
  IM_UNUSED(engine);
}
