[中文版](06-raypath-analysis_zh.md)

# Raypath Analysis and Path Inspector

Analyze separates two questions: **which paths contribute light to this scene or sky
region**, and **what one literal path does at a chosen pose or sky direction**.
MC discovery answers the first; analytic Inspector panes answer the second for Sun scenes.
Lamp distance contributions use sampled aggregate readouts in the same Inspector window.

## Lamp discovery

Lamp supports the same **Run → Analyze → Run Analyze** flow, **Whole sky** and **Point**
cone targeting, list selection, search, physical **P/B/D** grouping, CSV and applicable
**Exclude**. The Render picture stays on screen. A row is selected only by an explicit
click or search action. Selecting a single-crystal Lamp row displays **Lamp Outline**
on the sky canvas (default on) for supported 1-DOF/2-DOF paths such as Plate, Column,
Parry, Lowitz and fixed-tilt spin. Hover a segment for its observer-distance endpoint values in **meters**.
This read-only overlay leaves orbit, zoom and Point ROI marker/Alt-click gestures intact;
ordinary clicks do not select analytic nodes or query Fibers. Double-click or **Inspect Path**
opens the unified Inspector for a frozen single-crystal row. Analytic Profile, Fiber, Blur
and u-Sphere remain Sun-only.

You can double-click an unselected row directly in either Whole sky or Point. The
first click previews it; selection, sampling, cancellation and row changes keep the
list rows in place. The fixed status area below the table shows discovery and preview
status, failures and **Stop MC sample / Retry MC sample**. Scroll that area for longer
selection details. The **(i)** beside **AnalysisList** explains CPU sampling provenance,
coverage limits and energy/uncertainty columns.

The Lamp Inspector first opens as a compact window at the lower left (up to
720×380 design pixels, with width/height limited to 65%/42% of the available work area).
The sky center stays exposed while you brush the distance plot. Move or resize the
window as needed; switching paths and repeating Analyze retain your layout,
pane dividers and layer choices. Saved layouts take precedence over this default,
and detached windows remain supported.

Read each status by its named task:

| Status owner | What it tells you |
|---|---|
| **Discovery** | List acquisition: waiting, running with partial rows, stopping, stopped, completed, interrupted or final-read failure. “Completed (list only)” makes no claim about the selected path or geometric coverage. |
| **Path query** | Selected-path geometry work is running, settled, failed or stopped. Settled means the query has returned, not that every boundary was found. |
| **Lamp Outline** | Sampled geometry is pending, unavailable, partial/refused, stopped, or its search has finished. Partial geometry stays visible; member/API warnings refer to the outline only. “None sampled” does not prove absence. |
| **MC sample / MC Path Preview** | CPU capture and distance/sky reduction have their own progress, stop, memory/coverage errors and finite-sample completion. The preview separately says **visible** or **hidden**. An open Inspector continues sampling and distance updates with the preview hidden. |

The bottom bar's **MC ready / MC done** describes the Render simulation. Its **Background** indicator means work is still active; hover it to see
the separate discovery, path query and MC sample states. The sky spinner names
path query and/or MC sample work. An outline warning does not invalidate an available MC distance
estimate; an MC failure does not certify or invalidate geometric coverage. Inspect
the status area below the list (scroll for details) and the Inspector footer for
the relevant reason. No selected path produces an explicit empty Inspector rather
than a success label. Stopping discovery or geometry work retains available list/geometry results;
stopping the MC sample releases its capture and requires an explicit retry. Retrying
with the Inspector open preserves the preview visibility you chose.

**MC Path Preview and Distance Profile:** opening an eligible frozen Lamp row's
Inspector automatically samples the path on CPU (32 MiB capture / 16 MiB reduction)
and enables its main-canvas preview. Sampling always covers **Whole Sky**, even for a
path discovered in Point Cone. **Layers → MC Path Preview** controls the canvas overlay;
turning it off leaves an open Inspector's distance profile available. With Inspector closed,
turning it on starts sampling on demand.

The existing canvas controls offer **MC Image** (the original Render), **MC Path Preview**
(the independent path sample), and **Lamp Outline** in Layers. They can be toggled independently.
Preview defaults to **Fixed**: all distance slices share this path's full-distance sky peak.
**Auto** explicitly stretches the current slice to its own peak. Both are relative heatmaps,
not Render absolute brightness. Zero-contribution background leaves MC Image visible;
unavailable cells retain a hatch. Valid cells interpolate on the **256×128** sky atlas.

Left-drag empty plot space to create **Distance Range** `[lower, upper)` in meters,
even from the default full range. Drag inside the outlined interval to move it; drag either
edge to resize (edges have priority). The translucent amber area marks the selected side;
bright amber boundaries and small handles mark the original interval, including when inverted. Linear movement preserves meter width; log movement
preserves the endpoint ratio. The whole interval stops at the plot boundary. **Invert**
selects outside the outlined interval; that same interval remains the drag target.
Right-drag also creates a range. **Esc** restores the range before the current drag;
double-click empty space or **Reset** restores all distances and clears Invert.
Exact numeric bounds can include tails; editing retains full precision while idle values
use compact significant digits. The sky and current readouts update during dragging,
reducing the retained capture without retracing.

One full-distance reference curve shows contribution per meter, normalized by emitted
exposure. The linked right axis shows full-path **%/m**, including tails in its denominator;
actual meter bin widths apply on both linear and log axes. Hover gives distance, density,
whole-bin percentage, raw Y, standard error (or unavailable) and gesture hints. Current range,
selected percentage and sample counts stay beside the plot. The blue curve has a light fill;
its vertical range follows contribution values with 10% headroom. SE remains a numeric
readout in hover and sampling details. Sampling details and tails are collapsible
in **Text Information**. SE describes finite independent CPU replications, not convergence,
a confidence bound or a full Render decomposition. Tails have mass without an invented density.

**Lamp Outline approximation:** an ideal omnidirectional point source, ignoring finite
lamp radius, orientation broadening and the beam cone. Hover the **(i)** beside
**Lamp Outline** on the sky for these assumptions, including an explicit beam-enabled
notice and the sampled-search limitation. Colored line samples label only boundary
types actually drawn in the current view. Pending, incomplete/refused, unavailable
and error states remain separate visible warnings; they are never pink Fold legend entries.
It uses the frozen source direction/distance and nominal crystal at n = 1.31. Fold,
aperture, internal TIR, entry/exit grazing and corner curves are clipped to the frozen
crystal layer `[z_min, z_max]` and observer-centered range. No extra curves are drawn
on the clipping planes or range sphere. The finite sampled search is not a completeness
proof; distances beyond 1000 lamp distances and non-isolated placement continua are
omitted. Random 3-DOF, single-face paths and lamps near zenith/nadir are unavailable.

**Layers → Eye-adjacent Arcs** is an independent, default-off b → 0 reference, available
only when the frozen crystal layer contains the observer (`z = 0`, including its boundary).
It stays read-only and supplies no Lamp brightness or distance profile. The outline
is geometric support information, not an intensity, broadband or extinction measurement.

The analysis freezes the complete submitted source, spectrum, crystals, entry proportions,
filters, beam, sphere radius, range, crystal bounds, eye reference and extinction, together
with the ROI and run identity. Live edits do not reinterpret old rows. Refresh with Run
and then Run Analyze after scene edits. An open Inspector retains its frozen snapshot and
shows a scene-changed warning; main-canvas overlays clear. Same-source Run and Run Analyze
keep an open Inspector in place with its layout and
display preferences. During Analyze the previous frozen path stays labeled as old data;
main-canvas overlays clear. A complete successful final read follows the same crystal
and physical path class if uniquely identifiable. Otherwise the window stays open with
“not found in this run” or an identity warning; click another row to continue. Stopped,
failed, interrupted or pending reads keep the previous result with unresolved presence.
A closed window never opens from a later result. Source switches and document replacement
reset the Inspector. Moving the Point marker, Alt/Option placement or switching
Whole sky/Point only makes the discovery table need refresh; the table keeps its
captured region and center (shown in its information tooltip). Display radius
recalculates the recorded rings about that captured center. These actions preserve
the selected path, Whole Sky inspection and distance interval, and current overlays,
even with the Inspector closed. Dragging the marker follows every held move until
release or explicit cancellation. Returning it to the captured location clears the
ROI warning. ROI edits during Analyze also preserve follow intent. A successful
unique match restores MC Path Preview when it was enabled, even with MC Image off;
a preview you disabled stays off. Clear, missing selection or symmetry changes
leave an open Lamp window empty, remove the old title and revoke pending follow;
a failed symmetry read retains the previous table and labels its actual reduction.
The selected summary gives **nominal crystal** wedge/slab/orientation-family readouts at
**n = 1.31**, not a Lamp sky position, broadband measurement or unique physical ray.

**Coverage:** this is a separate CPU single-scattering discovery run over the first
scattering layer, not a decomposition of the retained Render pixels. Ordinary chain
tracing bypasses the Render direct-transmission integration and selected-exit optimizations.
Direct paths can be missing or biased; source-height degeneracies and low-sample artifacts
remain possible. Zero recorded paths do not establish physically zero light. The CSV
records this provenance. Energy shares describe recorded discovery energy in the stated
region. Entries sharing a crystal are aggregated; the list has no per-entry energy or
joint distance/placement samples. **+/-** remains a counting heuristic, not a confidence interval for weighted,
correlated events; the separate takeover bound and **other (not recorded)** bucket still
report bounded-record loss.

Physical P/B/D classes may differ from filter label orbits, especially for asymmetric
crystals. Exclude writes literal members when label symmetry would enlarge a new filter.
It refuses an existing Out filter whose symmetry cannot express exactly that physical
class; use a filter without symmetry or edit it directly. In-filter and multi-layer
exclusions retain their existing restrictions. Class expansion can include unobserved
members; it does not certify that each member contributed measurable energy.


## Discover contributing paths

Switch the top bar from **Render** to **Analyze**. The three-column workspace shares
the scene document with Render: crystals, Sun and view controls are on the left,
the main picture in the middle, and AnalysisList on the right. Use the top-bar **Run**
to render the scene first if no MC image/server is available. Choose **Whole sky**
or **Point** (the initial choice), set the cone radius and ray budget in **Options**,
then explicitly press **Run Analyze**. Stop drains the discovery run and retains its final
partial table, labeled **Discovery stopped: partial results.** in the workspace and CSV.
Before the first frame the workspace shows a waiting status; a completed budget is labeled
**Discovery completed (list only).** Selecting a row
or opening the Inspector does not start one. Drag the Point marker or Alt/Option-click
the picture to place the cone; ordinary drag and wheel remain camera gestures.

The main picture combines the MC preview with the selected path's Sky Map. **Layers**
independently controls **MC Image**, **Path Density**, **Arc Curves**, **Blur Band**,
**Dispersion**, **TIR Markers**, **TIR Arcs**, **Corridor Walls** and **Optical Bounds**
(the last four start off except TIR Arcs). MC and Density together blend a
dim MC reference with diagnostic brightness; neither layer on leaves the enabled
curves on dark sky. Density is screen-only: screenshots, full-sky exports and the
Render workspace do not inherit it. Ordinary stationary clicks on visible arcs
select native nodes; an empty-sky click queries an independent 3D Fiber. These
path picks require an inspectable single-crystal selection and do not move the ROI.

Sun **Entry Grazing** and **Exit Grazing** are separate, default-off items in
**Layers** and the Inspector's **Overlays** menu. They share eligibility and state:
an entry/exit path with at least two faces and a Q² reference with exactly two free
axes (Column or Lowitz). Green solid entry and orange dash-dot exit remain
independent of Arc Curves. They are read-only optical limits that **ignore finite
aperture**, allow partial reflections and imply no ray, flux or Profile. They never
intercept ordinary arc/sky picks, Point marker drags or Alt/Option ROI placement.
Parallel slab limits coincide and appear under Entry only. Unsupported contexts
explain disabled items; Lamp uses its separate Lamp Outline layer. Computation starts on demand,
stops when both toggles or the last display host close, and rejects old
path/skeleton/generation completions. A pending/incomplete/none-sampled legend and
per-member Diagnostics describe the finite search; no segments is not proof of
absence. Hiding a layer preserves the current Inspector selection and plots.

The AnalysisList presents path identity, energy share, cumulative share and uncertainty.
P/B/D grouping merges physically equivalent paths; it does not change their total
energy. The filter editor's similarly named bits mean label equivalence, which can
cover more paths on a restricted crystal or orientation law.

Search filters positive-energy rows by case-insensitive substring without changing
the captured shares or cumulative percentages. Enter selects/reveals the first match;
typing alone leaves selection unchanged. Clear the search to restore all rows and **other (not recorded)**.
**Export CSV** exports the captured table, not only the search matches. **Exclude**
writes a selected eligible path's filter through the shared scene document; it is
not a new analytic query. Multiple-scattering rows, stale scenes and incompatible In
filters have explicit refusals. Pending, stale, stopped, partial and unavailable
results remain distinct; a displayed result must not be read as a measurement of a
later edited scene. A scene mismatch clears main-picture path ink back to MC until
another explicit Analyze capture; the old table remains readable with a refresh warning.

## Inspect one literal path

For Sun, select a row to preview its path, read the compact path/decomposition summary and
press **Inspect Path** (or double-click the row). Opening the single Inspector window
reuses the selected path's runtime rather than restarting an identical query.
Its contribution curve sits above side-by-side sky and crystal panes, with a
collapsible **Text Information** sidebar and three draggable dividers. One
shared cursor drives all views:

- **Sky Map**: the default lower-left pane shares the main sky camera and cursor,
  with native Family / Caustic / Collapsed / Fiber curves and available local
  blur/chromatic information. Arcs appear while on-demand density is computing;
  the bottom status bar reports that work. Layer switches change drawing and picks,
  not physics. For two-free-axis reference manifolds such as Column and Lowitz,
  **Overlays → TIR Arcs** shows dashed cyan internal critical-angle arcs; select a
  step/face/piece in the Arc selector to link its local-sheet profile, sky, u-Sphere and crystal.
  **Corridor Walls** shows dotted neutral geometry only, with no selection or profile;
  both layers also obey **Arc Curves**.
- **u-Sphere**: switch from Sky Map to an interactive 3D Globe of crystal-frame
  source directions. Blue boundaries, dashed orange TIR arcs, coarse deflection
  contours and critical points explain the retained support; the native trajectory
  and dot follow the shared cursor. Drag to orbit, wheel to zoom, Reset or double-click
  to restore the path-relative view. Click a visible front-side trajectory node to
  select it. Back-side physical ink is clipped and a back-side cursor is hollow and
  labeled; finite-search coverage and refusals are not evidence of empty support.
- **3D Crystal & Ray Trace**: the selected pose's recovered contacts and directions,
  in **World** or **Crystal** coordinates, with cumulative **Energy %** and optional
  face tags under Overlays. Orbit/zoom/reset change observation, not the physical
  pose. A refused recovery does not produce an approximate replacement ray.
- **Arc** / Fiber plot: the header reads **Arc**, **TIR / local sheet**, or a
  coordinate-labeled Fiber title according to context. In ordinary Arc/Fiber profiles,
  Total and toggleable native density, area, transmission and applicable geometric factors share a log10 axis with **Fit** / **Full** ranges.
  Poles are labeled, physical zeros stay explicit and unavailable stretches break
  ink. Hover previews a node; click/drag locks it and moves the sky, globe and ray
  together. **T_B/T_R** adds the blue/red transmission ratio on its own right axis and
  links spectral-event marks across views; these compare explicit refractive indices,
  not an integration of the MC spectrum.
- **Text Information**: decomposition, qualified current-node optics, blur and
  dispersion, plus expandable Terrain Claims and Diagnostics. Terrain is requested
  explicitly; readouts do not implement a second set of physics. Under **Selected optical summary**,
  hover a step/face row's label or value to preview its single-interface Fresnel factor along a
  supported native profile; **Pin** keeps one curve, **Unpin** clears it, and another Pin replaces it.
  They use the reference index and are unavailable for aggregate Collapsed Arc or Random Radial statistics.

For a **Random 3D** reference, the profile automatically shows **Radial I(delta)**, the single
literal path's Haar-uniform SO(3) radiance versus deflection; click/drag to link the sky ring,
u-Sphere contour and crystal witness, or select an entry in **Text Information → Radial Features**.
The radial legend's **I_R / I_B** toggles the red/blue comparison radiance curves.
**Overlays → Optical Bounds** adds optical bounds and closed critical rings; an independent
empty-sky Fiber pick offers **Back to Radial** to restore the saved radial cursor.

The Inspector starts from a **literal path** and expands the requested physical
P/B/D class into sky-distinct representatives. Exact retained proper rotations may
merge members with conserving multiplicity; improper mirrors remain separate.
The member selector keeps the profile, crystal and u-Sphere together. The reference
manifold follows the captured axis-law recommendation automatically; it does not
replace the actual axis density. BandSum sums the representatives' physical brightness
with multiplicities, displays it on a relative-log scale, and is not the D65 render,
a display exposure or a convergence certificate. Pinned, truncated, refused and
partial answers retain their qualifications; rank-zero answers retain total power.

For a **Collapsed Arc**, the default profile is the whole-fiber average area ×
transmission, with area and effective-transmission components. **Weighted density**
uses the captured orientation law; Text Information retains the separate whole-fiber
integral and dominant witness. **Inspect Fiber** queries the selected base node;
the curve selector distinguishes **Family (Q^2) / Sky-point fiber #n** from
**Off-family SO(3) / Sky-point fiber #n**, selecting an available in-family branch first.
The header follows the branch: **Fiber (Q^2)**, **Off-family SO(3) Fiber** or
**Full SO(3) Fiber**, followed by sky altitude and azimuth; there is no separate domain selector.
If no selectable branch is discovered, the evaluated Q² section remains inspectable. **Back to Arc**
restores the saved branch/node. Independent sky picks instead discover full-dimensional
Fibers; empty-result explanations and contribution shares describe finite discovered
support, not guaranteed completeness or whole-sky extinction.

The header shows **Stop** while work is busy and **Retry** otherwise. Closing the
window, adjusting dividers/layers or moving its camera is not a discovery run.
Replacing a document/path invalidates older query intents; cancellation and revision
fences prevent stale adoption. Stop may wait for a finite operation to drain, but
cannot turn its obsolete answer into a new success.

## Command line and integration

`Lumice analyze` retains CPU Monte Carlo discovery and CSV output:

```bash
Lumice analyze -f examples/config_example.json --roi cone --center 43,0 --radius 2 --csv out.csv
Lumice analyze -f config.json --symmetry none --rays 5M --seed 7
```

`--center <alt>,<az>` takes one comma-separated argument: the sky point's **absolute
altitude and azimuth** in degrees, not an offset from the Sun. The Sun is at
`<sun_altitude>,<light_source.azimuth>` (`light_source.azimuth` defaults to `0` when omitted);
`--roi cone` requires both `--center` and `--radius`.
The example targets altitude 43°, azimuth 0° in the bundled example scene; for another
scene, choose the sky direction of the halo you want to analyze. An empty table means
this discovery run recorded no paths in that region, not proof of physically zero light.

The CLI additionally supports `--roi frame`; see the [CLI quickstart](03-cli-quickstart.md)
for budgets, record capacity and reproducibility. `render` and `benchmark` also remain.
The former `raypath` survey/point/probe/report CLI is retired without an alias.
Deterministic C integrations use `lumice_analyze.h`, not the removed `lumice_raypath.h`.

## Further reading

- [Current interaction contract](../gui/analyze-interaction-contract.md)
- [Inspector runtime, measures and views](../gui/path-inspector.md)
- [C API reference](../interfaces/c_api.md)
- [Filter and physical-grouping symmetry](../raypath/raypath-symmetry.md)
- [Historical v1 user guide](../archive/raypath-analysis-guide-v1.md) — retired instructions only
