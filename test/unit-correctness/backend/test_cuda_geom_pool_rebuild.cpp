// White-box unit test for CUDA geometry-pool rebuild behavior.
//
// Asserts the two invariants in `src/core/backend/cuda_trace_backend.cu`:
//   * `Impl::rng_` is seeded ONCE per Impl lifetime (mirrors CPU/Metal — see
//     the `rng_seeded_` field and its gate in BeginSession). An unconditional
//     `SetSeed(spec.seed)` at the top of every BeginSession would collapse
//     the per-batch RNG stream to a constant prefix, freezing crystal-shape
//     randomization end-to-end.
//   * The per-(layer,ci) geometry pool is REBUILT every BeginSession when
//     the scene carries any stochastic crystal parameter (see
//     `Impl::pool_stochastic_` and the `geom_pool_built_ = false`
//     invalidation just below the scene-change block in BeginSession); it
//     stays BUILT-ONCE when every crystal is deterministic (the fast path
//     preserved at `geom_pool_built_`).
//
// Observation channel: the production-zero-cost `geom_pool_rebuild_count_`
// counter (test-only enabled via CudaTraceBackendTestHooks). No device
// buffers to poke; no session-boundary constraints.
//
// Build gate: `#if defined(LUMICE_CUDA_ENABLED)` — the TU is empty on
// non-CUDA hosts (compiles and links into unit_correctness_test with zero
// contributed symbols on Mac). Runtime: `ShouldSkipCudaTests()` mirrors
// test_cuda_component_mask_parity.cpp / test_cuda_rich_exit.cpp so the
// tests self-skip when no CUDA device is enumerated (CUDA-device-only body).

#include <gtest/gtest.h>

#if defined(LUMICE_CUDA_ENABLED)

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "config/crystal_config.hpp"
#include "config/light_config.hpp"
#include "config/render_config.hpp"
#include "core/backend/cuda_trace_backend.hpp"
#include "core/backend/cuda_trace_backend_test_hooks.hpp"
#include "core/backend/trace_backend.hpp"
#include "cuda_test_helpers.hpp"
#include "support/env_var.hpp"

namespace lumice {
namespace {

using cuda_test::MakePrismScene;
using cuda_test::MakeRenderConfig;
using cuda_test::MakeStochasticPrismScene;

bool ShouldSkipCudaTests() {
  return !CudaDeviceAvailable();
}

// Deterministic prism scene — reuses MakePrismScene from cuda_test_helpers.hpp
// (h_ = 1.0, all d_ = 1.0, no stochastic distributions). Path: fast build-once
// pool.
SceneConfig MakeDeterministicPrismScene(size_t max_hits) {
  return MakePrismScene(max_hits);
}

// Drive N BeginSession/EndSession cycles against `scene` and return the
// observed BuildGeomPool invocation count.
uint32_t CountRebuildsAcrossBatches(const SceneConfig& scene, const RenderConfig& render, uint32_t seed,
                                    size_t n_cycles) {
  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);
  hooks.EnableGeomPoolRebuildCount();

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = seed;

  for (size_t i = 0; i < n_cycles; ++i) {
    backend.BeginSession(spec);
    backend.EndSession();
  }
  return hooks.ReadbackGeomPoolRebuildCount();
}

// -----------------------------------------------------------------------------
// Deterministic scene: BuildGeomPool must run exactly ONCE across an
// arbitrary number of BeginSession/EndSession cycles. This asserts the
// build-once fast path (via `geom_pool_built_`) is preserved end-to-end.
TEST(CudaGeomPoolRebuild, DeterministicScene_BuildsPoolOnce) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = MakeDeterministicPrismScene(/*max_hits=*/4);
  auto render = MakeRenderConfig();

  const size_t kCycles = 5;
  uint32_t rebuilds = CountRebuildsAcrossBatches(scene, render, /*seed=*/42u, kCycles);
  EXPECT_EQ(rebuilds, 1u) << "Deterministic scene must build the pool once and reuse it across every "
                             "BeginSession cycle (build-once fast path via `geom_pool_built_`). Observed "
                          << rebuilds << " rebuild(s) across " << kCycles << " cycle(s).";
}

TEST(CudaGeomPoolRebuild, InPlaceContentChangesInvalidateAndIdenticalValuesReuse) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = MakeDeterministicPrismScene(4);
  auto render = MakeRenderConfig();
  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);
  hooks.EnableGeomPoolRebuildCount();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.f, 1.f };
  spec.seed = 42;
  const auto cycle = [&](uint32_t expected) {
    backend.BeginSession(spec);
    backend.EndSession();
    EXPECT_EQ(hooks.ReadbackGeomPoolRebuildCount(), expected);
  };
  cycle(1);
  cycle(1);
  auto& entry = scene.ms_[0].setting_[0];
  entry.filter_.param_ = SimpleFilterParam{ RaypathFilterParam{ { 3, 5 } } };
  entry.filter_.action_ = FilterConfig::kFilterIn;
  entry.filter_.symmetry_ = FilterConfig::kSymNone;
  cycle(2);
  entry.filter_.symmetry_ = FilterConfig::kSymP;
  cycle(3);
  entry.crystal_.axis_.roll_dist = { DistributionType::kNoRandom, 17.f, 0.f };
  cycle(4);
  scene.light_source_.lamp_ = LampParam{};
  cycle(5);
  auto replacement = scene;
  spec.scene = &replacement;
  cycle(5);
  replacement.light_source_.lamp_.reset();
  cycle(6);
}

// -----------------------------------------------------------------------------
// AC1 (Layer 2) — uniform-stochastic scene: BuildGeomPool must run EVERY
// BeginSession cycle so each SimBatch draws fresh shapes. Combined with the
// Layer 1 seed-once gate, successive rebuilds advance rng_ instead of replaying
// the same prefix (see CrossCycleShapesDiffer below for the direct evidence
// that shapes actually change; this test isolates the rebuild-frequency
// invariant on its own).
TEST(CudaGeomPoolRebuild, StochasticScene_Uniform_RebuildsEveryBatch) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = MakeStochasticPrismScene(/*max_hits=*/4, /*gaussian=*/false);
  auto render = MakeRenderConfig();

  const size_t kCycles = 5;
  uint32_t rebuilds = CountRebuildsAcrossBatches(scene, render, /*seed=*/42u, kCycles);
  EXPECT_EQ(rebuilds, static_cast<uint32_t>(kCycles))
      << "Stochastic (uniform) scene must rebuild the geometry pool every "
         "BeginSession (AC1). Observed "
      << rebuilds << " rebuild(s) across " << kCycles << " cycle(s).";
}

// -----------------------------------------------------------------------------
// Same as above but with a gaussian distribution — uniform and gaussian
// exercise different rng_ code paths in CrystalMaker (Get() dispatches on
// DistributionType), so both must be covered independently: testing one
// distribution type alone would miss regressions in the other's sampling path.
TEST(CudaGeomPoolRebuild, StochasticScene_Gaussian_RebuildsEveryBatch) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = MakeStochasticPrismScene(/*max_hits=*/4, /*gaussian=*/true);
  auto render = MakeRenderConfig();

  const size_t kCycles = 5;
  uint32_t rebuilds = CountRebuildsAcrossBatches(scene, render, /*seed=*/42u, kCycles);
  EXPECT_EQ(rebuilds, static_cast<uint32_t>(kCycles))
      << "Stochastic (gaussian) scene must rebuild the geometry pool every "
         "BeginSession (AC1). Observed "
      << rebuilds << " rebuild(s) across " << kCycles << " cycle(s).";
}

// -----------------------------------------------------------------------------
// AC1 (Layer 1 seed-once) direct evidence — successive BeginSession cycles on
// the SAME backend instance with the SAME seed must draw DIFFERENT shapes.
// Prior to the fix, rng_ was reset every BeginSession, so cycle N shapes ==
// cycle 0 shapes; after the fix, rng_ advances across cycles.
//
// Observation channel: `ReadbackFirstPoolCrystalGeom` copies the produced
// polygon-face distances of the pool's first host crystal — the quantity a
// stochastic `d_[]`/`h_` config actually randomizes. Read BETWEEN BeginSession
// and EndSession each cycle so the vector reflects THAT cycle's draw, then
// compare across cycles.
//
// Why rebuild-count alone is insufficient (and this test is not redundant with
// the two above): if Layer 1 regressed to an unconditional per-BeginSession
// reseed while Layer 2 still rebuilt the pool every cycle, `rng_` would reset
// to the same prefix each time and every rebuild would draw the IDENTICAL
// shape — yet `geom_pool_rebuild_count_` would still equal kCycles. Only a
// direct geometry comparison distinguishes "rebuilt with a fresh draw" from
// "rebuilt with a frozen draw". This is the sole local (pre-GPU-validation) defense for
// the Layer 1 seed-once invariant, so it must assert on geometry, not counts.
TEST(CudaGeomPoolRebuild, StochasticScene_ShapesDifferAcrossBatches) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = MakeStochasticPrismScene(/*max_hits=*/4, /*gaussian=*/false);
  auto render = MakeRenderConfig();

  CudaTraceBackend backend;
  CudaTraceBackendTestHooks hooks(backend);

  SessionSpec spec;
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = WlParam{ 550.0f, 1.0f };
  spec.seed = 42u;  // SAME seed every cycle — the point is that rng_ advances.

  const size_t kCycles = 4;
  std::vector<std::vector<float>> geoms;
  geoms.reserve(kCycles);
  for (size_t i = 0; i < kCycles; ++i) {
    backend.BeginSession(spec);
    std::vector<float> g;
    // 8 = MakePrismScene's polygon-face count (2 basal + 6 prism). If a future
    // copy uses a crystal with fewer faces, ReadbackFirstPoolCrystalGeom
    // truncates to the actual count rather than reading out of bounds.
    const size_t n = hooks.ReadbackFirstPoolCrystalGeom(g, /*count=*/8);
    backend.EndSession();
    ASSERT_GT(n, 0u) << "pool crystal geometry unavailable at cycle " << i
                     << " (empty pool — device-gen path must populate pool_crystals_)";
    geoms.push_back(std::move(g));
  }

  // Layer 1 direct evidence: with the SAME seed on the SAME instance, each
  // later cycle's geometry MUST differ from cycle 0. If Layer 1 regressed
  // (unconditional reseed), every cycle would replay the identical first draw
  // and all geoms would be bit-equal — the frozen-geometry bug this task fixes.
  size_t distinct_from_first = 0;
  for (size_t i = 1; i < kCycles; ++i) {
    if (geoms[i] != geoms[0]) {
      ++distinct_from_first;
    }
  }
  EXPECT_EQ(distinct_from_first, kCycles - 1)
      << "Stochastic scene must draw a DIFFERENT shape every BeginSession cycle "
         "(AC1, Layer 1 seed-once). Only "
      << distinct_from_first << " of " << (kCycles - 1)
      << " later cycles differed from cycle 0; fewer means rng_ is being reset "
         "per BeginSession (the frozen-geometry regression this task fixes).";
}

// The seam permits a missing ray-allocation snapshot, but never a missing
// scene or first population. Rejection must precede all scene reads, including
// the adaptive tally and stochastic-pool scan, and leave the backend reusable.
TEST(CudaSessionLifecycle, RejectMissingSceneBeforeAllocationAndRetry) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  CudaTraceBackend backend;
  auto scene = MakePrismScene(4);
  auto render = MakeRenderConfig();
  RayAllocationSnapshot allocation{ { { 1.f } } };
  SessionSpec spec{};
  spec.renders = { &render };
  spec.ray_alloc = &allocation;
  spec.seed = 42;
  spec.wl = { 550.f, 1.f };
  EXPECT_THROW(backend.BeginSession(spec), BackendUnavailableError);
  SceneConfig empty{};
  spec.scene = &empty;
  EXPECT_THROW(backend.BeginSession(spec), BackendUnavailableError);
  empty.ms_.resize(1);
  EXPECT_THROW(backend.BeginSession(spec), BackendUnavailableError);
  HostRayBatch roots{};
  roots.count = 4096;
  EXPECT_THROW(backend.TraceLayer(RootRaySource::FromHost(roots)), BackendUnavailableError);
  backend.EndSession();
  spec.scene = &scene;
  backend.BeginSession(spec);
  EXPECT_THROW(backend.BeginSession(spec), BackendUnavailableError);
  auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
  EXPECT_NE(layer, nullptr);
  backend.EndSession();
  EXPECT_EQ(backend.GetLastBatchRayAllocationTally().size(), 1u);
}

TEST(CudaSessionLifecycle, FailedOpenReleasesStorageWithoutRewindingStreams) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  auto scene = cuda_test::MakeRandomAxisScene(8, 0.f);
  auto render = cuda_test::MakeFullViewRender();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 550.f, 1.f };
  spec.seed = 42;
  CudaTraceBackend recovered;
  CudaTraceBackend oracle;
  CudaTraceBackendTestHooks hooks(recovered);
  hooks.EnableGeomPoolRebuildCount();
  auto drain = [&](CudaTraceBackend& backend) {
    std::vector<float> xyz(static_cast<size_t>(render.resolution_[0]) * render.resolution_[1] * 3);
    std::vector<float> landed;
    std::vector<XyzImageData> planes{ { xyz.data(), render.resolution_[0], render.resolution_[1] } };
    backend.ReadbackXyzAccum(planes, landed);
    EXPECT_EQ(landed.size(), 1u);
    EXPECT_GT(std::accumulate(xyz.begin(), xyz.end(), 0.0), 0);
    return xyz;
  };
  auto trace = [&](CudaTraceBackend& backend, size_t count) {
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks observation(backend);
    observation.EnableRngProbe(RngProbeStream::kGen, count);
    observation.EnableGenAttemptCount(count);
    HostRayBatch roots{};
    roots.count = count;
    auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
    EXPECT_NE(layer, nullptr);
    std::vector<float> draws;
    EXPECT_EQ(observation.ReadbackRngProbe(draws, count), count);
    backend.EndSession();
    // Session probes are released on normal close, even though ray storage stays.
    std::vector<float> probe;
    EXPECT_EQ(observation.ReadbackRngProbe(probe, count), 0u);
    return draws;
  };
  recovered.SetCaptureRayMask(true);
  const auto first = trace(recovered, 4096);
  trace(oracle, 4096);
  drain(oracle);
  // Fail after geometry, wavelengths, filters and plans are ready. This path
  // must discard undrained image storage, unlike normal EndSession retention.
  spec.renders = { nullptr };
  EXPECT_THROW(recovered.BeginSession(spec), BackendUnavailableError);
  recovered.EndSession();
  spec.renders = { &render };
  recovered.BeginSession(spec);
  std::vector<uint64_t> masks;
  std::vector<float> weights;
  recovered.ReadbackRayMask(masks, weights);
  EXPECT_TRUE(masks.empty());
  EXPECT_TRUE(weights.empty());
  recovered.EndSession();
  const auto next = trace(recovered, 8192);
  const auto expected = trace(oracle, 8192);
  EXPECT_EQ(next, expected);
  EXPECT_FALSE(std::equal(first.begin(), first.end(), next.begin()));
  EXPECT_EQ(hooks.ReadbackGeomPoolRebuildCount(), 2u);
  const auto actual_xyz = drain(recovered);
  const auto expected_xyz = drain(oracle);
  ASSERT_EQ(actual_xyz.size(), expected_xyz.size());
  const float peak = *std::max_element(expected_xyz.begin(), expected_xyz.end());
  for (size_t i = 0; i < actual_xyz.size(); ++i) {
    EXPECT_NEAR(actual_xyz[i], expected_xyz[i], 3e-4f * peak);
  }
}

TEST(CudaSessionLifecycle, ReusedHitBudgetPreservesAllContinuationsAndProbes) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  // The replay below resets device streams; isolate it from the host-root knob.
  const char* previous = std::getenv("LUMICE_DISABLE_DEVICE_GEN");
  struct RestoreGeneration {
    std::string previous;
    bool existed;
    ~RestoreGeneration() {
      if (existed) {
        test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", previous.c_str());
      } else {
        test::UnsetEnvVar("LUMICE_DISABLE_DEVICE_GEN");
      }
    }
  } restore{ previous != nullptr ? previous : "", previous != nullptr };
  test::SetEnvVar("LUMICE_DISABLE_DEVICE_GEN", "0");

  auto scene = cuda_test::MakeTwoLayerScene(2);
  scene.light_source_.param_ = SunParam{ .5f, 0.f, 0.f };
  scene.ms_[0].prob_ = 1.f;
  auto& entry = scene.ms_[0].setting_[0];
  auto prism = std::get<PrismCrystalParam>(entry.crystal_.param_);
  // Grazing light repeatedly exits close parallel basal faces. At 64 hits
  // the real continuation count exceeds the earlier two-hit storage bound.
  prism.h_ = { DistributionType::kNoRandom, .001f, 0.f };
  entry.crystal_.param_ = prism;
  entry.crystal_.axis_.latitude_dist = { DistributionType::kNoRandom, 90.f, 0.f };
  entry.crystal_.axis_.azimuth_dist = { DistributionType::kNoRandom, 0.f, 0.f };
  entry.crystal_.axis_.roll_dist = { DistributionType::kNoRandom, 0.f, 0.f };
  auto render = cuda_test::MakeFullViewRender();
  SessionSpec spec{};
  spec.scene = &scene;
  spec.renders = { &render };
  spec.wl = { 550.f, 1.f };
  spec.seed = 42;
  spec.ray_num = 512;
  struct TraceResult {
    size_t continuations;
    std::vector<float> draws;
    std::vector<int> attempts;
  };
  const auto trace = [&](CudaTraceBackend& backend) {
    backend.BeginSession(spec);
    CudaTraceBackendTestHooks hooks(backend);
    hooks.SetInitialRayBase(0, 0, 0);
    // These allocations precede the possible session-buffer growth.
    hooks.EnableRngProbe(RngProbeStream::kGen, spec.ray_num);
    hooks.EnableGenAttemptCount(spec.ray_num);
    HostRayBatch roots{};
    roots.count = spec.ray_num;
    auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
    TraceResult result{ layer->ContinuationCount(), {}, {} };
    EXPECT_EQ(hooks.ReadbackRngProbe(result.draws, spec.ray_num), spec.ray_num);
    EXPECT_EQ(hooks.ReadbackGenAttemptCount(result.attempts, spec.ray_num), spec.ray_num);
    backend.EndSession();
    return result;
  };
  CudaTraceBackend reused;
  const auto prime = trace(reused);
  const size_t previous_bound = spec.ray_num * (2 * scene.max_hits_ + 4);
  EXPECT_LT(prime.continuations, previous_bound);
  for (const auto& step : std::vector<std::pair<size_t, size_t>>{
           { 512, 64 }, { 512, 64 }, { 17, 64 }, { 1024, 2 }, { 1024, 64 }, { 256, 64 } }) {
    spec.ray_num = step.first;
    scene.max_hits_ = step.second;
    SCOPED_TRACE(spec.ray_num);
    SCOPED_TRACE(scene.max_hits_);
    const auto actual = trace(reused);
    CudaTraceBackend fresh;
    const auto expected = trace(fresh);
    if (spec.ray_num == 512 && scene.max_hits_ == 64) {
      EXPECT_GT(expected.continuations, previous_bound);
    }
    EXPECT_EQ(actual.continuations, expected.continuations);
    EXPECT_EQ(actual.draws, expected.draws);
    EXPECT_EQ(actual.attempts, expected.attempts);
  }
}

TEST(CudaSessionLifecycle, TerminalHitBudgetChangesDoNotGrowUnusedContinuations) {
  if (ShouldSkipCudaTests()) {
    GTEST_SKIP() << "no CUDA device enumerated";
  }
  for (bool lamp : { false, true }) {
    auto scene = MakePrismScene(2);
    if (lamp) {
      scene.light_source_.lamp_ = LampParam{};
      scene.light_source_.lamp_->distance_ = 20.f;
      scene.light_source_.lamp_->altitude_ = 12.f;
      scene.ms_.resize(3, scene.ms_.front());
    }
    auto render = cuda_test::MakeFullViewRender();
    CudaTraceBackend backend;
    CudaTraceBackendTestHooks hooks(backend);
    SessionSpec spec{};
    spec.scene = &scene;
    spec.renders = { &render };
    spec.wl = { 550.f, 1.f };
    spec.seed = 42;
    const size_t n = 512;
    spec.ray_num = n;
    const size_t initial_capacity = n * (2 * scene.max_hits_ + 4);
    for (size_t hits : { 2u, 64u }) {
      scene.max_hits_ = hits;
      backend.BeginSession(spec);
      HostRayBatch roots{};
      roots.count = n;
      auto layer = backend.TraceLayer(RootRaySource::FromHost(roots));
      EXPECT_EQ(layer->ContinuationCount(), 0u);
      // The existing fail-hard readback boundary observes actual root capacity.
      // Neither Sun's terminal layer nor inactive Lamp layers need a larger pool.
      EXPECT_THROW(hooks.ReadbackRootPoolShape(initial_capacity + 1), std::out_of_range);
      backend.EndSession();
    }
  }
}

}  // namespace
}  // namespace lumice

#endif  // defined(LUMICE_CUDA_ENABLED)
