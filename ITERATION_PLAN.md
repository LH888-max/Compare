# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-27 · 当前正式基线：**`v7.11.0`**（构建号 `20261227_191500`，Tag `v7.11.0`；极速工具链基线 `ee2361e`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：**先将软件本身打磨至极高稳健度、零细节破绽、核心体验全面持平并局部超越 Beyond Compare 5，再推进对外开源门面、双语化与社区发布**。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”；因此将原 `v7.12` 瘦身/除刺/压测与高重叠的 `v8.0.0` 合一推进，待核心能力定型后再在 `v8.1.0` 一次性收口双语化与开源门面。
- **当前基线盘点（`v7.11.0` + 极速工具链）**：
  - **已持平或反超 BC5**：120Hz `O(visible)` 渲染、173k 文件流式对比（`130.2 MiB / 3.54s`）、`324 MP` 图像分条流式比对、`>64 MiB` 分页虚拟文本画布、12/12 差异地图、12 套静态开源库原生格式广度、纯 Apple 视觉与 15.83 MiB 轻量化；且工具链验证环已压进秒级（2,197+68 样本 `20.6s`、52 实窗 `79.9s`、Full 门禁 `1m 22s`）。
  - **剩余短板与反超空间**：① 12 个核心 `.cpp` 贴近 `1,050` 行红线及少量过时文案/小断口；② BC5 最后 10% 高频微操（文件夹快滤/仅展差异/显性快照/归档树操作、表格列头右键直配规则、文本框选标不重要/仅差异行替换）；③ 规模天花板与代差壁垒（百万行表格 UTF-8 Arena、`>64 MiB` 大文本可写、JSON/YAML/XML/TOML 树级三方结构化语义合并）；④ 长时开关标签内存/GDI/句柄零泄漏与魔鬼边界压测。

---

## 2. 后续迭代规划（`v8.0.0 → v8.1.0`）

### `v8.0.0` — 架构瘦身、BC5 高频封顶、代差双引擎与魔鬼边界终极稳健版（4 Batch）

> **主攻目标**：把“临红线文件瘦身 + 除刺 + BC5 高频微操 + 树级三方语义合并 + 大表 Arena/大文本可写 + 魔鬼压测”一次整合进一个完整高价值大版本，零返工、一次 L2 交付无短板成品。

| 批次 | 主题与核心交付 | 验收门槛 |
| --- | --- | --- |
| **Batch 1** | **临红线瘦身 + 除刺 + BC5 高频微操封顶**<br/>① 将 12 个 `1,001–1,048L` 核心 `.cpp`（`document_extractor_pdf_layout.cpp`、`executablecomparer.cpp`、`textcomparepage.cpp`、`textmergevisualcontroller.cpp`、`filecomparer.cpp`、`textmerger.cpp`、`textcomparer_reader.cpp`、`imagecomparer.cpp`、`mediacomparer.cpp`、`binarywidgets.cpp`、`mediacomparer_mp4.cpp`、`tablesheetcoordinator.cpp`）高内聚拆至 `≤ 850L`（严禁 `*_ops.cpp` 假拆）并补齐剩余 `*SessionState`；<br/>② 逐页清零过期文案与小断点（如 [windowmenuactionbinder.cpp](Source/ui/shell/windowmenuactionbinder.cpp) 归档“只读”描述、快照局部交互短板）；<br/>③ **BC5 高频顺手体验封顶**：文件夹右键一键排除扩展名/文件名/目录、一键仅展差异目录、目录快照显性工作流、树内展开归档顺滑操作；表格列头右键直配键列/忽略/不重要/容差；文本“框选一键标为不重要差异”与“仅在差异行内查找替换”。 | 全仓无 `> 900L` 业务 `.cpp`；新增 `test_ux_contracts` 断言；`dev.ps1 -Affected`、`check_refactor_ledger.ps1 -Mode All` 与 `test_dpi_real_samples.ps1 -Full`（52/52）全绿。 |
| **Batch 2** | **代差壁垒 #1：树级三方结构化语义合并（JSON / YAML 含多文档 / XML / TOML）**<br/>一次性补齐多文档 YAML（`---`）树形语义视图，并基于现有静态解析与注释/格式保留回写底座，落地键序无关、数组智能匹配、格式化噪音免疫的树级 3-Way Merge 引擎；打通三方合并 UI 树节点级采纳与 CLI / `git mergetool` 一键集成。 | 经 `--cli-batch-stdin` 14 并发常驻池跑通数百组真实与畸形三方配置合并矩阵；写盘四重不变量 100% 守护。 |
| **Batch 3** | **代差壁垒 #2：百万行表格 UTF-8 Arena + `>64 MiB` 大文本流式采纳写盘**<br/>① 重构 `TableDifference` 告别每行多份 `QStringList`，改用紧凑 UTF-8 字节池 + 偏移索引，50 万–200 万行 CSV 峰值内存压低 **60%–80%**，保持 `< 3 ms/帧`；<br/>② 为 `>64 MiB` 分页虚拟文本画布引入轻量 Patch/Piece 补丁层，支持逐差异块左↔右采纳与流式原子写盘（不把百兆文件塞进 `QPlainTextDocument`）；<br/>③ 产品化 `--cli-batch-stdin` 高速管道协议（补 `--cli-help` 文档与稳定契约），并收口 ZIP64 写回评估与超大图像单侧变换友好降级。 | `test_perf_budgets` 新增表格内存与大文本采纳预算；`test_real_samples.ps1 -Large` 与 T1 ASan 全绿。 |
| **Batch 4** | **魔鬼边界终极压测 & L2 发版收官**<br/>对全量新旧引擎统一新增并跑通持久压测套件：① 同窗连续开合 50 次大目录/大文本/大表格/大图标签，断言进程内存、Win32 **GDI/USER 对象数**与 **OS 文件句柄数**严格回落零泄漏；② 比对/同步中途高频连按 `F5`/取消/关标签/拖入覆盖竞态零崩溃零残文件；③ `>260` 字符超长路径 + 生僻 Unicode/Emoji + 独占锁文件 + 只读/无权限目录 + 损坏符号链接环全保护；④ 跑通 `run_corpus_stress.ps1` + T1 ASan + 前置独立对抗审查（`0 P0 / 0 P1`）+ 完整 L2 发版。 | 全套魔鬼边界零泄漏零崩溃；Full 门禁、`RevertCheck`、2,197+68 样本、21 大样本、52 实窗与独立对抗审查 GO。 |

---

### `v8.1.0` — 开源公开发布准备版（待 `v8.0.0` 打磨满意后启动）

> **主攻目标**：在软件本身达到“极佳且无明显问题”后，一次性补齐中英双语、开源门面与自动化分发流水线（3 Batch）。

- **Batch 1 · 中英双语 i18n**：全仓 UI 迁移 Qt `tr()` + `.ts/.qm` + 静态中文防漏扫脚本，扩展 4 窗热切换 DPI Harness 自动覆盖 **中/英 × 100%/150% DPI × 浅/深色** 零截断验收；
- **Batch 2 · 产品级开源门面**：基于 150% DPI 真实样本生成高颜值图集（浅/深双拼主图 + 核心工作流截图），重写面向外部用户的中/英 README、竞品对比表与 SmartScreen 说明；
- **Batch 3 · 自动化发包与分发**：补齐 `.github/ISSUE_TEMPLATE/`、`.github/workflows/release.yml`（Tag 自动产安装包 + 便携 ZIP + `SHA256SUMS.txt`）与 Winget / Scoop 清单，保持 Win32 底层整洁边界（仅在外部社区有真实需求与 CI 条件时再评估跨平台）。

---

## 3. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v7.11.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版，更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（并清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
