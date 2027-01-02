#include "gui/analyze_region_wheel.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/inspector_overlay_commands.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "gui/viz_palette.hpp"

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

void LampToolbar(const InspectorFrame& frame, InspectorEdits& edits) {
  const bool world = frame.display.crystal_frame == 0;
  const comp::Command frames[]{ { "world", "World", nullptr, true, nullptr, comp::Command::Role::kChoice, world },
                                { "crystal", "Crystal", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                  !world } };
  const comp::Command overlays[]{
    inspector_overlays::Describe(InspectorEdit::Kind::kCrystalFaceLabels, frame.display, frame.model),
    inspector_overlays::Describe(InspectorEdit::Kind::kCrystalEnergy, frame.display, frame.model)
  };
  const auto samples = [&] {
    if (comp::DrawMenuAction("Pick Strongest")) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kLampPick, 0));
    }
    if (comp::DrawMenuAction("Next Sample")) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kLampNext, 0));
    }
    if (comp::DrawMenuAction("Clear Sample")) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kLampClear, 0));
    }
  };
  const float full_width = ImGui::CalcTextSize("WorldCrystalReset").x + 6 * ImGui::GetStyle().FramePadding.x +
                           comp::PopupMenuButtonWidth("Overlays") + comp::PopupMenuButtonWidth("Sample") +
                           4 * ImGui::GetStyle().ItemSpacing.x;
  if (ImGui::GetContentRegionAvail().x >= full_width) {
    if (const auto key = comp::DrawCommands("crystal_frame", { frames, 2 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kCrystalFrame, *key == "world" ? 0 : 1));
    }
    ImGui::SameLine();
    const comp::Command reset{ "reset", "Reset" };
    if (comp::DrawCommands("crystal_reset", { &reset, 1 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kResetCamera, 0));
    }
    ImGui::SameLine();
    if (const auto key = comp::DrawOverlayMenu("crystal_layers", { overlays, std::size(overlays) })) {
      if (const auto edit = inspector_overlays::Edit(*key, { overlays, std::size(overlays) })) {
        edits.push_back(*edit);
      }
    }
    ImGui::SameLine();
    comp::DrawPopupMenu("crystal_samples", "Sample", samples);
  } else {
    // Keep a single row even at the splitter's minimum width; all actions remain reachable.
    if (const auto choice =
            comp::DrawSelector("crystal_frame_select", world ? "World" : "Crystal", { frames, 2 }, UiPx(76))) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kCrystalFrame, *choice));
    }
    ImGui::SameLine();
    comp::DrawPopupMenu("crystal_controls", "Controls", [&] {
      if (comp::DrawMenuAction("Reset")) {
        edits.push_back(ModeEdit(InspectorEdit::Kind::kResetCamera, 0));
      }
      components::DrawSectionHeading("Overlays");
      for (const auto& overlay : overlays) {
        if (comp::DrawMenuAction(overlay.caption, nullptr, overlay.selected)) {
          if (const auto edit = inspector_overlays::Edit(overlay.key, { overlays, std::size(overlays) })) {
            edits.push_back(*edit);
          }
        }
      }
      components::DrawSectionHeading("Sample");
      samples();
    });
  }
}

}  // namespace

void DrawInspectorCrystal(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const bool lamp = frame.input.lamp.has_value();
  const auto sample = frame.lamp_sample;
  const bool ready_sample = sample && sample->status == LUMICE_LAMP_REPLAY_READY && sample->valid;
  if (lamp) {
    LampToolbar(frame, edits);
  }
  const bool world_frame = frame.display.crystal_frame == 0;
  if (!lamp) {
    const float header_width = ToolbarGroupButtonWidth({ "World" }) + ToolbarGroupButtonWidth({ "Crystal" }) +
                               ToolbarGroupButtonWidth({ "Reset" }) + ToolbarGroupButtonWidth({ "Overlays" }) +
                               3 * ImGui::GetStyle().ItemSpacing.x + UiPx(24);
    const bool wide_header = ImGui::GetContentRegionAvail().x >= header_width;
    const comp::Command frames[]{
      { "world", "World", nullptr, true, nullptr, comp::Command::Role::kChoice, world_frame },
      { "crystal", "Crystal", nullptr, true, nullptr, comp::Command::Role::kChoice, !world_frame }
    };
    if (auto command = comp::DrawCommands("crystal_frame", { frames, 2 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kCrystalFrame, *command == "world" ? 0 : 1));
    }
    ImGui::SameLine();
    const comp::Command reset{ "reset", "Reset" };
    if (comp::DrawCommands("crystal_reset", { &reset, 1 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kResetCamera, 0));
    }
    if (wide_header) {
      ImGui::SameLine();
    }
    const comp::Command overlays[]{
      inspector_overlays::Describe(InspectorEdit::Kind::kCrystalFaceLabels, frame.display, frame.model),
      inspector_overlays::Describe(InspectorEdit::Kind::kCrystalEnergy, frame.display, frame.model)
    };
    if (const auto key = comp::DrawOverlayMenu("crystal_layers", { overlays, std::size(overlays) })) {
      if (const auto edit = inspector_overlays::Edit(*key, { overlays, std::size(overlays) })) {
        edits.push_back(*edit);
      }
    }
    InfoIcon("crystal_gestures",
             "Drag: orbit / Wheel: zoom / Double-click: reset.\n"
             "Solid edges face the eye; dim dashed edges are behind the crystal.");
  }
  const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
  const auto rect =
      lamp ? comp::CanvasRect{ origin,
                               Plus(origin, { std::max(UiPx(32), available.x), std::max(UiPx(32), available.y) }) } :
             Canvas("3D Crystal & Ray Trace");
  CanvasBackground(rect);
  if (lamp) {
    ImGui::GetWindowDrawList()->AddText(Plus(rect.min, { UiPx(6), UiPx(4) }), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                        "3D Crystal & Raypath");
    if (!ready_sample) {
      const std::string message =
          frame.lamp_sample_busy ? "Inspecting saved event..." :
          sample                 ? "Sample unavailable (replay status " + std::to_string(sample->status) + ")." :
                                   "Click a bright spot in 3D Density or use Sample / Pick Strongest.";
      CanvasText(rect, message, 30);
      ReserveCanvas(rect);
      return;
    }
  }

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
  const auto contact_hover = comp::CanvasHover();
  const auto* curve = SelectedCurve(frame);
  const auto selection = frame.model.Selection().arc;
  if (!lamp && (RadialMode(frame) ? !frame.data.radial_node :
                                    (!curve || !selection || selection->node < 0 ||
                                     selection->node >= static_cast<int>(curve->nodes.size())))) {
    CanvasText(rect, "Select an arc or fiber node to view the 3D crystal and ray path.");
    ReserveCanvas(rect);
    return;
  }
  if (!lamp && curve && !RadialMode(frame) && !presenter::InspectorCurveSelectable(*curve)) {
    CanvasText(rect, "Incomplete Fiber branch: diagnostic only, not an ordinary component ray.");
    ReserveCanvas(rect);
    return;
  }
  LUMICE_AnalyzeNode sampled_node{};
  if (lamp) {
    std::copy(std::begin(sample->pose), std::end(sample->pose), sampled_node.pose);
  }
  const auto& node = lamp ? sampled_node : RadialMode(frame) ? *frame.data.radial_node : curve->nodes[selection->node];
  const auto& mesh = lamp ? sample->mesh : frame.data.mesh;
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
  const auto view =
      object_orbit::ViewMatrix(object_orbit::ViewBasis(frame.display.camera_yaw, frame.display.camera_pitch));
  Projection3D projection;
  projection.rect = rect;
  // Adopt the existing camera/frustum authority, not its former host's interactions.
  CrystalRenderer::ComputeMvp(rotation, static_cast<float>(frame.display.camera_zoom),
                              std::max(1, static_cast<int>(Width(rect))), std::max(1, static_cast<int>(Height(rect))),
                              projection.mvp, view.data());
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  std::vector<comp::CanvasRect> labels;
  const auto label = [&](ImVec2 anchor, const std::string& text) {
    const auto size = ImGui::CalcTextSize(text.c_str());
    for (int row = 0; row < 4; ++row) {
      const auto pos = Plus(anchor, ImVec2(UiPx(5), UiPx(5) + row * (size.y + UiPx(3))));
      const comp::CanvasRect box{ pos, Plus(pos, size) };
      if (!Contains(rect, box.min) || !Contains(rect, box.max) ||
          std::any_of(labels.begin(), labels.end(), [&](const auto& other) {
            return box.min.x < other.max.x + UiPx(3) && box.max.x + UiPx(3) > other.min.x &&
                   box.min.y < other.max.y + UiPx(3) && box.max.y + UiPx(3) > other.min.y;
          })) {
        continue;
      }
      ink->AddText(pos, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
      labels.push_back(box);
      break;  // Dense or clipped labels are omitted; full optics remain in Text Information.
    }
  };
  auto line = [&](const double* a, const double* b, ImU32 color, double energy) {
    const auto x = projection.Project(a), y = projection.Project(b);
    if (Finite(x) && Finite(y)) {
      const bool encoded = frame.display.crystal_energy && std::isfinite(energy);
      const float thickness = encoded ? 1.0 + 2.5 * std::sqrt(std::clamp(energy, 0.0, 1.0)) : 2.0;
      ink->AddLine(x, y, color, UiPx(thickness));
      if (encoded) {
        char text[24];
        std::snprintf(text, sizeof(text), "%.1f%%", energy * 100);
        label(ImVec2((x.x + y.x) / 2, (x.y + y.y) / 2), text);
      }
    }
  };
  float model_view[16];
  CrystalRenderer::ComputeModelView(rotation, static_cast<float>(frame.display.camera_zoom), view.data(), model_view);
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
      comp::DrawDashedCanvasLine(rect, x, y, color, UiPx(1));
    }
  }
  if (lamp) {
    for (std::size_t i = 0; i < sample->count; ++i) {
      const auto point = projection.Project(sample->body_points[i]);
      if (Finite(point)) {
        ink->AddCircleFilled(point, UiPx(3), ImGui::GetColorU32(ImGuiCol_Text));
        if (frame.display.crystal_face_labels) {
          label(point, "F" + std::to_string(sample->literal[i]));
        }
      }
    }
    for (std::size_t i = 1; i < sample->count; ++i) {
      line(sample->body_points[i - 1], sample->body_points[i], viz::kCrystalInternal,
           std::numeric_limits<double>::quiet_NaN());
    }
    if (sample->count) {
      double entry[3], exit[3];
      const auto last = sample->count - 1;
      for (int j = 0; j < 3; ++j) {
        entry[j] = sample->body_points[0][j] - sample->body_incoming[0][j] * radius;
        exit[j] = sample->body_points[last][j] + sample->body_outgoing[last][j] * radius;
      }
      line(entry, sample->body_points[0], viz::kCrystalEntry, std::numeric_limits<double>::quiet_NaN());
      line(sample->body_points[last], exit, viz::kCrystalExit, std::numeric_limits<double>::quiet_NaN());
    }
  }
  if (!lamp && CurrentDetails(frame) && frame.data.selected.expansion) {
    const auto& expansion = *frame.data.selected.expansion;
    const auto& ray = expansion.ray;
    if (ray.status == 0 && ray.contact_count > 0) {
      const auto* profile = frame.data.selected.profile ? &*frame.data.selected.profile : nullptr;
      double energy = 1;
      std::vector<double> energies{ energy };
      for (int i = 0; i < ray.contact_count; ++i) {
        if (profile && profile->context_valid && profile->main.valid &&
            i < static_cast<int>(profile->main.interfaces.size())) {
          const auto& interface = profile->main.interfaces[i];
          energy = interface.reached && interface.factor_available && std::isfinite(interface.factor) &&
                           interface.factor >= 0 && interface.factor <= 1 ?
                       energy * interface.factor :
                       std::numeric_limits<double>::quiet_NaN();
        } else if (RadialMode(frame) && i < expansion.interface_count &&
                   std::isfinite(expansion.interface_factors[i]) && expansion.interface_factors[i] >= 0 &&
                   expansion.interface_factors[i] <= 1) {
          energy *= expansion.interface_factors[i];
        } else {
          energy = std::numeric_limits<double>::quiet_NaN();
        }
        energies.push_back(energy);
      }
      for (int i = 1; i < ray.contact_count; ++i) {
        line(ray.contacts[i - 1], ray.contacts[i], viz::kCrystalInternal, energies[i]);
      }
      if (expansion.direction_count > 0) {
        double incident[3], outgoing[3];
        for (int j = 0; j < 3; ++j) {
          incident[j] = ray.contacts[0][j] - expansion.directions[0][j] * radius;
          outgoing[j] =
              ray.contacts[ray.contact_count - 1][j] + expansion.directions[expansion.direction_count - 1][j] * radius;
        }
        line(incident, ray.contacts[0], viz::kCrystalEntry, energies.front());
        line(ray.contacts[ray.contact_count - 1], outgoing, viz::kCrystalExit, energies.back());
      }
      const auto& members = frame.model.Curves().members;
      const auto& faces = RadialMode(frame) ? ActiveMemberFaces(frame) : members[curve->member_index].faces;
      int hit_step = -1;
      double hit_distance = UiPx(8);
      const bool step_interaction = frame.steps && StepFactorsSupported(frame);
      for (int i = 0; i < ray.contact_count; ++i) {
        const auto point = projection.Project(ray.contacts[i]);
        if (!Finite(point)) {
          continue;
        }
        const int face = i < static_cast<int>(faces.size()) ? faces[i] : -1;
        const float contact[]{ static_cast<float>(ray.contacts[i][0]), static_cast<float>(ray.contacts[i][1]),
                               static_cast<float>(ray.contacts[i][2]) };
        bool front = false;
        for (int f = 0; f < mesh.face_count; ++f) {
          if (mesh.face_numbers_by_face[f] == face) {
            front = CrystalRenderer::FaceFrontFacing(contact, &mesh.face_normals[f * 3], model_view);
            break;
          }
        }
        if (front) {
          ink->AddCircleFilled(point, UiPx(3), ImGui::GetColorU32(ImGuiCol_Text));
        } else {
          ink->AddCircle(point, UiPx(3), ImGui::GetColorU32(ImGuiCol_Text), 0, UiPx(1));
        }
        if (step_interaction && Contains(rect, point) && i < static_cast<int>(faces.size())) {
          if (contact_hover && press.action.empty() && !press.suppressed) {
            const double distance = std::hypot(point.x - contact_hover->x, point.y - contact_hover->y);
            // Nearest visible marker wins; exact ties retain the first literal step.
            if (distance < hit_distance) {
              hit_distance = distance;
              hit_step = i;
            }
          }
          const int pinned = frame.display.pinned_step;
          frame.steps->feedback.push_back([ink, rect, point, i, pinned, faces](int preview) {
            ink->PushClipRect(rect.min, rect.max, true);
            if (i == pinned) {
              ink->AddRect(Plus(point, ImVec2(-UiPx(5), -UiPx(5))), Plus(point, ImVec2(UiPx(5), UiPx(5))),
                           kComparisonBlue, 0, 0, UiPx(2));
            }
            if (i == preview) {
              ink->AddCircle(point, UiPx(8), kComparisonOrange, 0, UiPx(2));
              const auto text = "Preview " + StepLabel(faces, i);
              ink->AddText(Plus(point, ImVec2(UiPx(10), -ImGui::GetTextLineHeight())),
                           ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
            }
            ink->PopClipRect();
          });
        }
        if (frame.display.crystal_face_labels) {
          label(point, "F" + std::to_string(face));
        }
      }
      if (hit_step >= 0) {
        frame.steps->preview = hit_step;
        comp::DrawValueTooltip(
            StepLabel(faces, hit_step) +
            "\nNearest contact; coincident ties use the earliest step.\nUse the optical table to disambiguate.");
      }
    }
  }
  comp::DrawFrameCompass(rect, view.data(), world_frame);
  ink->PopClipRect();
  ReserveCanvas(rect);
}
}  // namespace lumice::gui::views
