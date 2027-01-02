#include "analyze_test_helpers.hpp"
#include "gui/lamp_density_renderer.hpp"
#include "util/object_orbit.hpp"

namespace lumice::test::analyze {
namespace {
struct DensityPixelProbe {
  bool requested = false, done = false, ok = false;
  float overlap = 0, reverse = 0, integral = 0, wide_integral = 0, edge_integral = 0;
  int fixed = 0, automatic = 0;
} density_pixels;
void DrawDensityPixels(ImGuiTestContext*) {
  if (!density_pixels.requested) {
    return;
  }
  density_pixels.requested = false;
  while (glGetError() != GL_NO_ERROR) {
  }
  gui::LampDensityRenderer renderer;
  GLint saved_draw = 0, saved_read = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &saved_draw);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved_read);
  const auto linear = [&] {
    std::vector<float> pixels(64 * 64 * 2);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, renderer.AccumulationFramebuffer());
    glReadPixels(0, 0, 64, 64, GL_RG, GL_FLOAT, pixels.data());
    return pixels;
  };
  const auto peak = [](const auto& pixels) {
    float value = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 2) {
      value = std::max(value, pixels[i]);
    }
    return value;
  };
  const auto integral = [](const auto& pixels) {
    float value = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 2) {
      value += pixels[i];
    }
    return value;
  };
  density_pixels.ok = renderer.Render(64, 64, { { 0, 0, 1000, 1 }, { 0, 0, 2000, 1 } }, 12, true, false);
  auto pixels = linear();
  density_pixels.overlap = peak(pixels);
  density_pixels.integral = integral(pixels);
  density_pixels.ok &= renderer.Render(64, 64, { { 0, 0, 2000, 1 }, { 0, 0, 1000, 1 } }, 12, true, false);
  density_pixels.reverse = peak(linear());
  density_pixels.ok &= renderer.Render(64, 64, { { 0, 0, 3000, 1 } }, 24, true, false);
  density_pixels.wide_integral = integral(linear());
  density_pixels.ok &= renderer.Render(64, 64, { { 1.05f, 0, 1, 1 } }, 12, true, false);
  density_pixels.edge_integral = integral(linear());
  const auto brightness = [&] {
    GLint old_texture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(renderer.Texture()));
    std::vector<unsigned char> rgba(64 * 64 * 4);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, old_texture);
    return static_cast<int>(rgba[(32 * 64 + 48) * 4]);
  };
  const std::vector<gui::LampDensityVertex> separated{ { -0.5f, 0, 1, 0 }, { 0.5f, 0, .01f, 1 } };
  density_pixels.ok &= renderer.Render(64, 64, separated, 12, true, false);
  density_pixels.fixed = brightness();
  density_pixels.ok &= renderer.Render(64, 64, separated, 12, true, true);
  density_pixels.automatic = brightness();
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved_draw);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, saved_read);
  renderer.Destroy();
  density_pixels.ok &= glGetError() == GL_NO_ERROR;
  density_pixels.done = true;
}
}  // namespace
void RegisterInspectorTests(ImGuiTestEngine* engine) {
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_distance", "density_float_addition_order_kernel_and_scaling");
    test->GuiFunc = DrawDensityPixels;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      density_pixels = {};
      density_pixels.requested = true;
      ctx->Yield(2);
      IM_CHECK(density_pixels.done && density_pixels.ok);
      IM_CHECK(density_pixels.overlap > 1);  // Float accumulation must not clamp at one.
      IM_CHECK(std::abs(density_pixels.overlap - density_pixels.reverse) < 1e-5);
      IM_CHECK(std::abs(density_pixels.integral / 3000 - 1) < .02);
      IM_CHECK(std::abs(density_pixels.wide_integral / density_pixels.integral - 1) < .02);
      IM_CHECK(density_pixels.edge_integral > 0 && density_pixels.edge_integral < 1);
      IM_CHECK(density_pixels.fixed > 6 && density_pixels.automatic > density_pixels.fixed + 50);
    };
  }

  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_outline", "legend_tracks_drawn_boundaries_and_separates_warnings");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      g_inspector = {};
      g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      auto input = fixture::InspectorPrism();
      input.lamp.emplace();
      input.lamp->distance = 20;
      input.lamp->beam_enabled = true;
      g_inspector.runtime->SetInspectorOpen(false);
      g_inspector.runtime->Open(input);
      ctx->Yield(2);
      IM_CHECK(WaitInspector(ctx));
      // Controlled producer states through the real canvas: one visible aperture,
      // an invalid projected fold and a singleton fold with no drawable segment.
      auto overlay = std::make_shared<pres::LampOverlay>();
      overlay->lines.push_back(
          { LUMICE_ANALYZE_LAMP_CORRIDOR_WALL, 0, -1, -1, { { 1, 0, 0 }, { .98, .2, 0 } }, { 10, 11 } });
      overlay->lines.push_back({ LUMICE_ANALYZE_LAMP_FOLD, 0, -1, -1, { { NAN, 0, 0 }, { NAN, 0, 0 } }, { 10, 11 } });
      overlay->lines.push_back({ LUMICE_ANALYZE_LAMP_FOLD, 0, -1, -1, { { 1, 0, 0 } }, { 10 } });
      g_inspector.lamp_override = overlay;
      g_inspector.lamp_sky = true;
      ctx->Yield(3);
      ctx->SetRef("//Inspector test");
      const auto text = [] { return DrawnAscii(*ActiveWindow("Inspector test")->DrawList); };
      const auto no_fold_ink = [] {
        const auto* window = ActiveWindow("Inspector test");
        return std::none_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                            [](const auto& v) { return v.col == gui::viz::kLampFold; });
      };
      ctx->LogInfo("Lamp legend text: %s; no Fold ink=%d", text().c_str(), no_fold_ink());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_legend_aperture_only.png"));
      IM_CHECK(text().find("Aperture") != std::string::npos && no_fold_ink());
      overlay->reports.push_back({ 0, LUMICE_OK, {} });
      overlay->reports.back().info.unresolved = 7;
      overlay->reports.back().info.placement_continua = 2;
      ctx->Yield(2);
      IM_CHECK(text().find("Outline(partial)") != std::string::npos);
      IM_CHECK(text().find("incomplete/refused") == std::string::npos);
      ctx->MouseMove(ICON_FA_CIRCLE_INFO "##lamp_outline_model");
      ctx->Yield(3);
      const auto* tooltip = ActiveWindow("##Tooltip_00");
      IM_CHECK(tooltip && DrawnAscii(*tooltip->DrawList).find("Beamconeignored(beamenabled)") != std::string::npos);
      IM_CHECK(DrawnAscii(*tooltip->DrawList).find("unresolved7;placement_continua2;collapsed0") != std::string::npos);
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      overlay->incomplete = true;
      overlay->reports.push_back({ 0, LUMICE_ERR_INVALID_VALUE, {} });
      ctx->Yield(3);
      IM_CHECK(text().find("incomplete/refused") != std::string::npos);
      IM_CHECK(text().find("CAPIerror") != std::string::npos && no_fold_ink());
      IM_CHECK(text().find("Aperture") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_legend_incomplete_error.png"));
      g_inspector.lamp_override.reset();
      g_inspector.status_mode = 1;
      ctx->Yield(3);
      IM_CHECK(text().find("Outlinepending") != std::string::npos && no_fold_ink());
      IM_CHECK(text().find("Aperture") == std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_legend_pending.png"));
      g_inspector.status_mode = 2;
      ctx->Yield(3);
      IM_CHECK(text().find("Outlineunavailable") != std::string::npos && no_fold_ink());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_legend_unavailable.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_distance", "unified_inspector_mouse_brush_complement_and_reset");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      g_inspector = {};
      g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      auto input = fixture::InspectorPrism();
      input.lamp.emplace();
      input.lamp->distance = 20;
      auto& runtime = *g_inspector.runtime;
      runtime.Open(input, 1, fixture::InspectorLampScene());
      runtime.density_eye.width = 1024;
      runtime.density_eye.height = 512;
      runtime.density_eye.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
      runtime.density_eye.lens_fov = 360;
      runtime.density_eye.visible = LUMICE_VISIBLE_FULL;
      ctx->Yield(2);
      IM_CHECK(WaitInspector(ctx));
      ctx->SetRef("//Inspector test");
      const auto capture = runtime.SelectedLampResult();
      IM_CHECK(capture && runtime.DistanceProfile());
      const auto sample_action = [&](const char* caption) {
        ctx->ItemClick("**/Sample");
        ctx->SetRef("//$FOCUSED");
        ctx->ItemClick(caption);
        ctx->SetRef("//Inspector test");
      };
      IM_CHECK(!runtime.LampSample());
      IM_CHECK(InspectorText(ctx).find("Pick a real event") != std::string::npos);
      sample_action("Pick Strongest");
      IM_CHECK(WaitInspector(ctx));
      const auto inspected = runtime.LampSample();
      IM_CHECK(inspected && inspected->valid && inspected->status == LUMICE_LAMP_REPLAY_READY);
      IM_CHECK(inspected->mesh.vertex_count > 0);
      IM_CHECK(InspectorText(ctx).find("Single real sample") != std::string::npos);
      const auto first_sample = runtime.LampSampleIndex();
      sample_action("Next Sample");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSample() && runtime.LampSampleIndex() != first_sample);
      sample_action("Clear Sample");
      ctx->Yield(2);
      IM_CHECK(!runtime.LampSample());
      sample_action("Pick Strongest");
      IM_CHECK(WaitInspector(ctx));
      auto excluded = runtime.LampSlice();
      excluded.upper_m = 0;
      runtime.SetLampQuerySlice(excluded);
      IM_CHECK(!runtime.LampSample());
      runtime.SetLampQuerySlice({});
      IM_CHECK(WaitInspector(ctx));
      const auto density_rect = ctx->ItemInfo("**/spatial_density_canvas").RectFull;
      const lamp_scene::Viewport pick_view{ density_rect.GetWidth(), density_rect.GetHeight() };
      const auto cloud_for_pick = runtime.SpatialDensity();
      IM_CHECK(cloud_for_pick && !cloud_for_pick->points.empty());
      std::optional<lamp_scene::Vec2> pick_pixel;
      for (const auto& point : cloud_for_pick->points) {
        const auto pixel =
            pres::ProjectLampDensity(runtime.density_camera, pick_view, point.position, runtime.density_eye);
        if (point.y > 0 && pixel && pixel->x > 15 && pixel->x < pick_view.width - 15 && pixel->y > 30 &&
            pixel->y < pick_view.height - 30) {
          pick_pixel = pixel;
          break;
        }
      }
      IM_CHECK(pick_pixel.has_value());
      const auto expected_pick = pres::PickLampDensity(*cloud_for_pick, runtime.LampSlice(), runtime.density_camera,
                                                       pick_view, runtime.density_eye, pick_pixel, gui::UiPx(10));
      ctx->MouseMoveToPos({ density_rect.Min.x + static_cast<float>(pick_pixel->x),
                            density_rect.Min.y + static_cast<float>(pick_pixel->y) });
      ctx->MouseClick(ImGuiMouseButton_Left);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSample() && runtime.LampSampleIndex() == expected_pick);
      IM_CHECK(CaptureInspector(ctx, "lamp_real_sample.png"));

      runtime.SetLampPreviewEnabled(true);
      const auto revision = runtime.PathRaster().revision;
      const auto plot = ctx->ItemInfo("**/distance_brush").RectFull;
      ctx->MouseMoveToPos({ plot.Min.x + plot.GetWidth() * 0.25f, plot.GetCenter().y });
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos({ plot.Min.x + plot.GetWidth() * 0.65f, plot.GetCenter().y });
      ctx->Yield(2);
      const auto axis =
          *lumice::presenter::LampDistanceAxisRange(*runtime.DistanceProfile(), runtime.Display().distance_scale);
      IM_CHECK(runtime.LampSlice().lower_m > axis[0] && runtime.LampSlice().upper_m < axis[1]);
      IM_CHECK(runtime.LampSlice().upper_m > runtime.LampSlice().lower_m);
      ctx->MouseUp(ImGuiMouseButton_Right);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.SelectedLampResult() == capture);
      IM_CHECK(runtime.PathRaster().revision != revision);
      const double old_lower = runtime.LampSlice().lower_m;
      const float lower_x =
          plot.Min.x + plot.GetWidth() * static_cast<float>((old_lower - axis[0]) / (axis[1] - axis[0]));
      ctx->MouseMoveToPos({ lower_x, plot.GetCenter().y });
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos({ lower_x + plot.GetWidth() * 0.08f, plot.GetCenter().y });
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSlice().lower_m > old_lower);
      ctx->ItemClick("**/Invert");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSlice().complement);
      IM_CHECK(runtime.SelectedLampResult() == capture);
      const auto active_range = runtime.LampSlice();
      ctx->ItemClick("**/Log distance");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.SelectedLampResult() == capture);
      IM_CHECK_EQ(runtime.LampSlice().lower_m, active_range.lower_m);
      IM_CHECK_EQ(runtime.LampSlice().upper_m, active_range.upper_m);
      IM_CHECK(runtime.LampSlice().complement);
      IM_CHECK(runtime.DistanceProfile()->reference_slice.distance_scale == lumice::presenter::LampDistanceScale::kLog);
      ctx->ItemClick("**/Reset");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(!runtime.LampSlice().complement);
      IM_CHECK_EQ(runtime.LampSlice().lower_m, 0);
      IM_CHECK(std::isinf(runtime.LampSlice().upper_m));
      ctx->ItemInputValue("**/distance_lower/Lower (m)", "0.123456789012345");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.LampSlice().lower_m, 0.123456789012345);
      IM_CHECK(runtime.SelectedLampResult() == capture);
      IM_CHECK(CaptureInspector(ctx, "lamp_distance_brush.png"));
      const auto cloud = runtime.SpatialDensity();
      IM_CHECK(cloud && cloud->status == LUMICE_LAMP_POINT_COMPLETE && !cloud->points.empty());
      IM_CHECK(runtime.density_camera.view == pres::LampDensityView::kSide);
      auto canvas = ctx->ItemInfo("**/spatial_density_canvas").RectFull;
      IM_CHECK(canvas.Min.y > plot.Max.y);
      const auto box = [&] {
        const auto item = ctx->ItemInfo("**/spatial_density_canvas").RectFull;
        ctx->MouseMoveToPos({ item.Min.x + item.GetWidth() * .3f, item.Min.y + item.GetHeight() * .2f });
        ctx->MouseDown(0);
        ctx->MouseMoveToPos({ item.Min.x + item.GetWidth() * .65f, item.Min.y + item.GetHeight() * .8f });
        ctx->Yield(2);
        ctx->MouseUp(0);
        return WaitInspector(ctx);
      };
      IM_CHECK(box());
      IM_CHECK_EQ(runtime.LampSlice().planes.size(), 4u);
      IM_CHECK(runtime.SelectedLampResult() == capture && runtime.SpatialDensity() == cloud);
      IM_CHECK(runtime.DistanceProfile() && runtime.DistanceProfile()->reference_slice.planes.size() == 4u);
      const auto verify_mass = [&] {
        double y = 0;
        for (const auto& p : cloud->points) {
          if (pres::LampPointSelected(p, runtime.LampSlice())) {
            y += p.y;
          }
        }
        return runtime.LampQueryResult() &&
               std::abs(runtime.LampQueryResult()->summary.selected.y - y) < 1e-9 * std::max(1., y);
      };
      IM_CHECK(verify_mass());
      ctx->ItemClick("**/Invert");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(verify_mass());
      ctx->ItemClick("**/Selected only");
      ctx->Yield(2);
      IM_CHECK(runtime.density_selected_only);
      const auto planes = runtime.LampSlice();
      ctx->ItemClick("**/density_camera/top/###command");
      ctx->Yield(2);
      IM_CHECK(runtime.density_camera.view == pres::LampDensityView::kTop && runtime.LampSlice() == planes);
      IM_CHECK(InspectorText(ctx).find("Spatial box (Side)") != std::string::npos);
      IM_CHECK(box());
      IM_CHECK_EQ(runtime.LampSlice().planes.size(), 4u);
      IM_CHECK(verify_mass());
      ctx->KeyPress(ImGuiKey_Escape);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSlice().planes.empty());
      IM_CHECK(runtime.SpatialDensity() == cloud && runtime.SelectedLampResult() == capture);
      IM_CHECK(box());
      ctx->ItemClick("**/Clear");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSlice().planes.empty());
      ctx->ItemClick("**/density_camera/orbit/###command");
      ctx->Yield(2);
      auto expected_camera = runtime.density_camera.spatial;
      // Match the Lamp Scene host: the same pixel drag must produce the same two-axis orbit.
      const auto delta = object_orbit::PixelDrag(30, 20, gui::UiPx(1));
      lamp_scene::Orbit(expected_camera, { delta.yaw, delta.pitch });
      canvas = ctx->ItemInfo("**/spatial_density_canvas").RectFull;
      ctx->MouseMoveToPos(canvas.GetCenter());
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ canvas.GetCenter().x + 30, canvas.GetCenter().y + 20 });
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(std::abs(runtime.density_camera.spatial.yaw - expected_camera.yaw) < 1e-5);
      IM_CHECK(std::abs(runtime.density_camera.spatial.elevation - expected_camera.elevation) < 1e-5);
      const auto span = runtime.density_camera.spatial.vertical_span;
      ctx->MouseWheelY(1);
      ctx->Yield(2);
      IM_CHECK(runtime.density_camera.spatial.vertical_span < span);
      const auto target = runtime.density_camera.spatial.target;
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos({ canvas.GetCenter().x + 60, canvas.GetCenter().y + 35 });
      ctx->Yield(2);
      ctx->MouseUp(ImGuiMouseButton_Right);
      ctx->Yield(2);
      IM_CHECK(lamp_scene::Length(runtime.density_camera.spatial.target - target) > 0);
      ctx->ItemClick("**/Fit");
      ctx->Yield(2);
      ctx->ItemClick("**/density_camera/eye/###command");
      ctx->Yield(2);
      IM_CHECK(runtime.density_camera.view == pres::LampDensityView::kEye);
      IM_CHECK(runtime.SpatialDensity() == cloud);
      IM_CHECK(CaptureInspector(ctx, "lamp_density_eye.png"));
      ctx->ItemClick("**/density_camera/side/###command");
      g_inspector.size = { gui::UiPx(780), gui::UiPx(500) };
      ctx->Yield(3);
      const auto compact = ctx->ItemInfo("**/spatial_density_canvas");
      IM_CHECK(compact.Window && compact.RectFull.GetHeight() > gui::UiPx(60));
      IM_CHECK(compact.RectFull.Max.y <= compact.Window->InnerRect.Max.y + 1);
      IM_CHECK(CaptureInspector(ctx, "lamp_density_compact.png"));
      runtime.Apply({ gui::InspectorEdit::Kind::kLampPick });
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.LampSample() && runtime.LampSample()->valid);
      const auto crystal_canvas = ctx->ItemInfo("**/crystal_orbit");
      IM_CHECK(crystal_canvas.Window && crystal_canvas.RectFull.GetHeight() >= gui::UiPx(40));
      IM_CHECK(crystal_canvas.RectFull.Max.y <= crystal_canvas.Window->InnerRect.Max.y + 1);
      IM_CHECK(CaptureInspector(ctx, "lamp_real_sample_compact.png"));
      ctx->ItemClick("**/Controls");
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(ctx->ItemExists("Reset") && ctx->ItemExists("Face labels") && ctx->ItemExists("Next Sample"));
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("//Inspector test");
      const auto check_layout = [&](ImVec2 size, const char* image) {
        g_inspector.size = { gui::UiPx(size.x), gui::UiPx(size.y) };
        ctx->Yield(3);
        const auto crystal = ctx->ItemInfo("**/crystal_orbit");
        const auto density = ctx->ItemInfo("**/spatial_density_canvas");
        return crystal.Window && crystal.RectFull.GetHeight() > gui::UiPx(200) &&
               crystal.RectFull.Max.y <= crystal.Window->InnerRect.Max.y + 1 &&
               density.RectFull.GetHeight() > gui::UiPx(140) && ctx->ItemExists("**/crystal_frame/world/###command") &&
               ctx->ItemExists("**/Overlays") && ctx->ItemExists("**/Sample") &&
               InspectorText(ctx).find("Literal") != std::string::npos &&
               DrawnAscii(*crystal.Window->DrawList).find("Literal") == std::string::npos &&
               CaptureInspector(ctx, image);
      };
      IM_CHECK(check_layout({ 1100, 740 }, "lamp_layout_1100.png"));
      IM_CHECK(check_layout({ 1200, 680 }, "lamp_layout_1200.png"));
      runtime.Open(input, 2, fixture::InspectorLampScene());
      IM_CHECK(!runtime.LampSample());
      IM_CHECK(WaitInspector(ctx));
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "sun_grazing", "coincident_readonly_ink_preserves_arc_and_point_pick_commands");
    test->GuiFunc = DrawGrazingCrossingProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      g_inspector = {};
      g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
      g_inspector.runtime->SetInspectorOpen(false);
      auto input = fixture::InspectorPrism();
      input.wavelength_indices.resize(1);
      g_inspector.runtime->Open(input);
      ctx->Yield(2);
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      IM_CHECK(WaitInspector(ctx));
      auto& runtime = *g_inspector.runtime;
      const auto selection = *runtime.Model().Selection().arc;
      const auto& curve = runtime.Model().Curves().curves[selection.curve];
      ctx->SetRef("Inspector crossing");
      const auto canvas = ctx->ItemInfo("crossing_pick").RectFull;
      LUMICE_AnnotationView view{};
      view.width = static_cast<int>(canvas.GetWidth());
      view.height = static_cast<int>(canvas.GetHeight());
      view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
      view.lens_fov = 360;
      view.visible = LUMICE_VISIBLE_FULL;
      std::optional<ImVec2> target;
      for (const auto& node : curve.nodes) {
        const float direction[]{ -static_cast<float>(node.sky[0]), -static_cast<float>(node.sky[1]),
                                 -static_cast<float>(node.sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        const ImVec2 point{ canvas.Min.x + x, canvas.Min.y + y };
        if (valid && canvas.Contains(point) && point.y > canvas.Min.y + 120 && point.y < canvas.Max.y - 20) {
          target = point;
          break;
        }
      }
      IM_CHECK(target);
      ctx->MouseMoveToPos(*target);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      const auto ordinary = g_inspector.crossing_edits.front();
      IM_CHECK(ordinary.kind == Kind::kArcNode);
      g_inspector.crossing_ink = true;
      ctx->Yield(3);
      ctx->MouseMoveToPos(*target);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      IM_CHECK(g_inspector.crossing_edits.front().kind == ordinary.kind);
      IM_CHECK_EQ(g_inspector.crossing_edits.front().index, ordinary.index);
      IM_CHECK_EQ(g_inspector.crossing_edits.front().node, ordinary.node);
      IM_CHECK(CaptureInspector(ctx, "grazing_coincident_arc_pick.png"));
      const ImVec2 blank{ canvas.Min.x + canvas.GetWidth() * .3f, canvas.Min.y + canvas.GetHeight() * .25f };
      g_inspector.crossing_ink = false;
      ctx->MouseMoveToPos(blank);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      const auto point = g_inspector.crossing_edits.front();
      IM_CHECK(point.kind == Kind::kSkyPoint);
      g_inspector.crossing_ink = true;
      ctx->Yield(3);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      IM_CHECK(g_inspector.crossing_edits.front().kind == Kind::kSkyPoint);
      IM_CHECK(g_inspector.crossing_edits.front().vector == point.vector);
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, selection.curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, selection.node);
    };
  }

  {
    auto* tir = IM_REGISTER_TEST(engine, "path_inspector", "tir_piece_step_pin_contact_and_native_scrub");
    tir->GuiFunc = DrawInspectorProbe;
    tir->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      g_inspector.deterministic_waits = true;
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 5, 1, 7 };
      input.law.roll = { 1, 0, 360 };
      input.ensemble.roll = { 1, 0, 360 };
      auto& runtime = *g_inspector.runtime;
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      int piece = -1;
      for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
        const auto& c = runtime.Model().Curves().curves[i];
        if (c.tir && c.tir->arc.face == 5) {
          piece = i;
          break;
        }
      }
      IM_CHECK(piece >= 0);
      // The native branch selector, not an alternate TIR-only inspector.
      const auto profile_item = ctx->ItemInfo("**/profile_scrub");
      const auto selector = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, profile_item.Window->ID));
      ctx->ItemClick(selector);
      ctx->Yield(2);
      const auto* popup = ImGui::FindWindowByName("##Combo_00");
      IM_CHECK(popup && popup->Active);
      const auto choice = ImHashStr("###choice", 0, ImHashStr(std::to_string(piece).c_str(), 0, popup->IDStack.back()));
      ctx->ItemClick(choice);
      ctx->SetRef("Inspector test");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, piece);
      IM_CHECK(views::StepFactorsSupported(views::InspectorFrame{ runtime.Model(), runtime.Input(), runtime.Snapshot(),
                                                                  runtime.Display(), runtime.Status() }));
      const auto& curve = runtime.Model().Curves().curves[piece];
      // Some exact critical poses refuse ray recovery. Find an actual returned ray,
      // without perturbing a pose or borrowing a neighboring ray for the cursor.
      int recovered = -1;
      for (int n = 0; n < static_cast<int>(curve.nodes.size()); ++n) {
        runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, piece, n));
        if (!WaitInspector(ctx)) {
          break;
        }
        if (runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0) {
          recovered = n;
          break;
        }
      }
      IM_CHECK(recovered >= 0);
      const char* f5 = "**/main/interface_optics/1/face/step/pin/###command";
      const char* f1 = "**/main/interface_optics/2/face/step/pin/###command";
      ctx->ItemClick(f5);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      ctx->MouseMove(f1);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 2);
      IM_CHECK(StepProfileInk(ctx, 1, views::kComparisonBlue));
      IM_CHECK(StepProfileInk(ctx, 2, views::kComparisonOrange));
      IM_CHECK(CaptureInspector(ctx, "tir_f5_pin_f1_preview.png"));
      const auto contact = CrystalContactPosition(ctx, 2);
      ctx->MouseMoveToPos(contact);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 2);
      IM_CHECK(CaptureInspector(ctx, "tir_contact_hover.png"));
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      const auto before = runtime.Model().Selection().arc->node;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.25f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.65f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Model().Selection().arc->node != before);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      g_inspector.size = ImVec2(920, 700);
      InspectorFrame(ctx);
      IM_CHECK(CaptureInspector(ctx, "tir_narrow_profile.png"));
    };
  }

  {
    auto* steps = IM_REGISTER_TEST(engine, "path_inspector", "step_factors_bidirectional_hover_pin_and_scrub");
    steps->GuiFunc = DrawInspectorProbe;
    steps->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      g_inspector.deterministic_waits = true;
      IM_CHECK(WaitInspector(ctx));
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(runtime.Model().Selection().arc.has_value());
      IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
      IM_CHECK(runtime.Snapshot().selected.expansion->ray.contact_count >= 2);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      // Remove the two existing same-hue factors so ink checks cannot pass on their strokes.
      ctx->ItemClick("**/factors/rho/rho/###command");
      ctx->ItemClick("**/factors/area/area/###command");
      const auto selection = *runtime.Model().Selection().arc;
      const auto revision = runtime.Revision();
      const auto camera = runtime.Display().camera_yaw;
      const auto transmission = runtime.Snapshot().selected.profile->main.transmission;
      const auto stroke = RayStrokeWidth(ctx, gui::viz::kCrystalInternal);
      const char* first = "**/main/interface_optics/0/face/step/pin/###command";
      const char* second = "**/main/interface_optics/1/face/step/pin/###command";
      ctx->MouseMove(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 0);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      ctx->ItemClick(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK(StepProfileInk(ctx, 0, views::kComparisonBlue));
      IM_CHECK_EQ(ProfileInk(ctx, views::kComparisonOrange), 0);  // Pin + same-step preview is one curve.
      ctx->MouseMove(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 1);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK(StepProfileInk(ctx, 1, views::kComparisonOrange));
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_table_compare.png"));
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, selection.node);
      IM_CHECK_EQ(runtime.Display().camera_yaw, camera);
      IM_CHECK_EQ(runtime.Snapshot().selected.profile->main.transmission, transmission);
      IM_CHECK(std::abs(RayStrokeWidth(ctx, gui::viz::kCrystalInternal) - stroke) < 0.01);
      const auto contact = CrystalContactPosition(ctx, 1);
      ctx->MouseMoveToPos(contact);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 1);
      const auto table = ctx->ItemInfo(second);
      bool highlighted = false;
      for (const auto& v : table.Window->DrawList->VtxBuffer) {
        highlighted |= v.col == views::kComparisonOrange && std::abs(v.pos.y - table.RectFull.Min.y) < gui::UiPx(35);
      }
      IM_CHECK(highlighted);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_contact_compare.png"));
      ctx->ItemClick(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      ctx->ItemClick(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      ctx->ItemClick(first);
      InspectorFrame(ctx);
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.65f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.7f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      IM_CHECK(runtime.Model().Selection().arc->node != selection.node);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_scrub.png"));
      g_inspector.size = ImVec2(920, 700);
      InspectorFrame(ctx);
      ctx->MouseMove(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, 0);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_narrow.png"));
      g_inspector.size = ImVec2(1520, 840);
      InspectorFrame(ctx);
      ctx->ItemClick("**/info/toggle/###command");
      InspectorFrame(ctx);
      IM_CHECK(!runtime.Display().info);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_sidebar_collapsed.png"));
      runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK(WaitInspector(ctx));
      runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 0));
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      runtime.Open(fixture::InspectorPrism());
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK(WaitInspector(ctx));
      g_inspector.runtime.reset();
    };
  }
  {
    auto* radial = IM_REGISTER_TEST(engine, "path_inspector", "random_radial_scrub_spectrum_features_and_warning");
    radial->GuiFunc = DrawInspectorProbe;
    radial->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      g_inspector.deterministic_waits = true;
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      g_inspector.radial_sky = true;
      runtime.Open(fixture::InspectorPrism(true));
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial && runtime.Snapshot().radial_node);
      IM_CHECK(InspectorText(ctx).find("Radial I(delta)") != std::string::npos);
      const auto revision = runtime.Revision();
      const auto payload = runtime.Snapshot().radial;
      ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
      IM_CHECK(WaitInspector(ctx));
      InspectorFrame(ctx);
      IM_CHECK(runtime.Display().rgb_transmission);
      IM_CHECK(ProfileInk(ctx, gui::viz::kDispersionRed) > 10);
      IM_CHECK(ProfileInk(ctx, gui::viz::kDispersionBlue) > 10);
      ctx->ItemClick("**/###profile_overlays");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("###optical_bounds");
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      InspectorFrame(ctx);
      IM_CHECK(runtime.Display().optical_bounds);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Snapshot().radial == payload);
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto before = *runtime.Snapshot().radial_pose;
      ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * 0.2f, plot.RectFull.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * 0.5f, plot.RectFull.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial_node);
      IM_CHECK(*runtime.Snapshot().radial_pose != before);
      IM_CHECK(runtime.Snapshot().selected.expansion);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_sky.png"));
      auto sky_pixel = [&](const double* sky) {
        const auto item = ctx->ItemInfo("**/radial_sky_pick");
        LUMICE_AnnotationView view{};
        view.width = static_cast<int>(item.RectFull.GetWidth());
        view.height = static_cast<int>(item.RectFull.GetHeight());
        view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
        view.lens_fov = 360;
        view.visible = LUMICE_VISIBLE_FULL;
        const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                 -static_cast<float>(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return ImVec2(item.RectFull.Min.x + x, item.RectFull.Min.y + y);
      };
      const auto& f = payload->features.front().value;
      const auto& sun = runtime.Input().sun;
      const double ring_sky[]{ sun[0] * std::cos(f.delta_rad), -std::sin(f.delta_rad), sun[2] * std::cos(f.delta_rad) };
      ctx->MouseMoveToPos(sky_pixel(ring_sky));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, 0);
      const double saved_delta = runtime.Snapshot().radial_delta_rad;
      // The sun is empty sky for this prism literal; it has no radial point mass.
      ctx->MouseMoveToPos(sky_pixel(sun.data()));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
      ctx->ItemClick("**/profile_context/arc/###command");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_delta_rad, saved_delta);
      IM_CHECK(runtime.Snapshot().radial_node);
      ctx->ItemClick("**/bottom_view/sphere/###command");
      InspectorFrame(ctx);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_prism.png"));
      auto input = fixture::InspectorPrism(true);
      input.faces = { 3, 1, 5, 7 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial_feature >= 0);
      const auto& features = runtime.Snapshot().radial->features;
      const auto found_pole =
          std::find_if(features.begin(), features.end(), [](const auto& f) { return f.value.kind == 1; });
      IM_CHECK(found_pole != features.end());
      const int pole = static_cast<int>(found_pole - features.begin());
      const auto row =
          std::string("**/radial_features/") + std::to_string(pole) + "/feature/radial_feature/select/###command";
      // Move off the pole first, then let the rendered feature row restore all views.
      auto cursor = views::ModeEdit(Kind::kRadialCursor, -1);
      cursor.vector[0] = 170 * views::kInspectorPi / 180;
      runtime.Apply(cursor);
      IM_CHECK(WaitInspector(ctx));
      ctx->ItemClick(row.c_str());
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, pole);
      IM_CHECK(runtime.Snapshot().radial_node && runtime.Snapshot().selected.expansion);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_pole.png"));
      runtime.Apply(cursor);
      IM_CHECK(WaitInspector(ctx));
      ctx->ItemClick("**/bottom_view/sky/###command");
      InspectorFrame(ctx);
      const auto& pole_sun = runtime.Input().sun;
      const double antisun[]{ -pole_sun[0], -pole_sun[1], -pole_sun[2] };
      ctx->MouseMoveToPos(sky_pixel(antisun));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, pole);
      // Real non-uniform law with an explicit Random reference override.
      runtime.Open(fixture::InspectorPrism());
      runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(lumice::presenter::Skeleton::kRandom)));
      IM_CHECK(WaitInspector(ctx));
      InspectorFrame(ctx);
      const auto plot_info = ctx->ItemInfo("**/profile_scrub");
      const auto* glyph = ImGui::GetFont()->FindGlyphNoFallback(0xf071);
      IM_CHECK(glyph);
      std::optional<ImVec2> warning;
      const auto& vertices = plot_info.Window->DrawList->VtxBuffer;
      for (int i = 0; i + 2 < vertices.Size; ++i) {
        const auto& a = vertices[i];
        const auto& b = vertices[i + 2];
        if (a.col == ImGui::GetColorU32(gui::WarningTextColor()) && a.uv.x == glyph->U0 && a.uv.y == glyph->V0 &&
            b.uv.x == glyph->U1 && b.uv.y == glyph->V1) {
          warning = ImVec2((a.pos.x + b.pos.x) / 2, (a.pos.y + b.pos.y) / 2);
          break;
        }
      }
      IM_CHECK(warning.has_value());
      ctx->MouseMoveToPos(*warning);
      ctx->SleepNoSkip(0.6f, 1.0f / 60);
      bool explanation = false;
      for (const auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip)) {
          explanation |= DrawnAscii(*window->DrawList, window->Rect()).find("HaarSO(3)reference") != std::string::npos;
        }
      }
      IM_CHECK(explanation);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "path_inspector", "semantic_branches_prefer_arcs_and_explain_point_fibers");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(WaitInspector(ctx));
      const auto help_fits = [&](const char* ref, const char* expected) {
        const auto item = ctx->ItemInfo(ref);
        if (!item.Window || !item.Window->InnerClipRect.Contains(item.RectFull)) {
          return false;
        }
        ctx->MouseMoveToPos(item.RectFull.GetCenter());
        ctx->Yield(3);
        for (const auto* tooltip : ImGui::GetCurrentContext()->Windows) {
          if (tooltip->Active && !tooltip->Hidden && (tooltip->Flags & ImGuiWindowFlags_Tooltip)) {
            return tooltip->Size.x <= gui::UiPx(400) + 2 * tooltip->WindowPadding.x + 1 &&
                   DrawnAscii(*tooltip->DrawList, tooltip->InnerRect).find(expected) != std::string::npos;
          }
        }
        return false;
      };
      IM_CHECK(help_fits("**/" ICON_FA_CIRCLE_INFO "##profile_gestures", "Clickordragontheplottoscrub"));
      ctx->ItemClick("**/bottom_view/sky/###command");
      IM_CHECK(help_fits("**/" ICON_FA_CIRCLE_INFO "##sky_map_gestures", "clickanarcorskypointtomovethecursor"));
      IM_CHECK(help_fits("info/toggle/###command", "HideTextInformation"));
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 1, 5 };
      input.law.roll = { 1, 0, 360 };
      input.ensemble.roll = { 1, 0, 360 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      const auto& curves = runtime.Model().Curves().curves;
      auto order = lumice::presenter::InspectorCurveOrder(curves);
      // The original three ordinary loci keep their order; Q^2 TIR pieces are
      // additional independently identified choices, not replacement caustics.
      order.erase(std::remove_if(order.begin(), order.end(), [&](int i) { return curves[i].tir != nullptr; }),
                  order.end());
      IM_CHECK(order.size() == 3);
      IM_CHECK(runtime.Model().Selection().arc->curve == order.front());
      IM_CHECK(InspectorText(ctx).find("Caustic arc #1") != std::string::npos);
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto combo_id = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, plot.Window->ID));
      ctx->ItemClick(combo_id);
      ctx->Yield(2);
      const auto* combo = ImGui::FindWindowByName("##Combo_00");
      IM_CHECK(combo && combo->Active);
      const auto captions = DrawnAscii(*combo->DrawList, combo->Rect());
      IM_CHECK(captions.find("Causticarc#1") < captions.find("Causticarc#2"));
      IM_CHECK(captions.find("Causticarc#2") < captions.find("Pointsingularity"));
      ctx->KeyPress(ImGuiKey_Escape);
      runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, order.back(), 0));
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      IM_CHECK(!ctx->ItemExists("**/factors/geometry/geometry/###command"));
      const auto point_plot = ctx->ItemInfo("**/profile_scrub");
      IM_CHECK(DrawnAscii(*point_plot.Window->DrawList, point_plot.Window->Rect()).find("Posefiber[rad]") !=
               std::string::npos);
      IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)), 0);
      IM_CHECK(CaptureInspector(ctx, "inspector_point_singularity.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "path_inspector", "log_clipping_caustic_parry_and_empty_reachability");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(WaitInspector(ctx));
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 1, 5, 7 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Selection().arc);
      IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);
      IM_CHECK(CaptureInspector(ctx, "inspector_parry_3157.png"));
      g_inspector.synthetic_profile = g_inspector.clip_profile = true;
      g_inspector.profile_kind = LUMICE_ANALYZE_CAUSTIC_2D;
      ctx->Yield(2);
      IM_CHECK(FactorAt(ctx, IM_COL32(210, 142, 5, 255), 3.0 / 10));
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto selected = *runtime.Model().Selection().arc;
      const auto& nodes = runtime.Model().Curves().curves[selected.curve].nodes;
      IM_CHECK(nodes.size() > 8);
      const double cross =
          nodes[2].arclength + (nodes[3].arclength - nodes[2].arclength) * std::log(3.0) / std::log(6.0);
      const double x = plot.RectFull.Min.x + plot.RectFull.GetWidth() * (cross - nodes.front().arclength) /
                                                 (nodes.back().arclength - nodes.front().arclength);
      bool edge = false, dot = false;
      const float isolated_x = plot.RectFull.Min.x + plot.RectFull.GetWidth() *
                                                         (nodes[8].arclength - nodes.front().arclength) /
                                                         (nodes.back().arclength - nodes.front().arclength);
      for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
        if (vertex.col == IM_COL32(231, 102, 36, 255)) {
          edge |= std::abs(vertex.pos.x - x) < 3 && std::abs(vertex.pos.y - plot.RectFull.Max.y) < 3;
          dot |= std::abs(vertex.pos.x - isolated_x) < 3 &&
                 std::abs(vertex.pos.y - (plot.RectFull.Min.y + plot.RectFull.GetHeight() / 10)) < 3;
        }
      }
      IM_CHECK(edge && dot);
      IM_CHECK(CaptureInspector(ctx, "inspector_exact_floor_clip.png"));
      g_inspector.clip_profile = false;
      g_inspector.pole_mode = 1;
      ctx->Yield(2);
      const auto pole_plot = ctx->ItemInfo("**/profile_scrub");
      const int middle = static_cast<int>(nodes.size() / 2);
      const float pole_x = pole_plot.RectFull.Min.x + pole_plot.RectFull.GetWidth() *
                                                          (nodes[middle].arclength - nodes.front().arclength) /
                                                          (nodes.back().arclength - nodes.front().arclength);
      auto top_ink = [&] {
        int count = 0;
        for (const auto& vertex : pole_plot.Window->DrawList->VtxBuffer) {
          if (vertex.col == IM_COL32(210, 142, 5, 255) && std::abs(vertex.pos.x - pole_x) < 4 &&
              std::abs(vertex.pos.y - pole_plot.RectFull.Min.y) < 7) {
            ++count;
          }
        }
        return count;
      };
      IM_CHECK(top_ink() > 0);
      ctx->MouseMoveToPos(ImVec2(pole_x, pole_plot.RectFull.GetCenter().y));
      ctx->Yield(3);
      std::string tooltip;
      for (const auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip)) {
          tooltip += DrawnAscii(*window->DrawList, window->Rect());
        }
      }
      IM_CHECK(tooltip.find("divergent") != std::string::npos);
      IM_CHECK(CaptureInspector(ctx, "inspector_divergent_pole.png"));
      g_inspector.pole_mode = 2;
      ctx->Yield(2);
      IM_CHECK_EQ(top_ink(), 0);
      g_inspector.pole_mode = 0;
      g_inspector.synthetic_profile = false;
      g_inspector.reach_status = 2;
      ctx->Yield(2);
      IM_CHECK(
          g_inspector.text.find("delta = 11.46 deg lies outside sampled optical deflection range [34.38, 45.84]") !=
          std::string::npos);
      IM_CHECK(g_inspector.text.find("No selectable Fiber branch") == std::string::npos);
      g_inspector.reach_status = 3;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("corridor is closed (A = 0)") != std::string::npos);
      g_inspector.reach_status = 4;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("transmittance is zero (T = 0)") != std::string::npos);
      g_inspector.reach_status = 1;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("U_P empty on sampled lattice") != std::string::npos);
      g_inspector.reach_status = 5;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("No Fiber branch found in finite search.") != std::string::npos);
      g_inspector.reach_status = 0;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("No Fiber branch found in finite search.") != std::string::npos);
      g_inspector.other_member_fiber = false;
      g_inspector.reach_status = 2;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("outside sampled optical deflection range [34.38, 45.84]") != std::string::npos);
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "path_inspector", "spectral_finite_corridor_is_single_pose_not_sky_extinction");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      auto input = fixture::InspectorPrism();
      input.shape.height = input.ensemble.height.center = 0.2;
      input.faces = { 3, 5, 7, 4 };
      input.law.roll = { 0, 44, 0 };
      input.ensemble.roll = { 0, 44, 0 };
      input.sun = { 0.5, 0, std::sqrt(0.75) };
      input.wavelength_indices = { 1.306, 1.317 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Model().Selection().arc);
      int ci = runtime.Model().Selection().arc->curve, ni = -1;
      const auto& nodes = runtime.Snapshot().profiles.at(ci).nodes;
      for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
        if (nodes[i].profile && nodes[i].profile->wavelengths.size() == 2) {
          const auto& p = *nodes[i].profile;
          if (p.wavelengths[0].valid && p.wavelengths[1].valid && p.wavelengths[0].area > 1e-5 &&
              p.wavelengths[1].area == 0) {
            ni = i;
            break;
          }
        }
      }
      IM_CHECK(ni >= 0);
      runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, ci, ni));
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      const auto text = InspectorText(ctx);
      IM_CHECK(text.find("Single-pose red/blue comparison") != std::string::npos);
      IM_CHECK(text.find("Red n=1.306: A=") != std::string::npos);
      IM_CHECK(text.find("Blue n=1.317: A=0") != std::string::npos);
      IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
      const auto ratio_vertices = [&] {
        const auto plot = ctx->ItemInfo("**/profile_scrub");
        std::vector<ImVec2> points;
        for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
          if (vertex.col == IM_COL32(120, 170, 255, 255) && plot.RectFull.Contains(vertex.pos)) {
            points.push_back(vertex.pos);
          }
        }
        return points;
      };
      const auto before = ratio_vertices();
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const ImRect right_axis(ImVec2(plot.RectFull.Max.x, plot.RectFull.Min.y - 10),
                              ImVec2(plot.RectFull.Max.x + 48, plot.RectFull.Max.y + 10));
      IM_CHECK(DrawnAscii(*plot.Window->DrawList, right_axis).find("1x") != std::string::npos);
      ctx->ItemClick("**/factors/transmission/transmission/###command");
      ctx->Yield(2);
      const auto after = ratio_vertices();
      IM_CHECK(before.size() == after.size() &&
               std::equal(before.begin(), before.end(), after.begin(),
                          [](ImVec2 a, ImVec2 b) { return a.x == b.x && a.y == b.y; }));
      IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
      IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
      IM_CHECK(CaptureInspector(ctx, "spectral_finite_corridor.png"));
      ctx->LogInfo("Finite corridor node az=%g: red A=%g blue A=%g",
                   runtime.Model().Curves().curves[ci].nodes[ni].param[0],
                   runtime.Snapshot().selected.profile->wavelengths[0].area,
                   runtime.Snapshot().selected.profile->wavelengths[1].area);
      g_inspector.runtime.reset();
      ctx->Yield(2);
    };
  }
  auto* test = IM_REGISTER_TEST(engine, "path_inspector", "native_pick_scrub_and_responsive_layout_share_one_cursor");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    IM_CHECK(runtime.Display().sky_map && !runtime.Display().tir_markers);
    IM_CHECK(!ctx->ItemExists("**/sphere_orbit"));
    IM_CHECK(!ctx->ItemExists("reference_skeleton/###selector"));
    IM_CHECK(!ctx->ItemExists("query/stop/###command"));
    IM_CHECK(std::string(ctx->ItemInfo("query/retry/###command").DebugLabel).find("Retry###command") !=
             std::string::npos);
    IM_CHECK(InspectorText(ctx).find("Follow") == std::string::npos);
    IM_CHECK(ctx->ItemExists("**/###profile_overlays"));
    ctx->ItemClick("**/###profile_overlays");
    ctx->SetRef("//$FOCUSED");
    const auto tir = ctx->ItemInfo("###tir_markers");
    IM_CHECK(tir.StatusFlags & ImGuiItemStatusFlags_Checkable);
    IM_CHECK(std::string(tir.DebugLabel).find("TIR Markers") != std::string::npos);
    ctx->KeyPress(ImGuiKey_Escape);
    ctx->SetRef("Inspector test");
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().sky_map && ctx->ItemExists("**/sphere_orbit"));
    const auto initial_revision = runtime.Revision();
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(ctx->ItemExists("**/profile_scrub"));
    IM_CHECK(ctx->ItemExists("**/crystal_orbit"));
    IM_CHECK(VerticalLegend(ctx));
    const auto* host = ImGui::FindWindowByName("Inspector test");
    IM_CHECK(host);
    IM_CHECK(DrawnAscii(*host->DrawList, host->InnerRect).find("Ready(finitesearches;inspectcoverage)") !=
             std::string::npos);
    const auto crystal_canvas = ctx->ItemInfo("**/crystal_orbit");
    const auto reset_button = ctx->ItemInfo("**/crystal_reset/reset/###command");
    IM_CHECK(reset_button.RectFull.Max.y < crystal_canvas.RectFull.Min.y);
    IM_CHECK(!ctx->ItemExists("**/crystal_zoom/in/###command"));
    IM_CHECK(!ctx->ItemExists("**/crystal_zoom/out/###command"));
    IM_CHECK(crystal_canvas.RectFull.Max.y > crystal_canvas.Window->InnerRect.Max.y - gui::UiPx(16));
    const auto rear = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.55f);
    IM_CHECK(std::any_of(
        crystal_canvas.Window->DrawList->VtxBuffer.begin(), crystal_canvas.Window->DrawList->VtxBuffer.end(),
        [&](const auto& vertex) { return vertex.col == rear && crystal_canvas.RectFull.Contains(vertex.pos); }));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide.png"));
    {
      struct RestoreScale {
        ImGuiTestContext* ctx;
        float previous = gui::g_ui_scale_multiplier;
        ~RestoreScale() {
          gui::SetUiScaleMultiplierImmediate(previous);
          InspectorFrame(ctx, 3);
        }
      } restore{ ctx };
      gui::SetUiScaleMultiplierImmediate(1.5f);
      InspectorFrame(ctx, 3);
      IM_CHECK(VerticalLegend(ctx));
      IM_CHECK(CaptureInspector(ctx, "inspector_scale150.png"));
    }
    IM_CHECK_EQ(runtime.Input().wavelength_indices.size(), 1u);
    IM_CHECK(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
    // Family1D carries an available inverse-J geometry payload drawn as a real curve.
    IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)), 0);
    IM_CHECK_EQ(ProfileInk(ctx, gui::viz::kDispersionBlue), 0);
    ctx->ItemClick("**/profile_range/full/###command");
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().full_range);
    ctx->ItemClick("**/profile_range/fit/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().full_range);
    ctx->ItemClick("**/factors/area/area/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)), 0);
    ctx->ItemClick("**/factors/area/area/###command");
    InspectorFrame(ctx);
    const auto locked = *runtime.Model().Selection().arc;
    const auto hover_plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(hover_plot.RectFull.GetCenter());
    InspectorFrame(ctx, 3);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, locked.node);
    IM_CHECK_EQ(runtime.Revision(), initial_revision);
    // BeginCombo submits a real item but no named test-engine ItemInfo hook.
    const auto branch_id = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, hover_plot.Window->ID));
    IM_CHECK(ctx->ItemInfo(branch_id).Window != nullptr);
    ctx->ItemClick(branch_id);
    InspectorFrame(ctx);
    const auto* combo = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(combo && combo->Active);
    ctx->KeyPress(ImGuiKey_Escape);
    InspectorFrame(ctx);
    IM_CHECK(!ctx->ItemExists("layout/auto/###command"));
    IM_CHECK(!ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    InspectorFrame(ctx);
    IM_CHECK(ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    InspectorFrame(ctx);

    sections.Next("controlled profile factors");
    // An independent controlled input audits the scale, not just the presence of colored ink.
    // rho=-200 stays raw; A=.1, T=.01, G=.001 share exactly the same log10 ruler.
    g_inspector.synthetic_profile = true;
    auto rgb = views::ModeEdit(Kind::kRgb, 0);
    runtime.Apply(rgb);
    InspectorFrame(ctx, 3);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)), 0);
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 1.0 / 10));
    IM_CHECK(FactorAt(ctx, IM_COL32(0, 168, 136, 255), 2.0 / 10));
    IM_CHECK(FactorAt(ctx, IM_COL32(210, 142, 5, 255), 3.0 / 10));
    IM_CHECK(GapIsEmpty(ctx));
    ctx->ItemClick("**/profile_range/full/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)), 0);
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 1.0 / 16));
    ctx->ItemClick("**/profile_range/fit/###command");
    InspectorFrame(ctx);
    g_inspector.synthetic_profile = false;
    InspectorFrame(ctx, 3);

    sections.Next("native scrub and responsive layout");
    // Profile scrub is another writer of the same native-node cursor, not a
    // second fractional sample selection. Crystal and readouts consume it next frame.
    const auto profile = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.75f, profile.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    InspectorInputSettled(ctx);
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.85f, profile.RectFull.GetCenter().y));
    InspectorInputSettled(ctx);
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
    const auto splits = runtime.Display().splits;
    const auto collapse = ctx->ItemInfo("info/toggle/###command");
    IM_CHECK(collapse.Window && collapse.Window->ClipRect.Contains(collapse.RectFull));
    ctx->ItemClick("info/toggle/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().info);
    IM_CHECK(!ctx->ItemExists("main_text_split"));
    const auto collapsed_toggle = ctx->ItemInfo("info/toggle/###command");
    IM_CHECK(std::string(collapsed_toggle.DebugLabel).find(ICON_FA_CHEVRON_LEFT) != std::string::npos);
    IM_CHECK(ctx->ItemInfo("**/profile_scrub").RectFull.GetWidth() > expanded_width);
    const auto restore = ctx->ItemInfo("**/info_restore/toggle/###command");
    IM_CHECK(restore.Window == host);
    IM_CHECK(restore.Window->ClipRect.Contains(restore.RectFull));
    IM_CHECK(std::abs(restore.RectFull.GetWidth() - gui::UiPx(20)) <= 1);
    IM_CHECK(std::abs(restore.RectFull.Max.x - host->WorkRect.Max.x) <= gui::UiPx(1));
    ctx->ItemClick("**/info_restore/toggle/###command");
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().info);
    IM_CHECK(!ctx->ItemExists("**/info_restore/toggle/###command"));
    IM_CHECK(runtime.Display().splits == splits);
    IM_CHECK(ScrubSized(ctx, ImVec2(1024, 640), 0.15f, 0.3f));
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.6f, 0.7f));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();
    IM_CHECK(CaptureInspector(ctx, "inspector_narrow.png"));
    ctx->ItemClick("**/crystal_frame/crystal/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    const auto body_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.3f, 0.5f));
    IM_CHECK(SameInk(body_mesh, MeshInk(ctx)));
    ctx->ItemClick("**/crystal_frame/world/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 0);
    IM_CHECK(!SameInk(body_mesh, MeshInk(ctx)));
    const auto world_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.55f, 0.75f));
    IM_CHECK(!SameInk(world_mesh, MeshInk(ctx)));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();

    sections.Next("crystal overlays and camera gestures");
    IM_CHECK(!runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    auto overlay = [&](const char* key) {
      const auto canvas = ctx->ItemInfo("**/crystal_orbit");
      ctx->ItemClick(ImHashStr("Overlays", 0, canvas.Window->ID));
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick((std::string("###") + key).c_str());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      InspectorFrame(ctx);
    };
    overlay("faces");
    IM_CHECK(runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    overlay("energy");
    IM_CHECK(!runtime.Display().crystal_energy);
    IM_CHECK(runtime.Display().crystal_face_labels);
    overlay("faces");
    overlay("energy");
    IM_CHECK_EQ(runtime.Revision(), revision);

    // Camera is T-session; all four drag directions follow the visible near
    // surface, not an inside-out sky camera. No gesture changes the physical cursor.
    const auto crystal = ctx->ItemInfo("**/crystal_orbit");
    auto drag_crystal = [&](ImVec2 delta) {
      const auto center = crystal.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      InspectorInputSettled(ctx);
      ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
      InspectorInputSettled(ctx);
      ctx->MouseUp(0);
      InspectorFrame(ctx);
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
    InspectorFrame(ctx);  // establish the canvas's manual wheel claim before dispatch
    const auto before_wheel = runtime.Display().camera_zoom;
    ctx->MouseWheelY(1);
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().camera_zoom < before_wheel);
    const auto zoomed = runtime.Display().camera_zoom;
    ctx->MouseWheelY(-1);
    InspectorFrame(ctx);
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
    InspectorFrame(ctx);
    ctx->MouseWheelY(1);
    ctx->MouseDoubleClick(0);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, unchanged.camera_yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, unchanged.camera_pitch);
    IM_CHECK_EQ(runtime.Display().camera_zoom, unchanged.camera_zoom);

    // Reset restores the same defaults as a fresh Inspector, not just orientation.
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    InspectorFrame(ctx);
    ctx->MouseWheelY(1);
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().camera_zoom != 1);
    ctx->ItemClick("**/crystal_reset/reset/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, 0.45);
    IM_CHECK_EQ(runtime.Display().camera_pitch, -0.35);
    IM_CHECK_EQ(runtime.Display().camera_zoom, 1);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, unchanged.sphere_zoom);
    IM_CHECK(!runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    drag_crystal(ImVec2(25, 30));
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    ctx->MouseDoubleClick(0);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, 0.45);
    IM_CHECK_EQ(runtime.Display().camera_pitch, -0.35);
    IM_CHECK_EQ(runtime.Display().camera_zoom, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);

    g_inspector.size = ImVec2(1520, 840);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide_sphere.png"));
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "fiber_handoff_scrub_cancellation_and_standalone_fiber");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    // Establish the native cursor locally; no earlier layout/camera case is required.
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.55f, 0.75f));
    const auto scrubbed = *runtime.Model().Selection().arc;
    const auto query_id = ctx->ItemInfo("query/retry/###command").ID;
    sections.Next("fiber handoff, scrub and cancellation");
    IM_CHECK(!ctx->ItemExists("**/fiber_query/expand/###command"));
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
    IM_CHECK(runtime.Snapshot().fiber_sky.has_value());
    IM_CHECK(FiberHasProfileSegments(ctx));
    // No plot click or programmatic selection may repair the first-click handoff.
    const auto fiber_selection = runtime.Model().Selection().arc;
    IM_CHECK(fiber_selection.has_value());
    const auto& focused = runtime.Model().Curves().curves[fiber_selection->curve];
    IM_CHECK(focused.layer == lumice::presenter::CurveLayer::kFiber);
    IM_CHECK(focused.fiber_branch.has_value());
    const auto& hot = runtime.Model().Curves().members[focused.member_index].fiber_info;
    IM_CHECK(hot && hot->hot_seed_admitted);
    IM_CHECK_EQ(focused.fiber_branch->component_index, hot->hot_component);
    IM_CHECK_EQ(fiber_selection->node, 0);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, fiber_selection->curve);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, fiber_selection->node);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(ProfileCursor(ctx));
    double depth = 0;
    const auto sphere_position = SpherePosition(ctx, focused.nodes[fiber_selection->node].u, depth);
    IM_CHECK(depth > 0 && SphereCursor(ctx, sphere_position));
    const auto fiber_text = InspectorText(ctx);
    IM_CHECK(fiber_text.find("Total + components / log10") != std::string::npos);
    IM_CHECK(fiber_text.find("SO(3) arclength [rad]") != std::string::npos);
    IM_CHECK(fiber_text.find("Euler pose [rad]") != std::string::npos);
    IM_CHECK(CaptureInspector(ctx, "inspector_auto_fiber.png"));
    const auto fixed_sky = *runtime.Snapshot().fiber_sky;
    const auto pose_before =
        std::array<double, 3>{ focused.nodes[0].param[0], focused.nodes[0].param[1], focused.nodes[0].param[2] };
    const auto mesh_before = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.15f, 0.65f));
    const auto fiber_scrub = *runtime.Model().Selection().arc;
    const auto& moved = runtime.Model().Curves().curves[fiber_scrub.curve].nodes[fiber_scrub.node];
    double sky_error = 0, pose_delta = 0;
    for (int j = 0; j < 3; ++j) {
      sky_error += std::pow(moved.sky[j] - fixed_sky[j], 2);
      pose_delta += std::abs(moved.param[j] - pose_before[j]);
    }
    IM_CHECK(sky_error < 1e-8 && pose_delta > 1e-3);
    IM_CHECK(runtime.Snapshot().fiber_sky == std::make_optional(fixed_sky));
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(!SameInk(mesh_before, MeshInk(ctx)));
    IM_CHECK(InspectorText(ctx) != fiber_text);
    IM_CHECK(CaptureInspector(ctx, "inspector_fiber_scrub.png"));
    const auto fiber_plot = ctx->ItemInfo("**/profile_scrub");
    const auto fiber_combo = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, fiber_plot.Window->ID));
    ctx->ItemClick(fiber_combo);
    InspectorFrame(ctx);
    const auto* fiber_popup = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(fiber_popup && fiber_popup->Active);
    const auto key = std::to_string(fiber_selection->curve);
    ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr(key.c_str(), 0, fiber_popup->ID)));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, fiber_selection->curve);
    IM_CHECK(FiberHasProfileSegments(ctx));
    IM_CHECK(ProfileInk(ctx, ImGui::GetColorU32(ImGuiCol_Text)) > 8);
    IM_CHECK(CaptureInspector(ctx, "inspector_fiber.png"));
    const auto source = runtime.Snapshot().point.traces.members.front().source;
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kArc);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, scrubbed.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(FiberHasProfileSegments(ctx));
    IM_CHECK(runtime.Snapshot().point.traces.members.front().source == source);
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.25f, 0.35f));
    const auto return_cursor = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(runtime.Busy());
    ctx->Yield();
    IM_CHECK_EQ(ctx->ItemInfo("query/retry/###command").ID, query_id);
    IM_CHECK(DestructiveCommand(ctx, "query/retry/###command", "Stop"));
    const auto cancel_cursor = runtime.Model().Selection().arc;
    const auto cancel_sky = runtime.Model().Selection().sky;
    ctx->ItemClick("query/retry/###command");
    IM_CHECK(runtime.Cancelled());
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value() == cancel_cursor.has_value());
    if (cancel_cursor) {
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, cancel_cursor->curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, cancel_cursor->node);
    }
    IM_CHECK(runtime.Model().Selection().sky == cancel_sky);
    IM_CHECK_EQ(ctx->ItemInfo("query/retry/###command").ID, query_id);
    IM_CHECK(std::string(ctx->ItemInfo("query/retry/###command").DebugLabel).find("Retry###command") !=
             std::string::npos);
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kArc);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, return_cursor.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, return_cursor.node);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, return_cursor.curve);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, return_cursor.node);
    IM_CHECK(ProfileCursor(ctx));
    const auto before_retry = runtime.Revision();
    ctx->ItemClick("query/retry/###command");
    IM_CHECK(!runtime.Cancelled() && runtime.Revision() > before_retry);
    IM_CHECK(WaitInspector(ctx));
    sections.Next("standalone fiber");
    // A 3D Random path keeps its real radial return address across independent sky Fibers.
    runtime.Open(fixture::InspectorPrism(true));
    IM_CHECK(WaitInspector(ctx));
    auto sky_point = views::ModeEdit(Kind::kSkyPoint, 0);
    sky_point.vector = { 0, 1, 0 };
    runtime.Apply(sky_point);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
    IM_CHECK(runtime.Snapshot().fiber_sky == std::make_optional(sky_point.vector));
    IM_CHECK(ctx->ItemExists("**/profile_context/arc/###command"));
    IM_CHECK(CaptureInspector(ctx, "inspector_standalone_fiber.png"));
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "collapsed_column_sun20_scrub_spectral_q2_and_so3_return");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    sections.Next("collapsed column sun20");
    CollapsedInspectorScene(ctx, sections, 1, 20, "inspector_column_sun20");
    IM_CHECK(!ctx->IsError());
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "collapsed_thin_column_sun30_q2_and_density_capture");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    sections.Next("collapsed thin column sun30");
    CollapsedInspectorScene(ctx, sections, 0.25, 30, "inspector_column_thin_sun30");
    IM_CHECK(!ctx->IsError());
    sections.Next("collapsed density and final capture");
    ctx->ItemClick("**/collapsed_density/collapsed_density/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(runtime.Snapshot().profiles.at(runtime.Model().Selection().arc->curve).collapsed_density_complete);
    IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
    IM_CHECK(CaptureInspector(ctx, "inspector_column_weighted.png"));
    // No background work or Inspector window is leaked into the next case.
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "crystal_energy_overlay_encodes_cumulative_transmission");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    IM_CHECK_EQ(runtime.Snapshot().selected.expansion->ray.contact_count, 2);
    auto zoom_out = views::ModeEdit(Kind::kZoom, 0);
    zoom_out.vector[0] = 2;
    runtime.Apply(zoom_out);  // Fit both extended rays inside the single-pane measurement canvas.
    g_inspector.synthetic_crystal = true;
    ctx->Yield(3);
    const auto revision = runtime.Revision();
    const auto entry = gui::viz::kCrystalEntry, internal = gui::viz::kCrystalInternal, exit = gui::viz::kCrystalExit;
    const double incident_width = RayStrokeWidth(ctx, entry);
    const double internal_width = RayStrokeWidth(ctx, internal);
    const double exit_width = RayStrokeWidth(ctx, exit);
    ctx->LogInfo("Energy widths: incident=%g internal=%g exit=%g", incident_width, internal_width, exit_width);
    IM_CHECK(incident_width > internal_width);
    IM_CHECK(internal_width > exit_width);
    IM_CHECK(exit_width > 0);
    IM_CHECK(CaptureInspector(ctx, "inspector_energy_encoding.png"));
    auto toggle = [&](const char* key) {
      ctx->ItemClick("**/Overlays");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick((std::string("###") + key).c_str());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      ctx->Yield(2);
    };
    toggle("energy");
    IM_CHECK(!runtime.Display().crystal_energy);
    const double uniform = RayStrokeWidth(ctx, entry);
    IM_CHECK(uniform > 0);
    IM_CHECK(std::abs(RayStrokeWidth(ctx, internal) - uniform) < 0.01);
    IM_CHECK(std::abs(RayStrokeWidth(ctx, exit) - uniform) < 0.01);
    toggle("faces");
    IM_CHECK(runtime.Display().crystal_face_labels);
    IM_CHECK(CaptureInspector(ctx, "inspector_face_tags.png"));
    g_inspector.status_mode = 1;
    ctx->Yield(2);
    const auto* host = ImGui::FindWindowByName("Inspector test");
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("Evaluatingselected-nodeexpansion") !=
             std::string::npos);
    auto canvas = ctx->ItemInfo("**/crystal_orbit");
    IM_CHECK(DrawnAscii(*canvas.Window->DrawList, canvas.RectFull).find("Evaluating") == std::string::npos);
    IM_CHECK_EQ(RayStrokeWidth(ctx, entry), 0);
    g_inspector.size = ImVec2(400, 700);
    ctx->Yield(2);
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("...") != std::string::npos);
    ctx->MouseMoveToPos(g_inspector.footer.GetCenter());
    ctx->Yield(3);
    const auto* tooltip = ImGui::FindWindowByName("##Tooltip_00");
    IM_CHECK(tooltip && tooltip->Active);
    IM_CHECK(DrawnAscii(*tooltip->DrawList, tooltip->InnerRect).find("nopreviousnode'srayisshown.") !=
             std::string::npos);
    ctx->MouseMoveToPos(ImVec2(-100, -100));
    g_inspector.size = ImVec2(1520, 840);
    g_inspector.status_mode = 2;
    ctx->Yield(2);
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("Closedcorridor:orientationonly/noray.") !=
             std::string::npos);
    canvas = ctx->ItemInfo("**/crystal_orbit");
    IM_CHECK(canvas.RectFull.Max.y < g_inspector.footer.Min.y);
    IM_CHECK(DrawnAscii(*canvas.Window->DrawList, canvas.RectFull).find("Closedcorridor") == std::string::npos);
    IM_CHECK_EQ(RayStrokeWidth(ctx, entry), 0);
    IM_CHECK(std::any_of(host->DrawList->VtxBuffer.begin(), host->DrawList->VtxBuffer.end(), [&](const auto& v) {
      return g_inspector.footer.Contains(v.pos) && v.col == ImGui::GetColorU32(gui::WarningTextColor());
    }));
    IM_CHECK(CaptureInspector(ctx, "inspector_closed_footer.png"));
    IM_CHECK_EQ(runtime.Revision(), revision);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "sphere_orbit_native_cursor_layers_and_front_back_ink");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Display().sky_map);
    ctx->ItemClick("**/bottom_view/sphere/###command");
    ctx->Yield(2);
    IM_CHECK(runtime.Snapshot().sphere != nullptr);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    const auto initial = *runtime.Model().Selection().arc;
    const auto revision = runtime.Revision();
    const auto crystal = runtime.Display();
    const auto canvas = ctx->ItemInfo("**/sphere_orbit");
    IM_CHECK(canvas.Window != nullptr);
    IM_CHECK(canvas.RectFull.Max.y > canvas.Window->InnerRect.Max.y - gui::UiPx(16));
    IM_CHECK(ctx->ItemExists("**/Overlays"));
    auto drag = [&](ImVec2 delta) {
      const auto center = canvas.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      ctx->Yield(2);
      ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
    };
    drag(ImVec2(40, 0));
    IM_CHECK(runtime.Display().sphere_yaw < 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    const auto yaw = runtime.Display().sphere_yaw;
    drag(ImVec2(-40, 0));
    IM_CHECK(runtime.Display().sphere_yaw > yaw);
    drag(ImVec2(0, 40));
    IM_CHECK(runtime.Display().sphere_pitch > 0);
    const auto pitch = runtime.Display().sphere_pitch;
    drag(ImVec2(0, -40));
    IM_CHECK(runtime.Display().sphere_pitch < pitch);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, initial.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    ctx->MouseMoveToPos(canvas.RectFull.GetCenter());
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    const auto zoom = runtime.Display().sphere_zoom;
    IM_CHECK(zoom < 1);
    IM_CHECK_EQ(runtime.Display().camera_zoom, crystal.camera_zoom);
    ctx->MouseWheelY(-1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().sphere_zoom > zoom);
    IM_CHECK(std::abs(runtime.Display().sphere_zoom - 1) < 1e-12);
    ctx->MouseMoveToPos(ctx->ItemInfo("**/crystal_orbit").RectFull.GetCenter());
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom < crystal.camera_zoom);
    IM_CHECK(std::abs(runtime.Display().sphere_zoom - 1) < 1e-12);
    drag(ImVec2(35, 25));
    // Keep the reset's first ordinary click off the trajectory. A click on a
    // native node is itself an admitted pick, before the second click resets.
    const auto reset_position = ImVec2(canvas.RectFull.Min.x + gui::UiPx(12), canvas.RectFull.Min.y + gui::UiPx(12));
    ctx->MouseMoveToPos(reset_position);
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    ctx->ItemClick("**/sphere_reset/reset/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().sphere_yaw, 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, 1);
    IM_CHECK(runtime.Display().camera_zoom < crystal.camera_zoom);
    drag(ImVec2(25, 20));
    ctx->MouseMoveToPos(reset_position);
    ctx->MouseDoubleClick(0);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().sphere_yaw, 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, 1);
    IM_CHECK_EQ(runtime.Display().camera_yaw, crystal.camera_yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, crystal.camera_pitch);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, initial.node);
    IM_CHECK_EQ(runtime.Revision(), revision);

    // Pick two well-separated native front nodes in an independently projected
    // default target frame. Real stationary release must select the second node.
    const auto& curve = runtime.Model().Curves().curves[initial.curve];
    int first = -1, second = -1;
    ImVec2 first_pos{}, second_pos{};
    for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
      double depth = 0;
      const auto position = SpherePosition(ctx, curve.nodes[i].u, depth);
      if (depth > 0.15 && first < 0) {
        first = i;
        first_pos = position;
      } else if (depth > 0.15 && std::hypot(position.x - first_pos.x, position.y - first_pos.y) > gui::UiPx(30)) {
        second = i;
        second_pos = position;
        break;
      }
    }
    IM_CHECK(first >= 0 && second >= 0);
    auto select = views::ModeEdit(Kind::kArcNode, initial.curve);
    select.node = first;
    runtime.Apply(select);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK(SphereCursor(ctx, first_pos));
    const auto profile = ctx->ItemInfo("**/profile_scrub").RectFull;
    ctx->MouseMoveToPos(ImVec2(profile.Min.x + profile.GetWidth() * .75f, profile.GetCenter().y));
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    const auto scrubbed = *runtime.Model().Selection().arc;
    IM_CHECK(scrubbed.node != first);
    double scrub_depth = 0;
    const auto scrub_position =
        SpherePosition(ctx, runtime.Model().Curves().curves[scrubbed.curve].nodes[scrubbed.node].u, scrub_depth);
    IM_CHECK(scrub_depth > 0 && SphereCursor(ctx, scrub_position));
    ctx->MouseMoveToPos(second_pos);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, second);
    IM_CHECK(SphereCursor(ctx, second_pos));
    IM_CHECK(!SphereCursor(ctx, first_pos));
    IM_CHECK(CaptureInspector(ctx, "inspector_sphere_globe.png"));
    ToggleSphereOverlay(ctx, "trajectory");
    ctx->Yield(2);
    IM_CHECK(!runtime.Display().sphere_trajectory);
    IM_CHECK(!SphereCursor(ctx, second_pos));

    // A polar target and controlled front/back primitives make clipping and
    // layer switches falsifiable without depending on the solver's scene shape.
    auto data = std::make_shared<lumice::presenter::SphereData>();
    data->default_target = data->entry_normal = { 0, 0, 1 };
    data->boundary_status = 0;
    data->corners.push_back({ data->default_target });
    const std::vector<lumice::presenter::SpherePoint> front{ { .3, 0, std::sqrt(.91) }, { 0, .3, std::sqrt(.91) } };
    auto back = front;
    for (auto& p : back) {
      p[2] = -p[2];
    }
    data->contours.push_back({ 1, front });
    lumice::presenter::SphereKink kink;
    kink.arcs.push_back({ front, { 1, 1 }, 0, { -1, -1 } });
    data->kinks.push_back(kink);
    g_inspector.sphere_override = data;
    ctx->Yield(3);
    const auto polar = ctx->ItemInfo("**/sphere_orbit");
    int polar_vertices = 0;
    bool polar_centered = true;
    for (const auto& vertex : polar.Window->DrawList->VtxBuffer) {
      if (vertex.col == views::kComparisonBlue && polar.RectFull.Contains(vertex.pos)) {
        ++polar_vertices;
        polar_centered &= std::abs(vertex.pos.x - polar.RectFull.GetCenter().x) < gui::UiPx(7) &&
                          std::abs(vertex.pos.y - polar.RectFull.GetCenter().y) < gui::UiPx(7);
      }
    }
    IM_CHECK(polar_vertices > 0 && polar_centered);
    const auto gray = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const auto orange = views::kComparisonOrange;
    const int with_contours = SphereInk(ctx, gray);
    IM_CHECK(SphereInk(ctx, orange) > 0);
    ToggleSphereOverlay(ctx, "contours");
    ctx->Yield(2);
    const int without_contours = SphereInk(ctx, gray);
    IM_CHECK(with_contours > without_contours);
    ToggleSphereOverlay(ctx, "tir");
    ctx->Yield(2);
    IM_CHECK_EQ(SphereInk(ctx, orange), 0);
    data = std::make_shared<lumice::presenter::SphereData>(*data);
    data->contours[0].points = back;
    data->kinks[0].arcs[0].points = back;
    g_inspector.sphere_override = data;
    ToggleSphereOverlay(ctx, "contours");
    ToggleSphereOverlay(ctx, "tir");
    ctx->Yield(2);
    IM_CHECK_EQ(SphereInk(ctx, gray), without_contours);
    IM_CHECK_EQ(SphereInk(ctx, orange), 0);
    // Reflecting the back-only primitives to the front adds ink at the same
    // projection; omission of either layer entirely cannot satisfy this control.
    data = std::make_shared<lumice::presenter::SphereData>(*data);
    data->contours[0].points = front;
    data->kinks[0].arcs[0].points = front;
    g_inspector.sphere_override = data;
    ctx->Yield(2);
    IM_CHECK(SphereInk(ctx, gray) > without_contours);
    IM_CHECK(SphereInk(ctx, orange) > 0);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "active_member_selector_keeps_profile_sphere_and_crystal_together");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto input = fixture::InspectorPrism();
    input.faces = { 4, 1 };
    input.symmetry = 6;
    auto& runtime = *g_inspector.runtime;
    runtime.Open(input);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Curves().members.size(), 2u);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 0);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    const auto first_sphere = runtime.Snapshot().sphere;
    const auto choose = [&](int member) {
      const auto* window = ImGui::FindWindowByName("Inspector test");
      if (!window) {
        return false;
      }
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("active_member", 0, window->ID)));
      ctx->Yield(2);
      const auto* popup = ImGui::FindWindowByName("##Combo_00");
      if (!popup || !popup->Active) {
        return false;
      }
      const auto key = std::to_string(member);
      ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr(key.c_str(), 0, popup->ID)));
      return WaitInspector(ctx);
    };
    IM_CHECK(choose(1));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 1);
    IM_CHECK(runtime.Snapshot().sphere && runtime.Snapshot().sphere != first_sphere);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    const auto selected = *runtime.Model().Selection().arc;
    IM_CHECK_EQ(runtime.Model().Curves().curves[selected.curve].member_index, 1);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, selected.curve);
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  runtime.Snapshot(),
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    IM_CHECK(views::ActiveMemberFaces(frame) == std::vector<int>({ 4, 2 }));
    IM_CHECK(choose(0));
    IM_CHECK(runtime.Snapshot().sphere == first_sphere);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 0);
  };
  auto* q2 =
      IM_REGISTER_TEST(engine, "path_inspector", "q2_optical_domain_keeps_native_cursor_across_spectral_refresh");
  q2->GuiFunc = DrawInspectorProbe;
  q2->TestFunc = [](ImGuiTestContext* ctx) {
    // User reproduction: Sun 20 degrees, Column, literal 1-3-2-5-1.
    ResetTestState();
    g_inspector = {};
    g_inspector.deterministic_waits = true;
    g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto& runtime = *g_inspector.runtime;
    auto framing_input = fixture::InspectorPrism(true);
    framing_input.shape.height = framing_input.ensemble.height.center = 2;
    framing_input.symmetry = 0;
    framing_input.faces = { 1, 3, 2, 5, 1 };
    framing_input.law.latitude = { 0, 0, 0 };
    framing_input.ensemble.zenith = { 0, 90, 0 };
    runtime.Open(framing_input);
    ctx->Yield(2);
    ctx->SetRef("Inspector test");
    IM_CHECK(WaitInspector(ctx));
    lumice::presenter::NodeSelection strongest{ -1, -1 };
    double power = 0;
    const auto& arcs = runtime.Model().Curves();
    for (int ci = 0; ci < static_cast<int>(arcs.curves.size()); ++ci) {
      const auto& arc = arcs.curves[ci];
      if (arc.kind != LUMICE_ANALYZE_COLLAPSED_2D) {
        continue;
      }
      for (int ni = 0; ni < static_cast<int>(arc.nodes.size()); ++ni) {
        LUMICE_AnalyzeCollapsedSummary summary{};
        if (LUMICE_AnalyzeGetCurveCollapsedSummary(arcs.members[arc.member_index].source.get(), arc.source_curve, ni,
                                                   &summary) == LUMICE_OK &&
            summary.integral > power) {
          strongest = { ci, ni };
          power = summary.integral;
        }
      }
    }
    IM_CHECK(strongest.curve >= 0);
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, strongest.curve, strongest.node));
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    ctx->ItemClick("**/profile_context/fiber/###command");
    ctx->Yield(2);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].kind, LUMICE_ANALYZE_SKY_FIBER);
    const auto section = runtime.Snapshot().collapsed;
    IM_CHECK(section && !section->curve.nodes.empty());
    IM_CHECK(section->profile.nodes.front().profile->main.valid);
    IM_CHECK(section->profile.nodes.back().profile->main.valid);
    IM_CHECK(section->curve.nodes.back().arclength - section->curve.nodes.front().arclength <
             2 * 3.14159265358979323846);
    IM_CHECK(ProfileCursor(ctx));
    // Real scrub + lazy spectrum refresh must leave the shared ray/u cursor on that same pose.
    const auto plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + 0.7f * plot.RectFull.GetWidth(), plot.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    ctx->Yield(2);
    ctx->MouseUp(0);
    IM_CHECK(WaitInspector(ctx));
    const auto cursor = *runtime.Model().Selection().arc;
    IM_CHECK(cursor.node >= 0);
    IM_CHECK(ProfileCursor(ctx));
    const auto q2_node = runtime.Model().Curves().curves[cursor.curve].nodes[cursor.node];
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    const auto refreshed = *runtime.Model().Selection().arc;
    const auto& refreshed_node = runtime.Model().Curves().curves[refreshed.curve].nodes[refreshed.node];
    IM_CHECK(std::equal(q2_node.pose, q2_node.pose + 9, refreshed_node.pose));
    IM_CHECK(std::equal(q2_node.u, q2_node.u + 3, refreshed_node.u));
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, refreshed.node);
    IM_CHECK(runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0);
  };
  auto* q2_branches = IM_REGISTER_TEST(engine, "path_inspector", "q2_collapsed_column_tilted_so3_branch_selector");
  q2_branches->GuiFunc = DrawInspectorProbe;
  q2_branches->TestFunc = [](ImGuiTestContext* ctx) {
    ResetTestState();
    g_inspector = {};
    g_inspector.deterministic_waits = true;
    g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto& runtime = *g_inspector.runtime;
    ctx->Yield(2);
    ctx->SetRef("Inspector test");
    // Match the spectral display carried into this scene by the cursor-refresh case.
    runtime.Apply({ Kind::kRgb, 0, 0, true });
    // A collapsed Column path can also reach this sky through tilted SO(3) branches.
    auto multi = fixture::InspectorPrism(true);
    multi.faces = { 3, 5, 7, 4 };
    multi.law.latitude = { 0, 0, 0 };
    multi.ensemble.zenith = { 0, 90, 0 };
    runtime.Open(multi);
    IM_CHECK(WaitInspector(ctx));
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, runtime.Model().Selection().arc->curve, 50));
    IM_CHECK(WaitInspector(ctx));
    const auto arc = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    const int selected = runtime.Model().Selection().arc->curve;
    IM_CHECK(runtime.Model().Curves().curves[selected].fiber_membership ==
             lumice::presenter::FiberDomainMembership::kInFamily);
    const auto fiber_plot = ctx->ItemInfo("**/profile_scrub");
    const auto branch =
        ctx->ItemInfo(ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, fiber_plot.Window->ID)));
    IM_CHECK(branch.Window && branch.Window->ClipRect.Contains(branch.RectFull));
    ctx->MouseMoveToPos(branch.RectFull.GetCenter());
    ctx->MouseClick(0);
    InspectorFrame(ctx);
    const auto* popup = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(popup && popup->Active);
    const auto listed = DrawnAscii(*popup->DrawList, popup->InnerRect);
    IM_CHECK(listed.find("Family(Q^2)") != std::string::npos);
    IM_CHECK(listed.find("Off-familySO(3)") != std::string::npos);
    int off = -1;
    for (const int i : lumice::presenter::InspectorCurveOrder(runtime.Model().Curves().curves)) {
      const auto& curve = runtime.Model().Curves().curves[i];
      if (curve.fiber_membership == lumice::presenter::FiberDomainMembership::kOffFamily &&
          lumice::presenter::InspectorCurveSelectable(curve)) {
        off = i;
        break;
      }
    }
    IM_CHECK(off >= 0);
    const auto choice = ctx->ItemInfo(ImHashStr("###choice", 0, ImHashStr(std::to_string(off).c_str(), 0, popup->ID)));
    IM_CHECK(choice.Window);
    ctx->MouseMoveToPos(choice.RectFull.GetCenter());
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, off);
    IM_CHECK(InspectorText(ctx).find("Off-family SO(3) Fiber") != std::string::npos);
    IM_CHECK(ctx->ItemInfo("**/factors/geometry/geometry/###command").Window);
    IM_CHECK(CaptureInspector(ctx, "inspector_unified_off_family.png"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, arc.node);
  };
}

}  // namespace lumice::test::analyze

void RegisterInspectorTests(ImGuiTestEngine* engine) {
  lumice::test::analyze::RegisterInspectorTests(engine);
}
