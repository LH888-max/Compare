# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-28 · 当前正式基线：**`v8.0.1`**（构建号 `20261228_224800`，Tag `v8.0.1`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：`v8.0.1` 全局质量清零、全工作流对标 Beyond Compare 5（BC5）与丝滑体验封顶版已于 2026-12-28 全量签收发版；现进入 **`v8.1.0`** 中英双语、开源门面与自动化分发阶段。
- **最高产品北极星**：**全面对标 Beyond Compare 5（BC5）用法、工具栏秩序、会话规则弹窗、全局默认边界、右键与 `F1` 离线帮助——只许向上优化超越，绝不降级**（完整保留结构化三方合并、50 万行 `TableTextArena`、`>64 MiB` `PagedTextPatch` 流式写盘、百 GB 流式二进制、5 万文件 0.32s 枚举与 Apple 浅/深皮肤等代差优势）。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”。
- **当前基线盘点（`v8.0.1`）**：
  - 核心算法、单帧 `O(visible)` 绘制引擎、安全防线、开源合规与全工作流 BC5 交互体验全部达标：全仓 577 `.cpp` `OVER_900_CPP = 0` / 253 `.h` `OVER_300_H = 0`、`19/19` 热路径 0 违规、`GUARD_CF+CETCOMPAT` 零路径泄露、仿 BC5 非模态离线 `F1` 帮助中心、全软件 100% 说人话与 `i18n` 护栏就绪；
  - 75/75 离屏 + 72/72 实窗 CTest + 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿，安装包 `16.01 MiB` / 便携运行目录 `45.44 MiB`。

---

## 2. 当前活跃迭代：`v8.1.0` — 开源公开发布准备版（中英双语 · 开源门面 · 自动化分发）

- **Batch 1 · 中英双语 i18n（基于 `v8.0.1` 预埋 `i18n` 与共享 `app/language` 键一次性切换）**：`Compare.iss` 开放安装语言选择并自动写入共享语言键，主程序/`CompareShellExt.dll`/`F1` 帮助中心按统一键联动，通过 `lupdate` 一键导出 `.ts`/`.qm` + 静态中文防漏扫脚本，扩展 4 窗热切换 DPI Harness 覆盖 **中/英 × 100%/150% DPI × 浅/深色** 零截断；
- **Batch 2 · 产品级开源门面**：基于 150% DPI 真实样本生成高颜值图集（浅/深双拼主图 + 核心工作流截图），重写面向外部用户的中/英 README、竞品对比表与 SmartScreen 说明；
- **Batch 3 · 自动化发包与分发**：补齐 `.github/ISSUE_TEMPLATE/`、`.github/workflows/release.yml`（Tag 自动产安装包 + 便携 ZIP + `SHA256SUMS.txt`）与 Winget / Scoop 清单。

---

## 3. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v8.0.1`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版，更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
