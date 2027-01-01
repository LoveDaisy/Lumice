[中文版](00-overview_zh.md)

<a id="user-journeys"></a>
<a id="what-this-manual-is-not"></a>
<a id="conventions-in-this-manual"></a>
<a id="further-reading"></a>

# Lumice User Manual — Overview

Lumice traces light through ice crystals to reproduce solar and nearby-lamp halos. Start with a prebuilt download; no compiler or Python installation is needed to use it.

## Choose your path

1. [Get & Install Lumice](01-install.md): download, extract, launch and check the bundled example. Check [system requirements and GPU options](../system-requirements.md) before downloading.
2. [GUI Quickstart](02-gui-quickstart.md): Run the default scene, read the preview, change a crystal and save your work. For scripts or a headless machine, take the [CLI Quickstart](03-cli-quickstart.md) instead.
3. [Understanding Parameters](03-understanding-parameters.md): connect the controls to crystal physics, sampling and image projection.
4. [Recipes](04-recipes.md): reproduce a 22° halo, sun dogs, double-scattering 44° parhelia and a street-lamp halo.
5. [FAQ and troubleshooting](05-faq.md): recover from startup, configuration and rendering problems.

## Go further

- [Raypath Analysis and Path Inspector](06-raypath-analysis.md): investigate which light paths make a feature.
- [GUI guide](../gui/gui-guide.md): detailed controls, colour diagnostics, angular-distance picking, project caches and [Configuration Summary](../gui/gui-guide.md#configuration-summary).
- [Configuration reference](../configuration.md): the authority for JSON fields, required conditions, limits and defaults.
- [Technical documentation index](../README.md): coordinate conventions, APIs, development and performance.

## Command conventions

Unless a section says otherwise, commands run in the **extracted release folder**, beside `Lumice` and the bundled `examples/`. macOS/Linux use `./Lumice`; Windows PowerShell uses `.\Lumice.exe`. Relative config paths are resolved from that working directory. The output directory is created automatically.

Source builders can substitute `./build/cmake_install/static/Lumice` from the repository root. Build instructions are a [secondary installation path](01-install.md#build-from-source).
