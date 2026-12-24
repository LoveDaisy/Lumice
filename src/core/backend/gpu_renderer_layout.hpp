#ifndef CORE_BACKEND_GPU_RENDERER_LAYOUT_H_
#define CORE_BACKEND_GPU_RENDERER_LAYOUT_H_

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "config/color_class_table.hpp"
#include "core/camera_rotation.hpp"
#include "core/lens_proj_build.hpp"

namespace lumice {

// Host layout only. All offsets and extents count scalar elements, never bytes.
// Retained independently of session RenderConfig pointers for between-session drains.
struct GpuRendererLayout {
  static constexpr uint32_t kNoFar = UINT32_MAX;
  struct Slice {
    size_t pixels = 0;
    size_t xyz_off = 0;
    size_t far_off = kNoFar;
    size_t lane_off = 0;
    size_t lane_size = 0;
  };
  std::vector<Slice> slices;
  size_t pixels = 0;
  size_t far_pixels = 0;
  size_t lane_size = 0;

  template <typename Dims>
  void Build(const Dims& dims, const std::vector<bool>& far_flags) {
    assert(dims.size() == far_flags.size());
    slices.resize(dims.size());
    pixels = 0;
    far_pixels = 0;
    lane_size = 0;
    for (size_t i = 0; i < dims.size(); ++i) {
      auto& s = slices[i];
      s = {};
      s.pixels = static_cast<size_t>(dims[i].first) * static_cast<size_t>(dims[i].second);
      s.xyz_off = pixels * 3u;
      pixels += s.pixels;
    }
    for (size_t i = 0; i < dims.size(); ++i) {
      if (far_flags[i]) {
        slices[i].far_off = (pixels + far_pixels) * 3u;
        far_pixels += slices[i].pixels;
      }
    }
  }

  // Called after the backend prepares and clamps its color table.
  void PrepareLanes(const ColorClassTable& table, size_t legacy_count) {
    size_t prefix = 0;
    for (size_t i = 0; i < slices.size(); ++i) {
      auto& s = slices[i];
      s.lane_off = table.DeviceOffset(prefix, i, legacy_count);
      s.lane_size = table.DeviceOffset(s.pixels, 1, legacy_count);
      prefix += s.pixels;
    }
    lane_size = table.DeviceOffset(pixels, slices.size(), legacy_count);
  }

  size_t XyzSize() const { return (pixels + far_pixels) * 3u; }
};

inline lm_proj::ProjParams BuildGpuRendererProjection(const RenderConfig& render) {
  return BuildProjParams(render, MakeCameraRotation(render),
                         static_cast<float>(std::min(render.resolution_[0], render.resolution_[1])));
}

}  // namespace lumice

#endif  // CORE_BACKEND_GPU_RENDERER_LAYOUT_H_
