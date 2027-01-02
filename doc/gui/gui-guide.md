[中文版](gui-guide_zh.md)

# GUI Guide

This document describes the Lumice GUI application — an interactive graphical interface for configuring and previewing ice halo simulations.

## Building and Running

```bash
# Build the GUI application
./scripts/build.sh -gj release

# macOS
open ./build/cmake_install/static/LumiceGUI.app

# Linux
./build/cmake_install/static/LumiceGUI
```

The GUI requires a display server and a GPU with OpenGL 3.3 Core Profile support.

## UI Layout

The main window is split into six regions; use the table below to locate them.

![Current LumiceGUI layout with config_example.json, 30M rays](../figs/gui_screenshot_example_06.jpg)

| # | Region | Purpose |
|---|--------|---------|
| 1 | Top Bar | File operations (New / Open / Save), simulation Run / Stop / Continue / Revert, panel collapse toggles |
| 2 | Left Panel — Crystal Parameters | Scattering layers and the crystal cards inside each layer (geometry / axis / filter / proportion) |
| 3 | Right Panel — View Parameters | Scene (Sun or Lamp + Simulation), View (Projection + Pose), Display (Resolution / EV / Background, incl. the aspect combo), Overlay |
| 4 | Render Preview | The lens-projected halo image accumulated as rays land |
| 5 | Status Bar | Simulation state, analysis activity, ray count, sampling density, current resolution / lens / FOV, file name, log toggle |
| 6 | Popup Editor | Non-modal Edit Entry window opened from a crystal card; edits Crystal / Axis / Filter |

The left and right side panels can be collapsed independently — useful when you want a wider Render Preview during simulation.

Read-only text can be copied: right-click a line of the log panel, a row of the Raypath Analysis list, or the filter editor's live preview for a **Copy** menu, and the log panel's tool row and the Summary window each carry a button that copies the whole panel (**Copy**, **Copy as text**) as plain text.

## Top Bar

From left to right, the Top Bar exposes:

- **Left panel collapse**: `<` collapses the left panel; `>` expands it again (also bound to the `[` key).
- **Run / Stop**: a single fixed-width button that toggles between green **Run**, red **Stop**, and disabled **Stopping...** depending on the render lifecycle. Crystal, scene, view, and display controls remain editable during a run; simulation-affecting edits are live-committed at a throttled cadence while display/view edits update without restarting the accumulation. Backend-construction controls remain gated while the backend is busy.
- **Continue**: adds the current `Rays(M)` budget to a completed or manually stopped render instead of starting from zero. It is disabled when there is no live accumulation, a run or analysis is busy, the last server session was an analysis, or simulation-affecting configuration has changed; its tooltip states the blocking reason.
- **New / Open**: project lifecycle actions, disabled while a render, Stop drain, or raypath analysis owns the backend.
- **Save**: opens a popup menu. The menu itself remains reachable while the backend is busy so read-only exports do not disappear; `Save` / `Save Copy` are disabled until the backend is available. It contains:
  - `Save` / `Save Copy` — write the project as a `.lmc` file
  - `Screenshot...` — export the current Render Preview as PNG. It first opens a small options
    window, prefilled with what the preview shows: per overlay family a **Line** and a **Label**
    box, and the display mode (Normal / Channel B-R). Untick a box to leave that line or label out
    of this one export; a family the preview is not showing is greyed and cannot be added here —
    turn it on in the Overlay panel instead. Nothing chosen here is kept: the panel and the preview
    are unchanged, and the next Screenshot starts again from what the screen shows. The display mode
    may be switched either way for the export, except under Print (as in the preview) and while the
    Colored raypath composite is switched on for a coloured run, where the other mode would need a
    different picture than the one uploaded for the screen (both greyed, with the reason on hover). **Export...**
    then asks for the file name.
  - `Dual Fisheye Equal Area...` / `Equirectangular...` — server-side off-screen exports, available after a render session exists (including while it is still accumulating)
  - `Config JSON...` — export the configuration in JSON form, for re-rendering with the CLI. The
    exported renderer describes what the Render Preview is currently showing: the display
    projection and FOV, the view angles, the visible hemisphere, the background colour, the horizon
    line switch and the aspect preset's canvas shape, with the manual EV baked into
    `intensity_factor` (the CLI has no display-time exposure).
    Grid lines and labels are exported from the current overlay settings. Free and Match Background
    use a 2:1 canvas. The separate `front` flag follows the effective **Front** clip, which is off
    for full-sky lenses and Globe even if the stored choice is on.
    Importing a fixed `render[0].ray_color` tint from Config JSON triggers a notice.
    Reopening the saved `.lmc` does not repeat this notice. The project keeps the value,
    but preview and Config JSON export ignore it under both tones, including after switching back
    to Screen. Export writes `[-1, -1, -1]`. For the tint, run the original configuration with
    `Lumice -f original.json` and set that renderer's `tone` to `"screen"`.
  - `Export Diagnostics...` — write a JSON report of this machine, the current document and this
    session's texture-upload attempts to a file you choose (see "Diagnostics Report" under File
    Operations). Always available, even mid-run: the export is a read.
  - `Include Texture in .lmc` — toggle for the next save. Screenshot lines and labels are controlled by the one-shot options window described above; they do not modify the Overlay panel. The two server-side panorama exports do not carry the preview's text-label layer.
- **Colors / Summary**: two buttons that each open an independent, non-modal window beside the
  preview — the raypath colour classes and the read-only **Summary**, one page of the current
  configuration (version, sun, simulation,
  render settings, then every layer with its entries' crystal, shape, axis and filter) laid out
  in two columns to fit one 1280 × 900 screen and be screenshotted and shared — each row under
  the label the panel itself uses, including both Sky Color and Paper Color rows.
  New/Open/Save/Colors/Summary/Settings share one width tier:
  all show icon + word when the complete bar fits, all show only their icons in a narrow window.
  Tooltips keep every command's name and explanation, including disabled New/Open.
  The Summary has no image export of its own: take the picture with
  your operating system's screenshot tool (⌘⇧4 on macOS, Win+Shift+S on Windows, or your
  desktop's equivalent on Linux); **Copy as text** on the line below the version, aligned left,
  puts the same page on the clipboard as tab-separated text. See [Configuration Summary](#configuration-summary).
- **Render | Analyze**: switches between rendering and analysis without changing the document or starting/stopping a run. See [User Manual — Raypath Analysis](../user-manual/06-raypath-analysis.md) for discovery and Inspector use, and the [interaction contract](analyze-interaction-contract.md) for gestures and availability.
- **Settings** (gear icon, with its word when wide; always named in its tooltip): the personal-defaults editor — what a *new* document starts from, plus the
  `Application preferences` rows at the top, which describe this machine rather than any document:
  the GPU backend and worker count a new document starts with, and **UI scale**, a multiplier
  (75% – 200%) applied on top of the display's own scaling to every piece of the interface —
  text, controls and panels alike. The display's scaling (Windows 125% / 150%, a Retina screen)
  is detected on its own and needs no setting; the multiplier is for making everything larger or
  smaller than that. Unlike the server-property neighbours it takes effect in the running window the moment it
  is changed; **Save as my defaults** keeps it for every later start (`app.ui_scale_multiplier` in
  `user_defaults.json`), and a value tried but not saved stays in force until the program exits —
  the `(this window: N%)` note beside the control shows what the window is actually using.

  **Entry Edit startup style** chooses Wireframe / Hidden Line / X-Ray / Shaded for the next
  application start. **Save as my defaults** persists it; neither editing nor saving changes the
  current session. **Factory preview style** removes only this preference on Save (Hidden Line on the next
  start); closing without saving discards that edit. The `Custom startup style` / `Factory startup style` and
  `this window: GPU …, … workers, UI …%, preview …` note distinguish the working default from the current window settings. The style combo inside Entry Edit remains
  temporary across editor reopen, New/Open/Revert and Reset View; it never writes defaults.
  **Reset all my defaults** affects the document-default checkboxes, not application preferences.

  Nearly every listed setting is editable in place. A field whose stored choice the current
  configuration does not consume — a ground colour under the other tone, `Back fade` under a lens
  other than Globe, the portrait/landscape orientation under a preset that cannot be flipped —
  stays editable and shows a hover note saying the value is kept for when it applies again. Rows
  the current mode does not apply to at all are greyed instead, with the reason on hover: `Rays(M)`
  under Infinite rays, `Roll` under Globe, `Front` under full-sky lenses and Globe, `Show As` under
  Print, the background rows under Print / Channel B-R / with no image loaded or hidden, and the
  overlay and marker colours under Print — greyed in the main panels by the same rule, so a
  control never promises an effect the frame cannot show. Two settings remain read-only, the stored
  `renderer.ray_color` (no GUI tint control) and the four view angles under a full-sky lens.
  The `Presets` section tunes every face — type, mean, spread —
  of every axis of every storable preset (Column / Plate / Parry / Lowitz and Random; old files
  without a retuned Random resolve to its built-in definition), and each saved wedge preset's
  Miller indices are editable in place (the angle follows).
- **⚠ Revert**: at the right end of the bar, beside the right panel toggle. Appears only after parameters have been changed since the last simulation finished (status `MC modified`); restores the configuration that produced the last result. Its slot is held while it is hidden, so nothing else on the bar moves when it appears.
  The Colored/Full Spectrum control and warning reserve a fixed slot, so signal or run-state updates never move neighbouring commands or change the label tier.
- **Right panel collapse**: `<` / `>` mirror the left toggle (also bound to the `]` key).

## Analyze — Sun and Lamp inspection

Switch **Render | Analyze**, choose **Whole sky** or **Point**, then press **Run Analyze**. Point's marker is moved by dragging it or Alt/Option-clicking the sky; ordinary dragging still rotates the camera. Click a list row to preview it, then double-click or **Inspect Path** to open the shared Inspector. Search and CSV retain the captured table's energy denominator.

For **Sun**, the profile, Sky Map/u-Sphere, 3D Crystal & Ray Trace and Text Information share a selected point. For **Lamp**, the Inspector instead has **Distance Profile** above **3D Density** and **3D Crystal & Raypath**. Both modes start with the same roomy 1100 × 740 floating window, scaled with the UI. Lamp gives the profile 40% and the 3D row 60% of the left height. 3D Density orbit follows the same drag direction and sensitivity as Lamp Scene and 3D Crystal. Sample fields live under **Text Information → Sample**, with one compact crystal toolbar. Drag the dividers or collapse the information sidebar to make room. A spatial box changes the profile axis to **Box % / m** and names its Side/Top origin in the density status; gesture help is in (i). Routine partial outlines use a muted **Outline (partial)** indicator; full diagnostics remain in **Outline (i)** and **Text Information → Outline diagnostics**, while genuine failures still warn. Opening an eligible Lamp row samples it independently on CPU and enables **MC Path Preview**; the sample covers Whole Sky even when discovery used Point.

Brush a distance interval in metres, move/resize it or use **Invert**. **Reset** restores all distances but keeps the spatial box. In Spatial Density, **Side / Top** are orthographic and support box selection; the box extends through the hidden depth. **3D** provides orbit/zoom/pan/Fit; **Eye** uses the main sky projection. The box restricts the sky preview and full-distance profile and survives camera changes; Clear or Esc removes it. **Dim outside / Selected only** is display-only, and **Fixed / Auto** controls relative brightness.

The Lamp crystal pane starts empty. Click a density spot without dragging, or choose **Sample → Pick Strongest**. **Next Sample / Clear Sample** cycles/removes the event. A valid pick draws the actual saved crystal pose and ray contacts, with wavelength, distances and weight; the spatial pane marks S → X → O. The enlarged crystal is illustrative in scale, not a mean pose. Selection edits clear it; camera edits preserve it. These views reuse captured samples rather than retracing on each brush.

![Lamp spatial density and one real sampled crystal raypath](../figs/analyze-lamp-sample.jpg)

**Outline** (legend: Fold, Aperture, Entry Grazing, Exit Grazing) is idealised geometry, not sampled brightness: it ignores finite lamp radius, orientation spread and beam clipping. Lamp discovery uses only the first scattering layer; direct-through and finite-sample limitations apply. Inspect the separately named discovery, outline and MC sample status below the list and in the footer. Scene changes label frozen old results; Point ROI changes request a table refresh without changing Whole Sky inspection. Follow the [complete Analyze walkthrough](../user-manual/06-raypath-analysis.md) for gestures, interpretation and refresh rules.

## Colors: populations and paths

Click **Halo color** next to Weight in either Edit Entry layout. Choose red. You can now change it on the crystal card, independently of its link-group color. Open **Colors** to see populations without a base color at bottom left. **Assign colors** acts only on those populations.

In the Colors detail pane or any swatch menu, click a preset to apply it immediately. Click **Custom…** or the preview beside it to open the picker. For a first custom base color, close the picker and click **Apply**. Existing colors update as you edit.

The list and the population’s related rules show each path’s enabled symmetries: `3-5` for none, `3-5 [B]` for B only, or `3-5 [PBD]` for all three. **Whole** has no suffix.

Select the red population, click **Add rule**, choose yellow for `3-5`, and **Run**. Those paths turn yellow, the remaining rays through this population stay red, and unassigned rays retain their spectrum. Drag the grip to change Painter stacking, not assignment. Click the eye to hide, Alt-click to solo, or turn off **Enable colors** to see Full Spectrum. Hiding never reassigns rays. Deleting a rule or choosing **Natural** to remove a base color requires another run.

**Run Analyze** keeps the last picture but stops live recoloring. You can still switch between its Colored and Full Spectrum views. Click **Run** in the top bar to render with any new colors, visibility or blending settings.

Base colors follow the physical filter in Edit Entry. **Copy filter** makes independent conditions with the same symmetry settings. Legacy multi-match classes keep their original editor and semantics. See the [workspace and shortcuts](colors-interaction.md) for combinations and conflicts.

## Left Panel — Crystal Parameters

### Layer & Crystal Cards

The left panel holds one or more **scattering layers**, each containing one or more **crystal cards**. Layers stack from top to bottom; rays exit the previous layer and enter the next with the layer's `Prob.` value (disabled when there is only one layer).

![Current two-layer scene: examples/44-parhelia.json, 5M rays](../figs/gui_scattering_combined.jpg)

Each crystal card reflects one entry in the scattering layer:

- **Thumbnail** (left): a small 3D preview of the crystal geometry; the cache repaints when geometry or axis settings change.
- **Crystal row**: type (`Prism` / `Pyramid`); click the card to open Edit Entry.
- **Axis row**: the crystal's axis label (`Parry` / `Column` / `Lowitz` / `Plate` / `Random` / `Custom`). The label is whatever you picked for the crystal — it does not follow the parameters — and a warning mark after the word means the parameters have drifted outside the label's usual range (hover for the details).
- **Filter row**: a one-line summary of the ray-path filter.
- **Weight slider**: how this entry shares its layer's ray budget (0–100). It is retained but becomes inert while the entry is excluded.
- **Action rail** (right): four always-visible slots for participation, Link, Duplicate, and Delete.

The Popup Editor's **Axes** checkbox shows or hides its coordinate axes. The thumbnail can be drawn in four render styles. The style selector lives in the Popup Editor's preview pane, which both of that editor's shapes keep on screen the whole time — see the [Popup Editor](#popup-editor) section.

![Current Shaded crystal preview in expanded Edit Entry](../figs/gui_crystal_styles_combined.jpg)

The bottom of each layer carries a `+ Crystal` button (add another entry) and the layer header carries a right-aligned `x` (delete the layer; disabled when only one layer remains). A bottom-of-panel `+ Layer` button adds a new scattering layer.

### Card Action Rail

The right edge of every card carries four always-visible buttons, one per row:

- **Participation toggle** — include or exclude this entry on the next run. Excluding it dims the thumbnail and disables the Weight row without discarding the stored weight; it does not subtract already-accumulated pixels from the current image.
- **Link** — enter pick mode for this entry. An accent outline on the same button indicates that the entry currently belongs to a linked group; hover lists the other members.
- **Duplicate** — create an independent deep copy directly below the original, including crystal / axis / filter / weight / participation state.
- **Delete** — remove the entry. It is destructive-styled and disabled when the layer would otherwise be empty.

The fixed rail keeps card geometry stable and makes all four actions reachable without first hovering.

**Reordering** — drag a card by its thumbnail and drop it on another card of the same layer: the upper half of the target card places it above, the lower half below, and an accent line in the gap shows where it will land. Cards cannot be dragged into a different layer. A click on the thumbnail that does not turn into a drag opens the editor, like a click anywhere else on the card.

### Linked Entries

Two or more crystal cards that share the same crystal configuration and filter configuration form a **linked group**. Edits made through any member — crystal shape, axis distribution, or filter — are automatically visible on every other member in the group.

**Link status and pick mode** — The card rail's Link button is both the action and the persistent status indicator: an accent outline means at least one other entry shares the same crystal and filter, and its tooltip lists those members by layer and index. The editor repeats the same sharing status and also offers **Link to...** and **Unlink**.

Click Link on the card, or **Link to...** in the editor, to enter pick mode. If the editor was open it closes, and a yellow hint bar appears at the top of the left panel:

> Pick mode: click an entry to share crystal/filter from Layer X / Entry Y (Esc to cancel)

Click any *other* card to link the current entry to it — the current entry adopts that card's crystal and filter. The popup editor reopens on the current entry so editing can continue from where it left off.

**Exiting pick mode without linking:** press `Esc`, or click any blank area in the panel (or switch panels), to cancel. The original crystal and filter are preserved.

**"Unlink"** — When the card belongs to a linked group, an **Unlink** button appears in the sharing status row of the popup editor. Clicking it forks the shared pool slots: the entry receives a private copy of its crystal and filter and leaves the group. Other members are unaffected.

**Duplicate vs Link** — The Duplicate rail button (see [Card Action Rail](#card-action-rail)) creates a fully independent copy of the entry. Unlike linking, subsequent edits to the original and the copy never affect each other.

**Edit propagation in a linked group:**
- Crystal and filter content edits in the popup editor are automatically reflected on all group members via the shared pool — no extra action required.
- Adding or removing a filter on one member also updates the filter reference for the entire group, so the Link button's accent outline remains and the group stays coherent.

**Co-shared highlight** — While the popup editor is open, other cards in the same linked group display an accent-coloured border. This makes it easy to see which entries will be affected by the current editing session.

## Right Panel — View Parameters

The right panel groups every parameter that influences how the simulated rays are rendered. Four collapsing sections are open by default.

### Scene

- **Light Source — Sun / Lamp**: switch in the existing Scene group. Sun keeps `Altitude` (-90° to 90°), apparent `Diameter` (0° to 5°, 0 = point), and `Spectrum`. Lamp starts at altitude 12°, eye distance 20 m, sphere radius 0.15 m, omnidirectional, with a lower crystal bound at ground (−1.6 m relative to the 1.6 m eye). Each source keeps its own geometry and spectrum when switching; presets and Custom probes are available for either.

  New scenes use a 0.5° Sun at factory settings. Importing Sun JSON without `diameter`
  gives a point source (0°), just as in the CLI. Write `"diameter": 0.5` for a disc.

  **Try a street-lamp halo:** Open [`examples/street_lamp_halo.json`](../../examples/street_lamp_halo.json), then Run. It contains near-horizontal plates and a short 0.5-million-ray unfiltered preview. You can add a 3–5 raypath filter to isolate refracted light, at the cost of fewer accepted rays. Alternatively choose Lamp in a new scene and edit the crystal as usual. Change altitude or distance, then Run again after a finite run (edits during an active run follow the ordinary live-edit cadence). Save as `.lmc` to retain both source buffers; Open restores them. Export Config JSON writes only the active physical source.

  ![street_lamp_halo.json after 500K rays, with the shared Lamp Scene (3D) editor](../figs/gui_screenshot_example_07.jpg)

  **Lamp position** — Choose **Lamp** under Light Source, then use **Position** beside Sun / Lamp (on the next line in narrow panels). **Ground** edits horizontal distance and lamp height above ground. **Eye** edits slant distance from the observer and altitude. In **Lamp Scene (3D)**, use **Position** under **Lamp & observer**. Both editors change the same lamp. Both editors share the current coordinate choice: switching in either updates both forms without changing the project, results or sampling.

  The shared choice lasts until you quit, including across tool close and reopen, source changes, New, Open and Revert. To set the next launch, choose **Lamp startup coordinates** in **Settings**. **Save as my defaults** keeps the current choice in place. Close or Escape discards unsaved changes. Missing or invalid defaults use **Ground**.

  All displayed heights, including crystal bounds, are **above ground**. The non-modal **Lamp Scene (3D)...** tool includes `Eye height (m)` (default 1.6), conical beam, independent lower/upper crystal heights, observer-centered range (0 = unlimited), and extinction in **/km** (JSON uses /m). Fresh GUI scenes start at **1 km⁻¹**, exported as **0.001 m⁻¹**, unless a personal default overrides it. An omitted extinction in an existing project or physical JSON still means no attenuation; explicit 0 and stored values are retained. Switching sources never resets the value. Editing horizontal distance keeps lamp height fixed, and editing lamp height keeps horizontal distance fixed. Moving the eye keeps the world lamp and crystal layer fixed, including a disabled retained boundary. In eye coordinates, changing altitude keeps slant distance fixed and vice versa. Negative heights and exact overhead/underfoot lamps remain representable. All lengths are **meters**; ground is a reference, not an occluder. Radius 0 remains a point lamp; eye distance must be strictly greater than radius. Inverse height bounds are errors, not automatically repaired. Tilt 0 points down and 180 up; local beam azimuth 0 points toward the observer and +90 toward world +y when the lamp is at azimuth 0. Beam clipping does not redistribute a fixed total flux.

  **Lamp Scene:** the button opens or focuses one resizable tool window; drag its title onto another display if desired. The left canvas and scrollable right form edit the same document as the main panel. The other coordinate pair and apparent diameter are read-only. Both forms use the Render-style `[slider] [input] label` rows and checkbox-before-label switches. Short labels distinguish `Dist. (m)` (ground) from `Eye d. (m)` (slant); full names remain in Settings/Summary and hover help. Radius readouts at rest and during track dragging use three significant digits without trailing zeros (for example 0, 0.00123, 0.0123, 0.0567, 0.15, 0.153). Other Lamp readouts normally show two decimals, with significant digits for tiny nonzero values. Hover/focus exposes round-trip precision; typing and saving never quantize the value. Derived coordinates, apparent diameter, beam/medium summaries and idle gesture hints use secondary text; geometry warnings remain prominent and separate from those summaries. The radius track uses a square-root scale over 0–1 m: its midpoint is about 0.25 m. Ground distance, Eye distance and crystal-to-eye Range share a **0–2000 m** offset-logarithmic track (`log(1+d)` with d in meters): fine travel over a few meters to tens of meters, then hundreds of meters and 1–2 km. The midpoint is about 43.73 m. Exact inputs retain 0.001 m, point-source 0 and legal values beyond the track, such as 3500 m. Range **0 = Unlimited** remains exact. Height tracks keep their near-distance linear ranges and accept negative heights by typing. Coordinate and view changes do not restart sampling.

  Drag the lamp to move it; the visible X/H dots and their shafts isolate horizontal distance or height. These handles stay visible between the lamp center and each endpoint. The observer illustration follows the actual eye and ground-origin projections, with feet on the ground plane; as its projected height shrinks it becomes a ground-connected line, then just the eye point. Top draws only the eye point. This physical anchor never follows an offset interaction dot. Separate named dots with leader lines distinguish overlapping objects, including an eye and layer bounds at exactly the same height; grab the desired dot, not the coincident plane. Shift-drag the lamp locks the dominant observable direction. Drag the eye, beam axis/half-angle, enabled layer bounds or finite range handles to edit those quantities. Hover gives the current value and available gesture; while dragging, the fixed footer shows the corresponding meters or beam angles instead of a tooltip covering the target. Esc restores the current press, not the whole document. Blank left-drag or middle-drag orbits with the same near-surface-following direction and UI-scaled sensitivity as Inspector Crystal and u-Sphere; right-drag, Shift-middle or Shift-left on blank space pans. The wheel zooms at the cursor; double-click blank space resets; F over the canvas fits. Side/Top are exact equal-scale orthographic views; Top omits height handles and beam-axis dragging there preserves tilt. Free **3D** uses the same **30-degree vertical perspective** as Entry Edit and Inspector Crystal: nearer objects appear larger. Orbiting from Side/Top enters perspective while preserving the starting orientation; Top uses a top-relative orbit pole so neither drag axis goes inert. Distance typing and track dragging keep the camera stationary. When no handle is hovered or dragged and lamp or eye leaves the canvas, the idle footer points to **Fit** (toolbar) or **F** over the canvas to reframe. Fit includes scene depth and the current canvas aspect, including a compact window. It frames the lamp, eye, layer-height anchors and finite range rather than the artificial perimeters of reference planes; those planes can extend past the canvas. Geometric handles follow projected mouse displacement at every distance; zoom near the desired object for fine work, pan to it, and Fit to return to the overview. Wheel zoom keeps the ray under the cursor anchored; pan moves the target-depth plane. Ground X, Lamp H, Eye H and crystal ground-height bounds remain visible above the canvas in every view, including Top and compact windows. The eye-to-lamp line shows their relative position, not a traced ray. At kilometre distances, real heights can project to less than a pixel at equal scale: use the numerical readouts and zoom near the lamp or eye for detail. Handle labels have leaders to their named dots, which in turn lead to the physical anchors. Side adds passive dimension lines when the projected length is legible; subpixel heights are never stretched. Near-camera clipping affects only the illustration: behind-camera objects cannot be picked, and clipped strokes never wrap across the camera plane. The RGB compass labels world X/Y/Z and prefers the bottom-right corner, moving to a free corner when dots or their anchors occupy it; Inspector retains its World X/Y/Z or Crystal x/y/c labels. Camera and grid changes do not change the render camera or restart simulation. Closing keeps edits and the session camera; Sun closes the tool; document replacement and Revert discard stale gestures.

  Beam presets are **Down 90**, **Street 70**, **Up 90** and **Spot 20** (Spot only changes width). **Aim at observer** tracks lamp/eye changes and disables conflicting fixed-direction controls; explicitly switching it off resets tilt and local azimuth to 0 (vertical down), keeping half angle and lamp position. Omni disables follow editing without clearing its stored choice; turning the beam back on restores that choice. Switching source, opening/closing the tool and loading a project do not count as cancelling follow. Projects retain that intent; physical JSON stores effective fixed angles. Ground, pole, schematic observer, cone truncation and faded/dashed portions are illustration only, never additional occluders. Unlimited bounds are labelled explicitly; the finite drawing is not a physical cutoff. The beam is a wire sketch of direction and half angle over a local length based on lamp/eye heights and lamp radius, independent of observer distance, layer bounds and Range. Its displayed length is labelled as **Beam sketch**, not reach. The axis and width handles use this same length. Solid wire segments are inside the crystal layer and observer-centered Range; dashed segments are outside either constraint. These classify only the drawn wire, not an illuminated volume, accepted ray path or brightness. Light can continue beyond the drawn end; ground alone never clips it.

  Hover a field's label, slider or exact input for its name, units and edit consequence; disabled controls show the reason instead. Presets and 3D/Side/Top/Fit/Grid expose action help. Nearby info icons explain coordinate, beam and medium concepts without covering every row in icons. **Range** limits only crystal-to-eye distance `b` (an eye-centered radius; 0 unlimited), independently of the height bounds. **Extinction** applies `exp(-κ(a+b)/1000)` over the total lamp-to-crystal `a` plus crystal-to-eye `b`, both in meters, with κ in /km; 0 means no attenuation. It is not another spatial cutoff.

  **Unlimited Lamp reach:** with Range and Extinction both 0 and a height side open, both editors show non-modal advice about potentially sparse, bright distant contributions. In **Lamp Scene**, try a physically appropriate **Range** (e.g. 100 m) or **Extinction** (e.g. 1 /km), or adjust the crystal bounds/beam. A strictly downward cone plus a lower bound, or upward cone plus an upper bound, already limits the illuminated region and suppresses this advice. A beam alone is not a distance limit, and two height bounds still permit horizontal reach. This is a conservative reminder, not a prediction of divergence or inevitable colored dots: crystal orientations and accepted paths matter. More rays may reduce sampling noise; changing bounds or extinction changes the physical scene and can alter halo brightness. Tiny positive attenuation can leave long paths relevant; no advisory is not a low-noise guarantee. Existing projects and imported JSON are never repaired by this advice, and **Run** remains available. Invalid layer order takes precedence. See the [street-lamp recipe](../user-manual/04-recipes.md#recipe-4--street-lamp-halo) for the meter/km conversion.

  **Coordinate example:** set eye height 1.6 m, lamp height 6 m, ground distance 20 m and crystal bounds 0–30 m. Eye mode reads about 20.4783 m and 12.4074°. Changing only ground distance to 10 m leaves the lamp at 6 m. `.lmc` retains eye height; old projects and imported physical JSON start at 1.6 m without changing their physical geometry. Simulation and JSON remain eye-relative: the initial 0–30 m layer exports as −1.6/28.4 m. The physical default remains altitude 12° at slant distance 20 m, not this example.

  The GUI fixes the lamp at azimuth 0. Importing a nonzero lamp azimuth rotates the camera and crystal world-azimuth centers by its negative, preserving their relative directions and the beam's local azimuth; a full-circle uniform azimuth law is unchanged. Panorama seams can move. Source-relative Look At targets, angular-distance rings and markers follow the **active** source (the existing Sun-named reference labels refer to the lamp while Lamp is active). The 22° ring is a measuring reference, not a promised lamp-halo position.

  **Current simulation limits:** Lamp uses the first scattering layer only and ignores continuation probabilities. **+ Layer**, every layer-delete button and every **Prob.** are disabled; later layers stay visible, dimmed and read-only (including card gestures and links). Hover these controls or a later layer's title for the limitation and the reminder to switch back to Sun. An Edit Entry targeting a later layer closes on switching to Lamp; first-layer crystal operations remain available. Existing cross-layer crystal/filter sharing is retained: editing a shared crystal through the first layer also updates its stored siblings. Switching Sun → Lamp → Sun, saving/reopening `.lmc`, and JSON export preserve all layers, links and probabilities. Structural checks still cover all layers; Lamp-specific orientation and filter compatibility checks cover only the participating first layer. The CLI can retain an inactive layer's direction filter, but GUI import refuses filters the editor cannot represent rather than silently deleting them. Orientation restrictions remain the engine's: azimuth must be continuous, and near overhead/underfoot zenith and roll must also be continuous. A narrow downward beam can physically remove the plate refraction path: start with Omni if the image is black. An equal-height point lamp has known sampling degeneracy; a dark image there is not proof of physically zero light. Unfiltered direct-through light can dominate or leak into the image; use an explicit raypath filter to isolate the halo. For Lamp Analyze discovery and read-only **Outline**, see the [user manual](../user-manual/06-raypath-analysis.md#3-lamp-outline-and-sampled-sky-preview); selection and availability rules live in the [interaction contract](analyze-interaction-contract.md#1-workspace-discover-and-select).
- **Simulation**: `Infinite rays` checkbox (let the simulator keep accumulating until you stop it), `Rays(M)` count in millions when bounded (0.1 to 100 000 M, i.e. 1e5 to 1e11 rays, on a logarithmic slider so both ends of the range are reachable by hand; the box beside it takes a typed value), and `Max hits` per ray within one crystal trace (1 – 64). The Settings modal's `sim.ray_allocation` — default `adaptive`, switchable to `proportional` — deals each crystal's rays by its measured per-ray energy variance instead of its population share (`scene.ray_allocation` in `configuration.md`): the expected image is unchanged, but noise is made more even across crystals, so a faint halo's edge no longer looks rougher than the rest. The same setting governs the raypath analysis window's own runs (`06-raypath-analysis.md`): a rare raypath on a low-proportion crystal gets a far less noisy row. The choice is saved in the `.lmc` and written to an exported config; a document saved before the setting existed opens on `adaptive`.

  **Use GPU** appears only when a Metal or CUDA backend is available and is disabled while simulating or draining Stop. Changing it rebuilds the backend and resets the accumulated image on the next configuration apply/Run; incompatible configurations fall back to CPU.

### View

- **Projection**: `Lens Type` chooses among 11 lens projections — Linear, Rectangular, Globe, Fisheye (Equidistant / Equal Area / Stereographic / Orthographic), and Dual Fisheye (Equidistant / Equal Area / Stereographic / Orthographic). The combo presents them grouped so orthographic variants sit next to their siblings. `FOV` is clamped per lens. Under `Visibility`, `Upper` / `Full` / `Lower` select the vertical sky range, while the separate `Front` checkbox clips to the camera-facing hemisphere; full-sky lenses disable both controls, and Globe disables `Front`. Under Globe a `Back fade` slider appears: it lets the far side of the sphere — light and grid alike — show through the near side with fog-like attenuation (0–2; 0 shows only the near side).
- **Pose**: `Elevation`, `Azimuth`, `Roll`. The dual-fisheye full-sky lenses disable them and use the canonical zero pose.
  The bottom row is `Reset` → `Look At` → `Lock`. The `Look At` combo points the camera at a named direction immediately: the six reference points the Overlay panel can draw (Zenith, Nadir, Sun, Subsun, Anthelion, Antisolar), and a **Horizon** series of four level bearings relative to the sun — `Toward sun`, `Sun +90°`, `Away from sun`, `Sun -90°` (elevation 0; the number is what the `Azimuth` slider will read, since the sun sits at azimuth 0). The choice writes only `Elevation` and `Azimuth`; `Roll` and `FOV` remain as framed. With `Lock` checked, the camera keeps following the selected direction as scene values such as Sun altitude change, without requiring Run. Editing `Elevation` or `Azimuth`, or left-dragging the preview to orbit it, turns Lock off and keeps that manual view; changing `Roll` (slider or right drag), `FOV`, or preview zoom does not. The selected target is retained after manual takeover so checking Lock again resumes it. Initially, `Look At` shows `None`: no target is assigned and Lock is disabled until you choose one. Choosing `None` clears the target and Lock without moving the camera. `Reset` also returns to None and resets FOV/Az/El/Roll for the current lens. New, successful Open, and Revert with a committed snapshot clear the target to None; cancelled or failed Open and Revert without a snapshot leave it alone. A different lens only turns Lock off and retains the target. Full-sky lenses disable both controls.

The lens choice changes the geometry of the projected image dramatically:

![quickstart.json at 5M rays: 180° equal-area fisheye and lens controls](../figs/gui_lens_projections_combined.jpg)

### Display

- **Rendering**: `Resolution` (512 / 1024 / 2048 / 4096; changing it re-runs the simulation), and `EV` (−8 to +16 stops of exposure offset).
- **EV Anchor**: `Relative` (factory default) adds manual EV to the automatic brightness anchor; `Absolute` anchors to emitted source energy and does not apply the auto offset, allowing scene comparisons at the same EV. Switching anchors changes display only, without a new simulation. The permanent readout below EV is `Relative | EV +a + auto +b = +c` or `Absolute | EV +a vs physical`, with signed two-decimal values. See [adaptive brightness](../rendering/adaptive-brightness.md) for the auto-anchor algorithm.
- **Mode**: `Screen` adds light to **Sky Color**; `Print` lays the halo down as ink on **Paper Color**, darkening where the halo is strongest. The panel shows the swatch used by the current mode and retains both colors when switching. The Screen eyedropper samples sky color from a visible background photo.
- **Background**: `Load Bg...`, `Clear`, the `Show` checkbox, and an `Alpha` slider for compositing the loaded background under the rendered halo. The section also hosts the `Aspect` combo, which lists every reachable preset-and-orientation pair in one menu — Free, 16:9, 16:9 Portrait, 3:2, 3:2 Portrait, 4:3, 4:3 Portrait, 1:1, 2:1, 2:1 Portrait, Match Background. `Match Background` is selectable even with no image loaded — it then behaves like `Free` until one is, which a hover on the item says — which is why the combo lives here. When the requested aspect cannot be honoured (window too small) a warning row reports the achieved versus requested ratio.

### Overlay

Use the swatch for colour, `Line` for the stroke and `Label` for its text. You can show either independently. `Style` opens opacity and full width (1.5–12 pixels, initially 3) for `Horizon`, `Grid` and each circle group. Opacity also applies to labels. Print uses ink rather than the chosen colour. `Lens Border` has opacity only.

To reuse a style, open **Settings**, search for `width_px` or `alpha`, check **Keep** for the desired rows and choose **Save as my defaults**. New documents use those values; opening an existing project uses its own settings. Closing without saving discards pending default changes, not edits to the current document.

`Lens Border` outlines the lens's own image circle — the edge of the region the projection is defined on. Outside it the preview is pure black and therefore indistinguishable from the background, which is the whole reason for the line: under a fisheye the valid area is usually a circle that does not fill the display, and a halo that does not span the whole sky leaves the user no way to see where the lens ends. It is off by default, draws no text label (empty `Label` cell) and has no fold, because it owns no field of its own: the circle is derived from the lens, the FOV and the viewport.

It applies to the seven fisheye-family lenses that have such a boundary — `fisheye_equal_area`, `fisheye_equidistant`, `fisheye_orthographic` and all four `dual_fisheye_*` variants — and draws nothing for `linear`, `fisheye_stereographic`, `rectangular` or `globe`. `linear` and `rectangular` have no bounded image circle at all; `globe` does have one (the sphere's silhouette) and is left out as a product call rather than for want of a boundary. Single-lens stereographic is excluded because its image always fills the display; the dual-fisheye variants are all included because their black region comes from a hard circular clip that applies regardless of the projection formula. When the FOV puts the boundary circle off screen, nothing is drawn — that is correct behaviour, not a missing line. The border is drawn independently of the `Visible` hemisphere setting: it is the lens's frame, so it stays a whole circle even where the sky it bounds is being hidden.

Expand **Angular Distance from...**. `Sun`, `Lens Center` (the optical axis), `Antisolar` (opposite the Sun), `Anthelion` (opposite azimuth, same altitude) and `Subsun` (reflected across the horizon) work independently. A centre need not be marked or in the frame.

- Expand a row and click an angle to edit it. Press Enter to confirm or Esc to cancel. The red **×** removes just that angle. Chips, labels and pick readouts show up to three decimal places, e.g. 21.995° and 22.005°. Editing opens the value at its stored precision.
- A preset is checked only for an exact match. If a custom angle is less than 0.01° away, clicking the preset leaves the list intact and shows a message. Edit or remove the conflicting angles first.
- In the sidebar or Settings, type one angle or paste degrees separated by spaces, tabs, line breaks, commas or semicolons, e.g. `9, 22.5, 46`. Click **Add** or press Enter. Each list holds 16 sorted angles from 0.1° through 180°. Angles less than 0.01° apart are treated as repeats (exactly 0.01° apart is allowed). Repeats are skipped; a conflicting replacement, malformed or over-capacity batch leaves the list unchanged. The input clears when at least one angle is added. Otherwise it stays available for correction.
- **Pick** turns on that group's line. Point at the preview to read the angle, then click to add it. Esc or right-click cancels the pick. Picking is unavailable in Settings.

Picking ignores points outside the lens or hidden by Visibility or Front. Camera dragging and scrolling are suspended during a pick; cancelling leaves the family’s Line enabled.

**Reference Points** controls the six markers separately. The `All` row toggles all lines or names; its `Style` sets their shared opacity and marker radius, not the circle stroke width.

### Channel B-R

The Settings field for this switch is **Show As**.

The **Normal | Channel B-R** switch in the top-right corner of the preview (dim until you hover it; greyed under Print mode, which has no separate red and blue to subtract) turns the preview into a colour diagnostic: every pixel shows the blue channel minus the red channel of the halo-only picture at the same exposure and view, **without the sky colour** (the displayed sRGB values, after gamma — the same subtraction you would do in an image editor's channel calculator), as grey. Mid grey means no difference; lighter than mid grey is bluer, darker is redder. Pure-blue halo reads white, pure-red halo reads black, and any neutral pixel — including empty sky and everything outside the lens circle — reads mid grey. Switch back to **Normal** to get the ordinary picture; nothing is re-simulated either way.

Three things to know before reading the numbers:

- **The value moves with EV.** B and R are the exposed, displayed channels, so raising the exposure makes the same halo read further from mid grey.
- **Clipping flattens it.** Once red or blue reaches full brightness it stops growing, so the difference is compressed in the brightest parts of the image.
- **So compare places at the same EV** — two readings taken at different exposures are not comparable.

Overlays (grid, circles, markers, labels, lens border) are drawn on top in their own colours. The background photo and the Colored raypath composite are hidden while the diagnostic is on (your settings for them are kept), and under **Mode ▶ Print** the option is greyed out: print has no separate red and blue to subtract. Screenshot exports what the screen shows by default, and its options window can also export the other display mode for just that one picture; an exported config carries `"display_mode": "channel_br"`, so the CLI renders the same grey image.

## Render Preview

The central area shows the live, lens-projected halo image. While idle the area shows a disabled `Render Preview` placeholder; once a simulation starts producing rays, the texture updates each frame. Overlay labels for horizon / grid / sun circles / compass are rendered on top of the texture, projected to match the active lens.

The preview is also the camera's pointing surface. Dragging with the **left** button orbits the view (azimuth / elevation); dragging with the **right** button rolls it — the picture turns with the cursor around the centre of the preview, by exactly the angle the cursor sweeps, and a small dead zone around the centre keeps a resting cursor from spinning the view. Roll wraps around at ±180°, like the slider's domain. Holding `Alt` hands the drag and the wheel to the background photo (pan / zoom); `Alt` + right drag does nothing, because the photo has no rotate. Under full-sky lenses neither drag acts on the camera (a whole-sky projection has no pose to turn); under Globe a right drag is refused, the same way its `Roll` slider is: nothing is written, the stored roll keeps its value, and the view stays 0 until a lens that uses roll is selected.

![Current Render Preview: examples/sun-dogs.json, 1M rays](../figs/gui_screenshot_example_04.jpg)

For Analyze's main picture, Inspector, Outline and Sun Entry/Exit Grazing, see [User Manual — Raypath Analysis](../user-manual/06-raypath-analysis.md); the [interaction contract](analyze-interaction-contract.md) defines gesture priority and availability.

## Popup Editor

Click a crystal card to open one non-modal **Edit Entry** window holding Crystal, Axis, and Filter plus a live crystal preview. Valid edits apply immediately; the halo preview remains interactive. Finish with the title-bar close button: closing keeps applied edits, and there is no bottom action row.

The header holds sharing controls, the participation toggle and Weight; these entry-private values are not shared by Link. Its right-aligned layout selector chooses between two shapes, and the choice is saved with the document:

- **Compact** — the preview on top, with Crystal / Axis / Filter below it behind a tab bar; click a tab to change sections. This is the default, narrower shape.
- **Expanded** — the preview and Crystal in a left column, Axis over Filter in a right column, no tab bar. All three sections are visible at once in a wider window.

**Settings → Application preferences → Entry Edit startup style** chooses Wireframe / Hidden Line / X-Ray / Shaded for the next application start; **Save as my defaults** persists it and **Factory preview style** restores the factory choice on Save. The editor's own style selector changes only the current session; neither selector changes how edits apply.

In both layouts the width is fixed and the height can be dragged shorter or taller; the editing area scrolls when needed. The window's height is bounded by the monitor's work area.

A document saved by an older version that used the earlier side-by-side tab layout opens as **Expanded**, its closest successor; that layout no longer exists.

Edit Entry is an independent OS tool window; drag its title bar to move it beside the preview or onto another display.

![Popup Editor — Crystal, Axis, Filter](../figs/gui_edit_modal_combined.jpg)

### Crystal Tab

Geometry of the crystal:

- **Name**: an optional crystal name shown on its card and color-class references; an unnamed crystal uses its pool id, and duplicate names remain distinguishable by that id.
- **Type**: `Prism` (hexagonal prism) or `Pyramid` (hexagonal pyramid with truncated upper / lower wedges).
- **Shape parameters**: **Height** (JSON `height`) for prisms; **Prism H**, **Upper H**, **Lower H** (`prism_h`, `upper_h`, `lower_h`), and **Upper A** / **Lower A** (`upper_wedge_angle` / `lower_wedge_angle`) for pyramids (the defaults map to Miller indices `{1, 0, -1, 1}`). That four-index label `{h, k, i, l}` and the three integers a config file's `upper_indices` / `lower_indices` carry are the same face written two ways: the third of the four is derived, `i = -(h + k)`, so a JSON document holds only `(h, k, l)` and rejects a four-element array. The rules, and what the wedge angle is measured from, are in [configuration.md](../configuration.md#11-reading-the-miller-index-fallback-warning).
- **Face Distance**: six values, one for each prism face, allowing irregular hexagonal cross-sections.
- **Tab order**: in the shape-parameter table and the Face Distance table, `Tab` / `Shift+Tab` move between the input boxes by column — down every Value box (both tables), then down every Spread box whose row has Rand on — wrapping from the last back to the first. Click into any box to start; the sliders, Sync cells and Rand checkboxes are not stops.

### Axis Tab

Three sections top to bottom: the Label row switches between named orientations, the three distribution rows shape the current one, and the Reset row pulls the current label's parameters back.

- **Label**: six chips (`Column` / `Plate` / `Parry` / `Lowitz` / `Random` / `Custom`). The highlighted one is the crystal's axis label — a name you choose, stored with the document. Clicking a chip switches to it in one gesture: the parameters the crystal currently holds are remembered under the label you are leaving, then the target label's remembered parameters load — or the preset's definition when nothing is remembered yet — and the preview turns to that label's typical view, the same view the entry card's thumbnail flips to. So `Column → Plate → Column` brings back exactly what you had tuned, per crystal, for the session. Pressing the already-highlighted chip does nothing; pulling the current label's definition back is the Reset row's job. A `Custom` chip with nothing remembered renames only (Custom is a range, not a definition) — and still turns the preview, onto the Custom view of the parameters as they stand. If the current parameters have drifted outside the label's usual range, a warning mark appears on the preview's summary line between the label and the details; hover it for a three-line explanation ending in what the parameters read as right now.

Three independent angular distributions controlling crystal orientation: `zenith`, `azimuth`, `roll`. Each distribution has:

- Distribution type: `Gauss`, `Uniform`, `Zigzag`, `Laplacian`, or the legacy `Gauss (legacy)`.
- **Mean** is the centre angle. The spread label follows the type: **Std** (standard deviation) for Gauss / Gauss (legacy), **Range** (full range) for Uniform, **Amplitude** for Zigzag, and **Scale** for Laplacian.

- **Reset All**: the tab's tail row — one fixed-width button, the same family as the Crystal tab's `Reset All` and the Filter tab's `Remove Filter`. It reloads the current label's definition into the three distributions above, your retuned values from the preset library where you saved any. Nothing else moves: the label stays, the remembered parameters stay, and the preview's view does not move. It is disabled under `Custom`, which has no definition to reset to.

Retuning the distributions never renames the label, and the label survives saving and reopening the document (stored in the `.lmc`). Files saved before labels existed get theirs derived once from the parameters on load. The chip memory itself is session-only interaction state — it is not saved into the document; making a retune permanent is the preset library's job.

### Filter Tab

Ray-path filtering for the crystal. The tab has two parts:

1. **Shared controls** (apply to the whole filter): an **Action** radio, plus the **`P` / `B` / `D`** symmetry checkboxes — `P` prism-face reflection, `B` basal-face reflection, `D` a further symmetry that is only offered when the crystal's axis configuration makes it applicable.
2. **A sum-of-products (SoP) row editor** where you type the predicate. A one-line summary of the resulting filter is shown on the corresponding crystal card.

#### Filter input mini-DSL

The predicate is a **sum-of-products**: an OR of rows, each row an AND of factors.

- **Each row is one OR term.** Enter and **+ Add OR row** create empty slots. Blank or whitespace-only slots have no switch, do not count toward **All**, and start checked when filled. A ray matches when any active row matches. Uncheck a row to set aside its entire expression, including `&` factors and `;` alternatives. You can edit the dimmed text without turning the row back on. **×** deletes the row.
- **All** shows a filled square for a mixed selection. Click once to enable all rows, then again to turn them all off. **Filter In/Out** and **P/B/D** apply to the whole list.
- **Alt+click** a checkbox to solo that row, even if it was off. Alt+click a different row to switch, then Alt+click the current solo row to restore the previous combination. Checkmarks show the current selection. A normal click during Solo edits that selection and ends Solo.
- **No active filter** means no checked row supplies a valid rule. Both In and Out then pass rays without filtering. The preview, clause limit, card summary, Colors import and CLI Config JSON use only active rules. Changing an active rule updates a running simulation automatically. After a completed run, **Modified** waits for **Run**. You can save edits to inactive candidates without rerunning or invalidating Analyze.
- **Save .lmc** keeps valid rows in order, their switches, Solo and links. Linked entries share edits. Duplicate creates an independent copy. Analyze **Exclude** keeps inactive Out candidates and adds an active exclusion when needed. It ends Solo on an Out filter it extends. An In filter blocks Exclude even when fully off, protecting its candidates.
- If you save while the Solo row is incomplete or invalid, the draft is omitted. Reopening starts with **No active filter**. Click **Restore selection** in the Filter tab to re-enable just the surviving rows that were checked before Solo. If none were checked, there is nothing to restore. Changing checkboxes directly starts a new selection. Older v10 builds open these rows safely switched off but cannot restore the combination; re-saving there loses it.
- Automatic simulation updates do not save your choices. The `*` and save prompt compare valid candidates with the last successful save or open. Returning to those values clears the Filter reminder, not other pending changes. **Revert** still restores the last run, which can differ from the file.
- **Within a row, `&` is AND.** `3-5 & entry:2` matches rays that satisfy both factors.
- **A blank row states nothing, so it is dropped.** It is not a wildcard: a row that matched every ray would widen the whole OR to everything (making your other rows moot), or — under **Exclude** — hide every ray and render a black frame. A filter whose rows are *all* blank is simply no filter, the same as leaving the crystal's filter unset. This holds whether the blank row was typed here or came from a `.lmc` file, so loading a config with an empty row applies the rows that say something and ignores the one that does not.

A factor is either a **raypath** or an **entry-exit** token:

| Factor | Syntax | Meaning |
|--------|--------|---------|
| Raypath | `3-5`, `1-3` | a face path |
| Raypath OR-alternatives | `1-3;3-5` | `;` = OR between raypaths; **distributes over `&`** (see below) |
| Entry face(s) | `entry:2`, `entry:1,2` | enter through face 2 (comma = face 1 **or** 2) |
| Exit face(s) | `exit:4` | exit through face 4 |
| Length (exact) | `len:3` | ray length **is exactly** 3 |
| Length (at most) | `len:<=5` | ray length **≤** 5 |
| Length (range) | `len:2-3` | ray length in **[2, 3]** |

**`,` is not a raypath connector.** Only `-` joins faces on the same path, and `;` separates alternate paths; a raypath token containing `,` (e.g. `3-5,1-2`) is rejected, with a message naming both. It used to be accepted as a second spelling of `-`, which meant `3-5,1-2` — typed to mean *two* paths — silently became the single four-face path `3-5-1-2` and rendered almost nothing. The `entry:1,2` comma in the table above is different, deliberate syntax: an OR-list on one entry/exit token, not a raypath. A `.lmc` written before this was enforced still loads — the `,` in its raypath tokens is rewritten to `-` on load, keeping the path it had, and the file is normalized the next time you save.

`entry:` / `exit:` / `len:` tokens in the **same row** merge into a single entry-exit factor (so `entry:2 & exit:4 & len:<=5` is one entry-exit predicate, not three). Repeating a token in one row is an error — use the comma list for multiple faces (`entry:2,3`, not `entry:2 & entry:3`).

**Examples**

| Intent | Type |
|--------|------|
| enter face 2 **and** exit face 4 **and** length ≤ 5 | `entry:2 & exit:4 & len:<=5` |
| raypath `1-3` **or** raypath `3-5` | `1-3;3-5` (one row) or two rows `1-3` / `3-5` |
| (`1-3` or `3-5`) **and** enter face 2 | `1-3;3-5 & entry:2` → `(1-3 & entry:2) OR (3-5 & entry:2)` |

`;` (and the `entry:1,2` comma list) is display sugar only — it fans out to separate OR terms when the filter is applied, so the underlying model stays a plain sum-of-products. A **live preview** below the rows shows the expanded predicate as you type, and the **ⓘ icon** next to the hint lists the full token syntax.

**A hand-written config can still ask for a wildcard.** The dropped-blank-row rule above is about a row that carries no predicate at all. A core config file (the CLI format, or one this GUI exported) can ask for a filter that admits every ray by writing `{"type": "none"}`, or by leaving the `type` key off the filter entirely; both are kept as a match-all row and can sit beside real alternatives in a composition. The two are different things arriving by different routes: an empty editor row is an unfinished thought, a `none` filter is a request.

**One shape is refused instead: `{"type": "raypath", "raypath": []}`.** An empty face list is not a wildcard — the simulator compares each ray's recorded path against the listed one, an empty list has nothing any ray can equal, and the filter therefore matches **no ray at all**. Under **Include** that renders a black frame. The editor has no row that says "no ray", and its nearest row (an empty one) says the opposite, so a filter of this shape is dropped on import with a warning naming it, rather than shown as something it is not. Any entry that referenced it opens with no filter; re-save the document and the filter is gone from it. Write the ray paths you want, or `{"type": "none"}` if you meant every ray.

#### Path actions and automatic chips

For a valid row with one literal path, the compact **⋯** button beside delete offers two separate actions:

- **Expand equivalent paths...** opens **Equivalent raypaths**: the outgoing halo position/shape is identical at every crystal orientation, but energy and visibility may differ. **Reorder commuting reflections** starts on: reorder perpendicular or parallel internal reflections, such as basal faces 1/2 across prism faces 3–8. **Swap parallel opposite faces** starts off: replace internal reflections with parallel opposite faces, such as `1 <-> 2` or `3 <-> 6`. This is distinct from P/B/D crystal symmetry and path reversal. Already-present paths are disabled. Variants marked **Covered by P/B/D** start unchecked because the current filter already covers them; you may explicitly opt in. Insert preserves the other AND factors verbatim. More than 64 variants, a row-cap overflow, or a selected row exceeding the text capacity disables insertion rather than inserting a partial list.
- **Insert reversed path** is a quick-input shortcut, **not** an equivalent path. It inserts the reversed token immediately below its source, preserving the other factors. Reversing entry and exit faces generally produces a different halo on oriented crystals. The action is disabled for palindromes, existing reversed paths, a full row list, or unequal endpoints combined with `entry:`/`exit:` factors.

Two or more operator-equivalent single-path rows with identical canonical non-path AND factors become a collapsed **`enabled/total equiv · path`** cluster. The header checkbox toggles the cluster and shows mixed selections. Open the header to toggle or Alt+click individual chips. Each chip’s **×** deletes only that OR row. The header's **⋯** menu reopens expansion to add back removed variants. At one remaining member the cluster becomes an editable row again. Invalid, non-path and multi-segment rows stay ordinary inputs.

A focused input stays in place while you type. On Enter or blur, a matching path joins its cluster, opens it and briefly highlights the joined chip. Enter still creates a blank row below, Esc undoes the edit/blank-row creation, and Tab navigates normally. Clusters are derived from the current crystal and predicates, not stored groups: reopening or reloading reconstructs them collapsed, and folding never modifies the document or restarts simulation. Rows in older projects, including v7 grouped rows, default to checked.

For the filter architecture behind this editor (physical gate semantics, the `ComplexFilterParam` sum-of-products, the 1:1 crystal binding), see [`filter-architecture.md`](../raypath/filter-architecture.md).

## Status Bar

From left to right:

- **Simulation state**: `MC ready` (good/green), `MC simulating...` (accent), `MC stopping...` (dimmed), `MC done` (neutral), `MC modified` (warning).
- **Background activity**: `| Background...` is appended after the MC simulation state while discovery runs, path queries or MC sampling are active. Hover it to see the separate task states.
- **Rays accumulated** (when non-zero): scaled to `x10^3 / x10^6 / x10^9`.
- **Sampling density** (when the ray count is non-zero): `shape … · orient …` reports shape and orientation draw frequencies; hover for raw counts and explanations.
- **Resolution / lens / FOV**: e.g. `1024x512 Fisheye Equal Area FOV:180`.
- **File name** with `*` indicator when the project has unsaved changes.
- **Log toggle** (right-aligned): an arrow icon + **Log** opens / closes the log panel along the bottom of the window.

## File Operations

### Keyboard Shortcuts

| Shortcut | Action |
|----------|--------|
| Ctrl+S | Save project |
| Ctrl+Shift+S | Save Copy (as a new file) |
| `[` | Toggle left panel collapse |
| `]` | Toggle right panel collapse |

Run, Stop, Continue, New, and Open are not bound to keys — use the Top Bar buttons. Export operations (Screenshot, Dual Fisheye Equal Area, Equirectangular, Config JSON) are reachable through the Save menu popup.

### Diagnostics Report

**Save → Export Diagnostics...** writes one self-contained JSON file describing the machine, the
current document and every preview-texture upload this session attempted — the file to send when
reporting a display problem, instead of collecting screenshots or copying logs. The report has
three parts that answer different questions:

- **The environment at export time** — OS, CPU model, total physical memory, the app version and
  the engine's ISA level, and the OpenGL context's own identity (vendor, renderer, GL version,
  `GL_MAX_TEXTURE_SIZE`). These GL strings describe the *display adapter* the export ran on; they
  do not identify the device the simulation ran on. The simulation route is reported separately
  (requested and actually-running backend, plus whether the GPU backend fell back to the CPU
  mid-run).
- **The current document** — an anonymous document number (never a file name), where its picture
  came from (a live run vs. a reopened file), the committed run epoch, what is on screen, and the
  current resolution / lens / FOV / ray settings.
- **The upload history** — this session's first texture-upload failure (kept even if later
  uploads succeeded), the most recent failure, and the most recent attempt of any outcome. Each
  carries its own document number, so a failure from a document you have since closed is reported
  as exactly that — history, not the current document's. Each records what was requested (source
  size, PBO bytes), what stages the upload reached, whether a GL error was *checked and clean*,
  *reported* (with the driver's code), or *not checked at all*, and what the texture measured out
  as afterwards — measured, not copied from the request.

Two rules about honesty and privacy:

- A field the app could not obtain is reported as absent with the reason, never as zero, an empty
  string or a guess. A report that shows a value is a value the app actually read.
- The default report contains **no file paths, no file names and no image data**. The one
  exception is the raw log, attached only when you tick **Include raw log** in the export popup —
  the choice resets every time, and the log can contain paths and similar text from your session.
  If you were asked to send a diagnostics file, sending the default report is safe; only attach
  the log if you have read it or were asked to.

The export itself changes nothing: no dirty flag, no run state, no texture. Overwriting an
existing file asks first, and cancelling the save dialog writes nothing. Once the file has been
written, a notice names its location.

### Project File Format (`.lmc`)

Run refreshes the simulation, not the saved project. New, Open and Quit check for unsaved edits,
including display-only color changes. Cancelling or failing a requested save keeps the project open.

Lumice reads **v1–v11** and saves the oldest format that preserves the project:

- **v8** for ordinary projects.
- **v9** is reserved for [exclusive Colors](colors-design.md), including an empty rule list.
- **v10** for disabled filter rows or Solo, including projects that also use exclusive Colors.
- **v11** for legacy multi-match classes, with or without filter switches: `legacy_colors` retains their rules and Blend
  without converting them into exclusive assignments.

Older readers reject unsupported versions rather than silently enabling candidates or dropping
color rules and population IDs. Removing a referenced entry or layer without updating the rules
blocks saving before the destination is opened. All four formats retain Sun and Lamp editing
buffers, including inactive beam/bound values and custom spectra. Pre-v8 readers reject v8 rather
than opening a Lamp project as Sun.
The v6 float16 texture representation is unchanged. Optional per-entry `crystal_link` / `filter_link`
keys preserve shared pool identity across layers while retaining inline values; conflicting definitions
of one link are rejected. Old inline files without link keys keep their entries independent.


- **Configuration**: all crystal, scene, render, and filter settings as semantic JSON
- **Preview texture**: optionally, the most recent render result. From format v5 this is the
  render's **unexposed linear XYZ energy** (the same data the live preview uploads), behind a
  small header that also carries the frame's exposure measurements. A reopened document
  therefore renders through the same shader path as a live run — the EV slider, the exposure
  mode, the background and print mode all keep working on it, and there is no exposure-time
  clipping baked into the pixels. From format v6 the energy is stored as **float16 with one
  global scale** (zlib-deflated), and the live preview's own GPU texture is the same float16 —
  quantized by the same function before upload — so the file still holds exactly the pixels the
  screen was sampling, at half the bytes. v5 files (float32) open unchanged and are written back
  as the current format on the next save. Files written by v4 and earlier embed an 8-bit PNG instead (exposure
  baked in) and still open, but keep their baked exposure until the next run.


**Cached-preview capabilities:** a pre-v4 composited PNG has sky colour and exposure baked in;
it remains viewable, but Channel B−R cannot accurately remove the sky. A v4 halo-only PNG supports
sky-free B−R, but still has baked exposure and lacks the original XYZ needed for full EV/Print
operation. XYZ caches (normally v5+) support all of these display operations. Loading reports the
actual decoded cache capability, not just the file version; a file without a texture is silent.
For either old PNG cache, **Run, then Save** regenerates and stores current data. Saving or Save Copy
alone cannot recover lost data. Configuration-loss notices have their own remedies; Run does not
restore a dropped filter or an unsupported distribution.

The format uses a 44-byte header with magic number `LMC\0`, version field, flag bits (whether a texture is present, and which encoding it uses), and offset / size pointers to the JSON and texture payloads. Values are stored as human-readable semantic types (e.g. `"prism"` instead of enum indices) for forward compatibility. The texture section's own 32-byte header has no spare bytes left as of v6 (its last field became the float16 scale); adding a field there means growing the header and bumping the format version together.

A project file with a texture is still larger than the old PNG bake, but half of what v5 was.
Measured on three real scenes at the default 1024 simulation resolution (a 2048×1024 source
texture), saved from the GUI:

| Scene | Non-zero texels | v5 (float32) | v6 (float16) |
|---|---|---|---|
| 3568/31568 raypath halos, 5 M rays | 9% | 2.5 MB | 1.4 MB |
| 98°/120°/144° halos, 100 M rays | 65% | 17.1 MB | 8.5 MB |
| Lens flare (5-line spectrum), 20 M rays | 79% | 20.6 MB | 9.9 MB |

The old PNG bake was 0.2–5 MB; the texture is the all-sky source at 2048×1024, so the size depends
on how much of the sky the scene lights, not on the lens or the view. Halving the bit width is
also the last lever there is: Monte-Carlo noise is spatially white, so the compressor only ever
recovers the black texels.

Untick "Include Texture in .lmc" in the Save menu if the file size matters more than the embedded preview.

### Unsaved Changes

When the project has unsaved changes (`*` indicator in the status bar), the application warns before:

- creating a new project
- opening another project
- closing the application

The warning popup offers `Save`, `Don't Save`, and `Cancel`.

Saving while the status is `MC modified` raises a separate **Save Modified Config** prompt because the on-screen picture still reflects the previous simulation config. **Run first** starts a fresh render and cancels the pending save; **Save anyway** writes the current config together with the stale preview only after this explicit confirmation and leaves the `MC modified` cue intact; **Cancel** does neither.

## Simulation Workflow

1. **Configure**: set up scattering layers and crystal cards in the left panel, then scene / view / display / overlay in the right panel.
2. **Run**: click `Run` in the Top Bar. The current configuration is submitted to the simulation core and accumulation starts from zero.
3. **Edit while running**: parameter controls remain available. Simulation-affecting edits are live-committed at most once per 70 ms; view/display edits update the current frame without discarding accumulated rays.
4. **Monitor**: the Status Bar reports lifecycle and accumulated ray count; the Render Preview updates continuously.
5. **Finish or Stop**: a bounded run ends at `MC done`. `Stop` first shows `MC stopping...` while the backend drains, then preserves the partial accumulation as `MC done`.
6. **Continue**: after a completed or stopped render, use `Continue` to add the current ray budget to the same accumulation. If simulation-affecting configuration changed, use `Run` to start over instead.
7. **Revert**: after a finished render, a simulation-affecting edit changes the status to `MC modified`; `Revert` restores the configuration that produced the picture while keeping view/display choices that are not part of the simulation baseline.

The status bar derives `MC ready` / `MC simulating...` / `MC stopping...` / `MC done` / `MC modified` from the current run intent, backend lifecycle, committed generation, and whether the document differs from that generation. The Top Bar gates each action from the same lifecycle facts.

## Related Documentation

- [Configuration Guide](../configuration.md) — detailed configuration reference (JSON format)
- [Architecture Document](../architecture.md) — system architecture and GUI module design
- [Developer Guide](../developer-guide.md) — GUI testing and development
- [User Manual — GUI Quickstart](../user-manual/02-gui-quickstart.md) — step-by-step tour for first-time users
- [User Manual — Raypath Analysis](../user-manual/06-raypath-analysis.md) — which raypaths make a halo, and how to exclude one
- [Configuration Summary](#configuration-summary) — one page of the configuration, for sharing a screenshot

<a id="configuration-summary"></a>
## Configuration Summary

The Summary window lays the current configuration out on one page — the crystals, their shapes and orientations, the light source, its spectrum, the lens and view, the exposure — for a screenshot that someone else can read at a glance, without opening the app or a file. It shows the configuration only: the rendered picture is exported separately (Save → `Screenshot...`), and the page is not meant to be re-imported — for that, share the `.lmc` or the exported config JSON.

### 1. Where it is

Click the **Summary** button (document icon) in the Top Bar, next to **Colors**. It opens an independent, non-modal "Summary" window beside the preview; click the button again, or the window's ×, to close it. Opening a different document — New, Open (including JSON import), or Revert — closes it too, since the page describes one document.

The window is a fixed 1200 px wide and laid out in two columns — the settings groups on the left, the layers and their entries on the right — so that a typical document fits on one 1280 × 900 screen without scrolling; its height follows the content up to that budget, and only a very long document scrolls past it. It is read-only: nothing on it edits anything.

### 2. What is on the page

From the top:

- **Version** — the Lumice build that produced this picture. Two summaries that disagree are easiest to compare when both say which version drew them.
- **Sun** — Altitude, Diameter, Spectrum (or the custom spectrum's table). For a lamp document this is **Lamp (meters; heights above ground)** instead: altitude, eye distance, eye height, radius, beam and crystal-height-bound switches and their enabled fields, range, extinction (/km), and spectrum. Inactive-source and disabled fields are omitted.
- **Simulation** — Rays(M) (in millions, as the slider shows it), Max hits, Infinite rays.
- **Render** — Lens Type, FOV, the camera's Elevation / Azimuth / Roll, Visible and Front, Resolution, EV and EV Anchor, Mode (screen / print), Show As (normal / channel_br, while Mode is Screen), Back fade, Ray color, and both Sky Color and Paper Color. Screen uses Sky Color; Print uses Paper Color. Back fade is listed even outside Globe, where it has no effect; Ray color has no GUI tint control.
- **Use lamp** — a boolean source selector: `false` for Sun, `true` for Lamp (the main panel uses **Sun | Lamp** buttons).
- **Settings** — the few settings that have no control on the main panels and are edited only in the Settings panel (today: ray allocation). They are set apart so that, reading the page beside the app, you know where to look for them.
- **Layer N** — a heading with the layer's multi-scatter probability and its entry count, then two tables, one entry per row, both numbered by the entry's position in the layer (`#`) so a row in one can be paired with its row in the other:
  - **Crystals** — `#`, **Enabled** and **Weight** (the card's toggle and proportion); **Crystal**, the zero-based pool number (distinct from the one-based entry `#`), the name you gave it and the type, spelled exactly as the crystal card and the Colors window spell it; **Zenith / Azimuth / Roll**, the three orientation distributions in full, the zenith led by the crystal's axis label (`Plate · G 0(1)`: Column / Plate / Parry / Lowitz / Random / Custom — the label the crystal carries, not a re-classification of its parameters), so a retuned preset (a Column at std 5 rather than 1) is visible; a label whose parameters have drifted outside its usual range carries an **!** badge beside the zenith, with the details on hover; and **Filter** as the card summarises it (`3-5-1 In PBD`, or `None`), followed by the filter's name — a multi-row filter shows its first row and `(+N more)`, as on the card; the Filter Editor is where the rows are read in full.
  - **Shape** — `#`, then the columns of the editor's Crystal tab: Height for a prism, Prism H / Upper H / Lower H / Upper A / Lower A for a pyramid, then Face 3–8. The columns cover both types, and a column that does not apply to a row is simply empty.

  Under the tables, a one-line legend spells out the distribution letters.

**Distribution notation.** Wherever a value is drawn from a distribution — the three axis angles, and any shape scalar you randomized — the cell reads `letter centre(spread)`: the letter names the distribution (`G` Gauss, `U` Uniform, `Z` Zigzag, `L` Laplacian, `G*` Gauss (legacy)), and the two numbers are exactly the two on the panel's own controls — the mean and the Std / Range / Amplitude / Scale box of an axis, the centre and spread of a shape scalar — with no conversion: `U 0.900(0.100)` is a uniform whose Range box says 0.100, i.e. the interval [0.85, 0.95], not ±0.100. Two shortcuts: a shape scalar that is not randomized is just its number (`1.000`), and a full-circle uniform axis — mean 0, range 360, the Random preset's azimuth and roll — is folded to the bare `U`. A synced shape scalar carries `· sync N` after its value.

Most labels match the panels — `Rays(M)`, `EV Anchor`, `Sky Color`. `Visible` corresponds to the View panel's three radio buttons under *Visibility*; `Use lamp`, `Ray color` and `Back fade` have the differences noted above. Fields disabled for the current configuration are omitted: full-sky lenses omit FOV / Elevation / Azimuth / Roll / Visible / Front, and Infinite rays omits Rays(M). Both Sky Color and Paper Color remain listed in either Mode.

The values are what the panels show, not what the simulator is asked for internally: a `linear` lens reads `linear` even though the preview always simulates a full-sky texture and reprojects it on the screen. Settings that describe your view of the app rather than the scene — overlay lines and their colours, the background photo and its path, panel layout, log levels, which windows are open — are not on the page, so the screenshot omits those local preferences.

Value spelling is the document's own: `fisheye_equal_area`, `relative`, `full` — the same words a `.lmc` file and the Settings panel's read-only column use.

### 3. Taking the picture

There is no image export button; use the operating system's screenshot tool and select the window — ⌘⇧4 then space-click the window on macOS, Win+Shift+S on Windows, or your desktop environment's equivalent on Linux. A document of a few layers fits the window with room to spare; if one is long enough for the page to scroll, take two screenshots or shrink the document first — the page prints every layer and entry, however many there are.

For the page as text rather than as a picture, **Copy as text** on the next line below the version, aligned left, puts it on the clipboard: the version line, then each group as its title and one `label<TAB>value` line per field, then each layer as its heading and its two tables with tab-separated cells, header row first, and the distribution legend last. It is the same page model the window draws, so a row on screen is a line on the clipboard.

### 4. See also

- The exported config JSON, which describes the same picture in a form the CLI can render → Top Bar **Save** → `Config JSON...` ([gui-guide.md](gui-guide.md))
- Save your current settings as personal defaults → the **Settings** panel, which lists the same settings rows with their factory values ([gui-guide.md](gui-guide.md))
