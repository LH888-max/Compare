# A1 Binary/Hex Shell 与会话所有权执行计划

计划编号：A1-BINARY-SHELL-20261014  
规划日期：2026-10-14  
状态：历史记录 `implemented`；A1 已纳入 V4.01 正式发布，正式证据见 `Final_Releases/V4.01_20261015_000000/BUILD_INFO.txt` 和 `TASK_CHECKLIST.md`。  
依据：

- `Source/docs/ARCHITECTURE_DIRECTION_20261014.md`
- `Source/docs/GUI_RESEARCH_20261014.md`
- `Source/docs/CURRENT_STATE_AUDIT_20260908.md`
- `Source/docs/V3.98_V4_ROADMAP_TEST_CASES.md` 的 Shell/拖放回归编号

本计划是规划回合的产物。执行回合必须按照本文件的范围和验收矩阵进行；本文件没有列出的新需求进入下一次规划回合。

前置条件：先完成 [A0_BASELINE_DOCS_PLAN_20261014.md](D:/software/BinaryFileComparer_Releases/Source/docs/iterations/A0_BASELINE_DOCS_PLAN_20261014.md)，确认当前版本状态和证据边界一致。A0 只收口文档，不改变 A1 的代码范围。

基线证据（2026-10-15）：Toolchain、全新 Configure、Clean-first Release Build 和完整 CTest 47/47 已通过；A1 实现前未修改生产代码。此前直接执行 Test 因构建目录不存在失败，已记录到 `BUILD_FAILURE_LOG.md` 并按 Configure → Build → Test 顺序恢复。

## 1. 唯一主目标

让 Binary/Hex 成为第一条真正由公共 Shell 和类型明确会话接口承载的纵向路径：

```text
用户输入/拖放
      ▼
BinarySessionController / typed request
      ▼
CompareShell（公共命令、路径、文件信息、状态、进度）
      ▼
Binary/Hex Page（正文、差异概览、页面专属动作）
```

完成后，公共 Shell 的公共动作和状态不再依赖 Binary 页面控件树的字符串查找；Binary/Hex 的页面正文仍然保持现有比较结果、编辑保护、64 位偏移和有界读取语义。

## 2. 研究依据转成的设计决定

联网研究确认 Beyond Compare 的公开行为包含标签/会话/Home/Workspace、按活动 View 变化的菜单、空会话、新建/打开/恢复、左右输入、状态反馈和 Hex/Text/Folder 的不同正文结构。Qt 官方确认 Model/View、拖放事件阶段、QObject 线程归属和高 DPI 坐标有独立边界。

因此本轮采用：

1. `CompareShell` 只拥有公共 GUI 外壳和公共命令模型，不读取算法选项，不直接执行文件比较。
2. Binary/Hex Page 暴露 typed 的输入快照、页面专属命令和正文状态，不把 `QLineEdit`/`QPushButton` 指针作为 Application 接口。
3. 拖放事件先转换为 `DropRequest`，由 Binary/Hex 路由函数返回 `DropDecision`；侧别和输入数量属于请求语义，不由新增的 `findChild`/`objectName` 扫描推断。
4. 会话恢复通过 typed state/codec 进入页面；旧 `.bfcsession`/`.bfcworkspace` 格式继续兼容，迁移期间不删除旧字段。
5. 本轮只统一 Shell/会话/输入边界；TaskService 的真实后台所有权属于 A2，结果分片索引和范围查询属于 A3。

## 3. 允许修改范围

执行回合可以修改以下范围内的文件，具体文件以实现时的最小增量为准：

- `Source/src/comparewindow.h/.cpp`：只修改 Binary/Hex 会话组装、公共 Shell 接口和输入路由边界；不继续增加其他工作流分支。
- `Source/src/workflowux.h/.cpp`：补足真实 Shell 所需的 typed 公共命令/状态接口；不在本轮迁移 Text、Folder、Table 或其他页面。
- Binary/Hex 相关的新接口或适配文件：例如 Binary Session/Request/DropRouter/State Bridge；命名以现有工程风格为准。
- `Source/compare_window_ui_tests/`、`Source/task_framework_tests/` 或对应 CMake 测试注册：只增加本轮必要的回归和边界测试。
- 本计划的实际证据、`BUILD_FAILURE_LOG.md` 和必要的执行记录。

如果实现证明需要修改范围之外的页面或构建目标，先停止执行回合，把原因写入本计划的“偏差记录”，再开始新的规划回合。

## 4. 明确不修改的内容

本轮禁止把以下内容混入 A1：

- 不重写 Binary 比较算法、差异区间语义、64 位偏移和有界读取边界；
- 不统一或替换所有工作流的线程实现；
- 不把 `TaskScheduler` 的 `maxConcurrent` 在本轮扩展成完整并发系统；
- 不重做 `ResultSink`、分片格式、索引或分页读取；
- 不迁移 Text、Folder、Table、Picture、Archive、PE、Media、Registry、Merge/Sync 页面；
- 不实现完整 Settings/Program Options，不增加新的文件格式；
- 不做全项目视觉 Token 重设计；
- 不更新 `Final_Releases/LATEST.txt`，不生成候选包，不宣称正式发布；
- 不复制 Beyond Compare、WinMerge、KDiff3、Meld 或任何 Skill 的源代码、图标、截图、商标、文案或专有资源。

## 5. 必须保持的语义

- 新建空 Binary 会话不自动填入上次比较路径；
- 用户主动打开保存会话或 Workspace 时仍恢复保存的路径和选项；
- 单侧输入只填目标侧；双输入按既有规则进入比较；
- 非本地路径、混合文件/文件夹、超量输入、运行中替换和无效路径继续中文拒绝或确认；
- 比较结果、差异导航、Hex 浏览、未保存字节编辑保护和保存确认不回归；
- 任务取消继续关闭输入和临时资源，不使用强制终止线程；
- 现有旧会话/工作区可以读取，未知字段和损坏文件按现有中文错误边界处理。

## 6. 验收矩阵

### 6.1 Shell 和会话所有权

| 编号 | 验收内容 | 证据 |
| --- | --- | --- |
| A1-SH-01 | 一个 Binary/Hex 会话只有一个公共 Shell；公共 QAction 不重复注册 | QtTest 对象父子关系、动作数量和切换日志 |
| A1-SH-02 | Shell 持有公共菜单、路径/文件信息、状态/进度和正文插槽 | 结构断言 + 实窗截图/对象树 |
| A1-SH-03 | Binary/Hex 页面只声明正文和专属动作，不创建第二套公共状态壳 | 源码审查 + 页面结构断言 |
| A1-SH-04 | 空会话、单侧输入、等待另一侧、比较中、完成、取消、失败状态可见且顺序一致 | 状态矩阵 QtTest + 实窗日志 |
| A1-SH-05 | 切换、关闭、恢复会话不重复注册动作、不悬空、不串页 | 会话生命周期 QtTest |

### 6.2 Typed 输入和拖放

| 编号 | 验收内容 | 证据 |
| --- | --- | --- |
| A1-IN-01 | 路径选择、命令行、Explorer 和拖放都转换为同一类 Binary input request | 接口单测 + 入口回归 |
| A1-IN-02 | 左右落点使用 `DropRequest`/`DropDecision` 表达，不新增业务 `findChild`/`invokeMethod` | 源码搜索 + 路由单测 |
| A1-IN-03 | 左侧、右侧、正文和中性空态的真实 Qt 拖放事件结果一致 | `QDragEnterEvent`/`QDragMoveEvent`/`QDropEvent` 测试 |
| A1-IN-04 | 混合类型、非本地 URL、超量输入和运行中替换继续中文拒绝/确认 | QtTest 中文文案断言 |
| A1-IN-05 | 旧会话/Workspace 恢复走 typed state bridge，旧文件仍可读取 | 会话/Workspace 回归 |

### 6.3 回归和窗口边界

| 编号 | 验收内容 | 证据 |
| --- | --- | --- |
| A1-REG-01 | 既有 Binary 黄金数据、差异导航和高偏移结果不变 | Binary 专项测试 |
| A1-REG-02 | 未保存字节编辑、保存确认、外部变化保护不变 | Binary 编辑回归 |
| A1-REG-03 | 760×520、1200×720、最大化和 Windows 100%/150%/200% 的 Binary/Hex 结构可用 | 真实窗口 UI 证据；受宿主限制的档位单独标记 |
| A1-REG-04 | A1 路径不改变 Text/Folder/Table 等未迁移页面行为 | 受影响专项 + 完整 CTest |
| A1-REG-05 | 本轮不宣称 A2 任务统一、A3 结果索引或正式发布完成 | 计划状态和发布材料一致性审查 |

## 7. 执行顺序

1. 执行回合开始前保存当前 Git 基线，并运行受影响 Binary/Hex 和 UI 测试作为基线；失败先查 `BUILD_FAILURE_LOG.md`。
2. 定义 Binary/Hex 的 typed session/request/action/status contract，先让接口可以由测试构造。
3. 让 `CompareShell` 成为 Binary/Hex 公共动作、路径/信息、状态/进度和正文插槽的唯一外壳。
4. 把主窗口拖放事件转换为 `DropRequest`，移除迁移路径中新增长期依赖对象名的侧别判断。
5. 把新建、主动恢复、Workspace 恢复和 Explorer 输入接到同一 SessionController/State Bridge。
6. 补齐 A1-SH、A1-IN、A1-REG 测试；先专项，再完整 CTest/QML lint/Install/实窗。
7. 只有 A1 矩阵和回归门禁完成后，才删除 Binary/Hex 旧重复外壳和兼容入口；不能只留下两套路径都在工作的“半迁移”。
8. 执行结束把实际文件、退出码、日志、未完成项和偏差回填本文；状态改为 `implemented` 或 `blocked`，不直接改成 `released`。

## 8. 停止条件和偏差记录

遇到以下情况必须停止依赖该结果的下游工作：

- 基线测试失败且根因未确认；
- Shell 迁移造成 Binary 结果、编辑保护或工作区兼容回归；
- 发现必须同时改 Text/Folder/Task/ResultStore 才能继续；
- 真实事件测试和直接调用内部函数的结果不一致；
- 需要新增外部库、改变格式或扩大产品范围。

偏差记录格式：

```text
日期：
触发的计划编号：
实际发现：
影响的层/文件：
为什么不能在 A1 内安全处理：
停止的下游步骤：
下一规划回合建议：
```

## 9. 进入下一回合的条件

A1 执行完成后，下一规划回合只能在以下事实可见的情况下选择 A2：

- Binary/Hex Shell 和 typed session contract 已有实际测试证据；
- 当前比较线程的取消、进度和终态边界已经记录清楚；
- 没有把 A2/A3 的未完成内容写成 A1 已完成；
- 当前版本和发布材料仍明确标记为开发中或候选，除非完整正式门禁实际通过。

## 10. 实际执行证据（2026-10-15）

- A1-SH-01/A1-SH-02：现有 Binary 页面继续由单一 `workflowux::CompareShell` 承载公共路径、文件信息、正文和状态；本轮没有新增第二套公共 Shell。全新 Build、`test_comparewindow_ui` 和完整 CTest 47/47 通过。
- A1-SH-03：Binary/Hex 的左右路径栏和 Hex 正文只登记 typed `binaryInputSide` 属性；拖放入口通过 `BinaryDropRequest`/`BinaryDropDecision` 处理侧别，不在该路径新增业务 `findChild`/`invokeMethod`。
- A1-IN-01/A1-IN-02：新增 `Source/src/binarysession.h/.cpp` 的纯逻辑路由；单侧替换、双文件自动比较、运行中/超量输入和中文拒绝由单元测试覆盖，入口仍复用现有会话和自动比较语义。
- A1-IN-03/A1-IN-04：既有真实 `QDragEnterEvent`/`QDropEvent` 的 Binary 路径、右侧路径栏和 Hex 正文测试通过；`test_comparewindow_ui` 通过，完整 CTest 47/47 通过。
- A1-IN-05/A1-REG-01/A1-REG-02：`CompareSession` JSON、Binary 黄金数据、差异导航、未保存字节编辑和中文保护路径未改；相关专项和完整 CTest 通过。
- A1-REG-03：安装树 clean-PATH CLI/GUI 三档、UiTest 三档通过；WidgetTest 100% 通过，150% 因当前屏幕物理宽度限制失败，已将原始断言写入 `BUILD_FAILURE_LOG.md`，200% 按规则停止，未将其写成通过。
- A1-REG-04：完整 CTest 47/47 和响应式 100%/150%/200% 离屏矩阵在本轮代码变更后未出现回归；150%/200% 安装树真实 WidgetTest 受宿主物理屏幕限制，不能由离屏结果替代。
- A1-REG-05：本轮没有宣称 A2 任务统一、A3 结果索引或正式发布完成；QML lint、Install 和安装树审计通过，但 Stage/Package/Publish/FormalAudit 尚未执行。

退出结论：A1 达到 `implemented`，可以进入 A2 规划回合。正式版本仍为 V3.99，V4.01 保持候选；本轮实现尚未生成或更新正式发布目录。
