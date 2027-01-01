[English version](04-recipes.md)

# 配方 — 复现经典光晕

使用[发布包](01-install_zh.md)内置的 `examples/`。命令在解压目录执行；Windows PowerShell 将 `./Lumice` 换为 `.\Lumice.exe`。先用较小 `--rays` 预算检查场景，再增加采样使图像平滑。耗时取决于场景、后端与机器；带噪预览不能代表最终质量。一次改多个控件前先读[理解参数](03-understanding-parameters_zh.md)。

## 配方 1 — 22° 晕（经典）

打开 [`examples/22-halo.json`](../../examples/22-halo.json)。随机取向的六角棱柱通过 60° 棱镜路径折射光，将最小偏向边缘铺成绕太阳的环。

```sh
./Lumice -f examples/22-halo.json --rays 1M -o halo-22 --backend cpu
```

寻找距太阳约 22°、内缘清晰、内侧偏红外侧偏蓝的连续环。文件显式随机化三个轴角；省略 `axis` 会固定晶体并改变图样。单层 `prob: 0` 让光在遇到一颗晶体后离开。

![22° 晕：examples/22-halo.json，100 万条光线，CPU seed 7](../figs/recipe-22-halo.jpg)

形状与取向见[概念章](03-understanding-parameters_zh.md)。

## 配方 2 — 幻日（parhelia）

打开 [`examples/sun-dogs.json`](../../examples/sun-dogs.json)。薄片（`height: 0.1`）的 c 轴近乎竖直（`zenith` 高斯分布，均值 0°、标准差 0.3°），方位角与 roll 自由。低太阳位于高度 5°。

```sh
./Lumice -f examples/sun-dogs.json --rays 1M -o sun-dogs --backend cpu
```

寻找太阳两侧的亮斑，在这个低太阳场景中约与太阳等高、相距 22°。它们是由取向集中的**幻日**。提高太阳再 Run 可观察位置变化；增大倾斜展宽会软化结构。形状与取向是分开的设置。

![幻日：examples/sun-dogs.json，100 万条光线，CPU seed 7](../figs/recipe-sun-dogs.jpg)

## 配方 3 — 多次散射产生的 44° 幻日

使用已验证的 [`examples/44-parhelia.json`](../../examples/44-parhelia.json)。Lumice 的有序散射层直接采样连续晶体相遇，每次相遇都可绑定光路过滤器；这让通过的输出高效集中在微弱双次折射机制上，减少无关反射路径的混杂。

水平片晶**单次散射产生 22° 幻日**；连续两次 `3-5` 折射可产生 **44° 幻日**。它们是低太阳两侧的斑点，不是圆环，也不同于 90° 棱镜的 46° 最小偏向结构。

```sh
./Lumice -f examples/44-parhelia.json --rays 5M -o parhelia-44 --backend cpu
```

寻找太阳左右各约 44° 的较弱结构。内置配置使用两层相同的水平片晶、5° 太阳、D65 光、140° 等距鱼眼，以及**两层均绑定的 `3-5` 过滤器**，对称性为 `PBD`。它有意选择双次散射：第一层 `prob: 1`，末层 `prob: 0`。同次运行不保证出现明亮的单次散射亮斑对。

受控的**单次散射对照**：复制文件，删除第二个 `scattering` 条目，将剩余层 `prob` 改为 0。保持过滤器与渲染设置不变再 Run，主要折射亮斑对会回到约 22°。若想混合一阶与二阶输出，恢复两层并使用 `[0.5,0]`；相对亮度由追踪与透射决定，不直接等于续散射百分比。

下面展示完整内置配置，便于阅读和直接运行；维护源是上面的示例链接：

```json
{
  "crystal": [
    {
      "id": 1,
      "type": "prism",
      "shape": {
        "height": 0.1
      },
      "axis": {
        "zenith": {
          "type": "gauss",
          "mean": 0,
          "std": 0.3
        },
        "azimuth": {
          "type": "uniform",
          "mean": 0,
          "std": 360
        },
        "roll": {
          "type": "uniform",
          "mean": 0,
          "std": 360
        }
      }
    }
  ],
  "filter": [
    {
      "id": 1,
      "type": "raypath",
      "raypath": [
        3,
        5
      ],
      "symmetry": "PBD"
    }
  ],
  "scene": {
    "light_source": {
      "type": "sun",
      "altitude": 5,
      "azimuth": 0,
      "diameter": 0.5,
      "spectrum": "D65"
    },
    "ray_num": 5000000,
    "max_hits": 8,
    "scattering": [
      {
        "prob": 1,
        "entries": [
          {
            "crystal": 1,
            "proportion": 1,
            "filter": 1
          }
        ]
      },
      {
        "prob": 0,
        "entries": [
          {
            "crystal": 1,
            "proportion": 1,
            "filter": 1
          }
        ]
      }
    ]
  },
  "render": [
    {
      "id": 1,
      "lens": {
        "type": "fisheye_equidistant",
        "fov": 140
      },
      "resolution": [
        1000,
        700
      ],
      "view": {
        "elevation": 5,
        "azimuth": 0
      },
      "visible": "full",
      "background": [
        0,
        0,
        0
      ],
      "ev_mode": "relative"
    }
  ]
}
```

- `prob` 控制继续遇到另一颗晶体，不控制单晶体内部反射。
- `max_hits: 8` 限制每颗晶体的面交互，到下一颗重置；不必仅因增加第二层就提高它。
- 每层引用过滤器 1，接受 `3-5` 这一 60° 棱镜路径及其对称等价路径。`(3-5) -> (3-5)` 表示两晶体序列。这是机制隔离；过滤后的图不代表未过滤大气场景的亮度。
- GUI 中用 **+ Layer**，两层选相同片晶群体和过滤器，Prob. 依次设为 1、0。增加光线可平滑微弱亮斑；视场需足够宽以容纳它们。

![44° 幻日：examples/44-parhelia.json，500 万条光线，CPU seed 7](../figs/recipe-44-parhelia.jpg)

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

在发布包解压目录运行（输出目录不存在时自动创建）：

```bash
./Lumice -f examples/street_lamp_halo.json --rays 500K -o lamp-halo --backend cpu
```

图像写到 `lamp-halo/img_01.jpg`。GUI 中 **Open** 同一个 JSON 后按 **Run**；新场景可用 **Light Source → Lamp** 选择灯光。**Lamp Scene (3D)...** 编辑灯、眼睛、光束和晶层几何。GUI 高度相对地面，JSON 高度相对眼睛。

温和消光会抑制很长的光程，不增加硬性的距离截断，但会改变物理亮度：在 500,000 光线、种子 7、19、43 的成对 CPU 渲染中，按发射能量归一的线性 XYZ 比较显示，相对零消光，图像总 Y 降低约 5–8%。预览仍有噪声；这不保证晕完全不变，也不保证任意场景都干净。请按实际大气选择消光。

若将 Range 和 Extinction 都改为 0 且高度有一侧开放，可能纳入稀疏而明亮的远处贡献，两处编辑器都会给出提示。在 **Lamp Scene** 可选择有限 **Range**（如 100 m）、符合实际的 **Extinction** 或合适的晶层/光束几何。严格向下锥束配下界（或向上锥束配上界）已能限定照明；光束本身不是距离限制，平板晶层也仍在水平方向开放。这些选择会改变物理场景。更多光线可以降低采样噪声，但不会替你选择介质。加载已有的零消光配置会保留原值，仍可运行。

**先试什么**：给散射条目加一个 3–5 光路过滤器，隔离折射光（接受的光线会更少）。修改灯的仰角或距离，有限模拟结束后再次 Run；在主窗 Light Source 或 Lamp Scene 中选 **Position → Eye** 即可编辑这两个量。若窄向下光束让图像变黑，先用 Omni。22° 叠加圈只是测量参考，不保证路灯晕就在该位置。

字段详解：[有限距离灯光](../configuration_zh.md#有限距离灯光type-lamp)、[光路过滤器](../configuration_zh.md#filter过滤器配置)、[GUI Scene 与当前限制](../gui/gui-guide_zh.md#scene场景)；另见 [FAQ](05-faq_zh.md#3-gui-与-json-能力差异) 的灯光行。

![路灯冰晕：examples/street_lamp_halo.json，50 万条光线，CPU seed 7](../figs/recipe-street-lamp.jpg)

## 接下来怎么玩

- 任意调整配方再用 CLI 跑一次 → [`03-cli-quickstart_zh.md`](03-cli-quickstart_zh.md)。
- 理解性能权衡（`ray_num × 波长数`）→ [`05-faq_zh.md`](05-faq_zh.md)。
- 完整字段表 → [`../configuration_zh.md`](../configuration_zh.md)。
- `altitude` / `zenith` / `azimuth` 的坐标约定 → [`../coordinate-convention_zh.md`](../geometry/coordinate-convention_zh.md)。
