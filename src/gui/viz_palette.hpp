#pragma once

#include <imgui.h>

namespace lumice::gui::viz {

// Scientific ink is independent of widget accents and status colors.
// Arc state also uses line weight / a cursor ring; dispersion uses circle / square.
inline constexpr ImU32 kArc = IM_COL32(243, 246, 247, 255);
inline constexpr ImU32 kArcActive = IM_COL32(231, 197, 106, 255);
inline constexpr ImU32 kArcSelected = IM_COL32(255, 242, 206, 255);
// Mechanism contours: TIR is dashed cyan, geometry-only walls dotted gray.
inline constexpr ImU32 kTirArc = IM_COL32(38, 151, 186, 255);
inline constexpr ImU32 kCorridorWall = IM_COL32(167, 174, 184, 190);

// Optical limits: entry is solid green, exit is dash-dot orange (also shape-coded at point images).
inline constexpr ImU32 kEntryGrazing = IM_COL32(90, 222, 166, 245);
inline constexpr ImU32 kExitGrazing = IM_COL32(255, 159, 86, 245);
inline constexpr ImU32 kLampFold = IM_COL32(255, 104, 140, 255);
inline constexpr ImU32 kLampWall = IM_COL32(196, 204, 214, 235);
inline constexpr ImU32 kLampCorner = IM_COL32(206, 150, 255, 245);

// Recessive uncertainty envelope, distinct from the warm path-density raster.
inline constexpr ImU32 kBlurFill = IM_COL32(105, 163, 166, 38);
inline constexpr ImU32 kBlurBoundary = IM_COL32(132, 185, 187, 105);

inline constexpr ImU32 kDispersionRed = IM_COL32(244, 109, 98, 255);
inline constexpr ImU32 kDispersionBlue = IM_COL32(66, 159, 245, 255);
inline constexpr ImU32 kDispersionLink = IM_COL32(213, 222, 228, 150);

// Reserved for crystal ray segments; the Inspector adopts these independently.
inline constexpr ImU32 kCrystalEntry = IM_COL32(231, 197, 106, 255);
inline constexpr ImU32 kCrystalInternal = IM_COL32(85, 185, 216, 255);
inline constexpr ImU32 kCrystalExit = IM_COL32(244, 137, 119, 255);

}  // namespace lumice::gui::viz
