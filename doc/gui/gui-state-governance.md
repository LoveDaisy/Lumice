# 设计：GUI 状态治理（染色 / 仿真前端状态的统一转换模型）

> **Analyze v2 适用边界**：旧 Raypath view/Pose & trace、survey 会话、旧面板字段与旧 GUI 测试的实例是历史记录，
> 不再陈述当前 Analyze 实现。§10 的旧 Analysis 字段表不要求兼容保留；通用 field→tier、文档转换与副本合并规则继续有效。
> 当前工作区/Inspector 所有权见 [v2 交互合同](analyze-interaction-contract.md)。

> 状态：**设计推理 + as-built 治理记录**（2026-07-11 起持续回写）。§1–§7 保留实施前诊断、目标模型与拆解理由；其中 A–D 已落地修复，不得按“当前 bug”读取。§8–§12 记录当前用户默认值、Scene 双投影、面板派生态、视图副本重同步与 UI scale 机制。改动 GUI 状态转换 / 染色 display 通道 / 文档切换重置 / 仿真生命周期显示联动前先读。
> 关联：`doc/gui/gui-preview-lifecycle-architecture.md`（epoch / 四时钟 / I1–I7，本文的 sim 生命周期地基）、`doc/gui/gui-custom-spectrum-and-raypath-color.md` §4.0（re-sim vs display-time 分流铁律，本文形式化的对象）。

## 0. 为什么要这份文档

染色功能落地 GUI 后，人工走查陆续发现一批 bug（改色不刷新、Open 残留旧渲染连修三个错误层、show/hide 闪 Simulating、新增类全类误报 no-match……）。逐个修都能修好，但它们指向同一个系统性坏味道：**前端状态转换逻辑各自散落在多处、各自逻辑难对齐，没有统一 owner**。GUI 越复杂，这种散乱会加速拖死开发。本文是一次专项治理的收敛产物，回答 owner 定的总纲：

> **每一个「用户操作」 → ① 内部状态如何转换？ ② 所有相关显示如何更新？**

## 1. 实施前诊断（一句话）

**`GuiState` 的数据模型是集中的（好）；当时散乱的是“状态转换”，且几乎所有偏离点都聚在 display 通道与 sim 通道的交界处。**

- **sim 生命周期本体治理严整**，是正解样板：`ReconcileSimState` 是生产环境唯一写 `sim_state` 的地方（I2），每帧从 `(run_intent, committed_epoch, snapshot 观测, dirty)` 纯函数派生；业务操作只写这些输入；epoch 栅栏（I1）弃陈旧世代；Immediate 模式 filter/crystal 的 diff-gated 双档 mark 干净。
- **当时的散乱集中在交界**：display 通道与 sim 通道字段割裂、互不重推，且 display-time 操作借用了 re-sim 生命周期原语；§3 保留具体故障链。
- **根因不是缺中心数据结构，而是缺“字段 → 转换档位 → 下游通道”的单一分类。** 当前结构已以 `kFieldTierTable`、structure/display 子类型、frame-tail reconciler 与 effects baseline 收口主要缺口；后续新增字段仍须沿这条分类链登记。

## 2. 两组正交的转换档位（读表前必读）

| 档位 | 语义 | 机制（现状） | 触发者示例 |
|---|---|---|---|
| **T-struct·hard** | 拓扑变，抬 epoch floor 栅栏旧世代的迟到帧；**不清屏**，屏上画面保持到新世代替换（`gui-preview-lifecycle-architecture.md` §7.1） | `MarkStructHardDirty()`（`gui_state.hpp`；前名 `MarkFilterDirty`，被 S4 正名）= MarkDirty + display_epoch_floor=committed_epoch（2026-09-28 前还当场清零 snapshot_intensity / p99_raw_y，已去掉） | 编辑谓词/combine/增删类/增删 ref、filter 结构变、staged filter commit |
| **T-struct·soft** | 配置脏但保留 carry-forward 纹理，旧世代迟到帧不设栅栏 | `MarkDirty()`（gui_state.hpp:693）只置 dirty | 晶体几何/朝向、光谱、layer/prob、sim_resolution |
| **T-display** | 纯显示，即时下发 server，**不 dirty / 不 epoch** | `PushDisplayState`→`LUMICE_SetRaypathColors` | color rgb / visible / solo / z_order / natural_visible / composite mode |
| **T-view** | 视图或应用启动偏好；持久化的 T-view 和 T-display 编辑计入文件未保存 | 不触发模拟；合成曝光同步至 server，启动输入仅播种一次 | lens / fov / view / exposure / background / `entry_edit_preview_style` |
| **T-session** | 会话偏好，不持久、不 dirty、不进 ConfigSnapshot | 直接改字段 | show_composite_preview / color_window_open / trackball / look_at |

**顶栏表达是几何派生，不是状态档位**：New/Open/Save/Colors/Summary/Settings 的图文/纯图标档位仅由实际窗宽、
当前活字体/样式与 UI 倍率的完整最宽需求决定，每帧重算，不进入 `GuiState`、`.lmc`、用户默认值或配置快照。
Run/Stopping、Full Spectrum/Colored、信号告警与 Modified 的转换只更新固定槽内的内容，不能触发同宽换档或推动邻钮。
跨档保留命令身份及打开中的 Save 菜单；该呈现转换不 dirty、不提交、不重跑、不触发查询。
Render/Analyze 的纯文字双格是 T-session 工作区选择：当前格实填选中、点击 no-op，另一格仍只切换工作区，
不把它降格为「窗口是否打开」的徽章。表达与组距合同见 `gui-visual-language.md` §4.8。

**Contribution curve 的 Fit/Full** 是独立 T-session 显示属性（`PointViewState::curve_range_mode`）：
新点采纳/文档重置回 Fit、关开窗口保留、分量切换按当前档重算范围。切档不写共享样本游标、播放或
查询身份；hover 线/点/tooltip 每帧由鼠标和当前曲线派生，不储存第二 selection，不进快照/配置/默认值。
切档只裁左轴四臂窗口；ρ 臂的右轴域由当前分支的有限 log 密度派生，任何档位/交互不改它。

**新点采纳的解释姿态开局（2026-11-25）**：`PointViewState` 记录每文档一次的解释姿态事实
（`interpretive_available/_component/_valid_position/_log_density` 四字段）。采纳边界
（`PumpPointQuery` 的 drain 分支）在既有重置之后读一次 `LUMICE_PathPointGetInterpretivePose`：
available 且索引落在该 component 的有效样本集内时，游标开在该 component 的该 valid-position
（stored→valid 换算纯函数 `PointViewInterpretiveCursorFor`——stored 索引被换算消费，不落视图
字段）；reader 不可用、索引越界或非有效样本时保留 0/0 浏览基线，伴读行具名「本次没有普通密度
解释姿态」，不伪造健康支。伴读开局行消费 component/valid_position 与 log_density 的绝对量级
（同行的 ρ 拼写即解释姿态自己的密度）。**只在采纳帧初始化**——此后手动分支/样本写入不被逐帧
抢回；关开窗口不重读；死亡分支（选择/天空点失效）随重置清零。四字段是纯显示事实，不进查询键、
快照、配置或默认值，不 dirty、不发查询。

**u-globe 的 Fit/Full** 是与曲线档同词汇、不同寿命的独立 T-session 显示属性
（`PointViewState::sun_globe_view_mode`，2026-11-17 反馈片）：Full（默认）以固定晶体系基投影
（中心 +x、up +z，c 轴屏幕竖直），Fit 以分量首个有效样本定心。寿命分叉是刻意设计：新点采纳
**保留** globe 档（姿态窗是浏览面，新点不得悄悄重定心用户钉住的视角），曲线档则重置回 Fit。
分量/样本切换与关开窗口保留；New/成功 Open 随整体文档重置回 Full；Revert 沿既有保留规则。
切档不写共享样本游标、播放或查询身份，不进快照/配置/默认值，不 dirty、不发显示推送。

**Look At 跟随（as-built）**：`GuiState::look_at` 只保存目标（具名方向或真实无目标 `None`）与跟随意图，是 T-session，不是相机姿态的第二份副本，也不从角度反推目标。初始为 `None + unlocked`，None 无可解析方向，不能开启 Lock；控件禁用并提示先选择目标。具名方向、约束与状态转换由 `view_look_at` 单一 owner 解析；`RenderPreviewPanel` 在装配本帧 view 输入之前调用 `UpdateLockedLookAt`，且不受 View 折叠、是否已有纹理或 Run 状态影响。被接受的 `Elevation` / `Azimuth` 编辑与 preview camera drag 先解除 Lock，保留本次输入及旧目标供重锁；`Roll` / `FOV` / zoom 不解除。切到不同 lens 或进入 full-sky 禁用态会解除而不暂停旧锁、仍保留目标。选择 None 只清目标与 Lock、不改相机；`Reset` 还按当前 lens 恢复 FOV/Az/El/Roll。`ResetFrontendState` 对 New / 成功 Open / 有效 Revert 都恢复 `None + unlocked`，不额外覆盖该流程安装或保留的相机；失败或取消的 Open、无快照的 Revert 不调用它，因而不清现有意图。该块不进 `.lmc`、用户默认值或 `ConfigSnapshot`，也不产生 dirty、epoch、display push 或额外 re-sim / 查询；太阳高度本身原有的 sim effect 不变。

**Raypath view 的 Overlays** 沿用窗口 `ImGuiStorage` 显示开关（默认开），统一管理对象、色散和合格
verdict 常驻墨迹；没有 verdict-only 会话开关。profile hover 是逐帧覆写并在答案缺席/关窗时清除的
T-session 瞬态，Overlays 关闭只阻止其地图墨迹，不阻止行反馈。标签避让/紧凑读回与 sky point 暗底笔
纯属本帧显示，不写选点、样本、播放或查询，不进配置/快照/用户默认值；sky point 仍不受 Overlays 控制。

**图层组开关（2026-11-22 图层组修订；2026-11-25 第六组）**：Overlays 总门之外的会话开关共六组
（Support range / Sharp edges / Point images / Caustic representatives / Red-blue shift /
Reflection turns），每组一对 graphics/labels 键（`ov_<group>` / `ov_<group>_l`；Point images 组
另有逐类子键 `ov_points_k_src/_reg/_col`），与总门同一窗口 `ImGuiStorage` 寿命（T-session 显示
偏好：随换类、采纳结果、窗口关开保留，新进程回出厂全开），不进 `.lmc`、导出、`ConfigSnapshot`、
user defaults，不产生 dirty 或查询。storage 键 ID 在地图子窗口的 ID 作用域一次性解析并供弹出区
复用（popup 内 `GetID` 会落入 popup 作用域造成同语义双键分叉——写读永不相遇，此为已验证坑）。
六组开关是纯显示路径：只过滤 overlay cache 已读回的显示事实（`SurveyOverlayFacts`，按采纳身份
重建一次，非每帧/每次开关重建），不触发 survey/map 重算。区域着色子项单列禁用（无载荷，非
开关状态，不占 storage）。

**Caustic representatives 组与呈现聚合（2026-11-25）**：positioned caustic 行（family 臂折叠
代表，`position_available=true` 的 `caustic_edge` 行）从 Point images 组独立为第六组（
`ov_caustic` / `ov_caustic_l`）——挂点像父门会让 Point images 开关埋掉 caustic 层，故为 Point
images 的同级行；T1 臂的同名卡不带天位，走 Sharp edges 弧路径，不受本组开关控制。GUI 显示词汇
把该组 marker 称 `caustic representative`（短标签与图例经单一映射；hover 与对象列表保留原始
`caustic edge` kind 词——引擎 wire kind 不拆）。地图绘制按本帧屏幕坐标聚合不可分辨的中心点
（`GroupOverlayScreenClusters`，完整联结：簇内任意两点距离 ≤ 6 设计像素，链式传递闭包不会合并
成跨弧大簇；确定性：同输入同相机同尺度同分组），每簇提交一个 marker + `×N` 计数（N>1 时；
badge 属复合 marker，不受 labels 位控制），锚在簇内真实代表行的投影点（非平均坐标，±180° 视图
两边缘的可见副本各自成簇）。混合 concluded/refused 来源的簇用保守轮廓形态；聚合是显示派生：
不写文档、不触发查询、不跨帧缓存，簇成员全部来自当帧已读回行。

**内缘对象选择（2026-11-22，817.2）**：`RaypathAnalysisSession` 新增 C01 一等内缘对象的会话选择
（`inner_edge_selected` + `inner_edge_document`（weak，不钉住被替换文档的内存）+ `inner_edge_id` +
`inner_edge_scroll_hint`）：类答案主句的文字入口点击与地图可见弧的静止轻点提交同一选择，绑定
**采纳身份**（adopted 文档句柄 + intent id）——换类、换代、失去文档即读为失效（派生谓词
`InnerEdgeSelectionActive`，无显式清除写点），关开窗口保留。display-session 档位与 profile_row_hover
同级：不持久化、不进 `ConfigSnapshot`/dirty、不写查询与 sky point、不改相机；scroll_hint 是地图
提交方写入、类答案渲染即消费的单读者一次性字段。同族的 `map_canvas_press_owner` 是按压期间的
owner 快照（workspace 帧入口在释放帧先把 `map_press_owner` 归零，释放帧由此快照区分普通按压与
marker/pick/direct-point 占用），地图区写入并读取清除，帧瞬态交互态。选中反馈（弧加粗、
`inner edge — light outside` 读数与向外指示）走选中态读回，不改查询；展开器在选中期间强制展开，
图层双门全关时入口注明「地图未画、选择保留」。

> **Raypath view 的共享相机机制**：唯一合同见 [raypath-view-camera.md](raypath-view-camera.md) §6–8，验证边界见§10。
> map已移除私有圆盘与相机副本互抄；两个画面消费上述T-view的同一有效帧输入，Look At仍由既有owner解析，空主图也reconcile。
> 单一全天空map的计算意图、完成代门与句柄归T-session；原格/frame/前缀是冻结结果，不是live renderer的副本。
> 观察不发查询，显式质量或真实数据身份变化才换计算意图；采纳不auto-Fit、不写相机，窗口开合不拥有结果寿命。
> New/成功Open/新capture按现reset/binding边界清源；Revert/live edit沿原冻结与新鲜度规则。动作/覆盖/标尺/取消规则不在此复制；
> 时间与资源完整签证仍按该合同，不把设计阶段离屏结果当产品成本。共享顶栏不承载新增质量槽。

> `renderer.background`（画面天空色，与 `bg_show` / `bg_path` 的背景照片 overlay 不同）当前是客户端 shader 的 display-time 输入：编辑后立即进入 `PreviewParams::background_color_linear`，不 dirty、不 bump epoch、也不下发 server。它仍由 `ConfigSnapshot::renderer_background` 独立记录，因而 Revert 可以恢复；这说明“纯客户端显示字段”与“是否可被 Revert 撤销”是两个正交维度。

> 关键机制：**auto-commit 只在 kSimulating 下发生**（`main.cpp` 的 live-edit block：`dirty && sim_state==kSimulating` 每 `kCommitIntervalMs` 自动 `DoRun`）。**kModified（kDone+dirty）不会自动重跑**——用户必须手点 Run。

## 3. 历史诊断：用户操作 × 状态转换 × 显示更新

本节记录实施前确认的 A–D 四个偏离及其根因，供解释后续结构为何长成现在这样；**四项均已修复**：display 刷新走 `WakeForRefresh`，完成态由 `RunIntent::kRunCompleted` latch，`ColorClassConfig` 拆成 structure/display 两个子结构，frame-tail reconciler 统一 diff/push，`DoRun` / Revert / backend swap 通过 `InvalidateEffectsBaselines` 强制重推。以下机制描述中的“现象”“漏字段”“不重推”均是 as-was，不是当前行为。

### 偏离 A（历史缺陷，已修）— display-time 颜色操作闪 Simulating / Run→Stop
- **现象**：有限仿真完成后，改颜色 / show-hide / solo / z_order / 切合成模式，Run 按钮瞬间变红 Stop、状态栏闪 "Simulating..."，随即恢复。
- **机制（白盒确认）**：
  1. 有限完成后 `run_intent` **停在 kRunning**（app.cpp 只有 New/Open/Run/Stop 写它，完成不改），`sim_state=kDone` 完全靠每帧"fresh valid COMPLETED 快照"派生——**未 latch**。
  2. display 操作 → `PushDisplayState`（color_window.cpp:84）无条件调 `EnsureRunning` → 内部 `PublishValidReset()`（server_poller.cpp:89）把已发布快照 `valid=false`（此复位本是给**真正重启**防闪烁用）。
  3. 下次 `PollOnce` 重发 valid=true 之前的若干帧，`ReconcileSimState`（app.cpp:952,969）在 kRunning intent 下 `!fresh` → base=`kSimulating`。
  4. poller 醒来重发 COMPLETED → 回 kDone，闪烁结束。
- **双重根因**：(a) display-time 操作借用 re-sim 味原语（EnsureRunning+PublishValidReset）；(b) `valid` 语义重载（"重启待定" vs "显示刷新待定"不分）+ 完成态未 latch，靠 volatile 输入每帧重算。color_window.cpp:79 注释自称 "display-time semantics preserved"，与实际相悖。

### 偏离 B（历史缺陷，已修）— display 通道 vs commit 通道字段割裂（S1）
- commit 通道 `FillColorClasses`（file_io.cpp:1440-1461）发 color/combine/visible/solo/match/mode 但**漏 z_order**；display 通道 `PushDisplayState`（color_window.cpp:52-63）发 color/visible/solo/z_order/mode 但**漏 combine/match**。两通道各按不同字段子集下发同一份 `raypath_color`，靠"都从同一 state 读"维持一致——脆弱。
- **动态后果（偏离 B'）**：`DoRun` 走 commit 通道且不调 `PushDisplayState`，故每次 Run 重建 composite consumer 后 z_order 排序失效，dominant/painter 优先级错乱，直到用户下一次触碰任一颜色控件才恢复。

### 偏离 C（历史缺陷，已修）— Revert 不重推 display 状态（S7）
- `DoRevert`（app.cpp:913-932）只 `ApplyTo` 恢复 GuiState（含 raypath_color）+ `dirty=false`，**无 `PushDisplayState`**。若 revert 掉的是颜色 display 编辑，server 仍持 revert 前的 display 状态，composite 预览要等下一次颜色编辑或 Run 才纠正。

### 偏离 D（历史缺陷，已修）— 结构态与显示态挤在同一结构（S3，是 A–C 的共因）
- `ColorClassConfig`（gui_state.hpp:536-551）把 combine/match（改了要 re-sim）与 color/visible/solo/z_order（纯 display）放同一 struct。字段级路由只能在每个 widget 逐字段手判 → 是"漏推""漏发字段""发错通道"的温床。

### 其它（已固化，供裁定，非本次主线）
- **S2** `show_composite_preview` 双写路径（app.cpp:1021 vs app_panels.cpp:288）违背自声明单写者契约。
- **S4** ~~`MarkFilterDirty` 名不副实~~ **已由 scrum-353.5 落地正名为 `MarkStructHardDirty`**（gui_state.hpp:782），与档位表 T-struct·hard 对齐。
- **S5：signal 缓存按 server/epoch 键控**。`RefreshColorClassSignals`（color_window.cpp）在入口比较 `(server, committed_epoch)`，任一 mismatch 即清 `signal_flags` + `last_poll_time=-1000` 强制立即重 poll，后端切换/epoch 递增不再展示旧信号。文档切换、服务器重建与 Revert 还通过 `ResetPreviewBindings` 清缓存：同一后端、同一世代也可能恢复不同的类槽，不能沿用首帧前的无信号结果。
- **偏离 E（Save 裁定，已落地）**：owner 裁定 = kModified 态 Save 前弹提示（"Run first / Save anyway / Cancel"）——scrum-353.5 落地。Save anyway 保留"存所见"能力，但由用户显式确认；同时**不清 kModified**（保留视觉线索）。
- **偏离 F（Revert 字段范围，已落地）**：~~Revert 恢复的 `renderer` 字段集宽于「什么才算改动」判定集——`ConfigSnapshot::From`/`ApplyTo` 整体拷贝 `RenderConfig`，于是改视角/换镜头/调 FOV 这些**从未点亮过 Revert 按钮**的操作会被 Revert 连带回滚（入不算改动、出算回滚）~~ **已修复**：这组字段的清单现在只声明在 `RenderConfigResimFields`（`gui_state.hpp`）一处，**「什么才算改动」与「Revert 恢复什么」读的是同一个真源**——该类型自己拥有三个方向：`From`（捕获）/ `Matches`（判定，`gui_state_reconcile.cpp::DiffAgainstCommitBaseline` 与 `app.cpp::DoRun` 的 `expect_rebuild` 都调它）/ `ApplyTo`（恢复）。`ConfigSnapshot` 的 Revert 基线字段随之从整份 `RenderConfig` 收窄为 `RenderConfigResimFields renderer_resim`，T-view 字段（lens_type / fov / elevation / azimuth / roll / visible / front）与 `exposure_offset` **结构性地不在基线里**（不是"捕获了但恢复时跳过"，那会让 `From`/`ApplyTo` 不对称），Revert 后保持用户当前实时值。

  ⚠️ 后续补充：「不在 `renderer_resim` 里」与「不在 Revert 基线里」这个等价关系**对 `background` 不成立**。它已从 `RenderConfigResimFields` 移出（改背景色不再算改动、不再触发重跑），但仍在 Revert 基线里——走的是 `ConfigSnapshot::renderer_background` 这个与 `renderer_resim` 并列的独立槽位。`RenderConfigResimFields` 单个类型表达不了这个组合（进了它，捕获/判定/恢复三件事绑在一起），所以第三种处置是「排除出判定、但另开槽位保留 Revert 追踪」。加 `RenderConfig` 字段时的三选一，见 `gui_state.hpp` 该类型上方的注释块。
- **已证伪**：sim_resolution 改动**确实** MarkDirty（app_panels.cpp:726）——非偏离。

## 4. 目标模型与当前落地：三支柱 + 文档重置 owner

无约束最优 = **一切下游 / server 可见态由单一 owner 从 `GuiState` 派生，而非在编辑点命令式推送**。约束（whole-table server push 不能每帧做）剪枝为三支柱；下面同时记录目标与当前落点。

### 支柱 1 — field→tier 分类器（声明式，单源）
每个 `GuiState` 顶层字段由 `kFieldTierTable` 登记一个转换档位，policy gate 检查遗漏 / 重复；染色域进一步把 `ColorClassConfig` 拆成 `ColorClassStructState` 与 `ColorClassDisplayState`，让类型系统区分 re-sim 与 display push。具体字段 diff 仍在 reconciler 中显式书写以保持可读，meta-test 负责让它与 tier 表一致；这不是“所有 widget 已经走一个泛型 dispatch”的过度承诺。

### 支柱 2 — 每通道单一序列化器 + 重推纪律
- commit 通道与 display 通道**都从同一个显示态子结构派生完整 payload** → 字段子集割裂（偏离 B）在结构上不可能。
- **重推纪律（新不变量 I-repush）**：任何改动 committed 显示态或重建 server-side consumer 的操作（`DoRun` / `DoRevert` / 后端切换）都必须重建完整 display 态 → 消偏离 B'（Run 后 z_order）+ 偏离 C（Revert）。
- **T1 落地方式的适用范围（code-review round-1 Minor-1）**：T1（染色域）把 `gui_state_reconcile.cpp` 直接 `#include` 具体 widget 头文件 `color_window.hpp` 来调用其 `PushDisplayState`。单域下这是可接受的最小实现，但**不是**要被 T2/T3 逐域字面复制的模式——若每条 `need_X_push` 通道都让通用 reconciler 反过来 include 对应 widget 头文件，reconciler.cpp 会随迁移域数量线性堆积对所有域 widget 头文件的依赖，违反"widget 依赖 reconciler 抽象、reconciler 不反向依赖 widget"的分层方向。T2 立项前应评估一层轻量的 push-handler 注册/分派抽象（例如按域注册回调，reconciler 只依赖注册表而非具体头文件），再决定是否值得为多域场景引入。

### 支柱 3 — latch 派生态 + display-time 操作禁碰 re-sim/lifecycle 原语
- (a) `PushDisplayState` 唤醒 poller 用**"刷新唤醒"**（不做 `PublishValidReset`，无 valid=false 窗口）——把 `EnsureRunning` 拆成 `WakeForRestart`（带 valid 复位，给真重启）vs `WakeForRefresh`（不带，给 display 刷新）。
- (b) 有限完成后 **latch COMPLETED 边沿**（run_intent kRunning→终态，或 reconcile 记住完成边沿），使单帧 valid=false 不再把 kDone 降级 kSimulating。与 lifecycle 蓝图"完成是电平可观测"一致，加边沿 latch 让 display 刷新惰性。
- 合起来消偏离 A。

### 文档重置 owner（as-built）
`ResetFrontendState(reason)` 已是 New / Open(.lmc±baked) / Open(.json) / Revert 的单一前端重置 owner。它按 reason 重置预览纹理、poller staged、epoch/display 基线、trackball、分析/编辑器会话态等；Revert 只执行其有意的保留子集并通过 `InvalidateEffectsBaselines` 重推显示态。新增文档切换路径必须进入这个 owner，不能重新手写一份重置字段集。

**服务器存在不代表当前文档已运行。** New / 成功 Open 先同步暂停旧 poller，再丢弃已发布的纹理。`committed_epoch != 0` 才表示当前文档在当前服务器上成功提交过渲染；文件自带的配置快照只提供 Revert 基线。首次成功提交前，旧版和互斥 Colors 都不向服务器推送显示设置、不读旧命中信号；提交失败也不恢复旧轮询。迟到的实时帧既不能上传，也不能作为 Retry / Save 的候选。当前渲染的 Stop、Revert 保留原有实时绑定，仍能刷新显示。

**保留画面不等于还能重新合成。** Run Analyze 成功后，服务器推进世代并把渲染消费者替换为直方图消费者。`ObserveConsumer` 在命令返回时读取服务器世代与会话类型，并在轮询时核对；旧渲染观测不能复活绑定，旧分析观测也不能撤销更新的渲染。`LiveCommitConfig()` 只提供仍能推送的渲染配置。原图及其配置保留给切换 RGB / XYZ、曝光与 Revert；完成或停止分析都不会恢复配色推送。再次成功 Run 才能用编辑后的配置合成。

**工作区模式是独立的会话意图**：New 与成功 Open（JSON、blank/baked LMC）在 `app.cpp::ReplaceDocumentState` 这一命令接受边界只将原 `workspace.mode` 带入新状态，然后照常执行上述 reset；不是保留整份 `workspace` 或 `analysis`。旧分析列表、选择、天空点、查询意图和执行器绑定仍随文档清理；分隔比例与分析窗口开合仍按原整体替换规则重置。Revert 不捕获/恢复 mode，保留已采纳分析状态和绑定，只撤回各面 outstanding 查询；没有快照时不执行恢复。未保存提示 Cancel、空路径和加载失败不接受新文档，因此不改模式或旧文档身份。解析器仍从工厂状态解码，不负责会话迁移；mode 不进文档、导出、用户默认值或 `ConfigSnapshot`，冷启动仍为 Render。

### 与既有蓝图自洽
- §5#25 re-sim/display-time 边界 = 支柱 1 的 field→tier 分类器（形式化，不改语义）。
- I2（单一 owner 派生 sim_state）= 支柱 3 所外扩的范式；latch 是 I1（弃陈旧 / 电平触发）的精化（latch COMPLETED 边沿）。
- I5（原子快照）不受影响。

## 5. 固化为门禁 / 测试的不变量

- **I-tier**：每个可编辑字段恰属一个转换档位，由声明表单源决定（新增字段必须登记，否则编译期/门禁失败）。
- **I-serialize**：commit 与 display 两通道从同一显示态子结构派生；新增显示态字段不能只改一条通道（编译期强制）。
- **I-repush**：DoRun / DoRevert / 后端切换后，server 侧 display 态 == GuiState 显示态子结构（端到端 GL 像素回归可钉）。
- **I-display-inert**：display-time 操作不得改变 `sim_state` / `run_intent` / epoch（gui_test 断言：有限完成后 toggle 任一显示态 → sim_state 恒 kDone）。
- **I-reset-complete**：每条文档切换路径都进入 `ResetFrontendState(reason)`，按 reason 重置完整前端集（GL/纹理、poller staged、会话派生态与显示重推基线）。

## 6. 历史实施拆解（T1–T6 均已落地）

下表保留当时的依赖与可观察 AC，解释为什么实现按这个顺序形成；它不是待办。当前落点分别是 `WakeForRefresh` + `RunIntent::kRunCompleted`、`kFieldTierTable`、`ColorClassStructState` / `ColorClassDisplayState`、`InvalidateEffectsBaselines` 与 `ResetFrontendState(reason)`。

| Task | 内容 | AC（可观察，非 proxy） | 依赖 |
|---|---|---|---|
| **T1** 历史最高 ROI 缺陷 | 修偏离 A：display-time 唤醒不闪 Simulating（拆 refresh/restart wake 或 latch COMPLETED） | 有限完成后 toggle visible/solo/color → sim_state 恒 kDone（gui_test 断言 sim_state 本身） | 无 |
| **T2** spec+doc（地基） | 本文 promote 到 doc/ + field→tier 声明表 | doc 落地 + 索引 | 无 |
| **T3** 结构拆分（使能后续） | 拆 ColorClassConfig 结构态/显示态子结构（D）+ 两序列化器共派生显示态子结构（B） | 单序列化器；加字段不能使通道脱同步（编译期）；逐像素等价回归 | T2 |
| **T4** 重推纪律 | DoRun/DoRevert/后端切换重建完整 display 态（B'+C） | Revert 掉颜色编辑后 composite 无需再交互即匹配；Run 后 z_order 即时生效 | T3 |
| **T5** 文档重置 owner（backlog #5） | 单一 ResetFrontendState(reason) 覆盖 New/Open×3/Revert（可选 epoch 递增） | 各路重置完整前端集（GL 像素 + poller staged + display 态） | T3（受益） |
| **T6** 清理/加固（scrum-353.5，已落地） | ✅ MarkFilterDirty→MarkStructHardDirty 正名（S4）、✅ signal cache 按 epoch/server 键控（S5）、✅ 裁定 Save（偏离 E owner 裁定 = 提示需 Run + 用户显式确认 Save anyway）、审计确认无 docking 死状态可删（活功能，a01 优先于 a05） | 各自小 AC，全部收敛 | 收尾 |

历史推荐序：T1→T2→T3→T4→T5→T6；该顺序已经完成，不据此新建任务。

## 7. 反模式警示（历史反复踩过，AC 设计须规避）
- **绿测 ≠ 真行为**：渲染/多状态类 bug 的 AC 必须验实际可观察输出（GL 像素 / sim_state 值 / FBO 抓图），不可断言 CPU 代理标志（`HasTexture()` 曾连续两次假绿到 owner 肉眼才暴露）。
- **同一 bug 连修错误层**：偏离 A/B/C 同源于交界无汇聚点；治理须建汇聚点，不可逐点打补丁。
- **carry-forward / 抗闪烁机制反成陈旧态来源**：改动 display/reset 逻辑时须验证 carry-forward 窗口不泄漏旧帧。

## 8. 用户默认值层（建于本文 §2 的档位表之上）

> 回答另一个总纲："每个可编辑字段是否可以固化为用户个人默认？固化后如何生效、如何回出厂？"这一层不引入新的状态转换档位，而是把 §2 的档位表**复用为资格判定的单一权威**，避免第二份"哪些字段可默认"的手写清单与档位表本身漂移。承载这一层的是顶栏 `ICON_FA_GEAR " Settings"` 按钮打开的 `Settings` 面板（`src/gui/defaults_panel.cpp`，下称"面板"）——它已从一次性的"确认对话框"重构为**纯编辑器**，8.3/8.5 是这次重构落地的两条核心分工，写在这里是因为它们最容易被后人误读。

**2026-12-09 承载位置更新**：字段档位表现在由 `src/presenter/state_tiers.hpp` 承载，
GUI 旧头只转发。字段约束/标签在 `presenter/field_schema`，默认值持久化与 diff/事务在
`presenter/defaults_presenter`，均只消费 `SceneDocument`。Settings 的 snapshot/working 两份文档
和勾选/值基线由 `DefaultsPresenter` 持有；Save 成功才重锚，失败保留待存内容。`GuiState` 的
后端、worker、预览样式应用仍在 `gui/user_defaults.cpp`；它消费与文档相同的一次文件读取，
不会重复报告一份损坏文件。UI scale 的即时预览与显式 Save 持久化仍是两个独立动作。

### 8.1 四个命名空间

| # | 命名空间 | 成员 | 处置 |
|---|----------|------|------|
| ① 单例文档默认 | `FieldTier::kStructSoft` 中的单例字段（`sun` / `sim` / `renderer`） | 进覆盖文件的 GuiState 半区 |
| ② 预设库 | 内置 axis 预设表每个可存储行的全三轴 × type/mean/std 九个面（2026-11-15 起含 Random；都不是 `GuiState` 的顶层字段，落地时机与运行时形态见 8.7） | 进覆盖文件独立的 `presets` 子树，不占用 GuiState 半区的键名空间 |
| ③ app 偏好 | `use_gpu_backend` / `worker_count`（服务器构造属性）、`entry_edit_preview_style`（纯客户端启动输入）；另有不在 GuiState 的 `ui_scale_multiplier` 与 `edit_entry_staged_mode`（Edit Entry 模式偏好，2026-11-24 起标弃用，计划 5.0.0 移除） | 均存于覆盖文件独立的 `app` 根键，不进文档；三个 GuiState 字段各由 tier 行的 `app_preference_eligible` 登记资格，经具名读写函数加载；两个无 GuiState 字段的成员持有进程内 holder，文档替换路径在结构上够不到它们。日志和面板折叠等其他未序列化 view 字段仍不解禁。后端/worker 在新建文档时生效，UI scale 即时应用，预览样式只在进程启动时播种一次，编辑模式偏好**成功 Save 后发布、下一次新开 Edit Entry 时采纳**（已打开的会话不转换，见 §11.4）；共同点是用户的应用偏好而不是晕的场景数据，不要求共同的应用时机。 |
| ④ 集合区 | `FieldTier::kStructHard` 的成员，以及 `kStructSoft` 里被 `kCollectionFields`（`user_defaults.hpp:64`）标记的容器：晶体 / layer / filter / 染色规则 | 排除。这些容器在序列化后的 key path 里携带文档局部下标（如某个数组的第几项），脱离具体文档后这个下标没有意义 |

### Lamp 坐标读写边界

`LampConfig::altitude/distance` 仍是唯一权威灯位，`eye_height` 是随 `.lmc` 保存的工程地面参考（默认 1.6 m，旧文件缺失补默认，不搬动物理场景）。`ReadLampGroundCoordinates` 从它们派生 X、H、E 及离地层界；`EditLampCoordinate` 原子接收单量编辑，按 hypot/atan2 写回。水平距与灯高各固定另一量；眼高编辑保持世界灯位及全部保留层界（含停用边界）；仰角与斜距编辑各固定另一量。极点的 X 精确为 0，眼位重合时保留原方向并由既有几何验证拒绝运行，不修正输入。

主面板、Settings 字段编辑器及 Summary 共用 `field_schema` 的 `ReadFloat/EditFloat`，派生坐标没有可写槽；读回、舍入及坐标偏好切换均不提交。物理模拟与 JSON 仍只消费相对眼高的旧字段，JSON 不携带地面参考。后续 Lamp Scene 应消费世界快照并返回具名、带单位的单量意图，调用此接口，不能回写屏幕格式化数值或自行平移晶层。

`app.lamp_main_coordinates`（`ground` / `eye`）只保存在应用覆盖文件，启动时初始化两处 Lamp 编辑入口共享的进程内显示选择。仅在该键缺失时回读旧 `app.lamp_scene_coordinates`；主键存在但非法时回 `ground`，两键都缺失时也回 `ground`。Settings 仅提供统一的 Lamp startup coordinates，保存只更新下次启动默认值。任一窗口的 Position 同步更新两处表达，不写工程或物理值。关闭工具窗、切换光源和 New/Open/Revert 均不重置选择。选择不进 `SceneDocument`、物理导出、采样身份或 Revert 基线。

Lamp 距离标量由 `field_schema.cpp` 统一声明：Ground distance、Eye distance、Range 使用以米计 `log(1+d)` 的 0–2000 m 拖轨，精确输入保留原物理域，Range=0 表示 Unlimited。高度含负值，保留原近距线性轨道。场景手柄不使用标量映射或加速，仍反解捕获时的几何投影；相机只由显式 Fit/F、复位、缩放、平移和旋转改变，标量编辑不触发自动 Fit。灯或眼出画时空闲底栏提示显式重新框选；手柄悬停和拖动读数/帮助保持优先。

Lamp Scene 的 camera/grid/window/capture 是视图宿主的 T-session，不进文档或快照；关闭保留视角和已提交修改，切 Sun 收起。`ResetLampScene` 在 `ResetFrontendState` 的所有 reason（含 Revert）丢弃 press rollback，不将旧文档写进新文档。唯一跨帧模型副本 `original` 是正在进行的按压事务的撤销值：按下捕获、Esc/宿主消失恢复、松开释放、文档重置直接丢弃；它不是逐帧回写的镜像。`aim_at_observer` 是项目意图，由 `UpdateLampAim` 与 `EditLampCoordinate` 更新有效方向；仅由 FieldSchema 的显式跟随取消编辑将 tilt/局部方位归零（竖直向下），半角和灯位不变；Omni 禁用跟随编辑并保留选择，加载、切光源和关窗不触发此编辑。预设由 `LampBeamPresets` / `ApplyLampBeamPreset` 统一裁定资格与原子修改，不在视图直接写多个字段。物理 JSON 不写跟随意图。

### 8.2 资格判定：从档位表派生，不手写第二份清单

`ResolveDefaultEligibility()`（`user_defaults.hpp:105`）以字段名为输入，在 `kDerivedFieldsExcludeList`（`gui_state_tiers.hpp:128`）与 `kFieldTierTable`（`gui_state_tiers.hpp:48`）这一"治理并集"里查找，返回 `kEligible` / `kIneligible`（附一个具体原因）/ `kUnregistered`（后者只应在字段名打错或漏注册时出现，从不是合法结果）。判定完全由已有的、被 `scripts/check_policies.py` 强制"每个 `GuiState` 顶层字段恰好登记一处"的档位表推导，本层没有再引入任何手写字段名列表——新增一个 `GuiState` 字段时，它的默认值资格随档位表的登记自动确定，不需要在这里同步第二处。

⚠️ **两个 bit 各答一个问题，不得互相借用。** `ResolveDefaultEligibility` 曾在 `kStructSoft` 分支上读 `auto_diff_excluded` 来把 `use_gpu_backend` 判为不可默认——那是**代理量**：`auto_diff_excluded` 回答的是"`ReconcileGuiEffects` 要不要从这个字段自动派生效果"，与"这个字段能不能存成个人默认"无关，两者的成员集合当时恰好重合而已（一个登记在别的档位上的 app 偏好会从它下面径直走过去）。现在两个问题分居 `FieldTierEntry` 的两个位：`auto_diff_excluded` 只管 reconciler；`app_preference_eligible` 只回答"这个字段有没有属于自己的个人默认通道（`app` 根键）"。`ResolveDefaultEligibility` 不再读前者，而后者的读者是把 `ResetIneligibleScalarFields()` 钉在档位表上的那道覆盖闸（`kIneligibleScalarResetFieldCount`）。

`ResolveDefaultEligibility` 的返回值回答**能不能**存，不回答**存在文件的哪一半**——通道由字段自己那一行的 `app_preference_eligible` 决定，没有任何写入路径去消费这个返回值来选通道。

### 8.3 行的存在性是生成式，行的编辑器是注册式（分工写死，否则后人会读成 D3 被推翻）

面板"这个 key 值得展示成一行"与"这一行怎么编辑"来自两条独立的权威，必须分开理解：

- **行的存在性 = 生成式。** 面板要展示的行集合，来自对"当前 `GuiState`"与"当前生效默认（工厂值 + 已保存覆盖）"两份 `SerializeGuiStateJson` 输出做 JSON 树 walk-and-diff（`BuildDefaultDiffRows`，`defaults_diff.hpp:113`——面板用的正是这个带显式 overlay 文档的重载）。没有任何手写的、按字段名枚举的表：新增一个序列化字段，零改动即可出现在面板里，这条纪律与 8.2 的资格判定共享同一个道理（单一权威推导，不手写第二份清单）。
- **行的编辑器 = 注册式。** 一行画成滑条还是取色器、定义域是什么、当前是否可编辑，来自一张显式登记表（`FieldEditorEntry`，`field_editor_registry.hpp:111`），以**序列化键路径**（如 `"overlay_grid_color"`）而非 C++ 字段名（`grid_color`）为键——42 个可编辑叶子里有 18 个两者不同名。控件的形状不能从一个 JSON 叶子反推：`"0.3"` 说不出它是 `[0,1]` 里的 alpha、一个概率，还是一个角度。查表用 `FindFieldEditor()`（`field_editor_registry.hpp:126`），未注册返回 `nullptr`——这是设计好的合法答案，面板把它渲染成**只读**并在视觉上说明原因，而不是退化成一个通用输入框（后者会接受真实控件本会拒绝的值，比什么都不显示更有害）。

  405 的 D3（"编辑器只能注册，不能从 JSON 叶子派生"）**没有被推翻**：它一直管的是编辑器这一半，这次重构只是新增了存在性那一半的生成式做法，并第一次把两者在同一份文档里并列写清楚——不写清楚的代价，是后人看见"存在性是生成的"就顺势以为"编辑器现在也可以是生成的"。

- **注册式的区域现在有两个，`presets` 与 `app`，两者对生成式 walk 都是隐形的。** 面板里除了 §2 那张生成式的设置列表，还有两块**不由 walk 产出**的区域：§1 预设库（`presets` 根键，命名空间 ②）与 §app 应用偏好（`app` 根键，命名空间 ③）。它们隐形的机制是同一条，且是结构性的而非约定：`SerializeGuiStateJson` 从不产出这两个根键，`BuildDefaultDiffRows` 遍历的正是那份序列化输出的键集合，因此这两棵子树没有机会成为一行。反过来说，**存在这两个根键下的字段，只能经它们各自的 `ReadXFromDoc` / `WriteXToDoc` / `EraseXFromDoc` 原语读写**——这也是"文档半区绝不能决定 `use_gpu_backend`（以及后来的 `worker_count`）"从一条纪律变成一条机制的地方。

  **第三个 GuiState-backed app 成员加入后的重评估**：保留具名 `Read/Write/Erase*FromDoc`、reset/apply 显式接线与覆盖测试，不引入通用 registry。预览样式是启动 view 输入，后端/worker 是服务器构造输入，UI scale 则不在 GuiState；统一成泛型 apply 容易掩盖应用时机边界。`kIneligibleScalarResetFieldCount = 3` 与逐成员 composition 链一起约束登记、重置及解析，不把改计数本身当作接线证据。

  **准入边界**：非场景数据只是必要条件，不是自动解禁依据。每个新增成员仍须有明确的用户配置诉求，单独确认应用时机并在 tier 行显式授权；日志与折叠等未授权字段不会因为同属应用状态而自动获得存储资格。

  **Entry Edit 启动样式**：`app.entry_edit_preview_style` 存四值索引（Wireframe / Hidden Line / X-Ray / Shaded）；缺键、错类型或越界回 Hidden Line，拒绝发生在整数窄化之前，且不影响其他覆盖。Settings 编辑 `g_copy_doc`，Save 才落盘，Close/X 不保存；显式选择 Hidden Line 仍存键，`Factory` 只在副本删除该键，Save 后下次启动回工厂。`Custom/Factory` 显示工作副本来源，`session` 显示当前样式，两个值可不同。既有 `Reset all my defaults` 仅清文档默认勾选，不影响 app 偏好或预设库。

  这张注册表也是主 UI 与面板收敛到"同一份权威"的落地方式：主 UI 里所有绑定到已注册字段的滑条调用点（`app_panels.cpp` 的 View / Display / Overlay 与 `panels.cpp` 的 Sun / Simulation，共 16 处）都改读同一个 `ConstraintFor()`（`field_editor_registry.hpp:137`），不再各自持有一份边界字面量——改一处，主 UI 与面板同时移动（`main-ui-constraint-registry` / 408.8 落地；其 AC3 的红态探针证明了这一点：故意改错某个约束的边界，主 UI 与表格单元格在同一次改动、同一帧一起偏移）。

  **as-built 更新（2026-11-23）：applicability 闸回到双腿形态。** PR #592（v4.7.6）的 settings 面板放开被发现在面板之外越界：8 组主界面控件（Rays(M)@infinite、Roll@Globe、Front@full-sky/Globe、display mode@Print、Show 与背景变换@print·B-R·无图·Show 关、overlay/marker 色板@Print、Visibility@full-sky）被连带改成 note 形态。owner 当日裁决：「默认全放开」仅指 settings 面板内可调节的条目，「当前模式不适用的控件应禁用」——8 组在 registry 单点恢复 ≤v4.7.5 的条件禁用态（`enabled=false` + 历史 disabled_reason），settings 格经同一 constraint 同步回灰。恢复后 `enabled=false` 覆盖两条腿：写者保护（full-sky 下的视角角，帧循环会改写）与模式门控（上述 8 组，当前模式不消费）；note 形态仅保留在裁决明示的面板内适用项（地面/纸色两行、`globe_back_fade`、aspect 方向）——`inactive_note` 不是「inert 即可编辑」的普适承诺。历史背景：v4.7.5 的这些键本就是禁用闸，放开是 2026-11-15 总裁决在「数据完整性」框架下的默认结果，该框架未称量「模式指意」维度；本条记录即其勘误。

  **`sim.ray_allocation` 是仓库里第一个"只在 Settings 可编辑"的文档字段**（`hide-ray-allocation-checkbox`
  chore）：注册表里的 `FieldEditorEntry` 照常存在（`field_editor_registry.cpp:523`，`BoolField`），
  但主面板（`panels.cpp`）不再有任何控件绑定同一个字段——上面两段说的"存在性/编辑器双权威"第一次
  出现了一个只被后者覆盖、完全不被主 UI 触达的字段。这是 owner 有意的选择，不是注册表漏掉了主 UI 那一
  半：字段本身仍是文档字段（`.lmc` / 导出 JSON / C-API 三条 seam 都不动），GUI 文档默认仍是
  `adaptive`。接受的代价——载入一份带 `"proportional"` 的历史文档时，主面板不会有任何提示（用户只能
  去 Settings 的 Current value 列才看得到）；但这只影响噪声在各晶体间的分布，不影响期望图像，且随时
  可在 Settings 里改回来，是可逆的。

### 8.4 覆盖文件即"残缺的 GuiState 文档"

覆盖文件的 GuiState 半区不是一种新格式：它就是一份省略了大多数 key 的 `SerializeGuiStateJson` 输出，读取时复用既有的反序列化器——后者本就是"缺 key = 走工厂值"的语义。应用时先把工厂 `GuiState{}` 序列化、再用覆盖文档做 JSON merge-patch、最后整体反序列化回 `GuiState`，即"工厂值 + 用户已存的键"，而不是把用户文档合并进调用方当时手上那份可能已被污染的状态。字段级类型错误会让整份覆盖被丢弃（而不是部分应用半份），这条设计取舍见 8.6 I3。

### 8.5 副本模型：面板是编辑器，不是文件的实时视图

面板打开时只读一次覆盖文件（`OpenDefaultsPanel()`，`defaults_panel.cpp:856`），产出两份文档：

- `g_snapshot_doc`——打开那一刻磁盘上的样子，整个会话内**冻结不变**。面板对"这个 key 来自哪里"（Source 列）、"它的生效默认是什么"、"复选框的起始状态"这些判断，全部锚定在这一份上，不随会话内的编辑而移动。
- `g_copy_doc`——按下 Save 此刻会写盘的内容。预设与 app 偏好的控件直接改它；主表的复选框把意图表达成一个选中集合，只在 Save 时一次性折进这份副本（`CommitCopy()`，经 `WriteActiveOverlayDoc()` 写盘）。

一切编辑——勾选/取消勾选、单元格内改值、Reset all——都只改这份工作副本；覆盖文件本身在按下 Save 之前**不会被写入一个字节**；关闭面板（Close / 标题栏 X / Esc）不写盘，直接丢弃这份副本。这是**单一提交点**：405.x 时代 Revert / Reset 曾经点击即写盘、Save 另外再提交一次，导致"点了 Reset all，面板看起来什么都没变——那 Save 现在到底会不会带上这次 Reset"从屏幕上根本看不出答案；副本模型把提交点收成一个，这个问题不复存在。

对应地，判据从"当前 GUI 值 vs 生效默认"改写为**"副本 vs 磁盘"**：`RowWouldChangeOnSave()`（`defaults_diff.hpp:150`）比较的是"按当前复选框状态，Save 会写出什么"与"磁盘上现在有什么"——这与"Differs from factory"（当前值 vs 出厂值）、"Edited this session"（复选框 vs 打开时的复选框）是三个独立的问题，互不可替代，三者的区分正是这次重构要解决的混淆本身。

**§2/§3 互斥完备不变量退休。** 405 时代面板分两节——§2"待采纳的改动"、§3"其余条目"——任何"当前值 ≠ 生效默认"的字段必然落在其中恰好一节，这条完备性是当时的一条固化不变量。两节合并成一张统一列表（408.3）之后，面板只有一张表、每行一个复选框，语义统一为"这个 key 是否在我的默认里"；"这行属于哪一节"这个问题连提出的位置都没有了，所以这条不变量不是被违反，而是**随它所描述的结构一起退休**——记在这里是为了不让后人在读旧 PR 时，以为两节的完备性今天仍然是判据。

### 8.6 五条不变量

- **I1 — 个人默认只影响"新建"，绝不改写已加载文件里已有的值。** 生效路径只有一条：`MakeNewDocumentState()`（`user_defaults.cpp:554`）的返回值被真正保留下来。`DoNew()`（`app.cpp:717`）走的是这条路径。`.lmc` 二进制加载完全不调用 `MakeNewDocumentState()`，直接把文件内容读入现有状态。CLI JSON 导入（`DoOpen()` 的 `.json` 分支，`app.cpp:628`）表面上也调用了 `MakeNewDocumentState()`，但随后的 `DeserializeFromJson()` 以整体赋值 `state = GuiState{}`（`file_io.cpp:1727`）覆盖掉这次调用的返回值，个人默认值在这条路径上因此不生效——调用点因此显式丢弃该次调用产生的降级计数，避免它被误报成"这次加载丢失了个人默认"。三条路径的净效果一致：打开一份已有文件，永远只看到文件自己写的值或工厂值，看不到别人机器上的个人默认。
- **I2 — 来源可见 + 一键回出厂。** 面板的一行同时给出来源与去留：Source 列基于 `g_snapshot_doc`（打开时磁盘上是否有这个 key）显示"Mine" / "Factory"，复选框表达"这个 key 是否在我的默认里"。撤销一条 = 取消勾选；一次性回到出厂 = "Reset all my defaults"，效果是清空整个勾选集合。两者都只改工作副本，真正回出厂只在随后按下 Save 时生效（8.5 的单一提交点）——不再有 405.x 那种点击即写盘的单行 Revert 按钮，来源可见与回出厂共享同一套"勾选 + Save"机制，不再是两条并列的控件路径。
- **I3 — schema 降级不炸，且留痕。** 覆盖文件比使用者自己保存的项目文件更新周期更松散，几乎必然经历字段增删。文件整体不可解析、字段类型不符、预设覆盖值非数字或非有限、覆盖值越界被 clamp，都归入同一个降级计数 + 说明列表通道，而不是分散成若干条各写各的警告——同一类失效只在一处可查。
- **I4 — 测试必须能与开发者本机的个人默认隔离。** `--user-config <dir>` / `--no-user-config` 是显式 CLI 开关而非环境变量（用户可见行为不能只靠 env 漂移），GUI 交互式二进制与测试二进制对"什么都不传"时的默认值不同：交互式默认自动探测 OS 用户配置目录，测试二进制默认禁用，从而参考图比对与本机个人默认解耦。
- **I5 — 覆盖文件位置遵循各平台的用户级配置目录约定**（Windows `%APPDATA%`、macOS `~/Library/Application Support`、Linux `$XDG_CONFIG_HOME` 或回退 `~/.config`），而不是与可执行文件同目录（只读安装 / 多用户机器下后者不可写或跨用户共享）。GUI 原先无条件写在 `$HOME` 下的日志文件一并收编到同一目录。

### 8.7 预设库覆盖值的定案：约束在既有分类器容差域内，不引入身份机制

用户可以覆盖内置 axis 预设（如常用的那几个）的 zenith std，但覆盖值被约束在该预设分类判据既有的容差域内；越界时 clamp 到边界并显式提示，判据本身零改动。这意味着"覆盖一个预设"的可调面很窄——分类判据对均值与方位角分布的约束比这更紧，所以设计上不应在 UI 上暗示可调面比这更宽。这一定案的前提是：触发需求的方向是"往判据合法域内部调紧"而非"越界调宽"；若未来出现真实的越界诉求，需要重新评估是否值得为其引入更重的身份携带机制。

**as-built（2026-09-20）**：可调面从 1 个变为 2 个——zenith std 之外，zenith **type** 也可覆盖（`presets.axis.<name>.zenith_type`，`src/gui/user_defaults.cpp`），但仍严格落在本节的前提之内：combo 只列出分类器本来就把该预设归入的那一族（`IsAcceptedZenithType`，`src/gui/axis_presets.hpp`——Column/Plate/Parry 用 `IsGaussLike`，Lowitz 用 `IsLowitzZenithType`），`ClassifyAxisPreset` 与其容差常量零改动，这一点由「每个可调预设 × 接受集内每个 type 仍归到同一预设」的机械矩阵测试（`test_user_defaults.cpp` 的 `preset_identity_survives_type_retuning`）钉住。两个面是**平行独立**的一对读写族而非一个泛化接口：std 是连续量、越界 clamp；type 是离散集合、越界没有"最近的合法值"，只能整体拒绝退回工厂 type——这个不对称是设计而非遗漏。type 切换不改变 std 的 clamp 域（clamp 不看 type），所以 Plate 换成 uniform 也到不了会被误判成 Random 的 `IsFullUniform360` 特例，同一测试文件里有回归钉子。

**as-built 更新（2026-11-15，覆盖前者）**：本节开头的定案（约束在容差域内、越界 clamp）随 sticky 标签任务退役——覆盖值自那时起 verbatim 存储，越出预设常见域是普通状态，由晶体上的 out-of-domain badge 报告，不再 clamp；本节前提里担心的「覆盖后仍被识别为该预设」也不再是存储闸（badge 承担报告义务）。defaults 面板放开任务把可调面从 zenith 两面扩到**每个可存储预设（含 Random）的全三轴 × type/mean/std 九个面**（键名 `<axis>_type` / `<axis>_mean` / `<axis>_std`；旧文件缺新增键回退工厂定义），面板 §1 九格全部实时可编辑，chip 载入与 Reset All 经 `EffectiveAxisPresetDist` 解析全三轴有效定义。仅存的拒绝仍是 sanity 层：非有限数值、未知 type 拼写（各记一条降级 notice）。`IsAcceptedZenithType` 与 `ClassifyAxisPreset` 保留为 badge oracle 与测试 oracle（生产写路不再消费）。

### 8.8 与 `ConfigSnapshot` / Revert baseline 的边界

`GuiState::ConfigSnapshot`（`gui_state.hpp:1101`）只覆盖七个配置字段（晶体 / filter / layer / `sun` / `sim` / `renderer_resim` / 染色规则），其中没有任何一个**顶层字段**登记为 `FieldTier::kView`——而本层的默认值候选恰恰以 `kView` 为主力（`bg_*` / `show_*` / 各类颜色与 alpha / 面板折叠态）。

⚠️ "没有 `kView` 顶层字段"本身不等于"没有视图性的设置"，因为档位登记在**顶层字段**这一粒度上（`renderer` 整体登记为 `kStructSoft`，`gui_state_tiers.hpp`），一个顶层字段内部的成员不会单独出现在那份七项清单里。但对 `renderer` 这一项，答案现在是明确的：快照存的是 `RenderConfigResimFields renderer_resim` **外加一个 `float renderer_background[3]` 独立槽位**，而**不是**整份 `RenderConfig`，镜头 / fov / elevation / azimuth / roll / visible / front 与 `exposure_offset` 结构性地不在快照里，Revert 不覆盖它们；`background` 则相反——不在 `renderer_resim` 里（改它不算改动）却在快照里（Revert 要撤销它），见 §3 偏离 F 的补充。「Revert 应当覆盖哪些字段」这个语义问题已有答案且只有一个真源——`RenderConfigResimFields`，见 §3 偏离 F。

默认值层复用的是 `ConfigSnapshot` 背后"两份状态结构化 diff、按需派生效果"的**模式**，但不能复用其 struct：两者覆盖的字段集合不同，把默认值的 diff 引擎强行套进 `ConfigSnapshot` 会连带改动 Revert 语义。

### 8.9 覆盖文件的版本戳：只记录，不迁移，不设闸

覆盖文件带一个根级 `defaults_schema_version`（整数，当前 1），由**唯一写入方** `WriteUserDefaultsFile`（`user_defaults.cpp`）在写盘那一刻盖上——不是 diff 行、不由面板决定、调用方自带的值会被覆盖。所以"哪条路径写的文件"这个问题不存在：`src/` 下经 `WriteActiveOverlayDoc` 的那唯一一条生产路径必然带戳，这条单点约束本身由 `scripts/check_policies.py` 的 `user-defaults-single-write-path` 机械守着。

**它记录，但不裁决。** 加载路径上没有任何分支读它做决定：戳缺失 → 静默按正常文件加载（这是版本戳出现之前的所有存量文件，给它们记一条降级警告等于让每个老用户升级后白吃一条提示，与 §8.6 I3 想留痕的那类真实失效不是一回事）；戳的形态非法（字符串 / 负数 / 0 / 小数 / null）→ 等同缺失，但记一条 notice，因为文件对自己说了一句不可能为真的话；戳比当前构建**新** → 记一条 notice，**其余键照常全部生效**。

最后这条是本节与 `.lmc` 策略的分水岭，也是这个设计最容易被"顺手加固"改错的地方。`.lmc` 的 `IsReadableLmcVersion` 是硬闸——一份读不全的整份文档不该假装能忠实显示，那是对的。覆盖文件的结构恰好相反：它是一袋各自独立、每个都已有"不存在即取工厂值"回退的提示（§8.4），因为其中一个键来自未来就拒掉整袋，比"忽略不认识的键、其余照常工作"这个**它今天已有的行为**更差。真实场景就摆在这里：用户从 release 页下载多个版本来回切换，跑一次新版再退回旧版，一道闸会让旧版拒掉他全部个人默认值。⇒ **任何情况下都不得因为版本号而拒绝或降级加载整份覆盖文件。**

那它现在有什么用？现在没有，将来才有——而这正是它必须先写进存量文件的原因。本仓库既有的迁移触发器全是**数据形态**而不是版本号（如 `MigrateLegacyRaypathCommaConnector` 每次 load 无条件按文本判别，`raypath_segments.hpp`），键存在性与值形态能覆盖绝大多数变更。它们覆盖不了的恰好是一格：键名没变、值没变、**语义**变了。`presets.axis.*` 存的是裸 zenith std，含义依赖 `ClassifyAxisPreset` 的阈值常量——那两个常量哪天挪动，存量文件里的值就会静默映射到另一个预设，任何形态判别都看不出来。判别位必须在那次变更**之前**就在文件里，所以它今天先写，等有人需要时再读。

⚠️ **与 `kGuiStateSchemaVersion`（`file_io.hpp`，`.lmc` / GuiState payload 的版本）是两个独立计数器，故意不对齐，不得假设二者同步、也不得为了"看起来整齐"把其中一个重新编号。** 两者的键空间**重叠但不相等**：`presets.*` 是覆盖文件独有，`layers` 是 `.lmc` 独有且被覆盖文件整个排除（`kDiffEngineExcludedRootKeys`）——`.lmc` 至今 v1→v4 四次变更全部发生在 `layers` 底下，即覆盖文件的键空间零变更历史。共用一个计数器意味着任何一侧的语义变更都推高另一侧从未变过的数，制造"版本号涨了但其实什么都没变"的噪音。反过来，当一个**两边都能承载**的字段（`layers` 之外的某个 GuiState 序列化键）语义变了，两个计数器都要评估。这条告诫在两处常量旁各写了一遍——只写一处等于没写，改另一处的人看不见。

两条与文件形态相关的连带约束：

- **`schema_version` 与 `defaults_schema_version` 是两个键，不是一个。** 前者是 `SerializeGuiStateJson` 的输出里本来就有的根键（因此被 `kDiffEngineExcludedRootKeys` 排除在 diff 行之外），后者是覆盖文件自己的。同名复用会让同一份合并文档里一个键承载两种含义，打开文件的人无从区分。另外，`ApplyUserDefaultsOverlay` 的 merge 是 `merge_patch`，磁盘文档里任何与工厂文档同名的根键都会覆盖合并结果里的那个（值为 `null` 时更是直接**删除**该键）——所以 `BuildMergedOverlayDocument` 在 merge 之后无条件把 `schema_version` 回写成当前构建值：喂给反序列化器的那份文档描述的是**它自己**，不是它读过的文件。今天无害（反序列化器不读它），它咬人的那天正是版本号开始被用上的那天。`SerializeGuiStateJson` 还写第三个非字段根键 `app_version`（写盘那个构建的产品版本，`LUMICE_GetVersionString()`，纯来源戳）：同样进 `kDiffEngineExcludedRootKeys`，但**不做**这种 merge 之后的回写——它不参与任何分派、反序列化器永远不读，合并文档里这个键取谁的值都不可观察，防御要等有已证实的代价才立（把它当分派键的那天，再加那一行）。
- **"只含一个版本戳"必须继续读作"没有个人默认值"。** 用户把所有默认值都改回出厂值后，文件从 `{}` 变成只剩这一个键。任何回答"这个用户有没有个人默认值"的判断都不得因此翻面——今天这样的判断只有 `ApplyUserDefaultsOverlay` 的早退一处，它按键名忽略版本戳。

### 8.10 用户配置只由**显式 Save** 写入——本仓库没有任何"记住上次选择"的粘滞机制

这条模型事实此前散落在三处代码注释里，从未整体写下来过，导致每次讨论"某个开关能不能记住"时都要重新推一遍。落盘为一句话：

- **写入方唯一，且只在用户按下 Save 时执行。** `WriteUserDefaultsFile` 的唯一调用者是 `WriteActiveOverlayDoc`，后者的唯一生产调用点是 `Settings` 面板的 `CommitCopy()`（即 Save 按钮）。这条单点约束由 `scripts/check_policies.py` 的 `user-defaults-single-write-path` 机械守着，不是靠纪律。
- **ImGui 自己的持久化被主动关闭。** `src/gui/main.cpp` 把 `io.IniFilename` 置空，所以窗口位置、折叠态、表格列宽这些 ImGui 默认会写进 `imgui.ini` 的东西一律不落盘。
- ⇒ **没有任何 GUI 开关会因为"你上次是这么选的"而自己被记住。** 一个开关要变成个人默认，必须有人为它建一条显式通道（命名空间 ①/②/③ 之一），并让用户在面板里按下 Save。

这不是缺陷，是有意的：粘滞会让"这台机器为什么和那台机器表现不一样"变成一个没有痕迹可查的问题——与 `doc/env-var-policy.md` 拒绝用环境变量承载用户可见行为开关，是同一条理由。新增一个"记住这个选择"的诉求时，答案永远是"给它一条显式通道 + 面板里的一行"，不是"在某处偷偷写下来"。

---

## 9. 同一份 GuiState 的两个 Scene 编码投影（`kSimCommit` vs `kJsonExport`）

§2 的档位表回答「一个字段的改动该走哪条通道」。本节回答一个正交的问题：**同一份 `GuiState`
被编码成 `LUMICE_Scene` 时，有两个消费者，而它们要的不是同一张图。**

### 9.1 机制

`BuildScene(state, intent)`（`src/gui/file_io.cpp`）是 GUI 侧**唯一**的 core-config 产出点：
仿真提交与「Export Config JSON」都经它。两个 intent：

| intent | 消费者 | 它在回答的问题 | 不变式 |
|---|---|---|---|
| `kSimCommit` | `LUMICE_CommitScene`，喂给仿真 | 「core 要产一张什么样的**纹理**，供预览 shader 重投影？」 | 恒为 dual equal-area / fov 180 / `visible=full` / 黑背景的全天纹理，**独立于每一个视图设置**。用户的 lens/fov/view/visible/background 是显示期的 shader uniform（`RefreshPreviewParams` → `preview_renderer.cpp`），推进仿真会把天空裁剪并重投影两次 |
| `kJsonExport` | `LUMICE_SceneToJson`，落盘给 CLI | 「要告诉 CLI 什么，它才能画出屏幕上这张**成品图**？」 | 逐字段描述用户当下所见 |

⚠️ **这两条臂必须分叉，这是设计不是缺陷。** 曾经它们共用同一份 `LUMICE_RenderParam`、只有
`intensity_factor` 按 intent 分叉，于是导出的 config 是「GUI 内部仿真策略」的誊本而不是画面的
描述：用户看 linear/55° 得到一份 dual equal-area 全天配置，而 `grid.horizon` 不只是被丢弃、
而是被**写反**（导出的图会画一条用户明确关掉的地平线）。

⭐ 那时 `src/gui/file_io.hpp` 的注释把共用写成优点——「export 与 simulation 因此不可能漂移，
因为两者经同一个 `LUMICE_Scene` 编码」。**那句话字面为真，而且正是它保证了导出的东西描述的是
内部策略参数、不是用户所见。** 共用一个 struct 让「`lens_type` 对两条臂是不是同一个意思」这个
歧义**无法在类型上表达**，于是它静默按其中一个意思固化了四年。⇒ 一般化的判据：
**任何「两条路共用一个编码器、只在个别字段上分叉」的结构，都要问：不分叉的那些字段，
对两条路是不是同一个意思？**

（反面对照：`raypath_color_mode` 同样是显示层字段却从不出问题，因为它走独立的
`LUMICE_SceneSetColorMode` 不经过那份共用 struct。判据指向的是**那个共用结构**，
不是「显示层」这个属性。）

### 9.2 分叉面清单（权威源在测试里，本表是它的说明）

机械权威是 `test/composition-correctness/gui/test_scene_commit_chain.cpp` 的 `kDivergingKeys`
与用例 `IntentionalDivergenceFieldsMatchDocumentedSet`：把清单内的键从两份文档里 erase 掉，
**其余必须逐字段全等**。所以它同时守两个方向——清单内允许不同，**清单外意外分叉会红**。

| 键 | 为何分叉 |
|---|---|
| `intensity_factor` | 显示期 EV vs 烤进配置（commit 臂须留 `1.0`，否则重跑时手动 EV 被叠两次；export 臂须烤 `2^exposure_offset`） |
| `lens` | 投影 + fov：固定纹理 vs 用户的取景 |
| `view` | 相机角：全零 vs 用户的 |
| `visible` | 半球裁剪：恒 `full` vs 用户的 |
| `background` | 显示期合成 vs CLI 烤进图里 |
| `tone` / `paper` | commit 请求纹理，保持 screen 和零值纸色。export 写用户选择的色调和纸色。 |
| `resolution` | 2:1 纹理 vs 用户的画幅 |
| `overlap` | 双鱼眼重叠带：commit 臂写 `kDualFisheyeOverlap`（预览 shader 靠它在源**纹理**的两半球拼缝上混合）vs export 臂写 `0`（屏幕上那张画的双鱼眼目标投影 `dualFisheyeInverse` 每盘恰好一个半球，根本没有重叠带；带着它导出会让 CLI 把每个盘画大 4%，地平线缩进盘沿十几像素——用户从没看过那张画）。加入理由见 §9.4 |
| `front` | 独立于 `visible` 的前半球裁剪。commit 请求完整纹理，恒关。预览和 export 都取 `EffectiveFrontForLens`，全景镜头和 Globe 下关闭，其他镜头取保存的开关。启用时仍可导出。 |
| `globe_back_fade` | globe 背面渐隐范围：commit 臂恒 `0`（纹理是双等面积、本就忽略该字段；预览 shader 在显示期经 `u_globe_back_fade` 自己施加）vs export 臂写用户的值（CLI 的 globe 前向投影按同一权重 `lm_proj::GlobeBackFadeWeight` 叠加背面光）。与 `front` 同一形状：显示期参数，CLI 没有显示期阶段 |
| `display_mode` | 通道计算显示模式（`normal` / `channel_br`）：commit 臂恒 `normal`（纹理只是线性 XYZ 源，预览 shader 在显示期自己算 B−R 灰度）vs export 臂写用户的值（CLI 在 `PostSnapshot` 对成品 sRGB 做同一公式 `src/util/channel_math.hpp`）。与 `tone` / `globe_back_fade` 同一形状：显示期参数，CLI 没有显示期阶段；机械权威是 `test_scene_commit_chain.cpp` 的 `kDivergingKeys` |
| `grid.horizon_style` / `grid.display_overlay` | commit 保持旧外观与线性混合；export 写地平线样式并显式选择预览的显示空间混合。五组 `circles` 均为 kView，按圆心独立序列化，具名圆心及其开关随 `angular_dist` 逐条导出，光轴仍用 `view_dist`。输入草稿只属会话。 |
| `grid.horizon` | 恒开 vs 用户的开关 |
| `grid.angular_dist` / `grid.view_dist` / `grid.elevation` / `grid.longitude` | 角度表：commit 臂留空 vs export 臂写用户的表（理由见 §9.4）。`view_dist`（v4.39）是 `angular_dist` 的孪生：同一个分叉理由、同一份家族形状，圆心换成相机光轴而不是太阳 |
| `grid.horizon_label` / `grid.label` / `grid.angular_dist_label` / `grid.view_dist_label` | 文字标注开关：commit 臂恒关 vs 用户的开关。文字烤进纹理会被重投影一起重采样，再被预览自己的 label 层画第二遍 |
| `grid.elevation_line` / `grid.longitude_line` / `grid.angular_dist_line` / `grid.view_dist_line` | 四族各自的**线**开关：commit 臂恒 `true` vs 用户的开关 |
| `grid.markers` / `grid.markers_opacity` / `grid.markers_radius_px` | 参考点标记：commit 臂留空表 vs export 臂写全六项 + 家族级外观 |

⚠️ **`grid` 是按子键豁免的，不是整键。** 上表列出的是 `grid` 下**已分叉**的子键；其余 grid
子字段（每条线的 colors / opacity…）在两条臂上应当相同，整键 erase 会连带停止检查它们是否意外漂移。

⚠️ 四个 `*_line` 子键有一处**只靠声明成立**的特殊性：commit 臂恒 `true`、export 臂写用户开关，
而那个用例的 fixture 恰好把 GUI 线开关都置为开 ⇒ 不把它们加进清单，比较照样通过。清单在这里
不是「让红转绿」的补丁，而是唯一记录了「这四个键允许分叉」的地方。

⚠️ **导入方向（`DeserializeFromJson`）有意不读 `render[].grid.*` 整块，一条 load notice 即全部答复。**
GUI 的网格由 overlay 状态 + FOV 派生，核心文档的逐行角度表在 `GuiState` 里没有可落的形状——文档带了
`grid` 键就明说，没提就什么都不说（同 `ray_color` 的「never-mentioned」规则）。走普通 notice 而非
§9.3 那个 `WarnUnsupportedByDesign`：线/标注/颜色子键在 GUI 里**有**家（overlay 控件，export 臂写的
正是这棵子树），缺的是这条导入路径的接线，「no control for」不成立（owner 裁定，2026-10-20：只做
告知；完全对称导入 / 无损子集导入未立项）。

### 9.3 提交和导出保持一致的字段

- **Sun 的 `diameter`**：物理 JSON 省略直径时，引擎与 GUI 导入共用 `LUMICE_DEFAULT_SUN_DIAMETER_DEG`
  （0°，点光源）。新建场景的出厂值和旧 `.lmc` 缺键回退沿用 `SunConfig` 的 0.5°。
  显式值原样保留，提交和导出均读取文档直径。
- **`ray_color`**：GUI 导入首个渲染器时保存原值，随 `.lmc` 往返。只有显式指定染色才提示，
  省略或首分量为负（自然光谱色）时不提示。两条臂都写 `[-1,-1,-1]`，预览和配置导出
  都不应用固定染色，从 Print 切回 Screen 也一样。要应用染色，需用原配置在 CLI 下以 `tone=screen` 渲染。
- **`lens_shift`**：两条臂都保持零。GUI 全无对应控件 ⇒ 没有可供 export 臂「诚实描述」的用户值。
  哪天加了控件，这条注释就该停止是注释。
- **`sun_azimuth`（太阳方位角）**：两条臂都写 `0.0f`（`engine_scene_bridge.cpp` 构造的 Sun 几何）。⚠️ **与上面 `lens_shift` 那条性质不同，不要照抄它的措辞。**
  `lens_shift` 是**权宜**——"GUI 没有控件 ⇒ 没有可供 export 臂诚实描述的用户值，哪天加了控件这条
  注释就该停止是注释"。方位角是**主动固定**：GUI 的世界里太阳恒在方位角 0，用户转的是相机而不是
  太阳，这是同一张画面少一个自由度；CLI 保留手写非零值的自由度，因为手写 config 没有相机可转。
  ⇒ 这条注释**不在等一个控件**，将来也不会因为"加了控件"而失效。⛔ 不得据此给 GUI 加方位角控件。

  ⭐ **通则（owner 裁定，2026-09-09）：GUI 与 CLI 的能力不必逐项对齐。** 同族先例就在本文档里——
  GUI **永远只向 core 请求 dual equal-area 投影**，自己在前端做二次投影变换（见 §9.2 `lens` /
  `resolution` / `view` / `visible` 四行分叉的共同理由），而 CLI 可以直接指定任意投影。方位角与
  它是同一形状的决定，不是缺口。

  **Sun 导入侧的另一半**：`DeserializeFromJson` 读到非零 `scene.light_source.azimuth` 时**告警**
  （`WarnUnsupportedByDesign`），而不是静默把天空转回去。同一个 helper 也守着另外两个同型字段——
  `render[].lens_shift`（即上面那条例外的导入侧）与 `scene.geom_clock`。判据是三条同时成立：
  **GUI 数据结构里没有字段能装它** + **导入路径今天完全静默（连日志都没有）** + **非默认值能改变
  画面或仿真**。⚠️ 这三条不是"把 core 的键都补上告警"——`render[].overlap` 之类"从未有过用户可设
  对应物"的键不满足第三条，`render[].grid.*` 这类"GUI 能表达、只是这条导入路径没接线"的键不满足
  第一条，都不在此列。

### 9.4 改动纪律

Lamp 的数值入口沿用同一个 `SceneDocument` 和 `FieldSchema`。`use_lamp` 选择当前物理源，
`sun` / `lamp` 分开保存几何和光谱；快照捕获/恢复两份，模拟 diff 只比较活跃源及启用的 beam/高度界。
编辑非活跃备选值不触发重算。`.lmc` 自 v8 起保存两源和未启用选项，旧 Sun 文档缺键仍默认 Sun；
v8 文件由旧二进制的版本闸拒读，不能静默解释成太阳。JSON 导出只写活跃物理源，米/度；
消光从 GUI 的 /km 除以 1000 写成 /m。Lamp JSON 导入非零方位时，相机与晶体世界方位中心一同减去
源方位（全圆均匀律不变），局部 beam 方位保持。主预览、Look At 和参考线读取当前源高度；
Lamp 下 Render 强制为当前工作区，Analyze 与 Inspector 不可用，切回 Sun 恢复原有能力。
方向过滤器冲突拒绝导入整个 Lamp 场景，保持当前文档及源文件不变，不用删用户过滤配置来换取可运行。


- 动分叉面（增/删/改一个键）时，**先在本节说明理由再改清单**。⛔ 不得因为那道闸红了就把键加进清单绕开。
- **辅助线相关的键全部已经分叉**：五个线族的角度表与开关（`grid.horizon` / `grid.angular_dist` /
  `grid.view_dist` / `grid.elevation` / `grid.longitude`）、四个文字标注开关，以及后来补上的四个 `*_line`
  开关，在 `kDivergingKeys` 处一律按子键豁免。`grid.view_dist` 三键（v4.39）没有自己的加入理由段：
  它们与 `angular_dist` 三键逐项同形、走同一条 export 路（line 或 label 任一为真就填表，再写线开关），
  唯一的差别——圆心是相机光轴而不是太阳——在 export 文档里不是字段（CLI 从 `view` 的 az/el/roll 推出
  光轴），所以分叉面上没有多出任何一个键。
  上一版这里写的是「`grid.angular_dist` 已分叉、`grid.elevation` 仍不分叉」，后半句已经过期。
  裁定结果是上面两个候选里的**第一个**：core 算注解几何（当时是 `LUMICE_ComputeAnnotationOverlay`
  产掩码；v4.28 起 GUI 的线由预览 shader 按同一水平集定义逐 fragment 求值、只向 core 要文字锚点与
  marker 点——`LUMICE_ComputeAnnotationAnchors`），但 GUI 仍然自己画 overlay，因为标注属于**成品图**
  而不是那张全天纹理——往纹理里烤线会被重投影一起重采样，线宽与位置都变形。所以 export 臂填数据、
  commit 臂留空。
  `grid.elevation` / `grid.longitude` 后来按同一条理由并入分叉面，但它们比角距圈多一步：
  角距圈本来就是一份显式角度表，等高线/经度线在 GUI 那边只有**一个 FOV 自适应步长 + 共用外观**。
  对齐方案是**「模型按 core、步长自适应算显示层便利」**——export 臂把当前步长展开成显式列表
  （`ComputeGridElevationAngles` / `ComputeGridLongitudeAngles`，与实时预览的标注请求共用同一份
  展开函数，所以屏幕上和导出的是同一批线），共用外观按角距圈的老办法逐条重复写上。
  ⭐ 由此多出一个角距圈没有的失败模式：展开后的条数是 FOV 的函数，窄 FOV 会超过
  `LUMICE_MAX_CONFIG_GRID_LINES`（20° FOV 就是 72 条经度线 > 64）。此时拒绝导出并告警，避免静默截断。
  （附带一条仍然成立的观察：commit 臂的 `horizon` 值是**惰性**的——GUI 消费
  `LUMICE_FrameGetRawXyz`，而 horizon 画在 `PostSnapshot` 的 mono 烤图里，GUI 从来不读它；
  `angular_dist` 在 commit 臂留空是同一个理由的另一面。）
- **`overlap` 的加入理由**（辅助线改回 shader 逐 fragment 求值时暴露）：以前 GUI 的辅助线掩码与锚点都是
  向 core 按 `overlap = kDualFisheyeOverlap` 请求的，与 export 臂写的值一致，于是跨进程 parity 在双鱼眼
  场景上很高——但那些线和 marker 在 **GUI 自己的画面**上是错位的：预览 shader 的双鱼眼目标投影每盘
  恰好一个半球（没有重叠带），而 core 按重叠带算出来的地平线在盘沿内侧 4%（512 像素的盘上十几像素）。
  线改成从 fragment 自己的方向求值后，它们自然落在画面自己的地平线上，锚点请求也随之改为 `overlap = 0`
  （`AnnotationViewInputFor`），parity 闸立刻暴露出被掩盖的那条真实分歧：CLI 的盘比屏幕上的大 4%。
  裁决按本节的通则——export 臂描述的是**屏幕上那张画**，屏幕上没有重叠带 ⇒ export 臂写 `0`；commit 臂
  仍写 `kDualFisheyeOverlap`，因为源纹理的两半球拼缝混合要用它。⚠️ 这是一条**会改变导出 config 内容**的
  裁决（双鱼眼导出的 `overlap` 从 0.0872 变为 0），由实施者按本节通则推出而非 owner 逐字裁定，可质疑。
- **`grid.elevation_line` / `grid.longitude_line` / `grid.angular_dist_line` 三个子键的加入理由**
  （按本节纪律，先在这里说明再改清单）：在它们存在之前，这三族「画不画线」等价于「角度表空不空」，
  于是 export 臂遇到「用户开着 label、关着 line」这个合法 GUI 状态时只有两条路——填表（画出用户
  关掉的线）或不填（丢掉用户开着的字，core 的标注文字与线读同一张角度表）。当时选了后者。
  `grid.horizon` 从来不用做这个取舍，因为它的线本来就有独立开关。补上这三个开关之后，
  **export 臂改为「line 或 label 任一为真就填表」，再用新键忠实写出线开关本身**，取舍消失。
  三个开关按 core 的表结构拆成三个（而不是仿 label 那样「grid 合并 + angular_dist 独立」两个）：
  label 的合并粒度是被「GUI 只有一个 label 控件」这个下游事实反向决定的例外，不是 schema 通例；
  GUI 侧今天仍只有一个 `show_grid_line` 控件，导出时把同一个值写进 `elevation_line` 与
  `longitude_line` 两个字段。
  ⭐ 由此**多出一处此前不可达的路径**：角度表的展开与 `LUMICE_MAX_CONFIG_GRID_LINES` 溢出检查
  现在也发生在「只开 label、关 line」的场景下，所以那个场景也会触发「拒绝导出 + 告警」。方向是
  对的（label 同样要用展开后的表，截断出来的是一批残缺的**数字**），但它是本次改动里唯一一处
  行为变宽，单独有一条用例守着。
- 两条臂**是否真的只在清单上分叉**由上面那个用例守；两条臂**各自是否正确**由跨进程的
  CLI↔GUI 出图对照守（`test/gui/parity/`，见 `doc/testing/testing-architecture.md` §4.10）。
  两道闸问的是不同的问题，缺一不可。

## 10. 面板派生态（Analysis / Colors 两面板的字段档位与新鲜度谓词）

> 状态：as-built（2026-09-13）。两面板 39 个字段 × 「面板→主窗口」「主窗口→面板」两个方向做过一次穷尽普查，
> 结论落在本节；改 Analysis 结果列表的生命周期、`ResetFrontendState` 的 per-reason 分支、或 Colors 面板的
> ref 索引语义前先读。

### 10.1 Analysis 列表新鲜度：单一 owner 位置

「分析结果列表是否仍描述当前场景」这个问题，此前**没有任何机制回答**——`DoRun` 有意保留列表但不打戳；
`DoRevert` 走 `ResetFrontendState(kRevert)`，该分支跳过 Analysis 清空块，注释理由是「场景还是同一个」，
但 `DoAnalyze` 用的是活体 `g_state`（`CanStartAnalysis` 不判 dirty），所以 Analyze-while-dirty → Revert 之后
列表描述的是**编辑后**的场景、文档却回到了 commit 快照，且 Revert 清了 `dirty`，
`AnalysisPictureNotice` 随之沉默。两条路径同一根因：**列表所描述的场景从未被记录，也就无从比较**。

现在的形状（三处，各一个职责；2026-11-14 失效统一后，判定收敛为单一派生状态、展示面从一扩到五）：

| 职责 | 位置 | 说明 |
|---|---|---|
| 记录「分析所描述的场景」 | `GuiState::AnalysisSceneIdentity`（`src/gui/gui_state.hpp`）+ `AnalysisResultView::analyzed_scene`；锥心侧 = `RaypathAnalysisSession::analyzed_cone_center_dir`（`DoAnalyze` 请求时刻的副本） | `DoAnalyze` 在清空 view 之后紧接 `From(g_state)` 捕获——与 `BuildCommitSceneOrWarn` 读的是同一份 state，中间没有写操作 |
| 判定（统一派生，每帧单点） | `ComputeAnalysisFreshness`（`src/gui/sim_state_rules.hpp`，纯输入→纯输出，可枚举）经 `AnalysisFreshnessFor`（`src/gui/analysis_panel.cpp`，唯一的 GuiState→标量映射）每帧恰好派生一次，写入 `GuiState::analysis_freshness` | 派生点 = `RenderWorkspacePanels` 入口（`PumpAnalyzeQueries` 旁）——每个 GUI 帧的必经点，先于全部消费面（Render 模式与两窗全关的帧也在内）。三事实位 `cone_center_drifted` / `list` / `picture_notice` 各自复用既有谓词（`ConeCenterDirDrifted` 纯核 / `ComputeAnalysisListFreshness` / `AnalysisPictureNotice`），语义不变；字段入 `kDerivedFieldsExcludeList`（不进 snapshot/diff）；派生只写派生字段（I-display-inert：不碰 `sim_state` / `run_intent` / 业务态） |
| 展示（五个固定面） | 列表横幅 `RenderListFreshnessBanner`（`analysis_panel.cpp`）、主视图旧图注 `RenderAnalyzeStatus`（同文件）、主窗漂移带 `RenderAnalyzeDriftWarning`（同文件，779.1）、Raypath view 提示条（`analyze_map_view.cpp` 窗内容区顶部：列表过期 + Point 模式漂移各一行）、Pose & trace 提示条（`analyze_point_view.cpp` 同位置：列表过期一行） | 五面只读 `analysis_freshness`，不再各自内联判定；主窗三面行为与统一前逐字节一致（既有测试阵钉住）；两窗提示条 notice-only（无按钮、无动作、不重发——分析触发显式，contract §8），warning 色族与主窗 Modified 芯片同档；每条提示的反馈字段（`map_stale_hint` / `map_drift_hint` / `point_stale_hint` + 各自完整 rect 四浮点）按窗划分、能画它的 site 拥有清空 |

三条设计决定，每条都有一个反面选项被否决：

- **纯派生、每帧比较活体 `g_state`，而不是在 `DoRun` / `DoRevert` 各调用一次「标记」函数。** 这两个触发点本身
  **零新增代码**——Run 提交了编辑后的新场景、Revert 把结构字段改回旧快照，二者都只是让比较结果翻转。
  代价是 banner 在编辑本身发生时就会出现（不等按了哪个按钮），编辑被手工改回去时又消失；这是有意的：
  它回答的是「列表 vs 文档」，不是「列表 vs 上一次 commit」。若产品上认为编辑中即报 stale 过于敏感，
  局部改法是把比较对象换成 `last_committed_state`，谓词签名与 `AnalysisSceneIdentity` 类型都不用动。
- **身份字段集 = `{crystals, layers, filters, sun, sim, RenderConfigResimFields}`，显式排除 `raypath_color` 与全部
  T-view 字段。** 色彩类只在已追踪的光路上做显示分类（commit 自己的溢出告警原文：「the underlying
  filtering/geometry is unaffected — only color assignment degrades」），相机移动不重跑分析。
  所以**不复用 `ConfigSnapshot`**（它是 Revert baseline，携带 `raypath_color` / `background` / `paper`，直接
  `==` 会在用户只改颜色时误报 stale），也**不复用 reconciler 的 commit-baseline diff**（它的硬线特判
  `AnyEntryFilterPresenceChanged` / `RaypathColorStructChanged` 服务的是 epoch 记账，不是「场景变了没」）。
  `composition_correctness_test` 用一条「颜色编辑保持 fresh」的对照用例把这条边界钉住，将来若要放宽到
  `ConfigSnapshot` 是一次显式决定，不是顺手。
- **`AnalysisPictureNotice` 只断言它检查了的事。** 两条文案原先各带半句「the list describes the configured
  scene / the current one」——那是一句没有任何机制支撑的承诺，现已裁掉。图像 vs 文档（这条通知）与
  列表 vs 文档（新鲜度 banner）是两个问题，两行可以同时出现，不合并。

### 10.2 两面板全部字段的档位归类（以当前 `gui_state.hpp` 为准）

档位语言沿用 §2。「面板→主窗口」问的是面板内编辑能否正确抵达主文档 / 仿真；「主窗口→面板」问的是主窗口
动作（New / Open / Run / Revert / 结构编辑）之后面板派生态是否仍与文档一致。

**Analysis 面板**（`RaypathAnalysisSession` 21 字段 + `AnalysisResultView` 8 字段 + `analysis_run_in_progress` + `analysis_freshness`（2026-11-14 失效统一）；2026-10-30 起 +`survey`（后台 survey 查询会话）并 −`window_open`（浮窗随 742.3 迁移退役，下表该行仅存档））：

| 字段 | 档位 | 面板→主窗口 | 主窗口→面板 |
|---|---|---|---|
| `window_open`（**已退役**，2026-10-30 浮窗迁移） | 曾为 T-session | 不写主文档 | 曾所有 reason 保留（哪些面板开着不是文档状态）；字段随浮窗删除 |
| `roi_mode` / `cone_center_valid` / `cone_center_dir` / `cone_radius_deg` / `ray_num_millions` / `infinite` / `ray_budget_initialized` / `symmetry_p/b/d` / `selected_entry` / `fetched_once` / `fetched_generation` / `fetched_symmetry` | T-session（分析**请求**参数与列表读取游标） | 不写主文档（`RaypathAnalysisSession` 注释「none of it reaches the sim commit」，逐字段 grep 零写路径） | 4 个文档切换 reason 整体清空；`kRevert` 保留（请求参数不属于文档） |
| `workspace.panorama_press_owner` | T-session（主图一次按压的消费归属） | 只决定相机、marker、直接定位或显式拾取哪一臂可消费，不写文档 | mouse-down 决定、release 清空；Esc/宿主消失/成功文档重置，以及 ROI 从 CONE 切出时取消 marker/direct-point 归属，都只改 cancelled，未释放前不能换臂。ROI 武装字段与按钮已退役；方向写入继续使用 C API valid 语义，成功后冻结默认中心 |
| `analyzed_cone_center_dir` | T-session（派生：请求时刻的锥心副本） | 不写主文档 | 有独立漂移检测 `ConeCenterDriftedFromResult`——它回答「锥心 vs 结果」，与本节谓词正交，不合并 |
| `started` | reconcile 输入（`run_intent` 的分析侧孪生） | 不写主文档 | `DoRun` 清（server 转回渲染会话）；文档切换清 |
| `excluded_memory` / `excluded_seq` | T-session（记忆：Exclude 点击时该行的 `share_pct` + 读取时的 symmetry 位 + 单调序号，键 `(pool 槽位, filter 行 token)`） | 不写主文档——它是关于**已排除的链**曾经显示过什么的记录；排除本身（filter）才是文档的 | 4 个文档切换 reason 随整体清空；`kRevert` 保留（结果也保留）；Include again 删对应键 |
| `survey`（`SurveyQuerySession`，2026-10-30） | T-session（后台 survey 查询的意图 + 采纳结果：`(代,序号)` 请求 id、所选行键、取消 latch、gate 放行的完成文档或具名拒答文本；机制在 `SurveyExecutor`，`analyze_survey.cpp`——worker 线程独占冻结场景，GUI 侧只有这些会话字段） | 不写主文档 | 4 个文档切换 reason 随 `analysis` 整体清空（执行器绑定同批在 worker 上释放）；`kRevert` 保留（与保留的选中行同批）；取消按钮置 latch（意图失效，迟到结果按 id 丢弃）；`DoAnalyze` 清零 + 换冻结场景绑定 |
| 列表里的置灰「excluded」行 | **派生谓词，不是字段**（`ComputeExcludedRaypathRows`，`analysis_panel.hpp`）：每帧从「根层晶体上每个 Out filter 的纯光路 token 行」减去「结果 payload 里同名 `display` 的行」算出，唯一权威是文档的 filter；`was X%` 来自上一行的记忆，其余全部可重算 | 唯一反向写路径「Include again」只走 `WriteFilterToPool` / `PropagateFilterIdToLinked`（与 Exclude 同一对原语），由 reconciler 每帧 diff 接到硬 dirty——与 Exclude 一致；对打开着的 Edit Entry 弹窗而言它就是一次普通的外部 pool 写，落在 §11.3 三方合并「仅 theirs 变」分支 | 不缓存派生结果，所以文档切换 / Revert / 弹窗编辑 filter 之后无需任何重同步：下一帧重算即是当前真值 |
| `analysis_result.payload` / `entries_symmetry` / `display_energy` / `display_order` / `display_cumulative_pct` / `display_total` / `display_ring_count` | DERIVED（poller 喂入 + display-time 重投影） | 唯一反向写路径「Exclude this raypath」只写 `state.filters`，由 `gui_state_reconcile.cpp` 每帧 diff 接到 `MarkStructHardDirty`，隔一帧生效——一致 | 文档切换清空；**Run / Revert 有意保留**，由 §10.1 谓词标 stale |
| `analysis_result.analyzed_scene` | DERIVED（§10.1 新增） | 不写主文档 | 随 `analysis_result` 整体清空 / 保留；`DoAnalyze` 每次重写 |
| `analysis_run_in_progress` | DERIVED（每帧从 `started` + poller 观测派生） | 不写主文档 | 文档切换清；其余由 reconcile 每帧重算 |
| `analysis_freshness`（2026-11-14 失效统一，§10.1） | DERIVED（`kDerivedFieldsExcludeList` 登记；每帧 `RenderWorkspacePanels` 入口恰好派生一次，`ComputeAnalysisFreshness` 经 `AnalysisFreshnessFor`） | 不写主文档（派生只写该字段，I-display-inert） | 派生字段不缓存语义：文档切换 / Run / Revert 后下一帧重算即是当前真值，无需任何重同步路径；五个消费面（§10.1 展示行）只读 |

**Colors 面板**（`ColorClassConfig` = `ColorClassStructState` + `ColorClassDisplayState`）：

`dirty` 是模拟状态，不是保存凭据。启动、新建、成功打开 `.lmc` 与成功保存记录项目写入器的配置投影
`saved_project`，不含纹理和只供分配新 ID 的 `next_population`；JSON 导入没有保存基线。New / Open / Quit 通过 `HasUnsavedChanges()` 同步比较投影，其中包括绑定条目通过 `FilterForProject` 保存的候选行、停用、Solo 和恢复选择；不能编码也视作未保存。
文件名星号只采样该比较结果，不参与丢弃裁决。Run / Revert 不重写文件基线，Save 不清模拟改动。
例如收起右栏、平移背景图或调整 overlay 会改变工程文件，但不会要求重跑。
复制条目再 Revert 不回收已分配的 ID。仅分配游标前移不构成未保存编辑，实际保存仍写入它；条目 ID 和配色绑定始终参与比较。
带预览打开时，另用打开时的 `ConfigSnapshot` 比较物理编辑并支持 Revert；即使随后选择 Save anyway，这份基线也不随文件基线前移。
`kLoaded` 没有已提交的引擎世代，不可 Continue、推送显示或读取分组；首次 Run 成功后才切换到实时结果。
选择保存后，只有写入并关闭文件成功才继续排队的动作，取消或失败均丢弃队列动作。

| 字段 | 档位 | 面板→主窗口 | 主窗口→面板 |
|---|---|---|---|
| `exclusive_colors` / `created` / `population` / `combine` / `match`（含每个 ref 的 `population` / `term`；旧格式使用 `layer_idx` / `crystal_pool_id` / `match_all` / `predicate_text` / `sym_p/b/d`） | T-struct·hard | 面板直接改 `state.raypath_color` 本体，`RaypathColorStructChanged` 每帧 diff → `MarkStructHardDirty` | New：整体替换；Open：文档内容整体赋值；Revert：`ConfigSnapshot::raypath_color` 与 `crystals` / `layers` 在同一次 `ApplyTo` 里原子回滚——**ref 索引不失配**。**删层**（`NotifyLayerDeleted`，`src/gui/edit_modals.cpp`）现同时遍历每个 ref 做位置补偿，规则与编辑弹窗 `g_modal_layer_idx` 的补偿共用同一个纯函数 `CompensatePositionalIndexForDeletion`（同文件；§11 普查后它有了第三个消费者 `pick_link_source`，并因此从 `CompensateLayerIndexForDeletion` 改名——它从未依赖下标是层的）：`layer_idx == deleted` → `-1` 悬空（`ResolveColorRef` 走既有 `kLayerMissing` 分支，面板显示 " (deleted)"）；`layer_idx > deleted` → `--layer_idx`；小于 → 不动。这一遍历**不**挂在「模态是否开着」的门槛之后。之前的缺口：ref 保留旧下标而静默指向前移进来的那一层，且 `ResolveColorRef` 的两种检测（越界 / 新层不含该 crystal）都是副作用式的，当后一层恰好复用同一 `crystal_pool_id` 时零提示——`test/composition-correctness/gui/test_color_ref_layer_delete_chain.cpp` 钉住的正是「下标 + 物理层身份」这一对，而不是单独的 `kResolved` |
| `color[3]` / `visible` / `solo` / `z_order` / `natural_visible` / `raypath_color_mode` | T-display | `DiffAgainstDisplayBaseline` 每帧 diff → `PushDisplayState`，不经 dirty / epoch；互斥规则结构与提交快照不符或尚未提交时不推，以免错绑旧帧的通道 | 两种格式 Revert 都重新允许当前提交世代的帧通过上传栅栏，回滚字段后由 `InvalidateEffectsBaselines` 强制下一帧重推 |
| 双栏选择、滚动、拾色草稿与命中缓存 | T-session（`colors_workspace.cpp` 的 `Workspace`） | 选择以 `created` / `EntryId` 寻址，卡片和 Edit Entry 设色也更新选择 | `ResetFrontendState` 经 `ResetColorWindowView` 复位，换文档或 Revert 不复用旧目标 |

互斥着色只读已接纳预览帧的 `LUMICE_ColorAssignment`，按当前提交世代、类数和逐槽 `created` 校验，配置待运行时不借用旧帧。Stop 会清除服务器的 `has_valid_data`，却不撤销这一帧的归属；同世代显示刷新仍可读。重建服务器时数字世代可能重复，故清空轮询器的暂存帧并以新服务器的首次成功上传为界，保留画面不代表保留归属。冲突位随帧更新；运行中仅选中槽的信号扫描按 0.5 秒采样，结束或停止后新帧立即检查。

`crystal_pool_id` 的重指向半支**结构性不适用**：crystal 池 append-only（全仓无 `crystals.erase`）。这是「当前不存在
这个攻击面」，不是「验证过没问题」；若将来加入 crystal 删除 / 压缩，本行要重审。同理，`state.layers` 今天只有
**一个**会改变既有下标含义的写点——`src/gui/panels.cpp` 里那次 `erase`（全仓无 `layers.insert` / swap / 重排入口；
`ConfigSnapshot::ApplyTo` 是整体赋值且与 `raypath_color` 同一次原子回滚），所以补偿只为删除而写，不为不存在的
重排预留路径；将来加入层重排时，`CompensatePositionalIndexForDeletion` 旁边就是它的第二条规则该住的地方。
（条目级已兑现：同层内的条目现在可以被放到末尾以外的位置——Duplicate 把副本放在原卡片正下方、拖拽缩略图重排——两者都只经
`MoveEntryWithinLayer`（`src/gui/panels.cpp`）这一个原语，它旋转 entries 之后调 `NotifyEntryMoved`，后者用
`CompensatePositionalIndexForMove` 修正同样两个位置引用（编辑弹窗绑定与 `pick_link_source`），两条补偿规则并排住在
`src/gui/edit_modals.cpp`。移动不删除任何东西，故没有 `-1` 结局；`raypath_color` 的 ref 只记层号，同层重排不涉及它。
`state.layers` 本身仍只有删除这一个改变下标含义的写点。）

### 10.3 两条可迁移判据（普查阶段产出，不依赖具体任务）

- **副作用式检测 ≠ 为该场景设计的检测。** 一个检测函数恰好挡住了某个失效场景的**部分**输入（如越界检测、归属检测
  恰好覆盖了「删层后重指向」的常见子情形），不代表它是为这个场景写的。审计任何「索引引用 + 部分检测覆盖」的派生态时，
  先问检测函数的实现意图是什么，再**反向构造「巧合不成立」的输入**去验证真实覆盖面——常见路径不报错不构成
  该类缺陷不存在的证据。
- **节点覆盖 ≠ 数据覆盖。** `ResetFrontendState` 是 session-tier 派生态的单一 owner，但**只对 session-tier 生效**；
  document-tier 派生态（如 `raypath_color`）走完全不同的路线（整体赋值 / `ConfigSnapshot::ApplyTo`）。两条路线各自
  可以是对的，但审计时必须**先分清一个派生态归哪个 tier，再检查对应的 owner**——不能默认所有派生态都归
  `ResetFrontendState` 管。§10.1 的缺口正是「猜对了机制类型、猜错了面板和 reason」的产物：Colors 的 Revert
  由 document-tier 路线正确覆盖，Analysis 的 Revert 落在 session-tier 路线的一条显式跳过分支上。

### 10.4 浮窗查询状态：派生展示与反馈归属（2026-11-15）

Raypath view 的 map 状态、Pose & trace 的 point 状态各由自己的会话派生，使用
`analyze_ui_widgets.hpp` 同一固定单行底栏机制。它们不是新的生命周期、持久态或文档字段；
不 dirty、不重发查询；Pose 底栏把当前 point 与 representative path 事实具名拼接，
不把两者合成新的生命周期或覆盖 point 的 partial/wait 反馈。

`WaitFeedbackTexts` 是绘制反馈，而非后台状态副本：`map_wait_line` / `map_superseding_note`
由 Raypath view 底栏写入；历史字段名 `point_wait_line_fiber` 保留，唯一写点迁至 Pose 底栏；
`point_wait_line_details` 仍由主窗摘要绘制处写入，不能由浮窗伪填。字段携带既有函数输出的原文：
未省略时实际可见，省略时作为该栏真实 tooltip 的完整子句，前缀与 hover 原文来自同一帧文本。
等待结束后清空；Analyze 帧仍由 workspace 入口先清，Render 帧由各开窗宿主先清再画，
关窗字段沿用既有寿命、不冒充新鲜绘制。主窗活跃段与 survey 字段不受此迁移影响。

### 10.5 Pose 两图去报告与当前状态归属（2026-11-19）

两图下方成功态来源行/姿态角与专用报告预算退役，`Ray3DReportRecord` 的显示保留副本随唯一
消费者一起删除。冻结 point/trace 文档、当前 `RayTraceKeyFor` / `RayTraceDisplayStateFor` 绘制门
不变；关闭窗口保留原查询/相机/档位，重开不发查询。新点/分量/撤回沿原会话治理，不新增失效写者。

Pose 固定底栏同时表达 point 的 No target/Waiting/Cancelled/Refused/Ready/Partial 与当前
representative path 的 computing/not requested/error/refused；健康路径不重复样本号。失败详情
每帧从当前合法 key 的结果读取（含 reason/entry status/chain/corridor 适用性），不保留过去失败
冒充当前状态；显示器/mesh 失败是同帧返回的展示事实，不建立缓存。partial 限定及空分量/无有效
样本说明也归底栏，长文省略、hover 恢复原文，几何不随文字状态变化。

底栏仍是唯一绘制站点，原 wait 字段的清理/写入合同不变，无新增反馈字段。不持久、不 dirty、
不进配置快照或查询键。历史两行报告的 stale-honest retention 不再是当前寿命规则。

## 11. 视图侧副本与位置引用的重同步不变量

### 当前条目身份与草稿边界

`presenter/scene_document.hpp` owns the framework-free document values. `GuiState` inherits
`SceneDocument` and `EntryEditorSession`; the tier checker reads both base declarations.
`EntryId` / `LayerId` are document-local stable identities, not positions. Legacy files
receive IDs on import. [Exclusive Colors](colors-design.md) projects require at least `.lmc` v9
to persist addressable entry IDs, the allocator cursor and the rules. Disabled filter rows or
Solo require v10 even when exclusive Colors is also present. Persisting legacy multi-match classes
under `legacy_colors` requires v11 because v10 readers ignore that key. Population bindings
are checked before assigning missing local IDs on import and before opening a save target.
A deleted entry cannot redirect its rules to a sibling sharing the same crystal.
Crystal/filter pools allocate monotonic keys; erasure never shifts another live key.
Existing integer-facing pool references remain keys, not live-slot ordinals. File codecs compact
reachable slots at the wire boundary without changing the runtime pools.

`EntryEditorPresenter` owns entry commands. `active_entry` is the selection source of truth;
Duplicate always selects the independent whole-value copy inserted below its source. Delete
selects the next adjacent entry, or the previous one at the end, and refuses a layer's last entry.
The editor resolves the selection each frame and edits crystal, axis and entry fields through
identity-resolved presenter operations. There is no retained crystal/axis/filter-metadata value
buffer, baseline or frame-tail copy-back. Numeric controls own only their framework editing
transaction and reload it when an external document edit arrives. Filter row adapters borrow
`SummandText.text` for one frame and publish only an actual text/structure change; redraw cannot
rewrite a document value. `EntryEditorView` retains row identities and blank-row affordances,
not authored text. Preset exploration memory is per pool crystal and cleared at document resets.
Reorder needs no binding compensation. Creation publishes `{last_created_entry, created_entry_seq}`;
`DrawCardList` owns view-local pulse time, reset with the document/list lifetime.

`SummandText.text` retains incomplete/invalid editor input across selection, close/reopen and
Duplicate. `CompileSummand` validates before parsing, so an invalid suffix cannot compile a
valid prefix. Invalid rows have empty `factors`. Reconciliation compares compiled factors and
effective filter presence; engine translation skips empty factors; project saving formats only
compiled rows. Raw draft-only changes therefore do not request a re-simulation or persist an
invalid row. Removing a previously compiled predicate still changes the executable scene.

`HasUnsavedChanges` compares the project writer’s projection against the **file** baseline, not
`last_committed_state`. The writer visits bound entries and applies `FilterForProject`, so
inactive candidates count but orphaned pool slots and uncompiled rows do not.
If the Solo target was dropped, surviving rows are off; `restore_enabled` on v10 object rows
records the switches that **Restore selection** can bring back. A reader unaware of that key
still sees `enabled: false`. Blank editor slots carry only keyboard identity, never switches.

The historical positional-compensation descriptions below explain the retired entry mechanism;
color-class references still use wire-format layer positions and retain their deletion mapping.


> 状态：as-built（2026-09-20）。触发缺陷：光路分析面板对某行点「Exclude this raypath」时，若 Immediate 模式的
> 「Edit Entry」弹窗正开在同一 entry 上，filter 看不见变化也不生效（内测报告 + owner 本机复现）。修复落在
> `src/gui/edit_modals.cpp`（`PullBuffersFromPool` / `PullField` / `PullSummandRows` / `SyncBaselineFromPool`）、
> `src/gui/input_text_reload.hpp` + `panels.cpp`（`ReloadInputTextIfActive`）、`src/gui/app.cpp`（`ResetFrontendState` →
> `CloseEditModalOnDocumentReset`）。改任何视图侧模型副本、位置引用、弹窗缓冲区、pick 模式、或新增一个
> `src/gui/` 里跨帧持有模型内容的 `static` 前先读；**新增一个即在 §11.4 的表里追加一行并给出裁定**。

### 11.1 规则（可迁移判据，逐字）

**启动输入不是 live 镜像**：`GuiState::entry_edit_preview_style` 只是默认加载的解析结果，
`main.cpp` 在 `MakeNewDocumentState` 之后调用 `InitializeCrystalPreviewSession`，首次 modal 绘制之前
给 `g_crystal_style` 播种一次。后者是 Combo、FBO 渲染和面号覆盖共享的唯一会话权威；Settings
副本、启动输入与当前会话不是同一语义的三份缓存，不做逐帧同步。New/Open/Revert/Reset View、
弹窗关闭重开及 Settings Save 均不重新播种，也不把临时选择反写个人默认或文档。


> **视图持有的任何模型副本，必须有一条声明的重同步规则；只在打开时同步的副本隐含依赖一把锁，而这把锁必须是
> 显式的、对所有写者生效的。**

「写者」包括 UI 写者（用户在别的面板上点）与代码写者（别的面板的动作、poller、测试代码）。一把只挡 UI 的锁
（`BeginPopupModal` 的输入阻塞）不是这条规则要的锁——它挡不住代码写者，而代码写者恰恰是缺陷的来源。

同族的位置引用（`int layer_idx` / `entry_idx` 之类指进 `GuiState` 某个 vector 的下标）适用同一条规则的变体：
**位置引用的重同步规则只能是 push 式**（删除方通知），因为下标位移无法从内容看出来；而内容改动能从内容看出
来，走 pull 式（每帧比对）就够了，不需要任何写者知道视图存在。§7 的先例：`ReconcileGuiEffects` 对 baseline 做
内容 diff 是 pull；`NotifyEntryDeleted` / `NotifyLayerDeleted` 是 push——两种形态各有其唯一适用的对象，不是风格
选择。

### 11.2 本次缺陷的机制（同一诊断框架在「弹窗缓冲区 ↔ pool」交界线上的实例）

§1 的诊断说偏离都聚在通道交界；这次的交界是弹窗的**私有缓冲区**与文档 **pool** 之间：

1. `OpenEditModal` 把 pool 的 crystal / axis / filter **拷贝**进 `g_crystal_buf` / `g_axis_buf` / `g_filter_top` /
   `g_summand_rows`，此后不再回读。
2. Immediate 模式下每帧 `CommitAllBuffersImmediate` → `ApplyBuffersToEntry` 无条件把三组缓冲区写回 pool（filter 那支
   在 `g_filter_present_baseline || buf_changed` 为真时用缓冲区重建 `FilterConfig` 覆写 slot；缓冲区只剩空行时把
   `entry.filter_id` 置空）。
3. `main.cpp` 帧序：`RenderAnalysisPanel` → `RenderEditModals` → `ReconcileGuiEffects`。Exclude 在前，弹窗在后。
   - 情形 A（晶体原本无 filter）：Exclude `push_back` 新 slot 并绑定 → 两行后弹窗看到自己的缓冲区只有空行 → 解绑
     → **孤儿槽位**，reconciler 看到 `filters` 变了 → hard reset 重跑，画面清空但什么都没排除。
   - 情形 B（已有 Out filter）：Exclude 在 slot 追加一行 → 弹窗用开窗时的旧 SoP 整体覆写 → 追加行被抹掉；日志打了
     "appended … (2 rows now)"，pool 里只有 1 行——**完全静默的 no-op**。
4. Staged 模式没事**不是**因为它处理了冲突，而是 `BeginPopupModal` 挡住了用户的鼠标——一把偶然的、只锁 UI 写者的
   隐式锁；OK 走同一个 `ApplyBuffersToEntry`，代码写者照样被覆写。
5. 同一结构对 `state.crystals[crystal_id]` 也成立，今天只是碰巧没有别的 UI 路径在弹窗开着时外部改晶体。

### 11.3 机制：pull → draw → push，字段级三方合并

采用 Unity `SerializedObject.Update()` / `ApplyModifiedProperties()` 的 pull-draw-push 形态 + 表单库 `keepDirtyValues`
的字段级三方合并，一条规则同时覆盖 Immediate 与 Staged（owner 裁定，2026-09-20）：

> 每帧渲染弹窗前（`RenderEditModals` 顶层，在索引 guard 之后、TabBar 之前，**与当前激活哪个 Tab 无关**），对绑定
> entry 的每个字段：**base** = 上次与 pool 同步的值、**ours** = 缓冲区、**theirs** = pool 当前值。
> `theirs == base` → 不动；`ours == base` 且 `theirs != base` → ours 与 base 都重载为 theirs；两边都变 → 保留
> ours（用户手上的），base 更新为 theirs。

- **为什么一条规则够两种模式**：Immediate 下缓冲区每帧已提交，`ours == base` 几乎恒成立，外部改动**总是**被拉进
  来；唯一例外是提交不了的半行（`kIncomplete`），它是脏的、被保留——正是想要的。Staged 下用户真实脏字段被保留、
  干净字段跟随文档，脏标记仍意味着「与文档不同」。**不需要任何外部写者知道弹窗存在**（Exclude、将来的面板级功能、
  测试代码都不用调 notify）。push→pull 的回环也落在第三支上：ours 写进 pool 的下一帧，`theirs == ours != base`，
  base 追平、无采纳。
- **粒度**：Crystal 按 `name` / `type` / `upper_alpha` / `lower_alpha` + 10 个 shape 槽位（复用 `ShapeScalarAt`
  单一权威）逐字段；Axis 每个 `AxisDist` 整体一个单元（预设按钮本就把三者原子写）；Filter 顶部 5 字段逐字段；
  **entry 级两组标量**（`proportion` / `enabled`，2026-10-16 随 Edit Entry 弹窗顶部 entry 条加入，同一机制、同守
  `SyncBaselineFromPool` / `PullBuffersFromPool` / `ApplyBuffersToEntry` 三处对称律）：`theirs` 取 entry 本身而非
  pool 槽位——weight/participation 是 entry 私有标量，不参与 Link 共享（`CountEntriesSharing` 只看
  crystal_id + filter_id），enabled 无在飞文本控件、不需 adopted 标记；
  **SoP 行列表按行文本的多重集合并**（`PullSummandRows`）：行只增删、不就地改写——外部改了某行文本 = 删旧 + 增新，
  用户已改过的行不再匹配旧文本，自然被保留（「两边都变 → 保留 ours」的行形态）；`c_theirs == c_base` 不动，
  `c_ours != c_base` 保留 ours（也是挡住「上一帧自己 push 的行回流成第二份」的那条），否则按差值增删。空白行是编辑器
  affordance 不是行：不参与比对；缓冲区**只剩**空白行而 pool 来了行，空白行让位。新行 uid 只从递增计数器取、绝不
  回收——被删掉的空白行的 `InputText` 可能仍是活动控件，复用其 id 会继承它的编辑态。
- **baseline 取自 pool，不取自缓冲区**（`SyncBaselineFromPool`，开窗 / Unlink 两处）：二者恰在
  要紧处不同——被提交闸拒绝的半行在缓冲区不在 pool，从缓冲区拍的 baseline 会让下一帧 pull 把它当「外部删除」抹掉。
  `IsFilterDirty` 因此改比「去空白行后的行集」vs baseline（pool 本身无空白行），副作用是「用户加一个空白行」不再标脏，
  这更正确（提交结果相同）。`crystal_dirty` 改用 `CrystalTabFieldsEqual`，排除 `CrystalConfig` 里从未被 Axis 面板
  使用的死轴字段 `zenith/azimuth/roll`——整体 `operator==` 会把 pool 侧的活轴与缓冲区侧的死拷贝比出假脏。
  （2026-11-24 勘误：原三处中的「Immediate→Staged 切换」随窗内模式复选框一起退役，现仅开窗与 Unlink 两处。）
- **ImGui 活动编辑态保护（reload-if-active）**：`InputText` 在活动期间持有一份私有文本副本，且**该副本优先于调用方
  传入的缓冲区**——每帧二者不同时，控件把私有副本写回缓冲区（`imgui_widgets.cpp` `InputTextEx`：「as soon as the
  input box is active, the in-widget value gets priority over any underlying modification of the input buffer」）；
  `InputFloat` 是每帧格式化一次的 `InputText`，同理。于是被 pull 采纳的值一帧后会被活动框静默撤销，**且永久**——
  `PullField` 对 base 的推进是无条件的，机制不会再次尝试采纳。解法：`PullBuffersFromPool` 把「本帧哪些文本类字段被
  采纳」记进 `g_pull_adopted`，各 Tab 体把标记传给编辑该字段的控件（`RenderShapeDistTableRow` / `RenderAxisDist` /
  `SliderWithPresetEdit` 的 `reload_active_inputs` 参数；`##crystal_name` 就地；entry 条的 Weight 经
  `ReloadSliderInputIfActive("Weight##modal_entry")` 就地），控件在**自己的 ID 作用域内**、
  提交前调 `ReloadInputTextIfActive(id)`（gate 在 `GetActiveID() == id`——`GetInputTextState` 对上一个失活框也非空，
  不能单靠它），即 ImGui 自己对 #2890 的补救 `ReloadUserBufAndSelectAll`。SoP 行不需要：行级合并只增删不就地改写，
  新行不可能是活动控件。`g_pull_adopted` 寿命一帧，靠顺序不变量成立；`RenderModalTabBar` 入口断言
  `g_pull_generation == ImGui::GetFrameCount()`（复用 ImGui 自己的帧计数器，不另建第二个）。
- **接线的闸是表驱动测试，不是覆盖率断言**：曾考虑一个「本帧 adopted 却没有任何控件做过 reload 检查」的 debug
  断言，落地时否决——reload 检查作为参数传给行 helper，「接线」就是传参本身，「做过检查」只能在渲染了该行的路径上
  置位，而 Tab 未激活、Face Distance 折叠、类型不同时那一行根本不渲染：断言要么同义反复（只在渲染了的行上比），
  要么在这些完全合法的场景里误报。
  `test/gui/functional/test_edit_modal.cpp` 的 `an_active_box_reloads_when_its_value_arrives_from_the_pool`（20 行
  表驱动：10 个 shape center + Height spread + 3 轴 × (Mean, Range) + 2 个 wedge + entry 条 Weight）与 name 用例是
  真正的闸——
  两枚红态探针证实：全局把 reload 置空第一行即红；只拆掉 `Azimuth` 一行的接线，恰好 `Azimuth mean` 红、其余绿。

### 11.4 普查结果（`src/gui/` 全部视图侧模型副本与位置引用；三档裁定，每条给理由）

三档：**同根因、本任务修** / **合规但依赖显式锁、须声明** / **合规、无动作**。「它是这个集合的成员」不是理由。
S1–S8 是立项时的种子，S9 / S10 是 S3 / S4 两个待核实分支核实后确认的同根因缺陷（各占一行，S4 本身并入 S10）。

| # | 位置 | 形态 | 裁定 | 理由 |
|---|---|---|---|---|
| S1 | `edit_modals.cpp` `g_crystal_buf` / `g_axis_buf` / `g_filter_top` / `g_summand_rows` + 各 `_snapshot`（2026-10-16 起另有 `g_entry_buf` / `g_entry_buf_snapshot`，entry 私有 weight/participation 两组标量——同一机制扩成员，见 §11.3 粒度条） | 模型副本 | **同根因，已修** | 只在开窗时同步、Immediate 每帧写通从不回读——§11.2；现按 §11.3 每帧 pull。测试：`test_raypath_analysis_panel.cpp` 两例（真实 Exclude，情形 A/B，修前均红）+ `test_edit_modal.cpp` 四例（半行、Staged 脏字段、表驱动 reload、name）+ entry 条三例（表驱动 Weight 行、Staged OK/Cancel、卡片拖动被 Immediate pull 采纳） |
| S2 | `defaults_panel.cpp` `g_snapshot_doc` / `g_copy_doc` / `g_opening_current_values` / `g_initial_checked_keys` | 模型副本（开窗时冻结） | **合规，但锁的表述须改（已改）** | 源码注释原本把锁写成「panel 是 `BeginPopupModal`，主 UI 改不到值」——那只挡用户输入，挡不住后台每帧跑的 `SyncFromPoller`。真正生效的锁是**结构性的**：面板的行集合由 `BuildDefaultDiffRows` 对 `SerializeGuiStateJson(current)` 的输出取叶子生成，而该序列化器是逐字段手写赋值；`SyncFromPoller` 独占写入的全部派生字段（`kDerivedFieldsExcludeList` 的 21 个：`sim_state` / `stats_*` / `analysis_result` / `p99_raw_y` / `ev_auto` / `target_white` …）在其函数体内零命中，天然落在行集合之外。注释已按此改写；若面板改成非 modal，UI 写者那一半锁消失，届时该按 §11.3 补 pull |
| S3 | `edit_modals.cpp` `g_modal_layer_idx` / `g_modal_entry_idx` | 位置引用 | **合规，无动作**（删除分支既有；文档切换分支 = S9） | 层/条目**重排**：全仓 `state.layers` / `entries` 除 `push_back` 与 `panels.cpp` 里的两处 `erase` 外无任何原地重排/换位入口（`grep -rniE "reorder\|move[_ ]?up\|swap.*(layer\|entry)\|drag.*(layer\|entry)"` 唯一命中是 `color_window.cpp` 的 `z_order`，独立数组）。**Duplicate**（`panels.cpp`）：`entries.push_back` + pool `push_back` 纯末尾追加。**Unlink**（`UnlinkEntryFromPool`）：只重写 `crystal_id` / `filter_id`，从不读写下标 |
| S5 | `ColorClassRefConfig.layer_idx` / `crystal_pool_id` | 位置引用 | **合规，无动作** | 层删除已由 `NotifyLayerDeleted` 补偿（§10.2）；重排 / Duplicate / Unlink 同 S3；pool append-only 故 `crystal_pool_id` 稳定（§10.2 已注明「当前不存在这个攻击面」） |
| S6 | `panels.cpp` `g_edit_request`；`app_panels.cpp` / `app.cpp` `g_pending_import_warning` / `g_pending_export_json_path` / `g_pending_action` / `g_pending_save_kind` | 信箱 | **合规，无动作** | `g_edit_request`：同一次 `RenderLeftPanel` 内写入、消费、清零，承载两个下标不承载模型内容——「单帧信箱」标签准确。`g_pending_import_warning`：一次性通知文案，`RenderImportWarningPopup` `std::move` 走并清空。`g_pending_export_json_path`：用户刚选定的 I/O 目标路径，由确认/取消两个显式动作消费。`g_pending_action` / `g_pending_save_kind`：**种子表的「单帧信箱（edge）」标签对这两个不准确**——它们在「未保存改动」弹窗链打开期间跨越任意多帧；但跨帧本身不是问题，它们持有的是**意图枚举**（待执行 New/Open/Quit、Save/SaveAs），消费时读的是彼时的活体 `g_state`，不持有任何模型副本，重同步无对象。正确标签：跨帧排队的意图枚举 |
| S7 | `analysis_panel` 的 `selected_entry`（字符串键）、`AnalysisSceneIdentity` + `ComputeAnalysisListFreshness` | 派生态 | **合规范例** | §10.1：纯谓词每帧比活体 `g_state`，`DoRun` / `DoRevert` 零新增代码——pull 式的正解形态 |
| S8 | `color_window.cpp` 直接编辑 `state.raypath_color` | 无副本 | **合规范例** | ImGui 教义形态：控件直绑模型，没有副本就没有重同步问题（弹窗做不到这一点，因为 filter 的文本行表示与 SoP 模型表示不同——owner 裁定不改成直绑） |
| S9 | S3 的「文档切换 / `ResetFrontendState`」分支 | 位置引用 + 模型副本 | **同根因，已修** | 每个 reset reason 都替换或恢复整个 pool，弹窗的位置引用与缓冲区全部失去意义，却没有任何 reason 关它。Immediate 下 §11.3 的 pull 已把「旧缓冲区污染新文档」堵住；**Staged 下未提交的编辑被合并规则保留，OK 会把旧文档的编辑写进新文档同位置的 entry**。修法 = `CloseEditModalOnDocumentReset()`，在 `ResetFrontendState` 里紧邻 `ClearAxisCustomMemory()` 无条件调用（同一理由、同一形状、不分 reason）；`ResetModalState()`（测试专用）= 它 + 测试才要的强制项，调它实现，两份字段集不会漂。测试：`test_edit_modal_document_reset_chain.cpp`（四个 reason 各一）+ `edit_modal/a_new_document_closes_the_editor_and_its_uncommitted_edit` |
| S10 | `GuiState::pick_link_source`（`EntryRef`，S4） | 位置引用 | **同根因，已修** | pick 模式期间卡片的删除按钮仍可点（pick 覆盖层只接管卡片本体的点击），而 `ApplyPickLink` 的边界检查只抓「掉出末尾」，中间删除后引用在范围内、静默指向前移进来的条目——**静默错链**。修法 = `NotifyEntryDeleted(GuiState&, …)` / `NotifyLayerDeleted` 对它做同一三态补偿；命中删除位置则 `reset()` 结束 pick 模式（把 pick 静默指向另一个条目比取消更让人困惑，与 Esc / 点空白取消一致）。共用的算术从 `CompensateLayerIndexForDeletion` 改名 `CompensatePositionalIndexForDeletion`。测试：`test_edit_modal_delete_binding.cpp` 8 例 |
| S11 | `app.cpp` `g_panorama_vp`（`PanoramaViewport`，742.3 M2-3） | 视口发布态（非模型副本） | **合规，无动作** | 与 `g_preview_vp` 同族的电平触发发布：Analyze 工作区每帧从会话态整组重算 `view`/lens/`visible` 并只在该帧绘制时置 `active`，不跨帧持有任何模型内容——陈旧读无对象（下一帧全量重算即当前真值），重同步问题结构性不存在。发布互斥（哪些视口本帧 active）由 `RenderWorkspacePanels` 分派点的入口清空承载

**依赖显式锁的副本清单**（规则第二句的落地）：今天只有 S2 一处。它的锁有两半——UI 半（`BeginPopupModal`）与代码
半（序列化器输出结构限定行集合）——两半都写在 `defaults_panel.cpp` 顶部的 copy-model 注释里。任何一半失效
（面板改成非 modal；或 `SerializeGuiStateJson` 开始输出 poller 会写的字段）都要回到本表重裁。

### 11.5 AC5 裁定：不在 `scripts/check_policies.py` 加机械门禁（含重新评估条件）

- 「视图侧模型副本 / 位置引用」是类型语义概念，不是固定文本模式（不同于 `check_new_refs.py` 的路径字符串、
  `check_new_gui_tests.py` 的匿名 `ctx` 参数）。本次三个真实实例形态各异：S1 是四个模型类型的 `static` 缓冲区，
  S9 是两个 `static int` 下标，S10 是 `GuiState` 里一个 `std::optional<EntryRef>` 成员——没有一个共同的语法特征能
  同时命中三者又不命中 `g_crystal_style` 这类纯 UI 偏好的 `static int`；按类型名单做正则会漏掉「看起来普通的 `int`
  其实是位置引用」，放宽又是一片误报。
- a50 的触发条件是**反复失误**；本次三个实例都是一次系统性普查主动找到的，不是「合入 main 后才被发现、证明 review
  拦不住」的复发。a51：防御机制的立项门槛是已证实的真实代价，目前只有一例。
- 人工替代物 = §11.4 的表 + 本节开头的「新增即追加一行」纪律。
- **重新评估条件**（任一成立即重提评审并考虑加门禁）：(a) `src/gui/` 新增了视图侧副本或位置引用而**没有**在
  §11.4 追加裁定、code review 放过、直到用户报告缺陷才发现——证明「文档 + review 纪律」不够；(b) 出现第二次
  「同类缺陷合入 main 后才被发现」的实例（不论是否与 S1/S9/S10 同源）。

### 11.6 Edit Entry 模式的三个生命期（2026-11-24，Staged 退役过渡）

窗内 `Immediate` 复选框退役后（827），编辑模式有三个互不同步的生命期，任何「保存直接写当前会话」的接线都是缺陷：

| 生命期 | 承载者 | 写者 | 读者 |
|---|---|---|---|
| Settings 工作副本 | `g_copy_doc` 的 `app.edit_entry_staged_mode` | 偏好复选框（不发布） | 偏好行的勾选态与 Save 预览 |
| 已保存偏好（含进程内 holder） | 覆盖文件 `app` 根键 + `user_defaults.cpp` 的 holder（启动 `LoadEditEntryStagedModeAtStartup` 播种，`CommitCopy` 成功写盘后发布） | 仅成功 Save | 开窗边界 |
| 当前会话模式 | `GuiState::modal_immediate_mode`（T-session，从不持久化） | 仅 `OpenEditModal` 的采纳（`g_active_modal != kOpen` 时读 holder） | 分派、每帧提交、手势门禁 |

采纳只发生在真实的关闭→开窗边界：跨卡切换 / Duplicate 重绑 / 参数跟随不重读；pick 完成重开是先真关闭再真重开，
按真边界采纳。偏好是 store-owned（`app` 命名空间第 5 成员，无 GuiState 字段、无 tier 行）——文档替换路径整体重置
GuiState（JSON import 显式丢弃个人默认），GuiState 承载会让文档操作改写用户选择；`kIneligibleScalarResetFieldCount`
因此保持 3。测试 harness 的基线是 factory（Immediate），经 `ResetUserDefaultsChannels` / `ResetTestState` /
`ScopedPopups` 三处钉回；gui_test 不做启动加载（visual 隔离纪律）。AC2 的跨进程持久化由真实应用冒烟承担
（2026-11-24 已执行，隔离 `--user-config`：进程 1 真机 Settings→Save Staged→Cmd+Q 正常退出 exit 0；进程 2 读同一
配置启动，开窗即 Staged modal；同进程内再存 Immediate 后不重启开窗即普通窗口；两进程退出码与截图均已存档）；
suite 内的 loader 单测与 Save gui_test 用例是这两半的常驻回归见证，不是跨进程证明本身的替代品——
gui_test 刻意不跑生产启动加载，它们抓不住 main 漏调 loader 这类接线缺陷。

---

## 12. UI scale 与画幅：意图、事件和派生结果分开

> 状态：as-built（2026-10-02）。这一节约束 Settings 的即时 UI 倍率、显示器 content-scale 变化、
> 主窗口 resize 与 `AspectPreset` 的交界；窗口几何与单位契约见 `gui-visual-language.md` §4.1/§9.5。

这条链有三种不同语义，不能因它们都参与一次 resize 而混为一个字段：

| 状态 | 语义 / owner | 转换规则 |
|---|---|---|
| `g_ui_scale_multiplier` + 最近 monitor scale | 会话输入；前者由 Settings 即时改写，后者由 GLFW callback 记录 | 任一变化只置 `g_ui_scale_dirty`，不在 callback 内碰 ImGui/GL；下一帧边界由 `RebuildForUiScale` 消费 |
| `aspect_preset` + `aspect_portrait` | 用户的取景意图（T-view） | 程序化 floor/scale/preset resize 必须保留；真正手工 resize 才转 Free。Match Background 与 1:1 的 Portrait 控件禁用，旧文档残留的 `aspect_portrait=true` 也不得反转其比例 |
| `aspect_clamp` | 从实际窗口与 chrome 派生的结果，不是意图 | 每次 preset 协调后从 GLFW 实际 content size 重算；工作区无可行解时仍保留 preset，但提示实际 preview ratio；Free 清空它 |

工作区小到 chrome 吃掉全部宽或高时，正比例预设仍被标为 clamped，achieved ratio 为 0 表示
不存在有效预览区域；界面提示 No preview area，不把不存在的比例显示成已经满足目标。

运行期的唯一编排入口是 `src/gui/ui_scale.cpp::RebuildForUiScale`：应用 visual language、重传字体纹理、
应用共享窗口几何、重协调 active non-Free preset，最后才清 dirty。`main.cpp` 只拥有 monitor 输入与帧循环
调度，`gui_test` 也调用这个入口；另写测试专用缩放算式或只断言 dirty 都不构成行为覆盖。
重建仅结算入口时的输入代际；若窗口调整期间又上报 content-scale，新的 dirty 保留到下一帧，
不能被当前重建尾部的清理覆盖。

`WindowResizeEvents` 以操作的下一次 event poll 为有界事务，同步 callback 与该 poll 内全部尺寸通知
都归属于程序化操作；每个结果立即重算 actual clamp，覆盖 target → OS 调整后的最终尺寸等多阶段
序列。无论成功、拒绝或没有 callback，事务都在该 poll 边界退休，不累计次数或保留历史尺寸。
无 resize 预期且没有同步 callback 的操作不打开事务；同尺寸 no-op 不获得任何回调豁免。
GLFW 不提供 callback 的操作来源，因此这段短窗口中的手工输入也服从程序化事务优先级；
下一 poll 恢复普通手工 resize → Free 语义。迟于结算的通知按新的外部 resize 处理。
事务外的尺寸事件先记录，待 `FinishWindowEventPoll` 看完本轮 content-scale 通知后再判手工 resize：
Win32 的 DPI 调整先报告尺寸、后报告 scale，不能在第一个 callback 就清掉画幅意图。
这个状态不落盘，也不是另一份画幅状态。
JSON export 对固定 preset 使用与窗口相同的 `ApplyAspectOrientation` 规则；Free/Match Background 没有可跨机器
复现的固定导出比例，仍保留既有 2:1 fallback，这与屏幕上的 Match Background 跟图像比例不是同一个承诺。
