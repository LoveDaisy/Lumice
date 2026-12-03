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
- The main image is the MC simulation preview, with Whole sky / Point cone ROI,
  plus the selected single-crystal path's Sky Map. MC (default), Path and Blend
  choose the main-picture background; Path Overlays controls native curve layers,
  blur, dispersion and the runtime's reference skeleton.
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
  Selecting a single-crystal row asynchronously activates its main-picture path
  preview. **Inspect Path** or double-click opens/focuses the diagnostic window on
  that same runtime, without restarting an identical query. Multiple scattering
  or no selection hides path ink and disables ordinary arc/Fiber clicks.
  Selection is not an automatic diagnostic-report tree.
- A stationary ordinary click on visible path ink selects its native arc node;
  empty sky queries a standalone Fiber and shows a diamond/crosshair, independent
  of the cone ROI. Dragging remains orbit, Alt-click/marker drag remains cone ROI,
  and explicit Angular Distance/background locks take priority over all of them.
  Path/Blend are screen-only: screenshots, full-sky export and Render remain MC.
- Both workspaces share the collapsible three-column shell and restore strips. Analyze's
  left column uses the Render right-controls width (300 design pixels); its right list
  starts at 330 and resizes down to 270. A permanent compact toolbar above the full-bleed
  picture owns Run Analyze/Stop, MC/Path/Blend, Path Overlays and gesture help. No selected
  inspectable path means MC selected and Path/Blend unavailable, not a disappearing toolbar.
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

The Inspector is one explicit window, not separate Raypath view and Pose & trace
windows. Its runtime owns analytical queries and adoption; it does not own the
scene document or MC list. The [Inspector module contract](path-inspector.md)
owns detailed runtime, measure and display-lifetime rules.

- The host passes a literal path, full captured ensemble, requested physical P/B/D
  bits and frozen input identity to the runtime. The Inspector traces sky-distinct
  representatives and sums their physical brightness with conserving multiplicity;
  only proven proper shape/pose symmetries justify deduplication. Replacing the
  document/path/symmetry invalidates the previous intent.
- One result-bound arc/sky cursor drives all views. Arc selection keeps the real
  native member and node; an independent sky selection does not invent a seed.
- Sky Map lives solely on the workspace main picture. The Inspector retains
  u-Sphere, Crystal & Ray Trace, Physical Profile and Controls/Structured Readouts. The u-Sphere slot may honestly identify its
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
