[中文版](02-gui-quickstart_zh.md)

<a id="macos"></a>
<a id="linux--windows"></a>
<a id="is-this-spot-bluer-or-redder--the-channel-b-r-display"></a>

# GUI Quickstart

Follow [Get & Install Lumice](01-install.md) first. This walkthrough uses the extracted release folder and bundled `examples/`; no source build is required. The screenshots show the current application with the bundled examples.

## 1. Launch

Open `LumiceGUI.app` on macOS, `LumiceGUI.exe` on Windows, or `LumiceGUI` on Linux x64. From a terminal in the extracted folder:

```sh
open ./LumiceGUI.app
```

The command above is for macOS. On Linux use `./LumiceGUI`; on Windows PowerShell use `.\LumiceGUI.exe`. Linux ARM64 is CLI-only. Platform launch and security prompts are covered in [installation](01-install.md).

A new document opens with factory or saved personal defaults. **Press Run now to render it immediately**; opening a file is optional.

![quickstart.json loaded before its first Run](../figs/gui_screenshot_example_01.jpg)

## 2. Tour of the main window

The screenshot below shows a completed 30M-ray preview of `config_example.json`; use the table to locate the five regions. For your first run, use the smaller `quickstart.json` in step 3.

![Current GUI layout: config_example.json, 30M rays](../figs/gui_screenshot_example_06.jpg)

| # | Region | Purpose |
|---|--------|---------|
| 1 | Top Bar | New / Open / Save, simulation Run / Stop / Continue / Revert, workspace and tool buttons |
| 2 | Left Panel | Scattering layers and their crystal cards (shape / axis / filter / weight) |
| 3 | Render Preview | Live halo image accumulated as rays land |
| 4 | Right Panel | Scene (Sun or Lamp + Simulation), View (lens / camera), Display (resolution / exposure / background), Overlay |
| 5 | Status Bar | Simulation state, accumulated rays and sampling density, resolution / lens / FOV, file name, Log toggle |

> Crystal thumbnails sit inside the Left Panel cards; click a card to open **Edit Entry** with a larger 3D preview and its style selector.

## 3. Load the bundled example

Press **Open**, navigate to the release folder's `examples/`, and choose **`quickstart.json`**. Set **Rays(M)** to `1` for a modest first run, then press **Run**. This example uses random crystal orientations and should build a ring around the Sun. Open `sun-dogs.json` next to compare spots from horizontal plates.

`config_example.json` is a larger catalogue of crystal and render settings, with four CLI output views. The GUI has one preview; it may report import differences such as ignored grid settings. See [GUI vs JSON](05-faq.md#3-gui-vs-json-capabilities) before using it as a round-trip format.

![sun-dogs.json in the current GUI, 1M rays](../figs/gui_screenshot_example_04.jpg)

## 4. Run a simulation and read the preview

The central picture is a projection of sky directions, not a view of individual crystals. In `quickstart.json`, look for a ring with a sharp inner edge about **22° from the Sun**, redder inside and bluer outside. Random grain is sampling noise; smooth arcs and spots that persist as more rays arrive are candidate halo structures. The Sun marker locates the source even when its disk is not drawn as a photograph-like Sun.

![quickstart.json at 5M rays, switched to a 180° equal-area fisheye](../figs/gui_lens_projections_combined.jpg)

- **Status Bar**: the ray count increases while tracing. More rays normally smooth speckles; increasing exposure alone does not reduce noise.
- **View → Lens Type / FOV**: change the framing while reusing the traced data. Distances in pixels are not generally angles. A 22° circle centred on the Sun helps distinguish a physical feature from projection distortion.
- **Overlay**: turn on the horizon, grid and reference points to locate altitude 0°, the Sun and the viewing direction. The horizon separates upper and lower sky; **Visibility** can deliberately mask one hemisphere, leaving a black region.
- **Display → EV**: brighten a faint image cautiously. A white patch can be clipped colour; lower EV before judging colour or edge detail.

Press **Stop** to retain partial results. **Continue** adds the budget in Rays(M) to the current picture; **Run** starts again from zero. You may change Rays(M), view, exposure and overlays between continuations. Changes to a crystal, light source or filter disable Continue until you Run again or Revert; hover the button for the reason.

See [Understanding Parameters](03-understanding-parameters.md) for the physics. Advanced [Channel B-R diagnostics](../gui/gui-guide.md#channel-b-r), [angular-distance picking](../gui/gui-guide.md#overlay) and overlay persistence are in the GUI guide.

## 5. Author a new entry from scratch

1. Press **New**. Click a crystal card to open **Edit Entry**.

   ![Current expanded Edit Entry with Crystal, Axis and Filter](../figs/gui_edit_modal_combined.jpg)

2. In **Crystal**, choose Prism or Pyramid and adjust Height. In **Axis**, choose **Random** for a ring, **Plate** for sun dogs, or **Column** for tangent-arc experiments. Orientation and shape are independent: for plates also try Height `0.1`. Valid edits apply immediately; close the window to keep them.
3. Use **+ Crystal** in a layer to add a different population to that encounter. Its **Weight** sets relative crystal proportion. Make sure you edit a card actually used in the layer; a separately defined but unreferenced crystal changes no output.
4. Use **+ Layer** to model a subsequent crystal encounter in a Sun scene. Set the preceding layer's **Prob.** to the desired continuation probability and the final one to 0. Lamp currently uses only layer 1; later layers and Prob. controls are read-only.
5. Under **Scene → Light Source**, set Sun altitude or choose Lamp. Under **View**, select lens/FOV; under **Display**, choose resolution. If **Use GPU** is shown under Simulation, enable it before Run to request Metal/CUDA. It appears only for an available backend; unsupported scenes may fall back to CPU. Check the log or [Diagnostics Report](../gui/gui-guide.md#diagnostics-report) for the actual backend.
6. Press **Run**. Change one physical parameter at a time and compare. The [concepts chapter](03-understanding-parameters.md) explains what each choice means.

## 6. Save and reload

**Save ▶ Save** writes a `.lmc` project with configuration and an optional preview cache. **Save Copy** chooses another name. Reopening restores document settings, including editable overlays. **Save ▶ Config JSON...** exports input for the CLI; the CLI does not open `.lmc` projects.

Use **Save ▶ Screenshot...** for the image. Its options begin with the current preview and let you remove overlays for that export; enable an overlay in the main panel first if you want to include it. Export choices do not change the document.

For old project previews and data that cannot be recovered by Save alone, see [project cache capabilities](../gui/gui-guide.md#project-file-format-lmc). To share a readable settings page, open [Summary](../gui/gui-guide.md#configuration-summary), capture its window or choose **Copy as text**. Share JSON or `.lmc` as well when reproducibility matters.

## Further reading

[Understanding Parameters](03-understanding-parameters.md) → [Recipes](04-recipes.md) → [FAQ](05-faq.md). For headless rendering, use the [CLI Quickstart](03-cli-quickstart.md); for path investigation, see [Raypath Analysis](06-raypath-analysis.md).
