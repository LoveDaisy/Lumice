[中文版](03-cli-quickstart_zh.md)

# CLI Quickstart

This chapter shows how to run Lumice from the command line — useful for batch jobs, CI, headless servers, and reproducible recipes.

> **Prerequisite**: `build/cmake_install/static/Lumice` exists. If not, see [`01-install.md`](01-install.md).

## 1. Basic invocation

The minimal call is:

```bash
./build/cmake_install/static/Lumice -f examples/config_example.json
```

This writes JPEG output(s) to the current working directory. To pick an output directory (created along with missing parents if needed):

```bash
./build/cmake_install/static/Lumice -f examples/config_example.json -o /tmp/lumice-out
```

![Lumice startup](../figs/cli_screenshot_01.jpg)

## 2. Reading the output

After the run, the output directory contains one image per render entry in your config. The bundled example defines four render entries, so you get four files:

| File | Lens / view | Notes |
|------|-------------|-------|
| `img_01.jpg` | Linear, `f: 14` | 1920 × 1080; elevation 20°, azimuth −10°; vertical lens shift 200 px |
| `img_02.jpg` | Dual equal-area fisheye, full sky | 2048 × 1024; `fov` is ignored for dual lenses |
| `img_03.jpg` | Linear, FOV 40° | 1920 × 1080; elevation 30°, azimuth −50°; grid overlay |
| `img_04.jpg` | Equal-area fisheye, FOV 120° | 1920 × 1080; elevation 30° |

![Example output 1](../figs/example_img_01.jpg)
![Example output 2](../figs/example_img_02.jpg)
![Example output 3](../figs/example_img_03.jpg)
![Example output 4](../figs/example_img_04.jpg)

Each save pass also prints one `Stats:` line: `sim_rays` (traced rays), `crystals` (distinct sampled crystal geometries), `orientations` (sampled orientations), `backend` (actual tracing backend), and `fell_back` (whether the requested backend fell back). It contains neither elapsed time nor per-wavelength totals. Save the config and command alongside this line to reproduce the run.

Two streams, on purpose: the product lines — `Saved:` / `Stats:` here, the `[BENCHMARK]` JSON of `benchmark`, the CSV of `analyze` — go to **stdout**, and every diagnostic log line (`-v` and the engine's own messages alike) goes to **stderr**. So `Lumice -f config.json -o out 2>/dev/null` prints exactly the product lines, and `> run.log 2>&1` keeps both together when you want the receipt and the log in one file. The CLI and the GUI app's own log lines (`GUI_LOG_*`) both go to stderr — there is no product output on the GUI's stdout for a log line to compete with.

## 3. Verbose and debug modes

```bash
./build/cmake_install/static/Lumice -f config.json -v   # verbose-level logs
./build/cmake_install/static/Lumice -f config.json -d   # debug-level logs
```

`-v` selects VERBOSE logging; an ordinary Sun run may add only the startup confirmation. `-d` selects DEBUG and includes simulator entry/exit and consumer batch diagnostics such as `ConsumeData: batch rays=... outgoing=...` and `0-exit batch`. Use `-d` when investigating batches that produce no outgoing rays.

An explicit flag confirms itself at startup: right after the version banner, `-v` prints one INFO line (`Log level set to verbose`) and `-d` prints `Log level set to debug`. A default run prints neither, so the presence of the line is itself the observable difference a flag makes beyond its level's own messages.

The Windows release launcher also accepts `--isa=baseline` and `--isa=x86-64-v3` before the engine starts, so these switches do not appear in the engine help below. Selection is automatic by default; use `Lumice.exe --isa=baseline -f config.json` to force the baseline engine. Force x86-64-v3 only on a CPU and OS that support it.

## 4. All flags at a glance

The CLI has three subcommands, `render`, `benchmark` and `analyze`. `render` is the default: `Lumice -f config.json` and `Lumice render -f config.json` are the same command, so every example above is a render. Each subcommand accepts only its own options; `Lumice <subcommand> -h` prints that subcommand's page.

The options below follow `Lumice -h`, with interface names and explanatory notes updated for this manual. Run `./build/cmake_install/static/Lumice <subcommand> -h` for the exact help text of your build:

```text
Usage: ./build/cmake_install/static/Lumice [render] -f <config_file> [options]
       ./build/cmake_install/static/Lumice benchmark -f <config_file> [options]
       ./build/cmake_install/static/Lumice analyze -f <config_file> [options]
       ./build/cmake_install/static/Lumice --version
       ./build/cmake_install/static/Lumice <subcommand> -h

Lumice — simulate ice halos by tracing rays through ice crystals.

Subcommands:
  render             Simulate and write halo images. This is the default when
                     no subcommand is given: `./build/cmake_install/static/Lumice -f ...` is a render.
  benchmark          Run a throughput benchmark and print [BENCHMARK] JSON
                     (`./build/cmake_install/static/Lumice benchmark -h` for its options)
  analyze            List the raypath chains that light a region of the sky, as CSV
                     (`./build/cmake_install/static/Lumice analyze -h` for its options)

Options for render (the default subcommand):
  -f <file>          Specify the configuration file (required)
  -o <dir>           Output directory (created if missing; default: current directory)
  --format <fmt>     Output format: jpg, png, or npy (default: jpg). npy writes each
                     renderer's unexposed linear XYZ accumulator as float32 (H, W, 3)
                     plus an img_XX.json sidecar with exposure scalars; a raypath-color
                     composite, when configured, is still written as jpg.
  --quality <1-100>  JPEG quality (default: 95, ignored for PNG and npy)
  --raw-normalization <raw|normalized>
                     With --format npy only: write the accumulator as-is (raw), or
                     multiplied by the absolute-mode exposure scale at intensity_factor 1
                     (normalized). Overrides raw_export.normalization in the config.
                     Default: raw.
  --seed <N>         Fix the simulation's random seed (a positive integer) so two runs
                     of the same config are the same run; this also sizes the pool to
                     one worker (a seeded run is single-threaded by contract).
                     Default: random.
  --backend <name>   Trace backend: auto, cpu, metal, or cuda (default: auto).
                     'auto' and 'cpu' both select the CPU route today; 'metal'
                     falls back to CPU if unavailable. The LUMICE_TRACE_BACKEND
                     env var, if set, still overrides this (debug/CI only).
  --workers <N>      Number of CPU simulation worker threads (default: automatic —
                     one per physical core on Linux/macOS, one per logical core on
                     Windows, each capped at a measured per-platform ceiling; an
                     explicit N is never capped).
                     Machine-dependent, so it is a command-line switch rather than
                     a config-file field: a config travels between machines and a
                     worker count should not travel with it. Ignored on a GPU route
                     (single engine).
  -v                 Verbose output (verbose-level logging)
  -d                 Debug output (debug level logging)
  -h, --help         Show this help message and exit

Examples:
  ./build/cmake_install/static/Lumice -f config.json
  ./build/cmake_install/static/Lumice -f config.json -o /tmp/output
  ./build/cmake_install/static/Lumice -f config.json --format png
  ./build/cmake_install/static/Lumice -f config.json --format npy --raw-normalization normalized
  ./build/cmake_install/static/Lumice -f config.json --quality 80
  ./build/cmake_install/static/Lumice -f config.json --seed 7
  ./build/cmake_install/static/Lumice -f config.json --backend metal
  ./build/cmake_install/static/Lumice -f config.json --workers 4
  ./build/cmake_install/static/Lumice -f config.json -v
  ./build/cmake_install/static/Lumice benchmark -f examples/bench_config.json
  ./build/cmake_install/static/Lumice analyze -f config.json --roi cone --center 43,0 --radius 2
```

`Lumice benchmark -h`:

```text
Usage: ./build/cmake_install/static/Lumice benchmark -f <config_file> [options]

Run a throughput benchmark and print [BENCHMARK] JSON. The legacy CPU route
runs a dual pass (single-worker + multi-worker → per-core and parallel-
efficiency data); a GPU route is single-engine, so it runs one steady pass
only (single/multi would not be parallel). The worker counts are part of the
measurement methodology, which is why there is no --workers here; nothing is
written to disk, which is why there is no -o.

Options:
  -f <file>          Specify the configuration file (required)
  --backend <name>   Trace backend: auto, cpu, metal, or cuda (default: auto).
                     'auto' and 'cpu' both select the CPU route today; 'metal'
                     falls back to CPU if unavailable. The LUMICE_TRACE_BACKEND
                     env var, if set, still overrides this (debug/CI only).
  -v                 Verbose output (verbose-level logging)
  -d                 Debug output (debug level logging)
  -h, --help         Show this help message and exit

Examples:
  ./build/cmake_install/static/Lumice benchmark -f examples/bench_config.json
  ./build/cmake_install/static/Lumice benchmark -f examples/bench_config.json --backend metal
```

`Lumice analyze -h` — the raypath analysis the GUI's Analyze workspace runs (see [`06-raypath-analysis.md`](06-raypath-analysis.md) for what the result means), from the command line, as the same CSV the workspace exports:

```text
Usage: ./build/cmake_install/static/Lumice analyze -f <config_file> [options]

Trace the scene and list the raypath chains that delivered energy into a region
of the sky, most energetic first, as CSV — the same file the GUI's Analyze
workspace exports. The config is the scene; the question asked of it is
given by the options below and never read from the config. The analysis always
traces on the CPU (the chain record exists on that route only).

Output: the CSV goes to stdout, or to --csv <path> instead (never both). A `#`
head names the region, the symmetry, the ray total and the export time; then
one row per chain: Raypath, Energy (% of the total), Cumulative %, +/- (the
row's 1/sqrt(count) relative noise, in %). Progress goes to stderr, one line per
second. Ctrl-C ends the run early and still writes the result accumulated so far
(exit 0) — which is how a scene whose ray_num is "infinite" is meant to be run.
With --csv the file is rewritten atomically every second, so it is complete at
any moment it is read.

Options:
  -f <file>          Specify the configuration file (required)
  --roi <region>     Which rays count: sky (every outgoing ray; default), frame (the
                     rays that land inside one of the config's render[] frames), or
                     cone (the rays within --radius of --center).
  --render-id <id>   frame only: the render[] entry whose lens / view / visible /
                     front / resolution define the frame (default: the first entry).
  --center <alt>,<az>
                     cone only (required): the cone's centre as the altitude and
                     azimuth, in degrees, of the sky point — azimuth measured as the
                     sun's is, so the sun sits at
                     --center <sun_altitude>,<sun_azimuth>.
  --radius <deg>     cone only (required): the cone's angular radius in degrees.
  --symmetry <spec>  Merge chains that are the same path up to crystal symmetry when
                     listing: any combination of P, B, D (case-insensitive) or
                     `none` (default: PBD). Changes the grouping, never the totals.
  --rays <N>         This run's ray budget, total across wavelengths; N may carry a
                     K, M or G suffix (e.g. 20M). Default: the scene's own ray_num,
                     including "infinite".
  --chain-capacity <N>
                     How many distinct (unreduced) raypath chains the record keeps
                     exact; chains past it fall into the `other (not recorded)` row
                     and the head's record_full_hits counts how often. A plain
                     integer in [1, 1048576], no suffix. Default: 16384, which holds
                     the multi-scatter scenes it was measured on; a single-crystal
                     --symmetry none listing of every long path can need more (a
                     hexagonal prism's 8-face set alone is ~29k chains). Costs
                     memory: about workers x N x 220 bytes on the trace side, plus
                     roughly as much again once for the listing — so 32768 on 10
                     workers is ~140 MB and the maximum is several GB; --workers
                     above the automatic count multiplies the first term.
  --seed <N>         Fix the simulation's random seed (a positive integer) so two
                     runs of the same config are the same run; this also sizes the pool
                     to one worker (a seeded run is single-threaded by contract).
                     Default: random.
  --csv <path>       Write the CSV to this file instead of stdout.
  --backend <name>   Accepted for shared command-line compatibility; analyze
                     always forces the CPU route, regardless of this option or
                     LUMICE_TRACE_BACKEND.
  --workers <N>      Number of CPU simulation worker threads (default: automatic —
                     one per physical core on Linux/macOS, one per logical core on
                     Windows, each capped at a measured per-platform ceiling; an
                     explicit N is never capped).
                     Machine-dependent, so it is a command-line switch rather than
                     a config-file field: a config travels between machines and a
                     worker count should not travel with it. Ignored on a GPU route
                     (single engine).
  -v                 Verbose output (verbose-level logging)
  -d                 Debug output (debug level logging)
  -h, --help         Show this help message and exit

Examples:
  ./build/cmake_install/static/Lumice analyze -f config.json
  ./build/cmake_install/static/Lumice analyze -f config.json --roi cone --center 43,0 --radius 2
  ./build/cmake_install/static/Lumice analyze -f config.json --roi frame --render-id 1 --csv frame.csv
  ./build/cmake_install/static/Lumice analyze -f config.json --symmetry none --rays 5M --seed 7
```

The former `raypath` subcommand is retired without a compatibility mode. Use
`Lumice analyze` for MC path discovery and CSV; literal-path inspection belongs to
[Analyze v2](../gui/analyze-interaction-contract.md) and `lumice_analyze.h`, not a new CLI alias.

Notes:

- `-f` is the only required flag. Without it, Lumice exits non-zero with a usage hint.
- `--format png` switches to lossless PNG; `--quality` is ignored for PNG and NPY. `--format npy` writes each renderer's unexposed linear XYZ accumulator plus an `img_XX.json` metadata sidecar. `--raw-normalization normalized` applies the absolute-mode exposure normalization before writing, without applying display EV or tone mapping; the full contract is under `raw_export` in [`../configuration.md`](../configuration.md).
- `--backend <name>` asks for a trace backend; whether the run actually got it is on the `Stats:` line: `backend=<cpu|metal|cuda>` is what the run executed on, and `fell_back=true` means a GPU backend was obtained and then lost or refused (a device failure mid-run, or a config it could not serve) so the rest of the run went on the CPU path — the reason is a `WARN` on stderr. A backend this build or machine cannot provide at all (`--backend cuda` on a Mac, say) is not a fallback: the run is sized for the CPU route from the start and reads `backend=cpu, fell_back=false`, with a warning at startup. The `benchmark` subcommand's `[BENCHMARK]` JSON carries the same two fields. Multi-renderer configs (the GUI's exported documents carry two) run on the GPU route as one session — see [`../configuration.md`](../configuration.md#multiple-renderers-and-the-gpu-route).
- `--workers <N>` overrides the automatic worker count (one per physical core on Linux/macOS, one per logical core on Windows, each capped at a measured per-platform ceiling; the cap applies to the automatic value only, never to an `N` you name). It is a switch rather than a config field on purpose: a worker count describes the machine, and a config file travels between machines. An illegal value (`0`, negative, non-numeric) exits non-zero rather than falling back to the default.
- `Lumice analyze -f <config>` asks a question of the scene rather than rendering it: which raypath chains delivered energy into a region of the sky, as CSV on stdout (or `--csv <path>`). The config is the scene; the region, the symmetry the rows are merged under, the ray budget and the seed are all options, never config fields — so one config can be asked several questions from a script, and a `--seed` makes any of them replayable on one machine (across platforms, standard libraries, ISA levels or trace backends the same seed is statistically equivalent, not identical — see [`../configuration.md`](../configuration.md) "Seed (`--seed`) and Reproducibility"). A scene whose `ray_num` is `"infinite"` runs until Ctrl-C and still writes its result; with `--csv` the file is rewritten atomically every second, so it is complete whenever it is read. Progress goes to stderr; stdout is the CSV alone.
- `Lumice benchmark -f <config>` is for performance regression testing — see [`../performance-testing.md`](../testing/performance-testing.md). It is **not** how you run a normal simulation, and it takes only `-f`, `--backend`, `-v`, `-d`, `-h` (no `-o`: it writes nothing; no `--workers`: the worker counts are the measurement itself). The former `--benchmark` flag exits with a hint pointing here.

## 5. Performance expectations

Lumice traces light wavelength-by-wavelength. For a discrete spectrum (the typical case in `light_source.spectrum: [{wavelength, weight}, ...]`), `ray_num` is the **total** across every wavelength (see [`../configuration.md`](../configuration.md) for the exact division rule), so the work scales with that total, not with a per-wavelength count. The example config's `ray_num` is `4.5e8` (`450000000`) — the total across its 9-wavelength spectrum, ~5×10⁷ rays per wavelength.

Practical first-run advice:

- Want a result in seconds? Drop `ray_num` to `1e6` and use a single wavelength (e.g. `[{"wavelength": 550, "weight": 1.0}]`).
- Want a publication-quality image? Keep `ray_num` at `4.5e8` or higher with the full 9-wavelength spectrum, and expect about 2 minutes on a modern multi-core laptop.

For the precise relationship between `ray_num`, batches, and wavelengths, and for performance tuning beyond the basics, see [`05-faq.md`](05-faq.md) "ray_num × wavelength semantics" and [`../performance-testing.md`](../testing/performance-testing.md).

## Further reading

- Try ready-made recipes → [`04-recipes.md`](04-recipes.md)
- FAQ, defaults, GUI vs JSON differences → [`05-faq.md`](05-faq.md)
- Full schema → [`../configuration.md`](../configuration.md)
