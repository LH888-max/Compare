# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-26 · 当前正式基线：**`v7.10.0`**（构建号 `20261226_120500`，Tag `v7.10.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 已发布里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS）。
- **路线**：守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体，依托 A5/A6 物理隔离按 **“算法/架构轨” ↔ “UI/交互轨”** 交替推进，保持 >100 GB 有界流式、零数据损坏与全中文 Apple 桌面体验。

---

## 2. 后续迭代规划（`v7.11.0+`）

| 版本 | 主攻轨道 | 核心目标与交付批次 |
| --- | --- | --- |
| **`v7.11.0`** | **全工作流地图导航增强、文件夹跨格式规则比对与启动/流式再提速（对标 BC5 护城河）** | ① 补齐 12/12 全工作流地图导航（文本工具栏 1 键缩略图、三方合并缩略图、图像缩放悬浮 Navigator 缩略图、三方文件夹合并右侧差异地图条）；<br/>② 打通文件夹「跨格式规则内容比对」（按 `FormatRegistry` 自动分派源码语法/结构化/DOCX/PDF/XLSX/外部转换器规则）与文件夹内联快速预览栏；<br/>③ 慢速盘大目录渐进式流式上屏（边扫边看）、冷启动首帧耗时预算与延迟初始化、以及 4 个 `>1,050` 行页面文件高内聚减压（`tablecomparepage`/`foldercomparepage`/`comparewindow_events`/`imagecomparepage`）。 |
| **`v8.0.0`** | **超大文本虚拟引擎、三方语义合并反超、国际化与跨平台基座** | ① 实证 POC 评估并落地虚拟化超大文本视图（突破 `QPlainTextEdit` `64 MiB` 预览边界，Scintilla 原生 Qt6 vs 自研 `QGlyphRun` 分页画布量化对比）与超大表格紧凑 UTF-8 Arena 存储；<br/>② 差异化反超：JSON/YAML/XML/TOML 树级三方结构化语义合并；<br/>③ **i18n 国际化底座**（中/英双语热切换）与抽离 `Source/src/` Win32 耦合层以推进 **macOS / Linux 跨平台扩展**及发版代码签名流水线。 |

---

## 3. 历史版本按需查阅（不常驻本文件）

- 如需回顾已发布里程碑（`v5.07–v7.10.0`），按需读取 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)；
- 如需查看 `v6.6–v7.5` 详细批次归档或逐条变更，分别读取 [Source/docs/ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) 与 [CHANGELOG.md](CHANGELOG.md)。

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、[Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
