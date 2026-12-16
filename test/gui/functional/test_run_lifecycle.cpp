// Representative real-server integration: Run/Stop input, config Revert, finite completion,
// construction properties and continuation. Pure lifecycle and epoch rules live in the
// RenderSessionPresenter unit suite; this layer only exercises their real adapters and widgets.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>

#include "IconsFontAwesome6.h"
#include "gui/defaults_panel.hpp"
#include "gui/file_io.hpp"
#include "gui/gui_constants.hpp"  // kIdleHeartbeatIntervalMs — the completed run's slow poll interval
#include "gui/gui_logger.hpp"
#include "gui/log_sink.hpp"
#include "gui/server_poller.hpp"
#include "gui/user_defaults.hpp"
#include "imgui_internal.h"
#include "support/gui_readiness.hpp"
#include "support/user_defaults_test_env.hpp"
#include "test_gui_shared.hpp"

namespace {

using SimState = gui::GuiState::SimState;
using RunIntent = gui::RunIntent;

const char* const kRunBtn = "##TopBar/" ICON_FA_PLAY " Run";
const char* const kStopBtn = "##TopBar/" ICON_FA_STOP " Stop";
const char* const kStoppingBtn = "##TopBar/" ICON_FA_STOP " Stopping...";
const char* const kRevertBtn = "##TopBar/Revert";
const char* const kNewBtn = "##TopBar/###toolbar_new";
const char* const kContinueBtn = "##TopBar/" ICON_FA_FORWARD " Continue";

// A live server for the duration of one case, torn down on EVERY exit path. Held by an object
// because IM_CHECK* expands to `return`, so a failing assertion between creation and a hand-written
// teardown would otherwise leave a running server and a poller thread for the next registered case
// to inherit (ResetTestState() only nulls the pointer).
//
// JoinPendingStop() runs before the reset as well as after: a stop offloaded by an earlier case may
// still be holding that case's server on the background thread, and ResetTestState() would drop the
// pointer out from under it.
struct ScopedRunScene {
  ScopedRunScene() {
    gui::JoinPendingStop();
    ResetTestState();
    gui::g_server = LUMICE_CreateServer();
    gui::ResetServerConstructionTrackers();  // re-establish the construction-property detection invariant
  }

  ~ScopedRunScene() {
    gui::g_server_poller.Stop();
    gui::JoinPendingStop();
    if (gui::g_server != nullptr) {
      LUMICE_StopServer(gui::g_server);
      LUMICE_DestroyServer(gui::g_server);
      gui::g_server = nullptr;
    }
    gui::ResetServerConstructionTrackers();
    // The stop latch is the one field here that has no other owner: ResetTestState() rebuilds the
    // document through DoNew(), which zeroes the four GuiState fields below, but g_stop_inflight is
    // an app.cpp global that no reset touches. A case that leaves it set makes every later case's
    // kStopping intent stick, since SyncFromPoller only promotes kStopping→kStopped while no stop
    // is in flight. The four after it are defensive overlap with that rebuild, kept so this object
    // is a complete statement of what it borrowed rather than a list of what ResetTestState happens
    // to miss today.
    gui::g_stop_inflight.store(false);
    gui::g_state.run_intent = RunIntent::kNone;
    gui::g_state.committed_epoch = 0;
    gui::g_state.display_epoch_floor = 0;
    gui::g_state.dirty = false;
  }

  ScopedRunScene(const ScopedRunScene&) = delete;
  ScopedRunScene& operator=(const ScopedRunScene&) = delete;

  bool ok() const { return gui::g_server != nullptr; }
};

// Counts server reconstructions by reading the line the reconstruction function logs, which is the
// only signal of "a rebuild happened" that does not rest on an allocator promise nobody made.
//
// It installs its own sink rather than reading g_imgui_log_sink: that one may be absent (gui_logger
// builds it, but nothing here guarantees the order) and, if present, carries every other case's
// output, so a count off it would be a count of whatever ran before.
struct ScopedReconstructionLog {
  ScopedReconstructionLog() : sink(std::make_shared<gui::ImGuiLogSink>()) {
    gui::GetGuiLogger().sinks().push_back(sink);
    previous_level = gui::GetGuiLogger().level();
    if (previous_level > spdlog::level::info) {
      gui::GetGuiLogger().set_level(spdlog::level::info);  // the line is logged at INFO
    }
  }

  ~ScopedReconstructionLog() {
    auto& sinks = gui::GetGuiLogger().sinks();
    sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());
    gui::GetGuiLogger().set_level(previous_level);
  }

  ScopedReconstructionLog(const ScopedReconstructionLog&) = delete;
  ScopedReconstructionLog& operator=(const ScopedReconstructionLog&) = delete;

  int ReconstructionCount() const {
    int count = 0;
    sink->ForEachEntry([&count](size_t, const gui::LogEntry& entry) {
      if (entry.message.find("Reconstructing server") != std::string::npos) {
        ++count;
      }
    });
    return count;
  }

  std::shared_ptr<gui::ImGuiLogSink> sink;
  spdlog::level::level_enum previous_level = spdlog::level::info;
};

// Smallest scene that still produces a real frame: the lowest simulation resolution and a finite
// budget. `millions` is dyadic so ExpectedSimRayNum can name the count exactly (see its note in
// test_gui_shared.hpp).
void SeedFiniteRun(float millions) {
  gui::g_state.sim.infinite = false;
  gui::g_state.sim.ray_num_millions = millions;
  gui::g_state.sim.max_hits = 8;
  gui::g_state.renderer.sim_resolution_index = 0;
}

void SeedInfiniteRun() {
  gui::g_state.sim.infinite = true;
  gui::g_state.sim.max_hits = 8;
  gui::g_state.renderer.sim_resolution_index = 0;
}

// Pump frames until `pred` holds or the wall-clock budget runs out. Wall clock rather than a frame
// count because --fixed-dt decouples the two: it injects a constant frame dt and skips the
// frame-limit sleep, so an iteration count says nothing about how many real seconds the simulation
// thread has been given. The budget bounds a hang; it is not an expectation.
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

bool ReachedDoneAndLatched(ImGuiTestContext* ctx) {
  return DriveUntil(
      ctx,
      [] { return gui::g_state.sim_state == SimState::kDone && gui::g_state.run_intent == RunIntent::kRunCompleted; },
      20);
}

}  // namespace

void RegisterRunLifecycleTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "run_lifecycle", "lamp_switch_edit_preview_save_reopen_and_sun");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_ground_gui");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      SeedFiniteRun(0.125f);
      const auto cid = gui::g_state.layers[0].entries[0].crystal_id;
      auto& crystal = gui::g_state.crystals[cid];
      crystal.height.center = 0.1f;
      crystal.axis_preset = gui::AxisPreset::kPlate;
      crystal.zenith = { gui::AxisDistType::kGauss, 0, 1 };
      crystal.azimuth = { gui::AxisDistType::kUniform, 0, 360 };
      crystal.roll = { gui::AxisDistType::kUniform, 0, 360 };
      const float sun_altitude = gui::g_state.sun.altitude;
      ctx->Yield(2);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.use_lamp);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.15f);
      IM_CHECK(!gui::DoAnalyze());
      ctx->ItemInputValue("**/lamp.ground_distance/###scalar_input", 20.0f);
      ctx->ItemInputValue("**/lamp.height/###scalar_input", 6.0f);
      ctx->Yield(2);
      IM_CHECK(std::abs(gui::g_state.lamp.distance - 20.478281f) < 3e-6f);
      IM_CHECK(std::abs(gui::g_state.lamp.altitude - 12.407419f) < 3e-6f);
      ctx->ItemClick("**/###lamp_medium");
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 2.0f);
      ctx->Yield(2);
      const auto moved_eye = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
      IM_CHECK(std::abs(moved_eye.distance - 20) < 3e-6);
      IM_CHECK(std::abs(moved_eye.height - 6) < 3e-6);
      IM_CHECK(std::abs(moved_eye.lower_height) < 1e-6);
      IM_CHECK(std::abs(moved_eye.upper_height - 30) < 3e-6);
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 1.6f);
      ctx->ItemClick("**/###lamp_medium");
      const auto archive = [&](const char* filename) {
        g_fullframe_capture.Reset();
        g_fullframe_capture.requested.store(true);
        if (!DriveUntil(ctx, [] { return g_fullframe_capture.done.load(); }, 5))
          return false;
        const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                                  g_fullframe_capture.height);
        return lumice::test::SavePng(GuiTestTempPath(filename).string().c_str(), rgb.data(), g_fullframe_capture.width,
                                     g_fullframe_capture.height, 3);
      };
      ctx->ItemClick(kRunBtn);
      IM_CHECK(ReachedDoneAndLatched(ctx));
      IM_CHECK(gui::g_state.last_committed_state.has_value());
      IM_CHECK(gui::g_state.last_committed_state->use_lamp);
      IM_CHECK_GT(gui::g_state.snapshot_intensity, 0.0f);
      IM_CHECK(gui::g_preview.HasTexture());
      IM_CHECK(archive("lamp_initial.png"));
      const auto first_epoch = gui::g_state.committed_epoch;
      const auto physical_before = gui::SerializeGuiStateJson(gui::g_state);
      const bool dirty_before = gui::g_state.dirty;
      gui::OpenDefaultsPanel(gui::g_state, gui::DefaultsPanelSection::kSettings);
      ctx->Yield(4);
      const auto settings_host = ctx->ItemInfo("**/defaults_app_use_gpu/###command").Window;
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("defaults_app_lamp_coordinates", 0, settings_host->ID)));
      ctx->ItemClick("**/Eye distance & altitude/###choice");
      ctx->ItemClick("**/defaults_save/###command");
      ctx->Yield(3);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK(archive("lamp_coordinate_settings.png"));
      ctx->ItemClick("**/defaults_close/###command");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical_before);
      IM_CHECK_EQ(gui::g_state.committed_epoch, first_epoch);
      IM_CHECK_EQ(gui::g_state.dirty, dirty_before);
      IM_CHECK(archive("lamp_eye_coordinates.png"));
      ctx->ItemInputValue("**/lamp.altitude/###scalar_input", 25.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, 25.0f);
      IM_CHECK(gui::g_state.dirty);
      ctx->ItemClick(kRunBtn);
      // The default harness omits the app loop's dirty acknowledgement. Judge engine
      // completion, not the unsaved/modified badge, after an edit.
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.run_intent == RunIntent::kRunCompleted; }, 20));
      IM_CHECK_GT(gui::g_state.committed_epoch, first_epoch);
      IM_CHECK_EQ(gui::g_state.last_committed_state->lamp.altitude, 25.0f);
      IM_CHECK_GT(gui::g_state.snapshot_intensity, 0.0f);
      IM_CHECK(archive("lamp_edited.png"));
      const auto path = GuiTestTempPath("lamp_roundtrip.lmc");
      IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false));
      gui::DoOpen(path);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.use_lamp);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, 25.0f);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.15f);
      ctx->ItemClick("**/light_source/sun/###command");
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.use_lamp);
      IM_CHECK_EQ(gui::g_state.sun.altitude, sun_altitude);
      ctx->ItemClick(kRunBtn);
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.run_intent == RunIntent::kRunCompleted; }, 20));
      IM_CHECK_GT(gui::g_state.snapshot_intensity, 0.0f);
      IM_CHECK(archive("lamp_back_to_sun.png"));
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, 25.0f);
      ctx->ItemInputValue("**/lamp.radius/###scalar_input", 0.0f);
      ctx->ItemInputValue("**/lamp.distance/###scalar_input", 0.0f);
      // An invalid retained layer must be explained even while its editor is folded.
      gui::g_state.lamp.has_z_max = true;
      gui::g_state.lamp.z_min = 1;
      gui::g_state.lamp.z_max = 0;
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.0f);
      IM_CHECK_EQ(gui::g_state.lamp.distance, 0.0f);
      const auto rejected_epoch = gui::g_state.committed_epoch;
      gui::DoRun(true);  // Its bool reports throttling, not commit success.
      IM_CHECK_EQ(gui::g_state.committed_epoch, rejected_epoch);
      IM_CHECK(gui::PeekGuiWarning().find("Lamp geometry or spectrum is invalid") != std::string::npos);
      IM_CHECK(archive("lamp_conflicts_folded.png"));
      ctx->LogInfo(
          "Lamp positive-radius plate: ground edits X20/H6, saved eye-coordinate preference without scene effects, "
          "altitude edit to25, nonempty engine previews, LMC reopen and Sun render verified.");
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "run_lifecycle", "pressing_run_starts_a_run_and_the_slot_becomes_stop");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      SeedInfiniteRun();  // infinite, so the run is still going when Stop is pressed
      ctx->Yield(2);
      const auto archive_run_frame = [&](const char* filename) {
        ctx->MouseMoveToPos(ImVec2(-100.0f, -100.0f));
        g_fullframe_capture.Reset();
        g_fullframe_capture.requested.store(true);
        for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
          ctx->Yield(1);
        }
        IM_CHECK(g_fullframe_capture.done.load());
        const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                                  g_fullframe_capture.height);
        const std::string path = GuiTestTempPath(filename).string();
        IM_CHECK(
            lumice::test::SavePng(path.c_str(), rgb.data(), g_fullframe_capture.width, g_fullframe_capture.height, 3));
        ctx->LogInfo("[run process] %s actual=%.0fx%.0f capture=%dx%d intent=%d", filename,
                     ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y, g_fullframe_capture.width,
                     g_fullframe_capture.height, static_cast<int>(gui::g_state.run_intent));
      };
      ctx->ItemClick(kRunBtn);
      ctx->Yield(2);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.run_intent), static_cast<int>(RunIntent::kRunning));
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.sim_state == SimState::kSimulating; }, 10));
      IM_CHECK(ctx->ItemExists(kStopBtn));
      IM_CHECK(!ctx->ItemExists(kRunBtn));
      archive_run_frame("toolbar_real_running.png");
      IM_CHECK(!ctx->IsError());
      ctx->ItemClick(kStopBtn);
      {
        const RunIntent after_click = gui::g_state.run_intent;
        IM_CHECK(after_click == RunIntent::kStopping || after_click == RunIntent::kStopped);
      }
      gui::JoinPendingStop();
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.run_intent == RunIntent::kStopped; }, 10));
      ctx->Yield(2);
      IM_CHECK(ctx->ItemExists(kRunBtn));  // the slot is offering to run again
      archive_run_frame("toolbar_real_stopped.png");
      {
        gui::ClearGuiWarning();
        ctx->Yield(2);
        const std::string msg = "this configuration does not fit";
        gui::SetGuiWarning(msg);
        ctx->Yield(2);
        IM_CHECK(ImGui::IsPopupOpen("Warning"));
        ctx->ItemClick("Warning/OK");
        ctx->Yield(2);
        IM_CHECK(!ImGui::IsPopupOpen("Warning"));
        IM_CHECK_STR_EQ(gui::PeekGuiWarning().c_str(), msg.c_str());  // dismissed, still in flight
        gui::SetGuiWarning(msg);  // the same condition, re-detected on the next commit
        ctx->Yield(2);
        IM_CHECK(!ImGui::IsPopupOpen("Warning"));
        gui::ClearGuiWarning();  // a commit succeeded — the gate re-arms
        gui::SetGuiWarning(msg);
        ctx->Yield(2);
        IM_CHECK(ImGui::IsPopupOpen("Warning"));
        ctx->ItemClick("Warning/OK");
        ctx->Yield(2);
        gui::ClearGuiWarning();
      }
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "run_lifecycle", "revert_discards_the_crystal_edit_and_keeps_the_view");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      const ScopedPopups popup_guard(ctx);
      gui::g_state.renderer.lens_type = gui::kLensTypeLinear;
      SeedFiniteRun(0.125f);
      gui::DoRun(true);
      IM_CHECK(ReachedDoneAndLatched(ctx));
      const int cid = gui::g_state.layers[0].entries[0].crystal_id;
      const float committed_h = gui::g_state.crystals[cid].height.center;
      ctx->ItemInputValue("**/##Elevation##view_input", 30.0f);
      ctx->Yield(4);
      IM_CHECK_EQ(gui::g_state.renderer.elevation, 30.0f);  // the premise: the edit landed
      IM_CHECK_NE(static_cast<int>(gui::g_state.sim_state), static_cast<int>(SimState::kModified));
      IM_CHECK(IsDisabled(ctx->ItemInfo(kRevertBtn)));
      gui::EditRequest req{ gui::EditTarget::kCrystal, /*layer_idx=*/0, /*entry_idx=*/0 };
      gui::OpenEditModal(req, gui::g_state);
      ctx->Yield(4);
      ctx->ItemInputValue("**/Height##modal_cr/##Height##modal_cr###scalar_input", committed_h + 1.0f);
      ctx->Yield(2);
      ctx->WindowClose("//Edit Entry");  // Immediate mode: one exit button
      ctx->Yield(4);
      IM_CHECK_EQ(gui::g_state.crystals[cid].height.center, committed_h + 1.0f);  // premise
      IM_CHECK_EQ(static_cast<int>(gui::g_state.sim_state), static_cast<int>(SimState::kModified));
      IM_CHECK(!IsDisabled(ctx->ItemInfo(kRevertBtn)));
      ctx->ItemClick(kRevertBtn);
      ctx->Yield(4);
      IM_CHECK_EQ(gui::g_state.crystals[cid].height.center, committed_h);
      IM_CHECK_EQ(gui::g_state.renderer.elevation, 30.0f);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "run_lifecycle", "a_finite_run_reaches_done_and_the_heartbeat_holds");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      SeedFiniteRun(0.5f);
#if defined(__APPLE__)
      gui::g_state.use_gpu_backend = true;
#endif
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.run_intent), static_cast<int>(RunIntent::kRunning));
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [] {
        return gui::g_state.sim_state == SimState::kDone &&
               lumice::test::ConsumedPreviewPayload(gui::g_server_poller.LoadSnapshot(), gui::g_state.committed_epoch,
                                                    gui::g_state.last_uploaded_texture_serial, ExpectedSimRayNum(0.5f));
      }));
      IM_CHECK_EQ(static_cast<unsigned long long>(gui::g_state.stats_sim_ray_num), ExpectedSimRayNum(0.5f));
      IM_CHECK_GT(gui::g_state.texture_upload_count, 0ull);
      IM_CHECK(gui::g_preview.HasTexture());
      const uint64_t ticks_at_done = gui::g_server_poller.HeartbeatTickCountForTest();
      const auto snapshot_at_done = gui::g_server_poller.LoadSnapshot();
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        return gui::g_server_poller.HeartbeatTickCountForTest() >= ticks_at_done + 2 &&
               gui::g_server_poller.LoadSnapshot() != snapshot_at_done;
      }));
      ctx->Yield();  // SyncFromPoller consumes the completed heartbeat publication.
      IM_CHECK_EQ(static_cast<int>(gui::g_state.sim_state), static_cast<int>(SimState::kDone));
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "run_lifecycle", "a_worker_count_change_reconstructs_the_server");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      SeedFiniteRun(0.5f);
      gui::g_state.use_gpu_backend = false;
      IM_CHECK_EQ(gui::g_server_worker_count, 0);  // the fixture's fresh LUMICE_CreateServer default
      const ScopedReconstructionLog log;
      gui::g_state.worker_count = 2;
      gui::DoRun(/*user_initiated=*/true);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_server_worker_count, 2);
      IM_CHECK_EQ(log.ReconstructionCount(), 1);
      gui::DoRun(/*user_initiated=*/true);
      ctx->Yield(2);
      IM_CHECK_EQ(log.ReconstructionCount(), 1);
      IM_CHECK_EQ(gui::g_server_worker_count, 2);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "run_lifecycle", "continue_adds_the_panel_budget_to_a_finished_run");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      SeedFiniteRun(0.5f);
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(ReachedDoneAndLatched(ctx));
      IM_CHECK_EQ(static_cast<unsigned long long>(gui::g_state.stats_sim_ray_num), ExpectedSimRayNum(0.5f));
      gui::g_state.sim.ray_num_millions = 0.25f;
      ctx->Yield(3);
      IM_CHECK(!IsDisabled(ctx->ItemInfo(kContinueBtn)));
      const uint64_t epoch_before = gui::g_state.committed_epoch;
      const uint64_t floor_before = gui::g_state.display_epoch_floor;
      ctx->ItemClick(kContinueBtn);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.run_intent), static_cast<int>(RunIntent::kRunning));
      IM_CHECK_EQ(gui::g_state.committed_epoch, epoch_before + 1);
      IM_CHECK_EQ(gui::g_state.display_epoch_floor, floor_before);
      IM_CHECK(gui::g_preview.HasTexture());
      IM_CHECK(IsDisabled(ctx->ItemInfo(kContinueBtn)));
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.run_intent == RunIntent::kRunCompleted; }, 20));
      const unsigned long long expected = ExpectedSimRayNum(0.5f) + ExpectedSimRayNum(0.25f);
      LUMICE_RayCount live = 0;
      IM_CHECK_EQ(LUMICE_GetSimRayCount(gui::g_server, &live), LUMICE_OK);
      IM_CHECK_EQ(static_cast<unsigned long long>(live), expected);
      IM_CHECK_EQ(static_cast<unsigned long long>(gui::g_state.stats_sim_ray_num), expected);
      IM_CHECK(gui::g_state.last_committed_state.has_value());
      IM_CHECK_EQ(gui::g_state.last_committed_state->sim.ray_num_millions, 0.25f);
      IM_CHECK(gui::g_preview.HasTexture());
    };
  }
}
