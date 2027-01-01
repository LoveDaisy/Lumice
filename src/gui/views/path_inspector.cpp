#include "gui/semantic_colors.hpp"
#include "gui/views/inspector_distance_profile.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "gui/views/inspector_spatial_density.hpp"

namespace lumice::gui::views {
void DrawInspectorStatus(const InspectorFrame& frame, comp::CanvasRect rect) {
  bool warning = false;
  const auto message = InspectorStatusText(frame, warning);
  auto shown = message;
  const float width = std::max(1.0f, Width(rect) - UiPx(16));
  const bool truncated = ImGui::CalcTextSize(shown.c_str()).x > width;
  if (truncated) {
    while (!shown.empty() && ImGui::CalcTextSize((shown + "...").c_str()).x > width) {
      auto end = shown.size() - 1;
      while (end && (static_cast<unsigned char>(shown[end]) & 0xc0) == 0x80) {
        --end;
      }
      shown.resize(end);
    }
    shown += "...";
  }
  auto* ink = ImGui::GetWindowDrawList();
  ink->AddLine(rect.min, ImVec2(rect.max.x, rect.min.y), ImGui::GetColorU32(ImGuiCol_Separator));
  ink->PushClipRect(rect.min, rect.max, true);
  ink->AddText(Plus(rect.min, ImVec2(UiPx(8), ImGui::GetStyle().FramePadding.y)),
               warning ? ImGui::GetColorU32(WarningTextColor()) : ImGui::GetColorU32(ImGuiCol_TextDisabled),
               shown.c_str());
  ink->PopClipRect();
  ReserveCanvas(rect);
  if (truncated && comp::CanvasHover()) {
    comp::DrawValueTooltip(message);
  }
}

namespace {
void Pane(const char* id, ImVec2 origin, ImVec2 size, const std::function<void()>& draw) {
  ImGui::SetCursorScreenPos(origin);
  if (ImGui::BeginChild(id, ImVec2(std::max(1.0f, size.x), std::max(1.0f, size.y)), ImGuiChildFlags_Borders)) {
    draw();
  }
  ImGui::EndChild();
}
void Header(const InspectorFrame& frame, InspectorEdits& edits) {
  std::string title;
  for (const auto face : ActiveMemberFaces(frame)) {
    title += (title.empty() ? "" : "-") + std::to_string(face);
  }
  if (frame.data.decomposition) {
    const auto& d = *frame.data.decomposition;
    title += " / " + Number(d.wedge_angle * 180 / kInspectorPi, " deg") + (d.slab ? " slab" : " wedge");
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(title.c_str());
  const auto& members = frame.model.Curves().members;
  std::vector<std::string> labels, keys;
  std::vector<int> indices;
  double total = 0;
  bool percentages = !frame.data.member_contributions.empty();
  for (const auto& value : frame.data.member_contributions) {
    percentages &= value.has_value();
    total += value.value_or(0);
  }
  percentages &= total > 0 && std::isfinite(total);
  for (int i = 0; i < static_cast<int>(members.size()); ++i) {
    if (members[i].fiber_info) {
      continue;
    }
    std::string label;
    for (int face : members[i].faces) {
      label += (label.empty() ? "" : "-") + std::to_string(face);
    }
    label += " x" + std::to_string(members[i].multiplicity);
    if (frame.display.profile == InspectorProfile::kFiber) {
      label += percentages ? " / " + Number(100 * *frame.data.member_contributions[i] / total, "% discovered") :
                             " / contribution unavailable";
    }
    labels.push_back(std::move(label));
    keys.push_back(std::to_string(i));
    indices.push_back(i);
  }
  if (indices.size() > 1) {
    std::vector<comp::Command> choices;
    const char* preview = "Member";
    for (size_t i = 0; i < indices.size(); ++i) {
      const bool selected = indices[i] == frame.data.active_member;
      choices.push_back(
          { keys[i].c_str(), labels[i].c_str(), nullptr, true, nullptr, comp::Command::Role::kChoice, selected });
      if (selected) {
        preview = labels[i].c_str();
      }
    }
    ImGui::SameLine();
    if (auto choice = comp::DrawSelector("active_member", preview, { choices.data(), choices.size() }, UiPx(210))) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kMember, indices[*choice]));
    }
  }
  ImGui::SameLine();
  comp::Command query{ "retry", frame.busy ? "Stop" : "Retry" };
  query.notice =
      frame.busy ? "Stop path queries and MC sampling. Available geometry is retained." : "Retry path calculation.";
  query.tone = frame.busy ? comp::CommandLayout::Tone::kStop : comp::CommandLayout::Tone::kDefault;
  if (comp::DrawCommands("query", { &query, 1 }, { true, ToolbarGroupButtonWidth({ "Stop", "Retry" }) })) {
    edits.push_back(ModeEdit(frame.busy ? InspectorEdit::Kind::kCancel : InspectorEdit::Kind::kRetry, 0));
  }
  ImGui::SameLine();
  const auto cursor = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(Plus(cursor, ImVec2(std::max(0.0f, ImGui::GetContentRegionAvail().x - UiPx(20)), 0)));
  if (frame.Capabilities().has_text_readouts && frame.Capabilities().HasInspectorPanes()) {
    DrawInfoToggle(frame, edits, "info");
    comp::ItemTooltip(frame.display.info ? "Hide Text Information" : "Show Text Information");
  }
}
// Preserve useful proportions when a window is smaller than both requested minima.
float Minimum(float extent, float first, float second) {
  return extent >= first + second ? first : extent * first / (first + second);
}
void Layout(const InspectorFrame& frame, AnalyzeRuntime& runtime, InspectorEdits& edits, const InspectorSkyDraw& sky) {
  const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
  const float footer = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
  const float divider = UiPx(6), width = std::max(1.0f, available.x), height = std::max(1.0f, available.y - footer);
  const auto capabilities = frame.Capabilities();
  const bool distance = capabilities.has_distance_profile;
  const bool density = capabilities.has_spatial_density;
  const bool profile = capabilities.has_analytic_profile || distance;
  const bool sphere_pane = capabilities.has_u_sphere, crystal_pane = capabilities.has_crystal_ray;
  const bool left_bottom = sphere_pane || density;
  const bool bottom_panes = left_bottom || crystal_pane;
  auto ratios = frame.display.splits;
  float left = width;
  if (capabilities.has_text_readouts && frame.display.info) {
    const float usable = std::max(1.0f, width - divider);
    const float minimum = Minimum(usable, UiPx(460), UiPx(220));
    const float maximum = usable - Minimum(usable, UiPx(220), UiPx(460));
    left = std::clamp(static_cast<float>(usable * ratios[0]), minimum, maximum);
    const comp::CanvasRect split{ Plus(origin, ImVec2(left, 0)), Plus(origin, ImVec2(left + divider, height)) };
    left = comp::DrawPaneSplitter("main_text_split", split, true, left, minimum, maximum);
    ratios[0] = left / usable;
    Pane("readouts", Plus(origin, ImVec2(left + divider, 0)), ImVec2(usable - left, height), [&] {
      ImGui::TextUnformatted("Text Information");
      if (capabilities.has_distance_profile) {
        DrawInspectorDistanceReadouts(runtime);
      } else {
        DrawInspectorReadouts(frame, edits);
      }
    });
  } else if (capabilities.has_text_readouts) {
    left = std::max(1.0f, width - UiPx(20));
    const auto strip = Plus(origin, ImVec2(left, 0));
    ImGui::GetWindowDrawList()->AddRectFilled(strip, Plus(origin, ImVec2(width, height)),
                                              ImGui::GetColorU32(ImGuiCol_WindowBg));
    ImGui::SetCursorScreenPos(Plus(strip, ImVec2(0, std::max(0.0f, (height - ImGui::GetFrameHeight()) / 2))));
    DrawInfoToggle(frame, edits, "info_restore");
    comp::ItemTooltip("Show Text Information");
  }
  float top = profile ? height : 0;
  if (profile && bottom_panes) {
    const float usable_height = std::max(1.0f, height - divider);
    const float profile_min =
        (distance ? UiPx(190) : InspectorProfileMinHeight()) + 2 * ImGui::GetStyle().WindowPadding.y;
    const float minimum = Minimum(usable_height, profile_min, UiPx(160));
    const float maximum = usable_height - Minimum(usable_height, UiPx(160), profile_min);
    top = std::clamp(static_cast<float>(usable_height * ratios[1]), minimum, maximum);
    top = comp::DrawPaneSplitter("curve_bottom_split",
                                 { Plus(origin, ImVec2(0, top)), Plus(origin, ImVec2(left, top + divider)) }, false,
                                 top, minimum, maximum);
    ratios[1] = top / usable_height;
  }
  if (profile && !bottom_panes) {
    Pane("profile", origin, ImVec2(left, top), [&] { DrawInspectorProfile(frame, runtime.profile_press, edits); });
  }
  if (bottom_panes) {
    const float bottom = profile ? std::max(1.0f, height - divider) - top : height;
    const auto bottom_origin = Plus(origin, ImVec2(0, profile ? top + divider : 0));
    const float usable_width = left_bottom && crystal_pane ? std::max(1.0f, left - divider) : left;
    float sphere = left_bottom ? usable_width : 0;
    if (left_bottom && crystal_pane) {
      const float bottom_min = std::min(UiPx(180), usable_width / 2);
      sphere = std::clamp(static_cast<float>(usable_width * ratios[2]), bottom_min, usable_width - bottom_min);
      sphere = comp::DrawPaneSplitter(
          "sphere_crystal_split",
          { Plus(bottom_origin, ImVec2(sphere, 0)), Plus(bottom_origin, ImVec2(sphere + divider, bottom)) }, true,
          sphere, bottom_min, usable_width - bottom_min);
      ratios[2] = sphere / usable_width;
    }
    if (distance) {
      Pane("distance_profile", origin, ImVec2(left, top),
           [&] { DrawInspectorDistanceProfile(runtime, runtime.distance_brush, runtime.distance_drag_start, edits); });
    } else if (profile) {
      Pane("profile", origin, ImVec2(left, top), [&] { DrawInspectorProfile(frame, runtime.profile_press, edits); });
    }
    if (density) {
      Pane("spatial_density", bottom_origin, ImVec2(sphere, bottom),
           [&] { DrawInspectorSpatialDensity(runtime, edits); });
    }
    if (sphere_pane) {
      Pane("sphere", bottom_origin, ImVec2(sphere, bottom),
           [&] { DrawInspectorSphere(frame, runtime.sphere_press, edits, sky); });
    }
    if (crystal_pane) {
      Pane("crystal", Plus(bottom_origin, ImVec2(left_bottom ? sphere + divider : 0, 0)),
           ImVec2(usable_width - sphere, bottom), [&] { DrawInspectorCrystal(frame, runtime.crystal_press, edits); });
    }
  }
  const auto footer_min = Plus(origin, ImVec2(0, height + ImGui::GetStyle().ItemSpacing.y));
  DrawInspectorStatus(frame, { footer_min, Plus(footer_min, ImVec2(width, ImGui::GetFrameHeight())) });
  if (std::abs(ratios[0] - frame.display.splits[0]) > 1e-5 || std::abs(ratios[1] - frame.display.splits[1]) > 1e-5 ||
      std::abs(ratios[2] - frame.display.splits[2]) > 1e-5) {
    auto edit = ModeEdit(InspectorEdit::Kind::kSplit, 0);
    edit.vector = ratios;
    edits.push_back(edit);
  }
}
}  // namespace

void DrawPathInspector(AnalyzeRuntime& runtime, const InspectorSkyDraw& sky) {
  runtime.SetInspectorOpen(true);
  runtime.Poll();
  InspectorEdits edits;
  InspectorStepInteraction steps;
  const InspectorFrame frame{ runtime.Model(),
                              runtime.Input(),
                              runtime.Snapshot(),
                              runtime.Display(),
                              runtime.Input().lamp ? runtime.LampGeometryStatus() : runtime.Status(),
                              runtime.Busy(),
                              &steps,
                              runtime.Capabilities().has_distance_profile,
                              runtime.ActivityLabel(),
                              runtime.LampSample(),
                              runtime.LampSampleBusy() };
  Header(frame, edits);
  Layout(frame, runtime, edits, sky);
  steps.Finish();
  // Publish only this frame's hover. A selection/layout edit below wins and clears it.
  runtime.Apply(ModeEdit(InspectorEdit::Kind::kPreviewStep, steps.preview));
  for (const auto& edit : edits) {
    runtime.Apply(edit);
  }
}
}  // namespace lumice::gui::views
