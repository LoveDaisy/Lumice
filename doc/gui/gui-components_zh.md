# 设计：GUI 共享控件与裸 ImGui 调用拦截

> **接口提案。** 首个消费者是 Analyze 接入 presenter 的薄绘制层（3c）。视图只需指明用户在操作哪条记录、哪个字段或哪个命令。复选框的画法由主题统一，当前镜头是否允许 roll 由字段约束统一。[英文正文](gui-components.md)

Render 与 Analyze 继续共用 ImGui。11 月 25 日的反馈揭示了两个根因：同一种图层开关缺少共享形态，同一次字段编辑有两条准入路径。组件层按至少一年的服务期设计。远期若考虑系统 WebView + React，替换范围是整个产品。此次沿用既有面板位置、共同编辑字段的邻接关系及已裁定的窗口形态。区域、手势和更新关系归交互合同，外观归视觉语言（下文简称 VL）。[布局架构 §§0、5、8](gui-layout-architecture.md) · [Analyze 交互合同](analyze-interaction-contract.md) · [视觉语言](gui-visual-language.md)

## 1. 历史控件形态盘点

本节是切换前基线的历史普查；旧文件、窗口及控件的记录不构成 v2 保留义务。现役交互边界见 §5.3。

基线 `e94f68283`。以 `git ls-files src/gui` 的 132 条路径为母集，含资源、构建、GL 绘制、状态、后台工作与 I/O；在实现和头文件里查控件提交、本地辅助函数、键鼠输入、绘图、字段约束与原生对话框，再沿调用处核定用户动作。单数 `ImGui::` 会漏掉共享 overlay 和原生文件选择器。表内位置相对 `src/gui/`，**N 是该行列出的行为变体数**。同一表面可以同时承载记录行和拾取手势。证据来自源码，外观终裁留给实机对拍。

| 形态族 | N、变体与证据 | 分裂点及反馈归属 |
|---|---|---|
| F1 · 记录与列表 | **5**：只读文档表（`config_summary_window.cpp:110`）、可编辑对照表（`defaults_panel.cpp:757`）、可选或执行动作的结果表（`analysis_panel.cpp:1546`）、条目/链接选择器（`analyze_workspace.cpp:140`）、可拖放排序的卡片（`panels.cpp:1720`）。 | 共用表头可省掉每行重复的字段名。行的行为各异；excluded 和 Other 行不能当作结果选中（`analysis_panel.cpp:1668,1724`）。拖放卡片保留自己的形态。 |
| F2 · Overlay 控件组 | **4**：含角度折叠项的辅助线行（`app_panels.cpp:1310`）、含混合 All 的 marker 组（`app_panels.cpp:1527`）、导出子集（`app_panels.cpp:3620`）、Raypath 图层弹窗（`analyze_map_view.cpp:2955`）。 | **缺共享组件**。在 `183da9dab`，`analyze_map_view.cpp:2126,2243,2252,2271,2285` 有五处裸 checkbox，脱离主窗 overlay 的画法。当前弹窗已有主题化 Graphics/Labels 列、子行和不可用行。实时辅助线、截图限制和地图偏好各有存储归属，只共享单元格。焦散标记拥挤反馈要求可单独开关的一组。 |
| F3 · 受约束字段 | **3**：主面板注册标量（`app_panels.cpp:1795`）、Settings 的编辑副本（`defaults_panel.cpp:668`）、带独立值域与焦点遍历的索引形状单元格（`panels.hpp:169`、`edit_modals.cpp:1693`）。 | 同键在同一输入状态下应得相同约束（`field_editor_registry.hpp:103,191`）。禁用须给原因；可编辑但当前模式不消费的字段仍可写。部分数值编辑器没有对应的文档叶。Globe 问题涉及 F3 与 F4。 |
| F4 · 画布输入 | **6**：预览相机/照片/拾取仲裁（`app_panels.cpp:3036`）、全景 ROI（`analyze_workspace.cpp:323`）、地图天空/弧拾取（`analyze_map_view.cpp:3182,3224`）、局部晶体旋转/缩放（`analyze_point_view.cpp:3068`）、曲线游标拖动（`analyze_point_view.cpp:3961`）、分隔条拖动（`analyze_ui_widgets.hpp:198`）。 | **同一编辑缺少统一的约束入口**。滑条读 roll 约束，预览右键按下只查 `!full_sky`（`app_panels.cpp:3140,3184`），Globe 生效角为零却仍能改存值（`gui_state.hpp:863`）。发布线修复 `11e253f71` 改为按下即查同一约束。本基线仍是旧行为。可共享准入、捕获，ROI/天空点/弧的意义及滚轮归属各有定义。 |
| F5 · 曲线与空间绘制 | **3**：只读亮度剖面（`analyze_overview.cpp:1344`）、可拖动的贡献曲线（`analyze_point_view.cpp:3691,3898`）、可拾取的投影地图路径（`analyze_map_view.cpp:3245`）。 | 剖面的非有限断点、独立坐标轴上仍为有限值的 **log ρ**、以及天空投影接缝各有不同含义。深尾可读性由对数轴解决。有序折叠弧须能溯源拾取，点像须保留为点。可共享分段绘制与身份，坐标轴与物理解释归宿主。 |
| F6 · 表单与决策 | **4**：Edit Entry（Immediate 非模态、Staged 模态是该编辑器的两种提交策略，`edit_modals.cpp:3437,3802`）、独立/嵌入的光谱编辑器（`edit_modals.hpp:184`）、保存后留窗的 Settings（`defaults_panel.cpp:1582`）、破坏性操作的三选决策（`app_panels.cpp:3800`）。 | Compact/Expanded 只决定布局。Expanded 列裁切和 Compact chip 间距反馈要求在消费处缩放一次并采用实际内容宽度；各表单保留其提交时机。 |
| F7 · 原生路径选择 | **2**：选择已有工程/图像；选择工程、图像、配置、CSV 或诊断的输出路径（`file_io.hpp:350–358`、`file_io.cpp:4516`、`analysis_panel.cpp:1820`）。 | 过滤器、默认名因用途而异，空路径表示取消。截图选项先于系统对话框，Settings 可将系统对话框请求延至帧循环消费（`main.cpp:524`）。I/O 归宿主。此次反馈未发现独立的选择器缺陷。 |
| F8 · 命令与帮助 | **3**：自适应宽度的命令栏（`app_panels.cpp:500`）、稳定的概念帮助图标、随对象变化的悬停帮助（后两种见 `tooltip.hpp:9–29`）。 | 命令在纯图标与带文字档保留同一 ID。表格行按需使用悬停帮助。沿用工具栏与 tooltip 的实现。此次反馈无需增加帮助组件。 |
| F9 · 结果反馈 | **3**：状态/页脚（`analyze_ui_widgets.hpp:113`）、可换行的报告条目（`analyze_overview.cpp:1423`）、行悬停与地图高亮联动（`analyze_row_hover.hpp:15`）。 | 悬停是瞬态。超预算截断的 survey 需要明确标注结果范围。Parry 挂起反馈未确立新控件需求。 |
| F10 · 晶体示意 | **2**：预览面号（`face_number_overlay.hpp:129`）、三维姿态罗盘（`analyze_point_view.cpp:2425`）。 | 轴自由度肖像反馈涉及逐族几何和坐标系，不产生 overlay 输入控件。该物理问题和同期的 CI 时钟夹具修复均不进入最小集。 |

## 2. 最小组 API

**2.0 放置与单位。** 新的 ImGui 部件放在 `src/gui/components/`，位于 presenter 上方的 GUI shell。需要编译的文件加入 app 和 GUI 测试共用的 `lumice_gui_obj`（`src/gui/CMakeLists.txt:60`）。引擎 manifest 明确排除 shell（`cmake/lumice_layers.cmake:13`），因此组件归入 GUI target，不注册为引擎 view 层。复用 `theme.hpp` 的 `Checkbox`/`TriStateCheckbox`、`SliderWithInput`、`InfoIcon`、`SetWrappedTooltip`、`AnalyzeSplitter`、相机数学与滚轮区域仲裁。若迁移既有实现，只保留一个实现。以下 C++17 签名描述消费方式。`Rows<T>` 为只在本次绘制有效的指针和数量。ID 在父作用域内稳定，不能取可见标签、排序后下标或临时对象地址。

| 条款与签名 | 视觉与交互契约 | 入选依据与防误用 |
|---|---|---|
| **2.1 记录表** · `void DrawRecords(TableId id, Rows<Column> columns, TableLayout layout, RowBody draw_rows);` | 每列给稳定键、表头和值宽策略。回调取得受作用域限制的行/格写入器，按键开行并提交各格；组件配对 Begin/End。布局可选表头/续组、有界滚动冻结表头或随内容适配。遵循当前字体、格内边距和对齐（VL §§4.1–4.2、4.4）；缺值留空，行特有的详情可折叠。保留键盘焦点、行命中范围和可见行裁剪。 | F1/F2 共享字段结构，行内动作各异。调用方决定行是否可选。表格不二次遍历数据、推导排序或给续组强加表头。两列面板布局沿用原布局。 |
| **2.2 图层开关格** · `LayerEdit DrawLayerSwitches(RowCells& row, LayerKey key, LayerSwitch graphics, LayerSwitch labels);` | 两槽对应 §2.1 的 Line/Label 或 Graphics/Labels 具名列。每槽三选一：缺席、不可用并给原因、可编辑（关/开/混合）；混合态沿用主题三态。返回变更槽及布尔提议，或无编辑。不可用原因在行内常显，缺席才留空。共用表头，状态有颜色以外的提示（VL §§4.2–4.4）。 | F2 的两个窗口需要同样的点击范围与未选中描边。调用方提供首列、色块/透明度/折叠、聚合 All 的推导和子项联动。ID 取（表、行、槽）。偏好键独立于弹窗 GetID，重绘不写值。只有一个可见位的 presenter 图层保留一个槽。 |
| **2.3 注册标量** · `FieldBinding BindField(RegisteredKey key, const GuiState& input);` `std::optional<float> DrawScalar(ControlId id, const FieldBinding& field, float value);` | 绑定不透明且帧内有效，唯一来源是当前编辑对象的 registry。使用注册项的边界、刻度、精度、标签与适用条件。滑条静止时保持中性，紧凑对齐，支持精确输入，展示禁用原因或当前不生效说明（VL §§4.2–4.3、4.5）。仅返回实际获准的编辑，显示所需的钳值不会提交。 | F3/F4。接口不接受字面量边界或 `bool can_roll`。Settings 在自己的副本上绑定浮点叶。§2.4 的 roll 手势使用同一字段绑定。索引形状的值域与可空的注册查询留在原处。 |
| **2.4 画布输入** · `CanvasEvent RouteCanvasInput(CanvasId id, CanvasRect rect, const InputRoutes& routes, PressCapture& capture);` | 宿主给出有序动作、命中区域与滚轮归属。涉及注册字段的动作必须取得本帧 §2.3 绑定，roll 固定绑定 `renderer.roll`。其余动作沿用各自的准入条件。每次路由只采一次框架输入，返回阶段、获准动作、窗口坐标位置/增量或无事件。命中尺寸只缩放一次，帧缓冲坐标不再缩放（VL §4.1）；画布尺寸遵循 §9.6 的稳定性约定。 | F4。拒绝发生在捕获和写入之前。持有期间只复核已捕获动作的字段约束，修饰键、悬停或位置变化不改分支。Esc、宿主消失或切文档时取消，吞压至释放。宿主持有唯一一份 T-session 锁存（状态治理 §§2、10.2）。Analyze 按显式拾取、Alt 直接定位、marker、orbit 的顺序仲裁，按下获准且未拖动才走释放拾取。保留全景 ROI 与地图天空命令的区别，以及当前滚轮区域归属。 |
| **2.5 曲线绘制与拾取** · `std::optional<NodeHit> DrawCurveInk(CanvasRect clip, Rows<ScreenRun> runs, Rows<EventMark> events, const CurveCursor& cursor, PickRequest pick);` | 在画布内绘制已投影的弧段、点像和精确事件标记。每段携带原曲线/节点引用，§2.4 的拾取请求只能返回真实可选节点。段命中返回关联节点或无节点，不能用任意事件姿态造节点。游标与选中态用主题角色，小面积强调色，文字与线条随缩放；状态须有颜色之外的表达（VL §§3、4.1–4.3）。 | F5 与 3c 要求拾取与可见几何同源。宿主切断投影接缝，裁剪保留源下标，按 presenter 标示缺测并提供对应坐标轴。组件不跨缺段插值、生成样本、定义新的密度轴、重建 trace 或发查询。 |
| **2.6 命令组** · `std::optional<CommandKey> DrawCommands(GroupId id, Rows<Command> commands);` | 命令给稳定键、标题、可用性/原因及角色（动作或单选）。槽位等高，选中沿用现有样式；窄档图标保留 tooltip 与 ID（VL §§4.2、4.8）。在工具栏使用现有尺寸档位。 | 3c 需要选择骨架、恢复跟随推荐以及显式导出等动作。点击返回命令身份，业务方决定执行。选中态对应选择模式，手动覆写可与推荐值相等。重复选取已选模式无动作；Follow 是独立命令。 |

**2.7 状态边界。** 组件借用本帧值并返回编辑或事件，回调与屏幕线段均不留存指针。焦点、active ID 和滚动交给 ImGui。宿主已有的 T-session 展示偏好及按压锁存沿用原生命周期，像素几何和悬停反馈为派生量。结果绑定游标和层可见性归 presenter（§5）。字段持久化、dirty 与副作用、模态副本重同步、显式保存默认值均遵循状态治理。只有字段适配器需要认识 GuiState。F6–F10 复用已有职责，不引入通用模态基类、系统对话框管理器、图表库或另一套设计 token。[状态治理 §§2、4、8、10–11](gui-state-governance.md)

**2.12 Render 字段组件。** `FieldLayout` 复用 `panels.hpp` 已有的 `LabelPlacement` 权威定义：Render 默认标签后置，新设计窗口可前置，表格格内可省略标签。`BindField` 接受各类 primitive 注册项；`DrawScalar`、`DrawIntField`、`DrawBoolField`、`DrawChoiceField`、`DrawColorField` 核对类型，读取当前编辑副本的适用性、禁用原因和当前不生效说明，借用值并返回 optional 编辑。重绘或显示钳值不写回。Choice 宿主提供已有的值/名称表及序列化映射；存值与生效值不同时，宿主传入生效显示值。颜色借用 RGB 三元组。连续编辑在同帧返回，staging、释放提交和副作用归宿主。

已注册 View 行通过 `FieldLayout::slider_id_suffix` 保留宿主当前 ID scope 内原有的 label-derived slider/input ID；事务状态按 input ID 区分，默认的 key scope 标量身份保持不变。`AcknowledgeScalarEdit` 传入相同 layout。registry 的 `EditRegisteredFloat` 应用适用性、范围、Presenter edit 与字段声明的 LookAt 解锁意图；View 行、注册替代编辑器、滚轮及轨道/roll 手势共用这一步，手势增益和角度 wrap 仍由原宿主负责。已准入的非零 orbit 即使被限位挡住也结束 LookAt 跟随意图；未改变数值的标量编辑保留锁定。绘制有界字段不会发布仅用于显示的钳值。

`DrawDomainScalar(id, ScalarSpec, value)` 服务无静态文档键的集合索引字段（axis、shape、proportion、layer probability）。领域 owner 提供边界、格式、刻度和适用性，不向 registry 发明索引键。它复用 `SliderWithInput` 的标签前后置及显示钳值抑制。`DrawValidatedText` 借用以零结尾的宿主缓冲区与当前校验错误：错误用语义填色及常显说明表达，Enter 仅对合法文本返回 `TextEdit::submitted`，另以 `entered` 独立报告包含非法草稿在内的原始 Enter 事件，供宿主导航而不接受草稿；Esc 恢复 ImGui 激活时文本并返回取消，Tab 返回导航事件而不抢框架焦点遍历。尾随动作在同一输入行预留设计宽度；组件不校验领域、不另存文本镜像。

`DrawDomainScalar` 另支持窄 Spread 格子的纯输入形态与显式键盘焦点请求，不另造数值控件。外部文档值变化时才重载活跃数值编辑事务。`DrawValidatedText` 尊重已排队的保留光标重载（Filter Enter 交接拥有该策略），不会用 select-all 覆盖它。


标量编辑经存储投影或量化的宿主，在同帧同步处理返回的编辑后，立即于绘制时相同的窗口与 ID scope 调用 `AcknowledgeScalarEdit(id, ReadFloat(document))`。它记录实际模型反馈，包含量化后的无变化；活动文本与激活快照仍由 `SliderWithInput`/ImGui 持有。Lamp 主表单、Lamp Scene 与注册编辑器使用这项交接。共享事务另记本次活动输入已消费的数值，抑制空闲帧及 Enter/失焦时对同一草稿的重复提交，避免投影累积漂移；外部变化、新激活、Escape 及滑块交互清除这项记录。后续模型变化仍精确比较并重载全选，包含键入下一帧的一 ULP 外部变化；不按显示精度设重同步容差。Enter/失焦与 Escape 延续既有 ImGui 行为。滑块与输入框两种布局均由本帧滑块操作优先于输入框失焦回传；键入后的首击直接应用滑块值一次。跨窗口操作若在本控件绘制前接管焦点并改变模型，已失焦输入仍消费失焦状态，但丢弃旧文本回放；仍活跃的输入保持外部重载和 Escape 语义。直接存储返回 float 的宿主无需确认反馈。

**2.13 命令换行。** `CommandLayout::columns` 每 N 项起新行，`wrap_width` 在下一项超过设计宽度前起新行；零关闭该限制，两者合用时先到者生效。稳定 ID、已选单选项无操作及原来的 command 样式保持。换行锚定命令组实际放置的 x（包括偏移的卡片动作栏），不退回所在窗口左边界。已有 toolbar 的 `slot_width` 仍为已缩放窗口坐标。`equal_width` 按活字体最长标题给全部槽等宽，只在实际内容宽度不够时换行；Lamp 光束预设复用此入口。

**2.14 浮窗与决策宿主。** `components/window_shell` 的 `DrawFloatingWindow` 统一稳定 ID 与可变标题、Begin/End 配对、`PrepareFloatingWindow`、NoDocking 和缩放后的默认/最小尺寸。工具和真模态共用 `SetNextOwnedToolViewport`：即使拖回主窗矩形也保留独立原生视口，避免已合入主视口的工具无法前置于独立 sibling。Inspector 保留专用外壳，显式消费同一策略。`viewport_ownership` 在首次显示前落实 ImGui 父链，销毁/重建时更新平台归属与激活关系；macOS 仅保留逻辑父链，不用 AppKit child，以支持各屏独立 Spaces 的跨屏拖动。菜单自然归属实际宿主，不逐控件补 TopMost。共用的 GLFW focus 回调保留后端回调链，只在真实激活事件重排 sibling；有真模态时保持其高于无关工具，并保留自身 popup 子链。原生重排不主动激活或夺焦点，销毁视口前恢复回调。安装在 GLFW backend 初始化后，恢复在 backend/context 清理前；隐藏用例和标志检查不构成跨应用证据。窗口盘点、平台边界与试用步骤见[视觉规范 §9.8](gui-visual-language.md#98-窗口层级与应用激活)。

宿主显式持有 `FloatingWindowState`，其中含 scale 跟踪、原有 `HeightFollowsContentState` 和 `FlexPaneState`，不引入松散文件静态量。可选内容跟高在手动改高度后停止，scale 变化重置测量。`DrawFlexPane` 为唯一可滚动主体，接受首选/最小设计高度与底栏预留；实测固定 chrome 参与下一帧窗口下限。布局或文档生命周期变化时宿主重置这些视图态。

`ModalDialogQueue` 按稳定 uint64 身份排 confirmation/notice/custom 请求，不存 model 指针或回调；重复 pending ID 幂等。`DrawModalDialog` 仅借用本帧 custom body，串行呈现并按请求 ID 返回接受/取消。Confirmation 提供 Confirm/Cancel，notice 提供 OK，custom 由 body 返回结果；Esc 和标题关闭统一取消，嵌套 popup 保留自己的 Esc。业务写入与 staging 回退归宿主；`Clear()` 终止待呈现请求，不伪造业务接受。

**2.15 卡片列表。** `components/card_list::DrawCardList` 借用完整 uint64 实体 ID。Compact 提供选择、被动正方形缩略图和垂直居中的标题/副标题/badges；Reorderable 增加宿主提供的语义命令和同列表拖放，返回 `{from_id,to_id}`，不修改集合。参与开关是显式 `toggle` 命令，不再内置 checkbox 列。`inner_padding` 默认 6 设计单位，统一内缩所有槽；`body` 可替换文字行，透明交互 footer 限于中列，与缩略图并排而非位于其下。动作栏独立于卡片选择区，footer child 拥有自己的输入命中。边框最后绘制且笔画内缩，避免裁剪；不再有选中侧条。

`Card::link_group` 是宿主派生的 1-based 共享组序号，0 表示独立。低饱和组色只用于 `link` 命令或紧凑卡右上角 badge；`number_link_group` 加组号，`link_tooltip` 提供兄弟条目列表。跨列表共享 `CardRelations`，每帧缓冲 hover，兄弟反馈不受绘制顺序影响。宿主提供 `selected`、`selected_link_group`、`editing`：静止用主题 Border；悬停用 Accent alpha .55 实线 / .40 虚线，均 1.5pt；选中用 .75 实线 2pt / .50 虚线 1.5pt；编辑用 1.00 实线 / .65 虚线，均 2pt。编辑高于选中高于悬停，主条目实线、兄弟虚线。文档/列表生命周期变化时重置关系瞬态。`CardListState` 只保留 creation pulse：非零序号变化为仍存在的 ID 触发一次，DeltaTime 到期或目标消失即清除。Link pick 在按下时选择，普通选择/拖放在释放时完成。Render 与 Analyze 共用 `CrystalCard` 投影和缩略图适配器，仅 Render 提供四命令动作栏与 Weight footer。

Edit Entry 使用浮窗/Flex 外壳、右上角布局切换和共享 Choice tabs/Axis 标签/分布控件。Compact 先共享状态/布局行，再参与开关/Weight 行；Expanded 合为一条顶栏。标题栏关闭是唯一关闭入口，不再预留底部动作行。六种 Axis 标签与 `Label:` 同行，仅在实际宽度不足时换行；五种分布选项保留自然宽度。Flex 首帧预算后实测真实固定 chrome，用户接管高度后填满保留尺寸。领域/预设/草稿/等价光路策略仍归无框架 presenter，视图只保留布局、焦点、轨道观察与 Chip 展开。

**2.16 共享测试夹具。** Header-only 的 `test/support/gui/scene_builder.hpp` 在本地构建 `GuiState` 值，不依赖 ImGui 或分配 engine。`presenter_harness.hpp` 提供 `FakeEngineSession` 和 `DriveMilliseconds`：按整数毫秒交付显式 observation，不过滤过期 epoch、不 sleep、不复制产品生命周期策略；测试泵真实 presenter/reconciler。两者可由 headless `gui_unit_test` 与 `gui_test` 共用。`gui_test_harness.hpp` 提供唯一目录 RAII `TempDir`、隔离 `ScopedFrameContext` 与配对 `ScopedTestModal`；隔离 context 不可在 live GuiFunc 内创建。轻量组件契约位于 `test/gui/functional/test_components.cpp`，本组件集测试不创建 `LUMICE_Server`。

**三维交互复用。** `util/object_orbit.hpp` 是无框架的唯一权威：180 设计像素/弧度、水平减 yaw／竖直加 pitch、±1.5 弧度限幅，以及 right/up/front 基。`components/object_orbit` 把一次获准的画布事件转为编辑，保留 Inspector 的缩放/复位策略。Crystal 用默认基，u-Sphere 传入原有的光路相对参考轴；Lamp 只转换角度单位和 90° 方位零点，保留平移、拾取、光标锚定的 span 缩放与视图复位。Side 从默认基起转；Top 使用正交顶部参考基，避免极点跳变和水平死轴，Side/Top 测量预设保持正交；从预设起转进入透视 3D 并保留该参考朝向。不得二次采样鼠标。三处罗盘都用 `components/frame_compass.hpp::DrawFrameCompass`，保留右下、深度排序、主题 RGB 和 World X/Y/Z／Crystal x/y/c 标签。Entry Edit 的自由四元数轨迹球及表达姿态的轴图元不是同一语义，继续保留。

`util/perspective.hpp` 统一无框架的垂直 30° FOV、半角正切、视距及 OpenGL 投影矩阵。CrystalRenderer（Entry Edit、Inspector Crystal）使用 float 特化，保留归一化晶体的裁剪策略；Lamp presenter 使用 double，从唯一的目标深度 `vertical_span` 推导视距，远近裁剪随米制视距按 1e4/1e-4 缩放，不照搬晶体的 0.1/10 带。Fit 根据几何及标记半径解透视侧面约束，`ProjectSegment`/`ProjectPolygon` 在除法前裁六个视体平面，点及手柄由 `Visible` 准入。位置拖动与捕获的物理平面求交；层界共用 `LayerAnchor`，横向锚点只随水平场景范围，不随正在编辑的层高漂移；单轴反解投影直线的有理深度参数，禁用屏幕增量的固定线性米制换算。光轴使用捕获深度的射线/平面轨迹球，半角沿投影圆弧的透视导数求解；退化时只保留可观测轴，偏移抓取不跳变，Esc 恢复按压值。以上仅为视图交互，不是仿真裁剪或新文档字段。

Lamp 的无框架 `Handles` 给出最终屏幕点柄、真实锚点、半径及轴柄连线身份，绘制和 `Pick` 共用。单轴柄从灯心到端点连续可见、可命中；重叠只避让屏幕点柄并画引线，不挪世界值，点优先于连线。跟随模式在布局/拾取之前去掉光轴柄；捕获后锁对象身份，不因移动再次择近。`BeamDisplayLength` 统一局部光锥、光轴和手柄示意长度，不依赖观察距离、晶层高度界或 Range。线段保留精确的晶层/范围内外分类，不再用半透明扇面暗示照亮体积。Fit 不纳入参考平面边框，但包含其高度锚点。常驻离地读数和指向操作点的标签引线保持远距可读性，不挪物理锚点。字段与手柄复用注册帮助，拖动中的目标量放固定底栏；半径字段独立于位置轴身份，不因拖位置而误高亮。

## 3. 裸调用 checker 规范

**3.1 输入与收编单位。** `--staged` 比较 HEAD 与 index，用 index 中的目标版本；`--range A..B` 读取提交 B，CI 将 merge base 作为 A。按 `scripts/check_new_refs.py` 的思路取零上下文 diff 的目标侧新增行，开 `-M`，不开副本检测。沿用 `scripts/check_new_gui_tests.py` 读取完整上下文的做法。文件域为 `src/gui/**/*.{h,hpp,inl,c,cc,cpp,m,mm}`，含目录根下文件。跳过删除。同域重命名只查改过的行；复制与新建查整个目标。策略域发生变化时，即使只改注册表，也按新规则查整个目标。同域重命名的存量路径可随同一 diff 转移登记。读不到 blob、范围无效或已匹配的调用括号未闭合，均报 checker 错误。

**3.2 判定顺序。** 裸用指在许可的实现或基础操作之外直接调用 ImGui。单提及 ImGui 类型不触发。下表自上而下，只有提交入库的登记和规则具有豁免效力。

| 位置 | 对受检调用的判定 |
|---|---|
| 测试、第三方库、GUI shell 以外 | 超出此闸范围；`test/` 可直接驱动 ImGui。产品 UI 仍须留在 GUI shell。 |
| 已登记的组件实现 | 可调用原生底座。引入组件时登记 `src/gui/components/` 下的**精确实现文件**，含承载 inline 实现的头。目录下出现未登记源码即配置错误。另有一处按函数豁免：`src/gui/theme.cpp` 中 `lumice::gui::Checkbox` 的函数体可以调用 `ImGui::Checkbox`。不会因一个 helper 放行整份 panels TU。 |
| 框架诊断直通 | 仅 `src/gui/main.cpp` 可以直接调用 `ImGui::ShowDemoWindow`、`ImGui::ShowMetricsWindow`。debug 构建和诊断窗口自身没有整窗豁免，“Include raw log” 仍是产品控件。无行内豁免。 |
| 已收编的绘制代码 | 组件和存量精确路径以外的受检源码**默认严格**，包括建在旧目录里的新文件。新交互组合（含 3c）归 `src/gui/views/`，其中路径始终严格。仅下列基础名字可以直接调用；适配层可调用已有的语义控件。 |
| 已登记的存量文件 | 拒绝 `ImGui::` 后恰为 `Checkbox`、`CheckboxFlags`、`SetTooltip`、`SetTooltipV`、`SliderFloat`、`DragFloat`、`InputFloat`、`InputInt`、`Combo`、`ColorEdit3`、`ColorEdit4`、`BeginPopupModal` 的调用。使用主题 checkbox/可换行帮助、注册或 domain 字段、choice/color 字段、validated text 与 dialog host（§§2.12–2.14）。其余直接入口尚不受存量 ratchet 限制；旧窗口新增行同样受检，未触及的存量调用不构成迁移义务。 |

引入闸时，用当时范围内的产品路径初始化存量表。此后它只允许删除或经检测的一对一同域重命名。其他新增条目、跨表重复、登记路径不存在、在 `views/` 或 `components/` 中登记存量路径，均为错误。删除存量登记会将仍存在的文件升级为严格。

严格域的基础名字逐项匹配，无前缀通配：`Begin`、`End`、`BeginChild`、`EndChild`、`SameLine`、`NewLine`、`Spacing`、`Separator`、`Text`、`TextUnformatted`、`TextWrapped`、`TextDisabled`、`AlignTextToFramePadding`、`PushID`、`PopID`、`GetContentRegionAvail`、`GetCursorScreenPos`、`SetCursorScreenPos`、`GetWindowPos`、`GetWindowSize`、`GetFrameHeight`、`GetTextLineHeight`、`CalcTextSize`、`GetStyle`、`GetColorU32`、`GetWindowDrawList`、`Image`、`Dummy`。这些入口用于布局、测量和被动绘图。记录表、按钮、选择行、滑条、隐形 hit target 和输入采样应走 §§2.1–2.6 或已有控件；例如 `BeginTable`、`Button`、`Selectable`、`SliderFloat`、`InvisibleButton`、`IsMouseClicked`、`GetIO` 均不在清单内。薄绘制层可调用现有文件选择器、文本输入或分隔条。变更策略清单须在同一变更中给出具体消费者和理由。

**3.3 词法与边界。** 对完整目标文本按 C++ 拼写分词，保留由 LF 划分的物理行号。跳过注释；普通字符串、字符字面量和原始字符串作为不透明 token。匹配可带前置 `::` 的 `ImGui :: identifier (`，找到配对右括号，处理嵌套参数。只要跨度内任一非注释 token（含实参和字面量）占用新增行，就检查该调用。调用中只新增独立注释行不会触发；把代码换行形成新增行会触发。各预处理分支及宏替换体均按拼写检查，不展开宏。产品 GUI 源码含组件均要求规范限定名，禁止新增 `namespace X = [::]ImGui`、`using [::]ImGui::...`、`using namespace [::]ImGui`；对此从声明开头匹配到分号，沿用同一触发行规则。`Other::ImGui::X` 不作全局 ImGui 处理。主题函数豁免仅匹配实际花括号定义。违规输出目标路径及行号、限定名、域、替代入口或条款；任一违规即非零退出。

| diff 情形 | 预期 |
|---|---|
| 旧 popup 新增裸 checkbox；仅改已有多行裸 checkbox 的值参数 | 两者均拒绝。在调用外改邻近标题或删除该调用均放行。 |
| 新薄视图中加 `ImGui::BeginTable`；已登记的记录表组件中作相同调用 | 前者拒绝，后者放行。未触及的旧布局表无需收编。同目录新增的兄弟文件从本次起持续严格。 |
| 新画布视图调用 `ImGui::IsMouseClicked` 或 `GetContentRegionAvail` | 前者拒绝，后者属于测量。已登记存量文件中改动鼠标调用，初版词法闸不覆盖。 |
| tooltip 字面量含 `"ImGui::Checkbox(...)"`；旧域内纯重命名；复制含该裸调用的旧文件 | 字面量与同域重命名放行，副本拒绝。原始字符串内的 shader 文本同样跳过。 |

**3.4 渐进收紧。** 组件和合法替代先落地或与拦截原子落地，再启用相应规则。旧窗口新增交互须调用组件或委派严格视图；编辑无关行只检查该 diff。旧文件剩余裸调用逐个处置后才整文件升级。把新交互塞进旧函数、经宏别名或函数指针间接调用、从 GLFW 读输入、手绘控件等均在此词法闸的证明范围外，评审应核查这些边界。存量表只记路径，不设逐调用债务基线和行号豁免。发现真实漏网且有合法替代，再扩规则，并为两种 diff 模式补放行和拒绝夹具。本设计只规定行为。

## 4. 分波收编与验收

1. **首个消费者。** 先贯通一条 3c 的 presenter → 组件 → 命令 → presenter 交互（§5）。组件可用时引入对应的机械拦截，保留 shell 区域与共享相机。
2. **触及旧表面。** 按当前变更把该控件、记录或手势端到端迁完，包括同一编辑的其他入口。保留 ID、焦点、数据归属及取消语义。改窗口标题或错字不触发兄弟控件迁移。替换旧实现后按 §3.4 决定整文件升级。
3. **每波实施证据。** 交付机械 diff，列出移除的裸调用/重复约束、共享实现、剩余调用方、判表正反例的结果。实际操作一次，并做负对照。图层格覆盖总开关关闭、缺席与禁用及其原因、混合 All 和单纯重绘不写偏好。Globe 被拒的按压须同时保持捕获状态、roll 存值与发布值；允许的镜头仍能 roll。静态截图不能证明这些动作。视觉对拍须固定场景、UI scale、视口和输入状态，裁切问题另比宽/窄与高缩放。优先用已有覆盖该表面的 gui_test 引用图（如模态缩放的 `modal_layout_crystal_prism.png`）及未变动的对照区域；缺图时提供同一实际窗口前后成对截图。检查表头对齐、未勾选描边、禁用理由、字形裁切和焦点；涉及色值时取样。预期外观变更由人终裁，刷新引用图或像素分数不足以单独验收。这些是**后续实施**的验收义务。[测试架构 §§4.6、4.11](../testing/testing-architecture.md) · [视觉语言 §8](gui-visual-language.md)

## 5. Analyze 薄绘制层（3c）接口约定

**5.1 每帧职责与数据流。**

| 归属 | 输入 → 输出 | 边界 |
|---|---|---|
| 无框架依赖的 presenter（`src/presenter/analyze_viewmodel.hpp:25–161`） | C 值/结果与语义命令 → `CurveSet`（成员、来源、含点像的段、事件、覆盖度）、Profile/Blur/Chromatic 摘要、骨架选择、层可见性及结果绑定游标。 | 无 ImGui、布局、帧时钟、持久化 GUI 文档或文件选择。 |
| 薄绘制适配器 | 读取当前 presenter 与已有视图/相机，投影并裁剪至本帧屏幕，将可见几何关联真实源下标，排布区域并供应记录行。组件返回的编辑派发给**当前** owner（如 `SetLayerVisible`、`SelectArcNode`、`SelectSkyPoint`）。换结果后丢弃旧命中，无版本的下标不得跨帧或结果使用。 | 不再装配曲线、推导物理量、列举第二套准入条件、保存可变图层副本、持有结果或重释状态/覆盖度。开窗与切图层均不触发分析。 |
| GUI 组件 | 借用行、字段约束、投影段、事件与当前游标 → 提交控件和图元，返回编辑、获准手势或带源身份的命中。 | 不查 C 接口、不拥有 C 句柄、不调用 presenter setter、不保存场景或标 dirty。画完不代表结果完整。 |

以地图拾取为例，适配器投影当前 `Curves()` 的可见段。获准的按压静止释放（§2.4）后，§2.5 返回命中所关联的源节点，适配器在同一结果上调用 `SelectArcNode(curve, node)`。下一帧联动视图读取 `Selection()`。如派发前已更换结果，丢弃该命中。独立的天空拾取动作直接派发 `SelectSkyPoint`（I6）。

**5.2 八条接线核对。** 表中符号来自 `src/presenter/analyze_viewmodel.hpp`。核对位置是 presenter 与适配器的接口。

| 条款 | 3c 消费义务 |
|---|---|
| I1 · include 面 | 新 Analyze 路径使用 presenter，以及用到的公开能力头（按需 `lumice_analyze.h`、`lumice_editor.h`；引擎测试搭建用 `lumice_engine.h`）。不得引 analytic 内部头、`core/`、`config/` 或旧 `lumice_raypath.h`。各控件按实际依赖 include。 |
| I2 · 结果交接 | `TakeResult` 按引用接收**新鲜的独占槽**，禁从复制的 C 指针别名构造。交接后寿命归 presenter；组件调用结束即释放借用。[C API 生命周期 §9](../interfaces/capi-lifecycle-architecture.md) |
| I3 · Profile 来源 | `ProfileCurve` 使用所选成员保留的不可变源和 `source_curve`，不用屏幕重新采样或从折线重建 trace。保留重合的不同物理成员、覆盖度及分支身份。 |
| I4 · 可见性 | 只画 `LayerVisible(layer)` 的层，实际编辑时派发 `SetLayerVisible`。隐藏所选曲线会移去图元和命中区，但保留游标。已有地图开关不能当作 `CurveLayer` 的另一份存储。 |
| I5 · 骨架 | 从轴定律取得 `Recommendation`；`ChooseSkeleton`/`FollowRecommendation` 仅改显示流形。有效族或 roll 改变才使旧结果与游标失效；`Adopt` 总清选择，即使结果看上去完全相同。不在每帧或无效应的推荐更新时重置。 |
| I6 · 关联与独立拾取 | 真实的 `(curve,node)` 经 `SelectArcNode` 也会设置 sky；`LinkSelectedFiber` 使用该字面成员的精确弧姿态作为热种子。`SelectSkyPoint` 清除弧选择，独立 sky 无热种子。不能取最近可见节点补造对应关系。 |
| I7 · 三维 | `point_query_required` 时请求或等待真实天空点，交给点查路径。禁止为 dim=3 编出前向轨迹、虚假关联或伪装成成功的空图。真实返回的 fiber 仍可绘制。 |
| I8 · 名称与光学 | 事件名和曲线名经 `EventName`/`CurveName`，展示 presenter 的摘要。`internal_index == -1` 指位置色散，`>=1` 指特定的一次内部 TIR 转折；两者和离散波长采样分别展示。 |

**5.3 V2 交互边界。** 现役 [Analyze 交互合同](analyze-interaction-contract.md) 负责主工作区与 Inspector 边界；§1 历史普查不要求切换保留旧行为。主工作区仅负责 MC 发现与筛选：共享场景条目、Analyze Run/Stop、Whole sky/Point cone ROI，以及 AnalysisList 的能量/累积占比、误差界、P/B/D、搜索、CSV 和 Exclude。选中光路只显示紧凑身份摘要与一个明确的 Inspect Path 入口，不重建自动诊断卡片树。

AnalysisList 身份、结果寿命、分组与搜索导航归 presenter/宿主；§§2.7–2.8 只绘搜索框并揭示指定记录。CSV 与 Exclude 是宿主语义命令，不是表格单元格的文件操作或组件自持的场景修改。异步查询采纳、取消与停止握手归 runtime。不可用、partial、拒答与截断答案保持原因可见，不能编造成功空图。

Path Inspector 的 Sky Map、u-Sphere 槽位、Crystal3D、Physical Profile、Controls/Readouts 共用一个绑定结果的 arc/sky 游标。Wide/Compact 不产生第二游标、查询或图层存储。四个原生曲线层不是旧 overlay 组的兼容映射。新路径只消费 presenter 与 v2 能力面（I1）；旧诊断卡片、载荷/refiner 约定与两个独立检视窗不构成保留义务。组件边界不裁定物理解释或预期外观。

**Lamp 表单适配。** 主窗和子窗沿用 Render 的后置短标签同排行及前置复选框；删除无消费者的 above-label 档，真正窄宽仍按组件已有测量回退。注册表的 `panel_label` 不改变 key 或 Settings/Summary 的完整 `label`；`help` 给整行提供同源操作提示，禁用原因优先。`DrawSectionHeading(text, help_id, help)` 为主题 InfoIcon 在分隔线中留位，主窗入口与子窗共用坐标概念文案。`compact_exact` 选择两位常用读数、极小非零的有效位及输入激活前的 `%.9g` 精度；不舍入模型或滑杆结果，非 Lamp 消费者格式不变。`slider_domain` 只约束轨道，旁边输入保持物理域；半径用既有平方根映射。光束预设及取消跟随的原子语义归 presenter，不在视图写多字段。

`DrawDomainDouble` 为会话内 double 边界提供可选的紧凑常态格式（`%.6g`）。鼠标或导航激活时，
在 ImGui 捕获编辑缓冲之前切换为 `%.17g`，重绘与未修改的 Enter 不改变模型精确值。外部模型变化
仍由既有的精确位比较重载活动输入。距离剖面启用此选项，其他使用者保留原格式。
共享画布路由可声明非默认鼠标指针，按同一命中优先级显示边界调整、内部平移和创建提示；
声明指针的路由也用语义命中判据判断悬停。按下后保留已捕获路由的指针，不重新分类操作。
