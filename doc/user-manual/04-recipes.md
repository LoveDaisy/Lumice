[中文版](04-recipes_zh.md)

# Recipes — Reproduce Classic Halos

Use the `examples/` directory bundled with the [release](01-install.md). Commands run from the extracted folder; Windows PowerShell uses `.\Lumice.exe` in place of `./Lumice`. Start with a small `--rays` budget to check the scene, then raise it for a smoother picture. Timing depends on the scene, backend and machine; noisy previews do not establish final quality. Read [Understanding Parameters](03-understanding-parameters.md) before changing several controls at once.

## Recipe 1 — 22° halo (the classic)

Open [`examples/22-halo.json`](../../examples/22-halo.json). Randomly oriented hexagonal prisms refract light through a 60° prism path, spreading the minimum-deviation edge around the Sun into a ring.

```sh
./Lumice -f examples/22-halo.json --rays 1M -o halo-22 --backend cpu
```

Look for a continuous ring with a sharp inner edge about 22° from the Sun, redder inside and bluer outside. The file explicitly randomises all three axis angles; omitting `axis` would fix the crystal and change the pattern. Its one layer has `prob: 0`, so light leaves after one crystal encounter.

![22° halo: examples/22-halo.json, 1M rays, CPU seed 7](../figs/recipe-22-halo.jpg)

For shape and orientation, see the [concepts chapter](03-understanding-parameters.md).

## Recipe 2 — Sun dogs (parhelia)

Open [`examples/sun-dogs.json`](../../examples/sun-dogs.json). Thin plates (`height: 0.1`) have nearly vertical c-axes (`zenith` Gaussian, mean 0°, std 0.3°), with free azimuth and roll. The low Sun is at 5° altitude.

```sh
./Lumice -f examples/sun-dogs.json --rays 1M -o sun-dogs --backend cpu
```

Look for bright patches to either side of the Sun, near its altitude and about 22° away at this low Sun. They are **parhelia**, concentrated by orientation. Raise the Sun and Run again to see their position change; widening the tilt distribution softens the features. Shape and orientation are separate settings.

![Sun dogs: examples/sun-dogs.json, 1M rays, CPU seed 7](../figs/recipe-sun-dogs.jpg)

## Recipe 3 — 44° parhelia from multiple scattering

Use the verified [`examples/44-parhelia.json`](../../examples/44-parhelia.json). Lumice's ordered scattering layers let you sample successive crystal encounters directly and attach a path filter at each encounter. This efficiently concentrates the accepted output on a faint double-refraction mechanism instead of mixing it with unrelated reflected paths.

Horizontal plates produce **22° parhelia in one scatter**. Two successive `3-5` refractions can instead produce **44° parhelia**. These are spots to the sides of the low Sun, not circular rings; they also differ from the 46° minimum-deviation feature of a 90° prism.

```sh
./Lumice -f examples/44-parhelia.json --rays 5M -o parhelia-44 --backend cpu
```

Look for a pair of fainter features near 44° to either side of the Sun. The packaged config uses two identical horizontal-plate populations, a 5° Sun, D65 light, a 140° equidistant fisheye and **two bound `3-5` filters** with `PBD` symmetry. It deliberately selects double scattering: first-layer `prob: 1`, last-layer `prob: 0`. It does not promise a bright single-scattering pair in that same run.

For a controlled **single-scattering comparison**, copy this file, remove the second `scattering` entry, and change the remaining layer's `prob` to 0. Keep the same filter and render settings, then Run the copy: the principal refracted pair is now near 22°. To mix first- and second-order output, restore two layers and use `[0.5,0]`; relative brightness is determined by tracing and transmission, not simply by the continuation percentages.

The complete packaged config is reproduced below for reading and direct execution; the linked example is the maintained source:

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": {
        "height": 0.1
      },
      "axis": {
        "zenith": {
          "type": "gauss",
          "mean": 0,
          "std": 0.3
        },
        "azimuth": {
          "type": "uniform",
          "mean": 0,
          "std": 360
        },
        "roll": {
          "type": "uniform",
          "mean": 0,
          "std": 360
        }
      }
    }
  ],
  "filter": [
    {
      "id": 1,
      "type": "raypath",
      "raypath": [
        3,
        5
      ],
      "symmetry": "PBD"
    }
  ],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 5,
      "azimuth": 0,
      "diameter": 0.5,
      "spectrum": "D65"
    },
    "ray_num": 5000000,
    "max_hits": 8,
    "scattering": [
      {
        "prob": 1,
        "entries": [
          {
            "crystal": 1,
            "proportion": 1,
            "filter": 1
          }
        ]
      },
      {
        "prob": 0,
        "entries": [
          {
            "crystal": 1,
            "proportion": 1,
            "filter": 1
          }
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "lens": {
        "type": "fisheye_equidistant",
        "fov": 140
      },
      "resolution": [
        1000,
        700
      ],
      "view": {
        "elevation": 5,
        "azimuth": 0
      },
      "visible": "full",
      "background": [
        0,
        0,
        0
      ],
      "ev_mode": "relative"
    }
  ]
}
```

- `prob` controls continuation to another crystal, not reflection inside one crystal.
- `max_hits: 8` caps face interactions per crystal and resets at the next crystal; no increase is required merely because a second layer exists.
- Each layer binds filter 1, which accepts the `3-5` 60° prism path and its symmetry equivalents. `(3-5) -> (3-5)` describes the two-crystal sequence. This isolates the mechanism; a filtered render is not the brightness of an unfiltered atmospheric scene.
- In the GUI, use **+ Layer**, select the same plate population and filter in both layers, and set Prob. to 1 then 0. More rays smooth the faint pair; a wide enough FOV keeps it in frame.

![44° parhelia: examples/44-parhelia.json, 5M rays, CPU seed 7](../figs/recipe-44-parhelia.jpg)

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

Run from the extracted release folder (the output directory is created if missing):

```bash
./Lumice -f examples/street_lamp_halo.json --rays 500K -o lamp-halo --backend cpu
```

The image is `lamp-halo/img_01.jpg`. In the GUI, **Open** the same JSON and press **Run**; **Light Source → Lamp** selects this source in a new scene. **Lamp Scene (3D)...** edits lamp, eye, beam and crystal-layer geometry. GUI heights are above ground; JSON heights are eye-relative.

The modest extinction suppresses very long paths without adding a hard distance cutoff. It changes physical brightness: paired CPU renders at 500,000 rays (seeds 7, 19, 43), compared in linear XYZ per emitted energy, reduced total image Y by about 5–8% relative to extinction 0. The preview remains noisy; this is not a promise of an unchanged halo or a universally clean image. Choose attenuation to represent your atmosphere.

Setting both Range and Extinction to 0 with an open height side may admit sparse, bright distant contributions. Both editors show advice for that case. In **Lamp Scene**, a finite **Range** (e.g. 100 m), realistic **Extinction**, or suitable layer/beam geometry can help. A strict down cone plus a lower bound (or up cone plus an upper bound) already bounds illumination; a beam alone is not a distance limit, and a slab remains horizontally open. These choices change the physical scene. More rays can reduce sampling noise, but do not choose the medium for you. Loading an existing zero-extinction config retains its values and remains runnable.

**Try first**: add a 3–5 raypath filter to the scattering entry to isolate refracted light (fewer rays will be accepted). Change lamp altitude or distance and Run again after a finite run; in the GUI, choose **Position → Eye** under Light Source or in Lamp Scene to edit both quantities. Start with Omni if a narrow downward beam makes the image black. The 22° overlay is a measuring reference, not a promised lamp-halo position.

Field details: [finite-distance lamp](../configuration.md#finite-distance-lamp-type-lamp), [raypath filters](../configuration.md#filter-filter-configuration), and [GUI Scene / current limits](../gui/gui-guide.md#scene); see also the lamp row in [FAQ](05-faq.md#3-gui-vs-json-capabilities).

![Street-lamp halo: examples/street_lamp_halo.json, 500K rays, CPU seed 7](../figs/recipe-street-lamp.jpg)

## Where to go from here

- Tweak any recipe and re-run from the CLI → [`03-cli-quickstart.md`](03-cli-quickstart.md).
- Understand performance trade-offs (ray budget and noise) → [`05-faq.md`](05-faq.md).
- Full schema with every field → [`../configuration.md`](../configuration.md).
- Coordinate system used by `altitude` / `zenith` / `azimuth` → [`../coordinate-convention.md`](../geometry/coordinate-convention.md).
