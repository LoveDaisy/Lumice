#include "core/spectral_sampling.hpp"
// CUDA rich-exit content tests (task-cuda-rich-exit / scrum-296.3).
//
// Verifies that `CudaTraceBackend::DrainExits` populates `ExitRayRecord.path`
// with a non-zero face-id sequence — the prerequisite that filter (296.5) and
// multi-MS (296.4) consume. The MVP (scrum-295) zero-filled `path` because no
// G1-G6 metric depended on it; this task switches the kernel to record the
// real face sequence and these tests guard the new contract.
//
// Build gate: the entire translation unit is `#if defined(LUMICE_CUDA_ENABLED)`,
// so the binary stays empty on Mac / non-CUDA hosts. The shared `parity_test`
// target picks the file up unconditionally; on hosts without CUDA the file
// contributes zero translation-unit symbols.
//
// Acceptance contract (mirrors plan.md §6 + review feedback Minor 1/3):
//   - path.size_ >= 1 for every emitted record (no MVP zero placeholders left)
//   - >= 10% of records have path.size_ >= 2 (refraction-after-bounce exists;
//     guards against the "only entry external reflect captured" failure mode)
//   - every face id in path is a canonical GetFn face number in [1, poly_cnt]
//     (DrainExits remaps raw poly indices to legacy/Metal face numbers, 296.5;
//     the hex prism numbers faces 1-8, so 0 / 255 / >8 = garbage or truncation)
//   - distinct face ids in path[0] across the test population >= 4 (catches
//     stuck-at-zero / stuck-at-one regressions)

#include <gtest/gtest.h>

#include "support/sun_entry_capacity.hpp"

#if defined(LUMICE_CUDA_ENABLED)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <set>
#include <utility>
#include <vector>

#include "config/crystal_config.hpp"
#include "config/filter_config.hpp"
#include "config/light_config.hpp"
#include "config/proj_config.hpp"
#include "config/raypath_color_config.hpp"
#include "config/render_config.hpp"
#include "core/backend/cuda_trace_backend.hpp"
#include "core/backend/cuda_trace_backend_test_hooks.hpp"  // scrum-328.2 Step 3
#include "core/backend/trace_backend.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/crystal.hpp"
#include "core/device_filter_desc.hpp"
#include "core/exit_seam.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/raypath.hpp"
#include "core/shared/lamp_path_shared.h"
#include "cuda_test_helpers.hpp"  // scrum-328.2 Step 5: shared scene / render fixtures
#include "support/env_var.hpp"
#include "support/incidence_sampling_oracle.hpp"

namespace lumice {
namespace {

using cuda_test::MakeFullViewRender;
using cuda_test::MakePrismScene;
using cuda_test::MakeRandomAxisScene;
using cuda_test::MakeRenderConfig;
using cuda_test::MakeTwoLayerScene;

SceneConfig OrdinaryLampScene() {
  auto scene = MakePrismScene(8);
  LampParam lamp{};
  lamp.altitude_ = 12;
  lamp.distance_ = 20;
  lamp.radius_ = .15f;
  lamp.z_min_ = -1.6f;
  lamp.extinction_ = .001f;
  scene.light_source_.lamp_ = lamp;
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  return scene;
}

TEST(CudaRichExit, TransmissionStatsPrecedeProjection) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device";
  }
  auto scene = OrdinaryLampScene();
  auto& setting = scene.ms_[0].setting_[0];
  setting.crystal_.axis_.latitude_dist = { DistributionType::kNoRandom, 90, 0 };
  setting.filter_.symmetry_ = sym::kSymP | sym::kSymD;
  setting.filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 3, 6 } } };
  auto trace = [&](const RenderConfig& render, bool in_view) {
    SessionSpec spec{};
    spec.scene = &scene;
    spec.renders = { &render };
    spec.seed = 1847;
    HostRayBatch host{};
    host.count = 16384;
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    const auto stats = backend.TraceLayer(RootRaySource::FromHost(host))->GetLayerStats();
    std::vector<ExitRayRecord> exits;
    backend.DrainExits(exits);
    EXPECT_TRUE(exits.empty());
    std::vector<float> xyz(render.resolution_[0] * render.resolution_[1] * 3);
    std::vector<XyzImageData> images{ { xyz.data(), render.resolution_[0], render.resolution_[1] } };
    std::vector<float> landed;
    backend.ReadbackXyzAccum(images, landed);
    backend.EndSession();
    EXPECT_GT(stats.exit_count, 0u);
    EXPECT_GT(stats.exit_w_sum, 0);
    EXPECT_FLOAT_EQ(landed.at(0), in_view ? stats.exit_w_sum : 0.f);
    return stats;
  };
  const auto full = trace(MakeFullViewRender(), true);
  auto zenith = MakeRenderConfig();
  zenith.lens_.fov_ = 30;
  const auto clipped = trace(zenith, false);
  EXPECT_EQ(full.exit_count, clipped.exit_count);
  EXPECT_FLOAT_EQ(full.exit_w_sum, clipped.exit_w_sum);
}

TEST(CudaRichExit, OrdinaryLampSingleExitReplay) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device";
  }
  auto scene = OrdinaryLampScene();
  auto render = MakeFullViewRender();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.seed = 7193;
  CudaTraceBackend sampled, reference;
  CudaTraceBackendTestHooks hooks(sampled);
  reference.SetCaptureRayMask(true);
  HostRayBatch host{};
  constexpr size_t kCount = 32;
  constexpr size_t kBase = (size_t{ 1 } << 32) - 11;
  std::vector<float> observed;
  // Cross the low-word wrap within a dispatch and a session boundary after it.
  for (int batch = 0; batch < 2; ++batch) {
    host.count = kCount / 2;
    sampled.BeginSession(spec);
    if (batch == 0) {
      hooks.SetInitialRayBase(0, 0, kBase);
    }
    hooks.EnableRngProbe(RngProbeStream::kLampExitWeight, host.count);
    sampled.TraceLayer(RootRaySource::FromHost(host));
    std::vector<float> weights;
    hooks.ReadbackRngProbe(weights, host.count);
    observed.insert(observed.end(), weights.begin(), weights.end());
    sampled.EndSession();
  }
  ASSERT_EQ(observed.size(), kCount);

  // Capture one ray at a time so the append order is the physical exit order.
  // The reference kernel retains *all* exits. Replay tickets on the host and
  // evaluate the final inclusion probability in double.
  // Tag the two-face orbits on the full capture arm. Color matching
  // retains the ordinary wavelength proposal and all later reflections.
  auto colors = std::make_shared<RaypathColorConfig>();
  ColorClassConfig direct;
  for (const auto& pair : { RaypathFilterParam{ { 1, 2 } }, RaypathFilterParam{ { 3, 6 } } }) {
    RaypathColorRef ref;
    ref.crystal_ = scene.ms_[0].setting_[0].crystal_.id_;
    ref.predicate_ = pair;
    ref.symmetry_ = sym::kSymP | sym::kSymB | sym::kSymD;
    direct.match_.push_back(ref);
  }
  colors->classes_.push_back(direct);
  spec.raypath_color = colors;
  size_t swaps = 0, keeps = 0, removed = 0, later = 0;
  host.count = 1;
  for (size_t i = 0; i < kCount; ++i) {
    reference.BeginSession(spec);
    reference.TraceLayer(RootRaySource::FromHost(host));
    std::vector<uint64_t> masks;
    std::vector<float> exits;
    reference.ReadbackRayMask(masks, exits);
    reference.EndSession();
    const auto index = kBase + i;
    lm_pcg::PcgStream rng{ lm_pcg::pcg_seed_with_high(spec.seed ^ 0x5a5a5a5au, index >> 32) ^ 0xa3e127cdu,
                           lm_pcg::pcg_hash(static_cast<uint32_t>(index)), 0 };
    constexpr double kGrid = 1u << 24;
    double mass = 0, probability = 1, chosen = 0;
    if (exits.size() != masks.size()) {
      ADD_FAILURE() << "Missing exit labels for root " << i;
      continue;
    }
    bool skipped = false;
    for (size_t j = 0; j < exits.size(); ++j) {
      if (masks[j]) {
        ++removed;
        skipped = true;
        continue;
      }
      later += skipped;
      const float w = exits[j];
      const double score = std::pow(double(w), .75);
      mass += score;
      if (chosen == 0) {
        chosen = w;
        continue;
      }
      const double p = std::clamp(std::nearbyint(kGrid * score / mass), 1., kGrid - 1) / kGrid;
      if (lm_pcg::pcg_uniform(rng) < p) {
        chosen = w;
        probability = p;
        ++swaps;
      } else {
        probability *= 1 - p;
        ++keeps;
      }
    }
    EXPECT_NEAR(observed[i] * probability, chosen, 1e-5 * chosen) << i;
  }
  EXPECT_GT(removed, 0u);
  EXPECT_GT(later, 0u);
  EXPECT_GT(swaps, 0u);
  EXPECT_GT(keeps, 0u);
}

TEST(CudaRichExit, OrdinaryLampSingleExitGuards) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device";
  }
  auto scene = OrdinaryLampScene();
  auto render = MakeFullViewRender();
  SessionSpec spec{};
  spec.renders = { &render };
  spec.seed = 3951;
  HostRayBatch host{};
  host.count = 16384;
  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);
  auto check = [&](const SceneConfig& config, bool single) {
    spec.scene = &config;
    backend.BeginSession(spec);
    hooks.EnableRngProbe(RngProbeStream::kLampExitWeight, host.count);
    backend.TraceLayer(RootRaySource::FromHost(host));
    std::vector<float> weights;
    const auto count = hooks.ReadbackRngProbe(weights, host.count);
    std::vector<float> xyz(render.resolution_[0] * render.resolution_[1] * 3);
    std::vector<XyzImageData> images{ { xyz.data(), render.resolution_[0], render.resolution_[1] } };
    std::vector<float> anchor, landed;
    backend.ReadbackXyzAccum(images, landed);
    backend.ReadbackAnchorBuffer(anchor);
    const auto tally = backend.GetLastBatchRayAllocationTally();
    EXPECT_EQ(backend.GetLastBatchEmittedRayEquivalent(host.count), host.count);
    backend.EndSession();
    ASSERT_EQ(count, host.count);
    EXPECT_EQ(std::count_if(weights.begin(), weights.end(), [](float w) { return w > 0 && std::isfinite(w); }),
              single ? host.count : 0u);
    if (single) {
      double y = 0;
      for (size_t i = 1; i < xyz.size(); i += 3) {
        y += xyz[i];
      }
      EXPECT_GT(y, 0);
      EXPECT_NEAR(std::accumulate(anchor.begin(), anchor.end(), 0.), y, y * 1e-4);
      ASSERT_EQ(landed.size(), 1u);
      EXPECT_GT(landed.front(), 0);
    }
    EXPECT_EQ(tally.empty(), !spec.ray_alloc);
    if (spec.ray_alloc) {
      ASSERT_EQ(tally.size(), 1u);
      ASSERT_EQ(tally[0].size(), 1u);
      EXPECT_EQ(tally[0][0].rays, host.count);
      EXPECT_GT(tally[0][0].sum_w2, 0);
      ASSERT_EQ(landed.size(), 1u);
      EXPECT_NEAR(tally[0][0].sum_w, landed.front(), landed.front() * 1e-4);
    }
  };
  check(scene, true);
  backend.SetCaptureRayMask(true);
  check(scene, false);
  backend.SetCaptureRayMask(false);
  auto adaptive = scene;
  adaptive.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  RayAllocationSnapshot allocation;
  allocation.q = { { 1 } };
  spec.ray_alloc = &allocation;
  adaptive.ms_[0].setting_[0].crystal_proportion_ = 7.25f;
  check(adaptive, true);
  backend.SetCaptureRayMask(true);
  check(adaptive, false);
  backend.SetCaptureRayMask(false);
  spec.ray_alloc = nullptr;
  auto filtered = scene;
  auto& filter = filtered.ms_[0].setting_[0].filter_;
  filter.symmetry_ = sym::kSymP | sym::kSymB | sym::kSymD;
  filter.param_ = SimpleFilterParam{ RaypathFilterParam{ { 3, 1, 5, 8, 2 } } };
  check(filtered, false);
  auto short_path = filtered;
  short_path.ms_[0].setting_[0].filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 3, 5 } } };
  check(short_path, false);
  auto excluded = short_path;
  excluded.ms_[0].setting_[0].filter_.action_ = FilterConfig::kFilterOut;
  check(excluded, false);
  auto sun = scene;
  sun.light_source_.lamp_.reset();
  check(sun, false);
  auto layered = scene;
  layered.ms_.push_back(scene.ms_[0]);
  check(layered, false);
  auto mixed = scene;
  mixed.ms_[0].setting_.push_back(scene.ms_[0].setting_[0]);
  check(mixed, false);
  auto grouped = scene;
  auto colors = std::make_shared<RaypathColorConfig>();
  ColorClassConfig cls;
  RaypathColorRef ref;
  ref.crystal_ = grouped.ms_[0].setting_[0].crystal_.id_;
  ref.predicate_ = RaypathFilterParam{ { 3, 5 } };
  cls.match_.push_back(ref);
  colors->classes_.push_back(cls);
  spec.raypath_color = colors;
  check(grouped, false);
  spec.raypath_color.reset();
  auto discrete = scene;
  discrete.light_source_.spectrum_ = std::vector<WlParam>{ { 555, 1 } };
  spec.wl = WlParam{ 555, 1 };
  check(discrete, false);
  auto wide = scene;
  wide.ms_[0].setting_[0].crystal_.axis_.latitude_dist = { DistributionType::kUniform, 90, 180 };
  check(wide, false);
  auto point = scene;
  point.light_source_.lamp_->radius_ = 0;
  check(point, true);
}

TEST(CudaRichExit, OrdinaryLampWavelengthMassAndRootWeight) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device";
  }
  auto scene = MakePrismScene(2);
  LampParam lamp{};
  lamp.altitude_ = 12;
  lamp.distance_ = 20;
  scene.light_source_.lamp_ = lamp;
  auto& axis = scene.ms_[0].setting_.front().crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.renders = { &render };
  spec.seed = 3719;
  spec.wl = WlParam{ 555, 3 };
  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);
  const auto crystal = Crystal::CreatePrism(1);
  const auto faces = test_support::BuildPresentFaceGeom(crystal.CfGeom());
  const uint32_t size = backend.WlPoolSize();
  constexpr uint32_t kTickets = 1u << 24;
  uint32_t base = 0;
  auto check = [&](const SceneConfig& config, bool guided) {
    spec.scene = &config;
    const auto& entries = config.ms_[0].setting_;
    // Only the last population remains in the device root buffers.
    const uint32_t count = 512 * size;
    HostRayBatch host{};
    host.count = count * entries.size();
    backend.BeginSession(spec);
    auto layer = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(layer, nullptr);
    std::vector<uint32_t> slots;
    std::vector<float> weights, dirs;
    ASSERT_EQ(hooks.ReadbackRootWlIdx(slots, count), count);
    ASSERT_EQ(hooks.ReadbackRootW(weights, count), count);
    ASSERT_EQ(hooks.ReadbackGenDirs(dirs, count), 3 * count);
    EXPECT_EQ(backend.GetLastBatchEmittedRayEquivalent(host.count), host.count);
    backend.EndSession();
    base += host.count;

    const auto* ill = std::get_if<IlluminantType>(&config.light_source_.spectrum_);
    std::vector<WlEntry> pool;
    ComputeWlPool(crystal, ill != nullptr, ill ? *ill : IlluminantType::kE, spec.wl.wl_, spec.wl.weight_, size, pool);
    const auto cdf = spectral::WavelengthCdf(pool, kTickets);
    ASSERT_EQ(cdf.back(), kTickets);
    for (uint32_t i = 0; i < size; ++i) {
      EXPECT_GT(cdf[i + 1], cdf[i]);
    }
    std::vector<bool> seen(size);
    uint32_t invalid = 0;
    double worst = 0;
    for (uint32_t i = 0; i < count; ++i) {
      constexpr uint32_t kGenNonce = 0x3C9A7F11u;
      auto stream = lm_pcg::BuildWlStream(static_cast<uint32_t>(spec.seed) ^ kGenNonce, base - count + i);
      const float u = lm_pcg::pcg_uniform(stream);
      const uint32_t slot = slots[i];
      if (slot >= size || !std::isfinite(weights[i])) {
        ++invalid;
        continue;
      }
      seen[slot] = true;
      double mass_ratio = 1;
      if (guided) {
        const auto ticket = static_cast<uint32_t>(u * kTickets);
        invalid += ticket < cdf[slot] || ticket >= cdf[slot + 1];
        mass_ratio = double(cdf[slot + 1] - cdf[slot]) * size / kTickets;
      } else {
        invalid += slot != static_cast<uint32_t>(u * size);
      }
      // Undo the realized proposal. Every slot must recover its SPD times
      // the independently integrated projected area and allocation factor.
      const double d[] = { dirs[3 * i], dirs[3 * i + 1], dirs[3 * i + 2] };
      const double entry = test_support::ComputeEntryWeight(faces, d);
      const double expected = pool[slot].spd_weight * entry * (entries.size() == 1 ? 1 : 1.5);
      if (!(expected > 0)) {
        ++invalid;
        continue;
      }
      worst = std::max(worst, std::abs(weights[i] * mass_ratio / expected - 1));
    }
    EXPECT_EQ(invalid, 0u);
    EXPECT_LT(worst, 1e-5);
    EXPECT_EQ(std::count(seen.begin(), seen.end(), true), size);
  };

  // Scene identity keys the CUDA cache. Exercise reuse as well as replacement.
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  check(scene, true);
  check(scene, true);
  auto tungsten = scene;
  tungsten.light_source_.spectrum_ = IlluminantType::kA;
  check(tungsten, true);
  auto discrete = scene;
  discrete.light_source_.spectrum_ = std::vector<WlParam>{ spec.wl, { 480, 2 } };
  check(discrete, false);
  spec.wl = WlParam{ 480, 2 };
  check(discrete, false);

  // Equal counts, physical shares 1:3. Only the last population remains
  // readable, so test both orders with the same backend.
  auto mixed = scene;
  mixed.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  RayAllocationSnapshot allocation;
  allocation.q = { { .5f, .5f } };
  spec.ray_alloc = &allocation;
  auto& entries = mixed.ms_[0].setting_;
  entries.push_back(entries.front());
  entries.back().crystal_proportion_ = 3;
  entries.front().filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 1, 3 } } };
  check(mixed, true);
  auto reversed = mixed;
  auto& swapped = reversed.ms_[0].setting_;
  std::swap(swapped.front().filter_, swapped.back().filter_);
  check(reversed, false);
}

// The decoded entry is observable independently of the final gate. A
// conventional isotropic launch would also include both basal faces.
TEST(CudaRichExit, DirectedLampEntryAndFlux) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device";
  }
  auto scene = MakePrismScene(8);
  LampParam lamp{};
  lamp.altitude_ = 12;
  lamp.distance_ = 20;
  lamp.radius_ = .15f;
  lamp.z_min_ = -1.6f;
  lamp.extinction_ = .001f;
  scene.light_source_.lamp_ = lamp;
  auto& setting = scene.ms_[0].setting_[0];
  setting.crystal_.axis_.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  setting.crystal_.axis_.roll_dist = setting.crystal_.axis_.azimuth_dist;
  setting.crystal_.axis_.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  setting.filter_.symmetry_ = sym::kSymP | sym::kSymB | sym::kSymD;
  setting.filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 3, 1, 5, 8, 2 } } };

  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 555, 1 };
  spec.seed = 1387;
  HostRayBatch host{};
  host.count = 131072;
  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);
  const auto crystal = Crystal::CreatePrism(1);
  auto run = [&](const SceneConfig& config, bool directed) {
    spec.scene = &config;
    backend.BeginSession(spec);
    backend.TraceLayer(RootRaySource::FromHost(host));
    std::vector<float> points;
    std::vector<uint32_t> faces;
    ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, host.count), host.count);
    std::set<IdType> entries;
    for (auto face : faces) {
      if (face != 0xffffffffu) {
        if (face >= 8u) {
          ADD_FAILURE() << "invalid entry polygon " << face;
          continue;
        }
        entries.insert(crystal.GetFn(static_cast<IdType>(face)));
      }
    }
    EXPECT_EQ(entries.size(), directed ? 6u : 8u);
    EXPECT_EQ(entries.count(1), directed ? 0u : 1u);
    EXPECT_EQ(entries.count(2), directed ? 0u : 1u);
    std::vector<float> xyz(render.resolution_[0] * render.resolution_[1] * 3);
    std::vector<XyzImageData> images{ { xyz.data(), render.resolution_[0], render.resolution_[1] } };
    std::vector<float> landed;
    backend.ReadbackXyzAccum(images, landed);
    backend.EndSession();
    double y = 0;
    for (size_t i = 1; i < xyz.size(); i += 3) {
      y += xyz[i];
    }
    if (directed) {
      // Independent 555 nm volume integral in test/support/lamp_31582_oracle.py.
      constexpr double kY = 3.2563e-10;
      EXPECT_NEAR(y / host.count, kY, .15 * kY);
    } else {
      EXPECT_GT(y, 0);
    }
  };
  auto basal = MakePrismScene(8);
  basal.light_source_.lamp_ = lamp;
  basal.ms_[0].setting_[0] = setting;
  basal.ms_[0].setting_[0].filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 1, 3 } } };
  run(scene, true);

  // Replay the next dispatch before tracing can hide an incorrect proposal.
  // Switching pools also checks that the plan does not retain the mono CDF.
  auto standard = MakePrismScene(8);
  standard.light_source_.lamp_ = lamp;
  standard.light_source_.spectrum_ = IlluminantType::kA;
  standard.ms_[0].setting_[0] = setting;
  spec.scene = &standard;
  backend.BeginSession(spec);
  backend.TraceLayer(RootRaySource::FromHost(host));
  constexpr uint32_t kCheck = 4096;
  std::vector<float> weights;
  ASSERT_EQ(hooks.ReadbackRootW(weights, kCheck), kCheck);
  const auto size = backend.WlPoolSize();
  backend.EndSession();

  std::vector<WlEntry> pool;
  ComputeWlPool(crystal, true, IlluminantType::kA, 0, 0, size, pool);
  const auto cdf = spectral::WavelengthCdf(pool, lm_pcg::kUniformCount);
  const auto desc = detail::BuildDeviceFilterDesc(setting.filter_, crystal, setting.crystal_.axis_);
  prism::PathSet plan{};
  ASSERT_EQ(MakeLampPlan(setting.crystal_.param_, crystal, desc, pool, 1, false, plan), nullptr);
  double error = 0, mass = 0;
  for (uint32_t i = 0; i < kCheck; ++i) {
    const auto index = static_cast<uint32_t>(host.count) + i;
    constexpr uint32_t kGenNonce = 0x3C9A7F11u;
    lm_pcg::PcgStream stream{ static_cast<uint32_t>(spec.seed) ^ kGenNonce, index, 0 };
    auto wl_stream = lm_pcg::BuildWlStream(stream.seed, index);
    const auto ticket = static_cast<uint32_t>(lm_pcg::pcg_uniform(wl_stream) * lm_pcg::kUniformCount);
    const auto draw = spectral::SelectWavelength(cdf.data(), size, ticket);
    const auto& wl = pool[draw.index];
    float d[3]{}, p[3]{};
    uint32_t literal = 0;
    const float factor = divergent::SampleLampPath(plan, wl.n_idx, stream, d, p, literal, true);
    const float expected = wl.spd_weight * factor * draw.correction;
    error += std::abs(weights[i] - expected);
    mass += expected;
  }
  EXPECT_GT(mass, 0);
  EXPECT_LT(error, .005 * mass);  // Allow GPU float contraction near band boundaries.

  run(basal, false);
  run(scene, true);
}

// Drive CUDA backend on the prism config and return the drained exit records.
// Skips the body (returns empty) if no CUDA device is enumerated at runtime,
// matching how the Python parity layer handles CUDA-host-only runs.
std::vector<ExitRayRecord> RunCudaPrism(size_t ray_count, size_t max_hits) {
  if (!CudaDeviceAvailable()) {
    return {};
  }
  auto scene = MakePrismScene(max_hits);
  auto render = MakeRenderConfig();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  CudaTraceBackend backend;
  backend.BeginSession(spec);

  HostRayBatch host;
  host.count = ray_count;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  backend.TraceLayer(RootRaySource::FromHost(host));

  std::vector<ExitRayRecord> exits;
  backend.DrainExits(exits);
  backend.EndSession();
  return exits;
}

// =============================================================================
// Rich-exit contract — single-MS prism, host-ingest, no filter.
//
// kPolyCnt is the deterministic polygon face count for a unit prism (2 basal +
// 6 side faces). The kernel widens face ids to uint8_t before writing them
// into ExitFaceSeq::data_, so any value >= kPolyCnt would either be a real
// face-id bug or a stale zero from the MVP placeholder (caught by both the
// `>= 1` and `< kPolyCnt` assertions).
// =============================================================================
constexpr uint8_t kPolyCnt = 8;
constexpr size_t kRayCount = 4096;
constexpr size_t kMaxHits = 8;

TEST(CudaRichExit, NonZeroPathContent) {
  auto exits = RunCudaPrism(kRayCount, kMaxHits);
  if (exits.empty()) {
    GTEST_SKIP() << "No CUDA device available on this host; skipping rich-exit test.";
  }
  ASSERT_GT(exits.size(), 0u) << "CUDA backend produced no exit records — rich-exit "
                                 "verification needs at least one record to inspect.";

  size_t zero_size = 0;
  size_t at_least_two = 0;
  size_t out_of_range = 0;
  std::set<uint8_t> distinct_head_faces;

  for (const auto& rec : exits) {
    const uint8_t sz = rec.path.size_;
    if (sz == 0u) {
      zero_size++;
      continue;
    }
    if (sz >= 2u) {
      at_least_two++;
    }
    distinct_head_faces.insert(rec.path.data_[0]);
    for (uint8_t k = 0u; k < sz; k++) {
      // Canonical GetFn face numbers are 1-indexed (296.5): valid range is
      // [1, kPolyCnt]; 0 / 255 / > kPolyCnt indicate garbage or uint8 truncation.
      if (rec.path.data_[k] < 1u || rec.path.data_[k] > kPolyCnt) {
        out_of_range++;
        break;
      }
    }
  }

  EXPECT_EQ(zero_size, 0u) << "rich-exit gate: " << zero_size << "/" << exits.size()
                           << " exit records still carry path.size_==0 (MVP placeholder leaked).";

  // 10% floor: with prism + max_hits=8 the typical fraction is much higher
  // (every refracted-out ray has at least entry + one bounce in path). The
  // floor guards against a regression where only entry external-reflect (size
  // 1) is captured.
  const size_t at_least_two_floor = exits.size() / 10u;
  EXPECT_GE(at_least_two, at_least_two_floor) << "rich-exit gate: only " << at_least_two << "/" << exits.size()
                                              << " records have path.size_ >= 2 (need >= " << at_least_two_floor
                                              << "). Suspect main-loop append never ran — only entry external-reflect "
                                                 "exits are being recorded.";

  EXPECT_EQ(out_of_range, 0u) << "rich-exit gate: " << out_of_range << "/" << exits.size()
                              << " records have a face id >= poly_cnt (" << static_cast<int>(kPolyCnt)
                              << "). Suspect uint8 truncation or uninitialized path_rec entries.";

  // 4 distinct head faces: with axis-random sampling all 8 prism faces are
  // reachable entry candidates over 4k rays. A floor of 4 catches regressions
  // (stuck-at-zero / stuck-at-one) while tolerating low-probability sampling
  // variance on individual faces.
  EXPECT_GE(distinct_head_faces.size(), 4u) << "rich-exit gate: only " << distinct_head_faces.size()
                                            << " distinct head face ids observed across " << exits.size()
                                            << " records; expected >= 4 across an axis-random prism population. "
                                               "Suspect path[0] stuck at a single face value.";
}

// =============================================================================
// Exit-face fidelity — every record's *last* face id must equal a polygon the
// ray could plausibly exit through. The check is the same upper-bound gate as
// above but isolated to the path tail so a future refactor can't accidentally
// shadow `path[0]` correctness with whatever populates `path[size_-1]`.
// =============================================================================
TEST(CudaRichExit, ExitFaceIsValid) {
  auto exits = RunCudaPrism(kRayCount, kMaxHits);
  if (exits.empty()) {
    GTEST_SKIP() << "No CUDA device available on this host; skipping rich-exit test.";
  }
  ASSERT_GT(exits.size(), 0u);

  for (size_t i = 0; i < exits.size(); i++) {
    const auto& rec = exits[i];
    ASSERT_GE(rec.path.size_, 1u) << "record " << i
                                  << " has empty path; covered by NonZeroPathContent. "
                                     "ExitFaceIsValid expects empty-path records to be filtered already.";
    const uint8_t tail = rec.path.data_[rec.path.size_ - 1u];
    // DrainExits canonicalises raw poly indices to GetFn face numbers (296.5),
    // matching legacy/Metal. The hex prism numbers faces 1..8, so a valid tail
    // is in [1, kPolyCnt]; garbage / truncation lands at 0, 255, or > kPolyCnt.
    EXPECT_GE(tail, 1u) << "record " << i << ": tail face id " << static_cast<int>(tail)
                        << " below canonical 1-indexed face range.";
    EXPECT_LE(tail, kPolyCnt) << "record " << i << ": tail face id " << static_cast<int>(tail)
                              << " is not a valid prism face (1.." << static_cast<int>(kPolyCnt) << ").";
  }
}

// =============================================================================
// K-shape geometry pool: the counter reports the CROSS-LAYER sum of STOCHASTIC
// crystal-geometry draws this batch made (Σ layers Σ ci over the drawing cis).
// At the default knob LUMICE_GPU_GEOM_CLOCK=0, P_ci collapses to 1 per ci, so a
// stochastic scene reports Σ layers Σ ci 1 = the cross-layer setting count on
// every batch, while a deterministic scene reports 0 on every batch — its first
// batch does build the pool but draws nothing, and its later batches skip
// BuildGeomPool entirely. Same semantic as Metal (see
// MetalTraceBackend.CountsStochasticCrystalDrawsAcrossLayers).
// =============================================================================
TEST(CudaBackendCrystalCount, CountsStochasticCrystalDrawsAcrossLayers) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host.";
  }

  // Case 1a — single MS, single STOCHASTIC crystal setting → 1 per batch.
  {
    auto scene = MakePrismScene(/*max_hits=*/4);
    cuda_test::MakeShapeStochastic(scene.ms_.front().setting_.front());
    auto render = MakeRenderConfig();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 21;

    CudaTraceBackend backend;
    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u);
    backend.EndSession();

    // A stochastic scene force-invalidates the pool every BeginSession, so the
    // next batch really does draw again and the count repeats.
    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u)
        << "Stochastic scene: every batch rebuilds and re-draws";
    backend.EndSession();
  }

  // Case 1b — the deterministic twin: 0 on EVERY batch, including the first,
  // which does build the pool. This is the white-box lock on the deliberate
  // reversal of the old "deterministic scene → the counter persists across
  // batches" design: the reuse batch skips BuildGeomPool and must read 0 rather
  // than replay the previous batch's value, and the build batch must read 0 too
  // because re-deriving a fixed shape draws nothing. Without both, the
  // run-level Σ that StatsConsumer reports grows with the batch count and the
  // worker count instead of describing the scene.
  {
    auto scene = MakePrismScene(/*max_hits=*/4);
    auto render = MakeRenderConfig();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 21;

    CudaTraceBackend backend;
    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 0u)
        << "Deterministic scene, pool-building batch: a rebuild is not a draw";
    backend.EndSession();

    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 0u)
        << "Deterministic scene, reuse batch: BuildGeomPool skipped → 0";
    backend.EndSession();
  }

  // Case 2 — multi MS scene with 3 settings on the FINAL layer, 1 on the first,
  // and exactly ONE of the four stochastic. Return value MUST be the cross-layer
  // sum over the DRAWING cis: 1, not the final-layer-only count (3), and not 4
  // (which is what a per-scene rather than per-ci predicate would give).
  {
    auto scene = MakePrismScene(/*max_hits=*/4);
    // Convert single-MS scene to 2-MS: original layer becomes the first
    // (with prob>0 to route continuations), append a final layer with 3
    // crystal settings.
    scene.ms_.front().prob_ = 0.6f;

    MsInfo final_ms;
    final_ms.prob_ = 0.0f;
    ScatteringSetting base = scene.ms_.front().setting_.front();
    for (int i = 0; i < 3; i++) {
      ScatteringSetting s = base;
      s.crystal_.id_ = static_cast<IdType>(100 + i);
      s.crystal_proportion_ = 1.0f / 3.0f;
      final_ms.setting_.push_back(std::move(s));
    }
    scene.ms_.push_back(std::move(final_ms));
    ASSERT_EQ(scene.ms_.back().setting_.size(), 3u);
    ASSERT_EQ(scene.ms_.front().setting_.size(), 1u);
    // One drawing ci, in the middle of the final layer's three, so a mistake
    // that counts per-layer or per-scene rather than per-ci shows up.
    cuda_test::MakeShapeStochastic(scene.ms_.back().setting_[1]);

    auto render = MakeRenderConfig();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 23;

    CudaTraceBackend backend;
    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u)
        << "Only the one stochastic ci draws. Pre-K-pool semantic was "
           "final-layer settings only (3); a per-scene predicate would give 4.";
    backend.EndSession();

    // The scene carries a stochastic ci, so the pool is rebuilt every batch and
    // that one ci draws again — the count repeats rather than dropping to 0.
    backend.BeginSession(spec);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u)
        << "The stochastic ci draws again on the next batch";
    backend.EndSession();
  }
}

// =============================================================================
// task-gpu-rng-ray-index-uint64 white-box injection: assert the CUDA kernels
// actually consume the new hi-epoch fields on real hardware. The in-range parity
// battery (all CUDA parity_*.py) only exercises hi==0, which the fix makes
// bit-exact with the pre-fix stream by construction — so a broken host↔device
// wiring of the hi field (wrong kernel param, unread field, mixing not applied)
// slips through parity silently. The fix touches THREE independent device PCG
// streams — gen (gen_root_kernel), gate (trace_single_ms_kernel emit gate) and
// transit (transit_multi_ms_kernel continuation) — and each is a separate
// transformation chain that must be asserted directly (learnings:
// assertion-and-coverage-traps "跨独立代码路径的 AC 间接覆盖论证不成立"). A single
// combined injection would NOT do: gen alone moving the output could mask a
// broken gate/transit wire. So `SetInitialRayBaseForTest` takes per-stream bases
// and each test below drives EXACTLY ONE stream into a non-zero hi epoch.
//
// CUDA-device-only (skips on Mac / hosts without a CUDA device).
// =============================================================================
namespace hi_wire {

constexpr size_t kEpoch = static_cast<size_t>(1) << 32;
// Slots 0/1 = hi==0 baseline (must be bit-identical); 2 = hi==1; 3 = hi==2.
constexpr size_t kBases[4] = { 0u, 0u, kEpoch, 2u * kEpoch };

// Scene / render fixtures (MakeRandomAxisScene / MakeTwoLayerScene /
// MakeFullViewRender) moved to test/cuda_test_helpers.hpp (scrum-328.2 Step 5)
// so 328.3/328.4 parity tests can consume the same fixtures without copy/paste.
// Callers below use the unqualified names via the file-scope using-decls.

double L1RelDiff(const std::vector<float>& a, const std::vector<float>& b) {
  double num = 0.0;
  double denom = 0.0;
  for (size_t i = 0; i < a.size(); i++) {
    num += std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    denom += 0.5 * (std::abs(static_cast<double>(a[i])) + std::abs(static_cast<double>(b[i])));
  }
  return denom > 0.0 ? num / denom : 0.0;
}

// Baseline (hi==0 vs hi==0) determinism + three-way (0-2, 0-3, 2-3) divergence
// on a set of 4 images. `stream` names the stream under test for failures.
void AssertImageHiDivergence(const std::vector<std::vector<float>>& images, const char* stream) {
  const double baseline = L1RelDiff(images[0], images[1]);
  const double threshold = std::max(baseline * 5.0, 1e-3);
  const std::pair<int, int> kPairs[] = { { 0, 2 }, { 0, 3 }, { 2, 3 } };
  for (auto pr : kPairs) {
    const double d = L1RelDiff(images[pr.first], images[pr.second]);
    EXPECT_GT(d, threshold) << stream << " stream: base_pair=(" << pr.first << "," << pr.second
                            << ") per-pixel L1 rel diff=" << d << " baseline(hi==0 vs hi==0)=" << baseline
                            << " threshold=" << threshold << " — the " << stream
                            << " hi wiring is not reaching the device (hi!=0 image indistinguishable from hi==0).";
  }
}

}  // namespace hi_wire

// gen stream — observed at the MOST direct point: the device-gen'd ray
// directions (d_dirs_, the immediate gen_root_kernel output). Injects ONLY the
// gen base; transit/gate stay hi==0.
TEST(CudaRngHiWiring, GenStreamWireUp) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakeRandomAxisScene(/*max_hits=*/8, /*final_prob=*/0.0f);
  auto render = MakeRenderConfig();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  std::vector<std::vector<float>> dirs(4);
  for (int i = 0; i < 4; i++) {
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks hooks(backend);
    hooks.SetInitialRayBase(/*gen=*/hi_wire::kBases[i], /*transit=*/0u, /*gate=*/0u);
    HostRayBatch host;
    host.count = kRayCount;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    backend.TraceLayer(RootRaySource::FromHost(host));
    size_t n = hooks.ReadbackGenDirs(dirs[i], kRayCount);
    backend.EndSession();
    ASSERT_EQ(n, 3u * kRayCount) << "base_idx=" << i << " — gen-dir readback returned " << n;
  }

  EXPECT_EQ(dirs[0], dirs[1]) << "hi==0 gen directions non-deterministic — cannot distinguish wiring from noise.";
  auto frac_moved = [](const std::vector<float>& a, const std::vector<float>& b) {
    const size_t n = a.size() / 3u;
    size_t moved = 0u;
    for (size_t r = 0; r < n; r++) {
      const float dx = a[3 * r + 0] - b[3 * r + 0];
      const float dy = a[3 * r + 1] - b[3 * r + 1];
      const float dz = a[3 * r + 2] - b[3 * r + 2];
      if (dx * dx + dy * dy + dz * dz > 1e-10f) {
        moved++;
      }
    }
    return n > 0u ? static_cast<double>(moved) / static_cast<double>(n) : 0.0;
  };
  const std::pair<int, int> kPairs[] = { { 0, 2 }, { 0, 3 }, { 2, 3 } };
  for (auto pr : kPairs) {
    const double moved = frac_moved(dirs[pr.first], dirs[pr.second]);
    EXPECT_GT(moved, 0.9) << "gen stream: base_pair=(" << pr.first << "," << pr.second << ") only " << moved
                          << " of gen directions differ — gen_ray_base_hi not reaching the orientation sample.";
  }
}

// gate FINAL stream (gate_ray_base_final_hi, ms_mode==0) — observed via the
// device-fused XYZ image. A single-MS scene is always ms_mode==0, so its emit
// gate uses gate_f seeded from gate_ray_base_final_hi. Final-layer prob 0.5 makes
// the emit gate's prob draw actually gate emission, so a different gate_final
// mixed_seed emits a different subset → different image. Injects ONLY the gate
// base; gen/transit stay hi==0. NOTE: this covers gate_ray_base_FINAL_hi only —
// the ms_mode==1 per-bounce gate_stream (gate_ray_base_hi) is a distinct kernel
// param + stream, covered separately by GateMsMode1StreamWireUp below.
TEST(CudaRngHiWiring, GateStreamWireUp) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakeRandomAxisScene(/*max_hits=*/8, /*final_prob=*/0.5f);
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  const size_t kImgFloats = static_cast<size_t>(render.resolution_[0]) * render.resolution_[1] * 3u;
  std::vector<std::vector<float>> images(4);
  for (int i = 0; i < 4; i++) {
    images[i].assign(kImgFloats, 0.0f);
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks(backend).SetInitialRayBase(/*gen=*/0u, /*transit=*/0u, /*gate=*/hi_wire::kBases[i]);
    HostRayBatch host;
    host.count = kRayCount;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    backend.TraceLayer(RootRaySource::FromHost(host));
    std::vector<XyzImageData> img{ XyzImageData{ images[i].data(), render.resolution_[0], render.resolution_[1] } };
    std::vector<float> landed_weights;
    backend.ReadbackXyzAccum(img, landed_weights);
    backend.EndSession();
    const float landed_weight = landed_weights.empty() ? 0.0f : landed_weights[0];
    ASSERT_GT(landed_weight, 0.0f) << "base_idx=" << i << " — no rays accumulated; gate test cannot observe.";
  }
  hi_wire::AssertImageHiDivergence(images, "gate");
}

// gate PER-BOUNCE stream (gate_ray_base_hi, ms_mode==1) — RNG-ONLY observation,
// distinct from GateStreamWireUp's gate_ray_base_final_hi. In a 2-layer scene the
// FIRST TraceLayer (layer 0) is ms_mode==1, so trace_single_ms_kernel's
// gate_stream (seeded from gate_mixed_seed = f(gate_ray_base_hi)) is executed on
// device. Its do-continue draws feed the atomic continuation compaction, so the
// image / continuation set are confounded (same reason TransitStreamWireUp uses
// a probe) — we therefore read the gate_stream's raw pcg_uniform draw directly
// via the RNG probe (written at the top of trace_single_ms_kernel when enabled).
// Injects ONLY the gate base; a non-zero gate hi must move gate_mixed_seed →
// move every draw; hi==0 runs are bit-identical. Enabling the probe BEFORE the
// (single) TraceLayer routes it to trace_single_ms_kernel (vs the transit test
// which enables it between layers to route it to transit_multi_ms_kernel).
TEST(CudaRngHiWiring, GateMsMode1StreamWireUp) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakeTwoLayerScene(/*max_hits=*/6);  // layer 0 → ms_mode==1
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  std::vector<std::vector<float>> draws(4);
  for (int i = 0; i < 4; i++) {
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks hooks(backend);
    hooks.SetInitialRayBase(/*gen=*/0u, /*transit=*/0u, /*gate=*/hi_wire::kBases[i]);
    // scrum-328.2 Step 1: explicit stream selection replaces the pre-fix
    // implicit "whichever kernel runs next" routing. kGateMs1 = trace kernel's
    // ms_mode==1 emit-gate probe (this test enables before the first TraceLayer
    // whose scene has an ms_mode==1 layer 0).
    hooks.EnableRngProbe(RngProbeStream::kGateMs1, kRayCount);
    HostRayBatch host;
    host.count = kRayCount;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));  // layer 0, ms_mode==1
    ASSERT_NE(h0, nullptr);
    size_t n = hooks.ReadbackRngProbe(draws[i], kRayCount);
    backend.EndSession();
    ASSERT_EQ(n, kRayCount) << "base_idx=" << i << " — gate RNG-probe readback returned " << n;
  }

  EXPECT_EQ(draws[0], draws[1]) << "hi==0 gate draws non-deterministic — cannot distinguish wiring from noise.";
  auto frac_moved = [](const std::vector<float>& a, const std::vector<float>& b) {
    size_t moved = 0u;
    for (size_t r = 0; r < a.size(); r++) {
      if (std::abs(a[r] - b[r]) > 1e-7f) {
        moved++;
      }
    }
    return a.empty() ? 0.0 : static_cast<double>(moved) / static_cast<double>(a.size());
  };
  const std::pair<int, int> kPairs[] = { { 0, 2 }, { 0, 3 }, { 2, 3 } };
  for (auto pr : kPairs) {
    const double moved = frac_moved(draws[pr.first], draws[pr.second]);
    EXPECT_GT(moved, 0.9) << "gate ms_mode==1 stream: base_pair=(" << pr.first << "," << pr.second << ") only " << moved
                          << " of gate PCG draws differ — gate_ray_base_hi wiring not reaching the device stream.";
  }
}

// transit stream — RNG-ONLY observation. Every ray-physics channel (the XYZ
// image, or d_dirs_) is confounded here: the atomic continuation compaction
// assigns tids non-deterministically, so each transit orientation is combined
// with a different continuation ray across identical runs (measured d_dirs_ /
// image baseline is NON-zero, masking the transit-hi effect behind compaction
// shuffle). So instead of observing the transit orientation's effect on rays we
// observe the transit PCG STREAM DIRECTLY: the continuation transit kernel
// writes each thread's raw pcg_uniform draw (from its transit_mixed_seed stream)
// into a probe sink. That draw is a pure function of (transit_mixed_seed,
// gp.gen_ray_base + tid) — deterministic per tid, independent of ray physics and
// compaction. Injects ONLY the transit base; a non-zero transit hi must change
// transit_mixed_seed → change the draw at every tid; hi==0 runs are bit-
// identical.
TEST(CudaRngHiWiring, TransitStreamWireUp) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakeTwoLayerScene(/*max_hits=*/6);
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  std::vector<std::vector<float>> draws(4);
  size_t cont_count = 0;
  for (int i = 0; i < 4; i++) {
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks hooks(backend);
    hooks.SetInitialRayBase(/*gen=*/0u, /*transit=*/hi_wire::kBases[i], /*gate=*/0u);
    HostRayBatch host;
    host.count = kRayCount;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h0, nullptr);
    const size_t cont = h0->ContinuationCount();
    ASSERT_GT(cont, 16u) << "base_idx=" << i << " — too few continuation rays (" << cont
                         << ") to observe transit wiring; raise ray count / layer-0 prob.";
    if (i == 0) {
      cont_count = cont;
    }
    ASSERT_EQ(cont, cont_count) << "base_idx=" << i
                                << " — continuation count varies across runs; gen/gate not isolated.";
    // scrum-328.2 Step 1: kTransit → transit_multi_ms_kernel writes the probe.
    hooks.EnableRngProbe(RngProbeStream::kTransit, cont_count);
    RecombineSpec rspec;
    rspec.shuffle = false;
    auto roots1 = backend.Recombine(std::move(h0), rspec);
    auto h1 = backend.TraceLayer(roots1);
    ASSERT_NE(h1, nullptr);
    size_t n = hooks.ReadbackRngProbe(draws[i], cont_count);
    backend.EndSession();
    ASSERT_EQ(n, cont_count) << "base_idx=" << i << " — transit RNG-probe readback returned " << n;
  }

  EXPECT_EQ(draws[0], draws[1]) << "hi==0 transit draws non-deterministic — cannot distinguish wiring from noise.";
  auto frac_moved = [](const std::vector<float>& a, const std::vector<float>& b) {
    size_t moved = 0u;
    for (size_t r = 0; r < a.size(); r++) {
      if (std::abs(a[r] - b[r]) > 1e-7f) {
        moved++;
      }
    }
    return a.empty() ? 0.0 : static_cast<double>(moved) / static_cast<double>(a.size());
  };
  const std::pair<int, int> kPairs[] = { { 0, 2 }, { 0, 3 }, { 2, 3 } };
  for (auto pr : kPairs) {
    const double moved = frac_moved(draws[pr.first], draws[pr.second]);
    EXPECT_GT(moved, 0.9) << "transit stream: base_pair=(" << pr.first << "," << pr.second << ") only " << moved
                          << " of transit PCG draws differ — transit hi wiring not reaching the device stream.";
  }
}

// code-review round 1 Major#2 regression (mirrors the Metal-side
// RngObservabilityFacilitySmoke.MultiCiAttemptWindowsDoNotOverwrite test in
// test_metal_root_gen.cpp): two real crystal instances (ci=0/1) within ONE MS
// layer must write their gen-attempt-count windows into DISJOINT regions of
// the sibling buffer. Before this fix, TraceLayer's ci-loop passed the SAME
// static `lat_attempts_ci_start_` base to every ci's gen_root_kernel dispatch
// — with a non-zero base ci_start armed, the second ci's dispatch could
// silently clobber the first ci's already-written window (or, pre-capacity-
// fix, write past the [0, count) allocation). CUDA-device-only (skips on Mac /
// hosts without a CUDA device) — mirrors the hi_wire tests above.
TEST(RngObservabilityFacilitySmoke, MultiCiAttemptWindowsDoNotOverwrite) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }

  constexpr size_t kTotal = 16000;
  constexpr size_t kCiStartBase = 37u;

  auto scene = MakeRandomAxisScene(/*max_hits=*/1, /*final_prob=*/0.0f);
  // Off-pole Laplacian mean=80° (colatitude_center=10° > kPolarThresholdRad=0.5°) so
  // SelectLatPath routes to kLatPathGenericReject regardless of scrum-328.4's tight-
  // envelope path — the GenericReject rejection loop keeps `attempts` varying so a
  // trivial always-1 value would not distinguish "written" from "never-touched-but-
  // happens-to-read-as-1". Prior scrum-328.2 revision used mean=90° / b=5°, which
  // scrum-328.4 rerouted to LaplacianTightEnvelope with attempts≈1 (would silently
  // erode this test's discriminating power).
  scene.ms_[0].setting_[0].crystal_.axis_.latitude_dist = Distribution{ DistributionType::kLaplacian, 80.0f, 5.0f };
  scene.ms_[0].setting_[0].crystal_.axis_.azimuth_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };
  scene.ms_[0].setting_[0].crystal_proportion_ = 0.7f;

  ScatteringSetting ci1 = scene.ms_[0].setting_[0];
  ci1.crystal_.id_ = 1;
  ci1.crystal_proportion_ = 0.3f;
  scene.ms_[0].setting_.push_back(std::move(ci1));

  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  HostRayBatch host;
  host.count = kTotal;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  hooks.EnableGenAttemptCount(kTotal, kCiStartBase);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);

  std::vector<int> attempts;
  size_t n = hooks.ReadbackGenAttemptCount(attempts, kCiStartBase + kTotal);
  backend.EndSession();
  ASSERT_EQ(n, kCiStartBase + kTotal) << "readback returned fewer elements than allocated — capacity fix regressed.";

  for (size_t i = 0; i < kCiStartBase; i++) {
    ASSERT_EQ(attempts[i], 0) << "slot " << i << " before ci_start base was written — base offset not honored.";
  }

  size_t zero_count = 0;
  for (size_t i = kCiStartBase; i < kCiStartBase + kTotal; i++) {
    if (attempts[i] == 0) {
      zero_count++;
    }
  }
  EXPECT_EQ(zero_count, 0u)
      << zero_count << " of " << kTotal
      << " attempt-count slots in [ci_start, ci_start+total) were never written — multi-crystal-instance "
      << "windows are colliding instead of landing in disjoint per-ci slices.";
}

// scrum-328.3 Step 5 — CUDA-side mirror of the Metal Gaussian tight-envelope
// acceptance-rate smoke (RngObservabilityFacilitySmoke.NearPoleGaussianTightEnvelope
// in test_metal_root_gen.cpp:NearPoleAcceptanceRateMatchesDocAnchors's Gaussian
// σ=5 case). CUDA's gen_root_kernel calls into lm_pcg::sample_lat_lon_roll from
// the same pcg_shared.h that scrum-328.3 updated, so the CUDA path picks up the
// new Rayleigh accept step with zero .cu edits (source-mirror-only, per plan
// Step 5). This test is the runtime evidence that the source mirror actually
// takes effect on device — required on dev49, skipped on Mac (no CUDA device).
// Anchor mean(attempts) ≈ 1.002 mirrors the Metal-side Gaussian anchor and the
// doc/geometry/near-pole-area-measure-sampling.md §附录 Python MC prediction.
TEST(RngObservabilityFacilitySmoke, NearPoleGaussianTightEnvelopeAcceptanceRate) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }

  constexpr size_t kSmokeRayCount = 65536;

  auto scene = MakeRandomAxisScene(/*max_hits=*/1, /*final_prob=*/0.0f);
  scene.ms_[0].setting_[0].crystal_.axis_.latitude_dist = Distribution{ DistributionType::kGaussian, 90.0f, 5.0f };
  scene.ms_[0].setting_[0].crystal_.axis_.azimuth_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };
  scene.ms_[0].setting_[0].crystal_.axis_.roll_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };

  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  HostRayBatch host;
  host.count = kSmokeRayCount;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  hooks.EnableGenAttemptCount(kSmokeRayCount, /*ci_start=*/0u);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);

  std::vector<int> attempts;
  size_t n = hooks.ReadbackGenAttemptCount(attempts, kSmokeRayCount);
  backend.EndSession();
  ASSERT_EQ(n, kSmokeRayCount);

  long long sum = 0;
  int max_attempts = 0;
  size_t safety_valve_hits = 0;
  for (int a : attempts) {
    sum += a;
    if (a > max_attempts) {
      max_attempts = a;
    }
    if (a >= 1000) {  // pcg_shared.h kMaxRejectionAttempts
      safety_valve_hits++;
    }
  }
  const double mean_attempts = static_cast<double>(sum) / static_cast<double>(attempts.size());

  EXPECT_EQ(safety_valve_hits, 0u) << safety_valve_hits << " rays saturated kMaxRejectionAttempts (max=" << max_attempts
                                   << ") — mean(attempts) would be biased.";

  // Anchor: ~1.002 (doc §附录 Python MC ≈ 99.8% acceptance). ±5% band matches
  // the Metal-side smoke's tolerance.
  constexpr double kAnchor = 1.002;
  const double lo = kAnchor * 0.95;
  const double hi = kAnchor * 1.05;
  EXPECT_GE(mean_attempts, lo) << "CUDA Gaussian σ=5 near-pole mean(attempts)=" << mean_attempts << " below anchor±5% ["
                               << lo << ", " << hi << "] — tight-envelope Rayleigh path not active on device.";
  EXPECT_LE(mean_attempts, hi) << "CUDA Gaussian σ=5 near-pole mean(attempts)=" << mean_attempts << " above anchor±5% ["
                               << lo << ", " << hi
                               << "] — CUDA/Metal cross-backend anchor drift; investigate source-mirror parity.";
}

// scrum-328.4 Step 7 — CUDA-side mirror of the Metal Laplacian tight-envelope
// acceptance-rate smoke (Laplacian b=5 case in RngObservabilityFacilitySmoke
// .NearPoleAcceptanceRateMatchesDocAnchors, test_metal_root_gen.cpp). CUDA's
// gen_root_kernel calls into lm_pcg::sample_lat_lon_roll from the same
// pcg_shared.h that scrum-328.4 extended with the kLatPathLaplacianTightEnvelope
// branch, so the CUDA path picks up the Gamma(2,b)+sin(θ)/θ accept step with
// zero .cu edits (source-mirror-only). This test is the runtime evidence that
// the source mirror actually takes effect on device — required on dev49,
// skipped on Mac (no CUDA device). Anchor mean(attempts) ≈ 1.007 mirrors the
// Metal-side Laplacian anchor and the scrum-328.4 exp4 Python MC estimate 1.0075.
TEST(RngObservabilityFacilitySmoke, NearPoleLaplacianTightEnvelopeAcceptanceRate) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }

  constexpr size_t kSmokeRayCount = 65536;

  auto scene = MakeRandomAxisScene(/*max_hits=*/1, /*final_prob=*/0.0f);
  scene.ms_[0].setting_[0].crystal_.axis_.latitude_dist = Distribution{ DistributionType::kLaplacian, 90.0f, 5.0f };
  scene.ms_[0].setting_[0].crystal_.axis_.azimuth_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };
  scene.ms_[0].setting_[0].crystal_.axis_.roll_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };

  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  HostRayBatch host;
  host.count = kSmokeRayCount;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  hooks.EnableGenAttemptCount(kSmokeRayCount, /*ci_start=*/0u);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);

  std::vector<int> attempts;
  size_t n = hooks.ReadbackGenAttemptCount(attempts, kSmokeRayCount);
  backend.EndSession();
  ASSERT_EQ(n, kSmokeRayCount);

  long long sum = 0;
  int max_attempts = 0;
  size_t safety_valve_hits = 0;
  for (int a : attempts) {
    sum += a;
    if (a > max_attempts) {
      max_attempts = a;
    }
    if (a >= 1000) {  // pcg_shared.h kMaxRejectionAttempts
      safety_valve_hits++;
    }
  }
  const double mean_attempts = static_cast<double>(sum) / static_cast<double>(attempts.size());

  EXPECT_EQ(safety_valve_hits, 0u) << safety_valve_hits << " rays saturated kMaxRejectionAttempts (max=" << max_attempts
                                   << ") — mean(attempts) would be biased.";

  // Anchor: ~1.007 (scrum-328.4 exp4 Python MC ≈ 99.3% acceptance; Metal device-
  // measured 1.00745). ±5% band matches the Metal-side smoke's tolerance.
  constexpr double kAnchor = 1.007;
  const double lo = kAnchor * 0.95;
  const double hi = kAnchor * 1.05;
  EXPECT_GE(mean_attempts, lo) << "CUDA Laplacian b=5 near-pole mean(attempts)=" << mean_attempts
                               << " below anchor±5% [" << lo << ", " << hi
                               << "] — tight-envelope Laplacian path not active on device.";
  EXPECT_LE(mean_attempts, hi) << "CUDA Laplacian b=5 near-pole mean(attempts)=" << mean_attempts
                               << " above anchor±5% [" << lo << ", " << hi
                               << "] — CUDA/Metal cross-backend anchor drift; investigate source-mirror parity.";
}

// ---- Per-ray captured-sample white-box gate for the cf_geom entry sampler -----
//
// CUDA sibling of MetalRootGen.PerRayEntryPointGeometricConsistency. The CUDA
// backend builds the device entry-sampler triangle SoA from cf_geom_ on the host
// (detail::BuildEntrySubTris) instead of the crystal's triangle Mesh cache. This
// gate reads back the ACTUAL per-ray samples the gen_root / transit kernels wrote
// — direction (ReadbackGenDirs) + entry point & face (ReadbackRootEntryPoint) —
// and checks each captured (p, f) is geometrically consistent with the crystal:
// f valid, p on polygon f's plane (p·n_f + d_f ≈ 0), p inside the convex crystal
// (on face f's FACET), and f front-facing (n_f·d < 0). Physical ground truth is
// used rather than a same-seed host replay because the transit entry point
// depends on the continuation ray direction (a function of the full upstream
// trace), which a pure per-ray seed cannot reconstruct — see the Metal sibling's
// comment. The sampler MATH is the separate analytic gate in
// test_incidence_sampling_polygon_oracle.cpp.
namespace {
constexpr uint32_t kInvalidFaceU32Cuda = 0xffffffffu;

struct CudaEntryVerifyStats {
  size_t valid = 0;
  size_t drops = 0;
  size_t failures = 0;
};

CudaEntryVerifyStats VerifyCudaEntryPoints(const Crystal& crystal, const std::vector<float>& dirs,
                                           const std::vector<float>& points, const std::vector<uint32_t>& faces,
                                           size_t count, const char* label) {
  const size_t poly_cnt = crystal.PolygonFaceCount();
  const float* pn = crystal.GetPolygonFaceNormal();
  const float* pd = crystal.GetPolygonFaceDist();
  constexpr float kOnPlaneTol = 2e-3f;
  constexpr float kInsideTol = 5e-3f;
  constexpr float kFrontTol = 1e-2f;

  CudaEntryVerifyStats st;
  int reported = 0;
  for (size_t i = 0; i < count; i++) {
    const uint32_t f = faces[i];
    if (f == kInvalidFaceU32Cuda) {
      st.drops++;
      continue;
    }
    if (static_cast<size_t>(f) >= poly_cnt) {
      st.failures++;
      if (reported++ < 8) {
        ADD_FAILURE() << label << " ray " << i << ": face id " << f << " out of range [0," << poly_cnt << ")";
      }
      continue;
    }
    st.valid++;
    const float* d = dirs.data() + 3 * i;
    const float* p = points.data() + 3 * i;
    const float* nf = pn + 3 * f;
    const float on_plane = nf[0] * p[0] + nf[1] * p[1] + nf[2] * p[2] + pd[f];
    const float front = nf[0] * d[0] + nf[1] * d[1] + nf[2] * d[2];
    float max_halfspace = -1e30f;
    for (size_t k = 0; k < poly_cnt; k++) {
      const float* nk = pn + 3 * k;
      const float h = nk[0] * p[0] + nk[1] * p[1] + nk[2] * p[2] + pd[k];
      if (h > max_halfspace) {
        max_halfspace = h;
      }
    }
    const bool ok = std::abs(on_plane) < kOnPlaneTol && max_halfspace < kInsideTol && front < kFrontTol;
    if (!ok) {
      st.failures++;
      if (reported++ < 8) {
        ADD_FAILURE() << label << " ray " << i << " face=" << f << " on_plane=" << on_plane
                      << " max_halfspace=" << max_halfspace << " front(n·d)=" << front;
      }
    }
  }
  EXPECT_EQ(st.failures, 0u) << label << ": " << st.failures << " geometric-invariant violations";
  return st;
}
}  // namespace

TEST(CudaRootGen, PerRayEntryPointGeometricConsistency) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakeTwoLayerScene(/*max_hits=*/6);  // 2 MS layers, deterministic prism h=1.0
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  const Crystal gt = Crystal::CreatePrism(1.0f);  // same canonical cf_geom the pool holds

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  hooks.SetInitialRayBase(/*gen=*/0u, /*transit=*/0u, /*gate=*/0u);

  HostRayBatch host;
  host.count = kRayCount;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  // --- Layer 0: gen_root ---
  auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h0, nullptr);
  std::vector<float> gen_dirs;
  std::vector<float> gen_p;
  std::vector<uint32_t> gen_f;
  ASSERT_EQ(hooks.ReadbackGenDirs(gen_dirs, kRayCount), 3u * kRayCount);
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(gen_p, gen_f, kRayCount), kRayCount);
  CudaEntryVerifyStats gen_st = VerifyCudaEntryPoints(gt, gen_dirs, gen_p, gen_f, kRayCount, "gen");
  // A solid share, not "most": the projected-area acceptance keeps a ray with
  // probability A/(S/2), ~0.51 for this fixed axis and sun and exactly 1/2 on
  // average for the random-axis transit layer, so a majority bar would sit on
  // the expected value itself.
  EXPECT_GT(gen_st.valid, kRayCount / 4) << "gen: too few valid entry samples (drops=" << gen_st.drops << ")";

  // --- Layer 1: transit over the compacted continuation set [0, n_cont) ---
  const size_t n_cont = h0->ContinuationCount();
  ASSERT_GT(n_cont, 64u) << "too few continuation rays to exercise transit meaningfully";
  RecombineSpec rspec;
  rspec.shuffle = false;
  auto roots1 = backend.Recombine(std::move(h0), rspec);
  auto h1 = backend.TraceLayer(roots1);
  ASSERT_NE(h1, nullptr);
  std::vector<float> tr_dirs;
  std::vector<float> tr_p;
  std::vector<uint32_t> tr_f;
  ASSERT_EQ(hooks.ReadbackGenDirs(tr_dirs, n_cont), 3u * n_cont);
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(tr_p, tr_f, n_cont), n_cont);
  CudaEntryVerifyStats tr_st = VerifyCudaEntryPoints(gt, tr_dirs, tr_p, tr_f, n_cont, "transit");
  EXPECT_GT(tr_st.valid, n_cont / 4) << "transit: too few valid entry samples (drops=" << tr_st.drops << ")";

  backend.EndSession();
}


// ---- Projected-area entry weight, judged by the CPU oracle ---------------------
//
// CUDA sibling of MetalEntryWeight.* (test_metal_root_gen.cpp). The gen_root /
// transit kernels multiply each ray's weight by A/(S/2)
// (lm_pcg::entry_weight) and trace every ray. These cases read back what
// the DEVICE did — the crystal-local direction (ReadbackGenDirs), the entry
// face (ReadbackRootEntryPoint) and the root weight (ReadbackRootW, over the
// carried-in weight for transit) — and judge each ray's entry weight with the
// analytic oracle and comparator the CPU sampler is judged by
// (test/support/incidence_sampling_oracle.hpp). Direct parity with the CPU
// oracle, NOT the cross-backend parity battery, which compares backends with
// each other and so could not see a factor all three used to omit.
namespace {

constexpr size_t kAcceptRays = size_t{ 1 } << 17;
constexpr int kEntryPolarBins = 8;
constexpr double kAcceptKSigma = 5.0;
// Same device float tolerance as the Metal sibling.
constexpr double kEntryWeightAbsTol = 1e-4;

void SetUniformOrientation(ScatteringSetting& s) {
  s.crystal_.axis_.azimuth_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };
  s.crystal_.axis_.latitude_dist = Distribution{ DistributionType::kUniform, 90.0f, 360.0f };
  s.crystal_.axis_.roll_dist = Distribution{ DistributionType::kUniform, 0.0f, 360.0f };
}

double CheckCudaEntryWeights(const Crystal& crystal, const std::vector<float>& dirs, const std::vector<uint32_t>& faces,
                             const std::vector<double>& weight, size_t count, const char* label) {
  const auto oracle_faces = test_support::BuildPresentFaceGeom(crystal.CfGeom());
  std::vector<int> bin_of(count);
  std::vector<double> oracle_weight(count);
  std::vector<bool> entered(count);
  double sum_w = 0.0;
  for (size_t i = 0; i < count; i++) {
    const double d[3] = { dirs[3 * i + 0], dirs[3 * i + 1], dirs[3 * i + 2] };
    bin_of[i] = std::min(static_cast<int>(std::abs(d[2]) * kEntryPolarBins), kEntryPolarBins - 1);
    oracle_weight[i] = test_support::ComputeEntryWeight(oracle_faces, d);
    entered[i] = faces[i] != kInvalidFaceU32Cuda;
    sum_w += weight[i];
  }
  const auto v =
      test_support::CheckEntryWeights(bin_of, oracle_weight, weight, entered, kEntryPolarBins, kEntryWeightAbsTol);
  for (size_t k = 0; k < v.bins.size(); k++) {
    EXPECT_GT(v.bins[k].dealt, 0) << label << " polar band " << k << " received no rays";
  }
  EXPECT_EQ(v.entry_drops, 0) << label << ": rays with a positive entry weight were dropped";
  EXPECT_TRUE(v.pass) << label << " max|w-a|=" << v.max_abs_dev << " at ray " << v.worst_ray;
  return sum_w / static_cast<double>(count);
}

void ExpectCauchyHalf(double mean_weight, size_t n, const char* label) {
  EXPECT_NEAR(mean_weight, 0.5, kAcceptKSigma * std::sqrt(0.25 / static_cast<double>(n))) << label;
}

}  // namespace

TEST(CudaEntryWeight, GenEntryWeightsFollowCpuOracle) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  auto scene = MakePrismScene(/*max_hits=*/2);
  SetUniformOrientation(scene.ms_[0].setting_[0]);
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 20260924;

  HostRayBatch host;
  host.count = kAcceptRays;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);
  std::vector<float> dirs;
  std::vector<float> points;
  std::vector<uint32_t> faces;
  std::vector<float> root_w;
  ASSERT_EQ(hooks.ReadbackGenDirs(dirs, kAcceptRays), 3u * kAcceptRays);
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, kAcceptRays), kAcceptRays);
  ASSERT_EQ(hooks.ReadbackRootW(root_w, kAcceptRays), kAcceptRays);
  backend.EndSession();

  // One wavelength at weight 1 (spd_weight 1 in every pool slot) and one
  // proportional entry (correction 1): the root weight IS the entry weight.
  const std::vector<double> weight(root_w.begin(), root_w.end());
  const Crystal gt = Crystal::CreatePrism(1.0f);  // MakePrismScene's crystal
  const double mean_w = CheckCudaEntryWeights(gt, dirs, faces, weight, kAcceptRays, "gen");
  ExpectCauchyHalf(mean_w, kAcceptRays, "gen");
}

// Host-gen fallback (LUMICE_DISABLE_DEVICE_GEN): the roots come from the CPU
// InitRayFirstMs, whose InitRay_p_fid multiplies the entry weight in, and the
// fallback then writes each root's weight from the wl pool. That write must keep
// the entry weight rather than overwrite it — a fallback that dropped it would
// read 1 on every ray here.
TEST(CudaEntryWeight, HostGenEntryWeightsFollowCpuOracle) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "1");
  struct EnvGuard {
    ~EnvGuard() { test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN"); }
  } env_guard;

  auto scene = MakePrismScene(/*max_hits=*/2);
  SetUniformOrientation(scene.ms_[0].setting_[0]);
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 20260925;

  HostRayBatch host;
  host.count = kAcceptRays;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);
  std::vector<float> dirs;
  std::vector<uint32_t> faces;
  std::vector<float> root_w;
  ASSERT_EQ(hooks.ReadbackGenDirs(dirs, kAcceptRays), 3u * kAcceptRays);
  std::vector<float> points;
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, kAcceptRays), kAcceptRays);
  ASSERT_EQ(hooks.ReadbackRootW(root_w, kAcceptRays), kAcceptRays);
  backend.EndSession();

  // Unit spd weight and correction 1, as in the device-gen case.
  const std::vector<double> weight(root_w.begin(), root_w.end());
  const Crystal gt = Crystal::CreatePrism(1.0f);
  const double mean_w = CheckCudaEntryWeights(gt, dirs, faces, weight, kAcceptRays, "host-gen");
  ExpectCauchyHalf(mean_w, kAcceptRays, "host-gen");
}

TEST(CudaEntryWeight, TransitEntryWeightsFollowCpuOracle) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  // Layer 0 continues every exit (prob 1) into a uniformly oriented layer 1.
  auto scene = MakePrismScene(/*max_hits=*/4);
  scene.ms_[0].prob_ = 1.0f;
  MsInfo layer1 = scene.ms_[0];
  layer1.prob_ = 0.0f;
  SetUniformOrientation(layer1.setting_[0]);
  scene.ms_.push_back(std::move(layer1));
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 9241;

  HostRayBatch host;
  host.count = kAcceptRays;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h0, nullptr);
  const size_t n_cont = h0->ContinuationCount();
  ASSERT_GT(n_cont, kAcceptRays / 8) << "too few continuation rays to judge the transit kernel";
  RecombineSpec rspec;
  rspec.shuffle = false;
  auto roots1 = backend.Recombine(std::move(h0), rspec);
  auto h1 = backend.TraceLayer(roots1);
  ASSERT_NE(h1, nullptr);
  std::vector<float> dirs;
  std::vector<float> points;
  std::vector<uint32_t> faces;
  std::vector<float> root_w;
  std::vector<float> cont_w;
  ASSERT_EQ(hooks.ReadbackGenDirs(dirs, n_cont), 3u * n_cont);
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, n_cont), n_cont);
  ASSERT_EQ(hooks.ReadbackRootW(root_w, n_cont), n_cont);
  // Layer 1 reads layer 0's continuations from slot (1 - 1) & 1 = 0; with the
  // shuffle off, transit ray i is continuation i.
  ASSERT_EQ(hooks.ReadbackContW(0, cont_w, n_cont), n_cont);
  backend.EndSession();

  std::vector<double> weight(n_cont);
  size_t weightless = 0;
  for (size_t i = 0; i < n_cont; i++) {
    weightless += cont_w[i] > 0.0f ? 0u : 1u;
    weight[i] = cont_w[i] > 0.0f ? static_cast<double>(root_w[i]) / cont_w[i] : 0.0;
  }
  ASSERT_EQ(weightless, 0u) << "continuations carrying no weight";
  const Crystal gt = Crystal::CreatePrism(1.0f);
  const double mean_w = CheckCudaEntryWeights(gt, dirs, faces, weight, n_cont, "transit");
  ExpectCauchyHalf(mean_w, n_cont, "transit");
}

// K-shape pool: every shape's mean entry weight is 1/2 under uniform
// orientation (Cauchy), with no per-slot geometry needed; heights 0.2..3.0 make
// S differ ~3.6x across slots, so dividing by another slot's S would push the
// slots' means apart. See the Metal sibling for the full argument.
TEST(CudaEntryWeight, KShapePoolMeanWeightIsHalfOnEveryShape) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", "4096");
  struct EnvGuard {
    ~EnvGuard() { test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK"); }
  } env_guard;

  auto scene = MakePrismScene(/*max_hits=*/2);
  auto& setting = scene.ms_[0].setting_[0];
  SetUniformOrientation(setting);
  auto prism = std::get<PrismCrystalParam>(setting.crystal_.param_);
  prism.h_ = Distribution{ DistributionType::kUniform, 1.6f, 2.8f };
  setting.crystal_.param_ = prism;
  auto render = MakeFullViewRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 4096;
  spec.ray_num = kAcceptRays;  // sizes the K-shape pool (P_ci = ceil(ray_num / K))

  HostRayBatch host;
  host.count = kAcceptRays;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  CudaTraceBackend backend;
  backend.BeginSession(spec);
  CudaTraceBackendTestHooks hooks(backend);
  auto h = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);
  std::vector<float> points;
  std::vector<uint32_t> faces;
  std::vector<float> root_w;
  ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, kAcceptRays), kAcceptRays);
  ASSERT_EQ(hooks.ReadbackRootW(root_w, kAcceptRays), kAcceptRays);
  const auto table = hooks.ReadbackPoolShapeTable();
  const auto ray_shape = hooks.ReadbackRootPoolShape(kAcceptRays);
  backend.EndSession();

  ASSERT_GE(table.size(), 16u) << "pool too small to exercise per-shape S";
  ASSERT_EQ(ray_shape.size(), kAcceptRays);
  std::set<uint32_t> tri_offs;
  for (const auto& row : table) {
    tri_offs.insert(row[2]);
  }
  EXPECT_EQ(tri_offs.size(), table.size());

  std::vector<long long> dealt(table.size(), 0);
  std::vector<double> sum_w(table.size(), 0.0);
  size_t dropped = 0;
  for (size_t i = 0; i < kAcceptRays; i++) {
    size_t slot = table.size();
    for (size_t k = 0; k < table.size(); k++) {
      if (table[k][0] == ray_shape[i].first) {
        slot = k;
        break;
      }
    }
    if (slot == table.size()) {
      ADD_FAILURE() << "ray " << i << " published an unknown poly_off " << ray_shape[i].first;
      continue;
    }
    dealt[slot]++;
    dropped += faces[i] == kInvalidFaceU32Cuda ? 1u : 0u;
    sum_w[slot] += root_w[i];  // unit spd weight, correction 1 (see the gen case)
  }
  EXPECT_EQ(dropped, 0u) << "rays dropped at entry";
  for (size_t k = 0; k < table.size(); k++) {
    if (dealt[k] == 0) {
      ADD_FAILURE() << "slot " << k << " received no rays";
      continue;
    }
    const double n = static_cast<double>(dealt[k]);
    EXPECT_NEAR(sum_w[k] / n, 0.5, kAcceptKSigma * std::sqrt(0.25 / n))
        << "slot " << k << " (tri_cnt " << table[k][3] << "): mean entry weight " << sum_w[k] / n << " over "
        << dealt[k] << " rays";
  }
}

TEST(CudaFullFaceSunEntry, ReusedComplexChildValuesMatchFreshBackend) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  const auto check = [&](bool host_gen) {
    if (host_gen) {
      test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "1");
    } else {
      test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
    }
    auto scene = MakePrismScene(4);
    auto& setting = scene.ms_[0].setting_[0];
    setting.crystal_.axis_ = MakeRandomAxisScene(4, 0).ms_[0].setting_[0].crystal_.axis_;
    setting.filter_.id_ = 12;
    setting.filter_.action_ = FilterConfig::kFilterIn;
    setting.filter_.symmetry_ = FilterConfig::kSymNone;
    ComplexFilterParam complex;
    complex.filters_ = { { { 7, SimpleFilterParam{ RaypathFilterParam{ { 3, 5 } } } } } };
    setting.filter_.param_ = complex;
    auto colors = std::make_shared<RaypathColorConfig>();
    ColorClassConfig paths;
    for (const auto& path : { RaypathFilterParam{ { 3, 5 } }, RaypathFilterParam{ { 1, 4 } } }) {
      RaypathColorRef ref;
      ref.crystal_ = setting.crystal_.id_;
      ref.predicate_ = path;
      paths.match_.push_back(ref);
    }
    colors->classes_.push_back(paths);
    auto render = MakeFullViewRender();
    SessionSpec spec{};
    spec.scene = &scene;
    spec.renders = { &render };
    spec.raypath_color = colors;
    spec.wl = WlParam{ 550.f, 1.f };
    spec.seed = 81273;
    const auto crystal = Crystal::CreatePrism(1.f);
    const auto run = [&](CudaTraceBackend& backend, IdType expected_entry, uint64_t expected_mask) {
      backend.SetCaptureRayMask(true);
      backend.BeginSession(spec);
      CudaTraceBackendTestHooks hooks(backend);
      HostRayBatch batch{};
      batch.count = 131072;
      auto handle = backend.TraceLayer(RootRaySource::FromHost(batch));
      ASSERT_NE(handle, nullptr);
      std::vector<float> weights, points;
      std::vector<uint32_t> faces;
      ASSERT_EQ(hooks.ReadbackRootW(weights, batch.count), batch.count);
      ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, batch.count), batch.count);
      size_t positive = 0;
      for (size_t j = 0; j < batch.count; ++j) {
        if (weights[j] > 0) {
          ++positive;
          EXPECT_EQ(crystal.GetFn(static_cast<IdType>(faces[j])), expected_entry);
        }
      }
      EXPECT_GT(positive, 0u);
      std::vector<uint64_t> masks;
      std::vector<float> exit_weights;
      backend.ReadbackRayMask(masks, exit_weights);
      backend.EndSession();
      ASSERT_FALSE(masks.empty());
      EXPECT_EQ(masks.size(), exit_weights.size());
      for (auto mask : masks) {
        EXPECT_EQ(mask, expected_mask);
      }
    };
    CudaTraceBackend reused;
    run(reused, 3, 1);
    const nlohmann::json public_before = setting.filter_;
    std::get<ComplexFilterParam>(setting.filter_.param_).filters_[0][0].second = RaypathFilterParam{ { 1, 4 } };
    EXPECT_EQ(nlohmann::json(setting.filter_), public_before);
    run(reused, 1, 2);
    CudaTraceBackend fresh;
    run(fresh, 1, 2);
  };
  check(false);
  check(true);
  test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
}

TEST(CudaFullFaceSunEntry, SceneHitCapAndReusedGeometry) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  for (bool host : { false, true }) {
    if (host) {
      test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "1");
    } else {
      test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
    }
    auto scene = MakeRandomAxisScene(8, 0);

    auto render = MakeRenderConfig();
    SessionSpec spec{};
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.f, 1.f };
    spec.seed = 81723;
    CudaTraceBackend backend;
    CudaTraceBackendTestHooks hooks(backend);
    const auto crystal = Crystal::CreatePrism(1.f);
    // A scene-cap change must rebuild the same backend's derived entry areas.
    for (size_t cap : { 8u, 9u, 8u }) {
      for (size_t bound : { 8u, 7u }) {
        for (int form : { 0, 1, 2, 3, 4 }) {
          SCOPED_TRACE(form);
          scene.max_hits_ = cap;
          EntryExitFilterParam entry{};
          entry.entry_ = 1;
          entry.max_len_ = bound;
          auto& filter = scene.ms_[0].setting_[0].filter_;
          filter.action_ = FilterConfig::kFilterOut;
          filter.symmetry_ = FilterConfig::kSymB;
          filter.param_ = SimpleFilterParam{ entry };
          if (form == 1 || form == 2) {
            auto low = entry;
            low.max_len_ = 4;
            entry.min_len_ = form == 1 ? 5 : 6;
            ComplexFilterParam expression{};
            expression.filters_ = { { { 1, SimpleFilterParam{ low } } }, { { 2, SimpleFilterParam{ entry } } } };
            filter.param_ = expression;
          }
          if (form >= 3) {
            filter.symmetry_ = FilterConfig::kSymP | FilterConfig::kSymB;
            ComplexFilterParam expression{};
            for (IdType exit = 1; exit <= (form == 3 ? 3 : 2); ++exit) {
              auto ends = entry;
              ends.exit_ = exit;
              expression.filters_.push_back({ { exit, ends } });
            }
            filter.param_ = expression;
          }
          backend.BeginSession(spec);
          HostRayBatch batch{};
          batch.count = 8192;
          auto handle = backend.TraceLayer(RootRaySource::FromHost(batch));
          EXPECT_NE(handle, nullptr);
          std::vector<float> weights, points;
          std::vector<uint32_t> faces;
          EXPECT_EQ(hooks.ReadbackRootW(weights, batch.count), batch.count);
          EXPECT_EQ(hooks.ReadbackRootEntryPoint(points, faces, batch.count), batch.count);
          size_t basal = 0, positive = 0;
          for (size_t i = 0; i < std::min(weights.size(), faces.size()); ++i) {
            if (weights[i] > 0 && faces[i] != 0xffffffffu) {
              ++positive;
              if (crystal.GetFn(static_cast<IdType>(faces[i])) <= 2) {
                ++basal;
              }
            }
          }
          EXPECT_GT(positive, 0u);
          if (bound >= cap && form != 2 && form != 4) {
            EXPECT_EQ(basal, 0u);
          } else {
            EXPECT_GT(basal, 0u);
          }
          handle.reset();
          backend.EndSession();
        }
      }
    }
  }
  test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
}


TEST(CudaFullFaceSunEntry, CapacityBoundaryStockProposalAndContinuation) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  struct Snapshot {
    std::vector<float> weights, points, directions;
    std::vector<uint32_t> faces;
  };
  for (bool host : { false, true }) {
    if (host) {
      test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "1");
    } else {
      test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
    }
    for (size_t length : { 15u, 16u, 17u, 64u }) {
      auto scene = MakeTwoLayerScene(length);
      scene.max_hits_ = length;
      scene.light_source_.spectrum_ = std::vector<WlParam>{ { 550.f, 1.f } };
      scene.ms_[0].prob_ = 1.f;
      for (auto& layer : scene.ms_) {
        layer.setting_[0].crystal_.axis_ = MakeRandomAxisScene(4, 0).ms_[0].setting_[0].crystal_.axis_;
        layer.setting_[0].filter_.param_ = SimpleFilterParam{ NoneFilterParam{} };
      }
      auto render = MakeRenderConfig();
      SessionSpec spec{};
      spec.scene = &scene;
      spec.renders = { &render };
      spec.wl = WlParam{ 550.f, 1.f };
      spec.seed = 81273;
      for (size_t target : { 0u, 1u }) {
        const auto run = [&](const FilterConfig& filter) {
          scene.ms_[target].setting_[0].filter_ = filter;
          CudaTraceBackend backend;
          CudaTraceBackendTestHooks hooks(backend);
          RandomNumberGenerator::GetInstance().SetSeed(spec.seed);
          backend.BeginSession(spec);
          HostRayBatch batch{};
          // A single producer fixes continuation append order for exact replay.
          batch.count = target ? 1 : 1024;
          auto handle = backend.TraceLayer(RootRaySource::FromHost(batch));
          EXPECT_NE(handle, nullptr);
          size_t count = batch.count;
          if (target && handle) {
            count = handle->ContinuationCount();
            EXPECT_GT(count, 0u);
            RecombineSpec recombine{};
            auto roots = backend.Recombine(std::move(handle), recombine);
            handle = backend.TraceLayer(roots);
            EXPECT_NE(handle, nullptr);
          }
          Snapshot snapshot;
          EXPECT_EQ(hooks.ReadbackRootW(snapshot.weights, count), count);
          EXPECT_EQ(hooks.ReadbackRootEntryPoint(snapshot.points, snapshot.faces, count), count);
          EXPECT_EQ(hooks.ReadbackGenDirs(snapshot.directions, count), 3 * count);
          handle.reset();
          backend.EndSession();
          return snapshot;
        };
        FilterConfig stock{};
        stock.param_ = SimpleFilterParam{ NoneFilterParam{} };
        scene.ms_[0].setting_[0].filter_ = stock;
        scene.ms_[1].setting_[0].filter_ = stock;
        const auto expected = run(stock);
        for (uint8_t symmetry : { uint8_t(0), uint8_t(FilterConfig::kSymP), uint8_t(FilterConfig::kSymB) })
          for (int form : { 0, 1, 2, 3 })
            for (auto action : { FilterConfig::kFilterIn, FilterConfig::kFilterOut }) {
              SCOPED_TRACE(::testing::Message() << host << "/" << length << "/" << target << "/" << int(symmetry) << "/"
                                                << form << "/" << int(action));
              const auto actual = run(test::CapacityEntryFilter(length, symmetry, action, form));
              if (length > RaypathRecorder::kInlineCap || action == FilterConfig::kFilterOut) {
                // Exact positions, weights and directions prove the stock proposal and random slots.
                EXPECT_EQ(actual.weights, expected.weights);
                EXPECT_EQ(actual.points, expected.points);
                EXPECT_EQ(actual.directions, expected.directions);
                EXPECT_EQ(actual.faces, expected.faces);
              } else {
                EXPECT_NE(actual.points, expected.points);
                EXPECT_EQ(actual.directions, expected.directions);
              }
            }
      }
    }
  }
  test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
}

TEST(CudaFullFaceSunEntry, NativeHostAndContinuationRoots) {
  if (!CudaDeviceAvailable()) {
    GTEST_SKIP() << "No CUDA device available on this host; requires a CUDA-capable GPU.";
  }
  const auto check = [&](bool host_gen) {
    if (host_gen) {
      test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "1");
    } else {
      test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
    }
    auto scene = MakeTwoLayerScene(4);
    scene.light_source_.spectrum_ = std::vector<WlParam>{ { 550.f, 1.f } };
    for (auto& layer : scene.ms_) {
      auto& setting = layer.setting_[0];
      setting.crystal_.axis_ = MakeRandomAxisScene(4, 0).ms_[0].setting_[0].crystal_.axis_;
      RaypathFilterParam path{};
      path.raypath_ = { 3, 5 };
      setting.filter_.param_ = SimpleFilterParam{ path };
      setting.filter_.action_ = FilterConfig::kFilterIn;
      setting.filter_.symmetry_ = FilterConfig::kSymNone;
    }
    scene.ms_[0].prob_ = 1.f;
    auto render = MakeRenderConfig();
    SessionSpec spec{};
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.f, 1.f };
    spec.seed = 81273;
    CudaTraceBackend backend;
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks hooks(backend);
    HostRayBatch batch{};
    batch.count = 32768;
    auto roots = RootRaySource::FromHost(batch);
    auto handle = backend.TraceLayer(roots);
    ASSERT_NE(handle, nullptr);
    std::vector<float> weights, points;
    std::vector<uint32_t> faces;
    ASSERT_EQ(hooks.ReadbackRootW(weights, batch.count), batch.count);
    ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, batch.count), batch.count);
    size_t zero = 0, positive = 0;
    const auto crystal = Crystal::CreatePrism(1.f);
    std::vector<float> directions;
    ASSERT_EQ(hooks.ReadbackGenDirs(directions, batch.count), 3 * batch.count);
    const auto geometry = test_support::BuildPresentFaceGeom(crystal.CfGeom());
    const double half_surface = test_support::ComputeSurfaceArea(geometry) * .5;
    size_t admitted_face = 0;
    double admitted_area = 0;
    for (size_t face = 0; face < geometry.size(); ++face) {
      if (crystal.GetFn(static_cast<IdType>(face)) == 3) {
        admitted_face = face;
        for (const auto& triangle : geometry[face].tris) {
          admitted_area += triangle.area3d;
        }
      }
    }
    for (size_t i = 0; i < batch.count; ++i) {
      if (weights[i] == 0) {
        ++zero;
        EXPECT_EQ(faces[i], 0xffffffffu);
      } else {
        ++positive;
        EXPECT_EQ(crystal.GetFn(static_cast<IdType>(faces[i])), 3);
      }
      const auto& normal = geometry[admitted_face].tris.front().n;
      const double cosine =
          -(directions[3 * i] * normal[0] + directions[3 * i + 1] * normal[1] + directions[3 * i + 2] * normal[2]);
      const double expected = std::max(cosine, 0.) * admitted_area / half_surface;
      EXPECT_NEAR(weights[i], expected, 2e-6);
      EXPECT_TRUE(std::isfinite(weights[i]));
    }
    EXPECT_GT(zero, 0u);
    EXPECT_GT(positive, 0u);
    const size_t continuations = handle->ContinuationCount();
    EXPECT_GT(continuations, 0u);
    RecombineSpec recombine{};
    roots = backend.Recombine(std::move(handle), recombine);
    auto second = backend.TraceLayer(roots);
    ASSERT_NE(second, nullptr);
    ASSERT_EQ(hooks.ReadbackRootW(weights, continuations), continuations);
    ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, continuations), continuations);
    for (size_t i = 0; i < continuations; ++i) {
      if (weights[i] == 0) {
        EXPECT_EQ(faces[i], 0xffffffffu);
      } else {
        EXPECT_EQ(crystal.GetFn(static_cast<IdType>(faces[i])), 3);
      }
    }
    backend.EndSession();
    // The side union has more than half the total surface at this height.
    // Native and host-generated roots must retain physically valid weights >1.
    for (auto& layer : scene.ms_) {
      layer.setting_[0].filter_.symmetry_ = FilterConfig::kSymP;
    }
    auto side_colors = std::make_shared<RaypathColorConfig>();
    ColorClassConfig side_class;
    for (IdType label = 3; label <= 8; ++label) {
      RaypathColorRef ref;
      ref.layer_ = 1;
      ref.crystal_ = scene.ms_[1].setting_[0].crystal_.id_;
      ref.predicate_ = RaypathFilterParam{ { label, static_cast<IdType>(3 + (label - 3 + 2) % 6) } };
      side_class.match_.push_back(ref);
    }
    side_colors->classes_.push_back(side_class);
    spec.raypath_color = side_colors;
    backend.SetCaptureRayMask(true);
    backend.BeginSession(spec);
    roots = RootRaySource::FromHost(batch);
    auto side = backend.TraceLayer(roots);
    ASSERT_NE(side, nullptr);
    ASSERT_EQ(hooks.ReadbackRootW(weights, batch.count), batch.count);
    EXPECT_GT(*std::max_element(weights.begin(), weights.end()), 1.f);
    ASSERT_EQ(hooks.ReadbackRootEntryPoint(points, faces, batch.count), batch.count);
    std::set<IdType> seen_faces;
    for (size_t i = 0; i < batch.count; ++i) {
      if (weights[i] > 0) {
        const auto label = crystal.GetFn(static_cast<IdType>(faces[i]));
        EXPECT_GE(label, 3);
        seen_faces.insert(label);
      }
    }
    EXPECT_EQ(seen_faces.size(), 6u);
    EXPECT_GT(side->ContinuationCount(), 0u);
    roots = backend.Recombine(std::move(side), recombine);
    auto side_second = backend.TraceLayer(roots);
    ASSERT_NE(side_second, nullptr);
    // CUDA fuses final exits into XYZ; the component capture observes each
    // accepted path without relying on the deliberately empty DrainExits.
    std::vector<uint64_t> masks;
    std::vector<float> exit_weights;
    backend.ReadbackRayMask(masks, exit_weights);
    ASSERT_FALSE(masks.empty());
    EXPECT_EQ(masks.size(), exit_weights.size());
    EXPECT_TRUE(std::any_of(exit_weights.begin(), exit_weights.end(), [](float weight) { return weight > 0; }));
    uint64_t union_mask = 0;
    for (const auto mask : masks) {
      EXPECT_NE(mask, 0u);
      EXPECT_EQ(mask & (mask - 1), 0u);
      union_mask |= mask;
    }
    EXPECT_EQ(union_mask, 0x3fu);
    backend.EndSession();
    SessionSpec zero_spec = spec;
    zero_spec.wl.weight_ = 0.f;
    CudaTraceBackend zero_backend;
    CudaTraceBackendTestHooks zero_hooks(zero_backend);
    zero_backend.BeginSession(zero_spec);
    roots = RootRaySource::FromHost(batch);
    auto zero_handle = zero_backend.TraceLayer(roots);
    ASSERT_NE(zero_handle, nullptr);
    ASSERT_EQ(zero_hooks.ReadbackRootW(weights, batch.count), batch.count);
    EXPECT_EQ(*std::max_element(weights.begin(), weights.end()), 0.f);
    EXPECT_EQ(zero_handle->ContinuationCount(), 0u);
    zero_backend.EndSession();
  };
  check(false);
  check(true);
  test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
}


}  // namespace
}  // namespace lumice

#endif  // defined(LUMICE_CUDA_ENABLED)
