#ifndef LUMICE_LAMP_PATH_SHARED_H_
#define LUMICE_LAMP_PATH_SHARED_H_

#include "divergent_shared.h"

namespace lumice {
namespace divergent {

// One regular prism at pool offset zero. A literal packs one-based polygon
// indices, first hit in the low nibble. Zero denotes a rejected proposal.
LM_CONSTANT uint32_t kLampMaxHits = 7;
LM_CONSTANT uint32_t kLampMaxPaths = 24;
// Unit circumdiameter, checked against the host's double-precision vertices.
LM_CONSTANT float kLampVertexRadius = 0.5f;
LM_CONSTANT float kLampHalfWidth = kLampVertexRadius / 2;
LM_CONSTANT float kLampApothem = 0.4330127018922193f;
LM_CONSTANT float kLampGuard = 0.0001f;
struct LampPath {
  uint32_t polygons;
  uint32_t sides;
  float nx, ny, z_sign, basal_exit, sin_lo, sin_hi;
  float bounds[kLampMaxHits - 1][4];  // Lower slope/intercept, upper slope/intercept.
};
struct LampPlan {
  uint32_t count;
  float height;
  LampPath paths[kLampMaxPaths];
};
static_assert(sizeof(LampPath) == 128 && sizeof(LampPlan) == 3080, "Metal inline argument layout");

LM_FN uint32_t LampEntryPolygon(uint32_t literal) {
  return (literal & 15u) - 1u;  // Zero maps to the unsigned invalid-face sentinel.
}

struct LampRange {
  float lo, hi;
};

// Air tangent coordinates (t,z): |u.n| dOmega = dt dz. In ice H=sqrt(n^2-z^2)
// is horizontal optical momentum, t/H=sin(atan(r)). A basal exit needs H<=1;
// the air disk requires z^2+t^2<=1. Return z before applying the first basal
// hit's sign. Bounds are padded outwards; the actual trace decides acceptance.
LM_FN LampRange LampZRange(LM_CONSTANT_REF const LampPath& path, float n) {
  const float s = LM_FMAX(0.0f, LM_FMAX(path.sin_lo, -path.sin_hi));
  if (s >= 1.0f) {
    return {};
  }
  const float hi = LM_SQRT(LM_FMAX(0.0f, (1 - s * s * n * n) / (1 - s * s)));
  const float lo = path.basal_exit ? LM_SQRT(n * n - 1) - kLampGuard : 0;
  return { path.z_sign == 0 ? -hi : lo, hi };
}

LM_FN LampRange LampTRange(LM_CONSTANT_REF const LampPath& path, float n, float z) {
  const float h = LM_SQRT(n * n - z * z);
  const float cap = LM_SQRT(LM_FMAX(0.0f, 1 - z * z));
  return { LM_FMAX(-cap, h * path.sin_lo), LM_FMIN(cap, h * path.sin_hi) };
}

LM_FN LampRange LampYRange(LM_CONSTANT_REF const LampPath& path, float n, float z, float t) {
  const float r = t / LM_SQRT(n * n - z * z - t * t);
  LampRange y{ -kLampHalfWidth, kLampHalfWidth };
  for (uint32_t j = 0; j < path.sides; ++j) {
    LM_CONSTANT_REF const float* b = path.bounds[j];
    y.lo = LM_FMAX(y.lo, b[0] * r + b[1] - kLampGuard);
    y.hi = LM_FMIN(y.hi, b[2] * r + b[3] + kLampGuard);
  }
  return y;
}

LM_FN float DrawLampRange(LampRange range, LM_THREAD lm_pcg::PcgStream& stream) {
  return range.lo + (range.hi - range.lo) * OpenUniform(stream);
}

// Nonempty plan and validated ice index required. A miss consumes this root.
LM_FN float SampleLampPath(LM_CONSTANT_REF const LampPlan& plan, float n, LM_THREAD lm_pcg::PcgStream& stream,
                           LM_THREAD float* d, LM_THREAD float* p, LM_THREAD uint32_t& literal) {
  literal = 0;
  const auto pick = static_cast<uint32_t>(OpenUniform(stream) * plan.count);
  LM_CONSTANT_REF const LampPath& path = plan.paths[LM_MIN(pick, plan.count - 1u)];
  const auto zr = LampZRange(path, n);
  if (zr.hi <= zr.lo) {
    return 0;
  }
  const float z = DrawLampRange(zr, stream) * (path.z_sign < 0 ? -1.0f : 1.0f);
  const auto tr = LampTRange(path, n, z);
  if (tr.hi <= tr.lo) {
    return 0;
  }
  const float t = DrawLampRange(tr, stream);
  const auto yr = LampYRange(path, n, z, t);
  if (yr.hi <= yr.lo) {
    return 0;
  }
  const float y = DrawLampRange(yr, stream);
  const float x = -LM_SQRT(LM_FMAX(0.0f, 1 - z * z - t * t));
  if (x >= 0) {
    return 0;
  }
  const float a = kLampApothem;
  d[0] = x * path.nx - t * path.ny;
  d[1] = x * path.ny + t * path.nx;
  d[2] = z;
  p[0] = a * path.nx - y * path.ny;
  p[1] = a * path.ny + y * path.nx;
  p[2] = plan.height * (OpenUniform(stream) - 0.5f);
  literal = path.polygons;
  // A_proj/(S/2) cancels the projected-area selection denominator. Divide by
  // 4pi*(S/2), multiplying by the inverse joint density of literal,z,t,y,height.
  const float half_surface = 1.5f * (a + plan.height);
  return plan.count * (zr.hi - zr.lo) * (tr.hi - tr.lo) * (yr.hi - yr.lo) * plan.height / (4 * LM_PI_F * half_surface);
}

}  // namespace divergent
}  // namespace lumice
#endif  // LUMICE_LAMP_PATH_SHARED_H_
