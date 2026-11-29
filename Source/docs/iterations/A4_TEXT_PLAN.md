# A4 Text 页面逐类迁移计划

计划编号：A4-TEXT-PAGE-20261015  
规划日期：2026-10-15  
状态：**`released` · V4.02 / 20261129_192657**。本机可达门禁、目录发布六阶段、正式程序运行及文本实比全部通过；两项外部复测不冒充已通过。
前置依据：`ARCHITECTURE_DIRECTION_20261014.md`、`GUI_RESEARCH_20261014.md`、`A3_BINARY_BOUNDED_RESULT_PLAN_20261015.md`、V4.01 正式发布证据。

本版仅迁移 Text 页面。2026-11-29 按用户决定：本机能测的全部测试，通过后发布；200% 标准大窗整组及 Explorer 人工跨窗口手势另列外测。正式程序 SHA-256：`DA87D971677C9E3D6891613432EEFFB07573C2904FEDCD8B78C30DA0F2C76AB5`。见[本版构建信息](../../release/V4.02/BUILD_INFO.txt)和[验收清单](../../release/V4.02/TASK_CHECKLIST.md)。下文“发布受阻”和旧指纹均为变更版本号前的历史结论。封存后的清单重验、指针切换和清理记入本主记录的[收尾回执](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/seal-receipt.txt)及根迭代计划，避免将自引用的校验结果写回已散列的文件。

<a id="a4-candidate"></a>

## 本轮候选验收（2026-11-29）

截至 18:59，最后一次构建只重新编译了键盘焦点测试，未改产品。以下为当前候选结果；2026-10-18、10-28 的旧指纹和 150% 跳过记录不适用于此候选。除特别标注外，下表各项原生/阶段退出码为 0。

| 验收项 | 实际结果与证据 |
| --- | --- |
| A4-TEXT-04 任务身份；A4-TEXT-05 权限与保存 | 首次 Created、真实二次重比、七种错误身份组合、重复/迟到状态与进度、取消与无效输入的先后次序有断言。用临时文件真实 DACL 和独占句柄验证中文原因、绝对路径不出现在用户错误中、恢复后重试及保存失败保护。[身份与拒绝读取](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FixedIdentity.qtest.txt) · [取消](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FixedCancel.qtest.txt) · [五项关联回归 5/5](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-183941-393-TextSuite.log) |
| A4-TEXT-02/03 拖放、菜单和布局 | Text 用显式落点分左右，中性落点补空侧；忙碌时由可见状态栏解释拒绝。单一菜单复用宿主命令，路径框和按钮不被祖先控件裁切。[Qt 事件专项](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/DropFixed.qtest.txt) · [路由审查](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-184302-585-RouteAuditFixed.log) · [150% 小窗截图](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/final150/compact.png)。[隔离注册表](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185346-868-ExplorerRegistry.log)通过，**不等于 Explorer 跨窗口手势**。 |
| A4-REG-01/02/04 源码与安装 | [最后一次 Build](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-184902-917-BuildKeys.log)；三档响应式专项 3/3；[完整 CTest 47/47](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185100-867-Test.log)（153.81 秒）；[QML lint](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185337-594-QmlLint.log)、[Install](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185340-888-Install.log)、[安装树审计](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185346-192-InstallAudit.log)通过。本次安装有 2271 个文件、185596021 字节、16 个应用本地直接依赖。安装版 CLI/GUI 在三档通过；[文本 CLI 实比](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185219-955-TextSample.log) A/A 返回 0，A/B 返回表示差异的 1，只有第二行不同。 |
| A4-REG-03 实际 100% / 150% | 两档均以 Windows 平台运行；每档主窗口 UiTest 37 passed、控件 WidgetTest 4 passed，均无失败/跳过。每档 Text 小窗 760×520、标准 1200×720、最大化均通过。[100% 主窗](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185350-366-CleanUiTest100.log) · [100% 控件](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/widget1/QtTest-185557759.txt) · [150% 主窗](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185612-012-CleanUiTest150.log) · [150% 控件](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/widget1.5/QtTest-185830771.txt)。 |
| A4-REG-03/04 实际 200% | [独立专项](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/partial200-185908605/QtTest.txt)：实际 DPR=2，小窗 760×520、最大化客户区 1280×667，均通过；不含标准大窗。完整 [UiTest](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185848-967-CleanUiTest200.log) 和 [WidgetTest](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185849-695-CleanWidgetTest200.log) 均为 `SKIPPED_HOST_LIMIT`（退出 0 不是通过）：可用 1280×684，小于请求的 1200×760 / 1200×720。 |

安装版与构建版 Compare.exe 的 SHA-256 相同：`54BE3F7297B189810B13449127E237C4D72075CFE4E929FDFD5BAAE7C9622A21`；[指纹记录](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185919-811-CandidateHash.log)还包括两份测试 EXE。当前待办是[在合适的 Windows 桌面补齐 200% 整组和 Explorer 独立手势](A4_WINDOWS_RETEST.md)。两项齐备前不进入 Stage，不更新版本元数据和 `LATEST.txt`。客户真实 100GB/300GB 不属于本次实测结论。

19:07 补齐现场用的普通文本试件（各 33554434 字节）。[安装版 CLI 扫描](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-190715-522-ScanTime.log)耗时 6654 ms、原生退出 1 表示有差异，仅第 8388609 行不同；用于在真实窗口复现“比较中拒绝替换”，本次未验证 Explorer 手势。另已对照 V4.01 实际目录，更正工作区根 README 的启动说明：打开完整 `Compare/`，不需要 ZIP。

19:20 现场复测已去掉开发机 SDK 路径依赖：[FieldCheck 输入](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-191607-646-FieldInputs.log)固定同一验证器、两个测试 EXE、Qt6Test.dll 及 2271 个安装文件的散列；不改安装树。以该入口在真实 150% 得到[主窗 37 passed](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-191713-423-FieldUi150.log)、[控件 4 passed](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FieldCheck/evidence/WidgetTest-1.5-20261129-191953069/QtTest.txt)，退出均为 0。[进程实际加载模块](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-191731-359-FieldModules.log)来自现场测试文件和安装树，不是由开发 SDK 补全。[反例](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-192049-789-FieldReject.log)：同版本字符串的旧正式版被指纹检查拒绝（退出 1）；200% 两个整组在本机仍未运行，现场入口分别退出 3 而不是报告通过。第二台桌面和真实 Explorer 手势仍无现场结果。

## 1. 唯一主目标

把 Text Compare 作为 A4 的第一个页面迁移对象，接入 A1/A2/A3 已建立的公共 Shell、会话、任务和结果契约：

```text
文件选择/拖放/命令行/会话恢复
                 ▼
        TextSessionState / TextRequest
                 ▼
SessionController 与 CompareWindow 的 typed 入口
                 ▼
CompareShell（公共命令、路径、状态和进度）
                 ▼
Text Page（文本正文、差异预览、编辑、书签和手工对齐）
                 ▼
Text Task / Text Result ViewModel
```

迁移完成后，Text 页面应有明确的责任边界：公共 Shell 负责公共命令、路径/信息区、状态/进度和会话外壳；Text 页面负责文本正文、差异段、滚动同步、编辑、书签、手工对齐和 Text 专属命令；任务层负责取消、进度、终态和迟到结果判定；会话层负责 typed 输入、选项、dirty 和持久化状态。

本轮只迁移 Text Compare。Folder、Table、Text Merge、Folder Merge、其他查看器、格式扩展和功能深度扩展继续留在后续规划回合。

## 2. 当前证据与规划假设

### 2.1 已确认的当前事实

- V4.01 `V4.01_20261015_000000` 已正式发布，`BUILD_INFO.txt` 标记为 `Release-Status: released`、`Formal-Audit: PASS`；这些证据只证明 A1/A2/A3 和发布门禁，不证明 A4 已实现。
- `TextCompareDialog` 仍是一个同时拥有路径控件、Text 专属命令、进度/状态、差异表、正文编辑器、书签、手工对齐和 `TextCompareThread` 指针的页面对象。它内部已经使用 `workflowux::CompareShell` 和 `CompareShellStatusBar`，但页面仍创建并协调一套完整的 Text Shell 组装路径。
- `TextCompareThread` 仍继承 `QThread`，页面直接创建、取消、等待并接收它的信号；线程有自己的 `std::atomic_bool`，当前 `CompareTaskController::execute` 使用的 `TaskCancellation` 与该回调没有成为同一个取消来源。
- `CompareWindow` 仍通过 `qobject_cast<TextCompareDialog*>`、`QMetaObject::invokeMethod` 和对象名扫描协调 Text 的重比较、dirty、Workspace 状态和书签。`textLeftPath`、`textRightPath`、`textIgnoreWhitespace`、`textIgnoreCase`、`textMaxDifferences`、`textStopAtMaxDifferences` 是现有工作区状态键。
- `TextCompareAdapter` 已存在于 `taskframework`，但当前实现使用默认 `TextCompareOptions`，并把差异文本压成通用字节分片；它尚未成为 Text GUI 的生产任务入口，不能把它的存在写成 Text 页面已迁移。
- 现有 `text_ui_tests`、`compare_window_ui_tests`、`text_tests`、`task_framework_tests` 和 `session_tests` 已覆盖 Text 正文、差异、进度、编辑、书签、手工对齐及部分会话行为；这些是执行回合的回归基线，不是本规划回合的 A4 通过证据。

### 2.2 规划假设

- 保留 `TextCompareDialog` 类名、现有 `text*` 对象名和旧 `.bfcsession`/`.bfcworkspace` 字段作为兼容外形。A4 先迁移所有权和数据流，不以重命名制造进度。
- 保留 `textcompare::TextCompareOptions`、`TextCompareResult`、差异行号/偏移、最大差异数、停止条件、编码和换行处理、内联编辑边界以及 350 ms 防抖重比较语义。算法实现不属于本轮。
- 当前通用 `TaskResultSink` 的字节接口不足以表达 `TextDifference` 的字段语义。执行回合应增加 Text 的 typed 任务结果桥接或等价的有界结果适配，不能把 Text 差异继续以未说明格式的 `QByteArray` 作为 GUI 契约。
- A4 可以在现有 Qt 线程承载上逐步迁移，但 `QThread` 和取消 token 只能归属于任务适配层；页面不再拥有第二套任务生命周期。若要保留兼容线程，它必须是可删除的适配实现，不能与新路径并行成为两个生产入口。
- 所有面向用户的错误、取消、超限、路径无效、保存保护和任务失败提示继续使用中文；第三方或系统诊断只能作为开发证据并配有中文说明。

## 3. 不变语义

- Text 比较算法、差异类型、行号、字符/偏移信息、最大差异数和“达到上限后停止”语义不变。
- 左右路径、空会话、单侧输入、双侧输入、替换确认、运行中禁止修改和中文拒绝语义不变。
- 比较中、完成、无差异、达到上限、取消、失败和进度/耗时显示继续可观察；取消必须关闭任务资源，不强制终止线程。
- Text 正文的同步滚动、差异筛选、差异导航、缩略概览、行详情、复制差异段、Text Details/Hex Details/Alignment Details 和报告入口不回退。
- 左右主窗格内联编辑、未保存 dirty、350 ms 自动重比、超过 4 MiB 边界后的中文提示、F5 手动重比、原子保存和外部变化保护不回退。
- 0–9 文本书签、工作区恢复、手工对齐、隔离选中行、独立撤销/重做/清空和中文冲突拒绝不回退。
- 旧会话/工作区可以继续读取；现有 Text 状态键和书签 JSON 结构在迁移期间保持兼容。未保存正文内容不因 A4 被错误写入旧会话格式。
- 不改变 Binary/Hex 的 64 位偏移、有界读取、结果分片、取消和发布基线；不改变 Folder、Table 或其他未迁移页面行为。

## 4. 设计决定与数据流

### 4.1 Typed 会话和输入

执行回合建立 Text 的 typed 会话边界，语义至少包括：

- `leftPath`、`rightPath` 和输入来源/侧别；
- 完整的 `TextCompareOptions`，不能只传两个路径而丢失高级选项；
- 文本书签、dirty 摘要、当前任务代数和保存/恢复来源；
- 空会话、主动打开保存会话、自动保存和 Workspace 恢复之间的来源区别。

文件选择、主窗口拖放、命令行和会话恢复都先形成 `TextRequest`，再由 Text 会话控制器校验。混合文件/文件夹、非本地 URL、超量输入、运行中替换和无效路径由 typed decision 返回中文原因，不由页面对象名推断。

### 4.2 Shell 和页面责任

- `CompareShell` 是 Text 的公共外壳唯一所有者，承载公共菜单/命令、路径区、文件信息、状态/进度和内容插槽。
- Text 页面保留文本正文和真正 Text 专属能力。过滤、差异导航、复制、书签、编辑、手工对齐和报告等动作可以由页面提供，但进入同一个 Shell 的命令模型。
- 嵌入 CompareWindow 后不能再保留第二套业务菜单、标题栏、路径/状态所有权或隐藏的重复全局状态栏。现有对象名可以继续给 QtTest、可访问性和样式定位使用，但不能作为生产业务路由或持久化协议。
- `workflowux` 只补足 Text 所需的明确接口；不新增万能页面基类、全局事件总线、跨页面单例或通过扫描 QWidget 树实现的隐式适配层。

### 4.3 Task 和取消

Text 任务事件必须带有 `TaskId`、`SessionId` 和 generation，至少表达 `Created/Queued/Running/Completed/Failed/Canceled` 及结构化进度。页面关闭、切换、用户取消和运行中替换都通过同一个 `TaskHandle::requestCancel()` 路径。

Text task adapter 负责把 typed request 和 `TextCompareOptions` 交给既有 `textcompare::compareTextFiles`，把 `TextProgress` 转换为任务进度，并把终态结果发送到当前会话。任务事件不得携带 QWidget 指针。迟到结果必须在 Application 层按任务和 generation 丢弃，不能写入新会话。

### 4.4 Result 和正文

Text 的差异结果继续使用带字段的 typed 结果，至少保留 `TextDifference`、`TextProgress`、`equal`、`canceled`、`maxDifferencesReached` 和错误信息。结果数量受现有 Text 选项和页面预览边界约束；正文预览仍按有限窗口读取。

执行回合不得以通用摘要字节代替 Text 差异，也不得在生产 View 路径使用 `readAll()` 把完整结果重新装入页面。若实现证明 Text 需要超出本计划的全新持久化分片格式、无限结果模型或算法改写，立即停止 A4 执行并回到新的规划回合。

### 4.5 持久化和兼容

Text 页面向 `SessionController` 提供 typed snapshot/restore。`CompareWindow` 保留工作区版本校验、损坏文件和失效路径的中文错误边界，但删除 Text 生产路径中按 `findChild` 读写控件的业务分支。其他未迁移页面仍可暂时使用旧兼容路径；A4 不能借机重写全项目 Workspace。

## 5. 允许修改与禁止触碰

### 5.1 执行回合允许修改

- `Source/src/textcomparedialog.h/.cpp`：只保留 Text 正文/编辑/专属动作，接入 typed session、task 和 result contract。
- `Source/src/textcomparethread.h/.cpp`：仅作为迁移适配的临时承载或删除旧生产入口；不得保留页面直接拥有的第二套取消和终态路径。
- `Source/src/taskframework.h/.cpp`：补足 Text 所需的 options、typed result、TaskId/generation 或最小任务适配接口；不改变 Binary 已验证语义。
- `Source/src/comparewindow.h/.cpp`：接入 Text typed session、生命周期、公共动作和持久化桥接；删除 Text 专属的 `qobject_cast`/`invokeMethod` 业务路由和对象名状态读写路径，保留其他页面的兼容逻辑。
- `Source/src/workflowux.h/.cpp`：只补 Text 迁移必需的公共 Shell/命令接口；不进行全局视觉重构。
- 必要时新增 `Source/src/textsession.h/.cpp` 或同等职责的 Text 适配文件；新增文件必须只有一个明确的 Text 会话/任务责任。
- `Source/CMakeLists.txt`：仅登记本轮新增/删除的 Text 适配源文件和测试目标。
- `Source/text_ui_tests/test_textcomparedialog.cpp`、`Source/compare_window_ui_tests/test_comparewindow.cpp`、`Source/text_tests/test_textcomparer.cpp`、`Source/task_framework_tests/test_taskframework.cpp`、`Source/session_tests/test_comparesession.cpp` 以及必要的新 Text contract 测试：只补本轮契约、生命周期、持久化和回归断言。
- `Source/docs/iterations/A4_TEXT_PLAN.md`、`BUILD_FAILURE_LOG.md` 和执行证据文件：记录实际范围、退出码、失败根因和未完成项；按顺序执行见同目录 `A4_RUNBOOK.md`。

### 5.2 明确禁止触碰

- `textcomparer.cpp` 的比较算法、差异定义、编码/换行和有界读取实现；除非编译适配无法避免且先回到新的规划回合。
- Folder、Table、Image、Archive、PE、Media、Registry、Text Merge、Folder Merge 生产代码和测试。
- Binary/Hex 的比较算法、ResultStore/Reader 格式、64 位偏移和 A1/A2/A3 已验证路径。
- 新文件格式、新远程/VFS 能力、完整 Settings/插件平台、通用事件总线、全局单例状态中心和与用户需求无关的重构。
- 版本号、`Source/VERSION.txt`、发布 EXE、`Final_Releases/`、`Final_Releases/LATEST.txt`、候选包和正式发布材料；规划回合不能生成发布包。

## 6. 验收矩阵

| 编号 | 验收内容 | 必须取得的证据 |
| --- | --- | --- |
| A4-TEXT-01 | Text 输入、空会话、主动恢复、Workspace 恢复和 typed state 使用同一会话契约；旧字段可读 | Text contract 测试、session/workspace 回归、源码审查 |
| A4-TEXT-02 | 左侧、右侧、中性区域和正文落点的真实 Qt 拖放结果正确；混合类型、超量、非本地 URL、运行中替换有中文边界 | `test_comparewindow_ui` 真实事件用例、Text UI 用例、中文断言 |
| A4-TEXT-03 | 一个 Text 会话只有一个公共 Shell；菜单、路径、状态/进度和页面专属动作的所有权清楚，不重复显示或重复触发 | Shell 结构/动作断言、源码搜索、760×520 与 1200×720 实窗证据 |
| A4-TEXT-04 | Text task 只有一个取消来源；关闭、切换、取消和迟到结果按 TaskId/SessionId/generation 收口 | TaskFramework/CompareWindow 生命周期测试、取消日志、无悬挂退出证据 |
| A4-TEXT-05 | Text typed result 保留黄金差异、行号、偏移、筛选、导航、最大差异边界、进度和错误；正文不通过全量结果回载 | `text_tests`、Text UI 测试、结果适配单测和诊断 |
| A4-TEXT-06 | 内联编辑、自动/手动重比、保存保护、外部变化、书签、手工对齐、报告和关闭 dirty 保护保持 | `text_ui_tests`、`compare_window_ui_tests` 和 workspace 回归 |
| A4-REG-01 | Binary/Hex A1/A2/A3 结果、拖放、取消、结果范围和发布基线不回归 | Binary 专项、完整 CTest、A1/A2/A3 证据复核 |
| A4-REG-02 | Folder、Table 和其余已发布工作流不受 Text 迁移影响 | 受影响专项测试、完整 CTest、安装树审计 |
| A4-REG-03 | 760×520、1200×720、最大化及 Windows 100%/150%/200% 实窗下菜单、路径、正文、状态和主要动作可用且不重叠 | 标准 Windows 实窗日志/截图；离屏结果不能替代实窗 |
| A4-REG-04 | 全新 Configure、Release Build、CTest、QML lint、Install、clean-PATH CLI/GUI/UiTest/WidgetTest 和发布链按项目规则分步通过 | 各步骤独立退出码、日志和 FormalAudit；失败时停止下游 |

## 7. 失败处理和停止条件

- 任一构建、测试、安装、实窗、封包或审计命令失败，立即停止依赖它的下游步骤；保留原始输出，确认根因，追加 `BUILD_FAILURE_LOG.md`，再从受影响层重新执行。
- Text 结果、取消、关闭、切换或旧会话恢复出现回归时，不以其他页面通过或离屏通过放行；先恢复 Text 的最小可复现证据。
- 需要修改 Folder/Table/算法、改变持久化格式、增加第三方库或引入第二套任务/结果路径时，停止 A4 执行并建立新的规划回合。
- 实窗被宿主屏幕物理尺寸限制时，记录原始 QtTest 断言和可达证据；不修改 Windows 全局缩放，不把离屏测试写成实窗通过。
- 客户 100GB/300GB 数据、跨窗口资源管理器手工拖放和多屏辅助技术矩阵不在本轮本机证据内；只能写“已具备客户验证条件”，不能写“客户验证通过”。

## 7.1 实际执行证据（2026-10-18）

- A4-TEXT-01（部分）：新增 `texttask::TextSessionState`，`TextCompareDialog::sessionState()` 和 `restoreSessionState()` 统一承载左右路径、Text 比较选项和 Text 书签；当前 typed snapshot 还暴露瞬态 `dirty` 和任务 `generation`，并由 Text UI 断言首代/第二代任务代数递增且未保存摘要保持正确；`CompareWindow::workflowState()` / `applyWorkflowState()` 的 Text Workspace/会话路径已改为 typed snapshot/restore，旧 JSON 字段名保持不变。输入来源/侧别和保存/恢复来源已进入运行时 typed state：新建有路径页和直接浏览为 `DirectPage`、Text 单/双文件拖放为 `FileDrop`、保存会话恢复为 `SavedSession`、Workspace 恢复为 `WorkspaceRestore`；来源键已按可选字段写入 Workspace 和 `.bfcsession`，旧 JSON 缺少来源字段时保持 `Unknown`。旧 Text workspace 缺少 `textMaxDifferences` 时沿用已有 10000 默认值，显式非法值仍返回中文范围错误。Text UI 真实页面测试覆盖快照保留、恢复控件和非法最大差异数的中文错误；CompareWindow Workspace/Session round-trip 覆盖来源字段、左右路径、忽略空白、忽略大小写、最大差异数和提前停止。
- A4-TEXT-02（部分）：`test_comparewindow_ui` 的真实 Qt 拖放用例覆盖 Text 正文落点的双文件载入、混合文件/文件夹、三输入超量和非本地 URL，中文边界均通过；最新候选单独运行 `textRunningDropIsRejectedWithChineseBoundary` 为 3/3，运行中替换保护已有真实事件证据；资源管理器跨窗口手工拖放仍未取得本机独立证据。
- A4-TEXT-03（部分）：Text UI 与 CompareWindow UI 已验证 `CompareShell`、菜单顺序、公共任务动作父对象和 Text 专属动作数量；Text 的 CompareWindow 生产路由已收口到 typed 页面接口和 workflow 不变量，源码中不再保留 Text 专用 `qobject_cast`/`QMetaObject::invokeMethod` 业务路由；760×520、1200×720、最大化实窗证据仍需补齐。
- A4-TEXT-04（部分）：`TextTaskRequest`/`TextTaskResult` 保留 TaskId、SessionId、generation 和结构化 `TaskSummary`；`TextCompareThread` 的状态和进度信号现在也携带同一组三元任务身份，页面在更新前校验身份，线程使用共享 `TaskCancellation` 并透传 Queued/Running/Completed/Failed/Canceled 状态。`test_taskframework` 已覆盖完成、失败、提前取消、最大差异终态以及状态/进度身份字段；Text UI 现在覆盖错误 TaskId、错误 SessionId、错误 generation、standalone 页的实际回退 SessionId，以及第二次重比启动后旧 generation 结果被丢弃。CompareWindow UI 的真实 64 MiB Text 切换回归为 3/3，关闭专项 `textSessionCloseCancelsAndDestroysPage`、非活动会话主窗口关闭取消专项和 Text 会话切换取消均为 3/3，新增两个 Text 会话并发运行并分别核对差异/相同结果的回归为 3/3，公共重新比较动作运行中禁用且取消终态恢复专项为 3/3，真实点击 Text 取消按钮并断言 `CancelRequested → Canceled` 和中文取消状态专项为 3/3；新增 `textQueuedRecompareStartsOnce` 真实回归验证 queued 调用在事件循环交付后只创建一个 Text 线程、Queued/Running 各一次、generation 保持为 1，运行中重复公共动作和页面重比均不创建第二任务；新增 `textClosingSessionDiscardsQueuedRecompare` 在 MetaCall 投递前关闭 Text tab，断言页面销毁后无线程、无任务状态；新增重复终态结果回归，验证同一任务身份的第二个 `resultReady` 不会覆盖已完成页面；关闭入口、切换入口和析构入口均统一调用 `requestCancel()`，析构入口先断开页面到主窗口的状态回调以避免标签控件销毁顺序访问冲突。客户级旧结果专项仍待补齐。
- A4-TEXT-05（部分）：TextCompareAdapter 保留完整 `TextCompareResult`，不再把差异压成通用字节摘要；最新 `test_taskframework` 黄金断言覆盖 `lineA`、`lineB`、`offsetA`、`offsetB`、`textA`、`textB`、两侧原始进度、TaskSummary 进度和中文错误；现有 Text UI 已覆盖差异/相同/上下文筛选、段级和行级导航、差异列表与过滤行书签导航，并验证比较错误为空时使用 `TaskSummary.error` 显示中文失败原因；新增不存在左侧输入的真实 Text 线程回归，断言任务失败、中文“左右输入必须是存在的普通文本文件。”、失败状态和重试动作恢复；新增 Windows 独占文件句柄回归，确认真实 `QFile::open` 共享冲突显示“文本比较失败：无法打开文本内容：”中文诊断、Failed 终态和重试动作恢复；最大差异边界、有限正文预览和当前错误路径已有证据，ACL/权限拒绝和完整错误诊断矩阵仍需补充。正文未引入全量结果回载。
- A4-TEXT-06、A4-REG-01、A4-REG-02（当前候选回归）：身份化 Text 状态/进度事件、非活动会话主窗口关闭取消、析构回调断开和输入来源持久化完成后，规范 Release Build 通过；完整 CTest 47/47 通过（130.70 秒，CompareWindow UI 100.42 秒），`test_taskframework` 和 `test_textcomparedialog` 定向回归通过。Text/Binary/Folder/Table 逻辑和比较算法未修改。
- A4-REG-03（部分）：当前候选 `workflowPagesStayInsideMainWorkspace` 在 100% 精确窗口用例为 3/3；宿主主屏工作区记录为 `1707×912`，guarded clean-PATH 100% CompareWindow UiTest 为 31/31（122332 ms），100% WidgetTest 返回 `WIDGET_TEST_READY` 且 stderr 为空。`verify_runtime.ps1` 默认 UiTest 集合已纳入 `originDefaults`、`switchCancel`、`closeCancelsText`、`closeInactive` 四个 Text 来源/关闭生命周期用例；宿主预算预检将 150%/200% UiTest 和 WidgetTest 明确返回 `*_SKIPPED_HOST_LIMIT`，不启动超过当前工作区的窗口；本轮四项跳过为 `ui_1_5,ui_2,widget_1_5,widget_2`，具体记录见 `A4_UI_GEOMETRY.md`。150% 精确 1200×720、最大化和资源管理器跨窗口手工证据仍需在可达宿主上补齐。
- A4-REG-04（当前候选部分闭合）：规范 Build、完整 CTest 47/47、QML lint、Install 和安装树依赖审计均通过；当前安装树为 2263 文件、185314104 字节，`Compare.exe` 为 3485696 字节。guarded clean-PATH CLI/GUI 三档均通过，UiTest/WidgetTest 100% 实际通过，150%/200% 明确记录为宿主限制跳过。Stage、Package、Audit、Extract、Publish、FormalAudit 尚未执行，不能进入正式发布。
- 失败证据：本轮已将所有入口、测试夹具、TaskSummary 断言和宿主几何失败及根因写入根目录 `BUILD_FAILURE_LOG.md`，每次均停止依赖下游并从受影响层重跑。
- REA shipped-artifact evidence：在当前 Install 和 guarded clean-PATH 门禁完成后，使用 `rea inspect-artifact`、`inspect-managed-artifact` 和 `inspect-pe-resources` 对当前安装树 `Compare.exe` 重新采集静态证据；当前 PE SHA-256 为 `8fd2fb2c0b5e48359190ef8814544dbfb658546fcb799963fc4aef711e6a73f0`，文件大小 `3485696` 字节，REA 识别为 x86_64、非托管 PE，资源目录包含 10 个资源，图标组关系和 16/24/32/48/64/128 像素候选均完整。Evidence IDs 为 `ev_215d017a16d6e9bb095ebb097b20de78edc76888ea47e150b2afe72a977bd92a`、`ev_ddcd60b15762e7ff1ab86a009280247e5acf0cc87772639ae479e710e54e8440`、`ev_fb491e7ecb000534deb107da1d8fc1615c9efa989720f4b48ee2f037734fc659`；该证据只确认当前安装文件的静态身份和资源结构，不替代 GUI、客户数据或硬件/跨窗口行为证据。
- 发布边界：工作树候选元数据已经是 `V4.1 20261015_000000`，但正式 `Final_Releases/LATEST.txt` 和正式发布目录未更新；当前仍不包含客户 100GB/300GB 验证、跨窗口资源管理器手工拖放或正式 Stage/Package/Publish/FormalAudit。

## 7.2 当前执行验证（2026-10-18）

- 规范 Release Build：执行 `pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase Build`，退出码 0；输出 `RESULT=HEADER_DEPENDENCIES_READY` 和 `RESULT=BUILD_READY`，使用现有 `_build/v3-msvc2022-release`。
- Text 任务专项：执行 `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_taskframework$' --output-on-failure`，退出码 0，`1/1` 通过，0.26 秒。
- Text 页面专项：执行 `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_textcomparedialog$' --output-on-failure`，退出码 0，`1/1` 通过，1.10 秒。
- CompareWindow UI 专项：执行 `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_comparewindow_ui$' --output-on-failure`，退出码 0，`1/1` 通过，108.52 秒；本次未复现此前的 UI 析构回调访问冲突。
- 完整 CTest：执行 `ctest --test-dir ..\\_build\\v3-msvc2022-release --output-on-failure`，退出码 0，`47/47` 通过，总耗时 143.85 秒；包含 `test_comparewindow_ui`、三档 `test_responsivecommands`、Text、Folder、Table、Binary 及任务框架回归。
- QML lint：执行 `pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase QmlLint`，退出码 0，输出 `RESULT=QMLLINT_READY`。
- Install：执行 `pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase Install`，退出码 0，输出 `RESULT=INSTALL_READY`，安装树为 `_install/v3-msvc2022-release`。
- 安装树审计：执行 `pwsh -NoProfile -File .\\tools\\audit_install.ps1 -RuntimeDir ..\\_install\\v3-msvc2022-release`，退出码 0，输出 `RESULT=INSTALL_AUDIT_READY`；审计 2262 个文件、185299495 字节，app-local 依赖 16 个。
- clean-PATH：先通过 `[ScriptBlock]::Create()` 语法解析 `C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018.ps1`，输出 `SCRIPT_PARSE_READY`；随后串行执行脚本，退出码 0，输出 `RESULT=CLEAN_PATH_READY_WITH_HOST_SKIPS`。CLI 和 GUI 的 100%/150%/200% 全部通过；UiTest 100% 日志为 `Totals: 27 passed, 0 failed, 0 skipped, 0 blacklisted`，WidgetTest 100% 退出码 0 且 stderr 为空；UiTest/WidgetTest 150%/200% 均记录 `SKIPPED_HOST_LIMIT`。原始日志目录为 `C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018_logs`。
- Text typed 拖放路由清理：`CompareWindow` 的单文件/双文件 Text 拖放先通过 `TextPageContract`/`dynamic_cast` 进入 typed 页面接口，删除了 `textWorkflowPage` 对象名分支和 Text 的 `workflowPrefix` 回退分支；`git diff --check` 无空白错误。清理后的规范 Build 退出码 0，三个受影响专项分别退出码 0：`test_taskframework` 0.41 秒、`test_textcomparedialog` 1.19 秒、`test_comparewindow_ui` 117.73 秒。
- 路由清理后完整 CTest：执行 `ctest --test-dir ..\\_build\\v3-msvc2022-release --output-on-failure`，退出码 0，`47/47` 通过，总耗时 143.57 秒；`test_comparewindow_ui`、三档响应式测试和所有 Text/Folder/Table/Binary/任务测试均通过。
- 路由清理后的 QML/运行树门禁：`pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase QmlLint` 退出码 0，输出 `RESULT=QMLLINT_READY`；`pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase Install` 退出码 0，输出 `RESULT=INSTALL_READY`；`pwsh -NoProfile -File .\\tools\\audit_install.ps1 -RuntimeDir ..\\_install\\v3-msvc2022-release` 退出码 0，输出 `RESULT=INSTALL_AUDIT_READY`，审计 2262 个文件、185300429 字节，app-local 依赖 16 个，Qt6Core 哈希保持 `0CC62E841959FB8F6D366EA116C6F6BBC273E30F0EF90D8AA2E4ADEB81FD63F8`。
- 路由清理后的 clean-PATH 首次尝试在 `widget_1` 进程退出码 1 处停止，原始日志和根因边界已写入根 `BUILD_FAILURE_LOG.md`；随后单独串行复跑 `verify_runtime.ps1 -Mode WidgetTest -ScaleFactor 1`，退出码 0，输出 `RESULT=WIDGET_TEST_READY`、stderr 为空；再完整重跑 guarded clean-PATH，退出码 0，输出 `RESULT=CLEAN_PATH_READY_WITH_HOST_SKIPS`。首次失败不计入通过证据。
- 当前安装树几何专项：执行 `pwsh -NoProfile -File .\\tools\\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\\_build\\v3-msvc2022-release\\bin\\test_comparewindow_ui.exe -QtBin C:\\Qt\\6.8.3\\msvc2022_64\\bin -ScaleFactor 1 -TestArguments workflowPagesStayInsideMainWorkspace`，退出码 0，`Totals: 3 passed, 0 failed, 0 skipped, 0 blacklisted`；真实窗口覆盖 `760×520`、`920×680`、`1200×720`，无 stderr。
- 静态边界审查：在 `Source/src/comparewindow.cpp` 中检索 `textWorkflowPage` 和 `workflowPrefix == QLatin1String("text")` 均无匹配，Text 拖放/重比较/会话恢复入口均通过 `TextPageContract` 或 typed 页面接口；`git diff --check` 退出码 0（仅保留既有换行转换提示）。
- 验证边界：以上证明当前源码的三个受影响专项、完整 CTest、QML lint、Install、安装树审计和 clean-PATH 可达档已通过；150%/200% UiTest/WidgetTest 受当前主屏工作区限制，跨窗口资源管理器拖放、ACL/权限错误矩阵、Stage/Package/Audit/Extract/Publish/FormalAudit 仍未完成，A4 继续保持 `executing`。

## 8. 退出条件

规划回合在以下条件满足后结束：本文件状态为 `planned`，唯一主目标、假设、改动边界、接口/数据流、验收矩阵、失败处理和未完成项齐全；`ITERATION_PLAN.md`、根 README 和 `Source/README.md` 的当前开发目标一致；生产代码、测试代码、CMake、版本号和发布目录没有在规划回合被修改。

执行回合只有在 A4-TEXT-01 至 A4-REG-04 有实际证据、Text 旧路径已删除或明确降为可删除适配、未迁移页面和 Binary 基线无回归后，才能将本记录改为 `implemented`。只有完整 Stage、Package、Audit、Extract、Publish、FormalAudit 和正式材料一致性全部通过，才能改为 `released`；在此之前不得更新 `LATEST.txt`。

## 9. 未完成项

- A4 仍处于 `executing` 执行回合，尚未达到 `implemented`；当前证据只覆盖上述局部纵向路径。
- Text 的资源管理器跨窗口拖放、客户级旧结果丢弃和客户级 100GB/300GB 证据仍未完成；本机 standalone SessionId、第二代 generation、双会话并发、queued recompare 单任务收口、queued-close 丢弃、关闭/切换取消回归已具备。
- Text 公共 Shell 的 760×520、1200×720、最大化和三档 DPI 实窗证据仍需补齐；未迁移页面继续使用兼容型控件路由。
- Text 专项仍需补齐完整 TaskId/SessionId/generation 生命周期矩阵（尤其是客户级旧结果组合）；当前已具备错误三元身份、standalone SessionId、真实第二代旧结果丢弃、queued recompare 单任务收口、queued-close 丢弃和双会话并发的单测/QtTest 证据，TaskSummary 黄金字段、中文不存在输入诊断和本机关闭/切换取消回归也已具备。
- Folder、Table 及其他页面尚未进入 A4 执行范围。
- 客户真实 100GB/300GB 验证、多屏/辅助技术和资源管理器手工跨窗口拖放证据仍未取得。

## 2026-10-27 Text 规则与行对齐 REA

- 状态：研究证据已记录，A4 仍为 `executing`。本轮没有修改生产代码、测试、版本号或 Final_Releases。
- 报告：`Source/docs/research/TEXT_RULES_ALIGN_REA_20261027.md`。
- 结论边界：模式字节 1 构造 `TBcPatienceDiffAlign`，模式字节 2 构造 `TBcQuickAlign`，其他字节构造 `TBcSmartAlign`。窗体资源把这三个类名对应的单选按钮写成 Patience Diff、Myers O(ND) 和 Standard alignment。字节 0 也会落入 Smart 类，但是不是 Standard 还没有调用者证明。索引 6 和 9 仍没有语法元素名称。详见 `Source/docs/research/TEXT_RULES_ALIGN_MODEL_20261027.md`。

## 2026-10-28 TDiff 中间段

- 状态：研究证据已写入模型记录并推送，A4 仍为 `executing`。没有修改生产代码、测试、版本号或 Final_Releases。
- 提交：`b6a9f0a`，分支 `iteration/v4.02-input-session-parity`，已推到 Gitee 和 GitHub。
- `FUN_006da384`，Evidence `ev_891bdfb9df9d945b483bf65cb9592b0e22270ed85308be799f1db5a0a3276205`：两个数组都非空时先去掉相同整数前缀和后缀。中间为空则成功字节为 1，否则调用 `FUN_006da530`。
- `FUN_006da530`，Evidence `ev_bea9f5394f5689a6cbf6b926a19b1b83b1c55ecb67690b8c62788ef8dcabcd68`：一侧边界相等时调用 `FUN_006dac70`，第三个整数是 0 或 1。长度差为奇数或偶数时递归。两个区间长度都是 1 时第三个整数是 2。0、1、2 还没有对应到记录标签。
- 2026-10-28 00:33 同一次 Ghidra 会话继续反编译了七个小函数。`+0x40` 是两侧长度的较大值，上限 `0xffffff`。`FUN_006dac70` 在 0 时循环调用 `FUN_006daa78`，在 1 时循环调用 `FUN_006dab7c`，在 2 时两个各调用一次。`FUN_006dad3c` 不写 `+100`。A4 仍为 `executing`。
- 2026-10-28 00:42 `FUN_006daa78` 与 `FUN_006dab7c` 已反编译。它们延长 `+0x48`、`+0x4c`、`+0x50` 上的记录，对不上就调用 `FUN_006da938`、`FUN_006da95c` 或 `FUN_006da980`。不把这些记录叫做插入、删除或修改。A4 仍为 `executing`。
- 2026-10-28 00:50 五个新建/释放函数已反编译。记录为 16 字节：首字节 0、1 或 2，`+4` 和 `+8` 为整数，`+0xc` 初始为 1。`FUN_006da9bc` 释放 `+0x4c`，`FUN_006da99c` 释放 `+0x48`。A4 仍为 `executing`。
- 2026-10-28 00:57 `FUN_004bdbf0` 把记录指针按 `+8` 的旧值写进指针数组并让 `+8` 加 1。`FUN_004bddd4` 按下标取回。`FUN_004be084` 改 `+0xc`。A4 仍为 `executing`。
- 2026-10-28 01:06 `analyze_function` 拒绝 `0xa363fc`、`0xa36474`、`0xa3647c`、`0xa36488`：这些地址没有过程。文件前 16 字节已记录，指令尚未解码。A4 仍为 `executing`。
- 2026-10-28 01:14 四个槽已逐条解码。`+8` 把 EAX 写成 4。`+0x10` 读取 `EAX+8` 后调用 `0x6dad14`。`+0x14` 读取 `EBX+8` 后调用 `0x6dad1c`。调用目标还没有解码。A4 仍为 `executing`。
- 2026-10-28 01:22 `FUN_006dad14` 返回记录个数，`FUN_006dad1c` 抄出 16 字节。种类字节 0、1、2 就是记录首字节。A4 仍为 `executing`。
- 2026-10-28 01:31 `0x6d9430` 与 `0x6da37c` 不能解码。`0x6d950c` 属于 `FUN_006d9438`，指令是把 `[EBX+0x64]` 写成 0。A4 仍为 `executing`。
- 2026-10-28 01:38 `FUN_006d9438` 已反编译。它按字节去掉相同前缀和后缀，中间段调用 `FUN_006d95e4`，并把 `+100` 写成 0。A4 仍为 `executing`。
- 2026-10-28 01:45 `FUN_006d93b0` 取较大值，`FUN_006d93a8` 取较小值。`FUN_006d95e4` 与整数中间段同形，比较改为单字节。A4 仍为 `executing`。
- 2026-10-28 01:52 `FUN_006d9d28` 按 0、1、2 调用 `FUN_006d9b30` 或 `FUN_006d9c34`。`FUN_006d99f0` 和 `FUN_006d9a14` 把 `+0x48`、`+0x4c` 交给 `FUN_004bdbf0`。A4 仍为 `executing`。
- 2026-10-28 01:59 `FUN_006d9b30` 与 `FUN_006d9c34` 已反编译。控制与整数版相同，新建记录的调用换成 `FUN_006d9a94`、`FUN_006d9afc`、`FUN_006d9ac8`。A4 仍为 `executing`。
- 2026-10-28 02:06 字节路径的三条新建函数已反编译。16 字节布局和首字节 0、1、2 与整数路径一致。A4 仍为 `executing`。
- 2026-10-28 02:28 `0xa36148` 已逐条解码，`0xa36195` 调用 `0x6d9438`。该地址是三个字节对齐类的槽 0，不是文本 Quick 的整数槽。A4 仍为 `executing`。
- 2026-10-28 02:36 `0xa3ae1c` 装入 `TTextContentIntAlign`。`THexMapByteAlign` 和 `TFileSegByteAlign` 由另外两段装入，并调用 `0xa36258`。A4 仍为 `executing`。
- 2026-10-28 02:43 `0xa36258` 调用 `FUN_00a35e78`，EAX 是刚装入的字节对齐对象。A4 仍为 `executing`。
- 2026-10-28 02:47 已有伪代码显示 `FUN_00a35e78` 的虚调用都在第一个参数上。字节对象因此进入 `0xa36148`。A4 仍为 `executing`。
- 2026-10-28 02:52 `0xa3b021` 带着 `TTextContentIntAlign` 调用 `FUN_00a36408`。文本这条进入整数槽。A4 仍为 `executing`。
- 2026-10-28 03:00 `TDataMapIntAlign` 也经 `FUN_00a36408` 进入整数槽。A4 仍为 `executing`。
- 2026-10-28 03:02 Quick 的 Run 没有读 `FUseCloseness`。该字段在 Smart 的字段表。A4 仍为 `executing`。
- 2026-10-28 03:10 `TBcIntAlignEx` 由两处调用交给 `0xa365a0`，进入整数槽。A4 仍为 `executing`。
- 2026-10-28 03:17 `0x6ebd6f` 把 ID3 对象的 `+0x64` 写成 1，不是 diff 对象。A4 仍为 `executing`。
- 2026-10-28 03:21 模式字节来自 `TTextMap2RealignLines` 等类的槽 0。0 不会在进入分发函数前被挡下。A4 仍为 `executing`。
- 2026-10-28 03:40 槽 0 对源字节 0、1、2、其他分别返回 0、1、2、3。0 和 3 都构造 Smart。A4 仍为 `executing`。
- 2026-10-28 03:49 源字节是 `TTextRules.FAlignKind`。值 0 返回 0 并构造 Smart。A4 仍为 `executing`。
- 2026-10-28 03:51 `+0x48` 是 `TTextSession` 继承的 `FRules`，不是那五个小类的字段。A4 仍为 `executing`。
- 2026-10-28 04:02 Quick 从文本类虚方法 `+0x10` 抄到的是 `FBools` 下标 1。A4 仍为 `executing`。
- 2026-10-28 04:04 这个字节对应属性 `NeverAlignDiffs`。`UseCloseness` 的下标是 3。A4 仍为 `executing`。
- 2026-10-28 04:25 `LeadWSSig` 到 `CaseSig` 读 `FBools` 的 4 到 8。语法元素索引 6 和 9 仍没有名字。A4 仍为 `executing`。
- 2026-10-28 04:40 索引 -4 到 -1 读四个空白开关。开关为 0 返回 0，否则返回 `CaseSig`。A4 仍为 `executing`。
- 2026-10-28 04:48 元素索引小于 11 时读 `TTextFormat` 继承的 `FBools`，下标是索引加 6。A4 仍为 `executing`。
- 2026-10-28 04:53 文本会话槽 `+0xc0` 在参数为 2 时返回 0。合并会话这个槽总是返回 1。A4 仍为 `executing`。
- 2026-10-28 04:59 十一项名称表不能直接把索引 6、9 叫成 Comment、LineNum。A4 仍为 `executing`。
- 2026-10-28 04:59 伪代码确认返回的是一个字：低字节是 `CaseSig` 或 1，高字节仍是标志。A4 仍为 `executing`。
- 2026-10-28 05:04 `TDiff` 的 `+100` 字段名是 `fCancelled`，类型是 Boolean。写入点还没有。A4 仍为 `executing`。
- 2026-10-28 05:07 `TDiff.Cancel` 把 `fCancelled` 写成 1，`Execute` 写成 0。A4 仍为 `executing`。
- 2026-10-28 05:10 名称表用的是 `TUiProgressBar.FState`，不是语法元素索引。A4 仍为 `executing`。
- 2026-10-28 05:13 元素索引是 `TTextGrammarItem.FElement`，Create 写成 -1。A4 仍为 `executing`。
- 2026-10-28 05:20 下标 0、1、2 是 `FContents` 的三个指针，不是增删改。A4 仍为 `executing`。
- 2026-10-28 05:40 `GetContents` 用 `TFileInSide` 取这三格：`fsLeft`、`fsRight`、`fsCenter`。`fsOutput` 是 `FOutput`。A4 仍为 `executing`。
- 2026-10-28 05:56 文本会话槽 `+0xc4` 在侧别 3 时按 `FSpec` 和 `FConverted` 选择 0、1、2。A4 仍为 `executing`。
- 2026-10-28 05:58 槽 `+0x4c` 读 `FConvertKindInt`。低字节 3 在 `TTextConvertKind` 里叫 `convertDFM`。A4 仍为 `executing`。
- 2026-10-28 06:08 语法元素 6、9 是 `CommentCaseSig`、`LineNumCaseSig`。A4 仍为 `executing`。
- 2026-10-28 06:12 自定义语法元素在 `FCustomElementCaseSigs` 里时，大小写位返回 0。A4 仍为 `executing`。
- 2026-10-28 06:00 元素类别位是名单和默认值的异或，为 0 时不读 `CaseSig`。A4 仍为 `executing`。
- 2026-10-28 06:05 `ProcessNeedRun` 把类别位和 `CaseSig` 写入 `FHandlings`。A4 仍为 `executing`。
- 2026-10-28 06:08 `GetIsSig` 从 `FHandlings` 抄出 `CaseSig` 和 `Sig`。A4 仍为 `executing`。
- 2026-10-28 06:11 `GetIsSig` 看 `Sig` 字节。两侧结果不同时读 `OrphansAlwaysSig`。A4 仍为 `executing`。
- 2026-10-28 06:13 两个标志都是 0 时等级字节是 5，只有等级为 5 才返回 1。A4 仍为 `executing`。
- 2026-10-28 06:15 `CompareTo` 发现 `CaseSig` 或 `Sig` 不同就返回 4，等级成为 5。A4 仍为 `executing`。
- 2026-10-28 06:17 行不存在时 `CompareTo` 经 `Exists` 返回 1。A4 仍为 `executing`。
- 2026-10-28 06:20 等级字节写到 `FCompareInfo` 每条记录的偏移 6。A4 仍为 `executing`。
- 2026-10-28 06:36 `TFileCompareStatus` 的 4 和 3 是 `fcsInsigMod`、`fcsNoMod`。侧别 2 写偏移 6，不是 `Status`。A4 仍为 `executing`。
- 2026-10-28 06:39 本类 `GetCompareStatus` 的槽 `+0xC0` 在参数为 2 时返回 0，只交回偏移 6。A4 仍为 `executing`。
- 2026-10-28 06:42 记录偏移 `0x14` 是行内 UTF-16 码元。两个字不同时 `CompareTo` 返回 4。A4 仍为 `executing`。
- 2026-10-28 06:44 等级不是 5 时，`0xa49ef0` 会推进外层的行号双字。A4 仍为 `executing`。
- 2026-10-28 06:45 对齐开始时等级是 3，两个行号双字是 0。A4 仍为 `executing`。
- 2026-10-28 06:50 侧别 0 和 1 取 `FSession.FContents` 的 `FLines`。A4 仍为 `executing`。
- 2026-10-28 06:53 两侧 `FStreamSize` 相加写入 `FProgressTotalSize`。A4 仍为 `executing`。
- 2026-10-28 06:55 `OrphansAlwaysSig` 非 0 且两侧 `GetIsSig` 不同时，等级直接成为 5。A4 仍为 `executing`。
- 2026-10-28 06:56 等级未到 5 时，还存在的一侧单独推进。A4 仍为 `executing`。
- 2026-10-28 06:59 `+0xAD` 为 1 时用 `FMap` 调用 `ProcessInfoOnly2Run`。A4 仍为 `executing`。
- 2026-10-28 07:02 `FNeeds` 前 5 字节有非 0 时清空 `FJobErrorMsg`。A4 仍为 `executing`。
- 2026-10-28 07:05 右侧内容在 `FSpecRightDetect` 非 0 时可以改写 `FSpec`。A4 仍为 `executing`。
- 2026-10-28 07:07 `FNeeds` 非 0 字节调用 `ProcessNeedRun` 后被清掉。A4 仍为 `executing`。
- 2026-10-28 07:08 父类 `ProcessNeedRun` 按下标 0、1、2 分发。A4 仍为 `executing`。
- 2026-10-28 07:10 下标 2 清掉二进制标志并选择 `FCodePage`。A4 仍为 `executing`。
- 2026-10-28 07:12 代码页 1200 或 1201 时保留，否则可能置 `FIsBinary`。A4 仍为 `executing`。
- 2026-10-28 07:13 `0x710188` 按文件头或零字节比例选择代码页。A4 仍为 `executing`。
- 2026-10-28 07:15 `<?xm` 的 `encoding=` 可以替换默认代码页 65001。A4 仍为 `executing`。
- 2026-10-28 07:26 `0x7108a4` 用 `CompareStringW` 在名字表里找代码页。A4 仍为 `executing`。
- 2026-10-28 07:29 `0x7b2e28` 在控制字节比例大于 0.02 时返回 1。A4 仍为 `executing`。
- 2026-10-28 07:31 下标 1 在特殊 `FSpec` 且 `FClipStream` 为 0 时调用 `0xdf90b8`。A4 仍为 `executing`。
- 2026-10-28 07:36 `+0xAD` 是 `FGenerateLevel`，值 1 的名字是 `genCompareInfo`。A4 仍为 `executing`。
- 2026-10-28 07:39 `FFormat+0x30/+0x34` 在 `TLineFileFormat` 里叫 `FCodePage`、`FCodePageDetect`。A4 仍为 `executing`。
- 2026-10-28 07:42 下标 2 结束时调用 `0x9ff390`，不是会话虚槽 0。A4 仍为 `executing`。
- 2026-10-28 07:44 `TLineFileList` 虚槽 `+0x30` 空返回，`+0x68` 是 `FHasBOM`。A4 仍为 `executing`。
- 2026-10-28 07:45 `0x9ff390` 把 `FParser.FHasBOM` 抄到行表的 `FHasBOM`。A4 仍为 `executing`。
- 2026-10-28 07:51 `0x9ff474` 从低字节 3 往下找同一份 `FLines`。A4 仍为 `executing`。
- 2026-10-28 07:54 `TFileOutput` 没有 `+0x1C` 和 `+0x20` 的字段名。A4 仍为 `executing`。
- 2026-10-28 07:55 `0x9ff45c` 取出格式对象后读 `+0x48`。A4 仍为 `executing`。
- 2026-10-28 07:57 `0x7a77d8` 按 `TStreamLineParser` 写入代码页和 `FCtrlZIsEOF`。A4 仍为 `executing`。
- 2026-10-28 07:58 `0x7b8f94` 不读新解析器，只把 `FRangeCount` 写成 1。A4 仍为 `executing`。
- 2026-10-28 07:59 新解析器经 `0x7b6848` 写到 `FParser`。A4 仍为 `executing`。
- 2026-10-28 08:01 压栈的 10 是元素个数，元素大小是 12。A4 仍为 `executing`。
- 2026-10-28 08:02 `FRanges` 的块头个数是 10，`FRangeCount` 写成 1。A4 仍为 `executing`。
- 2026-10-28 08:03 `0x7b8ef8` 按 12 字节走 `FRanges`。A4 仍为 `executing`。
- 2026-10-28 08:04 `0x7b8fe0` 把 `+0x10` 的 `FCount` 抄到 `+0x40`。A4 仍为 `executing`。
- 2026-10-28 08:05 读 `FCount` 前，`FIsLoaded` 为 0 就按 127 一组继续装。A4 仍为 `executing`。
- 2026-10-28 08:07 `0x7b6c30` 一组装 128 行，`0x7F` 是组内最后一项。A4 仍为 `executing`。
- 2026-10-28 08:03 `0x7bd9dc` 用下一项起点减去当前项起点。A4 仍为 `executing`。
- 2026-10-28 07:59 `0x6fee80` 在这里返回 10。A4 仍为 `executing`。

## N1 命名改名回归（2026-10-18）

- 首次 Configure 因 `xlsx_table_adapter_tests/test_xlsx_table_adapter.cpp` 的 CMake 残留路径退出码 1，根因和修复已记录于根目录 `BUILD_FAILURE_LOG.md`；修正为 `xlsx_adapter_tests/test_xlsx_adapter xlsx_adapter` 后重新 Configure 退出码 0，输出 `RESULT=CONFIGURE_READY`。
- N1 改名后的规范 Release Build 退出码 0，输出 `RESULT=HEADER_DEPENDENCIES_READY` 和 `RESULT=BUILD_READY`。
- 三个受影响专项已按串行顺序通过：`test_taskframework` 1/1（退出码 0）、`test_textcomparedialog` 1/1（退出码 0）、`test_comparewindow_ui` 1/1（退出码 0）。
- 当前仅确认 N1 改名后的配置、构建和受影响专项回归；完整 CTest、QML lint、Install、安装树审计、clean-PATH 及剩余命名批次仍未完成，A4 保持 `executing`，不进入发布门禁。
- N1 改名后的完整 CTest：`ctest --test-dir ..\\_build\\v3-msvc2022-release --output-on-failure` 退出码 0，`47/47` 通过，总耗时 135.83 秒；包含 `test_xlsx_adapter`、`test_comparewindow_ui`、Text/Folder/Table/Binary 和三档响应式测试。
- 当前状态：N1 改名回归已通过 Configure、Build、三个受影响专项和完整 CTest；QML lint、Install、安装树审计、clean-PATH 及剩余命名收口仍未完成，A4 保持 `executing`。
- N1 改名后的 QML lint：`pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase QmlLint` 退出码 0，输出 `RESULT=QMLLINT_READY`。
- 当前状态：N1 已通过 Configure、Build、受影响专项、完整 CTest 和 QML lint；Install、安装树审计、clean-PATH 及剩余命名收口仍待完成。
- N1 改名后的 Install：`pwsh -NoProfile -File .\\tools\\build_release.ps1 -Phase Install` 退出码 0，输出 `RESULT=INSTALL_READY`，安装树为 `..\\_install\\v3-msvc2022-release`。
- 当前状态：N1 已通过 Configure、Build、受影响专项、完整 CTest、QML lint 和 Install；安装树审计、clean-PATH 及剩余命名收口仍待完成。
- N1 改名后的安装树审计：`pwsh -NoProfile -File .\\tools\\audit_install.ps1 -RuntimeDir ..\\_install\\v3-msvc2022-release` 退出码 0，输出 `RESULT=INSTALL_AUDIT_READY`；审计 2263 个文件、185314104 字节，app-local 依赖 16 个，Qt6Core 哈希保持 `0CC62E841959FB8F6D366EA116C6F6BBC273E30F0EF90D8AA2E4ADEB81FD63F8`。
- 当前状态：N1 已通过 Configure、Build、专项、完整 CTest、QML lint、Install 和安装树审计；clean-PATH 及剩余命名收口仍待完成。
- N1 改名后的 clean-PATH：先通过 PowerShell 7 `[ScriptBlock]::Create()` 解析 `C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018.ps1`，再串行执行，退出码 0，输出 `RESULT=CLEAN_PATH_READY_WITH_HOST_SKIPS`。CLI/GUI 100%/150%/200% 通过，UiTest/WidgetTest 100% 通过；UiTest/WidgetTest 150%/200% 记录为 `SKIPPED_HOST_LIMIT`，原始日志目录为 `C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018_logs`。
- 当前状态：N1 命名改名的自动回归和安装树可达档已闭合；宿主限制下的 150%/200% 实窗证据、剩余命名批次、A4 其余功能证据和正式发布链仍未完成，A4 保持 `executing`。

## N2 命名与活动入口文件名收口回归（2026-10-18）

- 代码命名批次已完成 227 个自定义标识符映射；Qt/Win32/标准库/第三方 API、持久化键、CLI 参数、协议字段和兼容对象名保持原样。N2 的三个 Qt API 误分类已恢复，记录见根 `BUILD_FAILURE_LOG.md`。
- 内部 Qt 元对象测试钩子同步为新短名：`saveDifferenceImageToPath` → `saveDiffImage`、`firstVisibleLogicalOffsetChanged` → `firstOffsetChanged`；这两处只影响测试字符串调用，不改变外部协议或持久化格式。
- 活动脚本文件名已按 N2 文件名映射完成收口：`package_release.ps1`、`audit_install.ps1`、`verify_runtime.ps1`、`build_release.ps1`、`verify_toolchain.ps1`、`test_large_file.ps1`、`run_large_file.ps1`；历史复现脚本和历史失败记录旧路径保留。
- 验证：7 个活动脚本通过 PowerShell 7 `[ScriptBlock]::Create()` 语法检查；Toolchain 退出码 0；clean Configure 退出码 0；Release Build 退出码 0；完整 Test 47/47、退出码 0；QML lint 退出码 0；Install 退出码 0；安装树审计退出码 0（2263 个文件、185331549 字节、app-local 依赖 16 个）；重命名后的 `verify_runtime.ps1` CLI/GUI 100% 均退出码 0；`git diff --check` 退出码 0。
- 当前状态：N2 命名和活动入口文件名回归已闭合；A4 仍为 `executing`，尚未进入 Stage、Package、Audit、Extract、Publish、FormalAudit，也未更新版本号或 `Final_Releases/LATEST.txt`。
## N2 QML 桥接命名补漏（2026-10-18）

- 静态复审发现 `ModernNavigation.qml` 仍访问旧桥接名 `workspace.autoSavedSessionEntries` 和 `setHomeSessionLocked`，与已完成的 C++ `savedEntries`、`lockHome` 不一致；已同步 QML 函数、调用和属性访问。
- 修复后重新执行 QML lint、Build、完整 CTest、Install、安装树审计以及安装树 CLI/GUI 验证，均退出码 0；完整 CTest `47/47` 通过。A4 仍保持 `executing`，不进入发布门禁。- QML 补漏后的最终安装树审计为 2263 个文件、185333896 字节，app-local 依赖 16 个，Qt6Core 哈希保持 `0CC62E841959FB8F6D366EA116C6F6BBC273E30F0EF90D8AA2E4ADEB81FD63F8`。

## A4 后续执行入口（2026-10-18）

后续不再从聊天记录恢复执行顺序。A4 的实际操作、命令、停止条件、发布顺序和证据模板统一放在同目录的 [A4_RUNBOOK.md](A4_RUNBOOK.md)。本主记录继续负责目标、设计边界、验收矩阵和最终状态；操作卡负责“下一步做什么”。

当前执行顺序固定为：

1. 完成客户级旧结果和 `TaskId/SessionId/generation` 生命周期矩阵；
2. 补齐 ACL/权限错误的中文诊断矩阵；
3. 取得资源管理器跨窗口拖放的自动和可见实窗证据；
4. 在可达宿主上完成 760×520、1200×720、最大化及 100%/150%/200% 实窗验收；
5. 从受影响层重新执行完整源码门禁和 clean-PATH；
6. 将本记录改为 `implemented`；
7. 准备新版本元数据后依次执行 Stage、Package、Audit、Extract、Publish、FormalAudit；
8. FormalAudit 和材料一致性通过后，才更新 `Final_Releases/LATEST.txt` 并将本记录改为 `released`。

## 2026-10-28 08:22 发布门禁重跑

- 状态：本机可执行门禁已重跑，A4 仍为 `executing`。没有修改 Final_Releases，没有把 150%/200% 实窗写成通过。
- CTest：47 次 Test Passed。日志 `_build/v3-msvc2022-release/Testing/Temporary/LastTest.log`，08:13 至 08:15。
- QML lint：退出码 0，`RESULT=QMLLINT_READY`。
- 安装树审计：退出码 0，`RESULT=INSTALL_AUDIT_READY`，2263 个文件、185333896 字节。
- clean-PATH：CLI/GUI 的 1、1.5、2 均为退出码 0。UiTest 100% 为 31 passed、0 failed。WidgetTest 100% 退出码 0。150% 与 200% 的 UiTest/WidgetTest 为 `SKIPPED_HOST_LIMIT`，主屏工作区 1707x912。
- 下一步：150%/200% 实窗在当前主屏放不下。按项目规则，这两档没有通过前不能正式发布，不能更新 LATEST.txt。

## 2026-10-28 08:27 NextLine

- 状态：研究证据已写入模型记录第 106 节和第 107 节，A4 仍为 `executing`。没有修改生产代码，没有发布。
- `0x7a7b94` 旁边的名字字节是 `NextLine`。它调用 `0x7a7c80`。输出字节的取值来自 `0x0A`、`0x0D` 和 `0x1A` 的比较，不另起规则名。

## 2026-10-28 08:31 解析器第一个槽

- 状态：模型记录第 108 节。A4 仍为 `executing`，没有发布。
- `0x7a82b0` 返回 `EDX:EAX`。`+8` 为 0 时调用 `0x40d7c4`，否则直接减 `FStreamPosition`。不大于 0 的差值写成 0。

## 2026-10-28 08:32 解析器第二个槽

- 状态：模型记录第 109 节。A4 仍为 `executing`，没有发布。
- `0x7a83ac` 只有在传入的 64 位值和算出的差值不同时才改 `FStreamPosition`。`+10h` 写成传入高半右移 16 位。

## 2026-10-28 08:33 再读一块

- 状态：模型记录第 110 节。A4 仍为 `executing`，没有发布。
- `0x7a7a28` 把 `+10h` 清成 0。`+8` 为 0 时读取 `0x8000`，代码页 `0x4B1` 时交换字中的两个字节。`+8` 不是 0 时读取 `0x4000`。

## 2026-10-28 08:34 Copied

- 状态：模型记录第 111 节。A4 仍为 `executing`，没有发布。
- `0x7a7a08` 的名字字节是 `Copied`。它不读取行内容。`FTgtStream` 不是 0 时清掉 `FSrcStream`。

## 2026-10-28 08:35 首字节长度

- 状态：模型记录第 112 节。A4 仍为 `executing`，没有发布。
- `0x71074c` 不读内存。返回值只由字节区间决定，区间见模型记录。

## 2026-10-28 08:37 代码页分发

- 状态：模型记录第 113 节。A4 仍为 `executing`，没有发布。
- `0x70fb40` 只根据代码页选择 `0x70fb10` 的第一个参数是 0 还是 8。18 个数见模型记录。

## 2026-10-28 08:38 1200 与 1201

- 状态：模型记录第 114 节。A4 仍为 `executing`，没有发布。
- `0x710a08` 只在代码页为 1200 或 1201 时返回 1。第 113 节把这两个代码页直接归到 `EAX=8` 并不完整。

## 2026-10-28 08:39 替换字符串表

- 状态：模型记录第 115 节。A4 仍为 `executing`，没有发布。
- 下标 1 到 4 的初始字符分别是 `U+000D U+000A`、`U+000A`、`U+000D`、`U+000D U+000D U+000A`。没有把它们写成规则名称。

## 2026-10-28 08:40 同一张表的另一个使用者

- 状态：模型记录第 116 节。A4 仍为 `executing`，没有发布。
- `0x7a8578` 不是第 106 节那个 `RET` 对不上的回调。它按代码页决定按字符数乘 2 还是按 `0x710070` 的结果写入。

## 2026-10-28 08:41 交换字节

- 状态：模型记录第 117 节。A4 仍为 `executing`，没有发布。
- `0x710d40` 交换每个 UTF-16 字的高低字节。没有证明写回缓冲和原缓冲是不是同一块。
- 20261129-175016-336 Toolchain [passed]，退出码 0。全新配置前的本机工具链和脚本解析。后续为隔离旧产物和 Configure。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain。原始记录 work/a4_20261129/20261129-175016-336-Toolchain.log
- 20261129-175036-047 CleanTree [passed]，退出码 0。迁移旧构建与安装树，原有 10 月证据保留。下一步全新 Release Configure。 命令 pwsh -NoProfile -File ..\work\a4_20261129\fresh.ps1。原始记录 work/a4_20261129/20261129-175036-047-CleanTree.log
- 20261129-175045-408 Configure [passed]，退出码 0。全新独立 Release 配置。下一步 Build。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure。原始记录 work/a4_20261129/20261129-175045-408-Configure.log
- 20261129-175406-788 BuildRepro [passed]，退出码 0。生产修复前的全新 Release，包含新增专项，用于复现边界。下一步运行定向回归。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-175406-788-BuildRepro.log
- 20261129-175742-265 BeforeText [failed]，退出码 2。修复前定向诊断，覆盖跨代通知和真实临时文件 DACL；此结果不计实窗验收。 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o -,txt。原始记录 work/a4_20261129/20261129-175742-265-BeforeText.log
- 20261129-175824-225 ReproText [failed]，退出码 2。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproText.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproText.qtest.txt,txt。原始记录 work/a4_20261129/20261129-175824-225-ReproText.log
- 20261129-175906-898 ReproCancel [failed]，退出码 1。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproCancel.qtest.txt 命令 test_taskframework.exe cancelInvalid -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproCancel.qtest.txt,txt。原始记录 work/a4_20261129/20261129-175906-898-ReproCancel.log
- 20261129-180002-148 BuildFixture [passed]，退出码 0。修正测试对相同状态栏的观察点和子进程输出捕获，保留未修复生产代码进行定位。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-180002-148-BuildFixture.log
- 20261129-180045-491 ReproIdentity [failed]，退出码 2。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproIdentity.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproIdentity.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180045-491-ReproIdentity.log
- 20261129-180149-990 BuildFixed [passed]，退出码 0。A4 任务终态、读取/保存提示、拒绝后重试和回归代码。随后先执行受影响专项。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-180149-990-BuildFixed.log
- 20261129-180312-143 FixedIdentity [passed]，退出码 0。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedIdentity.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedIdentity.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180312-143-FixedIdentity.log
- 20261129-180313-622 FixedCancel [passed]，退出码 0。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedCancel.qtest.txt 命令 test_taskframework.exe cancelInvalid invalidInput sharedCancel -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedCancel.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180313-622-FixedCancel.log
- 20261129-180418-164 ScreenMeasure [passed]，退出码 0。只读测量当前会话可达屏幕的物理工作区与原生比例；专项仍由 Qt 实际窗口确认。 命令 pwsh -NoProfile -File ..\work\a4_20261129\display.ps1。原始记录 work/a4_20261129/20261129-180418-164-ScreenMeasure.log
- 20261129-180326-957 TextRegression [failed]，退出码 8。串行检查 Text、窗口、任务、编辑保存和报告。随后运行完整 CTest。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-180326-957-TextRegression.log
- 20261129-180636-562 WindowTiming [failed]，退出码 1。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/WindowTiming.qtest.txt 命令 test_comparewindow_ui.exe binaryEdit queuedRecompare -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/WindowTiming.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180636-562-WindowTiming.log
- 20261129-181024-113 BuildTiming [passed]，退出码 0。修正用例等待真实 Running 和窗口激活；接下来单跑两条断言。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-181024-113-BuildTiming.log
- 20261129-181102-555 FixedTiming [passed]，退出码 0。两项失败回归，原始断言见 work/a4_20261129/FixedTiming.qtest.txt；不代替整组与完整 CTest。 命令 test_comparewindow_ui.exe binaryEdit queuedRecompare -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\FixedTiming.qtest.txt,txt。原始记录 work/a4_20261129/20261129-181102-555-FixedTiming.log
- 20261129-181116-036 WindowRegression [passed]，退出码 0。保留一线程一代、真实 Running 及焦点断言；串行重跑五项。随后验证完整 CTest。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-181116-036-WindowRegression.log
- 20261129-181448-985 BuildViewport [passed]，退出码 0。构建实际 DPR 与 Text 小窗、大窗、最大化的几何回归；随后进行专项。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-181448-985-BuildViewport.log
- 20261129-181538-155 Viewport100 [passed]，退出码 0。有效 100% Text 实窗三种尺寸，日志含窗口 DPR 与客户区，截图在 viewport100。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-181538-155-Viewport100.log
- 20261129-181553-322 Viewport150 [passed]，退出码 0。有效 150% Text 760×520、1200×720、最大化；独立于 200% 整组门禁。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-181553-322-Viewport150.log
- 20261129-181625-686 Viewport200Partial [passed]，退出码 0。仅 200% 可达的小窗和最大化，不能替代 1200×720 或整套实窗；原生诊断在 Viewport200Partial.qtest.txt。 命令 test_comparewindow_ui.exe textViewport:compact textViewport:maximized -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\Viewport200Partial.qtest.txt,txt。原始记录 work/a4_20261129/20261129-181625-686-Viewport200Partial.log
- 20261129-181712-420 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-181712-420-TextSuite.log
- 20261129-181915-264 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-181915-264-Test.log
- 20261129-182231-945 BuildMenuTest [passed]，退出码 0。150%截图证实两行菜单，原图 BeforeMenus150.png；只补唯一性/祖先裁切断言，先在原生产代码复现。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182231-945-BuildMenuTest.log
- 20261129-182315-682 MenuRepro [failed]，退出码 1。以修复前代码验证截图中的重复菜单；不作发布依据。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182315-682-MenuRepro.log
- 20261129-182349-347 BuildMenus [passed]，退出码 0。构建 Text 单一菜单与复用的会话、设置、帮助入口；下一步复测实窗及祖先裁切。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182349-347-BuildMenus.log
- 20261129-182452-096 MenuCheck [failed]，退出码 1。实窗实际菜单数、宿主新建命令、三尺寸和裁切核对。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182452-096-MenuCheck.log
- 20261129-182537-058 BuildPathProbe [passed]，退出码 0。测试在裁切时打印真实控件与祖先尺寸，未改产品布局。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182537-058-BuildPathProbe.log
- 20261129-182620-665 PathProbe [failed]，退出码 1。仅打印路径栏裁切的实际控件/父框；等待复测，不代替整组。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport:compact。原始记录 work/a4_20261129/20261129-182620-665-PathProbe.log
- 20261129-182734-694 BuildPaths [passed]，退出码 0。修正嵌入 Text 路径框与图标按钮的尺寸冲突。随后复验菜单、控件裁切、独立页尺寸。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182734-694-BuildPaths.log
- 20261129-182853-740 Paths150 [passed]，退出码 0。复核 150% 三种尺寸所有路径按钮和正文完整显示，且仅一套菜单；截图 checked150。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182853-740-Paths150.log
- 20261129-182905-539 StandaloneText [passed]，退出码 0。单独验证 Text 独立页原有 22 像素路径、24/20 像素按钮和页头黄金尺寸。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^test_textcomparedialog$ --output-on-failure。原始记录 work/a4_20261129/20261129-182905-539-StandaloneText.log
- 20261129-182916-644 Paths100 [passed]，退出码 0。最终改动后有效 100% 的三尺寸与菜单实窗；截图 checked100。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182916-644-Paths100.log
- 20261129-182935-044 Paths200Partial [passed]，退出码 0。仅复验可达小窗/最大化的单套菜单与不裁切；截图 checked200、原始断言 Paths200Partial.qtest.txt；不等于 200% 整套。 命令 test_comparewindow_ui.exe textViewport:compact textViewport:maximized -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\Paths200Partial.qtest.txt,txt。原始记录 work/a4_20261129/20261129-182935-044-Paths200Partial.log
- 20261129-182957-273 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-182957-273-TextSuite.log
- 20261129-183157-819 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-183157-819-Test.log
- 20261129-183444-304 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-183444-304-QmlLint.log
- 20261129-183448-099 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-183448-099-Install.log
- 20261129-183536-898 BuildDropTest [passed]，退出码 0。验证可见的运行中拒绝提示、与对象名无关的右侧输入、中性区域依次补齐和非法路径不泄露。下一步先重现。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183536-898-BuildDropTest.log
- 20261129-183606-410 DropRepro [failed]，退出码 2。改生产路由前的定向断言，原生 QtTest 诊断 DropRepro.qtest.txt。 命令 test_comparewindow_ui.exe textDropSides runningDrop -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\DropRepro.qtest.txt,txt。原始记录 work/a4_20261129/20261129-183606-410-DropRepro.log
- 20261129-183733-294 BuildDropFix [passed]，退出码 0。Text 输入使用自己的显式左右标记、缺侧规则与中文可见拒绝提示，保留未保存保护；后续定向和完整复验。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183733-294-BuildDropFix.log
- 20261129-183838-887 BuildDropCases [passed]，退出码 0。补双文件替换拒绝和接受、编辑时保留原路径和未保存正文。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183838-887-BuildDropCases.log
- 20261129-183919-923 DropFixed [passed]，退出码 0。核对修复后两个失败用例，并覆盖编辑保护、双侧替换、身份和权限；原生断言 DropFixed.qtest.txt。 命令 test_comparewindow_ui.exe textDropSides textDropEvents runningDrop textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\DropFixed.qtest.txt,txt。原始记录 work/a4_20261129/20261129-183919-923-DropFixed.log
- 20261129-184050-496 ExplorerFixtures [passed]，退出码 0。隔离的三个文本、一个目录和空 Text 会话；只证明可重现输入已准备，不是 Explorer 手势证据。 命令 pwsh -NoProfile -File ..\work\a4_20261129\explorer_cases.ps1。原始记录 work/a4_20261129/20261129-184050-496-ExplorerFixtures.log
- 20261129-184114-664 DiffCheck [passed]，退出码 0。检查本轮跟踪文件差异的空白问题；不代表运行验证或发布审计。 命令 git.exe -C .. diff --check。原始记录 work/a4_20261129/20261129-184114-664-DiffCheck.log
- 20261129-183941-393 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-183941-393-TextSuite.log
- 20261129-184220-520 RouteAudit [failed]，退出码 1。核对活动 Text 拖放契约、中文可见状态，以及构建/运行/封包入口不调用 5.1 或旧脚本；不是发布目录审计。 命令 pwsh -NoProfile -File ..\work\a4_20261129\routes.ps1。原始记录 work/a4_20261129/20261129-184220-520-RouteAudit.log
- 20261129-184302-585 RouteAuditFixed [passed]，退出码 0。限定真实拖放入口并记录仍保留的 Qt 信号/恢复绑定；审计活动脚本与未改的三处核心。 命令 pwsh -NoProfile -File ..\work\a4_20261129\routes.ps1。原始记录 work/a4_20261129/20261129-184302-585-RouteAuditFixed.log
- 20261129-184419-880 ExplorerInput [passed]，退出码 0。正式验收测试输入在 ExplorerDrop，空会话含窗口校验要求的 Text 状态字段；早期 ExplorerCases 不用作入口。 命令 pwsh -NoProfile -File ..\work\a4_20261129\explorer_cases.ps1。原始记录 work/a4_20261129/20261129-184419-880-ExplorerInput.log
- 20261129-184150-849 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-184150-849-Test.log
- 20261129-184424-639 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-184424-639-QmlLint.log
- 20261129-184429-079 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-184429-079-Install.log
- 20261129-184434-482 InstallAudit [passed]，退出码 0。逐项审计候选安装树，非正式发布目录。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184434-482-InstallAudit.log
- 20261129-184435-240 ExplorerRegistry [passed]，退出码 0。仅当前用户隔离的临时注册表和候选路径，不等于 Explorer 跨窗口物理拖放。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 work/a4_20261129/20261129-184435-240-ExplorerRegistry.log
- 20261129-184436-419 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184436-419-CleanCli100.log
- 20261129-184437-387 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184437-387-CleanGui100.log
- 20261129-184438-660 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-184438-660-CleanUiTest100.log
- 20261129-184654-974 CleanWidgetTest100 [failed]，退出码 1。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-184654-974-CleanWidgetTest100.log
- 20261129-184902-917 BuildKeys [passed]，退出码 0。仅响应式 QtTest：确认真实窗口和路径焦点再发送 Escape，保留空闲窗口仍可见的断言。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-184902-917-BuildKeys.log
- 20261129-184944-248 Keys100 [passed]，退出码 0。先复测发生失败的有效 100% Widget 全组、实测 DPR 和嵌入 Text 几何，不含 200% 宿主跳过。 命令 pwsh -NoProfile -File ..\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-184944-248-Keys100.log
- 20261129-185048-201 KeysRegression [passed]，退出码 0。三档 offscreen 响应式专项；它们不替代实窗。Text 五项上次通过后产品未变，随后重跑完整套件。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^test_responsivecommands(_150|_200)?$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-185048-201-KeysRegression.log
- 20261129-185138-631 InstalledText [failed]，退出码 1。安装版 CLI 实比 Explorer 测试输入；相同原生退出 0、不同为语义退出 1，仅第二行不同；不代替 GUI 手势。 命令 pwsh -NoProfile -File ..\work\a4_20261129\cli_sample.ps1。原始记录 work/a4_20261129/20261129-185138-631-InstalledText.log
- 20261129-185219-955 TextSample [passed]，退出码 0。以实际进程管道和退出码验证安装版真文本结果，并保留两份 JSON。 命令 pwsh -NoProfile -File ..\work\a4_20261129\cli_sample.ps1。原始记录 work/a4_20261129/20261129-185219-955-TextSample.log
- 20261129-185100-867 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-185100-867-Test.log
- 20261129-185337-594 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-185337-594-QmlLint.log
- 20261129-185340-888 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-185340-888-Install.log
- 20261129-185346-192 InstallAudit [passed]，退出码 0。逐项审计候选安装树，非正式发布目录。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185346-192-InstallAudit.log
- 20261129-185346-868 ExplorerRegistry [passed]，退出码 0。仅当前用户隔离的临时注册表和候选路径，不等于 Explorer 跨窗口物理拖放。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 work/a4_20261129/20261129-185346-868-ExplorerRegistry.log
- 20261129-185347-952 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185347-952-CleanCli100.log
- 20261129-185348-952 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185348-952-CleanGui100.log
- 20261129-185350-366 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185350-366-CleanUiTest100.log
- 20261129-185557-345 CleanWidgetTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-185557-345-CleanWidgetTest100.log
- 20261129-185609-911 CleanCli150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185609-911-CleanCli150.log
- 20261129-185610-662 CleanGui150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185610-662-CleanGui150.log
- 20261129-185612-012 CleanUiTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1.5 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185612-012-CleanUiTest150.log
- 20261129-185830-250 CleanWidgetTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1.5。原始记录 work/a4_20261129/20261129-185830-250-CleanWidgetTest150.log
- 20261129-185846-611 CleanCli200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185846-611-CleanCli200.log
- 20261129-185847-487 CleanGui200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185847-487-CleanGui200.log
- 20261129-185848-967 CleanUiTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 2 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185848-967-CleanUiTest200.log
- 20261129-185849-695 CleanWidgetTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 2。原始记录 work/a4_20261129/20261129-185849-695-CleanWidgetTest200.log
- 20261129-185908-122 Final200Subset [passed]，退出码 0。最终候选，实际 200% 可达小窗与最大化；不计作 200% 的 UiTest 或 WidgetTest 整套。 命令 pwsh -NoProfile -File ..\work\a4_20261129\partial200.ps1。原始记录 work/a4_20261129/20261129-185908-122-Final200Subset.log
- 20261129-185919-811 CandidateHash [passed]，退出码 0。安装版 Compare 与同一构建完全一致，记录主窗与控件测试 SHA-256；不是正式发布。 命令 pwsh -NoProfile -File ..\work\a4_20261129\fingerprint.ps1。原始记录 work/a4_20261129/20261129-185919-811-CandidateHash.log
- 20261129-190450-114 StatusDocs [passed]，退出码 0。验证候选摘要链接、指纹和复测命令语法；不计入 Windows 或发布门禁。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-190450-114-StatusDocs.log
- 20261129-190706-371 ScanInputs [passed]，退出码 0。为 Explorer 运行中保护制作普通非稀疏文本试件；只写全新的试件目录，不是客户文件。 命令 pwsh -NoProfile -File ..\work\a4_20261129\scan_fixture.ps1 -Phase Prepare。原始记录 work/a4_20261129/20261129-190706-371-ScanInputs.log
- 20261129-190715-522 ScanTime [passed]，退出码 0。当前安装版 CLI 实测普通试件的时长和唯一差异行，只用于安排现场拖放时机。 命令 pwsh -NoProfile -File ..\work\a4_20261129\scan_fixture.ps1 -Phase Measure。原始记录 work/a4_20261129/20261129-190715-522-ScanTime.log
- 20261129-191050-435 FinalRecords [passed]，退出码 0。补试件实测后重查当前摘要链接、SHA-256、复测命令和正式目录启动说明；没有生成包。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-191050-435-FinalRecords.log
- 20261129-191607-646 FieldInputs [passed]，退出码 0。现场复测辅助文件，与当前候选同指纹；记录既有安装树清单，不进入正式 Stage。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_inputs.ps1。原始记录 work/a4_20261129/20261129-191607-646-FieldInputs.log
- 20261129-191731-359 FieldModules [passed]，退出码 0。只读采样本轮在跑的候选测试子进程的实际已加载模块路径；不启动或操纵另一个窗口。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_modules.ps1。原始记录 work/a4_20261129/20261129-191731-359-FieldModules.log
- 20261129-191713-423 FieldUi150 [passed]，退出码 0。在实际可达 150% 以安装树 DLL 验证现场复测入口；不代表 200% 或 Explorer。 命令 pwsh -NoProfile -File ..\work\a4_20261129\FieldCheck\run.ps1 -Mode UiTest -Scale 1.5 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-191713-423-FieldUi150.log
- 20261129-191951-787 FieldWidget150 [passed]，退出码 0。现场入口单独运行完整控件原生测试，校验当前 Text JSON 的实测 DPR。 命令 pwsh -NoProfile -File ..\work\a4_20261129\FieldCheck\run.ps1 -Mode WidgetTest -Scale 1.5 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-191951-787-FieldWidget150.log
- 20261129-192049-789 FieldReject [skipped-host-limit]，退出码 0。反例验收：旧 EXE 在启动前被拒，工作区不足时两个现场整组必须返回 3；本阶段只验证误报保护。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_limit.ps1。原始记录 work/a4_20261129/20261129-192049-789-FieldReject.log
- 20261129-192230-144 FieldDocs [passed]，退出码 0。现场命令、原始记录链接、同一候选的指纹和本轮启动说明核对。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-192230-144-FieldDocs.log
- 20261129-192936-016 Toolchain [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192936-016-Toolchain.log
- 20261129-192939-772 CleanTree [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\fresh.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192939-772-CleanTree.log
- 20261129-192940-321 Configure [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192940-321-Configure.log
- 20261129-192949-921 Build [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build -CleanFirst。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192949-921-Build.log
- 20261129-193240-533 Test [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193240-533-Test.log
- 20261129-193447-902 QmlLint [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193447-902-QmlLint.log
- 20261129-193451-287 Install [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193451-287-Install.log
- 20261129-193458-604 InstallAudit [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193458-604-InstallAudit.log
- 20261129-193459-264 ExplorerRegistry [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193459-264-ExplorerRegistry.log
- 20261129-193530-649 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193530-649-CleanCli100.log
- 20261129-193531-593 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193531-593-CleanGui100.log
- 20261129-193533-031 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193533-031-CleanUiTest100.log
- 20261129-193701-628 CleanWidgetTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193701-628-CleanWidgetTest100.log
- 20261129-193716-210 CleanCli150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193716-210-CleanCli150.log
- 20261129-193717-013 CleanGui150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193717-013-CleanGui150.log
- 20261129-193718-403 CleanUiTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1.5 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193718-403-CleanUiTest150.log
- 20261129-193852-280 CleanWidgetTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 1.5。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193852-280-CleanWidgetTest150.log
- 20261129-193910-420 CleanCli200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193910-420-CleanCli200.log
- 20261129-193911-232 CleanGui200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193911-232-CleanGui200.log
- 20261129-193912-806 CleanUiTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 2 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193912-806-CleanUiTest200.log
- 20261129-193913-647 CleanWidgetTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 2。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193913-647-CleanWidgetTest200.log
- 20261129-193938-553 partial200 [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\partial200.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193938-553-partial200.log
- 20261129-193940-947 cli_sample [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\cli_sample.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193940-947-cli_sample.log
- 20261129-193941-552 fingerprint [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\fingerprint.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193941-552-fingerprint.log
- 20261129-193942-050 sparse_range [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\sparse_range.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193942-050-sparse_range.log
- 20261129-194051-445 Stage [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Stage -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194051-445-Stage.log
- 20261129-194058-507 Package [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Package -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194058-507-Package.log
- 20261129-194100-785 Audit [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Audit -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194100-785-Audit.log
- 20261129-194103-417 Extract [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Extract -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194103-417-Extract.log
- 20261129-194108-490 Publish [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Publish -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194108-490-Publish.log
- 20261129-194118-616 FormalAudit [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase FormalAudit -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194118-616-FormalAudit.log
- 20261129-194134-107 FormalIdentity [passed]，退出码 0。复核 PE 版本、构建/安装/还原/正式 EXE、版本文件与目录结构。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\identity.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194134-107-FormalIdentity.log
- 20261129-194134-685 FormalDependencies [passed]，退出码 0。审计实际交付目录及 app-local Qt 依赖。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\audit_install.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194134-685-FormalDependencies.log
- 20261129-194135-306 FormalCli100 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194135-306-FormalCli100.log
- 20261129-194136-290 FormalGui100 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194136-290-FormalGui100.log
- 20261129-194137-631 FormalCli150 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194137-631-FormalCli150.log
- 20261129-194138-444 FormalGui150 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194138-444-FormalGui150.log
- 20261129-194139-932 FormalCli200 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194139-932-FormalCli200.log
- 20261129-194140-742 FormalGui200 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194140-742-FormalGui200.log
- 20261129-194142-256 FormalText [passed]，退出码 0。正式程序比较三行文本；A/A=0，A/B=1（只在第二行不同）。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\cli_sample.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare -Label formal。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194142-256-FormalText.log
