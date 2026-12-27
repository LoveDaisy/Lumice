#ifndef CORE_RAY_ALLOCATION_H_
#define CORE_RAY_ALLOCATION_H_

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

#include "config/proj_config.hpp"
#include "core/shared/ray_allocation_shared.hpp"
#include "util/logger.hpp"

namespace lumice {

// The online authority of one adaptive scene's ray allocation: the cumulative
// per-(layer, entry) tally every batch of every worker adds into, and the
// immutable q snapshot derived from it that the next batch deals by. One object
// per committed adaptive scene, owned by the server and bound into every SimBatch
// of that scene (SimBatch::ray_alloc_online_). Both scene publishers bind one —
// a render commit and an analysis submission — off the same scene field; the
// analysis starts cold on every submission where the render may carry its tally
// across a recommit (doc/archive/raypath-analysis-panel.md §10).
//
// Two operations, both thread-safe, both O(entries):
//   Load()       — the snapshot to deal the NEXT batch by. Never null: the
//                  constructor publishes the cold-start deal (uniform over the
//                  p_i > 0 entries of each layer — the √K-bounded worst case the
//                  design chose over dealing by p, whose small-sample estimate
//                  of a rare entry is exactly what a pilot got wrong).
//   Accumulate() — add one batch's tally, recompute every layer's q from the
//                  CUMULATIVE tally (ComputeAdaptiveRayAllocationWeights, floor
//                  included) and publish a fresh snapshot. Cumulative rather
//                  than EMA on purpose: within a run the statistic is
//                  stationary, so the running total is the best estimate at
//                  every point and converges monotonically.
//
// Unbiasedness rests on the order of those two calls inside a batch: a batch
// Loads once at its start, traces and charges under that q, and only then
// Accumulates its own tally — so the q a ray is corrected by depends only on
// batches that finished before it was born (conditionally unbiased, batch by
// batch). Workers merge through the object's own mutex; the server neither
// reads nor writes the tally while workers run.
class RayAllocationOnline {
 public:
  explicit RayAllocationOnline(const SceneConfig& scene);

  std::shared_ptr<const RayAllocationSnapshot> Load() const;
  // `delta` must be shaped like the scene this object was built for; a batch
  // whose tally is empty (nothing dealt) is a no-op. Returns true when a
  // log milestone was crossed — the caller decides what to do with it.
  bool Accumulate(const RayAllocationTally& delta);

  // A copy of the cumulative tally and of what it last published, for the log
  // line and for tests. The energy shares the object was built with are what
  // the q it publishes are relative to.
  RayAllocationTally Cumulative() const;
  const std::vector<std::vector<float>>& Proportions() const { return p_; }

 private:
  std::vector<std::vector<float>> p_;  // [mi][ci], crystal_proportion_
  mutable std::mutex mutex_;
  RayAllocationTally cumulative_;
  std::shared_ptr<const RayAllocationSnapshot> current_;
  // Log cadence: a milestone is crossed when the first layer's cumulative dealt
  // count passes the next power of two (bounded to O(log N) lines per run).
  size_t next_log_rays_ = 1;
};

// Distributes ray_num rays across crystals proportionally using per-crystal carry with
// largest-remainder correction. carry[ci] accumulates fractional remainders across calls,
// enabling fair allocation for crystals with proportion * ray_num < 1.
// Caller must ensure carry.size() == proportions.size(). Returns array with exact sum == ray_num.
//
// Precision and conservation contract (bound to persistent carry):
//  - Proportions are normalized in double; the shares a deal hands out sum to
//    1 up to the double rounding floor, so each deal conserves carry mass as
//    Σcarry' = Σcarry + (Σshare − 1)·ray_num and Σcarry stays fractional for
//    any physically reachable run length. (A float sum here made Σshare miss
//    1 by ~1e-8 relative; with carry kept across batches — LampRayAllocation,
//    every backend batch loop — that pumped Σcarry by ~1e-4·ray_num/8192 per
//    deal, drove deficit past the entry count, and starved rare entries.)
//  - Both correction branches run until the batch total is exactly ray_num;
//    neither truncates. The deficit branch bounds its partial_sort by the
//    entry count (no state can form an out-of-bounds iterator) and the
//    surplus branch reclaims up to each entry's own allocation.
//  - carry[ci] IS the entry's cumulative deviation quota_i − cum_i (quota_i =
//    share_i · total_roots over the run), so the telescoped identity
//      cum_i = share_i · total_roots − carry_i(final)
//    holds exactly. A deal without surplus keeps every entry within one ray
//    of its quota: floor remainders are [0, 1), deficit grants land in
//    (−1, 0), clamped negative dues stay in (−1, 0).
//  - The surplus branch fires only when entries ahead of their quota were
//    clamped to zero and their clamped mass exceeds the batch's fractional
//    mass; it must then hand rays back — possibly several, since the clamped
//    mass is not capped at one ray. Rays are surrendered one at a time: after
//    each surrender the candidates are re-ranked by the relative burden the
//    surrender leaves behind, (carry + 1) / (share · ray_num) with carry the
//    cumulative-deviation ledger (quota − dealt) as of that moment, and the
//    next ray goes to the least-burdened candidate. A dominant entry
//    therefore absorbs consecutive reclaims (each surrendered ray raises its
//    burden by only 1/(share·ray_num)), while an entry dealt a fraction of a
//    ray per batch jumps past burden 1 with the first ray it gives up and is
//    not retaken while a larger-share entry remains less burdened. A reclaim
//    books its ray as carry credit; the next deal's floor pass pays credits
//    out (floor(carry + share·ray_num) rises one-for-one), but a later deal
//    that overshoots again may reclaim the paid credit — always by the same
//    least-burden rule. Repayment therefore follows the cumulative ledger,
//    not a fixed one-deal deadline; what the ledger guarantees is that a
//    surrendered ray is owed, never lost. Per-entry carry stays in
//    [−1, entry_count + 2), and cumulative counts track quota to within one
//    ray at every prefix on any batch whose floor pass does not overshoot;
//    an overshooting batch moves the deviation of the reclaim's payer (and
//    of an entry repaid-then-reclaimed by a same-batch surplus) past the
//    one-ray bound by the surrendered-ray count — the tightest contract that
//    holds, since Σ_i(quota_i − cum_i) = 0 makes strictly keeping every entry
//    inside one ray at every prefix impossible under exact batch totals with
//    non-negative deals (the durable tests in test_simulator.cpp assert it,
//    including a multi-ray overshoot where taking one ray per candidate — or
//    ranking by within-batch fractional part — pushed a rare entry 1.04 rays
//    past its quota while the dominant entry could have paid both).
std::unique_ptr<size_t[]> PartitionCrystalRayNum(const std::vector<float>& proportions, size_t ray_num,
                                                 std::vector<double>& carry);

// Per-entry weight correction for dealing a layer's rays by `q` while the energy shares are
// `p`: correction_i = (p_i/ΣP) / (q_i/ΣQ), with ΣP = Σ max(0, p_i) and ΣQ = Σ max(0, q_i) —
// the same normalization PartitionCrystalRayNum applies to whatever it is handed, so the two
// agree entry for entry and Σ_i n_i · w · correction_i == N · w up to the partition's ±1-ray
// rounding, whatever raw scale `p` and `q` arrive in. Comparing the raw ratio p_i/q_i instead
// would fold a constant ΣP/ΣQ into every ray whenever the two vectors are not on the same
// scale — a global brightness bias, not a rounding error, and one a ±1-ray tolerance would
// not catch.
// An entry with q_i <= 0 is dealt no rays by PartitionCrystalRayNum, so its correction is
// never read; it is returned as 1.0f so the unread slot holds a finite value rather than a
// 0/0 NaN. Precondition: p.size() == q.size(). The single owner of this formula — every
// backend consumes the vector, none re-derives it.
std::vector<float> ComputeRayAllocationCorrection(const std::vector<float>& p, const std::vector<float>& q);

// The single owner of the first layer's Σ_ci n_ci · (correction_ci − 1) formula that feeds
// emitted_ray_equivalent / emitted_ray_equivalent_delta_this_batch_ (see the comment at the
// call site in simulator.cpp for why the (correction - 1) shape matters). `crystal_ray_num`
// must have at least `count` entries; `corrections` must have at least `count` entries too —
// both hold for every call site, which all derive `count` from the same ms_info.setting_.size()
// used to build both arrays. Every first_ms accumulation site (legacy Simulator,
// CpuTraceBackend, MetalTraceBackend, CudaTraceBackend) calls this rather than re-deriving the
// sum inline, so it enjoys the same single-authority status as ComputeRayAllocationCorrection.
double AccumulateFirstLayerEmittedRayEquivalentDelta(const size_t* crystal_ray_num,
                                                     const std::vector<float>& corrections, size_t count);

// What one MS layer's ray partition and per-entry weight correction are, resolved from the
// scene's allocation mode and the layer's entries. `partition_weights` is what
// PartitionCrystalRayNum is handed — p_i (ScatteringSetting::crystal_proportion_) under
// kProportional, q_i under a delivered kAdaptive layer. Named distinctly from `proportions`
// (the scene's crystal_proportion_, always an energy share) precisely because this field's
// dimension is mode-dependent: reusing that name here would make one identifier stand for two
// different quantities, which is exactly the p_i/q_i conflation this task exists to undo.
// `corrections` is what each ray born into entry ci is multiplied by.
struct LayerRayAllocation {
  std::vector<float> partition_weights;
  std::vector<float> corrections;
  // True when the layer is dealt by q (kAdaptive AND a snapshot was delivered). What a
  // backend gates its tally on: a layer dealt by p has nothing to measure for.
  bool adaptive = false;
};

// The one place that decides whether a layer deals by p or by q. `q_for_layer` is the
// layer's row of the RayAllocationSnapshot the batch Loaded (its size must equal the
// layer's entry count), or nullptr when no snapshot was delivered — every proportional
// scene, and every analysis session, whose SimBatch binds no RayAllocationOnline.
// kProportional, or kAdaptive with no snapshot, deals by crystal_proportion_ with every
// correction exactly 1.0f — the multiply is then an IEEE identity and the layer is
// bit-for-bit what it was before the mode existed. Delivery is all-or-nothing per LAYER
// by construction (a snapshot carries every entry of every layer); there is no "partly
// adaptive" layer.
LayerRayAllocation ResolveLayerRayAllocation(SceneConfig::RayAllocationMode mode, const MsInfo& layer,
                                             const std::vector<float>* q_for_layer);

// R in the relative floor of ComputeAdaptiveRayAllocationWeights: a live entry is
// never dealt less than 1/R of its proportional share. Hard-coded on purpose — a
// correctness guard, not a user knob.
inline constexpr double kRayAllocationRelativeFloorRatio = 2.0;

// The q one layer is dealt by, from its energy shares `p` (crystal_proportion_) and
// the cumulative tally of the same layer (`stats.size() == p.size()`). Neyman
// allocation with two floors:
//   q_i = 0                                              if p_i <= 0   (a switched-off entry stays off)
//   q_i = 1                                              if the only entry is positive
//   q_i = 0.01 / K                                       if Σraw == 0  (cold start: uniform)
//   q_i = max(raw_i / Σraw, p_norm_i / R, 0.01 / K)      otherwise
// with raw_i = p_i · √(Σw²_i / rays_i), p_norm_i = p_i / Σ_{p_j > 0} p_j, R =
// kRayAllocationRelativeFloorRatio, and K the number of p_i > 0 entries — the entries
// the floors are FOR; a p_i = 0 entry is not a share either floor divides among.
//
// The relative floor p_norm_i / R: Neyman on its own pushes a rare-but-ordinary-energy
// entry BELOW its proportional share (E[e²] carries the hit rate once more than E[e]
// does). A filter_in entry whose narrow raypath almost never passes is exactly that
// entry, and the arc it draws is the only place its rays land — so Neyman, which
// minimizes the whole frame's summed variance, starved the one feature that entry
// exists to draw (a Parry arc measured 2.6× noisier than under proportional). The
// floor only binds where Neyman dealt an entry less than 1/R of p_norm_i; an entry
// Neyman RAISES above p_norm_i is never floored (p_norm_i / R ≤ p_norm_i ≤ share_i).
// It is not free for that entry, though: q is normalized downstream, so every unit
// the floor adds elsewhere dilutes the unfloored entries by 1/Σq. The dilution is
// bounded — the floors lift Σq by at most Σ p_norm_i / R + K · 0.01 / K = 1/R + 0.01,
// so an unfloored entry keeps at least 1 / (1 + 1/R + 0.01) of its Neyman share:
// about 2/3 at R = 2, i.e. its variance grows by at most about 1.5×.
//
// Known limitation — the floor is keyed on the declared p, not on what the entry
// draws, and no per-entry scalar can tell apart the two filter_in shapes it meets:
// an entry whose rare output is concentrated on a narrow feature the user is looking
// at (the Parry arc above), and one whose rare output is spread so thin it is never
// visible (ray_allocation_skewed_adaptive.json: p = 0.99, output ~3e-6 of the frame).
// Both read "large p, small energy per ray" in p, E[e] and E[e²] alike, so the floor
// protects both, and in the second case it only dilutes the visible entry (measured
// 1.17× noisier there at R = 2). The quantity that does separate them is spatial
// concentration — per-pixel relative variance — which a per-entry tally does not
// carry; an allocation target built on it is the follow-up direction, not something
// this floor solves.
//
// The absolute floor 0.01 / K is what keeps an entry the tally saw no exit from
// alive: without it such an entry would be dealt nothing for the rest of the run — a
// fixed point nothing escapes (see the starvation test). The relative floor covers
// the same case whenever p_norm_i / R > 0.01 / K; the absolute one still binds for a
// tiny-p entry. The vector is returned unnormalized past the floors:
// PartitionCrystalRayNum and ComputeRayAllocationCorrection normalize whatever they
// are handed, and the same Σ is what both see, so the charge stays unbiased whatever
// the floors did. An entry with rays_i == 0 has raw_i = 0 (nothing was measured, so
// nothing is claimed); when every raw_i is 0 the live entries are dealt uniformly at
// the absolute floor — the cold-start deal, before any batch has been measured (the
// relative floor is deliberately NOT applied there: it would turn the cold start into
// a deal by p, which is what the uniform start was chosen over).
std::vector<float> ComputeAdaptiveRayAllocationWeights(const std::vector<float>& p,
                                                       const std::vector<RayAllocationEntryTally>& stats);

// Whether a newly committed scene needs its online tally started over. True when
// anything the tally can depend on differs between the two scenes; false when
// only the fields it is indifferent to differ — ray_num_, geom_clock_ and the
// ray_allocation_ mode itself. Implemented by comparing the two scenes with the
// one SceneConfig equality this tree has (config_compare.hpp) after masking exactly
// those fields, rather than by a second list of the fields that DO matter: a scene
// field added later is therefore compared by default, which errs toward one extra
// cold start, never toward a stale q. CommitConfig is a high-frequency path (the
// GUI recommits every 70ms while a slider drags), and a recommit that changed
// nothing the statistic reads must carry the accumulated tally forward rather than
// throw it away.
bool RayAllocationInputsChanged(const SceneConfig& previous, const SceneConfig& next);

// The one writer of the `<prefix>: layer L entry E: p=… q=… rays=…` line, one per
// (layer, entry): q is reported as the layer's SHARE (Σ over live entries = 1) so
// it reads against p directly. Called by the worker at Accumulate's milestone
// cadence (prefix "RayAllocationOnline") and by the server at Stop() for the run's
// final state (prefix "RayAllocationOnline(final)").
void LogRayAllocationState(Logger& logger, const RayAllocationOnline& online, const char* prefix);

// A layer deal consumes caller-owned carry. Its lifetime is deliberately not
// inferred from the scene or backend: each caller keeps its existing clock.
struct LayerRayDeal {
  LayerRayAllocation allocation;
  std::shared_ptr<const size_t[]> counts;
  double emitted_equivalent_delta = 0.0;
};

LayerRayDeal DealLayerRays(SceneConfig::RayAllocationMode mode, const MsInfo& layer,
                           const std::vector<float>* q_for_layer, size_t ray_num, std::vector<double>& carry,
                           bool first_layer);

// One Lamp scene generation's root allocation, shared by all workers. Discrete
// line indices have independent remainders; an illuminant uses index zero.
// Only dealing holds the mutex. The returned counts, corrections and emitted
// charge stay together while tracing, including a replay after backend failure.
// Lamp has one active layer, even when more layers are configured. Remainder
// mass is conserved across the generation's whole lifetime under the
// precision/conservation contract documented on PartitionCrystalRayNum.
class LampRayAllocation {
 public:
  LayerRayDeal Deal(SceneConfig::RayAllocationMode mode, const MsInfo& layer, const std::vector<float>* q_for_layer,
                    size_t ray_num, size_t line);

 private:
  std::mutex mutex_;
  std::vector<std::vector<double>> carry_;
};

}  // namespace lumice

#endif  // CORE_RAY_ALLOCATION_H_
