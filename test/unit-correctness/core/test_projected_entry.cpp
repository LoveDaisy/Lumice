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

#include "core/filter_spec.hpp"
#include "core/shared/sun_entry_shared.h"
#include "core/trace_ops.hpp"

namespace {

TEST(FullFaceSunEntry, UnequalAreaMeasureAndUnclampedWeight) {
  // Two admitted triangles (areas 1,2), one excluded triangle (area 1).
  const float areas[]{ 1, 2, -1 };
  const float normals[]{ 0, 0, -1, 0, 0, -1, 0, 0, 1 };
  const float vertices[]{ 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0 };
  uint32_t counts[3]{};
  const float direction[]{ 0, 0, 1 };
  for (uint32_t i = 0; i < 60000; ++i) {
    lm_pcg::PcgStream stream{ 777u, i, 4u };
    float point[3];
    auto sample = lumice::sun_entry::Sample(stream, direction, normals, areas, vertices, 0, 3, point);
    if (sample.triangle >= 2u) {
      ADD_FAILURE() << "sampled excluded triangle";
      continue;
    }
    ++counts[sample.triangle];
    EXPECT_FLOAT_EQ(sample.weight, 1.5f);
    EXPECT_EQ(stream.slot, 7u);
    EXPECT_GE(point[0], 0);
    EXPECT_GE(point[1], 0);
    EXPECT_LE(point[0] + point[1], 1.000001f);
  }
  EXPECT_NEAR(counts[0], 20000, 600);
  EXPECT_NEAR(counts[1], 40000, 600);
  EXPECT_EQ(counts[2], 0u);
}

TEST(FullFaceSunEntry, BackfacesZeroAndTinyPositiveProjection) {
  const float areas[]{ 1, -1 };
  const float normals[]{ -1, 0, 0, 1, 0, 0 };
  const float vertices[18]{};
  for (float cosine : { -1.f, 0.f, 1e-30f, 1e-12f, 1.f }) {
    const float direction[]{ cosine, 0, 1 };
    lm_pcg::PcgStream stream{ 13u, 123u, 0 };
    float point[3];
    const auto sample = lumice::sun_entry::Sample(stream, direction, normals, areas, vertices, 0, 2, point);
    EXPECT_EQ(sample.triangle, 0u);
    EXPECT_EQ(sample.weight, std::max(cosine, 0.f));
    EXPECT_EQ(stream.slot, 3u);
  }
}

TEST(FullFaceSunEntry, StockPathPreservesCoordinatesWeightsAndNextDraw) {
  const float areas[]{ 1, 2 };
  const float normals[]{ 0, 0, -1, 0, 0, -1 };
  const float vertices[]{ 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0 };
  const float direction[]{ 0, 0, 1 };
  for (uint32_t seed = 0; seed < 100; ++seed) {
    lm_pcg::PcgStream original{ seed, 999, 4 }, candidate = original;
    float a[3], b[3], projected, surface;
    const auto triangle =
        lm_pcg::sample_projected_entry(original, direction, normals, areas, vertices, 0, 2, a, projected, surface);
    const auto sample = lumice::sun_entry::Sample(candidate, direction, normals, areas, vertices, 0, 2, b);
    EXPECT_EQ(triangle, sample.triangle);
    EXPECT_EQ(sample.weight, lm_pcg::entry_weight(projected, surface));
    EXPECT_EQ(std::memcmp(a, b, sizeof(a)), 0);
    EXPECT_EQ(lm_pcg::pcg_uniform(original), lm_pcg::pcg_uniform(candidate));
  }
}

TEST(FullFaceSunEntry, LabelSupportAndLiveGeometry) {
  const auto crystal = lumice::Crystal::CreatePrism(3.f);
  lumice::AxisDistribution axis{};
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterIn;
  config.symmetry_ = lumice::FilterConfig::kSymP;
  lumice::RaypathFilterParam path{};
  path.raypath_ = { 3, 5 };
  config.param_ = lumice::SimpleFilterParam{ path };
  auto filter = lumice::FilterSpec::Create(config, crystal, axis);
  const auto support = filter->EntryFaces();
  ASSERT_TRUE(support.has_value());
  EXPECT_EQ(*support, (std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 }));
  std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
  lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
  ASSERT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
  for (const auto& tri : tris) {
    EXPECT_EQ(tri.area > 0, crystal.GetFn(tri.face_id) >= 3);
  }
  config.action_ = lumice::FilterConfig::kFilterOut;
  filter = lumice::FilterSpec::Create(config, crystal, axis);
  EXPECT_FALSE(filter->EntryFaces().has_value());
}

TEST(FullFaceSunEntry, ComplexSupportAlgebraAndWildcards) {
  const auto crystal = lumice::Crystal::CreatePrism(1.f);
  lumice::AxisDistribution axis{};
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterIn;
  config.symmetry_ = lumice::FilterConfig::kSymNone;
  lumice::RaypathFilterParam a{}, b{};
  a.raypath_ = { 3, 5 };
  b.raypath_ = { 1, 3 };
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ a } } }, { { 2, lumice::SimpleFilterParam{ b } } } };
  config.param_ = expression;
  auto filter = lumice::FilterSpec::Create(config, crystal, axis);
  ASSERT_TRUE(filter->EntryFaces().has_value());
  EXPECT_EQ(*filter->EntryFaces(), (std::vector<lumice::IdType>{ 1, 3 }));
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ a } }, { 2, lumice::SimpleFilterParam{ b } } } };
  config.param_ = expression;
  filter = lumice::FilterSpec::Create(config, crystal, axis);
  ASSERT_TRUE(filter->EntryFaces().has_value());
  EXPECT_TRUE(filter->EntryFaces()->empty());
  expression.filters_.push_back({});
  config.param_ = expression;
  filter = lumice::FilterSpec::Create(config, crystal, axis);
  EXPECT_FALSE(filter->EntryFaces().has_value());
}

}  // namespace

TEST(FullFaceSunEntry, CompactionKeepsRecorderAndHotStateTogether) {
  lumice::RayBuffer rays(3);
  rays.size_ = 3;
  for (size_t i = 0; i < 3; ++i) {
    rays[i].root_ray_idx_ = i;
    rays.RecorderClear(i);
    rays.RecorderAppend(i, static_cast<lumice::IdType>(3 + i));
    rays.SetComponent(i, uint64_t(1) << i);
  }
  rays.SwapRayWithRecorder(0, 2);
  EXPECT_EQ(rays[0].root_ray_idx_, 2u);
  EXPECT_EQ(rays.RecorderAt(0).data_[0], 5);
  EXPECT_EQ(rays.ComponentAt(0), 4u);
  EXPECT_EQ(rays[2].root_ray_idx_, 0u);
  EXPECT_EQ(rays.RecorderAt(2).data_[0], 3);
}
