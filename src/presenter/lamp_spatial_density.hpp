#pragma once

#include "include/lumice_render.h"
#include "presenter/lamp_preview.hpp"
#include "presenter/lamp_scene_camera.hpp"

namespace lumice::presenter {
struct LampDensityPoint {
  lamp_scene::Vec3 position;
  double b = 0, y = 0;
  LUMICE_RayCount run = 0;
  std::size_t event = 0;
};
// Immutable complete stream for one capture. Selection/camera edits never reopen it.
struct LampSpatialDensity {
  std::vector<LampDensityPoint> points;
  double maximum_y = 0;
  LUMICE_ErrorCode error = LUMICE_OK;
  LUMICE_LampPointStatus status = LUMICE_LAMP_POINT_UNAVAILABLE;
};
LampSpatialDensity ReadLampSpatialDensity(const SelectedLampCapture& capture, const LUMICE_QueryControl* control);
enum class LampDensityView { kSide, kTop, kOrbit, kEye };
struct LampDensityCamera {
  LampDensityView view = LampDensityView::kSide;
  lamp_scene::Camera spatial{ lamp_scene::View::kSide };
  bool fitted = false;
};
// Screen-local pixels, y down. Eye letterboxes the exact main-sky projection.
std::optional<lamp_scene::Vec2> ProjectLampDensity(const LampDensityCamera& camera, lamp_scene::Viewport viewport,
                                                   lamp_scene::Vec3 point, const LUMICE_AnnotationView& eye,
                                                   double radius = 0);
void SetLampDensityView(LampDensityCamera& camera, LampDensityView view);
void FitLampDensity(LampDensityCamera& camera, lamp_scene::Viewport viewport, const LampSpatialDensity& data,
                    lamp_scene::Vec3 lamp);
std::vector<LUMICE_LampSelectionPlane> LampDensityBoxPlanes(const LampDensityCamera& camera,
                                                            lamp_scene::Viewport viewport, lamp_scene::Vec2 a,
                                                            lamp_scene::Vec2 b);
bool LampPointSelected(const LampDensityPoint& point, const LampQuerySlice& slice);
// Stable stream order for cycling; strongest Y wins, exact ties keep the first event.
std::optional<std::size_t> PickLampDensity(const LampSpatialDensity& data, const LampQuerySlice& slice,
                                           const LampDensityCamera& camera, lamp_scene::Viewport viewport,
                                           const LUMICE_AnnotationView& eye, std::optional<lamp_scene::Vec2> pixel = {},
                                           double radius = 10, std::optional<std::size_t> after = {});
// Names the originating orthographic plane even after switching to a different camera.
const char* LampDensityBoxView(const std::vector<LUMICE_LampSelectionPlane>& planes);
bool SameLampPlanes(const std::vector<LUMICE_LampSelectionPlane>& a, const std::vector<LUMICE_LampSelectionPlane>& b);
}  // namespace lumice::presenter
