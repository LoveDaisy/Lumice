#include <chrono>
#include <memory>

#include "gui/views/inspector_drawing.hpp"
#include "support/inspector_fixture.hpp"
#include "test_gui_shared.hpp"

namespace {
namespace views = lumice::gui::views;
namespace fixture = lumice::test;
using Kind = gui::InspectorEdit::Kind;
struct InspectorProbe {
  std::unique_ptr<gui::AnalyzeRuntime> runtime;
  ImVec2 size{ 1520, 840 };
};
InspectorProbe g_inspector;

void DrawInspectorProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime) {
    return;
  }
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(g_inspector.size, ImGuiCond_Always);
  ImGui::Begin("Inspector test", nullptr, ImGuiWindowFlags_NoSavedSettings);
  views::DrawPathInspector(*g_inspector.runtime);
  ImGui::End();
}
bool WaitInspector(ImGuiTestContext* ctx) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (g_inspector.runtime->Busy() && std::chrono::steady_clock::now() < deadline) {
    ctx->Yield();
  }
  return !g_inspector.runtime->Busy();
}
bool CaptureInspector(ImGuiTestContext* ctx, const char* name) {
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
    ctx->Yield();
  }
  if (!g_fullframe_capture.done.load()) {
    return false;
  }
  return lumice::test::SavePng(GuiTestTempPath(name).string().c_str(), g_fullframe_capture.pixels.data(),
                               g_fullframe_capture.width, g_fullframe_capture.height, 4);
}
void StartInspector(ImGuiTestContext* ctx) {
  ResetTestState();
  g_inspector = {};
  g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
  g_inspector.runtime->Open(fixture::InspectorPrism());
  ctx->Yield(2);
  ctx->SetRef("Inspector test");
}
}  // namespace

void RegisterInspectorTests(ImGuiTestEngine* engine) {
  auto* test = IM_REGISTER_TEST(engine, "path_inspector", "native_pick_scrub_and_responsive_layout_share_one_cursor");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector.runtime.reset(); }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    const auto first = *runtime.Model().Selection().arc;
    const auto initial_revision = runtime.Revision();
    IM_CHECK(ctx->ItemExists("**/sky_pick"));
    IM_CHECK(ctx->ItemExists("**/profile_scrub"));
    IM_CHECK(ctx->ItemExists("**/crystal_orbit"));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide.png"));

    // Actual curve ink is the hit target. Screen-space coordinates are derived
    // from the native sky and the submitted canvas, never copied from a screenshot.
    const auto& curve = runtime.Model().Curves().curves[first.curve];
    IM_CHECK(!curve.segments.empty());
    const int native =
        curve.segments.front().start_idx + (curve.segments.front().end_idx - curve.segments.front().start_idx) / 2;
    const auto item = ctx->ItemInfo("**/sky_pick");
    const auto point = views::SkyProject({ item.RectFull.Min, item.RectFull.Max }, curve.nodes[native].sky);
    ctx->MouseMoveToPos(point);
    ctx->MouseClick(0);
    ctx->Yield(2);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(WaitInspector(ctx));
    const auto picked = *runtime.Model().Selection().arc;
    IM_CHECK(runtime.Snapshot().detail_selection.has_value());
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, picked.curve);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, picked.node);

    // Profile scrub is another writer of the same native-node cursor, not a
    // second fractional sample selection. Crystal and readouts consume it next frame.
    const auto profile = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.75f, profile.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    ctx->Yield(2);
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.85f, profile.RectFull.GetCenter().y));
    ctx->Yield(2);
    ctx->MouseUp(0);
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(runtime.Revision() > initial_revision);
    const auto scrubbed = *runtime.Model().Selection().arc;
    IM_CHECK(runtime.Snapshot().detail_selection.has_value());
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, scrubbed.node);
    const auto& selected_node = runtime.Model().Curves().curves[scrubbed.curve].nodes[scrubbed.node];
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[0], selected_node.sky[0]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[1], selected_node.sky[1]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[2], selected_node.sky[2]);

    const auto revision = runtime.Revision();
    ctx->ItemClick("layout/compact/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(static_cast<int>(runtime.Display().layout), static_cast<int>(gui::InspectorLayout::kCompact));
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    g_inspector.size = ImVec2(1000, 640);
    ctx->Yield(3);
    IM_CHECK(CaptureInspector(ctx, "inspector_compact_sky.png"));
    ctx->ItemClick("upper_tabs/sphere/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().upper_tab, 1);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    ctx->ItemClick("upper_tabs/crystal/###command");
    ctx->Yield(2);
    IM_CHECK(ctx->ItemExists("**/crystal_orbit"));
    IM_CHECK(CaptureInspector(ctx, "inspector_compact_crystal.png"));
    ctx->ItemClick("**/lower_tabs/readouts/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().lower_tab, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    IM_CHECK(CaptureInspector(ctx, "inspector_compact_readouts.png"));

    const auto stand_off = runtime.Display().camera_zoom;
    ctx->ItemClick("**/crystal_zoom/in/###command");
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom < stand_off);  // pinhole stand-off decreases when zooming in
    ctx->ItemClick("**/crystal_zoom/out/###command");
    ctx->Yield(2);
    IM_CHECK(std::abs(runtime.Display().camera_zoom - stand_off) < 1e-12);
    IM_CHECK_EQ(runtime.Revision(), revision);

    // Camera is T-session; orbit does not alter the physical pose or trigger a query.
    const auto crystal = ctx->ItemInfo("**/crystal_orbit");
    const auto yaw = runtime.Display().camera_yaw;
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    ctx->MouseDown(0);
    ctx->Yield(2);
    ctx->MouseMoveToPos(ImVec2(crystal.RectFull.GetCenter().x + 40, crystal.RectFull.GetCenter().y + 20));
    ctx->Yield(2);
    ctx->MouseUp(0);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_yaw != yaw);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);

    ctx->ItemClick("layout/wide/###command");
    g_inspector.size = ImVec2(1520, 840);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    ctx->ItemClick("**/main_canvas/split/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(static_cast<int>(runtime.Display().canvas), static_cast<int>(gui::InspectorCanvas::kSplit));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide_split.png"));
    IM_CHECK_EQ(runtime.Revision(), revision);
    // No background work or Inspector window is leaked into the next case.
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };
}
