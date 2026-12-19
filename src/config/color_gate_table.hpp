#ifndef CONFIG_COLOR_GATE_TABLE_H_
#define CONFIG_COLOR_GATE_TABLE_H_

// CPU-only, Design-2 (2026-07-08, doc/gui/gui-custom-spectrum-and-raypath-color.md
// §4.0) placement-scoped color-predicate → component-bit table. Consumed by
// the CPU emit gate (simulator.cpp legacy path + cpu_trace_backend.cpp) as a
// non-destructive pass beside the physical filter check.
//
// The GPU backends (metal_trace_backend.mm, cuda_trace_backend.cu) still consume
// the Fork-C `ComponentTable` from `component_table.hpp`. Both tables coexist
// until scrum-3c retires the Fork-C GPU device gate. Do NOT conflate them:
// bit numberings are independent and semantically unrelated (one scans
// physical-filter summands, the other scans `raypath_color[].match[]` predicates).

#include <cstdint>
#include <vector>

#include "config/filter_config.hpp"
#include "core/def.hpp"

namespace lumice {

struct RaypathColorConfig;
struct SceneConfig;

// One bit per (placement, predicate, symmetry) in first-reference order.
// Legacy placement is (layer, crystal_id); exclusive placement is a unique
// population, resolved here to its layer and crystal (not a slot index).
// Only legacy tables allow kNoBit for overflow beyond the 64-bit mask.
struct ColorGateEntry {
  IdType layer_;
  IdType crystal_id_;
  uint8_t bit_;
  SimpleFilterParam predicate_;
  // P/B/D bitmask (reuses FilterConfig::kSymP/kSymB/kSymD/kSymNone). Same
  // semantics as `RaypathColorRef::symmetry_`; carried into the dedup key so
  // two refs with the same predicate literal but different symmetries are
  // treated as distinct color-matching equivalence classes and each gets its
  // own bit (see scrum-color-predicate-symmetry §3 decision 2 — AC2).
  uint8_t symmetry_ = FilterConfig::kSymNone;
  uint32_t population_ = 0;
};

struct ColorGateTable {
  std::vector<ColorGateEntry> entries_;
  // task-gui-feedback-affordances Step 5 (AC1): number of predicates that hit
  // `kNoBit` (component budget exhausted, `ComponentTable::kMaxBits=64`)
  // during this build. Existing behavior (LOG_WARNING + assign kNoBit)
  // preserved; this counter lets ServerImpl carry the count out of
  // BuildColorGateTable so the GUI DoRun path can surface a user-visible
  // "coloring degraded" modal (see server.cpp CommitConfig / c_api_engine.cpp
  // LUMICE_GetColorOverflowInfo).
  size_t component_overflow_count_ = 0;
};

// Per-placement view for the CPU emit gate: predicates + parallel bit array
// for one (layer, crystal_id). Filled in insertion order (matches
// ColorGateTable.entries_).
struct ColorGatePlacement {
  std::vector<SimpleFilterParam> predicates_;
  std::vector<uint8_t> bits_;
  // Same index-parallel array shape as predicates_/bits_ — symmetries_[k] is the
  // symmetry bitmask attached to predicates_[k] / bits_[k]. Carried so the
  // downstream consumer (BuildColorSpecGroups) can group predicates by symmetry
  // value before handing each group to FilterSpec::Create.
  //
  // Insertion order matches predicates_/bits_ (both derived from the same walk
  // over ColorGateTable.entries_). Rationale for a third parallel array vs a
  // single vector<ColorGateMember>: only three fields today; refactor to a
  // struct-of-arrays if a fourth appears (see plan §3 decision 2 memo).
  std::vector<uint8_t> symmetries_;
};

// Build the shared gate table. Legacy refs must resolve to exactly one
// entry by layer and crystal and cannot specify population IDs. Exclusive
// refs require a named entry and unique nonzero IDs for all named entries.
// Invalid placements or exceeding exclusive limits (16 atoms, 4 symmetry
// groups per population, 8 atoms per group) throw std::invalid_argument.
// Legacy overflow instead records kNoBit and a diagnostic count.
//
// The function is a pure fn of (color_cfg, scene) — deterministic and
// idempotent. Two independent invocations with equal inputs return equal
// outputs (asserted by test_color_gate_table's Idempotence test).
ColorGateTable BuildColorGateTable(const RaypathColorConfig& color_cfg, const SceneConfig& scene);

// Slice by layer and crystal, plus population for exclusive entries, into a dense placement
// view (predicates + bits, both in insertion order). Missing (layer, crystal_id)
// yields an empty ColorGatePlacement (silently — the emit gate has nothing to
// do for that placement).
ColorGatePlacement ColorGatePlacementFor(const ColorGateTable& table, IdType layer, IdType crystal_id,
                                         uint32_t population = 0);

// In-order group formation of a placement's predicates by symmetry value
// (first-occurrence order): predicates sharing the same P/B/D symmetry
// bitmask land in the same group. `group_of_[k]` is the group index for
// `placement.predicates_[k]`/`bits_[k]`; `group_symmetry_[gi]` is that
// group's symmetry value.
//
// This is the single authoritative implementation of that grouping step —
// both CPU (`BuildColorSpecGroups`, filter_spec.cpp) and Metal
// (`MetalTraceBackend::Impl::EnsureFilterBuffers`) call it instead of each
// maintaining their own copy. Bit-for-bit group-order agreement across
// backends used to depend on manually keeping two independent loops in sync
// (task-358.1 code-review round 2 flagged this as a load-bearing,
// undocumented duplication risk); a single shared function removes the
// drift risk structurally rather than by comment discipline.
struct ColorPlacementGrouping {
  std::vector<uint8_t> group_symmetry_;
  std::vector<size_t> group_of_;
};
ColorPlacementGrouping GroupPlacementBySymmetry(const ColorGatePlacement& placement);

}  // namespace lumice

#endif  // CONFIG_COLOR_GATE_TABLE_H_
