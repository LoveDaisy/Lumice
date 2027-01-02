#include "core/spectral_sampling.hpp"
// Metal backend tests. Compiled into unit_test on all platforms (the body is
// `#if defined(__APPLE__)`-guarded); on non-Apple the tests are absent. On
// Apple the tests may be skipped at runtime via LUMICE_SKIP_METAL_TESTS=1
// (covers CI runners with no Metal-capable GPU).

#include <gtest/gtest.h>

#if defined(__APPLE__)

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string_view>
#include <vector>

#include "config/raypath_color_config.hpp"
#include "config/render_config.hpp"
#include "core/backend/cpu_trace_backend.hpp"
#include "core/backend/metal_trace_backend.hpp"
#include "core/backend/metal_trace_backend_test_hooks.hpp"
#include "core/backend/trace_backend.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/device_filter_desc.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/lens_proj_build.hpp"  // NeedsFarXyzShadow
#include "core/shared/lamp_path_shared.h"
#include "core/trace_ops.hpp"
#include "lumice_trace_src_embed.h"
#include "metal_test_helpers.hpp"
#include "support/env_var.hpp"
#include "support/incidence_sampling_oracle.hpp"

namespace lumice {
namespace {

using metal_test::ChannelSum;
using metal_test::MakeMetalScene;
using metal_test::MakeMetalSceneRandomH;
using metal_test::MakeRectangularRender;
using metal_test::RelErr;
using metal_test::ShouldSkipMetalTests;

TEST(MetalTraceBackend, TraceBufferBindingsLeavePhysicalSceneHeadroom) {
  const std::string_view source{ kLumiceCombinedKernelSrc };
  const auto start = source.find("kernel void trace_layer_kernel(");
  ASSERT_NE(start, std::string_view::npos);
  const auto end = source.find("thread_position_in_grid", start);
  ASSERT_NE(end, std::string_view::npos);
  const auto signature = source.substr(start, end - start);
  size_t count = 0;
  for (size_t pos = signature.find("[[buffer("); pos != std::string_view::npos;
       pos = signature.find("[[buffer(", pos + 1)) {
    const auto slot = std::stoul(std::string{ signature.substr(pos + 9) });
    EXPECT_LT(slot, 20u);
    ++count;
  }
  EXPECT_LE(count, 20u);
  EXPECT_NE(signature.find("scene_ro_buf"), std::string_view::npos);
  EXPECT_NE(signature.find("test_capture_buf"), std::string_view::npos);
}

TEST(MetalTraceBackend, SingleExitAndFullPlacementRoutes) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  auto scene = MakeMetalScene(8, 1);
  LampParam lamp{};
  lamp.altitude_ = 12;
  lamp.distance_ = 20;
  lamp.radius_ = .15f;
  lamp.z_min_ = -1.6f;
  scene.light_source_.lamp_ = lamp;
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  scene.ms_[0].setting_[0].crystal_proportion_ = 7.25f;
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  auto render = MakeRectangularRender();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.seed = 8231;
  HostRayBatch roots{};
  roots.count = 65536;
  MetalTraceBackend backend;
  auto placements = [&]() {
    backend.BeginSession(spec);
    auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
    const auto stats = layer->GetLayerStats();
    EXPECT_GT(stats.exit_w_sum, 0);
    EXPECT_EQ(backend.GetLastBatchEmittedRayEquivalent(roots.count), roots.count);
    const auto tally = backend.GetLastBatchRayAllocationTally();
    if (spec.ray_alloc) {
      EXPECT_EQ(tally.at(0).at(0).rays, roots.count);
      EXPECT_GT(tally[0][0].sum_w2, 0);
      EXPECT_NEAR(tally[0][0].sum_w, stats.exit_w_sum, 1e-4 * stats.exit_w_sum);
    }
    EXPECT_EQ(tally.empty(), !spec.ray_alloc);
    backend.EndSession();
    return stats.exit_count;
  };
  // Count actual pre-projection placements. Reusing one backend exercises
  // dispatch transitions in both directions, including a capture override.
  for (float zenith : { 0.f, 90.f }) {
    axis.latitude_dist.center = zenith;
    const auto sampled = placements();
    EXPECT_GT(sampled, 0u);
    EXPECT_LE(sampled, 8 * roots.count);
    backend.SetCaptureRayMask(true);
    EXPECT_GT(placements(), 2 * sampled);
    backend.SetCaptureRayMask(false);
    scene.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
    RayAllocationSnapshot allocation;
    allocation.q = { { 1 } };
    spec.ray_alloc = &allocation;
    // The adaptive draw uses the same one-winner budget, with a fresh RNG range.
    const auto adaptive = placements();
    EXPECT_NEAR(adaptive, sampled, .1 * sampled);
    backend.SetCaptureRayMask(true);
    EXPECT_GT(placements(), 2 * sampled);
    backend.SetCaptureRayMask(false);
    scene.ray_allocation_ = SceneConfig::RayAllocationMode::kProportional;
    spec.ray_alloc = nullptr;
  }
}

TEST(MetalTraceBackend, OrdinaryLampWavelengthMassAndRootWeight) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  auto scene = MakeMetalScene(2, 1);
  LampParam lamp{};
  lamp.altitude_ = 12;
  lamp.distance_ = 20;
  scene.light_source_.lamp_ = lamp;
  auto& entries = scene.ms_[0].setting_;
  auto& axis = entries.front().crystal_.axis_;
  axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
  axis.roll_dist = axis.azimuth_dist;
  axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.seed = 3719;
  spec.wl = WlParam{ 555, 3 };
  MetalTraceBackend backend;
  MetalTraceBackendTestHooks hooks(backend);
  const auto crystal = Crystal::CreatePrism(1);
  const auto faces = test_support::BuildPresentFaceGeom(crystal.CfGeom());
  const uint32_t size = backend.WlPoolSize();
  constexpr uint32_t kTickets = 1u << 24;
  uint32_t base = 0;
  auto check = [&](bool guided) {
    // Only the last population remains in the device root buffers.
    const uint32_t count = 512 * size;
    HostRayBatch host{};
    host.count = count * entries.size();
    backend.BeginSession(spec);
    auto layer = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(layer, nullptr);
    ASSERT_EQ(hooks.RootLiteralCount(), 0u);
    std::vector<uint32_t> slots;
    std::vector<float> weights, dirs;
    ASSERT_EQ(hooks.ReadbackRootWlIdx(slots, count), count);
    ASSERT_EQ(hooks.ReadbackRootW(weights, count), count);
    ASSERT_EQ(hooks.ReadbackGenDirs(dirs, count), 3 * count);
    EXPECT_EQ(backend.GetLastBatchEmittedRayEquivalent(host.count), host.count);
    backend.EndSession();
    base += host.count;

    const auto* ill = std::get_if<IlluminantType>(&scene.light_source_.spectrum_);
    std::vector<WlEntry> pool;
    ComputeWlPool(crystal, ill != nullptr, ill ? *ill : IlluminantType::kE, spec.wl.wl_, spec.wl.weight_, size, pool);
    const auto cdf = spectral::WavelengthCdf(pool, kTickets);
    // Independently check the individual slot masses. Rounding two endpoints
    // costs at most one ticket. Do not replay the production binary search.
    std::vector<double> power;
    double total = 0;
    for (const auto& e : pool) {
      const double x = double(e.spd_weight) * e.cmf_x;
      const double y = double(e.spd_weight) * e.cmf_y;
      const double z = double(e.spd_weight) * e.cmf_z;
      power.push_back(std::sqrt(x * x + y * y + z * z));
      total += power.back();
    }
    ASSERT_GT(total, 0);
    for (uint32_t i = 0; i < size; ++i) {
      EXPECT_GT(cdf[i + 1], cdf[i]);
      EXPECT_NEAR(cdf[i + 1] - cdf[i], kTickets * (1.0 / size + 15 * power[i] / total) / 16, 1.0);
    }
    std::vector<bool> seen(size);
    uint32_t invalid = 0;
    double worst = 0;
    for (uint32_t i = 0; i < count; ++i) {
      auto stream = lm_pcg::BuildWlStream(spec.seed, base - count + i);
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

  // Reuse the backend and pool size across spectrum and route changes.
  scene.light_source_.spectrum_ = IlluminantType::kD65;
  check(true);
  scene.light_source_.spectrum_ = IlluminantType::kA;
  check(true);
  scene.light_source_.spectrum_ = std::vector<WlParam>{ spec.wl };
  check(false);
  scene.light_source_.spectrum_ = IlluminantType::kE;
  check(true);
  // Equal ray counts for physical shares 1:3. Swap the basal filter across
  // the two entries to check both directions of a within-batch transition.
  scene.ray_allocation_ = SceneConfig::RayAllocationMode::kAdaptive;
  RayAllocationSnapshot allocation;
  allocation.q = { { .5f, .5f } };
  spec.ray_alloc = &allocation;
  entries.push_back(entries.front());
  entries.back().crystal_proportion_ = 3;
  entries.front().filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 1, 3 } } };
  check(true);
  std::swap(entries.front().filter_, entries.back().filter_);
  check(false);
}

TEST(MetalTraceBackend, DirectedLampEntryAndMonochromaticFlux) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  auto scene = MakeMetalScene(8, 1);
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
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 555, 1 };
  spec.seed = 1387;
  HostRayBatch host{};
  host.count = 131072;
  MetalTraceBackend backend;
  backend.BeginSession(spec);
  auto layer = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(layer, nullptr);
  std::vector<uint32_t> faces;
  MetalTraceBackendTestHooks hooks(backend);
  ASSERT_EQ(hooks.ReadbackRootTf(faces, host.count), host.count);
  const auto crystal = Crystal::CreatePrism(1);
  EXPECT_EQ(hooks.RootLiteralCount(), 24u);
  size_t side_entries = 0;
  for (auto face : faces) {
    if (face == 0xffffffffu) {
      continue;
    }
    if (face >= 8 || crystal.GetFn(static_cast<IdType>(face)) < 3) {
      ADD_FAILURE() << "invalid decoded side entry " << face;
    } else {
      ++side_entries;
    }
  }
  EXPECT_GT(side_entries, 0u);
  std::vector<float> xyz(render.resolution_[0] * render.resolution_[1] * 3);
  XyzImageData img{ xyz.data(), render.resolution_[0], render.resolution_[1] };
  backend.ReadbackImage(img);
  backend.EndSession();
  // Reproduce with test/support/lamp_31582_oracle.py.
  // Independent volume-ball integration (8 x 400k, SE 0.16%) with closed-form
  // finite-face cuts and distances solved in the incident/exit plane. Allow
  // 15% for this small GPU sample; losing a mirror or doubling it must fail.
  constexpr double kY = 3.2563e-10;
  EXPECT_NEAR(ChannelSum(xyz, 1) / host.count, kY, .15 * kY);

  // Switch a live backend from the replicated monochromatic pool to a
  // standard illuminant. Replay the shared proposal on the host to check
  // the actual shader bindings, CDF refresh and weight before tracing.
  scene.light_source_.spectrum_ = IlluminantType::kA;
  backend.BeginSession(spec);
  auto standard = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(standard, nullptr);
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
    lm_pcg::PcgStream stream{ static_cast<uint32_t>(spec.seed), index, 0 };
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
  // Allow float contraction in the narrow Snell and entry bands.
  EXPECT_GT(mass, 0);
  EXPECT_LT(error, .005 * mass);
  scene.light_source_.spectrum_ = std::vector<WlParam>{ spec.wl };

  // Reuse the same backend across both kinds of ordinary positive filter
  // and a return to directed sampling. Basal entries must survive readback.
  const auto directed_filter = setting.filter_.param_;
  auto rerun = [&](const FilterParam& filter, uint32_t literals) {
    setting.filter_.param_ = filter;
    backend.BeginSession(spec);
    auto next = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(next, nullptr);
    EXPECT_EQ(hooks.RootLiteralCount(), literals);
    ASSERT_EQ(hooks.ReadbackRootTf(faces, host.count), host.count);
    if (!literals) {
      EXPECT_TRUE(std::any_of(faces.begin(), faces.end(), [&](uint32_t face) {
        return face < 8 && crystal.GetFn(static_cast<IdType>(face)) <= 2;
      }));
    }
    backend.ReadbackImage(img);
    EXPECT_GT(ChannelSum(xyz, 1), 0);
    backend.EndSession();
    EXPECT_EQ(hooks.RootLiteralCount(), 0u);
  };
  SimpleFilterParam basal = RaypathFilterParam{ { 1, 3 } };
  rerun(basal, 0);
  ComplexFilterParam either;
  either.filters_ = { { { 1, basal } }, { { 1, basal } } };
  rerun(either, 0);
  rerun(directed_filter, 24);
}

// =============================================================================
// Test E — single-layer parity: CPU vs Metal with identical SessionSpec and
// seed must produce XYZ images whose per-channel sums agree within the
// sampling spread of the projected-area entry weight (derivation at the
// assertion).
// =============================================================================
TEST(MetalTraceBackend, SingleLayerXyzMatchesCpu) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalScene(/*max_hits=*/8, /*ms_layers=*/1);
  auto render = MakeRectangularRender();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  // Sized for the sampling bound below, not for the ULP floor: see there.
  constexpr size_t kRayCount = size_t{ 1 } << 18;
  HostRayBatch host;
  host.count = kRayCount;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  std::vector<float> xyz_cpu(render.resolution_[0] * render.resolution_[1] * 3, 0.0f);
  {
    CpuTraceBackend cpu;
    cpu.BeginSession(spec);
    auto h = cpu.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h, nullptr);
    XyzImageData img{ xyz_cpu.data(), render.resolution_[0], render.resolution_[1] };
    cpu.ReadbackImage(img);
    cpu.EndSession();
  }

  std::vector<float> xyz_metal(render.resolution_[0] * render.resolution_[1] * 3, 0.0f);
  {
    MetalTraceBackend metal;
    metal.BeginSession(spec);
    auto h = metal.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h, nullptr);
    XyzImageData img{ xyz_metal.data(), render.resolution_[0], render.resolution_[1] };
    metal.ReadbackImage(img);
    metal.EndSession();
  }

  // Sanity: both images must contain finite values, with positive total weight.
  double cpu_total = 0.0;
  double metal_total = 0.0;
  for (size_t i = 0; i < xyz_cpu.size(); i++) {
    ASSERT_TRUE(std::isfinite(xyz_cpu[i]));
    ASSERT_TRUE(std::isfinite(xyz_metal[i]));
    cpu_total += static_cast<double>(xyz_cpu[i]);
    metal_total += static_cast<double>(xyz_metal[i]);
  }
  EXPECT_GT(cpu_total, 0.0);
  EXPECT_GT(metal_total, 0.0);

  // Per-channel sum comparison. The two backends do NOT trace the same root
  // rays: `FromHost` with a null crystal lets each generate its own (CPU via
  // InitRayFirstMs on the host RNG, Metal via gen_root_kernel on PCG). What
  // makes the sums comparable is energy accounting, not ray identity — on this
  // full-sky rectangular render every exit lands, so each backend's total is
  // Σ (per-ray entry weight) minus the max_hits tail.
  //
  // The projected-area entry weight a = A/(S/2) depends on each ray's own
  // direction, and the two backends draw different directions, so the totals
  // carry sampling noise the old 5e-4 bound (a GPU-vs-CPU ULP/atomic-order
  // floor) cannot absorb. Under the default uniform orientation a averages
  // exactly 1/2 (Cauchy: mean projected area S/4) and, being in [0, 1], has
  // Var(a) <= 1/4, so each total's relative SD is at most 1/sqrt(N) and their
  // difference's sqrt(2/N); 5 of those at N = 2^18 is 1.4%. A backend that
  // skipped the entry weight lands ~2x off, one that got A or S wrong shifts
  // the mean by far more than 1.4% — the formula itself is pinned per ray by
  // DeviceSamplingPolygonOracle and the Metal entry-weight oracle tests.
  const double rel_tol = 5.0 * std::sqrt(2.0 / static_cast<double>(kRayCount));
  for (int c = 0; c < 3; c++) {
    double scpu = ChannelSum(xyz_cpu, c);
    double smetal = ChannelSum(xyz_metal, c);
    double rel = RelErr(scpu, smetal);
    EXPECT_LT(rel, rel_tol) << "channel=" << c << " cpu=" << scpu << " metal=" << smetal;
  }
}

// =============================================================================
// Test F — two-layer MS end-to-end: BeginSession → TraceLayer (append) →
// Recombine → TraceLayer (accumulate) → ReadbackImage. Verifies the
// device-resident continuation path runs without UB and produces a finite,
// non-zero XYZ image. Strict CPU-vs-Metal parity for MS chains is deferred
// to scrum sub-task 4's parity harness.
// =============================================================================
TEST(MetalTraceBackend, TwoLayerEndToEnd) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalScene(/*max_hits=*/6, /*ms_layers=*/2);
  auto render = MakeRectangularRender();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 7;

  MetalTraceBackend backend;
  backend.BeginSession(spec);

  HostRayBatch host;
  host.count = 2048;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h0, nullptr);
  size_t cont0 = h0->ContinuationCount();
  EXPECT_GT(cont0, 0u);

  RecombineSpec rspec;
  rspec.shuffle = false;  // v1 Metal backend does not implement device shuffle.
  auto roots1 = backend.Recombine(std::move(h0), rspec);
  ASSERT_TRUE(roots1.is_device);
  EXPECT_EQ(roots1.device.count, cont0);

  auto h1 = backend.TraceLayer(roots1);
  ASSERT_NE(h1, nullptr);
  EXPECT_EQ(h1->ContinuationCount(), 0u);  // last layer: no append.

  std::vector<float> xyz(render.resolution_[0] * render.resolution_[1] * 3, 0.0f);
  XyzImageData img{ xyz.data(), render.resolution_[0], render.resolution_[1] };
  backend.ReadbackImage(img);

  double sum = 0.0;
  for (float v : xyz) {
    sum += static_cast<double>(v);
    ASSERT_TRUE(std::isfinite(v));
  }
  EXPECT_GT(sum, 0.0);

  backend.EndSession();
}

// =============================================================================
// scrum-267 task-fused-emit-gate Step 9 / code-review-01 M2:
// trace_layer_kernel production-PSO occupancy regression guard.
//
// The device emit gate added ~64B of thread-local scratch (`uchar
// path_local[kDevRecCap]`) plus the DeviceFilterCheck call graph (6 sub-
// matcher inlines) into trace_layer_kernel — register pressure increased
// materially. Plan §9 set `maxThreadsPerThreadgroup ≥ 1024` as the wavefront-
// stay-fused ACCEPTANCE BAR; plan R1 names option B (split filter gate into
// independent dispatch) as the response when occupancy drops.
//
// Occupancy history (Apple M-series): plan baseline 1024 → 704 at M5 (267.2
// fused emit gate: path_local scratch + DeviceFilterCheck inlines) → 640 after
// scrum-268.8 DR-3 (per-ray wavelength added wl_pool reads + per-ray wl_idx /
// cmf registers to trace_layer_kernel).
//
// ⭐ R1 RULING (scrum-268.6, 2026-06-16): the occupancy drop is BENIGN. The
// single-engine + backend-aware large-dispatch (32768) throughput on the heavy
// multi-MS + filter scenes is ~8-10x legacy N-worker (measured via
// test_metal_throughput, the now-active D1 gate; setup-excluded re-measure
// 2026-06-19, task-fix-throughput-bench-honesty — the earlier "3.5–5.4x" was the
// setup-inflated `Lumice benchmark` reading). The GPU is saturated at large
// dispatch, so the lower per-threadgroup occupancy does NOT cost throughput.
// → plan R1 option B (split the filter gate into its own wavefront dispatch to
// recover occupancy) is NOT invoked. 640 is the accepted production baseline;
// the active throughput gate (ratio ≥ 1.0) is the primary guard now, this
// occupancy guard is the secondary early-warning for further kernel bloat.
//
// The ≥ 640 assertion holds at the exact DR-3 baseline (zero margin); a further
// drop fires it as a signal to re-measure throughput and reconsider R1 option B
// (do NOT just lower the threshold — re-rule against the throughput gate).
// =============================================================================
TEST(MetalTraceBackend, TraceLayerKernelOccupancy) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalScene(/*max_hits=*/8, /*ms_layers=*/1);
  auto render = MakeRectangularRender();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  MetalTraceBackend backend;
  backend.BeginSession(spec);  // builds the trace PSO via Impl::RebuildPSO.
  size_t max_threads = backend.TraceLayerKernelMaxThreadsForTest();
  backend.EndSession();

  std::fprintf(stderr,
               "[occupancy] trace_layer_kernel maxTotalThreadsPerThreadgroup=%zu "
               "(1024 plan → 704 @M5 → 640 @DR-3 baseline → 576 @358.1 raypath-color "
               "pass → 512 @multi-renderer exit loop → 448 @dual-fisheye fold-boundary "
               "int clamp, each ruled benign after throughput "
               "re-measure; R1 ruled benign @268.6)\n",
               max_threads);
  // task-358.1 (metal-color-parity) 640→576: the Step 2/4 MSL emit-gate additions
  // (Design-2 color pass + per-color-class atomic Y-lane accumulator) raise the
  // trace kernel's register pressure, dropping maxTotalThreadsPerThreadgroup from
  // the 268.8 DR-3 baseline of 640 to 576. Re-measured on 2026-07-13 against
  // Metal's throughput battery (test_metal_throughput.py, 3 samples each,
  // single-sample thermal CoV ~25% per the test docstring):
  //   ms_multi_crystal_complex_filter: 7.86 / 8.38 / 174.81x (1st sample
  //     outlier; steady-state ~8.1x, matches pre-358.1 8.14x baseline)
  //   ms_multi_crystal_filtered_bd:    8.03 / 8.29 / 8.64x (steady ~8.3x,
  //     vs pre-358.1 10.09x — within single-sample CoV, no material drop)
  // Both configs pass D1 gate (ratio ≥ 1.0) and sanity floor (ratio ≥ 3.0)
  // on every sample. The occupancy drop does NOT translate into a material
  // throughput regression on Metal (ALU-bound trace kernel, occupancy is a
  // non-binding constraint per explore-306.1). Precedent: 1024→704→640 each
  // cleared the same "re-measure, rule benign, relax guard" path. See
  // progress.md RESUME §3.
  // Multi-renderer device-fused seam 576→512: the exit tails now loop over the
  // session's renderers (AccumRendererPlanes, runtime trip count) instead of
  // projecting into one hard-wired plane. The loop alone costs the quantum — a
  // probe build with the loop body kept but the `for` collapsed to r=0 reads 576
  // again. Re-measured 2026-09-16 on the same box, base vs loop vs that probe,
  // three arms interleaved with alternating order, 7 drain-aligned samples each
  // (scene.ray_num="infinite", Metal single-renderer):
  //   ms_multi_crystal_filtered_bd:    base 27.32M  loop 26.93M (0.986)  probe 26.00M (0.952)
  //   ms_multi_crystal_complex_filter: base 24.70M  loop 24.95M (1.010)  probe 24.81M (1.005)
  // Per-arm CoV 0.03-0.15, so all three are one distribution: the occupancy drop
  // does not translate into a throughput change (ALU-bound kernel, occupancy is a
  // non-binding constraint, as the R1 ruling above found). Same "re-measure, rule benign,
  // relax guard" path as 1024→704→640→576.
  // Dual-fisheye fold-boundary int clamp 512→448: ProjectExitToPixel's dual
  // branch now clamps its post-floor integer pixels into the canvas (two
  // LM_MIN/LM_MAX pairs per hit), which costs one more occupancy quantum.
  // Re-measured 2026-10-10 on the same box, pre- vs post-clamp arm, the
  // committed battery (test_metal_throughput.py) run 3x per arm around the
  // rebuild, Metal multi rays/s:
  //   ms_multi_crystal_complex_filter: base 11.1/22.2/18.0M  clamp 10.9/22.4/20.5M
  //   ms_multi_crystal_filtered_bd:    base 15.2/22.2/14.8M  clamp 17.8/20.7/24.8M
  // The two arms' samples span the same range (both arms cross ~11-24M), all
  // 12 samples pass the D1 gate and the sanity floor (min ratio 2.32), and the
  // medians moved UP (complex 18.0→20.5M, bd 15.2→20.7M) — within the battery's
  // single-sample thermal spread, no throughput change. Same "re-measure, rule
  // benign, relax guard" path as 1024→704→640→576→512.
  EXPECT_GE(max_threads, static_cast<size_t>(448))
      << "trace_layer_kernel occupancy regressed below the 448 dual-fold-clamp baseline "
         "(1024 plan → 704 @M5 → 640 @DR-3 → 576 @358.1 → 512 @multi-renderer → "
         "448 @dual-fisheye fold-boundary int clamp) — "
         "re-measure multi-MS+filter throughput vs the active D1 gate and reconsider "
         "plan R1 option B (split filter gate into independent dispatch); see "
         "doc/backends/gpu-single-engine-implementation.md for context.";
}

// =============================================================================
// K-shape geometry pool: the counter reports the CROSS-LAYER sum of STOCHASTIC
// crystal-geometry draws this batch made (Σ layers Σ ci over the drawing cis),
// not the pool shapes it uploaded. At the default knob LUMICE_GPU_GEOM_CLOCK=0,
// P_ci collapses to 1 per ci, so a stochastic scene reports Σ layers Σ ci 1 =
// the cross-layer setting count on EVERY batch, while a deterministic scene
// reports 0 on every batch. (Metal rebuilds `pool_crystals_` every batch
// regardless; re-deriving a deterministic shape consumes no draw, and that
// population is reported as a config constant elsewhere.)
// =============================================================================
TEST(MetalTraceBackend, CountsStochasticCrystalDrawsAcrossLayers) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  // Single-MS single-crystal, STOCHASTIC → 1 layer × 1 ci × P_ci=1 = 1 per batch.
  {
    auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
    auto render = MakeRectangularRender();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 11;

    MetalTraceBackend backend;
    backend.BeginSession(spec);
    HostRayBatch host;
    host.count = 512;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    backend.TraceLayer(RootRaySource::FromHost(host));

    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u);
    backend.EndSession();

    // Second batch, same instance + same scene: a stochastic param really does
    // draw a different shape, so the count repeats rather than dropping to 0.
    backend.BeginSession(spec);
    backend.TraceLayer(RootRaySource::FromHost(host));
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 1u)
        << "Stochastic scene: every batch draws anew, so the count repeats";
    backend.EndSession();
  }

  // The deterministic twin of the block above: same structure, fixed shape →
  // Metal still rebuilds and re-uploads the pool every batch, and every batch
  // reports 0 because none of those rebuilds drew anything.
  {
    auto scene = MakeMetalScene(/*max_hits=*/4, /*ms_layers=*/1);
    auto render = MakeRectangularRender();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 11;

    MetalTraceBackend backend;
    backend.BeginSession(spec);
    HostRayBatch host;
    host.count = 512;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    backend.TraceLayer(RootRaySource::FromHost(host));
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 0u)
        << "Deterministic scene: a pool rebuild is not a sampling event";
    backend.EndSession();
  }

  // Multi-MS: layer 0 has 1 crystal setting, layer 1 has 3, and exactly ONE of
  // the three is stochastic. At the default knob (P_ci=1 per ci) the batch-wide
  // sum is 1 (layer 0) + 1 (the one drawing ci in layer 1) = 2 — cross-layer,
  // which is the exact opposite of the pre-K-pool semantic that returned only
  // the final layer's setting count, and per-ci, so a deterministic sibling in a
  // partly-stochastic layer is not dragged into the per-batch sum.
  {
    auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/2);
    auto& final_ms = scene.ms_.back();
    ScatteringSetting extra1 = final_ms.setting_.front();
    ScatteringSetting extra2 = final_ms.setting_.front();
    final_ms.setting_.front().crystal_proportion_ = 0.4f;
    extra1.crystal_.id_ = 100;
    extra1.crystal_proportion_ = 0.3f;
    extra2.crystal_.id_ = 101;
    extra2.crystal_proportion_ = 0.3f;
    // MakeMetalSceneRandomH made all three stochastic; pin two of them back to a
    // fixed shape so this scene exercises the mixed case.
    extra1.crystal_.param_ =
        MakeMetalScene(/*max_hits=*/4, /*ms_layers=*/1).ms_.front().setting_.front().crystal_.param_;
    extra2.crystal_.param_ = extra1.crystal_.param_;
    final_ms.setting_.push_back(std::move(extra1));
    final_ms.setting_.push_back(std::move(extra2));
    ASSERT_EQ(final_ms.setting_.size(), 3u);
    ASSERT_EQ(scene.ms_.front().setting_.size(), 1u);

    auto render = MakeRectangularRender();
    SessionSpec spec;
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = WlParam{ 550.0f, 1.0f };
    spec.seed = 13;

    MetalTraceBackend backend;
    backend.BeginSession(spec);
    HostRayBatch host;
    host.count = 1024;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;

    auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h0, nullptr);
    RecombineSpec rspec;
    rspec.shuffle = false;
    auto roots1 = backend.Recombine(std::move(h0), rspec);
    backend.TraceLayer(roots1);

    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 2u)
        << "Cross-layer stochastic-draw sum at K=0: 1 (layer 0) + 1 (the single "
           "stochastic ci of layer 1's three). Pre-K-pool semantic was "
           "final-layer settings only (3), and a per-scene rather than per-ci "
           "predicate would give 4.";
    backend.EndSession();

    // Second batch over the same two layers: the stochastic cis draw again, the
    // deterministic ones still do not.
    backend.BeginSession(spec);
    auto h0b = backend.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h0b, nullptr);
    auto roots1b = backend.Recombine(std::move(h0b), rspec);
    backend.TraceLayer(roots1b);
    EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 2u)
        << "Same two stochastic cis draw again on the next batch";
    backend.EndSession();
  }
}

// =============================================================================
// The host-injected crystal path is not a sampling event: when the caller
// supplies the Crystal (golden-ray hook), ResolveLayerCrystalForCi collapses the
// pool to that one shape and consumes no rng draw, so nothing was sampled and
// the counter must stay 0. Asserted explicitly — the pre-existing tests on this
// path only checked that it runs.
// =============================================================================
TEST(MetalTraceBackend, HostInjectedCrystalIsNotANewSample) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  // Stochastic scene on purpose: with a deterministic one the assertion below
  // would hold for the wrong reason (0 because nothing is ever counted), leaving
  // the injected-crystal branch unprobed.
  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 17;

  RandomNumberGenerator local_rng(0);
  local_rng.SetSeed(spec.seed);
  Crystal crystal = MakeCrystal(local_rng, scene.ms_[0].setting_[0].crystal_.param_);

  HostRayBatch host;
  host.count = 512;
  host.crystal = &crystal;
  host.crystal_id = 0;
  host.refractive_index = crystal.GetRefractiveIndex(spec.wl.wl_);

  // A non-zero result here could only come from counting the injected crystal:
  // the scene's own params WOULD count if they were drawn.
  MetalTraceBackend backend;
  backend.BeginSession(spec);
  backend.TraceLayer(RootRaySource::FromHost(host));
  EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 0u)
      << "Host-supplied crystal consumes no MakeCrystal draw, so it is not a sample";
  backend.EndSession();
}

// =============================================================================
// task-metal-gui-commit-backpressure O2 AC1: two independently-constructed
// MetalTraceBackend instances must observe the same underlying MTLDevice /
// trace_layer_kernel MTLComputePipelineState pointers. This is the direct
// whitebox proof that PSO/library/device construction was hoisted to a process-
// level cache (per-Run rebuilds were the ~150ms cost that starved Metal slider
// drag under the 70ms commit clock). Pointer identity — not throughput — is
// the mechanism-level claim; throughput noise would let a broken cache pass
// this test even if it silently rebuilt.
// =============================================================================
TEST(MetalTraceBackend, DeviceAndPsoSharedAcrossInstances) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalScene(/*max_hits=*/8, /*ms_layers=*/1);
  auto render = MakeRectangularRender();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 7;

  HostRayBatch host;
  host.count = 256;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  const void* dev0 = nullptr;
  const void* pso0 = nullptr;
  {
    MetalTraceBackend backend_a;
    backend_a.BeginSession(spec);
    auto h = backend_a.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h, nullptr);
    dev0 = backend_a.GetDevicePtrForTest();
    pso0 = backend_a.GetPsoPtrForTest();
    backend_a.EndSession();
  }
  ASSERT_NE(dev0, nullptr) << "First instance did not populate device";
  ASSERT_NE(pso0, nullptr) << "First instance did not populate trace_layer PSO";

  const void* dev1 = nullptr;
  const void* pso1 = nullptr;
  {
    MetalTraceBackend backend_b;
    backend_b.BeginSession(spec);
    auto h = backend_b.TraceLayer(RootRaySource::FromHost(host));
    ASSERT_NE(h, nullptr);
    dev1 = backend_b.GetDevicePtrForTest();
    pso1 = backend_b.GetPsoPtrForTest();
    backend_b.EndSession();
  }

  EXPECT_EQ(dev0, dev1) << "MTLDevice pointer differs across MetalTraceBackend instances — the "
                           "process-level device cache is not being shared, meaning per-Run "
                           "commits will rebuild the device and pay the ~100-150ms library-load "
                           "cost that regresses Metal slider-drag responsiveness.";
  EXPECT_EQ(pso0, pso1) << "trace_layer_kernel MTLComputePipelineState pointer differs across "
                           "MetalTraceBackend instances — the process-level PSO cache is not "
                           "being shared. Per-Run PSO rebuilds were the ~150ms first-batch cost "
                           "that starved commit-outpaces-batch under the 70ms GUI commit clock.";
}

// =============================================================================
// K-shape geometry pool AC1: LUMICE_GPU_GEOM_CLOCK enables a per-ci pool of
// P_ci = ceil(N_ci / K) distinct crystal shapes, and gen_root_kernel picks a
// pool slot per ray via an independent PCG stream. These tests verify:
//   * Default (knob unset): P_ci == 1, one shape built per ci, all rays land
//     on pool slot 0 — bit-identical to the pre-K-pool path.
//   * K=8 with non-deterministic crystal params and 64 rays: P_ci == 8;
//     ReadbackRootPoolShape shows ≥ 2 distinct (poly_off, poly_cnt) values
//     across the batch (per-ray shape picking observably works).
//   * Independent verification: the expected P_ci and the per-ray slot draw
//     are recomputed inside the test WITHOUT calling into production code —
//     otherwise the assertion would only check that a function calls itself.
// =============================================================================

TEST(MetalTraceBackend, KShapePool_DefaultKnobUnsetGivesPCiOne_AC1) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  // Guarantee the knob is off for this test (independent of prior test order).
  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 21;

  MetalTraceBackend backend;
  backend.BeginSession(spec);
  HostRayBatch host;
  host.count = 64;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;
  backend.TraceLayer(RootRaySource::FromHost(host));

  MetalTraceBackendTestHooks hooks(backend);
  auto table = hooks.ReadbackPoolShapeTable();
  EXPECT_EQ(table.size(), 1u) << "K=0 must collapse pool to a single shape";
  EXPECT_EQ(hooks.PoolShapeCountThisBatch(), 1u) << "Σ layers Σ ci P_ci at K=0: 1 × 1 × 1 = 1";
  backend.EndSession();
}

TEST(MetalTraceBackend, KShapePool_KEnabledBuildsCeilNciOverKShapes_AC1) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", "8");

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 23;

  const size_t ci_n = 64;
  const size_t k = 8;
  const size_t expected_p_ci = (ci_n + k - 1) / k;
  ASSERT_EQ(expected_p_ci, 8u);

  MetalTraceBackend backend;
  backend.BeginSession(spec);
  HostRayBatch host;
  host.count = ci_n;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;
  backend.TraceLayer(RootRaySource::FromHost(host));

  MetalTraceBackendTestHooks hooks(backend);
  auto table = hooks.ReadbackPoolShapeTable();
  EXPECT_EQ(table.size(), expected_p_ci) << "P_ci must be ceil(N_ci / K) = ceil(64 / 8) = 8";
  EXPECT_EQ(hooks.PoolShapeCountThisBatch(), expected_p_ci) << "Single-layer, single-ci → Σ P_ci = 8";

  // Verify per-shape offsets stack in non-decreasing order (each shape's slice
  // starts after the previous shape's end).
  for (size_t s = 1; s < table.size(); s++) {
    EXPECT_GE(table[s][0], table[s - 1][0] + table[s - 1][1])
        << "poly_off[" << s << "] not after poly_off[" << (s - 1) << "] + poly_cnt";
    EXPECT_GE(table[s][2], table[s - 1][2] + table[s - 1][3])
        << "tri_off[" << s << "] not after tri_off[" << (s - 1) << "] + tri_cnt";
  }

  // AC1 core: rays actually land on more than one pool slot. We do NOT call
  // BuildGeomShapeStream / pcg_uniform here (that would let the production
  // code silently agree with itself); we simply check that > 1 distinct
  // (poly_off, poly_cnt) tuple appears across the batch. If the picker were
  // broken (e.g. all rays picked slot 0), we would see exactly 1 distinct
  // tuple → failure.
  auto rays = hooks.ReadbackRootPoolShape(ci_n);
  ASSERT_EQ(rays.size(), ci_n);
  std::set<std::pair<uint32_t, uint32_t>> distinct(rays.begin(), rays.end());
  EXPECT_GE(distinct.size(), 2u) << "K=8 P_ci=8: expected > 1 distinct (poly_off, poly_cnt) across " << ci_n
                                 << " rays, got " << distinct.size();

  // Cross-check: every observed (poly_off, poly_cnt) MUST match some row of
  // pool_shape_table_h_ (shape picker never writes garbage). Table entries
  // beyond the picked ones are OK — but every pick must be inside the table.
  std::set<std::pair<uint32_t, uint32_t>> valid;
  for (const auto& row : table) {
    valid.emplace(row[0], row[1]);
  }
  for (const auto& r : rays) {
    EXPECT_TRUE(valid.count(r) > 0u) << "ray landed on (" << r.first << ", " << r.second
                                     << "), which is NOT a pool_shape_table row";
  }

  backend.EndSession();
  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

// K-shape pool driven by config (NOT env): SceneConfig::geom_clock_ is now the
// production source of K. With the env var explicitly unset, setting
// scene.geom_clock_ = 8 must build the same P_ci = ceil(N_ci / K) pool the env
// path produces. This proves the config plumbing itself drives K — the earlier
// tests only cover the env-override path, which would still pass even if the
// config field were ignored.
TEST(MetalTraceBackend, KShapePool_ConfigDrivenKWithoutEnv) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  // No env override: the value must come purely from config.
  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  scene.geom_clock_ = 8;  // config-supplied K
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 23;

  const size_t ci_n = 64;
  const size_t k = 8;
  const size_t expected_p_ci = (ci_n + k - 1) / k;
  ASSERT_EQ(expected_p_ci, 8u);

  MetalTraceBackend backend;
  backend.BeginSession(spec);
  HostRayBatch host;
  host.count = ci_n;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;
  backend.TraceLayer(RootRaySource::FromHost(host));

  MetalTraceBackendTestHooks hooks(backend);
  auto table = hooks.ReadbackPoolShapeTable();
  EXPECT_EQ(table.size(), expected_p_ci) << "config geom_clock=8 must build ceil(64/8)=8 shapes without any env var";
  EXPECT_EQ(hooks.PoolShapeCountThisBatch(), expected_p_ci) << "Single-layer, single-ci → Σ P_ci = 8";
  backend.EndSession();
}

// AC2 supplementary smoke: with the K knob enabled, a full session runs to
// completion without crash and produces exit statistics on the same order of
// magnitude as the K=0 baseline for the same seed. This is not a CV/variance
// gate (proper CV-vs-K trend requires many-batch statistical runs, out of
// this test's scope) — it verifies that the K > 0 code path is exercised in
// CI, catching regressions like the "all rays exit immediately" failure
// mode that the intra-step verification caught during Step 4.
TEST(MetalTraceBackend, KShapePool_KEnabledSessionRunsAndProducesOutput_AC2) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 25;

  auto run_and_get_stats = [&](const char* k_val) {
    if (k_val) {
      test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", k_val);
    } else {
      test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
    }
    MetalTraceBackend backend;
    backend.BeginSession(spec);
    HostRayBatch host;
    host.count = 512;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    auto handle = backend.TraceLayer(RootRaySource::FromHost(host));
    LayerStats stats{};
    if (handle) {
      stats = handle->GetLayerStats();
    }
    size_t crystals = backend.GetLastBatchStochasticCrystalSampleCount();
    backend.EndSession();
    return std::make_pair(stats, crystals);
  };

  auto [stats0, crystals0] = run_and_get_stats(nullptr);
  auto [stats8, crystals8] = run_and_get_stats("8");

  // K=0: exactly one shape per ci; K=8 with 512 rays: P_ci = ceil(512/8) = 64.
  EXPECT_EQ(crystals0, 1u);
  EXPECT_EQ(crystals8, 64u) << "K=8, N_ci=512 → P_ci=64; single layer × single ci → Σ P_ci = 64";

  // Both runs must produce non-zero exit counts (session actually ran). The
  // per-batch reset invariant (exit_stats_buf zeroed each dispatch) means
  // both runs report the layer's exit metrics independently.
  EXPECT_GT(stats0.exit_count, 0u);
  EXPECT_GT(stats8.exit_count, 0u);
  EXPECT_GT(stats0.exit_w_sum, 0.0f);
  EXPECT_GT(stats8.exit_w_sum, 0.0f);

  // Mean weight invariance sanity: switching K changes the crystal-shape
  // distribution the rays interact with, not the total energy budget. Ratio
  // is bounded conservatively (5×) — a stride-error / silent-drop regression
  // would collapse one of the two to zero or produce a >10× swing.
  const float w_ratio = stats8.exit_w_sum / stats0.exit_w_sum;
  EXPECT_GT(w_ratio, 0.2f);
  EXPECT_LT(w_ratio, 5.0f);

  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

// AC2 statistical gate: with a stochastic h_ distribution, each K=0 session
// draws exactly one crystal shape (P_ci=1), so exit_w_sum varies wildly
// batch-to-batch as the seed picks different shapes. K=8 draws
// P_ci = ceil(512/8) = 64 shapes per session, so each batch already averages
// over 64 shapes — the across-seed variance drops sharply. This test asserts
// (a) mean-invariance: the two K settings sample the same underlying energy
// budget, so their means must agree within a few sigma; (b) variance drop:
// stddev(K=8) < stddev(K=0). Together these constitute the AC2 evidence that
// K→K* narrows variance without biasing the mean.
TEST(MetalTraceBackend, KShapePool_KEnabledReducesCrossSeedVariance_AC2) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec_template;
  spec_template.scene = &scene;
  spec_template.renders = { &render };
  spec_template.wl = WlParam{ 550.0f, 1.0f };

  auto run_batch = [&](const char* k_val, uint32_t seed) -> float {
    if (k_val) {
      test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", k_val);
    } else {
      test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
    }
    MetalTraceBackend backend;
    SessionSpec spec = spec_template;
    spec.seed = seed;
    backend.BeginSession(spec);
    HostRayBatch host;
    host.count = 512;
    host.crystal = nullptr;
    host.refractive_index = 0.0f;
    auto handle = backend.TraceLayer(RootRaySource::FromHost(host));
    float w_sum = 0.0f;
    if (handle) {
      w_sum = handle->GetLayerStats().exit_w_sum;
    }
    backend.EndSession();
    return w_sum;
  };

  constexpr size_t kNumSeeds = 12u;
  std::vector<float> ws_k0;
  std::vector<float> ws_k8;
  ws_k0.reserve(kNumSeeds);
  ws_k8.reserve(kNumSeeds);
  for (uint32_t s = 1u; s <= kNumSeeds; ++s) {
    ws_k0.push_back(run_batch(nullptr, s));
    ws_k8.push_back(run_batch("8", s));
  }

  auto stats = [](const std::vector<float>& xs) {
    double sum = 0.0;
    for (float v : xs)
      sum += v;
    double mean = sum / static_cast<double>(xs.size());
    double sq = 0.0;
    for (float v : xs) {
      double d = v - mean;
      sq += d * d;
    }
    double var = sq / static_cast<double>(xs.size());
    return std::make_pair(mean, std::sqrt(var));
  };
  auto [mean_k0, sd_k0] = stats(ws_k0);
  auto [mean_k8, sd_k8] = stats(ws_k8);

  // Mean invariance: K only redistributes shape draws within a batch, so the
  // per-batch exit_w_sum expectation is invariant in K. With 12 seeds, the
  // standard error of each mean is sd/sqrt(12); compare the two means by the
  // pooled standard error of their difference (~sqrt(sd_k0^2 + sd_k8^2)/sqrt(12))
  // against a generous 3σ bound to allow for finite-sample noise.
  double pooled_se = std::sqrt(sd_k0 * sd_k0 + sd_k8 * sd_k8) / std::sqrt(static_cast<double>(kNumSeeds));
  double mean_gap = std::abs(mean_k0 - mean_k8);
  EXPECT_LT(mean_gap, 3.0 * pooled_se) << "AC2 mean invariance: |mean(K=0)-mean(K=8)| = " << mean_gap
                                       << " exceeds 3× pooled SE = " << (3.0 * pooled_se) << " (mean_k0=" << mean_k0
                                       << ", mean_k8=" << mean_k8 << ", sd_k0=" << sd_k0 << ", sd_k8=" << sd_k8 << ")";

  // Variance drop: K=8 averages 64 shapes per batch vs K=0's one shape per
  // batch, so cross-seed sd_k8 should be markedly lower than sd_k0. A generous
  // ratio bound (sd_k8 < 0.75 × sd_k0) tolerates finite-sample noise while
  // still catching a "K knob has no effect" regression. Theoretical expectation
  // is roughly sqrt(64) ≈ 8× improvement; the loose bound here keeps the test
  // non-flaky.
  EXPECT_LT(sd_k8, 0.75 * sd_k0) << "AC2 variance drop: sd(K=8) = " << sd_k8
                                 << " must be < 0.75 × sd(K=0) = " << (0.75 * sd_k0) << " (mean_k0=" << mean_k0
                                 << ", mean_k8=" << mean_k8 << ")";

  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

// Regression coverage for the "empty batch + K knob enabled + stochastic
// crystal params" combination. The offending
// arithmetic (p_ci = ceil(ci_n/K) = 0 when ci_n==0) is already dead-code
// today — TraceLayer short-circuits at `total_ray_num == 0` (line ~3051) and
// the per-ci loop has `if (ci_n == 0) { continue; }` from the base commit —
// but the defensive `ci_n > 0u` guard added around the p_ci formula is
// defense-in-depth against future removal of either short-circuit. This
// test locks in the "no crash under K enabled + empty root batch" contract
// so any regression that removes both guards + reintroduces the arithmetic
// fault will be caught here without requiring a hand-crafted multi-ci
// partition that forces one ci to zero.
TEST(MetalTraceBackend, KShapePool_EmptyBatchWithKEnabledDoesNotCrash_RegressionR2) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/4, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 7;

  test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", "8");

  MetalTraceBackend backend;
  backend.BeginSession(spec);
  HostRayBatch host;
  host.count = 0;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;
  auto handle = backend.TraceLayer(RootRaySource::FromHost(host));
  // TraceLayer early-returns at total_ray_num==0 without entering the ci
  // loop, so no pool is built and pool_shape_count_this_batch_ stays 0.
  // The assertion is "we got here without an assert-crash from the p_ci
  // guard chain firing on the empty path".
  EXPECT_EQ(backend.GetLastBatchStochasticCrystalSampleCount(), 0u)
      << "empty batch with K enabled must return 0 pool shapes (no pools "
         "built) — non-zero here would mean the empty-batch guard is gone "
         "and the K-shape path partially ran on a zero-ray batch.";
  backend.EndSession();

  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

// =============================================================================
// K-shape pool absolute/local semantics regression coverage.
//
// Two blindspots in the original K-shape pool test net that these tests close:
//
//   * `path[]` locality (Test A). The 5 pre-existing KShapePool tests all ran
//     with `filter.type = None` (which short-circuits DeviceFilterCheck to
//     true), so absolute-vs-local corruption in the `path[]` write site never
//     showed up. A ray landing on pool shape `s > 0` writes `poly_off + local`
//     into `path[]`; downstream `path_local[k] = uchar(path[k])` narrows that
//     to 8-bit and hands it to `ApplyGetFn_dev`, which indexes the per-crystal
//     GetFn stripe — corrupting every raypath / entry-exit filter judgment.
//     We probe locality directly via `ReadbackRecSink`: the trace kernel
//     writes `rec_sink[tid] = Σ_k float(path[k])`, and under the fixed
//     contract path[k] ∈ [0, PolygonFaceCount) regardless of pool shape.
//
//   * transit_root_kernel K>0 coverage (Test B). The pre-existing tests were
//     all `ms_layers=1`, exercising only `gen_root_kernel`'s K-shape pick
//     path. `transit_root_kernel` has its own K-shape pick that only runs on
//     layer≥1, so a regression there would slip past the whole prior net.
// =============================================================================

TEST(MetalTraceBackend, KShapePool_PathIsLocalWithinPolygonFaceCount_AC1_TestA) {
  // Test A: given a hex prism (PolygonFaceCount=8) + K=8 + ci_n=64 (P_ci=8),
  // every ray's `Σ_k path[k]` MUST be bounded by `max_hits × PolygonFaceCount`.
  // Independent-verify principle: we do NOT re-derive which pool slot each ray
  // landed on (that would just recompute what the production code did).
  // Instead, we assert a shape-invariant ceiling that holds ONLY when path[k]
  // is a local index. Pre-fix (path[k] absolute), a ray on the last shape
  // (poly_off ≈ 56) could sum up to 4 × 63 = 252, well past the local-index
  // ceiling 4 × 8 = 32. Sentinel against reintroducing this exact blindspot.
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", "8");

  const size_t kMaxHits = 4;
  auto scene = MakeMetalSceneRandomH(/*max_hits=*/kMaxHits, /*ms_layers=*/1);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 31;

  const size_t ci_n = 64;
  const size_t k = 8;
  const size_t expected_p_ci = (ci_n + k - 1) / k;
  ASSERT_EQ(expected_p_ci, 8u);

  MetalTraceBackend backend;
  backend.BeginSession(spec);
  HostRayBatch host;
  host.count = ci_n;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;
  backend.TraceLayer(RootRaySource::FromHost(host));

  MetalTraceBackendTestHooks hooks(backend);
  auto table = hooks.ReadbackPoolShapeTable();
  ASSERT_EQ(table.size(), expected_p_ci) << "K=8 P_ci sanity";

  // Every shape in the pool must be a valid hex-prism (PolygonFaceCount == 8
  // baked into MakeMetalScene; the local-index ceiling assumes this).
  for (size_t s = 0; s < table.size(); s++) {
    ASSERT_EQ(table[s][1], 8u) << "shape[" << s
                               << "] poly_cnt != 8; test's "
                                  "PolygonFaceCount assumption broken.";
  }

  // Independent ceiling — a shape-invariant of the LOCAL storage contract.
  // The pre-fix (absolute) code stored poly_off + local into path[]; the
  // largest legal Σ under the absolute contract would be max_hits × 63 = 252
  // (poly_off up to 56 + local up to 7), so a 32 ceiling below cleanly
  // separates the two behaviors.
  const uint32_t poly_face_count = 8u;
  const float kLocalCeil = static_cast<float>(kMaxHits) * static_cast<float>(poly_face_count);
  std::vector<float> rec_sink;
  size_t got = hooks.ReadbackRecSink(rec_sink, ci_n);
  ASSERT_EQ(got, ci_n) << "ReadbackRecSink should return exactly ci_n slots";

  // Sanity: at least one ray actually recorded hits (rec_sink > 0). If EVERY
  // ray is zero the ceiling below is vacuously satisfied, so we'd rather fail
  // loudly here than silently pass an inert test.
  size_t nonzero = 0;
  float max_val = 0.0f;
  for (float v : rec_sink) {
    if (v > 0.0f) {
      ++nonzero;
    }
    max_val = std::max(max_val, v);
  }
  EXPECT_GT(nonzero, 0u) << "no ray recorded a path hit — either the scene "
                            "reflects everything at once (parameter drift) or "
                            "the trace kernel is not writing rec_sink; either "
                            "way the locality ceiling below is vacuous.";
  // Sensitivity guard: the pre-fix (absolute) code stored poly_off + local in
  // path[], so with 8 shapes × PolygonFaceCount == 8, some rays MUST land on
  // shapes with poly_off ≥ (P_ci-1) × PolygonFaceCount = 56, and their
  // rec_sink[i] would sum ≥ 56 per hit. If the max we observe is below the
  // local ceiling AND below what a shape-0-only distribution could reach
  // (max_hits × PolygonFaceCount - 1 = 28), we're not exercising the bug
  // (e.g. all rays landed on shape 0 or all rays exit after 1 hit) — that
  // would let the pre-fix bug silently coexist with a green test. We assert
  // sufficient variance in max_val to prove we ARE probing the poly_off > 0
  // shapes.
  std::vector<uint32_t> tf_probe;
  hooks.ReadbackRootTf(tf_probe, ci_n);
  uint32_t max_tf = 0u;
  for (uint32_t v : tf_probe) {
    if (v != 0xffffffffu) {
      max_tf = std::max(max_tf, v);
    }
  }
  // At K=8, P_ci=8, we expect random per-ray shape picks. With 64 rays over
  // 8 shapes the expected count on shape 7 is ~8; the observed max_tf should
  // reach into a poly_off > 0 shape (≥ 8).
  ASSERT_GE(max_tf, static_cast<uint32_t>(poly_face_count))
      << "max root_tf across 64 rays = " << max_tf << " < PolygonFaceCount = " << poly_face_count
      << " — either all rays landed on shape 0 (picker regression) or "
         "sentinel-only (dead session); the locality ceiling below cannot "
         "then discriminate absolute vs local storage.";

  // The ceiling MUST hold for every ray, whichever pool shape it picked.
  for (size_t i = 0; i < rec_sink.size(); i++) {
    EXPECT_LT(rec_sink[i], kLocalCeil) << "ray " << i << " has rec_sink=" << rec_sink[i]
                                       << " (Σ_k path[k]); under the LOCAL-index contract this must be < " << kLocalCeil
                                       << " (max_hits × PolygonFaceCount). A value at or above "
                                          "this ceiling means path[k] is storing an ABSOLUTE "
                                          "pool-wide index — the round-4 blindspot regression.";
  }

  // Widened root_tf sanity: values must either be the widened sentinel
  // (kInvalidId = 0xffffffff) or a legal absolute polygon index inside SOME
  // shape's slice. A stray 0x0000ffff (host uint16 sentinel zero-extended)
  // would break both the ceiling above and this check.
  std::vector<uint32_t> tf;
  hooks.ReadbackRootTf(tf, ci_n);
  ASSERT_EQ(tf.size(), ci_n);
  auto valid_absolute = [&](uint32_t v) {
    if (v == 0xffffffffu) {
      return true;
    }
    for (const auto& row : table) {
      const uint32_t begin = row[0];
      const uint32_t end = row[0] + row[1];
      if (v >= begin && v < end) {
        return true;
      }
    }
    return false;
  };
  for (size_t i = 0; i < tf.size(); i++) {
    EXPECT_TRUE(valid_absolute(tf[i])) << "root_tf[" << i << "]=" << std::hex << tf[i] << std::dec
                                       << " is neither kInvalidId nor a legal absolute polygon index within "
                                          "any pool shape's [poly_off, poly_off+poly_cnt) window";
  }

  backend.EndSession();
  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

TEST(MetalTraceBackend, KShapePool_TransitPicksMultipleShapes_AC1_TestB) {
  // Test B: `transit_root_kernel` picks a fresh pool shape per ray on layer
  // ≥1. Prior K-shape pool tests all had `ms_layers=1`, exercising ONLY
  // gen_root_kernel — a bug in transit's picker would have gone unnoticed.
  // We drive a 2-layer session, then ReadbackRootPoolShape after the second
  // TraceLayer to see what transit wrote for layer 1 rays.
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  test::SetEnvVar("LUMICE_GPU_GEOM_CLOCK", "8");

  auto scene = MakeMetalSceneRandomH(/*max_hits=*/6, /*ms_layers=*/2);
  auto render = MakeRectangularRender();
  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 37;

  MetalTraceBackend backend;
  backend.BeginSession(spec);

  HostRayBatch host;
  host.count = 4096;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  auto h0 = backend.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h0, nullptr);
  size_t cont0 = h0->ContinuationCount();
  ASSERT_GT(cont0, 0u) << "no continuation rays — test B cannot exercise transit";

  RecombineSpec rspec;
  rspec.shuffle = false;
  auto roots1 = backend.Recombine(std::move(h0), rspec);
  ASSERT_TRUE(roots1.is_device);
  ASSERT_EQ(roots1.device.count, cont0);

  auto h1 = backend.TraceLayer(roots1);
  ASSERT_NE(h1, nullptr);

  // After layer 1's TraceLayer, root_pool_shape_buf_ holds what transit_root
  // wrote for each ray. cont0 IS the exact number of rays transit dispatched
  // (roots1.device.count == cont0), so readback that many slots.
  MetalTraceBackendTestHooks hooks(backend);
  auto rays = hooks.ReadbackRootPoolShape(cont0);
  ASSERT_EQ(rays.size(), cont0);

  // Pool table must also have grown ≥1 shape per layer/ci resolve.
  auto table = hooks.ReadbackPoolShapeTable();
  ASSERT_GT(table.size(), 0u);

  // Every ray landed on some pool_shape_table row.
  std::set<std::pair<uint32_t, uint32_t>> valid;
  for (const auto& row : table) {
    valid.emplace(row[0], row[1]);
  }
  for (const auto& r : rays) {
    EXPECT_TRUE(valid.count(r) > 0u) << "layer-1 ray landed on (" << r.first << ", " << r.second
                                     << ") — NOT a row of layer-1's pool_shape_table.";
  }

  // AC1 core: transit distributes rays across ≥2 distinct pool slots. A K=8
  // + cont0 ≫ 1 with random-h prism scene means P_ci ≥ 2 and the picker MUST
  // spread. Exactly-1 here would mean transit's shape-picker is broken (e.g.
  // clamp-to-zero regression) — the ms_layers=1 tests would never catch this.
  std::set<std::pair<uint32_t, uint32_t>> distinct(rays.begin(), rays.end());
  EXPECT_GE(distinct.size(), 2u) << "K=8 + " << cont0 << " continuation rays: expected ≥ 2 distinct "
                                 << "(poly_off, poly_cnt) tuples from transit_root_kernel, got " << distinct.size()
                                 << " — transit's K-shape pick is not distributing.";

  backend.EndSession();
  test::UnsetEnvVar("LUMICE_GPU_GEOM_CLOCK");
}

// =============================================================================
// The globe far side's own plane (ReadbackFarXyzAccum). One session, two globe
// renderers with the same view — one with a fade range and `visible: upper`
// (keeps a far-side share: lm_proj::NeedsFarXyzShadow), one at fade 0 (no far
// side at all) — so both see the SAME rays in the SAME dispatch. Every near-side
// hit lands identically in both planes; only the faded renderer adds back-side
// hits. So its far-side plane must equal the difference of the two XYZ planes,
// pixel by pixel, up to the fp32 atomic-order floor — an oracle that needs no
// second backend and no statistics.
// =============================================================================
TEST(MetalTraceBackend, GlobeFarPlaneIsExactlyTheBackSideShare) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP() << "LUMICE_SKIP_METAL_TESTS set";
  }
  auto scene = MakeMetalScene(/*max_hits=*/8, /*ms_layers=*/1);
  RenderConfig faded;
  faded.id_ = 0;
  faded.lens_.type_ = LensParam::kGlobe;
  faded.lens_.fov_ = 30.0f;
  faded.resolution_[0] = 64;
  faded.resolution_[1] = 64;
  faded.view_.el_ = 35.0f;
  faded.view_.az_ = 20.0f;
  faded.visible_ = RenderConfig::kUpper;
  faded.globe_back_fade_ = 0.8f;
  RenderConfig plain = faded;
  plain.id_ = 1;
  plain.globe_back_fade_ = 0.0f;
  ASSERT_TRUE(NeedsFarXyzShadow(faded));
  ASSERT_FALSE(NeedsFarXyzShadow(plain));

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &faded, &plain };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42;

  HostRayBatch host;
  host.count = size_t{ 1 } << 18;
  host.crystal = nullptr;
  host.refractive_index = 0.0f;

  MetalTraceBackend metal;
  metal.BeginSession(spec);
  auto h = metal.TraceLayer(RootRaySource::FromHost(host));
  ASSERT_NE(h, nullptr);
  const size_t n = 64u * 64u * 3u;
  std::vector<float> xyz_faded(n, 0.0f);
  std::vector<float> xyz_plain(n, 0.0f);
  std::vector<XyzImageData> planes{ XyzImageData{ xyz_faded.data(), 64, 64 },
                                    XyzImageData{ xyz_plain.data(), 64, 64 } };
  std::vector<float> landed;
  metal.ReadbackXyzAccum(planes, landed);
  std::vector<std::vector<float>> far_planes;
  metal.ReadbackFarXyzAccum(far_planes);
  metal.EndSession();

  ASSERT_EQ(far_planes.size(), 2u);
  ASSERT_EQ(far_planes[0].size(), n) << "the faded upper globe keeps a far-side plane";
  EXPECT_TRUE(far_planes[1].empty()) << "a fade-0 renderer has no far side to keep";

  double far_sum = 0.0;
  double diff_sum = 0.0;
  double worst = 0.0;
  double peak = 0.0;
  for (size_t i = 0; i < n; ++i) {
    const double diff = static_cast<double>(xyz_faded[i]) - static_cast<double>(xyz_plain[i]);
    far_sum += far_planes[0][i];
    diff_sum += diff;
    worst = std::max(worst, std::fabs(static_cast<double>(far_planes[0][i]) - diff));
    peak = std::max(peak, static_cast<double>(xyz_faded[i]));
  }
  EXPECT_GT(far_sum, 0.0) << "no back-side hit reached the far plane";
  EXPECT_LT(RelErr(diff_sum, far_sum), 1e-4) << "far=" << far_sum << " faded-minus-plain=" << diff_sum;
  // fp32 atomics in a different order on each plane: a few ulps of the brightest pixel.
  EXPECT_LT(worst, 1e-4 * peak) << "worst pixel " << worst << " vs peak " << peak;

  // The drain reset the far side too: a second drain with no tracing in between reads zeros.
  metal.ReadbackXyzAccum(planes, landed);
  metal.ReadbackFarXyzAccum(far_planes);
  ASSERT_EQ(far_planes.size(), 2u);
  ASSERT_EQ(far_planes[0].size(), n);
  EXPECT_EQ(std::count(far_planes[0].begin(), far_planes[0].end(), 0.0f), static_cast<long>(n));
}

TEST(MetalTraceBackend, FailedPreparationReleasesBorrowsAndReusesAdvancedStream) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP();
  }
  auto scene = MakeMetalScene(8, 1);
  auto render = MakeRectangularRender();
  render.resolution_[0] = 48;
  render.resolution_[1] = 32;
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 550.f, 1.f };
  spec.seed = 7123;
  HostRayBatch roots{};
  roots.count = 4096;
  MetalTraceBackend backend;
  MetalTraceBackend oracle;
  backend.SetCaptureRayMask(true);
  auto trace = [&](MetalTraceBackend& device) {
    device.BeginSession(spec);
    auto layer = device.TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    std::vector<float> directions;
    MetalTraceBackendTestHooks(device).ReadbackGenDirs(directions, roots.count);
    device.EndSession();
    return directions;
  };
  const auto initial = trace(backend);
  EXPECT_EQ(initial, trace(oracle));
  std::vector<uint64_t> masks;
  std::vector<float> weights;
  backend.ReadbackRayMask(masks, weights);
  EXPECT_FALSE(masks.empty());
  {
    auto bad_colors = std::make_shared<RaypathColorConfig>();
    ColorClassConfig cls;
    RaypathColorRef ref;
    ref.layer_ = static_cast<IdType>(scene.ms_.size());
    cls.match_.push_back(ref);
    bad_colors->classes_.push_back(cls);
    std::weak_ptr<const RaypathColorConfig> borrowed = bad_colors;
    spec.raypath_color = bad_colors;
    // BuildColorGateTable throws after device/wavelength preparation: this is
    // a real setup failure beyond the former Ensure-only cleanup boundary.
    EXPECT_THROW(backend.BeginSession(spec), std::invalid_argument);
    spec.raypath_color.reset();
    bad_colors.reset();
    EXPECT_TRUE(borrowed.expired());
  }
  backend.ReadbackRayMask(masks, weights);
  EXPECT_TRUE(masks.empty());
  EXPECT_TRUE(weights.empty());
  // No EndSession after failure. A valid open must work and keep the first
  // batch's RNG advancement; the failed preparation itself traced no roots.
  const auto next = trace(backend);
  EXPECT_EQ(next, trace(oracle));
  EXPECT_NE(initial, next);
  EXPECT_EQ(backend.GetDevicePtrForTest(), oracle.GetDevicePtrForTest());
  // A pre-acquisition renderer-limit refusal also leaves the backend reusable.
  spec.renders.assign(backend.MaxRenderers() + 1, &render);
  EXPECT_THROW(backend.BeginSession(spec), BackendUnavailableError);
  spec.renders = { &render };
  EXPECT_EQ(trace(backend), trace(oracle));
}

TEST(MetalTraceBackend, FailedFirstOpenAndZeroSeedReuse) {
  if (ShouldSkipMetalTests()) {
    GTEST_SKIP();
  }
  auto scene = MakeMetalScene(8, 1);
  auto render = MakeRectangularRender();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 550.f, 1.f };
  spec.seed = 8271;
  auto colors = std::make_shared<RaypathColorConfig>();
  ColorClassConfig cls;
  RaypathColorRef ref;
  ref.layer_ = static_cast<IdType>(scene.ms_.size());
  cls.match_.push_back(ref);
  colors->classes_.push_back(cls);
  spec.raypath_color = colors;
  MetalTraceBackend backend;
  EXPECT_THROW(backend.BeginSession(spec), std::invalid_argument);
  spec.raypath_color.reset();
  HostRayBatch roots{};
  roots.count = 2048;
  auto trace = [&](MetalTraceBackend& device) {
    device.BeginSession(spec);
    auto layer = device.TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    std::vector<float> directions;
    EXPECT_EQ(MetalTraceBackendTestHooks(device).ReadbackGenDirs(directions, roots.count), roots.count * 3);
    device.EndSession();
    return directions;
  };
  MetalTraceBackend fresh;
  EXPECT_EQ(trace(backend), trace(fresh));
  // Zero does not reseed an already seeded backend. Sun uses host generation;
  // Lamp draws a new nonzero native seed from that backend's advancing RNG.
  spec.seed = 0;
  for (bool lamp : { false, true }) {
    SCOPED_TRACE(lamp);
    if (lamp) {
      LampParam param{};
      param.altitude_ = 12;
      param.distance_ = 20;
      param.radius_ = .15f;
      param.z_min_ = -1.6f;
      scene.light_source_.lamp_ = param;
      auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
      axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
      axis.roll_dist = axis.azimuth_dist;
      axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
    }
    const auto first = trace(backend);
    const auto second = trace(backend);
    EXPECT_NE(first, second);
    for (float direction : second) {
      EXPECT_TRUE(std::isfinite(direction));
    }
  }
}

}  // namespace
}  // namespace lumice

#endif  // defined(__APPLE__)
