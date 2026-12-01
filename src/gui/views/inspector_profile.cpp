#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
constexpr float kProfileFooter = 44, kPlotTop = 28, kPlotBottom = 20, kPlotMinHeight = 80;
double Value(const presenter::ProfileSummary& profile, int metric, int wavelength = -1, bool caustic = false) {
  const auto& optics = wavelength >= 0 && wavelength < static_cast<int>(profile.wavelengths.size()) ?
                           profile.wavelengths[wavelength] :
                           profile.main;
  const double unavailable = std::numeric_limits<double>::quiet_NaN();
  if (!profile.context_valid) {
    return unavailable;
  }
  switch (metric) {
    case 0:
      return profile.log_rho.value;
    case 1:
      return optics.valid && optics.area_status == 0 ? optics.area : unavailable;
    case 2:
      return optics.valid ? optics.transmission : unavailable;
    case 3:
      return profile.geometry.status == 1 ?
                 (caustic ? profile.geometry.lateral_beta : profile.geometry.inverse_normal_jacobian) :
                 unavailable;
    default:
      return unavailable;
  }
}
int ProfileCurveIndex(const InspectorFrame& frame) {
  const auto* selected = SelectedCurve(frame);
  const bool fiber = frame.display.profile == InspectorProfile::kFiber;
  if (selected && presenter::InspectorCurveSelectable(*selected) &&
      (selected->layer == presenter::CurveLayer::kFiber) == fiber) {
    return frame.model.Selection().arc->curve;
  }
  const auto& curves = frame.model.Curves().curves;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    if ((curves[i].layer == presenter::CurveLayer::kFiber) == fiber && presenter::InspectorCurveSelectable(curves[i])) {
      return i;
    }
  }
  return -1;
}
}  // namespace

float InspectorProfileMinHeight() {
  const float gap = ImGui::GetStyle().ItemSpacing.y;
  // Three command rows, the canvas title, footer, axis insets and a usable plot.
  return 3 * (ImGui::GetFrameHeight() + gap) + ImGui::GetTextLineHeight() + gap +
         UiPx(kProfileFooter + kPlotTop + kPlotBottom + kPlotMinHeight);
}

void DrawInspectorProfile(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const comp::Command sources[]{ { "arc", "Arc", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                   frame.display.profile == InspectorProfile::kArc },
                                 { "fiber", "3D Fiber", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                   frame.display.profile == InspectorProfile::kFiber } };
  if (auto edit = comp::DrawCommands("profile_source", { sources, 2 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kProfile, *edit == "arc" ? 0 : 1));
  }
  const char* keys[]{ "rho", "area", "transmission", "geometry" };
  const char* names[]{ "log rho", "A_P", "T_P", "1/J or curvature" };
  comp::Command metrics[4];
  for (int i = 0; i < 4; ++i) {
    metrics[i] = { keys[i], names[i], nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.metric == i };
  }
  if (auto edit = comp::DrawCommands("metric", { metrics, 4 })) {
    for (int i = 0; i < 4; ++i) {
      if (*edit == keys[i]) {
        edits.push_back(ModeEdit(InspectorEdit::Kind::kMetric, i));
      }
    }
  }
  const int index = ProfileCurveIndex(frame);
  if (index < 0) {
    ImGui::TextWrapped(frame.display.profile == InspectorProfile::kFiber ?
                           "No Fiber yet. Pick a sky point, or select an arc node and expand its Fiber." :
                           "No forward arc for this skeleton. Random requires a real sky-point query.");
    return;
  }
  const auto& curve = frame.model.Curves().curves[index];
  // Stable previous/next curve controls avoid a giant unbounded command strip.
  const comp::Command branches[]{ { "previous", "Previous curve" }, { "next", "Next curve" } };
  if (auto branch = comp::DrawCommands("profile_branch", { branches, 2 })) {
    const auto& curves = frame.model.Curves().curves;
    const int step = *branch == "next" ? 1 : -1;
    for (int count = 1; count <= static_cast<int>(curves.size()); ++count) {
      const int candidate =
          (index + step * count + static_cast<int>(curves.size()) * 2) % static_cast<int>(curves.size());
      if (presenter::InspectorCurveSelectable(curves[candidate]) &&
          (curves[candidate].layer == presenter::CurveLayer::kFiber) ==
              (frame.display.profile == InspectorProfile::kFiber)) {
        auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, candidate);
        edits.push_back(edit);
        break;
      }
    }
  }
  const bool caustic = curve.kind == LUMICE_ANALYZE_CAUSTIC_2D;
  const char* quantity =
      frame.display.metric == 3 ? (caustic ? "Lateral curvature beta" : "1/J") : names[frame.display.metric];
  const std::string title = std::string(presenter::CurveName(curve.kind)) + " / " + quantity;
  const auto rect = Canvas(title.c_str(), UiPx(kProfileFooter));
  CanvasBackground(rect);
  const auto found = frame.data.profiles.find(index);
  if (found == frame.data.profiles.end()) {
    CanvasText(rect, "Select this native curve to evaluate its physical profile.");
    const comp::Command load{ "load", "Evaluate profile" };
    ReserveCanvas(rect);
    if (comp::DrawCommands("load_profile", { &load, 1 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kArcNode, index));
    }
    return;
  }
  const auto& data = found->second;
  if (data.error != LUMICE_OK) {
    CanvasText(rect, "Profile refused: C API error " + std::to_string(data.error));
    ReserveCanvas(rect);
    return;
  }
  double x_min = std::numeric_limits<double>::infinity(), x_max = -x_min, y_min = x_min, y_max = -x_min;
  for (int i = 0; i < static_cast<int>(curve.nodes.size()) && i < static_cast<int>(data.nodes.size()); ++i) {
    const auto& node = curve.nodes[i];
    if (std::isfinite(node.arclength)) {
      x_min = std::min(x_min, node.arclength);
      x_max = std::max(x_max, node.arclength);
    }
    if (!data.nodes[i].profile) {
      continue;
    }
    for (int wave = -1; wave < static_cast<int>(frame.input.wavelength_indices.size()); ++wave) {
      if (wave >= 0 && (frame.display.metric != 2 ||
                        (wave != 0 && wave + 1 != static_cast<int>(frame.input.wavelength_indices.size())))) {
        continue;
      }
      const double y = Value(*data.nodes[i].profile, frame.display.metric, wave, caustic);
      if (std::isfinite(y)) {
        y_min = std::min(y_min, y);
        y_max = std::max(y_max, y);
      }
    }
  }
  if (!std::isfinite(y_min) || !std::isfinite(x_min)) {
    CanvasText(rect, "No finite values for this quantity. Non-finite density or geometry is not plotted as zero.");
    ReserveCanvas(rect);
    return;
  }
  if (x_max <= x_min) {
    x_max = x_min + 1;
  }
  if (y_max <= y_min) {
    y_max = y_min + std::max(1.0, std::abs(y_min) * 0.05);
  }
  const comp::CanvasRect plot{ Plus(rect.min, ImVec2(UiPx(56), UiPx(kPlotTop))),
                               Plus(rect.max, ImVec2(-UiPx(12), -UiPx(kPlotBottom))) };
  if (Width(plot) <= 1 || Height(plot) <= 1) {
    CanvasText(rect, "Resize this pane to inspect the profile.");
    ReserveCanvas(rect);
    return;
  }
  auto project = [&](double x, double y) {
    return Plus(plot.min, ImVec2(static_cast<float>((x - x_min) / (x_max - x_min) * Width(plot)),
                                 static_cast<float>((y_max - y) / (y_max - y_min) * Height(plot))));
  };
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  ink->AddText(rect.min, ImGui::GetColorU32(ImGuiCol_Text), Number(y_max).c_str());
  ink->AddText(ImVec2(rect.min.x, plot.max.y - UiPx(12)), ImGui::GetColorU32(ImGuiCol_Text), Number(y_min).c_str());
  ink->AddLine(plot.min, ImVec2(plot.min.x, plot.max.y), ImGui::GetColorU32(ImGuiCol_Border));
  ink->AddLine(ImVec2(plot.min.x, plot.max.y), plot.max, ImGui::GetColorU32(ImGuiCol_Border));
  const comp::InputRoute route{ "scrub", plot };
  const auto event = comp::RouteCanvasInput("profile_scrub", plot, { { &route, 1 } }, press);
  if (event.phase == comp::CanvasPhase::kPress || event.phase == comp::CanvasPhase::kHeld || event.stationary_release) {
    const double target =
        x_min + std::clamp((event.position.x - plot.min.x) / Width(plot), 0.0f, 1.0f) * (x_max - x_min);
    int best = -1;
    double distance = std::numeric_limits<double>::infinity();
    for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
      const double delta = std::abs(curve.nodes[i].arclength - target);
      if (std::isfinite(delta) && delta < distance) {
        distance = delta;
        best = i;
      }
    }
    if (best >= 0) {
      auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, index);
      edit.node = best;
      edits.push_back(edit);
    }
  }
  std::vector<std::vector<comp::ScreenNode>> storage;
  for (const auto& segment : curve.segments) {
    storage.emplace_back();
    for (int i = segment.start_idx;
         i <= segment.end_idx && i < static_cast<int>(curve.nodes.size()) && i < static_cast<int>(data.nodes.size());
         ++i) {
      if (i < 0) {
        continue;
      }
      const double y = data.nodes[i].profile ? Value(*data.nodes[i].profile, frame.display.metric, -1, caustic) :
                                               std::numeric_limits<double>::quiet_NaN();
      storage.back().push_back({ project(curve.nodes[i].arclength, y),
                                 comp::NodeHit{ static_cast<uint64_t>(index), static_cast<size_t>(i) } });
    }
  }
  std::vector<comp::ScreenRun> runs;
  for (size_t i = 0; i < storage.size(); ++i) {
    runs.push_back({ { storage[i].data(), storage[i].size() }, curve.segments[i].kind == 1 });
  }
  std::vector<comp::EventMark> marks;
  for (const auto& mark : curve.events) {
    const auto point = project(mark.value.arclength, y_min);
    marks.push_back({ point });
    ink->AddText(ImVec2(point.x + UiPx(3), plot.min.y), ImGui::GetColorU32(ImGuiCol_TextDisabled), mark.label.c_str());
  }
  comp::CurveCursor cursor;
  if (frame.model.Selection().arc) {
    const auto selection = *frame.model.Selection().arc;
    cursor.selected = comp::NodeHit{ static_cast<uint64_t>(selection.curve), static_cast<size_t>(selection.node) };
  }
  comp::DrawCurveInk(plot, { runs.data(), runs.size() }, { marks.data(), marks.size() }, cursor, {});
  if (frame.display.metric == 2 && !frame.input.wavelength_indices.empty()) {
    const int last = static_cast<int>(frame.input.wavelength_indices.size()) - 1;
    const int comparison_count = last == 0 ? 1 : 2;
    for (int comparison = 0; comparison < comparison_count; ++comparison) {
      const int wave = comparison == 0 ? 0 : last;
      const ImU32 color = wave == 0 ? kComparisonOrange : kComparisonBlue;
      for (const auto& segment : curve.segments) {
        for (int i = segment.start_idx + 1; i <= segment.end_idx && i < static_cast<int>(data.nodes.size()); ++i) {
          if (i <= 0 || i >= static_cast<int>(curve.nodes.size()) || !data.nodes[i - 1].profile ||
              !data.nodes[i].profile) {
            continue;
          }
          const auto a = project(curve.nodes[i - 1].arclength, Value(*data.nodes[i - 1].profile, 2, wave));
          const auto b = project(curve.nodes[i].arclength, Value(*data.nodes[i].profile, 2, wave));
          if (Finite(a) && Finite(b)) {
            ink->AddLine(a, b, color, UiPx(2));
          }
        }
      }
      const std::string label = "n=" + Number(frame.input.wavelength_indices[wave]);
      const ImVec2 start = Plus(plot.min, ImVec2(UiPx(wave == 0 ? 8 : 144), UiPx(8)));
      ink->AddLine(start, Plus(start, ImVec2(UiPx(12), 0)), color, UiPx(2));
      ink->AddText(Plus(start, ImVec2(UiPx(16), -UiPx(6))), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
    }
  }
  ink->PopClipRect();
  ReserveCanvas(rect);
  ImGui::TextDisabled("Native %s arclength [rad]: %s .. %s",
                      curve.layer == presenter::CurveLayer::kFiber ? "SO(3)" : "Euler", Number(x_min).c_str(),
                      Number(x_max).c_str());
  ImGui::TextDisabled("Drag to select; gaps/non-finite values are not interpolated. Main n=%s",
                      Number(frame.input.refractive_index).c_str());
}
}  // namespace lumice::gui::views
