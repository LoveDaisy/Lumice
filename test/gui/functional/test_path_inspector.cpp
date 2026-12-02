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
  bool synthetic_profile = false;
};
InspectorProbe g_inspector;

void DrawInspectorProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime) {
    return;
  }
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(g_inspector.size, ImGuiCond_Always);
  ImGui::Begin("Inspector test", nullptr, ImGuiWindowFlags_NoSavedSettings);
  auto& runtime = *g_inspector.runtime;
  if (g_inspector.synthetic_profile) {
    auto data = runtime.Snapshot();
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
        p.geometry.lateral_beta = 0.001;
      }
    }
    views::InspectorEdits edits;
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  data,
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    ImGui::BeginChild("profile", ImVec2(0, 0), ImGuiChildFlags_Borders);
    views::DrawInspectorProfile(frame, runtime.profile_press, edits);
    ImGui::EndChild();
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else {
    views::DrawPathInspector(runtime);
  }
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
  input.law.latitude = { 2, 0, 5 };
  input.law.roll = { 2, 0, 5 };
  g_inspector.runtime->Open(std::move(input));
  ctx->Yield(2);
  ctx->SetRef("Inspector test");
}
// Count actual profile ink, not just the short colored legend strokes.
int ProfileInk(ImGuiTestContext* ctx, ImU32 color) {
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
bool FactorAt(ImGuiTestContext* ctx, ImU32 color, double fraction) {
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
bool GapIsEmpty(ImGuiTestContext* ctx) {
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
bool FiberHasProfileSegments(ImGuiTestContext* ctx) {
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
std::vector<ImVec2> MeshInk(ImGuiTestContext* ctx) {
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
bool SameInk(const std::vector<ImVec2>& a, const std::vector<ImVec2>& b) {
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
bool DragDivider(ImGuiTestContext* ctx, const char* id, ImVec2 delta, int ratio) {
  const double before = g_inspector.runtime->Display().splits[ratio];
  const auto divider = ctx->ItemInfo(id);
  if (!divider.Window) {
    return false;
  }
  const auto center = divider.RectFull.GetCenter();
  ctx->MouseMoveToPos(center);
  ctx->MouseDown(0);
  ctx->Yield(2);
  ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
  ctx->Yield(2);
  ctx->MouseUp(0);
  ctx->Yield(2);
  return std::abs(g_inspector.runtime->Display().splits[ratio] - before) > 0.01;
}

bool ScrubSized(ImGuiTestContext* ctx, ImVec2 size, float from, float to) {
  auto& runtime = *g_inspector.runtime;
  const auto previous = runtime.Model().Selection().arc;
  const auto revision = runtime.Revision();
  g_inspector.size = size;
  ctx->Yield(3);
  if (!previous || !ctx->ItemExists("**/profile_scrub")) {
    return false;
  }
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  ctx->LogInfo("Inspector %.0fx%.0f: plot %.0fx%.0f; fully visible=%d", size.x, size.y, plot.RectFull.GetWidth(),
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
    const auto initial_revision = runtime.Revision();
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(ctx->ItemExists("**/profile_scrub"));
    IM_CHECK(ctx->ItemExists("**/crystal_orbit"));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide.png"));
    IM_CHECK_EQ(runtime.Input().wavelength_indices.size(), 1u);
    IM_CHECK(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
    // A restricted Family1D has no inverse-J geometry payload; no fake curve is drawn.
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)), 0);
    ctx->ItemClick("**/rgb_tp/rgb_tp/###command");
    ctx->Yield(2);
    IM_CHECK(ProfileInk(ctx, IM_COL32(235, 98, 99, 255)) > 8);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)), 0);
    ctx->ItemClick("**/profile_range/full/###command");
    ctx->Yield(2);
    IM_CHECK(runtime.Display().full_range);
    ctx->ItemClick("**/profile_range/fit/###command");
    ctx->Yield(2);
    IM_CHECK(!runtime.Display().full_range);
    ctx->ItemClick("**/factors/area/area/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)), 0);
    ctx->ItemClick("**/factors/area/area/###command");
    ctx->Yield(2);
    const auto locked = *runtime.Model().Selection().arc;
    const auto hover_plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(hover_plot.RectFull.GetCenter());
    ctx->Yield(3);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, locked.node);
    IM_CHECK_EQ(runtime.Revision(), initial_revision);
    // BeginCombo submits a real item but no named test-engine ItemInfo hook.
    const auto branch_id = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, hover_plot.Window->ID));
    IM_CHECK(ctx->ItemInfo(branch_id).Window != nullptr);
    ctx->ItemClick(branch_id);
    ctx->Yield(2);
    const auto* combo = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(combo && combo->Active);
    ctx->KeyPress(ImGuiKey_Escape);
    ctx->Yield(2);
    IM_CHECK(!ctx->ItemExists("layout/auto/###command"));
    IM_CHECK(!ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    ctx->Yield(2);
    IM_CHECK(ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    ctx->Yield(2);

    // An independent controlled input audits the scale, not just the presence of colored ink.
    // rho=-200 stays raw; A=.1, T=.01, G=.001 share exactly the same log10 ruler.
    g_inspector.synthetic_profile = true;
    auto rgb = views::ModeEdit(Kind::kRgb, 0);
    runtime.Apply(rgb);
    ctx->Yield(3);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)), 0);
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 1.0 / 14));
    IM_CHECK(FactorAt(ctx, IM_COL32(0, 168, 136, 255), 2.0 / 14));
    IM_CHECK(FactorAt(ctx, IM_COL32(210, 142, 5, 255), 3.0 / 14));
    IM_CHECK(GapIsEmpty(ctx));
    ctx->ItemClick("**/profile_range/full/###command");
    ctx->Yield(2);
    IM_CHECK(FactorAt(ctx, IM_COL32(51, 140, 237, 255), 209.0 / 219));
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 10.0 / 219));
    ctx->ItemClick("**/profile_range/fit/###command");
    ctx->Yield(2);
    g_inspector.synthetic_profile = false;
    ctx->Yield(3);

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
    IM_CHECK(DragDivider(ctx, "main_text_split", ImVec2(-80, 0), 0));
    IM_CHECK(DragDivider(ctx, "curve_bottom_split", ImVec2(0, 70), 1));
    IM_CHECK(DragDivider(ctx, "sphere_crystal_split", ImVec2(60, 0), 2));
    const auto crystal_rect = ctx->ItemInfo("**/crystal_orbit").RectFull;
    const auto plot_rect = ctx->ItemInfo("**/profile_scrub").RectFull;
    const auto sidebar = ctx->ItemInfo("**/###diagnostics");
    IM_CHECK(plot_rect.Max.y < crystal_rect.Min.y);
    IM_CHECK(sidebar.Window != nullptr);
    IM_CHECK(crystal_rect.Max.x <= sidebar.Window->Pos.x);
    const float expanded_width = plot_rect.GetWidth();
    ctx->ItemClick("info/info/###command");
    ctx->Yield(2);
    IM_CHECK(!runtime.Display().info);
    IM_CHECK(!ctx->ItemExists("main_text_split"));
    IM_CHECK(ctx->ItemInfo("**/profile_scrub").RectFull.GetWidth() > expanded_width);
    ctx->ItemClick("info/info/###command");
    ctx->Yield(2);
    IM_CHECK(runtime.Display().info);
    IM_CHECK(ScrubSized(ctx, ImVec2(1024, 640), 0.15f, 0.3f));
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.6f, 0.7f));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();
    IM_CHECK(CaptureInspector(ctx, "inspector_narrow.png"));
    ctx->ItemClick("**/crystal_frame/crystal/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    const auto body_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.3f, 0.5f));
    IM_CHECK(SameInk(body_mesh, MeshInk(ctx)));
    ctx->ItemClick("**/crystal_frame/world/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 0);
    IM_CHECK(!SameInk(body_mesh, MeshInk(ctx)));
    const auto world_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.55f, 0.75f));
    IM_CHECK(!SameInk(world_mesh, MeshInk(ctx)));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();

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

    g_inspector.size = ImVec2(1520, 840);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide_sphere.png"));
    ctx->ItemClick("**/fiber_query/expand/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    ctx->ItemClick("**/profile_source/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    const auto fiber_selection = runtime.Model().Selection().arc;
    IM_CHECK(fiber_selection.has_value());
    IM_CHECK(runtime.Model().Curves().curves[fiber_selection->curve].layer == lumice::presenter::CurveLayer::kFiber);
    const auto fiber_plot = ctx->ItemInfo("**/profile_scrub");
    const auto fiber_combo = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, fiber_plot.Window->ID));
    ctx->ItemClick(fiber_combo);
    ctx->Yield(2);
    const auto* fiber_popup = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(fiber_popup && fiber_popup->Active);
    const auto key = std::to_string(fiber_selection->curve);
    ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr(key.c_str(), 0, fiber_popup->ID)));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, fiber_selection->curve);
    IM_CHECK(FiberHasProfileSegments(ctx));
    IM_CHECK(CaptureInspector(ctx, "inspector_fiber.png"));
    // No background work or Inspector window is leaked into the next case.
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };
}
