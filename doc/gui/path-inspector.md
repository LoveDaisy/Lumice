# Path Inspector module

This document owns the Sun Path Inspector's runtime, query architecture, numerical
measures and drawing implementation. User workflows live in the
[user manual](../user-manual/06-raypath-analysis.md); observable gestures, defaults
and eligibility live in the [interaction contract](analyze-interaction-contract.md).
Lamp geometry and its approximation limits are defined in
[finite-distance point-lamp outline](../raypath/lamp-outline.md); the Lamp section
below covers only its runtime integration.

The Inspector shares the Analyze workspace's selected literal-path runtime. A host
owns `gui::AnalyzeRuntime`, calls `Open` with a literal path input, and calls
`views::DrawPathInspector` inside an ImGui window. Closing a
window need not destroy the runtime; a document/path replacement calls `Open` or
`Reset`. No scene fields, dirty bits, analysis-list rows or old panel state are
owned by this module.

## Ownership and query boundaries

The presenter owns identity, result interpretation and selection semantics. The
runtime owns worker lifetime, cancellation and revision-fenced adoption. The host
owns document edits, filesystem actions and window lifetime; shared controls borrow
drawing data and return admitted edits/hits. Analyze integration consumes the
presenter and v2 public capability surface (`lumice_analyze.h`, engine/editor capabilities as needed), never legacy
`lumice_raypath.h` or internal raypath code. See [shared GUI controls](gui-components.md)
for adapters and the [visual language](gui-visual-language.md) for appearance.

- The owner thread alone writes `AnalyzeViewModel`, display preferences and the
  adopted snapshot. Draw adapters borrow const values and return commands.
- One exclusive worker owns query-local paths and density handles. It captures
  its own input/model/snapshot and `QueryTicket`, never a pointer to mutable GUI
  state. C paths therefore never receive overlapping calls.
- Path replacement is non-blocking: it cancels the ticket and queues the latest
  revision without joining on the GUI thread. The next
  worker starts only after the previous future drains. The owner adopts only a
  matching revision whose ticket was not stopped. Explicit Stop can retain a
  produced same-epoch boundary result or an unchanged selected TIR piece's Profile
  prefix; it stays labeled stopped, does not enter the ready cache, and cannot
  reinstate an older cursor or expansion. Cancellation is not a retry.
- `Reset` and destruction cancel and join before releasing borrowed inputs and
  stop storage. During an ordinary query the GUI keeps pumping frames.
- An eight-entry session LRU retains literal input, frozen analysis generation,
  effective reference skeleton and completed snapshots. A new analysis capture or
  document Reset clears it. Trace/decomposition precede the independent sphere query
  and optional BandSum; only the Path Density layer requests the raster, and a
  completed raster remains cached across layer toggles.
- Profiles retain member/source-curve/native-node identity. A selected-node ray
  or readout is shown only when its stored selection matches the current cursor;
  pending work cannot relabel the previous node's successful answer.
- Curve-profile, covariance and chromatic calls are finite API operations without
  cancellation parameters. Their worker may finish its current call before it
  observes stop; the revision fence still forbids adoption. Q² boundary tracing
  and selected TIR-piece profiles are controlled calls sharing the worker ticket.
  Trace, BandSum and Fiber use the controlled API. Terrain and the sphere's critical search use their
  callback-shaped stop; sphere sampling polls between rows/levels. Boundary/Kinks
  are finite calls without cancellation parameters. Independent sphere adoption is
  epoch-fenced and merges only its payload, never an older cursor.

## Inputs and displayed measure

`presenter::InspectorInput` carries a deterministic crystal shape, literal face
word, refractive index, toward-source direction, actual axis law, the full captured
ensemble and requested physical P/B/D bits, and optional comparison indices. Engine
projection and preview fragments instead use propagation vectors: the host negates
the sun at entry, sky projection/picking at the bridge, and the path-raster lookup.
ROI cone directions remain propagation vectors. The reference skeleton changes the
display manifold, never the actual density.

The physical C API expands the requested class. Only proper shape/pose-measure
retained rotations merge literal paths into sky-distinct representatives; improper
mirrors remain separate. Integer multiplicities conserve the raw class count.
For Parry 4-1, B-only and D-only each retain two singleton representatives;
B+D retains 4-1 and 4-2 with multiplicity two each. All representatives' curves
retain literal source provenance and appear together on the main picture. The
header's member selector drives the native profile, crystal and per-literal cached
u-Sphere together; a member with no native curve has no invented pose.
The workspace supplies explicit red/blue endpoint comparison indices 1.307 / 1.317
around the nominal 1.31 trace, following the analytic chromatic calibration pair.
Corrector glyphs compare those two indices; they do not integrate or reweight the
captured MC spectrum, and are not a claim about its sampled wavelength endpoints.

The BandSum raster uses a 256 x 128 dual equal-area fisheye atlas (128-square
hemispheres, radius scale 0.96 with two texels of equator overlap), with
65,536 deterministic lattice samples shared evenly across representatives (at least
one per member). A normalized tent band has a minimum half-width of 0.85 degrees,
independent of raster resolution; its normalization integrates the actual support
clipped to [0, pi]. This visualization option does not change the strict analytic
pixel-corner boxcar estimator. CPU workers retain each pixel's event order and
cooperatively cancel without publishing a partial raster. It sums multiplicity-weighted physical brightness and
point power, never averages member brightness. Pinned/stopped members prevent a
completed class-raster claim; unavailable cells propagate through the sum. Its
display uses a relative logarithmic color transfer; the legend
retains the physical maximum in power per steradian. This is not an exposure or
convergence certificate. Unavailable cells are hatched. Pinned and truncated
answers show their own explanation instead of a false black raster. Rank-zero
answers additionally retain total power, refinement change and convergence flag.
Canvas layer defaults, blending, input routing and export isolation are specified
in the [interaction contract](analyze-interaction-contract.md#1-workspace-discover-and-select).
Raster lookup uses each fragment's world direction, independent of lens projection.
Valid-only bilinear sampling excludes negative unavailable sentinels before weight
normalization; a warm plum/crimson/amber/gold relative-log ramp distinguishes
brightness from blue UI/blur ink. Unavailable cells are hatched, including
pending/refused rasters; explanatory status remains visible. These toggles are
explicit on-screen render arguments, not exported scene/view fields: the Render
workspace, screenshots and full-sky exports never inherit them.

## Views and interaction

- **Main-picture Sky Map** draws visible native Family / Caustic / Collapsed /
  Fiber layers, exact event marks, available local one-sigma blur envelopes and
  selected position/TIR chromatic correctors through the main annotation camera.
  Projection discontinuities split ink and hit targets. Stationary ordinary
  clicks select the exact picked arc node and keep the Arc profile. Empty-sky
  clicks query an independent sky Fiber and enter its coordinate-labeled context.
  These routes exist only for a selected single-crystal path; no selection
  or multiple scattering disables both ink and picking. Fiber uses a diamond /
  crosshair, independent of Point cone ROI's ring / dot. Explicit pick locks,
  ROI marker drag / Alt-click, camera drag and wheel retain their priorities.
  The former fixed equal-area Inspector canvas is removed.
- **u-Sphere Globe** shows body-source directions on an orthographic unit sphere.
  The worker copies the C API's feasible boundary pieces, corners/extrema, internal
  TIR arcs (with step and coverage), and interior critical points. Gray D contours
  use seven levels on a coarse 36-cell stereographic entry-hemisphere grid with
  spherical root refinement and feasibility checks; they are display approximations,
  not completeness certificates. Constant slabs have no invented contour or isolated
  critical set. Refusal, search-budget and uncertified marched-TIR status remain visible.
  Solid blue boundary, dashed orange TIR, neutral contours and the active native
  arc/Fiber trajectory have distinct ink; corners/minima are squares,
  extrema/maxima triangles, saddles crosses. Hover supplies exact retained values.
  Back-side physical curves/markers are clipped at the horizon; the graticule is
  dimmed behind it, and a back-side cursor is explicitly hollow and labeled.
  Drag/wheel/double-click use the shared object-orbit router, with an independent
  camera and wheel owner. A path-relative frame centers the normalized boundary
  centroid (entry normal fallback), including polar targets, on adoption/reset.
  The target frame is restored by Reset or double-click. Contours, TIR and trajectory toggles in Overlays are display-only. The body axes
  occupy an RGB corner compass instead of crossing the globe; the entry normal
  remains a surface marker. The header info tooltip owns the ink/gesture legend,
  while Text Information / Diagnostics retains coverage and refusal details.
  The live u(t) cursor reads
  the selected native node immediately, without waiting for detail queries;
  stationary front-side node clicks select that same shared Arc/Fiber cursor.
  Neither a drag nor a back-side/hidden-trajectory click selects a node.
- **3D Crystal & Ray Trace** uses the editor mesh, exact selected pose and
  `AnalyzeExpandNode` contacts/directions. Camera/frustum math is reused from
  `CrystalRenderer::ComputeMvp`; no former panel interaction or copy is involved.
  Refused recovery never produces an approximate replacement ray. Contacts are
  filled on camera-facing faces and hollow on rear faces, using the same
  perspective-correct normal test as edge rendering. Overlays independently toggles
  concise, collision-suppressed face tags (off by default) and Energy % (on).
  Energy starts at 100% incident and multiplies the available reached-interface
  factors cumulatively; percentages and 1–3.5 px segment widths encode that fraction.
  Unavailable factors omit energy text and use the uniform standard width; disabling
  Energy % also restores uniform width. Entry, internal and exit rays use their
  dedicated scientific palette colors. Full interface optics stay in Text Information.
  Camera orbit/zoom is
  independent T-session display state. World displays the pose-rotated crystal
  against the fixed source direction; Crystal keeps the body fixed while the
  exact body-frame ray changes with selection. A corner compass shows the active
  World X/Y/Z or Crystal x/y/c frame through the same orbit camera. Both compasses
  use labeled red/green/blue axes. Crystal edges use the same pure eye-space
  front/back predicate as the editor renderer: front edges are solid, rear edges
  dim and dashed, drawn directly without an FBO. Reset, Overlays and gesture help
  live in the header, leaving the canvas full-height. The shared `components/object_orbit` owner
  makes the near surface follow left-drag motion, clamps pitch clear of the poles,
  zooms the camera stand-off with the wheel, and restores yaw/pitch/zoom defaults
  on double-click. These inputs do not change the exact physical pose or cursor.
- **Profile drawing** uses one unnormalized **log10 left axis in every mode**,
  with **Total** and individually toggled components. Axes adapt to visible factors:
  Fit uses a peak-anchored **3–10 decade** span; Full uses **3–16 decades**.
  Geometric and product poles reach the upper edge with explicit divergence labels,
  rather than disappearing as gaps; unavailable samples still break ink. Natural-log density converts directly to log10 without
  exponentiating deep tails. Family1D uses `1/sigma1` and optionally includes rho
  in its Total; full SO(3) SkyFiber uses `1/J`. Caustic geometry is the positive
  fold concentration, using `abs(beta)`, not signed beta as a log factor; signed
  lateral beta remains a diagnostic readout. Collapsed Arc and sampled fallback
  sections have no geometric factor.
  The **T_B/T_R** legend item compares the first/last explicit indices via the
  transmission ratio;
  red circles and blue squares retain spectral-event identity without color alone.
  An independent right axis shows `T_B/T_R` on a reciprocal-symmetric log span
  around 1, with a minimum factor of **1.25** and a cap of **50** in either direction.
  This spectral comparison does not depend on the T component toggle.
  Positive segments crossing a left-axis bound are clipped at the exact log-space
  intersection; physical zeros break log ink and remain explicit in hover/readouts.
  A one-sided zero transmission clamps the ratio
  to its corresponding edge, while `0/0` is a gap. Missing, invalid or otherwise
  undefined values break ink, never become physical zeros or extinction claims.
  A labeled selector chooses
  native arcs or Fiber components. Arc context offers **Inspect Fiber**, hot-seeding
  the exact locked node. Non-collapsed arcs may reuse a completed same-sky query;
  collapsed arcs always use the unified linked-query worker so an independent
  same-sky result cannot bypass family classification or the closed-section fallback.
  Fiber context labels the queried altitude/azimuth independently of subsequent native
  node scrubs. **Back to Arc** restores the last arc node of this path/skeleton and
  active member, falling back to an available arc when there is no retained node.
  A 3D Random path defaults to Radial and returns from a standalone sky-point Fiber
  with **Back to Radial**, preserving its saved delta/feature cursor.
  Native Euler/SO(3) arclength is not sky arclength. Closed loops center their
  contribution peak for display while picks retain original native-node identity;
  periodic endpoint copies stay connected. Arc display runs in increasing sky
  azimuth (altitude on vertical meridians); Fiber retains native orientation.
  u-Sphere reset centers the path-relative frame, including polar targets,
  independently of the sky camera.
  Exact events remain marked. Hover shows a dashed preview and exact nearest-node
  factors without editing selection; click/drag locks the nearest native node and
  updates the shared sky cursor and 3D ray. There is no separate cursor slider.
- **Collapsed Arc** is a base-space curve, not a chosen crystal section. Its
  default Total is the whole-fiber **average** `<AT>`, decomposed into area average
  `<A>` and effective transmission `<AT>/<A>`; zero area makes the latter undefined.
  **Weighted density** instead shows `integral rho*A*T J df / |dx/dt|`, computed
  once per curve on the worker and cached. Both use the same log10 left-axis rule;
  undefined density or speed stays unavailable. The separate Text Information
  readout retains the whole-fiber **integral** `integral A*T J df`, not the average.
  These use the raw free-coordinate density measure described in
  [collapsed fibration](../analytic/collapsed-fibration.md), not an invented Haar
  normalization. Tooltip and Text Information distinguish the average, integral,
  effective transmission and open-lobe counts from the dominant witness's
  single-crystal A, T, AT and per-interface optics.
  Positive completed integrals have a recovered dominant open witness ray;
  closed fibers retain an orientation but clear the ray. Multiple open lobes and
  full-circle plateaus are labeled, not represented as unique isolated poses.
  The u-Sphere shows the selected base node's one-dimensional `u(t0,f)` trajectory:
  bright/thick open intervals, dim/thin closed intervals, and the witness dot.
  Pending sections never reuse the previous base node's fiber.
  **Inspect Fiber** evaluates the Q² section and full SO(3) discovery in one worker
  pass, publishing the selected native branch together with its complete profile.
  Branches contained in the reference manifold are labeled **Family (Q^2)** and
  selected before **Off-family SO(3)** branches. Both use native SO(3) arclength,
  rho/A/T/**1/J**/Total and spectral comparison; membership is a pose-space label,
  not a restricted Jacobian or density measure. The header follows the selected
  branch, without a separate domain selector. Scrubbing holds the queried sky
  target while moving the crystal and u-dot.
  If finite discovery returns no selectable branch, the evaluated Q² section
  remains inspectable with its single-crystal A/T/AT factors against fiber angle,
  without inventing 1/J for that fallback. Its coordinate title follows the Q²
  cursor, never an older query's target. **Back to Arc** restores the exact saved
  base branch/node, including while a Fiber query is pending.
- **Spectral events** are roots on the fixed reference curve, not same-seed
  chromatic position retracing. Spectral comparison shows the ratio of effective whole-fiber
  transmissions on Collapsed Arc, and single-pose transmissions on Q² Fiber. Worker-owned
  comparison summaries and TIR roots retain native branch/member identity;
  controlled operations share the query ticket and revision fence. Spectral roots,
  comparison kink searches and comparison-fiber integration are lazy: the
  `rgb_transmission` display flag enables them, while weighted density alone evaluates only the reference fiber. Each
  adoption/cache activation reconciles current display intent with retained payloads,
  including spectral comparison enabled during an initial query; warm toggles reuse completed work.
  The profile's wavelength lanes retain coincident marks. Hover previews their
  face, index, transition direction and pose/shared-fiber/witness attribution;
  repeated clicks cycle coincident identities and lock the nearest native node.
  One transient event drives concentric rings at its **exact** sky position and
  u crossing, with a thicker matching wavelength/step TIR curve on the globe.
  Back-side crossings are labeled, not projected onto the front. Overlays / TIR
  still controls sphere ink. Member, branch, skeleton, path or context changes clear
  both hover and active event immediately; event selection is never cached.
  Red/blue dashed globe curves are the comparison paths' actual `C_k(lambda)`;
  finite/refused kink searches make no completeness claim. The sampled Q² section
  has no independent root-scan handle and explicitly labels its event scan unavailable.
  Unsupported caustic retracing stays unavailable in Dispersion; fixed-reference
  TIR roots neither invent nor replace positional correctors.
- **Text Information** owns no physics. It shows literal decomposition, current-node
  per-face optics, blur and dispersion. Terrain Claims and Diagnostics start closed;
  the terrain query is explicitly requested inside its section. Numerical flags,
  search coverage and branch qualifications live in Diagnostics. Each literal
  member's empty-Fiber message distinguishes optical infeasibility, outside
  deflection range, closed corridor in band and zero transmission in band; unresolved
  searches retain the finite-search fallback. Optical-band, closed-corridor-band and
  zero-transmission-band counts are **finite sampled evidence**, not continuous
  reachability guarantees or proofs of whole-sky extinction. Pending or refused
  selected-node data is never replaced by the previous pose's optical answer.

Hot-seed expansion retains the chosen arc cursor. Independent sky queries use
full-dimensional Fiber discovery across every sky-distinct member even if the
reference skeleton is restricted. All discovered components are profiled with the
actual density. Member totals (including multiplicity), then component integrals,
rank the automatic native Fiber/node focus for independent sky-point queries;
collapsed-origin queries instead prioritize the first selectable in-family branch.
Unavailable integrals and ties use stable source order. The selected node is a discovered result, never a hot seed
invented from a nearby arc. Header percentages describe discovered contributions
only and are unavailable for incomplete integrals. A replacement Fiber removes
prior Fiber curves and their retained sources instead
of accumulating hidden branches indefinitely.

### Per-interface Fresnel comparison

The reference optical table under **Text Information → Selected optical summary**
labels each row by **Step 1…64 / F… / interaction** in literal path order.
A one-face path is an external reflection, not an entry/exit pair. Hover either
cell to preview that step's **single** Fresnel factor over the current native
profile; **Pin** retains one factor after leaving, **Unpin** clears it, and pinning
another step replaces it. Pin and preview of the same step draw once. A different
preview adds only one more curve: the blue solid/square pin and orange dashed/ring
preview have explicit step/face/value labels, including when both factors equal
one. Labels stay on the profile when the information sidebar is collapsed.
The original T, Total, legend toggles, left-axis fitting and comparison-index/right-axis
semantics are unchanged. Step ink uses the existing log10 axis and exact segment
clipping; zero has no log stroke (the label/table still says 0), missing or
unreached factors are unavailable gaps, and no epsilon joins them. A factor outside
the fitted range is clipped rather than moving the axes on hover.

Hover a visible marker on the **current exact ray** for the reverse interaction:
its literal step previews in the profile, the corresponding table cells are
outlined, and the contact receives an orange ring and a step label. The nearest
marker within eight design pixels wins; exact distance ties use the earliest
literal step. Filled/front and hollow/rear markers both remain inspectable because
both are visible ink. Overlapping contacts can always be disambiguated in the
table, including repeated visits to the same face. Hover does not acquire a press,
move the shared cursor, run a query, or change camera/energy rendering. Orbit,
wheel, double-click reset, table scroll and profile scrub keep their existing owners.
Pending/refused ray recovery has no old contact hit targets.

Support is capability-based: Family and Caustic single-pose Arc profiles, full
SO(3) Fiber (including in-family Q² and off-family branches), and the sampled
single-pose Q² fallback with retained interface optics. The aggregate Collapsed
Arc and Random Radial statistics do **not** receive witness-step curves. Only the
main reference index is used, independently of red/blue comparison visibility.
The pin is a context-local T-session preference, preserved across native-node
scrubs but cleared on path/member/branch/profile/skeleton/query-context replacement;
it is neither a scene field nor part of query/cache identity. Hover is collected
fresh per frame and its table/profile/contact feedback is drawn after every pane
has submitted, so draw order, leaving, collapsing and selection changes cannot
reuse an earlier preview. Closing clears preview without discarding the pin.

`InspectorStepFactor` and `InspectorStepLogValue` retain literal step/native node
identity through `InspectorPlotLayout`'s direction and seam projection. The
frame-local `InspectorStepInteraction` owns only hover feedback, and the runtime's
pin/preview edits never schedule work. Selected TIR-piece profiles use these same
reference-step interactions, retaining repeated-face step identity.

### Sun Entry Grazing and Exit Grazing

Toggle eligibility, ink, gesture routing and visible cancellation behavior belong
to the [interaction contract](analyze-interaction-contract.md#1-workspace-discover-and-select).
The [user manual](../user-manual/06-raypath-analysis.md#discover-contributing-paths)
explains the optical interpretation.

`inspector_overlays::Grazing` projects the same runtime preferences and presenter
eligibility into both hosts. Zero-width scene axes become explicit pinned Analyze
coordinates; positive-width distributions retain their law. The controlled worker
produces one immutable per-path/skeleton/generation payload for all sky-distinct
literal members, independent of ordinary curves and profiles. Adoption appends only
that payload, never the worker's captured cursor. Demand withdrawal cancels its ticket
and rejects completion; path, skeleton and generation replacement invalidate it.
Stop remains latched until explicit retry, while closing Inspector retains work
needed by the visible main canvas.

Diagnostics copies each member's API error, trace status, grid, work counters and
unresolved cells from the payload. These describe finite sampling; small loops or
tangencies can escape the search.

### Q² TIR Arcs and Corridor Walls

For two-free-axis reference manifolds (including Column and Lowitz), the worker
runs `AnalyzeTraceCorridorBoundariesControlled` independently for each literal
sky-distinct member. The boundary job follows ordinary tracing and publishes only
its appended geometry; arrival never adopts the worker's old cursor. Normal arcs
remain usable if the boundary search fails. Sources and copied native nodes stay
in the session LRU, and path/skeleton epochs reject superseded completions.

**TIR Arcs** defaults on. Dashed cyan ink identifies internal critical-angle
contours separately from the old **TIR Markers** onset glyphs. The native Arc
selector identifies **Step (one-based), face, branch and clipped piece**; neither
coincident sky projections nor matching branch/face numbers merge pieces.
**Corridor Walls** defaults off and draws dotted neutral geometry only: no hit,
Arc entry, profile, step/face label or independent cursor. It never blocks an arc
pick, and a wall-only click follows the original empty-sky Fiber route. Both sky
layers obey **Arc Curves**. Hiding ink removes its pick targets, not its cursor.
Nearest visible stroke wins; exact ties prefer the current piece, then stable
source order. Projection seams split both ink and hit targets.

Selecting a TIR piece requests `AnalyzeTirProfileControlled` on that exact
`piece_index`, on the worker. Its main reference index, actual captured density,
A, T, rho, **1/|J|**, and local **rho*A*T/|J|** use the raw free-coordinate **dq**
measure. This is **one local sheet**, not density along the line, the sum over
all preimages, or normalized BandSum. Native free-angle cumulative arclength
(rad) and node indices drive the existing Profile, sky, u-Sphere trajectory,
crystal, optical table and per-step pin/preview. The full optical-domain TIR
curves on the globe remain distinct from this selected pose-family trajectory.
No comparison-index retracing or new blur/corrector is implied for a TIR piece.

Diagnostics retains source trace status, effective grid and evaluation counters,
unresolved/degenerate cells, failed projections and both piece-end reasons,
separately from the Profile's completed prefix and stop flag. A sampled search,
even one with no segments, is not a completeness proof. Zero, flagged density,
unavailable factors and rank-degenerate local sheets remain distinct; rank
degeneracy does not fabricate a divergent local density. Log ink never adds an
epsilon to physical zero. If `ExpandNode` refuses, the valid native pose and
Profile remain, while no older ray or contact hit target is displayed. Ordinary
Arc/Fiber return semantics, event priorities, ROI, camera and Random radial
behavior are unchanged.

Sparse arrows show the differential image of positive dq only when both scalar
side probes are reliable and its screen projection is distinguishable from the
tangent. They indicate total-reflection/geometric-opening direction, not a sky
normal and never a brighter side. Sky projection crossings alone do not create
same-pose cutoff events; end reasons come only from the source trace.

Header InfoIcons teach profile scrubbing/legend toggles, the u-Sphere visual
legend and orbit/zoom/reset/node gestures, and Sky Map orbit/zoom/cursor picks.
Short action hints cover profile context/range/overlays, view modes, Retry/Stop
and Text Information show/hide. Neutral whole-fiber/single-pose labels keep
provenance readable; full technical coverage and numerical evidence stay in
Diagnostics. Selecting an arc or fiber node reveals its crystal/ray; pending
node details are labeled as loading rather than displaying stale optics.

## Layout and display lifetimes

**TIR Markers** is a display-only preference, off by default and shared by the
main Layers menu and the profile's compact Overlays dropdown. It gates spectral
red/blue onset scatter and native TIR-onset event glyphs in both sky and profile
views, without hiding cusp, corridor-cutoff or stationary-point structure. It does
not toggle the independent T_B/T_R right-axis curve. Either that curve or visible
TIR markers can request spectral enrichment; hiding markers clears transient event
highlighting, not the selected node or the spectral data already obtained.

One unified, draggable layout replaces the old layout modes and tabs. A slim
header holds the literal path/decomposition, one persistent query button (destructive-tone
Stop while busy, Retry otherwise), and a right-aligned information-sidebar chevron.
The reference manifold follows the axis-law recommendation automatically; the manual
Follow/Plate/Column/Parry/Lowitz/Random selector and its GUI edit emitters are retired.
The left workspace puts the wide curve strip above side-by-side Sky Map and crystal
view. Sky Map is the bottom-left default; u-Sphere remains one click away. Available
arcs draw immediately while the on-demand BandSum density is pending; the bottom
status bar identifies pending/computing density until its backdrop arrives.
A collapsible full-height Text Information sidebar occupies the right. Default ratios are
77% workspace width, 32% curve height, and equal bottom panes; each of the three
internal dividers can be dragged. Live-font curve minima and scaled pane minima
prevent unusable slivers, shrinking proportionally below the combined minimum.
Collapsed Info reserves a 20pt right edge strip with a restore chevron and retains
the sidebar ratio for reopening. The header chevron also restores it. Ratios, frame mode, camera, legend and range are T-session
preferences: none changes density, query identity or result ownership. Main-picture
arc picks keep Arc context; independent sky picks open Fiber context. Inspector
scrubs/trajectory picks still select the matching Arc/Fiber source. Layer hiding
removes main-picture ink/hit targets but retains the cursor.

## Verification placement

Presenter source/optics/status assertions live with the framework-free presenter
tests. Runtime-to-presenter ownership, supersession, actual BandSum mass and
cursor chains live in `composition-correctness/gui/test_inspector_runtime_chain.cpp`.
The GUI smoke in `gui/functional/test_path_inspector.cpp` uses real submitted hit
rectangles and synthesized scrubs, exercises all three splitters, Info collapse,
legend/range/hover and coordinate-frame controls, retains the orbit checks,
and captures wide and narrow frames. Main-picture picks, ROI/camera arbitration,
selection gating and the shared Inspector handoff live with the workspace GUI tests;
renderer tests independently check world-direction raster cells and export isolation. Its captures are evidence for human
inspection, not an aesthetic approval or refreshed golden-image oracle.


## Random SO(3) radial reference

A Random skeleton schedules the existing controlled radial query immediately after
class tracing, for the active literal representative. Its copied bins, comparison
wavelengths and feature loci share the runtime snapshot/LRU; class multiplicity
never scales this single-path Haar reference. Explicit comparison indices enter
the initial query even with spectral comparison disabled. A non-uniform law manually displayed
with a Random skeleton receives a warning: the radial plot is Haar-uniform while
Sky Density retains the actual law.

Radial I(delta) uses the finite-corridor domain (optical fallback), one absolute
log10 axis, Fit/Full, Total (I), conditional aperture <A>, effective transmission
T_bar_A and optional red/blue radiance. Blue and transmission have dashed ink;
readouts retain numerical values. A rank-zero result is a point-mass summary, not
an invented finite density. Critical rings, chromatic edge rings and poles retain
their distinct types. Only critical rings and poles interpret corridor_open;
chromatic edges and point masses must not be filtered by that bit.

Sky small circles are centered on the source sun and split at projection seams,
including dual-fisheye hemisphere boundaries. Open critical rings, chromatic
edges, pole/mass stars and dashed finite-corridor bounds are visible by default.
A corridor bound within 0.25 degrees of an open critical ring is represented by
that ring's combined label. **Optical Bounds** (default off) additionally shows
optical bounds and closed critical rings, with near-grazing gap information.
All radial sky ink and its picks obey Arc Curves. Empty sky still queries a full
SO(3) Fiber; catalog picks and Back to Radial return to the shared radial cursor.

Scrubbing updates a highlighted sky circle and the fixed upper-meridian witness,
a live coarse-grid D_P(u)=delta contour, and the exact crystal/ray. The retained
37-by-37 stereographic grid is interpolated in memory without draw-time C API
calls; its live contour is a display approximation, not a coverage certificate.
The worker corrects a bin's witness onto the requested field level, expands it
through AnalyzeExpandNode, then forms a proper orthonormal body-to-sky frame.
At the poles the remaining twist is chosen closest to the previous pose (minimal
Rodrigues without a previous pose). A failed correction or a closed feature
without an exact witness leaves the crystal/ray unavailable, never relabels a
nearby pose. Radial Summary exposes bounds, gaps, scan counters, cursor values and
the literal/class scale distinction; every feature remains listed and selectable,
including explicitly marked closed critical rings.


## Outline of a path under a Lamp

The [interaction contract](analyze-interaction-contract.md#1-workspace-discover-and-select)
owns Lamp selection, layer defaults, input routing and Sun-only Inspector gates.
The engine's [Lamp outline specification](../raypath/lamp-outline.md) owns the
point-source model, supported manifolds, geometry, numerical limits and provenance.

The worker uses controlled tracing over each sky-distinct literal representative
of the captured physical P/B/D class. Its owning copied line payload retains member,
kind, step/face, sky positions and metric observer distances. Sampled spatial chords
are intersected with the frozen layer and range, including outside-to-outside crossings;
no clipping-surface curves are synthesized. Projection seams split the draw payload.

Lamp work shares the runtime's cancellation ticket, epoch fence and eight-entry LRU.
Frozen distance, layer, range and beam-notice identity enter the cache key. Withdrawing
demand cancels unfinished work without adopting it; completed data survives a display
toggle. Lamp dispatch never schedules Sun BandSum, profiles, Fiber, blur, sphere or
radial enrichment, and never creates an analytic sky cursor.

The UI, outline payload and scientific palette selectively adapt
[GalliumBoride's commit 8b322c72d5](https://github.com/GalliumBoride/Lumice/commit/8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5),
with stricter Lamp-only read-only controls and convex spatial clipping.

### Lamp host and frozen-result lifetime

An open same-source Lamp host survives Run and Run Analyze without a new focus request,
window placement or layout reset. Its previous path/result label remains visible during
pending, stopped, interrupted or failed discovery. Only the final successful read of a
naturally completed run can replace it automatically, using the captured stable crystal
identity and full physical symmetry class. Missing and ambiguous classes produce explicit
empty states; neither partial reads nor errors establish absence. No old Inspector data
can supply an invalidated main canvas. Selection withdrawal leaves the Lamp host empty;
explicit close revokes follow and releases sampling when no valid sky consumer remains.
Source/document switches still reset the host. See the [interaction contract](analyze-interaction-contract.md)
for selection and completion rules.

### Frozen Lamp distance reference data

The sampled Lamp branch captures the selected physical path over Whole Sky once,
independently of discovery ROI. A capture-owned reference reduction retains both
64-bin adaptive axes, both tails and their original replication diagnostics, plus
the 256×128 full-distance atlas. It runs before selected reductions, through the
same cancellation and stale-key fences. Reference and selected reductions execute
serially; the capture is limited to 32 MiB and each C reduction to 16 MiB. The
reduction allowance includes reserved space for the reference copies and C POD
views. Reference storage does not retain query handles or duplicate optical events.

Changing the physical interval or its complement only replaces selected readouts
and the selected atlas. Switching axes chooses the matching full-distance profile
without losing the interval. Reset restores [0,+infinity) with no complement; its
statistics match the initial full-distance query on the same capture. Explicit
display edges, when supplied, replace the adaptive edges without changing selection
or normalization. A new capture/path discards the previous reference, even when
returning to an analytically cached row. No reference is reconstructed during a drag.

| Reference quantity | Denominator / measure |
|---|---|
| Contribution / m | Emitted exposure × actual bin width in metres |
| Path percentage / m | Full-distance path Y × actual bin width, multiplied by 100 |
| Bin fraction | Full-distance path Y, including both tails |
| Raw Y, raw Y / m | Original event Y, optionally divided by actual metre width |
| Full-distance sky brightness reference | Maximum full-distance contribution / sr |

Fraction SE retains the producer's covariance with full-path Y; per-metre SE uses
the same metre width, even on the logarithmic axis. Tails retain mass and SE but
have no finite density. Zero observations remain zero; unavailable denominators,
incomplete captures and missing SE remain explicitly unavailable (NaN/precision
state). A zero full-atlas maximum differs from an unavailable maximum. The selected
atlas remains in linear contribution/sr units; the reference exposes a stable
brightness anchor for Fixed preview (the default). Auto uses the selected atlas peak.
`SkyRasterLayer::normalization_max` carries the display anchor to the renderer; a negative
value requests Auto. Equality includes the anchor, so a mode switch uploads the same
physical pixels with the new transfer without a query. Lamp heatmap opacity follows
relative-log magnitude, preserving the original MC image in zero-contribution cells;
valid-only interpolation and unavailable-cell hatching remain. Sun keeps its original transfer.
The curve uses contribution/m and a linked percent/m axis with scale `100/full_path_contribution`;
missing/zero full contribution omits the percent axis. Direct interval input uses the shared
canvas press owner, snapshots the pre-drag interval for Esc, and translates in linear/log
axis space with whole-interval boundary clamping. Amber fill marks the selected side,
with bright boundaries and small handles on the original interval even when inverted.
The blue curve has a light fill; its range uses finite values plus 10% headroom.
SE is numeric in hover and sampling details, with missing estimates explicitly unavailable.

中文技术摘要：同一次冻结光路以 Whole Sky 捕获一次，保存线性、对数全距参考剖面和全距热图。
刷选、反选只更新区间统计与选区热图，切轴保留物理选区，Reset 恢复全距统计。每米按实际米宽计算，
贡献除以发射曝光，百分比与箱占比以含双尾的未过滤全光路 Y 为分母；标准误沿用生产端的独立重复与
协方差计算。尾部不伪造密度，零观测与不可用分母、缺失标准误明确区分。全距热图的每球面度贡献最大值
作为稳定亮度参照；换光路或重采样撤回旧参照。运行时串行归约，保留 32 MiB 捕获与 16 MiB 归约预算，
不重复追迹、不随拖动重建全距参照。
默认 Fixed 通过 raster 描述携带全距峰值，Auto 仅改用当前切片峰值，不产生查询；零贡献覆盖不遮暗原图。
左轴每米贡献与右轴每米百分比按 `100/全光路贡献` 同步；缺失或零分母省略右轴。共享按压路由
按边界、内部平移、空处创建的顺序裁决，Esc 恢复按下前的范围；平移在轴空间保持宽度并整段限位。
琥珀色填充标记选中侧，亮色边界和小手柄留在原区间，反选时也不移动。蓝色曲线底色轻淡，
纵轴按有限曲线值加 10% 留白。标准误在悬停和采样详情中以数值呈现，缺失时明确显示 unavailable。

## Lamp host placement and status

Lamp first-use geometry is seeded at the main viewport work area's lower left,
up to 720×380 scaled design pixels, with width/height capped at 65%/42% of that work area.
Position and size use ImGui's first-use condition; no per-frame clamping or focus
request competes with a user drag. Existing saved geometry, row replacement,
repeat discovery and owned tool viewport placement keep their existing owners.
Sun retains its larger multi-pane default.

`AnalyzeRuntime::LampGeometryStatus` reports the geometry worker independently
from selected-Lamp capture/reference/reduction. It preserves partial/refused
outline qualifications when the worker settles or is stopped. `LampPreviewStatus`
reports both canvas visibility and the sampling lifecycle, including hidden
sampling and reduction. The Inspector readouts and fixed list status area share
that authority. The footer uses geometry status for Lamp, without a generic Ready
claim or Sun BandSum pending label. Discovery completion qualifies only the list;
the persistent status bar separately names Render MC and active background tasks.


### Lamp spatial density and brushing

Frozen Lamp paths use the same Inspector hierarchy as Sun: Distance Profile at
upper left, 3D Spatial Density below left, 3D Crystal & Raypath below right, and
collapsible Text Information on the right. All three shared splitters retain their proportions.
Lamp's first-use companion is 780×500 points, capped to 55% of the work-area height;
saved placement and manual resizing remain owned by ImGui. Sun panes are unchanged.

Presenter caches one complete `LUMICE_LampPointStream` per capture as compact
world-position, distance, linear-Y and `(run,event)` identity records. It does not resample, discard far
tails or cap the stream to the query's identity limit. Incomplete/cancelled streams
are unavailable rather than successful empty clouds. This cache costs
`sizeof(LampDensityPoint) × events` plus vector capacity, independently of the
capture and reduction budgets. Camera/display/selection changes reuse that cache.

Side (default) and Top are orthographic. 3D supports left-drag orbit, wheel zoom,
right/middle-drag pan and Fit (also F over the canvas). Fit includes all retained
points, O and L. Eye uses the main sky's exact lens, view, visibility, hemisphere
and aspect ratio, letterboxed into the density canvas. It moves no physical observer.
O, L, project ground, finite z_min/z_max and the distance endpoints provide geometric
context. Distance endpoint arcs describe the half-open [lower,upper) shell; Invert
selects its outside while retaining any spatial box.

Soft radial sprites carry linear Y into two additive RG32F channels: the entire
path and the selected contribution. Depth testing is disabled. Kernel area is
normalized so sprite size does not multiply energy. One relative-log tone mapping
follows accumulation. Fixed uses the full projected path peak; Auto uses the selected
projected peak, sharing the MC preview's Fixed/Auto preference. The spatial projection
has its own peak because its pixel measure differs from the sky atlas's Y/sr.
An unchanged view retains its texture/exposure with no temporal adaptation. Selected
only hides unselected contributions; Dim outside retains them at 6% linear weight.

Left-dragging a Side/Top box produces four world half-space planes, extruded through
the viewing depth. A new box replaces the previous one. Camera changes preserve
those physical planes. Clear or Esc removes only the spatial constraint; Distance
Reset restores only the distance domain. The main MC preview and full-distance
profile reduce the same capture through the planes. The curve remains independent
of the current distance brush and both axes keep their original edges. With a box,
the secondary axis is Box % / m (full-distance box Y as denominator); the selected
readout still reports its fraction of the complete path.

With both box and inverted distance, Presenter sums the two disjoint distance-tail
reductions within the box (one reduction when only one tail exists). The empty
inversion of the whole domain is an identical-query difference. Positive tail sums
preserve faint contributions without subtracting near-equal large values. Both requests pass the four planes
to the existing C API. This avoids complementing the box itself. Two C query owners
may coexist (up to 32 MiB reduction payload); bins and scalar sky data are owned by
the resulting Presenter value. Raw Y, event counts and normalized sky contributions
remain additive. The API does not expose their covariance, so derived SE is explicitly
unavailable, with a readout explaining the reason. Direct non-inverted reductions
retain the engine's original uncertainty diagnostics.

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
