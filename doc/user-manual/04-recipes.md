[中文版](04-recipes_zh.md)

# Recipes — Reproduce Classic Halos

This chapter gives you four runnable recipes for solar and street-lamp halos. Each recipe lists:

- the phenomenon and what to look for in the output;
- a runnable JSON config (inline below or linked to the bundled example, for `Lumice -f <file>`);
- expected runtime and visual signature;
- pointers into the schema reference for tweaking.

> Recipes are minimal by design: they keep `ray_num` modest so the first run finishes quickly. To get a clean, low-noise image, raise `ray_num` to `5e7` or higher once the recipe behaves as expected.

## Recipe 1 — 22° halo (the classic)

The most familiar halo: a bright ring with an inner edge near 22° from the sun, caused by light refracting through the 60° prism faces of randomly-oriented hexagonal columns.

**Expected output**: a continuous ring centred on the sun position, brightest on its inner edge, fading outwards. The reference render below uses 50M rays:

![22° halo reference render](../figs/sim05E_50M.jpg)

**Config** (save the JSON below as `22-halo.json`):

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 1.2 },
      "axis": {
        "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
        "zenith":  { "type": "uniform", "mean": 0, "std": 360 },
        "roll":    { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 20.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 1000000, "max_hits": 7,
    "scattering": [
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 60 },
      "resolution": [800, 800],
      "view": { "elevation": 20, "azimuth": 0 }
    }
  ]
}
```

The three `uniform` distributions (`mean=0, std=360` on each axis angle) make the orientation isotropic on the sphere. `AxisDistribution::IsFullSphereUniform` in `src/core/random.cpp` recognizes the case, and `lat_path::SelectLatPath` in `src/core/shared/lat_path_selection.hpp` selects the shared full-sphere path used by all backends. Without `axis`, the crystal is locked to a single fixed orientation and you get arcs/spots, not a closed 22° ring. The single scattering entry with `prob: 0.0` makes every outgoing ray exit (single-scatter recipe); see Recipe 3 for the multi-scatter form.

Run (the output directory is created if missing):

```bash
./build/cmake_install/static/Lumice -f 22-halo.json -o /tmp/out
```

For the prism field semantics, see [`../configuration.md`](../configuration.md) §`crystal`.

---

## Recipe 2 — Sun dogs (parhelia)

Bright spots ~22° to the **left and right** of the sun, caused by hexagonal **plate** crystals oriented with their c-axis vertical (basal faces horizontal). They are common around sunrise/sunset when the sun is low.

**Expected output**: two concentrated bright patches at the sun's altitude, on each side at ~22° azimuth. Use `scene.light_source.altitude=10` for a textbook view.

**Config** (save the JSON below as `sun-dogs.json`):

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 0.3 },
      "axis": {
        "zenith": { "type": "gauss", "mean": 0,   "std": 1.0 },
        "roll":   { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 10.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 1000000, "max_hits": 7,
    "scattering": [
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 60 },
      "resolution": [800, 800],
      "view": { "elevation": 10, "azimuth": 0 }
    }
  ]
}
```

Notes:

- `height: 0.3` makes the crystal a flat plate (low aspect ratio).
- `axis.zenith ~ Gauss(0, 1°)` keeps the c-axis nearly vertical (plate orientation), with a small wobble for realism.
- `roll` uses a uniform distribution with `mean: 0` and full width `std: 360` degrees (−180° to +180°), letting the prism rotate freely around its vertical axis.

For the full distribution syntax (`gauss`, `uniform`, `laplacian`, `zigzag`), see [`../crystal-orientation-sampling.md`](../geometry/crystal-orientation-sampling.md).

---

## Recipe 3 — 44° parhelia from multiple scattering

The GUI can build the same scene with **+ Layer**; the JSON below is the reproducible CLI form.

When light is scattered twice by parallel plate crystals, a fainter ring appears at ~44° from the sun (twice the prism deviation). Reproducing it requires **two scattering layers**, each independently configurable in either the GUI or JSON.

**Expected output**: a dim outer ring at ~44°, in addition to the bright 22° halo (from single scattering). Reference renders:

![44° parhelia reference](../figs/44-degree%20parhelia.jpg)
![Plate multi-scatter GUI preview](../figs/gui_plate_multi_scatter.jpg)

**Config** (save the JSON below as `44-parhelia.json`):

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 0.3 },
      "axis": {
        "zenith": { "type": "gauss", "mean": 0,   "std": 1.0 },
        "roll":   { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 20.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 5000000, "max_hits": 12,
    "scattering": [
      { "prob": 0.5, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] },
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 90 },
      "resolution": [900, 900],
      "view": { "elevation": 20, "azimuth": 0 }
    }
  ]
}
```

Notes:

- The **two scattering entries** model "every ray hits a plate, then a fraction proceed to a second plate". `scattering[i].prob` is the probability that an outgoing ray from layer `i` *continues* into layer `i+1` (the last entry's `prob` flips that ray to "outgoing", so set it to `0.0`). With `[0.5, 0.0]` half the rays exit after a single scatter (giving the bright 22° ring) and half continue into a second scatter (giving the dim 44° outer ring) — see [`../configuration.md`](../configuration.md) §`scattering`.
- `max_hits: 12` caps face interactions within **each individual crystal**, including the entry face; the limit resets for the next crystal. It does not set the scattering order, which is controlled by the layers and their `prob` values.
- The 44° ring is dim — `ray_num=5e6` gives a usable preview; raise to `5e7` for a clean image.

---

## Recipe 4 — Street-lamp halo

A finite-distance lamp illuminates nearly horizontal plate crystals. Unlike the solar recipes, this uses `scene.light_source.type: "lamp"`.

**Expected output**: the bundled 500,000-ray preview shows a bright central vertical streak, two curved branches opening upwards, and a speckled horizontal band. The image is noisy, not a clean circular 22° ring; unfiltered direct-through light can dominate the halo.

**Config**: use [`examples/street_lamp_halo.json`](../../examples/street_lamp_halo.json) as maintained in the repository, rather than copying a second version here. Its fields mean:

- `crystal[0]`: `id: 1` identifies the `prism`; `shape.height: 0.1` makes it a thin plate.
- `axis.zenith`: `gauss`, mean 0°, std 1° keeps the c-axis nearly vertical; `azimuth` and `roll` are each `uniform`, mean 0°, width (`std`) 360°.
- `filter: []` and no entry-level `filter` mean this preview is unfiltered. The single `scattering` entry selects crystal 1 with relative `proportion: 100`; `prob: 0` is stored, but Lamp ignores continuation probabilities and traces only the first layer.
- `light_source.type: "lamp"`, `altitude: 12`, `azimuth: 0`: a lamp 12° above the observer's horizon at azimuth 0°.
- `distance: 20` is the eye-to-lamp slant distance in meters, not horizontal distance; `radius: 0.15` is the emitting sphere's radius in meters, not angular diameter.
- `range: 0` leaves crystal-to-eye distance unlimited; `z_min: -1.6` sets the lower crystal bound 1.6 m below the eye. Omitted `z_max` leaves the upper height unbounded.
- `extinction: 0.001` is **0.001 /m = 1 /km**, matching a fresh GUI Lamp scene. It gradually attenuates the full lamp–crystal–eye path: about 98% transmission over 20 m, 37% over 1 km. Omitted `beam` means omnidirectional emission; `spectrum: "D65"` selects that standard illuminant.
- `ray_num: 500000` is the total ray budget; `max_hits: 8` caps face interactions per ray; `ray_allocation: "adaptive"` selects variance-based allocation among crystals.
- `render[0].id: 1` identifies the output; `lens.type: "linear"`, `fov: 90` uses a rectilinear projection spanning 90° across the short edge of the `resolution: [1024, 768]` image.
- `view` points at elevation 12°, azimuth 0°, roll 0°; `visible: "full"` includes both hemispheres; `background: [0, 0, 0]` is black.
- `intensity_factor: 1` leaves the exposure multiplier at unity; `ev_mode: "relative"` uses relative exposure normalization.

Run from the repository root (the output directory is created if missing):

```bash
./build/cmake_install/static/Lumice -f examples/street_lamp_halo.json -o /tmp/lamp-halo
```

The image is `/tmp/lamp-halo/img_01.jpg`. In the GUI, **Open** the same JSON and press **Run**; **Light Source → Lamp** selects this source in a new scene. **Lamp Scene (3D)...** edits lamp, eye, beam and crystal-layer geometry. GUI heights are above ground; JSON heights are eye-relative.

The modest extinction suppresses very long paths without adding a hard distance cutoff. It changes physical brightness: paired CPU renders at 500,000 rays (seeds 7, 19, 43), compared in linear XYZ per emitted energy, reduced total image Y by about 5–8% relative to extinction 0. The preview remains noisy; this is not a promise of an unchanged halo or a universally clean image. Choose attenuation to represent your atmosphere.

Setting both Range and Extinction to 0 with an open height side may admit sparse, bright distant contributions. Both editors show advice for that case. In **Lamp Scene**, a finite **Range** (e.g. 100 m), realistic **Extinction**, or suitable layer/beam geometry can help. A strict down cone plus a lower bound (or up cone plus an upper bound) already bounds illumination; a beam alone is not a distance limit, and a slab remains horizontally open. These choices change the physical scene. More rays can reduce sampling noise, but do not choose the medium for you. Loading an existing zero-extinction config retains its values and remains runnable.

**Try first**: add a 3–5 raypath filter to the scattering entry to isolate refracted light (fewer rays will be accepted). Change lamp altitude or distance and Run again after a finite run; in the GUI, choose **Position → Eye** under Light Source or in Lamp Scene to edit both quantities. Start with Omni if a narrow downward beam makes the image black. The 22° overlay is a measuring reference, not a promised lamp-halo position.

Field details: [finite-distance lamp](../configuration.md#finite-distance-lamp-type-lamp), [raypath filters](../configuration.md#filter-filter-configuration), and [GUI Scene / current limits](../gui/gui-guide.md#scene); see also the lamp row in [FAQ](05-faq.md#3-gui-vs-json-capabilities).

## Where to go from here

- Tweak any recipe and re-run from the CLI → [`03-cli-quickstart.md`](03-cli-quickstart.md).
- Understand performance trade-offs (`ray_num × wavelengths`) → [`05-faq.md`](05-faq.md).
- Full schema with every field → [`../configuration.md`](../configuration.md).
- Coordinate system used by `altitude` / `zenith` / `azimuth` → [`../coordinate-convention.md`](../geometry/coordinate-convention.md).
