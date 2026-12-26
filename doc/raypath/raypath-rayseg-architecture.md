# RaySeg Architecture: Field Invariants, Chain Rules, and State Machine

This document specifies the run-time constraints of the `RaySeg` struct — field semantics,
initialization rules, state-machine transitions, and filter interface contracts. It
complements `doc/raypath/raypath-symmetry.md` (PBD symbolic semantics) and
`doc/raypath/filter-architecture.md` (filter routing design); see §5 for exact boundary.

**Target audience**: contributors working on the simulator core, filter subsystem,
multi-scatter propagation, or consumer pipeline.

---

## §1 RaySeg Field Semantics & Invariants

`RaySeg` is defined in `src/core/raypath.hpp`. Each field is listed below with its semantic role,
valid range, and sentinel values.

### Geometric Fields

| Field | Type | Semantics | Coordinate Space | Source |
|-------|------|-----------|-----------------|--------|
| `d_[3]` | `float[3]` | Ray direction (unit vector). | Crystal-local when `IsNormal()`; world-space after `RouteExit` rotation for outgoing/TIR. | `RaySeg::d_` |
| `p_[3]` | `float[3]` | Ray **end** point (not start point). | Same coordinate-space rule as `d_`. | `RaySeg::p_` |
| `w_` | `float` | Ray weight (intensity fraction). Non-negative for live rays; `-1.0f` is the TIR/filter-termination sentinel. | — | `RaySeg::w_` |
| `from_face_` | `IdType` | Polygon-face index the segment originated from (parent's `to_face_`). `kInvalidId` for the first segment of a chain. | — | `RaySeg::from_face_` |
| `to_face_` | `IdType` | Polygon-face index this segment hit. `kInvalidId` means "no hit" — either outgoing candidate or TIR-stopped. | — | `RaySeg::to_face_` |

### Chain & Identity Fields

| Field | Type | Semantics | Source |
|-------|------|-----------|--------|
| `prev_ray_idx_` | `size_t` | Legacy bookkeeping slot. The current CPU path initializes roots to `kInfSize` and has no reader that reconstructs a parent chain from it. | `RaySeg::prev_ray_idx_` |
| `root_ray_idx_` | `size_t` | Index of this crystal trace's entry segment in `all_data`; reset at each MS-layer crystal entry, then copied to hit-loop children. | `RaySeg::root_ray_idx_` |
| `crystal_idx_` | `IdType` | Index into `SimData::crystals_[]`. Range: `[0, kMaxCrystalNum)` or `kInvalidId` (init sentinel). | `RaySeg::crystal_idx_` |
| `crystal_config_id_` | `IdType` | `Crystal::config_id_` — ties the segment to its configuration-level crystal identity. | `RaySeg::crystal_config_id_` |
| `crystal_rot_` | `Rotation` | Crystal-to-world rotation matrix. Sampled per root ray; propagated to all children. | `RaySeg::crystal_rot_` |

The current-crystal face sequence is **not a `RaySeg` field**. A `RayBuffer` that tracks paths stores one
parallel `RaypathRecorder` in `recorders_` for each segment and exposes it through `RecorderAt(idx)`; fan-out,
buffer moves, and filter calls must carry the segment and recorder together. This split keeps
`sizeof(RaySeg) == 96`. The recorder itself is one self-contained value holding the whole sequence, and a
buffer carries that column only where a path is read (§2).

### State Flags

| Field | Type | Semantics | Source |
|-------|------|-----------|--------|
| `is_continue_` | `bool` | Set when this outgoing candidate continues to the next MS layer. Only meaningful when `to_face_ == kInvalidId && w_ >= 0`. Default `false`. | `src/core/raypath.hpp` (`is_continue_`) |

**Note (2026-05-28)**: `is_filter_dropped_` and `is_prior_filter_failed_`
plus the anchor-lane machinery were removed. Filter-fail rays now terminate
immediately in `RouteExit` by reusing the TIR sentinel (`w_ = -1.0f`), so no
cross-MS-layer "prior filter failed" flag needs to persist. See
`doc/raypath/filter-architecture.md §6` (removal rationale) and `§7` (current branch table) for
the authoritative post-removal semantics.

### N4 Construction-Time Invariants

Checked by `RaySeg::IsValidComplete()` in the single-segment `RayBuffer::EmplaceBack` overload
(debug-only via `assert`; definitions in `src/core/raypath.hpp` and `src/config/sim_data.cpp`). The
buffer-to-buffer batch overload copies previously validated slots and does not repeat the assertion.

| ID | Invariant | Predicate |
|----|-----------|-----------|
| N4-1 | `to_face_` in valid polygon range | Omitted — requires external crystal context. |
| N4-2 | `w_` is non-negative or the TIR sentinel `-1.0f` | `IsValidW(w)` |
| N4-3 | `is_continue_` implies `to_face_ == kInvalidId` | `IsValidContinueFace(is_continue_, to_face_)` |
| N4-4 | `crystal_idx_` in `[0, kMaxCrystalNum)` or `kInvalidId` | `IsValidCrystalIdx(crystal_idx_)` |
| N4-5 | `d_` and `p_` components are finite (no NaN/Inf) | `IsValidVec3Finite(d_)`, `IsValidVec3Finite(p_)` |

---

## §2 Ray Chain Construction & Traversal

### CPU hit scheduling

The default CPU pool selects a schedule once per wavelength in
`DefaultPoolSchedule`. Sun renders on macOS arm64 use `TraceOrderedSun` when
the worker has no segment observer, analysis chain or colour gate. Physical
filters, multiple scattering and adaptive allocation are supported. Other
platforms and observed runs use `TraceCrystalHit`. Lamp needs its child
selection and placement steps. The explicit `CpuTraceBackend` always uses
the batch schedule. GPU tracing has its own dispatch.

Both CPU schedules process one depth at a time, in parent order, reflection
before transmission. They compact entry misses in the same swap order.
`CrystalPlanes::Split` owns the optical pair. The two slab walks share the
source sign test, `SlabFaceT`, strict nearest-face comparison and endpoint
test. Both walks skip plane scans for negative-weight and outward
children. The batch walk packs the remaining children into contiguous
scratch arrays for vectorization across rays, then scatters intersections
back to the original sibling slots. Ordered Sun scans the planes of each
remaining child in order.
It avoids the strided gather and scatter and the full two-child array.
The scalar walk trades away vectorization across children. Paired M2 Max
and Ryzen 9950X runs motivated limiting it to Apple Silicon.

`RouteExit` rotates to world space, applies the physical filter, tags colour
when requested and draws once per accepted candidate, including at probability
zero. It inserts continuations before the existing layer shuffle. Immediate
Sun output uses the same wavelength emitter and allocation tally as batched
output. Neither consumes random numbers. The stop flag and explicit hit
budget are checked between depths, independently of recorder saturation.

Ordered Sun alternates pointers to two worker buffers. Either child or both
can survive. Each next-depth queue uses the first buffer's high-water
capacity and the existing single-insertion rule that reserves its last
slot, even when the other buffer is larger after a batch run. A fresh pair
needs two active capacities instead of three. Reuse retains earlier peaks.
A path is copied and extended only for an admitted survivor with another
hit to run. An exit borrows the parent's complete path until routing ends.

### Segment history

`SegmentHistory` appends every launched root before miss compaction, then
charges two segments per active parent, including TIR and rejected children.
The count saturates at the worker's retained history capacity. Only a full
history observer materializes these records in `all_data`. This count is
independent of the emitted energy denominator, which charges the first
layer's launches with their allocation corrections.

### `prev_ray_idx_` / `root_ray_idx_` Bookkeeping

- `InitRay_d_w_previdx` initializes first-layer `prev_ray_idx_` to `kInfSize`. The current tree walk,
  filter path, and consumers do not read it, and no current assignment turns hit-loop children into
  a parent-index linked list. It must not be used as one without restoring and testing that contract.
- `InitRay_other_info` assigns `root_ray_idx_` from the entry segment's forthcoming `all_data`
  position. Both schedules copy that value to reflect/refract children.
- `InitRayOtherMs` calls `InitRay_other_info` again, so the value names the root of the **current
  crystal trace**, not a root spanning the whole multi-scatter chain. Cross-layer analysis identity
  is carried separately by `RayBuffer::chain_ids_`.


### crystal_idx_ Chain-Aware Propagation

`crystal_idx_` is set once per crystal trace in `InitRay_other_info` and propagated to both child
segments in both schedules. It identifies which `Crystal` instance in
`SimData::crystals_[]` the segment belongs to.

### from_face_ / to_face_ Split

The `from_face_` / `to_face_` pair implements a linked-list of polygon faces along the ray:

1. **Entry segment** (`InitRay_p_fid`): `from_face_ = kInvalidId`, `to_face_` = sampled
   polygon face.
2. **Hit-loop children**: each child's `from_face_` = parent's
   `to_face_` (the face just hit); `to_face_` = result of the slab walk (next face hit, or
   `kInvalidId` for outgoing/TIR).

The source-face guard passed to `Propagate` uses the parent's `to_face_` via
`BufferWrapper` with `step=2` (shared by reflect+refract pair), NOT `from_face_`
directly.

### Parallel Raypath Recorder

A `RaypathRecorder` is one self-contained value: `size_` plus an inline array of `kMaxHits` (64)
face bytes, 65 bytes in all, trivially copyable. The whole sequence of a ray's current crystal
travels inside it, so copying a recorder copies its path and there is no second storage whose
slot numbering, cursor or ownership could run out or be violated. Only the prefix `[0, size_)`
is significant. `ExitFaceSeq`, the path copy an exit record carries across the device exit seam,
is the same type: one layout serves both roles.

Which buffers carry the column follows from where a path is read. A path is written while a ray
is traced and read at the moment its fate is decided — by the filter, the colour pass, the
analysis chain fold and the exit record — all of which happens on the hit-loop buffers
(`buffer_data[0]` / `buffer_data[1]`). So:

| Buffer | Face-sequence column | Why |
|---|---|---|
| hit-loop pair (`ResetHitLoopBuffers`) | tracked | written here, read here |
| continuation pools (`init_data[0]` / `init_data[1]`, `CpuTraceBackend`'s `cont_collect`) | none | only carry rays onward; the next layer's entry resets the path before anything reads it |
| `Simulator`'s history when a test observer is attached | tracked | the observer reads paths back |
| `AllocateAllData` history sink on the TraceBackend host-init paths | none | nothing reads a path back off it |

The choice is made per `RayBuffer::Reset` through `RecorderColumn` (`kTracked`, the default, or
`kNone`) by the same every-call rule as the chain-id column, and `HasRecorders()` reports it. A
copy into a column-less buffer drops the path; a column-less source contributes an empty path to
a tracked destination.

- `InitRay_other_info` calls `RecorderClear(i)` and appends the entry face with
  `RecorderAppend(i, crystal.GetFn(to_face_))`.
- In batch mode, `TraceRayBasicInfo` copies each parent recorder to both child slots through
  `RayBuffer::RecorderFanOut`: two plain value copies, the same for a two-face path and a
  sixty-four-face one.
- In batch mode, `FillRayOtherInfo` appends the next face for each child that hit one.
- `RayBuffer::EmplaceBack` moves the segment and its parallel recorder together across hit-loop
  buffers.
- Length is capped at `kMaxHits` (64). A full recorder ignores further appends; only the hit
  loop's last children reach a 65th face, and they never leave the crystal.

Because a continuation pool stores no path, the analysis chain id of a continuing ray is folded at
the hand-off, inside `RouteExit`, from the path `buffer_data[1]` still holds; the pool receives
the child id. The true exits of the same hit are folded by the caller in the same idx order, so
the two intern points visit rays in one fixed order.

---

## §3 Segment State Machine

### State Derivation

Segment kind is derived from two primary fields (`to_face_`, `w_`) and one 1-bit
flag (`is_continue_`). The four states are **mutually exclusive and exhaustive**
(source: `RaySeg::IsTir/IsNormal/IsContinue/IsOutgoing` in `src/core/raypath.hpp`):

```
                        ┌─────────────────────────────────────┐
                        │          w_ < 0?                    │
                        │   YES ──► TIR (also filter-fail;    │
                        │            see filter-arch. §7)     │
                        │   NO  ──┐                           │
                        │         │                           │
                        │    to_face_ != kInvalidId?          │
                        │   YES ──► NORMAL (in-crystal)       │
                        │   NO  ──┐                           │
                        │         │  (outgoing candidate)     │
                        │    is_continue_?                    │
                        │   YES ──► CONTINUE (next MS)        │
                        │   NO  ──► OUTGOING (emit)           │
                        └─────────────────────────────────────┘
```

| State | Predicate | Meaning |
|-------|-----------|---------|
| TIR | `w_ < 0` | Total internal reflection **or** filter-fail (the latter reuses the TIR sentinel; see `filter-architecture.md §7`). Absorbed by the simulator; never emitted. |
| Normal | `to_face_ != kInvalidId && w_ >= 0` | Ray hit another face; continues tracing inside the crystal. |
| Outgoing | `to_face_ == kInvalidId && w_ >= 0 && !is_continue_` | Ray exits crystal, passes filter (or no filter), does not continue to next MS. Emitted to output. |
| Continue | `is_continue_` (implies `to_face_ == kInvalidId && w_ >= 0`) | Ray exits crystal and continues to next MS layer. |

### Exit transitions

Both `CollectData` and `SunWave::Transport` call `RouteExit` in
`src/core/trace_ops.cpp`. See [the filter branch table](filter-architecture.md#7-collectdata-branch-table-design-a).
Normal segments remain in crystal-local coordinates until their next hit.
Materialized TIR segments rotate to world space for history. The ordered
schedule only charges their count.

### Reset Points Summary

| Field | Reset Location | Trigger |
|-------|---------------|---------|
| `is_continue_` | `CollectData` or `SunWave::Transport` | Every segment, every hit iteration |
| `is_continue_` | `InitRayOtherMs` step 1.4 | Pool-reuse guard for MS layer entry |
| Raypath recorder | `InitRay_other_info` | Each crystal initialization |

**Note (current layout)**: no cross-MS filter-failure state lives in `RaySeg` — a filter-fail sets
`w_ = -1.0f` and terminates. Cross-layer state that does exist today is kept in `RayBuffer` parallel
columns: `components_` carries the raypath-colour component mask, and `chain_ids_` carries the
analysis chain id. This preserves the `sizeof(RaySeg) == 96` hot-loop invariant.

---

## §4 Filter Interface Contract

### FilterSpec::Check Preconditions

`FilterSpec::Check(const RaySeg& ray, const RaypathRecorder& rec)` is called inside `RouteExit`
for outgoing candidates. At the call:

1. **Coordinate space**: `ray.d_` and `ray.p_` have already been rotated to world space through
   `crystal_rot_.Apply()`.
2. **Raypath**: `rec` holds the whole current-crystal sequence up to `kMaxHits`.
   The batch child owns it. An ordered exit borrows it from the active parent.
3. **Segment kind**: `to_face_ == kInvalidId && w_ >= 0` (outgoing candidate).

The segment and recorder are one logical input even though they occupy separate arrays. Calling a
raypath-dependent spec with a recorder from another slot violates the contract just as surely as
passing the wrong `RaySeg` did before the storage split.

### Inputs Consumed by Filter Implementations

| FilterSpec subclass | Inputs consumed | Source |
|--------------------|-----------------|--------|
| `NoneSpec` | None (always matches) | `src/core/filter_spec.cpp` — `NoneSpec::Match` |
| `RaypathSpec` | `rec` (`RaypathOrbit::Contains`) | `src/core/filter_spec.cpp` — `RaypathSpec::Match` |
| `EntryExitSpec` | recorder length and first/last face bytes | `src/core/filter_spec.cpp` — `EntryExitSpec::Match` |
| `DirectionSpec` | `ray.d_[3]` (world-space direction) | `src/core/filter_spec.cpp` — `DirectionSpec::Match` |
| `CrystalSpec` | `ray.crystal_config_id_` | `src/core/filter_spec.cpp` — `CrystalSpec::Match` |
| `ComplexSpec` | Delegates the same segment/recorder pair to sub-filters | `src/core/filter_spec.cpp` — `ComplexSpec::Match` |

### FilterSpec::Create

`FilterSpec::Create(config, crystal, axis_dist)` builds a spec from one scattering entry's filter
configuration plus its referenced crystal and orientation context (`src/core/filter_spec.cpp`). It
pre-computes the requested symmetry's canonical/orbit data and action. These are construction-time
computations; `Match()` is stateless and performs no per-ray mutation.


---

## §5 Boundary with raypath-symmetry.md

| Concern | This document | `doc/raypath/raypath-symmetry.md` |
|---------|--------------|--------------------------|
| RaySeg struct fields & invariants | §1 — full field table, sentinel values, N4 checks | Not covered |
| Ray chain bookkeeping (`root_ray_idx_`; `prev_ray_idx_` is currently legacy/unread) | §2 — current assignments and scope | Not covered |
| Segment state machine (TIR/Normal/Outgoing/Continue/FilterDropped) | §3 — derivation rules, CollectData branch table, reset points | Not covered |
| Filter interface contract | §4 — preconditions, consumed fields per FilterSpec | Not covered |
| P, B, D symmetry toggles | Not covered (see cross-ref below) | §3 — full toggle semantics, enabling conditions |
| Face-number encoding (fn) | §2 (briefly, as parallel recorder input) | §2a — face numbering convention table |
| Canonical form / orbit reduction | Not covered | §3-§4 — P/B/D reduction formulas |
| GUI filter behavior | Not covered | §6 — D checkbox, informational indicator |

### Cross-References

- Raypath face-number encoding and PBD symmetry: `doc/raypath/raypath-symmetry.md`
- Filter routing design (Design A), post-anchor-lane-removal branch table: `doc/raypath/filter-architecture.md §2/§7`
- Filter JSON configuration schema: `doc/configuration.md`
- Crystal orientation sampling: `doc/geometry/crystal-orientation-sampling.md`

---

## Appendix: Key Constants

| Constant | Value | Defined in | Usage |
|----------|-------|-----------|-------|
| `kInvalidId` | `0xffff` | `src/core/def.hpp` | "No face" / "no crystal" sentinel for `IdType` fields |
| `kInfSize` | `SIZE_MAX` | `src/core/def.hpp` | Legacy/unset sentinel for `prev_ray_idx_` |
| `kMaxHits` | `64` | `src/core/def.hpp` | Maximum recorded face count per crystal |
| `kMaxCrystalNum` | `16` | `src/core/def.hpp` | Upper bound for `crystal_idx_` (N4-4) |
| `kSmallBatchRayNum` | `32` | `src/core/simulator.hpp` — `Simulator::kSmallBatchRayNum` | Default CPU inner-loop batch size |
