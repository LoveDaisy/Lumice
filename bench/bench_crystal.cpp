#include <benchmark/benchmark.h>

#include "config/crystal_config.hpp"
#include "core/trace_ops.hpp"

using namespace lumice;  // NOLINT(google-build-using-namespace) benchmark code

namespace {

// Cost of a single MakeCrystal call — the geometry-construction
// clock's unit of work. Determines whether D/K=1 (per-ray unique geometry, the
// unconstrained optimum) is computable at all, and thus whether the oracle used
// to calibrate K is feasible.
//
// MakeCrystal samples the crystal parameters, then constructs the prism or
// pyramid mesh through the closed-form geometry evaluators.

Distribution Gauss(float mean, float std) {
  return Distribution{ DistributionType::kGaussian, mean, std };
}

Distribution Fixed(float mean) {
  return Distribution{ DistributionType::kNoRandom, mean, 0.0f };
}

// Random prism: height + all 6 face distances drawn (worst case for the prism arm).
CrystalParam RandomPrism() {
  PrismCrystalParam p;
  p.h_ = Gauss(1.0f, 0.2f);
  for (auto& d : p.d_) {
    d = Gauss(1.0f, 0.1f);
  }
  return p;
}

// Deterministic prism: same code path, no RNG draws — isolates the RNG cost
// from the mesh-construction cost.
CrystalParam FixedPrism() {
  PrismCrystalParam p;
  p.h_ = Fixed(1.0f);
  for (auto& d : p.d_) {
    d = Fixed(1.0f);
  }
  return p;
}

// Random pyramid: samples prism and cap heights plus all six face distances
// before closed-form pyramid construction.
CrystalParam RandomPyramid() {
  PyramidCrystalParam p;
  p.h_prs_ = Gauss(1.0f, 0.2f);
  p.h_pyr_u_ = Gauss(0.3f, 0.05f);
  p.h_pyr_l_ = Gauss(0.3f, 0.05f);
  for (auto& d : p.d_) {
    d = Gauss(1.0f, 0.1f);
  }
  p.wedge_angle_u_ = 28.0f;
  p.wedge_angle_l_ = 28.0f;
  return p;
}

void BM_MakeCrystal(benchmark::State& state, CrystalParam param) {
  RandomNumberGenerator rng(0x5EEDu);
  for (auto _ : state) {
    Crystal c = MakeCrystal(rng, param);
    benchmark::DoNotOptimize(c);
  }
  state.SetItemsProcessed(state.iterations());
}

BENCHMARK_CAPTURE(BM_MakeCrystal, prism_random, RandomPrism());
BENCHMARK_CAPTURE(BM_MakeCrystal, prism_fixed, FixedPrism());
BENCHMARK_CAPTURE(BM_MakeCrystal, pyramid_random, RandomPyramid());

}  // namespace
