// CPU-side parity test for `lm_filter::DeviceFilterCheck` (the CUDA device
// filter matcher in `src/core/shared/filter_shared.h`) against the legacy
// host `FilterSpec::Check`. The shared header compiles into both host C++
// (this test) and CUDA (cuda_trace_backend.cu) via `LM_FN`, so a single
// host-only sweep validates the implementation that the CUDA kernel will run.
//
// AC: scrum-cuda-backend-complete 296.5 task-cuda-filter Step 2 — the review
// pulled this from "可选" to "必须验证" so a filter parity failure on dev49
// can be diagnosed without spinning up an end-to-end Metal/CUDA harness.
//
// Coverage: Raypath / EntryExit / Direction / Crystal / Complex (OR-of-AND of
// Simple sub-specs) — the same five types `BuildDeviceFilterDesc` produces.
// 1M+ raw checks across two AxisDistribution variants and both action modes.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "config/filter_config.hpp"
#include "core/crystal.hpp"
#include "core/def.hpp"
#include "core/device_filter_desc.hpp"
#include "core/filter_spec.hpp"
#include "core/raypath.hpp"
#include "core/shared/filter_shared.h"

namespace lumice {
namespace {

Crystal MakeHexPrism() {
  return Crystal::CreatePrism(1.0f);
}

// d_applicable=true axis (roll fixed, sigma_a non-zero) vs d_applicable=false
// axis (roll uniform, sigma_a meaningless). Same logic the Metal parity
// fixture uses (test_metal_filter_match_parity.mm:MakeDApplicableAxis).
// A filter's P/B are label equivalences, so neither variant has to admit them physically.
AxisDistribution MakeAxis(bool d_applicable) {
  AxisDistribution d{};
  d.azimuth_dist.type = DistributionType::kUniform;
  d.azimuth_dist.spread = 360.0f;
  d.azimuth_dist.center = 0.0f;
  d.latitude_dist.type = DistributionType::kNoRandom;
  d.latitude_dist.center = 90.0f;
  if (d_applicable) {
    d.roll_dist.type = DistributionType::kNoRandom;
    d.roll_dist.center = 30.0f;  // sigma_a=5 per kSigmaARollDeg inverse
    d.roll_dist.spread = 0.0f;
  } else {
    d.roll_dist.type = DistributionType::kUniform;
    d.roll_dist.center = 0.0f;
    d.roll_dist.spread = 360.0f;
  }
  return d;
}

// An ensemble that admits P, B and D physically: uniform azimuth, horizontal c-axis, full-turn
// uniform roll anchored at 30° (sigma_a 5).
AxisDistribution MakeFullEnsembleAxis() {
  AxisDistribution d = MakeAxis(/*d_applicable=*/false);
  d.latitude_dist.center = 0.0f;
  d.roll_dist.center = 30.0f;
  return d;
}

// Roll confined to a 60° window: not a full turn, so detail::IsPApplicable is false (and D with it).
AxisDistribution MakePOffAxis() {
  AxisDistribution d = MakeFullEnsembleAxis();
  d.roll_dist.spread = 60.0f;
  return d;
}

// C-axis tilted 30° above the horizon: the ensemble is not symmetric about it, so
// detail::IsBApplicable is false while P and D keep their full-turn roll.
AxisDistribution MakeBOffAxis() {
  AxisDistribution d = MakeFullEnsembleAxis();
  d.latitude_dist.center = 30.0f;
  return d;
}

FilterConfig MakeComplexConfig(uint8_t symmetry, FilterConfig::Action action,
                               std::vector<std::vector<SimpleFilterParam>> or_clauses) {
  FilterConfig cfg{};
  cfg.symmetry_ = symmetry;
  cfg.action_ = action;
  ComplexFilterParam cp;
  cp.filters_.reserve(or_clauses.size());
  IdType synthetic_id = 0;
  for (auto& clause : or_clauses) {
    std::vector<std::pair<IdType, SimpleFilterParam>> and_terms;
    and_terms.reserve(clause.size());
    for (auto& sp : clause) {
      and_terms.emplace_back(synthetic_id++, std::move(sp));
    }
    cp.filters_.push_back(std::move(and_terms));
  }
  cfg.param_ = std::move(cp);
  return cfg;
}

struct Fixture {
  Crystal crystal;
  AxisDistribution axis;
  std::vector<DeviceFilterDesc> descs;
  // Per-instance GetFn table for the single fixture crystal (== poly_fn with
  // poly_off 0). The former per-(layer,ci) prototype prefix-sum offsets are gone.
  std::vector<uint8_t> getfn;
  std::vector<DeviceFilterDesc> complex_subs;
  // task-device-flat-and-terms: parallel flat AND-term counts buffer,
  // indexed via each Complex parent's `and_terms_start`.
  std::vector<uint8_t> and_term_counts;
  std::vector<FilterConfig> filter_configs;
  std::vector<std::unique_ptr<FilterSpec>> host_specs;
};

Fixture BuildFixture(const Crystal& crystal, const AxisDistribution& axis) {
  Fixture fx;
  fx.crystal = crystal;
  fx.axis = axis;

  auto push = [&](FilterConfig cfg) { fx.filter_configs.push_back(std::move(cfg)); };

  // 0: None
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymNone;
    cfg.action_ = FilterConfig::kFilterIn;
    cfg.param_ = NoneFilterParam{};
    push(cfg);
  }
  // 1: Raypath PBD {3,5}
  {
    FilterConfig cfg{};
    cfg.symmetry_ = static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
    cfg.action_ = FilterConfig::kFilterIn;
    RaypathFilterParam p;
    p.raypath_ = std::vector<IdType>{ 3, 5 };
    cfg.param_ = p;
    push(cfg);
  }
  // 2: Raypath BD {4,6}, action=Out
  {
    FilterConfig cfg{};
    cfg.symmetry_ = static_cast<uint8_t>(FilterConfig::kSymB | FilterConfig::kSymD);
    cfg.action_ = FilterConfig::kFilterOut;
    RaypathFilterParam p;
    p.raypath_ = std::vector<IdType>{ 4, 6 };
    cfg.param_ = p;
    push(cfg);
  }
  // 3: EntryExit (entry=3, exit=5, min_len=2, max_len=4), P
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymP;
    cfg.action_ = FilterConfig::kFilterIn;
    EntryExitFilterParam p;
    p.entry_ = IdType{ 3 };
    p.exit_ = IdType{ 5 };
    p.min_len_ = 2;
    p.max_len_ = 4;
    cfg.param_ = p;
    push(cfg);
  }
  // 4: EntryExit (entry only)
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymNone;
    cfg.action_ = FilterConfig::kFilterIn;
    EntryExitFilterParam p;
    p.entry_ = IdType{ 3 };
    p.min_len_ = 1;
    cfg.param_ = p;
    push(cfg);
  }
  // 5: Direction (forward cone, cos cutoff)
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymNone;
    cfg.action_ = FilterConfig::kFilterIn;
    DirectionFilterParam p;
    p.lon_ = 0.0f;
    p.lat_ = 0.0f;
    p.radii_ = 30.0f;
    cfg.param_ = p;
    push(cfg);
  }
  // 6: Crystal id=7
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymNone;
    cfg.action_ = FilterConfig::kFilterIn;
    CrystalFilterParam p;
    p.crystal_id_ = 7;
    cfg.param_ = p;
    push(cfg);
  }
  // 7: Complex P/Out: OR over two raypath clauses, each 1 AND-term
  {
    RaypathFilterParam a;
    a.raypath_ = std::vector<IdType>{ 3, 5 };
    RaypathFilterParam b;
    b.raypath_ = std::vector<IdType>{ 4, 6 };
    push(MakeComplexConfig(static_cast<uint8_t>(FilterConfig::kSymP), FilterConfig::kFilterOut,
                           { { SimpleFilterParam{ a } }, { SimpleFilterParam{ b } } }));
  }
  // 8: Complex PBD/In: 1 OR × (raypath ∧ crystal_id)
  {
    RaypathFilterParam a;
    a.raypath_ = std::vector<IdType>{ 3, 5 };
    CrystalFilterParam c;
    c.crystal_id_ = 7;
    push(MakeComplexConfig(static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD),
                           FilterConfig::kFilterIn, { { SimpleFilterParam{ a }, SimpleFilterParam{ c } } }));
  }
  // 9: task-device-flat-and-terms — big-OR Complex, 20 OR-clauses × 1 AND
  // (raypath), sweeping realistic hex face pairs. Directly exercises the flat
  // `and_term_counts_buf` path (host-inline array is gone) with a clause count
  // well above the legacy 8-cap. AC1's primary evidence: >8-clause Complex on
  // the shared device matcher must match FilterSpec::Check byte-for-byte.
  {
    std::vector<std::vector<SimpleFilterParam>> or_clauses;
    or_clauses.reserve(20);
    static constexpr std::pair<IdType, IdType> kFacePairs[20] = {
      { 3, 5 }, { 3, 6 }, { 3, 7 }, { 3, 8 }, { 4, 5 }, { 4, 6 }, { 4, 7 }, { 4, 8 }, { 5, 3 }, { 5, 4 },
      { 5, 6 }, { 5, 7 }, { 6, 3 }, { 6, 4 }, { 6, 5 }, { 6, 7 }, { 7, 3 }, { 7, 4 }, { 7, 5 }, { 8, 3 },
    };
    for (const auto& fp : kFacePairs) {
      RaypathFilterParam p;
      p.raypath_ = std::vector<IdType>{ fp.first, fp.second };
      or_clauses.push_back({ SimpleFilterParam{ p } });
    }
    push(MakeComplexConfig(static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD),
                           FilterConfig::kFilterIn, std::move(or_clauses)));
  }

  // 10: Raypath B {13,3} — an upper-cone face, so B has something to swap (13 <-> 23). Only a pyramid
  // draws face 13; on a prism this filter simply never matches, on either side.
  {
    FilterConfig cfg{};
    cfg.symmetry_ = FilterConfig::kSymB;
    cfg.action_ = FilterConfig::kFilterIn;
    RaypathFilterParam p;
    p.raypath_ = std::vector<IdType>{ 13, 3 };
    cfg.param_ = p;
    push(cfg);
  }
  // 11: Raypath PBD {1,5} — a basal face, so B acts on a prism too (1 <-> 2).
  {
    FilterConfig cfg{};
    cfg.symmetry_ = static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
    cfg.action_ = FilterConfig::kFilterIn;
    RaypathFilterParam p;
    p.raypath_ = std::vector<IdType>{ 1, 5 };
    cfg.param_ = p;
    push(cfg);
  }
  // 12: EntryExit PBD (entry=14, exit=6).
  {
    FilterConfig cfg{};
    cfg.symmetry_ = static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
    cfg.action_ = FilterConfig::kFilterIn;
    EntryExitFilterParam p;
    p.entry_ = IdType{ 14 };
    p.exit_ = IdType{ 6 };
    p.min_len_ = 2;
    cfg.param_ = p;
    push(cfg);
  }

  fx.descs.reserve(fx.filter_configs.size());
  fx.host_specs.reserve(fx.filter_configs.size());
  for (const auto& cfg : fx.filter_configs) {
    DeviceFilterDesc desc = detail::BuildDeviceFilterDesc(cfg, fx.crystal, fx.axis);
    if (desc.type == kDeviceFilterTypeComplex) {
      const auto* cp = std::get_if<ComplexFilterParam>(&cfg.param_);
      desc.sub_desc_start = static_cast<uint32_t>(fx.complex_subs.size());
      desc.and_terms_start = static_cast<uint32_t>(fx.and_term_counts.size());
      detail::BuildComplexSubDescs(*cp, fx.crystal, desc, fx.complex_subs, fx.and_term_counts);
    }
    fx.descs.push_back(desc);
    fx.host_specs.push_back(FilterSpec::Create(cfg, fx.crystal, fx.axis));
  }
  fx.getfn = detail::BuildDeviceGetFnBytes(fx.crystal);
  // Pad complex_subs with a dummy entry so the device-side ptr is always
  // valid (mirrors EnsureFilterBuffers' 1-element fallback for layouts with
  // no Complex filter at all — kept defensive here even though our fixture
  // always carries Complex entries).
  if (fx.complex_subs.empty()) {
    fx.complex_subs.push_back(DeviceFilterDesc{});
  }
  if (fx.and_term_counts.empty()) {
    fx.and_term_counts.push_back(0u);
  }
  return fx;
}

// One random ray: raw poly-index path + dir + crystal_config_id + filter
// index. Mirrors the Metal parity fixture's ParityRay so the assertion logic
// stays directly comparable.
struct Ray {
  std::vector<uint8_t> raw_poly;
  std::vector<uint8_t> face_number;
  uint8_t path_len = 0;
  uint16_t crystal_config_id = 0;
  float dir[3] = { 0.0f, 0.0f, 1.0f };
  uint32_t filter_idx = 0;
};

// Distribution adaptors are safe HERE, and the reason is worth stating because it does not
// transfer. Their sample sequences differ between standard libraries from the same seed, so an
// assertion that depends on WHICH samples were drawn is not portable. This generator feeds a
// differential test: every ray it produces goes to both HostCheck and DeviceCheck, and the
// assertion is that the two agree — true for any ray, so the draw selects coverage, not verdict.
// What does change across platforms is which 100000 rays get covered. That is acceptable here
// (three platforms sampling independently covers more, not less) but it means a red on one
// platform need not reproduce on another. Copy this shape only to another differential test; a
// test comparing against a constant needs support/portable_random.hpp instead.
std::vector<Ray> GenerateRays(const Fixture& fx, std::mt19937& rng, size_t n_rays, size_t cap) {
  std::vector<Ray> out;
  out.reserve(n_rays);
  size_t poly_n = fx.crystal.PolygonFaceCount();
  std::uniform_int_distribution<uint32_t> poly_dist(0u, static_cast<uint32_t>(poly_n - 1u));
  std::uniform_int_distribution<uint32_t> len_dist(1u, static_cast<uint32_t>(std::min<size_t>(cap, 5u)));
  std::uniform_int_distribution<uint32_t> filter_dist(0u, static_cast<uint32_t>(fx.descs.size() - 1u));
  std::uniform_int_distribution<uint32_t> cid_dist(0u, 15u);
  std::uniform_real_distribution<float> uni(-1.0f, 1.0f);

  for (size_t i = 0; i < n_rays; ++i) {
    Ray r;
    uint32_t len = len_dist(rng);
    r.path_len = static_cast<uint8_t>(len);
    r.raw_poly.assign(cap, 0);
    r.face_number.assign(cap, 0);
    for (uint32_t k = 0; k < len; ++k) {
      uint32_t pi = poly_dist(rng);
      r.raw_poly[k] = static_cast<uint8_t>(pi);
      r.face_number[k] = fx.getfn[pi];
    }
    r.crystal_config_id = static_cast<uint16_t>(cid_dist(rng));
    float dx = uni(rng), dy = uni(rng), dz = std::abs(uni(rng)) + 0.1f;
    float n = std::sqrt(dx * dx + dy * dy + dz * dz);
    r.dir[0] = dx / n;
    r.dir[1] = dy / n;
    r.dir[2] = dz / n;
    r.filter_idx = filter_dist(rng);
    out.push_back(std::move(r));
  }
  return out;
}

// FilterSpec::Check on (raypath, dir, crystal_config_id). Mirrors
// test_metal_filter_match_parity.mm:HostExpected.
bool HostCheck(const Fixture& fx, const Ray& r) {
  RaySeg ray{};
  ray.d_[0] = r.dir[0];
  ray.d_[1] = r.dir[1];
  ray.d_[2] = r.dir[2];
  ray.crystal_config_id_ = static_cast<IdType>(r.crystal_config_id);
  RaypathRecorder rec{};
  rec.Clear();
  rec.size_ = r.path_len;
  for (uint8_t k = 0; k < r.path_len; ++k) {
    rec.data_[k] = r.face_number[k];
  }
  const FilterSpec* spec = fx.host_specs[r.filter_idx].get();
  return spec->Check(ray, rec, nullptr);
}

bool DeviceCheck(const Fixture& fx, const Ray& r) {
  return lm_filter::DeviceFilterCheck(fx.descs[r.filter_idx], fx.complex_subs.data(), fx.and_term_counts.data(),
                                      r.raw_poly.data(), r.path_len, fx.getfn.data(),
                                      /*poly_off=*/0u, r.dir, static_cast<uint32_t>(r.crystal_config_id));
}

// Host/device disagreements over `n_rays` random rays on one fixture; the first few are reported.
size_t CountMismatches(const Fixture& fx, uint32_t seed, size_t n_rays, const char* label) {
  std::mt19937 rng(seed);
  auto rays = GenerateRays(fx, rng, n_rays, /*cap=*/15);
  size_t mismatch = 0;
  for (const auto& r : rays) {
    bool host_b = HostCheck(fx, r);
    bool dev_b = DeviceCheck(fx, r);
    if (host_b != dev_b) {
      ++mismatch;
      if (mismatch <= 5) {
        ADD_FAILURE() << "DeviceFilterCheck mismatch " << label << " filter_idx=" << r.filter_idx
                      << " path_len=" << static_cast<int>(r.path_len) << " host=" << host_b << " dev=" << dev_b;
      }
    }
  }
  return mismatch;
}

TEST(DeviceFilterCheckHost, RaypathEntryExitDirCrystalComplex_ParityWithFilterSpec) {
  constexpr size_t kPerFixture = 100'000;
  for (int axis_d_app : { 0, 1 }) {
    Fixture fx = BuildFixture(MakeHexPrism(), MakeAxis(axis_d_app != 0));
    const std::string label = "axis_d_app=" + std::to_string(axis_d_app);
    size_t mismatch = CountMismatches(fx, 0xCAFEBABEu + static_cast<uint32_t>(axis_d_app), kPerFixture, label.c_str());
    EXPECT_EQ(mismatch, 0u) << label << " kPerFixture=" << kPerFixture;
  }
}

// The device reduction must match the host one on shapes and ensembles that do NOT physically admit
// P/B/D: a filter reduces under SymmetrySemantics::kLabel on both routes, so neither may narrow to
// the shape (GeometricSymmetry) or to IsPApplicable / IsBApplicable — only D reads the ensemble.
// Shapes cover p_step 3 and 2, a single vertical mirror, and cones that differ; axes cover each
// ensemble condition switched off. LabelGatingIgnoresShapeAndEnsemble below pins the fields.
TEST(DeviceFilterCheckHost, LowSymmetryShapesAndEnsembles_ParityWithFilterSpec) {
  const float three_fold[6]{ 1.0f, 1.2f, 1.0f, 1.2f, 1.0f, 1.2f };
  const float two_fold[6]{ 1.0f, 1.0f, 1.3f, 1.0f, 1.0f, 1.3f };
  const float one_mirror[6]{ 1.0f, 1.2f, 1.3f, 1.3f, 1.2f, 1.0f };
  struct Shape {
    const char* name;
    Crystal crystal;
  };
  const Shape shapes[] = {
    { "regular_prism", MakeHexPrism() },
    { "three_fold_prism", Crystal::CreatePrism(1.0f, three_fold) },
    { "two_fold_prism", Crystal::CreatePrism(1.0f, two_fold) },
    { "one_mirror_prism", Crystal::CreatePrism(1.0f, one_mirror) },
    { "asymmetric_cones", Crystal::CreatePyramid(28.0f, 40.0f, 0.4f, 1.0f, 0.4f) },
    { "three_fold_pyramid", Crystal::CreatePyramid(28.0f, 40.0f, 0.4f, 1.0f, 0.3f, three_fold) },
  };
  struct Ensemble {
    const char* name;
    AxisDistribution axis;
  };
  const Ensemble ensembles[] = {
    { "full_sigma0", MakeAxis(false) },
    { "full_sigma5", MakeFullEnsembleAxis() },
    { "p_off", MakePOffAxis() },
    { "b_off", MakeBOffAxis() },
  };
  ASSERT_TRUE(detail::IsPApplicable(ensembles[1].axis) && detail::IsBApplicable(ensembles[1].axis));
  ASSERT_FALSE(detail::IsPApplicable(ensembles[2].axis)) << "p_off axis no longer switches P off";
  ASSERT_FALSE(detail::IsBApplicable(ensembles[3].axis)) << "b_off axis no longer switches B off";
  ASSERT_TRUE(detail::IsPApplicable(ensembles[3].axis)) << "b_off axis must isolate B";
  std::set<int> p_steps;
  for (size_t i = 1; i < std::size(shapes); i++) {
    EXPECT_NE(shapes[i].crystal.GeomSymmetry(), kFullHexagonalSymmetry) << shapes[i].name << " lost its low symmetry";
    p_steps.insert(shapes[i].crystal.GeomSymmetry().p_step);
  }
  // The device P shift rounds to multiples of p_step; cover more than one non-trivial step.
  EXPECT_TRUE(p_steps.count(2) == 1 && p_steps.count(3) == 1) << "shapes no longer cover p_step 2 and 3";

  constexpr size_t kPerCombo = 100'000;
  uint32_t seed = 0x5EED0625u;
  for (const auto& shape : shapes) {
    for (const auto& ens : ensembles) {
      Fixture fx = BuildFixture(shape.crystal, ens.axis);
      const std::string label = std::string(shape.name) + "/" + ens.name;
      EXPECT_EQ(CountMismatches(fx, seed++, kPerCombo, label.c_str()), 0u) << label;
    }
  }
}

// A filter's device descriptor carries the label regime's gating whatever the crystal's shape and
// orientation ensemble: full D6h shape fields and P/B admitted. Only D's ensemble half (d_applicable
// / sigma_a) follows the axis. The shapes and axes here are ones whose PHYSICAL symmetry lacks P or
// B (a three-fold prism with p_step 2, cones of different heights, a locked roll, a tilted c-axis) —
// the fields must not narrow to any of them.
TEST(DeviceFilterCheckHost, LabelGatingIgnoresShapeAndEnsemble) {
  const float three_fold[6]{ 1.0f, 1.2f, 1.0f, 1.2f, 1.0f, 1.2f };
  const Crystal shapes[] = {
    Crystal::CreatePrism(1.0f, three_fold),
    Crystal::CreatePyramid(28.0f, 40.0f, 0.4f, 1.0f, 0.4f),
  };
  ASSERT_NE(shapes[0].GeomSymmetry(), kFullHexagonalSymmetry);
  ASSERT_FALSE(shapes[1].GeomSymmetry().b_applicable);
  const AxisDistribution axes[] = { MakeAxis(true), MakePOffAxis(), MakeBOffAxis() };
  ASSERT_FALSE(detail::IsPApplicable(axes[0]));
  ASSERT_FALSE(detail::IsBApplicable(axes[0]));

  FilterConfig cfg{};
  cfg.symmetry_ = static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD);
  cfg.action_ = FilterConfig::kFilterIn;
  RaypathFilterParam p;
  p.raypath_ = std::vector<IdType>{ 3, 5 };
  cfg.param_ = p;
  for (const auto& crystal : shapes) {
    for (const auto& axis : axes) {
      const DeviceFilterDesc desc = detail::BuildDeviceFilterDesc(cfg, crystal, axis);
      EXPECT_EQ(desc.shape_p_step, 1);
      EXPECT_EQ(desc.shape_d_mirror_mask, 0x3Fu);
      EXPECT_EQ(desc.shape_b_applicable, 1u);
      EXPECT_EQ(desc.p_applicable, 1u);
      EXPECT_EQ(desc.b_applicable, 1u);
      EXPECT_EQ(desc.d_applicable, detail::IsDApplicable(axis) ? 1u : 0u);
    }
  }
}

TEST(DeviceFilterCheckHost, LongLiteralRaypath16To64ParityWithFilterSpec) {
  const Crystal crystal = MakeHexPrism();
  const auto getfn = detail::BuildDeviceGetFnBytes(crystal);
  std::vector<uint8_t> fn_to_poly(256, 0u);
  for (size_t pi = 0; pi < getfn.size(); ++pi) {
    fn_to_poly[getfn[pi]] = static_cast<uint8_t>(pi);
  }
  const float dir[3]{ 0.0f, 0.0f, 1.0f };
  const AxisDistribution axes[] = { MakeAxis(false), MakeAxis(true) };
  const uint8_t symmetries[] = {
    FilterConfig::kSymNone,
    FilterConfig::kSymP,
    FilterConfig::kSymB,
    FilterConfig::kSymD,
    static_cast<uint8_t>(FilterConfig::kSymP | FilterConfig::kSymB | FilterConfig::kSymD),
  };

  auto check_case = [&](const FilterSpec& spec, const DeviceFilterDesc& desc, const std::vector<IdType>& faces,
                        bool expected_match, const char* kind, size_t len, uint8_t sym, bool is_in) {
    RaypathRecorder rec{};
    rec.Clear();
    uint8_t arena[kMaxHits]{};
    const uint8_t* arena_ptr = nullptr;
    if (faces.size() <= RaypathRecorder::kInlineCap) {
      for (auto fn : faces) {
        rec << fn;
      }
    } else {
      rec.size_ = static_cast<uint8_t>(faces.size());
      rec.overflow_idx_ = 0;
      for (size_t i = 0; i < faces.size(); ++i) {
        arena[i] = static_cast<uint8_t>(faces[i]);
      }
      arena_ptr = arena;
    }
    std::vector<uint8_t> raw_poly(faces.size());
    for (size_t i = 0; i < faces.size(); ++i) {
      raw_poly[i] = fn_to_poly[faces[i]];
    }
    RaySeg ray{};
    ray.d_[2] = 1.0f;
    const bool host = spec.Check(ray, rec, arena_ptr);
    const bool dev = lm_filter::DeviceFilterCheck(desc, nullptr, nullptr, raw_poly.data(),
                                                  static_cast<uint32_t>(raw_poly.size()), getfn.data(), 0u, dir, 0u);
    EXPECT_EQ(host, dev) << kind << " len=" << len << " rec=" << faces.size() << " sym=" << int(sym) << " in=" << is_in;
    EXPECT_EQ(host, expected_match) << kind << " len=" << len << " rec=" << faces.size() << " sym=" << int(sym)
                                    << " in=" << is_in;
  };

  for (size_t len : { 16u, 17u, 32u, 33u, 63u, 64u }) {
    std::vector<IdType> path(len);
    for (size_t i = 0; i < len; ++i) {
      path[i] = static_cast<IdType>(3 + ((i * 5 + 1) % 6));
    }
    path[0] = 1;  // include a basal face so B symmetry changes the canonical representation
    std::vector<IdType> prefix15(path.begin(), path.begin() + 15);
    std::vector<IdType> prefix_short(path.begin(), path.end() - 1);
    std::vector<IdType> mutated = path;
    mutated[len - 1] = (mutated[len - 1] == 3) ? 4 : 3;
    std::vector<IdType> mutated_mid = path;
    mutated_mid[15] = (mutated_mid[15] == 3) ? 4 : 3;

    for (const auto& axis : axes) {
      for (uint8_t sym : symmetries) {
        for (auto action : { FilterConfig::kFilterIn, FilterConfig::kFilterOut }) {
          FilterConfig cfg{};
          cfg.symmetry_ = sym;
          cfg.action_ = action;
          cfg.param_ = SimpleFilterParam{ RaypathFilterParam{ path } };
          auto spec = FilterSpec::Create(cfg, crystal, axis);
          const DeviceFilterDesc desc = detail::BuildDeviceFilterDesc(cfg, crystal, axis);
          const bool is_in = action == FilterConfig::kFilterIn;
          check_case(*spec, desc, path, is_in, "exact", len, sym, is_in);
          check_case(*spec, desc, prefix15, !is_in, "prefix15", len, sym, is_in);
          check_case(*spec, desc, prefix_short, !is_in, "prefix_short", len, sym, is_in);
          check_case(*spec, desc, mutated, !is_in, "mutated_tail", len, sym, is_in);
          check_case(*spec, desc, mutated_mid, !is_in, "mutated_idx15", len, sym, is_in);
        }
      }
    }
  }
}

}  // namespace
}  // namespace lumice
