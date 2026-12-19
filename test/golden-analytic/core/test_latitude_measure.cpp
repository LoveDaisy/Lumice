#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "core/lat_lut.hpp"
#include "core/sample_transform.hpp"

namespace {
using lumice::DistributionType;
constexpr double kDeg = lumice::math::kDegreeToRadD;
constexpr int kTicks = 1 << 24;

// Count quantiles of the actual transform, not differences of the CDF used to build it.
double FractionBelow(const lumice::LatLut& lut, double degrees) {
  int lo = 0;
  int hi = kTicks;
  while (lo < hi) {
    const int mid = (lo + hi) / 2;
    const auto sample = lumice::TransformLatitudeLut(lut, { static_cast<float>(mid) / kTicks, 0 });
    if (lumice::math::kHalfPi - sample.radians < degrees * kDeg) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return static_cast<double>(lo) / kTicks;
}

// Independent midpoint integration in angle. At a pole both branches have equal weight;
// the periodic Laplace images beyond the first pair contribute a common factor.
double PolarMass(double a, double b, double scale, bool gaussian) {
  const int n = std::max(256, static_cast<int>(std::ceil((b - a) / scale * 4096)));
  const double step = (b - a) / n;
  double sum = 0;
  for (int i = 0; i < n; ++i) {
    const double t = a + (i + 0.5) * step;
    const double x = t / scale;
    sum += std::sin(t * kDeg) * (gaussian ? std::exp(-0.5 * x * x) : std::exp(-x) + std::exp((t - 360) / scale));
  }
  return step * sum;
}

TEST(LatitudeMeasure, PolarCapAndContinuousTail) {
  for (bool gaussian : { false, true }) {
    const float scale = gaussian ? 0.5f : 7.096230506896973f;
    const auto lut =
        lumice::BuildLatLut({ gaussian ? DistributionType::kGaussian : DistributionType::kLaplacian, 90, scale });
    EXPECT_EQ(lut.cdf.front(), 0);
    EXPECT_EQ(lut.cdf.back(), 1);
    EXPECT_TRUE(std::is_sorted(lut.cdf.begin(), lut.cdf.end()));
    EXPECT_TRUE(std::is_sorted(lut.theta.begin(), lut.theta.end()));
    const double total = PolarMass(0, 180, scale, gaussian);
    auto check = [&](double a, double b, double tolerance) {
      const double expected = PolarMass(a, b, scale, gaussian) / total;
      const double actual = FractionBelow(lut, b) - FractionBelow(lut, a);
      // Two boundary ticks, plus <1% (roughly the counting noise of a 15 ppm bin in
      // 500M draws); halve that budget in the better populated body and polar cap.
      EXPECT_NEAR(actual, expected, tolerance * expected + 2.0 / kTicks) << scale << ": " << a << " to " << b;
    };
    for (int i = 0; i < 8; ++i) {
      check(i * 180.0 / 32768, (i + 1) * 180.0 / 32768, 0.005);
    }
    for (int i = 0; i < 32; ++i) {
      check(i * scale / 8, (i + 1) * scale / 8, 0.005);
    }
    if (!gaussian) {
      check(70.67745, 70.98455, 0.01);
      check(70.98455, 78.66210, 0.01);  // Just below the former endpoint atom.
      check(70.98455, 78.66211, 0.01);
      check(78.66211, 180, 0.01);
      for (int i = 0; i < 100; ++i) {
        check(60 + 0.3 * i, 60 + 0.3 * (i + 1), 0.01);
      }
    }
  }
}

// Integrate in native proposal coordinates, independently of the folded-cell
// construction. Classify the flip by the sign of cos(raw latitude), and the
// hemisphere by sin(raw latitude). The cut separates two populated local bands.
TEST(LatitudeMeasure, JointFoldWithPinnedAzimuthAndRoll) {
  struct Case {
    lumice::Distribution lat;
    double cut;
  };
  for (const auto& c :
       { Case{ { DistributionType::kLaplacian, 89.7f, 0.5f }, 89 },
         Case{ { DistributionType::kLaplacian, -93, 4 }, -84 }, Case{ { DistributionType::kLaplacian, 28, 92 }, 20 },
         Case{ { DistributionType::kGaussian, -89.8f, 0.5f }, -89.5 },
         Case{ { DistributionType::kGaussian, 110, 62 }, 45 }, Case{ { DistributionType::kUniform, 89, 6 }, 88.5 },
         Case{ { DistributionType::kZigzag, -45, 100 }, 60 } }) {
    SCOPED_TRACE(c.lat.center);
    std::array<double, 4> expected{}, actual{};
    double total = 0;
    const auto lut = lumice::BuildLatLut(c.lat);
    constexpr int kN = 1 << 18;
    const double cut = std::sin(c.cut * kDeg);
    for (int i = 0; i < kN; ++i) {
      const double u = (i + 0.5) / kN;
      double x = u - 0.5, weight = 1;
      if (c.lat.type == DistributionType::kLaplacian) {
        x *= 64;
        weight = std::exp(-std::abs(x));
      } else if (c.lat.type == DistributionType::kGaussian) {
        x *= 18;
        weight = std::exp(-0.5 * x * x);
      } else if (c.lat.type == DistributionType::kZigzag) {
        x = std::sin(lumice::math::kPiD * x);
      }
      double raw = (c.lat.center + x * c.lat.spread) * kDeg;
      if (c.lat.type == DistributionType::kZigzag) {
        raw = std::abs(raw);
      }
      weight *= std::abs(std::cos(raw));
      expected[2 * (std::sin(raw) > cut) + (std::cos(raw) < 0)] += weight;
      total += weight;

      // A rank-one lattice for the two uniforms, not the production RNG.
      const float flip = static_cast<float>((i * 162017u) % kN) / kN;
      const auto lat = lumice::TransformLatitudeLut(lut, { static_cast<float>(u), flip });
      const auto angles = lumice::ComposeAxisAngles(lat, 20, -35);
      const bool az_flipped = std::cos(angles[0] - 20 * kDeg) < 0;
      const bool roll_flipped = std::cos(angles[2] + 35 * kDeg) < 0;
      if (az_flipped != roll_flipped) {
        FAIL() << "Azimuth and roll must flip together";
      }
      actual[2 * (angles[1] > c.cut * kDeg) + az_flipped] += 1.0 / kN;
    }
    // Absolute mass: allow four native steps (64/N) for cut crossings,
    // finite lattice discrepancy and the 1/8188 flip quantization error.
    for (int j = 0; j < 4; ++j) {
      EXPECT_NEAR(actual[j], expected[j] / total, 0.001);
    }
  }
}
}  // namespace
