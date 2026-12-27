# Compare 构建与验证排障记录

> 仅保留当前工具链（Qt 6.8.3 / MSVC 19.44 / Windows SDK 10.0.26100 / CMake 4.3.1 / Ninja / Inno Setup 6.7.3 / pwsh 7.6.4）有效踩坑与防重发铁律；V1–V4 过期历史已由 Git 留档。

## 当前有效排障速查

1. **外层 PowerShell 5.1 剥离 `pwsh -Command` 内层双引号**：不要用单行内嵌复杂引号调用 `pwsh -Command`，将脚本写入临时 `.ps1` 后经 `[ScriptBlock]::Create()` 校验并用 `pwsh -NoProfile -File` 运行。
2. **`QPrinter(HighResolution)` 导致 PDF 导出卡死 80+ 秒**：Windows Print Spooler 查询极慢；PDF 导出必须使用纯软件 `QPdfWriter`（150 DPI）。
3. **新增工作区/会话字段未在对应模块 `workflowfactory`（`*_factory.cpp`）注册**：会导致 `WindowTests::workspaceRoundTrip` 或 `test_shell_e2e` 报“工作区页面参数缺失或包含未知字段”；新增任何可持久化的页面字段必须同步在模块工厂校验表中登记。
4. **`TableComparePage` 等控件测试禁止无意引入额外 `QTableWidget`**：部分既有 UI 测试存在 `findChild<QTableWidget*>() == 0` 断言。
5. **高 DPI 实窗尺寸限制**：`1200×760` 标准大窗在 200% 下可能受宿主物理工作区限制，须动态读取 `PerMonitorV2` 实屏并钳制（由 `test_dpi_real_samples.ps1` / `capture_ui.ps1` 自动执行），不可用 offscreen 结果冒充实窗证据。
6. **用户已有安装保护**：测试安装包升级/卸载前先检查本机是否存在用户既有安装（如 `D:\software\Compare\`），未经明确确认禁止执行静默覆盖或卸载。

---

## 新增失败记录（2026-12-06 起）

| 日期 | 阶段/步骤 | 原始错误摘要 | 根因 | 修复与复验结果 |
| --- | --- | --- | --- | --- |
| 2026-12-11 | `v6.2.0-5` `audit_install.ps1` | `运行包缺少 app-local 直接依赖：CRYPT32.dll` | `v6.2.0-4b` 新增 PE 只读证书解析（`peauthenticode.cpp` 链接 `crypt32`）与实机注册表只读快照（`regsnapshot.cpp` 链接 `advapi32`），使 `Compare.exe` 新增标准 Windows 系统直接依赖 `CRYPT32.dll` 与 `ADVAPI32.dll`，而 `audit_install.ps1` 原 `$systemDependencies` 仅列了 4 个系统 DLL。 | 将标准 Windows 系统 DLL `ADVAPI32.dll`、`CRYPT32.dll` 补充至 `Source/tools/audit_install.ps1` 的 `$systemDependencies`，复跑 `Toolchain` 与 `audit_install.ps1` 均通过（`25 direct / 19 app-local`）。 |
