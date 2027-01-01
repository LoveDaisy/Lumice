#include "gui/views/lamp_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "gui/analyze_region_wheel.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/components/frame_compass.hpp"
#include "gui/components/object_orbit.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/gui_state.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"
#include "util/compact_number.hpp"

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
std::string Readout(const LampConfig& lamp, ls::Object object) {
  const auto g = ReadLampGroundCoordinates(lamp);
  const auto value = [](double v, const char* unit) { return FormatCompactNumber(v) + unit; };
  switch (object) {
    case ls::Object::kLamp:
      return "X " + value(g.distance, " m") + " / H " + value(g.height, " m");
    case ls::Object::kLampX:
      return value(g.distance, " m");
    case ls::Object::kLampHeight:
      return value(g.height, " m");
    case ls::Object::kEye:
      return value(g.eye_height, " m above ground");
    case ls::Object::kLayerLower:
      return value(g.lower_height, " m above ground");
    case ls::Object::kLayerUpper:
      return value(g.upper_height, " m above ground");
    case ls::Object::kRange:
      return lamp.range == 0 ? "Unlimited" : value(lamp.range, " m from eye");
    case ls::Object::kBeamAxis:
      return "Tilt " + value(lamp.beam_tilt, " deg") + " / Azimuth " + value(lamp.beam_azimuth, " deg");
    case ls::Object::kBeamWidth:
      return value(lamp.beam_half_angle, " deg");
    default:
      return {};
  }
}
std::string HandleHelp(ls::Object object) {
  const char* key = object == ls::Object::kLampX      ? "lamp.ground_distance" :
                    object == ls::Object::kLampHeight ? "lamp.height" :
                    object == ls::Object::kEye        ? "lamp.eye_height" :
                    object == ls::Object::kLayerLower ? "lamp.z_min" :
                    object == ls::Object::kLayerUpper ? "lamp.z_max" :
                    object == ls::Object::kRange      ? "lamp.range" :
                    object == ls::Object::kBeamAxis   ? "lamp.beam_tilt" :
                    object == ls::Object::kBeamWidth  ? "lamp.beam_half_angle" :
                                                        nullptr;
  std::string help = object == ls::Object::kLamp ?
                         "Drag to move the lamp along observable axes. Shift-drag locks the dominant available axis. " :
                         "Drag this named handle to edit only its value. ";
  if (key) {
    const auto* field = FindFieldSchema(key);
    if (field && field->help)
      help += field->help;
  }
  help +=
      " Separate dots and their leader lines distinguish overlapping objects; grab the named dot. Esc restores the "
      "press values.";
  if (session.camera.view == ls::View::kTop)
    help += " Top hides height handles; beam-axis drags preserve tilt and change only azimuth.";
  return help;
}
ImU32 Color(ls::Object object, float alpha = 1) {
  const ImVec4 color =
      object == ls::Object::kLamp || object == ls::Object::kLampRadius || object == ls::Object::kLampX ||
              object == ls::Object::kLampHeight || object == ls::Object::kBeamAxis || object == ls::Object::kBeamWidth ?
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
ImVec2 CanvasPoint(ls::Vec2 p) {
  return { session.canvas.min.x + static_cast<float>(p.x), session.canvas.min.y + static_cast<float>(p.y) };
}
ImVec2 Screen(ls::Vec3 p) {
  return CanvasPoint(ls::Project(session.camera, Viewport(), p));
}
bool Highlight(ls::Object object) {
  const auto matches = [&](ls::Object hit) {
    return hit == object ||
           (object == ls::Object::kLamp &&
            (hit == ls::Object::kLampX || hit == ls::Object::kLampHeight || hit == ls::Object::kLampRadius));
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
    if (auto edit = comp::DrawScalar(key, comp::BindField(key, state), field->ReadFloat(state))) {
      field->EditFloat(state, *edit);
      comp::AcknowledgeScalarEdit(key, field->ReadFloat(state));
    }
    if (comp::CanvasHover() && !session.drag.Active())
      session.field_hover = object;
    if (object != ls::Object::kNone && Highlight(object)) {
      const auto end = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRect(start, ImVec2(start.x + width, end.y - ImGui::GetStyle().ItemSpacing.y),
                                          Color(object, 0.7f), UiPx(2));
    }
  };
  const auto check = [&](const char* key) {
    const auto* field = FindFieldSchema(key);
    if (auto edit = comp::DrawBoolField(key, comp::BindField(key, state), *field->bool_slot(state))) {
      field->EditBool(state, *edit);
    }
  };
  comp::DrawSectionHeading("Lamp & observer", "lamp_coordinates", kLampCoordinatesHelp);
  DrawLampPositionChoice(LampEditor::kScene);
  if (LampSceneCoordinates() == LampCoordinateMode::kGround) {
    scalar("lamp.ground_distance", ls::Object::kLampX);
    scalar("lamp.height", ls::Object::kLampHeight);
    const comp::ControlColors secondary{ ImGuiCol_Text, comp::ControlColor(ImGuiCol_TextDisabled) };
    ImGui::TextWrapped("Eye distance %s m / altitude %s deg", FormatCompactNumber(state.lamp.distance).c_str(),
                       FormatCompactNumber(state.lamp.altitude).c_str());
  } else {
    scalar("lamp.distance", ls::Object::kLamp);
    scalar("lamp.altitude", ls::Object::kLamp);
    const auto g = ReadLampGroundCoordinates(state.lamp);
    const comp::ControlColors secondary{ ImGuiCol_Text, comp::ControlColor(ImGuiCol_TextDisabled) };
    ImGui::TextWrapped("Ground distance %s m / height %s m", FormatCompactNumber(g.distance).c_str(),
                       FormatCompactNumber(g.height).c_str());
  }
  scalar("lamp.eye_height", ls::Object::kEye);
  scalar("lamp.radius", ls::Object::kLampRadius);
  const double diameter = state.lamp.distance > state.lamp.radius ?
                              2 * std::asin(state.lamp.radius / state.lamp.distance) * 180 / 3.14159265358979323846 :
                              0;
  if (state.lamp.distance > state.lamp.radius) {
    const comp::ControlColors secondary{ ImGuiCol_Text, comp::ControlColor(ImGuiCol_TextDisabled) };
    ImGui::TextWrapped("Apparent diameter %s deg", FormatCompactNumber(diameter).c_str());
  } else {
    const comp::ControlColors warning{ ImGuiCol_Text, WarningTextColor() };
    ImGui::TextWrapped("Invalid: eye distance must exceed radius. Values kept; Run will reject this scene.");
  }
  comp::DrawSectionHeading(
      "Light beam", "lamp_beam",
      "Tilt: 0 down, 180 up. Local azimuth: 0 toward observer, +90 toward +y. "
      "Aim at observer updates effective angles as lamp/eye move. Explicitly cancelling follow replaces "
      "the direction with vertical down, not the last fixed axis. Width and position are kept. Omni, source "
      "switching and loading do not cancel the stored follow choice. JSON exports effective fixed angles.");
  check("lamp.beam_enabled");
  check("lamp.aim_at_observer");
  scalar("lamp.beam_half_angle", ls::Object::kBeamWidth);
  scalar("lamp.beam_tilt", ls::Object::kBeamAxis);
  scalar("lamp.beam_azimuth", ls::Object::kBeamAxis);
  std::array<comp::Command, 4> presets;
  const auto& definitions = LampBeamPresets();
  for (size_t i = 0; i < definitions.size(); ++i) {
    const auto& preset = definitions[i];
    presets[i] = { preset.key,
                   preset.caption,
                   nullptr,
                   CanApplyLampBeamPreset(state, preset),
                   "Turn off Aim at observer to set a fixed direction.",
                   comp::Command::Role::kAction,
                   false,
                   preset.help };
  }
  comp::CommandLayout layout;
  layout.equal_width = true;
  if (auto preset = comp::DrawCommands("beam_presets", { presets.data(), presets.size() }, layout))
    ApplyLampBeamPreset(state, *preset);
  comp::DrawSectionHeading(
      "Crystal layer & atmosphere", "lamp_medium",
      "The layer bounds restrict crystal height above ground. Range restricts only "
      "crystal-to-eye distance b (0 unlimited). Extinction kappa is per kilometer; weight is "
      "exp(-kappa*(a+b)/1000), with lamp-to-crystal a and crystal-to-eye b in meters (0 no attenuation). "
      "Ground, pole, shade and display clipping never block light. Lamp uses the first scattering layer "
      "only and cannot use Analyze.");
  check("lamp.has_z_min");
  scalar("lamp.z_min", ls::Object::kLayerLower);
  check("lamp.has_z_max");
  scalar("lamp.z_max", ls::Object::kLayerUpper);
  scalar("lamp.range", ls::Object::kRange);
  scalar("lamp.extinction_per_km", ls::Object::kNone);
  DrawLampMediumNotice(state);
}
std::vector<ls::Handle> SceneHandles(const ls::Scene& scene, bool following) {
  return ls::Handles(scene, session.camera, Viewport(), UiPx(1), following ? ls::Object::kBeamAxis : ls::Object::kNone);
}
void CanvasInput(GuiState& state, const ls::Scene& scene) {
  ls::Object pressed = ls::Object::kNone;
  const auto handles = SceneHandles(scene, state.lamp.aim_at_observer);
  const auto pick = [&](ImVec2 p) { return ls::Pick(handles, Local(p), UiPx(9)); };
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
  session.hover = hover && !session.drag.Active() ? pick(*hover) : ls::Object::kNone;
  if (event.phase == comp::CanvasPhase::kPress) {
    if (event.action == "drag" || event.action == "locked_drag") {
      if (session.drag.Begin(
              scene, session.camera, Viewport(), pressed, Local(event.position),
              event.action == "locked_drag" ? ls::DragConstraint::kDominant : ls::DragConstraint::kFree)) {
        session.original = state.lamp;
        session.target = pressed;
      }
    } else if (event.action == "orbit" && event.double_click) {
      ls::Reset(session.camera, Viewport(), ls::BuildGeometry(scene), UiPx(40));
      session.press.action.clear();
      session.press.suppressed = true;
    }
  } else if (event.phase == comp::CanvasPhase::kHeld) {
    if (session.drag.Active()) {
      const auto edit = session.drag.Move(Local(event.position));
      Apply(state, edit);
      session.target = edit.object;
    } else if (event.action == "orbit" || event.action == "orbit_middle") {
      const auto delta = object_orbit::PixelDrag(event.delta.x, event.delta.y, UiPx(1));
      ls::Orbit(session.camera, { delta.yaw, delta.pitch });
    } else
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
    ls::Fit(session.camera, Viewport(), ls::BuildGeometry(scene), UiPx(40));
  }
}
void Paint(const ls::Scene& scene, bool following) {
  const auto geometry = ls::BuildGeometry(scene);
  auto* ink = ImGui::GetWindowDrawList();
  const auto rect = session.canvas;
  ink->AddRectFilled(rect.min, rect.max, ImGui::GetColorU32(ImGuiCol_FrameBg, 0.4f), UiPx(3));
  ink->PushClipRect(rect.min, rect.max, true);
  const auto line = [&](ls::Vec3 a, ls::Vec3 b, ImU32 color, float width = 1) {
    ls::Vec2 screen_a, screen_b;
    if (ls::ProjectSegment(session.camera, Viewport(), a, b, screen_a, screen_b))
      ink->AddLine(CanvasPoint(screen_a), CanvasPoint(screen_b), color, UiPx(width));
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
      ls::Vec2 screen_a, screen_b;
      if (ls::ProjectSegment(session.camera, Viewport(), stroke.points[i - 1], stroke.points[i], screen_a, screen_b)) {
        const auto a = CanvasPoint(screen_a), b = CanvasPoint(screen_b);
        if (!stroke.inside_layer || !stroke.inside_range)
          comp::DrawDashedCanvasLine(rect, a, b, Color(stroke.object, 0.22f), UiPx(1), ink);
        else
          ink->AddLine(a, b, color, UiPx(Highlight(stroke.object) ? 2 : 1));
      }
    }
  }
  // Passive sightline: shares the world projection, never a simulation ray or handle.
  line(ls::Eye(scene), ls::Lamp(scene), Color(ls::Object::kEye, 0.35f));
  const auto handles = SceneHandles(scene, following);
  const auto screen_handle = [&](ls::Vec2 p) {
    return ImVec2(rect.min.x + static_cast<float>(p.x), rect.min.y + static_cast<float>(p.y));
  };
  // The presenter supplies a subpixel-flat boundary for extreme disks. Clip in
  // double before any float conversion; ink and picking consume that same boundary.
  const auto disk = [&](const ls::Handle& h, double outset, ImU32 color, bool filled, float thickness = 1) {
    const auto viewport = Viewport();
    if (!h.disk_clip) {
      const auto center = screen_handle(h.screen);
      const auto radius = static_cast<float>(h.radius + outset);
      if (filled)
        ink->AddCircleFilled(center, radius, color);
      else
        ink->AddCircle(center, radius, color, 0, thickness);
      return;
    }
    const auto side = [&](ls::Vec2 p) { return h.disk_clip->Side(p) + outset; };
    std::vector<ls::Vec2> polygon{
      { 0, 0 }, { viewport.width, 0 }, { viewport.width, viewport.height }, { 0, viewport.height }
    };
    std::vector<ImVec2> clipped, crossings;
    auto a = polygon.back();
    double da = side(a);
    for (auto b : polygon) {
      const double db = side(b);
      if ((da < 0) != (db < 0)) {
        const double t = da / (da - db);
        const auto p = screen_handle({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t });
        clipped.push_back(p);
        crossings.push_back(p);
      }
      if (db >= 0)
        clipped.push_back(screen_handle(b));
      a = b;
      da = db;
    }
    if (filled && clipped.size() >= 3)
      ink->AddConvexPolyFilled(clipped.data(), static_cast<int>(clipped.size()), color);
    else if (!filled && crossings.size() == 2)
      ink->AddLine(crossings[0], crossings[1], color, thickness);
  };
  for (const auto& h : handles) {
    const bool lit = Highlight(h.object);
    // Disks have no leader; defer their potentially enormous center conversion.
    if (h.shaft || std::hypot(h.screen.x - h.anchor.x, h.screen.y - h.anchor.y) > 1)
      ink->AddLine(screen_handle(h.anchor), screen_handle(h.screen), Color(h.object, lit ? 1 : 0.6f),
                   UiPx(lit ? 2 : 1));
    disk(h, 0, Color(h.object, lit ? 1 : 0.8f), true);
    if (lit)
      disk(h, UiPx(4), Color(h.object, 0.7f), false, UiPx(1.5f));
  }
  // Physical illustration, independent of the eye handle's overlap-avoidance offset.
  // Detail thresholds are screen legibility limits, not metre-valued geometry predicates.
  const auto eye_world = ls::Eye(scene);
  const ls::Vec3 ground{};
  ls::Vec2 eye_screen, foot_screen;
  if (session.camera.view != ls::View::kTop &&
      ls::ProjectSegment(session.camera, Viewport(), eye_world, ground, eye_screen, foot_screen)) {
    const double height = std::hypot(eye_screen.x - foot_screen.x, eye_screen.y - foot_screen.y);
    if (height >= UiPx(6)) {
      if (height < UiPx(32) || !ls::Visible(session.camera, Viewport(), eye_world) ||
          !ls::Visible(session.camera, Viewport(), ground)) {
        line(eye_world, ground, Color(ls::Object::kEye), 1.5f);
      } else {
        // Limb joints are world points: feet stay on z=0 under perspective and orbit.
        const auto right = ls::CameraFrame(session.camera).right;
        const double horizontal = std::hypot(right.x, right.y);
        const double half_width = std::abs(scene.eye_height) * 0.14;
        const ls::Vec3 lateral =
            horizontal > 1e-6 ? ls::Vec3{ right.x / horizontal * half_width, right.y / horizontal * half_width, 0 } :
                                ls::Vec3{ half_width, 0, 0 };
        const float head_radius = static_cast<float>(std::min<double>(UiPx(5), height * 0.1));
        const auto eye = CanvasPoint(eye_screen);
        // Trim the projected spine at the capped head, rather than leaving a zoom-dependent neck gap.
        const ImVec2 neck{ eye.x + static_cast<float>((foot_screen.x - eye_screen.x) * head_radius / height),
                           eye.y + static_cast<float>((foot_screen.y - eye_screen.y) * head_radius / height) };
        ink->AddLine(neck, Screen(eye_world * 0.4), Color(ls::Object::kEye), UiPx(1.5f));
        line(eye_world * 0.65 - lateral, eye_world * 0.65 + lateral, Color(ls::Object::kEye), 1.5f);
        line(eye_world * 0.4, ground - lateral, Color(ls::Object::kEye), 1.5f);
        line(eye_world * 0.4, ground + lateral, Color(ls::Object::kEye), 1.5f);
        line(ground - lateral, ground + lateral, Color(ls::Object::kEye), 1.5f);
        ink->AddCircle(eye, head_radius, Color(ls::Object::kEye), 0, UiPx(1.5f));
      }
    }
  }
  if (ls::Visible(session.camera, Viewport(), eye_world))
    ink->AddCircleFilled(Screen(eye_world), UiPx(2), Color(ls::Object::kEye));
  // Keep the passive compass off manipulation dots and their physical anchors.
  // Prefer the usual bottom-right corner; move only the overlay when crowded.
  auto compass = rect;
  comp::CanvasRect compass_box{};
  size_t fewest_hits = handles.size() + 1;
  for (int corner = 0; corner < 4; ++corner) {
    auto candidate = rect;
    if (corner & 1)
      candidate.max.y = rect.min.y + UiPx(80);
    if (corner & 2)
      candidate.max.x = rect.min.x + UiPx(80);
    const comp::CanvasRect box{ { candidate.max.x - UiPx(84), candidate.max.y - UiPx(84) }, candidate.max };
    const auto inside = [&](ls::Vec2 p) {
      const auto point = screen_handle(p);
      return point.x >= box.min.x - UiPx(7) && point.x <= box.max.x + UiPx(7) && point.y >= box.min.y - UiPx(7) &&
             point.y <= box.max.y + UiPx(7);
    };
    const size_t hits = std::count_if(handles.begin(), handles.end(),
                                      [&](const auto& h) { return inside(h.screen) || inside(h.anchor); });
    if (hits < fewest_hits) {
      fewest_hits = hits;
      compass = candidate;
      compass_box = box;
    }
    if (hits == 0)
      break;
  }
  // Labels refer to the displayed dots. Leaders to those dots and the separate
  // dot-to-world leaders preserve identity even at subpixel physical separations.
  std::vector<comp::CanvasRect> labels;
  const auto label = [&](ImVec2 point, const char* text, ls::Object object) {
    const auto size = ImGui::CalcTextSize(text);
    const auto place = [&](ImVec2 p) {
      const comp::CanvasRect box{ p, { p.x + size.x, p.y + size.y } };
      if (box.min.x < rect.min.x + UiPx(4) || box.min.y < rect.min.y + UiPx(4) || box.max.x > rect.max.x - UiPx(4) ||
          box.max.y > rect.max.y - UiPx(34) ||
          (box.min.x < compass_box.max.x && box.max.x > compass_box.min.x && box.min.y < compass_box.max.y &&
           box.max.y > compass_box.min.y) ||
          std::any_of(labels.begin(), labels.end(),
                      [&](const auto& other) {
                        return box.min.x < other.max.x + UiPx(4) && box.max.x + UiPx(4) > other.min.x &&
                               box.min.y < other.max.y + UiPx(4) && box.max.y + UiPx(4) > other.min.y;
                      }) ||
          std::any_of(handles.begin(), handles.end(), [&](const auto& h) {
            const auto dot = screen_handle(h.screen);
            return dot.x + UiPx(7) > box.min.x && dot.x - UiPx(7) < box.max.x && dot.y + UiPx(7) > box.min.y &&
                   dot.y - UiPx(7) < box.max.y;
          }))
        return false;
      const ImVec2 end{ std::clamp(point.x, box.min.x, box.max.x), std::clamp(point.y, box.min.y, box.max.y) };
      ink->AddLine(point, end, Color(object, 0.6f));
      ink->AddRectFilled({ p.x - UiPx(2), p.y - UiPx(1) }, { box.max.x + UiPx(2), box.max.y + UiPx(1) },
                         ImGui::GetColorU32(ImGuiCol_WindowBg));
      ink->AddText(p, Color(object, 0.9f), text);
      labels.push_back(box);
      return true;
    };
    for (int row = 0; row < 8; ++row) {
      for (float side : { 1.0f, -1.0f }) {
        for (float vertical : { -1.0f, 1.0f }) {
          const ImVec2 p{ point.x + (side > 0 ? UiPx(10) : -UiPx(10) - size.x),
                          point.y + vertical * (UiPx(12) + row * (size.y + UiPx(4))) - size.y * 0.5f };
          if (place(p))
            return;
        }
      }
    }
  };
  for (const auto& h : handles) {
    if (h.screen.x < 0 || h.screen.x > Viewport().width || h.screen.y < 0 || h.screen.y > Viewport().height)
      continue;
    const auto meters = [](double v) { return FormatCompactNumber(v) + " m"; };
    const std::string text =
        h.object == ls::Object::kLampX      ? "X " + meters(scene.lamp_x) :
        h.object == ls::Object::kLampHeight ? "H " + meters(scene.lamp_height) :
        h.object == ls::Object::kEye        ? "Eye " + meters(scene.eye_height) :
        h.object == ls::Object::kLayerLower ? "Lower " + meters(*scene.layer_lower) :
        h.object == ls::Object::kLayerUpper ? "Upper " + meters(*scene.layer_upper) :
        h.object == ls::Object::kBeamWidth  ? "Half angle " + FormatCompactNumber(scene.half_angle) + " deg" :
                                              Name(h.object);
    label(screen_handle(h.screen), text.c_str(), h.object);
  }
  // Passive dimensions use the same world projection. Offset only the dimension
  // ink in screen space; values remain the unrounded physical scene quantities.
  if (session.camera.view == ls::View::kSide) {
    const auto dimension = [&](ls::Vec3 a, ls::Vec3 b, ImVec2 offset, const std::string& text, ls::Object object) {
      if (!ls::Visible(session.camera, Viewport(), a) || !ls::Visible(session.camera, Viewport(), b))
        return;
      const auto pa = Screen(a), pb = Screen(b);
      if (std::hypot(pb.x - pa.x, pb.y - pa.y) < UiPx(8))
        return;
      const ImVec2 da{ pa.x + offset.x, pa.y + offset.y }, db{ pb.x + offset.x, pb.y + offset.y };
      const auto color = Color(object, 0.5f);
      ink->AddLine(pa, da, color, UiPx(1));
      ink->AddLine(pb, db, color, UiPx(1));
      ink->AddLine(da, db, color, UiPx(1));
      const ImVec2 tick = std::abs(offset.y) > 0 ? ImVec2{ 0, UiPx(3) } : ImVec2{ UiPx(3), 0 };
      for (auto point : { da, db })
        ink->AddLine({ point.x - tick.x, point.y - tick.y }, { point.x + tick.x, point.y + tick.y }, color);
      label({ (da.x + db.x) * 0.5f, (da.y + db.y) * 0.5f }, text.c_str(), object);
    };
    dimension({ 0, 0, 0 }, { scene.lamp_x, 0, 0 }, { 0, UiPx(44) }, "Dist. " + FormatCompactNumber(scene.lamp_x) + " m",
              ls::Object::kLampX);
    dimension({ scene.lamp_x, 0, 0 }, ls::Lamp(scene), { UiPx(44), 0 },
              "Height " + FormatCompactNumber(scene.lamp_height) + " m", ls::Object::kLampHeight);
    dimension({ 0, 0, 0 }, ls::Eye(scene), { -UiPx(44), 0 }, "Eye " + FormatCompactNumber(scene.eye_height) + " m",
              ls::Object::kEye);
  }
  if (ls::Visible(session.camera, Viewport(), { 0, 0, 0 }))
    label(Screen({ 0, 0, 0 }), "Ground  z = 0", ls::Object::kGround);
  const auto frame = ls::CameraFrame(session.camera);
  const auto view = object_orbit::ViewMatrix({ { frame.right.x, frame.right.y, frame.right.z },
                                               { frame.up.x, frame.up.y, frame.up.z },
                                               { -frame.forward.x, -frame.forward.y, -frame.forward.z } });
  comp::DrawFrameCompass(compass, view.data(), true);
  ink->AddText({ rect.min.x + UiPx(12), rect.max.y - UiPx(24) }, Color(ls::Object::kGround, 0.6f),
               session.camera.view == ls::View::kOblique ? "Meters / perspective 30 deg / schematic handles" :
                                                           "Meters / orthographic / equal scale");
  ink->PopClipRect();
}
}  // namespace

void DrawLampPositionChoice(LampEditor editor) {
  using Role = comp::Command::Role;
  const bool main = editor == LampEditor::kMainPanel;
  const auto mode = main ? LampMainCoordinates() : LampSceneCoordinates();
  const comp::Command choices[]{ { "ground", "Ground", nullptr, true, nullptr, Role::kChoice,
                                   mode == LampCoordinateMode::kGround, kLampCoordinateModeNames[0] },
                                 { "eye", "Eye", nullptr, true, nullptr, Role::kChoice,
                                   mode == LampCoordinateMode::kEye, kLampCoordinateModeNames[1] } };
  constexpr const char* kLabel = "Position";
  if (main) {
    // The preceding source group is the last item. Keep the label and both segments together.
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float width = ImGui::CalcTextSize(kLabel).x + spacing + ToolbarGroupButtonWidth({ choices[0].caption }) +
                        ToolbarGroupButtonWidth({ choices[1].caption });
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float gap = right - width - comp::InspectItem().max.x;
    if (gap >= 2 * spacing)
      ImGui::SameLine(0, gap);
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(kLabel);
  ImGui::SameLine();
  if (auto edit = comp::DrawCommands(main ? "main_position" : "scene_position", { choices, 2 })) {
    const auto selected = *edit == "ground" ? LampCoordinateMode::kGround : LampCoordinateMode::kEye;
    if (main)
      SetLampMainCoordinates(selected);
    else
      SetLampSceneCoordinates(selected);
  }
}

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
  char text[512];
  const auto lower = l.has_z_min ? FormatCompactNumber(g.lower_height) + " m" : "unbounded below";
  const auto upper = l.has_z_max ? FormatCompactNumber(g.upper_height) + " m" : "unbounded above";
  const auto range = l.range == 0 ? "Unlimited" : FormatCompactNumber(l.range) + " m";
  const auto beam = l.beam_enabled ? "Cone " + FormatCompactNumber(l.beam_half_angle) + " deg" +
                                         (l.aim_at_observer ? " / follow eye" : "") :
                                     "Omnidirectional";
  std::snprintf(text, sizeof(text), "%s\nLayer (ground): %s to %s / range %s", beam.c_str(), lower.c_str(),
                upper.c_str(), range.c_str());
  return text;
}
void DrawLampMediumNotice(const SceneDocument& scene) {
  if (const auto* notice = LampMediumNotice(scene)) {
    const comp::ControlColors warning{ ImGuiCol_Text, WarningTextColor() };
    // Leave the normal item gap for glyph overhang at the child window's wrap edge.
    const comp::TextWrap wrap{ comp::ReadLayout().cursor_x +
                               std::max(1.0f, ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) };
    ImGui::TextUnformatted(notice);
    // The notice is the last item in the scrollable form; keep descenders above its bottom clip.
    ImGui::Dummy({ 0, ImGui::GetStyle().ItemSpacing.y });
  }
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
          { "3d", "3D", nullptr, true, nullptr, Role::kChoice, view == ls::View::kOblique,
            "Show the orbitable 30-degree perspective view; keep physical values unchanged." },
          { "side", "Side", nullptr, true, nullptr, Role::kChoice, view == ls::View::kSide,
            "Show an orthographic side view for ground distance and height edits." },
          { "top", "Top", nullptr, true, nullptr, Role::kChoice, view == ls::View::kTop,
            "Show an orthographic top view; height-only handles are hidden." },
          { "fit", "Fit", nullptr, true, nullptr, Role::kAction, false,
            "Fit lamp, eye, layer heights and finite range without changing physical values; reference planes may "
            "extend beyond view." },
          { "grid", "Grid", nullptr, true, nullptr, Role::kToggle, session.grid,
            "Show or hide the ground reference grid; it does not block light." }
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
            "3D uses 30-degree perspective; Side and Top keep equal-scale orthographic measurements. "
            "Orbiting Side/Top enters perspective 3D. "
            "Drag lamp: position; Shift-drag lamp: lock dominant axis; drag a handle: its named value. "
            "Drag blank / middle drag: orbit. Right drag / Shift-middle / Shift-drag blank: pan. Wheel: zoom at "
            "cursor. "
            "Double-click blank: reset. F over canvas: fit. Esc: cancel current drag, not close. "
            "Separate named dots and leader lines distinguish overlapping objects; grab the dot. "
            "The eye-to-lamp line is a sightline, not a traced ray. Beam wires illustrate angles over a local "
            "length: their end is not a light cutoff. Solid wire segments lie inside layer and range; dashed "
            "segments lie outside. This is not a map of scattering or brightness. At long distances, heights "
            "can be smaller than a pixel at equal scale: read the ground values above and zoom near the lamp "
            "or eye for detail. Ground is a reference plane, not a light blocker. "
            "Top hides height handles; singular views edit only observable coordinates. Close keeps edits and camera.");
        const auto geometry_scene = LampSceneSnapshot(state.lamp);
        const auto meters = [](double v) { return FormatCompactNumber(v) + " m"; };
        ImGui::TextWrapped("Ground X %s / Lamp H %s / Eye H %s (above z=0)", meters(geometry_scene.lamp_x).c_str(),
                           meters(geometry_scene.lamp_height).c_str(), meters(geometry_scene.eye_height).c_str());
        const auto lower = geometry_scene.layer_lower ? meters(*geometry_scene.layer_lower) : "unbounded below";
        const auto upper = geometry_scene.layer_upper ? meters(*geometry_scene.layer_upper) : "unbounded above";
        const auto range = geometry_scene.range == 0 ? "Unlimited" : meters(geometry_scene.range);
        ImGui::TextWrapped("Crystal z: %s to %s / Range: %s (from eye)", lower.c_str(), upper.c_str(), range.c_str());
        if (geometry_scene.beam_enabled) {
          ImGui::TextWrapped("Beam sketch %s, not reach / solid: in layer & range / dashed: outside",
                             meters(ls::BeamDisplayLength(geometry_scene)).c_str());
        } else {
          ImGui::TextWrapped("Omnidirectional / eye-to-lamp line: sightline, not a traced ray");
        }
        const auto available = ImGui::GetContentRegionAvail();
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float parameter_width = std::max(UiPx(310), available.x / 3);
        const float height = std::max(UiPx(180), available.y - ImGui::GetTextLineHeight() - UiPx(8));
        const float canvas_width = std::max(UiPx(180), available.x - parameter_width - gap);
        const auto start = ImGui::GetCursorScreenPos();
        session.canvas = { start, { start.x + canvas_width, start.y + height } };
        const auto scene = LampSceneSnapshot(state.lamp);
        if (!session.fitted) {
          ls::Fit(session.camera, Viewport(), ls::BuildGeometry(scene), UiPx(40));
          session.fitted = true;
        }
        CanvasInput(state, scene);
        // Parameters are submitted before paint so field hover can highlight canvas ink in this frame.
        ImGui::Dummy({ canvas_width, height });
        ImGui::SameLine();
        if (ImGui::BeginChild("lamp_parameters", { parameter_width, height }))
          Parameters(state);
        ImGui::EndChild();
        const auto current = LampSceneSnapshot(state.lamp);
        Paint(current, state.lamp.aim_at_observer);
        const auto target = session.target != ls::Object::kNone ? session.target : session.hover;
        if (target != ls::Object::kNone) {
          const auto readout = Readout(state.lamp, target);
          ImGui::Text("%s / %s%s", Name(target), readout.c_str(),
                      session.drag.Active() ? " / Esc: cancel" : " / Drag to edit");
          if (session.press.action.empty() && session.hover != ls::Object::kNone) {
            const auto help = HandleHelp(session.hover);
            SetWrappedTooltip("%s / %s\n%s", Name(session.hover), readout.c_str(), help.c_str());
          }
        } else {
          const comp::ControlColors secondary{ ImGuiCol_Text, comp::ControlColor(ImGuiCol_TextDisabled) };
          if (ls::Valid(current) && (!ls::Visible(session.camera, Viewport(), ls::Lamp(current)) ||
                                     !ls::Visible(session.camera, Viewport(), ls::Eye(current))))
            ImGui::TextUnformatted("Lamp or eye outside view / Fit above or F over canvas to reframe");
          else
            ImGui::TextUnformatted("Drag objects to edit / blank to orbit / right-drag to pan / wheel to zoom");
        }
      });
  if ((!visible || !session.open) && session.original)
    Cancel(state);
}
}  // namespace lumice::gui::views
