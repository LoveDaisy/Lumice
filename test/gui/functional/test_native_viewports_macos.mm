// Opt-in visible native-window regression; the ordinary hidden correctness pool never registers it.
#import <Cocoa/Cocoa.h>
#include <GLFW/glfw3.h>

#include "IconsFontAwesome6.h"
#include "analyze_test_helpers.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/edit_modals.hpp"
#include "gui/panels.hpp"
#include "gui/views/lamp_scene.hpp"
#include "imgui_internal.h"
#include "test_gui_shared.hpp"

namespace {
namespace comp = lumice::gui::components;
namespace analyze = lumice::test::analyze;
struct NativeProbe {
  bool open = true;
  int focus = 0, selected = 0;
  bool independent = false, popup_independent = false, active_levels = false;
  bool above_main = false, a_above_b = false, b_above_a = false;
  comp::FloatingWindowState a, b;
  comp::ModalDialogQueue modal;
  bool modal_independent = false, modal_above_tools = false;
};
NativeProbe probe;

NSWindow* Native(const char* name) {
  const auto* window = ImGui::FindWindowByName(name);
  return window && window->Viewport && window->ViewportOwned && window->Viewport->PlatformHandle ?
             static_cast<NSWindow*>(window->Viewport->PlatformHandleRaw) :
             nil;
}

bool HitsDesktop(NSWindow* window) {
  return window && [NSWindow windowNumberAtPoint:NSMakePoint(NSMidX(window.frame), NSMidY(window.frame))
                       belowWindowWithWindowNumber:0] == window.windowNumber;
}

void DrawNativeProbe(ImGuiTestContext*) {
  const auto escape = comp::ReadFrameEscape();
  comp::SetFrameEscapeLayer(
      gui::RouteEscape(escape.pressed, escape.text_claim, escape.modal_claim, gui::g_state.armed_mode));
  comp::WindowSpec spec;
  spec.default_size = { 380, 260 };
  spec.min_size = { 320, 200 };
  comp::DrawFloatingWindow("Native tool A", "Native tool A", &probe.open, spec, probe.a, [] {
    if (ImGui::Button("Menu"))
      comp::RequestMenu("Native menu");
    if (const comp::MenuPopup menu("Native menu"); menu) {
      ImGui::Dummy({ 500, 20 });  // outgrows its tool; requires a real third native window
      if (ImGui::Selectable("Choose"))
        ++probe.selected;
    }
  });
  comp::DrawFloatingWindow("Native tool B", "Native tool B", nullptr, spec, probe.b,
                           [] { ImGui::TextUnformatted("Sibling tool"); });
  comp::DrawModalDialog("native-dialog", probe.modal);
  auto* root = static_cast<NSWindow*>(ImGui::GetMainViewport()->PlatformHandleRaw);
  auto* a = Native("Native tool A");
  auto* b = Native("Native tool B");
  if (probe.focus) {
    auto* target = probe.focus == 1 ? a : probe.focus == 2 ? b : root;
    if (probe.focus == 4 && ImGui::GetTopMostPopupModal()) {
      target = static_cast<NSWindow*>(ImGui::GetTopMostPopupModal()->Viewport->PlatformHandleRaw);
    }
    [target makeKeyAndOrderFront:nil];
    probe.focus = 0;
  }
  probe.independent = a && b && !a.parentWindow && !b.parentWindow;
  probe.active_levels = a && b && a.level == NSNormalWindowLevel + 1 && b.level == NSNormalWindowLevel + 1;
  const auto windows = [NSApp orderedWindows];
  const auto root_index = [windows indexOfObject:root];
  const auto a_index = [windows indexOfObject:a];
  const auto b_index = [windows indexOfObject:b];
  probe.above_main = a_index < root_index && b_index < root_index;
  probe.a_above_b = a_index < b_index;
  probe.b_above_a = b_index < a_index;
  probe.popup_independent = false;
  probe.modal_independent = false;
  for (const auto* window : ImGui::GetCurrentContext()->Windows) {
    if (!window->Active || !window->ViewportOwned)
      continue;
    auto* native = static_cast<NSWindow*>(window->Viewport->PlatformHandleRaw);
    if (window->Flags & ImGuiWindowFlags_Modal) {
      probe.modal_independent = native && !native.parentWindow && native.level == NSNormalWindowLevel + 1;
      probe.modal_above_tools =
          native && [windows indexOfObject:native] < a_index && [windows indexOfObject:native] < b_index;
    } else if (window->Flags & ImGuiWindowFlags_Popup) {
      probe.popup_independent = native && !native.parentWindow && native.level == NSNormalWindowLevel + 1;
    }
  }
}
struct RealToolProbe {
  ImVec2 imgui_pos{}, native_pos{}, second_display{};
  bool has_second_display = false, independent = false, hit_edit = false;
  int remaining_tool_mask = 0;
};
RealToolProbe real;

void ObserveRealTools(ImGuiTestContext*) {
  auto* edit = ImGui::FindWindowByName("Edit Entry");
  auto* native = Native("Edit Entry");
  real.independent = native && !native.parentWindow;
  // On separate Spaces, a cross-screen child can report visible and correct bounds while
  // WindowServer neither composites it nor routes input to it. Query the actual desktop hit.
  real.hit_edit = HitsDesktop(native);
  auto* colors = Native(ICON_FA_PALETTE " Colors");
  auto* summary = Native("Summary###ConfigSummary");
  auto* spectrum = Native("Custom Spectrum###Spectrum");
  auto* inspector = Native("Path Inspector");
  real.remaining_tool_mask = (colors && !colors.parentWindow ? 1 : 0) | (summary && !summary.parentWindow ? 2 : 0) |
                             (spectrum && !spectrum.parentWindow ? 4 : 0) |
                             (inspector && !inspector.parentWindow ? 8 : 0);
  if (edit && edit->Viewport && edit->Viewport->PlatformHandle) {
    int x = 0, y = 0;
    glfwGetWindowPos(static_cast<GLFWwindow*>(edit->Viewport->PlatformHandle), &x, &y);
    real.imgui_pos = edit->Pos;
    real.native_pos = { static_cast<float>(x), static_cast<float>(y) };
  }
  int count = 0;
  auto** monitors = glfwGetMonitors(&count);
  real.has_second_display = count > 1;
  if (count > 1) {
    int x = 0, y = 0, width = 0, height = 0;
    glfwGetMonitorWorkarea(monitors[1], &x, &y, &width, &height);
    real.second_display = { static_cast<float>(x + 100), static_cast<float>(y + 100) };
  }
}
}  // namespace

void RegisterNativeViewportTests(ImGuiTestEngine* engine) {
  auto* test = IM_REGISTER_TEST(engine, "native_viewports", "owned_tools_siblings_popup_and_recreation");
  test->GuiFunc = DrawNativeProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    ResetTestState();
    [NSApp activateIgnoringOtherApps:YES];
    ctx->SleepNoSkip(0.2f, 0.01f);
    probe = {};
    ctx->Yield(8);
    IM_CHECK(probe.independent);
    IM_CHECK(probe.active_levels);
    probe.focus = 3;
    ctx->Yield(3);
    IM_CHECK(probe.above_main);
    probe.focus = 1;
    ctx->Yield(3);
    IM_CHECK(probe.a_above_b);
    probe.focus = 2;
    ctx->Yield(3);
    IM_CHECK(probe.b_above_a);
    ctx->SetRef("Native tool A");
    ctx->ItemClick("Menu");
    ctx->Yield(5);
    IM_CHECK(probe.popup_independent);
    ctx->SetRef(ImGui::GetCurrentContext()->OpenPopupStack.back().Window);
    ctx->ItemClick("Choose");
    IM_CHECK_EQ(probe.selected, 1);
    ctx->SetRef("Native tool A");
    ctx->ItemClick("Menu");
    ctx->Yield(5);
    IM_CHECK(probe.popup_independent);
    probe.open = false;
    ctx->Yield(5);
    probe.open = true;
    ctx->Yield(5);
    IM_CHECK(probe.independent);
    probe.modal.Push({ 1, comp::ModalKind::kConfirmation, "Native confirmation", "Modal remains blocking" });
    ctx->Yield(5);
    IM_CHECK(probe.modal_independent);
    IM_CHECK(ImGui::GetTopMostPopupModal() != nullptr);
    probe.focus = 1;
    ctx->Yield(5);
    IM_CHECK(probe.modal_above_tools);
    probe.focus = 4;
    ctx->Yield(3);
    ctx->KeyPress(ImGuiKey_Escape);
    ctx->Yield(5);
    IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
    IM_CHECK(NSApp.keyWindow == ImGui::GetMainViewport()->PlatformHandleRaw);
    probe.open = false;
  };
  auto* product = IM_REGISTER_TEST(engine, "native_viewports", "real_tools_drag_close_reopen_and_monitor_return");
  product->GuiFunc = ObserveRealTools;
  product->TestFunc = [](ImGuiTestContext* ctx) {
    ResetTestState();
    gui::g_state.use_lamp = true;
    gui::views::OpenLampScene();
    gui::OpenEditModal({ gui::EditTarget::kCrystal, 0, 0 }, gui::g_state);
    ctx->Yield(8);
    IM_CHECK(real.independent);
    const ImVec2 home = { ImGui::GetMainViewport()->Pos.x + 150, ImGui::GetMainViewport()->Pos.y + 100 };
    ctx->WindowMove("Edit Entry", home);
    ctx->Yield(8);
    IM_CHECK_EQ(real.native_pos.x, real.imgui_pos.x);
    IM_CHECK_EQ(real.native_pos.y, real.imgui_pos.y);
    IM_CHECK_EQ(real.native_pos.x, home.x);
    IM_CHECK_EQ(real.native_pos.y, home.y);
    if (real.has_second_display) {
      ctx->WindowMove("Edit Entry", real.second_display);
      ctx->Yield(8);
      IM_CHECK_EQ(real.native_pos.x, real.imgui_pos.x);
      IM_CHECK_EQ(real.native_pos.y, real.imgui_pos.y);
      IM_CHECK_EQ(real.native_pos.x, real.second_display.x);
      IM_CHECK_EQ(real.native_pos.y, real.second_display.y);
      IM_CHECK(real.hit_edit);
      ctx->WindowMove("###lamp_scene", { real.second_display.x + 450, real.second_display.y });
      ctx->Yield(8);
      IM_CHECK(HitsDesktop(Native("Lamp Scene (3D)###lamp_scene")));
      IM_CHECK(real.hit_edit);
      const ImVec2 lamp_home = { ImGui::GetMainViewport()->Pos.x + 350, ImGui::GetMainViewport()->Pos.y + 150 };
      ctx->WindowMove("###lamp_scene", lamp_home);
      ctx->Yield(8);
      ctx->WindowMove("###lamp_scene", lamp_home);
      ctx->Yield(8);
      // The test engine teleports a title bar outside its MAIN-monitor mouse domain before
      // dragging. Finish that return with a second gesture, then assert the actual destination.
      ctx->WindowMove("Edit Entry", home);
      ctx->Yield(8);
      ctx->WindowMove("Edit Entry", home);
      ctx->Yield(8);
      IM_CHECK_EQ(real.native_pos.x, real.imgui_pos.x);
      IM_CHECK_EQ(real.native_pos.y, real.imgui_pos.y);
      IM_CHECK_EQ(real.native_pos.x, home.x);
      IM_CHECK_EQ(real.native_pos.y, home.y);
    }
    ctx->WindowClose("Edit Entry");
    ctx->Yield(5);
    IM_CHECK(!gui::IsEditModalOpen());
    gui::OpenEditModal({ gui::EditTarget::kCrystal, 0, 0 }, gui::g_state);
    ctx->Yield(5);
    IM_CHECK(real.independent);
    ctx->WindowClose("###lamp_scene");
    ctx->Yield(5);
    IM_CHECK(!gui::views::LampSceneSession().open);
    gui::views::OpenLampScene();
    ctx->Yield(5);
    IM_CHECK(gui::views::LampSceneSession().open);
    ctx->WindowClose("Edit Entry");
    ctx->WindowClose("###lamp_scene");
    gui::g_state.use_lamp = false;
    ctx->Yield(3);  // Let the source-change reconcile retire the Lamp/Analyze session first.
    gui::g_state.color_window_open = true;
    gui::g_state.config_summary_window_open = true;
    gui::g_state.spectrum_window_open = true;
    // The native shell needs a real captured path. A fabricated selection is
    // correctly retired by the product before it can create an owned viewport.
    const analyze::WorkspaceCleanup inspector_cleanup{ ctx };
    analyze::SeedMappedScene();
    gui::g_state.use_lamp = true;
    gui::g_state.lamp.distance = 20;
    gui::g_state.lamp.radius = 0.15f;
    IM_CHECK(analyze::InstallPayload(ctx, analyze::Payload({ analyze::Entry("C0:3-5", 100) })));
    gui::g_state.analysis.list.Select("C0:3-5");
    IM_CHECK(gui::OpenAnalysisInspector(gui::g_state));
    ctx->Yield(8);
    IM_CHECK(gui::WorkspaceInspector().Input().lamp.has_value());
    IM_CHECK_EQ(real.remaining_tool_mask, 15);
    if (real.has_second_display) {
      ctx->WindowMove("Path Inspector", real.second_display);
      ctx->Yield(8);
      IM_CHECK(HitsDesktop(Native("Path Inspector")));
    }
    ctx->WindowClose("Path Inspector");
    ctx->WindowClose("Custom Spectrum###Spectrum");
    ctx->WindowClose("Summary###ConfigSummary");
    ctx->WindowClose(ICON_FA_PALETTE " Colors");
  };
}
