#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace lumice::presenter {

enum class SkyRasterLayout { kDualFisheye = 0, kEqualSolidAngleAtlas = 1 };

// Borrowed row-major scalar view; the owner keeps storage alive through upload.
// Atlas rows ascend from display z=-1 to +1; columns span longitude [-pi,pi).
// Finite nonnegative values are magnitudes; all other cells are unavailable.
struct SkyRasterLayer {
  SkyRasterLayout layout = SkyRasterLayout::kDualFisheye;
  const double* pixels = nullptr;
  std::size_t pixel_count = 0;
  int width = 0, height = 0;
  // Proper orthonormal world-to-display rotation, row-major; atlas only.
  std::array<float, 9> rotation{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  const void* identity = nullptr;
  std::uint64_t revision = 0;  // Owner increments when storage contents change in place.
  // Negative selects Auto; nonnegative fixes the transfer to a shared reference peak.
  double normalization_max = -1;
  bool valid = false;

  bool Valid() const {
    if (!valid || !pixels || width <= 0 || height <= 0 ||
        pixel_count / static_cast<std::size_t>(width) != static_cast<std::size_t>(height) ||
        pixel_count % static_cast<std::size_t>(width) != 0) {
      return false;
    }
    if (layout == SkyRasterLayout::kDualFisheye) {
      return true;
    }
    if (layout != SkyRasterLayout::kEqualSolidAngleAtlas) {
      return false;
    }
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) {
        float dot = 0;
        for (int k = 0; k < 3; ++k) {
          dot += rotation[3 * i + k] * rotation[3 * j + k];
        }
        if (!std::isfinite(dot) || std::abs(dot - (i == j ? 1.f : 0.f)) > 1e-5f) {
          return false;
        }
      }
    }
    const auto& m = rotation;
    return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) +
               m[2] * (m[3] * m[7] - m[4] * m[6]) >
           0;
  }
  bool operator==(const SkyRasterLayer& other) const {
    return layout == other.layout && pixels == other.pixels && pixel_count == other.pixel_count &&
           width == other.width && height == other.height && rotation == other.rotation && identity == other.identity &&
           revision == other.revision && normalization_max == other.normalization_max && valid == other.valid;
  }
  bool operator!=(const SkyRasterLayer& other) const { return !(*this == other); }
};

}  // namespace lumice::presenter
