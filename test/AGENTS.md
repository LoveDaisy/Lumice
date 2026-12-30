# AGENTS.md — test/

Operating rules for the test tree. Repo-wide rules live in the root `AGENTS.md`;
design reasoning, measurements and the test-organization spec live in
`doc/testing/testing-architecture.md`. This file holds what you need while
*working in* `test/`: placement gates, isolation discipline, shared-library
plumbing, and the reference-regeneration workflow.

## Where a new test goes

Presenter rules belong in `test/unit-correctness/presenter/`, registered in
`unit_correctness_test` and linked through the framework-independent
`lumice_presenter_obj`. They must build and run with `BUILD_GUI=OFF` as well as ON.
Keep input/output, state-transition and rule matrices here. `gui/functional` owns
distinct ImGui/GL wiring defects: event routing, frame publication, clipping and
rendering. Do not re-assert Presenter matrices by scraping DrawLists; add a GUI
case only when a concrete wiring defect can escape the Presenter contract.
Shared Analyze/Inspector fixture setup lives in `test/gui/analyze_test_helpers.hpp`.

Chain length (how many `src/gui/` units a proposition needs) and mechanical need
(rendered frame / synthesized input) are independent axes — the full argument is
`doc/testing/testing-architecture.md` §1/§2/§5. Rule of thumb for a new
`src/gui/` test:

- needs a rendered frame or an `ImGuiTestContext` → `gui_test` (`test/gui/`)
- needs ≥2 collaborating units but no mechanics →
  `composition_correctness_test` (`test/composition-correctness/gui/`, CTest
  LABEL `composition-correctness`)
- a single unit's pure logic → `gui_unit_test` (or `unit_correctness_test` if
  header-only) — both under `test/unit-correctness/gui/`, shared CTest LABEL
  `unit-correctness`

Link boundary, not a layer boundary: the `gui` half of unit-correctness is
split on "does the case call into `file_io.cpp` / `user_defaults.cpp`?" —
`gui_unit_test` links `lumice_gui_obj` with no window, no GL context and no
ImGui test engine, so its cases run in CI on every platform that builds the
GUI. `composition_correctness_test` links `lumice_gui_obj` + `lumice_presenter_obj` + `lumice_obj` (the
CMake-commented cross-layer oracle exemption) and is not split further — every
case there already needs `lumice_gui_obj`.

Gate, not a rule of thumb, for cases you add: `scripts/check_new_gui_tests.py`
(diff-scoped; CI `new-refs` job vs merge-base, pre-commit on the staged diff).
It rejects a newly registered `TestFunc = [](ImGuiTestContext* …)` when the
parameter is anonymous (including the commented-out-name form) or named but
only mentioned through `IM_UNUSED(<name>)` — both are an explicit statement, by
the compiler or by the author's hand, that the case does not drive the GUI.
There is no inline exemption: if a new case genuinely needs a frame but happens
not to touch `ctx`, make it drive `ctx` (`ctx->Yield()` is the frame pump).
What it deliberately does not reject (`TestFunc = SomeNamedFunction`, named
parameters never referenced and never `IM_UNUSED`-marked, pre-existing cases,
pure renames) and the full rule statement live in the script's docstring.

Fourth diff-scoped checker, same "the checker is the rule" discipline:
`scripts/check_loop_fatal_asserts.py`. Scope is `test/` broadly. In a scope
that executes repeatedly, a non-terminating error report (gtest `ASSERT_*`,
fatal `IM_CHECK*`, non-fatal `IM_ERRORF`) must not be followed by code that
keeps driving the same test context. Full rule statement and the four
defect-shape generalizations: the script's docstring and
testing-architecture.md §4.9.

Fifth diff-scoped checker, same discipline: `scripts/check_new_test_tus.py`.
An added test TU is a diff-added file under `test/` with suffix
`.cpp`/`.cc`/`.mm`/`.cu`; beyond the free quota of five per PR the additions
must be covered by entries the same diff appends to the append-only ledger
`test/tu_cost_ledger.json` — the checker mechanically verifies
append-only-vs-base and cross-checks the declared sum against the diff's
actual added count (empty-set exempt, so steady-state small PRs keep the free
quota), making `claimed` a verified assertion rather than a self-report.
Entries never carry across PRs, and merged entries are immutable until an
owner-decided amendment channel exists. The second half is notice-only: a
touched header whose depfile closure reaches 150 TUs is named in a `::notice`
on the `build` job's Ubuntu x86_64 judging leg (it needs `--deps`, so
pre-commit carries the TU half only) — enforcement strength matched to event
frequency (quota-exceeding PRs ~3%, hub touches ~25%). Calibration numbers
and the ledger contract: the checker's constants and testing-architecture.md
§7.9. A threshold change is a re-calibration (constant comment + §7.9
together), never a silent bump.

Waiting-gate shape, before you write one that polls: a wall-clock gate whose
predicate samples a TRANSIENT (narrower than the sampling interval — an
executor's running token is the measured instance) must judge a recorded
edge, not the sample, and its budget is a safety net, never the criterion;
level polling stays correct for states that persist once true. The rule, the
measured case, and the observation-transport pattern:
testing-architecture.md §4.12.

## Platform matrix and the llvmpipe leg

- CLI, core, and unit-test flows stay cross-platform.
- `gui_test` is **built on three platforms and run on one**: the
  `Ubuntu x86_64` CI leg supplies a display with `xvfb-run` + Mesa's llvmpipe
  and runs only the `modal_layout` and `defaults_panel_layout` reference
  groups there (a **positive** filter — the binary's other ~36 categories,
  every `functional/` case and the entire `parity/` tag among them, are
  evaluated on a developer machine and nowhere else).
- Which groups may run under a software rasterizer is a measured fact, not a
  preference. Before widening the CI filter, and before dispositioning a
  visual-regression failure, follow the checklist in
  testing-architecture.md §4.6 — and read its machine caveat (the numbers were
  measured on an arm64 proxy for the amd64 runner), not just the table.
- `test/gui/parity/` has **no CI job today**: the llvmpipe leg's positive
  filter does not include it and the `E2E Slow` legs build
  `-DBUILD_GUI=OFF`, so `./scripts/test.sh {quick,full,pr}` on a machine with
  a GL context is the only place either parity fixture is ever evaluated
  (mechanism and measured cost of changing that: testing-architecture.md §7.5).
- Windows physical-desktop validation uses `scripts/win_remote_test.sh` with
  `scripts/win_test_watcher.ps1` (doc/testing/windows-remote-testing.md).
- Native viewport regression is an **opt-in macOS desktop pool**:
  `gui_test --native-viewports --filter native_viewports --fixed-dt`. It creates a visible
  host with viewports enabled **before** backend initialization, uses the product ownership bridge,
  and checks independent AppKit windows, foreground-only tool levels, sibling order, popup selection,
  tool recreation and physical-monitor system hits (Edit Entry, Lamp Scene and Inspector) when a
  second display is present. The process must actually acquire application activation; a background
  focus request is not evidence that it did. It is not registered in the ordinary hidden pool, does
  not run in CI, and does not replace actual display-composition or cross-application occlusion
  evidence. The option requires this exact isolated filter; never flip viewports at runtime
  inside a hidden test.
- GUI screenshot references live under `test/gui/references/`.

## Test-duration registry (runtime gate)

`test/duration_registry.json` v6 holds per-job test baselines and phase targets.
A registered test above 1.5× baseline or a phase above target emits `::warning`
and a concise timing table, exit 0. Timing blocks only when a test exceeds 4×
baseline or 180 s, or an unregistered test/fixture exceeds 30 s. Missing registered
ids warn; malformed/missing phase/cache evidence, invalid registry data and
nonzero measured-command exits remain errors. Build per-miss/slow-hit pricing is
a soft target. Machine normalization and the seven-ruler table, headroom harvest,
60-day anti-ratchet clauses and cold-build authorization are retired. There is no
per-test/env/inline bypass. Full policy: testing-architecture.md §7.7–7.8.

`unit_correctness_test` and `raypath_composition_test` keep their CTest names and
`gtest-duration` labels while CTest uses the native-sharding entry
(`scripts/gtest_parallel.py`). CTest marks both `RUN_SERIAL`;
the XML it publishes retains the binary's original filename, and
`collect_ctest_durations.py` resolves that name from the registered command so
existing duration ids do not change. A one-process
fallback still accounts for its real cases before publishing XML. Execution and
failure/isolation details are in `doc/testing/testing-architecture.md` §7.10.

## Shared libraries the pytest layers load

The shared-lib build (`./scripts/build.sh -sj release`; `-g` alone never
produces it) produces **three** libraries, and pytest loads the second:

- `liblumice` — the product export surface: the capability headers
  `src/include/lumice_*.h`, `LUMICE_*` only, nothing that exists for a test's
  sake.
- `liblumice_testapi` (target `lumice_testapi`, header
  `test/support/lumice_test_api.h`) — built from the **same `lumice_obj`
  objects**, so every product call behaves identically in it, plus the
  `LUMICE_TEST_*` hooks a pytest fixture needs and product headers must never
  carry. It is a superset stand-in, not a companion library:
  `-fvisibility=hidden` leaves a side library nothing to link against, so the
  hooks ship with their own copy of the engine, and a test process loads
  exactly one of the two. `test/e2e/capi_runner.py::lib_candidates` is the
  single authority on which file that is; `scripts/check_policies.py`'s
  `no-test-symbol-in-src` rule keeps the `LUMICE_TEST_` prefix out of `src/`
  so the two surfaces cannot grow back together.
- `liblumice_analytic` — the published analytic library
  (`doc/interfaces/analytic-api.md`): foundation + analytic kernel only, not
  `lumice_obj`; exports only `LUMICE_ANALYTIC_*`; never produced by a CUDA
  configure.

Each library's export list is generated from its headers by
`scripts/gen_export_list.py` (declarations carry `LUMICE_API` /
`LUMICE_TEST_API` / `LUMICE_ANALYTIC_API`; the generator refuses one without)
and audited against the built binaries by `scripts/check_export_surface.py` —
run locally by `test/e2e-correctness/test_export_symbol_scope.py` in
`e2e-slow` / `windows-shared-export`, and by `release.yml` on every packaged
engine file, both ISA builds included. The prefix boundary itself is
`check_policies.py`'s `analytic-symbol-scope` rule. Existing pytest calls to
product symbols are deliberately **not** migrated to the test header: their
subject is the product C API contract itself, and wrapping them would test the
wrapper.

`@pytest.mark.slow` means "needs this shared-lib build", not "takes long".
Bare `pytest -v` runs the fast subset — pinned by `pyproject.toml` `addopts`
(`-m "not slow"`), which matches CI's fast leg; `-m ''` on the command line
overrides back to the full set. Rationale and the incident that fixed the pin:
testing-architecture.md §5.

Python test/CI dependencies are pinned in `test/requirements-e2e.txt`; environment setup and the deliberate lock-upgrade protocol live in `CONTRIBUTING.md`.

## E2E layout (purpose-primary)

Per `doc/testing/testing-architecture.md` §6:

- `test/e2e-correctness/` — full-stack correctness via CLI/PSNR (smoke, CLI
  behavior, raypath equivalence) + `references/*.jpg`
- `test/parity-cross-backend/backend/` — backend-equivalence oracles (Metal
  exit-seam parity, device-gen default path, cpu_backend route, Metal batch
  invariance) + C++ siblings
- `test/performance/` — throughput gates (Metal throughput)
- `test/gui/` — GUI acceptance alongside the C++ `gui_test` suite
  (`functional/`, `visual/`, `responsiveness/`, `parity/`)
- `test/regression-sentinel/` — bug-resurfacing guards, including
  `test_capi_sentinel_overflow.py` (3 configs × 12 rounds = 36 server
  lifecycles via `LUMICE_AcquireResultFrame` +
  `LUMICE_FrameGetRawXyz(max_count=1)`; guards the C API's off-by-one
  sentinel write, fix 5287efe) and `test_ms_filter_leak.py` (filter-fail rays
  do not propagate across MS layers).

Shared fixtures stay under `test/e2e/` (`base.py`, `runner.py`,
`capi_runner.py`, `image_utils.py`, `_parity_metrics.py`,
`_projection_battery.py`, `configs/`).

## gui_test isolation discipline

- **Personal defaults.** `gui_test`'s own `--user-config`/`--no-user-config`
  no-flag default is `kDisabled` (the interactive app auto-detects instead),
  so a visual-regression reference never depends on whichever
  `user_defaults.json` happens to exist on the capturing machine. Before
  adding a new reference image, confirm the isolation is actually in effect
  for the scene under test: an explicit, freshly emptied `--user-config`
  directory installed **before** `ResetTestState()`, not after — installed
  after, the capture is built from whatever personal defaults the running
  machine has saved. `gui_unit_test` gets the same baseline from a different
  place: it shares `test_main.cpp` with the non-GUI targets, which cannot
  call into `lumice_gui_obj`, so the install lives in a gtest global
  environment only that target compiles
  (`test/unit-correctness/gui/gui_unit_test_env.cpp`). Without it the
  process-wide source stays at `kAutoDetect` — the unset value,
  `src/gui/user_defaults.cpp` — which resolves to the developer's real OS
  config directory. A green run is not evidence the isolation holds: point
  `HOME` at a directory containing a `user_defaults.json` and re-run to check.
- **Window geometry.** `ResetTestState()` restores the shared GLFW window to
  the 1600x980 `kInit` basis at every case entry. A test that moves the
  window declares a `ScopedWindowBasis` guard rather than hand-writing a tail
  restore; a case entry that finds the window elsewhere prints a
  `[window-basis-leak]` line naming the last geometry mutator and fails the
  whole run's exit code (a leak is a run-level red, and it also stops a regen
  driver's full-suite run on purpose — fix the leak, then reshoot).
- **ImGui per-window state.** Every window's `ImGuiStorage` (TreeNode fold
  flags, and what production code parks there through `GetStateStorage()`,
  such as the triple typed into the wedge add row) and its scroll offset
  outlives the window being submitted, so a sibling case that unfolds a node,
  types into a storage-backed box or scrolls a list hands that state to the
  next case drawing the same window. `ResetTestState()`
  (`test/gui/test_gui_main.cpp`) clears both for **every** window, not an
  enumerated few: the writes happen inside production code a case only
  reaches by typing, so the harness cannot know which windows a case touched.
  The diagnostic that survives: a reference that only agrees with itself
  under one test order is the symptom to look for, and for every
  deterministic group `--filter <group>` in isolation must read `PSNR=inf`
  exactly as the full pool does.
- **Scratch paths.** Without `--export-dir`, `gui_test` writes to a
  **per-process** subdirectory of the platform temp directory
  (`GuiTestTempPath`, `test/gui/test_gui_shared.hpp`): the suite has no
  hardcoded `/tmp` (paths are valid on Windows), and two `gui_test` processes
  cannot collide on a fixed filename — which is what a sharded correctness
  pool would otherwise do to itself. A group's `tmp_prefix` is a **filename**
  prefix only; the directory is not part of that contract.

## Full-suite real-dt SIGILL (exit 132) — evidence status and first actions

A full-suite `gui_test` run with no arguments (real frame timing — the shape
the registered `LumiceGUITest` ctest entry drives) crashes intermittently with
SIGILL (exit 132; the shell reports "Illegal instruction: 4"). Measured
2026-11-14: four crashes across two machine states — three during overnight
concurrent-drive sessions, one on a lightly loaded afternoon — against three
clean full runs, and never in any `--fixed-dt` pool run. The crash position is
stable across all four samples: immediately **after** `shell_chrome`'s
`workspace_panorama_publishes_after_a_render` prints its `Success.` line and
**before** `log_panel`'s first case (`the_panel_needs_both_the_open_flag_and_a_sink`)
prints its start marker — i.e. in the engine's inter-test gap, not inside
either case. `workspace_panorama_publishes_after_a_render` itself passes
routinely in the fixed-dt correctness pool, so what the evidence implicates is
the real-dt timing at that boundary, not the case's assertions.

Attribution is **open**: product UB, test-harness lifetime, and
machine/GPU-state families are all unexcluded and none is currently favored:

- Crash reports are not a channel: `~/Library/Logs/DiagnosticReports/`
  produced no gui_test report (ReportCrash broken on the reference machine),
  so a debugger or sanitizer is the only stack source.
- One lldb attach landed three cases ahead of the boundary (trigger on
  `workspace_d2_floors_keep_stack_ends_operable`'s start marker, 1 s poll —
  the marker-to-crash gap after the panorama case is only ~2-4 s, so
  attaching at the boundary case itself always loses the race) and the crash
  did not reproduce under the debugger. A suppressed crash is not evidence
  against the crash; that sample is blind, not negative.
- A boundary subset run (every group through the boundary case, ~320 of the
  suite's tests) crossed the same gap once without crashing — consistent both
  with "needs full-suite accumulated state" and with the ~33% per-crossing
  pass rate the full suite itself shows; one sample cannot separate these.

**First actions when the signature reappears** (do not "rerun until green" —
that spends the signal instead of recording it):

1. Record the exit code and the tail of the run log. The signature is exit
   132 with the last case marker = `workspace_panorama_publishes_after_a_render`
   and no `log_panel` marker after it. A different boundary weakens the
   stable-position datum above; record it as a new sample, not a repeat.
2. Reproduce deliberately and uninstrumented: bare binary, no flags, from
   `build/cmake_build/static/test/gui` (ctest's working directory for the
   registered entry), full suite — the boundary arrives in ~19 min under low
   load. Record per-round load state; the correlation measured so far is
   non-monotonic (crashed at load ~4, passed at load ~16).
3. Capture a stack — the missing evidence layer. Two routes, in order of
   promise: (a) launch the entire run under
   `lldb -b -o run -o "bt all" -o "disassemble -p" -- <gui_test>` (uniform
   perturbation from t=0, unlike a mid-run attach); (b) build an ASan/UBSan
   variant in a separate tree and drive the boundary subset under it — a
   memory-error report upgrades the victim-position layer to a
   polluter/victim pair, which is what an attribution ruling requires.
   Attach-based capture is the fallback, not the primary.
4. Whatever captures, map the faulting instruction back to source on the
   same binary that crashed (offline disassembly; a captured stack is a
   victim snapshot, not an attribution) before proposing any code change.

### 2026-11-16 ASan/UBSan variant campaign — blind, attribution unchanged

First-actions route 3(b) was executed on 2026-11-16 (overnight; every round
gated pre-flight on 1-min load < 8 and no concurrent drive runners — mid-round
exclusivity was not mechanically verified, so the rounds are gated-start
samples, not verified full-exclusivity samples): a clang ASan+UBSan variant
of `gui_test` built in a separate build tree via configure-time flags
(`-fsanitize=address,undefined -fno-omit-frame-pointer -gline-tables-only` on
every TU, closure-verified via `compile_commands.json`; IPO/LTO disabled after
LTO left the final binary without line tables — dSYM extraction yielded a
single CU and offline `atos` mapping degraded to symbol+offset), driven with
`ASAN_OPTIONS=detect_leaks=0:handle_sigill=1:handle_abort=1:handle_sigfpe=1:detect_stack_use_after_return=1`
and `UBSAN_OPTIONS=print_stacktrace=1`. Four rounds ran:

- Three boundary-subset rounds (the 25-token filter shape, 342 cases,
  14m14s / 14m27s / 14m24s at load 3.56 / 6.75 / 7.71) and one full-suite
  bare round (640 cases, 50m23s at load 4.18) — the full round completed the
  entire suite through its last case (`lmc_roundtrip_parity`).
- **The signature did not reproduce: zero ILL reports, zero ASan reports,
  exit 1 (test failures only, never a crash) in all four rounds.** The
  boundary gap was crossed cleanly in every round — the original 4-crash
  position did not so much as produce a sanitizer diagnostic in its
  neighborhood. These 4 instrumented crossings join the 3 un-instrumented
  clean runs as non-reproductions, counted per batch (un-instrumented history:
  4 crashes / 3 clean full runs; this campaign, ASan+UBSan with IPO off:
  0 hits in 3 subset rounds + 1 full round) — the batches do not share one
  experimental condition, so no merged crash rate is implied. The perturbation
  caveat stands: sanitizer perturbation itself is a candidate variable for a
  timing-sensitive crash, so this is a blind sample, not a negative result —
  the attribution statement above (three families unexcluded, none favored)
  is unchanged.
- Independent observations, recorded but not linked to the SIGILL: each
  round printed 10 recoverable UBSan diagnostics at two product sites far
  from the boundary — `projection_shared.h:368/370` (float→int conversion
  overflow, magnitudes randomization-dependent) and `crystal_preview.cpp`
  65/66/78/79 (signed integer overflow on float bit patterns). Test
  failures also shifted against the 2026-11-14 baseline (5/342 subset, 17/640
  full — all assertion failures in `export_parity` and analyze/raypath
  groups; sanitizer slowdown on budget-tight cases and suite drift since the
  earlier measurement are the unranked candidates). Neither observation
  reproduces the SIGILL signature and neither is treated as its cause. Both
  UB families are nevertheless confirmed product UB by mechanism, independent
  of that attribution: `CrystalParamHash` reads float bit patterns into
  `int` via `memcpy` and multiplies them by small salts, which overflows
  signed `int` whenever the bit pattern's magnitude exceeds `INT_MAX / salt`
  (deterministic given the offending parameter values), and the single-lens
  bump path `static_cast<int>`s projected coordinates that can exceed the
  `int` range for far-off-sensor rays. Repair handoff for both families is
  recommended to the owner as separate confirmed defects — recorded here as
  evidence, deliberately not fixed in this change.

## GUI Test Reference Regeneration (reference groups)

The driver is `scripts/regen_gui_test_refs.py`; the group registry is its
top-level `GROUPS`, currently `capture_harness`, `lens_proj`, `modal_layout`,
`defaults_panel_layout`, `config_summary_layout`. A group names the `gui_test`
category it tags output with (also the `[<tag>]` its comparisons print and its
key in `_thresholds.json`), its scenes/modes, and the export/reference filename
prefixes. Phase A/B themselves are group-agnostic — adding a
visual-regression suite means adding a `GROUPS` entry.

Thresholds and rulers (the `mean − max(4σ, 1.0 dB)` calibration, the pixel
ruler's τ/K values per group, and why deterministic groups left PSNR for the
pixel ruler) are owned by `doc/testing/testing-architecture.md` §4.6/§4.11 —
read those before touching thresholds. What lives here is the operational
flow:

- Stochastic groups (`lens_proj` today) run the full suite `STOCHASTIC_RUNS`
  (10) times per phase; deterministic groups run it **once** (Phase A takes
  that single capture as the reference; Phase B still writes `identical_runs`
  / `maxcc_tau` / `maxcc_local_max` and records `n_calib_runs: 1`). The hard
  rule behind the default: a reshoot of a deterministic group triggered by a
  UI change is never repeated — the second run of a frame with no simulation
  and no RNG is the same bytes again, and at ~88 s per full-suite run the old
  10/10 default turned one two-group reshoot into 64 minutes of zero
  information.
- Both phases sample **full-suite** runs under `scripts/test.sh`'s
  correctness-pool invocation, never a single group in isolation — isolated
  runs measured 0.34–0.62 dB optimistic, which is how the since-retired
  `auto_ev` references once ended up flaking. The driver has no switch for
  this. Related gate: `check_policies.py`'s `gui-test-suite-args-sync` rule
  keeps the driver's `SUITE_FILTER_EXPR` equal to `scripts/test.sh`'s
  `--filter` invocation.
- Several groups in one invocation share the same runs — the cost is
  `max(n)` over the selected groups, not `sum(n)`.
- Phase A refuses to shoot a reference `origin/main` has already reshot since
  the merge base (that image would be discarded at rebase time in favour of
  main's copy): rebase first, then shoot. `--allow-stale-base` overrides; no
  `origin/main` at all skips the check with a note.
- Phase B merges per group and per scene (groups/scenes not covered keep
  their entries and `generated_at`); thresholds land under
  `groups.<key>.scenes` in `test/gui/references/_thresholds.json` — and that
  is the final state, not a staging step: the gate TUs carry no threshold
  literals, `CheckAgainstReference` resolves each value from this json under
  the `(group, scene)` key at run time, so a Phase B write IS the threshold
  update and there is nothing to copy back. K is a cross-machine number
  Phase B cannot measure, so `kRuler` lives in the test source, and Phase
  B's `maxcc_tau` / `maxcc_local_max` are only the audit that the reference
  machine still reads 0.

```bash
# Full regen of EVERY registered group (Phase A + Phase B). Cost is set by the
# stochastic group: 10 + 10 full-suite runs ≈ 30 min; deterministic groups ride along.
python scripts/regen_gui_test_refs.py

# One deterministic group: 1 + 1 full-suite runs ≈ 3 min. Do NOT add --n / --n-calib here.
python scripts/regen_gui_test_refs.py --group modal_layout

# One group only (recommended — regen what you changed, leave other groups' refs alone):
python scripts/regen_gui_test_refs.py --group lens_proj

# Phase A only / Phase B only:
python scripts/regen_gui_test_refs.py --group lens_proj --phase-a-only
python scripts/regen_gui_test_refs.py --group lens_proj --phase-b-only

# Single scene (--scene requires --group; scene names are only unique within a group):
python scripts/regen_gui_test_refs.py --group lens_proj --scene overlay_ea

# Quick smoke test of the stochastic path (2 runs each phase; flags apply to every selected group):
python scripts/regen_gui_test_refs.py --group lens_proj --n 2 --n-calib 2

# Shoot even though origin/main has already reshot one of these references (default: refuse):
python scripts/regen_gui_test_refs.py --group modal_layout --allow-stale-base
```

Flags worth knowing: `--keep-export-png` makes `CheckAgainstReference` skip
its `std::remove` so the per-run export PNGs survive for the driver to
collect; `--export-dir <path>` names where every scratch file this suite
writes goes (capture PNGs, round-tripped `.lmc`, exported JSON) — the driver
passes both and collects `<group tmp_prefix><scene>.png` from the directory
it named.

Registering a new group — three constraints: the key must be unique across
groups (PSNR samples are attributed by an exact match on the `[<tag>]` prefix
in a shared full-suite stderr); the test must compare via
`lumice::test::CheckAgainstReference` so Phase B can parse its PSNR line; and
the entry must declare `deterministic` (no default on purpose — it sets the
run-count default, and the alternative, inferring it from `_thresholds.json`'s
`identical_runs`, has nothing to read for a group with no entry yet).

Not every `CheckAgainstReference` caller is in `GROUPS`. The `visual` category
(`test/gui/visual/test_preview_pixels.cpp`: `crystal_preview_prism/pyramid/
wireframe/shaded`, `left_panel`) compares at τ=0, K=0 — byte-identity, which is
why its five references are PNG and must stay PNG — and its reference
filenames do not follow the `<ref_prefix><scene>` convention every
`ReferenceGroup` assumes (see the comment above `STAGING_DIR` in the driver
for why registering it buys nothing and how to reshoot it by hand). A
theme/layout change that reaches the left panel or the crystal-preview FBO
needs that manual step in addition to the `--group` commands above; running
only the registered groups leaves `visual`'s references stale with no
automated signal pointing at it.

Per-group regen triggers and scene inventories:

- `lens_proj` covers the preview fragment shader's projection math
  (`src/gui/preview_renderer.cpp`: `linearInverse` / `fisheyeInverse` /
  `dualFisheyeInverse` / `rectangularInverse`) via an off-screen FBO export,
  independent of window size or layout. Nine scenes: five are one per
  projection branch; the other four each reuse a covered branch to cover a
  different shader stage — `overlay_ea` (the only committed pixel coverage of
  `overlayAuxLines()`), `fisheye_equal_area_120_border` /
  `dual_fisheye_equal_area_full_border` (`overlayLensBorder()`, one per
  shader branch that can draw a border), and `sky_colour_ea_180` (background
  fill and its gate; the only scene whose background is not black, so
  "painted where it should not have" and "left black" are different pixels).
  Regen trigger: any change to that projection math, to the overlay drawing,
  to the background fill or its gate, or to `export_fbo_renderer.cpp`'s
  render path.
- `modal_layout` covers the edit modal's internal control layout
  (`src/gui/edit_modals.cpp`) via an on-screen capture of the live "Edit
  Entry" window rectangle. Regen trigger: any layout change to the edit modal
  (slider/input widths, property-table columns, control ordering,
  auto-resize behavior), or a harness window size / font atlas / ImGui style
  change.
- `defaults_panel_layout` covers the Settings modal (`src/gui/defaults_panel.cpp`)
  through the same on-screen sub-region capture. Regen trigger: any layout
  change to the panel's section headers, the settings table's columns, the
  preset table's columns, or the pinned action row. Every scene here must
  install its user-config directory before `ResetTestState()` (see isolation
  above — the personal-defaults leak is worth 20.7 dB on a scene that looks
  isolated).
- `config_summary_layout` covers the read-only Summary window
  (`src/gui/config_summary_window.cpp`, content from `config_summary.cpp`).
  What the page *prints* is asserted without a frame in
  `test/unit-correctness/gui/test_config_summary_rows.cpp` and
  `test/composition-correctness/gui/test_config_summary_export_parity_chain.cpp`;
  this group only owns the layout pixels. Regen trigger: any change to the
  window's tables, indent, heading style or fixed width, or to the page's
  labels or value spelling. This group is not in the CI filter today —
  measure K (testing-architecture.md §4.6) before adding it.

**Docking coupling boundary** — relevant to any future migration of the GUI's
fixed-layout panels (and the edit modal) onto ImGui's docking branch: the
regen harness itself (readback, comparison, threshold, trigger mode) is
layout-agnostic. `lens_proj` renders through its own off-screen FBO
(`RenderExportToRgba`, caller-supplied size) and is fully docking-decoupled.
`modal_layout` reads the DEFAULT framebuffer through `g_fullframe_capture`'s
sub-region protocol using the live on-screen rectangle of the "Edit Entry"
window — once the modal becomes dockable, re-run
`python scripts/regen_gui_test_refs.py --group modal_layout` (Phase A + B); no
harness change is required.
