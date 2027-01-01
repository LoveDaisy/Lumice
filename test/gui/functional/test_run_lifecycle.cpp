// Representative real-server integration: Run/Stop input, config Revert, finite completion,
// construction properties and continuation. Pure lifecycle and epoch rules live in the
// RenderSessionPresenter unit suite; this layer only exercises their real adapters and widgets.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>

#include "IconsFontAwesome6.h"
#include "gui/components/controls.hpp"
#include "gui/defaults_panel.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/file_io.hpp"
#include "gui/gui_constants.hpp"  // kIdleHeartbeatIntervalMs — the completed run's slow poll interval
#include "gui/gui_logger.hpp"
#include "gui/log_sink.hpp"
#include "gui/panels.hpp"
#include "gui/server_poller.hpp"
#include "gui/theme.hpp"
#include "gui/user_defaults.hpp"
#include "gui/views/lamp_scene.hpp"
#include "imgui_internal.h"
#include "support/gui/drawn_text.hpp"
#include "support/gui_readiness.hpp"
#include "support/user_defaults_test_env.hpp"
#include "test_gui_shared.hpp"
#include "util/compact_number.hpp"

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

bool CaptureLampFrame(ImGuiTestContext* ctx, const char* filename, bool keep_hover = false) {
  if (!keep_hover)
    ctx->MouseMoveToPos({ -100, -100 });
  ctx->Yield(2);
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  if (!DriveUntil(ctx, [] { return g_fullframe_capture.done.load(); }, 5))
    return false;
  const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                            g_fullframe_capture.height);
  return lumice::test::SavePng(GuiTestTempPath(filename).string().c_str(), rgb.data(), g_fullframe_capture.width,
                               g_fullframe_capture.height, 3);
}


// Keep keystrokes on separate frames: whole-value paste cannot expose a model-feedback reload.
bool TypeLampCoordinate(ImGuiTestContext* ctx, const ImGuiWindow* host, const char* key, const char* text, bool blur) {
  const auto input = ImHashStr("###scalar_input", 0, ImHashStr(key, 0, host->ID));
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  std::string prefix;
  bool kept = true;
  for (const char* c = text; *c; ++c) {
    prefix += *c;
    const char one[]{ *c, 0 };
    ctx->KeyChars(one);
    ctx->Yield(3);
    const auto* draft = ImGui::GetInputTextState(input);
    const std::string shown = draft ? draft->TextA.Data : "<inactive>";
    const float model = gui::FindFieldSchema(key)->ReadFloat(gui::g_state);
    ctx->LogInfo("frame=%d field=%s typed='%s' draft='%s' model=%.9g", ImGui::GetFrameCount(), key, prefix.c_str(),
                 shown.c_str(), model);
    kept &= shown == prefix;
    kept &= lumice::test::DrawnAscii(*host->DrawList, ctx->ItemInfo(input).RectFull) == prefix;
  }
  const float submitted = std::strtof(text, nullptr);
  const auto* field = gui::FindFieldSchema(key);
  kept &= std::abs(field->ReadFloat(gui::g_state) - submitted) < 1e-4f;
  const std::string capture =
      std::string("keyboard_") + std::to_string(host->ID) + (blur ? "_blur_" : "_enter_") + key + "_" + text + ".png";
  kept &= CaptureLampFrame(ctx, capture.c_str());
  if (blur)
    ctx->ItemClick(ImHashStr("###scalar_input", 0, ImHashStr("lamp.radius", 0, host->ID)));
  else
    ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(2);
  kept &= std::abs(field->ReadFloat(gui::g_state) - submitted) < 1e-4f;
  ctx->KeyPress(ImGuiKey_Escape);
  return kept;
}

bool LampKeyboardToSlider(ImGuiTestContext* ctx, const ImGuiWindow* host, const char* key, bool stacked = false) {
  gui::g_state.lamp = gui::LampConfig{};
  ctx->Yield(3);
  const auto scope = ImHashStr(key, 0, host->ID);
  const auto input = ImHashStr("###scalar_input", 0, scope);
  const auto slider = ImHashStr("###scalar_slider", 0, scope);
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("128");
  const auto typed = gui::g_state.lamp;
  const auto track = ctx->ItemInfo(slider).RectFull;
  const auto box = ctx->ItemInfo(input).RectFull;
  ctx->LogInfo("geometry width=%g slider_y=%g..%g input_y=%g..%g", host->Size.x, track.Min.y, track.Max.y, box.Min.y,
               box.Max.y);
  bool ok = stacked ? box.Min.y > track.Max.y : box.Min.y == track.Min.y;
  const float target = std::string(key) == "lamp.height" ? 10.0f : static_cast<float>(std::sqrt(2001.0) - 1);
  auto expected = typed;
  gui::EditLampCoordinate(
      expected, std::string(key) == "lamp.height" ? gui::LampCoordinate::kHeight : gui::LampCoordinate::kGroundDistance,
      target);
  ctx->MouseMoveToPos(track.GetCenter());
  ctx->MouseDown(ImGuiMouseButton_Left);
  ctx->MouseUp(ImGuiMouseButton_Left);
  ctx->Yield(3);
  ctx->LogInfo("%s keyboard-to-slider stacked=%d: model=%.9g distance=%.9g expected=%.9g altitude=%.9g expected=%.9g",
               key, stacked, gui::FindFieldSchema(key)->ReadFloat(gui::g_state), gui::g_state.lamp.distance,
               expected.distance, gui::g_state.lamp.altitude, expected.altitude);
  ok &= gui::g_state.lamp.distance == expected.distance && gui::g_state.lamp.altitude == expected.altitude;
  ctx->Yield(30);
  ok &= gui::g_state.lamp.distance == expected.distance && gui::g_state.lamp.altitude == expected.altitude;
  return ok;
}

// The later-drawn editor must consume its blur replay without undoing another window's edit.
bool LampCrossWindowSlider(ImGuiTestContext* ctx, const ImGuiWindow* source, const ImGuiWindow* target, const char* key,
                           bool stacked = false) {
  gui::g_state.lamp = gui::LampConfig{};
  ctx->Yield(3);
  const auto field_id = [&](const ImGuiWindow* host, const char* item) {
    return ImHashStr(item, 0, ImHashStr(key, 0, host->ID));
  };
  const auto input = field_id(source, "###scalar_input");
  const auto slider = field_id(target, "###scalar_slider");
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("128");
  const auto* draft = ImGui::GetInputTextState(input);
  bool ok = ImGui::GetActiveID() == input && draft && std::string(draft->TextA.Data) == "128";
  const auto track = ctx->ItemInfo(slider).RectFull;
  const auto source_track = ctx->ItemInfo(field_id(source, "###scalar_slider")).RectFull;
  const auto source_box = ctx->ItemInfo(input).RectFull;
  const auto target_box = ctx->ItemInfo(field_id(target, "###scalar_input")).RectFull;
  const bool source_stacked = source_box.Min.y > source_track.Max.y;
  const bool target_stacked = target_box.Min.y > track.Max.y;
  ok &= (source_stacked || target_stacked) == stacked;
  auto expected = gui::g_state.lamp;
  gui::EditLampCoordinate(
      expected, std::string(key) == "lamp.height" ? gui::LampCoordinate::kHeight : gui::LampCoordinate::kGroundDistance,
      std::string(key) == "lamp.height" ? 10.0f : static_cast<float>(std::sqrt(2001.0) - 1));
  const auto log_frame = [&](const char* phase) {
    ctx->LogInfo(
        "cross-window %s frame=%d %s -> %s field=%s stacked=%d/%d active=%u hovered=%u slider=%u "
        "distance=%.9g expected=%.9g altitude=%.9g expected=%.9g",
        phase, ImGui::GetFrameCount(), source->Name, target->Name, key, source_stacked, target_stacked,
        ImGui::GetActiveID(), GImGui->HoveredId, slider, gui::g_state.lamp.distance, expected.distance,
        gui::g_state.lamp.altitude, expected.altitude);
  };
  ctx->MouseMoveToPos(track.GetCenter());
  log_frame("hover");
  ok &= GImGui->HoveredId == slider;
  ctx->MouseDown(ImGuiMouseButton_Left);
  log_frame("press");
  ok &= ImGui::GetActiveID() == slider;
  ctx->MouseUp(ImGuiMouseButton_Left);
  log_frame("first-release");
  ok &= gui::g_state.lamp.distance == expected.distance && gui::g_state.lamp.altitude == expected.altitude;
  const std::string capture = std::string("cross_window_") + std::to_string(source->ID) + "_" +
                              std::to_string(target->ID) + "_" + key + (stacked ? "_stacked.png" : "_wide.png");
  ok &= CaptureLampFrame(ctx, capture.c_str(), true);
  ctx->Yield(30);
  log_frame("settled");
  ok &= gui::g_state.lamp.distance == expected.distance && gui::g_state.lamp.altitude == expected.altitude;
  return ok;
}

bool LampCoordinateIdleFrames(ImGuiTestContext* ctx, const ImGuiWindow* host, const char* key, bool blur) {
  gui::g_state.lamp = gui::LampConfig{};
  ctx->Yield(3);
  const auto input = ImHashStr("###scalar_input", 0, ImHashStr(key, 0, host->ID));
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("128");
  const auto first = gui::g_state.lamp;
  const auto stable = [&] {
    return gui::g_state.lamp.distance == first.distance && gui::g_state.lamp.altitude == first.altitude;
  };
  bool ok = true;
  for (int frame = 0; frame < 60; ++frame) {
    ctx->Yield();
    ok &= stable();
  }
  const auto* draft = ImGui::GetInputTextState(input);
  ok &= draft && std::string(draft->TextA.Data) == "128";
  ok &= lumice::test::DrawnAscii(*host->DrawList, ctx->ItemInfo(input).RectFull) == "128";
  ctx->LogInfo("%s idle 128: distance %.9g -> %.9g, altitude %.9g -> %.9g", key, first.distance,
               gui::g_state.lamp.distance, first.altitude, gui::g_state.lamp.altitude);
  const std::string capture = std::string("idle_") + std::to_string(host->ID) + "_" + key + ".png";
  ok &= CaptureLampFrame(ctx, capture.c_str());
  if (blur)
    ctx->ItemClick(ImHashStr("###scalar_input", 0, ImHashStr("lamp.radius", 0, host->ID)));
  else
    ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(3);
  ok &= stable();
  ctx->KeyPress(ImGuiKey_Escape);
  // A new activation without typing must not resurrect the previously acknowledged draft.
  ctx->ItemClick(input);
  ctx->Yield(3);
  ok &= stable();

  // An exact external change must invalidate the consumed draft even after a long idle.
  const auto* field = gui::FindFieldSchema(key);
  const float local = field->ReadFloat(gui::g_state);
  for (int i = 0; i < 32 && field->ReadFloat(gui::g_state) == local; ++i)
    gui::g_state.lamp.distance = std::nextafter(gui::g_state.lamp.distance, std::numeric_limits<float>::infinity());
  const auto external = gui::g_state.lamp;
  const float projected = field->ReadFloat(gui::g_state);
  ok &= projected != local && std::abs(projected - local) < 1e-3f;
  ctx->Yield(60);
  ok &= gui::g_state.lamp.distance == external.distance && gui::g_state.lamp.altitude == external.altitude;
  char exact[32];
  std::snprintf(exact, sizeof(exact), "%.9g", projected);
  draft = ImGui::GetInputTextState(input);
  ok &= draft && std::string(draft->TextA.Data) == exact;
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(3);
  ok &= gui::g_state.lamp.distance == external.distance && gui::g_state.lamp.altitude == external.altitude;
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("128");
  const auto retyped = gui::g_state.lamp;
  ok &= retyped.distance != external.distance || retyped.altitude != external.altitude;
  ctx->Yield(60);
  ok &= gui::g_state.lamp.distance == retyped.distance && gui::g_state.lamp.altitude == retyped.altitude;
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(3);
  ok &= gui::g_state.lamp.distance == retyped.distance && gui::g_state.lamp.altitude == retyped.altitude;
  return ok;
}

bool LampCoordinateResyncAndCancel(ImGuiTestContext* ctx, const ImGuiWindow* host, const char* key) {
  const auto input = ImHashStr("###scalar_input", 0, ImHashStr(key, 0, host->ID));
  const auto* field = gui::FindFieldSchema(key);
  const float initial = field->ReadFloat(gui::g_state);
  const auto draft = [&] {
    const auto* editing = ImGui::GetInputTextState(input);
    return editing && ImGui::GetActiveID() == input ? std::string(editing->TextA.Data) : "<inactive>";
  };
  const auto exact = [](float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.9g", value);
    return std::string(text);
  };
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("2");
  ctx->Yield(3);
  bool ok = draft() == "2";
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->Yield(2);
  ok &= ImGui::GetActiveID() != input && std::abs(field->ReadFloat(gui::g_state) - initial) < 1e-4f;

  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("1");
  // Push an independent one-ULP storage change immediately after the local keystroke. A
  // just-edited tolerance would swallow this; the acknowledgement must already be exact.
  const float local = field->ReadFloat(gui::g_state);
  for (int i = 0; i < 32 && field->ReadFloat(gui::g_state) == local; ++i)
    gui::g_state.lamp.distance = std::nextafter(gui::g_state.lamp.distance, std::numeric_limits<float>::infinity());
  const float external = field->ReadFloat(gui::g_state);
  const float storage = gui::g_state.lamp.distance;
  ok &= external != local && std::abs(external - local) < 1e-3f;
  ctx->Yield(3);
  ctx->LogInfo("%s immediate external local=%.9g pushed=%.9g model=%.9g draft='%s'", key, local, external,
               field->ReadFloat(gui::g_state), draft().c_str());
  ok &= gui::g_state.lamp.distance == storage && draft() == exact(external);

  field->EditFloat(gui::g_state, 42.5f);
  const float pushed = field->ReadFloat(gui::g_state);
  ctx->Yield(3);
  ok &= field->ReadFloat(gui::g_state) == pushed && draft() == exact(pushed);
  ctx->KeyChars("7");  // An external reload keeps the established select-all replacement behavior.
  ctx->Yield(3);
  ok &= draft() == "7" && std::abs(field->ReadFloat(gui::g_state) - 7) < 1e-4f;
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->Yield(2);
  // Reload does not replace ImGui's activation snapshot: Escape still restores that transaction.
  ok &= ImGui::GetActiveID() != input && std::abs(field->ReadFloat(gui::g_state) - initial) < 1e-4f;
  return ok;
}

bool registered_lamp_narrow = false;
float unrelated_scalar = 0.001234567f;
void DrawRegisteredLampFields(ImGuiTestContext*) {
  ImGui::SetNextWindowPos({ 420, 120 }, ImGuiCond_Always);
  ImGui::SetNextWindowSize({ registered_lamp_narrow ? 100.0f : 550.0f, 400 }, ImGuiCond_Always);
  ImGui::Begin("Registered Lamp fields", nullptr, ImGuiWindowFlags_NoSavedSettings);
  // This is the same adapter Settings uses, over its own edited document and caller-provided IDs.
  for (const char* key : { "lamp.ground_distance", "lamp.height", "lamp.radius" })
    gui::FindFieldEditor(key)->Render(gui::g_state, key);
  const float maximum = std::numeric_limits<float>::max();
  if (auto edit = gui::components::DrawDomainScalar(
          "precise",
          { "Precise", -maximum, maximum, "%.9g", gui::SliderScale::kLinear, true, nullptr, nullptr, {}, true },
          unrelated_scalar))
    unrelated_scalar = *edit;
  ImGui::End();
}

void CheckLampKeyboardEdits(ImGuiTestContext* ctx, bool scene) {
  ResetTestState();
  ctx->Yield(2);
  ctx->ItemClick("**/light_source/lamp/###command");
  ctx->Yield(2);
  if (scene) {
    ctx->ItemClick("**/Lamp Scene (3D)...");
    ctx->Yield(3);
  }
  const auto* host =
      ctx->ItemInfo(scene ? "**/lamp.eye_height/###scalar_input" : "**/lamp.radius/###scalar_input").Window;
  IM_CHECK(host);
  IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.ground_distance"));
  IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.height"));
  IM_CHECK(LampCoordinateIdleFrames(ctx, host, "lamp.ground_distance", scene));
  IM_CHECK(LampCoordinateIdleFrames(ctx, host, "lamp.height", !scene));
  int kept = 0;
  for (const char* key : { "lamp.ground_distance", "lamp.height" }) {
    for (const char* text : { "15", "137.5", "9.25" }) {
      kept += TypeLampCoordinate(ctx, host, key, text, scene);
    }
  }
  IM_CHECK_EQ(kept, 6);
  IM_CHECK(LampCoordinateResyncAndCancel(ctx, host, "lamp.ground_distance"));
  IM_CHECK(LampCoordinateResyncAndCancel(ctx, host, "lamp.height"));
  const auto before = gui::SerializeGuiStateJson(gui::g_state);
  ctx->ItemClick(scene ? "**/scene_position/eye/###command" : "**/main_position/eye/###command");
  ctx->Yield(2);
  const auto distance_input = ImHashStr("###scalar_input", 0, ImHashStr("lamp.distance", 0, host->ID));
  ctx->ItemClick(distance_input);
  ctx->Yield(2);
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->ItemClick(scene ? "**/scene_position/ground/###command" : "**/main_position/ground/###command");
  ctx->Yield(2);
  IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), before);
  IM_CHECK(TypeLampCoordinate(ctx, host, "lamp.ground_distance", "15", !scene));
  IM_CHECK(TypeLampCoordinate(ctx, host, "lamp.height", "9.25", !scene));
}

}  // namespace

void RegisterRunLifecycleTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "distance_geometry_readability_matrix");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      namespace ls = lumice::lamp_scene;
      ResetTestState();
      gui::g_state.use_lamp = true;
      ctx->Yield(3);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      auto& tool = gui::views::LampSceneSession();
      const auto verify = [&](float distance, bool compact, const char* view, const auto& physical, auto epoch) {
        const std::string command = std::string("**/scene_view/") + view + "/###command";
        ctx->ItemClick(command.c_str());
        ctx->ItemClick("**/scene_view/fit/###command");
        ctx->Yield(3);
        const std::string capture = "geometry_" + std::to_string(static_cast<int>(distance)) +
                                    (compact ? "_compact_" : "_default_") + view + ".png";
        IM_CHECK(CaptureLampFrame(ctx, capture.c_str()));
        const auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
        IM_CHECK(window);
        const auto text = lumice::test::DrawnAscii(*window->DrawList, window->InnerClipRect);
        IM_CHECK(text.find("GroundX") != std::string::npos);
        IM_CHECK(text.find("EyeH1.60m") != std::string::npos);
        IM_CHECK(text.find("Crystalz:0.00mto") != std::string::npos);
        IM_CHECK(text.find("notreach/solid:inlayer&range/dashed:outside") != std::string::npos);
        const auto labels = lumice::test::DrawnAscii(*window->DrawList, { tool.canvas.min, tool.canvas.max });
        IM_CHECK(labels.find("Lampposition") != std::string::npos);
        IM_CHECK(labels.find("Halfangle20.00deg") != std::string::npos);
        // Glyph presence cannot prove that a passive overlay left the physical lamp visible.
        const ls::Viewport viewport{ tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y };
        const auto lamp =
            ls::Project(tool.camera, viewport, ls::Lamp(gui::views::LampSceneSnapshot(gui::g_state.lamp)));
        const auto origin = ImGui::GetMainViewport()->Pos, scale = ImGui::GetIO().DisplayFramebufferScale;
        const int x = static_cast<int>((tool.canvas.min.x + lamp.x - origin.x) * scale.x);
        const int y = static_cast<int>((tool.canvas.min.y + lamp.y - origin.y) * scale.y);
        IM_CHECK(x >= 0 && y >= 0 && x < g_fullframe_capture.width && y < g_fullframe_capture.height);
        const auto* pixel =
            g_fullframe_capture.pixels.data() + (static_cast<size_t>(y) * g_fullframe_capture.width + x) * 4;
        IM_CHECK(pixel[0] > pixel[1] && pixel[1] > pixel[2] + 30);
        if (tool.camera.view != ls::View::kTop) {
          IM_CHECK(labels.find("Eye1.60m") != std::string::npos);
          IM_CHECK(labels.find("Lower0.00m") != std::string::npos);
          IM_CHECK(labels.find("Beamdirection") != std::string::npos);
        }
        IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
        IM_CHECK_EQ(gui::g_state.committed_epoch, epoch);
      };
      for (float distance : { 20.0f, 410.0f, 1000.0f }) {
        gui::g_state.lamp.distance = distance;
        gui::g_state.lamp.altitude = 0.6f;
        gui::g_state.lamp.eye_height = 1.6f;
        gui::g_state.lamp.beam_enabled = true;
        gui::g_state.lamp.aim_at_observer = false;
        gui::g_state.lamp.beam_tilt = 0;
        gui::g_state.lamp.beam_azimuth = 0;
        gui::g_state.lamp.beam_half_angle = 20;
        gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kLowerHeight, 0);
        gui::g_state.lamp.has_z_min = true;
        const auto physical = gui::SerializeGuiStateJson(gui::g_state);
        const auto epoch = gui::g_state.committed_epoch;
        for (bool compact : { false, true }) {
          ImGui::SetWindowPos("Lamp Scene (3D)###lamp_scene", { 10, 60 });
          ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", compact ? ImVec2{ 720, 400 } : ImVec2{ 1120, 700 });
          ctx->Yield(3);
          for (const char* view : { "3d", "side", "top" }) {
            verify(distance, compact, view, physical, epoch);
            if (ctx->IsError())
              return;
          }
        }
      }
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "kilometre_controls_shared_coordinates_and_explicit_reframe");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      namespace ls = lumice::lamp_scene;
      ResetTestState();
      gui::g_state.use_lamp = true;
      ctx->Yield(3);
      const auto* main = ctx->ItemInfo("**/lamp.radius/###scalar_input").Window;
      IM_CHECK(main);
      const auto physical = gui::SerializeGuiStateJson(gui::g_state);
      ctx->ItemClick("**/main_position/eye/###command");
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      ImGui::SetWindowPos("Lamp Scene (3D)###lamp_scene", { 10, 60 });
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 1120, 880 });
      ctx->Yield(3);
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
      IM_CHECK(CaptureLampFrame(ctx, "km_shared_first_open.png"));
      const auto* form = ctx->ItemInfo("**/lamp.eye_height/###scalar_input").Window;
      IM_CHECK(form);
      auto& tool = gui::views::LampSceneSession();
      const auto viewport = [&] {
        return ls::Viewport{ tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y };
      };
      const auto id = [](const ImGuiWindow* host, const char* key, const char* widget) {
        return ImHashStr(widget, 0, ImHashStr(key, 0, host->ID));
      };
      const auto camera = tool.camera;
      const auto stable_camera = [&] {
        return tool.camera.target.x == camera.target.x && tool.camera.target.y == camera.target.y &&
               tool.camera.target.z == camera.target.z && tool.camera.vertical_span == camera.vertical_span &&
               tool.camera.yaw == camera.yaw && tool.camera.elevation == camera.elevation;
      };
      const auto sweep = [&](const ImGuiWindow* host, const char* key) {
        const auto* field = gui::FindFieldSchema(key);
        const float height = gui::ReadLampGroundCoordinates(gui::g_state.lamp).height;
        const float altitude = gui::g_state.lamp.altitude;
        for (float d : { 0.0f, 5.0f, 20.0f, 50.0f, 300.0f, 1000.0f, 2000.0f, 3456.789f }) {
          ctx->ItemInputValue(id(host, key, "###scalar_input"), d);
          ctx->Yield(3);
          const float actual = field->ReadFloat(gui::g_state);
          ctx->LogInfo("%s %s exact %.9g -> %.9g", host->Name, key, d, actual);
          if (std::abs(actual - d) > 0.001f || !stable_camera())
            return false;
          if (std::string(key) == "lamp.ground_distance" &&
              std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).height - height) > 0.001f)
            return false;
          if (std::string(key) == "lamp.distance" && gui::g_state.lamp.altitude != altitude)
            return false;
          if (d == 0 || d == 20 || d == 2000 || d > 2000) {
            const auto name = std::string(host == main ? "km_main_" : "km_scene_") + key + "_" +
                              std::to_string(static_cast<int>(d)) + ".png";
            if (!CaptureLampFrame(ctx, name.c_str()))
              return false;
          }
        }
        const auto track = ctx->ItemInfo(id(host, key, "###scalar_slider")).RectFull;
        const float start = track.Min.x + 2 + ImGui::GetStyle().GrabMinSize * 0.5f;
        const float width = track.GetWidth() - 4 - ImGui::GetStyle().GrabMinSize;
        float previous = -1;
        for (float d : { 0.0f, 5.0f, 20.0f, 50.0f, 300.0f, 1000.0f, 2000.0f }) {
          const float t = static_cast<float>(std::log1p(d) / std::log(2001.0));
          const ImVec2 cursor{ start + width * t, track.GetCenter().y };
          ctx->MouseMoveToPos(cursor);
          ctx->MouseDown(ImGuiMouseButton_Left);
          ctx->MouseUp(ImGuiMouseButton_Left);
          ctx->Yield(2);
          const float actual = field->ReadFloat(gui::g_state);
          ctx->LogInfo("%s %s track %.3f requested %.3f actual %.9g", host->Name, key, t, d, actual);
          if (actual <= previous || std::abs(std::log1p(actual) / std::log(2001.0) - t) > 0.015 || !stable_camera())
            return false;
          previous = actual;
        }
        return true;
      };
      IM_CHECK(sweep(main, "lamp.distance"));
      IM_CHECK(sweep(form, "lamp.distance"));
      ctx->ItemClick("**/scene_position/ground/###command");
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      ctx->ItemInputValue(id(form, "lamp.height", "###scalar_input"), 6.0f);
      IM_CHECK(sweep(main, "lamp.ground_distance"));
      IM_CHECK(sweep(form, "lamp.ground_distance"));
      ctx->ScrollToBottom(form->ID);
      ctx->Yield(3);
      IM_CHECK(sweep(form, "lamp.range"));
      ctx->ItemInputValue(id(form, "lamp.range", "###scalar_input"), 0.0f);
      IM_CHECK_EQ(gui::g_state.lamp.range, 0);
      ctx->ScrollToTop(form->ID);
      ctx->Yield(3);
      // Numerical edits retain the camera until the user explicitly requests a fit.
      IM_CHECK(stable_camera());
      IM_CHECK(!ls::Visible(tool.camera, viewport(), ls::Lamp(gui::views::LampSceneSnapshot(gui::g_state.lamp))));
      IM_CHECK(CaptureLampFrame(ctx, "km_before_fit.png"));
      const auto handles = ls::Handles(gui::views::LampSceneSnapshot(gui::g_state.lamp), tool.camera, viewport());
      const auto eye =
          std::find_if(handles.begin(), handles.end(), [](const auto& h) { return h.object == ls::Object::kEye; });
      IM_CHECK(eye != handles.end());
      ctx->MouseMoveToPos({ tool.canvas.min.x + static_cast<float>(eye->screen.x),
                            tool.canvas.min.y + static_cast<float>(eye->screen.y) });
      ctx->Yield(3);
      IM_CHECK(tool.hover == ls::Object::kEye);
      const auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
      IM_CHECK(window);
      const ImRect footer({ tool.canvas.min.x, tool.canvas.max.y }, window->InnerRect.Max);
      IM_CHECK(lumice::test::DrawnAscii(*window->DrawList, footer).find("Eyeheight/") != std::string::npos);
      IM_CHECK(CaptureLampFrame(ctx, "km_far_visible_eye_hover.png", true));
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(3);
      const auto fitted = gui::views::LampSceneSnapshot(gui::g_state.lamp);
      IM_CHECK(ls::Visible(tool.camera, viewport(), ls::Lamp(fitted)));
      IM_CHECK(ls::Visible(tool.camera, viewport(), ls::Eye(fitted)));
      IM_CHECK(CaptureLampFrame(ctx, "km_far_3d_fit.png"));
      const auto lamp_pixel = ls::Project(tool.camera, viewport(), ls::Lamp(fitted));
      const ImVec2 focus{ tool.canvas.min.x + static_cast<float>(lamp_pixel.x),
                          tool.canvas.min.y + static_cast<float>(lamp_pixel.y) };
      ctx->MouseMoveToPos(focus);
      const double span = tool.camera.vertical_span;
      ctx->MouseWheelY(3);
      ctx->Yield(3);
      const auto zoomed = ls::Project(tool.camera, viewport(), ls::Lamp(fitted));
      IM_CHECK_LT(tool.camera.vertical_span, span);
      IM_CHECK(std::hypot(zoomed.x - lamp_pixel.x, zoomed.y - lamp_pixel.y) < 1);
      IM_CHECK(CaptureLampFrame(ctx, "km_far_pointer_zoom.png"));
      ctx->MouseMoveToPos(focus);
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos({ focus.x + 25, focus.y + 15 });
      ctx->MouseUp(ImGuiMouseButton_Right);
      ctx->Yield(3);
      IM_CHECK(CaptureLampFrame(ctx, "km_far_pan.png"));
      ctx->MouseMoveToPos({ tool.canvas.min.x + 20, tool.canvas.min.y + 20 });
      ctx->KeyPress(ImGuiKey_F);
      ctx->Yield(3);
      IM_CHECK(ls::Visible(tool.camera, viewport(), ls::Lamp(fitted)));
      IM_CHECK(ls::Visible(tool.camera, viewport(), ls::Eye(fitted)));
      ctx->ItemClick("**/scene_view/side/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(3);
      IM_CHECK(CaptureLampFrame(ctx, "km_far_side_fit.png"));
      const auto drag = [&](ls::Object object, const char* name) {
        const auto before = gui::g_state.lamp;
        const auto scene = gui::views::LampSceneSnapshot(before);
        const auto handles = ls::Handles(scene, tool.camera, viewport());
        const auto h =
            std::find_if(handles.begin(), handles.end(), [&](const auto& handle) { return handle.object == object; });
        if (h == handles.end())
          return false;
        const ImVec2 start{ tool.canvas.min.x + static_cast<float>(h->screen.x),
                            tool.canvas.min.y + static_cast<float>(h->screen.y) };
        const auto anchor = ls::Project(tool.camera, viewport(), ls::Lamp(scene));
        ctx->MouseMoveToPos(start);
        ctx->MouseDown(ImGuiMouseButton_Left);
        ctx->MouseMoveToPos({ start.x + 30, start.y - (object == ls::Object::kLamp ? 20 : 0) });
        ctx->Yield(3);
        const bool picked = tool.target == object;
        const auto after = gui::views::LampSceneSnapshot(gui::g_state.lamp);
        const auto moved = ls::Project(tool.camera, viewport(), ls::Lamp(after));
        const auto delta = ImGui::GetIO().MousePos;
        const bool follows = std::abs((moved.x - anchor.x) - (delta.x - start.x)) < 1 &&
                             std::abs((moved.y - anchor.y) - (delta.y - start.y)) < 1;
        const bool saved = CaptureLampFrame(ctx, name, true);
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->MouseUp(ImGuiMouseButton_Left);
        ctx->Yield(2);
        return picked && follows && saved && gui::g_state.lamp == before;
      };
      IM_CHECK(drag(ls::Object::kLampX, "km_far_constrained_drag.png"));
      IM_CHECK(drag(ls::Object::kLamp, "km_far_free_drag.png"));
      ctx->ItemInputValue(id(form, "lamp.ground_distance", "###scalar_input"), 20.0f);
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(3);
      IM_CHECK(CaptureLampFrame(ctx, "km_near_side_fit.png"));
      IM_CHECK(drag(ls::Object::kLampX, "km_near_constrained_drag.png"));
      IM_CHECK(drag(ls::Object::kLamp, "km_near_free_drag.png"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "unattenuated_reach_guidance_tracks_real_edits");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ScopedRunScene scene;
      IM_CHECK(scene.ok());
      gui::g_state.use_lamp = true;
      SeedFiniteRun(0.125f);
      ctx->Yield(3);
      const auto* main = ctx->ItemInfo("**/lamp.radius/###scalar_input").Window;
      IM_CHECK(main);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      ImGui::SetWindowPos("Lamp Scene (3D)###lamp_scene", { 10, 60 });
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 1120, 880 });
      ctx->Yield(3);
      const auto* form = ctx->ItemInfo("**/lamp.extinction_per_km/###scalar_input").Window;
      IM_CHECK(form);
      const auto field = [&](const char* key, const char* part = "###scalar_input") {
        return ImHashStr(part, 0, ImHashStr(key, 0, form->ID));
      };
      const auto check = [&](bool expected, const char* capture, bool invalid = false) {
        ctx->MouseMoveToPos({ -100, -100 });
        ctx->Yield(3);
        const auto before = gui::SerializeGuiStateJson(gui::g_state);
        const std::string advice =
            "Unlimitedreachwithoutextinction:distantcrystalsmayproducesparse,brightcontributions."
            "InLampScene,tryRange100morrealisticExtinction(e.g.1/km);heightboundsorbeamdirection"
            "canalsohelp.Thesechangethephysicalscene.";
        for (const auto* window : { main, form }) {
          const auto drawn = lumice::test::DrawnAscii(*window->DrawList, window->InnerClipRect);
          const bool found = drawn.find(advice) != std::string::npos;
          const bool error = drawn.find("Invalidlayerorder:lowerheightexceedsupperheight.") != std::string::npos;
          ctx->LogInfo("host=%s advice=%d invalid=%d expected=%d/%d", window->Name, found, error, expected, invalid);
          if (found != expected || error != invalid) {
            ctx->LogInfo("drawn=%s", drawn.c_str());
            CaptureLampFrame(ctx, capture);
            return false;
          }
        }
        return CaptureLampFrame(ctx, capture) && gui::SerializeGuiStateJson(gui::g_state) == before;
      };
      IM_CHECK(check(false, "reach_fresh.png"));
      ctx->ItemInputValue(field("lamp.extinction_per_km"), "0");
      IM_CHECK(check(true, "reach_open_above.png"));
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 720, 400 });
      ctx->Yield(3);
      ctx->ScrollToBottom(form->ID);
      IM_CHECK(check(true, "reach_compact_scrolled.png"));
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 1120, 880 });
      ctx->Yield(3);
      ctx->ScrollToTop(form->ID);
      IM_CHECK(TypeLampCoordinate(ctx, main, "lamp.ground_distance", "15", false));
      IM_CHECK(TypeLampCoordinate(ctx, main, "lamp.height", "9.25", true));
      ctx->ItemClick(field("lamp.extinction_per_km"));
      ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
      ctx->KeyChars("1");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 1);
      IM_CHECK(check(false, "reach_attenuation_draft.png"));
      ctx->KeyPress(ImGuiKey_Escape);
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 0);
      IM_CHECK(check(true, "reach_attenuation_cancelled.png"));
      ctx->ItemClick(field("lamp.has_z_min", "###boolean"));
      IM_CHECK(check(true, "reach_both_open.png"));
      ctx->ItemClick(field("lamp.has_z_max", "###boolean"));
      IM_CHECK(check(true, "reach_open_below.png"));
      ctx->ItemClick(field("lamp.has_z_min", "###boolean"));
      IM_CHECK(check(false, "reach_both_bounded.png"));
      ctx->ItemInputValue(field("lamp.z_min"), "40");
      IM_CHECK(check(false, "reach_invalid_order.png", true));
      ctx->ItemClick(field("lamp.has_z_min", "###boolean"));
      ctx->ItemInputValue(field("lamp.range"), "100");
      IM_CHECK(check(false, "reach_finite_range.png"));
      ctx->ItemInputValue(field("lamp.range"), "0");
      ctx->ItemInputValue(field("lamp.extinction_per_km"), "0.000001");
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 0.000001f);
      IM_CHECK(check(false, "reach_tiny_attenuation.png"));
      ctx->ItemInputValue(field("lamp.extinction_per_km"), "0");
      ctx->ItemClick(field("lamp.beam_enabled", "###boolean"));
      ctx->ItemClick("**/beam_presets/up/###command");
      ctx->ItemInputValue(field("lamp.beam_half_angle"), "70");
      IM_CHECK(check(false, "reach_up_bounded.png"));
      ctx->ItemClick("**/beam_presets/down/###command");
      ctx->ItemInputValue(field("lamp.beam_half_angle"), "70");
      IM_CHECK(check(true, "reach_down_open.png"));
      ctx->ItemClick(field("lamp.has_z_max", "###boolean"));
      ctx->ItemClick(field("lamp.has_z_min", "###boolean"));
      ctx->ItemInputValue(field("lamp.z_min"), "0");
      IM_CHECK(check(false, "reach_down_bounded.png"));
      ctx->ItemInputValue(field("lamp.beam_half_angle"), "90");
      IM_CHECK(check(true, "reach_down_tangent.png"));
      ctx->ItemClick(field("lamp.has_z_min", "###boolean"));
      IM_CHECK(check(true, "reach_beam_unbounded.png"));
      ctx->ItemClick(field("lamp.beam_enabled", "###boolean"));
      IM_CHECK(check(true, "reach_omni_unbounded.png"));
      // The advisory must not block the real Run adapter or rewrite the physical scene.
      gui::views::LampSceneSession().open = false;
      const auto lamp = gui::g_state.lamp;
      ctx->ItemClick(kRunBtn);
      IM_CHECK(ReachedDoneAndLatched(ctx));
      IM_CHECK_EQ(gui::g_state.lamp, lamp);
      IM_CHECK(gui::g_state.last_committed_state);
      IM_CHECK_EQ(gui::g_state.last_committed_state->lamp, lamp);
      ctx->ItemClick("**/light_source/sun/###command");
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.use_lamp);
      IM_CHECK(!gui::views::LampSceneSession().open);
      IM_CHECK(
          lumice::test::DrawnAscii(*main->DrawList, main->InnerClipRect).find("Unlimitedreachwithoutextinction:") ==
          std::string::npos);
      IM_CHECK(CaptureLampFrame(ctx, "reach_sun.png"));
      const auto example = std::filesystem::path(LUMICE_E2E_CONFIG_DIR).parent_path().parent_path().parent_path() /
                           "examples" / "street_lamp_halo.json";
      gui::DoOpen(example);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.use_lamp);
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 1);
      IM_CHECK_EQ(gui::g_state.lamp.range, 0);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.15f);
      IM_CHECK_EQ(gui::g_state.sim.ray_num_millions, 0.5f);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      ImGui::SetWindowPos("Lamp Scene (3D)###lamp_scene", { 10, 60 });
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 1120, 880 });
      IM_CHECK(check(false, "reach_loaded_street_example.png"));
    };
  }

  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "coordinate_keyboard_edits_keep_drafts_registry");
    t->GuiFunc = DrawRegisteredLampFields;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.use_lamp = true;
      registered_lamp_narrow = false;
      unrelated_scalar = 0.001234567f;
      ctx->Yield(3);
      const auto* host = ImGui::FindWindowByName("Registered Lamp fields");
      IM_CHECK(host);
      IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.ground_distance"));
      IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.height"));
      registered_lamp_narrow = true;
      ctx->Yield(3);
      IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.ground_distance", true));
      IM_CHECK(LampKeyboardToSlider(ctx, host, "lamp.height", true));
      registered_lamp_narrow = false;
      ctx->Yield(3);
      IM_CHECK(LampCoordinateIdleFrames(ctx, host, "lamp.ground_distance", false));
      IM_CHECK(LampCoordinateIdleFrames(ctx, host, "lamp.height", true));
      int kept = 0;
      for (const char* key : { "lamp.ground_distance", "lamp.height" }) {
        for (const char* text : { "15", "137.5", "9.25" })
          kept += TypeLampCoordinate(ctx, host, key, text, true);
      }
      IM_CHECK_EQ(kept, 6);
      IM_CHECK(LampCoordinateResyncAndCancel(ctx, host, "lamp.ground_distance"));
      IM_CHECK(LampCoordinateResyncAndCancel(ctx, host, "lamp.height"));
      const auto input = ImHashStr("###scalar_input", 0, ImHashStr("precise", 0, host->ID));
      ctx->ItemClick(input);
      ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
      for (const char c : std::string("0.123456789")) {
        const char one[]{ c, 0 };
        ctx->KeyChars(one);
        ctx->Yield(2);
      }
      IM_CHECK_EQ(unrelated_scalar, 0.123456789f);
      const auto* editing = ImGui::GetInputTextState(input);
      IM_CHECK(editing);
      IM_CHECK_EQ(std::string(editing->TextA.Data), "0.123456789");
      unrelated_scalar = std::nextafter(unrelated_scalar, 1.0f);
      const float pushed = unrelated_scalar;
      ctx->Yield(3);
      IM_CHECK_EQ(unrelated_scalar, pushed);
      char exact[32];
      std::snprintf(exact, sizeof(exact), "%.9g", pushed);
      editing = ImGui::GetInputTextState(input);
      IM_CHECK(editing);
      IM_CHECK_EQ(std::string(editing->TextA.Data), exact);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(unrelated_scalar, pushed);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "coordinate_keyboard_edits_cross_window_registry");
    t->GuiFunc = DrawRegisteredLampFields;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.use_lamp = true;
      registered_lamp_narrow = false;
      ctx->Yield(3);
      const auto* main = ImGui::FindWindowByName("##RightPanel");
      const auto* registry = ImGui::FindWindowByName("Registered Lamp fields");
      IM_CHECK(main && registry);
      int passed = 0;
      for (const bool narrow : { false, true }) {
        registered_lamp_narrow = narrow;
        ctx->Yield(3);
        for (const char* key : { "lamp.ground_distance", "lamp.height" }) {
          passed += LampCrossWindowSlider(ctx, registry, main, key, narrow);
          passed += LampCrossWindowSlider(ctx, main, registry, key, narrow);
        }
      }
      IM_CHECK_EQ(passed, 8);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "coordinate_keyboard_edits_cross_window_product");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      // Leave the main form exposed while the nonmodal tool owns keyboard focus.
      ImGui::SetWindowPos("Lamp Scene (3D)###lamp_scene", { 10, 60 });
      ctx->Yield(3);
      const auto* main = ImGui::FindWindowByName("##RightPanel");
      const auto* scene = ctx->ItemInfo("**/lamp.eye_height/###scalar_input").Window;
      IM_CHECK(main && scene);
      int passed = 0;
      for (const char* key : { "lamp.ground_distance", "lamp.height" }) {
        passed += LampCrossWindowSlider(ctx, scene, main, key);
        passed += LampCrossWindowSlider(ctx, main, scene, key);
      }
      IM_CHECK_EQ(passed, 4);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "coordinate_keyboard_edits_keep_drafts_main");
    t->TestFunc = [](ImGuiTestContext* ctx) { CheckLampKeyboardEdits(ctx, false); };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "coordinate_keyboard_edits_keep_drafts_scene");
    t->TestFunc = [](ImGuiTestContext* ctx) { CheckLampKeyboardEdits(ctx, true); };
  }
  {
    auto* t =
        IM_REGISTER_TEST(engine, "lamp_scene", "observer_feet_use_world_ground_and_simplify_with_projected_height");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      namespace ls = lumice::lamp_scene;
      ResetTestState();
      gui::g_state.use_lamp = true;
      // Coincident layer/eye handles must not move the physical observer illustration.
      gui::g_state.lamp.has_z_min = true;
      gui::g_state.lamp.z_min = 0;
      ctx->Yield(2);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->MouseMoveToPos({ -100, -100 });
      ctx->Yield(3);
      auto& tool = gui::views::LampSceneSession();
      auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
      IM_CHECK(window);
      const auto before = gui::SerializeGuiStateJson(gui::g_state);
      const auto observe = [&](ls::View view, double yaw, double elevation, double span, const char* name, int detail) {
        tool.camera.view = view;
        tool.camera.top_orbit = false;
        tool.camera.yaw = yaw;
        tool.camera.elevation = elevation;
        tool.camera.target = { 0, 0, 0.8 };
        tool.camera.vertical_span = span;
        tool.fitted = true;
        ctx->Yield(2);
        const auto canvas = tool.canvas;
        // Independent analytic pinhole/orthographic ruler, not Project or CameraFrame.
        const auto project = [&](double z) {
          const double width = canvas.max.x - canvas.min.x, height = canvas.max.y - canvas.min.y;
          const double angle = elevation * std::acos(-1.0) / 180;
          double y = z - 0.8;
          double scale = height / span;
          if (view == ls::View::kOblique) {
            const double distance = span / (2 * std::tan(std::acos(-1.0) / 12));
            scale *= distance / (distance - std::sin(angle) * y);
            y *= std::cos(angle);
          } else if (view == ls::View::kTop)
            y = 0;
          return ImVec2{ canvas.min.x + static_cast<float>(width / 2),
                         canvas.min.y + static_cast<float>(height / 2 - y * scale) };
        };
        const auto foot = project(0), eye = project(gui::g_state.lamp.eye_height);
        const auto color = ImGui::GetColorU32(ImVec4(0.70f, 0.76f, 0.79f, 1));
        const auto& draw = *window->DrawList;
        const auto covers = [&](ImVec2 p) {
          const auto cross = [](ImVec2 a, ImVec2 b, ImVec2 q) {
            return (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x);
          };
          for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
            const auto& a = draw.VtxBuffer[draw.IdxBuffer[i]];
            const auto& b = draw.VtxBuffer[draw.IdxBuffer[i + 1]];
            const auto& c = draw.VtxBuffer[draw.IdxBuffer[i + 2]];
            if (a.col != color || b.col != color || c.col != color || std::abs(cross(a.pos, b.pos, c.pos)) < 0.01f)
              continue;
            const auto x = cross(a.pos, b.pos, p), y = cross(b.pos, c.pos, p), z = cross(c.pos, a.pos, p);
            if ((x >= 0 && y >= 0 && z >= 0) || (x <= 0 && y <= 0 && z <= 0))
              return true;
          }
          return false;
        };
        // AddLine snaps its center by half a pixel before rasterizing; the ground ruler stays world-derived.
        const ImVec2 foot_ink{ foot.x + 0.5f, foot.y + 0.5f };
        if (!covers(eye) || (detail > 0 && !covers(foot_ink))) {
          CaptureLampFrame(ctx, name);
          ctx->LogError("Observer %s: eye (%g,%g) ink=%d; ground (%g,%g) ink=%d", name, eye.x, eye.y, covers(eye),
                        foot.x, foot.y, covers(foot));
          return false;
        }
        int vertices = 0;
        for (const auto& vertex : draw.VtxBuffer) {
          if (vertex.col != color || !ImRect(canvas.min, canvas.max).Contains(vertex.pos))
            continue;
          ++vertices;
          if (detail == 0 && std::hypot(vertex.pos.x - eye.x, vertex.pos.y - eye.y) > gui::UiPx(3))
            return false;
          if (detail == 1 && std::abs(vertex.pos.x - eye.x) > gui::UiPx(3))
            return false;
        }
        return vertices > 0 && CaptureLampFrame(ctx, name) && gui::SerializeGuiStateJson(gui::g_state) == before;
      };
      IM_CHECK(observe(ls::View::kOblique, -60, 25, 12, "e1_observer_3d_low.png", 2));
      IM_CHECK(observe(ls::View::kOblique, 45, 65, 12, "e1_observer_3d_high.png", 2));
      IM_CHECK(observe(ls::View::kSide, 0, 0, 12, "e1_observer_side.png", 2));
      IM_CHECK(observe(ls::View::kSide, 0, 0, 100, "e1_observer_line.png", 1));
      IM_CHECK(observe(ls::View::kSide, 0, 0, 1000, "e1_observer_eye_only.png", 0));
      IM_CHECK(observe(ls::View::kTop, 0, 0, 12, "e1_observer_top.png", 0));
    };
  }
  {
    auto* t =
        IM_REGISTER_TEST(engine, "lamp_scene", "radius_readouts_are_three_significant_digits_without_model_rounding");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_e1_readouts");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ResetTestState();
      ctx->Yield(2);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 1);
      const auto* main = ctx->ItemInfo("**/lamp.radius/###scalar_input").Window;
      IM_CHECK(main);
      IM_CHECK(CaptureLampFrame(ctx, "e1_main_normal.png"));
      const auto exercise = [&](const ImGuiWindow* host, const char* name) {
        const auto id = ImHashStr("lamp.radius", 0, host->ID);
        const auto input = ImHashStr("###scalar_input", 0, id);
        const auto slider = ImHashStr("###scalar_slider", 0, id);
        for (const char* text : { "0", "0.00123", "0.0123", "0.0567", "0.15", "0.153" }) {
          ctx->ItemInputValue(input, text);
          ctx->KeyPress(ImGuiKey_Escape);
          ctx->MouseMoveToPos({ -100, -100 });
          ctx->Yield(2);
          const float original = std::strtof(text, nullptr);
          const auto shown = lumice::test::DrawnAscii(*host->DrawList, ctx->ItemInfo(input).RectFull);
          if (gui::g_state.lamp.radius != original || shown != text) {
            ctx->LogError("%s radius %s rendered '%s'", name, text, shown.c_str());
            return false;
          }
          const std::string capture = std::string("e1_") + name + "_radius_" + text + ".png";
          if (!CaptureLampFrame(ctx, capture.c_str()))
            return false;
          ctx->MouseMove(input);
          ctx->Yield(2);
          char exact[32];
          std::snprintf(exact, sizeof(exact), "%.9g", original);
          if (gui::g_state.lamp.radius != original)
            return false;
          ctx->ItemClick(input);
          ctx->Yield(2);
          const auto* editing = ImGui::GetInputTextState(input);
          if (!editing || std::string(editing->TextA.Data) != exact || gui::g_state.lamp.radius != original) {
            ctx->LogError("%s radius %s exact activation text '%s' expected '%s'", name, text,
                          editing ? editing->TextA.Data : "<inactive>", exact);
            return false;
          }
          ctx->KeyPress(ImGuiKey_Escape);
          // An actual held track drag must update the paired readout without rounding storage.
          const auto track = ctx->ItemInfo(slider).RectFull;
          ctx->MouseMoveToPos(track.GetCenter());
          ctx->MouseDown(ImGuiMouseButton_Left);
          ctx->MouseMoveToPos({ track.GetCenter().x + 3, track.GetCenter().y });
          ctx->Yield(2);
          char dragging[32];
          std::snprintf(dragging, sizeof(dragging), "%.3g", gui::g_state.lamp.radius);
          const auto dragged = lumice::test::DrawnAscii(*host->DrawList, ctx->ItemInfo(input).RectFull);
          ctx->MouseUp(ImGuiMouseButton_Left);
          if (dragged != dragging)
            return false;
          ctx->ItemInputValue(input, text);
          ctx->KeyPress(ImGuiKey_Escape);
          const auto path = GuiTestTempPath("e1_radius.lmc");
          if (!gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false))
            return false;
          gui::GuiState loaded;
          gui::LmcTexture texture;
          if (!gui::LoadLmcFile(path, loaded, texture) || loaded.lamp.radius != original)
            return false;
        }
        ctx->ItemInputValue(input, "2.1234567");
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->MouseMoveToPos({ -100, -100 });
        ctx->Yield(2);
        if (gui::g_state.lamp.radius != 2.1234567f ||
            lumice::test::DrawnAscii(*host->DrawList, ctx->ItemInfo(input).RectFull) != "2.12")
          return false;
        const auto path = GuiTestTempPath("e1_radius_exact.lmc");
        gui::GuiState reopened;
        gui::LmcTexture texture;
        if (!gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false) || !gui::LoadLmcFile(path, reopened, texture))
          return false;
        return reopened.lamp.radius == 2.1234567f;
      };
      IM_CHECK(exercise(main, "main"));
      gui::g_state.lamp.has_z_max = true;
      gui::g_state.lamp.z_min = 5;
      gui::g_state.lamp.z_max = 2;
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "e1_main_error.png"));
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      const auto* form = ctx->ItemInfo("**/lamp.eye_height/###scalar_input").Window;
      IM_CHECK(form);
      IM_CHECK(exercise(form, "scene"));
      ctx->ScrollToBottom(form->ID);
      IM_CHECK(CaptureLampFrame(ctx, "e1_scene_error.png"));
      gui::g_state.lamp.z_min = -1.6f;
      gui::g_state.lamp.z_max = 28.4f;
      ctx->ScrollToTop(form->ID);
      IM_CHECK(CaptureLampFrame(ctx, "e1_scene_normal.png"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "perspective_depth_drag_zoom_and_projection_help");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      namespace ls = lumice::lamp_scene;
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_perspective");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ResetTestState();
      gui::g_state.use_lamp = true;
      gui::g_state.lamp.beam_enabled = true;
      gui::g_state.lamp.beam_tilt = 0;
      gui::g_state.lamp.beam_half_angle = 20;
      gui::g_state.lamp.range = 25;
      gui::g_state.lamp.has_z_max = true;
      gui::g_state.lamp.z_max = 30;
      ctx->Yield(2);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      auto& tool = gui::views::LampSceneSession();
      const auto viewport = [&] {
        return ls::Viewport{ tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y };
      };
      const auto screen = [&](ls::Vec2 p) {
        return ImVec2{ tool.canvas.min.x + static_cast<float>(p.x), tool.canvas.min.y + static_cast<float>(p.y) };
      };
      // Independent world-to-pinhole ruler, not production projection/basis.
      const auto pinhole = [&](ls::Vec3 p) {
        const auto& c = tool.camera;
        const double rad = std::acos(-1.0) / 180, yaw = c.yaw * rad, elevation = c.elevation * rad;
        const double dx = p.x - c.target.x, dy = p.y - c.target.y, dz = p.z - c.target.z;
        const double x = -std::sin(yaw) * dx + std::cos(yaw) * dy;
        const double y = -std::sin(elevation) * (std::cos(yaw) * dx + std::sin(yaw) * dy) + std::cos(elevation) * dz;
        const double depth = c.vertical_span / (2 * std::tan(15 * rad)) -
                             std::cos(elevation) * (std::cos(yaw) * dx + std::sin(yaw) * dy) - std::sin(elevation) * dz;
        const double scale = viewport().height / (2 * std::tan(15 * rad) * depth);
        return ls::Vec2{ viewport().width / 2 + x * scale, viewport().height / 2 - y * scale };
      };
      const auto physical = gui::SerializeGuiStateJson(gui::g_state);
      const auto modes = [&] {
        for (const auto* key : { "3d", "side", "top", "3d" }) {
          const std::string path = std::string("**/scene_view/") + key + "/###command";
          ctx->ItemClick(path.c_str());
          ctx->MouseMoveToPos({ -100, -100 });
          ctx->Yield(2);
          for (const auto* window : ImGui::GetCurrentContext()->Windows)
            if (window->Active && !window->Hidden && (window->Flags & ImGuiWindowFlags_Tooltip))
              return false;
          ctx->MouseMove(path.c_str());
          ctx->Yield(3);
          int tips = 0;
          const bool perspective = std::string(key) == "3d";
          for (const auto* window : ImGui::GetCurrentContext()->Windows) {
            if (!window->Active || window->Hidden || !(window->Flags & ImGuiWindowFlags_Tooltip))
              continue;
            ++tips;
            const auto text = lumice::test::DrawnAscii(*window->DrawList, window->InnerRect);
            if (text.find(perspective ? "30-degreeperspective" : "orthographic") == std::string::npos)
              return false;
          }
          const auto name = std::string("d3_") + key + "_hover.png";
          if (tips != 1 || !CaptureLampFrame(ctx, name.c_str(), true) ||
              gui::SerializeGuiStateJson(gui::g_state) != physical)
            return false;
          const auto idle = std::string("d3_") + key + "_scene.png";
          if (!CaptureLampFrame(ctx, idle.c_str()))
            return false;
        }
        return true;
      };
      IM_CHECK(modes());
      const auto drag_matrix = [&] {
        for (auto id : { ls::Object::kLamp, ls::Object::kLampX, ls::Object::kLampHeight, ls::Object::kEye,
                         ls::Object::kLayerLower, ls::Object::kLayerUpper, ls::Object::kRange, ls::Object::kBeamAxis,
                         ls::Object::kBeamWidth }) {
          const auto saved = gui::g_state.lamp;
          const auto scene = gui::views::LampSceneSnapshot(saved);
          const auto handles = ls::Handles(scene, tool.camera, viewport());
          const auto found =
              std::find_if(handles.begin(), handles.end(), [&](const auto& h) { return h.object == id; });
          if (found == handles.end()) {
            ctx->LogInfo("Missing perspective handle %d", static_cast<int>(id));
            return false;
          }
          ls::Vec3 anchor =
              id == ls::Object::kLampX || id == ls::Object::kLampHeight ? ls::Lamp(scene) : found->position;
          const double rad = std::acos(-1.0) / 180, yaw = tool.camera.yaw * rad;
          const ls::Vec3 right{ -std::sin(yaw), std::cos(yaw), 0 };
          ls::Vec3 desired = anchor + (id == ls::Object::kLampX || id == ls::Object::kRange ? ls::Vec3{ 1.5, 0, 0 } :
                                       id == ls::Object::kLamp                              ? ls::Vec3{ 1.5, 0, 0.8 } :
                                                                                              ls::Vec3{ 0, 0, 0.8 });
          if (id == ls::Object::kBeamAxis)
            desired = anchor + right * (ls::BeamDisplayLength(scene) * 0.1);
          if (id == ls::Object::kBeamWidth) {
            const ls::Vec3 transverse{ -std::cos(yaw), -std::sin(yaw), 0 };
            desired = ls::Lamp(scene) + (transverse * std::sin(25 * rad) + ls::Vec3{ 0, 0, -std::cos(25 * rad) }) *
                                            ls::BeamDisplayLength(scene);
          }
          const auto a = pinhole(anchor), b = pinhole(desired);
          const ls::Vec2 grab{ found->screen.x + 2, found->screen.y - 1 };
          ctx->MouseMoveToPos(screen(grab));
          ctx->Yield(2);
          if (tool.hover != id)
            return false;
          ctx->MouseDown(ImGuiMouseButton_Left);
          ctx->Yield(2);
          if (tool.target != id || !(gui::g_state.lamp == saved))
            return false;
          const auto press = ImGui::GetIO().MousePos;
          ctx->MouseMoveToPos(screen({ grab.x + b.x - a.x, grab.y + b.y - a.y }));
          ctx->Yield(2);
          const auto pointer = ImGui::GetIO().MousePos;
          const ls::Vec2 pixels{ pointer.x - press.x, pointer.y - press.y };
          const auto g = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
          const double actual = id == ls::Object::kLamp || id == ls::Object::kLampX ? g.distance :
                                id == ls::Object::kLampHeight                       ? g.height :
                                id == ls::Object::kEye                              ? g.eye_height :
                                id == ls::Object::kLayerLower                       ? g.lower_height :
                                id == ls::Object::kLayerUpper                       ? g.upper_height :
                                id == ls::Object::kRange                            ? gui::g_state.lamp.range :
                                id == ls::Object::kBeamWidth ? gui::g_state.lamp.beam_half_angle :
                                                               gui::g_state.lamp.beam_tilt;
          const double expected = id == ls::Object::kLamp || id == ls::Object::kLampX || id == ls::Object::kRange ?
                                      anchor.x + 1.5 :
                                  id == ls::Object::kBeamWidth ? 25 :
                                  id == ls::Object::kBeamAxis  ? std::atan(0.1) / rad :
                                                                 anchor.z + 0.8;
          ctx->LogInfo("perspective screen drag object=%d actual=%g requested_before_pixel_rounding=%g",
                       static_cast<int>(id), actual, expected);
          // ImGui truncates real pointer coordinates to pixels. Judge against the
          // captured event, not the fractional position requested by the test.
          if (id == ls::Object::kBeamAxis) {
            const double elevation = tool.camera.elevation * rad;
            const ls::Vec3 up{ -std::sin(elevation) * std::cos(yaw), -std::sin(elevation) * std::sin(yaw),
                               std::cos(elevation) };
            const double pixel_scale = pinhole(anchor + right).x - a.x;
            const auto direction = ls::Vec3{ 0, 0, -1 } + (right * pixels.x - up * pixels.y) *
                                                              (1 / (pixel_scale * ls::BeamDisplayLength(scene)));
            const double tilt = std::atan2(std::hypot(direction.x, direction.y), -direction.z) / rad;
            if (std::abs(actual - tilt) > 1e-4)
              return false;
          } else if (id == ls::Object::kBeamWidth) {
            const auto edge = [&](double angle) {
              return pinhole(ls::Lamp(scene) + (ls::Vec3{ -std::cos(yaw), -std::sin(yaw), 0 } * std::sin(angle * rad) +
                                                ls::Vec3{ 0, 0, -std::cos(angle * rad) }) *
                                                   ls::BeamDisplayLength(scene));
            };
            const auto q = edge(actual), next = edge(actual + 0.001);
            const double gx = next.x - q.x, gy = next.y - q.y;
            const double residual = ((a.x + pixels.x - q.x) * gx + (a.y + pixels.y - q.y) * gy) / std::hypot(gx, gy);
            if (std::abs(residual) > 0.002 || actual < 20 || actual > 30)
              return false;
          } else {
            const auto point =
                id == ls::Object::kLamp ?
                    ls::Vec3{ g.distance, 0, g.height } :
                id == ls::Object::kLampX || id == ls::Object::kRange ?
                    anchor + ls::Vec3{ actual - (id == ls::Object::kRange ? scene.range : scene.lamp_x), 0, 0 } :
                    ls::Vec3{ anchor.x, anchor.y, actual };
            const auto q = pinhole(point);
            if (id == ls::Object::kLayerLower || id == ls::Object::kLayerUpper) {
              const auto current =
                  ls::Handles(gui::views::LampSceneSnapshot(gui::g_state.lamp), tool.camera, viewport());
              const auto h =
                  std::find_if(current.begin(), current.end(), [&](const auto& item) { return item.object == id; });
              if (h == current.end() || std::hypot(h->anchor.x - q.x, h->anchor.y - q.y) > 0.002)
                return false;
            }
            double dx = pixels.x, dy = pixels.y;
            if (id != ls::Object::kLamp) {
              const double gx = b.x - a.x, gy = b.y - a.y;
              const double t = (dx * gx + dy * gy) / (gx * gx + gy * gy);
              dx = gx * t;
              dy = gy * t;
            }
            if (std::hypot(q.x - a.x - dx, q.y - a.y - dy) > 0.002)
              return false;
          }
          const auto capture = "d3_drag_" + std::to_string(static_cast<int>(id)) + ".png";
          if (!CaptureLampFrame(ctx, capture.c_str(), true))
            return false;
          ctx->KeyPress(ImGuiKey_Escape);
          ctx->MouseUp(ImGuiMouseButton_Left);
          ctx->Yield(2);
          if (!(gui::g_state.lamp == saved))
            return false;
        }
        return true;
      };
      IM_CHECK(drag_matrix());
      const ls::Vec2 cursor{ viewport().width * 0.32, viewport().height * 0.45 };
      ctx->MouseMoveToPos(screen(cursor));
      const auto pointer = ImGui::GetIO().MousePos;
      const ls::Vec2 actual_cursor{ pointer.x - tool.canvas.min.x, pointer.y - tool.canvas.min.y };
      const auto anchor = ls::Unproject(tool.camera, viewport(), actual_cursor);
      ctx->MouseWheelY(2);
      ctx->Yield(3);
      const auto zoomed = pinhole(anchor);
      IM_CHECK(std::abs(zoomed.x - actual_cursor.x) < 0.02 && std::abs(zoomed.y - actual_cursor.y) < 0.02);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
      IM_CHECK(CaptureLampFrame(ctx, "d3_zoom.png"));
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 720, 440 });
      ctx->Yield(3);
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "d3_compact.png"));
      tool.camera.vertical_span = 5;
      const auto scene = gui::views::LampSceneSnapshot(gui::g_state.lamp);
      tool.camera.target =
          ls::Lamp(scene) + ls::CameraFrame(tool.camera).forward * (ls::CameraDistance(tool.camera) * 1.2);
      ctx->Yield(3);
      const auto handles = ls::Handles(scene, tool.camera, viewport());
      IM_CHECK(
          std::none_of(handles.begin(), handles.end(), [](const auto& h) { return h.object == ls::Object::kLamp; }));
      const auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
      IM_CHECK(
          std::all_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                      [](const auto& vertex) { return std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y); }));
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
      IM_CHECK(CaptureLampFrame(ctx, "d3_camera_plane.png"));

      const auto saved_lamp = gui::g_state.lamp;
      gui::g_state.lamp.radius = 3;
      gui::g_state.lamp.beam_enabled = false;
      tool.grid = false;
      tool.camera = ls::Camera{};
      tool.camera.yaw = -90;
      tool.camera.elevation = 0;
      tool.camera.vertical_span = viewport().height / 10;
      const auto edge_lamp = gui::g_state.lamp;
      const auto edge_scene = gui::views::LampSceneSnapshot(edge_lamp);
      tool.camera.target = ls::Lamp(edge_scene) + ls::Vec3{ (viewport().width / 2 + 1) / 10, 0, 0 };
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "d3_partial_lamp.png"));
      const auto yellow_at = [&](ls::Vec2 local) {
        const auto p = screen(local), origin = ImGui::GetMainViewport()->Pos;
        const auto scale = ImGui::GetIO().DisplayFramebufferScale;
        const int x = static_cast<int>((p.x - origin.x) * scale.x);
        const int y = static_cast<int>((p.y - origin.y) * scale.y);
        if (x < 0 || y < 0 || x >= g_fullframe_capture.width || y >= g_fullframe_capture.height)
          return false;
        const auto offset = (static_cast<size_t>(y) * g_fullframe_capture.width + x) * 4;
        const auto* pixel = g_fullframe_capture.pixels.data() + offset;
        // Opaque-interior lamp ink is yellow; background and neutral strokes are not.
        return pixel[0] > pixel[2] + 50 && pixel[1] > pixel[2] + 30;
      };
      const ls::Vec2 edge_pick{ 5, viewport().height / 2 };
      IM_CHECK(yellow_at(edge_pick));
      IM_CHECK(!yellow_at({ 40, edge_pick.y }));
      ctx->MouseMoveToPos(screen(edge_pick));
      ctx->Yield(2);
      IM_CHECK(tool.hover == ls::Object::kLamp);
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(tool.target == ls::Object::kLamp);
      ctx->MouseMoveToPos(screen({ edge_pick.x + 10, edge_pick.y }));
      ctx->Yield(2);
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance - edge_scene.lamp_x - 1) < 1e-4);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->MouseUp(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.lamp == edge_lamp);
      IM_CHECK(gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kGroundDistance, 300));
      gui::g_state.lamp.radius = 150;
      const auto large_scene = gui::views::LampSceneSnapshot(gui::g_state.lamp);
      tool.camera.target = ls::Lamp(large_scene) + ls::Vec3{ (viewport().width / 2 + 1200) / 10, 0, 0 };
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "d3_partial_large_lamp.png"));
      IM_CHECK(yellow_at({ 250, edge_pick.y }));
      IM_CHECK(!yellow_at({ 350, edge_pick.y }));
      IM_CHECK(ls::Pick(large_scene, tool.camera, viewport(), { 250, edge_pick.y }, 0) == ls::Object::kLamp);

      // A radius and center beyond float range must be clipped before GUI conversion.
      gui::g_state.lamp.distance = std::ldexp(1.0f, 100);
      gui::g_state.lamp.altitude = 0;
      gui::g_state.lamp.radius = std::ldexp(1.0f, 96);
      tool.camera.view = ls::View::kSide;
      tool.camera.vertical_span = viewport().height / std::ldexp(1.0, 100);
      const auto enormous = gui::views::LampSceneSnapshot(gui::g_state.lamp);
      tool.camera.target = ls::Lamp(enormous) + ls::Vec3{ enormous.lamp_radius, 0, 0 };
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "d3_partial_extreme_lamp.png"));
      IM_CHECK(yellow_at({ viewport().width * 0.25, edge_pick.y }));
      IM_CHECK(!yellow_at({ viewport().width * 0.75, edge_pick.y }));
      const auto extreme_handles = ls::Handles(enormous, tool.camera, viewport());
      IM_CHECK(ls::Pick(extreme_handles, { viewport().width * 0.25, edge_pick.y }, 0) == ls::Object::kLamp);
      IM_CHECK(ls::Pick(extreme_handles, { viewport().width * 0.75, edge_pick.y }, 0) == ls::Object::kNone);
      IM_CHECK(
          std::all_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                      [](const auto& vertex) { return std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y); }));
      gui::g_state.lamp = saved_lamp;
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "orbit_near_surface_and_visible_handle_identity");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      namespace ls = lumice::lamp_scene;
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_orbit_handles");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ResetTestState();
      struct RestoreScale {
        ~RestoreScale() { gui::SetUiScaleMultiplierImmediate(1); }
      } restore;
      gui::g_state.use_lamp = true;
      ctx->Yield(2);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      auto& tool = gui::views::LampSceneSession();
      const auto viewport = [&] {
        return ls::Viewport{ tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y };
      };
      const auto physical = gui::SerializeGuiStateJson(gui::g_state);
      const auto project = [&](ls::Vec3 point) { return ls::Project(tool.camera, viewport(), point); };
      const auto orbit_matrix = [&] {
        for (float scale : { 1.0f, 1.5f }) {
          gui::SetUiScaleMultiplierImmediate(scale);
          ctx->Yield(4);
          // Match the original 720x600 probe's canvas, not the enclosing tool.
          auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
          for (int fit = 0; fit < 2; ++fit) {
            ImGui::SetWindowSize(window, { window->Size.x + 720 - static_cast<float>(viewport().width),
                                           window->Size.y + 600 - static_cast<float>(viewport().height) });
            ctx->Yield(3);
          }
          for (auto view : { ls::View::kOblique, ls::View::kSide, ls::View::kTop }) {
            for (auto button : { ImGuiMouseButton_Left, ImGuiMouseButton_Middle }) {
              for (bool horizontal : { true, false }) {
                tool.camera = {};
                tool.camera.view = view;
                tool.fitted = true;
                ctx->Yield(2);
                // Independent physical point toward the viewer: no post-drag angle
                // replay and no call to the shared orbit/basis implementation.
                constexpr double deg = 3.14159265358979323846 / 180;
                const ls::Vec3 near_dir =
                    view == ls::View::kSide ? ls::Vec3{ 0, -10, 0 } :
                    view == ls::View::kTop  ? ls::Vec3{ 0, 0, 10 } :
                                              ls::Vec3{ 10 * std::cos(25 * deg) * std::cos(-60 * deg),
                                                       10 * std::cos(25 * deg) * std::sin(-60 * deg),
                                                       10 * std::sin(25 * deg) };
                const auto point = tool.camera.target + near_dir;
                const auto before = project(point);
                const ImVec2 start{ tool.canvas.min.x + 35, tool.canvas.min.y + 35 };
                ctx->MouseMoveToPos(start);
                ctx->MouseDown(button);
                ctx->Yield(2);
                if (tool.press.action != (button == ImGuiMouseButton_Left ? "orbit" : "orbit_middle"))
                  return false;
                ctx->MouseMoveToPos({ start.x + (horizontal ? 30 : 0), start.y + (horizontal ? 0 : 30) });
                ctx->Yield(2);
                ctx->MouseUp(button);
                ctx->Yield(2);
                const auto after = project(point);
                const double movement = horizontal ? after.x - before.x : after.y - before.y;
                // 10m near-point, 600px/50m, 30 physical pixels at each scale.
                const double angle = 30.0 / (180 * scale), distance = 25 / std::tan(15 * deg);
                const double alignment = horizontal && view == ls::View::kOblique ?
                                             std::cos(25 * deg) * std::cos(25 * deg) * std::cos(angle) +
                                                 std::sin(25 * deg) * std::sin(25 * deg) :
                                             std::cos(angle);
                const double expected = viewport().height / 50 * 10 * std::sin(angle) *
                                        (horizontal && view == ls::View::kOblique ? std::cos(25 * deg) : 1) * distance /
                                        (distance - 10 * alignment);
                ctx->LogInfo("30px scale=%g view=%d button=%d axis=%s: dx=%g dy=%g expected=%g", scale,
                             static_cast<int>(view), button, horizontal ? "right" : "down", after.x - before.x,
                             after.y - before.y, expected);
                if (std::abs(movement - expected) > 0.02 || gui::SerializeGuiStateJson(gui::g_state) != physical)
                  return false;
              }
            }
          }
        }
        return true;
      };
      IM_CHECK(orbit_matrix());
      gui::SetUiScaleMultiplierImmediate(1);
      ctx->Yield(4);
      ctx->ItemClick("**/scene_view/side/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      const auto ground = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
      const auto lamp = project({ ground.distance, 0, ground.height });
      const auto sweep = [&] {
        for (bool horizontal : { true, false }) {
          for (int pixel = 0; pixel <= 28; ++pixel) {
            ctx->MouseMoveToPos({ tool.canvas.min.x + static_cast<float>(lamp.x) + (horizontal ? pixel : 0),
                                  tool.canvas.min.y + static_cast<float>(lamp.y) - (horizontal ? 0 : pixel) });
            ctx->Yield();
            if (tool.hover == ls::Object::kNone)
              return false;
          }
          if (tool.hover != (horizontal ? ls::Object::kLampX : ls::Object::kLampHeight))
            return false;
        }
        return true;
      };
      IM_CHECK(CaptureLampFrame(ctx, "d2_side_handles_idle.png"));
      IM_CHECK(sweep());
      IM_CHECK(CaptureLampFrame(ctx, "d2_height_handle_hover.png", true));
      gui::g_state.lamp.has_z_min = gui::g_state.lamp.has_z_max = true;
      gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kLowerHeight, ground.eye_height);
      gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kUpperHeight, ground.eye_height);
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      const auto coincident = [&] {
        const auto eye = project({ 0, 0, ground.eye_height });
        int offset = 0;
        for (auto id : { ls::Object::kEye, ls::Object::kLayerLower, ls::Object::kLayerUpper }) {
          // Side collapses world y: distinct visible dots must be laid out at 24px intervals.
          const ImVec2 start{ tool.canvas.min.x + static_cast<float>(eye.x) + offset,
                              tool.canvas.min.y + static_cast<float>(eye.y) };
          offset += eye.x < viewport().width / 2 ? 24 : -24;
          ctx->MouseMoveToPos(start);
          ctx->Yield(3);
          if (tool.hover != id)
            return false;
          const auto saved = gui::g_state.lamp;
          ctx->MouseDown(ImGuiMouseButton_Left);
          ctx->Yield(2);
          if (tool.target != id)
            return false;
          ctx->MouseMoveToPos({ start.x, start.y - 20 });
          ctx->Yield(2);
          const auto current = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
          const double step = 20 * tool.camera.vertical_span / viewport().height;
          if (std::abs(current.eye_height - ground.eye_height - (id == ls::Object::kEye ? step : 0)) > 1e-4 ||
              std::abs(current.lower_height - ground.eye_height - (id == ls::Object::kLayerLower ? step : 0)) > 1e-4 ||
              std::abs(current.upper_height - ground.eye_height - (id == ls::Object::kLayerUpper ? step : 0)) > 1e-4 ||
              std::abs(current.height - ground.height) > 1e-4)
            return false;
          for (auto* window : ImGui::GetCurrentContext()->Windows)
            if (window->Active && !window->Hidden && (window->Flags & ImGuiWindowFlags_Tooltip))
              return false;
          const auto capture = "d2_coincident_drag_" + std::to_string(static_cast<int>(id)) + ".png";
          if (!CaptureLampFrame(ctx, capture.c_str(), true))
            return false;
          ctx->KeyPress(ImGuiKey_Escape);
          ctx->MouseUp(ImGuiMouseButton_Left);
          ctx->Yield(2);
          if (!(gui::g_state.lamp == saved))
            return false;
        }
        return true;
      };
      IM_CHECK(CaptureLampFrame(ctx, "d2_coincident_idle.png"));
      IM_CHECK(coincident());
      IM_CHECK(CaptureLampFrame(ctx, "d2_lamp_world_compass.png"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "position_wraps_as_one_group_in_a_narrow_panel");
    // The normal shell fixes the panel at 300 design units. Constrain the real panel renderer here.
    t->GuiFunc = [](ImGuiTestContext*) {
      ImGui::SetNextWindowPos({ 460, 100 });
      ImGui::SetNextWindowSize({ gui::UiPx(220), gui::UiPx(370) });
      if (ImGui::Begin("Narrow light source", nullptr, ImGuiWindowFlags_NoSavedSettings))
        gui::RenderSunControls(gui::g_state);
      ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.use_lamp = true;
      ctx->Yield(4);
      ctx->SetRef("Narrow light source");
      const auto lamp = ctx->ItemInfo("light_source/lamp/###command").RectFull;
      const auto ground = ctx->ItemInfo("main_position/ground/###command");
      const auto eye = ctx->ItemInfo("main_position/eye/###command").RectFull;
      IM_CHECK(ground.Window);
      IM_CHECK_GT(ground.RectFull.Min.y, lamp.Max.y);
      IM_CHECK_EQ(ground.RectFull.Min.y, eye.Min.y);
      IM_CHECK_EQ(ground.RectFull.Max.x, eye.Min.x);
      IM_CHECK(ground.Window->InnerClipRect.Contains(eye));
      const ImRect label(ground.Window->InnerClipRect.Min.x, ground.RectFull.Min.y, ground.RectFull.Min.x, eye.Max.y);
      IM_CHECK_EQ(lumice::test::DrawnAscii(*ground.Window->DrawList, label), "Position");
      IM_CHECK(CaptureLampFrame(ctx, "position_narrow.png"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "registered_forms_precision_layout_and_hover");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_controls_d1");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ResetTestState();
      struct RestoreScale {
        ~RestoreScale() { gui::SetUiScaleMultiplierImmediate(1); }
      } restore;
      ctx->Yield(2);
      IM_CHECK(CaptureLampFrame(ctx, "d1_sun.png"));
      IM_CHECK(!ctx->ItemExists("**/main_position/ground/###command"));
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      const auto main = ctx->ItemInfo("**/lamp.radius/###scalar_input").Window;
      IM_CHECK(main);
      const auto field_id = [](ImGuiWindow* host, const char* key, const char* leaf) {
        return ImHashStr(leaf, 0, ImHashStr(key, 0, host->ID));
      };
      const auto row_fits = [&](ImGuiWindow* host, const char* key) {
        const auto slider = ctx->ItemInfo(field_id(host, key, "###scalar_slider")).RectFull;
        const auto input = ctx->ItemInfo(field_id(host, key, "###scalar_input")).RectFull;
        const auto label = ctx->ItemInfo(field_id(host, key, "###scalar_label")).RectFull;
        return std::abs(slider.Min.y - input.Min.y) <= 1 && std::abs(slider.Min.y - label.Min.y) <= 1 &&
               slider.Max.x < input.Min.x && input.Max.x < label.Min.x && host->InnerClipRect.Contains(label);
      };
      const auto hover = [&](ImGuiID id, const char* expected, const char* capture) {
        ctx->MouseMoveToPos({ -100, -100 });
        ctx->Yield(2);
        for (const auto* window : ImGui::GetCurrentContext()->Windows)
          if (window->Active && !window->Hidden && (window->Flags & ImGuiWindowFlags_Tooltip))
            return false;
        ctx->MouseMove(id, ImGuiTestOpFlags_NoCheckHoveredId);
        ctx->Yield(3);
        int count = 0;
        bool found = false;
        for (const auto* window : ImGui::GetCurrentContext()->Windows) {
          if (!window->Active || window->Hidden || !(window->Flags & ImGuiWindowFlags_Tooltip))
            continue;
          ++count;
          found |= lumice::test::DrawnAscii(*window->DrawList, window->InnerRect).find(expected) != std::string::npos;
          if (window->Size.x > gui::UiPx(400) + 2 * window->WindowPadding.x + 1)
            return false;
        }
        return count == 1 && found && (!capture || CaptureLampFrame(ctx, capture, true));
      };
      const auto position_fits = [&](ImGuiWindow* host, bool beside_source) {
        const auto ground =
            ctx->ItemInfo(beside_source ? "**/main_position/ground/###command" : "**/scene_position/ground/###command")
                .RectFull;
        const auto eye =
            ctx->ItemInfo(beside_source ? "**/main_position/eye/###command" : "**/scene_position/eye/###command")
                .RectFull;
        float left = host->InnerClipRect.Min.x;
        if (beside_source) {
          const auto lamp = ctx->ItemInfo("**/light_source/lamp/###command").RectFull;
          if (lamp.Min.y != ground.Min.y)
            return false;
          left = lamp.Max.x + ImGui::GetStyle().ItemSpacing.x;
        }
        const ImRect label(left, ground.Min.y, ground.Min.x, ground.Max.y);
        return ground.Min.y == eye.Min.y && ground.Max.x == eye.Min.x && host->InnerClipRect.Contains(ground) &&
               host->InnerClipRect.Contains(eye) && lumice::test::DrawnAscii(*host->DrawList, label) == "Position";
      };
      IM_CHECK(position_fits(main, true));
      IM_CHECK(hover(ctx->ItemInfo("**/main_position/ground/###command").ID, "Grounddistance&height",
                     "main_ground_selected.png"));
      IM_CHECK(hover(ctx->ItemInfo("**/main_position/eye/###command").ID, "Eyedistance&altitude", "main_eye.png"));
      IM_CHECK(row_fits(main, "lamp.ground_distance"));
      IM_CHECK(row_fits(main, "lamp.height"));
      IM_CHECK(row_fits(main, "lamp.radius"));
      IM_CHECK(hover(field_id(main, "lamp.ground_distance", "###scalar_label"), "keeplampheightfixed",
                     "d2_main_ground_hover.png"));
      IM_CHECK(hover(field_id(main, "lamp.radius", "###scalar_label"), "0isapointsource", "d1_main_radius_hover.png"));
      IM_CHECK(hover(field_id(main, "lamp.radius", "###scalar_slider"), "exactvalue", nullptr));
      IM_CHECK(hover(field_id(main, "lamp.radius", "###scalar_input"), "eye", nullptr));
      const auto radius = field_id(main, "lamp.radius", "###scalar_input");
      ctx->ItemInputValue(radius, "0.001234567");
      ctx->MouseMoveToPos({ -100, -100 });
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.001234567f);
      IM_CHECK(lumice::test::DrawnAscii(*main->DrawList, ctx->ItemInfo(radius).RectFull).find("0.00123") !=
               std::string::npos);
      ctx->ItemClick(radius);
      ctx->KeyPress(ImGuiKey_Escape);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.001234567f);
      auto slider = ctx->ItemInfo(field_id(main, "lamp.radius", "###scalar_slider")).RectFull;
      ctx->MouseMoveToPos(slider.GetCenter());
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(std::abs(gui::g_state.lamp.radius - 0.25f) < 0.02f);
      ctx->ItemInputValue(radius, 0.001f);
      IM_CHECK(CaptureLampFrame(ctx, "d1_lamp_main.png"));
      ctx->ItemClick("**/main_position/eye/###command");
      ctx->Yield(2);
      IM_CHECK(
          hover(ctx->ItemInfo("**/main_position/eye/###command").ID, "Eyedistance&altitude", "main_eye_selected.png"));
      IM_CHECK(row_fits(main, "lamp.distance"));
      IM_CHECK(row_fits(main, "lamp.altitude"));
      IM_CHECK(hover(field_id(main, "lamp.distance", "###scalar_label"), "keepaltitudefixed", "d1_main_eye_hover.png"));
      ctx->ItemInputValue(field_id(main, "lamp.distance", "###scalar_input"), 2000.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.distance, 2000);
      const auto before = gui::SerializeGuiStateJson(gui::g_state);
      const auto epoch = gui::g_state.committed_epoch;
      ctx->ItemClick("**/main_position/ground/###command");
      ctx->Yield(2);
      ctx->ItemClick("**/main_position/eye/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), before);
      IM_CHECK_EQ(gui::g_state.committed_epoch, epoch);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      const auto form = ctx->ItemInfo("**/lamp.eye_height/###scalar_input").Window;
      IM_CHECK(form);
      IM_CHECK(row_fits(form, "lamp.radius"));
      ctx->ItemClick("**/scene_position/ground/###command");
      IM_CHECK(hover(field_id(form, "lamp.ground_distance", "###scalar_slider"), "keeplampheightfixed",
                     "d2_scene_ground_hover.png"));
      const auto sub_radius = field_id(form, "lamp.radius", "###scalar_input");
      ctx->ItemInputValue(sub_radius, "0.001234567");
      ctx->MouseMoveToPos({ -100, -100 });
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.001234567f);
      slider = ctx->ItemInfo(field_id(form, "lamp.radius", "###scalar_slider")).RectFull;
      ctx->MouseMoveToPos(slider.GetCenter());
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(std::abs(gui::g_state.lamp.radius - 0.25f) < 0.02f);
      ctx->ItemInputValue(sub_radius, "0.001");
      IM_CHECK(hover(field_id(form, "lamp.radius", "###scalar_label"), "0isapointsource", "d1_scene_radius_hover.png"));
      IM_CHECK(
          hover(field_id(form, "lamp.aim_at_observer", "###boolean"), "Enablethisbeam", "d1_omni_disabled_hover.png"));
      ctx->MouseMove(field_id(form, "lamp.aim_at_observer", "###boolean"), ImGuiTestOpFlags_NoCheckHoveredId);
      ctx->MouseClick(ImGuiMouseButton_Left);
      IM_CHECK(!gui::g_state.lamp.aim_at_observer);
      const auto presets_fit = [&] {
        const auto a = ctx->ItemInfo("**/beam_presets/down/###command").RectFull;
        const auto b = ctx->ItemInfo("**/beam_presets/spot/###command").RectFull;
        return std::abs(a.Min.y - b.Min.y) <= 1 && std::abs(a.GetWidth() - b.GetWidth()) <= 1 &&
               form->InnerClipRect.Contains(a) && form->InnerClipRect.Contains(b);
      };
      IM_CHECK(presets_fit());
      IM_CHECK(CaptureLampFrame(ctx, "d1_scene_normal.png"));
      IM_CHECK(hover(ctx->ItemInfo("**/beam_presets/spot/###command").ID, "keepitsdirection", "d1_preset_hover.png"));
      IM_CHECK(
          hover(ctx->ItemInfo("**/scene_view/fit/###command").ID, "withoutchangingphysicalvalues", "d1_fit_hover.png"));
      ctx->ItemClick("**/beam_presets/spot/###command");
      ctx->ItemClick("**/lamp.aim_at_observer/###boolean");
      ctx->ItemClick("**/scene_position/eye/###command");
      ctx->Yield(2);
      IM_CHECK(position_fits(form, false));
      IM_CHECK(hover(ctx->ItemInfo("**/scene_position/eye/###command").ID, "Eyedistance&altitude",
                     "scene_eye_selected.png"));
      IM_CHECK(
          hover(ctx->ItemInfo("**/scene_position/ground/###command").ID, "Grounddistance&height", "scene_ground.png"));
      IM_CHECK(row_fits(form, "lamp.distance"));
      IM_CHECK(row_fits(form, "lamp.altitude"));
      ctx->ItemInputValue(field_id(form, "lamp.altitude", "###scalar_input"), 30.0f);
      IM_CHECK_EQ(gui::g_state.lamp.beam_tilt, 60);
      ctx->ItemClick("**/lamp.beam_enabled/###boolean");
      IM_CHECK(gui::g_state.lamp.aim_at_observer);
      ctx->ItemClick("**/lamp.beam_enabled/###boolean");
      ctx->ItemClick("**/lamp.aim_at_observer/###boolean");
      IM_CHECK_EQ(gui::g_state.lamp.beam_tilt, 0);
      IM_CHECK_EQ(gui::g_state.lamp.beam_azimuth, 0);
      IM_CHECK_EQ(gui::g_state.lamp.beam_half_angle, 20);
      ctx->ScrollToBottom(form->ID);
      ctx->Yield(2);
      IM_CHECK(hover(field_id(form, "lamp.range", "###scalar_input"), "eye-centeredradiusb", "d1_range_hover.png"));
      IM_CHECK(hover(field_id(form, "lamp.extinction_per_km", "###scalar_label"), "totallamp-crystal-eyepath",
                     "d1_extinction_hover.png"));
      ctx->ScrollToTop(form->ID);
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 720, 540 });
      ctx->Yield(3);
      ctx->ScrollToItemY("**/beam_presets/spot/###command");
      ctx->Yield(2);
      IM_CHECK(presets_fit());
      IM_CHECK(CaptureLampFrame(ctx, "d1_scene_minimum.png"));
      gui::SetUiScaleMultiplierImmediate(1.5f);
      ctx->Yield(5);
      // Scale changes restore the shell's default size; keep this single-viewport probe at the scaled minimum.
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { gui::UiPx(720), gui::UiPx(540) });
      ctx->Yield(3);
      ctx->ScrollToItemY("**/beam_presets/spot/###command");
      ctx->Yield(2);
      IM_CHECK(presets_fit());
      IM_CHECK(CaptureLampFrame(ctx, "d1_scene_scaled.png"));
      IM_CHECK(row_fits(main, "lamp.distance"));
      IM_CHECK(row_fits(main, "lamp.radius"));
      ctx->ScrollToTop(form->ID);
      ctx->Yield(2);
      IM_CHECK(row_fits(form, "lamp.radius"));
      ctx->ItemInputValue(sub_radius, "0.001234567");
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.001234567f);
      IM_CHECK(CaptureLampFrame(ctx, "d1_precision_scaled.png"));
      IM_CHECK(position_fits(form, false));
      gui::views::LampSceneSession().open = false;
      ctx->Yield(2);
      IM_CHECK(position_fits(main, true));
      IM_CHECK(CaptureLampFrame(ctx, "position_scaled.png"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "lamp_scene", "spatial_handles_cancel_views_and_document_lifetime");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto dir = lumice::test_user_defaults::FreshOverlayDir("lamp_scene_gui_b08ec48f");
      lumice::test_user_defaults::ScopedUserConfigSource source(gui::UserConfigSource::kExplicitDir, dir);
      ResetTestState();
      gui::g_state.use_lamp = true;
      gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kHeight, 6);
      gui::EditLampCoordinate(gui::g_state.lamp, gui::LampCoordinate::kGroundDistance, 20);
      gui::g_state.lamp.has_z_max = true;
      const auto archive = [&](const char* filename) { return CaptureLampFrame(ctx, filename); };
      ctx->Yield(2);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(3);
      auto& tool = gui::views::LampSceneSession();
      IM_CHECK(tool.open);
      IM_CHECK(archive("lamp_scene_3d.png"));
      ctx->ItemClick("**/scene_view/side/###command");
      ctx->Yield(2);
      IM_CHECK(archive("lamp_scene_side.png"));
      const auto screen = [&](lumice::lamp_scene::Vec3 world) {
        const auto local = lumice::lamp_scene::Project(
            tool.camera, { tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y }, world);
        return ImVec2(tool.canvas.min.x + local.x, tool.canvas.min.y + local.y);
      };
      auto p = screen({ 20, 0, 6 });
      ctx->MouseMoveToPos(p);
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(tool.target == lumice::lamp_scene::Object::kLamp);
      const float dx = 10 * (tool.canvas.max.y - tool.canvas.min.y) / tool.camera.vertical_span;
      ctx->MouseMoveToPos({ p.x - dx, p.y });
      ctx->Yield(2);
      ctx->LogInfo("Dragged X=%g H=%g", gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance,
                   gui::ReadLampGroundCoordinates(gui::g_state.lamp).height);
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance - 10) <
               tool.camera.vertical_span / (tool.canvas.max.y - tool.canvas.min.y));
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).height - 6) < 1e-4);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance - 20) < 1e-4);
      IM_CHECK(tool.open);
      ctx->MouseUp(ImGuiMouseButton_Left);
      // Shift locks the dominant observable axis; diagonal noise must not move height.
      ctx->MouseMoveToPos(p);
      ctx->KeyDown(ImGuiMod_Shift);
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos({ p.x - dx, p.y - 3 });
      ctx->MouseUp(ImGuiMouseButton_Left);
      ctx->KeyUp(ImGuiMod_Shift);
      ctx->Yield(2);
      ctx->LogInfo("Dragged X=%g H=%g", gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance,
                   gui::ReadLampGroundCoordinates(gui::g_state.lamp).height);
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).distance - 10) <
               tool.camera.vertical_span / (tool.canvas.max.y - tool.canvas.min.y));
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).height - 6) < 1e-4);
      IM_CHECK(archive("lamp_scene_linked.png"));
      const auto epoch = gui::g_state.committed_epoch;
      const auto physical = gui::SerializeGuiStateJson(gui::g_state);
      const auto renderer = gui::g_state.renderer;
      ctx->ItemClick("**/scene_view/top/###command");
      ctx->Yield(2);
      IM_CHECK(archive("lamp_scene_top.png"));
      const auto blank = ImVec2(tool.canvas.min.x + 30, tool.canvas.min.y + 30);
      ctx->MouseMoveToPos(blank);
      ctx->Yield(2);
      const auto span = tool.camera.vertical_span;
      ctx->MouseWheelY(1);
      ctx->Yield(2);
      IM_CHECK_LT(tool.camera.vertical_span, span);
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos({ blank.x + 25, blank.y + 10 });
      ctx->MouseUp(ImGuiMouseButton_Right);
      ctx->KeyPress(ImGuiKey_F);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical);
      IM_CHECK_EQ(gui::g_state.renderer.fov, renderer.fov);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, renderer.azimuth);
      IM_CHECK_EQ(gui::g_state.committed_epoch, epoch);
      // All complex fields remain reachable in the independent scroll body.
      ctx->ItemClick("**/beam_presets/spot/###command");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.lamp.beam_enabled);
      IM_CHECK_EQ(gui::g_state.lamp.beam_half_angle, 20);
      ctx->ItemClick("**/lamp.aim_at_observer/###boolean");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.lamp.aim_at_observer);
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 2.0f);
      ctx->Yield(2);
      IM_CHECK(std::abs(gui::ReadLampGroundCoordinates(gui::g_state.lamp).height - 6) < 1e-4);
      ctx->ItemClick("**/scene_view/3d/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      IM_CHECK(archive("lamp_scene_beam.png"));
      // Saving the shared startup default leaves the live coordinate choice unchanged.
      gui::OpenDefaultsPanel(gui::g_state, gui::DefaultsPanelSection::kSettings);
      ctx->Yield(3);
      const auto settings = ctx->ItemInfo("**/defaults_app_use_gpu/###command").Window;
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("defaults_app_lamp_coordinates", 0, settings->ID)));
      ctx->ItemClick("**/Eye distance & altitude/###choice");
      ctx->ItemClick("**/defaults_save/###command");
      ctx->ItemClick("**/defaults_close/###command");
      ctx->Yield(2);
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(gui::ReadLampMainCoordinatesFromDoc(gui::ReadActiveOverlayDoc()) == gui::LampCoordinateMode::kEye);
      ctx->ItemClick("**/scene_position/eye/###command");
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      ctx->ItemInputValue("**/lamp.altitude/###scalar_input", 30.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, 30.0f);
      ctx->ItemClick("**/lamp.aim_at_observer/###boolean");
      IM_CHECK_EQ(gui::g_state.lamp.beam_tilt, 0);
      IM_CHECK_EQ(gui::g_state.lamp.beam_azimuth, 0);
      IM_CHECK_EQ(gui::g_state.lamp.beam_half_angle, 20);
      // Keep this spatial-handle scenario away from the coincident downward-axis handles.
      ctx->ItemInputValue("**/lamp.beam_tilt/###scalar_input", 60.0f);
      ctx->ItemClick("**/scene_view/side/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      const auto drag_handle = [&](lumice::lamp_scene::Object object) {
        const auto snapshot = gui::views::LampSceneSnapshot(gui::g_state.lamp);
        const auto handles = lumice::lamp_scene::Handles(
            snapshot, tool.camera, { tool.canvas.max.x - tool.canvas.min.x, tool.canvas.max.y - tool.canvas.min.y });
        const auto found =
            std::find_if(handles.begin(), handles.end(), [&](const auto& h) { return h.object == object; });
        if (found == handles.end())
          return false;
        const auto original = gui::SerializeGuiStateJson(gui::g_state);
        const auto pos = ImVec2(tool.canvas.min.x + found->screen.x, tool.canvas.min.y + found->screen.y);
        ctx->MouseMoveToPos(pos);
        ctx->Yield(3);
        const auto prefix = "d2_handle_" + std::to_string(static_cast<int>(object));
        if (tool.hover != object || !CaptureLampFrame(ctx, (prefix + "_hover.png").c_str(), true))
          return false;
        ctx->MouseDown(ImGuiMouseButton_Left);
        ctx->Yield(2);
        const bool picked = tool.target == object;
        ctx->MouseMoveToPos({ pos.x + 20, pos.y - 15 });
        ctx->Yield(2);
        const char* key = object == lumice::lamp_scene::Object::kBeamAxis   ? "lamp.beam_tilt" :
                          object == lumice::lamp_scene::Object::kBeamWidth  ? "lamp.beam_half_angle" :
                          object == lumice::lamp_scene::Object::kEye        ? "lamp.eye_height" :
                          object == lumice::lamp_scene::Object::kLayerLower ? "lamp.z_min" :
                          object == lumice::lamp_scene::Object::kLayerUpper ? "lamp.z_max" :
                                                                              "lamp.range";
        const auto reading = lumice::FormatCompactNumber(gui::FindFieldSchema(key)->ReadFloat(gui::g_state));
        const auto* window = ImGui::FindWindowByName("Lamp Scene (3D)###lamp_scene");
        const ImRect status({ tool.canvas.min.x, tool.canvas.max.y }, window->InnerRect.Max);
        const auto text = lumice::test::DrawnAscii(*window->DrawList, status);
        if (text.find(reading) == std::string::npos || text.find("Esc:cancel") == std::string::npos ||
            !CaptureLampFrame(ctx, (prefix + "_drag.png").c_str(), true))
          return false;
        const bool changed = gui::SerializeGuiStateJson(gui::g_state) != original;
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->MouseUp(ImGuiMouseButton_Left);
        ctx->Yield(2);
        return picked && changed && gui::SerializeGuiStateJson(gui::g_state) == original;
      };
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kBeamAxis));
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kBeamWidth));
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kEye));
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kLayerLower));
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kLayerUpper));
      const auto parameters = ctx->ItemInfo("**/lamp.eye_height/###scalar_input").Window;
      IM_CHECK(parameters != nullptr);
      ctx->ScrollToBottom(parameters->ID);
      ctx->Yield(2);
      ctx->ItemInputValue("**/lamp.range/###scalar_input", 40.0f);
      ctx->ItemInputValue("**/lamp.extinction_per_km/###scalar_input", 0.25f);
      IM_CHECK_EQ(gui::g_state.lamp.extinction_per_km, 0.25f);
      IM_CHECK(archive("lamp_scene_atmosphere.png"));
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      IM_CHECK(drag_handle(lumice::lamp_scene::Object::kRange));
      ctx->ScrollToTop(parameters->ID);
      ctx->Yield(2);
      // Change the shared choice, then save an unrelated preference without resetting it.
      ctx->ItemClick("**/scene_position/ground/###command");
      ctx->ItemClick("**/main_position/eye/###command");
      const auto overrides_active = [] {
        return gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye &&
               gui::LampSceneCoordinates() == gui::LampCoordinateMode::kEye;
      };
      IM_CHECK(overrides_active());
      gui::OpenDefaultsPanel(gui::g_state, gui::DefaultsPanelSection::kSettings);
      ctx->Yield(3);
      ctx->ItemClick("**/defaults_app_use_gpu/###command");
      ctx->ItemClick("**/defaults_save/###command");
      ctx->ItemClick("**/defaults_close/###command");
      ctx->Yield(2);
      IM_CHECK(overrides_active());
      // Close/reopen retains edits and camera, but never retains a press.
      const auto saved_camera = tool.camera;
      const auto saved_lamp = gui::g_state.lamp;
      tool.open = false;
      ctx->Yield(2);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(2);
      IM_CHECK(overrides_active());
      IM_CHECK_EQ(tool.camera.vertical_span, saved_camera.vertical_span);
      IM_CHECK_EQ(gui::g_state.lamp, saved_lamp);
      ImGui::SetWindowSize("Lamp Scene (3D)###lamp_scene", { 760, 440 });
      ctx->Yield(3);
      IM_CHECK(archive("lamp_scene_compact.png"));
      ctx->ItemClick("**/light_source/sun/###command");
      ctx->Yield(2);
      IM_CHECK(!tool.open);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(2);
      IM_CHECK(overrides_active());
      gui::g_state.last_committed_state = gui::GuiState::ConfigSnapshot::From(gui::g_state);
      const float baseline_altitude = gui::g_state.lamp.altitude;
      ctx->ItemInputValue("**/lamp.altitude/###scalar_input", 40.0f);
      ctx->Yield(2);
      gui::DoRevert();
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, baseline_altitude);
      IM_CHECK(overrides_active());
      IM_CHECK(!tool.open);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->Yield(2);
      // Replacement while held drops rollback rather than restoring the old scene into New.
      ctx->ItemClick("**/scene_view/side/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      const auto ground = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
      p = screen({ ground.distance, 0, ground.height });
      ctx->MouseMoveToPos(p);
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(tool.drag.Active());
      const auto replacement = gui::MakeNewDocumentState();
      gui::DoNew();
      ctx->Yield(2);
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(!tool.open);
      IM_CHECK(!tool.drag.Active());
      IM_CHECK(!tool.original);
      // Settings may have saved Lamp as the new-document source; judge the actual replacement,
      // not the factory Sun default, and ensure no captured edit is restored into it.
      IM_CHECK_EQ(gui::g_state.use_lamp, replacement.use_lamp);
      IM_CHECK_EQ(gui::g_state.lamp, replacement.lamp);
      IM_CHECK(overrides_active());
      gui::LoadLampMainCoordinatesAtStartup(dir);
      gui::LoadLampSceneCoordinatesAtStartup(dir);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kEye);
    };
  }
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
      const auto drag_main = [&](const char* key) {
        const std::string path = std::string("**/") + key + "/###scalar_slider";
        const auto item = ctx->ItemInfo(path.c_str());
        const float before = gui::FindFieldSchema(key)->ReadFloat(gui::g_state);
        const ImVec2 p(item.RectFull.Min.x + item.RectFull.GetWidth() * 0.35f, item.RectFull.GetCenter().y);
        ctx->MouseMoveToPos(p);
        ctx->MouseDown(ImGuiMouseButton_Left);
        ctx->MouseMoveToPos({ p.x + item.RectFull.GetWidth() * 0.2f, p.y });
        ctx->MouseUp(ImGuiMouseButton_Left);
        ctx->Yield(2);
        return gui::FindFieldSchema(key)->ReadFloat(gui::g_state) != before;
      };
      IM_CHECK(drag_main("lamp.ground_distance"));
      IM_CHECK(drag_main("lamp.height"));
      IM_CHECK(drag_main("lamp.radius"));
      ctx->ItemInputValue("**/lamp.radius/###scalar_input", 0.15f);
      ctx->ItemInputValue("**/lamp.ground_distance/###scalar_input", 20.0f);
      ctx->ItemInputValue("**/lamp.height/###scalar_input", 6.0f);
      ctx->Yield(2);
      IM_CHECK(std::abs(gui::g_state.lamp.distance - 20.478281f) < 3e-6f);
      IM_CHECK(std::abs(gui::g_state.lamp.altitude - 12.407419f) < 3e-6f);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 2.0f);
      ctx->Yield(2);
      const auto moved_eye = gui::ReadLampGroundCoordinates(gui::g_state.lamp);
      IM_CHECK(std::abs(moved_eye.distance - 20) < 3e-6);
      IM_CHECK(std::abs(moved_eye.height - 6) < 3e-6);
      IM_CHECK(std::abs(moved_eye.lower_height) < 1e-6);
      IM_CHECK(std::abs(moved_eye.upper_height - 30) < 3e-6);
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 1.6f);
      gui::views::LampSceneSession().open = false;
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
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(gui::ReadLampMainCoordinatesFromDoc(gui::ReadActiveOverlayDoc()) == gui::LampCoordinateMode::kEye);
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(archive("lamp_coordinate_settings.png"));
      ctx->ItemClick("**/defaults_close/###command");
      ctx->Yield(3);
      ctx->ItemClick("**/main_position/eye/###command");
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), physical_before);
      IM_CHECK_EQ(gui::g_state.committed_epoch, first_epoch);
      IM_CHECK_EQ(gui::g_state.dirty, dirty_before);
      IM_CHECK(CaptureLampFrame(ctx, "lamp_eye_coordinates.png"));
      const auto readout = [&](const char* path) {
        const auto item = ctx->ItemInfo(path);
        return lumice::test::DrawnAscii(*item.Window->DrawList, item.RectFull);
      };
      IM_CHECK_EQ(readout("**/lamp.distance/###scalar_input"), "20.48");
      IM_CHECK_EQ(readout("**/lamp.altitude/###scalar_input"), "12.41");
      IM_CHECK(drag_main("lamp.distance"));
      IM_CHECK(drag_main("lamp.altitude"));
      IM_CHECK(drag_main("lamp.radius"));
      ctx->ItemInputValue("**/lamp.radius/###scalar_input", 0.15f);
      ctx->ItemInputValue("**/lamp.distance/###scalar_input", 2000.0f);
      ctx->Yield(4);
      IM_CHECK_EQ(gui::g_state.lamp.distance, 2000.0f);
      ctx->ItemClick("**/main_position/ground/###command");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.lamp.distance, 2000.0f);
      ctx->ItemClick("**/main_position/eye/###command");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.lamp.distance, 2000.0f);
      IM_CHECK(archive("lamp_beyond_slider.png"));
      ctx->ItemInputValue("**/lamp.distance/###scalar_input", 20.478281f);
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
      ctx->ItemClick("**/main_position/ground/###command");
      gui::DoOpen(path);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.use_lamp);
      IM_CHECK_EQ(gui::g_state.lamp.altitude, 25.0f);
      IM_CHECK_EQ(gui::g_state.lamp.radius, 0.15f);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      ctx->ItemClick("**/main_position/eye/###command");
      // Enable the harness's existing production-main-loop mirror, not a test-only commit path.
      struct RestoreCommitMode {
        bool previous = g_enable_main_loop_commit;
        ~RestoreCommitMode() { g_enable_main_loop_commit = previous; }
      } commit_mode;
      g_enable_main_loop_commit = true;
      // Exercise the running recommit adapter with a valid point lamp and unbounded medium.
      ctx->ItemInputValue("**/lamp.radius/###scalar_input", 0.0f);
      ctx->ItemClick("**/Lamp Scene (3D)...");
      if (gui::g_state.lamp.has_z_min)
        ctx->ItemClick("**/lamp.has_z_min/###boolean");
      if (gui::g_state.lamp.has_z_max)
        ctx->ItemClick("**/lamp.has_z_max/###boolean");
      gui::g_state.sim.infinite = true;
      ctx->ItemClick(kRunBtn);
      IM_CHECK(
          DriveUntil(ctx, [] { return gui::g_state.sim_state == SimState::kSimulating && !gui::g_state.dirty; }, 20));
      const auto running_epoch = gui::g_state.committed_epoch;
      const auto running_physical = gui::SerializeGuiStateJson(gui::g_state);
      const auto lamp = gui::g_state.lamp;
      const auto overlay = gui::ReadActiveOverlayDoc();
      LUMICE_RayCount initial = 0;
      IM_CHECK_EQ(LUMICE_GetSimRayCount(gui::g_server, &initial), LUMICE_OK);
      ctx->ItemClick("**/scene_position/eye/###command");
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      ctx->ItemClick("**/main_position/ground/###command");
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(CaptureLampFrame(ctx, "position_shared.png"));
      ctx->ItemClick("**/scene_position/ground/###command");
      ctx->ItemClick("**/main_position/eye/###command");
      IM_CHECK(gui::LampSceneCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kEye);
      IM_CHECK_EQ(gui::g_state.lamp, lamp);
      IM_CHECK(!gui::g_state.dirty);
      IM_CHECK(gui::ReadActiveOverlayDoc() == overlay);
      IM_CHECK(DriveUntil(
          ctx,
          [&] {
            LUMICE_RayCount current = 0;
            return LUMICE_GetSimRayCount(gui::g_server, &current) == LUMICE_OK && current > initial;
          },
          10));
      IM_CHECK(gui::g_state.sim_state == SimState::kSimulating);
      ctx->ItemClick("**/scene_view/top/###command");
      ctx->ItemClick("**/scene_view/fit/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::SerializeGuiStateJson(gui::g_state), running_physical);
      IM_CHECK_EQ(gui::g_state.committed_epoch, running_epoch);
      ctx->ItemInputValue("**/lamp.eye_height/###scalar_input", 2.0f);
      IM_CHECK(DriveUntil(ctx, [&] { return gui::g_state.committed_epoch > running_epoch; }, 20));
      IM_CHECK_EQ(gui::g_state.last_committed_state->lamp.eye_height, 2.0f);
      // Raising the eye in the tool by 0.4 m shortens the main panel's 20.478281 m slant at 25 degrees.
      IM_CHECK_EQ(readout("**/lamp.distance/###scalar_input"), "20.31");
      IM_CHECK_EQ(gui::g_state.last_committed_state->lamp.radius, 0.0f);
      IM_CHECK(!gui::g_state.last_committed_state->lamp.has_z_min);
      IM_CHECK(!gui::g_state.last_committed_state->lamp.has_z_max);
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.snapshot_intensity > 0; }, 20));
      IM_CHECK(archive("lamp_running_point_unbounded.png"));
      gui::views::LampSceneSession().open = false;
      ctx->ItemClick(kStopBtn);
      gui::JoinPendingStop();
      IM_CHECK(DriveUntil(ctx, [] { return gui::g_state.run_intent == RunIntent::kStopped; }, 20));
      gui::g_state.sim.infinite = false;
      g_enable_main_loop_commit = commit_mode.previous;
      ctx->ItemInputValue("**/lamp.radius/###scalar_input", 0.15f);
      ctx->ItemInputValue("**/lamp.altitude/###scalar_input", 25.0f);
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
