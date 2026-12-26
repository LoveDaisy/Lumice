# 远程 CUDA 编译 / 测试流程

> Mac 本机编不了 CUDA，subprocess 自报不可信 → CUDA 改动必须在 **CUDA 参照机**上亲跑。
> 本文档是那套流程的现成 recipe，免每次重新折腾。
>
> ⭐ **本文档正文只写角色，不写主机名。** 「CUDA 参照机（Linux）」「CUDA 参照机（Windows）」
> 具体是哪台机器、仓库在哪、CUDA 装在哪，全部在
> [`machines.md`](machines.md) —— 那是主机绑定的**单一真源**。换机器只改那一份，本文档不动。
> 这个分层是有代价换来的：上一代验证机整体不可用时，正文里每一条写死的 ssh 别名与路径同时
> 失效，把本来仍然有效的协议部分一起拖成了可疑内容。
>
> **与 [`windows-remote-testing.md`](windows-remote-testing.md) 的分工**：那份讲的是 **GUI VSync
> 物理桌面性能测试**（需真实显示器 session）；**本文档**讲的是 **CUDA build + parity/正确性验证**
> （headless 即可）。二者场景正交，别混用。吞吐 bench 口径见
> [`performance-testing.md`](performance-testing.md)。

## 0. 何时需要

- 任何触及 `src/core/backend/cuda_trace_backend.*` 或三后端共享头（`trace_backend.hpp`、
  `pcg_shared.h`、`*_shared.h`）、`SimData`、simulator/server/stats 的改动。
- 验收口径：**CUDA parity battery 30/30**（exit-seam 2 + filter 7 + multi-MS 4 + energy-accounting 11 +
  hostgen-fallback 1 + hit-budget 3 + multi-renderer 2）+（按需）CLI 冒烟。前三个文件的 11 条比较的都是**图像侧**（block-mean corr /
  两后端各自 `flt_buf` Y 总和之比 / 跨 seed 自洽）；后两个文件补的是此前没有任何测试读过的量——
  `snapshot_intensity` 这个标量账本与图像账本在同一后端内部是否自洽（`R = Ysum / snapshot_intensity`
  的 cuda/legacy 比值，单波长场景下 `R` 是常数，容差 0.1%，缺陷签名 +1.74%），以及
  `LUMICE_DISABLE_DEVICE_GEN=1` host root-gen fallback 与 device-gen 的出图 parity（曾整幅全黑而
  battery 全绿）。这两类缺陷复发时图像侧 11 条**结构上不会红**，别只跑前三个文件。
  第六个文件 `test_cuda_hit_budget_parity.py` 盯的是 `max_hits` 预算（含入口面，三后端同数）：
  `max_hits=1` + `entry_exit 3→5` filter 下两侧落地 Y 必须**恒为 0**——一个零对非零的确定性 oracle，
  不靠 ±5% 容差；缺陷签名是 CUDA 多跑一次内部撞面，图像侧 11 条只读到 +0.5%，同样**结构上不会红**。
  第七个文件 `test_cuda_multi_renderer_parity.py`（2 条）是多 renderer 会话的逐 renderer 平面 parity；
  energy-accounting 的第 11 条 `test_cuda_energy_ledger_independent_of_drain_window` 与它是设备 XYZ 平面
  drain-window 精度缺陷（`doc/backends/gpu-single-engine-implementation.md` §10）唯一会红的两处——那次 battery
  4 行红全在这两个文件里，图像侧 11 条一样**结构上不会红**。
- perf bench 才需要锁频 / idle 窗口；**纯正确性验证不需要等窗口**，随时可跑。

## 1. 通用约定（两个角色都适用）

- **un-skip 闸**：CUDA parity pytest 先以 `platform in (Linux, Windows) and
  os.environ["LUMICE_HAS_CUDA"] == "1"` 计算 CUDA 可用谓词，再对其取反做 `skipif`。
  **必须设 `LUMICE_HAS_CUDA=1`** 才会跑。`-DLUMICE_CUDA_ENABLED=ON` 是构建选项。
- **CApiRunner 找 lib**：`LUMICE_LIB` 指向 shared 测试库。Linux 仍需让动态加载器找到
  cudart。Windows 将 cudart 静态链接到使用 CUDA 的目标，无需复制运行库 DLL。
- **parity battery 七文件**：`test/parity-cross-backend/backend/test_cuda_{exit_seam,filter,multi_ms,energy_accounting,hostgen_fallback,hit_budget,multi_renderer}_parity.py`。
- **别信 subprocess 自报**：读 build EXIT、grep 告警、亲看 pytest 计数（`N passed`）。
  ⚠️ 管道会吃掉退出码——`cmd | tail` 的 `$?` 是 `tail` 的。要么读前台命令的 `$?`，
  要么 `set -o pipefail`。
- **arch 表**：本仓库默认 `CMAKE_CUDA_ARCHITECTURES` 以 `61-virtual` 为 PTX floor。
  ⚠️ **CUDA 13 已移除 `compute_61`**，用它构建会直接 `nvcc fatal`，与你改的东西无关。
  参照机须装 CUDA 12.x。默认表在 floor 之上按 toolkit 版本门控追加原生 SASS（12.9 上是
  `sm_75/86/89/120`，两台参照机的 RTX 5090 已在其中）；只有卡的 sm 不在默认表里时，做吞吐
  bench 才需要显式追加与卡匹配的 `-real` arch，否则跑的是驱动 JIT 出来的 PTX 而非原生 SASS
  （详见 [`machines.md`](machines.md) 的「已知坑」）。

## 2. CUDA 参照机（Linux）

本节命令假设你已按 [`machines.md`](machines.md) 设好这几个绑定（值在那份文件里，不在这里）：

| 变量 | 含义 |
|---|---|
| `$HOSTALIAS` | 该角色的 ssh 别名 |
| `$REPO` | 机器上的仓库路径 |
| `$ENVSH` | 环境激活脚本（设 CUDA 版本 + venv + arch 表） |

- **同步改动**：仓库是 git 工作树，改动经局域网 rsync 推送即可：
  ```bash
  rsync -az --exclude '__pycache__' src/ $HOSTALIAS:$REPO/src/   # test/ 同理
  ```
  ⚠️ 首次同步整棵树时**别在机器上从 GitHub 拉**——见 `machines.md` 的网络实测，
  从开发机 rsync 过去快得多，CPM 依赖源码缓存尤其（省掉全部依赖下载）。它默认落在
  机器级的 `~/.cache/lumice-cpm`（**不在** `build/` 下），两端同路径，
  一份服务该机器上的所有 clone 与 worktree——命令见 `machines.md` 的网络那一条。

- **build**（shared flavor，parity 需要 `.so`）：
  ```bash
  ssh $HOSTALIAS "bash -lc 'source $ENVSH && ~/lumice-build-cuda.sh'"
  ```
  判据 = 日志里 `CONFIGURE_EXIT` / `BUILD_EXIT` / `INSTALL_EXIT` **三个都是 0**。
  单 TU 强制重编：删掉对应 `.o` 再 `ninja` 那个 target。
  既有噪声告警（与改动无关，别追）：`nvcc warning : Support for offline compilation for
  architectures prior to '<compute/sm/lto>_75' will be removed`（这是 `61-virtual` floor 的
  必然产物）、spdlog/fmt 的 `#128-D loop is not reachable`、`math.hpp` 的 C4305 truncation。

- **parity（⭐首选 pytest）**：
  ```bash
  source $ENVSH
  export LUMICE_HAS_CUDA=1 LUMICE_CUDA_ENABLED=1
  # liblumice_testapi, not liblumice: the ctypes harness loads the test-only superset
  # (same objects + LUMICE_TEST_* hooks; see test/e2e/capi_runner.py).
  export LUMICE_LIB=$REPO/build/Release/shared/lib/liblumice_testapi.so
  export LD_LIBRARY_PATH=$REPO/build/Release/shared/lib:$LD_LIBRARY_PATH
  python -m pytest -v -m slow \
    test/parity-cross-backend/backend/test_cuda_{exit_seam,filter,multi_ms,energy_accounting,hostgen_fallback,hit_budget,multi_renderer}_parity.py
  ```
  判据 = 退出码 0 且看到 `30 passed`。
  - 历史坑（**已修复**，留档以免误判为新问题）：这套 pytest 曾 `Fatal Python error: Aborted`
    （`free(): invalid next size`），根因是 `test/e2e/capi_runner.py` 的 ctypes 镜像结构
    （`LUMICE_RenderResult` / `LUMICE_ServerConfig`）比 C 侧头文件 sizeof 小 8/4 字节，
    每次 poll 堆越界写、污染相邻堆块。现已补齐 ctypes 字段 + C++ 侧
    `static_assert(sizeof(...))` 编译期护栏。**再遇到类似崩溃属新问题，别按旧结论绕过。**
  - ctest 的 `CudaMultiMsParity` 可能因 cmake `PYTEST_EXECUTABLE` cache 指向不存在的路径而
    Not Run；直接 `python -m pytest` 绕过。（在激活了 venv 的 shell 里 configure 可以让
    cmake 找到正确的 pytest，`find_program(... HINTS ENV PATH)`。）

- **gtest parity（快速冒烟补充）**：C++ `parity_test` 只要 ~1s，适合改完先跑一遍再上 pytest 全量：
  ```bash
  export LUMICE_HAS_CUDA=1 LUMICE_CUDA_ENABLED=1
  export LD_LIBRARY_PATH=$REPO/build/Release/shared/lib:$LD_LIBRARY_PATH
  $REPO/build/Release/shared/bin/parity_test --gtest_filter="Cuda*:*ComponentMask*"
  ```
  覆盖 `CudaRichExit`（含 2 个 in-test `GTEST_SKIP`）、`CudaBackendCrystalCount`、
  `CudaRngHiWiring`、`CudaComponentMaskParity`（染色 parity）、`CudaKShapeFilterParity`。
  **判据 = 进程退出码 0 且 0 failed**（skip 不算失败）。

- **染色密度验证**（任何 Y-lane composite 改动的功能门——parity 只测 mask，密度是它的盲区）：
  three_arcs 2M 跑 `--backend cuda` vs `--backend cpu`，比 `img_01_components.jpg` 的 lit-px
  密度（`test/e2e/image_utils.py::classify_pixels_by_color_direction`）。健康时两者接近。

- **CLI 冒烟**：
  ```bash
  $REPO/build/cmake_install/shared/Lumice -f examples/config_example.json --backend cuda -o /tmp
  ```
  （`-o` 是**目录**不是文件。）确认日志里有 `preferred_backend=cuda → routing via CudaTraceBackend`，
  且**没有** `falling back`，再 grep `Stats: ... crystals=N`。
  `examples/config_example.json` 有 4 个 renderer；一个 CUDA 会话最多服务
  `kMaxRenderersDeviceCuda`（4）个 renderer（每个一张 device 面，exit tail 逐 renderer 投影），
  与 C API 解析期接受的上限相同，所以今天没有任何能到达 simulator 的 config 会因 renderer
  数量在 CUDA 上回退。若这条冒烟仍然打印 `TraceBackend carries at most 1 renderer(s)`，
  跑的是一个旧二进制（同步了源码没有重编——见下方 rsync 保 mtime 的坑）。这条冒烟证明的是
  **路由**；要证明算得对，用 parity battery。

- **GUI 测试**：该机是 WSL，`gui_test` 需要 `xvfb-run`（WSLg 的 X server 在 ssh 会话里不可达）：
  ```bash
  xvfb-run -a build/Release/static/bin/gui_test \
    --fixed-dt --filter "modal_layout,defaults_panel_layout" --no-user-config
  ```
  这两组正是 CI 在软件光栅下运行的组。⚠️ **完整视觉池里的 `crystal_preview_*` 与
  `capture_harness` 场景在软件光栅下达不到 40 dB 阈值**，属已知边界，不是回归——
  判据与可运行组的界定见 `testing-architecture.md`。

## 3. CUDA 参照机（Windows）

绑定同样见 [`machines.md`](machines.md)（仓库路径、BuildTools 路径、CUDA 路径、构建脚本名）。

- **同步改动**：`scp` 到带盘符冒号的深层路径会解析失败 → **tarball 法**：
  ```bash
  git diff --name-only <base>..HEAD -- src/ test/ > files.txt
  tar czf changed.tgz -T files.txt
  scp changed.tgz $WINALIAS:C:/lumice-test/changed.tgz     # 浅路径 scp OK
  ```
  再在机器上解包到仓库根。（Windows 10+ 自带 `tar` = bsdtar。）
  验证：`Select-String -Path <file> -Pattern <新符号>`。

- **PS over ssh 通用坑**（⭐ 每次都会撞）：默认 shell 是 **PowerShell 5.1**——
  `&&` 不是有效语句分隔符；内联引号 + 中文 locale 极易乱码或解析错；本地 bash 还会先吃掉 `$`。
  ⇒ **一律写 `.ps1` / `.bat` 文件 scp 过去再执行**（`powershell -NoProfile -ExecutionPolicy
  Bypass -File` 或 `cmd /c`），或用 `powershell -EncodedCommand`（UTF-16LE + base64）传整段。

- **build**：调 `machines.md` 里记的构建脚本；它内部 `call vcvars64.bat`、把 BuildTools 自带的
  cmake/ninja 与 CUDA 的 `bin` 加进 PATH，然后 configure + build + install。
  判据 = `CONFIGURE_EXIT` / `BUILD_EXIT` / `INSTALL_EXIT` 三个都是 0。
  ⚠️ 长时间构建**别用 `Start-Process` 分离**（实测会静默失败、日志为空）；
  要么同步跑（我方 bash 用后台任务拿 notification），要么用 `schtasks` 建一次性计划任务。

- **⚠️ 这条路径的「编译」那一半现在 CI 也走了，「运行」那一半仍然只在这台机器上。**
  历史状态（2026-09-09 之前）：主矩阵的四个 build job 开了 `BUILD_TEST` 但没开 CUDA、两个 CUDA
  编译 job 开了 CUDA 但没开 `BUILD_TEST`——**两半都在，交集为空**，而且这个空交集是**全平台**的，
  不是 Windows 特有（Windows 只是代价最先显形的那一侧）。这个缺口一次攒下三处 MSVC 不兼容
  （两个 `test_cuda_*` 用 POSIX `setenv`/`unsetenv`、一个 bench 文件用 `M_PI`），
  三周无信号，直到这台机器第一次以 `BUILD_TEST=ON` + CUDA 构建才炸出来；它们已经修掉
  （`test/support/env_var.hpp` 是全树唯一持有该 `#ifdef` 的地方）。
  现在 `cuda-compile` 与 `windows-cuda-compile` 两个 job 都以 `BUILD_TEST=ON` + `BUILD_GUI=OFF`
  配置，`test/{unit-correctness,parity-cross-backend}/backend/test_cuda_*.cpp` 那 5 个 TU 真的会被
  编译，同类语法 / 可移植性缺陷在 PR 上当场报错。
  `scripts/ci_verify_cuda_test_tus.sh` 再断言这 5 个 TU 至少各选中一个 case——`gtest` 在 filter
  匹配 0 个时退出码是 0，裸跑 ctest 在「TU 仍被编成空文件」时照样绿，这条断言就是为堵这个假绿而存在。
  ⛔ **但这只买到编译覆盖。** CI runner 没有 GPU，那些 case 一律走 `ShouldSkipCudaTests()` /
  `CudaDeviceAvailable()` 报 SKIPPED；`LUMICE_HAS_CUDA` 也没有任何 CI job 设过。
  ⇒ 动 `test/` 或 `bench/` 后可以先看 CI 的这两个 job 判断「编不编得过」，
  但凡涉及 CUDA 运行时行为（parity、数值、吞吐），仍然必须在这台机器上真跑本节的协议，
  别把 CI 的绿当成运行时也验过了。

- **Windows 发布包验证**。在目标提交上手动运行 Release 工作流（`workflow_dispatch`，不打 tag），
  下载 `lumice-windows-x64` 制品，取出其中的产品 ZIP。记录提交、工作流链接和脚本打印的 SHA-256。
  在同一提交的源码根目录用 `python -m pip install pefile==2024.8.26` 准备检查工具。
  `python scripts/check_windows_package.py FILE.zip --win7 DIR` 用
  [WinExports](https://github.com/learn-more/winexports/tree/master/data/exports/nt61_x64)
  的 `nt61_x64` 目录核对系统 DLL 符号。VC/UCRT、转发和运行时加载须另验。
  在支持 x86-64-v3 的 Windows CUDA 参照机分别加 `--smoke cuda` 和 `--smoke fallback`。
  后者仅对子进程设 `CUDA_VISIBLE_DEVICES=-1`，模拟设备不可用，不等于卸载驱动。
  两者都从空目录解压，子进程 PATH 只保留系统目录，分别检查两个引擎的
  CPU 和 CUDA 请求、实际后端、射线数与回退。图形桌面另按[用户步骤](../system-requirements.md#checking-an-older-windows-pc)
  验证 GUI。以下 parity 测试仍用测试库。

- **parity**：
  ```bat
  set LUMICE_HAS_CUDA=1
  set LUMICE_LIB=<仓库>\build\Release\shared\bin\lumice_testapi.dll
  set PYTHONUTF8=1
  python.exe -m pytest -v -m slow test\parity-cross-backend\backend\test_cuda_exit_seam_parity.py ^
    test\parity-cross-backend\backend\test_cuda_filter_parity.py ^
    test\parity-cross-backend\backend\test_cuda_multi_ms_parity.py ^
    test\parity-cross-backend\backend\test_cuda_energy_accounting_parity.py ^
    test\parity-cross-backend\backend\test_cuda_hostgen_fallback_parity.py ^
    test\parity-cross-backend\backend\test_cuda_hit_budget_parity.py ^
    test\parity-cross-backend\backend\test_cuda_multi_renderer_parity.py
  ```
  判据同 Linux：退出码 0 且 `30 passed`（前五个文件 `22 passed` 在这台机器上实测跑通过，2026-09-16，
  其时 filter 文件还没有两条低对称形状场景；
  第六、第七个文件加入后尚未在 Windows 侧实测，它们与前五个走同一条 ctypes 路径，没有 Windows 特有的依赖）。
  `LUMICE_LIB` 指向 `lumice_testapi.dll`，不是 `lumice.dll`——同 §2 的理由，ctypes harness
  加载的是带 `LUMICE_TEST_*` 钩子的测试超集（`test/e2e/capi_runner.py::lib_candidates` 是权威）。
  - ⚠️ **`set PYTHONUTF8=1` 必带**：中文 Windows 控制台默认 GBK codec，parity 测试的
    docstring/traceback 若含非 ASCII 字符（数学符号、破折号），pytest 渲染输出时会
    `UnicodeEncodeError` 崩掉 —— parity 已算完但断言未执行，**假失败遮蔽真结果**。
    `PYTHONUTF8=1` 强制 Python UTF-8 I/O，与 locale 无关。测试消息串本身已改 ASCII（治本），
    此为第二道保险。

- **吞吐 bench**：⚠️ `scripts/bench_throughput.py` 的默认二进制探测**不带 `.exe`**
  ⇒ Windows 上必须显式 `set LUMICE_BENCH_BIN=<仓库>\build\cmake_install\static\Lumice.exe`，
  否则 preflight 直接报 `Binary missing or not executable`。

## 4. 一次完整改动的推荐顺序

1. 本机改代码 + Mac build/单测/Metal parity（`./scripts/test.sh quick`）。
2. 同步到 CUDA 参照机（Linux rsync / Windows tarball）。
3. 各自 build，**逐个查 EXIT 码 + grep 告警**。
4. Linux 和 Windows 参照机分别跑 CUDA parity battery（七个文件），核对实际运行数量和退出码，不能只验编译。
5.（按需）CLI 冒烟核路由与 `Stats`、染色密度门。
6. commit + push + PR，CI 的 `windows-cuda-compile` job 再兜一层 Windows 编译。

> ⚠️ **两个 CUDA 参照机角色目前由同一台物理机的两个环境承担**（见 `machines.md`）。
> 因此第 3、4 步**不要并行跑**——共享 CPU 与 GPU 会让任何吞吐数字失真，
> 正确性验证也会被拖慢到看起来像挂起。

## 5. Lamp placement 参数寻址回归（nvcc 12.9.86）

`EmitPlacedToDeviceXyz` 的 `DeviceParams` 必须按 const reference 传入。该参数只读；
共享 `divergent::SampleEvent` 的值参数、采样顺序、权重和物理公式不需要改变。
修复依据 GalliumBoride 的
[`2f2b1824dc72ca8794653950d38ffbefedca8249`](https://github.com/GalliumBoride/Lumice/commit/2f2b1824dc72ca8794653950d38ffbefedca8249)，
并在本仓 `ca9c818c7`（API 506，64 hits）重新编译核实，未导入上游分支的其他改动。

### 地址来源与生成代码判据

在 Linux nvcc **12.9.86**、Release `-O3 -DNDEBUG -std=c++17`、默认精度
（没有 `--use_fast_math`）的真实 `cuda_trace_backend.cu` 上，
`trace_single_ms_kernel<true, false>` 和 `<true, true>` 都有错误的参数地址到 local 地址转换。
ELF 的 kernel 参数表将 `DeviceParams` 标为 ordinal 59、offset `0x36c`、size `0xf0`。
加上 kernel 参数 ABI 起点 `0x160`，该值在 constant bank 0 的 `0x4cc` 处。
以下是修复前 sm_75 全出口 Lamp kernel 的实际 SASS，省去无关指令：

```text
/*ea30*/ MOV   R0, c[0x0][0x40]
/*ea50*/ IADD3 R0, R0, 0x160, RZ
/*ea70*/ IADD3 R0, R0, 0x36c, RZ
/*ea80*/ IADD3 R191, R0, -c[0x0][0x20], RZ
...
/*33770*/ LDL R13, [R191+0x8]
/*33780*/ LDL R12, [R191+0xc]
/*33790*/ LDL R11, [R191+0x4]
/*337a0*/ LDL R10, [R191+0x10]
```

`c[0][0x40]` 提供参数区地址来源；`c[0][0x20]` 用于 generic → local 转换。
这里把参数区的地址当成了线程 local 存储。后续 `LDL` 读的是 Lamp center/radius 等字段，
却没有指向 `R1` 所属线程栈中的副本。对照同一 kernel 中正确的临时副本，
它们先从 `c[0][0x4cc + field_offset]` 取值，写入 `[R1 + stack_offset]`，再用 `LDL` 读取。
这是生成代码的地址空间错误，不是光线预算、几何越界或采样容差问题。

| 原生代码目标 | 修复前参数区 → local 转换起点（全出口 / 单出口） | 修复后 |
|---|---|---|
| sm_75 | `0xea30` / `0x333f0` | 两处错误链均消失 |
| sm_86 | `0xe340` / `0x326b0` | 两处错误链均消失 |
| sm_89 | `0xe340` / `0x326b0` | 两处错误链均消失 |

const reference 保留了 kernel 参数的来源，让编译器正确取值和物化后续采样副本。
不要把“PTX 中出现 `cvta.local`”本身当作缺陷：合法的 device 函数值参数也可物化到 local。
须追踪真实 kernel 的调用、参数表、地址转换以及最终加载指令。
上述 PC、寄存器和 ordinal 仅适用于该基线和工具链，不是跨版本固定的匹配字符串。

### 重放与证据边界

1. 在同一独占参照机上分别构建当前版本与仅撤回该参数修改的对照版本。
   开启 `CMAKE_EXPORT_COMPILE_COMMANDS=ON`，保存 CUDA TU 的完整编译命令、源码 SHA256、
   nvcc 版本、configure/build/install 退出码和产物 SHA256。使用项目默认架构表。
2. 对真实 CUDA 对象运行 `cuobjdump --dump-elf` 和 `cuobjdump --dump-sass`，
   分别保存原始输出；结合 kernel 参数表追踪上述两种 Lamp specialization 的地址来源。
   若需 PTX，按 compile_commands 中同一命令添加 `--keep --keep-dir <独占绝对目录>`
   重编该 TU，保留各目标的 PTX；不得用缩小的替身 kernel 代替真实路径。
   带源码行号的辅助编译用 `--generate-line-info`，以 `nvdisasm -g -c` 读 cubin，
   并将其额外编译标志与原始产品编译分开记录。
3. 按 §2/§3 跑七文件 CUDA parity battery，以及完整
   `test/parity-cross-backend/backend/test_divergent_light_parity.py`。
   C++ filter 使用 `Cuda*:*ComponentMask*:DivergentAllocation.Cuda*`，保存 XML 和每项 skip。
   Lamp 测试必须断言真实 CUDA 路由且无 fallback，并读取非零、有限的设备 XYZ/placement tally；
   不能只检查请求了 CUDA 或进程返回 0。

本次受影响 sm_75/86/89 的证据来自上述生成代码对照；原生执行来自参照机 sm_120，
两种证据分别成立。sm_120 原版没有该错误链，其运行通过不能证明受影响目标已修复。
compute_61 的前后 PTX也已生成，但本次没有 sm_61 原生执行或对应 SASS 判据，
不据此推断它是否受影响。仍须通过项目的本地 inner、冻结 quick、fresh shared + slow 和 PR CI。
