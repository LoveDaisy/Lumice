#ifndef LUMICE_PRISM_PATH_SHARED_H_
#define LUMICE_PRISM_PATH_SHARED_H_

#include "lm_shims.h"

namespace lumice {
namespace prism {

// One regular prism at pool offset zero. A literal packs one-based polygon
// indices, first hit in the low nibble. Zero denotes a rejected proposal.
LM_CONSTANT uint32_t kMaxHits = 7;
LM_CONSTANT uint32_t kMaxPaths = 24;
// Unit circumdiameter, checked against the host's double-precision vertices.
LM_CONSTANT float kVertexRadius = 0.5f;
LM_CONSTANT float kHalfWidth = kVertexRadius / 2;
LM_CONSTANT float kApothem = 0.4330127018922193f;
LM_CONSTANT float kGuard = 0.0001f;
struct Path {
  uint32_t polygons;
  uint32_t sides;
  float nx, ny, z_sign, basal_exit, sin_lo, sin_hi;
  uint32_t basal_before[kMaxHits - 1];  // Basal reflections preceding each side crossing.
  float bounds[kMaxHits - 1][4];        // Lower slope/intercept, upper slope/intercept.
};
struct PathSet {
  uint32_t count;
  float height;
  Path paths[kMaxPaths];
};
static_assert(sizeof(Path) == 152 && sizeof(PathSet) == 3656, "Metal inline argument layout");

LM_FN uint32_t EntryPolygon(uint32_t literal) {
  return (literal & 15u) - 1u;  // Zero maps to the unsigned invalid-face sentinel.
}

struct Range {
  float lo, hi;
};

// Air tangent coordinates (t,z): |u.n| dOmega = dt dz. In ice H=sqrt(n^2-z^2)
// is horizontal optical momentum, t/H=sin(atan(r)). A basal exit needs H<=1;
// the air disk requires z^2+t^2<=1. Return z before applying the first basal
// hit's sign. Bounds are padded outwards; the actual trace decides acceptance.
LM_FN Range ZRange(LM_CONSTANT_REF const Path& path, float n) {
  const float s = LM_FMAX(0.0f, LM_FMAX(path.sin_lo, -path.sin_hi));
  if (s >= 1.0f) {
    return {};
  }
  const float hi = LM_SQRT(LM_FMAX(0.0f, (1 - s * s * n * n) / (1 - s * s)));
  const float lo = path.basal_exit ? LM_SQRT(n * n - 1) - kGuard : 0;
  return { path.z_sign == 0 ? -hi : lo, hi };
}

LM_FN Range TRange(LM_CONSTANT_REF const Path& path, float n, float z) {
  const float h = LM_SQRT(n * n - z * z);
  const float cap = LM_SQRT(LM_FMAX(0.0f, 1 - z * z));
  return { LM_FMAX(-cap, h * path.sin_lo), LM_FMIN(cap, h * path.sin_hi) };
}

LM_FN Range YRange(LM_CONSTANT_REF const Path& path, float n, float z, float t) {
  const float r = t / LM_SQRT(n * n - z * z - t * t);
  Range y{ -kHalfWidth, kHalfWidth };
  for (uint32_t j = 0; j < path.sides; ++j) {
    LM_CONSTANT_REF const float* b = path.bounds[j];
    y.lo = LM_FMAX(y.lo, b[0] * r + b[1] - kGuard);
    y.hi = LM_FMIN(y.hi, b[2] * r + b[3] + kGuard);
  }
  return y;
}

// In the unfolded prism, h is positive along the vertical direction of
// travel. At inward distance l, h + l*|z|/normal must be in slab k after
// k basal reflections. Intersect those constraints with the entry face.
LM_FN Range HeightRange(LM_CONSTANT_REF const Path& path, float height, float n, float z, float t, float y) {
  const float inv = 1 / LM_SQRT(n * n - z * z - t * t);
  const float r = t * inv;
  const float extent = height * 0.5f;
  Range band{ -extent, extent };
  for (uint32_t j = 0; j < path.sides; ++j) {
    // Intersect (-l, y+r*l) with the segment between the two endpoints
    // relative to the entry plane. Skip grazing constraints.
    LM_CONSTANT_REF const float* b = path.bounds[j];
    const float dx = b[2] - b[0], dy = b[3] - b[1];
    const float den = dy + r * dx;
    if (LM_FABS(den) > kGuard) {
      const float l = ((b[1] - y) * dx - b[0] * dy) / den;
      const float center = path.basal_before[j] * height - l * LM_FABS(z) * inv;
      band.lo = LM_FMAX(band.lo, center - extent - kGuard);
      band.hi = LM_FMIN(band.hi, center + extent + kGuard);
    }
  }
  return band;
}

}  // namespace prism
}  // namespace lumice
#endif  // LUMICE_PRISM_PATH_SHARED_H_
