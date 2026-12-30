[English version](04-recipes.md)

# 配方 — 复现经典光晕

本章给出 4 个可直接运行的配方，复现太阳与路灯照明下的光晕。每个配方包含：

- 现象简述与输出特征；
- 可运行的 JSON 配置（下方内联或链接到随仓库提供的示例，直接给 `Lumice -f <file>` 用）；
- 预期耗时与视觉效果；
- 想调整参数时该去 schema 哪里查。

> 配方按"最小可跑"设计：`ray_num` 偏小，方便快速看到效果。要拿到干净低噪点的图，把 `ray_num` 升到 `5e7` 或更高即可。

## 配方 1 — 22° 光晕（最经典）

最常见的光晕：太阳周围内缘约在 22° 的明亮圆环，由光线穿过随机取向的六棱柱晶体的 60° 棱面折射而成。

**预期输出**：以太阳为中心的连续圆环，内边缘最亮，向外渐暗。下方为 50M 光线下的参考渲染：

![22° 光晕参考渲染](../figs/sim05E_50M.jpg)

**配置**（将下方 JSON 保存为 `22-halo.json`）：

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 1.2 },
      "axis": {
        "azimuth": { "type": "uniform", "mean": 0, "std": 360 },
        "zenith":  { "type": "uniform", "mean": 0, "std": 360 },
        "roll":    { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 20.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 1000000, "max_hits": 7,
    "scattering": [
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 60 },
      "resolution": [800, 800],
      "view": { "elevation": 20, "azimuth": 0 }
    }
  ]
}
```

三个朝向角各自配 `uniform`（`mean=0, std=360`）让晶体取向在球面上各向同性。`src/core/random.cpp` 的 `AxisDistribution::IsFullSphereUniform` 识别该情形，`src/core/shared/lat_path_selection.hpp` 的 `lat_path::SelectLatPath` 再选择三后端共用的全球面路径。如果省略 `axis` 块，晶体会默认为单一固定取向，输出只会是弧线或亮斑，无法形成完整的 22° 圆环。单条 `scattering` 配 `prob: 0.0` 表示每条出射光线直接射出（单次散射 recipe）；多次散射写法见配方 3。

跑（输出目录不存在时自动创建）：

```bash
./build/cmake_install/static/Lumice -f 22-halo.json -o /tmp/out
```

棱柱字段语义见 [`../configuration_zh.md`](../configuration_zh.md) §`crystal`。

---

## 配方 2 — 幻日（Sun dogs / parhelia）

太阳左右两侧约 22° 的明亮光斑，由 c 轴垂直（基底面水平）取向的六角片晶折射形成。日出日落时太阳低角度时常见。

**预期输出**：在太阳高度上、左右两侧 ~22° 方位的两团亮斑。`scene.light_source.altitude=10` 是教科书构图。

**配置**（将下方 JSON 保存为 `sun-dogs.json`）：

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 0.3 },
      "axis": {
        "zenith": { "type": "gauss", "mean": 0,   "std": 1.0 },
        "roll":   { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 10.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 1000000, "max_hits": 7,
    "scattering": [
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 60 },
      "resolution": [800, 800],
      "view": { "elevation": 10, "azimuth": 0 }
    }
  ]
}
```

要点：

- `height: 0.3` 让晶体成为扁平片状（低长径比）。
- `axis.zenith ~ Gauss(0, 1°)` 把 c 轴近似垂直（片状取向），加点小抖动模拟现实。
- `roll` 使用均匀分布，`mean: 0`、全宽 `std: 360` 度（−180° 到 +180°），让晶体绕竖直轴自由旋转。

完整分布语法（`gauss`、`uniform`、`laplacian`、`zigzag`）见 [`../crystal-orientation-sampling_zh.md`](../geometry/crystal-orientation-sampling_zh.md)。

---

## 配方 3 — 多重散射 44° parhelia

GUI 也能用 **+ Layer** 搭出同一场景；下方 JSON 是便于复现的 CLI 形式。

光线被两次平行片晶散射后，会在 ~44°（两倍棱镜偏折角）出现一圈较暗的环。复现需要**两层 scattering**，每层可在 GUI 或 JSON 中独立配置。

**预期输出**：除了 22° 主环（单次散射）外，外侧出现一圈暗 44° 环。参考渲染：

![44° parhelia 参考](../figs/44-degree%20parhelia.jpg)
![GUI 中预览的多层片晶散射](../figs/gui_plate_multi_scatter.jpg)

**配置**（将下方 JSON 保存为 `44-parhelia.json`）：

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": { "height": 0.3 },
      "axis": {
        "zenith": { "type": "gauss", "mean": 0,   "std": 1.0 },
        "roll":   { "type": "uniform", "mean": 0, "std": 360 }
      }
    }
  ],
  "filter": [{ "id": 1, "type": "none", "symmetry": "P" }],
  "scene": {
    "light_source": {
      "type": "sun", "altitude": 20.0,
      "spectrum": [
        {"wavelength": 420, "weight": 1.0},
        {"wavelength": 550, "weight": 1.0},
        {"wavelength": 660, "weight": 1.0}
      ]
    },
    "ray_num": 5000000, "max_hits": 12,
    "scattering": [
      { "prob": 0.5, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] },
      { "prob": 0.0, "entries": [{ "crystal": 1, "proportion": 1.0, "filter": 1 }] }
    ]
  },
  "render": [
    {
      "id": 1, "lens": { "type": "fisheye_equidistant", "fov": 90 },
      "resolution": [900, 900],
      "view": { "elevation": 20, "azimuth": 0 }
    }
  ]
}
```

要点：

- **两个 scattering 条目** 表达"每条光线先打一片，部分光线继续打第二片"。`scattering[i].prob` 是从层 `i` 的出射光线*继续*进入层 `i+1` 的概率（最后一条 entry 的 `prob` 决定该光线是否最终射出，因此设为 `0.0`）。`[0.5, 0.0]` 表示一半光线单次散射后射出（贡献 22° 主环），一半继续二次散射（贡献 44° 暗环）——详见 [`../configuration_zh.md`](../configuration_zh.md) §`scattering`。
- `max_hits: 12` 限制光线在**每个单独晶体内**与面的作用次数（含入口面），到下一晶体重新计数；散射阶次由层及其 `prob` 决定，不由 `max_hits` 决定。
- 44° 环本身较暗，`ray_num=5e6` 已能看到轮廓；想拿干净图请升到 `5e7`。

---

## 配方 4 — 路灯光晕

有限距离的路灯照亮近水平片晶。与太阳配方不同，这里使用 `scene.light_source.type: "lamp"`。

**预期输出**：随仓库提供的 50 万光线预览呈现一条中央明亮竖带、两条向上张开的曲线，以及一条带噪点的水平光带。画面噪点明显，并不是干净的 22° 圆环；未经过滤的直通光可能压过晕形。

**配置**：直接使用仓库维护的 [`examples/street_lamp_halo.json`](../../examples/street_lamp_halo.json)，此处不再复制一份。各字段含义如下：

- `crystal[0]`：`id: 1` 标识这个 `prism`；`shape.height: 0.1` 使其成为薄片。
- `axis.zenith` 的 `gauss`、均值 0°、标准差 1° 让 c 轴近似竖直；`azimuth` 与 `roll` 均为 `uniform`，均值 0°、宽度（`std`）360°。
- `filter: []` 且散射条目未指定 `filter`，表示未过滤预览。唯一的 `scattering` 条目选用晶体 1，相对权重 `proportion: 100`；`prob: 0` 会保存，但 Lamp 忽略续传概率，只追踪首层。
- `light_source.type: "lamp"`、`altitude: 12`、`azimuth: 0`：灯在观察者地平线上方 12°、方位角 0°。
- `distance: 20` 是眼睛到灯的斜距，单位米，不是水平距；`radius: 0.15` 是发光球半径，单位米，不是角直径。
- `range: 0` 不限制晶体到眼睛的距离；`z_min: -1.6` 把晶层下界设在眼睛下方 1.6 m，省略 `z_max` 表示高度无上界。
- `extinction: 0.001` 即 **0.001 /m = 1 /km**，与新 GUI Lamp 场景一致。它对灯—晶体—眼睛的总光程逐渐衰减：20 m 时透射率约 98%，1 km 时约 37%。省略 `beam` 表示全向发光；`spectrum: "D65"` 选用该标准光源。
- `ray_num: 500000` 是光线总预算；`max_hits: 8` 限制每条光线与面的作用次数；`ray_allocation: "adaptive"` 按方差在晶体间分配采样。
- `render[0].id: 1` 标识输出；`lens.type: "linear"`、`fov: 90` 使用直线投影，`resolution: [1024, 768]` 图像的短边覆盖 90°。
- `view` 指向仰角 12°、方位角 0°、roll 0°；`visible: "full"` 包含上下两个半球；`background: [0, 0, 0]` 为黑色。
- `intensity_factor: 1` 保持曝光倍率为 1；`ev_mode: "relative"` 使用相对曝光归一化。

在仓库根目录运行（输出目录不存在时自动创建）：

```bash
./build/cmake_install/static/Lumice -f examples/street_lamp_halo.json -o /tmp/lamp-halo
```

图像写到 `/tmp/lamp-halo/img_01.jpg`。GUI 中 **Open** 同一个 JSON 后按 **Run**；新场景可用 **Light Source → Lamp** 选择灯光。**Lamp Scene (3D)...** 编辑灯、眼睛、光束和晶层几何。GUI 高度相对地面，JSON 高度相对眼睛。

温和消光会抑制很长的光程，不增加硬性的距离截断，但会改变物理亮度：在 500,000 光线、种子 7、19、43 的成对 CPU 渲染中，按发射能量归一的线性 XYZ 比较显示，相对零消光，图像总 Y 降低约 5–8%。预览仍有噪声；这不保证晕完全不变，也不保证任意场景都干净。请按实际大气选择消光。

若将 Range 和 Extinction 都改为 0 且高度有一侧开放，可能纳入稀疏而明亮的远处贡献，两处编辑器都会给出提示。在 **Lamp Scene** 可选择有限 **Range**（如 100 m）、符合实际的 **Extinction** 或合适的晶层/光束几何。严格向下锥束配下界（或向上锥束配上界）已能限定照明；光束本身不是距离限制，平板晶层也仍在水平方向开放。这些选择会改变物理场景。更多光线可以降低采样噪声，但不会替你选择介质。加载已有的零消光配置会保留原值，仍可运行。

**先试什么**：给散射条目加一个 3–5 光路过滤器，隔离折射光（接受的光线会更少）。修改灯的仰角或距离，有限模拟结束后再次 Run；在主窗 Light Source 或 Lamp Scene 中选 **Position → Eye** 即可编辑这两个量。若窄向下光束让图像变黑，先用 Omni。22° 叠加圈只是测量参考，不保证路灯晕就在该位置。

字段详解：[有限距离灯光](../configuration_zh.md#有限距离灯光type-lamp)、[光路过滤器](../configuration_zh.md#filter过滤器配置)、[GUI Scene 与当前限制](../gui/gui-guide_zh.md#scene场景)；另见 [FAQ](05-faq_zh.md#3-gui-与-json-能力差异) 的灯光行。

## 接下来怎么玩

- 任意调整配方再用 CLI 跑一次 → [`03-cli-quickstart_zh.md`](03-cli-quickstart_zh.md)。
- 理解性能权衡（`ray_num × 波长数`）→ [`05-faq_zh.md`](05-faq_zh.md)。
- 完整字段表 → [`../configuration_zh.md`](../configuration_zh.md)。
- `altitude` / `zenith` / `azimuth` 的坐标约定 → [`../coordinate-convention_zh.md`](../geometry/coordinate-convention_zh.md)。
