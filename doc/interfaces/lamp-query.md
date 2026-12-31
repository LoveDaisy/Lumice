# Linked selected Lamp queries

Internal C++ contract: `core/lamp_query.hpp`, in the sim layer; the scene-backed
C adapter lives in `lumice_query.h` (see [C API](c_api.md#frozen-scene-lamp-spatial-queries-lumice_queryh)). This extends the
immutable producer described in [selected-lamp-cpu.md](selected-lamp-cpu.md),
merged in #908 (`3401efb69932a0e08e0ad26e5136b04d0d1dcf0c`). Numerical
selection and distance evidence comes from #903
(`7d20620f8782a03579714afe6a343e2b4b0f6b70`) and discovery from #898
(`f860e5ec18588385f211a288a25ee51c79ce9a64`). Upstream context is
[GalliumBoride/Lumice feature/analyze-lines](https://github.com/GalliumBoride/Lumice/commit/8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5),
which supplies analytic outline and frontend context. No upstream code is imported.

## Same events, different questions

Create a `LampQuerySession`, call `Replace(source, request)` and run the returned
job on a caller-owned worker. `Run()` is synchronous and does no optical sampling,
ray lookup or replay. `Publish(job, result)` accepts only the current uncancelled
job's completed result. An invalid replacement leaves the previous job intact.
Replacing, cancelling or destroying the session cancels its current job. Query
results retain the exact `shared_ptr<const SelectedLampResult>` and submitted request;
an older retained result and its event identities remain usable after replacement.
The session retains its last successful result until a new one is published.
Callers must label it with its source and revision while a replacement is pending.

Angular ROI always uses outgoing propagation **minus sky**, through the producer's
`SelectedLampRoi::Contains` float dot/cosine predicate. The job derives a separate
normalized ROI once from the submitted request;
resubmitting a retained result's request therefore preserves the original float
predicate, including non-axis-aligned boundary ties. When the request uses a
sampled cone's exact stored centre, that centre is preserved without another
normalization. Direction normalization for display binning has no effect on
inclusion. Distance is the sampled `b` in
metres from the fixed physical observer O=(0,0,0). The interval is `[lower,upper)`.
World planes use `normal dot X <= offset`, including boundary ties, with X equal
to the producer's float `Position(id)`. Planes intersect. An orthographic screen
brush can become a through-screen world prism; a perspective brush can become a
world frustum, optionally bounded in depth. The query does not infer a unique
3D depth from a 2D brush.

The selection is the intersection of interval and planes, within the angular ROI.
`complement` reverses that intersection within the same ROI. `selected` plus
`complement` therefore recovers `roi`. Matching identities are in original producer
order, including distinct actual reused placements. The optional `identities`
array is only a producer-order prefix. A capped prefix can omit entire later
replications or wavelength batches; it is neither the selected mass nor a
representative sample. Use the complete point traversal below for projection,
native Density and selecting actual events for inspection.
A display camera rotation changes only projection bins; it never moves O or
changes a world selection.

The sky output is an equal-solid-angle numerical atlas: display longitude
`[-pi,pi)`, display z `[-1,1]`, lower z rows first. The proper orthonormal rotation
maps world sky to display coordinates. Every actual selected event contributes
once. This atlas is an internal linear-Y preview/reduction, with no tone mapping,
interpolation or claim of matching a particular display lens. A future display
adapter can project the retained real directions to its lens. `sky` holds bin
mass. `sky_per_sr` holds normalized selected contribution divided by full atlas
cell solid angle, available only for whole-sky sampled sources. It describes the
selected contribution averaged over that cell, including zeros outside the
selection, rather than a pointwise radiance or volume/crystal number density.

## Coverage and units

A whole-sky sampled source answers any angular query. A cone source answers the
same cone or a smaller cone with the identical stored centre. This uses exact
nested float thresholds without assuming precisely unit-length directions.
Displaced query centres are conservatively unavailable even when their ideal
unit-sphere caps would fit; capture Whole Sky for arbitrary later ROI centres.
No request for a larger/unsupported sky domain yields a partial-looking estimate:
`kCoverageUnavailable` returns no reduction. Cone samples retain their original
scope and never acquire full-sky per-solid-angle output by changing a camera.
Direct/reservoir coverage remains excluded as documented by the producer.

| Quantity | Definition |
|---|---|
| `mass.y` | Sum of the producer's exact float linear Y, accumulated in double |
| `contribution.value` | Sum Y / actual emitted exposure, including failed roots |
| selected/complement `fraction.value` | Sum Y / angular ROI Y |
| bin `fraction.value` | Bin Y / selected Y |
| finite interior `y_per_m` | Bin Y / actual width in metres |
| finite interior `contribution_per_m` | Normalized bin contribution / actual width |
| `sky_per_sr` | Normalized selected sky bin mass / full cell steradians |

Edges are finite, nonnegative, strictly increasing. An event on an edge belongs
to its right bin. Both `[0,first_edge)` and `[last_edge,infinity)` are always
returned, even when empty. Neither tail has a made-up finite width; its density
fields are NaN. Multiplying interior per-metre values by their widths and adding
both tail masses recovers selected Y. No clipped-tail renormalization is used.

## Uncertainty and diagnostic states

The independent sampling unit is a complete producer replication across **all**
wavelength batches and entries. Every replication is included, including those
with no selected events. Exits, spatial placements and reuse are correlated;
none increases the number of independent replications.

For replication numerator N_i and denominator D_i, R = sum(N_i)/sum(D_i).
The delta-method replication standard error is

```
SE(R)^2 = k/(k-1) * sum((N_i - R*D_i)^2) / sum(D_i)^2.
```

This is the sample variance of the residual divided by k times mean(D)^2;
expansion yields Var(N) + R^2 Var(D) - 2R Cov(N,D). Exposure and conditional
fractions use their respective denominators and retain covariance. It is an
asymptotic uncertainty estimate, not a guaranteed confidence interval. Finite-bin
SE per metre divides by the same width. No Gaussian confidence bound is invented.

`LampPrecision` distinguishes unavailable denominator, no positive replication,
fewer than four positive independent replications (or fewer than four total),
and an estimated SE. Conditional selected/complement and bin fractions require
at least four positive independent replications on **each** side of the split. The opposite
side's support is counted from positive events, never inferred by subtracting
rounded masses. If either side has zero support, precision is `kNoUsefulSamples`;
if either side has fewer than four, it is `kFewReplications`. `useful_replications`
reports numerator support and `complement_useful_replications` reports the other
side for fractions. This rule also applies when all observed events happen to
land in one bin or on one side of a finite brush. The structural ROI/ROI identity
has no other side and retains its exact unit fraction and zero SE when supported
by at least four replications. Exposure contributions use numerator support only.
Four is a conservative reporting floor, not convergence certification. Sparse
cases retain their point estimate and report NaN SE rather than zero precision.
Report total and both useful replication counts. A zero observation does not establish physical zero or support exclusion.

`kSourceIncomplete` preserves the producer's exact status: cancelled, capped
storage or unsupported source. Its diagnostic retained exposure and root counts
remain visible but no estimate is returned. Query allocation refusal is separately
`kMemoryLimit`; cancellation is `kCancelled`. `identities_capped` means only the
inspection ID list was capped: all masses and counts still include every selected
event. Discovery diagnostics are optional, explicitly unavailable by default and
validated against capture/generation. Chain overflow, bounded takeover error and
other energy remain distinct fields in **discovery's raw Y units**, never added
to this independently sampled result or mistaken for Monte Carlo uncertainty.

## Cost and cancellation

Queries scan accepted events once, then reduce at most 32,768 sky cells and 1,025
distance bins over at most 64 independent replications. They do not duplicate the
producer's optical/geometry backing. At most 32 world planes and 1,048,576 IDs
are accepted. Defaults retain at most 262,144 IDs with a 16 MiB query payload
budget; the configurable maximum is 64 MiB. Exceeding the calculated peak managed
payload refuses the query before reduction allocation. `payload_bytes` includes
result arrays, ID capacity, request metadata, temporary replication sums and
integer positive-event support counts. It excludes shared producer backing, allocator overhead, submitting job/request,
older retained queries and thread stack. These add to actual process peak RSS.
The maximum is a safety bound, not a latency promise.

The default eight-replication, 16 MiB budget fits a 256×128 atlas with 64 interior
distance bins and all 262,144 default identities. C POD atlas/bin copies occupy
additional adapter storage, as specified in [c_api.md](c_api.md#frozen-scene-lamp-spatial-queries-lumice_queryh).
Use the source's cached `DistanceBounds()` to build adaptive linear/log edges;
keep both tails when using its positive-Y 1%/99% bulk interval.

Cancellation is polled every 256 accepted-source records and after reduction.
Cancelled work cannot publish; no partially accumulated estimates are returned.
Job/revision identity also fences late complete results across sessions, including
identical revisions and sources. There is no internal thread or background task.

## Complete bounded point traversal

`LampQueryPointStream` pins one complete immutable `LampQueryResult` and its
producer. It traverses **every** matching actual event in source order, regardless
of `identity_limit`, including zero, without resampling or replaying optics.
Query reduction and traversal share one membership classification: the job's
once-normalized ROI, the half-open distance interval, inclusive world planes and
complement within the ROI. The stream retains that exact derived ROI rather than
normalizing the submitted echo again. Sky display rotation never affects points
or membership. No sky-atlas mapping is used by the stream.

Each `LampQueryPoint` owns only `{identity, position, sky, b, y}`. `identity`
is the original `{RunId,event_index}`, suitable for `InspectSelectedLamp` with
the retained producer and its submitting capture/generation. Position is the
producer's **float** `b*sky`, in world metres at O=0, exactly as used by plane
selection. Detail inspection also supplies a double product; its difference from
the point position is float rounding. `y` is the original linear Y, without
exposure, density, color or display normalization. Values contain no borrowed
event/geometry pointers and survive stream/source destruction.

```cpp
// query is a shared_ptr<const LampQueryResult> from a successful job.
lumice::LampQueryPointStream stream(query);
std::array<lumice::LampQueryPoint, 256> points;
for (;;) {
  const auto page = stream.Read(query, points.data(), points.size(), 4096, &cancel);
  if (page.status != lumice::LampPointStatus::kMore &&
      page.status != lumice::LampPointStatus::kComplete) {
    break;  // Withdraw the interrupted/obsolete traversal from the consuming view.
  }
  // Consume only points[0..page.count); keep the query's source and revision label.
  if (page.status == lumice::LampPointStatus::kComplete) {
    break;
  }
}
```

`capacity` must be 1–4096 and the nonnull caller-owned buffer must have at least
that many elements. `scan_limit` must be 1–65536 (default 65536). Invalid bounds
throw `invalid_argument` before any cursor/output changes. Each call returns at
most `capacity` values and examines at most `scan_limit` source events, including
rejected events; `scanned` reports those examinations. A `kMore` page may be empty:
continue until `kComplete`, which may itself contain points. Reading again after
completion returns `kComplete` with zero count and zero scanned. No clipping is
silent. Across a complete traversal, the sum of `scanned` is the source event
count and the sum of `count` is the query's selected event count.

Every read supplies the expected query object. A different object, even with
the same source and revision in another session, returns `kStaleView` with zero
count/scanned and leaves the cursor intact. This prevents applying an old cursor
to a new view. An explicitly retained old query remains readable after session
replacement, cancellation or destruction. Session cancellation fences query jobs,
not already-complete immutable views. Consumers cancel the old **stream** when
withdrawing a view. The constructor takes a weak query owner and locks it once;
expired, fabricated or unsuccessful queries return `kUnavailable`, never a
successful empty stream. Inspect `query->status` for the original failure reason.
`LampQueryResult` is default-constructible but cannot be copied, moved or assigned:
job provenance stays on the original object, exposed by the job only through a
const shared owner. A mutable fabricated result cannot inherit that provenance.

`Cancel()` is the stream's sole cross-thread operation; `Read` is single-reader
and callers must finish it before destroying the stream. A caller-owned atomic
stop flag can also be supplied per call. Cancellation is polled at entry, at
most every 256 examined records, and before returning a page. Any observed stop
is latched for that stream, including after the flag is cleared. `kCancelled`
has zero valid count; discard the output buffer contents and any incomplete
downstream aggregate. Previously delivered values remain ordinary values, not
a certificate of a complete selection. A fresh stream starts at the beginning.

The cursor holds one shared query owner, an index and a cancellation flag.
Construction and reads allocate no event-dependent storage; reads allocate no
heap memory. Output storage is caller-owned, at most `4096*sizeof(LampQueryPoint)`
per buffer; the implementation does not retain that buffer. Query/producer
backing, other cursors/buffers, consumer render targets, allocator overhead and
stack add separately to RSS. Each examined record does constant work bounded by
32 planes, with direct event/position access; across pages traversal is O(N),
including sparse selections. Each new traversal rescans the source. No full-event
copy, persistent point array, O(N) identity index, bitmap or source-sized cache
is introduced. This deliberately trades repeat sparse-scan speed for a fixed
memory bound; consumers may build their own separately budgeted reductions.
