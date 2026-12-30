[中文版](02-gui-quickstart_zh.md)

# GUI Quickstart

This chapter walks you through your first interactive simulation in the Lumice GUI: launch the app, load the bundled example, run, and read the preview. By the end you will know which panels to click and what the preview overlays mean.

> **Prerequisite**: a release build with the GUI enabled (`./scripts/build.sh -gj release` produces `build/cmake_install/static/LumiceGUI.app` on macOS or `build/cmake_install/static/LumiceGUI` on Linux/Windows).

## 1. Launch

```bash
# macOS
open ./build/cmake_install/static/LumiceGUI.app
# Linux / Windows
./build/cmake_install/static/LumiceGUI
```

On first launch the main window opens a new, unsaved document using the defaults:

![LumiceGUI default document](../figs/gui_screenshot_default.jpg)

## 2. Tour of the main window

The annotated screenshot below labels five main-window regions; the table describes their roles.

![Annotated GUI layout (English)](../figs/gui_screenshot_example_06.jpg)

| # | Region | Purpose |
|---|--------|---------|
| 1 | Top Bar | New / Open / Save, simulation Run / Stop / Continue / Revert, workspace and tool buttons |
| 2 | Left Panel | Scattering layers and their crystal cards (shape / axis / filter / weight) |
| 3 | Render Preview | Live halo image accumulated as rays land |
| 4 | Right Panel | Scene (Sun or Lamp + Simulation), View (lens / camera), Display (resolution / exposure / background), Overlay |
| 5 | Status Bar | Simulation state, accumulated rays and sampling density, resolution / lens / FOV, file name, Log toggle |

> Crystal thumbnails sit inside the Left Panel cards; click a card to open **Edit Entry** with a larger 3D preview and its style selector.

## 3. Load the bundled example

Press **Open** in the Top Bar and choose `examples/config_example.json`. The Left Panel shows the example's scattering layers and crystal cards; the Right Panel holds the light source and simulation, view, display and overlay controls:

![Example loaded](../figs/gui_screenshot_example_01.jpg)

Each crystal card has a 3D thumbnail. Click a card to inspect and edit that entry in **Edit Entry**, whose preview stays visible alongside its controls.

## 4. Run a simulation and read the preview

Press the **Run** button in the Top Bar. The Render Preview accumulates rays in real time:

![Render preview with overlay grid](../figs/gui_screenshot_example_02.jpg)

While running:

- The Status Bar shows the simulation state and accumulated ray count (once non-zero), alongside sampling density and the current resolution / lens / FOV.
- In the Right Panel, **View → Lens Type** switches projection without stopping the simulation — the same data is re-projected on the fly.
- The grid overlay helps you read angles in the preview; its spacing adapts to the FOV. Overlay switches, colours and the five angular-distance circle families' angle lists are saved into the `.lmc`. Exported JSON carries the grid and circles as `render[].grid`, which the CLI draws too. Opening JSON in the GUI does not import `render[].grid`; the GUI reports this and keeps its current overlay settings.
- Expand the initially collapsed **Overlay ▶ Angular Distance from...** section, then one of its five families: **Sun**, **Lens Center**, **Antisolar**, **Anthelion**, or **Subsun**. Type or paste angles and click **Add** or press Enter. Click an existing angle to edit it or its red **×** to remove it. To measure from the preview, click **Pick** and point at the sky. **Left-click** adds the radius at full precision. The readout shows up to three decimal places. **Esc** or **right-click** cancels. Points outside the lens or hidden by **Visibility** or **Front** are ignored. Dragging and scrolling leave the camera still during picking. **Pick** turns on **Line**, which stays on after cancellation.

To stop early, press **Stop** in the Top Bar; partial results stay on screen.

Still too noisy once a run has finished — or after you stopped it? Press **Continue** next to
**Run**. It traces as many more rays as the Rays(M) field says (or, with Infinite rays on, keeps
going until you press Stop) and adds them to the picture on screen, so nothing already traced is
thrown away: the ray count carries on from where it was, and the brightness does not jump. **Run**,
by contrast, always starts over from zero. You can change Rays(M) between the two — it sets how
many rays the next Continue adds — and you can adjust exposure, overlays and the view freely.
Any other change (a crystal, the sun, a filter, …) means the picture no longer matches the
configuration, so Continue is disabled until you Run again or Revert the change; hover the button
to see why it is disabled.

### Is this spot bluer or redder? — the Channel B-R display

The **Normal | Channel B-R** switch in the top-right corner of the preview (dim until you hover it; greyed under Print mode, which has no separate red and blue to subtract) turns the preview into a colour diagnostic: every pixel shows the blue channel minus the red channel of the halo-only picture at the same exposure and view, **without the sky colour** (the displayed sRGB values, after gamma — the same subtraction you would do in an image editor's channel calculator), as grey. Mid grey means no difference; lighter than mid grey is bluer, darker is redder. Pure-blue halo reads white, pure-red halo reads black, and any neutral pixel — including empty sky and everything outside the lens circle — reads mid grey. Switch back to **Normal** to get the ordinary picture; nothing is re-simulated either way.

Three things to know before reading the numbers:

- **The value moves with EV.** B and R are the exposed, displayed channels, so raising the exposure makes the same halo read further from mid grey.
- **Clipping flattens it.** Once red or blue reaches full brightness it stops growing, so the difference is compressed in the brightest parts of the image.
- **So compare places at the same EV** — two readings taken at different exposures are not comparable.

Overlays (grid, circles, markers, labels, lens border) are drawn on top in their own colours. The background photo and the Colored raypath composite are hidden while the diagnostic is on (your settings for them are kept), and under **Mode ▶ Print** the option is greyed out: print has no separate red and blue to subtract. Screenshot exports what the screen shows by default, and its options window can also export the other display mode for just that one picture (see [§6](#6-save-and-reload)); an exported config carries `"display_mode": "channel_br"`, so the CLI renders the same grey image.

## 5. Author a new entry from scratch

Want to build a halo recipe yourself instead of opening the example? The shortest path is:

1. Press **New** in the Top Bar to start a document from your defaults.
2. Click a crystal card in the Left Panel to open **Edit Entry**:

   ![Edit Entry window](../figs/gui_edit_crystal.jpg)

   Choose **Prism** or **Pyramid** and adjust the shape in this non-modal window; valid edits apply immediately, so finish with the title-bar close button, which keeps those edits.
3. In the right panel's **Scene → Light Source**, choose **Sun** (set its `Altitude`) or **Lamp**; for lamp controls, see the [GUI guide's Scene section](../gui/gui-guide.md#scene).
4. In the Right Panel, choose **Lens Type** and **FOV** under **View**, and **Resolution** under **Display**. The lens and FOV can be changed later without re-running.
5. Press **Run**.

## 6. Save and reload

In the Top Bar, **Save ▶ Save** writes a `.lmc` (a binary project containing configuration and an optional preview cache; use **Save ▶ Config JSON...** for the CLI). Use **Save ▶ Save Copy** to choose a new file name. Reopening it in the GUI restores **crystal / light / render** data, the lens projection and the overlay settings — but **not** pure viewing state such as the crystal preview style. See [`05-faq.md`](05-faq.md) "GUI vs JSON capabilities" for the full divergence list.


**Cached-preview capabilities:** a pre-v4 composited PNG has sky colour and exposure baked in;
it remains viewable, but Channel B-R cannot accurately remove the sky. A v4 halo-only PNG supports
sky-free B−R, but still has baked exposure and lacks the original XYZ needed for full EV/Print
operation. XYZ caches (normally v5+) support all of these display operations. Loading reports the
actual decoded cache capability, not just the file version; a file without a texture is silent.
For either old PNG cache, **Run, then Save** regenerates and stores current data. Saving or Save Copy
alone cannot recover lost data. Configuration-loss notices have their own remedies; Run does not
restore a dropped filter or an unsupported distribution.

To keep the picture itself, use `Save ▶ Screenshot...`. Before asking for a file name it opens an options window, prefilled with exactly what the preview shows: **Line** and **Label** boxes for the horizon, grid, five angular-distance circle families and reference points; **Lens Border** has only **Line**. The window also offers the display mode (Normal / Channel B-R). Untick what this one picture should leave out — say, the grid's numbers but not its lines. Overlays the preview is not showing are greyed out: the options window can only take away, so turn an overlay on in the Overlay panel first if you want it in the picture. The choice applies to that export only; the panel and the preview stay as they were, and the next Screenshot starts from the screen again.

## Further reading

- Export **Save ▶ Config JSON...**, then run that JSON headless from the CLI → [`03-cli-quickstart.md`](03-cli-quickstart.md)
- Reproduce classic halos with ready-made recipes → [`04-recipes.md`](04-recipes.md)
- Find out which raypaths make a halo, and exclude one → [`06-raypath-analysis.md`](06-raypath-analysis.md)
- Share your configuration as one screenshot → [`07-config-summary.md`](07-config-summary.md)
- Full panel reference → [`../gui/gui-guide.md`](../gui/gui-guide.md)
- All field names and types → [`../configuration.md`](../configuration.md)
