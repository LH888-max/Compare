# A0 版本基线与 Markdown 文档收口计划

计划编号：A0-BASELINE-DOCS-20261014  
规划日期：2026-10-14  
状态：`implemented`，A0 文档执行回合已完成。  
性质：文档和证据基线回合，不修改生产代码。

## 1. 唯一主目标

把当前项目的版本状态、迭代状态、架构依据和历史资料统一成一个可被下一轮执行直接读取的基线：

```text
当前 Git 基线
      ▼
当前开发阶段 / 当前候选状态
      ▼
ITERATION_PLAN.md
      ▼
ARCHITECTURE_DIRECTION_20261014.md
      ▼
单轮主记录和执行证据
```

A0 完成后，任何 Markdown 或发布材料都不能同时把同一版本写成“实施中”“候选”“正式发布”和“已完成”。

## 2. 当前已确认事实

- 当前 Git 基线为 `425ff51`，分支为 `iteration/v4.02-input-session-parity`，与 `main/origin/main` 同提交。
- 代码合并了 V4.01 路径输入与视觉修复；当前没有 V4.02 生产代码提交。
- `Source/docs/V4.02_INPUT_SESSION_PARITY_PLAN.md` 尚未跟踪，且其中部分目标与 V4.01 已落地行为重复。
- 执行前 `Final_Releases/LATEST.txt` 指向 V4.01 目录，但该目录的 `BUILD_INFO.txt` 仍为 candidate/FormalAudit not-run，任务清单仍有未完成项；该指针已按已有正式证据恢复到 `V3.99_20260915_000000`。
- 根 README、Source README、根迭代计划和 V4.01/V4.02 状态文档的版本指向不一致。

这些事实来自当前工作树和历史文件审查；没有把历史测试日志当作本轮重新验证。

## 3. 允许修改范围

执行回合可以修改：

- `README.md`：当前开发/候选状态和产品目标快照；
- `Source/README.md`：源码基线和维护入口；
- `ITERATION_PLAN.md`：当前阶段、主路线和文档优先级；
- `Source/docs/ARCHITECTURE_DIRECTION_20261014.md`：必要的状态和链接修正；
- `Source/docs/V4.01_PATH_DRAG_STATUS.md`、`Source/docs/V4.02_INPUT_SESSION_PARITY_PLAN.md`：标记历史/重复/待执行状态并链接新的 A0/A1 计划；
- `Source/docs/iterations/` 下的 A0/A1 计划状态和偏差记录。

## 4. 明确不修改的内容

- 不修改 `Source/src`、`Source/CMakeLists.txt` 和测试实现；
- 不改变 `Final_Releases/LATEST.txt`，除非正式发布门禁已有独立、可复核的通过证据；
- 不把历史候选包改写成正式包；
- 不删除历史研究文档和历史正式目录；
- 不在 A0 顺便实现拖放、Shell、任务或结果存储功能。

## 5. 文档状态规则

当前状态只能使用以下含义：

| 状态 | 含义 |
| --- | --- |
| `historical` | 历史研究或历史版本资料，只作背景，不作为当前计划依据 |
| `draft` | 讨论中，目标和范围尚未冻结 |
| `planned` | 计划、边界和验收已经冻结，可以进入执行回合 |
| `executing` | 正在按计划修改和验证 |
| `implemented` | 代码和专项验收完成，尚未形成正式发布 |
| `candidate` | 已生成候选包，但 FormalAudit 或材料复核仍未完成 |
| `released` | 全部正式发布门禁和材料一致性通过 |
| `blocked` | 有明确外部阻塞，已停止依赖该阻塞的下游工作 |

## 6. 验收矩阵

| 编号 | 验收内容 | 通过证据 |
| --- | --- | --- |
| A0-DOC-01 | 根 README、Source README、ITERATION_PLAN 只描述同一个当前基线和下一目标 | 文档逐项核对 |
| A0-DOC-02 | 架构方向、GUI 研究、A0/A1 计划之间的链接有效且职责不重复 | Markdown 链接和标题检查 |
| A0-DOC-03 | V4.01/V4.02 文档明确区分历史、候选、计划和已实现行为 | 状态表和差异审查 |
| A0-DOC-04 | `LATEST.txt`、正式目录和候选状态不被文档收口过程擅自改写 | Git diff + 发布目录审查 |
| A0-DOC-05 | 计划记录包含唯一目标、允许修改、禁止修改、验收矩阵和停止条件 | A0/A1 计划审查 |
| A0-DOC-06 | 工作树没有生产代码、测试代码或 CMake 变化 | `git status`/`git diff --name-only` |
| A0-DOC-07 | 文档没有把历史 CTest、FormalAudit 或客户大文件验证写成本轮新证据 | 证据边界复核 |

## 7. 执行顺序

1. 执行前记录 Git 基线和当前工作树；
2. 按 A0-DOC-01 到 A0-DOC-07 逐份核对并做最小文档修改；
3. 对重复的 V4.02 输入计划标记处理结论，不复制一套新的相同计划；
4. 检查所有链接、状态词和版本号；
5. 运行 `git diff --check`，确认没有生产代码和测试代码变化；
6. 回填实际证据并把本计划状态改为 `implemented` 或 `blocked`；
7. A0 完成后，才允许执行 [A1_BINARY_SHELL_PLAN_20261014.md](D:/software/BinaryFileComparer_Releases/Source/docs/iterations/A1_BINARY_SHELL_PLAN_20261014.md)。

## 8. 停止条件

- 发现发布目录的实际状态无法由现有证据确认；
- 需要重新构建、重新打包或重新执行 FormalAudit 才能判断状态；
- 发现 README 与正式包版本必须同步更新但没有正式证据；
- 需要修改生产代码才能解释文档矛盾。

遇到这些情况只记录阻塞，不修改发布结论；后续另开执行计划。

## 9. 实际执行证据（2026-10-14）

- A0-DOC-01：根 `README.md`、`Source/README.md` 和 `ITERATION_PLAN.md` 统一描述正式基线 `V3.99_20260915_000000`、候选 `V4.01_20260910_130000` 和下一执行目标 A1。
- A0-DOC-02：架构方向、GUI 研究、A0 计划和 A1 计划均存在，职责和入口已在 Markdown 中互相引用；旧架构文档保留并标为历史依据。
- A0-DOC-03：V4.01 路径状态改为历史候选，V4.02 输入计划改为已被 A0/A1 路线取代的历史计划；未完成项仍保留未勾选。
- A0-DOC-04：`Final_Releases/LATEST.txt` 已指向 `Final_Releases/V3.99_20260915_000000`；该目录 `BUILD_INFO.txt` 的 `Release-Status: released` 和 `Formal-Audit: PASS` 是本次唯一使用的正式发布证据。V4.01 候选目录未改写。
- A0-DOC-05：本记录和 A1 计划包含唯一目标、假设/不变语义、允许与禁止范围、验收矩阵、停止条件和退出条件。
- A0-DOC-06：本轮没有修改 `Source/src`、测试实现或 CMake；`git status` 仅显示 Markdown/研究/迭代记录变更以及本轮新建文档。
- A0-DOC-07：没有把历史 CTest、FormalAudit、客户大文件或 V4.01 候选材料写成本轮新测试证据；本轮只做文档和发布指针一致性修正。

退出结论：A0 已达到 `implemented`，可以进入 A1 执行回合。A1 仍为 `planned`，本轮没有开始代码实现、构建、测试、打包或正式发布。
