[English version](03-cli-quickstart.md)

<a id="1-最简调用"></a>
<a id="2-看输出"></a>
<a id="3-verbose-与-debug-模式"></a>
<a id="4-完整-flag-一览"></a>
<a id="5-性能预期"></a>
<a id="延伸阅读"></a>

# CLI 快速上手

使用[安装好的发布包](01-install_zh.md)进行可重复的无桌面渲染。以下命令在解压目录执行。Windows PowerShell 将 `./Lumice` 换为 `.\Lumice.exe`；源码用户在仓库根目录使用 `./build/cmake_install/static/Lumice`。

## 1. 渲染内置场景

```sh
./Lumice -f examples/quickstart.json --rays 50K -o output --backend cpu
```

`render` 可省略：`./Lumice render -f examples/quickstart.json --rays 50K -o output --backend cpu` 效果相同。CLI 会创建输出目录及缺失的父目录。打开 **`output/img_01.jpg`**。提高到 `--rays 5M` 可减少噪声。覆盖不修改文件；省略则使用 `scene.ray_num`。正整数可带 K/M/G 后缀。

![quickstart.json、5 万条光线的 CLI 输出记录；保留原文，仅为可读性折行](../figs/cli_screenshot_01.jpg)

![该 5 万条光线命令的直接输出](../figs/quickstart-50k.jpg)

## 2. 读取结果

检查 `Saved:` 消息与最终的 `Stats: sim_rays=..., crystals=..., orientations=..., backend=..., fell_back=...` 行。长运行可能保存中间图。确认退出状态为 0，再将输出视为完成。`backend` 表示实际追踪后端，包括 CPU 回退。

`examples/config_example.json` 是更大的设置目录。快速查看：

```sh
./Lumice -f examples/config_example.json --rays 50K -o catalogue --backend cpu
```

它输出四个视图：

| 输出 | 镜头与构图 |
| --- | --- |
| `img_01.jpg` | linear，焦距 `f: 14` |
| `img_02.jpg` | 双等面积鱼眼，全天 |
| `img_03.jpg` | linear，FOV 40° |
| `img_04.jpg` | 等面积鱼眼，FOV 120° |

修改视图时对照[示例文件](../../examples/config_example.json)的 ID 与设置。较小的配方文件各用一个视图。

![目录示例第 1 视图：examples/config_example.json 的完整 4.5 亿条光线预算，CPU seed 7](../figs/example_img_01.jpg)

![同一次运行的目录示例第 2 视图](../figs/example_img_02.jpg)

![目录示例第 3 视图：40° 线性镜头，同次 4.5 亿条光线运行](../figs/example_img_03.jpg)

![目录示例第 4 视图：120° 等面积鱼眼，同次运行](../figs/example_img_04.jpg)

## 3. 重复运行、导出与比较

用固定种子进行可重复的 CPU 实验，用不同输出目录保留两份结果：

```sh
./Lumice -f examples/sun-dogs.json --rays 1M --seed 7 -o sun-dogs --backend cpu
./Lumice -f examples/44-parhelia.json --rays 1M --seed 7 -o double-scatter --backend cpu
```

种子固定同一设置下的采样，不保证不同后端或程序版本间逐像素一致。在 GUI 用 **Save ▶ Config JSON...** 导出 CLI 输入。`.lmc` 是 GUI 工程，不是 CLI 输入。批处理应使用有限预算；无限光线场景会持续到中断，除非用 `--rays` 覆盖。

比较物理结果时保持曝光、镜头与分辨率一致，见[理解参数](03-understanding-parameters_zh.md)。原始 XYZ 等输出格式见[配置参考](../configuration_zh.md#cli-浮点原始导出--format-npy)。

## 4. 查找命令选项

已安装版本的选项以程序自身为准。使用对应平台的程序路径执行 `Lumice -h`：

```sh
./Lumice -h
./Lumice render -h
./Lumice benchmark -h
./Lumice analyze -h
```

`benchmark` 测量追踪性能，`analyze` 发现并报告光路。工作流见[性能测试](../testing/performance-testing.md)与[光路分析](06-raypath-analysis_zh.md)。CUDA/Metal 选择与 CPU 回退见[系统要求](../system-requirements.md#optional-gpu-tracing)。

## 下一步

[理解参数](03-understanding-parameters_zh.md) → [配方](04-recipes_zh.md) → [FAQ](05-faq_zh.md)
