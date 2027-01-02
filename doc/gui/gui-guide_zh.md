[English version](gui-guide.md)

# GUI 使用指南

本文档介绍 Lumice GUI 应用 — 一个用于交互式配置和预览冰晕模拟的图形界面。

## 构建和运行

```bash
# 构建 GUI 应用
./scripts/build.sh -gj release

# macOS
open ./build/cmake_install/static/LumiceGUI.app

# Linux
./build/cmake_install/static/LumiceGUI
```

GUI 需要 display server 和支持 OpenGL 3.3 Core Profile 的 GPU。

## 界面布局

主窗口分为 6 个区域，可用下表定位。

![当前 LumiceGUI 布局：config_example.json，3000 万条光线](../figs/gui_screenshot_example_06.jpg)

| # | 区域 | 用途 |
|---|------|------|
| 1 | Top Bar（顶栏） | 文件操作（New / Open / Save）、模拟控制（Run / Stop / Continue / Revert）、面板折叠按钮 |
| 2 | Left Panel — Crystal Parameters（左侧面板，晶体参数） | 散射层及每层中的晶体卡片（几何 / 取向 / 过滤器 / 占比） |
| 3 | Right Panel — View Parameters（右侧面板，视觉参数） | Scene（Sun 或 Lamp 光源 + 模拟）、View（Projection + Pose）、Display（分辨率 / EV / 背景，含长宽比组合框）、Overlay（辅助线） |
| 4 | Render Preview（渲染预览） | 光线累计形成的、按 lens 投影的冰晕图像 |
| 5 | Status Bar（状态栏） | 模拟状态、分析活动、光线总数、采样密度、当前分辨率 / lens / FOV、文件名、Log 切换 |
| 6 | Popup Editor（编辑弹窗） | 从晶体卡片打开的非模态 Edit Entry 窗口；编辑 Crystal / Axis / Filter |

左侧栏与右侧栏都可独立折叠 — 模拟过程中想让 Render Preview 占据更宽空间时很有用。

只读文本都能复制：在 Log 面板的一行、光路分析列表的一行、filter 编辑页的实时预览上右键即有 **Copy** 菜单；Log 面板的工具行与 Summary 窗口各有一个按钮（**Copy**、**Copy as text**）把整块内容以纯文本复制到剪贴板。

## Top Bar（顶栏）

从左到右：

- **左面板折叠按钮**：`<` 收起左面板，`>` 展开（也可用快捷键 `[`）。
- **Run / Stop**：固定宽度的按钮，根据渲染生命周期在绿色 **Run**、红色 **Stop** 与禁用的 **Stopping...** 之间切换。运行期间 crystal / scene / view / display 控件仍可编辑：影响仿真的字段按限频节奏实时提交，纯显示 / 视角字段则不重启累计、直接更新；服务器构造属性在后端繁忙时仍禁用。
- **Continue**：在一次已完成或手动停止的渲染上继续增加当前 `Rays(M)` 所指定的光线预算，而不是从零开始。没有可继续的在线累计、渲染或分析正忙、服务端最后一次会话是分析、或影响仿真的配置已变化时会禁用；悬停会说明具体原因。
- **New / Open**：项目生命周期操作；渲染、Stop 排空或光路分析占用后端时禁用。
- **Save**：打开子菜单。后端繁忙时菜单本身仍可打开，以保留只读导出入口；`Save` / `Save Copy` 会禁用到后端可用。菜单包含：
  - `Save` / `Save Copy` —— 写入 `.lmc` 文件
  - `Screenshot...` —— 把当前 Render Preview 导出为 PNG。会先弹出一个小的选项窗口，按预览当前显示
    的内容预填：每个 overlay 族一个 **Line** 框、一个 **Label** 框，外加显示模式（Normal / Channel
    B-R）。取消勾选即可让这一次导出不含那条线或那组标签；预览上本就没开的族置灰、不能在这里加上——
    要加请到 Overlay 面板里打开。这里的选择不会被保留：面板与预览都不变，下一次 Screenshot 仍从屏幕
    所示重新预填。显示模式可以为这次导出任意切换，例外是 Print 下（与预览一致）以及正在显示光路染色
    Colored 合成图开关对一次染色运行打开时——另一种模式需要的是与屏幕所用不同的另一张图（两种情况都置灰，悬停显示原因）。点
    **Export...** 后再选择文件名。
  - `Dual Fisheye Equal Area...` / `Equirectangular...` —— 服务端离屏渲染导出；一次渲染会话存在后即可使用，包括仍在累计时
  - `Config JSON...` —— 把配置导出为 JSON，供 CLI 重新渲染。导出的 renderer 描述的是 Render
    Preview 当前显示的那张图：显示投影与 FOV、视角、可见半球、背景色、地平线开关，以及画幅预设
    对应的画布形状；手动 EV 会烘焙进 `intensity_factor`（CLI 没有显示期曝光）。
    网格线与标注按当前 Overlay 设置导出。Free 与 Match Background 采用 2:1 画幅。
    独立字段 `front` 写入当前镜头实际采用的 **Front** 裁剪状态。全景镜头和 Globe 下即使保存了开启选项也写关闭。
    导入 Config JSON 时，如果 `render[0].ray_color` 指定了固定染色，GUI 会提示并在工程中保留原值。
    重新打开保存的 `.lmc` 工程时，GUI 不会重复这条提示。
    两种色调下预览和 Config JSON 导出均不应用该染色，切回 Screen 也一样。导出写入 `[-1, -1, -1]`。
    如需染色，请将原配置中该渲染器的 `tone` 设为 `"screen"`，运行 `Lumice -f original.json`。
  - `Export Diagnostics...` —— 导出硬件与故障现场诊断报告（见「文件操作」的「诊断报告」一节）。
    任何状态下都可用，模拟进行中也可以导：导出是纯读操作。
  - `Include Texture in .lmc` —— 控制下次保存的 toggle。Screenshot 的线与文字由上面所述的一次性选项窗口控制，不会改写 Overlay 面板；两个服务端全景导出不携带预览的文字 label 层。
- **Colors / Summary**：两个按钮各自打开一个独立的非模态窗口，可与预览并排——光路染色类，以及只读的
  **Summary**（New/Open/Save/Colors/Summary/Settings 统一按宽度切档：宽档全部图标＋文字，窄档全部纯图标；悬停始终可读名称与动作说明，禁用的 New/Open 也不例外）：把当前配置摊成一页（版本号、太阳、仿真、渲染设置，
  再逐层列出每个条目的晶体、形状、朝向与 filter），左右两栏排版、一屏 1280 × 900 看全，专为截图分享而排——每一行用面板自己的标签，
  并列出 Sky Color 与 Paper Color 两行。Summary 没有自己的图片导出：用操作系统自带的截图工具截取即可
  （macOS ⌘⇧4、Windows Win+Shift+S、Linux 用桌面环境的等价快捷键）；版本行下方左对齐的 **Copy as text**
  把同一页以制表符分隔的纯文本放进剪贴板。详见
  [配置总结](#configuration-summary)。
- **Render | Analyze**：切换渲染与分析工作区，不改变文档、不启停运行。发现光路与 Inspector 用法见[用户手册 — 光路分析](../user-manual/06-raypath-analysis_zh.md)，手势与可用条件见[交互合同](analyze-interaction-contract.md)。
- **Settings**（齿轮图标，宽档显示文字，悬停始终有名称）：个人默认值编辑器——决定**新**文档从什么起步，另加顶部的 `Application preferences`
  几行，它们描述的是这台机器而不是任何文档：新文档起步用的 GPU 后端与 worker 数，以及 **UI scale**——
  一个叠在显示器自身缩放之上的倍率（75% – 200%），作用于整套界面：文字、控件、面板一起放大缩小。
  显示器自身的缩放（Windows 125% / 150%、Retina 屏）会自动检测，不需要设置；这个倍率是在那之上再调。
  与服务器属性不同，倍率一改就立刻作用于当前窗口；**Save as my defaults** 会把它保存下来供以后每次启动
  使用（`user_defaults.json` 里的 `app.ui_scale_multiplier`），试过但没保存的值会一直生效到程序退出——
  控件旁的 `(this window: N%)` 标注显示的就是当前窗口实际在用的值。

  **Entry Edit startup style** 可选 Wireframe / Hidden Line / X-Ray / Shaded，供下一次应用启动使用。
  **Save as my defaults** 才持久化，编辑和保存都不改变当前会话样式。**Factory preview style** 仅在副本移除这项覆盖，
  Save 后下次启动回 Hidden Line；不保存就关闭则丢弃该编辑。旁边的 `Custom startup style` /
  `Factory startup style` 与 `this window: GPU …, … workers, UI …%, preview …` 分别显示工作默认来源和当前窗口设置。Entry Edit 内的样式 Combo 仍是临时会话选择，关闭重开、New/Open/Revert
  及 Reset View 都不重置，也不会反写默认。**Reset all my defaults** 只清文档默认勾选，不清应用偏好。

  几乎所有列出的设置都可就地编辑。存值在当前配置下暂不消费的字段——另一色调下的地面色、非 Globe
  lens 下的 `Back fade`、不可翻转预设下的横竖屏方向——保持可编辑，悬停说明取值被保留、待其生效
  条件满足时采用。当前模式完全用不到的控件则置灰并在悬停说明原因：Infinite rays 开启时的
  `Rays(M)`、Globe 下的 `Roll`、full-sky lens 与 Globe 下的 `Front`、Print 下的 `Show As`、
  Print / Channel B-R / 无图 / Show 关闭时的背景各行、Print 下的 overlay 与 marker 色板——主界面
  按同一规则同步置灰，控件不会许诺画面给不出的效果。工程中保存的 `renderer.ray_color`（GUI 无固定染色控件）
  和全景镜头下的四个视角参数保持只读。`Presets` 区可调每个可存储预设（Column / Plate / Parry / Lowitz 与 Random；旧
  文件缺 Random 覆盖时回退其内置定义）每根轴的每个面——分布类型、均值、离散度；每条已存 wedge
  预设的 Miller 指数可就地编辑（角度随之重算）。
- **⚠ Revert**：位于顶栏右端、右面板折叠按钮左侧。仅当模拟结束后又改了参数（状态 `MC modified`）时出现；用于把配置还原到产生上次结果时的状态。隐藏时它的位置仍被保留，所以它出现时栏上其他按钮都不会移动。
  Colored/Full Spectrum 与告警也保留固定槽位，信号刷新或运行态变化不会推动邻钮或触发标签换档。
- **右面板折叠按钮**：`<` / `>` 与左侧对称（也可用快捷键 `]`）。

## Analyze — Sun 与 Lamp 检视

切换 **Render | Analyze**，选择 **Whole sky** 或 **Point**，再按 **Run Analyze**。拖动 Point 标记或 Alt/Option 单击天空可移动中心；普通拖动仍旋转相机。单击列表行预览，再双击或按 **Inspect Path** 打开共享 Inspector。搜索和 CSV 沿用捕获表格的能量分母。

对 **Sun**，曲线、Sky Map/u-Sphere、3D Crystal & Ray Trace 和 Text Information 共享一个选中点。对 **Lamp**，上方改为 **Distance Profile**，下方为 **3D Density** 和 **3D Crystal & Raypath**。两种模式均使用随 UI 缩放的 1100 × 740 宽松默认浮窗。Lamp 左侧高度按上方 40%、下方 60% 分配。3D Density 的旋转拖动方向和灵敏度与 Lamp Scene、3D Crystal 一致。样本读数移到 **Text Information → Sample**，晶体工具栏保持紧凑单行。拖动分隔线或折叠信息侧栏腾出空间。空间框选时右轴为 **Box % / m**，密度状态标明 Side/Top 来源；手势说明位于 (i)。常规部分覆盖显示柔和的 **Outline (partial)**，完整诊断保留在 **Outline (i)** 和 **Text Information → Outline diagnostics**；真实失败仍显示警告。打开符合条件的 Lamp 行会独立进行 CPU 采样，并开启 **MC Path Preview**；即使发现使用 Point，样本仍覆盖 Whole Sky。

以米为单位刷选距离区间，可移动/调整边缘或 **Invert**。**Reset** 恢复所有距离，但保留空间框。Spatial Density 的 **Side / Top** 是支持框选的正交视图；框贯穿隐藏的深度。**3D** 支持旋转/缩放/平移/Fit，**Eye** 使用主天空投影。框限制天空预览和全距离曲线，切换相机仍保留；Clear 或 Esc 清除。**Dim outside / Selected only** 只影响显示，**Fixed / Auto** 控制相对亮度。

Lamp 晶体窗格初始为空。单击密度点而不拖动，或选择 **Sample → Pick Strongest**。**Next Sample / Clear Sample** 依次切换/清除事件。有效拾取绘制实际保存的晶体姿态和光线接触点，并提供波长、距离和权重；空间窗格标出 S → X → O。晶体为检视而放大，不是平均姿态。改变选择会清除样本，改变相机则保留。这些视图复用捕获样本，不会每次刷选都重新追迹。

![Lamp 空间密度与一条真实样本的晶体光路](../figs/analyze-lamp-sample.jpg)

**Outline** 是理想化几何，不是采样亮度：它忽略有限灯半径、取向展宽和光束裁剪。Lamp 发现只用第一散射层，直通光路和有限采样的限制仍适用。在列表下方和页脚分别查看发现、轮廓及 MC 采样的具名状态。场景变化会标记冻结旧结果；Point ROI 变化要求刷新表格，而不改变 Whole Sky 检视。手势、解释与刷新规则见[完整 Analyze 操作章](../user-manual/06-raypath-analysis_zh.md)。

## Colors（整组与光路配色）

在 Edit Entry 的 Weight 旁点 **Halo color**，选红色。以后可直接点晶体卡片上的红色方块改色，不影响链接身份色。打开 **Colors**，未指定底色的条目在左下方，**Assign colors** 只给这些条目上色。

在 Colors 右栏或任一配色色块菜单中，点预设立即上色，点 **Custom…** 或旁边的预览打开取色器。首次自选底色时，收起取色器后点 **Apply** 确认；已有颜色直接改。

左栏和整组详情的关联规则会标出各条光路开启的对称项：`3-5` 表示全关，`3-5 [B]` 只开 B，`3-5 [PBD]` 表示全开。**Whole** 不带标记。

选中红色条目，点 **Add rule**，为 `3-5` 选黄色。点 **Run**：符合条件的光线归黄色，其余通过这个条目的光线归红色，未命中任何规则的光线仍是自然色。拖动把手只调整 Painter 的像素叠放。点眼睛隐藏，Alt 点眼睛单独显示；关闭 **Enable colors** 查看 Full Spectrum。隐藏不会改变归属，删除规则或点 **Natural** 撤销底色后须重新运行。

**Run Analyze** 保留上次渲染的画面，但不再实时改色。仍可切换该画面的 Colored 和 Full Spectrum。改色、显隐或调整混合方式后，点顶栏 **Run** 重新渲染才会显示修改。

整组自动跟随 Edit Entry 的物理 filter。**Copy filter** 创建独立副本，不跟随修改。旧格式已有颜色类的配置继续按多重匹配工作。详见[双栏编辑、组合条件与冲突说明](colors-interaction.md)。

## Left Panel — Crystal Parameters（左侧面板）

### 散射层与晶体卡片（Layer & Crystal Cards）

左面板包含一个或多个**散射层（Layer）**，每层包含一个或多个**晶体卡片（Crystal Card）**。Layer 自上而下堆叠；离开上一层的光线按该层的 `Prob.` 概率进入下一层（仅有一层时该滑块禁用）。

![当前两层场景：examples/44-parhelia.json，500 万条光线](../figs/gui_scattering_combined.jpg)

每张晶体卡片对应散射层中的一项条目：

- **缩略图**（左）：晶体几何的小尺寸 3D 预览；几何或取向变化时缓存自动重画。
- **Crystal 行**：类型（`Prism` / `Pyramid`）；点击卡片打开 Edit Entry。
- **Axis 行**：晶体的 axis 标签（`Parry` / `Column` / `Lowitz` / `Plate` / `Random` / `Custom`）。标签是用户选择并随文档保存的名字，不会随参数自动改变；参数漂出该标签常用域时，文字后出现警告标记，悬停可看详情。
- **Filter 行**：光路过滤器的单行摘要。
- **占比滑块**（`Weight`）：本条目在所属 Layer 中的光线预算权重（0–100）；条目被排除时数值保留但不参与分配。
- **操作轨**（右侧）：四个常驻槽位依次为参与开关、Link、Duplicate、Delete。

Popup Editor 预览中的 **Axes** 复选框控制坐标轴显隐。缩略图支持 4 种渲染风格。风格选择器位于 Popup Editor 的预览面板里，两种形态下它都常驻可见 —— 详见下文 [Popup Editor](#popup-editor编辑弹窗) 节。

![当前展开式 Edit Entry 中的 Shaded 晶体预览](../figs/gui_crystal_styles_combined.jpg)

每个 Layer 底部有 `+ Crystal` 按钮（添加同层条目），Layer 头部右对齐 `x` 用于删除整个 Layer（仅有一层时禁用）。整个面板底部有 `+ Layer` 按钮新增散射层。

### 卡片操作轨（Card Action Rail）

每张卡片右缘有四个常驻按钮，与四行内容一一对齐：

- **参与开关** —— 决定本条目是否参加下一次运行。关闭后缩略图变暗、Weight 行禁用，但权重值仍保留；它不会从当前已经累计的画面中即时扣除这颗晶体。
- **Link** —— 让本条目进入 pick 模式。同一按钮出现强调色边框表示当前已属于链接组；悬停可查看其他成员。
- **Duplicate** —— 在原卡片正下方创建独立深拷贝，包括 crystal / axis / filter / weight / participation 状态。
- **Delete** —— 删除条目；使用破坏性颜色，且该层只剩一项时禁用。

固定操作轨不依赖悬停，因此卡片几何稳定，四个动作也始终可见。

**调整顺序** —— 按住卡片的缩略图拖到同层另一张卡片上松手：落在目标卡片上半部分即插到它上方，下半部分即插到它下方，拖动过程中卡片之间的缝隙里会出现一条强调色的线标出落点。卡片不能拖到另一层。在缩略图上单击（没有拖动）仍会打开编辑器，与点卡片其它空白处相同。

### 链接条目（Linked Entries）

共享同一晶体配置和滤镜配置的两张或多张卡片，构成一个**链接组（linked group）**。通过任意成员所做的编辑——晶体形状、轴分布或滤镜——都会自动反映在组内所有成员上。

**链接状态与 pick 模式** —— 卡片操作轨的 Link 按钮同时承担动作和持久状态：出现强调色边框表示至少还有一条 entry 共享同一 crystal/filter，tooltip 按层和条目序号列出这些成员。编辑器顶部也重复显示共享状态，并提供 **Link to...** 与 **Unlink**。

点击卡片上的 Link，或编辑器中的 **Link to...**，即可进入 pick 模式。若编辑器正开着会先关闭，左侧面板顶部出现黄色提示条：

> Pick mode: click an entry to share crystal/filter from Layer X / Entry Y (Esc to cancel)

点击**任意其他**卡片，当前条目便会采用该卡片的晶体和滤镜；弹窗随即在当前条目上重新打开，以便从刚才中断的地方继续编辑。

**退出 pick 模式（不链接）：** 按 `Esc`，或在面板空白处点击（也可切换面板），即可取消并保留原有晶体和滤镜。

**"Unlink"** —— 当卡片属于链接组时，弹窗编辑器的共享状态行还会显示 **Unlink** 按钮。点击后，该条目将获得自己的私有晶体和滤镜副本，退出链接组；组内其他成员不受影响。

**Duplicate 与 Link 的语义差异** —— Duplicate 操作轨按钮（见[卡片操作轨](#卡片操作轨card-action-rail)）会创建完全独立的新条目；与链接不同，原条目和副本的后续编辑互不影响。

**链接组内的编辑传播：**
- 在弹窗编辑器中对晶体和滤镜内容所做的编辑，会通过共享池槽自动反映在所有组成员上，无需额外操作。
- 对某个成员**添加或移除滤镜**时，该操作会同步更新整个组的滤镜引用，Link 按钮的强调色边框仍保留，链接组保持一致。

**co-shared 高亮** —— Edit Entry 窗口打开期间，同链接组内的其他卡片会显示强调色边框，帮助直观看出本次编辑将影响哪些条目。

## Right Panel — View Parameters（右侧面板）

右面板汇集了所有**影响光线如何被渲染**的参数。4 个折叠节默认全部展开。

### Scene（场景）

- **Light Source — Sun / Lamp**：现有光源区直接切换。Sun 保留 `Altitude`（-90° ~ 90°）、`Diameter`（视角直径 0° ~ 5°，0 为点源）和光谱；Lamp 默认仰角 12°、眼距 20 m、球半径 0.15 m、全向。两种光源各自保留切换前的数值及光谱。
  - 按出厂设置新建场景时，太阳直径为 0.5°。导入 Sun JSON 时与 CLI 一致，省略 `diameter` 得到点光源（0°）。需要日盘时显式写 `"diameter": 0.5`。

  ![street_lamp_halo.json，50 万条光线，打开共享的 Lamp Scene (3D) 编辑器](../figs/gui_screenshot_example_07.jpg)

  - 上手：Open [`examples/street_lamp_halo.json`](../../examples/street_lamp_halo.json) 后 Run；也可在新场景选择 Lamp，再编辑片晶。在 Light Source 的 Sun / Lamp 右侧用 **Position** 切换坐标，空间不足时整组移到下一行。**Ground** 编辑水平距离和离地灯高，**Eye** 编辑从眼位到灯的斜距和仰角。**Lamp Scene (3D)** 窗口的 **Lamp & observer** 下也有 **Position**。两窗编辑同一盏灯，共享当前坐标选择；在任一处切换都会更新两处输入项，工程、已有结果和采样都不受影响。
  - 两窗共享并记住本次运行的选择。关闭再打开工具窗、切换光源、New、Open 和 Revert 都会保留选择。在 **Settings** 里设置统一的 **Lamp startup coordinates**，点 **Save as my defaults** 后下次启动生效，当前选择保持不变。Close 或 Esc 放弃未保存的修改。缺失或无效的默认值按 **Ground** 处理。
  - **Lamp Scene (3D)...** 非模态工具窗提供眼高（默认 1.6 m）、定向光束、晶层上下界、范围和消光。长度按米，灯高和晶层界面均显示离地高度，消光界面为 /km、JSON 为 /m。无个人覆盖的新建 GUI 场景默认 **1 km⁻¹**，导出为 **0.001 m⁻¹**；已有用户默认值优先。旧工程缺项、显式 0 和物理 JSON 缺省消光仍为无衰减，切换光源不会重置。半径 0 仍是点灯，范围 0 为无限。单改水平距离保持灯高，单改灯高保持水平距；移动眼睛保持世界灯位及晶层离地高度，停用的备选边界也不移动。眼距/仰角模式单改一量固定另一量。天顶、天底和负高度可直接输入，不受滑杆可见域限制。灯的眼距必须大于半径，逆序高度界需要手动纠正，不会自动改场景。
  - 按钮打开或聚焦唯一工具窗，可双向调整尺寸并拖到另一显示器。左图右侧滚动参数与主窗共享同一工程。另一套坐标和视直径只读。两窗统一为 Render 的「滑杆、输入框、短标签」同排，复选框在文字前。`Dist. (m)` 是地面水平距，`Eye d. (m)` 是斜距；Settings/Summary 和悬停仍保留全称。Radius 常态与拖轨读数为三位有效数字、去尾零，例如 0、0.00123、0.0123、0.0567、0.15、0.153；其他常用读数仍为两位小数，极小非零值保留有效位。悬停/激活输入显示完整浮点精度，显示舍入不写回模型，精确输入和保存不量化。派生坐标、视直径、光束/介质摘要与静态手势提示使用次级文字色；几何错误单独突出，不混入摘要。半径沿用平方根滑轨，0–1 m 轨道中点约为 0.25 m；Ground distance、Eye distance 和晶体到眼的 Range 统一使用 **0–2000 m** 偏移对数轨道（以米计 `log(1+d)`），兼顾几米至几十米细调、几百米及 1–2 km；轨道中点约 43.73 m。0.001 m、点源精确 0、3500 m 等超轨距离均可精确输入和保存，切换或重绘不截断。Range 的 **0=Unlimited** 保留；高度轴保持原近距线性轨道，仍可精确输入负高度。
  - 拖灯改位置，常驻 X/H 单轴点柄及其连线分别改水平距、灯高，从灯心扫到端点不再中途消失；Shift 拖灯锁定可观测的主方向。眼位、光轴、半角、已启用层界与有限范围均有操作柄。观察者按真实眼点和地面原点投影绘制、脚接地，投影变短时先简化为接地线，再只留眼点；Top 仅画眼点。人物物理锚点不跟随避让后的操作柄。眼睛与层界同高时，具名点柄在屏幕上错开，用引线连接真实位置，抓对应的点即可，世界高度不因避让而变。悬停显示当前量和操作提示，拖动中改由固定底栏显示对应米数或光束角度，不弹浮层遮挡目标。Esc 只撤销本次拖动，不关窗。左拖空白/中拖使用与 Inspector Crystal、u-Sphere 相同的近侧跟手方向和 UI 倍率灵敏度；右拖、Shift 中拖或 Shift 左拖空白平移，滚轮绕光标缩放，双击空白复位，画布上 F 适配取景。**3D** 使用与 Entry Edit、Inspector Crystal 一致的 **30° 垂直视场透视**，近处看起来更大；Side、Top 保持严格等尺度正交，Top 不提供高度柄、光轴拖动只改方位而保持倾角。从 Side/Top 起转进入透视但保留起始朝向，Top 采用顶部参考极点，两个拖动方向均可用。键入距离或拖轨时镜头保持稳定；灯或眼离开画布且没有悬停/拖动手柄时，空闲底栏提示点顶部 **Fit** 或在画布上按 **F** 重新框住。Fit 同时考虑场景深度和当前画布宽高比，紧凑窗也可适配；围绕灯、眼、晶层高度锚点和有限范围取景，不再纳入参考平面的人工绘制边框，平面可延伸到画布外。几何手柄在所有距离下按投影跟随鼠标；细调时在目标附近缩放、平移，结束后 Fit 回到全景；滚轮保持光标下射线锚定，平移以目标深度平面为基准。所有视角（包括 Top 和紧凑窗）都在画布上方常驻显示 Ground X 水平距、Lamp H 离地灯高、Eye H 眼高和晶层离地高度界。眼到灯的连线表示相对位置，不是追踪光线。公里尺度下，真实高度在等尺度投影中可能不足一像素：直接读数，并在灯或眼附近缩放看细节。标签引线连到具名操作点，点柄再连真实锚点。Side 只在投影长度可辨时画被动尺寸线，不拉长亚像素高度。近裁剪只影响示意：相机背后的对象不能拾取，跨相机平面的线条不会翻到前面。RGB 罗盘显示世界 X/Y/Z，优先放右下角，点柄或真实锚点占据该处时改放空闲角落；Inspector 的 World X/Y/Z 与 Crystal x/y/c 标签保持不变。纯视图操作不改渲染相机或重算。
  - Down 90、Street 70、Up 90 为固定方向预设，Spot 20 只改半角。**Aim at observer** 随灯位/眼位更新，禁用冲突的方向操作，用户明确关掉跟随后，tilt=0、局部方位=0，恢复竖直向下，灯位和半角不变。Omni 禁用跟随编辑但保留暂存选择，重新启用光束恢复；切光源、开关窗口和加载均不算取消跟随。意图存工程，物理 JSON 只存有效角度。关窗保留修改及会话视角，切 Sun 收起，换文档和 Revert 清除旧手势。地面、灯杆、人物及图示截断不增加遮挡。光束用线框表示方向与半角，局部长度由灯高、眼高和灯半径决定，不随观察距离、晶层边界或 Range 放大；上方 **Beam sketch** 明示该长度是示意而非射程。光轴和半角手柄共用此长度。实线段在晶层且在眼心 Range 内，虚线段在任一约束外；这只分类画出的线段，不代表已照亮体积、接受光路或亮度。光可继续传播到图示末端之外，地面本身不截光。
  - 标签、滑轨、输入框本身都可悬停查看全称、单位和编辑后果，禁用原因优先；预设和 3D/Side/Top/Fit/Grid 按钮也有操作提示。坐标、光束和介质的稳定概念在就近 info icon。**Range** 只限制晶体到眼睛的距离 b，即眼心球半径，0 无上限，高度界独立约束；**Extinction** 对灯到晶体 a 加晶体到眼睛 b 的总光程乘 `exp(-κ(a+b)/1000)`，a、b 为米，κ 为 /km，0 无衰减，不是另一个空间截止。
  - **Lamp 的无限范围**：Range 与 Extinction 都为 0 且高度有一侧开放时，两处编辑器会以非模态提示说明远处可能出现稀疏而明亮的贡献。可在 **Lamp Scene** 选择符合物理场景的 **Range**（如 100 m）、**Extinction**（如 1 /km），或调整晶层高度界和光束。严格向下的锥束配合下界、严格向上的锥束配合上界已能限定照明区域，不显示这条提示。光束本身不是距离限制，两个高度界也仍允许水平方向延伸。提示是保守提醒，不预言能量发散或彩色亮点必然出现；晶体取向和接受光路同样影响结果。更多光线可能降低采样噪声；修改范围或消光会改变物理场景，也可能改变晕的亮度。极小正消光仍可能保留很长光程的贡献，无提示不保证低噪声。提示不修写已有工程或导入 JSON，**Run** 仍可使用；高度顺序错误优先显示。米与千米的换算见[路灯配方](../user-manual/04-recipes_zh.md#配方-4--路灯光晕)。
  - 坐标试用：眼高 1.6 m、水平距 20 m、灯高 6 m、晶层 0–30 m，对应眼距约 20.4783 m、仰角约 12.4074°。把水平距改为 10 m，灯高仍为 6 m。模拟和 JSON 保持相对眼高，因此初始晶层导出 −1.6/28.4 m。眼高存入 `.lmc`，旧工程及物理 JSON 导入补 1.6 m、不改原物理场景；工厂默认仍为仰角 12°、斜距 20 m，并非试用例。
  - Save `.lmc`（v8 起）并重开会保留两种光源及未启用的备选值；旧 Sun 工程仍可读取，旧版程序会拒绝 v8，避免把 Lamp 静默读成 Sun。导出 JSON 只写当前光源的物理值。导入非零灯方位时，相机和晶体世界方位统一减去灯方位，局部光束方位不变。
  - 目前 Lamp 只用首散射层、忽略续传概率。**+ Layer**、所有层删除按钮及全部 **Prob.** 禁用；后续层保留显示、置灰且不可操作（包括卡片手势和链接）。悬停禁用控件或后续层标题可读当前限制及切回 Sun 恢复编辑的说明。切到 Lamp 时，指向后续层的 Edit Entry 会关闭，首层晶体仍可编辑。跨层共享晶体/过滤器不拆开：从首层修改共享晶体仍会更新其存储的关联条目。Sun → Lamp → Sun、保存重开 `.lmc` 和 JSON 往返均保留全部层、链接及概率。结构完整性仍全工程检查，Lamp 专属取向和过滤器兼容性只检查参与的首层；CLI 可保留后续层的方向过滤器，GUI 仍拒绝编辑器无法表示的过滤器，不会静默删除规则。Lamp 的 Analyze 发现与只读 **Outline** 用法见[使用手册](../user-manual/06-raypath-analysis_zh.md#lamp-光路发现)，选择与可用条件见[交互合同](analyze-interaction-contract.md#1-workspace-discover-and-select)。等高点灯有已知采样退化，直通漏光也可能压过晕形；先用全向和示例中的未过滤预览确认有光，需要隔离折射晕时再添加 3–5 过滤（接受光线会更少），黑图不一定意味着物理零光。完整边界、光束方向和坐标说明见[英文版 Scene](gui-guide.md#scene)。
- **Simulation**：`Infinite rays` 复选框（让模拟器持续累计直到手动停止）、有限模式下的 `Rays(M)`（单位：百万，范围 0.1 – 100 000 M 即 1e5 – 1e11 条光线，滑杆按对数刻度，两端都能用手拖到；旁边的输入框接受直接键入）、以及 `Max hits`（每条光线在一次晶体追迹中的最多面碰撞次数，1 – 64）。Settings 里的 `sim.ray_allocation`——默认 `adaptive`，可切到 `proportional`——按各晶体实测的逐光线能量方差而非人口占比分配光线（对应 `configuration.md` 的 `scene.ray_allocation`）：期望画面不变，噪声在晶体之间更均匀，弱晕的边缘不再比其余部分显得更粗糙。同一个设置也管光路分析窗口自己的运行（`06-raypath-analysis.md`）：落在低占比晶体上的稀有光路会得到噪声小得多的一行。这个选择会保存进 `.lmc`，也会写进导出的 config；这个设置出现之前保存的文档打开后视为 `adaptive`。

  **Use GPU** 仅在 Metal 或 CUDA 后端可用时显示，模拟或 Stop 排空期间禁用。切换后，下次应用配置/Run 会重建后端并清空累计图像；配置不兼容时回退 CPU。

### View（视图）

- **Projection**：`Lens Type` 提供 11 种 lens 投影 —— Linear、Rectangular、Globe、Fisheye（Equidistant / Equal Area / Stereographic / Orthographic）以及 Dual Fisheye（Equidistant / Equal Area / Stereographic / Orthographic）。Combo 中按分组排序，使 Orthographic 变体紧邻其 fisheye / dual-fisheye 同族；`FOV` 由具体 lens 限定上限。`Visibility` 中 `Upper` / `Full` / `Lower` 选择天空的垂直范围，独立的 `Front` 复选框再裁掉相机背向半球；full-sky lens 同时禁用两者，Globe 则禁用 `Front`。Globe 下另显示 `Back fade`：让球体背面的光与网格像雾一样透过近侧（0–2；0 只显示近侧）。
- **Pose**：`Elevation`、`Azimuth`、`Roll`。Dual-fisheye 这些 full-sky lens 会禁用三者并使用规范化的零姿态。
  底行依次为 `Reset` → `Look At` → `Lock`。`Look At` 下拉框会立即把相机指向一个具名方向：Overlay 面板能画出的六个参考点（Zenith、Nadir、Sun、Subsun、Anthelion、Antisolar），以及一组相对太阳的 **Horizon** 地平线方位——`Toward sun`、`Sun +90°`、`Away from sun`、`Sun -90°`（仰角 0；标签里的数就是选中后 `Azimuth` 滑条会显示的数，因为太阳固定在方位角 0）。选择只写 `Elevation` 与 `Azimuth`，`Roll` 与 `FOV` 保持原取景。勾选 `Lock` 后，太阳高度等场景值变化时相机会持续跟随所选方向，无须先 Run。手动修改 `Elevation` / `Azimuth` 或在预览中**左键拖动**旋转（orbit）会关闭 Lock 并保留本次手动视角；修改 `Roll`（滑条或右键拖动）、`FOV` 或滚轮缩放不会解锁。手动接管后所选目标仍会保留，再次勾选 Lock 即可恢复跟随。初始 `Look At` 显示 `None`，表示尚未指定目标，此时 Lock 禁用，须先选择目标。选择 `None` 只清目标并关闭 Lock，不移动相机；`Reset` 同样回到 None，并按当前 lens 重置 FOV/Az/El/Roll。New、成功 Open 及有提交快照的 Revert 会清目标到 None；取消或失败的 Open、无快照的 Revert 保留原意图。切换到不同 lens 则只关闭 Lock、保留目标。Full-sky lens 下两个控件均禁用。

不同 lens 的成像几何差异显著：

![quickstart.json，500 万条光线：180° 等积鱼眼与镜头控件](../figs/gui_lens_projections_combined.jpg)

### Display（显示）

- **Rendering**：`Resolution`（512 / 1024 / 2048 / 4096；更改会触发重新模拟）；`EV`（曝光偏移，−8 ~ +16 stops）。
- **EV Anchor**：`Relative`（出厂默认）在自动亮度锚点上叠加手动 EV；`Absolute` 以光源发射能量为基准，不应用自动偏移，相同 EV 下可比较不同场景。两者切换只改变显示，不重新模拟。EV 下方常驻读数分别为 `Relative | EV +a + auto +b = +c` 或 `Absolute | EV +a vs physical`（数值带符号、保留两位小数）。自动锚点算法见[自适应亮度](../rendering/adaptive-brightness.zh.md)。
- **Mode**：`Screen` 在 **Sky Color** 上叠加光；`Print` 把晕形作为墨色落在 **Paper Color** 上，晕形越强处越暗。面板只显示当前模式使用的色块，切换保留两种颜色。Screen 下的吸管可从已显示的背景照片取天空色。
- **Background（背景）**：`Load Bg...`、`Clear`、`Show` 复选框、以及 `Alpha` 滑块（控制背景在渲染图下的合成透明度）。该段还承载 `Aspect` 组合框：一个菜单列出全部可达的「预设 × 方向」条目——Free、16:9、16:9 Portrait、3:2、3:2 Portrait、4:3、4:3 Portrait、1:1、2:1、2:1 Portrait、Match Background。未加载图片时 `Match Background` 仍可选择——此时行为等同 `Free`，条目悬停有说明；这也是该组合框放在本段的原因。请求的长宽比无法满足（窗口太小）时会出现提示行，显示实际可用比与请求比。

### Overlay（叠加）

色块改颜色，`Line` 和 `Label` 分别开关线条和文字，可只显示其中一项。`Horizon`（地平线）、`Grid`（经纬网）和每组角距圈都有自己的 `Style`，可改不透明度和名义全宽（1.5–12 像素，默认 3）。不透明度也影响文字。Print 模式用墨色而非自选颜色。`Lens Border`（镜头边框）只提供不透明度。

要复用样式，在 **Settings** 中搜索 `width_px` 或 `alpha`，勾选对应行的 **Keep**，点 **Save as my defaults**。新文档采用这些默认值，打开旧项目则以项目为准。关闭而不保存会放弃待保存的默认值调整，不撤销对当前文档的修改。

`Lens Border` 画的是镜头自身的成像圆——即该投影有定义的区域的边界。圆外的预览是纯黑，与背景无法区分，这正是这条线存在的理由：鱼眼投影下有效区通常是一个填不满显示区的圆，而晕/弧若不铺满全天，用户就无从判断镜头边界在哪。默认关闭；不画文字标签（`Label` 单元格为空），也没有折叠——因为它没有属于自己的字段：圆由镜头、FOV 与视口三者推导得到。

生效于存在这种边界的七种鱼眼系镜头——`fisheye_equal_area`、`fisheye_equidistant`、`fisheye_orthographic` 以及四种 `dual_fisheye_*`；对 `linear`、`fisheye_stereographic`、`rectangular`、`globe` 不画任何线。`linear` 与 `rectangular` 确实没有有界成像圆；`globe` 则是**有**的（球的轮廓），它被排除是产品判断，不是因为没有边界。单镜头 stereographic 被排除，是因为它的成像总能填满显示区；四种 dual fisheye 全部纳入，是因为它们的黑区来自一道与投影公式无关的硬圆裁剪。FOV 使边界圆落到屏幕外时什么都不画，这是正确行为而非缺线。边框的绘制不受 `Visible` 半天选择的影响：它是镜头的画幅，所以即使它所框住的那半天正被隐藏，圆仍然是完整的。

展开 **Angular Distance from...**。`Sun`（太阳）、`Lens Center`（镜头光轴）、`Antisolar`（太阳的对跖点）、`Anthelion`（与太阳等高、方位相反）、`Subsun`（太阳相对地平线的镜像）可同时使用。圆心不必在画内，也不必打开对应的参考点标记。

- 点组名展开。点击角度可就地修改，回车确认，Esc 取消。点旁边的红色 **×** 删除这一项。角度、画面标签和拾取读数最多显示三位小数，例如 21.995° 和 22.005°。编辑时可看到保留原精度的值。
- 预设只在列表中有精确值时勾选。若自定义值与预设相差不足 0.01°，点击预设会提示冲突并保留列表。要使用预设，请先修改或删除冲突项。
- 在侧栏或 Settings 中输入单个角度或粘贴 `9, 22.5, 46`，点 **Add** 或按回车确认，支持空格、制表符、换行、逗号和分号。每组最多 16 项，范围 0.1°–180°，自动排序。相差不足 0.01° 的重复项会跳过，恰好相差 0.01° 的两项均保留；替换值与已有项冲突、格式错误或整批超限时保留原列表。添加成功后输入框清空，未添加时保留输入供修改。
- 点 **Pick** 会开启本组线条。移到预览上读数，点击添加，Esc 或右键取消拾取。Settings 内不提供拾取。

**Reference Points** 独立控制六个参考点标记。`All` 行可统一开关标记环和名称，`Style` 设置共用的不透明度和标记半径，不改变角距圈线宽。

拾取忽略镜头外和被 Visibility 或 Front 隐藏的位置；拾取期间暂停相机拖动与滚轮操作，取消后仍保留本组 Line 开启。

### Channel B-R

Settings 中该开关的字段名为 **Show As**。

预览区右上角的 **Normal | Channel B-R** 开关（平时半透明，鼠标悬停时变实；Print 模式下变灰——那里没有独立的红、蓝通道可减）把预览变成一张颜色诊断图：每个像素显示同一曝光和视角下、**未叠加天空底色的晕图**的蓝通道减红通道（显示用的 sRGB 值，gamma 之后——与在图像编辑软件的通道计算里做减法相同），以灰度表示。中灰表示没有差别；比中灰亮偏蓝，比中灰暗偏红。纯蓝晕光读作白、纯红晕光读作黑，任何中性像素——包括空天空和镜头圆之外——都读作中灰。切回 **Normal** 即恢复正常画面；两个方向都不会重跑模拟。

读数前要知道三件事：

- **值随 EV 变化。** B、R 是曝光后的显示通道，调高曝光会让同一个晕离中灰更远。
- **触顶后差值被压平。** 红或蓝到达满亮度后就不再增长，所以画面最亮处的差值会被压缩。
- **所以比较不同位置时要在同一 EV 下看**——不同曝光下的两个读数不可比。

叠加层（网格、圆、标记、标签、镜头边框）以各自原色画在诊断图之上。诊断图开启时，背景照片与光路染色的 Colored 合成图会被隐藏（它们的设置保留不变）；在 **Mode ▶ Print** 下该选项变灰：print 没有独立的红、蓝通道可减。截图默认导出的就是屏幕上的画面，也可以在截图的选项窗口里只为这一张图切换到另一种显示模式；导出的 config 带 `"display_mode": "channel_br"`，CLI 渲染出同样的灰度图。

## Render Preview（渲染预览）

中央区域显示实时的、按 lens 投影的冰晕图像。空闲时显示禁用态的 `Render Preview` 占位文本；模拟一开始累积光线，纹理就会逐帧更新。Horizon / Grid / Angular Distance / Compass 等 overlay 标签会按当前 lens 同步投影叠加在纹理之上。

预览同时是相机的指点操作面：**左键拖动** orbit（方位角 / 仰角）；**右键拖动** roll——画面随光标绕预览中心转动，转过的角度就是光标扫过的角度，中心附近的一小圈死区让停在那里的光标不会转动画面。roll 与 `Roll` 滑条一样在 ±180° 环绕。按住 `Alt` 时拖动与滚轮交给底图照片（平移 / 缩放）；`Alt` + 右键拖动没有动作——照片没有旋转操作。Full-sky lens 下两种拖动都不作用于相机（全天空投影没有可转的视角）；Globe 下右键拖动与 `Roll` 滑条一样被拒绝：不写入任何值，保留的 roll 原样保留，画面保持 0，直到换用支持 roll 的 lens。

![当前 Render Preview：examples/sun-dogs.json，100 万条光线](../figs/gui_screenshot_example_04.jpg)

Analyze 的主图、Inspector、Outline 与 Sun Entry/Exit Grazing 用法见[用户手册 — 光路分析](../user-manual/06-raypath-analysis_zh.md)；手势优先级和可用条件由[交互合同](analyze-interaction-contract.md)说明。

## Popup Editor（编辑弹窗）

点击晶体卡片会打开一个非模态 **Edit Entry** 窗口，包含 Crystal / Axis / Filter 与实时晶体预览。合法修改立即应用，冰晕预览仍可交互。编辑完后点标题栏关闭按钮：关闭保留已应用的修改，窗口没有底部动作行。

顶部包含共享控件、参与开关与 Weight；这两个 entry 私有值不参与 Link 共享。右对齐的布局选择器在两种形态之间切换，选择会随文档保存：

- **Compact（紧凑）**——预览在上，Crystal / Axis / Filter 在下方共用一条 tab 栏；点 tab 换区块。这是默认的窄窗口形态。
- **Expanded（展开）**——左列是预览 + Crystal，右列是 Axis 叠 Filter，没有 tab 栏。较宽的窗口同时显示三个区块。

**Settings → Application preferences → Entry Edit startup style** 可选 Wireframe / Hidden Line / X-Ray / Shaded，供下一次应用启动使用；**Save as my defaults** 保存偏好，**Factory preview style** 在 Save 后恢复出厂选择。编辑器自身的样式选择器只改变当前会话；两个选择器都不改变修改的应用方式。

两档布局的宽度固定，高度可拖矮或拉高；编辑区域按需滚动。窗口高度受显示器工作区域限制。

用旧版本的「并排 tab」布局保存的文档，打开后会显示为 **Expanded**——那种布局已不存在，Expanded 是与它最接近的继任者。

Edit Entry 是独立的 OS 工具窗；拖动标题栏可将其移到预览旁或另一块显示器上。

![Popup Editor — Crystal / Axis / Filter](../figs/gui_edit_modal_combined.jpg)

### Crystal Tab

晶体几何参数：

- **Name**：可选晶体名称，显示在卡片与颜色类引用处；空名称显示 pool id，重名仍以 pool id 区分。
- **Type**：`Prism`（六棱柱）或 `Pyramid`（带上下截顶楔形的六棱锥）。
- **形状参数**：Prism 用 **Height**（JSON `height`）；Pyramid 用 **Prism H**、**Upper H**、**Lower H**（`prism_h`、`upper_h`、`lower_h`）及 **Upper A** / **Lower A**（`upper_wedge_angle` / `lower_wedge_angle`）（默认值对应 Miller 指数 `{1, 0, -1, 1}`）。这里显示的四指数标号 `{h, k, i, l}` 与配置文件里 `upper_indices` / `lower_indices` 的三个整数，是同一个面的两种写法：四个数里的第三个是推导出来的，`i = -(h + k)`，所以 JSON 文档只写 `(h, k, l)`，写成四个元素会被拒绝。完整规则以及楔角是从哪儿量起的，见 [configuration_zh.md](../configuration_zh.md#12-读懂-miller-指数回退警告)。
- **Face Distance**：六个值，分别对应六个棱面，用于支持非规则六棱截面。
- **Tab 顺序**：形状参数表与 Face Distance 表里，`Tab` / `Shift+Tab` 在输入框之间**按列**移动——先自上而下走完所有 Value 输入框（两张表），再走勾了 Rand 的行的 Spread 输入框，到末尾回绕到开头。先点进任意一格即可开始；滑杆、Sync 格与 Rand 复选框不在这条顺序里。

### Axis Tab

弹窗内自上而下三段：Label 行在命名取向之间切换，三行角度分布塑形当前取向，Reset 行把当前标签的参数拉回定义。

- **Label**：六枚 chip（`Column` / `Plate` / `Parry` / `Lowitz` / `Random` / `Custom`）。高亮的一枚是晶体的 axis 标签——由你选择的名字，随文档存储。点击 chip 是一个手势完成切换：晶体当前持有的参数先被记进你离开的那个标签名下，然后载入目标标签记住的参数——没有记忆就载入该 preset 的定义——预览随之转到该标签的典型视角，也就是入口卡片缩略图翻到的那一个。所以 `Column → Plate → Column` 会带回你调好的那组参数，按晶体各自记忆，本次会话内有效。点击已高亮的 chip 没有任何动作；把当前标签拉回定义是 Reset 行的事。没有记忆的 `Custom` chip 只改名（Custom 是一个区间，不是定义）——预览照样转动，转到当前参数的 Custom 视角。当前参数漂出标签常用域时，警告标记出现在预览摘要行、标签名与详情之间；悬停可见多行解释，结尾是参数当前读成的样子。

3 组互相独立的角度分布，控制晶体取向：`zenith`、`azimuth`、`roll`。每组分布包含：

- 分布类型：`Gauss`、`Uniform`、`Zigzag`、`Laplacian`，以及保留兼容的 `Gauss (legacy)`。
- **Mean** 为中心角；离散度标签随类型变化：Gauss / Gauss (legacy) 用 **Std**（标准差），Uniform 用 **Range**（全范围），Zigzag 用 **Amplitude**（振幅），Laplacian 用 **Scale**（尺度参数）。

- **Reset All**：tab 的尾行——一颗定宽按钮，与 Crystal tab 的 `Reset All`、Filter tab 的 `Remove Filter` 同族。它把当前标签的定义重新载入上方三组分布——在 preset 库里重调过的轴与面用重调后的值。其余一切不动：标签不动，记住的参数不动，预览视角也不动。在 `Custom` 下禁用（Custom 没有定义可回到）。

手动重调分布不会改标签，标签在保存与重新打开文档后依然保留（存在 `.lmc` 里）。在标签机制之前保存的文档，加载时从参数推导一次标签。chip 的记忆本身是会话内的交互状态，不写入文档；要把重调永久保存是 preset 库的职责。

### Filter Tab

配置光路过滤器。Filter 分成两部分：

1. **共享控制**：Action，以及适用于整个 filter 的 `P` / `B` / `D` 对称复选框。
2. **sum-of-products（SoP）行编辑器**：输入谓词；对应晶体卡片会显示单行摘要。

#### Filter 输入 mini-DSL

谓词是**积之和**：多行之间是 OR，每行内部的 factor 用 `&` 做 AND。

- Enter 或 **+ Add OR row** 创建空白输入位。空白或纯空格不计数、不参与 **All**，开关不可用，填入内容后默认勾选。任意一个生效行匹配，整个 Filter 就匹配。取消勾选会停用整行，包括行内的 `&` 条件和 `;` 备选。文字变淡后仍可编辑，编辑不会自动启用。**×** 删除该行。
- **All** 在部分勾选时显示混合态。点一下全选，再点一下全关。**Filter In/Out** 与 **P/B/D** 对整组生效。
- **Alt+单击** 任一行的复选框进入 Solo，单独试用这一行，原来停用的行也可以试。Alt+单击另一行可直接切换，Alt+单击当前 Solo 行恢复之前的组合。勾选标记反映当前选择。Solo 时普通单击会退出 Solo，并在当前选择上继续增减。
- **No active filter** 表示没有勾选且有效的规则，此时 In 和 Out 均按无过滤运行。预览、条款额度、卡片摘要、Colors 导入和 CLI Config JSON 只看生效规则。运行中调整生效条件会自动提交，运行结束后显示 **Modified**，等待点击 **Run**。仅编辑停用行可以保存，无需重算，Analyze 结果仍然有效。
- 保存 `.lmc` 会保留合法候选行的顺序、开关、Solo 和链接。链接条目同步修改，Duplicate 得到独立副本。Analyze 的 **Exclude** 保留停用的 Out 候选，必要时追加生效的排除行，追加时退出该组的 Solo。为保护 In 候选，即使全部停用，In 组仍会阻止 Exclude 写回。
- 若保存时 Solo 行不完整或无效，草稿不会写入工程。重开后显示 **No active filter**，在 Filter 页点击 **Restore selection**，即可恢复 Solo 前勾选且仍合法的行。若原本没有这样的行，就无需恢复。直接改勾选会开始新组合。旧版 v10 读端会安全地将这些行全部关闭，但无法恢复原组合，用它重新保存会丢失恢复信息。
- 自动重算不等于保存。`*` 和离开时的提示将合法候选与上次成功保存或打开的值比较。改回原值只消除 Filter 引起的提示，不影响其他待保存修改。**Revert** 仍回到上次运行的配置，可能与文件不同。
- `3-5 & entry:2` 表示同一条光线同时满足两个 factor。
- 空行不表达谓词，因此提交时丢弃；所有行都为空就等于没有 filter，不是 match-all。

| Factor | 语法 | 含义 |
|---|---|---|
| Raypath | `3-5`、`1-3` | 面序列 |
| Raypath OR 备选 | `1-3;3-5` | `;` 分隔备选，并对同一行的 `&` 做分配 |
| 入射面 | `entry:2`、`entry:1,2` | 从面 2 入射；逗号表示面 1 **或** 2 |
| 出射面 | `exit:4` | 从面 4 出射 |
| 精确长度 | `len:3` | 光路长度恰为 3 |
| 最大长度 | `len:<=5` | 光路长度 ≤ 5 |
| 长度范围 | `len:2-3` | 光路长度在 [2, 3] |

`,` **不是** raypath 连接符：同一路径只能用 `-`，备选路径用 `;`。同一行的 `entry:` / `exit:` / `len:` 会合并成一个 entry-exit factor，重复同类 token 是错误。`1-3;3-5 & entry:2` 会展开为 `(1-3 & entry:2) OR (3-5 & entry:2)`。编辑器下方的实时 Preview 使用与提交路径相同的解析 / 展开逻辑；ⓘ tooltip 列出完整语法。

手写 core config 仍可用 `{"type":"none"}` 明确表达 match-all。相反，`{"type":"raypath","raypath":[]}` 匹配不到任何光线，编辑器没有能诚实表达它的行，因此导入时会告警并丢弃，而不会伪装成空行。

#### 光路操作与自动 Chip 簇

有效的单条字面光路行在删除按钮旁提供紧凑的 **⋯** 菜单，两个动作严格分开：

- **Expand equivalent paths...** 打开 **Equivalent raypaths**：每个晶体朝向下，出射晕形的位置/形状相同，但能量与可见性可能不同。**Reorder commuting reflections** 默认开：重排垂直或平行的内部反射，例如基面 1/2 与柱面 3–8 的反射次序。**Swap parallel opposite faces** 默认关：把内部反射替换为平行对面，例如 `1 <-> 2`、`3 <-> 6`。它们与 P/B/D 晶体对称和光路反转不同。已有路径禁选；标注 **Covered by P/B/D** 的变体默认不勾选，避免重复插入，但可以主动选入。Insert 原样保留其他 AND 因子。超过 64 个变体、超出 OR 行上限或所选行超过文本容量时禁用插入，不静默截取前缀。
- **Insert reversed path**：独立的快速输入捷径，**不是等价光路**。反转光路 token 并插在原行正下方，保留其他因子。反转入射和出射面通常会改变定向晶体的晕形。回文路径、反向路径已经存在、行数已满，或不等端点与 `entry:`/`exit:` 因子冲突时禁用。

至少两行单路径同时满足算子等价和其他 AND 因子规范化后相同，会自动显示为折叠的 **`启用数/总数 equiv · path`** 簇。簇头三态复选框只控制本簇。展开后每颗 Chip 可独立勾选或 Alt+单击进入 Solo。每颗 **×** 只删除对应的 OR 行。簇头 **⋯** 可重开等价展开，补回删掉的变体。删到只剩一条就恢复普通输入框。无效、非路径、多段路径行仍然是普通输入框。

输入框获得键盘焦点时保持原位；Enter 或离焦后才归并到匹配簇，自动展开并短暂高亮新 Chip。Enter 仍在下方创建空行，Esc 撤销编辑/空行创建，Tab 正常导航。簇从当前晶体与谓词即时推导，不保存分组元数据；重开或重载后默认折叠。展开/折叠不标脏、不重启仿真。旧工程中缺少开关的行默认启用，包括 v7 的对象式分组行。

架构细节见 [`filter-architecture.md`](../raypath/filter-architecture.md)。

## Status Bar（状态栏）

从左到右：

- **模拟状态徽标**：`MC ready`（good/绿色）、`MC simulating...`（强调色）、`MC stopping...`（暗淡）、`MC done`（中性）、`MC modified`（warning）。
- **后台活动**：列表发现、光路查询或 MC 采样正在运行时，在 MC 模拟状态后追加 `| Background...`；悬停可查看各任务的独立状态。
- **累计光线数**（仅在非 0 时显示）：按数量级缩放为 `x10^3 / x10^6 / x10^9`。
- **采样密度**（光线总数非 0 时）：`shape … · orient …` 报告形状和取向的抽样频率；悬停查看原始计数与说明。
- **分辨率 / lens / FOV**：例如 `1024x512 Fisheye Equal Area FOV:180`。
- **文件名**，未保存的修改用 `*` 标记。
- **Log 切换按钮**（右对齐）：箭头图标 + **Log** 打开 / 收起底部日志面板。

## 文件操作

### 键盘快捷键

| 快捷键 | 操作 |
|--------|------|
| Ctrl+S | 保存项目 |
| Ctrl+Shift+S | 另存为副本 |
| `[` | 切换左面板折叠 |
| `]` | 切换右面板折叠 |

Run / Stop / Continue / New / Open 没有绑定快捷键 —— 通过顶栏按钮触达（导出类操作走 Save 子菜单）。

### 诊断报告

**Save → Export Diagnostics...** 把「这台机器、当前文档、本次会话全部预览纹理上传尝试」写成一个自包含的
JSON 文件——反馈显示问题时直接回传这一个文件即可，不需要再截图或复制日志。报告分三部分，回答三个不同的问题：

- **导出时的环境**——OS、CPU 型号、物理内存总量、应用版本与引擎 ISA 级别，以及 OpenGL 上下文自身的身份
  （vendor、renderer、GL 版本、`GL_MAX_TEXTURE_SIZE`）。这些 GL 字符串描述的是**导出时所用的显示适配器**，
  不代表模拟实际运行所在的设备；模拟路线单独报告（请求的后端、实际运行的后端、GPU 后端是否中途回退到 CPU）。
- **当前文档**——匿名文档编号（绝不含文件名）、画面来源（本会话的实时运行，还是重开的文件）、已提交的
  运行 epoch、屏幕上当前显示的内容，以及当前的分辨率 / lens / FOV / 光线设置。
- **上传历史**——本会话首次纹理上传失败（即使之后上传成功也保留）、最近一次失败、以及最近一次任意结局的
  尝试。每条自带当时的文档编号，所以「你已关掉的旧文档的失败」会被如实报告为历史，而不是当前文档的失败。
  每条记录请求了什么（源尺寸、PBO 字节数）、上传走到了哪个阶段、GL 错误是「已检查且无错」「已报告（含驱动
  错误码）」还是「根本未检查」，以及事后实测出的纹理状态——是实测值，不是从请求抄来的。

关于诚实与隐私的两条规则：

- 应用取不到的字段会以「缺失 + 原因」报告，绝不伪装成 0、空串或猜测值。报告里出现的数值都是真实读到的。
- 默认报告**不含任何文件路径、文件名或图像数据**。唯一例外是原始日志：只有你在导出弹窗里勾选
  **Include raw log** 才会附加——这个选择每次导出都会重置，且日志可能包含你 session 里的路径等文本。如果
  只是被告知「发一个诊断文件」，发送默认报告是安全的；仅在你读过日志内容或被明确要求时才附加日志。

导出本身不改变任何状态：不动 dirty 标记、不动运行状态、不动纹理。覆盖已有文件会先询问；取消保存对话框则
什么都不写。文件写入成功后，会弹出一个通知，标明文件保存的位置。

### 项目文件格式（`.lmc`）

Run 只更新模拟，不替代保存。新建、打开、退出前会检查未保存的编辑，包括仅改变显示的配色。选择保存后，若取消或写入失败，当前工程保持打开。

Lumice 可读 **v1–v11**，保存时选择能保留全部设置的最低版本：

- **v8**：普通工程。
- **v9**：为[互斥着色](colors-design.md)保留，包括空规则列表。
- **v10**：含停用的 Filter 行或 Solo，也包括同时使用互斥着色的工程。
- **v11**：保存旧版多重匹配类，无论是否使用 Filter 行开关，均用 `legacy_colors` 保留原规则及混合方式，不转换为互斥着色。

旧版程序会拒绝不支持的版本，避免静默启用候选行或丢失着色规则和条目 ID。删除条目或层后若仍有规则引用它，
保存会在打开目标文件前失败，原文件不变。四种格式均保留 Sun 和 Lamp 的编辑值。

`.lmc` 存储：

- **配置**：所有 crystal、scene、render、filter 设置，以语义化 JSON 形式保存。每条目可选的
  `crystal_link` / `filter_link` 键在保留内联值的同时保存跨层共享身份；同一链接的定义冲突会被拒绝。
  不含链接键的旧内联文件仍按独立条目读取。
- **预览纹理**：可选，保存最近一次渲染结果。自格式 v5 起存的是**未曝光的线性 XYZ 能量**
  （与实时预览上传的数据相同），前面带一个小头部记录该帧的曝光测量值。因此重开的文档走与实时
  运行完全相同的 shader 路径——EV 滑杆、曝光模式、背景色、print 模式在重开文档上照常生效，像素里
  也不再烘焙任何曝光时的 clip。自格式 v6 起能量以 **float16 + 一个全局 scale** 存放（zlib 压缩），
  而实时预览自己的 GPU 纹理也是同一份 float16——上传前经同一个函数量化——所以文件里仍然是屏幕
  正在采样的那些像素，体积减半。v5 文件（float32）照常打开，下次保存时改用上述 float16 纹理编码。v4 及更早版本
  写出的文件内嵌的是 8-bit PNG（曝光已烘焙），仍可打开，但在下一次运行之前保持其烘焙时的曝光。


**缓存预览的能力边界：** v4 以前的已合成 PNG 烘焙了天空底色和曝光，仍可查看，但 Channel B−R
无法准确去除天空；v4 的纯晕 PNG 支持无天空底色的 B−R，但曝光仍已烘焙，缺少完整 EV/Print
操作所需的原始 XYZ。XYZ 缓存（通常为 v5+）支持这些显示操作。加载提示按实际解码能力判断，
而非只看文件版本；不带纹理的文件不提示这类限制。两种旧 PNG 都须 **Run 后再 Save**，才能
重新生成并写入当前数据；仅 Save 或 Save Copy 无法恢复丢失的数据。配置损失有各自的补救办法，
Run 不能恢复被丢弃的 filter 或不支持的分布。

格式头部为 44 字节，包含魔数 `LMC\0`、版本字段、flag 位（是否带纹理、纹理用哪种编码），以及 JSON / 纹理两段载荷的偏移量与大小。值以人类可读的语义类型存储（如 `"prism"` 而非枚举索引），保证前向兼容性。纹理段自己的 32 字节头部自 v6 起已无预留字节（最后一个字段改成了 float16 的 scale）；再往里加字段须同时扩头并 bump 格式版本。

带纹理的项目文件仍比旧的 PNG 烘焙大，但只有 v5 的一半。三个真实场景在默认 1024 仿真分辨率
（2048×1024 源纹理）下、从 GUI 保存的实测：

| 场景 | 非零纹素 | v5（float32） | v6（float16） |
|---|---|---|---|
| 3568/31568 光路晕，5 M 光线 | 9% | 2.5 MB | 1.4 MB |
| 98°/120°/144° 晕，100 M 光线 | 65% | 17.1 MB | 8.5 MB |
| 镜头 flare（5 线光谱），20 M 光线 | 79% | 20.6 MB | 9.9 MB |

旧 PNG 烘焙为 0.2–5 MB；纹理是 2048×1024 的全天源图，所以体积取决于场景点亮了多大一片天空，
与镜头和取景无关。位宽减半也是最后一根杠杆：蒙特卡洛噪声在空间上是白的，压缩器只能吃掉黑色纹素。

若文件体积比内嵌预览更重要，可在 Save 菜单里取消勾选「Include Texture in .lmc」。

### 未保存的更改

当存在未保存的修改时（状态栏 `*` 提示），应用会在以下操作前弹出提示：

- 新建项目
- 打开另一个项目
- 关闭应用

提示弹窗提供 `Save`、`Don't Save`、`Cancel` 三个按钮。

状态为 `MC modified` 时保存会再弹出独立的 **Save Modified Config** 提示，因为屏上画面仍来自上一次仿真配置。**Run first** 先重跑并取消这次待保存动作；**Save anyway** 只有在明确确认后才把当前配置与陈旧预览一起写入，并保留 `MC modified` 提示；**Cancel** 两者都不做。

## 模拟工作流

1. **配置**：在左面板设置散射层与晶体卡片，再到右面板设置 scene / view / display / overlay。
2. **运行**：点击顶栏 `Run`，当前配置提交给模拟核心，并从零开始累计。
3. **运行中编辑**：参数控件保持可用。影响仿真的字段最多每 70 ms 实时提交一次；视角 / 显示字段则在不丢弃累计光线的前提下更新当前画面。
4. **监控**：状态栏显示生命周期与累计光线数，Render Preview 持续刷新。
5. **完成或停止**：有限运行正常结束后进入 `MC done`；点击 `Stop` 会先显示 `MC stopping...`，待后端排空后以 `MC done` 保留已经累计的部分结果。
6. **继续累计**：完成或停止后可点 `Continue`，把当前光线预算追加到同一份累计；若影响仿真的配置已经变化，应改点 `Run` 从零重跑。
7. **恢复配置**：完成后修改影响仿真的字段会进入 `MC modified`；`Revert` 恢复产生当前画面的配置，但保留不属于仿真 baseline 的视角 / 显示选择。

状态栏的 `MC ready` / `MC simulating...` / `MC stopping...` / `MC done` / `MC modified` 由当前运行意图、后端生命周期、提交世代与文档是否偏离该世代共同派生；顶栏动作读取同一组生命周期事实决定可用性。

## 相关文档

- [配置文档](../configuration_zh.md) —— 详细的配置参考（JSON 格式）
- [系统架构文档](../architecture_zh.md) —— 系统架构和 GUI 模块设计
- [开发指南](../developer-guide_zh.md) —— GUI 测试与开发
- [用户手册 — GUI 快速上手](../user-manual/02-gui-quickstart_zh.md) —— 面向新用户的逐步教程
- [用户手册 — 光路分析](../user-manual/06-raypath-analysis_zh.md) —— 一道晕是哪些光路做的、如何排除某一条
- [配置总结](#configuration-summary) —— 把配置摊成一页，截图分享

<a id="configuration-summary"></a>
## 配置总结

Summary 窗口把当前配置摊在一页上——晶体及其形状、朝向，光源及其光谱，镜头与视角，曝光——让别人看一眼截图就明白，不必打开程序或文件。它只展示配置：渲染结果图另走 Save → `Screenshot...` 导出；这一页也不是用来重新导入的——要给别人复现，分享 `.lmc` 或导出的 config JSON。

### 1. 在哪里

点顶栏的 **Summary** 按钮（文档图标），在 **Colors** 旁边。它会在预览旁打开一个独立的非模态「Summary」窗口；再点一次按钮、或点窗口的 ×，即可关闭。换文档——New、Open（包括打开 JSON）或 Revert——也会把它关掉，因为这一页描述的是某一份文档。

窗口宽度固定为 1200 px，分左右两栏——左边是各设置组，右边是各层及其条目——因此一份常见的文档在 1280 × 900 的屏幕上一屏看全、无需滚动；高度随内容变化，到这个预算为止，只有特别长的文档才会滚动。它是只读的：页面上没有任何可编辑的东西。

### 2. 页上有什么

自上而下：

- **版本号**——画出这张图的 Lumice 版本。两张总结图有出入时，先看两边各是哪个版本画的，比较起来最省事。
- **Sun**——Altitude、Diameter、Spectrum（或自定义光谱的表）。灯光文档则显示 **Lamp (meters; heights above ground)**：仰角、眼距与眼高、半径、光束与晶层高度界的开关及其已启用字段、范围、消光（/km）和光谱。不打印非当前光源及已禁用的字段。
- **Simulation**——Rays(M)（以百万计，与滑条一致）、Max hits、Infinite rays。
- **Render**——Lens Type、FOV、相机的 Elevation / Azimuth / Roll、Visible 与 Front、Resolution、EV 与 EV Anchor、Mode（screen / print）、Show As（normal / channel_br，仅 Mode 为 Screen 时），Back fade、Ray color，以及 Sky Color 和 Paper Color 两种底色。Screen 使用 Sky Color，Print 使用 Paper Color。非 Globe 镜头也列出 Back fade，但不生效；GUI 没有 Ray color 染色控件。
- **Use lamp**——光源选择布尔值：Sun 为 `false`，Lamp 为 `true`（主面板对应 **Sun | Lamp** 按钮）。
- **Settings**——主面板上没有控件、只能在 Settings 面板里改的少数设置（目前：ray allocation）。单独列出，是为了让你对着程序读这一页时知道该去哪里找它们。
- **Layer N**——一行标题写该层的多次散射概率与条目数，随后是两张表，每个条目一行，两张表都以条目在层内的序号（`#`）开头，所以一张表里的某一行能对上另一张表里的同一行：
  - **Crystals**——`#`、**Enabled** 与 **Weight**（卡片上的开关与比例）；**Crystal**：从 0 开始的池编号（与从 1 开始的条目 `#` 不同）、你起的名字、类型，拼法与晶体卡片和 Colors 窗口完全一致；**Zenith / Azimuth / Roll**：三个朝向分布完整印出，Zenith 前面带晶体的 axis 标签（`Plate · G 0(1)`：Column / Plate / Parry / Lowitz / Random / Custom——标签是晶体自己携带的名字，不随参数重算），所以调过 std 的预设（std 5 而不是 1 的 Column）也看得出来；参数漂出标签常见范围时 Zenith 旁会显示 **!** 徽标，悬停可看详情；**Filter**：按卡片的拼法（`3-5-1 In PBD`，或 `None`），后面跟 filter 的名字——多行 filter 与卡片一样只印首行加 `(+N more)`，要读全部行请开 Filter Editor。
  - **Shape**——`#`，然后是编辑器 Crystal 页的各列：棱柱为 Height，锥体为 Prism H / Upper H / Lower H / Upper A / Lower A，再是 Face 3–8。列是两种类型的并集，某一行用不到的列就留空。

  两张表下方有一行图例，写明分布字母的含义。

**分布记号。**凡是从分布里抽取的值——三个朝向角，以及你随机化了的任何形状参数——单元格写作 `字母 中心(展宽)`：字母表示分布类型（`G` Gauss、`U` Uniform、`Z` Zigzag、`L` Laplacian、`G*` Gauss (legacy)），括号前后的两个数就是面板控件上的那两个数——朝向的 Mean 与 Std / Range / Amplitude / Scale 输入框，形状参数的中心与展宽——不做任何换算：`U 0.900(0.100)` 是 Range 框写着 0.100 的均匀分布，即区间 [0.85, 0.95]，不是 ±0.100。两个简写：没有随机化的形状参数只印数字（`1.000`）；全周均匀的朝向——均值 0、范围 360，也就是 Random 预设的 azimuth 与 roll——折叠成单个 `U`。同步的形状参数在值后面标 `· sync N`。

多数标签与面板一致，如 `Rays(M)`、`EV Anchor`、`Sky Color`。`Visible` 对应 View 面板 *Visibility* 下的三个单选按钮；`Use lamp`、`Ray color` 和 `Back fade` 与面板的差异见上文。当前配置下禁用的字段会省略：全天镜头省略 FOV / Elevation / Azimuth / Roll / Visible / Front；Infinite rays 开启时省略 Rays(M)。无论哪种 Mode，Sky Color 和 Paper Color 都会列出。

页上的值是各面板呈现给你的值，不是内部交给仿真器的值：选了 `linear` 镜头就印 `linear`，尽管预览内部总是先仿真一张全天纹理再在屏幕上重投影。描述「你怎么看这个程序」而非「这个场景是什么」的设置——叠加线及其颜色、背景照片及其路径、面板布局、日志级别、哪些窗口开着——不在页上，所以截图不会带出这些本地偏好。

值的拼法沿用文档本身的：`fisheye_equal_area`、`relative`、`full`——与 `.lmc` 文件和 Settings 面板只读列所用的字一样。

### 3. 截图

没有图片导出按钮；用操作系统自带的截图工具框选这个窗口——macOS 上 ⌘⇧4 再按空格点窗口，Windows 上 Win+Shift+S，Linux 用桌面环境的等价快捷键。几层的文档在窗口里绰绰有余；文档长到页面需要滚动时，截两张或先精简文档——这一页会把所有层与条目都印出来，不论有多少。

要的是文字而不是图片时，版本行下方左侧的 **Copy as text** 把这一页放进剪贴板：先是版本行，然后每个分组是标题加每字段一行 `标签<TAB>值`，然后每一层是标题加它的两张表（单元格以制表符分隔、表头行在前），最后是分布记法的图例。它与窗口画出来的是同一份页面模型，屏幕上的每一行就是剪贴板里的一行。

### 4. 另见

- 导出的 config JSON——用 CLI 能渲染的形式描述同一张图 → 顶栏 **Save** → `Config JSON...`（[gui-guide_zh.md](gui-guide_zh.md)）
- 把当前设置存为个人默认值 → **Settings** 面板，它列出同一批设置行及其出厂值（[gui-guide_zh.md](gui-guide_zh.md)）
