# 光路分析 —— 功能总篇与路线图

> **历史路线图与退役边界（2026-12-02）**：保留下文的功能拆分、研究定位、既往交付与测量记录，
> 不把其中旧「现役/下一步」措辞当作当前要求。旧 `src/raypath/`、`lumice_raypath.h`、
> `family_rank` 与 `raypath` survey/point/probe/report CLI 已整体退役，不提供兼容壳。
> 正向 MC 发现（`Lumice analyze`）、过滤、染色与 Analyze v2 保留；确定性字面光路查询归属
> `src/analytic/` + `lumice_analyze.h`，解释/选择归属 `src/presenter/`。
> 当前工作区与单窗 Inspector 以 [v2 交互合同](../gui/analyze-interaction-contract.md)、
> [Inspector 模块](../gui/path-inspector.md) 和 [C API](../interfaces/c_api.md) 为准。
> 下文链接到 `archive/` 的旧诊断设计与字段合同只承载历史，不是 v2 待办。

> Status：**路线图**（2026-10-29 更新：§1 状态表、§5.1.8 报告段与交互层段、§6 对齐当前生产状态——
> 诊断 CLI 五命令面全落地（`analyze` 既有 + `raypath survey`/`point`/`probe`/`report`）、三个设计
> 缺口全部关闭、typed 结果架构已合入（PR #547，[`typed-results.md`](../archive/typed-results.md)）、4.7.5 已
> 发布（PR #544）；诊断管线的设计权威已提升为
> [`diagnostic-pipeline.md`](../archive/diagnostic-pipeline.md)；GUI 工作区消费 v1 已交付待用户上手
> （2026-11-06 状态：Analyze 工作区 + 两浮窗的组织重构与组合验收已交付，独立 Contribution
> Curve 仍为后续）。此前 2026-10-14 更新：§1 状态表、§5.1.2/§5.1.6/§5.1.7、§5.1.8 报告段与 §6 对齐
> 当前生产状态——schema 3 报告已取代 schema 2 的发现层、`liblumice_analytic` 三波模块 A/B/C 已
> as-built（API v2–v8）而 GUI 工作区消费未接线、LI 切换未发生；此前 2026-09-28 更新 §5.1.6 仓库
> 定位、§5.1.8 两期划分修订，同日追加 §5.1.6「两仓计算用的对称性口径」一段，并给 `fn_period_` 实证
> 补上「专指面板物理分组（L2）」的限定，见
> [`raypath-symmetry.md`](raypath-symmetry.md) §1.1）。本文回答三件事：「光路分析」为什么被拆成两半、
> 现在走到了哪、接下来往哪走。它不是机制记录，也不是使用说明：
>
> | 文档 | 读者 | 内容 |
> |---|---|---|
> | 本文 | 要决定下一步做什么的人 | 为什么这么拆 + 走到哪了 + 往哪走 |
> | [`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md) | 改代码的人 | (i) 已交付形态的机制记录（链 id 携带、interning、有界记录、C API 演进……） |
> | [`user-manual/06-raypath-analysis_zh.md`](../user-manual/06-raypath-analysis_zh.md)（[English](../user-manual/06-raypath-analysis.md)） | 用户 | 怎么用 |
>
> 同一内容只有一份权威：本文引用另两篇的地方只给摘要和链接，不复制正文。
> 本文不写公式；需要理论支撑的地方引用外部来源（§7）。

## 1. 功能全景

「光路分析」这个词覆盖的是一族用户问题，它们共享一个对象（光线从光源到相机所经过的
完整光路），但要回答的问题、需要的数据形状、以及成本，彼此差别很大：

- **这道弧是谁做的？** —— 天空某处的光由哪些光路贡献、各占多少。
- **关掉它，下面压着什么？** —— 在普通渲染图上把某个晶体 / 某条光路的贡献即时去掉，
  看剩下的画面。
- **光在晶体里实际怎么走？每一段剩多少能量？** —— 点一条光路（如 `3-5-6-7`），看到它在晶体
  里的真实轨迹，以及能量沿路径逐段衰减的比例。

前两个问题是内测用户最早提出的需求拆开后的两半，第三个是后来的用户诉求。状态总表：

| 方向 | 状态 | 依赖的地基能力 | 详见 |
|---|---|---|---|
| **(i) 识别**：列出一个区域里各光路成分与占比 | ✅ 已交付（PR #347） | 完整链 id、专用分析运行、CPU 路 | §3；[`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md) |
| **(ii) 剥离**：在渲染图上即时开关某个桶 | ⏸ 搁置（owner 2026-08-26 裁定） | 每桶真实辐射量（内存墙所在） | §4 |
| **选定光路后的三功能**：① 光路详情（fiber） ② 单光路全天图（产品形态见 §5.1.8） ③ 预设点 | 🟡 计算面与 CLI 消费面已全交付（2026-10-29 状态）：诊断 CLI 五命令面承载 ①–③ 的计算与查询——`raypath survey`（PR #508 起，对象卡片 + band-sum 地图）/ `point`（PR #538，fiber 因素分解）/ `probe`（PR #539，剖面）/ `report`（schema 3）；typed 结果架构已合入（PR #547，[`typed-results.md`](../archive/typed-results.md)）；**GUI 工作区消费 v1 已交付待用户上手**（2026-11-06 状态：类级概览/参考图地图/点文档交互与 755 组织重构均已交付，组合验收完成），全天图工作区与全域完备枚举仍未交付；设计权威见 [`diagnostic-pipeline.md`](../archive/diagnostic-pipeline.md) | 已交付部分：Lumice C++ 单光路反解 / fiber、实际产品输入/物理 L2、几何层枚举与共享数值 API、CLI 五命令面；后续：工作区联动 | §5.1 |
| (i) 面板的四个机制级升级点 | 🔜 各有触发条件，未触发 | 同 (i) | §5.2；[`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md) §8 |

## 2. 拆分决策：(i) 识别 vs (ii) 剥离

内测用户最初提的是「在普通仿真图上动态开关某个晶体 / 某个 filter 对应的弧」。
拆开看是两个需求，成本落在完全不同的地方：

| | 用户要回答的问题 | 需要什么 | 成本量级 |
|---|---|---|---|
| **(i) 识别** | 「这道弧是谁做的」 | 各贡献者的**份额**（最初设想是每像素一个主贡献者 id） | 与桶数无关（一张 uint16 id 图在 1024² 下约 2 MB；已交付形态更小，见 §3） |
| **(ii) 剥离** | 「关掉这道亮的，看下面压着什么」 | 每桶**真实辐射量** | 与桶数**线性**：XYZ 每桶在 1024² 下约 24 MB（含快照影子一份） |

**为什么先做 (i)**：

1. (i) 的成本与桶数无关，(ii) 的成本随桶数线性增长并且撞墙（§4.1）。
2. 「开关某条弧」是用户提出的**解法**，「知道这里有什么、各占多少」才可能是他们的**目的**。
   两者不一定是同一件事，而它们的成本差一个量级。按目的做，(i) 就够回答大半问题；
   (ii) 剩下的只是「是否还需要**即时**开关」这一窄问题（§4.4）。
3. 在 (i) 之上顺带就有一条 (ii) 的部分解：列表行 →「排除此光路」→ 生成 filter → 重跑。
   零新增存储，代价是等一次重跑而不是即时。

## 3. (i) 已交付的形态

(i) 没有按最初设想做成「每像素一张主贡献者 id 图」，而是做成了第三种形态：
一个独立的光路分析面板，带自己的 Analyze 按钮，点击后发起一轮**专用运行**——
这轮运行**不渲染**，只按「完整光路」（从光源到相机，跨多次散射层，按对称性逐段约化）
聚合能量，按能量降序列出。分析区域三档：全天 / 画幅内 / 以某个方向为中心的锥形邻域。

它绕开内存墙的方式可以拆成两处：(ii) 的成本是 N（按光路分桶）× W×H（每桶一张图），
而「同一次运行既要出渲染图又要出分解」把这两个维度焊在一起。**专用运行**拆掉了与渲染的
耦合，**统计量而非图**拆掉了像素维度，于是内存只随「有多少条不同的光路」增长，并且已被
有界记录压成常量上界（`raypath-analysis-panel.md` §3.6）。

它也是 §4.2 路线 E「不存、需要时算回来」的泛化：E 是同一个 consumer 逐桶重跑，这里是换一个
consumer（按链 id 聚合，而不是按像素渲染）跑一次，一次拿到所有桶的排序。

v1 的四条裁决（CPU 路且显式声明、完整链、锥形 ROI、按总能量降序）、诚实边界与后续修复，
都在 [`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md)（§2 裁决、§6 诚实边界）；
用户侧怎么用见 [用户手册](../user-manual/06-raypath-analysis_zh.md)。本文不复述。

## 4. (ii) 剥离：为什么搁置

⛔ **(ii) 已于 2026-08-26 由 owner 决定搁置，不是待办。** 搁置理由：五条实现路线（§4.2）各有
优点但找不到好的权衡点；top-K 看起来最均衡，但 owner 预判实际使用中用户会要求很大的 K，
内存压力仍在。更关键的是，卡住决策的不确定度**已经不是技术性的**：剩下的两个问题——用户要
多大的 K、有了光路分析之后还要不要单独开关——只有用户能答，再做多少轮设计也答不出来。

本节保留的是重新推导代价很高的部分：已核实的规模事实、五条路线的关键约束、被否决的方向。

### 4.1 两条已核实的规模事实（⛔ 勿凭印象重推）

模拟分辨率档位为 512 / 1024 / 2048 / 4096，GUI 默认 1024（`kSimResolutions`，
`src/gui/gui_state.hpp`）。每桶成本 = 累加通道 + 快照影子各一份：

| 每桶 | 1024² | 4096² |
|---|---|---|
| **Y-only**（今天 Colors 面板的形态） | 8 MB | 128 MB |
| **XYZ**（剥离需要的真实颜色） | 24 MB | 384 MB |

1. **内存墙不是 XYZ 引入的，Y-only 今天就撞得上。** 40 个晶体 × 4096 分辨率下，
   现有 Y-only 形态就是约 5 GB；XYZ 只是把同一堵墙往前挪 3 倍。真正的成本源是
   **「为每个桶预先分配一条全分辨率通道」这个形态**，不是通道里装几个分量。
   ⇒「保住 Y-only 就能支撑极端用法」不成立——那个用法今天也不成立，只是还没有人同时开几十个
   color class。
2. **「几百个 filter 逐个开关」在撞内存之前先撞位预算。** component 掩码是 64 位
   （`ComponentTable::kMaxBits = 64`），超出后溢出项拿不到位，server 把溢出计数上报到 C API，
   GUI 弹「染色降级」提示。那是位预算问题，不是内存问题，是另一件更大的事。
   ⇒ 不要把 (ii) 承诺成「几十个晶体 + 几百个 filter 都能逐个开关」——那是两个功能，其中一个
   没有地基。

已存在、不必重建的地基：Colors 面板的显隐本来就是 display-time 的，不触发重算——`RenderConsumer`
给每个 color class 分一条 W×H 的 Y 通道，合成时按显隐取子集重合成，隐藏亮类后
`ParticipatingExposureScale()` 会当场重新提亮剩余暗类；
晶体身份早就在 component 的键里（CPU 侧 `ColorGateEntry`、GPU 侧 `ComponentTableEntry`
的键都含 `crystal_id`），「按晶体分桶」是现成键的一个投影，不需要新的追踪机制。
唯一的缺口是这些通道只有 Y：Colors 给每类指派色相、拿 Y 当亮度，够用；「在普通渲染里减掉
一个晶体」要的是真实颜色被移除，Y 给不了。

### 4.2 五条路线（⛔ 搁置中，重启时读）

| 路线 | 放弃哪条性质 | 内存 | 延迟 | 精确性 | 桶数上限 | GPU |
|---|---|---|---|---|---|---|
| **A 自适应分辨率网格** | 局部分辨率 | 约 4–5× 节省 | 即时 | 近似（可控） | 无硬限 | 友好 |
| **B = top-K（K=1）** | 尾部精确性 | O(1) | 即时 | 主导处精确 | 无 | 难 |
| **C top-K（K=4 等）** | 尾部精确性 | O(1)，更大 | 即时 | 由覆盖率决定 | 无 | 难 |
| **E 按需重跑单桶** | 即时性（换 1/N 算力） | O(1) | 约 1/N 次仿真 | 精确 | 无 | 无新机制 |
| **F 按物理结构选表达** | 非对称桶的精确性 | 极小 | 即时 | 对称桶精确 | 无 | 友好 |

**五条不互斥**：A 削单桶成本、C 削桶数依赖、E 用算力换内存、F 对特定桶类降维——
四个不同的轴，可以相乘。重启时不要当成五选一。

各路线的关键约束，一条一句：

- **A**：划算的形态是全体桶**共享一张**索引网格（1024² 的 uint32 索引图约 4 MB，只付一次），
  每桶只存各网格单元的 XYZ，写入是一次平坦间接、GPU 友好。坑：网格要按「哪里有结构」建，
  而这要跑了才知道 ⇒ 早期批次粗跑定网格后冻结；细分一个已攒能量的粗单元时能量只能均分给
  子单元，**误差正比于细分前攒的能量 ⇒ 必须早分**；有损，判据须保守。
- **B / C**：owner 提的「每像素存 XYZ 再附一个来源 id」就是 K=1 的 top-K。误差形态比看上去
  温和：关掉桶 A，在 A 主导的像素上减得精确（那正是 A 自己的弧），在 A 只是小贡献处减不掉 ⇒
  视觉上「弧消失，残留微弱底噪」。**失效是渐变而非崩塌**。
- **E**（可能最干净）：前提已核实——设备上每条光线的随机流按「(seed, 全局光线序号)」寻址
  （`src/core/backend/trace_backend.hpp` 的接口注释），不是按抽取顺序；而每个晶体分到的是
  一段连续序号。⇒ 用完全相同的 config 再跑一遍、只追踪晶体 k，k 拿到的是与完整运行中一模一样
  的那批光线，于是「隐藏 k 的结果 = 总图 − 单独跑出的 k 的图」，精确到补偿求和的浮点噪声
  （⛔ 不声称逐位相同）。不是压缩数据，是根本不存。量级示例：40 晶体、完整运行 60 秒 ⇒
  单桶约 1.5 秒。⚠️ **成败点未核实**：多次散射续层重采样之后，各晶体的光线序号是否仍与其他
  晶体的开关状态解耦。另：各后端的 reset 行为本就不对称（Metal 每 batch 重跑、CUDA 由 guard 只跑一次），三后端对齐
  这条不变量不是零成本。
- **F**（投机，**未核实**）：均匀朝向的晶体贡献绕太阳旋转对称 ⇒ 通道本质是散射角的一元函数，
  2048 bin 的一维剖面约 8 KB，而非一整张图的 12 MB 量级。它打的正是「random orientation 覆盖
  全天」这种最坏情况——那类桶恰恰维度最低；定向晶体产生局部特征，走 A 或 C。⛔ 两处未核实：
  「完全随机朝向」能否从配置 a-priori 判定（朝向分布只有 mean / std + 分布类型）；旋转对称在
  多次散射之后是否还成立。悬崖在「几乎对称但不完全对称」的桶——误判即丢结构，须有保守判据 +
  回落通用表达。

### 4.3 两条被否决的方向（⛔ 勿重提）

1. **用图像 codec 压缩累加通道** —— owner 提出后自行否决，理由已核实：通道是**活的累加器**
   （`AccumulateColorClassLanes` 里逐光线随机散射写 `lane_y_[c][pidx] += y`），codec 适合压
   不变的图像。块压缩格式理论上可随机寻址，但「解块→加→重编码」让同一块在一次运行里被反复
   量化上千次，误差累积是灾难，而且在每条光线的热路径上。只读的快照侧压得动，但两侧都是
   N×W×H ⇒ **天花板是省一半，不是量级改善**。另一条独立否证：若每帧都「解码一层、加一层」，
   就是 40 层 × 1024² / 帧；缓存合成结果、只在开关时重算可解，但运行中每次快照都让缓存失效 ⇒
   同样只在运行结束后可用。
2. **稀疏表达（tile 分页）** —— owner 否决，理由已核实：**很多晕是弥散的**（random orientation
   的晕几乎覆盖全天），即使能量集中在小区域，其余区域仍非零；稀疏性要的是零，这里没有。
   ⭐ 但这条否决恰好画出了 A 的形状：稀疏要**零**，自适应分辨率要**平滑**；弥散 = 低空间频率
   ⇒ 否定稀疏性的理由正是 A 成立的理由。两者互补，不是同一条路。

### 4.4 重启条件与重启时先做什么

**那个必须先问的产品问题**：「开关某条弧」是解法，「想知道哪道弧是谁做的」可能才是目的。
(i) 已经按目的做了那一半；剩下的一半是：

> 有了分析面板 + 「排除此光路 → 重跑」之后，还需要**即时**开关某条弧吗？

**重启条件**：真实用户拿着面板和「排除 → 重跑」用过之后，仍明确需要不必重跑、所见即所得的
即时开关。若答「重跑可以接受」，(ii) 整个消失。这个访谈**尚未进行**。访谈时问目的，不问解法。

若技术侧重启，只有三条便宜探针值得先跑（原先设想的稀疏度 / tile 占用 / 压缩比三项已随稀疏
路线否决而作废）：

1. **多次散射续层之后各晶体随机流是否仍解耦** —— E 的成败点，白盒读码 + 一个对照实验即可定。
2. **单桶通道的空间频谱**（不是稀疏度）—— 决定 A 能省多少。
3. **top-K 能量覆盖率（K = 2 / 4 / 8）** —— 决定 C；owner 预判「K 可能要很大」，这条探针就是
   去证实或证伪这个预判。

(ii) 若将来要放 UI，住处有一条已知约束：按 GUI 形态内测的结论，**即时开关**的控件必须与要对比
的画面同屏可见（见 [`gui-layout-architecture.md`](../gui/gui-layout-architecture.md) §8）。(i) 的面板不是
即时开关，只要求窗口不遮住预览。另：晶体的「启用 / 停用」开关是「排除后重跑」，不是 (ii)；
它与 (i) 的「排除此光路 → 重跑」属同一语义家族。

## 5. (i) 路线的继续深入（中近期）

(i) 交付后搜集了用户反馈，据此决定沿 (i) 这条路继续深入。本节列的方向**都还没有落地**，但都建在 (i) 已有的
地基上，落地可行性大，是中近期目标。

### 5.1 选定光路后的三功能（fiber 详情 / 单光路全天图 / 预设点）

**需求源起**：在分析面板里点一条光路（例如 `3-5-6-7`），看到光线在晶体里**实际**怎么走；再看
每一段之后剩下的能量占比如何逐段下降。2026-09-27 owner 与主 session 的跨仓讨论把这个需求扩成了
「选定一条光路之后」的三功能规划，并厘清了它与 [Lumice Integral](https://github.com/LoveDaisy/Lumice-Integral)
（下称 LI）Phase II 的对应关系。

#### 5.1.0 owner 的三功能规划

已有功能（(i) 识别面板、排除该光路 → 重跑，见 §3）保持不变。在其之上：

1. **光路详情**：用户选定一条光路后，展示该光路的一维姿态族（fiber）上的晶体姿态、晶体内的
   真实光路轨迹（可视化 / 动画，例如滑杆沿 fiber 扫动），以及沿光路逐段衰减的能量分配
   （beam tube 是其一种可视化形式）。
2. **单光路全天亮度图**：选定光路后，展示「单独这条光路」在全天的亮度分布，并允许在这张图上
   重新选点，回到功能 1 看新点上的姿态与光路。产品形态见 §5.1.8。
3. **预设点**：最亮点；临界点 / 线（例如切弧边缘，对应 `D_P` 的极值 / 鞍点 / 可行域边界，
   以及内反射开始全反射的权重折线，三类临界线的划分见 §5.1.2）；波长相关的临界点（例如某方向上
   红光已不能全反射而蓝光仍全反射，晕的颜色在此偏蓝）。

多次散射链：**需要**支持（组合方式见 5.1.5）。「why the halo is here」：owner 希望给用户这种
insight，产品形态见 5.1.3。

#### 5.1.1 真实轨迹是一族而不是一条

固定光源方向、出射方向与光路后，满足条件的姿态不是单个值，而是一维的姿态族（fiber）；每个
姿态下，入射面上的有效入射点构成一个多边形（beam 截面）。沿着 fiber 走，轨迹形状与逐段
Fresnel 能量占比都在连续变化——这是三个功能共同站立的结构事实：功能 1 展示的正是沿一条 fiber
的这族变化。

#### 5.1.2 三功能 ↔ S² `D_P` 场对应表

LI Phase II 把光路上所有权重对姿态的依赖收拢成一个方向（光源在晶体坐标系中的方向，由晶体姿态与光源方向共同决定），把
积分搬到球面 S² 上；像素亮度就是偏折角场 `D_P` 在某个水平集（等偏折角的曲线）上的线积分。
细节见 LI 的 [phase2 文档](https://github.com/LoveDaisy/Lumice-Integral/blob/main/docs/phase2_zh.md)，
本文不复述公式。三个功能是同一个 `D_P` 场的三种读法：

| 功能 | 在 S² 上是什么 | LI 现状（2026-09-27） |
|---|---|---|
| 2 单光路全天图 | 带求和：S² 上的事件按偏折角散射到像素 | 已投入生产（单层、以单波长为主） |
| 1 点选看 fiber | 该像素对应的水平集；带求和里落进该像素的事件就是离散化的 fiber（带权重） | 水平集提取已有；「点选 → 事件回查」未做 |
| 3 预设点 | 最亮点 = 单光路全天图的极大；临界线分**三类**：① `D_P` 在 `U_P` 内的临界点（极值 / 鞍点）；② 可行域边界 `∂U_P`（入射 / 出射闸门与面可见性）；③ **权重折线**：内反射开始全反射（TIR 起点）的曲线，Fresnel 权重在此折断，部分反射仍留在 `U_P` 内，故刻意不计入 `∂U_P`（LI `dp_field/boundary.py`）；波长临界 = 折射率随波长移动时这些线的位移，判据见 LI `docs/chromatic-module-c.md` | `dp_field` / `focusing.classify` 已能分类机制（有限跳变 / 对数发散 / 弥散）；第三类线（`DPField.weight_kinks`）与两指数（`N_RED` / `N_BLUE`）颜色判据已实现（LI #49，2026-09-30），模块 C 规格草案即 `chromatic-module-c.md` |

三者共享同一份数据：按「晶体 × 光路 × 波长」算一次 S² 场，**与光源方向（太阳高度）无关**，
换太阳不必重建。

**产品侧交付状态（2026-10）**：上表是 LI 侧快照；产品侧对应关系——功能 1 = 模块 A（API v2–v5，as-built）；功能 2 = 模块 B 带求和（API v6，as-built）；功能 3 = 模块 C 的 u-S² 场层（API v8，as-built，即 schema3 报告的几何层）。三者的 GUI 工作区消费均未接线（§5.1.8「尚未交付的交互层」）；计算接口状态以 [`analytic-api.md`](../interfaces/analytic-api.md) 顶部为准。

#### 5.1.3 「why the halo is here」= 局部特征 + 机制说明

**产品基线（2026-10-01）**：选中一条光路后，光路视图应呈现这条光路自己的亮度图，并在图上
定位值得解释的点、线、带；详情区解释所选局部特征的机制、位置、证据和适用范围。一条光路可以
同时有多个机制或颜色特征，因此不能把整条路径压成单一颜色标签。最亮点、普通色散的内缘和 TIR
蓝边是明确需求，不表示它们都已由当前产品入口交付或已完成机制核验。

每个预设点或特征段是 `D_P` 场上的结构特征，机制说明须先区分三种对象：

1. **几何聚光**：`D_P` 在有效域内的极值或鞍点，可能形成亮点或亮边；
2. **有效域边界**：入射 / 出射闸门或面可见性使路径不再可行的边界；
3. **内部 TIR 权重折线**：部分反射逐渐变为全反射的位置。路径在折线两侧仍可有效，能量连续，
   只是 Fresnel 权重的导数折断；它既不是能量跳变，也不能与有效域边界混称。

颜色说明同样必须带范围。LI 固定诊断 reference 的
[`6a6c592`](https://github.com/LoveDaisy/Lumice-Integral/blob/6a6c592a653fd9b4aa38b3d418143526de58a5a7/docs/raypath-diagnostic-reference.md)
明确：随机取向 `3-1-5` 的“无红边”只指已检查的反日侧出射门，不能外推为全天无红边，也不能说
路径“只有蓝色”。同一 reference 在约 `δ = 130–142°` 给出 TIR 权重折线对应的蓝带；本仓历史固定
report 在其固定输入下进一步确认太阳侧约 22° 的普通最小偏折色散红--蓝边，并把同位置的 caustic 保留为 candidate。
内反射折线在该检查范围内偏向蓝色，但这不是所有颜色机制的通则。判据、符号约定与特征分类仍以 LI
[`chromatic-module-c.md`](https://github.com/LoveDaisy/Lumice-Integral/blob/6a6c592a653fd9b4aa38b3d418143526de58a5a7/docs/chromatic-module-c.md)
和 `docs/conventions.md` #22 为准，本文不重新推导。

空结果也不构成机制结论。`reach.target_in_range: true`、空 `components` 或
`discovery.complete: true` 各自都不能单独证明有限晶体不放行，或已完全枚举全部分量；各自能说明
什么、不能说明什么以 [`raypath-cli-output.md`](../archive/raypath-cli-output.md) §3.6、§3.8–§3.9 为准。

#### 5.1.4 已否决：存储回放路线

竞品 HaloPoint 的做法（owner 经验猜测，未核实）是仿真时存下若干条追踪过的光线，分析时回放。
**这条路线在功能 2 的「重新选点」交互下不成立**：每条链水库抽样 K 条光线只能回答「这条链在分析
区域里的样子」；要支持任意选点，需要按「链 × 天空位置」存储，正是会爆炸的维度。⇒ 走即时计算
（计算换存储）：给定光源方向、出射方向与光路，反解出实现该方向映射的晶体姿态，再据此画出几何
轨迹——LI 做的正是这类反解（确定性地求出实现给定映射的全部晶体姿态，而不是蒙特卡洛采样）。
⛔ **勿重提存储回放路线，除非功能 2 被砍。** 给 LI Phase I 提供仿真种子的好处，在 Phase II 路线
下价值不大。

#### 5.1.5 多次散射的组合方式与 filter 重跑退路

多次散射链：**需要**支持，是第二期。单层是 LI Phase II 的全部结构；两层链经由中间方向组合——
全天图等于对中间方向积分两层各自的单层结果（S² 仓库与光源无关 ⇒ 第二层可以直接以中间方向为
「光源」复用第一层的工具）。点选交互下，fiber 变成 4 维族（中间方向 2 维 + 各层姿态各 1 维），
可先定中间方向（例如取贡献最大者）再逐层用单层工具展示。

LI 的非目标是多次散射**场景渲染**；组合发生在消费层，具体由 LI 承担还是由 Lumice 侧组合，
待定——不再照搬「LI 不能用于跨层链轨迹」这句绝对表述。

通用退路（任意层数、任意晶体，已有，不依赖上面任何裁定）：Lumice 现有 filter「只保留选中链 →
重跑 MC」即可得该链的全天图（有噪声）。

#### 5.1.6 计算落点：按模块成熟度移植

功能 1–3 会用到 LI Phase II 的大部分内核；LI 是 Python/JAX，Lumice GUI 是 C++ 分发应用。此前
列过三条候选背景：**(a)** Lumice 内 C++ 重写（两份同语义实现，两侧单边修改持续累积偏差）；
**(b)** LI 作为 sidecar 服务（需要给终端用户分发 JAX 运行时，重，不取）；**(c)** 把 LI Phase II
内核抽成可移植 C++ 核心，LI 的 Python 侧经 binding 调用。下面的裁定把 (a)/(c) 的分歧吸收为
**时机**问题——(c) 的形态保留为移植后的终态候选，而不是现在就要在 (a)/(c) 之间选一个。

**2026-09-27 owner 裁定：计算落点不是一次性的「单实现 vs 双实现」架构选择，而是按模块成熟度
决定何时移植。**

1. **现在不移植**：全部留在 LI 的 JAX 实现里，研究与写作自由改动。
2. **移植触发** = 两个条件同时满足：面板功能真正排期；该模块一段时间无语义改动（参考：
   晶体泛化阶段 2、多波长、上下不对称锥都已落地之后）。
3. **移植后**：JAX 是权威、C++ 是派生实现，由 parity fixture 锁定（路径拓扑：无内反射 / 含
   内反射 / 锥晶族外 × 点类别：随机 / 临界点 / 近边界；模板取 LI 侧 `compare_*.py` 的形状），
   CI 运行；改动单向流动——先改 JAX → parity 红 → 再改 C++。这不是两份对等实现静默分叉，
   分叉被自动检出、没有「哪边是对的」之问。
4. **功能 1/2 与功能 3 同样处理**（`band_sum`/`s2_store` 与功能 3 的模块一样年轻）；C++ 侧
   采用前向 hyper-dual 模板做标量求导，不引入 AD 框架。
5. 某模块长期稳定后，是否让 LI 也改调 C++ 并退役 JAX 版——答案见下方「仓库定位」一段：
   按角色 + 共享判据，算法层是，原语层否。

**实测依据**（LI 仓 explore `panel-inverse-probe` / `ad-port-probe`；细节见 LI
[`docs/overview.md`](https://github.com/LoveDaisy/Lumice-Integral/blob/main/docs/overview.md) §5.3，
本文不复制）：面板精度下算力充裕——161×81 窗口 N=1e6 全链路 3.4 s、单像素取 fiber 1–2 ms
（Python 渲染约 74 µs/px，512² 全天图约 20 s）；功能 1/2 核心（`band_sum`/`s2_store`/`weights`/
`geometry`）零 JAX；功能 3 的 AD 可由 C++ 前向 hyper-dual 模板（`Jet2<3>`，约 150 行零依赖）
精确复现，3 条路径（含内反射、锥晶 `13-15-26-28`）对 JAX 值/梯度/Hessian 相对误差 ≤1e-11，
单点 C++ 193 ns vs JAX 104 µs；功能 3 的 C++ 估 2800–3600 行，大头是边界 / 水平集 walk 状态机
而非 AD。修史实测（git log）：相关模块都很年轻且仍在研究驱动下变化——`dp_field`/`contour`/
`focusing` 仅 2–3 天历史，`optics.py` 12 天 16 次提交（部分反射语义重写、法向改读晶体），
`band_sum`/`s2_store` 4 天 25 次；已知还要落地的改动（晶体泛化阶段 2 `G_true`、上下不对称锥、
多波长、多次散射组合）都会打到同一批文件——这是「现在不移植」的直接依据。

**仓库定位（2026-09-28 owner 裁定）**：Lumice 与 LI 的分工原先隐含地按「正向 MC / 逆向确定性
积分」划分，这其实是三个维度（数值方法、角色、运行时）碰巧重合。光路分析升级为 Lumice 第二产品
核心之后，引入了「逆向方法 + 产品角色」这一新组合（见 §5.1.8）——按数值方法划分就此失效，按
**角色**划分仍然成立，替代原先的二元划分：

- **Lumice = 产品**：用户能用到的全部计算都在这里，C++，每个语义只有一份产品实现——包括光路
  分析在运行时要用的逆向能力（单光路反解与 fiber、S² 场、带求和、临界点分类）。
- **LI = 研究与参照**：新方法诞生的地方、数学规格与写作系列的支撑，同时是 Lumice 的独立校验
  对象；LI 的既有非目标不变（不做产品 GUI、不做多次散射场景渲染）。

共享判据不是单纯的「稳定就共享」，而是**「稳定，且不是两边互相校验的对象」**：按「稳定」这一条，
最先进共享库的会是原语层（晶体几何、Snell / Fresnel、对称约化），而原语层恰恰是两边各自实现
最有价值的地方——2026-09-27 Lumice `Crystal::MakePrismClosedForm` / `MakePyramidClosedForm`
把 `fn_period_` 硬编码为 6、不读 `face_distance` 的缺陷，正是 LI 用独立实现对照才抓出来的
（已由 PR #429 修复）。⚠️ 这条实证**专指光路分析面板的物理分组**（`raypath-symmetry.md` §1.1 的
L2，`SymmetrySemantics::kPhysical`）——对 filter（以及染色 ref）而言，六方标号规约、周期恒为 6
正是 L1（`kLabel`）的本意；PR #429/#430 当时顺带把 filter 的约化也改成按形状读周期，这一半已被
owner 判定为误伤 L1 语义，由 PR #436 恢复（`fix(core): a filter's P/B/D is a label equivalence
again`）。实证发现本身仍然成立——LI 当时对照的正是面板行（L2）的口径，不因 filter 那半的回退而
失效。反面证据是同一轮里对称约化在两个仓库各做了一遍（LI 的 `G_true`，本仓 PR #429–#431）：那一轮
里本仓 filter 曾短暂跟面板一起改用 L2，PR #436 之后本仓 filter 回到 L1、面板保持 L2——两边共用
一份原语，这类缺陷会让两边一起错而不可见。因此按层处理：

- **原语与约定层**（晶体几何、面编号、对称约化、Snell / Fresnel）：两边刻意各留一份，作为互相
  校验的对象；用 parity / 约定测试锁定。它们变化慢，两份的成本低。
- **算法层**（单光路反解与 fiber 行走、S² 场、带求和、临界点分类）：还年轻、仍在研究驱动下
  变化时，两边各自实现（即上面 5.1.6 现行做法：JAX 先改、C++ 跟随、parity fixture 锁定）；
  成熟之后收敛为 Lumice 的一份 C++ 实现，经 Lumice 共享库给 LI 使用，LI 那份 JAX 版在 LI 不再
  研究该模块时退役。

**两仓计算用的对称性口径（2026-09-28）**：上面「原语与约定层刻意各留一份」对对称约化这一项
需要更精确的对应——两仓、两个消费者，各自用的其实是 `raypath-symmetry.md` §1.1「Two Meanings
of One Bit Set」定义的两种口径中的一种，而不是同一口径的两份独立实现：

- Lumice filter（以及染色 ref）的 P/B/D = **L1 标号等价**（`SymmetrySemantics::kLabel`）：不看
  形状、不看取向分布，六方标号规约、周期恒为 6；
- Lumice 光路分析面板的行 = **L2 物理等价**（`SymmetrySemantics::kPhysical`，
  `DeriveSymmetryGating(kPhysical)`）：形状（§2a）与取向集体（§2b）两个条件都成立才合并；
- LI 的 `G_true`（`symmetry/crystal_group.py`）= L2 的形状那一半（姿态那一半由调用方的姿态分布决定），
  与面板同口径；LI 的 L1 标号轨道是 `symmetry/reflection_group.py` 的 `pbd_orbit`，与 filter 同口径。
  ⚠️ LI 的 `path_class.g_true_orbit`（原名 `pbd_orbit_hexprism`，已改名，旧名保留为弃用别名）——旧名里带 PBD，但实际按所给晶体的 `G_true` 展开，是 **L2**；
  只在正六棱柱（`G_true` = 整个 D6h）上恰好等于 L1。即 LI 内部也同时维护两种口径，两仓四份实现按
  口径两两对应，不是「LI 一份、Lumice 一份」；
- 即将发布的 `liblumice_analytic`（本节候选的第一个共享模块）只接受具体的面序列，不带对称参数、
  不提供约化接口——对称约化属于原语与约定层，两仓各留一份、互为校验对象，不经共享库分发。调用方
  若要在这层接口之外自行做约化，必须说明用的是哪种口径；LI ↔ Lumice 的 parity fixture 命名同样
  要标明口径，否则两个都合理但不同的约化会被当成同一件事对照，产生假红或假绿；
- 典型分叉：三重对称的晶体（如 `face_distance` 交替的三重棱柱）——L1 按六重标号合并（filter 的
  P 总是这样做，见 §1.1），L2 只按三重物理对称合并（近面与远面能量不同，不可合并）；同一份
  `.lmc` 用两种口径读，得到的光路类数量不同。

共享的载体是 Lumice 正式发布的共享库，LI 经 Python binding 使用。这是 Lumice 共享库的第一个
正式需求（第一个外部消费者），触发了 [`api-layering-and-product-lines.md`](../interfaces/api-layering-and-product-lines.md)
所记的两个触发信号「准备正式发布动态库」与「第二条产品线立项」——且该文顺序约束（产品线先决定 API
形状，发布才冻结 API）此时第一次被满足：光路分析的形态已定稿（§5.1.8），第一个外部消费者也已
明确；细节见该文新增的一节。第一个候选模块是单光路反解 + fiber 行走——语义稳定（LI Phase I
已于 2026-09-23 收官）、体量小、且 Analyze 一期本来就要在 C++ 里实现它（§5.1.8）。这一项已由
本仓共享库 scrum（620–643 系列）落地为 `liblumice_analytic`：目标、按库导出列表、日志接管、
打包与版本政策均 as-built，外部安装树消费者冒烟测试在 CI；模块状态见
[`analytic-api.md`](../interfaces/analytic-api.md) 顶部。

**三波次推进（2026-09-28 定，2026-10 状态）**：共享库按模块分三波填充，每波 Lumice 先实现、LI 晚一波切换依赖：
波次 1 = 模块 A v0（`EvaluatePath` + seed 搜索 + `TraceFiber[Batch]`，只返回点列，服务功能 1）；
波次 2 = 模块 A v1（诊断 + 权重）与模块 B（单光路全天图，服务功能 2）；波次 3 = 模块 C（预设点与
机制标签，服务功能 3）。parity fixture 方向为 LI → Lumice。波次表与两条裁定（v0 含 seed 搜索；
诊断两步走）见 [`analytic-api.md`](../interfaces/analytic-api.md) §10 与 §4.2/§4.3/§9，LI 侧总览见其
`docs/overview.md` §5.3。
**三波的计算侧均已 as-built**：波次 2 规格由 LI `fa8dadd` 提供（纤维认证裁定为只看输出对照，见 `analytic-api.md` §10.0）；模块 A（API v2–v5）、模块 B（带求和 `LUMICE_ANALYTIC_BandSum`，API 版本 6，§4.6）、诊断数值（API 7，§4.7）与模块 C 的 u-S² 场层（API 8，§4.8——即 schema3 报告的几何层）都已落地。⚠️ **计算交付 ≠ 消费交付**：功能 2/3 的 GUI 工作区接线不在任何波次内（§5.1.8「尚未交付的交互层」）；v8 面的消费者至今只有 ABI 测试与 schema3 报告；LI 侧的 JAX→C++ 切换按其自己的节奏走（wave-2 hold 仍有效，2026-10-07 裁定只提前 Lumice 侧构建、不动 LI 节奏），本库也尚未进下载包（`analytic-api.md` §8.8 清单）。

#### 5.1.7 已有素材与已知缺口

- **已有素材**：`LUMICE_GetCrystalMesh` 与晶体预览 FBO 已能画出晶体本身。
- **已知缺口**：分析直方图目前只记每条链**出射时的总能量**；分段能量需要每次命中面时的能量
  向量。分析运行只走 CPU 路，补这份数据不必动三后端——这是存储路线下的说法；在即时计算路线
  （5.1.4）下，逐段 Fresnel 能量应由求解器按反解出的姿态直接算出。**5.1.6 落点已裁定并落地
  （2026-10 状态）**：单姿态的逐段方向与接口透射率由 `LUMICE_ANALYTIC_EvaluatePath` 直接返回
  （API v2 起），fiber 沿途的姿态级诊断由 v5 扩展携带；批量形态（一次调用返回逐点段方向 +
  透射率）仍开放（`analytic-api.md` §9 条目 14），等有实测调用方再定。轨迹可视化接的是这些
  原语还是分析直方图，属 §5.1.8 工作区实施时的选择，不在本节的悬置清单里。

#### 5.1.8 产品形态

> **历史 GUI v1 入口（2026-11-07）**：当时的工作区/ROI/窗口交互见[归档交互合同](../archive/analyze-interaction-contract-2026-11-04.md)，
> 共享相机、冻结full/latest detail、显式质量与原格读取的历史见[共享相机记录](../gui/raypath-view-camera.md) §6–8。
> 下述D1–D9保留原型裁定时点；其中独立圆盘、裸点选、auto-Fit、手势重算及吸附不是现役合同或todo，
> 已由共享取景＋显式Refine＋真实方向拾取替代。ROI与天空点的独立归属仍保留；不要从历史形态重建第二相机。


**2026-09-27 owner 裁定**：光路分析升级为 Lumice 的**第二产品核心**，与渲染并列——点击
Analyze 后出现与主窗口同级大小的界面，不是嵌在预览旁的一块面板。

**Analyze 窗口彻底重新设计**：不以现有 (i) 面板为基础改造。(i) 已交付的能力——专用分析运行、
完整链 id、锥形分析区域、能量份额表（§3、§5.2）——作为地基复用，但界面不沿用。

**本轮交互裁定（2026-10-01）**：保留既有 Render / Analyze 分工及两者的联动闭环，基本布局得到
认可。窗口伸缩、高分屏适配和退化情形的具体交互留待后续打磨；太阳高度变化的预测不进入本轮，
诊断优先解释当前场景。典型案例不能只围绕 `3-1-5`：普通 22°、TIR 边 / 带、120° 白色或偏蓝
幻日、取向族交点 / 相切 / 整段重合、开弧 / 多分量、有限晶体空结果和 rank 0 都要进入案例矩阵。
其中 120° 幻日还须分别说明天空中的同一亮点、太阳方向球上的 fiber、姿态族与等值线重合的范围，
以及白 / 蓝来源；太阳方向球是位姿投影，不是整个 SO(3)。

**列表行的语义**：当前 PBD 开关决定一行表达的等价关系。filter 的 L1 是 D6h 标签规约；光路列表
的 L2 是由实际晶体形状和姿态集合决定的物理等价。L2 合并行初期以字典序最小的具体成员作为晶体
3D 与轨迹的代表，但亮度仍按该类全部成员累计和解释；代表成员与类亮度不可混为同一事实。

**窗口内自成闭环，不依赖主预览**（2026-09-28 owner 定稿，D1–D9）：窗口内固定两块区域，各自
只有一种点击语义——**场景全景**（MC 渲染的场景总亮度，点击 / 拖动 = 设锥形分析中心）与
**光路视图**（单独选中光路的亮度分布，点击 = 放 / 移观察点）（D1）。拆成两张图的理由：原「一张
全天图」方案里同一个点同时是锥形中心（决定列表）和 fiber 查询点（决定可视化），选中光路后再点
别处会产生两种互相矛盾的预期；拆成两张图，各自只有一种点击语义，歧义从结构上消失。闭环路径：

> 场景全景上点一点 → 以该方向为中心的锥形分析 → 光路列表 → 选中一行 → 光路视图显示这条光路
> 单独的亮度分布 + 预设点标记，场景全景叠一条**只读**轮廓标出该光路在天空中的范围 → 拖动 /
> 点击光路视图上的观察点（自动吸附到该光路的可达区域）→ 太阳方向球、晶体内光路动画、详情区
> 随观察点 / fiber 位置联动。

**投影：单圆盘等面积，不用 dual equal-area 2:1**（D2，owner 目视确认）：两张图都用单个圆盘的
等面积投影（Lambert 方位等面积，中心可在球面任意方向），不用 GUI 主窗口的 dual equal-area 2:1
双圆盘——原型实测该布局横向稀缺、纵向富余：2:1 双圆盘让每个半球只得列宽的一半（1440×860 窗口下
一个半球直径约 175 px，单圆盘约 350 px），且下方纵向空间不再空置。场景全景默认上半球，提供
上 / 下半球切换，不提供整球。

**光路视图的地图式交互**（D3，owner 提议 + 原型验证）：拖动 = 平移，滚轮 = 缩放（视图半径从
全天到约 1.5°）；「Fit」与「Full sky」按钮（原型期设计；两按钮已于 2026-11-13 退役，取景归各图
自身的 wheel/拖拽，退役记录见相机合同 §6.3）。选中光路时自动 Fit：框住这条光路；若它由多个分离
光斑组成（例如左右幻日），框住观察点所在的那一个。点击放观察点，并吸附到该光路的可达区域
（点在光路够不到的地方时移到最近的可达点）——这是「只能在可行区域的采样点之间拖动」的轻量
实现，无需额外点阵 UI。缩放后的像按视图分辨率重新求值，不是把低分辨率天空图放大：一期对这一条
光路按视图重跑 MC，二期 LI 按视图分辨率确定性求值——这是缩放的真实代价，要在实现里体现。太阳
高度等场景变化后，若用户没有手动平移 / 缩放过，光路视图自动重新 Fit。

**姿态可视化 = 晶体系中的太阳方向球**（D4，owner：「比我想的要好得多」）：取代原先设想的 SO(3)
可视化 / 截面图。球面上画：偏折角场 `D_P`（着色）、该光路不可行的区域（标出）、观察点对应偏折角
的水平集——水平集就是 fiber；fiber 按姿态分布权重着色，下方一条「沿 fiber 权重条」+ 滑杆 +
播放。交互：沿水平集拖动 = 出射方向不变、只改姿态（即 fiber 滑杆）；横跨水平集拖动 = 出射方向
改变，光路视图上的观察点随动。三处（光路视图 / 太阳方向球 / 光路 3D）共享同一个观察点，双向
联动。定向晶体（plate / 水平柱）下，权重只在水平集上少数几处非零——这就是「维度坍缩」的直观
呈现；随机取向时权重沿整条 fiber 分布。面法向（1–8）标在球面上，入射面 / 出射面区分着色；
`D_P` 的极值点标在球面上。

⚠️ assistant 推断，待与 LI 核对：「fiber ↔ 水平集一一对应」在锥晶与含内反射的光路上是否仍成立。

> ✅ **核验（2026-09-29，本仓 `Lumice raypath` + analytic 核，未调用 LI）**：上面这条在棱柱 `3-5`、含内反射
> `3-5-6-7`、锥晶 `13-15-26-28` 上成立（|R·u+s| ≤ 3e-15，|out−T| ≤ 4.5e-12）。退化的不是「等值线=纤维」，
> 而是「纤维 ∩ 姿态族」：纬线不变的光路（如 `3-6-4-8`）等值线是纬线圈、纤维是被有效域截断的圆弧，
> 片晶族可整族落到天空一点。逐点核验用的是 `raypath` 输出的 `points[*].sun_in_crystal` 与 `outgoing_direction`；
> 字段层面的读法见 `doc/archive/raypath-cli-output.md` §3.10。柱晶 / Parry / Lowitz 族只在 `3-5` 上验过（与纤维交于位姿空间的离散点，
> 判据在位姿空间，u 球投影带必要非充分）；LI 另发现 Parry 族对折叠矩阵为 `S_x` 的光路（如 `1-6-2`）也会整族坍缩。
> **与 LI 的对照（LI PR #43，`fa8dadd`，两条链路实现互不共享）**：D4 在三类晶体上一致成立；退化判定一致（LI 的机械判据：
> c 轴约束族、楔角 0、折叠矩阵与绕 c 轴旋转可交换，`focusing.family_pinned`）；「有等值线而无纤维」一致（LI `gated_out`
> ↔ 本仓 `reach` 空态三分）。

**布局与列宽**（D5，2026-09-28 owner 定稿）：

```
+------------+------------------+------------------+----------------+
| 左面板      | 场景全景           | 光路视图           | 太阳方向球       |
| 300        | 底图 = 场景总亮度    | 单光路亮度分布       | D_P 场 + 水平集  |
|            | 锥形中心 +          | 预设点 + 观察点      | = fiber        |
| 晶体列表    | 选中光路只读轮廓     | 平移 / 缩放 / 吸附   | 权重条 + 滑杆    |
|            +==== 可拖分隔条（横跨中间两列，两张全景始终等高对齐）====+----------------+
| Sun        | 光路列表           | 光路 3D           | 详情            |
| Simulation | （链 id / 能量占比） | 世界系 / 晶体系      | 光路级 / 点级    |
|            |                  |                  | 400            |
+------------+------------------+------------------+----------------+
```

（宽度值专指 Analyze 工作区；Render 工作区保持左 400 / 右 300 不变。）

四列：左面板 | 场景全景 + 光路列表 | 光路视图 + 光路 3D | 太阳方向球 + 详情。Analyze 下**左面板
300、详情列 400**（Render 工作区保持 400 / 300 不变）——Analyze 的左面板只有晶体列表 + Sun +
Simulation；详情列文字最多、最需要宽度，且要能用 app 字号（Roboto Medium 15）而不显得干瘪；
代价是切换工作区时左面板宽度变化。Sun / Simulation 在 Analyze 下从右面板移入左面板晶体列表之下；
右面板的 View / Display / Overlay 在 Analyze 下不出现——晶体与太阳因此同列，满足
[`gui-layout-architecture.md`](../gui/gui-layout-architecture.md) §8「最常一起调的字段组同屏可见」。
编辑晶体打开与 Render 相同的编辑器。中间两列上下之间是一条横跨两列的可拖动分隔条（两张全景
始终等高对齐；默认位置让全景为正方形）——光路列表多数时候很长，不需要缩小列表区，但允许用户
拖动改变上下比例。

**详情区两级信息**（D6）：

- **光路级**（随选中光路变）：临界值表（偏折角 + 机制标签 + 位置类别），点一行显示机制卡片
  （术语 + 一句话解释 + 小示意图）并把观察点移到对应预设点；波长临界位移（红 / 蓝边）；对称
  等价成员；同晶体的其他光路（可点击切换）。
- **点级**（随观察点 / fiber 位置实时变）：观察点方位与高度、偏折角 δ、fiber 上的位置与相对
  权重、晶体姿态（c 轴倾角 / 方位）、各面入射角、光束截面占入射面比例、逐段能量条。

**因为场景全景 / 光路视图与详情区同屏**，[`gui-layout-architecture.md`](../gui/gui-layout-architecture.md)
§8「即时开关须与要对比的画面同屏可见」这条约束在新 Analyze 工作区内部自然满足：晶体与太阳同列
（D5），两张全景与详情同屏。

**三项默认**：

1. 晶体内光路动画的视图默认世界系，晶体系 / 世界系可切换（复用晶体预览 FBO）。
2. 预设点在光路视图上以标记呈现（随 D1 拆分，不再叠在场景全景上），并带一句机制标签。
3. v1 只对单层光路提供功能 1–3；多次散射链沿用 5.1.5 的「只保留这条链 → 重跑」退路（MC，有噪声）。
   单层光路的确定性叠加图（二期，来自 LI）标注「解析结果」，以区别于 MC 底图，避免用户误以为
   是另一套物理或又一次蒙特卡洛渲染；二者用同一份晶体与姿态配置。

**机制标签词表：以 LI 全集为契约**（D7，事实更正，来自 LI 源码）：LI `focusing` 模块
（`src/lumice_integral/focusing.py` 模块文档串）实际的随机取向 profile 有 8 种：`finite_jump`
（有限跳变）、`log_divergence`（对数发散）、`inverse_sqrt_divergence`（反平方根发散）、
`cone_point`（锥点）、`crease`（折痕）、`boundary_onset`（边界起点）、`degenerate`（退化）、
`point_mass`（点质量）；此外还有一条正交的轴：雅可比聚焦（来自 `D_P` 场本身）vs **维度坍缩**
（来自姿态分布把姿态限制在低维族上）。接口契约应覆盖全集与两条轴；维度坍缩是 Lumice 最常见
场景（水平板、Parry 等定向晶体）里亮特征的主要来源，缺了它机制卡片在这些场景里说不出东西。
机制卡片 = 术语 + 一句话解释 + 小示意图（该位置附近偏折角随姿态的剖面）。示例：

- **有限跳变**：内部非退化极值 ⇒ 锐边、亮度台阶。
- **对数发散**：鞍点 ⇒ 弱峰，易被邻近边界起点淹没。
- **边界起点**：可行域边界（全反射起点 / 面可见性）⇒ 拐角。

标签词表的权威来源仍是 LI `focusing` 的分类（见 5.1.2 引用的 phase2 文档），作为 LI↔Lumice
接口契约固定，不在 Lumice 侧另造一套命名。

**两期（2026-09-28 owner 修订）**：原两期划分是一期 = 骨架 + MC 部分、fiber / 姿态 / 3D 全在
二期，依据是「只有 LI 能反解」——这个前提被原型本身推翻：原型里的 fiber、姿态、晶体内光路都是
页内临时计算的（单层光路正向追迹一个方向只需几次折射反射；在太阳方向球上找偏折角 = δ 的点是
一维求根，再沿水平集走；有了太阳方向和出射方向，两组正交基唯一定出姿态），拖动时每帧重算。

新划分：**一期** = 工作区骨架 + 场景全景 + 锥形分析 + 光路列表 + 光路视图（MC，按视图重跑该
光路）+ **单光路反解与 fiber 行走（Lumice C++，parity 对照 LI，见 §5.1.6「仓库定位」）**驱动的
太阳方向球、fiber 滑杆与播放、光路 3D、详情区点级信息；**二期** = LI 算法模块成熟移植后接入：
确定性单光路图（「解析结果」）、临界点分类、机制卡片、除「最亮点」之外的预设点、波长临界。
Analyze 窗口正式排期即满足 §5.1.6 移植触发的第一个条件（「面板功能真正排期」）。

> 一期「选定光路之后」的计算已由 `Lumice raypath` 子命令与 `src/raypath/` 的 typed 分析模块
> 提供。CLI 经 Workspace query 得到冻结结果，再调用同一 JSON codec；GUI 可经 C typed getter
> 读取同一结果，无须解析 JSON（字段合同见 `doc/archive/raypath-cli-output.md`，用法见
> `doc/user-manual/03-cli-quickstart.md`）。

`Lumice raypath report` 与 `LUMICE_AnalyzePathFeatureReport` 提供不带 target 的有界单晶体诊断。
当前**schema 3**已经取代固定path/参考形状detector（schema 2 的 MC 发现层曾完成这步取代，现被
schema 3 降级为佐证腿并原样携带其记录）：报告分两层证据——**几何层**在取向约化球面上枚举链的
结构对象（`D_P` 临界集、可行域边界、透射权重折线、受限族像），附精确证书（δ 轴 partition、
端点 onset、可见性证书、色散裁定）；**MC 层**降级为佐证（`mc_evidence`），支持或反驳结构对象、
不晋升也不抹除。沿实际产品输入、physical L2 与同一 analytic 数值实现；实际光谱、太阳盘、相关
shape 及取向不由固定红蓝两点或名义输入替换。内部TIR条件不自动成为可见蓝边；有限支持、
area epsilon、光学门、声明源边和数值终止分别保留；对象词表的生产覆盖是声明的（哪些 kind 已产出、
哪些仅登记未产出，见 `raypath-cli-output.md` §7 的 coverage 行）。

默认15秒、光学与field工作双限额；达到预算保留已经建立的局部证据，空采样不证明物理无特征。
多晶体链返回unsupported，单晶体内部多次反射仍支持；旧target/fiber/warm保持原接口与schema 1。
analytic API 7/8 让独立安装树客户端消费相同数值（§4.7 诊断数值、§4.8 u-S² 场层），但产品分级和
唯一JSON仍在engine/raypath。
范围、字段与迁移以 [`raypath-cli-output.md`](../archive/raypath-cli-output.md) §7 为准；分层决策见
[`raypath-schema3-layered-design.md`](../archive/raypath-schema3-layered-design.md)。

**五命令消费面（2026-10-29 as-built）**：`report`（schema 3）之外，`raypath survey`（PR #508 起，
schema 4 对象卡片 + 证据态 + 规范探针）、`raypath point`（PR #538，schema 1 只追加的天空点因素
分解 + `--warm` 索引契约）与 `raypath probe`（PR #539，schema 5 四 `--along` 剖面 + 暗区分解）
把「点选光路普查 / 点选天空点分解 / 画线剖面」三类查询做成了命令面；`analyze` 维持 L0 既有形态。
命令族与三层交互的设计权威 = [`diagnostic-pipeline.md`](../archive/diagnostic-pipeline.md)；字段合同见
[`raypath-cli-output.md`](../archive/raypath-cli-output.md) §2/§5/§9/§10。warm 查询的正确性前置：跨 λ
warm 曾沿旧 δ 支撑给当前点误发 `certified` 包含关系，已由 PR #545 修复（结构包含与读数检查分离
判定）。

**历史固定案例验收（2026-10-01）**保存在
[`raypath-feature-diagnostic-acceptance.md`](../archive/raypath-feature-diagnostic-acceptance.md)。它的物理观察有明确输入，
但旧schema-1 detector的功能表与无条件visibility声明不再是当前产品合同，不能据旧报告推断一般场景。

**GUI 工作区消费（v1 已合入交付；feature-report 联动仍未交付，2026-11-06 状态）**：分层诊断
交互的第一版范围已由 owner 确认（2026-10-28），已随 742 的交互层与 755 的组织重构交付合入；
GUI 现消费 engine typed survey / 参考图地图 / 点文档交互面，而 **feature report 仍不被 GUI
消费**，也不得把「亮度分布 + 多个位置化特征 + 对应机制」的联动以 HTML 原型或目标点 fiber 查询冒充交付。
三层交互映射（L0 列表 / L1 普查 / L2 查询）与探针共享库的设计权威见
[`diagnostic-pipeline.md`](../archive/diagnostic-pipeline.md) §4；CLI 侧的对应消费面（survey / point /
probe）已交付（见上）。界面应显示报告的 scope/evidence/coverage 与 unfinished 原因，用户选择
具体 sky direction 后获取 fiber 详情——该查询语义现由 `point` / `probe` 承载。

**交互层交付状态（2026-10-31，742.3–742.7 as-built）**：工作区壳、类级概览、参考图地图交互、
点检视器（太阳方向球 / 光路 3D / 点级详情 / 代表轨迹）与跨片组合验收均已交付——Render/Analyze
同窗切换（四列布局，D1/D5）、场景全景（同纹理单圆盘等面积重投影 + 半球切换 + 锥形 ROI 手势，D2）、
份额列表整体迁入（浮窗退役）、选择身份（行→Analyze 时快照内的稳定键，非行号）与类级概览（engine
typed survey 的类级事实逐字消费）、地图交互与点意图（742.5）、点文档三区联动（742.6，见下方
as-built）。**仍未交付**（即本段上文的 feature-report 联动）：feature report 的机制卡片与
结构对象在地图/详情上的呈现——后续接入点全部复用 742.3 落下的三件机制、不另建生命周期：

- **选择身份**（`SelectedClassIdentityFor` / `MakeSurveyRequestForIdentity`，`analysis_panel.hpp`）：
  由选中行 + 当前对称位机械派生的稳定键，可直接拼写 survey 请求。742.4 的概览组织、742.5 的
  天空点意图、742.6 的点/分量查询都应以此为选择的唯一表示，不引入第二份选择状态。
- **后台查询机制**（`SurveyExecutor`，`analyze_survey.hpp`）：唯一 worker、冻结场景绑定（DoAnalyze
  保留场景对象）、取消 token、有限期限、按 `(分析快照代，代内序号)` 采纳、单槽 mailbox。任何新的
  查询面（点/probe/map/representative ray——workspace 同一绑定的兄弟入口）挂同一执行器扩展，不建
  通用调度器、不经 `LUMICE_Server`。
- **结果归属**（`SurveyQuerySession`，GuiState analysis 档）：意图/键/取消 latch/采纳结果随
  `analysis` 的 per-reason 规则走（文档切换清、Revert 保留、再 Analyze 作废旧代归属）。概览类
  UI 的「这份结果属于哪次分析/哪个选择」语义以它为单一权威。

**742.4 as-built（类级概览的分层呈现）**：右列详情卡的 survey 摘要升级为按路由臂组织的分层概览
（`src/gui/analyze_overview.{hpp,cpp}`）——纯模型 `BuildSurveyOverviewModel` 把采纳的 survey
文档读成「臂分类 + 少量主结论 + 可展开块」，零重算、零 fabricated 读数；渲染侧不进 GuiState
台账（展开态走 ImGui 控件态）。臂与块的对应：恒等臂（全成员 rank-0）= 源像证书 + 权重 tint +
「方向恒等无位置色散」的如实陈述；全维臂 = 支撑区间 + 闭式认证锐边 + 有限分辨率亮域峰 +
**色散块**（引擎固定 650/450 对、min 偏发行红内蓝外、followed onsets、n echo、geometry_basis
与 edge 闭式证书就地可查）+ diagnose 块（权重色偏，与位置色散分列，独立 kernel 路径）+
tint 块（引擎 caliber 串原文呈现）+ 参考剖面块（内嵌 solar radial probe 的读数与样本曲线，
空 bin 是 NaN 间隙、不画零）；家族臂 = 冻结阶梯（逐级冻结维/自由维/采样与生存过滤否决）；
拒答臂 = 具名拒答 + 独立 witness/TIR 并存（拒答说支撑未知，不说无光）。composition 锚：C01
类的色散 min 行 = 闭式 `2*asin(n*sin(A/2)) - A` 在 edge 证书 apex 与 n echo 下的独立重述
（1e-4° 带内，实测 1e-14 级）；真实上屏证据在 gui_test real-timing 池（色散腿的两次 λ 功率和
约 14 s，fixed-dt 池的看门狗装不下它——`run_after_analysis_renders_gpu` 同型先例）。

**参考图GUI当前消费（2026-11-07）**：`analyze_map_view`承载交互与质量、`analyze_map_renderer`承载冻结原格显示。
map与主图共享`GuiState::renderer`的有效帧输入，没有私有圆盘或auto-Fit/settle查询。首次数据身份建立full，
显式Refine捕获目标；原单worker/generation+serial采纳门保持，full/latest detail按相同有序完成前缀与覆盖选择。
数据到达不写相机，观察不计算；光标从实际方向读同一原源格，rank-0/mixed/finite-zero/singular/unknown/partial独立。

动作、Fit取数、兼容/单源、取消/重试、帧与句柄寿命的唯一规则在上述共享相机合同，不在此复写。
验证边界也由该文§10记录：C01/C16原列/FBO、真实partial与结果峰值有实证，明示域双窗时间/96MiB签证也在该节，不外推未测机器/画布。
位置对象与色散曲线继续消费`BuildSurveyOverviewModel`同源载荷，不另组一份文档事实；天空点与ROI仍结构隔离。

**742.6 的交接合同（点意图与选择状态，无需重建）**：选择身份 = `SelectedClassIdentityFor` /
`SurveySelectionKey`（742.3，map 与 survey 同源派生）；点意图 =
`GuiState::analysis.sky_point`（`SkyPointIntent`：`valid` + `dir`（travel 语义，`AltAzToDir`
约定，点查询 target 可逐字填充）+ `from_map_pick`（表达来源：图上拾取/坐标输入）），随 `analysis`
档规则走（文档切换清、Revert 保留；**再 Analyze 保留**——点意图是用户指名的天空方向，不携带
归属代，跨代保留语义自洽；map/survey 会话才由选择键的 generation 分量杀死）；采纳 map 句柄 =
`analysis.map.adopted_result`（GUI 线程独占，742.3 所有权规则），其 Info 携带视图帧与口径回显；
λ 意图 = `analysis.map_wavelength_nm`（0 = 引擎参考）。暗处/弱尾/未知处可停留（设点无强度判断），
点查询失败不移动点（742.6 消费规则），概览/survey/map 任一拒答不封锁点意图。

**742.6 as-built（点检视器：点文档/fiber/因素/代表轨迹，2026-10-30）**：`##AnalyzeSunGlobe`、
`##AnalyzeRaypath3D` 两个占位与右列点级详情就位（`src/gui/analyze_point_view.{hpp,cpp}`），
全部消费**同一个采纳点文档**。点查询面（executor 的 `kPoint`）绑定所选行字面 faces（R1：零第二
选择状态；引擎侧本就是字面序列查询，`MemberKind::kLiteral`），目标 = `sky_point.dir` 经
`DirToAltAz`（map 坐标输入同一条具名换算）落到引擎 (alt,az) 标签，λ = `map_wavelength_nm`
（0=引擎参考，与 map 共用同一旋钮），档位 = 引擎默认采样 + 45 行 sun grid + `kPointQueryBudgetMs`
= 2000 ms 单源常量（请求体与 executor 选项同读）。点会话 key = selection + sky point + λ；
key 变更**丢弃** adopted 结果（新目标的答案不得留在旧目标名下——AC5 的显示侧淘汰；与 map 的
"旧图锚定天空"不同，点结果没有这种诚实的旧图主张）。采纳后三区联动：右列点级详情块回显引擎
Info（labels/deviation/faces/λ+source/n/tier）、分量行可选（kind/端点/覆盖/积分，含
available_points/total_points 与不可用积分的具名态）、当前样本因素行（ρ、A 与 A/a²、T、J
（`jacobian_available` 时连 singular values）、K=1/(J+eps)、乘积——不可用具名、不加和、不归一；
逐接口透射标注"条件于该光路"）；太阳方向球 = 晶体系 u 球的 Lambert 等面积圆盘（投影锚=该分量
首个 valid 样本，全球入盘、对跖点为缘），fiber 折线只走本分量 valid 样本（无效样本断行、分量
间不连），deviation 网格背景有则画（`SunGridCellColorRgba`，无效格 alpha 0）、无则具名空缺，
权重条 = `factor_product`（`fiber_integral` 的被积量本身），滑杆+播放只写样本索引（AC3 的结构
保证：播放摸不到 `sky_point`）；3D 区 = 名义口径真尺度网格（scene_to_analytic 的 Nominal 规则：
分布取 center——网格即查询所见几何）+ 742.2 恢复的 Contacts/Legs 折线（entry/internal/exit
三色、延伸长度是本 TU 展示约定、contacts 标记），世界/晶体系切换是同一显示变换（pose 旋转），
拒答词表逐名映射 + 待计算具名态。代表轨迹走 executor 的 `kRay` 面（workspace 入口，引擎无
取消契约、µs 级——队列替换即取代），key = 点采纳 id + 分量 + 存储样本序，绘制门 = key 即当前
样本（旧 pose 折线永不冒充——AC4）；单柄有界（一次一个），选择死亡/点换代双杀。特殊态：
outcome=MASS 走点质量臂（方向/分离角/orbit 积分+measure support，无 fiber 无播放）、
deadline/cancelled 部分文档如实横幅、多层 `multi_layer_unsupported` + 指向既有退路文案。
点查询成本（GUI 实测，include_context=0）：C01 ~0.13 s、C03 2.2 s@2s 预算（CLI 的 13 s 墙钟是
survey context 与预算成比例的抛光，GUI 不请求 context）。

**742.7 的交接合同（点检视器的消费面，无需重建）**：点会话 = `analysis.point`
（`PointQuerySession`），轨迹会话 = `analysis.trace`（`RayTraceSession`），显示游标 =
`analysis.point_view`（`PointViewState`：分量/样本/播放/网格开关/晶体系/相机）——三者随
`analysis` 档 per-reason 规则走。请求派生 = `MakePointRequestForKey` / `MakeRayRequestForSample`
（`analyze_point_view.hpp`）；阅读器 = `PointComponentRows` / `PointValidSampleCount|IndexAt` /
`PointFactorLines` / `PointCaliberLines` / `PointMassLines`（纯函数、C reader 之上）；u 球投影 =
`MakeSunGlobeProjector` / `SunGlobeProject`；轨迹折线 = `BuildRayTracePolyline`（只读 742.2 的
contacts/legs，延伸是展示约定）；帧变换 = `RayTracePointToCrystalFrame`。

**742.7 as-built（跨片组合验收，2026-10-31，R2 评审后收口）**：组合证据由十一条集成腿承载
（`test/gui/functional/test_raypath_analysis_panel.cpp`，前四片零重建、零新增 TU）——
`analyze_full_chain_one_session`（一会话连续主链：选类→概览无抢点→双 λ 色散读数→共享取景+显式Refine→真
画布拾取（拾取自身文档诚实读回）→锚定点文档→滑杆→轨迹重键，C readers 钉 2 contacts/3 legs）、
`internal_reflection_trace_from_the_real_consumer`（语料 C03 型 `3-5-6-7` 从真实消费者（点检视
器 3D 区）看见完整合法折线：4 contacts/5 segments，kinds 入射+3 内部+出射；锚点 (38,180)=太阳
偏差 122°，语料反日聚集带，CLI 探针在案）、`analyze_faces_rekey_on_row_switch`（A→B 在飞切换
survey/map/point 全部重键至 B 身份 + λ 旋钮在飞重问 map **和 point**（回参考以读回值为准））、
`new_document_clears_every_analyze_face`（New 清四会话与天空点、executor 闲置；Revert 全保留
零重发——ray 面按值捕获后验证，非引用别名恒真）、
`identity_class_shows_the_mass_arm_and_the_map_answers`（C15 `1-3-6-2` 恒等类跨面：概览恒等臂、
rank-0 图回答、太阳像点查询 MASS 臂零分量无轨迹意图——恒等不造 fiber）、
`refused_class_names_the_refusal_and_keeps_the_witness` / `refused_class_blockades_nothing`
（AC2 首句的 C17 形状，两腿各守一半：`3-1-5-7` 在本场景的 survey 成员路由有限而 δ 轴结构对象
拒答 `slab_crease_touching`——概览拒答臂具名呈现、独立 witness（正贡献事件在档）与 TIR 份额
并存、chromatic 块以引擎原话具名缺席（只影响该项）；独立会话中图回答（kept 993862）、点查询
独立发现（反日带锚点 1 分量）——拒答不封锁任何其他面）、
`scene_edit_follows_the_explicit_accept_contract`（编辑在飞：冻结快照上的查询照常采纳；编辑已
采纳：结果原样保留（显式接受语义）；再 Analyze：选择清空、旧代归属作废（digest 腿的 R6 成文
形状），重选按新 archive 一代回答）、`cancel_survey_button_reaches_the_named_state` /
`cancel_point_button_reaches_the_named_state`（Cancel survey 按钮在 δ 相取消快速回报、具名
kCancelled+latch、变更选择清 latch 再答（经滚动选行——折叠行的直点是静默失败，`SelectRowByDisplay`
助手由此而来）；Cancel point 在排队态撤销（排在前一 survey 之后，窗口确定）且 survey 面不被
株连）、`document_open_clears_every_analyze_face`（文档切换——open 路径的 deserialize 机制——
清全部面与意图，executor 闲置；查询在飞时的撤回尾段是协作式期限形状，不属本腿主张）。池归属
（与 `scripts/test.sh` 两 filter 一致）：real-timing 四条（chain pair + C17 pair——前者排
per-face 队列、后者 survey 尾段负载敏感（有界墙钟类：15 s 期限收敛后 ≈ 期限+余量，负载重时
具名截断），池实测 13/13），fixed-dt 七条（rekey、
new、identity、scene_edit、cancel_survey、cancel_point、document_open，池实测 548/548）。
「关闭」触发器的处置：独立分析浮窗已随 742.3 退役，Analyze 工作区无独立关闭动作（离开分析
上下文=切工作区，covered by 既有 switch 腿 + 本片 rekey 腿的面归属规则），应用级关闭在
gui_test 证据形态之外。「切工作区跨新面」与「会话内 Save/Open」的 covered-by：前者=采纳门键
含 generation + 工作区切换为纯视图不写状态（742.3 as-built 成文）+ rekey 腿的面归属规则，
后者=quick 池 file_ops 既有回归 + 本片 open 腿的 deserialize 机制（Save 的原生对话框同属
hands-on 交接项）。组合级测量（本机 M1 Max、`385fbd2c1`、
kFullyRandomJson、550 参考 λ、16 ms vsync 帧折算）：选类→概览含色散 ~2.3 s、图细化 ~0.5 s、
拾取+点查询 ~0.45 s、轨迹 ~0.05 s、全会话 ~4 s（C03 类 ~4.7 s、C15 ~1.1 s）；A→B 全落定
~7.4 s；Cancel survey 撤回在 δ 相数秒回报。诚实边界（同批钉住）：`kDiscovered` 允许零分量
（离 fiber 目标的空发现是具名空态非缺陷）；太阳对跖点目标是请求级 `kInvalidTarget` 拒答；
池共租下 survey 色散腿可诚实触 15 s 预算（partial 按 execution 分派呈现，概览横幅不变）；
halo 场景（zenith 均布 mean 90）主类路由为快速拒答臂——其 kWaiting 窗口是点击竞态，取消/等待
类腿须选全维场景。**引擎侧观测销账（742 HANDOVER 观测项，2026-10-31 as-built）**：曾观测
`3-1-5-7`（24 成员）的 GUI survey 墙钟不受其 15 s 期限约束（观测 40–100 s，随机器负载漂移）
——彼时 witness/TIR 相的循环不轮询取消令牌。as-built：TIR 相内改为 1024 行/块的「重建→批
求值→分类」流水线（块边界轮询，poll 先于块工作）、λ 相边界拆独立 poll 位、witness 相后段补
边界轮询——查询全程每个「逐项成本 = 一次完整诊断求值」的循环都有协作轮询点；停机 → 腿级
`stop_requested` 全腿拒绝（切相不认前缀）+ 文档级两臂截断注记（命名停在哪条腿）+ 过闸不再起
后续腿。无停机路径字节级零演进：九台语料双二进制 pinned 臂 18/18 字节零、point wire 零
diff、单测 pre-change 金样字节一致。实测：CLI C17 enforcement（budget 5 s）墙钟 5.0–5.4 s
（期限 + ≤0.4 s 余量）；TIR 相本体前后等速（0.73 s，同树受控对照）。两条 C17 腿保持
real-timing 池：负载敏感本性不变，期限收敛后墙钟 ≈ 15 s + 余量（60 s 断言上界 4× 余量），
claim 仍是引擎文档断言。（2026-11-15 修订：survey 默认预算 15000→30000；本段写于旧默认时代，
15 s 期限与「60 s 上界 4× 余量」等数字按当时默认记录，60 s 断言上界对新默认为 2× 余量。）
GUI 边界审计复核随片完成：五个 analyze TU 零 JSON 拼装、概览模型单源双消费、
具名空态是唯一占位形态（`check_policies.py` 全绿）。用户操作与首版能力边界的耐久表述在
`doc/user-manual/06-raypath-analysis{,_zh}.md` §6–§8 与「首版已知限制」节。

**窗口关系与场景同步（2026-09-27 owner 裁定）**：

- **Render / Analyze 是同一窗口下的两个工作区**，顶部标签切换（不是两个独立系统窗口）：共享同一份
  场景文档，状态管理简单，单屏笔记本也放得下。
- **场景变更后自动重算**，成本靠「只有当前显示的工作区在算」控制：
  - 在 Render 工作区改场景时，Analyze 不计算，只标记已过时；切回 Analyze 时再算（惰性）。
  - 在 Analyze 工作区改场景时，沿用 Render 已有的去抖重提交，取消在跑的分析；旧结果变暗保留，
    新结果随增量 MC 逐步收敛后替换。
  - 二期的确定性部分：S² 场与光源无关，改太阳高度只需重新散射（秒级以内）；改晶体 / 光路 /
    波长才重建（面板精度下每条光路约秒级），按「晶体 × 光路 × 波长」缓存。
  - 兜底：单次重算超过阈值时显示进度，旧结果继续可用。

**原型**（D8）：HTML 原型 [`doc/prototypes/analyze-workspace.html`](../prototypes/analyze-workspace.html)
是布局与交互的设计记录：页内小型蒙特卡洛（单波长 n = 1.31，三种晶体、7 条光路），偏折角场 /
fiber / 晶体内光路 / 逐段 Fresnel 能量为真实光线追迹，光路相对强度与机制标签归类为示意，
「Analytic」模式只是用更多样本模拟二期观感。浏览器直接打开即可交互。原型与 ImGui 实现的差异处
（字号、控件手感、像素细节）一律以实现侧为准；D1–D7 的形态不属于自由度。

**仍开放、留给实施时定**（D9，owner：「剩下是细节，启动时确定或第一版做出来后逐步调整」）：

- 1280 宽度下两列各约 290 px，仍偏紧。
- 字号与信息密度要在 ImGui 里验证，HTML 只能看大概。
- 场景全景是否也允许缩放。

> ⛔ **撤销（2026-09-28）**：原第三条「一期（MC）时光路 3D 区是否先显示该光路在当前锥形内的一条
> 代表性 MC 光线」已由 owner 撤销——临时算一条成本极低，不必存；MC 代表光线唯一胜过临时计算的
> 是多次散射链，而 v1（见上方「两期」）不给多层链做 fiber。

### 5.2 (i) 面板的四个机制级升级点

这四项与 (i) 的实现细节绑在一起，正文与各自的触发条件都在
[`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md) §8，这里只列名字：

| 升级点 | 一句话触发条件 |
|---|---|
| GPU 直方图 kernel | 分析已绑定在线光线分配之后，仍有场景在 CPU 池上等待过久，且 GPU 回传 per-ray 记录的代价被证明值得 |
| 密度排序（能量 / 覆盖立体角） | 用户明确反馈「总能量降序」把弥散但总量大的链排到了不该靠前的位置 |
| 列表 → 预览高亮联动 | 用户需要「选中一行就在画面上看到它亮在哪」，而不止是数字；被 Analyze 工作区的光路视图 + 场景全景只读轮廓吸收（§5.1.8） |
| 多段链排除 | filter 模型本身获得跨层链的表达能力 |

⛔ GPU 直方图若将来要做，不得走「恢复 `ReadbackExitRays` 逐记录读回」的路——device-fused 单引擎
有意删掉了它；可行的形状是设备上携带跨层链键 + 设备侧直方图哈希表，Metal / CUDA 各一份外加
parity，是多子任务量级。单核时代（GPU 偏好 server 上分析曾只有 1 个 worker）测得的等待时间不构成
触发证据。

## 6. 共用地基

上面这些方向共享同一块地基，这也是 (i) 先行的另一个回报：

- **完整链 id**：每条光线携带一个跨多次散射层的链 id，经 interning 表逐段约化，
  回答「这条光线走的是哪条完整光路」。
- **专用分析运行**：一次不渲染、只做统计的运行，与渲染提交共用同一份场景编码。
- **CPU 路**：分析运行显式只走 CPU，所以在它上面加 per-ray 数据不必同步改 Metal / CUDA。

选定光路后的三功能（§5.1）另需一块新地基：按晶体 × 光路 × 波长的 S² `D_P` 场（与光源无关，
可缓存）——**这块地基的计算侧与 CLI 消费面均已存在**（2026-10-29 状态）：带求和（模块 B，
API v6）与 u-S² 场层（模块 C 的已发布半集，API v8）都已在 `liblumice_analytic` as-built；其上
的 CLI 消费面全落地（survey / point / probe / report，§5.1.8），typed 结果与 C typed getter 已
合入（PR #547，[`typed-results.md`](../archive/typed-results.md)）。尚未到位的是 GUI 工作区的消费接线
（进行中，§5.1.8），以及模块 C 未发布的那一半（ Jet2 双曲对偶与等值线
求积/轨道产线的进程内半集，`analytic-api.md` §9 条目 16）。计算落点按模块成熟度决定移植时机，
以及两仓按角色划分、共享判据见 §5.1.6。

新方向要做的，是在这块地基上**多带一点东西**：轨迹 + 分段能量要每次命中面的能量（§5.1），
密度排序要每条链的粗天球覆盖，高亮联动要按需回答「这条链落在哪些像素」。(ii) 则是唯一**不**建在
这块地基上的方向——它要的是每桶一张图，这正是地基刻意拆掉的那个维度。

## 7. 延伸阅读

内部文档：

- [`raypath-analysis-panel.md`](../archive/raypath-analysis-panel.md) —— (i) 已交付形态的机制记录
- [`user-manual/06-raypath-analysis_zh.md`](../user-manual/06-raypath-analysis_zh.md) —— 用户手册
- [`gui-custom-spectrum-and-raypath-color.md`](../gui/gui-custom-spectrum-and-raypath-color.md) —— 光路染色（per-ray component 掩码，§4.1 提到的 64 位预算的出处）
- [`raypath-symmetry.md`](raypath-symmetry.md) —— 光路的对称性约化
- [`gui-layout-architecture.md`](../gui/gui-layout-architecture.md) §8 —— 为什么新增的面板级功能必须与画面同屏可见

外部来源：

- [Lumice Integral](https://github.com/LoveDaisy/Lumice-Integral) —— 确定性数值积分渲染器：给定
  光源、出射方向与光路，在晶体姿态集合上积分，不做蒙特卡洛；与 §5.1「不存储、即时算轨迹」直接
  相关。入口：[总览](https://github.com/LoveDaisy/Lumice-Integral/blob/main/docs/overview_zh.md)
  （[English](https://github.com/LoveDaisy/Lumice-Integral/blob/main/docs/overview.md)）；
  §5.1.2 三功能对应表所依据的是它的
  [phase2 文档](https://github.com/LoveDaisy/Lumice-Integral/blob/main/docs/phase2_zh.md)。
- 《现代冰晕研究漫谈》系列（写作工程：[LoveDaisy/ice_halo_notes](https://github.com/LoveDaisy/ice_halo_notes)）：
  - (2) [计算机遍历、搜索、优化](https://zhuanlan.zhihu.com/p/469793197) —— 光路枚举
  - (4) [冰晕模拟仿真的朴素思路](https://zhuanlan.zhihu.com/p/512594144) —— 正向模拟的基本思路
  - (6) [蒙特卡洛 vs. 直接积分](https://zhuanlan.zhihu.com/p/536772578) —— 两种渲染方式的对比，
    Lumice Integral 路线的出发点
