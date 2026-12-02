# Path Inspector module

The Inspector is an independent Analyze v2 consumer, hosted by the MC discovery
workspace through its explicit **Inspect Path** action. A host owns
`gui::AnalyzeRuntime`, calls `Open` with a literal path input, and calls
`views::DrawPathInspector` inside an ImGui window. Closing a
window need not destroy the runtime; a document/path replacement calls `Open` or
`Reset`. No scene fields, dirty bits, analysis-list rows or old panel state are
owned by this module.

## Ownership and query boundaries

- The owner thread alone writes `AnalyzeViewModel`, display preferences and the
  adopted snapshot. Four draw adapters borrow const values and return commands.
- One exclusive worker owns query-local paths and density handles. It captures
  its own input/model/snapshot and `QueryTicket`, never a pointer to mutable GUI
  state. C paths therefore never receive overlapping calls.
- Replacing an intent increments a revision and cancels the old ticket. The next
  worker starts only after the previous future drains. The owner adopts only a
  matching revision whose ticket was not stopped. Cancellation is not a retry.
- `Reset` and destruction cancel and join before releasing borrowed inputs and
  stop storage. During an ordinary query the GUI keeps pumping frames.
- Profiles retain member/source-curve/native-node identity. A selected-node ray
  or readout is shown only when its stored selection matches the current cursor;
  pending work cannot relabel the previous node's successful answer.
- Curve-profile, covariance and chromatic calls are finite API operations without
  cancellation parameters. Their worker may finish its current call before it
  observes stop; the revision fence still forbids adoption. Trace, BandSum and
  Fiber use the controlled API. Terrain uses its distinct callback-shaped stop.

## Inputs and displayed measure

`presenter::InspectorInput` carries a deterministic crystal shape, literal face
word, refractive index, source direction, actual axis law and optional explicit
comparison indices. The reference skeleton changes the display manifold, never
that actual density. The Inspector queries one literal path, not a label-class
or physical-class sum. Workspace discovery remains a separate responsibility.

The BandSum raster uses a fixed 72 x 36 equal-area grid in longitude and
sin(latitude), with exact cell solid angles, and 16,384 deterministic lattice
samples. Its display uses a relative logarithmic color transfer; the legend
retains the physical maximum in power per steradian. This is not an exposure or
convergence certificate. Unavailable cells are hatched. Pinned and truncated
answers show their own explanation instead of a false black raster. Rank-zero
answers additionally retain total power, refinement change and convergence flag.
No Monte Carlo reference image is supplied by the current independent host.

## Views and interaction

- **Sky Map** draws visible native Family / Caustic / Collapsed / Fiber layers,
  exact event marks, available local one-sigma blur envelope bands, and selected
  position/TIR chromatic correctors. It splits longitude seams before ink/picks.
  An arc hit returns a real node; an independent sky hit has no invented hot seed.
- **u-Sphere** is an explicit placeholder, not an empty-support result.
- **3D Crystal & Ray Trace** uses the editor mesh, exact selected pose and
  `AnalyzeExpandNode` contacts/directions. Camera/frustum math is reused from
  `CrystalRenderer::ComputeMvp`; no former panel interaction or copy is involved.
  Refused recovery never produces an approximate replacement ray. Face contacts
  identify entry/exit/reflection and available TIR state. Camera orbit/zoom is
  independent T-session display state. The shared `components/object_orbit` owner
  makes the near surface follow left-drag motion, clamps pitch clear of the poles,
  zooms the camera stand-off with the wheel, and restores yaw/pitch/zoom defaults
  on double-click. These inputs do not change the exact physical pose or cursor.
- **1D Physical Profile** switches between native forward curves and returned
  Fiber branches. Each quantity has one axis: log density, area, transmission,
  or the applicable geometric factor. Native parameter/SO(3) arclength is named
  explicitly; it is not sky arclength. Gaps/non-finite values are not interpolated.
  Transmission overlays compare the first/last supplied indices against main
  optics; the readouts retain every supplied index and its per-face optics.
  Clicking/dragging chooses a native node rather than creating a resampled pose.
- **Controls & Structured Readouts** owns no physics. It emits skeleton/layer/
  display/query commands, prints decomposition and current-node summaries, and
  exposes terrain claims separately from their coverage and stop qualifications.
  Unsupported/partial/refused values remain present with reasons or status codes.

Hot-seed expansion retains the chosen arc cursor. Independent sky queries use
full-dimensional Fiber discovery even if the reference skeleton is restricted;
that sky cursor remains independent until a native Fiber node is selected. A
replacement Fiber removes prior Fiber curves and their retained sources instead
of accumulating hidden branches indefinitely.

## Layout and display lifetimes

Auto chooses Wide at 1,200 design units; manual Wide/Compact overrides are
T-session. Wide uses sky/u/Split plus crystal above profile/readouts. Compact has
three upper and two lower tabs. The nominal 65/35 vertical split yields to content
minima at short heights: the lower pane reserves its live-font controls, title,
footer and axis insets plus an 80-design-unit scrub area; the upper canvas retains
160 design units. Below both minima the two panes shrink proportionally.
Neither layout nor tabs modify query identity, selected node, real density or
result ownership. Layer hiding removes ink/hit targets but retains the cursor.
Camera motion and metric/display choices likewise do not query the engine.

## Verification placement

Presenter source/optics/status assertions live with the framework-free presenter
tests. Runtime-to-presenter ownership, supersession, actual BandSum mass and
cursor chains live in `composition-correctness/gui/test_inspector_runtime_chain.cpp`.
The GUI smoke in `gui/functional/test_path_inspector.cpp` uses real submitted hit
rectangles and synthesized picks/scrubs, switches layouts/tabs, exercises orbit,
and captures Wide, Compact and Split frames. Its captures are evidence for human
inspection, not an aesthetic approval or refreshed golden-image oracle.
