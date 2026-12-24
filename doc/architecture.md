[中文版](architecture_zh.md)

# System Architecture

This document describes Lumice's current high-level architecture. It intentionally avoids duplicating complete API declarations, configuration fields, and test matrices; those have dedicated authorities linked below.

## 1. System shape

Lumice has two application shells over one engine:

- `Lumice`, the command-line application;
- `LumiceGUI`, the interactive GUI.

Both use the public C capability headers under `src/include/`. The GUI and its framework-independent Presenter share the client boundary described in §2. A committed scene enters the server, a render or analysis session produces batches, consumers reduce those batches into results, and callers acquire an immutable published frame.

```text
JSON / GUI document
        │
        ▼
engine C capabilities
        │
        ▼
scene commit ──► session orchestration ──► CPU workers or one GPU engine
                                              │
                                              ▼
                                           SimData
                                              │
                      ┌───────────────────────┼──────────────────────┐
                      ▼                       ▼                      ▼
                render / anchor          statistics       raypath histogram
                      └───────────────────────┼──────────────────────┘
                                              ▼
                                  immutable `ResultFrame`
                                              │
                                              ▼
                                    CLI / GUI / C client
```

CPU tracing keeps the active hit buffers, continuation buffers and their recorders
as the source of truth for filters, analysis chains and outgoing data. Segment
history is a saturated count unless the existing synchronous test observer
requests complete records before a worker batch starts. Its capacity retains the
worker's high-water mark across batches; the explicit CPU backend starts a fresh
count per layer. Neither path changes tracing or emission accounting. Consumers
accumulate root counts and saturated segment counts separately; outgoing record
counts and emitted energy remain independent quantities.

The engine supports one committed project at a time. A project has one scene and may have multiple render entries.

## 2. Enforced source layers

`cmake/lumice_layers.cmake` is the single source of truth for engine layering. CMake uses it to build the foundation object set, and `scripts/check_policies.py` uses the same manifest to reject unowned files and upward includes.

From lowest to highest:

| Layer | Main responsibility |
|---|---|
| `foundation` | geometry, optics, buffers, shared host/device primitives, utility infrastructure, base API |
| `analytic` | published analytic kernels and their C bridge |
| `scene` | configuration model, scene construction, scene/editor capabilities |
| `view` | projection and annotation-view construction |
| `sim` | simulator, ray generation, CPU/Metal/CUDA trace backends |
| `render` | consumers, exposure, composition, result types |
| `engine` | server orchestration and engine capability |
| `capi` | remaining public C bridges and package surface |
| `presenter` | Render document, editing and session decisions, import, persistence and scene projection, plus Analyze v2 identity, interpretation and selection |

Two checks in `scripts/check_policies.py` apply to different edges.

- **Layer order** (`layer-inversion`). A layered file may include its own layer or a lower one. The GUI, Windows loader (`src/launcher/`) and CLI entry point (`src/main.cpp`) sit above the manifest. GUI → Presenter is allowed. Presenter → GUI and engine → Presenter are upward edges. Existing exceptions live in `cmake/lumice_layer_allowlist.txt`, which only shrinks.
- **Engine access** (`gui-api-boundary`). Both `src/gui/` and `src/presenter/` are clients. Even a downward include from Presenter into `core/`, `config/`, `server/` or `analytic/` bypasses the API. The allowed capability paths are the ENGINE surface minus ANALYTIC in `cmake/export_surfaces.cmake`. This excludes the analytic headers, the standalone API version header and test hooks. The CLI and loader are outside this client check.

Both checks scan direct, single-line literal includes in the source files covered by `LAYER_SCAN_SUFFIXES`. Quoted paths search locally first. Both quote and angle forms then search `src/` and `src/include/` in target order. The checker also recognizes explicit `src/...` paths and normalizes backslashes. It does not expand macros, evaluate conditional compilation, reproduce all compiler search paths or trace transitive includes. Shared `src/util/` headers pass the path check. Reviewers must verify that shared helpers are stateless and expose no engine internals.

## 3. Runtime sessions

### 3.1 Scene commit

Configuration JSON is parsed into the scene model in `src/config/`. GUI documents are projected into the same public scene capability before commit. `ServerImpl` owns the committed scene, session epoch, worker groups, consumers, and published results.

A commit may reuse compatible engine state, but it starts a new render epoch. `LUMICE_ContinueRender` is the distinct append operation: it adds rays to the current compatible accumulation instead of resetting it.

### 3.2 CPU and GPU routes

`ResolveGpuRoute` is the single routing decision used when the server is sized.

- The CPU route uses a measured, platform-aware worker count. A caller may provide an explicit count; a fixed seed uses one worker by contract.
- Metal and CUDA use the GPU single-engine route: one simulator owns a large device dispatch rather than mirroring the CPU worker pipeline.
- Raypath-analysis sessions always trace on CPU. A GPU-sized server keeps a standing CPU analysis pool; a CPU-sized server reuses its ordinary worker group.

The backend seam is `TraceBackend`. Host code owns scene/configuration semantics; backend implementations own device execution. See `backends/seam-design.md` and `backends/trace-backend-frame-lifecycle.md` for the detailed contract.

### 3.3 Batch production and consumption

Workers publish `SimData` batches through the server queues. The payload shape depends on the route: legacy outgoing rays, worker-projected sidecars, or device-fused planes. Consumers interpret those payloads through one server-owned session:

- `RenderConsumer`: per-render accumulation, projection, exposure, annotations, and optional color-class lanes;
- `AnchorConsumer`: the scene-wide relative-exposure anchor, once per render session;
- `StatsConsumer`: ray and geometry counters;
- `RaypathHistogramConsumer`: complete-path energy aggregation for analysis sessions.

A render session has one `RenderConsumer` per render entry, one session-wide anchor consumer, and statistics. An analysis session replaces render/anchor consumers with a histogram consumer plus statistics.

### 3.4 Published frames and completion

`DoSnapshot()` publishes a new immutable `ResultFrame`; it does not overwrite buffers already handed to a reader. C callers must acquire `LUMICE_ResultFrame*`, read any result families they need, then release that frame. This handle is the reader's real share of the result lifetime.

Simulation lifecycle and result drainage are separate facts:

- `LUMICE_GetSimLifecycle` reports whether production is running, stopping, or complete;
- `LUMICE_GetDrainStatus` reports whether every produced batch for the epoch has reached the consumers;
- `LUMICE_AcquireResultFrame` obtains a same-generation snapshot of render, raw XYZ, composite, statistics, or analysis data.

A final result requires both production completion and drain completion. The detailed C contract is in `interfaces/c_api.md` and `interfaces/capi-lifecycle-architecture.md`.

### CPU crystal tracing

`core/trace_ops.hpp` / `.cpp` own the stateless CPU ray primitives: entry geometry,
parallel-source and continuation initialization, surface interaction, propagation,
path recording, filtering, color masks and continuation classification. Backends
include this boundary directly rather than the worker's `simulator.hpp`.

Both the default CPU worker and `CpuTraceBackend` use `TraceCrystalHit` to order
propagation, optional child selection, recording and collection. Its inputs name
one crystal and one hit's physical collection rules; it owns no session state.
Directed finite-source sampling selects children before recording. The worker
retains finite-source incidence and placement, chain interning and projection;
the backend retains host injection and exit-record packing. The two routes keep
their existing geometry cadence, recording modes, batch sizes and layer budgets.

## 4. Geometry, rendering, and analysis

### Geometry and simulation

The crystal family is parameterized and bounded. Planes, stable face-number slots, and closed-form outlines are the primary representation; polygon/triangle forms are derived for consumers that need them. CPU and GPU routes share the same face numbering, optical primitives, projection conventions, and host-side scene semantics.

See `geometry/crystal-geometry-representation.md`, `geometry/coordinate-convention.md`, and `geometry/numerical-robustness.md` before changing geometry or predicates.

### Rendering and exposure

Render accumulation is linear XYZ. The relative mono exposure anchor is measured on a fixed full-sky equal-area domain; absolute exposure uses emitted energy. Display conversion, print mode, annotations, and color-class composition happen after accumulation according to the render configuration.

See `rendering/accumulator-consumer-architecture.md` and `rendering/ev-pipeline-architecture.md` for the authoritative formulas and ownership.

### Raypath and Analyze v2

- `Lumice analyze` and the GUI MC discovery workspace retain CPU path statistics, ROI, physical P/B/D grouping, CSV and Exclude.
- Deterministic literal-path queries belong to `src/analytic/` and `lumice_analyze.h`; `src/presenter/` owns interpretation and selection, and the GUI runtime owns cancellation and stale-result adoption fences.
- The former raypath module, `raypath` CLI, workspace/typed C surface and restricted-family rank routing are retired without compatibility shells.

See the current [Analyze interaction contract](gui/analyze-interaction-contract.md), [Inspector](gui/path-inspector.md) and [C API](interfaces/c_api.md). Raypath filtering, coloring and MC chain recording are not retired.

## 5. Public surfaces and packages

There is no umbrella `lumice.h`. Engine capabilities are split across:

- `lumice_base.h`
- `lumice_scene.h`
- `lumice_render.h`
- `lumice_editor.h`
- `lumice_engine.h`
- `lumice_analyze.h`

The analytic capability uses `lumice_analytic_core.h`; the standalone analytic library adds `lumice_analytic.h` for library management.

Shared builds produce three distinct libraries:

- `liblumice`: product engine capabilities;
- `liblumice_testapi`: the same engine objects plus test-only hooks;
- `liblumice_analytic`: foundation plus analytic kernel only, on supported non-CUDA shared builds.

Export lists are generated from each package's headers and verified against built binaries. API versions for the engine and analytic library are independent. See `interfaces/api-layering-and-product-lines.md` and `interfaces/analytic-api.md`.

## 6. GUI and Presenter

`src/gui/` hosts the widgets and runtime adapters. It commits scenes through the C API, polls lifecycle and result drainage, acquires frames and reprojects the full-sky preview. Its `GuiState` combines three types from `src/presenter/` with display state.

- `SceneDocument` holds the editable Render document. `EntryEditorSession` holds transient edits. `RenderSessionPresenter` tracks run intent and decides when changes require a rerun, a reset or a display update.
- `core_json_importer` imports CLI JSON into a document. `project_codec` reads and writes the `.lmc` container with JSON state and an optional preview. The GUI supplies or uploads the preview pixels.
- `engine_scene_bridge` projects the document into a scene for simulation or CLI-compatible JSON for export. The projections differ where display semantics require it.

See §4 for Analyze and the [state governance](gui/gui-state-governance.md) and [preview lifecycle](gui/gui-preview-lifecycle-architecture.md) documents for the runtime contracts.

## 7. Build and verification boundaries

The principal targets are:

- `lumice` and `Lumice` for the engine library and CLI;
- `LumiceGUI` and `lumice_gui_obj` when `BUILD_GUI=ON`;
- unit, composition, parity, golden, GUI, E2E, performance, and regression suites when their build options are enabled.

Use `scripts/build.sh` and `scripts/test.sh` rather than reconstructing target combinations by hand. Test ownership and execution scope are specified in `testing/testing-architecture.md`; contributor commands and source-boundary rules are summarized in `developer-guide.md`.

## Related documentation

- [Configuration reference](configuration.md)
- [Developer guide](developer-guide.md)
- [C API reference](interfaces/c_api.md)
- [Backend seam design](backends/seam-design.md)
- [Accumulator–consumer architecture](rendering/accumulator-consumer-architecture.md)
- [GUI state governance](gui/gui-state-governance.md)
- [Testing architecture](testing/testing-architecture.md)

Spectral proposal math lives in `core/spectral_sampling.hpp` (host CDF and continuous inverse)
and `core/shared/spectral_sampling_shared.h` (host/Metal/CUDA integer selection and mass correction).
It reads spectral weights and CMFs without geometry or path plans. Execution callers retain proposal
eligibility, pool construction, cache lifetime, RNG draws and SPD evaluation.
Lamp dispatch and sampling live in `lamp_path_plan.*` and `shared/lamp_path_shared.h`.
`prism_path_geometry.*` owns deterministic regular-prism recognition, its common
optical preconditions, and literal side-entry unfolding. Both Lamp dispatch and
parallel-face transmission use the same recognition; only corridor dispatch
restricts height to [0.05,5]. `shared/prism_path_shared.h` owns packed paths and
padded deterministic proposal bounds, using only the host/device shims. It has
no finite-source or RNG dependency. Lamp callers retain eligibility and full
sorted/deduplicated symmetry-orbit ownership; the Lamp shared sampler retains
angular measure, PCG draws, proposal density and the full-support height mixture.
The actual trace remains the acceptance authority. Sun routing is unchanged. See [backend sampling](backends/gpu-single-engine-implementation.md#81-cpu-侧为何不跟进逐光线波长as-built2026-09-25).

`core/prism_transmission.hpp` owns host double-precision Fresnel, side/basal
and equatorial apertures and basal-cone angular support, in unit circumdiameters.
Its helpers retain their original translation-unit-local, non-inline declarations
to preserve floating-point evaluation under GCC. It takes prism geometry,
refractive index and axis density without a source,
medium, random stream or accumulator. `lamp_transmission.*` retains eligibility,
attempt budgets, point/sphere draws, physical distances and outgoing direction,
segment clipping and whole-path extinction, corrected contributions, tallies,
sparse projection and drains. The physical distance, direction and corrected
weight meet at the local placement/emit boundary before projection; no extra
per-ray spatial payload is stored. Float host/device corridor bounds keep their
existing precision and domain separately from these double integrals.
`axis_density_cache.*` prepares axis laws for ordinary event placement,
transmission and device packing. One thread-local full-crystal rotation is keyed
by distribution value across scene changes and returns copies that survive
eviction; proposals and RNG state remain caller-owned. Transmission has no
ordinary event sampler dependency.

### Host layer allocation and feedback

`core/ray_allocation.{hpp,cpp}` owns integer partitioning, adaptive probability
correction, first-layer emitted-equivalent deltas, cumulative feedback snapshots,
and scene-change invalidation. `DealLayerRays` combines resolving a layer's shares,
partitioning and its emission charge; it does not inspect light labels or trace rays.
`core/shared/ray_allocation_shared.hpp` defines the tally and snapshot contract.
Tracing reports true exits, including finite-source placements and separate
transmission samples; allocation removes only the current entry's correction.

Carry and scheduling remain caller-owned. The default CPU retains per-layer carry
in each worker across wavelength and geometry batches, clearing it on generation changes. CpuTraceBackend and Metal start
with zero carry at each layer call. CUDA retains per-layer carry across batches and
clears it at session start. Workers still load feedback at execution time and
publish after tracing; render recommits and analysis submissions retain their
existing reset rules. Extraction does not synchronize these distinct clocks.

GPU root parameter preparation uses the host-only `core/backend/gpu_root_params.hpp` for physical orientation, representative triangle count and incident cone conversion. Both GPU backends use `lm_pcg::GenRootKernelParams` directly; its 104-byte layout, alignment and every offset are compiler asserted in `pcg_shared.h`. Seeds, ray bases, allocation overrides, pool counts and dispatch resources remain backend owned. CUDA transit retains its unused zero incident cone and unit wavelength pool; Metal transit retains generation defaults. Finite-placement proposal uses the same canonical value. Density high/low packing remains independent in `MakeDeviceDivergentParams`.

GPU generated and continued roots share `lm_pcg::sample_projected_entry` in
`core/shared/pcg_shared.h` once local incidence and shape are known. It owns
projected and surface area accumulation, categorical selection and uniform
triangle point sampling. CUDA supplies sliced geometry; Metal supplies pool
offsets. Callers own polygon sentinel widening, source/carried weight order,
directed bypass, wavelength streams and output buffers. Empty shapes consume
the categorical draw but skip point draws and all geometry reads. Kernel
specializations, fused tracing/projection and launch ownership remain backend local.

Finite-distance placement keeps its sampler and beam facts in `DivergentEventSampler`.
The single-exit eligibility helpers consume those prepared facts and scene constraints;
`divergent::SelectSampler` remains the shared CPU/device authority for pose versus toroid
support. GPU density and incident-proposal packing lives in `backend/divergent_params`.
The default CPU decision reuses its prepared sampler without constructing a device payload
or preparing density again. Placement still returns direction, pose, distances and weight
before projection, leaving spatial queries possible at that boundary.

GPU renderer host layout is shared by Metal and CUDA in `core/backend/gpu_renderer_layout.hpp`.
Projection preparation delegates to `MakeCameraRotation` and `BuildProjParams`; far-plane
eligibility delegates to `NeedsFarXyzShadow`. `GpuRendererLayout` packs the renderer XYZ
planes first, then eligible far planes, with offsets in scalar floats. Lane preparation runs
after the backend prepares its color-class table and uses `ColorClassTable::DeviceOffset`
for each renderer region, including exclusive natural XYZ planes and tie slots.
The same slices size allocations, populate native descriptors and serve readback after
`EndSession`; they retain no render configuration pointers. Native descriptors, limits,
shape-change resets, allocations and synchronization remain in each backend. CUDA retains
its double fold and Metal its shared storage. Landed weight and the independent fixed-sky
exposure anchor retain their separate accounting and drain paths.

Metal session preparation stays in its Objective-C++ implementation. `BeginSession` orders
batch borrowing, renderer descriptors, RNG activation, native resources, wavelength/transport
metadata and exit bindings. It marks the session open only after all preparation succeeds;
any C++ exception clears borrowed configuration and transient dispatch state before rethrowing.
`Reset` waits for pending command completion before releasing session filter buffers. ARC
retains device/queue/PSOs and reusable native buffers for the backend lifetime. First-use
seeding and root/transit indices also survive session reset. Packed layout, color-lane metadata,
XYZ/far/class/landed accumulators and the independent anchor survive until their respective
drains (or the existing shape/allocation reset), independent of borrowed renderer pointers.

Metal layer execution keeps accounting and transport preparation below the same native
boundary. `TraceLayer` deals the layer and selects its probability mode;
`ResetLayerAccounting` initializes per-layer state, and `PrepareCrystalRoots` resolves
each pool and prepares its host, generated or continuation roots. Ready crystals share
one dispatch/wait tail, preserving fused generation/transit and cumulative continuation
append offsets. Allocation-moment conversion runs after readback in
`RecordAllocationTally` and does not schedule device work. Empty and unsupported inputs
retain their existing skips and diagnostics. This ownership is local to Objective-C++;
the CUDA execution path retains its own scheduling.

CUDA session preparation stays in its CUDA implementation. `BeginSession` binds the selected
native device, then orders batch borrowing/counters, scene geometry, wavelength refresh,
random streams, exit bindings, renderer windows and submission resources before marking the
session open. `ClearSession` releases session probes and borrowed pointers; `EndSession`
synchronizes before that cleanup. `ReleaseRetainedResources` owns device/pinned storage,
scene validity and stream/event destruction. Failure and destruction compose both cleanups
through `Reset`. Normal closure retains buffers and undrained windows. All cleanup paths
preserve first-use seed gates and monotone RNG counters. The detailed ownership and refresh
rules are in [the backend lifecycle](backends/trace-backend-frame-lifecycle.md#cuda-preparation-and-retention).

CUDA layer execution also stays backend local. `TraceLayer` exposes the nonempty crystal
loop, continuation/probe offsets, gate counter advance and zero-deal timing-event guard.
Short-lived `LayerExecution` and `CrystalDispatch` records bind the layer deal and one
crystal's geometry/input window. `PrepareLayer` sizes and resets layer storage;
`BindCrystalGeometry` selects pooled or host-generated geometry, and `PrepareRootInput`
keeps device generation, host generation and continuation transit explicit.
`LaunchCrystalTrace` owns physical eligibility, specialization selection and the single
native trace launch. Complementary transmission runs after its end event is enqueued.
`CompleteLayer` owns the existing waits/readbacks, allocation-moment deltas, capture drain,
nonfatal timing diagnostics and per-renderer landed-weight fold. These records do not
change kernel arguments, device layouts, retained storage or stream ordering.
