// Closed-form crystal geometry benchmarks and numerical diagnostics.
//
// Measures the local templated prism evaluator and the production closed-form
// prism/pyramid evaluators. Merge-threshold sensitivity reports the area share
// of sliver faces, while angular-death diagnostics probe how distant face
// offsets affect the disappearance of a side face during uniform erosion.
// Fixed and random pyramid cases separate evaluator cost from sampling cost;
// BM_MakeCrystal in bench_crystal.cpp measures complete crystal construction.

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include "core/geo3d_closedform.hpp"

using namespace lumice;  // NOLINT(google-build-using-namespace) bench code

namespace {

constexpr int kPrismFaces = 6;

// Double-precision pi, local to this file (same treatment as
// test/golden-analytic/core/test_incidence_sampling_polygon_oracle.cpp). `M_PI` is not portable
// (MSVC leaves it undefined unless `_USE_MATH_DEFINES` is set before <cmath>), and `math::kPi` is
// float — 8.7e-8 off, which is three to four orders of magnitude coarser than the 1e-12 / 1e-9
// geometric slack thresholds every counter below is judged against.
constexpr double kPiDouble = 3.14159265358979323846;

// ---- closed form, templated on the working precision -------------------

template <typename T>
struct ClosedFormResult {
  int vtx_cnt = 0;
  T x[12]{};  // at most C(6,2) - 3 = 12 feasible corners
  T y[12]{};
  bool face_present[kPrismFaces]{};
  T min_abs_det = std::numeric_limits<T>::max();
};

// Half-plane intersection over the 6 fixed prism directions. Every candidate
// corner is the intersection of two non-opposite faces; opposite faces (j==i+3)
// are parallel and skipped. Feasibility uses a tolerance RELATIVE to the
// crystal's own scale (doc/geometry/numerical-robustness.md rule 2).
template <typename T>
ClosedFormResult<T> ClosedFormPrism(const float* dist, T feas_tol_rel) {
  ClosedFormResult<T> out;
  const T k = std::sqrt(static_cast<T>(3)) / static_cast<T>(4);
  T r[kPrismFaces], cs[kPrismFaces], sn[kPrismFaces];
  T scale = 0;
  for (int i = 0; i < kPrismFaces; i++) {
    const T t = static_cast<T>(i) * static_cast<T>(kPiDouble) / static_cast<T>(3);
    cs[i] = std::cos(t);
    sn[i] = std::sin(t);
    r[i] = k * static_cast<T>(dist[i]);
    scale = std::max(scale, std::fabs(r[i]));
  }
  const T tol = feas_tol_rel * std::max(scale, static_cast<T>(1));

  for (int i = 0; i < kPrismFaces; i++) {
    for (int j = i + 1; j < kPrismFaces; j++) {
      if (j == i + 3) {
        continue;  // opposite faces: parallel, no corner
      }
      const T det = cs[i] * sn[j] - cs[j] * sn[i];
      out.min_abs_det = std::min(out.min_abs_det, std::fabs(det));
      const T px = (r[i] * sn[j] - r[j] * sn[i]) / det;
      const T py = (r[j] * cs[i] - r[i] * cs[j]) / det;
      bool feasible = true;
      for (int m = 0; m < kPrismFaces; m++) {
        if (px * cs[m] + py * sn[m] > r[m] + tol) {
          feasible = false;
          break;
        }
      }
      if (!feasible) {
        continue;
      }
      bool dup = false;
      for (int v = 0; v < out.vtx_cnt; v++) {
        const T dx = out.x[v] - px, dy = out.y[v] - py;
        if (std::sqrt(dx * dx + dy * dy) < tol) {
          dup = true;
          break;
        }
      }
      if (!dup && out.vtx_cnt < 12) {
        out.x[out.vtx_cnt] = px;
        out.y[out.vtx_cnt] = py;
        out.vtx_cnt++;
      }
    }
  }
  // Face i bounds the body iff at least two distinct feasible corners lie on it.
  for (int i = 0; i < kPrismFaces; i++) {
    int on = 0;
    for (int v = 0; v < out.vtx_cnt; v++) {
      if (std::fabs(out.x[v] * cs[i] + out.y[v] * sn[i] - r[i]) <= tol) {
        on++;
      }
    }
    out.face_present[i] = (on >= 2);
  }
  return out;
}


void BM_ClosedFormPrismCost(benchmark::State& state) {
  float dist[kPrismFaces]{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
  for (auto _ : state) {
    auto r = ClosedFormPrism<double>(dist, 1e-12);
    benchmark::DoNotOptimize(r);
  }
}
BENCHMARK(BM_ClosedFormPrismCost);

// Cost of the production-quality closed form (src/core/geo3d_closedform.*).
// Distinct from BM_ClosedFormPrismCost above, which measures the bench-internal
// explore scaffolding — the two have different signatures (this one takes h
// and returns the packed POD; that one takes a tolerance and returns the
// double-templated struct) so they cannot share a benchmark body.
void BM_ComputeClosedFormPrism(benchmark::State& state) {
  float dist[kPrismFaces]{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
  for (auto _ : state) {
    auto r = ComputeClosedFormPrism(1.0f, dist);
    benchmark::DoNotOptimize(r);
  }
}
BENCHMARK(BM_ComputeClosedFormPrism);


// ---- Experiment 13: how sensitive is the merge threshold, really? ----------
//
// Owner's physics argument: whether two corners 3e-6 apart count as one vertex
// or two should not matter, because counting them as two only creates a face of
// vanishing area that Monte-Carlo entry sampling essentially never selects. The
// argument is about MEASURE, so it is testable: measure the area fraction of the
// sliver faces that the merge decision creates or destroys.
//
// The counter-consideration is that in the current representation the threshold
// is load-bearing for reasons that have nothing to do with physics: too wide
// over-merges into non-manifold fragments, too narrow lets the several candidate
// positions of one corner survive as distinct vertices. Both failures come from
// the triangulation + Euler machinery, not from the geometry. In a
// representation with no triangulation to destabilise, the only consequence of
// moving the threshold should be whether a sliver face is listed -- i.e. the
// physics insensitivity should become actual insensitivity.
//
// Reported per threshold: face count, and the smallest face's share of total
// surface area (the quantity the MC argument turns on).
void BM_MergeThresholdSensitivity(benchmark::State& state) {
  const double sigma = static_cast<double>(state.range(0)) / 100.0;
  const double thresh_rel = std::pow(10.0, -static_cast<double>(state.range(1)));

  std::mt19937 rng(24680u);
  std::normal_distribution<double> noise(1.0, sigma);
  const double k = std::sqrt(3.0) / 4.0;
  const double height = 1.0;

  long samples = 0, face_cnt_total = 0;
  double worst_sliver_frac = 1.0;  // smallest face area / total area, worst (largest) case
  double min_sliver_frac = 1.0;    // and the smallest observed
  long slivers_below_1e6 = 0;

  for (int s = 0; s < 20000; s++) {
    float dist[kPrismFaces];
    for (float& d : dist) {
      d = static_cast<float>(noise(rng));
    }
    auto cf = ClosedFormPrism<double>(dist, thresh_rel);
    if (cf.vtx_cnt < 3) {
      continue;
    }
    samples++;
    // order corners by angle to get the ring, then per-face edge lengths
    std::vector<std::pair<double, int>> ang;
    ang.reserve(cf.vtx_cnt);
    double cx = 0, cy = 0;
    for (int v = 0; v < cf.vtx_cnt; v++) {
      cx += cf.x[v];
      cy += cf.y[v];
    }
    cx /= cf.vtx_cnt;
    cy /= cf.vtx_cnt;
    for (int v = 0; v < cf.vtx_cnt; v++) {
      ang.emplace_back(std::atan2(cf.y[v] - cy, cf.x[v] - cx), v);
    }
    std::sort(ang.begin(), ang.end());
    double perim = 0, min_edge = std::numeric_limits<double>::max(), area2 = 0;
    for (size_t a = 0; a < ang.size(); a++) {
      const int i0 = ang[a].second;
      const int i1 = ang[(a + 1) % ang.size()].second;
      const double dx = cf.x[i1] - cf.x[i0], dy = cf.y[i1] - cf.y[i0];
      const double len = std::sqrt(dx * dx + dy * dy);
      perim += len;
      min_edge = std::min(min_edge, len);
      area2 += cf.x[i0] * cf.y[i1] - cf.x[i1] * cf.y[i0];
    }
    const double cap_area = std::fabs(area2);  // 2 caps of area/2 each
    const double total = perim * height + cap_area;
    const double sliver = (min_edge * height) / total;
    worst_sliver_frac = std::min(worst_sliver_frac, sliver);
    min_sliver_frac = std::min(min_sliver_frac, sliver);
    if (sliver < 1e-6) {
      slivers_below_1e6++;
    }
    face_cnt_total += static_cast<long>(ang.size());
  }
  for (auto _ : state) {
    benchmark::DoNotOptimize(face_cnt_total);
  }
  state.counters["sigma"] = sigma;
  state.counters["thresh_rel"] = thresh_rel;
  state.counters["samples"] = static_cast<double>(samples);
  state.counters["mean_face_cnt"] = samples ? static_cast<double>(face_cnt_total) / samples : 0.0;
  state.counters["SMALLEST_face_area_frac"] = min_sliver_frac;
  state.counters["n_sliver_lt_1e-6"] = static_cast<double>(slivers_below_1e6);
}
BENCHMARK(BM_MergeThresholdSensitivity)
    ->Args({ 30, 12 })
    ->Args({ 30, 10 })
    ->Args({ 30, 8 })
    ->Args({ 30, 6 })
    ->Args({ 30, 4 })
    ->Args({ 30, 3 });


// ============================================================================
// Pyramid oracle pre-flight diagnostic — is per-direction death time a purely-
// local event? DIAGNOSTIC, not production code.
// ============================================================================

// ---- Angular-death structure verification ---------------------------------
//
// Plan default assumption 3: "direction i's death event is determined only by
// dist[i-1], dist[i], dist[i+1]." If FALSE, the closed-form corner-death
// timetable derivation in Step 3 needs to look further. Verified empirically
// by scanning inset m from 0 to max(dist) on the closed-form 2D cross-section
// (uniform-erosion model), recording the m at which each side face i
// disappears from face_present, and comparing to what m*_i would be if we
// varied dist[i-1..i+1] alone (perturbing far directions and re-checking).
void BM_PyramidAngularDeathStructure(benchmark::State& state) {
  std::mt19937 rng(31415u);
  std::normal_distribution<double> d_noise(1.0, 0.3);
  long samples = 0;
  long deaths_local_confirmed = 0;
  long deaths_perturbed_by_far = 0;
  double worst_far_perturbation = 0.0;

  const int kSteps = 400;

  for (int s = 0; s < 400; s++) {
    float dist[6];
    for (int i = 0; i < 6; i++) {
      dist[i] = std::max(0.05f, static_cast<float>(d_noise(rng)));
    }
    // Find m*_i: for each direction i, the smallest m > 0 such that
    // face i is NOT present in ComputeClosedFormPrism(h=1, dist - m).
    // Scan in fine steps up to max(dist).
    double max_d = 0;
    for (int i = 0; i < 6; i++) {
      max_d = std::max(max_d, static_cast<double>(dist[i]));
    }
    auto find_death = [&](const float d[6]) {
      double death[6] = { -1, -1, -1, -1, -1, -1 };
      for (int step = 0; step <= kSteps; step++) {
        const double m = max_d * static_cast<double>(step) / kSteps;
        float d_eroded[6];
        for (int i = 0; i < 6; i++) {
          d_eroded[i] = d[i] - static_cast<float>(m);
        }
        auto r = ComputeClosedFormPrism(1.0f, d_eroded);
        for (int i = 0; i < 6; i++) {
          if (death[i] < 0 && !r.face_present[2 + i]) {
            death[i] = m;
          }
        }
      }
      return std::array<double, 6>{ death[0], death[1], death[2], death[3], death[4], death[5] };
    };
    auto base = find_death(dist);
    samples++;

    // Perturb ONLY far-away directions (i.e. those not in {i-1, i, i+1}) and
    // see whether m*_i shifts. If the structure assumption holds, base[i]
    // should stay the same.
    for (int i = 0; i < 6; i++) {
      if (base[i] < 0) {
        continue;  // face i never dies in [0, max_d] — nothing to check
      }
      float perturbed[6];
      for (int k = 0; k < 6; k++) {
        perturbed[k] = dist[k];
      }
      // Add +0.3 to two "far" faces (distance 2 and 3 in the hex).
      const int far_a = (i + 2) % 6;
      const int far_b = (i + 3) % 6;
      perturbed[far_a] += 0.3f;
      perturbed[far_b] += 0.3f;
      auto p = find_death(perturbed);
      if (p[i] < 0) {
        // Face i now lives forever (perturbation made the situation more
        // permissive) — not a local-vs-global collision, skip.
        continue;
      }
      const double delta = std::fabs(p[i] - base[i]);
      const double rel = delta / std::max(base[i], 1e-9);
      if (rel < 5e-3) {
        deaths_local_confirmed++;
      } else {
        deaths_perturbed_by_far++;
      }
      worst_far_perturbation = std::max(worst_far_perturbation, rel);
    }
  }
  for (auto _ : state) {
    benchmark::DoNotOptimize(deaths_local_confirmed);
  }
  state.counters["samples"] = static_cast<double>(samples);
  state.counters["deaths_local_OK"] = static_cast<double>(deaths_local_confirmed);
  state.counters["deaths_FAR_MATTERED"] = static_cast<double>(deaths_perturbed_by_far);
  state.counters["worst_far_perturb_rel"] = worst_far_perturbation;
}
BENCHMARK(BM_PyramidAngularDeathStructure);

// ---- Step 7: closed-form pyramid construction cost -------------------------
//
// Same-binary, same-session comparison against complete crystal construction
// in bench_crystal.cpp's BM_MakeCrystal/pyramid_random and against the existing
// BM_ComputeClosedFormPrism (the sibling closed form; same file same session
// so measurement noise is shared). Two flavors:
//   _fixed:  regular pyramid α=28° h=(1,1,1) dist=[1]*6, mirrors
//            BM_ComputeClosedFormPrism (which is also a fixed dist=1 sample) —
//            isolates the algorithmic cost from random-draw overhead.
//   _random: matches RandomPyramid() in bench_crystal.cpp: h_prs=Gauss(1, 0.2),
//            h_pyr_{u,l}=Gauss(0.3, 0.05), dist=Gauss(1, 0.1), wedge=28°.
//            This is the apples-to-apples pair for BM_MakeCrystal/pyramid_random.
void BM_ComputeClosedFormPyramid_fixed(benchmark::State& state) {
  float dist[kPrismFaces]{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
  for (auto _ : state) {
    auto r = ComputeClosedFormPyramid(28.0f, 28.0f, 1.0f, 1.0f, 1.0f, dist);
    benchmark::DoNotOptimize(r);
  }
}
BENCHMARK(BM_ComputeClosedFormPyramid_fixed);

void BM_ComputeClosedFormPyramid_random(benchmark::State& state) {
  std::mt19937 rng(0x5EEDu);
  std::normal_distribution<double> h_prs_dist(1.0, 0.2);
  std::normal_distribution<double> h_pyr_dist(0.3, 0.05);
  std::normal_distribution<double> d_noise(1.0, 0.1);
  for (auto _ : state) {
    float dist[kPrismFaces];
    for (float& d : dist) {
      d = static_cast<float>(d_noise(rng));
    }
    const auto h2 = static_cast<float>(h_prs_dist(rng));
    const auto h1 = static_cast<float>(h_pyr_dist(rng));
    const auto h3 = static_cast<float>(h_pyr_dist(rng));
    auto r = ComputeClosedFormPyramid(28.0f, 28.0f, h1, h2, h3, dist);
    benchmark::DoNotOptimize(r);
  }
  state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_ComputeClosedFormPyramid_random);

}  // namespace
