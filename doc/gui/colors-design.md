# Colors 设计与引擎接口 · 给整个 population 配色，再给部分光路改色

2026-12-19 · §1 是下一版 GUI 的交互设想，尚未实现。§2–4 的归属与显示规则已可由配置、CLI 和引擎接口使用，见 §5–7。现有 GUI 和未显式启用新版的配置仍使用[原设计](gui-custom-spectrum-and-raypath-color.md)。

给 Population 1 染红，再把它的 `3-5` 染黄。用户应该看到黄色的 `3-5` 和红色的其余光路。新增一个尚未上色的 population，运行后就能看到它的自然光谱色。把红色拖到黄色上方时，两条弧交叉处的外观可以变化，`3-5` 仍然属于黄色。

## 1. 从用户操作理解规则

| 用户操作 | 预期结果 |
|---|---|
| **Paint population** | 选择场景中的一个条目和颜色。给该条目通过物理 filter 的全部光线上色。允许选择没有 filter 的条目。 |
| 在 Edit Entry 修改光路、P/B/D、Include / Exclude，或移除 filter | 颜色卡片只读显示当前 filter 摘要。重新模拟后，整组颜色自然跟随该条目实际放行的光线。只有 Edit Entry 编辑物理 filter。 |
| **Custom rule** | 独立指定光路子集。支持不同散射层和晶体上的条件，以及 any / all 组合。物理 filter 挡掉的光线无法被着色规则恢复。 |
| **Copy from filter**（如保留） | 一次性复制可表达的条件及其对称设置。明确标出独立副本。遇到 Exclude 或无法完整表达的组合时，解释限制并引导使用 Paint population，避免把排除项当作要画的部分。 |
| 新建或导入成功 | 自动选中并显示新颜色卡片，使接下来的改色操作落在新项上。选中项、Solo 和 Painter 叠放顺序各自独立。 |
| **Unpainted rays** | 新工程默认 Natural colors，可切为 Hidden。Full Spectrum 始终可以查看整个场景的原始光谱结果。 |

当前的 [Whole](../../src/presenter/engine_scene_bridge.cpp) 已能表达某层、某晶体通过物理 filter 的全部光线。它不需要复制 filter 文本。现有颜色引用用层和晶体定位，[同层重复使用同一晶体会产生歧义](../../src/config/color_gate_table.cpp)。确定条目身份时需覆盖 Link、Unlink、重排、删除和重开工程，不能在引用失效后悄悄转到另一个条目。

### 两处 P/B/D 的作用范围

- [Edit Entry](../../src/gui/edit_modals.cpp) 在整个物理 filter 上设置一组 P/B/D。一个 filter 内的各个 OR 行不能各选一套。
- [Colors](../../src/gui/color_window.cpp) 在每个颜色条件（ref）上独立设置 P/B/D。两条自定义规则可以分别写 `3-5` 和 `3-5 [PBD]`。比较时采用[光路标签等价语义](../raypath/raypath-symmetry.md)，按实际展开后的集合判断。勾选数无法表示集合大小，展开也可能产生重复项。
- 当前 [Import from filter](../../src/presenter/color_class_presenter.cpp) 复制单原子行，跳过复合行，新 ref 默认打开 P/B/D，之后独立于源 filter。B 会交换 1 和 2，所以保留旧文本 `4-1-7-2` 的规则仍可能命中新路径 `4-2-7-1`。关闭颜色规则的全部对称时，这两条路径就有区别。现有表现容易让用户以为卡片只是没有刷新。

## 2. 每条光线只归一类

物理 filter 先决定光线能否到达观察者。对每一条到达的光线，按以下次序确定归属，命中某一层级后即在该层级内裁决。

1. 命中的自定义规则。
2. 经过的、已经指定颜色的 population。
3. 未上色光线，保留自身的自然光谱贡献。

同一条光线只贡献一次。多次散射中经过多个已着色 population 时，仍需选出唯一归属。未上色部分只包含前两级都未接收的光线。把整张 Full Spectrum 图垫在染色图下面会把已着色部分再算一次。

举例说，一个像素从 Population 1 收到的原始亮度 Y 为 100，其中 `3-5` 占 30。染色后应记为红色 70、黄色 30。若还有另一个未染色条目贡献 20，则该像素的全光谱 Y 为 120，未染色 XYZ 的 Y 分量为 20。这个等式在曝光、可见性和像素合成之前检查，允许累积舍入误差。

## 3. 同级规则怎么比较

**原则已达成共识：覆盖范围更小且完全包含在另一条规则内的规则优先。** 对用户可以说“给一组光路上色后，可以给其中一部分单独改色”。不需要用户学习 filter 类型排行榜。

按规则表达的光路集合比较。集合中的元素是带散射层、晶体位置和各段面序列的完整光路。对称展开沿用引擎的适用条件。比较独立于一次运行的采样量、当前像素、可见性和实际命中次数。也独立于当前物理 filter 的临时收窄，否则只放行 `3-5` 时，`entry:3` 和 `3-5` 会突然被判为同样具体。

### 例子

下表除明确注明外均在同一位置，关闭对称。any 取并集，all 取交集。当前 Colors 每个 ref 是一个原子条件，表中的 OR 和 AND 表示规则组合。

| 两条规则 | 共同命中部分归谁 | 理由 |
|---|---|---|
| `3-5` 与 `3-5 OR 3-6` | `3-5` | 增加 OR 备选项会扩大或保持范围 |
| `entry:3` 与 `entry:3 & exit:5` | 后者 | 多加一个出口限制会缩小或保持范围 |
| `entry:3` 与 `(entry:3 & exit:5) OR (entry:3 & exit:6)` | 后者 | 两个备选都只从 3 进入。数 OR 项会得到相反答案 |
| `entry:3` 与 `3-5` | `3-5` | 每条符合该面序列的光线都从 3 进入，反过来则不成立 |
| `L1:A 3-5` 与 `L1:A 3-5 AND L2:B 1-3` | 后者 | 要求同一条光线还经过指定的第二段 |
| `3-5` 与 `3-5 [PBD]` | 展开产生其他序列时，字面规则优先 | 适用的对称展开决定范围 |
| `entry:3` 与 `exit:5` | 仅交集需要裁决 | 双方各有对方未覆盖的光路 |
| `3-5` 与 `entry:3 & exit:5 & len:2` | 等价，需裁决 | 表达方式不同，但都精确指定同一条两面路径 |

### 本版裁决

对每条光线，先找出同级命中规则，再淘汰其中所有被另一条命中规则严格细分的规则。剩下一条即可确定归属。若剩下多条，说明它们等价或相交且互不包含。只在此时让**后创建者优先**，并由引擎报告哪条规则取得了共同部分。保存、重开、拖动和改色都应保留这一结果。多次散射中多个同级 population 命中的兜底也沿用该约定。

例如，红色 A 为 `entry:3`，黄色 B 为 `exit:5`，B 后创建。入 3 出 5 的部分归黄，其他入 3 的部分仍归红。可以在两张卡片旁提示“与另一规则有重叠，共同部分按较新的黄色规则显示”，并标明对方。若增加绿色 C 覆盖整个交集 `entry:3 & exit:5`，交集全部归绿，A 与 B 就不再需要提示冲突。若 C 只覆盖 `3-5`，其他入 3 出 5 的较长路径仍需裁决。

这里的“更具体”只给出偏序。不要将“有包含关系就比较包含，否则比较时间”写成两两排序比较器，可能产生循环。也不能简单地预排一张全局列表后取首个命中项。例如依次创建 A（`entry:3 & len:2`）、C（`exit:5`）、B（`entry:3`）。A 细分 B，C 分别与 A、B 部分相交。在 A 和 C 同时命中的区域应先淘汰 B，再由 C 胜出。在只有 B 和 C 命中的区域应由 B 胜出。规则间的严格包含关系可以预先分析，最后的选择取决于该光线实际命中了哪些规则。

## 4. Painter 只负责像素上的叠放

保留 **Painter 默认**。用户认可当前的视觉表现。拖动只决定不同组的光线落到同一像素时如何叠放，不会把黄色的 `3-5` 重新分给红色。自然色放在最底层。

| 操作 | 对归属和预览的影响 |
|---|---|
| 改颜色、拖动、切换合成方式 | 只重新显示。Painter 按亮度驱动的透明度叠放。Additive 做线性加色，Dominant 选最亮组且同亮时靠前者胜出。 |
| 眼睛、Solo、隐藏未上色部分 | 只改变可见性。隐藏黄色后，该组消失，红色不会补回它。 |
| 删除黄色规则或修改匹配条件 | 重新确定归属，允许重新模拟。删除黄色后，对应光线可重新归入红色。 |

[当前合成器](../../src/server/component_compositor.cpp) 的 Painter 具有非线性。即使累积正确，同色的两组叠放也可能与合并为一组的显示结果不同。相对曝光还会受到参与组亮度分布的影响。验证光线归属时直接检查曝光前各组贡献，验证叠放时再看交叉区域的最终图像。

## 5. 直接运行与保存

```sh
./build/cmake_install/static/Lumice -f examples/colors_exclusive.json --backend cpu --seed 137 -o output
```

[示例](../../examples/colors_exclusive.json)中的两条 entry 共用晶体 1，不绑定物理 filter。41 整组红色，
其中 `3-5 [PBD]` 为黄色，42 自然色。正常屏幕模式除原图外另输出 `_components` 图。
删掉黄色规则后重跑可看见它回到红色；仅把黄色的 `visible` 改成 `false` 不会补红。

- 新版只由顶层 `raypath_color` 对象的 `"assignment":"exclusive"` 开启。`classes` 必填，可为 `[]`。
  `natural` 默认 true；`mode` 默认 `painter`。旧数组和旧 `{mode,classes}` 不迁移，仍按层和晶体寻址，
  同一条光线可以累计到多个类，未命中的不显示。旧版软件不能解释新版规则，不应拿来编辑新版文件。
- 在 `scene.scattering[].entries[]` 上给被引用条目写 `population`，全场景唯一、非零 uint32，
  不是数组下标。未引用的可以省略。每个类的 `created` 也为非零 uint32，类间唯一，越大越新，
  与 population 分属不同编号空间。新建时发比现存最大值大的序号，不因改色或移动而重新发号；用尽时不要回绕。
  `classes` 数组次序只指定初始叠放，靠前在上；保存拖动结果时按绘制顺序写数组，保留序号。
- `color` 必填，线性 RGB 三个 0–1 数值；`visible` 默认 true，`solo` 默认 false。整组直接写
  `population`，不能同时写条件。`type`、`raypath`、首尾、长度、`symmetry`、`term` 等条件字段
  不能直接写在类上，引擎会拒绝而非忽略。自定义规则写非空 `match` 数组；每个 ref 写 `population`，
  可选 `symmetry`（省略为字面匹配，字符 P、B、D），以及 `type: raypath` + `raypath` 数组，
  或 `type: entry_exit` + 可选 `entry`、`exit`、`min_len`、`max_len`（闭区间）。无谓词的 ref
  表示“经过该条目”，可用来约束另一段；它仍属于自定义规则，与整组兜底不同。新版不支持方向锥和晶体 ID 谓词。
- `combine` 默认 `any`；`all` 要求全部 ref。`dnf` 用每个 ref 的正整数 `term` 表达同号相与、
  不同号相或。例如 §3 的第三行可写成以下一条类。每个原子单独展开对称；若要同一变换作用于首尾，
  用一个带两个端点的 `entry_exit`，而不是两个各自展开的 ref。

```json
{"created":3,"color":[0,1,0],"combine":"dnf","match":[
  {"term":1,"population":41,"type":"entry_exit","entry":3},
  {"term":1,"population":41,"type":"entry_exit","exit":5},
  {"term":2,"population":41,"type":"entry_exit","entry":3},
  {"term":2,"population":41,"type":"entry_exit","exit":6}
]}
```

启用互斥着色（包括空规则）时至少需要 `.lmc` v9，以保存 `exclusive_colors`、条目 ID 和 `next_population`。
同时使用 Filter 停用行或 Solo 时写 v10。旧版会拒绝不支持的版本，避免丢失规则或静默启用候选行。
完整的读写版本表见[项目文件格式](gui-guide_zh.md#项目文件格式lmc)。
若导入的 ID 已达 uint32 上限，后续分配的超范围本地 ID 只作编辑身份，导出与保存时保持未命名，不回绕。
链接、解除链接只换晶体引用，条目 ID 不变；移动条目时 ID 随行。删除条目时调用方须删除或修改引用，
悬空引用不会回退到同晶体的另一行。保存和读取共用条目绑定校验：若删除条目或层后仍有规则引用它，
`SaveLmcFile` 在打开目标文件前返回失败，保留原文件。配置导出同样拒绝悬空引用，不会自动删除条件而将 AND 放宽。
工程保存规则而不保存所有原始分组平面，重开后要重跑才能得到新帧数据。
现有 Colors 面板不填充、不编辑这些新规则；选中、导入、提示、操作入口与交互外观均留待 GUI 切换。

## 6. 包含判定、存储与边界

比较的是**标签语言**，不是几何上能跑到的样本。完整路径从第一层开始，连续经过每层的一个条目，
可在任一层结束。段长 1–64，不随本次 `max_hits` 缩小；字母表是 1–8、13–18、23–28，
不裁掉某种形状没有的面，也不按比例、转移概率、物理 filter 或视野剪枝。P、B 是标签变换，
D 遵守该条目轴分布的适用条件。长度 1 时首尾必须相同。

[编译器](../../src/config/color_specificity.cpp)在每个条目上按长度分界、首尾和展开后的完整字面序列
划分等价单元。固定首尾后，除已点名序列外的其余序列只可能被端点、长度与整组条件区分；当已点名数
达到该格容量时不再添加“其他”见证，避免把 `3-5` 与 `entry:3 & exit:5 & len:2` 错分。
同层各条目的可达掩码取并，逐层与前缀做按位或的笛卡尔积；每段结束都记录命中 A 未命中 B 的反例。
A 没有反例而 B 有反例才是 A 严格包含于 B。运行期[同一段代码](../../src/core/shared/color_assignment.h)
在 CPU、Metal、CUDA 对实际命中集合应用淘汰掩码，再比较创建序号。这里不做几何求交，也不把
理论上可能的平局当作发生过的平局。

统一限制：16 类、16 个不同原子（含整组）、32 个合取项（any 每个不同原子一项，all 一项），
单条目最多 4 组对称设置、每组 8 个不同原子。字面序列 1–15 面（CPU 内联 filter 记录器），
更长段仍可用首尾和长度。超限拒绝提交，不截断；上述限制不缩小旧格式。最多 65536 种前缀掩码，
编译一次后运行时只需遍历合取项和类，程序表 264 字节。每个渲染器每像素 `N+3` 个分量：
N 条 Y 和自然 X、Y、Z。CPU 累加 double、帧快照 float，设备窗口 float；单个 2048×1024 渲染器
仅自然三面分别占 48、24、24 MiB，另有读回、并存帧、缓存与原图的成本。设备每个渲染器再用
`4*N*N` 字节记录平局，随同一窗口读回清零。不同累加顺序有浮点舍入差，不能保证设备原子加逐位复现。

新版统一使用 Full Spectrum 的物理曝光标尺（相对为天空锚，绝对为发射能量），不按可见组重新测光。
自然层先由自己的 XYZ 做色域裁剪和线性 RGB 转换；Painter 在彩色层之后加剩余透射率乘自然光，
不再给它乘一次亮度。Additive 直接加自然光；Dominant 比较各组 Y，自然色排末。Solo 生效时不显示自然层。
空规则、标准光谱显示、黑背景、无标注、默认显示 EV 下可直接与原图对照。合成图不复制单色 tint 或标注，
背景走独立显示接口；沿用原合成图的 globe 近侧裁剪限制。Print / B-R 不出合成图，原始分组仍可读。

## 7. GUI 可用的引擎接口（C API 504）

完整签名、返回码和借用规则见 [C API 参考](../interfaces/c_api_zh.md)。当前 presenter 只保留 JSON 载荷和
条目身份，尚未把互斥规则的外观改动推送到显示接口。GUI 切换前需用类型化模型承载规则，并将按槽位的
外观推送接入刷新流程；仅改文档字符串不会更新已提交的画面。

1. 用 `LUMICE_SceneFromJson[File]` / `LUMICE_SceneToJson` 读写整个配置，或对已建好散射层的场景调用
   `LUMICE_SceneSetExclusiveColors(scene, colors_json, populations, count)`。传 §5 的 `raypath_color`
   对象字符串和**按层、层内按 entry 顺序**排列的 ID 数组（0 表示未命名），长度为全部 entry 数。
   接口深拷贝，替换整个着色块（含旧格式类）；条目数正确不保证顺序正确。互斥场景再调用
   `SceneAddColorClass` 会被拒绝；切回旧格式须另建或加载旧场景。`LUMICE_CommitScene` 校验并重新模拟；
   每次成功提交都会更新 epoch，不要把显示更改当成提交。
2. `LUMICE_SetRaypathColors` 按**提交时**的类槽位传颜色、眼睛、Solo、各槽位的绘制名次和模式，
   `LUMICE_SetNaturalVisible` 切换自然色。只标记下一帧需要重新合成，不清累积、不改变归属。
   `SetCompositeExposure` / `SetCompositeBackground` 仍可用。调用方同步更新自己待保存的文档；
   显示接口不反写已提交的 Scene。停止轮询后需要主动取帧。不要与场景提交并发调用。
3. `LUMICE_AcquireResultFrame` 后同帧调用 `LUMICE_FrameGetRawXyz`、`LUMICE_FrameGetComposite` 和
   `LUMICE_FrameGetColorAssignment`。归属行与 RawXyz 同序同尺寸；每个指针指向 W×H 的曝光前 float 面，
   `natural_xyz[0..2]` 分别为 X、Y、Z，`class_y[i]` 为第 i 类 Y。`created[i]` 给出稳定编号。
   `defeated[i] & (1u << j)` 表示这个渲染器本次累计中，**至少一条实际投影命中**在淘汰后仍同时留下 i、j，
   且 i 最终获胜。不是理论交集、计数、逐像素遮罩或视野外未投影的统计；隐藏不清除它。无数据看 RawXyz
   的 `has_valid_data`；旧格式没有归属行，余量足够时以空 `natural_xyz[0]` 终止。所有面仅在帧释放前有效。

复核入口：`ExclusiveColors.InclusionAndResidualTies`、`ComponentCompositor.ExclusiveSamePixelConservesRawLuminance`、
`RaypathColorDocumentChain.ExclusiveIdentitySurvivesProjectAndEntryReorder` 和
`pytest -m slow test/e2e-correctness/test_exclusive_colors.py`。后者用独立物理 Include/Exclude 渲染作逐像素对照，
并验证同帧分量守恒与显示更改前后 epoch、原图和归属不变。
