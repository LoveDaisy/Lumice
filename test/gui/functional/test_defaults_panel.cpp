// Rendered smoke only: domain constraints, persistence and transaction edge cases live in headless tests.
#include <cstdio>
#include <filesystem>

#include "gui/app.hpp"
#include "gui/defaults_panel.hpp"
#include "gui/user_defaults.hpp"
#include "imgui_internal.h"
#include "support/user_defaults_test_env.hpp"
#include "test_gui_shared.hpp"

namespace {
bool capture_origin = false;
std::string origin_text;
void CaptureOrigin(ImGuiTestContext*) {
  if (!capture_origin)
    return;
  ImGui::SetNextWindowPos({ -10000, -10000 }, ImGuiCond_Always);
  ImGui::Begin("##DefaultsOriginCapture", nullptr,
               ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::LogToBuffer();
  ImGui::GetCurrentContext()->LogWindow = nullptr;
  ImGui::End();
}
class Panel {
 public:
  Panel(ImGuiTestContext* ctx, const char* tag)
      : ctx_(ctx), dir_(lumice::test_user_defaults::FreshOverlayDir(tag)),
        source_(gui::UserConfigSource::kExplicitDir, dir_) {
    ResetTestState();
  }
  ~Panel() {
    capture_origin = false;
    g_frame_observer = {};
    if (ImGui::GetCurrentContext()->LogEnabled)
      ImGui::LogFinish();
    gui::g_state.defaults_panel_open = false;
    ctx_->Yield(3);
  }
  void Open(gui::DefaultsPanelSection section = gui::DefaultsPanelSection::kSettings) {
    gui::OpenDefaultsPanel(gui::g_state, section);
    ctx_->Yield(5);
  }
  void Click(const char* key) {
    ctx_->ItemClick((std::string("**/") + key + "/###command").c_str());
    ctx_->Yield(3);
  }

 private:
  ImGuiTestContext* ctx_;
  std::filesystem::path dir_;
  lumice::test_user_defaults::ScopedUserConfigSource source_;
};
}  // namespace
void RegisterDefaultsPanelTests(ImGuiTestEngine* engine) {
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "circle_add_and_enter_share_an_isolated_draft");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_circle_edit");
      const auto family = gui::AngularDistFamily::kSun;
      auto& state = gui::g_state;
      state.circle_editors[family].paste = "30";
      panel.Open();
      ctx->ItemInputValue("**/###search", "overlay_sun_circle_angles");
      ctx->Yield(3);
      ctx->ItemClick("**/Edit angles...");
      ctx->Yield(3);
      IM_CHECK(!ctx->ItemExists("**/Pick##pick_circle"));
      auto& draft = state.settings_circle_editors[family];
      auto& angles = state.circles[family].angles;
      ctx->ItemClick("**/##add_angles");
      ctx->KeyChars("9, 22 28");
      ctx->ItemClick("**/Add##add_circle");
      ctx->Yield(2);
      IM_CHECK(angles == std::vector<float>({ 9, 22, 28, 46 }));
      IM_CHECK(draft.paste.empty() && draft.feedback == gui::CircleResult::kDuplicate);
      ctx->ItemInputValue("**/##add_angles", "35");
      ctx->Yield(2);
      IM_CHECK(angles == std::vector<float>({ 9, 22, 28, 35, 46 }));
      IM_CHECK(draft.paste.empty() && draft.feedback == gui::CircleResult::kApplied);
      ctx->ItemClick("**/###circle_22");
      ctx->Yield(3);
      ctx->KeyCharsReplace("22.5");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(angles[1], 22.5f);
      IM_CHECK(state.circle_editors[family].paste == "30");
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(3);
      panel.Click("defaults_close");
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "circle_style_save_cancel_and_reset");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_circle_style");
      auto& group = gui::g_state.circles[gui::AngularDistFamily::kSubsun];
      group.alpha = .35f;
      group.width_px = 5;
      panel.Open();
      ctx->ItemInputValue("**/###search", "overlay_subsun_dist");
      ctx->Yield(3);
      panel.Click("defaults_save");
      const auto persisted = gui::ReadActiveOverlayDoc();
      IM_CHECK_EQ(persisted.at("overlay_subsun_dist_width_px").get<float>(), 5.f);
      IM_CHECK_EQ(persisted.at("overlay_subsun_dist_alpha").get<float>(), .35f);
      panel.Click("defaults_reset_all");
      panel.Click("defaults_close");
      IM_CHECK(gui::ReadActiveOverlayDoc() == persisted);
      panel.Open();
      panel.Click("defaults_reset_all");
      panel.Click("defaults_save");
      IM_CHECK(!gui::ReadActiveOverlayDoc().contains("overlay_subsun_dist_width_px"));
      IM_CHECK_EQ(group.width_px, 5.f);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "modal_blocks_document_and_close_discards_preferences");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_cancel");
      panel.Open();
      IM_CHECK(ImGui::GetTopMostPopupModal() != nullptr);
      panel.Click("defaults_app_use_gpu");
      const auto host = ctx->ItemInfo("**/defaults_app_use_gpu/###command").Window;
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("defaults_app_lamp_coordinates", 0, host->ID)));
      ctx->ItemClick("**/Eye distance & altitude/###choice");
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(!gui::ReadUseGpuBackendFromDoc(gui::ReadActiveOverlayDoc()).has_value());
      panel.Click("defaults_close");
      IM_CHECK(gui::LampMainCoordinates() == gui::LampCoordinateMode::kGround);
      IM_CHECK(!gui::g_state.defaults_panel_open);
      IM_CHECK(!gui::ReadUseGpuBackendFromDoc(gui::ReadActiveOverlayDoc()).has_value());
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "save_commits_and_stays_open");
    test->GuiFunc = CaptureOrigin;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_save");
      IM_CHECK(gui::WriteActiveOverlayDoc({ { "sun", { { "altitude", 37 } } } }));
      gui::g_state.sun.altitude = 37;
      panel.Open();
      ctx->ItemInputValue("**/###search", "sun.altitude");
      ctx->Yield(3);
      auto* host = ctx->ItemInfo("**/###search").Window;
      auto* table = ImGui::TableFindByID(host->GetID("##defaults_settings_table"));
      IM_CHECK(table != nullptr);
      capture_origin = true;
      g_frame_observer.before_swap = [] {
        if (!capture_origin || !ImGui::GetCurrentContext()->LogEnabled)
          return;
        origin_text = ImGui::GetCurrentContext()->LogBuffer.c_str();
        ImGui::LogFinish();
        capture_origin = false;
      };
      ctx->Yield(2);
      g_frame_observer = {};
      const auto key = origin_text.rfind("sun.altitude");
      IM_CHECK(key != std::string::npos);
      const auto mine = origin_text.find("Mine", key);
      IM_CHECK(mine != std::string::npos);
      const auto row = origin_text.substr(key, mine - key);
      fprintf(stderr, "[defaults-origin] %s\n", row.c_str());
      IM_CHECK(row.find("37") != std::string::npos);
      IM_CHECK(row.find("20") != std::string::npos);
      panel.Click("defaults_app_use_gpu");
      panel.Click("defaults_save");
      IM_CHECK(gui::g_state.defaults_panel_open);
      IM_CHECK(gui::ReadUseGpuBackendFromDoc(gui::ReadActiveOverlayDoc()).value_or(false));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "idle_escape_cancels_modal");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_escape");
      panel.Open();
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.defaults_panel_open);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "title_close_cancels_modal");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_title");
      panel.Open();
      ctx->WindowClose(ImGui::FindWindowByName(gui::kDefaultsPanelTitle)->ID);
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.defaults_panel_open);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "section_entry_and_manual_toggle");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_sections");
      IM_CHECK(gui::WriteActiveOverlayDoc(
          { { "presets", { { "wedge", nlohmann::json::array({ { { "h", 2 }, { "k", 0 }, { "l", 3 } } }) } } } }));
      panel.Open(gui::DefaultsPanelSection::kPresets);
      IM_CHECK(ctx->ItemExists("**/###preset_Column"));
      IM_CHECK(!ctx->ItemExists("**/###preset_Custom"));
      ctx->ScrollToBottom(ctx->ItemInfo("**/###preset_Column").Window->ID);
      ctx->Yield(3);
      ctx->ItemClick("**/$$0/Edit indices");
      ctx->Yield(3);
      ctx->SetRef("//$FOCUSED");
      const auto field = ctx->ItemInfo("h/###integer_input").ID;
      ctx->ItemClick("h/###integer_input");
      ctx->KeyCharsReplace("1");
      ctx->Yield(2);
      const auto* first = ImGui::GetInputTextState(field);
      IM_CHECK(first != nullptr);
      IM_CHECK_STR_EQ(first->TextA.Data, "1");
      ctx->KeyChars("0");
      ctx->Yield(2);
      const auto* complete = ImGui::GetInputTextState(field);
      IM_CHECK(complete != nullptr);
      IM_CHECK_STR_EQ(complete->TextA.Data, "10");
      IM_CHECK_EQ(gui::ReadWedgePresetsFromDoc(gui::ReadActiveOverlayDoc())[0].h, 2);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(3);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("");
      ctx->Yield(3);
      panel.Click("defaults_save");
      IM_CHECK_EQ(gui::ReadWedgePresetsFromDoc(gui::ReadActiveOverlayDoc())[0].h, 10);
      ctx->ScrollToTop(ctx->ItemInfo("**/defaults_presets/###command").Window->ID);
      ctx->Yield(3);
      panel.Click("defaults_presets");
      IM_CHECK(!ctx->ItemExists("**/###preset_Column"));
      panel.Click("defaults_settings");
      IM_CHECK(ctx->ItemExists("**/###search"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "registered_cell_edit_is_live_and_adopted_only_on_save");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_field");
      panel.Open();
      ctx->ItemInputValue("**/###search", "sun.altitude");
      ctx->Yield(3);
      const auto host = ctx->ItemInfo("**/###search").Window->ID;
      ctx->SetRef(host);
      ctx->ItemInputValue("##defaults_settings_table/sun.altitude/current/value/##Altitude###scalar_input", 37.0f);
      ctx->SetRef("");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.sun.altitude, 37.0f);
      IM_CHECK(!gui::ReadActiveOverlayDoc().contains("sun"));
      panel.Click("defaults_save");
      IM_CHECK_EQ(gui::ReadActiveOverlayDoc()["sun"]["altitude"].get<float>(), 37.0f);
      ctx->ItemInputValue("**/###search", "sun.spectrum");
      ctx->Yield(3);
      ctx->SetRef(host);
      ctx->ItemClick("##defaults_settings_table/sun.spectrum/current/Edit spectrum...");
      ctx->SetRef("");
      ctx->Yield(3);
      ctx->ItemClick("**/seed/###command");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.sun.spectrum_index, gui::kCustomSpectrumIndex);
      IM_CHECK_EQ(gui::g_state.sun.custom_spectrum.size(), 9u);
      IM_CHECK(!gui::ReadActiveOverlayDoc()["sun"].contains("custom_spectrum"));
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.defaults_panel_open);
      panel.Click("defaults_save");
      const auto saved = gui::ReadActiveOverlayDoc();
      IM_CHECK_EQ(saved["sun"]["custom_spectrum"].size(), 9u);
      IM_CHECK(saved["sun"]["spectrum"] == "custom");
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "defaults_panel", "reset_is_staged_and_footer_stays_reachable");
    test->TestFunc = [](ImGuiTestContext* ctx) {
      Panel panel(ctx, "defaults_shell_reset");
      gui::g_state.sun.altitude = 42;
      panel.Open();
      panel.Click("defaults_save");
      IM_CHECK(gui::ReadActiveOverlayDoc().contains("sun"));
      panel.Click("defaults_reset_all");
      IM_CHECK(gui::ReadActiveOverlayDoc().contains("sun"));
      panel.Click("defaults_save");
      IM_CHECK(!gui::ReadActiveOverlayDoc().contains("sun"));
      const auto footer = ctx->ItemInfo("**/defaults_save/###command");
      IM_CHECK(footer.RectClipped.GetHeight() > 0);
      const auto host = ctx->ItemInfo("**/###search").Window;
      auto* table = ImGui::TableFindByID(host->GetID("##defaults_settings_table"));
      IM_CHECK(table != nullptr);
      IM_CHECK_EQ(table->FreezeRowsRequest, 1);
      ctx->ScrollToBottom(table->InnerWindow->ID);
      ctx->Yield(3);
      IM_CHECK_EQ(table->FreezeRowsCount, 1);
      IM_CHECK_EQ(ctx->ItemInfo("**/defaults_save/###command").RectClipped.Min.y, footer.RectClipped.Min.y);
    };
  }
}
