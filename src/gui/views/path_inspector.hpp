#pragma once

#include <functional>
#include <vector>

#include "gui/analyze_runtime.hpp"

namespace lumice::gui::views {
using InspectorEdits = std::vector<InspectorEdit>;
struct InspectorFrame {
  const presenter::AnalyzeViewModel& model;
  const presenter::InspectorInput& input;
  const InspectorSnapshot& data;
  const InspectorDisplay& display;
  const std::string& status;
  bool busy = false;
};

// Call in an existing ImGui window. No workspace entry or global runtime is installed.
// Pump/adopt before drawing; all edits apply after every borrowed view has returned.
void DrawPathInspector(AnalyzeRuntime& runtime);
void DrawInspectorSky(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
void DrawInspectorCrystal(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
float InspectorProfileMinHeight();
void DrawInspectorProfile(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
void DrawInspectorReadouts(const InspectorFrame& frame, InspectorEdits& edits);

}  // namespace lumice::gui::views
