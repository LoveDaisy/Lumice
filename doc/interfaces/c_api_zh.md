[English version](c_api.md)

# C接口使用文档

本文档详细说明C接口API使用方法。

## 概述

Lumice 提供了完整的C接口，方便与其他语言集成。C接口封装了C++实现，提供了简洁的API。

### 头文件

Lumice 的 C API 按能力拆成七个头文件，每个能力一个；按用到的内容包含对应的头，没有伞头。

| 头文件 | 内容 |
|---|---|
| `lumice_base.h` | 符号可见性、不透明句柄、错误码、日志、产品版本；其余各头都包含它（ABI 版本在单独的叶子头 `lumice_api_version.h` 中——需显式包含，见「常量」） |
| `lumice_scene.h` | 场景描述值类型与 `LUMICE_Scene` 的构建 / JSON API |
| `lumice_query.h` | 冻结场景的 CPU Lamp 事件捕获、空间归约、分页点流与单事件重放 |
| `lumice_render.h` | 渲染参数、标注、投影 |
| `lumice_editor.h` | 编辑器支撑：键名、合法性检查、晶体网格、光路文本校验、Miller 指数转换 |
| `lumice_engine.h` | 服务器生命周期、提交场景、结果帧、光路分析运行、后端选择 |
| `lumice_analyze.h` | Analyze v2 字面光路数学、姿态密度、原生曲线、Fiber、BandSum 与冻结结果读取 |

```c
#include "lumice_engine.h"  // 同时包含 lumice_base.h、lumice_render.h、lumice_scene.h
```

下文示例需要 `lumice_engine.h`（服务器、提交、结果）与 `lumice_scene.h`（构建场景），
前者已包含后者。

### 链接库

链接 `lumice` 静态库。

### 设计原则

- **统一错误码**：大多数 API 返回 `LUMICE_ErrorCode`，实际输出通过指针参数传递
- **数组+哨兵模式**：结果获取 API 使用固定大小数组 + 哨兵终止，无堆分配
- **零拷贝**：渲染结果的 `img_buffer` 直接指向内部缓冲区，无拷贝开销

## API参考

### 冻结场景 Lamp 空间查询（`lumice_query.h`）

此能力只依赖 `lumice_base.h` 与 `lumice_scene.h`，由 `liblumice` / `liblumice_testapi`
导出；`liblumice_analytic` 不变。它处理场景支持的 Monte Carlo 观测，
`lumice_analyze.h` 继续保持纯解析数学，`lumice_engine.h` 管理实时服务器会话。
所有查询同步执行，调用者自行安排工作线程；物理观察者固定在 O=(0,0,0)。

| 阶段 | 入口与结果 |
|---|---|
| 取消 | `LUMICE_QueryControlCreate/Cancel/Destroy`：单向取消，可共享给多个查询；必须活到所有调用返回 |
| 有界捕获 | `LUMICE_SelectedLampDefaults/Run/GetSummary/Destroy`：输入冻结场景、晶体 id、字面代表与物理 P/B/D 位；默认 8×2048 根、256 根批次、32 MiB、seed 73、CPU Auto |
| 快速归约 | `LUMICE_LampQueryDefaults/Run/GetSummary/GetDistanceBins/GetSkyAtlas/Destroy`：输入捕获结果、ROI、半开距离区间、凸世界平面、补集、距离边界、等立体角天空网格与旋转、发现诊断 |
| 分页点流 | `LUMICE_LampPointStreamOpen/Read/Cancel/Destroy`：输出调用者持有的 run/event、position、sky、b、y；每页最多 4096 点、扫描最多 65536 事件 |
| 单事件重放 | `LUMICE_SelectedLampInspectEvent`：输入源、run/event 与显式绘图尺度，返回最多 64 个交点、世界出射方向、晶体位置、实际采样光源点、光学权重、波长和字面面序列 |

Run/Create/Open 的输出槽必须非空且初始为 NULL；失败保持原值，已有句柄拒绝覆盖。
Destroy 接受 NULL 并清空槽。结果不可变，归约独立持有源；借用的 POD/double 数组
一直有效到对应结果 Destroy。距离箱保留两端尾质量，只有有限内部箱提供每米密度；
天空图按 longitude [-π,π)、display z [-1,1] 行优先排列，提供单元立体角及
全天采样下的归一化 Y/sr。比率的标准误差以独立 replication 为单位，不把事件数当样本量。
POD 转换视图的有界额外存储不计入 core 的 payload 预算。

捕获摘要缓存以米计的观察者距离范围 `min_b_m` / `max_b_m` 和正原始 Y 加权的
`y_p01_b_m` / `y_p99_b_m`。分位点取累积正 Y 首次达到 1% / 99% 的最小采样距离，
不插值。空捕获的范围为 NaN；没有正 Y 时分位点为 NaN。未完成捕获只描述已提交前缀。
这些是样本描述量，不保证总体支持范围，也不是置信区间。调用者可用主体范围构造自适应
线性/对数边界，同时保留两端显式尾质量；半开内部箱要包含精确最大值，可用
`nextafter(max_b_m, +infinity)` 作上边界。发布摘要的临时索引已预留在捕获预算内，
发布前释放，不计入 retained_bytes。

天空网格最多 `LUMICE_LAMP_SKY_MAX_CELLS`（32,768）格，支持 256×128。
`payload_bytes` 将内部保留容量及 replication/比率工作区峰值计入 `memory_bytes`，
独立持有的捕获不计入。C POD 数组额外占用
`sky_cells * sizeof(LUMICE_LampMass) + (distance_edge_count + 1) * sizeof(LUMICE_LampDistanceBin)`。
默认 16 MiB 归约预算可容纳 256×128、64 个内部距离箱、8 次 replication 和最多
262,144 个保留身份；更多 replication 或身份可能需要显式提高预算（最多 64 MiB）。
预算不足返回 MEMORY_LIMIT，不发布成功估计。

ROI 使用出射传播方向（负 sky）。空间选中为距离与所有 `normal·X <= offset` 的交集；
补集仅在 ROI 内求。归约不重跑光学，超出捕获 ROI 报 COVERAGE_UNAVAILABLE。
点流不受 identity_limit 截断，但每次 Read 必须指定原查询；其他视图报 STALE_VIEW 且不推进。
MORE 页可因扫描预算而为空。取消页 count=0，不发布部分点。

晶体模型没有指定以米计的粒子尺寸。重放点为
`crystal_position + drawing_scale * pose * body_crossing`，绘图尺度必须正且有限，
单位为“世界长度/归一化晶体单位”；这是显式尺度的示意折线，不是有限尺寸的光源到观察者光路。
run/event 只在本进程内有效。取消、过期身份和无法验证的重放通过命名状态返回，不提供部分几何。

无效指针返回 NULL_ARG，无效参数返回 INVALID_VALUE；异常不越过 C 边界。
捕获/归约的取消、预算不足、不支持或源不完整以 OK 加结果状态返回，必须先检查
GetSummary 的 status/has_estimate。未完成捕获的 estimate_y 为 NaN。
实现语义详见 [Selected Lamp](selected-lamp-cpu.md) 与 [Lamp query](lamp-query.md)。

### 常量

```c
// lumice_api_version.h——叶子头；在使用该宏的文件里显式包含
//（lumice_base.h 刻意不包含它，原因见下）
#define LUMICE_API_VERSION 510        // ABI 版本，编码为 major*100 + minor（v5.10）
// v5.10 在 SelectedLampSummary 末尾增加距离范围；须重新编译查询客户端。
// Lamp 天空网格上限增至 32768 格；独立 analytic ABI 不变。
// v5.09 新增 lumice_query.h 冻结场景 Lamp 查询；独立 analytic ABI 不变。
// v5.08 新增有限距离 Lamp 轮廓受控查询；已有布局不变。
// v5.07 新增 AnalyzeTraceGrazingBoundariesControlled；已有符号和布局不变。
// v5.06 将 LUMICE_MAX_CONFIG_RAYPATH_LEN 从 32 扩到 64（对齐 core kMaxHits）；须重新编译场景客户端。
// v5.04 追加 SceneSetExclusiveColors、SetNaturalVisible、FrameGetColorAssignment
// 和 LUMICE_ColorAssignment；既有符号及结构体布局不变。
// v5.03 追加 GetActiveScatteringLayerCount；既有符号及结构体布局不变。
// v5.01 追加 Random 径向剖面与原始特征目录；现有结构体布局不变。
// v4.78 追加算子等价字面光路展开与分组；没有结构体布局变化。
// v4.77 为 Analyze Family/Caustic/Fiber options 追加可选 density_law（布局破坏性变更，须重新编译）。
// v4.76 增加 FindRaypathSkyMirrors 与 AnalyzeMirrorResult（原生 trace 复用）。
// v4.75 为 collapsed 摘要追加面积/有效透射率，为 fiber 追加采样可达性诊断（布局破坏性变更）；
// Family1D profile 现在提供一维弧长 Jacobian 1/sigma1。
// v4.71 增加 GroupRaypathSkyMembers：按精确保留的正旋转对给定字面光路行分组。
// v4.70 removes the retired lumice_raypath.h capability and its symbols (breaking).
// v4.69 增加 AnalyzeBandSum / AnalyzeGetBandMap：确定性单光路全天亮度，区分钉死轴与取消，无伪栅格。
// v4.68 增加 AnalyzeCriticalDefaults / AnalyzePathCriticalPoints / AnalyzeGetCriticalPoints、
// AnalyzeControlCreate/Cancel/Destroy 及 Family1D/CausticLocus/LinkFiber 的 Controlled 入口。
// 既有符号与布局不变；新借用指针由其冻结结果拥有。

// lumice_base.h
#define LUMICE_MAX_RENDER_RESULTS 16  // 渲染结果数组最大容量
#define LUMICE_MAX_STATS_RESULTS 1    // 统计结果数组最大容量
```

**ABI 506：必须重新编译场景客户端。** `LUMICE_MAX_CONFIG_RAYPATH_LEN` 从 32 扩到 64（对齐 core `kMaxHits`），`LUMICE_FilterParam` 184 → 312 字节、`LUMICE_ColorPredicate` 172 → 300 字节、`LUMICE_ColorClass` 5788 → 9884 字节。

**ABI 505：必须重新编译场景客户端。** `LUMICE_GridLine` 24 → 36 字节、`LUMICE_RenderParam` 6460 → 9560 字节。新增 `width_px`（0 取 3 px，旧 `width` 仍无效），`angular_dist` 的 `center`（0 为太阳，否则为标记 ID + 1）、`draw`（0 沿用开关，位 0 线、位 1 字）。渲染器新增 `custom_horizon_style`、`horizon_color`、`horizon_opacity`、独立的 `horizon_width_px` 和 `display_overlay`。见[配置说明](../configuration_zh.md)。

`LUMICE_API_VERSION` 让调用方把编译时依赖的 ABI 钉死，在不匹配时编译期报错，而不是撞上结构体布局漂移导致的静默 UB：

```c
static_assert(LUMICE_API_VERSION >= 439, "Lumice header too old for this integration");
```

公开符号集增加、删除或结构体布局发生 BREAKING 变更时都会 bump。`lumice_base.h` 刻意不包含
`lumice_api_version.h`：宏**值**变化会使其包含闭包内全部 TU 的编译缓存条目失效，把 define 挡在
`lumice_base.h` 的宽闭包之外，bump 就只需重编文本上使用该宏的文件。凡引用 `LUMICE_API_VERSION`
处请直接包含 `lumice_api_version.h`。

### 散射参与范围

`lumice_scene.h` 的纯能力查询 `LUMICE_GetActiveScatteringLayerCount(type, configured_count)`：
Sun 返回全部配置层数，Lamp 至多返回一层，未知光源类型返回零。查询不修改或校验场景。
求解器、Lamp 兼容性校验和 GUI 编辑准入共用同一引擎规则；此追加符号不改变既有 ABI 布局。

### 算子等价字面光路（v4.78）

`lumice_editor.h` 的纯追加查询，不创建服务器或句柄，不改既有符号和结构体布局。
数学边界见[算子等价光路](../raypath/equivalent-raypaths.md)。

```c
#define LUMICE_RAYPATH_EXPAND_COMMUTING 1u
#define LUMICE_RAYPATH_EXPAND_PARALLEL_SUB 2u
#define LUMICE_MAX_EQUIVALENT_RAYPATHS 64
LUMICE_ErrorCode LUMICE_ExpandEquivalentRaypathText(
    const LUMICE_CrystalParam* crystal, const char* text, unsigned int flags,
    int filter_symmetry, char* out_json, size_t json_buf_size, size_t* out_required_size);
LUMICE_ErrorCode LUMICE_GroupEquivalentRaypathTexts(
    const LUMICE_CrystalParam* crystal, const char* const* texts, int count, int* out_group_ids);
```

`ExpandEquivalentRaypathText` 保持字面入面、出面、长度与内部 Householder 矩阵乘积。
位 1 展开可交换重排；位 2 展开平行面对换，仅当位 1 同开时与重排组合；零标志只返回原路径。
文本为 ASCII 十进制面号以单个连字符分隔，含 2–64 个合法面，不能有相邻同面、空白、通配符或
多段选项。接受前导零，输出规范十进制文本。法线来自指定楔角的生产几何，随机高度和面距不改变
法线；被几何禁用的锥面没有可用法线。未知类型、非法文本、保留 flag 位或 P/B/D 位返回
`LUMICE_ERR_INVALID_VALUE`。不可用分布或楔角返回 `LUMICE_ERR_INVALID_CONFIG`：要求标量有限、
分布类型有效、spread 非负、楔角在 [0,90] 内。

两次调用：先传 `out_json=NULL, json_buf_size=0`，`*out_required_size` **含结尾 NUL**；
再分配该长度的缓冲并调用。crystal、text、required-size 指针为空返回 `LUMICE_ERR_NULL_ARG`；
NULL 输出配非零容量、容量不足返回 `LUMICE_ERR_INVALID_VALUE`。容量不足仍写所需长度，但
不部分写输出缓冲；其余错误不修改输出。非 NULL 缓冲配零容量是容量不足，不是查询。
输入只在调用期间借用。

`3-1-5`、flags=2、B 开启的输出例：

```json
{"commuting":["3-1-5"],"parallel_sub":["3-2-5"],"covered_by_pbd":[true,true],"overflow":false}
```

`commuting` 第一项总为原路径，其余重排在前，`parallel_sub` 仅放不重复的新对换成员。
`covered_by_pbd` 布尔数组按两数组拼接的顺序对齐，使用 **Filter 标号语义**，D 仍受取向条件限制；
covered 不会删除候选。总数最多 64，真正发现第 65 个不同成员才设 overflow。不包含逆序改写，
不承诺几何可行或能量相等。

`GroupEquivalentRaypathTexts` 按 `(入面,出面,长度,M)` 返回最早兼容代表的输入索引，矩阵逐对比较
容差为 `1e-5`，不量化哈希分桶、不沿容差链传播。可识别调用方提供的等长 braid 等价词，
不合并不同长度或端点相反的路径。单项 NULL、非法或短路径返回 `-1`，不使整批失败。
即使 count=0，所有顶层指针仍须非空；负 count / 未知晶体类型返回 `INVALID_VALUE`，
非法晶体返回 `INVALID_CONFIG`，顶层 NULL 返回 `NULL_ARG`。整批错误不修改输出。

### 精确天空成员分组（v4.71）

`lumice_editor.h` 追加一个纯查询 `LUMICE_GroupRaypathSkyMembers(crystal, member_faces,
face_count, member_count, out_representatives)`。输入为连续存放、等长的字面光路行，通常来自
`LUMICE_ExpandRaypathClass` 的物理语义展开。每个输出是该成员所属组中字典序最小的输入光路的索引，
重复光路取首次出现位置。按代表索引计数即可得到守恒的整数 multiplicity。行含 1–24 个成员，每条含 1–64 个合法面。

分组复用引擎现有的精确保留元素代数，只用同时保持姿态密度和精确捕获形状标量的**正旋转**。
非正的天空镜像不构成合并依据，行外光路不参与中间轨道遍历。这不是旧 P/B/D 门，其刻意保留的近似条款不变。
输入仅在调用期间借用，输出归调用者所有，不创建句柄。空指针返回 `LUMICE_ERR_NULL_ARG`；
无效计数、晶体类型或面号返回 `LUMICE_ERR_INVALID_VALUE`；不可用的晶体参数返回
`LUMICE_ERR_INVALID_CONFIG`。失败不修改输出；既有符号、结构体布局和展开语义不变。

### 原生天空镜像复用（v4.76）

`LUMICE_FindRaypathSkyMirrors` 沿用分组的严格参数相等与保留元素检查，返回最早的先前来源，
以及把来源字面面法线映到目标的非正 body 矩阵；无匹配为 `-1` 和零矩阵。
`LUMICE_AnalyzeMirrorResult(source, manifold, sun, G, compatible, out)` 构造独立持有的原生 trace：
`R'=S_sun R G^T`、`u'=G u`、`sky'=S_sun sky`。太阳竖直面反射固定 sun 和世界 z（太阳在极点时选 xz 面）。
D6h 仿射 Euler 映射保持固定轴 gauge、切向量、事件与标量积分；逐姿态检查流形边界及小于 1e-12 的矩阵重建误差。
私有 collapsed chart 在需要时从镜像 witness 重建。不兼容的域或 carrier 返回 OK、compatible=0、NULL，
供调用方独立追踪；无效输入报错。成功返回 compatible=1，Profile、光谱、collapsed 截面/线密度和节点展开
直接消费这个原生结果，不走 presenter 特供变换；销毁来源不会使新结果失效。
调用方必须传入来源 trace 的原始 sun 和 manifold；结果本身不记录它们。

### 密度感知曲线细化（v4.77）

`LUMICE_AnalyzeFamilyOptions`、`LUMICE_AnalyzeCausticOptions` 与 `LUMICE_AnalyzeFiberOptions`
追加 `const LUMICE_AnalyzeAxisLaw* density_law`（布局破坏性变更，调用方须重新编译）。
各 Defaults 将其设为 NULL，保留不含密度的细化；传入分布与 `AnalyzeDensityCreate` 一样使用以度为单位的
latitude，而非 zenith。包括 Controlled 变体在内，查询只在调用期间借用该指针。
内核按姿态密度与几何/光学因子共同细化原生曲线网格；不改变参考流形、不对返回几何加权，也不保留分布指针，
后续 Profile 仍须显式传入密度。原生镜像复用还要求当前密度保留 carrier 对称性；
`FindRaypathSkyMirrors` 必须接收该密度的轴分布，而非无关的 ensemble。

### Analyze v2：字面光路查询

`lumice_analyze.h` 是现役确定性解析能力头，直接暴露字面光路数学，不捕获场景、展开物理类或执行旧诊断路由。
与之独立，`lumice_engine.h` 的 MC 光路统计运行仍保留（`LUMICE_StartRaypathAnalysis` 等），供 GUI 发现列表与 `Lumice analyze` 使用。

- `LUMICE_AnalyzePathCreate` / `LUMICE_AnalyzePathDecompose` 创建并分解单条字面光路；`EvaluateU`、`Recover`、`Boundary`、`Kinks` 与 `CriticalPoints` 查询其方向场、有限晶体轨迹和结构。
- `LUMICE_AnalyzeManifoldFamily` 提供参考姿态流形；`LUMICE_AnalyzeDensityCreate` 另行持有真实轴分布。改变参考骨架不会改变真实密度，密度相对于归一化 Haar 概率（固定支撑上只计自由坐标）。
- `LUMICE_AnalyzeTraceFamily1D` / `TraceCausticLocus`、`LinkFiber`、`Profile`、`ExpandNode`、`ComputeChromaticShift` 与 `SkyBlur` 等使用原生结果身份和节点，不把旧 survey/report 文档转成新模型。
- `LUMICE_AnalyzeBandSum` 计算调用者提供的球面像元上的单条字面光路亮度，单位为单位入射辐照度下的 power/sr，不是物理类汇总或显示曝光。`AnalyzeGetBandMap` 区分 pinned、truncated、不可用像元与 rank-zero 总光量及其收敛信息，不能把它们画成黑图或宣称统计收敛。

- `LUMICE_AnalyzeRandomRadialDefaults` / `LUMICE_AnalyzeRandomRadialControlled` /
  `LUMICE_AnalyzeGetRandomRadial`（v5.01）将单条字面光路在 **Haar 均匀 Random SO(3)**
  下约化为径向剖面，不依赖太阳方向或姿态密度。缺省为初扫 20,000 / 自适应 80,000 个球面样本、
  4,000 个开放样本的加密触发量、256 格、开启色边评估。非 rank-zero 查询在开放样本稀疏时
  最多加密一次（包括已知光学域非空但零命中）；覆盖计数只描述最后一遍，而非两遍相加。
  光学界来自边界追踪与聚焦 onset；边界拒答时保留 NaN，即使格点找到光学有效点也不伪造精确界。
  `boundary_complete` 只陈述边界追踪事实，不证明多起点 Newton 找齐全部内部临界点。
  走廊界是采样极值，不证明任意窄的未采样走廊不存在。网格采用开放走廊界，否则采用可用光学界。
  每格亮度为 `sum(A*T)/N / (2*pi*(cos(lo)-cos(hi)))`，极点处使用数值稳定的等价三角形式。
  单位与 BandSum 相同，为单位入射辐照度下的 power/sr；`mean_area` 是开放样本的条件平均，
  有效透射率为 `sum(A*T)/sum(A)`，无面积时为 NaN；见证点最大化该格采样 `A*T`。
  比较路径必须形状与字面面序列一致，按红到蓝排列；各自的 `D_P`、面积与透射率落入同一网格，
  按 `wavelength_bins[w*bin_count+b]` 展平；落在主波长网格外的比较波长功率不计入网格。
  原始目录保留点质量、极点奇异、临界环和**所有已评估**色边，包含历史
  `visible_by_default_snapshot` 为假的项；该快照不充当目录过滤器或新展示判据。
  临界波长匹配仅在 onset 元组无歧义时可用。开放轨迹点是采样方向，不是可插值的连通弧。
  rank-zero 跳过地形搜索，仅求积总 Haar 点质量；零宽格亮度为 NaN，不伪造有限 Dirac 密度。
  协作取消保留计数，但不发布部分剖面/目录；未启用、不适用或未完成色边评估时
  `chromatic_complete` 为零。

路径上的调用须外部串行化。创建/查询只在调用期间借用输入；每个返回结果拥有独立的不可变快照，释放输入路径、密度或上游结果不会使它失效。
getter 可重叠读取；借用数组和字符串只活到所属结果的 `LUMICE_AnalyzeResultDestroy`，销毁前须结束全部读取。
`Destroy` 接收拥有句柄的指针槽、清空该槽，对同一槽 NULL-safe/idempotent；复制别名不产生另一份所有权。
输出句柄槽初始必须为 NULL。数值拒答、NaN、密度 flags 与覆盖不完整都是数据，不等于调用失败或空物理支撑。

`LUMICE_AnalyzeControlCreate` / `Cancel` / `Destroy` 提供单向取消；只有声明 controlled/control 参数的查询使用它。
CriticalPoints 使用自己的 callback 取消形态，其余有限查询不自动变成可取消。完整签名、单位和状态见 `src/include/lumice_analyze.h`。
GUI 消费与共享游标边界见 [Analyze 交互合同](../gui/analyze-interaction-contract.md) 和 [Path Inspector](../gui/path-inspector.md)。

**v4.70 为破坏性删除。** `lumice_raypath.h`、旧 `LUMICE_PathWorkspace*` / `LUMICE_PathWarmData*` / `LUMICE_PathCancelToken*`、survey/point/probe/report/map 与旧 representative-ray 入口及读取器全部退役。
没有 shim、别名、旧 JSON schema 兼容面或 `raypath` CLI；`lumice_analyze.h` 不是旧请求/结果的替代拼写。
MC `analyze`、`render`、`benchmark`、过滤、染色与独立 analytic 库导出面保留。

### Q² 走廊壁与 TIR Profile（v5.02）

独立的 typed BoundaryTrace，不扩充旧 CurveKind，也不进入焦散/旧 Profile 分派。
C 调用顺序：`AnalyzePathCreate` → `AnalyzeManifoldFamily` → `AnalyzeBoundaryDefaults` →
`AnalyzeTraceCorridorBoundariesControlled` → `AnalyzeGetBoundaryTrace` → `AnalyzeGetBoundaryArc`。
一次追踪取得当前字面光路的墙及每个内部反射步骤的临界曲线。入口步序为 0；重复面号仍按步骤区分。
`piece_index` 标识具体裁剪片段；同一原始 `branch` 可有多个片段，不能按 sky/u 去重。

选中 `INTERNAL_TIR` 片段后，以真实密度调用 `AnalyzeTirProfileControlled`，由
`AnalyzeGetTirProfile` 取得完整片段副本和已完成的节点物理量前缀（原始 `node_index` 不变）。
不重新追踪、不逆映射，也不接受替换的 sun/manifold；来源上下文已捕获。传入 path 必须在形状、
字面面序列和 n 上与来源按值一致。等价重建的 path 可用，错配拒绝。NULL options/control 为缺省/不取消。
ProfileDefaults 的选项控制上下文校验、掠射提示及相对秩判据。

逐节点提供 A、逐界面系数、T、ρ/logρ/flags、有符号 J 和几何可用性。
`q` 按 `free_axes` 顺序（0 方位角、1 zenith、2 roll），单位 rad；弧长为周期图表内的角坐标弦长累计，
不是天空弧长。墙残差及走廊 margin 单位为晶体长度，TIR 残差无量纲。
`positive_q` 指向几何开放侧或全反射侧；`regular` 仅表示两个标量侧探针成功，不表示天空满秩或有可恢复射线。
`positive_sky` 是未归一化微分像，可斜交/退化，不是天空单位法线或亮侧。光学 discriminant 与边界 TIR 残差符号相反。
临界步骤理论反射率为 1，实际系数来自原光学链，核验容差应考虑临界处平方根敏感性。

`J=F·(F_q1×F_q2)`，不用曲线速度代替。仅满秩时提供 `1/abs(J)`，奇异/不可用时保留 NaN，不加 ε。
`ρAT/abs(J)` 采用曲线核原始自由坐标 dq 口径，不转成 Haar 概率；它仅是当前片层贡献，
不是沿线密度、所有片层之和或 BandSum 归一化光度。零面积、奇异 J、密度 flags 必须分别处理。
`AnalyzeExpandNode(path, &view.arc.nodes[i].geometry, &expansion)` 返回真实接触点或明确拒答；
`g>0` 仍可能被面积数值门拒绝，不能偏移姿态伪造代表光线。墙不支持 TIR Profile。

状态、两端原因、有效预算、覆盖计数独立；SAMPLED/空曲线不证明全局找齐，`globally_complete` 始终为 0。
预算耗尽/取消保留已发布片段。Profile 的 `stop_requested/node_count` 描述已算前缀，
其 `trace` 字段保留来源证据。Profile 自持完整片段和嵌套界面数组，不依赖输入 trace/path/density 寿命。
各借用只活到所属结果 Destroy；销毁前结束读取。旧 Curve/Profile/Fiber 等 getter 确定拒绝新结果类型。
`AnalyzeMirrorResult` 对新类型返回 INVALID_VALUE、compatible=0、空输出；须对每条镜像字面光路重新追踪，不能复用错误面号。

完整 C 消费合同与后续 Inspector 接入顺序见[英文接口文档](c_api.md#q²-corridor-boundaries-and-tir-profiles-v502)。
新增符号由 `lumice_analyze.h` 进入 engine/test-api 自动导出面；独立 analytic ABI 不变。
不含 GUI、亮脊、包络、手绘或色散曲线追踪。

### Q² 光学掠射边界（v5.07）

`AnalyzeTraceGrazingBoundariesControlled` 与走廊边界查询共用参数、取消机制和读取器。
它要求两个自由转轴及至少两个面，允许部分内反射，按无限延伸的晶面求光学极限。
原有的走廊查询仍然只返回有限孔径边界和内部全反射临界线。

入射掠射的残差为首面的带符号入射余弦。
出射掠射的残差为出射面向外的入射余弦减去 `sqrt(1 - 1/n²)`。
在临界点，取最后一段内部光线在出射面上的切向分量，归一化得到出射方向。
展开后为平行平板时，出射临界与入射掠射重合，仅返回入射线。
所有中间反射面仍会限制这两类曲线的可行范围。

可读取面号、从 0 开始的步骤、分支、端点、q、残差和几何节点中的 param、pose、u、sky、arclength。
走廊余量和天空雅可比为 NaN，regular 为假，不使用导数和侧探针字段。
这些点仅供几何参考，无亮度或 TIR Profile。有限采样可能漏掉小环和相切点，需查看覆盖统计。
联合 gate 的可行侧探测使用向内方向的可用角距离。舍入误差使严格可行侧无法解析时，
`coverage.unresolved_cells` 会增加；带未解析证据的空结果不代表掠射极限不可行。

边界覆盖计数衡量工作量和不确定性，不能用来计算网格覆盖率。
`evaluations` 统计实际计费的标量／光学采样和导数求值，包括根校正、细分、裁剪及联合可行侧 witness。
`corridor_evaluations` 统计走廊重叠余量求解次数（掠射查询为零）。
`unresolved_cells` 保留既有 ABI 字段名，统计各 feature 的未解析网格判定
（三角形或有连接歧义的四边形），再加上未解析的细化 admission 点，包括裁剪探针。
同一 feature 内，掠射点的判定在闭环搜索、旋转、裁剪及分支拆分之间复用；拓扑闭环的重复起点不新增 admission。
独立求值的细化点及不同 feature 即使坐标重合也分别计数。因此未解析数可大于网格单元数，既不是唯一网格单元／Q 坐标数，也不是覆盖百分比。
`degenerate_cells` 统计各 feature 的退化三角形判定次数，`failed_projections` 统计失败的根／细分／节点构造次数。
这些只是采样诊断，`globally_complete` 始终为零。复用 admission 判定仍保留 BUDGET、CANCELLED 和 DEADLINE 状态的含义。

### 有限距离 Lamp 轮廓（v5.08）

新增 engine Analyze 符号：`LUMICE_AnalyzeLampDefaults`、
`LUMICE_AnalyzeTraceLampOutlineControlled`、`LUMICE_AnalyzeGetLampOutline` 和
按索引读取的 `LUMICE_AnalyzeGetLampLine`。已有布局及独立 analytic ABI 不变。
输入 path、眼到灯单位向量、manifold、可选 options/control 仅在调用中借用；
`*out` 初始必须为 NULL。结果独立拥有不可变节点数组，直至
`LUMICE_AnalyzeResultDestroy(&result)`；销毁 path/control 或读取其他结果不影响借用。
读取器拒绝错误结果类型及 [0,line_count) 之外的索引，失败时清空读取输出。
空参数返回 NULL_ARG，不支持的上下文、非空输出槽和非法选项返回 INVALID_VALUE，且不发布结果。

新增 `LUMICE_AnalyzeLampOptions`、`LampNode`、`LampLine` 和 `LampOutline` 类型，
完整声明见 `lumice_analyze.h`。kind 区分折返、有限孔径壁、内部 TIR、入/出射掠射及角点；
step 是从 0 开始的字面步骤，face 是物理面号，折返/壁/角点均为 -1。
sky 从眼指向晶体，u 在晶体系从晶体指向灯，pose 为行主序晶体系到世界的旋转。
distance 是眼到晶体距离除以眼到灯距离，仅返回 0 < distance < max_distance_ratio（1000）。

默认 grid=160、budget=4,000,000、本体步长 0.25°、天空步长 0.5°；API 角度单位均为弧度。
grid 范围 8–512，budget 为正，两个步长必须有限且严格处于 (1e-5,0.1) 弧度。
evaluations 包含光学评估及距离放置，严格不超预算。取消沿用单向 control，返回 OK，
结果 status 为 CANCELLED，可带已完成前缀。status 使用 `LUMICE_AnalyzeBoundaryStatus`，
BUDGET 与 SAMPLED 不同。SAMPLED 且 collapsed=1 表示代数平板算子退化且采样发现可行状态，直通路径没有线；
SAMPLED 且 collapsed=0、line_count=0 只表示本次搜索为空，不证明物理无光。
globally_complete 始终为 0；unresolved 记录中止的追踪或已知非孤立折返集合，placement_continua 记录遇到且未输出的
非孤立距离方程次数（不是物理分支数）。这些统计不构成完整性证明。

晶体接近灯时，先算 `lamp-distance*sky` 再归一化会损失 O(epsilon L/a) 的相对方向精度。
`pose*u` 保留局部光学极限方向；此处应检查绝对空间闭合，不能用相减后的单位方向充当精确参考。

仅支持理想全向点灯及全圆周期的 1/2 自由度方位旋转族。拒绝 Random、部分自由轴、
单面路径及 hypot(lamp.x,lamp.y)<1e-3 的近垂直灯。不包含光束、灯半径、晶层、射程裁切或贴眼 Sun 线。
精确等高的重根仅解一次；附近的不同物理根不做距离聚类。
使用前请阅读[几何推导、可行侧偏移及覆盖限制](../raypath/lamp-outline.md)。

### 留存能力的版本记录

**v4.49** 是纯追加加一处行为恢复。新增 `LUMICE_CouldFilterMatchFace(crystal, face, symmetry)`——考虑 filter 自身 P/B/D 的 `LUMICE_CouldCrystalHaveFace`（没有面积的面仍可经由 filter 对称重新编号到的面匹配）——以及 `LUMICE_ExpandRaypathClass(crystal, faces, n, symmetry, semantics, out, &count)`，按两种含义之一（`LUMICE_SYMMETRY_SEMANTICS_LABEL` / `LUMICE_SYMMETRY_SEMANTICS_PHYSICAL`）给出一条光路在一组对称位下的等价类（至多 `LUMICE_MAX_RAYPATH_CLASS_MEMBERS` 个成员）。行为：**filter** 的 P/B/D 恢复为标号等价，与 v4.46 及以前相同——P、B 不论晶体形状与取向都生效，D 不变。下文 v4.47、v4.48 所述的收窄现在只适用于光路分析列表的分组；`LUMICE_GetCrystalSymmetry` 与 `LUMICE_IsPApplicable` / `LUMICE_IsBApplicable` 含义不变，服务于该分组与 filter 编辑器的提示（见 `raypath-symmetry.zh.md` §1.1）。没有结构体变化。

**v4.48 也有布局变更。** `LUMICE_CrystalSymmetry` 在 `d_effective` 之后新增尾部字段 `p_effective`、`b_effective`（sizeof 16 → 24）；`LUMICE_GetCrystalSymmetry` 会写满整个结构体，调用方需重新编译。同时新增 `LUMICE_IsPApplicable(roll 类型, roll 全宽)` 与 `LUMICE_IsBApplicable(方位角类型, 方位角全宽, zenith 类型, zenith 中心, zenith 全宽)`——P、B 的取向分布一半（对应 `LUMICE_IsDApplicable`）。光路约化现在只在 roll 对 60° 平移不变（满圈 uniform）时应用 P，只在 zenith 关于 90° 对称且方位角满圈 uniform 时应用 B：Parry 弧不再把 3-5 与 4-6 并为一行，板状晶体不再把 1-3 与 2-3 并为一行。`p_effective` / `b_effective` 是这两个条件再与形状相交（`rotation_step < 6` / `horizontal_mirror`）。

**`p_effective` 的当前语义（不占版本号——零 ABI 变化，无结构体变化）：** 它现在报告分析分组自身的推导——保留旋转集（roll 周期性，加上「zenith 关于 0°/180° 对称且方位角满圈 uniform」时极点折回的 180° 子群，再与形状实有旋转相交）——而非 roll 探针再交 `rotation_step`。Lowitz 对齐（zenith 高斯中心在极点、roll 锁定）会把 `p_effective` 从 0 翻到 1：其 180° 子群在该处合并分析行。`LUMICE_IsPApplicable` 本身不变，仍回答 roll 单一问题；台账见 `lumice_api_version.h`。

**v4.46：** `LUMICE_RenderParam` 在 `globe_back_fade` 之后新增尾部字段 `display_mode`（`LUMICE_DISPLAY_MODE_NORMAL` / `LUMICE_DISPLAY_MODE_CHANNEL_BR`，sizeof 6456 → 6460），调用方需重新编译。JSON 键为 `render.display_mode`，取值 `"normal"` 或 `"channel_br"`。该字段引入 gamma 之后的 sRGB B − R 灰度诊断；在 `tone: print` 下无效果，开启时带色类配置的场景不产出光路染色合成图。零值即 normal，所以零初始化的结构体和不含该键的文档渲染结果不变。

**当前 `channel_br` 契约（后续语义修正，不改结构体布局）：** `clamp(0.5 + 2·(B − R), 0, 1)`
读取同一曝光和视角下、**未叠加天空底色的晕图** gamma 后 sRGB 通道，排除天空底色与背景照片，
也不在计算后加回底色；空天空为中灰。结果仍随曝光与裁剪变化，须在同一 EV 下比较；叠加层保留原色。
这不是对 v4.46 当时含天空输入语义的追溯改写。

**v4.45 就是一次这样的 break。** `LUMICE_RenderParam` 在 `view_dist_label` 之后追加 `float globe_back_fade`（sizeof 6452 → 6456），调用方需重新编译。它是 `globe` 镜头的背面渐隐范围——球的背面在轮廓之后多深的范围内仍然可见、随离相机的距离渐隐（JSON 键 `globe_back_fade`，见 `configuration.md`）。其余镜头忽略它；0（零初始化值与 JSON 默认值）只显示朝向相机的半球，即此前各版本的画面。没有任何移除或重排。

**v4.39 就是一次这样的 break。** 第五个注解 family——视场距离圆，即与相机**光轴**成等角距的圆，是 `angular_dist`（以太阳为参考）的以光轴为参考的孪生——让两个结构体在尾部增长，调用方需重新编译。`LUMICE_RenderParam` 在 `paper` 之后新增 `view_dist[]` / `view_dist_count` / `view_dist_line` / `view_dist_label`（sizeof 4904 → 6452），与 `angular_dist` 四字段逐项同形；`LUMICE_AnnotationRequest` 在 `marker_count` 之后新增 `view_dist_deg` / `view_dist_count`（128 → 144），其标签以 kind `LUMICE_ANNOTATION_VIEW_DIST`（4）返回。JSON 键为 `grid.view_dist`、`grid.view_dist_line`（默认 true）、`grid.view_dist_label`（默认 false），形态与 `angular_dist` 三键完全一致；缺键即 family 关闭，所以 v4.39 之前写下的文档渲染结果不变。没有任何移除或重排。有两点是**刻意不做**的：没有 `reference_dir_view`——圆心就是视图自己的前向（elevation / azimuth / roll），core 已经为前半球裁剪推导了它，请求本身已决定了圆心，再加一个方向字段只是它的第二份拷贝；且它结构上与 `lens_shift` 无关——移轴移动的是光轴的**像素**而非光轴，圆跟着光轴走。另一点与其他三个线开关相同：零初始化的 `LUMICE_RenderParam` 里 `view_dist_line` 读作 0，而 JSON 默认为 true，请显式设置或走 JSON。两个结构体现在都在头文件里带精确 sizeof 的 `static_assert`，下一次尾部追加若不同时递增版本号即为编译错误。

**v4.13 就是一次这样的 break。** `LUMICE_CrystalParam` 在结构体末尾新增了一个字段：`int sync_group[LUMICE_SHAPE_SCALAR_COUNT]`，同时新增了十个 `LUMICE_SHAPE_SCALAR_*` 索引常量。核心仿真器自 v4.12 起就已经能表达形状标量 sync group（同组的若干形状标量在一个晶体实例上共享一次随机抽样——完整语义见[`configuration.md` 的形状标量 Sync Group 一节](../configuration.md#shape-scalar-sync-groups)），但 `LUMICE_CrystalParam` 当时没有对应槽位，导致配置文件、GUI、以及任何调用方——三者都只能走这唯一一条通路——的声明会被静默丢在地上：核心侧永远收到"全部独立"，且没有任何警告。结构体布局发生了变化，调用方需要重新编译；但行为不变——零初始化的 `sync_group`（与此前一个被清零/`{}` 初始化的 `LUMICE_CrystalParam` 的状态相同）意味着每个标量都独立，与此前完全一致。`LUMICE_SHAPE_SCALAR_*` 按 **RNG 抽取顺序**索引 `sync_group[]`（prism：`HEIGHT` 之后是 `FACE_0..FACE_5`；pyramid：`UPPER_H` 之后是 `PRISM_H`、`LOWER_H`，再之后是 `FACE_0..FACE_5`），这个顺序刻意**不同于** `LUMICE_CrystalParam` 本身的字段声明顺序（`height` / `prism_h` / `upper_h` / `lower_h`——注意 `upper_h` 与 `prism_h` 相对抽取顺序是互换的）。一个组的 leader——即整个组的分布会被规范化到的那个成员——被定义为组内最小的 `LUMICE_SHAPE_SCALAR_*` 索引，所以这个顺序是有约束力的：若把它对齐到结构体字段顺序，会静默改变一个混合组里到底是哪个成员拥有分布。

**v4.12 也是一次 break。** 宽值结构体 `LUMICE_Config` 及所有只为喂养它而存在的东西被移除：`LUMICE_Config` 本身、三个提交入口（`LUMICE_CommitConfig` / `LUMICE_CommitConfigFromFile` / `LUMICE_CommitConfigStruct`）、`LUMICE_ParseConfigString` / `LUMICE_ParseConfigFile` / `LUMICE_ConfigToJson`、`LUMICE_ConfigCreateColorClasses` / `LUMICE_ConfigReleaseColorClasses` / `LUMICE_ConfigReleaseCompositions` 所有权辅助函数，以及 C++ RAII 头 `src/include/lumice_config_scope.hpp`。`LUMICE_Scene` 取代了它们全部。不提供任何 shim 或别名：调用已移除符号的代码会编译失败——这正是预期的迁移信号。

### 数据类型

#### LUMICE_Server

服务器句柄，不透明指针类型。

```c
typedef struct LUMICE_Server_ LUMICE_Server;
```

#### LUMICE_Scene

场景句柄，不透明指针类型。它是本 API 的配置容器，完整生命周期见 [配置](#配置)。

```c
typedef struct LUMICE_Scene_ LUMICE_Scene;
```

#### LUMICE_ErrorCode

错误码枚举。大多数 API 的返回值。

```c
typedef enum LUMICE_ErrorCode_ {
  LUMICE_OK = 0,             // 成功
  LUMICE_ERR_NULL_ARG,       // NULL 参数
  LUMICE_ERR_INVALID_JSON,   // JSON 格式错误
  LUMICE_ERR_INVALID_CONFIG, // 配置内容错误
  LUMICE_ERR_MISSING_FIELD,  // 缺少必填字段
  LUMICE_ERR_INVALID_VALUE,  // 字段值无效
  LUMICE_ERR_FILE_NOT_FOUND, // 文件不存在/无法打开
  LUMICE_ERR_SERVER,         // 服务器错误
  LUMICE_ERR_UNKNOWN,        // 未被以上类别覆盖的内部失败
} LUMICE_ErrorCode;
```

#### LUMICE_ServerState

服务器状态枚举。

```c
typedef enum LUMICE_ServerState_ {
  LUMICE_SERVER_IDLE,      // 空闲状态
  LUMICE_SERVER_RUNNING,   // 运行中
  LUMICE_SERVER_NOT_READY, // 未就绪
} LUMICE_ServerState;
```

#### LUMICE_LogLevel

日志级别枚举。

```c
typedef enum LUMICE_LogLevel_ {
  LUMICE_LOG_TRACE,    // 追踪
  LUMICE_LOG_DEBUG,    // 调试
  LUMICE_LOG_VERBOSE,  // 介于 DEBUG 与 INFO 之间的详细诊断
  LUMICE_LOG_INFO,     // 信息（默认）
  LUMICE_LOG_WARNING,  // 警告
  LUMICE_LOG_ERROR,    // 错误
  LUMICE_LOG_OFF,      // 关闭日志
} LUMICE_LogLevel;
```

#### LUMICE_RenderResult

渲染结果结构体。

```c
typedef struct LUMICE_RenderResult_ {
  int renderer_id;                   // 渲染器ID
  int img_width;                     // 图像宽度（像素）
  int img_height;                    // 图像高度（像素）
  const unsigned char* img_buffer;   // 图像数据缓冲区（RGB格式，只读）
} LUMICE_RenderResult;
```

**注意**：
- `img_buffer` 指向的图像数据由库内部管理，不需要手动释放
- `img_buffer` 是其来源 `LUMICE_ResultFrame` 的只读视图，有效期直到该帧被
  `LUMICE_ReleaseResultFrame()` 释放为止——持有帧本身就是保住这段像素的手段，
  另一个读者去取自己的帧不会让你手上的失效
- 如需数据活得比帧更久，请在释放前自行 `memcpy` 拷贝
- 图像数据格式为RGB，每个像素3个字节（R, G, B）
- 图像数据大小 = `img_width * img_height * 3` 字节
- 哨兵标识：`img_buffer == NULL`

#### LUMICE_StatsResult

统计结果结构体。

```c
typedef unsigned long long LUMICE_RayCount;

typedef struct LUMICE_StatsResult_ {
  LUMICE_RayCount ray_seg_num;      // 光线段数量
  LUMICE_RayCount sim_ray_num;      // 模拟光线数量
  LUMICE_RayCount crystal_num;      // 本次 run 实际采样出的不同晶体几何数（见“注意”）
  LUMICE_RayCount orientation_num;  // 本次 run 实际采样出的不同晶体取向数（见“注意”）
} LUMICE_StatsResult;
```

`LUMICE_RayCount` 在所有平台上都至少为 64 位，包括 `unsigned long` 只有 32 位的 Windows。

**注意**：
- 哨兵标识：全零（`sim_ray_num == 0`）
- `orientation_num` 将取向与几何分开计数。固定形状配随机轴时可以只有一个几何，却有大量取向；
  与 `crystal_num` 相同，它受 CPU/GPU 采样密度影响，不能作为跨后端 parity 断言。
- `crystal_num` 是**本次 run 实际采样出了几个不同的晶体几何**，不是构造了几个晶体对象。
  形状由固定数值给定时只会抽样一次、之后全程复用，所以形状不含随机分布的场景恰好报出
  它的（散射层 × entry）总数 —— 第 1 层 3 个 entry 加第 2 层 2 个就报 5，与 `ray_num`
  无关。给形状加上分布（`height` / `face_distance` 上的 `{"type": "gauss", ...}`）后，
  这个数随实际抽出的几何数增长 —— 这正是用来确认形状随机化是否真的生效的观察量。
- **不可跨后端比较**。CPU 路线逐 ray-group 抽新几何；GPU 路线在 K-shape 几何时钟关闭
  （默认关闭）时每 dispatch 每 (层, entry) 只抽一次。同一场景在不同后端上因此报出不同的
  数值：这个差距就是两条路线的采样密度差异本身，不是需要抹平的不一致。
- 与 `num_workers`、与 batch/dispatch 粒度都无关。场景中形状固定的那部分按 committed
  config 清点一次，不是每 worker 一次、也不是每 batch 一次，所以性能旋钮动不了它；
  随机抽出的那部分则逐次累加 —— 那些确实是不同的几何，累加正是想要的答案。
- 形状固定的 entry 即使没分到光线（例如 `crystal_proportion` 为 0）也计入。
  这个量描述的是场景，不是调度。

#### LUMICE_ServerConfig

服务器配置结构体，用于 `LUMICE_CreateServerEx()`。

```c
typedef struct LUMICE_ServerConfig_ {
  int num_workers;        // CPU worker 数。0 = 自动：Linux/macOS 取物理核心数，Windows
                          // 取完整逻辑核心数，并应用平台上限；具体单源为
                          // ServerImpl::AutomaticWorkerBaseAndCap()。显式正值原样采用。
  unsigned int sim_seed;  // 确定性 RNG 种子。0 = 随机（默认）。
                          // 非零时收缩为单 worker，以获得逐位稳定结果。
  int preferred_backend;  // LUMICE_BACKEND_CPU / LUMICE_BACKEND_METAL / LUMICE_BACKEND_CUDA
} LUMICE_ServerConfig;
```

**注意**：
- 零初始化的结构体（`= {0}`）等同于默认行为（自动 worker 数、随机种子、CPU 后端）
- `num_workers` 在 CPU 路线决定渲染 worker 数；在 Metal/CUDA 路线不改变单 GPU render engine，
  而是决定常驻 CPU analysis pool 的大小，即 `LUMICE_StartRaypathAnalysis` 使用的 worker 数
- 当 `sim_seed != 0` 时，服务器把 CPU worker 组（GPU 路线上的 analysis pool 亦同）收缩为 1，
  使固定调用序列可复现
- `preferred_backend` 在构造时选择路线；`LUMICE_TRACE_BACKEND` 开发环境覆盖仍具有更高优先级

### 服务器生命周期

#### LUMICE_CreateServer

创建服务器实例。

```c
LUMICE_Server* LUMICE_CreateServer(void);
```

**返回值**：
- 成功：返回服务器句柄指针
- 失败：返回 `NULL`

**注意**：
- 返回的句柄必须使用 `LUMICE_DestroyServer()` 释放

#### LUMICE_CreateServerEx

使用自定义配置创建服务器实例。

```c
LUMICE_Server* LUMICE_CreateServerEx(const LUMICE_ServerConfig* config);
```

**参数**：
- `config`: 指向 `LUMICE_ServerConfig` 结构体的指针；传 `NULL` 等同于 `LUMICE_CreateServer()`

**返回值**：
- 成功：返回服务器句柄指针
- 失败：返回 `NULL`

**注意**：
- 返回的句柄必须使用 `LUMICE_DestroyServer()` 释放
- 当需要设置确定性种子或控制线程数时，使用此函数替代 `LUMICE_CreateServer()`

#### LUMICE_DestroyServer

销毁服务器实例。

```c
void LUMICE_DestroyServer(LUMICE_Server* server);
```

**参数**：
- `server`: 服务器句柄指针，可以为 `NULL`（安全）

**注意**：
- 销毁服务器会停止所有正在进行的处理。
- `LUMICE_DestroyServer` 是生命周期屏障，不会替外部调用方做并发同步。调用前必须阻止新的
  server 句柄调用，并等待全部在途调用返回（例如 join 调用线程，或使用外部销毁锁）；返回后不得
  再使用该 server 句柄。
- 销毁前已取得的结果帧是独立句柄，仍可在 server 销毁后读取和释放，但须遵守下文每帧自己的
  生命周期规则。

### 日志

#### LUMICE_SetLogLevel

设置日志级别。

```c
void LUMICE_SetLogLevel(LUMICE_Server* server, LUMICE_LogLevel level);
```

### 配置

配置存放在 `LUMICE_Scene` 里——一个不透明、增量构建的句柄。配置 server 只有一条路：先构建或解析出一个场景，再提交它。

```
   LUMICE_SceneCreate + Add*/Set*  ─┐
                                    ├─→  LUMICE_Scene  ──→  LUMICE_CommitScene(server, scene)
   LUMICE_SceneFromJson{,File}     ─┘         │
                                              └──→  LUMICE_SceneToJson  （保存 / 查看）
```

编写（JSON 或程序化）与提交是刻意分离的：`SceneFromJson` 从不碰 server，`CommitScene` 也从不接受文档。句柄归调用方所有，可以反复提交，最终必须销毁。

#### 场景生命周期

```c
LUMICE_Scene* LUMICE_SceneCreate(void);
LUMICE_Scene* LUMICE_SceneClone(const LUMICE_Scene* scene);
void          LUMICE_SceneDestroy(LUMICE_Scene* scene);
```

- `SceneCreate` 返回空句柄，分配失败时返回 `NULL`。所有权归调用方，最终必须传给 `SceneDestroy`。
- `SceneClone` 深拷贝出一个完全独立的句柄（无别名）。这正是旧的宽值结构体语义真正买到的东西——原子的模态编辑 + Cancel——现在只需一次调用，而不是一次六位数字节的栈拷贝。每个句柄都要各自销毁。`scene` 为 `NULL` 或分配失败时返回 `NULL`。
- `SceneDestroy` 对 `NULL` 是安全空操作。每个句柄只能销毁一次，重复销毁是未定义行为（与 `LUMICE_DestroyServer` 同一契约）。

#### 构建场景：`LUMICE_SceneAdd*`

```c
LUMICE_ErrorCode LUMICE_SceneAddCrystal(LUMICE_Scene*, const LUMICE_CrystalParam*, int* out_id);
LUMICE_ErrorCode LUMICE_SceneAddFilter(LUMICE_Scene*, const LUMICE_FilterParam*, int* out_id);
LUMICE_ErrorCode LUMICE_SceneAddComplexFilter(LUMICE_Scene*, const LUMICE_FilterParam*,
                                              const LUMICE_ComplexComposition*, int* out_id);
LUMICE_ErrorCode LUMICE_SceneAddRenderer(LUMICE_Scene*, const LUMICE_RenderParam*, int* out_id);
LUMICE_ErrorCode LUMICE_SceneAddScatterLayer(LUMICE_Scene*, const LUMICE_ScatterLayer*, int* out_id);
LUMICE_ErrorCode LUMICE_SceneAddColorClass(LUMICE_Scene*, const LUMICE_ColorClass*, int* out_id);
```

每个 `Add*` 追加一个条目，并把它的 0 基序号 id（同类条目中按插入顺序的下标）写入 `*out_id`。

- **id 由场景分配，传入结构体上的 `.id` 字段一律被忽略。** 之后构造的交叉引用字段（`LUMICE_FilterParam.crystal_id`、`LUMICE_ScatterEntry.crystal_id` / `.filter_id`、composition 的 term id）**必须**使用返回的 `out_id`，不能用自己挑的 id。
- **所有输入立即深拷贝。** 传入的 leaf 结构体可以是栈上临时量，调用一返回就复用或丢弃——本 API 里没有任何"必须活过 commit"的生命周期推理。`SceneAddComplexFilter` 同样会拷贝 composition 的 `term_ids` / `term_counts` 堆数组，调用返回后即可释放它们。
- **逐调用校验。** 每个 `Add*` 在写入前校验这一个条目的形状与枚举；失败时场景保持完全不变（不留半写状态）。
- `SceneAddFilter` 只处理 SIMPLE 分支（`none` / `raypath` / `entry_exit` / `direction` / `crystal`）。`type == LUMICE_FILTER_TYPE_COMPLEX` 的 filter 会被拒绝——请用 `SceneAddComplexFilter`，它同时接收 filter 标识与其 composition，并忽略 `filter->type` / `filter->composition_index`。

**返回值**（全部 `Add*` 相同）：
- `LUMICE_OK`: 成功，已写入 `*out_id`
- `LUMICE_ERR_NULL_ARG`: `scene`、输入指针或 `out_id` 为 `NULL`
- `LUMICE_ERR_INVALID_CONFIG`: 条目非法（枚举错误、计数越界），或该类条目已达对应的 `LUMICE_MAX_CONFIG_*` 容量上限

#### 镜头编号与视图校验

`LUMICE_RenderParam.lens_type` 与 `LUMICE_AnnotationView.lens_type` 使用[镜头表](../configuration_zh.md#lens镜头配置)的稳定编号。
将 JSON 名称大写后加上 `LUMICE_LENS_TYPE_` 就得到整数宏，场景头与渲染头都通过 `lumice_base.h` 提供它。
`LUMICE_MaxFov` 接收同编号的 `LUMICE_LensType` 枚举。例如 `fisheye_orthographic` 对应
`LUMICE_LENS_TYPE_FISHEYE_ORTHOGRAPHIC` 和 `LUMICE_LENS_FISHEYE_ORTHOGRAPHIC`，值均为 8。
界面展示顺序与编号独立。

- `SceneAddRenderer` 遇到未知编号返回 `LUMICE_ERR_INVALID_CONFIG`。`SceneGetRenderer` 读回编号与换算后的角度。
- `SceneFromJson` 与文件入口对已给出的 `lens` 要求 `type`，缺失返回 `LUMICE_ERR_MISSING_FIELD`。
  未知名称、非字符串或镜头角度越界返回 `LUMICE_ERR_INVALID_VALUE`。
- `ComputeAnnotationAnchors`、`ProjectDirection` 和 `UnprojectPixel` 对未知镜头或可见范围均返回
  `LUMICE_ERR_INVALID_VALUE`。宽或高非正且其他参数有效时，标注成功返回空结果，仍须释放。
  正反投影和帧内分析视图要求宽高均为正。

新增镜头时在 `lumice_base.h` 追加编号，在 `lumice_render.h` 声明同值别名。
`src/util/lens_types.hpp` 一行指定 C++ 名称、JSON 名称和焦距公式族，供两套枚举、读写和校验共用。
编译检查编号连续性、名称唯一性、渲染别名、投影常量及菜单排列。投影实现、FOV 上限和界面策略需单独审查。
`SceneRoundTrip` 和 `JsonImportContractChain` 用独立的编号、字符串和角度预期检查映射。

#### 场景设置：`LUMICE_SceneSet*`

```c
LUMICE_ErrorCode LUMICE_SceneSetLightGeometry(LUMICE_Scene*, const LUMICE_LightGeometry*);
LUMICE_ErrorCode LUMICE_SceneGetLightGeometry(const LUMICE_Scene*, LUMICE_LightGeometry* out);
LUMICE_ErrorCode LUMICE_SceneSetSpectrumPreset(LUMICE_Scene*, const char* illuminant);
LUMICE_ErrorCode LUMICE_SceneSetLightSource(LUMICE_Scene*, float sun_altitude, float sun_azimuth,
                                            float sun_diameter, const char* spectrum);
LUMICE_ErrorCode LUMICE_SceneSetCustomSpectrum(LUMICE_Scene*, const LUMICE_SpectrumEntry*, int count);
LUMICE_ErrorCode LUMICE_SceneSetSimParams(LUMICE_Scene*, int infinite, LUMICE_RayCount ray_num,
                                          int max_hits, int geom_clock);
LUMICE_ErrorCode LUMICE_SceneSetRayAllocation(LUMICE_Scene*, int mode);
LUMICE_ErrorCode LUMICE_SceneSetColorMode(LUMICE_Scene*, int raypath_color_mode);
```

上述设置后写覆盖先写。下文的 `LUMICE_SceneSetExclusiveColors` 要在添加散射层之后调用。`scene` 为 `NULL` 返回 `LUMICE_ERR_NULL_ARG`，值非法返回 `LUMICE_ERR_INVALID_CONFIG` / `LUMICE_ERR_INVALID_VALUE`。

`LUMICE_SceneSetRayAllocation`（v4.38）设置 `scene.ray_allocation`——`doc/configuration.md` 里的逐晶体光线分配模式。`mode` 取 `LUMICE_RAY_ALLOCATION_PROPORTIONAL`（0，落盘字符串 `"proportional"`：每个晶体按人口占比分到光线）或 `LUMICE_RAY_ALLOCATION_ADAPTIVE`（1，`"adaptive"`：按各晶体实测的逐光线能量方差分配——期望画面不变，噪声在晶体之间更均匀）。它有意不做成位置参数的 `LUMICE_SceneSetSimParams` 的一个参数。从不调用它的句柄不写这个键，commit 时由 core 默认值决定；`LUMICE_SceneFromJson` / `ToJson` 仍逐字保留文档自己的拼写。

**光源几何与光谱（v5.00）正交**：`LUMICE_LightGeometry.type` 取 `LUMICE_LIGHT_SUN = 0`
或 `LUMICE_LIGHT_LAMP = 1`。带标签联合 `u` 的 `sun` 是 `LUMICE_SunGeometry`
（altitude/azimuth/diameter）；`lamp` 是 `LUMICE_LampGeometry`
（altitude/azimuth/distance/radius、`LUMICE_LampBeam beam`、`LUMICE_SpatialMedium medium`）。
角度用度、长度使用同一单位。Beam 字段为 enabled/half_angle/tilt/azimuth；Medium 字段为
range/has_z_min/z_min/has_z_max/z_max/extinction。可选标志只能取 0/1；禁用字段不读，getter 清零，
不使用 NaN 哨兵。须有 `distance > radius >= 0`、`range/extinction >= 0`、有效高度上下界有序。
有效 beam 的 half_angle 严格在 (0,180)、tilt 在 [0,180]，lamp altitude 在 [-90,90]；有效物理字段均须有限。

```c
LUMICE_LightGeometry geometry = {0};
geometry.type = LUMICE_LIGHT_LAMP;
geometry.u.lamp.distance = 20.0f; /* 全向点灯、无界透明介质 */
LUMICE_SceneSetLightGeometry(scene, &geometry);
LUMICE_SceneSetSpectrumPreset(scene, "D65");
```

`SetLightGeometry` 不改光谱；`SetSpectrumPreset` / `SetCustomSpectrum` 不改几何，与几何设置的调用
顺序无关，重复写入幂等。显式设置预设会替换离散光谱；未知预设返回 `INVALID_VALUE` 且不修改场景，
NULL 返回 `NULL_ARG`。`GetLightGeometry` 对 JSON 载入与逐项构造场景都返回规范几何。
Lamp 的跨场景限制在 commit 校验：拒绝 direction 过滤器/染色谓词及不支持的取向，当前仅 CPU 单散射。

旧 Sun setter 保持兼容。光源与光谱存在交互，且设计上与调用顺序无关：离散光谱（`SetCustomSpectrum` 且 `count > 0`）优先于 `spectrum` 字符串，因此 `SetLightSource` **不会**覆盖已设置的离散光谱，两种调用顺序收敛到同一结果。`SetCustomSpectrum` 传 `count == 0` 清除离散光谱，回退到字符串（默认 `"D65"`）。

`SetSimParams` 接收 `infinite`（1 = 无限跑，0 = 跑满 `ray_num` 条光线后停）、`max_hits`，以及 `geom_clock`（几何重采样时钟 K；0 = 交由 core 推导默认值）。

#### 序列化：`LUMICE_SceneToJson` / `SceneFromJson` / `SceneFromJsonFile`

```c
LUMICE_ErrorCode LUMICE_SceneToJson(const LUMICE_Scene* scene, char* out_buf, size_t buf_size,
                                    size_t* out_len);
LUMICE_ErrorCode LUMICE_SceneFromJson(const char* json_str, LUMICE_Scene** out_scene);
LUMICE_ErrorCode LUMICE_SceneFromJsonFile(const char* filename, LUMICE_Scene** out_scene);
```

这是 JSON 编写侧，且完全不碰 `LUMICE_Server`：解析只产出句柄，仅此而已。往返无损——`SceneFromJson(SceneToJson(scene))` 与原场景语义等价。文档格式与 CLI 读取的格式相同，见 [配置文档](../configuration_zh.md)。

`SceneToJson` 使用 snprintf 风格的调用方缓冲区，不跨 ABI 分配内存：

- 传 `out_buf == NULL`（或 `buf_size == 0`）只查询长度、不写入。
- 缓冲区不足时输出被截断，但**始终**以 NUL 结尾。
- `out_len` 非 `NULL` 时总是写入完整（未截断）长度，因此 `*out_len >= buf_size` 即表示发生了截断。惯用两段式：先查询、按 `*out_len + 1` 分配、再调一次。
- `scene` 为 `NULL` 返回 `LUMICE_ERR_NULL_ARG`；场景无法序列化（例如某个 `Set*` 收到了非法 UTF-8 字符串）返回 `LUMICE_ERR_INVALID_CONFIG`。

`SceneFromJson` / `SceneFromJsonFile` 成功时向 `*out_scene` 写入一个全新句柄——所有权归调用方，最终必须 `SceneDestroy`。**任何失败路径上 `*out_scene` 都被置为 `NULL` 且不泄漏句柄**，因此调用方绝不会去销毁一个并未产出的句柄。

**返回值**：
- `LUMICE_OK`: 成功，`*out_scene` 持有新句柄
- `LUMICE_ERR_NULL_ARG`: `json_str` / `filename` 或 `out_scene` 为 `NULL`
- `LUMICE_ERR_INVALID_JSON`: 语法错误
- `LUMICE_ERR_MISSING_FIELD`: 缺少必需字段
- `LUMICE_ERR_INVALID_VALUE` / `LUMICE_ERR_INVALID_CONFIG`: 枚举或取值非法，或超出某个 `LUMICE_MAX_CONFIG_*` 软上限
- `LUMICE_ERR_FILE_NOT_FOUND`（仅 `SceneFromJsonFile`）: 文件无法打开

#### LUMICE_CommitScene

把场景提交给 server。这是本 API **唯一**的提交入口。

```c
LUMICE_ErrorCode LUMICE_CommitScene(LUMICE_Server* server, const LUMICE_Scene* scene,
                                    int* out_reused);
```

**参数**：
- `server`: 服务器句柄
- `scene`: 场景句柄。以 `const` 读取，**既不被消费也不被销毁**。server 不保留对它的引用，所有权仍在调用方手上，同一句柄可以反复提交（用 `Add*`/`Set*` 改一改再提交一次）。
- `out_reused`: 可选（可为 `NULL`）。非 `NULL` 时：本次提交复用了既有 consumer/renderer（渲染器布局未变）写 `1`，重建了写 `0`。

**返回值**：
- `LUMICE_OK`: 成功——server 立即停止当前任务并开始新任务
- `LUMICE_ERR_NULL_ARG`: `server` 或 `scene` 为 `NULL`
- `LUMICE_ERR_INVALID_CONFIG` / `LUMICE_ERR_MISSING_FIELD` / `LUMICE_ERR_INVALID_VALUE` / `LUMICE_ERR_INVALID_JSON`: core 拒绝了该配置
- `LUMICE_ERR_SERVER`: server 侧失败

任何错误路径上 `*out_reused` 都保持不变。注意这里不做整场景重校验：每个 `Add*`/`Set*` 都已校验过自己的输入，这里还能暴露的是 core 的跨字段 / 语义拒绝（例如 `max_hits` 越界）。

#### LUMICE_SceneSetExclusiveColors（v5.04，`lumice_scene.h`）

```c
LUMICE_ErrorCode LUMICE_SceneSetExclusiveColors(LUMICE_Scene* scene, const char* colors_json,
                                                const unsigned* populations, int count);
```

先添加全部散射层。`colors_json` 是以 NUL 结尾的[示例](../../examples/colors_exclusive.json)中
`raypath_color` **对象**，不是整份场景；须有 `"assignment":"exclusive"` 和 `classes` 数组。
`count` 为全部条目数，`populations` 按层、层内按条目顺序每项传一个 ID，包括未启用条目。
0 表示取消命名，非零 ID 必须唯一。长度正确但顺序错会绑定到错误条目，接口无法代为识别。

成功返回 `LUMICE_OK`，深拷贝并整体替换着色块（含旧格式类）和条目 ID。场景、JSON 或非空数组的
指针为空返回 `LUMICE_ERR_NULL_ARG`；JSON、格式或条目数错误返回 `LUMICE_ERR_INVALID_CONFIG`，不替换。
提交场景时再检查引用、创建序号和[容量限制](../gui/colors-design.md)。旧格式用 `LUMICE_SceneAddColorClass`
追加类，允许重复计色；互斥场景调用它返回 `LUMICE_ERR_INVALID_CONFIG`。要切回旧格式须另建或加载旧场景；
`LUMICE_SceneSetColorMode` 只改合成方式，清空互斥 `classes` 则保留全部自然色。

每条放行光线只归一处：先自定义规则，再整组 population，最后自然光。同级先淘汰严格超集，再由
后创建者打破剩余平局。修改绑定、条件、组合或创建序号后须重新 `LUMICE_CommitScene`。

#### LUMICE_SetRaypathColors 与 LUMICE_SetNaturalVisible（后者自 v5.04，`lumice_engine.h`）

```c
LUMICE_ErrorCode LUMICE_SetRaypathColors(LUMICE_Server* server,
                                         const LUMICE_ColorClassDisplay* classes,
                                         int class_count, const int* z_order, int mode);
LUMICE_ErrorCode LUMICE_SetNaturalVisible(LUMICE_Server* server, int visible);
```

- `classes[i]` 的 RGB、显隐、Solo 按**提交时的槽位**寻址，不按绘制顺序或创建序号。`class_count`
  必须与已提交的类数一致，不计自然层。`z_order` 为 `NULL` 时不变，否则须是 `[0,class_count)` 的排列，
  `z_order[i]` 指定槽位 i 的绘制名次，0 在最上。`mode` 取 `LUMICE_COLOR_MODE_PAINTER`（默认）、
  `_DOMINANT` 或 `_ADDITIVE`。计数不匹配或排列非法返回 `LUMICE_ERR_INVALID_CONFIG`，模式越界返回
  `LUMICE_ERR_INVALID_VALUE`，计数为负或正数配空数组指针返回 `LUMICE_ERR_NULL_ARG`。
- `LUMICE_SetNaturalVisible` 的 `visible` 为 0 时隐藏自然层，非零时显示（有 Solo 时仍隐藏）；
  非互斥场景返回 `LUMICE_ERR_INVALID_CONFIG`。
- 两者 `server` 为空均返回 `LUMICE_ERR_NULL_ARG`。成功返回 `LUMICE_OK`，下次取新帧才见变化；
  不改变已持有的帧、场景句柄、归属、累积或 epoch。不要与 `LUMICE_CommitScene` 并发调用。

### 结果获取

结果从**结果帧**（result frame）读取——一份不可变的仿真快照，调用方持有它的一份生命周期。
取帧、读所需视图、释放：

```c
LUMICE_ResultFrame* frame = NULL;
if (LUMICE_AcquireResultFrame(server, &frame) == LUMICE_OK) {
    LUMICE_RenderResult renders[LUMICE_MAX_RENDER_RESULTS + 1];
    LUMICE_FrameGetRender(frame, renders, LUMICE_MAX_RENDER_RESULTS);
    // ... 使用 renders[i].img_buffer ...
    LUMICE_ReleaseResultFrame(frame);
}
```

**为什么是帧、而不是 server 上的 getter**：读取返回的缓冲区是库内存的视图。在旧的
server-taking getter 下，这块内存只在**下一次** getter 调用之前有效，于是一个读者的读取会
让另一个读者仍在使用的像素失效——那是 use-after-free，而不只是读到陈旧数据。帧给读者一份
真实的生命周期份额，像素一直有效到**该读者**释放**自己那一帧**为止。

模型本身还免费带来两条性质：
- **同世代由构造保证**：同一帧上的任意两次读取描述的是同一次快照，不再需要一个合并的
  「xyz + composite」入口去凑同世代。
- **帧之间互相独立**：取第二帧不影响第一帧，调用方想持有多少帧都可以——跨 server 销毁也成立。

数组读取函数的 `max_count` 是 `out` 的实际容量。**仅在数组有余位时**才在有效结果后写入全零哨兵；
遇到哨兵或到达容量就停止。要保证有哨兵，分配和传入的容量都须比最大行数多一。Stats 只写一个值。
帧或 `out` 为 `NULL` 时返回 `LUMICE_ERR_NULL_ARG`。

#### LUMICE_AcquireResultFrame

```c
LUMICE_ErrorCode LUMICE_AcquireResultFrame(LUMICE_Server* server, LUMICE_ResultFrame** out_frame);
```

物化一次待处理的快照（与它替代的 getter 一致），然后向 `*out_frame` 写入一个新的帧句柄。
调用方拥有该句柄，**必须**最终传给 `LUMICE_ReleaseResultFrame`。

**返回值**：
- `LUMICE_OK`: 成功。`*out_frame` 永不为 `NULL`——即便在首次快照之前，此时帧只是读作
  「无结果」（每个 `LUMICE_FrameGet*` 写出各自的哨兵 / 全零结构体）
- `LUMICE_ERR_NULL_ARG`: `server` 或 `out_frame` 为 `NULL`

#### LUMICE_ReleaseResultFrame

```c
void LUMICE_ReleaseResultFrame(LUMICE_ResultFrame* frame);
```

NULL-safe no-op（与 `LUMICE_DestroyServer` 同契约）。每个句柄必须恰好释放一次；重复释放同一
句柄是未定义行为——这与 `LUMICE_DestroyServer` 以及本 API 中其他所有句柄一致，因此**刻意不设**
double-free 哨兵。同一帧句柄仍有线程在调用 `FrameGet*`，或仍在使用从它借出的指针时，不得释放
该句柄；等待这些操作全部结束后再释放一次。各次独立 acquire 得到的帧句柄不共享这层 wrapper
生命周期，可以彼此并发地读取或释放。

**忘记释放的失效模式**：只泄漏那一帧，仅此而已。它不会破坏内存、也不会影响任何其他读者，
因为帧是不可变的、且各自独立引用计数；而泄漏正是 ASan/LSan/valgrind 本来就会报的东西。
释放之后，从该帧读出的每个指针都是悬垂的——需要保留的内容请先拷贝。

#### LUMICE_FrameGetRender

mono / 全光谱 sRGB uint8 图像。

```c
LUMICE_ErrorCode LUMICE_FrameGetRender(const LUMICE_ResultFrame* frame, LUMICE_RenderResult* out, int max_count);
```

**哨兵**：末尾条目的 `img_buffer == NULL`。该路径上 `composite_p99_y` 保持为 0，应忽略。
`max_count` 推荐使用 `LUMICE_MAX_RENDER_RESULTS`。

#### LUMICE_FrameGetComposite

per-raypath 合成 sRGB 图像，每个染色 renderer 一张。

```c
LUMICE_ErrorCode LUMICE_FrameGetComposite(const LUMICE_ResultFrame* frame, LUMICE_RenderResult* out, int max_count);
```

**哨兵**：末尾条目的 `img_buffer == NULL`；未配置 `raypath_color` 时结果为空（`out[0]` 即哨兵），
mono 路径不受影响。互斥模式即使 `classes: []`，在曝光锚有效且支持合成的渲染器上仍返回合成图。
Print 和 B-R 渲染器不出合成图，但保留原始平面。`composite_p99_y` 报告参与显示的 Y（含可见自然层），
仅旧格式相对曝光用它定标；互斥模式使用全光谱标尺。

#### LUMICE_FrameGetRawXyz

原始 XYZ 浮点数据与强度标量。

```c
LUMICE_ErrorCode LUMICE_FrameGetRawXyz(const LUMICE_ResultFrame* frame, LUMICE_RawXyzResult* out, int max_count);
```

**哨兵**：末尾条目的 `xyz_buffer == NULL`。

#### LUMICE_FrameGetColorAssignment (v5.04, `lumice_engine.h`)

```c
typedef struct LUMICE_ColorAssignment_ {
    const float* natural_xyz[3];
    int class_count;
    const float* class_y[16];
    unsigned created[16];
    unsigned defeated[16];
} LUMICE_ColorAssignment;
LUMICE_ErrorCode LUMICE_FrameGetColorAssignment(const LUMICE_ResultFrame* frame,
                                                LUMICE_ColorAssignment* out, int max_count);
```

成功返回 `LUMICE_OK`，向 `out` 写最多 `max_count` 行，顺序同 `LUMICE_FrameGetRawXyz`。
尺寸和 `has_valid_data` 取同帧对应的原始行。所有平面指针均借自该帧，指向只读的 W×H 曝光前 float 数组，
**仅在调用 `LUMICE_ReleaseResultFrame(frame)` 之前有效**。`natural_xyz[0..2]` 是未染色的 X、Y、Z。
对 `0 <= i < class_count <= 16`，`class_y[i]` 是提交槽位 i 的归属 Y，`created[i]` 是创建序号。
`defeated[i]` 的位 j 表示该渲染器累积中至少有一次实际投影命中在消解严格包含后仍平局，且 i 击败 j；
不是次数或理论交集。隐藏不改变这些值。

旧格式或没有快照时为零行。哨兵为 `natural_xyz[0] == NULL`，**仅在有余位时写**；`class_count == 0`
是合法的全自然色行。`frame` 或 `out` 为空返回 `LUMICE_ERR_NULL_ARG`，负容量返回 `LUMICE_ERR_INVALID_VALUE`。

#### LUMICE_FrameGetStats

仿真统计——单个值，因此没有 `max_count`。

```c
LUMICE_ErrorCode LUMICE_FrameGetStats(const LUMICE_ResultFrame* frame, LUMICE_StatsResult* out);
```

帧不携带统计数据时（例如取自首次快照之前）写出全零结构体。

### 状态与控制

#### LUMICE_QueryServerState

查询服务器状态。

```c
LUMICE_ErrorCode LUMICE_QueryServerState(LUMICE_Server* server, LUMICE_ServerState* out);
```

**参数**：
- `server`: 服务器句柄指针
- `out`: 输出状态指针

**返回值**：
- `LUMICE_OK`: 成功，状态写入 `*out`
- `LUMICE_ERR_NULL_ARG`: `server` 或 `out` 为 `NULL`

#### LUMICE_GetSimLifecycle

读取权威的三态生命周期、当前 epoch 与 session 类型；`LUMICE_QueryServerState` 只是它的二态投影。

```c
typedef enum LUMICE_SimLifecycle_ {
  LUMICE_LIFECYCLE_IDLE = 0,
  LUMICE_LIFECYCLE_RUNNING,
  LUMICE_LIFECYCLE_COMPLETED,
} LUMICE_SimLifecycle;

typedef enum LUMICE_SessionKind_ {
  LUMICE_SESSION_RENDER = 0,
  LUMICE_SESSION_ANALYSIS = 1,
} LUMICE_SessionKind;

typedef struct LUMICE_SimLifecycleResult_ {
  int lifecycle;
  unsigned long long epoch;
  int session_kind;
} LUMICE_SimLifecycleResult;

LUMICE_ErrorCode LUMICE_GetSimLifecycle(LUMICE_Server* server, LUMICE_SimLifecycleResult* out);
```

- `COMPLETED` 表示有限 run 的生产侧已自然完成；需要终值统计时仍须等待下面的 drain 相等判据
- 每次 `LUMICE_CommitScene`、`LUMICE_StartRaypathAnalysis` 或 `LUMICE_ContinueRender` 成功启动 run，
  `epoch` 都递增
- `session_kind` 只由 render commit 或 analysis start 改写；完成与 Stop 均保留它，因此停止后的
  analysis 仍读作 `ANALYSIS`，直到下一次 render commit
- 三个字段分别保持当前，但不构成彼此的单次原子快照

#### LUMICE_GetDrainStatus

读取消费端排空状态：当前世代的数据是否已被完全消费，即累计统计量是否已是终值。

```c
typedef struct LUMICE_DrainResult_ {
  unsigned long long drained_epoch;
  unsigned long long current_epoch;
} LUMICE_DrainResult;

LUMICE_ErrorCode LUMICE_GetDrainStatus(LUMICE_Server* server, LUMICE_DrainResult* out);
```

**参数**：
- `server`: 服务器句柄指针
- `out`: 输出 `{drained_epoch, current_epoch}` 的指针

**返回值**：
- `LUMICE_OK`: 成功
- `LUMICE_ERR_NULL_ARG`: `server` 或 `out` 为 `NULL`

**契约**：当且仅当 `drained_epoch == current_epoch` 时，当前世代已完全排空。
`current_epoch` 与 `LUMICE_GetSimLifecycle()` 报告的是同一个值，在本调用中一并采样，
调用方无需再发一次请求去比较。

**为什么等 `LUMICE_SERVER_IDLE` 不够**：`LUMICE_QueryServerState` /
`LUMICE_GetSimLifecycle` 的判据**全部在生产侧**——没有 simulator 在忙、没有待处理场景、
场景生成已结束，没有一条询问消费线程是否已把队列排空。统计量
（`LUMICE_FrameGetStats` → `crystal_num` / `orientation_num` / `sim_ray_num`）是快照时刻
冻结的累加值，因此在服务器首次报告 IDLE 的瞬间读取，可能拿到**部分总和**——实测
`orientation_num` 为 19616、期望 20000，恰好差整数个派发单位。任何需要终值的读者都必须
轮询本调用，而不是那个状态枚举。

**开销**：O(1) 原子读，与 `LUMICE_GetSimRayCount` 同一档——无快照、无渲染、无锁，
可以每轮轮询都调用。

**边界情况**：
- 无限运行（`ray_num` 无上限）永远不会排空，与其生命周期永远不会到达 `COMPLETED` 同形。
- `LUMICE_StopServer()` **不会**发布排空信号。停止会丢弃仍在排队的数据，因此"已停止"
  与"已排空"保持可区分，而不是被当作一次干净的完成上报。
- `drained_epoch` 单调且从不重置。新一次提交或 `LUMICE_ContinueRender` 会让
  `current_epoch` 越过它，相等判据自身就会读作“尚未排空”。

**典型用法**：

```c
LUMICE_DrainResult drain;
for (;;) {
    if (LUMICE_GetDrainStatus(server, &drain) != LUMICE_OK) { /* 错误处理 */ }
    if (drain.drained_epoch == drain.current_epoch) {
        break;  // 统计量已是终值，可以安全获取 result frame 并读取
    }
    sleep_ms(10);
}
```

#### LUMICE_StopServer

停止服务器。

```c
void LUMICE_StopServer(LUMICE_Server* server);
```

**参数**：
- `server`: 服务器句柄指针，可以为 `NULL`（安全）

**注意**：
- 停止后可以继续提交新配置
- 停止不会释放服务器资源，需要调用 `LUMICE_DestroyServer()` 释放
- 停止后的 render 保留累积结果，可由 `LUMICE_ContinueRender()` 继续追加

#### LUMICE_ContinueRender

不重置累积结果，为最近一次 render 追加新光线（v4.44）。

```c
LUMICE_ErrorCode LUMICE_ContinueRender(LUMICE_Server* server, int infinite,
                                       LUMICE_RayCount additional_ray_num);
```

- 只适用于已经提交过 render、且当前没有 run 正在执行的 render session；analysis session 必须先
  重新提交 render
- `additional_ray_num` 是跨波长的**增量**而非新总量；`infinite != 0` 时忽略该值并运行到 Stop
- 成功后保留此前图像、统计、`emitted_energy` 与曝光锚点，同时启动新 epoch；有限追加完成后仍须
  按 `LUMICE_GetDrainStatus` 等待终值
- 无可继续的 render、run 正在执行或完成批次未能在内部时限内排空时返回
  `LUMICE_ERR_SERVER`，且拒绝路径不改变现有状态

## 使用示例

### 基础示例

```c
#include "lumice_engine.h"
#include <stdio.h>

int main() {
    // 1. 创建服务器
    LUMICE_Server* server = LUMICE_CreateServer();
    if (!server) {
        fprintf(stderr, "Failed to create server\n");
        return 1;
    }

    // 2. 把配置文件解析成场景句柄，提交，然后释放句柄。
    //    （server 不保留对 scene 的引用，所以 commit 一返回就可以销毁它。）
    LUMICE_Scene* scene = NULL;
    if (LUMICE_SceneFromJsonFile("config.json", &scene) != LUMICE_OK) {
        LUMICE_DestroyServer(server);
        return 1;
    }
    LUMICE_ErrorCode commit_err = LUMICE_CommitScene(server, scene, NULL);
    LUMICE_SceneDestroy(scene);
    if (commit_err != LUMICE_OK) {
        LUMICE_DestroyServer(server);
        return 1;
    }

    // 4. 轮询结果
    while (1) {
        usleep(1000000);  // 1 second

        LUMICE_DrainResult drain;
        if (LUMICE_GetDrainStatus(server, &drain) != LUMICE_OK) {
            break;  // 生产代码应处理错误
        }
        int done = drain.drained_epoch == drain.current_epoch;

        // 在 drain 采样之后取帧，保证 done 这一轮读到的是终值；
        // 下面的渲染结果与统计读自同一次快照
        LUMICE_ResultFrame* frame = NULL;
        if (LUMICE_AcquireResultFrame(server, &frame) == LUMICE_OK) {
            LUMICE_RenderResult renders[LUMICE_MAX_RENDER_RESULTS + 1];
            if (LUMICE_FrameGetRender(frame, renders, LUMICE_MAX_RENDER_RESULTS) == LUMICE_OK) {
                for (int i = 0; renders[i].img_buffer != NULL; i++) {
                    printf("Render[%02d]: %dx%d\n",
                           renders[i].renderer_id, renders[i].img_width, renders[i].img_height);
                }
            }

            LUMICE_StatsResult stats;
            if (LUMICE_FrameGetStats(frame, &stats) == LUMICE_OK) {
                printf("Stats: rays=%llu, crystals=%llu, orientations=%llu\n",
                       stats.sim_ray_num, stats.crystal_num, stats.orientation_num);
            }

            LUMICE_ReleaseResultFrame(frame);
        }

        if (done) {
            break;
        }
    }

    // 5. 销毁服务器
    LUMICE_DestroyServer(server);
    return 0;
}
```

### 完整示例（包含错误处理）

```c
#include "lumice_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <config.json>\n", argv[0]);
        return 1;
    }

    // 1. 创建服务器
    LUMICE_Server* server = LUMICE_CreateServer();
    if (!server) {
        fprintf(stderr, "Error: Failed to create server\n");
        return 1;
    }

    // 2. 设置日志级别（可选，默认 INFO）
    LUMICE_SetLogLevel(server, LUMICE_LOG_INFO);

    // 3. 加载配置：文件 -> 场景句柄 -> 提交 -> 释放句柄
    LUMICE_Scene* scene = NULL;
    LUMICE_ErrorCode err = LUMICE_SceneFromJsonFile(argv[1], &scene);
    if (err != LUMICE_OK) {
        fprintf(stderr, "Error: Failed to parse config (error code: %d)\n", err);
        LUMICE_DestroyServer(server);
        return 1;
    }
    err = LUMICE_CommitScene(server, scene, NULL);
    LUMICE_SceneDestroy(scene);   // 无论提交成功与否，句柄都归我们释放
    if (err != LUMICE_OK) {
        fprintf(stderr, "Error: Failed to commit config (error code: %d)\n", err);
        LUMICE_DestroyServer(server);
        return 1;
    }

    // 4. 轮询结果
    while (1) {
        usleep(1000000);

        LUMICE_DrainResult drain;
        if (LUMICE_GetDrainStatus(server, &drain) != LUMICE_OK) {
            fprintf(stderr, "Error: Failed to query drain status\n");
            break;
        }
        int done = drain.drained_epoch == drain.current_epoch;

        // 每次轮询在 drain 采样后取一帧，因此 done 这一轮是终值；
        // 在帧释放之前图像一直有效，无论其间别的线程读了什么。
        LUMICE_ResultFrame* frame = NULL;
        if (LUMICE_AcquireResultFrame(server, &frame) == LUMICE_OK) {
            LUMICE_RenderResult renders[LUMICE_MAX_RENDER_RESULTS + 1];
            if (LUMICE_FrameGetRender(frame, renders, LUMICE_MAX_RENDER_RESULTS) == LUMICE_OK) {
                for (int i = 0; renders[i].img_buffer != NULL; i++) {
                    printf("Render[%02d]: %dx%d, buffer=%p\n",
                           renders[i].renderer_id, renders[i].img_width, renders[i].img_height,
                           (const void*)renders[i].img_buffer);

                    // 保存图像（示例）
                    char filename[256];
                    snprintf(filename, sizeof(filename), "output_%d_%dx%d.raw",
                             renders[i].renderer_id, renders[i].img_width, renders[i].img_height);
                    FILE* img_file = fopen(filename, "wb");
                    if (img_file) {
                        size_t img_size = (size_t)renders[i].img_width * renders[i].img_height * 3;
                        fwrite(renders[i].img_buffer, 1, img_size, img_file);
                        fclose(img_file);
                    }
                }
            }

            LUMICE_StatsResult stats;
            if (LUMICE_FrameGetStats(frame, &stats) == LUMICE_OK) {
                printf("Stats: rays=%llu, segments=%llu, crystals=%llu, orientations=%llu\n",
                       stats.sim_ray_num, stats.ray_seg_num, stats.crystal_num, stats.orientation_num);
            }

            LUMICE_ReleaseResultFrame(frame);
        }

        if (done) {
            break;
        }
    }

    // 5. 清理
    LUMICE_DestroyServer(server);
    return 0;
}
```

## 错误处理

### LUMICE_ErrorCode 错误码

所有配置/查询/结果获取 API 返回 `LUMICE_ErrorCode`。最佳实践：

```c
LUMICE_Scene* scene = NULL;
LUMICE_ErrorCode err = LUMICE_SceneFromJsonFile("config.json", &scene);
if (err != LUMICE_OK) {
    switch (err) {
        case LUMICE_ERR_NULL_ARG:
            fprintf(stderr, "Null argument\n");
            break;
        case LUMICE_ERR_FILE_NOT_FOUND:
            fprintf(stderr, "Config file not found\n");
            break;
        case LUMICE_ERR_INVALID_JSON:
            fprintf(stderr, "Invalid JSON format\n");
            break;
        default:
            fprintf(stderr, "Error code: %d\n", err);
            break;
    }
}
```

### 错误处理最佳实践

1. **检查错误码**：所有返回 `LUMICE_ErrorCode` 的函数都应检查返回值
2. **检查创建结果**：`LUMICE_CreateServer()` 返回 `NULL` 表示失败
3. **资源清理**：确保在所有退出路径上调用 `LUMICE_DestroyServer()`

## 线程安全性

### Server 调用与帧读取有不同的生命周期

只读 server 轮询（`LUMICE_QueryServerState`、`LUMICE_GetSimLifecycle`、
`LUMICE_GetDrainStatus`、`LUMICE_GetSimRayCount`）与 `LUMICE_AcquireResultFrame` 可以在
server 句柄存活期间由多个线程调用。这些调用可以彼此并发，也可以与下文串行化的 run 启动/停止
操作并发；内部同步会在调用期间保护 server 状态，但**不会**延长 `LUMICE_Server*` wrapper 的
生命周期。

因此，`LUMICE_DestroyServer` 是单独的销毁屏障。调用前，owner 必须停止接受所有使用该 server
句柄的新调用，并通过 join 或外部同步等待全部在途调用返回。`DestroyServer` 不得与轮询、取帧、
修改或任何其他解引用同一 server 句柄的调用重叠；返回后任何 server 调用都不再合法。

每次成功的 `LUMICE_AcquireResultFrame` 都返回一个独立句柄，持有不可变发布帧的一份引用。已取得
的帧可以比 server 活得更久，彼此互不干扰。任意数量的线程都可以在同一存活帧上调用
`LUMICE_FrameGet*`，读侧无需加锁。`FrameGet*` 返回的指针（`img_buffer`、`xyz_buffer`、`class_y[i]`、`natural_xyz[k]`）仍然是
该帧内部的借用，因此同一帧句柄上的全部 `FrameGet*` 调用与借出指针使用结束前，不得调用
`LUMICE_ReleaseResultFrame`。每个句柄只释放一次；各次独立 acquire 得到的句柄可以彼此并发地
读取或释放。

`LUMICE_FrameGetStats` 不属于指针借用族：它拷贝的是一个不含指针的**纯值**结构体，所以调用
返回后不会留下悬垂指针。它使用相同的取帧/释放包络，只是因为所有结果读取都来自帧。

### 需要串行化的 API

以下边界需要调用方串行化；这不表示存活 server 上已有文档说明的只读调用与每个非销毁 owner
操作之间都要相互排斥：
- `LUMICE_CreateServer()` / `LUMICE_CreateServerEx()`：首次创建时会注册进程级全局 logger sink，
  不保证并发创建安全。
- `LUMICE_CommitScene()` / `LUMICE_StartRaypathAnalysis()` / `LUMICE_ContinueRender()` /
  `LUMICE_StopServer()`：由一个 owner 线程串行执行 run 启动与停止操作。
- `LUMICE_DestroyServer()`：执行上文完整的 server 句柄销毁屏障。
- 对同一个 `LUMICE_Scene*` 句柄的修改（`LUMICE_SceneAdd*` / `LUMICE_SceneSet*` /
  `LUMICE_SceneDestroy`）：句柄内部没有加锁。不同句柄互相独立，两个线程各建各的场景是安全的。

### 多线程使用建议

1. **单服务器多线程**：指定一个 owner 线程串行执行 `LUMICE_CommitScene()` /
   `LUMICE_StartRaypathAnalysis()` / `LUMICE_ContinueRender()` / `LUMICE_StopServer()`。
   server 仍存活时，读线程可以并发轮询和取帧。销毁时先阻止新的 server 调用，并 join 或以其他
   方式等待全部在途 server 调用结束，再调用 `LUMICE_DestroyServer()`。
2. **跨销毁持有帧**：已经取得的帧可在 server 销毁后继续由读线程持有。释放某个帧句柄前，先
   等待该句柄的全部使用者结束；句柄仍被持有时，并发 `FrameGet*` 读取无需互斥锁。
3. **多服务器**：每个线程使用独立的服务器实例。

## 与其他语言集成

### Python集成（使用ctypes）

```python
import ctypes
import json

# 加载库
lib = ctypes.CDLL('./liblumice.so')  # Linux
# lib = ctypes.CDLL('./liblumice.dylib')  # macOS

# 定义类型
class LUMICE_RenderResult(ctypes.Structure):
    _fields_ = [
        ('renderer_id', ctypes.c_int),
        ('img_width', ctypes.c_int),
        ('img_height', ctypes.c_int),
        ('img_buffer', ctypes.POINTER(ctypes.c_ubyte)),
    ]

class LUMICE_StatsResult(ctypes.Structure):
    _fields_ = [
        ('ray_seg_num', ctypes.c_ulonglong),
        ('sim_ray_num', ctypes.c_ulonglong),
        ('crystal_num', ctypes.c_ulonglong),
        ('orientation_num', ctypes.c_ulonglong),
    ]

class LUMICE_DrainResult(ctypes.Structure):
    _fields_ = [
        ('drained_epoch', ctypes.c_ulonglong),
        ('current_epoch', ctypes.c_ulonglong),
    ]

LUMICE_MAX_RENDER_RESULTS = 16
LUMICE_MAX_STATS_RESULTS = 1

# 定义函数签名
lib.LUMICE_CreateServer.restype = ctypes.c_void_p
lib.LUMICE_DestroyServer.argtypes = [ctypes.c_void_p]
lib.LUMICE_SceneFromJsonFile.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_void_p)]
lib.LUMICE_SceneFromJsonFile.restype = ctypes.c_int
lib.LUMICE_CommitScene.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(ctypes.c_int)]
lib.LUMICE_CommitScene.restype = ctypes.c_int
lib.LUMICE_SceneDestroy.argtypes = [ctypes.c_void_p]
lib.LUMICE_SceneDestroy.restype = None
# 帧句柄是不透明的，绑定就只有 c_void_p——没有结构体布局需要镜像。
lib.LUMICE_AcquireResultFrame.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)]
lib.LUMICE_AcquireResultFrame.restype = ctypes.c_int
lib.LUMICE_ReleaseResultFrame.argtypes = [ctypes.c_void_p]
lib.LUMICE_ReleaseResultFrame.restype = None
lib.LUMICE_FrameGetRender.argtypes = [ctypes.c_void_p, ctypes.POINTER(LUMICE_RenderResult), ctypes.c_int]
lib.LUMICE_FrameGetRender.restype = ctypes.c_int
lib.LUMICE_FrameGetStats.argtypes = [ctypes.c_void_p, ctypes.POINTER(LUMICE_StatsResult)]
lib.LUMICE_FrameGetStats.restype = ctypes.c_int
lib.LUMICE_GetDrainStatus.argtypes = [ctypes.c_void_p, ctypes.POINTER(LUMICE_DrainResult)]
lib.LUMICE_GetDrainStatus.restype = ctypes.c_int
lib.LUMICE_StopServer.argtypes = [ctypes.c_void_p]

# 使用示例
def simulate(config_file):
    server = lib.LUMICE_CreateServer()
    if not server:
        raise RuntimeError("Failed to create server")

    try:
        scene = ctypes.c_void_p()
        err = lib.LUMICE_SceneFromJsonFile(config_file.encode('utf-8'), ctypes.byref(scene))
        if err != 0:
            raise RuntimeError(f"Failed to parse config (error: {err})")
        try:
            err = lib.LUMICE_CommitScene(server, scene, None)
            if err != 0:
                raise RuntimeError(f"Failed to commit config (error: {err})")
        finally:
            lib.LUMICE_SceneDestroy(scene)

        import time
        while True:
            time.sleep(1)

            drain = LUMICE_DrainResult()
            if lib.LUMICE_GetDrainStatus(server, ctypes.byref(drain)) != 0:
                raise RuntimeError("Failed to query drain status")
            done = drain.drained_epoch == drain.current_epoch

            # 在 drain 采样后取帧，保证 done 这一轮读到终值
            frame = ctypes.c_void_p()
            if lib.LUMICE_AcquireResultFrame(server, ctypes.byref(frame)) == 0:
                try:
                    renders = (LUMICE_RenderResult * (LUMICE_MAX_RENDER_RESULTS + 1))()
                    if lib.LUMICE_FrameGetRender(frame, renders, LUMICE_MAX_RENDER_RESULTS) == 0:
                        for r in renders:
                            if not r.img_buffer:
                                break
                            print(f"Render[{r.renderer_id:02d}]: {r.img_width}x{r.img_height}")
                finally:
                    lib.LUMICE_ReleaseResultFrame(frame)

            if done:
                break
    finally:
        lib.LUMICE_DestroyServer(server)
```

### Rust集成

```rust
use std::ffi::CString;
use std::os::raw::{c_char, c_int, c_uchar, c_ulonglong, c_void};

const LUMICE_MAX_RENDER_RESULTS: usize = 16;
const LUMICE_MAX_STATS_RESULTS: usize = 1;

#[repr(C)]
struct LUMICE_RenderResult {
    renderer_id: c_int,
    img_width: c_int,
    img_height: c_int,
    img_buffer: *const c_uchar,
}

#[repr(C)]
struct LUMICE_StatsResult {
    ray_seg_num: c_ulonglong,
    sim_ray_num: c_ulonglong,
    crystal_num: c_ulonglong,
    orientation_num: c_ulonglong,
}

#[link(name = "lumice")]
extern "C" {
    fn LUMICE_CreateServer() -> *mut c_void;
    fn LUMICE_DestroyServer(server: *mut c_void);
    fn LUMICE_SceneFromJsonFile(filename: *const c_char, out_scene: *mut *mut c_void) -> c_int;
    fn LUMICE_CommitScene(server: *mut c_void, scene: *const c_void, out_reused: *mut c_int) -> c_int;
    fn LUMICE_SceneDestroy(scene: *mut c_void);
    fn LUMICE_AcquireResultFrame(server: *mut c_void, out_frame: *mut *mut c_void) -> c_int;
    fn LUMICE_ReleaseResultFrame(frame: *mut c_void);
    fn LUMICE_FrameGetRender(frame: *const c_void, out: *mut LUMICE_RenderResult, max_count: c_int) -> c_int;
    fn LUMICE_FrameGetStats(frame: *const c_void, out: *mut LUMICE_StatsResult) -> c_int;
    fn LUMICE_QueryServerState(server: *mut c_void, out: *mut c_int) -> c_int;
    fn LUMICE_StopServer(server: *mut c_void);
}
```

## 常见问题

### Q1: 如何从文件读取配置？

**A**: 用 `LUMICE_SceneFromJsonFile()` 把文件解析成场景句柄，再用 `LUMICE_CommitScene()` 提交，最后 `LUMICE_SceneDestroy()` 释放句柄。若文档已在内存里，改用 `LUMICE_SceneFromJson()`，其余相同。解析与提交拆成两步是有意为之：解析完全不碰 server，因此可以在不打断正在跑的仿真的前提下校验或编辑配置。

### Q2: 图像数据格式是什么？

**A**: RGB格式，每个像素3个字节（R, G, B），按行存储。图像大小 = `img_width * img_height * 3` 字节。

### Q3: img_buffer 何时失效？

**A**: 直到你释放它所属的那一帧。`img_buffer` 是 `LUMICE_ResultFrame` 的只读视图，持有帧即保住像素——其他独立帧句柄的动作、以及新的快照，都无法在你持有期间让它失效。同一帧句柄的全部使用者结束后，才能执行它唯一一次 `LUMICE_ReleaseResultFrame()`；需要活得比帧更久的数据请提前 `memcpy`。

### Q4: 服务器可以同时处理多个配置吗？

**A**: 不可以。每次调用 `LUMICE_CommitScene()` 会停止当前任务并开始新任务。如需并行处理，应创建多个服务器实例。（同一个场景句柄可以提交给多个 server——commit 以 `const` 读取它且不保留引用。）

### Q5: 如何判断结果数组是否为空？

**A**: 检查数组第一个元素是否为哨兵。渲染与 composite 结果：`renders[0].img_buffer == NULL` 表示无结果；raw XYZ 为 `xyz[0].xyz_buffer == NULL`，着色归属为 `rows[0].natural_xyz[0] == NULL`。`LUMICE_FrameGetStats` 写的是单个值而非数组，其「无结果」形态是全零结构体（`sim_ray_num == 0`）。

## 相关文档

- [配置文档](../configuration_zh.md) - 配置格式详细说明
- [系统架构文档](../architecture_zh.md) - 系统架构设计
- [开发指南](../developer-guide_zh.md) - 开发指南
- [文档索引](../README_zh.md) - 所有文档的导航

### Lamp 保存事件的几何数据（C ABI 5.11）

`LUMICE_SelectedLampReplay` 新增 `mesh`、行主序晶体系到世界系旋转 `pose`，
以及同一保存事件的 `body_points`、`body_incoming`、`body_outgoing`。
POD 大小发生变化，调用方须重新编译。仅当 `status == LUMICE_LAMP_REPLAY_READY && valid`
时几何数据才有效。网格和晶体系交点使用模拟器归一化形状单位；`points` 仍遵循世界坐标约定：
`X + drawing_scale * pose * body_points`。网格直接从保存的几何数据经共享转换导出，
检查过程不消耗随机数，也不重新采样形状。失败时不发布几何数据。
