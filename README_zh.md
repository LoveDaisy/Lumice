# Lumice

[English version](README.md)

C++17 编写的冰晕光线追踪模拟器：通过追踪光线在冰晶中的折射 / 反射来重现自然冰晕图样。
速度快、支持基于光谱的自然色彩渲染、原生支持任意多重散射场景。CLI 与 GUI 共享同一套
模拟内核。

灵感来自 [HaloPoint 2.0](https://www.ursa.fi/blogi/ice-crystal-halos/author/moriikon/) 与
[HaloSim 3.0](https://www.atoptics.co.uk/halo/halfeat.htm)。

[项目主页](https://lovedaisy.github.io/Lumice/) · [下载 Lumice](https://github.com/LoveDaisy/Lumice/releases/latest) · [系统要求与 GPU 加速](doc/system-requirements.md#中文速览) · [CI 性能基准](https://lovedaisy.github.io/Lumice/bench/) · [代码规模历史](https://lovedaisy.github.io/Lumice/loc/)

<img src="doc/figs/sim05E_50M.jpg" width="600">

*`examples/config_example.json` 的 CLI 直接输出，第 1 视图，4.5 亿条光线，CPU seed 7。*

## 功能特点

* **速度快。** 明显快于 HaloPoint：单次散射场景每秒约 300–400 万条光线；两层全
  散射（`prob=1.0`，所有光线必经两次晶体交互）每秒约 40–60 万条。

* **自然光谱色彩。** 基于 [Spectrum Renderer](https://github.com/LoveDaisy/spec_render) 的
  波长感知渲染，可还原真实冰晕的色彩层次。

* **多重散射支持。** 任意多重散射场景（例如随机柱晶上方的板状冰晶层）皆为一等公民，
  下图为渲染得到的 44° 幻日。

  <img src="doc/figs/44-degree parhelia.jpg" width="500">

  *`examples/44-parhelia.json`，500 万条光线，CPU seed 7：两次经过过滤的片晶折射。*

* **光路分析。** 发现哪些路径向场景或天空区域贡献光，再用联动视图检视天空曲线、晶体姿态
  与光学贡献——见[光路分析与 Path Inspector](doc/user-manual/06-raypath-analysis_zh.md)。

## 快速开始

构建 CLI 并运行内置示例，多数读者 5 分钟即可上手。

~~~bash
# 1. 构建（release，多线程）—— 安装至 build/cmake_install/static/
./scripts/build.sh -j release

# 2. 运行示例模拟
./build/cmake_install/static/Lumice -f examples/config_example.json
~~~

CLI 会输出进度信息，并在当前工作目录写出 4 张 JPEG 渲染图（`img_01.jpg` … `img_04.jpg`）。

<img src="doc/figs/cli_screenshot_01.jpg" width="600">

*`quickstart.json`、5 万条光线命令的 CLI 输出记录；下方目录示例图使用完整的 4.5 亿条光线预算。*
<img src="doc/figs/example_img_01.jpg" width="500">

> **运行时长。** 该示例追踪 9 段光谱 × 5 千万条光线。多核现代机器**约 2 分钟**；
> 较老笔记本可能更长。如仅做冒烟测试，可临时把配置中的 `"ray_num"` 改为
> `100000` 加速完成。

如需带实时预览的交互式工作流，参考下文 GUI 一节。

## 配置文件

Lumice 读取单个 JSON 文件，包含 **crystal**（晶体）、**filter**（光路过滤器）、
**scene**（光源 + 光线预算 + 多重散射层）以及 **render**（镜头、视角、分辨率、辅助网格）
四个区段。[`examples/config_example.json`](examples/config_example.json) 是规范参考，
也是上面 Quick start 实际运行的内容。

最简骨架如下：

~~~json
{
  "crystal": [{ "id": 1, "type": "prism", "shape": { "height": 1.2 } }],
  "filter": [],
  "scene": {
    "light_source": { "type": "sun", "altitude": 20.0, "spectrum": "D65" },
    "ray_num": 50000000,
    "max_hits": 7,
    "scattering": [{ "prob": 0.0, "entries": [{ "crystal": 1 }] }]
  },
  "render": [
    { "id": 1, "lens": { "type": "fisheye_equal_area", "fov": 180 }, "resolution": [1920, 1080] }
  ]
}
~~~

完整字段（每个区段、每种镜头、每个散射选项）见
[`doc/configuration_zh.md`](doc/configuration_zh.md)。

## GUI 概览

GUI 前端（`./scripts/build.sh -gj release` 构建，Linux/Windows 用 `./build/cmake_install/static/LumiceGUI`，macOS 用 `open ./build/cmake_install/static/LumiceGUI.app` 启动）
让你在带实时 3D 预览的界面里编辑晶体 / 场景 / 渲染参数，切换镜头投影，并查看模拟产物，
不必手工编辑 JSON。

<img src="doc/figs/gui_screenshot_example_06.jpg" width="700">

*当前 GUI：`examples/config_example.json`，3000 万条光线（GUI 预览；CLI 首图使用完整的 4.5 亿条预算）。*

GUI 面板涵盖晶体几何与姿态分布、镜头与视角、光路过滤器、多重散射层、`.lmc` 项目保存
与加载等功能。每个面板（含所有镜头投影、晶体预览模式、编辑弹窗）的逐项说明位于
[`doc/gui/gui-guide_zh.md`](doc/gui/gui-guide_zh.md)。

要模拟有限距离的路灯，在 **Light Source** 中选择 **Lamp**，也可以直接 Open
[`examples/street_lamp_halo.json`](examples/street_lamp_halo.json) 后 Run。
[GUI 指南的 Scene 章节](doc/gui/gui-guide_zh.md#scene场景) 说明了米制单位、光束与晶层控件，以及当前限制。

## 文档

| 文档 | 目标读者 | 内容概括 |
|------|----------|----------|
| [文档索引](doc/README_zh.md) | 所有人 | 文档总览与导航 |
| [配置指南](doc/configuration_zh.md) | 用户 | 所有 JSON 字段、所有镜头类型、所有散射选项 |
| [自适应亮度](doc/rendering/adaptive-brightness.zh.md) | 用户 | relative / absolute EV 锚、收敛行为与 XYZ 线性可加性 |
| [Raypath 对称性](doc/raypath/raypath-symmetry.zh.md) | 用户 / 贡献者 | P、B、D 过滤器开关语义、D 启用条件、σ 推导 |
| [GUI 使用指南](doc/gui/gui-guide_zh.md) | 用户 | GUI 各面板逐项说明（带截图） |
| [坐标约定](doc/geometry/coordinate-convention_zh.md) | 用户 / 配置作者 | 旋转链与轴向符号约定，**v3 破坏性变更说明** |
| [开发者指南](doc/developer-guide_zh.md) | 贡献者 | 构建/测试命令、源码边界、风格、日志与 policy gate |
| [架构文档](doc/architecture_zh.md) | 贡献者 | 模块布局、数据流、线程模型 |
| [C API 文档](doc/interfaces/c_api_zh.md) | 集成方 | 通过 C 接口嵌入 Lumice |
| [API 参考](doc/api/html/) | 贡献者 | Doxygen 自动生成（本地运行 `doxygen .doxygen-config`） |

> 旧版本的配置可能需要重写：v3 重构了旋转链。详见 `doc/geometry/coordinate-convention_zh.md`
> 顶部的破坏性变更说明。

## 致谢

1. [HaloPoint 2.0](https://www.ursa.fi/blogi/ice-crystal-halos/author/moriikon/) 与
   [HaloSim 3.0](https://www.atoptics.co.uk/halo/halfeat.htm)
