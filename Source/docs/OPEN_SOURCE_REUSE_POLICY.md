# Compare 开源复用与许可证策略

日期：2026-08-30  
适用范围：统一任务框架、比较算法、适配器和视觉 Shell。  
用户授权：Compare 为非商业软件，可以复制并整合许可证明确的 GitHub 开源项目；仍必须履行对应许可证、版权、源码再分发和 notices 义务。若整合 GPL 代码，发布许可需切换为兼容 GPL 的整体发布方式，或将 GPL 部件隔离为独立进程。

## 1. 复制等级

### A 级：允许复制/链接，但必须保留许可证和版权声明

| 项目 | 许可证 | 计划用途 |
|---|---|---|
| Qt 6 Widgets/Model-View | LGPL/commercial（按当前 Qt 许可） | Shell、Model/View、线程、状态、DPI |
| xdelta3 | Apache-2.0 | 未来 delta/补丁适配 |
| bsdiff（mendsley/bsdiff） | BSD 风格 | 小文件补丁候选 |
| DuckDB | MIT | Table 外部排序/归并执行参考或可选嵌入 |
| OpenCV | Apache-2.0 | Image tile diff |
| libarchive | BSD 许可 | Archive 流式读取 |
| LIEF | Apache-2.0 | PE/ELF/Mach-O 结构解析 |
| QHexView | MIT | 只读 Hex 控件候选 |

### B 级：允许在满足再分发义务时接入

| 项目 | 许可证 | 条件 |
|---|---|---|
| librsync | LGPL-2.1 | 优先动态链接；随包提供许可证、源码获取方式和修改记录 |
| TagLib | LGPL/MPL | 明确动态/静态链接方式，保留许可证和 notices |
| libvips | LGPL-2.1+ | 核对插件依赖和再分发文件清单 |

### C 级：可以复制，但会改变发布义务

| 项目 | 许可证 | 原因 |
|---|---|---|
| Git `xdiff` | GPL-2.0 | 可以复制；需要按 GPL 提供源代码、许可证和修改记录 |
| WinMerge | GPL-2.0 | 可以复制；若链接进 Compare 主程序，Compare 需按 GPL 兼容方式发布 |
| KDiff3 | GPL-2.0 | 可以复制；需履行 GPL 和 Qt/KF 依赖义务 |
| ImHex | GPL-2.0 | 可以复制；建议先隔离 Diffing 核心并评估整体 GPL 影响 |
| wxHexEditor | GPL-2.0 | 可以复制；需保留版权、许可证和修改说明 |

如果不希望 Compare 主程序整体按 GPL 发布，C 级项目只能作为独立 GPL 进程/工具，通过文件或 IPC 协议连接；不能把 GPL 源码直接编译进主程序。

## 2. 复用流程

1. 固定上游 URL、commit/tag、许可证文件、依赖和构建方式。
2. 在 `third_party/<name>/` 中隔离代码，保留原始版权和许可证；不把上游代码散落到 `src/`。
3. 用最小适配器接入统一 `CompareTask`/`CompareResultSink`，上游库不得直接操作 QWidget。
4. 增加许可证审计、构建、ABI、封包、运行库和源码包检查。
5. 用 Compare 自有固定数据集对比结果、吞吐、峰值内存、取消延迟和临时文件。
6. 上游升级必须单独版本化，先跑全量回归再合并。

## 3. 当前推荐复用决策

- **视觉 Shell**：直接使用 Qt 原生组件；不复制 WinMerge/ImHex 的窗口代码或资源。
- **任务层**：自有薄接口，吸收 ImHex/WinMerge 的分层思想；不复制 GPL 任务实现。
- **Binary**：先保留当前可视比较语义；评估 xdelta3/librsync/bsdiff 作为补丁/同步能力，不直接替代逐字节视图。
- **Text**：先做算法适配 PoC；Git xdiff 只作行为基线，优先寻找 Apache/MIT/BSD 兼容实现。
- **Table/Image/Archive/PE/Media**：优先评估 DuckDB、OpenCV/libvips、libarchive、LIEF、TagLib，逐个版本接入。

## 4. 禁止事项

- 不因为“开源”就跳过许可证和版权声明。
- 不复制 Beyond Compare 的专有代码、图标、截图或资源。
- 不把 GPL 代码直接并入当前主线而不改变发布许可证；若复制 GPL 代码，必须在版本计划中明确整体 GPL 或独立进程隔离方案。
- 不让第三方库越过适配层直接持有 QWidget、QThread 或 Compare 会话状态。
- 不用单个小样本性能结果宣称 200 GB 能力。
