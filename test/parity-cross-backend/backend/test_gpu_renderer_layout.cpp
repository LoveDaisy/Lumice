#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <tuple>
#include <vector>

#include "config/raypath_color_config.hpp"
#include "core/anchor_buffer.hpp"
#include "core/backend/trace_backend.hpp"
#if defined(__APPLE__)
#include "core/backend/metal_trace_backend.hpp"
#include "metal_test_helpers.hpp"
#elif defined(LUMICE_CUDA_ENABLED)
#include "core/backend/cuda_trace_backend.hpp"
#include "cuda_test_helpers.hpp"
#endif

namespace lumice {
namespace {
#if defined(__APPLE__) || defined(LUMICE_CUDA_ENABLED)
TEST(GpuRendererLayoutNative, ConsecutiveSessionsShapeChangesAndRepeatedDrains) {
#if defined(__APPLE__)
  if (metal_test::ShouldSkipMetalTests()) {
    GTEST_SKIP();
  }
  using Backend = MetalTraceBackend;
  Backend backend;
  auto scene = metal_test::MakeMetalScene(8, 1);
#elif defined(LUMICE_CUDA_ENABLED)
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP();
  }
  using Backend = CudaTraceBackend;
  Backend backend;
  auto scene = cuda_test::MakePrismScene(8);
#endif
  std::array<RenderConfig, 4> renders;
  for (size_t i = 0; i < renders.size(); ++i) {
    auto& r = renders[i];
    r.lens_.type_ = LensParam::kGlobe;
    r.lens_.fov_ = 30.f;
    r.resolution_[0] = 32 + static_cast<int>(i) * 8;
    r.resolution_[1] = 24;
    r.view_.az_ = 23;
    r.view_.el_ = 37;
    r.view_.ro_ = 19;
    r.visible_ = RenderConfig::kUpper;
    r.globe_back_fade_ = (i % 2 == 0) ? .8f : 0.f;
  }
  renders[1].resolution_[0] = 24;
  renders[1].resolution_[1] = 32;
  auto colors = std::make_shared<RaypathColorConfig>();
  ColorClassConfig cls;
  RaypathColorRef ref;
  ref.crystal_ = scene.ms_[0].setting_[0].crystal_.id_;
  cls.match_.push_back(ref);
  colors->classes_.push_back(cls);
  SessionSpec spec{};
  spec.raypath_color = colors;
  spec.scene = &scene;
  spec.seed = 7123;
  spec.wl = { 550.f, 1.f };
  for (auto& r : renders) {
    spec.renders.push_back(&r);
  }
  HostRayBatch roots{};
  roots.count = 32768;
  auto drain = [&](Backend& device, bool expect_energy) {
    std::vector<std::vector<float>> storage;
    std::vector<XyzImageData> planes;
    for (const auto* r : spec.renders) {
      storage.emplace_back(static_cast<size_t>(r->resolution_[0]) * r->resolution_[1] * 3);
      planes.push_back({ storage.back().data(), r->resolution_[0], r->resolution_[1] });
    }
    std::vector<float> landed;
    auto invalid = planes;
    invalid[0].width += 1;
    EXPECT_THROW(device.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    invalid = planes;
    invalid[0].data = nullptr;
    EXPECT_THROW(device.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    invalid.pop_back();
    EXPECT_THROW(device.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    device.ReadbackXyzAccum(planes, landed);
    EXPECT_EQ(landed.size(), spec.renders.size());
    for (float weight : landed) {
      if (expect_energy) {
        EXPECT_GT(weight, 0);
      } else {
        EXPECT_EQ(weight, 0);
      }
    }
    for (const auto& image : storage) {
      const double energy = std::accumulate(image.begin(), image.end(), 0.0);
      if (expect_energy) {
        EXPECT_GT(energy, 0);
      } else {
        EXPECT_EQ(energy, 0);
      }
    }
    std::vector<std::vector<float>> far_planes;
    device.ReadbackFarXyzAccum(far_planes);
    {
      const bool has_far =
          std::any_of(spec.renders.begin(), spec.renders.end(), [](const auto* r) { return r->globe_back_fade_ > 0; });
      EXPECT_EQ(far_planes.size(), has_far ? spec.renders.size() : 0u);
      for (size_t i = 0; i < far_planes.size(); ++i) {
        if (spec.renders[i]->globe_back_fade_ > 0) {
          EXPECT_EQ(far_planes[i].size(), storage[i].size());
        } else {
          EXPECT_TRUE(far_planes[i].empty());
        }
        if (!expect_energy) {
          EXPECT_EQ(std::accumulate(far_planes[i].begin(), far_planes[i].end(), 0.0), 0);
        }
      }
    }
    std::vector<std::vector<float>> lanes;
    size_t count = 0;
    device.ReadbackClassLanes(lanes, count);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(lanes.size(), storage.size());
    for (size_t i = 0; i < lanes.size(); ++i) {
      const size_t pixels = storage[i].size() / 3;
      EXPECT_EQ(lanes[i].size(), pixels);
      if (lanes[i].size() != pixels) {
        continue;
      }
      const float peak = *std::max_element(storage[i].begin(), storage[i].end());
      for (size_t j = 0; j < pixels; ++j) {
        EXPECT_NEAR(lanes[i][j], storage[i][3 * j + 1], 1e-4f * peak);
      }
    }
    return std::make_tuple(storage, far_planes, landed, lanes);
  };
  // Independent one-batch drain versus a retained batch followed by an empty session.
  Backend oracle;
  for (Backend* device : { &oracle, &backend }) {
    device->BeginSession(spec);
    auto layer = device->TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    device->EndSession();
  }
  const auto expected = drain(oracle, true);
  backend.BeginSession(spec);
  backend.EndSession();
#if defined(__APPLE__)
  auto invalid_colors = std::make_shared<RaypathColorConfig>(*colors);
  invalid_colors->classes_[0].match_[0].layer_ = static_cast<IdType>(scene.ms_.size());
  spec.raypath_color = invalid_colors;
  // A failed same-shape preparation must retain the previous window's lane
  // metadata as well as its native buffer, without requiring a successful reopen.
  EXPECT_THROW(backend.BeginSession(spec), std::invalid_argument);
  spec.raypath_color = colors;
#endif
  const auto retained = drain(backend, true);
  auto compare = [](const auto& left, const auto& right) {
    EXPECT_EQ(left.size(), right.size());
    for (size_t i = 0; i < std::min(left.size(), right.size()); ++i) {
      EXPECT_EQ(left[i].size(), right[i].size());
      const float peak = left[i].empty() ? 0.f : *std::max_element(left[i].begin(), left[i].end());
      for (size_t j = 0; j < std::min(left[i].size(), right[i].size()); ++j) {
        EXPECT_NEAR(left[i][j], right[i][j], 1e-4f * peak);
      }
    }
  };
  compare(std::get<0>(expected), std::get<0>(retained));
  compare(std::get<1>(expected), std::get<1>(retained));
  compare(std::get<3>(expected), std::get<3>(retained));
  for (size_t i = 0; i < std::get<2>(expected).size(); ++i) {
    EXPECT_NEAR(std::get<2>(expected)[i], std::get<2>(retained)[i], 1e-4f * std::get<2>(expected)[i]);
  }
  drain(backend, false);
  backend.BeginSession(spec);
  backend.EndSession();
  // A successful empty reopen must not reveal stale lanes missed by that drain.
  drain(backend, false);
  auto lamp_scene = scene;
  lamp_scene.light_source_.spectrum_ = IlluminantType::kD65;
  auto& axis = lamp_scene.ms_[0].setting_[0].crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  // Sun and Lamp share the layout while retaining independent native transport.
  for (bool lamp : { false, true }) {
    SCOPED_TRACE(lamp ? "Lamp" : "Sun");
    if (lamp) {
      LampParam param{};
      param.altitude_ = 12;
      param.distance_ = 20;
      param.radius_ = .15f;
      param.z_min_ = -1.6f;
      lamp_scene.light_source_.lamp_ = param;
      spec.scene = &lamp_scene;
    }
    // Fresh peers consume the same two consecutive RNG ranges. Draining the oracle
    // between batches changes only the reduction window, never the sampling stream.
    Backend combined;
    Backend separate;
    auto trace = [&](Backend& device, size_t count) {
      device.BeginSession(spec);
      auto batch_roots = roots;
      batch_roots.count = count;
      auto layer = device.TraceLayer(RootRaySource::FromHost(batch_roots));
      EXPECT_NE(layer, nullptr);
      device.EndSession();
    };
    trace(combined, roots.count);
    trace(separate, roots.count);
    const auto first = drain(separate, true);
    std::vector<float> first_anchor;
    separate.ReadbackAnchorBuffer(first_anchor);
    // Unequal batch sizes make last-only and first-only losses distinguishable.
    trace(combined, roots.count / 2);
    trace(separate, roots.count / 2);
    const auto second = drain(separate, true);
    const auto together = drain(combined, true);
    std::vector<float> second_anchor;
    std::vector<float> combined_anchor;
    separate.ReadbackAnchorBuffer(second_anchor);
    combined.ReadbackAnchorBuffer(combined_anchor);
    const size_t anchor_size = static_cast<size_t>(kAnchorWidth) * kAnchorHeight;
    EXPECT_EQ(first_anchor.size(), anchor_size);
    EXPECT_EQ(second_anchor.size(), anchor_size);
    EXPECT_EQ(combined_anchor.size(), anchor_size);
    auto check_sum = [](const auto& one, const auto& two, const auto& total) {
      EXPECT_EQ(one.size(), two.size());
      EXPECT_EQ(one.size(), total.size());
      if (one.size() != two.size() || one.size() != total.size() || one.empty()) {
        return;
      }
      const double sum_one = std::accumulate(one.begin(), one.end(), 0.0);
      const double sum_two = std::accumulate(two.begin(), two.end(), 0.0);
      const double sum_total = std::accumulate(total.begin(), total.end(), 0.0);
      EXPECT_GT(sum_one, 0);
      EXPECT_GT(sum_two, 0);
      // Native fp32 atomics and CUDA's float-to-double window fold can change
      // reduction order. Bound both local values and the independent energy sum.
      const double tolerance = 3e-4;
      EXPECT_NEAR(sum_total, sum_one + sum_two, tolerance * (sum_one + sum_two));
      const double peak = *std::max_element(total.begin(), total.end());
      for (size_t i = 0; i < one.size(); ++i) {
        EXPECT_NEAR(total[i], static_cast<double>(one[i]) + two[i], tolerance * peak);
      }
      // The acceptance interval must reject either missing batch and either
      // duplicated batch, rather than merely accepting any positive frame.
      EXPECT_GT(sum_one, 100 * tolerance * (sum_one + sum_two));
      EXPECT_GT(sum_two, 100 * tolerance * (sum_one + sum_two));
    };
    auto check_planes = [&](const auto& one, const auto& two, const auto& total) {
      EXPECT_EQ(one.size(), two.size());
      EXPECT_EQ(one.size(), total.size());
      for (size_t r = 0; r < std::min({ one.size(), two.size(), total.size() }); ++r) {
        SCOPED_TRACE(r);
        check_sum(one[r], two[r], total[r]);
      }
    };
    check_planes(std::get<0>(first), std::get<0>(second), std::get<0>(together));
    check_planes(std::get<1>(first), std::get<1>(second), std::get<1>(together));
    check_planes(std::get<3>(first), std::get<3>(second), std::get<3>(together));
    check_sum(std::get<2>(first), std::get<2>(second), std::get<2>(together));
    check_sum(first_anchor, second_anchor, combined_anchor);
    for (int empty = 0; empty < 2; ++empty) {
      drain(combined, false);
      drain(separate, false);
      // Anchor drains are independent of XYZ, far, class and landed windows.
      for (Backend* device : { &combined, &separate }) {
        std::vector<float> anchor;
        device->ReadbackAnchorBuffer(anchor);
        EXPECT_EQ(anchor.size(), anchor_size);
        EXPECT_EQ(std::accumulate(anchor.begin(), anchor.end(), 0.0), 0);
      }
    }
  }

  auto accumulate = [&]() {
    backend.BeginSession(spec);
    auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    backend.EndSession();
    // Color windows are drained independently before changing their geometry.
    std::vector<std::vector<float>> lanes;
    size_t count = 0;
    backend.ReadbackClassLanes(lanes, count);
  };
  // Leave real energy undrained before every structural transition.
  accumulate();
  // Same-area dimensions alone must reset even when every byte extent is unchanged.
  std::swap(renders[0].resolution_[0], renders[0].resolution_[1]);

  backend.BeginSession(spec);
  backend.EndSession();
  drain(backend, false);
  accumulate();
  // Move the far flag between equal-area renderers: far capacity is unchanged.
  renders[0].globe_back_fade_ = 0;
  renders[1].globe_back_fade_ = .8f;
  backend.BeginSession(spec);
  backend.EndSession();
  drain(backend, false);
  accumulate();
  std::reverse(spec.renders.begin(), spec.renders.end());
  backend.BeginSession(spec);
  backend.EndSession();
  drain(backend, false);
  accumulate();
  spec.renders.resize(1);
  backend.BeginSession(spec);
  backend.EndSession();
  drain(backend, false);
  accumulate();
  spec.renders = { &renders[0], &renders[1], &renders[2], &renders[3] };
  backend.BeginSession(spec);
  backend.EndSession();
  drain(backend, false);
}
#endif
}  // namespace
}  // namespace lumice
