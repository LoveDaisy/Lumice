// Filter editor interaction contracts: keyboard row sessions, expansion gestures and live commit.
// Invalid drafts live in the document without executable factors; blank rows are editor affordances,
// not match-all clauses. Grammar and reconstruction arithmetic have headless unit/chain owners.

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/analyze_workspace.hpp"
#include "gui/app.hpp"
#include "gui/edit_modal_rules.hpp"  // kMaxSummandRows — the cap the add-row button enforces
#include "gui/edit_modals.hpp"       // IsCurrentModalDApplicable
#include "gui/file_io.hpp"           // SaveLmcFile / LoadLmcFile
#include "gui/gui_state.hpp"
#include "gui/raypath_segments.hpp"  // ParseSummandText / FormatSopExpansionPreview — the preview's own spelling
#include "support/gui_readiness.hpp"
#include "test_gui_shared.hpp"

namespace {

const char* const kClose = "//Edit Entry/#CLOSE";  // Immediate's single exit button
const char* const kAddRow = "**/+ Add OR row##summand_add";

// Open the entry's Edit modal on its Filter tab. Four frames because the tab's SetSelected only
// takes effect on the frame after the popup opens.
//
void OpenFilterModal(ImGuiTestContext* ctx) {
  OpenCardEditor(ctx, 0, gui::g_state.modal_layout_compact ? kFilterTabRef : kCrystalTabRef);
  ctx->Yield(4);
}

// Give the entry a committed filter to edit, so a case can start from "there is something here"
// rather than from the blank editor.
void SeedRaypathFilter(const char* text) {
  gui::FilterConfig f;
  f.SetRaypath(gui::RaypathParams{ text });
  gui::SetFilter(gui::g_state, gui::g_state.layers[0].entries[0], f);
}

void SeedRows(std::initializer_list<const char*> rows, bool basal_symmetry = false) {
  gui::FilterConfig filter;
  filter.sym_p = false;
  filter.sym_b = basal_symmetry;
  filter.sym_d = false;
  gui::SumOfProducts sop;
  for (const char* text : rows) {
    sop.push_back({ text, gui::ParseSummandText(text) });
  }
  filter.param = std::move(sop);
  gui::SetFilter(gui::g_state, gui::g_state.layers[0].entries[0], filter);
}

void OpenEquivalentPicker(ImGuiTestContext* ctx) {
  ctx->ItemClick("**/" ICON_FA_ELLIPSIS "##row_actions_0");
  ctx->ItemClick("//$FOCUSED/Expand equivalent paths...");
  ctx->Yield(2);
}

const gui::FilterConfig* CommittedFilter() {
  const auto& entry = gui::g_state.layers[0].entries[0];
  return entry.filter_id.has_value() ? &gui::g_state.filters[static_cast<size_t>(*entry.filter_id)] : nullptr;
}

// Type `text` into the row InputText at `ref` and leave the box focused: no Enter at the end.
// ItemInputValue would end with KeyCharsReplaceEnter, and under the keyboard flow an Enter inside
// a row now inserts a blank row below it — the fixture's edits must end without one, so what a
// case seeded is exactly what it later asserts.
void EditRowText(ImGuiTestContext* ctx, const char* ref, const char* text) {
  ctx->ItemInput(ref);
  ctx->KeyCharsReplace(text);
  ctx->Yield(2);
}

// Type `text` into row `uid`, adding a row first when the caller is past row 0.
void AuthorRow(ImGuiTestContext* ctx, int uid, const char* text) {
  if (uid > 0) {
    ctx->ItemClick(kAddRow);
    ctx->Yield(2);
  }
  EditRowText(ctx, ("**/##row_text_" + std::to_string(uid)).c_str(), text);
}

// The editor's live row texts, blank rows included — the only row-level observation surface (the
// row buffers are edit_modals.cpp file-scope statics with no write seam, by design). While a row's
// InputText is active its buffer is the edit buffer, so this reads what a real keyboard typed.
std::vector<std::string> RowTexts() {
  return gui::GetFilterEditorTexts();
}

bool CaptureFilter(ImGuiTestContext* ctx, const std::string& file) {
  if (!g_keep_export_png) {
    return true;
  }
  ctx->MouseMoveToPos({ -100, -100 });
  ctx->Yield(2);
  auto& frame = g_fullframe_capture;
  frame.Reset();
  frame.requested.store(true);
  if (!lumice::test::AwaitGuiReady(ctx, [&] { return frame.done.load(); })) {
    return false;
  }
  const auto rgb = lumice::test::StripAlpha(frame.pixels.data(), frame.width, frame.height);
  return lumice::test::SavePng(GuiTestTempPath(file).string().c_str(), rgb.data(), frame.width, frame.height, 3);
}

void SoloRow(ImGuiTestContext* ctx, const char* row) {
  ctx->KeyDown(ImGuiMod_Alt);
  ctx->ItemClick(row);
  ctx->KeyUp(ImGuiMod_Alt);
  ctx->Yield(2);
}

}  // namespace

void RegisterFilterEditorTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "filter_editor", "file_prompt_survives_failed_save_and_revert_to_unsaved_run");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      auto& state = gui::g_state;
      SeedRows({ "3-5", "1-2" });
      const auto path = GuiTestTempPath("choices_prompt.lmc");
      state.current_file_path = path;
      IM_CHECK_EQ(gui::PerformSave(), gui::SaveResult::kSaved);
      const int slot = *state.layers[0].entries.front().filter_id;
      state.filters[slot].param.back().participation.enabled = false;
      state.last_committed_state = gui::GuiState::ConfigSnapshot::From(state);
      state.filters[slot].param.front().participation.enabled = false;
      gui::DoRevert();
      IM_CHECK(!state.dirty && state.HasUnsavedChanges());
      IM_CHECK(state.filters[slot].param.front().participation.enabled);
      IM_CHECK(CaptureFilter(ctx, "revert_to_unsaved_run.png"));
      state.current_file_path = path / "unwritable.lmc";
      ctx->Yield(2);
      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->Yield(2);
      ctx->ItemClick("Unsaved Changes/Save");
      ctx->Yield(2);
      IM_CHECK(gui::g_pending_action == gui::PendingAction::kNone);
      IM_CHECK(state.HasUnsavedChanges());
      IM_CHECK(CommittedFilter() && !CommittedFilter()->param.back().participation.enabled);
      ctx->ItemClick("Warning/OK");
      gui::DoOpen(path);
      ctx->Yield(2);
      IM_CHECK(!state.HasUnsavedChanges());
      IM_CHECK(CaptureFilter(ctx, "opened_saved_choices.png"));
      state.last_committed_state = gui::GuiState::ConfigSnapshot::From(state);
      state.filters[*state.layers[0].entries.front().filter_id].param.front().participation.enabled = false;
      gui::DoRevert();
      IM_CHECK(!state.HasUnsavedChanges());
      state.sun.altitude += 1;
      state.MarkDirty();
      gui::CheckUnsavedAndDo(gui::PendingAction::kOpen);
      ctx->Yield(3);
      IM_CHECK(gui::g_pending_action == gui::PendingAction::kOpen);
      ctx->ItemClick("Unsaved Changes/Cancel");
      gui::DoRevert();
      ctx->Yield(2);
      IM_CHECK(!state.HasUnsavedChanges());
      ctx->ItemClick("##TopBar/###toolbar_new");
      ctx->Yield(2);
      IM_CHECK(state.current_file_path.empty() && !CommittedFilter());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "filter_editor", "blank_slots_and_solo_exit");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto exercise = [&](bool compact) {
        ResetTestState();
        const ScopedPopups guard(ctx);
        gui::g_state.modal_layout_compact = compact;
        ctx->Yield(2);
        SeedRows({ "3-5", "1-2", "3-1-4-5", "3-4-1-5" });
        OpenFilterModal(ctx);
        const char* a = "**/##row_enabled_0";
        const char* b = "**/##row_enabled_1";
        const char* all = "**/All##filter_rows";
        const auto capture = [&](const char* stage) {
          return CaptureFilter(ctx, std::string(compact ? "compact_" : "expanded_") + stage + ".png");
        };
        ctx->ItemClick(b);
        const auto mixed = CommittedFilter()->param;
        SoloRow(ctx, a);
        ctx->ItemInput("**/##row_text_1");
        ctx->KeyPress(ImGuiKey_Enter);
        ctx->Yield(3);
        IM_CHECK_EQ(RowTexts().size(), 5u);
        const auto blank = ctx->ItemInfo("**/##row_enabled_4");
        ctx->MouseMoveToPos(blank.RectFull.GetCenter());
        ctx->MouseClick(0);
        ctx->Yield(2);
        IM_CHECK(capture("solo_blank"));
        IM_CHECK(CommittedFilter()->param.front().participation.solo);
        IM_CHECK(IsDisabled(blank));
        EditRowText(ctx, "**/##row_text_4", "   ");
        IM_CHECK(IsDisabled(ctx->ItemInfo("**/##row_enabled_4")));
        IM_CHECK(capture("spaces"));
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->Yield(3);
        IM_CHECK_EQ(RowTexts().size(), 4u);
        SoloRow(ctx, a);
        IM_CHECK(CommittedFilter()->param == mixed);
        ctx->ItemClick(kAddRow);
        ctx->ItemClick(all);
        IM_CHECK(ctx->ItemIsChecked(all));
        IM_CHECK(capture("all_with_slot"));
        ctx->ItemClick(all);
        IM_CHECK(gui::CompiledFilter(*CommittedFilter()).param.empty());
        EditRowText(ctx, "**/##row_text_5", "entry:2");
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 1u);
        IM_CHECK(CommittedFilter()->param.back().participation.enabled);
        EditRowText(ctx, "**/##row_text_1", "  ");
        IM_CHECK_EQ(CommittedFilter()->param.size(), 4u);
        IM_CHECK(IsDisabled(ctx->ItemInfo(b)));
        IM_CHECK(capture("cleared"));
        EditRowText(ctx, "**/##row_text_1", "1-2");
        IM_CHECK(CommittedFilter()->param[1].participation.enabled);
        SoloRow(ctx, a);
        ctx->ItemClick(b);
        const auto clicked = gui::CompiledFilter(*CommittedFilter());
        IM_CHECK_EQ(clicked.param.size(), 2u);
        IM_CHECK(clicked.param[0].factors == gui::ParseSummandText("3-5") &&
                 clicked.param[1].factors == gui::ParseSummandText("1-2"));
        SoloRow(ctx, b);
        ctx->ItemClick("**/##cluster_enabled_2");
        const auto clustered = gui::CompiledFilter(*CommittedFilter());
        IM_CHECK_EQ(clustered.param.size(), 3u);
        IM_CHECK(clustered.param[0].factors == gui::ParseSummandText("1-2") &&
                 clustered.param[1].factors == gui::ParseSummandText("3-1-4-5") &&
                 clustered.param[2].factors == gui::ParseSummandText("3-4-1-5"));
        IM_CHECK(capture("cluster_exit"));
        ctx->ItemClick(kClose);
      };
      exercise(true);
      IM_CHECK(!ctx->IsError());
      exercise(false);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "filter_editor", "restore_after_omitted_solo");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      gui::g_state.modal_layout_compact = true;
      ctx->Yield(2);
      SeedRows({ "3-5", "1-2", "entry:2" });
      auto& state = gui::g_state;
      state.filters[*state.layers[0].entries[0].filter_id].action = 1;
      OpenFilterModal(ctx);
      ctx->ItemClick("**/##row_enabled_1");
      SoloRow(ctx, "**/##row_enabled_2");
      EditRowText(ctx, "**/##row_text_2", "3-");
      IM_CHECK(gui::CompiledFilter(*CommittedFilter()).param.empty());
      ctx->ItemClick(kClose);
      const auto path = GuiTestTempPath("omitted_solo.lmc");
      gui::g_state.current_file_path = path;
      gui::PerformSave();
      IM_CHECK(!gui::g_state.HasUnsavedChanges());
      gui::DoOpen(path);
      ctx->Yield(3);
      OpenFilterModal(ctx);
      IM_CHECK(!gui::g_state.HasUnsavedChanges());
      IM_CHECK_EQ(RowTexts().size(), 2u);
      IM_CHECK(gui::CompiledFilter(*CommittedFilter()).param.empty());
      IM_CHECK(CaptureFilter(ctx, "omitted_solo.png"));
      const char* restore = "**/Restore selection##filter_restore";
      IM_CHECK(ctx->ItemExists(restore));
      ctx->ItemClick(kClose);

      // Synthesize the measurement, not the write to the editor's document.
      state.analysis_result.analyzed_scene = gui::GuiState::AnalysisSceneIdentity::From(state);
      auto result = std::make_shared<lumice::presenter::AnalysisListPayload>();
      result->info.present = 1;
      result->info.entry_count = 1;
      result->info.snapshot_generation = 1;
      result->info.roi_mode = LUMICE_RAYPATH_ROI_FULL_SKY;
      auto& entry = result->entries.emplace_back();
      std::snprintf(entry.display, sizeof(entry.display), "C0:4-6");
      entry.energy = 1;
      entry.count = 1;
      entry.chain_len = 1;
      entry.chain[0].segment_len = 2;
      entry.chain[0].segment[0] = 4;
      entry.chain[0].segment[1] = 6;
      IM_CHECK(state.analysis.list.Adopt(result));
      state.analysis.list.Select("C0:4-6");
      IM_CHECK(gui::ExcludeAnalysisSelection(state));
      OpenFilterModal(ctx);
      IM_CHECK(ctx->ItemExists(restore));
      ctx->ItemClick(kClose);
      const auto pending = GuiTestTempPath("excluded_pending.lmc");
      IM_CHECK(gui::SaveLmcFile(pending, state, gui::g_preview, false));
      gui::DoOpen(pending);
      ctx->Yield(3);
      IM_CHECK(state.current_file_path == pending && !state.HasUnsavedChanges());
      OpenFilterModal(ctx);
      IM_CHECK(CaptureFilter(ctx, "excluded_pending.png"));
      ctx->ItemClick(restore);
      ctx->Yield(2);
      IM_CHECK(ctx->ItemIsChecked("**/##row_enabled_0"));
      IM_CHECK(!ctx->ItemIsChecked("**/##row_enabled_1"));
      IM_CHECK(ctx->ItemIsChecked("**/##row_enabled_2"));
      IM_CHECK(!ctx->ItemExists(restore));
      IM_CHECK(state.HasUnsavedChanges());
      IM_CHECK(CaptureFilter(ctx, "omitted_restored.png"));
      ctx->ItemClick(kClose);
      const auto restored = GuiTestTempPath("excluded_restored.lmc");
      const auto after_click = *CommittedFilter();
      IM_CHECK(gui::SaveLmcFile(restored, state, gui::g_preview, false));
      gui::DoOpen(restored);
      IM_CHECK(state.current_file_path == restored && !state.HasUnsavedChanges());
      IM_CHECK(CommittedFilter() && *CommittedFilter() == after_click);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "filter_editor", "row_switches_solo_and_clusters_in_both_layouts");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      gui::g_state.modal_layout_compact = true;
      ctx->Yield(2);
      SeedRows({ "3-5", "3-5;4-6 & len:2", "3-1-4-5", "3-4-1-5" });
      OpenFilterModal(ctx);
      const auto exercise = [&](bool compact) {
        const auto capture = [&](const char* stage) {
          return CaptureFilter(ctx, std::string(compact ? "compact_" : "expanded_") + stage + ".png");
        };
        const char* a = "**/##row_enabled_0";
        const char* b = "**/##row_enabled_1";
        const char* cluster = "**/##cluster_enabled_2";
        const char* chip = "**/##row_enabled_3";
        const char* all = "**/All##filter_rows";
        ctx->ItemClick(b);
        ctx->Yield(2);
        IM_CHECK(!ctx->ItemIsChecked(b));
        IM_CHECK(!CommittedFilter()->param[1].participation.enabled);
        IM_CHECK(capture("mixed"));
        EditRowText(ctx, "**/##row_text_1", compact ? "3-5;4-6 & len:3" : "3-5;4-6 & len:2");
        IM_CHECK(!CommittedFilter()->param[1].participation.enabled);
        IM_CHECK(gui::g_state.HasUnsavedChanges());
        IM_CHECK(capture("edited"));
        const auto mixed = CommittedFilter()->param;
        ctx->KeyPress(ImGuiKey_Enter);
        ctx->Yield(3);
        IM_CHECK_EQ(RowTexts().size(), 5u);
        IM_CHECK(RowTexts()[2].empty());
        IM_CHECK(capture("enter"));
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->Yield(3);
        IM_CHECK_EQ(RowTexts().size(), 4u);
        IM_CHECK(CommittedFilter()->param == mixed);
        IM_CHECK(capture("esc"));
        ctx->ItemClick("**/" ICON_FA_ELLIPSIS "##row_actions_0");
        ctx->ItemClick("//$FOCUSED/Insert reversed path");
        ctx->Yield(2);
        IM_CHECK_EQ(RowTexts().size(), 5u);
        IM_CHECK(RowTexts()[1] == "5-3");
        IM_CHECK(CommittedFilter()->param[1].participation.enabled);
        IM_CHECK(CommittedFilter()->param[2] == mixed[1]);
        IM_CHECK(capture("reversed"));
        ctx->ItemClick(compact ? "**/" ICON_FA_XMARK "##row_delete_5" : "**/" ICON_FA_XMARK "##row_delete_7");
        IM_CHECK(CommittedFilter()->param == mixed);
        IM_CHECK(capture("deleted"));
        SoloRow(ctx, a);
        IM_CHECK(ctx->ItemIsChecked(a));
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 1u);
        IM_CHECK(capture("solo_a"));
        SoloRow(ctx, b);
        IM_CHECK(!ctx->ItemIsChecked(a));
        IM_CHECK(ctx->ItemIsChecked(b));
        IM_CHECK_EQ(gui::SummarizeSopExpansion(*CommittedFilter()).clause_count, 2u);
        IM_CHECK(capture("solo_b"));
        SoloRow(ctx, b);
        IM_CHECK(CommittedFilter()->param == mixed);
        IM_CHECK(capture("restored"));
        IM_CHECK(!ctx->ItemIsChecked(b));
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 3u);
        ctx->ItemClick(all);
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 4u);
        IM_CHECK(capture("all"));
        ctx->ItemClick(all);
        IM_CHECK(gui::CompiledFilter(*CommittedFilter()).param.empty());
        IM_CHECK(capture("off"));
        // A manual edit replaces the pending combination, even on a different row.
        const auto replaces_pending = [&](const char* control) {
          auto& state = gui::g_state;
          state.filters[*state.layers[0].entries[0].filter_id].param[0].participation.restore_enabled = true;
          ctx->Yield(2);
          const char* restore = "**/Restore selection##filter_restore";
          if (!ctx->ItemExists(restore)) {
            return false;
          }
          ctx->ItemClick(control);
          ctx->Yield(2);
          return !ctx->ItemExists(restore) && !CommittedFilter()->param[0].participation.restore_enabled;
        };
        IM_CHECK(replaces_pending(b));
        ctx->ItemClick(b);
        IM_CHECK(replaces_pending(cluster));
        ctx->ItemClick("**/###equiv_cluster");
        IM_CHECK(ctx->ItemIsChecked(chip));
        IM_CHECK(replaces_pending(chip));
        IM_CHECK(!CommittedFilter()->param[3].participation.enabled);
        IM_CHECK(capture("chips"));
        SoloRow(ctx, chip);
        IM_CHECK(CommittedFilter()->param[3].participation.solo);
        IM_CHECK(capture("chip_solo"));
        SoloRow(ctx, chip);
        IM_CHECK(!ctx->ItemIsChecked(chip));
        ctx->ItemClick("**/###equiv_cluster");
        IM_CHECK(capture("folded_mixed"));
        ctx->ItemClick(cluster);
        IM_CHECK(capture("cluster_on"));
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 2u);
        IM_CHECK(replaces_pending(all));
        IM_CHECK_EQ(gui::CompiledFilter(*CommittedFilter()).param.size(), 4u);
      };
      exercise(true);
      IM_CHECK(!ctx->IsError());
      ctx->ItemClick("**/modal_layout/expanded/###command");
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.modal_layout_compact);
      exercise(false);
      IM_CHECK(!ctx->IsError());
      ctx->ItemClick("**/##row_enabled_1");
      const auto reopen = [&](const char* name) {
        const auto before = *CommittedFilter();
        ctx->ItemClick(kClose);
        const auto path = GuiTestTempPath(std::string(name) + ".lmc");
        IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false));
        gui::DoOpen(path);
        ctx->Yield(3);
        IM_CHECK(CommittedFilter() != nullptr);
        IM_CHECK(*CommittedFilter() == before);
        OpenFilterModal(ctx);
        IM_CHECK(!ctx->ItemIsChecked("**/##row_enabled_1"));
        IM_CHECK(CaptureFilter(ctx, std::string(name) + ".png"));
      };
      reopen("reopen_mixed");
      IM_CHECK(!ctx->IsError());
      IM_CHECK(ctx->ItemIsChecked("**/##row_enabled_0"));
      IM_CHECK(!gui::g_state.HasUnsavedChanges());
      EditRowText(ctx, "**/##row_text_1", "3-5;4-6 & len:3");
      IM_CHECK(gui::g_state.HasUnsavedChanges());
      IM_CHECK(CaptureFilter(ctx, "candidate_unsaved.png"));
      EditRowText(ctx, "**/##row_text_1", "3-5;4-6 & len:2");
      IM_CHECK(!gui::g_state.HasUnsavedChanges());
      IM_CHECK(CaptureFilter(ctx, "candidate_saved_again.png"));
      ctx->ItemClick("**/All##filter_rows");
      ctx->ItemClick("**/All##filter_rows");
      reopen("reopen_off");
      IM_CHECK(!ctx->IsError());
      IM_CHECK(gui::CompiledFilter(*CommittedFilter()).param.empty());
      ctx->ItemClick("**/##row_enabled_1");
      IM_CHECK_EQ(gui::SummarizeSopExpansion(*CommittedFilter()).clause_count, 2u);
      IM_CHECK(CaptureFilter(ctx, "reopen_reactivated.png"));

      // A file may contain more than the editor's normal typing limit. A toggle
      // must not write back a truncated (and potentially different) predicate.
      ctx->ItemClick(kClose);
      const auto imported = "3-5" + std::string(gui::kFilterTextCapacity, ' ') + "& len:2";
      SeedRows({ imported.c_str(), "1-2" });
      const auto path = GuiTestTempPath("long_candidate.lmc");
      IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false));
      gui::DoOpen(path);
      ctx->Yield(3);
      OpenFilterModal(ctx);
      ctx->ItemClick("**/##row_enabled_0");
      ctx->ItemClick("**/##row_enabled_1");
      IM_CHECK(!CommittedFilter()->param.front().participation.enabled);
      IM_CHECK(CommittedFilter()->param.front().text == imported);
      IM_CHECK_EQ(CommittedFilter()->param.front().factors.size(), 2u);
    };
  }
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "filter_editor", "operator_expansion_inserts_flat_rows_and_rebuilds_chips");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      SeedRows({ "3-1-4-5 & len:4" });
      OpenFilterModal(ctx);
      const auto input = ctx->ItemInfo("**/##row_text_0");
      const auto action = ctx->ItemInfo("**/" ICON_FA_ELLIPSIS "##row_actions_0");
      IM_CHECK_NE(action.ID, 0u);
      IM_CHECK_NE(input.ID, 0u);
      ctx->ItemClick("**/" ICON_FA_ELLIPSIS "##row_actions_0");
      IM_CHECK(ctx->ItemExists("//$FOCUSED/Expand equivalent paths..."));
      IM_CHECK(ctx->ItemExists("//$FOCUSED/Insert reversed path"));
      ctx->ItemClick("//$FOCUSED/Expand equivalent paths...");
      IM_CHECK(ctx->ItemIsChecked("**/Reorder commuting reflections"));
      IM_CHECK(!ctx->ItemIsChecked("**/Swap parallel opposite faces"));
      IM_CHECK(IsDisabled(ctx->ItemInfo("**/3-1-4-5")));
      IM_CHECK(ctx->ItemIsChecked("**/3-4-1-5"));
      ctx->ItemClick("**/Insert##equivalent_insert");
      ctx->Yield(2);
      IM_CHECK_EQ(RowTexts().size(), 2u);
      IM_CHECK_EQ(RowTexts()[1], std::string("3-4-1-5 & len:4"));
      IM_CHECK(ctx->ItemExists("**/###equiv_cluster"));
      IM_CHECK(ctx->ItemExists("**/###equiv_chip_1"));  // insertion reveals the body
      IM_CHECK(!ctx->ItemExists("**/##row_text_0"));
      ctx->ItemClick(kClose);
      const auto json = gui::SerializeGuiStateJson(gui::g_state);
      IM_CHECK(json.find("\"group\"") == std::string::npos);
      OpenFilterModal(ctx);
      IM_CHECK(ctx->ItemExists("**/###equiv_cluster"));
      IM_CHECK(!ctx->ItemExists("**/###equiv_chip_1"));  // reopen defaults collapsed
      ctx->ItemClick("**/###equiv_cluster");
      ctx->ItemClick("**/###equiv_chip_1");
      ctx->Yield(2);
      IM_CHECK_EQ(RowTexts().size(), 1u);
      IM_CHECK(ctx->ItemExists("**/##row_text_0"));
      ctx->ItemClick(kClose);
      SeedRows({ "3-1-4-5 & len:4", "3-4-1-5 & len:4" });
      const std::string path = GuiTestTempPath("filter_chip_reload.lmc").string();
      IM_CHECK(gui::SaveLmcFile(path, gui::g_state, gui::g_preview, false));
      gui::LmcTexture texture;
      IM_CHECK(gui::LoadLmcFile(path, gui::g_state, texture));
      OpenFilterModal(ctx);
      IM_CHECK(ctx->ItemExists("**/###equiv_cluster"));
      IM_CHECK(!ctx->ItemExists("**/###equiv_chip_1"));
      const bool dirty = gui::g_state.dirty;
      const auto epoch = gui::g_state.committed_epoch;
      ctx->ItemClick("**/###equiv_cluster");
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.dirty, dirty);
      IM_CHECK_EQ(gui::g_state.committed_epoch, epoch);
      ctx->ItemClick(kClose);
      SeedRows({ "3-1-4-5", "3-4-1-5", "3-1-4-5", "3-4-1-5", "3-1-4-5", "3-4-1-5" });
      OpenFilterModal(ctx);
      ctx->ItemClick("**/###equiv_cluster");
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "filter_editor", "an_incomplete_row_waits_until_it_can_commit");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      OpenFilterModal(ctx);
      IM_CHECK(CommittedFilter() == nullptr);  // a blank editor carries no filter

      EditRowText(ctx, "**/##row_text_0", "3-");
      ctx->Yield(2);
      IM_CHECK(CommittedFilter() != nullptr);
      IM_CHECK_STR_EQ(CommittedFilter()->param[0].text.c_str(), "3-");
      IM_CHECK(CommittedFilter()->param[0].factors.empty());

      EditRowText(ctx, "**/##row_text_0", "3-5");
      ctx->Yield(2);
      IM_CHECK(CommittedFilter() != nullptr);  // completing the row applies it immediately

      ctx->ItemClick(kClose);
      ctx->Yield(2);
      const auto* f = CommittedFilter();
      IM_CHECK(f != nullptr);
      IM_CHECK_STR_EQ(f->param[0].text.c_str(), "3-5");
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "filter_editor", "deleting_down_to_empty_refills_a_blank_row");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      OpenFilterModal(ctx);
      AuthorRow(ctx, 0, "1-2");
      AuthorRow(ctx, 1, "3-4");
      AuthorRow(ctx, 2, "5-6");
      ctx->ItemClick(kClose);
      ctx->Yield(2);
      const auto* seeded = CommittedFilter();
      IM_CHECK(seeded != nullptr);
      IM_CHECK_EQ(seeded->param.size(), static_cast<size_t>(3));

      OpenFilterModal(ctx);  // rows 0..2 rebuilt from the committed filter
      ctx->ItemClick("**/" ICON_FA_XMARK "##row_delete_2");
      ctx->Yield(2);
      ctx->ItemClick("**/" ICON_FA_XMARK "##row_delete_1");
      ctx->Yield(2);
      IM_CHECK(ctx->ItemExists("**/##row_text_0"));
      IM_CHECK(!ctx->ItemExists("**/##row_text_1"));
      IM_CHECK(!IsDisabled(ctx->ItemInfo("**/" ICON_FA_XMARK "##row_delete_0")));  // the last row's x is live

      ctx->ItemClick("**/" ICON_FA_XMARK "##row_delete_0");
      ctx->Yield(2);
      IM_CHECK(!ctx->ItemExists("**/##row_text_0"));
      IM_CHECK(ctx->ItemExists("**/##row_text_3"));  // exactly one row back, and a new one
      IM_CHECK(!ctx->ItemExists("**/##row_text_4"));
      IM_CHECK(!IsDisabled(ctx->ItemInfo("**/" ICON_FA_XMARK "##row_delete_3")));
      IM_CHECK(CommittedFilter() == nullptr);  // a blank editor carries no filter

      ctx->ItemClick(kClose);
      ctx->Yield(2);
      IM_CHECK(CommittedFilter() == nullptr);  // same result as blanking the last row's text
    };
  }

  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "filter_editor", "esc_on_a_new_blank_row_deletes_it_and_focus_returns_to_the_source");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      OpenFilterModal(ctx);
      AuthorRow(ctx, 0, "1-2");
      ctx->ItemInput("**/##row_text_0");
      ctx->KeyCharsReplace("3-4");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(4);
      IM_CHECK_EQ(RowTexts().size(), static_cast<size_t>(2));  // created blank present

      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(4);
      auto rows = RowTexts();
      IM_CHECK_EQ(rows.size(), static_cast<size_t>(1));
      IM_CHECK_STR_EQ(rows[0].c_str(), "3-4");
      IM_CHECK_EQ(ImGui::GetActiveID(), ctx->ItemInfo("**/##row_text_0").ID);

      ctx->KeyCharsReplace("9-9");
      ctx->Yield(3);
      IM_CHECK_STR_EQ(RowTexts()[0].c_str(), "9-9");

      ctx->ItemClick(kClose);
      ctx->Yield(2);
    };
  }

  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "filter_editor", "the_first_keystroke_after_enter_lands_in_the_inserted_row");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      const auto check = [ctx](const char* source, bool draft) {
        ResetTestState();
        const ScopedPopups guard(ctx);
        ctx->Yield(2);
        OpenFilterModal(ctx);
        AuthorRow(ctx, 0, source);
        AuthorRow(ctx, 1, "3-4");
        ctx->ItemInput("**/##row_text_0");
        ctx->Yield(2);
        // Enter navigates even from an incomplete or invalid draft. The two keystrokes cross the
        // handoff and activation frames; waiting until focus settles would miss lost input there.
        ctx->KeySetEx(ImGuiKey_Enter, true, 0.0f);
        ctx->Yield();
        ctx->KeySetEx(ImGuiKey_Enter, false, 0.0f);
        ctx->KeyChars("9");
        ctx->KeyChars("8");
        ctx->Yield(2);
        ctx->KeyChars("7");  // ordinary typing after the handoff must append, not replace
        ctx->Yield(3);

        auto rows = RowTexts();
        IM_CHECK_EQ(rows.size(), static_cast<size_t>(3));
        IM_CHECK_STR_EQ(rows[1].c_str(), "987");
        IM_CHECK_STR_EQ(rows[0].c_str(), source);
        IM_CHECK_STR_EQ(rows[2].c_str(), "3-4");
        IM_CHECK_EQ(ImGui::GetActiveID(), ctx->ItemInfo("**/##row_text_2").ID);
        IM_CHECK(CommittedFilter() != nullptr);
        IM_CHECK_STR_EQ(CommittedFilter()->param[0].text.c_str(), source);
        IM_CHECK_EQ(CommittedFilter()->param[0].factors.empty(), draft);

        // Parked keystrokes are edits, not activation text: Escape restores the new row's blank
        // baseline, removes it and returns focus to the untouched source (including invalid text).
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->Yield(4);
        rows = RowTexts();
        IM_CHECK_EQ(rows.size(), static_cast<size_t>(2));
        IM_CHECK_STR_EQ(rows[0].c_str(), source);
        IM_CHECK_STR_EQ(rows[1].c_str(), "3-4");
        IM_CHECK_EQ(ImGui::GetActiveID(), ctx->ItemInfo("**/##row_text_0").ID);
        IM_CHECK(CommittedFilter() != nullptr);
        IM_CHECK_EQ(CommittedFilter()->param.size(), static_cast<size_t>(2));
        IM_CHECK_STR_EQ(CommittedFilter()->param[0].text.c_str(), source);
        IM_CHECK_EQ(CommittedFilter()->param[0].factors.empty(), draft);
        ctx->ItemClick(kClose);
        ctx->Yield(2);
      };
      check("1-2", false);
      if (ctx->IsError()) {
        return;
      }
      check("3-", true);
      if (ctx->IsError()) {
        return;
      }
      check("garbage", true);
    };
  }

  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "filter_editor", "a_click_on_the_source_row_keeps_the_caret_where_it_was_put");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      OpenFilterModal(ctx);
      AuthorRow(ctx, 0, "1-2");
      ctx->ItemInput("**/##row_text_0");
      ctx->Yield(2);
      ctx->MouseMoveToPos(ImVec2(ctx->ItemInfo("**/##row_text_0").RectFull.Min.x + 6.0f,
                                 ctx->ItemInfo("**/##row_text_0").RectFull.GetCenter().y));
      ctx->Yield(2);  // hover the row's start: the click will put the caret at position 0
      ctx->KeySetEx(ImGuiKey_Enter, true, 0.0f);
      ctx->Yield();  // frame N: the blank is inserted, the focus request armed
      ctx->KeySetEx(ImGuiKey_Enter, false, 0.0f);
      ctx->KeyChars("9");  // frame N+1: the crossing frame
      ctx->Yield(1);       // frame N+2: the activation frame (settle: the caret fixup is armed)
      ctx->MouseDown(0);   // frame N+3: the click on the source row — the user re-picks the editor
      ctx->MouseUp(0);     // frame N+4: release
      ctx->Yield(2);
      ctx->KeyChars("7");  // plain typing: lands at the clicked caret, not at a policy-forced end
      ctx->Yield(3);

      auto rows = RowTexts();
      IM_CHECK_EQ(rows.size(), static_cast<size_t>(2));
      IM_CHECK_STR_EQ(rows[0].c_str(), "71-2");  // inserted at the clicked caret (position 0)
      IM_CHECK_STR_EQ(rows[1].c_str(), "9");     // the blank kept its accepted keystroke

      ctx->ItemClick(kClose);
      ctx->Yield(2);
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "filter_editor", "immediate_mode_applies_remove_on_the_next_frame");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      SeedRaypathFilter("3-1-5");
      gui::g_state.committed_epoch = 5;
      gui::g_state.display_epoch_floor = 0;
      // Baseline seeded with the filter present, so removing it is the diff the reconciler sees.
      gui::g_state.last_committed_state = gui::GuiState::ConfigSnapshot::From(gui::g_state);
      ctx->Yield();
      IM_CHECK_EQ(gui::g_state.display_epoch_floor, 0u);  // guard: the floor has not moved yet

      OpenFilterModal(ctx);  // the Immediate-commit contract
      ctx->ItemClick("**/Remove Filter##filter");
      ctx->Yield(2);

      IM_CHECK(CommittedFilter() == nullptr);
      IM_CHECK_EQ(gui::g_state.display_epoch_floor, gui::g_state.committed_epoch);

      ctx->WindowClose("//Edit Entry");
      ctx->Yield(2);
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "filter_editor", "the_preview_copies_its_text_on_right_click");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedPopups guard(ctx);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(ImGui::GetClipboardText(), "");
      OpenFilterModal(ctx);
      AuthorRow(ctx, 0, "3-5 & entry:2");
      AuthorRow(ctx, 1, "1-2");
      IM_CHECK(ctx->ItemExists("**/##filter_preview_copy_target"));

      ctx->ItemClick("**/##filter_preview_copy_target", ImGuiMouseButton_Right);
      ctx->Yield(2);
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("**/Copy");
      ctx->Yield(2);
      ctx->SetRef("");

      gui::SumOfProducts sop;
      for (const char* text : { "3-5 & entry:2", "1-2" }) {
        sop.push_back(gui::SummandText{ text, gui::ParseSummandText(text) });
      }
      const std::string want = gui::FormatSopExpansionPreview(sop);
      IM_CHECK(want.find("OR of 2 row(s):") == 0);
      IM_CHECK_STR_EQ(ImGui::GetClipboardText(), want.c_str());

      ctx->ItemClick(kClose);
      ctx->Yield(2);
    };
  }
}
