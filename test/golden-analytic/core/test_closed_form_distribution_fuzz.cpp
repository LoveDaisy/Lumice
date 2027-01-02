// Portable distribution sweeps: exact-prism comparisons and closed-form structural invariants.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>
#include <random>
#include <tuple>

#include "core/geo3d.hpp"
#include "core/geo3d_closedform.hpp"
#include "core/math.hpp"
#include "support/exact_prism_oracle.hpp"
#include "support/portable_random.hpp"

namespace lumice {
namespace {

constexpr int kPrismSideCnt = kClosedFormPrismSideCnt;

// Sample counts. Deliberately not the pre-removal 100000/40000: the point of the sweep is to
// resolve a rate, and the rates measured here are percents, not parts-per-million, so a few
// thousand samples put the sampling error an order of magnitude under every ceiling's margin
// while keeping the whole file inside a second. Raising N would buy a tighter estimate of a
// number no gate reads.
constexpr int kPrismSamplesPerTier = 4000;
constexpr int kPyramidSamples = 4000;

// Shape note: this result struct and PyramidFuzzResult below are both "universal-invariant counts +
// oracle comparison counts", differing only in field names and dimensionality (2D corner
// vs 3D vertex/face). Two call sites do not clear this repo's bar for extracting a shared template —
// leave them as they are. If a third closed-form geometry ever needs the same kind of distribution
// fuzz, that is the trigger to fold this shape into one shared counter type instead of copying again.
struct PrismTierResult {
  int drawn = 0;
  int evaluated = 0;    // oracle did not refuse
  int refused = 0;      // int64 guard tripped — not a defect, an input outside the budget
  int mismatch = 0;     // closed form vs exact oracle corner count
  int nonfinite = 0;    // universal invariant: a corner coordinate was not finite
  int ring_broken = 0;  // universal invariant: #present side faces != corner_cnt
};

PrismTierResult RunPrismTier(uint32_t seed, float sigma, int n) {
  PrismTierResult r{};
  std::mt19937 rng(seed);
  for (int s = 0; s < n; ++s) {
    float dist[kPrismSideCnt];
    for (float& d : dist) {
      d = test::PortableGaussianFloat(rng, 1.0f, sigma);
    }
    r.drawn++;

    const auto cf = ComputeClosedFormPrism(1.0f, dist);

    // Universal invariant 1: every emitted corner is a finite number. A non-finite coordinate is
    // the signature of an empty feasible region escaping its guard, and no input makes it legal.
    for (int c = 0; c < cf.corner_cnt; ++c) {
      if (!std::isfinite(cf.corner_x[c]) || !std::isfinite(cf.corner_y[c])) {
        r.nonfinite++;
        break;
      }
    }
    // Universal invariant 2: in a convex cross-section every present side face contributes exactly
    // two corners and every corner is shared by exactly two present side faces, so the two counts
    // are equal. This is pure combinatorics — it cannot be softened by a tolerance.
    int present_sides = 0;
    for (int i = 0; i < kPrismSideCnt; ++i) {
      if (cf.face_present[2 + i]) {
        present_sides++;
      }
    }
    if (present_sides != cf.corner_cnt) {
      r.ring_broken++;
    }

    const auto ex = test_support::ExactPrism(dist);
    if (ex.refused) {
      r.refused++;
      continue;
    }
    r.evaluated++;
    if (cf.corner_cnt != ex.corner_count) {
      r.mismatch++;
    }
  }
  return r;
}

// sigma tiers mirror the gaussian tiers the prism fuzz in test_crystal.cpp sweeps, so the two
// layers describe the same input regimes: 0.15 stays inside the healthy path, 0.80 is deep in the
// near-coincident-corner territory the merge tolerance governs.
struct PrismTier {
  const char* label;
  uint32_t seed;
  float sigma;
  double oracle_ceiling;  // cf vs exact oracle, fraction of evaluated samples
};

TEST(ClosedFormDistributionFuzz, PrismCornerCountTracksTheExactOracleAcrossTheSigmaSweep) {
  static const PrismTier kTiers[] = {
    { "sigma=0.15", 0xD15701u, 0.15f, 0.001 },
    { "sigma=0.30", 0xD15702u, 0.30f, 0.001 },
    { "sigma=0.50", 0xD15703u, 0.50f, 0.001 },
    { "sigma=0.80", 0xD15704u, 0.80f, 0.001 },
  };

  for (const PrismTier& t : kTiers) {
    const PrismTierResult r = RunPrismTier(t.seed, t.sigma, kPrismSamplesPerTier);
    const double rate = (r.evaluated > 0) ? static_cast<double>(r.mismatch) / r.evaluated : 0.0;

    // Universal invariants: exact zero, on purpose. See the file header for why these do not get a
    // ceiling while the comparison below does.
    EXPECT_EQ(r.nonfinite, 0) << t.label << ": closed form emitted a non-finite corner";
    EXPECT_EQ(r.ring_broken, 0) << t.label << ": #present side faces != corner_cnt";

    // Anti-vacuity: a tier that evaluated nothing would satisfy every assertion above.
    EXPECT_GT(r.evaluated, kPrismSamplesPerTier / 2)
        << t.label << ": the oracle refused most of the tier, so this tier asserted almost nothing";

    // The tolerance-mediated comparison. EXPECT_LT, not EXPECT_EQ: the closed form merges
    // near-coincident corners the zero-tolerance integer oracle keeps distinct, so a nonzero rate
    // at wide sigma is the designed behaviour, not a defect.
    EXPECT_LT(rate, t.oracle_ceiling) << t.label
                                      << ": corner-count divergence from the exact oracle rose above its ceiling ("
                                      << r.mismatch << " / " << r.evaluated << ")";
  }
}

struct PyramidFuzzResult {
  int drawn = 0;
  int emitted = 0;        // cf produced at least one present face
  int nonfinite = 0;      // universal: a vertex or plane coefficient was not finite
  int index_oob = 0;      // universal: a face referenced a vertex outside the pool
  int face_ring_bad = 0;  // universal: present face with < 3 vertices, or absent face with any
};

PyramidFuzzResult RunPyramidFuzz(uint32_t seed, int n) {
  PyramidFuzzResult r{};
  std::mt19937 rng(seed);
  for (int s = 0; s < n; ++s) {
    // Wedge angles span the legal range including the extreme-flat tail above 87 degrees, which is
    // where the B-ring defect family lived. Heights cover truncated, apex-reaching and one-sided
    // cones. dist[] carries the same gaussian irregularity the prism tiers use.
    const float upper_alpha = test::PortableUniformFloat(rng, 1.0f, 89.5f);
    const float lower_alpha = test::PortableUniformFloat(rng, 1.0f, 89.5f);
    const float h1 = test::PortableUniformFloat(rng, 0.0f, 1.0f);
    const float h2 = test::PortableUniformFloat(rng, 0.0f, 2.0f);
    const float h3 = test::PortableUniformFloat(rng, 0.0f, 1.0f);
    float dist[kPrismSideCnt];
    for (float& d : dist) {
      d = test::PortableGaussianFloat(rng, 1.0f, 0.3f);
    }
    r.drawn++;

    const auto cf = ComputeClosedFormPyramid(upper_alpha, lower_alpha, h1, h2, h3, dist);

    int present = 0;
    bool bad_nonfinite = false;
    bool bad_index = false;
    bool bad_ring = false;
    for (int i = 0; i < cf.vtx_cnt; ++i) {
      if (!std::isfinite(cf.vtx[i * 3 + 0]) || !std::isfinite(cf.vtx[i * 3 + 1]) || !std::isfinite(cf.vtx[i * 3 + 2])) {
        bad_nonfinite = true;
        break;
      }
    }
    for (int f = 0; f < kClosedFormPyramidFaceCnt; ++f) {
      for (int k = 0; k < 4; ++k) {
        if (!std::isfinite(cf.plane_coef[f * 4 + k])) {
          bad_nonfinite = true;
        }
      }
      if (!cf.face_present[f]) {
        // The struct documents face_vtx_cnt as 0 for an absent face. A stale ring left behind on a
        // dropped face is how a consumer walks vertices that no longer bound anything.
        if (cf.face_vtx_cnt[f] != 0) {
          bad_ring = true;
        }
        continue;
      }
      present++;
      if (cf.face_vtx_cnt[f] < 3) {
        bad_ring = true;
      }
      for (int k = 0; k < cf.face_vtx_cnt[f]; ++k) {
        const int vi = cf.face_vtx[f][k];
        if (vi < 0 || vi >= cf.vtx_cnt) {
          bad_index = true;
        }
      }
    }
    r.nonfinite += bad_nonfinite ? 1 : 0;
    r.index_oob += bad_index ? 1 : 0;
    r.face_ring_bad += bad_ring ? 1 : 0;
    if (present == 0) {
      continue;
    }
    r.emitted++;
  }
  return r;
}

TEST(ClosedFormDistributionFuzz, PyramidStaysStructurallyValidAcrossTheParamSpace) {
  const PyramidFuzzResult r = RunPyramidFuzz(0xD15705u, kPyramidSamples);

  // Universal invariants. These are the propositions the fixed pools also assert, extended here to
  // shapes nobody selected — which is the coverage this file exists to restore. A structurally
  // invalid polyhedron (an apex recorded on every side face, a lost basal face, a face ring
  // pointing outside the vertex pool) is wrong for every input, so zero is the right bar.
  EXPECT_EQ(r.nonfinite, 0) << "closed form emitted a non-finite vertex or plane coefficient";
  EXPECT_EQ(r.index_oob, 0) << "a present face referenced a vertex index outside the pool";
  EXPECT_EQ(r.face_ring_bad, 0) << "a present face carried fewer than 3 vertices, or an absent face carried any";

  // Anti-vacuity: the sweep must reach shapes the evaluator accepts.
  EXPECT_GT(r.emitted, kPyramidSamples / 2) << "most draws produced no present face — the parameter box has drifted "
                                               "off the legal region and this test is asserting almost nothing";
}

}  // namespace
}  // namespace lumice
