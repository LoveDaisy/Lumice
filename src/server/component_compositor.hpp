#ifndef SERVER_COMPONENT_COMPOSITOR_H_
#define SERVER_COMPONENT_COMPOSITOR_H_

#include <cstdint>
#include <string>
#include <vector>

namespace lumice {

class RenderConsumer;
struct ColorClassTable;

// All modes share a single anchor across lanes. Painter applies display EV
// after composition, so it never affects opacity.
enum class CompositeMode { kDominant, kAdditive, kPainter };

// Parse the RaypathColorConfig::mode_ string ("dominant" / "additive" /
// "painter") into a CompositeMode. Any other value falls back to kPainter with
// a one-shot LOG_WARNING (doc §4.8: default is now
// painter; §4.8).
CompositeMode ParseCompositeMode(const std::string& mode_str);

// Compose W*H*3 linear RGB in ascending z_order (rank zero on top).
// Legacy: CompositeAnchorScale selects participating Y P99 for relative
// exposure or the mono scale for absolute. Exclusive: ExposureScale always
// uses the mono anchor and hiding a class never re-meters the others.
// `display_exposure_scale` is an optional display-time GUI EV multiplier
// (default 1.0); one global scalar shared by every lane. Per-lane
// renormalization is the assumed-invalid "false-color" bug from the scrum-336
// spike and is structurally excluded here (a03 / doc §4.3). Modes:
//   - kDominant: `ey_c = laneY_c[p] * (A * display_exposure_scale)`; argmax
//     over c (strict >, ascending scan → tie goes to the class earlier in
//     the list), painted with `color_c * ey_c` (byte-for-byte pre-§4.8).
//   - kAdditive: `ey_c = laneY_c[p] * (A * display_exposure_scale)`;
//     Σ_c color_c × ey_c, per-channel clamped to [0,1] (byte-for-byte pre-§4.8).
//   - kPainter : Porter-Duff "over" front-to-back with `alpha_c = min(ey_c, 1)`
//     where `ey_c = laneY_c[p] * A` (self-anchor ONLY — display_exposure_scale
//     is NOT in the alpha path). The `over` colour slot holds the class's
//     pure hue `color_c` (not `color_c * ey_c` — reserving the brightness slot
//     for alpha avoids double-counting). Result is post-multiplied by
//     `display_exposure_scale` and clamped to [0,1]^3 per pixel. This is the
//     doc §4.8 redesign: fixes the pre-§4.8 "binary occluder" black-hole where
//     a dim top-layer class 100% masked bright classes below; painter output
//     is capped by `color_c` (no HDR headroom — a designed property, not a bug).
//
// Visibility:
//   - If any class has solo_ == true, the participating set = {c : classes_[c]
//     .solo_}.
//   - Otherwise the participating set = {c : classes_[c].visible_}.
//   - Exclusive natural XYZ participates last when enabled and not soloing.
// Legacy rays may feed several lanes. Exclusive assignment already chose a
// single destination before composition; see doc/gui/colors-design.md §6.
//
// out_participating_p99_y reports the P99 over positive raw Y values of
// participating lanes, including natural Y. Zero if none participate.
// Returns false for a zero legacy mask or nonpositive exposure anchor.
// An empty visible set yields a valid black image, not a missing result.
bool CompositeColorClassesLinear(const RenderConsumer& consumer, const ColorClassTable& class_table, CompositeMode mode,
                                 float display_exposure_scale, std::vector<float>& out_linear_rgb,
                                 float* out_participating_p99_y);
// Overload for callers that only need the pre-345.3 shape (display_exposure_scale=1.0,
// participating-P99 not requested). Delegates to the full form so behavior stays single-sourced.
inline bool CompositeColorClassesLinear(const RenderConsumer& consumer, const ColorClassTable& class_table,
                                        CompositeMode mode, std::vector<float>& out_linear_rgb) {
  return CompositeColorClassesLinear(consumer, class_table, mode, 1.0f, out_linear_rgb, nullptr);
}

// Adds an ADDITIVE linear-RGB background to a composited W*H*3 buffer, on the pixels the lens
// actually images and nowhere else. `visible_mask` is RenderConsumer::VisibleMask() — the same
// per-pixel render-domain mask PostSnapshot uses for the mono path's background, shared rather
// than re-derived so the two paths cannot drift apart. Outside that region (beyond the image
// circle, or in the hemisphere `visible` excludes) nothing was ever projected, so painting it
// would turn e.g. a 180 deg fisheye into a solid rectangle of sky with an invisible circle in it.
//
// Call this AFTER a successful CompositeColorClassesLinear — i.e. after all exposure handling,
// which every mode finishes inside that call — and BEFORE LinearRgbToSrgbU8's clamp + gamma. That
// is the same ordering PostSnapshot uses ("add background in linear, let the sRGB stage clamp"),
// and it is what makes a pixel carrying no halo energy come back as exactly the sRGB triple the
// background was picked as, on either path.
//
// `linear_rgb` is modified in place and must already hold W*H*3 values. Defensive fallback for a
// mask whose length disagrees with the pixel count: paint every pixel, matching PostSnapshot's
// own fallback rather than inventing a second semantics. An all-zero background is an algebraic
// no-op, so a caller that never sets one gets byte-identical output.
void ApplyCompositeBackground(const std::vector<uint8_t>& visible_mask, const float background_linear[3],
                              std::vector<float>& linear_rgb);

// Convert a W*H*3 linear-RGB buffer (as produced above) to sRGB uint8, clamping
// to [0,1] before the sRGB transfer (mirrors PostSnapshot's final stage).
void LinearRgbToSrgbU8(const std::vector<float>& linear_rgb, std::vector<uint8_t>& out_srgb);

}  // namespace lumice

#endif  // SERVER_COMPONENT_COMPOSITOR_H_
