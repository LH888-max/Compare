# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-29 · 当前正式基线：**`v9.0.0`**（构建号 `20261229_114745`，Tag `v9.0.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：**`v9.0.0`** 开源完全体大版本（架构解套、10 项隐患清零 + `ZSTD`/`LZ4`、BC5 最后短板封顶、`Compare.com` 终端与零注册表便携生态、全链路中英双语、4 卷 22 主题 BC5 级离线帮助中心与 GitHub 公开发布）已于 2026-12-29 全量签收发版；后续按用户反馈与真实痛点小步迭代，遵循门槛发版原则。
- **最高产品北极星**：**全面对标 Beyond Compare 5（BC5）用法、工具栏秩序、会话规则弹窗、全局默认边界、右键与 `F1` 离线帮助——只许向上优化超越，绝不降级**（完整保留结构化三方合并、50 万行 `TableTextArena`、`>64 MiB` `PagedTextPatch` 流式写盘、百 GB 流式二进制、5 万文件 0.32s 枚举与 Apple 浅/深皮肤等代差优势）。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”。
- **当前基线盘点（`v9.0.0`）**：
  - 6 批完整交付并经双路独立对抗复审双 **GO（0 P0 / 0 P1）**：`CompareWindow` / `ArchiveComparePage` 单类行数预算彻底解套、10 项静默缺陷全配回归清零、静态 `libarchive` 原生支持 `ZSTD`/`LZ4`、`Compare.com` 终端转发器 + `portable.flag` 零注册表便携模式、全链路 `zh_CN`/`en_US` 双语（`sync_i18n.py --check` 零漏译）、4 卷 22 主题双语离线 `F1` 帮助中心与 GitHub 自动发包流水线；
  - 实测与门禁基线见 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) 与 [Source/release/v9.0.0/TASK_CHECKLIST.md](Source/release/v9.0.0/TASK_CHECKLIST.md)。

---

## 2. 近期收官里程碑：`v9.0.0` — 开源完全体版（已签收发布）

> Batch 1 → 2 → 3 → 4 → 5 → 6 已全部在 `feat/v9.0.0` 按依赖顺序完成验收、双路独立对抗复审双 GO（0 P0 / 0 P1）并完成 L2 清洁封包发版（Tag `v9.0.0`，构建号 `20261229_114745`）；详见 [CHANGELOG.md](CHANGELOG.md) 与 [MILESTONES.md](Source/docs/MILESTONES.md)。

- **[x] Batch 1 · 架构解套、10 项静默 Bug 清零与 `ZSTD`/`LZ4` 支持**：`WindowSessionController`/`ArchiveResultModel`/`ArchiveTreeModel` 拆出解套、10 项静默缺陷全根治配单测、静态 `libarchive` 启用 `ZSTD`/`LZ4`。
- **[x] Batch 2 · BC5 最后 4 块高频日用短板封顶**：表格可视化列规则与孤立行合并、文件夹 Align With/按内容比较/可视化规则/交互式全量同步预览、三方文本差异导航与不重要/替换规则、可选经典菜单栏/39 项核心快捷键/临时只读标签静默关闭。
- **[x] Batch 3 · Windows 专业终端与生态闭环**：纯 Win32 `Compare.com` 控制台转发器、CLI `-h`/`--help`/`-v`/`--version`、安装器用户 `PATH` & `App Paths`、`CompareShellExt.dll` `VERSIONINFO`、`Compare.manifest` UTF-8 同步、`portable.flag` 真零写注册表便携模式。
- **[x] Batch 4 · 全链路中英双语 i18n**：全仓 GUI/内核报错/CLI/ShellExt/HTML 报告/安装器双语化、`compare_en_US.ts` → `.qm`、`sync_i18n.py --check` 零漏译守卫、一键无损重启切语言与中/英 DPI 实窗矩阵。
- **[x] Batch 5 · BC5 级双语离线帮助中心**：单实例非模态窗口、后退/前进/主页/打印、4 卷 22 实操主题 `QTreeView` 目录树 + 全文搜索高亮、弹窗级 `F1` 上下文直达与浅/深自适应。
- **[x] Batch 6 · 产品级开源门面、自动发包与 L2 签收**：150% DPI 图集、中英双语 `README`、`SECURITY.md`/`CONTRIBUTING.md`/Issue & PR 模板、`.github/workflows/release.yml`、Winget/Scoop 清单模板、双路独立对抗复审双 GO 与 L2 清洁发版。

---

## 3. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v9.0.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版（`v8.0.1`、`v9.0.0`），更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
