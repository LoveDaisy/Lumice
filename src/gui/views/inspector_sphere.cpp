#include "gui/analyze_region_wheel.hpp"
#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
using Vec = presenter::SpherePoint;
double Dot(const Vec& a, const Vec& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vec Cross(const Vec& a, const Vec& b) {
  return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}
Vec Unit(Vec p) {
  const double length = std::sqrt(Dot(p, p));
  if (!std::isfinite(length) || length < 1e-12) {
    return { 0, 0, 1 };
  }
  for (auto& value : p) {
    value /= length;
  }
  return p;
}
ImU32 Dim(ImU32 color) {
  return (color & ~IM_COL32_A_MASK) | (((color >> IM_COL32_A_SHIFT) / 5) << IM_COL32_A_SHIFT);
}
struct Globe {
  Vec right, up, front;
  ImVec2 center;
  float radius;
  Globe(comp::CanvasRect rect, const Vec& target, const InspectorDisplay& display) {
    // Build a target-relative frame so even a polar entry normal is centered exactly.
    const Vec n = Unit(target);
    Vec helper{};
    helper[std::min_element(n.begin(), n.end(), [](double a, double b) { return std::abs(a) < std::abs(b); }) -
           n.begin()] = 1;
    const Vec x = Unit(Cross(helper, n)), z = Cross(n, x);
    const double c = std::cos(display.sphere_yaw), s = std::sin(display.sphere_yaw);
    const double cp = std::cos(display.sphere_pitch), sp = std::sin(display.sphere_pitch);
    for (int i = 0; i < 3; ++i) {
      right[i] = c * x[i] - s * n[i];
      up[i] = -sp * s * x[i] - sp * c * n[i] + cp * z[i];
      front[i] = cp * s * x[i] + cp * c * n[i] + sp * z[i];
    }
    center = Plus(rect.min, ImVec2(Width(rect) / 2, Height(rect) / 2));
    radius = std::max(1.0f, std::min(Width(rect), Height(rect)) * 0.40f) / display.sphere_zoom;
  }
  double Depth(const Vec& p) const { return Dot(p, front); }
  ImVec2 Project(const Vec& p) const {
    return Plus(center, ImVec2(static_cast<float>(radius * Dot(p, right)), static_cast<float>(-radius * Dot(p, up))));
  }
  void Line(Vec a, Vec b, ImU32 color, float width, bool back = false) const {
    const double da = Depth(a), db = Depth(b);
    if (da < 0 && db < 0) {
      if (back) {
        ImGui::GetWindowDrawList()->AddLine(Project(a), Project(b), Dim(color), UiPx(width));
      }
      return;
    }
    if ((da < 0) != (db < 0)) {
      Vec horizon{};
      const double t = da / (da - db);
      for (int i = 0; i < 3; ++i) {
        horizon[i] = a[i] + t * (b[i] - a[i]);
      }
      horizon = Unit(horizon);
      if (back) {
        ImGui::GetWindowDrawList()->AddLine(Project(da < 0 ? a : b), Project(horizon), Dim(color), UiPx(width));
      }
      (da < 0 ? a : b) = horizon;
    }
    const auto x = Project(a), y = Project(b);
    if (Finite(x) && Finite(y)) {
      ImGui::GetWindowDrawList()->AddLine(x, y, color, UiPx(width));
    }
  }
  void Polyline(const std::vector<Vec>& points, ImU32 color, float width) const {
    for (size_t i = 1; i < points.size(); ++i) {
      Line(points[i - 1], points[i], color, width);
    }
  }
};
void Reference(const Globe& globe, const presenter::SphereData& data) {
  auto* ink = ImGui::GetWindowDrawList();
  const auto grid = ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.30f);
  ink->AddCircle(globe.center, globe.radius, ImGui::GetColorU32(ImGuiCol_TextDisabled), 96, UiPx(1));
  for (int circle = 0; circle < 11; ++circle) {
    Vec previous{};
    for (int i = 0; i <= 96; ++i) {
      const double a = 2 * kInspectorPi * i / 96;
      const double latitude = (circle - 8) * kInspectorPi / 6;
      const double longitude = circle * kInspectorPi / 6;
      const Vec p = circle < 6 ?
                        Vec{ std::cos(a) * std::cos(longitude), std::cos(a) * std::sin(longitude), std::sin(a) } :
                        Vec{ std::cos(latitude) * std::cos(a), std::cos(latitude) * std::sin(a), std::sin(latitude) };
      if (i) {
        globe.Line(previous, p, grid, 1, true);
      }
      previous = p;
    }
  }
  const char* names[]{ "x", "y", "c", "n_a" };
  for (int axis = 0; axis < 4; ++axis) {
    Vec p = data.entry_normal;
    if (axis < 3) {
      p = {};
      p[axis] = 1;
    }
    const auto end = globe.Project(p);
    const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    ink->AddLine(globe.center, end, globe.Depth(p) < 0 ? Dim(color) : color, UiPx(1));
    ink->AddText(Plus(end, ImVec2(UiPx(4), axis == 3 ? ImGui::GetTextLineHeight() : 0)),
                 ImGui::GetColorU32(ImGuiCol_Text), names[axis]);
  }
}
}  // namespace

void DrawInspectorSphere(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const bool narrow = ImGui::GetContentRegionAvail().x < UiPx(340);
  const auto caption = [narrow](const char* full, const char* compact, bool enabled) {
    return narrow ? std::string(enabled ? "[" : "") + compact + (enabled ? "]" : "") :
                    std::string(enabled ? "[on] " : "[off] ") + full;
  };
  const std::array<std::string, 3> captions{ caption("Contours", "D", frame.display.sphere_contours),
                                             caption("TIR", "T", frame.display.sphere_tir),
                                             caption("Trajectory", "u", frame.display.sphere_trajectory) };
  const comp::Command layers[]{ { "contours", captions[0].c_str() },
                                { "tir", captions[1].c_str() },
                                { "trajectory", captions[2].c_str() } };
  if (auto command = comp::DrawCommands("sphere_layers", { layers, 3 })) {
    const bool contour = *command == "contours", tir = *command == "tir";
    auto edit = ModeEdit(contour ? InspectorEdit::Kind::kSphereContours :
                         tir     ? InspectorEdit::Kind::kSphereTir :
                                   InspectorEdit::Kind::kSphereTrajectory,
                         0);
    edit.enabled = !(contour ? frame.display.sphere_contours :
                     tir     ? frame.display.sphere_tir :
                               frame.display.sphere_trajectory);
    edits.push_back(edit);
  }
  const auto rect = Canvas("u-Sphere / body incidence", ImGui::GetTextLineHeight() * 3 + UiPx(10));
  CanvasBackground(rect);
  comp::CanvasEvent event;
  const auto orbit = comp::RouteObjectOrbitInput("sphere_orbit", rect, press, AnalyzeSphereWheelOwnerId(), &event);
  const auto hover = comp::CanvasHover();
  if (orbit.kind != comp::ObjectOrbitEdit::Kind::kNone) {
    auto edit = ModeEdit(orbit.kind == comp::ObjectOrbitEdit::Kind::kReset ? InspectorEdit::Kind::kSphereReset :
                         orbit.kind == comp::ObjectOrbitEdit::Kind::kZoom  ? InspectorEdit::Kind::kSphereZoom :
                                                                             InspectorEdit::Kind::kSphereOrbit,
                         0);
    edit.vector = orbit.kind == comp::ObjectOrbitEdit::Kind::kZoom ? Vec{ orbit.zoom_factor, 0, 0 } :
                                                                     Vec{ orbit.horizontal, orbit.vertical, 0 };
    edits.push_back(edit);
  }
  if (!frame.data.sphere) {
    CanvasText(rect, frame.busy ? "Sphere data pending" : "Sphere data unavailable / stopped");
    ReserveCanvas(rect);
    return;
  }
  const auto& data = *frame.data.sphere;
  const Globe globe(rect, data.default_target, frame.display);
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  Reference(globe, data);
  std::string tooltip;
  auto marker = [&](const Vec& p, int kind, ImU32 color, const std::string& label) {
    if (globe.Depth(p) < 0) {
      return;
    }
    const auto position = globe.Project(p);
    if (!Finite(position)) {
      return;
    }
    const float r = UiPx(4);
    if (kind == 0) {
      ink->AddRect(Plus(position, ImVec2(-r, -r)), Plus(position, ImVec2(r, r)), color, 0, 0, UiPx(1.5));
    } else if (kind == 1) {
      ink->AddTriangle(Plus(position, ImVec2(0, -r)), Plus(position, ImVec2(r, r)), Plus(position, ImVec2(-r, r)),
                       color, UiPx(1.5));
    } else {
      ink->AddLine(Plus(position, ImVec2(-r, -r)), Plus(position, ImVec2(r, r)), color, UiPx(1.5));
      ink->AddLine(Plus(position, ImVec2(-r, r)), Plus(position, ImVec2(r, -r)), color, UiPx(1.5));
    }
    if (hover && std::hypot(hover->x - position.x, hover->y - position.y) < UiPx(8)) {
      tooltip = label;
    }
  };
  if (data.boundary_status == 0) {
    for (const auto& piece : data.boundary_pieces) {
      globe.Polyline(piece.points, kComparisonBlue, 2);
    }
    for (const auto& corner : data.corners) {
      marker(corner.position, 0, kComparisonBlue, "Boundary corner / D=" + Number(corner.value));
    }
    for (const auto& point : data.extrema) {
      marker({ point.position[0], point.position[1], point.position[2] }, 1, kComparisonBlue,
             "Boundary extremum / kind=" + std::to_string(point.kind) + " / D=" + Number(point.value));
    }
  }
  if (frame.display.sphere_contours) {
    for (const auto& contour : data.contours) {
      globe.Polyline(contour.points, ImGui::GetColorU32(ImGuiCol_TextDisabled), 1);
      for (const auto& p : contour.points) {
        const auto position = globe.Project(p);
        if (hover && globe.Depth(p) >= 0 && std::hypot(hover->x - position.x, hover->y - position.y) < UiPx(6)) {
          tooltip = "Coarse iso-contour / D=" + Number(contour.level, " rad");
        }
      }
    }
    for (const auto& point : data.critical_points) {
      const char* kinds[]{ "min", "max", "saddle", "degenerate", "unavailable" };
      const auto kind = std::clamp(point.kind, 0, 4);
      const Vec p{ point.u[0], point.u[1], point.u[2] };
      marker(p,
             kind == 0 ? 0 :
             kind == 1 ? 1 :
                         2,
             ImGui::GetColorU32(ImGuiCol_Text), std::string("Interior ") + kinds[kind] + " / D=" + Number(point.value));
    }
  }
  if (frame.display.sphere_tir) {
    for (const auto& kink : data.kinks) {
      if (kink.status != 0) {
        continue;
      }
      for (const auto& arc : kink.arcs) {
        // Dashed TIR ink remains distinguishable from the solid boundary without color.
        for (size_t i = 1; i < arc.points.size(); i += 2) {
          globe.Line(arc.points[i - 1], arc.points[i], kComparisonOrange, 2);
        }
      }
    }
  }
  const auto* curve = SelectedCurve(frame);
  const auto selection = frame.model.Selection().arc;
  if (frame.display.sphere_trajectory && curve && selection && presenter::InspectorCurveSelectable(*curve) &&
      frame.model.LayerVisible(curve->layer)) {
    float nearest = UiPx(7), hover_nearest = UiPx(7);
    int picked = -1;
    for (int i = 0; i < static_cast<int>(curve->nodes.size()); ++i) {
      const auto& node = curve->nodes[i];
      const Vec p{ node.u[0], node.u[1], node.u[2] };
      if (i && std::any_of(curve->segments.begin(), curve->segments.end(),
                           [i](const auto& segment) { return i > segment.start_idx && i <= segment.end_idx; })) {
        const auto& previous = curve->nodes[i - 1];
        globe.Line({ previous.u[0], previous.u[1], previous.u[2] }, p, ImGui::GetColorU32(ImGuiCol_Text), 2);
      }
      const auto position = globe.Project(p);
      if (globe.Depth(p) >= 0 && event.stationary_release && Contains(rect, event.position)) {
        const float distance = std::hypot(event.position.x - position.x, event.position.y - position.y);
        if (distance < nearest) {
          nearest = distance;
          picked = i;
        }
      }
      if (i == selection->node && Finite(position)) {
        const bool front = globe.Depth(p) >= 0;
        ink->AddCircleFilled(position, UiPx(6), ImGui::GetColorU32(ImGuiCol_FrameBg));
        if (front) {
          ink->AddCircleFilled(position, UiPx(4), ImGui::GetColorU32(ImGuiCol_Text));
        }
        ink->AddCircle(position, UiPx(6), ImGui::GetColorU32(ImGuiCol_Text), 0, UiPx(front ? 2 : 1));
        ink->AddText(Plus(position, ImVec2(UiPx(9), -UiPx(8))), ImGui::GetColorU32(ImGuiCol_Text),
                     front ? "u(t)" : "u(t) / back");
      }
      const float hover_distance = hover ? std::hypot(hover->x - position.x, hover->y - position.y) : hover_nearest;
      if (globe.Depth(p) >= 0 && hover_distance < hover_nearest) {
        hover_nearest = hover_distance;
        tooltip = "Native node " + std::to_string(i) + " / u=(" + Number(p[0]) + ", " + Number(p[1]) + ", " +
                  Number(p[2]) + ")";
      }
    }
    if (picked >= 0) {
      auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, selection->curve);
      edit.node = picked;
      edits.push_back(edit);
    }
  }
  ink->PopClipRect();
  ReserveCanvas(rect);
  if (!tooltip.empty()) {
    comp::DrawValueTooltip(tooltip);
  }
  ImGui::TextWrapped("Blue solid: boundary / orange dash: TIR / gray: D contours / text ink: u(t)");
  std::string status = data.boundary_status == 0 ? "Boundary ready" : "Boundary refused: " + data.boundary_message;
  status += " / " + data.contour_status;
  if (data.critical_status != 0) {
    status += " / critical search status " + std::to_string(data.critical_status);
  }
  if (!data.critical_coverage_certified && !data.constant_field) {
    status += " / critical search uncertified";
  }
  for (const auto& kink : data.kinks) {
    if (kink.coverage || kink.status || kink.failed_seeds) {
      status += " / TIR step " + std::to_string(kink.step) + (kink.coverage ? " UNCERTIFIED" : "") + " status " +
                std::to_string(kink.status) + ": " + kink.note;
    }
  }
  for (const auto& note : data.notes) {
    status += " / " + note;
  }
  ImGui::TextWrapped("%s", status.c_str());
}
}  // namespace lumice::gui::views
