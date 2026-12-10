// Thin integration tier: real gestures/drafts, DPI/card binding, signal-cache clock and real backend publication.
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/color_window.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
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

}  // namespace

void RegisterColorWindowTests(ImGuiTestEngine* engine) {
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
      struct RestoreScale {
        ImGuiTestContext* ctx;
        float previous = gui::g_ui_scale_multiplier;
        ~RestoreScale() {
          gui::SetUiScaleMultiplierImmediate(previous);
          ctx->Yield(4);
        }
      } restore{ ctx };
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
      gui::ResetColorClassSignalCacheForTest();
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
      BeginRealServerScene(/*ray_num_millions=*/0.5f);
      gui::g_state.raypath_color.push_back(MakeMatchAllClass(1.0f, 0.0f, 0.0f, /*z_order=*/0));
      gui::g_state.raypath_color_mode = LUMICE_COLOR_MODE_DOMINANT;

      IM_CHECK(RunToDone(ctx));
      unsigned long long r = 0;
      unsigned long long g = 0;
      ReadCompositeChannelSums(0, 1, r, g);
      IM_CHECK(r > g);  // committed baseline: red

      gui::g_state.raypath_color[0].color[0] = 0.0f;  // display-time edit: red -> green
      gui::g_state.raypath_color[0].color[1] = 1.0f;
      ctx->Yield(3);
      ReadCompositeChannelSums(0, 1, r, g);
      IM_CHECK(g > r);  // sanity: the edit reached the server before the revert

      gui::DoRevert();
      IM_CHECK_EQ(gui::g_state.raypath_color[0].color[0], 1.0f);
      IM_CHECK_EQ(gui::g_state.raypath_color[0].color[1], 0.0f);
      ctx->Yield(3);
      ReadCompositeChannelSums(0, 1, r, g);
      IM_CHECK(r > g);  // and the server followed it back

      EndRealServerScene();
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
