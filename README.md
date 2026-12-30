# Lumice

[中文版 / Chinese version](README_zh.md)

A C++17 ice halo ray-tracing simulator: it traces light rays through ice crystals to reproduce
natural halo patterns. Lumice is fast, supports natural spectral color rendering, and handles
arbitrary multi-scattering scenes. CLI and GUI front-ends share the same simulation core.

Inspired by [HaloPoint 2.0](https://www.ursa.fi/blogi/ice-crystal-halos/author/moriikon/) and
[HaloSim 3.0](https://www.atoptics.co.uk/halo/halfeat.htm).

[Project site](https://lovedaisy.github.io/Lumice/) · [Download Lumice](https://github.com/LoveDaisy/Lumice/releases/latest) · [System requirements and GPU options](doc/system-requirements.md) · [CI Benchmarks](https://lovedaisy.github.io/Lumice/bench/) · [LOC History](https://lovedaisy.github.io/Lumice/loc/)

<img src="doc/figs/sim05E_50M.jpg" width="600">

## Features

* **High speed.** Significantly faster than HaloPoint: roughly 3–4M rays/second on
  typical single-scattering scenes, and 400k–600k rays/second under two-layer full
  scattering (`prob=1.0`, every ray is forced through two crystal interactions).

* **Natural spectral color.** Wavelength-aware rendering powered by the
  [Spectrum Renderer](https://github.com/LoveDaisy/spec_render) project produces realistic
  halo color.

* **Multi-scattering support.** Arbitrary multi-scattering scenes (e.g. plate ice over
  randomly-oriented columns) are first-class — see the rendered 44° parhelia below.

  <img src="doc/figs/44-degree parhelia.jpg" width="500">

* **Ray-path analysis.** Discover which paths contribute to a scene or sky region, then
  inspect their sky curves, crystal poses and optical contributions in linked views —
  see [Raypath Analysis and Path Inspector](doc/user-manual/06-raypath-analysis.md).

## Quick start

Build the CLI and run the bundled example. Most readers should be up in five minutes.

~~~bash
# 1. Build (release, parallel) — installs into build/cmake_install/static/
./scripts/build.sh -j release

# 2. Run the example simulation
./build/cmake_install/static/Lumice -f examples/config_example.json
~~~

The CLI prints progress and writes four JPEG renders in the current working directory (`img_01.jpg` … `img_04.jpg`).

<img src="doc/figs/cli_screenshot_01.jpg" width="600">
<img src="doc/figs/example_img_01.jpg" width="500">

> **Runtime.** The example traces 9-wavelength × 50 M rays. On a modern multi-core
> machine this takes **about 2 minutes**; older laptops may take longer. To smoke-test
> much faster, set `"ray_num": 100000` in the config.

For an interactive workflow with live preview, see the GUI section below.

## Configuration file

Lumice reads a single JSON file describing the **crystal**, **filter**, **scene** (light
source + ray budget + scattering layers), and **render** (lens, view, resolution, grid)
sections. The example at [`examples/config_example.json`](examples/config_example.json) is
the canonical reference and is what the Quick start runs.

A minimal skeleton looks like:

~~~json
{
  "crystal": [{ "id": 1, "type": "prism", "shape": { "height": 1.2 } }],
  "filter": [],
  "scene": {
    "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
    "ray_num": 50000000,
    "max_hits": 7,
    "scattering": [{ "prob": 0.0, "entries": [{ "crystal": 1 }] }]
  },
  "render": [
    { "id": 1, "lens": { "type": "fisheye_equal_area", "fov": 180 }, "resolution": [1920, 1080] }
  ]
}
~~~

For the full field reference (every section, every option, every lens type) see
[`doc/configuration.md`](doc/configuration.md).

## GUI overview

A graphical front-end (built with `./scripts/build.sh -gj release` and launched as
`./build/cmake_install/static/LumiceGUI` on Linux/Windows, or
`open ./build/cmake_install/static/LumiceGUI.app` on macOS) lets you edit crystal/scene/render parameters with a
real-time 3D preview, cycle lens projections, and inspect simulation output without
hand-editing JSON.

<img src="doc/figs/gui_screenshot_example_06.jpg" width="700">

The GUI panels cover crystal geometry & axis distributions, lens & view, filters,
multi-scattering layers, and project save/load (`.lmc`). Detailed walkthroughs of each
panel — including all lens projections, crystal preview modes, and editing dialogs —
live in [`doc/gui/gui-guide.md`](doc/gui/gui-guide.md).

For a finite-distance street lamp, choose **Lamp** under **Light Source**, or Open
[`examples/street_lamp_halo.json`](examples/street_lamp_halo.json) and Run.
The [GUI guide](doc/gui/gui-guide.md#scene) explains meters, beam/layer controls and current limits.

## Documentation

| Document | Audience | What it covers |
|----------|----------|----------------|
| [Documentation index](doc/README.md) | All | Top-level navigation across docs |
| [Configuration guide](doc/configuration.md) | Users | Every JSON field, every lens type, every scattering option |
| [Adaptive Brightness](doc/rendering/adaptive-brightness.md) | Users | Relative and absolute EV anchors, convergence behavior, and XYZ additivity |
| [Raypath symmetry](doc/raypath/raypath-symmetry.md) | Users / Contributors | P, B, D filter toggle semantics, D enabling condition, σ derivation |
| [GUI guide](doc/gui/gui-guide.md) | Users | Panel-by-panel walkthrough with screenshots |
| [Coordinate convention](doc/geometry/coordinate-convention.md) | Users / Authors | Rotation chain, axis sign convention, **v3 breaking change notes** |
| [Developer guide](doc/developer-guide.md) | Contributors | Build/test commands, source boundaries, style, logging, and policy gates |
| [Architecture](doc/architecture.md) | Contributors | Module layout, data flow, threading model |
| [C API](doc/interfaces/c_api.md) | Integrators | Embedding Lumice via the C interface |
| [API reference](doc/api/html/) | Contributors | Doxygen-generated (run `doxygen .doxygen-config` locally) |

> Configurations from earlier releases may need to be re-authored: v3 reworked the rotation
> chain. See the breaking-change note at the top of `doc/geometry/coordinate-convention.md`.

## Acknowledgements

1. [HaloPoint 2.0](https://www.ursa.fi/blogi/ice-crystal-halos/author/moriikon/) &
   [HaloSim 3.0](https://www.atoptics.co.uk/halo/halfeat.htm)
