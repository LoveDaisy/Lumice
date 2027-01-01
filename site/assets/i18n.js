/* ==========================================================================
   Lumice Bilingual Dictionary (English / Simplified Chinese) & Formatters
   ========================================================================== */

export const REPO_URL = "https://github.com/LoveDaisy/Lumice";
export const RELEASES_URL = `${REPO_URL}/releases/latest`;
export const DOC_BLOB_BASE = `${REPO_URL}/blob/main`;

export const STRINGS = {
  en: {
    "home.start.example": "Bundled example: quickstart.json",
    "home.start.heroExample": "Hero scene: config_example.json (450M rays)",
    "home.start.gpu": "Optional GPU tracing",
    "home.start.gpuNote": "After the CPU run succeeds, replace --backend cpu with --backend cuda on Windows (NVIDIA compute capability ≥ 6.1, CUDA 12.9-compatible driver), or with --backend metal on Apple silicon macOS 13+. No GPU flag is needed on Linux. Check the reported backend: unavailable devices or unsupported scene features can fall back to CPU.",
    "loc.period.day.one": "{n} day",
    "loc.period.week.one": "{n} week",
    "loc.period.month.one": "{n} month",
    "loc.period.day": "{n} days",
    "loc.period.week": "{n} weeks",
    "loc.period.month": "{n} months",

    // Shared Shell
    "skip.main": "Skip to main content",
    "nav.overview": "Overview",
    "nav.bench": "Benchmarks",
    "nav.loc": "Codebase LOC",
    "nav.github": "GitHub",
    "nav.aria": "Primary navigation",
    "lang.aria": "Language selector",
    "theme.toDark": "Switch to dark theme",
    "theme.toLight": "Switch to light theme",
    "theme.light": "Light",
    "theme.dark": "Dark",
    "copy.idle": "Copy",
    "copy.done": "Copied",
    "footer.note": "Lumice — C++17 ice halo ray-tracing simulator. Native desktop GUI & CLI.",
    "footer.releases": "Releases",
    "footer.sysreq": "System Requirements",
    "footer.manual": "User Manual",
    "footer.contract": "Site Build Contract",

    // Page Titles
    "title.home": "Lumice — C++17 Ice Halo Ray-Tracing Simulator",
    "title.bench": "Benchmarks — Lumice Engineering Dashboard",
    "title.loc": "Codebase LOC History — Lumice Engineering Dashboard",

    // Homepage — Hero
    "home.eyebrow": "C++17 · Native Desktop GUI & CLI · Open Source",
    "home.hero.lead":
      "A physically based ice halo ray-tracing simulator. Lumice traces spectral light through atmospheric ice crystals to reproduce natural halos and arbitrary multi-scattering scenes, with an interactive desktop GUI and batch CLI sharing one engine.",
    "home.hero.download": "Download Latest Release",
    "home.hero.manual": "User Manual",
    "home.hero.source": "View Source on GitHub",
    "home.hero.dashBench": "CI Benchmarks →",
    "home.hero.dashLoc": "Codebase LOC History →",
    "home.hero.figId": "Fig. 1",
    "home.hero.figCaption":
      "Horizontal hexagonal columns at 20° solar altitude; examples/config_example.json, view 1, 450M rays, CPU seed 7.",
    "home.hero.figMeta": "examples/config_example.json · Linear f=14 mm · 450M rays · CPU seed 7",

    // Homepage — Grounded Specs
    "home.spec.speed.label": "High-Throughput Ray Tracing",
    "home.spec.speed.desc":
      "Approximately 3–4M rays/s on typical single-scattering scenes and 400k–600k rays/s under two-layer full multi-scattering (prob = 1.0) on modern multi-core CPUs, with optional NVIDIA CUDA and Apple Metal backends.",
    "home.spec.color.label": "Natural Spectral Color",
    "home.spec.color.desc":
      "Wavelength-aware dispersion and spectral rendering via Spectrum Renderer (D65 or custom wavelength tables), plus Channel B−R chromatic diagnostics.",
    "home.spec.ms.label": "First-Class Multi-Scattering",
    "home.spec.ms.desc":
      "Stack arbitrary scattering layers with independent crystal populations, orientation laws, and ray-path filters — such as oriented plates over random columns for 44° parhelia.",
    "home.spec.analyze.label": "Raypath Analysis & Path Inspector",
    "home.spec.analyze.desc":
      "Discover which optical ray paths contribute to a scene or sky cone, then inspect sky curves, crystal poses, u-Sphere support, and 1D contribution profiles in linked views.",

    // Homepage — Optical Render Plates
    "home.plates.title": "Simulated Optical Phenomena",
    "home.plates.subtitle":
      "Unretouched outputs rendered directly by Lumice. Select any plate to inspect it at full scale.",
    "home.plate.1.id": "Fig. 2",
    "home.plate.1.title": "Column-crystal halo showcase.",
    "home.plate.1.desc":
      "examples/config_example.json, view 1: 450M rays, linear projection, CPU seed 7.",
    "home.plate.2.id": "Fig. 3",
    "home.plate.2.title": "Dual equal-area fisheye views.",
    "home.plate.2.desc":
      "examples/config_example.json, view 2: full-sky dual equal-area fisheye, 450M rays, CPU seed 7.",
    "home.plate.3.id": "Fig. 4",
    "home.plate.3.title": "44° parhelia via two-layer multi-scattering.",
    "home.plate.3.desc":
      "examples/44-parhelia.json, unchanged: 5M rays, CPU seed 7. Two filtered 3-5 plate refractions isolate 44° parhelia; this run does not mix in the single-scattering pair.",
    "home.plate.4.id": "Fig. 6",
    "home.plate.4.title": "Lens controls in the current GUI.",
    "home.plate.4.desc":
      "quickstart.json at 5M rays, switched to a 180° equal-area fisheye using the live lens controls. The manual compares five direct CLI projections of one scene.",
    "home.plate.5.id": "Fig. 5",
    "home.plate.5.title": "Authoring a two-layer scene.",
    "home.plate.5.desc":
      "Current GUI with examples/44-parhelia.json, 5M rays: the first layer continues with probability 1, the second exits with probability 0.",

    // Homepage — GUI Showcase
    "home.gui.title": "Native Desktop GUI & Analysis Workspace",
    "home.gui.subtitle":
      "Built with C++17, Dear ImGui, GLFW, and OpenGL 3.3 Core. Edit crystal geometry, orientation distributions, filters, and views with live ray accumulation and zero manual JSON editing.",
    "home.gui.tab.annotated": "Main Window",
    "home.gui.tab.live": "Live Preview",
    "home.gui.tab.editor": "Crystal, Axis & Filter Editor",
    "home.gui.tab.styles": "3D Crystal Inspection",
    "home.gui.cap.annotated":
      "Current main window with examples/config_example.json at 30M rays: Top Bar, crystal layers, Render Preview, Scene/View/Display/Overlay controls and Status Bar.",
    "home.gui.cap.live":
      "Current GUI with examples/sun-dogs.json, 1M rays: thin horizontal plates and a low 5° Sun produce the refracted sun-dog pair.",
    "home.gui.cap.editor":
      "Expanded Edit Entry for quickstart.json: the real 3D crystal preview, shape, axis distributions and filter editor are visible together.",
    "home.gui.cap.styles":
      "Current Shaded preview in Edit Entry; Wireframe, Hidden Line and X-Ray are also available from its style selector.",
    "home.gui.note1.title": "Non-destructive live workflow",
    "home.gui.note1.desc":
      "Switch lens projections, exposure (EV), Channel B−R diagnostics, and angular-distance overlays without restarting tracing. Press Continue to add rays to an existing accumulation, or save reusable .lmc project files.",
    "home.gui.note2.title": "Sun and finite-distance Lamp scenes",
    "home.gui.note2.desc":
      "Model solar halos at arbitrary elevation and angular diameter, or switch Light Source to Lamp (such as examples/street_lamp_halo.json) for finite-distance diamond-dust scenes in meters.",
    "home.gui.note3.title": "Analyze workspace & Path Inspector",
    "home.gui.note3.desc":
      "Switch from Render to Analyze to discover contributing paths across the whole sky or a picked cone, then open the linked Sky Map, u-Sphere, 3D ray trace, and 1D contribution curve.",

    // Homepage — First Run
    "home.start.title": "First Run",
    "home.start.subtitle":
      "Run a prebuilt native package from GitHub Releases or compile the CLI and GUI from source.",
    "home.start.tab.release": "Prebuilt Release",
    "home.start.tab.source": "Build from Source",
    "home.start.tab.config": "Config Structure",
    "home.start.rel.s1": "Download and fully extract the package for your platform. Check System Requirements below first.",
    "home.start.rel.s2": "Keep all bundled libraries: on Windows, keep both engine DLLs beside both executables; on Linux x64, keep the lib/ tree intact. Open a terminal in the extracted directory containing Lumice.",
    "home.start.rel.s3": "Use bundled examples/quickstart.json for a 50K-ray smoke test. No separate example download is needed.",
    "home.start.rel.s4": "Run the CPU command below and open out/img_01.jpg. Or launch LumiceGUI.exe (Windows), LumiceGUI.app (macOS), or LumiceGUI (Linux x64) and press Run for the default scene. Windows SmartScreen may show More info → Run anyway for the unsigned package. Linux ARM64 is CLI-only.",
    "home.start.rel.codeLabel": "CPU first run",
    "home.start.src.codeLabel": "Build CLI & GUI (CMake + Ninja + C++17)",
    "home.start.src.note":
      "The examples directory is in the source checkout too. For a quick first run, use examples/quickstart.json with --rays 50K; config_example.json requests 450M total rays and four views.",
    "home.start.cfg.codeLabel": "Four-section JSON configuration skeleton",
    "home.start.cfg.note":
      "Every scene is defined by crystal, filter, scene, and render sections. See examples/config_example.json and the full Configuration Guide for every lens projection and distribution option.",

    // Homepage — Releases & System Requirements
    "home.sys.title": "Releases & System Requirements",
    "home.sys.subtitle":
      "Native C++17 desktop and CLI binaries — no browser runtime required. Grounded directly in doc/system-requirements.md.",
    "home.sys.bannerTitle": "Official prebuilt packages on GitHub Releases",
    "home.sys.bannerDesc":
      "The CLI runs headless on CPU with no graphics session. The GUI requires a desktop session and an OpenGL 3.3 Core driver even when tracing on CPU.",
    "home.sys.fullGuide": "Read Full System Requirements",
    "home.sys.th.pkg": "Package",
    "home.sys.th.sys": "Processor & Operating System",
    "home.sys.th.feat": "Included Programs & Acceleration",
    "home.sys.win.sys":
      "64-bit x86 Windows (Windows 11 reference). Install Microsoft Visual C++ v14 x64 Redistributable. Automatically selects baseline or x86-64-v3 CPU engine; AVX2 is optional.",
    "home.sys.win.feat":
      "CLI + GUI · CPU default · Optional NVIDIA CUDA (compute capability ≥ 6.1, CUDA 12.9-compatible driver; no Toolkit needed).",
    "home.sys.mac.sys": "Apple silicon, macOS 13 or later.",
    "home.sys.mac.feat": "CLI + GUI · CPU default · Optional Apple Metal GPU tracing.",
    "home.sys.lin64.sys":
      "x86-64 Linux with glibc and libstdc++ compatible with Ubuntu 24.04. GUI requires X11, GTK 3, and libOpenGL. Keep lib/ intact for automatic x86-64-v4 selection.",
    "home.sys.lin64.feat": "CLI + GUI · CPU multi-core tracing.",
    "home.sys.linarm.sys": "64-bit ARM Linux with compatible glibc and libstdc++ runtimes.",
    "home.sys.linarm.feat": "CLI only · CPU multi-core tracing.",
    "home.sys.note1":
      "Extract the entire archive to a fresh directory. CLI defaults to CPU (including --backend auto) and gracefully falls back to CPU with a warning if a requested GPU backend or scene feature is unavailable.",
    "home.sys.note2":
      "Windows v5.2.3 statically links the CUDA runtime into each engine DLL; no separate cudart64_12.dll is required. The shared Microsoft C++ runtime still needs the VC++ Redistributable. Windows 7 SP1 x64 CPU use is best-effort and unverified.",

    // Homepage — Docs & Dashboards
    "home.docs.title": "Documentation, Source & Engineering Dashboards",
    "home.docs.subtitle":
      "Bilingual manuals and technical references maintained in the repository, alongside live engineering telemetry.",
    "home.docs.col1": "User Manual",
    "home.docs.col2": "Technical References",
    "home.docs.col3": "Developers & Integration",
    "home.docs.overview": "Manual Overview",
    "home.docs.overview.d": "User journeys for GUI and CLI workflows",
    "home.docs.concepts": "Understanding Parameters",
    "home.docs.concepts.d": "Crystal physics, orientation, sampling, projection and exposure",
    "home.docs.recipes": "Recipes",
    "home.docs.recipes.d": "Solar and lamp scenes from bundled examples",
    "home.docs.faq": "FAQ & Troubleshooting",
    "home.docs.faq.d": "Startup, configuration, noise and output help",
    "home.docs.install": "Get & Install Lumice",
    "home.docs.install.d": "Download, extract, platform first launch and smoke test; optional source build",
    "home.docs.guiQuick": "GUI Quickstart",
    "home.docs.guiQuick.d": "First render, reading the preview, presets and saving",
    "home.docs.cliQuick": "CLI Quickstart",
    "home.docs.cliQuick.d": "render, benchmark, and analyze subcommands",
    "home.docs.raypath": "Raypath Analysis & Path Inspector",
    "home.docs.raypath.d": "MC discovery, Sky Map, u-Sphere, 1D curves",
    "home.docs.config": "Configuration Reference",
    "home.docs.config.d": "All JSON fields, lenses, scattering layers",
    "home.docs.guiGuide": "GUI Guide",
    "home.docs.guiGuide.d": "Complete panel-by-panel reference",
    "home.docs.coord": "Coordinate Convention",
    "home.docs.coord.d": "Rotation chain, axis signs, v3 notes",
    "home.docs.ev": "Adaptive Brightness",
    "home.docs.ev.d": "Relative/absolute EV anchors & XYZ additivity",
    "home.docs.sym": "Raypath Symmetry",
    "home.docs.sym.d": "P, B, D filter toggles and equivalence semantics",
    "home.docs.arch": "System Architecture",
    "home.docs.arch.d": "Enforced layers, data flow, threading model",
    "home.docs.dev": "Developer Guide",
    "home.docs.dev.d": "Build/test commands, style, policy gates",
    "home.docs.capi": "C API Reference",
    "home.docs.capi.d": "Embedding Lumice via capability headers",
    "home.docs.locSpec": "LOC History Web-Data Contract",
    "home.docs.locSpec.d": "First-parent counting ruler & JSON schema v1",
    "home.docs.siteSpec": "Site Build Contract",
    "home.docs.siteSpec.d": "Static build, base-path & bench/data.js safety",
    "home.dash.bench.eyebrow": "Engineering Telemetry · /bench/",
    "home.dash.bench.title": "Continuous CI Benchmarks",
    "home.dash.bench.desc":
      "Track Single-worker Throughput, Multi-worker Throughput, and Parallel Efficiency across macOS ARM64, Ubuntu ARM64, Ubuntu x86_64, and Windows MSVC x86_64 directly from gh-pages bench/data.js.",
    "home.dash.loc.eyebrow": "Repository History · /loc/",
    "home.dash.loc.title": "Codebase LOC History (2018–Present)",
    "home.dash.loc.desc":
      "Explore first-parent SLOC and physical lines across areas, languages, and src/ subdivisions including src/presenter, with monthly, weekly, and rolling 180-day daily views.",
    "home.ack":
      "Inspired by HaloPoint 2.0 and HaloSim 3.0. Spectral color rendering powered by Spectrum Renderer.",
    "lightbox.close": "Close (Esc)",

    // Benchmarks Dashboard (/bench/)
    "bench.eyebrow": "Continuous Performance Telemetry",
    "bench.title": "CI Throughput & Parallel Scaling Benchmarks",
    "bench.lead":
      "Reads the adjacent bench/data.js directly (window.BENCHMARK_DATA, appended by github-action-benchmark on main). Inspect exact throughput, parallel efficiency, commit context, calendar gaps, and CI runner CPU hardware.",
    "bench.downloadJson": "Download raw JSON",
    "bench.meta.updated": "Last update",
    "bench.meta.runs": "Retained runs",
    "bench.meta.span": "Date span",
    "bench.meta.latestCommit": "Latest commit",
    "bench.ctrl.metric": "Measurement",
    "bench.ctrl.all3": "All 3 charts",
    "bench.ctrl.xaxis": "X-Axis",
    "bench.ctrl.xSeq": "Run sequence",
    "bench.ctrl.xTime": "Calendar time",
    "bench.ctrl.window": "Window",
    "bench.ctrl.winAll": "All ({n})",
    "bench.ctrl.winLast": "Last {n}",
    "bench.ctrl.yscale": "Y-Axis",
    "bench.ctrl.yAuto": "Auto-fit",
    "bench.ctrl.yZero": "Zero-based",
    "bench.ctrl.platforms": "Platforms",
    "bench.legend.showAll": "All",
    "bench.legend.soloTip": "Double-click to solo",
    "bench.compare.title": "Compare two runs",
    "bench.compare.base": "Baseline run",
    "bench.compare.target": "Target run",
    "bench.compare.none": "Off",
    "bench.compare.metric": "Measurement",
    "bench.compare.thPlatform": "Platform",
    "bench.compare.thBase": "Baseline",
    "bench.compare.thTarget": "Target",
    "bench.compare.thDelta": "Change",
    "bench.metric.Single-worker Throughput": "Single-worker Throughput",
    "bench.metric.Multi-worker Throughput": "Multi-worker Throughput",
    "bench.metric.Parallel Efficiency": "Parallel Efficiency",
    "bench.metric.Metal GPU Throughput": "Metal GPU Throughput",
    "bench.metricDesc.Metal GPU Throughput":
      "macOS ARM64 Metal trend: ten drain-aligned windows after warm-up. Shared-runner telemetry; precise gates run on reference machines.",
    "bench.metricDesc.Single-worker Throughput":
      "CPU throughput with 1 worker; the benchmark overrides scene.ray_num to 2M rays in examples/bench_config.json.",
    "bench.metricDesc.Multi-worker Throughput":
      "CPU throughput with PhysicalCoreCount() workers and the configured 10M rays in examples/bench_config.json.",
    "bench.metricDesc.Parallel Efficiency":
      "Multi-worker throughput / (single-worker throughput × actual multi-pass workers) × 100%.",
    "bench.unit.rays/sec": "rays/s",
    "bench.unit.%": "%",
    "bench.hint":
      "Hover, tap/drag, or focus chart and press ← / → (Shift ±5, Home / End) to inspect exact runs.",
    "bench.inspector.run": "Run #{i} of {n}",
    "bench.inspector.prev": "Prev",
    "bench.inspector.next": "Next",
    "bench.inspector.missing": "Missing in this run",
    "bench.inspector.vsPrev": "vs prev",
    "bench.inspector.noPrev": "first point in window",
    "bench.inspector.gapNote": "Gap from previous run: {days} d",
    "bench.table.title": "Run Log (Exact Values)",
    "bench.table.subtitle": "Click any row to focus that commit in the charts above.",
    "bench.table.date": "UTC Date",
    "bench.table.commit": "Commit",
    "bench.table.showMore": "Show all {n} runs in window",
    "bench.table.showLess": "Show latest 15",
    "bench.scope.title": "Measurement Scope & Interpretation",
    "bench.scope.card1.title": "What the CI benchmark measures",
    "bench.scope.card1.body":
      "Each push to main runs Lumice benchmark -f examples/bench_config.json on four GitHub-hosted runners. CPU single uses 1 worker and overrides the ray count to 2M; CPU multi uses PhysicalCoreCount() workers and the configured 10M rays. Both report rays/s. CI computes efficiency as multi / (single × actual multi-pass workers) × 100%. Up to 100 recent runs are retained in bench/data.js.",
    "bench.scope.card2.title": "Reading cloud runner noise & gaps",
    "bench.scope.card2.body":
      "GitHub-hosted x86_64 and ARM64 runners rotate across underlying CPU models (e.g. AMD EPYC 7763 vs 9V45, Intel Xeon 8370C vs 6975P-C, Neoverse-N2 vs V3). Inspect each point's CPU metadata before attributing a jump to code changes. Missing platform points break line segments explicitly rather than interpolating.",
    "bench.empty.title": "Benchmark history is unavailable",
    "bench.empty.missing":
      "Adjacent bench/data.js could not be loaded or did not define window.BENCHMARK_DATA. No placeholder data is synthesized.",
    "bench.empty.noEntries":
      "window.BENCHMARK_DATA was loaded, but contains no benchmark measurement groups.",
    "bench.empty.noSeries": "All platforms are hidden. Select at least one platform above.",
    "bench.empty.noRuns": "No runs recorded for this measurement.",

    // LOC Dashboard (/loc/)
    "loc.eyebrow": "First-Parent Git History",
    "loc.title": "Codebase Lines of Code History",
    "loc.lead":
      "Deterministic first-parent line-of-code history generated by scripts/loc_history.py (schema v1, UTC). Explore long-term evolution since 2018 alongside rolling 180-day daily changes across areas, languages, and src/ modules.",
    "loc.meta.branch": "Branch",
    "loc.meta.tip": "Tip commit",
    "loc.meta.commits": "First-parent commits",
    "loc.meta.merges": "{n} merges",
    "loc.meta.ruler": "Ruler",
    "loc.kpi.ownSloc": "Own Program SLOC",
    "loc.kpi.ownSlocSub": "{files} files · {lines} physical lines",
    "loc.kpi.srcSloc": "Product src/ SLOC",
    "loc.kpi.srcSlocSub": "{files} files · {share}% of own SLOC",
    "loc.kpi.since2025": "Since End of 2025",
    "loc.kpi.since2025Sub": "vs {val} on {date}",
    "loc.kpi.since2025NA": "No pre-2026 baseline",
    "loc.kpi.recentDelta": "Recent {days}-Day Change",
    "loc.kpi.recentDeltaSub": "from anchor {date} ({val})",
    "loc.kpi.recentDeltaNA": "No anchor before window",
    "loc.ctrl.timeline": "Granularity & Range",
    "loc.ctrl.month": "Monthly (full)",
    "loc.ctrl.week": "Weekly (full)",
    "loc.ctrl.recentDay": "Daily (180d)",
    "loc.ctrl.era2026": "2026 era (weekly)",
    "loc.ctrl.last30": "Last 30d (daily)",
    "loc.ctrl.breakdown": "Breakdown",
    "loc.ctrl.viewArea": "By Area",
    "loc.ctrl.viewLang": "By Language",
    "loc.ctrl.viewSrcdir": "Inside src/",
    "loc.ctrl.measure": "Line Measure",
    "loc.ctrl.sloc": "SLOC (code)",
    "loc.ctrl.lines": "Physical lines",
    "loc.ctrl.mode": "Chart Mode",
    "loc.ctrl.stacked": "Stacked area",
    "loc.ctrl.compare": "Compare lines",
    "loc.ctrl.vendored": "Include vendored thirdparty",
    "loc.chart.eraMarker": "2026 layout ({date})",
    "loc.chart.anchor": "Window anchor ({date})",
    "loc.chart.hint":
      "Step-post series (values hold until next active period). Hover, tap/drag, or focus chart and press ← / → (Shift ±5, Home / End).",
    "loc.inspector.period": "Period {date}",
    "loc.inspector.commits": "{n} commit(s) in period",
    "loc.inspector.totalOwn": "Own total",
    "loc.inspector.selectedSum": "Selected sum",
    "loc.inspector.peak": "Intra-period peak: {val} on {date}",
    "loc.inspector.share": "{pct}% of own",
    "loc.inspector.vendoredTag": "excluded from own total",
    "loc.inspector.retiredTag": "retired 2026-12",
    "loc.breakdown.srcTitle": "Current src/ Subdirectory Breakdown (at tip)",
    "loc.breakdown.srcNote":
      "Exact per-directory counts from latest.by_src_bucket, including src/presenter and directories grouped under other src/ in the timeline.",
    "loc.breakdown.nonCodeTitle": "Non-Code & Excluded Inventory (at tip)",
    "loc.breakdown.nonCodeNote":
      "Tracked for transparency at the latest commit and excluded from own program-source SLOC and physical-line curves.",
    "loc.breakdown.thDir": "Directory",
    "loc.breakdown.thFiles": "Files",
    "loc.breakdown.thSloc": "SLOC",
    "loc.breakdown.thLines": "Physical",
    "loc.breakdown.thShare": "Share",
    "loc.breakdown.thSize": "Size",
    "loc.loading": "Loading loc_history.json…",
    "loc.nonCode.doc": "Documentation (Markdown, HTML)",
    "loc.nonCode.data": "Data (JSON, XML, OBJ, Git LFS pointers)",
    "loc.nonCode.text": "Unclassified text",
    "loc.nonCode.binary": "Binary assets (images, icons, etc.)",
    "loc.nonCode.vendored": "Vendored third-party (at tip)",
    "loc.nonCode.comments": "Comment lines (own code)",
    "loc.nonCode.blank": "Blank lines (own code)",
    "loc.nonCode.unclassifiedWarn": "Unclassified tip files ({n}):",
    "loc.scope.title": "Counting Ruler & Scope",
    "loc.scope.c1.title": "Population & Time Semantics",
    "loc.scope.c1.items": [
      "First-parent ancestry only (git log --first-parent --reverse): merge commits count as the merged tree that landed on main.",
      "Regular file blobs only; submodules and symbolic links are excluded.",
      "All periods use UTC calendar bounds (month start, ISO Monday week, UTC day) plotted as step-post series."
    ],
    "loc.scope.c2.title": "Line Measures & Exclusions",
    "loc.scope.c2.items": [
      "SLOC counts non-blank lines with code outside language-aware comments (C/C++/CUDA/Metal, Python docstrings, Shell/PowerShell/Batch, CMake/Config, MATLAB).",
      "Physical lines cover the exact same program-source files (code + comment + blank). Site JavaScript, CSS and HTML are excluded from both measures by the existing ruler, as are documentation and JSON data; this is not a count of every repository file.",
      "Pre-2026-02 cpp/ paths are normalized into top-level areas; vendored thirdparty/ is kept separate from own totals; src/presenter is tracked explicitly and retired src/raypath remains visible historically."
    ],
    "loc.scope.specLink": "Read full LOC web-data specification →",
    "loc.empty.title": "LOC history data is unavailable",
    "loc.empty.missing":
      "Could not load loc/data/loc_history.json ({reason}). Run scripts/loc_history.py build and stage with scripts/build_site.py --loc-data. No synthetic fallback is shown.",
    "loc.empty.badSchema":
      "Incompatible LOC data schema_version ({found}; expected 1). Update the dashboard or regenerate data.",
    "loc.empty.noPoints": "No timeline buckets fall within the selected range.",
    "loc.empty.noSeries": "All series are hidden. Select at least one series above.",

    // LOC Series Labels (bilingual overrides for schema keys)
    "loc.series.area.matlab": "MATLAB prototype (matlab/)",
    "loc.series.area.src": "Product source (src/)",
    "loc.series.area.test": "Tests (test/)",
    "loc.series.area.build": "Build, CI & scripts",
    "loc.series.area.bench": "Benchmarks (bench/)",
    "loc.series.area.other": "Other own code",
    "loc.series.area.thirdparty": "Vendored third-party (excl. from own)",
    "loc.series.lang.matlab": "MATLAB",
    "loc.series.lang.cpp": "C / C++ / CUDA / Metal / ObjC++",
    "loc.series.lang.python": "Python",
    "loc.series.lang.shell": "Shell / Batch / PowerShell",
    "loc.series.lang.config": "CMake / YAML / TOML / Config",
    "loc.series.lang.thirdparty": "Vendored third-party (excl. from own)",
    "loc.series.srcdir.core": "src/core",
    "loc.series.srcdir.server": "src/server",
    "loc.series.srcdir.gui": "src/gui",
    "loc.series.srcdir.presenter": "src/presenter",
    "loc.series.srcdir.analytic": "src/analytic",
    "loc.series.srcdir.raypath": "src/raypath (retired 2026-12)",
    "loc.series.srcdir.other": "Other src/ (config, util, include, launcher)",
  },

  zh: {
    "home.start.example": "内置示例：quickstart.json",
    "home.start.heroExample": "首图场景：config_example.json（4.5 亿条光线）",
    "home.start.gpu": "可选 GPU 追踪",
    "home.start.gpuNote": "CPU 运行成功后，Windows 可将 --backend cpu 替换为 --backend cuda（NVIDIA 计算能力 ≥ 6.1、兼容 CUDA 12.9 的驱动），Apple 芯片 macOS 13+ 可替换为 --backend metal。Linux 无需 GPU 参数。检查输出的 backend：设备不可用或场景特性不支持时可能回退 CPU。",
    "loc.period.day.one": "{n} 天",
    "loc.period.week.one": "{n} 周",
    "loc.period.month.one": "{n} 个月",
    "loc.period.day": "{n} 天",
    "loc.period.week": "{n} 周",
    "loc.period.month": "{n} 个月",

    // Shared Shell
    "skip.main": "跳至正文内容",
    "nav.overview": "概览",
    "nav.bench": "性能基准",
    "nav.loc": "代码规模",
    "nav.github": "GitHub",
    "nav.aria": "主导航",
    "lang.aria": "语言切换",
    "theme.toDark": "切换至深色主题",
    "theme.toLight": "切换至浅色主题",
    "theme.light": "浅色",
    "theme.dark": "深色",
    "copy.idle": "复制",
    "copy.done": "已复制",
    "footer.note": "Lumice —— C++17 冰晕光线追踪模拟器。原生桌面 GUI 与 CLI。",
    "footer.releases": "发布下载",
    "footer.sysreq": "系统要求",
    "footer.manual": "用户手册",
    "footer.contract": "站点构建契约",

    // Page Titles
    "title.home": "Lumice — C++17 冰晕光线追踪模拟器",
    "title.bench": "性能基准 — Lumice 工程仪表盘",
    "title.loc": "代码规模历史 — Lumice 工程仪表盘",

    // Homepage — Hero
    "home.eyebrow": "C++17 · 原生桌面 GUI 与 CLI · 开源项目",
    "home.hero.lead":
      "基于物理的冰晕光线追踪模拟器。Lumice 追踪光线在大气冰晶中的折射与反射，重现自然光谱冰晕与任意多重散射场景；交互式原生桌面 GUI 与批处理 CLI 共享同一仿真内核。",
    "home.hero.download": "下载最新发行版",
    "home.hero.manual": "用户手册",
    "home.hero.source": "查看 GitHub 源码",
    "home.hero.dashBench": "持续性能基准 →",
    "home.hero.dashLoc": "代码规模历史 →",
    "home.hero.figId": "图 1",
    "home.hero.figCaption":
      "太阳高度 20° 的水平六棱柱晶；examples/config_example.json 第 1 视图，4.5 亿条光线，CPU seed 7。",
    "home.hero.figMeta": "examples/config_example.json · 线性镜头 f=14 mm · 4.5 亿条光线 · CPU seed 7",

    // Homepage — Grounded Specs
    "home.spec.speed.label": "高速光线追踪",
    "home.spec.speed.desc":
      "现代多核 CPU 下，典型单次散射约 300–400 万条光线/秒，两层全散射（prob = 1.0）约 40–60 万条/秒；支持可选 NVIDIA CUDA 与 Apple Metal 加速。",
    "home.spec.color.label": "自然光谱色彩",
    "home.spec.color.desc":
      "基于 Spectrum Renderer 的波长感知色散与渲染（D65 或自定义光谱表），并提供 Channel B−R 色彩诊断视图。",
    "home.spec.ms.label": "一等公民多重散射",
    "home.spec.ms.desc":
      "支持叠加任意散射层并独立配置晶体种群、取向分布与光路过滤器——例如随机柱晶上方的板状冰晶层生成 44° 幻日。",
    "home.spec.analyze.label": "光路分析与 Path Inspector",
    "home.spec.analyze.desc":
      "发现向全天或指定天区贡献能量的光路，并在联动视图中检视天空曲线、晶体姿态、u-Sphere 支撑域与一维贡献曲线。",

    // Homepage — Optical Render Plates
    "home.plates.title": "光学模拟图版",
    "home.plates.subtitle":
      "以下均为 Lumice 引擎直接输出的未修饰渲染结果。点击任意图版可全尺寸检视。",
    "home.plate.1.id": "图 2",
    "home.plate.1.title": "柱晶冰晕展示。",
    "home.plate.1.desc":
      "examples/config_example.json，第 1 视图：4.5 亿条光线，直线投影，CPU seed 7。",
    "home.plate.2.id": "图 3",
    "home.plate.2.title": "等面积双鱼眼视图。",
    "home.plate.2.desc":
      "examples/config_example.json 第 2 视图：全天等面积双鱼眼，4.5 亿条光线，CPU seed 7。",
    "home.plate.3.id": "图 4",
    "home.plate.3.title": "两层多重散射生成 44° 幻日。",
    "home.plate.3.desc":
      "examples/44-parhelia.json 原样输出：500 万条光线，CPU seed 7。两次经过过滤的片晶 3-5 折射分离出 44° 幻日；本次没有混入单次散射的幻日对。",
    "home.plate.4.id": "图 6",
    "home.plate.4.title": "当前 GUI 的镜头控件。",
    "home.plate.4.desc":
      "quickstart.json，500 万条光线：用实时镜头控件切换至 180° 等积鱼眼。手册另以同一场景的五张 CLI 直接输出比较投影。",
    "home.plate.5.id": "图 5",
    "home.plate.5.title": "编辑两层散射场景。",
    "home.plate.5.desc":
      "当前 GUI 中的 examples/44-parhelia.json，500 万条光线：第一层以概率 1 继续，第二层以概率 0 结束。",

    // Homepage — GUI Showcase
    "home.gui.title": "原生桌面 GUI 与分析工作区",
    "home.gui.subtitle":
      "基于 C++17、Dear ImGui、GLFW 与 OpenGL 3.3 Core 构建。无需手写 JSON，即可交互编辑晶体几何、姿态分布、光路过滤器与相机投影并实时累积渲染。",
    "home.gui.tab.annotated": "主窗口",
    "home.gui.tab.live": "实时渲染预览",
    "home.gui.tab.editor": "晶体 / 姿态 / 过滤器编辑",
    "home.gui.tab.styles": "三维晶体检视模式",
    "home.gui.cap.annotated":
      "当前主窗口：examples/config_example.json，3000 万条光线；包含顶栏、晶体层、Render Preview、Scene/View/Display/Overlay 控件和状态栏。",
    "home.gui.cap.live":
      "当前 GUI：examples/sun-dogs.json，100 万条光线；水平薄片晶与 5° 低太阳形成折射幻日对。",
    "home.gui.cap.editor":
      "quickstart.json 的展开式 Edit Entry：同时显示真实 3D 晶体预览、形状、取向分布与过滤器编辑器。",
    "home.gui.cap.styles":
      "当前 Edit Entry 中的 Shaded 预览；样式选择器还提供 Wireframe、Hidden Line 和 X-Ray。",
    "home.gui.note1.title": "无损实时工作流",
    "home.gui.note1.desc":
      "可随时切换镜头投影、曝光 EV、Channel B−R 色彩诊断与角距辅助线而不中断追踪；点击 Continue 在既有结果上继续追加光线，并可保存为 .lmc 项目文件。",
    "home.gui.note2.title": "太阳与有限距离路灯场景",
    "home.gui.note2.desc":
      "除任意高度角与视直径的太阳光源外，还可将 Light Source 切换为 Lamp（如 examples/street_lamp_halo.json），按米制单位模拟近场钻石尘路灯晕。",
    "home.gui.note3.title": "Analyze 工作区与 Path Inspector",
    "home.gui.note3.desc":
      "由 Render 切换至 Analyze 即可发现全天或选定锥域的贡献光路，并在联动窗口中检视天空曲线、u-Sphere、3D 光线追踪与一维贡献曲线。",

    // Homepage — First Run
    "home.start.title": "快速上手",
    "home.start.subtitle":
      "可直接下载 GitHub Releases 预编译原生包运行，或从源码编译 CLI 与 GUI。",
    "home.start.tab.release": "预编译发行包",
    "home.start.tab.source": "从源码构建",
    "home.start.tab.config": "配置文件结构",
    "home.start.rel.s1": "按平台下载并完整解压发行包；先核对下方系统要求。",
    "home.start.rel.s2": "保留全部随包动态库：Windows 的两个引擎 DLL 须与两个可执行文件放在同一目录；Linux x64 须保留完整的 lib/ 目录。在含 Lumice 的解压目录打开终端。",
    "home.start.rel.s3": "用内置 examples/quickstart.json 做 5 万条光线的冒烟测试，无需另行下载示例。",
    "home.start.rel.s4": "运行下方 CPU 命令，打开 out/img_01.jpg。也可启动 LumiceGUI.exe（Windows）、LumiceGUI.app（macOS）或 LumiceGUI（Linux x64），直接 Run 默认场景。Windows 未签名包可能触发 SmartScreen 的“更多信息 → 仍要运行”。Linux ARM64 仅含 CLI。",
    "home.start.rel.codeLabel": "CPU 首次运行",
    "home.start.src.codeLabel": "编译 CLI 与 GUI（CMake + Ninja + C++17）",
    "home.start.src.note":
      "源码仓库也有 examples 目录。首跑用 examples/quickstart.json 与 --rays 50K；config_example.json 请求 4.5 亿条总光线和四个视图。",
    "home.start.cfg.codeLabel": "四区段 JSON 配置骨架",
    "home.start.cfg.note":
      "单份 JSON 配置文件涵盖 crystal、filter、scene 与 render 四个区段。完整字段、镜头类型与分布说明见 examples/config_example.json 与中文配置指南。",

    // Homepage — Releases & System Requirements
    "home.sys.title": "发行包下载与系统要求",
    "home.sys.subtitle":
      "原生 C++17 桌面与命令行程序（不提供浏览器内仿真）。以下规格全部对应 doc/system-requirements.md。",
    "home.sys.bannerTitle": "GitHub Releases 官方预编译包",
    "home.sys.bannerDesc":
      "CLI 默认使用 CPU 且无需图形会话。GUI 即便在 CPU 模式下追踪，也需要桌面会话和 OpenGL 3.3 Core 驱动（支持的集成显卡即可）。",
    "home.sys.fullGuide": "查看完整系统要求",
    "home.sys.th.pkg": "发行包",
    "home.sys.th.sys": "处理器与系统环境",
    "home.sys.th.feat": "包含程序与加速支持",
    "home.sys.win.sys":
      "64 位 x86 Windows（以 Windows 11 为参考环境）。需安装 Microsoft Visual C++ v14 x64 运行库。启动时自动选择基础版或 x86-64-v3 引擎，AVX2 非必需。",
    "home.sys.win.feat":
      "CLI + GUI · 默认 CPU · 可选 NVIDIA CUDA（计算能力 ≥ 6.1，兼容 CUDA 12.9 的驱动，无需安装 Toolkit）。",
    "home.sys.mac.sys": "Apple 芯片，macOS 13 或更新版本。",
    "home.sys.mac.feat": "CLI + GUI · 默认 CPU · 可选 Apple Metal GPU 追踪。",
    "home.sys.lin64.sys":
      "x86-64 Linux，需兼容 Ubuntu 24.04 的 glibc / libstdc++。GUI 另需 X11、GTK 3 与 libOpenGL。保留 lib/ 目录以便自动选用 x86-64-v4 引擎。",
    "home.sys.lin64.feat": "CLI + GUI · CPU 多核追踪。",
    "home.sys.linarm.sys": "64 位 ARM Linux，需兼容对应 glibc 与 libstdc++ 运行库。",
    "home.sys.linarm.feat": "仅含 CLI · CPU 多核追踪。",
    "home.sys.note1":
      "请完整解压到新目录。CLI 默认使用 CPU（含 --backend auto）；若请求的 GPU 设备或场景特性不可用，CLI 会发出提示并自动回退 CPU，可在输出中查看实际执行的 backend。",
    "home.sys.note2":
      "Windows v5.2.3 将 CUDA 运行库静态链接进各引擎 DLL，无需独立的 cudart64_12.dll；动态链接的 Microsoft C++ 运行库仍须安装 VC++ Redistributable。Windows 7 SP1 x64 CPU 仅作尽力兼容且未经实测。",

    // Homepage — Docs & Dashboards
    "home.docs.title": "文档索引、源码与工程仪表盘",
    "home.docs.subtitle":
      "仓库内维护的双语用户手册与技术参考文档，以及持续更新的工程指标面板。",
    "home.docs.col1": "用户手册",
    "home.docs.col2": "技术参考",
    "home.docs.col3": "开发者与集成",
    "home.docs.overview": "用户手册总览",
    "home.docs.overview.d": "GUI 与 CLI 快速上手路线图",
    "home.docs.concepts": "理解参数",
    "home.docs.concepts.d": "晶体物理、取向、采样、投影与曝光",
    "home.docs.recipes": "配方",
    "home.docs.recipes.d": "使用内置示例的太阳晕与路灯晕",
    "home.docs.faq": "FAQ 与排错",
    "home.docs.faq.d": "启动、配置、噪声与输出帮助",
    "home.docs.install": "获取与安装 Lumice",
    "home.docs.install.d": "下载、解压、各平台首次启动与冒烟测试；可选源码构建",
    "home.docs.guiQuick": "GUI 快速上手",
    "home.docs.guiQuick.d": "首次渲染、预览判读、预设与保存",
    "home.docs.cliQuick": "CLI 快速上手",
    "home.docs.cliQuick.d": "render / benchmark / analyze 子命令详解",
    "home.docs.raypath": "光路分析与 Path Inspector",
    "home.docs.raypath.d": "MC 路径发现、天空图、u-Sphere 与一维曲线",
    "home.docs.config": "配置参考指南",
    "home.docs.config.d": "全部 JSON 字段、镜头类型与散射层选项",
    "home.docs.guiGuide": "GUI 详细指南",
    "home.docs.guiGuide.d": "每个面板与对话框的逐项说明",
    "home.docs.coord": "坐标约定",
    "home.docs.coord.d": "旋转链、轴向符号与 v3 变更说明",
    "home.docs.ev": "自适应亮度",
    "home.docs.ev.d": "相对 / 绝对 EV 锚点与 XYZ 线性可加性",
    "home.docs.sym": "光路对称性",
    "home.docs.sym.d": "P / B / D 过滤开关与等价语义",
    "home.docs.arch": "系统架构",
    "home.docs.arch.d": "源码分层边界、数据流与线程模型",
    "home.docs.dev": "开发者指南",
    "home.docs.dev.d": "构建测试命令、代码规范与策略闸门",
    "home.docs.capi": "C API 文档",
    "home.docs.capi.d": "通过分能力头文件嵌入 Lumice 引擎",
    "home.docs.locSpec": "LOC 历史数据契约",
    "home.docs.locSpec.d": "主干首父统计标尺与 JSON Schema v1",
    "home.docs.siteSpec": "站点构建契约",
    "home.docs.siteSpec.d": "静态构建、子路径与 bench/data.js 保护",
    "home.dash.bench.eyebrow": "工程遥测 · /bench/",
    "home.dash.bench.title": "持续 CI 性能基准",
    "home.dash.bench.desc":
      "直接读取 gh-pages 同级 bench/data.js，追踪 macOS ARM64、Ubuntu ARM64、Ubuntu x86_64 与 Windows MSVC x86_64 的单线程吞吐、多线程吞吐与并行效率。",
    "home.dash.loc.eyebrow": "代码演化 · /loc/",
    "home.dash.loc.title": "代码规模历史（2018–至今）",
    "home.dash.loc.desc":
      "按模块区域、编程语言及 src/ 子目录（含 src/presenter）检视主干首父有效代码行与物理行数，支持按月、按周与近 180 天逐日视图。",
    "home.ack":
      "灵感来自 HaloPoint 2.0 与 HaloSim 3.0；自然光谱色彩渲染由 Spectrum Renderer 驱动。",
    "lightbox.close": "关闭 (Esc)",

    // Benchmarks Dashboard (/bench/)
    "bench.eyebrow": "持续性能遥测",
    "bench.title": "CI 吞吐量与并行扩展基准",
    "bench.lead":
      "直接读取同级目录 bench/data.js（window.BENCHMARK_DATA，由 main 分支上的 github-action-benchmark 自动追加）。可检视精确吞吐量、并行效率、提交上下文、时间间隔与 CI 运行器 CPU 型号。",
    "bench.downloadJson": "下载原始 JSON",
    "bench.meta.updated": "最近更新",
    "bench.meta.runs": "保留运行数",
    "bench.meta.span": "时间跨度",
    "bench.meta.latestCommit": "最新提交",
    "bench.ctrl.metric": "指标视图",
    "bench.ctrl.all3": "全部三项",
    "bench.ctrl.xaxis": "横轴模式",
    "bench.ctrl.xSeq": "运行序号",
    "bench.ctrl.xTime": "日历时间",
    "bench.ctrl.window": "窗口范围",
    "bench.ctrl.winAll": "全部 ({n})",
    "bench.ctrl.winLast": "最近 {n} 次",
    "bench.ctrl.yscale": "纵轴刻度",
    "bench.ctrl.yAuto": "自适应",
    "bench.ctrl.yZero": "从零开始",
    "bench.ctrl.platforms": "平台筛选",
    "bench.legend.showAll": "全选",
    "bench.legend.soloTip": "双击可独显该平台",
    "bench.compare.title": "两次运行对比",
    "bench.compare.base": "基准运行",
    "bench.compare.target": "目标运行",
    "bench.compare.none": "关闭",
    "bench.compare.metric": "对比指标",
    "bench.compare.thPlatform": "平台",
    "bench.compare.thBase": "基准值",
    "bench.compare.thTarget": "目标值",
    "bench.compare.thDelta": "变化",
    "bench.metric.Single-worker Throughput": "单线程吞吐量",
    "bench.metric.Multi-worker Throughput": "多线程吞吐量",
    "bench.metric.Parallel Efficiency": "并行效率",
    "bench.metric.Metal GPU Throughput": "Metal GPU 吞吐量",
    "bench.metricDesc.Metal GPU Throughput":
      "macOS ARM64 Metal 趋势：warm-up 后十个完整 drain 窗口。共享 runner 遥测；精确闸在参照机执行。",
    "bench.metricDesc.Single-worker Throughput":
      "CPU 单工作线程吞吐率；benchmark 将 examples/bench_config.json 的 scene.ray_num 覆盖为 200 万条。",
    "bench.metricDesc.Multi-worker Throughput":
      "CPU 使用 PhysicalCoreCount() 个工作线程，沿用 examples/bench_config.json 中的 1000 万条光线。",
    "bench.metricDesc.Parallel Efficiency":
      "多线程吞吐率 /（单线程吞吐率 × 多线程轮次的实际 worker 数）× 100%。",
    "bench.unit.rays/sec": "条/秒",
    "bench.unit.%": "%",
    "bench.hint":
      "支持鼠标悬停、触屏点按/滑动，或聚焦图表后按 ← / →（Shift ±5，Home / End）逐点查看精确数据。",
    "bench.inspector.run": "第 #{i} / {n} 次运行",
    "bench.inspector.prev": "上一次",
    "bench.inspector.next": "下一次",
    "bench.inspector.missing": "本次运行缺失",
    "bench.inspector.vsPrev": "较上次",
    "bench.inspector.noPrev": "窗口首点",
    "bench.inspector.gapNote": "距上次间隔：{days} 天",
    "bench.table.title": "运行记录表（精确数值）",
    "bench.table.subtitle": "点击任意行可在上方图表中定位该次提交。",
    "bench.table.date": "UTC 日期",
    "bench.table.commit": "提交",
    "bench.table.showMore": "展开窗口内全部 {n} 次运行",
    "bench.table.showLess": "仅显示最近 15 次",
    "bench.scope.title": "测量口径与解读说明",
    "bench.scope.card1.title": "CI 基准测试测量内容",
    "bench.scope.card1.body":
      "每次推送至 main 后，四套 GitHub 托管运行器执行 Lumice benchmark -f examples/bench_config.json。CPU single 使用 1 个 worker 并将光线数覆盖为 200 万；CPU multi 使用 PhysicalCoreCount() 个 worker，沿用配置的 1000 万条。两者均报告条/秒。CI 按 multi /（single × multi 轮次的实际 worker 数）× 100% 计算效率。bench/data.js 保留最近最多 100 次运行。",
    "bench.scope.card2.title": "云端硬件波动与数据间隔",
    "bench.scope.card2.body":
      "GitHub 托管的 x86_64 与 ARM64 节点会分配到不同代际 CPU（如 AMD EPYC 7763 与 9V45、Intel Xeon 8370C 与 6975P-C、Neoverse-N2 与 V3）。判断回归前请先核对检视器中的 CPU 型号。单次运行缺失的平台会在折线中显式断线，不做虚假插值。",
    "bench.empty.title": "基准数据不可用",
    "bench.empty.missing":
      "未能加载同级 bench/data.js 或未定义 window.BENCHMARK_DATA。本页不会构造任何占位数据。",
    "bench.empty.noEntries": "已加载 window.BENCHMARK_DATA，但其中不包含任何基准指标分组。",
    "bench.empty.noSeries": "当前所有平台均已隐藏，请在上方至少启用一个平台。",
    "bench.empty.noRuns": "该指标暂无运行记录。",

    // LOC Dashboard (/loc/)
    "loc.eyebrow": "Git 主干首父演化",
    "loc.title": "代码规模历史（LOC）",
    "loc.lead":
      "由 scripts/loc_history.py 生成的确定性主干首父代码行历史（schema v1，UTC）。支持检视自 2018 年起的长期演化与近 180 天逐日变动，切换目录区域、语言与 src/ 子模块（含 src/presenter）。",
    "loc.meta.branch": "分支",
    "loc.meta.tip": "最新提交",
    "loc.meta.commits": "首父提交数",
    "loc.meta.merges": "含 {n} 次合并",
    "loc.meta.ruler": "统计标尺",
    "loc.kpi.ownSloc": "自有源码 SLOC",
    "loc.kpi.ownSlocSub": "{files} 个文件 · 物理行 {lines}",
    "loc.kpi.srcSloc": "产品源码 src/ SLOC",
    "loc.kpi.srcSlocSub": "{files} 个文件 · 占自有源码 {share}%",
    "loc.kpi.since2025": "较 2025 年底增量",
    "loc.kpi.since2025Sub": "基准 {date}：{val}",
    "loc.kpi.since2025NA": "无 2025 年底基线",
    "loc.kpi.recentDelta": "近 {days} 天净增",
    "loc.kpi.recentDeltaSub": "自锚点 {date}（{val}）",
    "loc.kpi.recentDeltaNA": "窗口前无锚点提交",
    "loc.ctrl.timeline": "时间粒度与范围",
    "loc.ctrl.month": "按月（全历史）",
    "loc.ctrl.week": "按周（全历史）",
    "loc.ctrl.recentDay": "逐日（近 180 天）",
    "loc.ctrl.era2026": "2026 阶段（按周）",
    "loc.ctrl.last30": "近 30 天（逐日）",
    "loc.ctrl.breakdown": "拆解维度",
    "loc.ctrl.viewArea": "按区域",
    "loc.ctrl.viewLang": "按语言",
    "loc.ctrl.viewSrcdir": "src/ 内部模块",
    "loc.ctrl.measure": "行口径",
    "loc.ctrl.sloc": "有效代码行 (SLOC)",
    "loc.ctrl.lines": "物理总行数",
    "loc.ctrl.mode": "图表形态",
    "loc.ctrl.stacked": "堆叠面积",
    "loc.ctrl.compare": "折线对比",
    "loc.ctrl.vendored": "叠加第三方库 (thirdparty)",
    "loc.chart.eraMarker": "2026 架构阶段 ({date})",
    "loc.chart.anchor": "窗口左锚点 ({date})",
    "loc.chart.hint":
      "阶梯后持（step-post）曲线：数值保持至下一活跃周期。支持悬停、触屏点按/滑动，或聚焦图表按 ← / →（Shift ±5，Home / End）。",
    "loc.inspector.period": "周期 {date}",
    "loc.inspector.commits": "本周期含 {n} 次首父提交",
    "loc.inspector.totalOwn": "自有总计",
    "loc.inspector.selectedSum": "已选合计",
    "loc.inspector.peak": "周期内峰值：{val}（{date}）",
    "loc.inspector.share": "占自有 {pct}%",
    "loc.inspector.vendoredTag": "不计入自有总计",
    "loc.inspector.retiredTag": "已于 2026-12 退役",
    "loc.breakdown.srcTitle": "当前 src/ 各子目录明细（最新提交）",
    "loc.breakdown.srcNote":
      "直接来自 latest.by_src_bucket 的逐目录精确计数，包含 src/presenter 以及时间线中归入 other src/ 的子目录。",
    "loc.breakdown.nonCodeTitle": "非代码与排除项清单（最新提交）",
    "loc.breakdown.nonCodeNote":
      "在最新提交快照中单独保留以保证透明度，均不计入自有程序源码 SLOC 与物理行曲线。",
    "loc.breakdown.thDir": "目录",
    "loc.breakdown.thFiles": "文件数",
    "loc.breakdown.thSloc": "SLOC",
    "loc.breakdown.thLines": "物理行",
    "loc.breakdown.thShare": "占比",
    "loc.breakdown.thSize": "体积",
    "loc.loading": "正在加载 loc_history.json…",
    "loc.nonCode.doc": "文档（Markdown、HTML）",
    "loc.nonCode.data": "数据文件（JSON、XML、OBJ、Git LFS 指针）",
    "loc.nonCode.text": "未分类纯文本",
    "loc.nonCode.binary": "二进制资源（图片、图标等）",
    "loc.nonCode.vendored": "第三方随仓代码（当前提交）",
    "loc.nonCode.comments": "注释行（自有源码内）",
    "loc.nonCode.blank": "空行（自有源码内）",
    "loc.nonCode.unclassifiedWarn": "未分类文件（{n} 个）：",
    "loc.scope.title": "统计口径与范围说明",
    "loc.scope.c1.title": "样本总体与时间语义",
    "loc.scope.c1.items": [
      "仅统计主干首父链（git log --first-parent --reverse）：合并提交按合入主干后的完整目录树计入，不展开 PR 内部分支提交。",
      "仅统计常规文件 blob，排除 Git submodule 与符号链接。",
      "所有分桶采用 UTC 日历边界（月初、ISO 周一、UTC 日期），并以阶梯后持方式绘制。"
    ],
    "loc.scope.c2.title": "行度量与排除规则",
    "loc.scope.c2.items": [
      "SLOC 统计剔除空行与按语言规则剥离注释后的代码行（覆盖 C/C++/CUDA/Metal、Python docstring、Shell/PS1/Batch、CMake/配置与 MATLAB）。",
      "物理行数覆盖完全相同的程序源码文件集合（代码 + 注释 + 空行）。现有口径将站点 JavaScript、CSS、HTML 以及文档、JSON 数据排除在这两种度量之外，并非统计仓库中的所有文件。",
      "2026-02 前的 cpp/ 路径已归一化至顶层区域；thirdparty/ 与自有统计分离；src/presenter 独立成列，已退役的 src/raypath 保留历史轨迹。"
    ],
    "loc.scope.specLink": "阅读完整 LOC 数据接口规范 →",
    "loc.empty.title": "LOC 历史数据不可用",
    "loc.empty.missing":
      "无法加载 loc/data/loc_history.json（{reason}）。请运行 scripts/loc_history.py build 并通过 scripts/build_site.py --loc-data 组装，本页不会构造模拟数据。",
    "loc.empty.badSchema":
      "不兼容的 LOC 数据版本 schema_version={found}（需要 1）。请重新生成数据或更新页面。",
    "loc.empty.noPoints": "所选时间范围内没有活跃数据点。",
    "loc.empty.noSeries": "当前所有系列均已隐藏，请在上方至少启用一个系列。",

    // LOC Series Labels
    "loc.series.area.matlab": "MATLAB 原型 (matlab/)",
    "loc.series.area.src": "产品源码 (src/)",
    "loc.series.area.test": "测试代码 (test/)",
    "loc.series.area.build": "构建、CI 与脚本",
    "loc.series.area.bench": "基准代码 (bench/)",
    "loc.series.area.other": "其他自有代码",
    "loc.series.area.thirdparty": "第三方随仓代码（不计入自有）",
    "loc.series.lang.matlab": "MATLAB",
    "loc.series.lang.cpp": "C / C++ / CUDA / Metal / ObjC++",
    "loc.series.lang.python": "Python",
    "loc.series.lang.shell": "Shell / Batch / PowerShell",
    "loc.series.lang.config": "CMake / YAML / TOML / 配置",
    "loc.series.lang.thirdparty": "第三方随仓代码（不计入自有）",
    "loc.series.srcdir.core": "src/core",
    "loc.series.srcdir.server": "src/server",
    "loc.series.srcdir.gui": "src/gui",
    "loc.series.srcdir.presenter": "src/presenter",
    "loc.series.srcdir.analytic": "src/analytic",
    "loc.series.srcdir.raypath": "src/raypath（2026-12 退役）",
    "loc.series.srcdir.other": "其他 src/（config、util、include、launcher）",
  },
};

export function t(lang, key, params = null) {
  const dict = STRINGS[lang] || STRINGS.en;
  let val = dict[key];
  if (val === undefined) {
    val = STRINGS.en[key] !== undefined ? STRINGS.en[key] : key;
  }
  if (typeof val !== "string" || !params) {
    return val;
  }
  return val.replace(/\{(\w+)\}/g, (_, k) =>
    params[k] !== undefined ? String(params[k]) : `{${k}}`
  );
}

export function formatInt(n, lang = "en") {
  if (n === null || n === undefined || Number.isNaN(Number(n))) return "—";
  const locale = lang === "zh" ? "zh-CN" : "en-US";
  return Math.round(Number(n)).toLocaleString(locale);
}

export function formatMetricValue(val, unit, lang = "en") {
  if (val === null || val === undefined || Number.isNaN(Number(val))) return "—";
  const num = Number(val);
  const locale = lang === "zh" ? "zh-CN" : "en-US";
  if (unit === "%") {
    return `${num.toLocaleString(locale, {
      minimumFractionDigits: 1,
      maximumFractionDigits: 1,
    })}%`;
  }
  const unitLabel = t(lang, `bench.unit.${unit}`);
  const formatted = num.toLocaleString(locale, {
    minimumFractionDigits: Number.isInteger(num) ? 0 : 1,
    maximumFractionDigits: 1,
  });
  return `${formatted} ${unitLabel}`;
}

export function formatAxisTick(val, unit = "") {
  if (!Number.isFinite(val)) return "";
  if (unit === "%") {
    return `${Math.round(val * 10) / 10}%`;
  }
  const abs = Math.abs(val);
  if (abs >= 1_000_000) {
    const m = val / 1_000_000;
    return `${Number.isInteger(m) ? m : m.toFixed(2).replace(/\.?0+$/, "")}M`;
  }
  if (abs >= 1_000) {
    const k = val / 1_000;
    return `${Number.isInteger(k) ? k : k.toFixed(1).replace(/\.0$/, "")}k`;
  }
  return String(Math.round(val * 10) / 10);
}

export function formatUtcDateTime(msOrIso) {
  const d = typeof msOrIso === "number" ? new Date(msOrIso) : new Date(String(msOrIso));
  if (Number.isNaN(d.getTime())) return String(msOrIso || "—");
  const iso = d.toISOString();
  return `${iso.slice(0, 10)} ${iso.slice(11, 16)} UTC`;
}

export function formatUtcDate(msOrIso) {
  if (typeof msOrIso === "string" && /^\d{4}-\d{2}-\d{2}$/.test(msOrIso)) {
    return msOrIso;
  }
  const d = typeof msOrIso === "number" ? new Date(msOrIso) : new Date(String(msOrIso));
  if (Number.isNaN(d.getTime())) return String(msOrIso || "—");
  return d.toISOString().slice(0, 10);
}

export function formatSignedDelta(delta, base, unit = "", lang = "en") {
  if (delta === null || delta === undefined || !Number.isFinite(delta)) {
    return { text: "—", cls: "delta-flat" };
  }
  const sign = delta > 0 ? "+" : delta < 0 ? "−" : "";
  const abs = Math.abs(delta);
  const locale = lang === "zh" ? "zh-CN" : "en-US";
  let numStr;
  if (unit === "%") {
    numStr = `${abs.toLocaleString(locale, { maximumFractionDigits: 1 })} pp`;
  } else {
    numStr = abs.toLocaleString(locale, {
      maximumFractionDigits: Number.isInteger(abs) ? 0 : 1,
    });
  }
  let pctStr = "";
  if (unit !== "%" && Number.isFinite(base) && base !== 0) {
    const pct = (delta / Math.abs(base)) * 100;
    const pSign = pct > 0 ? "+" : pct < 0 ? "−" : "";
    pctStr = ` (${pSign}${Math.abs(pct).toFixed(1)}%)`;
  }
  const cls = delta > 0 ? "delta-pos" : delta < 0 ? "delta-neg" : "delta-flat";
  return { text: `${sign}${numStr}${pctStr}`, cls };
}

export function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "—";
  if (bytes >= 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
  if (bytes >= 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${bytes} B`;
}
