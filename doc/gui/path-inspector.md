# Path Inspector module

Lamp scenes use [frozen MC discovery](../user-manual/06-raypath-analysis.md#lamp-discovery)
and the read-only Lamp Outline sky overlay described below. Path Inspector and its
Fiber, Profile, Blur and u-Sphere modes remain Sun-only, including after switching
a frozen Lamp result's live editor back to Sun.


The Inspector shares the Analyze workspace's selected literal-path runtime.
Selecting a single-crystal AnalysisList row previews it on the main picture;
**Inspect Path** or a double-click opens/focuses the diagnostic window without
restarting the query. A host owns
`gui::AnalyzeRuntime`, calls `Open` with a literal path input, and calls
`views::DrawPathInspector` inside an ImGui window. Closing a
window need not destroy the runtime; a document/path replacement calls `Open` or
`Reset`. No scene fields, dirty bits, analysis-list rows or old panel state are
owned by this module.

## Ownership and query boundaries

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
The main picture's Layers menu holds independent toggles — MC Image (default on),
Path Density (the selected physical class's on-demand BandSum raster), Arc Curves,
Blur Band and Dispersion. MC Image and Path Density together blend 25% MC image
with 75% path brightness; MC off leaves the dark sky carrying only the enabled
density and vector layers, and Density off restores the plain MC image. Raster
lookup uses each fragment's world direction, independent of lens projection.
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
- **1D Contribution Curve** uses one unnormalized **log10 left axis in every mode**,
  with **Total** and individually toggled components. Axes adapt to visible factors:
  Fit uses a peak-anchored **3–10 decade** span; Full uses **3–16 decades**.
  Geometric and product poles reach the upper edge with explicit divergence labels,
  rather than disappearing as gaps; unavailable samples still break ink. Natural-log density converts directly to log10 without
  exponentiating deep tails. Family1D uses `1/sigma1` and optionally includes rho
  in its Total; full SO(3) SkyFiber uses `1/J`. Caustic geometry is the positive
  fold concentration, using `abs(beta)`, not signed beta as a log factor; signed
  lateral beta remains a diagnostic readout. Collapsed Arc and sampled fallback
  sections have no geometric factor.
  **RGB** compares the first/last explicit indices via the transmission ratio;
  red circles and blue squares retain spectral-event identity without color alone.
  An independent right axis shows `T_B/T_R` on a reciprocal-symmetric log span
  around 1, with a minimum factor of **1.25** and a cap of **50** in either direction.
  RGB and this transmission ratio do not depend on the T component toggle.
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
  chromatic position retracing. RGB shows the ratio of effective whole-fiber
  transmissions on Collapsed Arc, and single-pose transmissions on Q² Fiber. Worker-owned
  comparison summaries and TIR roots retain native branch/member identity;
  controlled operations share the query ticket and revision fence. Spectral roots,
  comparison kink searches and comparison-fiber integration are lazy: RGB enables
  them, while weighted density alone evaluates only the reference fiber. Each
  adoption/cache activation reconciles current display intent with retained payloads,
  including RGB enabled during an initial query; warm toggles reuse completed work.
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

**Entry Grazing** and **Exit Grazing** are separate, default-off toggles in the
main Analyze **Layers** and Inspector profile **Overlays** menus. Both project the
same runtime preferences and eligibility. They require a Sun path with at least
entry and exit faces and an actual Q² reference manifold with exactly two free
axes (Column or Lowitz). Zero-width scene axes are translated to explicit pinned
Analyze coordinates; positive-width distributions retain their original law.
Other skeletons, missing/multiple-scattering selections,
Lamp discovery and stale main-picture paths show disabled items with reasons.
The u-Sphere and Crystal menus omit these sky-only commands.

Entry uses solid green ink; Exit uses orange dash-dot ink. Point images use a
circle and square respectively. The legend identifies each enabled layer and its
pending, unsearched/stopped, incomplete/refused, sampled or none-sampled state.
They are independent of **Arc Curves**, TIR Arcs, Corridor Walls and TIR Markers.
These are **read-only optical limits: finite aperture is ignored**, and partial
reflections are allowed. They do not imply a valid ray, flux, finite corridor or
Profile. Parallel slab entry and exit coincide; the capability reports that limit
as Entry only. Zero sampled pieces does not prove that a limit is absent.

The controlled grazing job starts only when an eligible visible host requests a
layer. The two toggles share one immutable per-path/skeleton/generation payload,
traced for each literal sky-distinct member without changing ordinary curves,
profiles or selections. Cursor/member/ROI edits cannot adopt an old cursor from
the result. Withdrawing both toggles or closing the last host stops the job and
rejects its completion; reopening can request it again. Path, skeleton and
generation replacement reject superseded results. Stop remains latched until an
explicit retry. Closing Inspector keeps work needed by the visible main canvas.

Hover explains optical scope; ink adds no hit target, Arc entry or independent
cursor. Ordinary point/arc picks, Point-cone marker drags and Alt/Option placement
retain their existing routes even over the reference lines. Diagnostics records
each member's API error, trace status, grid, work counters and unresolved cells;
small loops or tangencies can escape this finite sampled search.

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
the initial query even with RGB disabled. A non-uniform law manually displayed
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

Selecting a frozen single-crystal Lamp row activates the shared runtime, but not the
Sun diagnostic window. **Lamp Outline** is default on in Layers, has a stable keyed
command, and never participates in sky picking. **Eye-adjacent Arcs** is a separate
read-only b → 0 reference (default off), disabled when the frozen crystal layer does
not contain z = 0. Both preferences are session-only; Sun Arc Curves remains independent.

The worker uses API 508 controlled tracing over each sky-distinct literal representative
of the captured physical P/B/D class. Its owning copied line payload retains member,
kind, step/face, sky positions and metric observer distances. Sampled spatial chords
are intersected with the frozen layer and range, including outside-to-outside crossings;
no clipping-surface curves are synthesized. Metric hover gives each sampled segment's
endpoint distances. Projection seams break ink without creating picks.

The always-visible legend identifies the ideal omnidirectional point source, ignored
finite radius and orientation broadening, and an enabled beam's ignored cone. It also
distinguishes pending, stopped/unsearched, incomplete/refused and none-sampled states.
No finite search proves completeness; placement continua and distances above 1000 lamp
distances are omitted. The overlay is a geometric reference, not Lamp brightness,
attenuation, broadband transport or an exact solution for broadened orientations.

Lamp work shares the runtime's cancellation ticket, epoch fence and eight-entry LRU.
Frozen distance, layer, range and beam-notice identity enter the cache key. Withdrawing
the overlay or last visible sky host cancels unfinished work without adopting it;
completed data survives a display toggle. Lamp never schedules Sun BandSum, profiles,
Fiber, blur, sphere or radial enrichment, and never obtains an analytic sky cursor.

The UI, outline payload and scientific palette selectively adapt
[GalliumBoride's commit 8b322c72d5](https://github.com/GalliumBoride/Lumice/commit/8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5),
with stricter Lamp-only read-only controls and convex spatial clipping.
