# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-25 · 当前正式基线：**`v7.9.1`**（构建号 `20261225_211800`，Tag `v7.9.1`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 已发布里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS）。
- **路线**：守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体，依托 A5/A6 物理隔离按 **“算法/架构轨” ↔ “UI/交互轨”** 交替推进，保持 >100 GB 有界流式、零数据损坏与全中文 Apple 桌面体验。

---

## 2. 后续迭代规划（`v7.10.0+`）

| 版本 | 主攻轨道 | 核心目标与交付批次 |
| --- | --- | --- |
| **`v7.10.0`**（当前进行中：`perf/v7.10.0`） | **高性能 × 120Hz 极致流畅 × 低内存低开销架构与全交互精修版** | 完整契约、问题总账与毫秒预算见 [PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md)，分 **5 批**交付：<br/>**批次 1（壳层、原生融入与配置/事件底座）**：`qApp` 事件过滤器早退、消除 3 遍 57 KB QSS 与双层样式表、`CachedPreferences` 内存镜像 + 细粒度 `PreferencesBus` + `formatregistry` 缓存、嵌入 Windows `longPathAware + PerMonitorV2` 清单与单实例标签复用、`SmoothScroll` 防打架、`150 ms` 忙碌防闪烁与智能文件框助手、`PairedResultView` 固定行高与差异缓存、统一 `Esc` 责任链与全 12 页引号路径规范化；<br/>**批次 2（概览缓存 + 二进制 & 图像）**：通用 DPR 感知 `CachedOverviewLane`（`~50 KB` 离屏缓存）；二进制长驻共享只读句柄 + `256 KiB` 滑窗页缓存 + 块级撤销 + 批绘/二分/触控板横滚（`< 2 ms/帧`）；图像瓦片棋盘格 + 视口裁剪 DPR `QPixmap` 缓存 + 预乘格式 + 叠加层差异框（`< 4 ms/帧`）；<br/>**批次 3（文本 & 三方合并）**：视口切片 `ExtraSelections` + 消灭万级 `QToolButton` + 消除 3 遍 `setPlainText` 与 UI 线程 64 MiB 重读 + 语法上限 + `≤ 64 MiB` 撤销字节封顶 + 全入口超长单行截断 + 三方合并去 `toPlainText().isEmpty()`；<br/>**批次 4（表格 + 文件夹/同步/合并/归档 + `AsyncTaskHost 2.0`）**：泛型 33ms 节流与非阻塞取消、表格预计算对齐/懒建汇总表/去 3 遍排序、文件夹合并虚拟化 `QTableView`、同步预览/归档写入/Git 配置全异步、全仓过滤 150ms 防抖；<br/>**批次 5（全 12 页体验收口 + 永久自动化门禁）**：全页无闪白原位重比、三级反馈去冗余 `QMessageBox`、破坏性确认默认取消、关标签回收与崩溃会话恢复、Splitter/列宽持久化、路径栏「资源管理器显示」与 TSV 复制、`ExternalChangeBanner` 补全，接入 `audit_perf_hotpaths.py`（总账 `0/0`）与 `test_perf_budgets`/`test_ux_contracts` 毫秒+内存自动化门禁。 |
| **`v7.11.0`** | **全工作流地图导航增强与文件夹跨格式规则比对（对标 BC5 护城河）** | ① 补齐 12/12 全工作流地图导航（文本工具栏 1 键缩略图、三方合并缩略图、图像缩放悬浮 Navigator 缩略图、三方文件夹合并右侧差异地图条）；<br/>② 打通文件夹「跨格式规则内容比对」（按 `FormatRegistry` 自动分派源码语法/结构化/DOCX/PDF/XLSX/外部转换器规则）；<br/>③ 文件夹内联快速预览栏。 |
| **`v8.0.0`** | **三方语义合并反超、国际化与跨平台基座** | ① 差异化反超：JSON/YAML/XML/TOML 树级三方结构化语义合并；<br/>② **i18n 国际化底座**（中/英双语热切换）；<br/>③ 抽离 `Source/src/` Win32 耦合层，评估并推进 **macOS / Linux 跨平台扩展**（POSIX 目录扫描、跨平台加密与 ELF/Mach-O 查看器）与发版代码签名流水线。 |

---

## 3. 历史版本按需查阅（不常驻本文件）

- 如需回顾已发布里程碑（`v5.07–v7.9.1`），按需读取 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)；
- 如需查看 `v6.6–v7.5` 详细批次归档或逐条变更，分别读取 [Source/docs/ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) 与 [CHANGELOG.md](CHANGELOG.md)。

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、[Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
