// Host-side builders for the shared device filter descriptor.
#ifndef SRC_CORE_DEVICE_FILTER_DESC_H_
#define SRC_CORE_DEVICE_FILTER_DESC_H_

#include <cstdint>
#include <vector>

#include "config/filter_config.hpp"
#include "core/crystal.hpp"
#include "core/math.hpp"
#include "core/shared/filter_shared.h"

namespace lumice {

namespace detail {

// Build a flat `DeviceFilterDesc` from a host-side `FilterConfig`.
//
// `crystal` provides `GetFn` (for Raypath/EntryExit canonical computation),
// `FnPeriod` (for the fn_period field). The P/B gating and the shape half come
// from DeriveSymmetryGating(SymmetrySemantics::kLabel, ...) and `axis_dist`
// resolves `d_applicable` + `sigma_a`, exactly as `FilterSpec::Create` does. The current
// project supports hexagonal crystals only (`fn_period == 6`); for the custom-
// crystal fallback the function still produces a valid desc — the device path
// memcmps verbatim when `fn_period < 0`.
//
// For Complex filters (`ComplexFilterParam`) the returned desc carries
// `type = kDeviceFilterTypeComplex` + `or_clause_count` but NOT
// `sub_desc_start` or `and_terms_start` — those fields are assigned by the
// caller (e.g. `EnsureFilterBuffers`) immediately before invoking
// `BuildComplexSubDescs`, which appends the flat list of Simple sub-descs to
// the shared buffer and the parallel flat list of per-OR-clause AND-term
// counts (task-device-flat-and-terms). The two-function split keeps top-level
// desc construction state-free.
DeviceFilterDesc BuildDeviceFilterDesc(const FilterConfig& config, const Crystal& crystal,
                                       const AxisDistribution& axis_dist);

// Append the flat Simple sub-descs of a Complex filter to `out_sub_descs` in
// OR-clause × AND-term order. The caller must record
// `start = out_sub_descs.size()` BEFORE this call and write it into the parent
// desc's `sub_desc_start`; this function only appends.
//
// Sub-descs inherit the parent Complex's `symmetry`/`sigma_a` and all six
// symmetry-gating fields (mirrors `ComplexSpec::ComplexSpec` ctor in
// filter_spec.cpp), copied from `parent` rather than recomputed. Each sub-
// desc's `action` is forced to 0 (kFilterIn) — the device matcher invokes the
// Simple-only dispatch (`DeviceFilterMatchSimple`) without applying action XOR;
// the top-level Complex `action` is XORed at the outer `DeviceFilterCheck`
// site. This mirrors host `ComplexSpec::Match`, which calls `and_f->Match`
// (not `Check`) on sub-specs.
//
// Each OR-clause's AND-term count is asserted ≤ 255 (uint8_t domain) and
// appended into `out_and_term_counts` in OR-clause order (task-device-flat-
// and-terms: replaces the former inline `and_term_counts[8]` field on the
// parent desc). The caller must record `start = out_and_term_counts.size()`
// BEFORE this call and write it into the parent desc's `and_terms_start`
// (mirrors `sub_desc_start` discipline). The OR-clause count itself is
// checked against `kDeviceFilterOrClauseSanityCap`.
void BuildComplexSubDescs(const ComplexFilterParam& p, const Crystal& crystal, const DeviceFilterDesc& parent,
                          std::vector<DeviceFilterDesc>& out_sub_descs, std::vector<uint8_t>& out_and_term_counts);

// Build the per-crystal poly-index → face-number byte table consumed by the
// device filter MATCH kernels (see `ApplyGetFn_dev` in `shared/filter_shared.h`). Output length ==
// `crystal.PolygonFaceCount()`; each byte is `crystal.GetFn(poly_idx) & 0xFF` (face numbers fit in 7 bits — basal 1/2,
// prism 3..8, pyramidal 13..18/23..28).
std::vector<uint8_t> BuildDeviceGetFnBytes(const Crystal& crystal);

}  // namespace detail
}  // namespace lumice

#endif  // SRC_CORE_DEVICE_FILTER_DESC_H_
