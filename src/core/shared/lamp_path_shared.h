#ifndef LUMICE_LAMP_PATH_SHARED_H_
#define LUMICE_LAMP_PATH_SHARED_H_

#include "divergent_shared.h"
#include "prism_path_shared.h"

namespace lumice {
namespace divergent {

LM_FN float DrawLampRange(prism::Range range, LM_THREAD lm_pcg::PcgStream& stream) {
  return range.lo + (range.hi - range.lo) * OpenUniform(stream);
}

// Proposal only. Keep full support even if the predicted band misses a
// physical hit. Both branches pay the marginal density at the sampled h.
LM_FN float DrawLampHeight(prism::Range band, float height, LM_THREAD lm_pcg::PcgStream& stream, LM_THREAD float& h) {
  const prism::Range face{ -0.5f * height, 0.5f * height };
  const float width = band.hi - band.lo;
  if (width <= prism::kGuard) {
    h = DrawLampRange(face, stream);
    return height;
  }
  constexpr float kFull = 1.0f / 32;
  h = DrawLampRange(lm_pcg::pcg_uniform(stream) < kFull ? face : band, stream);
  const float in_band = h >= band.lo && h <= band.hi ? (1 - kFull) / width : 0;
  return 1 / (kFull / height + in_band);
}

// Nonempty plan and validated ice index required. A miss consumes this root.
LM_FN float SampleLampPath(LM_CONSTANT_REF const prism::PathSet& plan, float n, LM_THREAD lm_pcg::PcgStream& stream,
                           LM_THREAD float* d, LM_THREAD float* p, LM_THREAD uint32_t& literal,
                           bool guide_height = false) {
  literal = 0;
  const auto pick = static_cast<uint32_t>(OpenUniform(stream) * plan.count);
  LM_CONSTANT_REF const prism::Path& path = plan.paths[LM_MIN(pick, plan.count - 1u)];
  const auto zr = prism::ZRange(path, n);
  if (zr.hi <= zr.lo) {
    return 0;
  }
  const float z = DrawLampRange(zr, stream) * (path.z_sign < 0 ? -1.0f : 1.0f);
  const auto tr = prism::TRange(path, n, z);
  if (tr.hi <= tr.lo) {
    return 0;
  }
  const float t = DrawLampRange(tr, stream);
  const auto yr = prism::YRange(path, n, z, t);
  if (yr.hi <= yr.lo) {
    return 0;
  }
  const float y = DrawLampRange(yr, stream);
  const float x = -LM_SQRT(LM_FMAX(0.0f, 1 - z * z - t * t));
  if (x >= 0) {
    return 0;
  }
  const float a = prism::kApothem;
  d[0] = x * path.nx - t * path.ny;
  d[1] = x * path.ny + t * path.nx;
  d[2] = z;
  p[0] = a * path.nx - y * path.ny;
  p[1] = a * path.ny + y * path.nx;
  float height_weight = plan.height;
  if (guide_height) {
    float h;
    height_weight = DrawLampHeight(prism::HeightRange(path, plan.height, n, z, t, y), plan.height, stream, h);
    p[2] = z < 0 ? -h : h;
  } else {
    p[2] = plan.height * (OpenUniform(stream) - 0.5f);
  }
  literal = path.polygons;
  // A_proj/(S/2) cancels the projected-area selection denominator. Divide by
  // 4pi*(S/2), multiplying by the inverse joint density of literal,z,t,y,height.
  const float half_surface = 1.5f * (a + plan.height);
  return plan.count * (zr.hi - zr.lo) * (tr.hi - tr.lo) * (yr.hi - yr.lo) * height_weight /
         (4 * LM_PI_F * half_surface);
}

}  // namespace divergent
}  // namespace lumice
#endif  // LUMICE_LAMP_PATH_SHARED_H_
