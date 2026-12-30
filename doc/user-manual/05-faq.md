[中文版](05-faq_zh.md)

# FAQ, Defaults, and Known Limitations

A grab bag of "things that surprise new users". Skim the headings and dive into whichever matches your question.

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

## 2. `ray_num` × wavelength semantics — what does "ray count" really mean?

**Short answer**: `ray_num` is the **total** ray budget across every wavelength in the spectrum, discrete or illuminant alike — not a per-wavelength count. (This is a migrated semantics: earlier the field meant *rays per discrete wavelength*, so a 9-band spectrum silently multiplied the traced total by 9; see [`../configuration.md`](../configuration.md) for the migration note and history.)

**Why this matters**: because `ray_num` is the total, adding bands to a discrete spectrum does **not** make a run slower at the same `ray_num` — the same total is spread across however many bands the spectrum has. What it does change is per-band noise: more bands means fewer rays land in each one, so a 9-band scene looks grainier than a 1-band scene at the same `ray_num`, even though both cost about the same wall-clock time. Raise `ray_num` when you add bands if you want to keep each band's own sample count.

**Source-anchored evidence** (`src/server/ray_num_semantics.hpp`, the single place this division happens — called from `ServerImpl::GenerateScene` in `src/server/server.cpp` before any batch reaches the simulator):

```cpp
// Per-wavelength ray budget from the total-across-wavelengths ray_num.
// n_wl <= 1 (illuminant / single wavelength) is the identity. For discrete spectra the
// per-wavelength count is ceil(total / n_wl) so at least `total` rays are traced overall.
inline std::size_t PerWavelengthRayNum(std::size_t total, std::size_t n_wl) {
  if (n_wl <= 1)
    return total;
  return (total + n_wl - 1) / n_wl;  // ceil
}
```

So both spectrum modes have the same cost profile — `ray_num` is the total either way:

- **Discrete spectrum** (`spectrum: [{wavelength, weight}, ...]`): cost ≈ `ray_num` (the ceiling division spreads it evenly across the N bands; the actual simulated total is `⌈ray_num/N⌉ × N ≥ ray_num`, a small overshoot). The bundled `examples/config_example.json` sets `ray_num` to `4.5e8` (`450000000`) for its 9-band spectrum — ~5×10⁷ rays per band.
- **Standard illuminant** (`spectrum: "D65"`, `"D50"`, …): cost ≈ `ray_num`. Each physics batch samples a wavelength uniformly over `[380, 780)` nm, then applies the SPD as the ray's energy weight (`n_wl = 1`, so the division above is the identity).

**Practical advice**:

- First run? `ray_num=1e6` + a single wavelength (`[{"wavelength": 550, "weight": 1.0}]`) finishes in seconds.
- Need a low-noise final image with the full discrete spectrum? `ray_num=4.5e8` or higher (the bundled example's value, ~5×10⁷ per band on its 9-band spectrum) is the usual recipe.
- Need a continuous live preview in the GUI? Set `ray_num: "infinite"` and stop manually.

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

## 6. "My halo looks faint / noisy / wrong" — checklist

1. **Faint?** First distinguish brightness from noise. In the default `relative` EV mode, adding rays should stabilize the image rather than systematically brighten it; raise EV if the exposure is too low. `absolute` mode also normalizes by emitted energy: more rays improve coverage and reduce noise, rather than systematically increasing mean brightness. Sparse samples can still make a faint feature hard to see in either mode.
2. **Noisy?** Increase `scene.ray_num`, or narrow the wavelength band if the colour fringing dominates. If one halo's edge is rougher than the rest of the image (a faint halo next to bright ones), make sure `scene.ray_allocation` is `"adaptive"` — in the GUI that is Settings' `sim.ray_allocation`, default `adaptive`, switchable to `proportional`.
3. **No halo at all?** Verify the camera points at the sun: set `render[].view.elevation` ≈ `scene.light_source.altitude` and `view.azimuth` ≈ `light_source.azimuth`.
4. **Wrong shape?** Check `crystal[].axis` — random orientation gives circles; oriented plates give arcs and spots.
5. **Still stuck?** Re-run with `-d` and inspect batch diagnostics such as `ConsumeData: batch rays=... outgoing=...` or `0-exit batch`. `-v` selects VERBOSE; ordinary Sun runs may show only its startup confirmation beyond the default logs.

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
