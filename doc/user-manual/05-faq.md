[中文版](05-faq_zh.md)

<a id="faq-defaults-and-known-limitations"></a>
<a id="2-ray_num--wavelength-semantics--what-does-ray-count-really-mean"></a>

# FAQ, Defaults, and Troubleshooting

Use this chapter when a first run surprises you. For parameter explanations, start with [Understanding Parameters](03-understanding-parameters.md); exact defaults and limits remain in the [configuration reference](../configuration.md).

## 1. Default config quick reference

The [configuration reference](../configuration.md) is the single authority for fields, required conditions and defaults. This runnable Sun skeleton needs all four top-level sections: `crystal`, `filter`, `scene` and `render`. Keep `"filter": []` even when no filters are used.

```json
{
  "crystal": [{ "id": 1, "type": "prism", "shape": { "height": 1.2 } }],
  "filter": [],
  "scene": {
    "ray_num": 1000000,
    "max_hits": 7,
    "light_source": { "type": "sun", "altitude": 20, "spectrum": "D65" },
    "scattering": [{ "prob": 0, "entries": [{ "crystal": 1 }] }]
  },
  "render": [{ "id": 1, "resolution": [800, 800] }]
}
```

This skeleton omits `axis`, fixing the crystal at `zenith=0, azimuth=0, roll=0` rather than randomizing it. `max_hits` limits face interactions within each crystal (1–64). Lamp sources have different required geometry and medium fields; see [finite-distance lamp](../configuration.md#finite-distance-lamp-type-lamp).

Two common differences between hand-written JSON and GUI factory defaults follow. Saved personal defaults can further override the GUI values.

| Field | When omitted from JSON | New GUI document at factory settings |
|-------|------------------------|--------------------------------------|
| `scene.ray_allocation` | `"proportional"` | `"adaptive"` |
| `scene.light_source.diameter` (Sun) | `0` (point source) | `0.5` (degrees) |

## 2. Ray count and spectrum

`ray_num` is the total ray budget across wavelengths. Adding discrete bands spreads that budget among more bands; it does not multiply it. Per-band samples become fewer, so colour noise can increase. Standard illuminants such as D65 also use the total budget. Start with `--rays 50K`, then raise it after checking geometry.

For an explanation of noise, weights and exposure, see [Understanding Parameters](03-understanding-parameters.md). The exact allocation, rounding and migration semantics live in the [configuration reference](../configuration.md#scene-scene-configuration), rather than a second copy here.

## 3. GUI vs JSON capabilities

The GUI wraps the same engine as the CLI but is **not a complete superset** of JSON config. Some things are JSON-only; others are GUI-only and not persisted.

| Feature | GUI | JSON / CLI | Notes |
|---------|-----|------------|-------|
| Multiple `render` entries | ❌ (only one preview) | ✅ | A JSON config can declare up to **4** `render: [...]` entries; CLI emits one image per entry. |
| Multi-layer scattering (≥ 2 `scattering` entries) | ✅ | ✅ | The GUI's `+ Layer` control edits the same ordered layer model that JSON stores in `scene.scattering`. |
| Finite-distance lamp | ✅ (Light Source → Lamp; Lamp Scene (3D) tool) | ✅ (`scene.light_source.type: "lamp"`) | **Current limits:** first scattering layer only; continuation probabilities ignored. GUI add/delete-layer and all Prob. controls are disabled; later layers are visible but read-only. Layers, links and probabilities remain stored for returning to Sun. Participating orientations need continuous azimuth; near overhead/underfoot, zenith and roll must also be continuous. Active-layer direction filters are unsupported; GUI import also refuses filters its editor cannot represent. Lamp supports Analyze path discovery and the read-only **Lamp Outline** (since v5.2.3). **Path Inspector**, Fiber, Profile, Blur, u-Sphere and Path Density remain Sun-only; Lamp Outline is a geometric reference, not a brightness map. A narrow downward beam can remove plate refraction (try Omni); an equal-height point lamp has known sampling degeneracy, so darkness need not mean zero physical light. Unfiltered direct-through light can dominate or leak into the image (use a raypath filter). See [GUI Scene](../gui/gui-guide.md#scene) and [lamp configuration](../configuration.md#finite-distance-lamp-type-lamp). |
| Lens projection switch | ✅ (Right Panel → View → Lens Type) | ✅ (`render[].lens.type`) | GUI re-projects on the fly; JSON sets it once per render entry. |
| Overlay grid / circles / reference points | ✅ (live) | ✅ (`render[].grid`) | Both sides draw overlays. The GUI saves overlay switches, colours and circle angle lists into `.lmc`; grid spacing adapts to the FOV. **Save ▶ Config JSON...** exports them as `render[].grid`, which the CLI draws (since v4.18). Opening JSON in the GUI **ignores `render[].grid`**, reports this and keeps the current overlay settings. See [`../configuration.md`](../configuration.md) "grid". |
| Crystal preview style (Wireframe / Hidden Line / X-Ray / Shaded) | ✅ (Edit Entry → preview style selector) | ❌ | Pure GUI state; not part of the simulation. |
| Save/load `.lmc` | ✅ | ❌ | `.lmc` is the GUI's binary project container (JSON document state plus an optional preview payload). Export **Config JSON** for the CLI. |

Rule of thumb: **interactive exploration** in the GUI, **batch / reproducible runs** via JSON + CLI.

## 4. Field-naming caveats

A few JSON fields exist in the schema for forward compatibility but are not active in the current build. They are accepted by the parser and ignored by the engine, so they will not error — they just have no effect:

- `render[].grid[*].width` — every grid entry's `width` is read, validated and round-tripped but changes no pixel; a line's thickness is derived from the projection (see [`../configuration.md`](../configuration.md) "What the four line families draw, and what they ignore"). The `grid` block itself IS rendered by the CLI — it used to be listed here as GUI-only, which stopped being true in v4.18.
- Shape distributions and `sync_group` are active engine inputs. Their supported forms and geometric boundary behavior are documented under `crystal[].shape` in [`../configuration.md`](../configuration.md).

If you hit "I set X in the JSON and nothing happened", check this list first, then [`../configuration.md`](../configuration.md), then file an issue.

## 5. Where do output files go?

- CLI: into the directory passed via `-o <dir>` (created if missing; default: current working directory). For JPG/PNG, one image per `render` entry is named `img_<render-id padded to two digits>.<format>` — for example `img_01.jpg`. `--format npy` instead writes `img_XX.npy` plus an `img_XX.json` metadata sidecar per renderer; a configured color composite remains an image file.
- GUI: rendered images stay in memory until you choose **Save ▶ Screenshot...** (or one of the panorama exports). The GUI never writes a rendered image on its own.

<a id="6-my-halo-looks-faint--noisy--wrong--checklist"></a>

<a id="6-troubleshooting"></a>
## 6. Troubleshooting

Work from the smallest reproducible scene. Run the [CPU smoke test](01-install.md#3-smoke-test) before changing several settings.

| Symptom | Check and action |
| --- | --- |
| Download will not launch / missing DLL | Fully extract the official package, retain its libraries, and install the Windows VC++ x64 runtime. Windows SmartScreen may require More info → Run anyway for the unsigned official package; managed policy may require administrator help. See [installation](01-install.md#2-first-launch). |
| CLI works, GUI fails at startup | A CPU CLI run does not test OpenGL. Check desktop session and OpenGL 3.3 Core driver in [system requirements](../system-requirements.md). Linux ARM64 has no packaged GUI. |
| Config load fails with an error code | Read the accompanying field-path diagnostic. Compare with `examples/quickstart.json`; keep top-level `crystal`, `filter`, `scene`, `render`, render `id`/`resolution`, and each layer's `prob`/`entries`. Use the [schema and validation reference](../configuration.md). |
| Warning about declared but unbound filters | Defining a filter does not use it. Bind its ID in the intended scattering entry, or remove an unused definition. Inspect the layer before assuming filtering took effect. |
| Editing a crystal changes nothing | Check which crystal ID the active layer references and that the card is enabled with nonzero Weight. Then Run again; the old preview is not new physical data. |
| CLI keeps running / no final image yet | Check for infinite rays or an unexpectedly large budget. Re-run with `--rays 50K`; use finite budgets for unattended work. Long renders may save intermediate images. |
| Empty picture or missing lower part | Check camera direction, lens/FOV, Visibility and Front, then filters. Point at the Sun and try Full visibility. For Lamp start with Omni and valid crystal-layer bounds; see [Lamp limits](../gui/gui-guide.md#scene). |
| Spots when you expected a ring | Check `axis`: omitted JSON orientation is fixed at zero. Use Random or the explicit isotropic recipe. Plate orientation produces sun dogs. |
| Faint or clipped colours | Adjust EV; relative/absolute exposure both normalise samples rather than simply brightening with ray count. Lower EV for clipped white regions. See [exposure concepts](03-understanding-parameters.md#10-exposure-ev-and-ev_mode). |
| Speckled image | Increase rays or Continue in the GUI; do not use exposure as a noise control. Adaptive allocation may help mixed populations; see `ray_allocation` in the [configuration reference](../configuration.md). |
| Use GPU absent / actual backend is CPU | CPU is sufficient. Check [GPU requirements and fallback](../system-requirements.md#optional-gpu-tracing); available hardware alone does not make every scene GPU-compatible. |
| Old project preview cannot change exposure correctly | See [cache capabilities and Run-then-Save recovery](../gui/gui-guide.md#project-file-format-lmc). Keep the original file until you have checked the reopened result. |

Still stuck? Re-run a short CLI case with `-d` and inspect batch diagnostics such as `ConsumeData: batch rays=... outgoing=...` or `0-exit batch`. `-v` selects VERBOSE and may add only a startup confirmation for an ordinary Sun run. In the GUI open **Log** and use [Diagnostics Report](../gui/gui-guide.md#diagnostics-report). File an [issue](https://github.com/LoveDaisy/Lumice/issues) with version/package name, OS, reproduction steps, config, expected/actual image, actual backend and relevant logs. Remove personal paths or private files before sharing.

## 7. The interface is too small (or too large) — can I change the text size?

Yes. Open **Settings** from the top bar and pick a **UI scale** under `Application preferences`:
75% to 200%, applied to the whole interface — text, controls and panels — the moment you choose it.
Press **Save as my defaults** to keep it for every later start. The display's own scaling (a
Windows 125% / 150% setting, a Retina screen) is detected automatically and is not part of this
number, so 100% already means "as large as the rest of your desktop"; the multiplier is for going
beyond that.

## Further reading

- Full schema → [`../configuration.md`](../configuration.md)
- Coordinate convention (altitude / zenith / azimuth signs) → [`../coordinate-convention.md`](../geometry/coordinate-convention.md)
- Performance tuning → [`../performance-testing.md`](../testing/performance-testing.md)
- GUI panel reference → [`../gui-guide.md`](../gui/gui-guide.md)
- C API for embedding → [`../c_api.md`](../interfaces/c_api.md)
