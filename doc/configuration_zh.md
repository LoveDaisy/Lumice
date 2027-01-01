[English version](configuration.md)

# 配置文档

本文档详细说明配置文件格式、各配置项的含义、默认值以及配置验证规则。

## 配置概述

使用 JSON 格式的配置文件，配置文件包含以下主要部分：

- `crystal`: 晶体定义数组
- `filter`: 过滤器定义数组
- `scene`: 场景定义（单个对象），内含光源配置
- `render`: 渲染器定义数组

**重要提示**：
- 样例配置文件（`examples/config_example.json`）并未穷举所有合法的配置写法
- 大量配置参数具有默认值，如果不写会使用默认值
- **必须参考代码实现**来了解完整的配置逻辑和默认值
- 本文档基于代码实现提取了所有默认值信息

四个主键均为必填；没有过滤器时也要写 `"filter": []`。本参考描述 CLI/Scene API 的加载行为。
CLI 读取严格 JSON：不支持 `//`、`/* ... */` 注释或尾随逗号。本文的 `jsonc` 块仅为带注释的说明，
复制到配置文件前须删去注释。带 `<...>`、`...`、`|` 的结构示意与局部字段示例不是完整配置；
排错章节中的错误示例是刻意无效的片段。可直接运行的完整文件见下方「常见场景配置模板」。
未知键通常会被忽略，拼写错误不一定报错；已知字段的非法取值仍可能被拒绝。

## 配置项详细说明

### crystal（晶体配置）

晶体配置定义模拟中使用的晶体形状和朝向分布。

> **坐标系与旋转约定**：世界帧、局部帧、方位角符号约定，以及 `axis.{zenith, azimuth, roll}` 背后
> 的旋转链语义，详见 [`coordinate-convention_zh.md`](geometry/coordinate-convention_zh.md)。早期版本的配置在
> 当前 chain 下渲染朝向**会发生确定性变化**（除非 `axis` 为全向均匀采样）。

#### 基本结构

```json
{
  "id": <标识符>,
  "type": "prism" | "pyramid",
  "shape": { ... },
  "axis": { ... }
}
```

#### 字段说明

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `id` | 整数 | 是 | - | 晶体标识符；建议使用不重复的正整数，实际加载行为见 ID 约定 |
| `type` | 字符串 | 是 | - | 晶体类型："prism" 或 "pyramid" |
| `shape` | 对象 | 是 | - | 形状参数，见下方说明 |
| `axis` | 对象 | 否 | 见下方 | 晶体方向分布 |

#### axis（方向分布）默认值

这里有两种不同的"缺失"，行为并不相同——不要把其中一种当成另一种的简写。

**`axis` 整个字段不存在** ⇒ 晶体取一个固定朝向，完全不随机：

```json
{
  "zenith": 0.0,
  "azimuth": 0.0,
  "roll": 0.0
}
```

**`axis` 存在但省略了 `azimuth` / `roll`** ⇒ 被省略的那个轴在以 0° 为中心的完整一周内均匀自由旋转（周期意义上等价于 0–360°）。
例如只写 `"axis": {"zenith": 30}` 等价于：

```json
{
  "zenith": 30.0,
  "azimuth": { "type": "uniform", "mean": 0.0, "std": 360.0 },
  "roll": { "type": "uniform", "mean": 0.0, "std": 360.0 }
}
```

（`mean`/`std` 是所有分布类型统一的落盘键名；对 `uniform` 而言，它们分别是区间中点和
**完整**宽度，不是统计学意义上的均值/标准差。）

`zenith` 没有这种兜底：只要写了 `axis`，`zenith` 就是必填的——见下方
[必填字段验证](#必填字段验证)。

CLI 还接受显式的 `{"type":"no_random","mean":30}`，表示固定值 `30`；推荐直接写数值 `30`，导出也使用数值形式。

#### prism（六棱柱）类型

**shape 结构**：

```json
{
  "height": <数值或分布>,
  "face_distance": [<6个数值或分布>],
  "sync_group": { "height": <int>, "face_distance": [<6个int>] }
}
```

**字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `height` | 数值/分布 | 否 | 1.0 | 高度比 h/a，h是棱柱高度，a是底面直径 |
| `face_distance` | 数组 | 否 | [1,1,1,1,1,1] | 6个面的距离比，正六边形为[1,1,1,1,1,1] |
| `sync_group` | 对象 | 否 | 全部独立 | 形状标量 sync group，详见下方[形状标量 Sync Group](#形状标量-sync-group) |

`face_distance` 允许负值：负值会被接受并按其符号参与几何构造（不再被静默折叠为
正值）。构造后的网格会做实体性校验——若不满足闭合流形条件，该晶体会被拒绝
（丢弃，不贡献能量），而不是被静默接受。

**示例**：

```json
{
  "id": 1,
  "type": "prism",
  "shape": {
    "height": 1.3,
    "face_distance": [1, 1, 1, 1, 1, 1]
  }
}
```

#### pyramid（六棱锥）类型

**shape 结构**：

```json
{
  "prism_h": <数值或分布>,
  "upper_h": <数值或分布>,
  "lower_h": <数值或分布>,
  "upper_wedge_angle": <角度（度）>,
  "lower_wedge_angle": <角度（度）>,
  "upper_indices": [<h>, <k>, <l>],
  "lower_indices": [<h>, <k>, <l>],
  "face_distance": [<6个数值或分布>],
  "sync_group": {
    "prism_h": <int>, "upper_h": <int>, "lower_h": <int>, "face_distance": [<6个int>]
  }
}
```

**字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `prism_h` | 数值/分布 | 是 | - | 棱柱段高度比 |
| `upper_h` | 数值/分布 | 否 | 0.0 | 上锥段相对高度——详见下方 [pyramid 形状合法性](#pyramid-形状合法性) |
| `lower_h` | 数值/分布 | 否 | 0.0 | 下锥段相对高度——详见下方 [pyramid 形状合法性](#pyramid-形状合法性) |
| `upper_wedge_angle` / `lower_wedge_angle` | 数值 | 否 | 28.0 | 上/下锥楔角（度）；显式数值优先于对应的 Miller 指数。超出 `[0.1, 89.9]` 时该端不建锥面 |
| `upper_indices` | 整数数组 | 否 | [1,0,1] | 上锥面的 Miller 指数 `(h, k, l)`——必须恰好三个整数、`k` 必须为 `0`，详见下方[读懂 Miller 指数回退警告](#12-读懂-miller-指数回退警告) |
| `lower_indices` | 整数数组 | 否 | [1,0,1] | 下锥面的 Miller 指数 `(h, k, l)`——规则同上 |
| `face_distance` | 数组 | 否 | [1,1,1,1,1,1] | 6个面的距离比 |
| `sync_group` | 对象 | 否 | 全部独立 | 形状标量 sync group，详见下方[形状标量 Sync Group](#形状标量-sync-group) |

`face_distance` 允许负值：构造与拒绝语义与上方 prism 类型一致。

**示例**：

```json
{
  "id": 5,
  "type": "pyramid",
  "shape": {
    "prism_h": 1.2,
    "upper_h": 0.1,
    "lower_h": 0.5,
    "upper_indices": [2, 0, 3]
  }
}
```

#### 形状标量 Sync Group

默认情况下，晶体的每个可随机化形状标量——`height`（prism）、`prism_h` /
`upper_h` / `lower_h`（pyramid），以及两种类型都有的 6 个 `face_distance`——
各自独立抽样。即使把 6 个 `face_distance` 的均值都配成相等，每次抽样仍会各自
被扰动成互不相等的不等边六边形：均值对称不代表单次抽样对称。

`sync_group` 把一个晶体的若干形状标量划入**同一组**，使它们在该晶体实例上
**共享同一次随机抽样**，而不是各自独立抽样。这是表达"每次抽样都严格对称"的
habit（而不仅是均值对称）的唯一方式——最典型的场景是三方（C3）六棱柱：面
0/2/4 须逐样本相等，面 1/3/5 须逐样本相等。

**schema**——一个可选对象，键名与 shape 对象里该标量自身的 JSON 字段名相同；
`face_distance` 取 6 元素整数数组（与 `face_distance` 本身的写法一致），而不是
标量：

```jsonc
"sync_group": {
  "height": 1,                        // 仅 prism
  "prism_h": 1, "upper_h": 2, "lower_h": 2,   // 仅 pyramid
  "face_distance": [1, 2, 1, 2, 1, 2]         // 两种类型都有
}
```

- **`0` = 独立**（默认值——缺省 `sync_group` 键，或缺省某个标量的条目，均等价于
  全部独立，与 sync group 出现之前的行为完全一致）。**`1..N` = 组号**：组号相同
  的标量共享一次抽样。组号只需要表达一个*划分*，不要求连续或已排序——
  `{1,2,1,2,1,2}` 与 `{2,1,2,1,2,1}` 描述的是同一个划分，加载时会被规范化为同一
  个标准形（按固定标量顺序——即 RNG 抽取顺序 `height`/`upper_h`/`prism_h`/
  `lower_h`/`face_distance[0..5]`，而非上面结构体的字段声明顺序——首次出现即
  重编号）。只剩一个成员的组会退化回独立（`0`）。
- **共享的是同一个值，不是同一个随机变量**：一个组每个晶体实例只抽一次，组内
  全部成员拿到同一个原始值；不是统计意义上"相关"，而是逐实例位级相等。
- **组的分布取自其 leader**：leader 是该组在 RNG 抽取顺序上的第一个成员（对
  `face_distance` 而言即组内下标最小的面）。其余成员各自声明的分布会在加载时
  被 leader 的分布覆盖；若某个非 leader 成员声明了不同的分布，该声明会被丢弃
  并记一条 WARN 日志——既不静默丢弃也不报错拒绝。
- **跨类组（高度标量与面标量同组）机制上合法，但存在一个已记录的不对称**：
  高度标量在使用前会取 `abs()`（负高度没有独立于朝向之外的物理含义），而
  `face_distance` 保持带符号（负的面距离是合法的、跨越原点的平面偏移，见上文）。
  这类组共享同一个*原始*抽样值，但高度成员取其绝对值而面成员保留符号——两者
  并非数值相等，只是绝对值相等。机制不阻止这类组，也不做量纲可通约性校验。
- **物理边界，如实说明**：`height` / `face_distance` 随机化只沿法向平移面，
  从不旋转面的法向方向（背景见
  [`geometry-randomization-value-and-measurement.md`](geometry/geometry-randomization-value-and-measurement.md)）。
  sync group 继承这一边界：它本身不会在新的角度产生光晕特征。它买到的是
  **habit 保真度**——一个逐个晶体都真正对称的 ensemble（例如真正的三方 C3
  群体，而不只是均值 C3），这在 roll **不是**均匀随机时才真正显形（Parry /
  Lowitz / 固定 roll 场景；roll 若做完整 360° 均匀随机，ensemble 平均本就会
  统计性恢复六重对称，与单个晶体是否对称无关）；此外，把对面面对（`i` 与
  `i+3`）设为同组还有一个副作用——两者之和的符号结构随之固定，可在强随机化下
  降低几何合法性拒绝率。
- **分析列表的光路对称跟随形状分布**：光路分析列表的 P / B / D 只合并晶体形状使之等价的光路
  （见 `raypath-symmetry.zh.md` §2a；filter 的 P / B / D 是标号等价，不读形状，§1.1）。这由整个分布判定——取值、离散度与 sync group——
  而不是某一次抽样：六个独立同分布的 `face_distance` 保有完整六重对称，而固定的交替取值、
  或把 0/2/4 与 1/3/5 分开同步，只剩三重对称。

**C3 三方晶体示例**（已实测验证：全部面用相同均值、相同标准差的高斯分布，
配两个交替的 sync group——与单元测试
`SyncGroupPreview.C3GroupingCollapsesRandomDrawsToTwo` 覆盖的场景完全一致）：

```json
{
  "id": 1,
  "type": "prism",
  "shape": {
    "height": 1.3,
    "face_distance": [
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 },
      { "type": "gauss", "mean": 1.0, "std": 0.1 }
    ],
    "sync_group": {
      "face_distance": [1, 2, 1, 2, 1, 2]
    }
  }
}
```

每个采样出的晶体现在只有两个不同的面距离（面 0/2/4 共享一次抽样，面 1/3/5
共享另一次），而不是六个各自独立的值——每次抽样都是严格的三方 habit，而不是
仅在均值上如此。

#### 分布类型（Distribution）

许多参数支持分布类型，可以是：

1. **标量值**：确定性值
   ```json
   "height": 1.3
   ```

2. **分布对象**：均匀分布或高斯分布
   ```json
   "height": {
     "type": "gauss",
     "mean": 1.3,
     "std": 0.2
   }
   ```
   或
   ```json
   "height": {
     "type": "uniform",
     "mean": 0.5,
     "std": 0.4
   }
   ```

**分布类型说明**：

| 类型 | `mean` | `std` | 说明 |
|------|--------|-------|------|
| `gauss` | 中心值（度） | 标准差（度） | 高斯分布，用于稳定晶体取向 |
| `uniform` | 中心值（度） | 全范围宽度（度） | 均匀分布，用于随机取向或自转角 |
| `zigzag` | 倾斜偏移（度） | 幅度（度） | 折叠反正弦分布，用于大晶体之字形振荡 |
| `laplacian` | 中心值（度） | 尺度参数（度） | 拉普拉斯分布，用于尺寸聚合倾斜 |
| `gauss_legacy` | 中心值（度） | 标准差（度） | 无 Jacobian 修正的高斯分布（用于复现旧版模拟结果） |

**说明：**
- `gauss` 和 `uniform` 是冰晕模拟中最常用的类型
- `zigzag` 模拟高雷诺数下大晶体的振荡运动
- `laplacian` 简化混合尺寸晶体群体的配置（物理背景见 [crystal-orientation-sampling_zh.md](geometry/crystal-orientation-sampling_zh.md)）
- `gauss_legacy` 复现早期程序版本的采样行为（未包含球面面积元 Jacobian 修正），仅在对比旧版模拟输出时使用

**示例：**
```json
"zenith": { "type": "zigzag", "mean": 5, "std": 30 }
```
```json
"zenith": { "type": "laplacian", "mean": 90, "std": 2.0 }
```

### filter（过滤器配置）

过滤器用于过滤光线路径或方向。

#### 基本结构

```json
{
  "id": <标识符>,
  "type": "none" | "raypath" | "entry_exit" | "direction" | "crystal" | "complex",
  "symmetry": "P" | "B" | "D" | "PBD" | ...,
  "action": "filter_in" | "filter_out",
  ...
}
```

#### 字段说明

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `id` | 整数 | 是 | - | 标识符（见 ID 约定） |
| `type` | 字符串 | 是 | - | 过滤器类型 |
| `symmetry` | 字符串 | 否 | "" | 对称性开关：P/B/D 的任意组合——"P"（C6 旋转）、"B"（水平镜面）、"D"（竖直镜面）。启用条件与精确语义见 [Raypath 对称性](raypath/raypath-symmetry.zh.md)。 |
| `action` | 字符串 | 否 | "filter_in" | 动作："filter_in" 或 "filter_out" |

#### 各类型特定参数

**1. none（无过滤器）**
```json
{
  "id": 1,
  "type": "none"
}
```

**2. raypath（光线路径）**
```json
{
  "id": 2,
  "type": "raypath",
  "raypath": [3, 5],
  "symmetry": "P"
}
```
- `raypath`: 整数数组，光线路径面编号。面编号遵循六角晶体约定：
  底面 = 1/2，棱柱面 = 3–8，上锥面 = 13–18，下锥面 = 23–28。
  Crystal 编辑弹窗的 3D 预览会在每个可见面上叠加对应编号。

**3. entry_exit（入口出口）**
```json
{
  "id": 3,
  "type": "entry_exit",
  "entry": 3,
  "exit": 5,
  "action": "filter_in"
}
```
- `entry` / `exit`：入口/出口面编号；各自可省略或为 `null`，表示该端不受约束。
- `min_len`：面序列最小长度，默认 `1`，必须 ≥ 1。
- `max_len`：可省略或为 `null`（不额外限制）；指定时必须 ≥ `min_len` 且 ≤ `64`。

**4. direction（方向）**
```json
{
  "id": 4,
  "type": "direction",
  "az": 180,
  "el": 25,
  "radii": 0.5,
  "action": "filter_out"
}
```
- `az`: 方位角（度）
- `el`: 仰角（度）
- `radii`: 半径（度）

**5. crystal（晶体）**
```json
{
  "id": 5,
  "type": "crystal",
  "crystal_id": 3
}
```
- `crystal_id`: 晶体ID

**6. complex（复合）**
```json
{
  "id": 6,
  "type": "complex",
  "composition": [1, [2, 3], 5]
}
```
- `composition`：OR-of-AND（析取范式）。如 `[1, [2, 3], 5]` 表示 `1 OR (2 AND 3) OR 5`。每个 ID 必须引用已定义的简单过滤器，不能引用复合过滤器。

### scene（场景配置）

场景配置定义模拟场景，包括光源、晶体组合和光线数量。场景是单个对象（非数组），不含 `id` 字段。

#### 基本结构

```json
{
  "light_source": { ... },
  "ray_num": <整数或"infinite">,
  "max_hits": <整数>,
  "ray_allocation": <"proportional" | "adaptive">,
  "scattering": [ ... ]
}
```

#### 字段说明

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `light_source` | 对象 | 是 | - | 内联光源配置（见下方） |
| `ray_num` | 整数或字符串 | 是 | - | **总光线数**（跨所有光谱波长），或 `"infinite"` 持续模拟 |
| `max_hits` | 整数 | 是 | - | 一条光线在一块晶体内最多与多少个面发生作用，**含入口面**：光线在第 `max_hits` 个面之后被丢弃，其面序列长度至多为 `max_hits`（`max_hits = 1` 只发出入口面的外反射）。三个后端（legacy CPU / Metal / CUDA）预算相同。范围 `[1, 64]` |
| `ray_allocation` | 字符串 | 否 | `"proportional"` | 每个散射层的光线如何在各条目之间分配。`"proportional"` 按 `proportion` 分配——采样份额与晶体个数份额是同一个旋钮。`"adaptive"` 在渲染进行中从主跑自己的每一批（在哪个后端渲染就在哪个后端统计）在线累计各条目的每光线能量，据此持续更新每条目的采样份额 `q_i ∝ p_i·√E[e²]`（Neyman 分配），按 `q_i` 分配光线，并把落入条目 *i* 的每条光线权重乘以 `(p_i/ΣP)/(q_i/ΣQ)`，因此**期望图像不变**，只有方差分布改变。见下方说明。 |
| `scattering` | 数组 | 是 | - | 散射配置数组 |
| `geom_clock` | 整数 | 否 | 0 | 仅 GPU：几何重采样时钟 K，正值约每 K 条入射光线抽取一个形状；`0` 禁用此重采样，显式值须在 `[1, 64]` |

> **`ray_num` 的语义（task-323 起变更）**：`ray_num` 是**总光线数**，服务端内部按
> `per_wl = ⌈ray_num / N_波长⌉` 分配到每个离散波长，实际追踪总数 =
> `per_wl × N_波长 ≥ ray_num`（少量上舍入余量）。连续/预设光谱视作 N_波长=1，语义不变。
>
> **迁移说明**：外部手写的离散谱配置若沿用旧的"每波长"语义，需要将 `ray_num` 乘以离散
> 波长数。仓库自带的两个受影响配置（`examples/config_example.json`、
> `test/e2e/configs/color.json`）已在 task-323 中同步迁移，PSNR 参考图保持不变。
>
> **计入 `ray_num` 的光线并不都以全权重进入晶体。** 分给某颗晶体的光线进入晶体时，权重乘以
> `A/(S/2)`（晶体沿光线方向的投影面积除以其表面积的一半）。每条光线都被追迹，所有路线（CPU、Metal、
> CUDA）都一样，没有光线被丢弃。光线在入射处减去的权重仍计入发射能量，每条发放的光线都计入
> `ray_num`。对随机取向的晶体该因子平均恰为 1/2。这对
> `proportion` 意味着什么见下方 `ray_allocation` 说明，它带来的变化见其后的迁移说明。

> **`ray_allocation` 决定一个条目分到多少光线；`proportion` 仍然只说它代表多少颗晶体。**
> 散射条目的 `proportion` 是*等表面积约定下的晶体个数份额*：该条目在本层晶体中所占的个数比例，
> 且每颗晶体都按相同的总表面积计。Lumice 的晶体形状没有绝对尺寸，「多少颗晶体」必须先定一个尺寸
> 约定才有意义，追迹器实现的就是这一个——一条光线被采样到的晶体截获的概率是 `A/(S/2)`，即晶体沿
> 光线方向的投影面积除以其表面积的一半（作为权重施加在每条光线上，见上一条说明）。对随机取向的晶体，这个个数份额也恰好就是该条目的
> *能量份额*（Cauchy 公式：随机取向凸体的平均投影面积为 `S/4`，因此每种形状截获的都是分给它的
> 光线中相同的比例）；对定向晶体（片状、柱状）二者不再相等——侧立的片状晶体截获的光比其个数份额少。
> 默认的 `"proportional"` 模式下，这同一个数字也同时充当*采样份额*——本层光线中分给该条目的
> 比例——而这只在各条目的每光线能量统计相同时才是方差最优的。当一个低 `proportion` 的条目承载
> 高能量光路时（比如 `"proportion": 1` 的带 filter 弧线挨着一个不带 filter 的 `100`），两者并不
> 相同：该条目只分到 1% 的光线，每条却带着远高于其余条目的能量，于是它的贡献收敛最慢，晕带
> 显得粗糙。
>
> `"adaptive"` 把这两个旋钮拆开。统计来自渲染本身：主跑追踪的每一批光线——在 CPU、Metal 还是
> CUDA 上渲染都一样——都统计各条目的每光线能量（分到的光线数、出射的 Σw 与 Σw²），累计总和给出
> 每个条目的采样份额 `q_i ∝ p_i·√E[e²_i]`（Neyman），并有两道下限：不低于自身按比例份额的
> 一半 `p_i/(2·ΣP)`，也不低于均匀分配的 `0.01/K`（K 为 `proportion > 0` 的条目数），保证任何
> 活条目都不会被饿死；`proportion: 0` 的条目保持为零。第一道下限存在的原因：Neyman 最小化的是
> *整帧*方差，单独使用时会把一个光路很少通过的 `filter_in` 条目压到远低于其按比例份额——该条目
> 画出的那条窄弧比 `"proportional"` 下噪约 2.6 倍。它只对被 Neyman 压到份额一半以下的条目生效，
> 但对其余条目并非零代价：份额要归一化，下限抬高的部分按比例从每个未触底的条目里扣出——有界，
> 每个至少保留其 Neyman 份额的约 2/3。它分不清「值得保护的弧」与「输出暗到看不见的 filter
> 条目」（二者在逐条目统计上长得一样），后一种情况下它只是让可见条目多一点噪声。
> 第一批在还没有任何测量时对活条目均分；之后每一批按它之前各批测得的份额分配，落入条目 *i* 的
> 每条光线权重乘以按*该批*所用份额算出的 `(p_i/ΣP)/(q_i/ΣQ)`——图像的期望值在整个 run 的每一刻
> 都恰好是 `proportion` 所说的那个，只有噪声分布变了。提交时不追踪任何光线；一次不改动统计所
> 依赖内容的提交（视角、镜头、`ray_num`……）会保留已累计的统计，而改晶体、filter、比例、光源或
> 层结构则从头开始。日志在分到的光线数每翻一倍时报告当前份额
> （`RayAllocationOnline: layer L entry E: p=… q=… rays=…`），run 停止时再以
> `RayAllocationOnline(final)` 报告一次。这一个字段同时管两条提交路：MC 光路发现会话
> （`Lumice analyze` 与 GUI AnalysisList）也读它，取 `adaptive` 时绑定同一份在线统计——只在起点上
> 有一处不同：分析每次提交都冷启动、从不把统计带到下一次，而渲染提交会在上面所说的「输入未变」
> 重提交之间保留统计。拼错的取值不是错误——加载器会告警
> （`scene.ray_allocation: unrecognized value "..." ignored; falling back to "proportional"`）
> 并当作该键不存在处理；这是安全的默认，但也正是作者想要摆脱的那张噪声图，所以要看日志。
> 在 GUI 里该模式就是 Settings 里的 `sim.ray_allocation`（默认 `adaptive`，可切到 `proportional`），
> 保存进 `.lmc`，也写进每一份导出的 config——而那里的**文档**默认是 `adaptive`（新文档、该设置出现前
> 保存的 `.lmc`、不带该键导入的 config 打开后都是 `adaptive`），与上面「缺键默认 proportional」不是
> 一回事：GUI 总是显式写出该键，
> 所以经 GUI 产出的 config 从不依赖缺键默认。引擎侧的权威实现是 `ResolveLayerRayAllocation`
> （唯一决定一层按 `p` 还是按 `q` 分配的地方）、`ComputeAdaptiveRayAllocationWeights`
> （Neyman 公式及其下限）与 `RayAllocationOnline`（累计统计与每批所用 `q` 的快照），都在
> `src/core/simulator.hpp`；三个后端共同写入的统计量定义在
> `src/core/shared/ray_allocation_shared.hpp`。

> **迁移说明（投影面积入射接受，2026-09）。** 此前分给晶体的每条光线都会进入晶体，不论晶体以何种
> 朝向面对太阳，于是侧对太阳的片状晶体与正对太阳的同一片晶体截获同样多的光。现在它按自身呈现的
> 投影面积截获光线，与真实天空一致。晶体*内部*的光线追迹完全不变；变的是每种取向贡献多少。
>
> - **哪些画面会变、变多少**只由一件事决定：晶体在其被采样的各个取向下对太阳呈现的面积变化有多大。
>   变化小，加权就接近均匀，画面几乎不动；变化大，对太阳呈现面积大的取向就占主导，各晕之间的相对
>   亮度随之移动。几乎不受影响：倾角离散度小的水平片状晶体（常见的幻日 / 环天顶弧场景——每片被抽到的
>   晶体对太阳呈现的面积几乎相同），以及随机取向的近等轴柱（`height` 约为 1；从端面到侧面面积约差
>   1.8 倍）。会有可见变化：随机取向的薄片（面积约差 7.5 倍）、长柱、倾角离散度大或太阳高度低的定向
>   晶体，以及同一层混合定向与随机取向晶体的场景（各晶体的相对份额会移动）。
> - **噪声**：没有光线被拒——每条都以权重 `A/(S/2)` 追迹——因此画面背后的光线数不会减少。晶体对太阳
>   呈现的面积在其采样取向间变化越大，权重随之变化越大，同一 `ray_num` 下会多出一些逐像素噪声；单波长
>   实测，这约为「以概率 `1 - A/(S/2)` 丢弃光线」这一替代做法逐像素方差的一半。
> - **整体亮度**：默认的 `ev_mode: relative` 下按新画面重新测光，不会变暗。`ev_mode: absolute` 下光线在入射处减去的权重仍计入发射，
>   同一 EV 画面会变暗：随机取向晶体恰好暗一档（EV 加 1，或 `intensity_factor` ×2，
>   即可对齐旧图），定向晶体视形状与太阳高度约暗 0.7–1.4 档（实测值见 `doc/rendering/ev-pipeline-architecture.md` §7.2）。
> - **`proportion`** 数值不变，但语义现在是精确的：等表面积约定下的晶体个数份额（见上一条说明）。
>   对随机取向晶体它等于该条目的光量份额；对定向晶体则不等。
> - **光路分析**：分析窗口里的能量份额出于同一原因会变化（`doc/user-manual/06-raypath-analysis_zh.md`）。
>
> 没有任何 config 键变化，也没有 config 需要修改才能继续加载。凭肉眼对照旧渲染调出来的 config——
> 尤其是混合定向与随机晶体的——可能需要重新审视其 `proportion`。

#### light_source（光源配置）

光源配置以内联对象的方式直接嵌入 `scene` 中，不再是顶层数组，也不含 `id` 字段。支持无限远 `"sun"` 与有限距离 `"lamp"`；下表的角直径和可选方位角规则仅适用于 Sun。

```json
{
  "type": "sun",
  "altitude": <角度>,
  "azimuth": <角度>,
  "diameter": <角度>,
  "spectrum": <光谱配置>
}
```

**字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `type` | 字符串 | 是 | - | 光源类型，支持 "sun" 或 "lamp"（灯光字段见下文） |
| `altitude` | 浮点数 | 是 | - | 地平高度（度） |
| `azimuth` | 浮点数 | 否 | 0.0 | 方位角（度） |
| `diameter` | 浮点数 | 否 | 0 | 太阳角直径（度）。省略时为点光源，需要日盘时可写 0.5。 |
| `spectrum` | 字符串或对象数组 | 是 | - | 光谱配置，见下方说明 |

##### 有限距离灯光（`type: "lamp"`）

```json
"light_source": {
  "type": "lamp", "altitude": 15, "azimuth": 0,
  "distance": 20, "radius": 0.15, "range": 100, "extinction": 0,
  "z_min": -1.6, "z_max": 28.4,
  "beam": { "half_angle": 70, "tilt": 0, "azimuth": 0 },
  "spectrum": "D65"
}
```

必填：`type`、`altitude`、`azimuth`、`distance`、`radius`、`range`、`extinction`、`spectrum`。
物理数值必须有限；`altitude` 在 [-90,90] 度内，`distance > radius >= 0`，观察者在均匀体积球灯外；
半径为 0 表示点灯，总强度约定不变。`range >= 0` 是以观察者为中心的介质半径，0 为无界。
`z_min` / `z_max` 独立可选，省略即对应高度方向无界；两者都有时必须有 `z_min <= z_max`。
高度相对观察者，所有长度使用同一单位。`extinction >= 0` 为逆长度，沿灯到晶体及晶体到观察者
两段光程施加 `exp(-extinction * (a+b))`。

当 `range: 0`、`extinction: 0` 且高度一侧开放时，远处晶体可能产生稀疏而明亮的贡献，
具体取决于光束、晶体取向和接受的光路。这些条件本身不意味着能量发散或必然出现亮点。
若要模拟更局部的场景，可选择物理上合适的有限范围（如 100 m）、消光或晶层高度界。
这些操作会改变物理场景；更多光线可以降低采样噪声，但不能代替介质设定。
两个高度界仍允许水平方向延伸。严格向下的锥束配合下界，或严格向上的锥束配合上界，
即使另一侧开放也能限定照明区域；光束本身不是距离截断。
GUI 对零范围、零消光且有开放侧的情况给出非阻断提示，排除上述严格受限锥束；提示不是收敛性判定。
以米为长度单位时，`extinction: 0.001` 就是 GUI 的 1 /km，透射率为
`exp(-0.001*(a+b))`：总光程 20 m 时约 98%，1 km 时约 37%。
正消光是逐渐衰减，不是有限范围；即使极小的正值也按输入保留，无提示不保证低噪声。

省略 `beam` 表示全向发光。存在时三个角度均必填：`half_angle` 严格在 (0,180)，`tilt` 在
[0,180]、从竖直向下量起；`azimuth` 相对灯与观察者所在平面，0 朝向观察者，+90 偏向观察者右侧。
角度单位均为度。`spectrum` 与 Sun 共用预设/离散数组规则。Lamp 不接受 `diameter` 或求解器 `points` 字段。

当前仅支持单散射。第 0 层所有通过过滤的出射都计入期望贡献，不采用该层的续传 `prob`，不计算后续层。
所有层、概率、晶体/过滤器定义及引用仍使用同一种模型，完整保存在工程和导出 JSON 中；结构完整性校验
始终覆盖全工程。Lamp 专属取向及 `direction` 过滤器兼容性只检查实际参与的首层（包括复合过滤器项），
染色的 `direction` 谓词也遵循同一参与层限制。因此后续层 uniform 方位角宽度 0 不会阻止 Lamp，同一条目放在首层
仍会报错并标明层号/条目号。GUI 中后续层可见但只读，新增/删除层及全部 `Prob.` 禁用；切回 Sun 恢复
编辑，不改原值或断开共享晶体。GUI 导入仍拒绝编辑器无法表示的过滤器，不会悄悄丢弃它们。
参与层的取向方位角必须连续，全冻结取向拒绝；
灯距头顶或脚下不足 0.1 度时，天顶角和 roll 也必须连续。宽分布/头顶灯用环面采样，窄/冻结天顶角
或 roll 用姿态闭合，支持光滑非均匀方位角。灯光场景可在 CPU 后端和 Metal、CUDA 后端上运行；不支持灯光的后端自动回退 CPU。

当配置中只有一层、层中只有一个散射条目且未设置过滤器时，CPU 对 D65 灯优先抽取对 XYZ 贡献较大的波长。
Metal 和 CUDA 对所有标准光源的未过滤灯光种群都这样采样，同一层混有过滤种群时也逐种群判断。
波长概率与权重校正方法见下文。入射方向、入口采样、光线预算和曝光定义不变。
短时预览中，极暗区域或灯心附近的噪声仍可能增加。

**CPU 水平柱晶采样**。普通 D65 灯在单层、恰好一个正份额条目和单视图下，可在排除独立积分的直通后，每根入射只选择一个残余出口。适用于高度 0.5–2 的确定规则六棱柱、以水平为中心且展宽 0.5–2° 的高斯晶轴、严格全周自由方位和自转，最多八击；还须满足独立直通的适用条件。过滤、分析捕获和分组输出保持全出射。两种分配都使用校正后的放置权重渲染；仅 `adaptive` 记录权重及其平方，包含独立样本，根数分母也包含空根。

这一选择旨在让相同等待时间的下翼和光弧更干净；相同入射数时可能增噪，暗部黑点也可能增加。入射数、曝光归一化和配置预算含义保持不变，预览、Continue 和截图导出共用累积。CPU 片晶保持全出射。

**CPU、CUDA 和 Metal 的两面直通**。光线从相对平行的两面先后透射，出射方向与入射方向相同。
模拟器沿发光点到观察者的线段积分，计入两面的投影重叠和两次透射率。球灯按球内体积平均。
介质范围和高度只裁切冰晶可出现的线段，消光按全程计算。画面不额外叠加裸灯。

下文的直通、等高光路和单出射都支持 `adaptive`（GUI 默认）和 `proportional`。
须只有一个配置层。直通和等高积分按条目分别判断，使用各自的固定晶形、晶轴和完整过滤器。
零份额或不支持积分的兄弟条目不会停用合格条目的积分。每份积分使用实际分得的根数和分配校正 `p/q`；
与追迹放置一样，矩统计不含这份校正。额外尝试不增加发射能量分母。各条贡献在曝光前按线性 XYZ 相加，
跨 CPU 批次和原生 CUDA/Metal 读回窗口，只计入图像、落地能量和天空锚各一次。
分配模式控制条目之间的根数分配，与入射方向采样相互独立。Lamp 的根数分配跨物理批次保留小数余量，
避免极小份额在每批重复舍入后丢失全部贡献。同一场景代次的 CPU 工作线程共享分配状态，
各离散谱线按索引独立保留余量；GPU 失败转 CPU 时复用已分配的根数及其校正。
附着的选定路径运行在预订分配之前逐波长完成准入，只有准入前的拒绝或取消才保证不推进共享余量。分配 `Deal()` 之后的取消不会回滚已发放的分配或余量变更。新的运行或场景代次会清空余量。
余量质量以双精度归一并守恒，任意运行时长下都不会累积成整根漂移：每批分出的根数严格精确，
只要该批的地板分配没有超发，每个条目的累计根数与其份额相差不超过一根。超发真实存在，
且可能收回不止一根：领先于自身配额的条目被钳到零时，其钳制质量可能超过该批的小数质量。
每交还一根都会重新选择承受者——按交还后相对自身份额的负担最小者先交还，
大份额条目因此会连续承担多次回收，而稀有条目交还第一根后负担即跃过一，
只要更大份额的条目负担仍然更小就不会被再次选中。交还的根会计入该条目的余量账本，
下一批的地板分配会把它重新发出去；之后的超发也可能按同一最小负担规则把它再次回收，
因此偿还跟随累计账本而非固定的一批期限——这根根数是欠账，不是丢失。
因此条目之间的权重比无论多么悬殊，都不会变成丢失的贡献。
下文的单出射加速仍保留原有单条目限制。

自适应日志记录分得的根数，在投影前逐个统计实际空间放置和独立积分样本，含视野外的样本。
平方和按每个样本的权重计算，单出射用选中概率校正后的权重，结果可与全出射不同。
额外放置和积分尝试均不增加根数。改视角可沿用累计统计，改条目或份额会重新统计。

各积分条目须为固定规则正六棱柱（六个面距均为 1，无同步参数）。高度有限且非零，实际生成八个面即可。
所有采样折射率须严格介于 1.2 和 1.4 之间。要求自由方位和自转、
固定或 `gauss`、`gauss_legacy` 天顶角、2 至 64 击、单视图。
光源为全向点灯或半径不超过距离 10% 的全向球灯。比较时各取能还原所存单精度值的最短十进制数，
因此距离 3.3、半径 0.33 的球灯也在范围内。完整的仅依赖面序的过滤器决定积分贡献，支持 `raypath`、
含长度上下界的 `entry_exit`、OR/AND 复合项和顶层反选。重叠子句对同一出口只计一次。
两击直通在 2–64 的所有合法击数预算下都可积分；提高上限不会扩大单出射采样的资格。
对称设置从 12、21、36、47、58、63、74、85 中选出互不重复的有向光路。
积分独立于侧入射采样，每批只计入一次图像和曝光锚。其余出射和后续内反射仍参与追迹。
柱高超过一个外接圆直径时，底面间的直通只在平移后两底面可能重叠的范围内抽取相对方位角。
积分计入这段圆弧占全周的比例。若同时缩小晶轴纬度或球灯体积的采样范围，也计入相应的概率权重。
在南北两极，纬度积分计入折叠前两个分支的角概率。面积加权分布乘以极距的正弦，
旧式高斯分布直接使用角密度。三种后端均跨批次及 GPU 读回窗口用双精度累加投影贡献，再写入单精度图像。即使整批入射都没有生成追迹段，该批的直通投影仍计入图像和曝光锚。

分组、捕获、分析、方向或晶体谓词（包括复合过滤中的这些项）、多个配置层、其他晶形、光束等范围外组合沿用原算法，
仍可能漏掉直通或产生极大权重。CPU、CUDA 和 Metal 的限制相同。
没有积分 mask 本身不能证明能量丢失，须检查定量线性 XYZ。恢复直通也可能改变曝光锚点，应在色调映射前比较能量。

**等高点灯和水平柱晶**。只要高度有限且非零，生成的规则正六棱柱有八个面，以下反射就不受高度窗口限制。
仅下文的指定光路采样要求高度绝对值在 0.05 至 5 之间。其余晶体、层数、分配和视图条件同上。
全向灯仰角和半径均为零，
天顶角严格固定为 90°，方位和自转均为全周均匀分布。三端从第一击起计入底面外反射 1 和 2。
至少三击时，还计入 121、212 和侧入、一次底反射、对侧出的全部 12 条有向光路（如 316）。
同一完整面序过滤器按对称设置、反选及长度边界选取成员。少于两击没有直通项，少于三击没有三击反射项。
无过滤时，这些出射、符合条件的直通和其余普通出射各计一次。

这些反射保持世界竖直分量，因此两段光路都必须水平。消光按两段总长计算，范围按冰晶到观察者的距离裁切。
正半径、非零灯高或倾角展宽、固定自转等范围外条件下，这些反射沿用原算法。
3126、3636 等高阶光路仍由原算法处理，可能漏光或出现尖峰。

**普通 GPU 灯光**。符合条件的 D65 点灯和球灯在 CUDA、Metal 上默认每条入射光线抽取一次出射。
预览等待同样长的时间，可以追踪更多入射光线，片晶和柱晶的弱弧通常更清晰。
原工程固定光线数时会更快结束，暗部等局部区域的颗粒可能反而增多。希望利用省下的时间改善画质时，
可增加光线数。天空中有光的区域分布变化会让相对曝光略有偏移。灯心偶发的极亮点仍可能主导整图总能量。

适用范围为单层、单个无过滤的固定形状棱柱、单渲染器、最多 8 次碰面、无定向光束。
须采用姿态闭合，方位角和自转自由，天顶角为非零宽度的 `gauss`。非零宽度的 `gauss_legacy` 保留全出射。其他情况沿用原采样，包括指定光路、
分组染色、捕获和分析。扣除独立积分的直通后，剩余正权出射按权重的 3/4 次方参与抽样。
每次替换和保留的概率均至少为 1/2²⁴，选中的出射按实际选中概率的倒数校正权重，再照常尝试四次空间放置。
入射根数与曝光公式不变。

**CPU、Metal 和 CUDA 指定光路采样**。对于 PBD 3–1–5–8–2 等罕见正选光路，重新运行工程即可重新采样。
打开保存的预览不会重算。收益体现在每秒符合条件的出射数上，固定根数可能耗时更长，噪声分布也会变化。

适用条件为首层仅一个种群、形状固定的正六棱柱（六个面距参数均为 1，无同步参数，按外接圆直径计的
高度绝对值在 0.05 至 5 之间），以及一条从侧面入射、共 2 至 7 次碰面的正选光路。
所有采样折射率须在开区间 (1.2, 1.4) 内。其他情形沿用普通入射采样，包括底面入射、排除、复合过滤，
以及无法展开全部对称成员的情况。详细日志给出普通采样原因或定向采样的成员数。

CPU 按每个物理批次的实际波长采样，标准光源的波长跨批次分层。Metal 和 CUDA 逐根从波长池抽取。
短时预览仍有色彩噪声，尤其是 CPU 只算了少数几批时。光路分析仍由 CPU 执行，先按场景过滤条件
记录实际通过的光路，显示时再归组。未设置过滤器的搜索仍用普通入射采样。

每根从过滤器对应的去重对称成员中选一个，按展开的侧面限制入射方向和入口位置。
三个后端均按每次侧面相交前的底面反射次数估算入口高度区间，保留 1/32 的全高均匀采样，
区间为空或过窄时只用全高。标准光源的波长按光谱功率与 XYZ 配色函数向量长度的乘积加权抽取，
保留 1/16 的均匀分量。权重按高度混合密度和取整后的实际波长概率校正。
CPU 用波长池中点分配各等宽波段的概率，在选中的波段内连续采样。显式波长列表仍按配置权重逐项追迹。
实际逐面追迹必须符合所选成员并通过原过滤器。未命中也计入根数。
同一出射的多次空间放置共享一条晶内光路。各条光路的收益不同，局部噪声仍可能增加。

##### spectrum（光谱配置）

`spectrum` 支持两种格式：

**1. 标准光源模式**（字符串）——使用 CIE 标准光源的光谱功率分布（SPD）：
```json
"spectrum": "D65"
```
支持的标准光源：`"D50"`、`"D55"`、`"D65"`、`"D75"`、`"A"`、`"E"`

**2. 离散波长模式**（对象数组）——手动指定波长和权重：
```json
"spectrum": [
  {"wavelength": 420, "weight": 1.0},
  {"wavelength": 550, "weight": 1.0}
]
```

##### 光源注意事项

- 波长决定折射率，数据来自 [Refractive Index of Crystals](https://refractiveindex.info/?shelf=3d&book=crystals&page=ice)
- Sun 的 `azimuth` 和 `diameter` 省略时各取 0°。CLI 和 GUI 都会把
  `{"type":"sun","altitude":20,"spectrum":"D65"}` 读作点光源，与显式写 `"diameter": 0` 一致。
  GUI 按出厂设置新建场景时取 0.5°，下方示例均显式指定这一日盘直径。
- 标准光源通常在 [380, 780] nm 内均匀采样波长（CPU 分层抽样，GPU 使用等间距波长池）。SPD 缩放每条光线的能量，并非通常的波长选择概率。上文灯光重要性采样使用非均匀概率，并以权重补偿。

##### 光源示例

```json
"light_source": {
  "type": "sun",
  "altitude": 20.0,
  "azimuth": 0,
  "diameter": 0.5,
  "spectrum": "D65"
}
```

```json
"light_source": {
  "type": "sun",
  "altitude": 20.0,
  "diameter": 0.5,
  "spectrum": [
    {"wavelength": 420, "weight": 1.0},
    {"wavelength": 460, "weight": 1.0},
    {"wavelength": 500, "weight": 1.0},
    {"wavelength": 540, "weight": 1.0},
    {"wavelength": 580, "weight": 1.0},
    {"wavelength": 620, "weight": 1.0}
  ]
}
```

#### scattering（散射配置）

每个散射配置项包含一个 `entries` 结构化对象数组，替代了原来的并行数组（`crystal[]`、`proportion[]`、`filter[]`）。

```json
{
  "prob": <概率>,
  "entries": [
    {
      "crystal": <晶体ID>,
      "proportion": <比例>,
      "filter": <过滤器ID>
    }
  ]
}
```

**字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `prob` | 浮点数 | 是 | - | 多散射概率。此前为可选、缺省时静默取 `0.0`；现在省略该字段会报错。若要保持旧行为，请显式写 `"prob": 0`。 |
| `entries` | 对象数组 | 是 | - | 散射条目数组 |

**entries 条目字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `crystal` | 整数 | 是 | - | 晶体ID引用 |
| `proportion` | 浮点数 | 否 | 100.0 | 本层内的晶体个数份额，按等表面积约定计（见 `ray_allocation` 说明） |
| `filter` | 整数 | 否 | （不使用过滤器） | 过滤器ID引用，省略则不使用过滤器 |
| `population` | 正整数 | 否 | 未指定 | 着色引用所用的散射条目身份，独立于晶体 ID；互斥着色中必须唯一 |

#### 场景示例

```json
"scene": {
  "light_source": {
    "type": "sun",
    "altitude": 20.0,
    "spectrum": "D65"
  },
  "ray_num": 1000000,
  "max_hits": 7,
  "scattering": [
    {
      "entries": [
        {"crystal": 1, "proportion": 100},
        {"crystal": 2, "proportion": 30},
        {"crystal": 3, "proportion": 50}
      ],
      "prob": 0.2
    },
    {
      "prob": 0,
      "entries": [
        {"crystal": 2, "proportion": 20, "filter": 2},
        {"crystal": 3, "proportion": 100, "filter": 1}
      ]
    }
  ]
}
```

使用 `"infinite"` 作为 `ray_num` 表示持续模拟：

```json
"scene": {
  "light_source": {
    "type": "sun",
    "altitude": 15.0,
    "spectrum": "D65"
  },
  "ray_num": "infinite",
  "max_hits": 7,
  "scattering": [
    {
      "prob": 0,
      "entries": [
        {"crystal": 1}
      ]
    }
  ]
}
```

### render（渲染配置）

渲染配置定义渲染器的参数。

`render[].filter` 是被忽略的旧键。过滤器须通过 `scene.scattering[].entries[].filter` 绑定；仅在顶层声明不会生效，未绑定的过滤器会产生警告。

#### 基本结构

```json
{
  "id": <标识符>,
  "lens": { ... },
  "resolution": [<宽度>, <高度>],
  "lens_shift": [<x偏移>, <y偏移>],
  "view": { ... },
  "visible": "upper" | "lower" | "full",
  "front": <bool>,
  "background": [<r>, <g>, <b>],
  "tone": "screen" | "print",
  "ray_color": [<r>, <g>, <b>],
  "intensity_factor": <浮点数>,
  "ev_mode": "relative" | "absolute",
  "grid": { ... }
}
```

#### 字段说明

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `id` | 整数 | 是 | - | 标识符（见 ID 约定） |
| `lens` | 对象 | 否 | 见下方 | 镜头配置 |
| `resolution` | 整数数组 | 是 | - | 分辨率 [宽度, 高度] |
| `lens_shift` | 整数数组 | 否 | [0, 0] | 镜头偏移 [x, y] |
| `view` | 对象 | 否 | 见下方 | 视角配置 |
| `visible` | 字符串 | 否 | "upper" | 可见半球："upper"、"lower"、"full"。它是**显示层裁剪**而非能量层剔除，四个镜头族（单镜头 `linear`/`fisheye_*`、`rectangular`、双鱼眼、`globe`）语义一致：光线始终按全天累积落盘，被排除的区域在出像素时才丢弃——最终既不含背景也不含光线能量。⛔ 别把它当吞吐旋钮：它不减少每条光线的计算量。曝光测光发生在裁剪**之前**、因而不受本键影响；这对既有单镜头场景有一个亮度后果，见 [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.7。另注意与投影自身的结构性裁剪区分（例如正交鱼眼背后的方向根本没有像素可落），那属于投影的定义域，不是本键管的事。 |
| `front` | 布尔 | 否 | false | 前半球裁剪：只保留相机朝向的那半边。它是**独立于 `visible` 的第二个裁剪维度**，两者相与，而不是 `visible` 的第四个取值。（CLI 拒绝 `"visible": "front"`，返回错误码 5；请用 `"front": true`。） |
| `globe_back_fade` | 浮点数 | 否 | 0.0 | 仅 `globe` 镜头（其余镜头忽略）：球的**背面**的雾化特征长度——背面透过正面看到、随离相机的距离像雾一样渐隐，权重为 `exp(−depth / globe_back_fade)`：值越大衰减越慢，且永远不会精确降到 0。单位与 globe 自身一致（单位球，相机距离 `D = 4`），背面最深处（球心正后方）比轮廓远 `(D+1) − √(D²−1) ≈ 1.127`；GUI 滑杆范围 0–2，0.3–0.6 是一层淡雾，取 2 时最深处已有约 0.57 的权重。`0` 只显示朝向相机的半球，即本键出现之前的画面。负值按 0 处理。详见下方 `globe` 镜头一节。 |
| `display_mode` | 字符串 | 否 | `"normal"` | 屏幕信号**以什么形式显示**。`"normal"`：图像本身。`"channel_br"`：「这里偏蓝还是偏红」诊断图——每个像素变为同一曝光和视角下、**未叠加天空底色的晕图** sRGB 通道（gamma 之后，即图像软件「通道计算」做的减法）的灰度 `clamp(0.5 + 2·(B − R), 0, 1)`：中灰 = 无差异，更亮 = 偏蓝，更暗 = 偏红。该值随曝光变化，且 R 或 B 触顶处被压平，比较不同位置须在同一 EV 下。`"tone": "print"` 下不生效；开启时染色场景不产出光路合成图，固定染色（`ray_color` 首分量 ≥ 0）会让诊断失去意义（显示的是染色的固定偏移）；二者均在 commit 时记警告。天空底色不参与计算，也不在诊断之后加回；空天空显示中灰，GUI 的背景照片也排除。叠加层照常画在其上。CLI 拒绝未知取值，返回错误码 5。公式：`src/util/channel_math.hpp`。 |
| `background` | 浮点数组 | 否 | [0, 0, 0] | 背景颜色 RGB，**sRGB** 空间（即取色器上显示的那组数） |
| `paper` | 浮点数组 | 否 | [1, 1, 1] | Print 纸色，sRGB 三元组 |
| `overlap` | 浮点数 | 否 | 0.0 | 双鱼眼重叠带的 `abs(sky.z)` 阈值（重叠角的正弦）；负值钳制为 0。`dual_fisheye_orthographic` 忽略此键 |
| `tone` | 字符串 | 否 | `"screen"` | Screen 在背景上叠加光。Print 在纸上使用中性墨色，忽略 `ray_color`。 |
| `ray_color` | 浮点数组 | 否 | [-1, -1, -1] | CLI 在 Screen 下使用的固定线性 RGB 染色。首分量为负时采用自然光谱色。 |
| `intensity_factor` | 浮点数 | 否 | 1.0 | 强度因子（`2^EV`）。只缩放光线能量：取 `0` 时画面里没有任何光，但所有注解（`grid`、`horizon`、marker、标签）照常绘制——要一张纯网格底图就这么做。 |
| `ev_mode` | 字符串 | 否 | "relative" | 曝光锚点：`"relative"` 锚到**场景**的天空亮度——在一块固定全天缓冲上量到的 P99 辐亮度，因此 lens / FOV / 相机朝向 / `visible` / 输出分辨率都不再改变曝光，同一份 config 无论怎么看都渲染出同样的亮度（画面外观同样随 `ray_num` 增长保持稳定，即 `ray_num` 仍与亮度相关——那正是 `"absolute"` 存在的理由）；`"absolute"` 锚到光源发射的能量，使不同 config 在同一 `intensity_factor` 下直接可比（仅限同一 lens/FOV/分辨率——见 [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §7）。缺该键时使用 `"relative"`；CLI 拒绝无法识别的字符串，返回错误码 5。⚠️ 换锚时 `"relative"` 的输出亮度**发生了位移**：所有 config 都会动，实测语料上为 −2.02…+2.55 stop，方向取决于场景；迁移律与实测表见 [`doc/rendering/ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.8，若某张图需要恢复旧观感，`intensity_factor` 可精确抵消。另见 [`doc/rendering/adaptive-brightness.zh.md`](rendering/adaptive-brightness.zh.md) §3。 |
| `grid` | 对象 | 否 | 见下方 | 网格配置 |


要渲染红色，请在原配置的渲染器里设置 `"tone": "screen", "ray_color": [1, 0, 0]`，
再运行 `Lumice -f original.json`。即使是 `[1, 1, 1]` 也表示染色（中性灰）。
省略该字段或写 `[-1, -1, -1]` 可保留自然光谱色。GUI 导入染色时会提示并将原值保存在工程中。
预览和 Config JSON 导出均不应用该染色，从 Print 切回 Screen 也一样。导出写入 `[-1, -1, -1]`。

#### lens（镜头配置）

[正交鱼眼示例](../examples/lens_orthographic.json)在焦距下限取到 180°。

```json
{ "type": "fisheye_orthographic", "f": 12 }
```

配置的 `lens.type` 和旧版及当前 `.lmc` 的 `renderer.lens_type` 都保存下表的字符串。
[C API](interfaces/c_api_zh.md#镜头编号与视图校验) 使用稳定编号。界面将两种正交镜头分别放到对应的鱼眼组内，
所以菜单第五项是编号 8，菜单位置不能写入配置。

| 编号 | JSON 名称 | 焦距换算 | FOV 上限 |
|---:|---|---|---:|
| 0 | `linear` | Linear | 179° |
| 1 | `fisheye_equal_area` | Equal area | 360° |
| 2 | `fisheye_equidistant` | Equidistant | 360° |
| 3 | `fisheye_stereographic` | Stereographic | 359° |
| 4 | `dual_fisheye_equal_area` | Equal area | 360° |
| 5 | `dual_fisheye_equidistant` | Equidistant | 360° |
| 6 | `dual_fisheye_stereographic` | Stereographic | 360° |
| 7 | `rectangular` | Rectangular | — |
| 8 | `fisheye_orthographic` | Orthographic | 180° |
| 9 | `dual_fisheye_orthographic` | Orthographic | 180° |
| 10 | `globe` | Linear | 90° |

省略整个 `lens` 时，场景使用 `linear` 和 90°。写了 `lens` 就必须指定 `type`。
CLI 和场景 API 拒绝缺失或未知的类型。GUI 导入这两种情况时采用 `linear` 并告警。
双鱼眼即使按全天显示，场景仍校验角度。除 `rectangular` 外，角度须大于零且不超过表中上限。

- `fov`: 90.0（度）；`globe` 默认 30.0。默认值只在 lens 对象**既没写 `fov` 也没写 `f`** 时生效；此时文档按该默认值渲染，并记录一行 WARNING 说明采用了哪个角度（`lens: neither "fov" nor "f" given; using the default fov=...`），让没写角度的作者能看到自己实际得到的值。GUI 导入路径套用同一默认值，并在导入告警里报告。

**注意**：
- `fov` 为覆盖输出图像**短边**（`min(width, height)`）的全视场角（度）——不是对角线。`rectangular` 和 `dual_*` 类型会忽略 `fov`（始终为全天投影）。⚠️ 按对角线换算 `fov` 会让实际视场比预期小：例如 3600×2400 的 linear 渲染，若按对角线把 `fov` 算成 120°，等效的短边口径 `fov` 其实约为 87°——一个 22° 的晕会缩小到约一半半径。请始终按短边推导 `fov`（或下方的 `f`）。GUI 预览 shader 用的是同一口径（`src/gui/preview_renderer.cpp` 的 `linearInverse`/`fisheyeInverse`，`short_edge = min(u_resolution.x, u_resolution.y)`），因此同一份 config 在 GUI 与 CLI 里渲染出的视觉尺寸一致。
- `fisheye_orthographic` 和 `dual_fisheye_orthographic` 的 FOV 上限为 **180°**（投影公式 `r = f·sin(θ)` 在 θ > 90° 时回折），超出值会被拒绝。
- `dual_fisheye_orthographic` 不支持 `overlap` 参数（会被静默忽略）。
- 可以使用 `f`（焦距，mm，基于 35mm 胶片）代替 `fov`。下列公式里的 `d = 12mm` 是 35mm 胶片等效画幅**短边**的半长（35mm 胶片短边为 24mm）——与 `fov` 本身的短边口径一致。程序会根据投影模型使用正确公式换算。GUI 导入路径同样读 `f`，走的是同一份换算实现（`src/util/lens_focal.hpp`，两个读取方都调它），因此用 `f` 写的 config 在 GUI 里打开得到的 `fov` 与 CLI 渲染用的相同；GUI 自己导出时只写 `fov`。两侧都是 `fov` 存在时以 `fov` 为准、忽略 `f`。
  - Linear — `2·atan(d/f)`
  - Equal area — `4·asin(d/(2f))` (`f ≥ 6 mm`)
  - Equidistant — `2d/f`
  - Stereographic — `4·atan(d/(2f))`
  - Orthographic — `2·asin(d/f)` (`f ≥ 12 mm`)
  - Rectangular — 忽略焦距，换算结果为 0。

上述角度从弧度换算为度。等面积和正交鱼眼在下限分别得到 360° 和 180°。
正焦距低于对应下限时，场景拒绝该值，GUI 导入告警并采用 90°。

**`globe` 镜头（外部观察天球的透视视角）**：
- 投影模型：相机位于距单位球心 `D = 4.0`（单位球半径为单位）处，朝球心方向看；shader 对单位球做光线—球面求交，命中点对应的样本被着色。
- `fov` 范围：`(0°, 90°]`，默认 `30°`。默认 fov 下球面占视口短边约 96%。
- `view.roll`：作为常规 `view` 字段保存，但渲染时**强制为 0**（仅 `globe` 适用）；右侧面板 Roll slider 在选中 `globe` 时置灰；切回非 Globe lens 时恢复原值（字段保留，仅渲染时屏蔽）。
- `view.azimuth` / `view.elevation` 语义：在 `globe` 下表示**观察者绕球公转的视角**，而非相机自身姿态。view 矩阵与 inside-out lens 完全相同，但用户心智反转（Az/El 指向球面上某个点，而非天空中某个方向）。
  - 具体地说：画面**正中央**对应的天球方向是 `(azimuth, elevation)` 的**对跖点**，即 `(azimuth + 180°, −elevation)`，画面显示的是以它为中心、角半径 `acos(1/D) ≈ 75.5°` 的球冠（由 `D` 决定；`fov` 只改变球在画布上的大小）。相机位于该点背后距离 `D` 处，穿过球心看向它。所以要把高度 45°、方位 0° 的太阳放到画面中央（例如为了画 `grid.angular_dist` 的日晕环），应写 `"view": {"azimuth": 180, "elevation": -45}`。若把 inside-out 镜头下「朝向太阳」的 `view` 原样搬过来，太阳会落在球冠中心的正背面（相距 180°）：以太阳为中心的圆环与 marker 整体落在球的另一侧、不会被画出，而平行圈、经线和地平线是全天球曲线，从任何公转位置看都与球冠相交，因此照常显示。这是 globe 镜头公转语义的正常结果，不是注解缺失。
- `view.elevation` 在 `globe` 下被 clamp 到 `[-89°, +89°]`，避免 ±90° 的 view-matrix 退化；trackball drag 与右侧 slider 共享此约束。
- **背面**（`globe_back_fade`）：每个像素的视线与球相交两次。默认只显示近交点；`globe_back_fade > 0` 时，远交点的光以**叠加**方式加到该像素上（晕是发光体，正面不遮挡背面），权重为 `exp(−depth / globe_back_fade)`（指数雾），`depth` 是远交点比轮廓离相机多出的距离。权重在球缘处为 1，背面与正面连续衔接，在 `depth = globe_back_fade` 处为 `e⁻¹ ≈ 0.37`，且永远不会精确到 0——刻意不设截止。背面的**线**——网格（`elevation` / `longitude`）、`horizon`、`angular_dist` 与 `view_dist`——也画在远交点处，每条线的不透明度乘以同一权重，并且位于正面线之下：两者重叠的像素上正面线胜出。marker（`zenith_nadir`、`markers`）与文字标签仍只画在正面。`visible` 与 `front` 对两个交点**各按其自身方向**裁剪：同一像素的近、远交点一般位于不同高度，因此在 `visible: upper` 下，位于地平线以下的远交点既不加光也不画线——即使它前面的近交点保留；位于地平线以上的远交点则照样透过被裁掉的近交点显示。天空 `background` 属于正面：近交点被裁掉的像素上，远交点的光画在黑色（`tone: print` 下为空白 `paper`）之上，而不是天空色。原始 XYZ 导出（`--format npy`、C API）不是显示，始终保留两侧能量。已知缺口：开启 `raypath_color` 时，合成图仍只按近交点裁剪 globe 像素。曝光不受影响（背面的光不计入落地能量）。GUI 预览与 CLI 使用同一权重，公式位于 `lm_proj::GlobeBackFadeWeight`（`src/core/shared/projection_shared.h`）。
- `.lmc` 兼容性：唯一新增字段是 `globe_back_fade`（默认 0），旧 `.lmc` 加载行为不变。

#### view（视角配置）

```json
{
  "azimuth": <角度>,
  "elevation": <角度>,
  "roll": <角度>
}
```

**默认值**：
- `azimuth`: 0.0
- `elevation`: 0.0
- `roll`: 0.0

#### grid（网格配置）

```json
{
  "angular_dist": [ ... ],
  "view_dist": [ ... ],
  "elevation": [ ... ],
  "longitude": [ ... ],
  "horizon": <布尔值>,
  "horizon_label": <布尔值>,
  "label": <布尔值>,
  "angular_dist_label": <布尔值>,
  "elevation_line": <布尔值>,
  "longitude_line": <布尔值>,
  "angular_dist_line": <布尔值>,
  "view_dist_line": <布尔值>,
  "view_dist_label": <布尔值>,
  "zenith_nadir": { ... }
}
```

**字段说明**：

| 字段 | 类型 | 必填 | 默认值 | 说明 |
|------|------|------|--------|------|
| `angular_dist` | 对象数组 | 否 | [] | 距太阳角距恒定的圈——最常见的就是 22° 与 46° 晕。**会被绘制。** `value`、`opacity`、`color` 均生效，`width` 不生效（见下）。本键缺失时会回退读取旧键 `central`。 |
| `view_dist` | 对象数组 | 否 | [] | 距相机**光轴**角距恒定的圈——`angular_dist` 的孪生，只是参考方向从太阳换成光轴。**会被绘制。** 规则相同：`value`、`opacity`、`color` 生效，`width` 不生效。圆心不是字段：它就是 `view` 自己的朝向（`azimuth` / `elevation` / `roll`），所以 `lens_shift` 不会让它漂移——镜头位移改变的是光轴落在画布上的位置，不是光轴本身，而圆跟着光轴走。v4.39 新增；文件里没有这个键时不画这族圈。 |
| `elevation` | 对象数组 | 否 | [] | 等高线——仰角恒定的线，单位为度。**会被绘制**（自 v4.18 起；此前版本只解析、不画）。规则与 `angular_dist` 相同：`value`、`opacity`、`color` 生效，`width` 不生效。 |
| `longitude` | 对象数组 | 否 | [] | 经度线——方位角恒定的线，单位为度。**会被绘制。** 规则与 `elevation` 相同。v4.18 新增；文件里没有这个键时得到空列表，即什么都不画。 |
| `horizon` | 布尔值 | 否 | false | 沿天球地平线（仰角 0）画一条线，只画在可见半球内。默认关闭，需显式设为 `true` 才绘制。 |
| `horizon_label` | 布尔值 | 否 | false | 是否绘制地平线的**文字**标注（`0°`）。v4.21 新增。与 `horizon` 独立：线关掉时标注照样出现。 |
| `label` | 布尔值 | 否 | false | 是否绘制 `elevation` 与 `longitude` 的**文字**标注——每条线所代表的角度。两族共用一个开关，对应 GUI 里唯一的网格标签控件。v4.21 新增。 |
| `angular_dist_label` | 布尔值 | 否 | false | 是否绘制 `angular_dist` 的**文字**标注（`22°`、`46°`）。v4.21 新增。 |
| `elevation_line` | 布尔值 | 否 | true | 是否绘制 `elevation` 的**线**。列表说等高线在哪里，这个开关说画不画线——所以 `label: true` 配 `elevation_line: false` 得到只有数字、没有线。默认为 `true`，与 `horizon` 不同：这个键出现之前写的文件里，非空列表本来就画着线，必须继续画。v4.26 新增。 |
| `longitude_line` | 布尔值 | 否 | true | 是否绘制 `longitude` 的**线**。形状与默认开启的理由同 `elevation_line`。v4.26 新增。 |
| `angular_dist_line` | 布尔值 | 否 | true | 是否绘制 `angular_dist` 的**线**。形状与默认开启的理由同 `elevation_line`；`angular_dist_label: true` 配它为 `false` 得到 `22°` / `46°` 的数字、没有圈。v4.26 新增。 |
| `view_dist_line` | 布尔值 | 否 | true | 是否绘制 `view_dist` 的**线**。与另外三族的独立线开关（`elevation_line` / `longitude_line` / `angular_dist_line`，v4.26）同形：列表说圈在哪里，这个开关说画不画线，所以 `view_dist_label: true` 配 `view_dist_line: false` 得到只有数字、没有圈。默认为 `true`，因为写了列表就是要画的。v4.39 新增。 |
| `view_dist_label` | 布尔值 | 否 | false | 是否绘制 `view_dist` 的**文字**标注（`30°`、`60°`……）。v4.39 新增。 |
| `zenith_nadir` | 对象 | 否 | 见下 | 在天顶与天底绘制的像素空间圆环标记。两个标记共用一个对象，而不是线数组：这两个方向是固定的，没有需要逐条命名的东西；GUI 也只对这一对标记给一个开关、一个颜色、一个半径。v4.19 新增。 |

**`zenith_nadir` 对象**：

```json
{
  "enabled": <布尔值>,
  "radius_px": <浮点数>,
  "opacity": <浮点数>,
  "color": [<r>, <g>, <b>]
}
```

**默认值**：
- `enabled`: false
- `radius_px`: 8.0
- `opacity`: 0.6
- `color`: [0.8, 0.2, 0.2]（sRGB）

**注意**：每个键都是可选的，包括 `enabled`——对象里出现但省略的字段沿用上面的结构体默认值。
`enabled` 默认为 false，所以完全不写 `zenith_nadir` 的配置什么都不画。

**四个 `*_label` 开关，以及它们**不**控制的那一件事**

它们决定的是标注**几何**是否被计算，这与该族自己的线画不画无关。对地平线来说这份独立性可以直接
用：`horizon_label: true` 配 `horizon: false` 渲染出数字、不画线。对其余几族，这份独立性从
v4.26 起可用——那一版给每族加了自己的 `*_line` 开关：`label: true` 配 `elevation_line: false`
渲染出等高线的数字、不画等高线。在那之前 schema 里无法表达这件事——"这族画不画"就等于"它的角度
列表非空与否"，所以要 `elevation` 的标注就等于要等高线本身。

它们**不**控制的是标注的**不透明度**。标注用它所属那族自己的颜色与不透明度绘制——`angular_dist`
/ `view_dist` / `elevation` / `longitude` 各条目自己的 `opacity` 与 `color`，地平线则用 `horizon_style`——
所以 `"opacity": 0` 的线连同它的标注一起不可见。这与 GUI 一致：标注从来都取它所属那族的外观；
让标注比线活得久的渲染器，画出来的东西是预览里看不到的。

渲染由 core 自己完成：CLI 没有 ImGui，所以它内嵌一套字体、自己栅格化标注，锚点与 GUI 预览读的
是同一份。两边在**哪些**标注出现、曲线把它们放在哪里这两点上一致。有两处差异是有意为之、不会用
阈值去抹平的：字形来自两个不同的栅格化器；GUI 还会把标注钳制在视口内、丢掉彼此碰撞的那个，而 CLI
把每个锚点画在它落下的位置。

**`central` 是 `angular_dist` 的旧名**

改名的理由是 `central` 从未说清这个数是什么：它就是**距太阳的角距**。两个解析器都把 `central`
当别名读；万一某个文件两个键都有，以 `angular_dist` 为准。写出端只写 `angular_dist`，所以旧文件
读进来再存出去就会换成新名。旧文件可以一直用下去——这里没有版本开关，因为两种拼写从来没有表示过
不同的含义。

C API 字段同步改名（`LUMICE_RenderParam.angular_dist` / `angular_dist_count`，原
`central_grid` / `central_grid_count`）。这是**源码级**兼容性破坏，内存布局不变；详见
`src/include/lumice_api_version.h` 中 `LUMICE_API_VERSION` 处的 BREAKING 说明。

**四族线各自画什么、忽略什么**

每条线独立设置 `value`、sRGB `color`、`opacity` 和可选的 `width_px`（名义全宽 1.5–12 像素，省略为 3）。绘制时用局部角度梯度换算半宽，Globe 背面也适用。旧 `width` 仍读写但不参与绘制。

`angular_dist` 还可指定 `center`（默认 `sun`，另有 `antisolar`、`anthelion`、`subsun`、`zenith`、`nadir`）及 `draw`（0 或缺省沿用本族开关，1 只画线、2 只标字、3 两者都画）。例如 `{"value":22.5,"center":"antisolar","draw":3,"width_px":5,"opacity":0.4}`。无需显示同名标记。`view_dist` 始终以镜头光轴为圆心。

- `grid.horizon_style` 可设 `color`、`opacity`、`width_px`，默认分别为 `[0.8,0.2,0.2]`、0.6、3。仍由 `horizon`、`horizon_label` 开关控制显示。
- `grid.display_overlay` 默认 false，保留旧 CLI 线性光逐线混合。GUI 导出时设为 true，在显示图像的 sRGB 空间混色，同样式经纬网只覆盖一次。此模式下，已经发射光线但当前视场没有落点时，仍绘制可见背景和标注。角距圈按列表逐条混合，再画 `view_dist` 和地平线。两条重合的 50% 圈等效 75%，背面按每笔不透明度乘衰减系数。GUI 导入核心 JSON 仍不读取 `grid`；请保存项目来保留可编辑的辅助线。

**为什么叫 `longitude` 而不是 `azimuth`**

经度线沿用标注层公共符号里已经在用的那个词（`LUMICE_ANNOTATION_LONGITUDE`、
`LUMICE_AnnotationRequest::longitude_deg`）。持久化键若改叫 `azimuth`，就等于给同一个概念造出
两套词汇，而这换不来任何东西。

**GUI 导出时如何填 `elevation` 与 `longitude`**

GUI 没有逐条网格线的控件：它由当前 FOV 推出**单一步长**（≥120° 时 30°，一路到 <2° 时 0.5°），
并对整个网格共用一种颜色和一个不透明度。导出时把这个步长**展开**成本 schema 依赖的显式列表——
等高线取 ±80° 内每隔一个步长一条、排除 0°（0° 由 horizon 拥有并自带颜色），经度线取半开区间
(-180°, 180°] 内每隔一个步长一条（这样 180° 只出现一次）——并把那份共用外观逐条重复写上。

所以**自适应步长是显示层的便利，不是模型的一部分**：模型就是这份列表，配置可以任意指定等高线与
经度线的位置、间距，甚至给每条线不同的颜色。

有一个后果值得在放大视角前知道：窄 FOV 会选到很细的步长，而细步长展开后可能超过
`LUMICE_MAX_CONFIG_GRID_LINES`（64）——20° FOV 就是 72 条经度线。此时 GUI **拒绝导出**，并给出
一条写明是哪一族、多少条的提示，而不是写出一份被截断的网格：截断意味着 CLI 渲染出来的图与屏幕上
的图悄悄不同。把 FOV 调大，或者关掉网格线，再导出即可。

**参考点标记**：`grid.markers` 默认 `[]`，最多 6 项；每项 `id` 必填且不能重复，取值为
`zenith`、`nadir`、`sun`、`subsun`、`anthelion`、`antisolar`。`enabled` 默认 `false`，
`color` 默认 sRGB `[0.8, 0.2, 0.2]`。例如在 `grid` 内写
`"markers": [{"id":"sun","enabled":true,"color":[1,0.5,0]}]`。
整组共用 `grid.markers_opacity`（默认 `0.6`）和 `grid.markers_radius_px`（默认 `8.0` 像素）。
非空 `markers` 列表完全取代旧的 `zenith_nadir` 标记对；空列表或省略则回落到 `zenith_nadir`。

**网格线配置**：

```json
{
  "value": <角度>,
  "color": [<r>, <g>, <b>],
  "opacity": <浮点数>,
  "width": <浮点数>
}
```

**默认值**：
- `color`: [1.0, 1.0, 1.0]（白色）
- `opacity`: 1.0
- `width`: 1.0

## 配置验证规则

<a id="id-唯一性验证"></a>

### ID 约定

建议在 `crystal`、`filter`、`render` 各数组内使用不重复的正整数 `id`，以便明确引用。
CLI 并不校验这几类 `id` 的唯一性或 `id > 0`；`0` 和重复值可以加载，core 的映射保留先插入的定义。
这不同于互斥着色使用的 `population` 和 `created`，后两者有额外的正整数与唯一性约束。

### ID 引用有效性验证

- `scene.scattering[].entries[].crystal` 引用的晶体ID必须存在于 `crystal` 数组中
- `scene.scattering[].entries[].filter` 引用的过滤器ID必须存在于 `filter` 数组中（如果指定）
**注意**：`scene` 是单个对象，不是数组。`light_source` 是 `scene` 内的内联对象，不再需要 ID 引用。所有定义在 `render` 数组中的渲染器均自动生效。

### 数组长度匹配验证

- `scene.light_source.spectrum` 格式为字符串（标准光源名称）或对象数组（每个对象含 `wavelength` 和 `weight`）
- `crystal[].shape.face_distance` 使用前 6 个元素；短数组中剩余面补为 `1.0`，长数组在第 6 项后截断，不因长度而拒绝
- `crystal[].shape.upper_indices` / `crystal[].shape.lower_indices` 必须恰好为 3 个整数（如果指定）。
  长度不是 3 的数组会被报出来、并保留 wedge 角原有的取值，而**不是**静默跳过。完整规则与每种拒绝的
  表现形态见[读懂 Miller 指数回退警告](#12-读懂-miller-指数回退警告)
- `crystal[].shape.sync_group.face_distance` 建议使用 6 项数组；比 6 短会将剩余槽位
  按独立（0）处理，比 6 长会被截断，而不是报错拒绝——详见[形状标量 Sync
  Group](#形状标量-sync-group)
- `render[].resolution` 数组长度必须为 2
- `render` 最多 `LUMICE_MAX_CONFIG_RENDERERS`（4）个条目；更长的数组在解析 config 时即被拒绝
  （`config has N "render" entries, exceeding the limit of 4`），与将要运行它的后端无关

### 配置容量上限

下表列出 `src/include/lumice_scene.h` 的全部 `LUMICE_MAX_CONFIG_*` 上限；CLI/Scene API 在加载时检查相应容量。互斥着色另有更严格的运行约束，见着色一节。

| 常量 | 上限 | 适用范围 |
|------|-----:|----------|
| `LUMICE_MAX_CONFIG_CRYSTALS` | 256 | 晶体定义数 |
| `LUMICE_MAX_CONFIG_FILTERS` | 256 | 过滤器定义数 |
| `LUMICE_MAX_CONFIG_RENDERERS` | 4 | 渲染器数 |
| `LUMICE_MAX_CONFIG_SCATTER_LAYERS` | 8 | 散射层数 |
| `LUMICE_MAX_CONFIG_SCATTER_ENTRIES` | 256 | 每个散射层的条目数 |
| `LUMICE_MAX_CONFIG_RAYPATH_LEN` | 64 | 每条字面光路的面号数 |
| `LUMICE_MAX_CONFIG_SPECTRUM_ENTRIES` | 255 | 离散光谱条目数 |
| `LUMICE_MAX_CONFIG_COMPLEX` | 32 | 每场景的复合过滤器组合数 |
| `LUMICE_MAX_CONFIG_CLAUSES` | 4096 | 每个复合过滤器的 OR 子句数 |
| `LUMICE_MAX_CONFIG_TERMS` | 64 | 每个子句的 AND 项数 |
| `LUMICE_MAX_CONFIG_COLOR_CLASSES` | 64 | 旧格式着色类数 |
| `LUMICE_MAX_CONFIG_COLOR_REFS` | 32 | 每个旧格式着色类的 match 引用数 |
| `LUMICE_MAX_CONFIG_GRID_LINES` | 64 | 每个渲染器各网格族的线数 |
| `LUMICE_MAX_CONFIG_MARKERS` | 6 | 每个渲染器的标记数；ID 还须唯一 |

### 多个渲染器与 GPU 路

`render` 里的每一个条目都由**同一次**仿真服务。legacy CPU 路上每个渲染器各有一个 host 侧 consumer，
对同一批出射光线各自投影。GPU 路（`--backend metal` / `cuda`，或 `LUMICE_TRACE_BACKEND` 覆盖）同样
由一个 device session 服务全部渲染器：每条出射光线在 trace kernel 的出射尾部逐渲染器投影一次，写入
各自的 device 面，所以一份双渲染器文档（GUI 导出的形态：预览 + 导出投影）的吞吐接近单渲染器，而不是
两倍代价——Metal 上实测为任一单渲染器的 0.91–0.95×
（`test/performance/test_metal_multi_renderer_throughput.py`），并且不再因为渲染器多于一个而回退到
CPU 路。机制见 `doc/backends/seam-design.md` §4.2.1。

GPU 路仍可能拒绝一份 config 而整批改走 CPU 路（不做逐渲染器混合）：

- config 的渲染器数超过后端每 session 能服务的数量（Metal 与 CUDA 均为 4——与上面解析期拒绝的数量
  相同，所以从 config 文件无法触发）；
- 某个渲染器被后端的兼容性检查拒绝（今天两个后端都接受全部镜头类型与视角，所以同样无法触发）；
- 后端在运行中途失败（设备或 pipeline-state 错误）。

发生以上任一情况时，CLI 会在统计行上说明（光线计数之后的 `backend=cpu, fell_back=true`，见
[CLI 快速上手](user-manual/03-cli-quickstart_zh.md)），`benchmark` 子命令的 `[BENCHMARK]` JSON 带有
同样的 `backend` / `fell_back` 字段，C API 则经 `LUMICE_GetActiveBackend` /
`LUMICE_GetBackendFallbackFlag` 报告（GUI 轮询后者）。光路分析会话不算回退：它按设计就在 CPU 路上运行。

### 数值范围验证

- 角度值通常在 -180 到 180 度之间（某些情况下可能超出）
- `crystal[].shape.upper_h` 和 `lower_h` 并不被钳制在 `[0.0, 1.0]`：负值会先取绝对值
  再参与构造，任何 `>= 1.0` 的值都得到与恰好 `1.0` 相同的满顶结果——这不是错误。
  各区间实际产出的形状见下方 [pyramid 形状合法性](#pyramid-形状合法性)。
- `render[].background` 和显式指定的 `ray_color` 染色分量取值为 0.0 到 1.0。
- `render[].background` 是 **sRGB**：在没有晕能量的像素上，渲染出来的颜色就精确等于这里写的三元组。
  读取配置时会转换为线性空间，因为背景是加到晕的辐亮度上的，这个加法只在线性空间里才有意义；
  写出配置时再转换回 sRGB。（`ray_color` 则是线性的——它是施加在辐亮度上的着色，不是观察者直接看到的颜色。
  `LUMICE_RenderParam` C 结构体的这两个字段都是线性的，只有 JSON 键的语义不同。）

### pyramid 形状合法性

- **`upper_h` / `lower_h` 的边界语义**：
  - `0.0`（或折叠后为 `0.0` 的负值）：该侧完全没有锥，改由一个基面封口（基面如何
    挂接见下方 `prism_h == 0.0` 的三种组合）。
  - `(0.0, 1.0)`：锥在未到顶点前被截断（一个平顶棱台），该侧在截断面处有一个基面。
  - `>= 1.0`：该侧锥到达完整顶点——该侧没有基面。大于 `1.0` 的值不是错误，会得到
    与恰好 `1.0` 相同的结果。
  - 紧贴 `1.0` 下方的一段极窄区间的 `upper_h`/`lower_h`（量级约 `1e-4` 宽）会被
    直接吸附为精确的满顶点，而不是按请求的分数高度产出。这是刻意设计：它替代了
    历史上落在这段区间的晶体会静默丢失整个锥的缺陷。该吸附在什么情况下会打日志，
    见下方[常见配置错误](#常见配置错误)一节。
- **wedge 角合法性**：一侧锥的 wedge 角——直接给定的 `upper_wedge_angle`/`lower_wedge_angle`，
  或由 `upper_indices`/`lower_indices`（Miller 指数）推出的等效角——必须落在
  `[0.1°, 89.9°]` 区间内，**两个端点都包含**：恰好 `0.1` 与恰好 `89.9` 仍会构建出锥。
  超出该区间时该侧锥被当作不存在处理，与 `upper_h`/
  `lower_h` 折叠为 `0.0` 效果相同——且不打印任何警告（只要晶体其余部分——另一侧的
  锥或棱柱段——仍能凑够面数，形状照常构建）。这种静默只发生在直接给 `upper_wedge_angle`/
  `lower_wedge_angle` 的路径上：由 Miller 指数推出的越界角在成为角度之前就被拒绝，并且会报出来
  ——见[读懂 Miller 指数回退警告](#12-读懂-miller-指数回退警告)。

  **这个角是从哪儿量起的。** wedge 角是锥面与 **c 轴**的夹角，等价地说，是锥面与它所升起的
  那个棱面（侧面）之间的夹角；它**不是**锥面与基面（顶/底面）的夹角。两者极易混淆，因为
  晶体学表格通常给的是与基面的那个角。冰的经典锥面 `{1, 0, -1, 1}` 在文献里记作与基面成
  62.0°，同一个面在这里是 `upper_wedge_angle = 28.0°`——因为 90° − 62.0° = 28.0°。直接从表格抄来
  而漏掉这一步减法不会报错，只会构建出一个明显不同的晶体，所以值得专门说明。
- **`prism_h == 0.0`（没有直棱柱段）在三种锥组合下均合法**：
  - *一侧有锥、另一侧没有*：合法。无锥一侧的基面直接由有锥一侧侧壁环的顶点构成
    ——反正也没有棱柱侧壁可挂接。
  - *两侧都有锥*：合法——一个没有直段的双锥体，两个锥直接在同一圈顶点相接；两侧
    都不会有基面（基面只出现在没有锥的那一侧）。
  - *两侧都没有锥*：零体积。该晶体会被丢弃、贡献零能量，与其它退化形状一致——这
    是三种组合里唯一不合法的一种。
- **`face_distance` 不规则时，顶点可能变成一条棱而非一个点**——这是合法几何，不是
  退化输入。当 6 个 `face_distance` 并不全相等时，定位锥顶点的求解可能在一条线段
  上同时取得最大值，而非单点，此时"顶点"其实是一条两端点的棱。每个端点只属于六个
  锥面里平面确实经过它的那个子集，不是全部六个。

### 必填字段验证

- 顶层 `crystal`、`filter`、`render` 数组和 `scene` 对象均必填；`filter` 可为 `[]`
- `scene.light_source`: `type`, `altitude`, `spectrum` 必填；`lamp` 另需 `azimuth`, `distance`, `radius`, `range`, `extinction`
- `crystal`: `id`, `type`, `shape` 必填
- `filter`: `id`, `type` 必填
- `scene`: `light_source`, `ray_num`, `max_hits`, `scattering` 必填
- `scene.scattering[]`: `prob` 必填（没有默认值——缺失 `prob` 会被拒绝；不存在隐式回落到 0，
  想保留旧的"不做多次散射"行为必须显式写 `"prob": 0`）
- `scene.scattering[].entries[]`: `crystal` 必填
- `render`: `id`, `resolution` 必填
- `crystal[].axis` 只要存在就要求 `zenith`；`azimuth` 与 `roll` 可以各自独立省略
  （见上方 [axis（方向分布）默认值](#axis方向分布默认值)）
- 任何写成对象的分布槽——`axis.{zenith,azimuth,roll}`，以及形状标量
  `height` / `prism_h` / `upper_h` / `lower_h` / `face_distance[]` 中的任一项——都要求 `type`。
  分布槽也可以写成一个裸数字表示固定值（如 `"zenith": 30`），此时不需要 `type`。

有限运行的 `ray_num` 必须是正整数（`> 0`），持续运行请写 `"infinite"`。CLI 会以 `LUMICE_ERR_INVALID_VALUE` 拒绝 `0`、负数（包括 `-1`）和 JSON 浮点数（包括 `1.0`），并报告字段路径 `scene.ray_num`。

### 类型验证

- `crystal[].type` 必须是 "prism" 或 "pyramid"
- `scene.light_source.type` 必须是 "sun" 或 "lamp"；Lamp 另需上述物理字段和取向支持校验
- `filter[].type` 必须是 "none"、"raypath"、"entry_exit"、"direction"、"crystal" 或 "complex"
- `render[].visible` 必须是 "upper"、"lower" 或 "full"
- `render[].lens.type` 必须使用[镜头表](#lens镜头配置)中的名称。

### CLI 错误码

加载失败时，CLI 会记录 JSON 字段路径与拒绝原因；JSON 语法错误则记录解析原因。
同时还会打印文件名、`LUMICE_ERR_*` 错误码名称及其数值，例如：
`Error: failed to load configuration from file 'config.json': LUMICE_ERR_INVALID_VALUE (error code 5)`。
数字来自 `src/include/lumice_base.h` 的 `LUMICE_ErrorCode`（`0` 为成功）：

| 码 | 名称 | 含义 |
|---:|------|------|
| 1 | `LUMICE_ERR_NULL_ARG` | API 参数为空 |
| 2 | `LUMICE_ERR_INVALID_JSON` | JSON 语法错误（包括注释） |
| 3 | `LUMICE_ERR_INVALID_CONFIG` | 配置结构、引用或容量错误 |
| 4 | `LUMICE_ERR_MISSING_FIELD` | 缺少必填字段 |
| 5 | `LUMICE_ERR_INVALID_VALUE` | 字段取值或类型非法 |
| 6 | `LUMICE_ERR_FILE_NOT_FOUND` | 无法打开配置文件 |
| 7 | `LUMICE_ERR_SERVER` | 服务端错误 |
| 8 | `LUMICE_ERR_UNKNOWN` | 未知错误 |

例如，缺少顶层 `filter` 或散射层 `prob` 返回 `LUMICE_ERR_MISSING_FIELD`（`4`），非法的 `visible`、`ev_mode`、`display_mode` 或 `ray_num` 返回 `LUMICE_ERR_INVALID_VALUE`（`5`）。请阅读同时出现的字段路径诊断，定位被拒绝的输入。部分范围检查在提交配置时才执行，可能通过提交失败与日志报告。

## 常见配置错误

### 1. 晶体ID未定义错误

**错误描述**：散射条目引用了不存在的晶体ID

**错误示例**：
```json
{
  "scene": {
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 999}
        ]
      }
    ]
  }
}
```

**正确示例**：
```json
{
  "crystal": [
    { "id": 1, "type": "prism", "shape": { "height": 1.3 } }
  ],
  "scene": {
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 1}
        ]
      }
    ]
  }
}
```

### 2. scattering 使用旧的并行数组格式

**错误描述**：使用旧的 `crystal[]`/`proportion[]`/`filter[]` 并行数组格式

**错误示例**：
```json
{
  "scattering": [
    {
      "prob": 0,
      "crystal": [1, 2, 3],
      "proportion": [10, 20, 30],
      "filter": [1, 2, -1]
    }
  ]
}
```

**正确示例**：
```json
{
  "scattering": [
    {
      "prob": 0,
      "entries": [
        {"crystal": 1, "proportion": 10, "filter": 1},
        {"crystal": 2, "proportion": 20, "filter": 2},
        {"crystal": 3, "proportion": 30}
      ]
    }
  ]
}
```

### 3. 类型错误

**错误描述**：使用了错误的晶体类型名称

**错误示例**：
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "HexPrism"  // 错误：应使用 "prism"
    }
  ]
}
```

**正确示例**：
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "prism"  // 正确：使用 "prism"
    }
  ]
}
```

### 4. 缺少必填字段

**错误描述**：缺少必填字段

**错误示例**：
```jsonc
{
  "crystal": [
    {
      "id": 1,
      "type": "prism"
      // 错误：缺少 "shape" 字段
    }
  ]
}
```

**正确示例**：
```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": {
        "height": 1.3
      }
    }
  ]
}
```

### 5. 配置结构错误

**错误描述**：配置结构不符合要求

**错误示例**：
```jsonc
{
  "scene": [
    {
      "id": 1,
      "light_source": 1  // 错误：scene 不再是数组，light_source 不再是ID引用
    }
  ]
}
```

**正确示例**：
```json
{
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 20.0,
      "spectrum": "D65"
    },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 1}
        ]
      }
    ]
  }
}
```

### 6. ray_num 的无限运行写法

无限运行请使用字符串 `"infinite"`；有限计数必须是正整数（`> 0`）。CLI 会以 `LUMICE_ERR_INVALID_VALUE`
拒绝 `0`、负数（包括旧的数值写法 `-1`）和 JSON 浮点数（包括 `1.0`）。以下为局部字段：

```json
{"scene": {"ray_num": "infinite"}}
```

### 7. 读懂"顶点吸附"警告

**错误描述**：`upper_h` 或 `lower_h` 落得足够接近 `1.0`，求解器把该侧锥直接吸附为
精确满顶点，而不是按请求的分数高度构造。产出的晶体依旧是合法实体——这不是拒绝——
但这条日志值得一读，因为它说明这次请求正好落在"截断"与"满顶"两个判据的交界上
（参见上方 [pyramid 形状合法性](#pyramid-形状合法性)）。

**日志长这样**（源自 `src/core/geo3d_closedform.cpp`）：
```
ComputeClosedFormPyramid: <upper|lower> cone has no cross-section at inset <m>
(apex inset <apex_m>), yet is not recognised as collapsed; face_distance=[...].
Degrading that cone to a single apex point. To get the truncated shape instead,
move upper_h/lower_h away from 1.0 or widen the spread between face_distance
entries.
```

**该怎么改**：按日志自带的建议——把 `upper_h`/`lower_h` 调得离 `1.0` 更远一些，或者
拉开 `face_distance` 各分量之间的差距。在当前已落地的容差绑定下，这条路径按设计
预期永远不会触发（覆盖近顶点窗口的 413,280 个采样点扫描里一次都没触发过）；如果
你真的看到它，说明你撞上了一个比已收窄窗口更极端的边缘情况，同样的两条建议依然
适用。

### 8. 读懂"面被丢弃"警告

**错误描述**：晶体上有一个面窄到几何求解器已经分辨不出来了——通常是某个侧面，
它的两个界定角点之间只差晶体自身尺寸的几倍 `1e-5`。求解器在遍历横截面时确实碰到了
这个面，却没能在它上面留下 3 个互异顶点，于是这个面被丢弃。与上面的"顶点吸附"不同，
这次的产出**不是**合法实体：被丢弃那个面旁边的各个面仍然保留着本该由它封口的边，
于是曲面上留了一个洞。

下游没有任何东西会拦下这样的晶体——合法性检查只数存在的面数，不检验它们是否构成
闭合曲面——所以这条警告是你唯一能拿到的信号。光线照样会在剩下的面上折射，这一轮
仿真也照样会给出统计结果。

**日志长这样**（源自 `src/core/geo3d_closedform.cpp`）：
```
ComputeClosedFormPyramid: face slot(s) [13] were reached by the emitter but kept
fewer than 3 distinct vertices, so they are dropped and the surface they bounded is
left open; face_distance=[...], upper_h_inset=..., lower_h_inset=... This crystal has
a face thinner than the solver can resolve. To get a well-formed solid instead, widen
the spread between the face_distance entries around the offending face, or move
upper_h/lower_h away from that face's collapse height.
```

**该怎么改**：日志里的 slot 编号就指名了出问题的面——`0`/`1` 是上下两个基面，
`2`–`7` 是六个棱面，`8`–`13` 是上锥六个面，`14`–`19` 是下锥六个面，其中第 `i` 项与
`face_distance[i]` 共用方向 `i`。把该方向附近的 `face_distance` 各分量差距拉开，
让这个面要么明确存在、要么干净地不存在，而不是卡在分辨率边界上。如果这个面不是在
肩部、而是在锥面中途才收缩掉，调整 `upper_h`/`lower_h` 同样有效。

### 9. scattering 层缺少 `prob`

**错误描述**：`scene.scattering[]` 的某一层缺少必填字段 `prob`。这里没有隐式默认值——
历史上会静默回落到 `0.0`，但这个回落已经被移除。

**报错原文**：
```text
scene.scattering[0] is missing required field "prob" (multi-scattering probability). The
historical default was 0.0; add "prob": 0 explicitly to keep that behavior.
```

**错误示例**：
```jsonc
{
  "scattering": [
    {
      // 错误：缺少 "prob"
      "entries": [{"crystal": 1}]
    }
  ]
}
```

**正确示例**：
```jsonc
{
  "scattering": [
    {
      "prob": 0,  // 正确：即使想保留旧的不做多次散射行为，也要显式写出来
      "entries": [{"crystal": 1}]
    }
  ]
}
```

### 10. 分布对象缺少 `type`

**错误描述**：分布槽（`axis.zenith` / `axis.azimuth` / `axis.roll`，或形状标量如 `height`、
`prism_h`、`upper_h`、`lower_h`、`face_distance[]` 中的某一项）写成了 JSON 对象却省略了
`type`。裸数字不需要 `type`；对象需要。

**报错原文**（axis 三槽会自报槽名；形状标量共用一条不点名字段的通用消息）：
```text
axis.zenith is a distribution object with no "type". Write axis.zenith either as a bare number
for a fixed angle (e.g. "zenith": 20) or as an object naming the distribution (e.g. "zenith":
{"type": "gauss", "mean": 20, "std": 5}).
```
```text
distribution object is missing required key "type". Write either a bare number (e.g. 20) or an
object naming the distribution (e.g. {"type": "gauss", "mean": 20, "std": 5}).
```

**错误示例**：
```jsonc
{
  "axis": {
    "zenith": { "mean": 20, "std": 5 }  // 错误：缺少 "type"
  }
}
```

**正确示例**：
```jsonc
{
  "axis": {
    "zenith": { "type": "gauss", "mean": 20, "std": 5 }  // 正确
  }
}
```

### 11. `axis` 存在但缺少 `zenith`

**错误描述**：只要写了 `axis`，就必须写 `zenith`——此时它没有默认值。
（想要默认的固定朝向，应整个省略 `axis`；见上方
[axis（方向分布）默认值](#axis方向分布默认值)。）

**报错原文**：
```text
axis is present but has no "zenith", which is required whenever `axis` is written at all (omit
`axis` entirely to get the default orientation instead). Write axis.zenith either as a bare
number for a fixed angle (e.g. "zenith": 20) or as an object naming the distribution (e.g.
"zenith": {"type": "gauss", "mean": 20, "std": 5}).
```

**错误示例**：
```jsonc
{
  "axis": { "azimuth": 0 }  // 错误："axis" 存在但缺少 "zenith"
}
```

**正确示例**：
```jsonc
{
  "axis": { "zenith": 30, "azimuth": 0 }  // 正确
}
```

### 12. 读懂 Miller 指数回退警告

**错误描述**：`upper_indices` / `lower_indices` 指定的是晶体锥面所在的那个 Miller 面，
当它们无法指向一个真实的面时，会被整体拒绝，而不是取其中一部分来用。

这三个整数是 `(h, k, l)`——约简后的三指数记法，**不是**把四指数 Miller-Bravais 标号
去掉一位。GUI 的晶体编辑器显示的是四指数形式 `{h, k, i, l}`（冰的默认值读作
`{1, 0, -1, 1}`），其中第三个数是**推导出来的、并不单独存储**：`i = -(h + k)`。
所以在这里写四个数并不是"同一件事写长一点"，而是多写了一个数，会被拒绝。由于默认值的
`k = 0`，`i` 恰好等于 `-h`，两种记法的数字集合看起来一样、只是顺序不同——这正是这个错误
既容易犯、又不容易被发现的原因。

以下情况会被拒绝：

- 数组不是恰好 3 个整数——包括从 GUI 抄来的四指数标号，以及只写了一半的三元组；
- `k != 0`——相对棱边转过一定角度的锥面不是本晶体模型能表达的形状，因此没有可换算的角度；
- `h` 或 `l` 为负；
- 任一元素不是整数；
- `h` 与 `l` 各自合法，但二者之比得到的角度落在 `[0.1°, 89.9°]` 之外——这样的角构建不出任何面，
  见上方 [pyramid 形状合法性](#pyramid-形状合法性)。

`h == 0` **不属于**拒绝。它表示这一侧没有锥，该侧 wedge 角取 0。这是合法文档，不会有任何提示。

**报错原文**：三个入口拒绝的输入集合一致，但报出的文字不逐字相同。命令行配置解析与 C API
共用同一条简短、统一的日志；GUI 文档导入写的是一整句更详细的话，并且额外会弹出一个导入警告
弹窗，而不只是写进日志面板。两边说的是同一件事——哪个字段、为什么被拒绝、保留了多少度——
只是措辞不同。

命令行配置解析与 C API（`src/config/crystal_config.cpp`、`src/server/scene_json_to_config.cpp`）：
```text
Crystal shape "upper_indices": [1,0,-1,1] is not a usable wedge angle (invalid, offending
index -1); keeping 28.00.
```
`offending index` 指出是三个槽位中的哪一个的问题——`0` = h，`1` = k，`2` = l；当没有任何单个槽位
该负责时为 `-1`：数组个数不对不能怪到某一个槽位头上，而角度不可构建来自 h:l 这个**比值**，是两个
各自合法的整数组合出来的结果。

GUI 文档导入（`src/gui/file_io.cpp`）把同样的判定写成一整句话而不是短代号，读者不需要对照上面
`offending index` 的编号表就能知道是哪个字段出了问题：
```text
crystal id=0 shape.upper_indices states [1,0,-1], which is not a usable wedge angle: l must not
be negative. Keeping 28.00 degrees.
```

**如何处理**：wedge 角会保留它原有的取值——字段默认的 28.0°，或者此前 `upper_wedge_angle`/`lower_wedge_angle`
已经设定的值。它不会被清零、也不会变成负数，所以被拒绝的文档照样能渲染出图；只是渲染出来的不是你
要的那个晶体。正确写法是三个非负整数且 `k = 0`：

```jsonc
{
  "upper_indices": [1, 0, 1],    // 正确：(h, k, l)，k = 0 -> upper_wedge_angle = 28.0 度
  "lower_indices": [1, 0, -1, 1] // 错误：GUI 的四指数标号，应去掉推导出的 i = -(h+k)
}
```

直接给 `upper_wedge_angle` / `lower_wedge_angle` 始终是另一条可选路径——两者同时存在时，显式角度优先，
指数根本不会被读取。

## 配置最佳实践

### 性能优化建议

1. **光线数量设置**：
   - 测试时使用较小的 `ray_num`（如 10000）
   - 生产环境根据需求调整，通常 1000000 以上
   - 使用 `"infinite"` 进行持续模拟

2. **配置复用**：
   - 避免重复定义相同的晶体，通过 ID 引用复用

3. **过滤器使用**：
   - 合理使用过滤器可以减少不必要的计算
   - 在 `scene.scattering[].entries[]` 中使用 `filter` 字段

### 常见场景配置模板

#### 简单日晕模拟

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 1.2 }
    }
  ],
  "filter": [],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 20.0,
      "diameter": 0.5,
      "spectrum": "D65"
    },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      {
        "prob": 0,
        "entries": [
          {"crystal": 1}
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "resolution": [1920, 1080],
      "lens": { "type": "linear", "fov": 40 }
    }
  ]
}
```

#### 多晶散射模拟

```json
{
  "crystal": [
    { "id": 1, "type": "prism", "shape": { "height": 1.2 } },
    { "id": 2, "type": "prism", "shape": { "height": 0.8 } },
    { "id": 3, "type": "pyramid", "shape": { "prism_h": 1.0, "upper_h": 0.3 } }
  ],
  "filter": [
    { "id": 1, "type": "raypath", "raypath": [3, 5], "symmetry": "P" },
    { "id": 2, "type": "entry_exit", "entry": 3, "exit": 5 }
  ],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 20.0,
      "spectrum": "D65"
    },
    "ray_num": 1000000,
    "max_hits": 7,
    "scattering": [
      {
        "entries": [
          {"crystal": 1, "proportion": 100},
          {"crystal": 2, "proportion": 50},
          {"crystal": 3, "proportion": 30}
        ],
        "prob": 0.2
      },
      {
        "prob": 0,
        "entries": [
          {"crystal": 2, "proportion": 20, "filter": 2},
          {"crystal": 3, "proportion": 100, "filter": 1}
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "resolution": [1920, 1080],
      "lens": { "type": "linear", "fov": 40 }
    }
  ]
}
```

### 调试配置建议

1. **小规模测试配置**：
   - `ray_num`: 100 或更小
   - 使用单一波长（`"spectrum": [{"wavelength": 550, "weight": 1.0}]`）
   - 减少晶体数量

2. **详细日志配置**：
   - 查看配置解析日志以定位问题

## GUI 个人默认值（用户覆盖文件）

这是**独立于上述场景配置的另一份文件**——它不与 `crystal`/`filter`/`scene`/`render` 放在一起，只被 GUI 读取，CLI 从不读取。它让用户把自己的习惯（常用镜头、调过的 axis 预设）固化下来，在本机每次新建文档时套用，而不是把某一个用户的习惯写死成所有人的出厂值。

#### 文件位置

每个操作系统的用户级配置目录下一份 JSON 文件，绝不放在可执行文件旁边（只读安装或多用户机器上后者可能不可写）：

| 平台 | 位置 |
|------|------|
| Windows | `%APPDATA%\Lumice\user_defaults.json` |
| macOS | `~/Library/Application Support/Lumice/user_defaults.json` |
| Linux | `$XDG_CONFIG_HOME/lumice/user_defaults.json`，未设置时回退 `~/.config/lumice/user_defaults.json` |

GUI 的文件日志由 Log 面板的 **File** 开关控制，默认关闭。关闭时启动、使用和退出均不会创建或清空日志。开启后追加写入：普通启动使用上述配置目录下的 `lumice.log`；`--user-config <dir>` 使用 `<dir>/lumice.log`；`--no-user-config` 使用本次进程独占的系统临时目录中的 `lumice.log`，不访问个人目录或当前目录中的共用日志。没有可用的默认配置目录时也使用独占临时目录。面板显示实际写入的完整路径。关闭会刷新并停止文件写入，再开启继续追加到同一路径，已有内容保留。临时日志在退出后保留，便于收集诊断。

如果日志目录或文件不可写，File 保持关闭，面板显示原因；控制台和面板日志仍然可用，不会回退到个人日志或其他共用位置。

#### 格式：一份残缺的 GuiState 文档 + 预设子树

文件主体**不是新格式**——它是 `.lmc` 文件序列化配置区时所用的同一份 JSON 的局部转储（同样的文档级字段：`sun`、`sim`、`renderer`，以及叠加层颜色、宽高比预设、背景图等视图类字段）。文件里缺的 key 一律回退到出厂值，因为读取它的解析器就是 GUI 到处复用的那一个，而该解析器一贯把"缺 key"当作"用出厂值"——本文件没有另开一套合并逻辑。

除此之外，一个 `presets` 子树携带内置 axis 方向预设各自的覆盖值，例如：

```json
{
  "renderer": { "lens_type": "fisheye_orthographic" },
  "presets": {
    "axis": {
      "column": { "zenith_std": 0.3, "zenith_type": "laplacian" }
    }
  }
}
```

`presets.axis` 下可用预设名为 `column`、`plate`、`parry`、`lowitz`、`random`（没有 `custom` 条目）。
每个预设可独立覆盖九个键：`zenith_mean`、`zenith_std`、`zenith_type`、`azimuth_mean`、`azimuth_std`、
`azimuth_type`、`roll_mean`、`roll_std`、`roll_type`。
数值面要求有限数字，按原值保存；超出分类器容差域也不会被钳制。类型面接受 `gauss`、`gauss_legacy`、
`laplacian`、`uniform`、`zigzag`，不按预设族限制。未知拼写被忽略并报告；一个坏键不影响其它合法键。
缺键使用内置值，Random 与其它预设一样可覆盖全部九个键。

`presets.wedge` 是自定义 Miller 指数预设数组，如 `[{"h":1,"k":0,"l":2}]`。
每项要求整数 `h`、`k`、`l`，且须能构建锥面；不可用或重复的三元组被忽略并报告。

`app` 子树保存应用偏好，与文档默认值和预设库分开：

| 键 | 类型 / 取值 | 用途 |
|----|-------------|------|
| `use_gpu_backend` | 布尔 | 新文档是否使用 GPU |
| `worker_count` | 整数；`0` 自动 | 新文档仿真 worker 数；界面编辑范围 ≥ 0 |
| `entry_edit_preview_style` | 整数 `0`–`3` | Entry Edit 启动风格：Wireframe、Hidden Line、X-Ray、Shaded；默认 `1` |
| `ui_scale_multiplier` | `0.75`、`1.0`、`1.25`、`1.5`、`2.0` | UI 缩放倍率；默认 `1.0` |
| `lamp_main_coordinates` | `"ground"` / `"eye"` | 两处 Lamp 编辑入口共享启动坐标；默认 `"ground"` |
| `lamp_scene_coordinates` | `"ground"` / `"eye"` | 旧设置回读；仅在 `lamp_main_coordinates` 缺失时采用 |

文档默认值只接纳可用作默认值的字段；晶体、散射层、过滤器和着色集合不会从此文件导入为新文档内容。

#### 降级输入的处置

文件本身无法解析、字段类型不符、预设值非数字或非有限、预设 type 无法识别，这几种情况都归入同一个提示通道，而不是散落成若干条各写各的警告，方便用户在一处看全所有被忽略或调整的内容。字段级类型错误会丢弃整份覆盖文件的 GuiState 半区（不会出现只应用一半的结果）；`presets` 子树的解析与之独立。

**文档默认值只在全新文档上生效**——它绝不会覆盖正在打开的文件里已经写明的值，无论这份文件是 `.lmc` 工程文件还是通过 GUI 导入的 CLI JSON 配置。打开别人发来的文件，看到的永远是那份文件自己指定的值（或它省略部分的出厂值），与执行加载的这台机器上保存了什么无关。

#### 编辑：每次 Save 一次写盘，从不是文件的实时视图

顶栏 `Settings` 按钮打开的 `Settings` 面板在打开时读取覆盖文件。
Keep 选择、预设库和应用偏好的编辑先保存在内存中；只有按 **Save as my defaults** 才写入文件。
Close、标题栏 X 或 Esc 会丢弃未保存的默认值编辑，磁盘文件保持原样。
表格的 Current value 编辑直接修改当前文档，UI scale 也会立即预览；关闭面板不会撤销这些现场修改。

表格的 **Keep** 决定哪些文档字段会被保存：勾选的行写入当前文档值，未勾选的行从覆盖中移除。
**Reset all my defaults** 清空文档行的 Keep 选择，仍须按 **Save as my defaults** 落盘；预设库与应用偏好保持原样。
预设库与 `app` 的编辑随同保存。

面板表格里有两列命名了同一个 key 的两个不同值，值得在这里说清楚，因为两者极易被混淆：

- **"Current value"（当前值）**——当前文档中这个 key 的值，勾选 Keep 后会由 "Save as my defaults" 写入。它不是磁盘上这份文件现在存的值；"Source" 列的 "Mine" 表示已有该键的已保存覆盖，否则显示 "Factory"。
- **"Origin value"（出厂值）**——字面意义的出厂值，即 `GuiState{}` 序列化后的结果，没有叠加任何东西。它不是"你开始编辑前的生效默认值"——一个你曾保存过非出厂值的 key，这一列显示的出厂值与此无关，恒定不变。

面板的内部架构（一行的存在性如何从序列化文档生成、它的编辑器为何是一张独立的注册表、以及上面这套副本模型的完整形态）见 `doc/gui/gui-state-governance.md` §8。

#### `--user-config` / `--no-user-config`

两个 CLI 开关（刻意不做成环境变量——用户可见的行为开关交给 env var 会导致逐机器静默漂移）：

- `--user-config <dir>`：用指定目录代替 OS 默认目录，用于测试或维护多份互相隔离的配置。
- `--no-user-config`：完全跳过个人默认值，每份新文档只用出厂值。

交互式 GUI 二进制在两个开关都不传时默认自动探测 OS 目录；GUI 测试二进制则默认禁用，这样一张视觉回归参考图就不会依赖拍摄它的那台机器上恰好存在的 `user_defaults.json`。

<a id="互斥着色显式启用"></a>

## 光路着色

### 互斥着色

见[可直接运行的配置](../examples/colors_exclusive.json)与[设计、限制和接口](gui/colors-design.md)。
互斥对象必须有 `classes` 数组。设置 `raypath_color.assignment` 为 `"exclusive"`，给被引用的散射条目指定不重复的 `population` 正整数，
与晶体编号无关。每类必须有不重复的 `created` 正整数序号，以及 `[0,1]` 内的线性 RGB `color`。
整组颜色写 `population`；自定义规则写非空 `match`，每个引用使用 `population`，不能混入 `layer`/`crystal`。

- `combine` 默认 `"any"`（OR），可选 `"all"`（AND）或 `"dnf"`（OR-of-AND）。DNF 中同一正整数 `term` 的引用相与，各 term 相或；只有 DNF 引用可写且必须写 `term`。
- 引用的 `type` 默认 `"none"`（整组匹配），也可为 `"raypath"`（必须写 `raypath`）或 `"entry_exit"`（可选 `entry`、`exit`、`min_len`、`max_len`，规则同过滤器）；`symmetry` 只可含 `P`、`B`、`D`。
- 先选匹配的自定义规则，再选整组颜色。同级淘汰严格超集，仍平局时后创建者胜。未匹配光线保留自然光谱色，`natural` 默认 `true`，设为 `false` 可隐藏。
- `mode` 默认 `"painter"`，可选 `"additive"`、`"dominant"`；数组顺序是合成叠放次序，与 `created` 无关。
- 类的 `visible` 默认 `true`，`solo` 默认 `false`。存在任意 solo 类时，只显示 solo 类并隐藏自然层；否则显示 visible 类及启用的自然层。这些开关不重新分配光线归属。

互斥模式最多 16 类、16 个去重后的引用条件和 32 个合取项；每个 population 最多 4 组 symmetry，每组最多 8 个不同引用条件。
原始渲染保持不变，着色合成图另存为 `_components` 图。GUI Assign 创建互斥格式并导出 `assignment: "exclusive"`；加载的旧格式可保留至转换。

### 兼容旧格式

省略 `assignment` 时支持裸类数组，或对象 `{"mode":"painter","classes":[...]}`。
类包含 `color`、`match`，可用 `combine: "any"`（默认）或 `"all"`，以及相同的 `visible` / `solo` 显示开关。
每个 match 引用使用从 0 开始的散射 `layer` 和晶体 ID `crystal`；该晶体在所引用层必须恰好出现一次。
引用可带简单过滤器的 `type` 与相应字段及 `symmetry`；缺少 `type` 时匹配整组。局部字段示例：

```json
"raypath_color": [
  {"color":[1,0,0],"match":[{"layer":0,"crystal":1,"type":"raypath","raypath":[3,5]}]}
]
```

旧格式允许重叠计色，没有自然底层，不能使用 population 引用；未知 `mode` 会回落为 `"painter"`，而互斥格式会拒绝未知 mode。

## CLI 浮点原始导出（`--format npy`）

`Lumice render --format npy` 对 `render` 中的每个条目，把 8-bit 图像烘焙之前的**未曝光线性 XYZ
累加器**——曝光标量、背景、注解图层、clamp、sRGB 曲线全都还没施加——写成 float32 的 `.npy`，
外加一个 sidecar `.json`。它是为了和非 Monte-Carlo 的结果做定量比对而存在的：烘焙图把高光压平了，
一条穿过幻日的对数域剖面从它上面判不出对错。这**不是**第二条渲染管线：数组就是 CLI 本来会烘进
`img_XX.jpg` 的那一份累加器快照，经同一个 result frame 读出，所以导出报告的和图像显示的是同一次
测量的两种编码。

导出模式是 CLI 层的事，因此只存在于两处 CLI 侧的位置，不进入任何 `render[]` 条目：**GUI 从不读它**，
其 `.lmc` 文档与「导出 Config JSON」都不带它，设了这个键的 config 在 GUI 下渲染结果完全不变。

### 文件

对 `id` = N 的渲染器，CLI 写 `img_0N.npy` 与 `img_0N.json`（与 8-bit 图相同的编号规则）；该渲染器
不再写 `.jpg`/`.png`。若配置了 `raypath_color`，合成图仍以 `img_0N_components.jpg` 输出——没有浮点版
合成图，它是显示产物而非测量量。

`img_0N.npy` 是 numpy 格式 v1.0，`dtype` 为 float32 小端，`shape (H, W, 3)`，C 序：
`arr[row, col, c]`，row 0 是图像顶行，`c` = X, Y, Z（CIE 1931，与图像烘焙用的同一组三刺激值）。
`numpy.load` 可直接读取；文件由 CLI 自己写出、不依赖任何库，头部就是 numpy 文档里那一行 dict。

`img_0N.json` 记录下面每一种换算所需的全部量：

| 字段 | 含义 |
|------|------|
| `normalization` | `"raw"` 或 `"normalized"`——数组处于下面两种尺度中的哪一种 |
| `renderer_id`, `width`, `height`, `total_pixels` | 对应的 `render[]` 条目及其分辨率（`total_pixels = width × height`） |
| `channels`, `dtype` | `"XYZ"`、`"float32"`——复述一遍，使 sidecar 自描述 |
| `emitted_energy` | 本次运行光源发射的总光谱能量：对所有 batch 求 Σ(每光线发射权重 × 光线数)。离散光谱权重和为 1 时即光线数 |
| `intensity_factor` | 该渲染器的 `intensity_factor`（2^EV）。**只报告，从不施加**——见下 |
| `axis_solid_angle` | 该渲染器光轴上一个像素所张的立体角（球面度） |
| `anchor_l99_sky` | 场景的 relative 模式曝光锚（P99 天空辐亮度，每球面度 Y）；同一次运行所有渲染器相同 |
| `ev_mode` | 该渲染器的 `"absolute"` / `"relative"`——决定烘焙图用的是哪个标量 |
| `sim_ray_num` | 快照时刻已仿真的光线数，与像素来自同一帧 |
| `seed` | `--seed` 的值；随机种子运行时为 `null`（见下文「随机种子（`--seed`）与可复现性」） |
| `lumice_api_version` | 写出该文件的二进制的 `LUMICE_API_VERSION` |

### 像素值是什么

每条到达镜头的光线落到一个像素上，把它的权重——其光谱线的发射权重，经沿途 Fresnel 损耗衰减——
通过**未归一化**的 CIE 1931 配色函数（`src/util/color_data.hpp` 的 `kCmfX/Y/Z`）转成 XYZ 累加到
该像素。没有按球面度归一，没有曝光。`"raw"` 模式写出的就是这个和：

    raw[p] = Σ_{落到 p 的光线} w_ray · CMF(λ_ray)

于是对权重为 1 的单波长光谱，`raw[p][1]`（Y 通道）= `ȳ(λ)` × 落到像素 `p` 的光线出射权重之和；
全帧 `Σ_p raw[p][1] / ȳ(λ)` 是到达镜头的能量（与 `emitted_energy` 相比即得落地比例）。
`"normalized"` 模式施加一个标量：

    normalized[p] = raw[p] · kNormScale · total_pixels / emitted_energy         （kNormScale = 0.08）

这正是渲染器在 `ev_mode: "absolute"`、`intensity_factor = 1` 下施加的曝光标量，所以 `normalized`
就是烘焙图的 sRGB 阶段在 EV 0 下看到的线性输入。默认是 `raw`：它是物理量，另一种拿着 sidecar
乘一次就到。

从 `raw` 推导：

- **每发射光线的能量**：`raw[p] / emitted_energy`——光源发射中落到像素 `p` 的比例，跨不同 `ray_num` 的运行可比。
- **每球面度辐亮度**（光轴上）：`raw[p] / (emitted_energy · axis_solid_angle)`。离轴处一个像素自己的
  立体角是 `axis_solid_angle` 乘以投影的相对照度，sidecar 不带这一项——需要逐像素立体角的消费方
  从 config 里的镜头参数自行计算。

### 与 8-bit 图的关系

对 `ev_mode: "absolute"` 的渲染器，CLI 写出的图像逐像素逐通道为

    srgb8 = floor(255 · OETF(clamp(M · gamut_clip(normalized · intensity_factor) + background)))

即 `normalized` 乘该渲染器的 `intensity_factor`，向等 Y 的 D65 灰做色域裁剪，过 XYZ→线性 sRGB 矩阵并
clamp，加 `background`，clamp，过 sRGB 传递曲线，截断到 8 位——若配置了注解图层与 `visible` 裁剪，
则再叠加它们。常量在 `src/util/color_data.hpp` 的 `kWhitePointD65` / `kXyzToRgb` 与
`src/util/color_space.hpp` 的曲线；循环在 `src/server/render.cpp` 的 `RenderConsumer::PostSnapshot`；
`test/e2e-correctness/test_raw_float_export.py` 把这条重建与 CLI 自己的 PNG 钉在 1 LSB 以内。两条
值得点明的后果：

- **`normalized` 永远用 absolute 模式的标量，与渲染器自己的 `ev_mode` 无关。**默认的 `"relative"`
  下，烘焙图锚到的是 `anchor_l99_sky`
  （`scale = intensity_factor · TargetWhiteToLinear(135) / (axis_solid_angle · anchor_l99_sky)`，
  见 [`ev-pipeline-architecture.md`](rendering/ev-pipeline-architecture.md) §2.8），此时 `normalized` 与图像差
  一个常数增益，这不是错误。把两者当同一尺度之前先读 sidecar 里的 `ev_mode`；想让它们一致，就给
  渲染器设 `"ev_mode": "absolute"`。
- **`intensity_factor` 在两种模式下都不会烘进导出**。它是图像的 EV 旋钮，烘进去会让同一场景不同 EV
  的两次导出读成两次不同的测量；sidecar 报告它，消费方在复现图像时——也只在那时——自行施加。

按自己口径记录逐光路能量的消费方（比如只算一条特定光路，而所配置 filter 的 P/B/D `symmetry`
放行的是它的 6 或 12 个等价路径），通过 `emitted_energy` 与该 filter 把它们对齐到导出上：导出的
`raw` 是 filter 放行的每一条光线的能量，不论它走的是哪个等价路径，落在该路径几何所指向的位置。
各等价路径共用同一份发射预算，所以「一条路径」与「全部等价路径」之间的折算是针对
`emitted_energy` 的记账，不是逐像素的系数。

### 选择模式

```bash
Lumice render -f config.json -o out --format npy                                 # raw（默认）
Lumice render -f config.json -o out --format npy --raw-normalization normalized
```

或者在 config 文件里，作为与 `crystal` / `filter` / `scene` / `render` 并列的顶层键：

```json
"raw_export": { "normalization": "normalized" }
```

两者同时给出时 flag 覆盖 config 键。该键只要出现就会被校验——值不是 `"raw"` / `"normalized"`
在任何 `--format` 下都是错误，不会静默退回默认值；不带 `--format npy` 的 `--raw-normalization`
会被拒绝而不是忽略。

### 文件何时出现

CLI 在运行进行中每秒落盘一次输出，完成后再落盘一次。8-bit 输出（图像格式下的 `img_0N.jpg`/`.png`，
以及任何格式下的 `_components.jpg` 合成图）从第一个 tick 起就写——它们的缓冲区自 commit 起就存在，
只是全黑；`.npy` / `.json` 对只在该渲染器产出数据之后才写，所以长运行早期的某个 tick 可能让目录里
只有合成图而没有 `.npy`。完成后的最后一次写出总会产出全部文件，消费方应读的就是那最后一组。

## 随机种子（`--seed`）与可复现性

`--seed <N>` 由 `render` 与 `analyze` 两个子命令接受（`benchmark` 拒绝），把本次运行的随机种子
固定下来，而不是从时钟取一个。实际使用的值会回显在 `Stats:` 行，并记入 `--format npy` sidecar
的 `seed` 字段（随机取种时为 `null`）。带种子的运行按契约单线程——worker 池被固定为一路——
取数顺序因此确定，同一台机器上同一种子的两次运行追踪的是同一批光线。

在主机侧，显式重置 RNG 或重新设种子会同时重置引擎和分布适配器，丢弃缓存的高斯样本。
因此，即使同一线程之前抽取过高斯样本，普通固定种子的 Render 与分析运行仍可重放。
新实例的种子序列与未重置的连续流保持原有取数顺序；继续渲染仍使用显式派生的续算流，
默认随机种子策略也保持原样。

这个种子精确买到的范围：**位精确重放——同一种子产出逐字节相同的图像——仅在同平台 + 同
C++ 标准库 + 同 ISA level + 同 trace 后端内成立。** `std::mt19937` 核心流由标准完全规定，但包在
外面的分布适配器（`std::normal_distribution`、`std::uniform_real_distribution`）只规定了输出的
*分布律*，没有规定算法，各家标准库对这一自由度的填充各不相同——同一核心流在 libc++、
libstdc++、MSVC 下抽出不同的序列。GPU 后端运行各自独立的设备侧生成器，与 CPU 路线无关；
ISA level 也可能改变 trace 路径上的浮点舍入。跨这些轴的任何一条，同一种子给出的是**统计等价**
的结果——图像在蒙特卡洛噪声范围内一致、收敛到相同的光晕——这正是蒙特卡洛渲染器承诺的语义；
它不承诺跨平台逐位相同的图像。要在事后指认一次运行，保存它的 `Stats:` 行（或 npy sidecar）。

## 相关文档

- [README](../README_zh.md): 用户文档
- [系统架构文档](architecture_zh.md): 系统架构文档
- [配置示例文件](../examples/config_example.json): 配置示例文件
