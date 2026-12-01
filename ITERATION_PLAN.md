# Compare 长期迭代计划

更新日期：2026-12-01 · 当前正式基线：**V5.2**（`Final_Releases/V5.02_20261201_171500`，现代 Fluent UI / 深浅双主题 + 精简运行树 + 单文件安装包已发布）。

历史完整计划与原始日志已归档：[HISTORY_ITERATION_PLAN_20261129.md](Source/docs/iterations/HISTORY_ITERATION_PLAN_20261129.md)。

## 1. 产品目标与边界

- **目标**：先做到原 Beyond Compare 用户打开即可零学习完成本地比较、合并与同步；再以真实上百 GB 文件能力、更低内存、更快扫描与任务恢复实现超越。
- **范围**：聚焦本地文件、文件夹、表格、图片、归档、注册表导出、PE/版本、媒体标签、合并与同步；**不做**远程、FTP/SFTP/WebDAV、VFS、云存储和 VCS。
- **实现**：干净实现，自有代码与资源；流程门禁（L1 日常迭代 / L2 里程碑发布）以 [AGENTS.md](AGENTS.md) 为准，常规任务单回合推进，高风险架构变更先规划再执行。

## 2. 路线与当前进度

架构依据：[ARCHITECTURE_DIRECTION_20261014.md](Source/docs/ARCHITECTURE_DIRECTION_20261014.md) · 对标矩阵：[BEYOND_COMPARE_PARITY.md](Source/BEYOND_COMPARE_PARITY.md)

| 阶段 / 里程碑 | 主目标 | 门禁 | 状态 | 备注 |
| --- | --- | --- | --- | --- |
| A0–A3（V4.01） | 基线收口 + Binary/Hex Shell、任务层、有界结果 | L2 | 已发布 | `V4.01_20261015_000000` |
| A4 Text（V4.02） | Text 页面迁移 | L2 | 已发布 | `V4.02_20261129_192657` |
| A4 Folder（V5.0） | Folder 页面迁移 + 审查与反馈修复 | L2 | 已发布 | `V5.00_20261129_224114` |
| **A4-1 Table** | Table 页面迁入统一 Shell/Task/Result | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 7/7 通过 |
| **A4-2 只读查看器** | `Picture`/`Archive`/`PE`/`Media`/`Registry` 迁入统一 Shell/Task | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 UiTest 6/6 & WidgetTest 通过 |
| **A4-3 三方工作流** | `Text Merge`、`Folder Merge` 迁入统一 Shell/Task | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 UiTest 7/7、MergeDialog & WidgetTest 通过 |
| **发布 V5.1** | A4 全工作流迁移收口 | **L2** | 已发布 | `V5.01_20261201_074415`（已打 Tag `v5.01`） |
| **发布 V5.2** | 2026 现代 Fluent UI（浅/深双主题 + Win32 DWM 标题栏 + `Qt6::Svg` 矢量图标 + 现代 QML 主页）+ 精简运行树 + Inno Setup 6 单文件安装包 | **L2** | 已发布 | `V5.02_20261201_171500`（当前基线，已打 Tag `v5.02`；安装包 `Compare_V5.2_Setup_x64.exe` 约 48.6 MB） |
| **F1a-1 剪贴板比较** | 剪贴板直接比较（主页入口、新建菜单、左右/智能粘贴、文件+剪贴板混比、交换、另存与实时规则重比） | L1 | 已完成 (L1) | 47/47 CTest + QML lint + 100%/150% 实窗 `UiTest` 8/8 通过 |
| **F1a-2 三大对齐算法** | Standard（接近匹配）/ Myers O(ND) / Patience Diff / 不对齐 + 歪斜容差 + 绝不对齐差异行 + 规则面板/会话/CLI | L1 | 已完成 (L1) | 47/47 CTest + 100% 实窗 55/55 + 150% 实窗 8/8 通过 |
| **F1a-3 规则与不重要差异** | 行首/行中/行尾空白、换行符、注释、自定义正则、不重要差异蓝色着色与工具栏一键忽略过滤 | L1 | 已完成 (L1) | 47/47 CTest + 100% 实窗 55/55 + 150% 实窗 8/8 通过 |
| **F1a-4 三方合并手工对齐** | `Text Merge` 左侧/右侧到基准手工锚定对齐、撤销/清空与重算冲突 + 注释规则复用 | L1 | 已完成 (L1) | `test_textmerger` + 100%/150% `test_textmergedialog` + 150% `UiTest` 8/8 通过 |
| **发布 V5.3** | F1a 文本比较与合并高频能力里程碑（剪贴板比较、三大对齐算法、精细规则与不重要差异、三方合并手工对齐） | **L2** | **进行中** | 执行完整 L2 门禁并封包 `Compare_V5.3_Setup_x64.exe` |
| **A5 + A6** | CMake 分层与兼容层清退 + 零学习总验收 + 本机性能基线（4 GB / 5 万文件） | L1→L2 | 规划中 | V5.3 后收口架构清退与本机性能基线 |
| **F2a 文件夹与多归档** | 目录树批处理、批量重命名、HTML 报告；多格式归档（7z/RAR/TAR/GZ）**只读**原地展开 | L1×N → L2 | 规划中 | 选型 `libarchive`(BSD) 或动态 `7z.dll`(LGPL+unRAR 仅读) |
| **F3a 表格与图片** | XLSX 多工作表读取、多表 HTML、`Picture` 像素详情/忽略色、打印总线 | L1×N → L2 | 规划中 | 聚焦 BC5 高频升级点 |
| **F4 桌面体验** | 多窗口、自定义字体/颜色/快捷键；Win11 顶层右键（`IExplorerCommand`） | L1×N → L2 | 规划中 | `IExplorerCommand` 需以安装器 + 受信任代码签名 / Sparse Package 为前置 |
| **Backlog（按需）** | 突破 64 MiB 文本编辑、选择级合并、`Text Patch`、`Registry` 本地 Hive、符号链接/ACL/字节级断点续传、XLSX 公式/写回、ZIP/7z 归档写回 | 按需立项 | 挂起 | 仅在真实需求明确且不拖慢主线时单独立项 |
| **超越实测** | 客户目标机真实 100 GB / 300 GB（非稀疏）串行 A/B、200% 大窗/Explorer 拖放、真人 5 秒迁移复核 | 现场实测 | 待真机数据 | V5.1/V5.2 后可与 F 并行 |

## 3. 验收与查证要点

- **查证顺序**：Beyond Compare 官方 [Gallery](https://www.scootersoftware.com/home/gallery) / [Feature List](https://www.scootersoftware.com/kb/feature_compare) / 帮助 → 已有 REA 文档（`Source/docs/research/`）→ Qt 6.8 与 Windows 官方文档 → 必要时小范围定向 REA 取证（不进入产品构建依赖）。
- **版本纪律**：每个 L1 目标验收通过后即刻 Git 提交并更新本表；每个 L2 里程碑发布后打 Git Tag，避免跨多轮堆积未提交变更。
- **界面底线**：菜单与快捷键一致、工作台不挤占正文、`760×520` 到最大化连续缩放不重叠、耗时任务实时进度可取消、100%/150% 实窗验证通过。
- **A6 零学习 8 项任务**（完成率 100%、关键命令无需口头提示、首次寻找中位时间 ≤ 5 秒）：新建/恢复文件夹比较 → 过滤展开打开差异文件 → 差异导航/复制/刷新 → 文本比较/编辑保存 → 三方文本合并 → 二进制跳转/搜索/编辑/报告 → 文件夹同步预览执行 → 工作区保存与恢复。
- **大文件与性能口径**：每个 L2 里程碑补充本机中规模基线（固定 4 GB 非稀疏文件与 5 万小文件目录，记录吞吐、峰值 Private Bytes 与取消延迟）以防架构重构退化；本机不建真实 100/300 GB 样本，不用稀疏文件或小文件外推，严格区分 `本机回归通过`、`已具备客户验证条件`、`客户真实大文件验证通过`。
