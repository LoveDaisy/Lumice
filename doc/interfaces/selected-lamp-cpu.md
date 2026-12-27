# Selected Lamp CPU contributions

This engine-internal C++ contract supplies the same immutable events to future
selected-path preview, distance and Density consumers. It adds no public C API.
It follows the frozen-scene discovery in #898 and the real optical/placement
checks in #903 (merge `7d20620f8782a03579714afe6a343e2b4b0f6b70`). Upstream
context is GalliumBoride/Lumice `feature/analyze-lines` at
`8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5`; no upstream implementation is imported.

The current `MakeLampPlan` at `fbf009f5a76406d5045a583a437cd1b981dc5fa4`
remains the geometry and proposal authority.

The entry point is `RunSelectedLamp` in `core/selected_lamp.hpp`. Pass the actual
submitted frozen `SceneConfig`, the selected crystal id, representative literal,
actual discovery read symmetry, capture identity and discovery generation. The
request independently specifies roots, replications and ROI. The scene is copied
by value; later editor changes cannot change a retained result. Observer-relative
geometry uses O = (0,0,0); document eye-height metadata remains the caller's concern.

## Selection and coverage

Only the active first scattering layer participates, as in production Lamp
tracing. Every entry is retained, including repeated crystal ids with different
filters, proportions and allocation corrections. No selected-entry renormalization
is performed. `LegalMembers()` expands **PHYSICAL** P/B/D using the shape and
orientation ensemble. Actual events carry their unreduced literal. A legal member
with no observations remains unobserved; an empty result does not prove physical
zero. Frozen `FilterSpec` gates still use their existing filter semantics.

`kAuto` feeds each selected physical literal into the existing `MakeLampPlan` and
uses its current proposal only when all members pass its existing eligibility:
one generated regular-prism population, supported aspect ratio, 2–7 hits and side
entry. Each proposal still passes production optics and the original filter.
This also permits a complex filter without simplifying it: directed sampling
covers the selected literals, and the original complex predicate remains the
accept/reject authority. Unsupported selections use ordinary tracing and exact
postselection. `kOrdinary` provides the explicit comparison route. Entry metadata
reports which route actually ran; failed proposals remain charged to the batch.

Whole Sky and Cone accept exactly the outgoing **propagation** direction
`(-sky.x,-sky.y,-sky.z)`. Cone normalization, float dot, cosine and boundary ties
match `RaypathHistogramConsumer`; there is no chord-distance approximation or
epsilon. A sky-facing UI direction must be negated before filling the request.
The ROI is frozen with the result. A smaller later ROI filters these same events;
expanding beyond the sampled ROI requires another run.

Capture forces the legacy CPU route. GPU Analyze returns `kUnsupported` rather
than a successful empty result. The independent direct-transmission integral and
the residual exit reservoir are excluded. Their identities and coverage are a
separate delivery. `CompleteRenderDecomposition()` is always false: neither a
missing straight path nor independently subtracted Render energy creates a member.

## Records, normalization and independence

| Record | Meaning |
|---|---|
| `SelectedLampEvent` | An actual accepted spatial placement, sampled source point/offset, wavelength and float linear Y; references its optical exit |
| `SelectedLampOptical` | Actual root entry point/weight, incident and exit directions, exit point, refractive index, entry slot, root attempt, full literal and frozen geometry index |
| `SelectedLampGeometry` | Actual sampled closed-form body and production plane tables, shared by exits from the same small geometry batch |
| `SelectedLampEntry` | Original entry slot, attempted and initialized roots, correction and actual directed/ordinary route |
| `SelectedLampBatch` | One complete wavelength batch, replication seed, attempted root count, emitted exposure and ranges into all record arrays |

`SumY()` is the sum of the exact float Y values handed to discovery, accumulated
in double. It is not a normalized brightness. `Exposure()` sums the production
`emitted_energy_` values: nominal spectral emission weight times actual corrected
root equivalents, including failed roots. It is independent of how many exits,
placements or selected members were observed. A completed run's normalized
contribution is `SumY()/Exposure()`. A bin contributes `sum(bin Y)/Exposure()`;
its conditional fraction is instead `sum(bin Y)/SumY()`. Per-metre density also
divides by the actual bin width. Keep both distance tails.

Discrete spectrum lines retain their production weights and denominators.
Illuminants retain the traced wavelength/importance weight and the production
band-expectation denominator. The standalone run starts the existing allocation
route without an online allocation channel, so it deals by physical proportions;
an attached collector also preserves non-unit corrections when a Simulator batch
has an online channel. No allocation or transmission algorithm is changed.

Replications use distinct nonzero seeds. Every wavelength batch records its
replication, including zero selected contributions. Use `ReplicationY(i)` for
replication-level uncertainty. Exits from one `(batch, entry, root_attempt)` are
correlated. Placements sharing an optical index are reused observations;
`reuse` and `branch` retain their placement provenance. Neither placement count
nor successful-root count is an independent sample size. Fixed-seed exact replay
is local to the same platform, standard library, ISA and backend.
Each replication is consumed by exactly one uninterrupted `Simulator::Run`.
An early return, stop or exception invalidates that replication and the whole
estimate; another Simulator or a restarted Run cannot supply the missing blocks.
Only after a complete Run may the next replication begin with its distinct seed.
Selected runs start both CPU generators with fresh distribution adapters and
distinct deterministic seeds: the worker uses the replication seed, while TLS
uses its domain-separated derivation. This prevents direction/entry-face draw
coupling, including on the first root. A cached Gaussian sample from an earlier
task cannot alter replay. The caller's thread-local generator, including cached
samples, is restored on every exit.

## Identity and real-ray recovery

`SelectedLampIdentity{result->RunId(), event_index}` identifies one contribution.
The run id is process-local and distinct even for a repeated identical request;
it is not a persistence id. `Find`, `Replay`, `Position` and `Source` reject an id
from another run. Keep the `shared_ptr<const SelectedLampResult>` while using a
record reference. Replacing a displayed result does not mutate an older retained
result. Array accessors return const references; no writable array owner escapes.

`Position(id)` gives X = b·sky. `Source(id)` sums the actual sampler's source
center and offset in double. The float placement should close to this source
within float arithmetic error; source reconstruction is not a replacement draw.
The pose maps crystal body coordinates to world coordinates. Internal crystal
dimensions use the simulator's normalized shape scale; do not interpret a body
vertex offset as an independently specified physical crystal size in metres.

`Replay(id)` starts from the saved actual entry point and incident direction,
follows the saved literal through production `CrystalPlanes::Split` and
`PropagateOne`, and returns at most 64 actual body-frame interface points.
It allocates no heap storage and consumes no random numbers. `valid` checks the
literal against the actual encountered polygons and final exit. No average pose,
representative entry point or synthetic direct ray is substituted.

## Bounds and publication

Defaults are 8 replications × 2048 roots, physics batches of 256 roots and a
32 MiB managed-payload budget. Requests allow 1–64 replications, at most 2^20
roots per replication, physics batches of 1–1024 and at most 256 MiB. These are
interactive safety limits, not convergence guarantees. Weak paths may still have
too few independent observations; retain that limitation in the downstream view.

Arrays are reserved once: approximately half the remaining payload for events,
one quarter for optical provenance and one quarter for frozen geometry, after
charging the scene, request, legal members, batch and entry metadata. There is
no geometric compression or grid approximation. `RetainedBytes()` includes
unused capacity; `UsedBytes()` includes live records and frozen metadata.
Allocator overhead, the submitting copy, Simulator workspace, temporary outgoing
arrays and an older retained result add to process peak RSS. Holding two default
results therefore retains approximately 64 MiB before those additional costs.
The standalone runner destroys the ordinary full-sky `SimData` after each
wavelength; tracing workspace and outgoing arrays therefore cover one wavelength,
regardless of discrete spectrum length. Attaching a collector to a Simulator
preserves its ordinary output handoff by default for same-run observation.
A budget too small even for the fixed result envelope returns `kMemoryLimit`
with no sampling arrays; the small failure envelope itself cannot fit a one-byte
budget. A scene rejected before admission is not retained in that failure result.

Capacity is never handled by dropping individual weighted events. Overflow,
cancellation, explicit abort or an unfinished batch rolls back that whole wavelength's events,
optics, geometry and entry metadata. Earlier complete blocks remain diagnostic
evidence. The **whole run** then has no valid estimator: `HasEstimate()` is false,
`EstimateY()` and `ReplicationY()` return NaN. This prevents outcome-dependent
capacity stopping from masquerading as an unbiased estimate. `SumY()` and
`Exposure()` on such a result describe only its retained diagnostic blocks.
Cancellation is checked between geometry chunks and hits and when collecting
placements; allocation and the currently executing placement are not preempted.
Every observed cancellation is latched on the producer thread. Clearing the
external flag cannot revive a run or commit a wavelength with suppressed events.
A pulse missed by every poll leaves the complete fixed-seed result unchanged.
Publication transfers sole
ownership and seals the collector; no partially built generation is published.
Aborting an active batch is terminal; restart requires a new collector.
The collector is neither copyable nor movable. It uniquely owns writable storage
until `Finish()` transfers it to shared const ownership, with no writable alias.
Simulator record callbacks are private and require an active batch. After
publication, `StopRequested()` is true and other public collector operations
throw `logic_error`. At a valid replication boundary, `BeginReplication()`
returns false and latches terminal cancellation if a stop arrived after the
runner's loop check; malformed sequencing still throws `invalid_argument`.

## Consumer example

```cpp
lumice::SelectedLampRequest request;
request.capture_id = frozen_capture_id;
request.discovery_generation = frozen_generation;
request.crystal_id = selected_crystal_id;
request.representative = selected_literal;
request.physical_symmetry = actual_read_symmetry;
auto result = lumice::RunSelectedLamp(frozen_scene, request, &cancel);
if (result->HasEstimate()) {
  const double exposure = result->Exposure();
  for (size_t i = 0; i < result->EventCount(); ++i) {
    const auto& event = result->EventAt(i);
    const lumice::SelectedLampIdentity id{result->RunId(), i};
    // Both views reference this same identity and linear contribution.
    const auto position = result->Position(id);
    const double normalized_y = event.y / exposure;
    // Bin by event.placement.b, or project position; keep the original observer.
  }
  const auto actual_ray = result->Replay({result->RunId(), picked_event_index});
}
```

The persistent `SelectedLamp.*` native tests include a checked same-run consumer,
independent geometry/weight checks, distance conservation, source noncollapse and
point control, exact discovery cone comparison, physical-vs-label membership,
ordinary/directed replication checks, capacity, cancellation and retained lifetime.
