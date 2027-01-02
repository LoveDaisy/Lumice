[中文版](06-raypath-analysis_zh.md)

# Raypath Analysis and Path Inspector

A halo picture tells you where light arrives. **Analyze** helps answer which crystal paths made a feature, and **Path Inspector** lets you explore one path. For a distant **Sun**, inspect sky curves and crystal orientations. For a nearby **Lamp**, also ask where the contributing crystals lie in space and inspect an actual sampled ray.

Start with [Understanding Parameters](03-understanding-parameters.md) for orientation and face numbers. For a hexagonal prism, `3-5` means enter side face 3 and leave side face 5; `(3-5) -> (3-5)` means two successive crystals. Shape and orientation determine which paths can contribute.

<a id="discover-contributing-paths"></a>

## 1. Discover paths: Whole sky or Point

1. Open a scene, for example [`sun-dogs.json`](../../examples/sun-dogs.json) or [`street_lamp_halo.json`](../../examples/street_lamp_halo.json). Press **Run** to obtain a reference picture. Analyze can also run without a rendered picture.
2. Switch **Render → Analyze** in the top bar. Scene controls are on the left, the sky picture in the middle, and **AnalysisList** on the right. Switching workspaces does not start a simulation.
3. Choose **Whole sky** for an overview of contributing paths, or **Point** to investigate a small sky cone. In Point mode, drag the marker or **Alt/Option-click** the picture to place its centre. Set the radius and ray budget in **Options**. Ordinary drag rotates the view; the wheel changes its field of view where supported.
4. Press **Run Analyze**. This is a separate Monte Carlo discovery run: it samples rays to build a table, while retaining the Render picture. **Stop** keeps the partial table when the run has drained. Wait for **Discovery completed (list only)** before treating the requested budget as complete.
5. Click a row to preview that path. Double-click it, or choose **Inspect Path**, to open the Inspector. A single-crystal path supports detailed inspection; a multiple-scattering chain remains useful in the table but has no single-crystal Inspector.

![Sun path discovery and Inspector for horizontal plates](../figs/analyze-sun.jpg)

**Read the table in context.** E % is the recorded energy share in the captured sky region; Cum. % is its cumulative share. P/B/D combines physically equivalent paths. The **+/-** column is a counting estimate, not a confidence interval for weighted light energy. **other (not recorded)** indicates energy whose paths were not retained in the bounded record. More rays can reveal rare paths; no recorded path does not prove that no light exists.

Search by face sequence or crystal label. Typing only filters the visible rows; **Enter** selects the first match. Shares keep their original denominator. Clear search to restore the full table. **Export CSV** exports the captured table, including its provenance, rather than only the search matches. **Exclude** changes an eligible entry's filter in the shared scene; inspect its availability hint, then Run again to see the changed image.

## 2. Sun: connect a sky feature to a crystal path

For a simple first investigation, open `sun-dogs.json`, Run, discover Whole sky and select **3-5**. The main sky view adds the selected path's curves. **Layers** controls the original **MC Image**, **Arc Curves**, optional **Path Density**, **Blur Band** and **Dispersion** independently. Path Density is a diagnostic heatmap for this path, rather than the colour or absolute brightness of the rendered D65 picture.

Open **Inspect Path** and enlarge the window if necessary. Drag the pane dividers to give the plot or crystal more room; collapse **Text Information** with its right-edge chevron. The panes share a selected point:

- **Profile** (top): the title follows the selected Arc or Fiber. Hover to preview a point; click or drag to keep it selected. The component curves help separate orientation density, intercepting area and transmission where available. **Fit** / **Full** changes the displayed plot range.
- **Sky Map** (lower left): shows where the path reaches the sky. Click a visible curve to select a point on it. A stationary click on empty sky asks which crystal orientations can send this path toward that direction; these solutions are called a **Fiber**. This is separate from placing the Point discovery cone.
- **u-Sphere** (alternative lower-left view): shows source directions relative to the crystal. Drag to orbit and wheel to zoom. The trajectory and selected dot follow the same point as the other panes. Use Reset or double-click to restore the view.
- **3D Crystal & Ray Trace** (lower right): shows the selected crystal orientation and recovered ray contacts. Switch **World / Crystal** coordinates, orbit and zoom to understand the face sequence. Face labels and **Energy %** help follow each interaction. These camera changes do not change the physical orientation being inspected.
- **Text Information** (right): gives the path explanation and current-point optical readouts. Expand Diagnostics when a result is partial or unavailable. If a ray cannot be recovered, no replacement ray is invented.

For a random-orientation scene such as `quickstart.json`, the plot can instead show **Radial I(delta)**: how one path's contribution changes with angular deflection. Select a point on that curve to connect the sky ring, u-Sphere and a crystal orientation that produces it. This explains a path's mechanism; it is not a new whole-scene render.

Researchers can explore **TIR Arcs** (critical-angle limits for internal reflection), **TIR Markers**, **Entry Grazing** and **Exit Grazing** in the relevant Overlays/Layers menus. Disabled items explain unsupported cases. Grazing lines are optical limits that ignore the finite face aperture; they do not supply brightness or selectable ray contacts. **T_B/T_R** compares transmission at two reference refractive indices; it does not integrate the scene's spectrum. Treat partial, stopped and unavailable readouts according to their displayed explanation.

<a id="lamp-discovery"></a>

## 3. Lamp: outline and sampled sky preview

Open `street_lamp_halo.json`, Run and switch to Analyze. Start with **Whole sky**, then try **Point** on a curved branch. Lamp discovery uses a separate CPU run over the **first scattering layer only**. Its table is not a decomposition of the Render pixels: direct-through paths can be missing or biased, and finite sampling can miss faint contributions.

Select a single-crystal row such as **3-5**. Two different tools help interpret it:

| Tool | What it answers |
| --- | --- |
| **Outline** (on by default for supported paths) | Where could idealised path boundaries appear? Hover a line for its observer-distance endpoint values in metres. |
| **MC Path Preview** | Where did light from an independent CPU sample of this selected path arrive? Opening the Inspector starts this sample and enables its sky overlay. |

Outline assumes an ideal omnidirectional point lamp and a nominal crystal at refractive index 1.31. It ignores lamp radius, orientation spread and beam clipping. It supports selected constrained orientations such as Plate and Column; random three-axis orientations and some degenerate geometries are unavailable. A finite search is not proof that all boundaries were found. Read its information icon and warnings before comparing it with the Render.

In **Layers**, toggle **MC Image**, **Outline** and **MC Path Preview** separately. The preview is a relative heatmap. **Fixed** keeps a common full-distance brightness reference while you select distances; **Auto** stretches the current selection to its own peak. Use Fixed when judging how much the selected contribution weakens. Turning off the preview does not stop an open Inspector's distance and spatial inspection. Even if the row was discovered with Point, the Inspector's sample covers **Whole Sky**.

![Outline and MC Path Preview on the retained sky picture](../figs/analyze-lamp-sky.jpg)

![Lamp Inspector with a distance interval and spatial contribution cloud](../figs/analyze-lamp-distance.jpg)

## 4. Distance Profile: isolate near and far contributions

The Lamp Inspector places **Distance Profile** above **3D Density** and **3D Crystal & Raypath**, with **Text Information** at the right. It first opens generously at the lower left (1040 × 600, clamped to 75% of the work-area width and 65% of its height), keeping the upper sky visible. Distance Profile starts at 40% of the left height and the two 3D panes at 60%. Move the dividers for detailed work; path changes and repeated Lamp discovery preserve your layout.

The blue curve shows contribution **per metre of crystal-to-eye distance**. The right axis gives full-path **Path % / m**, or **Box % / m** while a spatial box is active. Hover for the bin's percentage and available standard error; the selected percentage and sample counts help relate a brushed interval to the full path. Long-distance tails can carry energy without a plotted density. Sampling details are available under Text Information. Standard error describes finite CPU replications, not a convergence guarantee.

- Left-drag empty plot space to create a **Distance Range** `[lower, upper)` in metres. Right-drag also creates a range.
- Drag inside the outlined interval to move it; drag either edge to resize. On a log axis, moving preserves the endpoint ratio rather than metre width.
- **Invert** selects outside the outlined interval; that same outlined interval remains the drag target. Exact numeric bounds can include the tails.
- **Esc** during a drag restores the interval before that drag. Double-click empty plot space or **Reset** restores all distances and clears Invert.

The sky preview and highlighted spatial cloud update from the retained sample while you brush: no new ray tracing is required. **Distance Reset keeps any spatial box selection** described below.

## 5. 3D Spatial Density: find contributing crystal locations

This pane plots the actual sampled crystal positions, weighted by their light contribution. It is a contribution map, not a measurement of atmospheric crystal concentration. The observer, lamp and available ground/layer references give the cloud physical context.

| View | Use it for |
| --- | --- |
| **Side** | An orthographic side view for comparing distance and height; draw a selection box here. |
| **Top** | An orthographic plan view for lateral placement; draw a selection box here too. |
| **3D** | Orbit, zoom and pan around the cloud; use **Fit** to reframe. |
| **Eye** | See the contributions in the main sky projection and aspect ratio, as viewed by the observer. |

![Top view of Lamp spatial density with a box selection](../figs/analyze-lamp-box.jpg)

![The same selected Lamp sample in Eye view](../figs/analyze-lamp-eye.jpg)

In **Side** or **Top**, drag a box to restrict the contributing positions. The box extends through the unshown depth: it is not a finite 3D cuboid. A new box replaces the old one. It persists when you switch camera views and restricts both the sky preview and the full-distance profile. **Clear** or **Esc** removes the box. Distance brushing and Invert act within the box; combining them answers questions such as “which nearby part of this branch comes from this height band?”

The bottom status names the box origin, for example **Spatial box (Side) | Clear / Esc**, even after switching to Top, 3D or Eye. Gesture help lives in the density toolbar’s **(i)**.

**Dim outside / Selected only** changes how unselected points are drawn, without changing the selection. **Fixed / Auto** controls relative projection brightness. Switching cameras, brushing, or changing these display choices reuses the captured points.

## 6. Pick one real sample: 3D Crystal & Raypath

The Lamp crystal pane starts empty. Click a bright density spot without dragging, or choose **Sample → Pick Strongest**. Picking works in Side, Top, 3D and Eye. Where spots overlap, the strongest active contributor within the pick neighbourhood is selected; it is not necessarily the nearest crystal in space. **Next Sample** cycles through contributing samples; **Clear Sample** removes the selection.

![One picked Lamp sample: spatial source–crystal–observer triangle and its crystal raypath](../figs/analyze-lamp-sample.jpg)

The crystal pane now shows **one real captured event**, with its saved crystal shape, orientation and face contacts. Read the actual face sequence, wavelength, lamp-to-crystal distance **a**, crystal-to-observer distance **b**, and optical weight under **Text Information → Sample**. The crystal toolbar keeps **World / Crystal**, **Reset**, **Overlays** and **Sample** on one row. At narrow widths, use the frame selector and **Controls** menu for Reset, overlays and sample actions. The spatial pane marks the actual **S → X → O** triangle: sampled source, crystal and observer. The crystal is enlarged for inspection; its drawing scale is not its physical size in that triangle.

This sample illustrates one contributor, not the average crystal orientation or the whole cloud. Changing the distance or spatial selection clears it, so pick again within the new selection. Changing only the camera preserves it. A new path, retry or capture also requires a new sample. Failed recovery displays an unavailable state rather than a guessed ray. Sun-only analytic Profile, Fiber, Blur and u-Sphere are not Lamp tools.

## 7. Refresh results and interpret status

Keep three activities separate: **Discovery** builds the table, **Path query / Outline** computes geometry, and **MC sample** supplies the Lamp preview and spatial/distance readouts. The bottom bar's **MC done** refers to the Render simulation; hover **Background** or read the status below the list and the Inspector footer for the active analysis task. Routine finite-grid partial coverage appears as muted **Outline (partial)**. Exact status, unresolved, placement_continua and collapsed counts remain in **Outline (i)** and **Text Information → Outline diagnostics**. Genuine errors, refusals, cancellations and unsupported states still warn. An outline warning does not invalidate a separately available distance estimate.

After changing crystals, filters or light geometry, Run again for a matching picture and **Run Analyze** for a matching table. Existing Lamp inspection can remain visible as explicitly labelled old data; it is never silently reinterpreted as the edited scene. Moving the Point marker or switching Whole sky/Point marks the discovery region as needing refresh while preserving the selected path's Whole Sky inspection. A repeat Lamp analysis follows the same path only if it can match it unambiguously; otherwise select a new row. Changing source type or opening another document resets the Inspector.

Use **Stop MC sample / Retry MC sample** for the Lamp sampling task. Stopping it releases the capture; retrying starts a fresh sample. Stopping discovery or geometry can retain partial results, with their status. “Completed” describes the named finite task, not exhaustive geometric coverage or proof of zero light elsewhere.

## 8. Command-line discovery

The CLI can discover contributing paths and export CSV without a GUI:

```bash
./Lumice analyze -f examples/sun-dogs.json --roi sky --rays 1M --seed 7 --csv sun-paths.csv
./Lumice analyze -f examples/config_example.json --roi cone --center 43,0 --radius 2 --rays 1M --seed 7 --csv point-paths.csv
```

`--center <alt>,<az>` is one comma-separated argument giving **absolute sky altitude and azimuth** in degrees, not an offset from the Sun. Choose a direction that actually contains the feature in your scene. The CLI also supports `--roi frame`; the interactive Inspector remains a GUI workflow. See [CLI Quickstart](03-cli-quickstart.md) for budgets, record capacity and reproducibility.

[Recipes](04-recipes.md) · [GUI guide](../gui/gui-guide.md) · [Filter reference](../configuration.md#filter-filter-configuration)
