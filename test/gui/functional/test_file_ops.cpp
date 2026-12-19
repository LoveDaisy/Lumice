// The file commands in the top bar, and the two modals standing between the user and losing work.
//
// What this suite is for. Three things here can only be answered by a real toolbar and real
// clicks. The first is which commands are reachable in which state — New and Open close while a
// simulation runs, the Save menu deliberately does not, and each item inside it is gated on its own
// precondition rather than on one shared "busy" flag. The second is the prompt chain: an unsaved
// document being replaced can route through TWO modals in sequence, and every branch of the second
// one decides the fate of an action queued by the first. The third is what a document switch leaves
// behind on screen, which is a question about GL pixels and a poller that stages frames of its own,
// and therefore about a running frame loop.
//
// Deliberately NOT here. Whether a saved document comes back the same is a serializer question and
// lives in composition-correctness/gui/test_document_roundtrip_chain.cpp and
// test_legacy_document_chain.cpp; which reset primitives a document switch owns is
// test_document_switch_chain.cpp; what an import is entitled to warn about is
// test_filter_reconstruct_chain.cpp. Nothing below re-asserts any of them — the cases here start
// from "the file layer works" and ask what the user can reach and what stays on screen.
//
// What a user sees when these break: Save greys out mid-simulation so a finished render cannot be
// written out; "Don't Save" silently keeps the document, or Cancel throws it away; a prompt appears
// with no way out; a config is imported and quietly simplified with nothing said about it; a new
// document opens showing the previous one's halo, which reads as "the file did not load".

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "IconsFontAwesome6.h"          // the top bar's New/Open/Save buttons are icon-only since the workspace split
#include "gui/export_fbo_renderer.hpp"  // RenderExportToRgba — the non-proxy view of the sim layer
#include "gui/gui_state.hpp"
#include "gui/server_poller.hpp"
#include "imgui_internal.h"
#include "presenter/color_class_presenter.hpp"
#include "presenter/entry_editor_presenter.hpp"
#include "support/scoped_result_frame.hpp"
#include "test_gui_shared.hpp"

namespace {

// A frame budget for anything that has to cross to the render thread and back. Bounded rather than
// unbounded so a wiring regression fails at the assertion that follows, and at that line, instead
// of hanging the suite.
constexpr int kSettleYieldLimit = 60;

template <typename Fn>
void YieldUntilTrue(ImGuiTestContext* ctx, int max_yields, Fn&& condition) {
  for (int i = 0; i < max_yields && !condition(); ++i) {
    ctx->Yield();
  }
}

bool FileExists(const std::string& path) {
  std::ifstream f(path);
  return f.good();
}

bool WorkspaceHostActive(ImGuiTestContext* ctx, const char* name) {
  const ImGuiWindow* window = ctx->GetWindowByRef(name);
  return window != nullptr && window->Active;
}

// IM_CHECK returns immediately: remove command fixtures on failed assertions too.
struct ScopedDocumentFile {
  std::string path;
  explicit ScopedDocumentFile(const char* name) : path(GuiTestTempPath(name).string()) {}
  ~ScopedDocumentFile() { std::remove(path.c_str()); }
};

// ---------------------------------------------------------------------------------------------
// GL scaffolding.
//
// Uploading a texture and reading the framebuffer back both need the GL context, which is current
// only on the render thread; TestFunc runs on the test engine's coroutine worker without it. So the
// cases describe an operation, the GuiFunc performs it on the next frame, and the answer comes back
// as a centre pixel. GuiFuncs are plain function pointers — ImGuiTestGuiFunc rejects capturing
// lambdas.
// ---------------------------------------------------------------------------------------------

struct GlOp {
  bool requested = false;
  bool done = false;

  // Inputs, applied in this order within one frame.
  bool upload_stale = false;
  bool upload_bg = false;
  bool clear = false;
  bool upload_fresh_after_clear = false;
  bool bg_enabled = false;

  // Outputs.
  bool export_ok = false;
  unsigned char center_r = 0;
  unsigned char center_g = 0;
  unsigned char center_b = 0;

  void Reset() { *this = GlOp{}; }
};

GlOp g_gl_op;

// Fills chosen so ONE centre-pixel read tells four states apart with no tolerance: the previous
// scene's pixels, the black a clear leaves, a background showing through, and a fresh upload.
constexpr unsigned char kStaleMagenta[3] = { 0xFF, 0x00, 0xFF };
constexpr unsigned char kFreshCyan[3] = { 0x00, 0xFF, 0xFF };
constexpr unsigned char kBgGreen[3] = { 0x00, 0xFF, 0x00 };

constexpr int kProbeW = 32;
// ODD on purpose, so that row kProbeH/2 is the exact middle row and its pixel centre lands on
// ndc.y = 0 — the equator. The probe reads that one pixel and every case below states its expected
// byte EXACTLY, and the equirect projection's relative illumination is cos(lat): at an even height
// the "centre" row sits half a pixel off the equator, which on a frame this short is 5.6 deg of
// latitude and costs a whole byte (measured: 254 where the source authored 255). Landing on the
// equator makes the factor exactly 1 and keeps the assertions exact instead of buying a tolerance
// that would also absorb the failures they exist to catch.
constexpr int kProbeH = 17;

void FillSolid(std::vector<unsigned char>& buf, int w, int h, const unsigned char rgb[3]) {
  buf.resize(static_cast<size_t>(w) * h * 3);
  for (int i = 0; i < w * h; ++i) {
    buf[i * 3 + 0] = rgb[0];
    buf[i * 3 + 1] = rgb[1];
    buf[i * 3 + 2] = rgb[2];
  }
}

// Runs the requested uploads/clears and then ONE render, in a single frame. Single-frame matters
// for the interleaving case: a clear followed by an upload with no Render() in between is exactly
// the sequence in which a deferred blank could overwrite pixels that arrived after it.
void GlOpGuiFunc(ImGuiTestContext*) {
  if (!g_gl_op.requested || g_gl_op.done) {
    return;
  }
  constexpr int kTexW = 16;
  constexpr int kTexH = 8;
  std::vector<unsigned char> pixels;
  if (g_gl_op.upload_stale) {
    FillSolid(pixels, kTexW, kTexH, kStaleMagenta);
    gui::g_preview.UploadTexture(pixels.data(), kTexW, kTexH);
  }
  if (g_gl_op.upload_bg) {
    FillSolid(pixels, kTexW, kTexH, kBgGreen);
    gui::g_preview.UploadBgTexture(pixels.data(), kTexW, kTexH);
  }
  if (g_gl_op.clear) {
    gui::g_preview.ClearTexture();
  }
  if (g_gl_op.upload_fresh_after_clear) {
    FillSolid(pixels, kTexW, kTexH, kFreshCyan);
    gui::g_preview.UploadTexture(pixels.data(), kTexW, kTexH);
  }

  // The equirectangular projection fills the whole frame with texture samples, so a uniformly
  // coloured source gives a uniformly coloured result and the centre pixel is representative —
  // no fisheye cutout to fall into.
  gui::PreviewParams params;
  gui::ConfigureEquirectExportParams(params);
  params.exposure.intensity_factor = 1.0f;
  params.exposure.intensity_scale = 0.0f;  // 8-bit RGB mode: the texture is sampled as authored
  if (g_gl_op.bg_enabled) {
    params.bg.enabled = true;
    params.bg.alpha = 0.0f;  // shader is bg*(1-alpha) + sim*alpha, so alpha=0 is pure background
    params.bg.aspect = static_cast<float>(kTexW) / static_cast<float>(kTexH);
  }
  auto rgba = gui::RenderExportToRgba(gui::g_preview, params, kProbeW, kProbeH);
  g_gl_op.export_ok = !rgba.empty();
  if (g_gl_op.export_ok) {
    const size_t off = (static_cast<size_t>(kProbeH / 2) * kProbeW + kProbeW / 2) * 4;
    g_gl_op.center_r = rgba[off + 0];
    g_gl_op.center_g = rgba[off + 1];
    g_gl_op.center_b = rgba[off + 2];
  }
  g_gl_op.done = true;
}

// Ask for a render with no GL operations in front of it: what does the sim layer show right now.
void SampleCenterPixel(ImGuiTestContext* ctx) {
  g_gl_op.Reset();
  g_gl_op.requested = true;
  YieldUntilTrue(ctx, kSettleYieldLimit, [] { return g_gl_op.done; });
}

// ---------------------------------------------------------------------------------------------
// A previous document, really on screen and really staged in the poller.
//
// The four document-entry cases below each need BOTH halves of "the previous document is still
// here": pixels in the GL texture, and a composite snapshot the poller is holding and would
// re-upload on the next sync. Clearing only the first is precisely the bug that recurred — the
// screen goes blank for a frame and the previous scene comes straight back.
// ---------------------------------------------------------------------------------------------

// A single prism in the wire format LUMICE_SceneFromJson reads, carrying one match-all red colour
// class so the run produces a composite (a colourless run stages no composite payload at all).
const char* const kColoredConfig = R"({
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

bool RunToIdleWithData(LUMICE_Server* server, const char* json) {
  LUMICE_Scene* scene = nullptr;
  if (LUMICE_SceneFromJson(json, &scene) != LUMICE_OK) {
    return false;
  }
  const auto err = LUMICE_CommitScene(server, scene, /*out_reused=*/nullptr);
  LUMICE_SceneDestroy(scene);
  if (err != LUMICE_OK) {
    return false;
  }
  for (int waited = 0; waited < 5000; waited += 10) {
    LUMICE_ServerState st = LUMICE_SERVER_RUNNING;
    LUMICE_QueryServerState(server, &st);
    if (st == LUMICE_SERVER_IDLE) {
      LUMICE_RawXyzResult xyz[2]{};
      lumice::test::ScopedResultFrame frame(server);
      LUMICE_FrameGetRawXyz(frame.get(), xyz, 1);
      if (xyz[0].has_valid_data) {
        return true;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

// A server whose result is staged in the GLOBAL poller, torn down on every exit path. Held by an
// object because IM_CHECK expands to `return`: a failure between creation and a hand-written
// teardown would leave a running server and a polling thread for the next case to inherit.
struct ScopedStagedDocument {
  LUMICE_Server* server = nullptr;
  bool staged = false;

  explicit ScopedStagedDocument(ImGuiTestContext* ctx) {
    server = LUMICE_CreateServer();
    if (server == nullptr || !RunToIdleWithData(server, kColoredConfig)) {
      return;
    }
    // The fixture commits through the C API instead of DoRun. Bind the GUI to
    // that successful commit independently of what the poller publishes.
    LUMICE_SimLifecycleResult live{};
    if (LUMICE_GetSimLifecycle(server, &live) != LUMICE_OK || !live.epoch)
      return;
    gui::g_state.committed_epoch = live.epoch;
    // The global poller, not a local one: production SyncFromPoller reads only from g_server_poller,
    // so a composite has to be published there for the main thread to pick it up and upload it.
    gui::g_server_poller.ResetGenerationForTest();
    gui::g_server_poller.PollOnceForTest(server);
    YieldUntilTrue(ctx, kSettleYieldLimit, [] { return gui::g_preview.HasTexture(); });
    const auto snap = gui::g_server_poller.LoadSnapshot();
    staged = gui::g_preview.HasTexture() && snap && snap->payload && gui::g_state.retained.accepted == snap->payload &&
             gui::g_state.last_uploaded_texture_serial == snap->texture_serial;
  }

  ~ScopedStagedDocument() {
    gui::g_server_poller.Stop();
    if (server != nullptr) {
      LUMICE_DestroyServer(server);
      server = nullptr;
    }
  }

  ScopedStagedDocument(const ScopedStagedDocument&) = delete;
  ScopedStagedDocument& operator=(const ScopedStagedDocument&) = delete;

  unsigned long long staged_serial() const {
    const auto snap = gui::g_server_poller.LoadSnapshot();
    return snap != nullptr ? snap->texture_serial : 0;
  }
};

// Both halves of "nothing of the previous document is left", asserted together because either one
// alone passes on a fix that only did the other. The pixel read is the non-proxy evidence: a
// CPU-side flag flipping to false is what the first two attempts at this bug already satisfied.
void ExpectPreviousDocumentGone(ImGuiTestContext* ctx, unsigned long long serial_before) {
  IM_CHECK(!gui::g_preview.HasTexture());

  const auto snap = gui::g_server_poller.LoadSnapshot();
  IM_CHECK(snap != nullptr);
  IM_CHECK(snap->payload == nullptr);
  // The serial is deliberately NOT reset: it is what a genuinely new frame is compared against, so
  // rewinding it here would make the next real upload look like one already on screen.
  IM_CHECK_EQ(snap->texture_serial, serial_before);

  SampleCenterPixel(ctx);
  IM_CHECK(g_gl_op.export_ok);
  IM_CHECK_EQ(static_cast<int>(g_gl_op.center_r), 0x00);
  IM_CHECK_EQ(static_cast<int>(g_gl_op.center_g), 0x00);
  IM_CHECK_EQ(static_cast<int>(g_gl_op.center_b), 0x00);
}

// ---------------------------------------------------------------------------------------------
// The prompt chain.
// ---------------------------------------------------------------------------------------------

// Put the document into "edited since the last run and not yet saved", the state both prompts
// exist for. run_intent rather than a direct sim_state write: ReconcileSimState re-derives
// sim_state from the intent every frame, so a direct write does not survive the next Yield.
void SeedModifiedDocument(ImGuiTestContext* ctx, const std::string& path) {
  gui::g_state.current_file_path = path;
  gui::g_state.layers[0].entries.push_back(gui::EntryCard{});
  gui::g_state.run_intent = gui::RunIntent::kLoaded;
  gui::g_state.dirty = true;
  ctx->Yield();
}

// New -> Unsaved prompt -> Save, arriving at the Save-Modified prompt. Three frames on the last
// hop: the click handler calls DoSave() mid-frame, which raises the flag that
// RenderSaveModifiedPopup — called right after RenderUnsavedPopup in both the product's loop and
// this harness's — consumes to open the second modal.
void DriveNewIntoTheModifiedPrompt(ImGuiTestContext* ctx) {
  ctx->ItemClick("##TopBar/###toolbar_new");
  ctx->Yield(2);
  ctx->ItemClick("Unsaved Changes/Save");
  ctx->Yield(3);
}

}  // namespace

void RegisterFileOpsTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "file_ops", "missing_population_stops_both_save_chains");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      const ScopedDocumentFile file("missing_population.lmc");
      auto& state = gui::g_state;
      ctx->Yield(3);
      IM_CHECK(!state.HasUnsavedChanges());
      state.current_file_path = file.path;
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      IM_CHECK(!state.HasUnsavedChanges());
      const auto id = state.layers[0].entries[0].id;
      gui::EntryEditorPresenter entries(state, state);
      IM_CHECK(entries.DuplicateEntry(id).has_value());
      gui::ColorClassPresenter paint(state);
      gui::ColorClassConfig base, rule;
      base.population = static_cast<uint32_t>(id.value);
      rule.match.emplace_back().population = base.population;
      paint.Assign(base, { 1, 0, 0 });
      paint.Assign(rule, { 0, 1, 0 });
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kSaved);
      IM_CHECK(!state.HasUnsavedChanges());
      IM_CHECK(entries.DeleteEntry(id));
      IM_CHECK(state.HasUnsavedChanges());
      const auto invalid = gui::SerializeGuiStateJson(state);
      const auto expect_blocked = [&] {
        ctx->Yield(3);
        IM_CHECK_EQ(gui::g_pending_action, gui::PendingAction::kNone);
        IM_CHECK_EQ(gui::g_pending_save_kind, gui::PendingSaveKind::kNone);
        IM_CHECK(gui::PeekGuiWarning().find("Colors") != std::string::npos);
        IM_CHECK(state.current_file_path == file.path);
        IM_CHECK(state.HasUnsavedChanges());
        IM_CHECK(gui::SerializeGuiStateJson(state) == invalid);
        ctx->ItemClick("Warning/OK");
        ctx->Yield(2);
      };
      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->ItemClick("Unsaved Changes/Save");
      expect_blocked();
      if (ctx->IsError())
        return;
      state.run_intent = gui::RunIntent::kLoaded;
      state.dirty = true;
      ctx->Yield(2);
      DriveNewIntoTheModifiedPrompt(ctx);
      ctx->ItemClick("Save Modified Config/Save anyway");
      expect_blocked();
      if (ctx->IsError())
        return;
      // The failed save did not replace the file, and fixing the reference allows
      // saving again without completing an old New or consuming pending simulation work.
      gui::GuiState original;
      gui::LmcTexture tex;
      IM_CHECK(gui::LoadLmcFile(file.path, original, tex));
      IM_CHECK_EQ(original.raypath_color.size(), size_t(2));
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
      state.raypath_color.front().match.front().population = static_cast<uint32_t>(state.layers[0].entries[0].id.value);
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kDeferred);
      ctx->Yield(3);
      ctx->ItemClick("Save Modified Config/Save anyway");
      ctx->Yield(2);
      IM_CHECK(!state.HasUnsavedChanges());
      IM_CHECK(state.dirty);
      IM_CHECK_EQ(state.raypath_color.size(), size_t(1));
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "file_ops", "each_save_menu_item_is_gated_on_its_own_precondition");
    t->GuiFunc = [](ImGuiTestContext*) {
      // A texture, uploaded on the render thread, so the Screenshot gate has both states to show.
      if (g_export_test.upload_requested && !g_export_test.upload_done) {
        InitSynthTexture();
        gui::g_preview.UploadTexture(g_synth_tex.data(), kSynthTexW, kSynthTexH);
        g_export_test.upload_done = true;
      }
    };
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);

      // One row of the gate table: an item, and whether it should be reachable right now.
      struct Item {
        const char* path;
        bool expect_enabled;
      };
      // Open the menu, read every gate, close it again.
      //
      // The ref is pointed at the popup first: a "**/" path resolves by label, and the menu's own
      // "Save" item shares its label with the top bar button that opened it — searched from the
      // root, "**/Save" finds the button, which is never disabled, and the gate reads as passing
      // whatever the menu does. Only SetRef understands "$FOCUSED", so the popup has to become the
      // ref before the search rather than inside it.
      //
      // Reported per item rather than asserted fatally, so a run names every gate that drifted
      // instead of only the first — and so the menu is always closed on the way out. A fatal
      // assertion here returns with the popup still up, and an open popup eats every click the
      // next case makes.
      const auto check = [](ImGuiTestContext* c, const char* scenario, const Item* items, int n) {
        c->ItemClick("##TopBar/###toolbar_save");
        c->Yield(2);
        c->SetRef("//$FOCUSED");
        for (int i = 0; i < n; ++i) {
          const bool disabled = IsDisabled(c->ItemInfo(items[i].path));
          if (disabled == items[i].expect_enabled) {
            IM_ERRORF("%s: '%s' is %s and should not be", scenario, items[i].path,
                      disabled ? "unreachable" : "reachable");
          }
          if (c->IsError()) {
            break;
          }
        }
        c->SetRef("");
        c->PopupCloseAll();
        c->Yield(2);
      };

      // Idle, no texture, no server: writing the document is fine, the two panoramas and the
      // screenshot have nothing to work from, the config export is unconditional.
      IM_CHECK(gui::g_server == nullptr);
      IM_CHECK(!gui::g_preview.HasTexture());
      const Item kIdleNoTexture[] = {
        { "**/Save", true },
        { "**/Save Copy", true },
        { "**/Screenshot...", false },
        { "**/Dual Fisheye Equal Area...", false },
        { "**/Equirectangular...", false },
        { "**/Config JSON...", true },
      };
      check(ctx, "idle, nothing rendered", kIdleNoTexture, IM_ARRAYSIZE(kIdleNoTexture));

      // A rendered preview unlocks the screenshot and nothing else — the panoramas re-render from
      // the server, not from the texture.
      g_export_test.Reset();
      g_export_test.upload_requested = true;
      YieldUntilTrue(ctx, kSettleYieldLimit, [] { return g_export_test.upload_done; });
      IM_CHECK(gui::g_preview.HasTexture());
      const Item kWithTexture[] = {
        { "**/Screenshot...", true },
        { "**/Dual Fisheye Equal Area...", false },
        { "**/Equirectangular...", false },
      };
      check(ctx, "a preview is on screen", kWithTexture, IM_ARRAYSIZE(kWithTexture));

      // Running: the document writes close, the read-only exports stay open. This is the same
      // asymmetry the case above states at the button, restated here per menu item because the two
      // are separate BeginDisabled scopes and only one of them is what the user reaches for.
      gui::g_state.run_intent = gui::RunIntent::kRunning;
      ctx->Yield(2);
      const Item kRunning[] = {
        { "**/Save", false },
        { "**/Save Copy", false },
        { "**/Screenshot...", true },
        { "**/Config JSON...", true },
      };
      check(ctx, "a run is in flight", kRunning, IM_ARRAYSIZE(kRunning));
      gui::g_state.run_intent = gui::RunIntent::kNone;
      ctx->Yield();
    };
  }

  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "file_ops", "saving_from_the_unsaved_prompt_writes_before_the_queued_action");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);

      const std::string path = GuiTestTempPath("lumice_unsaved_save.lmc").string();
      std::remove(path.c_str());
      gui::g_state.current_file_path = path;
      auto& crystal = gui::g_state.crystals[gui::g_state.layers[0].entries[0].crystal_id];
      crystal.type = gui::CrystalType::kPyramid;
      crystal.prism_h = 3.5f;
      gui::g_state.dirty = true;
      ctx->Yield();

      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->Yield(2);
      ctx->ItemClick("Unsaved Changes/Save");
      ctx->Yield(2);

      IM_CHECK(!gui::g_state.dirty);
      IM_CHECK_EQ(static_cast<int>(gui::g_pending_action), static_cast<int>(gui::PendingAction::kNone));

      gui::GuiState saved;
      gui::LmcTexture tex;
      IM_CHECK(gui::LoadLmcFile(path, saved, tex));
      IM_CHECK_EQ(gui::CrystalOf(saved, saved.layers[0].entries[0]).type, gui::CrystalType::kPyramid);
      IM_CHECK_EQ(gui::CrystalOf(saved, saved.layers[0].entries[0]).prism_h, 3.5f);

      std::remove(path.c_str());
    };
  }

  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "file_ops", "opening_a_json_config_leaves_nothing_of_the_previous_document");
    t->GuiFunc = GlOpGuiFunc;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ScopedStagedDocument previous(ctx);
      IM_CHECK(previous.staged);
      const auto serial = previous.staged_serial();

      // A plain config with no colour classes, so the document being opened cannot be confused
      // with the coloured one already on screen.
      std::string json;
      auto target = gui::InitDefaultState();
      target.sun.altitude = 37.0f;
      IM_CHECK(gui::BuildExportJsonOrWarn(target, &json, nullptr));
      const ScopedDocumentFile file("lumice_switch_open.json");
      const auto& path = file.path;
      IM_CHECK(gui::ExportConfigJson(path, json));
      ctx->ItemClick("##TopBar/Analyze");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);

      gui::DoOpen(path);  // CPU-only on this branch; the GL blank is consumed by the next render
      ExpectPreviousDocumentGone(ctx, serial);
      IM_CHECK_EQ(gui::g_state.sun.altitude, 37.0f);
      IM_CHECK(gui::g_state.current_file_path.empty());
      IM_CHECK(gui::g_state.dirty);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
      IM_CHECK(WorkspaceHostActive(ctx, "##AnalyzeShareList"));

      std::remove(path.c_str());
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "file_ops", "opening_an_lmc_with_a_baked_preview_shows_the_baked_one");
    static bool s_open_done = false;
    static std::string s_open_path;
    t->GuiFunc = [](ImGuiTestContext* ctx) {
      GlOpGuiFunc(ctx);
      // UploadTexture is a GL call, so this branch of DoOpen has to run on the render thread.
      if (!s_open_done && !s_open_path.empty()) {
        gui::DoOpen(s_open_path);
        s_open_done = true;
      }
    };
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      s_open_done = false;
      s_open_path.clear();

      // Bake a distinctive payload in through the CPU-side seam SaveLmcFile serializes, so the
      // file's pixels are exactly the colour asserted below.
      constexpr int kBakedW = 12;
      constexpr int kBakedH = 6;
      std::vector<unsigned char> baked;
      FillSolid(baked, kBakedW, kBakedH, kFreshCyan);
      gui::g_preview.UpdateCpuTextureData(baked.data(), kBakedW, kBakedH);
      const ScopedDocumentFile file("lumice_switch_baked.lmc");
      const auto& path = file.path;
      auto& state = gui::g_state;
      state.sun.altitude = 39.0f;
      auto& entry = state.layers[0].entries[0];
      gui::FilterConfig filter;
      filter.SetRaypath({ "3-1" });
      gui::SetFilter(state, entry, filter);
      gui::ColorClassConfig base;
      base.population = static_cast<uint32_t>(entry.id.value);
      gui::ColorClassPresenter(state).Assign(base, { 1, 0, 0 });
      IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, /*save_texture=*/true));
      const auto file_bytes = [&] {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
      };
      const auto original = file_bytes();
      IM_CHECK(!original.empty());
      gui::g_state.sun.altitude = 12.0f;

      ScopedStagedDocument previous(ctx);
      IM_CHECK(previous.staged);
      const auto serial = previous.staged_serial();
      ctx->ItemClick("##TopBar/Analyze");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
      gui::g_state.look_at = { gui::LookAtId::kSubsun, true };

      s_open_path = path;
      YieldUntilTrue(ctx, kSettleYieldLimit, [] { return s_open_done; });
      IM_CHECK(s_open_done);
      ctx->Yield(2);
      IM_CHECK(ImGui::IsPopupOpen("Load Notice"));
      IM_CHECK(gui::PeekLoadNotice().empty());
      IM_CHECK_EQ(static_cast<int>(gui::g_state.run_intent), static_cast<int>(gui::RunIntent::kLoaded));
      IM_CHECK_EQ(gui::g_state.look_at.target, gui::LookAtId::kNone);
      IM_CHECK(!gui::g_state.look_at.locked);
      ctx->ItemClick("Load Notice/OK");
      ctx->Yield(2);
      IM_CHECK(!ImGui::IsPopupOpen("Load Notice"));
      IM_CHECK_EQ(gui::g_state.sun.altitude, 39.0f);
      IM_CHECK(gui::g_state.current_file_path == path);
      IM_CHECK(!gui::g_state.dirty);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
      IM_CHECK(WorkspaceHostActive(ctx, "##AnalyzeShareList"));

      // The staged composite is fenced, exactly as on the branches that blank the screen...
      const auto snap = gui::g_server_poller.LoadSnapshot();
      IM_CHECK(snap != nullptr);
      IM_CHECK(snap->payload == nullptr);
      IM_CHECK_EQ(snap->texture_serial, serial);

      // ...and what is on screen is the file's own preview, not black and not the previous one.
      IM_CHECK(gui::g_preview.HasTexture());
      SampleCenterPixel(ctx);
      IM_CHECK(g_gl_op.export_ok);
      IM_CHECK_EQ(static_cast<int>(g_gl_op.center_r), 0x00);
      IM_CHECK_EQ(static_cast<int>(g_gl_op.center_g), 0xFF);
      IM_CHECK_EQ(static_cast<int>(g_gl_op.center_b), 0xFF);

      // A persisted view preference affects the file but does not stale the result.
      IM_CHECK(!state.HasUnsavedChanges());
      state.right_panel_collapsed = !state.right_panel_collapsed;
      ctx->Yield(2);
      IM_CHECK(state.HasUnsavedChanges() && !state.dirty);
      state.right_panel_collapsed = !state.right_panel_collapsed;
      IM_CHECK(!state.HasUnsavedChanges());

      // Edit the physical filter through the painted population before running the loaded scene.
      ctx->ItemClick("##TopBar/Render");
      state.color_window_open = true;
      ctx->Yield(3);
      ctx->SetRef("//" ICON_FA_PALETTE " Colors");
      ctx->ItemClick("**/Edit Entry");
      ctx->Yield(3);
      ctx->SetRef("Edit Entry");
      ctx->ItemInput("**/##row_text_0");
      ctx->KeyCharsReplace("3-5");
      ctx->Yield(3);
      ctx->ItemClick("//Edit Entry/#CLOSE");
      ctx->SetRef("");
      state.color_window_open = false;
      ctx->Yield(3);
      IM_CHECK_STR_EQ(state.filters[0].RaypathText().c_str(), "3-5");
      IM_CHECK(state.HasUnsavedChanges());
      IM_CHECK_EQ(gui::DoSave(), gui::SaveResult::kDeferred);
      ctx->Yield(3);
      ctx->ItemClick("Save Modified Config/Cancel");
      ctx->Yield(2);
      IM_CHECK(file_bytes() == original);
      IM_CHECK_EQ(state.sim_state, gui::GuiState::SimState::kModified);
      ctx->ItemClick("##TopBar/Revert");
      ctx->Yield(3);
      IM_CHECK_STR_EQ(state.filters[0].RaypathText().c_str(), "3-1");
      IM_CHECK_EQ(state.sim_state, gui::GuiState::SimState::kDone);
      IM_CHECK_EQ(state.committed_epoch, 0u);
      IM_CHECK(!state.retained.accepted && !state.last_uploaded_texture_serial);
      IM_CHECK(!state.HasUnsavedChanges());
      SampleCenterPixel(ctx);
      IM_CHECK(g_gl_op.export_ok && !g_gl_op.center_r && g_gl_op.center_g == 255 && g_gl_op.center_b == 255);
    };
  }
}
