# Analyze v2 interaction boundaries

This is the current product boundary for the MC discovery workspace and its
Path Inspector. It replaces the [historical workspace contract](../archive/analyze-interaction-contract-2026-11-04.md),
whose automatic diagnostics, two inspection windows and detailed layout rules
are not compatibility requirements. This contract is not a verification report.

## 1. Workspace: discover and select

The workspace answers one question: which raypaths contribute to this scene or
selected sky region?

- The scene crystal list shares the Render document model; it is not a second
  editable scene. Scene changes and Exclude write through the document owner.
- Analyze Run/Stop is explicit. The host owns the MC discovery run and stop
  handshake. Display changes, row selection and Inspector opening are not Run.
- The main image is the MC simulation preview, with Whole sky / Point cone ROI.
  Point selection and cone-radius visualization refer to sky directions, not
  window pixels. Camera/layout changes do not silently redefine the ROI.
- Three columns retain Render's spatial roles: scene crystals, Sun and View/Display
  on the left; a full-height MC picture in the middle; Discovery controls,
  scrollable AnalysisList and selection actions on the right. A bounded vertical
  divider resizes the right column without collapsing the picture.
- Main-picture camera gestures share Render's orbit, wheel-zoom and Angular
  Distance pick owners. Left-drag orbits and the wheel changes FOV except under
  full-sky lenses. Explicit Angular Distance/background picks and their held-press
  locks suppress camera/ROI edits. In Point cone mode, a missing center is seeded
  once; dragging its marker moves it continuously, while Alt/Option+click places
  it directly. Ordinary off-marker left-drag remains a camera gesture, not ROI.
- AnalysisList is the sole interpreter of result identity, energy share,
  cumulative share, uncertainty, P/B/D grouping, CSV rows and Exclude eligibility.
  Host search locates a displayed row and selects it through that presenter;
  shared components emit text/find-next and reveal requests, not list semantics.
- Exclude writes the selected path's filter through the scene owner. CSV exports
  the presenter's rows through host file I/O, not a second table formatter.
- A selected path has a compact identity summary: algebraic decomposition,
  equivalent wedge angle, slab status and recommended skeleton when available.
  One explicit **Inspect Path** action opens the Inspector for that literal path.
  Selection is not an automatic diagnostic-report tree.
- Pending, stale, stopped, partial and unavailable results remain distinguishable.
  A result's scene/path identity must not be relabeled as the current input merely
  because a later edit or selection happened.

## 2. Inspector: one path, one cursor

The Inspector is one explicit window, not separate Raypath view and Pose & trace
windows. Its runtime owns analytical queries and adoption; it does not own the
scene document or MC list. The [Inspector module contract](path-inspector.md)
owns detailed runtime, measure and display-lifetime rules.

- The host passes a literal path and its frozen input identity to the runtime.
  Class grouping in the MC list is not a claim that the Inspector computes a
  class sum. Replacing the document/path invalidates the previous intent.
- One result-bound arc/sky cursor drives all views. Arc selection keeps the real
  native member and node; an independent sky selection does not invent a seed.
- The five view roles are Sky Map, u-Sphere, Crystal & Ray Trace, Physical Profile
  and Controls/Structured Readouts. The u-Sphere slot may honestly identify its
  unimplemented state; it must not impersonate empty physical support.
- Four native curve layers are Family / Caustic / Collapsed / Fiber. Hiding a
  layer removes its ink and hit targets, not the shared cursor. These layers are
  not a compatibility mapping of the former overlay groups.
- Skeleton selection changes the reference display manifold, never the actual
  axis density. Real density and literal-path identity remain explicit.
- Wide and Compact rearrange the same views. Tabs/layout changes preserve cursor,
  result and query identity; they do not start another analysis or layer store.
- Camera and display-only edits do not recompute physics. Closing the Inspector
  is not an implicit scene edit or discovery run.
- Stop, supersession and replacement prevent stale adoption. Long finite calls
  may drain before stop completes; the UI must not call that a new success.
- Quantities keep their native units and axis/measure meaning. Refused, pinned,
  truncated and partial answers retain their reasons/coverage rather than an
  invented black raster, approximate ray or empty-success chart.

## 3. Ownership and dependency boundary

The new Analyze path consumes the presenter and the v2 public capability surface
(`lumice_analyze.h`, engine/editor capabilities as needed). It must not reconnect
legacy `lumice_raypath.h` or internal raypath code to preserve an old reading.

The presenter owns identity, result interpretation and selection semantics. The
runtime owns worker lifetime, cancellation and revision-fenced adoption. The host
owns document edits, filesystem actions and window lifetime. Shared controls
borrow drawing data and return admitted edits/hits; they own none of those
semantics. See [shared GUI controls](gui-components.md) for that boundary and the
[visual language](gui-visual-language.md) for appearance.

## 4. Retirement boundary

The former overview/map/point/survey/panel stack, its four query pumps, automatic
diagnostic cards, old raster/refiner conventions and layout-detail tests retire
as a product surface, without migration or compatibility shells. Archived prose
records why that design existed; it does not constrain the new workspace.

The old raypath engine module, C capability and `raypath` CLI are now retired
without compatibility shells. MC `analyze`, filtering, coloring and the v2 analytic
kernels remain. Archived contracts are historical evidence, not active requirements.
Writing this contract does not certify aesthetic acceptance or a successful test run.
