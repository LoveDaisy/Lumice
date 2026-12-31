#include "gui/views/inspector_distance_profile.hpp"

#include <algorithm>
#include <cmath>

#include "gui/theme.hpp"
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
}  // namespace
void CreateInspectorPlotContext() {
  ImPlot::CreateContext();
}
void DestroyInspectorPlotContext() {
  ImPlot::DestroyContext();
}
void DrawInspectorDistanceProfile(const AnalyzeRuntime& runtime, components::PressCapture& press,
                                  InspectorEdits& edits) {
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
  std::array<components::Command, 4> metrics{};
  const char* keys[]{ "contribution", "y_per_m", "fraction", "energy" };
  for (int metric = 0; metric < static_cast<int>(metrics.size()); ++metric) {
    const auto value = static_cast<presenter::LampDistanceMetric>(metric);
    metrics[metric] = { keys[metric],
                        presenter::DistanceMetricLabel(value),
                        nullptr,
                        true,
                        nullptr,
                        components::Command::Role::kChoice,
                        value == runtime.Display().distance_metric };
  }
  if (const auto metric =
          components::DrawSelector("distance_metric", presenter::DistanceMetricLabel(runtime.Display().distance_metric),
                                   { metrics.data(), metrics.size() }, UiPx(190))) {
    auto edit = Edit(Kind::kDistanceMetric);
    edit.index = *metric;
    edits.push_back(edit);
  }
  bool log_x = runtime.Display().distance_scale == presenter::LampDistanceScale::kLog;
  ImGui::SameLine();
  if (Checkbox("Log distance", &log_x)) {
    edits.push_back(Edit(Kind::kDistanceScale, log_x));
  }
  ImGui::SameLine();
  ImGui::TextDisabled("(i)");
  components::ItemTooltip(
      "Whole Sky, independent of discovery region. Right-drag to select a distance range; "
      "left-drag its edges. Invert selects distances outside the range. Reset restores all distances. "
      "Linear/log changes re-bin the retained sample, preserving the filter. "
      "SE bars are estimates, not confidence bounds; missing SE is unavailable. "
      "Details and sampling status are in Text Information.");
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Distance Range");
  ImGui::SameLine();
  if (const auto lower_m =
          components::DrawDomainDouble("distance_lower", "Lower (m)", runtime.LampSlice().lower_m, 75)) {
    Brush(edits, *lower_m, runtime.LampSlice().upper_m);
  }
  ImGui::SameLine();
  if (const auto upper_m =
          components::DrawDomainDouble("distance_upper", "Upper (m)", runtime.LampSlice().upper_m, 75)) {
    Brush(edits, runtime.LampSlice().lower_m, *upper_m);
  }
  ImGui::SameLine();
  bool complement = runtime.LampSlice().complement;
  if (Checkbox("Invert", &complement)) {
    edits.push_back(Edit(Kind::kDistanceComplement, complement));
  }
  ImGui::SameLine();
  if (components::DrawAction("Reset")) {
    edits.push_back(Edit(Kind::kDistanceReset));
  }
  const auto tails = "Outside plot: lower Y " + std::to_string(profile->lower_tail.mass.y) + "; upper Y " +
                     std::to_string(profile->upper_tail.mass.y);
  if (profile->lower_tail.mass.y > 0 || profile->upper_tail.mass.y > 0) {
    ImGui::TextUnformatted(tails.c_str());
  } else {
    ImGui::TextDisabled("Outside plot: no sampled energy");
  }
  if (profile->interior.empty()) {
    ImGui::TextUnformatted("No finite interior bins.");
    return;
  }
  const auto range = presenter::LampDistanceAxisRange(*profile, runtime.Display().distance_scale);
  if (!range) {
    ImGui::TextWrapped(
        "Log distance requires positive interior edges. Use linear distance for a bin starting at zero.");
    return;
  }
  const double first = (*range)[0], last = (*range)[1];
  if (ImPlot::BeginPlot("##lamp_distance", ImVec2(-1, std::max(UiPx(120), ImGui::GetContentRegionAvail().y)),
                        ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect)) {
    ImPlot::SetupAxes("b (m)", presenter::DistanceMetricLabel(runtime.Display().distance_metric));
    ImPlot::SetupAxisScale(ImAxis_X1, log_x ? ImPlotScale_Log10 : ImPlotScale_Linear);
    ImPlot::SetupAxisLimits(ImAxis_X1, first, last, ImGuiCond_Always);
    ImPlot::SetupAxisLimits(ImAxis_Y1, 0,
                            presenter::LampDistancePlotMaximum(*profile, runtime.Display().distance_metric),
                            ImGuiCond_Always);
    std::vector<double> x, y, centers, values, errors;
    for (const auto& bin : profile->interior) {
      const auto value = presenter::DistanceValue(bin, runtime.Display().distance_metric);
      x.insert(x.end(), { bin.lower_m, bin.upper_m });
      y.insert(y.end(), { value.value, value.value });
      if (std::isfinite(value.standard_error)) {
        centers.push_back((bin.lower_m + bin.upper_m) / 2);
        values.push_back(value.value);
        errors.push_back(value.standard_error);
      }
    }
    ImPlot::PlotLine("Reference bins", x.data(), y.data(), static_cast<int>(x.size()));
    if (!errors.empty()) {
      ImPlot::PlotErrorBars("SE", centers.data(), values.data(), errors.data(), static_cast<int>(errors.size()));
    }
    double lower_m = runtime.LampSlice().lower_m, upper_m = runtime.LampSlice().upper_m;
    const ImVec4 color = ImGui::GetStyle().Colors[ImGuiCol_PlotHistogram];
    bool changed = false;
    if (lower_m >= first && lower_m <= last) {
      changed |= ImPlot::DragLineX(1, &lower_m, color);
    }
    if (upper_m >= first && upper_m <= last) {
      changed |= ImPlot::DragLineX(2, &upper_m, color);
    }
    if (changed) {
      Brush(edits, lower_m, upper_m);
    }
    const auto position = ImPlot::GetPlotPos(), size = ImPlot::GetPlotSize();
    const components::CanvasRect rect{ position, { position.x + size.x, position.y + size.y } };
    const components::InputRoute route{ "brush", rect, ImGuiMouseButton_Right };
    const auto event = components::RouteCanvasInput("distance_brush", rect, { { &route, 1 } }, press);
    if (event.phase == components::CanvasPhase::kHeld || event.phase == components::CanvasPhase::kRelease) {
      const double start_m = std::clamp(ImPlot::PixelsToPlot(press.origin).x, first, last);
      const double end_m = std::clamp(ImPlot::PixelsToPlot(event.position).x, first, last);
      Brush(edits, start_m, end_m);
    }
    const double mouse_m = std::clamp(ImPlot::GetPlotMousePos().x, first, last);
    const auto limits = ImPlot::GetPlotLimits();
    const auto shade = [&](double lo, double hi, const char* id) {
      lo = std::clamp(lo, first, last);
      hi = std::clamp(hi, first, last);
      if (hi > lo) {
        const double bounds[]{ lo, hi }, shade_y[]{ limits.Y.Max, limits.Y.Max };
        ImPlot::SetNextFillStyle(color, 0.12f);
        ImPlot::PlotShaded(id, bounds, shade_y, 2, 0);
      }
    };
    if (complement) {
      shade(first, lower_m, "Lower complement");
      shade(upper_m, last, "Upper complement");
    } else {
      shade(lower_m, upper_m, "Selected shell");
    }
    if (components::CanvasHover() && press.action.empty()) {
      for (const auto& bin : profile->interior) {
        if (mouse_m >= bin.lower_m && mouse_m < bin.upper_m) {
          components::DrawValueTooltip("[" + std::to_string(bin.lower_m) + ", " + std::to_string(bin.upper_m) +
                                       ") m\n" + presenter::LampDistanceMassText(bin.mass));
          break;
        }
      }
    }
    ImPlot::EndPlot();
  }
}
void DrawInspectorDistanceReadouts(const AnalyzeRuntime& runtime) {
  ImGui::TextWrapped("%s", runtime.LampPreviewStatus().c_str());
  ImGui::TextWrapped("Distance Range: %s[%.5g, %.5g) m (Whole Sky)", runtime.LampSlice().complement ? "outside " : "",
                     runtime.LampSlice().lower_m, runtime.LampSlice().upper_m);
  ImGui::TextWrapped(
      "Right-drag to select; left-drag interval edges. Tails retain mass without a per-meter width. "
      "Raw Y metrics have no supplied SE; missing SE is unavailable, never zero.");
  if (const auto* profile = runtime.DistanceProfile()) {
    ImGui::TextWrapped("Reference profile: %s[%.5g, %.5g) m", profile->reference_slice.complement ? "outside " : "",
                       profile->reference_slice.lower_m, profile->reference_slice.upper_m);
    ImGui::TextWrapped("Lower tail [0, %.5g) m: %s", profile->lower_tail.upper_m,
                       presenter::LampDistanceMassText(profile->lower_tail.mass).c_str());
    ImGui::TextWrapped("Upper tail [%.5g, infinity) m: %s", profile->upper_tail.lower_m,
                       presenter::LampDistanceMassText(profile->upper_tail.mass).c_str());
  }
  if (const auto result = runtime.LampQueryResult()) {
    for (const auto& line : presenter::LampDistanceReadouts(result->summary)) {
      ImGui::TextWrapped("%s", line.c_str());
    }
  } else {
    ImGui::TextWrapped(
        "Current distance range readouts pending. The reference profile is retained while reducing the pinned "
        "capture.");
  }
}
}  // namespace lumice::gui::views
