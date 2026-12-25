// Unit tests for the auto-EV anchor algorithm (core/ev_anchor.hpp), the single owner shared by
// the GUI mono path (via LUMICE_ComputeP99Y / LUMICE_ComputeEvAuto) and the server composite path
// (via NthElementP99 / TargetWhiteToLinear).

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "core/anchor_buffer.hpp"
#include "core/ev_anchor.hpp"
#include "gtest/gtest.h"
#include "include/lumice_render.h"

namespace lumice {
namespace {

// Helper: build a packed XYZ buffer (stride 3) of size w*h, with Y filled from a row-major
// vector of length w*h and X/Z left at 0 (ComputeP99Y looks only at channel 1).
std::vector<float> MakeXyz(int w, int h, const std::vector<float>& y_values) {
  std::vector<float> data(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 0.0f);
  for (size_t i = 0; i < y_values.size(); ++i) {
    data[i * 3 + 1] = y_values[i];
  }
  return data;
}

// (The former T1 pinned the f=1 fine path against a no-sizes overload of ComputeP99Y. That
// overload is gone: the function now takes a borrowed `const float*`, which carries no length to
// fall back on, so img_width/img_height became required. With only one call shape left the case
// reduced to asserting a value equals itself, so it was deleted rather than kept as a tautology.
// T2-T4 below still cover the box-sum exact values, the all-zero fallback and the wc=0 guard.)

// T2 — f=2 correctness on a 4x4 image: hand-verify the box-sum + P99 + /f^2.
//
// Layout (Y channel, row-major 4x4):
//   1  2 |  3  4
//   5  6 |  7  8
//   ----+-----
//   9 10 | 11 12
//  13 14 | 15 16
//
// Four 2x2 coarse bins (f=2), each sum:
//   top-left:     1+2+5+6   = 14
//   top-right:    3+4+7+8   = 22
//   bottom-left:  9+10+13+14= 46
//   bottom-right: 11+12+15+16=54
//
// P99 over the 4 nonzero coarse Y values:
//   sorted = {14, 22, 46, 54}; pos = 3 * 0.99 = 2.97 -> 46 + 0.97 * 8 = 53.76.
// Returned value = 53.76 / (f^2 = 4) = 13.44.
TEST(EvAnchor, ComputeP99YBoxSumsCoarselyAndFallsBackWhenItCannot) {
  std::vector<float> y = { 1.0f, 2.0f,  3.0f,  4.0f,  5.0f,  6.0f,  7.0f,  8.0f,
                           9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f };
  std::vector<float> xyz = MakeXyz(4, 4, y);
  EXPECT_FLOAT_EQ(ComputeP99Y(xyz.data(), 4, 4, 2), 13.44f);

  // Sanity: the helper itself returns the raw coarse sums.
  std::vector<float> coarse = DownsampleBoxSumY(xyz.data(), 4, 4, 2);
  ASSERT_EQ(coarse.size(), 4u);
  EXPECT_FLOAT_EQ(coarse[0], 14.0f);  // top-left
  EXPECT_FLOAT_EQ(coarse[1], 22.0f);  // top-right
  EXPECT_FLOAT_EQ(coarse[2], 46.0f);  // bottom-left
  EXPECT_FLOAT_EQ(coarse[3], 54.0f);  // bottom-right

  // T3 — all-zero input on the coarse path returns 0.0f (matches the fine-path empty case).
  std::vector<float> zeros = MakeXyz(8, 8, std::vector<float>(8 * 8, 0.0f));
  EXPECT_FLOAT_EQ(ComputeP99Y(zeros.data(), 8, 8, 8), 0.0f);

  // T4 — wc=0 guard: f=8 on a 1x1 image gives wc = hc = 0, so DownsampleBoxSumY collapses to {} and
  // ComputeP99Y falls back to the fine path (which on a single positive Y returns that value).
  std::vector<float> tiny = MakeXyz(1, 1, { 7.5f });
  EXPECT_FLOAT_EQ(ComputeP99Y(tiny.data(), 1, 1, 8), 7.5f);
  EXPECT_TRUE(DownsampleBoxSumY(tiny.data(), 1, 1, 8).empty());
}

// Mechanism-layer check on the production formula: recompute
// clamp(log2(target_linear / (p99 / snapshot_intensity)), -6, 6) independently, including the
// sRGB reverse transform, and compare. A drift in either shared sub-piece (TargetWhiteToLinear
// or the clamp bounds) shows up here rather than only as a pixel difference downstream.
TEST(EvAnchor, ComputeEvAutoIndependentFormulaCrossCheck) {
  struct Case {
    float p99;
    float snapshot_intensity;
    float target_white;
  };
  Case cases[] = {
    { 2.0e-3f, 1.0f, 135.0f },  // typical mono-path magnitudes
    { 5.0e-2f, 4.0f, 135.0f },  //
    { 1.0e-6f, 1.0f, 135.0f },  // dim enough to hit the +6 clamp
    { 1.0e3f, 1.0f, 135.0f },   // bright enough to hit the -6 clamp
    { 0.5f, 2.0f, 10.0f },      // target_white below 0.04045*255 -> linear branch of sRGB
  };
  for (const Case& c : cases) {
    float t = c.target_white / 255.0f;
    float target_linear = t <= 0.04045f ? t / 12.92f : std::pow((t + 0.055f) / 1.055f, 2.4f);
    float expected = std::clamp(std::log2f(target_linear / (c.p99 / c.snapshot_intensity)), -6.0f, 6.0f);
    EXPECT_FLOAT_EQ(ComputeEvAuto(c.p99, c.snapshot_intensity, c.target_white), expected)
        << "p99=" << c.p99 << " si=" << c.snapshot_intensity << " tw=" << c.target_white;
    // TargetWhiteToLinear is the shared sub-piece the composite path calls directly; pin it too.
    EXPECT_FLOAT_EQ(TargetWhiteToLinear(c.target_white), target_linear);
  }
}

// Both guards return a hard 0 rather than an infinity/NaN — the callers treat 0 as "no anchor
// yet" (pre-first-snapshot), so this is a contract, not just defensive coding.
TEST(EvAnchor, ComputeEvAutoGuardsNonPositiveInputs) {
  EXPECT_FLOAT_EQ(ComputeEvAuto(1.0e-3f, 0.0f, 135.0f), 0.0f);
  EXPECT_FLOAT_EQ(ComputeEvAuto(1.0e-3f, -1.0f, 135.0f), 0.0f);
  EXPECT_FLOAT_EQ(ComputeEvAuto(0.0f, 1.0f, 135.0f), 0.0f);
  EXPECT_FLOAT_EQ(ComputeEvAuto(-1.0e-3f, 1.0f, 135.0f), 0.0f);
}

// Exact small populations pin the percentile convention, independently of selection order.
TEST(EvAnchor, NthElementP99InterpolatesAndHandlesEmptyInput) {
  std::vector<float> empty;
  EXPECT_FLOAT_EQ(NthElementP99(empty), 0.0f);
  std::vector<float> one = { 7.5f };
  EXPECT_FLOAT_EQ(NthElementP99(one), 7.5f);
  std::vector<float> two = { 10.0f, 2.0f };
  EXPECT_FLOAT_EQ(NthElementP99(two), 9.92f);
  std::vector<float> four = { 22.0f, 54.0f, 14.0f, 46.0f };
  EXPECT_FLOAT_EQ(NthElementP99(four), 53.76f);

  const float infinity = std::numeric_limits<float>::infinity();
  std::vector<float> infinite_tail = { 1.0f, infinity, infinity };
  EXPECT_EQ(NthElementP99(infinite_tail), infinity);
}

// A full sort is an independent oracle for the partial selection, including ties,
// integral positions, reversed/shuffled inputs and dense upper tails.
TEST(EvAnchor, NthElementP99MatchesSortedInterpolation) {
  std::mt19937 rng(42);
  for (int n : { 2, 4, 17, 99, 100, 101, 102, 199, 200, 201, 32768 }) {
    for (bool ties : { false, true }) {
      std::vector<float> sorted;
      for (int i = 0; i < n; ++i) {
        sorted.push_back(ties ? static_cast<float>(i / 7 + 1) : static_cast<float>(i * i + 1));
      }
      const double pos = (n - 1) * 0.99;
      const auto lo = static_cast<size_t>(std::floor(pos));
      const auto hi = static_cast<size_t>(std::ceil(pos));
      const float expected = static_cast<float>((1.0 - (pos - lo)) * sorted[lo] + (pos - lo) * sorted[hi]);
      auto values = sorted;
      for (int order = 0; order < 3; ++order) {
        SCOPED_TRACE(::testing::Message() << "n=" << n << " ties=" << ties << " order=" << order);
        if (order == 1) {
          std::reverse(values.begin(), values.end());
        } else if (order == 2) {
          std::shuffle(values.begin(), values.end(), rng);
        }
        EXPECT_FLOAT_EQ(NthElementP99(values), expected);
      }
    }
  }
}

// Adding a dim bin used to move the anchor from the brightest to the second brightest
// at 100/101 bins: 1.16 -> 1, a 0.214 EV cliff. The adjacent ranks below the peak are
// closely spaced, so type-7 gives 1.0032 -> 1.0016 -> 1, about 0.0023 EV per bin.
// Exercise the scalar owner, packed fine/coarse C API, and double full-sky anchor together.
TEST(EvAnchor, SparsePopulationCrossesHundredBinsSmoothly) {
  std::vector<double> anchor(static_cast<size_t>(kAnchorWidth) * kAnchorHeight, 0.0);
  float previous = 0.0f;
  for (int n : { 99, 100, 101, 102 }) {
    SCOPED_TRACE(n);
    std::vector<float> values(n, 0.1f);
    values[0] = 1.16f;
    values[1] = 1.0f;
    values[2] = 0.9984f;
    const float expected = n <= 101 ? 1.0f + (101 - n) * 0.0016f : 0.999984f;
    const float p99 = NthElementP99(values);
    EXPECT_FLOAT_EQ(p99, expected);
    if (previous > 0.0f) {
      EXPECT_LT(std::abs(std::log2(previous / p99)), 0.003f);
    }
    previous = p99;

    // Non-positive bins do not change N. Use fresh unsorted data for each consumer.
    std::reverse(values.begin(), values.end());
    auto fine_y = values;
    fine_y.insert(fine_y.end(), { 0.0f, -4.0f, 0.0f });
    auto fine = MakeXyz(n + 3, 1, fine_y);
    EXPECT_FLOAT_EQ(ComputeP99Y(fine.data(), n + 3, 1), expected);
    for (int factor : { -1, 0, 1, 8 }) {
      EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(fine.data(), n + 3, 1, factor), expected);
    }

    // One positive fine pixel per 2x2 block: the coarse sum is the supplied value.
    const int width = 2 * (n + 1);
    std::vector<float> coarse_y(static_cast<size_t>(width) * 2, 0.0f);
    std::fill(anchor.begin(), anchor.end(), 0.0);
    for (int i = 0; i < n; ++i) {
      coarse_y[2 * i] = values[i];
      anchor[kAnchorDownsampleFactor * i] = values[i];
    }
    auto coarse = MakeXyz(width, 2, coarse_y);
    EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(coarse.data(), width, 2, 2), expected / 4.0f);
    EXPECT_FLOAT_EQ(AnchorL99Sky(anchor.data()),
                    expected / (kAnchorDownsampleFactor * kAnchorDownsampleFactor) / kAnchorPixelSolidAngle);
  }
}

TEST(EvAnchor, ComputeP99YEmptyAndNonPositiveInputsStayZero) {
  auto xyz = MakeXyz(4, 4, std::vector<float>(16, -1.0f));
  for (int factor : { 0, 1, 2, 8 }) {
    EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(xyz.data(), 4, 4, factor), 0.0f);
    EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(nullptr, 0, 0, factor), 0.0f);
  }
}

}  // namespace
}  // namespace lumice
