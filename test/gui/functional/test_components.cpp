// Component fixtures use real frames and synthesized input, without adopting any product view.
#include <algorithm>
#include <cstring>
#include <limits>

#include "gui/components/controls.hpp"
#include "gui/destructive_style.hpp"
#include "gui/gui_state.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"
#include "imgui_internal.h"
#include "test_gui_shared.hpp"

namespace {
namespace comp = lumice::gui::components;

struct Probe {
  int mode = 0;
  gui::GuiState input;
  float scalar = 10000;
  int scalar_edits = 0, switches = 0, commands = 0, row_clicks = 0;
  bool layer = false, mixed = true, unavailable = false, explicit_choice = true;
  bool cancel = false, alt_route = false;
  bool stationary = false;
  comp::PressCapture capture;
  comp::CanvasEvent last;
  int presses = 0, cancellations = 0, releases = 0;
  ImVec2 origin{}, hit_position{};
  std::optional<comp::NodeHit> hit;
  bool pick = false;
  int dash_vertices = 0, clipped_dash_vertices = 0;
  int visits = 0;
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
    const comp::Column columns[] = { { "name", "Layer" }, { "graphics", "Graphics" }, { "labels", "Labels" } };
    g.visits = 0;
    comp::DrawRecords("records", { columns, 3 }, {}, [&](comp::RowCells& rows) {
      ++g.visits;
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
    const comp::Command commands[] = { { "explicit", "Explicit", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                         g.explicit_choice },
                                       { "follow", "Follow", "F", true, nullptr, comp::Command::Role::kAction, false },
                                       { "export", "Export", nullptr, false, "No result" } };
    if (auto command = comp::DrawCommands("commands", { commands, 3 })) {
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

}  // namespace

void RegisterComponentTests(ImGuiTestEngine* engine) {
  {
    auto* t = IM_REGISTER_TEST(engine, "components", "records_and_switches_borrow_values_and_emit_only_edits");
    t->GuiFunc = DrawProbe;
    t->TestFunc = [](ImGuiTestContext* ctx) {
      Start(ctx, 0);
      IM_CHECK_EQ(g.visits, 1);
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
    };
  }
}
