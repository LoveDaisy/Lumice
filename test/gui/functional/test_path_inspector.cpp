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
  auto input = fixture::InspectorPrism();
  input.wavelength_indices.resize(1);
  g_inspector.runtime->Open(std::move(input));
  ctx->Yield(2);
  ctx->SetRef("Inspector test");
}
// The single comparison must contribute both a legend stroke and actual curve
// ink away from that legend; merely expanding the axis does not count as drawing.
bool SingleComparisonDrawn(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  int legend = 0, curve = 0, blue = 0;
  for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
    blue += vertex.col == views::kComparisonBlue;
    if (vertex.col != views::kComparisonOrange) {
      continue;
    }
    legend += vertex.pos.x < plot.RectFull.Min.x + gui::UiPx(32) && vertex.pos.y < plot.RectFull.Min.y + gui::UiPx(24);
    curve += vertex.pos.x > plot.RectFull.Min.x + gui::UiPx(160);
  }
  return legend > 0 && curve > 0 && blue == 0;
}

bool ScrubCompact(ImGuiTestContext* ctx, ImVec2 size, float from, float to) {
  auto& runtime = *g_inspector.runtime;
  const auto previous = runtime.Model().Selection().arc;
  const auto revision = runtime.Revision();
  g_inspector.size = size;
  ctx->Yield(3);
  if (!previous || !ctx->ItemExists("**/profile_scrub")) {
    return false;
  }
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  ctx->LogInfo("Compact %.0fx%.0f: plot %.0fx%.0f; fully visible=%d", size.x, size.y, plot.RectFull.GetWidth(),
               plot.RectFull.GetHeight(), plot.Window && plot.Window->ClipRect.Contains(plot.RectFull));
  // A submitted but clipped/sliver-sized item is not an operable profile.
  if (!plot.Window || plot.RectFull.GetHeight() < gui::UiPx(80) || plot.RectFull.GetWidth() < gui::UiPx(160) ||
      !plot.Window->ClipRect.Contains(plot.RectFull)) {
    return false;
  }
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * from, plot.RectFull.GetCenter().y));
  ctx->MouseDown(0);
  ctx->Yield(2);
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * to, plot.RectFull.GetCenter().y));
  ctx->Yield(2);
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
    IM_CHECK_EQ(runtime.Input().wavelength_indices.size(), 1u);
    ctx->ItemClick("**/metric/transmission/###command");
    ctx->Yield(2);
    IM_CHECK(SingleComparisonDrawn(ctx));
    ctx->ItemClick("**/metric/rho/###command");
    ctx->Yield(2);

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
    auto scrubbed = *runtime.Model().Selection().arc;
    IM_CHECK(runtime.Snapshot().detail_selection.has_value());
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, scrubbed.node);
    const auto& selected_node = runtime.Model().Curves().curves[scrubbed.curve].nodes[scrubbed.node];
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[0], selected_node.sky[0]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[1], selected_node.sky[1]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[2], selected_node.sky[2]);

    auto revision = runtime.Revision();
    ctx->ItemClick("layout/compact/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(static_cast<int>(runtime.Display().layout), static_cast<int>(gui::InspectorLayout::kCompact));
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    // Exercise the actual Compact target sizes, not only the Wide profile before
    // a resize. Both must retain an unclipped, >=80-unit plot and a working drag.
    IM_CHECK(ScrubCompact(ctx, ImVec2(1024, 640), 0.15f, 0.3f));
    IM_CHECK(ScrubCompact(ctx, ImVec2(1280, 720), 0.6f, 0.7f));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();
    g_inspector.size = ImVec2(1024, 640);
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

    // Camera is T-session; all four drag directions follow the visible near
    // surface, not an inside-out sky camera. No gesture changes the physical cursor.
    const auto crystal = ctx->ItemInfo("**/crystal_orbit");
    auto drag_crystal = [&](ImVec2 delta) {
      const auto center = crystal.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      ctx->Yield(2);
      ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
    };
    auto yaw = runtime.Display().camera_yaw;
    auto pitch = runtime.Display().camera_pitch;
    drag_crystal(ImVec2(40, 0));
    IM_CHECK(runtime.Display().camera_yaw < yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, pitch);
    yaw = runtime.Display().camera_yaw;
    drag_crystal(ImVec2(-40, 0));
    IM_CHECK(runtime.Display().camera_yaw > yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, pitch);
    yaw = runtime.Display().camera_yaw;
    drag_crystal(ImVec2(0, 40));
    IM_CHECK_EQ(runtime.Display().camera_yaw, yaw);
    IM_CHECK(runtime.Display().camera_pitch > pitch);
    pitch = runtime.Display().camera_pitch;
    drag_crystal(ImVec2(0, -40));
    IM_CHECK_EQ(runtime.Display().camera_yaw, yaw);
    IM_CHECK(runtime.Display().camera_pitch < pitch);

    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    ctx->Yield(2);  // establish the canvas's manual wheel claim before dispatch
    const auto before_wheel = runtime.Display().camera_zoom;
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom < before_wheel);
    const auto zoomed = runtime.Display().camera_zoom;
    ctx->MouseWheelY(-1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom > zoomed);
    IM_CHECK(std::abs(runtime.Display().camera_zoom - before_wheel) < 1e-12);

    // Set up near each pole, then drive a real canvas drag beyond it.
    auto near_pole = views::ModeEdit(Kind::kOrbit, 0);
    near_pole.vector[1] = 1.49 - runtime.Display().camera_pitch;
    runtime.Apply(near_pole);
    drag_crystal(ImVec2(0, 40));
    IM_CHECK_EQ(runtime.Display().camera_pitch, 1.5);
    near_pole.vector[1] = -1.49 - runtime.Display().camera_pitch;
    runtime.Apply(near_pole);
    drag_crystal(ImVec2(0, -40));
    IM_CHECK_EQ(runtime.Display().camera_pitch, -1.5);

    // The title is outside the canvas: neither wheel nor double-click there
    // may edit the object camera, even though they are in the same child window.
    const auto outside = ImVec2(crystal.RectFull.GetCenter().x, crystal.RectFull.Min.y - gui::UiPx(8));
    const auto unchanged = runtime.Display();
    ctx->MouseMoveToPos(outside);
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->MouseDoubleClick(0);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().camera_yaw, unchanged.camera_yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, unchanged.camera_pitch);
    IM_CHECK_EQ(runtime.Display().camera_zoom, unchanged.camera_zoom);

    // Reset restores the same defaults as a fresh Inspector, not just orientation.
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom != 1);
    ctx->MouseDoubleClick(0);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().camera_yaw, 0.45);
    IM_CHECK_EQ(runtime.Display().camera_pitch, -0.35);
    IM_CHECK_EQ(runtime.Display().camera_zoom, 1);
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
