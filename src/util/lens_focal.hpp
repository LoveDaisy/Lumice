#pragma once

#include <cmath>
#include <optional>

#include "util/lens_types.hpp"

namespace lumice {

// =================================================================================================
// The ONE focal-length → field-of-view conversion for a `lens` that states `f` instead of `fov`,
// shared by both readers of the config document.
//
// Core and Presenter resolve the family through the same stable lens ID in lens_types.hpp.
// The four dual fisheyes use their single-lens formulas, and globe uses linear's.
//
// The formulas are the inverse of the per-projection scale in src/core/lens_proj_build.hpp
// (ComputeLensScale) and of the GUI preview shader's `*Inverse` branches: `f` is the 35mm-equivalent
// focal length and `d = 12mm` is half the short edge of a 35mm frame (24mm / 2), the short-edge
// convention `fov` itself is measured on (doc/configuration.md, "Lens"). `d` is part of the formula,
// not a parameter — neither side has ever supplied its own, and letting them would reopen the
// divergence this file closes.
//
// `nullopt` means the formula has no solution for this `f`: equal-area needs `f >= d/2 = 6mm` and
// orthographic `f >= d = 12mm` to reach an edge of the frame at all. The function reports the
// domain error and does not decide what to do about it — throwing a config-layer exception would
// make a config-layer contract out of a header that may not know config exists; core rejects the
// document (as it always has), the GUI warns and falls back to the shared default.
//
// `kRadToDegree` below is a second spelling of core's `math::kRadToDegree` (src/core/math.hpp),
// deliberately: util/ may be included from both sides precisely because it includes neither, so it
// cannot reach core's constant. Same literal, same float; the two cannot drift apart without one
// of them being edited, and a test on each side pins the angle they produce.
// =================================================================================================

inline std::optional<float> LensFocalLengthToFovDegrees(LensFocalFormula formula, float f_mm) {
  constexpr float kHalfShortEdge = 12.0f;  // half short edge of 35mm film (24mm / 2)
  constexpr float kRadToDegree = 180.0f / 3.14159265359f;
  const float d = kHalfShortEdge;
  const float f = f_mm;
  switch (formula) {
    case LensFocalFormula::kLinear:
      return std::atan2(d, f) * 2 * kRadToDegree;
    case LensFocalFormula::kFisheyeEqualArea:
      if (d / (2 * f) > 1.0f) {
        return std::nullopt;
      }
      return std::asin(d / (2 * f)) * 4 * kRadToDegree;
    case LensFocalFormula::kFisheyeEquidistant:
      return (2 * d / f) * kRadToDegree;
    case LensFocalFormula::kFisheyeStereographic:
      return std::atan(d / (2 * f)) * 4 * kRadToDegree;
    case LensFocalFormula::kFisheyeOrthographic:
      // r = f · sin(theta); the frame edge is r_max = d. Unlike equal-area's r = 2f · sin(theta/2)
      // (denominator 2f), orthographic divides by f directly.
      if (d / f > 1.0f) {
        return std::nullopt;
      }
      return std::asin(d / f) * 2 * kRadToDegree;
    case LensFocalFormula::kRectangular:
      return 0.0f;
  }
  return std::nullopt;  // unreachable: every enumerator returns above
}

}  // namespace lumice
