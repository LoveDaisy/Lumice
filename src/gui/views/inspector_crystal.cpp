#include "gui/analyze_region_wheel.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
struct Projection3D {
  float mvp[16]{};
  comp::CanvasRect rect;
  ImVec2 Project(const double* point) const {
    double clip[4]{};
    for (int row = 0; row < 4; ++row) {
      clip[row] = mvp[12 + row];
      for (int col = 0; col < 3; ++col) {
        clip[row] += mvp[col * 4 + row] * point[col];
      }
    }
    if (!std::isfinite(clip[3]) || clip[3] <= 1e-6) {
      const float nan = std::numeric_limits<float>::quiet_NaN();
      return ImVec2(nan, nan);
    }
    return Plus(rect.min, ImVec2(static_cast<float>((1 + clip[0] / clip[3]) * Width(rect) / 2),
                                 static_cast<float>((1 - clip[1] / clip[3]) * Height(rect) / 2)));
  }
};

}  // namespace

void DrawInspectorCrystal(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const bool world_frame = frame.display.crystal_frame == 0;
  const comp::Command frames[]{ { "world", "World", nullptr, true, nullptr, comp::Command::Role::kChoice, world_frame },
                                { "crystal", "Crystal", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                  !world_frame } };
  if (auto command = comp::DrawCommands("crystal_frame", { frames, 2 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kCrystalFrame, *command == "world" ? 0 : 1));
  }
  ImGui::SameLine();
  const comp::Command zoom[]{ { "out", "Zoom -" }, { "in", "Zoom +" } };
  if (auto command = comp::DrawCommands("crystal_zoom", { zoom, 2 })) {
    auto edit = ModeEdit(InspectorEdit::Kind::kZoom, 0);
    // ComputeMvp's zoom is a camera stand-off: smaller means a larger crystal.
    edit.vector[0] = *command == "in" ? 1 / 1.2 : 1.2;
    edits.push_back(edit);
  }
  InfoIcon("crystal_gestures",
           "Drag: orbit / Wheel: zoom / Double-click: reset.\n"
           "Solid edges face the eye; dim dashed edges are behind the crystal.");
  const auto rect = Canvas("3D Crystal & Ray Trace");
  CanvasBackground(rect);
  const auto orbit = comp::RouteObjectOrbitInput("crystal_orbit", rect, press, AnalyzeRay3DWheelOwnerId());
  if (orbit.kind != comp::ObjectOrbitEdit::Kind::kNone) {
    auto edit = ModeEdit(orbit.kind == comp::ObjectOrbitEdit::Kind::kReset ? InspectorEdit::Kind::kResetCamera :
                         orbit.kind == comp::ObjectOrbitEdit::Kind::kZoom  ? InspectorEdit::Kind::kZoom :
                                                                             InspectorEdit::Kind::kOrbit,
                         0);
    edit.vector = orbit.kind == comp::ObjectOrbitEdit::Kind::kZoom ?
                      std::array<double, 3>{ orbit.zoom_factor, 0, 0 } :
                      std::array<double, 3>{ orbit.horizontal, orbit.vertical, 0 };
    edits.push_back(edit);
  }
  const auto* curve = SelectedCurve(frame);
  const auto selection = frame.model.Selection().arc;
  if (!curve || !selection || selection->node < 0 || selection->node >= static_cast<int>(curve->nodes.size())) {
    CanvasText(rect,
               "Select an arc or Fiber node to inspect its exact pose and recovered ray. No representative pose is "
               "invented for a sky point.");
    ReserveCanvas(rect);
    return;
  }
  if (!presenter::InspectorCurveSelectable(*curve)) {
    CanvasText(rect, "Incomplete Fiber branch: diagnostic only, not an ordinary component ray.");
    ReserveCanvas(rect);
    return;
  }
  const auto& node = curve->nodes[selection->node];
  const auto& mesh = frame.data.mesh;
  double radius = 0;
  for (int i = 0; i < mesh.vertex_count; ++i) {
    radius = std::max<double>(
        radius, std::hypot(mesh.vertices[i * 3], std::hypot(mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2])));
  }
  if (!std::isfinite(radius) || radius <= std::numeric_limits<float>::min()) {
    CanvasText(rect, "Crystal mesh unavailable / degenerate.");
    ReserveCanvas(rect);
    return;
  }
  float rotation[16]{};
  // Mesh vertices and AnalyzeExpandNode contacts/directions are all in the body frame.
  // The row-major pose maps body to world; Crystal mode leaves that frame unchanged.
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      const double value = world_frame ? node.pose[i * 3 + j] : (i == j ? 1.0 : 0.0);
      rotation[j * 4 + i] = static_cast<float>(value / radius);
    }
  }
  rotation[15] = 1;
  const double yaw = frame.display.camera_yaw, pitch = frame.display.camera_pitch;
  const double c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  const float view[]{ static_cast<float>(c),
                      static_cast<float>(-sp * s),
                      static_cast<float>(cp * s),
                      0,
                      static_cast<float>(s),
                      static_cast<float>(sp * c),
                      static_cast<float>(-cp * c),
                      0,
                      0,
                      static_cast<float>(cp),
                      static_cast<float>(sp),
                      0,
                      0,
                      0,
                      0,
                      1 };
  Projection3D projection;
  projection.rect = rect;
  // Adopt the existing camera/frustum authority, not its former host's interactions.
  CrystalRenderer::ComputeMvp(rotation, static_cast<float>(frame.display.camera_zoom),
                              std::max(1, static_cast<int>(Width(rect))), std::max(1, static_cast<int>(Height(rect))),
                              projection.mvp, view);
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  auto line = [&](const double* a, const double* b, ImU32 color, float thickness) {
    const auto x = projection.Project(a), y = projection.Project(b);
    if (Finite(x) && Finite(y)) {
      ink->AddLine(x, y, color, UiPx(thickness));
    }
  };
  float model_view[16];
  CrystalRenderer::ComputeModelView(rotation, static_cast<float>(frame.display.camera_zoom), view, model_view);
  for (int i = 0; i < mesh.edge_count; ++i) {
    double a[3], b[3];
    const int v0 = mesh.edges[i * 2], v1 = mesh.edges[i * 2 + 1];
    if (v0 < 0 || v1 < 0 || v0 >= mesh.vertex_count || v1 >= mesh.vertex_count) {
      continue;
    }
    for (int j = 0; j < 3; ++j) {
      a[j] = mesh.vertices[v0 * 3 + j];
      b[j] = mesh.vertices[v1 * 3 + j];
    }
    const auto x = projection.Project(a), y = projection.Project(b);
    if (!Finite(x) || !Finite(y)) {
      continue;
    }
    const bool front =
        CrystalRenderer::EdgeFrontFacing(mesh.vertices, &mesh.edges[i * 2], &mesh.edge_face_normals[i * 6], model_view);
    const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled, front ? 1.0f : 0.55f);
    if (front) {
      ink->AddLine(x, y, color, UiPx(1));
    } else {
      const float length = std::hypot(y.x - x.x, y.y - x.y);
      for (float distance = 0; distance < length; distance += UiPx(8)) {
        const auto point = [&](float t) {
          return ImVec2(x.x + (y.x - x.x) * t / length, x.y + (y.y - x.y) * t / length);
        };
        ink->AddLine(point(distance), point(std::min(distance + UiPx(4), length)), color, UiPx(1));
      }
    }
  }
  if (CurrentDetails(frame) && frame.data.selected.expansion) {
    const auto& expansion = *frame.data.selected.expansion;
    const auto& ray = expansion.ray;
    if (ray.status == 0 && ray.contact_count > 0) {
      for (int i = 1; i < ray.contact_count; ++i) {
        line(ray.contacts[i - 1], ray.contacts[i], kComparisonBlue, 2);
      }
      if (expansion.direction_count > 0) {
        double incident[3], outgoing[3];
        for (int j = 0; j < 3; ++j) {
          incident[j] = ray.contacts[0][j] - expansion.directions[0][j] * radius;
          outgoing[j] =
              ray.contacts[ray.contact_count - 1][j] + expansion.directions[expansion.direction_count - 1][j] * radius;
        }
        line(incident, ray.contacts[0], kComparisonOrange, 2);
        line(ray.contacts[ray.contact_count - 1], outgoing, kComparisonOrange, 2);
      }
      const auto& members = frame.model.Curves().members;
      const auto& faces = members[curve->member_index].faces;
      for (int i = 0; i < ray.contact_count; ++i) {
        const auto point = projection.Project(ray.contacts[i]);
        if (!Finite(point)) {
          continue;
        }
        ink->AddCircleFilled(point, UiPx(3), ImGui::GetColorU32(ImGuiCol_Text));
        std::string text = "F" + std::to_string(i < static_cast<int>(faces.size()) ? faces[i] : -1);
        text += i == 0 ? " entry" : i + 1 == ray.contact_count ? " exit" : " reflection";
        if (i > 0 && i + 1 < ray.contact_count && frame.data.selected.profile &&
            i < static_cast<int>(frame.data.selected.profile->main.interfaces.size())) {
          text += " / ";
          text += presenter::TirName(frame.data.selected.profile->main.interfaces[i].tir);
        }
        ink->AddText(Plus(point, ImVec2(UiPx(5), UiPx(5))), ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
      }
    } else {
      CanvasText(rect, "Exact recovery refused: status=" + std::to_string(ray.status) +
                           ", area status=" + std::to_string(ray.area.status) + ". No approximate ray drawn.");
    }
  } else {
    CanvasText(rect, "Evaluating selected-node expansion; no previous node's ray is shown.");
  }
  DrawFrameCompass(rect, view, world_frame);
  ink->PopClipRect();
  ReserveCanvas(rect);
}
}  // namespace lumice::gui::views
