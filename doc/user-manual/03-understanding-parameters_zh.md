[English version](03-understanding-parameters.md)

# 理解参数

读完 [GUI 快速上手](02-gui-quickstart_zh.md)或 [CLI 快速上手](03-cli-quickstart_zh.md)后，用本章决定改什么、预期看到什么。从[内置配方](04-recipes_zh.md)出发，每次改一个物理参数再 Run。视图与曝光修改可复用当前 GUI 数据。准确的字段语法与默认值见[配置参考](../configuration_zh.md)。

## 1. 晶体形状：片、柱与面距

**Prism** 是六角冰棱柱，**Pyramid** 增加倾斜端面。形状影响哪些面截获光，以及哪些光路能穿过晶体内部。`shape.height` 是无量纲比值 **h/a**，即晶体高度除以底面直径。`0.1` 是薄片，`1` 近似等轴，`2` 是较长的柱。这是连续变化的示例，不是不同材料类型。形状不会自动决定取向。

`face_distance` 给出六个侧面到晶体中心的相对距离。`[1,1,1,1,1,1]` 对应正六边形。改变其中一个距离会改变该侧面与横截面，而不是旋转晶体。先用相等的值；极端数值可能生成无效或退化形状。这些比例不规定晶体的绝对尺寸。在 **Edit Entry → Crystal** 中调 Height 或 Face 3–8 时，观察 3D 预览。见[晶体几何](../configuration_zh.md#crystal晶体配置)。

## 2. 取向：轴角、展宽与预设

`axis.zenith` 表示晶体 c 轴偏离竖直方向的角度（0° 竖直，90° 水平）；`axis.azimuth` 指定该轴的水平方向；`axis.roll` 表示绕 c 轴自身的旋转。固定数值表示单一取向，分布表示一群晶体：高斯 `std` 是标准差，均匀分布的 `std` 则是**整个区间的宽度**，不是半宽。

在 **Edit Entry → Axis** 中，**Random** 表示各向翻滚的晶体（可形成环），**Plate** 表示 c 轴近乎竖直、底面水平（幻日），**Column** 表示 c 轴近乎水平（切弧）。**Parry** 与 **Lowitz** 进一步约束旋转，用于特定弧。预设选择取向参数，形状需另设。个人保存的预设可能不同于出厂值；应查看三个分布，而非只看标签。详见 [GUI Axis 页](../gui/gui-guide_zh.md#axis-tab)与[取向采样](../geometry/crystal-orientation-sampling_zh.md)。


下列三图使用相同的 20° 太阳、D65 光谱和 100° 等距投影，每图 500 万条光线（CPU seed 7）。形状和取向按标签共同变化；这是形态示例，并非绝对亮度比较。可用链接的插图配置复现。

| 随机棱柱，h/a = 1.2 | 水平片晶，h/a = 0.1 | 水平柱晶，h/a = 2 |
| --- | --- | --- |
| ![随机取向：环](../figs/orientation-random.jpg) | ![片晶取向：幻日](../figs/orientation-plate.jpg) | ![柱晶取向：切弧](../figs/orientation-column.jpg) |
| [配置](../figs/configs/orientation-random.json) | [配置](../figs/configs/orientation-plate.json) | [配置](../figs/configs/orientation-column.json) |

## 3. 缺省取向是固定的

手写 JSON 省略 `axis` 时，固定为 **zenith=0, azimuth=0, roll=0**，不会生成随机群体。单独省略的角度也固定为零。这会让预期的环变成斑点或弧。GUI 新文档采用出厂或个人默认值，属于另一条路径。

在 JSON 中需要各向同性群体时，显式将三个角度都设为全周均匀分布（Lumice 对此特殊情况在球面上均匀采样）：

```json
{"axis": {
  "zenith": {"type": "uniform", "mean": 0, "std": 360},
  "azimuth": {"type": "uniform", "mean": 0, "std": 360},
  "roll": {"type": "uniform", "mean": 0, "std": 360}
}}
```

这是晶体字段片段，不是完整场景。[配方 1](04-recipes_zh.md#配方-1--22-晕经典)链接了完整随机取向示例。

## 4. 太阳位置与相机朝向

太阳 `altitude` 是高于地平线的角度，`azimuth` 是绕地平线的方位角。`diameter` 是角直径：`0` 为点光源，`0.5` 近似太阳圆盘，会软化细小边缘。太阳高度改变晕的几何，定向晶体尤其明显。

相机 `view.elevation` / `view.azimuth` 决定看向哪里，不会移动太阳。要居中太阳，让视图仰角和方位角与太阳一致。22° 晕的距离是**相对太阳**测量的，只有太阳位于画面中心时才也是相对画面中心。方向约定见[坐标约定](../geometry/coordinate-convention_zh.md)。

## 5. 光谱与 weight

用 `spectrum: "D65"` 选择日光照明体。自定义离散光谱是由 `wavelength`（纳米）和 `weight`（相对光谱能量）组成的数组。提高某波段的 weight 会增加能量贡献，不会增加该波段的采样光线数。单波长适合研究几何，却不能显示自然的色散彩虹。

晶体卡片的 **Weight** 是另一回事：导出为条目的 `proportion`，在 Lumice 等表面积约定下表示该散射层内的相对晶体数量份额。它既不是光谱权重，也不保证等于图像亮度百分比。定向晶体截获的光量会不同。见[光谱与场景字段](../configuration_zh.md#scene场景配置)。

## 6. 散射阶次、prob 与 max_hits

`scene.scattering[]` 每个元素代表接着遇到另一颗晶体；该层 `entries` 混合本次遇到的晶体群体。当前层 `prob` 是散射**之后**继续进入下一层的概率：`[0]` 为单次散射，`[1,0]` 选择两次相遇，`[0.5,0]` 混合一次和两次后离开的光线。末层 `prob` 设为 0。**+ Layer** 增加相遇次数；**+ Crystal** 在一次相遇中增加群体。

`max_hits` 限制**每颗晶体内部**的面交互次数，包含入射面，到下一颗晶体时重置；它不设定遇到几颗晶体。更多层和内部路径可能增加成本，也让微弱结构更难采样。[配方 3](04-recipes_zh.md#配方-3--多次散射产生的-44-幻日)隔离了高效的双层示例。**Lamp 目前只使用第一层，忽略续散射概率**；见 [GUI Scene 限制](../gui/gui-guide_zh.md#scene场景)。

## 7. 光线数与噪声

`scene.ray_num` 是**跨波长的总预算**，不是每个波段的预算。`--rays 50K` 适合快速检查，`--rays 5M` 可作下一步。更多光线减少随机斑点，但不能修复错误取向、排除了目标的过滤器或画外的结构。按蒙特卡洛的粗略规律，样本增至四倍，噪声约减半；罕见光路仍可能需要更多采样。

GUI 的 **Rays(M)** 以百万计，**Continue** 在已有数据上追加一份预算，**Run** 从头开始。无限光线需按 **Stop**。更高输出分辨率会把同样的样本分散到更多像素。先小图确认几何，再提高预算。

## 8. 从 11 种镜头投影中选择

投影把天空方向映射到像素，改变图上形状，不改变仿真的晕。普通镜头的 FOV 是图像**短边**的完整视场角，不是对角线。读角度结构可先用等距鱼眼，与普通照片对比可用 linear。

| `lens.type` | 适用情况 |
| --- | --- |
| `linear` | 直线摄影投影，直线保持直线，宽视场边缘会拉伸。 |
| `fisheye_equidistant` | 半径正比于到光轴的角距，便于读角度。 |
| `fisheye_equal_area` | 相等天空立体角占相等图像面积，适合广域总览。 |
| `fisheye_stereographic` | 保持局部角度，适合比较弧的交点，边缘拉伸明显。 |
| `fisheye_orthographic` | 紧凑半球圆盘，最多 180°，边缘压缩强。 |
| `dual_fisheye_equidistant` | 两个等距圆盘，供全天总览。 |
| `dual_fisheye_equal_area` | 两个等面积圆盘，供全天总览。 |
| `dual_fisheye_stereographic` | 两个立体投影圆盘，供全天总览。 |
| `dual_fisheye_orthographic` | 两个正交半球圆盘，覆盖全天。 |
| `rectangular` | 全天经纬度图，适合全景，极点附近畸变较大。 |
| `globe` | 将天空映到球体，适合观察空间关系，并用 Back fade 查看远侧。 |

双鱼眼与 rectangular 始终覆盖全天，忽略 FOV。Globe 有自己的相机控制。正交圆盘边缘会挤压结构；像素距离通常不等于角距，应使用角度辅助线。FOV 上限与各镜头控件见[镜头参考](../configuration_zh.md#lens镜头配置)。


用五种镜头比较相同柱晶场景，均为 100° FOV、600×600。这些是 [lens-comparison.json](../figs/configs/lens-comparison.json) 和 [lens-orthographic.json](../figs/configs/lens-orthographic.json) 的 CLI 直接输出，500 万条光线，CPU seed 7。光学结构相同，但像素位置和曲率随投影变化。

| 线性 | 等距 | 等面积 |
| --- | --- | --- |
| ![线性投影](../figs/lens-linear.jpg) | ![等距投影](../figs/lens-equidistant.jpg) | ![等面积投影](../figs/lens-equal-area.jpg) |

| 立体 | 正交 |
| --- | --- |
| ![立体投影](../figs/lens-stereographic.jpg) | ![正交投影](../figs/lens-orthographic.jpg) |

## 9. 可见性与半球

`visible: "upper"` 保留观察者地平线以上方向，`"lower"` 保留下方，`"full"` 两者都保留。因此黑带可能是可见性遮罩，而不是缺少光线。**Front** 是独立的相机朝向筛选；观察者地平线与相机前方是不同的切分。全天 GUI 镜头会禁用部分普通视图和可见性控件，见 [View 参考](../gui/gui-guide_zh.md#view视图)。

寻找结构时先用 Full，再选择半球与构图。天空底色是显示背景，不是额外的散射光。

## 10. 曝光：EV 与 ev_mode

曝光在追踪后改变显示亮度。**EV +1 将晕光强度加倍**，EV −1 减半；JSON `intensity_factor` 为 `2^EV`（EV 0 → 1）。提高 EV 能显出微弱结构，也可能让颜色饱和、放大噪声，不能生成采样光路从未送达的光。

`ev_mode: "relative"` 根据场景天空亮度测光以方便预览；改变视图不会重新测光。`"absolute"` 以光源发射能量归一化，适合受控比较。比较物理亮度时，应保持镜头/FOV/分辨率与曝光设置一致。先用 relative，需要时再有意选择 absolute。准确语义见[渲染字段](../configuration_zh.md#render渲染配置)。

## 11. 过滤器与面号记法

过滤器保留或排除指定光路。只在顶层 `filter` 定义它不会生效，还需散射条目引用其 `id`。先不加过滤器，需要时再隔离机制。过滤会减少通过的光路，使图像更暗、更嘈杂。

六角棱柱的两个底面为 **1、2**，六个侧面为 **3–8**。`3-5` 依次列出面交互：从侧面 3 入射、从侧面 5 出射，对应 60° 棱镜折射。它不是面号范围。更长序列含中间交互，可能涉及反射。`(3-5) -> (3-5)` 表示先后两颗晶体各走该路径。带 `symmetry: "PBD"` 的 raypath 过滤器还接受指定对称等价路径，不只一个绝对面号对。对称标志、包含/排除规则和锥体编号见[过滤器参考](../configuration_zh.md#filter过滤器配置)。

## 12. 为何是 22° 与 46°？棱镜角与最小偏向

两块合适的侧面构成 **60° 光学棱镜**。可见光在冰中折射，最小偏向约为 22°；其他入射角通常偏得更多，光线在最小值附近聚集，形成清晰内缘。随机取向把这条边缘铺成绕太阳的环，水平片晶则将其集中成幻日。

底面与侧面构成 **90° 光学棱镜**，最小偏向约为 46°。空气中简单棱镜的对称路径结果为 `δ_min = 2 asin(n sin(A/2)) − A`，A 为棱镜角，n 为随波长变化的冰折射率。色散使红边的偏向小于蓝边。这些是近似角度结构，不是精确像素半径，也不是所有取向都保证出现。水平片晶连续两次 60° 折射可形成 **44° 幻日**，与 90° 棱镜形成的 46° 晕机制不同。

## 13. 路灯几何

太阳光近似平行；近处路灯照向不同位置晶体的入射方向不同。因此路灯晕取决于**灯—晶体—眼睛三角形**，不能只把太阳的角距环搬到灯上。

路灯 `distance` 是眼到灯的**斜距，单位米**，`altitude` 是高于眼睛地平线的角度，`radius` 是发光体的物理半径。`range` 限制晶体到眼睛的距离（0 为无限）；`z_min` / `z_max` 相对眼睛限制晶体高度。GUI Lamp Scene 使用离地高度，导出 JSON 时转换。消光作用于灯—晶体—眼睛总路径：JSON 用 /m，GUI 用 /km（0.001 /m = 1 /km）。光束改变受照几何，本身不是距离上限。

打开[配方 4](04-recipes_zh.md#配方-4--路灯光晕)，先用 Omni，再观察 **Lamp Scene (3D)...**。22° 辅助圆在此只作测量参考。见[有限距离路灯字段](../configuration_zh.md#有限距离灯光type-lamp)。

## 下一步

[配方](04-recipes_zh.md) · [FAQ](05-faq_zh.md) · [GUI 指南](../gui/gui-guide_zh.md)
