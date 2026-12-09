#pragma once
#include <cstdint>
#include <vector>
namespace lumice::gui {
struct XyzTextureMeta {
  // LUMICE_RawXyzResult::snapshot_intensity — the relative-mode denominator.
  float snapshot_intensity = 0.0f;
  // LUMICE_RawXyzResult::emitted_energy — the absolute-mode denominator.
  float emitted_energy = 0.0f;
  // The mono auto-EV anchor in the texture's own units: axis_solid_angle * anchor_l99_sky, the
  // product SyncFromPoller (app.cpp) stores in GuiState::p99_raw_y for the mono path. Stored as
  // the product rather than the two factors so a reopened document recomputes ev_auto from the
  // very float the live view used.
  float mono_anchor = 0.0f;
  // LUMICE_RawXyzResult::effective_pixels — status-bar statistic only.
  int effective_pixels = 0;
};

enum class TextureMode : int {
  // 8-bit sRGB texels that already carry the sky colour, drawn as they are. Two producers, and
  // neither can be corrected at display time: ClearTexture()'s 1x1 black pixel, and a .lmc
  // written before the format carried radiance-only textures (v <= 3), whose sky is summed into
  // every texel and cannot be un-summed where the bake clipped.
  kSrgbComposited = 0,
  // Float XYZ radiance: the live simulation, and a .lmc from format v5 on, whose texture section
  // is the live frame's floats — so a reopened document renders through the branch the live
  // view rendered through, on the same bytes.
  kXyz = 1,
  // 8-bit sRGB texels carrying the halo's radiance ALONE — exposure already applied, no sky.
  // The shader applies the target lens's relative illumination, then sky only in Normal, by the same
  // lines and in the same order as the XYZ branch. Producers: the raypath-colour composite the
  // server bakes, and a v4 .lmc (the format that baked exposure into 8 bits).
  kSrgbRadiance = 2,
};
}  // namespace lumice::gui
