#pragma once
#include <cstddef>
namespace lumice::gui {
// How many characters of a filter's raypath body the entry card's summary keeps before it cuts to
// "...". A named constant rather than a literal at each of its two sites, so that the number and
// the reasoning about the card column it was measured against (FilterSummary in config_summary_presenter.cpp) can be
// found from either end — the previous literal could only be reached by grepping the function name.
inline constexpr size_t kFilterSummaryBodyChars = 16;
enum DocumentMarker {
  kDocumentMarkerZenith,
  kDocumentMarkerNadir,
  kDocumentMarkerSun,
  kDocumentMarkerSubsun,
  kDocumentMarkerAnthelion,
  kDocumentMarkerAntisolar,
  kDocumentMarkerCount
};
// Auxiliary line overlay. The per-family ceiling on a ring list — the sun circles' angle list and
// the view circles' alike, since the bound is the shader's canvas for ONE family's levels
// (vec4 u_*_deg[4] in preview_renderer.cpp) rather than anything about the sun. Named for what it
// bounds rather than for the family that first needed it.
constexpr int kMaxAnnotationCircles = 16;
// MakeAnnotationViewKey (annotation_anchors.cpp) clamps each ring family's list to
// kMaxAnnotationCircles before it ever reaches LUMICE_ComputeAnnotationAnchors, so the API's own
// ceiling (LUMICE_MAX_ANNOTATION_CIRCLES) is never actually tested there — this assert is what makes
// that clamp a real bound instead of a coincidence. If kMaxAnnotationCircles is ever raised past
// the API ceiling, a request the GUI itself built would be REJECTED rather than truncated
// (LUMICE_ComputeAnnotationAnchors's contract), which clears the whole frame's result (grid,
// horizon and markers included, not just the circles) instead of just dropping the excess circles.


// Lens projection types. Order must match kLensTypeNames in gui_state.hpp
// and Core's LensParam::LensType enum. Static asserts in gui_state.hpp guard
// the array length; ordering itself must be kept in sync manually.
enum LensType : int {
  kLensTypeLinear = 0,
  kLensTypeFisheyeEqualArea = 1,
  kLensTypeFisheyeEquidist = 2,
  kLensTypeFisheyeStereographic = 3,
  kLensTypeDualFisheyeEqualArea = 4,
  kLensTypeDualFisheyeEquidist = 5,
  kLensTypeDualFisheyeStereographic = 6,
  kLensTypeRectangular = 7,
  kLensTypeFisheyeOrthographic = 8,
  kLensTypeDualFisheyeOrthographic = 9,
  kLensTypeGlobe = 10,
};

// Lenses whose shader path skips the view matrix (full-sphere mapping):
// dual fisheye (4-6), rectangular (7), dual orthographic (9). For these,
// elevation/azimuth/roll/FOV slider have no visual effect and are disabled in UI.
// SINGLE SOURCE OF TRUTH for the "full-sky" set.
//
// Two-layer guarding:
//   * kLensTypePresentationOrder's static_assert(== kLensTypeCount) in
//     gui_state.hpp forces a developer to ACK every new LensType — that's
//     where the "did you classify this lens?" prompt fires.
//   * The static_assert below only guards kFullSkyLensTypes itself: it
//     catches accidental edits to this array (size drift) and reminds the
//     reviewer to update the literal alongside any policy change here.
inline constexpr int kFullSkyLensTypes[] = {
  kLensTypeDualFisheyeEqualArea, kLensTypeDualFisheyeEquidist,     kLensTypeDualFisheyeStereographic,
  kLensTypeRectangular,          kLensTypeDualFisheyeOrthographic,
};
inline constexpr int kFullSkyLensTypeCount = sizeof(kFullSkyLensTypes) / sizeof(*kFullSkyLensTypes);
static_assert(kFullSkyLensTypeCount == 5,
              "kFullSkyLensTypes count changed: update both the array and this "
              "literal in lockstep with the policy change.");

inline constexpr bool LensIsFullSky(int lens_type) {
  for (int v : kFullSkyLensTypes) {
    if (v == lens_type) {
      return true;
    }
  }
  return false;
}

// Lenses that have a lens-border circle: the projection's own valid image region
// is bounded, so the area outside it renders pure black and is indistinguishable
// from the background unless outlined. SINGLE SOURCE OF TRUTH for the "has border"
// set; the shader-side implementation is overlayLensBorder() in preview_renderer.cpp
// and must stay in lockstep with this array.
//
// The three single-lens members are exactly the fisheyeInverse branches carrying a
// domain guard (equal-area / equidistant asin+theta guards, orthographic asin guard).
// Single-lens stereographic is excluded on the owner's call: theta never reaches 180
// so it always fills the display and leaves no black region.
//
// All four dual-fisheye variants are included. Their black region does not come from
// the projection formula at all but from the hard circle clip in dualFisheyeInverse
// (`if (!in_left && !in_right) return 0`), which sits ahead of the per-type theta
// branch and therefore applies to stereographic too. Note this differs from the
// single-lens ruling above for a mechanical reason, not an inconsistent one.
// linear and rectangular have no bounded image circle at all. globe DOES have one --
// globeInverse rejects every ray that misses the sphere (`disc < 0.0`), so the disc
// edge is a genuine domain boundary -- and it is excluded here on the owner's product
// call, not for want of a boundary.
//
// WHAT THIS ARRAY IS: the set of lenses whose image circle is worth OUTLINING -- a
// product judgement. It is NOT a predicate for "is this pixel inside the projection
// domain". The two coincide over the seven members listed here, which is exactly why
// the distinction is invisible at this call site and worth stating: a per-pixel domain
// test may exclude no lens at all, globe least of all. Do not reuse this array as one.
//
// The static_assert below guards array size; ordering is enforced by
// kLensTypePresentationOrder in gui_state.hpp.
inline constexpr int kLensBorderLensTypes[] = {
  kLensTypeFisheyeEqualArea,        kLensTypeFisheyeEquidist,     kLensTypeFisheyeOrthographic,
  kLensTypeDualFisheyeEqualArea,    kLensTypeDualFisheyeEquidist, kLensTypeDualFisheyeStereographic,
  kLensTypeDualFisheyeOrthographic,
};
inline constexpr int kLensBorderLensTypeCount = sizeof(kLensBorderLensTypes) / sizeof(*kLensBorderLensTypes);
static_assert(kLensBorderLensTypeCount == 7,
              "kLensBorderLensTypes count changed: update both the array and this "
              "literal in lockstep with the policy change.");

inline constexpr bool LensHasBorder(int lens_type) {
  for (int v : kLensBorderLensTypes) {
    if (v == lens_type) {
      return true;
    }
  }
  return false;
}

// Lenses whose default FOV is 180 degrees (full hemispheric fisheye family).
// SINGLE SOURCE OF TRUTH for the "FOV=180" set; do NOT confuse with
// kFullSkyLensTypes (which classifies skip-view-matrix shader paths). These
// two sets overlap but are not equal: e.g. kLensTypeRectangular is full-sky
// but its default FOV is 90, not 180.
//
// The static_assert below guards array size; ordering is enforced by
// kLensTypePresentationOrder in gui_state.hpp.
inline constexpr int kFov180LensTypes[] = {
  kLensTypeFisheyeEqualArea,     kLensTypeFisheyeEquidist,     kLensTypeFisheyeStereographic,
  kLensTypeDualFisheyeEqualArea, kLensTypeDualFisheyeEquidist, kLensTypeDualFisheyeStereographic,
};
inline constexpr int kFov180LensTypeCount = sizeof(kFov180LensTypes) / sizeof(*kFov180LensTypes);
static_assert(kFov180LensTypeCount == 6,
              "kFov180LensTypes count changed: update both the array and this "
              "literal in lockstep with the policy change.");

inline constexpr bool LensIsFov180(int lens_type) {
  for (int v : kFov180LensTypes) {
    if (v == lens_type) {
      return true;
    }
  }
  return false;
}

// Globe lens camera distance (eye-space). The camera sits at (0, 0, D) looking
// toward the unit sphere centered at the origin. Must match GLSL globeInverse
// in preview_renderer.cpp shader source (search "kGlobeCameraD" anchor in the
// shader string).
inline constexpr float kGlobeCameraD = 4.0f;

// Visible region selector (base hemisphere). Order must match kVisibleNames in gui_state.hpp.
// Front-hemisphere clipping is an independent flag (RenderConfig::front), not an enum value.
enum Visible : int {
  kVisibleUpper = 0,
  kVisibleLower = 1,
  kVisibleFull = 2,
};

}  // namespace lumice::gui
