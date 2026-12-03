#pragma once

#include <array>
#include <cmath>

namespace lumice {

// Equal-area sight-line atlas: +Z on the left, -Z on the right, world +Y up
// in atlas coordinates (texture row increases with Y). The rim extends two texels
// beyond the equator so its bilinear footprint never meets an unavailable edge.
struct DualFisheyeGrid {
  static constexpr int kSide = 128, kWidth = 2 * kSide, kHeight = kSide;
  static constexpr float kRadiusScale = 0.96f;  // Also supplied to GLSL as a uniform.
  static constexpr double kRadius = kSide * 0.5 * kRadiusScale;
  static constexpr double kDiscMax = 1.0 + 2.0 / kRadius;
  static std::array<double, 3> Direction(double x, double y, bool lower) {
    const double u = (x - kSide * 0.5) / kRadius, v = (y - kSide * 0.5) / kRadius;
    const double r2 = u * u + v * v, xy = std::sqrt(2.0 - r2);
    return { u * xy, v * xy, (lower ? -1 : 1) * (1.0 - r2) };
  }
  // Pixel-edge coordinates, not normalized UVs; texel centres are integer + 0.5.
  static std::array<double, 2> Project(const double sky[3]) {
    const double scale = kRadius / std::sqrt(1.0 + std::abs(sky[2]));
    return { (sky[2] < 0 ? kSide : 0) + kSide * 0.5 + scale * sky[0], kSide * 0.5 + scale * sky[1] };
  }
};

}  // namespace lumice
