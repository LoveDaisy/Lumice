// Single-source PCG hash + sampling primitives.
// Shared by MSL kernel (src/core/metal/lumice_trace.metal: trace_layer_kernel
// emit gate + gen_root_kernel + transit_root_kernel) and CUDA kernels
// (src/core/backend/cuda_trace_backend.cu: trace_single_ms_kernel emit gate +
// transit_multi_ms_kernel).
//
// Background: scrum-cuda-backend-complete 296.4 (task-cuda-multi-ms) needs
// device-resident continuation sampling on CUDA, mirroring Metal's
// transit_root_kernel form (scrum-267). The PCG hash, orientation sampler,
// triangle area-weighted picker and axis-angle rotation builder used to live
// inline in lumice_trace.metal; this header collapses them to a single source
// so the two backends cannot drift on the hash/orientation math.
//
// Surface contract:
//   - Pointers / references with address-space qualifiers are allowed via
//     the LM_THREAD / LM_DEVICE / LM_CONSTANT_REF shims in lm_shims.h.
//   - No atomics, no threadgroup constructs, no kernel attributes.
//   - Functions live in `namespace lm_pcg`; the Metal shader pulls them in
//     with `using namespace lm_pcg;` right after the #include so existing
//     unqualified call sites continue to compile.
//
// PCG stream semantics: the host derives (seed, global_idx, slot) so that
// every (dispatch, layer, ci, batch, tid, draw) tuple maps to a unique stream
// position. Callers MUST advance `global_idx` between dispatches (the
// gen_ray_base / gate_ray_base pattern in the Metal as-built and the
// transit_ray_count_ / gate_ray_count_ counters in the CUDA backend) — re-using
// the same global_idx across batches collapses two batches onto the same PCG
// sequence and silently kills cross-seed independence (scrum-267.3 lesson).
#ifndef LM_PCG_SHARED_H_
#define LM_PCG_SHARED_H_

#include "lm_shims.h"

#if defined(__METAL_VERSION__)
// MSL: metal_stdlib provides uint32_t / uint16_t / uint8_t typedefs and the
// math functions LM_*  macros expand to. No extra includes required because
// `lumice_trace.metal` already pulls in <metal_stdlib>.
#else
#include <cstddef>
#include <cstdint>
#endif

// Naming note: the functions in this namespace preserve the snake_case
// identifiers used in the original `lumice_trace.metal` definitions (scrum-267
// as-built). Renaming to project-default CamelCase would touch every MSL +
// CUDA call site for zero behavior gain, so the lint check is silenced
// section-wide rather than per function.
// NOLINTBEGIN(readability-identifier-naming)
namespace lm_pcg {

// --- Constants ------------------------------------------------------------
// `lat_path` discriminator (mirrors host SampleSphericalPointsSph code paths,
// math.cpp:404/444). Selecting a path is a host-side decision based on
// axis_dist; the kernel only dispatches.
// Values 2/4/5 (retired Rayleigh / GenericReject / LaplacianTightEnvelope, 330.3)
// are intentionally omitted so the surviving wire values do not shift.
LM_CONSTANT uint32_t kLatPathFullSphere = 0u;  // axis_dist.IsFullSphereUniform()
LM_CONSTANT uint32_t kLatPathNoRandom = 1u;
LM_CONSTANT uint32_t kLatPathGaussLegacy = 3u;    // kGaussianLegacy
LM_CONSTANT uint32_t kLatPathLutInverseCdf = 6u;  // unified area-measure inverse-CDF LUT (330.2)

// DistributionType enum values (must match src/core/math.hpp). Still used for
// the az_type / roll_type draws in pcg_get_dist; the lat_dist_type wire field is
// dead post-330.3 (only the retired GenericReject path read it).
LM_CONSTANT uint32_t kDistNoRandom = 0u;
LM_CONSTANT uint32_t kDistUniform = 1u;
LM_CONSTANT uint32_t kDistGaussian = 2u;
LM_CONSTANT uint32_t kDistZigzag = 3u;
LM_CONSTANT uint32_t kDistLaplacian = 4u;
LM_CONSTANT uint32_t kDistGaussianLegacy = 5u;

LM_CONSTANT uint32_t kMaxTriPerKernel = 64u;
LM_CONSTANT int kMaxRejectionAttempts = 1000;

// --- Stream-family nonces -------------------------------------------------
// PCG-stream separation nonce for the per-ray wavelength draw in
// `gen_root_kernel` (both Metal `lumice_trace.metal` and CUDA
// `cuda_trace_backend.cu`, form-for-form mirrored). The wl draw MUST live in
// its own PCG seed domain, independent of the orientation / triangle-pick
// draws that share `(mixed_seed, global_idx)` — otherwise the wl_idx becomes
// correlated with the crystal orientation whenever the orientation stream
// consumes enough slots to reach the wl slot.
//
// Background (task-gpu-wl-stream-decouple-green-tint / issue.md):
// The previous design put wl on `slot = 20` and reused `mixed_seed`, betting
// that the orientation stream never consumed 20 slots. Under a near-pole
// axis distribution (e.g. `zenith` = laplacian mean=0), the acceptance rate
// `cos(phi)/M` → 0 and GenericReject can consume up to
// `kMaxRejectionAttempts = 1000` iterations (× 2 slots for Laplacian) per
// ray — ~10% of rays reach slot 20. The colliding draw then reads the same
// PCG hash as the wl draw, so wl_idx becomes a function of the orientation,
// systematically suppressing the red end in the halo column (empirically
// `metal_lap.green_excess = +3.2` vs `cpu_lap = +0.7`). Seed-domain isolation
// (XOR-mix into the seed) is immune to slot-count consumption, regardless of
// how many slots the orientation loop burns — this is the only fix that does
// not depend on the "orientation never consumes N slots" assumption.
//
// **Nonce uniqueness clearinghouse** — all other stream nonces currently in
// use, so that new nonces (added here or elsewhere) can be picked to not
// collide:
//   kTransitNonce        = 0xA5A5A5A5u  (metal_trace_backend.mm)
//   kCudaGateNonce       = 0x5A5A5A5Au  (cuda_trace_backend.cu)
//   kCudaGenNonce        = 0x3C9A7F11u  (cuda_trace_backend.cu)
//   kMetalShuffleNonce   = 0xB17CA3D9u  (metal_trace_backend.mm; symmetric to
//                                        the CUDA shuffle nonce)
//   kCudaDrainNonce      = 0xD5A1B3C7u  (cuda_trace_backend.cu)
//   kWlStreamNonce       = 0x9E3779B9u  (this header; the 32-bit golden-ratio
//                                        constant — same value used in the
//                                        issue.md causal-verification patch
//                                        that shrank metal_lap.green_excess
//                                        from +3.2 → +1.0)
//   kGeomShapeStreamNonce= 0x94D049BBu  (this header; per-ray "which pool
//                                        shape does this ray consume" draw
//                                        for the K-shape geometry pool.
//                                        Value = SplitMix64 low half — a
//                                        good-mixing constant unrelated by
//                                        arithmetic to any nonce above.)
// All seven values are pairwise distinct. `pcg_hash` has good avalanche on any
// non-zero XOR delta, so no additional statistical validation is required.
LM_CONSTANT uint32_t kWlStreamNonce = 0x9E3779B9u;
LM_CONSTANT uint32_t kGeomShapeStreamNonce = 0x94D049BBu;
// (BuildWlStream / BuildGeomShapeStream are defined after PcgStream below.)

// --- GenRootKernelParams --------------------------------------------------
// Single source for both `gen_root_kernel` (Metal-only, device root sampler)
// and `transit_root_kernel` / `transit_multi_ms_kernel` (Metal + CUDA, device-
// resident frame transit between MS layers). The sun_* / wl_pool_size fields
// are populated by BuildGenRootParams but unused by the transit form.
//
// task-gpu-rng-ray-index-uint64: `gen_ray_base` carries only the LOW 32 bits
// of the host-side size_t counter; `gen_ray_base_hi` carries the HIGH 32 bits
// (host splits via `lumice::SplitPcgRayBase` — see trace_backend.hpp). Together
// they let the kernel logically address the full 64-bit ray index space without
// introducing device-side 64-bit integer arithmetic. See `pcg_advance_hi` +
// `pcg_seed_with_high` below for the mixing rule; `high==0` (session under
// 2^32 rays) is bit-exact with the pre-fix stream by construction.
//
// KNOWN, DELIBERATELY UNFIXED: the `lat_mean_rad` / `lat_std_rad` /
// `az_mean_rad` / … field pairs below carry the SAME semantic overload that the
// host-side `lumice::Distribution` used to have — what the second slot means
// (standard deviation / full range / amplitude / scale) depends on the paired
// `*_type` field, and the names only describe the Gaussian case. On the host
// side that was cleaned up by renaming the members to `center` / `spread` (see
// the per-type table on `Distribution` in core/math.hpp); the wire struct was
// left alone on purpose, because renaming here means touching the CUDA and
// Metal kernels that consume it (`pcg_get_dist` below and its callers) across
// two device toolchains, which is a different risk class than a host-only
// rename. Treat these as raw per-type parameters the kernel re-interprets, not
// as statistics. Any future cleanup should follow the same center/spread
// vocabulary rather than inventing a third one.
struct GenRootKernelParams {
  uint32_t gen_seed;         // PCG master seed (== spec.seed [XOR transit/gate nonce])
  uint32_t gen_ray_base;     // low 32 bits of running ray-count (may wrap; the mod-2^32 wrap is intentional)
  uint32_t gen_ray_base_hi;  // high 32 bits of running ray-count (0 unless the session accumulated >2^32 rays)
  uint32_t num_rays;
  // K-shape pool: `tri_count` is now the belt-and-suspenders EARLY-EXIT guard
  // only (kernel `if (gp.tri_count == 0) return`). The per-ray triangle-count
  // for the sampling loop is read from the per-ci pool shape table
  // (`d_pool_shape_table_[pool_slot].w`). Host fills `tri_count` with a
  // representative shape's tri count (typically the first shape of the ci —
  // sufficient for the early-exit check since BuildGeomPool asserts every
  // built shape has tri_count > 0). CUDA/Metal share this role uniformly.
  uint32_t tri_count;
  float sun_lon;           // (sun.azimuth + 180°) in radians
  float sun_lat;           // (-sun.altitude) in radians
  float sun_half_angle;    // (sun.diameter / 2) in radians
  uint32_t wl_pool_size;   // hashes a global ray index into [0, wl_pool_size)
  uint32_t lat_path;       // see kLatPath* above
  uint32_t lat_dist_type;  // dead post-330.3 (only the retired GenericReject path read it); wire layout frozen
  float lat_mean_rad;
  float lat_std_rad;
  float lat_rejection_m;  // dead post-330.3 (surviving paths are rejection-free, always 1.0); wire layout frozen
  uint32_t lat_lut_n;     // node count for kLatPathLutInverseCdf (330.2); LUT arrays bound separately
  uint32_t az_type;
  float az_mean_rad;
  float az_std_rad;
  float az_pad;
  uint32_t roll_type;
  float roll_mean_rad;
  float roll_std_rad;
  float roll_pad;
  // K-shape geometry pool size for this per-ci resolve. When P_ci == 1
  // (LUMICE_GPU_GEOM_CLOCK unset, deterministic crystal params, or host-gen
  // fallback), every ray picks pool slot 0 and the shape-pick PCG draw
  // reduces to a single uniform-draw no-op — the historical single-shape
  // behavior falls out bit-for-bit. P_ci > 1 draws distinct shapes from the
  // per-ci pool via floor(pcg_uniform(BuildGeomShapeStream(...)) * P_ci).
  // Appended at struct end so existing fields keep their offsets.
  uint32_t pool_shape_count;
  // Ray-allocation weight correction for this (layer, ci) dispatch — the
  // (p_i/ΣP)/(q_i/ΣQ) factor computed ONCE on the host by
  // ComputeRayAllocationCorrection (core/simulator.hpp) and consumed here as a
  // plain multiplier on the weight each root (gen) or carried (transit) ray is
  // written with. The device never re-derives the normalization; it multiplies.
  // 1.0f on every proportional layer (the mode's default), so the historical
  // weights fall out bit-for-bit. Every host builder MUST set it explicitly: a
  // value-initialized struct leaves it 0, which zeroes every ray.
  float alloc_correction;
  uint32_t divergent;  // Uniform body-frame incidence instead of a distant solar cap.
};

// Enforced by native C++, CUDA and MSL compilers at the wire authority.
#if defined(__METAL_VERSION__)
#define LM_PCG_OFFSET_OF(type, member) __builtin_offsetof(type, member)
#else
#define LM_PCG_OFFSET_OF(type, member) offsetof(type, member)
#endif
static_assert(sizeof(GenRootKernelParams) == 104, "root parameter size");
static_assert(alignof(GenRootKernelParams) == 4, "root parameter alignment");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, gen_seed) == 0, "root parameter gen_seed offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, gen_ray_base) == 4, "root parameter gen_ray_base offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, gen_ray_base_hi) == 8, "root parameter gen_ray_base_hi offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, num_rays) == 12, "root parameter num_rays offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, tri_count) == 16, "root parameter tri_count offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, sun_lon) == 20, "root parameter sun_lon offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, sun_lat) == 24, "root parameter sun_lat offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, sun_half_angle) == 28, "root parameter sun_half_angle offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, wl_pool_size) == 32, "root parameter wl_pool_size offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_path) == 36, "root parameter lat_path offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_dist_type) == 40, "root parameter lat_dist_type offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_mean_rad) == 44, "root parameter lat_mean_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_std_rad) == 48, "root parameter lat_std_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_rejection_m) == 52, "root parameter lat_rejection_m offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, lat_lut_n) == 56, "root parameter lat_lut_n offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, az_type) == 60, "root parameter az_type offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, az_mean_rad) == 64, "root parameter az_mean_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, az_std_rad) == 68, "root parameter az_std_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, az_pad) == 72, "root parameter az_pad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, roll_type) == 76, "root parameter roll_type offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, roll_mean_rad) == 80, "root parameter roll_mean_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, roll_std_rad) == 84, "root parameter roll_std_rad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, roll_pad) == 88, "root parameter roll_pad offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, pool_shape_count) == 92, "root parameter pool_shape_count offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, alloc_correction) == 96, "root parameter alloc_correction offset");
static_assert(LM_PCG_OFFSET_OF(GenRootKernelParams, divergent) == 100, "root parameter divergent offset");


#undef LM_PCG_OFFSET_OF

// --- PCG hash + stream ----------------------------------------------------

LM_FN uint32_t pcg_hash(uint32_t x) {
  x = x * 747796405u + 2891336453u;
  x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
  return (x >> 22u) ^ x;
}

LM_CONSTANT uint32_t kUniformBits = 24u;
LM_CONSTANT uint32_t kUniformCount = 1u << kUniformBits;
LM_FN float u01_from_hash(uint32_t h) {
  return static_cast<float>(h >> (32u - kUniformBits)) * (1.0f / kUniformCount);
}

struct PcgStream {
  uint32_t seed;
  uint32_t global_idx;
  uint32_t slot;
};

// Single-source constructor for the wl PCG stream — see kWlStreamNonce above
// for the design rationale (seed-domain isolation, not slot isolation).
// Metal + CUDA gen_root_kernel both call this instead of hand-writing the
// three-field init, guaranteeing bit-identical wl streams across backends.
LM_FN PcgStream BuildWlStream(uint32_t mixed_seed, uint32_t global_idx) {
  PcgStream s;
  s.seed = mixed_seed ^ kWlStreamNonce;
  s.global_idx = global_idx;
  s.slot = 0u;
  return s;
}

// Single-source constructor for the per-ray geometry-pool-shape draw stream.
// K-shape geometry pool: every batch, the host builds `P_ci = ceil(N_ci / K)`
// distinct crystal shapes per (layer, ci); each ray picks one of those P_ci
// shapes via `floor(pcg_uniform(BuildGeomShapeStream(...)) * P_ci)`.
// This stream MUST live in its own PCG seed domain — same reasoning as the wl
// stream above: the orientation stream / wl stream / geom-shape stream all
// consume `(mixed_seed, global_idx)` and would silently collide if any two
// shared a seed (the same failure mode that shifted metal_lap green-excess
// from +0.7 to +3.2 before wl was moved into its own seed domain).
LM_FN PcgStream BuildGeomShapeStream(uint32_t mixed_seed, uint32_t global_idx) {
  PcgStream s;
  s.seed = mixed_seed ^ kGeomShapeStreamNonce;
  s.global_idx = global_idx;
  s.slot = 0u;
  return s;
}

// --- 64-bit ray-index helpers (task-gpu-rng-ray-index-uint64) -------------
// Host provides `base_lo` (low 32 bits) + `base_hi` (high 32 bits) of the
// running per-session PCG ray-base (see `lumice::SplitPcgRayBase` in
// trace_backend.hpp). Each thread's true 64-bit global index is
// `((uint64_t)base_hi << 32) + base_lo + tid`. `pcg_advance_hi` returns this
// thread's "hi epoch": if `base_lo + tid` overflows a uint32 (wraps at 2^32),
// the ray crossed into the next hi epoch, so hi = base_hi + 1; otherwise
// hi = base_hi.
//
// `pcg_seed_with_high` mixes that hi into a seed by XOR-ing `pcg_hash(hi)`.
// Contract: when hi == 0 (every session under 2^32 rays), it is a pure
// no-op — the resulting seed is bit-identical to the input, so the hot-path
// PCG stream is bit-exact with the pre-fix behavior for the entire in-range
// regime. When hi != 0, the mixed seed diverges across hi epochs, preventing
// two rays with the same (base_lo + tid) mod 2^32 from collapsing onto the
// same PCG stream after wrap (the scrum-267.3 silent-under-sampling failure
// mode). The mixing is applied AFTER `stream.seed = gp.gen_seed` — the
// device-side `stream.global_idx` remains `base_lo + tid` (allowed to wrap;
// its post-wrap value coincides with the correct lo half of the epoch).
LM_FN uint32_t pcg_advance_hi(uint32_t base_lo, uint32_t base_hi, uint32_t tid) {
  uint32_t lo = base_lo + tid;
  uint32_t carry = (lo < base_lo) ? 1u : 0u;
  return base_hi + carry;
}

LM_FN uint32_t pcg_seed_with_high(uint32_t seed, uint32_t hi) {
  if (hi == 0u) {
    return seed;
  }
  return seed ^ pcg_hash(hi);
}

LM_FN float pcg_uniform(LM_THREAD PcgStream& s) {
  uint32_t h = pcg_hash(s.seed ^ pcg_hash(s.global_idx * 1000003u + s.slot));
  s.slot++;
  return u01_from_hash(h);
}

// Box-Muller standard normal. u1 floored to avoid log(0).
LM_FN float pcg_gaussian(LM_THREAD PcgStream& s) {
  float u1 = LM_FMAX(pcg_uniform(s), 1e-7f);
  float u2 = pcg_uniform(s);
  return LM_SQRT(-2.0f * LM_LOG(u1)) * LM_COS(2.0f * LM_PI_F * u2);
}

// Mirrors RandomNumberGenerator::Get (math.cpp). The `mean` / `std_val`
// parameters are the type-erased anchor / spread slots of the host-side
// lumice::Distribution (its `center` / `spread` members) — what each one means
// statistically depends on `dtype`, see the table on that struct. They are in
// the SAME unit the host caller uses for the result; SampleSphericalPointsSph
// always pre-converts axis_dist.{*} to radians here, so the radian envelope
// semantics hold.
LM_FN float pcg_get_dist(LM_THREAD PcgStream& s, uint32_t dtype, float mean, float std_val) {
  if (dtype == kDistNoRandom) {
    return mean;
  }
  if (dtype == kDistUniform) {
    return (pcg_uniform(s) - 0.5f) * std_val + mean;
  }
  if (dtype == kDistGaussian || dtype == kDistGaussianLegacy) {
    return pcg_gaussian(s) * std_val + mean;
  }
  if (dtype == kDistZigzag) {
    return LM_FABS(std_val * LM_SIN(pcg_uniform(s) * 2.0f * LM_PI_F) + mean);
  }
  // kLaplacian: inverse CDF.
  float u = pcg_uniform(s);
  float sgn = (u < 0.5f) ? -1.0f : 1.0f;
  float arg = LM_FMAX(1.0f - 2.0f * LM_FABS(u - 0.5f), 1e-30f);
  return mean - std_val * sgn * LM_LOG(arg);
}

// Mirrors detail::NormalizeLatitude (math.cpp:542-553).
LM_FN void normalize_latitude(float phi, LM_THREAD float& phi_out, LM_THREAD bool& flip) {
  float theta = LM_PI_2F - phi;
  theta = LM_FMOD(theta, 2.0f * LM_PI_F);
  if (theta < 0.0f) {
    theta += 2.0f * LM_PI_F;
  }
  flip = theta > LM_PI_F;
  if (flip) {
    theta = 2.0f * LM_PI_F - theta;
  }
  phi_out = LM_PI_2F - theta;
}

// Two 12-bit codes in an exactly representable integer, not a bit cast (device
// fast math may flush subnormals). Signed slope and Bernoulli probability keep
// -1/0/1 and 0/0.5/1 exact, respectively. No extra table or device binding.
LM_FN float lat_cell(float slope, float flip) {
  return LM_FLOOR((slope + 1.0f) * 2047.0f + 0.5f) * 4096.0f + LM_FLOOR(flip * 4094.0f + 0.5f);
}

struct LatDraw {
  float theta;
  float flip_prob;
};

// Fixed eight steps for 256 intervals. Upper-bound search skips equal rounded
// CDF values; never manufacture probability by lifting an empty interval.
LM_FN LatDraw invert_lat_lut(float xi, LM_DEVICE const float* theta_nodes, LM_DEVICE const float* cdf_nodes,
                             LM_DEVICE const float* cells, uint32_t n_nodes) {
  xi = LM_CLAMP(xi, cdf_nodes[0], cdf_nodes[n_nodes - 1u]);
  uint32_t lo = 0u;
  uint32_t hi = n_nodes - 1u;
  while (hi - lo > 1u) {
    uint32_t mid = (lo + hi) >> 1u;
    if (cdf_nodes[mid] <= xi) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  uint32_t code = static_cast<uint32_t>(cells[lo]);
  float slope = (static_cast<float>(code >> 12u) - 2047.0f) / 2047.0f;
  float flip = static_cast<float>(code & 4095u) / 4094.0f;
  float mass = cdf_nodes[hi] - cdf_nodes[lo];
  float u = mass > 0.0f ? LM_CLAMP((xi - cdf_nodes[lo]) / mass, 0.0f, 1.0f) : 1.0f;
  // Integral of 1 + slope*(2*t-1) is u=t*(1-slope+slope*t).
  // Rationalized root, with the discriminant as a mixture of squares. At
  // slope=1 this is sqrt(u), the polar area law rather than uniform angle.
  float l = 1.0f - slope, r = 1.0f + slope;
  float denom = l + LM_SQRT((1.0f - u) * l * l + u * r * r);
  float t = denom > 0.0f ? 2.0f * u / denom : 0.0f;
  return { theta_nodes[lo] + t * (theta_nodes[hi] - theta_nodes[lo]), flip };
}

// Replicates InitRay_rot + SampleSphericalPointsSph (simulator.cpp:138-150 +
// math.cpp:404/444). All distribution params are pre-converted to radians on
// the host so the kernel does no degree↔radian conversions.
//
// `out_attempts` (scrum-328.2 Step 1 attempt-count observability, plan §5):
// non-null → the caller receives this ray's rejection-loop iteration count.
// Since 330.3 every surviving path is rejection-free, so this is always 1; the
// facility is retained because a future rejection-based path would surface its
// acceptance rate here (the host-side SelectLatPath decision is deterministic
// and cannot substitute). null → no write, hot-path cost is one branch
// predicted off; production keeps passing null so the observation is compiled
// out at the call site.
LM_FN void sample_lat_lon_roll(LM_THREAD PcgStream& s, GenRootKernelParams gp, LM_DEVICE const float* lat_lut_theta,
                               LM_DEVICE const float* lat_lut_cdf, LM_DEVICE const float* lat_lut_flip,
                               LM_THREAD float& out_lon, LM_THREAD float& out_lat, LM_THREAD float& out_roll,
                               LM_THREAD int* out_attempts, LM_THREAD bool* out_flip = nullptr) {
  float phi = 0.0f;
  bool flip = false;
  float lon = 0.0f;
  int attempts_total = 1;  // every surviving path is rejection-free (330.3): always 1 attempt
  if (gp.lat_path == kLatPathFullSphere) {
    float u = pcg_uniform(s) * 2.0f - 1.0f;
    u = LM_CLAMP(u, -1.0f, 1.0f);
    phi = LM_ASIN(u);
    lon = pcg_uniform(s) * 2.0f * LM_PI_F;
  } else if (gp.lat_path == kLatPathNoRandom) {
    phi = gp.lat_mean_rad;
  } else if (gp.lat_path == kLatPathGaussLegacy) {
    float raw = pcg_get_dist(s, kDistGaussianLegacy, gp.lat_mean_rad, gp.lat_std_rad);
    normalize_latitude(raw, phi, flip);
  } else if (gp.lat_path == kLatPathLutInverseCdf) {
    const LatDraw draw = invert_lat_lut(pcg_uniform(s), lat_lut_theta, lat_lut_cdf, lat_lut_flip, gp.lat_lut_n);
    phi = LM_PI_2F - draw.theta;
    flip = pcg_uniform(s) < draw.flip_prob;
  }
  if (gp.lat_path != kLatPathFullSphere) {
    lon = pcg_get_dist(s, gp.az_type, gp.az_mean_rad, gp.az_std_rad);
  }
  float roll = pcg_get_dist(s, gp.roll_type, gp.roll_mean_rad, gp.roll_std_rad);
  if (flip) {
    lon += LM_PI_F;
    roll += LM_PI_F;
  }
  out_lon = lon;
  out_lat = phi;
  out_roll = roll;
  if (out_flip != nullptr) {
    *out_flip = flip;
  }
  if (out_attempts != nullptr) {
    *out_attempts = attempts_total;
  }
}

// --- Crystal rotation builder ---------------------------------------------

LM_FN void axis_angle_rotation_9(LM_THREAD const float* ax, float theta, LM_THREAD float* out) {
  float c = LM_COS(theta);
  float s = LM_SIN(theta);
  float cc = 1.0f - c;
  out[0] = ax[0] * ax[0] * cc + c;
  out[1] = ax[0] * ax[1] * cc - ax[2] * s;
  out[2] = ax[0] * ax[2] * cc + ax[1] * s;
  out[3] = ax[0] * ax[1] * cc + ax[2] * s;
  out[4] = ax[1] * ax[1] * cc + c;
  out[5] = ax[1] * ax[2] * cc - ax[0] * s;
  out[6] = ax[0] * ax[2] * cc - ax[1] * s;
  out[7] = ax[1] * ax[2] * cc + ax[0] * s;
  out[8] = ax[2] * ax[2] * cc + c;
}

LM_FN void chain_left_mul_9(LM_THREAD float* m, LM_THREAD const float* r) {
  // m <- r * m
  float t[9];
  for (uint32_t i = 0u; i < 3u; i++) {
    for (uint32_t j = 0u; j < 3u; j++) {
      t[i * 3 + j] = r[i * 3 + 0] * m[0 * 3 + j] + r[i * 3 + 1] * m[1 * 3 + j] + r[i * 3 + 2] * m[2 * 3 + j];
    }
  }
  for (uint32_t k = 0u; k < 9u; k++) {
    m[k] = t[k];
  }
}

// Computes R = Rz(lon - π) · Ry(lat - π/2) · Rz(roll) using individual axis
// rotations chained via Rotation::Chain (geo3d.cpp:32-46), matching
// BuildCrystalRotation in simulator.cpp:128-135. Stored row-major:
// mat9[i*3+j] = R_{ij}, identical to Rotation::mat_.
LM_FN void build_crystal_rotation_9(float lon, float lat, float roll, LM_THREAD float* mat9) {
  float ey[3] = { 0.0f, 1.0f, 0.0f };
  float ez[3] = { 0.0f, 0.0f, 1.0f };
  axis_angle_rotation_9(ez, roll, mat9);
  float middle[9];
  axis_angle_rotation_9(ey, lat - LM_PI_2F, middle);
  chain_left_mul_9(mat9, middle);
  float outer[9];
  axis_angle_rotation_9(ez, lon - LM_PI_F, outer);
  chain_left_mul_9(mat9, outer);
}

// d_crystal = R^T · d_world. Mirrors Rotation::ApplyInverse using the row-major
// mat_ layout (geo3d.cpp:77-87) — read column k of R = row k transposed.
LM_FN void apply_inverse_mat9(LM_THREAD const float* mat9, LM_THREAD const float* d_world, LM_THREAD float* d_crystal) {
  d_crystal[0] = mat9[0] * d_world[0] + mat9[3] * d_world[1] + mat9[6] * d_world[2];
  d_crystal[1] = mat9[1] * d_world[0] + mat9[4] * d_world[1] + mat9[7] * d_world[2];
  d_crystal[2] = mat9[2] * d_world[0] + mat9[5] * d_world[1] + mat9[8] * d_world[2];
}

// SampleTrianglePoint (geo3d.cpp:153-168). vtx9 = 3 vertices × 3 coords.
// `vtx9` lives in device memory (the per-session triangle pool) on both MSL
// and CUDA; LM_DEVICE expands to `device` on MSL and to empty on CUDA/host.
LM_FN void sample_triangle(LM_THREAD PcgStream& s, LM_DEVICE const float* vtx9, LM_THREAD float* out_p) {
  float u = pcg_uniform(s);
  float v = pcg_uniform(s);
  if (u + v > 1.0f) {
    u = 1.0f - u;
    v = 1.0f - v;
  }
  for (uint32_t k = 0u; k < 3u; k++) {
    float a = vtx9[k];
    float b = vtx9[3 + k];
    float c = vtx9[6 + k];
    out_p[k] = u * (b - a) + v * (c - a) + a;
  }
}

// SampleSphCapPoint (geo3d.cpp:171-205). Inputs already in radians. Single source
// for the MSL + CUDA gen_root_kernel (296.6): samples an incident direction
// within a cone of half_angle around the sun direction (lon, lat).
LM_FN void sample_sph_cap(LM_THREAD PcgStream& s, float lon, float lat, float half_angle, LM_THREAD float* out_d) {
  float c_cap = LM_COS(half_angle);
  float u = pcg_uniform(s);
  float x = u + (1.0f - u) * c_cap;
  float r = LM_SQRT(LM_FMAX(1.0f - x * x, 0.0f));
  float phi = pcg_uniform(s) * 2.0f * LM_PI_F;
  float y = LM_COS(phi) * r;
  float z = LM_SIN(phi) * r;
  float c_lon = LM_COS(lon);
  float s_lon = LM_SIN(lon);
  float c_lat = LM_COS(lat);
  float s_lat = LM_SIN(lat);
  out_d[0] = c_lon * c_lat * x - s_lon * y - c_lon * s_lat * z;
  out_d[1] = s_lon * c_lat * x + c_lon * y - s_lon * s_lat * z;
  out_d[2] = s_lat * x + c_lat * z;
}

// Device-side bijection on [0, n) — 4-round balanced Feistel with cycle-walk
// for non-power-of-2 n. Used by Metal/CUDA continuation-pool shuffle to remove
// the per-parent-CI correlation that legacy host Fisher-Yates breaks
// (explore-300; task-gpu-backend-recombine-shuffle).
//
// Each thread `i in [0, n)` computes `src = feistel_bijection(i, n, seed)`
// independently — no atomics, no host RNG, no sort. The output is a permutation
// of [0, n). cycle-walk: when the Feistel domain p = next_pow2(n) > n, iterate
// until the result falls in [0, n); for n in (p/2, p], expected iterations < 2.
//
// Small-n special cases: n<=1 returns i (trivial); n==2 returns i^1 (the
// p=h=1 case degenerates to all-zero output under the general Feistel form
// because the half-bit width = 0). The n==2 permutation is seed-INDEPENDENT —
// a 2-element set has exactly one non-trivial permutation (the swap), so this
// is a mathematical limit, not a missing seed dependency.
//
// Supported domain: n up to 2^30 (~1.07e9), far above any continuation-pool
// size (ray counts are in the millions at most). The bit-width loop is capped
// at 30 to keep `1u << bits` clear of the uint32 shift-UB boundary (bits==32).
LM_FN uint32_t feistel_bijection(uint32_t i, uint32_t n, uint32_t seed) {
  if (n <= 1u) {
    return i;
  }
  if (n == 2u) {
    return i ^ 1u;
  }
  // Balanced Feistel needs an EVEN bit-width domain so each half has equal
  // bit-width (else the split L|R wouldn't cover the whole p domain — e.g.
  // n=5 → next_pow2=8 has 3 bits, halves of 1+1=2 bits cover only 4 elements).
  // Round bit-width up to even (equivalent to next power-of-4 domain).
  // Cap at 30 so `1u << bits` never reaches the uint32 shift-UB boundary
  // (bits==32). n > 2^30 is unsupported (see domain note above); it would
  // degrade gracefully to the cycle-walk fallback rather than invoke UB.
  uint32_t bits = 0u;
  while (bits < 30u && (1u << bits) < n) {
    bits++;
  }
  if ((bits & 1u) != 0u) {
    bits++;
  }
  uint32_t half_bits = bits >> 1u;
  uint32_t hm = (1u << half_bits) - 1u;
  uint32_t round_const[4] = { 0x9E3779B9u, 0x85EBCA6Bu, 0xC2B2AE35u, 0x27D4EB2Fu };
  uint32_t cur = i;
  // Cycle-walk: at most O(p/n) iterations expected (p ≤ 4n by pow-of-4 rounding;
  // typical n=10^3-10^4 in our cont-pool use case gives ratio ≈ 1-1.6). Guard
  // bound 64 chosen for statistical safety — verified by Python harness in
  // scratchpad/task-gpu-backend-recombine-shuffle (n ∈ {2..100003}, 5 seeds).
  for (uint32_t guard = 0u; guard < 64u; guard++) {
    uint32_t L = (cur >> half_bits) & hm;
    uint32_t R = cur & hm;
    for (uint32_t k = 0u; k < 4u; k++) {
      uint32_t f = pcg_hash(seed ^ R ^ round_const[k]) & hm;
      uint32_t new_R = L ^ f;
      L = R;
      R = new_R;
    }
    uint32_t out = (L << half_bits) | R;
    if (out < n) {
      return out;
    }
    cur = out;
  }
  // Defensive fallback: mathematically unreachable for supported n (a finite
  // Feistel cycle always returns to [0,n); the Python harness measured a max
  // cycle-walk depth of 26, well under the guard of 64). If it IS reached, the
  // permutation contract is already broken — `cur % n` is NOT a bijection, so
  // the shuffle would silently double-count / drop rays. We still clamp into
  // [0,n) here (rather than return `cur`) so a broken state cannot cause an
  // out-of-bounds gather read on the GPU; the energy imbalance would surface
  // in parity tests.
  return cur % n;
}

// Projected-area entry weight — the one formula CPU InitRay_p_fid and the
// Metal / CUDA gen_root / transit_root kernels all multiply into a ray's weight
// at crystal entry. A ray born with a fixed weight meets orientation o of shape
// g with probability proportional to p(o)·p(g)·A(o,g,d); `proj_sum` =
// Σ max(-d·n·area, 0) over the shape's entry triangles IS A, and scaling the
// ray's weight by A / (S/2) (`s_total` = S = Σ area) supplies that missing
// factor. It is a weight multiplier, not a probability to draw against: it is
// the expectation of keeping the ray with that probability, applied to every
// ray so none is discarded (same expectation, no higher variance, no idle GPU
// lanes). S/2 bounds A for every convex body in every direction (the lit and
// unlit sides project to the same A and together are at most S), so the min()
// never binds on a valid crystal; it only guards float round-off. An empty shape
// (s_total == 0) weighs 0.
LM_FN float entry_weight(float proj_sum, float s_total) {
  const float s_half = s_total * 0.5f;
  return s_half > 0.0f ? LM_FMIN(1.0f, proj_sum / s_half) : 0.0f;
}

// RandomSample (geo3d.cpp:112-150) — categorical CDF with negative-weight clip.
// Mirrors host behavior: non-positive total falls back to bin 0.
LM_FN uint32_t categorical_sample(LM_THREAD const float* weights, uint32_t n, float u_in) {
  float total = 0.0f;
  for (uint32_t i = 0u; i < n; i++) {
    total += LM_FMAX(weights[i], 0.0f);
  }
  if (total <= 0.0f) {
    return 0u;
  }
  float target = u_in * total;
  float cumsum = 0.0f;
  for (uint32_t i = 0u; i < n; i++) {
    cumsum += LM_FMAX(weights[i], 0.0f);
    if (cumsum > target) {
      return i;
    }
  }
  return n - 1u;
}

// Conditional entry for a known local incidence and selected shape. CUDA passes
// sliced geometry with tri_off=0; Metal passes pool geometry and an absolute
// offset. The categorical draw is consumed even for an empty shape; only a
// nonempty shape consumes the two point draws. Empty slices never read geometry.
// Polygon lookup/sentinel conversion and source/carried weights belong to callers.
LM_FN uint32_t sample_projected_entry(LM_THREAD PcgStream& stream, LM_THREAD const float* d_crystal,
                                      LM_DEVICE const float* tri_norm, LM_DEVICE const float* tri_area,
                                      LM_DEVICE const float* tri_vtx, uint32_t tri_off, uint32_t tri_cnt,
                                      LM_THREAD float* p, LM_THREAD float& proj_sum, LM_THREAD float& s_total) {
  float proj_prob[kMaxTriPerKernel];
  uint32_t n_tri = tri_cnt;
  if (n_tri > kMaxTriPerKernel) {
    n_tri = kMaxTriPerKernel;
  }
  proj_sum = 0.0f;
  s_total = 0.0f;
  for (uint32_t t = 0u; t < n_tri; ++t) {
    uint32_t g = tri_off + t;
    float dot = d_crystal[0] * tri_norm[g * 3u + 0u] + d_crystal[1] * tri_norm[g * 3u + 1u] +
                d_crystal[2] * tri_norm[g * 3u + 2u];
    proj_prob[t] = LM_FMAX(-dot * tri_area[g], 0.0f);
    proj_sum += proj_prob[t];
    s_total += tri_area[g];
  }
  float u_cat = pcg_uniform(stream);
  uint32_t tri_id = tri_off + categorical_sample(proj_prob, n_tri, u_cat);
  if (tri_cnt == 0u) {
    p[0] = 0.0f;
    p[1] = 0.0f;
    p[2] = 0.0f;
  } else {
    sample_triangle(stream, tri_vtx + tri_id * 9u, p);
  }
  return tri_id;
}

}  // namespace lm_pcg
// NOLINTEND(readability-identifier-naming)

#endif  // LM_PCG_SHARED_H_
