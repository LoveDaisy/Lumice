// Real card wiring and gestures; identity and business permutations live in headless tests.
#include <string>

#include "gui/edit_modals.hpp"
#include "gui/gui_state.hpp"
#include "imgui_internal.h"
#include "presenter/entry_editor_presenter.hpp"
#include "test_gui_shared.hpp"

namespace {
void Prepare(ImGuiTestContext* ctx, int count = 1) {
  ResetTestState();
  auto p = gui::EntryEditorPresenter(gui::g_state, gui::g_state);
  for (int i = 1; i < count; ++i) {
    p.AddEntry(gui::g_state.layers[0].id);
  }
  gui::g_thumbnail_cache.OnLayerStructureChanged();
  ctx->Yield(12);
}
ImGuiID CardActionId(int index, const char* command) {
  auto* card = CardWindow(index);
  if (!card) {
    return 0;
  }
  return ImHashStr("###command", 0, ImHashStr(command, 0, card->GetID("actions")));
}
ImGuiID WeightId(int index) {
  auto* card = CardWindow(index);
  if (!card || card->DC.ChildWindows.empty()) {
    return 0;
  }
  auto* footer = card->DC.ChildWindows[0];
  return ImHashStr("##Weight###scalar_input", 0, footer->GetID("weight"));
}
}  // namespace

void RegisterEntryManagementTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "each_crystal_slot_has_its_own_thumbnail_and_shares_it");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx, 2);
      const auto& entries = gui::g_state.layers[0].entries;
      const auto a = gui::g_thumbnail_cache.GetTexture(entries[0].crystal_id);
      const auto b = gui::g_thumbnail_cache.GetTexture(entries[1].crystal_id);
      IM_CHECK_NE(a, 0u);
      IM_CHECK_NE(b, 0u);
      IM_CHECK_NE(a, b);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "add_crystal_appends_a_card_on_a_fresh_pool_slot");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const auto first = gui::g_state.layers[0].entries[0].crystal_id;
      ctx->ItemClick("**/+ Crystal##layer_0");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.layers[0].entries.size(), 2u);
      IM_CHECK_NE(gui::g_state.layers[0].entries[1].crystal_id, first);
      ctx->ItemClick(CardActionId(1, "delete"));
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.layers[0].entries.size(), 1u);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "clicking_a_cards_blank_area_opens_the_modal_on_that_card");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const ScopedPopups guard(ctx);
      ctx->MouseMoveToPos(CardBlankSpot(0));
      ctx->MouseClick(0);
      ctx->Yield(4);
      IM_CHECK(gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 0);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "toggle_and_weight_do_not_open_the_card_editor");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const ScopedPopups guard(ctx);
      ctx->ItemInputValue(WeightId(0), 37.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.layers[0].entries[0].proportion, 37.0f);
      ctx->ItemClick(CardWindow(0)->GetID("###enabled"));
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.layers[0].entries[0].enabled);
      IM_CHECK(!gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::g_state.layers[0].entries[0].proportion, 37.0f);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "unlink_forks_the_slot_and_the_modal_follows_the_fork");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx, 2);
      const ScopedPopups guard(ctx);
      const auto first = gui::g_state.layers[0].entries[0].id;
      const auto second = gui::g_state.layers[0].entries[1].id;
      ctx->ItemClick(CardActionId(0, "link"));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.pick_link_source == first);
      ctx->MouseMoveToPos(CardBlankSpot(1));
      ctx->MouseClick(0);
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.pick_link_source);
      IM_CHECK_EQ(gui::g_state.Find(first)->crystal_id, gui::g_state.Find(second)->crystal_id);
      IM_CHECK(gui::IsEditModalOpen());
      ctx->ItemClick("**/Unlink##share");
      ctx->Yield(2);
      IM_CHECK_NE(gui::g_state.Find(first)->crystal_id, gui::g_state.Find(second)->crystal_id);
      ctx->ItemInputValue("**/Height##modal_cr/##Height##modal_cr###scalar_input", 7.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.crystals[gui::g_state.Find(first)->crystal_id].height.center, 7.0f);
      IM_CHECK_EQ(gui::g_state.crystals[gui::g_state.Find(second)->crystal_id].height.center, 1.0f);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "duplicate_follows_selection_without_losing_filter_drafts");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const ScopedPopups guard(ctx);
      gui::OpenEditModal({ gui::EditTarget::kFilter, 0, 0 }, gui::g_state);
      ctx->Yield(5);
      ctx->ItemInput("**/##row_text_0");
      ctx->KeyCharsReplace("3-5-");
      ctx->Yield(2);
      ctx->WindowMove("Edit Entry", { 500, 0 });
      ctx->ItemClick(CardActionId(0, "duplicate"));
      ctx->Yield(4);
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 1);
      const auto& entries = gui::g_state.layers[0].entries;
      IM_CHECK_EQ(entries.size(), 2u);
      IM_CHECK_NE(entries[0].filter_id, entries[1].filter_id);
      IM_CHECK_STR_EQ(gui::g_state.filters[*entries[1].filter_id].param[0].text.c_str(), "3-5-");
      IM_CHECK(gui::g_state.filters[*entries[1].filter_id].param[0].factors.empty());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "dragging_a_card_by_its_thumbnail_reorders_the_layer");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx, 3);
      const auto first = gui::g_state.layers[0].entries[0].id;
      const auto from = CardBlankSpot(0), to = CardBlankSpot(2);
      ctx->MouseMoveToPos(from);
      ctx->MouseDown(0);
      ctx->Yield(2);
      ctx->MouseMoveToPos(to);
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(4);
      IM_CHECK(gui::g_state.layers[0].entries[2].id == first);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "entry_management", "the_duplicate_button_answers_beside_a_long_filter_summary");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const ScopedPopups guard(ctx);
      gui::FilterConfig filter;
      filter.action = 1;
      filter.SetRaypath({ "3-4-5;3-5-7" });
      gui::SetFilter(gui::g_state, gui::g_state.layers[0].entries[0], filter);
      ctx->Yield(2);
      ctx->ItemClick(CardActionId(0, "duplicate"));
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.layers[0].entries.size(), 2u);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }
}
