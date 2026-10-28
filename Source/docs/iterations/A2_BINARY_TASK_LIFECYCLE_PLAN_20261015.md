# A2 Binary 任务生命周期统一计划

计划编号：A2-BINARY-TASK-LIFECYCLE-20261015  
规划日期：2026-10-15  
状态：历史记录 `implemented`；A2 已纳入 V4.01 正式发布，正式证据见 `Final_Releases/V4.01_20261015_000000/BUILD_INFO.txt` 和 `TASK_CHECKLIST.md`。  
前置依据：`A1_BINARY_SHELL_PLAN_20261014.md`、`Source/src/taskframework.*`、`Source/src/comparethread.*`。

## 1. 唯一主目标

让 Binary GUI 的真实比较任务使用同一个取消 token、统一的任务终态和结构化进度边界；页面关闭、会话切换和用户取消都只通过该任务句柄请求取消。A2 不迁移其他工作流，不改变 Binary 比较结果或结果存储。

## 2. 当前事实与假设

- `CompareThread` 已调用 `CompareTaskController::execute`，但 `compareFiles` 仍由线程自己的 `std::atomic_bool` 接收取消，框架的 `TaskCancellation` 没有成为唯一取消来源。
- `CompareTaskController` 当前是同步执行器；A2 保留现有 QThread 作为后台承载，只把取消、进度和终态接到 typed Binary task bridge，不在本轮扩展通用调度器。
- CLI 继续保留现有同步比较入口；GUI 和 CLI 共享 Binary 选项/结果语义，不要求本轮重写 CLI 线程模型。

## 3. 允许与禁止范围

允许修改：`Source/src/comparethread.*`、`Source/src/taskframework.*` 中 Binary 任务所需最小接口、`Source/src/comparewindow.*` 的任务句柄连接、Binary/TaskFramework 测试和本计划证据。

禁止修改：Binary 算法、差异区间定义、64 位偏移、读取块/内存上限、ResultSink 格式、Text/Folder/Table 或其他工作流线程、会话 JSON 字段和正式发布目录。

## 4. 验收矩阵

| 编号 | 验收内容 | 证据 |
| --- | --- | --- |
| A2-TASK-01 | GUI Binary 任务只有一个取消 token，取消后 CompareTaskController 与比较结果均进入 Canceled | TaskFramework/CompareThread 测试 |
| A2-TASK-02 | 任务状态只按 Created→Running→Completed/Failed/Canceled 收口，迟到结果不能覆盖新会话 | 生命周期 QtTest |
| A2-TASK-03 | 进度事件带 total/current/elapsed，GUI 继续节流显示，不阻塞取消 | Binary UI/任务测试 |
| A2-TASK-04 | 页面关闭、切换和用户取消使用同一请求路径，线程正常退出，不强制终止 | CompareWindow UiTest |
| A2-REG-01 | Binary 黄金结果、编辑保护、旧会话/工作区恢复不变 | 既有专项 + 完整 CTest |
| A2-REG-02 | A1 typed 拖放侧别和中文拒绝不回归 | `test_comparewindow_ui` |
| A2-REG-03 | 不宣称 A3 ResultStore 范围查询或正式发布完成 | 计划/发布材料审查 |

## 5. 执行顺序与停止条件

1. 基线：Toolchain、全新 Configure/Build、完整 CTest 和 A1 Binary/UI 专项必须先通过。
2. 将 `CompareThread` 的取消回调改为共享 `TaskCancellation`，补状态/取消/迟到结果测试。
3. 运行受影响专项，再运行完整 CTest、QML lint、Install、clean-PATH 和可达实窗门禁。
4. 任一取消、关闭、结果或构建失败立即停止下游，原始日志写入 `BUILD_FAILURE_LOG.md`。
5. A2 只能置为 `implemented` 或 `blocked`；Stage/Package/Publish/FormalAudit 未完成前不能置为 `released`。

## 6. 退出条件

A2 只有在 A2-TASK-01 至 A2-REG-03 有实际日志或测试证据、未改变 A1 语义、且未把 A3 结果范围查询写成完成时，才能进入 A3 规划回合。

## 7. 实际执行证据（2026-10-15）

- A2-TASK-01：`CompareThread` 删除独立 `std::atomic_bool`，统一使用 `comparetask::TaskCancellation`；取消请求同时进入 `CompareTaskController::execute` 和 `compareFiles` 回调。新增回归测试验证预先取消最终发出 `compareCanceled` 且没有 `compareFailed`。
- A2-TASK-02/A2-TASK-03：完整 CTest 47/47、`test_taskframework`、`test_comparewindow_ui` 和安装树 UiTest 100%/150%/200% 均通过；进度和界面节流路径未改变。
- A2-TASK-04：安装树 clean-PATH CLI/GUI 100%/150%/200% 通过；真实窗口 UiTest 三档通过，既有关闭/切换/取消保护回归通过。
- A2-REG-01/A2-REG-02：Binary 黄金比较、会话/编辑保护、A1 typed 拖放和中文边界在完整 CTest 与 UI 套件中保持通过。
- A2-REG-03：A3 ResultStore/范围查询没有在本轮实现；QML lint、Install、安装树审计已通过，但 Stage/Package/Publish/FormalAudit 尚未执行。

退出结论：A2 达到 `implemented`，可以进入 A3 规划回合。150%/200% WidgetTest 的宿主屏幕限制沿用 `BUILD_FAILURE_LOG.md` 记录，未把离屏通过替代真实窗口证据；正式版本和 `LATEST.txt` 不变。
