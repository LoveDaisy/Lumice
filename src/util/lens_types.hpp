#pragma once

#include <optional>
#include <string_view>

#include "include/lumice_base.h"

namespace lumice {

enum class LensFocalFormula {
  kLinear,                // `fov = 2 · atan(d / f)`; also `globe`, whose on-image scale is linear's
  kFisheyeEqualArea,      // `fov = 4 · asin(d / 2f)`; no solution when `d / 2f > 1`
  kFisheyeEquidistant,    // `fov = 2d / f` (radians): r = f · theta, so the frame edge r = d sits
                          // at theta = d / f and the full angle is twice that
  kFisheyeStereographic,  // `fov = 4 · atan(d / 2f)`
  kFisheyeOrthographic,   // `fov = 2 · asin(d / f)`; no solution when `d / f > 1`
  kRectangular,           // always full-sky; `f` is ignored and `fov` is 0 by convention
};

// One row per public ID, in ID order. The C++ enums retain their distinct spellings.
// Columns: C suffix, core suffix, Presenter suffix, wire name, focal formula.
// clang-format off
#define LUMICE_FOR_EACH_LENS(X) \
  X(LINEAR, Linear, Linear, "linear", Linear) \
  X(FISHEYE_EQUAL_AREA, FisheyeEqualArea, FisheyeEqualArea, "fisheye_equal_area", FisheyeEqualArea) \
  X(FISHEYE_EQUIDISTANT, FisheyeEquidistant, FisheyeEquidist, "fisheye_equidistant", FisheyeEquidistant) \
  X(FISHEYE_STEREOGRAPHIC, FisheyeStereographic, FisheyeStereographic, "fisheye_stereographic", FisheyeStereographic) \
  X(DUAL_FISHEYE_EQUAL_AREA, DualFisheyeEqualArea, DualFisheyeEqualArea, "dual_fisheye_equal_area", FisheyeEqualArea) \
  X(DUAL_FISHEYE_EQUIDISTANT, DualFisheyeEquidistant, DualFisheyeEquidist, "dual_fisheye_equidistant", FisheyeEquidistant) \
  X(DUAL_FISHEYE_STEREOGRAPHIC, DualFisheyeStereographic, DualFisheyeStereographic, "dual_fisheye_stereographic", FisheyeStereographic) \
  X(RECTANGULAR, Rectangular, Rectangular, "rectangular", Rectangular) \
  X(FISHEYE_ORTHOGRAPHIC, FisheyeOrthographic, FisheyeOrthographic, "fisheye_orthographic", FisheyeOrthographic) \
  X(DUAL_FISHEYE_ORTHOGRAPHIC, DualFisheyeOrthographic, DualFisheyeOrthographic, "dual_fisheye_orthographic", FisheyeOrthographic) \
  X(GLOBE, Globe, Globe, "globe", Linear)
// clang-format on

struct LensDefinition {
  int id;
  const char* name;
  LensFocalFormula formula;
};

#define LUMICE_LENS_ROW(id, core, presenter, name, formula) \
  { LUMICE_LENS_TYPE_##id, name, LensFocalFormula::k##formula },
inline constexpr LensDefinition kLensDefinitions[] = { LUMICE_FOR_EACH_LENS(LUMICE_LENS_ROW) };
#undef LUMICE_LENS_ROW

inline constexpr int kLensCount = sizeof(kLensDefinitions) / sizeof(*kLensDefinitions);

constexpr bool IsLensId(int id) {
  return id >= 0 && id < kLensCount;
}

constexpr std::optional<int> FindLensId(std::string_view name) {
  for (const auto& lens : kLensDefinitions) {
    if (lens.name == name) {
      return lens.id;
    }
  }
  return std::nullopt;
}

// Indexing by ID and reverse lookup must agree. A duplicate name resolves to its first row.
static_assert(
    [] {
      for (int i = 0; i < kLensCount; ++i) {
        const auto& lens = kLensDefinitions[i];
        if (lens.id != i || !*lens.name || FindLensId(lens.name) != i) {
          return false;
        }
      }
      return true;
    }(),
    "Lens IDs must be dense and names unique");

}  // namespace lumice
