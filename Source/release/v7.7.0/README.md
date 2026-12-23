# Compare 对比大师 v7.7.0（构建号 `20261223_194500`）

> 里程碑主题：**算法深度版（核心文本引擎四大跃迁：代码块移动检测 2.0 + 核心层真·手工对齐 2.0 + 32 MiB 实时编辑增量局部 Diff 引擎 + 三方合并块内智能消解 · 独立对抗审计 3 P0 / 6 P1 / 6 P2 全部清零 · 全库 409 生产文件 `<= 1,200` 行 · `194/194` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 自检 · `70/70` CTest · `4/4` QmlLint）**

## 核心更新

1. **文本代码块移动检测 2.0（`Source/src/textmovedetect.{h,cpp}`）**：
   - 升级三阶段移动检测引擎：Phase 1 精确子块提取 + Phase 1.5 相邻同向片段合并与边界扩展（根治跨函数单行改写造成的块断裂与编号跳号）+ Phase 2 近似“移动并轻微修改”块 Myers 局部对齐 + 按文档出现顺序紧凑重编 `1..K`；
   - 新增独立语义色角色 `DiffColorRole::Moved`（浅色 `#F2ECFF` / 深色 `#382C4E` 淡紫/薰衣草色系，WCAG ≥ 4.5:1），并接入配置导入导出与设置调色盘；
   - 文本双栏补齐 `Moved` 高亮、中央沟槽 `↕#N` 跳转标记、右键“跳转到对应移动块”（仅在真实移动侧出现）以及 HTML 报告 2.0 移动块样式与统计。
2. **核心层真·手工强制行对齐 2.0（`Source/src/textcomparer.{h,cpp}`）**：
   - 将 `ManualAlignment` 与 `manualAlignmentConflicts()` 下沉至无 UI 核心层作为单一真源，移除旧版 UI 伪对齐后补空白行逻辑（`applyManualAlignments`）；
   - 抽取 `detail::compareSegmentRange()` 实现按锚点/隔离点分段独立 Diff（`AlignLines` / `IsolateLeftLines` / `IsolateRightLines`）；
   - 实现手工对齐与对齐态实时编辑完整共存：增删行及 `Ctrl+Z` 撤销/重做自动联动平移后续锚点行号，并修复占位空行点击被光标吸附回弹的边界缺陷。
3. **大文件实时编辑增量局部 Diff 引擎（`Source/src/textincrementaldiff.{h,cpp}`）**：
   - 新增有状态 `IncrementalDiffSession`，复用核心行归一化、分段 Diff 与移动标注算子，按前后锚定区间仅局部重算受编辑影响窗口，自动重比阈值由 4 MiB 提升至 **32 MiB**，并完整保留 Qt `Ctrl+Z` 撤销栈与未变动区域的行内词级缓存；
   - 新增 120 步随机编辑差异模糊测试（`test_textincrementaldiff`）断言与全量 `compareTextContents` 100% 等价，覆盖跨行 `/*` 词法状态变更回退、CRLF/EOF 无换行符边界、选项切换安全回退，实测 80,000 行（~10 MiB）局部单行编辑重算仅 **7–10 ms**。
4. **三方合并块内智能消解（`Source/src/textmerger_resolve.{h,cpp}`）**：
   - 新增三层确定性消解管线：L1 `zdiff3` 公共前后缀与块内三方锚点拆分（携带跨行词法状态）、L2 严格非重叠词元级同行三方合并（任一侧触及引号/转义/注释定界符或行尾分歧时保守维持冲突，绝不静默误合并）、L3 可选空白让步（默认关闭）；
   - 新增 `SectionSource::AutoMerged`、`TextMergeSummary::autoMergedCount`、`TextMergeSection::resolutionNote` 及 CLI `--text-merge` JSON `autoMergedCount` 字段；
   - 输出窗格新增 `AutoMerged` 紫蓝来源标记、汇总条 `"· 智能合并 N"` 计数、沟槽右键只读消解说明与一键回退，手动编辑自动转 `Manual` 且 `Ctrl+Z` 可还原 `AutoMerged`。
5. **对抗审计与门禁实证**：
   - 独立对抗视角全量审查 4 批次改动并清零全部 3 项 P0、6 项 P1 与 6 项 P2，每项 P0/P1 均固化为无条件回归单测；
   - `gate.ps1 -Mode Full -OffscreenTests`（`70/70` CTest、`4/4` QmlLint、`409` 文件 `<=1200`、`194/194` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检、`Tests_QtAssertion_Floor=3325>=2847`、`Tests_RequireAssertion_Floor=2412>=1674`）、两项核心引擎 `RevertCheck`（`textmerger_resolve.cpp` 与 `textincrementaldiff.cpp` 均运行期单测必红 `8` / 恢复 `0`）、4 项 T1 核心 ASan 内存安全测试与 `_real_samples/` 全量回归（`27/27` 畸形脏样本 + `58/58` 全工作流样本，0 失败）全部通过。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.7.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
