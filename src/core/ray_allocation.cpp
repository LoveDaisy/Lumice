#include "core/ray_allocation.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numeric>

#include "config/config_compare.hpp"

namespace lumice {

std::unique_ptr<size_t[]> PartitionCrystalRayNum(const std::vector<float>& proportions, size_t ray_num,
                                                 std::vector<double>& carry) {
  auto crystal_cnt = proportions.size();
  auto c_num = std::make_unique<size_t[]>(crystal_cnt);
  assert(carry.size() == crystal_cnt);
  if (crystal_cnt == 0 || ray_num == 0) {
    return c_num;
  }

  // Normalize proportions. The sum is accumulated in double: the shares below
  // are double quotients, and a float sum here made Σshare deviate from 1 by
  // up to the float epsilon relative (e.g. [1.f, 0.2f] → 1 + 1.2e-8). Since a
  // deal conserves carry mass as Σcarry' = Σcarry + (Σshare − 1)·ray_num, that
  // deviation pumped |Σcarry| by ~1e-4·ray_num/8192 per batch. Once carry went
  // persistent across batches (LampRayAllocation, and every backend batch loop
  // that keeps carry), the pump had no per-batch reset to hide it: it drove
  // deficit past the entry count (out-of-bounds partial_sort, ASan-confirmed
  // at ~30.2M cumulative roots for [1.f, 0.2f] at 8192 rays/batch) and starved
  // rare entries by trapping whole drift rays in a grant/reclaim vortex
  // ([1.f, 5e-8f] dealt 1 ray where 2.097 had accumulated). Double sums reduce
  // the per-batch drift to the double rounding floor (~1e-12 per deal), so
  // Σcarry stays fractional for any physically reachable run length.
  double total_prop = 0.0;
  for (size_t ci = 0; ci < crystal_cnt; ci++) {
    total_prop += static_cast<double>(std::max(0.0f, proportions[ci]));
  }
  if (total_prop <= 0.0) {
    return c_num;
  }

  // Per-crystal carry with largest-remainder correction.
  // Each crystal independently accumulates its fractional remainder in carry[ci].
  // All crystals use floor(ideal) first, then the difference (ray_num - assigned)
  // is distributed by largest-remainder to guarantee exact total.
  // Note: carry[ci] can be negative after deficit correction (a "debt" that is repaid
  // in subsequent batches). We clamp ideal to 0 before casting to size_t to avoid UB.
  size_t assigned = 0;
  for (size_t ci = 0; ci < crystal_cnt; ci++) {
    double ideal = carry[ci] + (static_cast<double>(std::max(0.0f, proportions[ci])) / total_prop) * ray_num;
    auto alloc = static_cast<size_t>(std::max(0.0, ideal));  // Clamp: negative ideal → 0 alloc
    carry[ci] = ideal - static_cast<double>(alloc);
    c_num[ci] = alloc;
    assigned += alloc;
  }

  // Largest-remainder correction: distribute deficit or surplus. Both branches
  // run until the batch total is exactly ray_num — an entry may receive or
  // give back several rays, and neither branch may exit early, because a deal
  // that ends short of ray_num loses rays and one that overshoots corrupts the
  // conserved carry mass by the difference.
  if (assigned != ray_num) {
    std::vector<size_t> idx(crystal_cnt);
    std::iota(idx.begin(), idx.end(), 0);

    if (assigned < ray_num) {
      // Deficit: give extra rays to crystals with largest carry (closest to rounding up).
      // Exact normalization keeps deficit <= crystal_cnt (each floor loses less
      // than one ray and the conserved Σcarry stays near zero), so the loop
      // below normally runs a single pass; the loop itself plus the
      // crystal_cnt-bounded partial_sort extent are the by-construction safety
      // net — no state, however drifted, can form an out-of-bounds iterator or
      // end the deal short of ray_num.
      size_t deficit = ray_num - assigned;
      while (deficit > 0) {
        const size_t grant = std::min(deficit, crystal_cnt);
        std::partial_sort(idx.begin(), idx.begin() + grant, idx.end(),
                          [&carry](size_t a, size_t b) { return carry[a] != carry[b] ? carry[a] > carry[b] : a < b; });
        for (size_t i = 0; i < grant; i++) {
          c_num[idx[i]]++;
          carry[idx[i]] -= 1.0;
        }
        deficit -= grant;
      }
    } else {
      // Surplus: the floor pass over-issued because entries whose due was
      // negative (they are ahead of their cumulative quota) were clamped to
      // zero, while ray_num must still be met exactly. Someone dealt this
      // batch gives rays back, and every candidate received at most its due
      // (base = floor(due)), so a reclaim always pushes its target one ray
      // past the one-ray cumulative bound — the branch's only real freedom is
      // who pays. Rank candidates by ascending carry_before / (share ·
      // ray_num): negative carry means the entry is cumulatively over its
      // quota and gives back first, and the share scale keeps rare entries
      // out of the line of fire — a reclaimed ray is a many-batch burden for
      // an entry dealt a fraction of a ray per batch, roughly one batch for
      // an entry dealt most of the batch. Ranking by the within-batch
      // fractional part instead (the pre-2026-12 behavior) handed the ray to
      // a rare entry that had just floored up to its quota and left it more
      // than one ray behind. Each candidate surrenders at most one ray while
      // candidates remain; only if the surplus outlasts them does the walk
      // take several rays from one entry in the same order, because the
      // batch-total exactness is absolute. A single-take target lands at
      // carry in [1, 2) and is repaid structurally: carry > 1 raises the next
      // deal's floor(carry + share*ray_num) to >= 1, so the floor pass itself
      // returns the ray with no grant luck involved.
      size_t surplus = assigned - ray_num;
      // Rank by ascending pre-deal carry / (share · ray_num). The pre-deal
      // carry (the cumulative-deviation ledger, quota − dealt) is recovered
      // from the post-floor state by carry + alloc − share·ray_num — exact up
      // to one double rounding for every reclaim candidate (alloc > 0), and
      // recomputed here so the hot path allocates nothing extra. Negative
      // carry means the entry is cumulatively over its quota and gives back
      // first; the share scale keeps rare entries out of the line of fire — a
      // reclaimed ray is a many-batch burden for an entry dealt a fraction of
      // a ray per batch, roughly one batch for an entry dealt most of the
      // batch. Ranking by the within-batch fractional part instead (the
      // pre-2026-12 behavior) handed the ray to a rare entry that had just
      // floored up to its quota and left it more than one ray behind. Each
      // candidate surrenders at most one ray while candidates remain; only if
      // the surplus outlasts them does the walk take several rays from one
      // entry in the same order, because the batch-total exactness is
      // absolute. A single-take target lands at carry in [1, 2) and is repaid
      // structurally: carry > 1 raises the next deal's
      // floor(carry + share*ray_num) to >= 1, so the floor pass itself returns
      // the ray with no grant luck involved.
      const auto burden_rank = [&](size_t a, size_t b) {
        const auto burden = [&](size_t ci) {
          const double weight = static_cast<double>(std::max(0.0f, proportions[ci]));
          if (weight <= 0.0) {
            return 0.0;
          }
          const double batch_quota = weight / total_prop * static_cast<double>(ray_num);
          return (carry[ci] + static_cast<double>(c_num[ci]) - batch_quota) / batch_quota;
        };
        const double burden_a = burden(a);
        const double burden_b = burden(b);
        return burden_a != burden_b ? burden_a < burden_b : a < b;
      };
      std::sort(idx.begin(), idx.end(), burden_rank);
      for (size_t i = 0; i < crystal_cnt && surplus > 0; i++) {
        const size_t take = std::min(surplus, std::min(c_num[idx[i]], size_t{ 1 }));
        if (take == 0) {
          continue;
        }
        c_num[idx[i]] -= take;
        carry[idx[i]] += static_cast<double>(take);
        surplus -= take;
      }
      for (size_t i = 0; i < crystal_cnt && surplus > 0; i++) {
        const size_t take = std::min(surplus, c_num[idx[i]]);
        c_num[idx[i]] -= take;
        carry[idx[i]] += static_cast<double>(take);
        surplus -= take;
      }
    }
  }

#ifndef NDEBUG
  {
    // Post-condition, debug builds only: the deal is exact and no carry debt
    // escaped the bounded range. A violation means the algorithm above broke
    // its own contract; production keeps the deal (the branches cannot exit
    // early) and the asserts only make the failure loud in tests.
    size_t total = 0;
    for (size_t ci = 0; ci < crystal_cnt; ci++) {
      total += c_num[ci];
    }
    assert(total == ray_num && "PartitionCrystalRayNum must deal exactly ray_num rays");
    for (size_t ci = 0; ci < crystal_cnt; ci++) {
      assert(carry[ci] >= -(static_cast<double>(crystal_cnt) + 2.0) && "carry debt escaped the bounded range");
      assert(carry[ci] < static_cast<double>(crystal_cnt) + 2.0 && "carry credit escaped the bounded range");
    }
  }
#endif

  return c_num;
}


std::vector<float> ComputeRayAllocationCorrection(const std::vector<float>& p, const std::vector<float>& q) {
  assert(p.size() == q.size());
  const size_t n = p.size();
  std::vector<float> correction(n, 1.0f);
  double total_p = 0.0;
  double total_q = 0.0;
  for (size_t i = 0; i < n; i++) {
    total_p += std::max(0.0f, p[i]);
    total_q += std::max(0.0f, q[i]);
  }
  if (total_q <= 0.0) {
    return correction;  // nothing is dealt; nothing is read
  }
  if (total_p <= 0.0) {
    // Some entry was dealt real rays (total_q > 0) while every entry's energy
    // share is zero — e.g. a q epsilon floor (537.3) raised q above 0 on a
    // layer whose crystal_proportion_ is entirely 0. Those rays must
    // contribute zero energy, the same as the already-tested single-entry
    // p_i == 0 case, not the identity correction: 1.0f here would inject the
    // nominal weight for entries the scene declared as carrying none.
    std::fill(correction.begin(), correction.end(), 0.0f);
    return correction;
  }
  for (size_t i = 0; i < n; i++) {
    if (q[i] <= 0.0f) {
      continue;  // dealt no rays: slot never read, keep the finite 1.0f
    }
    const double share_p = static_cast<double>(std::max(0.0f, p[i])) / total_p;
    const double share_q = static_cast<double>(q[i]) / total_q;
    correction[i] = static_cast<float>(share_p / share_q);
  }
  return correction;
}


double AccumulateFirstLayerEmittedRayEquivalentDelta(const size_t* crystal_ray_num,
                                                     const std::vector<float>& corrections, size_t count) {
  double delta = 0.0;
  for (size_t ci = 0; ci < count; ci++) {
    delta += static_cast<double>(crystal_ray_num[ci]) * (static_cast<double>(corrections[ci]) - 1.0);
  }
  return delta;
}


LayerRayAllocation ResolveLayerRayAllocation(SceneConfig::RayAllocationMode mode, const MsInfo& layer,
                                             const std::vector<float>* q_for_layer) {
  LayerRayAllocation out;
  const size_t n = layer.setting_.size();
  out.partition_weights.reserve(n);
  for (const auto& s : layer.setting_) {
    out.partition_weights.push_back(s.crystal_proportion_);
  }
  const bool delivered = (mode == SceneConfig::RayAllocationMode::kAdaptive) && q_for_layer != nullptr;
  if (!delivered) {
    out.corrections.assign(n, 1.0f);
    return out;
  }
  assert(q_for_layer->size() == n && "q snapshot row does not match the layer's entry count");
  out.corrections = ComputeRayAllocationCorrection(out.partition_weights, *q_for_layer);
  out.partition_weights = *q_for_layer;
  out.adaptive = true;
  return out;
}


std::vector<float> ComputeAdaptiveRayAllocationWeights(const std::vector<float>& p,
                                                       const std::vector<RayAllocationEntryTally>& stats) {
  assert(p.size() == stats.size());
  const size_t n = p.size();
  std::vector<float> q(n, 0.0f);
  size_t live = 0;
  double sum_p = 0.0;
  for (size_t i = 0; i < n; i++) {
    if (p[i] > 0.0f) {
      live++;
      sum_p += static_cast<double>(p[i]);
    }
  }
  if (live == 0) {
    return q;  // nothing is dealt on this layer under p either
  }
  // With no competing entry the normalized share is known even if a
  // diagnostic moment is out of range. Never divide that moment by itself.
  if (n == 1) {
    q[0] = 1.0f;
    return q;
  }
  // raw_i = p_i · √(E[e²]_i), E[e²]_i estimated per DEALT ray (silent rays count
  // as e = 0, which is what Σw² / rays already says).
  std::vector<double> raw(n, 0.0);
  double total = 0.0;
  for (size_t i = 0; i < n; i++) {
    if (p[i] <= 0.0f || stats[i].rays == 0 || stats[i].sum_w2 <= 0.0) {
      continue;
    }
    raw[i] = static_cast<double>(p[i]) * std::sqrt(stats[i].sum_w2 / static_cast<double>(stats[i].rays));
    total += raw[i];
  }
  const double floor = 0.01 / static_cast<double>(live);
  for (size_t i = 0; i < n; i++) {
    if (p[i] <= 0.0f) {
      continue;  // q_i == 0: never floored, never dealt
    }
    if (total <= 0.0) {
      q[i] = static_cast<float>(floor);  // nothing measured yet: the uniform cold-start deal
      continue;
    }
    const double share = raw[i] / total;
    const double relative_floor = static_cast<double>(p[i]) / sum_p / kRayAllocationRelativeFloorRatio;
    q[i] = static_cast<float>(std::max({ share, relative_floor, floor }));
  }
  return q;
}


RayAllocationOnline::RayAllocationOnline(const SceneConfig& scene) {
  p_.resize(scene.ms_.size());
  cumulative_.resize(scene.ms_.size());
  auto snapshot = std::make_shared<RayAllocationSnapshot>();
  snapshot->q.resize(scene.ms_.size());
  for (size_t mi = 0; mi < scene.ms_.size(); mi++) {
    const auto& layer = scene.ms_[mi].setting_;
    p_[mi].reserve(layer.size());
    for (const auto& s : layer) {
      p_[mi].push_back(s.crystal_proportion_);
    }
    cumulative_[mi].assign(layer.size(), RayAllocationEntryTally{});
    // Cold start: with nothing measured every raw_i is 0 and competing entries
    // land on the floor together — a uniform deal, from the one formula.
    snapshot->q[mi] = ComputeAdaptiveRayAllocationWeights(p_[mi], cumulative_[mi]);
  }
  current_ = std::move(snapshot);
}


std::shared_ptr<const RayAllocationSnapshot> RayAllocationOnline::Load() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return current_;
}


bool RayAllocationOnline::Accumulate(const RayAllocationTally& delta) {
  if (delta.empty()) {
    return false;
  }
  assert(delta.size() == cumulative_.size() && "tally layer count does not match the scene");
  std::lock_guard<std::mutex> lock(mutex_);
  auto snapshot = std::make_shared<RayAllocationSnapshot>();
  snapshot->q.resize(cumulative_.size());
  for (size_t mi = 0; mi < cumulative_.size(); mi++) {
    assert(delta[mi].size() == cumulative_[mi].size() && "tally entry count does not match the layer");
    for (size_t ci = 0; ci < cumulative_[mi].size(); ci++) {
      cumulative_[mi][ci] += delta[mi][ci];
    }
    snapshot->q[mi] = ComputeAdaptiveRayAllocationWeights(p_[mi], cumulative_[mi]);
  }
  current_ = std::move(snapshot);
  size_t layer0_rays = 0;
  if (!cumulative_.empty()) {
    for (const auto& e : cumulative_[0]) {
      layer0_rays += e.rays;
    }
  }
  bool milestone = false;
  while (layer0_rays >= next_log_rays_) {
    next_log_rays_ *= 2;
    milestone = true;
  }
  return milestone;
}


RayAllocationTally RayAllocationOnline::Cumulative() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cumulative_;
}


void LogRayAllocationState(Logger& logger, const RayAllocationOnline& online, const char* prefix) {
  const auto snapshot = online.Load();
  const auto cumulative = online.Cumulative();
  const auto& p = online.Proportions();
  for (size_t mi = 0; mi < p.size(); mi++) {
    // Reported as shares of the layer (Σq = 1 over the live entries), so the
    // number reads directly against the proportion's own share.
    double total_q = 0.0;
    for (float q : snapshot->q[mi]) {
      total_q += q;
    }
    for (size_t ci = 0; ci < p[mi].size(); ci++) {
      const double share = total_q > 0.0 ? snapshot->q[mi][ci] / total_q : 0.0;
      ILOG_INFO(logger, "{}: layer {} entry {}: p={:.4g} q={:.4g} rays={} sum_w={:.4g} sum_w2={:.4g}", prefix, mi, ci,
                p[mi][ci], share, cumulative[mi][ci].rays, cumulative[mi][ci].sum_w, cumulative[mi][ci].sum_w2);
    }
  }
}


namespace {

// The fields the online tally does not depend on, masked to one value so that the
// scene equality compares everything else. See RayAllocationInputsChanged.
SceneConfig MaskRayAllocationIndifferentFields(const SceneConfig& scene) {
  SceneConfig masked = scene;
  for (auto& layer : masked.ms_)
    for (auto& entry : layer.setting_)
      entry.population_ = 0;
  masked.ray_num_ = 0;
  masked.geom_clock_ = 0;
  masked.ray_allocation_ = SceneConfig::RayAllocationMode::kProportional;
  return masked;
}

}  // namespace


bool RayAllocationInputsChanged(const SceneConfig& previous, const SceneConfig& next) {
  return !(MaskRayAllocationIndifferentFields(previous) == MaskRayAllocationIndifferentFields(next));
}


LayerRayDeal DealLayerRays(SceneConfig::RayAllocationMode mode, const MsInfo& layer,
                           const std::vector<float>* q_for_layer, size_t ray_num, std::vector<double>& carry,
                           bool first_layer) {
  LayerRayDeal deal;
  deal.allocation = ResolveLayerRayAllocation(mode, layer, q_for_layer);
  deal.counts = PartitionCrystalRayNum(deal.allocation.partition_weights, ray_num, carry);
  if (first_layer) {
    deal.emitted_equivalent_delta = AccumulateFirstLayerEmittedRayEquivalentDelta(
        deal.counts.get(), deal.allocation.corrections, layer.setting_.size());
  }
  return deal;
}


LayerRayDeal LampRayAllocation::Deal(SceneConfig::RayAllocationMode mode, const MsInfo& layer,
                                     const std::vector<float>* q_for_layer, size_t ray_num, size_t line) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (carry_.size() <= line) {
    carry_.resize(line + 1);
  }
  auto& carry = carry_[line];
  if (carry.size() != layer.setting_.size()) {
    carry.assign(layer.setting_.size(), 0.0);
  }
  return DealLayerRays(mode, layer, q_for_layer, ray_num, carry, true);
}

}  // namespace lumice
