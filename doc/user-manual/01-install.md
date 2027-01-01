[中文版](01-install_zh.md)

<a id="install-and-build-lumice"></a>
<a id="prerequisites"></a>
<a id="build"></a>
<a id="release-build-of-the-cli-parallel-install-artefacts-under-buildcmake_installstatic"></a>
<a id="smoke-test"></a>
<a id="common-build-issues"></a>
<a id="further-reading"></a>

# Get & Install Lumice

## 1. Download and extract

Open [GitHub Releases](https://github.com/LoveDaisy/Lumice/releases/latest), choose your system and processor, and extract the **entire archive** into a writable folder. Read [system requirements and GPU options](../system-requirements.md) for supported systems, Windows runtimes and graphics drivers.

| Package | What you can run |
| --- | --- |
| `macos-arm64` | Apple silicon: CLI and `LumiceGUI.app` |
| `windows-x64` | x86-64 Windows: CLI and `LumiceGUI.exe` |
| `linux-x64` | x86-64 Linux: CLI and `LumiceGUI` |
| `linux-arm64` | ARM64 Linux: CLI only |

There is no prebuilt Intel Mac or Windows ARM64 package. For other platforms, see [Build from source](#build-from-source); compatibility is not established by the release matrix.

Keep the executables, libraries, `examples/` and `QUICKSTART.md` together. On Windows retain both engine DLLs beside both executables; on Linux retain the `lib/` tree. Do not mix files from different releases.

## 2. First launch

The GUI needs a desktop and OpenGL 3.3 Core even when tracing on the CPU. The CLI works without a graphics session.

| Platform | Launch from the extracted folder |
| --- | --- |
| macOS | Double-click `LumiceGUI.app` in Finder, or run `open ./LumiceGUI.app` in Terminal. The release app is signed and notarized. Keep it in the extracted folder for the first run so the bundled examples are easy to find. |
| Windows | Install the [VC++ x64 runtime](../system-requirements.md), then open `LumiceGUI.exe`. The Windows package is unsigned: SmartScreen may show “Windows protected your PC”. For the official download you intended to run, choose **More info → Run anyway** if offered. Managed computers may require administrator approval. |
| Linux x64 | In a desktop session, run `./LumiceGUI` from a terminal. Check the system requirements for X11, GTK 3, OpenGL and compatible runtimes. |
| Linux ARM64 | Use the CLI smoke test below; this package has no GUI. |

In a fresh GUI document, press **Run** to render the default scene immediately. Next, [open a bundled example](02-gui-quickstart.md#3-load-the-bundled-example).

## 3. Smoke test

Open a terminal **in the extracted folder**. On macOS/Linux:

```sh
./Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

On Windows PowerShell:

```powershell
.\Lumice.exe -f examples/quickstart.json --rays 50K -o output --backend cpu
```

Expect a successful exit, `Saved:` and `Stats:` output, and **`output/img_01.jpg`**. The 50K-ray image is noisy; use `--rays 5M` for more samples. `--rays` overrides this run's budget without editing the file (positive integer with optional K/M/G suffix). Omitting it uses the config's budget. A successful CLI test does not verify the GUI's graphics driver.

If startup fails, use [FAQ troubleshooting](05-faq.md#6-troubleshooting) and [system requirements](../system-requirements.md). If you use `examples/config_example.json` later, it has four output views and a much larger budget; prefer a `--rays` override for exploration.

<a id="build-from-source"></a>
## 4. Build from source (optional)

Build when you want to develop Lumice or need a platform outside the prebuilt matrix. Use the [developer guide](../developer-guide.md) for authoritative tool versions, platform dependencies and build options. You need a C++17 toolchain, CMake, Ninja and Python 3; GUI builds on Linux also need the OpenGL, X11 and GTK 3 development packages listed there. CPM fetches dependencies automatically and caches them per machine.

From a source checkout's root:

```sh
./scripts/build.sh -j release
./scripts/build.sh -gj release
```

The first command builds the CLI; the second adds the GUI. Static release products install under `build/cmake_install/static/`: `Lumice`, plus `LumiceGUI.app` on macOS, `LumiceGUI.exe` on Windows or `LumiceGUI` on Linux. Shared builds (`-s`) install separately under `build/cmake_install/shared/`.

From the repository root, check the source build with:

```sh
./build/cmake_install/static/Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

## Next steps

[GUI Quickstart](02-gui-quickstart.md) · [CLI Quickstart](03-cli-quickstart.md) · [Understanding Parameters](03-understanding-parameters.md)
