[English version](06-raypath-analysis.md)

# 光路分析与 Path Inspector

冰晕图像告诉你光落在何处。**Analyze** 帮你找出产生某个结构的晶体光路，**Path Inspector** 则让你深入探索其中一条。对远处的 **Sun（太阳）**，可以检查天空曲线和晶体姿态；对附近的 **Lamp（灯）**，还可以查看贡献光线的晶体在空间中的位置，并检视一条实际采样的光线。

先阅读[理解参数](03-understanding-parameters_zh.md)，了解取向和面号。对六棱柱，`3-5` 表示从侧面 3 入射、侧面 5 出射；`(3-5) -> (3-5)` 表示依次经过两颗晶体。形状和取向共同决定哪些光路能有贡献。

<a id="discover-contributing-paths"></a>

## 1. 发现光路：Whole sky 或 Point

1. 打开场景，例如 [`sun-dogs.json`](../../examples/sun-dogs.json) 或 [`street_lamp_halo.json`](../../examples/street_lamp_halo.json)。按 **Run** 得到参考图像。没有渲染图像也能运行 Analyze。
2. 在顶栏从 **Render → Analyze** 切换。左侧是场景控件，中间是天空图，右侧是 **AnalysisList**。切换工作区不会开始模拟。
3. 选择 **Whole sky** 概览全天的贡献光路，或选择 **Point** 调查一个小天空锥。在 Point 模式拖动标记，或在图上 **Alt/Option 单击**放置中心。在 **Options** 中设置半径和光线预算。普通拖动旋转视角；支持的投影下，滚轮改变视场角。
4. 按 **Run Analyze**。这是一次独立的蒙特卡洛发现运行：它采样光线建立表格，同时保留 Render 图像。按 **Stop** 后，等运行排空即可保留部分表格。看到 **Discovery completed (list only)**，才表示本次请求的预算已完成。
5. 单击一行预览该光路。双击它，或选择 **Inspect Path** 打开检视窗口。单晶体光路支持详细检视；多次散射链仍可在表中研究，但没有单晶体 Inspector。

![水平片晶的 Sun 光路发现与 Inspector](../figs/analyze-sun.jpg)

**结合采样范围读表。** E % 是已捕获天空区域内的记录能量占比，Cum. % 是累积占比。P/B/D 合并物理等价光路。**+/-** 列是基于计数的估计，并非加权光能的置信区间。**other (not recorded)** 表示光路未能保留在有限记录容量内的能量。更多光线可能揭示稀有光路；没有记录到光路，并不证明没有光。

可以按面序列或晶体标签搜索。输入只筛选显示行；按 **Enter** 选中首个匹配项。各占比仍沿用原分母。清空搜索恢复完整表格。**Export CSV** 导出带来源信息的已捕获表格，而非仅导出搜索结果。**Exclude** 修改共享场景中符合条件条目的过滤器；先看可用性提示，再重新 Run 查看改变后的图像。

## 2. Sun：把天空结构与晶体光路联系起来

第一次可从 `sun-dogs.json` 开始：Run、发现 Whole sky，再选择 **3-5**。主天空图会叠加该光路的曲线。**Layers** 独立控制原始 **MC Image**、**Arc Curves**、可选的 **Path Density**、**Blur Band** 和 **Dispersion**。Path Density 是该光路的诊断热图，不等于 D65 渲染图的颜色或绝对亮度。

打开 **Inspect Path**，需要时放大窗口。拖动窗格分隔线，为曲线或晶体留出更多空间；用右边缘箭头折叠 **Text Information**。各窗格共享一个选中点：

- **Profile**（顶部）：标题随所选 Arc 或 Fiber 改变。悬停预览一点；单击或拖动保持选中。在支持时，分量曲线帮助区分取向密度、截光面积和透射率。**Fit** / **Full** 改变曲线显示范围。
- **Sky Map**（左下）：显示该光路到达天空何处。单击可见曲线选择其上的一点。在空白天空静止单击，会查询哪些晶体姿态能让该光路朝向该方向；这些解称为 **Fiber**。这与放置 Point 发现锥是不同的操作。
- **u-Sphere**（左下的另一视图）：显示相对晶体的光源方向。拖动旋转，滚轮缩放。轨迹和选中点与其他窗格联动。Reset 或双击恢复视角。
- **3D Crystal & Ray Trace**（右下）：显示所选晶体姿态及恢复出的光线接触点。切换 **World / Crystal** 坐标，旋转、缩放以理解面序列。面号和 **Energy %** 帮助跟随每次相互作用。这些相机操作不改变被检视的物理姿态。
- **Text Information**（右侧）：提供光路解释和当前点的光学读数。遇到部分或不可用结果时展开 Diagnostics。无法恢复光线时，不会画一条替代光线。

对 `quickstart.json` 这样的随机取向场景，曲线可能自动显示 **Radial I(delta)**：一条光路的贡献随偏折角如何变化。选中曲线上的一点，可以联系天空环、u-Sphere 和产生该偏折的晶体姿态。这用于解释光路机制，并非一次新的全场景渲染。

研究时可在相应 Overlays/Layers 菜单探索 **TIR Arcs**（内反射的临界角边界）、**TIR Markers**、**Entry Grazing** 和 **Exit Grazing**。禁用项目会解释不支持的原因。掠入/掠出线忽略有限晶面的口径，只提供光学边界，不提供亮度或可选光线接触点。**T_B/T_R** 比较两个参考折射率下的透射率，并不积分场景光谱。部分、停止或不可用读数应按其显示的说明解读。

<a id="lamp-discovery"></a>
<a id="lamp-光路发现"></a>

## 3. Lamp：轮廓与采样天空预览

打开 `street_lamp_halo.json`，Run 后切到 Analyze。先试 **Whole sky**，再将 **Point** 放在一条弯曲分支上。Lamp 发现是独立的 CPU 运行，**只使用第一散射层**。其表格不是 Render 像素的分解：直通光路可能缺失或有偏，有限采样也可能漏掉微弱贡献。

选择 **3-5** 等单晶体行。两种不同工具帮助解释它：

| 工具 | 回答什么 |
| --- | --- |
| **Outline**（支持的光路默认开启） | 理想化光路边界可能出现在何处？悬停线段可查看两端的观察者距离，单位米。 |
| **MC Path Preview** | 对该选中光路独立进行 CPU 采样后，光到达了何处？打开 Inspector 会开始采样，并开启其天空叠加层。 |

Outline 假设理想全向点灯和折射率为 1.31 的名义晶体，忽略灯半径、取向展宽和光束裁剪。它支持 Plate、Column 等受约束取向；随机三轴取向和某些退化几何不可用。有限搜索不证明已找到所有边界。与 Render 比较前，先看信息图标和警告。

在 **Layers** 独立切换 **MC Image**、**Outline** 和 **MC Path Preview**。预览是相对热图。**Fixed** 在选择距离时保留全天距离范围的共同亮度参考；**Auto** 把当前选择拉伸到自身峰值。判断所选贡献减弱了多少时，使用 Fixed。关闭预览不会停止已打开 Inspector 的距离和空间检视。即便该行来自 Point 发现，Inspector 的采样也覆盖 **Whole Sky**。

![保留天空图上的 Outline 与 MC Path Preview](../figs/analyze-lamp-sky.jpg)

![Lamp Inspector 中的距离区间与空间贡献点云](../figs/analyze-lamp-distance.jpg)

## 4. Distance Profile：分离近处与远处贡献

Lamp Inspector 上方是 **Distance Profile**，下方为 **3D Density** 和 **3D Crystal & Raypath**，右侧为 **Text Information**。首次在左下角以宽松的 1040 × 600 打开，限制在工作区宽度的 75%、高度的 65% 以内，为上方天空保留空间。Distance Profile 默认占左侧高度的 40%，下方两个 3D 窗格占 60%。可调整分隔线；更换光路和重复 Lamp 发现会保留布局。

蓝色曲线显示按**晶体到眼睛距离、每米**计算的贡献。右轴为整条光路的 **Path % / m**；空间框选生效时改为 **Box % / m**。悬停可查看每个分箱的百分比和可用的标准误差；所选占比与样本数帮助把刷选区间联系到整条光路。远距离尾部可以有能量，却没有绘出的密度。Text Information 下可查看采样详情。标准误差描述有限次 CPU 重复采样，并非收敛保证。

- 在曲线空白处左拖创建以米为单位的 **Distance Range** `[lower, upper)`；右拖也可创建区间。
- 拖动轮廓区间内部移动它，拖动任一边缘调整大小。在对数轴上移动保持端点比值，而非米数宽度。
- **Invert** 选择轮廓区间以外的部分；原轮廓区间仍是拖动目标。精确数值边界可以包含尾部。
- 拖动中按 **Esc** 恢复本次拖动前的区间。在空白处双击或按 **Reset** 恢复所有距离，并清除 Invert。

刷选时，天空预览和空间点云高亮利用保留样本更新，无需重新追迹光线。**Distance Reset 会保留下文的空间框选**。

## 5. 3D Spatial Density：寻找贡献晶体的位置

这个窗格绘制实际采样的晶体位置，按其光贡献加权。它是贡献图，并非大气晶体浓度的测量。观察者、灯以及可用的地面/层边界参考，为点云提供物理背景。

| 视图 | 用途 |
| --- | --- |
| **Side** | 正交侧视，比较距离和高度；可在此框选。 |
| **Top** | 正交俯视，比较横向位置；也可在此框选。 |
| **3D** | 围绕点云旋转、缩放和平移；用 **Fit** 重新取景。 |
| **Eye** | 使用主天空投影及宽高比，从观察者视角查看贡献。 |

![Lamp 空间密度的 Top 视图与框选](../figs/analyze-lamp-box.jpg)

![同一个 Lamp 选中样本的 Eye 视图](../figs/analyze-lamp-eye.jpg)

在 **Side** 或 **Top** 拖出方框，限制贡献位置。框会贯穿未显示的深度，并非有限大小的三维长方体。新框替换旧框，切换相机视图后仍保留，并同时限制天空预览和全距离曲线。按 **Clear** 或 **Esc** 清除框。距离刷选和 Invert 在框内生效；组合使用可回答“这条分支的近处贡献，哪些来自这个高度带？”等问题。

底部状态标明框选来源，例如 **Spatial box (Side) | Clear / Esc**，切换到 Top、3D 或 Eye 后仍可辨认。密度工具栏的 **(i)** 提供手势说明。

**Dim outside / Selected only** 改变未选点的绘制方式，不改变选择。**Fixed / Auto** 控制投影的相对亮度。切换相机、刷选或调整这些显示选项都会复用捕获的点。

## 6. 选一个真实样本：3D Crystal & Raypath

Lamp 晶体窗格起初为空。单击一个明亮密度点而不拖动，或选择 **Sample → Pick Strongest**。Side、Top、3D 和 Eye 都支持拾取。光点重叠时，会选择拾取邻域内最强的有效贡献样本，不一定是空间中最近的晶体。**Next Sample** 依次切换贡献样本；**Clear Sample** 清除选择。

![一个选中的 Lamp 样本：空间光源–晶体–观察者三角形及其晶体内光路](../figs/analyze-lamp-sample.jpg)

晶体窗格现在显示**一条真实捕获事件**，包括保存的晶体形状、姿态和晶面接触点。**Text Information → Sample** 给出实际面序列、波长、灯到晶体距离 **a**、晶体到观察者距离 **b**、光学权重和示意比例。晶体工具栏保持单行 **World / Crystal**、**Reset**、**Overlays**、**Sample**；窄窗格改用坐标系选择器和 **Controls** 菜单，仍可重置、切换覆盖层和控制样本。空间窗格标出实际 **S → X → O** 三角形：采样光源点、晶体和观察者。晶体为检视而放大；其绘图比例不是三角形中的物理大小。

该样本只解释一个贡献者，不是平均晶体姿态，也不代表整片点云。改变距离或空间选择会清除它，需在新选择中重新拾取；仅改变相机则保留它。更换光路、重试或重新捕获也需要重新选样本。恢复失败会显示不可用状态，不会猜测光线。Sun 专有的解析 Profile、Fiber、Blur 和 u-Sphere 不用于 Lamp。

## 7. 刷新结果与理解状态

区分三种活动：**Discovery** 建立表格，**Path query / Outline** 计算几何，**MC sample** 提供 Lamp 预览和空间/距离读数。底栏的 **MC done** 指 Render 模拟；悬停 **Background**，或阅读列表下方状态和 Inspector 页脚，了解正在进行的分析任务。常规有限网格部分覆盖显示柔和的 **Outline (partial)**，精确 status、unresolved、placement_continua、collapsed 计数保留在 **Outline (i)** 与 **Text Information → Outline diagnostics**。真实错误、拒绝、取消和不支持状态仍显示警告。轮廓警告不会使独立可用的距离估计失效。

改变晶体、过滤器或光源几何后，重新 Run 得到匹配图像，按 **Run Analyze** 得到匹配表格。既有 Lamp 检视可能继续显示，并明确标记为旧数据，不会被静默解释成编辑后的场景。移动 Point 标记或切换 Whole sky/Point，会标记发现区域待刷新，同时保留选中光路的 Whole Sky 检视。重复 Lamp 分析只会在能唯一匹配时跟随同一条光路，否则需要重新选行。切换光源类型或打开另一文档会重置 Inspector。

使用 **Stop MC sample / Retry MC sample** 控制 Lamp 采样任务。停止会释放捕获数据；重试会开始新采样。停止发现或几何工作可以保留部分结果及其状态。“Completed”只描述那个具名有限任务，不代表几何覆盖完备，也不证明其他地方没有光。

## 8. 命令行发现

CLI 可以在没有 GUI 时发现贡献光路并导出 CSV：

```bash
./Lumice analyze -f examples/sun-dogs.json --roi sky --rays 1M --seed 7 --csv sun-paths.csv
./Lumice analyze -f examples/config_example.json --roi cone --center 43,0 --radius 2 --rays 1M --seed 7 --csv point-paths.csv
```

`--center <alt>,<az>` 是一个逗号分隔的参数，以度给出**绝对天空高度角与方位角**，不是相对太阳的偏移。请选取当前场景确实包含目标结构的方向。CLI 还支持 `--roi frame`；交互 Inspector 是 GUI 工作流。预算、记录容量与复现方法见 [CLI 快速入门](03-cli-quickstart_zh.md)。

[配方](04-recipes_zh.md) · [GUI 指南](../gui/gui-guide_zh.md) · [过滤器参考](../configuration_zh.md#filter过滤器配置)
