#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
void SphereSlot() {
  ImGui::TextUnformatted("u-Sphere Globe");
  ImGui::Separator();
  ImGui::TextWrapped(
      "Reserved view: the rotatable body-incidence sphere, feasible-domain boundary, D_P terrain and TIR circles are "
      "not implemented in this wave.");
  ImGui::TextWrapped(
      "This is a layout slot, not an empty result or evidence of absent support. Sky, crystal, profile and readouts "
      "share their current selection while this slot is open.");
}
void Pane(const char* id, ImVec2 origin, ImVec2 size, const std::function<void()>& draw) {
  ImGui::SetCursorScreenPos(origin);
  if (ImGui::BeginChild(id, ImVec2(std::max(1.0f, size.x), std::max(1.0f, size.y)), ImGuiChildFlags_Borders)) {
    draw();
  }
  ImGui::EndChild();
}
void MainCanvas(const InspectorFrame& frame, AnalyzeRuntime& runtime, InspectorEdits& edits) {
  const comp::Command commands[]{ { "sky", "Sky Map", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                    frame.display.canvas == InspectorCanvas::kSky },
                                  { "sphere", "u-Sphere", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                    frame.display.canvas == InspectorCanvas::kSphere },
                                  { "split", "Split", nullptr, true, nullptr, comp::Command::Role::kChoice,
                                    frame.display.canvas == InspectorCanvas::kSplit } };
  if (auto command = comp::DrawCommands("main_canvas", { commands, 3 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kCanvas, *command == "sky" ? 0 : *command == "sphere" ? 1 : 2));
  }
  if (frame.display.canvas == InspectorCanvas::kSky) {
    DrawInspectorSky(frame, runtime.sky_press, edits);
  } else if (frame.display.canvas == InspectorCanvas::kSphere) {
    SphereSlot();
  } else {
    const auto origin = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float half = std::max(1.0f, (size.x - gap) / 2);
    Pane("sky_half", origin, ImVec2(half, size.y), [&] { DrawInspectorSky(frame, runtime.sky_press, edits); });
    Pane("sphere_half", Plus(origin, ImVec2(half + gap, 0)), ImVec2(half, size.y), SphereSlot);
  }
}
void Wide(const InspectorFrame& frame, AnalyzeRuntime& runtime, InspectorEdits& edits) {
  const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
  const auto gap = ImGui::GetStyle().ItemSpacing;
  const float left = (available.x - gap.x) * 0.62f, right = available.x - gap.x - left;
  const float top = (available.y - gap.y) * 0.60f, bottom = available.y - gap.y - top;
  Pane("sky", origin, ImVec2(left, top), [&] { MainCanvas(frame, runtime, edits); });
  Pane("crystal", Plus(origin, ImVec2(left + gap.x, 0)), ImVec2(right, top),
       [&] { DrawInspectorCrystal(frame, runtime.crystal_press, edits); });
  Pane("profile", Plus(origin, ImVec2(0, top + gap.y)), ImVec2(left, bottom),
       [&] { DrawInspectorProfile(frame, runtime.profile_press, edits); });
  Pane("readouts", Plus(origin, ImVec2(left + gap.x, top + gap.y)), ImVec2(right, bottom),
       [&] { DrawInspectorReadouts(frame, edits); });
}
void Compact(const InspectorFrame& frame, AnalyzeRuntime& runtime, InspectorEdits& edits) {
  const comp::Command upper[]{
    { "sky", "Sky Map", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.upper_tab == 0 },
    { "sphere", "u-Sphere", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.upper_tab == 1 },
    { "crystal", "3D Crystal", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.upper_tab == 2 }
  };
  if (auto command = comp::DrawCommands("upper_tabs", { upper, 3 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kUpperTab, *command == "sky" ? 0 : *command == "sphere" ? 1 : 2));
  }
  const auto origin = ImGui::GetCursorScreenPos(), available = ImGui::GetContentRegionAvail();
  const auto& style = ImGui::GetStyle();
  const float gap = style.ItemSpacing.y;
  const float usable = std::max(1.0f, available.y - gap);
  // The profile owns its chrome/plot budget; add only this host's tab and child chrome.
  const float lower_min =
      InspectorProfileMinHeight() + ImGui::GetFrameHeight() + gap + 2 * (style.WindowPadding.y + style.ChildBorderSize);
  const float upper_min = UiPx(160);
  const float bottom = usable >= lower_min + upper_min ? std::clamp(usable * 0.35f, lower_min, usable - upper_min) :
                                                         usable * lower_min / (lower_min + upper_min);
  const float top = usable - bottom;
  Pane("compact_upper", origin, ImVec2(available.x, top), [&] {
    if (frame.display.upper_tab == 0) {
      DrawInspectorSky(frame, runtime.sky_press, edits);
    } else if (frame.display.upper_tab == 1) {
      SphereSlot();
    } else {
      DrawInspectorCrystal(frame, runtime.crystal_press, edits);
    }
  });
  Pane("compact_lower", Plus(origin, ImVec2(0, top + gap)), ImVec2(available.x, available.y - top - gap), [&] {
    const comp::Command lower[]{
      { "profile", "1D Profile", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.lower_tab == 0 },
      { "readouts", "Readouts", nullptr, true, nullptr, comp::Command::Role::kChoice, frame.display.lower_tab == 1 }
    };
    if (auto command = comp::DrawCommands("lower_tabs", { lower, 2 })) {
      edits.push_back(ModeEdit(InspectorEdit::Kind::kLowerTab, *command == "profile" ? 0 : 1));
    }
    if (frame.display.lower_tab == 0) {
      DrawInspectorProfile(frame, runtime.profile_press, edits);
    } else {
      DrawInspectorReadouts(frame, edits);
    }
  });
}
}  // namespace

void DrawPathInspector(AnalyzeRuntime& runtime) {
  runtime.Poll();
  InspectorEdits edits;
  const InspectorFrame frame{ runtime.Model(),   runtime.Input(),  runtime.Snapshot(),
                              runtime.Display(), runtime.Status(), runtime.Busy() };
  const char* keys[]{ "auto", "wide", "compact" };
  const char* labels[]{ "Auto", "Wide", "Compact" };
  comp::Command modes[3];
  for (int i = 0; i < 3; ++i) {
    modes[i] = { keys[i],
                 labels[i],
                 nullptr,
                 true,
                 nullptr,
                 comp::Command::Role::kChoice,
                 static_cast<int>(frame.display.layout) == i };
  }
  if (auto command = comp::DrawCommands("layout", { modes, 3 })) {
    for (int i = 0; i < 3; ++i) {
      if (*command == keys[i]) {
        edits.push_back(ModeEdit(InspectorEdit::Kind::kLayout, i));
      }
    }
  }
  ImGui::SameLine();
  ImGui::TextDisabled("Path Inspector / %s", frame.busy ? "query running" : "frozen data");
  if (InspectorIsWide(frame.display.layout, ImGui::GetWindowSize().x / CurrentUiScale())) {
    Wide(frame, runtime, edits);
  } else {
    Compact(frame, runtime, edits);
  }
  for (const auto& edit : edits) {
    runtime.Apply(edit);
  }
}
}  // namespace lumice::gui::views
