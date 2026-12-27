#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

#include "gui/crystal_renderer.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "gui/viz_palette.hpp"
#include "support/gui/drawn_text.hpp"
#include "support/inspector_fixture.hpp"
#include "test_gui_shared.hpp"

namespace {
namespace views = lumice::gui::views;
namespace fixture = lumice::test;
using Kind = gui::InspectorEdit::Kind;
struct InspectorProbe {
  std::unique_ptr<gui::AnalyzeRuntime> runtime;
  ImVec2 size{ 1520, 840 };
  bool synthetic_profile = false, synthetic_crystal = false, capture_text = false;
  bool deterministic_waits = false, waiting_for_worker = false;
  int status_mode = 0, profile_kind = 0, reach_status = -1, pole_mode = 0;
  bool crossing_ink = false;
  views::InspectorEdits crossing_edits;
  bool clip_profile = false, other_member_fiber = true, radial_sky = false;
  ImRect footer;
  std::string text;
  std::shared_ptr<const lumice::presenter::SphereData> sphere_override;
};
InspectorProbe g_inspector;

void DrawInspectorProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime) {
    return;
  }
  // Completion waits need the runtime clock, not repeated tessellation of unchanged panes.
  if (g_inspector.waiting_for_worker) {
    g_inspector.runtime->Poll();
    return;
  }
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(g_inspector.size, ImGuiCond_Always);
  ImGui::Begin("Inspector test", nullptr, ImGuiWindowFlags_NoSavedSettings);
  auto& runtime = *g_inspector.runtime;
  if (g_inspector.synthetic_crystal) {
    auto data = runtime.Snapshot();
    if (data.selected.profile) {
      auto& p = *data.selected.profile;
      p.context_valid = p.main.valid = true;
      for (auto& interface : p.main.interfaces) {
        interface.factor = 0.25;
        interface.reached = interface.factor_available = 1;
      }
    }
    if (g_inspector.status_mode == 1) {
      data.detail_selection.reset();
    } else if (g_inspector.status_mode == 2) {
      data.selected.expansion.reset();
      data.selected.profile->main.area = 0;
    }
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  data,
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    views::InspectorEdits edits;
    const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
    const float height = available.y - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("crystal", ImVec2(0, height));
    views::DrawInspectorCrystal(frame, runtime.crystal_press, edits);
    ImGui::EndChild();
    g_inspector.footer = ImRect(ImVec2(origin.x, origin.y + height + ImGui::GetStyle().ItemSpacing.y),
                                ImVec2(origin.x + available.x, origin.y + available.y));
    views::DrawInspectorStatus(frame, { g_inspector.footer.Min, g_inspector.footer.Max });
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else if (g_inspector.sphere_override) {
    auto data = runtime.Snapshot();
    data.sphere = g_inspector.sphere_override;
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  data,
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    views::InspectorEdits edits;
    views::DrawInspectorSphere(frame, runtime.sphere_press, edits);
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else if (g_inspector.reach_status >= 0) {
    auto data = runtime.Snapshot();
    auto model = runtime.Model();
    auto curves = model.Curves();
    curves.curves.clear();
    curves.members.resize(2);
    curves.members[0].faces = runtime.Input().faces;
    curves.members[1].faces = { 4, 2 };
    if (g_inspector.other_member_fiber) {
      lumice::presenter::Curve curve;
      curve.member_index = 1;
      curve.kind = LUMICE_ANALYZE_SKY_FIBER;
      curve.layer = lumice::presenter::CurveLayer::kFiber;
      curve.nodes.resize(1);
      curve.fiber_branch.emplace();
      curves.curves.push_back(std::move(curve));
    }
    model.Adopt(curves);
    data.active_member = 0;
    data.point.traces = curves;
    for (auto& member : data.point.traces.members) {
      auto& info = member.fiber_info.emplace();
      info.reach_status = member.faces == runtime.Input().faces ? g_inspector.reach_status : 0;
      info.component_count = member.faces == runtime.Input().faces ? 0 : 1;
      info.target_deviation_rad = 0.2;
      info.optical_deviation_min_rad = 0.6;
      info.optical_deviation_max_rad = 0.8;
    }
    data.fiber_sky = std::array<double, 3>{ 0, 1, 0 };
    auto display = runtime.Display();
    display.profile = gui::InspectorProfile::kFiber;
    const views::InspectorFrame frame{ model, runtime.Input(), data, display, "Finite search", false };
    views::InspectorEdits edits;
    ImGui::LogToBuffer();
    views::DrawInspectorProfile(frame, runtime.profile_press, edits);
    g_inspector.text = ImGui::GetCurrentContext()->LogBuffer.c_str();
    ImGui::LogFinish();
  } else if (g_inspector.synthetic_profile) {
    auto data = runtime.Snapshot();
    auto model = runtime.Model();
    {
      auto curves = model.Curves();
      for (auto& curve : curves.curves) {
        if (g_inspector.profile_kind) {
          curve.kind = g_inspector.profile_kind;
        }
        // Controlled scale fixture: open, increasing-azimuth coordinates.
        curve.coverage.closed = 0;
        for (size_t i = 0; i < curve.nodes.size(); ++i) {
          curve.nodes[i].sky[0] = std::cos(i * 0.001);
          curve.nodes[i].sky[1] = std::sin(i * 0.001);
        }
      }
      model.Adopt(std::move(curves));
      const auto selected = *runtime.Model().Selection().arc;
      model.SelectArcNode(selected.curve, selected.node);
    }
    for (auto& [index, details] : data.profiles) {
      for (size_t i = 0; i < details.nodes.size(); ++i) {
        auto& node = details.nodes[i];
        node.profile.emplace();
        auto& p = *node.profile;
        p.context_valid = true;
        p.log_rho.value = -200 * std::log(10.0);
        p.main.valid = true;
        p.main.area_status = 0;
        p.main.area = 0.1;
        p.main.transmission = i > details.nodes.size() / 3 && i < 2 * details.nodes.size() / 3 ? 0 : 0.01;
        p.geometry.status = 1;
        p.geometry.inverse_normal_jacobian = 0.001;
        p.geometry.lateral_beta = -0.001;
        p.geometry.fold_concentration = 0.001;
        if (g_inspector.pole_mode) {
          p.log_rho.value = 0;
          p.main.transmission = 0.01;
          if (i == details.nodes.size() / 2) {
            p.geometry.status = g_inspector.pole_mode == 1 ? 5 : 2;
          }
        }
        if (g_inspector.clip_profile) {
          p.main.area = i == 2 ? 3e-10 : i == 3 ? 0.5e-10 : i == 8 ? 0.1 : std::numeric_limits<double>::quiet_NaN();
        }
      }
    }
    views::InspectorEdits edits;
    const views::InspectorFrame frame{
      model, runtime.Input(), data, runtime.Display(), runtime.Status(), runtime.Busy()
    };
    ImGui::BeginChild("profile", ImVec2(0, 0), ImGuiChildFlags_Borders);
    views::DrawInspectorProfile(frame, runtime.profile_press, edits);
    ImGui::EndChild();
    for (const auto& edit : edits) {
      runtime.Apply(edit);
    }
  } else {
    if (g_inspector.capture_text) {
      ImGui::LogToBuffer();
    }
    views::DrawPathInspector(
        runtime, g_inspector.radial_sky ?
                     views::InspectorSkyDraw{ [](const views::InspectorFrame& frame, gui::components::CanvasRect rect,
                                                 gui::components::PressCapture& press, views::InspectorEdits& edits) {
                       views::CanvasBackground(rect);
                       const gui::components::InputRoute route{ "pick", rect };
                       const auto event =
                           gui::components::RouteCanvasInput("radial_sky_pick", rect, { { &route, 1 } }, press);
                       const auto hover = gui::components::CanvasHover();
                       LUMICE_AnnotationView view{};
                       view.width = static_cast<int>(views::Width(rect));
                       view.height = static_cast<int>(views::Height(rect));
                       view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
                       view.lens_fov = 360;
                       view.visible = LUMICE_VISIBLE_FULL;
                       gui::components::PickRequest pick;
                       pick.position = hover ? *hover : event.position;
                       pick.hovered = hover.has_value();
                       pick.admitted = event.stationary_release;
                       views::DrawAnalyzeSky(frame, view, rect, 1, 1, pick, edits);
                     } } :
                     views::InspectorSkyDraw{});
    if (g_inspector.capture_text) {
      g_inspector.text = ImGui::GetCurrentContext()->LogBuffer.c_str();
      ImGui::LogFinish();
      if (g_inspector.deterministic_waits) {
        g_inspector.capture_text = false;
      }
    }
  }
  ImGui::End();
}
// A controlled coincidence probe: identical ordinary geometry with reference ink above it.
// Only the drawing input is synthetic; routing, projection and pick resolution are product code.
void DrawGrazingCrossingProbe(ImGuiTestContext*) {
  if (!g_inspector.runtime)
    return;
  auto& runtime = *g_inspector.runtime;
  runtime.Poll();
  ImGui::SetNextWindowPos(ImVec2(24, 80), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(1460, 800), ImGuiCond_Always);
  ImGui::Begin("Inspector crossing", nullptr, ImGuiWindowFlags_NoSavedSettings);
  auto model = runtime.Model();
  model.ChooseSkeleton(lumice::presenter::Skeleton::kLowitz);
  model.Adopt(runtime.Model().Curves());
  const auto selection = runtime.Model().Selection().arc;
  if (selection)
    model.SelectArcNode(selection->curve, selection->node);
  auto data = runtime.Snapshot();
  auto overlay = std::make_shared<lumice::presenter::GrazingOverlay>();
  auto& report = overlay->reports.emplace_back();
  for (const auto& curve : model.Curves().curves) {
    if (curve.tir)
      continue;
    for (int kind : { LUMICE_ANALYZE_ENTRY_GRAZING, LUMICE_ANALYZE_EXIT_GRAZING }) {
      auto piece = std::make_shared<lumice::presenter::BoundaryPiece>();
      piece->arc.kind = kind;
      piece->arc.step = kind == LUMICE_ANALYZE_ENTRY_GRAZING ? 0 : 1;
      for (const auto& node : curve.nodes) {
        LUMICE_AnalyzeBoundaryNode value{};
        value.geometry = node;
        piece->nodes.push_back(value);
      }
      report.pieces.push_back(std::move(piece));
    }
  }
  data.grazing = overlay;
  auto display = runtime.Display();
  display.entry_grazing = display.exit_grazing = g_inspector.crossing_ink;
  const views::InspectorFrame frame{ model, runtime.Input(), data, display, runtime.Status(), false };
  const auto rect = views::Canvas("Controlled coincident optical ink / ordinary selection");
  views::CanvasBackground(rect);
  const gui::components::InputRoute route{ "pick", rect };
  const auto event = gui::components::RouteCanvasInput("crossing_pick", rect, { { &route, 1 } }, runtime.sphere_press);
  const auto hover = gui::components::CanvasHover();
  LUMICE_AnnotationView view{};
  view.width = static_cast<int>(views::Width(rect));
  view.height = static_cast<int>(views::Height(rect));
  view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
  view.lens_fov = 360;
  view.visible = LUMICE_VISIBLE_FULL;
  gui::components::PickRequest pick;
  pick.position = hover ? *hover : event.position;
  pick.hovered = hover.has_value();
  pick.admitted = event.stationary_release;
  views::InspectorEdits edits;
  views::DrawAnalyzeSky(frame, view, rect, 1, 1, pick, edits);
  if (pick.admitted)
    g_inspector.crossing_edits = std::move(edits);
  ImGui::End();
}

using lumice::test::DrawnAscii;
// One submitted frame publishes layout/draw data; input helpers already submit their own events.
void InspectorFrame(ImGuiTestContext* ctx, int legacy_frames = 2) {
  if (g_inspector.deterministic_waits) {
    ctx->SleepNoSkip(1.0f / 60, 1.0f / 60);
  } else {
    ctx->Yield(legacy_frames);
  }
}
// MouseMove/Down/Up already submit their event frames; only legacy cases need extra settling.
void InspectorInputSettled(ImGuiTestContext* ctx) {
  if (!g_inspector.deterministic_waits) {
    ctx->Yield(2);
  }
}
template <typename Ready>
bool InspectorUntil(ImGuiTestContext* ctx, const char* condition, Ready ready) {
  // The whole-case watchdog owns the budget; this is only a per-condition hang safety net.
  const auto start = std::chrono::steady_clock::now();
  const auto timeout = std::chrono::duration<double>(std::max(180.0f, ctx->EngineIO->ConfigWatchdogKillTest));
  ctx->LogInfo("Inspector wait: %s", condition);
  while (!ctx->IsError() && !ready() && std::chrono::steady_clock::now() - start < timeout) {
    if (g_inspector.waiting_for_worker) {
      // Fixed-dt frame pumping is unthrottled; only async completion waits need
      // real pacing. Input, text and framebuffer waits retain their frame clock.
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    InspectorFrame(ctx);
  }
  return !ctx->IsError() && ready();
}
// Observe section cost without imposing another case budget or changing the frame clock.
struct InspectorSections {
  ImGuiTestContext* ctx;
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now(), previous = start;
  const char* section = "startup";
  void Next(const char* next) {
    const auto now = std::chrono::steady_clock::now();
    ctx->LogInfo("Inspector section: %s wall=%.3fs total=%.3fs", section,
                 std::chrono::duration<double>(now - previous).count(),
                 std::chrono::duration<double>(now - start).count());
    previous = now;
    section = next;
  }
  ~InspectorSections() { Next("finished"); }
};
bool WaitInspector(ImGuiTestContext* ctx) {
  bool ready = false;
  {
    struct WorkerWait {
      WorkerWait() { g_inspector.waiting_for_worker = true; }
      ~WorkerWait() { g_inspector.waiting_for_worker = false; }
    } wait;
    ready = InspectorUntil(ctx, "worker completion", [] { return !g_inspector.runtime->Busy(); });
  }
  if (ready) {
    InspectorFrame(ctx);  // Publish the completed snapshot before inspecting its ink.
  }
  return ready;
}
bool CaptureInspector(ImGuiTestContext* ctx, const char* name) {
  g_fullframe_capture.Reset();
  g_fullframe_capture.requested.store(true);
  if (g_inspector.deterministic_waits) {
    if (!InspectorUntil(ctx, "framebuffer capture", [] { return g_fullframe_capture.done.load(); })) {
      return false;
    }
  } else {
    for (int i = 0; i < 10 && !g_fullframe_capture.done.load(); ++i) {
      ctx->Yield();
    }
  }
  if (!g_fullframe_capture.done.load()) {
    return false;
  }
  return lumice::test::SavePng(GuiTestTempPath(name).string().c_str(), g_fullframe_capture.pixels.data(),
                               g_fullframe_capture.width, g_fullframe_capture.height, 4);
}
std::string InspectorText(ImGuiTestContext* ctx) {
  g_inspector.capture_text = true;
  if (g_inspector.deterministic_waits) {
    InspectorUntil(ctx, "submitted text", [] { return !g_inspector.capture_text; });
  } else {
    ctx->Yield(2);
  }
  g_inspector.capture_text = false;
  return g_inspector.text;
}
bool ProfileCursor(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const auto& runtime = *g_inspector.runtime;
  const auto selected = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selected.curve];
  std::vector<lumice::presenter::InspectorPlotSample> samples;
  const auto& data = runtime.Snapshot().profiles.at(selected.curve);
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    samples.push_back(lumice::presenter::InspectorSample(curve, data, i, runtime.Display().collapsed_density));
  }
  const auto layout = lumice::presenter::MakeInspectorPlotLayout(curve, samples);
  const double fraction = layout.DisplayX(curve.nodes[selected.node].arclength) / layout.length;
  const double x = plot.RectFull.Min.x + fraction * plot.RectFull.GetWidth() + 0.5;
  bool top = false, bottom = false;
  for (const auto& v : plot.Window->DrawList->VtxBuffer) {
    if (v.col == ImGui::GetColorU32(ImGuiCol_Text) && std::abs(v.pos.x - x) < gui::UiPx(2)) {
      top |= std::abs(v.pos.y - plot.RectFull.Min.y) < gui::UiPx(2);
      bottom |= std::abs(v.pos.y - plot.RectFull.Max.y) < gui::UiPx(2);
    }
  }
  return top && bottom;
}
void StartInspector(ImGuiTestContext* ctx) {
  ResetTestState();
  g_inspector = {};
  g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
  auto input = fixture::InspectorPrism();
  input.wavelength_indices.resize(1);
  input.law.latitude = { 2, 0, 5 };
  input.law.roll = { 2, 0, 5 };
  g_inspector.runtime->Open(std::move(input));
  ctx->Yield(2);
  ctx->SetRef("Inspector test");
}
// Count actual profile ink, not just the short colored legend strokes.
int ProfileInk(ImGuiTestContext* ctx, ImU32 color) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return 0;
  }
  int count = 0;
  for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && plot.RectFull.Contains(vertex.pos)) {
      ++count;
    }
  }
  return count;
}
bool FactorAt(ImGuiTestContext* ctx, ImU32 color, double fraction) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  double sum = 0;
  int count = 0;
  for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && plot.RectFull.Contains(vertex.pos)) {
      sum += vertex.pos.y;
      ++count;
    }
  }
  // ImDrawList::AddLine applies its documented half-pixel stroke alignment.
  const double expected = plot.RectFull.Min.y + fraction * plot.RectFull.GetHeight() + 0.5;
  ctx->LogInfo("Factor %08x: vertices=%d; y=%g; expected=%g; window=%s", color, count, count ? sum / count : -1,
               expected, plot.Window->Name);
  return count > 8 && std::abs(sum / count - expected) < 0.1;
}
bool GapIsEmpty(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  const auto& runtime = *g_inspector.runtime;
  const auto selected = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selected.curve];
  const auto n = curve.nodes.size();
  if (n < 12) {
    return false;
  }
  const double first = curve.nodes.front().arclength, span = curve.nodes.back().arclength - first;
  const float left = plot.RectFull.Min.x + plot.RectFull.GetWidth() * (curve.nodes[n / 3 + 2].arclength - first) / span;
  const float right =
      plot.RectFull.Min.x + plot.RectFull.GetWidth() * (curve.nodes[2 * n / 3 - 2].arclength - first) / span;
  const auto& draw = *plot.Window->DrawList;
  const auto rgb = IM_COL32(0, 168, 136, 0);
  for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
    float lo = plot.RectFull.Max.x, hi = plot.RectFull.Min.x;
    bool factor = true;
    for (int j = 0; j < 3; ++j) {
      const auto& vertex = draw.VtxBuffer[draw.IdxBuffer[i + j]];
      factor &= (vertex.col & 0x00ffffffu) == rgb;
      lo = std::min(lo, vertex.pos.x);
      hi = std::max(hi, vertex.pos.x);
    }
    if (factor && ((lo < left && hi > right) || (lo > left && hi < right))) {
      return false;
    }
  }
  return true;
}
bool FiberHasProfileSegments(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  if (!plot.Window) {
    return false;
  }
  const auto& draw = *plot.Window->DrawList;
  const auto geometry_rgb = IM_COL32(210, 142, 5, 0);
  for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
    float lo = plot.RectFull.Max.x, hi = plot.RectFull.Min.x;
    bool geometry = true;
    for (int j = 0; j < 3; ++j) {
      const auto& vertex = draw.VtxBuffer[draw.IdxBuffer[i + j]];
      geometry &= (vertex.col & 0x00ffffffu) == geometry_rgb && plot.RectFull.Contains(vertex.pos);
      lo = std::min(lo, vertex.pos.x);
      hi = std::max(hi, vertex.pos.x);
    }
    // A real native interval spans more than a singleton glyph's diameter.
    if (geometry && hi - lo > gui::UiPx(8)) {
      return true;
    }
  }
  return false;
}
std::vector<ImVec2> MeshInk(ImGuiTestContext* ctx) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit");
  std::vector<ImVec2> result;
  if (!canvas.Window) {
    return result;
  }
  const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  for (const auto& vertex : canvas.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && canvas.RectFull.Contains(vertex.pos)) {
      result.emplace_back(vertex.pos.x - canvas.RectFull.Min.x, vertex.pos.y - canvas.RectFull.Min.y);
    }
  }
  return result;
}
// The three-color fixture has one straight segment per role. Its vertex cloud's
// principal axis recovers stroke width independently of the view's energy mapping.
double RayStrokeWidth(ImGuiTestContext* ctx, ImU32 color) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit");
  std::vector<ImVec2> points;
  ImVec2 center{};
  for (const auto& v : canvas.Window->DrawList->VtxBuffer) {
    if (v.col == color && canvas.RectFull.Contains(v.pos)) {
      points.push_back(v.pos);
      center.x += v.pos.x;
      center.y += v.pos.y;
    }
  }
  if (points.empty()) {
    return 0;
  }
  center.x /= points.size();
  center.y /= points.size();
  double xx = 0, yy = 0, xy = 0;
  for (const auto p : points) {
    const double x = p.x - center.x, y = p.y - center.y;
    xx += x * x;
    yy += y * y;
    xy += x * y;
  }
  const double angle = std::atan2(2 * xy, xx - yy) / 2;
  double lo = 1e10, hi = -lo;
  for (const auto p : points) {
    const double distance = -std::sin(angle) * (p.x - center.x) + std::cos(angle) * (p.y - center.y);
    lo = std::min(lo, distance);
    hi = std::max(hi, distance);
  }
  return hi - lo;
}

bool SameInk(const std::vector<ImVec2>& a, const std::vector<ImVec2>& b) {
  if (a.empty() || a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::abs(a[i].x - b[i].x) > 0.01 || std::abs(a[i].y - b[i].y) > 0.01) {
      return false;
    }
  }
  return true;
}
bool DragDivider(ImGuiTestContext* ctx, const char* id, ImVec2 delta, int ratio) {
  const double before = g_inspector.runtime->Display().splits[ratio];
  const auto divider = ctx->ItemInfo(id);
  if (!divider.Window) {
    return false;
  }
  const auto center = divider.RectFull.GetCenter();
  ctx->MouseMoveToPos(center);
  ctx->MouseDown(0);
  InspectorInputSettled(ctx);
  ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
  InspectorInputSettled(ctx);
  ctx->MouseUp(0);
  InspectorFrame(ctx);
  return std::abs(g_inspector.runtime->Display().splits[ratio] - before) > 0.01;
}

// Independent default-frame projection: only used after a real double-click reset.
ImVec2 SpherePosition(ImGuiTestContext* ctx, const double* u, double& depth) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit").RectFull;
  const auto& target = g_inspector.runtime->Snapshot().sphere->default_target;
  const int axis = static_cast<int>(
      std::min_element(target.begin(), target.end(), [](double a, double b) { return std::abs(a) < std::abs(b); }) -
      target.begin());
  std::array<double, 3> right{}, up{};
  right[(axis + 1) % 3] = -target[(axis + 2) % 3];
  right[(axis + 2) % 3] = target[(axis + 1) % 3];
  const double norm = std::hypot(right[0], right[1], right[2]);
  for (auto& v : right) {
    v /= norm;
  }
  for (int j = 0; j < 3; ++j) {
    up[j] = target[(j + 1) % 3] * right[(j + 2) % 3] - target[(j + 2) % 3] * right[(j + 1) % 3];
  }
  double x = 0, y = 0;
  depth = 0;
  for (int j = 0; j < 3; ++j) {
    x += right[j] * u[j];
    y += up[j] * u[j];
    depth += target[j] * u[j];
  }
  const float radius = 0.40f * std::min(sphere.GetWidth(), sphere.GetHeight());
  return ImVec2(sphere.GetCenter().x + radius * x, sphere.GetCenter().y - radius * y);
}
int SphereInk(ImGuiTestContext* ctx, ImU32 color) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit");
  int count = 0;
  for (const auto& vertex : sphere.Window->DrawList->VtxBuffer) {
    if (vertex.col == color && sphere.RectFull.Contains(vertex.pos)) {
      ++count;
    }
  }
  return count;
}
void ToggleProfileOverlay(ImGuiTestContext* ctx) {
  ctx->ItemClick("**/###profile_overlays");
  ctx->SetRef("//$FOCUSED");
  ctx->ItemClick("###tir_markers");
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->SetRef("Inspector test");
  InspectorFrame(ctx);
}
}  // namespace

#include "gui/destructive_style.hpp"

namespace {
bool DestructiveCommand(ImGuiTestContext* ctx, const char* ref, const char* caption) {
  const auto item = ctx->ItemInfo(ref);
  gui::PushDestructiveStyle();
  const auto color = ImGui::GetColorU32(ImGuiCol_Button);
  gui::PopDestructiveStyle();
  const auto uv = ImGui::GetFontTexUvWhitePixel();
  return item.Window && std::string(item.DebugLabel).find(std::string(caption) + "###command") != std::string::npos &&
         std::any_of(item.Window->DrawList->VtxBuffer.begin(), item.Window->DrawList->VtxBuffer.end(),
                     [&](const auto& v) {
                       return item.RectFull.Contains(v.pos) && v.uv.x == uv.x && v.uv.y == uv.y && v.col == color;
                     });
}
void ToggleSphereOverlay(ImGuiTestContext* ctx, const char* key) {
  const auto canvas = ctx->ItemInfo("**/sphere_orbit");
  ctx->ItemClick(ImHashStr("Overlays", 0, canvas.Window->ID));
  ctx->SetRef("//$FOCUSED");
  ctx->ItemClick((std::string("###") + key).c_str());
  ctx->KeyPress(ImGuiKey_Escape);
  ctx->SetRef("Inspector test");
  ctx->Yield(2);
}
bool SphereCursor(ImGuiTestContext* ctx, ImVec2 center) {
  const auto sphere = ctx->ItemInfo("**/sphere_orbit");
  const auto& draw = *sphere.Window->DrawList;
  const auto text = ImGui::GetColorU32(ImGuiCol_Text);
  // The filled cursor covers a disk, unlike a dense polyline whose vertices can
  // coincidentally lie on the marker's radius. Inspect opaque triangle coverage.
  for (int direction = 0; direction < 8; ++direction) {
    const double angle = direction * 3.14159265358979323846 / 4;
    const ImVec2 p(center.x + gui::UiPx(2) * std::cos(angle), center.y + gui::UiPx(2) * std::sin(angle));
    bool covered = false;
    for (int i = 0; i + 2 < draw.IdxBuffer.Size; i += 3) {
      const auto& a = draw.VtxBuffer[draw.IdxBuffer[i]];
      const auto& b = draw.VtxBuffer[draw.IdxBuffer[i + 1]];
      const auto& c = draw.VtxBuffer[draw.IdxBuffer[i + 2]];
      if (a.col != text || b.col != text || c.col != text) {
        continue;
      }
      const auto side = [](ImVec2 a, ImVec2 b, ImVec2 p) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
      };
      const float area = side(a.pos, b.pos, c.pos);
      if (std::abs(area) > 1e-5f && side(a.pos, b.pos, p) * area >= 0 && side(b.pos, c.pos, p) * area >= 0 &&
          side(c.pos, a.pos, p) * area >= 0) {
        covered = true;
        break;
      }
    }
    if (!covered) {
      return false;
    }
  }
  return true;
}

bool VerticalLegend(ImGuiTestContext* ctx) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const char* keys[]{ "rho", "area", "transmission", "geometry", "total", "rgb_tp" };
  float bottom = 0;
  for (const auto* key : keys) {
    const auto path = std::string("**/factors/") + key + "/" + key + "/###command";
    const auto chip = ctx->ItemInfo(path.c_str());
    if (!chip.Window || chip.RectFull.Min.x <= plot.RectFull.Max.x || chip.RectFull.Min.y < bottom ||
        !chip.Window->ClipRect.Contains(chip.RectFull)) {
      return false;
    }
    bottom = chip.RectFull.Max.y;
  }
  return true;
}
bool ScrubSized(ImGuiTestContext* ctx, ImVec2 size, float from, float to) {
  auto& runtime = *g_inspector.runtime;
  const auto previous = runtime.Model().Selection().arc;
  const auto revision = runtime.Revision();
  g_inspector.size = size;
  InspectorFrame(ctx, 3);
  if (!previous || !ctx->ItemExists("**/profile_scrub")) {
    return false;
  }
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  ctx->LogInfo("Inspector %.0fx%.0f: plot %.0fx%.0f; fully visible=%d", size.x, size.y, plot.RectFull.GetWidth(),
               plot.RectFull.GetHeight(), plot.Window && plot.Window->ClipRect.Contains(plot.RectFull));
  // A submitted but clipped/sliver-sized item is not an operable profile.
  if (!VerticalLegend(ctx) || !plot.Window || plot.RectFull.GetHeight() < gui::UiPx(80) ||
      plot.RectFull.GetWidth() < gui::UiPx(160) || !plot.Window->ClipRect.Contains(plot.RectFull)) {
    return false;
  }
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * from, plot.RectFull.GetCenter().y));
  ctx->MouseDown(0);
  InspectorInputSettled(ctx);
  ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * to, plot.RectFull.GetCenter().y));
  InspectorInputSettled(ctx);
  ctx->MouseUp(0);
  if (!WaitInspector(ctx)) {
    return false;
  }
  const auto selected = runtime.Model().Selection().arc;
  const auto details = runtime.Snapshot().detail_selection;
  if (!selected || selected->node == previous->node || runtime.Revision() <= revision || !details ||
      details->curve != selected->curve || details->node != selected->node) {
    return false;
  }
  const auto& node = runtime.Model().Curves().curves[selected->curve].nodes[selected->node];
  const std::array<double, 3> sky{ node.sky[0], node.sky[1], node.sky[2] };
  return runtime.Model().Selection().sky && *runtime.Model().Selection().sky == sky;
}
// Both collapsed scenes exercise the same scrub, spectral and fiber-return contract.
void CollapsedInspectorScene(ImGuiTestContext* ctx, InspectorSections& sections, double height, double altitude,
                             const char* prefix) {
  auto& runtime = *g_inspector.runtime;
  auto input = fixture::InspectorPrism(true);
  input.shape.height = input.ensemble.height.center = height;
  input.faces = { 3, 1, 6 };
  input.law.latitude = { 0, 0, 0 };
  input.ensemble.zenith = { 0, 90, 0 };
  const double angle = altitude * 3.14159265358979323846 / 180;
  input.sun = { std::cos(angle), 0, std::sin(angle) };
  runtime.Open(input);
  IM_CHECK(WaitInspector(ctx));
  int ci = -1, open = -1, closed = -1;
  for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
    const auto& c = runtime.Model().Curves().curves[i];
    if (c.kind != LUMICE_ANALYZE_COLLAPSED_2D) {
      continue;
    }
    double peak = 0;
    open = closed = -1;
    for (int n = 0; n < static_cast<int>(c.nodes.size()); ++n) {
      LUMICE_AnalyzeCollapsedSummary s{};
      LUMICE_AnalyzeGetCurveCollapsedSummary(runtime.Model().Curves().members[c.member_index].source.get(),
                                             c.source_curve, n, &s);
      if (s.integral > peak) {
        peak = s.integral;
        open = n;
      }
      if (!s.corridor_open && (closed < 0 || std::abs(n - static_cast<int>(c.nodes.size() / 2)) <
                                                 std::abs(closed - static_cast<int>(c.nodes.size() / 2)))) {
        closed = n;
      }
    }
    if (open >= 0 && (height == 1 || closed >= 0)) {
      ci = i;
      break;
    }
  }
  IM_CHECK(ci >= 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, ci, open));
  IM_CHECK(WaitInspector(ctx));
  const auto scrub = [&](int node) {
    InspectorFrame(ctx);
    const auto item = ctx->ItemInfo("**/profile_scrub");
    if (!item.Window || !item.Window->ClipRect.Contains(item.RectFull)) {
      return false;
    }
    const auto& c = runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve];
    const double fraction =
        (c.nodes[node].arclength - c.nodes.front().arclength) / (c.nodes.back().arclength - c.nodes.front().arclength);
    const double target = c.nodes[node].arclength;
    const double pixel = (c.nodes.back().arclength - c.nodes.front().arclength) / item.RectFull.GetWidth();
    ctx->MouseMoveToPos(ImVec2(item.RectFull.Min.x + item.RectFull.GetWidth() * fraction, item.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    InspectorInputSettled(ctx);
    ctx->MouseUp(0);
    if (!WaitInspector(ctx)) {
      return false;
    }
    InspectorFrame(ctx);
    const auto selected = *runtime.Model().Selection().arc;
    const auto& updated = runtime.Model().Curves().curves[selected.curve];
    return std::abs(updated.nodes[selected.node].arclength - target) <= pixel && ProfileCursor(ctx);
  };
  sections.Next(height == 1 ? "column scrub, spectral events and Q2" : "thin column scrub and Q2");
  const auto capture = [&](const char* stage) {
    return CaptureInspector(ctx, (std::string(prefix) + stage + ".png").c_str());
  };
  if (height < 1) {
    IM_CHECK(scrub(closed));
    IM_CHECK(runtime.Snapshot().collapsed && !runtime.Snapshot().collapsed->summary.witness_open);
    IM_CHECK_EQ(runtime.Snapshot().collapsed->summary.integral, 0);
    IM_CHECK(!runtime.Snapshot().selected.expansion);
    IM_CHECK_EQ(RayStrokeWidth(ctx, gui::viz::kCrystalEntry), 0);
    IM_CHECK(capture("_closed"));
    const auto closed_arc = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].collapsed_fiber);
    IM_CHECK(runtime.Snapshot().fiber_sky.has_value());
    IM_CHECK(
        std::none_of(runtime.Model().Curves().curves.begin(), runtime.Model().Curves().curves.end(), [](const auto& c) {
          return c.kind == LUMICE_ANALYZE_SKY_FIBER && lumice::presenter::InspectorCurveSelectable(c);
        }));
    IM_CHECK(InspectorText(ctx).find("Fiber (Q^2)") != std::string::npos);
    IM_CHECK(!ctx->ItemInfo("**/factors/geometry/geometry/###command", ImGuiTestOpFlags_NoError).Window);
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(capture("_closed_fallback"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, closed_arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, closed_arc.node);
  }
  IM_CHECK(scrub(open));
  IM_CHECK(runtime.Snapshot().collapsed->summary.witness_open);
  IM_CHECK(runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0);
  IM_CHECK(RayStrokeWidth(ctx, gui::viz::kCrystalEntry) > 0);
  IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
  IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
  {
    const auto plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(plot.RectFull.GetCenter());
    InspectorFrame(ctx);
    const auto* tooltip = ImGui::FindWindowByName("##Tooltip_00");
    IM_CHECK(tooltip && tooltip->Active);
    const auto text = DrawnAscii(*tooltip->DrawList, tooltip->InnerRect);
    IM_CHECK(text.find("<A>=") != std::string::npos && text.find("T_bar_A=") != std::string::npos);
    IM_CHECK(text.find("1/J=") == std::string::npos);
    IM_CHECK(text.find("Whole-fiberaverages") != std::string::npos);
    IM_CHECK(text.find("notafiber-integratedcutoff") == std::string::npos);
  }
  if (height == 1) {
    IM_CHECK(runtime.Snapshot().sphere && !runtime.Snapshot().sphere->spectral_requested);
    ctx->ItemClick("**/bottom_view/sky/###command");
    ToggleProfileOverlay(ctx);
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(!runtime.Snapshot().profiles.at(ci).spectral_events.empty());
    const auto event = runtime.Snapshot().profiles.at(ci).spectral_events.front();
    const auto& curve = runtime.Model().Curves().curves[ci];
    const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
    const float x = plot.Min.x + plot.GetWidth() * (event.node.arclength - curve.nodes.front().arclength) /
                                     (curve.nodes.back().arclength - curve.nodes.front().arclength);
    ctx->MouseMoveToPos(ImVec2(x, plot.Min.y + gui::UiPx(7 + 12 * (event.wavelength_index % 2))));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->ItemClick("**/bottom_view/sphere/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && !runtime.Display().rgb_transmission);
    IM_CHECK(runtime.Snapshot().sphere->spectral_requested);
    IM_CHECK_EQ(runtime.Snapshot().sphere->wavelength_kinks.size(), 2u);
    // The other wavelength has no highlighted dot: its colored ink must be TIR rays.
    IM_CHECK(SphereInk(ctx, views::SpectralColor(1 - event.wavelength_index, 2)) > 8);
    ToggleProfileOverlay(ctx);
  }
  ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
  IM_CHECK(capture("_open"));
  if (height == 1) {
    const auto events = runtime.Snapshot().profiles.at(ci).spectral_events;
    IM_CHECK_EQ(events.size(), 4u);
    const auto& nodes = runtime.Model().Curves().curves[ci].nodes;
    const auto& mark = events.front();
    const auto event_position = [&] {
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      const float x = plot.Min.x + plot.GetWidth() * (mark.node.arclength - nodes.front().arclength) /
                                       (nodes.back().arclength - nodes.front().arclength);
      return ImVec2(x, plot.Min.y + gui::UiPx(7 + 12 * (mark.wavelength_index % 2)));
    };
    IM_CHECK(!runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().hovered_event, -1);
    const auto color = views::SpectralColor(mark.wavelength_index, 2);
    const int hidden_ink = ProfileInk(ctx, color);
    ToggleProfileOverlay(ctx);
    IM_CHECK(WaitInspector(ctx));
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && runtime.Display().rgb_transmission);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    IM_CHECK(ProfileInk(ctx, color) > hidden_ink);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    ctx->MouseMoveToPos(event_position());
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().tir_markers && !runtime.Display().rgb_transmission);
    IM_CHECK_EQ(runtime.Display().hovered_event, 0);
    IM_CHECK(ProfileInk(ctx, color) > hidden_ink);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().active_event >= 0);
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  runtime.Snapshot(),
                                       runtime.Display(), runtime.Status(), false };
    const auto* active = views::HighlightedEvent(frame);
    IM_CHECK(active && active->face_id == mark.face_id);
    IM_CHECK(InspectorText(ctx).find(views::SpectralLabel(*active, 2)) != std::string::npos);
    IM_CHECK(SphereInk(ctx, views::SpectralColor(active->wavelength_index, 2)) > 8);
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(capture("_spectral_event"));
    ToggleProfileOverlay(ctx);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    // Restore the open section before entering Q²; an event can be exactly at a closed corridor.
    IM_CHECK(scrub(open));
  }
  ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
  InspectorFrame(ctx);
  sections.Next(height == 1 ? "column Q2 and SO3 return" : "thin column Q2 and SO3 return");
  const auto arc = *runtime.Model().Selection().arc;
  const auto arc_sky = runtime.Model().Selection().sky;
  const auto inspect = ctx->ItemInfo("**/profile_context/fiber/###command");
  IM_CHECK(inspect.Window && inspect.Window->ClipRect.Contains(inspect.RectFull));
  ctx->MouseMoveToPos(inspect.RectFull.GetCenter());
  ctx->MouseClick(0);
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  const auto fiber_cursor = *runtime.Model().Selection().arc;
  const auto& fiber_curve = runtime.Model().Curves().curves[fiber_cursor.curve];
  IM_CHECK_EQ(fiber_curve.kind, LUMICE_ANALYZE_SKY_FIBER);
  IM_CHECK(fiber_curve.fiber_membership == lumice::presenter::FiberDomainMembership::kInFamily);
  IM_CHECK(!fiber_curve.collapsed_fiber);
  IM_CHECK(runtime.Snapshot().collapsed_origin.has_value());
  IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->curve, arc.curve);
  IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->node, arc.node);
  IM_CHECK(runtime.Snapshot().profiles.count(fiber_cursor.curve) == 1);
  IM_CHECK(InspectorText(ctx).find("Fiber (Q^2)") != std::string::npos);
  IM_CHECK(InspectorText(ctx).find("1/J") != std::string::npos);
  IM_CHECK(ctx->ItemInfo("**/factors/geometry/geometry/###command").Window);
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  IM_CHECK(!ctx->ItemInfo(ImHashStr("###selector", 0, ImHashStr("fiber_domain", 0, plot.Window->ID)),
                          ImGuiTestOpFlags_NoError)
                .Window);
  IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
  IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);  // Native 1/J ink, not just a legend.
  const auto close_sky = [&](const auto& sky) {
    return sky && std::equal(sky->begin(), sky->end(), arc_sky->begin(),
                             [](double a, double b) { return std::abs(a - b) < 1e-8; });
  };
  IM_CHECK(close_sky(runtime.Snapshot().fiber_sky));
  IM_CHECK(capture("_unified_fiber"));
  ctx->ItemClick("**/profile_context/arc/###command");
  IM_CHECK(WaitInspector(ctx));
  InspectorFrame(ctx);
  IM_CHECK_EQ(runtime.Model().Selection().arc->curve, arc.curve);
  IM_CHECK_EQ(runtime.Model().Selection().arc->node, arc.node);
  IM_CHECK(runtime.Model().Selection().sky == arc_sky);
  IM_CHECK(ProfileCursor(ctx));
  if (height == 1) {
    // A completed SO(3) query must not label a different base node's Q^2 section.
    const auto old_so3_sky = runtime.Snapshot().fiber_sky;
    IM_CHECK(old_so3_sky.has_value());
    const auto& target = runtime.Model().Curves().curves[arc.curve].nodes.at(20);
    const std::array<double, 3> target_sky{ target.sky[0], target.sky[1], target.sky[2] };
    IM_CHECK(std::abs(target_sky[0] - (*old_so3_sky)[0]) > 0.1);
    IM_CHECK(scrub(20));
    const auto next_arc = *runtime.Model().Selection().arc;
    IM_CHECK_EQ(next_arc.node, 20);
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].kind, LUMICE_ANALYZE_SKY_FIBER);
    IM_CHECK(runtime.Snapshot().fiber_sky != old_so3_sky);
    IM_CHECK(runtime.Snapshot().collapsed_origin.has_value());
    IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->curve, next_arc.curve);
    IM_CHECK_EQ(runtime.Snapshot().collapsed_origin->node, next_arc.node);
    IM_CHECK(runtime.Model().Selection().sky.has_value());
    const auto& selected_sky = *runtime.Model().Selection().sky;
    const double error = std::hypot(std::hypot(selected_sky[0] - target_sky[0], selected_sky[1] - target_sky[1]),
                                    selected_sky[2] - target_sky[2]);
    IM_CHECK(error < 1e-8);
    char title[128];
    const double altitude =
        std::atan2(target_sky[2], std::hypot(target_sky[0], target_sky[1])) * 180 / 3.14159265358979323846;
    const double azimuth = std::atan2(target_sky[1], target_sky[0]) * 180 / 3.14159265358979323846;
    std::snprintf(title, sizeof(title), "Fiber (Q^2) @ alt %.1f\xC2\xB0, az %.1f\xC2\xB0", altitude, azimuth);
    IM_CHECK(InspectorText(ctx).find(title) != std::string::npos);
    IM_CHECK(capture("_q2_reentered"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, next_arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, next_arc.node);
  }
}
}  // namespace

// Project the actual expanded body contact through the public camera math, independently
// of the view's hover candidates. The test then drives a real canvas mouse event.
ImVec2 CrystalContactPosition(ImGuiTestContext* ctx, int step) {
  const auto canvas = ctx->ItemInfo("**/crystal_orbit").RectFull;
  const auto& runtime = *g_inspector.runtime;
  const auto& data = runtime.Snapshot();
  const auto selected = *runtime.Model().Selection().arc;
  const auto& node = runtime.Model().Curves().curves[selected.curve].nodes[selected.node];
  double radius = 0;
  for (int i = 0; i < data.mesh.vertex_count; ++i) {
    const auto* v = data.mesh.vertices + 3 * i;
    radius = std::max<double>(radius, std::hypot(v[0], std::hypot(v[1], v[2])));
  }
  float model[16]{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      model[4 * j + i] = (runtime.Display().crystal_frame == 0 ? node.pose[3 * i + j] : (i == j ? 1.0 : 0.0)) / radius;
    }
  }
  model[15] = 1;
  const double yaw = runtime.Display().camera_yaw, pitch = runtime.Display().camera_pitch;
  const float c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  const float view[16]{ c, -sp * s, cp * s, 0, s, sp * c, -cp * c, 0, 0, cp, sp, 0, 0, 0, 0, 1 };
  float mvp[16];
  gui::CrystalRenderer::ComputeMvp(model, runtime.Display().camera_zoom, static_cast<int>(canvas.GetWidth()),
                                   static_cast<int>(canvas.GetHeight()), mvp, view);
  const auto* p = data.selected.expansion->ray.contacts[step];
  double clip[4]{};
  for (int row = 0; row < 4; ++row) {
    clip[row] = mvp[12 + row];
    for (int col = 0; col < 3; ++col) {
      clip[row] += mvp[col * 4 + row] * p[col];
    }
  }
  return ImVec2(canvas.Min.x + (1 + clip[0] / clip[3]) * canvas.GetWidth() / 2,
                canvas.Min.y + (1 - clip[1] / clip[3]) * canvas.GetHeight() / 2);
}

bool StepProfileInk(ImGuiTestContext* ctx, int step, ImU32 color) {
  const auto plot = ctx->ItemInfo("**/profile_scrub");
  const auto& runtime = *g_inspector.runtime;
  const auto selection = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selection.curve];
  const auto& data = runtime.Snapshot().profiles.at(selection.curve);
  std::vector<lumice::presenter::InspectorPlotSample> samples;
  std::vector<double> lengths;
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    samples.push_back(lumice::presenter::InspectorSample(curve, data, i, false));
    lengths.push_back(curve.nodes[i].arclength);
  }
  const auto layout = lumice::presenter::MakeInspectorPlotLayout(curve, samples);
  const auto axis = lumice::presenter::InspectorLeftAxis(samples, lengths, runtime.Display().factors, false);
  for (int i = 0; i < static_cast<int>(data.nodes.size()); ++i) {
    if (!data.nodes[i].profile || step >= static_cast<int>(data.nodes[i].profile->main.interfaces.size())) {
      continue;
    }
    const auto& factor = data.nodes[i].profile->main.interfaces[step];
    const double x =
        plot.RectFull.Min.x + layout.DisplayX(curve.nodes[i].arclength) / layout.length * plot.RectFull.GetWidth();
    const double y = plot.RectFull.Max.y - axis.Normalize(std::log10(factor.factor)) * plot.RectFull.GetHeight();
    if (!factor.reached || !factor.factor_available || factor.factor <= 0 || x < plot.RectFull.Min.x + 40 ||
        x > plot.RectFull.Max.x - 40 || (y < plot.RectFull.Min.y + 45 && x < plot.RectFull.Min.x + 430) ||
        y > plot.RectFull.Max.y - 2) {
      continue;
    }
    for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
      if (vertex.col == color && std::abs(vertex.pos.x - x) < gui::UiPx(3) &&
          std::abs(vertex.pos.y - y) < gui::UiPx(3)) {
        return true;
      }
    }
  }
  return false;
}

void RegisterInspectorTests(ImGuiTestEngine* engine) {
  {
    auto* test =
        IM_REGISTER_TEST(engine, "sun_grazing", "coincident_readonly_ink_preserves_arc_and_point_pick_commands");
    test->GuiFunc = DrawGrazingCrossingProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      ResetTestState();
      g_inspector = {};
      g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
      g_inspector.runtime->SetInspectorOpen(false);
      auto input = fixture::InspectorPrism();
      input.wavelength_indices.resize(1);
      g_inspector.runtime->Open(input);
      ctx->Yield(2);
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      IM_CHECK(WaitInspector(ctx));
      auto& runtime = *g_inspector.runtime;
      const auto selection = *runtime.Model().Selection().arc;
      const auto& curve = runtime.Model().Curves().curves[selection.curve];
      ctx->SetRef("Inspector crossing");
      const auto canvas = ctx->ItemInfo("crossing_pick").RectFull;
      LUMICE_AnnotationView view{};
      view.width = static_cast<int>(canvas.GetWidth());
      view.height = static_cast<int>(canvas.GetHeight());
      view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
      view.lens_fov = 360;
      view.visible = LUMICE_VISIBLE_FULL;
      std::optional<ImVec2> target;
      for (const auto& node : curve.nodes) {
        const float direction[]{ -static_cast<float>(node.sky[0]), -static_cast<float>(node.sky[1]),
                                 -static_cast<float>(node.sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        const ImVec2 point{ canvas.Min.x + x, canvas.Min.y + y };
        if (valid && canvas.Contains(point) && point.y > canvas.Min.y + 120 && point.y < canvas.Max.y - 20) {
          target = point;
          break;
        }
      }
      IM_CHECK(target);
      ctx->MouseMoveToPos(*target);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      const auto ordinary = g_inspector.crossing_edits.front();
      IM_CHECK(ordinary.kind == Kind::kArcNode);
      g_inspector.crossing_ink = true;
      ctx->Yield(3);
      ctx->MouseMoveToPos(*target);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      IM_CHECK(g_inspector.crossing_edits.front().kind == ordinary.kind);
      IM_CHECK_EQ(g_inspector.crossing_edits.front().index, ordinary.index);
      IM_CHECK_EQ(g_inspector.crossing_edits.front().node, ordinary.node);
      IM_CHECK(CaptureInspector(ctx, "grazing_coincident_arc_pick.png"));
      const ImVec2 blank{ canvas.Min.x + canvas.GetWidth() * .3f, canvas.Min.y + canvas.GetHeight() * .25f };
      g_inspector.crossing_ink = false;
      ctx->MouseMoveToPos(blank);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      const auto point = g_inspector.crossing_edits.front();
      IM_CHECK(point.kind == Kind::kSkyPoint);
      g_inspector.crossing_ink = true;
      ctx->Yield(3);
      ctx->MouseClick(0);
      IM_CHECK_EQ(g_inspector.crossing_edits.size(), 1u);
      IM_CHECK(g_inspector.crossing_edits.front().kind == Kind::kSkyPoint);
      IM_CHECK(g_inspector.crossing_edits.front().vector == point.vector);
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, selection.curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, selection.node);
    };
  }

  {
    auto* tir = IM_REGISTER_TEST(engine, "path_inspector", "tir_piece_step_pin_contact_and_native_scrub");
    tir->GuiFunc = DrawInspectorProbe;
    tir->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      g_inspector.deterministic_waits = true;
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 5, 1, 7 };
      input.law.roll = { 1, 0, 360 };
      input.ensemble.roll = { 1, 0, 360 };
      auto& runtime = *g_inspector.runtime;
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      int piece = -1;
      for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
        const auto& c = runtime.Model().Curves().curves[i];
        if (c.tir && c.tir->arc.face == 5) {
          piece = i;
          break;
        }
      }
      IM_CHECK(piece >= 0);
      // The native branch selector, not an alternate TIR-only inspector.
      const auto profile_item = ctx->ItemInfo("**/profile_scrub");
      const auto selector = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, profile_item.Window->ID));
      ctx->ItemClick(selector);
      ctx->Yield(2);
      const auto* popup = ImGui::FindWindowByName("##Combo_00");
      IM_CHECK(popup && popup->Active);
      const auto choice = ImHashStr("###choice", 0, ImHashStr(std::to_string(piece).c_str(), 0, popup->IDStack.back()));
      ctx->ItemClick(choice);
      ctx->SetRef("Inspector test");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, piece);
      IM_CHECK(views::StepFactorsSupported(views::InspectorFrame{ runtime.Model(), runtime.Input(), runtime.Snapshot(),
                                                                  runtime.Display(), runtime.Status() }));
      const auto& curve = runtime.Model().Curves().curves[piece];
      // Some exact critical poses refuse ray recovery. Find an actual returned ray,
      // without perturbing a pose or borrowing a neighboring ray for the cursor.
      int recovered = -1;
      for (int n = 0; n < static_cast<int>(curve.nodes.size()); ++n) {
        runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, piece, n));
        if (!WaitInspector(ctx)) {
          break;
        }
        if (runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0) {
          recovered = n;
          break;
        }
      }
      IM_CHECK(recovered >= 0);
      const char* f5 = "**/main/interface_optics/1/face/step/pin/###command";
      const char* f1 = "**/main/interface_optics/2/face/step/pin/###command";
      ctx->ItemClick(f5);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      ctx->MouseMove(f1);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 2);
      IM_CHECK(StepProfileInk(ctx, 1, views::kComparisonBlue));
      IM_CHECK(StepProfileInk(ctx, 2, views::kComparisonOrange));
      IM_CHECK(CaptureInspector(ctx, "tir_f5_pin_f1_preview.png"));
      const auto contact = CrystalContactPosition(ctx, 2);
      ctx->MouseMoveToPos(contact);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 2);
      IM_CHECK(CaptureInspector(ctx, "tir_contact_hover.png"));
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      const auto before = runtime.Model().Selection().arc->node;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.25f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.65f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Model().Selection().arc->node != before);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      g_inspector.size = ImVec2(920, 700);
      InspectorFrame(ctx);
      IM_CHECK(CaptureInspector(ctx, "tir_narrow_profile.png"));
    };
  }

  {
    auto* steps = IM_REGISTER_TEST(engine, "path_inspector", "step_factors_bidirectional_hover_pin_and_scrub");
    steps->GuiFunc = DrawInspectorProbe;
    steps->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      g_inspector.deterministic_waits = true;
      IM_CHECK(WaitInspector(ctx));
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(runtime.Model().Selection().arc.has_value());
      IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
      IM_CHECK(runtime.Snapshot().selected.expansion->ray.contact_count >= 2);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      // Remove the two existing same-hue factors so ink checks cannot pass on their strokes.
      ctx->ItemClick("**/factors/rho/rho/###command");
      ctx->ItemClick("**/factors/area/area/###command");
      const auto selection = *runtime.Model().Selection().arc;
      const auto revision = runtime.Revision();
      const auto camera = runtime.Display().camera_yaw;
      const auto transmission = runtime.Snapshot().selected.profile->main.transmission;
      const auto stroke = RayStrokeWidth(ctx, gui::viz::kCrystalInternal);
      const char* first = "**/main/interface_optics/0/face/step/pin/###command";
      const char* second = "**/main/interface_optics/1/face/step/pin/###command";
      ctx->MouseMove(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 0);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      ctx->ItemClick(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK(StepProfileInk(ctx, 0, views::kComparisonBlue));
      IM_CHECK_EQ(ProfileInk(ctx, views::kComparisonOrange), 0);  // Pin + same-step preview is one curve.
      ctx->MouseMove(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 1);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK(StepProfileInk(ctx, 1, views::kComparisonOrange));
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_table_compare.png"));
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, selection.node);
      IM_CHECK_EQ(runtime.Display().camera_yaw, camera);
      IM_CHECK_EQ(runtime.Snapshot().selected.profile->main.transmission, transmission);
      IM_CHECK(std::abs(RayStrokeWidth(ctx, gui::viz::kCrystalInternal) - stroke) < 0.01);
      const auto contact = CrystalContactPosition(ctx, 1);
      ctx->MouseMoveToPos(contact);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().preview_step, 1);
      const auto table = ctx->ItemInfo(second);
      bool highlighted = false;
      for (const auto& v : table.Window->DrawList->VtxBuffer) {
        highlighted |= v.col == views::kComparisonOrange && std::abs(v.pos.y - table.RectFull.Min.y) < gui::UiPx(35);
      }
      IM_CHECK(highlighted);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_contact_compare.png"));
      ctx->ItemClick(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 1);
      ctx->ItemClick(second);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      ctx->ItemClick(first);
      InspectorFrame(ctx);
      const auto plot = ctx->ItemInfo("**/profile_scrub").RectFull;
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.65f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.Min.x + 0.7f * plot.GetWidth(), plot.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      IM_CHECK(runtime.Model().Selection().arc->node != selection.node);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_scrub.png"));
      g_inspector.size = ImVec2(920, 700);
      InspectorFrame(ctx);
      ctx->MouseMove(first);
      InspectorFrame(ctx);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, 0);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_narrow.png"));
      g_inspector.size = ImVec2(1520, 840);
      InspectorFrame(ctx);
      ctx->ItemClick("**/info/toggle/###command");
      InspectorFrame(ctx);
      IM_CHECK(!runtime.Display().info);
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      IM_CHECK_EQ(runtime.Display().preview_step, -1);
      IM_CHECK(CaptureInspector(ctx, "inspector_steps_sidebar_collapsed.png"));
      runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK(WaitInspector(ctx));
      runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 0));
      IM_CHECK_EQ(runtime.Display().pinned_step, 0);
      runtime.Open(fixture::InspectorPrism());
      IM_CHECK_EQ(runtime.Display().pinned_step, -1);
      IM_CHECK(WaitInspector(ctx));
      g_inspector.runtime.reset();
    };
  }
  {
    auto* radial = IM_REGISTER_TEST(engine, "path_inspector", "random_radial_scrub_spectrum_features_and_warning");
    radial->GuiFunc = DrawInspectorProbe;
    radial->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      g_inspector.deterministic_waits = true;
      struct Cleanup {
        ~Cleanup() { g_inspector = {}; }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      g_inspector.radial_sky = true;
      runtime.Open(fixture::InspectorPrism(true));
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial && runtime.Snapshot().radial_node);
      IM_CHECK(InspectorText(ctx).find("Radial I(delta)") != std::string::npos);
      const auto revision = runtime.Revision();
      const auto payload = runtime.Snapshot().radial;
      ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
      IM_CHECK(WaitInspector(ctx));
      InspectorFrame(ctx);
      IM_CHECK(runtime.Display().rgb_transmission);
      IM_CHECK(ProfileInk(ctx, gui::viz::kDispersionRed) > 10);
      IM_CHECK(ProfileInk(ctx, gui::viz::kDispersionBlue) > 10);
      ctx->ItemClick("**/###profile_overlays");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick("###optical_bounds");
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      InspectorFrame(ctx);
      IM_CHECK(runtime.Display().optical_bounds);
      IM_CHECK_EQ(runtime.Revision(), revision);
      IM_CHECK(runtime.Snapshot().radial == payload);
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto before = *runtime.Snapshot().radial_pose;
      ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * 0.2f, plot.RectFull.GetCenter().y));
      ctx->MouseDown(0);
      ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + plot.RectFull.GetWidth() * 0.5f, plot.RectFull.GetCenter().y));
      ctx->MouseUp(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial_node);
      IM_CHECK(*runtime.Snapshot().radial_pose != before);
      IM_CHECK(runtime.Snapshot().selected.expansion);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_sky.png"));
      auto sky_pixel = [&](const double* sky) {
        const auto item = ctx->ItemInfo("**/radial_sky_pick");
        LUMICE_AnnotationView view{};
        view.width = static_cast<int>(item.RectFull.GetWidth());
        view.height = static_cast<int>(item.RectFull.GetHeight());
        view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
        view.lens_fov = 360;
        view.visible = LUMICE_VISIBLE_FULL;
        const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]),
                                 -static_cast<float>(sky[2]) };
        float x = 0, y = 0;
        int valid = 0;
        LUMICE_ProjectDirection(&view, direction, &x, &y, &valid);
        return ImVec2(item.RectFull.Min.x + x, item.RectFull.Min.y + y);
      };
      const auto& f = payload->features.front().value;
      const auto& sun = runtime.Input().sun;
      const double ring_sky[]{ sun[0] * std::cos(f.delta_rad), -std::sin(f.delta_rad), sun[2] * std::cos(f.delta_rad) };
      ctx->MouseMoveToPos(sky_pixel(ring_sky));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, 0);
      const double saved_delta = runtime.Snapshot().radial_delta_rad;
      // The sun is empty sky for this prism literal; it has no radial point mass.
      ctx->MouseMoveToPos(sky_pixel(sun.data()));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
      ctx->ItemClick("**/profile_context/arc/###command");
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_delta_rad, saved_delta);
      IM_CHECK(runtime.Snapshot().radial_node);
      ctx->ItemClick("**/bottom_view/sphere/###command");
      InspectorFrame(ctx);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_prism.png"));
      auto input = fixture::InspectorPrism(true);
      input.faces = { 3, 1, 5, 7 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Snapshot().radial_feature >= 0);
      const auto& features = runtime.Snapshot().radial->features;
      const auto found_pole =
          std::find_if(features.begin(), features.end(), [](const auto& f) { return f.value.kind == 1; });
      IM_CHECK(found_pole != features.end());
      const int pole = static_cast<int>(found_pole - features.begin());
      const auto row =
          std::string("**/radial_features/") + std::to_string(pole) + "/feature/radial_feature/select/###command";
      // Move off the pole first, then let the rendered feature row restore all views.
      auto cursor = views::ModeEdit(Kind::kRadialCursor, -1);
      cursor.vector[0] = 170 * views::kInspectorPi / 180;
      runtime.Apply(cursor);
      IM_CHECK(WaitInspector(ctx));
      ctx->ItemClick(row.c_str());
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, pole);
      IM_CHECK(runtime.Snapshot().radial_node && runtime.Snapshot().selected.expansion);
      IM_CHECK(CaptureInspector(ctx, "inspector_radial_pole.png"));
      runtime.Apply(cursor);
      IM_CHECK(WaitInspector(ctx));
      ctx->ItemClick("**/bottom_view/sky/###command");
      InspectorFrame(ctx);
      const auto& pole_sun = runtime.Input().sun;
      const double antisun[]{ -pole_sun[0], -pole_sun[1], -pole_sun[2] };
      ctx->MouseMoveToPos(sky_pixel(antisun));
      ctx->MouseClick(0);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK_EQ(runtime.Snapshot().radial_feature, pole);
      // Real non-uniform law with an explicit Random reference override.
      runtime.Open(fixture::InspectorPrism());
      runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(lumice::presenter::Skeleton::kRandom)));
      IM_CHECK(WaitInspector(ctx));
      InspectorFrame(ctx);
      const auto plot_info = ctx->ItemInfo("**/profile_scrub");
      const auto* glyph = ImGui::GetFont()->FindGlyphNoFallback(0xf071);
      IM_CHECK(glyph);
      std::optional<ImVec2> warning;
      const auto& vertices = plot_info.Window->DrawList->VtxBuffer;
      for (int i = 0; i + 2 < vertices.Size; ++i) {
        const auto& a = vertices[i];
        const auto& b = vertices[i + 2];
        if (a.col == ImGui::GetColorU32(gui::WarningTextColor()) && a.uv.x == glyph->U0 && a.uv.y == glyph->V0 &&
            b.uv.x == glyph->U1 && b.uv.y == glyph->V1) {
          warning = ImVec2((a.pos.x + b.pos.x) / 2, (a.pos.y + b.pos.y) / 2);
          break;
        }
      }
      IM_CHECK(warning.has_value());
      ctx->MouseMoveToPos(*warning);
      ctx->SleepNoSkip(0.6f, 1.0f / 60);
      bool explanation = false;
      for (const auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip)) {
          explanation |= DrawnAscii(*window->DrawList, window->Rect()).find("HaarSO(3)reference") != std::string::npos;
        }
      }
      IM_CHECK(explanation);
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "path_inspector", "semantic_branches_prefer_arcs_and_explain_point_fibers");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(WaitInspector(ctx));
      const auto help_fits = [&](const char* ref, const char* expected) {
        const auto item = ctx->ItemInfo(ref);
        if (!item.Window || !item.Window->InnerClipRect.Contains(item.RectFull)) {
          return false;
        }
        ctx->MouseMoveToPos(item.RectFull.GetCenter());
        ctx->Yield(3);
        for (const auto* tooltip : ImGui::GetCurrentContext()->Windows) {
          if (tooltip->Active && !tooltip->Hidden && (tooltip->Flags & ImGuiWindowFlags_Tooltip)) {
            return tooltip->Size.x <= gui::UiPx(400) + 2 * tooltip->WindowPadding.x + 1 &&
                   DrawnAscii(*tooltip->DrawList, tooltip->InnerRect).find(expected) != std::string::npos;
          }
        }
        return false;
      };
      IM_CHECK(help_fits("**/" ICON_FA_CIRCLE_INFO "##profile_gestures", "Clickordragontheplottoscrub"));
      ctx->ItemClick("**/bottom_view/sky/###command");
      IM_CHECK(help_fits("**/" ICON_FA_CIRCLE_INFO "##sky_map_gestures", "clickanarcorskypointtomovethecursor"));
      IM_CHECK(help_fits("info/toggle/###command", "HideTextInformation"));
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 1, 5 };
      input.law.roll = { 1, 0, 360 };
      input.ensemble.roll = { 1, 0, 360 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      const auto& curves = runtime.Model().Curves().curves;
      auto order = lumice::presenter::InspectorCurveOrder(curves);
      // The original three ordinary loci keep their order; Q^2 TIR pieces are
      // additional independently identified choices, not replacement caustics.
      order.erase(std::remove_if(order.begin(), order.end(), [&](int i) { return curves[i].tir != nullptr; }),
                  order.end());
      IM_CHECK(order.size() == 3);
      IM_CHECK(runtime.Model().Selection().arc->curve == order.front());
      IM_CHECK(InspectorText(ctx).find("Caustic arc #1") != std::string::npos);
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto combo_id = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, plot.Window->ID));
      ctx->ItemClick(combo_id);
      ctx->Yield(2);
      const auto* combo = ImGui::FindWindowByName("##Combo_00");
      IM_CHECK(combo && combo->Active);
      const auto captions = DrawnAscii(*combo->DrawList, combo->Rect());
      IM_CHECK(captions.find("Causticarc#1") < captions.find("Causticarc#2"));
      IM_CHECK(captions.find("Causticarc#2") < captions.find("Pointsingularity"));
      ctx->KeyPress(ImGuiKey_Escape);
      runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, order.back(), 0));
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      IM_CHECK(!ctx->ItemExists("**/factors/geometry/geometry/###command"));
      const auto point_plot = ctx->ItemInfo("**/profile_scrub");
      IM_CHECK(DrawnAscii(*point_plot.Window->DrawList, point_plot.Window->Rect()).find("Posefiber[rad]") !=
               std::string::npos);
      IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)), 0);
      IM_CHECK(CaptureInspector(ctx, "inspector_point_singularity.png"));
    };
  }
  {
    auto* test = IM_REGISTER_TEST(engine, "path_inspector", "log_clipping_caustic_parry_and_empty_reachability");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      IM_CHECK(WaitInspector(ctx));
      auto input = fixture::InspectorPrism();
      input.faces = { 3, 1, 5, 7 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      IM_CHECK(runtime.Model().Selection().arc);
      IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);
      IM_CHECK(CaptureInspector(ctx, "inspector_parry_3157.png"));
      g_inspector.synthetic_profile = g_inspector.clip_profile = true;
      g_inspector.profile_kind = LUMICE_ANALYZE_CAUSTIC_2D;
      ctx->Yield(2);
      IM_CHECK(FactorAt(ctx, IM_COL32(210, 142, 5, 255), 3.0 / 10));
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const auto selected = *runtime.Model().Selection().arc;
      const auto& nodes = runtime.Model().Curves().curves[selected.curve].nodes;
      IM_CHECK(nodes.size() > 8);
      const double cross =
          nodes[2].arclength + (nodes[3].arclength - nodes[2].arclength) * std::log(3.0) / std::log(6.0);
      const double x = plot.RectFull.Min.x + plot.RectFull.GetWidth() * (cross - nodes.front().arclength) /
                                                 (nodes.back().arclength - nodes.front().arclength);
      bool edge = false, dot = false;
      const float isolated_x = plot.RectFull.Min.x + plot.RectFull.GetWidth() *
                                                         (nodes[8].arclength - nodes.front().arclength) /
                                                         (nodes.back().arclength - nodes.front().arclength);
      for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
        if (vertex.col == IM_COL32(231, 102, 36, 255)) {
          edge |= std::abs(vertex.pos.x - x) < 3 && std::abs(vertex.pos.y - plot.RectFull.Max.y) < 3;
          dot |= std::abs(vertex.pos.x - isolated_x) < 3 &&
                 std::abs(vertex.pos.y - (plot.RectFull.Min.y + plot.RectFull.GetHeight() / 10)) < 3;
        }
      }
      IM_CHECK(edge && dot);
      IM_CHECK(CaptureInspector(ctx, "inspector_exact_floor_clip.png"));
      g_inspector.clip_profile = false;
      g_inspector.pole_mode = 1;
      ctx->Yield(2);
      const auto pole_plot = ctx->ItemInfo("**/profile_scrub");
      const int middle = static_cast<int>(nodes.size() / 2);
      const float pole_x = pole_plot.RectFull.Min.x + pole_plot.RectFull.GetWidth() *
                                                          (nodes[middle].arclength - nodes.front().arclength) /
                                                          (nodes.back().arclength - nodes.front().arclength);
      auto top_ink = [&] {
        int count = 0;
        for (const auto& vertex : pole_plot.Window->DrawList->VtxBuffer) {
          if (vertex.col == IM_COL32(210, 142, 5, 255) && std::abs(vertex.pos.x - pole_x) < 4 &&
              std::abs(vertex.pos.y - pole_plot.RectFull.Min.y) < 7) {
            ++count;
          }
        }
        return count;
      };
      IM_CHECK(top_ink() > 0);
      ctx->MouseMoveToPos(ImVec2(pole_x, pole_plot.RectFull.GetCenter().y));
      ctx->Yield(3);
      std::string tooltip;
      for (const auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip)) {
          tooltip += DrawnAscii(*window->DrawList, window->Rect());
        }
      }
      IM_CHECK(tooltip.find("divergent") != std::string::npos);
      IM_CHECK(CaptureInspector(ctx, "inspector_divergent_pole.png"));
      g_inspector.pole_mode = 2;
      ctx->Yield(2);
      IM_CHECK_EQ(top_ink(), 0);
      g_inspector.pole_mode = 0;
      g_inspector.synthetic_profile = false;
      g_inspector.reach_status = 2;
      ctx->Yield(2);
      IM_CHECK(
          g_inspector.text.find("delta = 11.46 deg lies outside sampled optical deflection range [34.38, 45.84]") !=
          std::string::npos);
      IM_CHECK(g_inspector.text.find("No selectable Fiber branch") == std::string::npos);
      g_inspector.reach_status = 3;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("corridor is closed (A = 0)") != std::string::npos);
      g_inspector.reach_status = 4;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("transmittance is zero (T = 0)") != std::string::npos);
      g_inspector.reach_status = 1;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("U_P empty on sampled lattice") != std::string::npos);
      g_inspector.reach_status = 5;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("No Fiber branch found in finite search.") != std::string::npos);
      g_inspector.reach_status = 0;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("No Fiber branch found in finite search.") != std::string::npos);
      g_inspector.other_member_fiber = false;
      g_inspector.reach_status = 2;
      ctx->Yield(2);
      IM_CHECK(g_inspector.text.find("outside sampled optical deflection range [34.38, 45.84]") != std::string::npos);
    };
  }

  {
    auto* test =
        IM_REGISTER_TEST(engine, "path_inspector", "spectral_finite_corridor_is_single_pose_not_sky_extinction");
    test->GuiFunc = DrawInspectorProbe;
    test->TestFunc = [](ImGuiTestContext* ctx) {
      StartInspector(ctx);
      struct Cleanup {
        ~Cleanup() { g_inspector.runtime.reset(); }
      } cleanup;
      auto& runtime = *g_inspector.runtime;
      auto input = fixture::InspectorPrism();
      input.shape.height = input.ensemble.height.center = 0.2;
      input.faces = { 3, 5, 7, 4 };
      input.law.roll = { 0, 44, 0 };
      input.ensemble.roll = { 0, 44, 0 };
      input.sun = { 0.5, 0, std::sqrt(0.75) };
      input.wavelength_indices = { 1.306, 1.317 };
      runtime.Open(input);
      IM_CHECK(WaitInspector(ctx));
      IM_CHECK(runtime.Model().Selection().arc);
      int ci = runtime.Model().Selection().arc->curve, ni = -1;
      const auto& nodes = runtime.Snapshot().profiles.at(ci).nodes;
      for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
        if (nodes[i].profile && nodes[i].profile->wavelengths.size() == 2) {
          const auto& p = *nodes[i].profile;
          if (p.wavelengths[0].valid && p.wavelengths[1].valid && p.wavelengths[0].area > 1e-5 &&
              p.wavelengths[1].area == 0) {
            ni = i;
            break;
          }
        }
      }
      IM_CHECK(ni >= 0);
      runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, ci, ni));
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
      IM_CHECK(WaitInspector(ctx));
      ctx->Yield(2);
      const auto text = InspectorText(ctx);
      IM_CHECK(text.find("Single-pose red/blue comparison") != std::string::npos);
      IM_CHECK(text.find("Red n=1.306: A=") != std::string::npos);
      IM_CHECK(text.find("Blue n=1.317: A=0") != std::string::npos);
      IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
      const auto ratio_vertices = [&] {
        const auto plot = ctx->ItemInfo("**/profile_scrub");
        std::vector<ImVec2> points;
        for (const auto& vertex : plot.Window->DrawList->VtxBuffer) {
          if (vertex.col == IM_COL32(120, 170, 255, 255) && plot.RectFull.Contains(vertex.pos)) {
            points.push_back(vertex.pos);
          }
        }
        return points;
      };
      const auto before = ratio_vertices();
      const auto plot = ctx->ItemInfo("**/profile_scrub");
      const ImRect right_axis(ImVec2(plot.RectFull.Max.x, plot.RectFull.Min.y - 10),
                              ImVec2(plot.RectFull.Max.x + 48, plot.RectFull.Max.y + 10));
      IM_CHECK(DrawnAscii(*plot.Window->DrawList, right_axis).find("1x") != std::string::npos);
      ctx->ItemClick("**/factors/transmission/transmission/###command");
      ctx->Yield(2);
      const auto after = ratio_vertices();
      IM_CHECK(before.size() == after.size() &&
               std::equal(before.begin(), before.end(), after.begin(),
                          [](ImVec2 a, ImVec2 b) { return a.x == b.x && a.y == b.y; }));
      IM_CHECK(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)) > 8);
      IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
      IM_CHECK(CaptureInspector(ctx, "spectral_finite_corridor.png"));
      ctx->LogInfo("Finite corridor node az=%g: red A=%g blue A=%g",
                   runtime.Model().Curves().curves[ci].nodes[ni].param[0],
                   runtime.Snapshot().selected.profile->wavelengths[0].area,
                   runtime.Snapshot().selected.profile->wavelengths[1].area);
      g_inspector.runtime.reset();
      ctx->Yield(2);
    };
  }
  auto* test = IM_REGISTER_TEST(engine, "path_inspector", "native_pick_scrub_and_responsive_layout_share_one_cursor");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    IM_CHECK(runtime.Display().sky_map && !runtime.Display().tir_markers);
    IM_CHECK(!ctx->ItemExists("**/sphere_orbit"));
    IM_CHECK(!ctx->ItemExists("reference_skeleton/###selector"));
    IM_CHECK(!ctx->ItemExists("query/stop/###command"));
    IM_CHECK(std::string(ctx->ItemInfo("query/retry/###command").DebugLabel).find("Retry###command") !=
             std::string::npos);
    IM_CHECK(InspectorText(ctx).find("Follow") == std::string::npos);
    IM_CHECK(ctx->ItemExists("**/###profile_overlays"));
    ctx->ItemClick("**/###profile_overlays");
    ctx->SetRef("//$FOCUSED");
    const auto tir = ctx->ItemInfo("###tir_markers");
    IM_CHECK(tir.StatusFlags & ImGuiItemStatusFlags_Checkable);
    IM_CHECK(std::string(tir.DebugLabel).find("TIR Markers") != std::string::npos);
    ctx->KeyPress(ImGuiKey_Escape);
    ctx->SetRef("Inspector test");
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().sky_map && ctx->ItemExists("**/sphere_orbit"));
    const auto initial_revision = runtime.Revision();
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(ctx->ItemExists("**/profile_scrub"));
    IM_CHECK(ctx->ItemExists("**/crystal_orbit"));
    IM_CHECK(VerticalLegend(ctx));
    const auto* host = ImGui::FindWindowByName("Inspector test");
    IM_CHECK(host);
    IM_CHECK(DrawnAscii(*host->DrawList, host->InnerRect).find("Ready(finitesearches;inspectcoverage)") !=
             std::string::npos);
    const auto crystal_canvas = ctx->ItemInfo("**/crystal_orbit");
    const auto reset_button = ctx->ItemInfo("**/crystal_reset/reset/###command");
    IM_CHECK(reset_button.RectFull.Max.y < crystal_canvas.RectFull.Min.y);
    IM_CHECK(!ctx->ItemExists("**/crystal_zoom/in/###command"));
    IM_CHECK(!ctx->ItemExists("**/crystal_zoom/out/###command"));
    IM_CHECK(crystal_canvas.RectFull.Max.y > crystal_canvas.Window->InnerRect.Max.y - gui::UiPx(16));
    const auto rear = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.55f);
    IM_CHECK(std::any_of(
        crystal_canvas.Window->DrawList->VtxBuffer.begin(), crystal_canvas.Window->DrawList->VtxBuffer.end(),
        [&](const auto& vertex) { return vertex.col == rear && crystal_canvas.RectFull.Contains(vertex.pos); }));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide.png"));
    {
      struct RestoreScale {
        ImGuiTestContext* ctx;
        float previous = gui::g_ui_scale_multiplier;
        ~RestoreScale() {
          gui::SetUiScaleMultiplierImmediate(previous);
          InspectorFrame(ctx, 3);
        }
      } restore{ ctx };
      gui::SetUiScaleMultiplierImmediate(1.5f);
      InspectorFrame(ctx, 3);
      IM_CHECK(VerticalLegend(ctx));
      IM_CHECK(CaptureInspector(ctx, "inspector_scale150.png"));
    }
    IM_CHECK_EQ(runtime.Input().wavelength_indices.size(), 1u);
    IM_CHECK(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)) > 8);
    IM_CHECK(ProfileInk(ctx, IM_COL32(0, 168, 136, 255)) > 8);
    // Family1D carries an available inverse-J geometry payload drawn as a real curve.
    IM_CHECK(ProfileInk(ctx, IM_COL32(210, 142, 5, 255)) > 8);
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(120, 170, 255, 255)), 0);
    IM_CHECK_EQ(ProfileInk(ctx, gui::viz::kDispersionBlue), 0);
    ctx->ItemClick("**/profile_range/full/###command");
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().full_range);
    ctx->ItemClick("**/profile_range/fit/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().full_range);
    ctx->ItemClick("**/factors/area/area/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(231, 102, 36, 255)), 0);
    ctx->ItemClick("**/factors/area/area/###command");
    InspectorFrame(ctx);
    const auto locked = *runtime.Model().Selection().arc;
    const auto hover_plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(hover_plot.RectFull.GetCenter());
    InspectorFrame(ctx, 3);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, locked.node);
    IM_CHECK_EQ(runtime.Revision(), initial_revision);
    // BeginCombo submits a real item but no named test-engine ItemInfo hook.
    const auto branch_id = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, hover_plot.Window->ID));
    IM_CHECK(ctx->ItemInfo(branch_id).Window != nullptr);
    ctx->ItemClick(branch_id);
    InspectorFrame(ctx);
    const auto* combo = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(combo && combo->Active);
    ctx->KeyPress(ImGuiKey_Escape);
    InspectorFrame(ctx);
    IM_CHECK(!ctx->ItemExists("layout/auto/###command"));
    IM_CHECK(!ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    InspectorFrame(ctx);
    IM_CHECK(ctx->ItemExists("**/terrain/terrain/###command"));
    ctx->ItemClick("**/###terrain_claims");
    InspectorFrame(ctx);

    sections.Next("controlled profile factors");
    // An independent controlled input audits the scale, not just the presence of colored ink.
    // rho=-200 stays raw; A=.1, T=.01, G=.001 share exactly the same log10 ruler.
    g_inspector.synthetic_profile = true;
    auto rgb = views::ModeEdit(Kind::kRgb, 0);
    runtime.Apply(rgb);
    InspectorFrame(ctx, 3);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)), 0);
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 1.0 / 10));
    IM_CHECK(FactorAt(ctx, IM_COL32(0, 168, 136, 255), 2.0 / 10));
    IM_CHECK(FactorAt(ctx, IM_COL32(210, 142, 5, 255), 3.0 / 10));
    IM_CHECK(GapIsEmpty(ctx));
    ctx->ItemClick("**/profile_range/full/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(ProfileInk(ctx, IM_COL32(51, 140, 237, 255)), 0);
    IM_CHECK(FactorAt(ctx, IM_COL32(231, 102, 36, 255), 1.0 / 16));
    ctx->ItemClick("**/profile_range/fit/###command");
    InspectorFrame(ctx);
    g_inspector.synthetic_profile = false;
    InspectorFrame(ctx, 3);

    sections.Next("native scrub and responsive layout");
    // Profile scrub is another writer of the same native-node cursor, not a
    // second fractional sample selection. Crystal and readouts consume it next frame.
    const auto profile = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.75f, profile.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    InspectorInputSettled(ctx);
    ctx->MouseMoveToPos(
        ImVec2(profile.RectFull.Min.x + profile.RectFull.GetWidth() * 0.85f, profile.RectFull.GetCenter().y));
    InspectorInputSettled(ctx);
    ctx->MouseUp(0);
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(runtime.Revision() > initial_revision);
    auto scrubbed = *runtime.Model().Selection().arc;
    IM_CHECK(runtime.Snapshot().detail_selection.has_value());
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, scrubbed.node);
    const auto& selected_node = runtime.Model().Curves().curves[scrubbed.curve].nodes[scrubbed.node];
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[0], selected_node.sky[0]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[1], selected_node.sky[1]);
    IM_CHECK_EQ((*runtime.Model().Selection().sky)[2], selected_node.sky[2]);

    auto revision = runtime.Revision();
    IM_CHECK(DragDivider(ctx, "main_text_split", ImVec2(-80, 0), 0));
    IM_CHECK(DragDivider(ctx, "curve_bottom_split", ImVec2(0, 70), 1));
    IM_CHECK(DragDivider(ctx, "sphere_crystal_split", ImVec2(60, 0), 2));
    const auto crystal_rect = ctx->ItemInfo("**/crystal_orbit").RectFull;
    const auto plot_rect = ctx->ItemInfo("**/profile_scrub").RectFull;
    const auto sidebar = ctx->ItemInfo("**/###diagnostics");
    IM_CHECK(plot_rect.Max.y < crystal_rect.Min.y);
    IM_CHECK(sidebar.Window != nullptr);
    IM_CHECK(crystal_rect.Max.x <= sidebar.Window->Pos.x);
    const float expanded_width = plot_rect.GetWidth();
    const auto splits = runtime.Display().splits;
    const auto collapse = ctx->ItemInfo("info/toggle/###command");
    IM_CHECK(collapse.Window && collapse.Window->ClipRect.Contains(collapse.RectFull));
    ctx->ItemClick("info/toggle/###command");
    InspectorFrame(ctx);
    IM_CHECK(!runtime.Display().info);
    IM_CHECK(!ctx->ItemExists("main_text_split"));
    const auto collapsed_toggle = ctx->ItemInfo("info/toggle/###command");
    IM_CHECK(std::string(collapsed_toggle.DebugLabel).find(ICON_FA_CHEVRON_LEFT) != std::string::npos);
    IM_CHECK(ctx->ItemInfo("**/profile_scrub").RectFull.GetWidth() > expanded_width);
    const auto restore = ctx->ItemInfo("**/info_restore/toggle/###command");
    IM_CHECK(restore.Window == host);
    IM_CHECK(restore.Window->ClipRect.Contains(restore.RectFull));
    IM_CHECK(std::abs(restore.RectFull.GetWidth() - gui::UiPx(20)) <= 1);
    IM_CHECK(std::abs(restore.RectFull.Max.x - host->WorkRect.Max.x) <= gui::UiPx(1));
    ctx->ItemClick("**/info_restore/toggle/###command");
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().info);
    IM_CHECK(!ctx->ItemExists("**/info_restore/toggle/###command"));
    IM_CHECK(runtime.Display().splits == splits);
    IM_CHECK(ScrubSized(ctx, ImVec2(1024, 640), 0.15f, 0.3f));
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.6f, 0.7f));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();
    IM_CHECK(CaptureInspector(ctx, "inspector_narrow.png"));
    ctx->ItemClick("**/crystal_frame/crystal/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    const auto body_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.3f, 0.5f));
    IM_CHECK(SameInk(body_mesh, MeshInk(ctx)));
    ctx->ItemClick("**/crystal_frame/world/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().crystal_frame, 0);
    IM_CHECK(!SameInk(body_mesh, MeshInk(ctx)));
    const auto world_mesh = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1280, 720), 0.55f, 0.75f));
    IM_CHECK(!SameInk(world_mesh, MeshInk(ctx)));
    scrubbed = *runtime.Model().Selection().arc;
    revision = runtime.Revision();

    sections.Next("crystal overlays and camera gestures");
    IM_CHECK(!runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    auto overlay = [&](const char* key) {
      const auto canvas = ctx->ItemInfo("**/crystal_orbit");
      ctx->ItemClick(ImHashStr("Overlays", 0, canvas.Window->ID));
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick((std::string("###") + key).c_str());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      InspectorFrame(ctx);
    };
    overlay("faces");
    IM_CHECK(runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    overlay("energy");
    IM_CHECK(!runtime.Display().crystal_energy);
    IM_CHECK(runtime.Display().crystal_face_labels);
    overlay("faces");
    overlay("energy");
    IM_CHECK_EQ(runtime.Revision(), revision);

    // Camera is T-session; all four drag directions follow the visible near
    // surface, not an inside-out sky camera. No gesture changes the physical cursor.
    const auto crystal = ctx->ItemInfo("**/crystal_orbit");
    auto drag_crystal = [&](ImVec2 delta) {
      const auto center = crystal.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      InspectorInputSettled(ctx);
      ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
      InspectorInputSettled(ctx);
      ctx->MouseUp(0);
      InspectorFrame(ctx);
    };
    auto yaw = runtime.Display().camera_yaw;
    auto pitch = runtime.Display().camera_pitch;
    drag_crystal(ImVec2(40, 0));
    IM_CHECK(runtime.Display().camera_yaw < yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, pitch);
    yaw = runtime.Display().camera_yaw;
    drag_crystal(ImVec2(-40, 0));
    IM_CHECK(runtime.Display().camera_yaw > yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, pitch);
    yaw = runtime.Display().camera_yaw;
    drag_crystal(ImVec2(0, 40));
    IM_CHECK_EQ(runtime.Display().camera_yaw, yaw);
    IM_CHECK(runtime.Display().camera_pitch > pitch);
    pitch = runtime.Display().camera_pitch;
    drag_crystal(ImVec2(0, -40));
    IM_CHECK_EQ(runtime.Display().camera_yaw, yaw);
    IM_CHECK(runtime.Display().camera_pitch < pitch);

    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    InspectorFrame(ctx);  // establish the canvas's manual wheel claim before dispatch
    const auto before_wheel = runtime.Display().camera_zoom;
    ctx->MouseWheelY(1);
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().camera_zoom < before_wheel);
    const auto zoomed = runtime.Display().camera_zoom;
    ctx->MouseWheelY(-1);
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().camera_zoom > zoomed);
    IM_CHECK(std::abs(runtime.Display().camera_zoom - before_wheel) < 1e-12);

    // Set up near each pole, then drive a real canvas drag beyond it.
    auto near_pole = views::ModeEdit(Kind::kOrbit, 0);
    near_pole.vector[1] = 1.49 - runtime.Display().camera_pitch;
    runtime.Apply(near_pole);
    drag_crystal(ImVec2(0, 40));
    IM_CHECK_EQ(runtime.Display().camera_pitch, 1.5);
    near_pole.vector[1] = -1.49 - runtime.Display().camera_pitch;
    runtime.Apply(near_pole);
    drag_crystal(ImVec2(0, -40));
    IM_CHECK_EQ(runtime.Display().camera_pitch, -1.5);

    // The title is outside the canvas: neither wheel nor double-click there
    // may edit the object camera, even though they are in the same child window.
    const auto outside = ImVec2(crystal.RectFull.GetCenter().x, crystal.RectFull.Min.y - gui::UiPx(8));
    const auto unchanged = runtime.Display();
    ctx->MouseMoveToPos(outside);
    InspectorFrame(ctx);
    ctx->MouseWheelY(1);
    ctx->MouseDoubleClick(0);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, unchanged.camera_yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, unchanged.camera_pitch);
    IM_CHECK_EQ(runtime.Display().camera_zoom, unchanged.camera_zoom);

    // Reset restores the same defaults as a fresh Inspector, not just orientation.
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    InspectorFrame(ctx);
    ctx->MouseWheelY(1);
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().camera_zoom != 1);
    ctx->ItemClick("**/crystal_reset/reset/###command");
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, 0.45);
    IM_CHECK_EQ(runtime.Display().camera_pitch, -0.35);
    IM_CHECK_EQ(runtime.Display().camera_zoom, 1);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, unchanged.sphere_zoom);
    IM_CHECK(!runtime.Display().crystal_face_labels);
    IM_CHECK(runtime.Display().crystal_energy);
    drag_crystal(ImVec2(25, 30));
    ctx->MouseMoveToPos(crystal.RectFull.GetCenter());
    ctx->MouseDoubleClick(0);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Display().camera_yaw, 0.45);
    IM_CHECK_EQ(runtime.Display().camera_pitch, -0.35);
    IM_CHECK_EQ(runtime.Display().camera_zoom, 1);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);

    g_inspector.size = ImVec2(1520, 840);
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    IM_CHECK(!ctx->ItemExists("**/sky_pick"));
    IM_CHECK(CaptureInspector(ctx, "inspector_wide_sphere.png"));
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "fiber_handoff_scrub_cancellation_and_standalone_fiber");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    // Establish the native cursor locally; no earlier layout/camera case is required.
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.55f, 0.75f));
    const auto scrubbed = *runtime.Model().Selection().arc;
    const auto query_id = ctx->ItemInfo("query/retry/###command").ID;
    sections.Next("fiber handoff, scrub and cancellation");
    IM_CHECK(!ctx->ItemExists("**/fiber_query/expand/###command"));
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
    IM_CHECK(runtime.Snapshot().fiber_sky.has_value());
    IM_CHECK(FiberHasProfileSegments(ctx));
    // No plot click or programmatic selection may repair the first-click handoff.
    const auto fiber_selection = runtime.Model().Selection().arc;
    IM_CHECK(fiber_selection.has_value());
    const auto& focused = runtime.Model().Curves().curves[fiber_selection->curve];
    IM_CHECK(focused.layer == lumice::presenter::CurveLayer::kFiber);
    IM_CHECK(focused.fiber_branch.has_value());
    const auto& hot = runtime.Model().Curves().members[focused.member_index].fiber_info;
    IM_CHECK(hot && hot->hot_seed_admitted);
    IM_CHECK_EQ(focused.fiber_branch->component_index, hot->hot_component);
    IM_CHECK_EQ(fiber_selection->node, 0);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, fiber_selection->curve);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, fiber_selection->node);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(ProfileCursor(ctx));
    double depth = 0;
    const auto sphere_position = SpherePosition(ctx, focused.nodes[fiber_selection->node].u, depth);
    IM_CHECK(depth > 0 && SphereCursor(ctx, sphere_position));
    const auto fiber_text = InspectorText(ctx);
    IM_CHECK(fiber_text.find("Total + components / log10") != std::string::npos);
    IM_CHECK(fiber_text.find("SO(3) arclength [rad]") != std::string::npos);
    IM_CHECK(fiber_text.find("Euler pose [rad]") != std::string::npos);
    IM_CHECK(CaptureInspector(ctx, "inspector_auto_fiber.png"));
    const auto fixed_sky = *runtime.Snapshot().fiber_sky;
    const auto pose_before =
        std::array<double, 3>{ focused.nodes[0].param[0], focused.nodes[0].param[1], focused.nodes[0].param[2] };
    const auto mesh_before = MeshInk(ctx);
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.15f, 0.65f));
    const auto fiber_scrub = *runtime.Model().Selection().arc;
    const auto& moved = runtime.Model().Curves().curves[fiber_scrub.curve].nodes[fiber_scrub.node];
    double sky_error = 0, pose_delta = 0;
    for (int j = 0; j < 3; ++j) {
      sky_error += std::pow(moved.sky[j] - fixed_sky[j], 2);
      pose_delta += std::abs(moved.param[j] - pose_before[j]);
    }
    IM_CHECK(sky_error < 1e-8 && pose_delta > 1e-3);
    IM_CHECK(runtime.Snapshot().fiber_sky == std::make_optional(fixed_sky));
    IM_CHECK(ProfileCursor(ctx));
    IM_CHECK(!SameInk(mesh_before, MeshInk(ctx)));
    IM_CHECK(InspectorText(ctx) != fiber_text);
    IM_CHECK(CaptureInspector(ctx, "inspector_fiber_scrub.png"));
    const auto fiber_plot = ctx->ItemInfo("**/profile_scrub");
    const auto fiber_combo = ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, fiber_plot.Window->ID));
    ctx->ItemClick(fiber_combo);
    InspectorFrame(ctx);
    const auto* fiber_popup = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(fiber_popup && fiber_popup->Active);
    const auto key = std::to_string(fiber_selection->curve);
    ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr(key.c_str(), 0, fiber_popup->ID)));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, fiber_selection->curve);
    IM_CHECK(FiberHasProfileSegments(ctx));
    IM_CHECK(ProfileInk(ctx, ImGui::GetColorU32(ImGuiCol_Text)) > 8);
    IM_CHECK(CaptureInspector(ctx, "inspector_fiber.png"));
    const auto source = runtime.Snapshot().point.traces.members.front().source;
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kArc);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, scrubbed.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, scrubbed.node);
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(FiberHasProfileSegments(ctx));
    IM_CHECK(runtime.Snapshot().point.traces.members.front().source == source);
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(ScrubSized(ctx, ImVec2(1520, 840), 0.25f, 0.35f));
    const auto return_cursor = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(runtime.Busy());
    ctx->Yield();
    IM_CHECK_EQ(ctx->ItemInfo("query/retry/###command").ID, query_id);
    IM_CHECK(DestructiveCommand(ctx, "query/retry/###command", "Stop"));
    const auto cancel_cursor = runtime.Model().Selection().arc;
    const auto cancel_sky = runtime.Model().Selection().sky;
    ctx->ItemClick("query/retry/###command");
    IM_CHECK(runtime.Cancelled());
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value() == cancel_cursor.has_value());
    if (cancel_cursor) {
      IM_CHECK_EQ(runtime.Model().Selection().arc->curve, cancel_cursor->curve);
      IM_CHECK_EQ(runtime.Model().Selection().arc->node, cancel_cursor->node);
    }
    IM_CHECK(runtime.Model().Selection().sky == cancel_sky);
    IM_CHECK_EQ(ctx->ItemInfo("query/retry/###command").ID, query_id);
    IM_CHECK(std::string(ctx->ItemInfo("query/retry/###command").DebugLabel).find("Retry###command") !=
             std::string::npos);
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kArc);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, return_cursor.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, return_cursor.node);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, return_cursor.curve);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, return_cursor.node);
    IM_CHECK(ProfileCursor(ctx));
    const auto before_retry = runtime.Revision();
    ctx->ItemClick("query/retry/###command");
    IM_CHECK(!runtime.Cancelled() && runtime.Revision() > before_retry);
    IM_CHECK(WaitInspector(ctx));
    sections.Next("standalone fiber");
    // A 3D Random path keeps its real radial return address across independent sky Fibers.
    runtime.Open(fixture::InspectorPrism(true));
    IM_CHECK(WaitInspector(ctx));
    auto sky_point = views::ModeEdit(Kind::kSkyPoint, 0);
    sky_point.vector = { 0, 1, 0 };
    runtime.Apply(sky_point);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Display().profile == gui::InspectorProfile::kFiber);
    IM_CHECK(runtime.Snapshot().fiber_sky == std::make_optional(sky_point.vector));
    IM_CHECK(ctx->ItemExists("**/profile_context/arc/###command"));
    IM_CHECK(CaptureInspector(ctx, "inspector_standalone_fiber.png"));
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "collapsed_column_sun20_scrub_spectral_q2_and_so3_return");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    sections.Next("collapsed column sun20");
    CollapsedInspectorScene(ctx, sections, 1, 20, "inspector_column_sun20");
    IM_CHECK(!ctx->IsError());
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "collapsed_thin_column_sun30_q2_and_density_capture");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    InspectorSections sections{ ctx };
    StartInspector(ctx);
    g_inspector.deterministic_waits = true;
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    ctx->ItemClick("**/bottom_view/sphere/###command");
    InspectorFrame(ctx);
    sections.Next("collapsed thin column sun30");
    CollapsedInspectorScene(ctx, sections, 0.25, 30, "inspector_column_thin_sun30");
    IM_CHECK(!ctx->IsError());
    sections.Next("collapsed density and final capture");
    ctx->ItemClick("**/collapsed_density/collapsed_density/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK(runtime.Snapshot().profiles.at(runtime.Model().Selection().arc->curve).collapsed_density_complete);
    IM_CHECK(InspectorText(ctx).find("Total + components / log10") != std::string::npos);
    IM_CHECK(CaptureInspector(ctx, "inspector_column_weighted.png"));
    // No background work or Inspector window is leaked into the next case.
    g_inspector.runtime.reset();
    ctx->Yield(2);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "crystal_energy_overlay_encodes_cumulative_transmission");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    IM_CHECK_EQ(runtime.Snapshot().selected.expansion->ray.contact_count, 2);
    auto zoom_out = views::ModeEdit(Kind::kZoom, 0);
    zoom_out.vector[0] = 2;
    runtime.Apply(zoom_out);  // Fit both extended rays inside the single-pane measurement canvas.
    g_inspector.synthetic_crystal = true;
    ctx->Yield(3);
    const auto revision = runtime.Revision();
    const auto entry = gui::viz::kCrystalEntry, internal = gui::viz::kCrystalInternal, exit = gui::viz::kCrystalExit;
    const double incident_width = RayStrokeWidth(ctx, entry);
    const double internal_width = RayStrokeWidth(ctx, internal);
    const double exit_width = RayStrokeWidth(ctx, exit);
    ctx->LogInfo("Energy widths: incident=%g internal=%g exit=%g", incident_width, internal_width, exit_width);
    IM_CHECK(incident_width > internal_width);
    IM_CHECK(internal_width > exit_width);
    IM_CHECK(exit_width > 0);
    IM_CHECK(CaptureInspector(ctx, "inspector_energy_encoding.png"));
    auto toggle = [&](const char* key) {
      ctx->ItemClick("**/Overlays");
      ctx->SetRef("//$FOCUSED");
      ctx->ItemClick((std::string("###") + key).c_str());
      ctx->KeyPress(ImGuiKey_Escape);
      ctx->SetRef("Inspector test");
      ctx->Yield(2);
    };
    toggle("energy");
    IM_CHECK(!runtime.Display().crystal_energy);
    const double uniform = RayStrokeWidth(ctx, entry);
    IM_CHECK(uniform > 0);
    IM_CHECK(std::abs(RayStrokeWidth(ctx, internal) - uniform) < 0.01);
    IM_CHECK(std::abs(RayStrokeWidth(ctx, exit) - uniform) < 0.01);
    toggle("faces");
    IM_CHECK(runtime.Display().crystal_face_labels);
    IM_CHECK(CaptureInspector(ctx, "inspector_face_tags.png"));
    g_inspector.status_mode = 1;
    ctx->Yield(2);
    const auto* host = ImGui::FindWindowByName("Inspector test");
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("Evaluatingselected-nodeexpansion") !=
             std::string::npos);
    auto canvas = ctx->ItemInfo("**/crystal_orbit");
    IM_CHECK(DrawnAscii(*canvas.Window->DrawList, canvas.RectFull).find("Evaluating") == std::string::npos);
    IM_CHECK_EQ(RayStrokeWidth(ctx, entry), 0);
    g_inspector.size = ImVec2(400, 700);
    ctx->Yield(2);
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("...") != std::string::npos);
    ctx->MouseMoveToPos(g_inspector.footer.GetCenter());
    ctx->Yield(3);
    const auto* tooltip = ImGui::FindWindowByName("##Tooltip_00");
    IM_CHECK(tooltip && tooltip->Active);
    IM_CHECK(DrawnAscii(*tooltip->DrawList, tooltip->InnerRect).find("nopreviousnode'srayisshown.") !=
             std::string::npos);
    ctx->MouseMoveToPos(ImVec2(-100, -100));
    g_inspector.size = ImVec2(1520, 840);
    g_inspector.status_mode = 2;
    ctx->Yield(2);
    IM_CHECK(DrawnAscii(*host->DrawList, g_inspector.footer).find("Closedcorridor:orientationonly/noray.") !=
             std::string::npos);
    canvas = ctx->ItemInfo("**/crystal_orbit");
    IM_CHECK(canvas.RectFull.Max.y < g_inspector.footer.Min.y);
    IM_CHECK(DrawnAscii(*canvas.Window->DrawList, canvas.RectFull).find("Closedcorridor") == std::string::npos);
    IM_CHECK_EQ(RayStrokeWidth(ctx, entry), 0);
    IM_CHECK(std::any_of(host->DrawList->VtxBuffer.begin(), host->DrawList->VtxBuffer.end(), [&](const auto& v) {
      return g_inspector.footer.Contains(v.pos) && v.col == ImGui::GetColorU32(gui::WarningTextColor());
    }));
    IM_CHECK(CaptureInspector(ctx, "inspector_closed_footer.png"));
    IM_CHECK_EQ(runtime.Revision(), revision);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "sphere_orbit_native_cursor_layers_and_front_back_ink");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    auto& runtime = *g_inspector.runtime;
    IM_CHECK(runtime.Display().sky_map);
    ctx->ItemClick("**/bottom_view/sphere/###command");
    ctx->Yield(2);
    IM_CHECK(runtime.Snapshot().sphere != nullptr);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    const auto initial = *runtime.Model().Selection().arc;
    const auto revision = runtime.Revision();
    const auto crystal = runtime.Display();
    const auto canvas = ctx->ItemInfo("**/sphere_orbit");
    IM_CHECK(canvas.Window != nullptr);
    IM_CHECK(canvas.RectFull.Max.y > canvas.Window->InnerRect.Max.y - gui::UiPx(16));
    IM_CHECK(ctx->ItemExists("**/Overlays"));
    auto drag = [&](ImVec2 delta) {
      const auto center = canvas.RectFull.GetCenter();
      ctx->MouseMoveToPos(center);
      ctx->MouseDown(0);
      ctx->Yield(2);
      ctx->MouseMoveToPos(ImVec2(center.x + delta.x, center.y + delta.y));
      ctx->Yield(2);
      ctx->MouseUp(0);
      ctx->Yield(2);
    };
    drag(ImVec2(40, 0));
    IM_CHECK(runtime.Display().sphere_yaw < 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    const auto yaw = runtime.Display().sphere_yaw;
    drag(ImVec2(-40, 0));
    IM_CHECK(runtime.Display().sphere_yaw > yaw);
    drag(ImVec2(0, 40));
    IM_CHECK(runtime.Display().sphere_pitch > 0);
    const auto pitch = runtime.Display().sphere_pitch;
    drag(ImVec2(0, -40));
    IM_CHECK(runtime.Display().sphere_pitch < pitch);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, initial.node);
    IM_CHECK_EQ(runtime.Revision(), revision);
    ctx->MouseMoveToPos(canvas.RectFull.GetCenter());
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    const auto zoom = runtime.Display().sphere_zoom;
    IM_CHECK(zoom < 1);
    IM_CHECK_EQ(runtime.Display().camera_zoom, crystal.camera_zoom);
    ctx->MouseWheelY(-1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().sphere_zoom > zoom);
    IM_CHECK(std::abs(runtime.Display().sphere_zoom - 1) < 1e-12);
    ctx->MouseMoveToPos(ctx->ItemInfo("**/crystal_orbit").RectFull.GetCenter());
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    IM_CHECK(runtime.Display().camera_zoom < crystal.camera_zoom);
    IM_CHECK(std::abs(runtime.Display().sphere_zoom - 1) < 1e-12);
    drag(ImVec2(35, 25));
    // Keep the reset's first ordinary click off the trajectory. A click on a
    // native node is itself an admitted pick, before the second click resets.
    const auto reset_position = ImVec2(canvas.RectFull.Min.x + gui::UiPx(12), canvas.RectFull.Min.y + gui::UiPx(12));
    ctx->MouseMoveToPos(reset_position);
    ctx->Yield(2);
    ctx->MouseWheelY(1);
    ctx->Yield(2);
    ctx->ItemClick("**/sphere_reset/reset/###command");
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().sphere_yaw, 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, 1);
    IM_CHECK(runtime.Display().camera_zoom < crystal.camera_zoom);
    drag(ImVec2(25, 20));
    ctx->MouseMoveToPos(reset_position);
    ctx->MouseDoubleClick(0);
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Display().sphere_yaw, 0);
    IM_CHECK_EQ(runtime.Display().sphere_pitch, 0);
    IM_CHECK_EQ(runtime.Display().sphere_zoom, 1);
    IM_CHECK_EQ(runtime.Display().camera_yaw, crystal.camera_yaw);
    IM_CHECK_EQ(runtime.Display().camera_pitch, crystal.camera_pitch);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, initial.node);
    IM_CHECK_EQ(runtime.Revision(), revision);

    // Pick two well-separated native front nodes in an independently projected
    // default target frame. Real stationary release must select the second node.
    const auto& curve = runtime.Model().Curves().curves[initial.curve];
    int first = -1, second = -1;
    ImVec2 first_pos{}, second_pos{};
    for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
      double depth = 0;
      const auto position = SpherePosition(ctx, curve.nodes[i].u, depth);
      if (depth > 0.15 && first < 0) {
        first = i;
        first_pos = position;
      } else if (depth > 0.15 && std::hypot(position.x - first_pos.x, position.y - first_pos.y) > gui::UiPx(30)) {
        second = i;
        second_pos = position;
        break;
      }
    }
    IM_CHECK(first >= 0 && second >= 0);
    auto select = views::ModeEdit(Kind::kArcNode, initial.curve);
    select.node = first;
    runtime.Apply(select);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK(SphereCursor(ctx, first_pos));
    const auto profile = ctx->ItemInfo("**/profile_scrub").RectFull;
    ctx->MouseMoveToPos(ImVec2(profile.Min.x + profile.GetWidth() * .75f, profile.GetCenter().y));
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    const auto scrubbed = *runtime.Model().Selection().arc;
    IM_CHECK(scrubbed.node != first);
    double scrub_depth = 0;
    const auto scrub_position =
        SpherePosition(ctx, runtime.Model().Curves().curves[scrubbed.curve].nodes[scrubbed.node].u, scrub_depth);
    IM_CHECK(scrub_depth > 0 && SphereCursor(ctx, scrub_position));
    ctx->MouseMoveToPos(second_pos);
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, second);
    IM_CHECK(SphereCursor(ctx, second_pos));
    IM_CHECK(!SphereCursor(ctx, first_pos));
    IM_CHECK(CaptureInspector(ctx, "inspector_sphere_globe.png"));
    ToggleSphereOverlay(ctx, "trajectory");
    ctx->Yield(2);
    IM_CHECK(!runtime.Display().sphere_trajectory);
    IM_CHECK(!SphereCursor(ctx, second_pos));

    // A polar target and controlled front/back primitives make clipping and
    // layer switches falsifiable without depending on the solver's scene shape.
    auto data = std::make_shared<lumice::presenter::SphereData>();
    data->default_target = data->entry_normal = { 0, 0, 1 };
    data->boundary_status = 0;
    data->corners.push_back({ data->default_target });
    const std::vector<lumice::presenter::SpherePoint> front{ { .3, 0, std::sqrt(.91) }, { 0, .3, std::sqrt(.91) } };
    auto back = front;
    for (auto& p : back) {
      p[2] = -p[2];
    }
    data->contours.push_back({ 1, front });
    lumice::presenter::SphereKink kink;
    kink.arcs.push_back({ front, { 1, 1 }, 0, { -1, -1 } });
    data->kinks.push_back(kink);
    g_inspector.sphere_override = data;
    ctx->Yield(3);
    const auto polar = ctx->ItemInfo("**/sphere_orbit");
    int polar_vertices = 0;
    bool polar_centered = true;
    for (const auto& vertex : polar.Window->DrawList->VtxBuffer) {
      if (vertex.col == views::kComparisonBlue && polar.RectFull.Contains(vertex.pos)) {
        ++polar_vertices;
        polar_centered &= std::abs(vertex.pos.x - polar.RectFull.GetCenter().x) < gui::UiPx(7) &&
                          std::abs(vertex.pos.y - polar.RectFull.GetCenter().y) < gui::UiPx(7);
      }
    }
    IM_CHECK(polar_vertices > 0 && polar_centered);
    const auto gray = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const auto orange = views::kComparisonOrange;
    const int with_contours = SphereInk(ctx, gray);
    IM_CHECK(SphereInk(ctx, orange) > 0);
    ToggleSphereOverlay(ctx, "contours");
    ctx->Yield(2);
    const int without_contours = SphereInk(ctx, gray);
    IM_CHECK(with_contours > without_contours);
    ToggleSphereOverlay(ctx, "tir");
    ctx->Yield(2);
    IM_CHECK_EQ(SphereInk(ctx, orange), 0);
    data = std::make_shared<lumice::presenter::SphereData>(*data);
    data->contours[0].points = back;
    data->kinks[0].arcs[0].points = back;
    g_inspector.sphere_override = data;
    ToggleSphereOverlay(ctx, "contours");
    ToggleSphereOverlay(ctx, "tir");
    ctx->Yield(2);
    IM_CHECK_EQ(SphereInk(ctx, gray), without_contours);
    IM_CHECK_EQ(SphereInk(ctx, orange), 0);
    // Reflecting the back-only primitives to the front adds ink at the same
    // projection; omission of either layer entirely cannot satisfy this control.
    data = std::make_shared<lumice::presenter::SphereData>(*data);
    data->contours[0].points = front;
    data->kinks[0].arcs[0].points = front;
    g_inspector.sphere_override = data;
    ctx->Yield(2);
    IM_CHECK(SphereInk(ctx, gray) > without_contours);
    IM_CHECK(SphereInk(ctx, orange) > 0);
  };

  test = IM_REGISTER_TEST(engine, "path_inspector", "active_member_selector_keeps_profile_sphere_and_crystal_together");
  test->GuiFunc = DrawInspectorProbe;
  test->TestFunc = [](ImGuiTestContext* ctx) {
    StartInspector(ctx);
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto input = fixture::InspectorPrism();
    input.faces = { 4, 1 };
    input.symmetry = 6;
    auto& runtime = *g_inspector.runtime;
    runtime.Open(input);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Curves().members.size(), 2u);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 0);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    const auto first_sphere = runtime.Snapshot().sphere;
    const auto choose = [&](int member) {
      const auto* window = ImGui::FindWindowByName("Inspector test");
      if (!window) {
        return false;
      }
      ctx->ItemClick(ImHashStr("###selector", 0, ImHashStr("active_member", 0, window->ID)));
      ctx->Yield(2);
      const auto* popup = ImGui::FindWindowByName("##Combo_00");
      if (!popup || !popup->Active) {
        return false;
      }
      const auto key = std::to_string(member);
      ctx->ItemClick(ImHashStr("###choice", 0, ImHashStr(key.c_str(), 0, popup->ID)));
      return WaitInspector(ctx);
    };
    IM_CHECK(choose(1));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 1);
    IM_CHECK(runtime.Snapshot().sphere && runtime.Snapshot().sphere != first_sphere);
    IM_CHECK(runtime.Snapshot().selected.expansion.has_value());
    IM_CHECK(runtime.Snapshot().selected.profile.has_value());
    const auto selected = *runtime.Model().Selection().arc;
    IM_CHECK_EQ(runtime.Model().Curves().curves[selected.curve].member_index, 1);
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->curve, selected.curve);
    const views::InspectorFrame frame{ runtime.Model(),   runtime.Input(),  runtime.Snapshot(),
                                       runtime.Display(), runtime.Status(), runtime.Busy() };
    IM_CHECK(views::ActiveMemberFaces(frame) == std::vector<int>({ 4, 2 }));
    IM_CHECK(choose(0));
    IM_CHECK(runtime.Snapshot().sphere == first_sphere);
    IM_CHECK_EQ(runtime.Snapshot().active_member, 0);
  };
  auto* q2 =
      IM_REGISTER_TEST(engine, "path_inspector", "q2_optical_domain_keeps_native_cursor_across_spectral_refresh");
  q2->GuiFunc = DrawInspectorProbe;
  q2->TestFunc = [](ImGuiTestContext* ctx) {
    // User reproduction: Sun 20 degrees, Column, literal 1-3-2-5-1.
    ResetTestState();
    g_inspector = {};
    g_inspector.deterministic_waits = true;
    g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto& runtime = *g_inspector.runtime;
    auto framing_input = fixture::InspectorPrism(true);
    framing_input.shape.height = framing_input.ensemble.height.center = 2;
    framing_input.symmetry = 0;
    framing_input.faces = { 1, 3, 2, 5, 1 };
    framing_input.law.latitude = { 0, 0, 0 };
    framing_input.ensemble.zenith = { 0, 90, 0 };
    runtime.Open(framing_input);
    ctx->Yield(2);
    ctx->SetRef("Inspector test");
    IM_CHECK(WaitInspector(ctx));
    lumice::presenter::NodeSelection strongest{ -1, -1 };
    double power = 0;
    const auto& arcs = runtime.Model().Curves();
    for (int ci = 0; ci < static_cast<int>(arcs.curves.size()); ++ci) {
      const auto& arc = arcs.curves[ci];
      if (arc.kind != LUMICE_ANALYZE_COLLAPSED_2D) {
        continue;
      }
      for (int ni = 0; ni < static_cast<int>(arc.nodes.size()); ++ni) {
        LUMICE_AnalyzeCollapsedSummary summary{};
        if (LUMICE_AnalyzeGetCurveCollapsedSummary(arcs.members[arc.member_index].source.get(), arc.source_curve, ni,
                                                   &summary) == LUMICE_OK &&
            summary.integral > power) {
          strongest = { ci, ni };
          power = summary.integral;
        }
      }
    }
    IM_CHECK(strongest.curve >= 0);
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, strongest.curve, strongest.node));
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    ctx->ItemClick("**/profile_context/fiber/###command");
    ctx->Yield(2);
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    IM_CHECK_EQ(runtime.Model().Curves().curves[runtime.Model().Selection().arc->curve].kind, LUMICE_ANALYZE_SKY_FIBER);
    const auto section = runtime.Snapshot().collapsed;
    IM_CHECK(section && !section->curve.nodes.empty());
    IM_CHECK(section->profile.nodes.front().profile->main.valid);
    IM_CHECK(section->profile.nodes.back().profile->main.valid);
    IM_CHECK(section->curve.nodes.back().arclength - section->curve.nodes.front().arclength <
             2 * 3.14159265358979323846);
    IM_CHECK(ProfileCursor(ctx));
    // Real scrub + lazy spectrum refresh must leave the shared ray/u cursor on that same pose.
    const auto plot = ctx->ItemInfo("**/profile_scrub");
    ctx->MouseMoveToPos(ImVec2(plot.RectFull.Min.x + 0.7f * plot.RectFull.GetWidth(), plot.RectFull.GetCenter().y));
    ctx->MouseDown(0);
    ctx->Yield(2);
    ctx->MouseUp(0);
    IM_CHECK(WaitInspector(ctx));
    const auto cursor = *runtime.Model().Selection().arc;
    IM_CHECK(cursor.node >= 0);
    IM_CHECK(ProfileCursor(ctx));
    const auto q2_node = runtime.Model().Curves().curves[cursor.curve].nodes[cursor.node];
    ctx->ItemClick("**/factors/rgb_tp/rgb_tp/###command");
    IM_CHECK(WaitInspector(ctx));
    ctx->Yield(2);
    const auto refreshed = *runtime.Model().Selection().arc;
    const auto& refreshed_node = runtime.Model().Curves().curves[refreshed.curve].nodes[refreshed.node];
    IM_CHECK(std::equal(q2_node.pose, q2_node.pose + 9, refreshed_node.pose));
    IM_CHECK(std::equal(q2_node.u, q2_node.u + 3, refreshed_node.u));
    IM_CHECK_EQ(runtime.Snapshot().detail_selection->node, refreshed.node);
    IM_CHECK(runtime.Snapshot().selected.expansion && runtime.Snapshot().selected.expansion->ray.status == 0);
  };
  auto* q2_branches = IM_REGISTER_TEST(engine, "path_inspector", "q2_collapsed_column_tilted_so3_branch_selector");
  q2_branches->GuiFunc = DrawInspectorProbe;
  q2_branches->TestFunc = [](ImGuiTestContext* ctx) {
    ResetTestState();
    g_inspector = {};
    g_inspector.deterministic_waits = true;
    g_inspector.runtime = std::make_unique<gui::AnalyzeRuntime>();
    struct Cleanup {
      ~Cleanup() { g_inspector = {}; }
    } cleanup;
    auto& runtime = *g_inspector.runtime;
    ctx->Yield(2);
    ctx->SetRef("Inspector test");
    // Match the spectral display carried into this scene by the cursor-refresh case.
    runtime.Apply({ Kind::kRgb, 0, 0, true });
    // A collapsed Column path can also reach this sky through tilted SO(3) branches.
    auto multi = fixture::InspectorPrism(true);
    multi.faces = { 3, 5, 7, 4 };
    multi.law.latitude = { 0, 0, 0 };
    multi.ensemble.zenith = { 0, 90, 0 };
    runtime.Open(multi);
    IM_CHECK(WaitInspector(ctx));
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, runtime.Model().Selection().arc->curve, 50));
    IM_CHECK(WaitInspector(ctx));
    const auto arc = *runtime.Model().Selection().arc;
    ctx->ItemClick("**/profile_context/fiber/###command");
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK(runtime.Model().Selection().arc.has_value());
    const int selected = runtime.Model().Selection().arc->curve;
    IM_CHECK(runtime.Model().Curves().curves[selected].fiber_membership ==
             lumice::presenter::FiberDomainMembership::kInFamily);
    const auto fiber_plot = ctx->ItemInfo("**/profile_scrub");
    const auto branch =
        ctx->ItemInfo(ImHashStr("###selector", 0, ImHashStr("profile_branch", 0, fiber_plot.Window->ID)));
    IM_CHECK(branch.Window && branch.Window->ClipRect.Contains(branch.RectFull));
    ctx->MouseMoveToPos(branch.RectFull.GetCenter());
    ctx->MouseClick(0);
    InspectorFrame(ctx);
    const auto* popup = ImGui::FindWindowByName("##Combo_00");
    IM_CHECK(popup && popup->Active);
    const auto listed = DrawnAscii(*popup->DrawList, popup->InnerRect);
    IM_CHECK(listed.find("Family(Q^2)") != std::string::npos);
    IM_CHECK(listed.find("Off-familySO(3)") != std::string::npos);
    int off = -1;
    for (const int i : lumice::presenter::InspectorCurveOrder(runtime.Model().Curves().curves)) {
      const auto& curve = runtime.Model().Curves().curves[i];
      if (curve.fiber_membership == lumice::presenter::FiberDomainMembership::kOffFamily &&
          lumice::presenter::InspectorCurveSelectable(curve)) {
        off = i;
        break;
      }
    }
    IM_CHECK(off >= 0);
    const auto choice = ctx->ItemInfo(ImHashStr("###choice", 0, ImHashStr(std::to_string(off).c_str(), 0, popup->ID)));
    IM_CHECK(choice.Window);
    ctx->MouseMoveToPos(choice.RectFull.GetCenter());
    ctx->MouseClick(0);
    IM_CHECK(WaitInspector(ctx));
    InspectorFrame(ctx);
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, off);
    IM_CHECK(InspectorText(ctx).find("Off-family SO(3) Fiber") != std::string::npos);
    IM_CHECK(ctx->ItemInfo("**/factors/geometry/geometry/###command").Window);
    IM_CHECK(CaptureInspector(ctx, "inspector_unified_off_family.png"));
    ctx->ItemClick("**/profile_context/arc/###command");
    IM_CHECK(WaitInspector(ctx));
    IM_CHECK_EQ(runtime.Model().Selection().arc->curve, arc.curve);
    IM_CHECK_EQ(runtime.Model().Selection().arc->node, arc.node);
  };
}
