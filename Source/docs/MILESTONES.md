# Compare 对比大师 — 已发布里程碑索引（`v5.07 – v7.10.0`）

> 按需查阅文档（由 [ITERATION_PLAN.md](../../ITERATION_PLAN.md) 外置以控常驻上下文体积）。完整逐条变更见 [CHANGELOG.md](../../CHANGELOG.md)，`v6.6–v7.5` 详细批次归档见 [ITERATION_ARCHIVE.md](ITERATION_ARCHIVE.md)。

| 版本 | Tag | 核心里程碑主题 |
| --- | --- | --- |
| **v7.10.0** | `v7.10.0` | **高性能 × 120Hz 极致流畅 × 低内存低开销架构与全交互精修版（5 批全量交付 + 两轮独立对抗审查 0 P0 / 0 P1）**：确立 14 条热路径静态秒检（`audit_perf_hotpaths.py`，清零 `69 → 0` 处违规并永久接入 `lint_diff`/pre-commit）；`SettingsStore` 内存镜像零磁盘打开（4,000 次读 `5 ms`）、单层缓存 `qApp` QSS、`qApp` 事件过滤器早退、Windows `longPathAware + PerMonitorV2` 清单与单实例 IPC 标签复用；二进制长驻共享只读句柄 + 256 KiB 页缓存 + 16 MiB 单条 `BlockCommand` 撤销（`1 ms`）+ `HexViewPainter` `QGlyphRun` 批绘（4.7 MB 全差异 **`1.05 ms/帧`**）+ `>4 MiB` 后台流式保存；图像单次解码 + 视口裁剪 DPR 缓存（4K `800%` 卷帘 **`0.509 ms/帧`**、F7/F8 **`0.165 ms/步`**）；通用 DPR 感知 `CachedOverviewLane`（20k 差异 **`0.013 ms/帧`**）；文本视口切片 `ExtraSelections`（`32` 个）、`1× setPlainText`（50k 滚动 **`1.628 ms/帧`**）、大树限展开（`≤ 2,000`）与三方合并虚拟化；表格/目录去正则与热分配（`0.228 ms` / `1.463 ms`）、全仓消灭非虚拟大表、同步冲突纯内存刷新、`AsyncTaskHost` 33ms 进度节流；12 页统一 `Esc`/防闪白原位重比/引号规范化/智能目录/关标签回收，新增永久 CTest 套件 `test_perf_budgets` 与 `test_ux_contracts`（72/72 CTest 全绿） |
| **v7.9.1** | `v7.9.1` | **全软件可点击 UI 表面穷举巡检与体验精修补丁版**：覆盖 12 大工作流满载真实样本 × 全部 13+2 弹窗 × 全部 9 个 `SessionRulesDialog` 全子页签 × 设置 6 页签 / 帮助 5 页签 × 菜单与浮层（双主题 × 100%/150% DPI 独立视觉审图 0 P0/0 P1）；根治深色三方文件夹合并行背景、PE 分组标题缺字豆腐块（升级矢量 `Chevron` 图标）、`DropOverlay` 被 `QSplitter` 吞噬及主页点击已激活标签切不回 4 项 P0；统一全仓弹窗 `[取消][主操作]` 顺序、`QProgressBar` WCAG AAA 配色、分屏窄栏 `ResponsiveCommandBar` 折叠与 `ElidedStatusLabel` 自动省略、150% DPI 规则/设置表零溢流及 `exhaustiveClickableUiAudit` 永久守卫 |
| **v7.9.0** | `v7.9.0` | **BC5 无缝手感统一、100% 纯 Apple 精修、本地高频闭环与极致瘦身版（四批完整交付）**：全 11 页单行工具栏统一 + Apple 分 Tab `SessionRulesDialog` + 45+ `ToggleSwitch` + 100% `EmptyStateOverlay` + 3 区 `DropOverlay`；扩展 7 编码 + 无损 `Windows-1252` 写回、文件夹 Flatten 平铺/外部导出/Open With 与 `ExternalChangeBanner` 外部修改检测；4 文件 QML 主页 1:1 重写为纯 Qt Widgets（卸载全部 QML/QtQuick/D3D 依赖并移出 `vc_redist.x64.exe` 与压测工具，绿色包瘦身约 `-65%`）；双栏代码缩略图 `TextMinimapWidget`、同窗左右分屏 `SplitSessionView`、Win11 Sparse MSIX 一级右键设置卡与原生刷新率滚动；全可点击表面 100%/150% DPI 机审+视觉 0 P0/0 P1，独立对抗审查 20 项发现清零 |
| **v7.8.0** | `v7.8.0` | **格式广度、专业对比维度与极限性能版（核心层四轨并行交付）**：Win32 `FindFirstFileExW` 原生扫描 + 50 万级内存缓存（50k 文件/侧 `3.46s → 0.317s` 提速 **10.9×**、峰值内存减半）、PE 版本 / NTFS 属性 / 软硬链接维度与大小/日期/属性高级过滤器；纯源码静态 `libxls v1.6.4` 支持 `.xls`（BIFF5/BIFF8）+ 表格不重要列次要差异过滤 + 无键乱序行对齐；`.pptx`/`.odt`/`.rtf` 提取 + 多栏/表格 PDF 坐标重排 + 文本 `Unsorted` 乱序对齐；纯 `libarchive` 单轨 + Windows CNG 加密 ZIP（ZipCrypto / AES-128/256）解密 + 图像单通道 R/G/B/A 与人眼感知色差容差；独立只读对抗审查 11 项发现清零 |
| **v7.7.1** | `v7.7.1` | **内部架构纯化与开源底座彻底重构版（零 UI 布局变动）**：9 个许可安全开源库纯源码静态置换（`xxHash`/`libxdiff`/`SQLite3`/`toml++`/`ryml`/`yyjson`/`lexbor`/`TagLib`/`libarchive`）、零外部 `tar.exe`/`winsqlite3.dll`、工具链零硬编码、10 页正名 `*Page` + `Source/src/` 9 子目录 + 3 算法库解耦、`REFACTOR_LEDGER` 21/21 清零、43/43 T1 ASan 与 1,511 官方畸形集 / 10.2 GiB 真实大样本全绿 |
| **v7.7.0** | `v7.7.0` | **算法深度版（核心文本引擎四大跃迁）**：代码块移动检测 2.0（三阶段 + `DiffColorRole::Moved` + 沟槽跳转）、核心层真·手工对齐 2.0（分段 Diff + 实时编辑锚点平移）、32 MiB 增量局部 Diff（80k 行 7–10 ms + 120 步模糊等价）、三方合并块内智能消解（`zdiff3` + 非重叠词元合并 + `AutoMerged`） |
| **v7.6.0** | `v7.6.0` | **全表面 Apple UI 精修、Plan A 顶栏菜单重构与 100% 交互实窗验收**（`AppleProxyStyle`、Win11 DWM 弹窗圆角、级联 `+6px`、`QCalendarWidget` 定制、全仓零 Win95 助记符、40/40 交互断言 + 90 图 0 P0/P1） |
| **v7.5.0** | `v7.5.0` | 全仓深度 Apple 视觉质感精修与实窗像素级硬伤清零（4 轮对抗 QA + BC5 双边对照） |
| **v7.4.0** | `v7.4.0` | 深度 Apple UI 重塑：42px 胶囊顶栏、`ToggleSwitch`/`SegmentedGroup`/`EmptyStateOverlay`、50 枚 SF Symbols、Spotlight `CmdPalette`、macOS 系统设置与 QML 主页重构 |
| **v7.3.0** | `v7.3.0` | 三层样式解耦与全仓视觉统一（`22/22` 棘轮全 `0/0`、0 业务内联 `setStyleSheet`、0 裸 `BDiagPattern`、`apptheme` 拆三件套、Qt 6.8 `Fusion`/`colorScheme`） |
| **v7.2.0** | `v7.2.0` | 全仓架构与技术债彻底清零（核心 `/W4`、`std::jthread` + RAII、`MiniDump`、ASan、7 大历史类 32,790→9,995 行全 `<=2500`、11/11 页 `QWidget`、脱 Qt 私有 ZIP） |
| **v7.1.0** | `v7.1.0` | 注释/格式保留语义回写、多文档 YAML、增量 100 步撤销、SQLite 长连接与 DDL 结构差异、视觉 P2 清零 |
| **v7.0.0** | `v7.0.0` | 18px 中央分隔条与就地词级采纳、原子可写 TAR/TAR.GZ、原生结构化语义对比（JSON/YAML/TOML/XML/INI）、JSONL/SQLite、HTML 报告 2.0、会话分组树 |
| **v6.9.0** | `v6.9.0` | 文件夹对齐覆盖/批量 Touch、外部转换器、26 语言词法与正则捕获组替换、Git/IDE 一键集成、`@script.txt` 2.0、`.bfcconfig`、固定宽度/剪贴板/50 万行 CSV |
| **v6.8.0** | `v6.8.0` | 原生 `IExplorerCommand` 右键扩展、`@script.txt` 自动化引擎、CLI `--folder-sync`/`--folder-merge` 与 JSON/XML/JUnit/SARIF 报告、原子可写 ZIP |
| **v6.7.0** | `v6.7.0` | `.bfcpatch` v2、多工作表/`.xlsm`/`.ods`/高级容差、语法元素级规则/词级 Diff/PDF 中文提取、真双向同步、BC5 双边审计 P0/P1 清零 |
| **v6.6.0** | `v6.6.0` | 716 MB 真实样本库硬伤清零、BC5 默认对齐、Content-First 空间瘦身与 Fluent 2.0 底座 |
| **v5.07 – v6.5.0** | `v5.07`..`v6.5.0` | 6 层无 UI 核心架构、8 模块二维隔离、`legacy_guards.cmake` 守卫、全 12 工作流核心引擎与实时编辑基座 |
