# System requirements for Lumice downloads

[Download a release](https://github.com/LoveDaisy/Lumice/releases/latest) · [Get & Install](user-manual/01-install.md) · [获取与安装](user-manual/01-install_zh.md) · [中文速览](#中文速览)

**The CLI can simulate on the CPU without a graphics session.** The GUI needs a
desktop session and an **OpenGL 3.3 Core** driver even when tracing on the CPU.
Integrated graphics can provide this. Remote desktops and virtual machines may
expose an older OpenGL version than the physical GPU supports.

| Download | Processor and system | Programs and acceleration |
| --- | --- | --- |
| `windows-x64` | 64-bit x86 Windows. Windows 11 is the reference system. Install the [Microsoft Visual C++ v14 x64 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist) and keep Windows updated. | CLI and GUI, optional NVIDIA CUDA |
| `macos-arm64` | Apple silicon, macOS 13 or later | CLI and GUI, optional Metal |
| `linux-x64` | x86-64, glibc and libstdc++ compatible with the Ubuntu 24.04 build. The GUI also uses X11, GTK 3 and libOpenGL. | CLI and GUI, CPU |
| `linux-arm64` | 64-bit ARM Linux with compatible glibc and libstdc++ runtimes | CLI only, CPU |

No prebuilt packages are provided for Intel Macs or Windows ARM64. For other
platforms, see the [source build instructions](user-manual/01-install.md#build-from-source); the
release matrix does not establish compatibility for those systems.

Extract the **entire** archive to a new directory. Windows selects the baseline
engine or x86-64-v3 automatically, checking CPU instructions and OS support for
saving vector registers. AVX2 is optional. Keep both engine DLLs beside both
executables. On Linux x64 keep the `lib/` tree intact so glibc can select the
x86-64-v4 engine on capable systems. The Windows launcher also accepts
`--isa=baseline` or `--isa=x86-64-v3` to override automatic selection, for example
`Lumice.exe --isa=baseline -f config.json`. Use x86-64-v3 only when both the CPU
and OS support it.

## Optional GPU tracing

The CLI defaults to CPU, including `--backend auto`. Request `--backend cuda`
on Windows or `--backend metal` on macOS. The GUI shows **Use GPU** when a
usable device is detected. If the requested device is unavailable, the CLI
warns and uses CPU. Incompatible scenes can also fall back to CPU. Check the
reported `backend` after a run to see which path ran.

For Windows CUDA acceleration use an NVIDIA GPU with compute capability 6.1
or newer and a driver compatible with CUDA 12.9. A current driver for your card
is recommended. Older drivers may lack the [PTX compilation support](https://docs.nvidia.com/deploy/cuda-compatibility/minor-version-compatibility.html)
needed by some cards. The [Windows reference machine](testing/machines.md)
uses an RTX 5090 D. The CUDA Toolkit is a build dependency only.

**Windows v5.2.3 packaging.** The CUDA runtime is statically linked into each
engine DLL; no separate `cudart64_12.dll` is required. The Microsoft C++ runtime
remains shared, so the VC++ Redistributable is still required. For older downloads
that require a separate CUDA runtime DLL, upgrade to v5.2.3 and extract the entire
archive rather than mixing files from different versions.

## Checking an older Windows PC

Windows 7 SP1 x64 CPU use is **best effort and unverified**. CUDA acceleration
on Windows 7 is outside the target. Even without a separate CUDA DLL, startup
can fail if any of the following are missing.

- The [DLL search flags](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-loadlibraryexa)
  provided by KB2533623 or a superseding update.
- The [Universal CRT](https://learn.microsoft.com/en-us/cpp/windows/universal-crt-deployment)
  (KB2999226 or a superseding update).
- An x64 VC++ runtime compatible with both the build tools and the OS. The
  current v14 Redistributable does not list Windows 7 as supported. We have
  no verified runtime combination for Windows 7.

To test a candidate with the embedded CUDA runtime, save the matching
[example configuration](../examples/bench_config.json) as `bench_config.json`
beside the freshly extracted files. In Command Prompt run the following.

```bat
Lumice.exe --help
Lumice.exe benchmark -f bench_config.json --backend cpu
Lumice.exe benchmark -f bench_config.json --backend cuda
LumiceGUI.exe --no-user-config -v
```

Expect positive `rays` and `"backend":"cpu"` in the benchmark output on a PC
without CUDA. The CUDA request should also warn that it is using CPU. In the
GUI leave **Use GPU** off if shown, run the default scene and check that the
ray count increases and an image appears. Report the ZIP name and SHA-256,
OS updates, runtime and graphics driver versions, console output and any
error dialog. A successful CLI run checks only the CLI.

## 中文速览

- 在[下载页](https://github.com/LoveDaisy/Lumice/releases/latest)按系统和处理器选包，完整解压到新目录。CLI 默认用 CPU，无需显卡加速。GUI 即使用 CPU 仿真也需要桌面会话和 **OpenGL 3.3 Core** 驱动，支持该版本的集显即可。
- Windows x64 以 Windows 11 为参考环境。安装 [VC++ v14 x64 运行库](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist)，保留两个引擎 DLL。程序自动选择基础版或 x86-64-v3，无需 AVX2；可用 `--isa=baseline` 强制基础引擎，仅在 CPU 与系统支持时用 `--isa=x86-64-v3`。
- Windows 可选 NVIDIA 加速，需要计算能力至少 6.1 的显卡和兼容 CUDA 12.9 的驱动，无需安装 Toolkit。GUI 检测到可用设备才显示 **Use GPU**。CLI 请求 `--backend cuda` 时若设备不可用，会提示并回退 CPU。查看输出的 `backend` 确认实际后端。
- **v5.2.3** 将 CUDA 运行库静态链接进各引擎 DLL，无需独立的 `cudart64_12.dll`；VC++ 运行库仍为动态链接，须安装 Redistributable。旧下载若依赖独立 CUDA DLL，请升级并完整解压 v5.2.3，不要混用版本文件。Win7 SP1 x64 仅尝试兼容 CPU，尚未实测。加载器更新、UCRT 和兼容的 VC++ 运行库仍可能阻止启动，详见[试跑步骤](#checking-an-older-windows-pc)。
- macOS 包需要 Apple 芯片和 macOS 13 或更新版本，可用 Metal。Linux 发布包用 CPU，x64 GUI 需要 X11、GTK 3 和 libOpenGL，ARM64 包仅含 CLI。不提供 Intel Mac 或 Windows ARM64 预编译包；其他平台可参考[源码构建](user-manual/01-install_zh.md#build-from-source)，发布矩阵不代表已验证这些平台兼容性。
