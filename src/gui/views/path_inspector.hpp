#pragma once

#include <functional>
#include <vector>

#include "gui/analyze_runtime.hpp"
#include "include/lumice_render.h"

namespace lumice::gui::views {
using InspectorEdits = std::vector<InspectorEdit>;
// One draw's hover and deferred ink. Resolved after all panes, never retained across frames.
struct InspectorStepInteraction {
  int preview = -1;
  std::vector<std::function<void(int)>> feedback;
  void Finish() const {
    for (const auto& draw : feedback) {
      draw(preview);
    }
  }
};
struct InspectorFrame {
  const presenter::AnalyzeViewModel& model;
  const presenter::InspectorInput& input;
  const InspectorSnapshot& data;
  const InspectorDisplay& display;
  const std::string& status;
  bool busy = false;
  InspectorStepInteraction* steps = nullptr;
  bool frozen_lamp_row = false;
  const char* activity = "Path query...";
  std::shared_ptr<const LUMICE_SelectedLampReplay> lamp_sample = nullptr;
  bool lamp_sample_busy = false;
  presenter::InspectorCapabilities Capabilities() const {
    return presenter::DeriveInspectorCapabilities(input, frozen_lamp_row);
  }
};

// The workspace supplies the live shared camera/texture and owns camera edits.
using InspectorSkyDraw =
    std::function<void(const InspectorFrame&, components::CanvasRect, components::PressCapture&, InspectorEdits&)>;

// Call in an existing ImGui window. No workspace entry or global runtime is installed.
// Pump/adopt before drawing; all edits apply after every borrowed view has returned.
void DrawPathInspector(AnalyzeRuntime& runtime, const InspectorSkyDraw& sky = {});
void DrawAnalyzeSky(const InspectorFrame& frame, const LUMICE_AnnotationView& view, components::CanvasRect rect,
                    float sx, float sy, components::PickRequest pick, InspectorEdits& edits,
                    bool show_arc_curves = true);
void DrawInspectorSphere(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits,
                         const InspectorSkyDraw& sky = {});
void DrawInspectorCrystal(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
float InspectorProfileMinHeight();
void DrawInspectorProfile(const InspectorFrame& frame, components::PressCapture& press, InspectorEdits& edits);
void DrawInspectorReadouts(const InspectorFrame& frame, InspectorEdits& edits);

}  // namespace lumice::gui::views
