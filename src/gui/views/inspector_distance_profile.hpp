#pragma once

#include "gui/views/path_inspector.hpp"

namespace lumice::gui::views {
// Pair with the host's ImGui context, including the headless interaction harness.
void CreateInspectorPlotContext();
void DestroyInspectorPlotContext();
void DrawInspectorDistanceProfile(const AnalyzeRuntime& runtime, components::PressCapture& press,
                                  InspectorEdits& edits);
void DrawInspectorDistanceReadouts(const AnalyzeRuntime& runtime);
}  // namespace lumice::gui::views
