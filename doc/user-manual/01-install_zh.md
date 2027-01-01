[English version](01-install.md)

<a id="安装与构建-lumice"></a>
<a id="前置依赖"></a>
<a id="构建"></a>
<a id="cli-的-release-构建并行产物安装到-buildcmake_installstatic"></a>
<a id="smoke-test"></a>
<a id="常见构建问题"></a>
<a id="延伸阅读"></a>

# 获取与安装 Lumice

## 1. 下载与解压

打开 [GitHub Releases](https://github.com/LoveDaisy/Lumice/releases/latest)，按系统和处理器选包，将**整个压缩包**解压到可写目录。支持的系统、Windows 运行库和显卡驱动见[系统要求与 GPU 选项](../system-requirements.md#中文速览)。

| 发布包 | 可运行的程序 |
| --- | --- |
| `macos-arm64` | Apple 芯片：CLI 与 `LumiceGUI.app` |
| `windows-x64` | x86-64 Windows：CLI 与 `LumiceGUI.exe` |
| `linux-x64` | x86-64 Linux：CLI 与 `LumiceGUI` |
| `linux-arm64` | ARM64 Linux：仅 CLI |

不提供 Intel Mac 或 Windows ARM64 预编译包。其他平台见[源码构建](#build-from-source)；发布矩阵不代表已验证这些平台的兼容性。

保留可执行文件、库、`examples/` 与 `QUICKSTART.md` 的相对位置。Windows 的两个引擎 DLL 须与两个程序同级；Linux 保留 `lib/` 目录。不要混用不同版本的文件。

## 2. 首次启动

GUI 即使用 CPU 追踪，也需要桌面与 OpenGL 3.3 Core。CLI 无需图形会话。

| 平台 | 从解压目录启动 |
| --- | --- |
| macOS | 在 Finder 双击 `LumiceGUI.app`，或在终端执行 `open ./LumiceGUI.app`。发布版已签名并公证。首次运行先保留在解压目录，方便找到内置示例。 |
| Windows | 先安装 [VC++ x64 运行库](../system-requirements.md#中文速览)，再打开 `LumiceGUI.exe`。Windows 包未签名，SmartScreen 可能显示“Windows 已保护你的电脑”。确认是自己准备运行的官方下载后，如提供该选项，可选**更多信息 → 仍要运行**。受管理电脑可能需要管理员批准。 |
| Linux x64 | 在桌面会话的终端运行 `./LumiceGUI`。X11、GTK 3、OpenGL 和兼容运行库要求见系统要求。 |
| Linux ARM64 | 使用下面的 CLI 冒烟测试；该包不含 GUI。 |

新建 GUI 文档后，直接按 **Run** 就能渲染默认场景。接着可[打开内置示例](02-gui-quickstart_zh.md#3-加载内置示例)。

## 3. 冒烟测试

**在解压目录**打开终端。macOS/Linux：

```sh
./Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

Windows PowerShell：

```powershell
.\Lumice.exe -f examples/quickstart.json --rays 50K -o output --backend cpu
```

应正常退出，输出 `Saved:` 和 `Stats:`，并生成 **`output/img_01.jpg`**。50K 光线的图会有噪声；用 `--rays 5M` 增加采样。`--rays` 只覆盖本次预算，不修改文件（正整数，可带 K/M/G 后缀）。省略它则使用配置预算。CLI 成功不代表 GUI 的显卡驱动也已验证。

启动失败见 [FAQ 排错](05-faq_zh.md#6-排错)与[系统要求](../system-requirements.md#中文速览)。之后若用 `examples/config_example.json`，它有四个输出视图且预算很大，探索时宜用 `--rays` 覆盖。

<a id="build-from-source"></a>
## 4. 源码构建（可选）

开发 Lumice 或需要预编译矩阵以外的平台时再构建。工具版本、平台依赖与构建选项以[开发指南](../developer-guide_zh.md)为准。需要 C++17 工具链、CMake、Ninja 和 Python 3；Linux GUI 还需要指南列出的 OpenGL、X11 和 GTK 3 开发包。CPM 自动获取依赖并按机器缓存。

从源码仓库根目录执行：

```sh
./scripts/build.sh -j release
./scripts/build.sh -gj release
```

第一条构建 CLI，第二条增加 GUI。静态发布产物安装到 `build/cmake_install/static/`：`Lumice`，以及 macOS 的 `LumiceGUI.app`、Windows 的 `LumiceGUI.exe` 或 Linux 的 `LumiceGUI`。共享构建（`-s`）单独安装到 `build/cmake_install/shared/`。

从仓库根目录检查源码构建：

```sh
./build/cmake_install/static/Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

## 下一步

[GUI 快速上手](02-gui-quickstart_zh.md) · [CLI 快速上手](03-cli-quickstart_zh.md) · [理解参数](03-understanding-parameters_zh.md)
