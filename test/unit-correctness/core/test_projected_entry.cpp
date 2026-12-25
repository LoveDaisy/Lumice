#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "config/config_manager.hpp"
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
    auto sample = lumice::sun_entry::SampleRestricted(stream, direction, normals, areas, vertices, 0, 3, point);
    if (sample.triangle >= 2u) {
      ADD_FAILURE() << "sampled excluded triangle";
      continue;
    }
    ++counts[sample.triangle];
    EXPECT_FLOAT_EQ(sample.weight, 1.5f);
    EXPECT_EQ(stream.slot, 7u);
    lm_pcg::PcgStream point_stream{ 777u, i, 5u };
    float expected_point[3];
    lm_pcg::sample_triangle(point_stream, vertices + sample.triangle * 9, expected_point);
    EXPECT_EQ(std::memcmp(point, expected_point, sizeof(point)), 0);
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
    const auto sample = lumice::sun_entry::SampleRestricted(stream, direction, normals, areas, vertices, 0, 2, point);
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

TEST(FullFaceSunEntry, OnlyANegativeFirstAreaIsAModeTag) {
  const float areas[]{ std::numeric_limits<float>::quiet_NaN(), 1 };
  const float normals[]{ 0, 0, -1, 0, 0, -1 };
  const float vertices[18]{};
  const float direction[]{ 0, 0, 1 };
  lm_pcg::PcgStream original{ 17, 23, 0 }, candidate = original;
  float a[3], b[3], projected, surface;
  const auto triangle =
      lm_pcg::sample_projected_entry(original, direction, normals, areas, vertices, 0, 2, a, projected, surface);
  const auto sample = lumice::sun_entry::Sample(candidate, direction, normals, areas, vertices, 0, 2, b);
  EXPECT_EQ(sample.triangle, triangle);
  EXPECT_EQ(candidate.slot, original.slot);
  EXPECT_EQ(std::memcmp(a, b, sizeof(a)), 0);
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
  EXPECT_LT(tris.front().area, 0.f);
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

TEST(FullFaceSunEntry, IntegerMassFastPathAndTinyAreaRefinement) {
  const float simple[]{ 1, 2, -4 };
  const auto exact = lumice::sun_entry::Prepare(simple, 0, 3);
  EXPECT_EQ(exact.total_mass, 3u);
  const float general[]{ 1, 1.5f, -4 };
  const auto masses = lumice::sun_entry::Prepare(general, 0, 3);
  EXPECT_FALSE(masses.common_mantissa);
  EXPECT_EQ(masses.total_mass, 5u * (1u << 22u));
  // Tickets on both sides of the exact 1 : 1.5 partition, without rounding
  // a CDF boundary or exercising the random refinement on this direct path.
  auto bits = lumice::sun_entry::MakeBits(17, 23, 4);
  for (uint32_t ticket : { 0u, (1u << 23u) - 1u, 1u << 23u, 5u * (1u << 22u) - 1u }) {
    EXPECT_EQ(lumice::sun_entry::ChooseFromWord(2u * masses.total_mass + ticket, bits, general, 0, 3, masses),
              ticket < (1u << 23u) ? 0u : 1u);
  }
  const float awkward[]{ 1, std::nextafter(2.f, 0.f), -4 };
  EXPECT_GT(lumice::sun_entry::Prepare(awkward, 0, 3).total_mass, 0u);
  const float tiny[]{ 1, std::numeric_limits<float>::denorm_min(), -4 };
  EXPECT_EQ(lumice::sun_entry::Prepare(tiny, 0, 3).total_mass, 0u);
}

TEST(FullFaceSunEntry, NecessarySupportContainsEveryAcceptedShortPath) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  lumice::AxisDistribution axis{};
  for (uint8_t symmetry = 0; symmetry < 8; ++symmetry) {
    lumice::FilterConfig config{};
    config.action_ = lumice::FilterConfig::kFilterIn;
    config.symmetry_ = symmetry;
    lumice::RaypathFilterParam literal{};
    literal.raypath_ = { 3, 1, 5 };
    lumice::EntryExitFilterParam ends{};
    ends.entry_ = 1;
    ends.exit_ = 3;
    for (const auto& param : { lumice::SimpleFilterParam{ literal }, lumice::SimpleFilterParam{ ends } }) {
      config.param_ = param;
      const auto filter = lumice::FilterSpec::Create(config, crystal, axis);
      const auto support = filter->EntryFaces();
      EXPECT_TRUE(support.has_value());
      if (!support) {
        continue;
      }
      size_t accepted = 0;
      for (lumice::IdType first = 1; first <= 8; ++first) {
        for (lumice::IdType middle = 1; middle <= 8; ++middle) {
          for (lumice::IdType last = 1; last <= 8; ++last) {
            lumice::RaypathRecorder recorder;
            recorder.Clear();
            recorder << first << middle << last;
            if (filter->Check(lumice::RaySeg{}, recorder)) {
              ++accepted;
              EXPECT_TRUE(std::binary_search(support->begin(), support->end(), first)) << int(symmetry);
            }
          }
        }
      }
      EXPECT_GT(accepted, 0u) << int(symmetry);
    }
  }
}

namespace {
struct ControlledEntryWords {
  std::vector<uint32_t> words;
  size_t cursor = 0;
  uint32_t Next() {
    EXPECT_LT(cursor, words.size());
    return cursor < words.size() ? words[cursor++] : 0xffffffffu;
  }
};
}  // namespace

TEST(FullFaceSunEntry, MultiwordRefinementOnHighlyUnequalLiveGeometry) {
  const auto crystal = lumice::Crystal::CreatePrism(std::ldexp(1.f, 40));
  lumice::EntryExitFilterParam basal{}, side{};
  basal.entry_ = 1;
  side.entry_ = 3;
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ basal } } }, { { 2, lumice::SimpleFilterParam{ side } } } };
  lumice::FilterConfig config{};
  config.param_ = expression;
  const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
  std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
  lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
  ASSERT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
  std::vector<float> areas;
  for (const auto& tri : tris) {
    areas.push_back(tri.area);
  }
  const auto measure = lumice::sun_entry::Prepare(areas.data(), 0, areas.size());
  ASSERT_EQ(measure.total_mass, 0u);
  uint32_t ordinal = 0;
  for (size_t i = 0; i < tris.size(); ++i) {
    if (areas[i] <= 0) {
      continue;
    }
    const uint32_t threshold = (0u - measure.positive) % measure.positive;
    const uint32_t proposal =
        threshold + (ordinal + measure.positive - threshold % measure.positive) % measure.positive;
    // Same first categorical word, different fresh refinement words can reach
    // every admitted triangle, including basal probability below 2^-32.
    ControlledEntryWords words{ { proposal, 0, 0, 0, 0, 0, 0 } };
    EXPECT_EQ(lumice::sun_entry::ChooseFromWord(123, words, areas.data(), 0, areas.size(), measure), i);
    if (crystal.GetFn(tris[i].face_id) == 1) {
      EXPECT_LT(double(areas[i]) / measure.admitted, std::ldexp(1., -32));
      EXPECT_GE(words.cursor, 3u);
    }
    ++ordinal;
  }
  // Minimum subnormal acceptance also consumes fresh words beyond 32 bits.
  ControlledEntryWords zeros{ { 0, 0, 0, 0, 0, 0 } };
  EXPECT_TRUE(lumice::sun_entry::Accept(zeros, std::numeric_limits<float>::denorm_min(), 1));
  EXPECT_EQ(zeros.cursor, 6u);
}

TEST(FullFaceSunEntry, ExactExcludedEntryAndOneHitExitSupport) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  for (bool excluded : { false, true }) {
    lumice::EntryExitFilterParam ends{};
    lumice::FilterConfig config{};
    if (excluded) {
      ends.entry_ = 3;
      config.symmetry_ = lumice::FilterConfig::kSymP;
      config.action_ = lumice::FilterConfig::kFilterOut;
    } else {
      ends.exit_ = 5;
      ends.max_len_ = 1;
    }
    config.param_ = lumice::SimpleFilterParam{ ends };
    const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
    const auto support = filter->EntryFaces();
    if (!support) {
      ADD_FAILURE() << "decidable entry support missing";
      continue;
    }
    EXPECT_EQ(*support, excluded ? (std::vector<lumice::IdType>{ 1, 2 }) : (std::vector<lumice::IdType>{ 5 }));
    std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
    lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
    EXPECT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
    size_t accepted = 0;
    for (lumice::IdType first = 1; first <= 8; ++first) {
      for (lumice::IdType last = 0; last <= 8; ++last) {
        lumice::RaypathRecorder rec;
        rec.Clear();
        rec << first;
        if (last) {
          rec << last;
        }
        if (filter->Check(lumice::RaySeg{}, rec)) {
          ++accepted;
          EXPECT_TRUE(std::binary_search(support->begin(), support->end(), first));
        }
      }
    }
    EXPECT_GT(accepted, 0u);
  }
}

namespace {

void ExpectAcceptedEntrySupport(const lumice::FilterSpec& filter, size_t cap = lumice::kMaxHits) {
  const auto support = filter.EntryFaces();
  if (support) {
    EXPECT_TRUE(std::is_sorted(support->begin(), support->end()));
    EXPECT_EQ(std::adjacent_find(support->begin(), support->end()), support->end());
    for (auto label : *support) {
      EXPECT_GE(label, 1);
      EXPECT_LE(label, 8);
    }
  }
  const std::array<std::array<float, 3>, 4> directions{ { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
  size_t accepted = 0;
  for (const auto& direction : directions) {
    lumice::RaySeg ray{};
    std::copy(direction.begin(), direction.end(), ray.d_);
    for (lumice::IdType first = 1; first <= 8; ++first) {
      for (lumice::IdType middle = 0; middle <= 8; ++middle) {
        for (lumice::IdType last = 0; last <= 8; ++last) {
          lumice::RaypathRecorder rec;
          rec.Clear();
          rec << first;
          if (middle) {
            rec << middle;
          }
          if (last) {
            rec << last;
          }
          if (rec.size_ <= cap && filter.Check(ray, rec)) {
            ++accepted;
            if (support) {
              EXPECT_TRUE(std::binary_search(support->begin(), support->end(), first));
            }
          }
        }
      }
    }
  }
  EXPECT_GT(accepted, 0u);
}

}  // namespace

TEST(FullFaceSunEntry, CompositeExclusionEquivalentBasalFormsActivate) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  lumice::EntryExitFilterParam top{}, bottom{};
  top.entry_ = 1;
  bottom.entry_ = 2;
  lumice::ComplexFilterParam both{}, single{};
  both.filters_ = { { { 1, lumice::SimpleFilterParam{ top } } }, { { 2, lumice::SimpleFilterParam{ bottom } } } };
  single.filters_ = { { { 1, lumice::SimpleFilterParam{ top } } } };
  std::vector<std::pair<lumice::IdType, bool>> reference_signs;
  for (int form = 0; form < 3; ++form) {
    SCOPED_TRACE(form);
    lumice::FilterConfig config{};
    config.action_ = lumice::FilterConfig::kFilterOut;
    config.symmetry_ = form == 0 ? lumice::FilterConfig::kSymNone : lumice::FilterConfig::kSymB;
    if (form == 2) {
      config.param_ = lumice::SimpleFilterParam{ top };
    } else {
      config.param_ = form == 0 ? both : single;
    }
    const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
    const auto support = filter->EntryFaces();
    EXPECT_TRUE(support.has_value());
    if (support) {
      EXPECT_EQ(*support, (std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 }));
    }
    for (lumice::IdType face = 1; face <= 8; ++face) {
      lumice::RaypathRecorder rec;
      rec.Clear();
      rec << face;
      EXPECT_EQ(filter->Check(lumice::RaySeg{}, rec), face >= 3);
    }
    std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
    lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
    EXPECT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
    EXPECT_LT(tris.front().area, 0.f);
    std::vector<std::pair<lumice::IdType, bool>> signs;
    for (const auto& tri : tris) {
      EXPECT_EQ(tri.area > 0, crystal.GetFn(tri.face_id) >= 3);
      signs.emplace_back(tri.face_id, tri.area > 0);
    }
    if (form == 0) {
      reference_signs = signs;
    } else {
      EXPECT_EQ(signs, reference_signs);
    }
    ExpectAcceptedEntrySupport(*filter);
  }
}

TEST(FullFaceSunEntry, CompositeExclusionKeepsMixedClauseEntries) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  lumice::EntryExitFilterParam top{}, bottom{};
  top.entry_ = 1;
  bottom.entry_ = 2;
  lumice::DirectionFilterParam cone{ 0, 0, 10 };
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ top } }, { 2, lumice::SimpleFilterParam{ cone } } },
                          { { 3, lumice::SimpleFilterParam{ bottom } } } };
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterOut;
  config.param_ = expression;
  const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
  const auto support = filter->EntryFaces();
  EXPECT_TRUE(support.has_value());
  if (support) {
    EXPECT_EQ(*support, (std::vector<lumice::IdType>{ 1, 3, 4, 5, 6, 7, 8 }));
  }
  lumice::RaypathRecorder rec;
  rec.Clear();
  rec << 1;
  lumice::RaySeg ray{};
  ray.d_[1] = 1;
  EXPECT_TRUE(filter->Check(ray, rec));
  ray.d_[0] = 1;
  ray.d_[1] = 0;
  EXPECT_FALSE(filter->Check(ray, rec));
  ExpectAcceptedEntrySupport(*filter);
}

TEST(FullFaceSunEntry, CompositeExclusionUnknownClausesKeepLegalWitnesses) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  lumice::EntryExitFilterParam ends{}, length{}, bounded{};
  ends.entry_ = length.entry_ = bounded.entry_ = 1;
  ends.exit_ = 2;
  length.min_len_ = 2;
  bounded.max_len_ = 1;
  lumice::RaypathFilterParam path{};
  path.raypath_ = { 1, 2 };
  const std::vector<std::pair<lumice::SimpleFilterParam, std::vector<lumice::IdType>>> cases{
    { ends, { 1 } }, { length, { 1 } }, { path, { 1 } }, { bounded, { 1, 3 } }
  };
  for (const auto& [term, witness] : cases) {
    SCOPED_TRACE(term.index());
    lumice::ComplexFilterParam expression{};
    expression.filters_ = { { { 1, term } } };
    lumice::FilterConfig config{};
    config.action_ = lumice::FilterConfig::kFilterOut;
    config.param_ = expression;
    const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
    EXPECT_FALSE(filter->EntryFaces().has_value());
    lumice::RaypathRecorder rec;
    rec.Clear();
    for (auto label : witness) {
      rec << label;
    }
    EXPECT_TRUE(filter->Check(lumice::RaySeg{}, rec));
    ExpectAcceptedEntrySupport(*filter);
  }
  // Every OR clause is undecidable, including their combination.
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ ends } } },
                          { { 2, lumice::SimpleFilterParam{ length } } },
                          { { 3, lumice::SimpleFilterParam{ path } } } };
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterOut;
  config.param_ = expression;
  const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
  EXPECT_FALSE(filter->EntryFaces().has_value());
  lumice::RaypathRecorder rec;
  rec.Clear();
  rec << 1;
  EXPECT_TRUE(filter->Check(lumice::RaySeg{}, rec));
  ExpectAcceptedEntrySupport(*filter);
}

TEST(FullFaceSunEntry, CompositeExclusionContradictoryAndDropsNoFaces) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  lumice::EntryExitFilterParam top{}, bottom{};
  top.entry_ = 1;
  bottom.entry_ = 2;
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::SimpleFilterParam{ top } }, { 2, lumice::SimpleFilterParam{ bottom } } } };
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterOut;
  config.param_ = expression;
  const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
  const auto support = filter->EntryFaces();
  EXPECT_FALSE(support.has_value());
  std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
  lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
  EXPECT_FALSE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
  for (const auto& tri : tris) {
    EXPECT_GT(tri.area, 0);
  }
  ExpectAcceptedEntrySupport(*filter);
}

TEST(FullFaceSunEntry, RefinementStreamCoordinatesAndCpuReset) {
  auto a = lumice::sun_entry::MakeBits(17, 23, 4);
  auto b = lumice::sun_entry::MakeBits(17, 24, 4);
  auto c = lumice::sun_entry::MakeBits(18, 23, 4);
  auto d = lumice::sun_entry::MakeBits(17, 23, 5);
  auto replay = a;
  for (size_t i = 0; i < 20; ++i) {
    const auto word = a.Next();
    EXPECT_EQ(word, replay.Next());
    EXPECT_NE(word, b.Next());
    EXPECT_NE(word, c.Next());
    EXPECT_NE(word, d.Next());
  }
  lumice::RandomNumberGenerator rng(17);
  lumice::RandomNumberGenerator transport(17);
  for (size_t i = 0; i < 20; ++i) {
    rng.GetEntryBits();
    EXPECT_EQ(rng.GetRawBits(), transport.GetRawBits());
  }
  rng.Reset();
  const auto first = rng.GetEntryBits();
  EXPECT_NE(first, rng.GetEntryBits());
  rng.Reset();
  EXPECT_EQ(first, rng.GetEntryBits());
  rng.SetSeed(18);
  EXPECT_NE(first, rng.GetEntryBits());
}

TEST(FullFaceSunEntry, ExplicitGlobalLengthBoundEqualsOmitted) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  for (bool composite : { false, true }) {
    for (bool bounded : { false, true }) {
      lumice::EntryExitFilterParam entry{};
      entry.entry_ = 1;
      if (bounded) {
        entry.max_len_ = lumice::kMaxHits;
      }
      lumice::FilterConfig config{};
      config.action_ = lumice::FilterConfig::kFilterOut;
      config.symmetry_ = lumice::FilterConfig::kSymB;
      config.param_ = lumice::SimpleFilterParam{ entry };
      if (composite) {
        lumice::ComplexFilterParam expr{};
        expr.filters_ = { { { 1, lumice::SimpleFilterParam{ entry } } } };
        config.param_ = expr;
      }
      const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
      EXPECT_EQ(filter->EntryFaces(), (std::optional<std::vector<lumice::IdType>>{ { 3, 4, 5, 6, 7, 8 } }));
      std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
      lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
      EXPECT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
      for (const auto& tri : tris) {
        EXPECT_EQ(tri.area > 0, crystal.GetFn(tri.face_id) >= 3);
      }
      ExpectAcceptedEntrySupport(*filter);
    }
  }
}

TEST(FullFaceSunEntry, ReachableLengthDomainControlsExclusionPurity) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  for (int form : { 0, 1, 2 }) {
    for (size_t cap : { 8u, 64u }) {
      for (size_t bound : { 0u, 64u, 8u, 7u, 3u }) {
        lumice::EntryExitFilterParam top{}, bottom{};
        top.entry_ = 1;
        bottom.entry_ = 2;
        if (bound) {
          top.max_len_ = bottom.max_len_ = bound;
        }
        lumice::FilterConfig config{};
        config.action_ = lumice::FilterConfig::kFilterOut;
        config.symmetry_ = form == 2 ? lumice::FilterConfig::kSymNone : lumice::FilterConfig::kSymB;
        config.param_ = lumice::SimpleFilterParam{ top };
        if (form) {
          lumice::ComplexFilterParam expr{};
          expr.filters_ = { { { 1, lumice::SimpleFilterParam{ top } } } };
          if (form == 2) {
            expr.filters_.push_back({ { 2, lumice::SimpleFilterParam{ bottom } } });
          }
          config.param_ = expr;
        }
        const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
        const bool exact = !bound || bound >= cap;
        const auto support = filter->EntryFaces();
        EXPECT_EQ(support.has_value(), exact);
        if (support) {
          EXPECT_EQ(*support, (std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 }));
        }
        for (lumice::IdType face = 1; face <= 8; ++face) {
          lumice::RaypathRecorder rec;
          rec.Clear();
          rec << face;
          EXPECT_EQ(filter->Check(lumice::RaySeg{}, rec), face >= 3);
        }
        if (!exact) {
          lumice::RaypathRecorder rec;
          rec.Clear();
          for (size_t i = 0; i < std::min(cap, bound + 1); ++i) {
            rec << 1;
          }
          EXPECT_TRUE(filter->Check(lumice::RaySeg{}, rec));
        }
        std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
        lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
        EXPECT_EQ(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()), exact);
        for (const auto& tri : tris) {
          EXPECT_EQ(tri.area > 0, !exact || crystal.GetFn(tri.face_id) >= 3);
        }
        ExpectAcceptedEntrySupport(*filter, cap);
        if (bound == 8) {
          const auto global = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{});
          EXPECT_FALSE(global->EntryFaces().has_value());
        }
      }
    }
  }
  lumice::EntryExitFilterParam exit{};
  exit.exit_ = 1;
  for (const auto& term : {

           lumice::SimpleFilterParam{ lumice::DirectionFilterParam{ 0, 0, 10 } },
           lumice::SimpleFilterParam{ lumice::CrystalFilterParam{ 1 } } }) {
    lumice::FilterConfig config{};
    config.action_ = lumice::FilterConfig::kFilterOut;
    config.param_ = term;
    EXPECT_FALSE(lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, 1)->EntryFaces().has_value());
  }
}

TEST(FullFaceSunEntry, CompositeExclusionCombinesLengthsBeforeProjectingFaces) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  constexpr size_t kCap = 8;
  auto entry = [](size_t first, size_t last) {
    lumice::EntryExitFilterParam param{};
    param.entry_ = 1;
    param.min_len_ = first;
    param.max_len_ = last;
    return lumice::SimpleFilterParam{ param };
  };
  const auto whole = entry(1, kCap);
  const auto low = entry(1, 4);
  const auto high = entry(5, kCap);
  const lumice::SimpleFilterParam direction = lumice::DirectionFilterParam{ 0, 0, 10 };
  struct Case {
    const char* name;
    lumice::ComplexFilterParam expression;
    bool restrict;
    bool hole;
    bool mixed;
  };
  const std::vector<Case> cases{
    { "whole", { { { { 1, whole } } } }, true, false, false },
    { "adjacent", { { { { 1, low } }, { { 2, high } } } }, true, false, false },
    { "overlap", { { { { 1, entry(1, 5) } }, { { 2, entry(4, kCap) } } } }, true, false, false },
    { "hole", { { { { 1, low } }, { { 2, entry(6, kCap) } } } }, false, true, false },
    { "and narrowed then or", { { { { 1, whole }, { 2, low } }, { { 3, high } } } }, true, false, false },
    { "disjoint and", { { { { 1, low }, { 2, high } } } }, false, false, false },
    { "unknown conjunct", { { { { 1, low } }, { { 2, high }, { 3, direction } } } }, false, false, true },
    { "unknown disjunct", { { { { 1, low } }, { { 2, high } }, { { 3, direction } } } }, true, false, false },
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.name);
    lumice::FilterConfig config{};
    config.action_ = lumice::FilterConfig::kFilterOut;
    config.symmetry_ = lumice::FilterConfig::kSymB;
    config.param_ = test.expression;
    const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, kCap);
    const auto support = filter->EntryFaces();
    if (test.restrict) {
      EXPECT_EQ(support, (std::optional<std::vector<lumice::IdType>>{ { 3, 4, 5, 6, 7, 8 } }));
    }
    for (lumice::IdType face = 1; face <= 8; ++face) {
      bool accepted_length = false;
      for (size_t length = 1; length <= kCap; ++length) {
        lumice::RaypathRecorder rec;
        rec.Clear();
        rec << face;
        for (size_t hit = 1; hit < length; ++hit) {
          rec << 3;
        }
        lumice::RaySeg ray{};
        ray.d_[1] = 1;  // Outside the direction predicate, preserving its legal witnesses.
        const bool accepted = filter->Check(ray, rec);
        accepted_length |= accepted;
        if (accepted && support) {
          EXPECT_TRUE(std::binary_search(support->begin(), support->end(), face));
        }
        if (test.restrict) {
          EXPECT_EQ(accepted, face >= 3);
        } else if (test.hole) {
          EXPECT_EQ(accepted, face >= 3 || length == 5);
        } else if (test.mixed) {
          EXPECT_EQ(accepted, face >= 3 || length >= 5);
        } else {
          EXPECT_TRUE(accepted);
        }
      }
      EXPECT_EQ(accepted_length, !test.restrict || face >= 3);
    }
    std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
    lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
    EXPECT_EQ(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()), test.restrict);
    for (const auto& tri : tris) {
      EXPECT_EQ(tri.area > 0, !test.restrict || crystal.GetFn(tri.face_id) >= 3);
    }
    if (test.restrict) {
      EXPECT_LT(tris.front().area, 0.f);
    }
    // Covering [1,8] is insufficient when the reachable domain is the global cap.
    EXPECT_FALSE(lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{})->EntryFaces().has_value());
  }
}

namespace {
std::vector<lumice::IdType> AuditFaces(const lumice::FilterSpec& filter) {
  return filter.EntryFaces().value_or(std::vector<lumice::IdType>{ 1, 2, 3, 4, 5, 6, 7, 8 });
}
void RunEntryDomainAudit(bool wide) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  auto entry = [](int face, size_t first, size_t last) {
    lumice::EntryExitFilterParam p{};
    if (face)
      p.entry_ = static_cast<lumice::IdType>(face);
    p.min_len_ = first;
    p.max_len_ = last;
    return lumice::SimpleFilterParam{ p };
  };
  std::vector<lumice::SimpleFilterParam> leaves{ entry(1, 1, 3),
                                                 entry(3, 1, 3),
                                                 entry(1, 1, 1),
                                                 entry(1, 2, 3),
                                                 entry(0, 1, 2),
                                                 entry(0, 3, 3),
                                                 lumice::NoneFilterParam{},
                                                 lumice::RaypathFilterParam{ { 1 } },
                                                 lumice::RaypathFilterParam{ { 1, 2 } },
                                                 lumice::RaypathFilterParam{ { 1, 3 } },
                                                 lumice::RaypathFilterParam{ { 3, 4, 5, 6 } } };
  std::vector<std::vector<std::pair<lumice::IdType, lumice::SimpleFilterParam>>> clauses;
  for (size_t a = 0; a < leaves.size(); ++a) {
    clauses.push_back({ { 1, leaves[a] } });
    for (size_t b = 0; b < leaves.size(); ++b)
      clauses.push_back({ { 1, leaves[a] }, { 2, leaves[b] } });
  }
  size_t family = 0, records = 0, counterexamples = 0;
  for (size_t cap : { 1u, 2u, 3u })
    for (uint8_t symmetry : { uint8_t(0), uint8_t(lumice::FilterConfig::kSymP), uint8_t(lumice::FilterConfig::kSymB),
                              uint8_t(lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB) }) {
      std::vector<lumice::RaypathRecorder> paths;
      for (size_t n = 1; n <= cap; ++n) {
        size_t count = 1;
        for (size_t i = 0; i < n; ++i)
          count *= 8;
        for (size_t code = 0; code < count; ++code) {
          auto value = code;
          lumice::RaypathRecorder rec;
          rec.Clear();
          for (size_t i = 0; i < n; ++i) {
            rec << static_cast<lumice::IdType>(1 + value % 8);
            value /= 8;
          }
          paths.push_back(rec);
        }
      }
      std::map<std::vector<bool>, std::vector<lumice::IdType>> equivalent;
      for (size_t a = 0; a < clauses.size(); ++a)
        for (size_t b = 0; b < (wide ? clauses.size() + 1 : 2); ++b) {
          lumice::ComplexFilterParam expression{};
          expression.filters_.push_back(clauses[a]);
          if (b)
            expression.filters_.push_back(clauses[wide ? b - 1 : (a * 37 + 19) % clauses.size()]);
          for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
            lumice::FilterConfig config{};
            config.symmetry_ = symmetry;
            config.action_ = action;
            config.param_ = expression;
            const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
            const auto support = AuditFaces(*filter);
            std::vector<bool> signature;
            std::vector<lumice::IdType> oracle;
            for (const auto& rec : paths) {
              bool pass = filter->Check(lumice::RaySeg{}, rec);
              signature.push_back(pass);
              ++records;
              if (pass)
                oracle.push_back(rec[0]);
            }
            std::sort(oracle.begin(), oracle.end());
            oracle.erase(std::unique(oracle.begin(), oracle.end()), oracle.end());
            bool sound = std::includes(support.begin(), support.end(), oracle.begin(), oracle.end());
            bool exact = support == oracle;
            auto previous = equivalent.emplace(signature, support);
            bool invariant = previous.second || previous.first->second == support;
            if (!sound || !exact || !invariant)
              ++counterexamples;
            EXPECT_TRUE(sound && exact && invariant)
                << "cap=" << cap << " sym=" << int(symmetry) << " a=" << a << " b=" << b << " action=" << int(action);
            std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
            lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
            const bool active = lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size());
            EXPECT_EQ(active, !oracle.empty() && oracle.size() < 8);
            for (const auto& tri : tris)
              EXPECT_EQ(tri.area > 0,
                        !active || std::binary_search(oracle.begin(), oracle.end(), crystal.GetFn(tri.face_id)));
            ++family;
          }
        }
    }
  std::cout << "ENTRY_AUDIT family=" << family << " records=" << records << " counterexamples=" << counterexamples
            << "\n";
}
}  // namespace
TEST(FullFaceSunEntry, GeneratedEntryDomainAudit) {
  RunEntryDomainAudit(false);
}
TEST(FullFaceSunEntry, DISABLED_WideEntryDomainAudit) {
  RunEntryDomainAudit(true);
}

TEST(FullFaceSunEntry, LengthDomainExamplesAndSimpleComplexAgreement) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  auto entry = [](int face, size_t low, size_t high) {
    lumice::EntryExitFilterParam p{};
    if (face)
      p.entry_ = face;
    p.min_len_ = low;
    p.max_len_ = high;
    return lumice::SimpleFilterParam{ p };
  };
  for (size_t cap : { 8u, 9u })
    for (int form : { 0, 1, 2, 3, 4 })
      for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
        lumice::ComplexFilterParam expression{};
        if (form == 0)
          expression.filters_ = { { { 1, entry(3, 1, 9) } }, { { 2, entry(1, 9, 9) } } };
        if (form == 1 || form == 2)
          expression.filters_ = { { { 1, entry(3, 1, 9) } },
                                  { { 2, entry(1, 1, form == 1 ? 4 : 5) }, { 3, entry(1, 5, 8) } } };
        if (form == 3)
          expression.filters_ = { { { 1, entry(1, 1, 9) }, { 2, entry(0, 1, 4) } } };
        if (form == 4)
          expression.filters_ = { { { 1, entry(1, 1, 4) } } };
        lumice::FilterConfig config{};
        config.action_ = action;
        config.symmetry_ = lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB;
        config.param_ = expression;
        const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
        std::vector<lumice::IdType> oracle;
        for (lumice::IdType face = 1; face <= 8; ++face)
          for (size_t n = 1; n <= cap; ++n) {
            lumice::RaypathRecorder rec;
            rec.Clear();
            rec << face;
            for (size_t i = 1; i < n; ++i)
              rec << 3;
            if (filter->Check(lumice::RaySeg{}, rec))
              oracle.push_back(face);
          }
        std::sort(oracle.begin(), oracle.end());
        oracle.erase(std::unique(oracle.begin(), oracle.end()), oracle.end());
        EXPECT_EQ(AuditFaces(*filter), oracle) << form << " cap=" << cap;
        std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
        lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
        bool active = lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size());
        EXPECT_EQ(active, !oracle.empty() && oracle.size() < 8);
        for (const auto& tri : tris)
          EXPECT_EQ(tri.area > 0,
                    !active || std::binary_search(oracle.begin(), oracle.end(), crystal.GetFn(tri.face_id)));
        if (form >= 3) {
          config.param_ = entry(1, 1, 4);
          const auto simple = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
          EXPECT_EQ(AuditFaces(*simple), oracle);
        }
      }
  for (const auto& term : std::vector<lumice::SimpleFilterParam>{
           entry(1, 1, 2), entry(0, 2, 3), lumice::NoneFilterParam{}, lumice::RaypathFilterParam{ { 3, 5 } },
           lumice::RaypathFilterParam{ { 1, 2, 3, 4 } } })
    for (size_t cap : { 1u, 2u, 3u })
      for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
        lumice::FilterConfig config{};
        config.action_ = action;
        config.symmetry_ = lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB;
        config.param_ = term;
        const auto simple = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
        lumice::ComplexFilterParam wrapped{};
        wrapped.filters_ = { { { 1, term } } };
        config.param_ = wrapped;
        const auto complex = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
        EXPECT_EQ(AuditFaces(*simple), AuditFaces(*complex));
      }
}

TEST(FullFaceSunEntry, QualityFixtureDecisionIdentity) {
  const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
  for (const auto* name : { "literal", "side", "basal", "multi" }) {
    std::ifstream input(root / "test/fixtures/full-face-sun-entry" / (std::string(name) + ".json"));
    nlohmann::json json;
    input >> json;
    const auto config = json.get<lumice::ConfigManager>();
    lumice::RandomNumberGenerator rng(17);
    size_t layer_index = 0;
    for (const auto& layer : config.scene_.ms_) {
      for (const auto& setting : layer.setting_) {
        const auto crystal = lumice::MakeCrystal(rng, setting.crystal_.param_);
        const auto filter =
            lumice::FilterSpec::Create(setting.filter_, crystal, setting.crystal_.axis_, config.scene_.max_hits_);
        const std::vector<lumice::IdType> expected =
            std::string(name) == "literal" ?
                std::vector<lumice::IdType>{ 3 } :
                (std::string(name) == "basal" || layer_index == 1 ? std::vector<lumice::IdType>{ 1, 2 } :
                                                                    std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 });
        EXPECT_EQ(filter->EntryFaces(), std::optional<std::vector<lumice::IdType>>{ expected });
        std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
        lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
        EXPECT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
        for (const auto& tri : tris)
          EXPECT_EQ(tri.area > 0, std::binary_search(expected.begin(), expected.end(), crystal.GetFn(tri.face_id)));
      }
      ++layer_index;
    }
  }
}

TEST(FullFaceSunEntry, OneHitExitAndEmptyAllowedEntrySet) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
    lumice::EntryExitFilterParam exit{};
    exit.exit_ = 1;
    lumice::FilterConfig config{};
    config.action_ = action;
    config.param_ = lumice::SimpleFilterParam{ exit };
    auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, 1);
    std::vector<lumice::IdType> oracle;
    for (lumice::IdType face = 1; face <= 8; ++face) {
      lumice::RaypathRecorder rec;
      rec.Clear();
      rec << face;
      if (filter->Check(lumice::RaySeg{}, rec))
        oracle.push_back(face);
    }
    EXPECT_EQ(AuditFaces(*filter), oracle);
    std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
    lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
    EXPECT_TRUE(lumice::detail::RestrictEntryAreas(crystal, filter.get(), tris.data(), tris.size()));
    for (const auto& tri : tris)
      EXPECT_EQ(tri.area > 0, std::binary_search(oracle.begin(), oracle.end(), crystal.GetFn(tri.face_id)));
  }
  lumice::ComplexFilterParam expr{};
  for (lumice::IdType face = 1; face <= 8; ++face) {
    lumice::EntryExitFilterParam exit{};
    exit.exit_ = face;
    expr.filters_.push_back({ { face, exit } });
  }
  lumice::FilterConfig config{};
  config.action_ = lumice::FilterConfig::kFilterOut;
  config.param_ = expr;
  const auto excluded = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, 2);
  EXPECT_EQ(excluded->EntryFaces(), (std::optional<std::vector<lumice::IdType>>{ std::vector<lumice::IdType>{} }));
}

namespace {
std::vector<lumice::IdType> PhysicalEntryOracle(const lumice::FilterSpec& filter, const lumice::Crystal& crystal,
                                                size_t cap) {
  std::vector<lumice::IdType> physical, admitted;
  for (size_t i = 0; i < crystal.PolygonFaceCount(); ++i)
    physical.push_back(crystal.GetFn(static_cast<lumice::IdType>(i)));
  for (size_t length = 1; length <= cap; ++length) {
    size_t count = 1;
    for (size_t i = 0; i < length; ++i)
      count *= physical.size();
    for (size_t code = 0; code < count; ++code) {
      auto value = code;
      lumice::RaypathRecorder rec;
      rec.Clear();
      for (size_t i = 0; i < length; ++i) {
        rec << physical[value % physical.size()];
        value /= physical.size();
      }
      if (filter.Check(lumice::RaySeg{}, rec))
        admitted.push_back(rec[0]);
    }
  }
  std::sort(admitted.begin(), admitted.end());
  admitted.erase(std::unique(admitted.begin(), admitted.end()), admitted.end());
  return admitted;
}

void ExpectPhysicalEntryDomain(const lumice::FilterSpec& filter, const lumice::Crystal& crystal, size_t cap,
                               const std::vector<lumice::IdType>& expected) {
  EXPECT_EQ(PhysicalEntryOracle(filter, crystal, cap), expected);
  const auto support = filter.EntryFaces();
  EXPECT_EQ(support.has_value(), expected.size() < crystal.PolygonFaceCount());
  if (support)
    EXPECT_EQ(*support, expected);
  std::vector<lumice::detail::EntrySubTri> tris(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
  lumice::detail::BuildEntrySubTris(crystal.CfGeom(), tris.data());
  const bool active = !expected.empty() && expected.size() < crystal.PolygonFaceCount();
  EXPECT_EQ(lumice::detail::RestrictEntryAreas(crystal, &filter, tris.data(), tris.size()), active);
  for (const auto& tri : tris)
    EXPECT_EQ(tri.area > 0,
              !active || std::binary_search(expected.begin(), expected.end(), crystal.GetFn(tri.face_id)));
}
}  // namespace

TEST(FullFaceSunEntry, MissingLaterFacesArePrunedBeforeEntryProjection) {
  const float distances[]{ 2, 1, 2, 1, 2, 1 };
  const auto crystal = lumice::Crystal::CreatePrism(1, distances);
  for (uint8_t symmetry : { uint8_t(0), uint8_t(lumice::FilterConfig::kSymP),
                            uint8_t(lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB) }) {
    SCOPED_TRACE(int(symmetry));
    for (int form : { 0, 1, 2 }) {
      SCOPED_TRACE(form);
      lumice::ComplexFilterParam expression{};
      expression.filters_.push_back({ { 1, lumice::RaypathFilterParam{ { 1, 2 } } } });
      if (form == 1) {
        lumice::EntryExitFilterParam exit{};
        exit.exit_ = 3;
        expression.filters_.push_back({ { 2, exit } });
      } else {
        expression.filters_.push_back(
            { { 2, lumice::RaypathFilterParam{ { 3, static_cast<lumice::IdType>(form == 0 ? 4 : 5) } } } });
      }
      lumice::FilterConfig config{};
      config.symmetry_ = symmetry;
      config.param_ = expression;
      const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, 2);
      const std::vector<lumice::IdType> expected =
          form == 0 || symmetry == 0 ? (symmetry & lumice::FilterConfig::kSymB ? std::vector<lumice::IdType>{ 1, 2 } :
                                                                                 std::vector<lumice::IdType>{ 1 }) :
                                       std::vector<lumice::IdType>{ 1, 2, 4, 6, 8 };
      // Under P alone only the first basal entry is admitted by [1,2].
      auto admitted = expected;
      if (form == 2 && symmetry == lumice::FilterConfig::kSymP)
        admitted = { 1, 4, 6, 8 };
      ExpectPhysicalEntryDomain(*filter, crystal, 2, admitted);
    }
  }
  lumice::FilterConfig config{};
  config.symmetry_ = lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB;
  lumice::ComplexFilterParam expression{};
  expression.filters_ = { { { 1, lumice::RaypathFilterParam{ { 1, 2 } } } },
                          { { 2, lumice::RaypathFilterParam{ { 4, 3, 6 } } } } };
  config.param_ = expression;
  const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, 3);
  ExpectPhysicalEntryDomain(*filter, crystal, 3, { 1, 2 });
}

TEST(FullFaceSunEntry, PhysicalEndpointDomainGeneratedAudit) {
  auto ends = [](int entry, int exit, size_t low = 1, size_t high = 3) {
    lumice::EntryExitFilterParam p{};
    if (entry)
      p.entry_ = static_cast<lumice::IdType>(entry);
    if (exit)
      p.exit_ = static_cast<lumice::IdType>(exit);
    p.min_len_ = low;
    p.max_len_ = high;
    return lumice::SimpleFilterParam{ p };
  };
  const std::vector<lumice::SimpleFilterParam> leaves{ ends(1, 0),
                                                       ends(3, 0),
                                                       ends(0, 1),
                                                       ends(0, 3),
                                                       ends(1, 1),
                                                       ends(1, 2),
                                                       ends(1, 3),
                                                       ends(3, 4),
                                                       ends(3, 5),
                                                       ends(1, 0, 1, 1),
                                                       ends(0, 3, 2, 3),
                                                       ends(0, 0, 1, 2),
                                                       lumice::NoneFilterParam{},
                                                       lumice::RaypathFilterParam{ { 1, 2 } },
                                                       lumice::RaypathFilterParam{ { 3, 4 } },
                                                       lumice::RaypathFilterParam{ { 3, 5 } } };
  const float distances[]{ 2, 1, 2, 1, 2, 1 };
  size_t configurations = 0;
  for (const auto& crystal : { lumice::Crystal::CreatePrism(1), lumice::Crystal::CreatePrism(1, distances) })
    for (size_t cap : { 1u, 2u, 3u })
      for (uint8_t symmetry : { uint8_t(0), uint8_t(lumice::FilterConfig::kSymP), uint8_t(lumice::FilterConfig::kSymB),
                                uint8_t(lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB) })
        for (size_t a = 0; a < leaves.size(); ++a)
          for (size_t b = 0; b < leaves.size(); ++b)
            for (bool conjunction : { false, true })
              for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
                SCOPED_TRACE(::testing::Message()
                             << "faces=" << crystal.PolygonFaceCount() << " K=" << cap << " symmetry=" << int(symmetry)
                             << " a=" << a << " b=" << b << " AND=" << conjunction << " action=" << int(action));
                lumice::ComplexFilterParam expression{};
                expression.filters_ = conjunction ?
                                          decltype(expression.filters_){ { { 1, leaves[a] }, { 2, leaves[b] } } } :
                                          decltype(expression.filters_){ { { 1, leaves[a] } }, { { 2, leaves[b] } } };
                lumice::FilterConfig config{};
                config.action_ = action;
                config.symmetry_ = symmetry;
                config.param_ = expression;
                const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
                const auto oracle = PhysicalEntryOracle(*filter, crystal, cap);
                ExpectPhysicalEntryDomain(*filter, crystal, cap, oracle);
                ++configurations;
              }
  std::cout << "PHYSICAL_ENDPOINT_AUDIT configurations=" << configurations << "\n";
}

TEST(FullFaceSunEntry, ExitUnionCoverageMatchesDirectNonemptyBasalExclusion) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  for (size_t cap : { 1u, 2u, 3u })
    for (int form : { 0, 1, 2, 3, 4 }) {
      SCOPED_TRACE(cap);
      SCOPED_TRACE(form);
      lumice::ComplexFilterParam expression{};
      for (lumice::IdType face = 1; face <= (form == 1 ? 2 : 3); ++face) {
        lumice::EntryExitFilterParam ends{};
        ends.entry_ = 1;
        ends.exit_ = face;
        if (form == 2) {
          ends.min_len_ = 2;
          ends.max_len_ = cap;
          expression.filters_.push_back({ { face, ends } });
          ends.min_len_ = 1;
          ends.max_len_ = 1;
        }
        if (form == 3 || form == 4) {
          lumice::EntryExitFilterParam entry = ends;
          entry.exit_.reset();
          ends.entry_.reset();
          if (form == 4 && face == 3) {
            ends.max_len_ = 1;
          }
          expression.filters_.push_back({ { face, entry }, { face + 10, ends } });
        } else {
          expression.filters_.push_back({ { face, ends } });
        }
      }
      lumice::FilterConfig config{};
      config.action_ = lumice::FilterConfig::kFilterOut;
      config.symmetry_ = lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB;
      config.param_ = expression;
      const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
      const bool incomplete = cap > 1 && (form == 1 || form == 4);
      const std::vector<lumice::IdType> expected = incomplete ? std::vector<lumice::IdType>{ 1, 2, 3, 4, 5, 6, 7, 8 } :
                                                                std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 };
      ExpectPhysicalEntryDomain(*filter, crystal, cap, expected);
      lumice::EntryExitFilterParam entry{};
      entry.entry_ = 1;
      config.param_ = lumice::SimpleFilterParam{ entry };
      const auto direct = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, cap);
      if (!incomplete)
        EXPECT_EQ(filter->EntryFaces(), direct->EntryFaces());
    }
}


#include "core/random.hpp"
#include "support/sun_entry_capacity.hpp"

TEST(FullFaceSunEntry, LiteralCapacityBoundaryAndStockCpuIdentity) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  size_t configurations = 0;
  for (size_t length : { 15u, 16u, 17u, 64u })
    for (uint8_t symmetry : { uint8_t(0), uint8_t(lumice::FilterConfig::kSymP), uint8_t(lumice::FilterConfig::kSymB) })
      for (int form : { 0, 1, 2, 3 })
        for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
          SCOPED_TRACE(::testing::Message() << length << "/" << int(symmetry) << "/" << form << "/" << int(action));
          const auto config = lumice::test::CapacityEntryFilter(length, symmetry, action, form);
          const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, length);
          const auto support = filter->EntryFaces();
          std::vector<lumice::detail::EntrySubTri> triangles(lumice::detail::CountEntrySubTris(crystal.CfGeom()));
          lumice::detail::BuildEntrySubTris(crystal.CfGeom(), triangles.data());
          const bool active =
              lumice::detail::RestrictEntryAreas(crystal, filter.get(), triangles.data(), triangles.size());
          if (length > lumice::RaypathRecorder::kInlineCap) {
            EXPECT_FALSE(support.has_value());
            EXPECT_FALSE(active);
            for (const auto& triangle : triangles)
              EXPECT_GE(triangle.area, 0);
            // Exercise the actual CPU entry path against its null-filter stock proposal.
            lumice::RayBuffer stock, candidate;
            stock.Reset(256);
            candidate.Reset(256);
            for (size_t i = 0; i < 256; ++i) {
              lumice::RaySeg ray{};
              ray.d_[0] = std::sin(float(i));
              ray.d_[1] = std::cos(float(i));
              ray.d_[2] = .25f;
              ray.w_ = 1;
              stock.EmplaceBack(ray, lumice::RaypathRecorder{});
              candidate.EmplaceBack(ray, lumice::RaypathRecorder{});
            }
            auto& rng = lumice::RandomNumberGenerator::GetInstance();
            rng.SetSeed(91827);
            EXPECT_FALSE(lumice::InitRay_p_fid(crystal, &stock));
            const auto next = rng.GetRawBits();
            rng.Reset();
            EXPECT_FALSE(lumice::InitRay_p_fid(crystal, &candidate, filter.get()));
            EXPECT_EQ(next, rng.GetRawBits());
            EXPECT_EQ(stock.size_, candidate.size_);
            for (size_t i = 0; i < stock.size_; ++i) {
              EXPECT_EQ(0, std::memcmp(stock[i].p_, candidate[i].p_, sizeof(stock[i].p_)));
              EXPECT_EQ(stock[i].to_face_, candidate[i].to_face_);
              EXPECT_EQ(stock[i].from_face_, candidate[i].from_face_);
              EXPECT_EQ(0, std::memcmp(&stock[i].w_, &candidate[i].w_, sizeof(float)));
            }
          } else {
            // Frozen decisions at the inline boundary, before the conservative fallback.
            const bool inclusion = action == lumice::FilterConfig::kFilterIn;
            EXPECT_EQ(active, inclusion);
            if (inclusion) {
              std::vector<lumice::IdType> expected = symmetry == lumice::FilterConfig::kSymP ?
                                                         std::vector<lumice::IdType>{ 3, 4, 5, 6, 7, 8 } :
                                                         std::vector<lumice::IdType>{ 3 };
              if (form >= 2) {
                expected.insert(expected.begin(), 1);
                if (symmetry == lumice::FilterConfig::kSymB)
                  expected.insert(expected.begin() + 1, 2);
              }
              EXPECT_EQ(support, std::optional<std::vector<lumice::IdType>>{ expected });
            } else {
              EXPECT_FALSE(support.has_value());
            }
          }
          ++configurations;
        }
  std::cout << "CAPACITY_MATRIX configurations=" << configurations << "\n";
}

TEST(FullFaceSunEntry, GeneratedCapacitySoundnessAudit) {
  const auto crystal = lumice::Crystal::CreatePrism(2.f);
  size_t configurations = 0, records = 0, cpu_accepted = 0, device_accepted = 0;
  for (size_t length : { 14u, 15u, 16u, 17u, 64u })
    for (uint8_t symmetry : { uint8_t(0), uint8_t(lumice::FilterConfig::kSymP), uint8_t(lumice::FilterConfig::kSymB),
                              uint8_t(lumice::FilterConfig::kSymP | lumice::FilterConfig::kSymB) })
      for (int form : { 0, 1, 2, 3 })
        for (auto action : { lumice::FilterConfig::kFilterIn, lumice::FilterConfig::kFilterOut }) {
          const auto config = lumice::test::CapacityEntryFilter(length, symmetry, action, form);
          const auto filter = lumice::FilterSpec::Create(config, crystal, lumice::AxisDistribution{}, length);
          const auto support = AuditFaces(*filter);
          // Independent prism label action: P rotates the six side labels; B swaps only 1/2.
          // Full vectors and direct equality implement the device oracle, never RaypathOrbit.
          std::vector<std::vector<lumice::IdType>> literals;
          for (int shift = 0; shift < (symmetry & lumice::FilterConfig::kSymP ? 6 : 1); ++shift) {
            std::vector<lumice::IdType> literal;
            for (size_t i = 0; i < length; ++i)
              literal.push_back(3 + ((i % 2 ? 3 : 0) + shift) % 6);
            literals.push_back(literal);
          }
          std::vector<std::vector<lumice::IdType>> candidates = literals;
          candidates.push_back({ 1, 1 });
          candidates.push_back({ 2, 2 });
          // Enumerate every physical entry/exit pair and interior position mutation,
          // as well as the CPU's truncated matching lengths and the device's full lengths.
          for (size_t n : { size_t(1), size_t(2), size_t(14), size_t(15), length }) {
            for (lumice::IdType first = 1; first <= 8; ++first)
              for (lumice::IdType last = 1; last <= 8; ++last) {
                std::vector<lumice::IdType> path(n, 3);
                for (size_t i = 0; i < n; ++i)
                  path[i] = i % 2 ? 6 : 3;
                path.front() = first;
                path.back() = last;
                candidates.push_back(path);
              }
          }
          for (const auto& literal : literals)
            for (size_t pos = 1; pos + 1 < length; ++pos)
              for (lumice::IdType label = 1; label <= 8; ++label) {
                auto path = literal;
                path[pos] = label;
                candidates.push_back(std::move(path));
              }
          for (const auto& path : candidates) {
            if (path.size() > length)
              continue;
            lumice::RaypathRecorder rec;
            rec.Clear();
            uint8_t arena[lumice::kMaxHits]{};
            if (path.size() <= lumice::RaypathRecorder::kInlineCap) {
              for (auto label : path)
                rec << label;
            } else {
              rec.size_ = static_cast<uint8_t>(path.size());
              rec.overflow_idx_ = 0;
              std::copy(path.begin(), path.end(), arena);
            }
            bool device = std::find(literals.begin(), literals.end(), path) != literals.end();
            if (form == 1 || form == 2)
              device &= path.size() >= length;
            if (form >= 2)
              device |= path == std::vector<lumice::IdType>{ 1, 1 } ||
                        ((symmetry & lumice::FilterConfig::kSymB) && path == std::vector<lumice::IdType>{ 2, 2 });
            if (action == lumice::FilterConfig::kFilterOut)
              device = !device;
            const bool cpu = filter->Check(lumice::RaySeg{}, rec, arena);
            cpu_accepted += cpu;
            device_accepted += device;
            ++records;
            if (cpu || device)
              EXPECT_TRUE(std::binary_search(support.begin(), support.end(), path.front()))
                  << "length=" << length << " record=" << path.size() << " symmetry=" << int(symmetry)
                  << " form=" << form << " action=" << int(action) << " entry=" << path.front();
          }
          ++configurations;
        }
  std::cout << "CAPACITY_AUDIT configurations=" << configurations << " records=" << records
            << " cpu_accepted=" << cpu_accepted << " device_accepted=" << device_accepted << "\n";
}
