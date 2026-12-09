// The window's chrome: the top bar's shape, the collapse strips, and where the log panel sits in
// the stack.
//
// What this suite is for. These are the parts of the shell that have no state of their own — they
// are about where things are and what is on top of what, which is a property of a rendered frame
// and of nothing else. Two of them are load-bearing in a way that is easy to miss: a top-bar slot
// whose width changes with its label makes every control to its right jump while a simulation
// starts and stops, and a floating window that cannot come forward is a log panel the user cannot
// read once they have clicked anything else.
//
// Deliberately NOT here, with where each lives instead. What the Run slot DOES is
// functional/test_run_lifecycle.cpp — which states in so many words that the slot's width across
// its three labels is a separate proposition belonging to the top bar's chrome, i.e. here. What the
// log panel CONTAINS is functional/test_log_panel.cpp. Whether the Colors button opens the Colors
// window is functional/test_color_window.cpp.
//
// What a user sees when these break: a toolbar that shifts sideways the moment they press Run, a
// collapsed panel they cannot get back, or a log panel that vanishes behind the side panels as soon
// as they touch anything.

#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

#include "IconsFontAwesome6.h"
#include "gui/edit_modals.hpp"
#include "gui/file_io.hpp"  // DeserializeFromJson — the panorama case loads a scene like the GUI does
#include "gui/gui_constants.hpp"
#include "gui/log_sink.hpp"  // ImGuiLogSink — the panel's second gate
#include "gui/semantic_colors.hpp"
#include "gui/sim_state_rules.hpp"
#include "gui/theme.hpp"           // UiPx — the rendered gap reads the rule through the one outlet
#include "gui/toolbar_layout.hpp"  // TopBarGroupGapPt — the fit pin reads the rule's own function
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"  // kFactoryUiScaleMultiplier — the scale leg restores through it
#include "test_screenshot.hpp"    // SavePng / StripAlpha — the archived skeleton capture
// imgui_internal.h is normally an anti-pattern. Z-order has no public reading: it is the ORDER of
// ImGuiContext::Windows, and the two rules relied on here (BringWindowToDisplayFront splices to the
// back; a window created with NoBringToFrontOnFocus is pushed to the front, i.e. the bottom) are
// documented in the convention block at the top of src/gui/app_panels.cpp. An ImGui upgrade that
// changes either must update both.
#include "imgui_internal.h"
#include "test_gui_shared.hpp"

namespace {

// The top bar's run slot, under each of its three labels.
const char* const kRunBtn = "##TopBar/" ICON_FA_PLAY " Run";
const char* const kStopBtn = "##TopBar/" ICON_FA_STOP " Stop";
const char* const kStoppingBtn = "##TopBar/" ICON_FA_STOP " Stopping...";
const char* const kContinueBtn = "##TopBar/" ICON_FA_FORWARD " Continue";
const char* const kSettingsBtn = "##TopBar/###toolbar_settings";
// The workspace switch's two cells — a segmented pair, both drawn every frame. The tint on the
// current mode's cell is the only mode-dependent part: its click is a no-op, the other's switches.
const char* const kWorkspaceToAnalyzeBtn = "##TopBar/Analyze";
const char* const kWorkspaceToRenderBtn = "##TopBar/Render";
const char* const kRightToggleBtn = "##TopBar/" ICON_FA_CHEVRON_RIGHT "##right_panel_toggle";
const char* const kRevertBtn = "##TopBar/Revert";

// Every button on the top bar, in the order it is drawn. Revert is included on purpose while
// hidden: it is submitted at alpha 0 so the bar does not shift when it appears, and its hidden
// rectangle is the one that holds that space.
const char* const kTopBarButtons[] = {
  "##TopBar/" ICON_FA_CHEVRON_LEFT "##left_panel_toggle",
  kRunBtn,
  kContinueBtn,
  "##TopBar/###toolbar_new",
  "##TopBar/###toolbar_open",
  "##TopBar/###toolbar_save",
  "##TopBar/###toolbar_colors",
  "##TopBar/###toolbar_summary",
  kWorkspaceToRenderBtn,
  kWorkspaceToAnalyzeBtn,
  kSettingsBtn,
  kRevertBtn,
  kRightToggleBtn,
};
constexpr int kTopBarButtonCount = static_cast<int>(sizeof(kTopBarButtons) / sizeof(kTopBarButtons[0]));

// Index of a window in ImGui's submission-order list, or -1. Later index means visually higher.
int WindowStackIndex(const char* name) {
  ImGuiContext* g = ImGui::GetCurrentContext();
  for (int i = 0; i < g->Windows.Size; ++i) {
    if (std::strcmp(g->Windows[i]->Name, name) == 0) {
      return i;
    }
  }
  return -1;
}

// Set the shared window's size and wait for it to land — the splitters case's local shape,
// gathered once for the basis legs below.
void ApplyWindowBasis(ImGuiTestContext* ctx, int width, int height) {
  g_window_size_test.apply_aspect = false;
  g_window_size_test.width = width;
  g_window_size_test.height = height;
  g_window_size_test.done.store(false);
  g_window_size_test.requested.store(true);
  for (int i = 0; i < 20 && !g_window_size_test.done.load(); ++i) {
    ctx->Yield(1);
  }
  IM_CHECK(g_window_size_test.done.load());
  ctx->Yield(3);
}

// The containment evidence form: the item's FULL rectangle inside the host window's inner clip
// rect, four edges. RectClipped comparisons and RectFull area checks do not pass for containment
// — a half-clipped control satisfies both while being unreachable.
void AssertRectContained(ImGuiTestContext* ctx, const char* ref, ImGuiWindow* host) {
  const ImGuiTestItemInfo info = ctx->ItemInfo(ref, ImGuiTestOpFlags_NoError);
  if (info.ID == 0u) {
    IM_ERRORF("not found for containment in %s: %s", host->Name, ref);
    return;
  }
  IM_CHECK_GE(info.RectFull.Min.x, host->InnerClipRect.Min.x - 0.5f);
  IM_CHECK_LE(info.RectFull.Max.x, host->InnerClipRect.Max.x + 0.5f);
  IM_CHECK_GE(info.RectFull.Min.y, host->InnerClipRect.Min.y - 0.5f);
  IM_CHECK_LE(info.RectFull.Max.y, host->InnerClipRect.Max.y + 0.5f);
}

// The x of the top bar's vertical group rule inside [min_x, max_x], read off the rendered frame.
// The rule is the one top-bar geometry the item registry cannot answer — the separator is
// submitted with id 0, so no ItemInfo exists to query, and a total-gap assertion cannot tell
// "split as the share says" from "still even" or "sides swapped". Each rule is one unrounded
// filled quad (PrimRect: 4 vertices / 6 indices, no AA expansion) in the bar's own DrawList:
// exactly 1 px wide, the resolved Separator colour, and as tall as the buttons flanking it.
// Runs at the test tick (PostSwap), where the DrawList still holds the last completed frame —
// the next Begin clears it. Returns the quad's left x, or -1 when nothing matches.
float FindTopBarRuleX(ImGuiWindow* bar, float min_x, float max_x, float height) {
  ImDrawList* dl = bar->DrawList;
  const ImU32 sep_col = ImGui::GetColorU32(ImGuiCol_Separator);
  for (int i = 0; i + 5 < dl->IdxBuffer.Size; i += 6) {
    float min_vx = FLT_MAX;
    float max_vx = -FLT_MAX;
    float min_vy = FLT_MAX;
    float max_vy = -FLT_MAX;
    bool col_match = true;
    for (int k = 0; k < 6; ++k) {
      const ImDrawVert& v = dl->VtxBuffer[static_cast<int>(dl->IdxBuffer[i + k])];
      min_vx = std::min(min_vx, v.pos.x);
      max_vx = std::max(max_vx, v.pos.x);
      min_vy = std::min(min_vy, v.pos.y);
      max_vy = std::max(max_vy, v.pos.y);
      col_match = col_match && v.col == sep_col;
    }
    if (col_match && max_vx - min_vx == 1.0f && std::fabs(max_vy - min_vy - height) <= 0.5f && min_vx >= min_x &&
        max_vx <= max_x) {
      return min_vx;
    }
  }
  return -1.0f;
}

using ToolbarFrame = std::array<ImGuiTestItemInfo, kTopBarButtonCount>;

bool ToolbarHasText(ImGuiTestContext* ctx) {
  return std::strstr(ctx->ItemInfo("##TopBar/###toolbar_new").DebugLabel, " New") != nullptr;
}

// Independent acceptance: inspect submitted items and their FULL rectangles, not the renderer's
// width budget. Stable IDs avoid wildcard discovery yielding into a different frame.
ToolbarFrame ReadToolbarFrame(ImGuiTestContext* ctx, bool text) {
  ToolbarFrame frame{};
  ImGuiWindow* bar = ctx->GetWindowByRef("##TopBar");
  IM_CHECK_RETV(bar != nullptr, frame);
  for (int i = 0; i < kTopBarButtonCount; ++i) {
    const auto check_item = [&]() -> bool {
      const char* ref = i == 1 ? (gui::IsSimulating(gui::g_state.sim_state) ? kStopBtn :
                                  gui::IsStopping(gui::g_state.sim_state)   ? kStoppingBtn :
                                                                              kRunBtn) :
                                 kTopBarButtons[i];
      frame[i] = ctx->ItemInfo(ref, ImGuiTestOpFlags_NoError);
      IM_CHECK_RETV(frame[i].ID != 0, false);
      IM_CHECK_RETV(frame[i].TimestampMain >= ImGui::GetFrameCount() - 1, false);
      const ImRect& r = frame[i].RectFull;
      IM_CHECK_RETV(r.Min.x >= bar->InnerClipRect.Min.x - 0.5f && r.Max.x <= bar->InnerClipRect.Max.x + 0.5f, false);
      IM_CHECK_RETV(r.Min.y >= bar->InnerClipRect.Min.y - 0.5f && r.Max.y <= bar->InnerClipRect.Max.y + 0.5f, false);
      IM_CHECK_RETV(r.GetWidth() > 0.0f && r.GetHeight() > 0.0f, false);
      if (i > 0) {
        IM_CHECK_RETV(r.Min.x >= frame[i - 1].RectFull.Max.x, false);
      }

      return true;
    };
    if (!check_item()) {
      return frame;
    }
  }
  constexpr int kCommandIndices[] = { 3, 4, 5, 6, 7, 10 };
  const char* const words[] = { " New", " Open", " Save", " Colors", " Summary", " Settings" };
  for (int j = 0; j < 6; ++j) {
    const auto check_item = [&]() -> bool {
      const auto& item = frame[kCommandIndices[j]];
      IM_CHECK_RETV((std::strstr(item.DebugLabel, words[j]) != nullptr) == text, false);
      // All six still have their original icon; the visible prefix ends at the identity suffix.
      IM_CHECK_RETV(static_cast<unsigned char>(item.DebugLabel[0]) >= 0xe0, false);
      const float ink = ImGui::CalcTextSize(item.DebugLabel, nullptr, true).x;
      IM_CHECK_RETV(ink + ImGui::GetStyle().FramePadding.x * 2.0f <= item.RectFull.GetWidth() + 0.5f, false);

      return true;
    };
    if (!check_item()) {
      return frame;
    }
  }
  IM_CHECK_RETV(std::strcmp(frame[8].DebugLabel, "Render") == 0, frame);
  IM_CHECK_RETV(std::strcmp(frame[9].DebugLabel, "Analyze") == 0, frame);
  IM_CHECK_RETV(frame[8].RectFull.Max.x == frame[9].RectFull.Min.x, frame);
  // Settings must clear the whole right status pair, not just the Revert button.
  const float status_start =
      frame[11].RectFull.Min.x - ImGui::CalcTextSize(ICON_FA_CIRCLE_EXCLAMATION).x - ImGui::GetStyle().ItemSpacing.x;
  IM_CHECK_RETV(status_start - frame[10].RectFull.Max.x >= ImGui::GetStyle().ItemSpacing.x - 0.5f, frame);
  return frame;
}

void CheckToolbarUnmoved(ImGuiTestContext* ctx, const ToolbarFrame& before, bool text) {
  const ToolbarFrame after = ReadToolbarFrame(ctx, text);
  IM_CHECK(!ctx->IsError());
  // Run's label (and thus ID) can change; every rectangle, including its slot, must not.
  for (int i = 0; i < kTopBarButtonCount; ++i) {
    const ImGuiTestItemInfo& item = after[i];
    if (item.RectFull.Min.x != before[i].RectFull.Min.x || item.RectFull.Max.x != before[i].RectFull.Max.x) {
      IM_ERRORF("toolbar slot %d moved: [%.1f,%.1f] -> [%.1f,%.1f]", i, before[i].RectFull.Min.x,
                before[i].RectFull.Max.x, item.RectFull.Min.x, item.RectFull.Max.x);
      return;
    }
  }
}

bool ToolbarWarningPainted(ImGuiTestContext* ctx) {
  const auto mode = ctx->ItemInfo(kWorkspaceToRenderBtn);
  const auto summary = ctx->ItemInfo("##TopBar/###toolbar_summary");
  const ImU32 warning = ImGui::GetColorU32(gui::WarningTextColor());
  for (const ImDrawVert& v : mode.Window->DrawList->VtxBuffer) {
    if (v.col == warning && v.pos.x > summary.RectFull.Max.x && v.pos.x < mode.RectFull.Min.x) {
      return true;
    }
  }
  return false;
}

bool CaptureToolbarEvidence(ImGuiTestContext* ctx, const char* name, bool move_mouse = true) {
  if (move_mouse) {
    ctx->MouseMoveToPos(ImVec2(-100.0f, -100.0f));
  }
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
    ctx->Yield(1);
  }
  IM_CHECK_RETV(g_fullframe_capture.done.load(), false);
  const auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                            g_fullframe_capture.height);
  const std::string path = GuiTestTempPath(name).string();
  IM_CHECK_RETV(
      lumice::test::SavePng(path.c_str(), rgb.data(), g_fullframe_capture.width, g_fullframe_capture.height, 3), false);
  const auto& io = ImGui::GetIO();
  ctx->LogInfo(
      "[toolbar evidence] %s actual=%.0fx%.0f layout_scale=%.2f fb_scale=%.1fx%.1f capture=%dx%d text=%d warning=%d "
      "mode=%d",
      name, io.DisplaySize.x, io.DisplaySize.y, gui::CurrentUiScale(), io.DisplayFramebufferScale.x,
      io.DisplayFramebufferScale.y, g_fullframe_capture.width, g_fullframe_capture.height, ToolbarHasText(ctx),
      ToolbarWarningPainted(ctx), static_cast<int>(gui::g_state.workspace.mode));
  return true;
}

// Discover the first real integer width that renders words, without calling the production budget.
int FindToolbarTextBoundary(ImGuiTestContext* ctx, float scale) {
  int lo = static_cast<int>(1024 * scale);
  int hi = static_cast<int>(1600 * scale);
  ApplyWindowBasis(ctx, lo, static_cast<int>(640 * scale));
  IM_CHECK_RETV(!ToolbarHasText(ctx), 0);
  ApplyWindowBasis(ctx, hi, static_cast<int>(640 * scale));
  IM_CHECK_RETV(ToolbarHasText(ctx), 0);
  while (hi - lo > 1 && !ctx->IsError()) {
    const int mid = (lo + hi) / 2;
    ApplyWindowBasis(ctx, mid, static_cast<int>(640 * scale));
    if (ToolbarHasText(ctx)) {
      hi = mid;
    } else {
      lo = mid;
    }
  }
  ctx->LogInfo("[toolbar boundary] scale=%.2f compact=%d text=%d actual=%.0f", scale, lo, hi,
               ImGui::GetIO().DisplaySize.x);
  return hi;
}

}  // namespace

void RegisterShellChromeTests(ImGuiTestEngine* engine) {
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "analyze_discovery_toolbar_is_stable_and_fits");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedWindowBasis basis(ctx);
      struct ScaleRestore {
        ~ScaleRestore() { gui::SetUiScaleMultiplierImmediate(1.0f); }
      } restore;
      gui::g_state.workspace.mode = gui::GuiState::WorkspaceMode::kAnalyze;
      const char* whole_ref = "//##AnalyzePanorama/discovery_region/whole/###command";
      const char* point_ref = "//##AnalyzePanorama/discovery_region/point/###command";
      const char* options_ref = "//##AnalyzePanorama/###discovery_options";
      const char* run_ref = "//##AnalyzePanorama/discovery_run/run/###command";
      const char* layers_ref = "//##AnalyzePanorama/###canvas_layers";
      const auto check = [&](float scale, int width, int height) {
        gui::SetUiScaleMultiplierImmediate(scale);
        ApplyWindowBasis(ctx, width, height);
        ctx->Yield(3);
        const auto whole = ctx->ItemInfo(whole_ref);
        const auto point = ctx->ItemInfo(point_ref);
        const auto options = ctx->ItemInfo(options_ref);
        const auto run = ctx->ItemInfo(run_ref);
        const auto layers = ctx->ItemInfo(layers_ref);
        auto* canvas = ctx->GetWindowByRef("//##AnalyzePanorama");
        IM_CHECK(canvas != nullptr);
        IM_CHECK_FLOAT_NEAR(whole.RectFull.GetWidth(), point.RectFull.GetWidth(), 0.01f);
        IM_CHECK_FLOAT_NEAR(whole.RectFull.Max.x, point.RectFull.Min.x, 0.01f);
        IM_CHECK_FLOAT_NEAR(whole.RectFull.Min.y, layers.RectFull.Min.y, 0.01f);
        IM_CHECK_FLOAT_NEAR(whole.RectFull.Min.y, run.RectFull.Min.y, 0.01f);
        IM_CHECK_GE(whole.RectFull.Min.x, canvas->Pos.x);
        IM_CHECK_LE(layers.RectFull.Max.x + gui::InfoIconAdvance(), canvas->Pos.x + canvas->Size.x);
        const auto quick = ctx->ItemInfo("//##AnalyzePanorama/path_display/mc/###command", ImGuiTestOpFlags_NoError);
        const float next_x = quick.ID ? quick.RectFull.Min.x : layers.RectFull.Min.x;
        const float rule_x = FindTopBarRuleX(canvas, run.RectFull.Max.x, next_x, run.RectFull.GetHeight());
        IM_CHECK_GT(rule_x, 0.0f);
        IM_CHECK_GT(rule_x - run.RectFull.Max.x, next_x - rule_x - 1);
        IM_CHECK_FLOAT_NEAR(next_x - run.RectFull.Max.x,
                            gui::UiPx(gui::TopBarGroupGapPt((canvas->Size.x - gui::UiPx(12)) / scale)), 1.0f);
        ctx->ItemClick(point_ref);
        ctx->Yield(2);
        IM_CHECK_EQ(ctx->ItemInfo(options_ref).RectFull.Min.x, options.RectFull.Min.x);
        IM_CHECK_EQ(ctx->ItemInfo(run_ref).RectFull.Min.x, run.RectFull.Min.x);
        IM_CHECK_EQ(ctx->ItemInfo(layers_ref).RectFull.Min.x, layers.RectFull.Min.x);
        ctx->ItemClick(options_ref);
        ctx->SetRef(ctx->GetWindowByRef("//##AnalyzePanorama"));
        ctx->Yield(2);
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->ItemClick(whole_ref);
        ctx->Yield(2);
        IM_CHECK_EQ(ctx->ItemInfo(options_ref).RectFull.Min.x, options.RectFull.Min.x);
        IM_CHECK_EQ(ctx->ItemInfo(run_ref).RectFull.Min.x, run.RectFull.Min.x);
        IM_CHECK_EQ(ctx->ItemInfo(layers_ref).RectFull.Min.x, layers.RectFull.Min.x);
        const std::string filename = "analyze_toolbar_" + std::to_string(width) + "_scale_" +
                                     std::to_string(static_cast<int>(scale * 100)) + ".png";
        ctx->SetRef("");  // The shared capture helper also reads the top bar's root-level items.
        IM_CHECK(CaptureToolbarEvidence(ctx, filename.c_str()));
      };
      for (float scale : { 1.0f, 1.5f }) {
        check(scale, static_cast<int>(1600 * scale), static_cast<int>(980 * scale));
        if (ctx->IsError()) {
          return;
        }
        check(scale, static_cast<int>(1024 * scale), static_cast<int>(640 * scale));
        if (ctx->IsError()) {
          return;
        }
      }
    };
  }
  // The discontinuity is the valuable sample: one pixel below/at the real text boundary,
  // then first and settled frames of each business-state change. No state sets the label tier.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "adaptive_toolbar_boundary_and_state_slots");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      struct StopLatchRestore {
        ~StopLatchRestore() { gui::g_stop_inflight.store(false); }
      } stop_latch_restore;
      const ScopedWindowBasis basis(ctx);
      const int boundary = FindToolbarTextBoundary(ctx, 1.0f);
      IM_CHECK(boundary > 1024 && boundary < 1600);
      for (const int width : { 1024, 1600, boundary - 1, boundary }) {
        const auto check_basis = [&]() {
          ApplyWindowBasis(ctx, width, 640);
          const bool text = width >= boundary;
          const ToolbarFrame before = ReadToolbarFrame(ctx, text);
          if (ctx->IsError()) {
            return;
          }
          gui::ColorClassConfig cls;
          gui::ColorClassRefConfig ref;
          ref.layer_idx = 0;
          ref.crystal_pool_id = gui::g_state.layers[0].entries[0].crystal_id;
          ref.match_all = true;
          cls.match.push_back(ref);
          gui::g_state.raypath_color = { cls };
          ctx->Yield(1);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK(!ToolbarWarningPainted(ctx));
          if (ctx->IsError()) {
            return;
          }
          if (width == boundary || width == boundary - 1) {
            CaptureToolbarEvidence(ctx,
                                   text ? "toolbar_text_warning_before.png" : "toolbar_compact_warning_before.png");
            if (ctx->IsError()) {
              return;
            }
          }
          gui::g_state.raypath_color[0].visible = false;
          ctx->Yield(1);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK(ToolbarWarningPainted(ctx));
          if (ctx->IsError()) {
            return;
          }
          if (width == boundary || width == boundary - 1) {
            CaptureToolbarEvidence(ctx, text ? "toolbar_text_warning_shown.png" : "toolbar_compact_warning_shown.png");
            if (ctx->IsError()) {
              return;
            }
          }
          ctx->Yield(3);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          gui::g_state.raypath_color[0].visible = true;
          gui::g_state.last_uploaded_as_composite = true;
          ctx->Yield(1);
          IM_CHECK(!ToolbarWarningPainted(ctx));
          if (ctx->IsError()) {
            return;
          }
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          AssertRectContained(ctx, "##TopBar/Colored##CompositePreviewToggle", ctx->GetWindowByRef("##TopBar"));
          if (ctx->IsError()) {
            return;
          }
          // Fixed state probes cover the otherwise short async Stop label; actual Run/Stop input
          // is separately driven by run_lifecycle, not claimed by these deterministic frames.
          gui::g_state.run_intent = gui::RunIntent::kRunning;
          ctx->Yield(1);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          gui::g_state.run_intent = gui::RunIntent::kStopping;
          gui::g_stop_inflight.store(true);
          ctx->Yield(1);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          gui::g_stop_inflight.store(false);
          gui::g_state.run_intent = gui::RunIntent::kLoaded;
          gui::g_state.dirty = true;
          ctx->Yield(1);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK_EQ(gui::g_state.sim_state, gui::GuiState::SimState::kModified);
          if (ctx->IsError()) {
            return;
          }
          gui::g_state.dirty = false;
          gui::g_state.run_intent = gui::RunIntent::kNone;
          gui::g_state.last_uploaded_as_composite = false;
          gui::g_state.raypath_color.clear();
          ctx->Yield(3);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK(IsDisabled(ctx->ItemInfo(kRevertBtn)));
          if (ctx->IsError()) {
            return;
          }
          CaptureToolbarEvidence(ctx, width == 1024 ? "toolbar_compact_render.png" :
                                      width == 1600 ? "toolbar_text_render.png" :
                                      text          ? "toolbar_text_warning_cleared.png" :
                                                      "toolbar_compact_warning_cleared.png");
          if (ctx->IsError()) {
            return;
          }
        };
        check_basis();
        if (ctx->IsError()) {
          return;
        }
      }
    };
  }

  // Presentation changes must not change identity, actions or disabled explanations. Native Open
  // is stopped at the real unsaved prompt; no OS file dialog is automated or bypassed here.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "adaptive_toolbar_actions_and_save_menu_resize");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedWindowBasis basis(ctx);
      const ScopedPopups popups(ctx);
      for (const int width : { 1024, 1600 }) {
        const auto check_basis = [&]() {
          ApplyWindowBasis(ctx, width, 640);
          const bool text = width == 1600;
          const ToolbarFrame before = ReadToolbarFrame(ctx, text);
          if (ctx->IsError()) {
            return;
          }
          for (const char* ref : { "##TopBar/###toolbar_colors", "##TopBar/###toolbar_summary" }) {
            const auto check_action = [&]() {
              const bool colors = std::strstr(ref, "colors") != nullptr;
              ctx->ItemClick(ref);
              IM_CHECK(colors ? gui::g_state.color_window_open : gui::g_state.config_summary_window_open);
              if (ctx->IsError()) {
                return;
              }
              ctx->ItemClick(ref);
              IM_CHECK(colors ? !gui::g_state.color_window_open : !gui::g_state.config_summary_window_open);
              if (ctx->IsError()) {
                return;
              }
            };
            check_action();
            if (ctx->IsError()) {
              return;
            }
          }
          if (ctx->IsError()) {
            return;
          }
          ctx->ItemClick(kSettingsBtn);
          IM_CHECK(gui::g_state.defaults_panel_open);
          if (ctx->IsError()) {
            return;
          }
          gui::g_state.defaults_panel_open = false;
          ctx->PopupCloseAll();
          ctx->Yield(3);
          const auto intent = gui::g_state.run_intent;
          const bool dirty = gui::g_state.dirty;
          ctx->ItemClick(kWorkspaceToRenderBtn);
          IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kRender);
          if (ctx->IsError()) {
            return;
          }
          ctx->ItemClick(kWorkspaceToAnalyzeBtn);
          ctx->ItemClick(kWorkspaceToAnalyzeBtn);
          IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
          IM_CHECK_EQ(gui::g_state.run_intent, intent);
          IM_CHECK_EQ(gui::g_state.dirty, dirty);
          if (ctx->IsError()) {
            return;
          }
          CaptureToolbarEvidence(ctx, text ? "toolbar_text_analyze.png" : "toolbar_compact_analyze.png");
          if (ctx->IsError()) {
            return;
          }
          ctx->ItemClick(kWorkspaceToRenderBtn);
          CheckToolbarUnmoved(ctx, before, text);
          if (ctx->IsError()) {
            return;
          }
          gui::g_state.run_intent = gui::RunIntent::kRunning;
          ctx->Yield(2);
          for (const char* ref : { "##TopBar/###toolbar_new", "##TopBar/###toolbar_open", "##TopBar/###toolbar_save",
                                   "##TopBar/###toolbar_colors", "##TopBar/###toolbar_summary", kSettingsBtn }) {
            const auto check_action = [&]() {
              const bool disabled = std::strstr(ref, "_new") != nullptr || std::strstr(ref, "_open") != nullptr;
              IM_CHECK_EQ(IsDisabled(ctx->ItemInfo(ref)), disabled);
              if (ctx->IsError()) {
                return;
              }
              ctx->MouseMove(ref);
              ctx->Yield(2);
              bool tooltip = false;
              for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) {
                tooltip |= w->Active && std::strstr(w->Name, "##Tooltip") != nullptr;
              }
              IM_CHECK(tooltip);
              if (ctx->IsError()) {
                return;
              }
            };
            check_action();
            if (ctx->IsError()) {
              return;
            }
          }
          if (ctx->IsError()) {
            return;
          }
          CaptureToolbarEvidence(ctx,
                                 text ? "toolbar_text_disabled_tooltip.png" : "toolbar_compact_disabled_tooltip.png");
          if (ctx->IsError()) {
            return;
          }
          ctx->ItemClick("##TopBar/###toolbar_save");
          ctx->SetRef("//$FOCUSED");
          IM_CHECK(!IsDisabled(ctx->ItemInfo("**/Config JSON...")));
          if (ctx->IsError()) {
            return;
          }
          const ImGuiID popup = ImGui::GetCurrentContext()->OpenPopupStack.back().PopupId;
          ApplyWindowBasis(ctx, width == 1024 ? 1600 : 1024, 640);
          IM_CHECK(!ImGui::GetCurrentContext()->OpenPopupStack.empty());
          IM_CHECK_EQ(ImGui::GetCurrentContext()->OpenPopupStack.back().PopupId, popup);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK(ctx->ItemExists("**/Config JSON..."));
          if (ctx->IsError()) {
            return;
          }
          ctx->SetRef("");
          ctx->PopupCloseAll();
          gui::g_state.run_intent = gui::RunIntent::kNone;
          ApplyWindowBasis(ctx, width, 640);
          gui::g_state.dirty = true;
          ctx->ItemClick("##TopBar/###toolbar_open");
          IM_CHECK_EQ(gui::g_pending_action, gui::PendingAction::kOpen);
          if (ctx->IsError()) {
            return;
          }
          ctx->ItemClick("Unsaved Changes/Cancel");
          gui::g_state.dirty = false;
          gui::g_state.sun.altitude = 12.0f;
          ctx->ItemClick("##TopBar/###toolbar_new");
          IM_CHECK_NE(gui::g_state.sun.altitude, 12.0f);
          if (ctx->IsError()) {
            return;
          }
        };
        check_basis();
        if (ctx->IsError()) {
          return;
        }
      }
    };
  }

  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "adaptive_toolbar_live_font_rebuilds");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      const ScopedWindowBasis basis(ctx);
      struct ScaleRestore {
        ImGuiTestContext* ctx;
        ~ScaleRestore() {
          gui::g_ui_scale_multiplier = 1.0f;
          gui::g_ui_scale_dirty = true;
          for (int i = 0; i < 60 && (gui::g_ui_scale_dirty || std::fabs(gui::CurrentUiScale() - 1.0f) > 0.01f); ++i) {
            ctx->Yield(1);
          }
        }
      } restore{ ctx };
      for (float scale : { 1.0f, 1.5f, 1.0f, 0.75f, 1.25f, 2.0f }) {
        const auto check_basis = [&]() {
          gui::g_ui_scale_multiplier = scale;
          gui::g_ui_scale_dirty = true;
          for (int i = 0; i < 60 && (gui::g_ui_scale_dirty || std::fabs(gui::CurrentUiScale() - scale) > 0.01f); ++i) {
            ctx->Yield(1);
          }
          IM_CHECK_FLOAT_NEAR(gui::CurrentUiScale(), scale, 0.01f);
          if (ctx->IsError()) {
            return;
          }
          ApplyWindowBasis(ctx, static_cast<int>(1024 * scale), static_cast<int>(640 * scale));
          ctx->LogInfo("[scale floor] request=%dx%d actual=%.0fx%.0f scale=%.2f", static_cast<int>(1024 * scale),
                       static_cast<int>(640 * scale), ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y,
                       scale);
          ReadToolbarFrame(ctx, false);
          if (ctx->IsError()) {
            return;
          }
          gui::ColorClassConfig cls;
          cls.visible = false;
          gui::ColorClassRefConfig ref;
          ref.layer_idx = 0;
          ref.crystal_pool_id = gui::g_state.layers[0].entries[0].crystal_id;
          ref.match_all = true;
          cls.match.push_back(ref);
          gui::g_state.raypath_color = { cls };
          ctx->Yield(1);
          ReadToolbarFrame(ctx, false);
          if (ctx->IsError()) {
            return;
          }
          IM_CHECK(ToolbarWarningPainted(ctx));
          if (ctx->IsError()) {
            return;
          }
          if (scale == 1.5f) {
            const int boundary = FindToolbarTextBoundary(ctx, scale);
            if (ctx->IsError()) {
              return;
            }
            ApplyWindowBasis(ctx, boundary - 1, 960);
            ReadToolbarFrame(ctx, false);
            if (ctx->IsError()) {
              return;
            }
            CaptureToolbarEvidence(ctx, "toolbar_150_compact_warning.png");
            if (ctx->IsError()) {
              return;
            }
            ApplyWindowBasis(ctx, boundary, 960);
            ReadToolbarFrame(ctx, true);
            if (ctx->IsError()) {
              return;
            }
            CaptureToolbarEvidence(ctx, "toolbar_150_text_warning.png");
            if (ctx->IsError()) {
              return;
            }
          }
          gui::g_state.raypath_color.clear();
        };
        check_basis();
        if (ctx->IsError()) {
          return;
        }
      }
    };
  }

  // P1 / P13. The collapse toggle and the strip that brings the panel back, as one round trip —
  // half of it is not a feature: a panel that collapses and cannot be restored is a panel the user
  // has lost.
  //
  // The strip's button is drawn with an explicit screen position rather than by the layout, so the
  // click below is placed from the same geometry the drawing code uses. That is deliberate: the
  // button is an OverlayButton gated on `!io.WantCaptureMouse`, and the point of clicking it by
  // POSITION is that the gate is evaluated for a real pointer at a real place. Its occluded half —
  // the same gate correctly swallowing a click under a floating window — is the entry card's, in
  // functional/test_entry_management.cpp.
  {
    ImGuiTest* t =
        IM_REGISTER_TEST(engine, "shell_chrome", "collapsing_the_left_panel_hides_it_and_the_strip_brings_it_back");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      IM_CHECK(!gui::g_state.left_panel_collapsed);
      IM_CHECK(ctx->GetWindowByRef("##LeftPanel") != nullptr);

      // The toggle's label carries the chevron that points the way it will move, so the path
      // depends on the current state — expanded here.
      ctx->ItemClick("##TopBar/" ICON_FA_CHEVRON_LEFT "##left_panel_toggle");
      ctx->Yield(3);
      IM_CHECK(gui::g_state.left_panel_collapsed);
      // The window is not merely empty — RenderLeftPanel returns before Begin, so it stops being
      // submitted at all and the preview gains the space.
      ImGuiWindow* left = ctx->GetWindowByRef("##LeftPanel");
      IM_CHECK(left == nullptr || !left->WasActive);

      // The strip spans the space between the top bar and the status bar, with a square button
      // centred vertically in it (RenderCollapsedStrip, src/gui/app_panels.cpp). kCollapseBtnSize is
      // file-local there and is mirrored here rather than exported for one test.
      const ImGuiViewport* vp = ImGui::GetMainViewport();
      constexpr float kCollapseBtnSize = 20.0f;
      const float strip_h = vp->Size.y - gui::kTopBarHeight - gui::kStatusBarHeight;
      const float btn_y = gui::kTopBarHeight + (strip_h - kCollapseBtnSize) * 0.5f;
      ctx->MouseMoveToPos(ImVec2(vp->Pos.x + kCollapseBtnSize * 0.5f, vp->Pos.y + btn_y + kCollapseBtnSize * 0.5f));
      ctx->MouseClick(0);
      ctx->Yield(3);

      IM_CHECK(!gui::g_state.left_panel_collapsed);
      IM_CHECK(ctx->GetWindowByRef("##LeftPanel") != nullptr);
    };
  }

  // P3. The run slot holds three different labels over a run's lifetime, and the button is sized so
  // that all three occupy the same rectangle — otherwise every control to its right slides sideways
  // twice per run, which reads as the toolbar flinching.
  //
  // The three states are reached the way the product reaches them (a run intent plus the in-flight
  // stop latch), not by writing the label: a width that only holds when a test poses the button
  // would hold in no real run.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "the_run_slot_keeps_one_rectangle_across_its_three_labels");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      struct Slot {
        const char* name;
        gui::RunIntent intent;
        bool stop_inflight;
        const char* button;
      };
      const Slot kSlots[] = {
        { "idle", gui::RunIntent::kNone, false, kRunBtn },
        { "simulating", gui::RunIntent::kRunning, false, kStopBtn },
        { "stop draining", gui::RunIntent::kStopping, true, kStoppingBtn },
      };

      ResetTestState();
      ctx->Yield(3);

      float width = -1.0f;
      float right_neighbour_x = -1.0f;
      for (const Slot& s : kSlots) {
        gui::g_state.run_intent = s.intent;
        gui::g_state.dirty = false;
        gui::g_stop_inflight.store(s.stop_inflight);
        ctx->Yield(3);

        const ImGuiTestItemInfo btn = ctx->ItemInfo(s.button, ImGuiTestOpFlags_NoError);
        if (btn.ID == 0) {
          IM_ERRORF("%s: the run slot is not showing %s", s.name, s.button);
          continue;
        }
        // The neighbour is what the user actually notices moving: New, the first control to the
        // right of the execution group (Continue sits between, and is measured with the slot).
        const ImGuiTestItemInfo neighbour = ctx->ItemInfo("##TopBar/###toolbar_new", ImGuiTestOpFlags_NoError);
        if (width < 0.0f) {
          width = btn.RectFull.GetWidth();
          right_neighbour_x = neighbour.RectFull.Min.x;
          continue;
        }
        if (btn.RectFull.GetWidth() != width) {
          IM_ERRORF("%s: the slot is %.1f px wide, the first state measured %.1f", s.name,
                    static_cast<double>(btn.RectFull.GetWidth()), static_cast<double>(width));
        }
        if (neighbour.RectFull.Min.x != right_neighbour_x) {
          IM_ERRORF("%s: the control to the slot's right moved to x=%.1f from %.1f", s.name,
                    static_cast<double>(neighbour.RectFull.Min.x), static_cast<double>(right_neighbour_x));
        }

        if (ctx->IsError()) {
          break;
        }
      }
      IM_CHECK_GT(width, 0.0f);  // a run of three misses would leave this unset

      gui::g_state.run_intent = gui::RunIntent::kNone;
      gui::g_stop_inflight.store(false);
      ctx->Yield(2);
    };
  }

  // P56. The six background panels carry NoBringToFrontOnFocus so a stray click cannot raise one
  // over a modal; the log panel deliberately does NOT, because it is a floating window the user is
  // meant to be able to bring forward and read. That asymmetry is the proposition — and it is
  // invisible in any state, since both windows are "open" either way.
  //
  // The panel is gated twice in this harness (a CLI flag and the presence of a sink), and neither
  // gate is reset by ResetTestState, so both are restored by a guard rather than at the end of the
  // body — an assertion failure part-way through would otherwise leak the log panel into every case
  // that runs after this one.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "the_log_panel_can_come_forward_over_the_side_panels");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();

      struct LogPanelGateGuard {
        bool prev_enable;
        std::shared_ptr<gui::ImGuiLogSink> prev_sink;
        LogPanelGateGuard() : prev_enable(g_enable_log_panel), prev_sink(gui::g_imgui_log_sink) {
          g_enable_log_panel = true;
          if (!gui::g_imgui_log_sink) {
            gui::g_imgui_log_sink = std::make_shared<gui::ImGuiLogSink>();
          }
        }
        ~LogPanelGateGuard() {
          gui::g_imgui_log_sink = prev_sink;
          g_enable_log_panel = prev_enable;
          gui::g_state.log_panel_open = false;
        }
      } gate_guard;

      gui::g_state.log_panel_open = true;
      ctx->Yield(4);

      // Try to raise a background panel. Without its flag this would splice ##LeftPanel to the back
      // of the list, i.e. above the log panel.
      ctx->WindowFocus("##LeftPanel");
      ctx->Yield(2);

      const int log_idx = WindowStackIndex("##LogPanel");
      const int left_idx = WindowStackIndex("##LeftPanel");
      IM_CHECK_GE(log_idx, 0);
      IM_CHECK_GE(left_idx, 0);
      IM_CHECK_GT(log_idx, left_idx);
    };
  }
  // P3b. The top bar's buttons are measured, not left to their labels. Every button in the bar has
  // one frame height (Revert used to be a SmallButton, a frame-padding shorter than its neighbours),
  // and each group shares one width: Continue takes the run slot's width, so the execution group is
  // two equal buttons whatever the slot currently says, and New / Open / Save are three equal ones.
  //
  // Measured on the rendered items rather than recomputed from CalcTextSize, because the claim is
  // about what is drawn: a width computed and then not passed to the button is the defect this
  // would otherwise miss.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "top_bar_buttons_share_one_height_and_one_width_per_group");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(3);

      constexpr int kCount = kTopBarButtonCount;
      ImGuiTestItemInfo infos[kCount];
      for (int i = 0; i < kCount; ++i) {
        infos[i] = ctx->ItemInfo(kTopBarButtons[i], ImGuiTestOpFlags_NoError);
      }

      const float height = infos[1].RectFull.GetHeight();
      IM_CHECK_GT(height, 0.0f);
      for (int i = 0; i < kCount; ++i) {
        if (infos[i].ID == 0) {
          IM_ERRORF("the top bar has no %s", kTopBarButtons[i]);
        } else if (infos[i].RectFull.GetHeight() != height) {
          IM_ERRORF("%s is %.1f px tall, the run slot is %.1f", kTopBarButtons[i],
                    static_cast<double>(infos[i].RectFull.GetHeight()), static_cast<double>(height));
        }
      }

      // Indices into kTopBarButtons: the execution group is {1, 2}, the file group {3, 4, 5}.
      IM_CHECK_EQ(infos[2].RectFull.GetWidth(), infos[1].RectFull.GetWidth());
      IM_CHECK_EQ(infos[4].RectFull.GetWidth(), infos[3].RectFull.GetWidth());
      IM_CHECK_EQ(infos[5].RectFull.GetWidth(), infos[3].RectFull.GetWidth());
    };
  }

  // P3d. The ⚠ + Revert pair appears when the document is modified and disappears when it is not,
  // and no button on the bar moves either way — the pair is hidden by alpha, never by omission, so
  // its rectangle is held in both states. A pair drawn only when modified would slide the right
  // toggle (or, beside Continue where it used to sit, every group to its right) each time an edit
  // lands or a run completes, which is the toolbar flinching under the user's cursor.
  //
  // Both states are reached the way the product reaches them: a completed result plus the dirty
  // flag, which the frame-top reconcile turns into kModified, and the same result clean (kDone).
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "toggling_modified_moves_no_top_bar_button");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_state.run_intent = gui::RunIntent::kLoaded;
      gui::g_state.dirty = false;
      ctx->Yield(3);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.sim_state), static_cast<int>(gui::GuiState::SimState::kDone));

      ImGuiTestItemInfo clean[kTopBarButtonCount];
      for (int i = 0; i < kTopBarButtonCount; ++i) {
        clean[i] = ctx->ItemInfo(kTopBarButtons[i], ImGuiTestOpFlags_NoError);
      }

      gui::g_state.dirty = true;
      ctx->Yield(3);
      const bool reached_modified = gui::g_state.sim_state == gui::GuiState::SimState::kModified;
      ImGuiTestItemInfo modified[kTopBarButtonCount];
      for (int i = 0; i < kTopBarButtonCount; ++i) {
        modified[i] = ctx->ItemInfo(kTopBarButtons[i], ImGuiTestOpFlags_NoError);
      }

      gui::g_state.dirty = false;
      gui::g_state.run_intent = gui::RunIntent::kNone;
      ctx->Yield(2);

      IM_CHECK(reached_modified);
      for (int i = 0; i < kTopBarButtonCount; ++i) {
        if (clean[i].ID == 0 || modified[i].ID == 0) {
          IM_ERRORF("%s is missing from the top bar (clean: %s, modified: %s)", kTopBarButtons[i],
                    clean[i].ID == 0 ? "absent" : "present", modified[i].ID == 0 ? "absent" : "present");
        } else if (clean[i].RectFull.Min.x != modified[i].RectFull.Min.x ||
                   clean[i].RectFull.Max.x != modified[i].RectFull.Max.x) {
          IM_ERRORF("%s spans x=[%.1f, %.1f] unmodified but [%.1f, %.1f] modified", kTopBarButtons[i],
                    static_cast<double>(clean[i].RectFull.Min.x), static_cast<double>(clean[i].RectFull.Max.x),
                    static_cast<double>(modified[i].RectFull.Min.x), static_cast<double>(modified[i].RectFull.Max.x));
        }
      }
    };
  }

  // The real minimum frame and the group-rule anchor retain the existing total and asymmetric
  // side gaps. All transient channel contents share a slot, so the warning changes no neighbour.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "the_top_bar_fits_at_the_minimum_window_width");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::ColorClassConfig cls;
      cls.visible = true;
      gui::g_state.raypath_color.push_back(cls);
      ctx->Yield(4);

      // The pure function, pinned directly: both ends clamp, the middle never dips.
      IM_CHECK_EQ(gui::TopBarGroupGapPt(static_cast<float>(gui::kMinWindowWidth)), gui::kTopBarGroupGapMinPt);
      IM_CHECK_EQ(gui::TopBarGroupGapPt(gui::kTopBarGroupGapAnchorWidthPt), gui::kTopBarGroupGapMaxPt);
      IM_CHECK_EQ(gui::TopBarGroupGapPt(gui::kTopBarGroupGapAnchorWidthPt * 4.0f), gui::kTopBarGroupGapMaxPt);
      float prev_gap = gui::TopBarGroupGapPt(static_cast<float>(gui::kMinWindowWidth));
      int monotonicity_violations = 0;
      for (int w = gui::kMinWindowWidth + 64; w <= static_cast<int>(gui::kTopBarGroupGapAnchorWidthPt); w += 64) {
        const float gap = gui::TopBarGroupGapPt(static_cast<float>(w));
        monotonicity_violations += (gap < prev_gap) ? 1 : 0;
        prev_gap = gap;
      }
      IM_CHECK_EQ(monotonicity_violations, 0);

      // The split pair, pinned directly with the renderer's own algebra (spare = target − base
      // rhythm): the floor's spare 8 splits 6/2 and the anchor's 16 splits 12/4 — integer splits
      // at both pinned bases, which is what keeps the rendered side-gap equalities below exact;
      // a spare of zero or less returns 0/0 (the never-narrower guard); across the whole window
      // range the left side stays strictly larger than the right and monotone in the width.
      const float base_x = ImGui::GetStyle().ItemSpacing.x;
      IM_CHECK_EQ(gui::TopBarGroupGapLeftExtraPx(gui::kTopBarGroupGapMinPt - (base_x * 2.0f + 1.0f)), 6.0f);
      IM_CHECK_EQ(gui::TopBarGroupGapRightExtraPx(gui::kTopBarGroupGapMinPt - (base_x * 2.0f + 1.0f)), 2.0f);
      IM_CHECK_EQ(gui::TopBarGroupGapLeftExtraPx(gui::kTopBarGroupGapMaxPt - (base_x * 2.0f + 1.0f)), 12.0f);
      IM_CHECK_EQ(gui::TopBarGroupGapRightExtraPx(gui::kTopBarGroupGapMaxPt - (base_x * 2.0f + 1.0f)), 4.0f);
      IM_CHECK_EQ(gui::TopBarGroupGapLeftExtraPx(0.0f), 0.0f);
      IM_CHECK_EQ(gui::TopBarGroupGapRightExtraPx(-2.0f), 0.0f);
      float prev_left = -1.0f;
      int split_violations = 0;
      for (int w = gui::kMinWindowWidth; w <= static_cast<int>(gui::kTopBarGroupGapAnchorWidthPt); w += 64) {
        const float spare = gui::TopBarGroupGapPt(static_cast<float>(w)) - (base_x * 2.0f + 1.0f);
        const float left = gui::TopBarGroupGapLeftExtraPx(spare);
        const float right = gui::TopBarGroupGapRightExtraPx(spare);
        split_violations +=
            (left <= right || left < 0.0f || right < 0.0f || (prev_left > 0.0f && left < prev_left)) ? 1 : 0;
        prev_left = left;
      }
      IM_CHECK_EQ(split_violations, 0);

      const float floor_width = static_cast<float>(gui::kMinWindowWidth);
      const ScopedWindowBasis window_basis(ctx);
      g_window_size_test.apply_aspect = false;
      g_window_size_test.width = gui::kMinWindowWidth;
      g_window_size_test.height = gui::kMinWindowHeight;
      g_window_size_test.done.store(false);
      g_window_size_test.requested.store(true);
      for (int i = 0; i < 20 && !g_window_size_test.done.load(); ++i) {
        ctx->Yield(1);
      }
      IM_CHECK(g_window_size_test.done.load());
      ctx->Yield(3);

      const ImGuiTestItemInfo checkbox =
          ctx->ItemInfo("##TopBar/Full Spectrum##CompositePreviewToggle", ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo analyze_cell = ctx->ItemInfo(kWorkspaceToAnalyzeBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo settings = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo revert = ctx->ItemInfo(kRevertBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo right_toggle = ctx->ItemInfo(kRightToggleBtn, ImGuiTestOpFlags_NoError);
      ImGuiWindow* bar = ctx->GetWindowByRef("##TopBar");

      IM_CHECK(bar != nullptr);
      IM_CHECK_NE(checkbox.ID, 0u);  // the widest configuration really was the one measured
      IM_CHECK_NE(analyze_cell.ID, 0u);
      IM_CHECK_NE(settings.ID, 0u);
      IM_CHECK_NE(revert.ID, 0u);
      IM_CHECK_NE(right_toggle.ID, 0u);
      IM_CHECK_GT(settings.RectFull.Min.x, analyze_cell.RectFull.Max.x);
      IM_CHECK_GT(revert.RectFull.Min.x, settings.RectFull.Max.x);

      const ImGuiStyle& style = ImGui::GetStyle();
      // The frame at kMinWindowWidth renders the rule's minimum, exactly (the explicit SameLine
      // spacings reproduce the target through exact float ops — same-source equality per the
      // assertion discipline: renderer and test read the one pure pair).
      const float min_gap = gui::UiPx(gui::TopBarGroupGapPt(floor_width));
      IM_CHECK_EQ(settings.RectFull.Min.x - analyze_cell.RectFull.Max.x, min_gap);
      // The rule's own position — the split's rendered-frame check (toolbar_layout.hpp: the
      // position evidence must come from the frame, not a computed total). The total equality
      // above cannot tell "split as the share says" from "still even" or "sides swapped"; each
      // side's gap to the rule must equal the pure pair's output, and the left must be the
      // larger — the owner ruling this slice answers to. Same algebra, integer splits at this
      // width, exact equality.
      {
        const float spare = min_gap - (style.ItemSpacing.x * 2.0f + 1.0f);
        const float left_gap = style.ItemSpacing.x + gui::TopBarGroupGapLeftExtraPx(spare);
        const float right_gap = style.ItemSpacing.x + gui::TopBarGroupGapRightExtraPx(spare);
        IM_CHECK_GT(left_gap, right_gap);
        const float rule_x = FindTopBarRuleX(bar, analyze_cell.RectFull.Min.x, settings.RectFull.Max.x,
                                             analyze_cell.RectFull.GetHeight());
        IM_CHECK_GT(rule_x, 0.0f);
        IM_CHECK_EQ(rule_x - analyze_cell.RectFull.Max.x, left_gap);
        IM_CHECK_EQ(settings.RectFull.Min.x - (rule_x + 1.0f), right_gap);
        ctx->LogInfo("[floor] rule gaps left=%.1f right=%.1f (total %.1f, spare %.1f)", static_cast<double>(left_gap),
                     static_cast<double>(right_gap), static_cast<double>(min_gap), static_cast<double>(spare));
      }
      // Revert and the right toggle are flush (one item gap) at this window width, so the span from
      // Revert's left edge to the toggle's right edge is what the right end needs at any width.
      IM_CHECK_EQ(right_toggle.RectFull.Min.x - revert.RectFull.Max.x, style.ItemSpacing.x);
      const float warning_glyph_w = ImGui::CalcTextSize(ICON_FA_CIRCLE_EXCLAMATION).x;
      const float right_end_w =
          warning_glyph_w + style.ItemSpacing.x + (right_toggle.RectFull.Max.x - revert.RectFull.Min.x);
      const float required =
          (settings.RectFull.Max.x - bar->Pos.x) + style.ItemSpacing.x + right_end_w + style.WindowPadding.x;
      ctx->LogInfo("required=%.1f min_window=%.1f headroom=%.1f", static_cast<double>(required),
                   static_cast<double>(floor_width), static_cast<double>(floor_width - required));
      IM_CHECK_LE(required, floor_width);

      // The wide end: back at the test basis (== the anchor), the same boundary reads the maximum.
      g_window_size_test.apply_aspect = false;
      g_window_size_test.width = gui::kInitWindowWidth;
      g_window_size_test.height = gui::kInitWindowHeight;
      g_window_size_test.done.store(false);
      g_window_size_test.requested.store(true);
      for (int i = 0; i < 20 && !g_window_size_test.done.load(); ++i) {
        ctx->Yield(1);
      }
      IM_CHECK(g_window_size_test.done.load());
      ctx->Yield(3);

      const ImGuiTestItemInfo analyze_cell_wide = ctx->ItemInfo(kWorkspaceToAnalyzeBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo settings_wide = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(analyze_cell_wide.ID, 0u);
      IM_CHECK_NE(settings_wide.ID, 0u);
      IM_CHECK_EQ(settings_wide.RectFull.Min.x - analyze_cell_wide.RectFull.Max.x,
                  gui::UiPx(gui::TopBarGroupGapPt(static_cast<float>(gui::kInitWindowWidth))));
      IM_CHECK_EQ(gui::UiPx(gui::TopBarGroupGapPt(static_cast<float>(gui::kInitWindowWidth))),
                  gui::UiPx(gui::kTopBarGroupGapMaxPt));
      // The split's second basis (the plan's "one narrow + one wider"): the anchor's spare 16
      // renders as 12 left / 4 right, checked against the rule the same way as the floor.
      {
        const float wide_gap = gui::UiPx(gui::TopBarGroupGapPt(static_cast<float>(gui::kInitWindowWidth)));
        const float spare = wide_gap - (style.ItemSpacing.x * 2.0f + 1.0f);
        const float left_gap = style.ItemSpacing.x + gui::TopBarGroupGapLeftExtraPx(spare);
        const float right_gap = style.ItemSpacing.x + gui::TopBarGroupGapRightExtraPx(spare);
        IM_CHECK_GT(left_gap, right_gap);
        const float rule_x = FindTopBarRuleX(bar, analyze_cell_wide.RectFull.Min.x, settings_wide.RectFull.Max.x,
                                             analyze_cell_wide.RectFull.GetHeight());
        IM_CHECK_GT(rule_x, 0.0f);
        IM_CHECK_EQ(rule_x - analyze_cell_wide.RectFull.Max.x, left_gap);
        IM_CHECK_EQ(settings_wide.RectFull.Min.x - (rule_x + 1.0f), right_gap);
        ctx->LogInfo("[anchor] rule gaps left=%.1f right=%.1f (total %.1f, spare %.1f)", static_cast<double>(left_gap),
                     static_cast<double>(right_gap), static_cast<double>(wide_gap), static_cast<double>(spare));
      }

      // Hidden matched class: the real empty-composite warning path, now inside a reserved slot.
      gui::ColorClassConfig hidden_class;
      hidden_class.visible = false;
      gui::ColorClassRefConfig hidden_ref;
      hidden_ref.layer_idx = 0;
      hidden_ref.crystal_pool_id = gui::g_state.layers[0].entries[0].crystal_id;
      hidden_ref.match_all = true;
      hidden_class.match.push_back(hidden_ref);
      gui::g_state.raypath_color.push_back(hidden_class);
      g_window_size_test.width = gui::kMinWindowWidth;
      g_window_size_test.height = gui::kMinWindowHeight;
      g_window_size_test.done.store(false);
      g_window_size_test.requested.store(true);
      for (int i = 0; i < 20 && !g_window_size_test.done.load(); ++i) {
        ctx->Yield(1);
      }
      IM_CHECK(g_window_size_test.done.load());
      ctx->Yield(3);

      const ImGuiTestItemInfo pip_checkbox =
          ctx->ItemInfo("##TopBar/Full Spectrum##CompositePreviewToggle", ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo pip_analyze = ctx->ItemInfo(kWorkspaceToAnalyzeBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo pip_settings = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(pip_checkbox.ID, 0u);
      IM_CHECK_NE(pip_analyze.ID, 0u);
      IM_CHECK_NE(pip_settings.ID, 0u);
      IM_CHECK(IsDisabled(pip_checkbox));
      const float pip_glyph_w = ImGui::CalcTextSize(ICON_FA_TRIANGLE_EXCLAMATION).x;
      IM_CHECK_EQ(pip_analyze.RectFull.Min.x, analyze_cell.RectFull.Min.x);
      IM_CHECK(ToolbarWarningPainted(ctx));
      ctx->LogInfo("[pip] glyph=%.1f, analyze cell displaced by %.1f", static_cast<double>(pip_glyph_w),
                   static_cast<double>(pip_analyze.RectFull.Min.x - analyze_cell.RectFull.Min.x));
      {
        const float spare_pip = min_gap - (style.ItemSpacing.x * 2.0f + 1.0f);
        const float left_gap_pip = style.ItemSpacing.x + gui::TopBarGroupGapLeftExtraPx(spare_pip);
        const float right_gap_pip = style.ItemSpacing.x + gui::TopBarGroupGapRightExtraPx(spare_pip);
        IM_CHECK_GT(left_gap_pip, right_gap_pip);
        const float rule_x_pip = FindTopBarRuleX(bar, pip_analyze.RectFull.Min.x, pip_settings.RectFull.Max.x,
                                                 pip_analyze.RectFull.GetHeight());
        IM_CHECK_GT(rule_x_pip, 0.0f);
        IM_CHECK_EQ(rule_x_pip - pip_analyze.RectFull.Max.x, left_gap_pip);
        IM_CHECK_EQ(pip_settings.RectFull.Min.x - (rule_x_pip + 1.0f), right_gap_pip);
        ctx->LogInfo("[pip] rule gaps left=%.1f right=%.1f", static_cast<double>(left_gap_pip),
                     static_cast<double>(right_gap_pip));
      }
      const float required_pip =
          (pip_settings.RectFull.Max.x - bar->Pos.x) + style.ItemSpacing.x + right_end_w + style.WindowPadding.x;
      ctx->LogInfo("required(warning pip)=%.1f min_window=%.1f headroom=%.1f", static_cast<double>(required_pip),
                   static_cast<double>(floor_width), static_cast<double>(floor_width - required_pip));
      IM_CHECK_LE(required_pip, floor_width);
    };
  }

  // ---- The Analyze workspace (the switch's other half, analyze_workspace.cpp) ----

  // Switching workspaces swaps the frame's layout and touches nothing else: the Analyze branch
  // replaces the three Render-mode panels with the workspace's windows and switches back; the
  // document neither dirties nor changes its simulation state (the switch is session view state),
  // and the frame with no preview publishes no preview viewport (level-triggered, so the
  // deferred blit skips; and a Whole-sky/Point analysis request reads no canvas — no frame
  // would fall back to anything).
  //
  // The segmented shape is pinned here too, because the no-shift claim rests on it: both cells
  // exist in both modes, one quantized width for both, flush together — so the pair's rectangle
  // is the same rectangle whatever the mode, and the first group to its right holds its position
  // byte for byte across the toggle.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "workspace_switch_swaps_layout_and_stays_clean");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kRender);
      ImGuiWindow* left = ctx->GetWindowByRef("##LeftPanel");
      IM_CHECK(left != nullptr && left->Active);

      const ImGuiTestItemInfo render_cell = ctx->ItemInfo(kWorkspaceToRenderBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo analyze_cell = ctx->ItemInfo(kWorkspaceToAnalyzeBtn, ImGuiTestOpFlags_NoError);
      const ImGuiTestItemInfo settings_before = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(render_cell.ID, 0u);
      IM_CHECK_NE(analyze_cell.ID, 0u);
      IM_CHECK_NE(settings_before.ID, 0u);
      // Flush (SameLine(0, 0): the cells touch) and one width (ToolbarGroupButtonWidth): the
      // pair reads — and is laid out — as one control of constant size.
      IM_CHECK_EQ(render_cell.RectFull.Max.x, analyze_cell.RectFull.Min.x);
      IM_CHECK_EQ(render_cell.RectFull.GetWidth(), analyze_cell.RectFull.GetWidth());

      const bool dirty_before = gui::g_state.dirty;
      const auto sim_state_before = gui::g_state.sim_state;
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);

      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
      IM_CHECK(left != nullptr && !left->Active);  // not submitted this frame
      // The discovery list is submitted only in Analyze mode.
      ImGuiWindow* middle = ctx->GetWindowByRef("##AnalyzeShareList");
      IM_CHECK(middle != nullptr && middle->Active);
      IM_CHECK_EQ(gui::g_preview_vp.active, false);
      IM_CHECK_EQ(gui::g_state.dirty, dirty_before);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.sim_state), static_cast<int>(sim_state_before));

      // The switch is pure view state — nothing on the bar moved: the Settings group, the first
      // thing to the pair's right, holds its rectangle exactly across the toggle.
      const ImGuiTestItemInfo settings_after = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(settings_after.ID, 0u);
      IM_CHECK_EQ(settings_after.RectFull.Min.x, settings_before.RectFull.Min.x);
      IM_CHECK_EQ(settings_after.RectFull.Max.x, settings_before.RectFull.Max.x);

      ctx->ItemClick(kWorkspaceToRenderBtn);
      ctx->Yield(3);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kRender);
      IM_CHECK(left != nullptr && left->Active);
      IM_CHECK(middle != nullptr && !middle->Active);
    };
  }

  // The Analyze left column hosts the scene editors through the Render workspace's own functions:
  // one row per entry (click opens the SAME entry editor modal a card opens) and Sun controls.
  // The shared +Layer primitive remains in Render. A row of the record list
  // and the cards are two hosts for one editing semantics — this case pins that the host swap
  // keeps the editor reachable and the structure primitives live.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "workspace_left_column_hosts_the_scene_editors");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->Yield(2);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers.size()), 1);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers[0].entries.size()), 1);

      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);

      // The default document's one entry, as a row (** = any host window).
      const ImGuiTestItemInfo row =
          ctx->ItemInfo("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select", ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(row.ID, 0u);
      // The Sun controls are the Render right panel's own widgets, now hosted in this column —
      // SliderWithInput names its slider "##<label>_slider". The slider stays interactive at the
      // 300px column (its rect has real interactive width; PrepareSliderLayout's 40px floor is
      // the readability bound, and the measured width is recorded for the risk-9 ledger).
      const ImGuiTestItemInfo altitude = ctx->ItemInfo("**/##Altitude_slider", ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(altitude.ID, 0u);
      ctx->LogInfo("analyze left column: Altitude slider w=%.1f", static_cast<double>(altitude.RectFull.GetWidth()));
      IM_CHECK_GT(altitude.RectFull.GetWidth(), 40.0f);

      // A row click opens the entry editor — the modal the cards open, not a second editor.
      ctx->ItemClick("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select");
      ctx->Yield(4);
      IM_CHECK_EQ(gui::IsEditModalOpen(), true);
      ctx->WindowClose("Edit Entry");
      ctx->Yield(4);
      IM_CHECK_EQ(gui::IsEditModalOpen(), false);

      // Add through Render: the new layer's seed entry appears in Analyze's record list.
      ctx->ItemClick(kWorkspaceToRenderBtn);
      ctx->Yield(2);
      ctx->ItemClick("**/+ Layer");
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers.size()), 2);
      const ImGuiTestItemInfo seeded =
          ctx->ItemInfo("//##AnalyzeLeftPanel/scene_crystals/1:0/crystal/###select", ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(seeded.ID, 0u);
    };
  }

  // The top bar remains operable at a non-default UI scale.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "top_bar_reachable_at_150_percent_scale");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::g_ui_scale_multiplier = 1.5f;
      gui::g_ui_scale_dirty = true;
      ctx->Yield(5);
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(4);

      // The top bar at this scale (the scale legs' toolbar-consistency duty): the bar reads the
      // rule through the design width — the OS width divided out through CurrentUiScale() — and
      // 1600/1.5 is above kMinWindowWidth, so the bar must still fit. The right-anchored pair
      // stays clear of Settings and flush with the right toggle, the toggle stays contained, and
      // the bar's budget reads within the window (the fit leg's accounting, at a non-default
      // scale). Inequalities only here: at a fractional scale the split lands off the integer
      // grid, so the exact rendered-vs-pair equality stays at the two 1x bases. The 200% clamp
      // leg deliberately gets no such block: its 1800px window is BELOW the app's own floor at
      // that scale (900 design pt < kMinWindowWidth), where right-end crowding is the accepted
      // sub-floor geometry, not a defect this suite should pin green.
      {
        const ImGuiTestItemInfo settings_s = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
        const ImGuiTestItemInfo revert_s = ctx->ItemInfo(kRevertBtn, ImGuiTestOpFlags_NoError);
        const ImGuiTestItemInfo right_toggle_s = ctx->ItemInfo(kRightToggleBtn, ImGuiTestOpFlags_NoError);
        ImGuiWindow* bar_s = ctx->GetWindowByRef("##TopBar");
        IM_CHECK_NE(settings_s.ID, 0u);
        IM_CHECK_NE(revert_s.ID, 0u);
        IM_CHECK_NE(right_toggle_s.ID, 0u);
        IM_CHECK(bar_s != nullptr);
        const ImGuiStyle& style_s = ImGui::GetStyle();
        IM_CHECK_GT(revert_s.RectFull.Min.x, settings_s.RectFull.Max.x);
        IM_CHECK_FLOAT_NEAR(right_toggle_s.RectFull.Min.x - revert_s.RectFull.Max.x, style_s.ItemSpacing.x, 0.5f);
        AssertRectContained(ctx, kRightToggleBtn, bar_s);
        const float warn_w = ImGui::CalcTextSize(ICON_FA_CIRCLE_EXCLAMATION).x;
        const float required_s =
            (settings_s.RectFull.Max.x - bar_s->Pos.x) + style_s.ItemSpacing.x +
            (warn_w + style_s.ItemSpacing.x + (right_toggle_s.RectFull.Max.x - revert_s.RectFull.Min.x)) +
            style_s.WindowPadding.x;
        ctx->LogInfo("[150 percent] top bar required=%.1f window=%.0f", static_cast<double>(required_s),
                     static_cast<double>(ImGui::GetIO().DisplaySize.x));
        IM_CHECK_LE(required_s, ImGui::GetIO().DisplaySize.x);
      }

      gui::g_ui_scale_multiplier = gui::kFactoryUiScaleMultiplier;
      gui::g_ui_scale_dirty = true;
      ctx->Yield(5);
    };
  }

  // Pick-link in the Analyze workspace: the list rows complete the share with the cards' own
  // predicate (one PickLinkRowStateFor, two hosts), and the completion reopens the editor on the
  // pick's source — the Render flow's shape, not a second semantics.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "workspace_pick_link_completes_from_list_rows");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);
      // Add a second entry in Render on its own pool slot, the share's target.
      ctx->ItemClick(kWorkspaceToRenderBtn);
      ctx->Yield(2);
      ctx->ItemClick("**/+ Layer");
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers.size()), 2);

      // Open the editor from the list, change a visible field, arm the pick from the modal.
      ctx->ItemClick("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select");
      ctx->Yield(4);
      IM_CHECK_EQ(gui::IsEditModalOpen(), true);
      const int source_crystal_before = gui::g_state.layers[0].entries[0].crystal_id;
      const float orig_h = gui::g_state.crystals[source_crystal_before].height.center;
      ctx->ItemInputValue("**/##Height##modal_cr_input", orig_h + 2.0f);
      ctx->Yield(2);
      ctx->ItemClick("**/Link to...##share");
      ctx->Yield(4);
      IM_CHECK(gui::g_state.pick_link_source.has_value());
      IM_CHECK_EQ(gui::g_state.Locate(*gui::g_state.pick_link_source).layer_idx, 0);
      IM_CHECK_EQ(gui::IsEditModalOpen(), false);

      // Completing on the second layer's row rebinds the ARMED entry to the clicked row's ids
      // ("A adopts B": the armed source adopts the model's crystal/filter) and reopens the
      // editor on the source entry, with the armed edit committed on the way out — onto the
      // crystal the source referenced before the rebind.
      const int model_crystal = gui::g_state.layers[1].entries[0].crystal_id;
      ctx->ItemClick("//##AnalyzeLeftPanel/scene_crystals/1:0/crystal/###select");
      ctx->Yield(4);
      IM_CHECK(!gui::g_state.pick_link_source.has_value());
      IM_CHECK_EQ(gui::g_state.layers[0].entries[0].crystal_id, model_crystal);
      IM_CHECK_EQ(gui::IsEditModalOpen(), true);
      IM_CHECK_EQ(gui::GetEditModalTarget().layer_idx, 0);
      IM_CHECK_EQ(gui::g_state.crystals[source_crystal_before].height, orig_h + 2.0f);
      ctx->WindowClose("Edit Entry");
      ctx->Yield(2);

      // Esc cancels a pick armed in this workspace, as it does beside the cards.
      ctx->ItemClick("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select");
      ctx->Yield(4);
      ctx->ItemClick("**/Link to...##share");
      ctx->Yield(4);
      IM_CHECK(gui::g_state.pick_link_source.has_value());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->Yield(3);
      IM_CHECK(!gui::g_state.pick_link_source.has_value());
    };
  }

  // Document switch inside the Analyze workspace behaves as in Render: the open editor closes
  // with the frontend reset (one ResetFrontendState, both modes), the fresh document's single
  // entry shows up in the list without leaving Analyze. The mode is session intent, not part
  // of the old document being discarded; the editor and its bound entry are document-local.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "workspace_document_switch_closes_the_editor");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);
      ctx->ItemClick(kWorkspaceToRenderBtn);
      ctx->Yield(2);
      ctx->ItemClick("**/+ Layer");
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(3);
      ctx->ItemClick("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select");
      ctx->Yield(4);
      IM_CHECK_EQ(gui::IsEditModalOpen(), true);

      gui::DoNew();
      ctx->Yield(4);
      IM_CHECK_EQ(gui::IsEditModalOpen(), false);
      IM_CHECK_EQ(static_cast<int>(gui::g_state.layers.size()), 1);
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kAnalyze);
      const ImGuiTestItemInfo fresh =
          ctx->ItemInfo("//##AnalyzeLeftPanel/scene_crystals/0:0/crystal/###select", ImGuiTestOpFlags_NoError);
      IM_CHECK_NE(fresh.ID, 0u);
    };
  }

  // The top bar's visual rhythm, archived at its two bases and at the bar's actual widest
  // state: a colour class present joins the Colored / Full Spectrum checkbox (the fit pin's
  // first configuration), and one matched class hidden reaches the empty-composite predicate
  // without a server — the warning pip joins the row, and the narrow basis archives that frame
  // too (the fit pin's second measurement; see its note for the refuted unreachability claim).
  // Automation does not sign
  // the rhythm — the fit and split pins prove the geometry, and these frames are what a person
  // actually looks at (owner hands-on, the aesthetic ruling this suite cannot make). The
  // companion numbers ride in the log: at the narrow basis the rule's own left/right gaps are
  // read off the same frame's DrawList, so each archived PNG carries its boundary's figures in
  // the run's log line. Captures, not comparisons — nothing here fails on pixels; the archived
  // files are the deliverable.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "top_bar_rhythm_archived_at_narrow_and_default_bases");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      gui::ColorClassConfig cls;
      cls.visible = true;
      gui::g_state.raypath_color.push_back(cls);
      ctx->Yield(4);
      ctx->MouseMoveToPos(ImVec2(-100.0f, -100.0f));
      ctx->Yield(2);
      auto capture_top_bar = [&](const char* filename) {
        g_fullframe_capture.Reset();
        g_fullframe_capture.requested.store(true);
        for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
          ctx->Yield(1);
        }
        IM_CHECK(g_fullframe_capture.done.load());
        if (g_fullframe_capture.done.load()) {
          const std::string path = GuiTestTempPath(filename).string();
          auto rgb = lumice::test::StripAlpha(g_fullframe_capture.pixels.data(), g_fullframe_capture.width,
                                              g_fullframe_capture.height);
          IM_CHECK(lumice::test::SavePng(path.c_str(), rgb.data(), g_fullframe_capture.width,
                                         g_fullframe_capture.height, 3));
          ctx->LogInfo("archived: %s (%dx%d)", path.c_str(), g_fullframe_capture.width, g_fullframe_capture.height);
        }
      };

      capture_top_bar("topbar_rhythm_default_1600x980.png");

      const ScopedWindowBasis window_basis(ctx);
      g_window_size_test.apply_aspect = false;
      g_window_size_test.width = gui::kMinWindowWidth;
      g_window_size_test.height = gui::kMinWindowHeight;
      g_window_size_test.done.store(false);
      g_window_size_test.requested.store(true);
      for (int i = 0; i < 20 && !g_window_size_test.done.load(); ++i) {
        ctx->Yield(1);
      }
      IM_CHECK(g_window_size_test.done.load());
      ctx->Yield(3);

      // The companion numbers for the archived narrow frame: the Analyze-cell boundary (the one
      // whose neighbours are always drawn), read off this exact frame — the same figures the fit
      // pin asserts, attached to the capture a person reviews.
      {
        const ImGuiTestItemInfo analyze_cell = ctx->ItemInfo(kWorkspaceToAnalyzeBtn, ImGuiTestOpFlags_NoError);
        const ImGuiTestItemInfo settings_n = ctx->ItemInfo(kSettingsBtn, ImGuiTestOpFlags_NoError);
        ImGuiWindow* bar_n = ctx->GetWindowByRef("##TopBar");
        IM_CHECK_NE(analyze_cell.ID, 0u);
        IM_CHECK_NE(settings_n.ID, 0u);
        IM_CHECK(bar_n != nullptr);
        const float rule_x = FindTopBarRuleX(bar_n, analyze_cell.RectFull.Min.x, settings_n.RectFull.Max.x,
                                             analyze_cell.RectFull.GetHeight());
        IM_CHECK_GT(rule_x, 0.0f);
        ctx->LogInfo("[narrow capture] boundary gaps left=%.1f right=%.1f (rule at x=%.1f)",
                     static_cast<double>(rule_x - analyze_cell.RectFull.Max.x),
                     static_cast<double>(settings_n.RectFull.Min.x - rule_x - 1.0f), static_cast<double>(rule_x));
      }

      capture_top_bar("topbar_rhythm_narrow_1024x640.png");

      // The warning-pip frame: one matched class hidden (visible = false) reaches the
      // empty-composite predicate without a server — the widest state the bar renders at this
      // basis and the fit pin's second measurement, archived for the same person the first two
      // frames are for. The disabled-checkbox check pins the state before the shutter.
      gui::ColorClassConfig pip_class;
      pip_class.visible = false;
      gui::ColorClassRefConfig pip_ref;
      pip_ref.layer_idx = 0;
      pip_ref.crystal_pool_id = gui::g_state.layers[0].entries[0].crystal_id;
      pip_ref.match_all = true;
      pip_class.match.push_back(pip_ref);
      gui::g_state.raypath_color.push_back(pip_class);
      ctx->Yield(4);
      IM_CHECK(IsDisabled(ctx->ItemInfo("##TopBar/Full Spectrum##CompositePreviewToggle", ImGuiTestOpFlags_NoError)));
      capture_top_bar("topbar_rhythm_narrow_warning_pip_1024x640.png");
    };
  }

  // After a real render the Analyze picture publishes its region to the deferred pass
  // (g_panorama_vp), preserves the camera, and accepts an orbit drag.
  {
    ImGuiTest* t = IM_REGISTER_TEST(engine, "shell_chrome", "workspace_panorama_publishes_after_a_render");
    t->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      // The case before this one resized the shared window (the 1280 acceptance check);
      // ResetTestState queued the basis restore, which lands as an async OS resize a few frames
      // from now. Wait it out BEFORE the run: a resize that lands after DoRun's commit writes a
      // view field and dirties the document, and kModified then masks the run's completion.
      for (int i = 0; i < 40 && ImGui::GetIO().DisplaySize.x != static_cast<float>(gui::kInitWindowWidth); ++i) {
        ctx->Yield(1);
      }
      ctx->Yield(3);
      // A server of our own, torn down before the case returns (the sim-smoke cases' rule: the
      // harness's shared server pointer must not outlive the case that made it).
      gui::g_server = LUMICE_CreateServer();
      LUMICE_SetLogLevel(gui::g_server, static_cast<LUMICE_LogLevel>(g_core_log_level));

      // The smallest render this suite does: a tiny halo scene, lowest resolution, a sliver of a
      // budget. The panorama's contract is about the published region, not picture quality.
      {
        constexpr const char* kScene = R"({
          "crystal": [{"id": 1, "type": "prism", "shape": {"height": 1.2},
                       "axis": {"zenith": {"type": "uniform", "mean": 90, "std": 360},
                                "azimuth": {"type": "uniform", "mean": 0, "std": 360}}}],
          "filter": [],
          "scene": {"light_source": {"type": "sun", "altitude": 20.0, "spectrum": "D65"},
                    "ray_num": 100000, "max_hits": 7,
                    "scattering": [{"prob": 0.0, "entries": [{"crystal": 1, "proportion": 10}]}]},
          "render": [{"id": 1, "lens": {"type": "linear", "fov": 60},
                      "resolution": [64, 64], "view": {"elevation": 42}}]
        })";
        std::istringstream in(kScene);
        std::string json_str((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        IM_CHECK(gui::DeserializeFromJson(json_str, gui::g_state));
      }
      gui::g_state.renderer.sim_resolution_index = 0;
      gui::g_state.sim.infinite = false;
      // The registry's slider domain floors the budget at kRayNumMinMillions (0.1M) — a smaller
      // value would be clamped back by the Render right panel's slider every frame and dirty the
      // document over the run, masking kDone with kModified.
      gui::g_state.sim.ray_num_millions = 0.1f;

      gui::DoRun(/*user_initiated=*/true);
      const auto wait_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
      while (gui::g_state.sim_state != gui::GuiState::SimState::kDone &&
             std::chrono::steady_clock::now() < wait_deadline) {
        ctx->Yield(1);
      }
      IM_CHECK_EQ((int)gui::g_state.sim_state, (int)gui::GuiState::SimState::kDone);
      IM_CHECK(gui::g_preview.HasTexture());

      // Entering Analyze now publishes the picture region (the empty case before the run
      // published nothing — ResetTestState's fresh document guarantees that ordering).
      IM_CHECK_EQ(gui::g_state.workspace.mode, gui::GuiState::WorkspaceMode::kRender);
      ctx->ItemClick(kWorkspaceToAnalyzeBtn);
      ctx->Yield(4);
      IM_CHECK_EQ(gui::g_panorama_vp.active, true);
      IM_CHECK_GT(gui::g_panorama_vp.vp_w, 0);
      IM_CHECK_GT(gui::g_panorama_vp.vp_h, 0);
      // The view is the renderer's own: the document's lens and pose displayed as-is — the
      // continuity contract (what Render shows, Analyze shows).
      IM_CHECK_EQ(gui::g_panorama_vp.params.view_proj.lens_type, gui::g_state.renderer.lens_type);
      IM_CHECK_EQ(gui::g_state.renderer.lens_type, gui::kLensTypeLinear);
      IM_CHECK_FLOAT_NEAR(gui::g_panorama_vp.params.view_proj.fov, gui::g_state.renderer.fov, 1e-4f);
      IM_CHECK_FLOAT_NEAR(gui::g_panorama_vp.params.view_proj.elevation, gui::g_state.renderer.elevation, 1e-4f);

      ImGuiWindow* pano = ctx->GetWindowByRef("//##AnalyzePanorama");
      IM_CHECK(pano != nullptr && pano->Active);

      // The camera drag is a view state: a real drag on the picture orbits the view angles and
      // re-projects the next frame's picture, and touches nothing in the document.
      {
        const float az_before = gui::g_state.renderer.azimuth;
        const float el_before = gui::g_state.renderer.elevation;
        const ImVec2 drag_from(pano->Pos.x + pano->Size.x * 0.30f, pano->Pos.y + pano->Size.y * 0.60f);
        ctx->MouseMoveToPos(drag_from);
        ctx->Yield(2);
        ctx->MouseDown(ImGuiMouseButton_Left);
        ctx->Yield(2);
        ctx->MouseMoveToPos(ImVec2(drag_from.x + 120.0f, drag_from.y - 90.0f));
        ctx->Yield(3);
        ctx->MouseUp(ImGuiMouseButton_Left);
        ctx->Yield(3);
        IM_CHECK_NE(gui::g_state.renderer.azimuth, az_before);
        IM_CHECK_NE(gui::g_state.renderer.elevation, el_before);
      }

      LUMICE_StopServer(gui::g_server);
      LUMICE_DestroyServer(gui::g_server);
      gui::g_server = nullptr;
      gui::g_state.run_intent = gui::RunIntent::kNone;
    };
  }
}
