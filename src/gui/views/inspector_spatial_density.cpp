#include "gui/views/inspector_spatial_density.hpp"

#include "gui/analyze_region_wheel.hpp"
#include "gui/lamp_density_renderer.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "util/object_orbit.hpp"

namespace lumice::gui::views {
namespace {
LampDensityRenderer renderer;
namespace spatial = lamp_scene;
namespace pres = presenter;
void Context(const AnalyzeRuntime& runtime, comp::CanvasRect rect, spatial::Viewport viewport) {
  auto* ink = ImGui::GetWindowDrawList();
  const auto& camera = runtime.density_camera;
  const auto project = [&](spatial::Vec3 p) {
    return pres::ProjectLampDensity(camera, viewport, p, runtime.density_eye);
  };
  const auto screen = [&](spatial::Vec2 p) {
    return Plus(rect.min, { static_cast<float>(p.x), static_cast<float>(p.y) });
  };
  const auto line = [&](spatial::Vec3 a, spatial::Vec3 b, ImU32 color) {
    if (camera.view != pres::LampDensityView::kEye) {
      spatial::Vec2 x, y;
      if (spatial::ProjectSegment(camera.spatial, viewport, a, b, x, y)) {
        ink->AddLine(screen(x), screen(y), color);
      }
    } else {
      const auto x = project(a), y = project(b);
      if (x && y && std::hypot(x->x - y->x, x->y - y->y) < viewport.width * 0.25) {
        ink->AddLine(screen(*x), screen(*y), color);
      }
    }
  };
  const auto label = [&](spatial::Vec3 p, const char* text, ImU32 color) {
    if (const auto q = project(p)) {
      ink->AddCircleFilled(screen(*q), UiPx(3), color);
      ink->AddText(Plus(screen(*q), { UiPx(5), -UiPx(14) }), color, text);
    }
  };
  const auto muted = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const double extent = camera.spatial.vertical_span;
  const auto plane = [&](double z, const char* text) {
    const spatial::Vec3 a{ -extent, -extent, z }, b{ extent, -extent, z }, c{ extent, extent, z },
        d{ -extent, extent, z };
    line(a, b, muted);
    line(b, c, muted);
    line(c, d, muted);
    line(d, a, muted);
    line({ -extent, 0, z }, { extent, 0, z }, muted);
    if (camera.view != pres::LampDensityView::kTop) {
      if (const auto p = project({ camera.spatial.target.x, 0, z })) {
        ink->AddText(screen(*p), muted, text);
      }
    }
  };
  // Coincident references share one label (e.g. the layer starts at ground).
  std::vector<std::pair<double, std::string>> levels;
  const auto add_level = [&](double height, const char* text) {
    if (!std::isfinite(height)) {
      return;
    }
    for (auto& level : levels) {
      if (level.first == height) {
        level.second += std::string(" / ") + text;
        return;
      }
    }
    levels.emplace_back(height, text);
  };
  if (const auto ground = runtime.DensityGround()) {
    add_level(*ground, "ground");
  }
  add_level(runtime.Input().lamp->low, "z_min");
  add_level(runtime.Input().lamp->high, "z_max");
  for (const auto& level : levels) {
    plane(level.first, level.second.c_str());
  }
  const auto& slice = runtime.LampSlice();
  for (const double radius : { slice.lower_m, slice.upper_m }) {
    if (!(radius > 0) || !std::isfinite(radius)) {
      continue;
    }
    for (int circle = 0; circle < 3; ++circle) {
      const auto point = [&](int i) {
        const double t = i * 2 * kInspectorPi / 128;
        const double x = radius * std::cos(t), y = radius * std::sin(t);
        return circle == 0 ? spatial::Vec3{ x, y, 0 } :
               circle == 1 ? spatial::Vec3{ x, 0, y } :
                             spatial::Vec3{ 0, x, y };
      };
      for (int i = 0; i < 128; ++i) {
        line(point(i), point(i + 1), IM_COL32(230, 170, 72, 120));
      }
    }
  }
  const auto sample = runtime.LampSample();
  if (sample && sample->valid && sample->status == LUMICE_LAMP_REPLAY_READY) {
    const spatial::Vec3 source{ sample->source[0], sample->source[1], sample->source[2] };
    const spatial::Vec3 crystal{ sample->crystal_position[0], sample->crystal_position[1],
                                 sample->crystal_position[2] };
    const auto color = IM_COL32(255, 185, 65, 255);
    line(source, crystal, color);
    line(crystal, {}, color);
    label(source, "S", color);
    label(crystal, "X (sample)", color);
  }
  line({}, runtime.DensityLamp(), muted);
  label({}, "O", IM_COL32(105, 181, 246, 255));
  if (!sample || !sample->valid || sample->status != LUMICE_LAMP_REPLAY_READY) {
    label(runtime.DensityLamp(), "L", IM_COL32(255, 221, 135, 255));
  }
  if (camera.view == pres::LampDensityView::kTop) {
    const auto& bounds = *runtime.Input().lamp;
    const auto heights = "z_min " + Number(bounds.low, " m") + " | z_max " + Number(bounds.high, " m");
    ink->AddText(Plus(rect.min, { UiPx(6), UiPx(6) }), muted, heights.c_str());
  }
  if (camera.view == pres::LampDensityView::kEye) {
    ink->AddText(Plus(rect.min, { UiPx(6), UiPx(6) }), muted, "O: observer / main sky projection");
  }
}
}  // namespace
void DestroyInspectorDensityRenderer() {
  renderer.Destroy();
}
void DrawInspectorSpatialDensity(AnalyzeRuntime& runtime, InspectorEdits& edits) {
  using View = pres::LampDensityView;
  ImGui::TextUnformatted("3D Density");
  ImGui::SameLine();
  InfoIcon("density_gestures",
           "Click: pick a real sample. Side/Top: drag to box. 3D: drag to orbit.\n"
           "Right/middle: pan; wheel: zoom; double-click: Fit. Eye follows the main sky.\n"
           "A spatial box persists across views; Clear / Esc removes it. Sample actions are in the crystal toolbar.");
  auto& camera = runtime.density_camera;
  const auto data = runtime.SpatialDensity();
  const auto lamp = runtime.DensityLamp();
  bool fit = false;
  const char* labels[]{ "Side", "Top", "3D", "Eye" };
  const char* keys[]{ "side", "top", "orbit", "eye" };
  std::array<comp::Command, 4> choices{};
  for (int i = 0; i < 4; ++i) {
    choices[i] = {
      keys[i], labels[i], nullptr, true, nullptr, comp::Command::Role::kChoice, static_cast<int>(camera.view) == i
    };
  }
  const auto chosen = ImGui::GetContentRegionAvail().x < UiPx(300) ?
                          comp::DrawSelector("density_camera_select", labels[static_cast<int>(camera.view)],
                                             { choices.data(), choices.size() }, UiPx(60)) :
                          std::optional<int>{};
  std::optional<std::string> command;
  if (ImGui::GetContentRegionAvail().x >= UiPx(300)) {
    command = comp::DrawCommands("density_camera", { choices.data(), choices.size() },
                                 { true, ToolbarGroupButtonWidth({ "Side", "Top", "3D", "Eye" }) });
  }
  if (chosen || command) {
    for (int i = 0; i < 4; ++i) {
      if ((chosen && *chosen == i) || (command && *command == keys[i])) {
        pres::SetLampDensityView(camera, static_cast<View>(i));
        break;
      }
    }
    fit = camera.view != View::kEye;
    runtime.density_press = {};
  }
  ImGui::SameLine();
  if (comp::DrawAction("Fit")) {
    fit = true;
  }
  ImGui::SameLine();
  if (comp::DrawAction("Clear")) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kSpatialClear, 0));
  }
  bool selected_only = runtime.density_selected_only;
  if (Checkbox("Selected only", &selected_only)) {
    runtime.density_selected_only = selected_only;
  }
  ImGui::SameLine();
  ImGui::TextDisabled(selected_only ? "" : "Dim outside");
  ImGui::SameLine();
  bool automatic = runtime.Display().lamp_preview_auto;
  if (Checkbox("Auto", &automatic)) {
    auto edit = ModeEdit(InspectorEdit::Kind::kLampPreviewAuto, 0);
    edit.enabled = automatic;
    edits.push_back(edit);
  }
  comp::ItemTooltip(
      "Fixed uses the whole-path projected peak; Auto uses the selected peak. Linear Y adds before tone mapping.");
  if (!data || data->error != LUMICE_OK || data->status != LUMICE_LAMP_POINT_COMPLETE) {
    if (data) {
      ImGui::TextWrapped("Spatial Density unavailable (point stream status %d, C API error %d).",
                         static_cast<int>(data->status), static_cast<int>(data->error));
    }
    ImGui::TextWrapped("%s", runtime.LampPreviewStatus().c_str());
    return;
  }
  const auto origin = ImGui::GetCursorScreenPos();
  const auto available = ImGui::GetContentRegionAvail();
  const comp::CanvasRect rect{
    origin,
    Plus(origin, { std::max(1.f, available.x),
                   std::max(1.f, available.y - (runtime.LampSlice().planes.empty() ?
                                                    0.f :
                                                    (ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y))) })
  };
  const spatial::Viewport viewport{ Width(rect), Height(rect) };
  if (!camera.fitted || fit) {
    pres::FitLampDensity(camera, viewport, *data, lamp);
  }
  const bool ortho = camera.view == View::kSide || camera.view == View::kTop;
  const comp::InputRoute routes[]{ { "box", rect, ImGuiMouseButton_Left, 0, ortho },
                                   { "orbit", rect, ImGuiMouseButton_Left, 0, camera.view == View::kOrbit },
                                   { "pick", rect, ImGuiMouseButton_Left, 0, camera.view == View::kEye },
                                   { "pan", rect, ImGuiMouseButton_Middle, 0, camera.view != View::kEye },
                                   { "pan", rect, ImGuiMouseButton_Right, 0, camera.view != View::kEye } };
  const auto event = comp::RouteCanvasInput(
      "spatial_density_canvas", rect,
      { { routes, std::size(routes) }, AnalyzeRay3DWheelOwnerId(), "zoom", true, false, "fit", false, "clear" },
      runtime.density_press);
  const auto local = [&](ImVec2 p) { return spatial::Vec2{ p.x - origin.x, p.y - origin.y }; };
  if (event.phase == comp::CanvasPhase::kShortcut && event.action == "fit") {
    pres::FitLampDensity(camera, viewport, *data, lamp);
  }
  if (event.phase == comp::CanvasPhase::kWheel && camera.view != View::kEye) {
    spatial::Zoom(camera.spatial, viewport, local(event.position), std::pow(1.2, event.wheel));
  }
  if (event.phase == comp::CanvasPhase::kHeld) {
    if (event.action == "orbit") {
      const auto delta = object_orbit::PixelDrag(event.delta.x, event.delta.y, UiPx(1));
      spatial::Orbit(camera.spatial, { delta.yaw, delta.pitch });
    } else if (event.action == "pan") {
      spatial::Pan(camera.spatial, viewport, { event.delta.x, event.delta.y });
    }
  }
  if (event.phase == comp::CanvasPhase::kRelease && event.action == "box" && runtime.density_press.moved) {
    auto edit = ModeEdit(InspectorEdit::Kind::kSpatialBox, 0);
    edit.planes =
        pres::LampDensityBoxPlanes(camera, viewport, local(runtime.density_press.origin), local(event.position));
    if (!edit.planes.empty()) {
      edits.push_back(std::move(edit));
    }
  }
  if (event.phase == comp::CanvasPhase::kRelease && event.stationary_release &&
      (event.action == "box" || event.action == "orbit" || event.action == "pick")) {
    if (const auto picked = pres::PickLampDensity(*data, runtime.LampSlice(), camera, viewport, runtime.density_eye,
                                                  local(event.position), UiPx(10))) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kLampPickEvent, static_cast<int>(*picked)));
    }
  }
  if (event.phase == comp::CanvasPhase::kShortcut && event.action == "clear") {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kSpatialClear, 0));
  }
  std::vector<LampDensityVertex> points;
  points.reserve(data->points.size());
  const float diameter = UiPx(7);
  for (const auto& point : data->points) {
    if (point.y <= 0 || data->maximum_y <= 0) {
      continue;
    }
    if (const auto p = pres::ProjectLampDensity(camera, viewport, point.position, runtime.density_eye, diameter / 2)) {
      points.push_back({ static_cast<float>(p->x * 2 / viewport.width - 1),
                         static_cast<float>(1 - p->y * 2 / viewport.height),
                         static_cast<float>(point.y / data->maximum_y),
                         pres::LampPointSelected(point, runtime.LampSlice()) ? 1.f : 0.f });
    }
  }
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  if (renderer.Render(static_cast<int>(viewport.width), static_cast<int>(viewport.height), points, diameter,
                      runtime.density_selected_only, runtime.Display().lamp_preview_auto)) {
    ink->AddImage(static_cast<ImTextureID>(renderer.Texture()), rect.min, rect.max, { 0, 1 }, { 1, 0 });
  } else {
    ink->AddText(rect.min, ImGui::GetColorU32(ImGuiCol_Text), "Density render target unavailable");
  }
  Context(runtime, rect, viewport);
  if (event.action == "box" && runtime.density_press.moved && event.phase == comp::CanvasPhase::kHeld) {
    const auto a = runtime.density_press.origin, b = event.position;
    const ImVec2 low{ std::min(a.x, b.x), std::min(a.y, b.y) }, high{ std::max(a.x, b.x), std::max(a.y, b.y) };
    ink->AddRectFilled(low, high, IM_COL32(255, 185, 65, 30));
    ink->AddRect(low, high, IM_COL32(255, 185, 65, 255));
  }
  const auto& planes = runtime.LampSlice().planes;
  if (ortho && planes.size() == 4) {
    const auto basis = spatial::CameraFrame(camera.spatial);
    const spatial::Vec3 right{ planes[0].normal[0], planes[0].normal[1], planes[0].normal[2] };
    const spatial::Vec3 up{ planes[2].normal[0], planes[2].normal[1], planes[2].normal[2] };
    if (spatial::Dot(right, basis.right) > .999 && spatial::Dot(up, basis.up) > .999) {
      const auto a = spatial::Project(camera.spatial, viewport, right * (-planes[1].offset) + up * planes[2].offset);
      const auto b = spatial::Project(camera.spatial, viewport, right * planes[0].offset + up * (-planes[3].offset));
      ink->AddRect(Plus(rect.min, { static_cast<float>(a.x), static_cast<float>(a.y) }),
                   Plus(rect.min, { static_cast<float>(b.x), static_cast<float>(b.y) }), IM_COL32(255, 185, 65, 255));
    }
  }
  ink->PopClipRect();
  ReserveCanvas(rect);
  if (!runtime.LampSlice().planes.empty()) {
    const std::string label = std::string("Spatial box (") + pres::LampDensityBoxView(runtime.LampSlice().planes) + ")";
    const auto full = label + " | Clear / Esc";
    ImGui::TextDisabled(
        "%s", (ImGui::CalcTextSize(full.c_str()).x <= ImGui::GetContentRegionAvail().x ? full : label).c_str());
    comp::ItemTooltip("The box persists across camera views. Clear / Esc removes it.");
  }
}
}  // namespace lumice::gui::views
