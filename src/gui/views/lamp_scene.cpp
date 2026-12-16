#include "gui/views/lamp_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "gui/analyze_region_wheel.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/gui_state.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"

namespace lumice::gui::views {
namespace ls = lamp_scene;
namespace comp = components;
namespace {
LampSceneView session;
const char* Name(ls::Object object) {
  switch (object) {
    case ls::Object::kLamp:
      return "Lamp position";
    case ls::Object::kLampX:
      return "Ground distance";
    case ls::Object::kLampHeight:
      return "Lamp height";
    case ls::Object::kEye:
      return "Eye height";
    case ls::Object::kBeamAxis:
      return "Beam direction";
    case ls::Object::kBeamWidth:
      return "Beam half angle";
    case ls::Object::kLayerLower:
      return "Lower layer";
    case ls::Object::kLayerUpper:
      return "Upper layer";
    case ls::Object::kRange:
      return "Range";
    default:
      return "Scene camera";
  }
}
ImU32 Color(ls::Object object, float alpha = 1) {
  const ImVec4 color =
      object == ls::Object::kLamp || object == ls::Object::kLampX || object == ls::Object::kLampHeight ||
              object == ls::Object::kBeamAxis || object == ls::Object::kBeamWidth ?
          ImVec4(0.95f, 0.77f, 0.39f, alpha) :
      object == ls::Object::kLayerLower || object == ls::Object::kLayerUpper ? ImVec4(0.49f, 0.70f, 0.88f, alpha) :
                                                                               ImVec4(0.70f, 0.76f, 0.79f, alpha);
  return ImGui::GetColorU32(color);
}
ls::Viewport Viewport() {
  return { session.canvas.max.x - session.canvas.min.x, session.canvas.max.y - session.canvas.min.y };
}
ls::Vec2 Local(ImVec2 p) {
  return { p.x - session.canvas.min.x, p.y - session.canvas.min.y };
}
ImVec2 Screen(ls::Vec3 p) {
  const auto q = ls::Project(session.camera, Viewport(), p);
  return { session.canvas.min.x + static_cast<float>(q.x), session.canvas.min.y + static_cast<float>(q.y) };
}
bool Highlight(ls::Object object) {
  const auto matches = [&](ls::Object hit) {
    return hit == object ||
           (object == ls::Object::kLamp && (hit == ls::Object::kLampX || hit == ls::Object::kLampHeight));
  };
  return matches(session.hover) || matches(session.target) || matches(session.field_hover);
}
void Cancel(GuiState& state) {
  if (session.original)
    state.lamp = *session.original;
  session.original.reset();
  session.drag = {};
  session.target = ls::Object::kNone;
  session.press.action.clear();
  session.press.suppressed = true;
}
void Apply(GuiState& state, const ls::Edit& edit) {
  const auto coordinate = [&](const std::optional<double>& value, LampCoordinate axis) {
    if (value)
      EditLampCoordinate(state.lamp, axis, *value);
  };
  coordinate(edit.lamp_x, LampCoordinate::kGroundDistance);
  coordinate(edit.lamp_height, LampCoordinate::kHeight);
  coordinate(edit.eye_height, LampCoordinate::kEyeHeight);
  coordinate(edit.layer_lower, LampCoordinate::kLowerHeight);
  coordinate(edit.layer_upper, LampCoordinate::kUpperHeight);
  const auto scalar = [&](const char* key, const std::optional<double>& value) {
    if (value && std::isfinite(*value))
      FindFieldSchema(key)->EditFloat(state, static_cast<float>(*value));
  };
  scalar("lamp.range", edit.range);
  scalar("lamp.beam_half_angle", edit.half_angle);
  if (!state.lamp.aim_at_observer) {
    scalar("lamp.beam_tilt", edit.tilt);
    scalar("lamp.beam_azimuth", edit.azimuth);
  }
}
void Parameters(GuiState& state) {
  session.field_hover = ls::Object::kNone;
  const auto scalar = [&](const char* key, ls::Object object) {
    const auto start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const auto* field = FindFieldSchema(key);
    if (auto edit = comp::DrawScalar(key, comp::BindField(key, state), field->ReadFloat(state),
                                     { comp::LabelPlacement::kAbove }))
      field->EditFloat(state, *edit);
    if (comp::CanvasHover())
      session.field_hover = object;
    if (object != ls::Object::kNone && Highlight(object)) {
      const auto end = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRect(start, ImVec2(start.x + width, end.y - ImGui::GetStyle().ItemSpacing.y),
                                          Color(object, 0.7f), UiPx(2));
    }
  };
  const auto check = [&](const char* key) {
    const auto* field = FindFieldSchema(key);
    if (auto edit = comp::DrawBoolField(key, comp::BindField(key, state), *field->bool_slot(state),
                                        { comp::LabelPlacement::kLeading })) {
      field->EditBool(state, *edit);
    }
  };
  comp::DrawSectionHeading("Lamp & observer");
  if (LampSceneCoordinates() == LampCoordinateMode::kGround) {
    scalar("lamp.ground_distance", ls::Object::kLampX);
    scalar("lamp.height", ls::Object::kLampHeight);
    ImGui::TextDisabled("Eye distance %.7g m / altitude %.7g deg", state.lamp.distance, state.lamp.altitude);
  } else {
    scalar("lamp.distance", ls::Object::kLamp);
    scalar("lamp.altitude", ls::Object::kLamp);
    const auto g = ReadLampGroundCoordinates(state.lamp);
    ImGui::TextDisabled("Ground distance %.7g m / height %.7g m", g.distance, g.height);
  }
  scalar("lamp.eye_height", ls::Object::kEye);
  scalar("lamp.radius", ls::Object::kLamp);
  const double diameter = state.lamp.distance > state.lamp.radius ?
                              2 * std::asin(state.lamp.radius / state.lamp.distance) * 180 / 3.14159265358979323846 :
                              0;
  if (state.lamp.distance > state.lamp.radius)
    ImGui::TextDisabled("Apparent diameter %.5g deg", diameter);
  else
    ImGui::TextWrapped("Invalid: eye distance must exceed radius. Values kept; Run will reject this scene.");
  comp::DrawSectionHeading("Light beam");
  check("lamp.beam_enabled");
  if (!state.lamp.beam_enabled)
    ImGui::TextDisabled("Omnidirectional");
  check("lamp.aim_at_observer");
  scalar("lamp.beam_half_angle", ls::Object::kBeamWidth);
  scalar("lamp.beam_tilt", ls::Object::kBeamAxis);
  scalar("lamp.beam_azimuth", ls::Object::kBeamAxis);
  const bool direction = !state.lamp.aim_at_observer;
  const comp::Command presets[]{
    { "down", "Down 90", nullptr, direction, "Turn off Aim at observer to set a fixed direction." },
    { "street", "Street 70", nullptr, direction, "Turn off Aim at observer to set a fixed direction." },
    { "up", "Up 90", nullptr, direction, "Turn off Aim at observer to set a fixed direction." },
    { "spot", "Spot 20" }
  };
  comp::CommandLayout layout;
  layout.columns = 2;
  if (auto preset = comp::DrawCommands("beam_presets", { presets, 4 }, layout)) {
    state.lamp.beam_enabled = true;
    if (*preset == "spot")
      state.lamp.beam_half_angle = 20;
    else {
      state.lamp.beam_half_angle = *preset == "street" ? 70 : 90;
      state.lamp.beam_tilt = *preset == "up" ? 180 : 0;
      state.lamp.beam_azimuth = 0;
    }
  }
  comp::DrawSectionHeading("Crystal layer & atmosphere");
  check("lamp.has_z_min");
  scalar("lamp.z_min", ls::Object::kLayerLower);
  check("lamp.has_z_max");
  scalar("lamp.z_max", ls::Object::kLayerUpper);
  scalar("lamp.range", ls::Object::kRange);
  scalar("lamp.extinction_per_km", ls::Object::kNone);
  ImGui::TextWrapped("%s", LampSceneSummary(state.lamp).c_str());
  InfoIconLine(
      "lamp_scene_physics",
      "All lengths are meters; heights are above ground. Tilt: 0 down, 180 up. Local azimuth: 0 toward observer, "
      "+90 toward +y. Range 0 is unlimited. Radius 0 is a point source. Slider tracks cover common values; "
      "exact inputs accept the full physical domain. Ground, pole, shade and display clipping never block light. "
      "Lamp uses the first scattering layer only and cannot use Analyze.");
}
void CanvasInput(GuiState& state, const ls::Scene& scene) {
  ls::Object pressed = ls::Object::kNone;
  const auto pick = [&](ImVec2 p) {
    return ls::Pick(scene, session.camera, Viewport(), Local(p), UiPx(9),
                    state.lamp.aim_at_observer ? ls::Object::kBeamAxis : ls::Object::kNone);
  };
  const auto hit = [&](ImVec2 p) {
    pressed = pick(p);
    return pressed != ls::Object::kNone;
  };
  const auto blank = [&](ImVec2 p) { return pick(p) == ls::Object::kNone; };
  const auto rect = session.canvas;
  const comp::InputRoute routes[]{
    { "pan_middle", rect, ImGuiMouseButton_Middle, ImGuiMod_Shift },
    { "orbit_middle", rect, ImGuiMouseButton_Middle },
    { "pan_right", rect, ImGuiMouseButton_Right },
    { "locked_drag", rect, ImGuiMouseButton_Left, ImGuiMod_Shift, true, comp::RouteKind::kOther, nullptr, hit },
    { "drag", rect, ImGuiMouseButton_Left, 0, true, comp::RouteKind::kOther, nullptr, hit },
    { "pan_left", rect, ImGuiMouseButton_Left, ImGuiMod_Shift, true, comp::RouteKind::kOther, nullptr, blank },
    { "orbit", rect, ImGuiMouseButton_Left, 0, true, comp::RouteKind::kOther, nullptr, blank }
  };
  // Stable owner identity; the shared component performs wheel arbitration and samples framework input.
  const auto event = comp::RouteCanvasInput(
      "lamp_canvas", rect, { { routes, 7 }, LampSceneWheelOwnerId(), "zoom", true, false, "fit", true }, session.press);
  const auto hover = comp::CanvasHover();
  session.hover = hover ? pick(*hover) : ls::Object::kNone;
  if (event.phase == comp::CanvasPhase::kPress) {
    if (event.action == "drag" || event.action == "locked_drag") {
      if (session.drag.Begin(
              scene, session.camera, Viewport(), pressed, Local(event.position),
              event.action == "locked_drag" ? ls::DragConstraint::kDominant : ls::DragConstraint::kFree)) {
        session.original = state.lamp;
        session.target = pressed;
      }
    } else if (event.action == "orbit" && event.double_click) {
      ls::Reset(session.camera, Viewport(), ls::BuildGeometry(scene));
      session.press.action.clear();
      session.press.suppressed = true;
    }
  } else if (event.phase == comp::CanvasPhase::kHeld) {
    if (session.drag.Active())
      Apply(state, session.drag.Move(Local(event.position)));
    else if (event.action == "orbit" || event.action == "orbit_middle")
      ls::Orbit(session.camera, { event.delta.x / UiPx(3), event.delta.y / UiPx(3) });
    else
      ls::Pan(session.camera, Viewport(), { event.delta.x, event.delta.y });
  } else if (event.phase == comp::CanvasPhase::kRelease) {
    if (session.drag.Active())
      Apply(state, session.drag.End(Local(event.position)));
    session.original.reset();
    session.target = ls::Object::kNone;
  } else if (event.phase == comp::CanvasPhase::kCancel) {
    Cancel(state);
  } else if (event.phase == comp::CanvasPhase::kWheel) {
    ls::Zoom(session.camera, Viewport(), Local(event.position), std::pow(1.2, event.wheel));
  } else if (event.phase == comp::CanvasPhase::kShortcut) {
    ls::Fit(session.camera, Viewport(), ls::BuildGeometry(scene));
  }
}
void Paint(const ls::Scene& scene, bool following) {
  const auto geometry = ls::BuildGeometry(scene);
  auto* ink = ImGui::GetWindowDrawList();
  const auto rect = session.canvas;
  ink->AddRectFilled(rect.min, rect.max, ImGui::GetColorU32(ImGuiCol_FrameBg, 0.4f), UiPx(3));
  ink->PushClipRect(rect.min, rect.max, true);
  const auto line = [&](ls::Vec3 a, ls::Vec3 b, ImU32 color, float width = 1) {
    ink->AddLine(Screen(a), Screen(b), color, UiPx(width));
  };
  if (session.grid && geometry.valid) {
    const double extent = geometry.display_extent;
    for (int i = -5; i <= 5; ++i) {
      const double t = i * extent / 5;
      line({ -extent, t, 0 }, { extent, t, 0 }, Color(ls::Object::kGround, 0.12f));
      line({ t, -extent, 0 }, { t, extent, 0 }, Color(ls::Object::kGround, 0.12f));
    }
  }
  for (const auto& stroke : geometry.strokes) {
    if (stroke.object == ls::Object::kGround && !session.grid)
      continue;
    const bool beam = stroke.object == ls::Object::kBeamAxis || stroke.object == ls::Object::kBeamWidth;
    const float alpha = stroke.object == ls::Object::kGround ? 0.25f : beam ? 0.5f : 0.6f;
    const auto color = Color(stroke.object, Highlight(stroke.object) ? 1 : alpha);
    for (size_t i = 1; i < stroke.points.size(); ++i) {
      const auto a = Screen(stroke.points[i - 1]), b = Screen(stroke.points[i]);
      if (!stroke.inside_layer || !stroke.inside_range)
        comp::DrawDashedCanvasLine(rect, a, b, Color(stroke.object, 0.22f), UiPx(1), ink);
      else
        ink->AddLine(a, b, color, UiPx(Highlight(stroke.object) ? 2 : 1));
      if (stroke.object == ls::Object::kBeamWidth && stroke.part == 0)
        ink->AddTriangleFilled(Screen(ls::Lamp(scene)), a, b, Color(ls::Object::kBeamWidth, 0.025f));
    }
  }
  auto handles = ls::Handles(scene, session.camera, Viewport());
  if (session.camera.view == ls::View::kTop)
    handles.push_back({ ls::Object::kEye, ls::Eye(scene), "m" });
  for (const auto& h : handles) {
    if (h.object == ls::Object::kBeamAxis && following)
      continue;
    if (h.object == ls::Object::kLampX || h.object == ls::Object::kLampHeight) {
      if (!Highlight(ls::Object::kLamp) && !Highlight(h.object))
        continue;
      line(ls::Lamp(scene), h.position, Color(h.object, 0.85f), 1.5f);
    }
    const auto p = Screen(h.position);
    const bool lit = Highlight(h.object);
    const float radius = h.object == ls::Object::kLamp ?
                             std::max(UiPx(5), static_cast<float>(scene.lamp_radius * Viewport().height /
                                                                  session.camera.vertical_span)) :
                             UiPx(lit ? 5 : 3.5f);
    ink->AddCircleFilled(p, radius, Color(h.object, lit ? 1 : 0.8f));
    if (lit)
      ink->AddCircle(p, radius + UiPx(4), Color(h.object, 0.7f), 0, UiPx(1.5f));
    if (h.object == ls::Object::kEye) {
      // Schematic shoulders/body; the marked eye is exactly at the physical eye height.
      ink->AddCircle({ p.x, p.y + UiPx(2) }, UiPx(6), Color(h.object));
      ink->AddLine({ p.x, p.y + UiPx(8) }, { p.x, p.y + UiPx(25) }, Color(h.object), UiPx(1.5f));
      ink->AddLine({ p.x - UiPx(8), p.y + UiPx(13) }, { p.x + UiPx(8), p.y + UiPx(13) }, Color(h.object), UiPx(1.5f));
    }
  }
  // Labels are passive layout, never pick targets. Keep crowded scenes legible without moving geometry.
  std::vector<comp::CanvasRect> labels;
  const auto label = [&](ls::Vec3 world, const char* text, ls::Object object) {
    const auto point = Screen(world);
    const auto size = ImGui::CalcTextSize(text);
    for (int row = 0; row < 4; ++row) {
      const ImVec2 p{ point.x + UiPx(9), point.y - UiPx(18) - row * (size.y + UiPx(3)) };
      const comp::CanvasRect box{ p, { p.x + size.x, p.y + size.y } };
      if (box.min.x < rect.min.x || box.min.y < rect.min.y || box.max.x > rect.max.x || box.max.y > rect.max.y ||
          std::any_of(labels.begin(), labels.end(), [&](const auto& other) {
            return box.min.x < other.max.x + UiPx(3) && box.max.x + UiPx(3) > other.min.x &&
                   box.min.y < other.max.y + UiPx(3) && box.max.y + UiPx(3) > other.min.y;
          }))
        continue;
      ink->AddText(p, Color(object, 0.9f), text);
      labels.push_back(box);
      break;
    }
  };
  for (const auto& anchor : geometry.anchors) {
    if (following && anchor.object == ls::Object::kBeamAxis)
      continue;
    label(anchor.position, anchor.label, anchor.object);
  }
  label({ 0, 0, 0 }, "Ground  z = 0", ls::Object::kGround);
  const auto frame = ls::CameraFrame(session.camera);
  const ImVec2 compass{ rect.min.x + UiPx(36), rect.min.y + UiPx(40) };
  const ls::Vec3 axes[]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
  const char* names[]{ "x", "y", "z" };
  for (int i = 0; i < 3; ++i) {
    const ImVec2 tip{ compass.x + static_cast<float>(ls::Dot(axes[i], frame.right)) * UiPx(22),
                      compass.y - static_cast<float>(ls::Dot(axes[i], frame.up)) * UiPx(22) };
    ink->AddLine(compass, tip, Color(ls::Object::kGround, 0.6f));
    ink->AddText(tip, Color(ls::Object::kGround, 0.7f), names[i]);
  }
  ink->AddText({ rect.min.x + UiPx(12), rect.max.y - UiPx(24) }, Color(ls::Object::kGround, 0.6f),
               "Meters / orthographic / schematic handles");
  ink->PopClipRect();
}
}  // namespace
LampSceneView& LampSceneSession() {
  return session;
}
void OpenLampScene() {
  session.open = true;
  session.focus = true;
}
void ResetLampScene() {
  session = {};
}
ls::Scene LampSceneSnapshot(const LampConfig& l) {
  const auto g = ReadLampGroundCoordinates(l);
  return { g.eye_height,
           g.distance,
           g.height,
           l.radius,
           l.has_z_min ? std::optional<double>(g.lower_height) : std::nullopt,
           l.has_z_max ? std::optional<double>(g.upper_height) : std::nullopt,
           l.range,
           l.beam_enabled,
           l.beam_tilt,
           l.beam_azimuth,
           l.beam_half_angle };
}
std::string LampSceneSummary(const LampConfig& l) {
  const auto g = ReadLampGroundCoordinates(l);
  char text[256], lower[32], upper[32], range[40], beam[40];
  std::snprintf(lower, sizeof(lower), "%.5g m", g.lower_height);
  std::snprintf(upper, sizeof(upper), "%.5g m", g.upper_height);
  std::snprintf(range, sizeof(range), "%.5g m", l.range);
  std::snprintf(beam, sizeof(beam), "Cone %.4g deg%s", l.beam_half_angle, l.aim_at_observer ? " / follow eye" : "");
  std::snprintf(text, sizeof(text), "%s\nLayer %s to %s above ground / range %s%s",
                l.beam_enabled ? beam : "Omnidirectional", l.has_z_min ? lower : "unbounded below",
                l.has_z_max ? upper : "unbounded above", l.range == 0 ? "Unlimited" : range,
                l.has_z_min && l.has_z_max && l.z_min > l.z_max ? " / Invalid layer order" : "");
  return text;
}
void RenderLampScene(GuiState& state) {
  if (!state.use_lamp || !session.open) {
    if (session.original)
      Cancel(state);
    if (!state.use_lamp)
      session.open = false;
    session.hover = session.field_hover = ls::Object::kNone;
    return;
  }
  comp::WindowSpec spec;
  spec.default_size = { 1120, 700 };
  spec.min_size = { 720, 400 };
  spec.focus = session.focus;
  session.focus = false;
  const bool visible =
      comp::DrawFloatingWindow("lamp_scene", "Lamp Scene (3D)", &session.open, spec, session.window, [&] {
        using Role = comp::Command::Role;
        const auto view = session.camera.view;
        const comp::Command commands[]{
          { "3d", "3D", nullptr, true, nullptr, Role::kChoice, view == ls::View::kOblique },
          { "side", "Side", nullptr, true, nullptr, Role::kChoice, view == ls::View::kSide },
          { "top", "Top", nullptr, true, nullptr, Role::kChoice, view == ls::View::kTop },
          { "fit", "Fit" },
          { "grid", "Grid", nullptr, true, nullptr, Role::kToggle, session.grid }
        };
        if (auto command = comp::DrawCommands("scene_view", { commands, 5 })) {
          if (session.original)
            Cancel(state);
          if (*command == "grid")
            session.grid = !session.grid;
          else if (*command == "fit")
            session.fitted = false;
          else
            ls::SetView(session.camera, *command == "side" ? ls::View::kSide :
                                        *command == "top"  ? ls::View::kTop :
                                                             ls::View::kOblique);
        }
        InfoIcon(
            "lamp_scene_gestures",
            "Drag lamp: position; Shift-drag lamp: lock dominant axis; drag a handle: its named value. "
            "Drag blank / middle drag: orbit. Right drag / Shift-middle / Shift-drag blank: pan. Wheel: zoom at "
            "cursor. "
            "Double-click blank: reset. F over canvas: fit. Esc: cancel current drag, not close. "
            "Top hides height handles; singular views edit only observable coordinates. Close keeps edits and camera.");
        const auto available = ImGui::GetContentRegionAvail();
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float parameter_width = std::max(UiPx(310), available.x / 3);
        const float height = std::max(UiPx(180), available.y - ImGui::GetTextLineHeight() - UiPx(8));
        const float canvas_width = std::max(UiPx(180), available.x - parameter_width - gap);
        const auto start = ImGui::GetCursorScreenPos();
        session.canvas = { start, { start.x + canvas_width, start.y + height } };
        const auto scene = LampSceneSnapshot(state.lamp);
        if (!session.fitted) {
          ls::Fit(session.camera, Viewport(), ls::BuildGeometry(scene));
          session.fitted = true;
        }
        CanvasInput(state, scene);
        // Parameters are submitted before paint so field hover can highlight canvas ink in this frame.
        ImGui::Dummy({ canvas_width, height });
        ImGui::SameLine();
        if (ImGui::BeginChild("lamp_parameters", { parameter_width, height }))
          Parameters(state);
        ImGui::EndChild();
        Paint(LampSceneSnapshot(state.lamp), state.lamp.aim_at_observer);
        const auto target = session.target != ls::Object::kNone ? session.target : session.hover;
        if (target != ls::Object::kNone) {
          const auto g = ReadLampGroundCoordinates(state.lamp);
          ImGui::Text("%s / X %.4g m / H %.4g m / E %.4g m / Esc: cancel", Name(target), g.distance, g.height,
                      g.eye_height);
        } else
          ImGui::TextUnformatted("Drag objects to edit / blank to orbit / right-drag to pan / wheel to zoom");
      });
  if ((!visible || !session.open) && session.original)
    Cancel(state);
}
}  // namespace lumice::gui::views
