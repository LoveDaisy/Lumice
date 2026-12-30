#include "core/simulator.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "config/color_gate_table.hpp"
#include "config/component_table.hpp"
#include "config/crystal_config.hpp"
#include "config/light_config.hpp"
#include "config/proj_config.hpp"
#include "config/raypath_color_config.hpp"
#include "config/render_config.hpp"
#include "config/sim_data.hpp"
#include "core/backend/cpu_trace_backend.hpp"
#include "core/backend/lamp_sampling.hpp"
#include "core/backend/trace_backend.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/buffer.hpp"
#include "core/crystal.hpp"
#include "core/device_filter_desc.hpp"
#include "core/divergent_sampler.hpp"
#include "core/filter_spec.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/lamp_transmission.hpp"
#include "core/math.hpp"
#include "core/ray_allocation.hpp"
#include "core/selected_lamp.hpp"
#include "core/shared/lamp_path_shared.h"
#include "core/shared/pcg_shared.h"
#include "core/spectral_sampling.hpp"
#include "core/trace_ops.hpp"
#include "core/wl_stratifier.hpp"
#include "core/worker_projection.hpp"
#include "util/env_knobs.hpp"
#include "util/fatal.hpp"
#include "util/illuminant.hpp"
#include "util/logger.hpp"
#include "util/queue.hpp"

#if defined(__APPLE__)
#include "core/backend/metal_trace_backend.hpp"
#endif

#if defined(LUMICE_CUDA_ENABLED)
#include "core/backend/cuda_trace_backend.hpp"
#endif

namespace lumice {

// Keep the chosen polygon word alongside the incident direction. Both are
// indexed by the compact root index, independent of hit-loop compaction.
struct LampIncidence {
  std::vector<divergent::Vec3> directions;
  std::vector<uint32_t> literals;
  std::vector<RaySeg> roots;
  std::vector<size_t> attempts;
};

static LampIncidence InitDivergentRays(RandomNumberGenerator& rng, const WlParam& wavelength, size_t count,
                                       const Crystal& crystal, size_t crystal_id, RayBuffer buffer[2],
                                       SegmentHistory all_data, float correction, const prism::PathSet* plan,
                                       float index, uint32_t seed, uint64_t& cursor, bool capture) {
  LampIncidence incident;
  incident.directions.reserve(count);
  if (plan) {
    incident.literals.reserve(count);
  }
  buffer[0].size_ = 0;
  for (size_t attempt = 0; attempt < count; ++attempt) {
    const size_t i = buffer[0].size_;
    auto& r = buffer[0][i];
    r.w_ = wavelength.weight_ * correction;
    if (plan) {
      const uint64_t root = cursor++;
      lm_pcg::PcgStream stream{ lm_pcg::pcg_seed_with_high(seed, static_cast<uint32_t>(root >> 32)),
                                static_cast<uint32_t>(root), 0 };
      uint32_t literal = 0;
      r.w_ *= divergent::SampleLampPath(*plan, index, stream, r.d_, r.p_, literal, true);
      if (!literal) {
        continue;  // Still charged in original_ray_num and emitted_ray_equivalent.
      }
      incident.literals.push_back(literal);
      r.from_face_ = kInvalidId;
      r.to_face_ = prism::EntryPolygon(literal);
    } else {
      const float z = 2 * rng.GetUniform() - 1;
      const float phi = 2 * math::kPi * rng.GetUniform();
      const float h = std::sqrt(std::max(0.0f, (1 - z) * (1 + z)));
      r.d_[0] = h * std::cos(phi);
      r.d_[1] = h * std::sin(phi);
      r.d_[2] = z;
    }
    incident.directions.push_back({ r.d_[0], r.d_[1], r.d_[2] });
    if (capture) {
      incident.attempts.push_back(attempt);
    }
    ++buffer[0].size_;
    r.crystal_rot_ = Rotation();
    r.prev_ray_idx_ = kInfSize;
    buffer[0].SetComponent(i, 0);
    if (buffer[0].HasChainIds()) {
      buffer[0].SetChainId(i, ChainIdInterningTable::kRootChainId);
    }
  }
  if (!plan) {
    InitRay_p_fid(crystal, buffer);
  }
  InitRay_other_info(crystal, crystal_id, all_data.Size(), buffer);
  if (capture) {
    for (size_t i = 0; i < buffer[0].size_; ++i) {
      incident.roots.push_back(buffer[0][i]);
    }
  }
  all_data.EmplaceBack(buffer[0]);
  return incident;
}

// HitSurface produces reflection then transmission. Follow transmission at
// entry and exit, reflection in between. An orbit match alone would allow
// another member to claim the proposal's weight. Reject before recording,
// color tagging, allocation tallies or analysis interning.
static void SelectLampChildren(RayBuffer& children, const std::vector<uint32_t>& literals, size_t base, size_t hit) {
  for (size_t j = 0; j < children.size_; ++j) {
    auto& r = children[j];
    const uint32_t remaining = literals.at(r.root_ray_idx_ - base) >> (4 * (hit + 1));
    // Propagate skips TIR children, leaving their destination slots stale.
    if (r.IsTir()) {
      r.to_face_ = kInvalidId;
      continue;
    }
    const bool transmit = hit == 0 || remaining == 0;
    const bool matches = remaining ? r.to_face_ == prism::EntryPolygon(remaining) : r.to_face_ == kInvalidId;
    if ((j % 2 != 0) != transmit || !matches) {
      r.w_ = -1;
      r.to_face_ = kInvalidId;
    }
  }
}


namespace {
uint32_t DeriveEffectiveSeed(uint32_t seed) {
  if (seed != 0) {
    return seed;
  }
  // Initialize only for random mode, once per process. Clock/thread entropy
  // also covers platforms where random_device is deterministic or unavailable.
  static std::atomic<uint32_t> counter{ [] {
    const auto wall = static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
    const auto monotonic = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto thread = static_cast<uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    uint32_t random = 0;
    try {
      random = std::random_device{}();
    } catch (const std::exception&) {
      // Entropy-device failures must not prevent default-mode rendering.
    }
    std::seed_seq entropy{ random,
                           static_cast<uint32_t>(wall),
                           static_cast<uint32_t>(wall >> 32),
                           static_cast<uint32_t>(monotonic),
                           static_cast<uint32_t>(monotonic >> 32),
                           static_cast<uint32_t>(thread),
                           static_cast<uint32_t>(thread >> 32) };
    uint32_t initial;
    entropy.generate(&initial, &initial + 1);
    return initial;
  }() };
  // Atomic allocation preserves uniqueness across construction threads for a
  // full cycle of the 2^32-1 nonzero seeds. Skip zero even after uint32 wrap:
  // passing it to a GPU backend would disable device generation.
  uint32_t effective;
  do {
    effective = counter.fetch_add(1, std::memory_order_relaxed);
  } while (effective == 0);
  return effective;
}

// The seed of a continued Run() (Simulator::SetContinuationIndex): a splitmix64 finalizer over
// (base, index), so neighbouring indices land on unrelated seeds rather than on base+1, base+2 —
// a seed that is merely offset by one would be the next worker's or the next server's seed, and
// the whole point is a stream nobody else traces. Never 0: 0 means "random" to every consumer of
// a seed, and a GPU backend handed 0 would switch device generation off.
uint32_t DeriveContinuationSeed(uint32_t base, uint32_t index) {
  uint64_t z = (static_cast<uint64_t>(base) << 32) | index;
  z += 0x9e3779b97f4a7c15ull;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  z ^= z >> 31;
  const auto mixed = static_cast<uint32_t>(z ^ (z >> 32));
  return mixed != 0 ? mixed : 1u;
}
}  // namespace

Simulator::Simulator(QueuePtrS<SimBatch> config_queue, QueuePtrS<SimData> data_queue, uint32_t seed)
    : config_queue_(std::move(config_queue)), data_queue_(std::move(data_queue)), stop_(false), idle_(true),
      seed_(seed), effective_seed_(DeriveEffectiveSeed(seed)), session_seed_(effective_seed_),
      rng_(seed != 0 ? seed :
                       static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count() ^
                                             (std::hash<std::thread::id>{}(std::this_thread::get_id())))) {}

Simulator::Simulator(Simulator&& other) noexcept
    : selected_lamp_(std::exchange(other.selected_lamp_, nullptr)),
      discard_selected_sim_data_(other.discard_selected_sim_data_), config_queue_(std::move(other.config_queue_)),
      data_queue_(std::move(other.data_queue_)), stop_(other.stop_.load()), idle_(other.idle_.load()),
      seed_(other.seed_), effective_seed_(other.effective_seed_), session_seed_(other.session_seed_),
      continuation_index_(other.continuation_index_.load(std::memory_order_acquire)),
      ordered_sun_roots_(other.ordered_sun_roots_), all_data_observer_(other.all_data_observer_),
      all_data_observer_ctx_(other.all_data_observer_ctx_), rng_(other.rng_), logger_(std::move(other.logger_)),
      preferred_backend_(other.preferred_backend_.load(std::memory_order_acquire)),
      analysis_chain_id_(other.analysis_chain_id_.load(std::memory_order_acquire)),
      chain_id_session_(other.chain_id_session_), chain_id_table_(std::move(other.chain_id_table_)),
      analysis_force_cpu_(other.analysis_force_cpu_.load(std::memory_order_acquire)),
      active_backend_(other.active_backend_.load(std::memory_order_acquire)),
      backend_active_(other.backend_active_.load(std::memory_order_acquire)) {
  // The observer is a raw function pointer plus a context that the test owns (typically a stack
  // object in the test body). Leaving it live on the moved-from object would let a later Run() on
  // that object call back into a context the mover has taken over.
  other.all_data_observer_ = nullptr;
  other.all_data_observer_ctx_ = nullptr;
}

Simulator& Simulator::operator=(Simulator&& other) noexcept {
  if (this == &other) {
    return *this;
  }

  selected_lamp_ = std::exchange(other.selected_lamp_, nullptr);
  discard_selected_sim_data_ = other.discard_selected_sim_data_;
  config_queue_ = std::move(other.config_queue_);
  data_queue_ = std::move(other.data_queue_);
  stop_ = other.stop_.load();
  idle_ = other.idle_.load();
  seed_ = other.seed_;
  effective_seed_ = other.effective_seed_;
  session_seed_ = other.session_seed_;
  continuation_index_.store(other.continuation_index_.load(std::memory_order_acquire), std::memory_order_release);
  ordered_sun_roots_ = other.ordered_sun_roots_;
  all_data_observer_ = other.all_data_observer_;
  all_data_observer_ctx_ = other.all_data_observer_ctx_;
  other.all_data_observer_ = nullptr;
  other.all_data_observer_ctx_ = nullptr;
  rng_ = other.rng_;
  logger_ = std::move(other.logger_);
  preferred_backend_.store(other.preferred_backend_.load(std::memory_order_acquire), std::memory_order_release);
  analysis_chain_id_.store(other.analysis_chain_id_.load(std::memory_order_acquire), std::memory_order_release);
  chain_id_session_ = other.chain_id_session_;
  chain_id_table_ = std::move(other.chain_id_table_);
  analysis_force_cpu_.store(other.analysis_force_cpu_.load(std::memory_order_acquire), std::memory_order_release);
  active_backend_.store(other.active_backend_.load(std::memory_order_acquire), std::memory_order_release);
  backend_active_.store(other.backend_active_.load(std::memory_order_acquire), std::memory_order_release);
  return *this;
}

void Simulator::SetPreferredBackend(BackendKind backend) {
  preferred_backend_.store(backend, std::memory_order_release);
}

void Simulator::SetAnalysisChainId(bool enabled, uint8_t symmetry, size_t capacity) {
  // The C boundary bounds the capacity at LUMICE_MAX_RAYPATH_CHAIN_CAPACITY, well inside uint32.
  analysis_chain_id_.store(ChainIdSession{ enabled, symmetry, static_cast<uint32_t>(capacity) },
                           std::memory_order_release);
}

void Simulator::SetAnalysisForceCpu(bool enabled) {
  analysis_force_cpu_.store(enabled, std::memory_order_release);
}

void Simulator::SetContinuationIndex(uint32_t index) {
  continuation_index_.store(index, std::memory_order_release);
}

namespace {

// Create a TraceBackend instance for this Run() entry. Precedence:
//   1) env-var LUMICE_TRACE_BACKEND (debug/CI override; legacy semantics):
//      - unset / empty / "legacy"   -> falls through to step 2
//      - "cpu_backend"               -> CpuTraceBackend
//      - "metal" on Apple            -> MetalTraceBackend
//      - "cuda" (LUMICE_CUDA_ENABLED) -> CudaTraceBackend if an eligible device
//                                       (>= sm_61) is present, else legacy CPU
//      - unknown / unavailable       -> nullptr (logged WARN)
//   2) preferred_backend (set by Server::SetPreferredBackend, default kCpu):
//      - kMetal on Apple             -> MetalTraceBackend
//      - kMetal elsewhere            -> nullptr (silent no-op; GUI checkbox
//                                       on non-Apple builds equates to CPU)
//      - kCuda (LUMICE_CUDA_ENABLED) -> CudaTraceBackend if an eligible device
//                                       (>= sm_61) is present, else legacy CPU;
//                                       runtime probe logged one-shot on both paths
//      - kCuda (no LUMICE_CUDA_ENABLED) -> nullptr (legacy CPU)
//   0) force_cpu (the analysis run's session property, Simulator::SetAnalysisForceCpu)
//      short-circuits BOTH steps: legacy CPU, and neither the env override nor the
//      preference is read. It sits above the env override on purpose — the analysis
//      run's contract is "CPU regardless of what the environment says", and an
//      override that outranked it would make that contract false on exactly the
//      machines (CI, `Lumice benchmark`) where the variable is set.
// Returns nullptr to keep the legacy CPU path (Simulator::SimulateOneWavelength).
// `*out_kind` (never null) receives the kind of what was returned: kCpu for nullptr AND
// for CpuTraceBackend — the question it answers is "which route", and both are the CPU
// one; the GPU kinds only for a live GPU backend.
std::unique_ptr<TraceBackend> CreateBackend(BackendKind preferred_backend, Logger& logger, bool force_cpu,
                                            BackendKind* out_kind) {
  *out_kind = BackendKind::kCpu;
  if (force_cpu) {
    return nullptr;
  }
  if (std::optional<std::string> override = env::TraceBackendOverride(logger)) {
    const std::string& name = *override;
    if (name.empty() || name == "legacy") {
      // fall through to preferred_backend
    } else if (name == "cpu_backend") {
      ILOG_INFO(logger, "LUMICE_TRACE_BACKEND=cpu_backend → routing via CpuTraceBackend");
      return std::make_unique<CpuTraceBackend>();
    } else if (name == "metal") {
#if defined(__APPLE__)
      ILOG_INFO(logger, "LUMICE_TRACE_BACKEND=metal → routing via MetalTraceBackend");
      *out_kind = BackendKind::kMetal;
      return std::make_unique<MetalTraceBackend>(&logger);
#else
      ILOG_WARN(logger, "LUMICE_TRACE_BACKEND=metal requested on non-Apple platform; falling back to legacy CPU");
      return nullptr;
#endif
    } else if (name == "cuda") {
#if defined(LUMICE_CUDA_ENABLED)
      ILOG_INFO(logger, "CUDA availability probe: {}", CudaDeviceDiagnostics());
      if (CudaDeviceAvailable()) {
        ILOG_INFO(logger, "LUMICE_TRACE_BACKEND=cuda → routing via CudaTraceBackend");
        *out_kind = BackendKind::kCuda;
        return std::make_unique<CudaTraceBackend>(&logger);
      }
      ILOG_WARN(logger, "LUMICE_TRACE_BACKEND=cuda requested but no eligible CUDA device; falling back to legacy CPU");
      return nullptr;
#else
      ILOG_WARN(logger,
                "LUMICE_TRACE_BACKEND=cuda requested but LUMICE_CUDA_ENABLED not set; falling back to legacy CPU");
      return nullptr;
#endif
    } else {
      ILOG_WARN(logger, "Unknown LUMICE_TRACE_BACKEND={}; falling back to preferred backend", name);
    }
  }
  // -Wswitch: exhaustive over BackendKind, no `default:` so adding a new enum
  // value forces the compiler to surface this site (and ResolveGpuRoute /
  // LUMICE_BackendAvailable below).
  switch (preferred_backend) {
    case BackendKind::kCpu:
      return nullptr;
    case BackendKind::kMetal:
#if defined(__APPLE__)
      ILOG_INFO(logger, "preferred_backend=metal → routing via MetalTraceBackend");
      *out_kind = BackendKind::kMetal;
      return std::make_unique<MetalTraceBackend>(&logger);
#else
      return nullptr;  // non-Apple: silent no-op (CPU)
#endif
    case BackendKind::kCuda:
#if defined(LUMICE_CUDA_ENABLED)
      ILOG_INFO(logger, "CUDA availability probe: {}", CudaDeviceDiagnostics());
      if (CudaDeviceAvailable()) {
        ILOG_INFO(logger, "preferred_backend=cuda → routing via CudaTraceBackend");
        *out_kind = BackendKind::kCuda;
        return std::make_unique<CudaTraceBackend>(&logger);
      }
      ILOG_WARN(logger, "preferred_backend=cuda but no eligible CUDA device; falling back to legacy CPU");
      return nullptr;
#else
      // CUDA backend gated behind LUMICE_CUDA_ENABLED=ON (dev49 docker /
      // CUDAToolkit hosts only). Mac / Windows builds without the gate take
      // the legacy CPU fallback.
      ILOG_WARN(logger, "preferred_backend=cuda but LUMICE_CUDA_ENABLED not set; falling back to legacy CPU");
      return nullptr;
#endif
  }
  return nullptr;
}

// Compatibility gate: even when a backend is selected, a particular batch may
// not be backend-eligible (more renderers than the backend can carry, lens/view
// limits, etc.). Falls back to legacy CPU on mismatch — logs WARN at most once
// per Run() via the per-Run() latches on `warned_*`.
//
// The whole batch goes one way or the other: every renderer of the batch is
// checked, and ONE that the backend cannot serve — by count (MaxRenderers) or
// by config (IsCompatible) — drops ALL of them to the legacy CPU path. There
// is no per-renderer mixing (some on device, some on host): today every device
// backend's IsCompatible is unconditionally true, so a mixed batch is not a
// reachable state, and the legacy path already serves N renderers correctly
// through its N host-side consumers — mixing would buy nothing anyone can
// observe.
bool CanUseBackend(const TraceBackend* backend, const SimBatch& batch, Logger& logger, bool& warned_no_renders,
                   bool& warned_multi_renderer, bool& warned_compat) {
  if (backend == nullptr) {
    return false;
  }
  if (batch.scene_->light_source_.lamp_ && !backend->SupportsDivergent()) {
    if (!warned_compat) {
      ILOG_WARN(logger, "TraceBackend does not support finite-distance lamps; falling back to CPU");
      warned_compat = true;
    }
    return false;
  }
  if (!batch.renders_ || batch.renders_->empty()) {
    if (!warned_no_renders) {
      ILOG_WARN(logger, "TraceBackend selected but SimBatch carries no renders_; falling back to legacy CPU");
      warned_no_renders = true;
    }
    return false;
  }
  if (batch.renders_->size() > backend->MaxRenderers()) {
    if (!warned_multi_renderer) {
      ILOG_WARN(logger,
                "TraceBackend carries at most {} renderer(s) per session (config has {}); falling back to legacy CPU",
                backend->MaxRenderers(), batch.renders_->size());
      warned_multi_renderer = true;
    }
    return false;
  }
  for (const auto& r : *batch.renders_) {
    if (!backend->IsCompatible(r)) {
      if (!warned_compat) {
        ILOG_WARN(logger,
                  "backend incompatible with render config (lens_type={}, el={:.2f}); falling back to legacy CPU for "
                  "every renderer of the batch",
                  static_cast<int>(r.lens_.type_), r.view_.el_);
        warned_compat = true;
      }
      return false;
    }
  }
  return true;
}

}  // namespace

void Simulator::Run() {
  if (selected_lamp_ && selected_lamp_->StopRequested()) {
    return;
  }
  ordered_sun_roots_ = 0;
  stop_ = false;
  ILOG_DEBUG(logger_, "Simulator::Run: entry");

  // A fixed seed means one Run() is one deterministic session, and this entry point is
  // where the session starts — so BOTH generators the CPU path draws from are re-seeded
  // here, at the same point, under the same condition: the thread-local global singleton
  // used by the sampling helpers (RandomSample, SampleTrianglePoint, SampleSphCapPoint, ...)
  // and this worker's own rng_ (wavelength draw, crystal shape/orientation, scattering
  // choices). rng_ used to be seeded at construction only, so every session after a
  // Simulator's first picked the stream up wherever the previous one had left it: the
  // second analysis a fixed-seed server ran reproduced neither the first's total energy
  // nor its rows, on every session, whatever the session before it was. The GPU backends
  // already keep this contract on their side (created per Run(), see below); this is the
  // legacy CPU path's half of it.
  //
  // A CONTINUED Run() (SetContinuationIndex) is the one session that must not start where the
  // previous one did: it adds rays to an accumulation that already holds that stream's rays.
  // It gets a seed of its own, derived here once and used for every generator this Run()
  // seeds — the two CPU ones below and the backend's (SessionSpec::seed). Deriving rather than
  // skipping the re-seed is what reaches the GPU backends: they are created per Run() and
  // seed themselves from what they are handed, so "do not re-seed" has nothing to say to them.
  const uint32_t continuation = continuation_index_.exchange(0, std::memory_order_acq_rel);
  session_seed_ = continuation == 0 ? effective_seed_ : DeriveContinuationSeed(effective_seed_, continuation);
  struct SelectedRunScope {
    SelectedLampCollector* collector;
    std::optional<RandomNumberGenerator> saved_tls;
    bool completed = false;
    SelectedRunScope(SelectedLampCollector* c, uint32_t seed) : collector(c) {
      if (collector) {
        collector->BeginRun(seed);
        auto& tls = RandomNumberGenerator::GetInstance();
        saved_tls.emplace(tls);
        // Domain-separate entry/pose sampling from the worker's direction and
        // placement stream. Equal mt19937 seeds couple the first direction to
        // the projected-face CDF and can remove an entire face's support.
        const uint32_t mixed = DeriveContinuationSeed(seed, 0x4c414d50u);
        const uint32_t tls_seed = mixed != seed ? mixed : (seed == 1 ? 2u : 1u);
        tls = RandomNumberGenerator(tls_seed);
      }
    }
    ~SelectedRunScope() {
      if (collector) {
        RandomNumberGenerator::GetInstance() = std::move(*saved_tls);
        collector->EndRun(completed);
      }
    }
  } selected_run(selected_lamp_, session_seed_);
  if (selected_lamp_) {
    // Fresh adapters also clear cached normal variates. Preserve the ordinary
    // Render reseeding contract and restore the caller's TLS stream on exit.
    rng_ = RandomNumberGenerator(session_seed_);
  } else if (seed_ != 0) {
    // seed_ != 0 implies effective_seed_ == seed_, so a plain Run() re-seeds with seed_ exactly as before.
    RandomNumberGenerator::GetInstance().SetSeed(session_seed_);
    rng_.SetSeed(session_seed_);
  }

  // Pick a TraceBackend once per Run() entry. nullptr keeps the legacy CPU
  // path (zero behavior change when LUMICE_TRACE_BACKEND is unset).
  //
  // ARCHITECTURAL INVARIANT (task-260.5, scrum-258.10): backend instances are
  // created PER Run() and never pooled or reused across Run()s. MetalTraceBackend
  // relies on this to implement the !seeded gate that resets both the RNG state
  // and root_ray_count exactly once per Run() — if a future refactor introduces
  // a backend pool, that gate's semantics must be revisited (cross-Run() PCG
  // determinism + counter rollover both depend on the per-Run() lifecycle here).
  BackendKind backend_kind = BackendKind::kCpu;
  auto backend =
      CreateBackend(preferred_backend_.load(std::memory_order_acquire), logger_,
                    selected_lamp_ != nullptr || analysis_force_cpu_.load(std::memory_order_acquire), &backend_kind);
  // Publish this Run()'s starting backend state. Covers both "GPU
  // preference honoured" (true, overwriting the ctor default) and "no backend at
  // all" (false — CPU preference, or a GPU preference CreateBackend could not
  // honour). The server's producer reads this to decide whether its per-batch
  // dispatch grain is still the right one; see Simulator::BackendActive().
  backend_active_.store(backend != nullptr, std::memory_order_release);
  active_backend_.store(backend_kind, std::memory_order_release);
  // Raypath-analysis session snapshot (see SetAnalysisChainId). One Run() is
  // one session: the interning table restarts from id 1 here, so a consumer
  // never sees ids from a previous session's table. At the session's capacity:
  // a change of size rebuilds the table, the same size (every render session,
  // and one analysis after another at one capacity) clears it in place.
  chain_id_session_ = analysis_chain_id_.load(std::memory_order_acquire);
  chain_id_table_.ReuseOrRebuild(chain_id_session_.capacity);
  if (chain_id_session_.enabled) {
    ILOG_INFO(logger_, "Raypath-analysis chain ids: ON (symmetry flags 0x{:x}, table capacity {})",
              chain_id_session_.symmetry, chain_id_session_.capacity);
  }
  // scrum-312 third-clock drain cadence cap + fresh window per Run().
  xyz_drain_batches_ = env::XyzDrainBatches(logger_, kDefaultXyzDrainBatches);
  geom_clock_ = env::GeomClock(logger_, kSmallBatchRayNum);
  xyz_win_ = XyzDrainWindow{};
  bool warned_no_renders = false;
  bool warned_multi_renderer = false;
  bool warned_compat = false;
  bool warned_chain_id_backend = false;

  CrystalCache crystal_cache;
  SimWorkspace workspace;
  std::vector<std::vector<double>> ray_alloc_carry;
  std::shared_ptr<LampRayAllocation> local_lamp_allocation;
  uint64_t prev_generation = 0;
  // Standard-illuminant wavelength per physics batch, stratified across the batches of
  // this Run() (see WavelengthStratifier). Run()-scoped so a fixed-seed session replays.
  WavelengthStratifier wl_stratifier;

  while (true) {
    // scrum-312 third-clock: producer-pause flush. When no batch is queued we are
    // about to block; drain any pending device XYZ window first so the consumer/
    // GUI sees the latest image at the natural display cadence (the producer
    // feeds a burst, pauses, we drain) instead of waiting for the next burst.
    if (xyz_win_.pending && config_queue_->Empty()) {
      DrainDeviceXyz(backend.get());
    }
    auto batch = config_queue_->Get();  // Will block until get one
    if (batch.ray_num_ == 0 || stop_) {
      ILOG_DEBUG(logger_, "Simulator::Run: exit (ray_num={}, stop={})", batch.ray_num_, stop_.load());
      break;
    }

    if (!batch.scene_) {
      ILOG_DEBUG(logger_, "Simulator::Run: exit (null scene)");
      break;
    }
    const auto& config = *batch.scene_;
    auto generation = batch.generation_;
    idle_ = false;
    {
      // One handoff, traced as PhysicsBatchCount() physics batches back to back (SimBatch
      // says why the two grains differ). Each iteration below is exactly what one queued
      // batch of PhysicsRayNum() rays used to be — its own wavelength draw, its own
      // ray-allocation snapshot, its own SimData — so a single worker consumes the same
      // RNG stream in the same order either way. stop_ is honoured between physics
      // batches, so a Stop() waits for at most one of them, as before.
      //
      // The SimData the iterations produce are collected in pending_sim_data_ and handed
      // to the consumer by FlushPendingSimData. The guard makes that hand-over
      // unconditional on every way out of this scope — the normal end, a stop_ break,
      // an exception — so no physics batch that finished is ever left behind, and it
      // runs BEFORE idle_ goes true below: a worker must not read as idle while it still
      // holds data the consumer has not been handed.
      struct FlushOnExit {
        Simulator& sim;
        explicit FlushOnExit(Simulator& s) : sim(s) {}
        FlushOnExit(const FlushOnExit&) = delete;
        FlushOnExit& operator=(const FlushOnExit&) = delete;
        ~FlushOnExit() { sim.FlushPendingSimData(); }
      } flush_on_exit(*this);
      const size_t physics_ray_num = batch.PhysicsRayNum();
      auto last_flush = std::chrono::steady_clock::now();
      for (size_t traced = 0; traced < batch.ray_num_; traced += physics_ray_num) {
        if (traced > 0 && stop_) {
          break;
        }
        const size_t sub_ray_num = std::min(physics_ray_num, batch.ray_num_ - traced);
        // Single derivation point for the config-constant half of the crystal count
        // (see the member's declaration for why it is not gated on a generation change).
        deterministic_crystal_count_ = DeterministicCrystalCount(config);
        deterministic_orientation_count_ = DeterministicOrientationCount(config);

        // Reset carry when config changes (new generation = new proportions).
        if (generation != prev_generation) {
          ray_alloc_carry.clear();
          local_lamp_allocation.reset();
          // Third-clock drain: flush the old generation's device XYZ window
          // BEFORE any new-generation batch traces into the (shared, persistent)
          // device buffer — otherwise the new generation's atomicAdds would mix into
          // the old generation's un-drained accumulation.
          DrainDeviceXyz(backend.get());
          prev_generation = generation;
        }

        // Online ray allocation (scene.ray_allocation = adaptive): ONE snapshot per
        // SimBatch, Loaded here and held for every wavelength of the batch, so the q
        // a ray is corrected by depends only on batches that finished before this one
        // started; every wavelength's tally is Accumulated right after it is traced.
        // Null on proportional and analysis batches — then nothing is loaded, nothing
        // is tallied, and the layers deal by p with every correction 1.0f.
        const std::shared_ptr<const RayAllocationSnapshot> ray_alloc_snapshot =
            batch.ray_alloc_online_ ? batch.ray_alloc_online_->Load() : nullptr;
        const RayAllocationSnapshot* ray_alloc = ray_alloc_snapshot.get();
        RayAllocationTally wl_tally;
        RayAllocationTally* tally_out = batch.ray_alloc_online_ ? &wl_tally : nullptr;
        auto deliver_tally = [&]() {
          if (batch.ray_alloc_online_ && !wl_tally.empty()) {
            if (batch.ray_alloc_online_->Accumulate(wl_tally)) {
              LogRayAllocationMilestone(*batch.ray_alloc_online_);
            }
            wl_tally.clear();
          }
        };

        std::optional<LayerRayDeal> lamp_deal;
        auto prepare_wavelength = [&](size_t line) {
          // Admission owns the wavelength boundary, including its allocation
          // mutation. Pre-admission rejection/cancellation leaves shared carry unchanged;
          // cancellation after Deal does not roll back its allocation.
          if (selected_lamp_) {
            if (selected_lamp_->StopRequested()) {
              stop_ = true;
              return false;
            }
            selected_lamp_->CheckScope(config, generation, session_seed_, sub_ray_num);
            selected_lamp_->BeginBatch();
          }
          if (!config.light_source_.lamp_ || config.ms_.empty()) {
            return true;
          }
          // Server batches share one authority across workers. Direct Simulator
          // callers get the same per-line clock within this Run/generation.
          if (!batch.lamp_ray_allocation_ && !local_lamp_allocation) {
            local_lamp_allocation = std::make_shared<LampRayAllocation>();
          }
          auto& allocation = batch.lamp_ray_allocation_ ? *batch.lamp_ray_allocation_ : *local_lamp_allocation;
          lamp_deal = allocation.Deal(config.ray_allocation_, config.ms_.front(),
                                      ray_alloc ? &ray_alloc->q.front() : nullptr, sub_ray_num, line);
          return true;
        };
        auto lamp_deal_ptr = [&]() { return lamp_deal ? &*lamp_deal : nullptr; };

        bool use_backend =
            CanUseBackend(backend.get(), batch, logger_, warned_no_renders, warned_multi_renderer, warned_compat);
        // Third write point of the "fell back" signal (the other two: right after
        // CreateBackend above, and the BackendUnavailableError catch below). A live
        // backend that CanUseBackend's gates refuse — no renders_, more renderers than
        // MaxRenderers(), an IsCompatible miss — runs this batch on the legacy CPU
        // path exactly as the catch block does, and until here said so only in a WARN
        // line: Server::BackendFellBack() / LUMICE_GetBackendFallbackFlag (the GUI's
        // poll, the CLI's stats line) read these two atomics and kept reporting the
        // GPU as active. The backend is NOT reset: it is intact, only this batch's
        // renders_ fail its preconditions, and renders_ does not change within one
        // Run(), so one flip holds for the Run() — the same once-per-Run() shape as
        // the `warned_*` latches. Analysis sessions never reach this branch: they
        // force CreateBackend to nullptr, so `backend` is already null there.
        if (!use_backend && backend && backend_active_.load(std::memory_order_acquire)) {
          backend_active_.store(false, std::memory_order_release);
          active_backend_.store(BackendKind::kCpu, std::memory_order_release);
        }
        // Analysis chain ids exist on the legacy CPU path only (v1, doc/raypath-
        // analysis-panel.md §2 ruling 1). Every backend route — CpuTraceBackend
        // via the env override as much as Metal / CUDA — leaves
        // SimData::outgoing_chain_id_ empty, and says so once rather than never.
        if (chain_id_session_.enabled && use_backend && !warned_chain_id_backend) {
          ILOG_WARN(logger_,
                    "Raypath-analysis chain ids are not populated on the trace-backend route; "
                    "outgoing_chain_id_ stays empty for this Run()");
          warned_chain_id_backend = true;
        }

        // renders_ can be null (e.g. an analysis batch) — mirror the same null-safety
        // CanUseBackend already applies to the backend gate above, so the legacy CPU path's
        // worker-side projection sees "no renderers" rather than dereferencing a null
        // shared_ptr.
        static const std::vector<RenderConfig> kNoRenders;
        const std::vector<RenderConfig>& renders = batch.renders_ ? *batch.renders_ : kNoRenders;

        // BackendUnavailableError signals the backend cannot run this
        // session (Metal PSO build failure on macOS 26.5, etc.). On first miss
        // we drop the backend instance for the remainder of the Run() (resetting
        // `backend` flips `use_backend` to false on the next CanUseBackend call)
        // and execute the current wavelength on the legacy CPU path here. Crystal
        // cache + workspace + ray_alloc_carry are in Run() scope, so the fallback
        // is a direct re-dispatch — no signature plumbing into the helper.
        auto run_with_backend = [&](const WlParam& wl_param, float emitted_weight) {
          // Self-guard: every current call site gates on a non-null backend, but this
          // keeps the lambda safe if a future caller forgets — same effect as the
          // catch-block fallback (run the legacy CPU path, report "backend not used").
          if (!backend) {
            SimulateOneWavelength(config, batch.raypath_color_.get(), wl_param, emitted_weight, sub_ray_num,
                                  crystal_cache, workspace, generation, ray_alloc_carry, ray_alloc, tally_out, renders,
                                  std::nullopt, lamp_deal_ptr());
            deliver_tally();
            return false;
          }
          // The deal was reserved once before tracing. Both routes consume the
          // same immutable counts/corrections if this backend rejects the batch.
          try {
            SimulateOneWavelengthWithBackend(*backend, config, *batch.renders_, batch.raypath_color_, wl_param,
                                             emitted_weight, sub_ray_num, generation, ray_alloc, tally_out,
                                             lamp_deal_ptr());
            deliver_tally();
            return true;
          } catch (const BackendUnavailableError& e) {
            ILOG_WARN(logger_,
                      "TraceBackend unavailable ({}); dropping backend and falling back to legacy CPU for the rest of "
                      "this Run()",
                      e.what());
            backend.reset();
            // The second and last write point of this signal. The server's
            // producer polls it so the batches it queues from here on shrink back to the
            // legacy grain instead of feeding 262144-ray single-wavelength batches to the
            // CPU path. Nothing synchronises this store with the producer's read — it only
            // has to be seen eventually, which narrows the mis-sized window rather than
            // closing it (batches already queued keep their size).
            backend_active_.store(false, std::memory_order_release);
            active_backend_.store(BackendKind::kCpu, std::memory_order_release);
            auto fallback = wl_param;
            std::optional<float> unit;
            if (config.light_source_.lamp_ && wl_param.wl_ == 0 &&
                std::holds_alternative<IlluminantType>(config.light_source_.spectrum_)) {
              // A failed device pool has no host wavelength. Sample the
              // replacement batch once, including its continuous residual.
              unit = wl_stratifier.NextUnit(rng_);
              fallback.wl_ = 380.f + *unit * 400.f;
              fallback.weight_ =
                  GetIlluminantSpd(std::get<IlluminantType>(config.light_source_.spectrum_), fallback.wl_);
            }
            SimulateOneWavelength(config, batch.raypath_color_.get(), fallback, emitted_weight, sub_ray_num,
                                  crystal_cache, workspace, generation, ray_alloc_carry, ray_alloc, tally_out, renders,
                                  unit, lamp_deal_ptr());
            deliver_tally();
            return false;
          }
        };

        const auto& spectrum = config.light_source_.spectrum_;
        if (auto* illuminant = std::get_if<IlluminantType>(&spectrum)) {
          if (!prepare_wavelength(0)) {
            break;
          }
          // Standard illuminant.
          // Only backends with a per-ray wavelength
          // pool (Metal, WlPoolSize() > 0) sample wavelength per-ray on device. For
          // those, the per-batch host sampling is deleted — it would only consume
          // rng_ and set a misleading curr_wl_. Pass a zero-wl WlParam so curr_wl_
          // stays 0: IF the per-ray wavelength is ever dropped upstream, the
          // consumer renders black (loud) instead of silently collapsing onto a
          // flat spectrum (the bug fixed in a101c53e). Pool-less backends (CPU /
          // cpu_backend / legacy) keep one wl per physics batch + its SPD weight, the wl
          // stratified across batches. Eligible CPU lamps remap that same unit draw
          // without changing the emitted weight.
          // The emitted weight charged to the normalization denominator is the
          // BAND EXPECTATION of this illuminant, not the weight of whichever
          // wavelength this batch happens to draw. Both sub-branches below use it:
          // the per-ray-pool branch has no host-side draw to speak of, and the
          // host-sampling branch has one whose weight varies ~20% per batch — using
          // it would make the same config render at a different brightness per seed.
          float emitted_weight = MeanIlluminantWeight(*illuminant);
          bool backend_per_ray_wl = use_backend && backend->WlPoolSize() > 0u;
          if (backend_per_ray_wl) {
            // The device owns the pool. A lamp fallback draws its host wavelength in the catch above.
            (void)run_with_backend(WlParam{}, emitted_weight);
          } else {
            const float unit = wl_stratifier.NextUnit(rng_);
            float wl = 380.0f + unit * 400.0f;  // [380, 780) nm
            float weight = GetIlluminantSpd(*illuminant, wl);
            WlParam wl_param{ wl, weight };
            if (use_backend) {
              run_with_backend(wl_param, emitted_weight);
            } else {
              SimulateOneWavelength(config, batch.raypath_color_.get(), wl_param, emitted_weight, sub_ray_num,
                                    crystal_cache, workspace, generation, ray_alloc_carry, ray_alloc, tally_out,
                                    renders, unit, lamp_deal_ptr());
              deliver_tally();
            }
          }
        } else {
          // Discrete wavelength list
          const auto& wl_params = std::get<std::vector<WlParam>>(spectrum);
          for (size_t line = 0; line < wl_params.size(); ++line) {
            const auto& wl_param = wl_params[line];
            if (stop_) {
              break;
            }
            if (!prepare_wavelength(line)) {
              break;
            }
            // Discrete spectrum: the traced weight IS deterministic, so the
            // denominator is charged with it directly — no expectation needed.
            if (use_backend && backend) {
              run_with_backend(wl_param, wl_param.weight_);
            } else {
              SimulateOneWavelength(config, batch.raypath_color_.get(), wl_param, wl_param.weight_, sub_ray_num,
                                    crystal_cache, workspace, generation, ray_alloc_carry, ray_alloc, tally_out,
                                    renders, std::nullopt, lamp_deal_ptr());
              deliver_tally();
            }
          }
        }

        // Age-based early hand-over: a heavy scene can spend long enough on one handoff
        // that waiting for its end would hold back the first image the user sees.
        if (!pending_sim_data_.empty()) {
          const auto now = std::chrono::steady_clock::now();
          if (now - last_flush >= std::chrono::milliseconds(kPendingSimDataMaxAgeMs)) {
            FlushPendingSimData();
            last_flush = now;
          }
        }
      }
    }  // flush_on_exit: hands over whatever this handoff still holds

    idle_ = true;
  }
  // scrum-312 third-clock: final flush on loop exit (ray_num==0 sentinel / stop /
  // null scene) so the last accumulation window is not lost on shutdown.
  DrainDeviceXyz(backend.get());
  selected_run.completed = true;
}


void Simulator::SimulateOneWavelength(const SceneConfig& config, const RaypathColorConfig* raypath_color,
                                      WlParam wl_param, float emitted_weight, size_t ray_num,
                                      CrystalCache& crystal_cache, SimWorkspace& workspace, uint64_t generation,
                                      std::vector<std::vector<double>>& ray_alloc_carry,
                                      const RayAllocationSnapshot* ray_alloc, RayAllocationTally* tally_out,
                                      const std::vector<RenderConfig>& renders, std::optional<float> illuminant_unit,
                                      const LayerRayDeal* lamp_deal) {
  size_t original_ray_num = ray_num;  // ray_num is overwritten in the ms loop; keep original for normalization.

  // Design 2 (task-engine-redirect-design2 Step 4): the CPU emit gate now
  // scans `raypath_color[].match[]` predicates on demand (not physical-filter
  // summands eagerly). Missing raypath_color → empty ColorGateTable → the
  // color pass in `CollectData` becomes a no-op (AC3).
  RaypathColorConfig empty_color;
  const RaypathColorConfig& color_cfg = (raypath_color != nullptr) ? *raypath_color : empty_color;
  ColorGateTable color_gate_table = BuildColorGateTable(color_cfg, config);
  ILOG_DEBUG(logger_, "ColorGateTable built: {} entries (legacy path)", color_gate_table.entries_.size());

  // This call's own tally (core/shared/ray_allocation_shared.hpp), sized only when
  // there is somewhere to deliver it; folded into `tally_out` after the ms loop so
  // a stop_ abort publishes nothing, exactly like the SimData it accompanies.
  RayAllocationTally tally;
  if (tally_out != nullptr) {
    tally.resize(config.ms_.size());
    for (size_t mi = 0; mi < config.ms_.size(); mi++) {
      tally[mi].assign(config.ms_[mi].setting_.size(), RayAllocationEntryTally{});
    }
  }

  // Preserve the recycled worker's grow-never-shrink saturation capacity even
  // while records are unobserved. The observer is selected before any append.
  size_t history_length = 0;
  workspace.history_capacity = std::max(workspace.history_capacity, ComputeAllDataCapacity(config, ray_num));
  const bool observed = all_data_observer_ != nullptr;
  SegmentHistory all_data =
      observed ? SegmentHistory(workspace.all_data) : SegmentHistory(history_length, workspace.history_capacity);
  // Raypath-analysis foundation: per-outgoing-ray chain id, parallel to
  // outgoing_w. Stays empty (and every chain-id column stays unallocated)
  // unless this Run() was entered in analysis mode.
  const bool chain_ids_on = chain_id_session_.enabled;
  if (observed) {
    workspace.all_data.Reset(workspace.history_capacity, chain_ids_on);
  }
  std::vector<TransmissionSample> transmission;
  std::vector<float> outgoing_d;
  std::vector<float> outgoing_w;
  // task-331.1: per-outgoing-ray component mask parallel to outgoing_d_/w_.
  // Phase-1 emits 0s (no producer wired), but the plumbing must exist so T2/T3
  // don't need to touch this legacy path.
  std::vector<uint64_t> outgoing_component;
  std::vector<uint32_t> outgoing_chain_id;
  auto& init_data = workspace.init_data;
  auto& buffer_data = workspace.buffer_data;
  init_data[0].size_ = 0;
  // Continuation pools carry no face sequence: a path is read where the ray's
  // fate is decided (CollectData), and the next layer's entry resets it before
  // anything else could.
  const auto kNoPaths = RayBuffer::RecorderColumn::kNone;
  // Single-ray EmplaceBack reserves one slot beyond the maximum exit count.
  init_data[1].Reset(ray_num * config.max_hits_ + 1, chain_ids_on, kNoPaths);

  std::vector<Crystal> all_crystals;
  all_crystals.reserve(16);
  std::vector<AxisDistribution> all_axis_dists;
  all_axis_dists.reserve(16);
  // How many STOCHASTIC crystal geometries this batch drew, i.e. how many times
  // below we reach the real CrystalMaker call with a param that actually
  // consumes the RNG. Distinct from all_crystals.size(), which also counts the
  // copies made when a shape is reused, and it deliberately excludes
  // deterministic draws — see the assignment at the end of this function.
  size_t stochastic_sample_count = 0;
  // The orientation counterpart, and NOT the same number: orientations are
  // resampled per ray with no reuse whatsoever (InitRay_rot loops over every ray
  // of the buffer even when the geometry above was served from cache), so this
  // counts rays, not geometry draws, and is legitimately far larger. Declared
  // beside stochastic_sample_count and therefore OUTSIDE the ms loop below, so
  // continuation layers' resampling (InitRayOtherMs) accumulates here too.
  size_t stochastic_orientation_sample_count = 0;

  // What the source emitted, in "rays at the nominal weight": N plus, over the
  // FIRST layer only, Σ_ci n_ci · (correction_ci − 1). Written that way rather
  // than as Σ n_ci · correction_ci so that it is N exactly — the old expression
  // — whenever every correction is 1.0f, including the layer that deals no rays
  // at all (every proportion zero), which the sum form would charge as 0.
  // Continuation layers re-deal rays that already exist, so they never add to
  // it: the denominator counts emissions, not hops.
  double emitted_ray_equivalent = static_cast<double>(original_ray_num);

  const bool divergent_mode = config.light_source_.lamp_.has_value();
  const auto schedule = DefaultPoolSchedule(divergent_mode, observed, chain_ids_on, !color_gate_table.entries_.empty());
  bool first_ms = true;
  for (size_t mi = 0; mi < config.ActiveLayerCount() && !stop_; mi++) {
    const auto& m = config.ms_[mi];
    const MsInfo single_scattering{};  // prob=0: every accepted exit is observed, not continued.
    const auto& collect_ms = divergent_mode ? single_scattering : m;
    auto ms_crystal_cnt = m.setting_.size();
    // partition_weights: what the partition deals by (p, or q under adaptive);
    // corrections: what each ray born into ci is scaled by (all 1.0f under p).
    // Lazy-initialize carry for this scattering layer.
    if (ray_alloc_carry.size() <= mi) {
      ray_alloc_carry.resize(config.ms_.size());
    }
    if (ray_alloc_carry[mi].size() != ms_crystal_cnt) {
      ray_alloc_carry[mi].assign(ms_crystal_cnt, 0.0);
    }

    LayerRayDeal local_deal;
    if (!lamp_deal || !first_ms) {
      local_deal = DealLayerRays(config.ray_allocation_, m, ray_alloc != nullptr ? &ray_alloc->q[mi] : nullptr, ray_num,
                                 ray_alloc_carry[mi], first_ms);
    }
    const auto& deal = lamp_deal && first_ms ? *lamp_deal : local_deal;
    const auto& alloc = deal.allocation;
    const auto& corrections = alloc.corrections;
    const auto& crystal_ray_num = deal.counts;
    emitted_ray_equivalent += deal.emitted_equivalent_delta;

    // NOTE: ray_num will change between scatterings.
    ResetHitLoopBuffers(buffer_data, ray_num, chain_ids_on, schedule);

    size_t init_ray_offset = 0;
    for (size_t ci = 0; ci < ms_crystal_cnt && !stop_; ci++) {
      const auto& s = m.setting_[ci];
      std::optional<DivergentEventSampler> divergent_sampler;
      std::optional<prism::PathSet> lamp_plan;
      uint64_t transmission_mask = 0;
      struct RootExit {
        divergent::LampExit exit{};
        lm_pcg::PcgStream stream{};
      };
      bool single = false;
      std::vector<RootExit> slots;
      if (divergent_mode) {
        divergent_sampler.emplace(*config.light_source_.lamp_, s.crystal_.axis_);
      }
      std::unique_ptr<FilterSpec> spec;
      std::vector<ColorSpecGroupOwned> color_groups_owned;
      std::vector<ColorSpecGroup> color_groups;
      // Raypath-analysis foundation: the (layer, crystal) fold rule for the two
      // intern points in the hit loop. Rebuilt per cn batch below because it
      // points at all_crystals, which may reallocate on the next emplace.
      ChainIdLayerContext chain_ctx_storage;
      const ChainIdLayerContext* chain_ctx = nullptr;

      // Design 2: color pass is keyed by CrystalConfig::id_ (user-visible id),
      // not ci (setting-slot index). The predicates for this (layer, crystal_id)
      // become a synthetic ComplexFilterParam (OR-of-singleton-AND-clauses) that
      // we feed to the same `FilterSpec::Create` machinery — its
      // `MatchSummandMask` then reports per-predicate matches without a second
      // predicate implementation. Depends only on config, so compute once per ci.
      ColorGatePlacement color_placement =
          ColorGatePlacementFor(color_gate_table, static_cast<IdType>(mi), s.crystal_.id_, s.population_);

      bool deterministic = IsDeterministic(s.crystal_.param_);

      // Orientation draws for this (layer, ci), added ONCE here rather than in
      // the cn loop below: whether the axis is stochastic is a ci-level
      // constant, and the cn loop's curr_ray_num sums to exactly
      // crystal_ray_num[ci], so the ci-level add is the same number without an
      // increment on the batch path. It is exact rather than an upper bound
      // because a `stop_` anywhere below returns before any SimData is
      // emplaced (see the `if (stop_) return;` after the ms loop) — a partial
      // count is never published.
      if (!divergent_mode && !s.crystal_.axis_.IsAxisDeterministic()) {
        stochastic_orientation_sample_count += crystal_ray_num[ci];
      }
      // Online tally, denominator half: what this (layer, entry) was dealt. Exact
      // for the same reason the orientation count above is — a stop_ below
      // returns before anything is published. Only a layer dealt by q is
      // measured: a proportional layer has no q to feed.
      RayAllocationEntryTally* tally_entry = nullptr;
      if (tally_out != nullptr && alloc.adaptive) {
        tally_entry = &tally[mi][ci];
        tally_entry->rays += crystal_ray_num[ci];
      }
      // The tally is of w with this entry's own correction divided out (see the
      // contract in core/shared/ray_allocation_shared.hpp); every root of this ci
      // was born at × corrections[ci], so one reciprocal serves the whole ci.
      const double tally_inv_c = corrections[ci] > 0.0f ? 1.0 / static_cast<double>(corrections[ci]) : 0.0;

      // Look up cross-call cache for deterministic crystal params.
      const CrystalParam* param_ptr = &s.crystal_.param_;
      const Crystal* cached_crystal = nullptr;
      if (deterministic) {
        for (const auto& [key, val] : crystal_cache) {
          if (key == param_ptr) {
            cached_crystal = &val;
            break;
          }
        }
      }

      // For deterministic params, create/copy crystal once per ci iteration.
      size_t ci_crystal_id = kInfSize;

      // geom_clock_ (LUMICE_GEOM_CLOCK, default kSmallBatchRayNum) sets how many
      // rays share one sampled shape. It doubles as the ray-batch size here,
      // exactly as the shipped constant did, so sweeping it moves both clocks at
      // once. Isolating the geometry effect from the batching effect therefore
      // needs a deterministic-params control run, where resampling is a no-op and
      // only the batching effect remains.
      if (selected_lamp_) {
        selected_lamp_->Entry(ci, 0, 0, corrections[ci], false);
      }
      for (size_t cn = 0; cn < crystal_ray_num[ci] && !stop_; cn += geom_clock_) {  // for a same crystal
        if (selected_lamp_ && selected_lamp_->StopRequested()) {
          stop_ = true;
          break;
        }
        size_t curr_ray_num = std::min(geom_clock_, crystal_ray_num[ci] - cn);
        size_t selected_geometry = kInfSize;

        size_t curr_crystal_id = 0;
        if (deterministic && ci_crystal_id != kInfSize) {
          // Reuse crystal from earlier batch in this ci loop
          curr_crystal_id = ci_crystal_id;
        } else if (cached_crystal != nullptr) {
          // Copy from cross-call cache (deterministic, first batch of this ci)
          curr_crystal_id = all_crystals.size();
          all_crystals.emplace_back(*cached_crystal);
          all_axis_dists.emplace_back(s.crystal_.axis_);
          ci_crystal_id = curr_crystal_id;
        } else {
          // Create new crystal (random params, or first-ever deterministic creation)
          curr_crystal_id = all_crystals.size();
          all_crystals.emplace_back(MakeCrystal(rng_, s.crystal_.param_));
          all_axis_dists.emplace_back(s.crystal_.axis_);
          // The ONLY branch that draws a geometry: the two above copy an
          // existing shape (from this ci loop, or from the per-Run() cache).
          // Deterministic draws are excluded from the counter because they are
          // already accounted for by the scene's config-constant term —
          // counting them here would put them in a per-worker sum and scale the
          // stat by the pool size.
          if (deterministic) {
            crystal_cache.emplace_back(param_ptr, all_crystals.back());
            cached_crystal = &crystal_cache.back().second;
            ci_crystal_id = curr_crystal_id;
          } else {
            stochastic_sample_count++;
          }
        }
        const auto& curr_crystal = all_crystals[curr_crystal_id];
        if (chain_ids_on) {
          chain_ctx_storage = MakeChainIdLayerContext(chain_id_table_, curr_crystal, s.crystal_.id_, s.crystal_.axis_,
                                                      chain_id_session_.symmetry);
          chain_ctx = &chain_ctx_storage;
        }
        if (divergent_mode && cn == 0) {
          const auto* simple = std::get_if<SimpleFilterParam>(&s.filter_.param_);
          const bool raypath = simple && std::holds_alternative<RaypathFilterParam>(*simple);
          // A lamp traces only layer zero, but even dormant layers put the
          // configured scene outside the single-population D65 optimization.
          const bool ordinary_d65 = simple && std::holds_alternative<NoneFilterParam>(*simple) &&
                                    s.filter_.action_ == FilterConfig::kFilterIn && config.ms_.size() == 1 &&
                                    ms_crystal_cnt == 1 && illuminant_unit &&
                                    std::get<IlluminantType>(config.light_source_.spectrum_) == IlluminantType::kD65;

          auto candidate = wl_param;
          if (illuminant_unit && (raypath || ordinary_d65)) {
            // Only SPD and XYZ enter the proposal. Neither crystal optics nor
            // the sampled wavelength are cached across physics batches.
            const auto type = std::get<IlluminantType>(config.light_source_.spectrum_);
            if (workspace.lamp_illuminant != type) {
              std::vector<WlEntry> pool;
              ComputeWlPool(curr_crystal, true, type, 0, 0, ResolveWlPoolSize(logger_), pool);
              // Fixed-point breakpoints exactly representable in float.
              workspace.lamp_cdf = spectral::WavelengthCdf(pool, 1u << 24);
              workspace.lamp_illuminant = type;
            }
            const auto sample = spectral::SampleContinuousWavelength(workspace.lamp_cdf, *illuminant_unit);
            candidate = { sample.wavelength, GetIlluminantSpd(type, sample.wavelength) * sample.correction };
          }

          const char* reason = "requires a simple raypath";
          if (ordinary_d65) {
            wl_param = candidate;
            // Residual selection excludes grouped output in both allocation modes;
            // independent transmission retains its existing compatibility rules below.
            single = SupportsCpuSingleExit(config, divergent_sampler->HasBeam(), divergent_sampler->Kind()) &&
                     renders.size() == 1 && !chain_ids_on && !color_cfg.exclusive_ && color_cfg.classes_.empty() &&
                     color_gate_table.entries_.empty();
          } else if (raypath) {
            // Validate the proposed index before adopting it. A rejected
            // orbit keeps the original stratified wavelength and weight.
            const auto desc = detail::BuildDeviceFilterDesc(s.filter_, curr_crystal, s.crystal_.axis_);
            const float index = curr_crystal.GetRefractiveIndex(candidate.wl_);
            reason = MakeLampPlan(s.crystal_.param_, curr_crystal, desc, { { index, candidate.weight_, 0, 0, 0 } },
                                  ms_crystal_cnt, false, lamp_plan.emplace());
            if (!reason) {
              wl_param = candidate;
            }
          }
          if (reason) {
            lamp_plan.reset();
          }
          if (selected_lamp_) {
            single = false;
            if (selected_lamp_->MakePlan(s.crystal_, curr_crystal, curr_crystal.GetRefractiveIndex(wl_param.wl_),
                                         wl_param.weight_, ms_crystal_cnt, lamp_plan.emplace())) {
              reason = nullptr;
            } else {
              lamp_plan.reset();
              reason = "selected capture uses ordinary postselection";
            }
          }
          if (lamp_plan && !workspace.lamp_root) {
            // Draw once from the Run's worker RNG. Even workers initialized
            // on the same clock tick have distinct session seeds.
            const auto high = static_cast<uint32_t>(rng_.GetUniformIndex(65536));
            workspace.lamp_seed = session_seed_ ^ (high << 16) ^ static_cast<uint32_t>(rng_.GetUniformIndex(65536));
          }
          const auto paths = lamp_plan ? lamp_plan->count : 0u;
          if (workspace.lamp_paths != paths) {
            workspace.lamp_paths = paths;
            if (reason) {
              ILOG_VERBOSE(logger_, "CPU lamp ordinary tracing: {}", reason);
            } else {
              ILOG_VERBOSE(logger_, "CPU lamp paths={}", paths);
            }
          }
        }
        const float refractive_index = curr_crystal.GetRefractiveIndex(wl_param.wl_);
        if (divergent_mode && cn == 0 && renders.size() == 1 && !chain_ids_on && !selected_lamp_ &&
            (!alloc.adaptive || !color_cfg.exclusive_) && color_cfg.classes_.empty()) {
          const auto desc = detail::BuildDeviceFilterDesc(s.filter_, curr_crystal, s.crystal_.axis_);
          const bool initial = !workspace.transmission_stream;
          const std::vector<WlEntry> pool{ { refractive_index, wl_param.weight_, 0, 0, 0 } };
          const auto direct = PlanTransmission(config, curr_crystal, desc, pool, crystal_ray_num[ci], ci,
                                               corrections[ci], std::get_if<ComplexFilterParam>(&s.filter_.param_));
          transmission_mask = direct.mask;
          if (transmission_mask) {
            if (initial) {
              ILOG_VERBOSE(logger_, "CPU lamp transmission mask={}", transmission_mask);
            }
            stochastic_orientation_sample_count += direct.TotalAttempts();
            // Keep the integral out of the per-ray float payload. Even a
            // whole physics batch can weigh less than half a float ulp at zero.
            const auto samples =
                SampleTransmission(config, direct, pool, session_seed_, workspace.transmission_stream, tally_entry);
            transmission.insert(transmission.end(), samples.begin(), samples.end());
          }
        }
        // The independent integral must own all straight paths before the
        // residual reservoir sees any exit. Eligibility is checked separately.
        if (cn == 0) {
          single = single && transmission_mask == 255u;
          if (single && !workspace.lamp_root) {
            const auto high = static_cast<uint32_t>(rng_.GetUniformIndex(65536));
            workspace.lamp_seed = session_seed_ ^ (high << 16) ^ static_cast<uint32_t>(rng_.GetUniformIndex(65536));
            ILOG_VERBOSE(logger_, "CPU lamp single exit seed={}", workspace.lamp_seed);
          }
        }
        // Reuse spec across cn batches when crystal is invariant (deterministic).
        // Random crystals: rebuild per cn batch since each batch may produce a new crystal.
        if (!spec || !deterministic) {
          spec = FilterSpec::Create(s.filter_, curr_crystal, s.crystal_.axis_, config.max_hits_);
          // Design 2 + scrum-color-predicate-symmetry: build per-symmetry
          // color spec groups. Each group synthesises one ComplexFilterParam
          // (its predicates as OR-summands) wrapped in a FilterConfig carrying
          // the group's symmetry — so `FilterSpec::Create` runs
          // `ReduceRaypath`/`ExpandRaypath` on the color predicates the same
          // way it does on the physical filter (a12: no re-implementation).
          color_groups_owned = BuildColorSpecGroups(color_placement, curr_crystal, s.crystal_.axis_);
          color_groups.clear();
          color_groups.reserve(color_groups_owned.size());
          for (auto& g : color_groups_owned) {
            color_groups.push_back({ g.spec.get(), &g.bits });
          }
        }

        // 1. Initialize data
        const size_t divergent_root_base = all_data.Size();
        LampIncidence divergent_incident;
        bool entry_misses = false;
        if (divergent_mode) {
          divergent_incident =
              InitDivergentRays(rng_, wl_param, curr_ray_num, curr_crystal, curr_crystal_id, buffer_data, all_data,
                                corrections[ci], lamp_plan ? &*lamp_plan : nullptr, refractive_index,
                                workspace.lamp_seed, workspace.lamp_root, selected_lamp_ != nullptr);
          if (selected_lamp_) {
            selected_lamp_->Entry(ci, curr_ray_num, divergent_incident.roots.size(), corrections[ci],
                                  lamp_plan.has_value());
          }
        } else if (first_ms) {
          entry_misses = InitRayFirstMs(rng_, config.light_source_.param_, wl_param, curr_ray_num,  // input
                                        curr_crystal, curr_crystal_id, s.crystal_.axis_,            // input
                                        buffer_data, all_data,                                      // output
                                        corrections[ci], spec.get());                               // input
        } else {
          entry_misses = InitRayOtherMs(rng_, init_data, curr_ray_num,                    // input
                                        curr_crystal, curr_crystal_id, s.crystal_.axis_,  // input
                                        buffer_data, all_data, init_ray_offset,           // output
                                        corrections[ci], spec.get());                     // input
        }

        if (single) {
          slots.assign(curr_ray_num, RootExit{});
          for (auto& slot : slots) {
            const uint64_t id = workspace.lamp_root++;
            const auto seed = lm_pcg::pcg_seed_with_high(workspace.lamp_seed, static_cast<uint32_t>(id >> 32));
            slot.stream = divergent::ExitStream(seed, static_cast<uint32_t>(id));
          }
        }
        // Deferred placements have no live buffer index. Their sole component is
        // zero and the transmission gate excludes chain interning.
        const auto emit = [&](size_t j, float x, float y, float z, float weight, uint32_t& chain_id) {
          outgoing_d.insert(outgoing_d.end(), { x, y, z });
          outgoing_w.push_back(weight);
          if (tally_entry != nullptr) {
            const double w = static_cast<double>(weight) * tally_inv_c;
            tally_entry->sum_w += w;
            tally_entry->sum_w2 += w * w;
          }
          outgoing_component.push_back(j == kInfSize ? 0 : buffer_data[1].ComponentAt(j));
          if (chain_ctx != nullptr) {
            // Spatially rejected events must not consume analysis-table capacity.
            if (chain_id == ChainIdInterningTable::kRootChainId) {
              chain_id = InternRayChainId(*chain_ctx, buffer_data[1], j);
            }
            outgoing_chain_id.push_back(chain_id);
          }
        };

        const auto place = [&](const divergent::Event& event, size_t j) {
          uint32_t chain_id = ChainIdInterningTable::kRootChainId;
          std::optional<DivergentEventSampler::Provenance> provenance;
          if (selected_lamp_) {
            provenance.emplace();
          }
          const auto samples = divergent_sampler->Sample(event, rng_, provenance ? &*provenance : nullptr);
          stochastic_orientation_sample_count += DivergentEventSampler::kReuse;
          std::optional<SelectedLampOptical> captured;
          size_t selected_optical = kInfSize;
          const bool selected =
              selected_lamp_ && j != kInfSize && selected_lamp_->Matches(s.crystal_.id_, buffer_data[1].RecorderAt(j));
          if (selected) {
            const auto& exit = buffer_data[1][j];
            const size_t root = exit.root_ray_idx_ - divergent_root_base;
            const auto& start = divergent_incident.roots.at(root);
            captured.emplace();
            captured->optical = event;
            captured->entry_point = { start.p_[0], start.p_[1], start.p_[2] };
            captured->exit_point = { exit.p_[0], exit.p_[1], exit.p_[2] };
            captured->root_weight = start.w_;
            captured->entry_polygon = start.to_face_;
            captured->refractive_index = refractive_index;
            captured->entry = ci;
            captured->root_attempt = cn + divergent_incident.attempts.at(root);
            captured->literal = buffer_data[1].RecorderAt(j);
          }
          for (int sample = 0; sample < samples.count; ++sample) {
            const auto& p = samples.placements[sample];
            if (selected) {
              selected_lamp_->Add(curr_crystal, selected_geometry, *captured, p, provenance->sources[sample],
                                  provenance->reuse[sample], provenance->branch[sample], sample, outgoing_w.size(),
                                  wl_param.wl_, selected_optical);
            }
            emit(j, -p.sky.x, -p.sky.y, -p.sky.z, p.weight, chain_id);
          }
        };

        if (schedule == HitSchedule::kOrderedSun) {
          const auto accept = [&emit](const RaySeg& ray, const RaypathRecorder&) {
            if (ray.IsOutgoing()) {
              uint32_t unused = ChainIdInterningTable::kRootChainId;
              emit(kInfSize, ray.d_[0], ray.d_[1], ray.d_[2], ray.w_, unused);
            }
          };
          TraceOrderedSun(rng_, { curr_crystal, refractive_index, collect_ms, spec.get(), nullptr, entry_misses },
                          buffer_data, init_data[1], all_data, config.max_hits_, stop_, std::cref(accept));
          ordered_sun_roots_ += curr_ray_num;
          continue;
        }

        // 2. Start tracing
        for (size_t i = 0; i < config.max_hits_ && !stop_; i++) {
          if (selected_lamp_ && selected_lamp_->StopRequested()) {
            stop_ = true;
            break;
          }
          if (buffer_data[0].size_ == 0) {
            break;
          }
          // Raypath-analysis intern point #1 — continuation hand-off — is
          // folded inside TraceCrystalHit (CollectData), which still holds the
          // continuing rays' face sequences when it hands them to the pool.
          TraceCrystalHit(rng_,
                          { curr_crystal, refractive_index, collect_ms, spec.get(),
                            color_groups.empty() ? nullptr : &color_groups, entry_misses && i == 0, chain_ctx },
                          buffer_data, init_data, [&](RayBuffer& children) {
                            if (lamp_plan) {
                              SelectLampChildren(children, divergent_incident.literals, divergent_root_base, i);
                            }
                          });

          // 2.4 Account for segments and collect outgoing rays (d/w pre-pack).
          all_data.EmplaceBack(buffer_data[1]);
          for (size_t j = 0; j < buffer_data[1].size_; j++) {
            const auto& r = buffer_data[1][j];
            if (r.IsOutgoing()) {
              if (divergent_sampler) {
                if (transmission_mask && i < 3) {
                  const auto& path = buffer_data[1].RecorderAt(j);
                  const auto len = path.size_;
                  if (transmission_mask & divergent::LampExitBit(len, path.data_[0], len >= 2 ? path.data_[1] : 0,
                                                                 len == 3 ? path.data_[2] : 0)) {
                    continue;
                  }
                }
                if (single) {
                  auto& slot = slots.at(r.root_ray_idx_ - divergent_root_base);
                  divergent::OfferExit(slot.exit, { r.d_[0], r.d_[1], r.d_[2] }, r.w_, slot.stream);
                  continue;
                }
                const auto u = divergent_incident.directions.at(r.root_ray_idx_ - divergent_root_base);
                const divergent::Event event{ u, { r.d_[0], r.d_[1], r.d_[2] }, r.w_ };
                place(event, j);
              } else {
                uint32_t chain_id = ChainIdInterningTable::kRootChainId;
                emit(j, r.d_[0], r.d_[1], r.d_[2], r.w_, chain_id);
              }
            }
          }
        }  // hit loop
        for (size_t j = 0; j < slots.size() && !stop_; ++j) {
          const auto& winner = slots[j].exit;
          if (winner.mass > 0) {
            place({ divergent_incident.directions.at(j), winner.dir, winner.weight }, kInfSize);
          }
        }
      }  // small batch loop
    }  // crystal loop

    if (divergent_mode) {
      break;  // Single scattering: never sample, trace or shuffle later layers.
    }
    ray_num = init_data[1].size_;
    init_data[0].Reset(ray_num * (config.max_hits_ + 1), chain_ids_on, kNoPaths);
    std::swap(init_data[0], init_data[1]);

    // Shuffle init_data. SwapRay (not std::swap(buf[i],buf[j])) so each ray's
    // OR-accumulated component mask stays paired with it across the layer
    // boundary — operator[] only exposes RaySeg, so a plain swap would leave the
    // parallel components_ array behind and decorrelate the cross-layer mask
    // (task-331.3). RNG draw order is unchanged (SwapRay draws nothing).
    for (size_t i = 0; i < init_data[0].size_; i++) {
      size_t j = rng_.GetUniformIndex(init_data[0].size_ - i) + i;
      init_data[0].SwapRay(i, j);
    }

    first_ms = false;
  }  // ms loop
  if (stop_) {
    if (selected_lamp_) {
      selected_lamp_->AbortBatch();
    }
    return;
  }
  if (tally_out != nullptr) {
    *tally_out = std::move(tally);
  }

  SimData sim_data;
  ILOG_TRACE(logger_, "Run: get config: ray({}), wl({:.1f},{:.2f})", original_ray_num, wl_param.wl_, wl_param.weight_);
  sim_data.curr_wl_ = wl_param.wl_;
  sim_data.generation_ = generation;
  assert(all_crystals.size() == all_axis_dists.size());
  sim_data.crystals_ = std::move(all_crystals);
  sim_data.crystal_axis_dists_ = std::move(all_axis_dists);
  // Test-only observation seat for the raw ray segments (see
  // Simulator::SetAllDataObserverForTest). Synchronous, on this thread, before
  // the batch is published; nullptr in production.
  if (all_data_observer_ != nullptr) {
    all_data_observer_(all_data_observer_ctx_, workspace.all_data);
  }
  // The buffer stays in the workspace; only its segment count travels.
  sim_data.ray_seg_count_ = all_data.Size();
  sim_data.outgoing_d_ = std::move(outgoing_d);
  sim_data.outgoing_w_ = std::move(outgoing_w);
  sim_data.outgoing_component_ = std::move(outgoing_component);  // task-331.1

  // Worker-side projection sidecars (legacy CPU route only): project every outgoing ray of
  // this batch into each renderer's pixel space and into the anchor plane right here, on
  // the worker thread, instead of leaving it for RenderConsumer::Consume /
  // AnchorConsumer::Consume. On this route the projection is ~95% of the consumer's time
  // and the consumer is a single thread, while the workers are already parallel. `renders`
  // is empty on any batch with no renderer (an analysis session's batches carry a null
  // renders_), which leaves both sidecars empty — the "consumer projects itself" path.
  BuildWorkerProjectionSidecars(sim_data, renders, transmission);

  if (chain_ids_on) {
    sim_data.outgoing_chain_id_ = std::move(outgoing_chain_id);
    // Only the entries this batch added: the consumer rebuilds the trie
    // incrementally, and every parent an entry names was delivered earlier.
    sim_data.chain_id_table_delta_ = chain_id_table_.FlushDelta();
    // And how many chains the bounded table could not hold this batch: their
    // rays carry kOverflowChainId above, this is what that sentinel stands for.
    sim_data.chain_id_overflow_count_ = static_cast<uint32_t>(chain_id_table_.ConsumeOverflowCount());
    // Tag the batch with who interned those ids, so a consumer fed by several
    // workers can keep their id spaces apart (ChainIdMerger).
    sim_data.producer_effective_seed_ = effective_seed_;
  }
  sim_data.root_ray_count_ = original_ray_num;
  // Not `emitted_weight * original_ray_num`: under adaptive allocation the rays
  // of one batch are not all at the nominal weight, and the denominator has to
  // charge what was actually emitted — see emitted_ray_equivalent above.
  // Identical to the old expression whenever every correction is 1.0f.
  sim_data.emitted_energy_ = emitted_weight * static_cast<float>(emitted_ray_equivalent);
  if (selected_lamp_) {
    selected_lamp_->CommitBatch(original_ray_num, wl_param.wl_, sim_data.emitted_energy_);
  }
  // Newly DRAWN stochastic geometries, not materialised instances. `crystals_`
  // keeps every instance (the consumers index into it by per-ray crystal id and
  // need the reuse copies), but reporting its size made the stat a function of
  // the batch schedule: a deterministic scene re-copied its cached shape once
  // per small batch, so the run-level sum grew with ray_num / batch size
  // instead of describing the scene. The deterministic half of the scene rides
  // the config-constant field below instead of any per-batch counter, which is
  // what also keeps it from scaling with the worker pool (every worker runs
  // this function on its own Simulator).
  sim_data.stochastic_crystal_sample_count_ = stochastic_sample_count;
  sim_data.deterministic_crystal_count_ = deterministic_crystal_count_;
  sim_data.stochastic_orientation_sample_count_ = stochastic_orientation_sample_count;
  sim_data.deterministic_orientation_count_ = deterministic_orientation_count_;
  // Not enqueued here: Run() hands a handoff's SimData over in one go (see
  // pending_sim_data_).
  if (!selected_lamp_ || !discard_selected_sim_data_) {
    pending_sim_data_.push_back(std::move(sim_data));
  }
}

// Backend-routed wavelength step (TraceBackend seam integration, scrum-258.1).
// Mirrors the wavelength-loop semantics of SimulateOneWavelength but delegates
// trace -> recorder -> projection to the supplied backend (CPU or Metal) and
// then routes the backend's world-space EXIT rays back into the legacy
// consumer projection path via SimData.outgoing_d_/w_. This is the canonical
// exit-seam buffer-egress path: the backend reports {dir, weight} per exit
// ray; the consumer projects + XYZ-accumulates them exactly as it does for
// Metal-OFF, so backend / legacy paths share the same downstream pipeline.
//
// Behaviour change vs the original 252.3 image-seam path:
//   - No ReadbackImage / no Y-channel reverse-compute. The backend's
//     per-batch O(W*H) image readback is replaced by an O(exit rays)
//     buffer copy (see TraceBackend::ReadbackExitRays).
//   - SimData carries outgoing_d_/w_ as the single payload form; the consumer
//     derives the outgoing-ray count from outgoing_w_.size().
//   - root_ray_count_ = ray_num distinguishes a valid backend batch from
//     the queue shutdown sentinel (default-constructed SimData has
//     root_ray_count_ == 0); the sentinel discriminator lives in
//     server.cpp::ConsumeData (固化 with this change, scrum-258.1 Step 3).
//
// `stop_` is checked between TraceLayer/Recombine calls. On stop the session
// is closed via EndSession (RAII-equivalent) but no SimData is emplaced.
void Simulator::LogRayAllocationMilestone(const RayAllocationOnline& online) {
  LogRayAllocationState(logger_, online, "RayAllocationOnline");
}

void Simulator::DrainDeviceXyz(TraceBackend* backend) {
  // Drain-OR-settle the pending third-clock window: with a live backend this
  // reads the device XYZ accumulator back into a SimData and enqueues it; with a
  // null backend (task-282 fallback killed it mid-window) it enqueues a degenerate
  // credit-only SimData instead — so the sim_scene_cnt_ books stay balanced even
  // though the device image is unrecoverable. Callers should NOT assume a real
  // image always lands.
  // Takes a pointer (not a reference like SimulateOneWavelengthWithBackend)
  // because the Run() flush sites pass `backend.get()`, and `backend` CAN be null
  // there: the task-282 fallback resets it to null mid-Run() on
  // BackendUnavailableError. See the backend==nullptr branch below for how the
  // pending window's counter debt is still settled in that degraded case.
  // (SimulateOneWavelengthWithBackend stays a reference: run_with_backend gates on
  // non-null before calling it.)
  // scrum-312 third-clock drain: read the persistent device XYZ accumulator into
  // a SimData carrying the WINDOW-aggregated root/crystal counts, enqueue it, and
  // reset the window. ReadbackXyzAccum zeroes the device buffer after the copy so
  // the next window starts clean. No-op when nothing has accumulated.
  if (!xyz_win_.pending) {
    return;
  }
  SimData sim_data;
  sim_data.curr_wl_ = xyz_win_.wl;
  sim_data.generation_ = xyz_win_.generation;
  sim_data.root_ray_count_ = xyz_win_.root_rays;
  sim_data.emitted_energy_ = xyz_win_.emitted_energy;
  sim_data.stochastic_crystal_sample_count_ = xyz_win_.stochastic_crystal_samples;
  // OVERWRITE semantics, same as color_degrade_counts_ below: a config constant
  // is carried through the window, never summed over its batches.
  sim_data.deterministic_crystal_count_ = xyz_win_.deterministic_crystals;
  sim_data.stochastic_orientation_sample_count_ = xyz_win_.stochastic_orientation_samples;
  sim_data.deterministic_orientation_count_ = xyz_win_.deterministic_orientations;
  // task-color-degrade-gui-surfacing: carry the window's GPU color-degrade tally
  // into the drained SimData (config constant, direct copy — not accumulated).
  sim_data.color_degrade_counts_ = xyz_win_.color_degrade_counts_;
  // This one SimData stands in for xyz_win_.calls per-wavelength calls; ConsumeData
  // decrements sim_scene_cnt_ by this so the counter invariant stays balanced.
  sim_data.sim_scene_credit_ = xyz_win_.calls;
  if (backend != nullptr) {
    // Normal drain: pull the accumulated planes off the device — one per renderer.
    ReadbackDevicePlanes(*backend, xyz_win_.dims, sim_data);
    // task-358.1 Step 4: drain the device per-color-class Y-lane accumulator.
    // No-op (empty vector, class_count=0) when the backend / session carries no
    // raypath_color config — consumer's ConsumeDeviceFused path stays byte-
    // identical to pre-358.1 (AC4).
    backend->ReadbackClassLanes(sim_data.lane_pixel_data_, sim_data.lane_class_count_);
    // The exposure anchor plane, on the same drain cadence and with the same waited-on
    // guarantee. Empty for backends that do not accumulate one — the host-side
    // AnchorConsumer then has outgoing rays to project instead, and this is not one of
    // those paths only because SupportsDeviceXyzAccum() is true here.
    backend->ReadbackAnchorBuffer(sim_data.anchor_y_pixel_data_);
  } else {
    // Degraded path (code-review round-2 Major): backend went null mid-window via
    // the task-282 fallback. The device image is unrecoverable, but we MUST still
    // emplace so ConsumeData decrements sim_scene_cnt_ by this window's credit —
    // else the increments GenerateScene already counted for these batches are
    // never balanced and the server never idles (the "producer++ / consumer--
    // must stay bound" invariant; dropping the window entirely reintroduces the
    // historical IDLE-hang class). Empty xyz_pixel_data_ → the consumer's 0-exit
    // path decrements without accumulating. root_ray_count_ stays > 0 so this is
    // not mistaken for the shutdown sentinel (rays_ empty && root_ray_count_ == 0).
    ILOG_WARN(logger_,
              "DrainDeviceXyz: backend null mid-window; settling {} credit with empty image "
              "(device data lost to fallback)",
              xyz_win_.calls);
  }
  data_queue_->Emplace(std::move(sim_data));
  xyz_win_ = XyzDrainWindow{};
}

// Size one SimData XYZ plane per renderer to its resolution and read every plane (plus its
// landed weight) back in ONE seam call. The two device-fused drain sites below (third-clock
// window and legacy per-batch) share this so the per-renderer sizing rule has one owner.
void Simulator::ReadbackDevicePlanes(TraceBackend& backend, const std::vector<std::pair<int, int>>& dims,
                                     SimData& sim_data) {
  sim_data.xyz_pixel_data_.resize(dims.size());
  std::vector<XyzImageData> xyz_out(dims.size());
  for (size_t i = 0; i < dims.size(); i++) {
    const size_t pix = static_cast<size_t>(dims[i].first) * static_cast<size_t>(dims[i].second);
    sim_data.xyz_pixel_data_[i].resize(pix * 3u);
    xyz_out[i].data = sim_data.xyz_pixel_data_[i].data();
    xyz_out[i].width = dims[i].first;
    xyz_out[i].height = dims[i].second;
  }
  backend.ReadbackXyzAccum(xyz_out, sim_data.xyz_landed_weight_, &sim_data.transmission_);
  backend.ReadbackFarXyzAccum(sim_data.xyz_pixel_data_far_);
}

void Simulator::SimulateOneWavelengthWithBackend(TraceBackend& backend, const SceneConfig& scene,
                                                 const std::vector<RenderConfig>& renders,
                                                 std::shared_ptr<const RaypathColorConfig> raypath_color,
                                                 const WlParam& wl_param, float emitted_weight, size_t ray_num,
                                                 uint64_t generation, const RayAllocationSnapshot* ray_alloc,
                                                 RayAllocationTally* tally_out, const LayerRayDeal* lamp_deal) {
  ILOG_TRACE(logger_, "Run(backend): ray({}), wl({:.1f},{:.2f})", ray_num, wl_param.wl_, wl_param.weight_);

  if (ray_num == 0 || scene.ms_.empty()) {
    return;
  }

  // task-331.2: the component table is now built and consumed INSIDE the
  // backend that produces per-ray masks (CpuTraceBackend::BeginSession builds
  // it; its emit gate slices it per (layer, crystal)). Metal/CUDA leave
  // component_mask at 0 until T5/T6 wire device-side production, so this
  // host-side entry no longer builds a throwaway table.

  // Task 260.6: hand the backend a non-zero seed so device-gen activates even when the
  // user-facing `seed_` is 0 (default random mode). It is this Run()'s session seed:
  // `effective_seed_` for a plain Run() (== `seed_` when that is set, so the determinism
  // contract is unchanged), a derived one for a continued Run() (see Run()'s entry).
  SessionSpec spec{ &scene, {}, wl_param, session_seed_, std::move(raypath_color), ray_num, ray_alloc };
  if (scene.light_source_.lamp_) {
    spec.lamp_deal = lamp_deal;
  }
  spec.renders.reserve(renders.size());
  for (const auto& r : renders) {
    spec.renders.push_back(&r);
  }
  backend.BeginSession(spec);
  // RAII guard: EndSession() is called on all exit paths, including exceptions
  // thrown by TraceLayer/Recombine (which would otherwise skip EndSession).
  struct EndOnExit {
    TraceBackend& b;
    ~EndOnExit() noexcept { b.EndSession(); }
    EndOnExit(const EndOnExit&) = delete;
    EndOnExit& operator=(const EndOnExit&) = delete;
  } session_guard{ backend };

  // Drive (TraceLayer -> Recombine)* n -> TraceLayer (tail) -> ReadbackImage.
  // The first call must be a host RootRaySource; per the HostRayBatch contract
  // in core/backend/trace_backend.hpp, backends self-generate initial rays from
  // scene config, so the d/p/w/tf pointers stay null and only `count` is
  // consumed.
  HostRayBatch host{};
  host.count = ray_num;
  RootRaySource roots = RootRaySource::FromHost(host);

  // task-268.4 per-layer drain (produce -> drain -> recycle): DrainExits
  // after each TraceLayer copies that layer's exit records into a host-side
  // accumulator AND resets the device exit slot so the backend can recycle
  // a single-layer-sized exit buffer across all MS layers. Grow-on-overflow
  // inside the backend's TraceLayer covers extreme single-layer fan-out
  // (e.g. ms3_mixed_pyramid_heavy: ~169-211 exits/root vs. ComputeOutCap's
  // max_hits*2+4 estimate). Single-MS sessions still drain exactly once.
  std::vector<ExitRayRecord> exit_records;
  bool aborted = false;
  for (size_t mi = 0; mi < scene.ActiveLayerCount(); mi++) {
    if (stop_) {
      aborted = true;
      break;
    }
    LayerHandlePtr handle = backend.TraceLayer(roots);

    std::vector<ExitRayRecord> layer_exits;
    backend.DrainExits(layer_exits);
    if (!layer_exits.empty()) {
      if (exit_records.empty()) {
        exit_records = std::move(layer_exits);
      } else {
        exit_records.insert(exit_records.end(), std::make_move_iterator(layer_exits.begin()),
                            std::make_move_iterator(layer_exits.end()));
      }
    }

    bool last_layer = mi + 1 == scene.ActiveLayerCount();
    if (last_layer) {
      // No Recombine on the final layer — handle goes out of scope.
      break;
    }
    if (stop_) {
      aborted = true;
      break;
    }
    // Continuation-pool decorrelation shuffle (default shuffle = true). All
    // backends now honor it: CpuTraceBackend via host Fisher-Yates, Metal/CUDA
    // via a device-side Feistel gather (task-gpu-backend-recombine-shuffle).
    // It removes the per-parent-CI grouping that biased multi-CI continuation
    // layers' ray→crystal pairing (explore-300).
    RecombineSpec rspec{};
    roots = backend.Recombine(std::move(handle), rspec);
  }

  if (aborted) {
    return;
  }

  // The backend's per-(layer, entry) tally for this session, handed over before
  // any of the three publish paths below returns — the third-clock window
  // included, whose SimData is deferred but whose tally must not be: the next
  // batch's q is what it feeds, and that batch starts as soon as this returns.
  if (tally_out != nullptr) {
    *tally_out = backend.GetLastBatchRayAllocationTally();
  }

  // Every renderer's resolution, in SessionSpec::renders order — the drain sizes one plane
  // per entry. A degenerate renderer anywhere in the set discards the batch, as a single
  // degenerate one always did.
  std::vector<std::pair<int, int>> dims;
  dims.reserve(renders.size());
  for (const auto& r : renders) {
    if (r.resolution_[0] <= 0 || r.resolution_[1] <= 0) {
      return;
    }
    dims.emplace_back(r.resolution_[0], r.resolution_[1]);
  }

  // S1 device-fused path: backend accumulated XYZ on-device; read it back and
  // enqueue a SimData carrying xyz_pixel_data_ (W*H*3). DrainExits already
  // returned empty vectors so exit_records is empty. The consumer's Neumaier
  // path in RenderConsumer::Consume picks up xyz_pixel_data_ instead of the
  // ScatterOutgoingToXyz path.
  if (backend.SupportsDeviceXyzAccum()) {
    if (backend.SupportsThirdClockDrain()) {
      // scrum-312 third-clock: the device XYZ accumulator persists across
      // batches (BeginSession no longer zeroes it). Accumulate this batch's
      // normalization/stats into the drain window and return WITHOUT reading
      // back — the drain (readback+reset+enqueue) fires on display cadence in
      // Run() (producer-pause / generation-change / run-exit) or when the window
      // hits the batch cap here. This sheds the per-batch synchronous D2H tax.
      xyz_win_.pending = true;
      xyz_win_.root_rays += ray_num;
      // × what the backend's first layer emitted at the nominal weight, not
      // × ray_num: the two differ once a layer deals by q. See TraceBackend.
      xyz_win_.emitted_energy += emitted_weight * backend.GetLastBatchEmittedRayEquivalent(ray_num);
      xyz_win_.stochastic_crystal_samples += backend.GetLastBatchStochasticCrystalSampleCount();
      xyz_win_.stochastic_orientation_samples += backend.GetLastBatchStochasticOrientationSampleCount();
      // OVERWRITE (not +=) — config constant, identical on every batch.
      xyz_win_.deterministic_crystals = deterministic_crystal_count_;
      xyz_win_.deterministic_orientations = deterministic_orientation_count_;
      xyz_win_.generation = generation;
      xyz_win_.dims = dims;
      xyz_win_.wl = wl_param.wl_;
      xyz_win_.calls += 1;
      // task-color-degrade-gui-surfacing: OVERWRITE (not +=) — the tally is a
      // config constant, identical on every batch of this committed config.
      xyz_win_.color_degrade_counts_ = backend.GetLastColorDegradeCounts();
      // Precision fold on a fixed cadence, drain or not: every
      // kXyzFoldEveryBatches batches widen the fp32 plane into the backend's
      // device double plane and restart the fp32 chain, so the chain length any
      // one fold has to correct for is capped at kXyzFoldEveryBatches batches
      // whatever xyz_drain_batches_ is (see TraceBackend::FoldDeviceXyzBatch).
      // Enqueued on the emit stream after this batch's layers, still inside the
      // session; no host wait. A batch that ends the window skips the fold: the
      // drain's readback runs the same kernel in finalize mode over whatever
      // residue (at most kXyzFoldEveryBatches batches) the fp32 plane holds, on
      // every drain site (this cap, and the display-cadence drains in Run()),
      // so the tail is never dropped and never folded twice.
      if (xyz_win_.calls >= xyz_drain_batches_) {
        DrainDeviceXyz(&backend);
      } else if (xyz_win_.calls % kXyzFoldEveryBatches == 0) {
        backend.FoldDeviceXyzBatch();
      }
      return;
    }
    // Legacy per-batch drain (unified-memory backends, e.g. Metal): readback +
    // enqueue every batch. Cheap here because the readback is a shared-memory
    // memcpy, not a synchronous PCIe D2H. Metal moves to the third clock in 312.4.
    SimData sim_data;
    sim_data.curr_wl_ = wl_param.wl_;
    sim_data.generation_ = generation;
    sim_data.root_ray_count_ = ray_num;
    sim_data.emitted_energy_ = emitted_weight * backend.GetLastBatchEmittedRayEquivalent(ray_num);
    sim_data.stochastic_crystal_sample_count_ = backend.GetLastBatchStochasticCrystalSampleCount();
    sim_data.deterministic_crystal_count_ = deterministic_crystal_count_;
    sim_data.stochastic_orientation_sample_count_ = backend.GetLastBatchStochasticOrientationSampleCount();
    sim_data.deterministic_orientation_count_ = deterministic_orientation_count_;
    // task-color-degrade-gui-surfacing: carry the GPU color-degrade tally on the
    // legacy per-batch drain too. Dead for today's backends (Metal + CUDA both take
    // the third-clock window branch above), but keeps this path from silently
    // dropping the warning if a device-XYZ / non-third-clock backend is ever added.
    sim_data.color_degrade_counts_ = backend.GetLastColorDegradeCounts();
    ReadbackDevicePlanes(backend, dims, sim_data);
    // task-358.1 Step 4: drain the device per-color-class Y-lane accumulator.
    // No-op when the backend / session has no raypath_color config (AC4).
    backend.ReadbackClassLanes(sim_data.lane_pixel_data_, sim_data.lane_class_count_);
    // Exposure anchor plane — see the third-clock drain above for the contract.
    backend.ReadbackAnchorBuffer(sim_data.anchor_y_pixel_data_);
    data_queue_->Emplace(std::move(sim_data));
    return;
  }

  // Exit seam (scrum-258.1/258.2): hand the dir/weight projection inputs to
  // the legacy consumer via outgoing_d_/w_. The rich metadata
  // (path / crystal_id / ms_layer_idx) is forwarded into
  // sim_data.exit_records_ for 258.3 filter + symmetry fold to consume —
  // 258.2 only produces it. The consumer derives the outgoing-ray count from
  // outgoing_w_.size() (and a non-empty assertion in render.cpp).
  size_t exit_count = exit_records.size();
  // 0-exit batch: still Emplace a SimData so server.cpp::ConsumeData decrements
  // sim_scene_cnt_. root_ray_count_=ray_num>0 distinguishes from the shutdown
  // sentinel (rays_ empty && root_ray_count_==0). Consumer-side guard skips the
  // projection call when outgoing_d_ is empty — do not collapse these two paths.
  std::vector<float> exit_d(exit_count * 3);
  std::vector<float> exit_w(exit_count);
  // scrum-268.8 (DR-3): per-outgoing-ray wavelength is the Metal + illuminant
  // seam. For other backends or the discrete-wl path, leave outgoing_wl_ empty
  // and let the consumer's per-batch curr_wl_ branch take over — that path is
  // bit-identical to the pre-DR-3 behaviour.
  uint32_t pool_size = backend.WlPoolSize();
  bool illuminant_mode = std::holds_alternative<IlluminantType>(scene.light_source_.spectrum_);
  bool fill_per_ray_wl = (pool_size > 0u) && illuminant_mode;
  std::vector<float> exit_wl;
  if (fill_per_ray_wl) {
    exit_wl.resize(exit_count);
  }
  // task-331.1: per-outgoing-ray component mask parallel to exit_d_/exit_w_.
  // Filled unconditionally (the field on ExitRayRecord always exists, unlike
  // the pool-gated wl seam above). Metal/CUDA leave the field at 0 today
  // because their kernels don't produce per-ray masks yet (see plan §0.2 —
  // T5/T6 deliver via device-side per-component atomicAdd rather than mirroring
  // the ExitRayRecord carrier). CpuTraceBackend populates the field for real.
  std::vector<uint64_t> exit_component(exit_count);
  for (size_t i = 0; i < exit_count; i++) {
    exit_d[i * 3 + 0] = exit_records[i].dir[0];
    exit_d[i * 3 + 1] = exit_records[i].dir[1];
    exit_d[i * 3 + 2] = exit_records[i].dir[2];
    exit_w[i] = exit_records[i].weight;
    if (fill_per_ray_wl) {
      float idx = static_cast<float>(exit_records[i].wl_idx) + 0.5f;
      exit_wl[i] = 380.0f + idx * 400.0f / static_cast<float>(pool_size);
    }
    exit_component[i] = exit_records[i].component_mask;
  }

  SimData sim_data;
  sim_data.curr_wl_ = wl_param.wl_;
  sim_data.generation_ = generation;
  sim_data.root_ray_count_ = ray_num;  // distinguishes a valid backend batch
                                       // from the shutdown sentinel (see
                                       // server.cpp::ConsumeData).
  sim_data.emitted_energy_ = emitted_weight * backend.GetLastBatchEmittedRayEquivalent(ray_num);
  sim_data.stochastic_crystal_sample_count_ = backend.GetLastBatchStochasticCrystalSampleCount();
  sim_data.deterministic_crystal_count_ = deterministic_crystal_count_;
  sim_data.stochastic_orientation_sample_count_ = backend.GetLastBatchStochasticOrientationSampleCount();
  sim_data.deterministic_orientation_count_ = deterministic_orientation_count_;
  sim_data.outgoing_d_ = std::move(exit_d);
  sim_data.outgoing_w_ = std::move(exit_w);
  sim_data.outgoing_wl_ = std::move(exit_wl);
  sim_data.outgoing_component_ = std::move(exit_component);  // task-331.1
  sim_data.exit_records_ = std::move(exit_records);
  data_queue_->Emplace(std::move(sim_data));
}


void Simulator::FlushPendingSimData() {
  data_queue_->EmplaceMany(pending_sim_data_);
}


void Simulator::Stop() {
  stop_ = true;
  config_queue_->Shutdown();
  data_queue_->Shutdown();
}

bool Simulator::IsIdle() const {
  return !stop_ && idle_;
}

void Simulator::SetLogLevel(LogLevel level) {
  logger_.SetLevel(level);
}

}  // namespace lumice
