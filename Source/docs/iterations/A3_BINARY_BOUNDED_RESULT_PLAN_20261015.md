# A3 Binary 结果有界查询计划

计划编号：A3-BINARY-BOUNDED-RESULT-20261015  
规划日期：2026-10-15  
状态：历史记录 `implemented`；A3 已纳入 V4.01 正式发布，正式证据见 `Final_Releases/V4.01_20261015_000000/BUILD_INFO.txt` 和 `TASK_CHECKLIST.md`。  
前置依据：`A2_BINARY_TASK_LIFECYCLE_PLAN_20261015.md`、`ARCHITECTURE_DIRECTION_20261014.md`。

## 1. 唯一主目标

让 Binary/Hex 结果通过增量 ResultStore、稀疏索引和按偏移/可见范围读取提供正文与导航数据；生产 GUI 不再为了显示一个范围而回载全部差异结果。比较结果语义、64 位偏移和有界读取保持不变。

## 2. 不变语义与边界

- 不改变差异区间、长度差异、首差异、取消和未保存编辑语义。
- 结果预算包含分片、索引、可见窗口和磁盘临时空间；不能用 `readAll()` 作为生产 View 数据入口。
- 结果损坏、磁盘不足、取消和会话切换必须以中文错误或明确终态返回；客户 100GB/300GB 仍需客户机器证据。

## 3. 允许与禁止范围

允许修改 Binary ResultStore/Reader、Hex ViewModel、A3 专项测试和必要的 Application 适配。禁止迁移 Text/Folder/Table、改变算法、引入远程/VFS、增加新格式或把 A3 与视觉 Token 重构混合。

## 4. 验收矩阵

| 编号 | 验收内容 | 证据 |
| --- | --- | --- |
| A3-RESULT-01 | 结果按分片追加并可通过稀疏索引定位范围 | ResultStore 单测 |
| A3-RESULT-02 | Hex 正文只读取可见窗口，首差异/上一处/下一处不全量回载 | Binary/Hex UI 测试与诊断 |
| A3-RESULT-03 | 取消、损坏分片、磁盘空间不足和会话切换不污染当前 View | 失败/恢复测试 |
| A3-RESULT-04 | 高偏移、密集差异、长短文件结果与现有黄金数据等价 | 串行 A/B 与黄金数据 |
| A3-REG-01 | A1/A2 任务状态、typed 拖放和中文边界不回归 | 完整 CTest/UiTest |
| A3-REG-02 | 本机只声明有界回归和客户验证条件，不冒充客户大文件通过 | 发布材料审查 |

## 5. 停止条件

如果范围查询仍需从结果文件头顺序扫描、内存预算无法测量、旧会话结果不兼容或必须重写比较算法，停止执行并回到新的规划回合。

## 6. 退出条件

A3 只有在结果正确性、范围读取、资源预算、取消/恢复、A1/A2 回归和完整发布证据分别通过后，才能进入 A4 页面逐类迁移；未完成项保持 `implemented`/`blocked`，不改写成正式发布。

## 7. 实际执行证据（2026-10-15）

- A3-RESULT-01：`SegmentedFileResultSink` 保留既有分片二进制格式，在内存中登记每 64 个分片一个检查点；新增 130 分片高偏移范围测试，验证从检查点读取仍得到正确结果。
- A3-RESULT-02：`readRange()` 从最近检查点开始读取，在分片偏移达到范围末端时停止；`TaskResultViewModel::dataInRange()` 的既有接口和调用方不变。
- A3-RESULT-03/A3-RESULT-04：既有损坏分片校验、范围读取、Binary 黄金数据、完整 CTest 47/47 和 A1/A2 UI 回归通过；未改变比较算法、差异语义或会话格式。
- A3-REG-01：A1 typed 拖放、A2 共享取消 token、完整 CTest、QML lint、Install 和安装树审计均通过；安装树 clean-PATH CLI/GUI 100% 通过。
- A3-REG-02：本轮只取得本机有界回归和客户验证条件；没有客户 100GB/300GB 证据，也没有生成候选包或更新 `LATEST.txt`。

退出结论（历史快照）：A3 达到 `implemented`，A0/A1/A2/A3 三个架构版本的代码/专项门禁已完成；当时的下一阶段为 A4 规划回合，Stage/Package/Publish/FormalAudit 尚未执行。随后 A1/A2/A3 已纳入 V4.01 正式发布，当前状态以 V4.01 正式证据为准。
