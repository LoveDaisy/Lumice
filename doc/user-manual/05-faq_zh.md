[English version](05-faq.md)

# FAQ、默认值与已知限制

一些"新手常被绊住的点"汇总。扫一眼标题，挑你关心的看。

## 1. 配置默认值速查

完整字段、必填条件与默认值以[配置参考](../configuration_zh.md)为唯一权威。下面是可保存运行的 Sun 配置骨架；四个顶层区段 `crystal`、`filter`、`scene`、`render` 都必须存在，即使没有过滤器也要写 `"filter": []`。

```json
{
  "crystal": [{ "id": 1, "type": "prism", "shape": { "height": 1.2 } }],
  "filter": [],
  "scene": {
    "ray_num": 1000000,
    "max_hits": 7,
    "light_source": { "type": "sun", "altitude": 20, "spectrum": "D65" },
    "scattering": [{ "prob": 0, "entries": [{ "crystal": 1 }] }]
  },
  "render": [{ "id": 1, "resolution": [800, 800] }]
}
```

此骨架省略 `axis`，晶体固定在 `zenith=0, azimuth=0, roll=0`，不会随机转动。`max_hits` 是每个晶体内的面作用次数上限（1–64）。Lamp 的必填几何与介质字段不同，详见[有限距离灯光](../configuration_zh.md#有限距离灯光type-lamp)。

手写 JSON 与 GUI 出厂默认值有两处常见差异（个人保存的默认值还可能覆盖 GUI 出厂值）：

| 字段 | JSON 省略时 | GUI 新文档的出厂值 |
|------|------------|------------------|
| `scene.ray_allocation` | `"proportional"` | `"adaptive"` |
| `scene.light_source.diameter`（Sun） | `0`（点光源） | `0.5`（度） |

## 2. `ray_num` × 波长语义 — "光线数"到底是什么意思？

**简短回答**：`ray_num` 是**所有波长加起来的总光线数**——离散 spectrum 还是标准光源都一样，不是每个波长各自的数。（这是一次迁移后的语义：早先它的语义是「每个离散波长各自的光线数」，9 段 spectrum 会把实际光线总数悄悄乘 9；迁移说明与历史见 [`../configuration_zh.md`](../configuration_zh.md)。）

**为什么重要**：因为 `ray_num` 是总数，给离散 spectrum 加波段**不会**让同一个 `ray_num` 跑得更慢——同一个总数被摊到更多波段上。真正会变的是每段的噪点：波段越多，摊到每段的光线越少，所以同一个 `ray_num` 下 9 段 spectrum 会比单波段更"糙"，即便两者墙钟耗时差不多。加波段时想保住每段的采样量，就要相应调高 `ray_num`。

**源代码事实**（`src/server/ray_num_semantics.hpp`——这个换元唯一发生的地方，被 `src/server/server.cpp` 的 `ServerImpl::GenerateScene` 调用，早于任何 batch 到达 simulator）：

```cpp
// Per-wavelength ray budget from the total-across-wavelengths ray_num.
// n_wl <= 1 (illuminant / single wavelength) is the identity. For discrete spectra the
// per-wavelength count is ceil(total / n_wl) so at least `total` rays are traced overall.
inline std::size_t PerWavelengthRayNum(std::size_t total, std::size_t n_wl) {
  if (n_wl <= 1)
    return total;
  return (total + n_wl - 1) / n_wl;  // ceil
}
```

两种 spectrum 模式开销曲线相同——`ray_num` 都是总数：

- **离散波长**（`spectrum: [{wavelength, weight}, ...]`）：开销 ≈ `ray_num`（向上取整除法把总数均匀摊到 N 段；实际模拟总数是 `⌈ray_num/N⌉ × N ≥ ray_num`，有一点点向上溢出）。内置示例 `examples/config_example.json` 的 `ray_num` 是 `4.5e8`（`450000000`），覆盖其 9 段 spectrum——折合每段约 5×10⁷ 条。
- **标准光源**（`spectrum: "D65"`、`"D50"` 等）：开销 ≈ `ray_num`。每个物理 batch 在 `[380, 780)` nm 内均匀抽取波长，再用 SPD 作为光线的能量权重（`n_wl = 1`，上面的除法是恒等变换）。

**实操建议**：

- 首跑？`ray_num=1e6` + 单波长（`[{"wavelength": 550, "weight": 1.0}]`），几秒出图。
- 想要完整离散 spectrum 下的低噪最终图？`ray_num=4.5e8` 以上（内置示例的值，其 9 段 spectrum 下折合每段约 5×10⁷）是常见配方。
- 想 GUI 内连续累积预览？`ray_num: "infinite"`，看够了手动停。

## 3. GUI 与 JSON 能力差异

GUI 包了同一个引擎，但**并非** JSON config 的完全超集 — 一些能力只在 JSON 里有，一些状态只在 GUI 里有但**不会**被持久化。

| 能力 | GUI | JSON / CLI | 说明 |
|------|-----|------------|------|
| 多 `render` 条目 | ❌（只一个预览）| ✅ | JSON 最多可声明 **4** 个 `render: [...]` 条目；CLI 每个 entry 出一张图 |
| 多层 scattering（≥ 2 个 entry） | ✅ | ✅ | GUI 的 `+ Layer` 编辑与 JSON `scene.scattering` 相同的有序层模型。 |
| 有限距离灯光 | ✅（Light Source → Lamp；Lamp Scene (3D) 工具） | ✅（`scene.light_source.type: "lamp"`） | **当前限制：**只追踪首散射层，忽略续传概率。GUI 禁用新增/删除层及全部 Prob. 控件；后续层可见但只读。层、链接和概率仍会保存，供切回 Sun 使用。参与层的取向方位角须连续，灯接近头顶/脚下时天顶角与 roll 也须连续。参与层不支持方向过滤器；GUI 导入还会拒绝编辑器无法表示的过滤器。Lamp 支持 Analyze 光路发现和只读 **Lamp Outline**（自 v5.2.3 起）；**Path Inspector**、Fiber、Profile、Blur、u-Sphere 和 Path Density 仍仅支持 Sun。Lamp Outline 是几何参考，不是亮度图。窄向下光束可能排除片晶折射路径（先试 Omni）；等高点灯存在已知采样退化，黑图不一定意味着物理零光。未过滤的直通光可能压过晕形或漏入画面（用光路过滤器隔离）。详见 [GUI Scene](../gui/gui-guide_zh.md#scene场景) 与[灯光配置](../configuration_zh.md#有限距离灯光type-lamp)。 |
| 镜头投影切换 | ✅（右侧面板 → View → Lens Type）| ✅（`render[].lens.type`） | GUI 实时重投影；JSON 一次设定每个 render 的镜头 |
| Overlay 网格 / 圈 / 参考点 | ✅（实时） | ✅（`render[].grid`） | 两边都能画辅助线。GUI 把叠加层开关、颜色和圆的角度列表存进 `.lmc`；网格间距随 FOV 自动调整。**Save ▶ Config JSON...** 导出 `render[].grid`，CLI 可据此绘制（自 v4.18 起）。GUI 打开 JSON 时**忽略 `render[].grid`**，给出提示并保留当前辅助线设置。详见 [`../configuration_zh.md`](../configuration_zh.md) "grid" |
| 晶体预览样式（Wireframe / Hidden Line / X-Ray / Shaded）| ✅（Edit Entry → 预览样式选择器）| ❌ | 纯 GUI 状态，与模拟无关 |
| `.lmc` 保存/加载 | ✅ | ❌ | `.lmc` 是 GUI 的二进制项目容器（JSON 文档状态 + 可选预览 payload）；给 CLI 用时导出 **Config JSON**。 |

经验法则：**交互式探索**走 GUI，**批处理 / 可复现的跑**走 JSON + CLI。

## 4. 字段命名疑问

少数 JSON 字段在 schema 里存在但当前实现未生效（前向兼容）。parser 不会报错，引擎也不会使用 — 它们就是没效果而已：

- `render[].grid[*].width` — 每个 grid 条目的 `width` 会被读取、校验并原样写回，但不影响任何像素；线宽由投影推导（见 [`../configuration_zh.md`](../configuration_zh.md) "四族线各自画什么、忽略什么"）。`grid` 块本身 CLI **是**会渲染的——它曾被列在这里当作"仅 GUI"，自 v4.18 起已不成立。
- Shape 分布与 `sync_group` 都是已生效的引擎输入；支持形态与几何边界见 [`../configuration_zh.md`](../configuration_zh.md) 的 `crystal[].shape`。

如果你"在 JSON 里设了 X 但没效果"，先查这一节，再查 [`../configuration_zh.md`](../configuration_zh.md)，最后再开 issue。

## 5. 输出文件去哪儿了？

- CLI：写到 `-o <dir>` 指定的目录（不存在时自动创建；默认当前目录）。JPG/PNG 下每个 `render` entry 一张图，命名 `img_<两位补零的 render id>.<format>`，例如 `img_01.jpg`。`--format npy` 改为每个 renderer 写 `img_XX.npy` 与 `img_XX.json` 元数据 sidecar；已配置的彩色合成图仍是图片文件。
- GUI：渲染图留在内存，选择 **Save ▶ Screenshot...**（或某个全景导出）才落盘；GUI 不会自行写出渲染图。

## 6. "我的光晕看上去淡 / 噪点多 / 不对" — 排查清单

1. **太淡？** 先区分亮度与噪声。默认 `relative` EV 模式下，增加光线应让画面收敛稳定，而不是系统性变亮；曝光太低时调高 EV。`absolute` 模式同样按发射能量归一化：增加光线改善覆盖率并降低噪声，不会系统性提高平均亮度。两种模式下，稀疏采样都可能让弱晕难以辨认。
2. **噪点多？** 升 `scene.ray_num`，或者把 spectrum 收窄一点（如果色散噪声占主导）。若只是某一个晕的边缘比画面其余部分粗糙（弱晕挨着亮晕），确认 `scene.ray_allocation` 是 `"adaptive"`——GUI 里就是 Settings 里的 `sim.ray_allocation`，默认 `adaptive`，可切到 `proportional`。
3. **完全没光晕？** 确认相机指向太阳：`render[].view.elevation` ≈ `scene.light_source.altitude`，`view.azimuth` ≈ `light_source.azimuth`。
4. **形状不对？** 检查 `crystal[].axis` — 随机取向出圆环，定向片晶出弧线和亮斑。
5. **还是不对？** 用 `-d` 重跑，检查 `ConsumeData: batch rays=... outgoing=...` 或 `0-exit batch` 等批次诊断。`-v` 选择 VERBOSE 级别；普通 Sun 运行可能只比默认日志多出一行启动确认。

## 7. 界面太小（或太大）——能调字号吗？

能。在顶栏打开 **Settings**，在 `Application preferences` 里选一个 **UI scale**：75% 到 200%，
作用于整套界面——文字、控件、面板——选中即生效。按 **Save as my defaults** 就会保存下来供以后每次
启动使用。显示器自身的缩放（Windows 的 125% / 150% 设置、Retina 屏）会自动检测，不算在这个数里，
所以 100% 已经是"和桌面上其他东西一样大"；这个倍率是在那之上再放大或缩小。

## 延伸阅读

- 完整 schema → [`../configuration_zh.md`](../configuration_zh.md)
- 坐标约定（高度角 / 天顶角 / 方位角的符号） → [`../coordinate-convention_zh.md`](../geometry/coordinate-convention_zh.md)
- 性能调优 → [`../performance-testing_zh.md`](../testing/performance-testing_zh.md)
- GUI 面板参考 → [`../gui-guide_zh.md`](../gui/gui-guide_zh.md)
- 嵌入用 C API → [`../c_api_zh.md`](../interfaces/c_api_zh.md)
