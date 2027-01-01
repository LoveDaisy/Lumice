[中文版](03-cli-quickstart_zh.md)

<a id="1-basic-invocation"></a>
<a id="2-reading-the-output"></a>
<a id="3-verbose-and-debug-modes"></a>
<a id="4-all-flags-at-a-glance"></a>
<a id="5-performance-expectations"></a>
<a id="further-reading"></a>

# CLI Quickstart

Use the [installed release](01-install.md) for repeatable, headless renders. Commands below run from the extracted folder. On Windows PowerShell replace `./Lumice` with `.\Lumice.exe`; source builders use `./build/cmake_install/static/Lumice` from the repository root.

## 1. Render a bundled scene

```sh
./Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

`render` is optional: `./Lumice render -f examples/quickstart.json --rays 50K -o output --backend cpu` does the same thing. The CLI creates the output directory, including missing parents. Open **`output/img_01.jpg`**. Increase to `--rays 5M` for a smoother image. The override does not edit the file; omit it to use `scene.ray_num`. Positive integers may use K/M/G suffixes.

![Captured CLI output for quickstart.json at 50K rays; verbatim text, line-wrapped for readability](../figs/cli_screenshot_01.jpg)

![Direct output of that 50K-ray command](../figs/quickstart-50k.jpg)

## 2. Read the result

Look for `Saved:` messages and a final `Stats: sim_rays=..., crystals=..., orientations=..., backend=..., fell_back=...` line. Long runs can save intermediate pictures. Confirm exit status 0 before treating the output as complete. `backend` tells you the actual tracing backend, including CPU fallback.

`examples/config_example.json` is a larger settings catalogue. For a quick tour:

```sh
./Lumice -f examples/config_example.json --rays 50K -o catalogue --backend cpu
```

It writes four views:

| Output | Lens and framing |
| --- | --- |
| `img_01.jpg` | linear, focal length `f: 14` |
| `img_02.jpg` | dual equal-area fisheye, whole sky |
| `img_03.jpg` | linear, FOV 40° |
| `img_04.jpg` | equal-area fisheye, FOV 120° |

Match the IDs and settings in the [example file](../../examples/config_example.json) when changing views. The smaller recipe files each use one view.

![Catalogue view 1: examples/config_example.json at its full 450M-ray budget, CPU seed 7](../figs/example_img_01.jpg)

![Catalogue view 2 from the same run](../figs/example_img_02.jpg)

![Catalogue view 3: 40° linear lens, same 450M-ray run](../figs/example_img_03.jpg)

![Catalogue view 4: 120° equal-area fisheye, same run](../figs/example_img_04.jpg)

## 3. Repeat, export and compare

Use a fixed seed for a repeatable CPU experiment, and separate output folders to retain both results:

```sh
./Lumice -f examples/sun-dogs.json --rays 1M --seed 7 -o sun-dogs --backend cpu
./Lumice -f examples/44-parhelia.json --rays 1M --seed 7 -o double-scatter --backend cpu
```

A seed fixes sampling for the same setup; it does not promise pixel identity across different backends or program versions. In the GUI use **Save ▶ Config JSON...** to export CLI input. `.lmc` is a GUI project, not CLI input. Use finite budgets for batch jobs; an infinite-ray scene continues until interrupted unless you override it with `--rays`.

For a physical comparison, keep exposure, lens and resolution matched; see [Understanding Parameters](03-understanding-parameters.md). For output formats such as raw XYZ, use the [configuration reference](../configuration.md#cli-raw-float-export---format-npy).

## 4. Find command options

The executable is the authority for the installed version's options. Run `Lumice -h` using your platform's executable path:

```sh
./Lumice -h
./Lumice render -h
./Lumice benchmark -h
./Lumice analyze -h
```

`benchmark` measures tracing performance; `analyze` discovers and reports ray paths. Learn those workflows in [performance testing](../testing/performance-testing.md) and [Raypath Analysis](06-raypath-analysis.md). For optional CUDA/Metal selection and CPU fallback see [system requirements](../system-requirements.md#optional-gpu-tracing).

## Next steps

[Understanding Parameters](03-understanding-parameters.md) → [Recipes](04-recipes.md) → [FAQ](05-faq.md)
