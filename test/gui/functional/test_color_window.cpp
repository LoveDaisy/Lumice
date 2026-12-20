// Thin integration tier: real gestures/drafts, DPI/card binding, signal-cache clock and real backend publication.
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/color_window.hpp"
#include "gui/edit_modals.hpp"
#include "gui/gui_state.hpp"
#include "gui/gui_state_reconcile.hpp"
#include "gui/panels.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "presenter/entry_editor_presenter.hpp"
#include "support/gui_readiness.hpp"
#include "support/scoped_result_frame.hpp"
#include "test_gui_shared.hpp"
#include "test_screenshot.hpp"

namespace {
const char* const kColorsWindowRef = "//" ICON_FA_PALETTE " Colors";

// Single-class raypath_color config for the real-server cases below. Recreated here rather than
// shared: the equivalent fixtures in the sibling suites live in TU-private anonymous namespaces
// and are not linkable across the gui_test target.
const char* kSingleClassConfig = R"({
  "crystal": [{
    "id": 1, "type": "prism",
    "shape": {"height": 1.5},
    "axis": {"zenith": {"type": "gauss", "mean": 90.0, "std": 10.0},
             "azimuth": {"type": "uniform", "mean": 0.0, "std": 180.0},
             "roll": {"type": "uniform", "mean": 0.0, "std": 180.0}}
  }],
  "filter": [],
  "scene": {
    "light_source": {"type": "sun", "altitude": 20.0, "azimuth": 0.0,
                     "diameter": 0.5, "spectrum": "D65"},
    "ray_num": 200000,
    "max_hits": 8,
    "scattering": [{"prob": 0.0, "entries": [{"crystal": 1, "proportion": 1.0}]}]
  },
  "render": [{
    "id": 1,
    "lens": {"type": "dual_fisheye_equal_area", "fov": 180.0},
    "resolution": [128, 64],
    "view": {"elevation": 0, "azimuth": 0, "roll": 0},
    "visible": "full", "background": [0, 0, 0],
    "intensity_factor": 1.0
  }],
  "raypath_color": {
    "mode": "dominant",
    "classes": [
      {"color": [1.0, 0.0, 0.0], "match": [{"layer": 0, "crystal": 1}]}
    ]
  }
})";

LUMICE_ErrorCode CommitJsonConfig(LUMICE_Server* server, const char* json) {
  LUMICE_Scene* scene = nullptr;
  if (auto err = LUMICE_SceneFromJson(json, &scene); err != LUMICE_OK) {
    return err;
  }
  const auto err = LUMICE_CommitScene(server, scene, /*out_reused=*/nullptr);
  LUMICE_SceneDestroy(scene);
  return err;
}

bool RunToIdleWithData(LUMICE_Server* server, const char* json) {
  if (CommitJsonConfig(server, json) != LUMICE_OK) {
    return false;
  }
  for (int waited = 0; waited < 5000; waited += 10) {
    LUMICE_ServerState st = LUMICE_SERVER_RUNNING;
    LUMICE_QueryServerState(server, &st);
    if (st == LUMICE_SERVER_IDLE) {
      LUMICE_RawXyzResult xyz[1]{};
      lumice::test::ScopedResultFrame frame_xyz(server);
      LUMICE_FrameGetRawXyz(frame_xyz.get(), xyz, 1);
      if (xyz[0].has_valid_data) {
        return true;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

// Open the Colors window with its geometry pinned, then point ctx at it.
//
// The pinning is not cosmetic. ImGui keys a window's position and size by title, so they survive
// across cases in one process — and another suite deliberately moves this very window off to the
// left so it occludes a crystal card, and never puts it back. Whichever case opens it next
// inherits that position and can find its leftmost row controls (the z_order arrows) clipped out
// of view. Pinning makes every lookup below independent of what ran first.
void OpenColorsWindow(ImGuiTestContext* ctx) {
  gui::g_state.color_window_open = true;
  ctx->Yield(2);
  ctx->WindowMove(kColorsWindowRef, ImVec2(50, 50));
  ctx->WindowResize(kColorsWindowRef, ImVec2(760, 520));
  ctx->Yield(2);
  ctx->SetRef(kColorsWindowRef);
}

// Capture the actual panel text, not just the assignment that the view could have used.
void BeginPanelCapture(ImGuiTestContext*) {
  if (!g_frame_observer.before_swap)
    return;
  ImGui::SetNextWindowPos({ -10000, -10000 });
  ImGui::Begin("##AssignmentCapture", nullptr,
               ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::LogToBuffer();
  ImGui::GetCurrentContext()->LogWindow = nullptr;
  ImGui::End();
}

std::string ReadPanel(ImGuiTestContext* ctx) {
  std::string text;
  g_frame_observer.before_swap = [&] {
    auto& context = *ImGui::GetCurrentContext();
    if (context.LogEnabled) {
      text = context.LogBuffer.c_str();
      ImGui::LogFinish();
    }
  };
  ctx->Yield(2);
  g_frame_observer = {};
  return text;
}

void ArchiveColors(ImGuiTestContext* ctx, const char* filename) {
  ctx->MouseMoveToPos(ImVec2(-100, -100));
  ctx->Yield(2);
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
    ctx->Yield();
  }
  IM_CHECK(g_fullframe_capture.done.load());
  const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                            g_fullframe_capture.height);
  const auto path = GuiTestTempPath(filename).string();
  IM_CHECK(lumice::test::SavePng(path.c_str(), rgb.data(), g_fullframe_capture.width, g_fullframe_capture.height, 3));
  ctx->LogInfo("archived: %s", path.c_str());
}

struct RestoreScale {
  ImGuiTestContext* ctx;
  float previous = gui::g_ui_scale_multiplier;
  ~RestoreScale() {
    gui::SetUiScaleMultiplierImmediate(previous);
    ctx->Yield(4);
  }
};

void EditCustomRed(ImGuiTestContext* ctx, const char* red) {
  const auto field = ctx->ItemInfo("**/Custom…");
  IM_CHECK(field.RectClipped.Contains(field.RectFull));
  const auto depth = ImGui::GetCurrentContext()->OpenPopupStack.Size;
  ctx->ItemClick(field.ID);
  ctx->Yield(3);
  const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
  IM_CHECK_EQ(popups.Size, depth + 1);
  ctx->SetRef(popups.back().Window);
  ctx->ItemInput("##picker/##rgb/##X");
  ctx->KeyCharsReplace(red);
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(2);
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->Yield(3);
  IM_CHECK_EQ(popups.Size, depth);
  ctx->SetRef(depth ? "//$FOCUSED" : kColorsWindowRef);
}

void CloseColorsWindow(ImGuiTestContext* ctx) {
  ctx->SetRef("");
  gui::g_state.color_window_open = false;
  ctx->Yield(2);
}
bool TypePredicateAndCheckAfterBlur(ImGuiTestContext* ctx, const char* typed, const char* committed) {
  ctx->LogInfo("Typing ref '%s', expecting '%s' after blur", typed, committed);
  ctx->ItemClick("**/##pred");
  ctx->KeyPress(ImGuiMod_Shortcut | ImGuiKey_A);
  ctx->KeyPress(ImGuiKey_Backspace);
  for (const char* p = typed; *p != '\0'; ++p) {
    const char key[] = { *p, '\0' };
    ctx->KeyChars(key);
    ctx->Yield();
  }
  const ImGuiID id = ctx->ItemInfo("**/##pred").ID;
  IM_CHECK_RETV(id != 0 && ImGui::GetActiveID() == id, false);
  const ImGuiInputTextState* active = ImGui::GetInputTextState(id);
  IM_CHECK_RETV(active != nullptr, false);
  IM_CHECK_RETV(std::string(active->TextA.Data, static_cast<size_t>(active->TextLen)) == typed, false);
  IM_CHECK_RETV(gui::g_state.raypath_color[0].match[0].predicate_text == committed, false);

  ctx->KeyPress(ImGuiKey_Tab);
  ctx->Yield(4);
  IM_CHECK_RETV(ImGui::GetActiveID() != id, false);
  IM_CHECK_RETV(gui::g_state.raypath_color[0].match[0].predicate_text == committed, false);
  ctx->ItemClick("**/##pred");
  ctx->Yield(2);
  IM_CHECK_RETV(ImGui::GetActiveID() == id, false);
  const ImGuiInputTextState* reactivated = ImGui::GetInputTextState(id);
  IM_CHECK_RETV(reactivated != nullptr, false);
  IM_CHECK_RETV(std::string(reactivated->TextA.Data, static_cast<size_t>(reactivated->TextLen)) == committed, false);
  return true;
}
void SeedCommittedBaseline(ImGuiTestContext* ctx) {
  gui::g_state.last_committed_state = gui::GuiState::ConfigSnapshot::From(gui::g_state);
  gui::g_state.run_intent = gui::RunIntent::kLoaded;
  gui::g_state.sim_state = gui::GuiState::SimState::kDone;
  gui::g_state.committed_epoch = 5;
  gui::g_state.display_epoch_floor = 0;
  gui::g_state.dirty = false;
  ctx->Yield(4);
}

gui::ColorClassRefConfig MakeRef(int layer_idx, int crystal_pool_id, bool match_all) {
  gui::ColorClassRefConfig ref;
  ref.layer_idx = layer_idx;
  ref.crystal_pool_id = crystal_pool_id;
  ref.match_all = match_all;
  return ref;
}

// A class with one ref against the default document's only placement.
gui::ColorClassConfig MakeMatchAllClass(float r, float g, float b, int z_order) {
  gui::ColorClassConfig cls;
  cls.color[0] = r;
  cls.color[1] = g;
  cls.color[2] = b;
  cls.visible = true;
  cls.solo = false;
  cls.z_order = z_order;
  cls.match.push_back(MakeRef(0, gui::g_state.layers[0].entries[0].crystal_id, /*match_all=*/true));
  return cls;
}
bool RunToDone(ImGuiTestContext* ctx, int timeout_sec = 20) {
  gui::DoRun(/*user_initiated=*/true);
  IM_CHECK_RETV(gui::g_state.run_intent == gui::RunIntent::kRunning, false);
  const auto start = std::chrono::steady_clock::now();
  while (gui::g_state.sim_state != gui::GuiState::SimState::kDone ||
         gui::g_state.run_intent != gui::RunIntent::kRunCompleted) {
    ctx->Yield();
    if (std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count() >
        timeout_sec) {
      return false;
    }
  }
  return true;
}

// Sum two channels over the server's current composite. Stops the poller first so its background
// DoSnapshot() cannot race this synchronous read — the same serialization every direct composite
// read in this repo needs.
void ReadCompositeChannelSums(int channel_a, int channel_b, unsigned long long& sum_a, unsigned long long& sum_b) {
  gui::g_server_poller.Stop();
  LUMICE_RenderResult comp[LUMICE_MAX_RENDER_RESULTS + 1]{};
  lumice::test::ScopedResultFrame frame_comp(gui::g_server);
  IM_CHECK_SILENT(LUMICE_FrameGetComposite(frame_comp.get(), comp, LUMICE_MAX_RENDER_RESULTS) == LUMICE_OK);
  IM_CHECK_SILENT(comp[0].img_buffer != nullptr);
  const size_t nbytes = static_cast<size_t>(comp[0].img_width) * static_cast<size_t>(comp[0].img_height) * 3;
  sum_a = 0;
  sum_b = 0;
  for (size_t i = 0; i + 2 < nbytes; i += 3) {
    sum_a += comp[0].img_buffer[i + static_cast<size_t>(channel_a)];
    sum_b += comp[0].img_buffer[i + static_cast<size_t>(channel_b)];
  }
}

// Fresh CPU server + default document, for the two cases that need a real sim to observe a
// display-time push landing on the server.
void BeginRealServerScene(float ray_num_millions) {
  gui::g_server_poller.Stop();
  gui::g_server = LUMICE_CreateServer();
  IM_CHECK_SILENT(gui::g_server != nullptr);
  // Deliberately CPU-only: the device-fused GPU path does not populate the raypath-color lanes,
  // so forcing GPU here would make every composite read below vacuous rather than wrong.
  gui::ResetServerConstructionTrackers();
  gui::g_state = gui::InitDefaultState();
  gui::g_state.sim.infinite = false;
  gui::g_state.sim.ray_num_millions = ray_num_millions;
  gui::g_state.sim.max_hits = 8;
}

void EndRealServerScene() {
  gui::g_server_poller.Stop();
  if (gui::g_server != nullptr) {
    LUMICE_StopServer(gui::g_server);
    LUMICE_DestroyServer(gui::g_server);
    gui::g_server = nullptr;
  }
  gui::ResetServerConstructionTrackers();
  gui::g_state.run_intent = gui::RunIntent::kNone;
  gui::g_state.committed_epoch = 0;
  gui::g_state.display_epoch_floor = 0;
}

// Both documents share a real CPU server. Equal lane counts are deliberate: the server
// would accept the second document's legacy display settings for the first one's lanes.
void SwitchFromLiveColors(ImGuiTestContext* ctx, bool baked) {
  ResetTestState();
  const ScopedPopups guard(ctx);
  BeginRealServerScene(0.2f);
  struct Cleanup {
    ~Cleanup() {
      g_frame_observer = {};
      EndRealServerScene();
    }
  } cleanup;
  auto& state = gui::g_state;
  state.renderer.sim_resolution_index = 0;
  state.EnsureEntityIds();
  const auto first = state.layers[0].entries[0].id;
  gui::EntryEditorPresenter editor(state, state);
  IM_CHECK(editor.DuplicateEntry(first).has_value());
  gui::ColorClassPresenter painter(state);
  gui::ColorClassConfig base, rule;
  base.population = static_cast<uint32_t>(first.value);
  painter.Assign(base, { 1, 0, 0 });
  rule.match.push_back(gui::NewPopulationCondition(base.population));
  painter.Assign(rule, { 1, 1, 0 });
  const auto path = GuiTestTempPath(baked ? "exclusive-baked.lmc" : "legacy-blank.lmc");
  auto next = state;
  next.sun.altitude = 51;
  if (baked) {
    const std::vector<unsigned char> pixels(12 * 6 * 3, 127);
    gui::g_preview.UpdateCpuTextureData(pixels.data(), 12, 6);
  } else {
    next.exclusive_colors = false;
    next.raypath_color = { MakeMatchAllClass(0, 1, 0, 0), MakeMatchAllClass(0, 0, 1, 1) };
  }
  IM_CHECK(gui::SaveLmcFile(path, next, gui::g_preview, baked));
  IM_CHECK(RunToDone(ctx));
  IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return state.last_uploaded_as_composite; }));
  const auto previous = state.committed_epoch;
  bool opened = false;
  g_frame_observer.before_swap = [&] {
    if (!opened) {
      gui::DoOpen(path);  // Baked upload needs the render thread's GL context.
      opened = true;
    }
  };
  ctx->Yield(3);
  g_frame_observer = {};
  IM_CHECK(opened && state.sun.altitude == 51 && !state.committed_epoch);
  IM_CHECK_EQ(state.exclusive_colors, baked);
  IM_CHECK_EQ(state.raypath_color.size(), size_t(2));
  IM_CHECK_EQ(state.last_committed_state.has_value(), baked);
  IM_CHECK(!gui::ReconcileGuiEffects(state).need_display_push && !state.last_pushed_display_state);
  if (baked) {
    IM_CHECK(editor.DeleteEntry(first));
    IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
    IM_CHECK_EQ(state.raypath_color.front().match.front().layer_idx, -1);
    IM_CHECK_EQ(state.raypath_color.front().match.front().crystal_pool_id, -1);
    const auto before = gui::g_server_poller.LoadSnapshot();
    IM_CHECK(gui::DoRun(true));
    IM_CHECK(!state.committed_epoch && !gui::PeekGuiWarning().empty());
    // A restart would publish a reset synchronously, even before the worker's first tick.
    IM_CHECK(gui::g_server_poller.LoadSnapshot() == before);
  } else {
    std::vector<int> flags{ 7, 7 };
    gui::PollColorClassSignal(state, gui::g_server, flags);
    IM_CHECK(flags[0] == 7 && flags[1] == 7);
  }
  // Force the stale publication independently of the producer guards. Exercise both the
  // normal frame pump and the source a failed upload would retain for Retry/Save.
  gui::g_server_poller.Stop();
  gui::g_server_poller.ResetGenerationForTest();
  gui::g_server_poller.PollOnceForTest(gui::g_server);
  const auto late = gui::g_server_poller.LoadSnapshot();
  IM_CHECK(late && late->valid && late->payload && late->payload->payload_epoch == previous);
  state.RetainPending(*late);
  ctx->Yield(3);
  IM_CHECK(!state.retained.accepted && !state.retained.pending && !state.last_uploaded_texture_serial);
  IM_CHECK_EQ(gui::g_preview.HasTexture(), baked);
  if (baked)
    IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), 12);
}

}  // namespace

void RegisterColorWindowTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "custom_action_targets_and_apply");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      const auto first = state.layers[0].entries[0].id;
      const auto second = gui::EntryEditorPresenter(state, state).AddEntry(state.layers[0].id);
      OpenColorsWindow(ctx);
      ctx->WindowResize(kColorsWindowRef, { 720, 480 });
      ctx->Yield(3);
      ArchiveColors(ctx, "default-detail.png");
      const auto check_first_pick = [&] {
        const auto action = ctx->ItemInfo("**/Custom…");
        const auto apply = ctx->ItemInfo("**/Apply");
        IM_CHECK(action.RectClipped.Contains(action.RectFull));
        IM_CHECK(apply.RectClipped.Contains(apply.RectFull));
        IM_CHECK_GE(apply.RectFull.Min.x - action.RectFull.Max.x, ImGui::GetFrameHeight());
        IM_CHECK_LE(ctx->ItemInfo("**/##paint_7").RectFull.Max.y, action.RectFull.Min.y);
      };
      check_first_pick();
      const RestoreScale restore{ ctx };
      gui::SetUiScaleMultiplierImmediate(1.5f);
      ctx->Yield(5);
      ctx->WindowResize(kColorsWindowRef, { gui::UiPx(560), gui::UiPx(480) });
      ctx->Yield(3);
      check_first_pick();
      ArchiveColors(ctx, "first-detail-150.png");
      EditCustomRed(ctx, "51");
      IM_CHECK(state.raypath_color.empty());
      ctx->ItemClick("**/Apply");
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      IM_CHECK_EQ(state.raypath_color[0].population, first.value);
      IM_CHECK_EQ(state.raypath_color[0].color[0], .2f);
      ctx->ItemClick("**/##paint_0");
      IM_CHECK_EQ(state.raypath_color[0].color[0], 1.f);
      EditCustomRed(ctx, "102");
      IM_CHECK_EQ(state.raypath_color[0].color[0], .4f);
      const auto key = std::to_string(second.value);
      ctx->ItemClick(("**/natural/" + key + "/" + key + "/##halo_color").c_str());
      ctx->SetRef("//$FOCUSED");
      check_first_pick();
      EditCustomRed(ctx, "153");
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      ArchiveColors(ctx, "menu-draft.png");
      ctx->ItemClick("**/Apply");
      IM_CHECK_EQ(state.raypath_color.size(), size_t(2));
      IM_CHECK_EQ(state.raypath_color[1].population, second.value);
      IM_CHECK_EQ(state.raypath_color[1].color[0], .6f);
      ctx->SetRef(kColorsWindowRef);
      ctx->ItemClick("**/stack/1/##halo_color");
      ctx->SetRef("//$FOCUSED");
      EditCustomRed(ctx, "204");
      IM_CHECK_EQ(state.raypath_color[0].color[0], .8f);
      IM_CHECK_EQ(state.raypath_color[1].color[0], .6f);
      ctx->ItemClick("**/##paint_0");
      IM_CHECK_EQ(state.raypath_color[0].color[0], 1.f);
      IM_CHECK_EQ(state.raypath_color[1].color[0], .6f);
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "condition_symmetry_in_both_panes");
    t->GuiFunc = BeginPanelCapture;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      OpenColorsWindow(ctx);
      ctx->WindowResize(kColorsWindowRef, { 560, 480 });
      ctx->Yield(3);
      ArchiveColors(ctx, "first-detail.png");
      ctx->ItemClick("**/##halo_color");
      ArchiveColors(ctx, "first-menu.png");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/##paint_0");
      ctx->SetRef(kColorsWindowRef);
      ctx->ItemClick("**/" ICON_FA_PLUS " Add rule");
      ctx->ItemClick("**/0/P##condition");
      ctx->ItemClick("**/0/D##condition");
      ctx->ItemClick("**/0/B##condition");
      ctx->ItemClick(ICON_FA_PLUS " Custom rule");
      ctx->ItemClick("**/0/P##condition");
      ctx->ItemClick("**/0/D##condition");
      ctx->ItemClick(ICON_FA_PLUS " Custom rule");
      ctx->ItemClick("**/stack/1/###card");
      ArchiveColors(ctx, "same-path.png");
      const auto text = ReadPanel(ctx);
      // One occurrence in the stack, one beside the associated rule in the population detail.
      const auto in_both = [&](const char* path) { return text.find(path) != text.rfind(path); };
      IM_CHECK(in_both("3-5  L1"));
      IM_CHECK(in_both("3-5 [B]  L1"));
      IM_CHECK(in_both("3-5 [PBD]  L1"));
      ctx->ItemClick("**/Custom rule 4");
      ctx->ItemClick("**/" ICON_FA_PLUS " Condition");
      ctx->ItemClick("**/1/B##condition");
      ArchiveColors(ctx, "mixed-symmetry.png");
      const auto mixed = ReadPanel(ctx);
      IM_CHECK(mixed.find("3-5 [PBD]") != std::string::npos);
      IM_CHECK(mixed.find("OR 3-5 [PD]") != std::string::npos);
      ctx->ItemClick("**/1/whole/###command");
      const auto whole = ReadPanel(ctx);
      IM_CHECK(whole.find("OR Whole  L1") != std::string::npos);
      IM_CHECK(whole.find("[PD]") == std::string::npos);
      ctx->ItemClick("**/stack/1/###card");
      ArchiveColors(ctx, "associated-whole.png");
      const auto related = ReadPanel(ctx);
      IM_CHECK(related.find("OR Whole  L1") != related.rfind("OR Whole  L1"));
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "custom_rgb_keyboard_save_and_reopen");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      const auto id = state.layers[0].entries[0].id;
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(id.value);
      gui::ColorClassPresenter(state).Assign(base, { 0, 1, 0 });
      const auto path = GuiTestTempPath("color-keyboard.lmc");
      state.current_file_path = path;
      state.save_texture = false;
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      gui::DoOpen(path);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      OpenColorsWindow(ctx);
      const auto* detail = ctx->ItemInfo("**/Natural").Window;
      IM_CHECK(detail);
      const auto scope = ImHashStr("class_1", 0, detail->ID);
      const auto palette = ImHashStr(std::to_string(id.value).c_str(), 0, scope);
      ctx->ItemClick(ColorEditSwatchId(ImHashStr("##color", 0, ImHashStr("custom_rgb", 0, palette))));
      ctx->Yield(3);
      const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
      IM_CHECK(!popups.empty() && popups.back().Window);
      ctx->SetRef(popups.back().Window);
      ctx->ItemInput("##picker/##rgb/##X");
      ctx->KeyCharsReplace("300");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(3);
      ArchiveColors(ctx, "custom-rgb.png");
      IM_CHECK_EQ(state.raypath_color.front().color[0], 1.0f);
      IM_CHECK(state.HasUnsavedChanges());
      ctx->KeyPress(ImGuiKey_Escape);
      CloseColorsWindow(ctx);
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      IM_CHECK(!state.HasUnsavedChanges());
      gui::GuiState loaded;
      gui::LmcTexture texture;
      IM_CHECK(gui::LoadLmcFile(path, loaded, texture));
      IM_CHECK(loaded.raypath_color == state.raypath_color);
      state.current_file_path = path.parent_path();  // An existing directory, not an invalid rule.
      state.raypath_color.front().visible = false;
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kFailed);
      IM_CHECK(state.HasUnsavedChanges());
      IM_CHECK(gui::PeekGuiWarning().find("Could not write") != std::string::npos);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "analyze_retires_live_colors_until_render_runs_again");
    t->GuiFunc = BeginPanelCapture;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      BeginRealServerScene(0.2f);
      struct Cleanup {
        ~Cleanup() { EndRealServerScene(); }
      } cleanup;
      auto& state = gui::g_state;
      state.renderer.sim_resolution_index = 0;
      state.EnsureEntityIds();
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(state.layers[0].entries[0].id.value);
      gui::ColorClassPresenter(state).Assign(base, { 1, 0, 0 });
      IM_CHECK(RunToDone(ctx));
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return state.last_uploaded_as_composite; }));
      const auto render_epoch = state.committed_epoch;
      ctx->ItemClick("##TopBar/Analyze");
      state.analysis.list.SetRegion(lumice::presenter::AnalysisRegion::kWholeSky);
      state.analysis.list.SetBudget(0.1f, false);
      IM_CHECK(gui::DoAnalyze());
      IM_CHECK(state.server_session_is_analysis && !state.HasLiveCommit());
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        return state.server_session_is_analysis && state.analysis.list.Payload() && !state.analysis_run_in_progress;
      }));
      LUMICE_SimLifecycleResult live{};
      IM_CHECK_EQ(LUMICE_GetSimLifecycle(gui::g_server, &live), LUMICE_OK);
      IM_CHECK(live.session_kind == LUMICE_SESSION_ANALYSIS && live.epoch > render_epoch);
      const auto picture = state.retained.accepted;
      IM_CHECK(picture && picture->payload_epoch == render_epoch);
      ctx->ItemClick("##TopBar/Render");
      OpenColorsWindow(ctx);
      ctx->ItemClick("**/##paint_5");
      ctx->ItemClick("natural_visible/###command");
      IM_CHECK(!state.natural_visible && state.raypath_color.front().color[2] == 1.f);
      const auto text = ReadPanel(ctx);
      ArchiveColors(ctx, "after-analyze.png");
      IM_CHECK(text.find("Live display") == std::string::npos);
      IM_CHECK(text.find("Run again to apply") != std::string::npos);
      IM_CHECK(!state.last_pushed_display_state && !gui::ReconcileGuiEffects(state).need_display_push);
      IM_CHECK(state.retained.accepted == picture && !state.dirty);
      // The two buffers of the retained picture are still displayable without recomposition.
      ctx->ItemClick("enable/###command");
      ctx->Yield(3);
      IM_CHECK(!state.last_uploaded_as_composite && state.retained.accepted == picture);
      ctx->ItemClick("enable/###command");
      ctx->Yield(3);
      IM_CHECK(state.last_uploaded_as_composite && state.retained.accepted == picture);
      IM_CHECK(RunToDone(ctx));
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        return state.retained.accepted && state.retained.accepted->payload_epoch == state.committed_epoch &&
               state.last_uploaded_as_composite;
      }));
      IM_CHECK(state.committed_epoch > live.epoch && !state.server_session_is_analysis);
      const auto& frame = *state.retained.accepted;
      bool blue = false;
      for (int i = 0; i < frame.width * frame.height; ++i)
        blue |= frame.rgb_buffer[3 * i + 2] > frame.rgb_buffer[3 * i];
      IM_CHECK(blue && state.last_pushed_display_state && !state.last_pushed_display_state->natural_visible);
      IM_CHECK(ReadPanel(ctx).find("Live display") != std::string::npos);
      ArchiveColors(ctx, "after-render.png");
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "switch_from_live_colors_to_blank_legacy");
    t->TestFunc = [](ImGuiTestContext* ctx) { SwitchFromLiveColors(ctx, false); };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "switch_from_live_colors_to_rejected_baked_run");
    t->TestFunc = [](ImGuiTestContext* ctx) { SwitchFromLiveColors(ctx, true); };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "copy_filter_and_retarget_at_high_dpi");
    t->GuiFunc = BeginPanelCapture;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      gui::FilterConfig f;
      f.SetRaypath({ "3-5" });
      f.sym_p = f.sym_d = false;
      gui::SetFilter(state, state.layers[0].entries[0], f);
      state.layers.emplace_back().entries.push_back({ 0 });
      state.EnsureEntityIds();
      OpenColorsWindow(ctx);
      IM_CHECK(IsDisabled(ctx->ItemInfo("mode/###selector")));
      ctx->ItemClick("**/##paint_0");
      ctx->Yield(2);
      IM_CHECK(!IsDisabled(ctx->ItemInfo("mode/###selector")));
      ctx->ItemClick("**/Copy filter");
      ctx->Yield(2);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(2));
      auto& copy = state.raypath_color[1];
      IM_CHECK_EQ(copy.match.size(), size_t(1));
      IM_CHECK(!copy.match[0].sym_p && copy.match[0].sym_b && !copy.match[0].sym_d);
      ctx->ItemClick("**/Edit Entry");
      ctx->Yield(4);
      ctx->SetRef("Edit Entry");
      ctx->ItemInput("**/##row_text_0");
      ctx->KeyCharsReplace("3-1");
      ctx->Yield(3);
      ctx->ItemClick("//Edit Entry/#CLOSE");
      ctx->Yield(3);
      IM_CHECK_STR_EQ(state.filters[0].RaypathText().c_str(), "3-1");
      IM_CHECK_STR_EQ(copy.match[0].predicate_text.c_str(), "3-5");
      ctx->SetRef(kColorsWindowRef);
      ctx->ItemClick("**/" ICON_FA_PLUS " Condition");
      ctx->Yield(3);
      IM_CHECK_EQ(copy.match.size(), size_t(2));
      const auto* detail = ctx->ItemInfo("**/1/Edit Entry").Window;
      IM_CHECK(detail);
      const auto popupChoice = [&](ImGuiID parent, const char* name, const char* key) {
        ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr(name, 0, parent)));
        ctx->Yield(2);
        ctx->ItemClick((std::string("//##Combo_00/") + key + "/###choice").c_str());
      };
      const auto scope = ImHashStr("class_2", 0, detail->ID);
      popupChoice(ImHashStr("1", 0, scope), "population", std::to_string(state.layers[1].entries[0].id.value).c_str());
      ctx->Yield(3);
      IM_CHECK_EQ(copy.match[1].population, state.layers[1].entries[0].id.value);
      ctx->ItemClick("**/1/P##condition");
      IM_CHECK(!copy.match[0].sym_p && copy.match[1].sym_p);
      popupChoice(scope, "combine", "all");
      ctx->Yield(3);
      IM_CHECK_EQ(copy.combine, gui::kDocumentCombineAll);
      const auto all = ReadPanel(ctx);
      IM_CHECK(all.find("3-5 [B]  L1") != std::string::npos);
      IM_CHECK(all.find("AND 3-5 [PB]  L2") != std::string::npos);
      const RestoreScale restore{ ctx };
      gui::SetUiScaleMultiplierImmediate(1.5f);
      ctx->Yield(5);
      ctx->WindowResize(kColorsWindowRef, { gui::UiPx(560), gui::UiPx(480) });
      ctx->Yield(4);
      ArchiveColors(ctx, "cross-layer-150.png");
      const auto* list = ctx->ItemInfo("**/stack/1/###card").Window;
      IM_CHECK(list);
      ctx->MouseMove("**/stack/1/###card");
      ctx->MouseWheel(ImVec2(-4, 0));
      ctx->Yield(3);
      IM_CHECK_EQ(list->ScrollMax.x, 0.0f);
      IM_CHECK_EQ(list->Scroll.x, 0.0f);
      ctx->ItemClick("**/stack/1/###card");
      ctx->Yield(3);
      ArchiveColors(ctx, "filter-updated-150.png");
      ctx->ItemClick("**/Custom rule 2");
      ctx->Yield(3);
      ctx->ItemClick("**/1/Edit Entry");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::GetEditModalTarget().layer_idx, 1);
      ctx->ItemClick("//Edit Entry/#CLOSE");
      // A broken target must not replace every other condition with a generic warning.
      state.layers.pop_back();
      const auto missing = ReadPanel(ctx);
      IM_CHECK(missing.find("3-5 [B]  L1") != std::string::npos);
      IM_CHECK(missing.find("AND 3-5 [PB]  Deleted population") != std::string::npos);
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "json_import_before_run_offers_no_revert");
    t->GuiFunc = BeginPanelCapture;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      std::string json;
      IM_CHECK(gui::BuildExportJsonOrWarn(gui::g_state, &json, nullptr));
      const auto path = GuiTestTempPath("before-run.json");
      IM_CHECK(gui::ExportConfigJson(path, json));
      gui::DoOpen(path);
      IM_CHECK(gui::g_state.dirty && !gui::g_state.last_committed_state);
      gui::g_state.color_window_open = true;
      const auto text = ReadPanel(ctx);
      IM_CHECK(text.find("Run to see assignments") != std::string::npos);
      IM_CHECK(text.find("Run or Revert") == std::string::npos);
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "manual_stop_keeps_refreshed_assignments");
    t->GuiFunc = BeginPanelCapture;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      BeginRealServerScene(1);
      struct Cleanup {
        ~Cleanup() {
          g_frame_observer = {};
          gui::JoinPendingStop();
          EndRealServerScene();
        }
      } cleanup;
      auto& state = gui::g_state;
      state.sim.infinite = true;
      state.renderer.sim_resolution_index = 0;
      state.EnsureEntityIds();
      gui::ColorClassPresenter painter(state);
      gui::ColorClassConfig rule;
      auto& ref = rule.match.emplace_back();
      ref.population = static_cast<uint32_t>(state.layers[0].entries[0].id.value);
      ref.match_all = false;
      ref.predicate_text = "3-5";
      ref.sym_p = ref.sym_b = ref.sym_d = true;
      painter.Assign(rule, { 1, 0, 0 });
      painter.Assign(rule, { 1, 1, 0 });
      IM_CHECK(gui::DoRun(true));
      OpenColorsWindow(ctx);
      ctx->ItemClick("**/stack/2/###card");
      const auto epoch = state.committed_epoch;
      const auto has_tie = [&] {
        const auto& frame = state.retained.accepted;
        LUMICE_ColorAssignment data{};
        return frame && frame->payload_epoch == epoch &&
               LUMICE_FrameGetColorAssignment(frame->frame.get(), &data, 1) == LUMICE_OK && data.defeated[1] == 1;
      };
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, has_tie));
      gui::DoStop();
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return state.run_intent == gui::RunIntent::kStopped; }));
      const auto stopped = state.retained.accepted;
      ctx->ItemClick("natural_visible/###command");
      IM_CHECK(!state.natural_visible);
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        LUMICE_RawXyzResult raw{};
        const auto& frame = state.retained.accepted;
        return frame != stopped && has_tie() && LUMICE_FrameGetRawXyz(frame->frame.get(), &raw, 1) == LUMICE_OK &&
               !raw.has_valid_data;
      }));
      const auto refreshed = ReadPanel(ctx);
      IM_CHECK(refreshed.find("Received rays") != std::string::npos);
      IM_CHECK(refreshed.find("shared rays went to this rule") != std::string::npos);
      ArchiveColors(ctx, "stopped-refresh.png");
      // Hold back the first successful upload with the real failure latch. The retained
      // preview belongs to the old Run even if the replacement server reuses its epoch.
      const auto previous = state.retained.accepted;
      const auto expect_waiting = [&] {
        state.CompleteDisplay(false, false);
        const auto pending = ReadPanel(ctx);
        IM_CHECK(state.retained.accepted == previous);
        IM_CHECK(pending.find("Run to see assignments") != std::string::npos);
        IM_CHECK(pending.find("Received rays") == std::string::npos);
        IM_CHECK(pending.find("shared rays went to") == std::string::npos);
      };
      state.sun.altitude += 1;
      IM_CHECK(gui::DoRun(true));
      IM_CHECK_NE(state.committed_epoch, epoch);
      expect_waiting();
      IM_CHECK(!ctx->IsError());
      state.worker_count = 1;
      IM_CHECK(gui::DoRun(true));
      IM_CHECK_EQ(state.committed_epoch, epoch);
      expect_waiting();
      IM_CHECK(!ctx->IsError());
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "print_uses_spectrum_then_restores_colored_pixels");
    static gui::ScreenshotRender* request = nullptr;
    t->GuiFunc = [](ImGuiTestContext*) {
      if (request) {
        *request = gui::RenderScreenshot(gui::MakeScreenshotExportSelectionFromState(gui::g_state));
        request = nullptr;
      }
    };
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      BeginRealServerScene(0.2f);
      struct Cleanup {
        ~Cleanup() {
          request = nullptr;
          EndRealServerScene();
        }
      } cleanup;
      auto& state = gui::g_state;
      state.renderer.sim_resolution_index = 0;
      state.EnsureEntityIds();
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(state.layers[0].entries[0].id.value);
      gui::ColorClassPresenter(state).Assign(base, { 1, 0, 0 });
      OpenColorsWindow(ctx);
      IM_CHECK(RunToDone(ctx));
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return state.last_uploaded_as_composite; }));
      // Hold one terminal snapshot: only a change of display input may cause another upload.
      gui::g_server_poller.Stop();
      ctx->Yield(3);
      const auto epoch = state.committed_epoch;
      const auto serial = state.last_uploaded_texture_serial;
      const auto uploads = state.texture_upload_count;
      const auto capture = [&](gui::ScreenshotRender& shot) {
        request = &shot;
        ctx->Yield(2);
        return !request && !shot.rgba.empty();
      };
      gui::ScreenshotRender colored, print, restored;
      IM_CHECK(capture(colored));
      IM_CHECK(!IsDisabled(ctx->ItemInfo("enable/###command")));
      ArchiveColors(ctx, "print-before.png");
      state.renderer.tone = LUMICE_TONE_PRINT;
      ctx->Yield(3);
      IM_CHECK(capture(print));
      ArchiveColors(ctx, "print-ink.png");
      IM_CHECK_EQ(print.rgba.size(), colored.rgba.size());
      // Neutral ink on white paper must darken where the red population was visible.
      bool neutral = true, ink = false;
      for (size_t i = 0; i < print.rgba.size(); i += 4) {
        neutral &= print.rgba[i] == print.rgba[i + 1] && print.rgba[i] == print.rgba[i + 2];
        ink |= colored.rgba[i] > colored.rgba[i + 1] && print.rgba[i] < 255;
      }
      IM_CHECK(neutral && ink);
      IM_CHECK(state.show_composite_preview && !state.last_uploaded_as_composite);
      IM_CHECK(gui::g_preview.GetTextureMode() == gui::PreviewRenderer::TextureMode::kXyz);
      IM_CHECK(IsDisabled(ctx->ItemInfo("enable/###command")));
      IM_CHECK(IsDisabled(ctx->ItemInfo("//##TopBar/Full Spectrum##CompositePreviewToggle")));
      IM_CHECK_EQ(state.texture_upload_count, uploads + 1);
      state.renderer.tone = LUMICE_TONE_SCREEN;
      ctx->Yield(3);
      IM_CHECK(capture(restored));
      ArchiveColors(ctx, "print-restored.png");
      IM_CHECK(restored.rgba == colored.rgba);
      IM_CHECK(state.show_composite_preview && state.last_uploaded_as_composite);
      IM_CHECK(!IsDisabled(ctx->ItemInfo("enable/###command")));
      IM_CHECK(!IsDisabled(ctx->ItemInfo("//##TopBar/Colored##CompositePreviewToggle")));
      IM_CHECK_EQ(state.texture_upload_count, uploads + 2);
      IM_CHECK_EQ(state.last_uploaded_texture_serial, serial);
      IM_CHECK_EQ(state.committed_epoch, epoch);
      IM_CHECK(!state.dirty);
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "manual_ev_survives_server_replacement");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      BeginRealServerScene(0.2f);
      struct Cleanup {
        ~Cleanup() { EndRealServerScene(); }
      } cleanup;
      auto& state = gui::g_state;
      state.renderer.sim_resolution_index = 0;
      state.renderer.exposure_offset = -3.0f;
      state.EnsureEntityIds();
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(state.layers[0].entries[0].id.value);
      gui::ColorClassPresenter(state).Assign(base, { 1, 0, 0 });
      OpenColorsWindow(ctx);
      IM_CHECK(RunToDone(ctx));
      const auto first = state.retained.accepted;
      IM_CHECK_EQ(state.worker_count, 0);
      state.worker_count = 1;
      IM_CHECK(RunToDone(ctx));
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        return state.last_uploaded_as_composite && state.retained.accepted && state.retained.accepted != first;
      }));
      // Re-bake the same finished accumulation at both settings. Different runs do not share rays.
      gui::g_server_poller.Stop();
      const auto pixels = []() -> std::vector<unsigned char> {
        lumice::test::ScopedResultFrame frame(gui::g_server);
        LUMICE_RenderResult image{};
        if (LUMICE_FrameGetComposite(frame.get(), &image, 1) != LUMICE_OK || !image.img_buffer)
          return {};
        return { image.img_buffer, image.img_buffer + size_t(image.img_width) * image.img_height * 3 };
      };
      const auto actual = pixels();
      IM_CHECK(!actual.empty());
      IM_CHECK_EQ(LUMICE_SetCompositeExposure(gui::g_server, 0), LUMICE_OK);
      const auto neutral = pixels();
      IM_CHECK_EQ(LUMICE_SetCompositeExposure(gui::g_server, -3), LUMICE_OK);
      const auto manual = pixels();
      IM_CHECK_EQ(neutral.size(), actual.size());
      IM_CHECK(manual != neutral);
      IM_CHECK(actual == manual);
      CloseColorsWindow(ctx);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "exclusive_assignment_and_live_display");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      BeginRealServerScene(0.5f);
      struct Cleanup {
        ~Cleanup() { EndRealServerScene(); }
      } cleanup;
      auto& state = gui::g_state;
      state.renderer.sim_resolution_index = 0;
      state.EnsureEntityIds();
      const auto first = state.layers[0].entries[0].id;
      auto editor = gui::EntryEditorPresenter(state, state);
      IM_CHECK(editor.DuplicateEntry(first).has_value());
      state.RememberProject();
      gui::ColorClassPresenter painter(state);
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(first.value);
      painter.Assign(base, { 1, 0, 0 });
      gui::ColorClassConfig rule;
      auto& condition = rule.match.emplace_back();
      condition.population = base.population;
      condition.match_all = false;
      condition.predicate_text = "3-5";
      condition.sym_p = condition.sym_b = condition.sym_d = true;
      painter.Assign(rule, { 0, 1, 0 });
      painter.Assign(rule, { 1, 1, 0 });
      IM_CHECK(state.HasUnsavedChanges());
      IM_CHECK(RunToDone(ctx));
      IM_CHECK(!state.dirty);
      IM_CHECK(state.HasUnsavedChanges());
      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->ItemClick("Unsaved Changes/Cancel");
      state.current_file_path = GuiTestTempPath("live-colors.lmc");
      state.save_texture = false;
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      IM_CHECK(!state.HasUnsavedChanges());
      const auto saved = gui::SerializeGuiStateJson(state);
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        return state.last_uploaded_as_composite && state.retained.accepted &&
               state.retained.accepted->payload_epoch == state.committed_epoch;
      }));
      const auto epoch = state.committed_epoch;
      const auto accepted = state.retained.accepted;
      LUMICE_ColorAssignment assignment{};
      IM_CHECK_EQ(LUMICE_FrameGetColorAssignment(accepted->frame.get(), &assignment, 1), LUMICE_OK);
      IM_CHECK_EQ(assignment.class_count, 3);
      IM_CHECK_EQ(assignment.defeated[2], 2u);
      const auto n = static_cast<size_t>(accepted->width) * accepted->height;
      auto has_signal = [&](const float* plane) {
        return std::any_of(plane, plane + n, [](float value) { return value > 0; });
      };
      IM_CHECK(has_signal(assignment.natural_xyz[1]));
      IM_CHECK(has_signal(assignment.class_y[0]));
      IM_CHECK(!has_signal(assignment.class_y[1]));
      IM_CHECK(has_signal(assignment.class_y[2]));
      ArchiveColors(ctx, "partial.png");
      OpenColorsWindow(ctx);
      ctx->ItemClick("**/stack/3/###card");
      ctx->Yield(3);
      ArchiveColors(ctx, "conflict.png");
      const auto top = ctx->ItemInfo("**/stack/1/###card").RectFull;
      const auto bottom = ctx->ItemInfo("**/stack/3/###card").RectFull;
      ctx->MouseMoveToPos({ top.Min.x + gui::UiPx(8), top.GetCenter().y });
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ top.Min.x + gui::UiPx(8), bottom.Max.y - gui::UiPx(2) });
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK_EQ(state.raypath_color[0].z_order, 2);
      ctx->ItemClick("**/##paint_5");
      IM_CHECK_EQ(state.raypath_color[0].color[2], 1.f);
      ctx->ItemClick("natural_visible/###command");
      IM_CHECK(!state.natural_visible);
      ctx->ItemClick("**/stack/3/actions/eye/###command");
      IM_CHECK(!state.raypath_color[2].visible);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->ItemClick("**/stack/1/actions/eye/###command");
      ctx->KeyUp(ImGuiMod_Alt);
      IM_CHECK(state.raypath_color[0].solo);
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] {
        const auto& frame = state.retained.accepted;
        if (!frame || frame == accepted || !frame->rgb_buffer)
          return false;
        bool blue = false;
        for (size_t i = 0; i < n; ++i) {
          const auto* pixel = frame->rgb_buffer + i * 3;
          if (pixel[0] > pixel[2] || pixel[1] > pixel[2])
            return false;
          blue |= pixel[2] > pixel[0];
        }
        return blue;
      }));
      CloseColorsWindow(ctx);
      ArchiveColors(ctx, "solo-blue.png");
      OpenColorsWindow(ctx);
      ctx->ItemClick("enable/###command");
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return !state.last_uploaded_as_composite; }));
      CloseColorsWindow(ctx);
      ArchiveColors(ctx, "spectrum.png");
      IM_CHECK_EQ(state.committed_epoch, epoch);
      IM_CHECK(!state.dirty);
      IM_CHECK(state.HasUnsavedChanges());
      ctx->ItemClick("##TopBar/Full Spectrum##CompositePreviewToggle");
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return state.last_uploaded_as_composite; }));
      state.raypath_color_mode = gui::kDocumentColorDominant;
      ctx->Yield(3);
      IM_CHECK(state.last_pushed_display_state.has_value());
      IM_CHECK_EQ(state.last_pushed_display_state->raypath_color_mode, gui::kDocumentColorDominant);
      IM_CHECK(!state.dirty);
      painter.Assign(rule, { 1, 0, 1 });
      ctx->Yield(3);
      IM_CHECK(state.dirty);
      gui::DoRevert();
      ctx->Yield(3);
      IM_CHECK(state.last_pushed_display_state.has_value());
      IM_CHECK_EQ(state.last_pushed_display_state->raypath_color_mode, gui::kDocumentColorPainter);
      IM_CHECK_EQ(state.committed_epoch, epoch);
      IM_CHECK(gui::SerializeGuiStateJson(state) == saved);
      IM_CHECK(!state.HasUnsavedChanges());
      IM_CHECK(state.natural_visible);
      IM_CHECK_EQ(state.raypath_color[0].z_order, 0);
      IM_CHECK(!state.raypath_color[0].solo);

      // Revert restores the saved edits, not the allocator: a discarded ID must stay retired.
      const auto previous_next = state.next_entry_id;
      IM_CHECK(editor.DuplicateEntry(first).has_value());
      ctx->Yield(3);
      IM_CHECK(state.HasUnsavedChanges());
      ctx->ItemClick("##TopBar/Revert");
      ctx->Yield(3);
      IM_CHECK_GT(state.next_entry_id, previous_next);
      gui::SceneDocument normalized = state;
      normalized.next_entry_id = previous_next;
      IM_CHECK(gui::SerializeGuiStateJson(normalized) == saved);
      IM_CHECK(!state.HasUnsavedChanges());
      // Exercise the writer without moving the open document's saved baseline.
      const auto copy = GuiTestTempPath("restored-allocator.lmc");
      IM_CHECK(gui::SaveLmcFile(copy, state, gui::g_preview, false));
      gui::GuiState readback;
      gui::LmcTexture texture;
      IM_CHECK(gui::LoadLmcFile(copy, readback, texture));
      IM_CHECK_EQ(readback.next_entry_id, state.next_entry_id);
      auto& visible = state.raypath_color.front().visible;
      visible = !visible;
      IM_CHECK(state.HasUnsavedChanges());
      visible = !visible;
      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->Yield(3);
      IM_CHECK(!ImGui::IsPopupOpen("Unsaved Changes"));
      IM_CHECK(state.current_file_path.empty() && state.raypath_color.empty());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "color_window", "population_shortcuts_and_stack");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      const auto id = state.layers[0].entries[0].id;
      gui::OpenEditModal({ gui::EditTarget::kCrystal, 0, 0 }, state);
      ctx->Yield(4);
      ctx->SetRef("Edit Entry");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ArchiveColors(ctx, "entry-menu.png");
      EditCustomRed(ctx, "51");
      IM_CHECK(state.raypath_color.empty());
      IM_CHECK(gui::IsEditModalOpen());
      ctx->ItemClick("**/##paint_0");
      ctx->Yield(3);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      IM_CHECK_EQ(state.raypath_color[0].population, id.value);
      IM_CHECK(!state.color_window_open);
      IM_CHECK(!state.dirty && state.HasUnsavedChanges());
      ctx->ItemClick("//Edit Entry/#CLOSE");
      ctx->Yield(3);
      ArchiveColors(ctx, "card-red.png");
      IM_CHECK(IsDisabled(ctx->ItemInfo("//##TopBar/Full Spectrum##CompositePreviewToggle")));
      IM_CHECK(state.show_composite_preview);
      // Multiple bases are legal on disk. A shortcut must not uncover the older base.
      gui::ColorClassPresenter painter(state);
      painter.Assign(state.raypath_color.front(), { 1, 0, 0 });
      ctx->SetRef("##LeftPanel");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ArchiveColors(ctx, "card-menu.png");
      EditCustomRed(ctx, "102");
      IM_CHECK_EQ(state.raypath_color.back().color[0], .4f);
      IM_CHECK_EQ(state.raypath_color.front().color[0], 1.f);
      ctx->ItemClick("**/##paint_5");
      ctx->Yield(2);
      IM_CHECK(!gui::IsEditModalOpen());
      IM_CHECK_EQ(state.raypath_color.back().color[2], 1.f);
      ctx->SetRef("##LeftPanel");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("Restore natural color");
      ctx->Yield(2);
      IM_CHECK(state.raypath_color.empty());
      state.modal_layout_compact = false;
      gui::OpenEditModal({ gui::EditTarget::kCrystal, 0, 0 }, state);
      ctx->Yield(4);
      ctx->SetRef("Edit Entry");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/##paint_0");
      ctx->Yield(2);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      painter.Assign(state.raypath_color.front(), { 0, 1, 0 });
      ctx->SetRef("Edit Entry");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("Restore natural color");
      IM_CHECK(state.raypath_color.empty());
      ctx->SetRef("Edit Entry");
      ctx->ItemClick("**/##halo_color");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/##paint_0");
      ctx->ItemClick("//Edit Entry/#CLOSE");
      ctx->Yield(3);
      auto editor = gui::EntryEditorPresenter(state, state);
      const auto second = editor.AddEntry(state.layers[0].id);
      IM_CHECK(second.value != id.value);
      OpenColorsWindow(ctx);
      ctx->WindowResize(kColorsWindowRef, ImVec2(720, 480));
      ctx->Yield(3);
      ArchiveColors(ctx, "workspace.png");
      IM_CHECK(IsDisabled(ctx->ItemInfo("enable/###command")));
      IM_CHECK(state.show_composite_preview);
      ctx->ItemClick("**/" ICON_FA_PLUS " Add rule");
      ctx->ItemClick("**/##paint_2");
      ctx->Yield(2);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(2));
      IM_CHECK_EQ(state.raypath_color[1].match[0].population, id.value);
      IM_CHECK_GT(state.raypath_color[1].color[1], .8f);
      ctx->ItemClick("**/" ICON_FA_PLUS " Condition");
      ctx->Yield(3);
      ctx->WindowResize(kColorsWindowRef, ImVec2(560, 480));
      ctx->Yield(3);
      ArchiveColors(ctx, "conditions-narrow.png");
      ctx->ItemClick("**/Assign colors");
      ctx->Yield(3);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(3));
      IM_CHECK_EQ(state.raypath_color.back().population, second.value);
      IM_CHECK_EQ(state.raypath_color[0].color[0], 1.f);
      painter.Assign(state.raypath_color.back(), { 0, 1, 0 });
      CloseColorsWindow(ctx);
      state.current_file_path = GuiTestTempPath("duplicate-bases.lmc");
      state.save_texture = false;
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      const auto path = state.current_file_path;
      gui::DoOpen(path);
      IM_CHECK(!state.HasUnsavedChanges());
      IM_CHECK_EQ(state.raypath_color.size(), size_t(4));
      OpenColorsWindow(ctx);
      IM_CHECK(IsDisabled(ctx->ItemInfo("enable/###command")));
      IM_CHECK(IsDisabled(ctx->ItemInfo("//##TopBar/Full Spectrum##CompositePreviewToggle")));
      IM_CHECK(state.show_composite_preview);
      ctx->ItemClick("**/stack/4/###card");
      ctx->ItemClick("**/Natural");
      ctx->Yield(2);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(2));
      IM_CHECK_EQ(state.raypath_color[1].match.size(), size_t(2));
      IM_CHECK(!gui::PopulationPaint(state, second));
      IM_CHECK(gui::PopulationPaint(state, id).has_value());
      ctx->ItemClick("**/Edit Entry");
      ctx->Yield(4);
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 1);
      ctx->ItemClick("//Edit Entry/#CLOSE");
      CloseColorsWindow(ctx);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "shared_controls_route_edits_and_retain_invalid_drafts");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(1, 0, 0, 0));
      gui::g_state.raypath_color[0].match[0].match_all = false;
      gui::g_state.raypath_color[0].match[0].predicate_text = "3-5";
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(0, 0, 1, 1));
      gui::g_state.raypath_color[1].match[0].match_all = false;
      gui::g_state.raypath_color[1].match[0].predicate_text = "3-1";
      SeedCommittedBaseline(ctx);
      OpenColorsWindow(ctx);

      // Equal current text must not let another class adopt this field's undo transaction.
      IM_CHECK(TypePredicateAndCheckAfterBlur(ctx, "3-1", "3-1"));
      const ImGuiID a_predicate = ctx->ItemInfo("**/##pred").ID;
      ctx->ItemClick("classes/1/###card");
      ctx->Yield(2);
      ctx->ItemClick("**/##pred");
      ctx->Yield(2);
      const ImGuiID b_predicate = ctx->ItemInfo("**/##pred").ID;
      ctx->LogInfo("Class predicate identities: A=%08X B=%08X", a_predicate, b_predicate);
      ctx->KeyPress(ImGuiMod_Shortcut | ImGuiKey_Z);
      ctx->Yield(2);
      ctx->KeyPress(ImGuiMod_Shortcut | ImGuiKey_Z);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::g_state.raypath_color[0].match[0].predicate_text.c_str(), "3-1");
      IM_CHECK_STR_EQ(gui::g_state.raypath_color[1].match[0].predicate_text.c_str(), "3-1");
      IM_CHECK_NE(a_predicate, b_predicate);
      const auto* b_input = ImGui::GetInputTextState(b_predicate);
      IM_CHECK(b_input != nullptr);
      IM_CHECK_STR_EQ(b_input->TextA.Data, "3-1");

      // Ordinary editing and undo still work within B; the fix must not simply disable undo.
      ctx->KeyPress(ImGuiKey_End);
      ctx->KeyPress(ImGuiKey_Backspace);
      ctx->KeyChars("2");
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::g_state.raypath_color[1].match[0].predicate_text.c_str(), "3-2");
      ctx->KeyPress(ImGuiMod_Shortcut | ImGuiKey_Z);
      ctx->KeyPress(ImGuiMod_Shortcut | ImGuiKey_Z);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::g_state.raypath_color[1].match[0].predicate_text.c_str(), "3-1");
      ctx->ItemClick("classes/0/###card");
      ctx->Yield(2);
      IM_CHECK(TypePredicateAndCheckAfterBlur(ctx, "13-25", "13-25"));
      IM_CHECK(TypePredicateAndCheckAfterBlur(ctx, "13-25;", "13-25"));
      IM_CHECK(gui::g_state.sim_state == gui::GuiState::SimState::kModified);
      ctx->ItemClick("class_editor_0/0/whole/###command");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.raypath_color[0].match[0].match_all);
      IM_CHECK((ctx->ItemInfo("**/##pred").ItemFlags & ImGuiItemFlags_Disabled) != 0);
      IM_CHECK_STR_EQ(gui::g_state.raypath_color[0].match[0].predicate_text.c_str(), "13-25");
      ctx->ItemClick("class_editor_0/0/whole/###command");
      ctx->ItemClick("class_editor_0/add_ref/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].match.size(), size_t(2));
      IM_CHECK(gui::g_state.raypath_color[0].match[1].sym_p);
      CloseColorsWindow(ctx);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "cards_remain_operable_at_high_dpi");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const RestoreScale restore{ ctx };
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(1, 0, 0, 1));
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(0, 0, 1, 0));
      OpenColorsWindow(ctx);
      ArchiveColors(ctx, "colors_cards_100.png");
      gui::SetUiScaleMultiplierImmediate(1.5f);
      ctx->Yield(4);
      ctx->WindowResize(kColorsWindowRef, ImVec2(1100, 800));
      ctx->Yield(2);
      ArchiveColors(ctx, "colors_cards_150.png");
      ctx->ItemClick("classes/1/actions/down/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.raypath_color[1].z_order, 1);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].z_order, 0);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].color[0], 1);
      ctx->ItemClick("classes/0/actions/eye/###command");
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.raypath_color[0].visible);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->ItemClick("classes/0/actions/eye/###command");
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.raypath_color[0].solo);
      ctx->WindowResize(kColorsWindowRef, ImVec2(gui::UiPx(560), gui::UiPx(480)));
      ctx->Yield(2);
      ArchiveColors(ctx, "colors_cards_150_narrow.png");
      ctx->ItemClick("classes_toolbar/add_class/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.raypath_color.size(), size_t(3));

      CloseColorsWindow(ctx);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "swatch_drag_inserts_priority_without_swapping_lanes");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(1, 0, 0, 0));
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(0, 1, 0, 1));
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(0, 0, 1, 2));
      OpenColorsWindow(ctx);
      const auto first = ctx->ItemInfo("classes/0/###card").RectFull;
      const auto third = ctx->ItemInfo("classes/2/###card").RectFull;
      const ImVec2 swatch(first.Min.x + gui::UiPx(14), first.GetCenter().y);
      ctx->MouseMoveToPos(swatch);
      ctx->MouseClick(0);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ swatch.x, third.Max.y - gui::UiPx(2) });
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.raypath_color[1].z_order, 0);
      IM_CHECK_EQ(gui::g_state.raypath_color[2].z_order, 1);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].z_order, 2);
      const auto moved = ctx->ItemInfo("classes/0/###card").RectFull;
      const auto middle = ctx->ItemInfo("classes/2/###card").RectFull;
      ctx->MouseMoveToPos({ swatch.x, moved.GetCenter().y });
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ swatch.x, middle.Min.y + gui::UiPx(2) });
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.raypath_color[1].z_order, 0);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].z_order, 1);
      IM_CHECK_EQ(gui::g_state.raypath_color[2].z_order, 2);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].color[0], 1);
      IM_CHECK_EQ(gui::g_state.raypath_color[1].color[1], 1);
      IM_CHECK_EQ(gui::g_state.raypath_color[2].color[2], 1);
      CloseColorsWindow(ctx);
    };
  }
  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "color_window", "signal_cache_preserves_unknowns_and_invalidates_its_domain");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield();
      LUMICE_Server* a = LUMICE_CreateServer();
      LUMICE_Server* b = LUMICE_CreateServer();
      IM_CHECK(a && b && a != b);
      const bool ready = RunToIdleWithData(a, kSingleClassConfig);
      IM_CHECK(ready);
      LUMICE_SimLifecycleResult live{};
      IM_CHECK_EQ(LUMICE_GetSimLifecycle(a, &live), LUMICE_OK);
      gui::g_state.committed_epoch = live.epoch;
      gui::g_state.raypath_color.resize(2);
      std::vector<int> flags{ 7 };
      gui::PollColorClassSignal(gui::g_state, a, flags);
      IM_CHECK_EQ(flags[0], 7);
      IM_CHECK_EQ(flags[1], 1);
      gui::g_state.raypath_color.resize(1);
      gui::RefreshColorClassSignals(gui::g_state, a);
      float first = 0, second = 0;
      gui::GetColorClassSignalCacheKeysForTest(nullptr, nullptr, nullptr, &first);
      gui::RefreshColorClassSignals(gui::g_state, a);
      gui::GetColorClassSignalCacheKeysForTest(nullptr, nullptr, nullptr, &second);
      IM_CHECK_EQ(first, second);
      ctx->Yield();
      ++gui::g_state.committed_epoch;
      gui::RefreshColorClassSignals(gui::g_state, a);
      uint64_t epoch = 0;
      size_t size = 0;
      gui::GetColorClassSignalCacheKeysForTest(nullptr, &epoch, &size, &second);
      IM_CHECK_EQ(epoch, gui::g_state.committed_epoch);
      IM_CHECK_EQ(size, size_t(1));
      IM_CHECK_GT(second, first);
      gui::RefreshColorClassSignals(gui::g_state, b);
      LUMICE_Server* cached = nullptr;
      gui::GetColorClassSignalCacheKeysForTest(&cached, nullptr, nullptr, nullptr);
      IM_CHECK_EQ(cached, b);
      LUMICE_DestroyServer(a);
      LUMICE_DestroyServer(b);
      gui::ResetColorClassSignalCache();
    };
  }

  // Priority is a display-time property, and re-running must not quietly restore whatever priority
  // was committed. Two fully-overlapping match-all classes in painter mode make the winner depend
  // on priority alone: the lower z_order paints over the other regardless of brightness.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "zorder_priority_persists_across_rerun");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      BeginRealServerScene(/*ray_num_millions=*/0.5f);
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(1.0f, 0.0f, 0.0f, /*z_order=*/0));  // red on top
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(0.0f, 0.0f, 1.0f, /*z_order=*/1));  // blue below
      gui::g_state.raypath_color_mode = LUMICE_COLOR_MODE_PAINTER;

      IM_CHECK(RunToDone(ctx));
      unsigned long long r = 0;
      unsigned long long b = 0;
      ReadCompositeChannelSums(0, 2, r, b);
      IM_CHECK(r + b > 0u);  // sanity: something landed
      IM_CHECK(r > b);

      // Drag-reorder equivalent: promote blue. Display-time only, no re-sim.
      gui::g_state.raypath_color[0].z_order = 1;
      gui::g_state.raypath_color[1].z_order = 0;
      ctx->Yield(3);
      ReadCompositeChannelSums(0, 2, r, b);
      IM_CHECK(b > r);  // sanity: the swap reached the server before the re-run

      // Re-run with no further colour edit. A stale effects baseline would let the commit fall
      // back to the committed order and silently undo the user's reordering.
      IM_CHECK(RunToDone(ctx));
      ReadCompositeChannelSums(0, 2, r, b);
      IM_CHECK(b > r);

      EndRealServerScene();
    };
  }

  // Revert restores GuiState, but the colours the user sees live on the server. Restoring only the
  // former leaves the preview showing the edit the user just reverted.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "revert_repushes_server_display_state");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      BeginRealServerScene(/*ray_num_millions=*/0.5f);
      struct Cleanup {
        ~Cleanup() { EndRealServerScene(); }
      } cleanup;
      auto& state = gui::g_state;
      state.renderer.sim_resolution_index = 0;
      state.raypath_color.push_back(MakeMatchAllClass(1.0f, 0.0f, 0.0f, /*z_order=*/0));
      state.raypath_color_mode = LUMICE_COLOR_MODE_DOMINANT;
      IM_CHECK(RunToDone(ctx));
      const auto epoch = state.committed_epoch;
      // Observe accepted uploads rather than acquiring a separate server frame: a
      // server-side color change alone does not prove the GUI admitted the refresh.
      const auto uploaded = [&](unsigned long long after, int channel) {
        const auto& frame = state.retained.accepted;
        if (state.texture_upload_count <= after || !state.last_uploaded_as_composite || !frame ||
            frame->payload_epoch != epoch || !frame->rgb_buffer)
          return false;
        const auto pixels = static_cast<size_t>(frame->width) * frame->height;
        unsigned long long red = 0, green = 0;
        for (size_t i = 0; i < pixels; ++i) {
          red += frame->rgb_buffer[i * 3];
          green += frame->rgb_buffer[i * 3 + 1];
        }
        return channel == 0 ? red > green : green > red;
      };
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return uploaded(0, 0); }));
      gui::ColorClassPresenter(state).AddClass();
      ctx->Yield(3);
      IM_CHECK_EQ(state.display_epoch_floor, epoch);
      IM_CHECK(state.sim_state == gui::GuiState::SimState::kModified);
      ctx->ItemClick("##TopBar/Revert");
      ctx->Yield(3);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      IM_CHECK_LT(state.display_epoch_floor, epoch);
      IM_CHECK(!IsDisabled(ctx->ItemInfo("##TopBar/Colored##CompositePreviewToggle")));
      auto count = state.texture_upload_count;
      ctx->ItemClick("##TopBar/Colored##CompositePreviewToggle");
      IM_CHECK(lumice::test::AwaitGuiReady(
          ctx, [&] { return state.texture_upload_count > count && !state.last_uploaded_as_composite; }));
      count = state.texture_upload_count;
      ctx->ItemClick("##TopBar/Full Spectrum##CompositePreviewToggle");
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return uploaded(count, 0); }));
      count = state.texture_upload_count;
      state.raypath_color[0].color[0] = 0.0f;
      state.raypath_color[0].color[1] = 1.0f;
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return uploaded(count, 1); }));
      count = state.texture_upload_count;
      gui::DoRevert();
      IM_CHECK(lumice::test::AwaitGuiReady(ctx, [&] { return uploaded(count, 0); }));
      IM_CHECK_EQ(state.committed_epoch, epoch);
    };
  }

  // The device colour-class cap is enforced where the GPU backend actually runs, not at commit —
  // so the warning cannot come from DoRun and has to be observed by polling. The second half is
  // the reset: a later clean run must clear the tally, or the warning follows the user into a
  // configuration that never had the problem.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "color_window", "gpu_color_class_overflow_surfaces_async_warning");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::ClearGuiWarning();
      gui::g_server = LUMICE_CreateServer();
      IM_CHECK(gui::g_server != nullptr);
      gui::g_state.use_gpu_backend = true;  // the three colour-degrade caps are GPU-only

      // 20 classes against a device cap of 16: the excess four are dropped at BeginSession. Each
      // carries a whole-crystal ref so it is a real class that reaches the core class table.
      constexpr int kNumClasses = 20;
      for (int c = 0; c < kNumClasses; ++c) {
        gui::ColorClassConfig cls =
            MakeMatchAllClass((c % 3 == 0) ? 1.0f : 0.0f, (c % 3 == 1) ? 1.0f : 0.0f, (c % 3 == 2) ? 1.0f : 0.0f, c);
        cls.combine = 0;
        gui::g_state.raypath_color.push_back(cls);
      }
      gui::g_state.sim.infinite = false;
      gui::g_state.sim.ray_num_millions = 0.02f;

      const unsigned long long baseline_uploads = gui::g_state.texture_upload_count;
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(WaitForSimRestartAtLeast(ctx, baseline_uploads, /*timeout_ms=*/8000));
      for (int i = 0; i < 20 && gui::PeekGuiWarning().empty(); ++i) {
        ctx->Yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }

      const std::string warning = gui::PeekGuiWarning();
      IM_CHECK(!warning.empty());
      IM_CHECK(warning.find("color") != std::string::npos || warning.find("Color") != std::string::npos);
      IM_CHECK(warning.find("degraded") != std::string::npos);
      IM_CHECK(warning.find("color class") != std::string::npos);

      // Exact count, and via the async path: the component tally stays 0, so this is not a
      // predicate drop wearing the same message.
      LUMICE_ColorOverflowInfo color_over{};
      IM_CHECK(LUMICE_GetColorOverflowInfo(gui::g_server, &color_over) == LUMICE_OK);
      IM_CHECK_EQ(color_over.color_class_overflow_count, 4);
      IM_CHECK_EQ(color_over.component_overflow_count, 0);

      // Dismiss the modal this warning opened. The harness renders the warning popup (it mirrors
      // the product's frame loop), and ClearGuiWarning only re-arms the trigger — it does not close
      // a popup that is already on screen, so an undismissed one would block input for whichever
      // case runs next.
      ctx->PopupCloseAll();
      gui::ClearGuiWarning();
      gui::g_state.raypath_color.clear();
      const unsigned long long baseline_uploads2 = gui::g_state.texture_upload_count;
      gui::DoRun(/*user_initiated=*/true);
      IM_CHECK(WaitForSimRestartAtLeast(ctx, baseline_uploads2, /*timeout_ms=*/8000));
      for (int i = 0; i < 20; ++i) {
        ctx->Yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      LUMICE_ColorOverflowInfo color_over2{};
      IM_CHECK(LUMICE_GetColorOverflowInfo(gui::g_server, &color_over2) == LUMICE_OK);
      IM_CHECK_EQ(color_over2.color_class_overflow_count, 0);
      IM_CHECK(gui::PeekGuiWarning().empty());

      gui::ClearGuiWarning();
      gui::g_state.raypath_color.clear();
      gui::g_state.use_gpu_backend = false;
      gui::g_state.dirty = false;
      EndRealServerScene();
    };
  }
}
