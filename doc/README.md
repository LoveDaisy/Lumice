[中文版](README_zh.md)

# Documentation Index

Lumice documentation is organized by audience and topic. Start with the user manual for product use, the architecture and developer guides for contribution, or the topic collections for subsystem details.

## Start Here

### Users

- [System requirements and GPU options](system-requirements.md): downloads, supported platforms, and runtimes
- [User manual](user-manual/00-overview.md): download and installation, GUI and CLI quickstarts, concepts, recipes, FAQ and raypath analysis

Start here: [Get & Install](user-manual/01-install.md) → [GUI Quickstart](user-manual/02-gui-quickstart.md) → [Understanding Parameters](user-manual/03-understanding-parameters.md) → [Recipes](user-manual/04-recipes.md) → [FAQ](user-manual/05-faq.md). The manual uses prebuilt packages and bundled examples; source builds are optional.
- [Configuration reference](configuration.md): JSON configuration fields, defaults, and validation
- [GUI guide](gui/gui-guide.md): application workflow, previews, and `.lmc` project files
- [C API reference](interfaces/c_api.md): engine API usage, errors, ownership, and integration

### Contributors

- [System architecture](architecture.md): modules, dependencies, and data flow
- [Developer guide](developer-guide.md): setup, coding conventions, testing, and debugging
- [Testing architecture](testing/testing-architecture.md): test layers, ownership, scope, and comparison rulers
- [Offline MC verification](testing/mc-verification.md): exact display/anchor hooks, CUDA SASS and angular/support oracles
- [Environment-variable policy](env-var-policy.md): decision gate and ownership rules for environment knobs
- [Contributing guide](../CONTRIBUTING.md): branches, pull requests, releases, and contributor workflow

## Topic Collections

### Geometry

Coordinate conventions, crystal representation, orientation sampling, numerical predicates, and geometry-randomization behavior:

- [Coordinate convention](geometry/coordinate-convention.md) ([中文](geometry/coordinate-convention_zh.md))
- [Crystal geometry representation](geometry/crystal-geometry-representation.md)
- [Crystal orientation sampling](geometry/crystal-orientation-sampling.md) ([中文](geometry/crystal-orientation-sampling_zh.md))
- [Geometry randomization performance](geometry/geometry-randomization-perf.md)
- [Geometry randomization value and measurement](geometry/geometry-randomization-value-and-measurement.md)
- [Near-pole area-measure sampling](geometry/near-pole-area-measure-sampling.md)
- [Numerical robustness](geometry/numerical-robustness.md)
- [MC sampling numerical boundaries](geometry/mc-sampling-numerical-boundaries.md)

### GUI

GUI usage, state ownership, lifecycle, layout history, and visual language:

- [GUI guide](gui/gui-guide.md) ([中文](gui/gui-guide_zh.md))
- [Colors workspace and shortcuts](gui/colors-interaction.md) · [Assignment and compositing](gui/colors-design.md) (Chinese)
- [Custom spectrum and raypath color](gui/gui-custom-spectrum-and-raypath-color.md)
- [GUI preview lifecycle architecture](gui/gui-preview-lifecycle-architecture.md)
- [GUI state governance](gui/gui-state-governance.md)
- [GUI visual language](gui/gui-visual-language.md)
- [Shared GUI components and bare-ImGui gate](gui/gui-components.md) ([中文](gui/gui-components_zh.md))
- [GUI layout architecture and disposition](gui/gui-layout-architecture.md)

### Raypath and Analyze

Retained MC path discovery, literal-path Analyze v2, filtering and symmetry:

- [Analyze v2 theory and architecture](analytic/analyze-v2-theory-and-architecture.md)
- [Rank-one collapsed curves and their fibers](analytic/collapsed-fibration.md)
- [Analyze interaction contract](gui/analyze-interaction-contract.md)
- [Path Inspector](gui/path-inspector.md)
- [Two-dimensional non-caustic bright ribbons](analytic/non-caustic-bright-ribbons.md)
- [Raypath and ray-segment architecture](raypath/raypath-rayseg-architecture.md)
- [Filter architecture](raypath/filter-architecture.md) ([中文](raypath/filter-architecture_zh.md))
- [Raypath symmetry](raypath/raypath-symmetry.md) ([中文](raypath/raypath-symmetry.zh.md))
- [Operator-equivalent raypaths](raypath/equivalent-raypaths.md)
- [Crystal element algebra](raypath/raypath-elements.md) ([中文](raypath/raypath-elements.zh.md))
- [Raypath analysis history](raypath/raypath-analysis.md) (not the current API contract)

The legacy raypath module, `lumice_raypath.h`, restricted-family rank primitive and
`raypath` CLI are retired. Their [diagnostic design](archive/diagnostic-pipeline.md),
[typed results](archive/typed-results.md), [CLI schemas](archive/raypath-cli-output.md)
and related records in `archive/` are historical evidence, not active requirements.
The retained CLI is `Lumice analyze`; deterministic v2 queries use `lumice_analyze.h`.

### Rendering

Accumulation, exposure, projection overlays, and screen/print display models:

- [Accumulator–consumer architecture](rendering/accumulator-consumer-architecture.md)
- [Adaptive brightness](rendering/adaptive-brightness.md) ([中文](rendering/adaptive-brightness.zh.md))
- [EV pipeline architecture](rendering/ev-pipeline-architecture.md)
- [Overlay label placement](rendering/overlay-label-placement.md)
- [Print-mode subtractive ink](rendering/print-mode-subtractive-ink.md)

### Backends

The host/device seam and the verified GPU execution architecture:

- [TraceBackend seam design](backends/seam-design.md)
- [Trace-backend frame lifecycle](backends/trace-backend-frame-lifecycle.md)
- [GPU single-engine implementation](backends/gpu-single-engine-implementation.md)
- [GPU route history](backends/gpu-route-history.md)

### Testing

Test organization, performance measurement, reference machines, and remote verification workflows:

- [Testing architecture](testing/testing-architecture.md) ([中文](testing/testing-architecture_zh.md))
- [Performance testing](testing/performance-testing.md) ([中文](testing/performance-testing_zh.md))
- [Verification machines](testing/machines.md)
- [Remote CUDA build and testing](testing/gpu-remote-cuda-build-testing.md)
- [Windows remote testing](testing/windows-remote-testing.md) ([中文](testing/windows-remote-testing_zh.md))
- [XYZ statistics tool](testing/xyz-stats-tool.md)

### Interfaces

Published C surfaces, lifecycle rules, package boundaries, web-data contracts, and product-line decisions:

- [C API reference](interfaces/c_api.md) ([中文](interfaces/c_api_zh.md))
- [C API lifecycle architecture](interfaces/capi-lifecycle-architecture.md)
- [Analytic API](interfaces/analytic-api.md)
- [API layering and product lines](interfaces/api-layering-and-product-lines.md)
- [LOC history tooling and web-data interface](interfaces/loc-history-web-data.md)
- [Static site build and staging contract](interfaces/site-build-contract.md)

## Other Collections

- [`user-manual/`](user-manual/00-overview.md): task-oriented product documentation
- `research/`: research records that retain their original status and scope
  - [Inverse-rendering research](research/inverse-rendering.md) ([中文](research/inverse-rendering_zh.md))
  - [Beam-tracing research](research/beam-tracing.md) ([中文](research/beam-tracing_zh.md))
- [`cases/`](cases/raypath-analysis-cases.md): registered raypath-analysis case corpus
- [`prototypes/`](prototypes/analyze-workspace.html): interactive design prototypes
- [`api/`](api/html/): Doxygen output; generate it locally with `doxygen .doxygen-config`
- [`figs/`](figs/): shared documentation images

## Root Documents

The `doc/` root is reserved for entry points and cross-topic references:

- [Documentation index](README.md) ([中文](README_zh.md))
- [System architecture](architecture.md) ([中文](architecture_zh.md))
- [Configuration reference](configuration.md) ([中文](configuration_zh.md))
- [Developer guide](developer-guide.md) ([中文](developer-guide_zh.md))
- [System requirements and GPU options](system-requirements.md)
- [Environment-variable policy](env-var-policy.md)

## Language and Generated Documentation

English is the default language. Documents with `_zh.md` or `.zh.md` suffixes are Chinese partners where one exists; not every specialist design record is bilingual. Source comments and generated API documentation are in English.

Generate the Doxygen documentation from the repository root:

```bash
doxygen .doxygen-config
```

The generated output remains under `doc/api/html/`.

## Project Links

- [Project README](../README.md)
- [Project README in Chinese](../README_zh.md)
- [Example configuration](../examples/config_example.json)
