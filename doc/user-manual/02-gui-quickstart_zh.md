[English version](02-gui-quickstart.md)

<a id="macos"></a>
<a id="linux--windows"></a>
<a id="这里偏蓝还是偏红channel-b-r-显示"></a>

# GUI 快速上手

先完成[获取与安装 Lumice](01-install_zh.md)。本章使用解压后的发布包与内置 `examples/`，无需源码构建。截图展示当前应用与内置示例。

## 1. 启动

macOS 打开 `LumiceGUI.app`，Windows 打开 `LumiceGUI.exe`，Linux x64 打开 `LumiceGUI`。在解压目录的终端中：

```sh
open ./LumiceGUI.app
```

以上命令用于 macOS。Linux 用 `./LumiceGUI`，Windows PowerShell 用 `.\LumiceGUI.exe`。Linux ARM64 仅有 CLI。平台启动与安全提示见[安装](01-install_zh.md)。

新文档采用出厂或个人默认值。**现在直接按 Run 即可渲染**，不必先打开文件。

![quickstart.json 已载入，尚未第一次 Run](../figs/gui_screenshot_example_01.jpg)

## 2. 主窗口结构

下图是 `config_example.json` 完成 3000 万条光线后的预览；第一次运行请使用第 3 步较小的 `quickstart.json`。

![当前 GUI 布局：config_example.json，3000 万条光线](../figs/gui_screenshot_example_06.jpg)

| 编号 | 区域 | 用途 |
|------|------|------|
| 1 | 顶部栏（Top Bar） | New / Open / Save、模拟 Run / Stop / Continue / Revert、工作区与工具按钮 |
| 2 | 左侧面板（Left Panel） | 散射层及其晶体卡片（形状 / 取向 / 过滤器 / 权重） |
| 3 | 渲染预览（Render Preview） | 边跑边累积的光晕图像 |
| 4 | 右侧面板（Right Panel） | Scene（Sun 或 Lamp + 模拟）、View（镜头 / 相机）、Display（分辨率 / 曝光 / 背景）、Overlay |
| 5 | 状态栏（Status Bar） | 模拟状态、累计光线数与采样密度、分辨率 / 镜头 / FOV、文件名、Log 开关 |

> 晶体缩略图位于左侧面板的卡片中；点击卡片会打开 **Edit Entry**，其中有较大的 3D 预览及其样式选择器。

## 3. 加载内置示例

按 **Open**，进入发布包的 `examples/`，选择 **`quickstart.json`**。将 **Rays(M)** 设为 `1`，进行一次适量采样，再按 **Run**。该示例使用随机取向晶体，应逐渐形成绕太阳的环。接着打开 `sun-dogs.json`，比较水平片晶形成的亮斑。

`config_example.json` 是更大的晶体与渲染设置目录，含四个 CLI 输出视图。GUI 只有一个预览，可能报告忽略网格等导入差异。将它用于往返格式前，先看 [GUI 与 JSON](05-faq_zh.md#3-gui-与-json-能力差异)。

![当前 GUI 中的 sun-dogs.json，100 万条光线](../figs/gui_screenshot_example_04.jpg)

## 4. 跑模拟、读预览

中央画面是天空方向的投影，不是逐颗晶体的照片。在 `quickstart.json` 中，寻找距**太阳约 22°**、内缘清晰、内侧偏红外侧偏蓝的环。随机颗粒是采样噪声；随着光线增加仍保留的平滑弧或斑点，才可能是晕结构。太阳标记可定位光源，即使画面没有绘制照片般的太阳圆盘。

![quickstart.json，500 万条光线，切换为 180° 等积鱼眼](../figs/gui_lens_projections_combined.jpg)

- **Status Bar**：追踪时光线数增长。更多光线通常会平滑颗粒；仅提高曝光不能降噪。
- **View → Lens Type / FOV**：复用已有光线数据改变构图。像素距离通常不是角度；以太阳为圆心的 22° 圆可帮助区分物理结构与投影畸变。
- **Overlay**：打开地平线、网格与参考点，定位高度 0°、太阳和观察方向。地平线分开上下半球；**Visibility** 可主动遮住一半天空，留下黑区。
- **Display → EV**：谨慎调亮微弱画面。白斑可能是颜色过曝，判断颜色与边缘前先降低 EV。

按 **Stop** 保留部分结果。**Continue** 在当前画面上追加 Rays(M) 的预算，**Run** 从零开始。续跑之间可改 Rays(M)、视图、曝光与辅助线；晶体、光源或过滤器变化会禁用 Continue，直到重新 Run 或 Revert。悬停按钮可看原因。

物理含义见[理解参数](03-understanding-parameters_zh.md)。进阶 [Channel B-R 诊断](../gui/gui-guide_zh.md#channel-b-r)、[角距拾取](../gui/gui-guide_zh.md#overlay叠加)与辅助线持久化见 GUI 指南。

## 5. 从零搭一个新 entry

1. 按 **New**，点击晶体卡片打开 **Edit Entry**。

   ![当前展开式 Edit Entry：Crystal、Axis 和 Filter](../figs/gui_edit_modal_combined.jpg)

2. 在 **Crystal** 选择 Prism 或 Pyramid、调整 Height。在 **Axis** 选 **Random** 尝试环、**Plate** 尝试幻日，或 **Column** 尝试切弧。取向与形状独立：片晶还可将 Height 设为 `0.1`。合法编辑立即应用，关窗保留。
3. 用层内 **+ Crystal** 为本次相遇增加另一种群体，**Weight** 控制相对晶体比例。确认修改的卡片确实被该层使用；单独定义而未引用的晶体不影响输出。
4. 在 Sun 场景用 **+ Layer** 模拟后续遇到另一颗晶体。将前一层 **Prob.** 设为所需续散射概率，末层设为 0。Lamp 当前仅使用第 1 层，后续层与 Prob. 控件为只读。
5. 在 **Scene → Light Source** 设置太阳高度或选择 Lamp。在 **View** 选镜头/FOV，**Display** 选分辨率。如果 Simulation 显示 **Use GPU**，可在 Run 前开启，请求 Metal/CUDA。只有后端可用才显示；不支持的场景可能回退 CPU。在日志或[诊断报告](../gui/gui-guide_zh.md#诊断报告)确认实际后端。
6. 按 **Run**。每次只改一个物理参数后比较；[概念章](03-understanding-parameters_zh.md)解释每项选择的含义。

## 6. 保存与重载

**Save ▶ Save** 写入 `.lmc` 工程，包含配置与可选预览缓存。**Save Copy** 选择另一名称。重开会还原文档设置，包括可编辑辅助线。**Save ▶ Config JSON...** 导出 CLI 输入；CLI 不打开 `.lmc` 工程。

图像使用 **Save ▶ Screenshot...**。选项从当前预览开始，允许为本次导出去掉辅助线；要包含某辅助线，先在主面板开启。导出选择不改变文档。

旧工程预览及无法只靠 Save 恢复的数据见[工程缓存能力](../gui/gui-guide_zh.md#项目文件格式lmc)。要分享易读的参数页，打开 [Summary](../gui/gui-guide_zh.md#configuration-summary)，截图或选 **Copy as text**。需要复现时还应分享 JSON 或 `.lmc`。

## 延伸阅读

[理解参数](03-understanding-parameters_zh.md) → [配方](04-recipes_zh.md) → [FAQ](05-faq_zh.md)。无桌面渲染见 [CLI 快速上手](03-cli-quickstart_zh.md)，光路调查见[光路分析](06-raypath-analysis_zh.md)。
