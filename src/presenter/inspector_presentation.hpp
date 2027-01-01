#pragma once

#include "presenter/inspector_data.hpp"

namespace lumice::presenter {

enum class InspectorAction {
  kNone,
  kLampPick,
  kLampPickEvent,
  kLampNext,
  kLampClear,
  kSpatialBox,
  kSpatialClear,
  kDistanceBrush,
  kDistanceReset,
  kDistanceComplement,
  kDistanceScale,
  kLampPreview,
  kLampPreviewAuto,
  kArcNode,
  kRadialCursor,
  kOpticalBounds,
  kMember,
  kSkyPoint,
  kLayer,
  kSkeleton,
  kFollow,
  kFiber,
  kCollapsedDensity,
  kInfo,
  kSplit,
  kCrystalFrame,
  kCrystalFaceLabels,
  kCrystalEnergy,
  kProfile,
  kBlur,
  kChromatic,
  kTerrain,
  kFactor,
  kRange,
  kRgb,
  kTirMarkers,
  kCorridorWalls,
  kEntryGrazing,
  kExitGrazing,
  kLampOutline,
  kEyeAdjacent,
  kActiveEvent,
  kHoveredEvent,
  kPinStep,
  kPreviewStep,
  kOrbit,
  kZoom,
  kResetCamera,
  kSphereOrbit,
  kSphereZoom,
  kSphereReset,
  kSphereContours,
  kSphereTir,
  kSphereTrajectory,
  kSkyMap,
  kCancel,
  kRetry
};

// Presentation/query support, independent of result arrival and display preferences.
// Each pane is gated by its producer contract.
struct InspectorCapabilities {
  bool has_analytic_profile = false, has_u_sphere = false, has_crystal_ray = false;
  bool has_distance_profile = false, has_spatial_density = false, has_text_readouts = true;
  bool has_sky_raster = false, has_grazing = false, has_lamp_outline = false, has_eye_adjacent = false;
  bool can_select_sky = false, can_choose_skeleton = false;
  bool HasInspectorPanes() const {
    return has_analytic_profile || has_u_sphere || has_crystal_ray || has_distance_profile || has_spatial_density;
  }
  bool Allows(InspectorAction action) const {
    switch (action) {
      case InspectorAction::kNone:
      case InspectorAction::kCancel:
      case InspectorAction::kRetry:
      // Retained display preferences may be set before their producer is active.
      case InspectorAction::kLampOutline:
      case InspectorAction::kEyeAdjacent:
        return true;
      case InspectorAction::kLampPick:
      case InspectorAction::kLampPickEvent:
      case InspectorAction::kLampNext:
      case InspectorAction::kLampClear:
      case InspectorAction::kSpatialBox:
      case InspectorAction::kSpatialClear:
        return has_spatial_density;
      case InspectorAction::kDistanceBrush:
      case InspectorAction::kDistanceReset:
      case InspectorAction::kDistanceComplement:
      case InspectorAction::kDistanceScale:
      case InspectorAction::kLampPreviewAuto:
      case InspectorAction::kLampPreview:
        return has_distance_profile;
      case InspectorAction::kInfo:
      case InspectorAction::kSplit:
        return HasInspectorPanes();
      case InspectorAction::kSkeleton:
      case InspectorAction::kFollow:
        return can_choose_skeleton;
      case InspectorAction::kSkyPoint:
      case InspectorAction::kFiber:
        return can_select_sky;
      case InspectorAction::kEntryGrazing:
      case InspectorAction::kExitGrazing:
        return has_grazing;
      case InspectorAction::kSphereOrbit:
      case InspectorAction::kSphereZoom:
      case InspectorAction::kSphereReset:
      case InspectorAction::kSphereContours:
      case InspectorAction::kSphereTir:
      case InspectorAction::kSphereTrajectory:
        return has_u_sphere;
      case InspectorAction::kCrystalFrame:
      case InspectorAction::kCrystalFaceLabels:
      case InspectorAction::kCrystalEnergy:
      case InspectorAction::kOrbit:
      case InspectorAction::kZoom:
      case InspectorAction::kResetCamera:
        return has_crystal_ray;
      case InspectorAction::kSkyMap:
        return has_sky_raster;
      case InspectorAction::kArcNode:
      case InspectorAction::kRadialCursor:
      case InspectorAction::kOpticalBounds:
      case InspectorAction::kMember:
      case InspectorAction::kLayer:
      case InspectorAction::kCollapsedDensity:
      case InspectorAction::kProfile:
      case InspectorAction::kBlur:
      case InspectorAction::kChromatic:
      case InspectorAction::kTerrain:
      case InspectorAction::kFactor:
      case InspectorAction::kRange:
      case InspectorAction::kRgb:
      case InspectorAction::kTirMarkers:
      case InspectorAction::kCorridorWalls:
      case InspectorAction::kActiveEvent:
      case InspectorAction::kHoveredEvent:
      case InspectorAction::kPinStep:
      case InspectorAction::kPreviewStep:
        return has_analytic_profile;
    }
    return false;
  }
};

inline InspectorCapabilities DeriveInspectorCapabilities(const InspectorInput& input, bool frozen_lamp_row = false) {
  InspectorCapabilities result;
  result.has_analytic_profile = result.has_u_sphere = result.has_crystal_ray = !input.lamp;
  result.has_sky_raster = result.has_grazing = result.can_select_sky = result.can_choose_skeleton = !input.lamp;
  result.has_spatial_density = result.has_distance_profile = input.lamp && frozen_lamp_row;
  result.has_crystal_ray = !input.lamp || frozen_lamp_row;
  result.has_text_readouts = !input.lamp || frozen_lamp_row;
  result.has_sky_raster |= input.lamp && frozen_lamp_row;
  result.has_lamp_outline = input.lamp.has_value();
  result.has_eye_adjacent = input.lamp && InspectorEyeAdjacentAvailable(input);
  return result;
}

inline std::vector<std::string> InspectorSkyNotices(const InspectorInput& input) {
  if (!input.lamp) {
    return {};
  }
  std::vector<std::string> notes{ "Lamp Outline: Ideal omnidirectional point source",
                                  "Lamp Outline ignores lamp radius and orientation broadening" };
  if (input.lamp->beam_enabled) {
    notes.emplace_back("Lamp Outline: Beam cone ignored (beam enabled)");
  }
  return notes;
}

}  // namespace lumice::presenter
