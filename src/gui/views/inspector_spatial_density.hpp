#pragma once

#include "gui/views/path_inspector.hpp"

namespace lumice::gui::views {
void DrawInspectorSpatialDensity(AnalyzeRuntime& runtime, InspectorEdits& edits);
void DestroyInspectorDensityRenderer();
}  // namespace lumice::gui::views
