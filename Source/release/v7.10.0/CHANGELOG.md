# Compare 对比大师 v7.10.0 更新日志

构建号：`20261226_120500` · 发布日期：2026-12-26

## 架构与性能突破
- `SettingsStore` 内存镜像与防抖批量写回（4,000 次热读 `5 ms`，`directOpens = 0`）；全仓单层 `qApp` 缓存 QSS；全局事件过滤器前置 `event->type()` 早退。
- 通用 DPR 感知离屏缓存 `CachedOverviewLane`：`DiffOverviewWidget` 20k 差异单帧渲染 `0.013 ms/帧`。
- 二进制 `Chunks` 长驻共享只读句柄 + `256 KiB` 滑窗页缓存 + 挂起恢复路径修复 + 关标签句柄确定性释放；`UndoStack` 块级 `BlockCommand`（16 MiB 覆盖 `1 ms`）；`HexViewPainter` `QGlyphRun` 批绘（4.7 MB 全差异 `1.05 ms/帧`）；`>4 MiB` 后台原子流式保存。
- 图像对比单次解码、瓦片棋盘格、视口裁剪 DPR 缓存与异步单侧预览（4K `800%` 卷帘 `0.509 ms/帧`、F7/F8 `0.165 ms/步`）。
- 文本对比视口切片 `ExtraSelections`（`32` 个）、后台对齐预处理与单次 `setPlainText`（50k 高差异滚动 `1.628 ms/帧`）、结构化树 `≤ 2,000` 节点自动展开上限、三方合并冲突虚拟化与异步预览。
- 表格与文件夹模型去正则/热分配（50k 行 `0.228 ms` / `1.463 ms`、同列排序幂等短路 `0.0001 ms`），清零全仓非虚拟大表；同步冲突覆写纯内存刷新；`AsyncTaskHost` 33 ms 进度节流。

## 交互体验与自动化护栏
- 嵌入 Windows `longPathAware + PerMonitorV2` 清单与单实例 IPC 标签复用；`SmoothScroll` 拖拽自动让位；全 12 页防闪白原位重比、单 `Esc` 责任链、分屏快捷键作用域隔离、引号路径规范化、智能目录记忆与三级反馈。
- 新增静态热路径秒检 `audit_perf_hotpaths.py`（14 条规则 `69 → 0` 违规清零并接入 `lint_diff.ps1`/pre-commit）与永久 CTest 套件 `test_perf_budgets`、`test_ux_contracts`。
- 通过两轮独立对抗审查（4 P0 / 6 P1 全部修复并补齐回归断言），并确立「L2 发版前置独立对抗审查」长期工程规则。
