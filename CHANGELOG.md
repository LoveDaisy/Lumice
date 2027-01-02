# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

Entries start at **v4.1.4**. Versions **v4.1.3 and earlier were written by hand at the time**,
before the criteria below existed; their granularity may differ from what follows, and they are
left as they were rather than rewritten to match.

## Maintaining this file

One entry per **user-perceptible** change, phrased as the effect on someone who upgrades — not
as a transcription of the commit or PR title. The conventional-commit prefix is a weak prior,
never the criterion: a `refactor:` that fixes a crash earns an entry, a `feat:` that only adds
an internal helper does not.

**When entries are written**: at release time, in one batch, for the whole span since the
previous tag. This file records changes between tags only — there is no accumulator section for
work merged since the last release, and a PR does not add its own entry when it lands. The
release chore enumerates every PR in the span mechanically (the Sourcing rule below), decides
per PR whether it earns an entry, and writes the version's section in one pass; a section that
grew one PR at a time was measured to end up half-full, which reads as complete and is worse
than empty. The steps are in `CONTRIBUTING.md`, "Release Process".

<details>
<summary>The full rule (what earns an entry, granularity, breaking changes, sourcing)</summary>

### What earns an entry

A change earns an entry if at least one of these is true:

- it changes what appears on screen, in a rendered image, in CLI/GUI output, or in a produced
  file (`.lmc`, exported JSON, an image);
- it changes the shape or behavior of the public C API — the engine capability headers
  `src/include/lumice_*.h`, or the analytic library's `src/include/lumice_analytic*.h` — a
  new function, a changed signature, an ABI-affecting struct change, a semantic change to an
  existing field;
- it changes what a config file (JSON) accepts, means, or defaults to;
- it changes what ships in a release artifact (binary linking, packaging, signing) in a way a
  user could notice — a crash that no longer happens counts, a CI speedup does not;
- it fixes a user-facing bug (crash, wrong pixels, a wrong number reported to the user), even
  if the underlying commit is titled `refactor:` / `build:` / `test:`.

**Excluded by default**: internal refactors with no observable behavior change, test-suite
changes, CI pipeline changes, documentation-only changes, code comments, dependency bumps with
no behavior change, and development/process tooling. The exclusion is a judgement that has to
be *made*, not a gap: when a title does not itself say whether the change crosses one of the
lines above — every title without a `feat`/`fix` prefix, and any ambiguous `feat`/`fix` title —
**read the diff before deciding**.

### Granularity

Default is one PR, one entry. **Merge** several PRs into one entry when they are steps of the
same user-visible change (a feature PR plus its same-cycle follow-up fixes, where the follow-up
has no independent user effect). **Split** one PR into several entries when it bundles
unrelated user-visible changes. The test is the same one as above: does splitting or merging
change what a reader needs to know about one perceptible behavior?

### Grouping by artifact

From [4.7.2] on, a version's entries are grouped under one `###` heading per artifact the
reader meets the change in — `CLI`, `GUI`, `Rendered output (GUI + CLI)` for engine behavior
both shells render, `Engine C API`, `liblumice_analytic`, `Release packages` for what a
download contains — and the change category becomes a bold prefix on each entry
(`**Added:**`, `**Changed:**`, `**Fixed:**`). The category semantics
in the next section are unchanged; only the grouping axis moved: the product now spans GUI,
CLI and library surfaces, and a flat category list made every reader scan past the other
surfaces' entries. A `### ⚠️ Breaking Changes` subsection, when one is earned, sits alongside
the artifact headings and holds the whole of the breaking change. Sections before [4.7.2]
keep the `### Added` / `### Changed` / `### Fixed` layout and are not rewritten.
An artifact section may use `####` sub-headings to delimit a coherent capability block
from its other changes; entries within each block keep their bold category prefixes.

### Which section an entry goes in

`Fixed` is for a change to **what the program does** with the same input: it used to hang,
crash, drop rays, show wrong pixels, report a wrong number, or fall back to a default, and now
it does not. `Changed` is for everything that was already working and is now different or
better — faster, clearer, differently shaped output.

Two boundary forms have each been mis-sorted once during backfill, so they are stated here
rather than re-decided per version:

- **A guard or warning added in the editor, with the engine untouched**, is `Changed`, not
  `Fixed`. The tell is the question *does an unchanged config produce different output?* If a
  change only closes off a way to ask the engine for something useless — nothing the program
  computed was ever wrong, and every pre-existing config still renders byte-identically — it is
  `Changed`, however much the entry's prose talks about what used to go wrong silently. (Worked
  example: PR #169 has the GUI lock the last multi-scattering layer's probability and warn about
  a zero middle layer; its description states the core rendering semantics are unchanged.)
- **A user-visible fault that a redesign incidentally removes** is `Fixed`, and gets its own
  bullet there, even when the redesign itself is an `Added` entry. Keep the two claims
  separate: the feature is what you can now do, the fix is what no longer breaks.

A bullet that bundles several sub-claims across this line should be split — unless the split
would separate parts of one visual change a reader perceives as a single thing, in which case
keep it whole and let the dominant claim pick the section.

One change is described in one section, once. When a change earns a `Breaking Changes` entry,
that entry is the whole of it — do not also narrate it under `Added` or `Changed`. (This is a different question from
the Granularity section's split-by-PR rule above: that one decides how many *entries* one PR
becomes, this one decides which *section* one entry's sub-claims land in.)

### Breaking changes

A change to a default value, to a config-file semantic, or to the C API's ABI or behavior gets
its own `### ⚠️ Breaking Changes` subsection inside that version, and states three things:
what a user saw before, what they see now, and what they need to do about it.

The qualifier is that something a user already has must behave differently: an existing config,
`.lmc`, script, or compiled consumer. A default that only applies to newly created things — a
GUI document started from scratch, a fresh config — breaks nothing, because nothing existing
changes; it is `Changed`. The check is the entry's own third clause: if what a user needs to do
is *nothing*, it does not belong in this subsection.

### Sourcing

`gh release view <tag> --json body` lists a version's PRs but is **not authoritative on its
own** — it has silently missed a merged PR at least once (v4.1.7 omits PR #24). Cross-check
against git:

```bash
git log <prev_tag>..<tag> --first-parent --merges --oneline          # PRs merged via merge commit
git log <prev_tag>..<tag> --first-parent --no-merges --oneline       # squashed PRs and direct commits
git diff <prev_tag>..<tag> -- src/include/ | grep 'API_VERSION'            # C API moved → Breaking candidates
```

The first two commands partition the branch's first-parent commits — one commit per landed
change — and that partition is the completeness check: `git log <prev_tag>..<tag>
--first-parent --oneline` is exactly their union, and a commit in neither list is a landed
change without a row. The first command lists merge commits rather than grepping their
subjects because a merge commit's title is not a key: PR #772 landed as a merge commit titled
with the PR's own title, which `^Merge pull request #` does not match. Map such a commit to
its PR (`gh pr list --state merged --json number,mergeCommit`) before deciding its entry.

The second command is not redundant: dependabot bumps and admin-merged single-commit PRs land
with no merge commit to grep for, and direct-to-main commits appear in no PR list at all.
The third is the mechanical cue that the C API moved: if a version constant moved
(`LUMICE_API_VERSION` in `lumice_api_version.h`, or `LUMICE_ANALYTIC_API_VERSION` in
`lumice_analytic_core.h`), at least one PR in the span changed a C API surface and its entry has to
say what a compiled consumer sees. Whether that entry sits under the artifact's `Added` or under
`Breaking Changes` is decided by the qualifier in "Breaking changes" and by the header diff below,
not by the number having moved: the constants advance on a purely additive change too. (Before the
release is cut, `<tag>` does not exist yet — enumerate against the branch the release is being cut
from: `main` for the default flow, the `release/X.Y.Z` branch for a release-branch cut; see
`CONTRIBUTING.md`, "Releasing from a release branch". E.g. `v4.5.0..main`.)

A PR's own description is not authoritative on whether it breaks the C API. Diff the header
across each version boundary instead, to see *what* moved rather than only that it did:

```bash
git diff <prev_tag> <tag> -- src/include/
```

This is not a belt-and-braces check. Over the v4.1.4–v4.1.14 backfill it surfaced six ABI
changes no PR description mentioned — a value inserted mid-enum, a signature that gained a
parameter, three structs that grew fields, and an identifier whose meaning was replaced — one of
them in a PR that called itself "backward compatible", which was true of the JSON config layer
it was thinking of and false of the C struct beside it.

</details>

## [5.3.0] - 2027-01-02

### ⚠️ Breaking Changes

- **JSON ray counts now require a positive integer or `"infinite"`** (#943).
  `scene.ray_num` previously accepted numeric values through integer conversion;
  zero, negative values (including `-1`) and floating-point literals now fail
  validation. Replace them with a positive integer literal, or use `"infinite"`
  for continuous simulation. This applies to JSON scene loading through the CLI
  and engine C API.

### GUI

- **Added: on-demand MC Path Preview for selected Lamp paths** (#949, #951, #952,
  #963). Select a frozen single-crystal AnalysisList row to sample that path on
  the CPU and display its 256×128 sky heatmap independently of the original
  **MC Image**. The sample covers Whole Sky even after Point discovery. **Fixed**
  brightness uses the path's full-distance reference for comparing slices;
  **Auto** stretches each slice. This is an independent first-layer sample,
  not a full decomposition of Render; cancellation, memory limits and unavailable
  estimates are reported explicitly.

- **Added: Lamp Distance Profile with linked sky brushing** (#950, #952, #953,
  #963, #966). The Inspector plots contribution per meter against observer
  distance, with adaptive linear/log bins and a path-percentage scale. Drag to
  create, move or resize a distance interval, type its bounds, invert it or reset
  to all distances. The reference curve and axes remain independent of the brush,
  while the selected slice updates the sky preview. Selection fill and endpoint
  handles distinguish the interval from the contribution curve.

- **Added: 3D Spatial Density for contributing Lamp crystals** (#971, #973, #976).
  **Side**, **Top**, **3D** and **Eye** views show accumulated sampled energy in
  space. Side/Top box brushing intersects the distance selection and updates the
  sky and profile; the box persists across view changes. Eye follows the main sky
  projection, and 3D orbit gestures follow the crystal viewer's direction. These
  are projections of retained samples, not a complete volume reconstruction.

- **Added: inspect one real Lamp sample in 3D Crystal & Raypath** (#972). Click a
  density spot, choose **Pick Strongest** or step through **Next Sample** to see
  the saved crystal mesh, pose and literal face sequence in the bottom-right pane.
  A linked **S → X → O** overlay connects source, crystal location and observer
  in the spatial view. The crystal drawing uses an illustrative scale; it is a
  saved event, not a mean pose or a finite-size source-to-observer optical path.

- **Changed: clearer Lamp Inspector layout and analysis status** (#958, #967,
  #975, #976). Sun and Lamp Inspectors share a 1100×740 initial window size; Lamp
  starts with a 40/60 profile-to-bottom-pane split and retains its own adjusted
  dividers. Concise Outline legends and a calm **Outline (partial)** label keep
  sampled geometry visible, with diagnostics in Text Information. Discovery,
  path queries, MC sampling and the original Render report their states separately.

- **Changed: Lamp geometry controls reach kilometer scales** (#959, #968).
  Distance and Range slider tracks span 0–2000 m with finer control near zero;
  exact numeric input can exceed the track. **Fit** reframes the scene without
  changing physical values. Meter labels and local beam sketches distinguish
  angular guides from a physical light cutoff, including clipping by layer and
  range bounds.

- **Fixed: AnalysisList rows stay in place while status text changes** (#958).
  Asynchronous messages live below a fixed table viewport, so clicking a path no
  longer moves the row or changes the scrollable area under the pointer.

- **Fixed: Lamp inspection survives repeated Analyze runs and ROI edits** (#960,
  #965). The open Inspector retains its layout and frozen result while discovery
  reruns, then follows the same physical path when a completed compatible result
  contains it. Interrupted or missing results are identified explicitly. Point
  region edits preserve the Whole Sky inspection and no longer interrupt an
  ongoing ROI drag.

- **Fixed: fully Random Lamp orientations no longer masquerade as fixed-tilt
  outlines** (#964). Full latitude spread is recognized consistently, and Lamp
  inspection avoids an unrelated Sun path trace. Unsupported three-angle
  outlines are explained while sampled sky and distance inspection remain
  available for a captured row.

- **Fixed: GUI startup no longer truncates an existing log file** (#962).
  File logging starts disabled and opens in append mode only when **File** is
  enabled in the Log panel. It follows the active user-configuration directory,
  uses an isolated temporary destination when needed, and displays the log path
  or an opening/write failure in the panel.

### CLI

- **Added: `render --rays <N>` overrides the scene's ray budget for one run**
  (#969). Positive integers accept decimal K/M/G suffixes such as `50K` or `5M`;
  the override also makes an infinite scene finite without editing its JSON.

- **Fixed: invalid configurations report the field and reason** (#943).
  Render, Analyze and Benchmark report syntax or field diagnostics alongside
  named engine errors and numeric codes, instead of an unexplained load failure.
  Benchmark also propagates failed warm-up or measurement passes as a failing
  exit status.

### Engine C API

- **Added: scene-backed spatial Lamp queries in `lumice_query.h`** (#947, #951,
  #972). `LUMICE_SelectedLampRun` captures a selected physical path from a frozen
  scene; `LUMICE_LampQueryRun` reduces it into distance bins, sky cells and
  spatial selections without retracing optics. `LUMICE_LampPointStream*` pages
  retained events, and `LUMICE_SelectedLampInspectEvent` returns their saved
  mesh, pose, body contacts and directions. Queries support cooperative
  cancellation, explicit incomplete/coverage states and distance-support and
  positive-energy quantile summaries. Sky grids accept up to 32768 cells.
  `LUMICE_API_VERSION` advances from 508 to 511; existing API-508 structures and
  signatures are unchanged. The new query structures grew during development,
  so consumers built against intermediate API 509/510 query layouts must rebuild.
  `LUMICE_ANALYTIC_API_VERSION` remains 8.

### liblumice_analytic

- **Fixed: collapsed-path continuation bounds memory and evaluation work** (#964).
  Resource exhaustion preserves available fragments and reports truncated
  coverage rather than exhausting storage or presenting an empty completed
  result. Single-face entry areas near grazing incidence are also computed
  stably, avoiding spurious corridor-boundary changes in roll-invariant fibers.

### Release packages

- **Added: runnable examples and `QUICKSTART.md` in every platform archive**
  (#969). The bundled `examples/` includes a small starter scene, a 22° halo,
  sun dogs and a two-layer 44° parhelia recipe. The general example removes
  unused filters so it can be loaded directly.

### Documentation

- **Changed: the user manual starts from prebuilt packages and explains the
  parameters** (#939, #940, #941, #945, #970). English and Chinese getting-started,
  configuration and recipe guidance is corrected and reorganized, with a new
  **Understanding Parameters** chapter covering crystal orientation, scattering,
  sampling, projections, exposure and Lamp geometry. Recipe 3 uses the verified
  two-layer 44° parhelia example.

- **Changed: Chapter 06 walks through current Sun and Lamp analysis** (#974,
  #977). The walkthrough connects discovery, Outline, MC preview, distance
  brushing, spatial selection and real-sample inspection. Refreshed screenshots
  and rendered figures across the manual show the current controls and examples.

## [5.2.3] - 2026-12-29

### ⚠️ Breaking Changes

- **Literal raypaths now share a 64-hit capacity, with larger scene C API structures**
  (#887). Physical filters and Colors support full paths up to 64 faces instead of
  truncating CPU filter matching at 15 or limiting public scene arrays to 32.
  `LUMICE_MAX_CONFIG_RAYPATH_LEN` increases from 32 to 64, growing `LUMICE_FilterParam`
  from 184 to 312 bytes, `LUMICE_ColorPredicate` from 172 to 300 bytes, and
  `LUMICE_ColorClass` from 5788 to 9884 bytes. Recompile scene API consumers and update
  bindings that encode these layouts before using the new engine. JSON raypath filters
  longer than 64 faces are now rejected; shorten any such filters. `LUMICE_API_VERSION`
  advances from 505 to 508 across this release; `LUMICE_ANALYTIC_API_VERSION` remains 8.

### GUI

- **Added: discover Lamp paths from a frozen scene** (#898). **Run → Analyze → Run
  Analyze** now supports Lamp sources with Whole sky or Point targeting, path search,
  physical P/B/D grouping, CSV export and applicable Exclude actions while retaining the
  Render picture. Results preserve the submitted Lamp, crystal, filter and region
  settings, so subsequent edits do not reinterpret old rows. This is a separate CPU
  single-scattering discovery run over the first layer, not an energy decomposition of
  the retained image; missing direct paths and low-sample artifacts remain possible.

- **Added: read-only Lamp Outline on the Analyze sky canvas** (#914, #925). Selecting
  a frozen single-crystal Lamp row shows finite-distance geometric outlines for
  supported one- or two-angle paths, including Plate, Column, Parry and Lowitz. Hover
  segments for observer-distance endpoints in meters; curves are clipped to the frozen
  crystal layer and range. **Layers → Eye-adjacent Arcs** adds an independent, default-off
  near-eye reference when the layer contains the observer. These overlays use an ideal
  point source and nominal crystal at n = 1.31, ignoring finite source radius, orientation
  broadening and beam cone. They do not measure brightness or extinction, and the sampled
  search can miss features or omit distances beyond 1000 lamp distances. See
  [Lamp Outline](https://github.com/LoveDaisy/Lumice/blob/v5.2.3/doc/gui/path-inspector.md#outline-of-a-path-under-a-lamp).

- **Added: Sun Entry Grazing and Exit Grazing overlays** (#905, #907, #916). Separate,
  default-off toggles in Analyze Layers and Inspector Overlays show optical limits for
  eligible Column/Lowitz paths with two free reference angles. They are read-only,
  ignore finite aperture and add no picks, profiles or flux; coincident parallel-slab
  limits appear under Entry only. Legends distinguish pending, stopped, incomplete and
  sampled results. See
  [Sun grazing overlays](https://github.com/LoveDaisy/Lumice/blob/v5.2.3/doc/gui/path-inspector.md#sun-entry-grazing-and-exit-grazing).

- **Changed: Sky blur readouts explain their linear approximation** (#917). The
  Inspector labels the values as local first-order tangent-plane sensitivity rather
  than a physical full-sky width, and explains when the perpendicular blur exceeds
  the 30° display bound and its envelope is hidden.

- **Changed: both Lamp editors explain unlimited reach without extinction** (#900).
  The main panel and Lamp Scene warn when distant crystals may produce sparse, bright
  contributions, with guidance on Range, Extinction, height bounds and beam direction.
  The notice keeps the scene settings intact and explains that those remedies change
  the physical scene.

- **Fixed: Lamp coordinate typing preserves successive digits** (#895). Main-panel
  and Lamp Scene numeric drafts survive coordinate conversion and rounded model
  feedback; Enter or focus loss no longer replays a stale draft over a newer value.

- **Fixed: View controls share consistent numeric editing in Render and Analyze**
  (#896). FOV, elevation, azimuth, roll and Globe back fade use the same editing bounds
  and applicability as camera gestures. Typing, Escape and external value updates
  preserve the correct draft, and simply drawing a bounded control no longer clamps
  an imported value back into the document. Manual elevation/azimuth edits release
  Look At follow; FOV and roll edits retain it.

- **Fixed: Analyze stays busy until its final table has settled** (#898, #902). Run,
  Continue and document replacement remain unavailable until the matching run drains
  and its final result is read. Stop remains asynchronous and retains its final partial
  table. Completed, stopped, failed and interrupted states are reported consistently
  in the workspace and CSV, including when no result arrived.

- **Fixed: old preview pixels cannot become valid for a new scene epoch** (#894).
  Snapshot validity now belongs to the scene that produced the pixels, and concurrent
  scene replacement waits before reusing consumers still assembling an older snapshot.

### CLI

- **Changed: the bundled street-lamp example includes atmospheric extinction** (#900).
  `examples/street_lamp_halo.json` now uses 1 /km instead of zero extinction with
  unlimited range, reducing distant bright contributions in that example scene.

### Rendered output (GUI + CLI)

- **Changed: faster Sun tracing in the default CPU pool on Apple Silicon** (#889,
  #890). The ordered hit loop avoids unnecessary child-buffer work while preserving
  event order and fixed-seed replay, including physical filters, adaptive allocation
  and multiple scattering. The batch loop also skips inactive and outgoing children
  before intersecting the remaining rays.

- **Fixed: direct Lamp energy is retained across filters, hit budgets and crystal
  mixtures** (#897, #913, #926). Supported parallel-face transmission and equal-height
  contributions now survive face-only raypath/entry-exit filters, Boolean combinations
  and exclusions at legal hit budgets up to 64. Integration is decided independently
  for each mixture entry with its allocation correction, so an unsupported or zero-share
  sibling no longer disables it. Fixed prism and pyramid shapes include Parry columns,
  random orientations and equal-wedge pyramid face pairs. CPU, Metal and CUDA accumulate
  these contributions into the image and exposure anchor; corrected energy can change
  auto-exposure. Eligibility remains restricted to one configured layer, one view and
  supported omnidirectional point or small ball sources; see
  [Lamp sampling conditions](https://github.com/LoveDaisy/Lumice/blob/v5.2.3/doc/configuration.md).

- **Fixed: rare Lamp mixture entries no longer disappear through repeated rounding**
  (#913). Fractional root shares carry across batches and CPU workers within each run
  and wavelength, preserving small populations under adaptive and proportional allocation.

- **Fixed: CPU renders with many long paths no longer exhaust path storage** (#888).
  Long paths remain intact as rays branch, eliminating overflow-slot exhaustion
  that could abort even a default-size thin-plate
  dispatch at `max_hits=64`.

- **Fixed: two-layer CPU Sun runs at `max_hits=1` retain their last continuation ray**
  (#924). Continuation storage now reserves its insertion sentinel slot instead of
  silently dropping the final ray passed to the next layer.

- **Fixed: CUDA Lamp placement avoids invalid-address failures on affected GPUs**
  (#893). The placement helper preserves kernel-parameter address provenance with
  affected CUDA compiler builds.

- **Fixed: reused CUDA sessions grow continuation storage for larger hit budgets**
  (#921). Increasing `max_hits` with the same root count no longer reuses undersized
  buffers; terminal layers also avoid growing continuation storage they do not use.

- **Fixed: resetting an explicit seed also clears cached Gaussian draws** (#920).
  Repeating a seeded run after an odd number of normal samples now replays the same
  random stream instead of consuming a cached value from the previous run.

### Engine C API

- **Added: controlled Sun entry/exit grazing queries** (#905, #907).
  `LUMICE_AnalyzeTraceGrazingBoundariesControlled` returns reference contours through
  the existing boundary readers, with appended entry/exit grazing kinds. These are
  one-sided optical limits without finite-aperture, ray-profile or flux claims.

- **Added: finite-distance Lamp Outline queries and frozen line readers** (#914).
  `LUMICE_AnalyzeLampDefaults`, `LUMICE_AnalyzeTraceLampOutlineControlled`,
  `LUMICE_AnalyzeGetLampOutline` and `LUMICE_AnalyzeGetLampLine` expose sampled fold,
  aperture-wall, internal-TIR, grazing and corner geometry with observer distances
  relative to the Lamp distance. Supported manifolds require a free azimuth and at
  most one other full-circle angle; paths need at least two faces. Beam, source-radius,
  range and layer clipping are left to callers, and coverage is not a completeness
  proof. See
  [finite-distance Lamp outline](https://github.com/LoveDaisy/Lumice/blob/v5.2.3/doc/raypath/lamp-outline.md).

## [5.2.2] - 2026-12-25

### GUI

- **Changed: Windows hybrid-GPU laptops prefer the discrete GPU** (#873). `LumiceGUI.exe`
  now exports `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` so NVIDIA
  Optimus and AMD PowerXpress drivers select the high-performance discrete GPU by default
  instead of the integrated adapter.

- **Changed: XYZ preview texture strips upload as RGBA16F with explicit unpack state**
  (#873). Both live and reopened preview frames now upload strip-by-strip into
  `GL_RGBA16F` textures (expanding RGB float16 values to RGBA with alpha `1.0` per strip
  while keeping CPU mirrors and `.lmc` files in RGB) and reset OpenGL unpack parameters
  (`GL_UNPACK_ALIGNMENT`, `GL_UNPACK_ROW_LENGTH`, `GL_UNPACK_SKIP_ROWS`,
  `GL_UNPACK_SKIP_PIXELS`, `GL_UNPACK_SWAP_BYTES`) before each upload.

### Rendered output (GUI + CLI)

- **Changed: faster filtered Sun rendering across CPU, Metal and CUDA** (#885).
  Generalizes Full-Face Sun Entry sampling to filtered Sun populations (including
  continuation layers) whose filter rules admit a strict subset of physical crystal faces.
  All three backends sample only the conservatively admitted face triangles weighted by
  projected incident area, avoiding wasted rays without pruning valid paths. Unfiltered
  populations, Lamp sources, externally supplied entry roots, and conservative or
  impossible filter cases (including literal paths longer than 15 hits) retain the
  original projected sampler; fixed-count seeded CPU controls stay bit-identical. In
  paired warm 2 s measurements (Apple M2 Max for CPU/Metal; RTX 5090 D, CUDA 12.9) across
  four filtered Sun fixtures (`literal`, `side-only` thin plate, `basal-only` column, and
  `two-layer` side/basal), full-domain linear XYZ RMS error fell to 0.227–0.690× on the
  default CPU pool (0.181–0.672× on seeded legacy CPU, 0.183–0.668× on the explicit CPU
  backend), 0.314–0.836× on Metal, and 0.402–0.802× on CUDA (all 95% paired-bootstrap
  upper bounds below 1.0 in linear XYZ); see
  [Filtered Sun entry sampling](https://github.com/LoveDaisy/Lumice/blob/v5.2.2/doc/geometry/full-face-sun-entry.md).

- **Changed: CPU tracing skips segment-history copies when no reader needs them** (#872).
  CPU worker batches and the explicit CPU backend now track saturated segment counts
  instead of copying full ray records into a per-batch history buffer when no synchronous
  full-buffer test observer is attached. Active tracing, filter matching, continuation,
  and emitted accounting are unchanged.

- **Fixed: sparse auto-exposure no longer jumps across the N=100/101 bin boundary**
  (#884). The shared P99 quantile estimator (`NthElementP99`, used by the auto-EV sky
  anchor, `LUMICE_ComputeP99Y`, and participating composite color-layer anchors) now uses
  Hyndman–Fan type-7 linear interpolation at `(N − 1) × 0.99` in double precision instead
  of integer-rank `floor(N × 0.99)`. Previously, crossing from 100 to 101 positive coarse
  bins switched abruptly from the maximum to the second-highest bin (for example, a
  0.2141 EV jump on a 1.16 vs 1.0 peak becomes about 0.0023 EV across N=99–101). Across
  28 captured reference and stress populations, exposure shifts ranged from +0.000003 EV
  (10M-ray `halo_22`) to +0.277799 EV (49-bin sparse compact plate); see
  [Interpolated P99](https://github.com/LoveDaisy/Lumice/blob/v5.2.2/doc/rendering/ev-pipeline-architecture.md#interpolated-p99).
  `LUMICE_API_VERSION` remains 505 and `LUMICE_ANALYTIC_API_VERSION` remains 8, with no
  ABI, signature, or `.lmc` format changes.

- **Fixed: fresh processes in random-seed mode no longer repeat the same default seed
  sequence** (#882). When `seed` is `0` (default random mode), each process now
  initializes its atomic simulator seed counter once from `std::random_device` (with a
  safe fallback if unavailable) mixed with wall clock, monotonic clock, and thread ID
  entropy, skipping `0` on wrap-around so GPU device generation stays enabled. Explicit
  nonzero seeds remain deterministic as before.

## [5.2.1] - 2026-12-23

### GUI

- **Added: switch Lamp position coordinates inline in both editors** (#852). Use the new
  **Position** (**Ground** / **Eye**) control beside **Sun / Lamp** in the main panel and
  under **Lamp & observer** in **Lamp Scene (3D)** to edit either horizontal distance and
  lamp height or slant distance and altitude on the same lamp. Switching changes only that
  editor's fields without editing the project or interrupting live sampling, and each editor
  remembers its choice independently for the session. **Settings** now labels the preferences
  **Lamp main panel startup coordinates** and **Lamp Scene startup coordinates**; saving
  Settings updates defaults for the next launch without overriding the live editors.

- **Fixed: fixed crystal angles in Lamp scenes now run and export from the GUI** (#854).
  Previously, numeric crystal angles with zero spread were sent as zero-spread Gaussians
  and rejected by Lamp pose validation, blocking strictly horizontal columns and other
  fixed-angle lamps after import or edit. The GUI now commits and exports them as exact
  point masses (`no_random`).

- **Fixed: importing a Sun Config JSON without `diameter` matches the CLI point source**
  (#848). Omitting `light_source.diameter` in a physical Config JSON now imports into the
  GUI as `0°` (a point source), matching the CLI instead of filling in `0.5°`. New GUI
  scenes and older `.lmc` projects without a diameter still default to `0.5°`; set
  `"diameter": 0.5` in JSON when you want a solar disc.

- **Fixed: importing a Config JSON with a fixed `ray_color` tint now warns under both
  Screen and Print** (#848). Previously, the notice appeared only under Print and stated
  that switching to Screen would apply the tint. Importing any fixed `render[0].ray_color`
  tint (first component ≥ 0) now reports that both GUI preview and Config JSON export
  ignore it (export writes `[-1, -1, -1]`) while the `.lmc` project preserves the stored
  value, and directs users to run the original JSON in the CLI with `tone="screen"`.

### Rendered output (GUI + CLI)

- **Changed: ordinary Lamp scenes trace faster on CPU** (#845). Un-beamed, uniform-azimuth
  Lamp scenes now use guarded native double-precision pose arithmetic with automatic fallback
  to the compensated solver near sensitive boundaries. In Mac arm64 plate tests at equal ray
  counts, point and spherical lamps ran about 1.8× faster with matching results.

- **Changed: faint arcs look cleaner with no Lamp filter on CUDA and CPU** (#844, #846).
  Expanding on Metal's 5.2.0 update, CUDA now samples wavelengths by realized XYZ spectral
  mass for each unfiltered lamp population under any standard illuminant (including mixtures
  with filtered populations), and CPU does the same for single-layer, single-entry unfiltered
  D65 lamps. Tests on RTX 5090 D (CUDA) and Mac arm64 (CPU) showed less noise outside the
  lamp disc and in faint arcs at comparable render times; short previews can still show noise
  in very dark areas or near the lamp center.

- **Changed: smoother ordinary D65 Lamp previews at equal render times on Metal, CUDA and
  CPU** (#849, #859, #860). For eligible unfiltered single-layer, single-entry D65
  regular-prism lamps (under both `adaptive` — the GUI default — and `proportional`
  allocation), Lumice now samples one weighted exit per incident ray instead of placing all
  exits. This traces more incident rays in the same time, smoothing faint arcs and lower
  wings on Metal and CUDA (plates and columns, with Metal compiling the optional pipeline
  lazily on first use) and on CPU (horizontal columns of height 0.5–2 with 0.5–2° Gaussian
  tilt and full-turn free azimuth and roll; CPU plates keep full exits). A fixed ray budget
  finishes sooner but can show more grain and dark pixels; increase the ray count to spend
  the saved time on quality. Filters, color grouping, capture and analysis keep full exits;
  see the
  [lamp configuration reference](https://github.com/LoveDaisy/Lumice/blob/v5.2.1/doc/configuration.md#finite-distance-lamp-type-lamp).

- **Fixed: exact two-face parallel transmission in Lamp scenes across CPU, CUDA and Metal**
  (#853, #855, #859). Straight-through paths between opposite parallel faces (`12`, `21`,
  `36`, `47`, `58`, `63`, `74`, `85`) could previously be missed or carry extreme weights.
  For eligible single-layer, single-entry regular hexagonal prisms at any finite nonzero
  height (under both `adaptive` and `proportional` allocation, omnidirectional point or
  spherical lamps with radius up to 10% of distance evaluated on round-trip decimal
  boundaries, with exact horizon handling), all three backends now integrate two-face
  transmission directly along the emitter-to-eye segment — handling tall-prism basal overlap
  cones and folded polar latitude — and accumulate direct projections in double precision
  across batches and GPU readbacks, including batches that produce no traced ray segments.

- **Fixed: equal-height point lamps through strictly horizontal columns across CPU, CUDA
  and Metal** (#854, #859). Resolves the equal-height point-lamp sampling degeneracy for
  strictly horizontal regular hexagonal columns (zenith 90° with zero spread, uniform
  full-turn azimuth and roll, omnidirectional point lamp at altitude 0° and radius 0, under
  both `adaptive` and `proportional` allocation) at any valid prism height. All three
  backends now integrate external basal reflections (`1`, `2`) from 1+ hits and `121`, `212`,
  and all twelve side-base-opposite-side reflections (such as `316`) from 3+ hits.
  Higher-order paths still use the ordinary estimator.

- **Fixed: GPU adaptive allocation tallying for extreme Lamp placement weights** (#859).
  Metal and CUDA now accumulate single-entry adaptive placement moments in power-of-two
  bands and clear CUDA lamp slots across dispatches, preventing extreme weights from
  underflowing, overflowing, or causing subsequent batches to drop out.

### CLI

- **Fixed: spurious `ray_color` tint warnings for noncanonical natural-color triples**
  (#848). Commit-time warnings for `tone="print"` and `display_mode="channel_br"` now use
  the same first-channel negative test as the renderer (`ray_color[0] < 0`), so triples
  such as `[-0.5, 0, 1]` no longer trigger false fixed-tint warnings.

### Engine C API

- **Added: shared lens ID macros in `lumice_base.h` and Sun/tint defaults in
  `lumice_scene.h`** (#848, #850). `LUMICE_LENS_TYPE_*` moved from `lumice_scene.h` to
  `lumice_base.h` with unchanged values (`0`–`10`) so `lumice_render.h` and `lumice_base.h`
  consumers can reference stable lens IDs without including `lumice_scene.h`, and
  `LUMICE_LensType` enumerators alias those macros; see
  [Lens IDs and view validation](https://github.com/LoveDaisy/Lumice/blob/v5.2.1/doc/interfaces/c_api.md#lens-ids-and-view-validation).
  `lumice_scene.h` adds `LUMICE_DEFAULT_SUN_DIAMETER_DEG`, `LUMICE_RAY_COLOR_NATURAL` and
  `LUMICE_RAY_COLOR_IS_NATURAL`. `LUMICE_API_VERSION` remains 505 and
  `LUMICE_ANALYTIC_API_VERSION` remains 8, with no ABI or signature changes.

## [5.2.0] - 2026-12-21

### ⚠️ Breaking Changes

- **Lumice 5.1.0 cannot open projects saved as v9–v11** (#823, #825, #828, #834).
  5.1.0 wrote `.lmc` v8 and reads v1–v8. 5.2.0 reads v1–v11 and chooses the save format
  from the contents, using the first matching rule below. **Keep the original and use Save As**
  if you may need to go back. Even in v8, 5.1.0 ignores the new circle groups and stroke widths.
  - **v11** preserves legacy multi-match color classes and their blend mode, even with filter
    switches. Previously these classes were lost on project save.
  - **v10** preserves disabled filter rows, Solo or a pending selection to restore, including
    in projects that also use exclusive Colors.
  - **v9** stores exclusive Colors and population IDs, even with an empty rule list.
  - **v8** is still used for all other projects.

- **Recompile engine clients that use renderer settings** (#834). Engine API 505 adds pixel
  widths, circle centers and drawing options to `LUMICE_GridLine` (24 → 36 bytes). Its arrays
  and new horizon and overlay settings grow `LUMICE_RenderParam` from 6,460 to 9,560 bytes.
  Rebuild against the new headers and update any bindings that mirror these layouts before
  passing either structure to the new library. Zero-initialize the new fields for legacy defaults.

### GUI

- **Added: color a crystal population and highlight individual paths within it** (#828, #829).
  Choose **Halo color** beside Weight in Edit Entry, then open **Colors** and add a rule.
  For example, give a population a red base and its `3-5` path a yellow highlight. The two
  panes show the populations, rules and active P/B/D symmetries alongside the selected
  item's controls. Use a preset or **Custom…**, or **Assign colors** to fill only missing
  base colors. **Copy filter** makes an independent rule from supported active conditions.

- **Added: compare color assignments against Full Spectrum** (#828). After **Run**, change
  swatches, hide or solo colors, toggle unpainted rays or drag to change Painter stacking
  without retracing. Hiding a color leaves its rays assigned. Run again after changing rules,
  reopening a project or using Analyze to resume live recoloring. Existing multi-match
  classes keep their own editor.

- **Fixed: Run no longer clears the reminder to save filter and color edits** (#826, #828).
  New, Open and Quit check against the saved project even after a run or a display-only
  color edit. Cancelling a save or failing to write keeps the document open. If a color rule
  refers to a deleted population, repair or remove the rule before saving.

- **Fixed: switching projects or reverting edits no longer leaves stale colors in the
  preview** (#828). Frames from the previous document can no longer replace the new picture.

- **Added: switch filter rows on and off without deleting them** (#825). Toggle a row,
  an equivalent-path cluster or **All**. Alt-click a checkbox to solo a row, then Alt-click
  it again to restore the previous selection. With no active rule, both In and Out pass
  all rays. CLI JSON exports only active rules. Save a project to keep inactive candidates.

- **Fixed: blank filter rows no longer count toward All** (#826). A new row gets its
  checkbox when you fill it in.

- **Fixed: recover the previous filter selection after saving an incomplete Solo row**
  (#826, #827). Lumice omits the draft and reopens with no active filter. **Restore selection**
  brings back the previously checked valid rows, even after **Exclude** in Analyze.

- **Added: pick angular distances from the preview** (#834, #840). Use **Pick** to add a
  circle, paste a list of angles or click a chip to edit it. Sun, Lens Center, Antisolar,
  Anthelion and Subsun each have independent lines and labels. Set opacity and stroke width
  (1.5–12 pixels) for each group, the grid and the horizon, and save personal defaults in
  Settings. Overlay edits leave the simulation running.

- **Fixed: nearby circle angles stay distinguishable** (#840). Chips, labels and pick
  readouts show up to three decimal places. A preset checks only an exact match and warns
  if a custom angle less than 0.01° away would conflict.

### Rendered output (GUI + CLI)

- **Changed: point and spherical lamps trace faster on CPU, Metal and CUDA** (#830, #835).
  Lumice reuses orientation calculations and does less work placing crystals along each
  light path. With plate crystals and unfiltered lamps, all three backends processed
  more incident rays per second once warmed up.

- **Changed: rare filtered Lamp paths fill in faster on CPU, Metal and CUDA** (#831, #832,
  #833). Press **Run** to refresh a saved preview. For paths such as `3-1-5-8-2`, Lumice
  samples the requested path directly, producing more matching rays per second. A fixed
  ray count can take longer. This requires one first-layer population, a fixed regular
  hexagonal prism and one inclusive side-entry path of 2–7 hits. Exclusions, compound
  filters, basal entry and other paths outside the
  [sampling limits](https://github.com/LoveDaisy/Lumice/blob/v5.2.0/doc/configuration.md#finite-distance-lamp-type-lamp)
  retain ordinary sampling.

- **Changed: less grain in filtered Lamp arcs at comparable render times** (#836, #837,
  #839). On all three backends, direct sampling now favors entry heights that can follow
  the selected path and, for standard illuminants, wavelengths that contribute more light.
  Tests with `3-1-5-8-2` and `3-5` showed less noise outside the lamp disc. Short previews
  can still show color noise.

- **Changed: faint arcs can also look cleaner with no Lamp filter on Metal** (#838).
  With standard illuminants, wavelength sampling reduced noise in weak arcs in point and
  spherical lamp tests. The lamp center can still be noisy.

- **Changed: CUDA traces both Sun and Lamp scenes faster** (#842). In Windows tests on
  an RTX 5090 D, the CUDA tracing update increased steady throughput by about 8% for Sun
  and 6–12% for the tested ordinary and filtered lamps. These figures isolate that update
  and exclude startup and file output.

- **Fixed: artificial stripes and dark holes in halos** (#824). Sampling crystal tilts
  now preserves the faint tails of Laplacian distributions and fills the near-pole gap
  that could leave a dark center surrounded by a bright ring.

- **Added: exclusive Colors gives each ray at most one color** (#823). Path rules take
  precedence over population base colors. More specific matches win, with the newest rule
  breaking remaining ties. Unassigned rays retain their natural spectrum by default.
  The colored view shares the full-spectrum exposure.

- **Fixed: Globe views retain color on the back hemisphere** (#823). A batch with only
  back-side hits could lose those rays from the colored image.

- **Fixed: thin and tightly zoomed circles remain continuous** (#834), including near
  0° and 180°.

- **Fixed: fully transparent horizon labels no longer leave marks in Print output** (#834).

### CLI

- **Fixed: `-o` creates missing output directories** (#816), including parent directories,
  with both `Lumice -f` and `Lumice render -f`. An existing file at the requested path
  gives an error before rendering.

- **Added: opt into exclusive assignment in JSON** (#823). Set `raypath_color.assignment`
  to `"exclusive"` and reference scattering entries by `population` ID. The
  [example scene](https://github.com/LoveDaisy/Lumice/blob/v5.2.0/examples/colors_exclusive.json)
  produces a `_components` image alongside the ordinary render. Omitting `assignment`
  retains the previous overlapping rules.

- **Added: reproduce GUI overlay styles from exported JSON** (#834). Grid lines accept
  `width_px` (default 3), angular-distance circles accept `center` and `draw`, and
  `grid.horizon_style` controls the horizon. The old `width` field still has no effect.
  GUI exports set `grid.display_overlay` to blend in display space and show annotations
  even when no rays reach the view. Existing CLI files retain linear-light blending.

### Engine C API

- **Added: exclusive Colors controls and frame data** (#823). The API 503 → 504 step
  was additive. Call `LUMICE_SceneSetExclusiveColors` after adding scattering entries,
  toggle natural light with `LUMICE_SetNaturalVisible` and use
  `LUMICE_FrameGetColorAssignment` to inspect natural XYZ, per-class luminance and tie
  results while the frame is held.

### Release packages

- **Fixed: Windows CPU startup no longer depends on loading `cudart64_12.dll`** (#822).
  The 5.1.0 package could fail before backend selection on older systems. Both engines now
  link the CUDA runtime statically. Extract the complete new ZIP into a fresh directory.
  The Microsoft C++ runtime is still required, and Windows 7 CPU use remains unverified.
  See the [system requirements](https://github.com/LoveDaisy/Lumice/blob/v5.2.0/doc/system-requirements.md).

## [5.1.0] - 2026-12-18

### ⚠️ Breaking Changes

- **Project saves now use `.lmc` v8** (#787). Previously, 5.0.1 wrote v6 files; new saves
  retain both Sun and Lamp edit buffers, including inactive beam/bound values and custom
  spectra. 5.1.0 still opens v1–v7 Sun projects, but older applications reject v8 files.
  Keep an original copy before saving if you need to reopen a project with an older Lumice.

- **Lamp direction predicates inside complex filters are rejected in the active first layer**
  (#805). These terms could previously pass validation despite direction filters being
  unsupported for Lamp. Replace them with supported predicates before running that scene;
  inactive later-layer definitions can remain stored for use with Sun.

### GUI

- **Added: street-lamp scenes can be edited and rendered in the GUI** (#787, #792, #793,
  #794, #795, #796, #797, #802). Choose Sun or Lamp in Scene, or open the supplied
  [street-lamp example](https://github.com/LoveDaisy/Lumice/blob/v5.1.0/examples/street_lamp_halo.json)
  and Run. Edit ground distance and lamp/eye heights, or switch to eye distance and altitude;
  control radius, spectrum, beam,
  crystal height bounds, range and extinction. The non-modal Lamp Scene tool adds draggable
  scene handles, beam presets and Aim at observer, perspective 3D plus exact Side/Top views,
  orbit/pan/zoom and Fit. Its camera does not change the render camera. Heights are above
  ground in the editor; JSON remains eye-relative and exports only the active physical source.
  The GUI uses meters and extinction in /km, exported as /m. See the
  [Scene guide](https://github.com/LoveDaisy/Lumice/blob/v5.1.0/doc/gui/gui-guide.md#scene),
  [lamp configuration reference](https://github.com/LoveDaisy/Lumice/blob/v5.1.0/doc/configuration.md#finite-distance-lamp-type-lamp)
  and [street-lamp recipe](https://github.com/LoveDaisy/Lumice/blob/v5.1.0/doc/user-manual/04-recipes.md).
  Current simulation limits: only the first scattering layer participates, continuation
  probabilities are ignored, and ground is a reference rather than an occluder. Active-layer
  direction filters are unsupported; azimuth must be continuous, with continuous zenith and
  roll also required near overhead/underfoot. Analyze and Path Inspector are unavailable for
  Lamp. Start with Omni if a narrow downward beam removes the refracted path; an equal-height
  point lamp has a known sampling degeneracy, and unfiltered direct-through light can dominate
  the image, so use an explicit raypath filter when isolating a halo.

- **Changed: fresh GUI lamp scenes start with extinction of 1 km⁻¹** (#802), exported as
  0.001 m⁻¹, unless personal defaults override it. Existing projects/imports with omitted
  extinction still mean no attenuation; explicit zero and stored values are retained.

- **Changed: Lamp mode makes inactive scattering controls read-only** (#805). Later layers
  remain visible but dimmed; adding/deleting layers and all Prob. controls are disabled with
  explanations. Switching back to Sun restores editing without deleting layers, probabilities
  or links. Shared first-layer crystals still update their stored siblings.

- **Added: Random-orientation paths have a radial Inspector reference** (#780). The Radial
  I(delta) plot shows single-path Haar-uniform radiance, aperture and effective transmission,
  with optional color comparisons. Scrubbing synchronizes a sky ring, the u-Sphere contour
  and an exact crystal/ray when recoverable. Critical/chromatic rings and point masses retain
  distinct readouts; Back to Radial restores the saved cursor after Fiber inspection.

- **Added: inspect individual Fresnel factors** (#784). Hover a step in the optical table or
  a contact on the current exact ray to preview that interface's factor on the native profile;
  Pin keeps one factor for comparison. Step/face labels disambiguate repeated contacts.
  Aggregate Collapsed Arc and Random Radial profiles do not invent per-step witness curves.

- **Added: TIR Arcs and optional Corridor Walls** (#786). Two-free-axis references such as
  Column and Lowitz show selectable, step-specific critical-angle pieces by default; dotted
  corridor walls are an optional geometry-only layer. A selected TIR piece synchronizes the
  profile, sky, u-Sphere, crystal and optical table, with rho, A, T, 1/|J| and their local-sheet
  contribution under free-angle dq, not summed sky density. Search coverage, piece ends and
  stopped/partial profiles remain explicit; an empty sampled search does not prove absence.

- **Changed: floating tools stay above the Lumice main window** (#803, #806), including
  after dragging them back inside it, without remaining above other applications. Menus and
  blocking dialogs follow their tool. On macOS, tools remain visible and usable when dragged
  across displays with separate Spaces, and return keyboard focus on closing the active tool.

- **Fixed: opening a lamp JSON no longer turns it into a Sun scene** (#787). The GUI retains
  lamp geometry and spectrum; a nonzero imported lamp azimuth is absorbed into the camera and
  crystal world frame so their relative directions remain intact.

- **Fixed: saved Sun custom-spectrum drafts survive preset selection** (#787). A retained
  custom spectrum is no longer lost on save/reopen merely because a preset is active.

- **Fixed: linked crystal/filter entries remain linked after saving and reopening** (#805),
  including across scattering layers. Older inline projects without link metadata keep their
  entries independent rather than merging equal-valued crystals.

- **Fixed: macOS text-input callbacks no longer dereference a destroyed tool window** (#803).
  A system-retained input view can safely answer rectangle queries after its viewport closes.

### CLI

- **Changed: lamp compatibility checks follow the active scattering layer** (#787, #805).
  Unsupported orientations or direction filters in inactive later layers no longer prevent a
  Lamp run; structural/reference validation still covers the whole document. Active-layer
  orientation/filter errors identify their layer and entry. The GUI still refuses direction
  filters its editor cannot represent rather than silently dropping them on import.

### Rendered output (GUI + CLI)

- **Fixed: lamp annotations use the lamp's direction** (#787). Source-relative angular rings
  and markers no longer use the inactive Sun direction when rendering a lamp scene.

### Engine C API

- **Added: boundary tracing, TIR profiles and active-layer queries** (#785, #805).
  `LUMICE_API_VERSION` advances from 501 to 503: `lumice_analyze.h` adds controlled Q² corridor
  boundary tracing, typed trace/piece readers and selected-piece TIR profiles;
  `lumice_scene.h` adds `LUMICE_GetActiveScatteringLayerCount`. Existing symbols, enum values,
  struct layouts and signatures are unchanged, so existing compiled consumers remain
  compatible; consumers using the new functions need the new engine. The analytic library's
  `LUMICE_ANALYTIC_API_VERSION` remains 8.

### Release packages

- **Changed: the Linux x64 GUI directly requires `libX11.so.6`** (#803) for floating-window
  ownership. It is a system dependency, not bundled in the download; install the X11 runtime
  if it is missing. The CLI does not gain this dependency.

## [5.0.1] - 2026-12-11

### ⚠️ Breaking Changes

- **Edit Entry no longer offers Staged mode** (#753). In 5.0.0, users who enabled Staged
  edited a blocking dialog and used OK to commit, or Cancel/Escape/title close to discard.
  Edit Entry is now always non-modal and applies valid edits immediately; closing it does not
  undo them, and the stored Staged preference is ignored. Save a copy before exploratory edits
  if you need to return to the original; do not rely on closing the editor to discard changes.

### CLI

- **Added: lamp light sources in the engine, usable from the CLI only** (#752, #754, #758).
  The simulation core now traces light from a point or finite-radius lamp instead of the Sun:
  single scattering, with an optional conical beam, a bounded crystal medium and extinction.
  It runs on the CPU route and, when selected with `--backend metal` or `--backend cuda`, on
  Metal or CUDA. In JSON, set `scene.light_source.type` to `"lamp"` and supply `altitude`,
  `azimuth`, `distance`, `radius`, `range`, `extinction` and `spectrum`; optional `z_min`,
  `z_max` and `beam` describe the medium and the emission cone. All lengths share one unit.
  This is the engine layer of the feature, not the whole of it: it is single scattering only,
  direction filters and fully frozen orientations are rejected, there is no example
  configuration or manual chapter yet, and the GUI does not support lamps — it has no lamp
  fields, and a lamp document opened in the GUI renders as a Sun at the lamp's altitude. See
  the lamp schema and restrictions in
  [the configuration reference](https://github.com/LoveDaisy/Lumice/blob/v5.0.1/doc/configuration.md#finite-distance-lamp-type-lamp).

### GUI

- **Changed: crystal cards and Edit Entry use a more compact layout** (#760, #762). Render
  cards put Crystal/Axis/Filter summaries beside a larger thumbnail, with Weight below and
  participation, Link, Duplicate and Delete in a separate action rail. Shared entries have
  colored Link cues and dashed sibling outlines. Analyze groups compact cards by layer in a
  scrollable list. Edit Entry moves Compact/Expanded to the header, keeps axis/distribution
  choices visible, and closes through the title bar rather than a bottom action row.

- **Changed: Duplicate selects an independent copy and retains filter drafts** (#756). The
  copy is inserted below its source and becomes the active entry, including when the editor
  is open. Incomplete filter text survives selection, close/reopen and duplication, but only
  valid compiled predicates affect simulation or are saved.

- **Changed: Colors uses a selectable card list with one class editor** (#764). Select a class
  card to edit its color and references below the list; visibility, Alt-click Solo and priority
  actions remain on the card, separate from the selection target.

- **Changed: Custom Spectrum is a non-modal immediate-edit tool** (#765). Wavelength/weight
  edits, adding/removing probes and uniform seeding apply directly while the rest of the GUI
  stays usable. The resizable window has no OK/Cancel transaction, Escape leaves it open, and
  the final probe cannot be removed.

- **Changed: picking tools and Escape have one consistent owner** (#767). Starting Link,
  background-color or angular-distance picking replaces the previous pick. Escape first undoes
  active text, then cancels the top modal, then cancels a pick; it does not close floating tools.
  Cancelling an Analyze point press retains the chosen ROI rather than disabling Point mode.

- **Changed: title bars match the dark workspace** (#768, #769). The native main-window title
  bar adopts dark styling on supported macOS/Windows systems; floating tools distinguish active
  and inactive title bars without tinting menu and table-header backgrounds to match.

- **Changed: card reordering shows the insertion gap** (#769). Drag crystal thumbnails or
  Colors swatches and drop above/below a target using the accent gap line. Clicking still
  selects, dragging the text body does not reorder, and excluded crystal cards dim their
  thumbnail and summary while leaving actions available.

- **Changed: Analyze labels use the crystal cards' #N identities** (#770). Multi-crystal
  layers use captured stable crystal IDs in the table, search, CSV and generated Exclude names;
  single-crystal layers retain bare face notation. CLI/C API path spelling is unchanged.

- **Changed: Run Analyze requires a clean MC picture** (#770). For a new or modified scene,
  use the top-bar Run first, or Revert the edits. A completed, stopped or loaded picture permits
  discovery; changing the ROI does not require another render. Disabled controls explain the
  missing step, and a busy discovery still offers Stop.

- **Changed: collapsed-arc Fiber inspection unifies family and full SO(3) branches** (#773).
  Inspect Fiber now presents native branches in one list, prioritizing Family (Q^2) ahead of
  Off-family SO(3), without a separate domain switch. Both use SO(3) arclength and rho/A/T/1/J/Total
  profiles. If finite discovery finds no selectable branch, the sampled Q^2 section remains
  inspectable with A/T/AT, without inventing a Jacobian. Back to Arc restores the saved node.

- **Changed: large-angle linear blur envelopes are hidden** (#771). Point images and
  perpendicular spreads above 30 degrees no longer draw a misleading curve-normal band;
  Text Information retains the spread and explains when it exceeds the small-angle regime.

- **Fixed: Random orientations select the full 3D Inspector reference** (#771). A fully random
  latitude/roll law no longer falls through to a restricted reference family.

- **Fixed: Inspector caustic curves no longer split at supported transverse crossings** (#750).
  Moving and point-image arms are paired through certified X-junctions, including the Lowitz
  `4-2-8-6` case; simultaneous slab grazing no longer creates a false interior caustic stop.
  Unresolved or degenerate crossings still report their finite-search limits.

- **Fixed: AnalysisList help displays percentage labels literally** (#762). The E %, Cum. %
  and uncertainty explanation no longer treats those percent signs as formatting directives.

- **Fixed: malformed documents are rejected without replacing the current scene** (#763).
  Wrong JSON value types are caught during import, and `.lmc` section bounds are checked before
  allocating or reading their declared sizes, rather than allowing an exception or oversized
  allocation to escape from the loader.

### Engine C API

- **Added: light geometry and Random radial analysis APIs (478 → 501)** (#754, #772).
  `LUMICE_API_VERSION` advances from 478 to 501. `lumice_scene.h` adds orthogonal geometry
  get/set and spectrum-preset operations plus Sun/lamp/beam/medium types; the existing Sun
  setter remains. `lumice_analyze.h` adds a controlled Haar-uniform Random SO(3) radial query
  and frozen reader, with deflection bins, area/transmission, point masses, critical/chromatic
  rings and coverage flags. Existing signatures and struct layouts are unchanged: existing
  compiled consumers retain their ABI; compile and link against the new headers/library to
  use the additions. `LUMICE_ANALYTIC_API_VERSION` remains 8.

### Release packages

- **Changed: archives no longer include unused dependency development files** (#747).
  Packages that ship the install prefix omit GLFW/tl-expected headers, static libraries and
  CMake metadata; the Lumice executables and required runtime payload remain.

## [5.0.0] - 2026-12-08

### ⚠️ Breaking Changes

- **Windows requires an up-to-date Microsoft Visual C++ 2015–2022 Redistributable** (#745).
  An older installed runtime without `MSVCP140_1.dll` or `MSVCP140_2.dll` could run 4.7.8;
  5.0.0 additionally imports these DLLs. Windows reports a missing DLL when loading the engine,
  so neither `Lumice.exe` nor `LumiceGUI.exe` can run. Install the latest x64 redistributable
  [from Microsoft](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist).

- **Legacy `raypath` CLI commands are removed** (#688). In 4.7.8, `raypath survey`, `point`, `probe`
  and `report` provided deterministic path diagnostics; those subcommands now fail rather than
  redirecting to an alias. Use the Analyze workspace and Path Inspector for interactive diagnostics,
  or migrate deterministic integrations to `lumice_analyze.h`. The existing `analyze` command
  remains CPU MC discovery, not a replacement syntax for the retired queries; `render` and
  `benchmark` also remain available. See the
  [CLI quickstart](https://github.com/LoveDaisy/Lumice/blob/v5.0.0/doc/user-manual/03-cli-quickstart.md)
  for the retained options.

- **Engine C API: `LUMICE_API_VERSION` 459 → 478** (#688). The 4.7.8 `lumice_raypath.h` capability,
  including the `LUMICE_PathWorkspace` family, query/result readers, warm-data and cancel-token
  APIs, is removed. There is no compatibility shell: replace those calls with the explicit
  mathematical objects in `lumice_analyze.h` and rebuild consumers against the new headers/library.

- **Equivalent-path expansion changes its C contract** (#737). 4.7.8 callers of
  `LUMICE_ExpandEquivalentRaypathText` passed BASAL/REVERSE flags and read
  `rearrangement`/`reversal` arrays. The function now takes an additional `filter_symmetry`
  argument, COMMUTING/PARALLEL_SUB flags and returns `commuting`, `parallel_sub`, `covered_by_pbd`
  and `overflow`. Rebuild and update the call and JSON reader; do not reuse the old flag values by
  number. Reversal is no longer this API operation.

- **Saved filter presentation no longer requires `.lmc` format 7** (#742). 4.7.8 saved
  grouped rows as objects in v7; new saves use v6 with plain predicate strings and derive chips in
  the editor. Existing v7 documents still open with every predicate preserved, but their former
  collapse/group metadata is intentionally discarded. Keep an original if that presentation metadata
  matters; no conversion is needed to keep the filtering behavior.

### GUI

#### Analyze workspace and Path Inspector

- **Added: an Analyze workspace for discovering and explaining halo paths** (#551, #686). Find which
  paths contribute light to a scene or sky region with MC discovery, then inspect what a literal
  path does with deterministic diagnostics. The workspace brings together the shared scene,
  AnalysisList, a Sky Map on the main picture and one linked Path Inspector. Start with the
  [ray-path analysis manual](https://github.com/LoveDaisy/Lumice/blob/v5.0.0/doc/user-manual/06-raypath-analysis.md);
  the retired intermediate overview/map/pose windows are not separate tools to learn.

- **Added: explicit, scoped discovery beside the scene picture** (#569, #574, #689, #699, #703,
  #716, #730). Switch Render/Analyze without making a second scene; the three-column workspace keeps
  crystals, Sun and view controls on the left and results on the right. Choose Whole sky or Point
  (the initial choice), set the cone radius and finite/until-stopped ray budget in Options, and use
  Run Analyze/Stop. Drag the cone marker or Alt/Option-click to place it; ordinary drag and wheel
  still operate the camera. Document changes retain the workspace choice, not the old measurement
  identity.

- **Added: a captured contribution list with physical grouping and live search** (#670, #675, #733).
  AnalysisList shows path identity, energy share, cumulative share and MC uncertainty, with an
  explicit bounded Other remainder. P/B/D rereads the capture under physical equivalence without
  rerunning discovery. Case-insensitive substring search shows matched/full counts without
  renormalizing the shares; Enter selects and reveals the first match, while typing alone leaves
  selection unchanged. Stale scene/ROI and unsuccessful rereads remain labeled instead of relabeling
  old measurements.

- **Added: preview, inspect, exclude and export from one selection** (#686). Click a single-crystal
  row to preview its path, double-click or press Inspect Path to open the same runtime, and use
  Exclude to write an eligible path into the shared scene filter. Stale scenes, multiple-scattering
  rows and incompatible In filters are refused with a reason. Export CSV writes the captured table,
  not just the live-search matches. Stop cancels Inspector work while retaining selection and
  completed results; idle Clear removes selection.

- **Added: a Sky Map fused into the main picture** (#665, #680, #690, #697, #702, #703).
  Independently toggle MC Image, selected-class Path Density, Arc Curves, local one-sigma Blur Band
  and Dispersion; MC plus Density blends a dim MC reference with the relative-log brightness map.
  Physical P/B/D expands into sky-distinct literal representatives whose brightness is summed with
  conserving multiplicity, not one representative multiplied blindly. Click visible ink for its
  native node, or empty sky for an independent full-dimensional Fiber. ROI rings remain separate,
  stale scenes clear path ink, and screenshots/full-sky exports/Render never inherit diagnostic
  density.

- **Added: one linked Path Inspector with a shared native cursor** (#682, #695, #718, #723). A
  contribution curve sits above side-by-side sky and crystal views, with a collapsible Text
  Information sidebar, three draggable dividers and a bottom query-status bar. The lower-left Sky
  Map shares the main camera/cursor; u-Sphere is one click away. The reference manifold follows the
  captured axis law automatically. Stop/Retry is explicit, queries run off the UI thread, and
  cancelled or replaced requests cannot publish stale answers.

- **Added: an interactive u-Sphere Globe** (#696, #718). Orbit, zoom and reset the crystal-frame
  source-direction sphere to examine feasible boundaries, internal TIR arcs, coarse deflection
  contours, critical points and the selected native trajectory. Front-side trajectory clicks move
  the same Arc/Fiber cursor; back-side physical ink is clipped and a back-side cursor is hollow and
  labeled. Coverage, search-budget and refusal qualifications stay visible: the coarse contour
  display is not a completeness certificate.

- **Added: an exact 3D Crystal & Ray Trace view** (#551, #701, #704). The selected node supplies
  recovered contacts, ray directions and cumulative interface energy, with optional face labels,
  front/back contact and edge styling, and a labeled frame compass. Switch World/Crystal frames and
  orbit/zoom/reset the observation without changing the physical pose. A refused recovery stays
  refused; no approximate replacement ray is drawn.

- **Added: readable physical contribution profiles linked to sky and crystal** (#666, #701, #706,
  #710, #720, #731). Total and individually toggled density, area, transmission and applicable
  geometric factors share a log10 axis with adaptive Fit/Full ranges, explicit divergence labels,
  real zeros and unavailable gaps. Hover previews a node; click/drag locks it. Arc displays follow
  sky azimuth and center closed-loop peaks without changing native pick identity. RGB adds an
  independent blue/red transmission-ratio axis; spectral-event marks connect the profile, exact sky
  position and u-Sphere crossing.

- **Added: continuous native Family, Caustic and Collapsed arcs** (#660, #661, #721, #725, #728,
  #732). Curves retain narrow turns, density-important stretches, resolved stationary/TIR/corridor
  events and transverse crossings instead of showing disconnected fragments or noisy false folds.
  Lowitz tracing covers the full periodic zenith domain. Point-image families are identified as
  points rather than made into fictitious diverging curves; finite search and unresolved intervals
  keep their qualifications.

- **Added: whole-fiber explanations for collapsed arcs** (#664, #705, #707, #708, #709, #717, #719,
  #724). The default profile shows average area × transmission, decomposed into area and effective
  transmission; Weighted density uses the captured orientation law, while Text Information retains
  the separate whole-fiber integral. An open dominant witness supplies a real crystal/ray, and the
  u-Sphere distinguishes open and closed fiber intervals. Inspect Fiber enters the native Family
  fiber (Q²), with Full SO(3) Fiber as an explicit alternative and Back to Arc restoring the saved
  branch/node. Spectral enrichment is requested on demand rather than blocking the initial curve.

- **Added: independent sky-point Fiber inspection** (#722, #726, #727). Empty-sky picks search the
  full-dimensional orientation space across sky-distinct members and automatically focus a
  discovered contribution, rather than inventing a nearby-arc seed. Connected open components retain
  their native profiles and physical event boundaries. Empty results distinguish sampled optical
  infeasibility, deflection range, closed corridor and zero transmission; these are finite-search
  findings, not proofs of whole-sky extinction.

#### Other GUI changes

- **Changed: Edit Entry explains orientation with live 3D Euler portraits** (#736, #743). The 4.7.8
  family-arrow thumbnail is replaced by depth-aware generator geometry driven by the actual axis
  parameters, including a 3D axis triad and a preview of the physical rotation being edited.
  Dragging the observation does not edit those parameters; Reset View restores observation only.
  Card thumbnails and Inspector crystals share stable front/back edge coverage.

- **Changed: equivalent-path editing uses operator-based choices and derived chips** (#737, #742,
  #743). Equivalent offers commuting reflection reorderings and parallel-face substitutions, showing
  which are already covered by the current P/B/D mask, with a shared 64-member overflow refusal.
  Chosen variants remain explicit editable OR rows. Chip clusters are derived from equivalent paths
  with the same complete remaining AND constraints, not persisted collapse groups; typing can split
  or rejoin them. Reverse is a separate shortcut with explicit endpoint-constraint refusals.
  Directional equivalence never promises equal energy or feasibility.

- **Changed: the top toolbar adapts command labels together** (#564, #576). File commands regain
  readable words when space permits and compact coherently to icons at narrower widths; window
  openers and the Render/Analyze switch remain reachable without each control choosing an unrelated
  label tier.

- **Changed: conceptual help and current-state tooltips are separated** (#617, #618). Info icons
  carry longer explanations where the layout has room, while control hovers retain state-specific
  hints and disabled reasons. Long retained tooltips wrap at the UI scale rather than running off
  the window.

- **Fixed: delta/lambda glyph coverage survives UI-scale rebuilds** (#571). GUI text can display
  those characters with the actual font glyphs rather than missing-character boxes.

- **Fixed: teardown waits for the poller and asynchronous stop to finish** (#560). Closing/replacing
  the GUI session no longer races outstanding polling/stop work, and display changes wait until that
  stop has drained.

- **Fixed: crystal preview cache-key arithmetic is defined across builds** (#596). Hashing shape
  parameters no longer relies on signed integer overflow.

- **Fixed: sky overlays retain visible tails at projection boundaries** (#591). CPU overlay
  projection and the preview now agree on the engine lens domain, avoiding premature clipping while
  still breaking ink across real projection seams.

### Rendered output (GUI + CLI)

- **Fixed: extreme off-canvas single-lens projections no longer overflow float-to-integer
  conversion** (#597). Far-out projected rays are converted safely and rejected by the existing
  pixel bounds instead of invoking undefined behavior; ordinary in-domain pixels are unchanged.

### Engine C API

- **Added: `lumice_analyze.h` for deterministic literal-path mathematics** (#662, #668, #675, #680,
  #697, #702, #708, #709, #719, #727, #728). Independent owned results expose path decomposition,
  native Family/Caustic/Fiber curves, per-node physical and spectral profiles, recovered rays, blur
  covariance, critical terrain and axis-law BandSum brightness. Controlled operations support
  cooperative stop; getters borrow frozen storage and pointer-slot destruction clears ownership.
  Collapsed summaries separate average area/effective transmission/integral, and reachability
  reports sampled evidence. Initialize options with their Defaults functions and compile against the
  final layouts, including optional `density_law`; do not reuse intermediate development structs.

- **Added: exact sky-member grouping and operator-equivalent text grouping in `lumice_editor.h`**
  (#636, #697, #727, #737). `LUMICE_GroupRaypathSkyMembers` groups only retained proper rotations
  and preserves integer multiplicity; `LUMICE_FindRaypathSkyMirrors` supplies improper carriers for
  independently owned native mirrored traces, not an energy quotient.
  `LUMICE_GroupEquivalentRaypathTexts` groups by fixed endpoints, length and internal O(3) product,
  not by P/B/D or reversal. Illegal face words are rejected at the expansion boundary.

## [4.7.8] - 2026-12-03

### ⚠️ Breaking Changes

- **Newly saved `.lmc` documents require this version or newer** (#679). Saves now use binary format 7 instead of 6 so older builds reject grouped filter rows rather than silently dropping their predicates. This version still opens older documents. Upgrade every installation that needs to open new saves; keep an older-format original if you must continue using an earlier build.

### GUI

- **Added: the filter editor expands equivalent raypaths into explicit, editable OR rows** (#679). The **Equivalent** button on a path row opens selectable basal-reflection rearrangements and whole-path reversals, skips paths already present in the filter, and inserts the chosen variants below the source while copying its other AND factors. New rows form collapsible groups without changing matching or export semantics. Expansion stops at 64 variants and refuses insertion on overflow; reversal is disabled when unequal endpoints conflict with copied entry/exit constraints. Equivalent means the same halo location or shape, not equal energy; reversal assumes the usual uniform-azimuth/roll ensemble, not arbitrary orientation distributions.
- **Added: the Edit Entry crystal thumbnail shows the orientation family's degrees of freedom** (#657). A large arrow shows azimuth rotation about world vertical; a smaller arrow shows spin about the crystal axis or swing about the Lowitz diagonal where applicable. Plate shares the azimuth circle, Parry has no small arrow, and the portrait follows the actual axis parameters rather than a stale preset label.
- **Fixed: Edit Entry keeps its columns, preset chips and button labels readable at enlarged UI scales** (#656). Expanded columns now scale with the window instead of leaving excess right-side whitespace, Compact chip spacing fits the available width so Custom is not clipped, and small-button text retains its descenders.
- **Fixed: View Reset clears the Look At target as well as its Lock** (#676). Resetting after Zenith or another target restores the current lens's default FOV, azimuth, elevation and roll without retaining follow intent. The target menu now offers **None**, which clears the target without moving the camera; Lock stays disabled until a target is selected.
- **Fixed: right-drag cannot secretly change roll under Globe** (#650). The gesture now obeys the Roll slider's disabled state, including full-sky lenses, so switching back to a roll-using lens no longer reveals a stored rotation made while Globe appeared flat. Globe's left-drag orbit and zoom are unchanged.

### Engine C API

- **Added: `LUMICE_API_VERSION` 458 → 459 — `LUMICE_ExpandEquivalentRaypathText`** (#679). The editor capability exposes explicit basal-reflection rearrangements and whole-path reversals as deterministic JSON categories, with a shared 64-member limit and an explicit overflow flag rather than a silently complete-looking prefix. Expansion is independent of P/B/D matching and does not filter feasibility or energy. Existing symbols and struct layouts are unchanged.

## [4.7.7] - 2026-11-24

### GUI

- **Added: `Export Diagnostics...` writes one JSON report of the machine, the document and this session's upload history** (#632). The file to send when reporting a display problem, instead of collecting screenshots and logs. It holds three parts: the environment at export time (OS, CPU, physical memory, the app version and engine ISA level, the OpenGL context's own vendor/renderer/version, and the simulation route the run actually took, including a mid-run GPU→CPU fallback), the current document by anonymous number with its live/reopen provenance and what is on screen, and every preview-texture upload the session attempted — what was requested, which stages it reached, whether the GL error state was checked and clean, and what the texture measured afterwards. The default report carries no file paths and no image data; the raw log is attached only when you tick it, and a field the app could not obtain is reported as absent with the reason, never as zero or a guess.
- **Added: right-drag rolls the preview camera, pointing-style** (#638). The third camera gesture beside left-drag orbit and the FOV wheel: dragging with the right button rolls the picture with the cursor around the viewport centre, by the swept angle, with a dead zone at the centre and the roll slider's ±180° wrap. Full-sky lenses reject the press at entry, and under Globe the drag edits the stored roll while the published view stays flat.
- **Added: the filter editor answers the keyboard — Enter inserts a row below, Esc deletes an empty one** (#638). The editor pane hands focus to a row in one transaction, so row commands are attributed to the box that earned them and a keystroke never lands in the row the user already left; a Tab pressed during the handoff navigates instead of being captured, in both the Compact and Expanded layouts.
- **Added: parameter gestures on a card follow the open immediate Edit Entry** (#641). While the immediate editor is open, touching another entry card's Weight slider, its paired input or the participation toggle re-targets the editor onto that card — through the same request channel a card click uses — instead of silently editing a card behind the open editor's back. Gestures on the card the editor is already bound to stay silent, and a Link pick never re-targets.
- **Changed: high-resolution previews stage uploads in strips, and a saved `.lmc`'s half-precision pixels stay the source end to end** (#630). The live XYZ upload ping-pongs ~2 MiB row strips through two staging slots instead of holding two full-size staging buffers — 2 × 192 MiB at 8192×4096 becomes ~4 MiB beside the texture — so large all-sky previews fit ordinary GPU memory. A v6 `.lmc`'s stored half bits are now loaded, uploaded and re-saved as they are: no full-float mirror is built and the pixels are never re-quantized.
- **Changed: duplicating a card follows the editor's focus** (#638). Duplicating commits the open editor's pending edit first and rebinds the editor to the clone when it was editing that card (a draft that refuses to commit rejects the duplicate wholesale); with the editor closed, the clone's border flashes once instead of popping a modal, and an editor on another card is untouched.
- **Changed: the Edit Entry mode is a Settings preference, and Staged is deprecated** (#644). The Immediate/Staged selection moves out of the editor window into the Settings panel's app preferences, next to an always-visible note that the Staged mode will be removed. New sessions default to Immediate — the editor opens as a plain window with a Close button and no mode checkbox — while a stored Staged choice keeps working (modal editor with OK/Cancel) until then; a mode change adopts the next time the editor opens.
- **Fixed: a failed preview-texture upload degrades through a recovery ladder instead of breaking the display** (#627). When the normal upload path fails, the preview tries the full frame from client memory, then prefiltered half-size candidates — each a linear-domain box average of the original frame, so constant radiance stays constant and the absolute mode stays correct — down to the smallest frame the dual-disc projection can carry; the established tier short-circuits later frames so a constrained machine is not re-probed per poll. The panel shows a dismissible notice with Retry beside it, Save falls back to the retained payload with explicit provenance when nothing was ever displayed, and an export that runs out of memory at the target fails explicitly instead of shipping an upscaled file labelled full-resolution.
- **Fixed: the eight main-UI controls PR #592 over-opened are locked again** (#635). 4.7.6's unlock was meant for the Settings panel's listed rows, but its registry rewrite also flipped eight groups of main-UI controls into stored-choice notes — Rays(M) under Infinite rays, Roll under Globe, Front under full-sky and Globe, the display mode under Print, bg_show and the background transform in the print/no-image states, the overlay and marker colours under Print, and the Visibility radios under full-sky. They are back to the ≤4.7.5 conditional-disable contract with their historical reasons; the Settings panel's own unlock is unchanged.

## [4.7.6] - 2026-11-16

### CLI

- **Fixed: a warm document can no longer seed a reading under a mismatched sun scope, azimuth or wavelength** (#545). Warm reuse used to accept absent solar coordinates as a real zero-degree producer and to reuse a non-uniform profile under a default 0° azimuth when the typed survey had no producer direction — the `raypath survey` / `point` / `probe` outputs stayed silent while the seeded answer was wrong. The reuse gate now requires the typed sun scope to be explicit, preserves an unknown probe azimuth instead of substituting 0°, and validates the warm document's numeric facts at each consumer scope (matching wavelengths for chromatic support, matching solar and line scope for weighted profiles).

### GUI

- **Added: the startup preview style is a stored preference, editable in Settings** (#599). The Entry Edit preview style seeds the preview once at startup instead of every session reopening in the factory default, and a preferences file whose app section is malformed is repaired before editing instead of breaking the editor — document defaults and presets are preserved.
- **Added: the Colors window shows class boundary lines and a per-row hover wash** (#592, #599). A themed 1px separator runs between adjacent classes, and hovering lights up the row you are on (title / combine / ref / add-ref rows) at a strength dimmed below the controls' own backgrounds so the controls keep their contrast.
- **Changed: the Settings panel's listed-but-locked rows are editable** (#592). Everything the frame loop never touches — ground colours, overlay colours under print, the background transform, Rays(M) under an infinite medium, visible under full-sky, roll under Globe, front, globe_back_fade and the rest — is now always editable, with a hover note naming the constraint that used to lock it; the frame-writer and switch-reset fields stay disabled.
- **Changed: preset editing covers every axis face of every storable preset** (#592). The defaults panel's preset tables now render all nine faces (per-axis type / mean / std) as live controls instead of only the two zenith faces, Random joins the storable set, and old preset files load unchanged — a file without the Random key resolves to the factory definition.
- **Fixed: popups opened near the edge of a detached Entry Edit window were invisible and unselectable** (#592). With the editor dragged partly outside the main window, a wedge preset dropdown or sync-group picker that no longer fits got its own OS window late and without the TopMost class — on macOS it landed behind the editor. Both popup sites now arm the same window class the native combo paths already use.
- **Fixed: color references no longer reject pyramid face numbers** (#599). The ref editor validated face numbers against the prism set, so a ref naming a pyramid face was flagged illegal at edit time; validation now accepts the documented union of legal faces (the physical raypath filter still validates against its crystal's actual kind).
- **Fixed: Settings tooltips wrap at a scaled width** (#599). Long tooltips no longer run past the window edge; the wrap width follows the UI scale.
- **Fixed: the crystal card's icon rail answers clicks under overlapping text** (#548). A value wider than its column left the row probe's unclipped hit rect claiming hover, deadening the Duplicate button under the part the text ran into; row text is now measured without taking the pointer.

### Engine C API

- **Added: `LUMICE_API_VERSION` 457 → 458 — the typed raypath result surface** (#547). Adds the `LUMICE_PathWorkspace` family (create/destroy plus `QueryPoint` / `QueryProbe` / `QuerySurvey` / `QueryReport` taking an absolute deadline), the one-way `LUMICE_PathCancelToken` trio, warm-data import (`LUMICE_PathWarmDataFromSurvey` / `FromPoint` / `FromJson`), and typed readers over the result objects — per-record quantities, evidence, dark regions, chromatic features, shape/mass/orbit/discovery/reach and context getters — that borrow the immutable result storage directly instead of JSON round-trips. Existing symbols, request layouts and JSON schemas are unchanged. The library is still not part of the download packages.

## [4.7.5] - 2026-10-23

### ⚠️ Breaking Changes

- **The bare `Lumice raypath` word no longer parses — the target/report modes are now the `raypath point` / `raypath report` subcommands** (#538). A 4.7.4 call like `Lumice raypath -f config.json --crystal 1 --path 3-5 --target 20,25` (or the `--report` form) now exits with a usage error naming the three subcommand words: `survey`, `point`, `report`. Add the subcommand word to your script — `raypath point` carries the old target-mode options unchanged, `raypath report` the old report-mode options, and `-h` after each word prints its own page.
- **`LUMICE_GetCrystalSymmetry`'s `p_effective` now reports the physical grouping's retained-rotation set instead of the roll-only probe** (#540, #543; no `LUMICE_API_VERSION` bump — zero ABI delta, semantics only). It used to answer `LUMICE_IsPApplicable AND rotation_step < 6`; it now reports the analysis reduction's own derivation — the roll's periodicity plus the gluing 180° subgroup where the zenith is pole-symmetric over a uniform azimuth (a zero-width pole-centred latitude band no longer counts as gluing), intersected with the shape's rotations. A Lowitz-like alignment (zenith symmetric about 0°, uniform azimuth, locked roll on a prism) flips `p_effective` from 0 to 1, `LUMICE_ExpandRaypathClass` with `LUMICE_SYMMETRY_SEMANTICS_PHYSICAL` gains the half-turn members on the same axes (the LABEL-semantics answer is unchanged), and the GUI's analysis list merges those rows. No struct layout changed and no new symbol was added; a compiled consumer that relied on the old roll-only value must re-check its grouping logic.

### CLI

- **Added: `Lumice raypath point`** (#538). The one-sky-point query as its own subcommand, answering a sharper question: each component of the fiber now comes with a per-pose named-factor decomposition (rho/A/T/K — the new `factor` fields of schema 1), and the `--warm` contract generalizes — an earlier `point` output or a schema-4 `survey` document can seed the search, with `warm_index` in the output naming which objects were reused. A run accepts a time budget, and Ctrl-C now writes the partial result instead of nothing.
- **Added: `Lumice raypath probe`** (#539). Cuts a profile of the path's band-sum map at a chosen position, in four `--along` forms — `radial`, `edge-normal`, `arc`, `tangential` — emitting the new JSON schema `lumice.path-probe` (schema_version 5). A radial form whose scope and grid match the warm document copies its samples instead of recomputing; a refused profile carries an honest refusal shell — state and mode only, never a fabricated reading.
- **Changed: `raypath survey` routes by family and carries more evidence** (#530, #523, #537). A path's orientation measure now routes to a family — the concentration trichotomy (fixed / narrow / wide) with an idealization ladder that freezes dimensions tightest-first and a per-object survival filter deciding what stands as a band-sum map (schema 4 gains the `band` / `killed` / refusal fields, including `level0_refusal_mode`); a delta-axis partition that refuses now scopes to its own support card while the ladder still enumerates. Two evidence legs joined the document: the class's TIR share, and an opt-in Monte-Carlo region ESS leg (with `mc_ess_draws` and the `tir_share` / `mc_region_ess` blocks — the document stays byte-identical to before while the legs are off). The C17/C06/C09 faces (witness, dual-mechanism chroma, support set) are wired into the same documents.

### GUI

- **Changed: axis chips re-seat the preview pose, and the Reset row collapses to one button** (#521). Clicking a label chip in the Axis tab now re-derives the modal preview's pose through the same authority as the card thumbnail — chips are pose writers (renaming to a custom label counts too), closing the modal-vs-card divergence. The Reset row is a single `Reset All` button in the style of the Crystal/Filter rows; the "Reset:" caption and the redundant Reload button are gone, with the custom-disabled state and tooltips preserved — and the row still never writes pose.
- **Changed: the right panel reads quieter** (#522). The Continue button keeps its purple identity at a lower luminance (the complaint was brightness against the Run green, not the hue). The Resolution combo loses its one-off rust warning tint — the "needs re-run" signalling already lived entirely in the Modified state, the ⚠/Revert control and the tooltips. The eleven flat aspect entries collapse into one combo (flippable presets become part of the entry, the control moves into the Background section); storage, serialization and window mechanics are untouched.
- **Changed: a core JSON whose `render[].grid` cannot be honored now warns at import** (#527). The engine refused such a grid before and still does — unchanged configs render byte-identically; the change is that the GUI's import path now posts a notice naming the dropped grid instead of staying silent.

### Engine C API

- **Added: `LUMICE_API_VERSION` 454 → 457 — the raypath L2 query layer's appends** (#537, #538, #539). v4.55 adds the survey evidence legs' surface (`mc_ess_draws` suffix field plus the optional `tir_share` / `mc_region_ess` document blocks; absent legs leave the bytes identical to v4.54). v4.56 appends the point query's budget/interrupt suffix fields. v4.57 adds the path-probe entry family behind the new `lumice.path-probe` schema-5 document. All three are pure appends — no existing symbol or struct layout changed; this window's semantic changes (`p_effective`) are the Breaking entry above and carry no macro bump. The library is still not part of the download packages.

## [4.7.4] - 2026-10-19

### ⚠️ Breaking Changes

- **`LUMICE_API_VERSION` now lives in a new leaf header `lumice_api_version.h`, not `lumice_base.h`** (#509). The macro moved out of the wide-inclusion base header — a value bump used to invalidate the compile cache of every TU in `lumice_base.h`'s includer closure, and now only the TUs that textually use the macro recompile — and its per-version change history moved with it. Code that read `LUMICE_API_VERSION` after including only `lumice_base.h` no longer compiles: add `#include "lumice_api_version.h"`. The macro's meaning is unchanged, and the 453 → 454 value bump is not part of this move — it is #508's surface addition below, recorded in the new header's history.

### CLI

- **Added: `Lumice raypath survey`** (#508, #511, #512). A target-free census face of the raypath analysis: given one crystal entry and one path (`--crystal 1 --path 1-2`), it routes the path's class at the algebra layer and emits one JSON document (schema `lumice.path-survey`, `schema_version` 4) — the configurational analysis of that class, without choosing a sky point, sampling, or warm state. A class whose every member carries the identity certificate collapses to a single source image at the sun and the analysis stops there; any other member verdict ships the structural facts with named reasons and leaves the deeper object kinds unevaluated. `--literal` analyses the requested face sequence as written instead of the physical P|B|D class; `--lambda` pins the wavelength; `--budget` bounds the request. Internal analysis deepening since the first cut (the full-dimensional delta machine, the chromatic tint leg) is part of the same output.
- **Changed: `-v` and `-d` are now observable** (#502, #503, #506). The engine's only VERBOSE log site had become unreachable on both production consumption paths, so `-v` ran silently no matter what it was given; the dead site is gone and both flags now print a parse-time level line (`-v` arms VERBOSE, `-d` arms DEBUG), and `--help` describes `-v` as the verbose level instead of implying a deeper trace.

### GUI

- **Added: an entry bar in the Edit Entry modal** (#497). The crystal's participation toggle and Weight slider now sit at the top of the Edit Entry modal, buffered like the modal's other fields (nothing writes through until OK), so re-enabling a disabled crystal or retuning its weight no longer requires closing the modal to reach the card. The card keeps both controls.
- **Changed: the Axis tab is a one-gesture editor** (#495, #496, #513). The preset name is a label the user chooses, never re-derived from the parameters: clicking one of the six label chips sets the label and loads that preset's parameters (remembered per crystal for the session); the old Apply-preset combo is gone — a chip click does that job, and a Reset row reloads the current label's definition without touching the label, the memory, or the view. Applying parameters no longer resets the preview view, and parameters drifting outside a preset's usual range light a mismatch badge, with an exact "currently reads as" tooltip, instead of silently renaming the axis.
- **Fixed: the analysis list's crystal numbers now match the crystal cards** (#494). The list showed scene-insertion-order ids (`C0`, `C1`, …) where the cards show pool ids (`#0`, `#1`, …); the two diverged after dragging a card within its layer or deleting one, and the analysis list then described the wrong crystal. Both now speak the card numbering.
- **Fixed: the lens border colour is gated under print mode** (#504). `tone=print` lays annotation ink by density and never reads hue, but the lens border — an annotation by construction — still took its colour from the screen setting and could print in colour. It now joins the same gate as the horizon, grid, sun circles, distance rings and markers, and stays editable under screen.

### Engine C API

- **Added: `LUMICE_API_VERSION` 453 → 454 — the path survey surface** (#508). `LUMICE_AnalyzePathSurvey`, `LUMICE_PathSurveyToJson` and `LUMICE_PathSurveyDestroy`, the `LUMICE_PathSurveyRequest` struct, the opaque `LUMICE_PathSurvey` handle and the two budget constants (`LUMICE_PATH_SURVEY_MAX_BUDGET_MS`, `LUMICE_PATH_SURVEY_DEFAULT_BUDGET_MS`) publish the same survey the CLI subcommand prints: one schema-4 document per request, serialized engine-side once. A pure append — nothing existing changed. The library is still not part of the download packages.

## [4.7.3] - 2026-10-12

### ⚠️ Breaking Changes

- **`Lumice raypath --report` now emits schema 3** (#475, #477, #478; `LUMICE_API_VERSION`
  452 → 453). The target-free feature report serializes as `schema_version: 3` where 4.7.2
  emitted 2, and a reader written for the schema-2 document must reject a v3 document (the
  engine's own reader does) — update any script that parses `--report` JSON to accept schema 3.
  The change is the report's shape, not just its number: where schema 2 was a per-feature list
  with Monte-Carlo evidence, schema 3 emits structural objects — a `scope` block, a `support`
  block carrying the delta-axis partition with its completeness certificate, the per-wavelength
  onset table and the restricted family curve, per-feature blocks, `unattributed_structures`,
  and `mc_evidence` demoted to a corroboration field. The request surface (target schema 1, the
  fiber walk, `--warm`) is unchanged.

### CLI

- **Changed: config fields that silently did nothing now warn at startup** (#476). A config that
  declares a filter nothing binds, places a `filter` key where nothing reads it (on the scene or
  a scattering layer, instead of per entry), or commits an empty `render` list used to be
  accepted without a trace; the engine now logs a warning naming the no-op. Every such config
  still renders byte-identically — the change is the warning, not new behavior.

### GUI

- **Added: Look At target locking** (#483). The camera row is now `Reset` → `Look At` → `Lock`.
  The `Look At` combo points the camera at a named direction in one click; with `Lock` checked,
  the camera keeps following that direction as scene values such as sun altitude change, without
  a Run. Editing `Elevation` or `Azimuth`, or dragging the preview to rotate it, turns `Lock`
  off and keeps that manual view; changing `Roll`, `FOV`, or the preview zoom does not. The
  selected target is retained, so re-checking `Lock` resumes following it. `Reset`, a lens
  change, or a document New/Open/Revert turns `Lock` off (document changes also reset the target
  to Sun); full-sky lenses disable both controls.
- **Changed: the Sun diameter field accepts 0 — a point source** (#486). The GUI's sun-diameter
  editor clamped the value at a 0.1° floor, so a point-source sun (diameter 0, which the
  engine's default scene uses and the config file has always accepted) could not be entered
  from the panel. The floor is gone; the tooltip names what 0 means.
- **Fixed: the Look At row aligns with the panel's control grid** (#487, #489). The `Reset` /
  `Look At` / `Lock` row drew its three controls at mismatched heights and off the grid the
  right panel's other rows follow; all three now share one full-height row that ends on the
  Lock checkbox, its right edge on the same line the FOV input ends on.

### Rendered output (GUI + CLI)

- **Fixed: dual-fisheye fold-boundary energy loss** (#480). The dual-fisheye projection passed
  the fold-boundary direction through a float32 rounding that pushed rays out of the projection
  and let the bounds check silently drop them — roughly 18.9% of a dual-fisheye frame's energy.
  The boundary is now clamped after the floor, so the dropped rays render; the projection's
  shared path is fixed once, for both the CLI and the GUI.

### liblumice_analytic

- **Added: `LUMICE_ANALYTIC_API_VERSION` 7 → 8 — the u-S² field layer** (#477). Eight new calls
  (`TraceBoundaryLoop`, `TraceWeightKinks`, `ClassifyCriticalStructure`, `PartitionDeviationAxis`,
  `TraceWavelengthCriticalTable`, `TraceRestrictedFamilyCurve`, `DiagnoseChromatic`,
  `DiagnoseClassTint`) with their result structs, `Release` functions and twelve enumerations
  publish the deviation-field geometry of one fixed face sequence: kind-1/2/3 critical structure,
  the delta-axis partition with its escape regimes, per-wavelength onset tables, the restricted
  family curve, and the two-index chromatic verdicts. Nothing existing changed. The kernels are
  the C++ port of Lumice Integral's field layer, pinned against it by parity fixtures; the
  library is still not part of the download packages.

## [4.7.2] - 2026-10-07

### CLI

- **Added: the `Lumice raypath` subcommand** (#445) — the physics behind one raypath, without
  the UI. `Lumice analyze` lists a scene's raypaths; `Lumice raypath --crystal <n> --path <p>`
  takes one of them and reports what the light does through that one crystal: fiber components
  at a sky point (seed search, then the fiber walk — the level set on the sun-direction sphere),
  per-point detail (crystal pose, the sun as seen inside the crystal, segment directions,
  per-interface energy), a grid over the sun-direction sphere, and a `reach` field that splits
  an empty result three ways — a degenerate point-mass path, a geometrically unreachable
  target, and a target not excluded but not found (most often because no finite crystal admits
  the passage). `--warm` re-reads a previous run's JSON and densifies from its seeds. The result
  is serialized once in the engine (target schema 1, `doc/raypath/raypath-cli-output.md`; user-manual
  section in en/zh). This is the analysis half of the raypath feature: the GUI workspace it
  feeds is still being designed, and the JSON grows by appended fields only.
- **Added: `Lumice raypath --report` — target-free feature diagnostics** (#464, #468). Instead
  of following one chosen path, `--report` asks which halo features the document's *actual*
  spectrum, crystal shape and orientation fold can support, and answers per candidate with a
  three-tier verdict — `actual` (confirmed by sampled evidence), `candidate` (plausible but
  under-evidenced), or `unfinished` with its reason — alongside per-wavelength finite-crystal
  A·T estimates, convergence evidence, positions and explicit coverage limits. A combined
  numerical budget bounds the work (`--budget-ms`, default 15 s, max 120 s;
  `--max-evaluations`; `--max-field-evaluations`); a run that exhausts it still emits its
  partial report marked `partial`, and a report that fails to parse leaves stdout empty.
  Serialization is report schema 2 (`doc/raypath/raypath-cli-output.md` §7); the target/fiber/`--warm`
  contracts above are unchanged.

### GUI

- **Fixed: window geometry at fractional Windows display scales** (#465). Match Background
  computed its window size from an unscaled minimum, so at a fractional scale the system
  imposed its own scaled minimum instead — changing the preview's aspect ratio and leaving
  blank bands above and below the image. Startup, aspect presets and scale changes now share
  one geometry model (current monitor work area, actual decoration sizes, scaled minimums);
  programmatic resizes settle as bounded transactions that expire unconfirmed results rather
  than act on them; and a preview area that cannot represent the requested aspect is clamped
  and reported from the actual area.
- **Changed: import diagnostics live in one Load Notice** (#466). The warnings raised while
  loading a document are consolidated into a single load-time notice, and a preview restored
  from cache states what its texture mode can and cannot show (recommending Run then Save)
  instead of leaving the limitation implicit. Cached previews are kept; nothing reruns behind
  the user's back.

### Rendered output (GUI + CLI)

- **Fixed: sporadic light-leak points on Parry-oriented scenes** (#472). Single bright pixels
  near azimuth 160–162°, altitude ≈0° (beta-reported, no multi-scattering). CPU and Metal
  judged whether a spawned child ray had left the crystal implicitly: the face it was born on
  could win the min-t race at t ≈ 0⁺ and slip past a guard whose epsilon has the wrong
  dimension for grazing children (t = δ/denom, so denom → 0 blows a ~1 ulp plane residual past
  any fixed ε) — the child then re-hit its own birth face, TIR'd back inside and exited
  unphysically. Each event carries ~1e-5 of the ray's energy but is visible because
  grazing-incidence Fresnel reflection is near-total. Children are now classified at birth by
  the pure sign of the source denominator, in CPU and Metal (CUDA already had the semantics;
  the three backends now share one shape), which also removes the edge-birth phantom family.
- **Fixed: the `channel_br` display mode no longer subtracts the sky into the diagnostic**
  (#466). The B−R difference used to include the configured sky background — an empty blue
  sky rendered white, which is background, not signal. Both the CLI's and the GUI's B−R output
  now diagnose halos only; the post-gamma formula, gain, exposure, masking and annotations are
  unchanged, so a scene whose sky contributes no channel difference renders as before.

### Engine C API

- **Added: `LUMICE_API_VERSION` 449 → 452** (#445, #464, #468) — new functions only; nothing
  existing changed shape or meaning. v450 adds `LUMICE_AnalyzeSinglePath` /
  `LUMICE_SinglePathResultToJson` / `LUMICE_SinglePathResultDestroy` — the single-path result
  is serialized once in the engine, and the CLI and the future GUI read the same JSON — plus
  `LUMICE_SetLogLevel(NULL)` to set the engine-wide log level. v451 adds the
  path-feature-report entry points with their
  `LUMICE_PATH_FEATURE_REPORT_MAX_SAMPLE_COUNT` / `..._MAX_WAVELENGTH_COUNT` bounds. v452 adds
  a report-request suffix carrying budgets, observation, layer and symmetry bits; requests in
  the old prefix form are accepted with the new defaults.
- **Changed: the single `lumice.h` is gone; the C API is six capability headers** (#453) —
  `lumice_{base,scene,render,editor,engine,raypath}.h`, one bridge file per header, same
  functions and values: the split left the export tables byte-identical and moved neither API
  version. The engine and testapi shared libraries additionally export the analytic capability
  (`lumice_analytic_core.h`), and each packaged library's export surface is declared once in
  `cmake/export_surfaces.cmake` and checked in CI and at packaging time. The headers still do
  not ship in the download packages, so this reaches source-level consumers only.

### liblumice_analytic

- **Added: `LUMICE_ANALYTIC_API_VERSION` 1 → 7** (#444, #446, #468) — the analytic library's
  surface grew to two modules plus diagnostic numerics: module A
  (`LUMICE_ANALYTIC_EvaluatePath`, `TraceFiber` / `TraceFiberBatch` with per-pose diagnostics,
  `DiscoverComponents`), module B (`LUMICE_ANALYTIC_BandSum` — bounded sums over sampled
  poses, rank-0 point-mass branch included), and the v7 diagnostics (batch diagnostic
  evaluation, source-event brackets, weighted-field values, fixed-observation colour bands).
  The kernels are pinned against Lumice Integral by replayed parity fixtures. Consumers build
  against the install tree with `find_package(LumiceAnalytic 7)`; the library is not yet part
  of the download packages.

## [4.7.1] - 2026-09-28

### Added
- **C API: `LUMICE_API_VERSION` 446 → 449** (#429, #430, #436) — new functions only, nothing
  existing changed. `LUMICE_GetCrystalSymmetry` / `LUMICE_CrystalSymmetry`: which of the P/B/D
  symmetry elements a crystal's *shape* actually has (a prism with unequal alternating face
  distances has a three-fold axis, not a six-fold one). `LUMICE_IsPApplicable` /
  `LUMICE_IsBApplicable`: the orientation-ensemble counterparts of the existing
  `LUMICE_IsDApplicable`. `LUMICE_CouldCrystalHaveFace` / `LUMICE_CouldFilterMatchFace`: whether a
  filter naming a face can ever match through it on this crystal (the latter with the filter's own
  P/B/D taken into account). `LUMICE_ExpandRaypathClass` with its `LUMICE_SYMMETRY_SEMANTICS_*` /
  `LUMICE_MAX_RAYPATH_CLASS_MEMBERS` constants: the members of a raypath's label or physical
  class, which **Exclude this raypath** uses to write a filter that removes exactly one analysis
  row's members.

### Changed
- **The raypath-analysis list now groups rows by physical symmetry class; a filter's P/B/D
  keeps its previous meaning** (#429, #430, #431, #436). The analysis list used to assume every
  prism and pyramid has full six-fold symmetry regardless of the configured shape or orientation
  distribution — on a prism with `face_distance: [1, d, 1, d, 1, d]` (`d != 1`), which really has
  only a three-fold axis, P merged a near-face path with a far-face path that differ in energy by
  2.4×. The list now intersects P/B/D with what the crystal's shape (`LUMICE_GetCrystalSymmetry`)
  and its orientation ensemble (`LUMICE_IsPApplicable` / `LUMICE_IsBApplicable`) actually admit,
  so a row that used to merge such paths can now split into several; the filter editor shows a
  hint beside the P/B/D checkboxes when a tick would merge physically inequivalent paths on the
  bound crystal (e.g. a Parry arc's lit 3-5 with its dark 4-6). **A filter's own P/B/D matching
  behavior is unchanged from v4.7.0** — it stays a label equivalence (P: any 60° face relabeling;
  B: 1↔2 and upper/lower cone swap) whatever the crystal's shape or orientation, exactly as
  before this release; only the analysis list's grouping and the editor's hints are new. See
  `doc/raypath/raypath-symmetry.md` §1.1/§2a for the two meanings of the same P/B/D bits.
- **`sim.ray_allocation`'s Settings editor is a two-option combo instead of a bare checkbox**
  (#434). The row's label was only the key path, so nothing said whether checked meant adaptive
  or proportional; it is now an explicit `adaptive` / `proportional` combo. The underlying field
  and the `.lmc` / JSON / C API wire formats are unchanged.
- **Channel B−R display mode's contrast is 4× stronger** (#439). `gray = clamp(0.5 + 2·(B−R), 0,
  1)` on the displayed sRGB channels, up from `0.5 + 0.5·(B−R)`, matching a researcher's
  Photoshop channel-mixer workflow (measured slope 1.998 on their reference image; this project's
  formula now fits at 1.941, was 0.484). Purely a diagnostic display transform — no ABI or struct
  change, no config key change — but a saved `channel_br` screenshot or a config with
  `display_mode: channel_br` now renders visibly steeper: `|B−R| >= 0.25` clips to pure
  black/white where it did not before.

### Fixed
- **The `adaptive` ray-allocation mode no longer starves a filtered crystal whose output is small
  in total but concentrated in one visible arc** (#435). Example: a layer with a randomly oriented
  column and a Parry-oriented column filtered to `3-5`, equal proportions. Adaptive (Neyman)
  allocation gave the filtered entry so few rays that the Parry arc came out 2.1–2.6× noisier than
  under `proportional`, visibly grainier than the rest of the image. Each entry's allocation now
  floors at half its proportional share (`q_i >= p_norm_i / 2`), which brings the arc back to
  1.1–1.2× the `proportional` noise; the price on that scene is about 11% more noise on the random
  column's halos, which the floor takes rays from. Scenes where no entry hits the floor allocate
  exactly as before. The starvation dates from when `adaptive` was introduced (v4.6.0), not from
  this release.
- **Duplicating a crystal card that carries a filter no longer blanks the whole preview after a
  finished run** (#440). Any edit that structurally changes the committed scene (Duplicate on a
  filtered entry is one way to trigger it) used to zero the displayed frame's intensity
  immediately, on the assumption a new render would follow within its live-edit debounce window —
  which does not hold once a run has already finished, so the preview stayed black until the next
  **Run**. The old frame now stays on screen until the new one actually replaces it; the
  "unsaved changes" cue is the existing top-bar **Modified** indicator and **Revert**, not a
  blanked preview.

## [4.7.0] - 2026-09-26

### Added
- **The GUI is DPI-aware, with a user scale preference** (#398). Until now the whole UI was drawn
  at physical pixels regardless of monitor scaling — on a 150% Windows display, at 13 px instead
  of the intended ~19 px (matched to the OS title bar: the same window went from 1600×980 to
  2400×1470 physical pixels). A single `UiPx()` / `UiPxI()` outlet now converts every layout
  constant (~90 literals) through a monitor tier (read at startup, tracked across screens) and a
  new user tier: **Settings › app** gets a discrete scale combo (75 / 100 / 125 / 150 / 200%),
  stored as `app.ui_scale_multiplier` in `user_defaults.json` and applied immediately.
  `ui_scale == 1` renders byte-identical to 4.6.1. Changing the scale re-centres the Settings /
  Analysis / Colors windows at their design size, so a larger window cannot end up off-screen.
- **A search box over the raypath analysis list** (#399). Filters the list by the raw raypath
  text — the same text the CSV and the log print, not the on-screen arrow glyph; energy shares,
  the cumulative column and the selection keep their meaning, it only hides rows.
- **Right-click Copy (and Copy all) on read-only text** (#399), across the analysis list, the Log
  panel, the filter editor's expansion preview, and a new "Copy as text" button on the Summary
  page.
- **The analysis list remembers what you have excluded** (#400). Pressing **Exclude this
  raypath** used to make the row vanish on the next Analyze, with no way to see what had already
  been taken out. An excluded raypath now stays in the list as a greyed row (`was X%`, the share
  it last had), with **Include again** to undo it. A hand-written filter the greyed-row detector
  cannot read as a plain raypath token is not shown this way, by design.
- **Cards can be reordered by dragging, and Duplicate lands next to the original** (#405). The
  card list previously supported only append and delete; a single new primitive
  (`MoveEntryWithinLayer`) now backs both a drag handle on the card thumbnail (click-to-edit now
  fires on release, so a drag no longer opens the editor) and **Duplicate**, which inserts
  directly below the source card instead of at the end of the layer. Every position-based
  reference — the open Edit Entry popup, the analysis panel's pick-link mode — is remapped
  through the same compensation the delete path already used.
- **Continue: add more rays to a finished render without starting over** (#406). A new
  **Continue** button next to **Run** traces another `ray_num` worth of rays into the
  accumulation a completed run already has — the XYZ planes, ray/energy totals and both exposure
  anchors (`relative` and `absolute`) carry over unchanged, so the picture only gets less noisy,
  not different. The new rays are a fresh random stream, never a replay, on all three backends.
  Continue is disabled, with a tooltip, when there is no finished render to continue, an analysis
  session is active, or the document has changed in a way that needs a full re-simulation.
- **Globe lens: the far side of the sphere shows through, fading like fog** (#407, #416, #424). A
  new **Back fade** slider (Settings, under the Globe lens; JSON `globe_back_fade`, default 0 —
  today's camera-facing-hemisphere-only image) adds the far hemisphere's light on top of the near
  side, weighted by exponential fog with no hard cutoff (`exp(-depth/fade)`); the slider runs
  0–2.0. The four line families (grid, horizon, angular distance, view distance) fade the same
  way and are drawn under the near-side lines; markers and text labels stay near-side only.
  Every direction — light and lines alike — is clipped by its *own* `visible` / `front`, not by
  the near point sharing its pixel, so an "upper" view correctly shows a faded far side even
  where the near point itself is excluded. `fade <= 0`, or a full-sphere `visible`, renders
  byte-identical to before this feature.
- **A "Channel B−R" display mode: is this spot bluer or redder?** (#410, #419). A small segmented
  control in the preview's top-right corner (moved there from a Settings row after users did not
  find it) switches between the normal image and a grey-level map of
  `clamp(0.5 + 0.5·(B−R), 0, 1)` on the displayed sRGB — the same subtraction a researcher used to
  do by hand in Photoshop. Purely a display transform: switching it, or EV, never re-simulates,
  and the export / screenshot paths match the screen exactly. It has no effect under print tone
  (greyed out there), suppresses the raypath-colour composite and the background photo while
  active, and a non-default `ray_color` triggers a warning. JSON key `render.display_mode`
  (`"normal"` / `"channel_br"`).
- **Pick an angular-distance ring on the preview, instead of typing a number** (#421). Both ring
  families (sun-centred, and lens-centre-referenced) gain a **Pick** button: a live ring follows
  the cursor with its angle read out, a left click adds it to that family's list (turning the
  family's line display on if it was off), Esc or a right-click cancels. A location with no
  direction — outside the lens circle, or clipped by `visible` / `front` — shows no preview ring
  and adds nothing on click.
- **A screenshot export options popup** (#422). **Save › Screenshot...** now opens a popup,
  pre-filled from what is currently on screen, before the file dialog: each overlay family's line
  and label, and the display mode (Normal or Channel B−R, greyed out where the uploaded texture
  cannot render it honestly), can be turned off for that one export — never turned on beyond what
  the panel already shows, and never written back to the document.
- **The Edit Entry modal's Axis page highlights the active preset and summarises the crystal**
  (#418). The active preset button (Custom included) now fills with the accent colour instead of
  leaving the choice to be read off the thumbnail alone; a new summary line under the preview
  (`<preset> · zenith <dist> · <type> · <height scalars…>`) updates live as the edit buffers
  change.
- **C API: `LUMICE_API_VERSION` 443 → 446** (#406, #407, #410). `LUMICE_ContinueRender(server,
  infinite, additional_ray_num)` (v4.44) is a pure append, no struct change — the Continue
  feature above. **ABI** (v4.45): `LUMICE_RenderParam` gains a trailing `globe_back_fade`
  (sizeof 6452 → 6456) — the Globe far-side parameter above; `0`, the zero-initialised value, is
  the pre-4.7.0 image. **ABI** (v4.46): `LUMICE_RenderParam` gains a trailing `display_mode`
  after it (sizeof 6456 → 6460) — `LUMICE_DISPLAY_MODE_NORMAL` (0, the default) /
  `_CHANNEL_BR`, the display mode above. Both struct growths require recompiling against the new
  header; neither moves an existing field's offset or changes its meaning, and an
  unmodified / zero-initialised caller reads the same image as before.

### Changed
- **The filter editor's last OR row can be deleted** (#399). It used to grey out the row's `x`, a
  rule copied from the crystal card where an empty list really is illegal; a filter list may
  legitimately be empty, and deleting the last row now goes through the same invariant that
  already refills a blank one.
- **Tab in the crystal editor's shape tables walks column-major** (#399). Tab now walks the Value
  column down every row before moving to the Spread column, matching how face distances are
  actually edited; Shift+Tab reverses.
- **Settings and Summary windows keep the height you drag them to** (#399). Both become
  "semi-variable" under a newly documented sizing policy (`doc/gui/gui-visual-language.md`): width
  pinned per window, height free until the user drags it and then remembered for the session;
  Summary still auto-fits its content until that first drag.
- **The Edit Entry popup has two shapes: Compact and Expanded** (#401). A side-by-side tab layout
  and a three-column prototype are gone; **Compact** (unchanged — the stacked layout almost
  everyone already used) keeps the halo preview visible while editing, and the new **Expanded**
  shows the crystal, axis and filter sections all at once, two columns, no tabs — chosen by the
  owner from a measured comparison of all four candidate shapes. See ⚠️ Breaking Changes for what
  happens to a document that had chosen the removed shape.
- **The Edit Entry popup's height can be dragged, and its Expanded headers line up** (#403). It
  was fixed-height (`AlwaysAutoResize`); it now follows the window-sizing policy above — width
  pinned, height free until dragged, then kept for the session — and a too-short work area no
  longer pushes the OK button out of reach. Expanded's `Crystal` and `Filter` section headers,
  previously aligned by coincidence, are now derived from one height and asserted to agree. All
  three section headings switch to the standard `SeparatorText` style used elsewhere in the GUI.
- **The top bar's buttons are grouped and sized consistently, and Continue gets its own colour**
  (#417, #420). Revert, Run / Stop / Continue, and New / Open / Save each share one height and
  one width per group, with a proper separator between groups instead of a `"/"` character;
  Continue is now violet, distinct from every other action colour. The always-reserved Revert
  slot — previously a hole in the middle of the bar when nothing was unsaved — has moved to the
  trailing end, next to the right-panel collapse chevron.
- **CPU multi-worker throughput no longer falls off a cliff as workers are added, and Linux's
  automatic worker count is uncapped** (#412). The queue handoff between simulation workers and
  the consumer was tied to the 128-ray physics batch; under load, the resulting synchronization
  rate created a runaway feedback loop that made adding workers past 10 counter-productive on
  Linux, which is why the automatic count (`num_workers = 0`) was capped there. Workers now
  aggregate batches locally before handing them off, decoupling the two; the automatic count on
  Linux is now the full physical core count (macOS keeps its cap of 10, pending stronger data),
  measured 1.02–1.45× against the old 10-worker cap across 8 reference scenes at 16 and 32
  workers. Pass `--workers 10` for the previous count. A fixed seed at `--workers 1` still
  reproduces byte-for-byte.
- **The CPU path's per-pixel noise under a continuous illuminant (e.g. D65) drops sharply**
  (#414). Each 128-ray physics batch used to draw one independent random wavelength, so a
  typical image was built from only a few hundred distinct wavelengths — measured at 91–92% of
  the whole image's per-pixel variance. The wavelength is now drawn from a randomly-shifted
  golden-ratio sequence stratified across batches instead, at no extra per-ray cost and no change
  to the wavelength distribution or the expected image (total energy differs by ≤0.45%):
  equal-error throughput on the reference D65 scenes improves 4.1–4.8×.

### ⚠️ Breaking Changes
- **A `.lmc` that had chosen the Edit Entry popup's old side-by-side shape now opens in the new
  Expanded shape** (#401). **Before**: `modal_layout_vertical: false` showed the side-by-side tab
  layout. **Now**: that removed shape has no replacement of its own, so the same stored `false`
  is read as **Expanded** — the closer of the two remaining shapes, since neither hides a section
  behind a tab. `true` (the default, and the far more common choice) is unaffected: it still
  opens **Compact**. **What to do**: if you preferred the removed side-by-side layout, pick
  **Compact** or **Expanded** from the popup's own selector — the choice persists like any other
  setting.

### Fixed
- **Every backend's halo brightness now depends on the crystal's orientation toward the sun, as
  it physically should** (#404). Each ray drew a crystal orientation and started with a constant
  weight, correctly distributing energy *within* that orientation by projected area but never
  weighting the orientation draw itself by how much of the crystal actually faces the light
  (`A(o,d)`, its projected area along the ray direction) — a bias shared, identically, by the
  CPU, Metal and CUDA backends, so the existing cross-backend parity battery could not catch it.
  Multi-scattering layers had the same defect. Every backend now weights each ray's birth weight
  by `A(o,g,d) / (S(g)/2)` (`S(g)`: the sampled crystal instance's surface area — the
  Rao-Blackwellised expectation of an accept/reject step, so no ray is discarded and no GPU lane
  idles). **Effect**: halo brightness distribution moves for every scene except near-horizontal
  plates; randomly-oriented plates move the most — their edge-on orientations were previously
  over-weighted by up to ≈4.6×. Under `ev_mode: absolute`, a randomly-oriented scene renders
  exactly one stop dimmer; other configurations move by a scene-dependent amount. Energy-share
  numbers in the raypath analysis panel move accordingly. `proportion`'s own meaning — a crystal's
  count share **under an equal-surface-area convention** — is unchanged, and there is no C API
  change. Migration notes: `doc/configuration.md`, `doc/rendering/ev-pipeline-architecture.md` §7.2,
  `doc/user-manual/06-raypath-analysis.md`.
- **The "front" clip checkbox now reflects what it actually does under full-sky and Globe lenses**
  (#415). Those lens types ignore `front` by design, and the checkbox was greyed out to say so —
  but the stored value still reached the preview shader, the annotation overlay and the JSON
  export, so a `front` ticked under a `linear` lens kept cropping a dual-fisheye, rectangular or
  Globe picture with no way to untick it. The checkbox, the preview and the export now all read
  the same *effective* value (unticked and grey under those lenses); the last non-full-sky choice
  is remembered and restored when you switch back. **Effect**: a document with a full-sky or
  Globe lens and a stored `front: true` now exports `"front": false` — this was the bug.

## [4.6.1] - 2026-09-21

### Added
- **Raypath analysis from the command line: `Lumice analyze`** (#369, #394). The analysis the
  4.6.0 GUI window runs is now a CLI subcommand that writes the same CSV the window's **Export CSV**
  produces (one CSV builder, shared by both — a unit test pins the two byte-identical). The config
  is the scene and the flags are the request, so no config field is added: `--roi sky|frame|cone`,
  with `--center alt,az` + `--radius deg` for a cone and `--render-id` for a frame; `--symmetry`
  (read-time, default `PBD`); `--rays` / `--seed` / `--workers`; `--csv <path>` for a file, else
  stdout (progress goes to stderr, so `2>/dev/null` leaves the CSV alone). An infinite budget
  rewrites the file periodically and a Ctrl-C ends the run with one complete final write and exit
  0. The pass runs on the CPU whatever `--backend` says, as in the GUI. New in the same cycle:
  **`--chain-capacity <N>`** sizes the run's chain record, which until now was one compiled-in
  constant (16384, calibrated on the GUI's multi-scatter scenes) that a single-crystal
  `--symmetry none` scene overflowed silently into the `other` row — a hexagonal prism alone has
  29 212 distinct chains through 8 faces, so its 8-face set (0.84 % of the energy on the reference
  scene) was never listed. `0` keeps the default; the ceiling is 2²⁰, and the cost is memory,
  about 220 bytes per chain per worker. Chains with an adjacent repeated face (grazing-edge
  numerical noise) are documented as a known shape rather than filtered out. Guide:
  `doc/user-manual/06-raypath-analysis.md` and the CLI quickstart.
- **`Lumice render --format npy`: the accumulator as float32, with a metadata sidecar** (#379).
  Each renderer is written as a `.npy` (H×W×3 float32 XYZ, C order — a hand-written v1.0 header,
  no new dependency) plus a same-name `.json` carrying what a consumer needs to interpret it:
  `normalization`, `emitted_energy`, `total_pixels`, `intensity_factor`, `axis_solid_angle`,
  `anchor_l99_sky`, `ev_mode`, `sim_ray_num`, `seed`, `renderer_id`, `width` / `height`,
  `LUMICE_API_VERSION` and more. The values are the same unexposed snapshot the 8-bit image is
  baked from — no background, no gamma, no clamp. `--raw-normalization raw|normalized` (or the new
  top-level config key `raw_export.normalization`; the flag wins) chooses between the physical
  landed energy (default) and the absolute-mode exposure scale at EV 0; `normalized` with a zero
  `emitted_energy` skips that renderer with a warning instead of mislabelling the file.
  `doc/configuration.md` states the units, the conversions to radiance and to the 8-bit image, and
  the fact that `normalized` uses the absolute-mode scale regardless of the renderer's `ev_mode`.
- **`render --seed <N>`** (#370): the same fixed-seed option `analyze` has, for a byte-identical
  re-run of a render. `benchmark` rejects it with its own message — a fixed seed collapses the
  server to one worker, which would defeat the throughput measurement.
- **A Summary window: the whole configuration on one page, for a screenshot** (#396). A new
  **Summary** button in the Top Bar, beside **Colors** and **Analysis**, opens a read-only,
  non-modal window laying the current document out for sharing — the version that drew it, the sun
  and spectrum, the simulation budget, the lens / view / exposure / mode rows, the Settings-only
  fields, and per layer two tables, **Crystals** (enabled, weight, name and type, the three axis
  distributions each led by the preset it classifies as, the filter as the card summarises it) and
  **Shape** (the editor's own columns for prism and pyramid), cross-referenced by row number.
  Distributions print in one notation, `letter centre(spread)` with the panel's own two numbers.
  1200 px wide, two columns, so a typical document fits a 1280×900 screen without scrolling. It
  prints what the panels show, not what the simulator is asked for internally: a `linear` lens
  reads `linear`, and nothing about your machine (overlays, background photo, panel layout) is on
  the page. No export button of its own — take the picture with the operating system's screenshot
  tool. Guide: `doc/user-manual/07-config-summary.md`.
- **Look At gains a Horizon series** (#393). Four level bearings relative to the sun —
  **Toward sun** / **Sun +90°** / **Away from sun** / **Sun −90°** — at elevation 0, for turning
  the camera to a fixed bearing without dragging the Azimuth slider. The existing *Sun-side
  horizon* entry is folded in as **Toward sun**. Presets still set only azimuth and elevation;
  roll and fov are untouched.
- **The product version is shown everywhere, from one source** (#391). The GUI window is titled
  `Lumice <version>`; `Lumice --version` prints it and exits 0; the first log line of a GUI or CLI
  run names it; a saved `.lmc` carries it as `app_version` beside `schema_version` (ignored on
  load, never a difference row in Settings). A build that is not a tagged release carries a `-dev`
  suffix, so a locally built binary never passes for a release.
- **C API: `LUMICE_API_VERSION` 439 → 443** (#369, #375, #391, #394). Three pure appends, with no
  struct change: `LUMICE_SceneGetRenderer(scene, index, out)` (v4.40) reads a renderer back with
  the engine's defaults applied — the inverse of `SceneAddRenderer`, addressed by array position,
  not `.id`; `LUMICE_GetEngineIsaLevel()` (v4.41) answers the ISA tier of the engine actually
  loaded (`baseline` / `x86-64-v3` / `x86-64-v4` / `native`), which is also what the
  `[BENCHMARK]` JSON's `isa` key now reports instead of the shell's compile-time macro;
  `LUMICE_GetVersionString()` (v4.42) is the product version above. **ABI** (v4.43):
  `LUMICE_RaypathAnalysisRequest` gains a trailing `chain_capacity` (sizeof 88 → 96, recompile
  against the new header); `0` — what a zero-initialised request, and the GUI, send — is
  byte-for-byte the old request, `1 … LUMICE_MAX_RAYPATH_CHAIN_CAPACITY` (2²⁰) sizes the record,
  anything else is `LUMICE_ERR_INVALID_VALUE`. Two documented semantics moved without a version
  bump: `LUMICE_GetBackendFallbackFlag` now also reports a GPU session that fell back because the
  run's config had no renderer, more renderers than the backend serves, or a compatibility miss
  (#372); and `LUMICE_ServerConfig.num_workers = 0` now means the full logical core count on
  Windows (see the performance entry below) while Linux / macOS keep the physical count capped at
  10 (#382).

### Changed
- **Engine and GUI log lines go to stderr; stdout carries only product output** (#369, #370). The
  CLI's console sink used to write its log lines to stdout, mixed in with `Saved:` / `Stats:` /
  `[BENCHMARK]` / `ColorClassSignal:` and now the analysis CSV; those product lines stay on stdout
  and everything logged moves to stderr, so `Lumice … 2>/dev/null` yields clean output and a
  script that parsed stdout for one of the product lines no longer has to skip log lines. The GUI's
  own console sink moves the same way. A script that captured *log* lines from stdout needs
  `2>&1`.
- **A saved `.lmc` reopens as the picture you saved, and stays re-exposable** (#381, #384). The
  texture section now stores the unexposed linear XYZ energy the live preview is built from — as
  float16 with one global scale, zlib-compressed (format v6) — instead of the exposed, clipped
  8-bit sRGB preview of v4; on reopen it goes up through the live path's own shader branch, so
  EV, `ev_mode`, sky / paper colour and print mode all work on a reopened document exactly as
  after a Run, and the reopened frame is byte-identical to the screenshot taken before saving
  (the live preview is quantised through the same codec before upload, which is what makes that
  hold by construction; GPU texture memory halves as a side effect). Files are larger than v4's
  baked PNG — about 1.4 / 8.5 / 9.9 MB on the three beta scenes at the default resolution,
  versus 0.2 / 5.0 / 5.3 MB before — because they now hold the dynamic range the PNG had clipped
  away. v5 (the same content as float32, an intermediate format never released) and every v≤4 file
  open unchanged; a file saved by this version cannot be opened by 4.6.0 or earlier.
- **Release packages: one executable per entry point, plus two internal engine libraries** (#375).
  4.6.0 shipped each Linux / Windows executable twice behind a launcher (`Lumice.baseline` /
  `Lumice.x86-64-v4`, `.baseline.exe` / `.x86-64-v3.exe`). Those files are gone. **Windows x64**
  now has `Lumice.exe` / `LumiceGUI.exe` plus `lumice-engine.baseline.dll` and
  `lumice-engine.x86-64-v3.dll`; each shell probes CPUID at startup and delay-loads the matching
  DLL from its own directory by absolute path (never PATH or cwd), `--isa=baseline|x86-64-v3`
  overrides. **Linux x64** has `Lumice` / `LumiceGUI` plus `lib/liblumice.so` and
  `lib/glibc-hwcaps/x86-64-v4/liblumice.so`; glibc's own loader (≥ 2.33) picks the AVX-512 copy
  with no application code. The engine library is an internal component — its ABI changes freely
  between versions, `lumice.h` does not ship with it. Measured on the reference box: the DLL
  boundary itself costs nothing (100 % / 98 % single / multi-worker against a static build of the
  same tier); the tier gain is 2.31× single- and 1.56× 16-worker on Windows, 2.03× on Linux. Two
  accepted costs: a machine without AVX2 runs the
  baseline engine 10–14 % slower than 4.6.0's static baseline executable (the export table rules
  out link-time optimisation for that DLL), and the Windows zip unpacks to 21 MB. macOS and Linux
  ARM64 packages are unchanged.
- **A config with several `render` entries now runs on the GPU** (#372). Metal and CUDA used to
  serve one renderer only; a multi-lens config on a GPU-preferred window or `--backend` fell back
  to the legacy CPU path, silently. Both backends now accumulate up to four renderers per session
  in one pass — a two-renderer run reaches 88–95 % of a single-renderer run's throughput, 4–19×
  the CPU path it used to fall back to — and a fallback that does still happen (no renderer, more
  than four, a compatibility miss) is reported as `fell_back=true` on the CLI's stats line and in
  the `[BENCHMARK]` JSON, not just logged.
- **The CPU route is faster, and the GUI's first frame arrives sooner** (#378, #382, #386). Four
  changes, each measured on its own: (1) per-ray projection onto the picture moved from the single
  consumer thread onto the simulation workers, which were mostly idle waiting for it — end-to-end
  1.8–2.4× on a 16-core Zen 5 box under WSL2; the gain is a function of how idle the workers were,
  and a 12-core Mac whose workers were already 79 % busy measured 0.98–1.08×. (2) With that wall
  gone, the automatic worker count (`--workers` unset, `num_workers = 0`) on **Windows** becomes
  the full logical core count instead of 10 — 1.07–1.58× on the reference box; Linux and macOS keep
  10, where the re-sweep found no gain. Pass `--workers 10` to get the old count. (3) The GUI builds
  its startup server for the document's backend and warms it with a hidden calibration run in the
  background, joined before anything the user can see: the cold-versus-hot first-frame ratio on
  Windows CUDA drops from 1.58× to 1.03×, the Metal cold first frame by 22 %, the CPU route pays
  nothing. (4) The snapshot's XYZ→sRGB fusion loop — the floor of a hot first frame at 2048×1024
  — runs row-parallel on a small explicit budget of idle physical cores (2 on the CPU route,
  all-but-one on a GPU route), 1.7–2.2× faster than the serial loop. That budget is the deliberate
  size: a first cut on a full pool stole cores from the workers every 20 ms under GUI polling and
  slowed the simulation 16 %; the capped version leaves 1.5–3.2 pp of that on Mac / Linux and none
  on Windows, accepted for the snapshot speed-up.
- **The crystal editor's Axis tab remembers each crystal's last Custom triple** (#373). Clicking a
  preset (Plate / Column …) and then **Custom** again restores the zenith / azimuth / roll
  distributions last dialled into the Custom range for that crystal, instead of the factory Custom
  row. The memory lives for the document session and is cleared by New / Open / Import / Revert.
  Nothing new is stored in the file.
- **Settings ▸ preset library: the zenith *type* of an axis preset is editable, within the
  preset's own accepted set** (#395). For Column / Plate / Parry / Lowitz the Type cell becomes a
  combo listing only the distributions that preset's classifier already accepts (Lowitz also
  `zigzag`); the other presets stay read-only, and every choice still classifies as the same
  preset. The personal-defaults override file gains `presets.axis.<name>.zenith_type` beside
  `zenith_std`; a file without it keeps the built-in type, and `defaults_schema_version` is
  unchanged.

### ⚠️ Breaking Changes
- **The CLI has subcommands, and the `--benchmark` flag is gone** (#368). **Before**: one flat
  flag set; `Lumice -f config.json --benchmark` ran the throughput pass, and `benchmark` runs
  accepted `--workers` / `-o` with a warning that they were ignored. **Now**: `Lumice render …`
  (the implicit default — a bare `Lumice -f config.json …` is unchanged, byte for byte, and
  `Lumice -h`, `render -h`, `benchmark -h`, `analyze -h` are four help pages) and
  `Lumice benchmark -f config.json [--backend …] [-v] [-d]`, each accepting only its own options;
  `--benchmark` exits 1 with a message naming the replacement, and `benchmark --workers` /
  `benchmark -o` are rejected. **What to do**: replace `--benchmark` with the `benchmark`
  subcommand in any script that used it (the repository's own CI legs and `bench_throughput.py`
  were updated); render invocations need no change.

### Fixed
- **The sun and sub-sun no longer change hue as the ray budget grows** (#380, #370). On the CPU
  path a hot pixel's XYZ was accumulated per ray in bare float32; once it held ~10⁶–10⁷ of energy
  each increment sat at rounding scale, the bias differed per channel, and gamut clipping turned
  the skewed ratio into a visible flip — 10 M rays yellow-green, 30 M+ cyan; at 100 M the sun read
  X/Y 0.338 against the exact 0.436 and 18 % too bright. Every accumulator of that shape
  (`internal_xyz_`, the per-class lanes, the exposure anchor, the intensity totals — and the
  `Stats:` line's emitted-energy total, which drifted 0.05–0.12 % over long runs) now sums in
  double and is narrowed once at snapshot; the consumer got faster in the exchange (a compensated
  float sum, tried first, could not meet a 10⁻⁵ oracle and cost more). The GPU paths, which
  accumulate in bounded windows and fold on the host, were never affected.
- **A reopened `.lmc` no longer looks softer than the same document after Run** (#381). The old
  texture stored the preview after exposure and clip as 8-bit sRGB, so the reopened frame was
  filtered on clipped gamma bytes — the sun came back as a blurred blob instead of the hard square
  the live path shows. Fixed by the format change above. Also: a document saved by a version before
  v4 and re-saved without a Run had the sky composited twice on the next reopen; it no longer
  does.
- **CUDA rendered a custom spectrum as its first wavelength only** (#374). Under a discrete
  spectrum the CUDA wavelength pool was cached per scene and never rebuilt for the
  remaining wavelengths of the list, so an equal-weight 560–720 nm scene rendered pure 560 nm —
  green where the CPU and Metal paths render orange. The pool is now rebuilt at every session under
  a non-illuminant spectrum; illuminant mode is unchanged, and a new cross-backend test covers the
  case the battery lacked.
- **CUDA traced one bounce fewer than the CPU and Metal paths** (#382). The CUDA main loop charged
  the entry face against the internal `max_hits` budget, so every path was cut one hit short of
  what the other backends trace. Per-raypath energies on the reference scene now agree within
  0.66 % of the CPU's on every bucket (the worst was +2.84 %).
- **CUDA's image-to-landed energy ratio no longer drifts with the drain window** (#383). The
  device-side float32 XYZ plane accumulated across a 64-batch drain window and its rounding put
  the ratio +0.40 % off the CPU ledger — about 0.006 stop, invisible in the picture but outside the
  cross-backend tolerance once #380 had made the CPU exact. The plane is now folded into a double
  plane every 8 batches; the ratio is identical across window lengths (spread 0.0000 %) at a cost
  of 5–6 % throughput at 2048×1024 and nothing measurable at the canonical 512×256 scenes.
- **"Exclude this raypath" works while the Edit Entry editor is open** (#389). The editor copied
  its pool slot when opened and, in the default Immediate mode, pushed that copy back every frame
  without reading the pool again — so an Exclude from the analysis window either bound a filter
  that the editor unbound the same frame (an orphan slot, plus a spurious reset) or appended a row
  the editor overwrote (a silent no-op that still logged "appended"). The editor now pulls from the
  pool, draws, and pushes back each frame through a field-level three-way merge, keeping the
  user's in-progress edit when both sides moved, in Immediate and Staged alike. Two more faults of
  the same shape found in the census: opening or reverting a document no longer leaves the editor
  open on the old one (under Staged, OK could write the old document's edits into the new one),
  and deleting a card while pick-link mode is armed no longer leaves the link pointing at whichever
  entry slid into the slot.

## [4.6.0] - 2026-09-14

### Added
- **Raypath Analysis: a window that says which raypaths make the light, and how much each
  contributes** (#347, #349, #359, #360, #361, #366). A new **Analysis** button in the Top Bar, next
  to **Colors**, opens an independent, non-modal window. Press **Analyze** and a dedicated,
  non-rendering pass groups every outgoing ray by its complete raypath — root to exit, across
  scattering layers, `3-5` for one crystal, `C1(3-5)` where a layer holds several, layers joined
  root-first by an arrow — and lists each group's share of the total energy, sorted descending,
  with a running **Cumulative %** and a **+/-** noise estimate per row. Three regions: **Whole
  sky**, **In frame** (rays that land inside the picture as currently framed) and **Point** — a
  cone around a marker drawn on the preview itself, placed by dragging it or by **Pick on
  preview**, that follows the view every frame; its **Radius** slider re-sums the result at display
  time, so one Analyze click serves a whole sweep of radii. **P / B / D** regroup the list on hand
  without re-running, the same symmetries the filter editor uses. Select a row and press **Exclude
  this raypath** to turn it into a filter on the crystal, then Run to see the picture without it;
  **Export CSV** writes the list as displayed. The run has its own **Infinite rays** / **Rays(M)**
  budget, ends only on that budget or on **Stop** (which keeps what accumulated), and holds a fixed
  number of distinct raypaths — a greyed **other** row at the bottom carries whatever did not fit,
  with a reported error bound. Analyze needs the document to have shown a picture once but not to
  match it: a list describing a document you have since edited, Run or Reverted is marked stale in
  the window rather than cleared. The pass always runs on the CPU, on every core: a Metal- or
  CUDA-preferred window keeps a standing CPU worker pool that costs nothing while idle. It follows
  the **Adaptive ray allocation** setting below, so a rare raypath on a low-proportion crystal gets
  a far less noisy row (10× on the reference three-crystal scene); for that reason the table shows
  no ray count. Guide: `doc/user-manual/06-raypath-analysis.md`.
- **The C API gains the analysis run** (#347, #349, #360; `LUMICE_API_VERSION` 428 → 437).
  `LUMICE_StartRaypathAnalysis(server, scene, request)` starts a pass on a scene handle directly
  (no prior `LUMICE_CommitScene`), with `LUMICE_RaypathAnalysisRequest` naming the region
  (`LUMICE_RAYPATH_ROI_FULL_SKY` / `_IN_FRAME` / `_CONE`) and the run's own `infinite` / `ray_num`
  budget; `LUMICE_FrameGetRaypathAnalysisInfo` / `LUMICE_FrameGetRaypathAnalysis` read the result
  back off a `LUMICE_ResultFrame` under a symmetry bit set (`LUMICE_RAYPATH_SYMMETRY_P|B|D`), as
  `LUMICE_RaypathHistogramEntry` rows (chain, display string, energy, count, per-ring energy for
  a cone, `error_bound`) plus what the bounded record could not keep as rows (`other_energy`,
  `other_count`, `truncated_chain_count`, `max_row_error`). Alongside: `LUMICE_UnprojectPixel` /
  `LUMICE_ProjectDirection` (pixel ↔ direction under a `LUMICE_AnnotationView`) and
  `LUMICE_GetActiveBackend`. **ABI**: `LUMICE_SimLifecycleResult` gains a trailing `session_kind`
  (`LUMICE_SESSION_RENDER` / `_ANALYSIS`; sizeof 16 → 24, recompile) — the server's own record of
  what kind of run the current session is, so a client predicting the commit's consumer-reuse
  decision no longer keeps a shadow copy. `LUMICE_ServerConfig.num_workers` is no longer ignored on
  the GPU route: it now sizes the CPU analysis pool (0 = physical cores, capped). A non-zero
  `sim_seed` collapses the pool to one worker, so a fixed-seed analysis is bit-identical across
  sessions and across `preferred_backend`.
- **Adaptive ray allocation across a layer's crystals** (#348, #364, #366). A new
  `scene.ray_allocation` config field — `"proportional"` (today's behaviour) or `"adaptive"` —
  decouples how many rays a crystal entry is dealt from how much energy it carries. Under
  `adaptive` the engine deals a layer's rays by a Neyman allocation measured online from the run's
  own batches (`q_i ∝ p_i·√E[e²]_i`, recomputed every batch on every backend, CPU, Metal and CUDA
  alike) and weights each ray by `p_i/q_i`, so the expected picture and `emitted_energy` are
  unchanged while the per-pixel noise is minimised. The case it was built for: three prisms each
  behind a single-raypath `filter_in` at proportions 100 / 100 / 0.2, where the rare path's 120°
  halo skirt used to be built from ~1/2600 the hits of the 98° halo and read as pure grain — its
  relative pixel noise drops ≈10× at the same ray count, the 144° ring is untouched, total landed
  energy within +0.15 %. Throughput cost on a single-crystal scene: −0.2 % Metal, −1.7 % CUDA.
  In the GUI it is a document field that **new documents default to `adaptive`**; the switch
  lives in **Settings** (not on the Simulation panel — after trying many configurations the
  algorithm behaves stably enough not to need a panel toggle), and an `.lmc` saved before the
  field existed, or a core JSON imported without it, lands on the GUI default. The CLI default
  stays `proportional`, so every existing config renders as before. C API:
  `LUMICE_SceneSetRayAllocation(scene, LUMICE_RAY_ALLOCATION_*)` (`LUMICE_API_VERSION` 437 → 438, a
  pure append — no struct or ABI change).
- **A fifth overlay family: circles of constant angular distance from the lens centre** (#357,
  #362, #363, #365). The axis-referenced twin of the sun-centred circles: a framing and calibration
  aid that stays put on the canvas while the view is turned — the fov/2 circle must be inscribed in
  the short edge, so it also checks a lens setting at a glance. Config, `.lmc` and exported JSON
  carry it as `grid.view_dist` / `grid.view_dist_line` (default on) / `grid.view_dist_label`
  (default off), shaped exactly like the `angular_dist` three; absent keys leave the family off,
  so a document written before this release renders unchanged. The CLI composites it between the
  sun circles and the horizon outline. In the GUI both ring families share one collapsed
  **Angular Distance from...** section under the Overlay table, one row each — **Sun** and **Lens
  Center** — with colour, `Line`, `Label` and an angle-list fold apiece; new documents start the
  Lens Center list at `{22, 46, 90}` (an empty default made "works" and "broken" look the same),
  and the fold's presets are split by family (Sun `{9, 22, 28, 46}`, Lens Center `{22, 46, 90}`).
- **`LUMICE_RenderParam` gains `view_dist[]` / `view_dist_count` / `view_dist_line` /
  `view_dist_label`; `LUMICE_AnnotationRequest` gains `view_dist_deg` / `view_dist_count`** (#357;
  `LUMICE_API_VERSION` 438 → 439, both appended at the end of their struct — `LUMICE_RenderParam`
  sizeof 4904 → 6452, `LUMICE_AnnotationRequest` 128 → 144, recompile against the new header; both
  structs now carry an exact-size `static_assert`). Labels come back with kind
  `LUMICE_ANNOTATION_VIEW_DIST` (4). Same zero-initialisation caveat as the other three line
  switches: the JSON default of `view_dist_line` is *on*, so a zeroed struct asks for no lines even
  with a full angle list. There is deliberately no reference-direction field — the centre is the
  view's own forward, independent of `lens_shift` by construction.

### Changed
- **Release packages use the CPU and GPU they land on, without moving the support floor** (#346).
  One download, the choice made on your machine. **Linux x64** ships every executable twice —
  `Lumice.baseline` (x86-64-v1, as before) and `Lumice.x86-64-v4` (AVX-512) — behind a CPUID
  launcher installed under the unchanged names `Lumice` / `LumiceGUI`, which picks the variant the
  CPU supports (`--isa=<level>` overrides); measured 1.99× on a Zen 5 desktop. **Windows x64** does
  the same with `.baseline.exe` (MSVC) and `.x86-64-v3.exe` (clang-cl, AVX2+FMA — MSVC gains nothing
  from `/arch`, clang-cl gains 2.23×, and v4 adds nothing on top), covering every Haswell+/Zen1+
  desktop; on a machine without AVX the launcher falls back to baseline. The **CUDA** fatbin now
  carries native `sm_120` (RTX 50 series), so first launch no longer JIT-compiles from PTX
  (1.87 s → 0.22 s); the PTX floor stays `compute_61`. macOS and Linux ARM64 packages are unchanged.
- **The GUI's ray budget reaches 10¹¹ rays** (#354). The `Rays(M)` slider — on the Simulation panel
  and in the analysis window — now spans `0.1 … 100 000` million on a logarithmic track, so the low
  end still resolves to 0.1 M while the top reaches 100 000 M; the input box takes any value
  directly. Display format changes from one decimal to six significant digits. `.lmc` and exported
  JSON fields are unchanged.
- **A `lens` with neither `fov` nor `f` now runs with a per-type default instead of exiting** (#355).
  The docs always promised a default; the CLI exited with code 4. It now uses 90° (30° for `globe`),
  logs a warning naming the default, and renders. Nothing to do for a config that states either
  field. While there, `doc/configuration.md` now says what the code always did: `lens.fov` is the
  angle across the **short edge** of the frame, not the diagonal.
- **The Overlay panel's `Angular Dist.` row moves into a collapsed section, and Reference Points
  gets an All row** (#362, #363, #365). The main Overlay table keeps three rows (horizon, elevation,
  longitude); the sun circles now sit as the **Sun** row of the new **Angular Distance from...**
  section beside the Lens Center row, collapsed on a new document (its open state is saved with the
  document). In **Reference Points** the header-bar `All` / `None` / `⋯` buttons are gone; the
  marker table's first row is an **All** family row in the same six columns — `Line` / `Label` are
  tri-states derived from the six entries (a square when mixed; click turns all on unless all are
  already on), `Alpha` binds the shared marker alpha, the fold holds the marker radius. With the
  section folded there is no longer a one-click all/none. Nothing new is stored: `.lmc` and
  exported JSON are unchanged.

### ⚠️ Breaking Changes
- **An equidistant fisheye lens stated by focal length now renders at the documented field of
  view — twice the old one** (#358). `fov = 2d/f` is what `doc/configuration.md` states, what the
  forward projection puts at the short edge, and what the other five lens families compute; only
  the `fisheye_equidistant` row lacked the factor 2, so a config saying `f: 12` rendered 57.30°
  instead of the documented 114.59°. **Before**: half the documented angle. **Now**: the documented
  angle, in the CLI and the GUI importer alike (they share the one conversion). **What to do**: a
  config that states `f` for a `fisheye_equidistant` or `dual_fisheye_equidistant` lens and was
  tuned to the old picture should double its `f` (or state `fov` instead); configs stating `fov`,
  and `.lmc` files, are unaffected.

### Fixed
- **A fixed `sim_seed` now reproduces on the second and later runs of one server** (#349). On the
  CPU backend, each worker's own generator — wavelength draw, crystal shape and orientation,
  scattering choices — was seeded once at construction and never again, so the first run of a GUI
  window (or of a C API server) traced the seed's stream and every later run continued from
  wherever the previous one had stopped: two analyses of the same scene, same seed, differed in
  total energy by 4–7 %, and a second Run with a fixed seed was not the picture of the first. The
  generator is now re-seeded at every run's entry, as the GPU backends already did; `sim_seed = 0`
  is unchanged.
- **Deleting a layer no longer silently repoints a colour class at another layer** (#361). A colour
  class in the Colors panel that names a layer by index kept the old index after a layer above it
  was deleted, and when the next layer down happened to reuse the same crystal it passed every
  check and coloured the wrong rays. Refs to later layers now shift down with the deletion; a ref
  to the deleted layer itself is marked dangling rather than reused.
- **Importing a config whose lens states `f` no longer ignores it** (#355). The GUI importer read
  only `fov`, so a focal-length lens came in at the default field of view with no warning; it now
  converts `f` with the same six-family formulas the CLI uses (a value outside the formula's domain
  warns and falls back to the type default). A `globe` lens imported without `fov` used to get 90°
  where the CLI gives 30°; both sides now share one default. Export still writes `fov` only.
- **`intensity_factor: 0` no longer wipes the grid from a CLI render** (#355). The zero-energy early
  return had its own copy of the annotation compositing and it had drifted; there is one now, and
  the annotation layer at intensity 0 is byte-identical to the one at 1.
- **CUDA's landed-energy total no longer reads 1.74 % low against the CPU's** (#356). One
  single-precision atomic add per exit, accumulated across a ~2 M-exit window, systematically
  dropped small weights — a deterministic bias, not noise, and one the cross-backend parity tests
  were blind to. Each warp now reduces in registers first and the host folds per-layer readbacks
  in double; the image-to-landed ratio moves from +1.74 % to −0.003 % of the CPU's on every probed
  scene. (A smaller, scene-dependent cross-backend difference that sits in both ledgers alike
  remains and is tracked separately.) Also on CUDA, the host root-generation fallback
  (`LUMICE_DISABLE_DEVICE_GEN=1`) rendered an all-black frame — its first layer never uploaded the
  per-ray shape table — and renders again.
- **Em/en dashes and `›` / `»` in GUI text no longer render as `?`** (#349). The body font's glyph
  ranges now cover General Punctuation.

## [4.5.1] - 2026-09-10

### Added
- **Print mode: ink laid on paper, for a halo on a light background** (#337, #343). A white or
  pale background used to erase the halo entirely. Light is *added* to the background and clamps
  at white, so with a white sky every pixel was at the ceiling before any ray energy arrived —
  while the grid and overlay lines, which are blended rather than added, stayed perfectly visible,
  so the result read as a failed simulation rather than a colour choice. No foreground colour can
  fix that under an additive operator, so the fix is a second operator. `render.tone` chooses it:
  `screen` (the default, and byte-for-byte what every existing config rendered) or `print`, under
  which accumulated radiance becomes a neutral ink density laid on `render.paper` (a new field,
  default white): `D = 11·log10(1+e)`, `out = paper·10^(-D)`, so a white page can go dark. Print is
  greyscale by construction — hue is given up on purpose, since "ink absorbs the complementary
  colour" would make white-light features such as parhelic circles vanish on white paper — so a
  print reads like a drawing and its arcs are told apart by position and shape. In the GUI the
  Display panel's `Mode` switch selects it and the ground-colour row becomes `Paper Color`. Because
  ink owns the colour channel under `print`, four things that colour pixels are mutually exclusive
  with it and say so instead of silently doing nothing — the background photo overlay, raypath
  colouring, `ray_color`, and per-family annotation colours: the CLI logs one warning per field it
  will not read, and the GUI greys the control with the reason. Overlay text labels are ink too
  (#343 closed the one path — the GUI's ImGui-drawn labels — the first cut missed, so under Print
  every label was still drawn in its family's hue beside a black line). A contrast-headroom notice
  guards the degenerate end of *each* operator through one shared predicate: a `screen` background
  within a few 8-bit levels of white, or a `print` paper within a few of black, both render a blank
  picture from a configuration that looks reasonable — the CLI warns at commit, the GUI shows an
  inline notice with a one-click repair (`Switch to Print` / `Reset paper to white`). `.lmc` and
  exported JSON round-trip both fields.
  **ABI**: `LUMICE_RenderParam` gains trailing `tone` / `paper[3]` (`LUMICE_API_VERSION` 426 → 427,
  appended so every existing field keeps its offset; `sizeof` grows, recompile against the new
  header). A zero-initialized `tone` is `LUMICE_TONE_SCREEN`, the operator this API has always
  used — but `paper`'s JSON default is white while a zeroed struct names black paper, which under
  `print` is an all-black page. Set it, or go through JSON.
- **An eyedropper for Sky Color that samples the background photo** (#334). Next to the Sky Color
  swatch, a pipette enters a picking mode in which the preview shows the photo alone — render,
  auxiliary lines and lens border are suppressed, so what you see is what you get — and a colour
  chip follows the cursor until you click. Sampling the *sky* of the photo is the point: the photo
  blend is `background·(1−α) + render·α`, so the closer `background` is to the photo's own sky
  colour, the less the photo is washed out and the more the halo comes through as pure increment.
  The button is greyed, with the reason, while the photo is hidden or none is loaded.
- **A config can now ask for a grid family's numbers without its lines.** (#323) The parallels, the
  meridians and the sun's angular-distance circles each gain a line switch of their own —
  `grid.elevation_line`, `grid.longitude_line`, `grid.angular_dist_line`, all defaulting to true, so
  every existing config renders exactly as before. Previously only the horizon could be asked for
  text without a line; for the other three, "do not draw me" could only be said by removing their
  angles, which removed their labels too. The GUI's exported config follows suit: turning grid or
  circle **lines** off while leaving their **labels** on used to drop the numbers from the CLI
  render with no warning, and now exports exactly what the preview shows.
- **`LUMICE_RenderParam` gains `elevation_line` / `longitude_line` / `angular_dist_line`** (#323)
  (`LUMICE_API_VERSION` 425 → 426, appended at the end of the struct — recompile against the new
  header). Note the defaults run the other way from every other annotation flag: the JSON default is
  *on*, so a zero-initialized struct asks for no lines even when it carries a full angle list. Set
  the three fields, or go through JSON.
- **`LUMICE_ConvertMillerIndexToWedgeAngle` — one place to ask what Miller indices mean.** (#336)
  New C API function returning the wedge angle *and* a verdict on the indices themselves: valid, "no
  cone this side", "not enough indices yet" (so a UI can call it on every keystroke without owning a
  rule for when a row is finished), or invalid, with the offending slot named where one slot is at
  fault. No `LUMICE_API_VERSION` change — a new function, no struct or ABI change.
- **The wedge-angle dropdown takes custom Miller indices.** (#336) Below the four built-in presets
  the Crystal editor's Upper A / Lower A dropdowns now carry a row of index boxes in the same
  `{h,k,i,l}` notation the preset labels use, so a face the table does not offer — `{3,0,-3,1}`, say
  — can be asked for by name instead of converted to degrees by hand. The angle updates as you type
  and is only written when you press Apply, so a triple being typed through never lands
  half-finished. `i` is shown, not typed: it is `-(h+k)` by definition, and deriving it means the
  four numbers can never contradict each other. Indices that name no buildable face are refused with
  the reason spelled out and Apply greyed — a non-zero `k` (a second-order pyramidal face this
  crystal model cannot express), a negative index, an h:l ratio outside the buildable range, and `h
  = 0`, which says "no pyramidal cap on this side" and belongs in the pyramid height rather than in
  an angle. Nothing is stored: the dropdown writes the angle and no Miller indices enter the
  document.
- **The Settings panel keeps the wedge angles you use.** (#336) A new region under Settings >
  Presets saves crystal faces by their Miller indices, and everything saved there is offered in the
  Crystal editor's Upper A / Lower A dropdowns from then on, across restarts. The add row is the
  same `{h,k,i,l}` control the dropdown carries, refusing the same triples for the same stated
  reasons. Entries are stored as indices rather than as degrees, so a saved face keeps naming the
  same face if the ice constants are ever corrected; a preset has no name of its own for the same
  reason — the indices are the name. The four built-in presets are unaffected and cannot be deleted:
  your list is added to them, and a triple they already cover is not saved twice. Nothing is written
  until you press Save, and closing the panel discards the change. A file edited by hand can hold a
  face that names no buildable cone; the panel shows that row with a warning and a live delete
  button rather than hiding it, and loading one says which entries it dropped and why.

### Changed
- **The CLI no longer rounds every render up to a whole second** (#324). The output loop used to
  wait out its 1 s poll interval *before* checking whether the simulation had finished, so a
  100-ray render and a 6,000,000-ray one both took 1.05 s and every render's wall time was a
  whole-second staircase. It now checks first and waits only if there is something to wait for;
  a 20k-ray render measures 1.02 s → 0.04 s, and the results file and stats are written no more
  often than before. (The test suite does not get proportionally faster — under a parallel run the
  waits already overlapped — so this is a latency change for a person at the terminal, not a CI
  one.)
- **The Display panel's Rendering rows are regrouped and renamed** (#338). The rows now read
  `Resolution` ‖ `EV Anchor` / `EV` / its read-out ‖ `Mode` / ground colour / warning, so the EV
  read-out sits under the value it reports instead of two rows away. The ground-colour row is one
  control with two faces — `Sky Color` (with the eyedropper) under Screen, `Paper Color` under
  Print — because the renderer reads only one of the two fields in each mode, so one of two
  permanently shown controls was always dead; both fields keep their own values, `.lmc` keys,
  Settings rows and Revert baseline, and switching modes back and forth changes neither. Three
  labels: `Tone` → `Mode`, the `ev_mode` selector's `Mode` → `EV Anchor` (the same word as
  `anchor_l99_sky`), `Paper` → `Paper Color`.
- **Importing a core/CLI config into the GUI now warns about the keys the GUI deliberately does
  not support** (#328). A non-zero `sun.azimuth`, `render[0].lens_shift` or `scene.geom_clock` in
  an imported JSON used to be dropped without a word — a hand-written `azimuth: 30` rotated the
  whole picture by 30° in the CLI and by nothing in the GUI, with no hint why. All three now
  raise the same import-warning popup the reader already uses for a complex filter it cannot hold.
  This is a boundary, not a gap: the GUI fixes the sun's azimuth at 0 and the CLI keeps the
  freedom; the change is that the boundary now speaks.
- **The "layer produces no rays" notice reads the weights that actually reach the engine** (#320).
  It used to fire only when every crystal in a layer was excluded; a layer whose crystals were all
  included with `Weight` 0 is the same engine configuration byte for byte and was not reported.
  The notice now covers both, and names both controls.
- **`upper_indices` / `lower_indices` are now judged rather than partly ignored.** (#336) These
  arrays used to be read only when they held exactly three entries, and only entries 0 and 2 were
  looked at, so three kinds of mistake passed silently: a four-index array — `[1,0,-1,1]`, the
  notation users actually write — fell through entirely and left the default 28° looking like a
  stated value; a non-zero second index was dropped, rendering `[1,1,2]` as `[1,0,2]`'s 46.756°
  instead of the 31.545° it names (a shape this crystal model cannot build at all); and a negative
  index produced a negative angle whose cone then vanished from the render with nothing said. Each
  of these now leaves the wedge angle at its default **and logs a warning naming the array and the
  reason**. Applies equally to the CLI, the C API and the GUI's own reader, which had each kept a
  copy of this conversion. In the GUI the report is also an import-warning popup rather than a line
  in the log panel alone, matching every other downgrade the document reader performs: the angle a
  refusal leaves behind is a default the document never stated, and nothing on screen distinguishes
  it from one the document did state.

### ⚠️ Breaking Changes
- **`LUMICE_ComputeAnnotationOverlay` is removed; `LUMICE_ComputeAnnotationAnchors` replaces it**
  (#342, `LUMICE_API_VERSION` 427 → 428). Gone with it: `LUMICE_ReleaseAnnotationOverlay`, the
  `LUMICE_AnnotationOverlay` struct (its `drawable` / `horizon` / `elevation` / `longitude` /
  `angular_dist` masks and the `zenith_*` / `nadir_*` fields), and the `zenith_nadir` and
  `want_labels` fields of `LUMICE_AnnotationRequest` — that struct's layout changes, so every
  caller recompiles. The old call rasterized the auxiliary lines into width×height masks on the
  CPU and was documented as "not a per-frame call"; its one interactive consumer, the GUI preview,
  answered by freezing every line for the duration of a camera drag (the `Fixed` entry below). The
  lines are level sets of three world-space angle fields, which any renderer can evaluate from the
  direction it already has, so the new call answers only what a renderer cannot derive locally —
  where along each curve its label sits, and where each named marker lands — in tens of
  microseconds, with nothing in it proportional to the canvas, and is designed to be called every
  frame. `LUMICE_AnnotationLabel`, `LUMICE_AnnotationMarkerPoint`, `LUMICE_AnnotationView`, the
  `LUMICE_ANNOTATION_*` constants and the error contract are unchanged; the CLI renderer is
  unaffected, since it composites through core in-process and bakes the same masks it always did.
  **What to do**: a C/FFI caller that drew the masks draws the curves itself from the same three
  angle fields (the preview shader's `blendAnnotationColor` and core's `annotation_overlay.cpp` are
  the two reference evaluations) and takes text and marker positions from
  `LUMICE_ComputeAnnotationAnchors` / `LUMICE_ReleaseAnnotationAnchors`; ask for the poles through
  `marker_ids` (`LUMICE_ANNOTATION_MARKER_ZENITH` / `_NADIR`) rather than the removed switch.
  No JSON, `.lmc` or rendered-image change.
- **`[0,0,l]` now means "no pyramidal cap on this side", not 28°.** (#336) ⚠️ Behaviour change for
  existing configs: a crystal whose `upper_indices` or `lower_indices` starts with 0 (and states no
  explicit `upper_wedge_angle` / `lower_wedge_angle`) previously rendered a 28° cone on that side
  and now renders a plain prism end. 28° was never a stated value — it was the field's default
  showing through — and every other part of the engine already read a leading 0 as "no cone". Add an
  explicit `upper_wedge_angle: 28.0` to keep the old picture.

### Fixed
- **The preview's auxiliary lines follow the camera every frame again** (#342). Since 4.5.0 the
  horizon, elevation/longitude grid and sun angular-distance circles were rasterized by core into
  a mask and refreshed only after the view had held still, so during a drag or zoom they froze
  where they were and jumped into place on release — while the lens border, which never took that
  path, kept tracking. They are now evaluated per fragment in the preview shader from the same
  level-set definition the CLI rasterizes, so they move with the picture; measured over twelve
  consecutive frames of view change, the old path was up to 342 px off, the new one matches the
  analytic position. The line profile is the same hard set the CLI draws (no antialiasing on
  either side), so the picture at rest is unchanged.
- **A config exported from a dual-fisheye view now draws its discs the size the screen shows**
  (#342). The GUI's export wrote `overlap: 0.0872` — the value it uses to *sample its own source
  texture*, not a property of the picture — and the CLI drew each disc 4% smaller than the preview
  did. The export now writes `0`; a JSON file already saved keeps its old value and renders as
  before, and re-exporting from the GUI picks up the fix.
- **On CUDA, a run whose first layer has every weight at zero no longer poisons the GPU backend
  for the rest of the run** (#320). The reported shape — run once with all population weights at
  0, give one a weight, and get ten-plus seconds of garishly over-saturated colour — was the GPU
  backend silently dropping to the CPU: an all-zero layer skipped the per-crystal loop that
  records the kernel timing events, the unchecked timer reads then left a sticky CUDA error behind,
  and the next run's first kernel-launch check read that error and blamed the launch. The
  fallback then kept the GPU's batch size, so every CPU batch carried a single wavelength, which is
  where the colour came from. All three links are fixed. Should the backend genuinely stop
  mid-run, the GUI now says so in a warning instead of only getting slower, batches queued at the
  GPU's size are dropped rather than traced one wavelength at a time, and the CPU continues at its
  own batch size.
- **Deleting an entry or a layer while the editor is open no longer rewrites a different entry**
  (#319). In the default Immediate editing mode the Edit Entry window binds its target by index,
  and deleting an entry *above* it left the index in range but pointing at the next entry down,
  whose crystal and filter were then overwritten with the deleted entry's contents once per frame
  — the beta report of "the card below gets closed" was that card's contents being replaced and
  its label renumbered. The binding now follows its entry down on a delete above it, closes on a
  delete of the entry itself, and the same holds for deleting a layer above the bound one.
- **A malformed raypath row in a `.lmc` is refused instead of silently reinterpreted** (#329). A
  row like `3--5` (or `-3-5`, `3-5-`, or one naming a face that does not exist) used to load as
  `{3, 5}` — a plausible path the user never wrote — because the load path never ran the syntax
  check the editor runs. The earlier 4.1.14 / 4.2.0 editors let such a row be typed and saved, so
  this reaches real files. The row is now dropped on load, logged, and reported in the same popup
  the open dialog already uses for other downgrades.
- **A `Run` you press is never dropped by the auto-commit backpressure gate** (#325). The gate
  that keeps the 70 ms auto-commit from re-submitting while a run's first batch is still in
  flight applied to the `Run` button too, so pressing it within 500 ms of the previous run, before
  that batch had landed, discarded the whole commit — "I pressed Run and nothing happened". A
  user-initiated run is exempt; the gate still governs automatic commits.
- **Under Print, the photo drag and zoom gestures no longer act on a photo that is not on
  screen** (#338). Print suppresses the background photo overlay, but the gesture handlers still
  reported the photo as visible, so dragging the preview moved an image the frame did not show.
  One predicate now decides both whether the photo is drawn and whether it can be handled.
- **The wedge-angle preset dropdown named crystals it did not draw.** (#336) Its four entries
  carried hand-transcribed angles with the Miller ratio inverted, unchanged since they were first
  written: `{2,0,-2,1}` set 47.300° where that face is at **14.886°**, `{1,0,-1,2}` set 14.700°
  where it is at **46.756°**, and `{1,0,-1,1}` set 28.000° for **27.996°**. Picking one built a
  crystal that was not the one the label named. The angles are now computed from the indices, so the
  label and the number cannot disagree again. ⚠️ Every config saved by picking one of these presets
  keeps its stored angle — the old number is still there and still renders what it always did;
  re-pick the preset to take the corrected value.
- **`{1,0,-1,0}` has left the preset list; `{1,0,-1,3}` (57.912°) takes its place.** (#336)
  `{10-10}` is a prism face and has no wedge angle at all, so its 90.000° was not a rounding error
  but a category one. What it produced was a plain prism — reachable, then and now, by setting the
  pyramid height to 0, which is where "no cone on this side" belongs.

## [4.5.0] - 2026-09-06

### Added
- **Lens border ring for fisheye projections** (#283). Overlay gains a `Lens Border` row (colour +
  toggle, off by default) that draws the projection's own image-circle boundary — equal-area,
  equidistant, orthographic and all four dual-fisheye variants — so a halo that does not fill the
  frame no longer looks indistinguishable from the black surround outside the lens's valid domain.
  `linear`, single-lens `fisheye_stereographic`, `rectangular` and `globe` are unaffected: the first
  three already fill the frame at every reachable field of view, and `globe` is excluded as a
  product choice despite having a bounded image circle of its own.
- **GUI background colour reaches the picture** (#286). The preview, the three PNG exports
  (screenshot / dual-fisheye / equirectangular) and the frame baked into a saved `.lmc` now all
  paint the configured background colour behind the halo — previously only the CLI did, so the GUI
  colour picker moved and nothing on screen changed. The colour is composited additively in linear
  RGB before the sRGB transfer curve, which makes a pixel carrying no halo energy render as exactly
  the sRGB triple the picker showed; it is painted only where the lens actually images sky, so the
  black surround outside a fisheye's image circle stays black.
- **Raypath-colour (composite) display honours the background colour** (#286). With raypath
  colouring on, the picture now carries the same background as with it off — previously the
  composite was baked server-side with a black surround, so toggling colouring changed the
  background out from under the user.
- **Two new C API entry points for the background colour** (#286, ABI additions, non-breaking):
  `LUMICE_SetCompositeBackground(server, background_linear)`, a display-time push shaped exactly
  like `LUMICE_SetCompositeExposure` (no epoch bump, no re-simulation; all-zero is an algebraic
  no-op, so a caller that never calls it sees byte-identical composites), and
  `LUMICE_XyzToSrgbUint8WithBackground(...)`, the existing `LUMICE_XyzToSrgbUint8` with an additive
  linear-RGB background composited before the final clamp and gamma.
- **`ev_mode`** (#287, #299) — a first-class choice between two exposure anchors, reaching core
  `RenderConfig`, the C API, `.lmc` documents and CLI JSON. `"absolute"` anchors to the energy the
  light source EMITTED, so two renders at the same EV are directly comparable. `"relative"` (the
  DEFAULT) anchors to the P99 radiance of a fixed, full-sky reference buffer built for the scene —
  the same anchor the GUI preview has always used — so it does not depend on which view, lens,
  `visible` clip or output resolution a particular render asks for; `ray_num` still co-determines
  it, since the anchor is a statistic over the accumulated simulation. A config with no `ev_mode`
  key, or a misspelled value, renders `relative`. On the composite (raypath-colour) path the same
  field selects between the participating-pixel self-anchor and the mono path's absolute scale,
  sharing one scalar rather than re-deriving it.
  **ABI**: `LUMICE_RenderParam` gains a trailing `int ev_mode` (`LUMICE_EV_MODE_RELATIVE` = 0,
  `LUMICE_EV_MODE_ABSOLUTE` = 1); `LUMICE_API_VERSION` moves 415 -> 416 (the same step also removes
  `opacity`, below). See Breaking Changes below for what selecting each mode does to an existing
  config's brightness.
  The GUI's own auto-EV anchor calculation moves into core alongside this, as two new pure C API
  functions with no ABI-breaking half: `LUMICE_ComputeP99Y` (the P99 statistic itself, with an
  optional coarse-grid downsample) and `LUMICE_ComputeEvAuto` (the stops-and-clamp arithmetic on
  top of it) — so the GUI and any other consumer share one implementation of the anchor instead of
  each carrying their own copy.
- **`LUMICE_RawXyzResult.emitted_energy`** (#287, C API, ABI addition): the total spectral energy
  the light source emitted into a snapshot — the quantity `absolute` mode normalizes by. A raw
  total, unlike the neighbouring per-pixel `snapshot_intensity`, and a different measurement, not a
  rescaling of it, since one counts what went in and the other what landed. A consumer reproduces
  the renderer's own absolute scale as `intensity_factor * kNormScale * total_pixels /
  emitted_energy`. Occupies pre-existing alignment padding, so `sizeof(LUMICE_RawXyzResult)` is
  unchanged.
- **Core-side annotation layer**: the CLI renderer can now draw every auxiliary line and marker the
  GUI preview draws, from one shared implementation instead of two (#292, #305). A `render[]` entry
  can ask for parallels (`grid.elevation`), meridians (`grid.longitude`, new), circles of angular
  distance from the sun (`grid.angular_dist`, renamed from `grid.central` — see Breaking Changes), a
  front-hemisphere clip (`front`, new), text labels for each of those families
  (`horizon_label` / `grid_label` / `angular_dist_label`, new), and — generalizing the existing
  zenith/nadir ring into a named list — up to six sky-direction markers (`grid.markers`: zenith,
  nadir, sun, subsun, anthelion, antisolar), each independently switched, coloured and drawn, with a
  matching `[Look At ▾]` view preset in the GUI's View group. All of this previously existed in the
  GUI only, or not at all in this generalized form; an exported config now reproduces it. New C API:
  `LUMICE_ComputeAnnotationOverlay` / `LUMICE_ReleaseAnnotationOverlay` (pure, side-effect-free
  geometry and label anchors for one view), `LUMICE_ResolveAnnotationMarkerDirection` (a named
  marker as a world direction, for pointing the camera at it rather than finding its canvas
  position), and `LUMICE_ResolveSunHorizonDirection` (the sun's azimuth carried down to the
  horizon, for the same View-preset use).
  **ABI**: a series of `LUMICE_RenderParam` field additions across this arc — `elevation_grid`
  becoming rendered, `longitude_grid`, `zenith_nadir`, `front`, the three `*_label` switches, and
  `markers` / `markers_count` / `markers_opacity` / `markers_radius_px` — every one appended so
  existing fields keep their offsets, and every one opt-in: a zero-initialized struct draws none of
  them, matching what a config with no `grid` object already rendered. `zenith_nadir` and the
  `.lmc` `overlay_zenith_nadir_*` keys keep working unchanged; where both `zenith_nadir` and a
  non-empty `markers` list are present, `markers` wins. `LUMICE_API_VERSION` moves 416 -> 421 for
  the `render[]` fields above (#292); the marker generalization (#305) later resumes this same
  counter at 423 (after the two `LUMICE_RawXyzResult` additions below take it there), moving it
  423 -> 424 for the underlying named-direction table (`LUMICE_AnnotationMarkerPoint` and the
  `LUMICE_ANNOTATION_MARKER_*` ids, all appended at each struct's physical end) and 424 -> 425 for
  `markers[]` itself — 425 in total, matching `HEAD`.
- **`LUMICE_RawXyzResult.anchor_l99_sky` and `.axis_solid_angle`** (#299, C API, ABI additions):
  the two quantities a consumer needs to reproduce the `relative`-mode scale itself —
  `anchor_l99_sky` is the P99 radiance of the fixed full-sky reference buffer (identical on every
  row of one call), and `axis_solid_angle` is the solid angle this renderer's own on-axis pixel
  subtends: `scale = intensity_factor * TargetWhiteToLinear(135) / (axis_solid_angle *
  anchor_l99_sky)`. `anchor_l99_sky` grows the struct (64 -> 72 bytes) — a caller that was not
  recompiled hands the API a shorter buffer; `axis_solid_angle` then lands in the padding that
  growth leaves behind, so it does not grow the struct a second time. `LUMICE_API_VERSION` moves
  421 -> 422 for the first field, 422 -> 423 for the second (the annotation-layer entry above
  continues the count from here to 425).
- **CLI `--workers N`**, and a matching GUI personal default (#314). Both front ends previously left
  worker count at its zero-initialized automatic default; `--workers` now lets a user pick it
  explicitly (rejected outright, not silently clamped, if it is not a positive integer), and the
  GUI Settings panel can save a preferred value the same way it saves other personal defaults. See
  Breaking Changes below for the new automatic default this doesn't override.
- **GUI "Use GPU" can be saved as a personal default** (#311). Previously the checkbox reset to
  legacy CPU on every launch even after an explicit choice; it can now be saved via Settings like
  other personal defaults. The factory default is unchanged (CPU), and a saved GPU preference on a
  machine with no GPU backend available is silently ignored by the existing runtime fallback.

### Changed
- **Cylinder crystal height can go as low as `1e-4`**, down from `0.01` (#301) — the GUI slider's
  floor was far above core's actual `h > 1e-5` acceptance, so this range was reachable by editing a
  config by hand but not from the slider. Several sliders' display formats are also corrected
  (`axis` fields, `sun.diameter`) where the digit shown did not change finely enough to track the
  slider's own step size, making the control look frozen mid-drag.
- **Legacy CPU backend throughput improved via reduced allocation churn** (#303). A per-batch
  working buffer was reallocated on every batch; it is now reused for the worker's lifetime,
  measured to cut large allocations from roughly 17,000 to about a dozen in one run. Measured
  throughput gain ranges from +2.4% to +159.5% across two machines, worker counts and scenarios
  (largest at 16 workers on a 16-core machine); peak memory dropped 57-61% in the same runs. Output
  is bit-identical — no `GetUniform()` call sites were added or removed.
- **The renderer-count-exceeded error names the actual count and the limit** (#294). Loading a
  fifth `render[]` entry used to fail with a bare `error code 3`; the CLI now reports `config has 5
  "render" entries, exceeding the limit of 4`. The limit itself (4) is unchanged.

### ⚠️ Breaking Changes
- **`LUMICE_RenderParam::opacity` is removed** (#286). `render[].opacity` is no longer parsed from
  JSON either. The field had no drawing consumer anywhere in the tree since the first commit —
  setting it changed nothing — and had no GUI counterpart. `LUMICE_API_VERSION` moves 415 -> 416,
  the same step that adds `ev_mode` above.
  **What to do**: drop the assignment from C/FFI callers and recompile; an existing JSON config
  that still sets `"opacity"` keeps loading (unknown keys are ignored). This is a different field
  from `LUMICE_GridLine::opacity`, which is untouched. The GUI's own mirror of the field
  (`renderer.opacity`, in Settings and in `.lmc`) is removed with it — a `.lmc` written by an older
  build still opens.
- **Display normalization gains an absolute anchor, and the CLI's own denominator changes to use
  it by default** (#287). The renderer's scale used to divide by the energy that LANDED on a
  pixel — a quantity that moves with the scene (add a filter, or narrow the lens, and the image
  silently re-brightened by whatever was removed), which made two renders at the same EV
  incomparable. The `ev_mode` field (see Added) now picks the denominator: `absolute` divides by
  the energy the source EMITTED, fixed by the light source and the ray budget alone; `relative`
  (the default) is described under Added, and its own migration is covered by the entry below.
  **What to do**: rendering with `ev_mode: absolute` produces a darker image than the old CLI
  behavior, by exactly `landed_fraction` (energy landed / energy emitted), a per-scene constant
  independent of `ray_num` — negligible for a full-sphere view (-0.038 .. -0.002 stop), around a
  stop for a 90-120 degree lens (-0.67 .. -1.25), and up to -10.47 stops behind a filter or at high
  `ms_prob`. Raise EV to taste; a caller can also compute the exact shift from
  `LUMICE_RawXyzResult`'s `snapshot_intensity` and `emitted_energy` without re-deriving anything.
  Cross-lens comparability is not claimed: two projections still differ by a per-projection
  solid-angle constant. `kNormScale` (0.08) is unchanged — full-sphere `landed_fraction` medians
  0.980, so re-deriving it would move full-sphere scenes by only +0.029 stop against the cost of
  every reference image. Separately, an undersampled scene darkens as `ray_num` grows under either
  denominator (measured slope ~ -1.03 for both) — an honest Monte-Carlo estimator property, not
  something this change introduces; see `doc/rendering/ev-pipeline-architecture.md` §7.4 before reporting it
  as a regression.
- **`relative` mode now anchors to the same fixed reference buffer the GUI has always used,
  instead of to the render's own output** (#299). The CLI's `relative` implementation (above)
  anchored to the P99 of the view actually being rendered — dependent on its lens, `visible` clip
  and output resolution — where the GUI anchored to a full-sky buffer built independently of any
  of those. This was a bug in the CLI implementation rather than a second definition of
  `relative`; the two anchors now agree, algebraically, on one formula both front ends evaluate.
  **What to do**: every existing `ev_mode: relative` config (the default) re-renders at a
  different brightness — measured across a calibration corpus, from -2.02 to +2.55 stops. Two of
  the shifts are intentional and worth knowing rather than raising EV to undo: a narrow field of
  view no longer auto-brightens relative to a wide one, and changing `sim_resolution` (or,
  interactively in the GUI, resizing the preview) no longer changes the picture's brightness.
  `absolute` mode is unaffected — it was already anchored independently of the render's own output.
- **`render[].grid.central` is renamed to `render[].grid.angular_dist`** (#292), and the matching
  `LUMICE_RenderParam` fields to `angular_dist` / `angular_dist_count`. The old name never said
  what the number is (the angular distance from the sun). `grid.central` keeps loading as an alias
  forever (the new key wins if both are present), so no existing JSON config is rejected.
  `LUMICE_API_VERSION` moves 416 -> 417 — a source-compatibility break only: `sizeof` and every
  field's offset are unchanged, so a caller that does not name the field directly is unaffected.
  **What to do**: a C/FFI caller naming the struct field, or using a designated initializer for it,
  fails to compile until renamed to `angular_dist[_count]`; recompile. No JSON change is required
  unless you want to adopt the new key name.
  Separately, and with no ABI half: a config carrying `grid.central` (now `grid.angular_dist`) or
  `grid.elevation` entries used to have them parsed, validated and round-tripped without ever being
  drawn — the CLI draws both now (see the annotation-layer entry under Added), so a config that
  already set either one renders differently from before.
- **Automatic CPU worker count is capped at 10** (#314), down from the machine's full physical
  core count. Measured across two machines (16-core and 12-core) and two scenarios, throughput
  peaked at 10 workers regardless of core count, so adding more only bought scheduling overhead —
  as much as +61.6% throughput recovered by capping on the 16-core machine.
  **What to do**: nothing, unless you were relying on this project defaulting to more than 10
  workers on a many-core machine — pass `--workers N` (CLI) or set the personal default (GUI, see
  Added) to opt back into a higher count; an explicit value is honoured verbatim and is not subject
  to the cap.

### Fixed
- **A crash on selecting one of the last three lens types** (#289). `kLensTypeJsonNames[]` had only
  8 entries for 11 `LensType` values, with no `static_assert` to catch the mismatch, so serializing
  a document with `Fisheye Orthographic`, `Dual Fisheye Orthographic` or `Globe` selected read past
  the array — a SIGSEGV in the observed build, and on another build potentially a silently
  corrupted lens type written to the saved file. Reachable via Save, opening Settings, or saving a
  user default. The array is now complete and `static_assert`-guarded, and an unrecognized stored
  value falls back to `linear` with a visible notice instead of silently defaulting.
- **A raypath like `3-5,1-2` silently computed the wrong path instead of being rejected** (#284).
  `,` was the raypath separator before `-` replaced it years ago, and survived undocumented as a
  read-compatibility fallback; typing it in the GUI's raypath field normalized `3-5,1-2` into
  `3-5-1-2` — a single four-face path where the user meant two separate three-face paths — with no
  validation error, since every face number involved happened to be legal. The editor now rejects
  raypath text containing `,` with a message naming the correct separators (`-` within a path, `;`
  between paths); a `.lmc` written before this fix is migrated automatically on load (comma -> `-`
  within each raypath token; `entry:`/`exit:` face-list commas are untouched), with a log entry per
  document that needed it.
- **An exported config could describe a different picture than the one on screen** (#288). The
  GUI's export path shared its config-building code with the path that commits a scene to
  simulate, but only `intensity_factor` and `ev_mode` were actually filled in for export — lens
  type, field of view, view pose, `visible`, resolution, background colour and the horizon toggle
  were all left at their internal simulation defaults instead of the values on screen, and in the
  horizon case this meant an exported document could draw a line the user had explicitly turned
  off. The export path is now filled in field by field from the same GUI state the preview reads
  (three necessary conversions — camera roll, background colour space, resolution — are documented
  at their call sites), checked by a new same-document, two-renderer-path comparison test
  (`test/gui/parity/test_gui_cli_export_parity.cpp`). A config front-clipped (`front`) had no core
  equivalent at the time this shipped and is rejected on export with a warning rather than being
  silently mis-encoded; #292 (below) later gives `front` a real core field, replacing that
  placeholder. A GUI ray-tint control that never had any effect (changing it re-simulated but
  altered no pixel) is removed as part of the same cleanup.
- **GUI preview brightness for non-equal-area projections did not match the CLI** (#290, #296). The CLI
  bins per-pixel energy directly onto its target lens (a genuine camera measurement, `~ L*Ω_p`);
  the GUI's preview shader resamples a fixed equal-area texture without multiplying by the target
  lens's own per-pixel solid angle, so for any lens whose solid angle is not constant across the
  frame — every projection except the equal-area family — the two disagreed by up to 0.79x at
  frame centre and 1.35x at the edge (measured, `linear`, 160 degree FOV). The preview shader now
  applies that lens's relative illumination, so non-equal-area GUI previews gain the natural
  vignetting the CLI already had; equal-area previews are pixel-identical (their solid angle is
  constant, so there was nothing to add). A same-cycle regression this introduced — the saved-`.lmc`
  and composite (raypath-colour) preview paths correctly showed the new vignetting live but lost it
  after Save -> Open, because those paths bake an 8-bit texture that never carried it — is fixed
  together with it: `.lmc` and the composite bake now store plain radiance (no background, no
  vignetting), and both are applied uniformly at display time, so what a document shows after
  reopening matches what it showed when saved. A `.lmc` file saved before this fix keeps rendering
  without the vignetting on reopen, since the background colour it would need to subtract back out
  was already irreversibly baked into its pixels.
- **Fisheye renders were clipped to a 90-degree hemisphere regardless of the lens's own field of
  view** (#291). Core computed content only for angles up to 90 degrees from the view axis for four
  of the five single-lens fisheye variants, while the GUI preview's own domain check allowed up to
  180 degrees; a lens configured for a wider field of view showed correct sky in the GUI preview and
  a black ring past the 90-degree radius in the CLI. Core's domain is now widened per lens to match:
  equal-area and equidistant to the full 180 degrees, stereographic to 179.5 degrees (its radius
  formula diverges exactly at 180); orthographic is intentionally left at 90 degrees, since past
  that point its own radius formula folds back on itself and stops being invertible. The
  dual-fisheye family already matched the GUI at 180 degrees and is unaffected.
- **Three further CLI rendering behaviors did not match the GUI preview** (#297): a `rectangular`
  render honoured only the camera's azimuth, silently ignoring any configured elevation or roll; the
  `visible` hemisphere clip was applied only to single-lens renders, so a dual-fisheye, rectangular
  or globe renderer left the large majority of its nominally hidden pixels still carrying energy;
  and the forward energy-binning pixel-center convention differed by half a pixel from the
  convention the render-domain mask and viewport already used. All three are now aligned with the
  GUI and with each other. An existing config using a `rectangular` lens with non-zero elevation or
  roll, or any lens combined with `visible: upper`/`lower` outside the single-lens family, renders
  differently (and correctly) as a result; the pixel-center change is a sub-pixel shift.
- **GUI preview showed a faint double image straddling the horizon in dual-fisheye scenes** (#302).
  A pixel-binning convention change had updated the render-domain mask and the viewport but missed
  a third place using the same convention — the preview shader's own source-texture sampling —
  which doubled an existing half-texel offset already contributed by bilinear filtering. The two
  fisheye source discs sample with opposite-signed offsets, so the error mixed pixels from two
  different points in the sky into the equator overlap band, visible as a roughly 0.26-degree-wide
  horizontal ghosting band a few degrees above and below the horizon. CLI renders were unaffected
  (no resampling step there).
- **Screenshot export silently dropped overlay text labels by default, and drew them at half size
  on a Retina display** (#304). A separate, unsaved "Include Overlay in Screenshot" toggle defaulted
  to off and controlled only the text, while overlay lines exported unconditionally — so the
  exported PNG usually had grid lines with no numbers next to them, despite the menu item's name
  implying an all-or-nothing choice. Separately, the export path hardcoded a 1:1 device-pixel ratio
  when placing label glyphs (while getting label position right), so on a 2x Retina display exported
  text rendered at half the size it appeared on screen. Both are fixed by rendering the screen
  preview and the export from one shared off-screen path (image, lines and labels together, at the
  actual output device-pixel scale); the separate toggle no longer exists — turning labels off is
  now the same Overlay-panel switch that already controls the on-screen preview.
- **A batch of traced rays could be silently dropped under a rare scheduling stall** (#300). The
  server published a batch of ray data to the consumer thread *before* recording it in its own
  pending-batch counter; if the producer thread was preempted for as little as 0.2-1 ms between
  those two steps, the consumer could see the batch (with the counter still reading zero), discard
  it as unexpected, and the counter's later increment left no trace that anything had been lost.
  Affects the CLI and the GUI equally. The counter now increments before the batch is published, so
  the ordering that made this possible no longer exists.
- **A `--benchmark` run could report a physically impossible throughput** (#312), typically when
  `ray_num` was smaller than the internal drain quantum. In that case no internal "steady" sample
  window ever formed, and the benchmark's fallback path could end up dividing the full ray count by
  however long it took the poller to next observe the run go idle — a quantity that measures poll
  latency, not trace time — producing rates of several hundred million rays/second on a run that
  took milliseconds either way. The fallback now divides by the run's actual wall-clock duration
  instead, a true (if conservative) lower bound.
- **A CLI overlay text label could be cut in half at the edge of a narrow field of view** (#310).
  The GUI already clamped a label's position to stay fully inside the viewport; the CLI renderer
  drew the raw anchor `LUMICE_ComputeAnnotationOverlay` returned, which for a curve entering the
  visible area at the frame's edge is exactly the edge itself. Both front ends now share one
  clamping implementation (`src/util/label_viewport_clamp.hpp`).
- **A hit-loop buffer overflow could crash the legacy CPU backend at small dispatch sizes** (#314).
  `LUMICE_DISPATCH_RAY_NUM` at or below 32 crashed deterministically in multi-scattering scenes; a
  hit-loop buffer's sizing left zero headroom for one code path's fan-out, corrupting the heap. The
  buffer's capacity contract is now a single owner with an explicit precondition check.
- **Reference-point markers were mirrored on `rectangular` renders, and their section header could
  steal a click meant for a marker beneath it** (#305). The screen-position conversion the markers
  share with overlay labels had an inverted vertical axis specifically for the `rectangular` lens —
  invisible until this change, since the previous zenith/nadir-only pair is symmetric under that
  flip and so could never show it; and the "Reference Points" section header was missing a flag that
  let a click reach a widget drawn on top of it. Also, a marker's name-to-ring spacing on a HiDPI
  display was off by the display's own scale factor, since a device-pixel radius was being added
  directly to an already-logical-space anchor point.

## [4.4.3] - 2026-08-30

### Added
- **The background photo can be panned and zoomed** (#275). A reference photograph no longer has
  to be pre-cropped to match the simulated frame: three new document fields drive an offset and a
  scale, reachable both as sliders and as a direct gesture on the canvas (Alt/Option + drag to
  pan, Alt/Option + wheel to zoom — the same modifier on every platform). The transform is folded
  into the image's UV mapping, so it costs nothing at render time and round-trips through `.lmc`.
- **Crystals can be excluded from a run without deleting them** (#276). Each crystal card gains a
  participation toggle, which is what people were doing by hand by dragging a population's weight
  to zero — a lossy workaround, since it destroyed the weight they wanted back. The flag
  round-trips through `.lmc` and is carried by Duplicate.
- **Crystals can be given a name** (#282). The crystal card's identity is now an editable name
  rather than a position in the list, so a scene with several populations stays readable after
  they are reordered, and the Colors panel refers to them by that name.
- `LUMICE_IsDApplicable` (C API, ABI addition): asks whether a crystal's axis distribution admits
  the D symmetry short-cut, from the same core predicate the simulator uses. Added so the GUI's
  hint and the engine's behaviour cannot drift apart; see the roll fix below (#278).

### Changed
- **The GUI has a designed visual language** (#271, #279). It shipped with Dear ImGui's stock dark
  theme and the built-in 13-pixel bitmap font, neither of which anyone had chosen. There is now a
  proportional font (Roboto Medium, embedded at build time — no system font dependency), a
  deliberate palette, a quantized spacing and corner-radius rhythm, and three semantic colours
  (good / warning / destructive) used consistently instead of per-call-site literals. This changes
  the look of every panel; nothing about what the controls do changes.
- **The Overlay auxiliary-line controls are a table** (#277, #280). The stack of per-line control
  groups became six aligned columns with a per-row expander for the angular-distance settings, so
  the same properties on different lines read across rather than having to be found in each group.
  Drag fields show a resize cursor while they are being dragged.
- **The row-end label column is aligned** (#281). Labels that follow a control on the same row were
  each spaced by their own call site, so they started at slightly different x positions down a
  panel. They now share one owner and one gap value.
- **Windows release binaries link the C runtime statically** (#269). `CMP0091` was declared but not
  in effect, so the published Windows build linked the MSVC runtime dynamically and failed to start
  on a machine without the matching redistributable installed. It is now genuinely static, as the
  release was always meant to be.

### ⚠️ Breaking Changes
- **A config that omits a required field is now rejected instead of quietly filled in** (#265).
  Several loader paths used to record an error and then carry on with a value they picked for you:
  a crystal missing `id` or `type`, a colour class missing `color`. These now reject the offending
  entry rather than guessing. Two other cases still load, but say out loud what was chosen —
  `light_source.spectrum` and `lens.type` when absent, and a shape distribution object missing
  `type`.
  **What to do**: a config that loaded before and now reports a rejected crystal or colour class
  was already not describing what you meant — the missing key is named in the message; add it.
  Colour-class `z_order` is now kept compact at the source, so a class dropped for a missing colour
  no longer leaves a hole in the ordering.
- **Exporting over an existing config file asks first** (#265). Export used to overwrite silently;
  it now names the file and waits for a confirmation.
  **What to do**: nothing, unless you script the GUI's export — an unattended run that relied on
  the silent overwrite will now stop at the prompt.

### Fixed
- **A full-sphere render ignored the crystal's roll** (#278). The full-sphere fast path took a
  rotational-symmetry short-cut that is only valid when the roll distribution really is a uniform
  full turn, but the condition it tested looked only at the axis direction and was structurally
  blind to roll — so a scene with a constrained roll silently rendered as if it were unconstrained.
  The condition now covers roll, and it lives in core as the single owner both the engine and the
  GUI hint read (`LUMICE_IsDApplicable`, above).
  Related, and the reason it went unnoticed: a non-linear slider dragged to its end point landed a
  hair short of the exact boundary, so "uniform over a full turn" was true at one pixel of travel
  and false at the next, switching sampling paths with nothing on screen to say so. Slider end
  points now snap to the exact boundary.
- **A scaled-down background photo aliased** (#274). The photo was uploaded without mipmaps and
  sampled bilinearly, so shrinking it to fit the viewport undersampled the image and produced
  crawling detail. It now uses mipmaps with trilinear filtering.

## [4.4.2] - 2026-08-11

### Added
- **Sampling density in the status bar** (#237). The status bar now reports how many distinct
  crystal geometries and how many orientations a run has drawn, next to the ray count — the two
  numbers that say whether a randomized scene is actually being sampled or is repeating one draw.
- **`LUMICE_GetDrainStatus`** (C API, ABI addition) (#251). Reports whether the consumer has
  drained everything the simulation produced, so a caller can tell "the run finished" from "the
  run finished and every batch has reached you". The GUI uses it to decide when a preview may
  self-pause; without it, a completed run could sit with unconsumed batches while the display
  called itself done.

### Changed
- **A `.lmc` load that fails leaves the open document alone** (#262). A failed load used to leave
  the application holding a partly-replaced document.
- **A blank filter row states nothing, rather than matching everything** (#262). An OR row with no
  raypath entered was lowered into a match-all clause, which made the whole filter match every ray
  — the opposite of what an empty row reads as. Blank rows are now dropped when the filter is
  built. Note the two are genuinely different: an empty raypath *array* in a core config still
  means "every ray", and that is unchanged.
- **The GUI's diagnostics reach the log before the window does** (#252). The GLFW / OpenGL / font
  initialisation messages are emitted through the logger, and the log sinks are installed before
  those stages run — so a launch that dies during startup now leaves its reason in the log panel
  and in the file sink instead of on a console that the Windows build has already closed.
- **`LUMICE_IsLegalFace`, `LUMICE_IsShapeScalarApplicable` and `LUMICE_ShapeScalarSyncKeyName`
  reject an unrecognised crystal kind** (#252) instead of treating it as `LUMICE_CRYSTAL_PYRAMID`.
  They answer their own negative (`0`, `0`, `NULL`). A caller passing one of the two documented
  enumerators is unaffected.

### ⚠️ Breaking Changes
- **The result-reading API is now an acquire/release handle** (#250). The six getters that returned
  borrowed pointers into the server's mutable cache — `LUMICE_GetRenderResults`,
  `LUMICE_GetRawXyzResults`, `LUMICE_GetCompositeResults`, `LUMICE_GetRawXyzAndCompositeResults`,
  `LUMICE_GetStatsResults`, `LUMICE_GetCachedStats` — are **removed**. `LUMICE_API_VERSION` moves
  414 → 415.
  **Before**: you called a getter, got a pointer, and had to finish reading it before the next
  snapshot overwrote the buffer underneath you — a contract nothing enforced, and which was
  violated twice in this codebase's own history, the second time confirmed by AddressSanitizer as a
  use-after-free.
  **Now**: `LUMICE_AcquireResultFrame` gives you a reference-counted, immutable frame; you read it
  through `LUMICE_FrameGetRender` / `_FrameGetRawXyz` / `_FrameGetComposite` / `_FrameGetStats`, and
  return it with `LUMICE_ReleaseResultFrame`. The frame stays valid for as long as you hold it, and
  a later snapshot publishes a new frame rather than rewriting yours.
  **What to do**: wrap each former getter call in an acquire/release pair and read through the
  corresponding `LUMICE_FrameGet*`. Release every frame you acquire — a held frame keeps its buffers
  alive.
- **`scene.scattering[].prob` is now required** (#257). It used to default silently. A layer that
  omits it is rejected at parse time.
  **What to do**: write the key. A single-layer scene that relied on the default should state
  `"prob": 1.0`.
- **An object-shaped axis slot must state its `type`** (#257). `{"mean": ..., "std": ...}` with no
  `type` used to be filled in with a per-slot default, differently for `zenith`, `azimuth` and
  `roll`. It is now rejected.
  **What to do**: add `"type": "gauss"` (or `uniform`, `zigzag`, `laplacian`) to the slot. A bare
  number (`"zenith": 30`) is still a fixed value and is unaffected.
  Documented alongside it, unchanged in behaviour but previously unwritten: an *absent* `axis`
  object means one fixed orientation, whereas an `axis` that omits `azimuth` / `roll` means those
  rotate freely over the full turn. The two "missing" cases are not interchangeable.

### Fixed
- **A finite low-ray simulation could finish without ever showing a picture** (#240). The preview's
  quality gate held frames back until enough rays had accumulated; a run whose whole budget was
  below that bar reached COMPLETED with the gate never satisfied, so the preview stayed empty for a
  run that had in fact finished. The final frame of a completed generation now goes to screen
  regardless.
- **The status bar showed the previous run's statistics after a restart** (#244). The server's
  cached statistics survived Stop, so a freshly restarted run displayed the old numbers — plausible
  ones, which is why it was hard to notice. Statistics now carry the generation they belong to and
  are ignored when that generation is stale.
- **The preview could show old pixels stamped with the new generation** (#246). During a restart
  window, a texture payload could be materialised from content produced before the restart and then
  labelled with the current generation. The payload is now materialised only once its content is
  known to belong to the generation it claims.
- **Revert discarded view changes it did not count as changes** (#254). Revert and the predicate
  that decides what counts as a modification were working from two different field lists, so Revert
  threw away renderer edits that had never made the document look modified. Both now read one list.
- **Preview drag moved by a fixed number of pixels regardless of lens** (#258). Dragging the
  preview panned by a constant, so the same gesture moved a narrow linear view by a sliver and a
  full-sky fisheye across the horizon. The gain now follows the lens's angular resolution at the
  cursor.
- **A settings slider did not commit when the drag ended off the control** (#262).
- **A core config with a scattering layer missing `proportion` loaded at ~1% of its intended
  share** (#255). The GUI filled the absent key with `1.0` while core's own parser seeds `100.0` on
  the same 0–100 scale, so a layer that should have been an equal partner was loaded at a hundredth
  of its weight. (Since #257 the key is required outright; this fixes what a file written before
  that loads as.)
- **Closed-form pyramid crystals could be structurally invalid** (#256, #260). Introduced in 4.4.0,
  the closed-form pyramid mis-assigned faces at a collapsed apex (every cone face was recorded at
  the apex point, whether or not its plane passed through it), and could lose its basal face or
  silently collapse near the apex; a `prism_h == 0` solid was not capped. Its tolerances also
  carried a unit-of-measure assumption, so the same shape scaled up or down was judged differently.
  Tolerances are now purely scale-relative, and vertex merging has a lateral ruler rather than a
  single absolute one.

## [4.4.1] - 2026-07-29

### Added
- **Shape-scalar sync groups** (#228). Shape scalars can be declared to share one random draw per
  crystal instance, so a randomized crystal can stay symmetric — the six `face_distance` values
  drawing together rather than independently, for example, which is the difference between a
  randomly sized hexagon and a randomly lopsided one. Declared per crystal in the config and
  editable in the crystal modal's property table.
- **A user-level defaults layer for the GUI** (#231, #234). Personal preferences — a favourite
  lens, a retuned axis preset — can be saved to a `user_defaults.json` in the OS user-config
  directory and are then applied to every new document on that machine, without turning one
  person's habit into everyone's factory default. It is a **GUI-only file**: it is never read by
  the CLI and never sits next to a scene config. The `Settings` panel edits it as a table of keys
  with their current, origin and source values, alongside an editable axis-preset library, and
  writes the file exactly once, when Save is pressed — closing any other way discards the edits.
  Two new command-line switches control it: `--user-config <dir>` points at a specific directory,
  `--no-user-config` ignores the layer entirely.
- **Orientation count reported as its own statistic** (#232). See the ABI note below.
- **Five C API queries for the crystal shape/axis JSON schema** (ABI additions) (#228, #230):
  `LUMICE_ShapeScalarSyncKeyName`, `LUMICE_ShapeWedgeAngleKeyName`, `LUMICE_ShapeIndicesKeyName`,
  `LUMICE_AxisScalarKeyName` and `LUMICE_IsShapeScalarApplicable`. The key spellings and the
  which-scalar-applies-to-which-kind table had been written out once in core and again in the GUI;
  they are now asked for rather than repeated, so the two cannot drift.

### Changed
- **GUI startup and OpenGL diagnostics go through the logger** (#227). Messages that used to be
  written straight to stderr now reach the GUI's log panel and its file sink like everything else.
  On Windows this is the difference between visible and invisible: the GUI closes its console at
  startup, so those messages previously went nowhere at all.

### ⚠️ Breaking Changes
- **`LUMICE_Config` is removed; configuration goes through the opaque `LUMICE_Scene`** (#224).
  `LUMICE_API_VERSION` moves 410 → 414 over this release.
  **Removed**: the `LUMICE_Config` value struct itself, `LUMICE_ParseConfigString`,
  `LUMICE_ParseConfigFile`, `LUMICE_ConfigToJson`, `LUMICE_CommitConfig`,
  `LUMICE_CommitConfigFromFile`, `LUMICE_CommitConfigStruct`, `LUMICE_ConfigCreateColorClasses`,
  `LUMICE_ConfigReleaseColorClasses`, `LUMICE_ConfigReleaseCompositions`, and the C++ RAII header
  `lumice_config_scope.hpp`. There is no shim and no alias.
  **Before**: a ~118 KB value struct passed by value, with inline fixed-capacity arrays that put a
  hard ABI ceiling on how many crystals or filter clauses a scene could hold, and hand-managed
  side allocations for colour classes and filter compositions.
  **Now**: build a scene with `LUMICE_SceneCreate` and the `LUMICE_SceneAdd*` / `LUMICE_SceneSet*`
  calls (or read one with `LUMICE_SceneFromJson` / `_FromJsonFile`), then hand it to
  `LUMICE_CommitScene`. `LUMICE_SceneToJson` serialises it back; `LUMICE_SceneClone` and
  `LUMICE_SceneDestroy` manage its lifetime. Capacity ceilings are enforced by the build API rather
  than baked into a struct layout.
  **What to do**: replace `LUMICE_CommitConfig(server, json)` with
  `LUMICE_SceneFromJson` + `LUMICE_CommitScene` + `LUMICE_SceneDestroy`; replace struct-filling code
  with the corresponding `LUMICE_SceneAdd*` calls. The colour-class and composition release calls
  disappear with the struct that owned them.
- **`LUMICE_CrystalParam` gains a trailing `int sync_group[LUMICE_SHAPE_SCALAR_COUNT]`** (#228),
  alongside ten new `LUMICE_SHAPE_SCALAR_*` index constants. This is an append — every existing
  field keeps its offset — but `sizeof` grows, so a caller that was not recompiled hands the API a
  shorter struct. Recompile against the new header. All-zero means "no grouping", the previous
  behaviour.
- **`LUMICE_StatsResult` gains a trailing `orientation_num`** (#232), the count of distinct crystal
  orientations sampled. `sizeof` grows from 24 to 32 bytes, so a caller passing an array of the old
  struct to `LUMICE_GetStatsResults` would have each element written past its end. Recompile against
  the new header.
  Why it is a separate number and not a rescaling of `crystal_num`: shape and axis are drawn
  independently, and on the commonest halo setup — a fixed shape under a random axis — the geometry
  count is 1 no matter how richly the orientation was sampled. Expect it to be far larger than
  `crystal_num`, and do not compare it across backends: the CPU and GPU routes sample at different
  densities, which is exactly what the number exposes.
- **`crystal_num` / `Stats: crystals=N` redefined** (#229; no ABI change — same field name and
  type): the value is now **how many distinct crystal geometries the run actually sampled**, not
  how many crystal objects it built. A scene with no random shape distributions reports exactly its
  (scattering layer × entry) count regardless of `ray_num`; give a shape a distribution and the
  count rises with the geometries actually drawn. Previously the value tracked the batch schedule
  instead of the scene — sweeping the dispatch grain alone moved it by two orders of magnitude, and
  a randomized scene reported the same number as its fixed-shape twin.
  **Expect the reported number to drop sharply** for fixed-shape scenes (e.g. 785 → 5 on a
  5-population 20k-ray scene, or 60 → 5 on the default multi-worker CLI); that is the fix, not a
  regression. The value is now independent of `num_workers` and of the dispatch grain — the
  fixed-shape part of a scene is counted once from the committed config rather than once per worker
  per batch — but remains non-comparable across backends (CPU samples per ray-group, the GPU
  K-shape clock is off by default). See `doc/interfaces/c_api.md` and the contract block on
  `TraceBackend::GetLastBatchStochasticCrystalSampleCount`.
  **What to do**: nothing in code — the field name and type are unchanged. Do not compare a
  `crystals=N` recorded before this release with one recorded after; they count different things.

## [4.4.0] - 2026-07-25

### Added
- **Crystal shape randomization, end to end** (#221, #223). Every shape scalar — `height`,
  `prism_h`, `upper_h`, `lower_h` and each of the six `face_distance` values — can now carry a
  distribution instead of a single number, so a population can vary in size and proportion the way
  real crystals do rather than being 10 000 copies of one solid. The crystal modal presents all of
  them in one uniform property table (value, distribution type, spread), so the fields read the
  same way whichever one is being randomized.
- **A GPU K-shape pool, opt in through `scene.geom_clock`** (#213, #217, #218). The GPU backends
  built one crystal shape per batch, which caps how many distinct geometries a randomized scene can
  reach. `geom_clock` sets how many rays share one sampled shape: `0` (the default) keeps today's
  behaviour, and a positive K builds a pool of shapes per batch instead. Accepted in the config as
  `scene.geom_clock`, and on the C API as a field on the same record. Out-of-range values are
  rejected at parse time rather than clamped, so a sweep cannot quietly run at a K it was not
  asked for. Affects the Metal and CUDA backends only.
- `LUMICE_API_VERSION` (C API): the header now states its own ABI version, encoded as
  `major*100 + minor`, so an integration can `static_assert` against it rather than inferring
  compatibility from a release number.

### Changed
- **Crystal geometry is computed in closed form** (#214, #215, #216). The geometry pipeline used to
  derive planes, reconstruct vertices, group them into faces, triangulate, and then recover the
  face grouping and face numbering back out of the triangles — rebuilding, with numeric tolerances,
  information it had known exactly one step earlier. Each of those rebuilds needed a tolerance, and
  each tolerance had produced its own defect (missing faces on extreme wedges, wrong face numbers,
  degenerate solids). The hexagonal crystal family is now generated directly from its planes as a
  closed-form representation. Same crystals, same config; what changes is that a shape near a
  degenerate boundary is now decided by an exact construction rather than by whether a residual
  landed on one side of an epsilon.
- **Randomized-geometry runs are substantially faster** (#219). The triangle mesh is gone from the
  hot path: entry-face sampling now consumes the closed-form polygon faces directly, and a triangle
  mesh is built only on demand for export. Measured on the same machine and session, at 64 rays per
  sampled shape: Metal 13.7 → 18.1 M rays/s (+32%), CUDA 19.0 → 60.5 M rays/s (3.19×). Scenes with
  fixed shapes are unchanged — they barely construct geometry, so there was nothing there to cut.
- **A negative `face_distance` is a valid value** (#206). It used to be folded to its absolute
  value, which silently turned a negative draw from a distribution into a positive one and hid the
  whole negative domain from the geometry pipeline. A negative distance shifts that plane past the
  origin and still describes a valid convex crystal as long as each opposite pair sums positive.
  Heights are still folded — a negative height has no meaning independent of orientation.

### ⚠️ Breaking Changes
- **`LUMICE_AxisDist` is replaced by `LUMICE_Distribution`, and the crystal shape scalars become
  distributions** (#221). `LUMICE_CrystalParam`'s layout changes; callers must recompile.
  **Before**: `LUMICE_AxisDist { int type; float mean; float std; }` on the three axis slots, and
  plain `float` for `height`, `prism_h`, `upper_h`, `lower_h` and `face_distance[6]`.
  **Now**: one `LUMICE_Distribution { int type; float center; float spread; }` used for all of
  them. The fields are renamed because their meaning is per type — `center`/`spread` hold a mean and
  a standard deviation for `GAUSS`, an interval midpoint and full width for `UNIFORM`, an amplitude
  for `ZIGZAG`, a scale for `LAPLACIAN` — and a new `LUMICE_DIST_NO_RANDOM` type carries a fixed
  value with the spread unused.
  **What to do**: recompile; rename `mean`/`std` to `center`/`spread`; wrap each former scalar shape
  field as `LUMICE_Distribution{ LUMICE_DIST_NO_RANDOM, value, 0 }` to keep the old behaviour.
  `upper_wedge_angle` / `lower_wedge_angle` stay bare floats.
- **`LUMICE_GetCrystalMesh` no longer takes a server or a JSON string** (#214).
  **Before**: `LUMICE_GetCrystalMesh(LUMICE_Server*, const char* crystal_json, LUMICE_CrystalMesh*)`.
  **Now**: `LUMICE_GetCrystalMesh(const LUMICE_CrystalParam*, unsigned long long sample_seed,
  LUMICE_CrystalMesh*)` — it builds the mesh from the parameters you already hold, with no server
  and no round trip through JSON, and takes a seed so a randomized crystal's mesh is reproducible.
  A crystal the geometry gate rejects yields an empty but valid mesh rather than an error.
  **What to do**: drop the server argument, pass the `LUMICE_CrystalParam` you already built
  instead of serialising it, and pass a seed (any fixed value reproduces one draw). Callers that
  only had the JSON must parse it into a `LUMICE_CrystalParam` themselves, or go through
  `LUMICE_SceneFromJson` — see the v4.4.1 entry.

### Fixed
- **A randomized `face_distance` could crash the simulator** (#206). Vertex merging used a fixed
  absolute tolerance, and on a hexagonal corner where four planes nearly coincide — common for a
  `face_distance` drawn around gauss(1, 0.5) — the per-triple residuals landed right at that
  threshold, so one geometric corner survived as several distinct vertices. The resulting
  over-vertexed solid left face records partly initialised and the process segfaulted (measured 4
  crashes in 20 runs on the reported config; 0 in 40 after the fix). The tolerance is now relative
  to the crystal's own scale, and any mesh that still fails a closed-manifold check is replaced by
  an empty crystal that contributes no rays instead of a corrupt one.
- **A pyramid with a randomized `face_distance` crashed on Metal** (#208). Face records were
  allocated at one stride and then counted at a smaller one, so the crystal's copy and move
  constructors computed their offsets from the smaller count and pointed into the wrong part of the
  allocation — a wrong face normal on the CPU, and a wild read during upload on Metal. Allocation
  and count are now derived from the same single pass.
- **The CUDA backend ignored crystal-shape randomization** (#209). Its RNG was reset on every
  session start, collapsing the per-batch shape stream to a constant prefix, and the device-side
  geometry pool was reused across sessions even for a stochastic scene. A randomized run therefore
  produced results bit-identical to a fixed-shape control — the randomization was silently doing
  nothing. Deterministic scenes keep their build-once fast path.
- **Filters collapsed under strong randomization on the GPU backends** (#220). The face-numbering
  table was shared across crystal instances, so with a pool of differing shapes a filter read face
  numbers belonging to a different crystal and matched nothing. Each instance now carries its own,
  on both Metal and CUDA. An all-degenerate crystal pool is tolerated rather than asserted on.

## [4.3.6] - 2026-07-16

### Changed
- **Filter clauses can go far larger** (#202). The OR-clause / AND-term ceiling for a raypath
  filter's boolean expression — 16 / 8 on the host API, 8 on the GPU backends — is raised to 4096
  for plain filtering (a scene that only narrows which rays render, with no coloring involved). A
  scene that wants a large sum-of-products expression over many raypaths no longer has to fit it
  under the old ceiling. The 64-class limit on `raypath_color`'s component mask is unchanged by
  design — widening it would be an always-on cost paid by every scene, for a "more than 64
  distinguishable colors" need nobody has asked for.
- **A GPU color scene that exceeds an internal cap now says so in the GUI** (#204). Three
  GPU-only limits — symmetry groups per slot, OR-summands per color predicate, and the number of
  color classes — used to degrade silently, visible only in the log. All three now surface as a
  warning in the GUI the moment a scene crosses them.

### ⚠️ Breaking Changes
- **`raypath_color`'s default composite mode changes from `dominant` to `painter`** (#199).
  `dominant` picks one winning color class per pixel by brightness — a discontinuous choice that
  flickers between classes wherever two classes' brightness is close, and can render a dim class's
  contribution as pure black wherever a brighter class overlaps it. `painter` is redesigned as a
  proper Porter-Duff alpha-over blend (`alpha = min(brightness, 1)`), which composites overlapping
  classes smoothly instead of a hard winner-take-all.
  **What to do**: a scene that depends on the old winner-take-all look should set `"mode":
  "dominant"` explicitly; `dominant` itself is unchanged, and so is `additive`.
- **`LUMICE_ComplexComposition` becomes a pointer-and-count** (#202). Its sub-clause array —
  introduced as an independent, fixed-size pool by the Complex filter's flat reference encoding
  in 4.3.4 — is replaced by a heap-allocated buffer managed through `Create`/`Release` calls, the
  same pattern `raypath_color` established in 4.3.5, and what makes the 4096-clause ceiling above
  possible without inflating every config on the stack.
  **What to do**: recompile against the new header; build a Complex filter's sub-clauses through
  the new `Create`/`Release` API instead of a fixed-size array.

### Fixed
- **Changing the view, lens projection, or hemisphere no longer restarts the simulation** (#195).
  Dragging the preview, switching between linear/fisheye/rectangular/globe, or flipping the
  upper/lower-hemisphere crop are purely how the GUI reprojects an already-rendered frame — the
  simulator always produces the same full-sky data — but a regression counted them as
  "configuration changed," which popped the changed-config prompt and, in infinite-rays mode,
  restarted the run on every commit interval.
- **The Metal preview could look frozen while dragging a slider** (#197). Every commit rebuilt the
  Metal pipeline state from scratch (~100-150ms), which took longer than the 70ms commit interval,
  so a continuous drag kept restarting the simulator before its first batch of rays ever landed —
  the ray count stayed at zero for the whole gesture. Metal's pipeline objects are now cached for
  the process's lifetime, and a commit is deferred until the previous run's first batch has
  actually produced rays (or a 250ms timeout, so a heavy scene doesn't stall the UI indefinitely).
- **GPU-rendered colors could bleed into the next batch** (#198). On Metal and CUDA, a per-ray
  color-class mask carried from one multi-scattering layer to the next was supposed to be cleared
  at the start of every batch, but the clear was accidentally gated behind a test-only flag that
  production rendering never set. A scene large enough to need more than one dispatch batch could
  therefore have an earlier batch's colors leak into a later one's first layer, producing a
  visibly different dominant color between the CPU and GPU backends on the same scene (observed up
  to 7× off on one color class).

## [4.3.5] - 2026-07-14

### Added
- **Per-raypath color classification** (#182, #184, #188, #190). Rays can now be classified into
  named color classes and rendered with a distinct color per class, driven by a new
  `raypath_color` config array and a GUI "Colors" window. Each class is defined by one or more
  placement-scoped predicates — a single component, an OR of several, an AND across layers, or an
  entire crystal via a `filter`-less reference — the same reference language `scene.scattering`
  entries already use. Three composite modes are available (`dominant`, `additive`, `painter` —
  see the default-mode change in 4.3.6), each with its own z-order and show/hide/solo visibility.
  Matching respects the same physical symmetry (P/B/D) as an ordinary raypath filter, so a color
  class covers a whole symmetry-equivalent family of raypaths rather than one literal orientation.
  All three backends (CPU, Metal, CUDA) produce matching classifications and composites. Brightness
  is read from one shared exposure anchor across every class — never normalized per class, which
  would misrepresent relative brightness — with the colored composite boosted by one stop relative
  to the full-spectrum image, since a single hue reads dimmer than a full spectrum at the same
  radiance.
  New C API: `LUMICE_ColorPredicate` (carries its own P/B/D symmetry), `LUMICE_SetRaypathColors` —
  a display-time setter, so recoloring or reordering classes doesn't restart the simulation — and
  `LUMICE_ConfigCreateColorClasses` / `_ReleaseColorClasses` (see the ABI note below).
- **The GUI filter editor accepts the full filter grammar** (#177). The old editor could only
  author a single raypath or an entry/exit pair; a filter mixing raypath types, ANDed conditions,
  or several OR'd alternatives had to be hand-written in JSON. It is now a sum-of-products editor —
  a list of OR'd rows, each an AND of factors (`3-5 & entry:2`) — that round-trips every shape the
  config format accepts, including the `;` shorthand for several raypaths in one row.

### ⚠️ Breaking Changes
- **`LUMICE_Config` gains a `raypath_color` field** (#184). Because a color-class list can be
  arbitrarily long, it is not stored inline — doing so once inflated `sizeof(LUMICE_Config)` to
  467 KB during development, enough to overflow a small worker-thread stack. It is heap-allocated
  instead, through `LUMICE_ConfigCreateColorClasses` / `LUMICE_ConfigReleaseColorClasses`, keeping
  `sizeof(LUMICE_Config)` at 113 KB.
  **What to do**: recompile against the new header. A config built through the struct API that
  wants color classes now calls the `Create`/`Release` pair; one that never sets `raypath_color`
  is unaffected.

### Fixed
- **A scene mixing a plate-axis crystal with any non-plate crystal rendered up to 20× slower**
  (#178). The per-distribution orientation-sampling lookup table was memoized by a single-entry,
  most-recent-only cache; a worker alternating between two crystals with different axis
  distributions evicted and rebuilt the table on every single crystal — 250,000 times over in the
  reported scene. It is now a shared, build-once cache keyed by distribution, used by all three
  backends.
- **The crystal preview thumbnail mislabeled faces and kept the wrong pose after switching
  crystals** (#179). Face-normal vectors were left out of the preview's coordinate-frame
  conversion, offsetting every front/back face decision by 90° from the label positions; and the
  preview kept the previously-edited crystal's camera pose when a different crystal card was
  opened, instead of resetting to that crystal's default view.
- **A field being edited in the crystal/filter/axis modal could leak into a different entry**
  (#180). Clicking a different crystal card while a text field was mid-edit relied on Dear ImGui's
  per-widget-ID state, and different entries reused the same widget IDs — so an uncommitted edit
  (a filter expression, a height) could replay into the newly opened entry instead of being
  discarded.

## [4.3.4] - 2026-07-06

### Added
- **GUI custom discrete-spectrum editor** (#168, #173). The Sun panel's Spectrum dropdown gains a
  `Custom…` entry that opens a wavelength/weight table editor (add/remove rows, a preset seed, and
  a Reset button back to that seed), so a discrete custom spectrum — previously only reachable by
  hand-editing the config JSON — can be built and saved from the GUI. Round-trips through `.lmc`
  files and core JSON configs.

### Changed
- **Multi-scattering layer `prob` footguns are now guarded in the GUI** (#169). Setting the
  *last* layer's continuation probability above 0 silently discarded every ray that "continued"
  past it — there is no next layer to receive them — and setting a *middle* layer's probability to
  exactly 0 silently starved every layer after it. The last layer's slider now locks at 0 (with a
  warning if a loaded config set it otherwise, so you can still change it back), a zero
  middle-layer probability shows a warning instead of passing silently, and adding a new layer
  promotes the old last layer's probability to a sane default (0.8) instead of leaving it at the
  near-zero value a final layer would have had.

### ⚠️ Breaking Changes
- **`ray_num` now means the total ray count across all wavelengths of a discrete spectrum, not
  the count per wavelength** (#168). A discrete-spectrum scene now traces
  `ceil(ray_num / N_wavelengths)` rays per wavelength; a single-wavelength or illuminant-spectrum
  scene is unaffected (identity transform).
  **What to do**: a hand-written discrete-spectrum config should multiply its existing `ray_num`
  by its wavelength count to trace the same number of rays per wavelength as before.
- **The C API's Complex filter now uses a flat reference encoding** (#172), changing
  `LUMICE_FilterParam` into a 5-arm tagged union with its Complex arm's sub-clauses stored in an
  independent pool.
  **What to do**: recompile against the new header. A Complex filter built through the struct API
  is now constructed through the new sub-clause pool rather than nesting `LUMICE_FilterParam`
  values directly.

### Fixed
- **A legacy hand-written discrete-spectrum config lost its spectrum when loaded** (#168, #173).
  Importing such a config silently dropped the discrete spectrum and fell back to the default, so
  the render you got was not the one the file described. It now loads as written.
- **Filters with multiple OR'd raypaths or several entry/exit conditions stalled the GUI while
  dragging** (#172). Programmatic filter commits had two paths — a fast typed-struct path and a
  slow, string-based JSON path — and any filter beyond a single plain raypath fell onto the slow
  path, which could not tell the GUI a lightweight update was possible; every slider drag forced a
  full filter rebuild that stalled the live preview. All GUI filter commits now go through the
  fast path.
- **Switching between the CPU and GPU backend and clicking Run left the previous backend's stale
  frame on screen** (#172). Reconstructing the server for the new backend reset its epoch counter
  to zero, but the GUI's anti-flicker display fence carried the old backend's higher epoch across
  the swap and kept refusing the new backend's first frames as "stale."
- **Crystal orientations near the poles could render with an incorrect color tint, and GPU
  renders of near-pole-heavy scenes were slower than necessary** (#171). Near-pole orientation
  sampling on the GPU backends rejected 15-86% of its proposals depending on the distribution
  (worst on a uniform distribution), and an independent RNG-stream collision between wavelength
  and orientation sampling tinted Laplacian-distributed light pillars green. Both are replaced by
  an exact area-measure importance sampler that accepts ~99% of its proposals and uses an
  independent RNG stream per axis.
- **A crystal with a downward-pointing axis, sampled near the poles, could render as if it
  pointed up** (#174). The near-pole sampler folded southern-hemisphere draws into the northern
  hemisphere on the assumption that up and down were interchangeable, which is wrong for a crystal
  whose orientation distribution is not itself up/down-symmetric. Orientation sampling near and
  away from the poles is now unified into one exact sampler that preserves which hemisphere a draw
  belongs to; common configurations (a symmetric distribution with full-circle azimuth) render
  identically to before.

## [4.3.3] - 2026-07-03

### Changed
- **The GPU backends accelerate all 11 render projections, not just 2** (#162). A CLI render
  using a projection beyond the two the GPU backends originally supported silently fell back to
  the CPU backend — correct output, but none of the GPU speedup. Every projection's forward math
  is now one shared implementation used by the CPU, Metal, and CUDA backends alike, so
  cross-backend results cannot drift and every projection reaches the GPU.
- **The GPU backends stay fast at high preview resolutions** (#159). The GPU accumulator used to
  be read back to the host on every simulation batch, which at the GUI's real 2048×1024 preview
  size dominated the cost of a light scene. Readback is now decoupled onto its own cadence instead
  of the trace clock. Measured on the same scene at 2048×1024: 1.4× (RTX 4060 Ti), 2.7× (GTX 1070
  Ti), and ~3× (Apple Silicon) faster than before, and Metal's throughput is now nearly flat across
  resolutions instead of falling off at higher ones.

### Fixed
- **The GUI preview could get stuck showing "Simulating" after a GPU run had actually finished**
  (#167). The simulation's completion state was tracked in two duplicated, edge-triggered places
  fed by torn reads of a shared mutable struct; a narrow race could leave the GUI never observing
  the transition to done. Completion is now read from one authoritative, versioned backend state.
- **The GUI preview's orientation didn't match a CLI render of the same config** (#165, #166).
  Three independent issues compounded: the globe lens was mirrored left-right, the dual-fisheye
  and rectangular lenses were flipped top-to-bottom, and azimuth's left/right handedness was
  inconsistent between lens types. All three are now unified to a single convention — right =
  increasing azimuth — matching the GUI's existing behavior and everyday expectation.
  **Note for existing renders**: a CLI render using a single-lens projection (`linear` or a single
  fisheye) now comes out mirrored left-right compared to before, since that was the half of the
  inconsistency that lived on the CLI side; renders using `rectangular`, `dual_fisheye`, or `globe`
  were already on the corrected convention and are unchanged.
- **A GPU session could silently under-sample its rays after tracing more than about 4.3 billion
  of them** (#164). The per-ray random-number stream was seeded from a ray index truncated to 32
  bits on the GPU backends; once a session's cumulative ray count wrapped past 2³², two different
  rays could draw from the identical stream.
- **A GPU-rendered scene could report `crystals=0` in the CLI's stats line** (#158). The
  diagnostic crystal count wasn't tracked on the exit-seam path Metal and CUDA use; it now reports
  each backend's own notion of "how many crystals were involved" — deliberately not the same
  number as the CPU backend, which counts per-batch instances where the GPU exit-seam counts
  distinct crystal settings in the final layer.
- **The `--benchmark` throughput number for a GPU backend could be wrong by up to 5×** (#160,
  #161). The benchmark's timing window was tied to a coarse-grained progress counter that only
  advanced once per readback drain; a short run could complete almost entirely inside what the
  benchmark counted as "setup," under-reporting the true rate. It now runs a fixed number of
  drains and measures only the steady-state ones in between.

## [4.3.2] - 2026-07-01

### Added
- **CUDA GPU trace backend** (#147, #148, #152, #153, #154, #155, #157). Alongside the Metal
  backend introduced in 4.3.0, ray tracing can now also run on the GPU via CUDA (NVIDIA GPUs, on
  Windows and Linux). Enable it with `--backend cuda`, or via the GUI's GPU checkbox, which now
  reads "Use Metal GPU" on a Mac and routes to CUDA on an NVIDIA GPU elsewhere (a new
  `LUMICE_BACKEND_CUDA` constant, added backward-compatibly to the existing backend-selection
  API). Falls back to the CPU backend automatically, with a diagnostic message, on a GPU that's
  missing, has too old a compute capability, or is otherwise unusable. Windows release builds now
  bundle the CUDA runtime (`cudart64_*.dll`) needed to run it. Measured throughput on a consumer
  GPU (RTX 4060 Ti) reaches roughly 114M rays/s on a light scene, close to that hardware's
  intrinsic kernel rate.

### ⚠️ Breaking Changes
- **Ray-count fields widen to a dedicated 64-bit type** (#149). `LUMICE_StatsResult`'s ray-count
  fields and the config's `ray_num` change from `unsigned long` to a new `LUMICE_RayCount`
  (`unsigned long long`, statically asserted to be at least 64 bits everywhere).
  **What to do**: recompile against the new header. On every platform except Windows this is
  source-compatible; the point of the change is Windows, where `unsigned long` is only 32 bits.

### Fixed
- **The GUI's ray-count display could roll over to zero past about 4.3 billion rays, on
  Windows** (#149). `unsigned long` is 32 bits under Windows' data model (64 bits on Linux/macOS),
  so a long-running session's ray counter silently wrapped. See the ABI change above.
- **A rendered halo could show an incorrect stray bright spot 10-18° off the expected band, on
  Windows only** (#156). When the platform's random-number generator happened to draw exactly
  `0.0` — which only MSVC's implementation does, roughly once every 17 million draws — an
  entry-face sampling routine left its output at whatever the caller had last set it to,
  occasionally picking a face that faces away from the light. That ray then took a spurious
  total-internal-reflection path instead of being absorbed, producing an off-band, out-of-place
  bright pixel.

## [4.3.1] - 2026-06-24

### Added
- **`--backend {auto,cpu,metal}` CLI flag** (#141). The GPU backend introduced in 4.3.0 could
  previously only be selected through an environment variable or the GUI checkbox; the CLI now has
  a first-class selector. `LUMICE_TRACE_BACKEND` remains as a loud, logged override for debugging
  and CI.

### Changed
- **Overlay auxiliary lines are more complete and consistent on screen** (#142). The globe
  projection now draws zenith/nadir markers, which it previously omitted; fisheye lenses no longer
  clip markers that fall in the outer black border; grid line width stays a constant ~2px on
  screen regardless of zoom instead of thickening as you zoom in; the grid's density now adapts
  across seven steps as the field of view changes instead of thinning to one or two lines at high
  zoom; and axis/coordinate labels are placed by a single rewritten algorithm that no longer
  clusters at the projection's edges or drops labels entirely on the globe and dual-fisheye
  lenses.

### Fixed
- **The Metal backend could crash the app on some macOS versions** (#139). macOS 26.5 shipped a
  broken runtime shader compiler that silently produced an empty, non-functional shader library
  instead of an error; combined with assertions that Release builds compile out, this reached an
  unguarded Metal call and aborted the process. Shaders are now precompiled at build time and
  loaded as binary data, bypassing the runtime compiler entirely (the old runtime-compile path
  stays as a fallback on older macOS); and a broken compile can no longer crash the app — it falls
  back to the CPU backend with a log message instead.
- **A raypath filter or hit-path longer than 15 hits could crash the CPU backend, and was
  silently truncated even when it didn't crash** (#140). Recording a ray's hit sequence past its
  inline buffer's capacity required duplicating an overflow allocation that one code path forgot
  to duplicate, leaving a dangling reference; and the hit-path record used to visualize a raypath
  was capped at 15 hits regardless of the configured `max_hits`, silently dropping anything beyond
  that. Both are fixed; the recorded path now always covers the full configured hit count.

## [4.3.0] - 2026-06-21

### Added
- **Metal GPU trace backend** (#121, #122, #129, #131, #138). Ray tracing can now run on the GPU
  via Metal, on any Mac with a Metal-capable GPU; the CPU backend remains the default everywhere.
  Enable it with the `LUMICE_TRACE_BACKEND=metal` environment variable, or in the GUI via a "Use
  Metal GPU" checkbox that only appears when a Metal device is actually available at runtime (not
  merely compiled in) — a Mac without a usable GPU, or running under a VM/remote desktop without
  one, never sees a checkbox that would crash it. Measured end-to-end throughput on Apple Silicon
  is several times the CPU backend's, both for CLI rendering and the GUI's live preview; results
  are statistically equivalent to the CPU backend across every tested scene. New C API:
  `LUMICE_SetPreferredBackend` with `LUMICE_BACKEND_CPU`/`LUMICE_BACKEND_METAL` constants, and
  `LUMICE_IsBackendAvailable` to query at runtime whether a given backend can actually be used.

### Changed
- **Multi-scattering and filtered scenes trace faster on the CPU** (#119). Reworking the per-ray
  hit recorder into a small-buffer-optimized layout (paths up to 16 hits stored inline, longer
  ones spilling to a per-batch arena) cut its memory footprint; measured +57.8% multi-worker
  throughput on a filter-plus-multi-scattering scene, no change on a simple single-crystal scene.

### ⚠️ Breaking Changes
- **The default worker count changes from `hardware_concurrency - 2` to the number of physical
  CPU cores** (#120). The simulator is memory-bound with a dedicated consumer thread; the old
  default packed workers onto SMT/hyperthread siblings, contending for cache with each other and
  starving the consumer — measured ~48% throughput loss on a common 8-core/16-thread desktop.
  **What to do**: nothing, unless you depend on the exact previous thread count (a benchmark
  script, a machine shared with other workloads) — set `num_workers` explicitly to pin it; a
  config that already sets `num_workers` is unaffected either way.

### Fixed
- **Some extreme crystal geometries rendered visibly wrong halo patterns** (#133, #135, #137). A
  very flat pyramid (wedge angle near 90°) could grow a fictitious flat face where its cone should
  have come to a point, which fed downstream face-numbering and made physically-distinct raypaths
  (e.g. a straight-through pair and a genuinely refracted pair) render identically; a related but
  independent face-numbering bug could make an entire raypath family go completely dark. Both
  traced to the same class of cause — a face-grouping tolerance too coarse to tell two
  nearly-parallel faces apart — fixed by picking each triangle's best-matching face instead of its
  first adequate match, plus a guard against a zero-thickness crystal producing a NaN normal.
- **The application could hang indefinitely when stopping a simulation** (#125). A worker-thread
  shutdown signal and the condition variable it was supposed to wake could race: if the last
  worker's "I'm done" notification landed in the narrow window while the stopping thread was about
  to go to sleep, the notification was lost and the wait never woke up.
- **The GUI could silently drop a complex filter on import**, rendering the scene as if no filter
  were set at all (#131 — an unrelated fix carried on the same branch as the throughput-honesty
  work cited above, not a duplicate reference to it).

## [4.2.8] - 2026-06-01

### Added
- **Entry/Exit filters gain wildcards, multi-value OR, and path-length bounds** (#118). Leaving
  the entry or exit face blank now means "any face" (previously `0` was indistinguishable from
  "match face 0"); an entry or exit can match a set of faces (`entry={3,4}, exit={5,6}`); and a
  filter can additionally require a minimum and/or maximum hit-path length (unbounded / exactly N
  / at most N / a range). Existing single-value `{"entry": 3, "exit": 5}` configs are unaffected.

### Changed
- **The auto-EV brightness anchor moves from the 99.5th to the 99th percentile, and is now computed
  on a coarse downsampled grid rather than the full-resolution frame** (#116). On the intentionally
  sparse `77halo` scene (`ray_num: infinite`), the anchor statistic drifts monotonically with
  accumulation because the lit-pixel set never saturates — this is an intrinsic property of a
  percentile taken over an ever-growing lit set, not a bug, and no anchor choice makes it fully
  stable. The downsampled, lower-percentile anchor is a mitigation, not a fix; ordinary scenes are
  unaffected in practice (25-scene regression: 22/25 pixel-identical to the prior anchor).
- **Adaptive Brightness no longer holds onto a filter-independent EV anchor** (#115). The
  filter-independent `anchor_p995_y` / `anchor_snapshot_intensity` statistic introduced in 4.2.6
  (see that version's Breaking Changes entry) traded multi-scattering throughput for EV stability
  across filter toggles; beta feedback found the stability rarely mattered while the throughput
  cost was paid on every multi-scattering render. Brightness is now a straight per-frame P99 of
  the visible framebuffer, so **the exposure can shift when you toggle a filter** — accepted as
  the right trade since filter A/B brightness comparison is rare and multi-scattering is common.
  Filter-fail rays terminate immediately instead of completing a full multi-scattering trajectory,
  restoring the throughput a filter is supposed to buy: +74% at `ms_prob=0.5` and +114% at
  `ms_prob=0.8` (multi-worker, filter-on vs filter-off, macOS).

### Removed
- **The unused `norm_mode` config key is dropped** (#116). Its only live branch (`total_pix`) is
  now unconditional; the other option (`effective_pix`) had never actually been wired up, so no
  existing config's rendered output changes. A config that still sets `norm_mode` keeps loading —
  nlohmann JSON ignores unknown keys — the key is just silently ignored from now on.

### ⚠️ Breaking Changes
- **`LUMICE_RawXyzResult::anchor_p995_y` and `anchor_snapshot_intensity` are removed** (#115),
  shrinking the struct from 64 to 56 bytes on 64-bit platforms. These carried the
  filter-independent brightness statistic introduced in 4.2.6; there is no replacement field,
  since the new normalization (above) is computed entirely from the already-published
  `snapshot_intensity`. **What to do**: recompile against the new header; drop any code that reads
  `anchor_p995_y` / `anchor_snapshot_intensity`.

## [4.2.7] - 2026-05-28

### Changed
- **`max_hits` now accepts values up to 64, not just 8** (#110). A raypath filter or a scene that
  needs to record a longer hit sequence than 8 can now ask for it; the config loader validates the
  field stays within `[1, 64]`.
- **The `Front` visibility option becomes an independent checkbox instead of one radio-button
  choice among Upper/Lower/Full/Front** (#111), so it can be combined with the others (e.g.
  "Upper + Front"). `RenderConfig::front` and a dedicated shader uniform now drive the clip; a
  `.lmc`/JSON file with the old `"visible": "front"` value still loads, migrated on read to
  `visible: full, front: true`.
- **Clicking anywhere on an entry card's blank area opens its edit modal** (#111), instead of only
  a specific button; clicking the already-open card's own area is a no-op so it can't discard an
  in-progress edit.

### Fixed
- **The GUI preview at high resolution could lag well past one frame per VSync tick** (#113).
  Uploading the rendered texture to the GPU and computing the P99.5 brightness statistic both ran
  synchronously on the main thread every frame — at 4096×4096 the texture upload alone moved up to
  384 MB — together blocking 25-45 ms against a 16 ms budget. The texture upload now goes through
  an asynchronous double-buffered PBO, and the brightness statistic is computed on the background
  polling thread instead of the main thread.
- **A slider drag outside its own valid range could mark the document dirty without changing
  anything** (#110). The dirty check now compares the slider's actual value instead of trusting
  ImGui's raw `changed` flag.
- **Toggling a filter could leave a stale brightness anchor in the live preview, and an
  all-black frame could fail to display** (#110). The GUI now clears its anchor fields on a filter
  change and accepts a legitimately zero-intensity frame from the poller instead of dropping it.
- **A hover tooltip on a multi-part control only responded over its last sub-widget, not the whole
  control** (#114). Affected sliders that combine a drag control with a text-entry box now show
  their tooltip anywhere over the combined widget.

## [4.2.6] - 2026-05-25

### Added
- **Linked entries**: two or more entry cards can now explicitly share the same crystal and/or
  filter definition, so editing one edits every linked sibling (#103). A `Link to...` action enters
  a pick mode — click another card to bind to it — and a linked group shows a chain-link badge with
  a shared-highlight while its edit modal is open. `Unlink` forks a linked card back to an
  independent copy; `Duplicate` always creates an independent copy. `.lmc` files are unaffected —
  linking is a GUI-session concept that gets flattened to inline values on save.
- **Zenith/nadir marker overlay**: an optional ring marks straight up and straight down in the
  preview, at a constant on-screen size regardless of lens type or zoom (#106).
- **FontAwesome icons replace 12 single-character GUI buttons** (delete, duplicate, panel-toggle,
  Run/Stop, info, OK/Cancel, and others) that previously fell back to an ASCII glyph like `×` or
  `(i)` (#102).
- **New public C API**: `LUMICE_XyzToSrgbUint8`, a batched XYZ-to-sRGB conversion entry point
  (#101), factored out of an internal GUI helper so a caller no longer has to reimplement the
  conversion to interpret raw XYZ results.

### Changed
- **Filter routing reverts to gating ray emission in the simulator, undoing 4.2.5's
  consumer-side design** (#104). The consumer-side redesign introduced two regressions — a
  layer with continuation probability 0 could leak rays past it, and a scene with more than one
  active filter could render completely black — both traced to the same missing (layer, crystal)
  binding. Reverting is the documented original design; see the new `doc/raypath/filter-architecture.md`
  for the rationale this time, so the constraint doesn't have to be rediscovered again. As a
  consequence, the "unfiltered" buffer's brief life as a genuinely filter-independent readout (see
  4.2.5's breaking-change entry) ends here — see the ABI note below.
- **Adaptive Brightness drops its on/off toggle and always applies** (#105). The dual on/off mode
  added in 4.2.4 is replaced by one always-on pipeline (degenerating to a plain filtered readout
  when no filter is active), and its brightness anchor moves from the 99th to the 99.5th
  percentile with `target_white` changed from 200 to 135 — chosen after comparing 9
  `(percentile, target)` combinations across 9 scenes for perceptual balance.
- **A rendered scene exported via `Save → Screenshot` no longer comes out dimmer than what the
  live preview showed** (#105, see Fixed below).

### ⚠️ Breaking Changes
- **`LUMICE_RawXyzResult`'s `unfiltered_xyz_buffer` / `unfiltered_snapshot_intensity` fields are
  replaced by `anchor_p995_y` / `anchor_snapshot_intensity`** (#104, #105). 4.2.5 made the
  "unfiltered" buffer genuinely filter-independent by changing how the simulator routes
  filter-failed rays; this release reverts that routing (see Changed above), which makes the old
  "unfiltered" fields meaningless again — they are removed rather than left as dead weight. In
  their place, an explicit brightness-only anchor (P99.5 over filter-pass + filter-fail
  combined) drives the GUI's auto-EV so brightness still stays stable when toggling a filter.
  **What to do**: recompile against the new header; a caller reading the old `unfiltered_*` fields
  must move to the new `anchor_*` pair, which serves the brightness-stability use case only (it is
  not a substitute readout of "what would this scene look like with no filter applied").
- **`LUMICE_ServerConfig` gains a `sim_seed` field, and the `LUMICE_SIM_SEED` environment variable
  is no longer read** (#109). A non-zero seed now forces single-worker execution for bit-stable
  results, set through the C API instead of an environment variable. **What to do**: recompile
  against the new header; a caller (or CI script) that previously relied on `LUMICE_SIM_SEED` for
  a deterministic run must set `LUMICE_ServerConfig::sim_seed` instead — the environment variable
  is now silently ignored, not an error.

### Fixed
- **A server process could crash after roughly 31 create/destroy cycles when alternating between
  three different configs** (#100). Three `LUMICE_Get*Results` C API functions wrote one
  `LUMICE_*Result` element past the end of the caller's array whenever the result count exactly
  filled it; the array is caller-stack-allocated (`src/main.cpp`), and ASan confirmed the
  overwrite as a stack-buffer-overflow. In production it manifested as a SIGSEGV once the stack
  layout had shifted enough, after roughly 31 lifecycles, for the overwrite to land on live data.
- **A screenshot exported via `Save` could be noticeably dimmer than the on-screen preview of the
  same frame** (#105). The export path was missing the auto-EV and anchor/filtered path selection
  that the live preview already applied; both paths are now built from the same brightness
  pipeline.
- **A ray that failed a filter partway through a multi-scattering sequence could still leak into
  the final rendered image** (#108). The per-ray "failed a filter in an earlier layer" state
  wasn't tracked across layers, so on a probability-based path continuation such a ray could still
  land in the main output instead of being routed away from it.

## [4.2.5] - 2026-05-20

### Changed
- **A scattering entry's own filter is now also used to gate the simulator's live "unfiltered"
  readout** (#93), so `LUMICE_RawXyzResult::unfiltered_xyz_buffer` genuinely reflects the full,
  pre-filter ray set its documentation always claimed rather than the filtered set under a
  different name. See the breaking-change note below for the display-side consequence, since this
  entry is superseded by 4.2.6's revert.
- **The crystal-card slider labeled `prop.` is now labeled `Weight`** (#99), and the Adaptive
  Brightness panel's `Target` slider is removed — its value stayed at the default in practice, and
  user feedback found it added a control without a useful range to tune.
- **The raypath filter text field accepts up to 4096 characters, not 256** (#97), so a filter
  OR-combining dozens of long raypaths no longer gets silently truncated at the input box.
- **The Pyramid Upper/Lower Height preset combo shows three decimal places, not one** (#97), e.g.
  `28.000°` instead of `28.0°`.

### ⚠️ Breaking Changes
- **A scene combining multi-scattering with a `scattering.entries[].filter` renders its "OFF-mode"
  live-preview brightness from the unfiltered ray set instead of the filtered one** (#93), matching
  the same anchor the auto-EV path already used. Most scenes are visually unaffected, but a scene
  whose filter passes only a small fraction of rays (measured example: a `raypath=[4,6]` filter at
  a ~0.1% pass rate) can darken by roughly 10 stops compared to 4.2.4. **What to do**: if a scene
  looks unexpectedly dark after upgrading and uses a low-pass-rate filter, adjust EV manually; no
  config change is needed to restore the old look, since 4.2.6 reverts this routing again.
- **`LUMICE_CrystalMesh` gains 5 per-face fields** (`face_count`, `face_numbers_by_face`,
  `face_vtx_offsets`, `face_vtx_counts`, `face_vtx_pool`) and two new `LUMICE_MAX_CRYSTAL_FACES` /
  `LUMICE_MAX_CRYSTAL_VTXPOOL` constants (#95), letting a consumer read a crystal's faces (each as
  a CCW-ordered vertex loop) directly instead of re-deriving them from the raw triangle soup.
  **What to do**: recompile against the new header; a caller that doesn't read the new fields is
  unaffected (`face_count == 0` is the old shape).

### Fixed
- **A ray that grazed the shared edge between two faces after a total-internal-reflection off a
  raypath `[1,3]` face could escape out the far side of the crystal instead of continuing to
  reflect** (#92). The edge case was indistinguishable from a legitimate "ray floating off its own
  source face" using the tolerance's sign alone, so fixing one direction of the ambiguity kept
  reopening the other; resolved by tracking which face a ray actually came from and applying a
  different tolerance to that face than to every other candidate face.
- **A scene mixing a raypath filter with multi-scattering could render at roughly 1/6 the ray
  throughput of an equivalent scene without the filter's `D` symmetry variant** (#98). Matching a
  filter against a ray mutated shared per-crystal symmetry state on every single ray; filter
  matching is now a pure, allocation-free comparison against a precomputed canonical form.
- **A filter using the `D` (180°-roll-independent) symmetry variant against a pyramid crystal could
  fail to match raypaths it should have** (#98), because the reflection it relies on was skipped
  on pyramid (cone) faces.
- **Two raypaths that are genuinely the same up to symmetry could reduce to two different
  canonical forms** (#98) when reduction crossed a `D`-symmetry step, breaking the invariant that
  the same orbit always reduces to the same representative.
- **The Pyramid Upper/Lower Height slider rows were about 20px narrower than the Height row above
  them** (#97), from a leftover width-adjustment term in the slider layout formula.

## [4.2.4] - 2026-05-14

### Added
- **Adaptive Brightness (auto-EV)**: the GUI can automatically choose exposure from a P99
  brightness anchor over the rendered frame, on by default, with a manual on/off toggle
  (#89). When a filter is active, brightness is anchored against the unfiltered ray set so
  toggling a filter on and off doesn't itself change perceived brightness — the dedicated
  "unfiltered" C API fields this depends on ship in this release (see below).
- **New public C API**: `LUMICE_MAX_ID`, `LUMICE_CrystalKind` + `LUMICE_IsLegalFace`,
  `LUMICE_RaypathValidationState` + `LUMICE_ValidateRaypathText`, `LUMICE_LensType` +
  `LUMICE_MaxFov`, and a new `LUMICE_ERR_UNKNOWN` error code (#90) — pure additions, factored out
  of internal GUI logic so it no longer needs to reach past the C API into core headers; nothing
  changes for an existing caller.

### Changed
- **Raypath symmetry matching is redesigned for correctness**: the `D` (roll-mirror) filter
  operator now uses a closed-form roll-bucket calculation instead of an approximate scheme, and a
  GUI tooltip explains when `D` isn't applicable to the current crystal (#88).

### ⚠️ Breaking Changes
- **`LUMICE_RawXyzResult` gains `unfiltered_xyz_buffer` and `unfiltered_snapshot_intensity`
  fields** (#89), the readout Adaptive Brightness's filter-independent anchor (above) is built on.
  **What to do**: recompile against the new header; a caller that never uses Adaptive Brightness is
  unaffected.

### Fixed
- **The `B` (mirror) filter symmetry operator did not correctly swap pyramid faces** (#88), so a
  filter relying on `B` symmetry against a pyramid crystal could match the wrong raypaths.
- **Sampling a crystal orientation near the poles with a negative-mean Rayleigh (or a mean below
  the equator) distribution could fold into the wrong hemisphere or the wrong azimuth** (#88), a
  latent bug in the same routine that couples roll to latitude-folding.

## [4.2.3] - 2026-05-07

### Added
- **Globe lens**: a new full-sky projection with trackball-style drag to look around, azimuth wrap,
  and overlay labels that respect back-hemisphere depth culling (#83).
- **The filter editor splits into a dedicated subpanel per filter type** (Raypath / Entry-Exit /
  Direction / Crystal) instead of one shared text buffer, so switching a filter's type no longer
  discards values already entered for another type (#85). `.lmc` files gain a v2 track for the new
  shape; existing v1 files still load.
- **Overlay Line and Label are independent toggles per overlay** (Horizon / Grid / Angular
  Distance), instead of one combined on/off switch, so you can show lines without labels or vice
  versa (#82). "Sun Circles" is renamed "Angular Distance" in the UI (the underlying config key is
  unchanged). A `.lmc` with the old combined key still loads, turning both Line and Label on.
- **The entry card whose edit modal is currently open is visibly highlighted** (#84), so with
  several cards open in sequence it's clear which one the modal belongs to.

### Changed
- **The View panel is regrouped into Lens / Visibility / Pose sections** (#86), and the
  Visible selector becomes a row of checkboxes instead of a combo box; `Front` is disabled while
  the Globe lens is active (Globe has no front/back distinction), and every visibility control is
  disabled in Full-Sky mode.
- **Switching between the Globe lens and any other lens keeps the camera pointed at the same real
  direction** instead of jumping (#86): crossing the boundary applies a self-inverse
  azimuth/elevation transform, with elevation clamped to ±89° on entering Globe to avoid a
  degenerate view matrix.
- **A combo box opened from inside a detached Edit Entry modal now renders above the modal**
  instead of behind it (#81), a z-order gap specific to a modal dragged into its own OS window.
- **The Visibility row lays out its four options on one horizontal line** instead of a 2×2 grid
  (#87), and the Entry-Exit filter subpanel's field styling (validation coloring, labels, a
  Remove Filter button) is aligned with the Raypath subpanel's.

### Removed
- **The Direction filter type is removed from the GUI's filter-type selector** (#87). The core
  JSON path is unchanged — a hand-written `"type": "direction"` filter still loads and behaves the
  same — but the GUI editor no longer offers it, and an existing `.lmc` containing one degrades to
  an empty Raypath filter with a warning when reopened.

### Fixed
- **The Entry-Exit filter's crystal-card summary showed `?` instead of an arrow** (`EE:2?5`
  instead of `EE:2->5`) (#87). The bundled font has no glyph for `→` (U+2192); replaced with the
  ASCII `->`.

## [4.2.2] - 2026-04-29

### Added
- **Orthographic lens projection** (#75): a new lens type alongside the existing fisheye/linear
  family, wired through the core projection math, server dispatch, and GUI shader branch.
- **The edit modal's Crystal/Axis/Filter tabs can switch between a horizontal and a vertical
  layout** (#75), persisted per-document in `.lmc`.
- **The Edit Entry modal can be dragged out into its own OS window** (#75), via ImGui multi-viewport
  support; the previous docked-in-main-window behavior is unchanged when it isn't detached.
- **A too-small window now shows an inline warning when a fixed aspect-ratio preset can't be
  honored** (#79), instead of silently clamping to a different ratio than the one selected.
- **Overlay labels gain an interior placement for wide-FOV, non-linear lenses** (#79): a
  `fov=180` fisheye/rectangular/etc. scene now still shows latitude labels even where the
  projected sky disc is smaller than the viewport.

### Changed
- **Crystal orientation follows the "HaloRay v1" rotation convention** instead of this project's
  previous ad hoc chain (#76). The rotation chain becomes `Rz(azimuth − 180°) · Ry(−zenith) ·
  Rz(roll)`, chosen so preset poses (e.g. Plate's default face-up, Parry's default column axis)
  match the convention used by the HaloRay reference tool; the modal preview's Reset View and the
  entry-card thumbnail now derive from one shared default-view formula instead of two.
  `doc/geometry/coordinate-convention.md` documents the frame, the convention, and the `azimuth − 180°`
  offset. See the breaking-change note below — **this changes what an existing config's
  `crystal.axis.{zenith, azimuth, roll}` values produce**.
- **The modal preview's trackball drag rotates the crystal in world coordinates** (#76), so a
  horizontal drag always reads as a horizontal rotation regardless of the crystal's current pose,
  matching the behavior of dragging in real space rather than in the crystal's local frame.
- **Overlay labels stay anchored to the main viewport when the window is resized or moved** (#78),
  instead of drifting relative to it.

### ⚠️ Breaking Changes
- **A crystal orientation config (`crystal.axis.zenith` / `azimuth` / `roll`) can render at a
  different pose than before**, because the rotation convention itself changed (#76, see Changed
  above). There is no simple per-field conversion — the chain's structure changed, not just an
  offset on one axis — so **what to do**: after upgrading, re-check any saved orientation against
  the new convention documented in `doc/geometry/coordinate-convention.md`, or re-pose visually in the GUI
  and re-save. A distribution that samples azimuth and roll uniformly over the full circle (the
  common case) renders statistically unchanged.

## [4.2.1] - 2026-04-23

### Added
- **Crystal face numbers can be overlaid directly on the 3D preview mesh** while rotating a crystal
  in the edit modal (#73), using the same numbering as raypath filters (basal 1/2, prism 3-8,
  pyramidal 13-18/23-28), and hidden on faces pointed away from the camera.
- **The Edit Entry modal can be popped out of the main window in Immediate mode** (#72, #73):
  outside clicks pass through to the app underneath, and only an explicit close action dismisses
  it, unlike a normal staged modal.

### Changed
- **The Crystal/Axis/Filter edit modal keeps a live 3D crystal preview visible next to whichever
  tab is open** (#73), instead of the preview only appearing on the Crystal tab; the modal is
  clamped to stay fully on-screen across multiple monitors.
- **Every export path (Dual Fisheye, Equirectangular, `.lmc`/PNG/JSON `Save`) now renders through
  one shared off-screen pipeline** (#72), replacing several separate ad hoc pixel-readback
  implementations; the `Save` menu's `Panorama` option is renamed `Dual Fisheye Equal Area` and
  gains a new `Equirectangular` choice, with `Include Texture` / `Include Overlay` checkboxes.
- **Overlay labels no longer render behind an open modal** (#72): they now draw on the window's own
  draw list instead of a layer a modal could occlude.
- **The Face Distance and Pyramid Upper/Lower Height sliders cover a wider, purely linear range**
  — `[0, 2]` and `[0, 1]` respectively (#73) — replacing a narrower, non-linear scale.
- **Background panels no longer steal keyboard/mouse focus order from an open Edit modal** (#73).
- **Removing a filter is simplified to clearing its text field** (#74): the previous multi-step
  "pending removal" flow (with its own Undo state) is replaced by one rule — an empty raypath
  field means no filter.
- **A half-typed or invalid raypath can no longer be committed while editing in Immediate mode**
  (#74): the commit path now rejects anything that isn't a fully valid raypath expression before
  writing it into the model, instead of writing through on every keystroke and blanking the render.

### Fixed
- **Closing the detached (Immediate-mode) Edit Entry modal via ×, the Close button, or Esc could
  leave an empty title bar behind** on screen (#74).
- **"Reset All" on a Crystal only restored some of its shape parameters, not all of them** (#74).

## [4.2.0] - 2026-04-19

### Added
- **Front-hemisphere visibility mode**: the visible-hemisphere selector gains a `Front` option
  that clips the rear hemisphere in fisheye projections (#67), with `.lmc` serialization and
  overlay-label support.
- **The raypath filter text field validates as you type**, showing a three-state (valid /
  incomplete / invalid) colored background instead of silently accepting arbitrary text (#67).
- **The Pyramid crystal's height slider can reach exactly zero** (#67): a new mapping is linear
  near zero and logarithmic for larger values, replacing a purely logarithmic scale that couldn't
  represent zero.
- **The filter editor rejects a face number that doesn't exist on the selected crystal kind**
  (#69) — e.g. entering prism face `13` now shows an inline, crystal-specific error instead of
  silently accepting it.

### Changed
- **The left and right panels are reorganized around collapsible layers of entry cards** (#68,
  #71). Crystal/Scene/Filter used to be separate tabs referencing crystals and filters by ID;
  entries are now cards (thumbnail, type, pose, filter, proportion) grouped into collapsible
  layers, edited through Crystal (with a live 3D preview), Axis, and Filter modals that are later
  unified into one tabbed dialog. Existing `.lmc` files still load; the underlying core JSON
  format is unchanged.
- **The EV slider's range widens from [-3, +7] to [-6, +6]** (#71).
- **The multi-scattering layer probability slider is disabled, with an explanatory tooltip, when
  only one layer exists** (#71), instead of accepting a value that has no effect.
- **An edit-modal tab with unsaved changes shows a trailing `*`** (#71), so which tab has pending
  edits is visible at a glance.
- **A newly created GUI document starts at 5M rays instead of 1M** (#67). A config file that
  already sets `ray_num`, and any existing `.lmc`, is unaffected — only the starting point for a
  document created from scratch moves.

## [4.1.14] - 2026-04-09

### Added
- **Pyramid crystals take a continuous wedge angle (0.1°–89.9°) instead of only discrete
  Miller-index presets**, with a sqrt-scale GUI slider plus a Miller-index preset dropdown for the
  old values; the prism-segment height slider can now reach exactly zero for a pure-cone crystal
  (#53). A JSON config with the old `upper_indices`/`lower_indices` keys still loads unchanged.
- **Auxiliary overlay lines**: horizon, altitude/azimuth grid, and sun angular-distance circles,
  each with configurable color and opacity, laid out in a new collapsible right panel that
  separates display options (View/Display/Overlay) from the config panels (#54, #55).
- **Angle labels appear where an overlay line crosses the viewport edge or a hemisphere
  boundary**, with collision avoidance between labels (#55).
- **The toolbar gains a ray-count input, an Infinite toggle, and double-click renaming for
  crystals and filters** (#58).
- **`RenderConfig::overlap` becomes a real config field** (default `0.0`) instead of a
  hardcoded GUI-only constant, so the CLI still produces exact hemispheres while the GUI's
  equator-blend overlap is explicit and threaded through the C API and JSON (#60).
- **A legacy Gaussian axis distribution** (`kGaussianLegacy`, without the Jacobian correction
  from 4.1.13) is available for reproducing simulation results from before that correction (#61).
- **Config crystal/filter/scattering-entry limits raise from 16 to 256** (#62).

### Changed
- **Face-distance labels in the GUI now match the crystal's internal face numbering** (3–8
  instead of 1–6) (#58).
- **Run/Stop toolbar buttons are colored green/red**, and the toolbar layout no longer jumps
  between simulation states (#58).
- **Left and right panel layouts are reorganized**: the sun-azimuth control is hidden, axis
  distribution controls move into a collapsible Advanced group, the crystal preview stays fixed
  at the bottom of the left panel with independently scrolling parameters, and combo/slider
  controls align consistently across the right panel's tabs (#56).

### Fixed
- **Overlay labels could false-positively cluster near near-tangent sun circles**: the
  crossing-detection epsilon tightens from 0.1 to 0.01, while still catching real fisheye
  disc-edge crossings (#56).
- **Ray allocation could starve a low-proportion crystal indefinitely**: a per-scalar rounding
  scheme could leave a crystal with a small proportion (e.g. 0.5%) without a single ray for many
  batches; allocation now carries a per-crystal remainder so every crystal gets rays within a
  couple of batches (#62).
- **A config with more than 16 scattering entries (or crystals, or filters) was silently
  truncated in the GUI** (#62) — see the config-limit increase above.
- **Deterministic ray allocation across crystals could occasionally miss the exact requested
  total, or leave a crystal with zero rays**, from rounding in a single-scalar Bresenham scheme;
  replaced with a cumulative-rounding scheme that guarantees an exact total (#59).
- **A filter change could leave a stale rendered frame on screen even though the new filter
  produced no results** (#59).
- **The GUI could show a false "no data produced" warning on startup**, from a stats buffer that
  was one element too small (#59).

### ⚠️ Breaking Changes
- **`LUMICE_CrystalParam.upper_indices[3]`/`lower_indices[3]` (integer Miller indices) are
  replaced with `upper_wedge_angle`/`lower_wedge_angle` (float degrees)** (#53). A Miller index
  like `{1,0,-1,1}` corresponds to a wedge angle of 28.0°; the GUI's preset dropdown performs this
  conversion for the common indices. **What to do**: recompile against the new header and set the
  wedge-angle fields instead; a JSON config file is unaffected — the loader still accepts the old
  `upper_indices`/`lower_indices` keys.
- **`LUMICE_RenderParam` gains an `overlap` field** (#60), the dual-fisheye equator-blend
  threshold. **What to do**: recompile against the new header; a caller that doesn't set it gets
  `0.0` (no overlap), matching the previous CLI behavior.
- **`LUMICE_MAX_CONFIG_CRYSTALS`, `LUMICE_MAX_CONFIG_FILTERS`, and
  `LUMICE_MAX_CONFIG_SCATTER_ENTRIES` raise from 16 to 256** (#62), substantially growing the
  in-memory size of `LUMICE_Config` and `LUMICE_ScatterLayer`. **What to do**: recompile against
  the new header — any code that assumed the old sizes (e.g. a fixed-size buffer sized off the
  old constant) needs updating.

## [4.1.13] - 2026-04-06

### Added
- **`LUMICE_ParseConfigString`/`LUMICE_ParseConfigFile` C API**: parse JSON into a
  `LUMICE_Config` struct for load-modify-commit workflows, for the subset of JSON that
  round-trips through `ConfigToJson` (#49).
- **`LUMICE_CreateServerEx` C API**: create a server with an explicit worker count via a new
  `LUMICE_ServerConfig` struct (#45).
- **CLI `--benchmark` flag**: prints a machine-readable `[BENCHMARK]` JSON line for a
  single-worker and a multi-worker pass, including per-core parallel-scaling efficiency (#45).
- **Two new crystal axis distribution types, zigzag (rectified arcsine) and Laplacian
  (inverse-CDF)**, each with correct spherical-Jacobian rejection sampling; the C API gains named
  `LUMICE_AXIS_DIST_*` constants for the existing and new distribution values (#52).

### Changed
- **The crystal-type selector is a set of radio buttons instead of a combo box**, and the
  face-distance editor becomes an inline collapsible "Advanced" group instead of a floating
  popup; the crystal preview is now square (#43).

### Fixed
- **The mouse wheel over the crystal preview scrolled the parent panel instead of doing
  nothing/scrolling the preview** (#43).
- **A raypath filter could leak rays through that shouldn't match**: hit-triangle 0 (the top
  basal face) was excluded by an off-by-one face-index check, truncating raypaths like
  `{3,1,5}` to `{3,5}` and letting a 46° halo pass a filter meant for the 22° halo (#44).
- **A filter's crystal-symmetry flags always serialized as `"PBD"` regardless of the actual
  setting**, from a bitwise-OR where an AND was needed; a composite filter also failed to
  propagate its symmetry setting to its sub-filters (#44).
- **`DirectionFilter` silently failed to filter at the scene level**: a redundant state guard and
  a coordinate-rotation ordering bug meant it never actually evaluated world-space directions
  correctly (#50).
- **Crystal orientation sampling (Gaussian, Rayleigh, and uniform axis distributions) lacked the
  `cos(φ)` spherical-area correction**, over- or under-representing certain latitudes, and a
  latitude-folding routine gave wrong results for large standard deviations. Existing configs
  using axis distributions will render with statistically corrected crystal orientations (#51).

### ⚠️ Breaking Changes
- **`LUMICE_InitLogger(LUMICE_Server*)` is removed from the C API** (#48) — it only ever set the
  global log level to `kInfo`, which now happens automatically when the logger is first
  constructed. **What to do**: remove any call to `LUMICE_InitLogger`; recompile against the
  updated header.

## [4.1.12] - 2026-04-04

### Added
- **The GUI's internal preview texture switches from equirectangular to dual equal-area
  fisheye**, eliminating the brightness non-uniformity artifact equirectangular projection
  produced near the zenith; CLI output is unaffected (#37).
- **CLI `--format <jpg|png>` and `--quality <1-100>` options** select the output image format
  and JPEG quality; the default (no-flag) output is unchanged (#38).
- **A floating editor for a prism crystal's 6 individual face distances**, with a
  live-updating 3D preview (#40).

### Changed
- **Field of view is measured against the frame's short edge instead of its diagonal**, with
  per-lens-type maximum FOV limits and matching GUI slider clamping (#39).
- **A fisheye projection fills the whole rectangular viewport instead of being cropped to a
  circle** (#39).

### Fixed
- **The dual-fisheye projection showed a visible seam at the equator**, where the two
  hemispheres met (#39).
- **Changing only a crystal's face distance, with geometry otherwise unchanged, was silently
  ignored** — a premature-optimization check skipped mesh regeneration in that case (#41).
- **Pyramid face-plane equations mixed the face-distance offset into the face's tilt angle
  instead of only shifting its position**, distorting the crystal shape whenever a non-default
  face distance was set (#41).

### ⚠️ Breaking Changes
- **`LUMICE_CrystalParam` gains a `face_distance[6]` field** (#40), carrying the new per-face
  distance editor's values. **What to do**: recompile against the new header; a caller that
  doesn't set it gets the previous default (uniform faces).

## [4.1.11] - 2026-04-01

### Changed
- **Windows GUI compute throughput improves substantially during interactive use**: a persistent
  thread pool, consumer reuse, pre-packed ray-filter data, and switching the app to the console
  subsystem (the window itself stays hidden on a normal launch) together close most of the
  throughput gap with the CLI (#33, #35).
- **The EV (exposure) slider no longer restarts the simulation** — dragging it just re-tones the
  accumulating frame (#31).
- **The Render panel is reorganized into Projection / View / Display / File groups**, and the
  resolution combo warns when a resolution may distort a projection (#31).
- **The raypath filter's text field uses `-` instead of `,` to separate hit values** (e.g.
  `3,5` → `3-5`); an old `.lmc` file using commas still loads (#36).
- **Crystal height and pyramid prism-height sliders use a log scale** covering 0.01–100, instead
  of a plain or sqrt scale (#36).

### Fixed
- **Rendered brightness depended on the output resolution and field of view, not just the
  scene**: the normalization formula is rebuilt from first principles so it no longer scales
  with `1/(width×height)` or counts culled rays in its intensity total. Existing configs will
  render at a different brightness (#31, #32).
- **An equirectangular render showed a visible seam at the ±180° longitude wrap** (#31).
- **A pyramid crystal with a Miller index greater than 1 simulated the wrong geometry** — an
  erroneous scaling factor is removed and Miller indices are normalized by their GCD (#32).
- **Round-tripping a config with the `kNoRandom` axis distribution through JSON could crash**
  (#32).
- **A background image path containing non-ASCII characters could fail to load on Windows**
  (#32).
- **Save (and Save As) could visibly corrupt the render preview** — saving now only refreshes
  the CPU-side texture cache instead of touching the GPU texture format (#36).

### ⚠️ Breaking Changes
- **`LUMICE_LOG_VERBOSE` is inserted into the `LUMICE_LogLevel` enum between
  `LUMICE_LOG_DEBUG` and `LUMICE_LOG_INFO`** (#33), shifting the integer value of every level
  from `INFO` onward. **What to do**: recompile against the new header; a caller that references
  levels by name is unaffected, one that hardcodes the old integer values is not.
- **`LUMICE_RawXyzResult` gains an `effective_pixels` field, and `LUMICE_RenderParam` gains a
  `norm_mode` field** (#32), backing a new (GUI-hidden, config-only) adaptive normalization mode.
  **What to do**: recompile against the new header; a caller that doesn't set `norm_mode` keeps
  the previous (absolute) normalization behavior.

## [4.1.10] - 2026-03-25

### Changed
- **Slider dragging becomes visibly smoother**: persistent worker and poller thread pools
  (replacing per-commit thread spawn/join) and reuse of the existing consumer when the renderer
  layout is unchanged together raise texture uploads during a drag from about 1 in 10 frames to
  roughly 1 in 2 (#30).

### Fixed
- **Clicking Stop and then Run again could leave the live preview stuck without resuming
  updates** (#30).

### ⚠️ Breaking Changes
- **`LUMICE_CommitConfigStruct` gains a third parameter, `int* out_reused`** (#30), reporting
  whether the existing consumer/renderer was reused instead of rebuilt. **What to do**: recompile
  against the new header and add a third argument to any existing call site — pass `NULL` if the
  reuse signal isn't needed.

## [4.1.9] - 2026-03-24

### Added
- **Ray count, Max hits, Probability, and Proportion sliders accept typed text input** for
  precise values, instead of only drag interaction (#27).

### Fixed
- **The displayed log file path didn't match its actual location** on the Windows fallback, and
  log writes could sit in the OS buffer for a while before appearing on disk — warnings now flush
  immediately and other logs flush at least once a second (#28).
- **The GUI could crash during fast slider dragging on Windows+NVIDIA** when VSync silently
  stopped limiting the frame rate (a known GLFW/driver issue), causing a busy-wait loop and
  event-queue buildup; a sleep-based fallback frame limiter now activates whenever VSync isn't
  effectively limiting (#29).

## [4.1.8] - 2026-03-23

### Added
- **`LUMICE_SetLogCallback` C API**: the GUI's logging is now sourced from the core via a
  callback instead of a separate logger instance, unifying GUI and core logging under one
  architecture (#26).
- **A collapsible GUI log panel** with a per-component level filter and file output (#26).
- **Axis Std/Range sliders use a sqrt-scale mapping**, giving about 6.7× more resolution at
  small values (0–2°) (#25).

### Fixed
- **X-Ray wireframe mode showed the wrong solid/dashed edges on a zoomed-in pyramid crystal** —
  edge front/back classification is now perspective-correct (#25).
- **The crystal preview didn't refresh after changing a Miller index** (#25).
- **Slider dragging could still show an occasional all-black preview frame**: the texture-hold
  logic that skips sparse early snapshots ran on the poller thread and could consume its
  generation counter without staging data; it now runs on the main thread with a GPU fence for
  upload synchronization (#26).

## [4.1.7] - 2026-03-21

### Added
- **`LUMICE_GetCachedStats` C API**: query the last simulation's stats without the overhead of a
  full snapshot recompute (#24).

### Changed
- **The live preview updates roughly 4× more often outside of slider dragging** (about 6→23
  FPS), by polling every 20ms instead of only once per 50ms commit cycle (#24).

### Fixed
- **Restarting a simulation via a slider drag could show a visibly flickering/dimmer frame**:
  the preview now holds the previous texture for 30ms after a restart, skipping the sparse early
  snapshots that caused the flicker (#24).
- **The GUI could briefly show a "Done" state right after a restart, before the new simulation
  had produced any rays** (#24).

### ⚠️ Breaking Changes
- **`LUMICE_RawXyzResult` gains `has_valid_data` and `snapshot_generation` fields** (#24), which
  the GUI uses to detect a genuinely new snapshot instead of guessing from polling cadence.
  **What to do**: recompile against the new header; a caller that ignores the new fields is
  unaffected.

## [4.1.6] - 2026-03-20

### Added
- **GUI logging via spdlog**, with independently configurable core/GUI log levels and a
  `--log-level` CLI option (#22).

### Changed
- **The Export button is disabled while a simulation is running** (#22).

### Fixed
- **Dragging a slider could starve the preview of new data and stutter**: the background
  worker's sleep is now interruptible (so Stop takes ~1ms instead of ~50ms) and a fast poll
  follows each restart (#22).
- **An occasional black-frame flash could appear during slider dragging** (#22).

## [4.1.5] - 2026-03-19

### Added
- **Export offers a format menu** — Screenshot, Panorama (equirect PNG), or Config JSON —
  replacing the single Export button (#21).
- **The Open dialog accepts `.json` config files** alongside `.lmc`, so a config exported as
  JSON can be reloaded directly (#21).

### Fixed
- **Dragging a slider quickly could crash the GUI**, from a race between the background poller
  and config commit (#21).
- **Rendered colors had a green tint** — the tone-mapping shader used the XYZ→RGB matrix's
  columns where it needed rows (#21).

## [4.1.4] - 2026-03-19

### Added
- **The GUI stays interactive while a simulation is running**: parameter panels remain enabled
  during a run and edits auto-commit instead of waiting for the run to finish (#20).

### Changed
- **Parameter edits during a running simulation take effect up to 4× faster**: the auto-commit
  interval drops from 200ms to 50ms, and a new C API path (`LUMICE_CommitConfigStruct`) commits a
  config struct directly instead of round-tripping through JSON — together raising slider-drag
  restarts from 18 to 84 per 5 seconds (#20).

### Fixed
- **Infinite-ray-mode renders could flash an intermittent all-black frame**, from the snapshot
  buffer being mutated between being read and being copied out (#20).

## [4.1.3] - 2026-03-17

### Fixed
- GUI no longer stutters during long simulations (moved server polling to background thread)
- Unicode superscript characters replaced with ASCII in ray number display

## [4.1.2] - 2026-03-16

### Fixed
- Windows exe now statically links GCC runtime (no more `libgcc_s_seh-1.dll` / `libwinpthread-1.dll` missing errors)
- Release workflow `if` conditions fixed for macOS signing secrets

## [4.1.1] - 2026-03-16

### Fixed
- macOS deployment target set to 13.0 (was defaulting to runner OS version 15.0)
- macOS release binaries now code-signed and notarized (Developer ID + Apple notarization)
- `version.py` encoding fix for Windows (`utf-8` explicit)
- Git LFS checkout enabled for CI/Release GUI builds and E2E tests

## [4.1.0] - 2026-03-15

### Added
- Application icon for macOS and Windows (generated from source PNG)
- macOS `.app` bundle with `Info.plist` and icon (Finder-friendly)
- Windows GUI subsystem (hidden console) with embedded icon resource
- Icon generation script (`scripts/generate_icons.sh`)
- Windows CI and Release support (GitHub Actions)
- Preview aspect ratio presets, image export, background overlay, ray number formatting

## [4.0.0] - 2026-03-12

### Added
- GUI application (Dear ImGui + GLFW + OpenGL) with crystal preview, simulation control, and render preview
- `.lmc` binary file format for GUI project save/load
- GUI automated tests (ImGui Test Engine) with visual regression
- GitHub Actions CI pipeline (Ubuntu x64/ARM64, macOS ARM64, Windows x64)
- Release workflow with automated packaging on tag push
- Linux OpenGL support for GUI build
- `version.py` script for version consistency checking and management
- `.editorconfig`, PR/Issue templates, Dependabot configuration
- `CONTRIBUTING.md` with development workflow documentation

### Changed
- Project version updated from 2.1.1 to 4.0.0 (aligning with git tags)

### Fixed
- `asin()` NaN causing white pixel artifacts on ARM64
- Crystal preview coordinate transform (Core Z-up to screen Y-up)
- Various GUI interaction and rendering fixes

## [3.4.1] - 2026-03-09

### Added
- Fisheye projection support (equidistant, equisolid, stereographic, orthographic)
- E2E test infrastructure under `test/e2e/`

### Fixed
- `asin()` input clamping to prevent NaN pixel artifacts
- FOV consistency: corrected f→fov conversion per projection model

## [3.4.0] - 2026-03-02

### Changed
- Simplified JSON configuration format: flattened scene/light/project structure
- Scattering config restructured from parallel arrays to entry-based format
- `ray_num` uses `"infinite"` string instead of `-1`
- Removed unused `StreetLightParam` and `view.distance` config

## [3.3.0] - 2026-02-24

### Added
- Performance optimization: deterministic crystal caching and buffer reuse
- `BM_SimLoop` single-thread benchmark

### Changed
- Deleted `matlab/` directory, promoted `cpp/` contents to root
- Dual-language README (English + Chinese)

### Fixed
- `CommitConfig` race condition causing benchmark SIGSEGV
- Documentation corrections across `doc/` and README

## [3.2.0] - 2026-02-17

### Changed
- Project renamed from IceHalo to **Lumice** (namespace, CMake, C API, documentation)
- C API prefix changed from `HS_*` to `LUMICE_*`, header from `icehalo.h` to `lumice.h`
- Replaced raw `new` with `std::make_unique` throughout codebase
- Refactored logging system to instance-level logger control via spdlog

## [3.1.0] - 2026-02-10

### Changed
- Eliminated `FOR_TEST`, `RANDOM_SEED`, `MULTI_THREAD` compile switches
- Unified test infrastructure (removed `icehalo_test_lib`)
- Migrated dependencies to CPM.cmake with URL-based downloads

### Removed
- Deprecated benchmark files

## [3.0.0] - 2025-12-19

### Added
- C API documentation and developer guide
- Doxygen configuration for API documentation

### Changed
- Major codebase modernization: CMake build system cleanup, dependency management
- V3 rewrite with clean namespace structure

## [2.3.0] - 2021-09-29

### Changed
- Server architecture improvements
- Configuration parsing enhancements

## [2.2.0] - 2021-03-26

### Changed
- Rendering pipeline updates

## [2.1.2] - 2020-02-16

### Fixed
- Minor bug fixes

## [2.1.1] - 2020-01-27

### Fixed
- Minor bug fixes and stability improvements

## [2.1] - 2019-03-25

### Added
- Multi-scattering support improvements

## [2.0] - 2019-03-11

### Added
- Multi-scattering simulation support
- Server/client architecture

### Changed
- Major architecture rewrite

## [1.2] - 2019-03-02

### Added
- Natural color rendering based on spectrum simulation

## [1.1] - 2019-02-19

### Added
- Configuration file support

## [1.0] - 2019-02-16

### Added
- Initial release
- Basic ice crystal halo simulation
- Support for common crystal types (hexagonal prism, plate, column)

[5.3.0]: https://github.com/LoveDaisy/Lumice/compare/v5.2.3...v5.3.0
[5.2.3]: https://github.com/LoveDaisy/Lumice/compare/v5.2.2...v5.2.3
[5.2.2]: https://github.com/LoveDaisy/Lumice/compare/v5.2.1...v5.2.2
[5.2.1]: https://github.com/LoveDaisy/Lumice/compare/v5.2.0...v5.2.1
[5.2.0]: https://github.com/LoveDaisy/Lumice/compare/v5.1.0...v5.2.0
[5.1.0]: https://github.com/LoveDaisy/Lumice/compare/v5.0.1...v5.1.0
[5.0.1]: https://github.com/LoveDaisy/Lumice/compare/v5.0.0...v5.0.1
[5.0.0]: https://github.com/LoveDaisy/Lumice/compare/v4.7.8...v5.0.0
[4.7.8]: https://github.com/LoveDaisy/Lumice/compare/v4.7.7...v4.7.8
[4.7.7]: https://github.com/LoveDaisy/Lumice/compare/v4.7.6...v4.7.7
[4.7.6]: https://github.com/LoveDaisy/Lumice/compare/v4.7.5...v4.7.6
[4.7.5]: https://github.com/LoveDaisy/Lumice/compare/v4.7.4...v4.7.5
[4.7.4]: https://github.com/LoveDaisy/Lumice/compare/v4.7.3...v4.7.4
[4.7.3]: https://github.com/LoveDaisy/Lumice/compare/v4.7.2...v4.7.3
[4.7.2]: https://github.com/LoveDaisy/Lumice/compare/v4.7.1...v4.7.2
[4.7.1]: https://github.com/LoveDaisy/Lumice/compare/v4.7.0...v4.7.1
[4.7.0]: https://github.com/LoveDaisy/Lumice/compare/v4.6.1...v4.7.0
[4.6.1]: https://github.com/LoveDaisy/Lumice/compare/v4.6.0...v4.6.1
[4.6.0]: https://github.com/LoveDaisy/Lumice/compare/v4.5.1...v4.6.0
[4.5.1]: https://github.com/LoveDaisy/Lumice/compare/v4.5.0...v4.5.1
[4.5.0]: https://github.com/LoveDaisy/Lumice/compare/v4.4.3...v4.5.0
[4.4.3]: https://github.com/LoveDaisy/Lumice/compare/v4.4.2...v4.4.3
[4.4.2]: https://github.com/LoveDaisy/Lumice/compare/v4.4.1...v4.4.2
[4.4.1]: https://github.com/LoveDaisy/Lumice/compare/v4.4.0...v4.4.1
[4.4.0]: https://github.com/LoveDaisy/Lumice/compare/v4.3.6...v4.4.0
[4.3.6]: https://github.com/LoveDaisy/Lumice/compare/v4.3.5...v4.3.6
[4.3.5]: https://github.com/LoveDaisy/Lumice/compare/v4.3.4...v4.3.5
[4.3.4]: https://github.com/LoveDaisy/Lumice/compare/v4.3.3...v4.3.4
[4.3.3]: https://github.com/LoveDaisy/Lumice/compare/v4.3.2...v4.3.3
[4.3.2]: https://github.com/LoveDaisy/Lumice/compare/v4.3.1...v4.3.2
[4.3.1]: https://github.com/LoveDaisy/Lumice/compare/v4.3.0...v4.3.1
[4.3.0]: https://github.com/LoveDaisy/Lumice/compare/v4.2.8...v4.3.0
[4.2.8]: https://github.com/LoveDaisy/Lumice/compare/v4.2.7...v4.2.8
[4.2.7]: https://github.com/LoveDaisy/Lumice/compare/v4.2.6...v4.2.7
[4.2.6]: https://github.com/LoveDaisy/Lumice/compare/v4.2.5...v4.2.6
[4.2.5]: https://github.com/LoveDaisy/Lumice/compare/v4.2.4...v4.2.5
[4.2.4]: https://github.com/LoveDaisy/Lumice/compare/v4.2.3...v4.2.4
[4.2.3]: https://github.com/LoveDaisy/Lumice/compare/v4.2.2...v4.2.3
[4.2.2]: https://github.com/LoveDaisy/Lumice/compare/v4.2.1...v4.2.2
[4.2.1]: https://github.com/LoveDaisy/Lumice/compare/v4.2.0...v4.2.1
[4.2.0]: https://github.com/LoveDaisy/Lumice/compare/v4.1.14...v4.2.0
[4.1.14]: https://github.com/LoveDaisy/Lumice/compare/v4.1.13...v4.1.14
[4.1.13]: https://github.com/LoveDaisy/Lumice/compare/v4.1.12...v4.1.13
[4.1.12]: https://github.com/LoveDaisy/Lumice/compare/v4.1.11...v4.1.12
[4.1.11]: https://github.com/LoveDaisy/Lumice/compare/v4.1.10...v4.1.11
[4.1.10]: https://github.com/LoveDaisy/Lumice/compare/v4.1.9...v4.1.10
[4.1.9]: https://github.com/LoveDaisy/Lumice/compare/v4.1.8...v4.1.9
[4.1.8]: https://github.com/LoveDaisy/Lumice/compare/v4.1.7...v4.1.8
[4.1.7]: https://github.com/LoveDaisy/Lumice/compare/v4.1.6...v4.1.7
[4.1.6]: https://github.com/LoveDaisy/Lumice/compare/v4.1.5...v4.1.6
[4.1.5]: https://github.com/LoveDaisy/Lumice/compare/v4.1.4...v4.1.5
[4.1.4]: https://github.com/LoveDaisy/Lumice/compare/v4.1.3...v4.1.4
[4.1.3]: https://github.com/LoveDaisy/Lumice/compare/v4.1.2...v4.1.3
[4.1.2]: https://github.com/LoveDaisy/Lumice/compare/v4.1.1...v4.1.2
[4.1.1]: https://github.com/LoveDaisy/Lumice/compare/v4.1.0...v4.1.1
[4.1.0]: https://github.com/LoveDaisy/Lumice/compare/v4.0.0...v4.1.0
[4.0.0]: https://github.com/LoveDaisy/Lumice/compare/v3.4.1...v4.0.0
[3.4.1]: https://github.com/LoveDaisy/Lumice/compare/v3.4.0...v3.4.1
[3.4.0]: https://github.com/LoveDaisy/Lumice/compare/v3.3.0...v3.4.0
[3.3.0]: https://github.com/LoveDaisy/Lumice/compare/v3.2.0...v3.3.0
[3.2.0]: https://github.com/LoveDaisy/Lumice/compare/v3.1.0...v3.2.0
[3.1.0]: https://github.com/LoveDaisy/Lumice/compare/v3.0.0...v3.1.0
[3.0.0]: https://github.com/LoveDaisy/Lumice/compare/v2.3.0...v3.0.0
[2.3.0]: https://github.com/LoveDaisy/Lumice/compare/v2.2.0...v2.3.0
[2.2.0]: https://github.com/LoveDaisy/Lumice/compare/v2.1.2...v2.2.0
[2.1.2]: https://github.com/LoveDaisy/Lumice/compare/v2.1.1...v2.1.2
[2.1.1]: https://github.com/LoveDaisy/Lumice/compare/v2.1...v2.1.1
[2.1]: https://github.com/LoveDaisy/Lumice/compare/v2.0...v2.1
[2.0]: https://github.com/LoveDaisy/Lumice/compare/v1.2...v2.0
[1.2]: https://github.com/LoveDaisy/Lumice/compare/v1.1...v1.2
[1.1]: https://github.com/LoveDaisy/Lumice/compare/v1.0...v1.1
[1.0]: https://github.com/LoveDaisy/Lumice/releases/tag/v1.0
