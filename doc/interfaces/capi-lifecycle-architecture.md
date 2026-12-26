# C API Lifecycle & Design Constraints

This document describes the internal invariants and design constraints of
Lumice's C API layer — the boundary between GUI / CLI / external consumers and
the core simulation engine.

**Target audience**: contributors who modify server lifecycle management,
result retrieval paths, sentinel handling, or the commit path.

**Scope**: internal contracts, state machine, thread safety model, and
sentinel-overflow protection. This document does **not** cover:

- How to *use* the API (function signatures, parameters, examples)
  — see [`doc/interfaces/c_api.md`](c_api.md).
- Accumulator/consumer internals (snapshot protocol, `NeedsRebuild` / `ResetWith`)
  — see [`doc/rendering/accumulator-consumer-architecture.md`](../rendering/accumulator-consumer-architecture.md).
- EV pipeline or filter architecture
  — see [`doc/rendering/ev-pipeline-architecture.md`](../rendering/ev-pipeline-architecture.md) and
  [`doc/raypath/filter-architecture.md`](../raypath/filter-architecture.md).

---

## §1 Overview

The C API (the capability headers `src/include/lumice_*.h`, implemented by the bridges `src/server/c_api_*.cpp`)
wraps the internal C++ `Server` class and exposes an opaque-handle interface
suitable for FFI consumption. It enforces:

1. A **lifecycle state machine** governing legal calling sequences.
2. **Per-function contracts** (preconditions, postconditions, error returns).
3. A **thread safety model** (per-function annotations).
4. A **sentinel pattern** with overflow protection for result arrays.
5. A **single configuration path** through the `LUMICE_Scene` opaque handle.
6. **SimData side-effect rules** triggered by a commit.
7. A **result lifetime & ownership invariant** — a reader must hold a real share of a result's
   lifetime, enforced by the `LUMICE_ResultFrame` handle (§9).

Key source files:

| File | Role |
|------|------|
| `src/include/lumice_*.h` | C API headers, one per capability (result frames: `lumice_engine.h`) — the ABI surface |
| `src/server/c_api_*.cpp` | C API implementation, one bridge per capability header; `c_api_engine.cpp` wraps `Server` methods |
| `src/server/server.hpp` / `server.cpp` | `ServerImpl` — state machine, threading, consumer management |
| `src/server/consumer.hpp` | `IConsume` interface |
| `src/server/render.hpp` / `render.cpp` | `RenderConsumer` — accumulation, snapshot, XYZ→RGB |
| `src/server/stats.hpp` / `stats.cpp` | `StatsConsumer` — ray/crystal counters |

---

## §2 API Calling State Machine

### §2.1 State Transitions

The authoritative externally observable state is `LUMICE_SimLifecycle`: `IDLE`, `RUNNING`, or
`COMPLETED`. `LUMICE_QueryServerState` is only its compatibility projection
(`RUNNING` → `LUMICE_SERVER_RUNNING`; `IDLE | COMPLETED` → `LUMICE_SERVER_IDLE`). The orthogonal
`LUMICE_SessionKind` says whether the current session is a render or an analysis and survives both
completion and `LUMICE_StopServer`.

```
LUMICE_CreateServer / LUMICE_CreateServerEx
    |
    v
[IDLE / RENDER — no run submitted]
    |  LUMICE_CommitScene                 |  LUMICE_StartRaypathAnalysis
    v                                     v
[RUNNING / RENDER]                    [RUNNING / ANALYSIS]
    | finite producer settles             | finite producer settles
    v                                     v
[COMPLETED / RENDER]                  [COMPLETED / ANALYSIS]
    |  LUMICE_ContinueRender              |  LUMICE_CommitScene
    +------------------> RUNNING / RENDER <+

LUMICE_StopServer: RUNNING or COMPLETED -> IDLE, preserving session kind
LUMICE_DestroyServer: any live state -> Destroyed (handle invalid)
```

Key observations:

- There is no explicit `Run()` API. A successful `LUMICE_CommitScene`,
  `LUMICE_StartRaypathAnalysis`, or `LUMICE_ContinueRender` starts work and increments the epoch.
- Render and analysis starts do not silently interrupt each other: committing while an analysis is
  running, or starting analysis while a render is running, returns `LUMICE_ERR_SERVER`. Starting
  analysis over a running analysis deliberately restarts it; a render commit over a running render
  retains the historical Stop → rebuild/reuse → Start behavior.
- `COMPLETED` is a producer-side finite-run verdict. Final accumulated totals additionally require
  `LUMICE_GetDrainStatus().drained_epoch == current_epoch`.
- `LUMICE_SERVER_NOT_READY` is defined in `LUMICE_ServerState` but is never returned by
  `LUMICE_QueryServerState`.
- `LUMICE_DestroyServer(NULL)` is safe (early return on null check).

### §2.2 State Table

| Current State | API Call | Next State | Notes |
|---------------|----------|------------|-------|
| Idle / Completed | `CommitScene` | Running / Render | Stop → rebuild or reuse consumers → Start |
| Running / Render | `CommitScene` | Running / Render | Replaces the running render through the same restart path |
| Running / Analysis | `CommitScene` | Unchanged | Rejected with `LUMICE_ERR_SERVER` |
| Idle / Completed | `StartRaypathAnalysis` | Running / Analysis | Replaces the previous session; always uses the CPU analysis workers |
| Running / Analysis | `StartRaypathAnalysis` | Running / Analysis | Restarts analysis with the new scene and request |
| Running / Render | `StartRaypathAnalysis` | Unchanged | Rejected with `LUMICE_ERR_SERVER` |
| Idle / Completed Render | `ContinueRender` | Running / Render | Preserves accumulation; requires an existing render and a positive finite increment or infinite mode |
| Any Analysis / Running Render | `ContinueRender` | Unchanged | Rejected with `LUMICE_ERR_SERVER` |
| Running / Completed | `StopServer` | Idle, same session kind | Stops workers; does not publish a drain |
| Running finite run | producer settles | Completed, same session kind | Consumer drain may still lag |
| Any live state | `AcquireResultFrame` | Unchanged | Materializes a pending snapshot; always returns a valid frame on success |
| Any live state | `QueryServerState` | Unchanged | Read-only two-state projection |
| Any live state | `DestroyServer` | Destroyed | Caller first stops new server-taking calls and waits for all in-flight calls; `Terminate()` → `~ServerImpl` then joins server-owned threads |
| Destroyed | Any | UB | Handle is invalid after `DestroyServer` |

---

## §3 Per-Function Contracts

### §3.1 Server Lifecycle APIs

#### `LUMICE_CreateServer()` / `LUMICE_CreateServerEx(config)`

- **Precondition**: none (but see thread safety — §4).
- **Postcondition**: returns a valid `LUMICE_Server*` with all persistent
  threads spawned and waiting in `cv.wait` (state = `kStopped`).
- **Error**: returns `NULL` only on allocation failure.
- **Side effects**: registers the global logger sink (`spdlog`). The
  `LUMICE_ServerConfig` struct allows setting `num_workers`, `sim_seed`, and
  `preferred_backend`; `NULL` config or zero fields select the automatic worker count,
  random seed, and CPU preference. On a GPU-preferred server, `num_workers` sizes the standing
  CPU analysis pool rather than multiplying the single GPU render engine.
  (`c_api_engine.cpp` `LUMICE_CreateServer` / `LUMICE_CreateServerEx`)

#### `LUMICE_DestroyServer(server)`

- **Precondition**: `server` is a valid handle or `NULL`. For a non-null handle, the caller has
  stopped admitting new server-taking calls and waited for every in-flight call on that handle to
  return; `DestroyServer` must not overlap any call that dereferences the same wrapper.
- **Postcondition**: all server-owned threads joined; handle memory freed. Passing `NULL` is a
  no-op. No later server-taking call is valid. Result-frame handles acquired before teardown are
  independent owners of immutable publications and remain valid until each is released under its
  own lifetime rule.
- **Side effects**: calls `Terminate()` which calls `Stop()` then destroys
  `ServerImpl`.
  (`c_api_engine.cpp` `LUMICE_DestroyServer`)

### §3.2 Configuration APIs

#### `LUMICE_CommitScene(server, scene, out_reused)`

- **Precondition**: `server != NULL`, `scene != NULL`.
- **Postcondition**: on success, server is Running with the new config active.
  On failure, the running server is left untouched; only the status is set to
  `kError`.
- **Error returns**: `LUMICE_ERR_NULL_ARG`, `LUMICE_ERR_INVALID_JSON`,
  `LUMICE_ERR_INVALID_CONFIG`, `LUMICE_ERR_MISSING_FIELD`,
  `LUMICE_ERR_INVALID_VALUE`, `LUMICE_ERR_SERVER`. If `out_reused` is non-null
  it is set to `1` when consumers were reused, `0` when rebuilt — and left
  untouched on any error.
- **Internal sequence**: `CommitJsonToServer(server, scene->root, …)` →
  `Server::CommitConfig(json, &reused)` → `Stop()` → consumer rebuild/reuse →
  update `active_scene_` → `Start()`.
- **Ownership**: the scene is read as `const`, the server keeps no reference to
  it, and the caller still owns it. The same handle may be committed repeatedly,
  and to more than one server.
- **No bounds-check prologue.** The removed struct entry point needed one
  because a caller could hand-fill a wide C struct with arbitrary counts and
  pointers. A `LUMICE_Scene` cannot reach that state: every `Add*`/`Set*`
  validated its own input at call time, so re-validating here would be dead
  code. What a commit can still surface is cross-field / semantic rejection from
  the core (e.g. `max_hits` out of range).

#### `LUMICE_SceneFromJson(json_str, out_scene)` / `LUMICE_SceneFromJsonFile(filename, out_scene)`

- **Precondition**: pointers non-null.
- **Postcondition**: on success `*out_scene` owns a fresh handle the caller must
  `LUMICE_SceneDestroy`. On **any** failure `*out_scene` is `NULL` and no handle
  leaks, so a caller never destroys a handle that was not produced.
- **Side effects**: none on any server — this is pure parsing. It is the reason
  authoring and committing are separate entry points at all: a config can be
  validated or edited without disturbing a running simulation.
- **Implementation note (known technical debt).** These parse into an internal
  `ConfigScratch` (`src/server/c_api_scene_internal.hpp` — the former public
  `LUMICE_Config`, demoted in v4.12) via `JsonToConfig`, then re-encode that
  struct through `ConfigToJson` into the new handle's root. That double hop —
  text → `ConfigScratch` → JSON root — is deliberate, not an oversight:
  `JsonToConfig`/`ConfigToJson` are the single validated JSON↔config
  implementation in the codebase, carrying every field mapping, bounds check and
  strictness rule, and the handle path inherits its correctness directly from
  them. Growing a second, drifting JSON reader to save one re-encode on a
  non-hot path was judged the worse trade. If it is ever revisited, the
  replacement must be validated against the same differential corpus
  (`test/unit-correctness/server/test_json_parser_parity.cpp`), not against the
  encoder it replaces.

### §3.3 Result Retrieval APIs — the `LUMICE_ResultFrame` handle

Since v4.15 (`2836f399`, see §9), every result read goes through an opaque, immutable,
reference-counted **frame** rather than a server-taking getter. This section covers the
mechanics; §9 covers *why* the model exists — that history is load-bearing context for anyone
tempted to reach back for a per-server cache.

#### `LUMICE_AcquireResultFrame(server, out_frame)`

- **Precondition**: `server != NULL`, `out_frame != NULL`.
- **Postcondition**: materializes a pending snapshot (calls `DoSnapshot()`, same trigger the
  removed getters shared), then writes a handle to `*out_frame`. The caller owns that handle
  and MUST eventually pass it to `LUMICE_ReleaseResultFrame`. `*out_frame` is **never** `NULL`
  on success, even before the first snapshot — such a frame simply reads as "no results" from
  every `FrameGet*` call, making the `lumice_engine.h` "all-zero struct if no snapshot" promise
  structural rather than a per-call null branch (`published_frame_` is published once, non-null,
  in the constructor — see `server.hpp:210–222`).
- **Internal**: `ServerImpl::AcquireResultFrame()` (`server.cpp:843–863`) calls `DoSnapshot()`
  (`server.cpp:703`, itself serialized by `do_snapshot_mutex_`), then loads the currently
  published frame (`LoadPublished()`, `std::atomic_load`). Pixel origin is captured with
  the pixels under `consumer_mutex_` in Phase 1, never during assembly. Acquisition samples
  consumed state and the current epoch under that same lock; all epoch writers use it too.
  It reports valid data only when the frozen frame was valid, its epoch matches the current
  epoch, and the run has consumed data. New consumption cannot validate an old publication.
  The live epoch and this validity are copied into the frame and every XYZ row when needed.
  This is a cheap shallow copy: every pixel payload sits behind its own `shared_ptr` (see the `ResultFrame` struct doc, `server.hpp:189–208`).
  Two frames acquired back to back, or from two different threads, are fully independent: neither
  affects the other's contents or lifetime.
  Consumer reuse takes `do_snapshot_mutex_` before `consumer_mutex_`: `ResetWith` and
  `Reset` mutate configuration and snapshot statistics that Phase 2 still reads. A rebuild
  needs only `consumer_mutex_`, because the in-flight snapshot retains the old consumers;
  it may finish publishing after the new run starts, but acquisition marks it stale.

#### `LUMICE_ReleaseResultFrame(frame)`

- **Precondition**: `frame` is a valid handle or `NULL` (NULL-safe no-op, same contract as
  `LUMICE_DestroyServer`). For a non-null handle, no `FrameGet*` call on that wrapper and no use of
  a pointer borrowed from it may still be in flight. Concurrent readers may share one live wrapper,
  but they must finish before its owner releases it.
- **Postcondition**: the frame handle is destroyed. Each handle must be released **exactly
  once** — releasing the same handle twice is undefined behavior, and there is deliberately no
  double-free sentinel (see §9's AC6 v3 discussion for why that omission is the correct
  contract, not a gap). Forgetting to release leaks only that one frame — it cannot corrupt
  memory or affect any other reader, and the leak is exactly what ASan/LSan/valgrind already
  report. Independently acquired wrappers have independent lifetimes and may be read or released
  concurrently.
- **Internal**: `delete frame` (`c_api_engine.cpp` `LUMICE_ReleaseResultFrame`); the `LUMICE_ResultFrame_` wrapper's
  `shared_ptr<const ns::ResultFrame>` member drops one reference. The underlying `ResultFrame`
  and its pixel storage are freed only when the last holder — which may be a different reader's
  frame, or the server's own `published_frame_` if it has since re-published — drops its
  reference.

#### `LUMICE_FrameGetRender(frame, out, max_count)` / `LUMICE_FrameGetComposite(frame, out, max_count)`

- **Precondition**: `frame != NULL`, `out != NULL`.
- **Postcondition**: `out[0..count-1]` filled with sRGB uint8 results — mono/full-spectrum for
  `FrameGetRender`, one per eligible colored renderer for `FrameGetComposite`. Exclusive empty
  classes still have natural XYZ; print and B-R omit the composite only. Sentinel at `out[count]`
  if `count < max_count` (§5). `img_buffer` stays valid for as long as `frame` is held.
- **Internal**: reads `frame->frame_->render_results_` / `composite_results_`, both already
  materialized when the frame was built (`c_api_engine.cpp` `LUMICE_FrameGetRender` / `LUMICE_FrameGetComposite`). No lock is taken
  here — the frame is immutable once published, so reading it needs no synchronization.

#### `LUMICE_FrameGetRawXyz(frame, out, max_count)`

- **Precondition**: same as above.
- **Postcondition**: `out[0..count-1]` filled with raw XYZ float data plus metadata
  (`snapshot_intensity`, `intensity_factor`, `has_valid_data`, `snapshot_generation`,
  `effective_pixels`, `emitted_energy`, `epoch`, `anchor_l99_sky`, `axis_solid_angle`).
  `emitted_energy` is the absolute-exposure denominator; `anchor_l99_sky` is the frame-level
  full-sky radiance anchor repeated on every row; `axis_solid_angle` is the per-renderer optical-axis
  pixel solid angle that bridges that radiance to the pixel-integrated XYZ buffer. `xyz_buffer`
  stays valid for as long as `frame` is held.
- **Internal**: reads `frame->frame_->xyz_results_` (`c_api_engine.cpp` `LUMICE_FrameGetRawXyz`), lock-free for the
  same reason as above.

#### `LUMICE_FrameGetColorAssignment(frame, out, max_count)` (v5.04)

- **Precondition**: live frame, non-null `LUMICE_ColorAssignment` array, nonnegative capacity.
- **Postcondition**: exclusive rows in raw XYZ order, including renderers with no composite.
  `class_y[i]` and `natural_xyz[k]` borrow W×H pre-exposure planes from this frame. The
  creation serials and actual defeated masks are copied values indexed by committed slot.
  A zero class count is valid. A legacy or empty frame has zero rows. See §5 for termination.
- **Internal**: `ResultFrame::assignments_` co-owns the planes borrowed from `lane_pool_`;
  subsequent snapshots, commits and server destruction cannot recycle a held frame's storage.
  Finish all pointer use before releasing this frame, as for `xyz_buffer`.

#### `LUMICE_FrameGetStats(frame, out)`

- **Precondition**: `frame != NULL`, `out != NULL`.
- **Postcondition**: `out` filled with the stats this frame's snapshot carries; writes an
  all-zero struct if the frame carries none (e.g. acquired before the first snapshot). Unlike
  the plane and image getters, this is a **plain value copy** — no pointer into the frame survives past the
  call, so nothing dangles after `LUMICE_ReleaseResultFrame`. There is no separate
  "cached, may be stale" stats read anymore: a frame's stats ARE the stats of the snapshot it is.
- **Internal**: `frame->frame_->stats_result_` is an `std::optional<StatsResult>`
  (`c_api_engine.cpp` `LUMICE_FrameGetStats`).

### §3.4 State & Control APIs

#### `LUMICE_QueryServerState(server, out)`

- **Precondition**: `server != NULL`, `out != NULL`.
- **Postcondition**: `*out` set to `LUMICE_SERVER_RUNNING` only while the authoritative lifecycle
  is `RUNNING`; both `IDLE` and `COMPLETED` map to `LUMICE_SERVER_IDLE`.
- **Internal**: `c_api_engine.cpp::LUMICE_QueryServerState` projects
  `ServerImpl::GetSimLifecycle`; it is not an independent state derivation.

#### `LUMICE_GetSimLifecycle(server, out)` / `LUMICE_GetDrainStatus(server, out)`

- **Precondition**: `server != NULL`, `out != NULL`.
- **Postcondition**: the first writes the authoritative `{lifecycle, epoch, session_kind}`; the
  second writes `{drained_epoch, current_epoch}`. `current_epoch` is the same counter as the
  lifecycle result's `epoch`.
- **Completion rule**: `COMPLETED` says finite production settled. Final totals require the
  independent consumer-side predicate `drained_epoch == current_epoch`; `StopServer` deliberately
  does not publish it.
- **Internal**: `ServerImpl::GetSimLifecycle` derives `RUNNING` from `GetStatus()` and distinguishes
  settled `COMPLETED` from reset/stopped `IDLE` with `has_ever_consumed_`. The drain pair is read
  from monotonic atomics, drained first so a concurrent new epoch can only under-report completion.

#### `LUMICE_ContinueRender(server, infinite, additional_ray_num)`

- **Precondition**: a render has been committed, no run is currently `RUNNING`, and either
  `infinite != 0` or `additional_ray_num > 0`.
- **Postcondition**: on success starts a new render epoch without resetting accumulated images,
  statistics, emitted energy, or the exposure anchor. A rejected call changes nothing.
- **Error returns**: `LUMICE_ERR_NULL_ARG`, `LUMICE_ERR_INVALID_VALUE`, or `LUMICE_ERR_SERVER`
  for a non-render session, no committed render, a running session, or a completed epoch that did
  not drain within the bounded wait.

#### `LUMICE_StartRaypathAnalysis(server, scene, request)`

- **Precondition**: valid handles/request and no render currently `RUNNING`.
- **Postcondition**: starts or restarts an analysis epoch over a deep copy of `scene`; the caller
  retains the scene handle. The run uses the CPU analysis workers and publishes histogram/stats
  through the same result-frame and drain lifecycle as a render.
- **Mutual exclusion**: a running render is rejected rather than interrupted; another running
  analysis is deliberately replaced by the new request.

#### `LUMICE_StopServer(server)`

- **Precondition**: `server` is valid or `NULL` (null is safe).
- **Postcondition**: server is Idle. Worker threads are drained (not
  terminated — they return to `cv.wait`).
  (`c_api_engine.cpp` `LUMICE_StopServer`, `server.cpp:922–976` `ServerImpl::Stop`)

### §3.5 Stateless Utility APIs

These functions have no shared state and are always thread-safe:

| Function | Precondition | Notes |
|----------|-------------|-------|
| `LUMICE_GetCrystalMesh(crystal, sample_seed, out)` | `crystal != NULL`, `out != NULL` | Samples one shape from `crystal`'s distributions via the core sampler; `server` param removed |
| `LUMICE_ValidateRaypathText(text, kind, out_state, out_msg, size)` | all pointers non-null | Pure validation |
| `LUMICE_IsLegalFace(kind, face)` | none | Pure function |
| `LUMICE_MaxFov(type)` | none | Pure function |
| `LUMICE_XyzToSrgbUint8(xyz_in, out, count, scale)` | `xyz_in != NULL`, `out != NULL` | Batch conversion |
| `LUMICE_XyzToSrgbUint8WithBackground(xyz_in, out, count, scale, bg_linear)` | all pointers non-null | Batch conversion with an additive linear-RGB background |

### §3.6 Zero-output completion contract (all-black simulation)

**Contract**: a simulation that runs to completion but produces *legitimately
zero* renderable output (every ray filtered or absorbed) MUST still report
`has_valid_data = 1` once it reaches `LUMICE_SERVER_IDLE`. An all-black image is
a valid answer, not an "incomplete" state. A buffered poller's completion
predicate is `has_valid_data && state == IDLE` (see `test/e2e/capi_runner.py`),
so if `has_valid_data` never flips on an all-black run, the poller waits for
valid data forever and times out (observed: 600 s hang).

**Mechanism**. `has_ever_consumed_` is set when a batch is consumed in `ConsumeData`.
`AcquireResultFrame` additionally requires the frozen frame to have valid data and to belong
to the current epoch. An earlier epoch's pixels remain invalid even after new data arrives.
Each produced batch carries
`root_ray_count_ > 0`, which distinguishes it from the queue-shutdown sentinel
(`rays_` empty AND `root_ray_count_ == 0`); the sentinel breaks the loop and is
never treated as data.

**The trap (and the fix)**. `ConsumeData` gates consumption on
`has_renderable = !outgoing_d_.empty() || !rays_.Empty()`. On a *zero-exit
batch* both are empty, so the batch is correctly **not** accumulated (a black
batch must not bias the image). The original code left it at that — which on the
**exit-seam path (Metal + CUDA)** meant `has_ever_consumed_` was never set, and
an all-black simulation hung the poller. The **legacy CPU path never hit this**
because its `rays_` is always non-empty (it carries every ray segment, not just
exits), so `has_renderable` stayed true regardless of filtering. The exit-seam
path was the first consumer to surface the gap; the impossible-raypath-filter
parity test (`ms_filter_leak_impossible.json`, all rays filter-fail) is the
reproducer.

The fix (`server.cpp` `ConsumeData`, the zero-exit `else` branch): on a
completed zero-exit batch, still **set `has_ever_consumed_ = true`** (the run
produced valid data — zero intensity) and **set `snapshot_dirty_ = true`** (so
`PrepareSnapshot` emits a clean zero frame; without it `did_snapshot` stays
false and no snapshot is ever prepared). It still does **not** call
`c->Consume()` — there is nothing to accumulate.

> **Lesson**: "valid data" is a *completion* predicate, not a *non-emptiness*
> predicate. Do not infer completion from the presence of renderable output —
> they are different questions, and a backend that emits only exits (exit-seam)
> rather than full ray buffers (legacy) makes the difference observable.

---

## §4 Thread Safety Model

| Function | Thread-safe | Protection | Notes |
|----------|-------------|------------|-------|
| `LUMICE_CreateServer*` | No | — | Global logger sink registration is not atomic |
| `LUMICE_DestroyServer` | No | caller-owned teardown barrier | Before destroy, stop new server-taking calls and wait for every in-flight call on that wrapper; after destroy, no server-taking call is valid. Already-acquired frames remain independently owned. |
| `LUMICE_CommitScene` / `ContinueRender` / `StartRaypathAnalysis` | No | — | Run-start mutators share the server's single-owner rule; cross-kind running sessions are rejected, not serialized |
| `LUMICE_SceneCreate` / `Clone` / `Destroy` / `Add*` / `Set*` | Per-handle | — | A handle has no internal locking, so one handle has one owner thread. Distinct handles are fully independent — building two scenes on two threads is safe. |
| `LUMICE_SceneToJson` / `SceneFromJson` / `SceneFromJsonFile` | Per-handle | — | Never touch a server. `FromJson*` only writes the fresh handle it allocates. |
| `LUMICE_StopServer` | No | — | Direct state/queue mutation |
| `LUMICE_SetLogCallback` | No | static bool (non-atomic) | First-call sink registration has a race window |
| `LUMICE_SetLogLevel` | Conditional | spdlog internal lock | Thread-safe for concurrent calls; ordering not guaranteed |
| `LUMICE_QueryServerState` / `GetSimLifecycle` | Yes | internal mutexes + atomics | Read-only lifecycle polls; each returned field is individually current |
| `LUMICE_GetDrainStatus` / `GetSimRayCount` | Yes | atomics | Cheap O(1) read-only polls; no snapshot or render |
| `LUMICE_AcquireResultFrame` | Yes | `do_snapshot_mutex_` (serializes the two-phase snapshot pass) + `consumer_mutex_` (reads `has_ever_consumed_`) + atomic `published_frame_` load | Materializes a pending snapshot if any, then hands the caller an independent, reference-counted share of the published frame — see §9 |
| `LUMICE_ReleaseResultFrame` | Per-handle | caller-owned handle lifetime + atomic `shared_ptr` control-block refcount | NULL-safe no-op. All reads and borrowed-pointer uses on one wrapper must finish before that wrapper is released exactly once. Distinct acquired wrappers may be read or released concurrently; the publication's pixels are freed only when its last holder releases. |
| All `LUMICE_FrameGet*` functions | Yes while that frame handle remains live | none needed for immutable frame data | Multiple threads may read the same live wrapper, but `ReleaseResultFrame` on that wrapper must wait for every read and borrowed-pointer use to finish. |
| `LUMICE_SetRaypathColors` / `LUMICE_SetNaturalVisible` | Yes* | `consumer_mutex_` (TicketMutex) | Display-time only: updates color/visible/solo/z-order/mode or natural visibility on the active class table, sets `snapshot_dirty_`. Never touches Stop/Start/`scene_generation_`/`committed_epoch_`/`consumers_`. *Safe vs `AcquireResultFrame`/`FrameGet*`. Concurrent control mutations, including `LUMICE_CommitScene`, remain outside the supported single-owner contract. |
| `LUMICE_SetCompositeBackground` | Yes* | `consumer_mutex_` (TicketMutex) | Display-time only: updates the composite-path background linear RGB, sets `snapshot_dirty_`. Never touches Stop/Start/`scene_generation_`/`committed_epoch_`/`consumers_`. *Same caveat as `LUMICE_SetRaypathColors`: safe vs `AcquireResultFrame`/`FrameGet*`, not vs a concurrent `LUMICE_CommitScene`. |
| `LUMICE_GetCrystalMesh` | Yes | — | No shared state (no `server` param; uses a local RNG per call) |
| `LUMICE_ValidateRaypathText` | Yes | — | Pure function |
| `LUMICE_IsLegalFace` | Yes | — | Pure function |
| `LUMICE_MaxFov` | Yes | — | Pure function |
| `LUMICE_XyzToSrgbUint8` | Yes | — | Pure function |
| `LUMICE_XyzToSrgbUint8WithBackground` | Yes | — | Pure function |


**Mutex types**:

- **`TicketMutex`** (`server.cpp:41–63`): FIFO spinlock using
  `atomic<uint32_t>` ticket/serving counters. Prevents starvation that
  occurs with Windows SRWLOCK under high-frequency locking
  (see [`doc/rendering/accumulator-consumer-architecture.md` §4.1](../rendering/accumulator-consumer-architecture.md)).
- **`std::mutex`**: used for `do_snapshot_mutex_`, `status_mutex_`,
  `start_mutex_`, `prod_mutex_`, `scene_mutex_`.

**Practical rule**: a single "owner thread" should serialize the non-thread-safe run operations
(`Create`, `CommitScene`, `ContinueRender`, `StartRaypathAnalysis`, `Stop`). While the server
handle remains live, other threads may poll lifecycle/drain/ray-count state and acquire frames
concurrently with those operations under the protections listed above. Teardown is a separate
boundary: stop new server-taking calls, wait for every in-flight call to return, then `Destroy`;
no server call may overlap or follow it. Already-acquired frames may outlive the server. Threads
may read one live frame wrapper concurrently, but all such reads and borrowed-pointer uses must
finish before that wrapper is released exactly once; distinct acquired wrappers do not share this
wrapper-lifetime constraint.

---

## §5 Sentinel Pattern & Overflow Protection

### §5.1 Convention

Result retrieval APIs use a sentinel-terminated array pattern. The sentinel
is a zero-initialized struct written at `out[count]` **only** when
`count < max_count` (i.e., there is a spare slot).

| Function | Sentinel field | Sentinel value |
|----------|---------------|----------------|
| `LUMICE_FrameGetRender` | `img_buffer` | `NULL` |
| `LUMICE_FrameGetComposite` | `img_buffer` | `NULL` |
| `LUMICE_FrameGetRawXyz` | `xyz_buffer` | `NULL` |
| `LUMICE_FrameGetColorAssignment` | `natural_xyz[0]` | `NULL` |

`LUMICE_FrameGetStats` is NOT part of this table: it has no `max_count` and returns exactly one
value (an all-zero `LUMICE_StatsResult` when the frame carries no stats), so there is no array
to terminate.

When the array is full (`count == max_count`), **no sentinel is written**.
This is the key safety property — writing a sentinel when the array is full
would be an out-of-bounds write.

### §5.2 Bug History & Fix (5287efe)

**Bug**: prior to commit `5287efe`, the sentinel guard used `<=` instead
of `<`:

```cpp
// BEFORE (buggy)
if (count <= max_count) {          // wrote sentinel even when count == max_count
    memset(&out[count], 0, ...);   // out[max_count] is OOB when count == max_count
}
```

When `max_count=1` and `results.size()=1`, `count=1 == max_count`, and
the write to `out[1]` was out-of-bounds.

**Fix** (originally applied to the removed server-taking getters; the same `count < max_count`
guard carried forward into their v4.15 replacements, `LUMICE_FrameGetRawXyz`,
`LUMICE_FrameGetComposite` and `LUMICE_FrameGetRender` in `c_api_engine.cpp`):

```cpp
// AFTER (fixed)
if (count < max_count) {
    std::memset(&out[count], 0, sizeof(...));
}
```

**Regression test**: `test/regression-sentinel/test_capi_sentinel_overflow.py` exercises
3 configs × 12 rounds = 36 server lifecycles using `max_count=1` to guard
against reintroduction.

### §5.3 Caller Contract

There are two valid calling conventions:

**Sentinel iteration** (requires N+1 array):

```c
LUMICE_RawXyzResult arr[N + 1]{};   // value-initialize to all zeros
LUMICE_FrameGetRawXyz(frame, arr, N);
for (int i = 0; arr[i].xyz_buffer != NULL; i++) {
    // use arr[i] — valid until LUMICE_ReleaseResultFrame(frame)
}
```

The caller must value-initialize the array (`{}` or `memset`) so that
natural zero values act as sentinels even when the API fills all N slots
(in which case no API-written sentinel exists at `arr[N]`).

**Direct index access** (exact-size array):

```c
LUMICE_RawXyzResult arr[N];
LUMICE_FrameGetRawXyz(frame, arr, N);
for (int i = 0; i < N && arr[i].xyz_buffer != NULL; i++) {
    // use this valid row; a full array has no sentinel
}
```

No spare slot is needed when iteration is bounded by the capacity.

---

## §6 The Single Commit Path

Up to v4.11 there were two commit surfaces — a JSON-string one
(`LUMICE_CommitConfig` / `FromFile`) and a wide-C-struct one
(`LUMICE_CommitConfigStruct`) — that met at the same internal
`Server::CommitConfig(json, out_reused)`. v4.12 removed both. Every
configuration, however it was authored, now reaches the core through
`LUMICE_CommitScene`.

### §6.1 Two authoring routes, one commit

```
  JSON text / file ──> LUMICE_SceneFromJson{,File} ──┐
                        (JsonToConfig -> ConfigToJson)│
                                                      ├─> scene->root ──> LUMICE_CommitScene
  SceneCreate + Add*/Set* ────────────────────────────┘        │             (CommitJsonToServer)
                        (per-section encode helpers)            │                   │
                                                                v                   v
                                                        LUMICE_SceneToJson   Server::CommitConfig(json, &reused)
```

The two authoring routes converge *before* the commit, on one JSON document
(`scene->root`), because they share the same per-section encode helpers. That
shared encoder is the mechanism — not a coincidence — behind the property
`scene->root == ConfigToJson(equivalent config)`, asserted byte-for-byte in
`test/unit-correctness/server/test_c_api_scene.cpp`. Because the routes converge
on a document rather than on a call, reuse judgement and re-simulation
triggering cannot diverge between them: `CommitJsonToServer` sees no evidence of
which route produced its input.

### §6.2 Why `CommitJsonToServer` stays a separate function

`LUMICE_CommitScene` is its only caller today. It remains factored out because
the core commit call, the error log, the error-code mapping and the
`out_reused` write-back are one unit: a future second producer of an
already-encoded document must reuse it verbatim rather than re-derive it. This
is the same reasoning that kept the two v4.11 entry points behaviorally
identical.

### §6.3 What the struct path bought, and where it went

The scene handle still avoids a full JSON string round-trip on GUI commits and exposes
`out_reused` to all callers. Legacy `Add*`/`Set*` calls build the scene from typed values;
`LUMICE_SceneSetExclusiveColors` accepts the **color subobject** as JSON plus a positional
ID array after scattering assembly. It deep-copies and replaces the entire color block,
including any legacy classes. The common commit path validates references and compiles rules.
Empty exclusive `classes` retains the block and natural planes; only legacy empty classes
can be omitted. See [C API](c_api.md) and [Colors](../gui/colors-design.md).

### §6.4 Display-time color setters

`LUMICE_SetNaturalVisible` changes only the exclusive natural layer's visibility, not its
accumulation. It uses the same lock and next-acquisition refresh as `LUMICE_SetRaypathColors`.
Neither mutates the original scene or an already acquired frame.

Changing **member structure** (population bindings, `match[]`, `combine`, `created`) is a
re-simulation event and must go through `LUMICE_CommitScene` (dirty → rebuild lanes →
re-accumulate). Changing only **appearance** (per-class RGB, `visible`, `solo`,
z-order, composite mode) does NOT need re-simulation: `LUMICE_SetRaypathColors`
mutates the active class table in place under `consumer_mutex_`, sets
`snapshot_dirty_`, and the next `LUMICE_AcquireResultFrame` / `LUMICE_FrameGetComposite`
re-composites the SAME accumulated per-class Y-lanes. It never advances the epoch or
clears the accumulator (AC2).
`class_count` must equal the committed class count, excluding natural XYZ (mismatch =
`LUMICE_ERR_INVALID_CONFIG` — the caller changed structure and must re-commit);
`z_order`, when non-NULL, must be a permutation of `[0, class_count)` (AC3). The
z-order is decoupled from the Y-lane physical index: the compositor sorts by
z-order but always indexes lanes by the original class position, so reordering
draw priority never re-binds a lane to another class's color (see
`doc/gui/gui-custom-spectrum-and-raypath-color.md` §4.0 as-built note).

---

## §7 SimData Side Effects of a Commit

### §7.1 Internal Reset Sequence

When a commit succeeds, the following sequence occurs
(`server.cpp:518–702`):

1. **Parse**: temporary `ConfigManager` parses JSON. On failure, the running
   server is untouched (only `status_` set to `kError`).
2. **`Stop()`** (`server.cpp:922–976`):
   - Sets `state_` to `kStopped`.
   - Shuts down `scene_queue_` and `data_queue_` (unblocks workers).
   - Calls `Simulator::Stop()` on each worker.
   - Waits for `active_workers_ == 0`.
   - Analysis session only (`mode_ == kAnalysis`): one `DoSnapshot()`, so the batches
     consumed since the last poll are published before the flags below discard them —
     a stopped analysis keeps its partial histogram readable. A render session skips
     this: its stop reads as idle with no data, as the next two bullets say.
   - Under `consumer_mutex_`: `snapshot_dirty_ = false`,
     `has_ever_consumed_ = false`.
   - Under `status_mutex_`: `status_ = kIdle`.
3. **Consumer decision** (under `consumer_mutex_`):
   - **Reuse path** (renderer key set unchanged, `NeedsRebuild`=false):
     calls `rc->ResetWith(new_config)` — resets accumulators, preserves
     buffer allocations.
   - **Rebuild path**: `consumers_.clear()` → construct new
     `RenderConsumer` + `StatsConsumer`.
4. **Update scene**: `active_scene_ = new SceneConfig`,
   `scene_generation_++`.
5. **`Start()`**: queues started, `state_` set to `kRunning`, threads
   woken via `start_cv_`.

### §7.1a The one run start that skips it — `LUMICE_ContinueRender`

`ServerImpl::ContinueRun` (v4.44) starts a run with **no** consumer decision: step 3 above does not
happen, so nothing `ResetWith()` / `Reset()` would clear is cleared, and the new rays land on top of
the previous run's planes, totals and anchor. What it does instead:

1. Reject unless the session is a render (`mode_ == kRender`), a render was committed
   (`active_scene_` non-null), and the lifecycle is not `RUNNING`. After a `COMPLETED` run, wait
   for the drain signal first — `Stop()` below would otherwise discard batches still queued for
   the consumer. The wait is capped at 5s (a generous multiple of a normal consumer pass); a call
   that hits the cap rejects with `Error::ServerError` instead of proceeding to `Stop()` anyway —
   code review round 1, Major #1: the earlier behavior (warn, then continue and drop the undrained
   batches while still returning success) contradicted this function's own "no traced ray is
   dropped" guarantee.
2. **`Stop()`** — the same function as step 2. After a user stop it is a no-op; after a natural
   completion it releases the workers still parked inside `Simulator::Run()` on the empty queue,
   so that every worker re-enters `Run()` in step 5. It clears `snapshot_dirty_` /
   `has_ever_consumed_` as always; the continuation's first batch raises them again.
3. Hand every render worker a one-shot continuation index (monotonic per server,
   `Simulator::SetContinuationIndex`). `Run()` derives this run's seed from it, and that single
   value feeds both CPU generators (fixed seed) and the trace backend's `SessionSpec::seed` —
   which is what keeps the GPU routes, whose backends are created per `Run()` and restart their
   device ray counters, from replaying the first run's rays.
4. Rebind `active_scene_` to the committed scene with the new budget; `scene_generation_` is
   left alone (no batch survived step 2 to be told apart), `committed_epoch_` is **advanced**.
   The epoch is not a "reset happened" marker: the drain signal and a frame's freshness are keyed
   on it, and a continuation that kept it would read as already drained from its first instant.
5. **`Start()`** — unchanged.

Like `CommitConfig`, `ContinueRun` has no internal serialization of its own against a concurrent
call to itself or to `CommitConfig` — both mutate `active_scene_` / `scene_generation_` /
`committed_epoch_` under the same single-writer assumption every C API mutator here already
relies on (code review round 2, Minor #1). This is an existing convention made explicit, not a
new restriction.

### §7.2 Buffer Lifetime Rules

| Field | State after a commit |
|-------|------------------------|
| `has_ever_consumed_` | `false` — new simulation data required |
| `snapshot_dirty_` | `false` |
| `snapshot_generation_` | **Unchanged** — only `PrepareSnapshot` increments it; poller tracks its own `last_generation_` |
| A frame ALREADY acquired before the commit | **Still fully valid.** Its image, XYZ and assignment pointers keep working exactly as before — see the rule below |
| `has_valid_data` (C API field) | `0` on the NEXT acquired frame — maps from `has_ever_consumed_=false` |
| A frame's `StatsResult` | Frozen to whatever snapshot that frame was built from — never rewritten in place, so it cannot go stale under a held frame |

**Rule (v4.15, see §9 for why this replaced the old one)**: image, XYZ and assignment plane validity
is governed by **frame lifetime, not commit lifecycle**. A `LUMICE_ResultFrame` is an immutable,
independently reference-counted publication — `LUMICE_CommitScene` never reaches into a frame a
caller is holding, on either the reuse or the rebuild consumer path, because a commit produces
new consumer state but never mutates a previously published frame's pixel storage in place. A
pointer obtained from `LUMICE_FrameGet*` stays valid until `LUMICE_ReleaseResultFrame` is called
on **that specific frame** — independent of how many commits, or how many newer frames, happen in
the meantime. The release is the end of that wrapper's lifetime, so it must occur only after every
`FrameGet*` call and every use of a borrowed pointer on that wrapper has finished.

This is a stricter, simpler guarantee than the pre-v4.15 rule it replaces ("valid until the next
getter call, and invalid across a rebuild"), not a relaxation of it: everything that used to be
guaranteed valid still is, and pointers that used to silently go stale (or dangle, on the
composite path) now stay valid until the reader is done with them. A caller that wants FRESH
data after a commit still needs to acquire a new frame — `LUMICE_CommitScene` does not implicitly
refresh frames a caller is already holding — but that is a request for new data, not a lifetime
hazard on old data. The GUI poller acquires a fresh frame on every poll cycle regardless.

---

## §9 Result Lifetime & Ownership

### §9.1 The Invariant

**A reader must hold a real share of a result's lifetime for as long as it reads that
result.** Not a pointer with no lifetime attached, not a promise that the server will be
"careful" — an actual share, enforced by a type the reader holds (`LUMICE_ResultFrame*`) and
gives back explicitly (`LUMICE_ReleaseResultFrame`). Everything else in this section is either
evidence for why the invariant is necessary or a record of a direction that looked like it
would satisfy the invariant and did not.

Raypath result handles apply the same ownership rule to a different product: each handle owns
its frozen typed value rather than borrowing storage from its Scene or Workspace. Borrowed
scalar arrays and UTF-8 strings remain valid until that result's Destroy, including across
Scene/Workspace destruction and later queries. Read-only getters and optional `ToJson` calls may
overlap, but the caller must finish both getter calls and borrowed-pointer uses before Destroy.
A `LUMICE_PathWarmData` extracted from a result owns its own candidate after the source result
is destroyed. A workspace cache may share frozen storage, but its replacement or destruction
does not govern the lifetime of a result already returned to the caller.

Before v4.15, the API's result-retrieval surface was six server-taking getters
(`LUMICE_GetRenderResults`, `LUMICE_GetCompositeResults`, `LUMICE_GetRawXyzResults`,
`LUMICE_GetRawXyzAndCompositeResults`, `LUMICE_GetStatsResults`, `LUMICE_GetCachedStats`). Each
handed back a pointer into memory the *server* owned, valid — per the old contract — "until the
next getter call on the same server". That contract gives the reader nothing: it describes when
the memory happens to still be there, not a lifetime the reader controls. Two recurrences under
that contract, roughly four and a half months apart, are why this document treats it as settled
rather than case-by-case judgment — and the second recurrence happened INSIDE the structure the
first recurrence's fix introduced (§9.2).

### §9.2 Two Recurrences, Same Root Cause — the Second One Grew Inside the First One's Fix

| | `34400c17` (2026-03-18) | `2836f399` (2026-08-04, this scrum) |
|---|---|---|
| **What broke** | `DoSnapshot()` read/wrote consumer state outside `consumer_mutex_` while a concurrent `CommitConfig` restart path could clear `consumers_` from another thread | `DoSnapshot()`'s Phase 2 `std::move`'d a freshly built `composite_results_` over `cached_composite_results_` — the SAME storage location a reader's earlier `img_buffer` still pointed into |
| **Storage shape** | Consumer-owned buffers, read directly with no lifetime handoff to the caller | `cached_render_results_` / `cached_stats_result_` (introduced BY this fix) plus, later, the sibling `cached_composite_results_` (added by the per-raypath-color feature) — all overwritten in place on every snapshot |
| **Fix applied** | Stop reading consumer-owned memory directly: cache results under `snapshot_mutex_`, populated by `DoSnapshot()` under `consumer_mutex_`, read lock-free thereafter ("cache + swap") | Ownership model: stop overwriting a cache in place; `DoSnapshot()` PUBLISHES a new immutable, reference-counted frame instead |
| **Confirmed by** | Code audit of the `consumers_` race | ASan — ground truth, not inference (see the `2836f399` commit message: "被 std::move 覆写的那次正是已由 ASan 坐实的 use-after-free") |

**Why moving the storage does not fix this class of bug — the sharpest evidence is that `34400c17`
already tried it.** `34400c17`'s fix WAS a storage relocation: move results out of consumer-owned
buffers into a dedicated `cached_*_results_` cache, populated under a lock. That genuinely closed
the race it targeted. But the cache it introduced kept the one property that makes this class of
bug possible — a reader holds a raw pointer into memory the *server* still considers itself free
to overwrite, with no lifetime share of its own. Four and a half months later, the per-raypath-
color feature added `cached_composite_results_` as a same-shaped sibling to that cache — same
"populate under a lock, overwrite in place, `std::move` a fresh result over the old one on every
snapshot" pattern — and reproduced the identical defect, this time confirmed as a live UAF by
ASan rather than reasoned about from a race description. The recurrence is structural, not a
missed lock: relocating the cache one more time (a different member, a different mutex, a
different consumer) would only relocate the *next* recurrence, exactly as it did the first time.
The fix had to change *who owns the memory*, not *where the memory lives*. That is what
`LUMICE_ResultFrame` does: `DoSnapshot()` now PUBLISHES a new immutable frame
(`server.cpp:756–830`) rather than overwriting a cache, and the previous frame survives for
exactly as long as its last holder keeps it (`server.hpp:189–208`).

### §9.3 Rejected Directions

Recorded so a future contributor who reaches for one of these first sees why it was already
tried and reverted, rather than re-deriving the same dead end:

1. **Delete the `std::move`, rewrite the cache in place instead.** Looks like it removes the
   free-then-use-after — it does not. A reader's pointer would now observe *torn* data (a
   partial overwrite mid-read) instead of freed data. Torn data on the composite path is not
   hypothetical here: it is the exact failure mode the mono (`snapshot_image_buffer_`) and raw-xyz
   (`snapshot_xyz_`) paths already have, and rewrite-in-place is how they have it. This direction
   trades a crash (loud, ASan-visible) for silent pixel corruption (quiet, easy to ship). Rejected.
2. **"A stable buffer means the worst case is a stale read."** Disproven by measurement, not
   argument: the composite path's `cached_composite_results_` — the exact buffer this scrum's
   `2836f399` replaces — was confirmed by ASan to be a genuine **use-after-free**, not a stale
   read. The premise (stable allocation ⇒ bounded staleness) does not hold once the allocation
   itself gets freed and replaced by `std::move`, which is exactly what a snapshot does. Before
   this scrum's fix, the two consumer-owned buffers (mono `snapshot_image_buffer_`, `xyz`
   `snapshot_xyz_`) genuinely WERE allocate-once-and-rewrite, so for THOSE two the failure mode
   really was bounded to torn/stale reads rather than UAF — but that boundedness was a fact about
   those two specific structures at the time, not a general property of "stable buffer", and it
   stopped applying the moment a caller held a pointer across the frame boundary the old contract
   never gave them, which is exactly the shape the composite path took. The landed fix does not
   rely on that distinction surviving: `snapshot_image_buffer_` / `snapshot_xyz_` are now ALSO
   `FrameBufferPool`-backed and re-pointed to a fresh buffer on every snapshot rather than
   rewritten in place (`render.hpp:116–123`), so mono and xyz get the exact same reference-counted
   protection as composite — the fix generalized to all three result kinds, not just the one that
   had already been caught by ASan.
3. **"Copy-out on every read is a structural non-improvement."** Circular: the poller's existing
   defensive copy (the thing this scrum's `poller-drop-defensive-copies` task removed) existed
   *because* of the exact lifetime defect this invariant now closes at the source. Citing that
   copy's existence as evidence the defect doesn't need fixing assumes the conclusion. Rejected.

### §9.3a Honest boundary — what the ASan evidence does and does not establish

The use-after-free above was reproduced **deterministically**, but by a *constructed* sequence:
a single thread deliberately holding a result pointer across two further getter calls, then
reading it. That is what makes it a reliable regression gate
(`test/unit-correctness/server/test_result_frame_lifetime.cpp`) — it fires every run, not
one in N.

What was **not** established is how often the equivalent interleaving arises on its own. Six
attempts to reproduce it from the natural two-thread production shape (the GUI poller worker
reading a frame while the main thread's save path drives a new snapshot) all came back clean —
but every one of those runs was **low-powered**: 85–475 reader windows per run, against a
measured snapshot-publish rate of roughly 7–9.5 per second, which puts the expected hit count
near zero even if the race is real. Those six clean runs are therefore **not** evidence that the
race does not occur in practice; they are evidence that ASan's overhead makes this particular
race expensive to sample.

Two things follow, and both are load-bearing:

- **Do not cite the clean runs as a safety argument.** "We could not reproduce it naturally"
  and "it does not happen" are different claims, and only the first one is supported.
- **The fix does not depend on the number.** A use-after-free that reproduces on demand is a
  correctness gate, not a cost/benefit tradeoff to be weighed against an incidence estimate.
  The frequency question was deliberately left open rather than answered badly.

If a future change ever needs the actual rate, the cheap route is *not* ASan — its slowdown is
what starved the sample count. Compare the published-snapshot generation counter immediately
before and after a reader's window: a generation that advanced inside the window is exactly one
free that occurred while a pointer was held, and it can be counted at full speed.

### §9.4 AC6's Three Versions — the Most Expensive Lesson of This Scrum

The acceptance criterion governing HOW the invariant would be enforced went through three
designs before landing. The first two each survived a full plan-review round before failing;
the record is kept because the *reason* each failed generalizes past this one AC.

| Version | Approach | Why it was wrong |
|---|---|---|
| v1 | A runtime "live frame count" counter | Replaces a contract with runtime detection, and the counter itself needs a lifetime story — it reintroduced the exact class of defect (a `shared_ptr<ServerImpl*>` deleter capturing a raw pointer) that this scrum exists to remove |
| v2 | C++ RAII wrapper + a `check_policies.py` gate requiring its use | **There is no RAII in C.** This promoted a C++ convenience for THIS project's own C++ consumers into the acceptance bar for the **C API surface**, and the gate it proposed cannot see, let alone enforce, anything about an actual external C caller — zero guarantee on the API surface it was meant to protect |
| **v3 (landed)** | Copy the API's own existing house rule (`lumice_scene.h` `LUMICE_SceneDestroy`): NULL-safe no-op, release exactly once, double-release is UB with **no sentinel** | acquire/release pairing IS the idiomatic C contract already used elsewhere in this API — not a defect to engineer away with C++ machinery |

**Two mechanism lessons, not just a design footnote:**
- A plan-review evaluates a plan **against the issue's stated acceptance criteria**. When an AC
  itself is wrong, every reviewer inherits that premise as a given rather than a candidate
  defect — this is why 6 of 8 independent review comments across four rounds all traced back to
  AC6's v1/v2 shape, and why none of those four rounds could fix it: nobody was positioned to
  question the requirement itself, only its implementation.
- The correct framing for "how much enforcement does a leak deserve" turned out to be: **the
  failure mode is a bounded leak, not memory corruption, and leaks are already detectable by
  tooling that exists independent of this project** (ASan / LSan / valgrind). Reaching for
  project-specific runtime machinery to detect what the platform already detects was solving an
  already-solved problem at the wrong layer.

### §9.5 Honest Boundary

The natural occurrence rate of the `cached_composite_results_` UAF in production was **never
measured**. The scrum's own natural-interleaving repro attempts (6 runs) were all statistically
low-powered (window estimates of 85–475, insufficient to bound a rare race) and came back
negative — that is a **null result under low power**, not evidence the race doesn't happen in
practice. Per this project's correctness-over-probability rule, a confirmed UAF is a
front-of-the-line defect regardless of how rarely it fires; "it probably doesn't happen much" is
not a rebuttal and this document does not make that claim.

### §9.6 Follow-on Items (Backlogged, Non-Blocking)

Surfaced during code review of the frame-ownership implementation. Both have since been
addressed; the entries stay because the *reasoning* is what a future reader needs, not the
to-do status.

1. **Object identity is not frame identity — `snapshot_generation_` is the only sameness test.**
   ✅ Now stated in `ResultFrame`'s type documentation (`src/server/server.hpp`). The trap has a
   different shape at each layer, and neither shape supports an address comparison:
   - **C++** (`ServerImpl::AcquireResultFrame`, returns `shared_ptr<const ResultFrame>`): the
     published frame is returned as-is when the read-time lifecycle fields already match, but
     re-stamped onto a **fresh shallow copy** when `has_valid_data_` or `epoch_` has moved. That
     copy carries the same `snapshot_generation_` and the same pixel payloads at a new address.
     ⇒ *a different address does not mean a new frame.*
   - **C** (`LUMICE_AcquireResultFrame`): the wrapper does `new LUMICE_ResultFrame_{…}`
     **unconditionally**, so two acquisitions never share an address even when they wrap the
     identical C++ object. ⇒ *address equality there is always false, hence useless.* And since
     `LUMICE_ReleaseResultFrame` frees the handle, a later allocation can reuse that address —
     so an address match can even be accidentally **true** across two genuinely different frames.
2. **Production-side RAII wrapping is not yet uniform.** ✅ Resolved. The three call sites that
   hand-rolled their own acquire/release wrapper (`main.cpp` with a named local class, `app.cpp`
   and `server_poller.cpp` each with an inline anonymous one) now share one:
   `src/util/result_frame.hpp`, providing `lumice::ResultFramePtr` (sole ownership) and
   `lumice::SharedResultFramePtr` (the shared shape `server_poller.cpp` needs, because it hands a
   share to the texture payload it materializes so the payload can point straight at the frame's
   buffers). It sits under `util/` because the CLI and the GUI both already include from there and
   `src/gui/` may not include `core/` or `config/`. It stays separate from the test-side
   `test/support/scoped_result_frame.hpp` on purpose: `src/` must not depend on `test/`, and the
   test helper answers a different question (a gtest `ASSERT_*` returning mid-case, plus an
   `err()` accessor to assert on).

---

## §10 Cross-Reference Index

| Source location | Document section |
|----------------|-----------------|
| `src/include/lumice_engine.h` (result frame API block comment + declarations; line numbers cited before the header split are gone) | §3.3 Result Frame APIs, §5 Sentinel Pattern |
| `src/server/c_api_engine.cpp` (`LUMICE_FrameGetColorAssignment`) | §3.3, §5.1 Frame borrow and sentinel |
| `src/server/c_api_engine.cpp` (`LUMICE_FrameGetRawXyz` sentinel) | §5.2 Overflow fix |
| `src/server/c_api_engine.cpp` (`LUMICE_FrameGetComposite` sentinel) | §5.2 Overflow fix |
| `src/server/c_api_engine.cpp` (`LUMICE_FrameGetRender` sentinel) | §5.2 Overflow fix |
| `src/server/server.hpp:189–222` (`ResultFrame` struct doc) | §9 Result Lifetime & Ownership |
| `src/server/server.cpp:843–863` (`ServerImpl::AcquireResultFrame`) | §3.3, §9 |
| `src/server/c_api_engine.cpp` (`CommitJsonToServer` — the shared commit tail) | §6.2 Why it stays factored out |
| `src/server/c_api_scene.cpp` (`JsonToScene` — the JSON→handle double hop) | §3.2 Known technical debt |
| `src/server/server.cpp:518` (`ServerImpl::CommitConfig` entry) | §7 SimData side effects |
| `src/server/server.cpp:964` (`has_ever_consumed_ = false` in `Stop()`) | §7.1 Reset sequence |
| `src/server/server.cpp` (`ServerImpl::ContinueRun`) | §7.1a The run start that skips the reset |
| `src/server/server.cpp` `ConsumeData` zero-exit `else` branch (`has_ever_consumed_`/`snapshot_dirty_` on all-black batch) | §3.6 Zero-output completion |
| `src/server/server.cpp:41–63` (`TicketMutex`) | §4 Thread safety (FIFO mutex) |
| `test/regression-sentinel/test_capi_sentinel_overflow.py` | §5.2 Regression test |
| `test/parity-cross-backend/backend/test_cuda_filter_parity.py::test_cuda_impossible_filter_produces_zero_intensity` | §3.6 Zero-output reproducer |
