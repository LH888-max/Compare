# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-28 · 当前正式基线：**`v8.0.0`**（构建号 `20261228_074000`，Tag `v8.0.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：**软件本体已于 `v8.0.0` 完成全面打磨（零临红线、BC5 高频封顶、代差双引擎、魔鬼边界 52 轮实窗零泄漏与双路独立对抗审查 0 P0 / 0 P1），下一阶段进入 `v8.1.0` 中英双语、产品级开源门面与自动化分发流水线**。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”。
- **当前基线盘点（`v8.0.0` 已发布）**：
  - **已全面持平并局部形成代差优势**：全仓 569 `.cpp` `OVER_900_CPP = 0`；BC5 全套高频微操封顶；多文档 YAML + 树级三方结构化语义合并（JSON/YAML/XML/TOML/INI）与 `git mergetool`；50 万行表格 `TableTextArena`（`97.34 MiB` / `0.065 ms/帧`）；`>64 MiB` 分页虚拟文本 `PagedTextPatch` 逐块采纳与后台流式原子写盘；原生 ZIP64 写回与 `>64 MP` 图像流式翻转/180°；52 轮大标签实窗零泄漏（GDI `23→23` / 句柄 `833→834` / 存活堆 `13.27→13.67 MiB`）与 15.92 MiB 单文件安装器。

---

## 2. 后续迭代规划（`v8.1.0`）

> `v8.0.0`（Batch 1–4）已全部交付并完成 L2 正式发版，详见 [CHANGELOG.md](CHANGELOG.md) 与 [Source/release/v8.0.0/README.md](Source/release/v8.0.0/README.md)。

### `v8.1.0` — 开源公开发布准备版（下一里程碑）

> **主攻目标**：在软件本身达到“极佳且无明显问题”后，一次性补齐中英双语、开源门面与自动化分发流水线（3 Batch）。

- **Batch 1 · 中英双语 i18n**：全仓 UI 迁移 Qt `tr()` + `.ts/.qm` + 静态中文防漏扫脚本，扩展 4 窗热切换 DPI Harness 自动覆盖 **中/英 × 100%/150% DPI × 浅/深色** 零截断验收；
- **Batch 2 · 产品级开源门面**：基于 150% DPI 真实样本生成高颜值图集（浅/深双拼主图 + 核心工作流截图），重写面向外部用户的中/英 README、竞品对比表与 SmartScreen 说明；
- **Batch 3 · 自动化发包与分发**：补齐 `.github/ISSUE_TEMPLATE/`、`.github/workflows/release.yml`（Tag 自动产安装包 + 便携 ZIP + `SHA256SUMS.txt`）与 Winget / Scoop 清单，保持 Win32 底层整洁边界（仅在外部社区有真实需求与 CI 条件时再评估跨平台）。

---

## 3. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v7.11.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版，更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（并清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
