#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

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
  MetalTraceBackend backend;
  auto scene = metal_test::MakeMetalScene(8, 1);
#elif defined(LUMICE_CUDA_ENABLED)
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP();
  }
  CudaTraceBackend backend;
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
  SessionSpec spec{};
  spec.scene = &scene;
  spec.seed = 7123;
  spec.wl = { 550.f, 1.f };
  for (auto& r : renders) {
    spec.renders.push_back(&r);
  }
  HostRayBatch roots{};
  roots.count = 32768;
  auto drain = [&](bool expect_energy) {
    std::vector<std::vector<float>> storage;
    std::vector<XyzImageData> planes;
    for (const auto* r : spec.renders) {
      storage.emplace_back(static_cast<size_t>(r->resolution_[0]) * r->resolution_[1] * 3);
      planes.push_back({ storage.back().data(), r->resolution_[0], r->resolution_[1] });
    }
    std::vector<float> landed;
    auto invalid = planes;
    invalid[0].width += 1;
    EXPECT_THROW(backend.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    invalid = planes;
    invalid[0].data = nullptr;
    EXPECT_THROW(backend.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    invalid.pop_back();
    EXPECT_THROW(backend.ReadbackXyzAccum(invalid, landed), BackendUnavailableError);
    backend.ReadbackXyzAccum(planes, landed);
    EXPECT_EQ(landed.size(), spec.renders.size());
    for (const auto& image : storage) {
      const double energy = std::accumulate(image.begin(), image.end(), 0.0);
      if (expect_energy) {
        EXPECT_GT(energy, 0);
      } else {
        EXPECT_EQ(energy, 0);
      }
    }
    std::vector<std::vector<float>> far_planes;
    backend.ReadbackFarXyzAccum(far_planes);
    if (!far_planes.empty()) {
      EXPECT_EQ(far_planes.size(), spec.renders.size());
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
  };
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
    for (int batch = 0; batch < 2; ++batch) {
      backend.BeginSession(spec);
      auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
      EXPECT_NE(layer, nullptr);
      backend.EndSession();
    }
    drain(true);
    drain(false);
  }
  auto accumulate = [&]() {
    backend.BeginSession(spec);
    auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    backend.EndSession();
  };
  // Leave real energy undrained before every structural transition.
  accumulate();
  // Same area swap, far flag change and reorder must reset the entire region.
  std::swap(renders[0].resolution_[0], renders[0].resolution_[1]);
  renders[0].globe_back_fade_ = 0;
  std::reverse(spec.renders.begin(), spec.renders.end());
  backend.BeginSession(spec);
  backend.EndSession();
  drain(false);
  accumulate();
  spec.renders.resize(1);
  backend.BeginSession(spec);
  backend.EndSession();
  drain(false);
  accumulate();
  spec.renders = { &renders[0], &renders[1], &renders[2], &renders[3] };
  backend.BeginSession(spec);
  backend.EndSession();
  drain(false);
}
#endif
}  // namespace
}  // namespace lumice
