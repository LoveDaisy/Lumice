// Filter descriptor and matching shared by host, CUDA and Metal.
#ifndef SRC_CORE_SHARED_FILTER_SHARED_H_
#define SRC_CORE_SHARED_FILTER_SHARED_H_

#if !defined(__METAL_VERSION__)
#include <cstdint>
#endif
#include "lm_shims.h"

// NOLINTBEGIN(readability-identifier-naming,readability-function-cognitive-complexity,readability-function-size)
namespace lumice {
// Plain-data descriptor and tags uploaded unchanged to both GPU backends.

LM_CONSTANT uint8_t kDeviceFilterTypeNone = 0;
LM_CONSTANT uint8_t kDeviceFilterTypeRaypath = 1;
LM_CONSTANT uint8_t kDeviceFilterTypeEntryExit = 2;
LM_CONSTANT uint8_t kDeviceFilterTypeDirection = 3;
LM_CONSTANT uint8_t kDeviceFilterTypeCrystal = 4;
LM_CONSTANT uint8_t kDeviceFilterTypeComplex = 5;
LM_CONSTANT uint8_t kDeviceFilterMaxOrClauses = 8;
LM_CONSTANT uint16_t kDeviceFilterOrClauseSanityCap = 4096;
static_assert(kDeviceFilterOrClauseSanityCap >= kDeviceFilterMaxOrClauses,
              "filter sanity cap must not shrink below the legacy color-path bound");
static_assert(kDeviceFilterOrClauseSanityCap >= 4096,
              "keep in sync with host LUMICE_MAX_CONFIG_CLAUSES (see src/include/lumice_scene.h)");
struct DeviceFilterDesc {
  uint8_t type;
  uint8_t action;
  uint8_t symmetry;
  uint8_t d_applicable;
  int32_t sigma_a;
  int32_t fn_period;
  uint8_t canonical_bytes[64];
  uint8_t canonical_len;
  uint8_t has_entry;
  uint8_t has_exit;
  uint8_t _pad_reserved;
  uint32_t min_len;
  uint32_t max_len;
  float dir[3];
  float radii_c;
  uint32_t crystal_id;
  uint32_t sub_desc_start;
  uint32_t and_terms_start;
  uint16_t or_clause_count;
  uint16_t _pad_or_tail;
  int32_t shape_p_step;
  uint8_t shape_d_mirror_mask;
  uint8_t shape_b_applicable;
  uint8_t p_applicable;
  uint8_t b_applicable;
};
static_assert(sizeof(DeviceFilterDesc) == 128, "DeviceFilterDesc layout changed");
namespace lm_filter {

// Shared recorder capacity and hexagonal face period.
//
LM_CONSTANT int kDevFnPeriodHex = 6;
LM_CONSTANT uint32_t kDevRecCap = 64u;  // == ExitFaceSeq::kCap == kMaxHits

// --- ReduceBuffer (canonical re-ordering of a face-number sequence) ---------
//
// Each requested element acts only
// where the orientation ensemble admits it (`f.p_applicable` / `f.b_applicable`
// / `f.d_applicable`) AND the crystal's shape has it (`f.shape_p_step` /
// `f.shape_d_mirror_mask` / `f.shape_b_applicable`), all six filled by the host
// from DeriveSymmetryGating (a filter's label regime). The descriptor's canonical bytes were reduced by
// the host under the same fields (device_filter_desc.cpp FillCanonicalBytes).
// Operates in place on `data[0..size-1]` (face-number space, NOT poly-index
// space — callers must pre-remap via ApplyGetFn_dev).

// P-canonical shift rotating only by multiples of p_step (mirrors host
// PCanonicalShiftInPlace). p_step 6 (or any out-of-range value) = no rotation.
LM_FN void PCanonicalShiftInPlace_dev(LM_THREAD uint8_t* data, uint32_t size, int32_t p_step,
                                      int32_t period = kDevFnPeriodHex) {
  if (p_step <= 0 || p_step >= period) {
    return;
  }
  int shift = -1;
  for (uint32_t i = 0; i < size; ++i) {
    uint8_t x = data[i];
    if (x < 3u) {
      continue;
    }
    uint8_t pyr = static_cast<uint8_t>(x / 10u);
    int pri0 = static_cast<int>(x % 10u) - 3;
    if (shift < 0) {
      shift = pri0 - pri0 % p_step;
    }
    pri0 = (pri0 - shift + period) % period;
    data[i] = static_cast<uint8_t>(pyr * 10u + static_cast<uint32_t>(pri0 + 3));
  }
}

LM_FN bool LexLess_dev(LM_THREAD const uint8_t* a, LM_THREAD const uint8_t* b, uint32_t size) {
  for (uint32_t i = 0; i < size; ++i) {
    if (a[i] != b[i]) {
      return a[i] < b[i];
    }
  }
  return false;
}

LM_FN void ReduceBuffer_dev(LM_THREAD uint8_t* data, uint32_t size, LM_DEVICE const DeviceFilterDesc& f,
                            int32_t period = kDevFnPeriodHex) {
  if (f.symmetry == 0u /* kSymNone */) {
    return;
  }
  const bool p_active = (f.symmetry & 1u /* kSymP */) && f.p_applicable != 0u;
  if (p_active) {
    PCanonicalShiftInPlace_dev(data, size, f.shape_p_step, period);
  }
  // DMirrorActive: ensemble admits D and the shape has the mirror sigma_a.
  const bool d_active = (f.symmetry & 4u /* kSymD */) && f.d_applicable != 0u && f.sigma_a >= 0 && f.sigma_a < period &&
                        ((f.shape_d_mirror_mask >> f.sigma_a) & 1u) != 0u;
  if (d_active) {
    uint8_t scratch[kDevRecCap];
    for (uint32_t i = 0; i < size; ++i) {
      uint8_t x = data[i];
      if (x < 3u) {
        scratch[i] = x;
        continue;
      }
      uint8_t pyr = static_cast<uint8_t>(x / 10u);
      int pri0 = static_cast<int>(x % 10u) - 3;
      int new_pri0 = ((f.sigma_a - pri0) % period + period) % period;
      scratch[i] = static_cast<uint8_t>(pyr * 10u + static_cast<uint32_t>(new_pri0 + 3));
    }
    if (p_active) {
      PCanonicalShiftInPlace_dev(scratch, size, f.shape_p_step, period);
    }
    if (LexLess_dev(scratch, data, size)) {
      for (uint32_t i = 0; i < size; ++i) {
        data[i] = scratch[i];
      }
    }
  }
  if ((f.symmetry & 2u /* kSymB */) && f.b_applicable != 0u && f.shape_b_applicable != 0u) {
    uint8_t scratch[kDevRecCap];
    bool changed = false;
    for (uint32_t i = 0; i < size; ++i) {
      uint8_t x = data[i];
      if (x <= 2u) {
        scratch[i] = static_cast<uint8_t>(3u - x);
        changed = true;
      } else if (x >= 13u && x <= 18u) {
        scratch[i] = static_cast<uint8_t>(x + 10u);
        changed = true;
      } else if (x >= 23u && x <= 28u) {
        scratch[i] = static_cast<uint8_t>(x - 10u);
        changed = true;
      } else {
        scratch[i] = x;
      }
    }
    if (changed && LexLess_dev(scratch, data, size)) {
      for (uint32_t i = 0; i < size; ++i) {
        data[i] = scratch[i];
      }
    }
  }
}

// --- ApplyGetFn (remap poly-index path → face-number space) -----------------
//
// `poly_fn` is the PER-INSTANCE GetFn byte table (one uchar per absolute pool
// polygon; built from each pool crystal's own GetFn), and `poly_off` is the
// start of the ray's own polygon slice, so `poly_fn[poly_off + path[i]]` is the
// absolute-indexed lookup for this ray's LOCAL poly-index path. This replaces
// the former per-(layer,ci) prototype table (getfn_bytes/getfn_offsets), whose
// "any sampled instance suffices / topology stable" invariant is false under
// strong shape randomization (degenerate face_distance draws drop lateral faces
// per instance). The caller-owned `out` buffer must hold at least `len` bytes.
// Trusts `path[k] < this instance's poly_cnt` (kernel/test inputs control this).
LM_FN void ApplyGetFn_dev(LM_THREAD const uint8_t* path, uint32_t len, LM_DEVICE const uint8_t* poly_fn,
                          uint32_t poly_off, LM_THREAD uint8_t* out) {
  for (uint32_t i = 0; i < len; ++i) {
    out[i] = poly_fn[poly_off + path[i]];
  }
}

// --- DeviceFilterMatch* per type --------------------------------------------
//
// Returns the PREDICATE result (no action_ XOR). DeviceFilterCheck applies
// action_ at the end. Mirrors filter_spec.hpp:42-45.

LM_FN bool DeviceFilterMatchRaypath(LM_DEVICE const DeviceFilterDesc& f, LM_THREAD const uint8_t* path,
                                    uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off) {
  if (path_len != f.canonical_len) {
    return false;
  }
  uint8_t buf[kDevRecCap];
  ApplyGetFn_dev(path, path_len, poly_fn, poly_off, buf);
  if (f.fn_period < 0 || f.symmetry == 0u /* kSymNone */) {
    for (uint32_t i = 0; i < path_len; ++i) {
      if (buf[i] != f.canonical_bytes[i]) {
        return false;
      }
    }
    return true;
  }
  ReduceBuffer_dev(buf, path_len, f);
  for (uint32_t i = 0; i < path_len; ++i) {
    if (buf[i] != f.canonical_bytes[i]) {
      return false;
    }
  }
  return true;
}

LM_FN bool DeviceFilterMatchEntryExit(LM_DEVICE const DeviceFilterDesc& f, LM_THREAD const uint8_t* path,
                                      uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off) {
  if (path_len == 0u) {
    return false;
  }
  if (path_len < f.min_len) {
    return false;
  }
  if (f.max_len != 0u && path_len > f.max_len) {
    return false;
  }
  if (!f.has_entry && !f.has_exit) {
    return true;
  }
  uint8_t ee[2];
  uint32_t ee_len = 0u;
  if (f.has_entry) {
    ee[ee_len++] = poly_fn[poly_off + path[0]];
  }
  if (f.has_exit) {
    ee[ee_len++] = poly_fn[poly_off + path[path_len - 1u]];
  }
  if (f.fn_period < 0 || f.symmetry == 0u /* kSymNone */) {
    for (uint32_t i = 0; i < ee_len; ++i) {
      if (ee[i] != f.canonical_bytes[i]) {
        return false;
      }
    }
    return true;
  }
  uint8_t buf[kDevRecCap];
  for (uint32_t i = 0; i < ee_len; ++i) {
    buf[i] = ee[i];
  }
  ReduceBuffer_dev(buf, ee_len, f);
  if (ee_len != f.canonical_len) {
    return false;
  }
  for (uint32_t i = 0; i < ee_len; ++i) {
    if (buf[i] != f.canonical_bytes[i]) {
      return false;
    }
  }
  return true;
}

LM_FN bool DeviceFilterMatchDirection(LM_DEVICE const DeviceFilterDesc& f, LM_THREAD const float* ray_dir) {
  float d = f.dir[0] * ray_dir[0] + f.dir[1] * ray_dir[1] + f.dir[2] * ray_dir[2];
  return d > f.radii_c;
}

LM_FN bool DeviceFilterMatchCrystal(LM_DEVICE const DeviceFilterDesc& f, uint32_t ray_crystal_config_id) {
  return ray_crystal_config_id == f.crystal_id;
}

// Simple-only dispatch (no Complex). DeviceFilterMatchComplex calls this for
// each sub-spec; including Complex here would form a static cycle (mirrors
// MSL discipline at lumice_trace.metal:213-218).
LM_FN bool DeviceFilterMatchSimple(LM_DEVICE const DeviceFilterDesc& f, LM_THREAD const uint8_t* path,
                                   uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off,
                                   LM_THREAD const float* ray_dir, uint32_t ray_crystal_config_id) {
  if (f.type == kDeviceFilterTypeNone) {
    return true;
  }
  if (f.type == kDeviceFilterTypeRaypath) {
    return DeviceFilterMatchRaypath(f, path, path_len, poly_fn, poly_off);
  }
  if (f.type == kDeviceFilterTypeEntryExit) {
    return DeviceFilterMatchEntryExit(f, path, path_len, poly_fn, poly_off);
  }
  if (f.type == kDeviceFilterTypeDirection) {
    return DeviceFilterMatchDirection(f, ray_dir);
  }
  if (f.type == kDeviceFilterTypeCrystal) {
    return DeviceFilterMatchCrystal(f, ray_crystal_config_id);
  }
  return false;
}

// Complex = OR over AND-clauses of Simple sub-specs. Empty Complex returns
// false (matches host `ComplexSpec::Match` falling-through at
// filter_spec.cpp:274-288; DO NOT change to true — would silently disable
// deferred-construction Complex filters).
LM_FN bool DeviceFilterMatchComplex(LM_DEVICE const DeviceFilterDesc& f,
                                    LM_DEVICE const DeviceFilterDesc* complex_sub_desc_buf,
                                    LM_DEVICE const uint8_t* and_term_counts_buf, LM_THREAD const uint8_t* path,
                                    uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off,
                                    LM_THREAD const float* ray_dir, uint32_t ray_crystal_config_id) {
  if (f.or_clause_count == 0u) {
    return false;
  }
  uint32_t sub_idx = f.sub_desc_start;
  for (uint32_t or_i = 0; or_i < static_cast<uint32_t>(f.or_clause_count); ++or_i) {
    uint32_t and_n = static_cast<uint32_t>(and_term_counts_buf[f.and_terms_start + or_i]);
    bool and_ok = true;
    for (uint32_t and_j = 0; and_j < and_n; ++and_j) {
      if (!DeviceFilterMatchSimple(complex_sub_desc_buf[sub_idx], path, path_len, poly_fn, poly_off, ray_dir,
                                   ray_crystal_config_id)) {
        and_ok = false;
        // Skip remaining sub-descs in this AND-clause so sub_idx lands at the
        // next OR-clause start (matches MSL short-circuit at
        // lumice_trace.metal:268-270).
        sub_idx += (and_n - and_j);
        break;
      }
      ++sub_idx;
    }
    if (and_ok) {
      return true;
    }
  }
  return false;
}

// Top-level dispatch — Complex → DeviceFilterMatchComplex; everything else →
// DeviceFilterMatchSimple. Static call graph stays acyclic.
LM_FN bool DeviceFilterMatch(LM_DEVICE const DeviceFilterDesc& f,
                             LM_DEVICE const DeviceFilterDesc* complex_sub_desc_buf,
                             LM_DEVICE const uint8_t* and_term_counts_buf, LM_THREAD const uint8_t* path,
                             uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off,
                             LM_THREAD const float* ray_dir, uint32_t ray_crystal_config_id) {
  if (f.type == kDeviceFilterTypeComplex) {
    return DeviceFilterMatchComplex(f, complex_sub_desc_buf, and_term_counts_buf, path, path_len, poly_fn, poly_off,
                                    ray_dir, ray_crystal_config_id);
  }
  return DeviceFilterMatchSimple(f, path, path_len, poly_fn, poly_off, ray_dir, ray_crystal_config_id);
}

// Check = Match XOR (action == filter_out). Same algebra as
// filter_spec.hpp:42-45.
LM_FN bool DeviceFilterCheck(LM_DEVICE const DeviceFilterDesc& f,
                             LM_DEVICE const DeviceFilterDesc* complex_sub_desc_buf,
                             LM_DEVICE const uint8_t* and_term_counts_buf, LM_THREAD const uint8_t* path,
                             uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off,
                             LM_THREAD const float* ray_dir, uint32_t ray_crystal_config_id) {
  bool m = DeviceFilterMatch(f, complex_sub_desc_buf, and_term_counts_buf, path, path_len, poly_fn, poly_off, ray_dir,
                             ray_crystal_config_id);
  return (f.action == 0u) ? m : !m;
}

// task-331.6 (raypath-color foundation): per-summand match mask, the device
// mirror of host `ComplexSpec::MatchSummandMask` / `FilterSpec::MatchSummandMask`
// (filter_spec.cpp:307 / filter_spec.hpp:58) and MSL `DeviceFilterSummandMask`
// (lumice_trace.metal). Returns a mask whose bit k is set iff OR-summand k
// matched — EVERY clause is evaluated (no cross-clause short-circuit) so the
// collapse-to-boolean gate does not discard the per-summand info the component
// mask needs. `out_matched` receives the pre-action collapse boolean
// (== DeviceFilterMatch). Semantics:
//   - Complex       : bit or_i set iff its AND-clause fully matched.
//   - None          : device emits mask 0, matched=true. NOTE (task-339.1):
//                     host NoneSpec now yields a whole-crystal bit (mask 0b1,
//                     1 summand) so BuildComponentTable allocates a None bit and
//                     shifts later bits by +1. The device intentionally still
//                     emits 0 here — None whole-crystal bits are host-only until
//                     scrum-3c wires device-side per-class lanes. Do NOT treat
//                     this as "mirrors NoneSpec" anymore.
//   - other simple  : 1 summand → bit 0 iff matched (mirrors non-None simple).
// The result is capped at kDeviceFilterMaxOrClauses summands (== the Complex
// or_clause_count upper bound); the component-bit table uses the same stride.
LM_FN uint32_t DeviceFilterSummandMask(LM_DEVICE const DeviceFilterDesc& f,
                                       LM_DEVICE const DeviceFilterDesc* complex_sub_desc_buf,
                                       LM_DEVICE const uint8_t* and_term_counts_buf, LM_THREAD const uint8_t* path,
                                       uint32_t path_len, LM_DEVICE const uint8_t* poly_fn, uint32_t poly_off,
                                       LM_THREAD const float* ray_dir, uint32_t ray_crystal_config_id,
                                       LM_THREAD bool* out_matched) {
  if (f.type == kDeviceFilterTypeComplex) {
    uint32_t mask = 0u;
    uint32_t sub_idx = f.sub_desc_start;
    // task-device-flat-and-terms: the `or_i < kDeviceFilterMaxOrClauses` cap
    // is INTENTIONAL here — this function is a color-path helper (see the
    // comment block above) and the color bit map / uint32 mask are still
    // stride-limited to `kDeviceFilterMaxOrClauses` summands. Physical-filter
    // Complex descriptors that carry more OR-clauses use `DeviceFilterCheck`,
    // whose loop is bounded only by `f.or_clause_count` (no color-side cap).
    for (uint32_t or_i = 0u; or_i < static_cast<uint32_t>(f.or_clause_count) && or_i < kDeviceFilterMaxOrClauses;
         ++or_i) {
      uint32_t and_n = static_cast<uint32_t>(and_term_counts_buf[f.and_terms_start + or_i]);
      bool and_ok = true;
      for (uint32_t and_j = 0u; and_j < and_n; ++and_j) {
        if (!DeviceFilterMatchSimple(complex_sub_desc_buf[sub_idx], path, path_len, poly_fn, poly_off, ray_dir,
                                     ray_crystal_config_id)) {
          and_ok = false;
          sub_idx += (and_n - and_j);  // skip rest of this AND-clause
          break;
        }
        ++sub_idx;
      }
      if (and_ok) {
        mask |= (1u << or_i);
      }
    }
    *out_matched = (mask != 0u);
    return mask;
  }
  if (f.type == kDeviceFilterTypeNone) {
    *out_matched = true;  // None passes but contributes 0 summands
    return 0u;
  }
  bool m = DeviceFilterMatchSimple(f, path, path_len, poly_fn, poly_off, ray_dir, ray_crystal_config_id);
  *out_matched = m;
  return m ? 1u : 0u;
}

}  // namespace lm_filter
}  // namespace lumice
// NOLINTEND(readability-identifier-naming,readability-function-cognitive-complexity,readability-function-size)

#endif  // SRC_CORE_SHARED_FILTER_SHARED_H_
