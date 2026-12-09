// Entry UI smoke: business permutations live in the headless presenter suite.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/edit_modals.hpp"  // IsEditModalOpen / OpenEditModal / GetEditModalTarget — the toggle must not also trip the card's click handler, and the delete cases below read the editor's binding
#include "gui/gui_state.hpp"
#include "gui/raypath_segments.hpp"  // ParseSummandText — the filter row below is built the way the loader builds it
#include "imgui_internal.h"          // ImGuiWindow — a card's widgets are not addressable by path; see CardWindow
#include "test_gui_shared.hpp"

namespace {

// Frames to let ProcessUpdateQueue render queued thumbnails. Generous rather than tight: what is
// under test is that the work happens at all, and a tight bound would turn a slow frame into a red
// run about the wrong thing.
constexpr int kThumbnailFrames = 10;

// Three entries in layer 0, each on a crystal slot and a filter slot of its own, with values
// distinct enough that a slot written with the wrong entry's buffer cannot compare equal.
//
// Independent slots are the point: with two cards sharing a pool slot, "the survivor's crystal was
// overwritten" and "the survivor legitimately sees its own linked slot change" are the same pixels.
void MakeThreeIndependentEntries(ImGuiTestContext* ctx) {
  auto& entries = gui::g_state.layers[0].entries;
  static const char* const kRaypaths[] = { "3-5-7", "3-1-5", "3-2-6" };
  for (int i = 0; i < 3; ++i) {
    if (i > 0) {
      gui::EntryCard card;
      card.crystal_id = gui::g_state.crystals.NextKey();
      gui::g_state.crystals.emplace_back();
      entries.push_back(card);
    }
    gui::g_state.crystals[entries[i].crystal_id].height = 1.0f + static_cast<float>(i);
    gui::FilterConfig f;
    f.SetRaypath(gui::RaypathParams{ kRaypaths[i] });
    gui::SetFilter(gui::g_state, entries[i], f);
  }
  gui::g_thumbnail_cache.OnLayerStructureChanged();
  ctx->Yield(3);
  IM_CHECK_SILENT(entries.size() == 3);
}

// Open the editor the way the factory preference leaves it: Immediate mode, so it is a
// plain window and the cards behind it stay clickable, parked off to the right so the rail is not
// covered — which is how a user who dragged it aside (or onto a second display, this window can
// become its own OS viewport) leaves it without noticing it is still open.
//
// Driven through OpenEditModal rather than by clicking the card, because a click on the card is
// itself one of the things the editor's presence changes; what these cases are about starts once it
// is open. No mode pin here: the factory preference is Immediate, and the open boundary adopts it.
void OpenImmediateEditorOnEntry(ImGuiTestContext* ctx, int entry_idx, int layer_idx = 0) {
  gui::EditRequest req{ gui::EditTarget::kCrystal, layer_idx, entry_idx };
  gui::OpenEditModal(req, gui::g_state);
  ctx->Yield(4);
  IM_CHECK_SILENT(gui::IsEditModalOpen());
  if (ImGuiWindow* w = ctx->GetWindowByRef("Edit Entry")) {
    ctx->WindowMove("Edit Entry", ImVec2(ImGui::GetIO().DisplaySize.x - w->Size.x, 0.0f));
    ctx->Yield(2);
  }
}

// A point on card `card_index`'s drag handle (its thumbnail). CardBlankSpot already lands there —
// see its note in test_gui_shared.hpp — so it is the same point a click-to-edit uses; what makes it
// a drag is the button staying down while the pointer travels.
ImVec2 CardHandleSpot(int card_index) {
  return CardBlankSpot(card_index);
}

// A point in the upper (`lower_half == false`) or lower half of card `card_index`, clear of the
// thumbnail and the rail — a drop target covers the whole card, so any point in the half will do.
ImVec2 CardDropSpot(int card_index, bool lower_half) {
  ImGuiWindow* w = CardWindow(card_index);
  IM_CHECK_RETV(w != nullptr, ImVec2(0, 0));
  return ImVec2(w->Pos.x + w->Size.x * 0.5f, w->Pos.y + w->Size.y * (lower_half ? 0.85f : 0.15f));
}

// Press at `from`, travel to `to`, release — the whole gesture, with no check in between, so no
// early return can leave the button held into the next case.
void DragMouse(ImGuiTestContext* ctx, const ImVec2& from, const ImVec2& to) {
  ctx->MouseMoveToPos(from);
  ctx->MouseDown(0);
  ctx->Yield(2);
  ctx->MouseMoveToPos(to);
  ctx->Yield(2);
  ctx->MouseUp(0);
  ctx->Yield(4);
}

std::vector<int> LayerCrystalOrder(int layer_idx) {
  std::vector<int> ids;
  for (const auto& e : gui::g_state.layers[layer_idx].entries) {
    ids.push_back(e.crystal_id);
  }
  return ids;
}

// A click at a caller-chosen point: the same press/release pair ItemClick drives, with the point
// taken from a rect instead of from its centre. Where on the rect the click lands is the whole
// subject of the row-probe cases at the end of this suite — a centre click can land past the end
// of a value that is too wide and never touch the overlap at all.
//
// The tail is four frames, not one: a press that reaches the card body only becomes an open editor
// on a later frame (the click sets an EditRequest that the next frame's app_panels pass turns into
// a modal), and a case that asks "did this press open the editor?" has to give that pass the
// frames it needs before its answer means anything.
void ClickAt(ImGuiTestContext* ctx, const ImVec2& pos) {
  ctx->MouseMoveToPos(pos);
  ctx->MouseDown(0);
  ctx->MouseUp(0);
  ctx->Yield(4);
}

// The filter of the 4.7.5 document that reported a dead left half on the card's Duplicate button,
// reduced to the public behaviour that made the row overflow: two sum-of-products rows, the first
// of them a ';' OR pair, filter_out, all three symmetries on — the file's own filter object, not a
// shortened paraphrase of it (name, rows, action and flags are the document's; the rest of the
// document is not needed to reproduce the layout, and its private path stays out of the tree).
//
// Its summary reads "3-4-5; 3-5-7 (+1 more) Out PBD", wider than the card's value column — which is
// what puts text under the icon rail.
void GiveEntry0TheReportedFilter(ImGuiTestContext* ctx) {
  gui::FilterConfig f;
  f.name = "Exclude 1-3-2-5-1";
  f.action = 1;  // filter_out
  f.sym_p = true;
  f.sym_b = true;
  f.sym_d = true;
  for (const char* row : { "3-4-5; 3-5-7", "3-1-6" }) {
    f.param.push_back(gui::SummandText{ row, gui::ParseSummandText(row) });
  }
  gui::SetFilter(gui::g_state, gui::g_state.layers[0].entries[0], f);
  ctx->Yield(3);
}

// The three positions across a rect that a click is aimed at: just inside its left edge, its
// centre, just inside its right edge. Inside by two pixels rather than exactly on the edge, so
// rounding of the rect and the pointer cannot put a sample one pixel outside the widget.
std::array<ImVec2, 3> PointsAcross(const ImRect& rect) {
  const float mid_y = (rect.Min.y + rect.Max.y) * 0.5f;
  const float mid_x = (rect.Min.x + rect.Max.x) * 0.5f;
  return { ImVec2(rect.Min.x + 2.0f, mid_y), ImVec2(mid_x, mid_y), ImVec2(rect.Max.x - 2.0f, mid_y) };
}

struct ScopedColorWindow {
  ~ScopedColorWindow() {
    gui::g_state.color_window_open = false;
    if (ImGuiWindow* w = ImGui::FindWindowByName(ICON_FA_PALETTE " Colors")) {
      w->SetWindowPosAllowFlags |= ImGuiCond_FirstUseEver;
      w->SetWindowSizeAllowFlags |= ImGuiCond_FirstUseEver;
    }
  }
};

}  // namespace

void RegisterEntryManagementTests(ImGuiTestEngine* engine) {
  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "entry_management", "each_crystal_slot_has_its_own_thumbnail_and_shares_it");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(5);

      // A second card on a NEW pool slot, and a third card pointing back at the first slot — the
      // shape a duplicate entry produces.
      gui::CrystalConfig second;
      second.type = gui::CrystalType::kPyramid;
      gui::EntryCard on_new_slot;
      on_new_slot.crystal_id = static_cast<int>(gui::g_state.crystals.size());
      gui::g_state.crystals.push_back(second);
      gui::EntryCard sharing_first_slot;
      sharing_first_slot.crystal_id = gui::g_state.layers[0].entries[0].crystal_id;
      gui::g_state.layers[0].entries.push_back(on_new_slot);
      gui::g_state.layers[0].entries.push_back(sharing_first_slot);
      gui::g_thumbnail_cache.OnLayerStructureChanged();
      ctx->Yield(kThumbnailFrames);

      const int first_id = gui::g_state.layers[0].entries[0].crystal_id;
      const int second_id = gui::g_state.layers[0].entries[1].crystal_id;
      const int shared_id = gui::g_state.layers[0].entries[2].crystal_id;
      IM_CHECK_NE(first_id, second_id);  // the premise: two cards, two pool slots
      IM_CHECK_EQ(first_id, shared_id);  // and a third card back on the first slot

      const uintptr_t first_tex = gui::g_thumbnail_cache.GetTexture(first_id);
      const uintptr_t second_tex = gui::g_thumbnail_cache.GetTexture(second_id);
      IM_CHECK_NE(first_tex, 0u);
      IM_CHECK_NE(second_tex, 0u);
      IM_CHECK_NE(first_tex, second_tex);
      IM_CHECK_EQ(gui::g_thumbnail_cache.GetTexture(shared_id), first_tex);
    };
  }


  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "entry_management", "add_crystal_appends_a_card_on_a_fresh_pool_slot");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers.size()), 1);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers[0].entries.size()), 1);
      const int first_cid = gui::g_state.layers[0].entries[0].crystal_id;
      const std::size_t pool_before = gui::g_state.crystals.size();

      ctx->ItemClick("**/+ Crystal##layer_0");
      ctx->Yield(2);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers[0].entries.size()), 2);
      IM_CHECK_EQ(gui::g_state.crystals.size(), pool_before + 1);
      const int new_cid = gui::g_state.layers[0].entries[1].crystal_id;
      IM_CHECK_NE(new_cid, first_cid);
      // ...and the pair must not read as shared, or the link badge would claim a link nobody made.
      IM_CHECK_EQ(gui::CountEntriesSharing(gui::g_state, new_cid, std::nullopt), 1);

      // The hover × is always in the tree (alpha 0 when the card is not hovered), so the engine can
      // reach it by id.
      ctx->ItemClick("**/" ICON_FA_XMARK "##del_0_1");
      ctx->Yield(2);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers[0].entries.size()), 1);
    };
  }


  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "entry_management", "clicking_a_cards_blank_area_opens_the_modal_on_that_card");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      const ScopedPopups popup_guard(ctx);
      IM_CHECK(!gui::IsEditModalOpen());

      ctx->MouseMoveToPos(CardBlankSpot(0));
      ctx->MouseClick(0);
      ctx->Yield(4);

      IM_CHECK(gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::GetEditModalTarget().layer_idx, 0);
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 0);

      ctx->ItemClick("**/Close##edit_modal");
      ctx->Yield(2);
    };
  }


  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "entry_management", "a_card_click_under_a_floating_window_does_not_reach_the_card");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      // Both halves of what this case borrows: the window it parks over the cards, and the modal
      // the regression it is looking for would open behind that window.
      const ScopedColorWindow color_guard;
      const ScopedPopups popup_guard(ctx);
      IM_CHECK(!gui::IsEditModalOpen());
      const ImVec2 spot = CardBlankSpot(0);

      // Anchor the Colors window so `spot` lands mid-window, well below its header, mode combo and
      // button row. raypath_color is empty after a new document, so the class table under the click
      // point is empty space containing no item of its own.
      gui::g_state.color_window_open = true;
      ctx->Yield(2);
      ctx->WindowMove(ICON_FA_PALETTE " Colors", ImVec2(spot.x - 300.0f, spot.y - 240.0f));
      ctx->WindowResize(ICON_FA_PALETTE " Colors", ImVec2(720, 480));
      ctx->Yield(2);

      ctx->MouseMoveToPos(spot);
      ctx->MouseClick(0);
      ctx->Yield(4);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }


  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "entry_management", "unlink_forks_the_slot_and_the_modal_follows_the_fork");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      const ScopedPopups popup_guard(ctx);
      const int shared_cid = gui::g_state.layers[0].entries[0].crystal_id;
      gui::EntryCard sibling;
      sibling.crystal_id = shared_cid;
      gui::g_state.layers[0].entries.push_back(sibling);
      gui::g_thumbnail_cache.OnLayerStructureChanged();
      ctx->Yield(3);
      IM_CHECK_EQ(gui::CountEntriesSharing(gui::g_state, shared_cid, std::nullopt), 2);
      const float shared_h = gui::g_state.crystals[shared_cid].height.center;

      OpenCardEditor(ctx, 0, kCrystalTabRef);
      ctx->Yield(4);
      IM_CHECK(ctx->ItemExists("**/Unlink##share"));
      ctx->ItemClick("**/Unlink##share");
      ctx->Yield(4);

      const int forked_cid = gui::g_state.layers[0].entries[0].crystal_id;
      IM_CHECK_NE(forked_cid, shared_cid);
      IM_CHECK_EQ(gui::CountEntriesSharing(gui::g_state, forked_cid, std::nullopt), 1);
      // The button goes with the sharing it described — there is nothing left to unlink from.
      IM_CHECK(!ctx->ItemExists("**/Unlink##share"));

      // The next edit lands on the fork, and the card left behind keeps what it had.
      ctx->ItemInputValue("**/##Height##modal_cr_input", shared_h + 7.0f);
      ctx->Yield(2);
      ctx->ItemClick("**/Close##edit_modal");
      ctx->Yield(2);
      IM_CHECK_EQ(gui::g_state.crystals[forked_cid].height, shared_h + 7.0f);
      IM_CHECK_EQ(gui::g_state.crystals[shared_cid].height, shared_h);
    };
  }


  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "entry_management", "duplicate_follows_selection_without_losing_filter_drafts");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups popup_guard(ctx);
      ctx->Yield(2);
      MakeThreeIndependentEntries(ctx);
      OpenImmediateEditorOnEntry(ctx, 0);
      ctx->ItemClick(kFilterTabRef);
      ctx->Yield(2);
      ctx->ItemInput("**/##row_text_0");
      ctx->KeyCharsReplace("3-5-");
      ctx->Yield(2);
      const auto source = gui::g_state.layers[0].entries[0].id;

      // Duplicating a different card follows the copy while the old card keeps its draft.
      ctx->ItemClick("**/" ICON_FA_COPY "##dup_0_1");
      ctx->Yield(3);
      IM_CHECK(gui::IsEditModalOpen());
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 2);
      IM_CHECK(gui::g_state.active_entry == gui::g_state.layers[0].entries[2].id);
      const auto& original = *gui::g_state.Find(source);
      IM_CHECK(original.filter_id.has_value());
      IM_CHECK_STR_EQ(gui::g_state.filters[*original.filter_id].param[0].text.c_str(), "3-5-");
      IM_CHECK(gui::g_state.filters[*original.filter_id].param[0].factors.empty());

      ctx->ItemClick("**/Close##edit_modal");
      ctx->Yield(2);
      OpenImmediateEditorOnEntry(ctx, 0);
      ctx->ItemClick(kFilterTabRef);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(gui::GetEditModalBuffers().filter_rows[0].c_str(), "3-5-");
      ctx->ItemClick("**/" ICON_FA_COPY "##dup_0_0");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::GetEditModalTarget().entry_idx, 1);
      IM_CHECK_STR_EQ(gui::GetEditModalBuffers().filter_rows[0].c_str(), "3-5-");
    };
  }


  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "entry_management", "dragging_a_card_by_its_thumbnail_reorders_the_layer");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      MakeThreeIndependentEntries(ctx);
      const std::vector<int> abc = LayerCrystalOrder(0);

      DragMouse(ctx, CardHandleSpot(0), CardDropSpot(2, /*lower_half=*/true));
      IM_CHECK(LayerCrystalOrder(0) == (std::vector<int>{ abc[1], abc[2], abc[0] }));
      IM_CHECK(!gui::IsEditModalOpen());

      DragMouse(ctx, CardHandleSpot(2), CardDropSpot(0, /*lower_half=*/false));
      IM_CHECK(LayerCrystalOrder(0) == abc);
      IM_CHECK(!gui::IsEditModalOpen());
    };
  }


  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "entry_management", "the_duplicate_button_answers_across_its_whole_width");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      struct Sample {
        int entries_after;
        bool editor_open;
      };
      // `which` selects the position across the button: 0 = just inside its left edge, 1 = centre,
      // 2 = just inside its right edge. Each sample starts from a freshly reset one-card document,
      // because a successful duplicate adds a card and the next sample is about the same press on
      // the same card, not about a two-card panel.
      auto sample = [ctx](int which) -> Sample {
        ResetTestState();
        ctx->Yield(3);
        GiveEntry0TheReportedFilter(ctx);

        const ImGuiTestItemInfo dup = ctx->ItemInfo("**/" ICON_FA_COPY "##dup_0_0");
        const ImGuiTestItemInfo value = ctx->ItemInfo("**/##card_0_0_row_2_value");
        IM_CHECK_RETV(dup.ID != 0, (Sample{ -1, false }));
        IM_CHECK_RETV(value.ID != 0, (Sample{ -1, false }));
        // The precondition that makes the three samples mean something: the value text really
        // does reach into the button. Without it this case would pass just as well on a card
        // whose column is wide enough for the summary — i.e. on every card that never had the
        // defect — while measuring nothing.
        IM_CHECK_RETV(value.RectFull.Max.x >= dup.RectFull.Min.x + 2.0f, (Sample{ -1, false }));

        ClickAt(ctx, PointsAcross(dup.RectFull)[which]);
        return Sample{ static_cast<int>(gui::g_state.layers[0].entries.size()), gui::IsEditModalOpen() };
      };

      const Sample left = sample(0);
      const Sample middle = sample(1);
      const Sample right = sample(2);

      // The copy is the whole claim: the press reached the button and the button did its one job.
      // The editor must stay closed — that is the card body's click, which a rail press must not
      // start.
      //
      // Reported per position and non-fatally, so one dead position cannot hide what the others
      // did: which of the three disagree is the difference between "the overlap covers the whole
      // button" and "it covers its left part", and that is the first question a red run has to
      // answer.
      auto report = [](const char* where, const Sample& s) {
        if (s.entries_after != 2) {
          IM_ERRORF("%s of the duplicate button left %d entries, expected 2 (the card and one copy)", where,
                    s.entries_after);
        }
        if (s.editor_open) {
          IM_ERRORF("%s of the duplicate button also opened the card editor", where);
        }
      };
      report("the left edge", left);
      report("the centre", middle);
      report("the right edge", right);
    };
  }
}
