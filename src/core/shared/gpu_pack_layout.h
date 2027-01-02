#ifndef LUMICE_CORE_SHARED_GPU_PACK_LAYOUT_H_
#define LUMICE_CORE_SHARED_GPU_PACK_LAYOUT_H_

#if !defined(__METAL_VERSION__)
#include <cstdint>
#endif


namespace lumice {
// All fields are byte offsets. Every region begins on a 16-byte boundary.
struct GpuSceneOffsets {
  uint32_t filters;
  uint32_t colors;
  uint32_t sub_descs;
  uint32_t and_terms;
  uint32_t component_bits;
  uint32_t lat_lut;
};
struct GpuGeometryOffsets {
  uint32_t normals;
  uint32_t distances;
  uint32_t face_numbers;
};
struct GpuCaptureOffsets {
  uint32_t masks;
  uint32_t weights;
  uint32_t count;
  uint32_t recorder;
};
struct GpuStatsOffsets {
  uint32_t counter;
  uint32_t exits;
  uint32_t landed;
  uint32_t anchor;
};
static_assert(sizeof(GpuSceneOffsets) == 24, "Scene offsets ABI");
static_assert(sizeof(GpuGeometryOffsets) == 12, "Geometry offsets ABI");
static_assert(sizeof(GpuCaptureOffsets) == 16, "Capture offsets ABI");
static_assert(sizeof(GpuStatsOffsets) == 16, "Stats offsets ABI");
}  // namespace lumice
#endif
