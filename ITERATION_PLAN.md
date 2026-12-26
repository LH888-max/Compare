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
| **`v7.11.0`** | **全面对标超越 BC5 零配置体验、文件夹跨格式与边扫边看、突破 `64 MiB` 超大文本与冷启动加速** | **核心原则：以 Beyond Compare 5 为默认体验与交互参考模板，只能更顺手；去虚留实、不为假想场景过早设计。**<br/>① **Batch 1（文件夹反超 BC5）**：落地统一内容管线 `FileContentPipeline`（文件夹规则比对自动支持 DOCX/PPTX/ODT/RTF/PDF 抽取、JSON/YAML/XML/TOML 结构化归一化、源码词法与外部转换器，严守 A5 隔离）+ 慢盘渐进式“边扫边看”（`onBatch` 33ms 节流）+ 默认折叠一键展开的内联快速预览栏 + `ignoreDstHour=true` / 同步默认安全更新右侧与回收站全链核验 + 优化 17.3 万文件 `--folder-compare` JSON 峰值内存（当前 739 MiB）+ 抽薄 `foldercomparepage.h`（291L → `≤250L`）；<br/>② **Batch 2（12/12 差异地图 + BC5 零配置默认收口）**：补齐文本一键缩略图、三方合并缩略图、图像缩放悬浮 Navigator、三方文件夹合并右侧差异地图条；全部 `SessionRulesDialog` 底部统一「仅当前视图 / 同时设为以后默认」、表格分隔符自动嗅探与智能表头对齐、文本次要差异分层与空白草稿粘贴即比、**修复 `324 MP` 超高分辨率图像 `--image-compare` 超时卡死缺陷**并补齐 `>16 MP` 温和提示、安装器首装可选右键菜单；顺手抽离薄 `*SessionState`、抽薄 `textcomparepage.h`（293L）并清理 `CompareWindow` 历史 QML 遗留胶水（`Q_PROPERTY`/`Q_INVOKABLE`）；<br/>③ **Batch 3（突破 `64 MiB` 超大文本分页虚拟视图）**：`≤64 MiB` 保留原成熟编辑与原子写盘链路零回归；`>64 MiB` 自动切入自研 `QGlyphRun` 恒定低内存双栏流畅滚屏只读画布（64 位偏移分页、行号、差异/行内高亮、地图条跳转、流式查找、选区复制、关标签秒释句柄与预算门禁）；<br/>④ **Batch 4（冷启动提速与可观测性）**：轻量 `--profile-startup` 探针 + 非首屏延迟初始化 + `test_perf_budgets` 冷启动硬预算 + 抽薄 `winhandle.h`（293L）；<br/>⑤ **收官**：`check_refactor_ledger.ps1 -Mode All`（21/21 全清，严守 `≤1,050` 行与 `0` 裸 `delete`）+ Full 门禁 + `RevertCheck` + **T1 MSVC ASan 全量回归** + **双主题 100%/150% DPI 实窗真实样本巡检** + **L2 前置独立对抗审查**（0 P0/0 P1，目标 100% 闭环后再进 L2）。 |
| **`v8.0.0`** | **超大文本就地编辑、百万行表格紧凑存储、三方语义合并与开源国际化扩展** | ① `>64 MiB` 超大文本就地编辑演进与超大表格紧凑 UTF-8 Arena 存储；<br/>② 差异化反超：JSON/YAML/XML/TOML 树级三方结构化语义合并；<br/>③ 按开源实际需求推进英文 **i18n**、Win32 平台层彻底解耦与跨平台/发版代码签名流水线。 |

---

## 3. 历史版本按需查阅（不常驻本文件）

- 如需回顾已发布里程碑（`v5.07–v7.10.0`），按需读取 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)；
- 如需查看 `v6.6–v7.5` 详细批次归档或逐条变更，分别读取 [Source/docs/ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) 与 [CHANGELOG.md](CHANGELOG.md)。

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、[Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
