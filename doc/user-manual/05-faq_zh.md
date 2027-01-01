[English version](05-faq.md)

<a id="2-ray_num--波长语义--光线数到底是什么意思"></a>

# FAQ、默认值与排错

首跑结果不符合预期时可查本章。参数解释先看[理解参数](03-understanding-parameters_zh.md)，准确默认值与上限统一见[配置参考](../configuration_zh.md)。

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

## 2. 光线数与光谱

`ray_num` 是跨波长的总预算。增加离散波段会把该预算分给更多波段，不会成倍增加预算。每段样本变少，颜色噪声可能增加。D65 等标准照明体也使用总预算。先用 `--rays 50K`，确认几何后再增加。

噪声、权重与曝光的解释见[理解参数](03-understanding-parameters_zh.md)。准确分配、取整与迁移语义统一见[配置参考](../configuration_zh.md#scene场景配置)，这里不再抄写一份。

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

<a id="6-我的光晕看上去淡--噪点多--不对--排查清单"></a>

<a id="6-排错"></a>
## 6. 排错

从最小可复现场景开始。一次改多个设置前，先跑 [CPU 冒烟测试](01-install_zh.md#3-冒烟测试)。

| 症状 | 检查与处理 |
| --- | --- |
| 下载后无法启动 / 缺 DLL | 完整解压官方包、保留库，并安装 Windows VC++ x64 运行库。Windows SmartScreen 对未签名官方包可能需要“更多信息 → 仍要运行”；受管理策略可能需要管理员处理。见[安装](01-install_zh.md#2-首次启动)。 |
| CLI 正常，GUI 启动失败 | CPU CLI 不验证 OpenGL。按[系统要求](../system-requirements.md#中文速览)检查桌面会话与 OpenGL 3.3 Core 驱动。Linux ARM64 包无 GUI。 |
| 配置加载失败并显示错误码 | 阅读随附的字段路径诊断。对照 `examples/quickstart.json`，保留顶层 `crystal`、`filter`、`scene`、`render`，render 的 `id`/`resolution`，以及各层 `prob`/`entries`。使用[字段与校验参考](../configuration_zh.md)。 |
| 警告 filter 已定义但未绑定 | 定义过滤器不等于使用它。在目标散射条目引用其 ID，或删除无用定义。确认层引用后再判断过滤是否生效。 |
| 改晶体没变化 | 检查活动层引用的晶体 ID，确认卡片启用、Weight 非零，再重新 Run；旧预览不是新的物理数据。 |
| CLI 一直运行 / 没有最终图 | 检查无限光线或意外的大预算。用 `--rays 50K` 重跑；无人值守使用有限预算。长运行可能保存中间图。 |
| 黑图或下半部分缺失 | 先检查相机方向、镜头/FOV、Visibility 与 Front，再看过滤器。对准太阳并试 Full。Lamp 先用 Omni 与合法晶体高度界，见 [Lamp 限制](../gui/gui-guide_zh.md#scene场景)。 |
| 想要环却得到斑点 | 检查 `axis`：JSON 省略取向时固定为零。用 Random 或显式各向同性配方。Plate 取向产生幻日。 |
| 太暗或颜色过曝 | 调 EV；relative/absolute 都会归一化采样，不是只随光线数变亮。白色过曝区应降低 EV。见[曝光概念](03-understanding-parameters_zh.md#10-曝光ev-与-ev_mode)。 |
| 图像颗粒多 | 增加光线或在 GUI Continue；曝光不是降噪控制。混合群体可尝试自适应分配，见[配置参考](../configuration_zh.md)的 `ray_allocation`。 |
| 没有 Use GPU / 实际后端是 CPU | CPU 即可使用。检查 [GPU 要求与回退](../system-requirements.md#optional-gpu-tracing)；有硬件不代表所有场景都兼容 GPU。 |
| 旧工程预览无法正确调曝光 | 见[缓存能力与 Run 后 Save 的恢复步骤](../gui/gui-guide_zh.md#项目文件格式lmc)。检查重开结果前保留原文件。 |

仍卡住？用 `-d` 重跑短 CLI 场景，检查 `ConsumeData: batch rays=... outgoing=...` 或 `0-exit batch` 等批次诊断。`-v` 选择 VERBOSE，普通 Sun 运行可能只多一行启动确认。GUI 打开 **Log** 并使用[诊断报告](../gui/gui-guide_zh.md#诊断报告)。提交 [issue](https://github.com/LoveDaisy/Lumice/issues) 时附版本/包名、系统、复现步骤、配置、预期与实际图片、实际后端及相关日志。分享前去掉个人路径与私有文件。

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
