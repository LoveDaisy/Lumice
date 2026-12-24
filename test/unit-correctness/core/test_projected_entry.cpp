#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "core/shared/pcg_shared.h"

namespace {

// Frozen parent algorithm, including the second sum in categorical_sample.
uint32_t ParentEntry(lm_pcg::PcgStream& stream, const float* d, const float* norms, const float* areas,
                     const float* vertices, uint32_t offset, uint32_t count, float* point, float& projected,
                     float& surface) {
  float weights[64];
  const uint32_t n = count < 64u ? count : 64u;
  projected = 0.0f;
  surface = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t g = offset + i;
    const float dot = d[0] * norms[g * 3] + d[1] * norms[g * 3 + 1] + d[2] * norms[g * 3 + 2];
    weights[i] = std::fmax(-dot * areas[g], 0.0f);
    projected += weights[i];
    surface += areas[g];
  }
  const float u = lm_pcg::pcg_uniform(stream);
  float total = 0;
  for (uint32_t i = 0; i < n; ++i) {
    total += std::fmax(weights[i], 0.0f);
  }
  uint32_t selected = 0;
  if (total > 0) {
    selected = n - 1;
    float sum = 0;
    for (uint32_t i = 0; i < n; ++i) {
      sum += std::fmax(weights[i], 0.0f);
      if (sum > u * total) {
        selected = i;
        break;
      }
    }
  }
  selected += offset;
  if (count == 0) {
    point[0] = point[1] = point[2] = 0;
  } else {
    lm_pcg::sample_triangle(stream, vertices + selected * 9, point);
  }
  return selected;
}

TEST(ProjectedEntry, ParentOrderCoordinatesAndNextStream) {
  std::vector<float> normals(70 * 3), areas(70), vertices(70 * 9);
  for (uint32_t i = 0; i < 70; ++i) {
    normals[i * 3] = float(int(i % 5) - 2) * 0.25f;
    normals[i * 3 + 1] = float(int(i % 7) - 3) * 0.125f;
    normals[i * 3 + 2] = -0.5f;
    areas[i] = i % 4 == 0 ? 0.0f : float(i + 1) * 0.03125f;
    for (uint32_t k = 0; k < 9; ++k) {
      vertices[i * 9 + k] = float(i * 9 + k) * 0.0625f;
    }
  }
  const std::array<std::array<float, 3>, 4> directions{ { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 0, 0 }, { 0, 0, -1 } } };
  for (uint32_t offset : { 0u, 3u, 6u }) {
    for (uint32_t count : { 0u, 1u, 7u, 64u }) {
      for (const auto& d : directions) {
        for (uint32_t seed = 0; seed < 128; ++seed) {
          lm_pcg::PcgStream parent{ lm_pcg::pcg_seed_with_high(seed, 3u), 0xfffffff0u + seed, 17u };
          auto shared = parent;
          float pp[3], cp[3], pa, ca, ps, cs;
          const auto pi =
              ParentEntry(parent, d.data(), normals.data(), areas.data(), vertices.data(), offset, count, pp, pa, ps);
          const auto ci = lm_pcg::sample_projected_entry(shared, d.data(), normals.data(), areas.data(),
                                                         vertices.data(), offset, count, cp, ca, cs);
          EXPECT_EQ(pi, ci);
          EXPECT_EQ(0, std::memcmp(pp, cp, sizeof(pp)));
          EXPECT_EQ(0, std::memcmp(&pa, &ca, sizeof(pa)));
          EXPECT_EQ(0, std::memcmp(&ps, &cs, sizeof(ps)));
          EXPECT_EQ(parent.slot, shared.slot);
          EXPECT_EQ(shared.slot, 17u + (count ? 3u : 1u));
          EXPECT_EQ(lm_pcg::pcg_uniform(parent), lm_pcg::pcg_uniform(shared));
        }
      }
    }
  }
}

TEST(ProjectedEntry, EmptySliceDoesNotReadNeighborOrTail) {
  lm_pcg::PcgStream stream{ 123u, 456u, 0u };
  const float d[3]{ 0, 0, 1 };
  for (uint32_t offset : { 0u, 7u, 70u }) {
    float p[3]{ 1, 2, 3 }, a = 1, s = 1;
    EXPECT_EQ(offset, lm_pcg::sample_projected_entry(stream, d, nullptr, nullptr, nullptr, offset, 0u, p, a, s));
    EXPECT_EQ(a, 0);
    EXPECT_EQ(s, 0);
    for (float x : p) {
      EXPECT_EQ(x, 0);
    }
  }
  EXPECT_EQ(stream.slot, 3u);
}

TEST(ProjectedEntry, CategoricalBoundariesAndZeroBins) {
  const float weights[]{ 0, 2, 0, 2, 0 };
  EXPECT_EQ(lm_pcg::categorical_sample(weights, 5, 0), 1u);
  EXPECT_EQ(lm_pcg::categorical_sample(weights, 5, 0.5f), 3u);
  EXPECT_EQ(lm_pcg::categorical_sample(weights, 5, 1.0f), 4u);
  const float zeros[]{ 0, 0 };
  EXPECT_EQ(lm_pcg::categorical_sample(zeros, 2, 0.5f), 0u);
  EXPECT_EQ(lm_pcg::categorical_sample(nullptr, 0, 0.5f), 0u);
}

}  // namespace
