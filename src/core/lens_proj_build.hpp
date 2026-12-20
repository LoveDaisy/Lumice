#ifndef CORE_LENS_PROJ_BUILD_H_
#define CORE_LENS_PROJ_BUILD_H_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "config/render_config.hpp"
#include "core/geo3d.hpp"
#include "core/math.hpp"
#include "core/parallel_rows.hpp"
#include "core/projection.hpp"
#include "core/shared/projection_shared.h"
#include "util/annotation_line_width.hpp"

namespace lumice {

// Per-type `scale` derivation — the one place this trig lives. Shared by
// BuildProjParams() (RenderConfig-driven) and lens_proj.hpp::ToShared()
// (LensProjParam-driven) so the two callers can never drift apart.
inline float ComputeLensScale(LensParam::LensType type, float fov_rad, float short_pix, int res_w, int res_h) {
  float scale = 1.0f;
  switch (type) {
    case LensParam::kLinear:
      scale = short_pix / 2.0f / std::tan(fov_rad / 2.0f);
      break;
    case LensParam::kFisheyeEqualArea:
      scale = short_pix / 2.0f / std::sqrt(2.0f) / std::sin(fov_rad / 4.0f);
      break;
    case LensParam::kFisheyeEquidistant:
      scale = short_pix * math::kPi_2 / fov_rad;
      break;
    case LensParam::kFisheyeStereographic:
      scale = short_pix / 2.0f / std::tan(fov_rad / 4.0f);
      break;
    case LensParam::kFisheyeOrthographic:
      scale = short_pix / 2.0f / std::sin(fov_rad / 2.0f);
      break;
    case LensParam::kRectangular: {
      auto short_res = std::min(res_w / 2, res_h);
      scale = static_cast<float>(short_res) / math::kPi;
      break;
    }
    case LensParam::kGlobe:
      // Globe uses the same focal = img_radius/tan(fov/2) as linear (the GUI
      // shader `globeInverse` computes focal identically). scale == focal so
      // ProjectExitToPixel's globe branch is pure mul.
      scale = short_pix / 2.0f / std::tan(fov_rad / 2.0f);
      break;
    case LensParam::kDualFisheyeEqualArea:
    case LensParam::kDualFisheyeEquidistant:
    case LensParam::kDualFisheyeStereographic:
    case LensParam::kDualFisheyeOrthographic:
      // Dual-fisheye types: scale unused (r_scale carries the coverage
      // control).
      break;
  }
  return scale;
}

// Host-only helper: assemble the POD lm_proj::ProjParams consumed by
// lm_proj::ProjectExitToPixel. Predigests all trig-heavy setup (per-type
// `scale`, dual-fisheye `r_scale` + overlap threshold) so the per-ray
// function stays branch/mul only. This header is a single
// source of truth for legacy CPU sites: lens_proj.hpp's per-type
// `*Project` thin wrappers (via ComputeLensScale), scatter_accum.hpp's
// ScatterOutgoingToXyz, and server/render.cpp's RenderConsumer::Consume.
inline lm_proj::ProjParams BuildProjParams(const RenderConfig& cfg, const Rotation& rot, float short_pix) {
  lm_proj::ProjParams p{};
  p.proj_type = static_cast<int>(cfg.lens_.type_);
  p.img_w = cfg.resolution_[0];
  p.img_h = cfg.resolution_[1];
  p.lens_shift_x = cfg.lens_shift_[0];
  p.lens_shift_y = cfg.lens_shift_[1];
  p.r_scale = 1.0f;
  p.max_abs_dz = 0.0f;

  // rot[9] carries the row-major camera rotation for every type that follows the
  // camera pose (kLinear + 4 single-fisheye + kRectangular + kGlobe). The
  // dual-fisheye family does not read it but we fill it anyway for POD
  // determinism (avoids leaving uninitialized floats).
  const float* mat = rot.GetMat();
  std::memcpy(p.rot, mat, 9 * sizeof(float));

  const float fov_rad = cfg.lens_.fov_ * math::kDegreeToRad;
  p.scale = ComputeLensScale(cfg.lens_.type_, fov_rad, short_pix, cfg.resolution_[0], cfg.resolution_[1]);

  switch (cfg.lens_.type_) {
    case LensParam::kLinear:
    case LensParam::kFisheyeEqualArea:
    case LensParam::kFisheyeEquidistant:
    case LensParam::kFisheyeStereographic:
    case LensParam::kFisheyeOrthographic:
    case LensParam::kRectangular:
      break;
    case LensParam::kDualFisheyeEqualArea:
      if (cfg.overlap_ > 0) {
        p.max_abs_dz = cfg.overlap_;
        p.r_scale = projection::ComputeEARScale(cfg.overlap_);
      }
      break;
    case LensParam::kDualFisheyeEquidistant:
      if (cfg.overlap_ > 0) {
        p.max_abs_dz = cfg.overlap_;
        p.r_scale = projection::ComputeEDRScale(cfg.overlap_);
      }
      break;
    case LensParam::kDualFisheyeStereographic:
      if (cfg.overlap_ > 0) {
        p.max_abs_dz = cfg.overlap_;
        p.r_scale = projection::ComputeSTRScale(cfg.overlap_);
      }
      break;
    case LensParam::kDualFisheyeOrthographic:
      // Overlap support requires a non-trivial ComputeORScale derivation and
      // is deferred indefinitely. r_scale stays 1.0, max_abs_dz stays 0 →
      // ProjectExitToPixel emits primary hit only.
      break;
    case LensParam::kGlobe:
      // Globe carries no r_scale / max_abs_dz; its perspective scale is in
      // p.scale (ComputeLensScale). ProjectExitToPixel's globe branch handles it,
      // and reads the far-side fade range from here (0 = culled, as before).
      p.globe_back_fade = std::max(cfg.globe_back_fade_, 0.0f);
      break;
  }
  return p;
}

// The one projection → clip → main/overlap classification of an outgoing ray, shared by
// the two legacy-CPU call sites that must agree about it: RenderConsumer::Consume's own
// per-ray loop (src/server/render.cpp) and the worker-side sidecar build in
// Simulator::SimulateOneWavelength (src/core/simulator.cpp) that lets the consumer skip
// that loop. The two differ only in where a hit is stored, which is what `on_hit` is
// for: it is called once per in-bounds hit as `on_hit(pixel, is_main)` with
// `pixel = py * w_res + px` and `is_main = bump_landed` (true → the hit drives
// landed_weight / total_intensity_; false → the dual-fisheye overlap ring, which does
// not). The third argument is the hit's energy weight (PixelHit::weight): 1 on every hit
// except a globe back-side one, which arrives as a non-main hit carrying its fade weight.
// A ray yields 0, 1 or 2 hits (`hit.count`). Kept as a single implementation on
// purpose: the consumer's short-circuit branch is only correct if the sidecar was
// built by exactly the rule the consumer would have applied itself.
template <typename OnHit>
inline void ProjectAndClassifyRay(const lm_proj::ProjParams& proj_params, int w_res, int h_res, float dx, float dy,
                                  float dz, OnHit&& on_hit) {
  const auto hit = lm_proj::ProjectExitToPixel(proj_params, dx, dy, dz);
  for (int k = 0; k < hit.count; ++k) {
    const int px = hit.hits[k].px;
    const int py = hit.hits[k].py;
    if (px < 0 || px >= w_res || py < 0 || py >= h_res) {
      continue;
    }
    on_hit(py * w_res + px, hit.hits[k].bump_landed, hit.hits[k].weight);
  }
}


// Solid angle subtended by ONE pixel on the OPTICAL AXIS of this projection, in steradians.
//
// WHAT IT IS FOR. A rendered pixel holds a radiance INTEGRATED over its own solid angle
// (`L * Omega_p`), while the exposure anchor core publishes is a bare radiance per steradian
// (`core/anchor_buffer.hpp::AnchorL99Sky`). Turning one into the other needs a solid angle, and
// the one it needs is the ON-AXIS one specifically: the GUI preview shader already multiplies
// by the target lens's RELATIVE illumination `m(pos) = Omega_p(pos) / Omega_p(axis)`
// (`src/gui/preview_jacobian.hpp`), so a CLI scale built on `Omega_axis` and a GUI scale built
// on the bare anchor land on the same per-pixel expression `L * m(pos) / L99_sky`. Any other
// normalization point would put a lens-dependent gain between the two.
//
// IT TAKES THE PROJECTION POD, NOT (type, fov, resolution). Two reasons, and the second is not a
// preference: (a) this is the exact struct `ProjectExitToPixel` consumes, so the Jacobian cannot
// be computed against a fov or a resolution the projection did not actually use; (b) the
// dual-fisheye family's answer depends on `r_scale`, which is a function of `overlap_` and of
// the type (`ComputeEARScale` / `ComputeEDRScale` / `ComputeSTRScale`), and is therefore not
// reconstructible from (type, fov, short_pix, res) at all. A signature that could not see the
// overlap would return a silently wrong number for every config that sets one.
//
// DERIVATION, shared by every branch. For a rotationally symmetric map rho = f(theta) in pixels,
//
//     dOmega = sin(theta) dtheta dphi,  dA = rho drho dphi
//     Omega_p(rho) = sin(theta) |dtheta/drho| / rho   ->   1 / f'(0)^2  as theta -> 0
//
// so every branch below is `numerator / (on-axis pixel-per-radian)^2`, where the numerator is a
// property of the MAPPING FAMILY and the denominator a property of this instance's calibration.
// The `sin(theta) -> theta` limit is what collapses each family to one constant:
//
//   rho = s*tan(theta)      (linear)         f'(0) = s        ->  1 / s^2
//   rho = s*sqrt(2)sin(t/2) (equal area)     f'(0) = s/sqrt2  ->  2 / s^2
//   rho = s*theta/(pi/2)    (equidistant)    f'(0) = s/(pi/2) ->  (pi/2)^2 / s^2
//   rho = s*tan(theta/2)    (stereographic)  f'(0) = s/2      ->  4 / s^2
//   rho = s*sin(theta)      (orthographic)   f'(0) = s        ->  1 / s^2
//
// Cross-checked term for term against `preview_jacobian.hpp`'s Omega_p column, which states the
// same five closed forms in (img_radius, half_fov) rather than in `scale`; the two agree once
// ComputeLensScale above is substituted. That header is the GUI's authority for the SHAPE, this
// one is core's for the on-axis LEVEL, and they must not disagree about the point where the
// shape is normalized to 1.
//
// Returns 0 for a degenerate calibration rather than an infinity, the same convention every
// other guard on this path uses (`ExposureScale`, `AnchorL99Sky`).
inline float ComputeAxisSolidAngle(const lm_proj::ProjParams& p) {
  // The four family numerators above, named once so the single-lens and dual-fisheye branches
  // cannot pick different ones for the same mapping.
  constexpr float kEqualAreaNumer = 2.0f;
  const float kEquidistantNumer = math::kPi_2 * math::kPi_2;
  constexpr float kStereographicNumer = 4.0f;
  constexpr float kUnitNumer = 1.0f;

  const auto type = static_cast<LensParam::LensType>(p.proj_type);

  // Dual-fisheye pixels-per-unit-hemisphere-radius. DualFisheyeToPixelXY lays each disc out at
  // radius `min(w/2, h)/2`, and the *Forward functions scale the hemisphere into it by `r_scale`
  // (< 1 exactly when an overlap ring is asked for), so the hemisphere's own rim sits at
  // `r * r_scale` pixels and THAT is the calibration the derivative is taken against. Computed
  // for every type but consumed only by the four dual branches.
  const int dual_short_res = std::min(p.img_w / 2, p.img_h);
  const float dual_scale = static_cast<float>(dual_short_res) / 2.0f * p.r_scale;

  float numer = 0.0f;
  float pix_per_rad = 0.0f;
  switch (type) {
    case LensParam::kLinear:
      numer = kUnitNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kGlobe:
      // The one branch whose numerator is not a bare family constant. Globe images the unit
      // sphere from a camera at distance D, so rho = focal*sin(psi)/(D - cos(psi)) and
      // f'(0) = focal/(D - 1); preview_jacobian.hpp's RelIllumGlobe normalizes its own
      // Omega_p at exactly this (D-1)^2/focal^2. Reusing linear's `1/focal^2` here — which is
      // what a reading of ComputeLensScale alone would suggest, since globe and linear share
      // their `scale` — would be wrong by (D-1)^2 = 9 at the current D, i.e. 3.2 stops.
      numer = kUnitNumer;
      pix_per_rad = p.scale / (lm_proj::kGlobeCameraD - 1.0f);
      break;
    case LensParam::kFisheyeEqualArea:
      numer = kEqualAreaNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kFisheyeEquidistant:
      numer = kEquidistantNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kFisheyeStereographic:
      numer = kStereographicNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kFisheyeOrthographic:
      numer = kUnitNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kRectangular:
      // Not radial, but the same limit: `px = lon*scale`, `py = -lat*scale`, so
      // dA = scale^2 dlon dlat against dOmega = cos(lat) dlon dlat. On axis lat = 0.
      numer = kUnitNumer;
      pix_per_rad = p.scale;
      break;
    case LensParam::kDualFisheyeEqualArea:
      numer = kEqualAreaNumer;
      pix_per_rad = dual_scale;
      break;
    case LensParam::kDualFisheyeEquidistant:
      numer = kEquidistantNumer;
      pix_per_rad = dual_scale;
      break;
    case LensParam::kDualFisheyeStereographic:
      numer = kStereographicNumer;
      pix_per_rad = dual_scale;
      break;
    case LensParam::kDualFisheyeOrthographic:
      numer = kUnitNumer;
      pix_per_rad = dual_scale;
      break;
  }
  if (pix_per_rad <= 0.0f) {
    return 0.0f;
  }
  return numer / (pix_per_rad * pix_per_rad);
}


// ==================================================================================================
// Per-pixel render-domain mask
//
// `ProjectExitToPixel` is a FORWARD projection: it maps a sky direction to a pixel and never
// visits a pixel that no ray reaches. So the render path has no notion of "this pixel images
// nothing" — an unlit pixel inside the image circle and a pixel outside the lens entirely are
// both simply zero XYZ. Anything that paints a per-pixel constant (today: the background fill in
// RenderConsumer::PostSnapshot) needs that missing distinction, and this is where it is built.
//
// The mask is the exact inverse of the region ProjectExitToPixel can write to, derived from that
// function's own equations rather than transcribed from the GUI's display shader — see each
// branch below. It depends only on resolution / lens / view / visible / overlap, which is
// precisely the field set NeedsRebuild treats as layout (background is explicitly on the
// appearance-only side), so one build per consumer lifetime is enough and no invalidation
// logic is needed.
//
// PIXEL CENTRE CONVENTION: pixel (px, py) samples at (px + 0.5 - res/2), i.e. an image
// symmetric about the frame centre, matching the GUI shader's `pos = v_ndc * u_resolution *
// 0.5`. `ProjectExitToPixel`'s own binning is `floor(v)` about `res/2`, the exact inverse of
// that sampling: substituting a pixel centre gives floor(px + 0.5) == px for every integer px,
// so the two are one convention read in two directions and the addressable span is the
// symmetric [-res/2, res/2). Forward binning used to carry an extra `+ 0.5`, which put its span
// at [-res/2 - 0.5, res/2 - 0.5) and slid a round trip by a pixel; the two round-trip tests in
// test/golden-analytic/core/test_visible_mask.cpp demand exact equality and are what keeps the
// two halves from drifting apart again.
namespace mask_detail {

// A world-space direction plus whether the pixel images anything at all.
struct MaskDir {
  float x;
  float y;
  float z;
  bool valid;
};

// Camera-frame direction back to world. ProjectExitToPixel computes c = R^T * (-w)
// (ApplyRotTranspose), so the inverse of that step is w = -R * c.
inline MaskDir CameraDirToWorld(const Rotation& rot, const projection::Dir3& c) {
  if (!c.valid) {
    return { 0.0f, 0.0f, 0.0f, false };
  }
  float d[3]{ c.x, c.y, c.z };
  rot.Apply(d);
  return { -d[0], -d[1], -d[2], true };
}

// The direction the camera looks along, in world space. The dual of CameraDirToWorld above: the
// forward keeps camera-frame c.z > 0, so the optical axis c = (0, 0, 1) maps to w = -R * (0, 0, 1).
inline void CameraForward(const Rotation& rot, float out[3]) {
  out[0] = 0.0f;
  out[1] = 0.0f;
  out[2] = 1.0f;
  rot.Apply(out);
  out[0] = -out[0];
  out[1] = -out[1];
  out[2] = -out[2];
}

// Single-lens family (linear + 4 single fisheye). The forward negates the horizontal component
// after projecting (screen handedness: right = +az), so the projected coordinates that produced
// the pixel are (-u, v) and the inverse consumes them in that order.
//
// Each fisheye inverse rejects beyond its own rim radius, and that rim is the same theta the
// forward's per-type cull stops at (projection.cpp's kFisheyeStereographicMaxR and the
// the three kFisheye*MinCz notes in projection_shared.h). That makes
// this test exactly "could a ray have landed here", which is what the mask is for. It is also the
// same region the GUI shader's `fisheyeInverse` accepts — equal-area and equidistant now run to
// theta = 180 deg on both sides, orthographic stops at the equator on both sides, and
// stereographic's core-only numerical cap sits far off any real frame. test_visible_mask_gui_parity.cpp
// asserts that agreement pixel by pixel; before 474.1 it pinned a divergence there instead.
inline MaskDir SingleLensPixelToWorld(LensParam::LensType type, const Rotation& rot, float u, float v) {
  projection::Dir3 c{ 0, 0, 0, false };
  switch (type) {
    case LensParam::kLinear:
      c = projection::LinearInverse(-u, v);
      break;
    case LensParam::kFisheyeEqualArea:
      c = projection::FisheyeEqualAreaInverse(-u, v, 1.0f);
      break;
    case LensParam::kFisheyeEquidistant:
      c = projection::FisheyeEquidistantInverse(-u, v, 1.0f);
      break;
    case LensParam::kFisheyeStereographic:
      c = projection::FisheyeStereographicInverse(-u, v, 1.0f);
      break;
    default:  // kFisheyeOrthographic — the only remaining member of this family
      c = projection::FisheyeOrthographicInverse(-u, v, 1.0f);
      break;
  }
  return CameraDirToWorld(rot, c);
}

// Dual fisheye. The ONLY invalid region is "outside both circles": PixelToDualFisheye already
// returns normalized coordinates with r <= 1, and every per-type inverse rejects only beyond
// that (orthographic rejects r > r_scale, and BuildProjParams never gives dual-orthographic an
// r_scale other than 1). r_scale therefore changes the recovered direction — hence the
// visibility half of the mask — but never the domain half.
inline MaskDir DualFisheyePixelToWorld(LensParam::LensType type, const lm_proj::ProjParams& p, int px, int py) {
  float x_norm = 0.0f;
  float y_norm = 0.0f;
  bool is_upper = false;
  if (!projection::PixelToDualFisheye(static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f, p.img_w, p.img_h,
                                      &x_norm, &y_norm, &is_upper)) {
    return { 0.0f, 0.0f, 0.0f, false };
  }
  projection::Dir3 s{ 0, 0, 0, false };
  switch (type) {
    case LensParam::kDualFisheyeEqualArea:
      s = projection::FisheyeEqualAreaInverse(x_norm, y_norm, p.r_scale);
      break;
    case LensParam::kDualFisheyeEquidistant:
      s = projection::FisheyeEquidistantInverse(x_norm, y_norm, p.r_scale);
      break;
    case LensParam::kDualFisheyeStereographic:
      s = projection::FisheyeStereographicInverse(x_norm, y_norm, p.r_scale);
      break;
    default:  // kDualFisheyeOrthographic
      s = projection::FisheyeOrthographicInverse(x_norm, y_norm, p.r_scale);
      break;
  }
  if (!s.valid) {
    return { 0.0f, 0.0f, 0.0f, false };
  }
  // The forward feeds Forward(sx, sy, |sz|) with s = -w and flips the hemisphere afterwards.
  const float sz = is_upper ? s.z : -s.z;
  return { -s.x, -s.y, -sz, true };
}

// Equirectangular. RectangularInverse itself never rejects, but the forward's
// py = floor(-lat * scale + h/2 + 0.5) only spans h/2 +/- (pi/2) * scale, so when
// scale = min(w/2, h)/pi is set by the WIDTH (any canvas taller than 2:1) there are polar caps
// no latitude maps into. |lat| > pi/2 is that region, and it is the same guard the GUI shader's
// `rectangularInverse` applies. On a 2:1 or wider canvas the caps are empty and the domain half
// of the mask is trivially true — a correct conclusion, not an omitted test.
//
// This lens follows the full camera pose, so like the single-lens family it recovers a
// CAMERA-frame direction and hands it to CameraDirToWorld. The forward fed
// RectangularForward(c.z, -c.x, -c.y) (see projection_shared.h's kProjRectangular branch), so the
// (dx, dy, dz) that comes back out restores c = (-dy, -dz, dx).
inline MaskDir RectangularPixelToWorld(const lm_proj::ProjParams& p, const Rotation& rot, int px, int py) {
  const float lon = (static_cast<float>(px) + 0.5f - static_cast<float>(p.img_w) / 2.0f) / p.scale;
  const float lat = -(static_cast<float>(py) + 0.5f - static_cast<float>(p.img_h) / 2.0f) / p.scale;
  if (std::fabs(lat) > math::kPi_2) {
    return { 0.0f, 0.0f, 0.0f, false };
  }
  const projection::Dir3 d = projection::RectangularInverse(lon, lat);
  const projection::Dir3 c{ -d.y, -d.z, d.x, true };
  return CameraDirToWorld(rot, c);
}

// Whether a world direction survives the configured visible-hemisphere restriction. Applied to
// EVERY lens type, and it is now the whole of where `visible` takes effect on this side: 478.2
// removed ProjectExitToPixel's single-lens ray cull, so no ray is dropped for `visible` any more
// and the setting is purely a display clip. This function decides where the sky is; the two
// places that ACT on that decision are tagged SYNC:visible-mask-zero (render.cpp,
// component_compositor.cpp).
//
// SYNC:visible-hemisphere-predicate — the GUI preview states the same rule a second time, in
// GLSL, because the language boundary makes sharing a function body impossible: preview_renderer.cpp's
// fragment shader computes `lat = asin(-world_dir.z)` (the light-travel reading of world_dir —
// doc/geometry/coordinate-convention.md "Direction-Vector Semantics") and discards on `u_visible == 0 && lat < 0`
// / `u_visible == 1 && lat > 0`. The two are equivalent rather than merely similar
// (lat < 0 <=> -z < 0 <=> z > 0, which is this function's `kUpper && wz > 0`), and the
// equivalence is not left to that derivation: test_visible_mask_gui_parity.cpp compares the two
// masks PIXEL BY PIXEL over every lens type and all three `visible` values. Change either side
// and that test is what fails; this tag is how you find the other side afterwards.
inline bool VisibleByRange(RenderConfig::VisibleRange range, float wz) {
  if (range == RenderConfig::kUpper && wz > 0.0f) {
    return false;
  }
  if (range == RenderConfig::kLower && wz < 0.0f) {
    return false;
  }
  return true;
}

// The second, orthogonal clip: RenderConfig::front_ keeps only the hemisphere the camera faces.
// ANDed with VisibleByRange, never folded into it. No epsilon, matching both VisibleByRange's own
// exact comparisons and the GUI shader's `dot(world_dir, u_view_matrix[2]) > 0.0 -> discard`
// (annotation_overlay.cpp's kFrontEps is a label-anchor tolerance for a different question:
// how far past the seam a curve's anchor may sit, not where the sky ends).
inline bool FrontVisible(bool front, const float forward[3], float wx, float wy, float wz) {
  if (!front) {
    return true;
  }
  return forward[0] * wx + forward[1] * wy + forward[2] * wz >= 0.0f;
}

// The per-pixel inverse, lens branch and all: pixel (px, py) -> the world direction it images.
// Extracted so that every mask built from this projection reads the SAME inverse: BuildVisibleMask
// below and every annotation mask annotation::ComputeOverlay produces go through this one function.
// Each one re-deriving the direction is how two masks of the same frame start disagreeing about
// where the sky is.
inline MaskDir PixelToWorld(const RenderConfig& cfg, const lm_proj::ProjParams& p, const Rotation& rot, int px,
                            int py) {
  const int width = cfg.resolution_[0];
  const int height = cfg.resolution_[1];
  switch (cfg.lens_.type_) {
    case LensParam::kLinear:
    case LensParam::kFisheyeEqualArea:
    case LensParam::kFisheyeEquidistant:
    case LensParam::kFisheyeStereographic:
    case LensParam::kFisheyeOrthographic: {
      const float u =
          (static_cast<float>(px) + 0.5f - static_cast<float>(width) / 2.0f - static_cast<float>(p.lens_shift_x)) /
          p.scale;
      const float v =
          (static_cast<float>(py) + 0.5f - static_cast<float>(height) / 2.0f - static_cast<float>(p.lens_shift_y)) /
          p.scale;
      return SingleLensPixelToWorld(cfg.lens_.type_, rot, u, v);
    }
    case LensParam::kDualFisheyeEqualArea:
    case LensParam::kDualFisheyeEquidistant:
    case LensParam::kDualFisheyeStereographic:
    case LensParam::kDualFisheyeOrthographic:
      return DualFisheyePixelToWorld(cfg.lens_.type_, p, px, py);
    case LensParam::kRectangular:
      return RectangularPixelToWorld(p, rot, px, py);
    case LensParam::kGlobe: {
      const float x =
          static_cast<float>(px) + 0.5f - static_cast<float>(width) / 2.0f - static_cast<float>(p.lens_shift_x);
      const float y =
          static_cast<float>(py) + 0.5f - static_cast<float>(height) / 2.0f - static_cast<float>(p.lens_shift_y);
      return CameraDirToWorld(rot, projection::GlobeInverse(x, y, p.scale));
    }
  }
  return { 0.0f, 0.0f, 0.0f, false };
}

// The globe's FAR side at pixel (px, py): the world direction where that pixel's ray leaves the
// sphere, and in `mu` its camera-frame -z — the argument lm_proj::GlobeBackFadeWeight takes, the
// same mu the forward's globe branch weights a far-side hit by. Invalid for every other lens (no
// other lens has a far side) and wherever PixelToWorld's globe branch is invalid. Same pixel
// centre and lens-shift arithmetic as that branch, so the near and far directions of one pixel
// are the two crossings of one ray.
inline MaskDir GlobeFarPixelToWorld(const RenderConfig& cfg, const lm_proj::ProjParams& p, const Rotation& rot, int px,
                                    int py, float* mu) {
  *mu = 0.0f;
  if (cfg.lens_.type_ != LensParam::kGlobe) {
    return { 0.0f, 0.0f, 0.0f, false };
  }
  const int width = cfg.resolution_[0];
  const int height = cfg.resolution_[1];
  const float x = static_cast<float>(px) + 0.5f - static_cast<float>(width) / 2.0f - static_cast<float>(p.lens_shift_x);
  const float y =
      static_cast<float>(py) + 0.5f - static_cast<float>(height) / 2.0f - static_cast<float>(p.lens_shift_y);
  const projection::Dir3 c = projection::GlobeInverseFar(x, y, p.scale);
  if (c.valid) {
    *mu = -c.z;
  }
  return CameraDirToWorld(rot, c);
}

// Altitude in DEGREES for a world direction, in the GUI shader's own terms
// (preview_renderer.cpp overlayAuxLines: `asin(clamp(-world_dir.z, -1, 1)) * DEG`). Degrees
// rather than the raw z because the line-width rule below is stated in degrees on both sides;
// converting once here is what lets the two implementations be compared without a unit step in
// between.
inline float AltitudeDeg(const MaskDir& dir) {
  return std::asin(std::clamp(-dir.z, -1.0f, 1.0f)) * 180.0f / math::kPi;
}

// Wraps an angle difference in DEGREES into (-180, 180]. Used for CIRCULAR fields (azimuth),
// where a naive subtraction reads the 179 deg -> -179 deg step as 358 deg instead of 2 deg —
// both when measuring the local gradient and when measuring distance to a level. Non-circular
// fields (altitude, angular distance from a direction) must NOT go through this: their range is
// [-90, 90] / [0, 180] and there is no seam to close.
inline float WrapAngleDiffDeg(float diff) {
  while (diff <= -180.0f) {
    diff += 360.0f;
  }
  while (diff > 180.0f) {
    diff -= 360.0f;
  }
  return diff;
}

// Marks the LEVEL SETS of a per-pixel angle field, given in degrees. Row-major W*H in, the same
// W*H out. `levels` may hold one value (the celestial horizon: altitude = 0) or many (a parallel
// / meridian grid, a set of angular-distance circles); every level is drawn into the same output
// mask because the consumer colours a whole annotation CATEGORY at once, not one line at a time.
//
// TWO masks come in, and they are not the same mask. `imaged` says the pixel carries a direction
// at all, and is what the local gradient is measured across; `drawable` says the annotation is
// allowed on that pixel, and is `imaged` narrowed by the configured visible hemisphere. Measuring
// the gradient across `drawable` instead is a defect with a very specific shape: the horizon IS
// the edge of the visible hemisphere, so under `visible: upper` every pixel on the line has its
// vertical neighbour excluded, the vertical difference reads as zero, the width collapses to the
// kAnnotationLineFwidthMinDeg clamp and the line vanishes exactly where it was asked for. The GPU has no such trap —
// fwidth reads the quad's fragments, which the `pixel_visible` branch does not remove.
//
// The rule is the one src/util/annotation_line_width.hpp states, and the preview shader evaluates
// the same rule per fragment (preview_renderer.cpp overlayAuxLines):
//   half_width = clamp(fwidth(field), kAnnotationLineFwidthMinDeg, kAnnotationLineFwidthMaxDeg)
//                * kAnnotationLineHalfWidthPx;   on the line <=> |field - level| < half_width
// The shader's `lineCoverage` applies that same `<` threshold directly (a hard set, not an
// antialiased falloff — measured against a smoothstep profile and found to under-cover by half
// the ink, see doc/testing/testing-architecture.md §4.10). `fwidth` here is |dFdx| + |dFdy|, computed the
// same way on both sides: a forward difference against the right and lower neighbours (the last
// row/column differences backwards instead). The shader does this by re-projecting the
// right/bottom neighbour pixels through `inverseWorldDir` rather than reading the hardware
// `fwidth()` intrinsic — the hardware derivative's 2x2-quad granularity was measured to miscount
// on rectilinear scenes (see overlayAuxLines). The three constants are read from that header
// rather than written here, so the two evaluators cannot drift apart on the numbers.
//
// A FIXED angular half-width is not an option here, which is why this takes the trouble:
// degrees-per-pixel spans orders of magnitude across the lens/FOV space this renderer supports, so
// one constant is either a line invisible at narrow FOV or a band tens of pixels deep at wide FOV.
// A pixel whose neighbours are both outside the lens's domain gets no line: no local scale can be
// estimated there, and guessing one is how a horizon appears in a corner that images nothing.
//
// The local gradient does not depend on the level, so it is measured ONCE per pixel and every
// level is tested against it. That is also why generalizing this function costs nothing: shifting
// the whole field by a constant leaves every neighbour difference unchanged, so a non-zero level
// needs no separate width rule — only the distance term moves.
inline std::vector<uint8_t> LevelSetMaskFromField(const std::vector<float>& field, const std::vector<uint8_t>& imaged,
                                                  const std::vector<uint8_t>& drawable, int width, int height,
                                                  const std::vector<float>& levels, bool circular, int thread_budget,
                                                  float half_width_px = kAnnotationLineHalfWidthPx) {
  const size_t n = static_cast<size_t>(width) * static_cast<size_t>(height);
  std::vector<uint8_t> line(n, 0);
  if (field.size() != n || imaged.size() != n || drawable.size() != n || levels.empty()) {
    return line;
  }
  ParallelRows(height, n, thread_budget, [&](int row_begin, int row_end) {
    for (int py = row_begin; py < row_end; py++) {
      for (int px = 0; px < width; px++) {
        const size_t i = static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px);
        if (drawable[i] == 0) {
          continue;
        }
        float fw = 0.0f;
        bool any = false;
        const int nx = (px + 1 < width) ? px + 1 : px - 1;
        const int ny = (py + 1 < height) ? py + 1 : py - 1;
        if (nx >= 0 && nx < width) {
          const size_t j = static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(nx);
          if (imaged[j] != 0) {
            const float d = field[j] - field[i];
            fw += std::fabs(circular ? WrapAngleDiffDeg(d) : d);
            any = true;
          }
        }
        if (ny >= 0 && ny < height) {
          const size_t j = static_cast<size_t>(ny) * static_cast<size_t>(width) + static_cast<size_t>(px);
          if (imaged[j] != 0) {
            const float d = field[j] - field[i];
            fw += std::fabs(circular ? WrapAngleDiffDeg(d) : d);
            any = true;
          }
        }
        if (!any) {
          continue;
        }
        const float half_width =
            std::clamp(fw, kAnnotationLineFwidthMinDeg, kAnnotationLineFwidthMaxDeg) * half_width_px;
        for (float level : levels) {
          const float d = field[i] - level;
          if (std::fabs(circular ? WrapAngleDiffDeg(d) : d) < half_width) {
            line[i] = 1;
            break;
          }
        }
      }
    }
  });
  return line;
}

}  // namespace mask_detail

// Builds the W*H mask described above: 1 where the lens images a visible piece of sky, 0
// elsewhere. Row-major, indexed py * width + px — the same indexing PostSnapshot walks.
// Returns an empty vector for a degenerate resolution. `thread_budget` is the idle-core budget
// ParallelRows may occupy (see parallel_rows.hpp); the caller computes it, there is no default.
inline std::vector<uint8_t> BuildVisibleMask(const RenderConfig& cfg, const Rotation& rot, float short_pix,
                                             int thread_budget) {
  const int width = cfg.resolution_[0];
  const int height = cfg.resolution_[1];
  if (width <= 0 || height <= 0) {
    return {};
  }
  std::vector<uint8_t> mask(static_cast<size_t>(width) * static_cast<size_t>(height), 0);

  // Reuse the very params the forward path runs on (scale / rot / r_scale), so the mask cannot
  // drift from the projection it is the inverse of.
  const lm_proj::ProjParams p = BuildProjParams(cfg, rot, short_pix);
  float forward[3];
  mask_detail::CameraForward(rot, forward);

  ParallelRows(height, mask.size(), thread_budget, [&](int row_begin, int row_end) {
    for (int py = row_begin; py < row_end; py++) {
      for (int px = 0; px < width; px++) {
        const mask_detail::MaskDir dir = mask_detail::PixelToWorld(cfg, p, rot, px, py);
        const bool on = dir.valid && mask_detail::VisibleByRange(cfg.visible_, dir.z) &&
                        mask_detail::FrontVisible(cfg.front_, forward, dir.x, dir.y, dir.z);
        mask[static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)] = on ? 1 : 0;
      }
    }
  });
  return mask;
}

static_assert(static_cast<int>(RenderConfig::kFull) == lm_proj::kProjVisibleFull,
              "lm_proj::kProjVisibleFull restates RenderConfig::kFull for the device-side headers");

// lm_proj::NeedsFarXyzShadow read off a RenderConfig. A forwarding call, not a second spelling of
// the gate: the three-way conjunction lives in the shared header only.
inline bool NeedsFarXyzShadow(const RenderConfig& cfg) {
  return lm_proj::NeedsFarXyzShadow(static_cast<int>(cfg.lens_.type_), cfg.globe_back_fade_,
                                    static_cast<int>(cfg.visible_), cfg.front_);
}

// BuildVisibleMask's twin for the globe's FAR side: 1 where the direction a pixel's ray LEAVES the
// sphere through (mask_detail::GlobeFarPixelToWorld) passes the same two clips — `visible` and
// `front` — judged on that direction itself, never on the near one. On the globe one pixel images
// two sky directions, generally at different altitudes, and each is shown or hidden on its own:
// under `visible: upper` looking down, a pixel whose near point is below the horizon can still
// show a far point above it, and a pixel whose near point is above it must not show a far point
// below it.
//
// Empty unless NeedsFarXyzShadow(cfg) — i.e. exactly when the far side's energy is kept as a
// separate sum. With no far side (not the globe, or fade <= 0) there is nothing to gate; with no
// clip configured every far direction would read 1 and PostSnapshot's combination falls back to
// the plain total anyway, so the sweep would buy nothing.
inline std::vector<uint8_t> BuildFarVisibleMask(const RenderConfig& cfg, const Rotation& rot, float short_pix,
                                                int thread_budget) {
  const int width = cfg.resolution_[0];
  const int height = cfg.resolution_[1];
  if (width <= 0 || height <= 0 || !NeedsFarXyzShadow(cfg)) {
    return {};
  }
  std::vector<uint8_t> mask(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
  const lm_proj::ProjParams p = BuildProjParams(cfg, rot, short_pix);
  float forward[3];
  mask_detail::CameraForward(rot, forward);

  ParallelRows(height, mask.size(), thread_budget, [&](int row_begin, int row_end) {
    for (int py = row_begin; py < row_end; py++) {
      for (int px = 0; px < width; px++) {
        float mu = 0.0f;
        const mask_detail::MaskDir far_dir = mask_detail::GlobeFarPixelToWorld(cfg, p, rot, px, py, &mu);
        const bool on = far_dir.valid && mask_detail::VisibleByRange(cfg.visible_, far_dir.z) &&
                        mask_detail::FrontVisible(cfg.front_, forward, far_dir.x, far_dir.y, far_dir.z);
        mask[static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)] = on ? 1 : 0;
      }
    }
  });
  return mask;
}

}  // namespace lumice

#endif  // CORE_LENS_PROJ_BUILD_H_
