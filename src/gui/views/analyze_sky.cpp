#include "gui/components/picture_input.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "gui/viz_palette.hpp"
#include "include/lumice_render.h"

namespace lumice::gui::views {
namespace {
struct SkyProjection {
  const LUMICE_AnnotationView& view;
  comp::CanvasRect rect;
  float sx, sy;
  ImVec2 operator()(const double* sky) const {
    // Analytic sky positions cross into the renderer's propagation-direction contract.
    const float direction[]{ -static_cast<float>(sky[0]), -static_cast<float>(sky[1]), -static_cast<float>(sky[2]) };
    float x = 0, y = 0;
    int valid = 0;
    if (LUMICE_ProjectDirection(&view, direction, &x, &y, &valid) != LUMICE_OK || !valid) {
      return { NAN, NAN };
    }
    return { rect.min.x + x / sx, rect.min.y + y / sy };
  }
  bool Connected(ImVec2 a, ImVec2 b) const {
    if (!Finite(a) || !Finite(b) || std::abs(a.x - b.x) > Width(rect) / 2 || std::abs(a.y - b.y) > Height(rect) / 2) {
      return false;
    }
    // Dual fisheye charts never join across their hemisphere boundary, even at
    // the touching disc rims where the screen-space jump can be arbitrarily small.
    const bool dual = (view.lens_type >= LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA &&
                       view.lens_type <= LUMICE_LENS_TYPE_DUAL_FISHEYE_STEREOGRAPHIC) ||
                      view.lens_type == LUMICE_LENS_TYPE_DUAL_FISHEYE_ORTHOGRAPHIC;
    const float middle = (rect.min.x + rect.max.x) / 2;
    return !dual || (a.x < middle) == (b.x < middle);
  }
};

void BlurEnvelope(const InspectorFrame& frame, int index, const presenter::Curve& curve, const SkyProjection& project) {
  const auto profile = frame.data.profiles.find(index);
  if (!frame.display.blur || profile == frame.data.profiles.end()) {
    return;
  }
  const auto& nodes = profile->second.nodes;
  auto* ink = ImGui::GetWindowDrawList();
  for (const auto& segment : curve.segments) {
    if (segment.kind == 1) {  // A point image has no curve-normal envelope.
      continue;
    }
    ImVec2 previous_upper{}, previous_lower{};
    int previous_index = -2;
    for (int i = segment.start_idx + 1; i <= segment.end_idx; ++i) {
      if (i <= 0 || i >= static_cast<int>(curve.nodes.size()) || i >= static_cast<int>(nodes.size()) ||
          !nodes[i].raw_blur || !presenter::InspectorBlurEnvelopeValid(*nodes[i].raw_blur)) {
        continue;
      }
      const auto& u = curve.nodes[i - 1].sky;
      const auto& v = curve.nodes[i].sky;
      if (!project.Connected(project(u), project(v))) {
        continue;
      }
      // Unit-sphere great-circle normal; the tolerance is dimensionless.
      const double normal[]{ u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
      const double norm = std::hypot(normal[0], std::hypot(normal[1], normal[2]));
      const double sigma = nodes[i].raw_blur->sigma_perp;
      if (norm < 1e-10) {
        continue;
      }
      double upper[3], lower[3];
      for (int j = 0; j < 3; ++j) {
        upper[j] = v[j] * std::cos(sigma) + normal[j] / norm * std::sin(sigma);
        lower[j] = v[j] * std::cos(sigma) - normal[j] / norm * std::sin(sigma);
      }
      auto up = project(upper), down = project(lower);
      if (!project.Connected(up, down)) {
        continue;
      }
      if (previous_index == i - 1) {
        if ((up.x - down.x) * (previous_upper.x - previous_lower.x) +
                (up.y - down.y) * (previous_upper.y - previous_lower.y) <
            0) {
          std::swap(up, down);
        }
        if (project.Connected(up, previous_upper) && project.Connected(down, previous_lower)) {
          ink->AddQuadFilled(previous_upper, up, down, previous_lower, viz::kBlurFill);
          ink->AddLine(previous_upper, up, viz::kBlurBoundary, UiPx(1));
          ink->AddLine(previous_lower, down, viz::kBlurBoundary, UiPx(1));
        }
      }
      previous_upper = up;
      previous_lower = down;
      previous_index = i;
    }
  }
}

std::string SkyLocation(const double* sky) {
  return "altitude " + Number(std::atan2(sky[2], std::hypot(sky[0], sky[1])) * 180 / kInspectorPi) + " deg / azimuth " +
         Number(std::atan2(sky[1], sky[0]) * 180 / kInspectorPi) + " deg";
}

void Chromatic(const InspectorFrame& frame, const SkyProjection& project, comp::PickRequest pick,
               comp::CanvasTooltip& hover) {
  if (!frame.display.chromatic || !CurrentDetails(frame)) {
    return;
  }
  auto* ink = ImGui::GetWindowDrawList();
  for (const auto& shift : frame.data.selected.chromatic) {
    if (!shift.raw || !shift.raw->available) {
      continue;
    }
    const auto red = project(shift.raw->red.node.sky), blue = project(shift.raw->blue.node.sky);
    if (!project.Connected(red, blue)) {
      continue;
    }
    ink->AddLine(red, blue, viz::kDispersionLink, UiPx(1));
    ink->AddCircle(red, UiPx(4), viz::kDispersionRed, 0, UiPx(2));
    ink->AddRect(Plus(blue, ImVec2(-UiPx(4), -UiPx(4))), Plus(blue, ImVec2(UiPx(4), UiPx(4))), viz::kDispersionBlue, 0,
                 0, UiPx(2));
    const std::string label =
        shift.internal_index < 0 ? "Position dispersion" : "TIR turn " + std::to_string(shift.internal_index);
    if (pick.hovered) {
      hover.Consider(pick.position, red, red, label + " / Red endpoint", 2, UiPx(8));
      hover.Consider(pick.position, blue, blue, label + " / Blue endpoint", 2, UiPx(8));
    }
  }
}
}  // namespace

void DrawAnalyzeSky(const InspectorFrame& frame, const LUMICE_AnnotationView& view, comp::CanvasRect rect, float sx,
                    float sy, comp::PickRequest pick, InspectorEdits& edits, bool show_arc_curves) {
  const SkyProjection project{ view, rect, sx, sy };
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  const auto selection = frame.model.Selection().arc;
  comp::CurveCursor cursor;
  if (selection) {
    cursor.selected = comp::NodeHit{ static_cast<uint64_t>(selection->curve), static_cast<size_t>(selection->node) };
  }
  std::optional<comp::NodeHit> hit;
  comp::CanvasTooltip hover;
  const auto& curves = frame.model.Curves().curves;
  for (int c = 0; c < static_cast<int>(curves.size()); ++c) {
    const auto& curve = curves[c];
    if (!frame.model.LayerVisible(curve.layer) || !presenter::InspectorCurveSelectable(curve)) {
      continue;
    }
    BlurEnvelope(frame, c, curve, project);
    if (!show_arc_curves) {
      continue;
    }
    std::vector<std::vector<comp::ScreenNode>> storage;
    std::vector<bool> point_images;
    for (const auto& segment : curve.segments) {
      const bool point_image = segment.kind == 1 || curve.layer == presenter::CurveLayer::kFiber;
      storage.emplace_back();
      point_images.push_back(point_image);
      for (int n = std::max(0, segment.start_idx); n <= segment.end_idx && n < static_cast<int>(curve.nodes.size());
           ++n) {
        if (curve.layer == presenter::CurveLayer::kFiber &&
            n != (selection && selection->curve == c ? selection->node : segment.start_idx)) {
          continue;
        }
        const auto point = project(curve.nodes[n].sky);
        if (!Finite(point) || (!storage.back().empty() && !project.Connected(storage.back().back().position, point))) {
          storage.emplace_back();
          point_images.push_back(point_image);
        }
        if (Finite(point)) {
          storage.back().push_back({ point, comp::NodeHit{ static_cast<uint64_t>(c), static_cast<size_t>(n) } });
        }
      }
    }
    std::string label;
    for (int face : frame.model.Curves().members[curve.member_index].faces) {
      label += (label.empty() ? "" : "-") + std::to_string(face);
    }
    label += " / ";
    label += presenter::CurveName(curve.kind);
    // Describe the hovered native locus; other loci/members may contain genuine arcs.
    const bool point_only = frame.model.Curves().dimension == 2 && !curve.segments.empty() &&
                            std::all_of(curve.segments.begin(), curve.segments.end(),
                                        [](const auto& segment) { return segment.kind == 1; });
    if (point_only) {
      label += " / This locus: 2D image (point-image singularity only; no 1D fold caustic)";
    }
    std::vector<comp::ScreenRun> runs;
    for (size_t i = 0; i < storage.size(); ++i) {
      runs.push_back({ { storage[i].data(), storage[i].size() }, point_images[i], label });
    }
    std::vector<comp::EventMark> marks;
    for (const auto& mark : curve.events) {
      if (mark.value.kind == LUMICE_ANALYZE_TIR_ONSET && !frame.display.tir_markers) {
        continue;
      }
      marks.push_back({ project(mark.value.sky), 0, comp::EventKind::kDiamond, false,
                        label + " / " + mark.label + " / s=" + Number(mark.value.arclength) + " / " +
                            SkyLocation(mark.value.sky) });
    }
    if (selection && selection->curve == c && frame.display.tir_markers) {
      const auto profile = frame.data.profiles.find(c);
      if (profile != frame.data.profiles.end()) {
        for (const auto& e : profile->second.spectral_events) {
          const auto point = project(e.node.sky);
          const bool active = HighlightedEvent(frame) == &e;
          marks.push_back({ point, SpectralColor(e.wavelength_index, frame.input.wavelength_indices.size()),
                            SpectralGlyph(e.wavelength_index, frame.input.wavelength_indices.size()), active,
                            "TIR onset / " + SpectralLabel(e, frame.input.wavelength_indices.size()), 4 });
          if (active && Finite(point)) {
            ink->AddText(Plus(point, ImVec2(UiPx(14), UiPx(4))), ImGui::GetColorU32(ImGuiCol_Text),
                         SpectralLabel(e, frame.input.wavelength_indices.size()).c_str());
          }
        }
      }
    }
    const comp::CurveInkStyle style{ selection && selection->curve == c ? viz::kArcActive : viz::kArc,
                                     viz::kArcSelected };
    if (auto result = comp::DrawCurveInk(rect, { runs.data(), runs.size() }, { marks.data(), marks.size() }, cursor,
                                         pick, style, &hover)) {
      hit = result;
    }
  }
  Chromatic(frame, project, pick, hover);
  // Independent Fiber sky cursor is a diamond + crosshair, never the cone's ring/dot.
  const bool fiber_cursor =
      !selection || (show_arc_curves && curves[selection->curve].layer == presenter::CurveLayer::kFiber);
  if (fiber_cursor && frame.model.Selection().sky) {
    const auto point = project(frame.model.Selection().sky->data());
    if (Finite(point)) {
      if (pick.hovered) {
        hover.Consider(pick.position, point, point,
                       "Fiber sky cursor / " + SkyLocation(frame.model.Selection().sky->data()), 2, UiPx(10));
      }
      const float r = UiPx(7);
      const auto color = viz::kArcSelected;
      ink->AddQuad({ point.x, point.y - r }, { point.x + r, point.y }, { point.x, point.y + r },
                   { point.x - r, point.y }, color, UiPx(1.5f));
      ink->AddLine({ point.x - r * 1.5f, point.y }, { point.x + r * 1.5f, point.y }, color);
      ink->AddLine({ point.x, point.y - r * 1.5f }, { point.x, point.y + r * 1.5f }, color);
    }
  }
  ink->PopClipRect();
  if (frame.busy) {
    comp::DrawPictureBusy(rect, pick.hovered, pick.position);
  }
  if (!hover.text.empty()) {
    comp::DrawValueTooltip(hover.text);
  }
  if (pick.admitted) {
    if (hit) {
      auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, static_cast<int>(hit->curve));
      edit.node = static_cast<int>(hit->node);
      edits.push_back(edit);
    } else {
      const int x = static_cast<int>((pick.position.x - rect.min.x) * sx);
      const int y = static_cast<int>((pick.position.y - rect.min.y) * sy);
      float direction[3];
      int valid = 0;
      if (LUMICE_UnprojectPixel(&view, x, y, direction, &valid) == LUMICE_OK && valid) {
        auto edit = ModeEdit(InspectorEdit::Kind::kSkyPoint, 0);
        std::transform(direction, direction + 3, edit.vector.begin(), [](float value) { return -value; });
        // Unprojection is float; the analytic sky-point contract requires a unit
        // direction in double precision, not a float-rounded vector cast to double.
        const double norm = std::hypot(edit.vector[0], edit.vector[1], edit.vector[2]);
        if (std::isfinite(norm) && norm > std::numeric_limits<double>::min()) {
          for (auto& value : edit.vector) {
            value /= norm;
          }
          edits.push_back(edit);
        }
      }
    }
  }
}
}  // namespace lumice::gui::views
