#ifndef LUMICE_CORE_BACKEND_GPU_SCENE_PACK_HPP_
#define LUMICE_CORE_BACKEND_GPU_SCENE_PACK_HPP_

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "config/color_class_table.hpp"
#include "config/color_gate_table.hpp"
#include "core/def.hpp"
#include "core/device_filter_desc.hpp"
#include "util/logger.hpp"

namespace lumice {
struct ScatteringSetting;

inline constexpr size_t kGpuColorMaxGroupsPerSlot = 4;
inline constexpr size_t kGpuMaxColorClasses = 16;

// Logical tables have no platform allocation or address-space assumptions.
struct GpuFilterColorPack {
  size_t max_ci = 0;
  std::vector<DeviceFilterDesc> filters;
  std::vector<DeviceFilterDesc> colors;
  std::vector<DeviceFilterDesc> sub_descs;
  std::vector<uint8_t> and_term_counts;
  std::vector<uint8_t> component_bits;
  ColorGateTable gates;
  ColorClassTable classes;
  size_t class_count = 0;
  bool has_color_groups = false;
  ColorDegradeCounts degrade;
};
GpuFilterColorPack BuildGpuFilterColorPack(const SceneConfig* scene, const RaypathColorConfig* color, Logger& logger);

// Offsets in shapes count elements. Triangle face IDs stay local here: CUDA
// uploads uint16 IDs, Metal adds each shape's polygon offset into uint32 IDs.
struct GpuCrystalPack {
  std::vector<float> poly_n, poly_d, tri_vtx, tri_norm, tri_area;
  std::vector<uint8_t> poly_fn;
  std::vector<uint16_t> tri_to_poly;
  std::vector<std::array<uint32_t, 4>> shapes;
  void Append(const Crystal& crystal, const ScatteringSetting* entry_setting, size_t reachable_hits);
};

// Layout reservation never allocates host storage for large native buffers.
class GpuBufferLayout {
 public:
  uint32_t Reserve(size_t bytes);
  size_t Size() const { return size_; }

 private:
  size_t size_ = 0;
};

// Scene payload builder; all offsets and extents are bytes, aligned to 16.
class GpuPackedBytes {
 public:
  uint32_t Reserve(size_t bytes) {
    const auto offset = layout_.Reserve(bytes);
    data.resize(layout_.Size());
    return offset;
  }
  template <typename T>
  uint32_t Append(const std::vector<T>& values) {
    const auto offset = Reserve(values.size() * sizeof(T));
    if (!values.empty()) {
      std::memcpy(data.data() + offset, values.data(), values.size() * sizeof(T));
    }
    return offset;
  }
  std::vector<uint8_t> data;

 private:
  GpuBufferLayout layout_;
};

}  // namespace lumice
#endif
