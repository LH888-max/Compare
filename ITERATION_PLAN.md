# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-23 · 当前正式基线：**`v7.7.0`**（构建号 `20261223_194500`，Tag `v7.7.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 历史详细批次归档（`v6.6–v7.5`）：[ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) · 完整变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS）。
- **路线**：依托 A5/A6 物理隔离，按 **“算法/性能轨” ↔ “UI/交互轨”** 交替推进，保持 >100 GB 有界流式内存边界、零数据损坏与全中文 Apple 现代桌面体验。

---

## 2. 后续迭代规划（`v7.8.0 → v8.0.0`）

| 建议版本 | 主攻轨道 | 核心目标（待立项细化批次后开工） |
| --- | --- | --- |
| **`v7.8.0`** | **格式广度 + 极限性能版（核心层）** | ① 归档原生只读补齐 **7z / RAR / `.zst` / `.xz`**；<br/>② 文档/表格补齐 **`.xls`（BIFF8）/ `.pptx` / `.rtf`** 与复杂版面 PDF 优化；<br/>③ 文件夹 **50 万+ 小文件极速增量扫描缓存** + **NTFS 软/硬链接与属性精细对比**。 |
| **`v7.9.0`** | **高阶交互与手感版（UI 层）** | ① 文本双栏 **代码缩略地图（Minimap）** 与多光标/列选编辑；<br/>② 主窗口 **多标签左右分屏** 与自定义工具栏；<br/>③ 图像 **R/G/B/A 独立通道差异视图** 与手动像素微调对齐；<br/>④ 120Hz 动效细节与 Win11 Sparse MSIX 右键菜单打磨。 |
| **`v8.0.0`** | **工程化与跨平台基座版** | ① 持续性能回归看门狗与发版自动化签名流水线；<br/>② 评估基于无 UI 核心层 `Source/src/` 向 macOS / Linux 扩展。 |

---

## 3. 已发布里程碑索引（详述见 [CHANGELOG.md](CHANGELOG.md) 与 [ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md)）

| 版本 | Tag | 核心里程碑主题 |
| --- | --- | --- |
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

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
