# Compare 构建与验证排障记录

> 仅保留当前工具链（Qt 6.8.3 / MSVC 19.44 / Windows SDK 10.0.26100 / CMake 4.3.1 / Ninja / Inno Setup 6.7.3 / pwsh 7.6.4）有效踩坑与防重发铁律；V1–V4 过期历史已由 Git 留档。

## 当前有效排障速查

1. **外层 PowerShell 5.1 剥离 `pwsh -Command` 内层双引号**：不要用单行内嵌复杂引号调用 `pwsh -Command`，将脚本写入临时 `.ps1` 后经 `[ScriptBlock]::Create()` 校验并用 `pwsh -NoProfile -File` 运行。
2. **`QPrinter(HighResolution)` 导致 PDF 导出卡死 80+ 秒**：Windows Print Spooler 查询极慢；PDF 导出必须使用纯软件 `QPdfWriter`（150 DPI）。
3. **新增工作区字段未在 `CompareWindow::validateWorkspaceForWindow()` 注册**：会导致 `WindowTests::workspaceRoundTrip` 报“工作区页面参数缺失或包含未知字段”；新增任何可持久化的页面字段必须同步注册校验。
4. **`TableCompareDialog` 等控件测试禁止无意引入额外 `QTableWidget`**：部分既有 UI 测试存在 `findChild<QTableWidget*>() == 0` 断言。
5. **Windows 200% 实窗尺寸限制**：当本机物理工作区为 `2560×1368`（144 DPI）时，`1200×760` 标准大窗在 200% 下受宿主屏幕限制，不可用 offscreen 结果冒充 200% 实窗证据。
6. **用户已有安装保护**：测试安装包升级/卸载前先检查本机是否存在用户既有安装（如 `D:\software\Compare\`），未经明确确认禁止执行静默覆盖或卸载。

---

## 新增失败记录（2026-12-06 起）

| 日期 | 阶段/步骤 | 原始错误摘要 | 根因 | 修复与复验结果 |
| --- | --- | --- | --- | --- |
| — | — | 暂无新记录 | — | — |
