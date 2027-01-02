# Analyze v2 interaction boundaries

This is the current product boundary for the MC discovery workspace and its
Path Inspector. It replaces the [historical workspace contract](../archive/analyze-interaction-contract-2026-11-04.md),
whose automatic diagnostics, two inspection windows and detailed layout rules
are not compatibility requirements. This contract owns user-observable action routing,
eligibility and result-lifetime boundaries. The [user manual](../user-manual/06-raypath-analysis.md)
owns workflows and interpretation; the [Inspector module](path-inspector.md) owns
runtime architecture and numerical measures. This contract is not a verification report.

## 1. Workspace: discover and select

The workspace answers one question: which raypaths contribute to this scene or
selected sky region?

Lamp admits independent CPU discovery over the first scattering layer. Results
retain the submitted scene and request identity; live edits never reinterpret them.
Selection exposes nominal crystal readouts, search, CSV and applicable Exclude.
Moving the Point center (including Alt/Option placement) or switching Whole sky/Point
only marks the discovery table as needing refresh. Its captured region, center and
result identity remain available; it never represents a newly moved ROI. Display
radius sums the existing recorded rings about the captured center. These controls
retain the selected physical path, Whole Sky Inspector/sample/reduction, distance
interval and main-canvas overlays, with or without an open Inspector. A held ROI
press owns every move until release or explicit cancellation; path result changes
may cancel only a path-owned press. Symmetry changes still withdraw selection.
Live scene edits retain frozen inspection, warn that the scene changed, and clear
main-canvas overlays. Returning the ROI to its captured location removes only the
ROI warning; returning a scene edit does not silently reinstate withdrawn ink. Source switches and
document replacement close/reset the Inspector. Repeated same-source Lamp Analyze
keeps an already-open Inspector, its window geometry, layout and display preferences;
a closed Inspector never opens automatically. While discovery is running, draining,
stopped, interrupted or its final read failed, the old frozen path remains explicitly
identified as previous data with unresolved presence, and cannot supply main-canvas ink.
Only natural completion with a successful final immutable read may follow the same
stable document crystal and complete physical face-word class into the new capture.
First-reference engine IDs, display names and row order never establish identity.
Split/merged classes, duplicates and unavailable identity refuse automatic matching.
A completed run with no match leaves the window open with “not found in this run”
(no claim of physical zero); an ambiguous/unavailable match has its own empty-state
notice. Clicking another valid row immediately fills that host without a focus request.
A uniquely matched final result restores the user's MC Path Preview preference,
including when MC Image is off; a preview the user switched off stays off. ROI
changes during the run do not revoke this follow. A selected path can follow with
the Inspector already closed, without opening it. Clear, missing selection and
symmetry changes withdraw selection and path results, clear the old path title,
and keep any open Lamp host empty; they also revoke pending follow intent.
User close revokes follow before late completions and releases frozen sampling when
there is no valid canvas consumer. Source/document isolation and Sun behavior remain
unchanged. Selecting a supported 1/2-DOF
single-crystal row activates **Outline** (default on); hovering its read-only
segments reports observer-distance endpoint values in meters. **Eye-adjacent Arcs**
is separate and default off, enabled only when the frozen layer contains z = 0,
including its boundary. Both leave camera/ROI gestures intact and supply no arc-node
or Fiber picks. The Lamp host first opens at a generous lower-left size, leaving
the upper sky exposed. Saved/manual geometry takes precedence, and neither row
replacement nor repeat discovery repositions it.
A frozen single-crystal Lamp row opens the unified Path Inspector
via double-click or Inspect Path. Its Distance Profile and Text Information panes
are capability-driven; analytic Profile, Fiber, Blur and u-Sphere remain Sun-only.
**MC Path Preview** in Layers defaults off and controls only the main-canvas overlay.
Opening an eligible frozen Lamp row's Inspector automatically requests an independent
single-layer CPU sample (32 MiB capture, 16 MiB reduction) and enables its main-canvas
preview. No Inspector checkbox is required. Sampling and distance readouts remain active
when the canvas toggle is off while Inspector is open. With Inspector closed, enabling
the canvas toggle requests sampling on demand. This is not a full Render decomposition.
Both SelectedLamp and LampQuery always cover **Whole Sky**, independent of whether
Discovery used Whole Sky or Point Cone; there is no Inspector scope toggle.
The Y/sr equal-solid-angle sky atlas uses **256×128** cells with valid-only bilinear
interpolation, wrapping longitude and clamping polar rows. Outline remains independent.
Status reports pending, cancellation, memory limits and unsupported scenes; Stop MC sample/Retry MC sample
is explicit. Row/source replacement fences stale completions. Live scene edits keep the
frozen Inspector available while suppressing main-canvas overlays until fresh Analyze.
Left-drag empty Distance Profile space to create `[lower_m, upper_m)`, including from
the default full range. Edge hit zones take priority over interior translation, then
creation. Right-drag also creates. Translation preserves metres on linear axes and
endpoint ratio on log axes, stopping the whole interval at plot bounds. Invert selects
outside the outlined interval; that interval remains the manipulation target. Translucent
amber fill marks the selected side; bright amber boundaries and small handles stay on the
original interval, including when inverted. Esc restores the pre-drag interval. Empty-space double-click and Reset restore `[0,infinity)`
and clear Invert. Exact inputs can include tails, with round-trip editing precision
and compact idle values. The two-row controls keep Invert/Reset reachable in narrow hosts.
Each held-frame edit requests a revision-fenced reduction of the same capture; current
readouts and main-sky pixels update during the drag. No earlier completion may overwrite
newer selection. Pending readouts are explicitly updating, never relabeled old results.

The single main curve is full-distance contribution per metre normalized by emitted
exposure, in blue with a light fill. The vertical range uses finite curve values plus 10%
headroom (or 1 for an empty/zero curve), without reserving space for uncertainty.
The linked right axis is full-path percent per metre:
its limits are the left limits multiplied by `100 / full_path_contribution`.
An unavailable/zero denominator omits that axis. Both axes use actual metre widths,
including nonuniform/log bins; selection never changes their denominator. Hover shows
distance, density, whole-bin percentage, raw Y, numeric SE and contextual gestures. Missing
SE is explicitly unavailable; sampling details retain replication and precision readouts.
Range, selected percentage and sample counts remain visible by the plot; tails and statistical details are collapsible.
The 64-bin adaptive linear/log references and the 256×128 sky atlas belong to the same
Whole Sky capture and survive brushes, inversion and axis switching without retracing.

Existing canvas controls expose MC Image, MC Path Preview and Outline separately.
Lamp preview defaults to Fixed, sharing the selected path's full-distance atlas peak
across slices. Auto explicitly uses the current slice peak. Switching modes only changes
the display transfer, never requests a query. Path/capture replacement replaces the anchor.
Lamp zero-contribution cells are transparent over MC Image; valid-only interpolation and
unavailable hatching remain. Sun transfer and interactions are unchanged. These relative
heatmaps are not Render absolute brightness. Sampling remains independent of the canvas
preview switch while Inspector is open. Closing both consumers releases the capture.
An unselected valid row admits a stationary double-click in Whole sky and Point:
first press selects/previews, second press opens that same path without re-aiming.
Selection, path replacement and preview status changes must preserve table origin,
row positions and scrollable extent. Async status, Stop/Retry and selection details
occupy a fixed-height scrolling area below the table. Discovery provenance and coverage
qualifications live in the information tooltip beside AnalysisList.
The Outline information marker owns point-source, radius, orientation and beam
assumptions and sampled-search qualifications. A colored legend sample identifies only
a boundary type with drawable geometry in the current projection. Pending, stopped,
incomplete/refused, unavailable, collapsed and C API error messages are independent
visible notices without boundary-colored swatches. See
[Lamp discovery](../user-manual/06-raypath-analysis.md#lamp-discovery) for scientific
coverage and [Lamp outline geometry](../raypath/lamp-outline.md) for the engine model.

- The scene crystal list shares the Render document model; it is not a second
  editable scene. Scene changes and Exclude write through the document owner.
- Analyze Run/Stop is explicit. Run Analyze requires a clean completed, stopped or
  loaded MC picture; a new or modified scene must Run first
  (or Revert its edits). A busy slot remains Stop. ROI changes and repeated Analyze
  runs do not modify the MC lifecycle. The host owns the MC discovery run and stop
  handshake. Producer completion keeps Run, Continue and document replacement
  unavailable until the same capture epoch drains and its final immutable table
  read succeeds. A failed final read or superseding run ends the busy state with
  an explicit failed/interrupted label, preserving the last successful partial
  table. Table and CSV share that status, including when no result arrived. Stop
  stays asynchronous and settles its final partial read before releasing the gate.
  A successful Stop before the first result says stopped with no result available;
  a read error or natural completion without a result still says failed.
  Display changes, row selection and Inspector opening are not Run.
- The main canvas has independent MC Image (default on), Path Density (on-demand
  BandSum), Arc Curves, Blur Band and Dispersion layers. MC and Density together
  use a 25% / 75% blend; both off leaves dark sky with the enabled vector layers.
  Arc Curves is a main-canvas master, preserving native layer preferences and the
  shared cursor. The axis law automatically recommends the reference skeleton;
  there is no manual skeleton override in either GUI host. TIR Markers defaults
  off and controls TIR onset scatter independently of the T_B/T_R curve. It is
  available in Layers and in the Inspector profile's Overlays menu. **TIR Arcs**
  defaults on and shows step-specific critical-angle contours on applicable Q²
  manifolds. **Corridor Walls** defaults off: dotted geometry only, no hit targets,
  list entries or profiles. Both obey Arc Curves; neither is TIR Markers. Wall
  toggles preserve selection, and wall-only clicks follow the empty-sky Fiber rule.
  **Entry Grazing** and **Exit Grazing** are independent default-off Sun overlays,
  shared between main Layers and Inspector profile Overlays, and absent from the
  u-Sphere and Crystal menus. They require at least two path faces and an actual Q²
  reference with exactly two free axes (Column or Lowitz); disabled items explain
  missing eligibility. Entry is solid green (a circle for a point image); Exit is
  orange dash-dot (a square for a point image). These read-only optical limits
  ignore finite aperture and allow partial reflections. They remain independent of
  Arc Curves, never supply picks or Profile/flux, and never enter Lamp discovery.
  Enabling an eligible visible layer requests computation. Turning both off or
  closing the last display host cancels pending work; obsolete results never
  reappear. Hiding these layers preserves the selected node and existing plots.
  The legend distinguishes pending, stopped, incomplete and none-sampled results;
  Diagnostics retains coverage. Zero sampled segments does not prove absence.
  Point selection and cone-radius visualization refer to sky directions, not
  window pixels. Camera/layout changes do not silently redefine the ROI.
- Three columns retain Render's spatial roles: scene crystals, Sun and View/Display
  on the left; a full-height MC picture in the middle; scrollable AnalysisList and
  selection actions on the right. Discovery controls live above the middle canvas.
  A bounded vertical
  divider resizes the right column without collapsing the picture.
- Main-picture camera gestures share Render's orbit, wheel-zoom and Angular
  Distance pick owners. Left-drag orbits and the wheel changes FOV except under
  full-sky lenses. Explicit Angular Distance/background picks and their held-press
  locks suppress camera/ROI edits. In Point cone mode, a missing center is seeded
  once; dragging its marker moves it continuously, while Alt/Option+click places
  it directly. Ordinary off-marker left-drag remains a camera gesture, not ROI.
- AnalysisList is the sole interpreter of result identity, energy share,
  cumulative share, uncertainty, P/B/D grouping, CSV rows and Exclude eligibility.
  On multi-crystal layers, GUI row labels use the crystal cards' stable `#N` pool
  identities frozen at capture; single-crystal layers keep bare face notation.
  Table, live search, CSV and Exclude names share that label. Raw engine text stays
  the selection/reveal key and the unchanged CLI/C API spelling; missing frozen
  mapping falls back to that raw text rather than guessing from the live scene.
  Search live-filters positive-energy rows by case-insensitive substring, showing
  matched / full row counts and an explicit no-match message. Original E %, Cum. %
  and +/- % remain tied to the full captured payload; filtering never renormalizes
  them. A non-empty query hides **other (not recorded)**. Typing does not change selection
  or start preview work; Enter selects/reveals the first match and keeps input focus.
  Escape while editing, the inline clear button, or empty input restores all rows
  and **other (not recorded)**. Filtered rows retain click-to-preview and Sun double-click-to-inspect.
- Exclude writes the selected path's filter through the scene owner. CSV exports
  the presenter's rows through host file I/O, not a second table formatter.
- A selected path has a compact identity summary: algebraic decomposition,
  equivalent wedge angle, slab status and recommended skeleton when available.
  Selecting a single-crystal row asynchronously activates its main-picture path
  preview. **Inspect Path** or double-click opens/focuses the diagnostic window on
  that same runtime, without restarting an identical query. Multiple scattering
  or no selection hides path ink and disables ordinary arc/Fiber clicks.
  Selection is not an automatic diagnostic-report tree.
- A stationary ordinary click on visible path ink selects its native arc node;
  empty sky queries a standalone Fiber and shows a diamond/crosshair, independent
  of the cone ROI. Dragging remains orbit, Alt-click/marker drag remains cone ROI,
  and explicit Angular Distance/background locks take priority over all of them.
  Density is screen-only: screenshots, full-sky export and Render remain MC.
- Both workspaces share the collapsible three-column shell and restore strips. Analyze's
  left column uses the Render right-controls width (300 design pixels); its right list
  starts at 330 and resizes down to 270. A permanent compact toolbar above the full-bleed
  picture owns flush Whole sky / Point cone selection, an ROI/ray-budget popover,
  a semantic Run Analyze/Stop slot, layer toggles and gesture help. Width tiers
  keep ROI changes stationary, compacting captions and moving redundant quick
  toggles into Layers when necessary. MC and Density use equal-width slots; Point
  Options uses a logarithmic 0.25–15 degree Radius slider. No inspectable path disables Density and
  path-vector controls with a reason, never the MC checkbox or discovery toolbar.
  Inspect Path and Exclude sit above the table controls; double-click still opens
  Inspector. While any Inspector work is busy, Clear becomes a destructive-tone Stop
  in the same slot: it cancels work but retains the selection and completed results.
  Idle Clear retains its selection-reset behavior.
  Row hover explains preview/Inspector activation; Point help names marker drag and
  Alt/Option+click. Compact InfoIcons explain captured shares/MC uncertainty and
  linked-view gestures, with short action hints on symmetry, commands and layers.
- A live scene mismatch cancels the main-picture path preview and clears its raster back
  to MC until another explicit Analyze capture. Run MC does not refresh that identity.
  The captured table remains readable with a warning-color/icon refresh banner, independently
  of the MC dirty indicator. Explicit Inspect Path may reopen frozen inputs without
  reinstating stale main-picture ink. ROI mismatch also warns without relabeling the capture;
  adjusting displayed cone rings remains a read of the captured measurement.
- Pending, stale, stopped, partial and unavailable results remain distinguishable.
  A result's scene/path identity must not be relabeled as the current input merely
  because a later edit or selection happened.

## 2. Inspector: one path, one cursor

The Sun Inspector is one explicit window sharing the workspace selection and
preview, rather than separate Raypath view and Pose & trace windows.

- Inspector results use the captured path, scene and physical P/B/D selection.
  Replacing the document/path/symmetry invalidates the previous intent; frozen
  results must not be relabeled as a later edited scene.
- One result-bound arc/sky cursor drives all views. Arc selection keeps the real
  native member and node; an independent sky selection does not invent a seed.
- The Inspector's bottom-left pane defaults to Sky Map, sharing the workspace
  sky camera. Arcs render while its on-demand BandSum density is pending, with
  density-computation status in the bottom bar. u-Sphere remains one click away.
  Crystal & Ray Trace, the profile and Text Information share the same cursor.
- Hiding Family / Caustic / Collapsed / Fiber or TIR ink removes its hit targets,
  preserving the shared cursor. A selected TIR piece keeps its profile, step/table,
  pin/preview, u-Sphere and crystal linked to the same node. Refused ray recovery
  clears ray/contact ink without discarding valid pose or profile data.
- The reference display manifold follows the axis-law recommendation, never a GUI
  override; this does not replace actual axis density or literal-path identity.
- The unified layout has draggable pane dividers and a right information sidebar.
  A right-aligned chevron collapses it; a 20pt edge strip restores it. Layout edits
  preserve cursor, result and query identity; they do not start another analysis.
- A single persistent header slot shows destructive-tone Stop while busy and Retry
  otherwise; retry after completion or cancellation is explicit.
- Camera and display-only edits do not recompute physics. Closing the Inspector
  is not an implicit scene edit or discovery run.
- Stop, supersession and replacement prevent stale adoption. Long finite calls
  may drain before stop completes; the UI must not call that a new success.
- Quantities keep their native units and axis/measure meaning. Refused, pinned,
  truncated and partial answers retain their reasons/coverage rather than an
  invented black raster, approximate ray or empty-success chart.

### Frozen Lamp spatial inspection

- Lamp uses Distance Profile above 3D Spatial Density (left) and 3D Crystal &
  Raypath (right), with a collapsible Text Information sidebar. The crystal pane
  shows only one explicitly picked real event; u-Sphere remains Sun-only.
- Side/Top boxes are depth-unbounded intersections of four world planes. A box
  replaces the previous box, persists through camera changes and restricts both
  the main MC preview and the full-distance profile. Clear or Esc removes it.
- Distance edits and Invert immediately highlight the shell in the cached cloud;
  Invert affects distance within the spatial box. Distance Reset keeps the box.
  Dim outside / Selected only changes display without changing physical selection.
- Side/Top are orthographic; 3D provides orbit, zoom, pan and Fit. Eye uses the
  main sky projection with its aspect ratio. All views retain the same captured
  observer, contributions and selection. None reruns MC capture.
- Points add linear Y before tone mapping. Fixed retains the full projected path
  reference under brushing; Auto scales the selected projection. An unchanged
  frame has no temporal exposure adaptation. Partial point streams remain named
  unavailable states, never complete empty density.

## 3. Ownership and dependency boundary

Scene edits and Exclude change the shared Render document. Path selection, Inspector
pane layout, crystal/u-Sphere cameras and diagnostic overlay visibility remain
session display state and do not dirty the document. Implementation ownership,
worker/capability dependencies and drawing
adapters are defined once in the [Inspector module](path-inspector.md#ownership-and-query-boundaries).

## 4. Retirement boundary

The former overview/map/point/survey/panel stack, its four query pumps, automatic
diagnostic cards, old raster/refiner conventions and layout-detail tests retire
as a product surface, without migration or compatibility shells. Archived prose
records why that design existed; it does not constrain the new workspace.

The old raypath engine module, C capability and `raypath` CLI are now retired
without compatibility shells. MC `analyze`, filtering, coloring and the v2 analytic
kernels remain. Archived contracts are historical evidence, not active requirements.
Writing this contract does not certify aesthetic acceptance or a successful test run.

## Lamp single-sample crystal inspection

A frozen Lamp Inspector uses the shared splitters: Distance Profile above, 3D Density
below left, 3D Crystal & Raypath below right, and collapsible Text Information at right.
The crystal pane starts empty and offers Sample → Pick Strongest. No mean pose is drawn.
Click a density spot to select the highest original linear-Y active event within ten
screen pixels; ties keep stream order. A click without a drag picks in Side, Top, 3D
and Eye views; drags retain box/orbit behavior. Pick Strongest ranks the active selection,
Next Sample cycles positive contributors in stable stream order, and Clear Sample withdraws it.
The crystal toolbar is the sole home for sample actions. It keeps World / Crystal,
Reset, Overlays and Sample on one row; narrow panes use a frame selector and a Controls
menu containing Reset, Overlays and Sample actions. Detailed sample readouts live in
Text Information under Sample, leaving the crystal canvas free of expanding readouts.
The density toolbar's (i) explains gestures. Active box status names its originating
Side/Top view even when another view cannot draw the rectangle. The status strip is
outside the density canvas so ground and layer labels remain separate.

Lamp first-use geometry targets 1040 × 600 at the lower left, bounded by 75% of the
work-area width and 65% of its height. The default left split gives Distance Profile
40% and the two 3D panes 60%; manual window/split adjustments persist, independently
of Sun's proportions. The profile right axis is Box % / m while a spatial box is active.
Routine finite-grid unresolved / placement-continuum coverage shows a muted Outline
(partial) indicator, rather than a failure banner. Outline (i) and Text Information's
Outline diagnostics preserve status, C API error, unresolved, placement_continua,
collapsed and evaluation counts. Genuine refusals, errors, interruptions and unsupported
states still warn; available MC estimates remain independent.

Inspection uses the saved `(run,event)` through `LUMICE_SelectedLampInspectEvent`.
Only a valid READY result draws the saved mesh, pose and body contacts; the macro overlay
marks the actual sampled source S, crystal X and observer O with S → X → O segments.
Readouts show the actual literal sequence, wavelength, distances a and b and optical weight.
The crystal is one real sample, not a mean pose. Its drawing scale is illustrative
(1 world unit per normalized body unit), not a finite-size source-to-observer optical path.
Selection edits withdraw the sample immediately; path, discovery generation, retry and
capture invalidation also withdraw geometry. Failed replay shows an unavailable state.
Camera/display edits do not change event identity or selection.
