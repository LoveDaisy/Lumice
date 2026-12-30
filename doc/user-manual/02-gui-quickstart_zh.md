[English version](02-gui-quickstart.md)

# GUI 快速上手

本章带你在 Lumice GUI 中完成首次交互式模拟：启动应用、加载内置示例、跑一次模拟、读懂预览。看完你会知道点哪些面板、预览上的辅助线是什么含义。

> **前置**：构建产物含 GUI（`./scripts/build.sh -gj release` 会产出 `build/cmake_install/static/LumiceGUI.app`（macOS）或 `build/cmake_install/static/LumiceGUI`（Linux/Windows））。

## 1. 启动

```bash
# macOS
open ./build/cmake_install/static/LumiceGUI.app
# Linux / Windows
./build/cmake_install/static/LumiceGUI
```

首次启动后主窗口打开一份使用默认配置、尚未保存的新文档：

![LumiceGUI 默认文档](../figs/gui_screenshot_default.jpg)

## 2. 主窗口结构

下图标注了主窗口的五个区域；各区域的用途见表格。

![GUI 布局标注图（中文）](../figs/gui_screenshot_example_07.jpg)

| 编号 | 区域 | 用途 |
|------|------|------|
| 1 | 顶部栏（Top Bar） | New / Open / Save、模拟 Run / Stop / Continue / Revert、工作区与工具按钮 |
| 2 | 左侧面板（Left Panel） | 散射层及其晶体卡片（形状 / 取向 / 过滤器 / 权重） |
| 3 | 渲染预览（Render Preview） | 边跑边累积的光晕图像 |
| 4 | 右侧面板（Right Panel） | Scene（Sun 或 Lamp + 模拟）、View（镜头 / 相机）、Display（分辨率 / 曝光 / 背景）、Overlay |
| 5 | 状态栏（Status Bar） | 模拟状态、累计光线数与采样密度、分辨率 / 镜头 / FOV、文件名、Log 开关 |

> 晶体缩略图位于左侧面板的卡片中；点击卡片会打开 **Edit Entry**，其中有较大的 3D 预览及其样式选择器。

## 3. 加载内置示例

点击顶部栏的 **Open**，选择 `examples/config_example.json`。左侧面板显示示例的散射层和晶体卡片；右侧面板包含光源、模拟、视图、显示和叠加层控件：

![加载示例](../figs/gui_screenshot_example_01.jpg)

每张晶体卡片都有 3D 缩略图。点击卡片可在 **Edit Entry** 中查看和编辑该条目，窗口中的预览与控件同时可见。

## 4. 跑模拟、读预览

点击顶部栏的 **Run**。渲染预览开始实时累积光线：

![带网格 overlay 的渲染预览](../figs/gui_screenshot_example_02.jpg)

模拟运行中：

- 状态栏显示模拟状态、累计光线数（非零时），以及采样密度和当前分辨率 / 镜头 / FOV；
- 在右侧面板的 **View → Lens Type** 中可以**不停机**切换投影——同一份光线数据被实时重投影；
- 网格 overlay 帮你在预览里读角度，间距随 FOV 自动调整。叠加层开关、颜色和五族角距圆的角度列表会存进 `.lmc`；导出的 JSON 以 `render[].grid` 携带网格与圆，CLI 同样会画出它们。GUI 打开 JSON 时不导入 `render[].grid`，会给出提示并保留当前辅助线设置。
- 先展开默认折叠的 **Overlay ▶ Angular Distance from...** 分区，再展开五族中的任一组：**Sun**、**Lens Center**、**Antisolar**、**Anthelion** 或 **Subsun**。输入或粘贴角度后点 **Add** 或按回车。点已有角度可直接修改，旁边的红色 **×** 删除该项。也可点 **Pick** 在预览中拾取。**左键**添加光标所指的角距，读数最多显示三位小数，存储保留原精度。**Esc** 或**右键**取消。镜头圆外和被 **Visibility** 或 **Front** 裁掉的区域无法拾取。拾取期间拖动和滚轮不会转动视角。**Pick** 会打开本组的 **Line**，取消后仍保持开启。

提前停止？点顶部栏的 **Stop**，部分结果会保留在屏幕上。

跑完了（或者中途停了）还嫌噪声大？点 **Run** 旁边的 **Continue**。它会再追踪 Rays(M) 栏里那么多的光线
（勾选了无限光线时则一直跑到你点 Stop），并叠加到屏幕上已有的画面里——已经追踪的光线一条都不浪费：光线计数
从原来的数接着往上涨，亮度也不会跳变。**Run** 则总是从零开始重跑。两次之间可以改 Rays(M)——它决定下一次
Continue 追加多少——曝光、叠加线、视角也都可以随便调。其它改动（晶体、太阳、滤镜……）意味着画面已经不对应
当前配置，Continue 会变灰，直到你重新 Run 或 Revert 这些改动；鼠标悬停在按钮上可以看到变灰的原因。

### 这里偏蓝还是偏红？——Channel B-R 显示

预览区右上角的 **Normal | Channel B-R** 开关（平时半透明，鼠标悬停时变实；Print 模式下变灰——那里没有独立的红、蓝通道可减）把预览变成一张颜色诊断图：每个像素显示同一曝光和视角下、**未叠加天空底色的晕图**的蓝通道减红通道（显示用的 sRGB 值，gamma 之后——与在图像编辑软件的通道计算里做减法相同），以灰度表示。中灰表示没有差别；比中灰亮偏蓝，比中灰暗偏红。纯蓝晕光读作白、纯红晕光读作黑，任何中性像素——包括空天空和镜头圆之外——都读作中灰。切回 **Normal** 即恢复正常画面；两个方向都不会重跑模拟。

读数前要知道三件事：

- **值随 EV 变化。** B、R 是曝光后的显示通道，调高曝光会让同一个晕离中灰更远。
- **触顶后差值被压平。** 红或蓝到达满亮度后就不再增长，所以画面最亮处的差值会被压缩。
- **所以比较不同位置时要在同一 EV 下看**——不同曝光下的两个读数不可比。

叠加层（网格、圆、标记、标签、镜头边框）以各自原色画在诊断图之上。诊断图开启时，背景照片与光路染色的 Colored 合成图会被隐藏（它们的设置保留不变）；在 **Mode ▶ Print** 下该选项变灰：print 没有独立的红、蓝通道可减。截图默认导出的就是屏幕上的画面，也可以在截图的选项窗口里只为这一张图切换到另一种显示模式（见 [§6](#6-保存与重载)）；导出的 config 带 `"display_mode": "channel_br"`，CLI 渲染出同样的灰度图。

## 5. 从零搭一个新 entry

不想直接打开示例，想自己搭一个光晕 recipe？最短路径：

1. 点击顶部栏的 **New**，从默认配置开始一份新文档。
2. 点击左侧面板的晶体卡片，打开 **Edit Entry**：

   ![Edit Entry 窗口](../figs/gui_edit_crystal.jpg)

   在这个非模态窗口中选 **Prism** 或 **Pyramid** 并调整形状；合法修改立即应用，完成后点标题栏关闭按钮，已应用的修改会保留。
3. 在右侧面板 **Scene → Light Source** 选择 **Sun**（设置 `Altitude`）或 **Lamp**；灯光控件见 [GUI 指南的 Scene 节](../gui/gui-guide_zh.md#scene场景)。
4. 在右侧面板 **View** 中选择 **Lens Type** 和 **FOV**，在 **Display** 中选择 **Resolution**。镜头与 FOV 之后还能调整，无须重新模拟。
5. 点 **Run**。

## 6. 保存与重载

在顶部栏使用 **Save ▶ Save** 写出 `.lmc` 文件（内含配置和可选预览缓存的二进制项目；CLI 使用 **Save ▶ Config JSON...** 导出）。用 **Save ▶ Save Copy** 可选择新文件名。在 GUI 里重新打开它会还原**晶体 / 光源 / 渲染**数据、镜头投影与 overlay 设置，但**不**还原纯观察态（例如晶体预览样式）。差异完整列表见 [`05-faq_zh.md`](05-faq_zh.md) "GUI 与 JSON 能力差异"。


**缓存预览的能力边界：** v4 以前的已合成 PNG 烘焙了天空底色和曝光，仍可查看，但 Channel B-R
无法准确去除天空；v4 的纯晕 PNG 支持无天空底色的 B−R，但曝光仍已烘焙，缺少完整 EV/Print
操作所需的原始 XYZ。XYZ 缓存（通常为 v5+）支持这些显示操作。加载提示按实际解码能力判断，
而非只看文件版本；不带纹理的文件不提示这类限制。两种旧 PNG 都须 **Run 后再 Save**，才能
重新生成并写入当前数据；仅 Save 或 Save Copy 无法恢复丢失的数据。配置损失有各自的补救办法，
Run 不能恢复被丢弃的 filter 或不支持的分布。

要保存画面本身，用 `Save ▶ Screenshot...`。它在询问文件名之前会先弹出一个选项窗口，按预览当前显示的内容预填：地平线、网格、五族角距圆和天空参考点各有 **Line** 与 **Label** 框；**Lens Border** 只有 **Line** 框，另有显示模式（Normal / Channel B-R）。取消勾选这一张图不想要的内容——比如只去掉网格的数字、保留网格线。预览上没有显示的叠加层会置灰：选项窗口只能做减法，想让某个叠加层出现在图里，请先在 Overlay 面板打开它。选择只对这一次导出生效；面板与预览保持原样，下一次 Screenshot 仍从屏幕所示开始。

## 延伸阅读

- 先用 **Save ▶ Config JSON...** 导出，再用 CLI 运行该 JSON → [`03-cli-quickstart_zh.md`](03-cli-quickstart_zh.md)
- 用现成 recipe 复现经典光晕 → [`04-recipes_zh.md`](04-recipes_zh.md)
- 查一道晕是哪些光路做出来的，并排除某一条 → [`06-raypath-analysis_zh.md`](06-raypath-analysis_zh.md)
- 把自己的配置截成一张图分享给别人 → [`07-config-summary_zh.md`](07-config-summary_zh.md)
- 完整 GUI 面板参考 → [`../gui/gui-guide_zh.md`](../gui/gui-guide_zh.md)
- 全部字段名与类型 → [`../configuration_zh.md`](../configuration_zh.md)
