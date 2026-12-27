#include "gui/components/form_layout.hpp"
#include "gui/inspector_overlay_commands.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
constexpr float kPlotTop = 18, kPlotBottom = 20;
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

void DrawRadialProfile(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Radial I(delta)");
  if (presenter::RecommendSkeleton(frame.input.law).family != presenter::Skeleton::kRandom) {
    ImGui::SameLine();
    comp::DrawStatusText(WarningTextColor(), ICON_FA_TRIANGLE_EXCLAMATION);
    comp::ItemTooltip(
        "Haar SO(3) reference: the radial curve assumes uniformly random orientations. "
        "Sky Density still uses the active non-uniform pose law.");
  }
  InfoIcon("radial_help",
           "Single literal path, Haar SO(3) radiance per steradian. No multiplicity scaling.\n"
           "Click/drag delta to synchronize the sky ring, body-incidence contour and exact meridian crystal.");
  const comp::Command ranges[]{
    { "fit", "Fit", nullptr, true, nullptr, comp::Command::Role::kChoice, !frame.display.full_range },
    { "full", "Full", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.full_range }
  };
  if (auto choice = comp::DrawCommands("profile_range", { ranges, 2 })) {
    auto edit = ModeEdit(InspectorEdit::Kind::kRange, 0);
    edit.enabled = *choice == "full";
    edits.push_back(edit);
  }
  const auto grazing = inspector_overlays::Grazing(frame.display, frame.model, frame.input);
  const comp::Command overlays[]{ grazing[0], grazing[1],
                                  inspector_overlays::Describe(
                                      InspectorEdit::Kind::kOpticalBounds, frame.display, frame.model,
                                      "Show optical bounds and closed critical rings on the profile and Sky Map.") };
  if (const auto key =
          comp::DrawOverlayMenu("profile_overlays", { overlays, std::size(overlays) }, "Overlays###profile_overlays")) {
    if (const auto edit = inspector_overlays::Edit(*key, { overlays, std::size(overlays) })) {
      edits.push_back(*edit);
    }
  }
  const char* names[]{ "Total (I)", "<A>", "T_bar_A", "I_R / I_B" };
  const char* keys[]{ "total", "area", "transmission", "rgb_tp" };
  const int slots[]{ 4, 1, 2, 5 };
  auto colors = Colors();
  colors[4] = ImGui::GetColorU32(ImGuiCol_Text);
  std::vector<comp::Command> legend;
  std::vector<ImU32> swatches;
  for (int i = 0; i < 4; ++i) {
    legend.push_back({ keys[i], names[i], nullptr, true, nullptr, comp::Command::Role::kAction,
                       i == 3 ? frame.display.rgb_transmission : (frame.display.factors & (1u << slots[i])) != 0 });
    swatches.push_back(i == 3 ? viz::kDispersionRed : colors[slots[i]]);
  }
  if (auto picked =
          comp::DrawCurveLegend("factors", { legend.data(), legend.size() }, { swatches.data(), swatches.size() })) {
    const int slot = slots[*picked];
    auto edit = ModeEdit(slot == 5 ? InspectorEdit::Kind::kRgb : InspectorEdit::Kind::kFactor, slot);
    edit.enabled = !frame.display.rgb_transmission;
    edits.push_back(edit);
  }
  const auto rect = Canvas("delta [deg] / log10 / single-path Haar reference");
  CanvasBackground(rect);
  if (!frame.data.radial || frame.data.radial->error != LUMICE_OK || frame.data.radial->summary.stop_requested) {
    CanvasText(rect, frame.busy ? "Radial analysis pending" : "Radial analysis unavailable / stopped");
    ReserveCanvas(rect);
    return;
  }
  const auto& data = *frame.data.radial;
  const auto& r = data.summary;
  if (r.rank_zero) {
    std::string message = "Point mass at sun (delta = 0 deg). No finite radiance density.";
    for (const auto& f : data.features) {
      if (f.value.kind == 0) {
        message += "\nTotal Haar mean A*T = " + Number(f.value.mass);
      }
    }
    CanvasText(rect, message);
    ReserveCanvas(rect);
    return;
  }
  const double xmin = r.domain_min_rad, xmax = r.domain_max_rad;
  if (!std::isfinite(xmin) || !std::isfinite(xmax) || xmax <= xmin || data.bins.empty()) {
    CanvasText(rect, "No finite radial domain / bins. See Radial Summary.");
    ReserveCanvas(rect);
    return;
  }
  std::vector<presenter::InspectorPlotSample> samples;
  std::vector<double> xs;
  const auto log = [](double v) { return v > 0 ? std::log10(v) : NAN; };
  const int n = static_cast<int>(data.bins.size());
  for (int i = 0; i < n; ++i) {
    const auto& b = data.bins[i];
    presenter::InspectorPlotSample sample{};
    // Radial has no rho/geometry factors: those fit-only slots carry the two
    // spectral radiances without concatenating unrelated x-coordinate runs.
    sample.log_values = { r.wavelength_count > 0 ? log(data.wavelength_bins[i].radiance) : NAN, log(b.mean_area),
                          log(b.effective_transmission),
                          r.wavelength_count > 0 ?
                              log(data.wavelength_bins[(r.wavelength_count - 1) * n + i].radiance) :
                              NAN,
                          log(b.radiance) };
    samples.push_back(sample);
    xs.push_back(b.delta_center_rad);
  }
  const unsigned fit_factors = (frame.display.factors & 22u) | (frame.display.rgb_transmission ? 9u : 0u);
  const auto axis = presenter::InspectorLeftAxis(samples, xs, fit_factors, frame.display.full_range);
  const comp::CanvasRect plot{ Plus(rect.min, ImVec2(UiPx(48), UiPx(kPlotTop))),
                               Plus(rect.max, ImVec2(-UiPx(12), -UiPx(kPlotBottom))) };
  if (Width(plot) <= 1 || Height(plot) <= 1) {
    ReserveCanvas(rect);
    return;
  }
  auto project = [&](double x, double y) {
    return ImVec2(plot.min.x + static_cast<float>((x - xmin) / (xmax - xmin) * Width(plot)),
                  plot.max.y - static_cast<float>(axis.Normalize(y) * Height(plot)));
  };
  const comp::InputRoute route{ "scrub", plot };
  const auto event = comp::RouteCanvasInput("profile_scrub", plot, { { &route, 1 } }, press);
  const auto hover = comp::CanvasHover();
  auto* ink = ImGui::GetWindowDrawList();
  const auto text = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  ink->PushClipRect(rect.min, rect.max, true);
  const int stride = std::max(
      1, static_cast<int>(std::ceil((axis.upper - axis.lower) * ImGui::GetTextLineHeight() * 1.4 / Height(plot))));
  for (int tick = static_cast<int>(axis.lower); tick <= axis.upper; tick += stride) {
    const float y = project(xmin, tick).y;
    ink->AddLine({ plot.min.x, y }, { plot.max.x, y }, ImGui::GetColorU32(ImGuiCol_Border));
    ink->AddText({ rect.min.x + UiPx(2), y - ImGui::GetTextLineHeight() / 2 }, text,
                 ("1e" + std::to_string(tick)).c_str());
  }
  const auto end_label = Number(xmax * 180 / kInspectorPi, " deg");
  ink->AddText({ plot.min.x, plot.max.y + UiPx(2) }, text, Number(xmin * 180 / kInspectorPi).c_str());
  ink->AddText({ plot.max.x - ImGui::CalcTextSize(end_label.c_str()).x, plot.max.y + UiPx(2) }, text,
               end_label.c_str());
  ink->PushClipRect(plot.min, plot.max, true);
  for (int series : { 4, 1, 2, 5, 6 }) {
    if (series < 5 ? !(frame.display.factors & (1u << series)) :
                     (!frame.display.rgb_transmission || r.wavelength_count < 1)) {
      continue;
    }
    auto value = [&](int i) {
      return series < 5 ? samples[i].log_values[series] :
                          log(data.wavelength_bins[(series == 5 ? 0 : r.wavelength_count - 1) * n + i].radiance);
    };
    const ImU32 color = series == 5 ? viz::kDispersionRed : series == 6 ? viz::kDispersionBlue : colors[series];
    for (int i = 1; i < n; ++i) {
      std::array<double, 2> a{ xs[i - 1], axis.Normalize(value(i - 1)) }, b{ xs[i], axis.Normalize(value(i)) };
      if (presenter::ClipInspectorSegment(a, b)) {
        const auto start = project(a[0], axis.lower + a[1] * (axis.upper - axis.lower));
        const auto end = project(b[0], axis.lower + b[1] * (axis.upper - axis.lower));
        if (series == 6 || series == 2) {
          if ((i / 3) % 2 == 0) {
            ink->AddLine(start, end, color, UiPx(2));
          }
        } else {
          ink->AddLine(start, end, color, UiPx(series == 4 ? 2.5 : 2));
        }
      }
    }
  }
  auto reference = [&](double delta, ImU32 color, bool dashed) {
    if (!std::isfinite(delta)) {
      return;
    }
    const auto a = project(delta, axis.lower), b = project(delta, axis.upper);
    if (dashed) {
      comp::DrawDashedCanvasLine(plot, a, b, color, UiPx(1));
    } else {
      ink->AddLine(a, b, color);
    }
  };
  for (int i = 0; i < static_cast<int>(data.features.size()); ++i) {
    const auto& f = data.features[i].value;
    if (presenter::RadialFeatureVisible(f, frame.display.optical_bounds)) {
      reference(f.delta_rad, f.kind == 3 ? (f.color == 0 ? viz::kDispersionBlue : viz::kDispersionRed) : viz::kArc,
                f.kind == 2 && !f.corridor_open);
    }
  }
  for (const double bound : { r.corridor_min_rad, r.corridor_max_rad }) {
    if (r.has_corridor_open && presenter::RadialCoincidentRing(data, bound) < 0) {
      reference(bound, viz::kArc, true);
    }
  }
  if (frame.display.optical_bounds && r.has_optical_domain) {
    reference(r.optical_min_rad, text, true);
    reference(r.optical_max_rad, text, true);
  }
  reference(frame.data.radial_delta_rad, viz::kArcActive, false);
  ink->PopClipRect();
  ink->PopClipRect();
  if (hover || event.phase == comp::CanvasPhase::kPress || event.phase == comp::CanvasPhase::kHeld ||
      event.stationary_release) {
    const float x = hover ? hover->x : event.position.x;
    double delta = xmin + std::clamp((x - plot.min.x) / Width(plot), 0.0f, 1.0f) * (xmax - xmin);
    int feature = -1;
    double distance = UiPx(7);
    for (int i = 0; i < static_cast<int>(data.features.size()); ++i) {
      const auto& f = data.features[i].value;
      const double d = std::abs(project(f.delta_rad, axis.upper).x - x);
      if (presenter::RadialFeatureVisible(f, frame.display.optical_bounds) && d < distance) {
        distance = d;
        feature = i;
      }
    }
    if (feature >= 0) {
      delta = data.features[feature].value.delta_rad;
    }
    if (event.phase == comp::CanvasPhase::kPress || event.phase == comp::CanvasPhase::kHeld ||
        event.stationary_release) {
      auto edit = ModeEdit(InspectorEdit::Kind::kRadialCursor, feature);
      edit.vector[0] = delta;
      edits.push_back(edit);
    }
    if (hover) {
      const auto bin = std::min_element(data.bins.begin(), data.bins.end(), [&](const auto& a, const auto& b) {
        return std::abs(a.delta_center_rad - delta) < std::abs(b.delta_center_rad - delta);
      });
      comp::DrawValueTooltip(presenter::RadialFeatureLabel(data, feature) +
                             "\ndelta = " + Number(delta * 180 / kInspectorPi, " deg") +
                             "\nTotal (I) = " + Number(bin->radiance) + "\n<A> = " + Number(bin->mean_area) +
                             "\nT_bar_A = " + Number(bin->effective_transmission));
      comp::DrawDashedCanvasLine(plot, { x, plot.min.y }, { x, plot.max.y }, text, UiPx(1));
    }
  }
  ReserveCanvas(rect);
}
}  // namespace

float InspectorProfileMinHeight() {
  const auto gap = ImGui::GetStyle().ItemSpacing.y;
  return 3 * (ImGui::GetFrameHeight() + gap) + 2 * (ImGui::GetTextLineHeight() + gap) +
         std::max(UiPx(kPlotTop + kPlotBottom + 80), 6 * (ImGui::GetFrameHeight() + gap));
}

void DrawInspectorProfile(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  if (RadialMode(frame)) {
    DrawRadialProfile(frame, press, edits);
    return;
  }
  const int index = InspectorProfileCurveIndex(frame.model, frame.display.profile, ActiveMemberFaces(frame));
  const auto& curves = frame.model.Curves().curves;
  const bool fiber = frame.display.profile == InspectorProfile::kFiber;
  const bool tir = index >= 0 && curves[index].tir;
  const bool collapsed = index >= 0 && curves[index].kind == LUMICE_ANALYZE_COLLAPSED_2D;
  const bool family_fiber = collapsed && curves[index].collapsed_fiber;
  const bool has_arc = std::any_of(curves.begin(), curves.end(), [](const auto& curve) {
    return curve.layer != presenter::CurveLayer::kFiber && presenter::InspectorCurveSelectable(curve);
  });
  // fiber_sky identifies the completed SO(3) query, not the current Q^2 section.
  const auto sky = !family_fiber && frame.data.fiber_sky ? frame.data.fiber_sky : frame.model.Selection().sky;
  ImGui::AlignTextToFramePadding();
  if (fiber && sky) {
    const auto& p = *sky;
    const double alt = std::atan2(p[2], std::hypot(p[0], p[1])) * 180 / kInspectorPi;
    const double az = std::atan2(p[1], p[0]) * 180 / kInspectorPi;
    const auto membership = index >= 0 ? curves[index].fiber_membership : presenter::FiberDomainMembership::kUnknown;
    const char* title = family_fiber || membership == presenter::FiberDomainMembership::kInFamily ? "Fiber (Q^2)" :
                        membership == presenter::FiberDomainMembership::kOffFamily ? "Off-family SO(3) Fiber" :
                                                                                     "Full SO(3) Fiber";
    ImGui::Text("%s @ alt %.1f\xC2\xB0, az %.1f\xC2\xB0%s", title, alt, az,
                !family_fiber && !frame.data.fiber_sky && frame.busy ? " / querying..." : "");
  } else {
    ImGui::TextUnformatted(fiber ? "3D Fiber / select a sky point" : tir ? "TIR / local sheet" : "Arc");
  }
  InfoIcon("profile_gestures",
           "Click or drag on the plot to scrub the cursor across Sky Map, u-Sphere, and 3D Crystal.\n"
           "Click legend items to show/hide curves.");
  if (!fiber || has_arc || frame.data.radial) {
    ImGui::SameLine();
    const auto* selected = SelectedCurve(frame);
    const comp::Command transition{ fiber ? "arc" : "fiber",
                                    fiber ? (frame.data.radial ? "Back to Radial" : "Back to Arc") : "Inspect Fiber",
                                    nullptr,
                                    fiber || (selected && selected->layer != presenter::CurveLayer::kFiber &&
                                              presenter::InspectorCurveSelectable(*selected)),
                                    "Select an arc node first.",
                                    comp::Command::Role::kAction,
                                    false,
                                    fiber ? "Return to the saved arc cursor." :
                                            "Inspect orientations at this sky direction." };
    if (comp::DrawCommands("profile_context", { &transition, 1 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kProfile, fiber ? 0 : 1));
    }
  }
  std::vector<std::string> labels, keys;
  std::vector<int> indices;
  for (const int i : presenter::InspectorCurveOrder(curves)) {
    if (!ActiveMemberCurve(frame, curves[i]) ||
        (curves[i].layer == presenter::CurveLayer::kFiber) != (frame.display.profile == InspectorProfile::kFiber)) {
      continue;
    }
    labels.push_back(presenter::InspectorCurveLabel(curves, i) + " / " + std::to_string(curves[i].nodes.size()) +
                     " nodes");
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
    auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, indices[*choice]);
    edit.node = -1;
    edits.push_back(edit);
  }
  ImGui::SameLine();
  const comp::Command ranges[]{ { "fit", "Fit", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                  !frame.display.full_range, "Fit axes to the visible factors." },
                                { "full", "Full", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                  frame.display.full_range, "Show the wider dynamic range, including deep tails." } };
  if (auto choice = comp::DrawCommands("profile_range", { ranges, 2 })) {
    auto edit = ModeEdit(InspectorEdit::Kind::kRange, 0);
    edit.enabled = *choice == "full";
    edits.push_back(edit);
  }
  if (!fiber && collapsed) {
    ImGui::SameLine();
    Toggle("collapsed_density", "Weighted density", frame.display.collapsed_density,
           InspectorEdit::Kind::kCollapsedDensity, edits);
    comp::ItemTooltip("Switch between whole-fiber average and measure-weighted arc density.");
  }
  const auto grazing = inspector_overlays::Grazing(frame.display, frame.model, frame.input);
  const comp::Command overlays[]{
    grazing[0], grazing[1],
    inspector_overlays::Describe(InspectorEdit::Kind::kTirMarkers, frame.display, frame.model,
                                 "Legacy onset markers; independent of critical-angle arcs."),
    inspector_overlays::Describe(InspectorEdit::Kind::kLayer, frame.display, frame.model,
                                 "Dashed critical-angle contours on the sky."),
    inspector_overlays::Describe(InspectorEdit::Kind::kCorridorWalls, frame.display, frame.model,
                                 "Dotted geometry only; no picks, list entries or profiles.")
  };
  if (const auto key =
          comp::DrawOverlayMenu("profile_overlays", { overlays, std::size(overlays) }, "Overlays###profile_overlays")) {
    if (const auto edit = inspector_overlays::Edit(*key, { overlays, std::size(overlays) })) {
      edits.push_back(*edit);
    }
  }
  comp::ItemTooltip("Choose profile overlays, including TIR onset markers.");
  const bool point_image = index >= 0 && presenter::InspectorPointImage(curves[index]);
  const bool caustic = index >= 0 && curves[index].kind == LUMICE_ANALYZE_CAUSTIC_2D;
  const char* names[]{ "\xCF\x81", collapsed && !family_fiber ? "<A>" : "A",
                       collapsed && !family_fiber ? "T_bar_A" : "T",
                       tir                                                          ? "1/|J|" :
                       caustic                                                      ? "Fold" :
                       index >= 0 && curves[index].kind == LUMICE_ANALYZE_FAMILY_1D ? "1/sigma1" :
                                                                                      "1/J",
                       collapsed ? (family_fiber                    ? "AT" :
                                    frame.display.collapsed_density ? "Density" :
                                                                      "<AT>") :
                                   "Total" };
  const char* factor_keys[]{ "rho", "area", "transmission", "geometry", "total", "rgb_tp" };
  auto colors = Colors();
  colors[4] = ImGui::GetColorU32(ImGuiCol_Text);  // Total is a stronger, neutral stroke.
  const char* help[]{ "Orientation density",
                      "Path aperture",
                      "Path transmission",
                      caustic ? "Fold concentration 1/(sigma1 * sqrt(|beta|))" :
                      index >= 0 && curves[index].kind == LUMICE_ANALYZE_FAMILY_1D ? "Inverse speed 1/sigma1" :
                                                                                     "Inverse normal Jacobian 1/J",
                      tir ? "One local sheet rho*A*T/|J| under free-coordinate dq; not line density or BandSum" :
                            "Total contribution (product of available factors)",
                      "Independent right axis: T_B/T_R" };
  std::vector<comp::Command> factors;
  std::vector<ImU32> legend_colors;
  std::vector<int> slots;
  for (int i = 0; i < 6; ++i) {
    if (tir && i == 5) {
      continue;  // No new spectral trace or comparison factor is implied for TIR pieces.
    }
    if ((point_image && i == 3) || (collapsed && ((!family_fiber && i == 0) || i == 3))) {
      continue;
    }
    slots.push_back(i);
    factors.push_back({ factor_keys[i], i == 5 ? "T_B/T_R" : names[i], nullptr, true, nullptr,
                        comp::Command::Role::kAction,
                        i == 5 ? frame.display.rgb_transmission : (frame.display.factors & (1u << i)) != 0, help[i] });
    legend_colors.push_back(colors[i]);
  }
  auto rect = Canvas(tir                            ? "Local sheet rho*A*T/|J| (dq) / log10" :
                     frame.display.rgb_transmission ? "Total + components / log10 | right: T_B/T_R" :
                                                      "Total + components / log10",
                     ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y);
  const float legend_width = ImGui::CalcTextSize("off: T_B/T_R").x + 2 * ImGui::GetStyle().FramePadding.x;
  const auto legend_origin = ImVec2(rect.max.x - legend_width, rect.min.y);
  rect.max.x = std::max(rect.min.x + UiPx(32), legend_origin.x - ImGui::GetStyle().ItemSpacing.x);
  ImGui::SetCursorScreenPos(legend_origin);
  if (auto factor = comp::DrawCurveLegend("factors", { factors.data(), factors.size() },
                                          { legend_colors.data(), legend_colors.size() }, true)) {
    const int slot = slots[*factor];
    auto edit = ModeEdit(slot == 5 ? InspectorEdit::Kind::kRgb : InspectorEdit::Kind::kFactor, slot);
    edit.enabled = !frame.display.rgb_transmission;
    edits.push_back(edit);
  }
  ImGui::SetCursorScreenPos(rect.min);
  CanvasBackground(rect);
  const auto found = frame.data.profiles.find(index);
  if (index < 0 || found == frame.data.profiles.end() || found->second.error != LUMICE_OK) {
    std::string message = "Physical profile pending / unavailable.";
    if (fiber && index < 0) {
      message = !sky                  ? "Select an arc or click a sky point to query a Fiber." :
                !frame.data.fiber_sky ? (frame.busy ? "Querying Fiber..." : "Fiber query stopped / unavailable.") :
                indices.empty()       ? "No Fiber branch found in finite search." :
                                        "No selectable Fiber branch. See Diagnostics.";
      if (sky && frame.data.fiber_sky) {
        std::string reachability;
        for (const auto& member : frame.data.point.traces.members) {
          if (member.faces == ActiveMemberFaces(frame) && member.fiber_info) {
            reachability +=
                (reachability.empty() ? "" : "\n") + presenter::FiberReachabilityMessage(*member.fiber_info);
          }
        }
        if (!reachability.empty()) {
          message = std::move(reachability);
        }
      }
    } else if (index < 0) {
      message = "No native arc. Click a sky point to query a Fiber.";
    }
    ImGui::SetCursorScreenPos(Plus(rect.min, ImVec2(UiPx(8), UiPx(8))));
    ImGui::TextWrapped("%s", message.c_str());
    ReserveCanvas(rect);
    return;
  }
  const auto& curve = curves[index];
  const auto& data = found->second;
  const char* coordinate = tir                                          ? "Free-angle arclength [rad]" :
                           point_image                                  ? "Pose fiber [rad]" :
                           family_fiber                                 ? "Fiber angle [rad]" :
                           curve.layer == presenter::CurveLayer::kFiber ? "SO(3) arclength [rad]" :
                                                                          "Euler arclength [rad]";
  std::vector<double> arclengths;
  std::vector<presenter::InspectorPlotSample> samples;
  const int last_wave = static_cast<int>(frame.input.wavelength_indices.size()) - 1;
  const bool ratio = frame.display.rgb_transmission && !tir;
  const int series_count = ratio ? 6 : 5;
  auto enabled = [&](int s) { return s == 5 ? ratio : (frame.display.factors & (1u << s)) != 0; };
  for (int i = 0; i < static_cast<int>(curve.nodes.size()); ++i) {
    std::optional<double> weight;
    if (family_fiber && frame.data.collapsed && i < static_cast<int>(frame.data.collapsed->throughput.size())) {
      weight = frame.data.collapsed->throughput[i];
    }
    samples.push_back(presenter::InspectorSample(curve, data, i, frame.display.collapsed_density, weight));
    arclengths.push_back(curve.nodes[i].arclength);
  }
  const auto layout = presenter::MakeInspectorPlotLayout(
      curve, samples, family_fiber && frame.data.collapsed ? frame.data.collapsed->witness : 0);
  const double x_min = 0;
  double x_max = layout.length;
  if (!std::isfinite(x_max)) {
    CanvasText(rect, "No finite native arclength.");
    ReserveCanvas(rect);
    return;
  }
  if (x_max <= x_min) {
    x_max = x_min + 1;
  }
  const auto axis = presenter::InspectorLeftAxis(samples, arclengths, frame.display.factors, frame.display.full_range);
  const double y_min = axis.lower, y_max = axis.upper;
  const double ratio_span = presenter::InspectorRatioSpan(samples);
  const comp::CanvasRect plot{ Plus(rect.min, ImVec2(UiPx(48), UiPx(kPlotTop))),
                               Plus(rect.max, ImVec2(-UiPx(ratio ? 48 : 12), -UiPx(kPlotBottom))) };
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
    return layout.NativeIndex(target);
  };
  auto* ink = ImGui::GetWindowDrawList();
  const auto text = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  ink->PushClipRect(rect.min, rect.max, true);
  const int stride =
      std::max(1, static_cast<int>(std::ceil((y_max - y_min) * ImGui::GetTextLineHeight() * 1.4 / Height(plot))));
  for (int tick = static_cast<int>(y_min); tick <= y_max; ++tick) {
    const auto point = project(x_min, tick);
    const bool major = tick % stride == 0;
    if (major) {
      ink->AddLine(point, ImVec2(plot.max.x, point.y), ImGui::GetColorU32(ImGuiCol_Border));
      const std::string label = "1e" + std::to_string(tick);
      ink->AddText(ImVec2(rect.min.x + UiPx(2), point.y - ImGui::GetTextLineHeight() / 2), text, label.c_str());
    } else if (Height(plot) / (y_max - y_min) >= UiPx(4)) {
      ink->AddLine(Plus(point, ImVec2(-UiPx(3), 0)), point, text);
    }
  }
  if (ratio) {
    const float neutral = (plot.min.y + plot.max.y) / 2;
    ink->AddText(ImVec2(plot.max.x + UiPx(3), neutral - ImGui::GetTextLineHeight() / 2), text, "1x");
    const double ticks[]{ 1.25, 2, 5, 10, 50 };
    float previous = 0;
    for (double tick : ticks) {
      const double log = std::log10(tick);
      const float distance = static_cast<float>(log / ratio_span * 0.5 * Height(plot));
      if (log > ratio_span + 1e-10 || distance - previous < ImGui::GetTextLineHeight() * 1.4) {
        continue;
      }
      for (int sign : { -1, 1 }) {
        const float y = neutral - sign * distance;
        ink->AddText(ImVec2(plot.max.x + UiPx(3), y - ImGui::GetTextLineHeight() / 2), text,
                     Number(sign > 0 ? tick : 1 / tick, "x").c_str());
      }
      previous = distance;
    }
    for (float x = plot.min.x; x < plot.max.x; x += UiPx(8)) {
      ink->AddLine(ImVec2(x, neutral), ImVec2(std::min(x + UiPx(4), plot.max.x), neutral), text);
    }
  }
  ink->AddText(ImVec2(plot.min.x, plot.max.y + UiPx(2)), text, Number(x_min).c_str());
  const auto end_label = Number(x_max);
  ink->AddText(ImVec2(plot.max.x - ImGui::CalcTextSize(end_label.c_str()).x, plot.max.y + UiPx(2)), text,
               end_label.c_str());
  ink->PushClipRect(plot.min, plot.max, true);
  auto normalized = [&](int node, int series) {
    return series == 5                     ? (samples[node].log_ratio / ratio_span + 1) * 0.5 :
           samples[node].divergent[series] ? 1.0 :
                                             axis.Normalize(samples[node].log_values[series]);
  };
  auto pixel = [&](std::array<double, 2> point) {
    return ImVec2(plot.min.x + static_cast<float>((point[0] - x_min) / (x_max - x_min) * Width(plot)),
                  plot.max.y - static_cast<float>(point[1] * Height(plot)));
  };
  for (int s = 0; s < series_count; ++s) {
    if (!enabled(s)) {
      continue;
    }
    auto value = [&](size_t i) {
      const auto& slot = layout.slots[i];
      const double y = normalized(slot.native_index, s);
      return slot.other_index < 0 ? y : y + slot.mix * (normalized(slot.other_index, s) - y);
    };
    for (size_t i = 0; i < layout.slots.size(); ++i) {
      const auto& slot = layout.slots[i];
      const double y = value(i);
      const std::array<double, 2> point{ slot.display_x, y };
      if (i > 0 && slot.connect) {
        auto a = std::array<double, 2>{ layout.slots[i - 1].display_x, value(i - 1) }, b = point;
        if (presenter::ClipInspectorSegment(a, b)) {
          ink->AddLine(pixel(a), pixel(b), colors[s], UiPx(s == 4 ? 3 : 2));
        }
      }
      if (slot.other_index < 0 && s < 5 && samples[slot.native_index].divergent[s]) {
        const auto tip = pixel({ slot.display_x, 1 });
        ink->AddTriangleFilled(tip, Plus(tip, ImVec2(-UiPx(3), UiPx(6))), Plus(tip, ImVec2(UiPx(3), UiPx(6))),
                               colors[s]);
      }
      // Isolated finite data remains visible, but missing values never join ink.
      if (y >= 0 && y <= 1 && (i == 0 || !slot.connect || !std::isfinite(value(i - 1))) &&
          (i + 1 == layout.slots.size() || !layout.slots[i + 1].connect || !std::isfinite(value(i + 1)))) {
        ink->AddCircleFilled(pixel(point), UiPx(2.5), colors[s]);
      }
    }
  }
  if (frame.model.Selection().arc && frame.model.Selection().arc->curve == index) {
    const int node = frame.model.Selection().arc->node;
    if (node >= 0 && node < static_cast<int>(curve.nodes.size())) {
      const float x = project(layout.DisplayX(curve.nodes[node].arclength), y_max).x;
      ink->AddLine(ImVec2(x, plot.min.y), ImVec2(x, plot.max.y), ImGui::GetColorU32(ImGuiCol_Text), UiPx(1.5));
    }
  }
  if (hover) {
    for (float y = plot.min.y; y < plot.max.y; y += UiPx(8)) {
      ink->AddLine(ImVec2(hover->x, y), ImVec2(hover->x, std::min(y + UiPx(4), plot.max.y)), text);
    }
  }
  ink->PopClipRect();
  int hovered_event = -1;
  std::vector<int> coincident_events;
  std::string event_tooltip;
  if (frame.display.tir_markers) {
    std::vector<comp::EventMark> marks;
    for (int i = 0; i < static_cast<int>(data.spectral_events.size()); ++i) {
      const auto& e = data.spectral_events[i];
      // Wavelength lanes retain coincident events rather than merging their attribution.
      const auto p = project(layout.DisplayX(e.node.arclength), y_max);
      const ImVec2 position(p.x, plot.min.y + UiPx(7 + 12 * (e.wavelength_index < 0 ? 0 : e.wavelength_index % 2)));
      marks.push_back({ position, SpectralColor(e.wavelength_index, last_wave + 1),
                        SpectralGlyph(e.wavelength_index, frame.input.wavelength_indices.size()),
                        HighlightedEvent(frame) == &e });
      if (hover && std::hypot(hover->x - position.x, hover->y - position.y) < UiPx(8)) {
        hovered_event = i;
        coincident_events.push_back(i);
        event_tooltip += (event_tooltip.empty() ? "" : "\n") + SpectralLabel(e, last_wave + 1);
      }
    }
    comp::DrawCurveInk(plot, {}, { marks.data(), marks.size() }, {}, {});
  }
  if (!coincident_events.empty()) {
    hovered_event = std::find(coincident_events.begin(), coincident_events.end(), frame.display.active_event) !=
                            coincident_events.end() ?
                        frame.display.active_event :
                        coincident_events.front();
  }
  edits.push_back(ModeEdit(InspectorEdit::Kind::kHoveredEvent, hovered_event));
  if (hovered_event < 0 && (event.phase == comp::CanvasPhase::kPress || event.phase == comp::CanvasPhase::kHeld ||
                            event.stationary_release)) {
    auto choice = ModeEdit(InspectorEdit::Kind::kArcNode, index);
    choice.node = nearest(event.position.x);
    if (choice.node >= 0) {
      edits.push_back(choice);
    }
  }
  if (hovered_event >= 0 && event.stationary_release) {
    const auto previous = std::find(coincident_events.begin(), coincident_events.end(), frame.display.active_event);
    hovered_event = previous != coincident_events.end() && std::next(previous) != coincident_events.end() ?
                        *std::next(previous) :
                        coincident_events.front();
    auto choice = ModeEdit(InspectorEdit::Kind::kArcNode, index);
    choice.node = nearest(project(layout.DisplayX(data.spectral_events[hovered_event].node.arclength), y_max).x);
    edits.push_back(choice);
    edits.push_back(ModeEdit(InspectorEdit::Kind::kActiveEvent, hovered_event));
  }
  float label_end[2]{ rect.min.x, rect.min.x };
  for (size_t i = 0; i < curve.events.size(); ++i) {
    const auto& mark = curve.events[i];
    if (mark.value.kind == LUMICE_ANALYZE_TIR_ONSET && !frame.display.tir_markers) {
      continue;
    }
    const float x = project(layout.DisplayX(mark.value.arclength), y_max).x;
    if (!std::isfinite(x)) {
      continue;
    }
    ink->AddTriangleFilled(ImVec2(x, plot.min.y), ImVec2(x - UiPx(3), plot.min.y + UiPx(5)),
                           ImVec2(x + UiPx(3), plot.min.y + UiPx(5)), text);
    // Keep exact glyphs; suppress colliding prose rather than overprinting it.
    const float end = x + UiPx(3) + ImGui::CalcTextSize(mark.label.c_str()).x;
    if (x > label_end[i % 2] && end < plot.max.x) {
      ink->AddText(ImVec2(x + UiPx(3), rect.min.y + UiPx((i % 2) * 12)), text, mark.label.c_str());
      label_end[i % 2] = end + UiPx(6);
    }
  }
  ink->PopClipRect();
  if (hover) {
    const int node = nearest(hover->x);
    if (node >= 0) {
      const double target = x_min + (hover->x - plot.min.x) / Width(plot) * (x_max - x_min);
      std::string tooltip = std::string(coordinate) + ": " + Number(target) + "\nNative #" + std::to_string(node) +
                            " at " + Number(curve.nodes[node].arclength, " rad");
      for (int s : slots) {
        if (s < 5 && enabled(s)) {
          const double log = samples[node].log_values[s];
          tooltip += "\n" + std::string(names[s]) + " = " +
                     (samples[node].divergent[s] ? presenter::InspectorPoleContext(curve) :
                                                   Number(std::pow(10.0, log)) + " (log10 " + Number(log) + ")");
        }
      }
      if (collapsed && !family_fiber && data.nodes[node].collapsed) {
        tooltip += "\nOpen lobes = " + std::to_string(data.nodes[node].collapsed->open_lobe_count);
      }
      if (ratio) {
        const auto& sample = samples[node];
        tooltip += "\nRed T = " + Number(sample.red_transmission) + " / Blue T = " + Number(sample.blue_transmission);
        const double red = sample.red_transmission, blue = sample.blue_transmission;
        tooltip +=
            "\nT_B/T_R = " + Number(red == 0 && blue > 0 ? std::numeric_limits<double>::infinity() : blue / red) +
            " (right axis; zero endpoint clamped, 0/0 unavailable)";
      }
      const char* provenance = collapsed && !family_fiber ? "\nWhole-fiber averages" : "\nSingle-pose values";
      comp::DrawValueTooltip(event_tooltip.empty() ? tooltip + provenance : event_tooltip);
    }
  }
  if (frame.steps && index == (frame.model.Selection().arc ? frame.model.Selection().arc->curve : -1) &&
      StepFactorsSupported(frame)) {
    const int pinned = frame.display.pinned_step;
    const int cursor_node = frame.model.Selection().arc->node;
    const auto faces = ActiveMemberFaces(frame);
    // All panes finish collecting hover before this frame's ink is submitted.
    // The axis and peak/seam layout deliberately do not depend on the transient step.
    frame.steps->feedback.push_back([ink, plot, layout, axis, x_min, x_max, pinned, cursor_node, faces,
                                     &data](int preview) {
      ink->PushClipRect(plot.min, plot.max, true);
      const auto pixel = [&](double x, double y) {
        return ImVec2(plot.min.x + static_cast<float>((x - x_min) / (x_max - x_min) * Width(plot)),
                      plot.max.y - static_cast<float>(y * Height(plot)));
      };
      int label_row = 0;
      // Dashed preview underneath the narrower pin keeps equal-valued curves distinguishable.
      for (const bool pin : { false, true }) {
        const int step = pin ? pinned : preview;
        if (step < 0 || (!pin && step == pinned)) {
          continue;
        }
        const auto color = pin ? kComparisonBlue : kComparisonOrange;
        const auto value = [&](size_t i) {
          return axis.Normalize(presenter::InspectorStepLogValue(data, layout.slots[i], step));
        };
        for (size_t i = 0; i < layout.slots.size(); ++i) {
          const auto& slot = layout.slots[i];
          const double y = value(i);
          if (i > 0 && slot.connect) {
            std::array<double, 2> a{ layout.slots[i - 1].display_x, value(i - 1) }, b{ slot.display_x, y };
            if (presenter::ClipInspectorSegment(a, b)) {
              if (pin) {
                ink->AddLine(pixel(a[0], a[1]), pixel(b[0], b[1]), color, UiPx(2));
              } else {
                comp::DrawDashedCanvasLine(plot, pixel(a[0], a[1]), pixel(b[0], b[1]), color, UiPx(4), ink);
              }
            }
          }
          if (y >= 0 && y <= 1 && (i == 0 || !slot.connect || !std::isfinite(value(i - 1))) &&
              (i + 1 == layout.slots.size() || !layout.slots[i + 1].connect || !std::isfinite(value(i + 1)))) {
            ink->AddCircleFilled(pixel(slot.display_x, y), UiPx(pin ? 3 : 4), color);
          }
        }
        const double factor = presenter::InspectorStepFactor(data, cursor_node, step);
        const std::string label = std::string(pin ? (step == preview ? "Pinned + preview " : "Pinned ") : "Preview ") +
                                  StepLabel(faces, step) + " = " + Number(factor) + " (reference)";
        const auto pos = Plus(plot.min, ImVec2(UiPx(4), UiPx(4) + label_row++ * (ImGui::GetTextLineHeight() +
                                                                                 ImGui::GetStyle().ItemSpacing.y)));
        const auto size = ImGui::CalcTextSize(label.c_str());
        ink->AddRectFilled(pos, Plus(pos, ImVec2(size.x + UiPx(18), size.y)), ImGui::GetColorU32(ImGuiCol_FrameBg));
        if (pin) {
          ink->AddRect(Plus(pos, ImVec2(UiPx(2), UiPx(3))), Plus(pos, ImVec2(UiPx(10), UiPx(11))), color, 0, 0,
                       UiPx(2));
        } else {
          ink->AddCircle(Plus(pos, ImVec2(UiPx(6), UiPx(7))), UiPx(4), color, 0, UiPx(2));
        }
        ink->AddText(Plus(pos, ImVec2(UiPx(16), 0)), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
      }
      ink->PopClipRect();
    });
  }
  ReserveCanvas(rect);
  ImGui::TextDisabled("%s; %s", coordinate,
                      frame.display.rgb_transmission && family_fiber ?
                          "TIR event scan unavailable on sampled Q^2 section" :
                      frame.display.rgb_transmission && (data.spectral_error != LUMICE_OK || data.spectral_stopped) ?
                          "TIR event scan unavailable / stopped" :
                      frame.display.full_range ? "log10; Full: peak-anchored, 3-16 decades; poles reach top." :
                                                 "log10; Fit: peak-anchored, 3-10 decades; missing data stays empty.");
}
}  // namespace lumice::gui::views
