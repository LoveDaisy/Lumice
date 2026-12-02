#pragma once

#include <functional>
#include <vector>

#include "gui/analyze_runtime.hpp"
#include "include/lumice_render.h"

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
void DrawAnalyzeSky(const InspectorFrame& frame, const LUMICE_AnnotationView& view, components::CanvasRect rect,
                    float sx, float sy, components::PickRequest pick, InspectorEdits& edits);
void DrawInspectorOverlayControls(const InspectorFrame& frame, InspectorEdits& edits);
void DrawInspectorSphere(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
void DrawInspectorCrystal(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
float InspectorProfileMinHeight();
void DrawInspectorProfile(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
void DrawInspectorReadouts(const InspectorFrame& frame, InspectorEdits& edits);

}  // namespace lumice::gui::views
