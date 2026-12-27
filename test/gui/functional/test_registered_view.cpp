#include <cmath>
#include <limits>
#include <string>

#include "gui/field_editor_registry.hpp"
#include "gui/view_look_at.hpp"
#include "imgui_internal.h"
#include "support/gui/drawn_text.hpp"
#include "test_gui_shared.hpp"

namespace {

const char* Host(bool analyze) {
  return analyze ? "##AnalyzeLeftPanel" : "##RightPanel";
}

void Start(ImGuiTestContext* ctx, bool analyze) {
  ResetTestState();
  gui::g_state.workspace.mode =
      analyze ? gui::GuiState::WorkspaceMode::kAnalyze : gui::GuiState::WorkspaceMode::kRender;
  gui::g_state.renderer.lens_type = gui::kLensTypeFisheyeEquidist;
  gui::g_state.renderer.fov = 90;
  gui::g_state.renderer.elevation = 10;
  gui::g_state.renderer.azimuth = 20;
  gui::g_state.renderer.roll = 3;
  ctx->Yield(4);
  ctx->SetRef(Host(analyze));
}

bool Capture(ImGuiTestContext* ctx, const char* name) {
  ctx->Yield(2);
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  for (int frame = 0; frame < 10 && !g_fullframe_capture.done.load(); ++frame)
    ctx->Yield();
  if (!g_fullframe_capture.done.load())
    return false;
  const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                            g_fullframe_capture.height);
  return lumice::test::SavePng(GuiTestTempPath(name).string().c_str(), rgb.data(), g_fullframe_capture.width,
                               g_fullframe_capture.height, 3);
}

bool TooltipContains(const char* text) {
  for (const auto* window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip) &&
        lumice::test::DrawnAscii(*window->DrawList, window->Rect()).find(text) != std::string::npos)
      return true;
  }
  return false;
}

bool IdentityAndLayout(ImGuiTestContext* ctx, bool analyze) {
  const auto* host = ImGui::FindWindowByName(Host(analyze));
  if (!host)
    return false;
  const char* labels[]{ "FOV", "Elevation", "Azimuth", "Roll" };
  float input_right = 0;
  float previous_y = 0;
  for (const char* label : labels) {
    const auto input_label = std::string("##") + label + "##view_input";
    const auto slider_label = std::string("##") + label + "##view_slider";
    const auto input = ctx->ItemInfo(input_label.c_str());
    const auto slider = ctx->ItemInfo(slider_label.c_str());
    ctx->LogInfo("host=%s field=%s id=%u slider=%u input=(%.1f,%.1f)-(%.1f,%.1f)", Host(analyze), label, input.ID,
                 slider.ID, input.RectFull.Min.x, input.RectFull.Min.y, input.RectFull.Max.x, input.RectFull.Max.y);
    if (input.ID != ImHashStr(input_label.c_str(), 0, host->ID) ||
        slider.ID != ImHashStr(slider_label.c_str(), 0, host->ID) ||
        std::fabs(input.RectFull.Min.y - slider.RectFull.Min.y) > 1 || input.RectFull.Min.x <= slider.RectFull.Max.x ||
        input.RectFull.Min.y <= previous_y || input.RectFull.Max.x > host->InnerRect.Max.x)
      return false;
    if (input_right != 0 && std::fabs(input.RectFull.Max.x - input_right) > 1)
      return false;
    input_right = input.RectFull.Max.x;
    previous_y = input.RectFull.Min.y;
  }
  return !ctx->IsError();
}

void Editing(ImGuiTestContext* ctx, bool analyze) {
  Start(ctx, analyze);
  IM_CHECK(IdentityAndLayout(ctx, analyze));
  auto& state = gui::g_state;
  IM_CHECK(gui::SelectLookAtTarget(state, gui::LookAtId::kSun));
  IM_CHECK(gui::SetLookAtLocked(state, true));
  ctx->Yield(2);
  ctx->ItemInputValue("##FOV##view_input", 75.0f);
  ctx->Yield(2);
  IM_CHECK_EQ(state.renderer.fov, 75);
  IM_CHECK(state.look_at.locked);
  ctx->ItemInputValue("##Roll##view_input", 12.5f);
  ctx->Yield(2);
  IM_CHECK_EQ(state.renderer.roll, 12.5f);
  IM_CHECK(state.look_at.locked);

  const auto input = ctx->ItemInfo("##Elevation##view_input").ID;
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("1");
  ctx->Yield(2);
  IM_CHECK_EQ(state.renderer.elevation, 1);
  ctx->KeyChars("5");
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 15);
  IM_CHECK(!state.look_at.locked);
  IM_CHECK_EQ(state.look_at.target, gui::LookAtId::kSun);
  const auto* draft = ImGui::GetInputTextState(input);
  IM_CHECK(draft && std::string(draft->TextA.Data) == "15");
  ctx->Yield(30);
  IM_CHECK_EQ(state.renderer.elevation, 15);
  ctx->ItemClick("##FOV##view_input");  // blur commits without replaying the old pose
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 15);
  ctx->KeyPress(ImGuiKey_Enter);

  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("37.5");
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 37.5f);
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 15);

  // An exactly different external value must reload even below the visible two decimals.
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("12.25");
  ctx->Yield(2);
  const float external = std::nextafter(12.25f, 13.0f);
  state.renderer.elevation = external;
  ctx->Yield(2);
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(3);
  ctx->LogInfo("external exact: requested=%.9g stored=%.9g", external, state.renderer.elevation);
  IM_CHECK(state.renderer.elevation == external);
  ctx->ItemClick(input);
  ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_A);
  ctx->KeyChars("24");
  ctx->KeyPress(ImGuiKey_Enter);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 24);

  ctx->ItemClick("Lock##view_look_at_lock");
  ctx->Yield(3);
  IM_CHECK(state.look_at.locked);
  const float initial_azimuth = state.renderer.azimuth;
  ctx->ItemDragWithDelta("##Azimuth##view_slider", ImVec2(25, 0));
  ctx->Yield(3);
  IM_CHECK_NE(state.renderer.azimuth, initial_azimuth);
  IM_CHECK(!state.look_at.locked);
  IM_CHECK(!state.dirty);
  ctx->MouseMoveToPos({ -100, -100 });
  IM_CHECK(Capture(ctx, analyze ? "analyze_view_edit.png" : "render_view_edit.png"));
}

void Applicability(ImGuiTestContext* ctx, bool analyze) {
  Start(ctx, analyze);
  auto& state = gui::g_state;
  const auto fov_id = ctx->ItemInfo("##FOV##view_input").ID;
  state.renderer.fov = 0.5f;
  state.renderer.elevation = 91;
  state.renderer.azimuth = 181;
  state.renderer.roll = 181;
  ctx->Yield(30);
  IM_CHECK_EQ(state.renderer.fov, 0.5f);
  IM_CHECK_EQ(state.renderer.elevation, 91);
  IM_CHECK_EQ(state.renderer.azimuth, 181);
  IM_CHECK_EQ(state.renderer.roll, 181);
  state.renderer.fov = 90;
  state.renderer.elevation = 10;
  state.renderer.azimuth = 20;
  state.renderer.roll = 3;
  ctx->Yield(2);
  const auto choose = [&](const char* lens) {
    ctx->ItemClick("Lens Type##view");
    ctx->ItemClick((std::string("//##Combo_00/") + lens).c_str());
    ctx->Yield(3);
  };
  choose(gui::kLensTypeNames[gui::kLensTypeGlobe]);
  IM_CHECK(!ctx->IsError());
  IM_CHECK_EQ(state.renderer.lens_type, gui::kLensTypeGlobe);
  IM_CHECK_EQ(ctx->ItemInfo("##FOV##view_input").ID, fov_id);
  IM_CHECK(IdentityAndLayout(ctx, analyze));
  ctx->ItemInputValue("##Back fade##visible_input", 0.45f);
  ctx->Yield(2);
  IM_CHECK_EQ(state.renderer.globe_back_fade, 0.45f);
  IM_CHECK(ctx->ItemInfo("##Roll##view_input").ItemFlags & ImGuiItemFlags_Disabled);
  ctx->MouseMove("##Roll##view_input");
  ctx->Yield(45);
  IM_CHECK(TooltipContains("rollislockedto0"));
  IM_CHECK(Capture(ctx, analyze ? "analyze_globe_roll_reason.png" : "render_globe_roll_reason.png"));
  IM_CHECK(std::string(gui::ConstraintFor("renderer.roll", state).disabled_reason).find("roll is locked") !=
           std::string::npos);

  // An imported value is displayed against the track's range without a redraw writeback.
  state.renderer.elevation = 89.5f;
  state.renderer.globe_back_fade = 2.5f;
  ctx->MouseMoveToPos({ -100, -100 });
  ctx->Yield(30);
  IM_CHECK_EQ(state.renderer.elevation, 89.5f);
  IM_CHECK_EQ(state.renderer.globe_back_fade, 2.5f);
  choose(gui::kLensTypeNames[gui::kLensTypeRectangular]);
  IM_CHECK(!ctx->IsError());
  const float fov = state.renderer.fov;
  IM_CHECK(ctx->ItemInfo("##FOV##view_input").ItemFlags & ImGuiItemFlags_Disabled);
  ctx->ItemClick("##FOV##view_slider");
  ctx->Yield(2);
  IM_CHECK_EQ(state.renderer.fov, fov);
  ctx->MouseMove("##FOV##view_input");
  ctx->Yield(45);
  IM_CHECK(TooltipContains("full-skylens"));
  IM_CHECK(Capture(ctx, analyze ? "analyze_full_sky_reason.png" : "render_full_sky_reason.png"));
  IM_CHECK(std::string(gui::ConstraintFor("renderer.fov", state).disabled_reason).find("full-sky lens") !=
           std::string::npos);
  choose(gui::kLensTypeNames[gui::kLensTypeFisheyeEquidist]);
  IM_CHECK(!ctx->IsError());
  IM_CHECK_EQ(ctx->ItemInfo("##FOV##view_input").ID, fov_id);
  ctx->ItemInputValue("##FOV##view_input", 80.0f);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.fov, 80);
}

void AlternateEditors(ImGuiTestContext* ctx) {
  Start(ctx, false);
  ctx->SetRef("##AlternateView");
  auto& state = gui::g_state;
  IM_CHECK(gui::SelectLookAtTarget(state, gui::LookAtId::kSun));
  IM_CHECK(gui::SetLookAtLocked(state, true));
  ctx->Yield(2);
  ctx->ItemInputValue("alt_fov/**/##FOV###scalar_input", 65.0f);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.fov, 65);
  IM_CHECK(state.look_at.locked);
  ctx->ItemInputValue("alt_elevation/**/##Elevation###scalar_input", 27.0f);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.elevation, 27);
  IM_CHECK(!state.look_at.locked);
  ctx->ItemInputValue("alt_roll/**/##Roll###scalar_input", 17.0f);
  ctx->Yield(3);
  IM_CHECK_EQ(state.renderer.roll, 17);
  IM_CHECK(!state.dirty);
}

}  // namespace

void RegisterRegisteredViewTests(ImGuiTestEngine* engine) {
  auto* t = IM_REGISTER_TEST(engine, "registered_view", "render_keyboard_blur_escape_drag_and_small_external_change");
  t->TestFunc = [](ImGuiTestContext* ctx) { Editing(ctx, false); };
  t = IM_REGISTER_TEST(engine, "registered_view", "analyze_keyboard_blur_escape_drag_and_small_external_change");
  t->TestFunc = [](ImGuiTestContext* ctx) { Editing(ctx, true); };
  t = IM_REGISTER_TEST(engine, "registered_view", "render_lens_switch_disabled_reasons_identity_and_no_redraw_edit");
  t->TestFunc = [](ImGuiTestContext* ctx) { Applicability(ctx, false); };
  t = IM_REGISTER_TEST(engine, "registered_view", "analyze_lens_switch_disabled_reasons_identity_and_no_redraw_edit");
  t->TestFunc = [](ImGuiTestContext* ctx) { Applicability(ctx, true); };
  t = IM_REGISTER_TEST(engine, "registered_view", "alternate_registry_uses_the_same_view_edits");
  t->GuiFunc = [](ImGuiTestContext*) {
    ImGui::SetNextWindowPos({ 450, 350 }, ImGuiCond_Always);
    ImGui::SetNextWindowSize({ 400, 220 }, ImGuiCond_Always);
    ImGui::Begin("##AlternateView");
    gui::FindFieldEditor("renderer.fov")->Render(gui::g_state, "alt_fov");
    gui::FindFieldEditor("renderer.elevation")->Render(gui::g_state, "alt_elevation");
    gui::FindFieldEditor("renderer.roll")->Render(gui::g_state, "alt_roll");
    ImGui::End();
  };
  t->TestFunc = AlternateEditors;
}
