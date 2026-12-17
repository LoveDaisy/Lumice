// Real card wiring and gestures; identity and business permutations live in headless tests.
#include <string>

#include "IconsFontAwesome6.h"
#include "gui/crystal_card.hpp"
#include "gui/edit_modals.hpp"
#include "gui/group_swatch.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "presenter/entry_editor_presenter.hpp"
#include "support/gui/drawn_text.hpp"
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
// Inspect actual glyph ink in the leading-label column, including the separate Weight child.
bool LabelsUseColor(ImGuiWindow* card, ImU32 color) {
  if (!card || card->DC.ChildWindows.empty()) {
    return false;
  }
  const auto* footer = card->DC.ChildWindows[0];
  const float left = footer->Pos.x, right = left + gui::UiPx(12);
  const auto white = ImGui::GetFontTexUvWhitePixel();
  const auto check = [&](const ImDrawList* ink) {
    int glyphs = 0;
    for (const auto& v : ink->VtxBuffer) {
      if (v.pos.x < left || v.pos.x > right || (v.uv.x == white.x && v.uv.y == white.y)) {
        continue;
      }
      if (v.col != color) {
        return false;
      }
      ++glyphs;
    }
    return glyphs > 0;
  };
  return check(card->DrawList) && check(footer->DrawList);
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
    auto* t =
        IM_REGISTER_TEST(engine, "entry_management", "lamp_scattering_admission_preserves_layers_and_shared_entries");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx, 2);
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      gui::AddScatteringLayer(state);
      auto presenter = gui::EntryEditorPresenter(state, state);
      presenter.AddEntry(state.layers[1].id);
      state.layers[0].probability = .5f;
      state.layers[1].probability = .25f;
      const auto first = state.layers[0].entries[0].id;
      const auto shared = state.layers[1].entries[0].id;
      const auto dormant = state.layers[1].entries[1].id;
      IM_CHECK(presenter.LinkEntry(shared, first));
      const auto archive = [&](const char* filename) {
        g_fullframe_capture.Reset();
        g_fullframe_capture.requested.store(true);
        for (int frame = 0; frame < 10 && !g_fullframe_capture.done.load(); ++frame) {
          ctx->Yield();
        }
        if (!g_fullframe_capture.done.load()) {
          return false;
        }
        const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                                  g_fullframe_capture.height);
        return lumice::test::SavePng(GuiTestTempPath(filename).string().c_str(), rgb.data(), g_fullframe_capture.width,
                                     g_fullframe_capture.height, 3);
      };
      ctx->Yield(5);
      ctx->MouseMoveToPos({ 900, 700 });
      IM_CHECK(archive("scattering_sun_before.png"));
      gui::OpenEditModal({ gui::EditTarget::kAxis, 1, 1 }, state);
      ctx->Yield(3);
      IM_CHECK(gui::IsEditModalOpen());
      ctx->ItemClick("**/light_source/lamp/###command");
      ctx->Yield(3);
      IM_CHECK(!gui::IsEditModalOpen());
      const auto frozen = gui::SerializeGuiStateJson(state);
      const auto blocked_click = [&](ImGuiID id) {
        const auto item = ctx->ItemInfo(id);
        if (!(item.ItemFlags & ImGuiItemFlags_Disabled)) {
          return false;
        }
        ctx->MouseMoveToPos(item.RectFull.GetCenter());
        ctx->MouseClick(0);
        ctx->Yield(2);
        return gui::SerializeGuiStateJson(state) == frozen;
      };
      IM_CHECK(blocked_click(ctx->ItemInfo("**/+ Layer").ID));
      IM_CHECK(blocked_click(ctx->ItemInfo("**/" ICON_FA_XMARK "##layer_0").ID));
      IM_CHECK(blocked_click(ctx->ItemInfo("**/" ICON_FA_XMARK "##layer_1").ID));
      IM_CHECK(blocked_click(ctx->ItemInfo("**/+ Crystal##layer_1").ID));
      const auto drag_probability = [&](int layer) {
        const std::string probability = "**/##Prob.##layer_" + std::to_string(layer) + "_slider";
        const auto info = ctx->ItemInfo(probability.c_str());
        if (!(info.ItemFlags & ImGuiItemFlags_Disabled)) {
          return false;
        }
        ctx->MouseMoveToPos(info.RectFull.GetCenter());
        ctx->MouseDown(0);
        ctx->MouseMoveToPos({ info.RectFull.Min.x, info.RectFull.GetCenter().y });
        ctx->MouseUp(0);
        ctx->Yield(2);
        return gui::SerializeGuiStateJson(state) == frozen;
      };
      IM_CHECK(drag_probability(0));
      IM_CHECK(drag_probability(1));
      IM_CHECK(blocked_click(CardActionId(2, "toggle")));
      IM_CHECK(blocked_click(CardActionId(2, "link")));
      IM_CHECK(blocked_click(CardActionId(2, "duplicate")));
      IM_CHECK(blocked_click(CardActionId(2, "delete")));
      IM_CHECK(blocked_click(WeightId(2)));
      const auto from = CardBlankSpot(2);
      ctx->MouseMoveToPos(from);
      ctx->MouseClick(0);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(CardBlankSpot(3));
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK(!gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::SerializeGuiStateJson(state), frozen);
      gui::StartLinkPickMode(state, 0, 0);
      ctx->MouseMoveToPos(CardBlankSpot(3));
      ctx->MouseClick(0);
      ctx->Yield(2);
      IM_CHECK_EQ(state.Find(first)->crystal_id, state.Find(shared)->crystal_id);
      IM_CHECK_NE(state.Find(first)->crystal_id, state.Find(dormant)->crystal_id);
      ctx->MouseMoveToPos(ctx->ItemInfo("**/+ Layer").RectFull.GetCenter());
      ctx->Yield(50);
      const auto readable_help = [] {
        for (const auto* window : ImGui::GetCurrentContext()->Windows) {
          if (window->Active && !window->Hidden && (window->Flags & ImGuiWindowFlags_Tooltip) &&
              lumice::test::DrawnAscii(*window->DrawList, window->Rect()).find("SwitchbacktoSuntoeditthem.") !=
                  std::string::npos) {
            const auto normal = ImGui::GetColorU32(ImGuiCol_Text);
            const auto white = ImGui::GetFontTexUvWhitePixel();
            return std::any_of(window->DrawList->VtxBuffer.begin(), window->DrawList->VtxBuffer.end(),
                               [&](const auto& vertex) {
                                 return vertex.col == normal && (vertex.uv.x != white.x || vertex.uv.y != white.y);
                               });
          }
        }
        return false;
      };
      IM_CHECK(readable_help());
      IM_CHECK(archive("scattering_lamp_disabled_hover.png"));
      ctx->MouseMoveToPos(ctx->ItemInfo("**/Layer 2").RectFull.GetCenter());
      ctx->Yield(50);
      IM_CHECK(readable_help());
      IM_CHECK(archive("scattering_lamp_layer_title_hover.png"));
      IM_CHECK(gui::SaveLmcFile(GuiTestTempPath("scattering_lamp_multilayer.lmc"), state, gui::g_preview, false));
      ctx->MouseMoveToPos(CardBlankSpot(0));
      ctx->MouseClick(0);
      ctx->Yield(3);
      IM_CHECK(gui::IsEditModalOpen());
      ctx->ItemInputValue("**/##crystal_name", "Lamp shared crystal");
      ctx->Yield(2);
      IM_CHECK_EQ(state.crystals[state.Find(shared)->crystal_id].name, "Lamp shared crystal");
      gui::CloseEditModalOnDocumentReset();
      gui::StartLinkPickMode(state, 0, 0);
      ctx->ItemClick("**/light_source/sun/###command");
      ctx->Yield(3);
      IM_CHECK(!state.use_lamp);
      IM_CHECK_EQ(state.layers.size(), 2u);
      IM_CHECK_EQ(state.layers[0].probability, .5f);
      IM_CHECK_EQ(state.layers[1].probability, .25f);
      IM_CHECK(!(ctx->ItemInfo(CardActionId(2, "duplicate")).ItemFlags & ImGuiItemFlags_Disabled));
      ctx->ItemClick(CardActionId(3, "duplicate"));
      ctx->Yield(3);
      IM_CHECK_EQ(state.layers[1].entries.size(), 3u);
      IM_CHECK(archive("scattering_sun_restored.png"));
    };
  }
  {
    auto* t =
        IM_REGISTER_TEST(engine, "entry_management", "escape_consumes_text_then_modal_then_pick_without_closing_tools");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx);
      const ScopedPopups guard(ctx);
      gui::OpenEditModal({ gui::EditTarget::kCrystal, 0, 0 }, gui::g_state);
      gui::g_state.color_window_open = true;
      gui::g_state.spectrum_window_open = true;
      ctx->Yield(5);
      ctx->WindowFocus("Edit Entry");
      ctx->ItemInput("**/##crystal_name");
      ctx->KeyCharsReplace("escape draft");
      ctx->Yield(2);
      gui::g_state.armed_mode.Arm(gui::LinkPick{ gui::g_state.layers[0].entries[0].id.value });
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::LinkPick>());
      IM_CHECK(gui::IsEditModalOpen());

      gui::g_pending_action = gui::PendingAction::kNew;
      gui::g_pending_save_kind = gui::PendingSaveKind::kSave;
      gui::g_show_save_modified_popup = true;
      ctx->Yield(4);
      IM_CHECK(ImGui::FindWindowByName("Save Modified Config")->WasActive);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_pending_action, gui::PendingAction::kNone);
      IM_CHECK_EQ(gui::g_pending_save_kind, gui::PendingSaveKind::kNone);
      IM_CHECK(gui::g_state.armed_mode.Is<gui::LinkPick>());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.armed_mode.Active());
      IM_CHECK(gui::IsEditModalOpen());
      IM_CHECK(gui::g_state.color_window_open);
      IM_CHECK(gui::g_state.spectrum_window_open);
      IM_CHECK(ImGui::FindWindowByName("Edit Entry")->WasActive);
      IM_CHECK(ImGui::FindWindowByName("###Spectrum")->WasActive);
    };
  }

  {
    auto* t =
        IM_REGISTER_TEST(engine, "entry_management", "linked_groups_tint_only_the_rail_and_follow_the_active_editor");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Prepare(ctx, 4);
      const ScopedPopups guard(ctx);
      auto presenter = gui::EntryEditorPresenter(gui::g_state, gui::g_state);
      const auto& entries = gui::g_state.layers[0].entries;
      presenter.LinkEntry(entries[1].id, entries[0].id);
      presenter.LinkEntry(entries[3].id, entries[2].id);
      gui::g_state.active_entry.reset();
      ctx->MouseMoveToPos({ 0, 0 });
      ctx->Yield(4);
      const auto a = gui::DescribeCrystalCard(gui::g_state, entries[0]);
      const auto b = gui::DescribeCrystalCard(gui::g_state, entries[2]);
      IM_CHECK_EQ(a.link_group, 1);
      IM_CHECK_EQ(b.link_group, 2);
      IM_CHECK(a.number_link_group);
      IM_CHECK(a.link_tooltip.find("Layer 1 / Entry 2") != std::string::npos);
      const auto has_ink = [](int index, ImU32 color) {
        const auto* card = CardWindow(index);
        if (!card) {
          return false;
        }
        return std::any_of(card->DrawList->VtxBuffer.begin(), card->DrawList->VtxBuffer.end(),
                           [&](const auto& v) { return v.col == color; });
      };
      IM_CHECK(has_ink(0, ImGui::GetColorU32(ImGuiCol_Border)));
      IM_CHECK(has_ink(0, ImGui::GetColorU32(gui::GroupSwatchColor(1))));
      IM_CHECK(has_ink(2, ImGui::GetColorU32(gui::GroupSwatchColor(2))));
      presenter.Select(entries[0].id);
      ctx->Yield(3);
      IM_CHECK(has_ink(0, ImGui::GetColorU32(gui::AccentColor(.75f))));
      IM_CHECK(has_ink(1, ImGui::GetColorU32(gui::AccentColor(.50f))));
      IM_CHECK(!has_ink(2, ImGui::GetColorU32(gui::AccentColor(.50f))));
      gui::OpenEditModal({ gui::EditTarget::kCard, 0, 0 }, gui::g_state);
      ctx->Yield(3);
      IM_CHECK(has_ink(0, ImGui::GetColorU32(gui::AccentColor(1))));
      IM_CHECK(has_ink(1, ImGui::GetColorU32(gui::AccentColor(.65f))));
    };
  }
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
      const auto* card = CardWindow(0);
      IM_CHECK(card != nullptr);
      const auto toggle = ctx->ItemInfo(CardActionId(0, "toggle")).RectFull;
      const auto link = ctx->ItemInfo(CardActionId(0, "link")).RectFull;
      const auto copy = ctx->ItemInfo(CardActionId(0, "duplicate")).RectFull;
      const auto remove = ctx->ItemInfo(CardActionId(0, "delete")).RectFull;
      const auto weight = ctx->ItemInfo(WeightId(0)).RectFull;
      IM_CHECK_EQ(toggle.Min.x, link.Min.x);
      IM_CHECK_EQ(copy.Min.x, remove.Min.x);
      IM_CHECK_GT(toggle.Min.y, card->Pos.y);
      IM_CHECK_LT(remove.Max.y, card->Pos.y + card->Size.y);
      IM_CHECK_GT(weight.Min.x, card->Pos.x + gui::UiPx(96));
      IM_CHECK_LT(weight.Max.x, toggle.Min.x);
      IM_CHECK_LT(weight.Max.y, card->Pos.y + card->Size.y);
      IM_CHECK(card->DC.ChildWindows[0]->Flags & ImGuiWindowFlags_NoBackground);
      IM_CHECK(LabelsUseColor(CardWindow(0), ImGui::GetColorU32(ImGuiCol_Text)));
      IM_CHECK(!ctx->ItemExists(CardActionId(0, "edit")));
      ctx->ItemInputValue(WeightId(0), 37.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.layers[0].entries[0].proportion, 37.0f);
      ctx->ItemClick(CardActionId(0, "toggle"));
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.layers[0].entries[0].enabled);
      IM_CHECK(LabelsUseColor(CardWindow(0), ImGui::GetColorU32(ImGuiCol_Text, ImGui::GetStyle().DisabledAlpha)));
      IM_CHECK(ctx->ItemInfo(WeightId(0)).ItemFlags & ImGuiItemFlags_Disabled);
      IM_CHECK(!(ctx->ItemInfo(CardActionId(0, "toggle")).ItemFlags & ImGuiItemFlags_Disabled));
      IM_CHECK(!gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::g_state.layers[0].entries[0].proportion, 37.0f);
      ctx->ItemClick(CardActionId(0, "toggle"));
      ctx->Yield(2);
      IM_CHECK(gui::g_state.layers[0].entries[0].enabled);
      IM_CHECK(LabelsUseColor(CardWindow(0), ImGui::GetColorU32(ImGuiCol_Text)));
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
      IM_CHECK(gui::g_state.LinkSource() == first);
      ctx->MouseMoveToPos(CardBlankSpot(1));
      ctx->MouseClick(0);
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.LinkSource());
      IM_CHECK_EQ(gui::g_state.Find(first)->crystal_id, gui::g_state.Find(second)->crystal_id);
      IM_CHECK(gui::IsEditModalOpen());
      ctx->ItemClick("**/sharing/unlink/###command");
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
      const auto from = CardBlankSpot(0);
      const auto target = CardWindow(2)->Rect();
      const ImVec2 to(from.x, target.Max.y - gui::UiPx(8));
      ctx->MouseMoveToPos(from);
      ctx->MouseDown(0);
      ctx->Yield(2);
      ctx->MouseMoveToPos(to);
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(4);
      IM_CHECK(gui::g_state.layers[0].entries[2].id == first);
      IM_CHECK(!gui::IsEditModalOpen());
      const auto middle = gui::g_state.layers[0].entries[1].id;
      const auto target_upper = CardWindow(1)->Rect();
      ctx->MouseMoveToPos(CardBlankSpot(2));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ from.x, target_upper.Min.y + gui::UiPx(8) });
      ctx->Yield(3);
      ctx->MouseUp(0);
      ctx->Yield(3);
      IM_CHECK(gui::g_state.layers[0].entries[1].id == first);
      IM_CHECK(gui::g_state.layers[0].entries[2].id == middle);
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
