# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-25 · 当前正式基线：**`v7.7.1`**（构建号 `20261225_132500`，Tag `v7.7.1`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 已发布里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS）。
- **路线**：守住 `C++20 + C（静态开源库）+ Qt 6` 极致轻量本体，依托 A5/A6 物理隔离按 **“算法/架构轨” ↔ “UI/交互轨”** 交替推进，保持 >100 GB 有界流式、零数据损坏与全中文 Apple 桌面体验。

---

## 2. 后续迭代规划（`v7.8.0 → v8.0.0`）

| 版本 | 主攻轨道 | 核心目标 |
| --- | --- | --- |
| **`v7.8.0`** | **格式广度 + 极限性能版（核心层）** | ① 文档/表格补齐 **`.xls`（BIFF8）/ `.pptx` / `.rtf`** 与复杂版面 PDF 优化；<br/>② 文件夹 **50 万+ 小文件极速增量扫描缓存** + **NTFS 软/硬链接与属性精细对比**。 |
| **`v7.9.0`** | **高阶交互与视觉补完版（UI 层）** | ① 补齐剩余 5 个工作流页 `EmptyStateOverlay` 等视觉统一；<br/>② 文本双栏 **代码缩略地图（Minimap）** 与多光标/列选编辑；<br/>③ 主窗口 **多标签左右分屏**、自定义工具栏、图像 **R/G/B/A 独立通道差异视图** 与 120Hz/Win11 Sparse MSIX 打磨。 |
| **`v8.0.0`** | **工程化与跨平台基座版** | ① 持续性能回归看门狗与发版自动化签名流水线；<br/>② 基于纯净无 UI 核心层评估向 macOS / Linux 扩展。 |

---

## 3. 历史版本按需查阅（不常驻本文件）

- 如需回顾已发布里程碑（`v5.07–v7.7.1`），按需读取 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)；
- 如需查看 `v6.6–v7.5` 详细批次归档或逐条变更，分别读取 [Source/docs/ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) 与 [CHANGELOG.md](CHANGELOG.md)。

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、[Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
