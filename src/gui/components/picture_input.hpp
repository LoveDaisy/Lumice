#pragma once

#include "gui/components/controls.hpp"

namespace lumice::gui::components {

struct PictureInput {
  CanvasEvent event;
  bool angular_pick_hover = false;
  ImVec2 cursor{};
  bool path_pick = false;
  bool hovered = false;
};
// The host supplies sky projection and semantic locks; the component only owns input admission.
PictureInput RoutePictureInput(CanvasRect rect, std::optional<ImVec2> marker, bool point, bool locked,
                               bool angular_pick, bool can_orbit, PressCapture& press, bool path_active = false);
void FocusPathInspector();
void DrawPictureBusy(CanvasRect rect, bool hovered, ImVec2 cursor);
// Horizontal position of a vertical divider; sizes and bounds are already scaled window coordinates.
float DrawWorkspaceSplitter(float x, float y, float width, float height, float min_x, float max_x);
ImVec2 PictureViewportOrigin();
void PrepareFloatingWindow(ImVec2 size, float& previous_scale);

}  // namespace lumice::gui::components
