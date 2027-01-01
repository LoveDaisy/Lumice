#pragma once

#include "gui/components/controls.hpp"
#include "presenter/armed_mode.hpp"

namespace lumice::gui::components {

struct RenderPictureInput {
  CanvasEvent event;
  ImVec2 cursor{};
  bool hovered = false;
  bool right_down = false;
};
RenderPictureInput RouteRenderPictureInput(CanvasRect rect, bool covered, bool locked, bool bg_active, bool bg_pick,
                                           bool angular_pick, bool can_orbit, const FieldBinding& roll,
                                           PressCapture& press);
void ReconcileArmedPress(ArmedMode& mode);
bool UnclaimedPrimaryPress();
bool PointerOver(CanvasRect rect);
void DrawCursorReadout(const std::string& text, ImVec2 offset);
void DrawCursorSwatch(std::array<float, 3> rgb, float size, float offset);
ImVec2 MainViewportSize();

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
void DrawPictureBusy(CanvasRect rect, bool hovered, ImVec2 cursor, const char* activity);
// Horizontal position of a vertical divider; sizes and bounds are already scaled window coordinates.
float DrawWorkspaceSplitter(float x, float y, float width, float height, float min_x, float max_x);
ImVec2 PictureViewportOrigin();
void PrepareFloatingWindow(ImVec2 size, float& previous_scale);
// First-use lower-left layout that leaves the picture center and list exposed.
void PreparePictureCompanionWindow(ImVec2 size, float& previous_scale);

}  // namespace lumice::gui::components
