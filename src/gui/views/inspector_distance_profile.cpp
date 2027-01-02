#include "gui/views/inspector_distance_profile.hpp"

#include <algorithm>
#include <cmath>

#include "gui/components/form_layout.hpp"
#include "gui/theme.hpp"
#include "gui/views/inspector_spatial_density.hpp"
#include "implot.h"

namespace lumice::gui::views {
namespace {
InspectorEdit Edit(InspectorEdit::Kind kind, bool enabled = false) {
  InspectorEdit edit;
  edit.kind = kind;
  edit.enabled = enabled;
  return edit;
}
void Brush(InspectorEdits& edits, double lower_m, double upper_m) {
  auto edit = Edit(InspectorEdit::Kind::kDistanceBrush);
  edit.vector = { lower_m, upper_m, 0 };
  edits.push_back(edit);
}
std::string Number(double value) {
  return presenter::LampDistanceNumber(value);
}
}  // namespace
void CreateInspectorPlotContext() {
  ImPlot::CreateContext();
}
void DestroyInspectorPlotContext() {
  DestroyInspectorDensityRenderer();
  ImPlot::DestroyContext();
}
void DrawInspectorDistanceProfile(const AnalyzeRuntime& runtime, components::PressCapture& press,
                                  presenter::LampQuerySlice& drag_start, InspectorEdits& edits) {
  using Kind = InspectorEdit::Kind;
  const auto* profile = runtime.DistanceProfile();
  if (!profile) {
    ImGui::TextWrapped("%s", runtime.LampPreviewStatus().c_str());
    press = {};
    return;
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Distance Profile");
  ImGui::SameLine();
  const bool log_axis = runtime.Display().distance_scale == presenter::LampDistanceScale::kLog;
  bool log_x = log_axis;
  if (Checkbox("Log distance", &log_x)) {
    edits.push_back(Edit(Kind::kDistanceScale, log_x));
    press = {};
  }
  ImGui::SameLine();
  ImGui::TextDisabled("(i)");
  components::ItemTooltip(
      "Whole Sky capture; a spatial box restricts the curve and its percentage denominator. Left-drag empty space to "
      "create, inside the interval to move, edges to resize. "
      "Right-drag also creates. Double-click empty space to reset; Esc cancels a drag. "
      "Invert selects outside the outlined interval. Numeric bounds also reach the tails. "
      "Contribution is normalized by emitted exposure, not Render brightness.");
  // A separate row keeps the exact bounds and both actions reachable in a narrow host.
  if (const auto lower =
          components::DrawDomainDouble("distance_lower", "Lower (m)", runtime.LampSlice().lower_m, 65, true)) {
    Brush(edits, *lower, runtime.LampSlice().upper_m);
  }
  ImGui::SameLine();
  if (const auto upper =
          components::DrawDomainDouble("distance_upper", "Upper (m)", runtime.LampSlice().upper_m, 65, true)) {
    Brush(edits, runtime.LampSlice().lower_m, *upper);
  }
  ImGui::SameLine();
  bool complement = runtime.LampSlice().complement;
  if (Checkbox("Invert", &complement)) {
    edits.push_back(Edit(Kind::kDistanceComplement, complement));
  }
  ImGui::SameLine();
  if (components::DrawAction("Reset")) {
    edits.push_back(Edit(Kind::kDistanceReset));
    press = {};
  }
  const auto query = runtime.LampQueryResult();
  const std::string selected = !query ? "updating" :
                               query->summary.has_estimate && std::isfinite(query->summary.selected.fraction.value) ?
                                        Number(100 * query->summary.selected.fraction.value) + "% of path" :
                                        "percentage unavailable";
  ImGui::TextWrapped("%s[%s, %s) m | %s%s", runtime.LampSlice().complement ? "Outside " : "",
                     Number(runtime.LampSlice().lower_m).c_str(),
                     std::isinf(runtime.LampSlice().upper_m) ? "infinity" : Number(runtime.LampSlice().upper_m).c_str(),
                     selected.c_str(), runtime.LampQueryBusy() ? " (updating)" : "");
  ImGui::TextDisabled("%s | %llu events / %llu roots", runtime.LampSlice().planes.empty() ? "Whole Sky" : "Spatial box",
                      static_cast<unsigned long long>(profile->summary.selected.events),
                      static_cast<unsigned long long>(profile->summary.attempted_roots));
  const auto range = presenter::LampDistanceAxisRange(*profile, runtime.Display().distance_scale);
  if (!range) {
    ImGui::TextWrapped("No finite interior bins on this axis. Log distance requires positive edges.");
    return;
  }
  const double first = (*range)[0], last = (*range)[1];
  ImGui::Dummy(ImVec2(0, UiPx(4)));
  if (ImPlot::BeginPlot("##lamp_distance", ImVec2(-1, std::max(UiPx(80), ImGui::GetContentRegionAvail().y)),
                        ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoInputs)) {
    const double maximum =
        presenter::LampDistancePlotMaximum(*profile, presenter::LampDistanceMetric::kContributionPerMeter);
    ImPlot::SetupAxes("Distance (m)", "Contrib. / m", ImPlotAxisFlags_Lock, ImPlotAxisFlags_Lock);
    ImPlot::SetupAxisScale(ImAxis_X1, log_axis ? ImPlotScale_Log10 : ImPlotScale_Linear);
    ImPlot::SetupAxisLimits(ImAxis_X1, first, last, ImGuiCond_Always);
    ImPlot::SetupAxisLimits(ImAxis_Y1, 0, maximum, ImGuiCond_Always);
    const double full = profile->summary.selected.contribution.value;
    if (std::isfinite(full) && full > 0) {
      ImPlot::SetupAxis(ImAxis_Y2, runtime.LampSlice().planes.empty() ? "Path % / m" : "Box % / m",
                        ImPlotAxisFlags_AuxDefault | ImPlotAxisFlags_Lock);
      ImPlot::SetupAxisLimits(ImAxis_Y2, 0, maximum * 100 / full, ImGuiCond_Always);
    }
    ImPlot::SetupFinish();
    const auto color = AccentColor();
    const ImVec4 selection_color{ 1.0f, 0.72f, 0.24f, 1.0f };
    const auto position = ImPlot::GetPlotPos(), size = ImPlot::GetPlotSize();
    const components::CanvasRect rect{ position, { position.x + size.x, position.y + size.y } };
    const auto& slice = runtime.LampSlice();
    const double lower_m = slice.lower_m, upper_m = slice.upper_m;
    const bool full_range = lower_m <= first && upper_m >= last;
    const auto edge_hit = [&](double bound, ImVec2 p) {
      return bound >= first && bound <= last && std::abs(ImPlot::PlotToPixels(bound, 0).x - p.x) <= UiPx(6);
    };
    const auto inside = [&](ImVec2 p) {
      const double m = ImPlot::PixelsToPlot(p).x;
      return !full_range && std::isfinite(upper_m) && lower_m >= first && upper_m <= last && m > lower_m && m < upper_m;
    };
    const components::InputRoute routes[]{
      { "lower", rect, ImGuiMouseButton_Left, 0, true, components::RouteKind::kOther, nullptr,
        [&](ImVec2 p) {
          return edge_hit(lower_m, p) &&
                 (!edge_hit(upper_m, p) || std::abs(ImPlot::PlotToPixels(lower_m, 0).x - p.x) <=
                                               std::abs(ImPlot::PlotToPixels(upper_m, 0).x - p.x));
        },
        ImGuiMouseCursor_ResizeEW },
      { "upper", rect, ImGuiMouseButton_Left, 0, true, components::RouteKind::kOther, nullptr,
        [&](ImVec2 p) { return edge_hit(upper_m, p); }, ImGuiMouseCursor_ResizeEW },
      { "move", rect, ImGuiMouseButton_Left, 0, true, components::RouteKind::kOther, nullptr, inside,
        ImGuiMouseCursor_ResizeAll },
      { "create",
        rect,
        ImGuiMouseButton_Left,
        0,
        true,
        components::RouteKind::kOther,
        nullptr,
        {},
        ImGuiMouseCursor_Hand },
      { "brush", rect, ImGuiMouseButton_Right },
    };
    const auto event = components::RouteCanvasInput("distance_brush", rect, { { routes, std::size(routes) } }, press);
    if (event.phase == components::CanvasPhase::kPress) {
      drag_start = slice;
      if (event.double_click && event.action == "create") {
        edits.push_back(Edit(Kind::kDistanceReset));
        press.action.clear();
        press.suppressed = true;
      }
    } else if (event.phase == components::CanvasPhase::kCancel) {
      Brush(edits, drag_start.lower_m, drag_start.upper_m);
    } else if ((event.phase == components::CanvasPhase::kHeld || event.phase == components::CanvasPhase::kRelease) &&
               press.moved) {
      const double origin = std::clamp(ImPlot::PixelsToPlot(press.origin).x, first, last);
      const double current = std::clamp(ImPlot::PixelsToPlot(event.position).x, first, last);
      if (event.action == "move") {
        const auto moved =
            presenter::TranslateLampDistance(drag_start, origin, current, *range, runtime.Display().distance_scale);
        Brush(edits, moved.lower_m, moved.upper_m);
      } else if (event.action == "lower") {
        Brush(edits, std::min(current, std::nextafter(drag_start.upper_m, 0.0)), drag_start.upper_m);
      } else if (event.action == "upper") {
        Brush(edits, drag_start.lower_m, std::max(current, std::nextafter(drag_start.lower_m, last)));
      } else {
        Brush(edits, origin, current);
      }
    }
    const auto shade = [&](double lo, double hi, const char* id) {
      lo = std::clamp(lo, first, last);
      hi = std::clamp(hi, first, last);
      if (hi > lo) {
        const double bounds[]{ lo, hi }, y[]{ maximum, maximum };
        ImPlot::SetNextFillStyle(selection_color, 0.16f);
        ImPlot::PlotShaded(id, bounds, y, 2, 0);
      }
    };
    if (slice.complement) {
      shade(first, lower_m, "##lower_selection");
      shade(upper_m, last, "##upper_selection");
    } else {
      shade(lower_m, upper_m, "##selection");
    }
    std::vector<double> x, y;
    for (const auto& bin : profile->interior) {
      x.insert(x.end(), { bin.lower_m, bin.upper_m });
      y.insert(y.end(), { bin.contribution_per_m, bin.contribution_per_m });
    }
    ImPlot::SetNextFillStyle(color, 0.035f);
    ImPlot::PlotShaded("##density_fill", x.data(), y.data(), static_cast<int>(x.size()), 0);
    ImPlot::SetNextLineStyle(color, UiPx(2));
    ImPlot::PlotLine("##density", x.data(), y.data(), static_cast<int>(x.size()));
    auto* draw = ImPlot::GetPlotDrawList();
    ImPlot::PushPlotClipRect();
    const bool crowded_handles =
        lower_m >= first && upper_m <= last &&
        std::abs(ImPlot::PlotToPixels(lower_m, 0).x - ImPlot::PlotToPixels(upper_m, 0).x) < UiPx(8);
    for (double bound : { lower_m, upper_m }) {
      if (bound >= first && bound <= last) {
        const auto px = ImPlot::PlotToPixels(bound, 0).x;
        const auto border = ImGui::GetColorU32(selection_color);
        draw->AddLine({ px, rect.min.y }, { px, rect.max.y }, IM_COL32(20, 22, 26, 230), UiPx(4));
        draw->AddLine({ px, rect.min.y }, { px, rect.max.y }, border, UiPx(2));
        // Keep endpoint handles visible even when a bound sits at the plot edge.
        const float handle_x = std::clamp(px, rect.min.x + UiPx(3), rect.max.x - UiPx(3));
        // Stagger crowded handles without changing their distance or the nearest-edge routing.
        const float handle_top = rect.min.y + UiPx(crowded_handles && bound == upper_m ? 22 : 6);
        const ImVec2 handle_min{ handle_x - UiPx(3), handle_top };
        const ImVec2 handle_max{ handle_x + UiPx(3), handle_top + UiPx(12) };
        draw->AddRectFilled(handle_min, handle_max, border, UiPx(2));
        draw->AddRect(handle_min, handle_max, IM_COL32(20, 22, 26, 230), UiPx(2));
      }
    }
    ImPlot::PopPlotClipRect();
    if (const auto mouse = components::CanvasHover()) {
      const bool edge = edge_hit(lower_m, *mouse) || edge_hit(upper_m, *mouse);
      const double mouse_m = std::clamp(ImPlot::PixelsToPlot(*mouse).x, first, last);
      for (const auto& bin : profile->interior) {
        if (mouse_m >= bin.lower_m && mouse_m < bin.upper_m) {
          components::DrawValueTooltip(
              Number(mouse_m) + " m | bin [" + Number(bin.lower_m) + ", " + Number(bin.upper_m) + ") m\n" +
              "Contribution / m " + Number(bin.contribution_per_m) +
              (runtime.LampSlice().planes.empty() ? " | Path % / m " : " | Box % / m ") +
              Number(100 * bin.fraction_per_m) + "\nBin " + Number(100 * bin.mass.fraction.value) + "% | Raw Y " +
              Number(bin.mass.y) + "\nSE / m " + Number(bin.standard_error_per_m) + " (estimate)\n" +
              (edge           ? "Drag to resize" :
               inside(*mouse) ? "Drag to move outlined interval" :
                                "Drag to create; double-click to reset") +
              "; Esc cancels");
          break;
        }
      }
    }
    ImPlot::EndPlot();
  }
}
void DrawInspectorDistanceReadouts(const AnalyzeRuntime& runtime) {
  const auto result = runtime.LampQueryResult();
  ImGui::TextWrapped("%s", runtime.LampPreviewStatus().c_str());
  if (result && result->error == LUMICE_OK && result->summary.status == LUMICE_LAMP_QUERY_COMPLETE &&
      result->summary.has_estimate) {
    const auto& summary = result->summary;
    if (result->spatial_distance_complement) {
      ImGui::TextWrapped("Inverted distance within box: covariance unavailable; derived SE is unavailable.");
    }
    ImGui::TextWrapped("Contribution %s | Raw Y %s", Number(summary.selected.contribution.value).c_str(),
                       Number(summary.selected.y).c_str());
    ImGui::TextWrapped("%llu selected events", static_cast<unsigned long long>(summary.selected.events));
  } else {
    ImGui::TextWrapped(runtime.SelectedLampBusy() || runtime.LampQueryBusy() ?
                           "Current range updating from the Whole Sky sample." :
                           "No current distance estimate.");
  }
  components::DrawSectionHeading("Sample");
  const auto sample = runtime.LampSample();
  if (sample && sample->valid && sample->status == LUMICE_LAMP_REPLAY_READY) {
    std::string literal;
    for (std::size_t i = 0; i < sample->count; ++i) {
      literal += (i ? "-" : "") + std::to_string(sample->literal[i]);
    }
    const auto norm = [](const double* p) { return std::hypot(p[0], std::hypot(p[1], p[2])); };
    double incident[3];
    for (int j = 0; j < 3; ++j) {
      incident[j] = sample->crystal_position[j] - sample->source[j];
    }
    ImGui::TextWrapped("Single real sample; not a mean pose.");
    ImGui::TextWrapped("Literal %s | %.2f nm", literal.c_str(), sample->wavelength);
    ImGui::TextWrapped("a %.6g m | b %.6g m", norm(incident), norm(sample->crystal_position));
    ImGui::TextWrapped("Optical weight %.6g", sample->optical_weight);
    ImGui::TextWrapped("Illustrative scale: 1 world unit / normalized body unit; not a finite-size optical path.");
  } else {
    ImGui::TextWrapped("%s", runtime.LampSampleBusy() ? "Inspecting saved event..." :
                                                        "Pick a real event in 3D Density or the crystal Sample menu.");
    if (sample) {
      ImGui::TextWrapped("Sample unavailable (replay status %d).", static_cast<int>(sample->status));
    }
  }
  if (components::DrawDisclosure("Outline diagnostics")) {
    ImGui::TextWrapped("%s", runtime.LampGeometryStatus().c_str());
    if (runtime.Snapshot().lamp) {
      ImGui::TextWrapped("%s", runtime.Snapshot().lamp->Diagnostics().c_str());
    }
  }
  if (result && components::DrawDisclosure("Sampling details")) {
    for (const auto& line : presenter::LampDistanceReadouts(result->summary)) {
      ImGui::TextWrapped("%s", line.c_str());
    }
  }
  if (const auto* profile = runtime.DistanceProfile()) {
    if (components::DrawDisclosure("Tails")) {
      ImGui::TextWrapped("[0, %s) m: %s", Number(profile->lower_tail.upper_m).c_str(),
                         presenter::LampDistanceMassText(profile->lower_tail.mass).c_str());
      ImGui::TextWrapped("[%s, infinity) m: %s", Number(profile->upper_tail.lower_m).c_str(),
                         presenter::LampDistanceMassText(profile->upper_tail.mass).c_str());
      ImGui::TextWrapped("Tails retain mass without a per-meter width. Exact bounds can include them.");
    }
  }
}
}  // namespace lumice::gui::views
