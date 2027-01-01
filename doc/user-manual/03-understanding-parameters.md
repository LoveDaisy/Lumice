[中文版](03-understanding-parameters_zh.md)

# Understanding Parameters

After the [GUI Quickstart](02-gui-quickstart.md) or [CLI Quickstart](03-cli-quickstart.md), use this chapter to decide what to change and what effect to expect. Start with a [bundled recipe](04-recipes.md), change one physical parameter at a time, and Run again. View and exposure changes can reuse the current GUI data. Exact field syntax and defaults belong to the [configuration reference](../configuration.md).

## 1. Crystal shape: plates, columns and face distances

A **prism** is a hexagonal ice crystal; a **pyramid** adds sloping end faces. Shape controls which faces intercept light and which paths can fit inside the crystal. `shape.height` is the dimensionless ratio **h/a**, crystal height over base diameter. A value such as `0.1` is a thin plate, `1` is roughly equant, and a value such as `2` is a longer column. These are examples along a continuum, not different material types. Shape alone does not choose orientation.

`face_distance` gives six relative distances of the side faces from the crystal centre. `[1,1,1,1,1,1]` makes a regular hexagon. Changing one distance changes that side and the cross-section, rather than turning the crystal. Start with equal values; extreme values can produce an invalid or degenerate shape. These ratios specify no absolute crystal size. In **Edit Entry → Crystal**, compare the 3D preview while changing Height or Face 3–8. See [crystal geometry](../configuration.md#crystal-crystal-configuration).

## 2. Orientation: axis angles, spreads and presets

`axis.zenith` tilts the crystal's c-axis away from vertical (0° vertical, 90° horizontal); `axis.azimuth` sets that axis's horizontal direction; `axis.roll` rotates the crystal around its own c-axis. A fixed number describes one orientation. A distribution describes a population: Gaussian `std` is a standard deviation, whereas uniform `std` is the **full interval width**, not a half-width.

In **Edit Entry → Axis**, use **Random** for crystals tumbling in all directions (a ring is possible), **Plate** for nearly vertical c-axes and horizontal basal faces (sun dogs), or **Column** for nearly horizontal c-axes (tangent arcs). **Parry** and **Lowitz** constrain rotations further for specialised arcs. Presets choose orientation parameters; set shape separately. Saved personal presets can differ from factory values; inspect the three distributions rather than relying only on the label. Details: [GUI Axis tab](../gui/gui-guide.md#axis-tab) and [orientation sampling](../geometry/crystal-orientation-sampling.md).


The three renders below use the same 20° Sun, D65 spectrum and 100° equidistant view, with 5M rays each (CPU seed 7). They vary both shape and orientation as labelled; these are examples of the resulting morphology, not a comparison of absolute brightness. Reproduce them with the linked figure configs.

| Random prism, h/a = 1.2 | Horizontal plate, h/a = 0.1 | Horizontal column, h/a = 2 |
| --- | --- | --- |
| ![Random orientations: ring](../figs/orientation-random.jpg) | ![Plate orientations: sun dogs](../figs/orientation-plate.jpg) | ![Column orientations: tangent arcs](../figs/orientation-column.jpg) |
| [Config](../figs/configs/orientation-random.json) | [Config](../figs/configs/orientation-plate.json) | [Config](../figs/configs/orientation-column.json) |

## 3. Default orientation is fixed

In hand-written JSON, omitting `axis` fixes **zenith=0, azimuth=0, roll=0**. It does not make a random population. Omitted individual angles are also fixed at zero. That can yield spots or arcs when you expected a ring. New GUI documents use factory or saved personal defaults, which are a separate path.

For an isotropic population in JSON, explicitly give all three angles a full-circle uniform distribution (Lumice samples this special case uniformly on the sphere):

```json
{"axis": {
  "zenith": {"type": "uniform", "mean": 0, "std": 360},
  "azimuth": {"type": "uniform", "mean": 0, "std": 360},
  "roll": {"type": "uniform", "mean": 0, "std": 360}
}}
```

This is a crystal-field fragment, not a complete scene. [Recipe 1](04-recipes.md#recipe-1--22-halo-the-classic) links a complete random-orientation example.

## 4. Sun position and camera direction

Sun `altitude` is degrees above the horizon; `azimuth` turns around it. `diameter` is angular diameter: `0` is a point source, while `0.5` approximates the solar disk and softens fine edges. Sun height changes halo geometry, especially for oriented crystals.

The camera's `view.elevation` / `view.azimuth` choose where you look; they do not move the Sun. To centre it, match the view to the Sun's altitude and azimuth. A 22° halo is measured **from the Sun**, not from the image centre unless they coincide. Coordinate directions: [coordinate conventions](../geometry/coordinate-convention.md).

## 5. Spectrum and weight

Use `spectrum: "D65"` for a daylight illuminant. A custom discrete spectrum is an array of `wavelength` (nanometres) and `weight` (relative spectral energy). Raising one band's weight increases its energy contribution; it does not give that band more sampled rays. A single wavelength is useful for studying geometry but cannot show a natural rainbow of dispersion.

The crystal card's **Weight** is different: it exports as an entry's `proportion`, the relative crystal-count share within its scattering layer under Lumice's equal-surface-area convention. It is neither wavelength weight nor a guaranteed image-brightness percentage. Oriented crystals intercept different amounts of light. See [spectrum and scene fields](../configuration.md#scene-scene-configuration).

## 6. Scattering order, prob and max_hits

Each item in `scene.scattering[]` is a successive encounter with another crystal. Its `entries` mix crystal populations for that encounter. The current layer's `prob` is the probability of continuing to the next layer **after** scattering: `[0]` gives single scattering, `[1,0]` selects two encounters, and `[0.5,0]` mixes rays leaving after one and two. Set the final layer's `prob` to 0. **+ Layer** adds an encounter; **+ Crystal** adds a population within one encounter.

`max_hits` caps face interactions **inside each crystal**, including entry, and resets for the next crystal. It does not set the number of crystals encountered. More layers and more internal paths can cost more and make faint features harder to sample. [Recipe 3](04-recipes.md#recipe-3--44-parhelia-from-multiple-scattering) isolates an efficient two-layer example. **Lamp currently uses only the first layer and ignores continuation probabilities**; see the [GUI Scene limits](../gui/gui-guide.md#scene).

## 7. Ray count and noise

`scene.ray_num` is the **total budget across wavelengths**, not a per-band budget. `--rays 50K` is a quick check; `--rays 5M` is a useful next step. More rays reduce random speckles but cannot fix a wrong orientation, an excluding filter or an off-screen feature. As a rough Monte Carlo guide, four times as many samples halve noise; rare paths may still need many more samples.

In the GUI, **Rays(M)** is millions of rays, **Continue** adds another budget to the current data, and **Run** restarts. Infinite rays requires **Stop**. A larger output resolution spreads the same samples over more pixels. Start small and raise the budget after the geometry is right.

## 8. Choose among the 11 lens projections

Projection maps sky directions to pixels; it changes the shape on the image, not the simulated halo. For ordinary lenses, FOV is the full angular field across the image's **short edge**, not the diagonal. Begin with equidistant fisheye to inspect angular structure, or linear to compare with a conventional photograph.

| `lens.type` | When to use it |
| --- | --- |
| `linear` | Rectilinear photographic view; straight lines stay straight, edges stretch at wide FOV. |
| `fisheye_equidistant` | Radius proportional to angular distance from the lens centre; convenient for reading angles. |
| `fisheye_equal_area` | Equal sky solid angles occupy equal image areas; useful wide-sky overview. |
| `fisheye_stereographic` | Preserves local angles; useful for comparing arc intersections, with strong edge expansion. |
| `fisheye_orthographic` | Compact hemisphere disk, at most 180°; compresses the rim strongly. |
| `dual_fisheye_equidistant` | Two equidistant disks for a whole-sky overview. |
| `dual_fisheye_equal_area` | Two equal-area disks for a whole-sky overview. |
| `dual_fisheye_stereographic` | Two stereographic disks for a whole-sky overview. |
| `dual_fisheye_orthographic` | Two orthographic hemisphere disks covering the whole sky. |
| `rectangular` | Full-sky longitude/latitude map; convenient for panoramas, distorted near the poles. |
| `globe` | Sky on a globe; useful for spatial relationships and inspecting the far side with Back fade. |

Dual fisheyes and rectangular are always full sky and ignore FOV. Globe has its own camera controls. Orthographic disk rims crowd features together; a feature's pixel distance is not generally its angular distance. Use angular overlays. For FOV limits and lens-specific controls, see [lens reference](../configuration.md#lens-lens-configuration).


Compare the same column scene through five lenses, all at 100° FOV and 600×600. These are direct CLI outputs from [lens-comparison.json](../figs/configs/lens-comparison.json) and [lens-orthographic.json](../figs/configs/lens-orthographic.json), 5M rays, CPU seed 7. The optical feature stays the same while its pixel position and curvature change.

| Linear | Equidistant | Equal area |
| --- | --- | --- |
| ![Linear projection](../figs/lens-linear.jpg) | ![Equidistant projection](../figs/lens-equidistant.jpg) | ![Equal-area projection](../figs/lens-equal-area.jpg) |

| Stereographic | Orthographic |
| --- | --- |
| ![Stereographic projection](../figs/lens-stereographic.jpg) | ![Orthographic projection](../figs/lens-orthographic.jpg) |

## 9. Visibility and hemispheres

`visible: "upper"` keeps directions above the observer's horizon, `"lower"` below, and `"full"` both. A black band can therefore be a visibility mask, rather than missing rays. **Front** is a separate camera-facing selection; the observer's horizon and camera's front are different cuts. Full-sky GUI lenses disable some ordinary view/visibility controls; see the [View reference](../gui/gui-guide.md#view).

Start with Full while finding a feature, then choose the desired hemisphere and framing. A sky colour is a display background, not extra scattered light.

## 10. Exposure: EV and ev_mode

Exposure changes displayed brightness after tracing. **EV +1 doubles** halo intensity, EV −1 halves it; JSON `intensity_factor` is `2^EV` (EV 0 → 1). Increasing EV can reveal a faint feature but also saturate colour and amplify noise. It cannot create light that no sampled path delivered.

`ev_mode: "relative"` meters the scene's sky brightness for a usable preview; changing the view does not re-meter it. `"absolute"` normalises against emitted source energy for controlled comparisons. Keep lens/FOV/resolution and exposure settings matched when comparing physical brightness. Start with relative; use absolute deliberately. See [render fields](../configuration.md#render-render-configuration) for exact semantics.

## 11. Filters and face-number notation

A filter keeps or excludes selected ray paths. Defining one in top-level `filter` does nothing until a scattering entry refers to its `id`. Start without filters, then isolate a mechanism when needed. Filtering can make a picture dimmer and noisier by accepting fewer paths.

For a hexagonal prism, basal faces are **1 and 2** and the six side faces are **3–8**. `3-5` lists successive face encounters: enter side 3, leave side 5, a 60° prism refraction. It is not a range of faces. Longer sequences include intermediate encounters, which can involve reflection. `(3-5) -> (3-5)` means that path in two successive crystals. A raypath filter with `symmetry: "PBD"` also accepts the configured symmetry equivalents, rather than one absolute face pair only. See [filter reference](../configuration.md#filter-filter-configuration) for symmetry flags, include/exclude rules and pyramid numbering.

## 12. Why 22° and 46°? Prism angle and minimum deviation

Two suitable side faces form a **60° optical prism**. Refraction bends light toward a minimum deviation near 22° for visible light in ice. Different entry angles generally deviate more; rays accumulate near the minimum, giving a sharp inner edge. Random crystal orientations spread that edge around the Sun into a ring; horizontal plates concentrate it into sun dogs.

A basal face and a side face form a **90° optical prism**, whose minimum deviation is near 46°. For a simple prism in air, the symmetric-path result is `δ_min = 2 asin(n sin(A/2)) − A`, where A is prism angle and n is ice's wavelength-dependent refractive index. Dispersion makes the red edge deviate less than the blue. These are approximate angular features, not exact pixel radii or guarantees for every orientation. Two successive 60° refractions in horizontal plates can form **44° parhelia**; this is a different mechanism from the 90° prism's 46° halo.

## 13. Street-lamp geometry

Sunlight is effectively parallel; a nearby lamp sends different incident directions to different crystal positions. Lamp halos therefore depend on the **lamp–crystal–eye triangle**, not just a solar angular ring moved onto a lamp.

Lamp `distance` is eye-to-lamp **slant distance in metres**, `altitude` its angle above the eye's horizon, and `radius` its physical emitting radius. `range` limits crystal-to-eye distance (0 unlimited); `z_min` / `z_max` bound crystals vertically relative to the eye. GUI Lamp Scene uses heights above ground and converts them when exporting JSON. Extinction attenuates the total lamp–crystal–eye path: JSON uses /m, GUI uses /km (0.001 /m = 1 /km). A beam changes illuminated geometry; it is not itself a distance limit.

Open [Recipe 4](04-recipes.md#recipe-4--street-lamp-halo), start with Omni and inspect **Lamp Scene (3D)...**. A 22° overlay is only a measuring reference for this geometry. See [finite-distance lamp fields](../configuration.md#finite-distance-lamp-type-lamp).

## Next steps

[Recipes](04-recipes.md) · [FAQ](05-faq.md) · [GUI guide](../gui/gui-guide.md)
