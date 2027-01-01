[English version](00-overview.md)

<a id="lumice-用户手册--总览"></a>
<a id="用户旅程"></a>
<a id="本手册不涵盖什么"></a>
<a id="本手册的约定"></a>
<a id="延伸阅读"></a>

# Lumice 用户手册 — 概览

Lumice 追踪光线穿过冰晶的过程，重现太阳晕和近距离路灯晕。从预编译包开始即可；使用程序无需安装编译器或 Python。

## 选择路径

1. [获取与安装 Lumice](01-install_zh.md)：下载、解压、启动并检查内置示例。下载前先看[系统要求与 GPU 选项](../system-requirements.md#中文速览)。
2. [GUI 快速上手](02-gui-quickstart_zh.md)：运行默认场景、读预览、修改晶体并保存。脚本或无桌面机器可改走 [CLI 快速上手](03-cli-quickstart_zh.md)。
3. [理解参数](03-understanding-parameters_zh.md)：把控件与晶体物理、采样和图像投影联系起来。
4. [配方](04-recipes_zh.md)：复现 22° 晕、幻日、双次散射的 44° 幻日和路灯晕。
5. [FAQ 与排错](05-faq_zh.md)：处理启动、配置和渲染问题。

## 继续深入

- [光路分析与 Path Inspector](06-raypath-analysis_zh.md)：查明哪些光路构成了画面中的结构。
- [GUI 指南](../gui/gui-guide_zh.md)：完整控件、颜色诊断、角距拾取、工程缓存与[配置总结](../gui/gui-guide_zh.md#configuration-summary)。
- [配置参考](../configuration_zh.md)：JSON 字段、必填条件、上限和默认值的权威说明。
- [技术文档索引](../README_zh.md)：坐标约定、API、开发与性能。

## 命令约定

除非另有说明，命令均在**发布包解压目录**执行，与 `Lumice` 和内置 `examples/` 同级。macOS/Linux 用 `./Lumice`，Windows PowerShell 用 `.\Lumice.exe`。相对配置路径从该工作目录解析。输出目录会自动创建。

源码用户可在仓库根目录把程序路径替换为 `./build/cmake_install/static/Lumice`。构建说明是[安装的备选路径](01-install_zh.md#build-from-source)。
