#include "analyze_test_helpers.hpp"
#include "imgui_te_internal.h"

namespace lumice::test::analyze {
void RegisterAnalyzeWorkspaceV2Tests(ImGuiTestEngine* engine) {
  for (const char* name : { "random_20m", "random_410m", "random_180deg" }) {
    auto* test = IM_REGISTER_TEST(engine, "lamp_orientation", name);
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      auto& state = gui::g_state;
      const std::string name = ctx->Test->Name;
      const bool distant = name == "random_410m";
      const bool half = name == "random_180deg";
      IM_CHECK(state.crystals[0].zenith.type == gui::AxisDistType::kUniform);
      IM_CHECK_EQ(state.crystals[0].zenith.std, 360.0f);
      if (half) {
        state.crystals[0].zenith.std = 180;
      }
      state.use_lamp = true;
      state.layers.front().entries.resize(1);
      state.lamp.distance = distant ? 409.69f : 20;
      state.lamp.altitude = distant ? 0.58f : 12;
      state.lamp.radius = 0.15f;
      state.lamp.has_z_min = true;
      state.lamp.z_min = -1.6f;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.25f;
      state.renderer.elevation = distant ? 0 : 12;
      state.renderer.azimuth = 0;
      g_probe.upload_picture = true;
      IM_CHECK(StartServer(ctx));
      ctx->ItemClick("//##TopBar/" ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      ctx->ItemClick(kWhole);
      state.analysis.list.SetBudget(0.25f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      const auto& entries = state.analysis.list.Payload()->entries;
      const auto row = std::find_if(entries.begin(), entries.end(), [](const auto& e) {
        return e.chain_len == 1 && e.chain[0].segment_len == 2 && e.chain[0].segment[0] == 3 &&
               e.chain[0].segment[1] == 5;
      });
      IM_CHECK(row != entries.end());
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(row->display).c_str());
      auto& runtime = gui::WorkspaceInspector();
      const auto settled = [&] { return WaitFor(ctx, [&] { return !runtime.Busy(); }, 30, true); };
      IM_CHECK(settled());
      IM_CHECK(!state.analysis.inspector_open);
      IM_CHECK_EQ(runtime.Model().Curves().dimension, 3);
      IM_CHECK(runtime.Model().Curves().curves.empty());
      IM_CHECK(!runtime.Snapshot().lamp);
      IM_CHECK(gui::AnalysisSelectionSummary(state).find("Fixed-tilt") == std::string::npos);
      IM_CHECK(gui::AnalysisSelectionSummary(state).find("Random") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, (name + "_single.png").c_str()));
      ctx->ItemClick("//##AnalyzePanorama/path_display/path/###command");
      IM_CHECK(settled());
      IM_CHECK(runtime.SelectedLampResult() && runtime.LampQueryResult());
      IM_CHECK(runtime.PathRaster().Valid());
      IM_CHECK(runtime.DistanceProfile());
      ctx->ItemDoubleClick(RowRef(row->display).c_str());
      IM_CHECK(settled());
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK(runtime.Capabilities().has_distance_profile);
      const auto reference = runtime.LampReferenceResult();
      IM_CHECK(reference);
      ctx->WindowMove("//Path Inspector", ImVec2(20, 480));
      ctx->WindowResize("//Path Inspector", ImVec2(940, 480));
      ctx->SetRef("//Path Inspector");
      const auto plot = ctx->ItemInfo("**/distance_brush").RectFull;
      ctx->MouseMoveToPos({ plot.Min.x + .2f * plot.GetWidth(), plot.GetCenter().y });
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos({ plot.Min.x + .6f * plot.GetWidth(), plot.GetCenter().y });
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(settled());
      IM_CHECK(runtime.LampReferenceResult() == reference);
      IM_CHECK(std::isfinite(runtime.LampSlice().upper_m));
      IM_CHECK(runtime.LampQueryResult()->Layer().Valid());
      IM_CHECK(CaptureWorkspace(ctx, (name + "_distance.png").c_str(), true));
      // Change rows while derived work is pending, then return to the selected path.
      const auto other = std::find_if(entries.begin(), entries.end(),
                                      [&](const auto& e) { return e.display != row->display && e.chain_len == 1; });
      IM_CHECK(other != entries.end());
      ctx->SetRef(kList);
      for (int i = 0; i < 3; ++i) {
        ctx->ItemClick(RowRef(other->display).c_str());
        ctx->ItemClick(RowRef(row->display).c_str());
      }
      IM_CHECK(settled());
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 3, 5 }));
      IM_CHECK_EQ(runtime.Model().Curves().dimension, 3);
      IM_CHECK(runtime.PathRaster().Valid());
      IM_CHECK(runtime.DistanceProfile());
      std::ofstream evidence(GuiTestTempPath((name + "_orientation.txt").c_str()));
      evidence << gui::AnalysisSelectionSummary(state) << '\n'
               << "dimension=" << runtime.Model().Curves().dimension << " MC=" << runtime.LampPreviewStatus()
               << " outline=" << pres::InspectorLampUnavailable(runtime.Input(), runtime.Model()) << '\n';
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "lamp_sweep", "direct_distance_gestures_keep_reference_and_update_held_frames");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      g_probe.park_inspector = false;
      g_probe.upload_picture = true;
      auto& state = gui::g_state;
      state.use_lamp = true;
      state.layers.front().entries.resize(1);
      state.lamp.distance = 20;
      state.lamp.altitude = 12;
      state.lamp.radius = 0.15f;
      state.lamp.has_z_min = true;
      state.lamp.z_min = -1.6f;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.25f;
      state.renderer.elevation = 12;
      state.renderer.azimuth = 0;
      IM_CHECK(StartServer(ctx));
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      ctx->ItemClick(kWhole);
      state.analysis.list.SetBudget(0.25f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      const auto& entries = state.analysis.list.Payload()->entries;
      const auto row = std::find_if(entries.begin(), entries.end(), [](const auto& e) {
        return e.chain_len == 1 && e.chain[0].segment_len == 2 && e.chain[0].segment[0] == 3 &&
               e.chain[0].segment[1] == 5;
      });
      IM_CHECK(row != entries.end());
      ctx->SetRef(kList);
      ctx->ItemDoubleClick(RowRef(row->display).c_str());
      auto& runtime = gui::WorkspaceInspector();
      const auto settle = [&] { return WaitForWorker(ctx, [&] { return !runtime.Busy(); }); };
      IM_CHECK(settle());
      IM_CHECK(state.analysis.inspector_open && runtime.LampReferenceResult());
      ctx->WindowMove("//Path Inspector", ImVec2(20, 480));
      ctx->WindowResize("//Path Inspector", ImVec2(940, 480));
      ctx->SetRef("//Path Inspector");
      const auto capture = runtime.SelectedLampResult();
      const auto reference = runtime.LampReferenceResult();
      std::ofstream data(GuiTestTempPath("distance_sweep.tsv"));
      data.precision(17);
      data << "phase\tlower\tupper\tinvert\tY\tpercent\tcontribution\tatlas_peak\tfixed_reference\ttexture_peak\tcurve_"
              "max\tselected_SE\tinspector_width\tinspector_height\n";
      const auto record = [&](const char* name) {
        if (!settle() || runtime.SelectedLampResult() != capture || runtime.LampReferenceResult() != reference) {
          ctx->LogInfo("%s: capture/reference identity or settlement mismatch", name);
          return false;
        }
        const auto q = runtime.LampQueryResult();
        if (!q || !q->Layer().Valid()) {
          ctx->LogInfo("%s: query not valid: %s", name, runtime.LampPreviewStatus().c_str());
          return false;
        }
        const auto exact = pres::ReduceSelectedLamp(*capture, runtime.LampSlice(), nullptr);
        if (exact.summary.selected.y != q->summary.selected.y ||
            exact.summary.selected.fraction.value != q->summary.selected.fraction.value ||
            exact.summary.selected.contribution.value != q->summary.selected.contribution.value ||
            exact.atlas.count != q->atlas.count) {
          ctx->LogInfo("%s: reduction mismatch exact=%.17g adopted=%.17g", name, exact.summary.selected.y,
                       q->summary.selected.y);
          return false;
        }
        for (std::size_t i = 0; i < q->atlas.count; ++i) {
          if (q->atlas.sky_per_sr[i] != exact.atlas.sky_per_sr[i])
            return false;
        }
        const double peak = *std::max_element(q->atlas.sky_per_sr, q->atlas.sky_per_sr + q->atlas.count);
        // Inspector polling follows the main-canvas submission; observe a fully drawn frame.
        ctx->Yield(2);
        float texture_peak = -1;
        g_frame_observer.before_swap = [&] {
          GLint previous = 0;
          glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
          glBindTexture(GL_TEXTURE_2D, gui::g_preview.PathRasterTextureForTest());
          std::vector<float> pixels(q->atlas.count);
          glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_FLOAT, pixels.data());
          texture_peak = *std::max_element(pixels.begin(), pixels.end());
          glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
        };
        ctx->Yield(2);
        g_frame_observer = {};
        const double anchor = runtime.Display().lamp_preview_auto ? peak : reference->sky_max_per_sr;
        if (std::abs(texture_peak - (anchor > 0 ? peak / anchor : 0)) > 1e-6) {
          ctx->LogInfo("%s: texture peak %.17g expected %.17g, query changed=%d, bounds %.17g %.17g", name,
                       texture_peak, anchor > 0 ? peak / anchor : 0, runtime.LampQueryResult() != q,
                       runtime.LampSlice().lower_m, runtime.LampSlice().upper_m);
          return false;
        }
        const auto* inspector = ActiveWindow("Path Inspector");
        if (!inspector) {
          return false;
        }
        data << name << '\t' << runtime.LampSlice().lower_m << '\t' << runtime.LampSlice().upper_m << '\t'
             << runtime.LampSlice().complement << '\t' << q->summary.selected.y << '\t'
             << 100 * q->summary.selected.fraction.value << '\t' << q->summary.selected.contribution.value << '\t'
             << peak << '\t' << reference->sky_max_per_sr << '\t' << texture_peak << '\t'
             << pres::LampDistancePlotMaximum(*runtime.DistanceProfile(),
                                              pres::LampDistanceMetric::kContributionPerMeter)
             << '\t' << q->summary.selected.contribution.standard_error << '\t' << inspector->Size.x << '\t'
             << inspector->Size.y << '\n';
        data.flush();
        return CaptureWorkspace(ctx, (std::string(name) + ".png").c_str(), true);
      };
      const auto point = [&](float x) {
        const auto r = ctx->ItemInfo("**/distance_brush").RectFull;
        return ImVec2(r.Min.x + x * r.GetWidth(), r.GetCenter().y);
      };
      const auto drag = [&](float from, float to, int button = ImGuiMouseButton_Left) {
        ctx->MouseMoveToPos(point(from));
        ctx->MouseDown(button);
        ctx->MouseMoveToPos(point(to));
        ctx->MouseUp(button);
        return settle();
      };
      IM_CHECK(record("sweep_01_initial"));
      ctx->MouseMoveToPos(point(0.18f));
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos(point(0.35f));
      IM_CHECK(record("sweep_02_create_held"));
      IM_CHECK(std::isfinite(runtime.LampSlice().upper_m));
      ctx->MouseMoveToPos(point(0.48f));
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(record("sweep_03_create_end"));
      const auto created = runtime.LampSlice();
      IM_CHECK(drag(0.3f, 0.4f));
      IM_CHECK(std::abs((runtime.LampSlice().upper_m - runtime.LampSlice().lower_m) -
                        (created.upper_m - created.lower_m)) < 1e-10);
      IM_CHECK(record("sweep_04_move"));
      const auto before_edge = runtime.LampSlice();
      IM_CHECK(drag(0.28f, 0.23f));
      IM_CHECK(runtime.LampSlice().lower_m < before_edge.lower_m && runtime.LampSlice().upper_m == before_edge.upper_m);
      IM_CHECK(record("sweep_05_edge"));
      ctx->ItemClick("**/Invert");
      IM_CHECK(settle());
      IM_CHECK(runtime.LampSlice().complement);
      IM_CHECK(drag(0.35f, 0.4f));
      IM_CHECK(runtime.LampSlice().complement);
      IM_CHECK(record("sweep_06_inverted_move"));
      const auto undo = runtime.LampSlice();
      ctx->MouseMoveToPos(point(0.4f));
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos(point(0.5f));
      IM_CHECK(record("sweep_07_move_held"));
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->MouseUp(ImGuiMouseButton_Left);
      IM_CHECK(settle());
      IM_CHECK(runtime.LampSlice() == undo);
      IM_CHECK(record("sweep_08_escape"));
      ctx->MouseMoveToPos(point(0.9f));
      ctx->MouseDoubleClick(ImGuiMouseButton_Left);
      IM_CHECK(settle());
      IM_CHECK(std::isinf(runtime.LampSlice().upper_m) && !runtime.LampSlice().complement);
      IM_CHECK(record("sweep_08b_reset"));
      IM_CHECK(drag(0.2f, 0.6f, ImGuiMouseButton_Right));
      ctx->ItemClick("**/Log distance");
      IM_CHECK(settle());
      const auto log_start = runtime.LampSlice();
      const auto axis = *pres::LampDistanceAxisRange(*runtime.DistanceProfile(), pres::LampDistanceScale::kLog);
      const float middle =
          static_cast<float>((std::log(std::sqrt(log_start.lower_m * log_start.upper_m)) - std::log(axis[0])) /
                             std::log(axis[1] / axis[0]));
      IM_CHECK(drag(middle, middle + 0.05f));
      IM_CHECK(std::abs(runtime.LampSlice().upper_m / runtime.LampSlice().lower_m -
                        log_start.upper_m / log_start.lower_m) < 1e-10);
      IM_CHECK(record("sweep_09_log_move"));
      ctx->ItemClick("**/Log distance");
      ctx->ItemClick("**/Reset");
      IM_CHECK(settle());
      const auto bins = runtime.DistanceProfile()->interior;
      const auto strong =
          std::max_element(bins.begin(), bins.end(), [](const auto& a, const auto& b) { return a.mass.y < b.mass.y; });
      IM_CHECK(strong != bins.end() && strong->mass.y > 0);
      const auto bounds = [&](double lower, double upper) {
        ctx->SetRef("//Path Inspector");
        const auto text = [](double value) {
          char out[64];
          std::snprintf(out, sizeof(out), "%.17g", value);
          return std::string(out);
        };
        ctx->ItemInputValue("**/distance_lower/Lower (m)", "0");
        ctx->ItemInputValue("**/distance_upper/Upper (m)", text(upper).c_str());
        ctx->ItemInputValue("**/distance_lower/Lower (m)", text(lower).c_str());
        return settle();
      };
      IM_CHECK(bounds(strong->lower_m, strong->upper_m));
      IM_CHECK(record("sweep_10_strong_fixed"));
      const auto hover_bin = [&](const pres::LampDistancePoint& bin, const char* filename) {
        const auto axis = *pres::LampDistanceAxisRange(*runtime.DistanceProfile(), pres::LampDistanceScale::kLinear);
        const auto middle = (bin.lower_m + bin.upper_m) / 2;
        ctx->MouseMoveToPos(point(static_cast<float>((middle - axis[0]) / (axis[1] - axis[0]))));
        const auto text = RenderedText(ctx);
        std::ofstream(GuiTestTempPath((std::string(filename) + ".txt").c_str())) << text;
        return text.find("SE / m " + pres::LampDistanceNumber(bin.standard_error_per_m) + " (estimate)") !=
                   std::string::npos &&
               CaptureWorkspace(ctx, filename, true);
      };
      const auto estimated = std::find_if(bins.begin(), bins.end(),
                                          [](const auto& bin) { return std::isfinite(bin.standard_error_per_m); });
      IM_CHECK(estimated != bins.end());
      IM_CHECK(hover_bin(*estimated, "sweep_10_se_hover.png"));
      const auto missing = std::find_if(bins.begin(), bins.end(),
                                        [](const auto& bin) { return !std::isfinite(bin.standard_error_per_m); });
      IM_CHECK(missing != bins.end());
      IM_CHECK(hover_bin(*missing, "sweep_10_se_unavailable.png"));
      ctx->ItemClick("**/Sampling details");
      const auto sampling = RenderedText(ctx);
      IM_CHECK(sampling.find("independent replications") != std::string::npos);
      IM_CHECK(sampling.find("Selected contribution:") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "sweep_10_sampling_details.png"));
      ctx->ItemClick("**/Sampling details");
      ctx->ItemClick("**/Invert");
      IM_CHECK(record("sweep_10b_narrow_inverted"));
      ctx->ItemClick("**/Log distance");
      IM_CHECK(record("sweep_10c_narrow_inverted_log"));
      ctx->ItemClick("**/Log distance");
      ctx->ItemClick("**/Invert");
      const auto weak = std::min_element(bins.begin(), bins.end(), [](const auto& a, const auto& b) {
        return (a.mass.y > 0 ? a.mass.y : std::numeric_limits<double>::infinity()) <
               (b.mass.y > 0 ? b.mass.y : std::numeric_limits<double>::infinity());
      });
      IM_CHECK(weak != bins.end() && weak->mass.y > 0);
      IM_CHECK(bounds(weak->lower_m, weak->upper_m));
      IM_CHECK(record("sweep_11_weak_fixed"));
      ctx->ItemClick("//##AnalyzePanorama/lamp_brightness/###selector");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/auto/###choice");
      IM_CHECK(runtime.Display().lamp_preview_auto);
      ctx->SetRef("//Path Inspector");
      IM_CHECK(record("sweep_12_weak_auto"));
      ctx->ItemClick("//##AnalyzePanorama/path_display/mc/###command");
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_mc);
      ctx->SetRef("//Path Inspector");
      IM_CHECK(record("sweep_12b_preview_only"));
      ctx->ItemClick("//##AnalyzePanorama/path_display/mc/###command");
      ctx->SetRef("//Path Inspector");
      IM_CHECK(bounds(12345.678901234567, 23456.789012345678));
      IM_CHECK(runtime.LampSlice().lower_m == 12345.678901234567);
      ctx->ItemClick("**/distance_lower/Lower (m)");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->KeyPress(ImGuiKey_Tab);
      ctx->KeyPress(ImGuiKey_Enter);
      IM_CHECK(runtime.LampSlice().lower_m == 12345.678901234567);
      IM_CHECK(runtime.LampSlice().upper_m == 23456.789012345678);
      IM_CHECK(runtime.LampQueryResult()->summary.selected.y == 0);
      IM_CHECK(record("sweep_13_zero_auto"));
      ctx->ItemClick("//##AnalyzePanorama/lamp_brightness/###selector");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/fixed/###choice");
      ctx->SetRef("//Path Inspector");
      IM_CHECK(!runtime.Display().lamp_preview_auto);
      IM_CHECK(record("sweep_13b_zero_fixed"));
      ctx->ItemClick("//##AnalyzePanorama/path_display/path/###command");
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(CaptureWorkspace(ctx, "sweep_13c_original_only.png"));
      ctx->ItemClick("//##AnalyzePanorama/path_display/path/###command");
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/Reset");
      IM_CHECK(settle());
      ctx->SetRef("//Path Inspector");
      ctx->WindowResize("//Path Inspector", ImVec2(660, 360));
      ctx->WindowMove("//Path Inspector", ImVec2(8, 580));
      ctx->Yield(3);
      const auto* host = ActiveWindow("Path Inspector");
      IM_CHECK(host && host->Size.x == 660 && host->Size.y == 360);
      IM_CHECK(host->Rect().Contains(ctx->ItemInfo("**/Reset").RectFull));
      IM_CHECK(host->Rect().Contains(ctx->ItemInfo("**/Invert").RectFull));
      IM_CHECK(record("sweep_14_small"));
      // Both edge hit zones overlap in this narrow interval; the closest edge must win.
      IM_CHECK(drag(0.35f, 0.37f, ImGuiMouseButton_Right));
      const auto narrow = runtime.LampSlice();
      IM_CHECK(drag(0.37f, 0.45f));
      IM_CHECK(runtime.LampSlice().lower_m == narrow.lower_m && runtime.LampSlice().upper_m > narrow.upper_m);
      IM_CHECK(record("sweep_14b_small_upper_edge"));
      IM_CHECK(bounds(strong->lower_m, strong->upper_m));
      IM_CHECK(record("sweep_14c_small_narrow"));
      ctx->ItemClick("**/Invert");
      IM_CHECK(record("sweep_14d_small_inverted"));
      ctx->ItemClick("**/Log distance");
      IM_CHECK(record("sweep_14e_small_log"));
      ctx->MouseMoveToPos(point(0.25f));
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos(point(0.6f));
      IM_CHECK(record("sweep_14f_small_held"));
      ctx->MouseUp(ImGuiMouseButton_Right);
      ctx->ItemClick("**/Reset");
      IM_CHECK(settle());
      IM_CHECK(std::isinf(runtime.LampSlice().upper_m) && !runtime.LampSlice().complement);
      IM_CHECK(record("sweep_14g_small_reset"));
      ctx->ItemClick("**/Log distance");
      ctx->SetRef(kList);
      const auto other = std::find_if(entries.begin(), entries.end(), [&](const auto& e) {
        return e.chain_len == 1 && e.chain[0].segment_len == 3 && e.chain[0].segment[0] == 3 &&
               e.chain[0].segment[1] == 1 && e.chain[0].segment[2] == 5;
      });
      IM_CHECK(other != entries.end());
      ctx->ItemClick(RowRef(other->display).c_str());
      IM_CHECK(settle());
      IM_CHECK(runtime.LampReferenceResult() && runtime.LampReferenceResult() != reference);
      IM_CHECK(runtime.SelectedLampResult() != capture);
      IM_CHECK(runtime.PathRaster().normalization_max == runtime.LampReferenceResult()->sky_max_per_sr);
      IM_CHECK(CaptureWorkspace(ctx, "sweep_15_other_path.png"));
    };
  }

  {
    auto* test = IM_REGISTER_TEST(engine, "sun_grazing", "unresolvable_selection_closes_live_and_captured_inspectors");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      gui::g_state.crystals[1].height = 1;
      gui::g_state.crystals[1].zenith = { gui::AxisDistType::kGauss, 90, 0 };
      gui::g_state.crystals[1].axis_preset = gui::AxisPreset::kColumn;
      auto chain = Entry("C0:3-5 -> C1:1-2", 40);
      chain.chain_len = 2;
      chain.chain[1] = Entry("unused", 0, 0, 1, { 1, 2 }).chain[0];
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 40), Entry("C0:3-6", 20, 0, 0, { 3, 6 }), chain })));
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      auto& runtime = gui::WorkspaceInspector();
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ToggleCanvasLayer(ctx, "entry_grazing");
      ToggleCanvasLayer(ctx, "exit_grazing");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().grazing && !runtime.Snapshot().grazing->incomplete);
      const auto overlay = runtime.Snapshot().grazing;
      const auto grazing_ink = [](const char* host) {
        const auto* root = ActiveWindow(host);
        int count = 0;
        for (const auto* window : ImGui::GetCurrentContext()->Windows) {
          if (root && window->Active && window->RootWindow == root) {
            count += std::count_if(
                window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                [](const auto& v) { return v.col == gui::viz::kEntryGrazing || v.col == gui::viz::kExitGrazing; });
          }
        }
        return count;
      };
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(gui::g_state.analysis.inspector_open && ActiveWindow("Path Inspector"));
      IM_CHECK(grazing_ink("Path Inspector") > 0 && grazing_ink("##AnalyzePanorama") > 0);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_before_chain_selection.png"));
      ctx->WindowMove("//Path Inspector", ImVec2(20, 110));
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(chain.display).c_str());
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(grazing_ink("##AnalyzePanorama") == 0);
      IM_CHECK(!Enabled(ctx, kInspect));
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      IM_CHECK(CaptureWorkspace(ctx, "grazing_chain_selection_closed_inspector.png"));
      ClosePopup(ctx);

      // Keep the live Inspector open through invalidation, then follow captured row changes.
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().grazing == overlay);
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(gui::g_state.analysis.inspector_open && grazing_ink("Path Inspector") > 0);
      gui::g_state.sun.altitude += 5;
      ctx->Yield(3);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(gui::g_state.analysis.inspector_open && grazing_ink("Path Inspector") > 0);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-6").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 3, 6 }));
      IM_CHECK(gui::g_state.analysis.inspector_open && runtime.Snapshot().grazing);
      IM_CHECK(grazing_ink("##AnalyzePanorama") == 0);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_live_to_stale_valid_row.png"));
      ctx->ItemClick(RowRef(chain.display).c_str());
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
      IM_CHECK(!gui::AnalysisPathPreviewActive() && grazing_ink("##AnalyzePanorama") == 0);
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(CaptureWorkspace(ctx, "grazing_live_to_stale_chain_closed.png"));

      // Explicit captured inspection remains available after closing an invalid host.
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(gui::g_state.analysis.inspector_open && ActiveWindow("Path Inspector"));
      IM_CHECK(runtime.Snapshot().grazing == overlay);
      IM_CHECK(grazing_ink("Path Inspector") > 0 && grazing_ink("##AnalyzePanorama") == 0);
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/###profile_overlays");
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(Enabled(ctx, "###entry_grazing") && Enabled(ctx, "###exit_grazing"));
      IM_CHECK(CaptureWorkspace(ctx, "grazing_valid_captured_inspector.png"));
      ClosePopup(ctx);
      ctx->ItemClick(RowRef(chain.display).c_str());
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
      IM_CHECK(!gui::AnalysisPathPreviewActive() && grazing_ink("##AnalyzePanorama") == 0);
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(CaptureWorkspace(ctx, "grazing_captured_chain_closed_inspector.png"));
      // A new explicit valid request can reopen the captured Inspector after invalidation.
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(gui::g_state.analysis.inspector_open && grazing_ink("Path Inspector") > 0);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "sun_grazing", "shared_hosts_keep_readonly_limits_and_sun_controls");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      IM_CHECK(StartServer(ctx, true));
      SeedMappedScene();
      gui::g_state.crystals[1].height = 1;
      gui::g_state.crystals[1].zenith = { gui::AxisDistType::kGauss, 90, 0 };
      gui::g_state.crystals[1].axis_preset = gui::AxisPreset::kColumn;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      g_probe.upload_picture = true;
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Display().entry_grazing && !runtime.Display().exit_grazing);
      IM_CHECK(!runtime.Snapshot().grazing);
      ctx->LogInfo("Grazing fixture: %s; members=%zu curves=%zu", runtime.Status().c_str(),
                   runtime.Model().Curves().members.size(), runtime.Model().Curves().curves.size());
      IM_CHECK_EQ(runtime.Model().Curves().members.size(), 1u);
      IM_CHECK_EQ(runtime.Model().Curves().members.front().multiplicity, 12);
      IM_CHECK(runtime.Model().Selection().arc);
      const auto selection = runtime.Model().Selection();
      const auto revision = runtime.Revision();
      const auto source = runtime.Model().Curves().members.front().source;
      bool roi_before_publication = false;
      g_frame_observer.before_swap = [&] {
        if (!roi_before_publication && runtime.Display().entry_grazing && runtime.Busy() &&
            !runtime.Snapshot().grazing) {
          // Record the pending edge. A later Busy sample could miss an already-finished worker.
          gui::g_state.analysis.list.SetConeCenter({ 0, 1, 0 }, true);
          roi_before_publication = true;
        }
      };
      ToggleCanvasLayer(ctx, "entry_grazing");
      IM_CHECK(runtime.Display().entry_grazing && !runtime.Display().exit_grazing);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      g_frame_observer = {};
      IM_CHECK(roi_before_publication);
      IM_CHECK(runtime.Snapshot().grazing && !runtime.Snapshot().grazing->incomplete);
      IM_CHECK_EQ(runtime.Snapshot().grazing->reports.size(), 1u);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_entry_only_main.png"));
      ToggleCanvasLayer(ctx, "exit_grazing");
      IM_CHECK(runtime.Display().entry_grazing && runtime.Display().exit_grazing);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Model().Selection().sky == selection.sky);
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, selection.arc->curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, selection.arc->node);
      IM_CHECK(runtime.Model().Curves().members.front().source == source);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_sun_both_main.png"));
      ctx->SetRef(kList);
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->SetRef("//Path Inspector");
      const auto menu = ctx->ItemInfo("**/###profile_overlays");
      IM_CHECK(menu.Window);
      ctx->ItemClick(menu.ID);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK((ctx->ItemInfo("###entry_grazing").StatusFlags & ImGuiItemStatusFlags_Checked) != 0);
      IM_CHECK((ctx->ItemInfo("###exit_grazing").StatusFlags & ImGuiItemStatusFlags_Checked) != 0);
      ctx->MouseMove("###exit_grazing");
      ctx->Yield(3);
      IM_CHECK(RenderedText(ctx).find("finite aperture ignored") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_inspector_overlays.png"));
      ctx->ItemClick("###exit_grazing");
      ClosePopup(ctx);
      IM_CHECK(runtime.Display().entry_grazing && !runtime.Display().exit_grazing);
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK((ctx->ItemInfo("###exit_grazing").StatusFlags & ImGuiItemStatusFlags_Checked) == 0);
      IM_CHECK((ctx->ItemInfo("###entry_grazing").StatusFlags & ImGuiItemStatusFlags_Checked) != 0);
      ctx->ItemClick("###exit_grazing");
      ClosePopup(ctx);
      IM_CHECK(runtime.Display().exit_grazing);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_inspector_sky_and_stable_profile.png"));
      const auto& details = runtime.Snapshot().selected;
      IM_CHECK(details.raw_blur && details.blur);
      IM_CHECK(details.raw_blur->sigma_major > 2 * 3.14159265358979323846);
      IM_CHECK(pres::InspectorBlurEnvelopeValid(*details.raw_blur));
      ctx->LogInfo("Grazing blur: %s", details.blur->text.c_str());
      const auto blur_text = RenderedText(ctx);
      IM_CHECK(blur_text.find("Local first-order tangent-plane sensitivity") != std::string::npos);
      IM_CHECK(blur_text.find("not a physical full-sky width") != std::string::npos);
      const auto heading = blur_text.find("Sky blur");
      IM_CHECK(heading != std::string::npos);
      IM_CHECK(blur_text.find("Sky blur", heading + 1) == std::string::npos);
      IM_CHECK(blur_text.find("major=474571.66 deg") != std::string::npos);
      IM_CHECK(blur_text.find("envelope hidden") == std::string::npos);
      const auto overlay = runtime.Snapshot().grazing;
      gui::g_state.analysis.inspector_open = false;
      ctx->Yield(3);
      // Place the Point ROI exactly on real grazing ink: the read-only layer cannot own the gesture.
      const auto sky_position = [&](const double* sky) {
        const auto canvas = ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull;
        const auto& vp = gui::g_panorama_vp;
        const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
        const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                 -static_cast<float>(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return valid ? ImVec2(canvas.Min.x + x / vp.dpi_scale_x, canvas.Min.y + y / vp.dpi_scale_y) :
                       ImVec2(-100, -100);
      };
      std::optional<ImVec2> target;
      for (const auto& report : overlay->reports) {
        for (const auto& piece : report.pieces) {
          for (const auto& node : piece->nodes) {
            const auto point = sky_position(node.geometry.sky);
            auto area = ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull;
            area.Expand(-gui::UiPx(40));
            // The disc seam has two screen images; use an interior direction for marker ownership.
            if (area.Contains(point) && std::abs(node.geometry.sky[2]) > .1) {
              target = point;
              break;
            }
          }
          if (target)
            break;
        }
        if (target)
          break;
      }
      IM_CHECK(target);
      ctx->ItemClick(kPoint);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().region == pres::AnalysisRegion::kPoint);
      ctx->MouseMoveToPos(*target);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center_valid);
      const auto roi = gui::g_state.analysis.list.Parameters().cone_center;
      ctx->MouseDown(0);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::AnalyzePointPick>());
      const auto picture = ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull;
      const float disc_x = picture.Min.x + picture.GetWidth() * (target->x < picture.GetCenter().x ? .25f : .75f);
      // Move inward within the same disc; a drag into black space has no sky direction.
      ctx->MouseMoveToPos(
          ImVec2(target->x + .15f * (disc_x - target->x), target->y + .15f * (picture.GetCenter().y - target->y)));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center != roi);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Snapshot().grazing == overlay);
      IM_CHECK(runtime.Model().Selection().sky == selection.sky);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_roi_crossing.png"));
      // A regular click on the same ink follows the existing sky/arc route, never a grazing selection.
      ctx->MouseMoveToPos(*target);
      ctx->MouseClick(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Selection().sky);
      if (runtime.Model().Selection().arc) {
        const auto& curve = runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve];
        IM_CHECK(curve.layer == pres::CurveLayer::kFiber || curve.tir || curve.kind >= 0);
      }
      IM_CHECK(runtime.Snapshot().grazing == overlay);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "sun_grazing", "unavailable_contexts_explain_and_lamp_keeps_discovery_boundary");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      ctx->MouseMove("###entry_grazing");
      ctx->Yield(3);
      IM_CHECK(RenderedText(ctx).find("Select an inspectable single-crystal path first") != std::string::npos);
      ClosePopup(ctx);
      SeedMappedScene();
      // The plate recommendation has one free axis. Both hosts must use that same eligibility.
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      ctx->MouseMove("###entry_grazing");
      ctx->Yield(3);
      IM_CHECK(RenderedText(ctx).find("exactly two free axes") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_disabled_plate.png"));
      ClosePopup(ctx);
      ctx->SetRef(kList);
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/###profile_overlays");
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      ClosePopup(ctx);
      gui::g_state.use_lamp = true;
      ctx->Yield(3);
      IM_CHECK(!ActiveWindow("Path Inspector"));
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(!runtime.Snapshot().grazing);
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      ctx->MouseMove("###exit_grazing");
      ctx->Yield(3);
      IM_CHECK(RenderedText(ctx).find("Lamp discovery has no Sun path overlays") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "grazing_disabled_lamp.png"));
      ClosePopup(ctx);
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "analysis_settlement", "stop_without_first_result_releases_run_with_no_result");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) { CheckStopWithoutPayload(ctx, false); };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analysis_settlement", "stop_read_error_releases_run_with_failed_status");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) { CheckStopWithoutPayload(ctx, true); };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analysis_settlement", "drain_and_final_read_release_actual_run_and_preserve_export");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(StartServer(ctx, true));
      auto& state = gui::g_state;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.01f;
      state.analysis.list.SetRegion(pres::AnalysisRegion::kWholeSky);
      gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 41, 10);
      IM_CHECK(gui::AdoptAnalysisSnapshot(state, Payload({ Entry("C0:3-5", 10) })));
      IM_CHECK(state.analysis.list.ApplyRead(state.analysis.list.Payload()));
      gui::PreviewSnapshot observation;
      observation.valid = true;
      observation.epoch = 41;
      observation.session_kind = LUMICE_SESSION_ANALYSIS;
      observation.lifecycle = LUMICE_LIFECYCLE_COMPLETED;
      FrameAnalysisSource source;
      source.result = Payload({ Entry("C0:3-5", 10), Entry("C0:3-6", 5, 0, 0, { 3, 6 }) }, 0, 12);
      g_probe.settlement_tick = [&] { gui::SyncAnalysisRun(state, &observation, source); };
      ctx->Yield(3);
      const char* top_run = "//##TopBar/" ICON_FA_PLAY " Run";
      IM_CHECK(!Enabled(ctx, top_run));
      IM_CHECK(!gui::DoRun(true));
      IM_CHECK(!gui::DoRun(false));
      IM_CHECK(!gui::DoContinue());
      IM_CHECK(!gui::DoAnalyze());
      const auto run_item = ctx->ItemInfo(top_run);
      ctx->MouseMoveToPos(run_item.RectFull.GetCenter());
      ctx->MouseClick(0);
      IM_CHECK(state.analysis.started);
      IM_CHECK_EQ(source.reads, 0);
      // Input remains responsive while only the consumer/final read is pending.
      ctx->SetRef(kList);
      ctx->ItemInputValue(kSearch, "3-5");
      IM_CHECK_EQ(std::string(state.analysis.search.data()), std::string("3-5"));
      ctx->ItemInputValue(kSearch, "");
      const auto csv_pending = state.analysis.list.Csv("pending");
      IM_CHECK(csv_pending.find("# run_status: Discovery running") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "settlement_pending.png"));
      source.drain = LUMICE_DrainResult{ 41, 41 };
      ctx->Yield(3);
      IM_CHECK_EQ(source.reads, 1);
      IM_CHECK(source.busy_during_read);
      IM_CHECK(Enabled(ctx, top_run));
      IM_CHECK(!state.analysis_run_in_progress);
      IM_CHECK(state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kCompleted);
      IM_CHECK(state.analysis.message.empty());
      IM_CHECK_EQ(state.analysis.list.Payload()->entries.size(), 2u);
      IM_CHECK(!state.analysis.list.Selection());
      const auto held = state.analysis.list.Payload();
      const auto csv = state.analysis.list.Csv("settled");
      IM_CHECK(csv.find("#1(3-6),") != std::string::npos);
      IM_CHECK(csv.find("# run_status: Discovery completed (list only).") != std::string::npos);
      IM_CHECK(gui::ExportAnalysisResultsCsv(GuiTestTempPath("settled.csv"), csv));
      IM_CHECK(CaptureWorkspace(ctx, "settlement_completed.png"));
      g_probe.settlement_tick = {};
      ctx->ItemClick(top_run);
      state.dirty = false;
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      IM_CHECK(Enabled(ctx, top_run));
      IM_CHECK(state.analysis.list.Payload() == held);
      IM_CHECK_EQ(state.analysis.list.Csv("settled"), csv);
      IM_CHECK(CaptureWorkspace(ctx, "settlement_replacement_render.png"));
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analysis_settlement", "failed_first_final_read_releases_actual_run_with_honest_csv");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(StartServer(ctx, true));
      auto& state = gui::g_state;
      gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 41, 10);
      gui::PreviewSnapshot observation;
      observation.valid = true;
      observation.epoch = 41;
      observation.session_kind = LUMICE_SESSION_ANALYSIS;
      observation.lifecycle = LUMICE_LIFECYCLE_COMPLETED;
      FrameAnalysisSource source;
      source.drain = LUMICE_DrainResult{ 41, 41 };
      g_probe.settlement_tick = [&] { gui::SyncAnalysisRun(state, &observation, source); };
      ctx->Yield(3);
      IM_CHECK_EQ(source.reads, 1);
      IM_CHECK(source.busy_during_read);
      IM_CHECK(Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"));
      IM_CHECK(!state.analysis_run_in_progress);
      IM_CHECK(!state.analysis.list.Payload());
      IM_CHECK(state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kFailed);
      IM_CHECK(RenderedText(ctx).find("Discovery final read failed: no result available.") != std::string::npos);
      IM_CHECK(state.analysis.list.Csv("failed").find("# run_status: Discovery final read failed") !=
               std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "settlement_failed_without_payload.png"));
      g_probe.settlement_tick = {};
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analysis_settlement", "completed_observation_keeps_actual_run_disabled");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(StartServer(ctx, true));
      auto& state = gui::g_state;
      state.analysis.list.SetRegion(pres::AnalysisRegion::kWholeSky);
      state.analysis.list.SetBudget(1, true);
      IM_CHECK(gui::DoAnalyze());
      gui::g_server_poller.Stop();
      auto snapshot = std::make_shared<gui::PreviewSnapshot>();
      snapshot->valid = true;
      snapshot->epoch = state.analysis.capture->epoch;
      snapshot->session_kind = LUMICE_SESSION_ANALYSIS;
      snapshot->lifecycle = LUMICE_LIFECYCLE_COMPLETED;
      // The producer observation is controlled; the real consumer cannot drain an
      // infinite run. This holds the completion-to-drain window across input frames.
      gui::ServerPollerTestPeer::Publish(gui::g_server_poller, snapshot);
      ctx->Yield(3);
      LUMICE_DrainResult drain{};
      IM_CHECK_EQ(LUMICE_GetDrainStatus(gui::g_server, &drain), LUMICE_OK);
      IM_CHECK_EQ(drain.current_epoch, snapshot->epoch);
      IM_CHECK(drain.drained_epoch != snapshot->epoch);
      ctx->LogInfo("[settlement] completed epoch=%llu drained=%llu busy=%d run_enabled=%d status=%s", snapshot->epoch,
                   drain.drained_epoch, state.analysis_run_in_progress, Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"),
                   state.analysis.list.RunStatusText());
      IM_CHECK(CaptureWorkspace(ctx, "completed_undrained.png"));
      IM_CHECK(state.analysis_run_in_progress);
      IM_CHECK(!Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"));
      IM_CHECK(!Enabled(ctx, "//##TopBar/" ICON_FA_FORWARD " Continue"));
      IM_CHECK(!gui::DoRun(true));
      IM_CHECK(!gui::DoRun(false));
      IM_CHECK(!gui::DoContinue());
      IM_CHECK(!gui::DoAnalyze());
      ctx->ItemClick(kStop);
      IM_CHECK(WaitFor(ctx, [] { return !gui::g_state.analysis_run_in_progress; }));
      IM_CHECK(gui::g_state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kStopped);
      // The Render presenter paints its terminal Stop state on the next frame.
      // Observe the submitted Run item as well as the settled Analyze state.
      IM_CHECK(WaitFor(ctx, [&] { return Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"); }));
      IM_CHECK(CaptureWorkspace(ctx, "settlement_stopped.png"));
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "tir_arcs_and_geometry_walls_share_real_camera_and_cursor");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      const auto inactive_revision = gui::WorkspaceInspector().Revision();
      const bool inactive_bounds = gui::WorkspaceInspector().Display().optical_bounds;
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      const char* path_keys[]{ "density",     "arcs",     "blur",           "dispersion",
                               "tir_markers", "tir_arcs", "corridor_walls", "optical_bounds" };
      const bool path_commands_disabled = std::all_of(std::begin(path_keys), std::end(path_keys), [&](const char* key) {
        return (ctx->ItemInfo((std::string("**/###") + key).c_str()).ItemFlags & ImGuiItemFlags_Disabled) != 0;
      });
      IM_CHECK(path_commands_disabled);
      IM_CHECK((ctx->ItemInfo("**/###mc").ItemFlags & ImGuiItemFlags_Disabled) == 0);
      const auto disabled_bounds = ctx->ItemInfo("**/###optical_bounds").RectFull;
      ctx->MouseMoveToPos(disabled_bounds.GetCenter());
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), inactive_revision);
      IM_CHECK(gui::WorkspaceInspector().Display().optical_bounds == inactive_bounds);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(CaptureWorkspace(ctx, "shared_overlays_inactive_path.png"));
      ClosePopup(ctx);
      SeedMappedScene();
      auto& crystal = gui::g_state.crystals[1];
      crystal.height = 1;
      crystal.zenith = { gui::AxisDistType::kGauss, 90, 0.1f };
      crystal.roll = { gui::AxisDistType::kUniform, 0, 360 };
      crystal.axis_preset = gui::AxisPreset::kColumn;
      gui::g_state.sun.altitude = 20;
      gui::g_state.analysis.list.SetReadSymmetry(0);
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5-1-7", 80, 0, 0, { 3, 5, 1, 7 }) })));
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-5-1-7").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().LayerVisible(pres::CurveLayer::kTir));
      IM_CHECK(!runtime.Display().corridor_walls);
      ToggleCanvasLayer(ctx, "mc");
      ToggleCanvasLayer(ctx, "density");
      ToggleCanvasLayer(ctx, "tir_arcs");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(CaptureWorkspace(ctx, "tir_column_density_only.png"));
      ToggleCanvasLayer(ctx, "tir_arcs");
      IM_CHECK(CaptureWorkspace(ctx, "tir_column_density_and_arcs.png"));
      ToggleCanvasLayer(ctx, "corridor_walls");
      IM_CHECK(CaptureWorkspace(ctx, "tir_column_density_arcs_walls.png"));
      auto sky_position = [&](const double* sky) {
        const auto canvas = ctx->ItemInfo("//##AnalyzePanorama/mc_picture");
        const auto& vp = gui::g_panorama_vp;
        const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
        const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                 -static_cast<float>(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return valid ? ImVec2(canvas.RectFull.Min.x + x / vp.dpi_scale_x, canvas.RectFull.Min.y + y / vp.dpi_scale_y) :
                       ImVec2(-100, -100);
      };
      auto pick_face = [&](int face) {
        const auto curves = runtime.Model().Curves().curves;
        for (const auto& c : curves) {
          if (!c.tir || c.tir->arc.face != face) {
            continue;
          }
          for (size_t n = 1; n < c.nodes.size(); n += 3) {
            const auto p = sky_position(c.nodes[n].sky);
            const auto canvas = ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull;
            if (!canvas.Contains(p)) {
              continue;
            }
            ctx->MouseMoveToPos(p);
            ctx->Yield(2);
            if (RenderedText(ctx).find("TIR Arc / Step") == std::string::npos) {
              continue;
            }
            ctx->MouseClick(0);
            if (!WaitForWorker(ctx, [&] { return !runtime.Busy(); })) {
              return false;
            }
            const auto selected = runtime.Model().Selection().arc;
            if (selected && runtime.Model().Curves().curves[selected->curve].tir &&
                runtime.Model().Curves().curves[selected->curve].tir->arc.face == face) {
              return true;
            }
          }
        }
        return false;
      };
      IM_CHECK(pick_face(5));
      const auto saved = *runtime.Model().Selection().arc;
      ToggleCanvasLayer(ctx, "corridor_walls");
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, saved.curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, saved.node);
      ToggleCanvasLayer(ctx, "corridor_walls");
      IM_CHECK(pick_face(1));
      IM_CHECK_EQ(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].tir->arc.step, 2);
      const auto f1_cursor = *runtime.Model().Selection().arc;
      const auto hidden_position =
          sky_position(runtime.Model().Curves().curves[f1_cursor.curve].nodes[f1_cursor.node].sky);
      ToggleCanvasLayer(ctx, "tir_arcs");
      IM_CHECK(runtime.Model().Selection().arc.has_value());
      IM_CHECK(!runtime.Model().LayerVisible(pres::CurveLayer::kTir));
      ctx->MouseMoveToPos(hidden_position);
      ctx->MouseClick(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const auto hidden_pick = runtime.Model().Selection().arc;
      IM_CHECK(!hidden_pick || !runtime.Model().Curves().curves[hidden_pick->curve].tir);
      ToggleCanvasLayer(ctx, "tir_arcs");
      IM_CHECK(pick_face(1));
      ctx->SetRef(kList);
      ctx->ItemClick(kInspect);
      ctx->Yield(3);
      ctx->SetRef("//Path Inspector");
      const auto explicit_cursor = *runtime.Model().Selection().arc;
      const auto revision = runtime.Revision();
      const auto source = runtime.Model().Curves().members.front().source;
      IM_CHECK(CaptureWorkspace(ctx, "shared_overlays_before_cycle.png"));
      // Drive both product surfaces. Each popup must reflect the other surface's edit.
      auto cross_view_cycle = [&](const char* key, bool before) {
        ToggleCanvasLayer(ctx, key);
        if (ctx->IsError() || !WaitForWorker(ctx, [&] { return !runtime.Busy(); })) {
          return false;
        }
        ctx->SetRef("//Path Inspector");
        ctx->ItemClick("**/###profile_overlays");
        ctx->SetRef("//$FOCUSED");
        const auto item = ctx->ItemInfo((std::string("###") + key).c_str());
        const bool reflected = ((item.StatusFlags & ImGuiItemStatusFlags_Checked) != 0) == !before;
        ctx->ItemClick((std::string("###") + key).c_str());
        ClosePopup(ctx);
        if (ctx->IsError() || !WaitForWorker(ctx, [&] { return !runtime.Busy(); })) {
          return false;
        }
        ctx->ItemClick(kLayers);
        ctx->SetRef("//$FOCUSED");
        const auto main_item = ctx->ItemInfo((std::string("**/###") + key).c_str());
        const bool restored = ((main_item.StatusFlags & ImGuiItemStatusFlags_Checked) != 0) == before;
        ClosePopup(ctx);
        ctx->SetRef("//Path Inspector");
        return reflected && restored && !ctx->IsError();
      };
      IM_CHECK(cross_view_cycle("tir_markers", runtime.Display().tir_markers));
      IM_CHECK(cross_view_cycle("tir_arcs", runtime.Model().LayerVisible(pres::CurveLayer::kTir)));
      IM_CHECK(cross_view_cycle("corridor_walls", runtime.Display().corridor_walls));
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, explicit_cursor.curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, explicit_cursor.node);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Model().Curves().members.front().source == source);
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(CaptureWorkspace(ctx, "shared_overlays_cross_view.png"));
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + .3f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + .6f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, runtime.Model().Selection().arc->node);
      IM_CHECK(RenderedText(ctx).find("Local sheet rho*A*T/|J|") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "tir_column_selected_inspector.png"));
      ctx->ItemClick("**/bottom_view/sphere/###command");
      ctx->Yield(3);
      IM_CHECK(CaptureWorkspace(ctx, "tir_column_selected_usphere.png"));
      gui::g_state.analysis.inspector_open = false;
      ctx->Yield(3);
      // A wall-only click uses the same empty-sky route as before; the wall has no hit.
      auto wall_only = [&] {
        for (const auto& trace : runtime.Model().Curves().boundaries) {
          for (const auto& piece : trace.pieces) {
            if (piece->arc.kind != LUMICE_ANALYZE_CORRIDOR_WALL) {
              continue;
            }
            for (size_t n = 1; n < piece->nodes.size(); n += 7) {
              const auto p = sky_position(piece->nodes[n].geometry.sky);
              if (!ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull.Contains(p)) {
                continue;
              }
              ctx->MouseMoveToPos(p);
              ctx->Yield(2);
              const auto text = RenderedText(ctx);
              if (text.find("Corridor Wall / geometry only") == std::string::npos ||
                  text.find("TIR Arc / Step") != std::string::npos) {
                continue;
              }
              ctx->MouseClick(0);
              return WaitForWorker(ctx, [&] { return !runtime.Busy(); }) &&
                     runtime.Display().profile == gui::InspectorProfile::kFiber;
            }
          }
        }
        return false;
      };
      IM_CHECK(wall_only());
      runtime.Apply({ gui::InspectorEdit::Kind::kProfile, 0 });
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Selection().arc &&
               runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].tir);
      const auto old_source = runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].tir->source;
      auto variant = [&](bool lowitz) {
        auto& current = gui::g_state.crystals[1];
        current.height = lowitz ? 1.f : .3f;
        current.zenith = lowitz ? gui::AxisDist{ gui::AxisDistType::kUniform, 90, 360 } :
                                  gui::AxisDist{ gui::AxisDistType::kGauss, 90, .1f };
        current.roll = lowitz ? gui::AxisDist{ gui::AxisDistType::kGauss, 0, .1f } :
                                gui::AxisDist{ gui::AxisDistType::kUniform, 0, 360 };
        current.axis_preset = lowitz ? gui::AxisPreset::kLowitz : gui::AxisPreset::kColumn;
        gui::g_state.sun.altitude = lowitz ? 35 : 20;
        if (!InstallPayload(ctx, Payload({ Entry("C0:3-5-1-7", 80, 0, 0, { 3, 5, 1, 7 }) }, 0, lowitz ? 15 : 14))) {
          return false;
        }
        ctx->SetRef(kList);
        ctx->ItemClick(RowRef("C0:3-5-1-7").c_str());
        if (!WaitForWorker(ctx, [&] { return !runtime.Busy(); })) {
          return false;
        }
        if (gui::AnalyzeMainCanvasLayers().show_mc) {
          ToggleCanvasLayer(ctx, "mc");
        }
        if (!gui::AnalyzeMainCanvasLayers().show_path_density) {
          ToggleCanvasLayer(ctx, "density");
        }
        if (!WaitForWorker(ctx, [&] { return !runtime.Busy(); })) {
          return false;
        }
        for (const auto& trace : runtime.Model().Curves().boundaries) {
          ctx->LogInfo("TIR trial %s: status=%d pieces=%d unresolved=%d",
                       lowitz ? "Lowitz sun35 h1" : "Column sun20 h0.3", trace.info.status, trace.info.piece_count,
                       trace.info.coverage.unresolved_cells);
          if (!trace.pieces.empty() && trace.pieces[0]->source == old_source) {
            return false;
          }
        }
        int face = -1;
        for (const auto& curve : runtime.Model().Curves().curves) {
          if (curve.tir) {
            face = curve.tir->arc.face;
            break;
          }
        }
        if (face >= 0 && !pick_face(face)) {
          return false;
        }
        return CaptureWorkspace(ctx, lowitz ? "tir_lowitz_sun35.png" : "tir_column_height03.png");
      };
      IM_CHECK(variant(false));
      IM_CHECK(variant(true));
    };
  }

  {
    auto* t =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "crystal_layers_keep_a_bounded_independent_scroll_region");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const WorkspaceCleanup cleanup(ctx);
      StartWorkspace(ctx);
      auto* scroll = CrystalScroll();
      IM_CHECK(scroll != nullptr);
      IM_CHECK_LT(scroll->Size.y, gui::UiPx(252));
      IM_CHECK(DrawnAscii(*scroll->DrawList).find("Layer1") != std::string::npos);
      auto presenter = gui::EntryEditorPresenter(gui::g_state, gui::g_state);
      const auto first = gui::g_state.layers[0].entries[0].id;
      const auto second = presenter.AddEntry(gui::g_state.layers[0].id);
      presenter.LinkEntry(second, first);
      gui::g_state.layers[0].probability = .5f;
      for (int i = 0; i < 4; ++i) {
        presenter.AddEntry(gui::g_state.layers[0].id);
      }
      const auto& entries = gui::g_state.layers[0].entries;
      presenter.LinkEntry(entries[3].id, entries[2].id);
      gui::g_state.active_entry.reset();
      ctx->MouseMoveToPos({ 0, 0 });
      ctx->Yield(4);
      const auto has_ink = [&](ImU32 color) {
        return std::any_of(scroll->DrawList->VtxBuffer.begin(), scroll->DrawList->VtxBuffer.end(),
                           [&](const auto& v) { return v.col == color; });
      };
      IM_CHECK(has_ink(ImGui::GetColorU32(gui::GroupSwatchColor(1))));
      IM_CHECK(has_ink(ImGui::GetColorU32(gui::GroupSwatchColor(2))));
      presenter.Select(first);
      ctx->Yield(3);
      IM_CHECK(has_ink(ImGui::GetColorU32(gui::AccentColor(.75f))));
      IM_CHECK(has_ink(ImGui::GetColorU32(gui::AccentColor(.50f))));
      IM_CHECK_EQ(scroll->Size.y, gui::UiPx(252));
      IM_CHECK_GT(scroll->ScrollMax.y, 0);
      IM_CHECK(DrawnAscii(*scroll->DrawList).find("Layer1Prob0.50") != std::string::npos);
      IM_CHECK(DrawnAscii(*scroll->DrawList).find("Weight") != std::string::npos);
      const auto* parent = ctx->GetWindowByRef(kLeft);
      IM_CHECK(parent != nullptr);
      const float parent_scroll = parent->Scroll.y;
      ctx->MouseMoveToPos(ImVec2(scroll->Pos.x + scroll->Size.x * .5f, scroll->Pos.y + scroll->Size.y * .7f));
      ctx->MouseWheelY(-5);
      ctx->Yield(4);
      IM_CHECK_GT(scroll->Scroll.y, 0);
      IM_CHECK_EQ(parent->Scroll.y, parent_scroll);
    };
  }
  {
    auto* t =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "compact_crystal_card_selects_and_submits_its_thumbnail");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const WorkspaceCleanup cleanup(ctx);
      const ScopedPopups popups(ctx);
      StartWorkspace(ctx);
      const auto id = gui::EntryEditorPresenter(gui::g_state, gui::g_state).AddEntry(gui::g_state.layers[0].id);
      gui::g_thumbnail_cache.OnLayerStructureChanged();
      ctx->Yield(12);
      const int crystal_id = gui::g_state.Find(id)->crystal_id;
      const auto texture = gui::g_thumbnail_cache.GetTexture(crystal_id);
      IM_CHECK_NE(texture, 0u);
      const auto ref = SceneCardRef(0, 1);
      ctx->ItemClick(ref.c_str());
      ctx->Yield(4);
      IM_CHECK(gui::g_state.active_entry == id);
      IM_CHECK(gui::IsEditModalOpen());
      bool submitted = false;
      const auto* window = CrystalScroll();
      IM_CHECK(window != nullptr);
      for (const auto& command : window->DrawList->CmdBuffer) {
        submitted |= command.GetTexID() == static_cast<ImTextureID>(texture) && command.ElemCount > 0;
      }
      IM_CHECK(submitted);
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "point_default_dropdown_first_frame_and_clear_busy_path");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      IM_CHECK(StartServer(ctx, /*completed_picture=*/true));
      const auto& parameters = gui::g_state.analysis.list.Parameters();
      IM_CHECK(parameters.region == pres::AnalysisRegion::kPoint);
      IM_CHECK(parameters.cone_center_valid && Enabled(ctx, kRun));
      IM_CHECK(std::abs(std::hypot(parameters.cone_center[0],
                                   std::hypot(parameters.cone_center[1], parameters.cone_center[2])) -
                        1) < 1e-5);
      IM_CHECK(CaretVisible(ctx, kOptions) && CaretVisible(ctx, kLayers));
      std::vector<ImVec2> sizes, positions;
      g_frame_observer.before_swap = [&] {
        for (auto* window : ImGui::GetCurrentContext()->Windows) {
          if (window->Active && !window->Hidden && (window->Flags & ImGuiWindowFlags_Popup)) {
            sizes.push_back(window->Size);
            positions.push_back(window->Pos);
          }
        }
      };
      const auto trigger = ctx->ItemInfo(kOptions).RectFull;
      OpenOptions(ctx);
      ctx->Yield(4);
      g_frame_observer = {};
      IM_CHECK(sizes.size() >= 2);
      IM_CHECK(std::abs(sizes.front().y - sizes.back().y) <= 2);
      IM_CHECK(std::abs(sizes.front().x - sizes.back().x) <= 2);
      IM_CHECK(std::abs(positions.front().x - trigger.Min.x) <= 1);
      IM_CHECK(std::abs(positions.front().y - trigger.Max.y) <= 1);
      IM_CHECK(sizes.front().y < gui::UiPx(250));
      IM_CHECK(FullyVisible(ctx, "**/##Radius_input"));
      ClosePopup(ctx);
      SeedMappedScene();
      gui::g_state.crystals[1].zenith.std = 0.1f;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      g_probe.upload_picture = true;
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Snapshot().sphere);
      const auto clear_id = ctx->ItemInfo(kClear).ID;
      IM_CHECK(std::string(ctx->ItemInfo(kClear).DebugLabel).find("Clear###command") != std::string::npos);
      const auto selection = gui::g_state.analysis.list.Selection();
      ctx->SetRef("//##AnalyzePanorama");
      const auto canvas = ctx->ItemInfo("mc_picture").RectFull;
      const auto mouse = ImVec2(canvas.Min.x + gui::UiPx(45), canvas.Min.y + gui::UiPx(45));
      ctx->MouseMoveToPos(mouse);
      bool cursor_busy = false, corner_busy = false;
      g_frame_observer.before_swap = [&] {
        if (runtime.MainViewBusy()) {
          const auto* ink = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
          const ImRect cursor_rect(ImVec2(mouse.x + gui::UiPx(12), mouse.y + gui::UiPx(12)),
                                   ImVec2(mouse.x + gui::UiPx(28), mouse.y + gui::UiPx(28)));
          cursor_busy |= std::any_of(ink->VtxBuffer.begin(), ink->VtxBuffer.end(),
                                     [&](const auto& v) { return cursor_rect.Contains(v.pos); });
          const auto* host = ActiveWindow("##AnalyzePanorama");
          const ImRect pill(ImVec2(canvas.Max.x - gui::UiPx(140), canvas.Min.y + gui::UiPx(5)),
                            ImVec2(canvas.Max.x - gui::UiPx(5), canvas.Min.y + gui::UiPx(35)));
          corner_busy |= std::any_of(host->DrawList->VtxBuffer.begin(), host->DrawList->VtxBuffer.end(),
                                     [&](const auto& v) { return pill.Contains(v.pos); });
        }
      };
      runtime.SetBandSumEnabled(true);
      IM_CHECK(WaitFor(ctx, [&] { return cursor_busy && corner_busy; }));
      g_frame_observer = {};
      ctx->SetRef(kList);
      const auto stop = ctx->ItemInfo(kClear);
      IM_CHECK_EQ(stop.ID, clear_id);
      IM_CHECK(std::string(stop.DebugLabel).find("Stop###command") != std::string::npos);
      IM_CHECK(ButtonFill(ctx, kClear, true));
      IM_CHECK(!ButtonFill(ctx, kInspect, true) && !ButtonFill(ctx, kExclude, true));
      ctx->ItemClick(kClear);
      ctx->Yield(2);
      IM_CHECK(runtime.Cancelled() && !runtime.MainViewBusy());
      IM_CHECK(gui::g_state.analysis.list.Selection() == selection);
      IM_CHECK(gui::AnalysisPathPreviewActive());
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo(kClear).ID, clear_id);
      IM_CHECK(std::string(ctx->ItemInfo(kClear).DebugLabel).find("Clear###command") != std::string::npos);
      IM_CHECK(ButtonFill(ctx, kClear, false) && !ButtonFill(ctx, kClear, true));
      ctx->ItemClick(kClear);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.analysis.list.Selection());
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(!runtime.Snapshot().sphere);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().sphere);
      ctx->SetRef(kList);
      ctx->ItemClick("analysis_actions/clear/###command");
      ctx->Yield(2);
      IM_CHECK(!ActiveWindow("Path Inspector"));
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "column_point_image_hover_explains_rank_two_singularity");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& crystal = gui::g_state.crystals[1];
      crystal.height = 1;
      crystal.zenith = { gui::AxisDistType::kGauss, 90, 0.1f };
      crystal.axis_preset = gui::AxisPreset::kColumn;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5-1-7", 100, 0, 0, { 3, 5, 1, 7 }) })));
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-5-1-7").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK_EQ(runtime.Model().Curves().dimension, 2);
      IM_CHECK(!runtime.Model().Curves().curves.empty());
      ToggleCanvasLayer(ctx, "dispersion");
      const auto canvas = ctx->ItemInfo("//##AnalyzePanorama/mc_picture").RectFull;
      const auto& vp = gui::g_panorama_vp;
      const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
      std::optional<ImVec2> glyph;
      for (const auto& curve : runtime.Model().Curves().curves) {
        for (const auto& node : curve.nodes) {
          const float direction[]{ -static_cast<float>(node.sky[0]), -static_cast<float>(node.sky[1]),
                                   -static_cast<float>(node.sky[2]) };
          float x = 0, y = 0;
          int valid = 0;
          LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
          const ImVec2 point(canvas.Min.x + x / vp.dpi_scale_x, canvas.Min.y + y / vp.dpi_scale_y);
          if (valid && canvas.Contains(point)) {
            glyph = point;
            break;
          }
        }
        if (glyph) {
          break;
        }
      }
      IM_CHECK(glyph);
      ctx->MouseMoveToPos(*glyph);
      const auto text = RenderedText(ctx);
      ctx->LogInfo("Point-image tooltip: %s", text.c_str());
      IM_CHECK(text.find("3-5-1-7 /") != std::string::npos);
      IM_CHECK(text.find("2D image (point-image singularity only; no 1D fold caustic)") != std::string::npos);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "spectral_column_events_link_profile_sky_and_sphere");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      // This case exercises spectral ink and u-Sphere; the default Sky Map case owns density.
      gui::WorkspaceInspector().Apply({ gui::InspectorEdit::Kind::kSkyMap });
      SeedMappedScene();
      auto& crystal = gui::g_state.crystals[1];
      crystal.height = 1;
      crystal.zenith = { gui::AxisDistType::kGauss, 90, 0.1f };
      crystal.roll = { gui::AxisDistType::kUniform, 0, 360 };
      crystal.axis_preset = gui::AxisPreset::kColumn;
      gui::g_state.analysis.list.SetReadSymmetry(7);
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-1-6", 80, 0, 0, { 3, 1, 6 }) })));
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-1-6").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Display().rgb_transmission && !runtime.Display().tir_markers);
      ToggleCanvasLayer(ctx, "tir_markers");
      IM_CHECK(runtime.Display().tir_markers && !runtime.Display().rgb_transmission);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick(kInspect);
      ctx->Yield(3);
      ctx->SetRef("//Path Inspector");
      IM_CHECK(CaptureWorkspace(ctx, "sun_spectral_before_ratio.png"));
      ctx->LogInfo("spectral selected curve=%d profile=%d",
                   runtime.Model().Selection().arc ? runtime.Model().Selection().arc->curve : -1,
                   static_cast<int>(runtime.Display().profile));
      ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->Yield(2);
      IM_CHECK(runtime.Display().rgb_transmission);
      IM_CHECK(runtime.Model().Selection().arc);
      const int ci = runtime.Model().Selection().arc->curve;
      const auto& profile = runtime.Snapshot().profiles.at(ci);
      IM_CHECK_EQ(profile.error, LUMICE_OK);
      IM_CHECK_EQ(profile.spectral_error, LUMICE_OK);
      IM_CHECK(!profile.spectral_stopped);
      IM_CHECK_EQ(profile.spectral_events.size(), 4u);
      bool roots_confirmed = true;
      for (const auto& root : profile.spectral_events) {
        const double sc = runtime.Input().sun[0] * root.node.pose[2] + runtime.Input().sun[2] * root.node.pose[8];
        roots_confirmed &= root.face_id == 1 && root.attribution == 1 &&
                           std::abs(1 - root.refractive_index * root.refractive_index + sc * sc) < 2e-10;
        ctx->LogInfo("Face %d wave %d n=%.9g s=%.12g az=%.12g direction=%d attribution=%d", root.face_id,
                     root.wavelength_index, root.refractive_index, root.node.arclength, root.node.param[0],
                     root.transition_direction, root.attribution);
      }
      IM_CHECK(roots_confirmed);
      IM_CHECK_EQ(profile.spectral_integrals.size(), profile.nodes.size());
      IM_CHECK(runtime.Snapshot().sphere && runtime.Snapshot().sphere->wavelength_kinks.size() == 2);
      const auto e = profile.spectral_events.front();
      IM_CHECK_EQ(e.face_id, 1);
      IM_CHECK_EQ(e.attribution, 1);
      const double sc = runtime.Input().sun[0] * e.node.pose[2] + runtime.Input().sun[2] * e.node.pose[8];
      IM_CHECK(std::abs(1 - e.refractive_index * e.refractive_index + sc * sc) < 2e-10);
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      IM_CHECK(plot.Window && plot.Window->ClipRect.Contains(plot.RectFull));
      const auto& curve = runtime.Model().Curves().curves[ci];
      const double fraction = (e.node.arclength - curve.nodes.front().arclength) /
                              (curve.nodes.back().arclength - curve.nodes.front().arclength);
      ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + fraction * plot.RectFull.GetWidth(),
                                 plot.RectFull.Min.y + gui::UiPx(7 + 12 * e.wavelength_index)));
      ctx->Yield(3);
      IM_CHECK_EQ(runtime.Display().hovered_event, 0);
      IM_CHECK(runtime.Display().active_event < 0);
      ctx->MouseClick(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      ctx->Yield(3);
      IM_CHECK_EQ(runtime.Display().active_event, 0);
      IM_CHECK_EQ(runtime.Display().hovered_event, -1);
      IM_CHECK(RenderedText(ctx).find("shared fiber (numerical)") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "spectral_column_profile_sphere.png"));
      // The actual main-picture ink must encircle the API's exact event sky, not the nearest native node.
      gui::g_state.analysis.inspector_open = false;
      ctx->Yield(3);
      const auto canvas = ctx->ItemInfo("//##AnalyzePanorama/mc_picture");
      const auto& vp = gui::g_panorama_vp;
      const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
      const float direction[]{ -static_cast<float>(e.node.sky[0]), -static_cast<float>(e.node.sky[1]),
                               -static_cast<float>(e.node.sky[2]) };
      float x = 0, y = 0;
      int valid = 0;
      IM_CHECK_EQ(LUMICE_ProjectDirection(&view, direction, &x, &y, &valid), LUMICE_OK);
      IM_CHECK(valid && canvas.Window);
      const ImVec2 center(canvas.RectFull.Min.x + x / vp.dpi_scale_x, canvas.RectFull.Min.y + y / vp.dpi_scale_y);
      int ring_vertices = 0;
      const auto color = e.wavelength_index == 0 ? gui::viz::kDispersionRed : gui::viz::kDispersionBlue;
      for (const auto& v : canvas.Window->DrawList->VtxBuffer) {
        const double radius = std::hypot(v.pos.x - center.x, v.pos.y - center.y);
        ring_vertices += v.col == color && std::abs(radius - gui::UiPx(9)) < gui::UiPx(2);
      }
      IM_CHECK(ring_vertices > 8);
      ctx->MouseMoveToPos(center);
      const auto event_help = RenderedText(ctx);
      IM_CHECK(event_help.find("TIR onset / Face F1") != std::string::npos);
      IM_CHECK(event_help.find("n=1.307") != std::string::npos);
      IM_CHECK(event_help.find("TIR -> Partial") != std::string::npos ||
               event_help.find("Partial -> TIR") != std::string::npos);
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      IM_CHECK(CaptureWorkspace(ctx, "spectral_column_exact_sky.png"));
      gui::g_state.analysis.inspector_open = true;
      ctx->Yield(3);
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/profile_context/fiber/###command");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->Yield(2);
      IM_CHECK(runtime.Snapshot().collapsed && runtime.Snapshot().collapsed->wavelength_integrals.size() == 2);
      const int fiber = runtime.Model().Selection().arc->curve;
      IM_CHECK_EQ(runtime.Model().Curves().curves[fiber].kind, LUMICE_ANALYZE_SKY_FIBER);
      IM_CHECK(runtime.Snapshot().profiles.at(fiber).spectral_requested);
      IM_CHECK(RenderedText(ctx).find("1/J") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "spectral_unified_fiber.png"));
      ctx->ItemClick("**/profile_context/arc/###command");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK_EQ(runtime.Display().active_event, -1);
      ToggleCanvasLayer(ctx, "tir_markers");
      IM_CHECK(!runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "spectral_member_switch_clears_event_selection");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      auto& runtime = gui::WorkspaceInspector();
      runtime.Apply({ gui::InspectorEdit::Kind::kSkyMap });
      runtime.Apply({ gui::InspectorEdit::Kind::kRgb, 0, 0, true });
      runtime.Apply({ gui::InspectorEdit::Kind::kTirMarkers, 0, 0, true });
      SeedMappedScene();
      gui::g_state.crystals[1].height = 1;
      gui::g_state.crystals[1].zenith = { gui::AxisDistType::kGauss, 90, 0.1f };
      gui::g_state.crystals[1].axis_preset = gui::AxisPreset::kColumn;
      // Full-roll Column has one sky-distinct representative. Anchor roll to expose real member choices.
      gui::g_state.crystals[1].roll = { gui::AxisDistType::kGauss, 20, 5 };
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-1-6", 80, 0, 0, { 3, 1, 6 }) }, 0, 13)));
      ctx->Yield(3);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-1-6").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Curves().members.size() > 1);
      runtime.Apply({ gui::InspectorEdit::Kind::kActiveEvent, 0 });
      IM_CHECK_EQ(runtime.Display().active_event, 0);
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      const auto* inspector = ActiveWindow("Path Inspector");
      IM_CHECK(inspector);
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("active_member", 0, inspector->ID)));
      ctx->Yield(2);
      const auto* popup = ActiveWindow("##Combo_00");
      IM_CHECK(popup);
      ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr("1", 0, popup->ID)));
      ctx->Yield(2);
      IM_CHECK_EQ(runtime.Snapshot().active_member, 1);
      IM_CHECK_EQ(runtime.Display().active_event, -1);
      IM_CHECK_EQ(runtime.Display().hovered_event, -1);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "spectral_tangent_path_preserves_position_dispersion");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      auto& runtime = gui::WorkspaceInspector();
      runtime.Apply({ gui::InspectorEdit::Kind::kSkyMap });
      runtime.Apply({ gui::InspectorEdit::Kind::kRgb, 0, 0, true });
      runtime.Apply({ gui::InspectorEdit::Kind::kTirMarkers, 0, 0, true });
      SeedMappedScene();
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      gui::g_state.crystals[1].zenith = { gui::AxisDistType::kGauss, 90, 0.1f };
      gui::g_state.crystals[1].roll = { gui::AxisDistType::kGauss, 0, 0.1f };
      gui::g_state.crystals[1].axis_preset = gui::AxisPreset::kParry;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80) }, 0, 12)));
      ctx->Yield(3);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Selection().arc);
      const auto arc = *runtime.Model().Selection().arc;
      runtime.Apply({ gui::InspectorEdit::Kind::kArcNode, arc.curve,
                      static_cast<int>(runtime.Model().Curves().curves[arc.curve].nodes.size() / 2) });
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const auto& shifts = runtime.Snapshot().selected.chromatic;
      const auto position =
          std::find_if(shifts.begin(), shifts.end(), [](const auto& s) { return s.internal_index < 0; });
      IM_CHECK(position != shifts.end() && position->raw && position->raw->available);
      double displacement = 0;
      for (int j = 0; j < 3; ++j) {
        displacement += std::pow(position->raw->red.node.sky[j] - position->raw->blue.node.sky[j], 2);
      }
      IM_CHECK(displacement > 1e-8);
      IM_CHECK(runtime.Snapshot().profiles.at(runtime.Model().Selection().arc->curve).spectral_events.empty());
      IM_CHECK(CaptureWorkspace(ctx, "spectral_tangent35_position_dispersion.png"));
      ToggleCanvasLayer(ctx, "tir_markers");
      IM_CHECK(!runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "default_random_opens_inspector_in_three_dimensions");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      gui::g_state.crystals[1] = gui::CrystalConfig{};
      const auto& crystal = gui::g_state.crystals[1];
      IM_CHECK(crystal.axis_preset == gui::AxisPreset::kRandom);
      IM_CHECK(crystal.zenith.type == gui::AxisDistType::kUniform);
      IM_CHECK_EQ(crystal.zenith.mean, 0);
      IM_CHECK_EQ(crystal.zenith.std, 360);
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.inspector_open && ActiveWindow("Path Inspector"));
      IM_CHECK(runtime.Model().Recommendation().family == pres::Skeleton::kRandom);
      IM_CHECK(runtime.Model().Curves().point_query_required);
      IM_CHECK_EQ(runtime.Input().law.latitude.center, 90);
      IM_CHECK_EQ(runtime.Input().law.latitude.spread, 360);
      IM_CHECK(RenderedText(ctx).find("Radial I(delta)") != std::string::npos);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const bool before = runtime.Display().optical_bounds;
      const auto revision = runtime.Revision();
      const auto radial = runtime.Snapshot().radial;
      const auto delta = runtime.Snapshot().radial_delta_rad;
      ToggleCanvasLayer(ctx, "optical_bounds");
      IM_CHECK(runtime.Display().optical_bounds == !before);
      IM_CHECK(CaptureWorkspace(ctx, "shared_optical_bounds_main_toggle.png"));
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/###profile_overlays");
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!ctx->ItemExists("###tir_markers"));
      IM_CHECK(!ctx->ItemExists("###tir_arcs"));
      IM_CHECK(!Enabled(ctx, "###entry_grazing") && !Enabled(ctx, "###exit_grazing"));
      const auto optical = ctx->ItemInfo("###optical_bounds");
      IM_CHECK(((optical.StatusFlags & ImGuiItemStatusFlags_Checked) != 0) == !before);
      ctx->ItemClick("###optical_bounds");
      ClosePopup(ctx);
      IM_CHECK(runtime.Display().optical_bounds == before);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Snapshot().radial == radial);
      IM_CHECK_EQ(runtime.Snapshot().radial_delta_rad, delta);
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/bottom_view/sphere/###command");
      ctx->Yield(2);
      const auto sphere = ctx->ItemInfo("**/sphere_orbit");
      const bool sphere_tir = runtime.Display().sphere_tir;
      const bool sky_tir = runtime.Model().LayerVisible(pres::CurveLayer::kTir);
      ctx->ItemClick(ImHashStr("Overlays", 0, sphere.Window->ID));
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!ctx->ItemExists("###tir_arcs"));
      IM_CHECK(!ctx->ItemExists("###entry_grazing") && !ctx->ItemExists("###exit_grazing"));
      IM_CHECK(CaptureWorkspace(ctx, "sun_sphere_before_tir.png"));
      ctx->ItemClick("###tir");
      IM_CHECK(runtime.Display().sphere_tir == !sphere_tir);
      IM_CHECK(runtime.Model().LayerVisible(pres::CurveLayer::kTir) == sky_tir);
      ctx->ItemClick("###tir");
      ClosePopup(ctx);
      IM_CHECK(runtime.Display().sphere_tir == sphere_tir);
      IM_CHECK(runtime.Display().optical_bounds == before);
      ctx->SetRef("//Path Inspector");
      ctx->ItemClick("**/bottom_view/sky/###command");
      ctx->Yield(2);
      IM_CHECK(runtime.Display().sky_map);
      IM_CHECK(runtime.Display().optical_bounds == before);
      IM_CHECK_EQ(runtime.Snapshot().radial_delta_rad, delta);
      IM_CHECK(CaptureWorkspace(ctx, "shared_optical_bounds_radial_mode.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "diffuse_sky_fiber_repicks_preserve_discovery_scope");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      gui::g_state.crystals[1] = gui::CrystalConfig{};
      // Canonical full-area Random law, matching the native Inspector fixture.
      gui::g_state.crystals[1].zenith = { gui::AxisDistType::kUniform, 90, 180 };
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80) })));
      const auto payload = gui::g_state.analysis.list.Payload();
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeRectangular;
      ctx->Yield(3);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Curves().point_query_required);
      const auto unqueried = RenderedText(ctx);
      IM_CHECK(CaptureWorkspace(ctx, "inspector_unqueried.png"));
      IM_CHECK(unqueried.find("Radial I(delta)") != std::string::npos);
      gui::g_state.analysis.inspector_open = false;
      ctx->Yield(2);
      auto pick = [&](double alt, double az) {
        ctx->SetRef("//##AnalyzePanorama");
        const auto canvas = ctx->ItemInfo("mc_picture").RectFull;
        const auto& vp = gui::g_panorama_vp;
        const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
        const double rad = 3.14159265358979323846 / 180;
        const float direction[]{ -static_cast<float>(std::cos(alt * rad) * std::cos(az * rad)),
                                 -static_cast<float>(std::cos(alt * rad) * std::sin(az * rad)),
                                 -static_cast<float>(std::sin(alt * rad)) };
        float x = 0, y = 0;
        int valid = 0;
        if (LUMICE_ProjectDirection(&view, direction, &x, &y, &valid) != LUMICE_OK || !valid) {
          return false;
        }
        const ImVec2 position(canvas.Min.x + x / vp.dpi_scale_x, canvas.Min.y + y / vp.dpi_scale_y);
        if (!canvas.Contains(position)) {
          return false;
        }
        const auto before_pick = runtime.Revision();
        ctx->MouseMoveToPos(position);
        ctx->MouseClick(0);
        ctx->Yield(2);
        return runtime.Revision() > before_pick;
      };
      IM_CHECK(pick(46.8, -13.6));
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const auto picked = runtime.Model().Selection().sky;
      ctx->LogInfo("Random point result: %s sky=(%g,%g,%g) sun=(%g,%g,%g), members=%d curves=%d",
                   runtime.Status().c_str(), picked ? (*picked)[0] : 0, picked ? (*picked)[1] : 0,
                   picked ? (*picked)[2] : 0, runtime.Input().sun[0], runtime.Input().sun[1], runtime.Input().sun[2],
                   static_cast<int>(runtime.Snapshot().point.traces.members.size()),
                   static_cast<int>(runtime.Snapshot().point.traces.curves.size()));
      IM_CHECK(runtime.Model().Selection().arc.has_value());
      IM_CHECK(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].layer ==
               pres::CurveLayer::kFiber);
      const auto first_sky = runtime.Snapshot().fiber_sky;
      IM_CHECK(first_sky.has_value());
      IM_CHECK(gui::g_state.analysis.list.Parameters().region == pres::AnalysisRegion::kWholeSky);
      IM_CHECK(gui::g_state.analysis.list.Payload() == payload);
      ctx->ItemClick(kPoint);
      gui::g_state.analysis.list.SetConeCenter({ -1, 0, 0 }, true);
      ctx->Yield(2);
      const auto scope = gui::g_state.analysis.list.Parameters();
      const auto revision = runtime.Revision();
      IM_CHECK(pick(48, -16));
      IM_CHECK(runtime.Revision() > revision);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().fiber_sky != first_sky);
      IM_CHECK(runtime.Model().Selection().arc.has_value());
      IM_CHECK(gui::g_state.analysis.list.Parameters().region == scope.region);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == scope.cone_center);
      IM_CHECK_EQ(gui::g_state.analysis.list.Parameters().display_radius_deg, scope.display_radius_deg);
      IM_CHECK(gui::g_state.analysis.list.Payload() == payload);
      IM_CHECK(pick(0, 90));
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().fiber_sky.has_value());
      IM_CHECK(runtime.Snapshot().point.traces.curves.empty());
      IM_CHECK(!runtime.Model().Selection().arc);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == scope.cone_center);
      IM_CHECK(gui::g_state.analysis.list.Payload() == payload);
      ctx->SetRef(kList);
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      const auto empty = RenderedText(ctx);
      IM_CHECK(empty.find("No Fiber branch found in finite search") != std::string::npos);
      IM_CHECK(empty.find("Select an arc or click a sky point") == std::string::npos);
      IM_CHECK(empty.find("querying...") == std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "inspector_finite_empty.png"));
    };
  }

  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "inspector_sky_texture_camera_and_cursor");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      gui::g_state.crystals[1].zenith.std = 0.1f;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80) })));
      ctx->Yield(2);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      bool pending_density_with_arcs = false;
      g_frame_observer.before_swap = [&] {
        auto* inspector = ActiveWindow("Path Inspector");
        if (!inspector || !runtime.Busy() || runtime.Snapshot().raster.map.View()) {
          return;
        }
        const auto footer = DrawnAscii(*inspector->DrawList);
        bool arc_ink = false;
        for (const auto* window : ImGui::GetCurrentContext()->Windows) {
          if (window->Active && window->RootWindow == inspector && window != inspector) {
            arc_ink |=
                std::any_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                            [](const auto& v) { return v.col == gui::viz::kArc || v.col == gui::viz::kArcActive; });
          }
        }
        pending_density_with_arcs |= footer.find("BandSum") != std::string::npos && arc_ink;
      };
      ctx->ItemClick(kInspect);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      g_frame_observer = {};
      IM_CHECK(pending_density_with_arcs);
      ctx->Yield(2);
      ctx->SetRef("//Path Inspector");
      IM_CHECK(runtime.Display().sky_map && !runtime.Display().tir_markers);
      IM_CHECK(!ctx->ItemExists("**/sphere_orbit"));
      IM_CHECK(runtime.Snapshot().raster.requested && runtime.Snapshot().raster.map.View());
      IM_CHECK(!ctx->ItemExists("reference_skeleton/###selector"));
      const auto initial_text = RenderedText(ctx);
      IM_CHECK(initial_text.find("Follow") == std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "inspector_status_default_sky.png"));
      ctx->ItemClick("**/bottom_view/sphere/###command");
      ctx->Yield(2);
      IM_CHECK(!runtime.Display().sky_map && ctx->ItemExists("**/sphere_orbit"));
      IM_CHECK(CaptureWorkspace(ctx, "inspector_status_sphere.png"));
      ctx->ItemClick("**/bottom_view/sky/###command");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->Yield(2);
      IM_CHECK(runtime.Display().sky_map && runtime.Snapshot().raster.map.View());
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(!ctx->ItemExists("**/sphere_orbit"));
      auto canvas = ctx->ItemInfo("**/mc_picture");
      IM_CHECK(canvas.Window);
      ImTextureID texture = 0;
      bool uv_ok = false;
      for (const auto& cmd : canvas.Window->DrawList->CmdBuffer) {
        if (cmd.GetTexID() != ImGui::GetIO().Fonts->TexID && cmd.ElemCount == 6) {
          texture = cmd.GetTexID();
          const auto& a =
              canvas.Window->DrawList->VtxBuffer[cmd.VtxOffset + canvas.Window->DrawList->IdxBuffer[cmd.IdxOffset]];
          const auto& b =
              canvas.Window->DrawList->VtxBuffer[cmd.VtxOffset + canvas.Window->DrawList->IdxBuffer[cmd.IdxOffset + 2]];
          uv_ok = a.uv.x == 0 && a.uv.y == 1 && b.uv.x == 1 && b.uv.y == 0;
        }
      }
      IM_CHECK(texture != 0 && uv_ok);
      bool target_ok = false;
      std::vector<unsigned char> texture_pixels;
      const auto read_target = [&] {
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        GLint w = 0, h = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        if (w <= 0 || h <= 0) {
          return;
        }
        std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        int density_pixels = 0;
        for (size_t i = 0; i < pixels.size(); i += 4) {
          density_pixels += pixels[i] > pixels[i + 1] && pixels[i + 1] > pixels[i + 2];
        }
        target_ok = w == std::lround(canvas.RectFull.GetWidth() * ImGui::GetIO().DisplayFramebufferScale.x) &&
                    h == std::lround(canvas.RectFull.GetHeight() * ImGui::GetIO().DisplayFramebufferScale.y) &&
                    density_pixels > 0 && glGetError() == GL_NO_ERROR;
        texture_pixels = std::move(pixels);
      };
      g_frame_observer.before_swap = read_target;
      ctx->Yield(2);
      g_frame_observer = {};
      IM_CHECK(target_ok);
      auto& camera = gui::g_state.renderer;
      camera.lens_type = gui::kLensTypeFisheyeEqualArea;
      camera.fov = 120;
      ctx->Yield(2);
      const auto azimuth = camera.azimuth, fov = camera.fov;
      const auto center = canvas.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(center.x + 35, center.y - 20));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(camera.azimuth != azimuth);
      IM_CHECK(CaptureWorkspace(ctx, "sun_sky_before_wheel.png"));
      ctx->MouseMoveToPos(ImVec2(center.x + 35, center.y - 20));
      ctx->MouseWheelY(1);
      ctx->Yield(2);
      IM_CHECK(camera.fov < fov);
      ctx->SetRef("//##AnalyzePanorama");
      const auto main_picture = ctx->ItemInfo("mc_picture");
      const auto main_canvas = main_picture.RectFull;
      const auto inspector_bounds = ActiveWindow("Path Inspector")->Rect();
      const float inset = gui::UiPx(12);
      const std::array<ImVec2, 4> exposed_candidates{
        ImVec2(main_canvas.Max.x - inset, main_canvas.GetCenter().y),
        ImVec2(main_canvas.Min.x + inset, main_canvas.GetCenter().y),
        ImVec2(main_canvas.GetCenter().x, main_canvas.Max.y - inset),
        ImVec2(main_canvas.GetCenter().x, main_canvas.Min.y + inset),
      };
      const auto exposed = std::find_if(exposed_candidates.begin(), exposed_candidates.end(),
                                        [&](ImVec2 point) { return !inspector_bounds.Contains(point); });
      IM_CHECK(exposed != exposed_candidates.end());
      ctx->MouseMoveToPos(*exposed);
      IM_CHECK(ImGui::GetCurrentContext()->HoveredWindow &&
               ImGui::GetCurrentContext()->HoveredWindow->RootWindow == main_picture.Window->RootWindow);
      g_frame_observer.before_swap = read_target;
      ctx->Yield(2);
      const auto before_main_zoom = texture_pixels;
      const auto main_fov = camera.fov;
      ctx->MouseWheelY(1);
      ctx->Yield(2);
      g_frame_observer = {};
      IM_CHECK(camera.fov == main_fov - 5);
      IM_CHECK(gui::g_panorama_vp.params.view_proj.fov == camera.fov);
      IM_CHECK(runtime.Display().sky_map && gui::g_state.analysis.inspector_open);
      IM_CHECK(texture_pixels != before_main_zoom);
      ctx->SetRef("//Path Inspector");
      camera.lens_type = gui::kLensTypeRectangular;
      ctx->Yield(2);
      const auto scale = ImGui::GetIO().DisplayFramebufferScale;
      const auto view = gui::PreviewAnnotationView(gui::g_state, std::lround(canvas.RectFull.GetWidth() * scale.x),
                                                   std::lround(canvas.RectFull.GetHeight() * scale.y));
      auto project = [&](const double* sky) {
        const float direction[]{ -float(sky[0]), -float(sky[1]), -float(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return valid ? ImVec2(canvas.RectFull.Min.x + x / scale.x, canvas.RectFull.Min.y + y / scale.y) :
                       ImVec2(-1, -1);
      };
      const auto original = *runtime.Model().Selection().arc;
      const auto& curve = runtime.Model().Curves().curves[original.curve];
      const auto point = project(curve.nodes[curve.nodes.size() / 3].sky);
      IM_CHECK(canvas.RectFull.Contains(point));
      ctx->MouseMoveToPos(point);
      IM_CHECK(RenderedText(ctx).find("3-5 /") != std::string::npos);
      const auto revision = runtime.Revision();
      ctx->MouseClick(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Revision() > revision && runtime.Display().profile == gui::InspectorProfile::kArc);
      const auto before = *runtime.Model().Selection().sky;
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + plot.GetWidth() * .7f, plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + plot.GetWidth() * .8f, plot.GetCenter().y));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Selection().sky && *runtime.Model().Selection().sky != before);
      const auto marker = project(runtime.Model().Selection().sky->data());
      canvas = ctx->ItemInfo("**/mc_picture");
      IM_CHECK(std::count_if(canvas.Window->DrawList->VtxBuffer.begin(), canvas.Window->DrawList->VtxBuffer.end(),
                             [&](const auto& v) {
                               return v.col == gui::viz::kArcSelected &&
                                      std::hypot(v.pos.x - marker.x, v.pos.y - marker.y) < gui::UiPx(12);
                             }) > 8);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(CaptureWorkspace(ctx, "inspector_status_sky.png"));
      const ImVec2 empty(std::floor(canvas.RectFull.Min.x + canvas.RectFull.GetWidth() * .25f),
                         std::floor(canvas.RectFull.Min.y + canvas.RectFull.GetHeight() * .6f));
      float direction[3];
      int valid = 0;
      IM_CHECK_EQ(LUMICE_UnprojectPixel(&view, std::lround((empty.x - canvas.RectFull.Min.x) * scale.x),
                                        std::lround((empty.y - canvas.RectFull.Min.y) * scale.y), direction, &valid),
                  LUMICE_OK);
      IM_CHECK(valid);
      ctx->MouseMoveToPos(empty);
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
      const auto sky = runtime.Model().Selection().sky;
      IM_CHECK(sky && (*sky)[0] * direction[0] + (*sky)[1] * direction[1] + (*sky)[2] * direction[2] < -.9999);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick("**/bottom_view/sphere/###command");
      ctx->Yield(2);
      IM_CHECK(!runtime.Display().sky_map && ctx->ItemExists("**/sphere_orbit"));
      bool released = false;
      g_frame_observer.before_swap = [&] {
        gui::DestroyPreviewFrameFbo();
        released = !glIsTexture(static_cast<GLuint>(texture)) && glGetError() == GL_NO_ERROR;
      };
      ctx->Yield(1);
      g_frame_observer = {};
      IM_CHECK(released);
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "main_sky_picks_are_single_path_gated_and_share_inspector");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      // Use a supported finite-width density so the host must deliver a real raster,
      // not merely cache a refusal from the zero-width Gaussian fixture.
      gui::g_state.crystals[1].zenith.std = 0.1f;
      auto chain = Entry("C0:3-5 -> C1:1-2", 20);
      chain.chain_len = 2;
      chain.chain[1] = Entry("unused", 0, 0, 1, { 1, 2 }).chain[0];
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80), chain })));
      g_probe.upload_picture = true;
      gui::g_state.renderer.lens_type = gui::kLensTypeRectangular;
      ctx->Yield(3);
      auto& runtime = gui::WorkspaceInspector();
      const auto none_revision = runtime.Revision();
      ctx->SetRef("//##AnalyzePanorama");
      ctx->MouseMoveToPos(ctx->ItemInfo("mc_picture").RectFull.GetCenter());
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK_EQ(runtime.Revision(), none_revision);
      IM_CHECK(!runtime.Model().Selection().sky);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(gui::AnalysisPathPreviewActive());
      IM_CHECK(!runtime.Snapshot().raster.requested);
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      bool all_layers_checkable = true;
      for (const char* id : { "mc", "density", "arcs", "blur", "dispersion", "tir_markers" }) {
        const auto item = ctx->ItemInfo((std::string("**/###") + id).c_str());
        all_layers_checkable &=
            (item.StatusFlags & ImGuiItemStatusFlags_Checkable) != 0 && !(item.ItemFlags & ImGuiItemFlags_Disabled);
      }
      IM_CHECK(all_layers_checkable);
      IM_CHECK(std::string(ctx->ItemInfo("**/###tir_markers").DebugLabel).find("TIR Markers") != std::string::npos);
      const auto layer_text = RenderedText(ctx);
      IM_CHECK(layer_text.find("Reference skeleton") == std::string::npos);
      IM_CHECK(layer_text.find("Follow recommendation") == std::string::npos);
      IM_CHECK(!ctx->ItemExists("**/reference_skeleton/###selector"));
      IM_CHECK(!ctx->ItemExists("**/skeleton_first/random/###command"));
      IM_CHECK(!ctx->ItemExists("**/skeleton_second/parry/###command"));
      ClosePopup(ctx);
      ctx->SetRef("//##AnalyzePanorama");
      const auto trace_source = runtime.Model().Curves().members.front().source;
      ToggleCanvasLayer(ctx, "density");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().raster.requested);
      ctx->LogInfo("BandSum status: %s", runtime.BandSumStatus().c_str());
      IM_CHECK_EQ(runtime.Snapshot().raster.error, LUMICE_OK);
      IM_CHECK(runtime.Snapshot().raster.map.View());
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density);
      const auto raster = runtime.Snapshot().raster.map.View();
      IM_CHECK(!raster->pinned && !raster->truncated);
      IM_CHECK_EQ(raster->pixel_count, gui::InspectorRaster::kWidth * gui::InspectorRaster::kHeight);
      const auto raster_source = raster->brightness;
      IM_CHECK(raster_source != nullptr);
      if (g_keep_export_png) {
        IM_CHECK(CaptureWorkspace(ctx, "analyze_bandsum_dual_fisheye.png"));
      }
      const auto raster_error = runtime.Snapshot().raster.error;
      ToggleCanvasLayer(ctx, "mc");
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density);
      ToggleCanvasLayer(ctx, "density");
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      ToggleCanvasLayer(ctx, "mc");
      ToggleCanvasLayer(ctx, "density");
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(!runtime.Busy());
      const auto reused = runtime.Snapshot().raster.map.View();
      IM_CHECK_EQ(reused ? reused->brightness : nullptr, raster_source);
      IM_CHECK_EQ(runtime.Snapshot().raster.error, raster_error);
      IM_CHECK(runtime.Model().Curves().members.front().source == trace_source);
      ToggleCanvasLayer(ctx, "density");
      ctx->SetRef("//##AnalyzePanorama");
      const auto canvas = ctx->ItemInfo("mc_picture").RectFull;
      const auto& vp = gui::g_panorama_vp;
      const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
      auto project = [&](const double* sky) {
        const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                 -static_cast<float>(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return valid ? ImVec2(canvas.Min.x + x / vp.dpi_scale_x, canvas.Min.y + y / vp.dpi_scale_y) : ImVec2(-1, -1);
      };
      std::optional<ImVec2> arc;
      for (const auto& curve : runtime.Model().Curves().curves) {
        for (size_t n = curve.nodes.size() / 2; n < curve.nodes.size(); ++n) {
          const auto point = project(curve.nodes[n].sky);
          if (canvas.Contains(point) && point.y < canvas.Max.y - gui::UiPx(45)) {
            arc = point;
            break;
          }
        }
        if (arc) {
          break;
        }
      }
      IM_CHECK(arc);
      ToggleCanvasLayer(ctx, "dispersion");
      ctx->MouseMoveToPos(*arc);
      IM_CHECK(RenderedText(ctx).find("3-5 /") != std::string::npos);
      ToggleCanvasLayer(ctx, "dispersion");
      const auto before_pick = runtime.Revision();
      ctx->MouseMoveToPos(*arc);
      ctx->MouseClick(0);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Selection().arc);
      IM_CHECK(runtime.Revision() > before_pick);
      IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kArc);
      IM_CHECK(!runtime.Snapshot().fiber_sky.has_value());
      IM_CHECK(runtime.Snapshot().point.traces.members.empty());
      const auto selected = *runtime.Model().Selection().arc;
      IM_CHECK(runtime.Model().Curves().curves[selected.curve].layer != pres::CurveLayer::kFiber);
      IM_CHECK(runtime.Snapshot().detail_selection.has_value());
      IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, selected.curve);
      IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, selected.node);
      IM_CHECK(runtime.Input().wavelength_indices == std::vector<double>({ 1.307, 1.317 }));
      IM_CHECK_EQ(runtime.Snapshot().selected.error, LUMICE_OK);
      const auto& corrections = runtime.Snapshot().selected.chromatic;
      IM_CHECK(std::any_of(corrections.begin(), corrections.end(), [](const auto& shift) {
        return shift.internal_index == -1 && shift.error == LUMICE_OK && shift.raw && shift.raw->available;
      }));
      // Inspect the real main-picture draw list: these strokes are emitted only by
      // the red-circle / blue-square correctors, not by the GL MC or BandSum raster.
      auto corrector_ink = [&] {
        std::array<int, 2> counts{};
        for (const auto& vertex : ActiveWindow("##AnalyzePanorama")->DrawList->VtxBuffer) {
          if (canvas.Contains(vertex.pos)) {
            counts[0] += vertex.col == gui::viz::kDispersionRed;
            counts[1] += vertex.col == gui::viz::kDispersionBlue;
          }
        }
        return counts;
      };
      ctx->Yield(2);
      const auto ink_on = corrector_ink();
      IM_CHECK(ink_on[0] > 0 && ink_on[1] > 0);
      const auto correction_revision = runtime.Revision();
      auto arc_ink = [&] {
        return std::count_if(ActiveWindow("##AnalyzePanorama")->DrawList->VtxBuffer.begin(),
                             ActiveWindow("##AnalyzePanorama")->DrawList->VtxBuffer.end(), [&](const auto& vertex) {
                               return canvas.Contains(vertex.pos) &&
                                      (vertex.col == gui::viz::kArc || vertex.col == gui::viz::kArcActive ||
                                       vertex.col == gui::viz::kArcSelected);
                             });
      };
      std::array<bool, 4> native_layers{};
      for (int i = 0; i < 4; ++i) {
        native_layers[i] = runtime.Model().LayerVisible(static_cast<pres::CurveLayer>(i));
      }
      const auto arcs_on = arc_ink();
      IM_CHECK(arcs_on > 0);
      ToggleCanvasLayer(ctx, "arcs");
      IM_CHECK_EQ(arc_ink(), 0);
      IM_CHECK(corrector_ink() == ink_on);
      bool native_layers_unchanged = true;
      for (int i = 0; i < 4; ++i) {
        native_layers_unchanged &= runtime.Model().LayerVisible(static_cast<pres::CurveLayer>(i)) == native_layers[i];
      }
      IM_CHECK(native_layers_unchanged);
      ToggleCanvasLayer(ctx, "arcs");
      IM_CHECK_EQ(arc_ink(), arcs_on);
      ToggleCanvasLayer(ctx, "blur");
      IM_CHECK(!runtime.Display().blur);
      IM_CHECK_EQ(arc_ink(), arcs_on);
      ToggleCanvasLayer(ctx, "blur");
      IM_CHECK(runtime.Display().blur);
      ToggleCanvasLayer(ctx, "dispersion");
      IM_CHECK(!runtime.Display().chromatic);
      IM_CHECK_EQ(corrector_ink()[0], 0);
      IM_CHECK_EQ(corrector_ink()[1], 0);
      ToggleCanvasLayer(ctx, "dispersion");
      IM_CHECK(runtime.Display().chromatic);
      IM_CHECK(corrector_ink() == ink_on);
      IM_CHECK_EQ(runtime.Revision(), correction_revision);
      // Find actual empty sky, not a pixel outside the selected projection's domain.
      std::optional<ImVec2> empty;
      for (int y = 1; y < 8 && !empty; ++y) {
        for (int x = 1; x < 8 && !empty; ++x) {
          const ImVec2 point{ canvas.Min.x + canvas.GetWidth() * x / 8, canvas.Min.y + canvas.GetHeight() * y / 8 };
          float direction[3];
          int valid = 0;
          LUMICE_UnprojectPixel(&view, static_cast<int>((point.x - canvas.Min.x) * vp.dpi_scale_x),
                                static_cast<int>((point.y - canvas.Min.y) * vp.dpi_scale_y), direction, &valid);
          bool clear = valid != 0;
          for (const auto& curve : runtime.Model().Curves().curves) {
            for (const auto& node : curve.nodes) {
              const auto p = project(node.sky);
              clear &= std::hypot(p.x - point.x, p.y - point.y) > gui::UiPx(20);
            }
          }
          if (clear) {
            empty = point;
          }
        }
      }
      IM_CHECK(empty);
      float picked_propagation[3];
      int picked_valid = 0;
      IM_CHECK_EQ(LUMICE_UnprojectPixel(&view, static_cast<int>((empty->x - canvas.Min.x) * vp.dpi_scale_x),
                                        static_cast<int>((empty->y - canvas.Min.y) * vp.dpi_scale_y),
                                        picked_propagation, &picked_valid),
                  LUMICE_OK);
      IM_CHECK(picked_valid);
      ctx->MouseMoveToPos(*empty);
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Selection().sky);
      IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Model().Selection().sky);
      if (const auto cursor = runtime.Model().Selection().arc) {
        IM_CHECK(runtime.Model().Curves().curves[cursor->curve].layer == pres::CurveLayer::kFiber);
      }
      IM_CHECK(
          std::all_of(runtime.Model().Curves().members.begin(), runtime.Model().Curves().members.end(),
                      [](const auto& member) { return !member.fiber_info || !member.fiber_info->hot_seed_admitted; }));
      const auto fiber_sky = runtime.Model().Selection().sky;
      // Inspector Fiber targets use positions, unlike the unproject/ROI propagation.
      const double pick_dot = (*fiber_sky)[0] * picked_propagation[0] + (*fiber_sky)[1] * picked_propagation[1] +
                              (*fiber_sky)[2] * picked_propagation[2];
      IM_CHECK(pick_dot < -0.99999);
      gui::g_state.analysis.list.SetRegion(pres::AnalysisRegion::kPoint);
      gui::g_state.analysis.list.SetConeCenter({ 1, 0, 0 }, true);
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Selection().sky == fiber_sky);
      IM_CHECK(CaptureWorkspace(ctx, "analyze_main_fiber_and_roi.png"));
      ctx->SetRef(kList);
      const auto revision = runtime.Revision();
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.inspector_open);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Model().Selection().sky == fiber_sky);
      gui::g_state.analysis.inspector_open = false;
      ctx->Yield(2);
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(chain.display).c_str());
      ctx->Yield(2);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      const auto disabled_revision = runtime.Revision();
      ctx->SetRef("//##AnalyzePanorama");
      ctx->MouseMoveToPos(*empty);
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK_EQ(runtime.Revision(), disabled_revision);
      IM_CHECK(runtime.Model().Selection().sky == fiber_sky);
      gui::g_state.analysis.list.Select(std::nullopt);
      ctx->Yield(2);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2",
                                  "wide_layout_has_operable_discovery_list_and_explicit_inspect");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 60), Entry("C1:1-2", 30, 0, 1, { 1, 2 }) }, 10)));
      g_probe.upload_picture = true;
      ctx->Yield(3);
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(PictureToolbarFits(ctx, false));
      IM_CHECK(std::abs(ActiveWindow("##AnalyzeLeftPanel")->Size.x - gui::UiPx(300)) <= 1);
      IM_CHECK(FullyVisible(ctx, kSearch));
      IM_CHECK(FullyVisible(ctx, kInspect));
      IM_CHECK(FullyVisible(ctx, kExclude));
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(!Enabled(ctx, kExclude));
      IM_CHECK(OnboardingHelp(ctx, RowRef("C0:3-5").c_str(), "double-click to open Path Inspector"));
      IM_CHECK(OnboardingHelp(ctx, kPoint, "Alt/Option+click"));
      IM_CHECK(OnboardingHelp(ctx, kPoint, "Drag the marker"));
      IM_CHECK(OnboardingHelp(ctx, "P", "Prism rotational symmetry"));
      IM_CHECK(OnboardingHelp(ctx, "B", "Basal (up/down) mirror symmetry"));
      IM_CHECK(OnboardingHelp(ctx, "D", "Vertical (left/right) mirror symmetry"));
      IM_CHECK(OnboardingHelp(ctx, ICON_FA_CIRCLE_INFO "##analysis_measure", "E % and Cum. % show energy shares"));
      const auto before = gui::WorkspaceInspector().Revision();
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Selection().has_value());
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      IM_CHECK(Enabled(ctx, kInspect));
      IM_CHECK(Enabled(ctx, kExclude));
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      IM_CHECK(gui::WorkspaceInspector().Revision() > before);
      IM_CHECK(gui::AnalysisPathPreviewActive());
      IM_CHECK(PictureToolbarFits(ctx, true));
      IM_CHECK(PictureIsFullBleed(ctx));
      const auto help_icon = ctx->ItemInfo("//##AnalyzePanorama/" ICON_FA_CIRCLE_INFO "##analyze_picture_gestures");
      ctx->MouseMoveToPos(help_icon.RectFull.GetCenter());
      ctx->Yield(3);
      ImGuiWindow* help = nullptr;
      for (auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip)) {
          help = window;
        }
      }
      IM_CHECK(help);
      IM_CHECK_EQ(help->WindowPadding.x, ImGui::GetStyle().WindowPadding.x);
      IM_CHECK_EQ(help->WindowPadding.y, ImGui::GetStyle().WindowPadding.y);
      const auto gesture_help = RenderedText(ctx);
      IM_CHECK(gesture_help.find("Drag to orbit; wheel to zoom.") != std::string::npos);
      IM_CHECK(gesture_help.find("Drag the Point marker") != std::string::npos);
      IM_CHECK(gesture_help.find("25% MC / 75%") == std::string::npos);
      IM_CHECK(gesture_help.find("override it only") == std::string::npos);
      ctx->SetRef(kList);
      IM_CHECK(FullyVisible(ctx, kRun));
      IM_CHECK(FullyVisible(ctx, kPoint));
      const float original_width = ActiveWindow("##AnalyzeShareList")->Size.x;
      IM_CHECK(std::abs(original_width - gui::UiPx(330)) <= 1);
      ctx->SetRef("//##AnalyzeDivider");
      const auto divider = ctx->ItemInfo("splitter").RectFull.GetCenter();
      ctx->MouseMoveToPos(divider);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(divider.x - 45, divider.y));
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK(ActiveWindow("##AnalyzeShareList")->Size.x > original_width + 20);
      IM_CHECK(LayoutFits(ctx));
      auto drag_divider_to = [&](float x) {
        ctx->MouseMoveToPos(ctx->ItemInfo("splitter").RectFull.GetCenter());
        ctx->MouseDown(0);
        ctx->MouseMoveToPos(ImVec2(x, divider.y));
        ctx->MouseUp(0);
        ctx->Yield(3);
      };
      drag_divider_to(1);
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(ActiveWindow("##AnalyzePanorama")->Size.x >= gui::UiPx(239));
      drag_divider_to(ImGui::GetIO().DisplaySize.x - 1);
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(ActiveWindow("##AnalyzeShareList")->Size.x >= gui::UiPx(269));
      drag_divider_to(divider.x);
      ctx->SetRef(kLeft);
      IM_CHECK(FullyVisible(ctx, SceneCardRef(0, 0).c_str()));
      IM_CHECK(ctx->ItemExists("**/##EV##display_input"));
      IM_CHECK(ctx->ItemExists("//##AnalyzeLeftPanel/Mode##display_tone"));
      IM_CHECK(CaptureWorkspace(ctx, "analyze_workspace_wide.png"));
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_CHEVRON_LEFT "##left_panel_toggle");
      ctx->ItemClick(ICON_FA_CHEVRON_RIGHT "##right_panel_toggle");
      ctx->Yield(3);
      IM_CHECK(gui::g_state.left_panel_collapsed && gui::g_state.right_panel_collapsed);
      IM_CHECK(!ActiveWindow("##AnalyzeLeftPanel") && !ActiveWindow("##AnalyzeShareList"));
      IM_CHECK(!ActiveWindow("##AnalyzeDivider"));
      auto* picture = ActiveWindow("##AnalyzePanorama");
      IM_CHECK(picture);
      const auto* vp = ImGui::GetMainViewport();
      IM_CHECK(std::abs(picture->Pos.x - vp->Pos.x - gui::UiPx(20)) <= 1);
      IM_CHECK(std::abs(picture->Size.x - vp->Size.x + gui::UiPx(40)) <= 1);
      IM_CHECK(PictureIsFullBleed(ctx));
      // Foreground-only strips have no item IDs. Hit the same 20px, vertically
      // centered restore targets as Render, rather than flipping state directly.
      const float center_y = vp->Pos.y + gui::UiPx(gui::kTopBarHeight) +
                             (vp->Size.y - gui::UiPx(gui::kTopBarHeight + gui::kStatusBarHeight)) * 0.5f;
      ctx->MouseMoveToPos(ImVec2(vp->Pos.x + gui::UiPx(10), center_y));
      ctx->Yield(2);
      ctx->MouseClick(0);
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.left_panel_collapsed);
      IM_CHECK(ActiveWindow("##AnalyzeLeftPanel"));
      ctx->MouseMoveToPos(ImVec2(vp->Pos.x + vp->Size.x - gui::UiPx(10), center_y));
      ctx->Yield(2);
      ctx->MouseClick(0);
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.right_panel_collapsed);
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(ActiveWindow("##AnalyzeDivider"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "minimum_window_keeps_search_and_actions_reachable");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      const ScopedWindowBasis window_basis(ctx);
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 90) }, 10)));
      g_probe.upload_picture = true;
      IM_CHECK(Resize(ctx, gui::kMinWindowWidth, gui::kMinWindowHeight));
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(PictureToolbarFits(ctx, false));
      IM_CHECK(PictureIsFullBleed(ctx));
      ctx->SetRef(kList);
      IM_CHECK(FullyVisible(ctx, kSearch));
      IM_CHECK(FullyVisible(ctx, RowRef("C0:3-5").c_str()));
      IM_CHECK(FullyVisible(ctx, kInspect));
      IM_CHECK(FullyVisible(ctx, kExclude));
      ctx->ItemInputValue(kSearch, "3-5");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Selection());
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      IM_CHECK(PictureToolbarFits(ctx, true));
      ctx->SetRef(kList);
      ctx->ItemClick(kPoint);
      ctx->Yield(2);
      OpenOptions(ctx);
      IM_CHECK(FullyVisible(ctx, "**/##Radius_input"));
      ClosePopup(ctx);
      IM_CHECK(!Enabled(ctx, kRun));
      IM_CHECK(CaptureWorkspace(ctx, "analyze_workspace_minimum.png"));
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "scaled_layout_preserves_the_same_controls_and_selection");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      const ScopedWindowBasis window_basis(ctx);
      const ScopedUiScale scale(ctx);
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80) }, 20)));
      g_probe.upload_picture = true;
      gui::SetUiScaleMultiplierImmediate(1.5f);
      IM_CHECK(WaitFor(ctx, [] { return !gui::g_ui_scale_dirty; }, 5));
      ctx->Yield(3);
      IM_CHECK(LayoutFits(ctx));
      IM_CHECK(PictureToolbarFits(ctx, false));
      IM_CHECK(std::abs(ActiveWindow("##AnalyzeLeftPanel")->Size.x - gui::UiPx(300)) <= 1);
      IM_CHECK(FullyVisible(ctx, kSearch));
      IM_CHECK(FullyVisible(ctx, kInspect));
      IM_CHECK(FullyVisible(ctx, kExclude));
      ctx->ItemInputValue(kSearch, "3-5");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Selection());
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      IM_CHECK(PictureToolbarFits(ctx, true));
      IM_CHECK(PictureIsFullBleed(ctx));
      IM_CHECK(NumericColumnsFit());
      IM_CHECK(CaptureWorkspace(ctx, "analyze_workspace_scaled.png"));
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "table_submits_energy_cumulative_error_and_bounded_other");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C1:1-2", 30, 2, 1, { 1, 2 }), Entry("C0:3-5", 60, 5) }, 10)));
      ctx->Yield(3);
      const std::string text = RenderedText(ctx);
      ctx->LogInfo("submitted workspace text: %s", text.c_str());
      IM_CHECK(text.find("E %") != std::string::npos);
      IM_CHECK(text.find("Cum. %") != std::string::npos);
      IM_CHECK(text.find("+/- %") != std::string::npos);
      IM_CHECK(NumericColumnsFit());
      IM_CHECK(text.find("| #1(3-5) | 60.000 | 60.000 | 10.00 (-8.33) |") != std::string::npos);
      IM_CHECK(text.find("| #2(1-2) | 30.000 | 90.000 | 10.00 (-6.67) |") != std::string::npos);
      IM_CHECK(text.find("| other (not recorded) | 10.000 | 100.000 |") != std::string::npos);
      IM_CHECK(text.find("#1(3-5)") < text.find("#2(1-2)"));
      IM_CHECK(Enabled(ctx, "analysis_export/csv/###command"));
      IM_CHECK(!ctx->ItemExists(RowRef("other").c_str()));
      IM_CHECK(!gui::g_state.analysis.list.Selection());
      // No native file picker is opened by an automated test. The same list's
      // serialized result is checked against independent arithmetic in composition.
      IM_CHECK(gui::g_state.analysis.list.Csv("workspace").find("# total_energy: 100") != std::string::npos);
      // A different live uncertainty must resize the fixed column, not clip or
      // reserve a hypothetical worst-case string at the expense of Raypath.
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100, 90) }, 0, 12)));
      ctx->Yield(3);
      IM_CHECK(NumericColumnsFit());
      // Deleted pool 0 and reordered cards must not renumber stable crystal identities.
      auto& state = gui::g_state;
      state.crystals.Erase(gui::CrystalId{ 0 });
      std::swap(state.layers[0].entries[0], state.layers[0].entries[2]);
      state.layers.push_back(gui::Layer{ 0, { gui::EntryCard{ 1 } } });
      auto chain = Entry("C0(1-3) -> (3-5)", 30, 0, 0, { 1, 3 });
      chain.chain_len = 2;
      chain.chain[1] = { 1, { 3, 5 }, 2 };
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 70), chain }, 0, 13)));
      ctx->Yield(3);
      const auto reordered = RenderedText(ctx);
      IM_CHECK(reordered.find("#2 · Other pool crystal") != std::string::npos);
      IM_CHECK(reordered.find("#1 · Captured plate") != std::string::npos);
      IM_CHECK(reordered.find("| #2(3-5) | 70.000") != std::string::npos);
      IM_CHECK(reordered.find("| #2(1-3) -> (3-5) | 30.000") != std::string::npos);
      ctx->ItemInputValue(kSearch, "#2");
      IM_CHECK(RenderedText(ctx).find("2 / 2 matches") != std::string::npos);
      IM_CHECK(state.analysis.list.Csv("reordered").find("#2(1-3) -> (3-5),30.0000") != std::string::npos);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2",
                                  "live_filter_preserves_measure_selection_and_preview_until_enter");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 60, 5), Entry("C1:1-2", 30, 2, 1, { 1, 2 }) }, 10)));
      ctx->ItemClick(RowRef("C1:1-2").c_str());
      ctx->Yield(2);
      const auto revision = gui::WorkspaceInspector().Revision();
      auto* host = ActiveWindow("##AnalyzeShareList");
      IM_CHECK(host);
      const float parent_scroll = host->Scroll.y;
      ctx->ItemClick(kSearch);
      ctx->KeyChars("#1");
      ctx->Yield(3);
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C1:1-2"));
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), revision);
      IM_CHECK(ctx->ItemExists(RowRef("C0:3-5").c_str()));
      IM_CHECK(!ctx->ItemExists(RowRef("C1:1-2").c_str()));
      auto text = RenderedText(ctx);
      IM_CHECK(text.find("1 / 2 matches") != std::string::npos);
      IM_CHECK(text.find("| #1(3-5) | 60.000 | 60.000 | 10.00 (-8.33) |") != std::string::npos);
      IM_CHECK(text.find("other (not recorded)") == std::string::npos);
      IM_CHECK_EQ(ImGui::GetActiveID(), ctx->ItemInfo(kSearch).ID);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(3);
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      IM_CHECK(gui::WorkspaceInspector().Revision() > revision);
      IM_CHECK(FullyVisible(ctx, RowRef("C0:3-5").c_str()));
      IM_CHECK_EQ(host->Scroll.y, parent_scroll);
      IM_CHECK_EQ(ImGui::GetActiveID(), ctx->ItemInfo(kSearch).ID);
      // Continue typing without refocusing after Enter, then test the no-match action.
      ctx->KeyCharsReplace("no-such-path");
      ctx->Yield(2);
      text = RenderedText(ctx);
      IM_CHECK(text.find("0 / 2 matches") != std::string::npos);
      IM_CHECK(text.find("No matching raypaths.") != std::string::npos);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::g_state.analysis.search.data(), "");
      IM_CHECK(RenderedText(ctx).find("other (not recorded)") != std::string::npos);
      ctx->KeyCharsReplace("#2");
      ctx->Yield(2);
      text = RenderedText(ctx);
      IM_CHECK(text.find("| #2(1-2) | 30.000 | 90.000 | 10.00 (-6.67) |") != std::string::npos);
      IM_CHECK(FullyVisible(ctx, "analysis_search/###clear"));
      ctx->ItemClick("analysis_search/###clear");
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::g_state.analysis.search.data(), "");
      IM_CHECK(ctx->ItemExists(RowRef("C0:3-5").c_str()));
      IM_CHECK(ctx->ItemExists(RowRef("C1:1-2").c_str()));
      IM_CHECK(RenderedText(ctx).find("other (not recorded)") != std::string::npos);
      // Enter chooses the first of multiple matches, and filtered rows retain normal activation.
      ctx->ItemInputValue(kSearch, "#");
      IM_CHECK(*gui::g_state.analysis.list.Selection() == std::string("C0:3-5"));
      ctx->ItemInputValue(kSearch, "#2");
      ctx->ItemDoubleClick(RowRef("C1:1-2").c_str());
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.inspector_open);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "failed_symmetry_reread_keeps_last_read_honest");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->Yield(2);
      const auto held = gui::g_state.analysis.list.Payload();
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->Yield(2);
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK_EQ(runtime.Input().symmetry, 7);
      const auto selected = gui::g_state.analysis.list.Selection();
      const auto revision = runtime.Revision();
      ctx->ItemClick("P");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.analysis.list.Parameters().symmetry, 6);
      IM_CHECK(gui::g_state.analysis.list.Selection() == selected);
      IM_CHECK(runtime.Revision() > revision);
      IM_CHECK_EQ(runtime.Input().symmetry, 6);
      IM_CHECK(gui::g_state.analysis.list.Payload() == held);
      IM_CHECK_EQ(gui::g_state.analysis.list.Payload()->entries_symmetry, 7);
      const auto text = RenderedText(ctx);
      IM_CHECK(text.find("Symmetry reread unavailable") != std::string::npos);
      IM_CHECK(gui::g_state.analysis.list.Csv("workspace").find("# symmetry: P|B|D") != std::string::npos);
      ctx->ItemClick("B");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.analysis.list.Parameters().symmetry, 4);
      IM_CHECK_EQ(runtime.Input().symmetry, 4);
      ctx->ItemClick("D");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.analysis.list.Parameters().symmetry, 0);
      IM_CHECK_EQ(runtime.Input().symmetry, 0);
      IM_CHECK(gui::g_state.analysis.list.Payload() == held);
      IM_CHECK(!gui::g_state.analysis.started);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "exclude_click_writes_shared_scene_entries_and_marks_dirty");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      auto& state = gui::g_state;
      state.dirty = false;
      ctx->Yield(2);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->ItemClick(kExclude);
      ctx->Yield(2);
      IM_CHECK_EQ(state.filters.size(), 1u);
      IM_CHECK_EQ(state.filters[0].action, 1);
      IM_CHECK_STR_EQ(state.filters[0].name.c_str(), "Exclude #1(3-5)");
      IM_CHECK(state.analysis.message.find("Click Run in the top bar first, then Run Analyze") != std::string::npos);
      IM_CHECK(!state.filters[0].param.empty());
      IM_CHECK(state.layers[0].entries[0].filter_id);
      IM_CHECK(state.layers[0].entries[1].filter_id);
      IM_CHECK_EQ(*state.layers[0].entries[0].filter_id, 0);
      IM_CHECK_EQ(*state.layers[0].entries[1].filter_id, 0);
      IM_CHECK(!state.layers[0].entries[2].filter_id);
      IM_CHECK_EQ(state.crystals[0].height, 9.0f);
      IM_CHECK_EQ(state.crystals[1].height, 0.35f);
      IM_CHECK(state.dirty);
      IM_CHECK(!Enabled(ctx, kExclude));
      IM_CHECK(state.analysis.message.find("Excluded") != std::string::npos);
      IM_CHECK(!state.analysis.started);
      IM_CHECK(!state.analysis.inspector_open);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "exclude_refuses_existing_in_filter_and_stale_document");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      gui::FilterConfig in;
      in.name = "Keep basal";
      in.action = 0;
      in.param.push_back({ "1-2", gui::ParseSummandText("1-2") });
      state.filters = { in };
      state.layers[0].entries[0].filter_id = 0;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->Yield(2);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(!Enabled(ctx, kExclude));
      const auto before = state.filters;
      ctx->ItemClick(kExclude);
      ctx->Yield(2);
      IM_CHECK(state.filters == before);
      IM_CHECK(!state.layers[0].entries[1].filter_id);
      // A live crystal change does not invalidate frozen inspection, but does
      // invalidate a filter write into a document the histogram never measured.
      state.crystals[1].height = 0.7f;
      ctx->Yield(2);
      IM_CHECK(!Enabled(ctx, kExclude));
      IM_CHECK(Enabled(ctx, kInspect));
      const auto text = RenderedText(ctx);
      IM_CHECK(text.find("Scene or ROI changed") != std::string::npos);
      IM_CHECK(state.filters == before);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "selection_previews_and_inspect_reuses_frozen_inputs");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 80), Entry("C1:1-2", 20, 0, 1, { 1, 2 }) })));
      ctx->Yield(2);
      auto& state = gui::g_state;
      const auto revision = gui::WorkspaceInspector().Revision();
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      ctx->Yield(3);
      IM_CHECK(!state.analysis.inspector_open);
      IM_CHECK(gui::WorkspaceInspector().Revision() > revision);
      ctx->SetRef("//##AnalyzePanorama");
      ToggleCanvasLayer(ctx, "density");
      ctx->SetRef(kList);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(WaitForWorker(ctx, [] { return !gui::WorkspaceInspector().Busy(); }));
      const auto selected_revision = gui::WorkspaceInspector().Revision();
      state.crystals[1].height = 2.25f;
      state.crystals[1].zenith.mean = 90;
      state.sun.altitude = 50;
      ctx->Yield(2);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(WaitForWorker(ctx, [] { return !gui::WorkspaceInspector().Busy(); }));
      const auto invalidated_revision = gui::WorkspaceInspector().Revision();
      IM_CHECK(invalidated_revision > selected_revision);
      IM_CHECK(PictureToolbarFits(ctx, false));
      ctx->ItemClick(kInspect);
      ctx->Yield(3);
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK(ActiveWindow("Path Inspector") != nullptr);
      IM_CHECK((ActiveWindow("Path Inspector")->Flags & ImGuiWindowFlags_NoCollapse) != 0);
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 3, 5 }));
      IM_CHECK(std::abs(runtime.Input().shape.height - 0.35) < 1e-6);
      IM_CHECK_EQ(runtime.Input().law.latitude.center, 90);
      IM_CHECK(std::abs(runtime.Input().sun[2] - std::sin(20.0 * 3.141592653589793 / 180)) < 1e-6);
      IM_CHECK(runtime.Revision() > invalidated_revision);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      const auto opened = runtime.Revision();
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C1:1-2").c_str());
      ctx->Yield(2);
      IM_CHECK(runtime.Revision() > opened);
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 1, 2 }));
      const auto switched = runtime.Revision();
      ctx->ItemClick(kInspect);
      ctx->Yield(2);
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 1, 2 }));
      IM_CHECK_EQ(runtime.Input().shape.height, 1.5);
      IM_CHECK_EQ(runtime.Revision(), switched);
      state.analysis.inspector_open = false;
      ctx->Yield(2);
      ctx->ItemDoubleClick(RowRef("C1:1-2").c_str());
      ctx->Yield(2);
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK_EQ(runtime.Revision(), switched);
      IM_CHECK(!state.analysis.started);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "multiple_scattering_selection_refuses_inspect_and_exclude");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto chain = Entry("C0:3-5 -> C1:1-2", 100);
      chain.chain_len = 2;
      chain.chain[1] = Entry("unused", 0, 0, 1, { 1, 2 }).chain[0];
      IM_CHECK(InstallPayload(ctx, Payload({ chain })));
      ctx->Yield(2);
      ctx->ItemClick(RowRef(chain.display).c_str());
      ctx->Yield(2);
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(!Enabled(ctx, kExclude));
      const auto revision = gui::WorkspaceInspector().Revision();
      const auto text = RenderedText(ctx);
      IM_CHECK(text.find("multiple-scattering chain") != std::string::npos);
      ctx->ItemClick(kInspect);
      ctx->ItemClick(kExclude);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), revision);
      IM_CHECK(gui::g_state.filters.empty());
      IM_CHECK(!gui::g_state.layers[0].entries[0].filter_id);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "render_picker_cannot_block_analyze_after_toolbar_switch");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      IM_CHECK(StartServer(ctx, /*completed_picture=*/true));
      gui::g_state.renderer.lens_type = gui::kLensTypeFisheyeEqualArea;
      gui::g_state.renderer.fov = 120;
      g_probe.upload_picture = true;
      ctx->Yield(3);
      ctx->SetRef("//##TopBar");
      ctx->ItemClick("Render");
      ctx->Yield(2);
      gui::ArmAngularDistPicker(gui::g_state, gui::AngularDistFamily::kSun);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      ctx->ItemClick("Analyze");
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      IM_CHECK(!gui::g_state.armed_mode.Swallowing());
      ctx->SetRef(kList);
      ctx->ItemClick(kPoint);
      IM_CHECK(Enabled(ctx, kRun));
      ctx->SetRef("//##AnalyzePanorama");
      const auto center = ctx->ItemInfo("mc_picture").RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseClick(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center_valid);
      ctx->SetRef(kList);
      IM_CHECK(Enabled(ctx, kRun));
      const float azimuth = gui::g_state.renderer.azimuth;
      ctx->MouseMoveToPos(ImVec2(center.x - 60, center.y));
      ctx->MouseDown(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos(ImVec2(center.x + 90, center.y - 25));
      ctx->Yield(2);
      ctx->MouseUp(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK_NE(gui::g_state.renderer.azimuth, azimuth);
      // Also cover a completed pick whose armed bit is already off: its release
      // latch must be cleared by the same real toolbar transition.
      ctx->SetRef("//##TopBar");
      ctx->ItemClick("Render");
      ctx->Yield(2);
      g_probe.picker_latch_on_release = true;
      ctx->ItemClick("Analyze");
      ctx->Yield(2);
      IM_CHECK(!g_probe.picker_latch_on_release);
      IM_CHECK(!gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      IM_CHECK(!gui::g_state.armed_mode.Swallowing());
      gui::g_state.analysis.list.SetConeCenter({}, false);
      ctx->SetRef("//##AnalyzePanorama");
      ctx->MouseMoveToPos(ctx->ItemInfo("mc_picture").RectFull.GetCenter());
      ctx->MouseClick(ImGuiMouseButton_Left);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center_valid);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "roi_marker_alt_place_and_camera_gestures_respect_pick_locks");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      IM_CHECK(StartServer(ctx, /*completed_picture=*/true));
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [] { return !gui::WorkspaceInspector().Busy(); }));
      const auto path_revision = gui::WorkspaceInspector().Revision();
      gui::g_state.renderer.lens_type = gui::kLensTypeFisheyeEqualArea;
      gui::g_state.renderer.fov = 120;
      g_probe.upload_picture = true;
      ctx->Yield(3);
      ctx->SetRef(kList);
      ctx->ItemClick(kPoint);
      ctx->Yield(2);
      IM_CHECK(Enabled(ctx, kRun));
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center_valid);
      ctx->SetRef("//##AnalyzePanorama");
      IM_CHECK(ctx->ItemExists("mc_picture"));
      const auto canvas = ctx->ItemInfo("mc_picture");
      const auto center = canvas.RectFull.GetCenter();
      const auto& vp = gui::g_panorama_vp;
      const auto view = gui::PreviewAnnotationView(gui::g_state, vp.vp_w, vp.vp_h);
      const auto pixel =
          gui::PreviewPointToCanvasPixel(center.x - canvas.RectFull.Min.x, center.y - canvas.RectFull.Min.y,
                                         vp.dpi_scale_x, vp.dpi_scale_y, vp.vp_w, vp.vp_h);
      IM_CHECK(pixel);
      std::array<float, 3> expected{};
      int valid = 0;
      IM_CHECK_EQ(LUMICE_UnprojectPixel(&view, pixel->px, pixel->py, expected.data(), &valid), LUMICE_OK);
      IM_CHECK(valid);
      ctx->MouseMoveToPos(center);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      const auto selected = gui::g_state.analysis.list.Parameters().cone_center;
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center_valid);
      IM_CHECK(std::abs(selected[0] - expected[0]) < 1e-5);
      IM_CHECK(std::abs(selected[1] - expected[1]) < 1e-5);
      IM_CHECK(std::abs(selected[2] - expected[2]) < 1e-5);
      const float azimuth = gui::g_state.renderer.azimuth;
      ctx->MouseMoveToPos(center);
      ctx->Yield(2);
      IM_CHECK_EQ(ImGui::GetMouseCursor(), ImGuiMouseCursor_Hand);
      ctx->MouseDown(0);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::AnalyzePointPick>());
      ctx->MouseMoveToPos(ImVec2(center.x + 35, center.y + 12));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center != selected);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, azimuth);
      const auto before_escape = gui::g_state.analysis.list.Parameters().cone_center;
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Active());
      IM_CHECK(gui::g_state.analysis.list.Parameters().region == pres::AnalysisRegion::kPoint);
      ctx->MouseMoveToPos(ImVec2(center.x + 55, center.y + 20));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == before_escape);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, azimuth);
      ctx->MouseUp(0);
      // Cancelling the press does not disable Point: another marker drag needs no reselect.
      ctx->MouseMoveToPos(ImVec2(center.x + 35, center.y + 12));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(center.x + 45, center.y + 12));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center != before_escape);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, azimuth);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Active());
      const auto moved = gui::g_state.analysis.list.Parameters().cone_center;
      // Off-marker left drag belongs to the camera, never to a cone placement.
      ctx->MouseMoveToPos(ImVec2(center.x - 65, center.y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(center.x - 30, center.y - 20));
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK_NE(gui::g_state.renderer.azimuth, azimuth);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == moved);
      const float fov = gui::g_state.renderer.fov;
      ctx->MouseWheel(ImVec2(0, 1));
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.renderer.fov, fov - 5);
      IM_CHECK_EQ(gui::g_panorama_vp.params.view_proj.fov, fov - 5);
      // An explicit angle pick owns even an Alt press, and its remaining drag/wheel.
      // Arm through the actual Analyze-hosted overlay controls, not a test-only state setter.
      ctx->SetRef(kLeft);
      ctx->ItemClick("**/Angular Distance from...##angular_dist");
      ctx->ItemClick("**/###sun_circles_fold");
      ctx->Yield(2);
      ctx->ItemClick("**/###antisolar_dist_fold");
      ctx->Yield(2);
      const auto before_cancel = gui::g_state.circles[gui::AngularDistFamily::kAntisolar].angles;
      ctx->ItemClick("**/antisolar_dist/paste/##add_angles");
      ctx->KeyChars("35");
      ctx->ItemClick("**/antisolar_dist/paste/Pick##pick_circle");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      ctx->MouseMoveToPos(center);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Active());
      IM_CHECK(before_cancel == gui::g_state.circles[gui::AngularDistFamily::kAntisolar].angles);
      IM_CHECK(gui::g_state.circle_editors[gui::AngularDistFamily::kAntisolar].paste == "35");
      IM_CHECK(gui::g_state.circle_editors[gui::AngularDistFamily::kSun].paste.empty());
      ctx->ItemClick("**/sun_circles/paste/Pick##pick_circle");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      ctx->SetRef("//##AnalyzePanorama");
      ctx->MouseMoveToPos(ImVec2(center.x + 20, center.y - 15));
      ctx->Yield(2);
      const float before_pick_azimuth = gui::g_state.renderer.azimuth;
      const float before_pick_fov = gui::g_state.renderer.fov;
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseDown(0);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Is<gui::AngularDistPick>());
      IM_CHECK(gui::g_state.armed_mode.Swallowing());
      ctx->MouseMoveToPos(center);
      ctx->MouseWheel(ImVec2(0, 1));
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, before_pick_azimuth);
      IM_CHECK_EQ(gui::g_state.renderer.fov, before_pick_fov);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == moved);
      ctx->MouseUp(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Swallowing());
      // A background pick lock suppresses the same camera routes.
      ctx->MouseDown(0);
      gui::g_state.armed_mode.FinishPress(ImGuiMouseButton_Left);
      ctx->MouseMoveToPos(ImVec2(center.x - 25, center.y));
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.renderer.azimuth, before_pick_azimuth);
      ctx->MouseUp(0);
      ctx->Yield(2);
      // The persistent Point ROI resumes after the competing pick and its release guard.
      IM_CHECK(gui::g_state.analysis.list.Parameters().region == pres::AnalysisRegion::kPoint);
      IM_CHECK(!gui::g_state.armed_mode.Active());
      // Full-sky retains direct placement/marker drag while camera and wheel are inert.
      gui::g_state.renderer.lens_type = gui::kLensTypeRectangular;
      ctx->Yield(2);
      const float full_fov = gui::g_state.renderer.fov;
      ctx->MouseMoveToPos(center);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      const auto full_center = gui::g_state.analysis.list.Parameters().cone_center;
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(center.x + 20, center.y));
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center != full_center);
      const auto full_moved = gui::g_state.analysis.list.Parameters().cone_center;
      ctx->MouseMoveToPos(ImVec2(center.x - 60, center.y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(center.x - 30, center.y));
      ctx->MouseUp(0);
      ctx->MouseWheel(ImVec2(0, 1));
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.renderer.fov, full_fov);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == full_moved);
      ctx->SetRef(kList);
      ctx->ItemClick(kWhole);
      ctx->SetRef("//##AnalyzePanorama");
      ctx->MouseMoveToPos(center);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.analysis.list.Parameters().cone_center == full_moved);
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), path_revision);
      IM_CHECK(!gui::g_state.analysis.started);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "radius_reprojects_recorded_rings_without_starting_a_run");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto near_path = Entry("C0:3-5", 50, 2);
      auto outer_path = Entry("C0:3-7", 60, 3, 0, { 3, 7 });
      near_path.ring_count = outer_path.ring_count = 30;
      near_path.ring_energy[0] = 30;
      near_path.ring_energy[10] = 20;
      outer_path.ring_energy[0] = 10;
      outer_path.ring_energy[10] = 50;
      auto payload = std::make_shared<pres::AnalysisListPayload>(*Payload({ near_path, outer_path }, 10));
      payload->info.roi_mode = LUMICE_RAYPATH_ROI_CONE;
      payload->info.cone_ring_count = 30;
      payload->info.cone_radius_rad = static_cast<float>(15 * 3.141592653589793 / 180);
      auto& list = gui::g_state.analysis.list;
      list.SetRegion(pres::AnalysisRegion::kPoint);
      list.SetConeCenter({ 1, 0, 0 }, true);
      IM_CHECK(InstallPayload(ctx, payload));
      ctx->Yield(3);
      const auto held = list.Payload();
      const auto revision = gui::WorkspaceInspector().Revision();
      IM_CHECK_EQ(list.Display().display_order.front(), 0);
      IM_CHECK_EQ(list.Display().display_total, 50);
      OpenOptions(ctx);
      const auto radius = ctx->ItemInfo("**/##Radius_slider").RectFull;
      ctx->MouseMoveToPos(radius.GetCenter());
      ctx->MouseClick(0);
      ctx->Yield(2);
      // The midpoint is geometric: sqrt(0.25 * 15), not the linear 7.625 deg.
      IM_CHECK(std::abs(list.Parameters().display_radius_deg - std::sqrt(0.25 * 15)) < 0.08);
      IM_CHECK(list.Payload() == held);
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), revision);
      ctx->ItemInputValue("**/##Radius_input", 15.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(list.Parameters().display_radius_deg, 15);
      IM_CHECK_EQ(list.Display().display_order.front(), 1);
      IM_CHECK_EQ(list.Display().display_total, 120);
      IM_CHECK(list.Payload() == held);
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), revision);
      IM_CHECK(!gui::g_state.analysis.started);
      IM_CHECK(!gui::g_state.analysis_run_in_progress);
      ctx->ItemInputValue("**/##Radius_input", 0.5f);
      ClosePopup(ctx);
      IM_CHECK_EQ(list.Display().display_total, 50);
      IM_CHECK(list.Payload() == held);
      IM_CHECK(list.Csv("workspace").find("# cone_rings_summed: 1 / 30") != std::string::npos);
      IM_CHECK(!gui::g_state.analysis.started);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2",
                                  "empty_measurement_and_unrecorded_energy_are_not_invented_paths");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(!Enabled(ctx, "analysis_export/csv/###command"));
      const auto initial = RenderedText(ctx);
      IM_CHECK(initial.find("No analysis yet") != std::string::npos);
      IM_CHECK(InstallPayload(ctx, Payload({})));
      ctx->Yield(3);
      IM_CHECK(Enabled(ctx, "analysis_export/csv/###command"));
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(!Enabled(ctx, kExclude));
      const auto empty = RenderedText(ctx);
      IM_CHECK(empty.find("No analysis yet") == std::string::npos);
      IM_CHECK(empty.find("other (not recorded)") == std::string::npos);
      ctx->ItemInputValue(kSearch, "3-5");
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.analysis.list.Selection());
      ctx->ItemClick("analysis_search/###clear");
      IM_CHECK(InstallPayload(ctx, Payload({}, 20, 12)));
      ctx->Yield(3);
      const auto bounded = RenderedText(ctx);
      IM_CHECK(bounded.find("| other (not recorded) | 100.000 | 100.000 |") != std::string::npos);
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK(!Enabled(ctx, kExclude));
      IM_CHECK(!gui::g_state.analysis.list.SelectedChain());
      const auto csv = gui::g_state.analysis.list.Csv("empty-discovery");
      IM_CHECK(csv.find("other (not recorded),100.0000,100.0000,-") != std::string::npos);
      IM_CHECK(!gui::g_state.analysis.inspector_open);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2",
                                  "pending_roi_does_not_relabel_the_captured_measurement_or_csv");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->Yield(3);
      auto& list = gui::g_state.analysis.list;
      const auto held = list.Payload();
      const auto before = list.Csv("captured");
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      const auto path_revision = gui::WorkspaceInspector().Revision();
      IM_CHECK(gui::AnalysisPathPreviewActive());
      ctx->SetRef(kList);
      ctx->ItemClick(kPoint);
      ctx->Yield(2);
      IM_CHECK(list.Parameters().region == pres::AnalysisRegion::kPoint);
      IM_CHECK(list.Parameters().cone_center_valid);
      IM_CHECK(!Enabled(ctx, kRun));
      OpenOptions(ctx);
      ctx->ItemInputValue("**/##Radius_input", 4.5f);
      ClosePopup(ctx);
      const auto pending = RenderedText(ctx);
      IM_CHECK(pending.find("Captured: Whole sky | P|B|D") != std::string::npos);
      IM_CHECK(pending.find("Scene or ROI changed") != std::string::npos);
      IM_CHECK(list.Payload() == held);
      IM_CHECK(list.Csv("captured") == before);
      IM_CHECK(gui::AnalysisPathPreviewActive());
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), path_revision);
      IM_CHECK(!gui::g_state.analysis.started);
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      ctx->ItemClick(kWhole);
      ctx->Yield(2);
      const auto restored = RenderedText(ctx);
      IM_CHECK(restored.find("Captured: Whole sky | P|B|D") != std::string::npos);
      IM_CHECK(restored.find("Scene or ROI changed") == std::string::npos);
      IM_CHECK(list.Selection());
      IM_CHECK(*list.Selection() == std::string("C0:3-5"));
      IM_CHECK(list.Payload() == held);
      IM_CHECK(list.Csv("captured") == before);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "analyze_workspace_v2", "real_run_rereads_pbd_from_one_completed_engine_frame");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(StartServer(ctx));
      IM_CHECK(gui::g_state.sim_state == gui::GuiState::SimState::kIdle);
      IM_CHECK(!Enabled(ctx, kRun));
      IM_CHECK(OnboardingHelp(ctx, kRun, "Render the scene with Run first."));
      IM_CHECK(!gui::DoAnalyze());
      IM_CHECK(!gui::g_state.analysis.started);
      gui::g_state.sim.infinite = false;
      gui::g_state.sim.ray_num_millions = 0.125f;
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      gui::g_state.dirty = false;  // This harness has no auto-commit tick.
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      gui::g_state.analysis.list.SetBudget(0.125f, false);
      ctx->SetRef(kList);
      IM_CHECK(Enabled(ctx, kRun));
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      auto& list = gui::g_state.analysis.list;
      IM_CHECK(Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"));
      IM_CHECK(CaptureWorkspace(ctx, "sun_completed_run_reenabled.png"));
      IM_CHECK(gui::ExportAnalysisResultsCsv(GuiTestTempPath("sun_completed.csv"), list.Csv("Sun completed")));
      IM_CHECK(list.Payload());
      IM_CHECK(!list.Payload()->entries.empty());
      const auto generation = list.Payload()->info.snapshot_generation;
      LUMICE_RayCount rays_before = 0;
      IM_CHECK_EQ(LUMICE_GetSimRayCount(gui::g_server, &rays_before), LUMICE_OK);
      IM_CHECK(rays_before > 0);
      IM_CHECK(SameRowsAsFrame(7));
      ctx->SetRef(kList);
      ctx->ItemClick("P");
      ctx->Yield(3);
      IM_CHECK(SameRowsAsFrame(6));
      ctx->ItemClick("B");
      ctx->Yield(3);
      IM_CHECK(SameRowsAsFrame(4));
      ctx->ItemClick("D");
      ctx->Yield(3);
      IM_CHECK(SameRowsAsFrame(0));
      IM_CHECK(list.Csv("workspace").find("# symmetry: no symmetry") != std::string::npos);
      ctx->ItemClick("P");
      ctx->ItemClick("B");
      ctx->ItemClick("D");
      ctx->Yield(3);
      IM_CHECK(SameRowsAsFrame(7));
      IM_CHECK_EQ(list.Payload()->info.snapshot_generation, generation);
      LUMICE_RayCount rays_after = 0;
      IM_CHECK_EQ(LUMICE_GetSimRayCount(gui::g_server, &rays_after), LUMICE_OK);
      IM_CHECK_EQ(rays_after, rays_before);
      IM_CHECK(!gui::g_state.analysis_run_in_progress);
      // Reuse this server lifecycle for stale capture -> real MC -> fresh Analyze.
      // The lightweight captured fixture supplies a known inspectable literal row.
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) }, 0, generation)));
      ctx->Yield(3);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(gui::AnalysisPathPreviewActive());
      const auto captured = list.Payload();
      const auto csv = list.Csv("stale");
      gui::g_state.sun.altitude += 5;
      ctx->Yield(3);
      IM_CHECK(StaleWarningVisible(ctx));
      IM_CHECK(gui::g_state.sim_state == gui::GuiState::SimState::kModified);
      IM_CHECK(!Enabled(ctx, kRun));
      IM_CHECK(
          OnboardingHelp(ctx, kRun, "Scene changed since the last Run. Click Run in the top bar first (or Revert)."));
      IM_CHECK(RenderedText(ctx).find("Click Run in the top bar first, then Run Analyze") != std::string::npos);
      IM_CHECK(!gui::DoAnalyze());
      IM_CHECK(list.Payload() == captured);
      gui::g_state.analysis.message.clear();
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(PictureToolbarFits(ctx, false));
      IM_CHECK(WaitForWorker(ctx, [] { return !gui::WorkspaceInspector().Busy(); }));
      const auto cancelled = gui::WorkspaceInspector().Revision();
      gui::g_state.sim.infinite = false;
      gui::g_state.sim.ray_num_millions = 0.125f;
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      gui::g_state.dirty = false;  // This harness has no auto-commit tick.
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      IM_CHECK(!gui::g_state.server_session_is_analysis);
      IM_CHECK(list.Payload() == captured);
      IM_CHECK(list.Csv("stale") == csv);
      IM_CHECK(StaleWarningVisible(ctx));
      IM_CHECK(RenderedText(ctx).find("Click Run in the top bar first") == std::string::npos);
      IM_CHECK(Enabled(ctx, kRun));
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK_EQ(gui::WorkspaceInspector().Revision(), cancelled);
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      ctx->SetRef(kList);
      IM_CHECK(FullyVisible(ctx, RowRef("C0:3-5").c_str()));
      IM_CHECK(Enabled(ctx, kInspect));
      // Neither MC's new frame nor selecting the captured row revives overlays.
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(list.Payload() != captured);
      IM_CHECK(RenderedText(ctx).find("Scene or ROI changed") == std::string::npos);
      IM_CHECK(SameRowsAsFrame(7));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "analyze_workspace_v2", "run_stop_controls_keep_a_usable_partial_result");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(StartServer(ctx, /*completed_picture=*/true));
      IM_CHECK(gui::g_state.sim_state == gui::GuiState::SimState::kDone);
      OpenOptions(ctx);
      ctx->ItemClick("Until stopped");
      ClosePopup(ctx);
      IM_CHECK(gui::g_state.analysis.list.Parameters().infinite);
      IM_CHECK(ctx->ItemExists(kRun));
      IM_CHECK(!ctx->ItemExists(kStop));
      const auto run_rect = ctx->ItemInfo(kRun).RectFull;
      const float layers_x = ctx->ItemInfo(kLayers).RectFull.Min.x;
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(
          ctx,
          [] {
            LUMICE_RayCount rays = 0;
            return gui::g_state.analysis_run_in_progress && gui::g_state.analysis.list.Payload() &&
                   LUMICE_GetSimRayCount(gui::g_server, &rays) == LUMICE_OK && rays > 0;
          },
          45));
      // ItemInfo retains a disappeared item for two frames. Backend progress and
      // submitted chrome have separate clocks; wait for the visible slot itself.
      IM_CHECK(WaitFor(ctx, [&] { return Enabled(ctx, kStop) && !ctx->ItemExists(kRun); }));
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      ctx->Yield(2);
      IM_CHECK(ButtonFill(ctx, kStop, true));
      const auto stop_rect = ctx->ItemInfo(kStop).RectFull;
      IM_CHECK_EQ(stop_rect.Min.x, run_rect.Min.x);
      IM_CHECK_EQ(stop_rect.GetWidth(), run_rect.GetWidth());
      IM_CHECK_EQ(ctx->ItemInfo(kLayers).RectFull.Min.x, layers_x);
      ctx->ItemClick(kStop);
      IM_CHECK(WaitFor(ctx, [] { return !gui::g_stop_inflight.load(); }, 45));
      gui::JoinPendingStop();
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.analysis.started);
      IM_CHECK(!gui::g_state.analysis_run_in_progress);
      IM_CHECK(gui::g_state.analysis.list.Payload());
      IM_CHECK(!gui::g_state.analysis.list.Payload()->entries.empty());
      IM_CHECK(WaitFor(ctx, [&] { return Enabled(ctx, kRun) && !ctx->ItemExists(kStop); }));
      ctx->ItemClick(kWhole);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.sim_state == gui::GuiState::SimState::kDone);
      IM_CHECK(Enabled(ctx, kRun));
      const auto held = gui::g_state.analysis.list.Payload();
      ctx->Yield(4);
      IM_CHECK(gui::g_state.analysis.list.Payload() == held);
      ctx->SetRef(kList);
      IM_CHECK(Enabled(ctx, "analysis_export/csv/###command"));
      IM_CHECK(!gui::g_state.analysis.inspector_open);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_outline", "on_demand_preview_uploads_selected_atlas_to_main_canvas");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      g_probe.upload_picture = true;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Display().lamp_preview && !runtime.SelectedLampResult());
      ctx->ItemClick(kInspect);
      ctx->SetRef("//Path Inspector");
      ctx->Yield(3);
      IM_CHECK(state.analysis.inspector_open && runtime.Capabilities().has_distance_profile);
      IM_CHECK(runtime.Display().lamp_preview);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const auto capture = runtime.SelectedLampResult();
      const auto plot = ctx->ItemInfo("**/distance_brush").RectFull;
      ctx->MouseMoveToPos({ plot.Min.x + plot.GetWidth() * 0.2f, plot.GetCenter().y });
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos({ plot.Min.x + plot.GetWidth() * 0.7f, plot.GetCenter().y });
      ctx->MouseUp(ImGuiMouseButton_Right);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      const auto axis = *pres::LampDistanceAxisRange(*runtime.DistanceProfile(), runtime.Display().distance_scale);
      IM_CHECK(runtime.LampSlice().lower_m > axis[0] && runtime.LampSlice().upper_m < axis[1]);
      IM_CHECK(runtime.SelectedLampResult() == capture);
      const auto query = runtime.LampQueryResult();
      IM_CHECK(query && query->Layer().Valid());
      IM_CHECK(gui::AnalyzeMainCanvasLayers().show_path_density && runtime.Display().lamp_outline);
      IM_CHECK(WaitForWorker(ctx, [&] { return gui::g_preview.PathRasterTextureForTest() != 0; }));
      // Read the texture consumed by Render, after the workspace's native upload.
      bool uploaded = false;
      std::string upload_diagnostic = "frame observer did not run";
      g_frame_observer.before_swap = [&] {
        const auto texture = gui::g_preview.PathRasterTextureForTest();
        if (!texture || gui::g_preview.PathRasterLayoutForTest() != pres::SkyRasterLayout::kEqualSolidAngleAtlas) {
          upload_diagnostic = "texture=" + std::to_string(texture) +
                              " layout=" + std::to_string(static_cast<int>(gui::g_preview.PathRasterLayoutForTest())) +
                              " layer valid=" + std::to_string(runtime.PathRaster().Valid()) +
                              " status=" + runtime.LampPreviewStatus();
          return;
        }
        GLint previous = 0, pack = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
        constexpr GLenum kPackFields[]{ GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS,
                                        GL_PACK_SWAP_BYTES };
        GLint previous_pack[5];
        for (size_t i = 0; i < 5; ++i) {
          glGetIntegerv(kPackFields[i], &previous_pack[i]);
          glPixelStorei(kPackFields[i], i == 0 ? 4 : 0);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, texture);
        GLint width = 0, height = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        uploaded = width == 256 && height == 128;
        if (uploaded) {
          std::vector<float> pixels(query->atlas.count);
          glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_FLOAT, pixels.data());
          const double maximum = runtime.LampReferenceResult()->sky_max_per_sr;
          const auto error = glGetError();
          upload_diagnostic = "texture=" + std::to_string(texture) + " dimensions=" + std::to_string(width) + "x" +
                              std::to_string(height) + " maximum=" + std::to_string(maximum) +
                              " events=" + std::to_string(runtime.SelectedLampResult()->summary.events) +
                              " GL error=" + std::to_string(error);
          uploaded = maximum > 0 && error == GL_NO_ERROR;
          for (size_t i = 0; i < pixels.size(); ++i) {
            uploaded &= pixels[i] == static_cast<float>(query->atlas.sky_per_sr[i] / maximum);
          }
        }
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
        glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
        for (size_t i = 0; i < 5; ++i) {
          glPixelStorei(kPackFields[i], previous_pack[i]);
        }
      };
      ctx->Yield();
      g_frame_observer = {};
      ctx->LogInfo("Lamp upload: %s", upload_diagnostic.c_str());
      IM_CHECK(uploaded);
      ctx->SetRef(kList);
      ToggleCanvasLayer(ctx, "path");
      ctx->Yield(2);
      IM_CHECK(!runtime.Display().lamp_preview && !gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(state.analysis.inspector_open && runtime.DistanceProfile());
      IM_CHECK(runtime.SelectedLampResult() == capture);
      const auto frozen_profile = runtime.DistanceProfile()->summary.run;
      state.lamp.distance += 1;
      state.MarkStructHardDirty();
      ctx->Yield(3);
      IM_CHECK(state.analysis.inspector_open && state.analysis.list.Selection());
      IM_CHECK(runtime.SelectedLampResult() == capture);
      IM_CHECK(runtime.DistanceProfile()->summary.run == frozen_profile);
      IM_CHECK(!gui::AnalysisPathPreviewActive() && !gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(RenderedText(ctx).find("Scene changed. Inspecting the captured scene") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_inspector_frozen_scene.png"));
      state.use_lamp = false;
      ctx->Yield(3);
      IM_CHECK(!state.analysis.inspector_open && !state.analysis.list.Selection());
      IM_CHECK(!runtime.SelectedLampResult());
    };
  }
  for (const char* name : { "whole_first_direct_double", "whole_eighth_direct_double", "point_first_direct_double",
                            "point_eighth_direct_double" }) {
    auto* test = IM_REGISTER_TEST(engine, "lamp_selection", name);
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      auto& list = state.analysis.list;
      auto& runtime = gui::WorkspaceInspector();
      state.use_lamp = true;
      state.lamp.distance = 20;
      state.lamp.altitude = 12;
      g_probe.upload_picture = true;
      const std::string name = ctx->Test->Name;
      const bool point = name.find("point") == 0, eighth = name.find("eighth") != std::string::npos;
      auto payload = std::make_shared<pres::AnalysisListPayload>(
          *Payload({ Entry("C0:3-5", 100), Entry("C0:1-2", 90, 0, 0, { 1, 2 }), Entry("C0:3-4", 80, 0, 0, { 3, 4 }),
                     Entry("C0:4-5", 70, 0, 0, { 4, 5 }), Entry("C0:4-6", 60, 0, 0, { 4, 6 }),
                     Entry("C0:5-6", 50, 0, 0, { 5, 6 }), Entry("C0:1-3", 40, 0, 0, { 1, 3 }),
                     Entry("C0:3-6", 30, 0, 0, { 3, 6 }) }));
      if (point) {
        list.SetRegion(pres::AnalysisRegion::kPoint);
        list.SetConeCenter({ -1, 0, 0 }, true);
        payload->info.roi_mode = LUMICE_RAYPATH_ROI_CONE;
      }
      IM_CHECK(InstallPayload(ctx, payload));
      ctx->Yield(3);
      IM_CHECK(!list.Selection());
      const std::string target = eighth ? "C0:3-6" : "C0:3-5";
      const auto row = RowRef(target.c_str());
      const auto first = ctx->ItemInfo(RowRef("C0:3-5").c_str()).RectFull;
      const auto last = ctx->ItemInfo(RowRef("C0:3-6").c_str()).RectFull;
      auto* host = ActiveWindow("##AnalyzeShareList");
      const float table_bottom = ImGui::TableFindByID(host->GetID("analysis_records"))->OuterRect.Max.y;
      const auto stable = [&] {
        return ctx->ItemInfo(RowRef("C0:3-5").c_str()).RectFull.Min.y == first.Min.y &&
               ctx->ItemInfo(RowRef("C0:3-6").c_str()).RectFull.Min.y == last.Min.y &&
               ImGui::TableFindByID(host->GetID("analysis_records"))->OuterRect.Max.y == table_bottom;
      };
      IM_CHECK(FullyVisible(ctx, row.c_str()));
      IM_CHECK(CaptureWorkspace(ctx, (name + "_before.png").c_str()));
      ctx->MouseMoveToPos(ctx->ItemInfo(row.c_str()).RectFull.GetCenter());
      // Keep the physical target unchanged across the two presses, 150 ms apart
      // at the correctness pool's 60 Hz. ItemDoubleClick may re-aim between clicks.
      const auto advance_press_frames = [&](int count) {
        for (int frame = 0; frame < count; ++frame) {
          ImGuiTestEngine_SetDeltaTime(ctx->Engine, 1.0f / 60);
          ctx->Yield();
        }
      };
      ctx->Inputs->MouseButtonsValue = 1;
      advance_press_frames(3);
      ctx->Inputs->MouseButtonsValue = 0;
      advance_press_frames(6);
      const double first_press = ImGui::GetIO().MouseClickedTime[0];
      const bool single_preview = list.Selection() && *list.Selection() == target && !state.analysis.inspector_open;
      ctx->Inputs->MouseButtonsValue = 1;
      advance_press_frames(1);
      const double press_gap = ImGui::GetIO().MouseClickedTime[0] - first_press;
      IM_CHECK(ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));
      IM_CHECK(single_preview && std::abs(press_gap - .15) < .001);
      ctx->Inputs->MouseButtonsValue = 0;
      ctx->Yield(3);
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK(runtime.Input().faces == (eighth ? std::vector<int>{ 3, 6 } : std::vector<int>{ 3, 5 }));
      IM_CHECK(stable());
      ctx->LogInfo("Stationary double-click: %s gap=%.3fs first_y=%.1f eighth_y=%.1f selected=%s", name.c_str(),
                   press_gap, first.GetCenter().y, last.GetCenter().y, list.Selection()->c_str());
      IM_CHECK(CaptureWorkspace(ctx, (name + "_opened.png").c_str()));
      state.analysis.inspector_open = false;
      ctx->Yield(2);
      runtime.CancelLampPreview();
      ctx->Yield(2);
      IM_CHECK(stable());
      IM_CHECK(runtime.LampPreviewStatus().find("MC sample stopping") != std::string::npos ||
               runtime.LampPreviewStatus().find("MC sample cancelled") != std::string::npos);
      // Cancellation is immediate; its worker may still be draining under load.
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.SelectedLampBusy() && !runtime.LampQueryBusy(); }));
      IM_CHECK(stable());
      ctx->SetRef(kList);
      IM_CHECK(Enabled(ctx, "**/retry_lamp_preview/###command"));
      IM_CHECK(CaptureWorkspace(ctx, (name + "_cancelled.png").c_str()));
      ctx->ItemClick("**/retry_lamp_preview/###command");
      IM_CHECK(stable());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.SelectedLampBusy() && !runtime.LampQueryBusy(); }));
      IM_CHECK(stable());
      // Switching and single-click preview must retain both row origins too.
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(eighth ? "C0:3-5" : "C0:3-6").c_str());
      IM_CHECK(!state.analysis.inspector_open && stable());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(stable());
      IM_CHECK(OnboardingHelp(ctx, ICON_FA_CIRCLE_INFO "##analysis_measure", "direct integration is bypassed"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_outline", "layers_hover_and_roi_remain_read_only");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      state.lamp.has_z_min = state.lamp.has_z_max = true;
      state.lamp.z_min = -1;
      state.lamp.z_max = 20;
      state.lamp.range = 80;
      state.lamp.beam_enabled = true;
      state.renderer.lens_type = gui::kLensTypeDualFisheyeEqualArea;
      g_probe.upload_picture = true;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.Snapshot().lamp && !runtime.Snapshot().lamp->lines.empty());
      IM_CHECK(runtime.Display().lamp_outline && !runtime.Display().eye_adjacent);
      IM_CHECK(Enabled(ctx, kInspect));
      ctx->SetRef("//##AnalyzePanorama");
      IM_CHECK(OnboardingHelp(ctx, ICON_FA_CIRCLE_INFO "##lamp_outline_model", "Ideal omnidirectional point source"));
      IM_CHECK(RenderedText(ctx).find("Beam cone ignored (beam enabled)") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_outline_beam_help.png", true));
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      ctx->Yield(2);
      IM_CHECK(DrawnAscii(*ActiveWindow("##AnalyzePanorama")->DrawList).find("Idealomnidirectionalpointsource") ==
               std::string::npos);
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(Enabled(ctx, "###lamp_outline") && Enabled(ctx, "###eye_adjacent"));
      IM_CHECK(!ctx->ItemInfo("###blur", ImGuiTestOpFlags_NoError).ID);
      ctx->ItemClick("###eye_adjacent");
      ClosePopup(ctx);
      IM_CHECK(runtime.Display().eye_adjacent);
      const auto overlay = runtime.Snapshot().lamp;
      ToggleCanvasLayer(ctx, "lamp_outline");
      IM_CHECK(!runtime.Display().lamp_outline);
      ToggleCanvasLayer(ctx, "lamp_outline");
      IM_CHECK(runtime.Display().lamp_outline && runtime.Snapshot().lamp == overlay);
      ctx->SetRef("//##AnalyzePanorama");
      const auto rect = ctx->ItemInfo("mc_picture").RectFull;
      const auto& vp = gui::g_panorama_vp;
      const auto view = gui::PreviewAnnotationView(state, vp.vp_w, vp.vp_h);
      bool hovered = false;
      for (const auto& line : overlay->lines) {
        for (const auto& sky : line.sky) {
          const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                   -static_cast<float>(sky[2]) };
          float x = 0, y = 0;
          int valid = 0;
          LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
          const ImVec2 point(rect.Min.x + x / vp.dpi_scale_x, rect.Min.y + y / vp.dpi_scale_y);
          // Stay clear of the persistent legend; one real visible segment suffices.
          if (!valid || !rect.Contains(point) || point.y < rect.Min.y + 250) {
            continue;
          }
          ctx->MouseMoveToPos(point);
          ctx->Yield(2);
          if (RenderedText(ctx).find("observer distance") != std::string::npos) {
            hovered = true;
            ctx->MouseClick(0);
            ctx->Yield(2);
            break;
          }
        }
        if (hovered || ctx->IsError()) {
          break;
        }
      }
      IM_CHECK(hovered);
      IM_CHECK(!runtime.Model().Selection().arc && !runtime.Model().Selection().sky);
      IM_CHECK(!runtime.Busy() && runtime.Snapshot().profiles.empty());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_outline_clipped.png"));
      state.renderer.lens_type = gui::kLensTypeFisheyeEqualArea;
      state.renderer.fov = 120;
      ctx->ItemClick(kPoint);
      ctx->Yield(3);
      IM_CHECK(DragLampMarkerAndCamera(ctx));
      state.lamp.z_min = 1;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Display().eye_adjacent);
      ctx->ItemClick(kLayers);
      ctx->SetRef("//$FOCUSED");
      IM_CHECK(!Enabled(ctx, "###eye_adjacent"));
      ctx->MouseMove("###eye_adjacent");
      ctx->Yield(3);
      IM_CHECK(RenderedText(ctx).find("does not contain the observer") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_outline_observer_outside.png"));
      ClosePopup(ctx);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_discovery", "held_marker_and_orbit_keep_independent_ownership");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      IM_CHECK(StartServer(ctx, true));
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      state.renderer.lens_type = gui::kLensTypeFisheyeEqualArea;
      state.renderer.fov = 120;
      g_probe.upload_picture = true;
      ctx->ItemClick(kPoint);
      ctx->Yield(3);
      IM_CHECK(DragLampMarkerAndCamera(ctx));
      IM_CHECK(CaptureWorkspace(ctx, "lamp_held_gestures.png"));
      // The frozen Lamp guard also applies while the live document shows Sun.
      state.use_lamp = false;
      ctx->Yield(3);
      IM_CHECK(DragLampMarkerAndCamera(ctx));
      IM_CHECK(CaptureWorkspace(ctx, "frozen_lamp_sun_held_gestures.png"));
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(!state.analysis.inspector_open);
    };
  }
  for (const char* name : { "open_inspector", "closed_inspector", "no_selection" }) {
    auto* test = IM_REGISTER_TEST(engine, "lamp_roi_hold", name);
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      auto& list = state.analysis.list;
      auto& runtime = gui::WorkspaceInspector();
      state.use_lamp = true;
      state.lamp.distance = 20;
      state.lamp.altitude = 12;
      g_probe.upload_picture = true;
      ctx->ItemClick(kPoint);
      ctx->SetRef("//##AnalyzePanorama");
      const auto picture = ctx->ItemInfo("mc_picture").RectFull;
      const auto center = picture.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      const auto original = list.Parameters().cone_center;
      auto row = Entry("C0:3-5", 60);
      row.ring_count = 30;
      row.ring_energy[0] = 20;
      row.ring_energy[10] = 40;
      auto payload = std::make_shared<pres::AnalysisListPayload>(*Payload({ row }));
      payload->info.roi_mode = LUMICE_RAYPATH_ROI_CONE;
      payload->info.cone_ring_count = 30;
      payload->info.cone_radius_rad = static_cast<float>(15 * 3.141592653589793 / 180);
      IM_CHECK(InstallPayload(ctx, payload));
      const std::string name = ctx->Test->Name;
      const bool selected = name != "no_selection", open = name == "open_inspector";
      if (selected) {
        ctx->SetRef(kList);
        ctx->ItemDoubleClick(RowRef("C0:3-5").c_str());
        IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
        runtime.Apply({ gui::InspectorEdit::Kind::kDistanceBrush, 0, 0, false, { 4, 8, 0 } });
        if (open) {
          ctx->WindowMove("//Path Inspector", ImVec2(10, 620));
          ctx->WindowResize("//Path Inspector", ImVec2(650, 350));
        } else {
          ctx->WindowClose("//Path Inspector");
        }
        ctx->Yield(3);
      }
      const auto revision = runtime.Revision();
      const auto sample = runtime.SelectedLampResult();
      const auto slice = runtime.LampSlice();
      const auto camera = std::make_pair(state.renderer.azimuth, state.renderer.elevation);
      std::ofstream record(GuiTestTempPath(("lamp_roi_hold_" + name + ".tsv").c_str()));
      record << "press\tstep\tx\ty\tcenter_x\tcenter_y\tcenter_z\tazimuth\televation\tselected\topen\trevision\n";
      ImVec2 cursor = center;
      auto previous = original;
      for (int press = 0; press < 2; ++press) {
        ctx->MouseMoveToPos(cursor);
        ctx->MouseDown(0);
        ctx->Yield(2);
        for (int step = 0; step < 3; ++step) {
          cursor.x += 17;
          cursor.y += 6;
          ctx->MouseMoveToPos(cursor);
          ctx->Yield(3);
          const auto current = list.Parameters().cone_center;
          const auto& vp = gui::g_panorama_vp;
          const auto view = gui::PreviewAnnotationView(state, vp.vp_w, vp.vp_h);
          const auto pixel = gui::PreviewPointToCanvasPixel(cursor.x - picture.Min.x, cursor.y - picture.Min.y,
                                                            vp.dpi_scale_x, vp.dpi_scale_y, vp.vp_w, vp.vp_h);
          std::array<float, 3> expected{};
          int valid = 0;
          const bool follows =
              pixel && LUMICE_UnprojectPixel(&view, pixel->px, pixel->py, expected.data(), &valid) == LUMICE_OK &&
              valid && current == expected;
          record << press << '\t' << step << '\t' << cursor.x << '\t' << cursor.y << '\t' << current[0] << '\t'
                 << current[1] << '\t' << current[2] << '\t' << state.renderer.azimuth << '\t'
                 << state.renderer.elevation << '\t' << list.Selection().has_value() << '\t'
                 << state.analysis.inspector_open << '\t' << runtime.Revision() << '\n';
          if (!follows || current == previous ||
              camera != std::make_pair(state.renderer.azimuth, state.renderer.elevation) ||
              list.Selection().has_value() != selected || state.analysis.inspector_open != open ||
              runtime.Revision() != revision) {
            ctx->MouseUp(0);
            IM_ERRORF("ROI hold lost ownership or frozen inspection: press=%d step=%d", press, step);
            return;
          }
          previous = current;
        }
        ctx->MouseUp(0);
        ctx->Yield(2);
      }
      IM_CHECK(list.Payload()->info.snapshot_generation == payload->info.snapshot_generation);
      IM_CHECK(runtime.SelectedLampResult() == sample && runtime.LampSlice() == slice);
      IM_CHECK(CaptureWorkspace(ctx, ("lamp_roi_hold_" + name + ".png").c_str()));
      ctx->SetRef(kList);
      ctx->ItemClick(kWhole);
      ctx->ItemClick(kPoint);
      OpenOptions(ctx);
      ctx->ItemInputValue("**/##Radius_input", 15.0f);
      ClosePopup(ctx);
      IM_CHECK_EQ(list.Display().display_total, 60);
      IM_CHECK(runtime.SelectedLampResult() == sample && runtime.LampSlice() == slice);
      IM_CHECK_EQ(runtime.Revision(), revision);
      // Restore the captured location through the same public Alt placement route.
      ctx->MouseMoveToPos(center);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(3);
      IM_CHECK(list.Parameters().cone_center == original);
      IM_CHECK(RenderedText(ctx).find("Scene or ROI changed") == std::string::npos);
      if (selected) {
        ctx->SetRef(kList);
        IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
        ctx->ItemClick(kClear);
        ctx->Yield(3);
        IM_CHECK(!list.Selection() && runtime.Input().faces.empty());
        IM_CHECK(RenderedText(ctx).find("frozen result") == std::string::npos);
      }
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_layout", "first_open_keeps_sky_and_distance_interactive");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      const ScopedWindowBasis window_basis(ctx);
      g_probe.park_inspector = false;
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      state.layers = { gui::Layer{ 0, { gui::EntryCard{ 1 } } } };
      state.lamp.distance = 20;
      state.lamp.altitude = 12;
      state.lamp.radius = 0.15f;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.03f;
      IM_CHECK(StartServer(ctx));
      ctx->ItemClick("//##TopBar/" ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      ctx->ItemClick(kWhole);
      state.analysis.list.SetBudget(0.05f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      const auto& rows = state.analysis.list.Payload()->entries;
      const auto row = std::find_if(rows.begin(), rows.end(), [](const auto& e) {
        return e.chain_len == 1 && e.chain[0].segment_len == 2 && e.chain[0].segment[0] == 3 &&
               e.chain[0].segment[1] == 5;
      });
      IM_CHECK(row != rows.end());
      auto& runtime = gui::WorkspaceInspector();
      for (const auto size : { ImVec2(1600, 980), ImVec2(1280, 800), ImVec2(1024, 720) }) {
        const auto check = [&] {
          IM_CHECK(Resize(ctx, static_cast<int>(size.x), static_cast<int>(size.y)));
          // Simulate a fresh layout without the harness's usual Inspector parking.
          if (auto* window = ImGui::FindWindowByName("Path Inspector")) {
            window->SetWindowPosAllowFlags |= ImGuiCond_FirstUseEver;
            window->SetWindowSizeAllowFlags |= ImGuiCond_FirstUseEver;
          }
          ctx->SetRef(kList);
          ctx->ItemDoubleClick(RowRef(row->display).c_str());
          // First-use window geometry is independent of a prior case's manual pane split.
          runtime.Apply({ gui::InspectorEdit::Kind::kSplit, 0, 0, false, { .77, .40, .5 } });
          IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
          auto* window = ActiveWindow("Path Inspector");
          IM_CHECK(window && runtime.DistanceProfile());
          const auto position = window->Pos, extent = window->Size;
          const auto* viewport = ImGui::GetMainViewport();
          IM_CHECK(std::abs(extent.x - std::min(gui::UiPx(1040), viewport->WorkSize.x * .75f)) <= 1);
          IM_CHECK(std::abs(extent.y - std::min(gui::UiPx(600), viewport->WorkSize.y * .65f)) <= 1);
          if (size.x == 1600) {
            IM_CHECK(std::abs(runtime.Display().splits[1] - .40) < .02);
          }

          const ImRect work_area{ viewport->WorkPos, ImVec2(viewport->WorkPos.x + viewport->WorkSize.x,
                                                            viewport->WorkPos.y + viewport->WorkSize.y) };
          IM_CHECK(work_area.Contains(window->Rect()));
          const auto* sky = ActiveWindow("##AnalyzePanorama");
          IM_CHECK(sky);
          // The stacked Lamp panes may cover the center; retain the upper sky.
          const ImVec2 upper_sky{ sky->Rect().GetCenter().x, sky->Rect().Min.y + sky->Rect().GetHeight() * .2f };
          IM_CHECK(!window->Rect().Contains(upper_sky));
          const auto* list_window = ActiveWindow("##AnalyzeShareList");
          // The larger companion may cover the list's left edge on small screens;
          // retain the row centers for selection while keeping the upper sky exposed.
          IM_CHECK(list_window && window->Rect().Max.x < list_window->Rect().GetCenter().x);
          IM_CHECK(FullyVisible(ctx, "//Path Inspector/**/distance_brush"));
          IM_CHECK(FullyVisible(ctx, "//Path Inspector/**/spatial_density_canvas"));
          IM_CHECK(ctx->ItemInfo("//Path Inspector/**/spatial_density_canvas").RectFull.GetHeight() >= gui::UiPx(40));
          IM_CHECK(FullyVisible(ctx, "//Path Inspector/**/Invert"));
          IM_CHECK(FullyVisible(ctx, "//Path Inspector/**/Reset"));
          ctx->SetRef("//Path Inspector");
          const auto plot = ctx->ItemInfo("**/distance_brush").RectFull;
          ctx->MouseMoveToPos({ plot.Min.x + .2f * plot.GetWidth(), plot.GetCenter().y });
          ctx->MouseDown(ImGuiMouseButton_Left);
          ctx->MouseMoveToPos({ plot.Min.x + .6f * plot.GetWidth(), plot.GetCenter().y });
          ctx->MouseUp(ImGuiMouseButton_Left);
          IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
          IM_CHECK(std::isfinite(runtime.LampSlice().upper_m));
          IM_CHECK_EQ(window->Pos.x, position.x);
          IM_CHECK_EQ(window->Pos.y, position.y);
          IM_CHECK_EQ(window->Size.x, extent.x);
          IM_CHECK_EQ(window->Size.y, extent.y);
          IM_CHECK(
              CaptureWorkspace(ctx, ("lamp_first_open_" + std::to_string(static_cast<int>(size.x)) + ".png").c_str()));
          ctx->LogInfo("First-use host %.0fx%.0f Inspector %.0f,%.0f %.0fx%.0f", size.x, size.y, position.x, position.y,
                       extent.x, extent.y);
          ctx->WindowClose("//Path Inspector");
          runtime.Apply({ gui::InspectorEdit::Kind::kDistanceReset });
          ctx->Yield(3);
        };
        check();
        if (ctx->IsError()) {
          return;
        }
      }
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "lamp_continuity", "real_reruns_keep_geometry_follow_identity_and_respect_close");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      state.layers = { gui::Layer{ 0, { gui::EntryCard{ 1 } } } };
      state.lamp.distance = 20;
      state.lamp.altitude = 12;
      state.lamp.radius = 0.15f;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.03f;
      IM_CHECK(StartServer(ctx));
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      ctx->ItemClick(kWhole);
      state.analysis.list.SetBudget(0.05f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(!state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
      auto& list = state.analysis.list;
      IM_CHECK(list.Payload() && !list.Payload()->entries.empty());
      // A common refracting class, not a transient low-count tail.
      const auto row = std::find_if(list.Payload()->entries.begin(), list.Payload()->entries.end(), [](const auto& e) {
        return e.chain_len == 1 && e.chain[0].segment_len == 2 && e.chain[0].segment[0] == 3 &&
               e.chain[0].segment[1] == 5;
      });
      IM_CHECK(row != list.Payload()->entries.end());
      ctx->SetRef(kList);
      ctx->ItemDoubleClick(RowRef(row->display).c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(state.analysis.inspector_open && runtime.SelectedLampResult());
      ctx->WindowMove("//Path Inspector", ImVec2(40, 150));
      ctx->WindowResize("//Path Inspector", ImVec2(900, 650));
      ctx->Yield(2);
      const auto position = ActiveWindow("Path Inspector")->Pos;
      const auto size = ActiveWindow("Path Inspector")->Size;
      runtime.Apply({ gui::InspectorEdit::Kind::kLampOutline, 0, 0, false });
      const auto profile = runtime.DistanceProfile();
      IM_CHECK(profile);
      ctx->ItemClick("//##AnalyzePanorama/path_display/mc/###command");
      runtime.Apply({ gui::InspectorEdit::Kind::kDistanceBrush, 0, 0, false, { 4, 8, 0 } });
      const auto retained_slice = runtime.LampSlice();
      std::ofstream continuity(GuiTestTempPath("lamp_continuity.tsv"));
      continuity.precision(17);
      continuity << "phase\tepoch\tgeneration\tselection\trevision\tfrozen_distance\tlower\tupper\tMC\tpreview\tcanvas_"
                    "preview\topen\tx\ty\tw\th\tsample\n";
      const auto record = [&](const char* phase) {
        const auto layers = gui::AnalyzeMainCanvasLayers();
        const auto* window = ActiveWindow("Path Inspector");
        continuity << phase << '\t' << state.analysis.capture->epoch << '\t'
                   << (list.Payload() ? list.Payload()->info.snapshot_generation : 0) << '\t'
                   << list.Selection().value_or("-") << '\t' << runtime.Revision() << '\t'
                   << runtime.Input().lamp->distance << '\t' << runtime.LampSlice().lower_m << '\t'
                   << runtime.LampSlice().upper_m << '\t' << layers.show_mc << '\t' << runtime.Display().lamp_preview
                   << '\t' << layers.show_path_density << '\t' << state.analysis.inspector_open << '\t'
                   << (window ? window->Pos.x : 0) << '\t' << (window ? window->Pos.y : 0) << '\t'
                   << (window ? window->Size.x : 0) << '\t' << (window ? window->Size.y : 0) << '\t'
                   << runtime.SelectedLampResult().get() << '\n';
        continuity.flush();
      };
      record("before");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_01_before.png"));
      // Infinite discovery provides an observable pending state without a timing race.
      list.SetBudget(0.05f, true);
      ctx->ItemClick(kRun);
      ctx->Yield(3);
      IM_CHECK(state.analysis.inspector_open && ActiveWindow("Path Inspector"));
      IM_CHECK(runtime.DistanceProfile() == profile);
      IM_CHECK(!gui::AnalysisPathPreviewActive() && !runtime.Display().lamp_preview);
      IM_CHECK(RenderedText(ctx).find("waiting for a complete final read") != std::string::npos);
      record("analyzing");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_02_analyzing.png"));
      ctx->ItemClick(kStop);
      IM_CHECK(WaitFor(ctx, [&] { return list.RunStatus() == pres::AnalysisRunStatus::kStopped; }, 20));
      IM_CHECK(runtime.DistanceProfile() == profile && !list.Selection());
      IM_CHECK(RenderedText(ctx).find("path presence is unresolved") != std::string::npos);
      record("stopped");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_03_stopped.png"));
      list.SetBudget(0.05f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(list.SelectedEntry() && state.analysis.inspector_open);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!runtime.Display().lamp_outline);
      IM_CHECK(runtime.Display().lamp_preview && gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_mc);
      IM_CHECK(runtime.LampSlice() == retained_slice && runtime.PathRaster().Valid());
      ctx->Yield(2);
      IM_CHECK(gui::g_preview.PathRasterTextureForTest() != 0);
      IM_CHECK(ActiveWindow("Path Inspector")->Pos.x == position.x &&
               ActiveWindow("Path Inspector")->Pos.y == position.y);
      IM_CHECK(ActiveWindow("Path Inspector")->Size.x == size.x && ActiveWindow("Path Inspector")->Size.y == size.y);
      IM_CHECK(ImGui::GetCurrentContext()->NavWindow->RootWindow != ActiveWindow("Path Inspector"));
      record("followed");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_04_followed.png"));
      // A real distance drag continues to publish new preview data after following.
      const auto previous_query = runtime.LampQueryResult();
      ctx->SetRef("//Path Inspector");
      const auto plot = ctx->ItemInfo("**/distance_brush").RectFull;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + plot.GetWidth() * 0.65f, plot.GetCenter().y));
      ctx->MouseDown(ImGuiMouseButton_Right);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + plot.GetWidth() * 0.85f, plot.GetCenter().y));
      ctx->MouseUp(ImGuiMouseButton_Right);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(!(runtime.LampSlice() == retained_slice));
      IM_CHECK(runtime.LampQueryResult() && runtime.LampQueryResult() != previous_query);
      IM_CHECK(runtime.PathRaster().Valid() && gui::AnalyzeMainCanvasLayers().show_path_density);
      ctx->Yield(2);
      IM_CHECK(gui::g_preview.PathRasterTextureForTest() != 0);
      record("distance_drag");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_04b_distance_drag.png"));
      ctx->ItemClick("//##AnalyzePanorama/path_display/path/###command");
      IM_CHECK(!runtime.Display().lamp_preview);
      record("preview_off");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_04c_preview_off.png"));
      runtime.CancelLampPreview();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->ItemClick("//##AnalyzeShareList/**/retry_lamp_preview/###command");
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(runtime.DistanceProfile() && !runtime.LampPreviewCancelled());
      IM_CHECK(!runtime.Display().lamp_preview && !gui::AnalyzeMainCanvasLayers().show_path_density);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_04d_hidden_retry.png"));
      const auto frozen_distance = runtime.Input().lamp->distance;
      state.lamp.distance += 5;
      state.MarkStructHardDirty();
      ctx->Yield(3);
      IM_CHECK(state.analysis.inspector_open && !gui::AnalysisPathPreviewActive());
      IM_CHECK(!runtime.Display().lamp_preview);
      IM_CHECK(runtime.Input().lamp->distance == frozen_distance);
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      IM_CHECK(state.analysis.inspector_open && runtime.Input().lamp->distance == frozen_distance);
      record("scene_edit_then_render");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_05_run_keeps_frozen.png"));
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(list.SelectedEntry() && state.analysis.inspector_open);
      IM_CHECK(runtime.Input().lamp->distance == state.lamp.distance);
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(ActiveWindow("Path Inspector")->Pos.x == position.x && ActiveWindow("Path Inspector")->Size.x == size.x);
      IM_CHECK(!runtime.Display().lamp_preview && !gui::AnalyzeMainCanvasLayers().show_path_density);
      record("new_scene_followed");
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_06_new_lamp.png"));
      // Remove that physical class through the product filter command, then let
      // the real engine's natural completion establish absence from this run.
      ctx->SetRef(kList);
      ctx->ItemClick(kExclude);
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(state.analysis.inspector_open && !list.Selection() && runtime.Input().faces.empty());
      IM_CHECK(RenderedText(ctx).find("not found in this completed run") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_12_real_excluded.png"));
      IM_CHECK(list.Payload() && !list.Payload()->entries.empty());
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(list.Payload()->entries.front().display).c_str());
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      IM_CHECK(state.analysis.inspector_open && list.SelectedEntry() && !runtime.Input().faces.empty());
      // Close through the actual title-bar control while discovery owns pending follow.
      list.SetBudget(0.05f, true);
      ctx->ItemClick(kRun);
      ctx->Yield(2);
      ctx->WindowClose("//Path Inspector");
      ctx->Yield(3);
      IM_CHECK(!state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
      IM_CHECK(!runtime.SelectedLampResult() && !runtime.LampQueryResult());
      ctx->ItemClick(kStop);
      IM_CHECK(WaitFor(ctx, [&] { return list.RunStatus() == pres::AnalysisRunStatus::kStopped; }, 20));
      list.SetBudget(0.05f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(!state.analysis.inspector_open && !ActiveWindow("Path Inspector") && !list.Selection());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_07_closed.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_continuity", "missing_ambiguous_failure_and_empty_hosts_remain_honest");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 60), Entry("C0:1-2", 30, 0, 0, { 1, 2 }) })));
      ctx->SetRef(kList);
      ctx->ItemDoubleClick(RowRef("C0:3-5").c_str());
      auto& runtime = gui::WorkspaceInspector();
      IM_CHECK(WaitForWorker(ctx, [&] { return !runtime.Busy(); }));
      ctx->WindowMove("//Path Inspector", ImVec2(30, 180));
      auto& list = state.analysis.list;
      const auto rerun = [&](const std::shared_ptr<const pres::AnalysisListPayload>& result) {
        bool installed = false;
        g_frame_observer.before_swap = [&] {
          if (!installed) {
            installed = true;
            gui::CaptureAnalysisScene(state, list.BuildRequest());
            gui::FinishAnalysisRun(state, result, false);
          }
        };
        ctx->Yield();
        g_frame_observer = {};
        ctx->Yield(3);
      };
      rerun({});
      IM_CHECK(state.analysis.inspector_open && runtime.Input().faces == std::vector<int>({ 3, 5 }));
      IM_CHECK(RenderedText(ctx).find("final read failed") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_08_failed.png"));
      rerun(Payload({ Entry("other", 30, 0, 0, { 1, 2 }) }));
      IM_CHECK(state.analysis.inspector_open && !list.Selection() && runtime.Input().faces.empty());
      IM_CHECK(RenderedText(ctx).find("not found in this completed run") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_09_missing.png"));
      ctx->ItemClick(RowRef("other").c_str());
      ctx->Yield(3);
      IM_CHECK(runtime.Input().faces == std::vector<int>({ 1, 2 }) && state.analysis.inspector_open);
      ctx->ItemClick("B");
      ctx->Yield(3);
      IM_CHECK(!list.Selection() && state.analysis.inspector_open && runtime.Input().faces.empty());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_10_empty.png"));
      rerun({});
      IM_CHECK(state.analysis.inspector_open && runtime.Input().faces.empty());
      IM_CHECK(RenderedText(ctx).find("No frozen path selected") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_13_empty_failed.png"));
      // Restore the full physical reduction, then present duplicate physical candidates.
      list.SetReadSymmetry(7);
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 60) })));
      list.Select("C0:3-5");
      ctx->Yield(3);
      rerun(Payload({ Entry("one", 20), Entry("two", 10) }));
      IM_CHECK(state.analysis.inspector_open && runtime.Input().faces.empty() && !list.Selection());
      IM_CHECK(RenderedText(ctx).find("cannot be identified uniquely") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_continuity_11_ambiguous.png"));
      state.use_lamp = false;
      ctx->Yield(3);
      IM_CHECK(!state.analysis.inspector_open && !ActiveWindow("Path Inspector"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_discovery", "stop_before_first_poll_and_retired_stop_are_fenced");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.use_lamp = true;
      IM_CHECK(StartServer(ctx, true));
      state.analysis.list.SetRegion(pres::AnalysisRegion::kWholeSky);
      state.analysis.list.SetBudget(1, true);
      IM_CHECK(gui::DoAnalyze());
      gui::g_server_poller.Stop();
      gui::g_server_poller.InvalidateAnalysisResult();
      IM_CHECK(!state.analysis.list.Payload());
      ctx->Yield(2);
      IM_CHECK(RenderedText(ctx).find("waiting for the first result") != std::string::npos);
      IM_CHECK(RenderedText(ctx).find("No analysis yet") == std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_waiting_first_frame.png"));
      ctx->ItemClick(kStop);
      // Do not join here: normal frame synchronization must consume the ready Stop.
      IM_CHECK(WaitFor(ctx, [&] { return state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kStopped; }, 20));
      IM_CHECK(CheckStoppedAnalysis(ctx));
      IM_CHECK(!state.analysis.list.Payload()->entries.empty());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_early_stop.png"));
      std::ofstream(GuiTestTempPath("lamp_early_stop.csv")) << state.analysis.list.Csv("early-stop");
      state.analysis.list.SetBudget(1, true);
      IM_CHECK(gui::DoAnalyze());
      gui::g_server_poller.Stop();
      gui::DoStop();
      // Replace the document/capture before consuming the async completion. The
      // pending stop's identity must reject its final frame and status update.
      gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest());
      const auto replacement = state.analysis.capture;
      gui::JoinPendingStop();
      IM_CHECK(state.analysis.capture == replacement);
      IM_CHECK(!state.analysis.list.Payload());
      IM_CHECK(state.analysis.list.RunStatus() == pres::AnalysisRunStatus::kRunning);
      state.analysis.started = false;
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_discovery", "rejected_initial_request_shows_error_without_payload");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      gui::g_state.use_lamp = true;
      IM_CHECK(StartServer(ctx, true));
      auto& list = gui::g_state.analysis.list;
      list.SetRegion(pres::AnalysisRegion::kPoint);
      list.SetConeCenter({ 0, 0, 0 }, true);
      IM_CHECK(!gui::DoAnalyze());
      IM_CHECK(!list.Payload());
      IM_CHECK(gui::g_state.analysis.message.find("Analyze could not start") != std::string::npos);
      ctx->Yield(2);
      IM_CHECK(RenderedText(ctx).find(gui::g_state.analysis.message) != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_initial_error.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "lamp_discovery", "real_run_freeze_selection_restart_and_source_switch");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      auto& state = gui::g_state;
      state.layers.push_back(gui::Layer{ 0, { gui::EntryCard{ 2 } } });
      auto& asymmetric = state.crystals[2];
      asymmetric.type = gui::CrystalType::kPyramid;
      asymmetric.prism_h = 1;
      asymmetric.upper_h = 0.4f;
      asymmetric.lower_h = 0.2f;
      asymmetric.upper_alpha = 28;
      asymmetric.lower_alpha = 35;
      asymmetric.face_distance[0] = 1.1f;
      state.lamp.altitude = 12;
      state.lamp.distance = 20;
      state.lamp.radius = 0.15f;
      state.lamp.range = 120;
      state.lamp.has_z_min = state.lamp.has_z_max = true;
      state.lamp.z_min = -1.6f;
      state.lamp.z_max = 30;
      state.sim.max_hits = 8;
      state.sim.infinite = false;
      state.sim.ray_num_millions = 0.03f;
      state.renderer.elevation = 12;
      state.renderer.azimuth = 0;
      ctx->SetRef(kLeft);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK(state.use_lamp);
      IM_CHECK(state.workspace.mode == gui::GuiState::WorkspaceMode::kAnalyze);
      IM_CHECK(StartServer(ctx));
      ctx->SetRef("//##TopBar");
      ctx->ItemClick(ICON_FA_PLAY " Run");
      state.dirty = false;
      IM_CHECK(WaitFor(ctx, [] { return gui::g_state.sim_state == gui::GuiState::SimState::kDone; }, 45));
      IM_CHECK(WaitFor(ctx, [] { return gui::g_preview.HasTexture(); }, 20));
      const auto serial = state.last_uploaded_texture_serial;
      const auto picture_scale = gui::g_preview.GetXyzTextureScale();
      const auto picture_width = gui::g_preview.GetTextureWidth();
      const auto picture_height = gui::g_preview.GetTextureHeight();
      IM_CHECK(serial != 0);
      ctx->SetRef(kList);
      ctx->ItemClick(kWhole);
      state.analysis.list.SetBudget(0.05f, false);
      const auto started = std::chrono::steady_clock::now();
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      auto& list = state.analysis.list;
      IM_CHECK(list.RunStatus() == pres::AnalysisRunStatus::kCompleted);
      IM_CHECK(SameRowsAsFrame(list.Parameters().symmetry));
      IM_CHECK(RenderedText(ctx).find("Discovery completed (list only).") != std::string::npos);
      IM_CHECK(Enabled(ctx, "//##TopBar/" ICON_FA_PLAY " Run"));
      IM_CHECK(CaptureWorkspace(ctx, "lamp_completed_run_reenabled.png"));
      IM_CHECK(gui::ExportAnalysisResultsCsv(GuiTestTempPath("lamp_completed.csv"), list.Csv("Lamp completed")));
      IM_CHECK(list.Payload());
      IM_CHECK(!list.Payload()->entries.empty());
      IM_CHECK(!list.Payload()->literal_entries.empty());
      IM_CHECK(!list.Selection());
      IM_CHECK(!Enabled(ctx, kInspect));
      IM_CHECK_EQ(state.last_uploaded_texture_serial, serial);
      IM_CHECK_EQ(gui::g_preview.GetXyzTextureScale(), picture_scale);
      IM_CHECK_EQ(gui::g_preview.GetTextureWidth(), picture_width);
      IM_CHECK_EQ(gui::g_preview.GetTextureHeight(), picture_height);
      const auto captured = state.analysis.capture;
      IM_CHECK(captured && captured->submitted_scene);
      IM_CHECK(captured->document.lamp == state.lamp);
      IM_CHECK_EQ(captured->document.layers[0].entries.size(), 3u);
      const auto check_members = [&] {
        const auto& payload = *list.Payload();
        std::set<std::string> seen;
        std::map<std::pair<int, std::vector<int>>, const LUMICE_RaypathHistogramEntry*> literals;
        for (const auto& literal : payload.literal_entries) {
          if (literal.chain_len != 1)
            return false;
          const auto& word = literal.chain[0];
          literals.emplace(
              std::make_pair(word.crystal_id, std::vector<int>(word.segment, word.segment + word.segment_len)),
              &literal);
        }
        double grouped_energy = 0, literal_energy = 0;
        LUMICE_RayCount grouped_count = 0, literal_count = 0;
        for (const auto& row : payload.entries) {
          if (row.chain_len != 1)
            return false;
          const auto& segment = row.chain[0];
          const auto pool = captured->core_to_pool.at(segment.crystal_id);
          LUMICE_CrystalParam crystal{};
          gui::FillCrystalParam(captured->document.crystals[pool], &crystal);
          std::vector<std::vector<int>> members;
          const std::vector<int> faces(segment.segment, segment.segment + segment.segment_len);
          if (pres::ExpandPhysicalMembers(crystal, faces, payload.entries_symmetry, members) != LUMICE_OK)
            return false;
          double energy = 0;
          LUMICE_RayCount count = 0;
          for (const auto& member : members) {
            const auto found = literals.find({ segment.crystal_id, member });
            if (found == literals.end())
              continue;
            const auto& literal = *found->second;
            if (!seen.insert(literal.display).second)
              return false;
            energy += literal.energy;
            count += literal.count;
          }
          if (std::abs(energy - row.energy) > 1e-8 * std::max(1.0, row.energy) || count != row.count)
            return false;
          grouped_energy += row.energy;
          grouped_count += row.count;
        }
        for (const auto& row : payload.literal_entries) {
          literal_energy += row.energy;
          literal_count += row.count;
        }
        ctx->LogInfo("Lamp members: symmetry=%u grouped=%zu literal=%zu energy=%.17g count=%lld other=%.17g",
                     payload.entries_symmetry, payload.entries.size(), payload.literal_entries.size(), grouped_energy,
                     static_cast<long long>(grouped_count), payload.info.other_energy);
        ctx->LogInfo("Lamp record: generation=%llu max_row_error=%.17g truncated=%d", payload.info.snapshot_generation,
                     payload.info.max_row_error, payload.info.truncated_chain_count);
        return seen.size() == payload.literal_entries.size() && grouped_count == literal_count &&
               std::abs(grouped_energy - literal_energy) <= 1e-8 * std::max(1.0, literal_energy);
      };
      IM_CHECK(check_members());
      ctx->LogInfo("Lamp whole-sky seconds=%.6f",
                   std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
      const auto whole = list.Payload();
      const auto row = whole->entries.front();
      ctx->SetRef(kList);
      ctx->ItemClick(RowRef(row.display).c_str());
      IM_CHECK(list.SelectedEntry());
      IM_CHECK(gui::AnalysisPathPreviewActive());
      IM_CHECK(!state.analysis.inspector_open);
      IM_CHECK(gui::AnalysisSelectionSummary(state).find("Wedge") != std::string::npos);
      ctx->ItemDoubleClick(RowRef(row.display).c_str());
      ctx->Yield(2);
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK(gui::WorkspaceInspector().Capabilities().has_distance_profile);
      state.analysis.inspector_open = false;
      ctx->Yield(2);
      IM_CHECK(OnboardingHelp(ctx, ICON_FA_CIRCLE_INFO "##analysis_measure", "direct integration is bypassed"));
      IM_CHECK(CaptureWorkspace(ctx, "lamp_whole_selected.png"));
      std::ofstream(GuiTestTempPath("lamp_whole.csv")) << list.Csv("interaction-evidence");
      const auto toggle_and_check = [&](const char* bit) {
        ctx->SetRef(kList);
        ctx->ItemClick(bit);
        ctx->Yield(2);
        return !list.Selection() && check_members();
      };
      IM_CHECK(toggle_and_check("P"));
      IM_CHECK(toggle_and_check("B"));
      IM_CHECK(toggle_and_check("D"));
      IM_CHECK_EQ(list.Payload()->entries_symmetry, 0);
      const auto before_point = list.Payload();
      ctx->ItemClick(kPoint);
      ctx->Yield(3);
      ctx->SetRef("//##AnalyzePanorama");
      const auto picture = ctx->ItemInfo("mc_picture").RectFull;
      const auto target = ImVec2(picture.GetCenter().x + 30, picture.GetCenter().y - 15);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseMoveToPos(target);
      ctx->MouseClick(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      IM_CHECK(list.Parameters().cone_center_valid);
      const auto center = list.Parameters().cone_center;
      list.SetDisplayRadius(15);
      list.SetBudget(0.05f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK_EQ(list.Payload()->info.roi_mode, LUMICE_RAYPATH_ROI_CONE);
      IM_CHECK(list.Payload()->analyzed_cone_center == center);
      IM_CHECK(!list.Selection());
      IM_CHECK(list.Payload() != before_point);
      IM_CHECK(!gui::AdoptAnalysisSnapshot(state, before_point));
      IM_CHECK(check_members());
      IM_CHECK(CaptureWorkspace(ctx, "lamp_point.png"));
      std::ofstream(GuiTestTempPath("lamp_point.csv")) << list.Csv("interaction-evidence");
      ctx->ItemClick(kWhole);
      OpenOptions(ctx);
      ctx->ItemClick("Until stopped");
      ClosePopup(ctx);
      ctx->ItemClick(kRun);
      IM_CHECK(WaitFor(
          ctx, [&] { return state.analysis_run_in_progress && list.Payload() && !list.Payload()->entries.empty(); },
          45));
      gui::g_server_poller.Stop();
      const auto before_stop_generation = list.Payload()->info.snapshot_generation;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      ctx->ItemClick(kStop);
      gui::JoinPendingStop();
      IM_CHECK(WaitFor(ctx, [&] { return !state.analysis_run_in_progress; }, 20));
      IM_CHECK(list.Payload()->info.snapshot_generation > before_stop_generation);
      IM_CHECK(list.Payload());
      IM_CHECK(CheckStoppedAnalysis(ctx));
      const auto stopped = list.Payload();
      IM_CHECK(CaptureWorkspace(ctx, "lamp_cancelled.png"));
      list.SetBudget(0.03f, false);
      ctx->ItemClick(kRun);
      IM_CHECK(!gui::AdoptAnalysisSnapshot(state, stopped));
      IM_CHECK(WaitFor(ctx, FinishedAnalysis, 45));
      IM_CHECK(list.Payload() != stopped);
      IM_CHECK(!list.Selection());
      ctx->SetRef(kList);
      const auto selected = list.Payload()->entries.front().display;
      ctx->ItemClick(RowRef(selected).c_str());
      const auto frozen = state.analysis.capture;
      const auto result = list.Payload();
      state.lamp.radius += 0.1f;
      ctx->Yield(3);
      IM_CHECK(list.Selection() && *list.Selection() == selected);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(list.Payload() == result);
      IM_CHECK(frozen->document.lamp.radius != state.lamp.radius);
      IM_CHECK(StaleWarningVisible(ctx));
      IM_CHECK(gui::OpenAnalysisInspector(state));
      ctx->Yield(2);
      IM_CHECK(state.analysis.inspector_open);
      IM_CHECK(ActiveWindow("Path Inspector"));
      IM_CHECK(!gui::AnalyzeMainCanvasLayers().show_path_density);
      ctx->SetRef(kLeft);
      ctx->ItemClick("**/light_source/sun/###command");
      ctx->Yield(2);
      IM_CHECK(!state.use_lamp);
      IM_CHECK(!gui::OpenAnalysisInspector(state));
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK(state.use_lamp);
      IM_CHECK(state.workspace.mode == gui::GuiState::WorkspaceMode::kAnalyze);
      IM_CHECK_EQ(state.last_uploaded_texture_serial, serial);
    };
  }
  {
    auto* test =
        IM_REGISTER_TEST(engine, "lamp_discovery", "empty_overflow_search_and_failed_symmetry_read_are_honest");
    test->GuiFunc = DrawFixture;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartWorkspace(ctx);
      const WorkspaceCleanup cleanup{ ctx };
      SeedMappedScene();
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 100) })));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(gui::AnalysisPathPreviewActive());
      gui::g_state.analysis.inspector_open = true;
      ctx->SetRef(kLeft);
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(2);
      IM_CHECK(gui::g_state.use_lamp);
      IM_CHECK(!gui::g_state.analysis.list.Selection());
      IM_CHECK(!gui::g_state.analysis.inspector_open);
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(!gui::WorkspaceInspector().Busy());
      IM_CHECK(gui::WorkspaceInspector().Model().Curves().curves.empty());
      IM_CHECK(RenderedText(ctx).find("Captured source: Sun") != std::string::npos);
      IM_CHECK(InstallPayload(ctx, Payload({})));
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.analysis.list.Selection());
      IM_CHECK(RenderedText(ctx).find("not evidence of physically zero light") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_empty.png"));
      IM_CHECK(InstallPayload(ctx, Payload({ Entry("C0:3-5", 40, 7) }, 20, 12)));
      auto& list = gui::g_state.analysis.list;
      ctx->Yield(2);
      IM_CHECK(!list.Selection());
      IM_CHECK(RenderedText(ctx).find("other (not recorded)") != std::string::npos);
      ctx->SetRef(kList);
      ctx->ItemClick(kSearch);
      ctx->KeyChars("3-5");
      ctx->Yield(2);
      IM_CHECK(!list.Selection());
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK(list.SelectedEntry());
      IM_CHECK(gui::AnalysisPathPreviewActive());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      const auto before = list.Payload();
      // No server: a requested symmetry cannot be read. The immutable table
      // and CSV must keep the old physical identity while selection is withdrawn.
      ctx->ItemClick("P");
      ctx->Yield(2);
      IM_CHECK(list.Payload() == before);
      IM_CHECK_EQ(list.Payload()->entries_symmetry, 7);
      IM_CHECK_EQ(list.Parameters().symmetry, 6);
      IM_CHECK(!list.Selection());
      IM_CHECK(RenderedText(ctx).find("Symmetry reread unavailable") != std::string::npos);
      IM_CHECK(list.Csv("failure").find("# symmetry: P|B|D") != std::string::npos);
      IM_CHECK(list.Csv("failure").find("correlated events") != std::string::npos);
      IM_CHECK(CaptureWorkspace(ctx, "lamp_overflow_failed_read.png"));
      IM_CHECK(!Enabled(ctx, kInspect));
      ctx->ItemClick(RowRef("C0:3-5").c_str());
      IM_CHECK(Enabled(ctx, kExclude));
      ctx->ItemClick(kExclude);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.filters.empty());
      IM_CHECK(list.Selection());
      IM_CHECK(!gui::AnalysisPathPreviewActive());
      IM_CHECK(!Enabled(ctx, kExclude));
      IM_CHECK(RenderedText(ctx).find("Run in the top bar") != std::string::npos);
    };
  }
}

}  // namespace lumice::test::analyze

void RegisterAnalyzeWorkspaceV2Tests(ImGuiTestEngine* engine) {
  lumice::test::analyze::RegisterAnalyzeWorkspaceV2Tests(engine);
}
