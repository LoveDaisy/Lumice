[English version](06-raypath-analysis.md)

# 光路分析与 Path Inspector

Analyze 分开回答两个问题：**这个场景或天空区域的光由哪些路径贡献**，以及
**一条字面光路在选定姿态或天空方向上发生什么**。前者用 MC 发现，后者使用 Sun 的解析 Inspector 面板。
Lamp 距离贡献在同一个 Inspector 窗口中显示采样聚合读数。

## Lamp 光路发现

Lamp 支持 **Run → Analyze → Run Analyze**、**Whole sky** 和 **Point** 视锥、选行、
搜索、物理 **P/B/D** 归并、CSV 与适用的 **Exclude**。保留 Render 画面；只有明确选行或
搜索操作才选中行。选择单晶体 Lamp 路径后，天空画布默认显示 **Lamp Outline**，
支持 Plate、Column、Parry、Lowitz、固定倾角自转等 1/2 自由度参考族。悬停线段可读其冰晶到观察者的
线段端点距离（**米**）。覆盖层只读，不劫持相机拖动、缩放、Point 标记拖动或 Alt/Option 选区；
普通点击不选择解析节点或查询 Fiber。冻结的单晶体行可双击或点击 **Inspect Path** 打开统一 Inspector；
解析 Profile、Fiber、Blur 和 u-Sphere 仍仅适用于 Sun。

Whole sky 和 Point 均可直接双击尚未选中的行：首击预览，第二击打开对应路径。
选择、采样、取消及切换光路不会挪动列表行。表格下方固定高度的状态区显示发现与预览状态、
失败和 **Stop MC sample / Retry MC sample**；较长的选择详情可在该区滚动查看。
**AnalysisList** 旁的 **(i)** 提供 CPU 采样来源、覆盖限制及能量/不确定度列的解释。

Lamp Inspector 首次打开时位于可用区左下角，默认最多 720×380 设计像素，
宽、高分别不超过可用区的 65% 和 42%，便于同时观察天空中心和拖动距离图。可按需移动、缩放；
切换光路和重新 Analyze 会保留窗口、分隔条及图层选择。已有保存布局优先，仍支持独立视口。

状态按任务分别报告：

| 状态归属 | 含义 |
|---|---|
| **Discovery** | 列表发现：等待首个结果、运行中的部分列表、停止中、已停止、完成、中断或最终读取失败。`Completed (list only)` 只表示列表发现完成。 |
| **Path query** | 所选光路的几何查询正在运行、已返回、失败或停止；`settled` 不表示已找到全部边界。 |
| **Lamp Outline** | 几何轮廓等待、不可用、部分结果/拒答、停止或搜索结束。保留可用线段；成员/API 警告只影响轮廓。未采到边界不证明边界不存在。 |
| **MC sample / MC Path Preview** | CPU 采样和距离/天空归约独立报告进度、停止、内存/覆盖错误和有限采样完成。预览另标明 `visible` 或 `hidden`；Inspector 打开时，隐藏预览仍继续采样和更新距离图。 |

底栏 `MC ready / MC done` 描述 Render 模拟；`Background` 表示仍有后台任务，悬停可查看各任务状态；
天空旋转标记另标明 `Path query` 和/或 `MC sample`。轮廓警告不否定已有 MC 距离估计；MC 失败也
不能裁定几何覆盖。列表下方的状态区可滚动查看完整原因，Inspector 底栏显示几何状态。
没有所选光路时明确显示空态。停止发现或几何查询会保留已有列表/几何结果；停止 MC 采样会释放捕获，需要显式重试；Inspector 打开时，重试保留原来的预览显示选择。

**MC Path Preview 与 Distance Profile**：打开符合条件的冻结 Lamp 行的 Inspector 即自动启动
单层 CPU 采样（32 MiB 捕获 / 16 MiB 归约）并显示主画布预览，无需在 Inspector 内另勾选开关。
采样始终覆盖 **Whole Sky**，即使该路径来自 Point Cone 发现。**Layers → MC Path Preview** 只控制
主画布覆盖层；关闭它仍保留已打开 Inspector 的距离剖面。Inspector 关闭时，启用该覆盖层会按需采样。

现有画布控件可独立切换 **MC Image**（Render 原图）与 **MC Path Preview**（独立光路采样），
**Lamp Outline** 位于 Layers。预览默认 **Fixed**，同一光路的所有距离切片共享全距天空峰值参照；
**Auto** 显式按当前切片峰值拉伸。两者都是相对热图，不代表 Render 绝对亮度。
零贡献背景不再遮暗原图，不可用区保留淡斜线，有效区在 **256×128** 图上插值。

左键拖动图中空处创建 **Distance Range** `[lower, upper)`（米），默认全距也可直接起画。
半透明琥珀色区域标明选中侧，明亮的同色边界与小手柄标明原区间，反选时仍留在原区间。
拖区间内部整体平移、拖边界调整（边界优先）；线性平移保持米宽，对数平移保持上下界比，
到边界时整段停止。**Invert** 选择区间外贡献，拖动对象仍是有边界标记的同一区间。
右键仍可拖建范围。**Esc** 恢复本次拖动前的范围；空处双击或 **Reset** 恢复全距并清除反选。
精确输入可覆盖尾部，编辑保留完整精度、常态用紧凑有效数字。拖动期间持续归约既有捕获，
联动天空和当前读数，不重新追迹。

单条全距参考曲线表示按发射曝光归一化的每米贡献；右轴为全光路 **%/m**，分母包含双尾。
线性、对数轴都按实际米宽计算密度。悬停显示距离、贡献密度、整箱百分比、原始 Y、标准误
（缺失时显示 unavailable）和操作提示。图旁常显当前范围、选中贡献百分比与样本数。
蓝色曲线仅带轻淡底色，纵轴按贡献值加 10% 留白；标准误仅在悬停和采样详情中以数值呈现。
采样详情与尾部在 **Text Information** 中折叠；标准误描述独立重复的有限 CPU 采样，
不证明收敛，不是置信界，也不是完整 Render 分解。尾部保留质量，不赋予虚构密度宽度。

天空中 **Lamp Outline** 旁的 **(i)** 集中解释模型假设、启用 beam 时忽略光束锥的提示及
有限搜索限制。彩色线样只对应当前视图实际绘出的边界种类；等待、未完成/拒绝、不可用和错误
作为独立可见警告保留，不使用粉色 Fold 线样。

**Lamp Outline 近似**：理想全向点光源，忽略灯的有限半径、取向展宽和光束锥；启用 beam 时
信息提示会明确说明未按光束裁切。使用冻结灯的方向/距离与标称晶体（n = 1.31），对 Fold、
孔径、内部 TIR、入/出射掠射和 Corner 曲线按冻结晶层 `[z_min, z_max]` 和观察者中心射程裁剪。
不会额外绘制晶层平面或射程球面的截边。有限采样不证明完备；超过灯距 1000 倍的距离和
非孤立放置连续族会被省略。Random 3 自由度、单面路径及接近天顶/天底的灯不可用。

**Layers → Eye-adjacent Arcs** 为独立、默认关闭的 b → 0 贴眼参考弧，仅在冻结晶层包含
观察者（`z = 0`，包含边界）时可用。参考弧仍只读，不给出 Lamp 亮度或距离剖面；
轮廓是几何支持信息，不是光强、宽谱或消光测量。

分析冻结完整提交场景：光源与光谱、晶体、条目比例与过滤器、光束、球灯半径、射程、晶层边界、
眼高参考、消光，以及 ROI 和运行身份。编辑不会重新解释旧行；改场景后先 Run，再 Run Analyze。
编辑场景时保留已打开 Inspector 的冻结快照并提示场景已变，清除主画布覆盖层；切换 Lamp/Sun 或
同源场景的 Run 和 Run Analyze 保持已打开 Inspector 的位置、尺寸、布局与显示偏好；未打开的不会自动弹出。
分析期间保留并标明旧冻结光路，主画布清除过期叠加。完整终读成功后，只有同一稳定晶体身份和完整物理光路类
可唯一匹配时才跟随新冻结结果；未发现或身份有歧义时窗口保持并明确提示，可直接点其他行继续。
停止、失败、中断、部分结果和尚未终读都保留旧图并标记“是否仍存在尚未确定”，不会误报最终未发现。
重跑成功且唯一匹配后恢复用户原来的 MC Path Preview 显示意愿，即使只开预览、关闭 MC Image；
原先主动关掉的预览不会重开。已有选行但 Inspector 已关闭时也可跟随，窗口不会自动弹出。
分析期间主动关窗撤回待跟随意图，晚到结果不能重开。换源或换文档仍重置 Inspector。
移动 Point 圆心、Alt/Option 定位或切换 Whole sky/Point 只使发现表需要刷新，旧表仍按捕获区域和
圆心解释（信息提示中可查），不会变成新 ROI 的发现结果。显示半径只在旧圆心的已有分环内重算统计。
这些操作保留选中光路、全天 Inspector、距离区间和主图叠加，关窗时也一样；持按拖动全程逐点跟随，
直到松开或显式取消。移回原处可消除 ROI 过期提示；重跑中改 ROI 也不撤回跟随。
清除、无选择或对称性改变保持已打开 Lamp 窗口的空态，清除旧光路标题并撤回选择和待跟随意图；
对称重读失败保留上次表格并标出其实际归并。
选中摘要只给出 **n = 1.31 下名义晶体**的楔角、平板与取向族内禀信息，不是 Lamp 天空位置、
宽谱测量或唯一真实光线。

**覆盖范围：** 这是第一散射层的独立 CPU 单次散射发现，不是对屏幕 Render 像素的分解。
普通带链追迹绕过 Render 的直通光积分及选出射优化，直通路径可能缺失或有偏；等高灯退化和
低样本伪影仍可能发生。没有记录路径不代表物理零光。CSV 写明来源；能量占比只针对所标区域的
已记录发现能量。同晶体的条目在列表中合计，尚无逐条目能量或距离/空间放置联合样本。
**+/-** 仍是计数启发式，不是带权、相关事件的置信区间；接管误差界与
**other (not recorded)** 桶分别报告有界记录损失。

物理 P/B/D 与过滤器标签等价类可能不同，非对称晶体尤其如此。新 Exclude 在标签对称会扩大
集合时写入字面成员；现有 Out 过滤器若无法准确表达该物理集合则拒绝操作，需改用无对称过滤器
或直接编辑。In 过滤器及跨层链仍遵守原有限制。展开类可能含未观测成员，不表示每个成员都有
可测能量。

## 发现贡献光路

在顶栏从 **Render** 切到 **Analyze**。三列工作区与 Render 共用场景文档：左侧是晶体、
Sun 与视图控件，中间是主图，右侧是 AnalysisList。尚无 MC 图像/服务器时，先用顶栏 **Run**
渲染场景。选择 **Whole sky** 或 **Point**（初始选择），在 **Options** 中设置锥半径与光线预算，
再显式按 **Run Analyze**。Stop 等待发现运行退出并保留最终部分表格，工作区和 CSV
标注 **Discovery stopped: partial results.**。首帧前显示等待状态，预算完成标注
**Discovery completed (list only).**。选中一行或打开 Inspector 都不是 Run。
拖动 Point 标记或 Alt/Option+单击主图可放置锥中心；普通拖动与滚轮仍是相机手势。

主图把 MC 预览与所选路径的 Sky Map 叠在一起。**Layers** 独立控制 **MC Image**、
**Path Density**、**Arc Curves**、**Blur Band**、**Dispersion**、**TIR Markers**、**TIR Arcs**、
**Corridor Walls** 与 **Optical Bounds**（后四项中仅 TIR Arcs 初始开启）。
MC 与 Density 同开时，以调暗的 MC 为参照混合诊断亮度；两者都关时，在暗天空上保留启用的曲线。
Density 只用于屏幕：截图、全天导出与 Render 工作区不继承它。普通静止单击可见弧线选中原生节点，
单击空天空则查询独立的三维 Fiber。这些路径拾取要求选中可检视的单晶体路径，不移动 ROI。

Sun 的 **Entry Grazing** 与 **Exit Grazing** 在 **Layers** 和 Inspector **Overlays**
中分别控制、默认关闭，共用状态与资格判定。它们要求至少两个面的入射/出射路径及恰有两个自由轴的
Q² 参考流形（Column 或 Lowitz）。绿色实线表示入射极限，橙色点划线表示出射极限，独立于
Arc Curves。这些只读光学极限**忽略有限孔径**，允许部分反射，不提供有效光线、通量或 Profile，
不拦截普通弧/天空拾取、Point 标记拖动及 Alt/Option 放置 ROI。平行 slab 的两种极限重合，只在
Entry 下报告。不支持的上下文显示禁用原因，Lamp 使用独立的 Lamp Outline 图层。计算按需启动；两个开关都撤回或
最后一个显示宿主关闭时取消，旧路径/骨架/代次的完成结果被拒收。图例区分 pending、incomplete、
none sampled 等状态，Diagnostics 保留逐成员有限采样覆盖；没有采样线段不等于极限不存在。
隐藏图层保留 Inspector 选择与已有曲线图。

AnalysisList 解释路径身份、能量占比、累计占比和不确定度。P/B/D 按**物理等价**合并行，
不改变总能量。filter 编辑器的同名位是**标号等价**；在受限晶体或取向下，它可能覆盖更多路径。

Search 按不区分大小写的子串筛选正能量行，不改变捕获时的占比或累计占比。Enter 选中并滚动到
首个匹配；只打字不改变选择。清空搜索恢复全部行与 **other (not recorded)**。**Export CSV** 导出捕获的完整表，
不是仅导出搜索匹配。**Exclude** 通过共用文档写入符合条件的所选光路 filter，不是新解析查询。
多重散射行、过期场景与不兼容的 In filter 都有明确拒答。等待、过期、停止、部分和不可用结果
保持可辨；旧结果不能被读成编辑后场景的测量。场景不匹配时，主图清除路径绘制、回到 MC，
直到下一次显式 Analyze 捕获；旧表仍可读，并显示刷新警告。

## 检视一条字面光路

对于 Sun，选中一行预览路径，阅读紧凑的路径/分解摘要，按 **Inspect Path**（或双击该行）。
打开单一 Inspector 会复用所选路径的 runtime，不重启相同查询。贡献曲线位于上方，
下方并列天空与晶体视图，右侧是可折叠的 **Text Information** 边栏，三个分隔条均可拖动。
所有视图共用一个游标：

- **Sky Map**：默认的左下视图，与主图共用天空相机和游标，显示原生 Family / Caustic /
  Collapsed / Fiber 曲线及可用的局部模糊、色散信息。按需计算密度时，弧线先显示，
  底部状态栏报告计算状态。图层开关只改变绘制和拾取，不改变物理。在 Column、Lowitz 等有两个
  自由轴的参考流形上，**Overlays → TIR Arcs** 显示青色虚线的内部临界角弧；在 Arc 选择器中
  选 step/face/piece，可联动其局部单页 profile、天空、u-Sphere 与晶体。
  **Corridor Walls** 只显示中性色点线几何，没有选择或 profile；两层都受 **Arc Curves** 控制。
- **u-Sphere**：从 Sky Map 切到交互式三维 Globe，查看晶体坐标系中的光源方向。
  蓝色边界、橙色虚线 TIR 弧、粗略偏折等值线与临界点解释保留的支撑；原生轨迹和点跟随共用游标。
  拖动旋转、滚轮缩放，Reset 或双击恢复路径相对视图。单击正面可见轨迹节点可选中它。
  背面物理绘制被裁去，背面游标为空心并带标注；有限搜索的覆盖与拒答不代表物理支撑为空。
- **3D Crystal & Ray Trace**：当前姿态的真实接触点与方向，可选 **World** 或 **Crystal**
  坐标系，Overlays 中可控制累计 **Energy %** 与面标号。旋转/缩放/重置只改变观察，不改物理姿态。
  恢复拒答不会用近似路径替代。
- **Arc** / Fiber 曲线图：标题随上下文显示为 **Arc**、**TIR / local sheet** 或带天空坐标的 Fiber 标题。普通 Arc/Fiber profile 的 Total 与可开关的原生密度、面积、透射及适用几何因子共用 log10 轴，
  提供 **Fit** / **Full** 范围。极点明确标注、物理零值保留、不可用区间断开绘制。
  悬停预览节点，单击/拖动锁定节点，同时移动天空、球面与光线。**T_B/T_R** 在独立右轴显示蓝/红
  透射率比，并联动各视图的光谱事件标记；比较的是显式折射率，不是对 MC 光谱积分。
- **Text Information**：分解、带限定的当前节点光学、模糊和色散，以及可展开的 Terrain Claims
  与 Diagnostics。Terrain 须显式请求；读数不另算一套物理。在 **Selected optical summary** 中，
  悬停 step/face 行的标签或数值，可在受支持的原生 profile 上预览该界面的单独 Fresnel 因子；
  **Pin** 保留一条曲线，**Unpin** 清除，另一行的 Pin 替换它。
  这些曲线使用参考折射率，不适用于 Collapsed Arc 或 Random Radial 的聚合统计。

**Random 3D** 参考的 profile 自动显示 **Radial I(delta)**，即单条字面路径在 Haar 均匀 SO(3)
取向下的辐亮度随偏折角的变化；单击/拖动可联动天空圆环、u-Sphere 等值线与晶体 witness，
也可在 **Text Information → Radial Features** 中选择条目；径向图例的 **I_R / I_B** 控制红、蓝比较辐亮度曲线。
**Overlays → Optical Bounds** 增加光学边界与闭合临界环；独立的空天空 Fiber 拾取提供
**Back to Radial**，恢复保存的径向游标。

Inspector 从一条**字面路径**出发，将请求的物理 P/B/D 类展开为天空不同的代表。
精确保留的正旋转可按守恒整数重数合并成员；非正镜像仍分开。成员选择器联动 profile、晶体与
u-Sphere。参考流形自动遵循捕获轴分布的推荐，不替换真实轴密度。BandSum 按重数求和各代表的
物理亮度，以相对对数色阶显示；它不是 D65 渲染、显示曝光或收敛证明。钉死轴、截断、拒答与
部分结果保留自己的限定；rank-zero 回答保留总光量。

**Collapsed Arc** 的默认 profile 是整条 fiber 的面积 × 透射平均值，分为面积和有效透射分量。
**Weighted density** 使用捕获的取向分布；Text Information 保留另一个量——整条 fiber 的积分
及主导 witness。**Inspect Fiber** 在所选基底节点查询 Fiber；曲线选择器区分
**Family (Q^2) / Sky-point fiber #n** 与 **Off-family SO(3) / Sky-point fiber #n**，优先选择可用的族内分支。
标题随分支显示 **Fiber (Q^2)**、**Off-family SO(3) Fiber** 或 **Full SO(3) Fiber**，后接天空高度角和方位角；没有独立的 domain 选择器。
未发现可选分支时仍可检视已计算的 Q² 截面。**Back to Arc** 恢复已保存的分支/节点。独立天空拾取则发现全维
Fiber；空结果解释与贡献占比只描述有限已发现支撑，不保证完备，也不证明全天消光。

忙碌时 header 显示 **Stop**，否则显示 **Retry**。关窗、调整分隔条/图层或移动相机都不启动
发现运行。替换文档/路径使旧查询意图失效；取消与 revision 栅栏禁止过期结果被重新采纳。
Stop 可能等待一个有限操作结束，但不能把其过期回答变成新的成功。

## 命令行与集成

`Lumice analyze` 保留 CPU MC 发现与 CSV：

```bash
Lumice analyze -f examples/config_example.json --roi cone --center 43,0 --radius 2 --csv out.csv
Lumice analyze -f config.json --symmetry none --rays 5M --seed 7
```

`--center <alt>,<az>` 接收一个逗号分隔的参数：天空点的**绝对高度角、方位角**，单位为度，
不是相对太阳的偏移。太阳位于 `<sun_altitude>,<light_source.azimuth>`（省略 `light_source.azimuth` 时默认为 `0`）；
`--roi cone` 必须同时指定 `--center` 与 `--radius`。
上例针对自带示例，锥中心为高度角 43°、方位角 0°；换场景时应选择目标晕形所在的天空方向。
空表只说明这次发现运行未在该区域记录到路径，不证明物理零光。

CLI 还支持 `--roi frame`；预算、记录容量与复现口径见 [CLI 入门](03-cli-quickstart_zh.md)。
`render`、`benchmark` 同样保留。旧 `raypath` survey/point/probe/report CLI 已退役，没有别名。
确定性 C 集成使用 `lumice_analyze.h`，不再使用已移除的 `lumice_raypath.h`。

## 延伸阅读

- [现役交互合同](../gui/analyze-interaction-contract.md)
- [Inspector runtime、测度与视图](../gui/path-inspector.md)
- [C API](../interfaces/c_api_zh.md)
- [过滤与物理分组的对称语义](../raypath/raypath-symmetry.zh.md)
- [v1 历史用户指南](../archive/raypath-analysis-guide-v1_zh.md)——仅保留已退役的操作记录
