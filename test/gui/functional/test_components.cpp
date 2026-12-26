// Component fixtures use real frames and synthesized input, without adopting any product view.
#include <algorithm>
#include <cstring>
#include <limits>

#include "../../support/gui/gui_test_harness.hpp"
#include "../../support/gui/presenter_harness.hpp"
#include "../../support/gui/scene_builder.hpp"
#include "gui/app.hpp"
#include "gui/components/card_list.hpp"
#include "gui/components/controls.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/destructive_style.hpp"
#include "gui/group_swatch.hpp"
#include "gui/gui_state.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "test_gui_shared.hpp"

namespace {
namespace comp = lumice::gui::components;

struct OverlayProbe {
  std::vector<comp::Command> rows;
  std::string key;
  int edits = 0;
};
OverlayProbe overlay_probe;

void DrawOverlayProbe(ImGuiTestContext*) {
  ImGui::SetNextWindowPos(ImVec2(420, 120), ImGuiCond_Always);
  ImGui::Begin("Overlay probe", nullptr, ImGuiWindowFlags_NoSavedSettings);
  if (const auto key = comp::DrawOverlayMenu("overlays", { overlay_probe.rows.data(), overlay_probe.rows.size() })) {
    overlay_probe.key = *key;
    ++overlay_probe.edits;
  }
  ImGui::End();
}

struct Probe {
  int mode = 0;
  gui::GuiState input;
  float scalar = 10000;
  int scalar_edits = 0, switches = 0, commands = 0, row_clicks = 0;
  bool layer = false, mixed = true, unavailable = false, explicit_choice = true;
  bool cancel = false, alt_route = false;
  std::string last_command;
  bool stationary = false;
  comp::PressCapture capture;
  comp::CanvasEvent last;
  int presses = 0, cancellations = 0, releases = 0;
  ImVec2 origin{}, hit_position{};
  std::optional<comp::NodeHit> hit;
  bool pick = false, overlap = false;
  float overlap_offset = 3;
  int preferred_curve = -1;
  int dash_vertices = 0, clipped_dash_vertices = 0;
  int visits = 0;
  bool number_heading_visible = false;
  bool styles_restored = false;
  comp::CommandLayout::Tone group_tone = comp::CommandLayout::Tone::kDefault;
  ImU32 neutral = 0, stop = 0, run = 0;
  char search[64]{};
  float search_width = 500;
  int search_edits = 0, find_next = 0;
  int reveal_row = -1, observed_row = 0;
  float scroll = 0, parent_scroll = 0, viewport_top = 0, viewport_bottom = 0;
  ImVec2 row_top{}, row_bottom{};
};
Probe g;

ImVec2 At(float x, float y) {
  return ImVec2(g.origin.x + gui::UiPx(x), g.origin.y + gui::UiPx(y));
}

void DrawProbe(ImGuiTestContext*) {
  ImGui::SetNextWindowPos(ImVec2(420, 120), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(gui::UiPx(550), gui::UiPx(420)), ImGuiCond_Always);
  ImGui::Begin("Component probe", nullptr, ImGuiWindowFlags_NoSavedSettings);
  if (g.mode == 0) {
    const comp::Column columns[] = { { "name", "#" }, { "graphics", "Graphics" }, { "labels", "Labels" } };
    g.visits = 0;
    comp::DrawRecords("records", { columns, 3 }, {}, [&](comp::RowCells& rows) {
      ++g.visits;
      const char* heading = ImGui::TableGetColumnName(0);
      g.number_heading_visible = ImGui::FindRenderedTextEnd(heading) > heading;
      rows.Row("layer", [&](comp::RowCells& row) {
        row.Text("name", "Physical layer");
        const auto state = g.unavailable ? comp::SwitchState::kUnavailable :
                           g.mixed       ? comp::SwitchState::kMixed :
                           g.layer       ? comp::SwitchState::kOn :
                                           comp::SwitchState::kOff;
        const auto edit = comp::DrawLayerSwitches(row, "visibility", { "graphics", state, "No payload" },
                                                  { "labels", comp::SwitchState::kAbsent });
        if (edit) {
          ++g.switches;
          g.layer = edit->proposed;
          g.mixed = false;
        }
      });
      rows.Row("other", [&](comp::RowCells& row) { row.Text("name", "Other (not a result)"); });
      rows.Row("result", [&](comp::RowCells& row) {
        if (row.Select("name", "Selectable", false)) {
          ++g.row_clicks;
        }
      });
    });
  } else if (g.mode == 1) {
    const auto binding = comp::BindField("renderer.roll", g.input);
    if (auto edit = comp::DrawScalar("roll", binding, g.scalar)) {
      g.scalar = *edit;
      ++g.scalar_edits;
    }
  } else if (g.mode == 2) {
    comp::Command commands[] = { { "explicit", "Explicit", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                   g.explicit_choice },
                                 { "follow", "Follow", "F", true, nullptr, comp::Command::Role::kAction, false },
                                 { "export", "Export", nullptr, false, "No result" } };
    commands[1].alternate_key = "alternate";
    if (auto command = comp::DrawCommands("commands", { commands, 3 })) {
      g.last_command = *command;
      ++g.commands;
      g.explicit_choice = *command != "follow";
    }
  } else if (g.mode == 7) {
    comp::Command commands[]{ { "neutral", "Neutral" },
                              { "override", "Override", nullptr, true, nullptr, comp::Command::Role::kChoice, true },
                              { "inherit", "Inherit" } };
    commands[0].tone = comp::CommandLayout::Tone::kDefault;
    commands[1].accent = true;
    commands[1].tone = g.group_tone == comp::CommandLayout::Tone::kStop ? comp::CommandLayout::Tone::kRun :
                                                                          comp::CommandLayout::Tone::kStop;
    const auto style = ImGui::GetStyle();
    const int depth = ImGui::GetCurrentContext()->ColorStack.Size;
    g.neutral = ImGui::GetColorU32(ImGuiCol_Button);
    gui::PushDestructiveStyle();
    g.stop = ImGui::GetColorU32(ImGuiCol_Button);
    gui::PopDestructiveStyle();
    gui::PushGoodButtonStyle();
    g.run = ImGui::GetColorU32(ImGuiCol_Button);
    gui::PopGoodButtonStyle();
    comp::DrawCommands("tones", { commands, 3 }, { true, 0, g.group_tone });
    g.styles_restored = depth == ImGui::GetCurrentContext()->ColorStack.Size &&
                        std::memcmp(style.Colors, ImGui::GetStyle().Colors, sizeof(style.Colors)) == 0;
  } else if (g.mode == 3) {
    g.origin = ImGui::GetCursorScreenPos();
    const comp::CanvasRect rect{ g.origin, At(480, 240) };
    const auto binding = comp::BindField("renderer.roll", g.input);
    const comp::InputRoute actions[] = { { "explicit-pick", rect, ImGuiMouseButton_Left, ImGuiMod_Alt, g.alt_route },
                                         { "roll", rect, ImGuiMouseButton_Left, 0, true, comp::RouteKind::kRoll,
                                           &binding } };
    comp::InputRoutes routes{ { actions, 2 } };
    routes.cancel = g.cancel;
    const auto event = comp::RouteCanvasInput("canvas", rect, routes, g.capture);
    if (event.phase != comp::CanvasPhase::kNone) {
      g.last = event;
    }
    g.presses += event.phase == comp::CanvasPhase::kPress;
    g.cancellations += event.phase == comp::CanvasPhase::kCancel;
    if (event.phase == comp::CanvasPhase::kRelease) {
      ++g.releases;
      g.stationary = event.stationary_release;
    }
    ImGui::Dummy(ImVec2(gui::UiPx(480), gui::UiPx(240)));
  } else if (g.mode == 5) {
    const auto edit = comp::DrawSearchField("search", g.search, sizeof(g.search), gui::UiPx(g.search_width));
    g.search_edits += edit.edited;
    g.find_next += edit.find_next;
  } else if (g.mode == 6) {
    g.parent_scroll = ImGui::GetScrollY();
    const comp::Column columns[] = { { "name", "Path" } };
    comp::DrawRecords("scrolling", { columns, 1 }, { true, 160 }, [&](comp::RowCells& rows) {
      const ImGuiWindow* window = ImGui::GetCurrentWindow();
      g.scroll = ImGui::GetScrollY();
      g.viewport_top = window->InnerRect.Min.y + window->DecoInnerSizeY1;
      g.viewport_bottom = window->InnerRect.Max.y;
      for (int i = 0; i < 60; ++i) {
        const std::string key = "path-" + std::to_string(i);
        rows.Row(
            key.c_str(),
            [&](comp::RowCells& row) {
              row.Text("name", key.c_str());
              if (i == g.observed_row) {
                g.row_top = ImGui::GetItemRectMin();
                g.row_bottom = ImGui::GetItemRectMax();
              }
            },
            i == g.reveal_row);
      }
    });
    g.reveal_row = -1;
  } else {
    g.origin = ImGui::GetCursorScreenPos();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const comp::ScreenNode nodes[] = { { At(-50, 50), comp::NodeHit{ 7, 2 } },
                                       { At(100, 50), comp::NodeHit{ 7, 9 } },
                                       { ImVec2(nan, nan), std::nullopt },
                                       { At(200, 50), comp::NodeHit{ 7, 12 } } };
    const comp::ScreenNode point[] = { { At(100, 150), comp::NodeHit{ 8, 17 } } };
    const comp::ScreenRun runs[] = { { { nodes, 4 } }, { { point, 1 }, true } };
    const comp::EventMark marks[] = { { At(300, 150) } };
    const comp::CanvasRect rect{ g.origin, At(400, 200) };
    g.hit = comp::DrawCurveInk(rect, { runs, 2 }, { marks, 1 }, {}, { g.pick, g.hit_position });
    auto* ink = ImGui::GetWindowDrawList();
    const int before = ink->VtxBuffer.Size;
    comp::DrawDashedCanvasLine(rect, At(-1e6f, 180), At(1e6f, 180), IM_COL32_WHITE, gui::UiPx(1));
    g.dash_vertices = ink->VtxBuffer.Size - before;
    comp::DrawDashedCanvasLine(rect, At(-1e6f, -10), At(1e6f, -10), IM_COL32_WHITE, gui::UiPx(1));
    comp::DrawDashedCanvasLine(rect, At(10, 10), At(10, 10), IM_COL32_WHITE, gui::UiPx(1));
    g.clipped_dash_vertices = ink->VtxBuffer.Size - before - g.dash_vertices;
    if (g.overlap) {
      comp::CurvePickState candidates;
      comp::CurveCursor cursor;
      if (g.preferred_curve >= 0) {
        cursor.selected = comp::NodeHit{ static_cast<uint64_t>(g.preferred_curve), 0 };
      }
      for (int c = 0; c < 2; ++c) {
        const float y = 100 + c * g.overlap_offset;
        const comp::ScreenNode native[]{ { At(20, y), comp::NodeHit{ static_cast<uint64_t>(c), 0 } },
                                         { At(200, y), comp::NodeHit{ static_cast<uint64_t>(c), 1 } } };
        const comp::ScreenRun run{ { native, 2 } };
        comp::DrawCurveInk(rect, { &run, 1 }, {}, cursor, { g.pick, g.hit_position }, {}, nullptr, &candidates);
      }
      g.hit = candidates.hit;
    }
    ImGui::Dummy(ImVec2(gui::UiPx(400), gui::UiPx(200)));
  }
  ImGui::End();
}

void Start(ImGuiTestContext* ctx, int mode) {
  ResetTestState();
  g = Probe{};
  g.mode = mode;
  g.input.renderer.lens_type = gui::kLensTypeLinear;
  ctx->Yield(3);
  ctx->SetRef("Component probe");
}

struct KitProbe {
  gui::GuiState input = lumice::test::SceneBuilder().Build();
  int mode = 0;
  comp::FieldLayout layout{};
  int integer = 2, choice = 0, edits = 0;
  int exact_integer = 16777217;
  bool input_only = false;
  bool boolean = false, invalid = false, open = true, text_enabled = true;
  float scalar = 10000;
  std::array<float, 3> color{ 0.2f, 0.3f, 0.4f };
  char text[64] = "initial";
  int enters = 0, submissions = 0, cancellations = 0, tabs = 0, actions = 0;
  comp::CommandLayout commands{};
  comp::Command::Role command_role = comp::Command::Role::kChoice;
  float legacy_command_gap = 0;
  comp::FloatingWindowState window;
  comp::ModalDialogQueue dialogs;
  std::optional<comp::ModalResult> result;
  comp::CardListSpec cards;
  comp::CardListState card_state, sibling_list_state;
  comp::CardRelations relations;
  bool linked = false, selectable = true;
  float thumbnail_alpha = 0, body_alpha = 0;
  comp::CanvasRect thumbnail_rect{};
  std::optional<comp::CardReorder> reorder;
  int toggles = 0, thumbnails = 0;
};
KitProbe kit;

void DrawKit(ImGuiTestContext*) {
  const auto escape = comp::ReadFrameEscape();
  comp::SetFrameEscapeLayer(
      gui::RouteEscape(escape.pressed, escape.text_claim, escape.modal_claim, gui::g_state.armed_mode));

  if (kit.mode == 4) {
    comp::WindowSpec spec;
    spec.default_size = ImVec2(460, 320);
    spec.min_size = ImVec2(320, 180);
    spec.height_follows_content = true;
    spec.fixed_width = true;
    comp::DrawFloatingWindow("kit-float", "Floating kit", &kit.open, spec, kit.window, [] {
      ImGui::TextUnformatted("Header");
      comp::DrawFlexPane("flex", kit.window.flex, 160, 40, 40, [] {
        for (int row = 0; row < 20; ++row) {
          ImGui::Text("Row %d", row);
        }
      });
      ImGui::Button("Footer");
    });
    return;
  }
  ImGui::SetNextWindowPos(ImVec2(420, 100), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(620, 600), ImGuiCond_Always);
  ImGui::Begin("Kit probe", nullptr, ImGuiWindowFlags_NoSavedSettings);
  if (kit.mode == 0) {
    if (auto edit =
            comp::DrawIntField("integer", comp::BindField("sim.max_hits", kit.input), kit.integer, kit.layout)) {
      kit.integer = *edit;
      ++kit.edits;
    }
    if (auto edit =
            comp::DrawBoolField("boolean", comp::BindField("sim.infinite", kit.input), kit.boolean, kit.layout)) {
      kit.boolean = *edit;
      ++kit.edits;
    }
    const comp::Choice choices[]{ { 0, gui::kEvModeNames[0] }, { 1, gui::kEvModeNames[1] } };
    if (auto edit = comp::DrawChoiceField("choice", comp::BindField("renderer.ev_mode", kit.input), kit.choice,
                                          { choices, 2 }, kit.layout)) {
      kit.choice = *edit;
      ++kit.edits;
    }
    if (auto edit =
            comp::DrawColorField("color", comp::BindField("overlay_grid_color", kit.input), kit.color, kit.layout)) {
      kit.color = *edit;
      ++kit.edits;
    }
    if (auto edit = comp::DrawDomainScalar("domain",
                                           { "Mean", 0, 90, "%.2f", gui::SliderScale::kLinear, true, nullptr,
                                             "Indexed domain", kit.layout, kit.input_only },
                                           kit.scalar)) {
      kit.scalar = *edit;
      ++kit.edits;
    }
    if (auto edit = comp::DrawDomainInt("exact_integer", "Index", kit.exact_integer, 0, INT_MAX))
      kit.exact_integer = *edit;
  } else if (kit.mode == 1) {
    comp::ValidatedTextSpec spec;
    spec.hint = "Name";
    spec.enabled = kit.text_enabled;
    spec.error = kit.invalid ? "Name is invalid" : nullptr;
    spec.action_width = 70;
    spec.trailing_action = [] {
      if (ImGui::Button("Action")) {
        ++kit.actions;
      }
    };
    const auto edit = comp::DrawValidatedText("validated", kit.text, sizeof(kit.text), spec);
    kit.edits += edit.edited;
    kit.enters += edit.entered;
    kit.submissions += edit.submitted;
    kit.cancellations += edit.cancelled;
    kit.tabs += edit.tabbed;
    ImGui::InputText("Next", g.search, sizeof(g.search));
  } else if (kit.mode == 2) {
    comp::Command commands[]{ { "a", "A" }, { "b", "B" }, { "c", "C" }, { "d", "D" }, { "e", "E" }, { "f", "F" } };
    for (auto& command : commands) {
      command.role = kit.command_role;
    }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + gui::UiPx(40));
    if (comp::DrawCommands("grid", { commands, 6 }, kit.commands)) {
      ++kit.actions;
    }
    // Independent legacy row: negative SameLine spacing means the current style gap, not -1 px.
    ImGui::Dummy(ImVec2(90, ImGui::GetFrameHeight()));
    const float right = ImGui::GetItemRectMax().x;
    ImGui::SameLine(0, kit.command_role == comp::Command::Role::kChoice ? 0 : -1);
    ImGui::Dummy(ImVec2(90, ImGui::GetFrameHeight()));
    kit.legacy_command_gap = ImGui::GetItemRectMin().x - right;
  } else if (kit.mode == 3) {
    if (auto result = comp::DrawModalDialog("dialogs", kit.dialogs, [](const comp::ModalDialog&) {
          ImGui::InputText("Modal text", kit.text, sizeof(kit.text));
          if (ImGui::Button("Open child")) {
            ImGui::OpenPopup("Child popup");
          }
          if (ImGui::BeginPopup("Child popup")) {
            ImGui::TextUnformatted("Child owns the first Escape");
            ImGui::EndPopup();
          }
          return ImGui::Button("Custom accept") ? std::optional<comp::ModalOutcome>(comp::ModalOutcome::kAccepted) :
                                                  std::nullopt;
        })) {
      kit.result = result;
    }
  } else if (kit.mode == 5) {
    const comp::Command action[]{ { "edit", "Edit" }, { "copy", "Copy" }, { "toggle", "Participates" } };
    comp::Card cards[]{ { 1, "One", "First crystal", "Plate", kit.boolean, { action, 3 } },
                        { (uint64_t{ 1 } << 40) + 1, "Two", "Second crystal", "Column", true, { action, 3 } } };
    for (auto& card : cards) {
      card.selectable = kit.selectable;
      card.link_group = kit.linked ? 1 : 0;
      card.number_link_group = true;
      card.link_tooltip = "Shared with: sibling";
    }
    auto edit =
        comp::DrawCardList("cards", { cards, kit.linked ? size_t{ 1 } : size_t{ 2 } }, kit.cards, kit.card_state);
    if (kit.linked) {
      comp::DrawCardList("cards_sibling_list", { cards + 1, 1 }, kit.cards, kit.sibling_list_state);
    }
    if (edit.selected) {
      kit.cards.selected = edit.selected;
    }
    if (edit.reorder) {
      kit.reorder = edit.reorder;
    }
    if (edit.toggle) {
      kit.boolean = edit.toggle->enabled;
      ++kit.toggles;
    }
    if (edit.action) {
      ++kit.actions;
    }
  }
  ImGui::End();
}

void StartKit(ImGuiTestContext* ctx, int mode) {
  ResetTestState();
  kit = KitProbe{};
  kit.mode = mode;
  ctx->Yield(3);
  ctx->SetRef("Kit probe");
}

}  // namespace

void RegisterComponentTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "overlay_keys_survive_reorder_omission_and_disabled_rows");
    t->GuiFunc = DrawOverlayProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      overlay_probe = {};
      overlay_probe.rows = { { "first", "First" },
                             { "second", "Second" },
                             { "blocked", "Unavailable", nullptr, false, "No active path" } };
      ctx->Yield(3);
      ctx->SetRef("Overlay probe");
      ctx->ItemClick("Overlays");
      ctx->SetRef("//$FOCUSED");
      const auto first_id = ctx->ItemInfo("###first").ID;
      ctx->ItemClick("###second");
      IM_CHECK(overlay_probe.key == "second");
      IM_CHECK_EQ(overlay_probe.edits, 1);
      std::swap(overlay_probe.rows[0], overlay_probe.rows[1]);
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo("###first").ID, first_id);
      ctx->ItemClick("###first");
      IM_CHECK(overlay_probe.key == "first");
      IM_CHECK_EQ(overlay_probe.edits, 2);
      const auto blocked = ctx->ItemInfo("###blocked");
      IM_CHECK((blocked.ItemFlags & ImGuiItemFlags_Disabled) != 0);
      ctx->MouseMoveToPos(blocked.RectFull.GetCenter());
      ctx->MouseClick(0);
      IM_CHECK_EQ(overlay_probe.edits, 2);
      overlay_probe.rows.erase(overlay_probe.rows.begin());
      ctx->Yield(2);
      IM_CHECK(!ctx->ItemExists("###second"));
      ctx->ItemClick("###first");
      IM_CHECK(overlay_probe.key == "first");
      IM_CHECK_EQ(overlay_probe.edits, 3);
      ctx->KeyPress(ImGuiKey_Escape);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "typed_fields_and_domain_borrow_values_in_both_label_layouts");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 0);
      IM_CHECK_EQ(kit.scalar, 10000);
      IM_CHECK_EQ(kit.edits, 0);
      const ImGuiID scalar_id = ctx->ItemInfo("domain/**/##Mean###scalar_input").ID;
      const auto trailing = ctx->ItemInfo("domain/**/##Mean###scalar_slider").RectFull;
      ctx->ItemInputValue("integer/**/##Max hits###integer_input", 7);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.integer, 7);
      ctx->ItemClick("boolean/###boolean");
      ctx->Yield(2);
      IM_CHECK(kit.boolean);
      ctx->SetRef("Kit probe/choice");
      ctx->ComboClick("###choice/Absolute");
      ctx->SetRef("Kit probe");
      ctx->Yield(2);
      IM_CHECK_EQ(kit.choice, 1);
      ctx->ItemInputValue("domain/**/##Mean###scalar_input", 12.5f);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.scalar, 12.5f);
      kit.layout.label = comp::LabelPlacement::kLeading;
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo("domain/**/##Mean###scalar_input").ID, scalar_id);
      IM_CHECK_GT(ctx->ItemInfo("domain/**/##Mean###scalar_slider").RectFull.Min.x, trailing.Min.x);
      ctx->ItemInputValue("domain/**/##Mean###scalar_input", 25.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.scalar, 25);
      // The colour widget's numeric channel is a real borrowed edit, not a picker-state mirror.
      ctx->ItemInputValue("color/###color/##X", 0.6f);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.color[0], 0.6f);
      kit.input.renderer.tone = LUMICE_TONE_PRINT;
      ctx->Yield(2);
      IM_CHECK(!comp::BindField("overlay_grid_color", kit.input).Enabled());
      IM_CHECK_EQ(kit.exact_integer, 16777217);
      ctx->ItemInputValue("exact_integer/###integer_input", 16777219);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.exact_integer, 16777219);
      kit.input_only = true;
      ctx->Yield(2);
      ctx->ItemInputValue("domain/###scalar_input", 23.5f);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.scalar, 23.5f);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "validated_text_enter_escape_tab_and_trailing_action");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 1);
      ctx->ItemClick("validated/###text");
      ctx->KeyCharsReplace("accepted");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.enters, 1);
      IM_CHECK_EQ(kit.submissions, 1);
      IM_CHECK_STR_EQ(kit.text, "accepted");
      kit.invalid = true;
      ctx->ItemClick("validated/###text");
      ctx->KeyCharsReplace("bad");
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.enters, 2);
      IM_CHECK_EQ(kit.submissions, 1);
      ctx->ItemClick("validated/###text");
      ctx->KeyCharsReplace("temporary");
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.cancellations, 1);
      IM_CHECK_STR_EQ(kit.text, "bad");
      ctx->ItemClick("validated/###text");
      ctx->KeyPress(ImGuiKey_Tab);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.tabs, 1);
      ctx->ItemClick("validated/Action");
      ctx->Yield(2);
      IM_CHECK_EQ(kit.actions, 1);
      kit.text_enabled = false;
      ctx->Yield(2);
      IM_CHECK((ctx->ItemInfo("validated/###text").ItemFlags & ImGuiItemFlags_Disabled) != 0);
      const int edits = kit.edits;
      ctx->ItemClick("validated/###text");
      ctx->KeyChars("ignored");
      ctx->Yield(2);
      IM_CHECK_EQ(kit.edits, edits);
      IM_CHECK_STR_EQ(kit.text, "bad");
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "command_grid_wraps_by_columns_and_width");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 2);
      kit.commands.columns = 3;
      ctx->Yield(2);
      const auto a = ctx->ItemInfo("grid/a/###command").RectFull;
      const auto c = ctx->ItemInfo("grid/c/###command").RectFull;
      const auto d = ctx->ItemInfo("grid/d/###command").RectFull;
      IM_CHECK_EQ(a.Min.y, c.Min.y);
      IM_CHECK_GT(d.Min.y, a.Min.y);
      IM_CHECK_EQ(a.Min.x, d.Min.x);
      ctx->ItemClick("grid/f/###command");
      IM_CHECK_EQ(kit.actions, 1);
      kit.commands.columns = 0;
      kit.commands.slot_width = gui::UiPx(90);
      kit.commands.wrap_width = 190;
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo("grid/a/###command").RectFull.Min.y, ctx->ItemInfo("grid/b/###command").RectFull.Min.y);
      IM_CHECK_GT(ctx->ItemInfo("grid/c/###command").RectFull.Min.y, ctx->ItemInfo("grid/b/###command").RectFull.Min.y);
      // Wrapping is opt-in; default action/toggle spacing must match the original SameLine row.
      kit.commands.wrap_width = 0;
      kit.command_role = comp::Command::Role::kAction;
      ctx->Yield(2);
      const auto action_a = ctx->ItemInfo("grid/a/###command").RectFull;
      const auto action_b = ctx->ItemInfo("grid/b/###command").RectFull;
      IM_CHECK_EQ(action_a.Min.y, action_b.Min.y);
      IM_CHECK_EQ(action_b.Min.x - action_a.Max.x, kit.legacy_command_gap);
      kit.command_role = comp::Command::Role::kToggle;
      ctx->Yield(2);
      const auto toggle_a = ctx->ItemInfo("grid/a/###command").RectFull;
      const auto toggle_b = ctx->ItemInfo("grid/b/###command").RectFull;
      IM_CHECK_EQ(toggle_a.Min.y, toggle_b.Min.y);
      IM_CHECK_EQ(toggle_b.Min.x - toggle_a.Max.x, kit.legacy_command_gap);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "floating_shell_has_explicit_flex_and_height_follow_state");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 4);
      ctx->SetRef("Floating kit###kit-float");
      IM_CHECK_GT(kit.window.flex.fixed_height, 0);
      IM_CHECK_GT(kit.window.flex.pane_height, 0);
      auto* window = ImGui::FindWindowByName("Floating kit###kit-float");
      IM_CHECK(window != nullptr);
      IM_CHECK(window->Flags & ImGuiWindowFlags_NoDocking);
      IM_CHECK(kit.window.height.follows_content);
      const float original_pane = kit.window.flex.pane_height;
      const auto original_size = window->Size;
      ctx->Yield(12);
      IM_CHECK_EQ(window->Size.y, original_size.y);
      IM_CHECK_EQ(kit.window.flex.pane_height, original_pane);
      ctx->WindowResize(window->ID, ImVec2(window->Size.x, window->Size.y + gui::UiPx(80)));
      ctx->Yield(2);
      IM_CHECK(!kit.window.height.follows_content);
      IM_CHECK_GT(kit.window.flex.pane_height, original_pane);
      ctx->ItemClick("Footer");
      lumice::test::TempDir first, second;
      IM_CHECK(first.Path() != second.Path());
      IM_CHECK(std::filesystem::exists(first.Path()));
      {
        lumice::test::ScopedFrameContext frame;
        frame.Frame([] {
          ImGui::Begin("Isolated fixture");
          ImGui::OpenPopup("Fixture modal");
          {
            lumice::test::ScopedTestModal modal("Fixture modal");
            if (modal) {
              ImGui::TextUnformatted("Body");
            }
          }
          ImGui::End();
        });
      }
      // This deterministic source drives the REAL reconciler, with an intentionally stale epoch.
      lumice::test::FakeEngineSession source;
      gui::PreviewSnapshot snap;
      snap.valid = true;
      snap.epoch = 1;
      snap.lifecycle = LUMICE_LIFECYCLE_COMPLETED;
      source.PublishAt(1, snap);
      snap.epoch = 2;
      source.PublishAt(3, snap);
      gui::GuiState::SimState state = gui::GuiState::SimState::kIdle;
      lumice::test::DriveMilliseconds(source, 2, [&](const auto& engine) {
        state = gui::ReconcileSimState(gui::RunIntent::kRunning, 2, engine.Snapshot(), false);
      });
      IM_CHECK_EQ(state, gui::GuiState::SimState::kSimulating);
      source.Advance(1);
      IM_CHECK_EQ(gui::ReconcileSimState(gui::RunIntent::kRunning, 2, source.Snapshot(), false),
                  gui::GuiState::SimState::kDone);
      IM_CHECK_EQ(source.Deliveries(), 2u);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "modal_queue_routes_escape_and_typed_acceptance");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 3);
      kit.dialogs.Push({ 1, comp::ModalKind::kConfirmation, "Confirm", "Proceed?" });
      kit.dialogs.Push({ 1, comp::ModalKind::kConfirmation, "Duplicate", "Not queued" });
      kit.dialogs.Push({ 2, comp::ModalKind::kNotice, "Notice", "Done" });
      ctx->Yield(4);
      IM_CHECK_EQ(kit.dialogs.Size(), 2u);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(3);
      IM_CHECK(kit.result.has_value());
      IM_CHECK_EQ(kit.result->id, 1u);
      IM_CHECK_EQ(kit.result->outcome, comp::ModalOutcome::kCancelled);
      auto* notice = ImGui::FindWindowByName("Notice###dialogs/2");
      IM_CHECK(notice != nullptr);
      ctx->SetRef(notice);
      ctx->ItemClick("actions/accept/###command");
      ctx->Yield(2);
      IM_CHECK_EQ(kit.result->id, 2u);
      IM_CHECK_EQ(kit.result->outcome, comp::ModalOutcome::kAccepted);
      kit.dialogs.Push({ 3, comp::ModalKind::kCustom, "Custom", "Custom body" });
      ctx->Yield(3);
      auto* custom = ImGui::FindWindowByName("Custom###dialogs/3");
      IM_CHECK(custom != nullptr);
      ctx->SetRef(custom);
      ctx->ItemClick("Custom accept");
      ctx->Yield(2);
      IM_CHECK_EQ(kit.result->id, 3u);
      IM_CHECK_EQ(kit.dialogs.Size(), 0u);
      kit.result.reset();
      kit.dialogs.Push({ 5, comp::ModalKind::kCustom, "Nested", "Nested popup cancellation" });
      ctx->Yield(3);
      auto* nested = ImGui::FindWindowByName("Nested###dialogs/5");
      IM_CHECK(nested != nullptr);
      ctx->SetRef(nested);
      ctx->ItemClick("Open child");
      ctx->Yield(2);
      IM_CHECK_EQ(ImGui::GetCurrentContext()->OpenPopupStack.Size, 2);
      IM_CHECK_EQ(ImGui::GetActiveID(), 0u);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.dialogs.Size(), 1u);
      IM_CHECK(!kit.result.has_value());
      IM_CHECK_EQ(ImGui::GetCurrentContext()->OpenPopupStack.Size, 1);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.dialogs.Size(), 0u);
      IM_CHECK(kit.result.has_value());
      IM_CHECK_EQ(kit.result->id, 5u);
      IM_CHECK_EQ(kit.result->outcome, comp::ModalOutcome::kCancelled);
      kit.result.reset();
      kit.dialogs.Push({ 6, comp::ModalKind::kCustom, "Editor", "Text editor cancellation" });
      ctx->Yield(3);
      auto* editor = ImGui::FindWindowByName("Editor###dialogs/6");
      IM_CHECK(editor != nullptr);
      ctx->SetRef(editor);
      ctx->ItemClick("Modal text");
      ctx->KeyCharsReplace("temporary");
      ctx->Yield(2);
      IM_CHECK_NE(ImGui::GetActiveID(), 0u);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.dialogs.Size(), 1u);
      IM_CHECK(!kit.result.has_value());
      IM_CHECK_STR_EQ(kit.text, "initial");
      IM_CHECK_EQ(ImGui::GetActiveID(), 0u);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_EQ(kit.dialogs.Size(), 0u);
      IM_CHECK(kit.result.has_value());
      IM_CHECK_EQ(kit.result->id, 6u);
      IM_CHECK_EQ(kit.result->outcome, comp::ModalOutcome::kCancelled);
      kit.dialogs.Push({ 4, comp::ModalKind::kNotice, "Withdrawn", "No longer needed" });
      ctx->Yield(3);
      kit.dialogs.Clear();
      ctx->Yield(3);
      IM_CHECK_EQ(ImGui::GetCurrentContext()->OpenPopupStack.Size, 0);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components",
                               "card_relations_use_theme_tiers_and_dashed_siblings_without_static_borders");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 5);
      kit.linked = true;
      kit.cards.relations = &kit.relations;
      kit.cards.thumbnail_width = 32;
      kit.cards.thumbnail = [](const comp::Card& card, comp::CanvasRect slot) {
        if (card.id == 1) {
          kit.thumbnail_rect = slot;
        }
        ImGui::GetWindowDrawList()->AddRectFilled(slot.min, slot.max, ImGui::GetColorU32(ImGuiCol_TextDisabled));
      };
      ctx->MouseMoveToPos({ 0, 0 });
      ctx->Yield(3);
      const auto first = ctx->ItemInfo("cards/1/###card").RectFull;
      const auto second = ctx->ItemInfo("cards_sibling_list/1099511627777/###card").RectFull;
      const auto count = [&](ImRect hit, ImU32 color) {
        hit.Expand(gui::UiPx(6));
        int n = 0;
        for (const auto& v : ctx->GetWindowByRef("//Kit probe")->DrawList->VtxBuffer) {
          n += hit.Contains(v.pos) && v.col == color;
        }
        return n;
      };
      IM_CHECK_EQ(kit.thumbnail_rect.min.x, first.Min.x);
      IM_CHECK_EQ(kit.thumbnail_rect.max.x - kit.thumbnail_rect.min.x, gui::UiPx(32));
      IM_CHECK_EQ(kit.thumbnail_rect.max.y - kit.thumbnail_rect.min.y, gui::UiPx(32));
      IM_CHECK_EQ((kit.thumbnail_rect.min.y + kit.thumbnail_rect.max.y) * .5f, first.GetCenter().y);
      IM_CHECK_GT(count(first, ImGui::GetColorU32(ImGuiCol_Border)), 0);
      IM_CHECK_EQ(count(first, ImGui::GetColorU32(gui::AccentColor(.75f))), 0);
      IM_CHECK_GT(count(first, ImGui::GetColorU32(gui::GroupSwatchColor(1))), 0);
      ctx->MouseMoveToPos(first.GetCenter());
      ctx->Yield(3);
      IM_CHECK_GT(count(first, ImGui::GetColorU32(gui::AccentColor(.55f))), 0);
      IM_CHECK_GT(count(second, ImGui::GetColorU32(gui::AccentColor(.40f))), 30);
      ctx->MouseMoveToPos(second.GetCenter());
      ctx->Yield(3);
      IM_CHECK_GT(count(first, ImGui::GetColorU32(gui::AccentColor(.40f))), 30);
      IM_CHECK_GT(count(second, ImGui::GetColorU32(gui::AccentColor(.55f))), 0);
      kit.cards.selected = 1;
      kit.cards.selected_link_group = 1;
      ctx->MouseMoveToPos(second.GetCenter());
      ctx->Yield(3);
      const int primary = count(first, ImGui::GetColorU32(gui::AccentColor(.75f)));
      IM_CHECK_GT(primary, 0);
      IM_CHECK_GT(count(second, ImGui::GetColorU32(gui::AccentColor(.50f))), primary * 2);
      IM_CHECK_EQ(count(second, ImGui::GetColorU32(gui::AccentColor(.55f))), 0);
      kit.cards.editing = true;
      ctx->Yield(2);
      IM_CHECK_GT(count(first, ImGui::GetColorU32(gui::AccentColor(1))), 0);
      IM_CHECK_GT(count(second, ImGui::GetColorU32(gui::AccentColor(.65f))), 30);
      IM_CHECK_EQ(count(first, ImGui::GetColorU32(gui::AccentColor(.75f))), 0);
      // The final non-transparent vertices are frame ink, after the thumbnails/text/badges.
      const auto& vertices = ctx->GetWindowByRef("//Kit probe")->DrawList->VtxBuffer;
      ImU32 last = 0;
      for (const auto& v : vertices) {
        if (v.col & IM_COL32_A_MASK) {
          last = v.col;
        }
      }
      IM_CHECK_EQ(last, ImGui::GetColorU32(gui::AccentColor(.65f)));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "cards_use_full_stable_ids_reorder_events_and_view_local_pulses");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 5);
      kit.cards.thumbnail_width = 32;
      kit.cards.thumbnail = [](const comp::Card&, comp::CanvasRect slot) {
        ++kit.thumbnails;
        ImGui::GetWindowDrawList()->AddRectFilled(slot.min, slot.max, ImGui::GetColorU32(ImGuiCol_TextDisabled));
      };
      ctx->Yield(2);
      IM_CHECK_GT(kit.thumbnails, 0);
      ctx->ItemClick("cards/1099511627777/###card");
      ctx->Yield(2);
      IM_CHECK(kit.cards.selected == (uint64_t{ 1 } << 40) + 1);
      IM_CHECK_EQ(kit.toggles, 0);
      kit.cards.mode = comp::CardMode::kReorderable;
      kit.cards.height = 88;
      kit.cards.creation_sequence = 1;
      kit.cards.created_id = 1;
      ctx->Yield(2);
      IM_CHECK(kit.card_state.pulse_id == 1);
      ctx->ItemClick("cards/1/actions/toggle/###command");
      ctx->Yield(2);
      IM_CHECK(kit.boolean);
      IM_CHECK_EQ(kit.toggles, 1);
      kit.cards.vertical_actions = true;
      ctx->Yield(2);
      const auto select = ctx->ItemInfo("cards/1/###card").RectFull;
      const auto edit = ctx->ItemInfo("cards/1/actions/edit/###command").RectFull;
      const auto copy = ctx->ItemInfo("cards/1/actions/copy/###command").RectFull;
      IM_CHECK_EQ(edit.Min.x, copy.Min.x);
      IM_CHECK_GE(copy.Min.x, select.Max.x);
      IM_CHECK_GT(copy.Min.y, edit.Min.y);
      ctx->ItemClick("cards/1/actions/edit/###command");
      IM_CHECK_EQ(kit.actions, 1);
      const auto from_rect = ctx->ItemInfo("cards/1/###card").RectFull;
      const auto to_rect = ctx->ItemInfo("cards/1099511627777/###card").RectFull;
      const ImVec2 from(from_rect.Min.x + gui::UiPx(16), from_rect.GetCenter().y);
      const ImVec2 to(to_rect.GetCenter().x, to_rect.Max.y - gui::UiPx(3));
      ctx->MouseMoveToPos(from);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(to);
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(kit.reorder.has_value());
      IM_CHECK_EQ(kit.reorder->from_id, 1u);
      IM_CHECK_EQ(kit.reorder->to_id, (uint64_t{ 1 } << 40) + 1);
      ctx->SleepNoSkip(0.9f, 1.0f / 60);
      IM_CHECK(!kit.card_state.pulse_id);
      ctx->Yield(3);
      IM_CHECK(!kit.card_state.pulse_id);  // the same sequence cannot rearm it
      kit.cards.creation_sequence = 2;
      ctx->Yield(2);
      IM_CHECK(kit.card_state.pulse_id == 1);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "thumbnail_drag_admission_gap_ink_and_passive_body_dimming");
    t->GuiFunc = DrawKit;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      StartKit(ctx, 5);
      kit.cards.mode = comp::CardMode::kReorderable;
      kit.cards.vertical_actions = true;
      kit.cards.height = 88;
      kit.cards.thumbnail_width = 32;
      kit.cards.thumbnail = [](const comp::Card& card, comp::CanvasRect rect) {
        if (card.id == 1) {
          kit.thumbnail_rect = rect;
          kit.thumbnail_alpha = ImGui::GetStyle().Alpha;
        }
        ImGui::GetWindowDrawList()->AddRectFilled(rect.min, rect.max, ImGui::GetColorU32(ImGuiCol_Text));
      };
      ctx->Yield(2);
      const auto first = ctx->ItemInfo("cards/1/###card").RectFull;
      const auto second = ctx->ItemInfo("cards/1099511627777/###card").RectFull;
      const ImVec2 thumb((kit.thumbnail_rect.min.x + kit.thumbnail_rect.max.x) * .5f, first.GetCenter().y);
      const ImVec2 upper(second.GetCenter().x, second.Min.y + 2);
      const ImVec2 lower(second.GetCenter().x, second.Max.y - 2);
      const auto has_line = [&](float y = -1) {
        const auto* ink = ctx->GetWindowByRef("//Kit probe")->DrawList;
        return std::any_of(ink->VtxBuffer.begin(), ink->VtxBuffer.end(), [&](const ImDrawVert& v) {
          return v.col == ImGui::GetColorU32(gui::AccentColor()) && (y < 0 || std::abs(v.pos.y - y) <= gui::UiPx(2));
        });
      };
      ctx->MouseMoveToPos(thumb);
      ctx->Yield(2);
      IM_CHECK_EQ(ImGui::GetMouseCursor(), ImGuiMouseCursor_Hand);
      ctx->MouseClick(0);
      IM_CHECK(kit.cards.selected == 1);
      kit.cards.selected.reset();
      ctx->MouseMoveToPos(first.GetCenter());
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(lower);
      ctx->Yield(2);
      IM_CHECK(ImGui::GetDragDropPayload() == nullptr);
      IM_CHECK_NE(ImGui::GetMouseCursor(), ImGuiMouseCursor_Hand);
      ctx->MouseUp(0);
      IM_CHECK(!kit.reorder);
      ctx->MouseMoveToPos(thumb);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(upper);
      ctx->Yield(3);
      IM_CHECK(ImGui::GetDragDropPayload() != nullptr);
      IM_CHECK(!has_line());  // before the next card is the source's second no-op gap
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(!kit.reorder);
      ctx->MouseMoveToPos(thumb);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ first.GetCenter().x, first.Min.y + 2 });
      ctx->Yield(2);
      IM_CHECK(!has_line());  // before the source is its first no-op gap
      ctx->MouseMoveToPos(lower);
      ctx->Yield(3);
      IM_CHECK(has_line(second.Max.y + gui::UiPx(kit.cards.inner_padding) + ImGui::GetStyle().ItemSpacing.y * .5f));
      IM_CHECK_EQ(ImGui::GetMouseCursor(), ImGuiMouseCursor_Hand);
      IM_CHECK(ImGui::GetCurrentContext()->DragDropAcceptFlags & ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(kit.reorder && kit.reorder->insert_after);
      kit.reorder.reset();
      ctx->MouseMoveToPos({ thumb.x, second.GetCenter().y });
      ctx->MouseDown(0);
      ctx->MouseMoveToPos({ first.GetCenter().x, first.Min.y + 2 });
      ctx->Yield(3);
      IM_CHECK(has_line());
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(kit.reorder && !kit.reorder->insert_after && kit.reorder->to_id == 1);
      // Pick-link mode and unselectable cards never advertise or admit a reorder.
      kit.cards.select_on_press = true;
      ctx->MouseMoveToPos(thumb);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(lower);
      ctx->Yield(2);
      IM_CHECK(ImGui::GetDragDropPayload() == nullptr);
      ctx->MouseUp(0);
      kit.cards.select_on_press = false;
      kit.selectable = false;
      ctx->MouseMoveToPos(thumb);
      ctx->Yield(2);
      IM_CHECK_NE(ImGui::GetMouseCursor(), ImGuiMouseCursor_Hand);
      kit.selectable = true;
      // Alpha affects passive ink, never input availability or action-rail paint.
      kit.cards.body = [](const comp::Card& card, comp::CanvasRect rect) {
        if (card.id == 1) {
          kit.body_alpha = ImGui::GetStyle().Alpha;
        }
        ImGui::SetCursorScreenPos(rect.min);
        ImGui::TextUnformatted(card.title);
      };
      ctx->Yield(2);
      IM_CHECK_EQ(kit.body_alpha, ImGui::GetStyle().Alpha * ImGui::GetStyle().DisabledAlpha);
      IM_CHECK_EQ(kit.thumbnail_alpha, kit.body_alpha);
      ctx->ItemClick("cards/1/actions/toggle/###command");
      ctx->Yield(2);
      IM_CHECK(kit.boolean);
      IM_CHECK_EQ(kit.body_alpha, ImGui::GetStyle().Alpha);
      // No-thumbnail lists keep their original whole-card source.
      kit.cards.thumbnail = {};
      kit.reorder.reset();
      ctx->Yield(2);
      ctx->MouseMoveToPos(first.GetCenter());
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(lower);
      ctx->Yield(3);
      IM_CHECK(ImGui::GetDragDropPayload() != nullptr);
      ctx->MouseUp(0);
      ctx->Yield(2);
      IM_CHECK(kit.reorder.has_value());
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "records_and_switches_borrow_values_and_emit_only_edits");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 0);
      IM_CHECK_EQ(g.visits, 1);
      IM_CHECK(g.number_heading_visible);
      IM_CHECK_EQ(g.switches, 0);
      IM_CHECK(!g.layer);
      ctx->ItemClick("records/layer/graphics/visibility/graphics/##switch");
      ctx->Yield(2);
      IM_CHECK(g.layer);
      IM_CHECK_EQ(g.switches, 1);
      ctx->Yield(3);
      IM_CHECK_EQ(g.switches, 1);
      ctx->ItemClick("records/result/name/###select");
      IM_CHECK_EQ(g.row_clicks, 1);
      const int last_switch = ctx->ItemInfo("records/layer/graphics/visibility/graphics/##switch").TimestampMain;
      g.unavailable = true;
      ctx->Yield(2);
      // The test engine retains item records after disappearance: no fresh submission is the ruler.
      IM_CHECK_EQ(ctx->ItemInfo("records/layer/graphics/visibility/graphics/##switch").TimestampMain, last_switch);
      IM_CHECK(!ctx->ItemExists("records/layer/labels/visibility/labels/##switch"));
      IM_CHECK_EQ(g.switches, 1);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "scalar_does_not_publish_display_clamps_and_obeys_edited_copy");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 1);
      IM_CHECK_EQ(g.scalar, 10000);
      IM_CHECK_EQ(g.scalar_edits, 0);
      g.scalar = 12;
      g.input.renderer.lens_type = gui::kLensTypeGlobe;
      ctx->Yield(2);
      IM_CHECK(!comp::BindField("renderer.roll", g.input).Enabled());
      ctx->ItemClick("roll/**/##Roll###scalar_slider");
      ctx->Yield(2);
      IM_CHECK_EQ(g.scalar, 12);
      IM_CHECK_EQ(g.scalar_edits, 0);
      g.input.renderer.lens_type = gui::kLensTypeLinear;
      ctx->Yield(2);
      IM_CHECK(comp::BindField("renderer.roll", g.input).Enabled());
      ctx->ItemInputValue("roll/**/##Roll###scalar_input", 23.0f);
      ctx->Yield(2);
      IM_CHECK_EQ(g.scalar, 23);
      IM_CHECK_GE(g.scalar_edits, 1);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "command_choice_reselect_is_noop_follow_is_an_action");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 2);
      ctx->ItemClick("commands/explicit/###command");
      IM_CHECK_EQ(g.commands, 0);
      ctx->ItemClick("commands/export/###command");
      IM_CHECK_EQ(g.commands, 0);
      ctx->ItemClick("commands/follow/###command");
      IM_CHECK_EQ(g.commands, 1);
      IM_CHECK(!g.explicit_choice);
      ctx->ItemClick("commands/follow/###command");
      IM_CHECK_EQ(g.commands, 2);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->ItemClick("commands/follow/###command");
      ctx->KeyUp(ImGuiMod_Alt);
      IM_CHECK_EQ(g.commands, 3);
      IM_CHECK_STR_EQ(g.last_command.c_str(), "alternate");
      ctx->ItemClick("commands/follow/###command");
      IM_CHECK_STR_EQ(g.last_command.c_str(), "follow");
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "command_tones_override_groups_without_style_leaks");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 7);
      ctx->MouseMoveToPos(ImVec2(-100, -100));
      const auto has_fill = [&](const char* ref, ImU32 color) {
        const auto item = ctx->ItemInfo(ref);
        const auto uv = ImGui::GetFontTexUvWhitePixel();
        return std::any_of(item.Window->DrawList->VtxBuffer.begin(), item.Window->DrawList->VtxBuffer.end(),
                           [&](const auto& v) {
                             return item.RectFull.Contains(v.pos) && v.uv.x == uv.x && v.uv.y == uv.y && v.col == color;
                           });
      };
      IM_CHECK(g.styles_restored && g.stop != g.neutral && g.run != g.stop);
      IM_CHECK(has_fill("tones/neutral/###command", g.neutral));
      IM_CHECK(has_fill("tones/override/###command", g.stop));
      IM_CHECK(has_fill("tones/inherit/###command", g.neutral));
      g.group_tone = comp::CommandLayout::Tone::kRun;
      ctx->Yield(2);
      IM_CHECK(g.styles_restored);
      IM_CHECK(has_fill("tones/neutral/###command", g.neutral));
      IM_CHECK(has_fill("tones/override/###command", g.stop));
      IM_CHECK(has_fill("tones/inherit/###command", g.run));
      g.group_tone = comp::CommandLayout::Tone::kStop;
      ctx->Yield(2);
      IM_CHECK(g.styles_restored);
      IM_CHECK(has_fill("tones/neutral/###command", g.neutral));
      IM_CHECK(has_fill("tones/override/###command", g.run));
      IM_CHECK(has_fill("tones/inherit/###command", g.stop));
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "canvas_admission_capture_and_cancellation");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 3);
      g.input.renderer.lens_type = gui::kLensTypeGlobe;
      ctx->Yield(2);
      ctx->MouseMoveToPos(At(120, 100));
      ctx->MouseClick(0);
      IM_CHECK(g.capture.action.empty());
      IM_CHECK_EQ(g.presses, 0);
      g.input.renderer.lens_type = gui::kLensTypeLinear;
      ctx->Yield(2);
      ctx->MouseDown(0);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.capture.action.c_str(), "roll");
      g.alt_route = true;
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseMoveToPos(At(200, 100));
      IM_CHECK_STR_EQ(g.capture.action.c_str(), "roll");
      g.input.renderer.lens_type = gui::kLensTypeGlobe;
      ctx->Yield(2);
      IM_CHECK(g.capture.action.empty());
      IM_CHECK_EQ(g.cancellations, 1);
      g.input.renderer.lens_type = gui::kLensTypeLinear;
      ctx->Yield(2);
      IM_CHECK_EQ(g.presses, 1);
      ctx->MouseUp(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g.releases, 1);
      IM_CHECK(g.stationary);
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(At(250, 100));
      ctx->MouseUp(0);
      IM_CHECK(!g.stationary);
      ctx->KeyDown(ImGuiMod_Alt);
      ctx->MouseDown(0);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.capture.action.c_str(), "explicit-pick");
      g.cancel = true;
      ctx->Yield(2);
      IM_CHECK(g.capture.action.empty());
      g.cancel = false;
      ctx->Yield(2);
      IM_CHECK(g.capture.suppressed);
      ctx->MouseUp(0);
      ctx->KeyUp(ImGuiMod_Alt);
      ctx->Yield(2);
      IM_CHECK(!g.capture.suppressed);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "search_resizes_without_losing_identity_text_or_edit_focus");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 5);
      const ImGuiID id = ctx->ItemInfo("search/###search").ID;
      ctx->ItemClick("search/###search");
      ctx->KeyChars("1-3");
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.search, "1-3");
      IM_CHECK_GT(g.search_edits, 0);
      IM_CHECK_EQ(g.find_next, 0);
      g.search_width = 150;
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo("search/###search").ID, id);
      ctx->KeyChars("-4");  // no refocus after the full/narrow transition
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.search, "1-3-4");
      const int edits = g.search_edits;
      ctx->KeyPress(ImGuiKey_Enter);
      ctx->Yield(2);
      IM_CHECK_EQ(g.find_next, 1);
      IM_CHECK_EQ(g.search_edits, edits);
      IM_CHECK_EQ(ImGui::GetActiveID(), id);
      g.search_width = 500;
      ctx->Yield(2);
      IM_CHECK_EQ(ctx->ItemInfo("search/###search").ID, id);
      IM_CHECK_STR_EQ(g.search, "1-3-4");
      IM_CHECK_EQ(g.find_next, 1);
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.search, "");
      ctx->KeyCharsReplace("clear me");
      ctx->Yield(2);
      ctx->ItemClick("search/###clear");
      ctx->Yield(2);
      IM_CHECK_STR_EQ(g.search, "");
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "record_reveal_uses_table_scroll_coordinates_in_both_directions");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 6);
      IM_CHECK_EQ(g.scroll, 0);
      g.reveal_row = g.observed_row = 30;
      ctx->Yield(3);
      IM_CHECK_GT(g.scroll, 0);
      IM_CHECK_GE(g.row_top.y, g.viewport_top);
      IM_CHECK_LE(g.row_bottom.y, g.viewport_bottom);
      const float first_scroll = g.scroll;
      g.reveal_row = g.observed_row = 20;
      ctx->Yield(3);  // reveal above while already scrolled: do not add the existing offset twice
      IM_CHECK_LT(g.scroll, first_scroll);
      IM_CHECK_GE(g.row_top.y, g.viewport_top);
      IM_CHECK_LE(g.row_bottom.y, g.viewport_bottom);
      g.reveal_row = g.observed_row = 45;
      ctx->Yield(3);
      IM_CHECK_GT(g.scroll, first_scroll);
      IM_CHECK_GE(g.row_top.y, g.viewport_top);
      IM_CHECK_LE(g.row_bottom.y, g.viewport_bottom);
      const float last_scroll = g.scroll;
      g.reveal_row = 45;
      ctx->Yield(3);
      IM_CHECK_EQ(g.scroll, last_scroll);  // already visible is not recentered
      IM_CHECK_EQ(g.parent_scroll, 0);
    };
  }
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "ink_picks_only_visible_source_bound_geometry");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 4);
      IM_CHECK(g.dash_vertices > 8 && g.dash_vertices < 1000);
      IM_CHECK_EQ(g.clipped_dash_vertices, 0);
      g.pick = true;
      g.hit_position = At(10, 50);
      ctx->Yield(2);
      IM_CHECK(g.hit.has_value());
      IM_CHECK_EQ(g.hit->curve, 7u);
      IM_CHECK_EQ(g.hit->node, 9u);
      g.hit_position = At(150, 50);  // finite points separated by missing data are NOT connected
      ctx->Yield(2);
      IM_CHECK(!g.hit);
      g.hit_position = At(100, 150);
      ctx->Yield(2);
      IM_CHECK(g.hit.has_value());
      IM_CHECK_EQ(g.hit->node, 17u);
      g.hit_position = At(300, 150);  // exact event pose is not a selectable node
      ctx->Yield(2);
      IM_CHECK(!g.hit);
      g.hit_position = At(-10, 50);  // clipped part of a real segment is not a hit target
      ctx->Yield(2);
      IM_CHECK(!g.hit);
      g.overlap = true;
      g.hit_position = At(100, 100);
      ctx->Yield(2);
      IM_CHECK(g.hit && g.hit->curve == 0);  // Later but farther strokes cannot steal the pick.
      g.overlap_offset = 0;
      ctx->Yield(2);
      IM_CHECK(g.hit && g.hit->curve == 0);  // Stable order on an exact distance tie.
      g.preferred_curve = 1;
      ctx->Yield(2);
      IM_CHECK(g.hit && g.hit->curve == 1);  // Current piece wins ties, not every later piece.
    };
  }
}
