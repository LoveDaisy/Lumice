[中文版](configuration_zh.md)

# Configuration Reference

This document provides a detailed description of the configuration file format, the meaning of each configuration field, default values, and validation rules.

## Configuration Overview

The configuration file uses JSON format and contains the following main sections:

- `crystal`: Array of crystal definitions
- `filter`: Array of filter definitions
- `scene`: Scene definition (single object, includes inline light source)
- `render`: Array of renderer definitions
**Important notes**:
- The example configuration file (`examples/config_example.json`) does not exhaustively cover all valid configuration patterns
- Many configuration parameters have default values that will be used when not explicitly specified
- **You should refer to the source code** for the complete configuration logic and default values
- This document extracts all default value information based on the code implementation

All four main keys are required; write `"filter": []` even when no filters are needed. This reference describes CLI/Scene API loading.
The CLI reads strict JSON: `//` and `/* ... */` comments and trailing commas are not accepted.
The `jsonc` blocks here are annotated illustrations; remove their comments before use in a file.
Structures containing `<...>`, `...` or `|`, and individual field examples, are fragments rather than complete configs.
Incorrect examples in the troubleshooting section are deliberately invalid fragments. For runnable complete files, see Common Configuration Templates below.
Unknown keys are generally ignored, so a misspelling may not produce an error; invalid values of known fields can still be rejected.

## Configuration Fields

### crystal (Crystal Configuration)

The crystal configuration defines the crystal shapes and orientation distributions used in the simulation.

> **Coordinate / rotation convention**: For the world frame, local frame, azimuth sign convention,
> and the rotation chain semantics behind `axis.{zenith, azimuth, roll}`, see
> [`coordinate-convention.md`](geometry/coordinate-convention.md). Configurations from earlier releases will
> render with different orientations under the current chain (deterministic break for any non
> full-sphere-uniform `axis` configuration).

#### Basic Structure

```json
{
  "id": <identifier>,
  "type": "prism" | "pyramid",
  "shape": { ... },
  "axis": { ... }
}
```

#### Field Descriptions

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `id` | integer | yes | - | Crystal identifier; use distinct positive integers by convention (see ID Conventions) |
| `type` | string | yes | - | Crystal type: "prism" or "pyramid" |
| `shape` | object | yes | - | Shape parameters, see below |
| `axis` | object | no | see below | Crystal orientation distribution |

#### axis (Orientation Distribution) Defaults

There are two different "missing" cases here, and they produce different behavior —
do not treat one as a shorthand for the other.

**`axis` entirely absent** — the crystal takes one fixed orientation, no randomization at all:

```json
{
  "zenith": 0.0,
  "azimuth": 0.0,
  "roll": 0.0
}
```

**`axis` present but `azimuth` / `roll` omitted** — the omitted axis rotates freely and
uniformly over a full turn centered at 0° (equivalent modulo a turn to 0–360°). For example, writing only `"axis": {"zenith": 30}` is equivalent to:

```json
{
  "zenith": 30.0,
  "azimuth": { "type": "uniform", "mean": 0.0, "std": 360.0 },
  "roll": { "type": "uniform", "mean": 0.0, "std": 360.0 }
}
```

(`mean`/`std` are the on-disk keys for every distribution type; for `uniform` they hold the
interval midpoint and full width, not a statistical mean/standard-deviation.)

`zenith` has no such fallback: if `axis` is written at all, `zenith` is required — see
[Required Field Validation](#required-field-validation) below.

The CLI also accepts explicit `{"type":"no_random","mean":30}` for the fixed value `30`; prefer the bare number `30`, which is also what export writes.

#### prism (Hexagonal Prism) Type

**shape structure**:

```json
{
  "height": <value or distribution>,
  "face_distance": [<6 values or distributions>],
  "sync_group": { "height": <int>, "face_distance": [<6 ints>] }
}
```

**Field descriptions**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `height` | value/distribution | no | 1.0 | Height ratio h/a, where h is the prism height and a is the base diameter |
| `face_distance` | array | no | [1,1,1,1,1,1] | Distance ratios for 6 faces; [1,1,1,1,1,1] for a regular hexagon |
| `sync_group` | object | no | all independent | Shape-scalar sync groups — see [Shape-Scalar Sync Groups](#shape-scalar-sync-groups) below |

`face_distance` values may be negative — a negative value is accepted and
participates in geometry construction with its sign (it is not silently
folded to a positive value). The resulting mesh is validated at construction:
a mesh that fails the closed-manifold check is rejected (the crystal is
dropped and contributes zero energy) rather than silently accepted.

**Example**:

```json
{
  "id": 1,
  "type": "prism",
  "shape": {
    "height": 1.3,
    "face_distance": [1, 1, 1, 1, 1, 1]
  }
}
```

#### pyramid (Hexagonal Pyramid) Type

**shape structure**:

```json
{
  "prism_h": <value or distribution>,
  "upper_h": <value or distribution>,
  "lower_h": <value or distribution>,
  "upper_wedge_angle": <angle in degrees>,
  "lower_wedge_angle": <angle in degrees>,
  "upper_indices": [<h>, <k>, <l>],
  "lower_indices": [<h>, <k>, <l>],
  "face_distance": [<6 values or distributions>],
  "sync_group": {
    "prism_h": <int>, "upper_h": <int>, "lower_h": <int>, "face_distance": [<6 ints>]
  }
}
```

**Field descriptions**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `prism_h` | value/distribution | yes | - | Prism segment height ratio |
| `upper_h` | value/distribution | no | 0.0 | Upper pyramid segment relative height — see [Pyramid Shape Legality](#pyramid-shape-legality) below |
| `lower_h` | value/distribution | no | 0.0 | Lower pyramid segment relative height — see [Pyramid Shape Legality](#pyramid-shape-legality) below |
| `upper_wedge_angle` / `lower_wedge_angle` | number | no | 28.0 | Upper/lower wedge angle in degrees; an explicit numeric angle takes precedence over the corresponding Miller indices. Outside `[0.1, 89.9]`, that end has no cone faces |
| `upper_indices` | integer array | no | [1,0,1] | Miller indices `(h, k, l)` of the upper pyramid face — exactly three, `k` must be `0` — see [Reading the Miller-Index Fallback Warning](#11-reading-the-miller-index-fallback-warning) below |
| `lower_indices` | integer array | no | [1,0,1] | Miller indices `(h, k, l)` of the lower pyramid face — same rules |
| `face_distance` | array | no | [1,1,1,1,1,1] | Distance ratios for 6 faces |
| `sync_group` | object | no | all independent | Shape-scalar sync groups — see [Shape-Scalar Sync Groups](#shape-scalar-sync-groups) below |

`face_distance` values may be negative — same construction and rejection
semantics as the prism type above.

**Example**:

```json
{
  "id": 5,
  "type": "pyramid",
  "shape": {
    "prism_h": 1.2,
    "upper_h": 0.1,
    "lower_h": 0.5,
    "upper_indices": [2, 0, 3]
  }
}
```

#### Shape-Scalar Sync Groups

By default every randomizable shape scalar — `height` (prism), `prism_h` /
`upper_h` / `lower_h` (pyramid), and each of the 6 `face_distance` entries
(both types) — draws its own independent random sample, so a crystal built
from distributions with a symmetric mean (e.g. all six `face_distance` means
equal) is still perturbed into a generically unequal-sided hexagon on every
sample: nothing keeps the *individual draws* symmetric, only their means.

`sync_group` puts a subset of a crystal's shape scalars into the **same
group**, so all of them **share a single random draw** for that crystal
instance instead of drawing independently. This is how to express habits
that require exact same-sample symmetry — most notably a trigonal (C3)
hexagonal crystal, where faces 0/2/4 must always equal each other and faces
1/3/5 must always equal each other, sample by sample.

**Schema** — an optional object keyed by the scalar's own JSON field name
(the same names used elsewhere in the shape object); `face_distance` takes a
6-element integer array instead of a scalar, mirroring `face_distance` itself:

```jsonc
"sync_group": {
  "height": 1,                        // prism only
  "prism_h": 1, "upper_h": 2, "lower_h": 2,   // pyramid only
  "face_distance": [1, 2, 1, 2, 1, 2]         // both types
}
```

- **`0` = independent** (the default — an absent `sync_group` key, or an
  absent per-scalar entry, means every scalar independent, identical to the
  behavior before sync groups existed). **`1..N` = group id**: every scalar
  carrying the same id shares one draw. Group ids only need to express a
  *partition* — they do not need to be dense or already sorted; `{1,2,1,2,1,2}`
  and `{2,1,2,1,2,1}` describe the same two groups and are normalized to the
  same canonical form on load (first-appearance renumbering, in the fixed
  scalar order `height`/`upper_h`/`prism_h`/`lower_h`/`face_distance[0..5]` —
  the RNG draw order, not the field declaration order above). A group left
  with only one member collapses back to independent (`0`).
- **Shared value, not a shared random variable**: a group draws exactly once
  per crystal instance; every member of the group receives that same raw
  value. It is not "these scalars are correlated" in some looser statistical
  sense — they are bit-identical for that instance.
- **The group's distribution comes from its leader**: the leader is the
  group's first member in RNG draw order (for `face_distance`, the
  lowest-indexed face in the group). Every other member's own distribution is
  overwritten with the leader's at load time. If a non-leader member declared
  a *different* distribution, that declaration is dropped and a warning is
  logged — it is not silently ignored and not rejected as an error.
- **Cross-kind groups (a height synced with a face distance) are mechanically
  legal but produce a documented asymmetry**: heights are folded through
  `abs()` before use (a negative height has no independent physical meaning)
  while `face_distance` stays signed (a negative face distance is a legal,
  origin-crossing plane offset — see above). A group mixing the two kinds
  therefore shares the same *raw* draw, but the height member consumes its
  absolute value while the face member keeps the sign — the two members are
  not numerically equal in that case, only equal up to sign. The mechanism
  does not forbid such a group; there is no dimensional-compatibility check.
- **Physical scope, stated honestly**: `height` / `face_distance`
  randomization only translates a face along its normal — it never rotates
  the face's normal direction (see
  [`geometry-randomization-value-and-measurement.md`](geometry/geometry-randomization-value-and-measurement.md)
  for the underlying measurement). Sync groups inherit that limit: they do
  not, by themselves, produce halo features at new angles. What they buy is
  **habit fidelity** — an ensemble whose individual crystals are genuinely
  symmetric (e.g. a true C3 trigonal population, not merely a C3-on-average
  one), which matters whenever roll is *not* uniformly random (Parry /
  Lowitz / fixed-roll configurations — under a full 360° uniform roll, the
  ensemble average recovers six-fold symmetry regardless of per-instance
  shape) — plus, as a side effect, syncing an opposite face pair (`i` and
  `i+3`) guarantees their distances sum to a value with the same sign
  structure they were configured with, which can reduce the geometric-validity
  rejection rate under strong face-distance randomization.
- **The analysis list's raypath symmetry follows the shape distribution**:
  the raypath-analysis list's P / B / D merges only paths the crystal's shape
  makes equivalent (see `raypath-symmetry.md` §2a; a filter's P / B / D is a
  label equivalence and does not read the shape, §1.1). That is decided on this whole
  distribution — values, spreads and sync groups — not on one draw: six
  independent, identically distributed `face_distance` values keep the full
  six-fold symmetry, while fixed alternating values or faces 0/2/4 synced
  apart from 1/3/5 leave a three-fold one.

**C3 trigonal example** (verified: same-mean, same-spread Gaussian on every
face, two alternating sync groups — this is the exact scenario the
`SyncGroupPreview.C3GroupingCollapsesRandomDrawsToTwo` unit test exercises):

```json
{
  "id": 1,
  "type": "prism",
  "shape": {
    "height": 1.3,
    "face_distance": [
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 }
    ],
    "sync_group": {
      "face_distance": [1, 2, 1, 2, 1, 2]
    }
  }
}
```

Each sampled crystal now has exactly two distinct face distances (faces
0/2/4 share one draw, faces 1/3/5 share the other) instead of six
independent ones — a strict trigonal habit on every sample, rather than only
on average.

#### Distribution Types

Many parameters support distribution types, which can be:

1. **Scalar value**: A deterministic value
   ```json
   "height": 1.3
   ```

2. **Distribution object**: Uniform or Gaussian distribution
   ```json
   "height": {
     "type": "gauss",
     "mean": 1.3,
     "std": 0.2
   }
   ```
   or
   ```json
   "height": {
     "type": "uniform",
     "mean": 0.5,
     "std": 0.4
   }
   ```

**Distribution type descriptions**:

| Type | `mean` | `std` | Description |
|------|--------|-------|-------------|
| `gauss` | center (deg) | standard deviation (deg) | Gaussian distribution for stable crystal orientation |
| `uniform` | center (deg) | full range width (deg) | Uniform distribution for random orientation or roll |
| `zigzag` | tilt offset (deg) | amplitude (deg) | Folded arcsine distribution for large-crystal zigzag oscillation |
| `laplacian` | center (deg) | scale parameter (deg) | Laplace distribution for size-aggregated tilt |
| `gauss_legacy` | center (deg) | standard deviation (deg) | Gaussian without Jacobian correction (for reproducing legacy results) |

**Notes:**
- `gauss` and `uniform` are the most commonly used types for halo simulation
- `zigzag` models the oscillatory motion of large crystals at high Reynolds numbers
- `laplacian` simplifies configuration for mixed-size crystal populations (see [crystal-orientation-sampling.md](geometry/crystal-orientation-sampling.md) for physical background)
- `gauss_legacy` reproduces the sampling behavior of earlier program versions that did not apply the spherical area Jacobian correction; use only when comparing against legacy simulation outputs

**Examples:**
```json
"zenith": { "type": "zigzag", "mean": 5, "std": 30 }
```
```json
"zenith": { "type": "laplacian", "mean": 90, "std": 2.0 }
```

### filter (Filter Configuration)

Filters are used to filter ray paths or directions.

#### Basic Structure

```json
{
  "id": <identifier>,
  "type": "none" | "raypath" | "entry_exit" | "direction" | "crystal" | "complex",
  "symmetry": "P" | "B" | "D" | "PBD" | ...,
  "action": "filter_in" | "filter_out",
  ...
}
```

#### Field Descriptions

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `id` | integer | yes | - | Identifier (see ID Conventions) |
| `type` | string | yes | - | Filter type |
| `symmetry` | string | no | "" | Symmetry toggles: any combination of "P" (C6 rotational), "B" (horizontal mirror), "D" (vertical mirror). See [Raypath Symmetry](raypath/raypath-symmetry.md) for enabling conditions and precise semantics. |
| `action` | string | no | "filter_in" | Action: "filter_in" or "filter_out" |

#### Type-Specific Parameters

**1. none (No filter)**
```json
{
  "id": 1,
  "type": "none"
}
```

**2. raypath (Ray Path)**
```json
{
  "id": 2,
  "type": "raypath",
  "raypath": [3, 5],
  "symmetry": "P"
}
```
- `raypath`: Integer array of face numbers along the ray path.
  Face numbers follow the hex-crystal convention: basal = 1/2, prism = 3–8,
  upper pyramidal = 13–18, lower pyramidal = 23–28. The Crystal edit modal
  overlays the corresponding number on each visible face of the 3D preview.

**3. entry_exit (Entry/Exit)**
```json
{
  "id": 3,
  "type": "entry_exit",
  "entry": 3,
  "exit": 5,
  "action": "filter_in"
}
```
- `entry` / `exit`: Entry/exit face numbers; each may be omitted or `null` to leave that end unconstrained.
- `min_len`: Minimum face-sequence length, default `1`, must be ≥ 1.
- `max_len`: Omitted or `null` means no additional limit; if specified, it must be ≥ `min_len` and ≤ `64`.

**4. direction (Direction)**
```json
{
  "id": 4,
  "type": "direction",
  "az": 180,
  "el": 25,
  "radii": 0.5,
  "action": "filter_out"
}
```
- `az`: Azimuth angle (degrees)
- `el`: Elevation angle (degrees)
- `radii`: Radius (degrees)

**5. crystal (Crystal)**
```json
{
  "id": 5,
  "type": "crystal",
  "crystal_id": 3
}
```
- `crystal_id`: Crystal ID

**6. complex (Composite)**
```json
{
  "id": 6,
  "type": "complex",
  "composition": [1, [2, 3], 5]
}
```
- `composition`: OR of AND clauses. For example, `[1, [2, 3], 5]` means `1 OR (2 AND 3) OR 5`. Every ID must reference a defined simple filter, never another complex filter.

### scene (Scene Configuration)

The scene configuration defines the simulation scene, including the light source, crystal combinations, and number of rays. It is a single object (not an array).

#### Basic Structure

```json
{
  "light_source": { ... },
  "ray_num": <integer or "infinite">,
  "max_hits": <integer>,
  "ray_allocation": <"proportional" | "adaptive">,
  "scattering": [ ... ]
}
```

#### Field Descriptions

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `light_source` | object | yes | - | Inline light source configuration (see below) |
| `ray_num` | integer or string | yes | - | **Total** rays across all spectrum wavelengths; use `"infinite"` for continuous simulation |
| `max_hits` | integer | yes | - | Maximum number of crystal faces one ray may interact with inside a crystal, **counting the entry face**: a ray is dropped after its `max_hits`-th face, so its face sequence is at most `max_hits` long (`max_hits = 1` emits only the entry-face external reflection). Same budget on every backend (legacy CPU, Metal, CUDA). Range `[1, 64]` |
| `ray_allocation` | string | no | `"proportional"` | How each scattering layer's rays are dealt across its entries. `"proportional"` deals by `proportion` — sampling share and crystal count share are one knob. `"adaptive"` measures each entry's per-ray energy from the render's own batches as it runs (on whichever backend is rendering), keeps a per-entry sampling share `q_i ∝ p_i·√E[e²]` (Neyman allocation) up to date from that running tally, deals rays by `q_i` and scales every ray born into entry *i* by `(p_i/ΣP)/(q_i/ΣQ)`, so the **expected image is unchanged** and only its variance moves. See the note below. |
| `scattering` | array | yes | - | Scattering configuration array |
| `geom_clock` | integer | no | 0 | GPU only: geometry resampling clock K, approximately one shape draw per K incident rays when positive; `0` disables this resampling, explicit values must be in `[1, 64]` |

> **`ray_num` is the total across all wavelengths.**
> Before task-323 (2026-07) `ray_num` was interpreted as *rays per discrete
> wavelength*, so a 9-line spectrum with `ray_num = 5_000_000` silently
> simulated 45,000,000 rays. That was a footgun: changing the wavelength count
> changed the total ray budget (and thus brightness/convergence).
>
> The server now interprets `ray_num` as the **grand total**. Internally it
> derives `per_wl = ⌈ray_num / N_wavelengths⌉` before dispatching to the trace
> loop, so the actual simulated total is `per_wl × N_wavelengths ≥ ray_num`
> (any small overshoot is due to the ceiling division). Illuminant / continuous
> spectra have `N_wavelengths = 1` so the transform is the identity.
>
> **Migration.** External hand-written configs that used the old per-wavelength
> semantics must be updated: multiply `ray_num` by the number of discrete
> wavelengths in the spectrum. The two bundled configs with discrete spectra
> (`examples/config_example.json`, `test/e2e/configs/color.json`) were migrated
> as part of task-323 and produce bit-equivalent trace output (PSNR unchanged).
>
> **Not every counted ray enters a crystal at full weight.** A ray dealt to a crystal enters
> it with its weight multiplied by `A/(S/2)` — the crystal's projected area along the ray over
> half its surface area. Every ray is traced, on every route (CPU, Metal, CUDA); none is
> discarded. The weight a ray loses at entry still counts toward the emitted energy, and every
> dealt ray counts toward `ray_num`. For randomly oriented crystals the factor averages exactly
> 1/2. See the `ray_allocation` note below for what this means for `proportion`, and the
> migration note after it for what it changed.

> **`ray_allocation` decides how many rays an entry gets; `proportion` still says how many
> crystals the entry stands for.** The `proportion` of a scattering entry is a *crystal count
> share under an equal-surface-area convention*: the entry's share of the layer's crystals,
> counting every crystal as if it had the same total surface area as every other crystal. Lumice crystal shapes carry
> no absolute size, so "how many crystals" only means something once a size convention is
> fixed, and this is the one the tracer implements — a ray is intercepted by a sampled crystal
> with probability `A/(S/2)`, its projected area along the ray over half its surface area
> (applied as a weight on every ray; the note above). For
> randomly oriented crystals that count share is exactly the entry's *energy share* too (Cauchy:
> a randomly oriented convex body's mean projected area is `S/4`, so every shape intercepts
> the same fraction of the rays dealt to it); for oriented crystals (plates, columns) the two
> diverge — an entry of plates seen edge-on intercepts less light than its count share. Under the
> default `"proportional"` mode that same number also sets the entry's *sampling share* —
> the fraction of the layer's rays dealt to it — which is the variance-optimal choice only
> when every entry's per-ray energy statistics agree. They do not when a low-`proportion`
> entry carries a high-energy raypath (a filtered arc at `"proportion": 1` next to an
> unfiltered `100`): dealt 1% of the rays, each carrying far more energy than the rest, that
> entry's contribution converges slowest and its halo comes out grainy.
>
> `"adaptive"` separates the two knobs. The statistic comes from the render itself: every
> batch the run traces — on the CPU, on Metal or on CUDA, whichever backend is rendering —
> tallies each entry's per-ray energy (rays dealt, Σw and Σw² of its exits), and the running
> total gives each entry a sampling share `q_i ∝ p_i·√E[e²_i]` (Neyman), with two floors: never
> under half its proportional share, `p_i/(2·ΣP)`, and never under `0.01/K` of a uniform deal
> (K = the number of entries with `proportion > 0`) so no live entry is ever starved; an entry
> with `proportion: 0` stays at zero. The first floor is there because Neyman minimizes the
> *whole frame's* variance, and on its own it deals a `filter_in` entry whose raypath rarely
> passes far below its proportional share — the narrow arc that entry draws came out ~2.6×
> noisier than under `"proportional"`. It only binds on entries Neyman pushed under half their
> share, and it is not free for the others: shares are normalized, so what the floor lifts is
> taken proportionally from every unfloored entry — bounded, each keeps at least about 2/3 of its
> Neyman share. It cannot tell an arc worth protecting from a filtered entry whose output is too
> faint to see (both look alike in the per-entry statistics); in the latter case it just costs the
> visible entries some noise. The very first batch, before anything
> has been measured, deals the live entries uniformly; every batch after that deals by the
> shares the batches before it measured, and every ray born into entry *i* has its weight
> multiplied by `(p_i/ΣP)/(q_i/ΣQ)` for the shares *its* batch was dealt by — the image's
> expectation is exactly what `proportion` says at every point of the run, and only the noise
> distribution changes. Nothing is traced at commit time, and a commit that changes nothing
> the statistic can depend on (a view, a lens, `ray_num`, …) keeps the tally accumulated so
> far; a change to crystals, filters, proportions, the light source or the layer structure
> starts it over. The log reports the running shares at each doubling of the dealt count
> (`RayAllocationOnline: layer L entry E: p=… q=… rays=…`) and once more, as
> `RayAllocationOnline(final)`, when the run stops. The same field governs both scene
> publishers: an MC path-discovery session (`Lumice analyze` and the GUI AnalysisList) reads it too
> and, when it is `adaptive`, binds the same online tally — with one difference in what it
> starts from: an analysis starts cold on every submission and never carries a tally forward,
> where a render commit keeps its tally across the unchanged-input recommits described above.
> A misspelled value is not an error — the loader warns
> (`scene.ray_allocation: unrecognized value "..." ignored; falling back to "proportional"`) and
> behaves as if the key were absent, which is the safe default but also the noisy image the
> author was trying to leave, so check the log. In the GUI the mode is Settings'
> `sim.ray_allocation` (default `adaptive`, switchable to `proportional`), saved in the `.lmc`
> and written to every exported config — and there the *document* default is `adaptive` (a new
> document, an `.lmc` saved before the setting existed, or a config imported without the key all
> open on `adaptive`), which is not the absent-key default above: the GUI always writes the key
> out, so a GUI-authored config never relies on it. The engine-side owners are `ResolveLayerRayAllocation` (the one place that
> decides whether a layer deals by `p` or by `q`), `ComputeAdaptiveRayAllocationWeights`
> (the Neyman formula and its floor) and `RayAllocationOnline` (the running tally and the
> snapshot of `q` each batch is dealt by), all in `src/core/simulator.hpp`; the tally's
> definition every backend writes to is `src/core/shared/ray_allocation_shared.hpp`.

> **Migration (projected-area entry acceptance, 2026-09).** Before this change every ray
> dealt to a crystal entered it, whatever way the crystal faced the sun, so a plate seen
> edge-on caught as much light as the same plate seen face-on. It now catches in proportion
> to the area it presents, as it does in the sky. The simulation of what happens *inside*
> the crystal is unchanged; what changes is how much each orientation contributes.
>
> - **Which pictures change, and how much**, is set by one thing: how much the area a crystal
>   shows the sun varies across the orientations it is sampled in. Where it hardly varies the
>   weighting is nearly uniform and the picture barely moves; where it varies a lot, the
>   orientations that show the sun more area now dominate and the relative brightness of the
>   halos shifts. Nearly unaffected: horizontal plates with a small tilt spread (the usual
>   parhelia / CZA scenes — every sampled plate shows the sun almost the same area) and
>   randomly oriented near-equant columns (`height` around 1; area varies about 1.8× from
>   end-on to side-on). Visibly affected: randomly oriented thin plates (area varies about
>   7.5×), long columns, oriented crystals with a wide tilt spread or at a low sun, and any
>   layer that mixes oriented with randomly oriented crystals, whose relative shares move.
> - **Noise**: no ray is rejected — every ray is traced, at weight `A/(S/2)` — so the number
>   of rays behind a picture does not drop. Where the area a crystal shows the sun varies
>   across its sampled orientations the weights vary with it, which adds some per-pixel noise
>   at the same `ray_num`; measured at a single wavelength, that is about half the per-pixel
>   variance of the alternative of discarding rays with probability `1 - A/(S/2)`.
> - **Overall brightness**: under the default `ev_mode: relative` it is re-metered on the new
>   picture and does not drop. Under `ev_mode: absolute` the weight a ray loses at entry still
>   counts as emitted, so the picture darkens at the same EV: exactly one stop for randomly oriented
>   crystals (raise the EV by 1, or `intensity_factor` ×2, to match an old render), and
>   roughly 0.7–1.4 stop for oriented ones depending on shape and sun altitude
>   (`doc/rendering/ev-pipeline-architecture.md` §7.2 has measured values).
> - **`proportion`** keeps its number but has a precise meaning now: a crystal count share
>   under an equal-surface-area convention (the note above). For randomly oriented crystals
>   that equals the entry's share of the light; for oriented crystals it does not.
> - **Raypath analysis**: the Energy shares in the analysis window move for the same reason
>   (`doc/user-manual/06-raypath-analysis.md`).
>
> No config key changed, and no config needs editing to keep loading. A config tuned by eye
> against the old renders — especially one mixing oriented and random crystals — may want
> its `proportion` values revisited.

#### light_source (Light Source Configuration)

The light source is defined inline within the `scene` object. The following disk fields
and optional azimuth defaults describe `sun`; `lamp` has its own physical fields below.

```json
{
  "type": "sun",
  "altitude": <angle>,
  "azimuth": <angle>,
  "diameter": <angle>,
  "spectrum": <spectrum configuration>
}
```

**Field descriptions**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `type` | string | yes | - | Light source type: "sun" or "lamp" (lamp fields below) |
| `altitude` | float | yes | - | Altitude above the horizon (degrees) |
| `azimuth` | float | no | 0.0 | Azimuth angle (degrees) |
| `diameter` | float | no | 0 | Sun angular diameter in degrees. Omission gives a point source. Set 0.5 for a solar disc. |
| `spectrum` | string or object array | yes | - | Spectrum configuration, see below |

##### Finite-distance lamp (`type: "lamp"`)

```json
"light_source": {
  "type": "lamp", "altitude": 15, "azimuth": 0,
  "distance": 20, "radius": 0.15, "range": 100, "extinction": 0,
  "z_min": -1.6, "z_max": 28.4,
  "beam": { "half_angle": 70, "tilt": 0, "azimuth": 0 },
  "spectrum": "D65"
}
```

Required: `type`, `altitude`, `azimuth`, `distance`, `radius`, `range`, `extinction`,
`spectrum`. All physical numbers must be finite. `altitude` is in [-90,90] degrees;
`distance > radius >= 0` keeps the observer outside the uniform-volume emitting ball
(`radius = 0` is a point source, with the same total intensity). `range >= 0` is the
observer-centered medium radius; zero means unbounded. Optional `z_min` / `z_max`
are independent observer-relative height limits, omitted for no limit; when both
are present require `z_min <= z_max`. `extinction >= 0` attenuates both legs by
`exp(-extinction * (lamp_to_crystal + crystal_to_observer))`. Lengths use one common
unit and extinction uses its inverse.

With `range: 0`, `extinction: 0` and an open height side, distant crystals may
produce sparse, bright contributions, depending on the beam, crystal orientations
and accepted paths. This alone does not imply divergent energy or inevitable dots.
For a more local scene, choose a physically appropriate finite range (e.g. 100 m),
extinction, or crystal height bounds. These change the physical scene; extra rays
can reduce sampling noise but are not a substitute for choosing the medium.
Two height bounds still allow horizontal reach. A cone strictly downward combined
with a lower bound, or strictly upward with an upper bound, can bound the illuminated
region even with the opposite side open; a beam alone imposes no distance cutoff.
The GUI gives a non-blocking advisory for zero range/extinction and an open side,
except for these strictly bounded cones. It is not a convergence test.
For meter-based scenes, `extinction: 0.001` equals the GUI's 1 /km and transmits
`exp(-0.001*(a+b))`: about 98% over a 20 m total path, 37% over 1 km.
Positive attenuation is a gradual reduction, not a finite range; even tiny positive
values are retained as entered, and an absent advisory does not guarantee low noise.

Omit `beam` for omnidirectional emission. When present all three angles are required:
`half_angle` strictly in (0,180), `tilt` in [0,180] from downward vertical, and `azimuth`
relative to the lamp/observer plane (0 towards the observer, +90 to their right).
Angles are degrees. `spectrum` uses the same presets/custom arrays as Sun. A lamp
has no `diameter` or solver `points` field; these keys are rejected.

Only layer 0 scatters. All accepted exits contribute in expectation regardless of its
continuation `prob`. Later layers are not traced. All layers, probabilities,
crystal/filter definitions and references remain in the same data model, project and exported JSON.
Structural validation still covers the whole document. Lamp-specific orientation and `direction`
filter compatibility is checked only on the active first layer (including complex-filter terms);
colour `direction` predicates follow the same active-layer restriction. A later layer's uniform azimuth width 0 therefore
does not block Lamp, but that same entry in the first layer is rejected with its layer/entry location.
The GUI keeps later layers visible but read-only and disables adding/deleting layers and all `Prob.`
controls; switching back to Sun restores editing without rewriting values or disconnecting shared
crystals. GUI import still refuses filters its editor cannot represent rather than discarding them.
Orientation azimuth in a participating layer
must be continuous; fully frozen orientations are rejected. Within 0.1 degree of an
overhead/underfoot lamp, zenith and roll must also be continuous. Wide/random laws and
overhead lamps use toroid sampling; narrow/frozen zenith or roll use pose closure,
including smooth nonuniform azimuth. Lamp scenes run on the CPU backend and on the Metal and CUDA backends; a backend without lamp support falls back to CPU.

For an unfiltered D65 lamp with exactly one configured layer and one
scattering entry, the CPU favors wavelengths that contribute more to XYZ.
Metal and CUDA do this for each unfiltered lamp population under any
standard illuminant, even in a mixture with filtered populations. The
wavelength probabilities and weight correction are described below.
Incidence, entry sampling, ray budget and exposure stay unchanged. Short
previews can still show more noise in very dark areas or near the lamp center.

**CPU horizontal-column sampling.** For an ordinary D65 lamp with one positive entry, one layer and one view, the CPU can select one residual exit per incident root after excluding independently integrated straight transmission. This applies to deterministic regular prisms of height 0.5–2, horizontal Gaussian axes with 0.5–2° spread, and exactly full-turn free azimuth and roll, with at most eight hits. Filters, analysis capture and grouped output retain the full-exit route. The independent transmission eligibility must also hold. Both allocation modes render with corrected placement weights. Only `adaptive` records their first and second moments, including independent samples, with empty roots included in the root denominator.

Selection favors cleaner lower wings and arcs for the same waiting time. At the same incident count it can increase noise and leave more dark pixels. The incident count, exposure normalization and configured budget retain their meanings; preview, Continue and screenshot export share the same accumulation. CPU plates retain full exits.

**Two-face transmission on CPU, CUDA and Metal.** Light transmitted twice
through opposite parallel faces travels in the original direction. The
simulator integrates it along the segment from each emitting point to the
eye, including the overlap of the two apertures and both transmission
factors. A ball averages over its volume. Medium limits clip the segment
where crystals can occur. Extinction applies over the entire distance.
This adds no direct view of the bare source.

Both `adaptive` (the GUI default) and `proportional` support straight
transmission, the equal-height paths and exit sampling described below.
Use one configured layer. Straight transmission and the equal-height integral
are decided independently for each entry, using its own fixed shape, axis and
complete filter. A zero-share or unsupported sibling does not disable an eligible
entry. Each integral uses the roots actually dealt to that entry and its allocation
correction `p/q`; moments exclude that correction, just like traced placements.
Attempts add no roots to the emitted-energy denominator. These contributions add
in linear XYZ before exposure and join the image, landed energy and sky anchor
once across CPU batches and native CUDA/Metal drain windows. This setting controls
allocation across entries, independently of how incident directions are sampled.
Lamp allocation retains fractional root shares across physics batches, so a rare
entry does not lose its entire contribution to repeated rounding. CPU workers
share this state within a scene generation, with independent remainders per
discrete line index. GPU fallback reuses the reserved counts and corrections.
Attached selected-path runs admit each wavelength before reserving its allocation;
only rejection or cancellation before admission guarantees that shared remainders do not advance.
Cancellation after allocation `Deal()` does not roll back the deal or its remainder changes.
A new run or scene generation starts with fresh remainders. Remainder mass is
normalized and conserved in double precision, so it never accumulates into a
whole-ray drift: every batch's dealt total is exact, and on any batch whose
floor pass does not overshoot, each entry's cumulative count tracks its share
to within one ray. The overshoot is real and can take back more than one ray:
when entries ahead of their quota are clamped to zero for the batch, their
clamped mass can exceed the batch's fractional mass. Each reclaimed ray goes to
the entry that stays least burdened relative to its own share after surrendering
it, re-selected after every ray — a large-share entry absorbs consecutive
reclaims, and a rare entry is not retaken while a larger-share entry remains
less burdened. The surrendered ray is booked in the entry's remainder, and the
next floor pass deals it out again; a later overshoot can reclaim it once more,
always by the same least-burden rule, so repayment follows the cumulative
ledger rather than a fixed one-batch deadline — the ray is owed, never lost.
The weight ratio between entries therefore never turns into a lost
contribution, whatever the run length.
The exit-sampling optimizations below retain their single-entry restrictions.

Adaptive logs count roots dealt and tally each actual placement or
independent integral sample before projection, including those outside the
view. The squared sum measures these individual weights after any
selection correction. It can differ from the all-exit sum. Neither
extra placements nor integration attempts add roots. A camera edit can
reuse the tally. Changing entries or proportions starts a new tally.

Each integrated entry must have a fixed prism or pyramid shape, with no
synchronized scalars. Any supported Lamp orientation law can contribute, including
Parry columns and random orientations. Only physically parallel face pairs
contribute: opposite prism sides, present bases, and opposite upper/lower
pyramid faces when both wedge angles are equal. Unequal wedge angles keep
the pyramidal paths in residual tracing. For regular unit-distance prisms
with free azimuth and roll and fixed, `gauss` or `gauss_legacy` zenith, the
folded integrals below reduce noise. Other shapes and poses use the finite
polygon overlap at each sampled pose.
All sampled refractive indices must lie strictly between 1.2 and 1.4.
Use 2–64 hits, one view, and an omnidirectional point or ball with radius
at most 10% of the distance. The limit is inclusive. It compares the shortest
decimal representations that round back to the stored single-precision values,
so a radius of 0.33 at a distance of 3.3 qualifies.
The complete face-only filter decides which integrated paths contribute:
`raypath`, `entry_exit` (including its length bounds), Boolean OR/AND clauses
and top-level exclusions are supported. Overlapping clauses count each exit
once. Symmetry selects distinct directed paths among 12, 21, 36,
47, 58, 63, 74 and 85, plus 13–26 through 18–25 and their reverse
pyramid paths where those faces are present and parallel. A two-hit exit remains eligible at every legal budget
from 2 through 64; this does not broaden single-exit sampling eligibility.
The integral is independent of side-entry sampling
and joins the image and exposure anchor once per batch. Other exits,
including later internal reflections, keep their own contributions.
For columns taller than one circumdiameter, transmission between the
bases samples the relative azimuth over the arc where the shifted bases
can overlap. The integral includes the arc's share of the full turn and
the probability weight of any restricted latitude or lamp volume.
At either pole, the latitude integral uses the angular probability of
both folded branches. The area-weighted law includes the sine of the
distance from the pole. The legacy Gaussian uses the angular density
directly. All three backends sum the projected contributions in double
precision across batches and GPU readbacks before writing the float
planes. A batch still contributes to the image and exposure anchor
when none of its roots generate a traced ray segment.

Grouping, capture, analysis, direction/crystal predicates (including those in
compound filters), multiple configured layers, stochastic shapes, beams and other
unsupported combinations retain the previous estimator, which can miss
parallel transmission or produce large weights. These restrictions apply to
CPU, CUDA and Metal alike. A missing integration mask alone does not prove an
energy loss; quantitative linear XYZ is needed. Corrected transmission can
also change the exposure anchor, so compare energy before tone mapping.

**Level point lamps and horizontal columns.** These reflections apply at
any finite, nonzero height that yields a regular prism with eight faces.
Only direct path sampling below requires an absolute height of 0.05–5.
Keep the other prism, layer, allocation and view restrictions above.
Set the omnidirectional lamp altitude
and radius to zero, zenith to exactly 90° with no spread, and both azimuth
and roll to uniform full turns. The three backends integrate external
basal reflections 1 and 2 from the first hit. With at least three hits,
they also integrate 121, 212 and all twelve directed paths from a side
via either base to the opposite side (e.g. 316). The same complete face-only
filter selects the requested directed members,
including exclusions and length bounds. A budget below two adds no straight
pair, and below three adds no three-hit reflection. With no filter,
these exits and eligible straight pairs contribute once alongside the
remaining ordinary exits.

These reflections preserve the world vertical component. Both legs
must therefore be horizontal. Their full length determines extinction,
and the eye leg determines range clipping. A positive lamp radius,
nonzero altitude or tilt spread, or fixed roll keeps the ordinary treatment
of these reflections.
Higher orders such as 3126 and 3636 still use the original estimator
and may be missing or noisy.

**Ordinary GPU lamps.** CUDA and Metal automatically sample one exit per
incident ray for eligible D65 point and ball lamps. This lets a running preview
cover more incident rays in the same time. Faint arcs on plates and columns
usually look smoother. An existing fixed ray budget finishes sooner but can
leave more grain, especially in dark areas. Increase the ray count to spend
the saved time on quality. Relative exposure can shift slightly as more sky
tiles receive light. Bright spikes near the lamp can still dominate total flux.

This applies to a single configured layer, one unfiltered fixed prism, one
renderer, at most eight hits and no beam. The pose
sampler must be active with free azimuth and roll and nonzero `gauss` zenith
spread. A nonzero `gauss_legacy` spread keeps all exits. Other cases, including path filters, colour groups, capture and analysis, retain their previous sampling. Each positive exit left after any
separate two-face integration competes with score `weight^(3/4)`. Each replacement
and survival has at least one of 2²⁴ tickets. The winner is weighted by the
inverse of its actual selection probability before the usual four placement
attempts. The incident count and exposure formulas are unchanged.

**Direct path sampling on CPU, Metal and CUDA.** Rerun the project to
resample a rare positive raypath such as PBD 3–1–5–8–2. Opening a saved
preview alone does not recompute it. The gain is more qualifying rays per
second. A fixed ray budget can take longer and the noise pattern changes.

The first layer must have one population, a deterministic regular hexagonal
prism (six unit face distances, no synchronized scalars, absolute height
0.05–5 in units of circumdiameter), and one inclusive 2–7 hit raypath
starting on a side face. All sampled indices of refraction must lie strictly
between 1.2 and 1.4. Other cases keep ordinary incidence sampling, including
basal entry, exclusions, compound filters and orbits that cannot be unfolded in
full. Verbose logs report the reason or the number of directed literals.

The CPU uses the actual wavelength of each physics batch. For a standard
illuminant, wavelengths are stratified across batches. Metal and CUDA draw
per ray from a wavelength pool. Expect some color noise in short previews,
especially with few CPU batches. Raypath analysis still runs on the CPU
and records the actual paths admitted by the scene filters before any
display grouping. An unfiltered search still samples ordinary incidence.

Each root chooses one distinct member of the filter's symmetry orbit. The
sampler restricts the incident direction and entry point using the unfolded
side faces. All three backends
use the number of basal reflections before each side crossing to predict
a height interval. They retain a 1/32 chance of drawing from the full height
and use the full height alone for empty or very narrow intervals. For standard
illuminants they favor wavelengths with larger spectral power times the length of the XYZ
color matching vector, retaining a 1/16 uniform component. Weights account
for the combined height density and the actual rounded wavelength probabilities.
The CPU uses pool midpoints to assign probability to equal wavelength intervals,
then samples continuously within the chosen interval. Explicit wavelength lists
still trace every entry at its configured weight.
The physical trace must follow that exact member and pass the original filter.
Misses still consume a root. Multiple spatial placements reuse one exit and
do not represent additional independent crystal paths. No brightness or
local noise improvement is guaranteed for every path.

##### spectrum (Spectrum Configuration)

`spectrum` supports two formats:

**1. Standard illuminant mode** (string) -- uses the spectral power distribution (SPD) of a CIE standard illuminant:
```json
"spectrum": "D65"
```
Supported standard illuminants: `"D50"`, `"D55"`, `"D65"`, `"D75"`, `"A"`, `"E"`

**2. Discrete wavelength mode** (object array) -- manually specifies wavelengths and weights:
```json
"spectrum": [
  {"wavelength": 420, "weight": 1.0},
  {"wavelength": 550, "weight": 1.0}
]
```

##### Light Source Notes

- Wavelength determines the refractive index; data is sourced from [Refractive Index of Crystals](https://refractiveindex.info/?shelf=3d&book=crystals&page=ice)
- For the Sun, omitted `azimuth` and `diameter` each mean 0°. Both CLI and GUI import
  `{"type":"sun","altitude":20,"spectrum":"D65"}` as a point source, just like explicit
  `"diameter": 0`. A new GUI scene starts at 0.5° with factory settings. The examples below
  specify that disc explicitly.
- Standard illuminants ordinarily use uniform wavelength sampling over [380, 780] nm (a stratified CPU draw or a uniformly spaced GPU pool). The SPD scales each ray's energy; it is not the ordinary wavelength-selection probability. The lamp importance-sampling cases above use nonuniform probabilities with compensating weights.

##### Light Source Examples

```json
"light_source": {
  "type": "sun",
  "altitude": 20.0,
  "azimuth": 0,
  "diameter": 0.5,
  "spectrum": "D65"
}
```

```json
"light_source": {
  "type": "sun",
  "altitude": 20.0,
  "diameter": 0.5,
  "spectrum": [
    {"wavelength": 420, "weight": 1.0},
    {"wavelength": 460, "weight": 1.0},
    {"wavelength": 500, "weight": 1.0},
    {"wavelength": 540, "weight": 1.0},
    {"wavelength": 580, "weight": 1.0},
    {"wavelength": 620, "weight": 1.0}
  ]
}
```

#### scattering (Scattering Configuration)

Each scattering configuration entry has the following structure:

```json
{
  "prob": <probability>,
  "entries": [
    {
      "crystal": <crystal ID>,
      "proportion": <float>,
      "filter": <filter ID>
    },
    ...
  ]
}
```

**Scattering entry fields**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `prob` | float | yes | - | Multi-scattering probability. Was optional and silently defaulted to `0.0`; omitting it is now an error. To keep the old behavior, write `"prob": 0` explicitly. |
| `entries` | object array | yes | - | Array of crystal entries |

**Entry object fields**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `crystal` | integer | yes | - | Crystal ID reference |
| `proportion` | float | no | 100.0 | Crystal count share within the layer, under an equal-surface-area convention (see the `ray_allocation` note) |
| `filter` | integer | no | (none) | Filter ID reference; omit for no filter |
| `population` | positive integer | no | unassigned | Scattering-entry identity for color references, independent of crystal ID; must be unique for exclusive colors |

**Example**:

```json
"scene": {
  "light_source": {
    "type": "sun",
    "altitude": 20.0,
    "spectrum": "D65"
  },
  "ray_num": 1000000,
  "max_hits": 7,
  "scattering": [
    {
      "prob": 0.2,
      "entries": [
        {"crystal": 1, "proportion": 100},
        {"crystal": 2, "proportion": 50},
        {"crystal": 3, "proportion": 30}
      ]
    },
    {
      "prob": 0,
      "entries": [
        {"crystal": 2, "proportion": 20, "filter": 2},
        {"crystal": 3, "proportion": 100, "filter": 1}
      ]
    }
  ]
}
```

### render (Render Configuration)

The render configuration defines the renderer parameters.

`render[].filter` is an ignored legacy key. Bind filters through `scene.scattering[].entries[].filter`; a top-level declaration alone has no effect, and unbound filters produce a warning.

#### Basic Structure

```json
{
  "id": <identifier>,
  "lens": { ... },
  "resolution": [<width>, <height>],
  "lens_shift": [<x offset>, <y offset>],
  "view": { ... },
  "visible": "upper" | "lower" | "full",
  "front": <bool>,
  "background": [<r>, <g>, <b>],
  "tone": "screen" | "print",
  "ray_color": [<r>, <g>, <b>],
  "intensity_factor": <float>,
  "ev_mode": "relative" | "absolute",
  "grid": { ... }
}
```

#### Field Descriptions

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `id` | integer | yes | - | Identifier (see ID Conventions) |
| `lens` | object | no | see below | Lens configuration |
| `resolution` | integer array | yes | - | Resolution [width, height] |
| `lens_shift` | integer array | no | [0, 0] | Lens shift [x, y] |
| `view` | object | no | see below | View configuration |
| `visible` | string | no | "upper" | Visible hemisphere: "upper", "lower", or "full". A **display clip**, not an energy cull, and the same statement for all four lens families (single-lens `linear`/`fisheye_*`, `rectangular`, dual-fisheye, `globe`): rays always accumulate into the full-sky buffer, and the excluded region is dropped afterwards, on the way to pixels — so it renders as neither background nor ray energy. Do not read it as a throughput knob: it does not reduce the work done per ray. Exposure is metered **before** the clip and is therefore unaffected by this key; that has a brightness consequence for pre-existing single-lens scenes, spelled out in [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.7. Not to be confused with the structural clipping a projection does on its own (a direction behind an orthographic fisheye's camera has no pixel to land on at all); that is the projection's domain, not this key. |
| `front` | boolean | no | false | Front-hemisphere clip: keep only what the camera faces. A SECOND clip dimension, independent of `visible` and ANDed with it — not a fourth `visible` value. (The CLI rejects `"visible": "front"` with error code 5; use `"front": true`.) |
| `globe_back_fade` | float | no | 0.0 | `globe` lens only (every other lens ignores it): the fog length of its **far side**, seen through the near side and fading like fog with distance from the camera: the far side's weight is `exp(−depth / globe_back_fade)`, so a larger value fades more slowly and nothing ever fades to exactly 0. In the globe's own units (unit sphere, camera `D = 4` away), so the far side's deepest point — straight behind the centre — sits `(D+1) − √(D²−1) ≈ 1.127` behind the silhouette; the GUI slider runs 0–2, where 0.3–0.6 reads as a light haze and 2 already shows the deepest point at ~0.57. `0` shows the camera-facing hemisphere only, which is the look before this key existed. Negative values are clamped to 0. See the `globe` lens section below. |
| `display_mode` | string | no | `"normal"` | How the screen signal is **displayed**. `"normal"`: the image itself. `"channel_br"`: the "bluer or redder here" diagnostic — each pixel becomes grey `clamp(0.5 + 2·(B − R), 0, 1)` of the halo-only sRGB channels at the same exposure and view, **before adding sky colour** (after gamma, the same subtraction an image editor's channel calculator does): mid grey = no difference, lighter = bluer, darker = redder. The value moves with exposure and flattens where R or B clips, so compare places at the same EV. Inert under `"tone": "print"`; while it is on, a colour-classed scene produces no raypath composite, and a fixed `ray_color` tint (first component ≥ 0) makes the diagnostic meaningless (it shows the tint's constant offset); each is logged as a warning at commit. Sky colour is excluded, not added back after the diagnostic; empty sky is mid grey. Background photos are excluded in the GUI. Overlays are drawn on top unchanged. The CLI rejects unknown values with error code 5. Formula: `src/util/channel_math.hpp`. |
| `background` | float array | no | [0, 0, 0] | Background color RGB, in **sRGB** (the numbers a color picker shows) |
| `paper` | float array | no | [1, 1, 1] | Print paper color, an sRGB triple |
| `overlap` | float | no | 0.0 | Dual-fisheye overlap-zone `abs(sky.z)` threshold (sine of the overlap angle); negative values clamp to 0. Ignored by `dual_fisheye_orthographic` |
| `tone` | string | no | `"screen"` | Screen adds light to the background. Print uses neutral ink on paper and ignores `ray_color`. |
| `ray_color` | float array | no | [-1, -1, -1] | Fixed linear RGB tint for CLI screen rendering. A negative first component selects natural spectral color. |
| `intensity_factor` | float | no | 1.0 | Intensity factor (`2^EV`). Scales the ray energy only: `0` renders a frame with no light at all but with every annotation (`grid`, `horizon`, markers, labels) still drawn, which is how to get a bare grid to draw over. |
| `ev_mode` | string | no | "relative" | Exposure anchor: `"relative"` anchors to the **scene's** sky brightness — a P99 radiance measured on a fixed full-sky buffer, so the lens, FOV, camera pose, `visible` and output resolution no longer move the exposure, and the same document renders at the same brightness however you look at it (the image also keeps its look as `ray_num` grows, so `ray_num` still co-determines brightness — that is what `"absolute"` is for). `"absolute"` anchors to the light source's emitted energy, so two renders at the same `intensity_factor` are directly comparable across configs (only within one lens/FOV/resolution — see [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §7). A missing key means `"relative"`; the CLI rejects unrecognized strings with error code 5. ⚠️ `"relative"` output brightness **moved** when that anchor changed — every config, by −2.02…+2.55 stop across the measured corpus, in a direction that depends on the scene; the migration law and the table are in [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.8, and `intensity_factor` cancels the shift exactly if a specific render needs its old look. See [`doc/rendering/adaptive-brightness.md`](rendering/adaptive-brightness.md) §3. |
| `grid` | object | no | see below | Grid configuration |


For a red tint, set `"tone": "screen", "ray_color": [1, 0, 0]` in the original renderer
and run `Lumice -f original.json`. Even `[1, 1, 1]` requests a tint (neutral gray).
Omit the field or use `[-1, -1, -1]` for natural color. On importing a tint the GUI
warns and keeps the value in the project. Neither preview nor Config JSON export applies
it, even after switching from Print to Screen. Export writes `[-1, -1, -1]`.

#### lens (Lens Configuration)

The [orthographic example](../examples/lens_orthographic.json) reaches 180° at the minimum focal length.

```json
{ "type": "fisheye_orthographic", "f": 12 }
```

Use these strings in `lens.type` and in `renderer.lens_type` in both old and current `.lmc` files.
The [C API](interfaces/c_api.md#lens-ids-and-view-validation) uses stable IDs. The GUI groups
each orthographic lens with its fisheye siblings, so the fifth menu item has ID 8.
Menu positions have no meaning in a file.

| ID | JSON name | Focal formula | Maximum FOV |
|---:|---|---|---:|
| 0 | `linear` | Linear | 179° |
| 1 | `fisheye_equal_area` | Equal area | 360° |
| 2 | `fisheye_equidistant` | Equidistant | 360° |
| 3 | `fisheye_stereographic` | Stereographic | 359° |
| 4 | `dual_fisheye_equal_area` | Equal area | 360° |
| 5 | `dual_fisheye_equidistant` | Equidistant | 360° |
| 6 | `dual_fisheye_stereographic` | Stereographic | 360° |
| 7 | `rectangular` | Rectangular | — |
| 8 | `fisheye_orthographic` | Orthographic | 180° |
| 9 | `dual_fisheye_orthographic` | Orthographic | 180° |
| 10 | `globe` | Linear | 90° |

Omitting the entire `lens` selects `linear` at 90°. A supplied object requires `type`.
The CLI and scene API reject missing or unknown types. GUI import warns and uses `linear` in either case.
Scene parsing checks angles even for full-sky dual fisheyes. Except for `rectangular`, the angle
must be positive and at most the listed maximum.

- `fov`: 90.0 (degrees); `globe` defaults to 30.0. The default applies only when the lens object states **neither** `fov` nor `f`; when it does, the document renders at that default and one WARNING line is logged naming the angle that was chosen (`lens: neither "fov" nor "f" given; using the default fov=...`), so an author who never wrote the angle can see which one they got. The GUI's import path applies the same default and reports it in its import warning.

**Note**:
- `fov` is the **full field of view covering the output image's short edge** (`min(width, height)`) in degrees — not the diagonal. For `rectangular` and `dual_*` types, `fov` is ignored (these are always full-sky projections). ⚠️ Computing `fov` from the diagonal instead gives a smaller apparent halo than intended: for example, a 3600×2400 linear render authored with a diagonal-based `fov = 120°` reproduces the framing of a short-edge-based `fov ≈ 87°` — a 22° halo comes out at roughly half its expected radius. Always derive `fov` (or `f`, below) from the short edge. The GUI preview shader uses the identical convention (`src/gui/preview_renderer.cpp`'s `linearInverse` / `fisheyeInverse`, `short_edge = min(u_resolution.x, u_resolution.y)`), so the same document renders at the same apparent size in the GUI and the CLI.
- `fisheye_orthographic` and `dual_fisheye_orthographic` are capped at **180°** (the projection formula `r = f·sin(θ)` aliases past θ=90°); values above 180 are rejected.
- `dual_fisheye_orthographic` does not support the `overlap` parameter (silently ignored).
- You can use `f` (focal length in mm, based on 35mm film) instead of `fov`. In the formulas below, `d = 12mm` is half the short edge of the 35mm-film-equivalent frame (35mm film's short edge is 24mm) — the same short-edge convention `fov` itself uses. The program converts `f` to `fov` using the correct formula for each projection model. The GUI's import path reads `f` too, through the same conversion (`src/util/lens_focal.hpp`, the one implementation both readers call), so a config written with `f` opens in the GUI at the same `fov` the CLI renders it at; the GUI's own export writes `fov` only. When `fov` is present it wins and `f` is ignored, on both sides.
  - Linear — `2·atan(d/f)`
  - Equal area — `4·asin(d/(2f))` (`f ≥ 6 mm`)
  - Equidistant — `2d/f`
  - Stereographic — `4·atan(d/(2f))`
  - Orthographic — `2·asin(d/f)` (`f ≥ 12 mm`)
  - Rectangular — ignores focal length and returns 0.

Convert the angular results from radians to degrees. At their lower limits equal area and
orthographic give 360° and 180° respectively. For positive focal lengths below those limits,
scene parsing rejects the value and GUI import warns and uses 90°.

**`globe` lens (outside-in perspective view of the celestial sphere)**:
- Projection model: a pinhole perspective camera placed at distance `D = 4.0` (in unit-sphere radii) from the unit sphere centered at the world origin, looking toward the sphere center. The shader ray-traces against the unit sphere and shades the sample pointed to by the hit point.
- `fov` range: `(0°, 90°]`; default `30°`. With the default the sphere fills approximately 96% of the viewport's short edge.
- `view.roll`: stored as a normal `view` field, but at render time it is **forced to 0** for the `globe` lens; the right-panel Roll slider is greyed out while `globe` is selected. Switching to a non-Globe lens restores the stored value (the field is preserved, only the rendered roll is overridden).
- `view.azimuth` / `view.elevation` semantics: under `globe`, they describe the **observer's orbit around the sphere**, not the camera's own attitude. The view matrix is mathematically the same as for inside-out lenses, but the user-facing intuition is inverted (Az/El point the camera *at* a place on the sphere instead of *toward* a direction in the sky).
  - Concretely: the sky direction at the **centre of the frame** is the one *opposite* to `(azimuth, elevation)`, i.e. `(azimuth + 180°, −elevation)`, and the frame shows the cap of angular radius `acos(1/D) ≈ 75.5°` around it (fixed by `D`; `fov` only scales the sphere on the canvas). The camera sits at distance `D` on the far side of that point and looks through the sphere's centre at it. So to centre the sun at altitude 45° / azimuth 0° — for a `grid.angular_dist` halo circle, say — write `"view": {"azimuth": 180, "elevation": -45}`. A `view` copied from an inside-out lens, which *faces* the sun, puts the sun 180° from the cap's centre: the sun-centred circles and markers then lie wholly on the far side and are not drawn, while parallels, meridians and the horizon — global curves that cross the cap from any orbit position — still are. That combination is the lens's orbit semantics at work, not a missing annotation.
- `view.elevation` clamp under `globe`: trackball drag and the right-panel slider both clamp to `[-89°, +89°]` to avoid the view-matrix degeneracy at ±90°.
- **Far side** (`globe_back_fade`): each pixel's ray crosses the sphere twice. By default only the near crossing is shown. With `globe_back_fade > 0` the far crossing's light is **added** to the pixel (a halo is emitted light, so the near side does not hide it), weighted by `exp(−depth / globe_back_fade)` (exponential fog), where `depth` is how much further the far point is from the camera than the silhouette. The weight is 1 at the rim, so the far side joins the near side continuously, is `e⁻¹ ≈ 0.37` at `depth = globe_back_fade`, and never reaches exactly 0 — there is deliberately no cutoff. The far side's **curves** — grid (`elevation` / `longitude`), `horizon`, `angular_dist` and `view_dist` — are drawn too, at the far point, with each line's opacity multiplied by the same weight, and underneath the near side's lines, so a near-side line always wins a pixel both touch. Markers (`zenith_nadir`, `markers`) and text labels stay on the near side alone. `visible` and `front` clip the two crossings **each by its own direction**: the near and far points of one pixel generally lie at different altitudes, so under `visible: upper` a far point below the horizon adds neither light nor lines even when the near point in front of it is kept, and a far point above the horizon still shows through a near point that is clipped. The sky `background` belongs to the near side: a pixel whose near point is clipped shows the far side's light over black (or bare `paper` under `tone: print`), never the sky colour. The raw XYZ export (`--format npy`, the C API) is not a display and keeps both sides' energy regardless. Known gap: with `raypath_color` the composite image still clips a globe pixel by its near point alone. Exposure is unaffected (far-side light does not count toward the landed energy). The GUI preview and the CLI apply the same weight; the formula lives in `lm_proj::GlobeBackFadeWeight` (`src/core/shared/projection_shared.h`).
- `.lmc` compatibility: the only field added is `globe_back_fade` (default 0); older `.lmc` files load unchanged.

#### view (View Configuration)

```json
{
  "azimuth": <angle>,
  "elevation": <angle>,
  "roll": <angle>
}
```

**Defaults**:
- `azimuth`: 0.0
- `elevation`: 0.0
- `roll`: 0.0

#### grid (Grid Configuration)

```json
{
  "angular_dist": [ ... ],
  "view_dist": [ ... ],
  "elevation": [ ... ],
  "longitude": [ ... ],
  "horizon": <boolean>,
  "horizon_label": <boolean>,
  "label": <boolean>,
  "angular_dist_label": <boolean>,
  "elevation_line": <boolean>,
  "longitude_line": <boolean>,
  "angular_dist_line": <boolean>,
  "view_dist_line": <boolean>,
  "view_dist_label": <boolean>,
  "zenith_nadir": { ... }
}
```

**Field descriptions**:

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `angular_dist` | object array | no | [] | Circles of constant angular distance from the sun — 22 and 46 being the halos most configs draw. **Rendered.** `value`, `opacity` and `color` take effect; `width` does not (see below). Read from the legacy key `central` when this one is absent. |
| `view_dist` | object array | no | [] | Circles of constant angular distance from the camera's **optical axis** — the axis-referenced twin of `angular_dist`, which is referenced to the sun. **Rendered.** Same rules: `value`, `opacity` and `color` take effect, `width` does not. The centre is not a field: it is the `view`'s own forward direction (`azimuth` / `elevation` / `roll`), which is why it does not move under `lens_shift` — a shifted lens moves where the axis lands on the canvas, not the axis itself, and the circles follow the axis. Added in v4.39; a file without the key draws no such circles. |
| `elevation` | object array | no | [] | Parallels — lines of constant elevation, in degrees. **Rendered** (as of v4.18; earlier versions parsed the list and drew nothing). Same rules as `angular_dist`: `value`, `opacity` and `color` take effect, `width` does not. |
| `longitude` | object array | no | [] | Meridians — lines of constant azimuth, in degrees. **Rendered.** Same rules as `elevation`. Added in v4.18; a file without the key gets an empty list, which draws nothing. |
| `horizon` | boolean | no | false | Draw a line along the celestial horizon (altitude 0), in the visible hemisphere only. Opt-in: set it to `true` to get the line. |
| `horizon_label` | boolean | no | false | Draw the horizon's TEXT label (`0°`). Added in v4.21. Independent of `horizon`: the label appears with the line switched off. |
| `label` | boolean | no | false | Draw the TEXT labels for `elevation` and `longitude` — the angle each line stands for. One switch for both families, matching the GUI's single grid label control. Added in v4.21. |
| `angular_dist_label` | boolean | no | false | Draw the TEXT labels for `angular_dist` (`22°`, `46°`). Added in v4.21. |
| `elevation_line` | boolean | no | true | Draw the `elevation` LINES. The list says where the parallels are, this says whether they are drawn — so `label: true` with `elevation_line: false` gives the numbers and no line. Defaults to `true`, unlike `horizon`: a file written before this key existed has a non-empty list that already drew its lines, and must keep drawing them. Added in v4.26. |
| `longitude_line` | boolean | no | true | Draw the `longitude` LINES. Same shape and same default-on reasoning as `elevation_line`. Added in v4.26. |
| `angular_dist_line` | boolean | no | true | Draw the `angular_dist` LINES. Same shape and same default-on reasoning as `elevation_line`; `angular_dist_label: true` with this `false` gives `22°` / `46°` and no ring. Added in v4.26. |
| `view_dist_line` | boolean | no | true | Draw the `view_dist` LINES. Same shape as the other three families' independent line switches (`elevation_line` / `longitude_line` / `angular_dist_line`, v4.26): the list says where the circles are, this says whether the lines are drawn, so `view_dist_label: true` with `view_dist_line: false` gives the numbers and no ring. Defaults to `true` because a list that is present was written to be drawn. Added in v4.39. |
| `view_dist_label` | boolean | no | false | Draw the TEXT labels for `view_dist` (`30°`, `60°`, …). Added in v4.39. |
| `zenith_nadir` | object | no | see below | Pixel-space ring markers drawn at the zenith and the nadir. One object for both, not a line list: the two directions are fixed (there is nothing per-line to name), and the GUI exposes a single switch, colour and radius for the pair. Added in v4.19. |

**`zenith_nadir` object**:

```json
{
  "enabled": <boolean>,
  "radius_px": <float>,
  "opacity": <float>,
  "color": [<r>, <g>, <b>]
}
```

**Defaults**:
- `enabled`: false
- `radius_px`: 8.0
- `opacity`: 0.6
- `color`: [0.8, 0.2, 0.2] (sRGB)

**Note**: every key is optional, including `enabled` — a present-but-partial object keeps the
struct defaults above for whatever it leaves out. `enabled` defaults to false, so a config that
omits `zenith_nadir` entirely draws nothing.

**The four `*_label` switches, and the one thing they do NOT control**

They decide whether the label GEOMETRY is computed, which is independent of whether the family's
own line is drawn. For the horizon that independence is directly usable — `horizon_label: true`
with `horizon: false` renders the numbers and no line. For the other families it became usable in
v4.26, when each got its own `*_line` switch: `label: true` with `elevation_line: false` renders
the parallels' numbers and no parallels. Before that the schema had no way to say it — "is this
family drawn" WAS "is its angle list non-empty", so asking for `elevation` labels meant asking for
the parallels themselves.

What they do NOT control is the label's OPACITY. A label is painted in its family's own colour and
opacity — each `angular_dist` / `view_dist` / `elevation` / `longitude` entry's own `opacity` and `color`, and a
`horizon_style` for the horizon — so a line at `"opacity": 0` is invisible together with its labels.
This mirrors the GUI, where a label has always taken its family's appearance; a renderer that let a
label outlive its line would show something the preview cannot.

Rendering is core's own: the CLI has no ImGui, so it embeds a typeface and rasterizes the labels
itself, from the same anchors the GUI preview reads. The two agree about WHICH labels appear and
where the curve puts them. They differ in two ways that are deliberate and will not be reconciled
by a threshold: the glyphs come out of two different rasterizers, and the GUI additionally clamps a
label inside the viewport and drops one that collides with another, while the CLI draws every
anchor where it lands.

**`central` is the old name for `angular_dist`**

The key was renamed because `central` never said what the number is: it is the angular distance
from the sun. Both decoders read `central` as an alias, with `angular_dist` winning if a file
somehow carries both; the encoder only ever writes `angular_dist`, so a config loaded and saved
comes back under the new name. Old files keep working indefinitely — there is no version gate on
this, because the two spellings never meant different things.

The C API field was renamed to match (`LUMICE_RenderParam.angular_dist` / `angular_dist_count`,
was `central_grid` / `central_grid_count`). That is a source-compatibility break with no layout
change; see the BREAKING note at `LUMICE_API_VERSION` in `src/include/lumice_api_version.h`.

**What the four line families draw, and what they ignore**

Each entry has its own `value`, sRGB `color`, `opacity` and optional `width_px` (nominal full width 1.5–12 pixels; omitted = 3). The renderer scales half that width by the local angular gradient, including the back of a Globe. The original `width` key still round-trips without affecting pixels.

`angular_dist` additionally accepts `center` (a marker name: `sun` by default, `antisolar`, `anthelion`, `subsun`, `zenith` or `nadir`) and `draw` (0 or absent inherits the family switches; 1 line, 2 label, 3 both). Example: `{"value":22.5,"center":"antisolar","draw":3,"width_px":5,"opacity":0.4}`. No marker need be enabled. `view_dist` always follows the camera axis.

- `grid.horizon_style` accepts `color`, `opacity` and `width_px` (defaults `[0.8,0.2,0.2]`, 0.6 and 3). The `horizon` and `horizon_label` switches still control visibility.
- `grid.display_overlay` defaults to false: legacy CLI files blend individual lines in linear light. GUI exports set it to true to blend on the displayed sRGB image and treat a uniformly styled coordinate grid as one layer. After emission, this mode draws the visible background and annotations even if no rays land in this view. Circles blend individually in list order, then `view_dist`, then horizon. A repeated 50% stroke covers 75%; back-side fade multiplies each stroke's opacity before blending. GUI import of core JSON still ignores `grid`; save a project to retain editable overlays.

**`longitude`, and why not `azimuth`**

The meridians are named for the same word the annotation layer already uses for them everywhere it
is public (`LUMICE_ANNOTATION_LONGITUDE`, `LUMICE_AnnotationRequest::longitude_deg`). Calling the
persisted key `azimuth` would have given one concept two vocabularies for no gain.

**How the GUI fills `elevation` and `longitude` when it exports**

The GUI has no per-line grid controls: it derives ONE step from the current field of view (30 deg
at 120 and wider, down to 0.5 deg below 2) and one shared colour, width and opacity for the whole grid.
Exporting expands that step into the explicit list this schema is built on — parallels every step
over ±80 deg with 0 excluded (the horizon owns that curve and carries its own colour), meridians
every step over the half-open (-180, 180] so the anti-meridian appears once — and repeats the
shared colour and opacity on every entry.

The adaptive step is therefore a display-side convenience, not part of the model: the list is the
model, and a config can name any parallels and meridians it likes, at any spacing, with a different
colour on each.

One consequence is worth knowing before zooming in: a narrow field of view picks a fine step, and a
fine step can expand past `LUMICE_MAX_CONFIG_GRID_LINES` (64) — 72 meridians at a 20 deg field of
view. The GUI REFUSES that export with a message naming the family and the count rather than
writing a truncated grid, because a shortened grid would be a CLI render that quietly differs from
what is on screen. Widen the field of view, or turn the grid off, and export again.

**Reference-point markers**: `grid.markers` defaults to `[]` and holds at most 6 entries.
Each requires a unique `id`: `zenith`, `nadir`, `sun`, `subsun`, `anthelion` or `antisolar`.
`enabled` defaults to `false`; `color` defaults to sRGB `[0.8, 0.2, 0.2]`.
For example, inside `grid`, write `"markers": [{"id":"sun","enabled":true,"color":[1,0.5,0]}]`.
The list shares `grid.markers_opacity` (default `0.6`) and `grid.markers_radius_px` (default `8.0` pixels).
A nonempty `markers` list replaces the legacy `zenith_nadir` pair entirely; an empty or omitted list falls back to that pair.

**Grid line configuration**:

```json
{
  "value": <angle>,
  "color": [<r>, <g>, <b>],
  "opacity": <float>,
  "width": <float>
}
```

**Defaults**:
- `color`: [1.0, 1.0, 1.0] (white)
- `opacity`: 1.0
- `width`: 1.0

## Configuration Validation Rules

<a id="id-uniqueness-validation"></a>

### ID Conventions

Use distinct positive integer `id` values within each of `crystal`, `filter` and `render` for unambiguous references.
The CLI does not validate uniqueness or `id > 0` for these IDs: `0` and duplicates can load, and core's maps keep the first inserted definition.
This differs from exclusive-color `population` and `created` IDs, which have additional positive-integer and uniqueness requirements.

### ID Reference Validity

- Crystal IDs referenced by `scene.scattering[].entries[].crystal` must exist in the `crystal` array
- Filter IDs referenced by `scene.scattering[].entries[].filter` must exist in the `filter` array
**Note**: `scene` is a single object, not an array. All renderers defined in the `render` array are automatically active.

### Array Length Validation

- `scene.light_source.spectrum` must be either a string (standard illuminant name) or an object array (each object containing `wavelength` and `weight`)
- `crystal[].shape.face_distance` uses the first 6 elements; a shorter array leaves the remaining faces at `1.0`, and a longer one is truncated after element 6 rather than rejected
- `crystal[].shape.upper_indices` / `crystal[].shape.lower_indices` must hold exactly 3 integers
  (if specified). An array of any other length is reported and the wedge angle keeps whatever value
  it already had — it is not skipped in silence. See [Reading the Miller-Index Fallback
  Warning](#11-reading-the-miller-index-fallback-warning) for the full set of rules and what each
  refusal looks like
- For `crystal[].shape.sync_group.face_distance`, prefer a 6-element array; a shorter or
  longer array is truncated/zero-padded rather than rejected — see [Shape-Scalar Sync
  Groups](#shape-scalar-sync-groups)
- `render[].resolution` array length must be 2
- `render` holds at most `LUMICE_MAX_CONFIG_RENDERERS` (4) entries; a longer array is rejected when
  the config is parsed (`config has N "render" entries, exceeding the limit of 4`), whichever
  backend will run it

### Configuration Capacity Limits

These are all `LUMICE_MAX_CONFIG_*` ceilings from `src/include/lumice_scene.h`; CLI/Scene API loading checks the corresponding capacities. Exclusive colors have tighter runtime limits, described in the colors section.

| Constant | Limit | Scope |
|----------|------:|-------|
| `LUMICE_MAX_CONFIG_CRYSTALS` | 256 | Crystal definitions |
| `LUMICE_MAX_CONFIG_FILTERS` | 256 | Filter definitions |
| `LUMICE_MAX_CONFIG_RENDERERS` | 4 | Renderers |
| `LUMICE_MAX_CONFIG_SCATTER_LAYERS` | 8 | Scattering layers |
| `LUMICE_MAX_CONFIG_SCATTER_ENTRIES` | 256 | Entries per scattering layer |
| `LUMICE_MAX_CONFIG_RAYPATH_LEN` | 64 | Face labels per literal ray path |
| `LUMICE_MAX_CONFIG_SPECTRUM_ENTRIES` | 255 | Discrete spectrum entries |
| `LUMICE_MAX_CONFIG_COMPLEX` | 32 | Complex filter compositions per scene |
| `LUMICE_MAX_CONFIG_CLAUSES` | 4096 | OR clauses per complex filter |
| `LUMICE_MAX_CONFIG_TERMS` | 64 | AND terms per clause |
| `LUMICE_MAX_CONFIG_COLOR_CLASSES` | 64 | Legacy color classes |
| `LUMICE_MAX_CONFIG_COLOR_REFS` | 32 | Match references per legacy color class |
| `LUMICE_MAX_CONFIG_GRID_LINES` | 64 | Lines per grid family per renderer |
| `LUMICE_MAX_CONFIG_MARKERS` | 6 | Markers per renderer; IDs must also be unique |

### Multiple Renderers and the GPU Route

Every entry of `render` is served by ONE simulation. On the legacy CPU path each renderer has its
own host-side consumer projecting the same exit rays. On a GPU route (`--backend metal` / `cuda`,
or the `LUMICE_TRACE_BACKEND` override) one device session likewise serves all of them: each exit
ray is projected once per renderer inside the trace kernel's exit tail, into one device plane per
renderer, so a two-renderer document (the shape the GUI exports: preview + export projection) runs
at close to a single renderer's throughput rather than twice its cost — measured at 0.91–0.95× of
either renderer alone on Metal (`test/performance/test_metal_multi_renderer_throughput.py`) — and
no longer falls back to the CPU path because it has more than one renderer. `doc/backends/seam-design.md`
§4.2.1 describes the mechanism.

The GPU route can still decline a config and run it on the CPU path, batch-wide (there is no
per-renderer mixing):

- the config carries more renderers than the backend serves per session (4 for both Metal and
  CUDA — the same count the parser rejects above, so this cannot happen from a config file);
- a renderer the backend's compatibility check declines (today both backends accept every lens
  type and view, so this cannot happen either);
- the backend fails mid-run (a device or pipeline-state error).

When any of these happens the CLI says so on its stats line (`backend=cpu, fell_back=true` after
the ray counts; see the [CLI quickstart](user-manual/03-cli-quickstart.md)), the `benchmark`
subcommand's `[BENCHMARK]` JSON carries the same `backend` / `fell_back` fields, and the C API
reports it through `LUMICE_GetActiveBackend` / `LUMICE_GetBackendFallbackFlag` (the GUI polls the
latter). A raypath-analysis session is not a fallback: it runs on the CPU path by design.

### Value Range Validation

- Angle values are typically between -180 and 180 degrees (may exceed in certain cases)
- `crystal[].shape.upper_h` and `lower_h` are not clamped to `[0.0, 1.0]`: negative
  values fold to their absolute value before use, and any value `>= 1.0` reaches the
  same full-apex result as exactly `1.0` — it is not an error. See [Pyramid Shape
  Legality](#pyramid-shape-legality) below for what each range actually produces.
- Use 0.0 to 1.0 for `render[].background` and for explicit `ray_color` tints.
- `render[].background` is **sRGB**: on a pixel with no halo energy, the rendered color is exactly
  the triple written here. It is converted to linear when the config is read, because the
  background is added to the halo's radiance and that addition only means anything in linear
  space; it is converted back to sRGB whenever a config is written out. (`ray_color` is linear —
  it is a tint applied to radiance, not a color the viewer sees directly. The `LUMICE_RenderParam`
  C struct is linear on both fields; only the JSON keys differ.)

### Pyramid Shape Legality

- **`upper_h` / `lower_h` boundaries**:
  - `0.0` (or any value that folds to `0.0`): that side has no cone at all — it is
    capped by a basal face instead (see the `prism_h == 0.0` cases below for how that
    cap attaches when there is no straight prism band either).
  - `(0.0, 1.0)`: the cone is truncated below its apex (a frustum), and that side gets
    a basal face at the truncation plane.
  - `>= 1.0`: the cone reaches its full apex — no basal face on that side. A value
    above `1.0` is not an error; it clamps to the same result as exactly `1.0`.
  - A narrow band of `upper_h`/`lower_h` values immediately below `1.0` (on the order
    of `1e-4` wide) snaps to the exact full apex rather than the fractional height
    technically requested. This is intentional: it replaces a former defect where
    crystals landing in that band silently lost the cone entirely. See [Common
    Configuration Errors](#common-configuration-errors) below for the one case where
    the snap logs a warning.
- **Wedge angle legality**: a cone's wedge angle — `upper_wedge_angle`/`lower_wedge_angle` when set
  directly, or derived from `upper_indices`/`lower_indices` (Miller indices) — must
  fall within `[0.1°, 89.9°]` — both endpoints included, so exactly `0.1` and exactly
  `89.9` still build a cone. Outside that range, the cone on that side is
  treated as absent, the same as `upper_h`/`lower_h` folding to `0.0` — silently, with
  no warning of its own (the shape still builds fine as long as the rest of the
  crystal — the other side's cone, or the prism band — still gives it enough faces).
  Only the direct `upper_wedge_angle`/`lower_wedge_angle` route is silent this way: an out-of-range
  angle arrived at from Miller indices is refused before it ever becomes an angle, and
  reported — see [Reading the Miller-Index Fallback
  Warning](#11-reading-the-miller-index-fallback-warning).

  **What the angle is measured from.** The wedge angle is the angle between the pyramidal
  face and the **c axis** — equivalently, between the pyramidal face and the prism (side)
  face it rises from. It is *not* the angle to the basal (top/bottom) face, and the two are
  easy to mistake for each other because crystallographic tables usually quote the basal one.
  The classic ice pyramidal face `{1, 0, -1, 1}` is listed in the literature at 62.0° to the
  basal plane; the same face is `upper_wedge_angle = 28.0°` here, since 90° − 62.0° = 28.0°. A value
  copied straight out of a table without that subtraction builds a visibly different crystal
  rather than failing, which is why it is worth stating.
- **`prism_h == 0.0` (no straight prism band)** is legal in every combination of
  cones:
  - *one side has a cone, the other does not*: legal. The cone-less side's basal cap
    is built directly from the corners of the cone-bearing side's wall ring — there is
    no prism wall to attach it to instead.
  - *both sides have a cone*: legal — a bipyramid with no straight band. The two cones
    meet at a single ring; neither side gets a basal cap (a basal cap only exists on a
    side that has no cone).
  - *neither side has a cone*: zero-volume. The crystal is dropped and contributes
    zero energy, same as any other degenerate shape — this is the only one of the
    three combinations that is not a legal solid.
- **Irregular `face_distance` can turn an apex into a ridge, not a point** — this is
  legal geometry, not a degenerate input. When the six `face_distance` values are not
  all equal, the search that locates a cone's apex can have a *tied* maximum along a
  line segment instead of a single point, so the "tip" is a two-endpoint ridge. Each
  endpoint belongs only to the subset of the six cone faces whose planes actually pass
  through it — not all six.

### Required Field Validation

- Top-level `crystal`, `filter`, `render` arrays and the `scene` object are required; `filter` may be `[]`
- `scene.light_source`: `type`, `altitude`, `spectrum` are required; `lamp` additionally requires `azimuth`, `distance`, `radius`, `range`, `extinction`
- `crystal`: `id`, `type`, `shape` are required
- `filter`: `id`, `type` are required
- `scene`: `light_source`, `ray_num`, `max_hits`, `scattering` are required
- `scene.scattering[]`: `prob` is required (no default — missing `prob` is rejected; there is
  no implicit fallback to 0, so a config that wants the historical no-multi-scattering behavior
  must write `"prob": 0` explicitly)
- `scene.scattering[].entries[]`: `crystal` is required
- `render`: `id`, `resolution` are required
- `crystal[].axis`, if present at all, requires `zenith`; `azimuth` and `roll` may each be
  omitted independently (see [axis Defaults](#axis-orientation-distribution-defaults) above)
- Any distribution slot written as an object — `axis.{zenith,azimuth,roll}`, and the shape
  scalars `height` / `prism_h` / `upper_h` / `lower_h` / `face_distance[]` — requires `type`.
  A distribution slot may instead be written as a bare number for a fixed value (e.g.
  `"zenith": 30`), which needs no `type`.

For a finite run, `ray_num` must be a positive integer (`> 0`); for continuous rendering, write `"infinite"`. The CLI rejects `0`, negative values (including `-1`), and floating-point JSON numbers (including `1.0`) with `LUMICE_ERR_INVALID_VALUE`, reporting the `scene.ray_num` field path.

### Type Validation

- `crystal[].type` must be "prism" or "pyramid"
- `scene.light_source.type` must be "sun" or "lamp"; lamps require the physical fields and support checks described above
- `filter[].type` must be "none", "raypath", "entry_exit", "direction", "crystal", or "complex"
- `render[].visible` must be "upper", "lower", or "full"
- `render[].lens.type` must use a name from the [lens table](#lens-lens-configuration).

### CLI Error Codes

On a load failure, the CLI logs the JSON field path and rejection reason, or the parse reason for invalid JSON syntax.
It also prints the filename, the `LUMICE_ERR_*` error-code name and its numeric code, for example:
`Error: failed to load configuration from file 'config.json': LUMICE_ERR_INVALID_VALUE (error code 5)`.
The numbers are `LUMICE_ErrorCode` from `src/include/lumice_base.h` (`0` is success):

| Code | Name | Meaning |
|-----:|------|---------|
| 1 | `LUMICE_ERR_NULL_ARG` | Null API argument |
| 2 | `LUMICE_ERR_INVALID_JSON` | Invalid JSON syntax (including comments) |
| 3 | `LUMICE_ERR_INVALID_CONFIG` | Invalid configuration structure, reference or capacity |
| 4 | `LUMICE_ERR_MISSING_FIELD` | Required field missing |
| 5 | `LUMICE_ERR_INVALID_VALUE` | Invalid field value or type |
| 6 | `LUMICE_ERR_FILE_NOT_FOUND` | Configuration file could not be opened |
| 7 | `LUMICE_ERR_SERVER` | Server error |
| 8 | `LUMICE_ERR_UNKNOWN` | Unknown error |

For example, missing top-level `filter` or layer `prob` returns `LUMICE_ERR_MISSING_FIELD` (`4`); invalid `visible`, `ev_mode`, `display_mode` or `ray_num` returns `LUMICE_ERR_INVALID_VALUE` (`5`). Read the accompanying field-path diagnostics to locate the rejected input. Some range checks run only when the configuration is committed and can instead report a commit failure with diagnostics.

## Common Configuration Errors

### 1. Undefined ID Error

**Description**: Referencing a non-existent ID

**Incorrect example**:
```jsonc
{
  "scene": {
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 999}  // Error: crystal ID 999 does not exist
        ]
      }
    ]
  }
}
```

**Correct example**:
```jsonc
{
  "crystal": [
    { "id": 1, ... }
  ],
  "scene": {
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 1}  // Correct: references a defined crystal
        ]
      }
    ]
  }
}
```

### 2. Missing Crystal in Scattering Entry

**Description**: A scattering entry is missing the required `crystal` field

**Incorrect example**:
```jsonc
{
  "scattering": [
    {
      "prob": 0,
      "entries": [
        {"proportion": 50}  // Error: missing "crystal" field
      ]
    }
  ]
}
```

**Correct example**:
```jsonc
{
  "scattering": [
    {
      "prob": 0,
      "entries": [
        {"crystal": 1, "proportion": 50}  // Correct: crystal ID specified
      ]
    }
  ]
}
```

### 3. Type Error

**Description**: Using an incorrect crystal type name

**Incorrect example**:
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "HexPrism"  // Error: should use "prism"
    }
  ]
}
```

**Correct example**:
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "prism"  // Correct: use "prism"
    }
  ]
}
```

### 4. Missing Required Field

**Description**: A required field is missing

**Incorrect example**:
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "prism"
      // Error: missing "shape" field
    }
  ]
}
```

**Correct example**:
```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": {
        "height": 1.3
      }
    }
  ]
}
```

### 5. Incorrect Configuration Structure

**Description**: The configuration structure does not meet requirements

**Incorrect example**:
```jsonc
{
  "scene": [  // Error: scene should be a single object, not an array
    {
      "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
      "ray_num": 1000000
    }
  ]
}
```

**Correct example**:
```jsonc
{
  "scene": {  // Correct: scene is a single object
    "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      { "prob": 0, "entries": [{"crystal": 1}] }
    ]
  }
}
```

### 6. Reading the Apex-Rescue Warning

**Description**: `upper_h` or `lower_h` landed close enough to `1.0` that the solver
snapped that cone to its exact full apex instead of building the fractional height
requested. The resulting crystal is still a valid solid — this is not a rejection —
but the message is worth reading, because it means the request landed on the
tolerance boundary between "truncated" and "full apex" (see [Pyramid Shape
Legality](#pyramid-shape-legality) above).

**What it looks like** (from `src/core/geo3d_closedform.cpp`):
```
ComputeClosedFormPyramid: <upper|lower> cone has no cross-section at inset <m>
(apex inset <apex_m>), yet is not recognised as collapsed; face_distance=[...].
Degrading that cone to a single apex point. To get the truncated shape instead,
move upper_h/lower_h away from 1.0 or widen the spread between face_distance
entries.
```

**How to respond**: follow the message's own suggestion — move `upper_h`/`lower_h`
further from `1.0`, or widen the spread between the `face_distance` entries. On the
shipped tolerance binding this path is not expected to fire at all (a 413,280-point
sweep across the near-apex band never triggered it); if you do see it, you have found
an edge case narrower than the ones already closed, and the same two remedies apply.

### 7. Reading the Dropped-Face Warning

**Description**: One of the crystal's faces came out thinner than the geometry solver
can resolve — typically a side face whose two bounding corners are a few times
`1e-5` apart relative to the crystal's own size. The solver reached that face while
walking the cross sections, but could not keep three distinct vertices on it, so the
face is dropped. Unlike the apex-rescue case above, the result is **not** a valid
solid: the faces beside the dropped one keep the edges it was supposed to close, so
the surface has a hole in it.

Nothing downstream rejects such a crystal — the legality check counts present faces
and does not test whether they form a closed surface — so this warning is the only
signal you get. Rays traced through it will refract at the remaining faces and the
run will report statistics as usual.

**What it looks like** (from `src/core/geo3d_closedform.cpp`):
```
ComputeClosedFormPyramid: face slot(s) [13] were reached by the emitter but kept
fewer than 3 distinct vertices, so they are dropped and the surface they bounded is
left open; face_distance=[...], upper_h_inset=..., lower_h_inset=... This crystal has
a face thinner than the solver can resolve. To get a well-formed solid instead, widen
the spread between the face_distance entries around the offending face, or move
upper_h/lower_h away from that face's collapse height.
```

**How to respond**: the slot numbers in the message name the offending faces — slots
`0`/`1` are the two basal faces, `2`–`7` the six prism sides, `8`–`13` the upper cone
faces, `14`–`19` the lower cone faces, each `i`-th entry sharing direction `i` with
the corresponding `face_distance[i]`. Widen the spread between the `face_distance`
entries around that direction so the face is either comfortably present or cleanly
absent, rather than sitting on the resolution boundary. Moving `upper_h`/`lower_h`
also helps when the face collapses partway up a cone rather than at the shoulder.

### 8. Missing `prob` in a Scattering Layer

**Description**: A `scene.scattering[]` layer is missing the required `prob` field. There is no
implicit default — this used to silently fall back to `0.0`, but that fallback has been removed.

**Error message**:
```text
scene.scattering[0] is missing required field "prob" (multi-scattering probability). The
historical default was 0.0; add "prob": 0 explicitly to keep that behavior.
```

**Incorrect example**:
```jsonc
{
  "scattering": [
    {
      // Error: missing "prob"
      "entries": [{"crystal": 1}]
    }
  ]
}
```

**Correct example**:
```jsonc
{
  "scattering": [
    {
      "prob": 0,  // Correct: explicit even if you want the old no-multi-scattering behavior
      "entries": [{"crystal": 1}]
    }
  ]
}
```

### 9. Distribution Object Missing `type`

**Description**: A distribution slot (`axis.zenith` / `axis.azimuth` / `axis.roll`, or a shape
scalar such as `height`, `prism_h`, `upper_h`, `lower_h`, or an entry of `face_distance[]`) is
written as a JSON object but omits `type`. A bare number needs no `type`; an object does.

**Error message** (axis slots name themselves; shape scalars share one generic message that does
not name the field):
```text
axis.zenith is a distribution object with no "type". Write axis.zenith either as a bare number
for a fixed angle (e.g. "zenith": 20) or as an object naming the distribution (e.g. "zenith":
{"type": "gauss", "mean": 20, "std": 5}).
```
```text
distribution object is missing required key "type". Write either a bare number (e.g. 20) or an
object naming the distribution (e.g. {"type": "gauss", "mean": 20, "std": 5}).
```

**Incorrect example**:
```jsonc
{
  "axis": {
    "zenith": { "mean": 20, "std": 5 }  // Error: missing "type"
  }
}
```

**Correct example**:
```jsonc
{
  "axis": {
    "zenith": { "type": "gauss", "mean": 20, "std": 5 }  // Correct
  }
}
```

### 10. `axis` Present but Missing `zenith`

**Description**: Once `axis` is written at all, `zenith` is required — there is no default for
it in that case. (Omit `axis` entirely to get the default fixed orientation instead; see
[axis Defaults](#axis-orientation-distribution-defaults) above.)

**Error message**:
```text
axis is present but has no "zenith", which is required whenever `axis` is written at all (omit
`axis` entirely to get the default orientation instead). Write axis.zenith either as a bare
number for a fixed angle (e.g. "zenith": 20) or as an object naming the distribution (e.g.
"zenith": {"type": "gauss", "mean": 20, "std": 5}).
```

**Incorrect example**:
```jsonc
{
  "axis": { "azimuth": 0 }  // Error: "axis" is present but "zenith" is missing
}
```

**Correct example**:
```jsonc
{
  "axis": { "zenith": 30, "azimuth": 0 }  // Correct
}
```

### 11. Reading the Miller-Index Fallback Warning

**Description**: `upper_indices` / `lower_indices` name the pyramidal face whose wedge angle
the crystal is built at, and they are refused rather than partly used when they cannot name one.

The three integers are `(h, k, l)` — the reduced three-index form. They are **not** a
four-index Miller-Bravais label with one number dropped. The crystal editor in the GUI
displays the four-index form `{h, k, i, l}` (the ice default reads `{1, 0, -1, 1}`), where the
third number is derived rather than stored: `i = -(h + k)`. Writing four numbers here is
therefore not a longer spelling of the same thing — it is one number too many, and it is
refused. Because the default has `k = 0`, `i` is just `-h`, and the two notations happen to
carry the same digits in a different order, which is what makes the mistake easy to make and
hard to notice.

A triple is refused when:

- it does not hold exactly three integers — including the four-index label copied out of the
  GUI, and a triple left half-written;
- `k != 0` — a pyramidal face turned off the prism edges is not a shape this crystal model can
  express, so there is no angle to convert it to;
- `h` or `l` is negative;
- any element is not a whole number;
- `h` and `l` are individually well-formed but their ratio makes an angle outside `[0.1°, 89.9°]`,
  which builds no face — see [Pyramid Shape Legality](#pyramid-shape-legality) above.

`h == 0` is **not** a refusal. It states that this side of the crystal has no pyramidal cap, and
sets that side's wedge angle to 0. It is a legal document and passes without a word.

**What it looks like**: all three entry points refuse the same inputs, but they do not word the
report identically. The command-line config reader and the C API share one short, uniform line;
the GUI's document import writes a fuller sentence instead, and additionally raises an
import-warning popup rather than only writing to its log panel. Both name the same three things —
which field, why it was refused, and what angle was kept — they just say it differently.

The command-line config reader and the C API (`src/config/crystal_config.cpp`,
`src/server/scene_json_to_config.cpp`):
```text
Crystal shape "upper_indices": [1,0,-1,1] is not a usable wedge angle (invalid, offending
index -1); keeping 28.00.
```
`offending index` names which of the three slots is to blame — `0` = h, `1` = k, `2` = l — and is
`-1` when no single slot is: a wrong count is not any one slot's doing, and an unbuildable angle
comes from the ratio, in which two individually valid integers combine badly.

The GUI's document import (`src/gui/file_io.cpp`) reports the same verdict as a sentence instead
of a slug, so a reader does not need the `offending index` table above to know which field failed:
```text
crystal id=0 shape.upper_indices states [1,0,-1], which is not a usable wedge angle: l must not
be negative. Keeping 28.00 degrees.
```

**How to respond**: the wedge angle keeps the value it already had — the field default of 28.0°,
or whatever `upper_wedge_angle`/`lower_wedge_angle` had been set to. It is not zeroed and not made negative,
so a refused document still renders; it renders a crystal you did not ask for. Write three
non-negative integers with `k = 0`:

```jsonc
{
  "upper_indices": [1, 0, 1],   // correct: (h, k, l), k = 0 -> upper_wedge_angle = 28.0 degrees
  "lower_indices": [1, 0, -1, 1] // wrong: the GUI's four-index label; drop the derived i = -(h+k)
}
```

Setting `upper_wedge_angle` / `lower_wedge_angle` directly is always an alternative — when both are present the
explicit angle wins and the indices are not read at all.

## Configuration Best Practices

### Performance Optimization Tips

1. **Ray count settings**:
   - Use a small `ray_num` (e.g., 10000) for testing
   - Adjust according to requirements for production; typically 1000000 or more

2. **Configuration reuse**:
   - Avoid defining duplicate crystals; reuse them via ID references in scattering entries

3. **Filter usage**:
   - Proper use of filters can reduce unnecessary computation
   - Use the `filter` field in `scene.scattering[].entries[]`

### Common Scene Configuration Templates

#### Simple Halo Simulation

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 1.2 }
    }
  ],
  "filter": [],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 20.0,
      "diameter": 0.5,
      "spectrum": "D65"
    },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 1}
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "resolution": [1920, 1080],
      "lens": { "type": "linear", "fov": 40 }
    }
  ]
}
```

#### Multi-Crystal Scattering Simulation

```json
{
  "crystal": [
    { "id": 1, "type": "prism", "shape": { "height": 1.2 } },
    { "id": 2, "type": "prism", "shape": { "height": 0.8 } },
    { "id": 3, "type": "pyramid", "shape": { "prism_h": 1.0, "upper_h": 0.3 } }
  ],
  "filter": [
    { "id": 1, "type": "raypath", "raypath": [3, 5], "symmetry": "P" },
    { "id": 2, "type": "entry_exit", "entry": 3, "exit": 5 }
  ],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 20.0,
      "spectrum": "D65"
    },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      {
        "entries": [
          {"crystal": 1, "proportion": 100},
          {"crystal": 2, "proportion": 50},
          {"crystal": 3, "proportion": 30}
        ],
        "prob": 0.2
      },
      {
        "prob": 0,
        "entries": [
          {"crystal": 2, "proportion": 20, "filter": 2},
          {"crystal": 3, "proportion": 100, "filter": 1}
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "resolution": [1920, 1080],
      "lens": { "type": "linear", "fov": 40 }
    }
  ]
}
```

### Debugging Tips

1. **Small-scale test configuration**:
   - `ray_num`: 100 or less
   - Use a single wavelength (`"spectrum": [{"wavelength": 550, "weight": 1.0}]`)
   - Reduce the number of crystals

2. **Detailed logging**:
   - Check configuration parsing logs to locate issues

## GUI Personal Defaults (User Overrides)

This is a **separate file from the scene configuration above** — it does not live next to `crystal`/`filter`/`scene`/`render` and is only read by the GUI, never by the CLI. It lets a user carry personal preferences (a favorite lens, a retuned axis preset) across every new document on their own machine, without hard-coding one user's habit as everyone's factory default.

#### File location

One JSON file per OS user-config directory, never next to the executable (a read-only install or a multi-user machine may not be writable there):

| Platform | Location |
|----------|----------|
| Windows | `%APPDATA%\Lumice\user_defaults.json` |
| macOS | `~/Library/Application Support/Lumice/user_defaults.json` |
| Linux | `$XDG_CONFIG_HOME/lumice/user_defaults.json`, falling back to `~/.config/lumice/user_defaults.json` |

GUI file logging is controlled by **File** in the Log panel and defaults to off. Starting, using and exiting the GUI with File off never creates or clears a log. Enabling it appends to `lumice.log` in the configuration directory above for normal launches, or `<dir>/lumice.log` with `--user-config <dir>`. With `--no-user-config`, it uses a process-exclusive directory in the system temporary directory, without accessing personal or shared working-directory logs. An unavailable default configuration directory also uses an exclusive temporary directory. The panel displays the full path actually used. Disabling flushes and stops file writes; re-enabling appends to the same path and preserves existing contents. Temporary logs remain after exit for diagnostic collection.

If the log directory or file cannot be written, File stays off and the panel shows the reason. Console and panel logging remain available; there is no fallback to a personal log or another shared location.

#### Format: a sparse GuiState document, plus a presets subtree

The bulk of the file is **not a new format** — it is a partial dump of the same JSON the GUI's `.lmc` files serialize their configuration section from (the same document-level fields: `sun`, `sim`, `renderer`, and the view-only fields such as overlay colors, aspect preset, background image). Any key it omits falls back to the factory value, because the parser that reads it is the same one used everywhere else, and that parser has always treated a missing key as "use the factory default" — there is no separate merge logic for this file.

Alongside that, a `presets` subtree carries per-preset overrides for the built-in axis-orientation presets, e.g.:

```json
{
  "renderer": { "lens_type": "fisheye_orthographic" },
  "presets": {
    "axis": {
      "column": { "zenith_std": 0.3, "zenith_type": "laplacian" }
    }
  }
}
```

`presets.axis` accepts `column`, `plate`, `parry`, `lowitz` and `random` (there is no `custom` entry).
Each preset can independently override nine keys: `zenith_mean`, `zenith_std`, `zenith_type`,
`azimuth_mean`, `azimuth_std`, `azimuth_type`, `roll_mean`, `roll_std` and `roll_type`.
Numeric faces must be finite numbers and are stored verbatim, without clamping to the classifier's tolerance domain.
Type faces accept `gauss`, `gauss_legacy`, `laplacian`, `uniform` and `zigzag`, without preset-family restrictions.
Unknown spellings are ignored and reported; one bad key does not discard other valid keys.
Missing keys use built-in values. Random supports all nine overrides just like the other presets.

`presets.wedge` is an array of custom Miller-index presets, e.g. `[{"h":1,"k":0,"l":2}]`.
Every entry requires integer `h`, `k` and `l` that build a cone face; unusable or duplicate triples are ignored and reported.

The `app` subtree holds application preferences separately from document defaults and the preset library:

| Key | Type / values | Purpose |
|-----|---------------|---------|
| `use_gpu_backend` | boolean | GPU use for new documents |
| `worker_count` | integer; `0` auto | Simulation workers for new documents; the editor allows values ≥ 0 |
| `entry_edit_preview_style` | integer `0`–`3` | Entry Edit startup style: Wireframe, Hidden Line, X-Ray, Shaded; default `1` |
| `ui_scale_multiplier` | `0.75`, `1.0`, `1.25`, `1.5`, `2.0` | UI scale multiplier; default `1.0` |
| `lamp_main_coordinates` | `"ground"` / `"eye"` | Shared Lamp editor startup coordinates; default `"ground"` |
| `lamp_scene_coordinates` | `"ground"` / `"eye"` | Legacy fallback used only when `lamp_main_coordinates` is absent |

Only fields eligible for defaults are accepted from the document portion; crystal, layer, filter and color collections are not imported as new-document content.

#### Degraded-input behavior

An unparseable or non-object file, a field with the wrong JSON type, a non-numeric/non-finite preset value, or an unrecognized preset type are all reported through one notice channel rather than several ad hoc warnings, so a user can always find the full list of what was ignored or adjusted in one place. A field-level type error discards the whole GUI-state half of the overlay (never a half-applied result); the presets subtree is parsed independently.

**Document defaults only ever apply to a brand-new document** — they never override a value already present in a file being opened, whether that file is a `.lmc` project or a CLI JSON config imported through the GUI. Loading someone else's file always reproduces what that file itself specifies (or the factory value for anything it omits), regardless of what is saved on the machine doing the loading.

#### Editing: one write per Save, never a live view of the file

The `Settings` panel (opened from the top-bar `Settings` button) reads the override file when it opens.
Keep selections, preset-library edits and application preferences are staged in memory; **Save as my defaults** writes the file.
Close, the title-bar X or Esc discards unsaved defaults edits and leaves the disk file unchanged.
Editing Current value in the table changes the current document directly, and UI scale previews immediately; closing the panel does not undo these live changes.

The table's **Keep** column selects document fields to save: checked rows write the current document's values, unchecked rows are removed from the override.
**Reset all my defaults** clears those document-row selections; **Save as my defaults** is still required to write the change. Presets and application preferences are retained.
Preset-library and `app` edits are saved alongside them.

The panel's table names two different values of the same key, which is worth spelling out here because the two are easy to conflate:

- **"Current value"** — the current document's value for this key, which Save as my defaults writes when Keep is checked. It is not what the file on disk currently holds; the "Source" column says "Mine" for a saved override of that key and "Factory" otherwise.
- **"Origin value"** — the literal factory value, `GuiState{}` serialized with nothing layered on top. It is not "the effective default before you started editing" — a key you have saved a non-factory value for shows the same Origin value regardless of what is stored.

See `doc/gui/gui-state-governance.md` §8 for the panel's internal architecture (how a row's existence is generated from the serialized document while its editor is a separate registered table, and the full shape of the copy model above).

#### `--user-config` / `--no-user-config`

Two CLI switches (deliberately not environment variables — a user-facing behavior switch left to an env var causes silent per-machine drift):

- `--user-config <dir>`: use the given directory instead of the OS default, for testing or for running multiple isolated profiles.
- `--no-user-config`: skip personal defaults entirely; every new document uses factory values only.

The interactive GUI binary defaults to auto-detecting the OS directory when neither flag is passed. The GUI test binary defaults to disabled instead, so a visual-regression reference image never depends on whichever `user_defaults.json` happens to exist on the machine that captured it.

<a id="exclusive-colors-opt-in"></a>

## Raypath Colors

### Exclusive Colors

See [a runnable scene](../examples/colors_exclusive.json) and the [design and API](gui/colors-design.md).
The exclusive object requires a `classes` array. Set `raypath_color.assignment` to `"exclusive"`. Give referenced scattering entries distinct positive
`population` IDs, independent of crystal IDs. Every class requires a distinct positive `created` serial
and a linear RGB `color` in `[0,1]`. Use `population` for whole-entry paint, or a nonempty `match`
for custom rules. Each match reference uses `population`, never mixed with `layer`/`crystal`.

- `combine` defaults to `"any"` (OR), with `"all"` (AND) and `"dnf"` (OR of ANDs) also supported. In DNF, refs sharing a positive `term` are ANDed, and terms are ORed; `term` is required only for DNF and forbidden otherwise.
- Reference `type` defaults to `"none"` (whole-entry match), or can be `"raypath"` (requires `raypath`) or `"entry_exit"` (optional `entry`, `exit`, `min_len`, `max_len`, as for filters). `symmetry` may contain only `P`, `B` and `D`.
- A matching custom rule wins over whole paint. Remove strict supersets within the same tier, then choose the newest remaining match. Unmatched rays retain their spectrum; `natural` defaults to `true`, and `false` hides them.
- `mode` defaults to `"painter"`; `"additive"` and `"dominant"` are also supported. Array order controls compositing order, independently of `created`.
- Class `visible` defaults to `true`, `solo` to `false`. If any class is solo, only solo classes display and the natural layer is hidden; otherwise visible classes and the enabled natural layer display. These switches do not reassign ray ownership.

Exclusive mode allows at most 16 classes, 16 deduplicated reference predicates and 32 conjunctions;
each population allows at most 4 symmetry groups, with at most 8 distinct predicates per group.
The ordinary render is unchanged; the composite image uses the `_components` suffix.
GUI Assign creates the exclusive format and exports `assignment: "exclusive"`; loaded legacy colors can be retained until conversion.

### Legacy Compatibility

Without `assignment`, `raypath_color` accepts a bare class array or an object `{"mode":"painter","classes":[...]}`.
Classes have `color` and `match`, optional `combine: "any"` (default) or `"all"`, and the same `visible` / `solo` display switches.
Each match ref uses a zero-based scattering `layer` and a crystal ID `crystal`; that crystal must occur exactly once in the referenced layer.
Refs may carry a simple-filter `type` and its fields, plus `symmetry`; missing `type` matches the whole entry. Field fragment:

```json
"raypath_color": [
  {"color":[1,0,0],"match":[{"layer":0,"crystal":1,"type":"raypath","raypath":[3,5]}]}
]
```

Legacy classes may overlap and have no natural layer; population refs are not supported.
An unknown legacy `mode` falls back to `"painter"`, whereas exclusive mode rejects it.

## CLI Raw Float Export (`--format npy`)

`Lumice render --format npy` writes, for every entry in `render`, the **unexposed linear XYZ
accumulator** the 8-bit image is baked from — before the exposure scale, the background, the
annotation layers, the clamp and the sRGB curve — as a float32 `.npy` plus a sidecar `.json`.
It exists for quantitative comparison against a non-Monte-Carlo result: the baked image flattens
the highlights, and a log-domain profile through a parhelion cannot be judged from it. This is
**not** a second rendering pipeline: the array is the same accumulator snapshot the CLI would
have baked into `img_XX.jpg`, read through the same result frame, so what the export reports and
what the image shows are one measurement in two encodings.

The mode of the export is a CLI concern, so it lives in two CLI-side places and nowhere in the
`render[]` entries: the **GUI never reads it**, its `.lmc` documents and its "Export Config
JSON" carry no trace of it, and a config that sets it renders identically under the GUI.

### Files

For renderer `id` = N the CLI writes `img_0N.npy` and `img_0N.json` (the same numbering as the
8-bit images); no `.jpg`/`.png` is written for that renderer. A `raypath_color` composite, if
configured, still goes out as `img_0N_components.jpg` — there is no float composite, it is a
display product, not a measurement.

`img_0N.npy` is numpy format v1.0, `dtype` float32 little-endian, `shape (H, W, 3)`, C order:
`arr[row, col, c]` with row 0 at the top of the image and `c` = X, Y, Z (CIE 1931, the same
tristimulus the image is baked from). `numpy.load` reads it directly; the file is written by
the CLI itself with no library, and its header is the one-line dict `numpy` documents.

`img_0N.json` records the ingredients of every conversion below:

| Field | Meaning |
|-------|---------|
| `normalization` | `"raw"` or `"normalized"` — which of the two scales below the array is in |
| `renderer_id`, `width`, `height`, `total_pixels` | The `render[]` entry and its resolution (`total_pixels = width × height`) |
| `channels`, `dtype` | `"XYZ"`, `"float32"` — restated so the sidecar is self-describing |
| `emitted_energy` | Total spectral energy the light source emitted this run: Σ over batches of (per-ray emission weight × rays). For a discrete spectrum of weights summing to 1 this is the ray count |
| `intensity_factor` | The renderer's `intensity_factor` (2^EV). **Reported, never applied** — see below |
| `axis_solid_angle` | Steradians subtended by one pixel on this renderer's optical axis |
| `anchor_l99_sky` | The scene's relative-mode exposure anchor (P99 sky radiance, Y per steradian); identical for every renderer of a run |
| `ev_mode` | This renderer's `"absolute"` / `"relative"` — decides which scale the baked image used |
| `sim_ray_num` | Rays simulated at the moment the snapshot was taken, from the same frame as the pixels |
| `seed` | The `--seed` value, or `null` when the run was randomly seeded (see "Seed (`--seed`) and Reproducibility" below) |
| `lumice_api_version` | `LUMICE_API_VERSION` of the binary that wrote the file |

### What a pixel value is

Every ray that reaches the lens lands on one pixel and adds its weight — the emission weight
of its spectrum line, attenuated by the Fresnel losses along its path — converted to XYZ
through the unnormalized CIE 1931 colour-matching functions (`kCmfX/Y/Z` in
`src/util/color_data.hpp`), to that pixel. Nothing per steradian, no exposure. Under `"raw"`
the value written is that sum as is:

    raw[p] = Σ_{rays landing on p} w_ray · CMF(λ_ray)

so for a single-wavelength spectrum of weight 1, `raw[p][1]` (the Y channel) is `ȳ(λ)` times
the summed exit weight of the rays that landed on pixel `p`, and `Σ_p raw[p][1] / ȳ(λ)` over the
frame is the energy that reached the lens (compare it with `emitted_energy` to read the landed
fraction). Under `"normalized"` one scalar is applied:

    normalized[p] = raw[p] · kNormScale · total_pixels / emitted_energy         (kNormScale = 0.08)

which is the exposure scale the renderer applies under `ev_mode: "absolute"` at
`intensity_factor = 1`, so `normalized` is the linear input the sRGB stage of the baked image
would see at EV 0. `raw` is the default: it is the physical quantity, and the other is one
multiply away with the sidecar in hand.

Derived quantities, from `raw`:

- **Energy per emitted ray**: `raw[p] / emitted_energy` — the fraction of the source's emission
  that landed on pixel `p`, comparable across runs of different `ray_num`.
- **Radiance per steradian** (on the optical axis): `raw[p] / (emitted_energy · axis_solid_angle)`.
  Off axis, a pixel's own solid angle is `axis_solid_angle` times the projection's relative
  illumination, which the sidecar does not carry — a consumer needing per-pixel solid angles
  computes them from the lens parameters in the config.

### Relation to the 8-bit image

For a renderer with `ev_mode: "absolute"`, the image the CLI writes is, per pixel and per channel,

    srgb8 = floor(255 · OETF(clamp(M · gamut_clip(normalized · intensity_factor) + background)))

i.e. `normalized` times the renderer's `intensity_factor`, gamut-clipped toward the D65 grey of
equal Y, through the XYZ→linear-sRGB matrix with a clamp, plus the `background`, clamped, through
the sRGB transfer curve, truncated to 8 bits — followed by the annotation layers and the `visible`
clip when those are configured. The constants are `kWhitePointD65` / `kXyzToRgb` in
`src/util/color_data.hpp` and the curve in `src/util/color_space.hpp`; the loop is
`RenderConsumer::PostSnapshot` in `src/server/render.cpp`, and
`test/e2e-correctness/test_raw_float_export.py` holds this reconstruction to the CLI's own PNG
at one LSB. Two consequences worth spelling out:

- **`normalized` always uses the absolute-mode scale, whatever the renderer's `ev_mode` is.**
  Under the default `"relative"`, the baked image is anchored to `anchor_l99_sky` instead
  (`scale = intensity_factor · TargetWhiteToLinear(135) / (axis_solid_angle · anchor_l99_sky)`,
  see [`ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.8), and `normalized` and
  the image then differ by a constant gain that is not an error. Read `ev_mode` from the sidecar
  before treating the two as the same scale; set `"ev_mode": "absolute"` on the renderer if you
  want them to be.
- **`intensity_factor` is never baked into the export**, in either mode. It is the image's EV
  knob, and folding it in would make two exports of the same scene at different EVs read as
  different measurements; the sidecar reports it so a consumer can apply it when reproducing the
  image, and only then.

A consumer holding per-raypath energies on its own accounting (one specific raypath, where
the configured filter's P/B/D `symmetry` admits its 6 or 12 equivalents, say) aligns them to the
export through `emitted_energy` and that filter: the export's `raw` is the energy of every ray
the filter admitted, whichever equivalent of the path it followed, deposited where that
equivalent's geometry sends it. The equivalents share one emission budget, so the folding
between "one path" and "all its equivalents" is an accounting against `emitted_energy`, not a
per-pixel factor.

### Selecting the mode

```bash
Lumice render -f config.json -o out --format npy                                 # raw (default)
Lumice render -f config.json -o out --format npy --raw-normalization normalized
```

or, in the config file, as a top-level key beside `crystal` / `filter` / `scene` / `render`:

```json
"raw_export": { "normalization": "normalized" }
```

The flag overrides the config key when both are given. The key is validated whenever it is
present — a value other than `"raw"` / `"normalized"` is an error under every `--format`, not a
silent fall-back to the default — and `--raw-normalization` without `--format npy` is rejected
rather than ignored.

### When the files appear

The CLI materializes its outputs once per second while a run is in progress and once more when
it completes. The 8-bit outputs (`img_0N.jpg`/`.png` under the image formats, and the
`_components.jpg` composite under every format) are written from the first tick — their buffer
exists, black, from the commit; the `.npy` / `.json` pair is written only once the renderer has
produced data, so an early tick of a long run may leave the directory with a composite and no
`.npy` yet. The final write after completion always produces every file, and it is that final
set a consumer should read.

## Seed (`--seed`) and Reproducibility

`--seed <N>` is accepted by the `render` and `analyze` subcommands (rejected by `benchmark`) and
fixes the run's random seed instead of drawing one from the clock. The value used is echoed on the
`Stats:` line and recorded in the `--format npy` sidecar's `seed` field (`null` when the run was
randomly seeded). A seeded run is single-threaded by contract — the worker pool is sized to one —
so the draw order is fixed and two runs of one seed on one machine trace the same rays.

On the host, an explicit RNG reset or reseed restarts both the engine and its distribution
adapters, discarding any saved Gaussian draw. Ordinary fixed-seed Render and analysis runs
therefore replay even after earlier Gaussian sampling on the same thread. Freshly seeded
sequences and uninterrupted streams retain their draw order. Continuing a render still uses
its explicitly derived continuation stream; the default random-seed policy is unchanged.

What the seed buys, precisely: **bit-exact replay — the same seed producing a byte-identical
image — holds only within one platform + one C++ standard library + one ISA level + one trace
backend.** The `std::mt19937` core stream is fully specified by the standard, but the distribution
adapters wrapped over it (`std::normal_distribution`, `std::uniform_real_distribution`) specify
only the output *law*, not the algorithm, and every standard library fills that freedom
differently — libc++, libstdc++ and MSVC draw different sequences from the same core. The GPU
backends run their own device-side generators, unrelated to the CPU route, and the ISA level can
change floating-point rounding along the trace path. Across any of those axes, the same seed
yields **statistically equivalent** results — images agreeing to within Monte Carlo noise and
converging to the same halos — which is the semantics a Monte Carlo renderer promises. It does
not promise a cross-platform bit-identical image. To identify a run after the fact, capture its
`Stats:` line (or the npy sidecar).

## Related Documentation

- [README](../README.md): User documentation
- [System Architecture](architecture.md): System architecture documentation
- [Example Configuration File](../examples/config_example.json): Example configuration file
