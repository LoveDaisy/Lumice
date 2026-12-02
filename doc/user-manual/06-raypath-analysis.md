[中文版](06-raypath-analysis_zh.md)

# Raypath Analysis and Path Inspector

Analyze separates two questions: **which paths contribute light to this scene or sky
region**, and **what one literal path does at a chosen pose or sky direction**.
MC discovery answers the first; the Analyze v2 Inspector answers the second.

## Discover contributing paths

Switch the top bar from **Render** to **Analyze**. The workspace shares the scene
document with Render; its main picture is the MC preview, not a diagnostic raster.
Choose **Whole sky** or a **Point** cone, then explicitly start Analyze. Stop ends
the discovery run; selecting a row or opening the Inspector does not start one.

The AnalysisList presents path identity, energy share, cumulative share and uncertainty.
P/B/D grouping merges physically equivalent paths; it does not change their total
energy. The filter editor's similarly named bits mean label equivalence, which can
cover more paths on a restricted crystal or orientation law.

Use **Export CSV** for the presenter's rows. **Exclude** writes a selected eligible
path's filter through the shared scene document; it is not a new analytic query.
Pending, stale, stopped, partial and unavailable results remain distinct; a displayed
result must not be read as a measurement of a later edited scene.

## Inspect one literal path

Select a row, read its compact path/decomposition summary and press **Inspect Path**.
The single Inspector window uses one shared arc/sky cursor across its views:

- **Sky Map**: native Family / Caustic / Collapsed / Fiber curves and available local
  blur/chromatic information. Layer switches change drawing and picks, not physics.
- **u-Sphere**: currently an explicit placeholder, not evidence of empty support.
- **3D Crystal & Ray Trace**: the selected pose's recovered contacts and directions.
  A refused recovery does not produce an approximate replacement ray.
- **1D Physical Profile**: native curve/Fiber-node density, area, transmission and the
  applicable geometric factor, with named axes and unavailable stretches left as gaps.
- **Controls & Structured Readouts**: skeleton, display/query choices and qualified
  current-node facts, not a second physics implementation.

The Inspector queries a **literal path**, not the MC row's physical-class sum.
Changing a reference skeleton does not change the actual axis density. The BandSum
map has its own single-path physical units and is not the D65 render or a display
exposure. Pinned, truncated, refused and partial answers retain their qualifications;
rank-zero answers retain total power as well as placement information.

Wide and Compact show the same result and cursor. Closing the window, changing tabs,
or moving its camera is not a discovery run. Replacing a document/path invalidates
older query intents; cancellation and revision fences prevent stale adoption.

## Command line and integration

`Lumice analyze` retains CPU Monte Carlo discovery and CSV output:

```bash
Lumice analyze -f config.json --roi cone --center 43,0 --radius 2 --csv out.csv
Lumice analyze -f config.json --symmetry none --rays 5M --seed 7
```

The CLI additionally supports `--roi frame`; see the [CLI quickstart](03-cli-quickstart.md)
for budgets, record capacity and reproducibility. `render` and `benchmark` also remain.
The former `raypath` survey/point/probe/report CLI is retired without an alias.
Deterministic C integrations use `lumice_analyze.h`, not the removed `lumice_raypath.h`.

## Further reading

- [Current interaction contract](../gui/analyze-interaction-contract.md)
- [Inspector runtime, measures and views](../gui/path-inspector.md)
- [C API reference](../interfaces/c_api.md)
- [Filter and physical-grouping symmetry](../raypath/raypath-symmetry.md)
- [Historical v1 user guide](../archive/raypath-analysis-guide-v1.md) — retired instructions only
