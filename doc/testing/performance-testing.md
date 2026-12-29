# Performance Testing Guide

This guide covers three levels of performance testing for Lumice, from pure pipeline
benchmarking to real-world GUI interaction testing.

All commands assume the working directory is the project root.

> **Scope**: this guide holds the stable how-to + the **current canonical** throughput
> reference. Historical per-run measurement dumps (dated tables, raw reps, per-effort
> methodology notes) live in the git-ignored `scratchpad/perf-results-log.md` — append new
> per-run numbers there, and promote a number here only when it becomes the new canonical
> anchor. CUDA build + parity/correctness on the reference machines is a separate concern — see
> [`gpu-remote-cuda-build-testing.md`](gpu-remote-cuda-build-testing.md); the current role-to-host
> bindings and toolchain paths live only in [`machines.md`](machines.md).
> Which throughput numbers below are still reproducible is stated per host block under
> "Canonical throughput results"; **read that status before using any number as a criterion.**

## ⚠️ Synthetic CPU-load generators: cleanup needs more than a `trap ... EXIT`

Robustness/perf runs sometimes spawn a background busy-loop process (e.g. `yes > /dev/null &`)
to synthesize CPU contention. A plain `trap cleanup EXIT` that kills the spawned PID is not
reliable on its own — confirmed twice in one investigation, after a leaked instance of exactly
this pattern ran unnoticed for over 20 hours and consumed most of a 12-core machine:

- The `EXIT` trap does not run when the shell is torn down by `SIGKILL` (or any signal it
  cannot catch) rather than exiting normally — e.g. when the driving process/session itself is
  killed forcefully. The busy-loop child is then reparented to init and keeps running
  indefinitely.
- Once a load-generator process has leaked this way, issuing `kill` from a background job or a
  nested subshell is not reliable — it does not always take effect. Only a **foreground** `kill`
  on the exact PID reliably terminates it.

**Correct form (all three required):**
1. **Write spawned PIDs to a file**, not just a shell array — a file survives the shell that
   spawned it and lets another shell find and clean up after an unclean exit.
2. **Kill in the foreground**, never from a backgrounded or nested-shell loop.
3. **Verify with `pgrep`** after cleanup (e.g. `pgrep -x yes`) — a cleanup step that doesn't
   verify its own result is not a cleanup step.

On a shared machine, only clean up processes your own PID file lists — never broad-kill by
process name.

## Log Level

Both CLI benchmark and GUI perf test support log level options.
**Run at both levels** for complete data:

| Level | Purpose | Overhead | Extra output |
|-------|---------|----------|-------------|
| **info** (default) | Accurate throughput numbers | Negligible | PERF summary + Consume profile |
| **verbose** | GUI/Poller cycle details | Low (~2-5%) | Per-cycle staging, upload, quality gate decisions |
| **debug** | Consume per-batch breakdown | macOS ~8%, **Windows ~54-62%** | ConsumeData per-batch lock/consume timing |

**Important**: Windows debug logging overhead is significant (2-3x throughput drop).
- Use **info** level data for throughput comparisons
- Use **debug** level data for Consume internal breakdown (ratios are reliable, absolute values are inflated)

## Key Metrics

Two goals are in tension — quantified by these metrics:

| Goal | Metric | Source | Description |
|------|--------|--------|-------------|
| **Responsiveness** | `first_upload` (ms) | Log analysis (`analyze_perf_log.py`) | Commit → first successful texture upload; lower is better |
| **Render quality** | `upload_rays` value + CV | Log analysis (`analyze_perf_log.py`) | Rays per upload; higher absolute value and lower CV is better |

**Note**: Low CV alone doesn't mean good quality — 1K rays with low CV is still poor.
Both absolute value and stability matter.

Supporting metrics:

| Metric | Source | Description |
|--------|--------|-------------|
| `rays/sec` | CLI benchmark / GUI perf test | Pipeline throughput |
| `upload_ratio` | GUI perf test | uploads/restarts, texture delivery rate |
| `texture FPS` | GUI perf test steady_state | Steady-state texture refresh rate |
| `Consume profile` | CLI -v / GUI --log-level debug | Per-batch filter/proj/accum breakdown |

## ⚠️ Two ways `Lumice benchmark` silently reports a number that answers a different question

Both were hit in one session while calibrating the geometry clock; each produced a confident,
self-consistent, wrong conclusion that survived until something else contradicted it.

### A. `Lumice benchmark` emits TWO `[BENCHMARK]` lines on the legacy CPU route — pick the right one

The legacy CPU route runs a dual pass and prints one JSON per pass:
`"mode":"single","workers":1` and `"mode":"multi","workers":N`. A GPU route is a single engine and
prints one line only (`workers:1`).

**The legacy CPU product path is a per-platform pair** (`ServerImpl::ServerImpl`,
`src/server/server.cpp`), both halves returned together by `ServerImpl::AutomaticWorkerBaseAndCap()`:
`worker_count = min(PhysicalCoreCount(), 10)` on macOS, `worker_count = PhysicalCoreCount()` —
no narrower cap — on Linux, and `worker_count = LogicalCoreCount()` — the full SMT thread count,
no narrower cap — on Windows.
Only a fixed seed or a GPU route forces 1, and an explicit
`--workers N` / GUI worker preference overrides the whole expression, cap included. The split is
keyed on which engine each platform's production default actually loads, and was measured, not
derived: on the Windows reference box (16C/32T Zen 5, clang-cl x86-64-v3 engine DLL, i.e. what the
release shell loads there) the automatic count at 10 left 1.07×–1.58× on the table against the
32-worker count now shipped (three worker-side-projection scenes, `render` with explicit
`--workers`, 3 interleaved reps each, CoV ≤2.3%, 2026-09-19; the 5-rep sweep that set the shape
read 1.11×–1.56× the day before). The same box under WSL2 on the glibc-hwcaps-selected
x86-64-v4 engine used to have its optimum at exactly 10 (12 workers cost 5–23%, 16 halved the
throughput, `sys%` rising 4–6× at the knee); that was a queue-handoff wall, not a property of the
worker count, and once it was removed ("CPU worker handoff grain" under Runtime Tuning Knobs) 16
workers beat 10 on every measured scene, so Linux now ships the physical core count. The "Linux"
cell there is WSL2, not native Linux — see "Measurement discipline" below. So `mode:single` is a
per-core/parallel-efficiency diagnostic — **it is not the shipping configuration**, and a
`grep '"single"'` that looks right will quietly measure a config nobody runs.

**Neither is `mode:multi`, on any machine where `PhysicalCoreCount()` differs from that default.**
The `multi` pass asks for `PhysicalCoreCount()` workers explicitly, which is exactly why it escapes
the automatic rule: it is the denominator parallel efficiency is defined against. Read it as "how
well does this box scale to all its physical cores", not as "what a user gets" — the two coincided
before the default was capped, and now differ in a platform-dependent direction (on a
many-core macOS box `multi` runs more workers than the default; on an SMT Windows box it
runs fewer, 16 against the default's 32 on the reference box; on Linux the two rules currently
give the same number — the physical core count — which makes `multi` the shipping figure there
by coincidence of two rules, not by one rule, so re-check it whenever either changes). When you want the shipping number, run a normal `render`
(the default subcommand), or pass `--workers` the capped value and read that. When you want to know
whether the cap is costing this particular machine throughput, `mode:multi` is precisely the
measurement that tells you.

This is not a small correction — **effects can invert between the two passes**. Measured, tracing
identical work (`face_distance` fixed, so zero construction), 20M rays:

| geometry clock | `mode:single` | `mode:multi` (12 workers, = product) |
|---|---|---|
| 1 | 691 395 rays/s | 3 225 102 rays/s |
| 16 | 493 789 rays/s | 4 545 052 rays/s |
| | small clock **40% faster** | small clock **29% slower** |

Parallel efficiency is itself clock-dependent (4.7x vs 9.2x speedup on 12 cores), so the two passes
do not differ by a constant factor and **neither one can be rescaled into the other**. Cache effects
in particular are invisible in `mode:single` — one thread owns the whole shared L2/L3, so a
working-set effect that costs 11% in production measures as zero alone.

Rule: **quote `mode:multi` for legacy CPU throughput.** Use `mode:single` only when per-core cost
or parallel efficiency IS the question, and say so.

### B. A GPU throughput run shorter than ~7s measures the clock-boost transient, not steady state

`rays_per_sec` on the `steady` basis is `(rays_end - rays_at_active_start) / active_sec`, and the
window OPENS at the first poll that observes `rays > 0`. If throughput is not constant across that
window, the reported rate depends on how much of the startup transient the window happened to
swallow.

Measured on Metal, same binary, same config, interleaved runs:

| ray_num | wall | spread over 10 runs |
|---|---|---|
| 20M | ~0.6s | **2.4x** (24.97M – 51.59M rays/s) |
| 200M | ~7s | **1.22x** (26.05M – 31.88M rays/s), CV ~7% |

The fast outliers (42M, 51M) vanish entirely at 200M: the 2.4x is **a short-run artifact, not GPU
noise**. A 20M run only occupies ~0.6s, so the GPU clock-boost ramp dominates the window.

Rule: **GPU throughput needs >= 200M rays (~7s)**; at that length CV ~7%, which repeats can average
down. Below it the number is not a throughput measurement. Corollary: **"that backend is just noisy"
is not a property of a backend** — an unexplained variance with no mechanism is an unpaid debt, and
it silently downgrades every later measurement into "it can't be measured anyway".

### C. GPU cold-context init is folded into `rays_per_sec` when `active_sec` rounds to 0

The first GPU call in a process triggers backend-specific one-time lazy init: on CUDA it is the
context creation (~1.3s cold, ~62–67ms warm); on Metal it is PSO compile. That cost is paid
exactly once per process. When the timed pass is short enough (small finite `ray_num`, or a
too-few-drains exit on the infinite path) for `active_sec` to round to zero, the `rate_basis`
ladder falls through to `wall_fallback` and `rays_per_sec = rays / wall_sec` — silently
including that one-time init in the denominator. So a "cold" run (paying init) compared against
a "warm" run (init already paid by an earlier process) can measure a many-x cold/warm gap that
is a **process-order artifact, not a property of the trace**. This mechanism was the source of
the "stoch vs det 15.7×" cold/warm measurement artifact.

Five defensive rules — the first is now enforced by the tool, the rest remain usage
discipline:

1. **`Lumice benchmark` runs one silent warm-up pass on the GPU route before the timed steady pass**
   (`src/main.cpp` `RunBenchmark`, `gpu_route == true`; the warm-up uses
   `kBenchmarkGpuWarmupRays` = 100k rays and the same config as the steady pass, only with
   `scene.ray_num` overridden). It absorbs the one-time init so the reported `[BENCHMARK]` line
   measures steady trace only. The legacy CPU route is unchanged (no lazy GPU init to strip).
2. **When comparing two arms (e.g. stoch vs det, K=1 vs K=64), interleave A/B/A/B independent
   process invocations** — do not run all-A back-to-back then all-B. Even with the warm-up
   pass in (1), OS-level, driver-level, or thermal state can drift across a long same-arm
   burst; interleaving averages that drift equally across both arms.
3. **`ray_num` must be large enough that trace itself dominates any residual fixed overhead.**
   The GPU throughput cross-check in §B already puts this at ≥ 200M rays / ~7s for a stable
   number; legacy CPU numbers on short configs likewise inherit this lower bound.
4. **Only trust `rate_basis` in `{steady, drain_aligned}`.** `wall_fallback`, `too_few_drains`,
   and `active_short` are all, by definition, not a steady trace rate — discard any of them,
   do not use them for perf comparison. `Lumice benchmark` emits an explicit stderr warning when
   the reported pass falls through to `wall_fallback` or `active_short` (`src/main.cpp`
   `RunBenchmarkPass`, next to the `[BENCHMARK]` JSON emit) so neither can be missed silently.
   `active_short` fires when the whole run's rays land inside the single poll that first
   observes `sim_ray_num > 0`, so `active_sec` is measuring IDLE-detection latency after
   that poll, not real trace duration. Its `rays_per_sec` therefore falls back to the
   wall-clock denominator, the same one `wall_fallback` uses: setup-polluted and hence a
   conservative **lower** bound, but bounded. It did not always: the branch used to divide
   by `active_sec` itself, which made the published rate `ray_num / (k · poll_interval)` —
   unbounded above as k → 1, and *only* ever biased upward, the direction a floor-style
   gate cannot catch. Two measured instances: CUDA/RTX4060Ti reported 1.97 billion rays/s
   on a 10M-ray config (~30× the same hardware's real `steady` rate), and mac/Metal
   reported 266–390 M rays/s against a true 13.9 M rays/s on 4% of runs of the same
   config (below). Rule 3's `ray_num` floor is still the remedy that gets you a *usable*
   number; the change only stops the estimator from inventing one.
   The ladder itself — every basis above and the choice between them — is one pure function,
   `EstimateBenchmarkRate` in `src/util/benchmark_rate.hpp`; `RunBenchmarkPass` only collects
   the observations it takes. That is what makes `active_short` testable at all: a real run
   reaches it only on the race described in rule 5, so
   `test/unit-correctness/util/test_benchmark_rate.cpp` states the degenerate input as a
   literal instead of repeating whole benchmark runs until the race comes up, and
   `test/regression-sentinel/test_benchmark_rate_not_impossible.py` keeps only a few real runs
   to check the wiring.

5. **On a GPU backend, `ray_num` must exceed one drain quantum or the window has zero
   interior samples.** `sim_ray_num` is published in whole drains of
   `kDefaultXyzDrainBatches * dispatch_size` rays — **2,097,152** with the Metal default
   dispatch of 32768 (`simulator.hpp` `kDefaultXyzDrainBatches` = 64). A config whose entire
   `ray_num` is below that reads 0 at every poll and then publishes once, at the end: there
   is no window to measure, and which basis you get is decided by a race between that publish
   and the IDLE transition — same poll → `wall_fallback`, one poll apart → `active_short`.
   Measured on mac/Metal with `ms_multi_crystal_complex_filter` at `ray_num=2,000,000`
   (below the quantum): 240 black-box runs produced `steady` **zero** times. Raising
   `ray_num` past the quantum restores interior samples and `steady` becomes reachable, but
   is not yet trustworthy — at 2.5M/3M/4.5M rays (2–3 samples in the window) the same scene
   measured up to +40%/+33%/+18% above its own median, decaying to the flat 13.9–14.0 M
   rays/s that 20M and 200M report. This is rule 3's floor seen from the sampling side.
   ⚠️ Measured on mac + Metal only; CUDA's default dispatch differs, so the quantum there is
   a different number, not this one.

## ⚠️ A local build is not the shipped binary: `-march=native` is on by default here and off everywhere else

This one is not about *which* number `Lumice benchmark` reports; it is about *which binary* produced
it. It has already cost one cross-platform conclusion, which was written down and acted on
before the cause was found.

**Mechanism.** `LUMICE_ISA_LEVEL` (`CMakeLists.txt:50`) is the one variable that says which ISA
tier a Release build is compiled for, and it has four values:

| `LUMICE_ISA_LEVEL` | flag on GCC/Clang/clang-cl Release | who builds it |
|---|---|---|
| `native` | `-march=native` | **local default** — `scripts/build.sh` passes nothing, so every local build takes it; a developer machine should build for itself |
| `baseline` | none (x86-64-v1, the floor every x86_64 CPU runs) | every configure step in `.github/workflows/ci.yml`, and every release package except the two second variants below |
| `x86-64-v3` | `-march=x86-64-v3` (AVX2+FMA) | the Windows x64 release's second **engine** build, compiled by **clang-cl**: `release.yml` builds the engine library twice (baseline on MSVC cl.exe, v3 on clang-cl) as two internal DLLs; the shell executables are a separate, single, always-baseline build |
| `x86-64-v4` | `-march=x86-64-v4` (AVX-512) | the Linux x64 release's second **engine** build: `release.yml` builds the engine library twice and packages both as internal `.so` files; the shell executables are a separate, single, always-baseline build |

The flag is applied on `lumice_obj` through one shared CMake function, `lumice_apply_isa_march()`,
so the CLI and the GUI **link the same engine build and therefore run at the same tier** — this
governs the engine library only; on both release platforms the shell executable itself is compiled
once, always at baseline (structurally so on Windows, since real MSVC cl.exe reads none of this
flag; see below for what picks the engine tier at runtime). Real MSVC cl.exe reads none of this — the function is
called only from the GCC/Clang branch and from the clang-cl branch — so a Windows build made with
cl.exe (the local `win_build.cmd` default, and CI's every Windows job) has no equivalent to turn on
and is *structurally* always the baseline. **clang-cl is the exception**, and the reason the
Windows release has a second variant at all: CMake reports `MSVC=TRUE` for it (it drives the MSVC
ABI and `/`-style flags), but it is a Clang frontend that honors `-march`, which `CMakeLists.txt`
detects once as `LUMICE_CLANG_CL` and routes into the same function. Measured on the Windows
reference box (Zen 5, clang-cl 20.1.0, CUDA-off arm), clang-cl at `x86-64-v3` is **2.26× (W=1) /
2.28× (W=4)** real MSVC's release build, `x86-64-v4` and `-mprefer-vector-width=512` add nothing on
top (2.25×/2.29×), and clang-cl with no `-march` is 1.01× — the gain is the flag, not the compiler,
and LLVM takes all of it at AVX2 where GCC (below) takes none of it before AVX-512. That is why the
two platforms' second variants are different tiers.

**What the Windows release does with it.** The `windows-x64` zip ships one shell executable per
entry point (`Lumice.exe`, `LumiceGUI.exe`; compiled once, by MSVC cl.exe, structurally baseline)
plus two internal engine DLLs, `lumice-engine.baseline.dll` (cl.exe) and
`lumice-engine.x86-64-v3.dll` (clang-cl). At startup the shell reads CPUID for the whole x86-64-v3
feature level plus XGETBV (the OS must save YMM state — OSXSAVE is checked before XGETBV executes,
which is `#UD` otherwise; this detection logic is carried over verbatim from the retired
process-launcher form below) and delay-loads the matching DLL from its own executable directory by
absolute path, never PATH or cwd, so a same-named DLL planted in either location is ignored.
`--isa=baseline` / `--isa=x86-64-v3` on the command line forces one before any engine call runs.
This is a single-process model: there is no separate launcher process re-`CreateProcess`-ing a
sidecar and relaying its exit code, unlike the retired form described in the previous paragraph.
The engine DLL is an internal implementation detail — its ABI is not a stable, versioned contract,
it is not a supported interface on its own, and the engine's `lumice_*.h` headers do not ship with it. Because the
shell's own compile-time tier is always baseline and says nothing about which engine DLL actually
loaded, the `"isa"` field this benchmark reports (rule 3 below) is answered by the *loaded engine*
at runtime through the `LUMICE_GetEngineIsaLevel()` C API, not read off a compile-time macro in the
shell.
On the release-equivalent CUDA-on build the v3 variant measures **2.23×** the baseline at ms1 W=1
(1.701 vs 0.761 M rays/s, CoV 0.72% / 0.33%, five interleaved repetitions through the
process-launcher form's `--isa=` override; Windows reference box, Zen 5, 2026-09-11) — within 1.3%
of the CUDA-off probe figure above, which is a different arm and must not be quoted for it.
**Remeasured on the shell-plus-engine-DLL shape** (net-machine window, Windows reference box,
2026-09-17): the DLL boundary itself costs nothing (the v3 engine as a DLL vs the same code
statically linked into one exe: single 100.4%, multi 97.6%, i.e. noise); relative to a fully
static baseline build, the shipped shell + v3 DLL is **single 2.311×** (matches the pre-split
anchor) **/ multi 1.562×** (does not — the pre-split anchor above was only ever measured at 1–4
workers, never at this machine's full 16-core `benchmark` auto-selected worker count, so this gap
is newly measured, not a regression introduced by the DLL split). **That multi figure has since
been superseded, and it is worker-count-dependent** (Windows reference box, 2026-09-18, `render`
with explicit `--workers` on the three worker-side-projection scenes — 2048×1024 single-scatter /
512×256 / colour fisheye multi-crystal — 5 interleaved reps, CoV ≤2.35%; a different scene set and
method from the single canonical-scene `benchmark` pass above, so a shift in scope, not a
re-run): at 16 workers, the `benchmark` `multi` pass's count, the v3 engine is **1.774× / 1.780× /
1.908×** the baseline engine; at 32 workers — the automatic count Windows now ships — it is
**1.141× / 1.296× / 1.510×**. The ratio shrinks with W because the fast engine tops out first: the
baseline engine keeps gaining from SMT up to 32 threads (1.75×–2.12× over its own 10-worker
figure), the v3 engine only 1.11×–1.56×. Quote the pair with its W; a bare "multi" ratio for this
box is underspecified. A second, DLL-specific cost
showed up alongside it: the baseline engine DLL was **10–14% slower** than the old fully-static
baseline exe (single 86.1%, multi 93.4%) — `WINDOWS_EXPORT_ALL_SYMBOLS`'s generated `.def` export
table was incompatible with cl.exe's `/GL` whole-program optimization, so the cl.exe-built baseline
DLL lost the link-time optimization the old fully-static baseline exe had, while the clang-cl-built
v3 DLL kept its thin-LTO. **That cost is gone**: exports are explicit now (a `.def` generated from
the surface headers, no symbol harvesting), which lifted the reason the cl.exe shared tree was
excluded from IPO, and with `/GL` + `/LTCG` restored, the same three-arm measurement on current
code (static exe vs no-IPO DLL vs IPO DLL, same session, Windows reference box, 2026-10-20) reads
the no-IPO gap at single 87.7% / multi 88.0% (the automatic 16-worker count) — independently
reproducing it — and the IPO DLL at **single 99.2% / multi 98.8%** of the static exe, noise-level;
the DLL-only LTO effect is single 1.131x / multi 1.122x, matching the clang-cl and GCC precedents
above.

**What the Linux release does with it.** The `linux-x64` tarball ships one shell per entry point
(`Lumice`, `LumiceGUI`; compiled once, baseline) plus two internal engine shared libraries under
`lib/`: `lib/liblumice.so` (baseline) and `lib/glibc-hwcaps/x86-64-v4/liblumice.so` (v4) — same
SONAME, same filename, different directory. **No application code chooses between them**: this is
glibc's own dynamic-linker hwcaps mechanism (glibc ≥ 2.33), which picks the `glibc-hwcaps/x86-64-v4/`
copy when the running CPU and glibc both qualify and silently falls back to `lib/liblumice.so`
otherwise. This replaces the retired per-entry-point process launcher and its `execv`-to-a-sidecar
model, along with the `--isa=` override — **there is no Linux equivalent of `--isa=`**; the
CPU-facing override for testing is glibc's own `GLIBC_TUNABLES=glibc.cpu.hwcaps=-<feature>` (a CPU
*feature* name, e.g. `-AVX512F` — the tunable does not parse tier strings like `-x86-64-v4`). One
caveat on the "older distro falls back to baseline" framing: that fallback requires the binary to
*load* at all, and this repo's own build floor (`ubuntu-24.04`, symbol version `GLIBC_2.38`) already
exceeds the glibc 2.33 the hwcaps mechanism itself needs, so on this codebase's own release binaries
the "old-glibc" branch of the fallback is currently unreachable in practice — an old-enough distro's
symbol-version check rejects loading the binary before hwcaps probing ever runs (confirmed against
`debian:buster` and `bookworm` container images). The fallback that is actually reachable today is
CPU-driven (a modern glibc on an older CPU), not glibc-driven.
Measured on this codebase (Zen 5 / GCC 13.3, process-launcher form with a full duplicate exe per
tier), the v4 variant is 1.9–2.3× the baseline at 1–4 workers and the whole gain is AVX-512 —
`x86-64-v2` and `-v3` measure 1.00× — which is why there are exactly two variants and not a ladder.
**Remeasured on the shell-plus-shared-library shape** (net-machine window, Linux reference box —
WSL2, glibc 2.39, 2026-09-17): single-worker static baseline 0.685 M rays/s vs shell + v4 shared
library 1.393 M rays/s ⇒ **2.032×** (three-arm interleaved ×5, CoV ≤ 0.4%); the shared-library
boundary itself costs nothing (shell + v4 vs the same engine statically linked: 0.996×, i.e. noise).
Multi-worker for this scene measures only ≈1.13× and is excluded from this comparison — full-core
runs on this hardware are throughput-capped well short of the single-worker ISA gain regardless of
tier, which is a hardware ceiling, not a library-boundary cost.

**Consequence.** A throughput number taken from a local non-MSVC build is systematically
optimistic relative to the baseline binary that ships (the same 1.9–2.3×). Worse, a
Windows-vs-anything A/B run on two default local builds compares a native-ISA binary against a
baseline-ISA one, and nothing anywhere warns you: both builds succeed, both print plausible
numbers, and the ratio between them is partly an artifact of a compiler flag rather than of
whatever you were trying to measure.

**Rules.**

1. **Any number that leaves your machine — a cross-platform comparison, a figure quoted in an
   issue, a doc, or a review — must be taken with `-DLUMICE_ISA_LEVEL=baseline`.** That is the
   configuration CI uses, and the only one comparable across platforms. A number taken at
   `x86-64-v4` is a legitimate number about the Linux v4 variant, and must say so; the same for
   `x86-64-v3` and the Windows clang-cl variant, which additionally must say it was clang-cl (a
   cl.exe build cannot produce that tier, so the key alone already implies the compiler).
2. **Day-to-day local iteration can keep the `native` default.** This is not a rule against
   `-march=native`; it is a rule about where the resulting number is allowed to travel. A
   before/after A/B of your own change, taken on the same machine with the same setting on both
   arms, is unaffected.
3. **Read the `isa` key rather than trying to remember.** Every `[BENCHMARK]` line carries
   `"isa": "native"`, `"isa": "baseline"`, `"isa": "x86-64-v3"` or `"isa": "x86-64-v4"`
   (`src/main.cpp`, `RunBenchmarkPass`, from the `LUMICE_GetEngineIsaLevel()` C API, which the
   *engine* library answers at runtime from its own `LUMICE_ISA_LEVEL_STR` — the macro
   `lumice_apply_isa_march()` resolves with the same condition that gates the `-march` flag
   itself, so the key reads `baseline` whenever no flag was actually applied to the engine build
   that answered — a Debug build included, and every cl.exe-built engine). This is deliberately an
   engine-side answer rather than something the shell reads off its own compile-time macro: on the
   Windows and Linux release shapes above, the shell executable is always compiled at baseline, so
   a macro read in the shell would report `baseline` even when a higher-tier engine library is the
   one actually loaded and doing the work; asking the loaded engine directly is what makes the key
   correct across that split. An old
   log therefore answers "which build was this?" on its own, with no configure log needed.
   `baseline` is the comparable tier; two rows may only be compared with each other when their
   `isa` values match.
4. **Watch the configure line.** Every `cmake` configure prints one `-- LUMICE_ISA_LEVEL=...`
   status line saying which tier this build tree is on.


## Measurement discipline: which machines a performance claim needs

**CPU route: a conclusion needs both OSes, not one.** Any CPU-route throughput claim, optimal
worker-count figure, or A/B result must carry **one-hand data from both the Windows and the WSL2
reference roles** (role names, not host names — see `machines.md`), and must either quote a Mac
number alongside them or say why there is none. This is not caution for its own sake: the same
binary has already produced opposite conclusions on the two OSes twice. The mechanism is not a
one-off fluke — moving the legacy-CPU route's per-ray projection off the single consumer thread
and onto the simulator workers (`accumulator-consumer-architecture.md` §1.1) changes where that
route's parallelism bottleneck sits, and the two OSes do not react to that shift the same way: this
file's own ISA section above measures the Windows reference box's multi-worker gain at
**1.77×–1.91×** (scene-dependent, 16 workers; 1.14×–1.51× at its 32-worker automatic default)
against a Linux/WSL2 gain of only **~1.13×** on the same class of comparison, with the Linux side
explicitly called out as throughput-capped well short of the single-worker gain — the same shape of
divergence, not a coincidence limited to one measurement. A number taken on one OS and generalized
is a guess dressed as a result.

**Native Linux has zero first-hand data — say so, don't paper over it.** Every "Linux" number in
this tree comes from WSL2, and WSL2 has its own measured behavior that is not native Linux
behavior: `futex`/`sys` time rising with worker count, and `dxgkrnl` half-virtualization inflating
CUDA context establishment by ~2.5×. Any OS-keyed constant whose "Linux" cell was actually measured
under WSL2 must say so in the cell or its caption, not just in prose elsewhere.

**GPU route: `nvidia-smi` utilization is an observation, never a throughput criterion.** It
measures the fraction of wall time some kernel is running on the device — not SM occupancy, and not
distance from the kernel-bound ceiling. This tree has already built two scrums on treating it as a
judge and been wrong both times: eliminating the host-side churn that was consuming 96% of host API
time left the reported utilization number unchanged, because utilization cannot see occupancy or
host-bound stalls, only whether *something* is scheduled. The only judges for GPU throughput are
the `[BENCHMARK]` line's `rays_per_sec`, and — once a kernel-bound ceiling ruler exists — the ratio
of production throughput to that ceiling.

**Reference-machine mutual exclusion.** The Windows and WSL2 reference roles are one physical
machine; running a bench on one side while the other is active corrupts both. Already stated in
`machines.md` — this paragraph only points there, it does not restate the mechanism.

**The observation channel must not sit on the measured thread's critical path.** A debug log line
or a Python log callback wired into a hot path has previously doubled `DoSnapshot`'s wall time by
itself — the act of observing changed the number being observed. Route any new instrumentation
around the critical path (sampling, a separate thread, a post-hoc counter), not through it.


## Hosted Metal trend tracking

On main pushes only, the macOS ARM64 `bench-ipo` IPO CLI runs
`scripts/ci_metal_benchmark.py collect` using `examples/bench_config.json` with
only `scene.ray_num` changed to `"infinite"`. The CLI performs its GPU warm-up,
measures ten complete drain windows (about 21M rays), then stops. The subprocess
has a 55 s timeout and its CI step a one-minute limit; the intended hosted cost
is roughly 15–30 s including cold setup. This short, shared-runner sample is
trend telemetry, subject to boost/thermal and runner noise, not sustained D1
or a substitute for the reference machines' binding precise gate.

The collector uploads `metal-result.json`, the generated config and raw stdout
as `benchmark-metal-macos-arm64`. It requires exactly one `[BENCHMARK]` line,
`mode=multi`, `backend=metal`, `fell_back=false`, `rate_basis=drain_aligned`, at
least ten drain windows and finite positive rate/window evidence. Invalid or
missing evidence fails visibly and is never published as Metal throughput.
`benchmark-summary` validates again, adds a Metal row to the step summary and
stores a separate **Metal GPU Throughput** chart in `bench/data.js` under
**macOS ARM64**, with the same 200% bigger-is-better regression alert convention
as CPU curves (a drop below half the preceding value alerts). Existing CPU chart
names and platform keys are unchanged. Pages generation preserves the entire
`bench/data.js` byte-for-byte, including the new chart.

Hosted `e2e-slow` runs correctness/parity only on PR and main/release pushes.
The former serial performance phase cost 245–295 s on main runs 52525297565 /
52527188336 and discarded its samples. `test/performance/`, local
`./scripts/test.sh slow` / `pr` and `scripts/local_throughput_gate.py` remain
available; the reference machines' local daily precise gate remains binding.

## Metal D1 and sanity measurements

`test/performance/test_metal_throughput.py` keeps the binding D1 bound: Metal
must reach **1.0 × real legacy multi-worker CPU** on both
`ms_multi_crystal_complex_filter` and `ms_multi_crystal_filtered_bd`. The
CPU denominator is the CLI's `multi` pass (physical-core workers, backend env
unset), never the auxiliary explicit CPU backend or a single-worker pass.

The old C2 1.5× CPU-relative floor mixed two questions: whether Metal suffered
a disaster and whether CPU improved. The same problem had already required a
3.0→1.5 recalibration in d7d761863; PRs #888–890 changed the CPU denominator
again. That sanity proxy is retired. Direct backend/fallback checks catch
routing loss, the unchanged 240 s subprocess timeout catches hangs, and D1
rejects Metal below CPU parity, including catastrophic slowdown. These guards
fail independently; a good rate cannot hide a fallback or an invalid sample.
This does not detect every absolute Metal regression that stays above D1.
The old CPU ratio also could not separate a numerator loss from a denominator
gain; host-conditioned absolute regression benchmarking is a separate task.

For D1, each scene uses three fixed interleaved pairs, reversing which arm
runs first on alternate pairs. Metal uses the scene's 200M-ray twin and requires
`rate_basis=steady` with at least 7 s of active measurement. Legacy retains the
original finite fixture and requires `steady`; its CLI
single-worker pass warms the CPU before the genuine multi-worker measurement.
Only Metal's ray budget changes; crystal,
filter, renderer and sampling settings stay intact. The previous 2M Metal
fixture finished below one drain quantum and reported `wall_fallback` or
`active_short`: those setup-inclusive rates measure short-run latency and
cannot judge sustained throughput. Ten-drain Metal windows are still too short
to escape the boost transient on these scenes. A same-machine, five-triple
interleaved comparison of ten-drain Metal, 200M Metal and the original CPU
fixture found short-window overstatement even after taking medians. Both Metal
windows passed parity in that probe; the margin does not establish that short
windows are safe near 1.0. D1 therefore uses the long window from §1.B.
The statistic is the ratio of Metal and CPU medians over the three pairs,
with every row, min/max and CoV printed. No outlier removal,
performance retry, or threshold adjustment follows an observed red.
For either finite arm, the total ray count must be a positive integer and
rate × active time cannot exceed it,
allowing for CLI rounding. The first observed chunk is excluded by the estimator
but its count is not printed, so this is an upper-bound check rather than an
exact reconstruction of the active ray count.

The fixed 200M budget with a 7 s minimum active window is eligible only up to
roughly 28M rays/s (slightly less after excluding the first chunk). Faster hosts
can fail measurement validity even when their throughput is healthy. Before
testing such a host, preselect a larger fixed `METAL_RAYS` in the protocol using
independent host calibration, leave margin above seven seconds, and reprice the
three-pair cost against the unchanged 180 s ceiling. Commit and freeze that
protocol before collecting performance verdicts. Do not retry a short window
with successively larger budgets or lower the minimum duration to obtain a pass.

Three repetitions reduce isolated timing noise; they do not
prove an idle-host false-positive rate or resolve clock/thermal drift. Near
1.0, sampling noise can still cause a red. Record binary/revision, load,
rate basis, sample dispersion and available clock evidence before attributing
one to the engine. A busy-host diagnostic is not an idle calibration. The cost
is six CLI processes per scene rather than two, plus 200M Metal windows.
The CPU fixture already yields a valid steady window; increasing its budget
adds cost without evidence of a measurement defect. Existing timeouts still
apply per invocation. These repeated sustained measurements remain available locally;
they are no longer registered or executed by the hosted macOS slow job.

Metal's dual-renderer gate likewise treats dual/legacy CPU as **context only**:
its former 2.0× fallback proxy can fail solely because CPU becomes faster.
Every GPU sample still checks actual Metal routing, no fallback, successful
exit, finite positive rate and valid whole-drain evidence. Drain-aligned rate,
exact window ray count and time must agree within the CLI's independent
0.1 rays/s and 1 ms rounding intervals before aggregation. Both dual/single
bounds remain binding inside the test: **0.85 over 21 reps** for precise and
**0.75 over 5 reps** for the `ci` diagnostic profile. The three finite legacy
samples remain measured and must be valid, though they do not decide Metal performance. CUDA retains
its existing 2.0× legacy sanity check and sampling protocol. Local scheduled
log parsing and threshold overrides keep the same contract; caller blocking
policy and the daily idle checks are unchanged. Measurement-contract failures
say `invalid measurement` and fail closed before aggregation, separately from
D1 or dual/single performance assertions. No new skips or xfails are used.

## Precise throughput gate (local schedule)

The dual-renderer throughput gate requires dual rays/s ≥ **0.85** × each single renderer's
(`test/e2e/_multi_renderer_throughput.py`; the Metal and CUDA test files
`test/performance/test_metal_multi_renderer_throughput.py` and `test_cuda_throughput.py`). Its
estimator is calibrated separately for each **reference machine's** noise: Metal uses the ratio
of medians from 21 interleaved reps; CUDA, whose per-sample CoV is 10–17%, uses a 10% winsorized
mean of 63 interleaved paired ratios. A GitHub-hosted runner is slower and noisier than either
reference condition; measured there, the 0.85 gate has read 0.845 and turned green on a re-run
with nothing changed. Hosted CI now deselects the dual gate entirely (PR #643).
The precise gate runs **on the reference machines themselves, on a daily schedule**,
driven from the Metal reference machine (role names:
`machines.md`).

**Two gates, two failure paths.** The same test and statistic run in two profiles, chosen by the
pytest option `--dual-gate-profile` (default `precise`; the numbers and the reasoning live once, in
`test/e2e/_multi_renderer_throughput.py`):

| Profile | Threshold × reps | Where | What catches it when red |
|---|---|---|---|
| `ci` — disaster floor | **0.75** × 5 | explicit local diagnostic invocations; hosted CI has no performance phase | the invocation exits nonzero when a bound fails; no hosted CI signal today |
| `precise` | **0.85**; Metal: 21 ratio-of-median reps; CUDA: 63 reps, 10% winsorized paired-ratio mean | the reference machines, daily (this section) | a `[throughput-gate] <leg> fail` GitHub issue (see "Where to look" below) |

The floor measures the same proposition it always did — against a true ratio of 0.6 it fires with
≥ 99.9% probability on the hosted runner's measured noise (per-arm CoV 0.155–0.229), and it
deliberately cannot see a 10% regression — that is the precise gate's job, and the only place a
drift between 0.85 and 0.75 is reported. Demonstrated red on the Metal reference machine by real
GPU contention during the dual arm only (dual/single 0.531 / 0.560 → red; the same harness without
the load read 0.900 / 0.933 → green). The floor's power figure models within-run variance only;
two CI runs' median ratios differed by 0.17, which it does not cover.

**Hosted CI history and current boundary.** The hosted floor's red used to fail the PR. PR #633
(main@1efc673fc) is why it no longer does: a tree that changed only CI/docs read 0.695/0.706 on
the hosted runner while the same SHA read 0.945/0.965 on the reference machine the same day, so
the hosted ratio cannot carry a blocking verdict on its own. PR #643 removed the
dual case from hosted CI; the workflow now runs no performance tests. The `ci` profile remains available for
explicit diagnostics. The test's own
asserts (routing, valid drain measurements, the dual/single ratio) stay hard; only the CI call layer
controls whether it is executed. Three boundaries remain:

- **General (non-structural) regressions lost their PR-blocking discovery channel.** This ratio
  was the perf measurement that could red a PR; a dual-specific slowdown outside
  the parity and heavy-scene D1 checks now surfaces on the scheduled precise gate
  after merge, with no hosted warning today.
- **A ratio is not a complete performance guard.** Both arms slowing together leaves the ratio
  unchanged (dual and single lose by the same factor), and the ratio says nothing about absolute
  throughput. Structural correctness — routing, per-renderer planes, the dual ledger — is the
  parity battery's job (`test_metal_multi_renderer_parity.py`, still blocking in phase 1).
- **The scheduled gate follows `origin/main` only.** A release candidate branch is not measured
  automatically; covering release candidates is an owner decision, not a built facility.

**CUDA calibration.** Fourteen idle same-commit runs of the old 21-rep
ratio-of-medians statistic put the worst-arm ratio at mean 0.911, sample standard deviation 0.045,
and range 0.848–0.971; one of the 14 runs was red. The three arms did not slow together, the ratio
had no material association with absolute throughput, and the faster single arm changed between
runs. That evidence classified GitHub issue #458 as run-to-run variance, not an idle-check miss or
a CUDA regression. Run-level resampling of all 294 measured paired triples selected the current
63-rep winsorized statistic: estimated joint false-red probability 0.74%, and 80% single-run power
for a 10.7% true ratio regression. A controlled 6.7 ms multi-plane-only window-tail delay at that
boundary made 5/5 strictly idle runs red; the unmodified control passed 6/6. The 14-run baseline
covered about two hours, so the bootstrap is a calibration estimate rather than a guarantee about
the long-term tail; the daily record remains the authority for future drift.

The precise gate's legs:

| Leg | Where it runs | What it runs |
|---|---|---|
| `metal` | Metal reference machine, locally | `test_metal_dual_renderer_throughput` |
| `gui-real-timing` | Metal reference machine, locally | gui_test's real-timing pool, driven as one `gui_test` invocation with junit export |
| `ubsan` | Metal reference machine, locally | two gtest probe binaries under a UBSan engine variant, driven directly by filter |
| `cuda` | CUDA reference machine (Linux role), dispatched over ssh; only when reachable | `test_cuda_dual_renderer_throughput` |

The CUDA reference machine's **Windows** role is **not covered**: dispatching there means
PowerShell 5.1 and Smart App Control's new-hash verdicts on every rebuilt binary (`machines.md`),
for a second path to the same GPU. The Linux-role leg still checks the Windows side for load before
it measures (see "idle" below), because the two roles are one physical machine.

**What one run does** — `scripts/local_throughput_gate.py`, one entry point, fixed order per leg:
check out `origin/main`'s tip in the gate's **own clone** (`~/.cache/lumice-throughput-gate/repo`,
never a developer worktree) → idle pre-check → build → cool-down → idle re-check → pytest → record
→ notify. Each leg runs inside the retry loop described under **Idle retry** below: every attempt
is the full sequence shown here, the pre-check is the same 600 s window as the re-check, and
launchd runs are bounded by the 06:30 wall. Before any of that, the metal leg resolves its build
tools (`cmake`, `ninja`) from PATH —
a missing tool is a deterministic configuration error, not a busy-machine signal, so the leg ends
as `error` with the public category `build tools missing from PATH` (the issue body shows only that
category; which tool is missing is in the local reason in `results.jsonl`), and its record carries
no idle readings because none were taken. The CUDA leg pushes the commit into a persistent repo on
the remote (so the remote build
stays incremental), tops up the remote's CPM source cache from this machine's, and runs the build
and the test there under `nohup`, each writing its log, exit code and a done-marker to the
**remote disk** (`~/Codes/lumice-throughput-gate/results/<run_id>/` — one directory per attempt: a
retried attempt works in `<run_id>-a2` and reads nothing from the first attempt's markers; the
record's `remote_run_dir` names the directory its result actually came from); this machine polls
the marker
with short independent ssh sessions and copies the directory back when it appears. A dropped ssh
session costs one poll, not the result, and `--collect-remote <run_id>` re-attaches to a run whose
local driver died — that recovery path has no retry loop and no deadline wall, it only collects.

**Four outcomes per leg, and only two of them are measurements.** `pass` and `fail` come from the
test's own verdict (exit code + junit XML, target test actually executed). `skipped` (busy /
unreachable / locked) and `error` (build failure, test not executed or skipped, lost remote run,
timeout) are infrastructure, kept apart from `fail` so a broken build is never read as a throughput
regression — and an exit-0 run whose target test was skipped is an `error`, not a pass (the silent
green of a missing binary or an unset `LUMICE_HAS_CUDA`). Captured child output is decoded with
replacement (`errors="replace"`): one stray non-UTF-8 byte in, say, another process's `ps` entry
becomes U+FFFD in the readings and logs instead of raising and discarding the run's records. The
`gui-real-timing` leg adds a fifth state, **`inconclusive`**: the pool ran but the environment had
no verdict. It issues nothing of its own and is still not a measurement — it does not refresh the
staleness clock, so a pool that cannot produce a verdict keeps aging into the `stale` alarm below;
"ran but undecidable every night" must not masquerade as "the machine was busy".

**Idle.** A measurement taken while something else loads the machine is a false red, so a leg only
measures when its machine is idle, and only the re-check **after** the build decides (the
pre-check just avoids building on a busy machine). Idle means all of: 1-minute load average per
physical core below a threshold; no build/test/bench executable running (`ninja`, compilers,
`Lumice`, `gui_test`, …) and no python process running pytest or an agent drive runner — the
gate's own process tree and its ancestors excepted; and, for the CUDA leg, the Windows host's CPU
load, process table and the GPU's utilization, read from inside WSL through interop
(`powershell.exe`, `nvidia-smi`). A reading that cannot be taken counts as busy. Thresholds are the
script's `--load-per-core` / `--host-cpu-percent` / `--gpu-util-percent`; every record carries the
thresholds and the readings it was judged on. The cross-machine exclusion is best effort: check
and run are not atomic, so each record also keeps a reading taken right after the test. For the
`gui-real-timing` leg this is not overhead but the gate itself: its pool is wall-clock sensitive,
and a run under residual load manufactures functional reds (measured: the analysis-chain cases
fail on not-yet-rendered report text under a synthetic 10-core load, without any timeout line).

**Idle retry.** A busy night no longer costs the leg its day: each leg runs inside a structured
retry loop. One **attempt** is one full leg execution — both idle windows belong to it (the
pre-check is the same 600 s window as the re-check, so a machine that frees up within ten minutes
is still measured) — and a busy attempt is followed by a 1 h backoff
(`--idle-retry-backoff-seconds`) and a full re-run, at most twice
(`--idle-retry-max-backoffs`), each leg counting its own budget, never re-running a leg that
measured. Only `idle_verdict` rejections retry: a functional red, a build failure or an
`inconclusive` pool is a measurement, not an environment state, and re-running it would be rolling
dice on the verdict (cuda `unreachable` and the run-level `locked` skip are terminal too). When
the budget is exhausted, the leg ends as a single `skipped` line whose `idle_retry` payload
carries the attempt count, the backoffs taken and each rejected attempt's snapshot; the staleness
alarm covers the blind night as before. A leg that backed off before eventually measuring carries
the same `idle_retry` history on its final record — "busy at 03:30, measured at 04:31" stays
visible — while a leg that returned on its first attempt carries none. The retry controller's own
verdict is explicit: `terminal: "max_backoffs"` (budget exhausted) or `terminal: "deadline"` (the
wall below) appears only when the controller forced the end; a leg that returned normally carries
no `terminal`, its status already says what happened.

**Nightly deadline.** The retry budgets are per-leg, but the legs run in serial, so a fully busy
night could otherwise hold the gate for hours past morning. launchd runs therefore have a hard
wall, `--nightly-deadline` (default `06:30` local): every wait face ends at it — the idle windows,
the remote phase polls and the backoff sleep all stop at the wall instead of running out their
configured budget, and no poll, reading or transfer is even issued past it — no attempt starts
past it, and an attempt still in flight is voided: its long phases run under the remaining time
as their timeout **and their work is actually stopped** — local phases run in their own process
group and are killed whole (build.sh's ninja and compilers, pytest's render processes included),
and the cuda leg's detached remote phases record every group they run (the entry shell's, plus
the worker group GNU `timeout` creates for the measurement, which the entry shell's group does
not contain); the stop terminates them graded — TERM, a bounded wait, KILL for anything still
alive — and reports success only on **verified** termination, with an unverifiable stop (or a
phase whose state cannot be confirmed) logged and visible, never swallowed. A stop runs even
when a phase's start receipt was lost at the wall: the ssh may have landed even though the
acknowledgment did not — nothing the voided
attempt did enters the record, and the
leg's outcome is a single `skipped` line whose reason names the deadline, never a timeout `error`
(an aborted attempt is not a failed one). The same precedence holds at the run's entry: a nightly
run that launched past the wall skips its source prep entirely, a source failure never
outranks the wall, and the cuda leg's connectivity probe itself takes the remaining time as its
timeout — a probe cut by the wall voids the attempt, it does not read as `unreachable` —
unstarted legs fall deadline skips, not source errors. Legs the wall reached before they started fall the same
single skip line, with no `idle_retry` payload: zero attempts is not a retry history. The wall
binds launchd runs whenever they started: a nightly run that launched late (a machine that slept
past 06:30) ends immediately as deadline skips for every leg — re-admitting it would re-open the
multi-hour serial stay the wall exists to bound. Manual runs (`--trigger manual`, the default)
are unbounded: running the gate by hand is an explicit choice, and exempting it is what keeps
daytime drills possible. Worst case on a fully busy night the gate now ends at the wall (~3 h
after the 03:30 start) instead of drifting into the workday. The retry loop wraps every dispatch
branch and the deadline checkpoints live in the shared wait faces, so a new leg inherits both by
construction: adding it to the leg list and `main`'s dispatch is the whole registration. The
retry loop and the wall land with the script itself — after they do, re-run
`scripts/install_throughput_gate.sh` on the reference machine so the installed copy retries and
stops at the wall too (same verification shape as the gui leg's deployment above).

**Classifying the gui-real-timing pool.** The build is the leg's own tree of the gate clone
(`build/cmake_build/static-gate-gui`, configure `BUILD_TEST=ON BUILD_GUI=ON`, build only the
`gui_test` target); neither product build.sh nor the broader test.sh scopes are used, because
the leg must own the `gui_test` invocation it classifies. The pool filter is
a byte-identical copy of `scripts/test.sh`'s real-timing literal — one of three gui filter
literals that `check_policies.py`'s `gui-test-suite-args-sync` keeps in step. The first filter
term (`perf_test`) is a category match, which is how the pool also carries the documented
input-to-present delay contract (`maximum_frozen_map_input_to_present`,
`doc/gui/raypath-view-camera.md`). The pool is wall-clock by nature: ~4 minutes on the reference
machine against a 1-hour drive budget (`--pytest-timeout`, shared with the other legs).

The junit report names every case and, on failure, carries that case's on-error log, so each
failure is attributed per case; the failing check logs as `[NNNN] Error <file>:<line> '<expr>'`:

- **timeout telemetry** — a `[drive-gate] TIMEOUT` line (the DriveUntil budget,
  `test_raypath_analysis_panel.cpp`) or a real-clock `[Watchdog]` abort inside the case's
  evidence → the environment had no verdict;
- **the frozen-map ms budget** — the budget assertion's expression (identified by its documented
  contract fragment `max_observe <= 8.0`; a recalibrated budget in the test must move the gate's
  `GUI_BUDGET_ASSERT_FRAGMENT` the same way a renamed pool member must move the filter) → the
  personal machine, not a defect;
- **everything else is a functional red** — the fail-safe default. It covers assertions that log
  no expression of their own (the case's adoption breach), the structural sibling
  (`frames >= 120`), and any shape the evidence cannot attribute: better one more issue than a
  silently demoted contract. Unattributable never means exempt.

Functional reds anywhere → `fail`; only timeouts/budget reds → `inconclusive`; a gate-level
timeout (the drive budget exhausted) → `inconclusive`. The frozen-map timing values
(`[frozen-map-timing] frames/p95/max/observation-upper`) are recorded as `timing_*` trend fields
on every run that prints them — pass or red — so the normal daily run keeps the baseline a budget
trend needs. A signal death (exit 132 / SIGILL) is not classified at all: it is recorded as a
**sample event** per the first-action protocol in `test/AGENTS.md` (exit code, log tail, last
case marker) plus a crash-moment load snapshot taken before anything else changes the machine,
and reported as a `sigill` issue. The known full-suite signature's boundary case is not in this
pool, so any marker here is a new sample by definition. `ISSUE_KINDS` gains that fourth kind —
titles `[throughput-gate] gui-real-timing sigill`; a fail-with-sigill comments the sigill thread,
not the fail thread, and a real `pass` closes all four kinds.

**Classifying the ubsan leg.** The UB-regression leg builds a UBSan variant of the engine from
its **own source checkout** — a linked worktree of the gate clone — so the build's
source-anchored output directories (including the dependency archives the gui leg links from)
are never written by this leg: a sanitizer build from the shared checkout would leave
instrumented copies of those archives where the next night's gui build reads them as its own
up-to-date inputs, and the gui leg would fail to link plain. In that checkout it configures its
own tree (`build/cmake_build/static-gate-ubsan`): sanitizer flags on every TU
(`-fsanitize=undefined -fno-omit-frame-pointer -gline-tables-only`, linker
`-fsanitize=undefined`) plus `LUMICE_IPO=OFF` — the 2026-11-16 sanitizer campaign's as-built
recipe, applied as configure-time flags so the tracked build system carries zero diff, and IPO
off because LTO consumes the line tables the diagnostics' stack traces map against. It builds
only the two probe targets and drives them directly (a ctest-class wrapper swallows the
diagnostics of passing cases, and the gate must see them): `unit_correctness_test` for
`ProjectionCastBounds.OutOfIntRangeLinearHitStaysDefinedAndOffCanvas` (the single-lens
float→int cast overflow, PR #597) and `composition_correctness_test` for the CrystalParamHash
family's two cases (`EditModalChain.TheCrystalParamHashMovesOnEveryEditAndOnNothingElse`,
`SceneCommitChain.EveryGroupableSlotChangesThePreviewParamHash`, PR #596), each under
`UBSAN_OPTIONS=print_stacktrace=1`. The filters spell their expected cases in full, and a case
only counts as run if its `[ RUN      ]` marker is in the log — an exit 0 whose expected cases
never ran is an `error` (the silent-green shape), not a pass.

The gate is **exit 0 + every expected case executed + zero `runtime error:` diagnostics on the
merged log**. A diagnostic is a `fail` even at exit 0: UBSan is recoverable by default (it
prints and continues, exit code unchanged), so the recoverable diagnostic — exactly the shape
the campaign caught at `projection_shared.h:368/370` and `crystal_preview.cpp:65..79` — is the
red this leg exists to turn into an issue. A probe assertion red (exit 1) and a signal death
are `fail` too: the probes encode fixed behavior, and under instrumentation a crash is a defect
signal, not the gui leg's `sigill` sample event (this leg has no sample-accumulation boundary
war, so `ISSUE_KINDS` stays as it is). `error` covers the infrastructure shapes: build failure,
`instrumentation missing`, a probe that did not execute its expected cases, the drive timeout.
`inconclusive` is unreachable here — the probes are deterministic small paths with no
environment-dependent budget, so nothing in this leg is ran-but-undecidable.

Two checks keep the green honest. After every build, `nm` must show a `__ubsan_handle`
reference in each probe's symbol table — a defined handler or an undefined import both count
(macOS links the UBSan runtime dynamically, so the healthy shape is an import; the check
deliberately does not filter undefined symbols, which `nm -U` would). A binary that lost its
instrumentation — a same-name artifact overwritten by a non-instrumented build, a relink ninja
skipped on mtime — becomes a classified `error` instead of a nightly green that proves nothing;
that the runtime actually loads is proven by the probes starting at all (a dylib load failure
is a startup `error`, not a pass). And the first diagnostic's `file:line` goes into the issue
body as a repo symbol; the diagnostic text itself stays in the local record. The leg's issue
titles are `[throughput-gate] ubsan fail|error`; a real `pass` closes them. Retry and deadline
semantics are inherited unchanged — both idle windows, the backoff budget and the wall wrap
this leg like the others, with no new parameters.

**Coverage honesty**: this leg sees only the paths the three selected probe cases walk. It is
a nightly mechanical re-check of the known UB sites — and of whatever new UB those paths
acquire — not a whole-product UB net; a UB elsewhere needs a probe added here.

**Deploying the leg.** launchd runs the installed copy of the script
(`~/.local/share/lumice-throughput-gate/`), so after a leg lands, `scripts/install_throughput_gate.sh`
must be re-run on the reference machine — until then the daily schedule cannot see the leg at
all, and staleness cannot fire for a leg the installed script does not know. Verify both: the
installed copy contains the leg (`grep -c gui-real-timing
~/.local/share/lumice-throughput-gate/local_throughput_gate.py`, and `grep -c ubsan` the same
file for the ubsan leg), and a scheduled run's `results.jsonl` actually gains the leg's record.
For the ubsan leg the first scheduled run is a cold build of its own tree (a dozen minutes
scale); running `--leg ubsan` once by hand after installing warms the tree so the first nightly
run measures instead of falling a deadline skip.

**How often, and what makes noise.** Once a day (launchd, 03:30 by default). CUDA's unlocked boost
clock makes individual drain-aligned windows noisy even when the host and GPU are idle; interleaving
the arms removes common drift, and the paired winsorized statistic prevents one arm's outlier from
turning that noise into a daily false red. There is no confirmation re-run on red: a same-state
re-run is highly correlated with the first and weakens the gate. The next day's run is the second
sample; every run's ratios are in the record.

**Where to look.**

- `~/.local/state/lumice-throughput-gate/results.jsonl` — one line per leg per run: status,
  reason, ratios and the absolute median rays/s of every arm (`median_mrps_*`) copied from the
  test's own summary lines, commit, idle readings, durations, trigger (`manual` / `launchd`).
  Read the absolute medians, not only the ratio: a run under different conditions can pass on
  the ratio while every arm is several times slower (see the QoS note below). The
  `gui-real-timing` leg's lines carry its own payload instead of ratios: the `timing_*` trend
  fields when the frozen-map value line was printed, the failing case on a functional red, and
  the full SIGILL sample event (exit code, marker, log tail, crash-moment load) — evidence free
  text lives only here, the public issue shows identifiers and categories. The `ubsan` leg's
  lines carry `probe_results` instead of ratios — per probe: status, exit code, diagnostic
  count, and the first diagnostic's `file:line`; the diagnostic text itself stays in the run's
  `ubsan-<probe>.log`. A leg that retried or
  met the wall carries more: `env_rejected: true` on a busy-skip line (the marker the retry loop
  keys on), and an `idle_retry` payload — `attempts`, `backoffs`, `backoff_seconds`, `history`
  (one entry per attempt that did not become the final record: its index, local end time,
  duration, busy reason or a `voided` marker for an attempt cut by the wall, and the readings it
  had taken) — plus `terminal` only when the retry controller forced the end (`"max_backoffs"`
  budget exhausted, `"deadline"` wall).
- `~/.local/state/lumice-throughput-gate/runs/<run_id>/` — the run's log, build and pytest logs,
  junit XML, and the collected remote directory (last 30 runs kept).
- **GitHub issues**, the channel you are expected to see: titles
  `[throughput-gate] <leg> fail|error|stale`, one open issue per title. A repeated fail comments on
  the open one (numbers only); a repeated error does nothing; the leg's next real `pass` comments and
  closes all three. **`stale`** opens when a leg has had no real measurement (`pass` or `fail`) for
  3 days (`--stale-days`) — the only thing standing between "skipped every night" and "never runs".
  If posting fails (offline, `gh` not authenticated), the action is queued in `state.json` and
  retried at the start of the next run.

**Install / update / remove** (per machine; the rendered plist is not tracked):

```bash
scripts/install_throughput_gate.sh --python "$(command -v python3)"   # an interpreter that has pytest
scripts/install_throughput_gate.sh --python ... --hour 3 --minute 30 --remote home-wsl
scripts/install_throughput_gate.sh --uninstall
```

⚠️ **The agent must run at `Interactive` process type, not `Background`.** `Background` (the
natural choice for a nightly job) runs it at background QoS, which on Apple Silicon means the
efficiency cores: measured under it, dual 9.75M and legacy 0.48M rays/s against 28.0M and 5.90M
from a terminal on the same commit, and the ratio still **passed** (0.915 / 0.957) — the gate would
have reported green on a condition it was never calibrated under. `Interactive` restored 29.5M /
6.66M. The template pins it with the measurement beside it.

The installer copies the script to `~/.local/share/lumice-throughput-gate/` (re-run it to update)
and refuses a rendered plist that carries a test-only argument. Self-check that the schedule is
alive — the stale alarm cannot fire if the agent itself never runs:

```bash
launchctl print gui/$(id -u)/com.lumice.throughput-gate | grep -E 'state|runs|last exit'
tail -n 2 ~/.local/state/lumice-throughput-gate/results.jsonl
```

**Manual runs and drills.** `python3 scripts/local_throughput_gate.py --leg
metal|gui-real-timing|cuda|all [--dry-run]`. `--threshold-override X --issue-namespace test` makes
a synthetic run whose issues carry a `[TEST]` prefix, which never counts as a real measurement and
never closes a real issue; `--help` lists the rest.

## GPU utilization ceiling: register pressure is a real cost, not compiler slack

`trace_single_ms_kernel` (`src/core/backend/cuda_trace_backend.cu`) compiles to **181 registers
per thread** on the production multi-arch fatbin. At its 256-thread block (`kTraceBlockSize`) that
is 256 × 181 = 46,336 of the SM's 65,536 32-bit registers — over two thirds of the register file —
one block fits, two do not — so `ncu`
reports `Block Limit Registers = 1` and an Achieved Occupancy of **16.14%–16.28%** on the Windows
CUDA reference role (Blackwell sm_120). Registers are the binding limit, not shared memory. The
obvious question — is that 181 slack the compiler could be talked out of, and would halving the
register cap double occupancy and lift throughput? — has been measured, and the answer is no on
both counts. The numbers are recorded here so the direction is not re-tried from scratch.

The one low-risk lever is `__launch_bounds__(256, 2)` on the kernel signature: no logic change, it
only tells `ptxas` to fit two blocks per SM, which caps registers at 65,536 / (256 × 2) = 128. It
does exactly what it promises at compile time and loses at run time:

| Metric | baseline | `__launch_bounds__(256, 2)` | Δ |
|---|---|---|---|
| Registers / thread (sm_120, `cuobjdump -res-usage` on the built object) | 181 | 128 | −29.3% |
| Block Limit Registers | 1 | 2 | +1 |
| Theoretical occupancy | 16.67% | 33.33% | doubled |
| Achieved occupancy (`ncu`, Windows reference role) | 16.14%–16.28% | 31.54% | doubled, as predicted |
| Spill stores / loads (`-Xptxas -v`, sm_120) | 0 B / 0 B | 12 B / 16 B | tiny |
| **Kernel duration** (`ncu --set basic`, 5e6-ray config, N=4 vs N=3, stdev < 1 µs on both arms) | **163.85 µs** | **179.67 µs** | **+9.65% — slower** |
| Compute (SM) Throughput | 10.63% | 9.92% | down |
| Memory Throughput | 27.94% | 25.81% | down |
| End-to-end `rays_per_sec` (1e9-ray production config, WSL2 reference role, N=6 per arm, CoV 7.1%) | 423.07 M | 427.11 M | +0.95%, inside noise |

Two mechanism conclusions carry beyond this kernel:

1. **A 0-spill baseline means the register count is the kernel's real working set, not slack.**
   Left unconstrained, `ptxas` chose registers over local memory for every live value and spilled
   nothing; there was no wasted allocation for `__launch_bounds__` to release. All it can do is
   force a cap and manufacture spills — and even a spill as small as 12 B / 16 B (three or four
   32-bit values) cost 9.65% of kernel time here. The register count is set by the kernel's
   logic complexity; lowering it means changing the logic, not the compiler's mind.
2. **Occupancy doubling is not a throughput gain unless the kernel is occupancy-bound, and that
   is decided by the throughput counters, not by the occupancy figure.** At 16% occupancy this
   kernel ran Compute (SM) Throughput at 10.63% and Memory Throughput at 27.94% — neither anywhere
   near saturated — so it was not short of resident warps to hide latency with; its limit sits
   inside the per-thread dependency chain and branch/memory pattern. Doubling residency therefore
   bought nothing to trade the spill cost against, and both throughput counters *fell*. Read
   Compute/Memory Throughput before concluding anything from an Achieved Occupancy number; a low
   occupancy with low throughput counters is a latency-chain kernel, not a residency-starved one.

Two consequences for how this tree measures. The end-to-end A/B alone (+0.95%, 7.1% CoV) would
have been read as "masked by host-side overhead" — the isolated `ncu` duration shows the stronger
result, that the kernel itself got slower; the two "no visible gain" surfaces have different
mechanisms and only the isolated measurement tells them apart. And the register figure must be
read off the built object (`cuobjdump -res-usage`), not inferred from a green rebuild: during this
measurement a rewritten source file carried a modification time older than the existing `.obj`,
`ninja` skipped the recompile with exit 0, and the first profiling pass reported the baseline
binary's 181 registers for what was believed to be the bounded build — "changed the input, output
unchanged" was the only signal, and the artifact-level readout was what caught it.

Disposition: **not adopted.** Register pressure stays at 181 / 16% occupancy by decision, not by
omission. Splitting the kernel into smaller passes was not prototyped: with the bounds-only
version already a net loss, a split would add real cross-kernel synchronization on top of the same
spill economics under the single-engine large-dispatch design, and can only be worse. The *other*
measured contributor to this kernel's low device utilization — the host-side idle gap between
multiple-scattering layers, and why asynchronous readback was rejected for it — is a different
mechanism with a different record: `gpu-route-history.md` Phase 14 (§九).


## 1. CLI Pipeline Benchmark

Pure pipeline throughput test without GUI, VSync, or display overhead.

### Configuration

Use `examples/bench_config.json`: 1 crystal, 1 render, D65 spectrum, 10M rays, max_hits=8.

### `benchmark` subcommand

`Lumice benchmark -f <config>` runs a dual-mode benchmark (the former `--benchmark` flag; it now
exits with a migration hint, and the subcommand accepts only `-f`, `--backend`, `-v`, `-d`, `-h` —
there is no `-o`, since nothing is written, and no `--workers`, since the worker counts are the
measurement methodology): a single-worker pass for per-core
efficiency, followed by a multi-worker pass for parallel throughput. Two JSON lines are
output:

```
[BENCHMARK] {"mode": "single", "workers": 1, "cores": 8, "rays": 2000000, "wall_sec": 8.51, "setup_sec": 0.01, "active_sec": 8.5, "rays_per_sec": 235294.1, "rate_basis": "steady", "isa": "native"}
[BENCHMARK] {"mode": "multi", "workers": 8, "cores": 8, "rays": 10000000, "wall_sec": 0.6, "setup_sec": 0.02, "active_sec": 0.58, "rays_per_sec": 17241379.3, "rate_basis": "steady", "isa": "native"}
```

**`rays` is the number of rays traced**, and it is the throughput numerator on every route.
Every route traces every ray it is dealt — the projected-area entry factor is a weight
(`lm_pcg::entry_weight`, `src/core/shared/pcg_shared.h`), not a discard — so it is also the
dealt count, the one `ray_num` and every user-facing counter (`LUMICE_GetSimRayCount`, the
GUI's "Total rays", `Stats: sim_rays`) use. A route that drops rays before tracing them would
break that identity, and its `rays_per_sec` would then overstate it against the others (a
dropped ray costs almost nothing): such a route must count only what it traced here.

`rays_per_sec` is the **steady trace rate** over `active_sec` (the window from
first traced ray to IDLE), NOT `rays / wall_sec` — but only on `rate_basis`
`steady`, which is exactly what `rate_basis` is there to tell you. The
degenerate bases (`wall_fallback`, `active_short`) both fall back to
`rays / wall_sec`, so on those the field is a setup-polluted lower bound and
`active_sec` is not its denominator. `setup_sec` (server alloc + scene gen +
first-dispatch latency) is excluded from the denominator on `steady`;
`rate_basis` records which path produced the rate. This setup-exclusion fix
(task-fix-throughput-bench-honesty) matters for fast backends whose whole run is
~0.2s — folding setup in deflated their rays_per_sec by >30%.

**Two independent `rate_basis` ladders** (a reader/gate parses by which path, NOT
by string-equality across the whole set):
- **finite `ray_num`** (legacy CPU pass, and any finite-config `benchmark` run):
  `steady` / `active_short` / `wall_fallback` (the honesty-fix ladder above).
- **`ray_num="infinite"`** (GPU passes, task-gpu-bench-drain-aligned-rate):
  `drain_aligned` (measured exactly N drain windows) or `too_few_drains`
  (exited before N drains — unexpected/untrustworthy). See the drain-count-driven
  canonical below. The two ladders never share the same string space.

**Terminology**: "workers" refers to simulator threads (the threads performing ray tracing).
Each server instance also has 2 internal threads (scene generation + data consumption), so
total thread count = workers + 2.

**Parallel efficiency** = `multi_rps / (single_rps × workers)`. A value near 1.0 indicates
good scaling; lower values suggest lock contention, memory bandwidth saturation, or
scheduling overhead. **Meaningful for the legacy CPU route only** — see the GPU caveat next.

> **⚠️ GPU backends are single-engine — there is no "single" vs "multi" parallelism.** The GPU
> route (Metal / CUDA) runs `worker_count=1` unconditionally (`server.cpp:284`); only the legacy
> CPU route is genuinely multi-worker (by default `worker_count = min(PhysicalCoreCount(), 10)`
> on macOS, `PhysicalCoreCount()` on Linux and `LogicalCoreCount()` on Windows — both halves of
> `ServerImpl::AutomaticWorkerBaseAndCap()`; the `multi`
> benchmark pass asks for full physical cores explicitly and is therefore outside that rule — see
> §A). Because a GPU
> "single" and "multi" pass would both run on the same one engine (differing only by warmup +
> ray-count, not parallelism), **`Lumice benchmark` collapses the GPU route to ONE steady pass**
> (labelled `mode="multi"`) and skips the warmup pass; the legacy CPU route keeps the genuine
> dual-pass. Route detection is env-aware (`LUMICE_WillUseGpuRoute` honors `LUMICE_TRACE_BACKEND`,
> so an env-selected GPU run collapses too). Consequences when reading GPU results:
> - A GPU `[BENCHMARK]`/`bench_throughput.py` row has **`multi` only** (`single`/`single_rps` are
>   absent — this is expected, not INCOMPLETE). The `multi` number is the representative steady rate.
> - **`efficiency` does not apply to GPU** (there is no single/parallel pair; `explore-306.1` E1
>   `worker_count=1` is the proof). The CI summary's efficiency column is legacy-CPU-only.
> - Cross-checking old data: pre-2026-07 GPU tables that show a `single` column were the old
>   dual-pass (single = 2M-ray warmup run); those `single` GPU numbers were never a per-core figure.

Behavior differences in benchmark mode:
- **Dual-pass**: Two independent server instances are created sequentially, each with a
  specific worker count (1 for single, `hardware_concurrency()` for multi)
- **Reduced rays for single pass**: 2M rays (vs the config's original value) to limit CI
  runtime, since single-worker execution is slower
- **No image I/O**: `SaveRenderResults` is skipped, so `wall_sec` reflects pure simulation time
- **No periodic materialization**: the render path re-materializes a result frame every 1s
  (`kSaveInterval`) to write partial images and print `Stats:`; the benchmark pass does none
  of that, because `LUMICE_AcquireResultFrame` runs a full `DoSnapshot` + per-pixel sRGB
  conversion and that cost would be charged to the rate being measured. Held mechanically by
  the `no-render-in-benchmark-poll` rule in `scripts/check_policies.py`, not by convention —
  a wall-clock test cannot hold it (reintroducing the defect moved CPU wall time by 1.01x and
  Metal by 0.88x)
- **Completion polled at 5ms** (`kFinePollInterval`, was 100ms): caps the IDLE-detection
  quantization at a few ms; at 100ms the quantization alone added up to a full poll interval
  to a fast run's wall time. Both polling loops in `src/main.cpp` share this constant now —
  the render loop used to check completion only once per 1s save, which put a hard one-second
  floor under every CLI render regardless of ray count

### Benchmark Scene Registry (canonical throughput scenes)

> **Single source of truth for throughput comparisons.** Always cite a real
> config from this table — never invent a scene name. (This table exists because
> the docs once cited a nonexistent `ms3_multi_crystal_complex_filter` and
> compared against numbers that could not be reproduced; see
> task-fix-throughput-bench-honesty.) `scripts/bench_throughput.py` runs the
> Metal-comparable subset; keep the two in sync.

Measurement basis: **engine** = `Lumice benchmark` multi pass, setup-excluded
steady rate; **GUI** = `gui_test perf_test` steady_state, infinite budget,
reconstruct path. Baseline denominator is always **legacy CPU** (the GUI's real
path) — never `cpu_backend`. The `Metal vs legacy` ratios below are the M2 Max,
2026-06-19 regression anchor (`scratchpad/task-fix-throughput-bench-honesty/data/`);
re-measure same-session before/after any throughput change.

> **Why two measurement paths (engine vs GUI) coexist — do not collapse them.**
> `Lumice benchmark` (engine ceiling) and `gui_test perf_test` (GUI-fidelity)
> answer orthogonal questions: the former is the *perf denominator / engine
> headroom* reference (explore-271 used it to establish the ~10.7M rays/s
> sustained engine rate as the GUI's headroom anchor); the latter measures the
> user-experienced reconstruct path. `Lumice benchmark` is **load-bearing** — the G1
> gate (`test/performance/test_metal_throughput.py`) and the committed harness
> (`scripts/bench_throughput.py`) both invoke it — and is **not** redundant with
> the GUI path, so it is not a retire candidate. (Evaluated & settled 2026-06-24;
> the now-removed `LumiceGUI --perf-bench` flag *was* a genuine orphan, retired in
> #292.)

| config (real file) | regime | rays / MS / filter | lens / Metal-comparable | role | Metal vs legacy (anchor) |
|---|---|---|---|---|---|
| `bench_light_single_ms.json` | light·single-MS · 512×256 | 10M / 1 / none | dual_fisheye_EA ✅ | light-scene throughput baseline (bench-only, do NOT change for e2e); **512×256 fits GPU L2, systematically overstates the GPU advantage**; use `--res-sweep` for real resolution (see "resolution is a first-class throughput dimension") | engine ~1.7× / GUI ~1.8× |
| `ms_multi_crystal.json` | mid·no-filter | 2M / 2 / none | dual_fisheye_EA ✅ | no-culling mid baseline; second `--res-sweep` scene (scene-dependence check) | engine ~2.0× / GUI ~2.2× |
| `ms_multi_crystal_complex_filter.json` | heavy·standard | 2M / 2 / complex | dual_fisheye_EA ✅ | **G1 + G4 primary baseline** | engine ~8.1× / GUI ~9.5× |
| `ms_multi_crystal_filtered_bd.json` | heavy·bd | 2M / 2 / bd | dual_fisheye_EA ✅ | G1 second baseline | engine ~10.1× |
| `ms3_mixed_pyramid_heavy.json` | heaviest·pyramid | 5M / 3 / 4×raypath | dual_fisheye_EA ✅ | register-pressure upper bound | engine **~5.5×** (M2 Max, 2026-06-24; GUI corroborated ~5.7×). Note: legacy single pass ~274s exceeds `bench_throughput.py`'s `RUN_TIMEOUT_SEC`, so this scene stays excluded from the auto run — its baseline is taken via a manual large-timeout unit test |
| `halo_22.json` | light·single-MS | 10M / 1 / none | **fisheye_EA (single) → CLI Metal falls back** | **e2e asset, do NOT change**; legacy-only light baseline | N/A (Metal incompatible with this projection; use `bench_light_single_ms` for light·Metal) |

Notes:
- **The 4 primary light/mid/heavy baselines (bench_light / ms_multi / complex_filter /
  filtered_bd) are all 512×256** (`ms3_mixed_pyramid_heavy` is the exception, at 2048×1024).
  A 512×256 XYZ accumulation buffer (W×H×3 float = 1.5 MB) fits in a typical GPU's L2 and
  **systematically overstates GPU throughput** — the real GUI default renders 2048×1024 (16×
  pixels, 24 MB buffer, exceeds L2). **Cross-resolution numbers are not comparable; always
  report throughput with its resolution.** For real-resolution throughput use
  `bench_throughput.py --res-sweep` (resolution axis, default dispatch, single variable
  isolated) — see "resolution is a first-class throughput dimension" below.
- The dispatch sweet spot is **backend- and resolution-dependent**: Metal 32768 / CUDA 262144
  are the **512×256** sweet spots; **as resolution rises the CUDA optimum shifts up markedly**
  (~786K–2M at 2048×1024, because it amortizes the per-batch readback — see the resolution
  subsection + Runtime Tuning Knobs). Small dispatches starve the GPU (512/2048 = 0.2–0.8×
  legacy).
- `bench_throughput.py` overrides `ray_num` to a large value per run (temp config,
  committed files untouched) so the steady window is long enough to be stable.
- **⚠️ The third-clock drain path once forced a `multi_wall` workaround (scrum-312) — now
  SUPERSEDED for GPU by drain-count-driven `drain_aligned`** (task-gpu-bench-drain-aligned-rate,
  2026-07-02). Root cause: `multi_med` (steady `rays_per_sec`) divides by a window bounded by
  `sim_ray_num`, which only advances on a third-clock drain (every 64×dispatch rays; CUDA
  default 262144 → 16.8M rays/drain). At the old bench `ray_num=20M` that is ~1.19 drains →
  `sim_ray_num` stays ~0 → most tracing mis-counted as setup → **5× under-report** (explore-315:
  wall read 24.7M, true plateau 130M). The old fix was `multi_wall = rays/wall_sec`; the new fix
  sets GPU `ray_num="infinite"` and measures an integer number of *drain windows* directly
  (`drain_aligned`), which is both setup-free and drain-granularity-exact. **GPU rows now report
  the honest steady rate in `rays_per_sec` (`multi_med`) again**; `multi_wall` is only meaningful
  for finite (legacy) passes and is ignored on `drain_aligned` GPU rows. Per-batch legacy is
  unaffected (finite `steady` ladder).

#### Resolution is a first-class throughput dimension (device-fused XYZ accumulation → cost scales with buffer vs GPU L2)

> **Every GPU throughput number MUST carry its render resolution; cross-resolution numbers are
> not comparable.** This is not a second-order detail — it often dominates GPU throughput on
> light scenes (light scenes trace cheaply, so accumulation/readback dominate).

Mechanism: device-fused XYZ accumulation (scrum-302) has every exit ray `atomicAdd` into a
W×H×3 float image buffer (12 B/px) **inside the trace kernel**. Cost scales with the buffer
relative to GPU L2:

- buffer ≤ L2 (512×256 = 1.5 MB, fits most GPUs' ~2 MB L2) → accumulation is cached, fast.
- buffer ≫ L2 (2048×1024 = 24 MB) → each atomicAdd hits DRAM, DRAM-bandwidth-bound, slow. The
  knee is at the L2 boundary (~512→768), decaying smoothly with resolution past it (not a
  binary cliff).

The CUDA route also carries a **per-batch synchronous readback** tax (`ReadbackXyzAccum`: one
`cudaDeviceSynchronize` + blocking 24 MB PCIe D2H + memset per SimBatch), which was decoupled to
the display cadence (the "third clock", `seam-design.md` §4.8) in scrum-312 — see the canonical
results below. Metal has no such tax (`StorageModeShared` unified memory + deferred wait).

**Process requirements**:

1. Measure GPU throughput with `bench_throughput.py --res-sweep` across resolutions (default six
   steps `256×128 … 2048×1024`, 2:1, straddling the L2 knee), not a single point. The script
   overrides `render[].resolution` in a temp config (committed files untouched, same mechanism as
   the `ray_num` override). Default sweeps `bench_light_single_ms` (light, accumulation/readback
   dominated) + `ms_multi_crystal` (heavier, scene-dependence check); `--res-list` / `--res-configs`
   override. Cover at least **512×256 (engine ceiling / L2-resident) + 2048×1024 (real GUI
   experience)**.
2. When comparing against a competitor / hardware capability (the 25M bar below), **align
   resolution** — our historical 512×256 numbers are an L2-resident upper bound, not the user
   experience.
3. Numbers entering a table **must state their resolution** (existing tables default to 512×256,
   except `ms3_mixed_pyramid_heavy`). Sweep curve data does NOT enter committed files (varies by
   machine/session); what enters a table is a canonical point produced under the N≥5 CoV protocol.

#### Acceptance yardstick: hardware capability, NOT just "× legacy CPU"

> **The `× legacy CPU` ratio is a FLOOR, not the success bar.** Beating the
> legacy CPU is a necessary gate, never the goal — a GPU backend can "win × legacy"
> while running the device at 1–2% utilization (this exact trap cost a day in
> scrum-304: a CUDA number reported as "~1.7× legacy 16-core" was actually a
> starved GPU on a heavier-than-comparable scene). For GPU backends the real bar
> is the **device's hardware capability**, anchored to a comparable workload and
> a known external reference.

**Registered hardware-capability targets** (absolute, scene-anchored — cite these,
not "× legacy", when judging GPU throughput):

| scene | comparable workload | hardware-capability target | status | source |
|---|---|---|---|---|
| `bench_light_single_ms` (light·single-MS) | single crystal, single MS, no continuation | **≥ 25M rays/s on RTX 4060 Ti** | ⚠️ **NOT DIRECTLY CHECKABLE since 2026-08-11** — see below | competitor product (measured) — the light single-MS scene is the apples-to-apples comparison |

> **⚠️ Why the 25M bar is currently uncheckable, and the three legitimate ways out.**
> The bar is anchored to a specific card — an RTX 4060 Ti — and that card is no longer available
> (see the machine-status table under "Canonical throughput results"). A bar you cannot measure
> against is not a weaker bar; it is **not a bar at all**, and it is worse than having none,
> because it still reads like a live gate. Do not cite it as if a run had passed or failed it.
>
> Three legitimate dispositions, best first:
> 1. **Re-measure the competitor on the card we actually have**, at a stated resolution and on the
>    same comparable scene, and register the resulting number as the new bar. This is the only
>    option that restores an actual hardware-capability yardstick.
> 2. **Retire the bar** and let GPU acceptance fall back to the profiler-grounded mechanism
>    argument (where the time goes / is the device starved). Weaker, but honest.
> 3. **Keep it as a historical floor, explicitly marked uncheckable** — the stop-the-bleeding
>    wording in effect right now, until (1) is done.
>
> **⛔ Do NOT "convert" 25M/s to a new card via a TFLOPs or memory-bandwidth ratio.** Two
> independent reasons, either one sufficient:
> - A spec ratio is a **proxy quantity standing in for the target quantity**. It tracks throughput
>   only where throughput is compute- or bandwidth-limited, which is exactly the regime a bar does
>   *not* work in — a bar lives at the margin, where that coupling is the first thing to break.
> - This repo's CUDA path is **measured to be host-round-trip bound**, not compute bound: the
>   dominant cost is the exit-seam D2H readback and the command round trip (this is precisely the
>   mechanism the third clock addresses, table below). A path bound by host round trips does not
>   scale with the new card's FLOPs at all, so the converted number would not even be wrong in a
>   consistent direction.
>
> A converted bar is a fabricated measurement wearing a threshold's clothing. Either measure (1),
> or say there is no bar (2).

- Always benchmark the **comparable** scene against an external target — do NOT
  cite a heavy multi-crystal / multi-MS number (e.g. `ms_multi_crystal`) when
  the reference is single-crystal single-MS. They differ by an order of magnitude
  in per-ray work.
- When a GPU backend lands far below its hardware-capability target, the throughput
  number is **not** a success regardless of the legacy ratio — investigate
  utilization (see the CUDA active% diagnostic below) and the mechanism, do not
  close out.
- If a target genuinely cannot be reached, the acceptance artifact must be a
  **profiler-grounded mechanism explanation** (where the time goes), not a black-box
  "GPU doesn't naturally win" claim.
- **⚠️ Align resolution**: the 25M bar's competitor render resolution is unknown; our
  `bench_light_single_ms` is **512×256 (L2-resident, upper bound)**. On the same card / scene the
  real GUI default 2048×1024 drops throughput 3.6–5× (see "resolution is a first-class throughput
  dimension"). Align resolution before judging the bar — don't claim the bar is met from a 512×256
  L2-resident number. Use `bench_throughput.py --res-sweep` for the real-resolution comparison point.

### Canonical throughput results (per-machine status: LIVE / ARCHIVED)

> The current authoritative reference numbers. **Cross-hardware numbers are NOT comparable** —
> read within one host block. Historical per-run dumps (dated tables, raw reps, per-effort
> methodology) live in `scratchpad/perf-results-log.md`. GPU steady rate = `drain_aligned`
> `rays_per_sec` (see below); the older scrum-312 res-sweep block reads `multi_wall`.
>
> ⚠️ **"Authoritative" no longer implies "reproducible".** Each host block below is labelled
> **LIVE** or **ARCHIVED** — read that label before using any number as a criterion.

#### ⚠️ Machine status — which of these numbers can still be reproduced

Every number below **was true when measured** and none of them have been changed. What changed is
whether the machine that produced them still exists. Read the status before treating any row as a
regression criterion:

| host block | status | what it means |
|---|---|---|
| **Mac** (Apple Silicon; Metal + legacy CPU) | **LIVE** | machine still in hand → reproducible, usable as a regression criterion |
| **home-wsl** (Linux/WSL2; RTX 5090 D Blackwell + legacy CPU) | **LIVE** | machine still in hand → reproducible, usable as a regression criterion |
| **home-win** (Windows native; RTX 5090 D Blackwell + legacy CPU) | **LIVE** | machine still in hand → reproducible, usable as a regression criterion |
| **dev49** (Linux; RTX 4060 Ti Ada + legacy CPU) | **ARCHIVED — hardware unavailable since 2026-08-11** | frozen record; cannot be re-run, cannot gate anything |
| **win-builder** (Windows; GTX 1070 Ti Pascal) | **ARCHIVED — hardware unavailable since 2026-08-11** | frozen record; cannot be re-run, cannot gate anything |

Two consequences that are easy to miss:

- **There is now a LIVE NVIDIA column** (measured 2026-09-19/20): the replacement box (`home-win` /
  `home-wsl`, one physical machine, RTX 5090 D 32GB / Blackwell sm_120) has been measured under the
  N≥5 CoV protocol — see the two tables below. Before this, the box had produced **zero**
  measurements; the dev49/win-builder columns remain archived (their hardware is gone) and are not
  superseded by the 5090D numbers — read within one host block, not across generations.
- **Do not fill in any further NVIDIA numbers by scaling the archived (or the 5090D) figures by
  TFLOPs, memory bandwidth, or any other spec ratio**; that is fabricated data, not a measurement
  (see the bar note above for why the scaling is invalid here in particular). A column gets
  (re)filled only by re-running `bench_throughput.py` under the N≥5 CoV protocol on hardware
  someone actually has.

#### drain-count-driven canonical · default dispatch · config-default resolution · `drain_aligned` `rays_per_sec` · 2026-07-02

**Context** (task-gpu-bench-drain-aligned-rate + **task-317 render-per-poll fix**): GPU
`benchmark` sets `ray_num="infinite"` and measures exactly N=10 integer drain windows
(`rate_basis="drain_aligned"`), fixing the drain-quantization under-report (explore-315: at the
old finite 20M, CUDA read ~1.19 drains → 5× deflated). Numbers below are the honest steady
`rays_per_sec` at each config's **default resolution** (NOT the scrum-312 resolution sweep — the
two blocks are different metrics/axes and must not be compared row-to-row). N reps per cell with
the ≥15% CoV → N=9 escalation.

> **task-317 re-canonicalization**: the dev49 CUDA + legacy columns below were **regenerated with
> the render-per-poll fix** (commit `ee98065a`). Before it, the `--benchmark` poll loop triggered a
> full sRGB render every iteration, which starved drain-window closure and (on CUDA) let the
> unbounded session trip the 32-bit device PCG ray-index cap → legacy fallback → the pass never
> terminated. Post-fix, CUDA infinite closes in ~1.6 s (8 reps, CoV 0.1–1.8 %). These clean dev49 values
> supersede the pre-fix "首次 run" numbers (which were noisier / partly contended). The
> **win-builder column was re-run with the fixed binary** and came back essentially identical to
> the pre-fix orphan-free run (≤1.5 % delta, within CoV) — confirming the fix does not alter the
> measurement on a machine that did not catastrophically hang (1070Ti's render tax was
> non-catastrophic), and that the ~10 % dev49 delta was old-run noise, not a systematic effect.

| config | dev49 4060Ti CUDA (vs legacy) **[ARCHIVED]** | win-builder 1070Ti CUDA **[ARCHIVED]** | Mac Metal ⚠️(approx) **[LIVE]** | dev49 legacy CPU (5M) **[ARCHIVED]** | home-wsl 5090D CUDA **[LIVE]** | home-wsl legacy CPU (5M) **[LIVE]** | home-win 5090D CUDA **[LIVE]** | home-win legacy CPU (5M) **[LIVE]** |
|---|---|---|---|---|---|---|---|---|
| `bench_light_single_ms` | **130.5 M/s** (12.5×, CoV 0.2%) | 80.7 M/s (0.4%) | ~69 M/s (CoV 11%) | 10.45 M/s | 251.6 M/s (52.1×, CoV 10.8%) | 4.82 M/s (CoV 2.1%) | 437.7 M/s (45.0×, CoV 4.6%) | 9.72 M/s (CoV 1.3%) |
| `ms_multi_crystal` | 22.2 M/s (12.7×, 0.1%) | 13.2 M/s (0.4%) | ~16.7 M/s (8.3%) | 1.74 M/s | 131.0 M/s (33.6×, CoV 6.8%) | 3.90 M/s (CoV 4.4%) | 184.6 M/s (101.4×, CoV 3.2%) | 1.82 M/s (CoV 0.1%) |
| `ms_multi_crystal_complex_filter` | 371.6 M/s (56.9×, 0.8%) | 112.4 M/s (0.6%) | ~24.6 M/s (18% thermal) | 6.53 M/s | 228.7 M/s (39.3×, CoV 17.1%) | 5.82 M/s (CoV 13.3%) | 439.7 M/s (46.8×, CoV 6.0%) | 9.39 M/s (CoV 0.9%) |
| `ms_multi_crystal_filtered_bd` | 591.2 M/s (89.6×, 1.8%) | 158.8 M/s (0.8%) | ~26.7 M/s (8.4%) | 6.60 M/s | 207.5 M/s (32.3×, CoV 11.8%) | 6.41 M/s (CoV 8.5%) | 499.3 M/s (46.8×, CoV 2.5%) | 10.68 M/s (CoV 0.5%) |

**home-wsl/home-win 5090D provenance** (measured 2026-09-19/20): base `origin/main@6f38f1a7`,
default dispatch, N≥5 interleaved (CoV>15% escalates to N=9 per the script's own decision tree —
`ms_multi_crystal_complex_filter` on home-wsl still reads 17.1% after escalation and is
HIGH_COV_THERMAL, kept here as-measured rather than discarded). The two hosts are one physical
machine (WSL2 vs native Windows on the same CPU/GPU, see `doc/testing/machines.md`) — their legacy CPU
columns differ by more than WSL virtualization overhead alone would suggest (`ms_multi_crystal`:
home-win legacy 1.82 M/s vs home-wsl legacy 3.90 M/s, i.e. *slower* natively for this one config)
and are reported as measured, not reconciled.

**Re-measured 2026-09-24, unchanged** (Mac, home-wsl, home-win; `origin/main@b6ed96be` against
the projected-area entry weight change on top of it, both arms rebuilt, arms interleaved with the
order alternated, N=3–8 runs per arm of the harness's own N≥5 medians): every cell's
branch/main ratio is 0.97–1.09, legacy and GPU alike (Mac Metal, measured under other load on
the host, spread 0.99–1.20 — no regression, not a gain either), so no value above was changed; `rays` is the traced count on every route and equals the dealt count (see the
`[BENCHMARK]` note above). One measurement-state fact that run exposed: on **home-win** the
legacy `ms_multi_crystal` and `ms_multi_crystal_complex_filter` cells above (1.82 / 9.39 M/s)
reproduce only on the **first** run after the machine has idled; every later run of either arm
reads **1.62 / 8.64 M/s** (CoV 0.1–0.3%), the same 11% / 8% lower on both arms. The other two
legacy cells and all CUDA cells read the same first and later. Compare against a warm-machine
home-win legacy number only after discarding the first run, or alternate the arm order.

**Key points**:
- **The 5× under-report is fixed.** `bench_light_single_ms` on 4060Ti reads **130.5 M/s** at
  0.2% CoV — matching explore-315's independently-measured plateau (400M-ray wall = 130.2 M/s).
  This *is* the honest steady CUDA rate; the old finite-20M bench read 24.7 M/s (deflated 5×).
- **The infinite `--benchmark` no longer hangs** (task-317): reading `sim_ray_num` via the cheap
  O(1) `LUMICE_GetSimRayCount` instead of the render-triggering `LUMICE_GetStatsResults` removed
  the per-poll sRGB render that starved window closure. dev49 CUDA infinite: 3/3 reps RC=0 ~1.6 s.
- **Locked-clock desktops (CUDA) are the authoritative canonical**: CoV 0.1–2.5% on both the
  4060Ti and 1070Ti. drain-count-driven works identically on Ada and Pascal (sm_61).
- **⚠️ Mac Metal is phase-1 approximate**, NOT canonical. On a Mac *laptop* Metal throughput is
  thermal/GPU-boost dominated and swings ~2× run-to-run (CoV 8–28%); NO N stabilizes it (an
  N-sweep confirmed CoV does not drop monotonically with N — beyond ~N=10 thermal drift over the
  longer measurement *regrows* variance). The Metal figures above are one run's medians; treat
  them as order-of-magnitude only.
- **Re: the old "4060Ti@512×256 = 110 M/s" (scrum-312 res-sweep `multi_wall`)** — not a
  contradiction: that was `multi_wall` at a *fixed 512×256* resolution, a different metric and
  resolution than the `drain_aligned` default-resolution rate here. The drain-count-driven
  130.4 M/s is the honest steady rate and supersedes the finite-bench numbers as the GPU rate
  basis; the res-sweep block below is retained for its resolution-dependence analysis.
- Correctness (unchanged by this measurement-only change): CUDA parity 10/10 @4060Ti + 10/10
  @1070Ti/sm_61; Metal parity intact. Mac G1 gate `test_metal_throughput.py` still green.

#### scrum-312 third-clock canonical · `--res-sweep` · `multi_wall` · 2026-07-01

**Context**: readback decoupled from the trace clock to the display-cadence third clock
(seam-design §4.8). At the real GUI resolution 2048×1024 the readback / per-batch-copy tax is
amortized. `bench_light_single_ms` (light·single-MS, L2/readback dominated), per-resolution
`multi_wall`:

| host / backend | 256×128 | 512×256 | 1024×512 | 1536×768 | **2048×1024** |
|---|---|---|---|---|---|
| dev49 RTX 4060Ti (Ada) CUDA **[ARCHIVED]** | 116 M/s | 110 M/s | 92 M/s | 65 M/s | **39.2 M/s** |
| win-builder GTX 1070Ti (Pascal) CUDA **[ARCHIVED]** | 77 M/s | 69 M/s | 45 M/s | 40 M/s | **33.5 M/s** |
| Mac M-series Metal **[LIVE]** | 28.1 M/s | 30.3 M/s | 31.2 M/s | 35.1 M/s | **32.3 M/s** |
| home-wsl RTX 5090D (Blackwell) CUDA **[LIVE]** | 250.1 M/s | 254.9 M/s | 278.4 M/s | 253.5 M/s | **250.7 M/s** |
| home-win RTX 5090D (Blackwell) CUDA **[LIVE]** | 391.0 M/s | 409.2 M/s | 397.7 M/s | 402.9 M/s | **347.6 M/s** |
| dev49 legacy CPU (baseline) **[ARCHIVED]** | 9.0 M/s | 8.8 M/s | 8.4 M/s | 7.7 M/s | 6.9 M/s |
| Mac legacy CPU (baseline) **[LIVE]** | 5.1 M/s | 4.8 M/s | 4.7 M/s | 4.8 M/s | 4.7 M/s |
| home-wsl legacy CPU (baseline) **[LIVE]** | 4.19 M/s | 4.13 M/s | 4.03 M/s | 4.17 M/s | 4.07 M/s |
| home-win legacy CPU (baseline) **[LIVE]** | 9.63 M/s | 9.65 M/s | 9.71 M/s | 9.63 M/s | 9.69 M/s |

**5090D reads flat, not a knee** (measured 2026-09-19/20, `bench_light_single_ms`, base
`origin/main@6f38f1a7`, N≥5 CoV 4–14%): unlike the Ada/Pascal rows, CUDA throughput does not decline
with resolution across this whole 256×128→2048×1024 range on either home-wsl or home-win — the
2048×1024 XYZ buffer (24 MB) still fits Blackwell's larger L2, so the knee this table exists to show
sits somewhere past 2048×1024 on this card, not inside the swept range. Read the two 5090D rows as
"no knee observed here", not as a replacement point for the Ada/Pascal knee values above.

**Third-clock gain at 2048×1024** (vs the old per-batch drain, interleaved same-binary to isolate
the drain cadence):

| host / backend | old (per-batch) | third clock | gain | mechanism |
|---|---|---|---|---|
| 4060Ti (Ada, 32MB L2) CUDA **[ARCHIVED]** | 28 M/s | 39 M/s | **1.4×** | large Ada L2 → old value already L2-resident; the tax is mainly per-batch D2H readback |
| 1070Ti (Pascal, 2MB L2) CUDA **[ARCHIVED]** | 12.5 M/s | 33.5 M/s | **2.7×** | both L2 overflow + readback tax; third clock removes the readback (L2 residual) |
| M-series Metal (unified memory) **[LIVE]** | 11 M/s | 32.3 M/s | **~3×** | no PCIe readback; per-batch 24MB memset+memcpy (×76 batch ≈ 3.6GB) amortized |

> **⚠️ The L2-size mechanism argument survives; the experiment that produced it does not.** The
> claim "the smaller the L2, the larger the third-clock gain" rests on the Ada-vs-Pascal contrast
> (32MB vs 2MB L2) — and **both** of those cards are archived. There is now exactly one NVIDIA card
> available, so this two-point contrast **cannot be re-run**, on new hardware or otherwise. Treat
> the conclusion as standing on evidence from retired hardware: usable as a mechanism to reason
> with, not as a measurement to re-verify or to gate against.

**Key points**:
- **All three hardware classes (CUDA-Ada / CUDA-Pascal / Metal) confirm the third clock is a
  significant speedup at the real GUI resolution**; the gain scales with how much per-batch
  readback/copy the old value contained.
- **The Metal curve is nearly flat** (28→35 M/s across 6 steps) — the third clock makes Metal
  resolution-robust (the old path's full-frame per-batch memset+memcpy is a real cost at high
  resolution, not just CUDA readback). **Refutes the earlier "Metal unified memory = zero benefit"
  judgment.**
- Correctness: CUDA parity 10/10 @4060Ti + 10/10 @1070Ti/sm_61; Metal parity 14/14 (incl.
  batch-invariance = drain-cadence independence).
- win-builder 1070Ti omits vs-legacy (weak CPU inflates the ratio, read absolute values); the
  `multi_med` column is distorted under the third clock and is deprecated (use `multi_wall`).
- Heavy scene `ms_multi_crystal` (trace-dominated, small readback share) has a modest gain: 4060Ti
  2048 = 14.9 M/s, 1070Ti = 7.3 M/s, Metal ≈ 17 M/s@256 (Mac thermal noise large, still jittery at
  N=9 — needs a stable box to re-measure the canonical).

### macOS

```bash
# Build
./scripts/build.sh -j release

# Benchmark mode (recommended — structured output, no image I/O)
./build/cmake_install/static/Lumice benchmark -f examples/bench_config.json

# Manual mode (info level — with image output)
time ./build/cmake_install/static/Lumice -f examples/bench_config.json -o /tmp 2>&1 \
  | grep -E "Consume profile|Stats:"

# Manual mode (debug level — Consume breakdown)
time ./build/cmake_install/static/Lumice -f examples/bench_config.json -v -o /tmp 2>&1 \
  | grep -E "Consume profile|Stats:"
```

Key output:
- `benchmark`: Two `[BENCHMARK]` JSON lines (single-worker + multi-worker) with per-core
  and parallel throughput data
- Manual mode: `Consume profile` line + `time` wall time → throughput = 10M / wall_seconds

### Windows

Build via CI, then transfer the binary:

```bash
# Download CI artifact
gh run download <RUN_ID> --name gui-test-windows-msvc --dir /tmp/ci-win

# Transfer binary + config to Windows machine
scp /tmp/ci-win/bin/Lumice.exe <windows-host>:<path>/
scp examples/bench_config.json <windows-host>:<path>/

# Benchmark mode (via SSH / PowerShell)
.\Lumice.exe benchmark -f bench_config.json

# Manual mode (PowerShell wall time)
Measure-Command { .\Lumice.exe -f bench_config.json -o . 2>&1 | Out-Null } | Select-Object TotalSeconds
```

### Linux / CUDA (NVIDIA bench box)

> ⛔ **The commands in this subsection are not runnable as written (since 2026-08-11).** They are
> pinned to the `dev49` box (paths, docker image, `/work` mount), which is permanently unavailable.
> The **method** below is still correct and is the point of keeping this section — use the committed
> `scripts/bench_throughput.py` harness, drive it through the `LUMICE_BENCH_*` env overrides, run
> `legacy,cuda` in one session, read median + CoV. Only the host-specific literals are dead.
> A runnable form has to wait until a CUDA toolchain exists on the replacement box.

CUDA throughput was measured on the dev49 bench box (NVIDIA RTX 4060 Ti, Linux,
CUDA docker). For the full two-machine build + parity/correctness recipe (source sync,
docker/BuildTools toolchain, `LUMICE_HAS_CUDA` un-skip gate, parity battery), see
[`gpu-remote-cuda-build-testing.md`](gpu-remote-cuda-build-testing.md).
**Do NOT improvise per-task bench scripts.** Use the committed harness
`scripts/bench_throughput.py` — it already supports CUDA via env overrides, runs
the canonical scene set (including the comparable `bench_light_single_ms`),
confirms GPU routing (a silent fallback to legacy is flagged, not reported as a
GPU number), and reports median + CoV with thermal re-runs.

```bash
# On dev49, inside the CUDA docker (build first: -DLUMICE_CUDA_ENABLED=ON
# -DBUILD_SHARED_LIBS=ON -> build/Release/shared/{bin/Lumice, lib/liblumice.so}).
# Canonical CUDA throughput run (legacy baseline + CUDA, full canonical scene set):
LUMICE_BENCH_BIN=/work/build/Release/shared/bin/Lumice \
LUMICE_BENCH_LIBDIR=/work/build/Release/shared/lib \
LUMICE_BENCH_BACKENDS=legacy,cuda \
  python3 scripts/bench_throughput.py
# Narrow to the comparable light scene only (vs the 25M/s hardware-capability target):
#   LUMICE_BENCH_CONFIGS=bench_light_single_ms
# Idle-gate: dev49 is shared (load often high); take strict throughput numbers in
# an idle window only. Clean up your processes when done (do not leave Lumice /
# detached bench running on the shared box).
```

> ⚠️ **The idle-gate line above assumes a shared box; the replacement box is not shared.** That
> premise (contend for an idle window, never kill someone else's processes) was a property of
> `dev49`, not of benchmarking. Re-deriving the measurement protocol for a dedicated box is out of
> scope here — flagged so nobody carries the shared-box rules over as if they were universal.

#### GPU active% diagnostic (CUDA only — Metal/Mac has no equivalent CLI path)

A throughput number alone cannot tell you whether the GPU is fed or starved.
On a CUDA host, pair the bench with an `nsys` capture to read GPU utilization —
this is the diagnostic that distinguishes a real win from a "beat the CPU while
the GPU idles" false win. ⚠️ The de-risk claim in the next sentence is about the
**retired** dev49 box; the profiler toolchain has to be re-established on the
replacement box before this diagnostic is available again — the *technique* carries
over, the installed-and-verified status does not.
Profiler is already de-risked on dev49 (nsys 2023.4.4 +
ncu 2024.1.1; install + usage recipe in `explore-cuda-step2-derisk/TOOLCHAIN.md`).
active% is **not a hard universal gate** — Metal on macOS has no comparable CLI
active% path, so the cross-platform acceptance criterion stays the absolute
hardware-capability target above; active% is a CUDA-side corroborating diagnostic
for *why* a number is high or low.

```bash
# GPU active% = (sum of cuda_gpu_kern_sum) / wall, from an nsys timeline of one
# representative run. Low active% (e.g. 1–2%) => GPU starved => the throughput
# number is host-bound, not a hardware-capability result.
nsys profile --trace=cuda --stats=true -o /tmp/rep <Lumice ...>   # see TOOLCHAIN.md
```

### Filter OR-summand scaling — no throughput cliff (scrum-filter-form-big-or de-risk, 2026-07-16)

> **De-risk sanity result, NOT a canonical throughput point** (uses synthetic N-summand
> filter configs, not the canonical scene set). Records why raising the device filter
> OR-clause cap from 8 to 4096 is throughput-safe.

Concern: a Complex filter with N OR-summands walks up to N `complex_sub_desc_buf` global
reads per exit (device match). Would large N (256) cause a GPU memory-pressure cliff?

Measured `--benchmark` (`mode:multi` rays_per_sec) across N=8/64/256 summands, filter-only
(no color), per-backend baselines (Metal+CPU on Mac, CUDA+CPU on dev49 4060Ti):

| backend | N=8 | N=64 | N=256 | 256/8 |
|---|---|---|---|---|
| CUDA (dev49 4060Ti) | 419.7M | 91.2M | **754.3M** | 1.80× |
| Metal (Mac) | ~48.7M | 14.8M | **68.5M** | 1.41× |
| CPU (Mac / dev49) | 5.0M / 10.0M | 3.2M / 6.6M | 5.6M / 10.2M | 1.1× / 1.0× |

**No cliff.** On both GPUs N=256 is the throughput *peak* (256 never slower than 8). The
curve is a non-monotonic N=64-trough U-shape on **all four backends including CPU** — since
CPU has no GPU global-memory notion, the variation is raypath-geometry/survival-driven, not
summand-count or GPU-memory. Cross-backend consistency decisively rules out a memory cliff.
Confound (honest): summand count can't be isolated from raypath geometry (more summands ⇒ more
distinct raypaths); the CPU cross-check is what disambiguates. Owner spot-verified CUDA N=8=425M
/ N=256=772M independently. → OR-clause cap 8→4096 is throughput-safe.

### CI Automated Benchmark

Every push triggers a CLI benchmark on all 4 CI platforms (Ubuntu x64/ARM, macOS ARM,
Windows MSVC). Results are collected into a summary table visible on the workflow run page
(`$GITHUB_STEP_SUMMARY`). See `.github/workflows/ci.yml` for details.

The summary table includes hardware context and dual-mode results:

| Column | Description |
|--------|-------------|
| CPU | CPU model (auto-detected at runtime) |
| Cores | Logical core count (`hardware_concurrency()`) |
| Workers | Simulator worker threads used for multi-worker pass |
| Single rps | Single-worker rays/sec (per-core efficiency) |
| Multi rps | Multi-worker rays/sec (parallel throughput) |
| Efficiency | `multi_rps / (single_rps × workers)` — parallel scaling efficiency |

**Note**: `Single rps` is the most meaningful metric for cross-platform comparison, as it
naturally factors in IPC, cache hierarchy, and memory bandwidth without requiring GHz
normalization. `Efficiency` reveals scaling bottlenecks specific to each platform.

### Historical Trend

Benchmark results from pushes to `main` are automatically stored to the `gh-pages` branch
using [github-action-benchmark](https://github.com/benchmark-action/github-action-benchmark).
A Chart.js dashboard is available at:

**https://lovedaisy.github.io/Lumice/bench/**

The dashboard tracks 12 time-series (4 platforms × 3 metrics):

| Metric | Unit | Description |
|--------|------|-------------|
| `<Platform> / Single` | rays/sec | Single-worker throughput (per-core efficiency) |
| `<Platform> / Multi` | rays/sec | Multi-worker throughput (parallel pipeline) |
| `<Platform> / Efficiency` | % | `multi_rps / (single_rps × workers) × 100` — self-referential parallel scaling |

**How to read the charts**:
- **Sudden drops** in Single/Multi rps may indicate code regression OR CI runner hardware change
  (check the tooltip for CPU model)
- **Efficiency** is immune to runner hardware changes — a drop in Efficiency reliably indicates
  a parallel scaling regression (e.g., increased lock contention)
- Alert threshold is set at 200% (performance must drop by >50% to trigger a commit comment)

**Known limitations**:
- History is only stored for `main` branch pushes; feature branch benchmarks appear in the
  per-run summary table but are not tracked historically
- CI runner hardware may change without notice, causing step changes in absolute rps metrics
- The alert threshold is global (same 200% for all metrics); Efficiency regressions below the
  threshold require manual inspection of the chart

### Runtime Tuning Knobs

| Environment variable | Default | Description |
|----------------------|---------|-------------|
| `LUMICE_DISPATCH_RAY_NUM` | **262144** (CUDA) / **32768** (Metal) / 128 (CPU) | task-268.4 knob; the GPU per-dispatch grid size. scrum-268.6 set the Metal default to 32768; scrum-306.2 set the CUDA default to 262144 (both empirical sweet spots). Amortizes GPU kernel launch + per-batch host overhead; small dispatches starve the GPU (512/2048 = 0.2–0.8× legacy, 128 hangs at large ray_num). Set to a power of two for alignment. Applies at server startup; changing mid-run has no effect. Independent of `LUMICE_COMMIT_RAY_NUM` — feed the GPU big without sacrificing GUI cadence. **Resolution-dependent**: the 262144/32768 sweet spots were measured at **512×256**; the optimum shifts up as resolution rises (2048×1024: CUDA ~786K–2M, measured 262144→~1M = 2.25×), because the per-batch readback buffer is 16× larger and needs a bigger dispatch to amortize. Re-calibrate when resolution changes (see "resolution is a first-class throughput dimension"). |
| `LUMICE_COMMIT_RAY_NUM` | 128 | task-268.4: SimData-to-consumer commit granularity inside `ConsumeData`. Smaller commits = finer GUI snapshot cadence regardless of dispatch size. Backend exit-seam path only (legacy CPU SimData bypass the chunker). **⚠️ No-op on the GPU device-fused route (Metal/CUDA, `SupportsDeviceXyzAccum()`==true)**: that path produces `xyz_pixel_data_`, not `outgoing_d_`, so the commit chunker (`server.cpp:809`) is skipped; device readback frequency is set by `LUMICE_DISPATCH_RAY_NUM` (one `ReadbackXyzAccum` per SimBatch), **not this knob**. (Was once mis-used as a "readback-independent" probe — ineffective.) |
| `LUMICE_BATCH_RAY_NUM` | (deprecated) | Backward-compat fallback for `LUMICE_COMMIT_RAY_NUM` only. Pre-task-268.4 this knob doubled as both dispatch and commit granularity. scrum-268: the DISPATCH split is the primary driver for GPU throughput; setting `LUMICE_BATCH_RAY_NUM` now only controls commit cadence, not GPU dispatch size. Prefer the two split env vars above. |
| `LUMICE_TRACE_BACKEND` | unset (legacy CPU) | Trace backend selection: unset = legacy CPU; `metal` = Metal GPU backend; `cuda` = CUDA GPU backend; `cpu_backend` = SoA CPU backend. |
| `LUMICE_DISABLE_DEVICE_GEN` | unset (device-gen ON) | Escape hatch to force **host** root-ray generation on the GPU backends. Device root-gen (GPU PCG root-ray supply) is the **default** on eligible layers (single-crystal-per-ci, `tri_count ≤ 64`). Set this to `1` only for strict-identity parity tests that mirror the host `std::mt19937` stream (which cannot align with the device PCG stream). Read once per backend instance at construction. |

> #### ⚠️ `LUMICE_DISPATCH_RAY_NUM` is a GPU-only knob — never apply it to legacy in a comparison (scrum-306.1/306.4)
>
> `LUMICE_DISPATCH_RAY_NUM` sizes the GPU engine's per-dispatch grid. **CUDA total
> energy is dispatch-invariant** (verified: ΣY = 261.29 M ±0.001% across dispatch
> ∈ {128, 8192, 32768, 131072} on `dual_fisheye_ref`) — i.e. the GPU result is
> correct at any dispatch. **Legacy (CPU) total energy is NOT dispatch-invariant**:
> the same knob (which overrides legacy's `kDefaultRayNum`=128) swings legacy ΣY
> **−5%..+13%** — this is Monte-Carlo variance from per-batch wavelength sampling,
> not a bug (converged at the default 128; see scrum-306.7 in the per-run log).
> Those swings were measured with independent per-batch wavelengths; legacy now
> stratifies them across batches (`WavelengthStratifier`, `src/core/wl_stratifier.hpp`),
> which shrinks the swing at large dispatch but does not remove it (a 1e6-ray run at
> dispatch 131072 still has only 8 wavelengths). The rule below stands.
>
> **Consequence / historical misdiagnosis to NOT repeat**: setting
> `LUMICE_DISPATCH_RAY_NUM=131072` globally to probe CUDA made
> `test_cuda_single_ms_no_filter_parity` report `energy_ratio=0.8922` — this was
> **mis-attributed to a "CUDA exit-cap/cont-cap silent energy loss"** (the original
> scrum-304.3 backlog entry). It is NOT a CUDA bug: the knob leaked into the legacy
> reference run and inflated the **denominator** (legacy_Y), `261.29/292.87 = 0.892`.
> The parity harness now strips `LUMICE_DISPATCH_RAY_NUM` for the `legacy` backend
> (`test/e2e/capi_runner.py`, scrum-306.4) so the oracle stays at its canonical
> default and `energy_ratio` reflects the GPU backend's correctness alone
> (re-verified: @131072 0.8922 FAIL → 1.0063 PASS). `bench_throughput.py` already
> excludes legacy from the dispatch sweep (`DISPATCH_PLAN["legacy"]=[None]`).
>
> **Process lesson**: the 304.3 correctness claim lived only as a backlog one-liner
> with no preserved script → a wrong diagnosis (CUDA) propagated and could not be
> re-aligned. Correctness assertions must land in a tracked doc with a reproducible
> recipe. Reproduce: container `pip install pytest numpy`, `LUMICE_HAS_CUDA=1`, then
> `LUMICE_DISPATCH_RAY_NUM=131072 pytest -m slow test/parity-cross-backend/backend/test_cuda_exit_seam_parity.py::test_cuda_single_ms_no_filter_parity`;
> per-dispatch ΣY split via `bench_work/harness2.cpp` (dev49).

#### Legacy CPU batch size (`kDefaultRayNum`=128): the binding constraint is a scene-dependent ceiling, not a batch count

The knob above sizes the GPU dispatch grid, but on the legacy CPU route the same
`LUMICE_DISPATCH_RAY_NUM` overrides `kDefaultRayNum` (`src/server/server.cpp:142`, consumed at
`server.cpp:1620`) and really does change how many rays each SimBatch hands to the worker pool. A
sweep from 128 up to 8192, on two CPUs (a 16-core x86 box and a 12-core Apple M2 Max) and two
scene families (a light single-crystal single-scattering scene and a heavy multi-crystal
multi-scattering one), found **no batch size that is good for both** — because what binds is a
**handoff-rate ceiling, and that ceiling is itself scene-dependent, moving 4.8× between the two
scenes**:

- The light scene already peaks at **51.8 k batch/s** at the default batch of 128 — it is pinned
  against the ceiling. Raising its batch to 256 drops the rate to 28.0 k, which buys **+16.2% peak
  throughput** *and* a flatter worker-count curve at the same time (best/worst ratio over
  worker counts ≥ 8: 1.59× → 1.24×). That is a strict two-axis win, so 128 is not this scene's
  optimum.
- The heavy scene peaks at only **10.8 k batch/s** — far below the ceiling at every batch tried.
  Raising its batch buys nothing but latency and imbalance, and throughput degrades monotonically:
  256: −15.2%, 512: −24.2%, 8192: −34.5%. Here 128 *is* the optimum, and it sits on the sweep's
  lower boundary.
- On the M2 Max the whole axis barely moves either scene (light −2.6%…+6.8%, heavy −5.9%…+2.0%),
  and unlike the x86 box its worker-count curve is already close to flat at the default batch
  (1.07× / 1.26×, vs 1.59× / 1.41×). On that host the batch-size question is close to moot to
  begin with — which is a reason not to read a Mac-only sweep as evidence that the axis is dead.

**Why `kDefaultRayNum` stays 128.** Moving it to 256 would trade the light scene's +16% for the
heavy scene's −15% — not a net win, just a different scene favored. The constant also doubles as
the default commit granularity (`kCommitCap = env::CommitRayNum(logger_, kDefaultRayNum)`,
`src/server/server.cpp:1324`), so raising it would coarsen the GUI snapshot cadence as a side
effect: its reach is wider than CPU throughput alone. (The light scene's handoff-rate ceiling in this sweep is the same
queue-synchronisation wall the next section separates from the batch size, so the sweep's
"no size is good for both" is now answered by splitting the grains rather than choosing one.) (Pointer, not a finding of this sweep: the
worker count sits on a separate axis from batch size and is capped independently by
`ServerImpl::AutomaticWorkerBaseAndCap()`, `src/server/server.cpp:269`.)

**The batch size has a hard floor below 40 rays, and the failure mode is a crash, not a slowdown.**
`LUMICE_DISPATCH_RAY_NUM` ≤ 32 on the light scene family faults deterministically inside
`RayBuffer::DupOverflowSlot` (`src/config/sim_data.cpp:158`), on both platforms: on x86/Linux
every run at 8/16/24/32 died with SIGSEGV and every run at 40/48/64/96/128 was clean; on
arm64/macOS 16 and 32 gave SIGSEGV and 8 gave an abort, again with ≥ 40 clean. The heavy scene
runs fine at those same batch sizes (8/16/32/64 all green), so this floor is scene-dependent too.
Today the user-facing exposure is zero (the default is 128 and nothing ships a smaller one), but
any proposal to lower the batch is blocked by it, and a sweep that walks below 40 will die rather
than report a number.

*Update (2026-12-26): this floor no longer exists.* The fault was a zero-margin sizing of the
hit-loop buffer pair, since closed by `ResetHitLoopBuffers` (guarded by
`test/regression-sentinel/test_raybuffer_overflow_slot_crash.py`). The function named above,
`RayBuffer::DupOverflowSlot`, has since been retired together with the recorder's overflow arena —
a recorder is now a single self-contained value — so the named site no longer exists. The
paragraph is kept as the record of that sweep.

#### CPU worker handoff grain (`kCpuHandoffBatches`=16): one queue handoff per 16 physics batches

The "handoff-rate ceiling" the section above found is a queue-synchronisation wall, and it is now
cut loose from the physics batch rather than traded against it. Before the split, every 128-ray
physics batch was one trip through both queues: the producer's `Queue::Emplace` + `notify_one` on
`scene_queue_`, a worker's `Get`, the worker's `Emplace` + `notify_one` on `data_queue_`, and the
consumer's `Get` (`src/util/queue.hpp`; producer `ServerImpl::GenerateScene`, worker
`Simulator::Run`, consumer `ServerImpl::ConsumeData`).

**The mechanism.** On the Linux reference (WSL2, x86-64-v4 engine), `ms_multi_crystal_filtered_bd`
at 40M rays read 5.4 / 11.6 / 7.1 / 4.0 M rays/s at 4 / 10 / 16 / 32 workers, with 5.8 / 3.7 /
12.1 / 22.6 s of system time. Per-thread `/proc` counters and repeated `gdb` snapshots at 16
workers: the producer thread spent 77% of its time in the kernel, parked inside
`pthread_cond_signal` (glibc's `__condvar_quiesce_and_switch_g1`), while 51 of 128 worker samples
were waiting on `scene_queue_`'s condition variable and another 24 on its mutex — the workers were
starved by the one thread feeding them. At 10 workers the producer was instead parked on its own
backpressure wait (the queue was full) and the only contention was on `data_queue_`'s mutex. The
system is bistable: while the queue stays non-empty no worker waits and a notify costs nothing;
once batches turn over faster than the single producer can hand them out, workers start waiting,
every notify becomes a real cross-CPU wakeup (a futex syscall, expensive under WSL2), and the
producer slows further. The knee sits where the handoff rate — workers × rays/s per worker ÷ 128 —
meets that ceiling, which is why it moved with the ISA engine (faster rays, lower knee) and with
the entry-rejection rate (cheaper batches, lower knee). Raising `LUMICE_DISPATCH_RAY_NUM` to 2048
removed it at once (16 workers: 22.6 M rays/s, 0.8 s system time) — but that changes what is traced,
which is the whole of the section above.

**The fix: two grains.** `SimBatch::ray_num_` is the handoff; `SimBatch::physics_ray_num_` is the
physics batch. On the CPU route the producer hands out `kCpuHandoffBatches` SimData's worth per
SimBatch (physics batches × wavelengths, so a discrete spectrum gets fewer physics batches per
handoff); the worker traces them back to back as 128-ray physics batches, each exactly the batch it
replaces — its own wavelength draw, its own ray-allocation snapshot, its own SimData — and hands the
SimData to the consumer with one `Queue::EmplaceMany` at the end of the handoff, or earlier once the
oldest has waited 5 ms (`Simulator::kPendingSimDataMaxAgeMs`). A single worker therefore consumes
the same RNG stream in the same order: seeded renders are byte-identical before and after (raw
`npy` accumulators on six scenes, two of them adaptive ray allocation). The GPU route is unchanged
(one physics batch per handoff). `LUMICE_CPU_HANDOFF_BATCHES=1` restores the old one-handoff-per-batch
behaviour and is the escape hatch.

**The in-flight ceiling has to move with it**, because it is counted in SimData and one handoff now
produces sixteen. A fixed 128 handoffs' worth (the old 128 × 16) is too deep: when the single
consumer thread is the bottleneck the whole ceiling sits in `data_queue_` as a backlog of SimData the
consumer reaches long after another core wrote them — a 2048×1024 scene at 10 workers lost 10% and a
five-wavelength scene at 32 workers held 949 MB instead of 63 MB. The ceiling is now one handoff in
progress per worker plus a queue of `kQueuedHandoffsPerWorker` per worker, with the producer woken
once half that queue has been taken, and never below the GPU-route pair (128 / 64 SimData, which is
what keeps the escape hatch faithful). The queue depth is per OS, because the two measured OSes want
opposite depths at the same worker count: under WSL2 a wakeup is the expensive operation, and a
quarter handoff per worker starved 32 workers (a five-wavelength scene −17% against one per
worker); on native Windows the wakeup is cheap and one per worker instead cost its consumer-bound
scenes 5–6% at its default 32 workers, which a quarter per worker recovers. So: Windows 0.25,
everything else 1.

**Measured** (render with explicit `--workers`, the two arms interleaved; Linux = WSL2 v4 engine,
5 reps, `/usr/bin/time`; Windows = native clang-cl v3 engine, 3 reps; M rays/s, median):

| scene | Linux W10 before → after | W16 | W32 | Windows W32 (its default) before → after |
|---|---|---|---|---|
| `bench_light_single_ms` | 10.68 → 14.29 | 4.29 → 14.49 | 4.03 → 15.56 | 17.16 → 17.54 |
| `ms_multi_crystal` | 2.69 → 2.77 | 3.91 → 3.94 | 2.75 → 3.39 | 2.18 → 3.27 |
| `ms_multi_crystal_complex_filter` | 10.08 → 12.95 | 5.60 → 18.69 | 4.59 → 21.62 | 22.17 → 22.56 |
| `ms_multi_crystal_filtered` | 10.64 → 13.74 | 5.05 → 19.90 | 4.61 → 22.54 | 23.89 → 23.81 |
| `ms_multi_crystal_filtered_bd` | 11.06 → 15.34 | 6.87 → 22.10 | 4.68 → 26.67 | 25.34 → 27.27 |
| 2048×1024 single-scattering | 8.87 → 8.87 | 4.08 → 9.30 | 3.71 → 8.62 | 9.28 → 10.57 |
| 512×256 single-scattering | 10.59 → 12.02 | 4.58 → 13.79 | 3.90 → 13.51 | 15.10 → 15.30 |
| five-wavelength fisheye | 12.35 → 14.54 | 15.29 → 16.78 | 15.15 → 18.18 | 20.52 → 20.21 |

Linux system time at 16 workers fell from 3.5–21 s to 0.4–1.8 s per run, and one worker got 18–27%
faster (the per-batch handoff was paid even there). What it costs: peak RSS at 16 workers is 1.1–2.2×
what it was (at most 225 MB, the 2048×1024 scene; 1.3–2.9× and at most 460 MB at 32), the price of
keeping one queued handoff per worker; and the time from the first queued batch to the first SimData
the consumer sees is unchanged (19–25 ms either way at 16 workers), which the 5 ms early hand-over is
there to guarantee for scenes heavy enough that a whole handoff would take longer. On Linux, 16 workers now beat 10 on all eight
scenes and 32 beats 10 on seven. macOS (M2 Max, 12 cores, 4–12 workers) moved −2.3%…+4.4%,
nothing past noise at its default of 10.

**What is left, and why it is not this wall.**
- *A single consumer thread still caps the heaviest-to-consume scenes.* The 2048×1024 scene is flat at
  ~9 M rays/s from 10 workers up, and at 32 workers on Linux reads 0.97× of 10: its consumer thread is
  at 85% / 89% / 96% CPU at 10 / 16 / 32 workers while the workers are 56% / 32% busy at 16 / 32, and
  system time stays near 1 s. More workers cannot help a serial consumer, and at 32 they share its
  physical core through SMT.
- *Native Windows below its default worker count.* Windows never had the wall (its wakeups are
  cheap), so it only pays for the split: −2…−5% at 4–16 workers on several scenes, and −11.5% on the
  2048×1024 scene at 4 workers. Most of the latter is the consumer's core idling between the now 16×
  rarer wakeups — with processor idle states disabled the gap shrinks to −3.2% — and it steps in
  between 8 and 16 SimData per handoff (8 reads 0.99×). The remaining few percent appear for 8 and 16
  alike and are not pinned to a cause. At the 32 workers Windows ships, every scene measured is
  within −1.5% or better (up to +50%).
- Every "Linux" number here is WSL2, not native Linux ("Measurement discipline").

**GPU device root-gen (scrum-260)**: on the GPU backends, root rays (orientation / direction /
entry point) are generated on-device via a counter-based PCG stream keyed by
`(gen_seed, gen_ray_base + tid)`, replacing host pre-generation + upload. This is the default
path; statistical equivalence vs legacy is validated by the slow-e2e parity harness
(`ds_corr ≥ 0.99`). The device-gen ON/OFF throughput characterization (Metal, phase-1) — device-gen
is a net loss for single-crystal single-MS at the default batch and a net gain for multi-crystal
multi-worker, with strong wins only at large batch — is recorded in `scratchpad/perf-results-log.md`.

## 2. GUI Perf Test (Hidden Window, No VSync)

Automated GUI test driven by ImGui Test Engine. Uses a hidden window with `swapInterval(0)`,
so it **does not reflect real display/VSync overhead**.

By default, the perf test applies a 16ms frame rate limit (matching the real app's
`kTargetFrameTimeMs` fallback) to produce realistic baseline metrics. Use `--no-frame-limit`
to disable this for raw unlimited-FPS comparison.

Two scenarios:
- **steady_state**: 2 seconds of accumulation — measures rays/sec + texture FPS
- **slider_drag**: 5 seconds of alternating parameter changes — measures rays/sec, frames, restarts
  and upload counts (first_upload delay and per-upload rays CV come from log analysis, not from
  this scenario)

### Diagnostic Flags

| Flag | Default | Description |
|------|---------|-------------|
| `--visible` | off | Show the GLFW window (for display/DWM testing) |
| `--vsync` | off | Enable VSync (implies `--visible`) |
| `--frame-limit` | on | Apply 16ms sleep-based frame rate limit |
| `--no-frame-limit` | — | Disable frame rate limit for raw throughput |
| `--main-loop-commit` | off | Call `CommitConfig` in the main loop (faithful to real app) |
| `--log-panel` | off | Show the log panel during test |
| `--dorun-delay <ms>` | 0 | Add artificial delay to `DoRun` (simulate slow environment) |
| `--skip-calibration` | off | Skip startup quality threshold calibration |

### macOS

```bash
# Build test targets and run correctness before timing
./scripts/test.sh quick

# Run perf tests only (PERF output and server logs both on stderr)
./build/Release/static/bin/gui_test --filter perf_test \
  > /tmp/perf_stdout.txt 2>/tmp/perf_stderr.txt
grep "\[PERF\]" /tmp/perf_stderr.txt

# With debug level (adds ConsumeData per-batch + Consume profile)
./build/Release/static/bin/gui_test --filter perf_test --log-level debug \
  > /tmp/perf_stdout_debug.txt 2>/tmp/perf_stderr_debug.txt
grep "Consume profile" /tmp/perf_stderr_debug.txt
```

**Note**: PERF results and the engine's server logs are both on **stderr** (the engine's console
sink writes there; stdout carries only the test harness's own summary), so one `2>` capture holds
both and the `[PERF]` / `Consume profile` greps read the same file.

### Windows

```bash
# Transfer GUI test binary from CI artifact
scp /tmp/ci-win/bin/gui_test.exe <windows-host>:<path>/

# Run (PowerShell, must use --filter to avoid crash on non-perf tests)
$proc = Start-Process -FilePath ".\gui_test.exe" `
  -ArgumentList "-nopause","--filter","perf_test" `
  -NoNewWindow -Wait `
  -RedirectStandardOutput "perf_stdout.txt" `
  -RedirectStandardError "perf_stderr.txt" `
  -PassThru
Write-Host "Exit code: $($proc.ExitCode)"

# View results
Get-Content perf_stderr.txt
```

**Known issue**: Running the full GUI test suite on Windows via SSH causes an ACCESS_VIOLATION.
Use `--filter perf_test` to run only the performance tests, which work correctly.

### Complete procedure

Run twice per platform:
1. Without `--log-level` (info default) — for accurate throughput numbers
2. With `--log-level debug` — for Consume profile breakdown

## 3. GUI Manual Test (Visible Window, VSync)

Reflects real user experience. Requires a display environment with a visible window.

### Procedure

1. Launch the GUI application (macOS: double-click .app, Windows: run .exe directly)
2. Load configuration, click Run
3. **Steady-state test**: Wait ~5 seconds for accumulation, observe rays/sec
4. **Drag test**: Drag crystal height slider continuously for ~10 seconds
5. Enable file logging (GUI Log panel → Enable File Log)
6. Analyze the log file with the analysis script

### Remote Windows Testing

For Windows testing without physical access, use the watcher-based remote workflow.
See [Windows Remote Testing Guide](windows-remote-testing.md) for setup instructions.

```bash
# Run GUI perf test on Windows with VSync
./scripts/win_remote_test.sh /tmp/ci-win/bin/gui_test.exe \
  --filter perf_test --vsync --log-level verbose
```

### Comparison

| Condition | GUI Perf Test | Manual Test |
|-----------|--------------|-------------|
| Window | hidden (default) / visible (`--visible`) | visible |
| VSync | off (default) / on (`--vsync`) | on (system default) |
| Frame limit | on (default) / off (`--no-frame-limit`) | on |
| Input | automated (ImGui Test Engine) | manual (slider drag) |
| Reproducibility | high | low (human variance) |
| Reflects real UX | partially (with `--visible --vsync`) | yes |

## 4. Log Analysis Script

`scripts/analyze_perf_log.py` parses GUI/Poller log files, detects operational phases
(STEADY / DRAG / PAUSE), and reports per-phase performance metrics.

```bash
# Text output (compare multiple files)
python scripts/analyze_perf_log.py log1.log log2.log

# With visualization (PNG plots)
python scripts/analyze_perf_log.py -p log1.log log2.log

# Filter time range (seconds from log start)
python scripts/analyze_perf_log.py --from 2.0 --to 8.0 log.log

# Output plots to specific directory
python scripts/analyze_perf_log.py -p -o /tmp/perf_plots log.log
```

Key features:
- Phase detection: STEADY (hardware throughput), DRAG (interaction responsiveness), PAUSE (recovery)
- Per-cycle metrics: first upload delay, upload rays, commit latency
- First upload split: commit latency + gate wait decomposition
- Comparison table and CDF plots when multiple files are provided

## Scene input to observed desktop preview (opt-in)

GalliumBoride's [71a5a06d09](https://github.com/GalliumBoride/Lumice/commit/71a5a06d097a9b2c6d805d368140994140c7d684)
proposes block conversion and packing for XYZ uploads. A strip conversion speedup alone does
not establish picture delivery. `presented_preview` measures that missing boundary without
adding production instrumentation or a default CI timing gate.
GalliumBoride's scheduling proposals [654aca5aec](https://github.com/GalliumBoride/Lumice/commit/654aca5aec05b9aa2951f53bb536eca7ebcc08c3),
[3c180c3d7a](https://github.com/GalliumBoride/Lumice/commit/3c180c3d7a28ade1ec13dee99b6fb5d5e8193f90)
and [5e759119f6](https://github.com/GalliumBoride/Lumice/commit/5e759119f61ff0e0e8cad54a0a71128fbd2a20ef)
also require this distinction when evaluating polling, live-edit commits and the first GPU window.

Run a Release `gui_test` in an existing, unobscured native desktop session with capture
permission already granted. On Windows use the physical-session watcher and the shared-host
lease in [the Windows guide](windows-remote-testing.md) and [machine registry](machines.md).
SSH, a hidden window, software rasterization, fixed dt and a GPU fallback are not valid
presentation evidence. The probe fails if its active trace backend is CPU or has fallen back.
macOS uses an on-screen CoreGraphics desktop capture; Windows uses the composed desktop DC.
Neither reads a window's backing image or `GL_FRONT` as a substitute for composition.

```bash
# CONFIG must name an ordinary, mono-XYZ Sun or Lamp scene with infinite rays and a
# GPU-supported source lens (for Metal: dual_fisheye_equal_area or rectangular).
# Use a fresh absolute OUTPUT directory for every process. Preserve CONFIG with the results.
LUMICE_PRESENTED_PREVIEW=1 LUMICE_PERF_METAL=1 LUMICE_PERF_CONFIG="$CONFIG" \
  ./build/Release/static/bin/gui_test --filter presented_preview \
  --visible --vsync --main-loop-commit --export-dir "$OUTPUT"
python3 scripts/analyze_presented_preview.py "$OUTPUT/presented-preview.jsonl"
```

The case drives the product text input and slider through ImGui Test Engine IO. Sun uses
altitude; Lamp uses ground distance over its ordinary 0–100 m track. A smooth three-second
sweep ends with one distinct pointer position, then button release. This measures synthesized
GUI input admission, not mouse hardware or OS event-queue latency. The optional test-only
`LUMICE_PRESENTED_INPUT` / `LUMICE_PRESENTED_TRACK` override item paths for another editor.
On Windows use a CUDA-enabled binary and set `LUMICE_TRACE_BACKEND=cuda` for the benchmark
process. Use the same paths, configuration, window geometry, binary build flags and observer in each
arm. Alternate Release arms and retain repetitions; report host load throughout each run,
actual GL renderer, actual trace backend, executable hash, revision, patch and exit status.
An instrumented observation on a contended host is diagnostic evidence, not an optimization
claim. Repeat representative 1024×512 and 2048×1024 source sizes for both light sources.

The raw JSONL separates these facts:

- `input_consumed` (character queue and button state), input/drag/release events and `commit_begin` / `commit_end` bracket GUI
  input and successful scene commits; deferred commit attempts have their own event. Response
  clocks start at admitted text/button IO; automation-helper gesture times are reported separately.
  Evidence version 2 also records intended final pointer coordinates, each input's pre-widget
  control value and a matching `editor_state` after widgets/effect reconciliation. The final
  scene is the first successful commit begun after the held target IO actually changed that
  control, with the same applied value in commit begin/end and the released scene. An earlier
  pending drag commit cannot acknowledge the final pointer request. A helper-return epoch
  prediction is not used to identify the final scene.
- An independent renderer uploads the retained source pixels and projects the expected
  picture. The probe compares this against the default framebuffer after the shared product
  render pass. A stale live texture or skipped canvas draw cannot become its own reference.
- `draw` carries the source epoch/serial, expected and actual RGB signatures and instrument
  cost. `desktop` records swap return separately from native capture begin/end and associates
  the observed pixels against the entire earlier draw history. Blank/old pictures, unmatched
  pixels and ambiguous epochs cannot acknowledge a new scene. Nearly identical serials are
  explicitly unidentifiable, rather than attributed to the newest upload.
  `drawn` retains the product canvas before fault injection; `submitted` records the actual
  default-framebuffer pixels after any old-canvas override. Overridden source frames and
  draws without a recorded swap are excluded from presentation history. Recovery requires a
  matching valid submission drawn after the override expired, rather than borrowing a hidden
  new source rendered during the hold.
- The analyzer's per-commit `coverage` describes recorded boundaries: `no_recorded_draw`,
  `only_overridden_draws`, `no_recorded_swap`, `possible_identity_only`, `unmatched_desktop`
  or `observed`. Counts retain all draws, unoverridden draws and their recorded swaps, possible
  observations, epoch matches and observations with a unique serial. Possible identities
  come from the independent pixel replay, including conflicting epochs; recorded match
  claims do not establish identity. An epoch match may still have an ambiguous serial.
  `first_draw_after_commit_ms` includes reference rendering/readback instrumentation.
  These categories localize missing evidence; a missing draw does not prove that the
  simulator produced no frame, and an unmatched capture does not prove a dropped frame.
- `observation_by_phase` pairs reference/readback, capture and association/evidence costs
  within each frame before summarizing their sum. It also reports capture intervals within
  each phase. Summing independently computed percentiles would not give a paired cost.
  The accounted sum excludes swap waiting and uninstrumented work; it is neither total UI
  frame time nor the overhead relative to an uninstrumented process. Separate these costs
  from polling delays before attributing a responsiveness change to a cadence adjustment.
- To localize an epoch with no draw, a separate diagnostic must join result-frame acquisition,
  quality/content admission, immutable publication, GUI snapshot reception, upload acceptance or
  rejection, and the next successful commit by epoch and serial. A publication after the last
  GUI read but before a new commit can fail the current-epoch ownership gate without ever
  being drawn.
  Record unknown producer-readiness times and unpolled epochs; an acquisition timestamp does
  not establish when the producer first made the frame available.
- Resource comparisons need separate unchanged, sustained-edit and stopped-idle windows, with
  CPU, OS wake counters and ray deltas sampled at the same boundaries. Ray counters reset at
  restart: sum valid per-epoch deltas or retain epoch-owned pre-restart totals, never subtract
  counters belonging to different epochs. Exclude invalid carry-forward stats and report boundary
  sampling skew; unobserved final batches remain unknown. Include a separate
  idle window without the desktop observer to expose its process cost; neither window measures
  WindowServer work or establishes uninstrumented responsiveness.
- `upload_bench` alternates seven staged and seven client-memory uploads of real retained
  scene data. Scale scan and contiguous quantization are timed separately; complete upload
  includes a signalled GPU fence after the call, with an untimed drain before each sample.
  Both paths are warmed first, use one fixed retained frame and a separate renderer, and cannot
  overwrite the live preview. Contiguous quantization is a kernel measurement, not a timing of
  the production per-pixel strip packing loop.
  Failed upload/fence boundaries invalidate the sample. The submit cost already includes
  scale, strip conversion, packing and staging; do not add the separate conversion timings
  to it. This isolated phase is excluded from interaction timings.
- The sensitivity arm retains the old canvas for at least 400 ms **after a new source uploads**.
  Production simulation, commit and upload counters keep advancing. No observation during
  that hold may acknowledge the new picture; the changed desktop must be recognized after
  the hold ends. Pure oracle tests also cover blank frames, wrong epochs and delayed pixels.

The image witness is the central 65% of each canvas dimension, inside the source lens and
away from panel chrome. It uses 32×24 spatial RGB means, with a 4-code-value RMS association
tolerance and a change exceeding twice that tolerance. These are picture-association checks,
not byte-exact visual parity. Signal requires spatial variation within an RGB channel, so a
uniform coloured clear is rejected too. Full ROI PNGs accompany initial and changed observations; the
JSONL retains every signature, including rejected captures. An occluding window, colour
management or content too similar to identify must yield missing/ambiguous evidence. The
existing preview/export and `.lmc` parity tests remain the byte-level rulers.

A normal scene-change phase precedes the independent stale-canvas injection. Injected-delay
commits are retained in the raw coverage table and excluded from ordinary latency percentiles.
The analyzer independently associates each desktop sample against only the draw history
available at capture time, checking source/actual-draw agreement, spatial signal and cross-epoch
ambiguity. A candidate must agree with the desktop within tolerance in both its reference and
actual submitted pixels. Any earlier non-overridden swapped submission whose reference or
submitted pixels agree with the desktop remains a possible source, even if its draw is invalid;
conflicting epochs veto the match and conflicting serials prevent a unique source claim. All
possible sources are marked seen, including observations with no unique epoch match. Admitted
scene text must precede its target commit, followed in order by draw, swap return and capture.
Scene and final response require both reference and observed pixels to differ from
the respective pre-input/pre-drag picture by more than twice the association tolerance. An
early identifiable but weakly changed frame cannot start the response clock. Qualifying pixels
captured before an input helper returns still count. Held desktop signatures are checked against
the old reference and newly drawn source independently of the recorded verdict or upload counter.
The run also requires a matched delayed-target picture after the hold expires, multiple matched
steady observations over a positive interval, admitted pointer movement with the button down and
a drag commit, plus seven alternating fenced uploads through each upload path. Missing stages
refuse the summary; individual unobserved drag epochs remain in the coverage table.

The analyzer reports commit coverage, unobserved epochs, distributions for observed commits,
meaningfully changed picture throughput, scene input response and release-to-final response.
Useful steady throughput requires a source identity `(epoch, serial)` absent from every earlier
observation's possible sources, across all phases, and changes exceeding twice the association
tolerance in both matched source and desktop signatures. Earlier observations without a unique
match still retain all possible identities; resolving one during steady measurement adds no new
source. The first matched steady sample is the pixel baseline and contributes no change, even
if its identity was already observed. The denominator is the full `steady_begin` to `steady_end`
interval, including gaps between captures. Repeated source
captures, accumulation updates below that threshold and desktop capture noise add no useful
pictures. Near-identical serials cannot prove a newly delivered source. Version 1 traces lack
the final-input/editor and post-override submission witnesses and are refused; retain them as
historical evidence and collect new traces rather than synthesizing missing observations.
Here final means the first identifiable picture of the released scene; infinite accumulation
continues. ROI association does not establish whole-canvas byte parity or simulation convergence.
It refuses incomplete runs, GPU fallback, failed fences and ineffective stale-display probes.
Unobserved/coalesced drag epochs stay visible beside latency distributions; an observed-only
percentile is not a guarantee for every input. Desktop capture completion is an **upper bound
on observed composition**, not an exact presentation timestamp, swap completion, display
refresh timestamp or physical scanout. A final picture already observed before button-up reports zero release delay
and an explicit flag. Independent reference uploads/export rendering, readbacks, native capture, association
and evidence writing perturb timing. Inspect their recorded cost; this instrument must be
identical in comparative runs. Initial context/window creation is outside the probe, so its
initial-commit events do not measure cold application launch.

For a comparable scheduling experiment, retain the same ordinary infinite-ray configuration,
observer, native desktop protocol and measured interval in both arms. Verify that useful changes
continue throughout that interval before using this metric to compare scheduling. Controlled
changing-source sequences in `test_presented_preview.py` establish analyzer sensitivity, including
known counts over two- and four-second intervals; they are deterministic fixtures, not native
observations. A naturally converged or ambiguous native interval with zero useful changes cannot
decide a scheduling benefit. Report composed desktop observations, submitted source identities,
meaningful changes and simulation ray throughput separately: a new submitted serial may have
unchanged pixels, and continued simulation need not produce identifiable picture changes. Use
the engine throughput measurements above for rays per second; this analyzer does not infer it.

This measurement change retains the production codec and upload implementation. The complete
upstream proposal is not bit-equivalent to the existing scale computation on Apple Clang 16
at `-O3`: `[2,0,0,0,0,0,0, signaling-NaN(0x7f800001)]` produces scale 1 with the existing
`std::fmax` reduction and 2^-14 with the proposed lane reduction. Quiet NaN behaves differently
from signaling NaN here. A future optimization must explicitly resolve this platform-dependent
numeric contract and demonstrate complete-upload/presentation benefit; local MSVC conversion
gains alone do not authorize adoption.
