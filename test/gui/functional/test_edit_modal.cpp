// Integration smoke only: editing rules and permutations have headless owners.
#include "gui/app.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/edit_modals.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"
#include "gui/user_defaults.hpp"
#include "imgui_internal.h"
#include "presenter/entry_editor_presenter.hpp"
#include "test_gui_shared.hpp"

namespace {
constexpr const char* kClose = "//Edit Entry/#CLOSE";
constexpr const char* kHeight = "**/Height##modal_cr/##Height##modal_cr###scalar_input";
gui::CrystalConfig& Crystal() {
  return gui::g_state.crystals[gui::g_state.layers[0].entries[0].crystal_id];
}
void Open(ImGuiTestContext* ctx, gui::EditTarget tab = gui::EditTarget::kCrystal) {
  gui::OpenEditModal({ tab, 0, 0 }, gui::g_state);
  ctx->Yield(5);
  ctx->SetRef("Edit Entry");
}
}  // namespace

void RegisterEditModalTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "the_editor_is_a_non_modal_window");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      const auto* window = ctx->GetWindowByRef("//Edit Entry");
      IM_CHECK(window != nullptr);
      IM_CHECK(!(window->Flags & ImGuiWindowFlags_Modal));
      IM_CHECK(window->Flags & ImGuiWindowFlags_NoDocking);
      IM_CHECK(!ctx->ItemExists("**/Close##edit_modal"));
      const auto compact = ctx->ItemInfo("**/modal_layout/compact/###command").RectFull;
      const auto expanded = ctx->ItemInfo("**/modal_layout/expanded/###command").RectFull;
      const auto link = ctx->ItemInfo("**/sharing/link/###command").RectFull;
      const auto toggle = ctx->ItemInfo("**/modal_entry/participates/###command").RectFull;
      const auto weight = ctx->ItemInfo("**/modal_weight/##Weight###scalar_input").RectFull;
      IM_CHECK_EQ(compact.Min.y, link.Min.y);
      IM_CHECK_EQ(compact.Min.y, expanded.Min.y);
      IM_CHECK_LE(expanded.Max.x, window->Pos.x + window->Size.x);
      IM_CHECK_GT(expanded.Max.x, window->Pos.x + window->Size.x - gui::UiPx(20));
      IM_CHECK_GT(toggle.Min.y, compact.Min.y);
      IM_CHECK_EQ(toggle.Min.y, weight.Min.y);
      ctx->ItemClick("**/modal_entry/participates/###command");
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.layers[0].entries[0].enabled);
      ctx->ItemClick(kClose);
      ctx->Yield(2);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "an_immediate_edit_reaches_the_entry_at_once");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      ctx->ItemInputValue(kHeight, 3.25f);
      ctx->Yield(2);
      IM_CHECK_EQ(Crystal().height.center, 3.25f);
      ctx->ItemClick(kClose);
      ctx->Yield(2);
      IM_CHECK_EQ(Crystal().height.center, 3.25f);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "switching_crystal_type_swaps_the_row_set");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      ctx->ItemClick("**/Pyramid##modal");
      ctx->Yield(2);
      IM_CHECK(Crystal().type == gui::CrystalType::kPyramid);
      IM_CHECK(ctx->ItemExists("**/##Prism H##modal_cr###scalar_input"));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "wrapped_axis_choice_dispatches_to_the_live_crystal");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx, gui::EditTarget::kAxis);
      ctx->ItemClick("**/axis_labels/Parry/###command");
      ctx->Yield(2);
      IM_CHECK(Crystal().axis_preset == gui::AxisPreset::kParry);
      IM_CHECK(ctx->ItemExists("**/axis_labels/Custom/###command"));
      const auto random = ctx->ItemInfo("**/axis_labels/Random/###command").RectFull;
      const auto custom = ctx->ItemInfo("**/axis_labels/Custom/###command").RectFull;
      IM_CHECK_EQ(random.Min.y, custom.Min.y);
      const auto gauss = ctx->ItemInfo("**/Zenith/axis_distribution/Gauss/###command").RectFull;
      const auto legacy = ctx->ItemInfo("**/Zenith/axis_distribution/Gauss (legacy)/###command").RectFull;
      IM_CHECK_EQ(gauss.Min.y, legacy.Min.y);
      ctx->ItemClick("**/Zenith/axis_distribution/Laplacian/###command");
      ctx->Yield(2);
      IM_CHECK(Crystal().zenith.type == gui::AxisDistType::kLaplacian);
      ctx->ItemClick(kCrystalTabRef);
      ctx->Yield(2);
      IM_CHECK(ctx->ItemExists(kHeight));
      ctx->ItemClick(kAxisTabRef);
      ctx->Yield(2);
      ctx->ItemInputValue("**/mean/##Mean###scalar_input", 82.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(Crystal().zenith.mean, 82.0f);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "the_preview_pane_is_one_widget_shared_by_every_tab");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      const auto texture = gui::g_crystal_renderer.GetTextureId();
      IM_CHECK_NE(texture, 0u);
      ctx->ItemClick(kAxisTabRef);
      ctx->Yield(2);
      IM_CHECK(ctx->ItemExists("**/##modal_preview_interact"));
      ctx->ItemClick(kFilterTabRef);
      ctx->Yield(2);
      IM_CHECK(ctx->ItemExists("**/##modal_preview_interact"));
      IM_CHECK_EQ(gui::g_crystal_renderer.GetTextureId(), texture);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "an_active_numeric_box_adopts_an_external_document_edit");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      ctx->ItemInput(kHeight);
      ctx->KeyCharsReplace("4");
      ctx->Yield(2);
      Crystal().height.center = 8.0f;
      ctx->Yield(3);
      IM_CHECK_EQ(Crystal().height.center, 8.0f);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(Crystal().height.center, 8.0f);
      ctx->ItemInput("**/##crystal_name");
      ctx->KeyCharsReplace("Local");
      ctx->Yield(2);
      Crystal().name = "External";
      ctx->Yield(3);
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(Crystal().name.c_str(), "External");
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "a_selection_switch_does_not_replay_the_old_active_input");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      const auto second = gui::EntryEditorPresenter(gui::g_state, gui::g_state).AddEntry(gui::g_state.layers[0].id);
      Open(ctx);
      ctx->ItemInput(kHeight);
      ctx->KeyCharsReplace("6");
      ctx->Yield(2);
      gui::EntryEditorPresenter(gui::g_state, gui::g_state).Select(second);
      ctx->Yield(4);
      const auto* entry = gui::g_state.Find(second);
      IM_CHECK_EQ(gui::g_state.crystals[entry->crystal_id].height.center, 1.0f);
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 1);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "expanded_layout_wires_all_three_editing_sections");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      gui::g_state.modal_layout_compact = false;
      Open(ctx);
      IM_CHECK(ctx->ItemExists(kHeight));
      IM_CHECK(ctx->ItemExists("**/axis_labels/Plate/###command"));
      IM_CHECK(ctx->ItemExists("**/##row_text_0"));
      const auto toggle = ctx->ItemInfo("**/modal_entry/participates/###command").RectFull;
      const auto weight = ctx->ItemInfo("**/modal_weight/##Weight###scalar_input").RectFull;
      const auto sharing = ctx->ItemInfo("**/sharing/link/###command").RectFull;
      const auto expanded = ctx->ItemInfo("**/modal_layout/expanded/###command").RectFull;
      IM_CHECK_EQ(toggle.Min.y, weight.Min.y);
      IM_CHECK_EQ(toggle.Min.y, sharing.Min.y);
      IM_CHECK_EQ(toggle.Min.y, expanded.Min.y);
      IM_CHECK_LT(weight.Max.x, sharing.Min.x);
      ctx->ItemClick("**/axis_labels/Plate/###command");
      ctx->Yield(2);
      IM_CHECK(Crystal().axis_preset == gui::AxisPreset::kPlate);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "a_dragged_height_sticks_and_keeps_the_action_row_inside");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      auto* window = ctx->GetWindowByRef("//Edit Entry");
      IM_CHECK(window != nullptr);
      ctx->WindowResize("//Edit Entry", ImVec2(window->Size.x, window->Size.y - 80));
      ctx->Yield(4);
      const auto size = window->Size;
      ctx->Yield(4);
      IM_CHECK_EQ(window->Size.y, size.y);
      const auto close = ctx->ItemInfo(kClose);
      IM_CHECK_GT(close.RectFull.Min.y, window->Pos.y);
      IM_CHECK_LE(close.RectFull.Max.y, window->Pos.y + window->Size.y);
      ctx->ItemClick(kClose);
      ctx->Yield(2);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "edit_modal", "a_new_document_closes_the_editor_without_replaying_its_edit");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      Open(ctx);
      ctx->ItemInput(kHeight);
      ctx->KeyCharsReplace("9");
      ctx->Yield(2);
      gui::DoNew();
      ctx->Yield(4);
      IM_CHECK(!gui::IsEditModalOpen());
      IM_CHECK_EQ(Crystal().height.center, 1.0f);
    };
  }
}
