# Filtered Sun entry sampling

Each generated Sun population uses one length-aware rule for both filter actions.
For each reachable recorded length n in [1,K], K is scene.max_hits (or kMaxHits
when no scene-bound proof is supplied). Each leaf describes possible records and
endpoint patterns for which matching is guaranteed regardless of interior hits
or ray state. Entry/exit terms are impossible outside their length interval. Inside, entry/exit orbit
constraints retain their joint symmetry; length-only terms allow every label.
Literal paths within the recorder's inline capacity are possible only at their own length. None always matches;
direction and crystal predicates remain possibly satisfied and unsatisfied.

AND combines compatible record constraints, intersecting necessary entry sets;
an impossible term makes its clause impossible. OR unions possible clauses.
Inclusion discards any expanded pattern containing a non-wildcard label absent
from the current crystal, then projects the remaining whole patterns onto first
labels at each length. Exclusion composes guaranteed endpoint patterns before
projection: AND intersects compatible patterns and OR unions them. An entry is
removed only when the union covers every physical exit at that length (at one
hit, exit equals entry). Both actions union their admitted labels across lengths.
This preserves adjacent interval coverage and rejects disjoint AND intervals before projection.
`P` and `B` use existing label equivalence; `D` retains ensemble gating.

Entry/exit terms, length-only terms, None, and literal paths of one or two hits
provide guaranteed endpoint patterns. Their coverage is evaluated on the live
physical face labels, after symmetry expansion, so equivalent exhaustive exit
unions and direct entry exclusions agree. Interior labels in longer literals,
direction and crystal identity remain conservative: they supply possible record
constraints for inclusion but no guaranteed endpoint matches for exclusion.
This boundary can retain extra entry faces, never remove a legal one.
Literals longer than the recorder's inline capacity (15 hits) provide no entry constraint
at any reachable length, falling back to stock projected sampling when support would depend on them.
Full physical support is represented by nullopt; an empty set is impossible.

`RestrictEntryAreas` maps those labels through each live crystal's `GetFn` and
`BuildEntrySubTris`. It enables the proposal only if admitted and excluded
positive-area triangles both exist and all areas and their sum are finite.
Empty, unrestricted or impossible support uses the original projected entry
path. No orientation, roll distribution, source altitude, path length or aspect
ratio heuristic participates. Lamp and externally supplied entry roots keep
their existing proposal. Later Sun continuation roots use their own population's
filter and geometry.

For a physical surface of area `S`, admitted area `A`, incident unit direction
`d`, and outward normal `n`, sample triangles with probability `area / A`, then
sample uniformly inside the selected triangle. Multiply the existing birth or
continuation weight by

```
max(-dot(d, n), 0) * A / (S / 2)
```

The resulting weighted area measure is exactly the projected incident measure
divided by `S/2`: `(dA/A) * cosine * A/(S/2)`. Every accepted physical path has
its first face in the conservative set. This argument is independent of pose
and of subsequent optical transport. The factor may exceed one when `A>S/2`;
it must not use the stock projected sampler's `min(1, ...)` bound. A backface
or exact zero projection is an emitted zero-weight miss, without redrawing.
There is no positive-weight epsilon cutoff.

CPU default workers and `CpuTraceBackend` share `InitRay_p_fid`. Metal and CUDA
share `sun_entry_shared.h` for native root generation and continuation; their
host-generation paths call the CPU initializer. Geometry carries one internal
wire convention: positive triangle area is admitted, negative is excluded,
and the sum of absolute areas is the physical surface. Restricted slices put
an excluded triangle first as a constant-time mode tag. Other slices call the
original projected sampler with its original random slots; device refinement
is a separate function to avoid increasing stock-kernel register pressure.
This metadata is neither serialized nor exposed through the public API. CUDA
geometry and filter uploads share an owned scene-content key covering source,
full crystal values, axis distributions and filters; identical sessions reuse
the uploads, while in-place changes invalidate both together.

The categorical selector operates on represented binary32 areas. If exact
integer dyadic masses fit in 32 bits, it selects a bounded integer ticket;
equal normalized significands cancel before summing. Otherwise uniform
triangle proposals use an integer-bit dyadic Bernoulli acceptance against a
strict power-of-two envelope. Neither method rounds a positive probability to
zero through a float CDF. GPU refinement uses a dedicated Philox4x32-10 counter
stream with separate
seed, root and entry-slot coordinates, producing fresh four-word blocks. CPU
refinement draws from a persistent dedicated mt19937 stream reset with the
worker seed. Neither advances the transport stream. Selection reserves one
original categorical
slot and triangle points use the original two point slots. The probability
proof conditions on random bits, as usual for Monte Carlo estimators; it is
not a proof of independence or surjectivity of the finite seeded generator.
Surface sums, point coordinates and weights retain the engine's float
arithmetic and its representability limits.

Root history and emitted denominators retain every attempt. Before the first CPU
optical
fan-out, exact zero-weight invalid-face misses are removed from active transport
with `SwapRayWithRecorder`, preserving recorder, component and hot-ray state
alignment. They never enter continuation buffers. GPU invalid-face lanes use
the existing termination path before continuation collection. Metal additionally
terminates an exact zero total Sun weight even when its entry-face metadata is
valid (for example, after multiplying a tiny carried weight); the Lamp shader
specialization retains its existing behavior.

Verification combines the independent double-geometry incidence oracle,
exhaustive short-path membership versus necessary support, nonuniform triangle
areas, factors above one, tiny positive projections, stock random-slot parity,
and real-device native/host/continuation readbacks. The end-to-end campaign
entry is `scripts/verify_full_face_sun_entry.py`; see
[MC verification](../testing/mc-verification.md) for the frame and display
oracle boundaries.


## Measured quality

The fixtures in `test/fixtures/full-face-sun-entry/` specify the literal,
P side-only thin plate, PB basal-only column, and two-layer side/basal scenes.
Paired warm-pipeline measurements against baseline `9dd418717` used eight
alternating arm pairs at identical 2 s commit-to-snapshot deadlines. Actual
acquisition times and completed counts are retained by the campaign runner.
The test machines were Apple M2 Max (CPU/Metal) and RTX 5090 D, CUDA 12.9
(sm_120, Linux baseline ISA). Default CPU used ten workers; positive-seed
legacy CPU and the explicit CPU backend were measured separately.

Full-domain linear XYZ RMS ratios (candidate / stock):

| Route | Literal | Side-only | Basal-only | Two layers |
|---|---:|---:|---:|---:|
| Default CPU pool | 0.357 | 0.690 | 0.227 | 0.684 |
| Seeded legacy CPU | 0.330 | 0.617 | 0.181 | 0.672 |
| Explicit CPU backend | 0.337 | 0.641 | 0.183 | 0.668 |
| Metal | 0.510 | 0.784 | 0.314 | 0.836 |
| CUDA | 0.515 | 0.738 | 0.402 | 0.802 |

The paired-bootstrap 95% upper bounds were below one for every listed scene
and route in linear XYZ, actual relative RGB, fixed RGB EV0 and fixed RGB EV+3.
References pooled raw fields and emitted energy: four independent 128 Mi-root
CPU, 512 Mi-root Metal and 1 Gi-root CUDA stock runs per scene. The literal
relative-display ruler required four independent 8 Gi-root CUDA references;
half-reference and leave-one-out checks then stabilized its verdict. That
independent physical target was also checked against the CPU/Metal literal
results. These are warm rendering-quality measurements, not cold shader
compilation or universal variance-improvement claims for every eligible shape.
The final negative-only mode-tag guard preserves stock handling of unordered
area values; its decisions are identical on the finite geometry measured here.

Controls retain the stock proposal and random slots. Fixed-count seeded CPU
unfiltered Sun and Lamp fields, RGB and emitted energy were bit-identical.
Metal and CUDA control intervals supported no regression; default-pool Lamp
linear error had a wide, uninformative interval even after twelve pairs, while
its RGB ratios stayed near one and its throughput did not decrease. No claim
of statistical equivalence rests on that noisy linear scalar. Weak basal RGB
at EV0 can quantize entirely to black; the runner reports such ratios as
uninformative rather than as zero error improvement.
