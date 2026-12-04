#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
constexpr double kLn10 = 2.302585092994045684;
constexpr float kPlotTop = 18, kPlotBottom = 20;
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
      return profile.log_rho.value / kLn10;  // The C API carries the natural logarithm; never exponentiate tails.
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
double LogValue(const presenter::ProfileSummary& profile, int metric, int wave, bool caustic) {
  const double value = Value(profile, metric, wave, caustic);
  return metric == 0                       ? value :
         value > 0 && std::isfinite(value) ? std::log10(value) :
                                             std::numeric_limits<double>::quiet_NaN();
}
std::array<ImU32, 6> Colors() {
  const auto bg = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
  const bool light = bg.x + bg.y + bg.z > 1.5f;
  // Fixed categorical slots, never reassigned when a factor is hidden. Values also have text readouts.
  return light ? std::array<ImU32, 6>{ IM_COL32(37, 125, 224, 255), IM_COL32(244, 114, 48, 255),
                                       IM_COL32(0, 184, 148, 255),  IM_COL32(242, 166, 0, 255),
                                       IM_COL32(236, 70, 71, 255),  IM_COL32(27, 100, 190, 255) } :
                 std::array<ImU32, 6>{ IM_COL32(51, 140, 237, 255), IM_COL32(231, 102, 36, 255),
                                       IM_COL32(0, 168, 136, 255),  IM_COL32(210, 142, 5, 255),
                                       IM_COL32(235, 98, 99, 255),  IM_COL32(120, 170, 255, 255) };
}
}  // namespace

float InspectorProfileMinHeight() {
  const auto gap = ImGui::GetStyle().ItemSpacing.y;
  return 2 * (ImGui::GetFrameHeight() + gap) + 2 * (ImGui::GetTextLineHeight() + gap) +
         std::max(UiPx(kPlotTop + kPlotBottom + 80), 5 * (ImGui::GetFrameHeight() + gap));
}

void DrawInspectorProfile(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const int index = InspectorProfileCurveIndex(frame.model, frame.display.profile, ActiveMemberFaces(frame));
  const auto& curves = frame.model.Curves().curves;
  const bool fiber = frame.display.profile == InspectorProfile::kFiber;
  const bool has_arc = std::any_of(curves.begin(), curves.end(), [](const auto& curve) {
    return curve.layer != presenter::CurveLayer::kFiber && presenter::InspectorCurveSelectable(curve);
  });
  const auto sky = frame.data.fiber_sky ? frame.data.fiber_sky : frame.model.Selection().sky;
  ImGui::AlignTextToFramePadding();
  if (fiber && sky) {
    const auto& p = *sky;
    const double alt = std::atan2(p[2], std::hypot(p[0], p[1])) * 180 / kInspectorPi;
    const double az = std::atan2(p[1], p[0]) * 180 / kInspectorPi;
    ImGui::Text("3D Fiber @ alt %.1f\xC2\xB0, az %.1f\xC2\xB0%s", alt, az,
                !frame.data.fiber_sky && frame.busy ? " / querying..." : "");
  } else {
    ImGui::TextUnformatted(fiber ? "3D Fiber / select a sky point" : "Arc");
  }
  if (!fiber || has_arc) {
    ImGui::SameLine();
    const auto* selected = SelectedCurve(frame);
    const comp::Command transition{ fiber ? "arc" : "fiber", fiber ? "Back to Arc" : "Inspect Fiber", nullptr,
                                    fiber || (selected && selected->layer != presenter::CurveLayer::kFiber &&
                                              presenter::InspectorCurveSelectable(*selected)) };
    if (comp::DrawCommands("profile_context", { &transition, 1 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kProfile, fiber ? 0 : 1));
    }
  }
  std::vector<std::string> labels, keys;
  std::vector<int> indices;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    if (!ActiveMemberCurve(frame, curves[i]) ||
        (curves[i].layer == presenter::CurveLayer::kFiber) != (frame.display.profile == InspectorProfile::kFiber)) {
      continue;
    }
    labels.push_back(std::string(presenter::CurveName(curves[i].kind)) + " #" +
                     std::to_string(curves[i].fiber_branch ? curves[i].fiber_branch->component_index : i) + " / " +
                     std::to_string(curves[i].nodes.size()) + " nodes");
    keys.push_back(std::to_string(i));
    indices.push_back(i);
  }
  std::vector<comp::Command> branches;
  const char* preview = "No native curves";
  for (size_t i = 0; i < indices.size(); ++i) {
    branches.push_back({ keys[i].c_str(), labels[i].c_str(), nullptr,
                         presenter::InspectorCurveSelectable(curves[indices[i]]), nullptr, comp::Command::Role::kChoice,
                         indices[i] == index });
    if (indices[i] == index) {
      preview = labels[i].c_str();
    }
  }
  if (auto choice =
          comp::DrawSelector("profile_branch", preview, { branches.data(), branches.size() },
                             std::max(UiPx(96), std::min(UiPx(240), ImGui::GetContentRegionAvail().x - UiPx(112))))) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kArcNode, indices[*choice]));
  }
  ImGui::SameLine();
  const comp::Command ranges[]{
    { "fit", "Fit", nullptr, true, nullptr, comp::Command::Role::kChoice, !frame.display.full_range },
    { "full", "Full", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.full_range }
  };
  if (auto choice = comp::DrawCommands("profile_range", { ranges, 2 })) {
    auto edit = ModeEdit(InspectorEdit::Kind::kRange, 0);
    edit.enabled = *choice == "full";
    edits.push_back(edit);
  }
  const bool caustic = index >= 0 && curves[index].kind == LUMICE_ANALYZE_CAUSTIC_2D;
  const char* names[]{ "\xCF\x81", "A", "T", caustic ? "curv" : "1/J" };
  const char* factor_keys[]{ "rho", "area", "transmission", "geometry" };
  const auto colors = Colors();
  const char* help[]{ "Orientation density (log10 rho)", "Path entry area A", "Path transmission T",
                      caustic ? "Lateral caustic curvature" : "Inverse normal Jacobian 1/J" };
  comp::Command factors[5];
  for (int i = 0; i < 4; ++i) {
    factors[i] = { factor_keys[i],
                   names[i],
                   nullptr,
                   true,
                   nullptr,
                   comp::Command::Role::kAction,
                   (frame.display.factors & (1u << i)) != 0,
                   help[i] };
  }
  factors[4] = {
    "rgb_tp", "RGB T", nullptr, true, nullptr, comp::Command::Role::kAction, frame.display.rgb_transmission
  };
  auto rect = Canvas("Profile factors / log10", ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y);
  // Budget the widest OFF chip using the live font, not an assumed UI scale.
  const float legend_width = ImGui::CalcTextSize("off: RGB T").x + 2 * ImGui::GetStyle().FramePadding.x;
  const auto legend_origin = ImVec2(rect.max.x - legend_width, rect.min.y);
  rect.max.x = std::max(rect.min.x + UiPx(32), legend_origin.x - ImGui::GetStyle().ItemSpacing.x);
  ImGui::SetCursorScreenPos(legend_origin);
  if (auto factor = comp::DrawCurveLegend("factors", { factors, 5 }, { colors.data(), 4 }, true)) {
    auto edit = ModeEdit(*factor == 4 ? InspectorEdit::Kind::kRgb : InspectorEdit::Kind::kFactor, *factor);
    edit.enabled = !frame.display.rgb_transmission;
    edits.push_back(edit);
  }
  ImGui::SetCursorScreenPos(rect.min);
  CanvasBackground(rect);
  const auto found = frame.data.profiles.find(index);
  if (index < 0 || found == frame.data.profiles.end() || found->second.error != LUMICE_OK) {
    const char* message = "Physical profile pending / unavailable.";
    if (fiber && index < 0) {
      message = !sky                  ? "Select an arc or click a sky point to query a Fiber." :
                !frame.data.fiber_sky ? (frame.busy ? "Querying Fiber..." : "Fiber query stopped / unavailable.") :
                frame.data.point.traces.curves.empty() ? "No Fiber branch found in finite search." :
                                                         "No selectable Fiber branch. See Diagnostics.";
    } else if (index < 0) {
      message = "No native arc. Click a sky point to query a Fiber.";
    }
    ImGui::SetCursorScreenPos(Plus(rect.min, ImVec2(UiPx(8), UiPx(8))));
    ImGui::TextWrapped("%s", message);
    ReserveCanvas(rect);
    return;
  }
  const auto& curve = curves[index];
  const auto& data = found->second;
  const char* coordinate =
      curve.layer == presenter::CurveLayer::kFiber ? "SO(3) arclength [rad]" : "Euler arclength [rad]";
  double x_min = std::numeric_limits<double>::infinity(), x_max = -x_min;
  std::vector<double> values;
  const int last_wave = static_cast<int>(frame.input.wavelength_indices.size()) - 1;
  const int series_count = frame.display.rgb_transmission && last_wave >= 0 ? (last_wave == 0 ? 5 : 6) : 4;
  auto enabled = [&](int series) { return series >= 4 || (frame.display.factors & (1u << series)); };
  auto value = [&](int node, int series) {
    return node >= 0 && node < static_cast<int>(data.nodes.size()) && data.nodes[node].profile ?
               LogValue(*data.nodes[node].profile, series < 4 ? series : 2,
                        series < 4  ? -1 :
                        series == 4 ? 0 :
                                      last_wave,
                        caustic) :
               std::numeric_limits<double>::quiet_NaN();
  };
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    const double x = curve.nodes[i].arclength;
    if (!std::isfinite(x)) {
      continue;
    }
    x_min = std::min(x_min, x);
    x_max = std::max(x_max, x);
    for (int s = 0; s < series_count; ++s) {
      const double y = value(i, s);
      if (enabled(s) && std::isfinite(y)) {
        values.push_back(y);
      }
    }
  }
  if (!std::isfinite(x_min)) {
    CanvasText(rect, "No finite native arclength.");
    ReserveCanvas(rect);
    return;
  }
  if (x_max <= x_min) {
    x_max = x_min + 1;
  }
  double y_min = -1, y_max = 1;
  if (!values.empty()) {
    const auto bounds = std::minmax_element(values.begin(), values.end());
    y_min = *bounds.first;
    y_max = *bounds.second;
    if (!frame.display.full_range) {
      y_min = std::max(y_min, y_max - 12);
    }
    const double pad = std::max(0.25, (y_max - y_min) * 0.05);
    y_min = std::floor(y_min - pad);
    y_max = std::ceil(y_max + pad);
  }
  const comp::CanvasRect plot{ Plus(rect.min, ImVec2(UiPx(48), UiPx(kPlotTop))),
                               Plus(rect.max, ImVec2(-UiPx(12), -UiPx(kPlotBottom))) };
  if (Width(plot) <= 1 || Height(plot) <= 1) {
    ReserveCanvas(rect);
    return;
  }
  auto project = [&](double x, double y) {
    return Plus(plot.min, ImVec2(static_cast<float>((x - x_min) / (x_max - x_min) * Width(plot)),
                                 static_cast<float>((y_max - y) / (y_max - y_min) * Height(plot))));
  };
  const comp::InputRoute route{ "scrub", plot };
  const auto event = comp::RouteCanvasInput("profile_scrub", plot, { { &route, 1 } }, press);
  const auto hover = comp::CanvasHover();
  auto nearest = [&](float screen_x) {
    const double target = x_min + std::clamp((screen_x - plot.min.x) / Width(plot), 0.0f, 1.0f) * (x_max - x_min);
    int best = -1;
    double distance = std::numeric_limits<double>::infinity();
    for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
      const double delta = std::abs(curve.nodes[i].arclength - target);
      if (std::isfinite(delta) && delta < distance) {
        distance = delta;
        best = i;
      }
    }
    return best;
  };
  if (event.phase == comp::CanvasPhase::kPress || event.phase == comp::CanvasPhase::kHeld || event.stationary_release) {
    const int best = nearest(event.position.x);
    if (best >= 0) {
      auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, index);
      edit.node = best;
      edits.push_back(edit);
    }
  }
  auto* ink = ImGui::GetWindowDrawList();
  const auto text = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  ink->PushClipRect(rect.min, rect.max, true);
  for (int tick = 0; tick <= 4; ++tick) {
    const double y = y_min + (y_max - y_min) * tick / 4;
    const auto point = project(x_min, y);
    ink->AddLine(point, ImVec2(plot.max.x, point.y), ImGui::GetColorU32(ImGuiCol_Border));
    ink->AddText(ImVec2(rect.min.x + UiPx(2), point.y - UiPx(7)), text, Number(y).c_str());
  }
  ink->AddText(ImVec2(plot.min.x, plot.max.y + UiPx(2)), text, Number(x_min).c_str());
  const auto end_label = Number(x_max);
  ink->AddText(ImVec2(plot.max.x - ImGui::CalcTextSize(end_label.c_str()).x, plot.max.y + UiPx(2)), text,
               end_label.c_str());
  ink->PushClipRect(plot.min, plot.max, true);
  for (int s = 0; s < series_count; ++s) {
    if (!enabled(s)) {
      continue;
    }
    for (const auto& segment : curve.segments) {
      for (int i = std::max(0, segment.start_idx); i <= segment.end_idx && i < static_cast<int>(curve.nodes.size());
           ++i) {
        const auto b = project(curve.nodes[i].arclength, value(i, s));
        if (!Finite(b)) {
          continue;
        }
        // Point-image is a sky-projection classification, not a break in native SO(3) arclength.
        if (segment.start_idx == segment.end_idx) {
          ink->AddCircle(b, UiPx(3), colors[s]);
        } else if (i > segment.start_idx) {
          const auto a = project(curve.nodes[i - 1].arclength, value(i - 1, s));
          if (Finite(a)) {
            ink->AddLine(a, b, colors[s], UiPx(2));
          }
        }
      }
    }
  }
  if (frame.model.Selection().arc && frame.model.Selection().arc->curve == index) {
    const int node = frame.model.Selection().arc->node;
    if (node >= 0 && node < static_cast<int>(curve.nodes.size())) {
      const float x = project(curve.nodes[node].arclength, y_max).x;
      ink->AddLine(ImVec2(x, plot.min.y), ImVec2(x, plot.max.y), ImGui::GetColorU32(ImGuiCol_Text), UiPx(1.5));
    }
  }
  if (hover) {
    for (float y = plot.min.y; y < plot.max.y; y += UiPx(8)) {
      ink->AddLine(ImVec2(hover->x, y), ImVec2(hover->x, std::min(y + UiPx(4), plot.max.y)), text);
    }
  }
  ink->PopClipRect();
  for (int s = 4; s < series_count; ++s) {
    const auto label_origin = Plus(plot.min, ImVec2(UiPx(8 + (s - 4) * 116), UiPx(16)));
    ink->AddLine(label_origin, Plus(label_origin, ImVec2(UiPx(12), 0)), colors[s], UiPx(2));
    ink->AddText(Plus(label_origin, ImVec2(UiPx(16), -UiPx(7))), ImGui::GetColorU32(ImGuiCol_Text),
                 s == 4 ? "Red T" : "Blue T");
  }
  for (size_t i = 0; i < curve.events.size(); ++i) {
    const auto& mark = curve.events[i];
    const float x = project(mark.value.arclength, y_max).x;
    if (!std::isfinite(x)) {
      continue;
    }
    ink->AddTriangleFilled(ImVec2(x, plot.min.y), ImVec2(x - UiPx(3), plot.min.y + UiPx(5)),
                           ImVec2(x + UiPx(3), plot.min.y + UiPx(5)), text);
    // Stagger exact events instead of overwriting coincident labels.
    ink->AddText(ImVec2(x + UiPx(3), rect.min.y + UiPx((i % 2) * 12)), text, mark.label.c_str());
  }
  ink->PopClipRect();
  if (hover) {
    const int node = nearest(hover->x);
    if (node >= 0) {
      const double target = x_min + (hover->x - plot.min.x) / Width(plot) * (x_max - x_min);
      std::string tooltip = std::string(coordinate) + ": " + Number(target) + "\nNative #" + std::to_string(node) +
                            " at " + Number(curve.nodes[node].arclength, " rad");
      if (node < static_cast<int>(data.nodes.size()) && data.nodes[node].profile) {
        for (int s = 0; s < series_count; ++s) {
          if (!enabled(s)) {
            continue;
          }
          const int wave = s == 4 ? 0 : last_wave;
          tooltip += "\n" +
                     std::string(s == 0 ? "log10 rho" :
                                 s < 4  ? names[s] :
                                 s == 4 ? "Red T" :
                                          "Blue T") +
                     (s >= 4 ? " (n=" + Number(frame.input.wavelength_indices[wave]) + ")" : "") + " = " +
                     Number(Value(*data.nodes[node].profile, s < 4 ? s : 2, s < 4 ? -1 : wave, caustic));
        }
      } else {
        tooltip += "\nProfile unavailable";
      }
      comp::DrawValueTooltip(tooltip);
    }
  }
  ReserveCanvas(rect);
  ImGui::TextDisabled("%s; gaps stay empty.%s", coordinate, frame.display.full_range ? "" : " Fit: upper 12 decades.");
}
}  // namespace lumice::gui::views
