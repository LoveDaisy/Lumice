[English version](06-raypath-analysis.md)

# 光路分析与 Path Inspector

Analyze 分开回答两个问题：**这个场景或天空区域的光由哪些路径贡献**，以及
**一条字面光路在选定姿态或天空方向上发生什么**。前者用 MC 发现，后者用 Analyze v2 Inspector。

## 发现贡献光路

在顶栏从 **Render** 切到 **Analyze**。工作区与 Render 共用场景文档，主图是 MC 预览，
不是诊断栅格。选择 **Whole sky** 或 **Point** 锥形 ROI 后显式启动 Analyze；Stop 结束发现运行。
选中一行或打开 Inspector 都不是 Run。

AnalysisList 解释路径身份、能量占比、累计占比和不确定度。P/B/D 按**物理等价**合并行，
不改变总能量。filter 编辑器的同名位是**标号等价**；在受限晶体或取向下，它可能覆盖更多路径。

**Export CSV** 导出 presenter 的行；**Exclude** 通过共用文档写入符合条件的所选光路 filter，
不是新解析查询。等待、过期、停止、部分和不可用结果保持可辨；旧结果不能被读成编辑后场景的测量。

## 检视一条字面光路

选中一行，阅读紧凑的路径/分解摘要，按 **Inspect Path** 打开单一 Inspector。
所有视图共用一个弧线/天空游标：

- **Sky Map**：原生 Family / Caustic / Collapsed / Fiber 曲线及可用的局部模糊、色散信息。
  图层开关只改变绘制和拾取，不改变物理。
- **u-Sphere**：目前明确显示未实现占位，不代表物理支撑为空。
- **3D Crystal & Ray Trace**：当前姿态的真实接触点与方向；恢复拒答不会用近似路径替代。
- **1D Physical Profile**：原生曲线/Fiber 节点的密度、面积、透射和适用几何因子，坐标轴具名，
  不可用区间留空，不插值跨越。
- **Controls & Structured Readouts**：骨架、显示/查询选择和带限定的当前节点事实，不另算一套物理。

Inspector 查询**字面路径**，不是 MC 行的物理类汇总。换参考骨架不改变真实轴密度。
BandSum 图保留单路径的物理单位，不是 D65 渲染或显示曝光。钉死轴、截断、拒答与部分结果
保留自己的限定；rank-zero 回答除位置外还保留总光量。

Wide 与 Compact 展示同一结果和游标。关窗、切 Tab、移动相机都不启动发现运行。
替换文档/路径使旧查询意图失效；取消与 revision 栅栏禁止过期结果被重新采纳。

## 命令行与集成

`Lumice analyze` 保留 CPU MC 发现与 CSV：

```bash
Lumice analyze -f config.json --roi cone --center 43,0 --radius 2 --csv out.csv
Lumice analyze -f config.json --symmetry none --rays 5M --seed 7
```

CLI 还支持 `--roi frame`；预算、记录容量与复现口径见 [CLI 入门](03-cli-quickstart_zh.md)。
`render`、`benchmark` 同样保留。旧 `raypath` survey/point/probe/report CLI 已退役，没有别名。
确定性 C 集成使用 `lumice_analyze.h`，不再使用已移除的 `lumice_raypath.h`。

## 延伸阅读

- [现役交互合同](../gui/analyze-interaction-contract.md)
- [Inspector runtime、测度与视图](../gui/path-inspector.md)
- [C API](../interfaces/c_api_zh.md)
- [过滤与物理分组的对称语义](../raypath/raypath-symmetry.zh.md)
- [v1 历史用户指南](../archive/raypath-analysis-guide-v1_zh.md)——仅保留已退役的操作记录
