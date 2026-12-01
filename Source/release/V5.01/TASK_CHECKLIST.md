# Compare V5.1 里程碑验收清单

构建号 `20261201_074415`。上一正式版为 `V5.00_20261129_224114`。本版完成阶段 A4 全部工作流页面的统一壳体、菜单与任务取消迁移。

## A4 迁移范围

| 批次 | 覆盖页面与能力 | 验收证据 |
| --- | --- | --- |
| A4-1 | 表格比较（`TableCompareDialog`）、文本编辑（`TextEditDialog`） | 接入 `CompareShell`、`ShellStatus` 与 `AppMenus`，CTest 与主窗回归全部通过。 |
| A4-2 | 五个只读查看器（`Image`、`Archive`、`Executable`、`Media`、`Registry`） | 修复 `ResponsiveCommandBar` 在 960px 断点的行高跳动；新增 `readonlyShell` / `readonlyLifecycle` 主窗回归；CTest 47/47 与 100%/150% 实窗全部通过。 |
| A4-3 | 三方合并工作流（`TextMergeDialog`、`TextMergeThread`、`FolderMergeDialog`） | 统一接入 `CompareShellHeader` / `ShellStatus` / `AppMenus` / `TaskCancellation`；150% 紧凑窗正文高度达标；新增 `mergeShell` / `mergeLifecycle` 主窗回归。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，pwsh 7.6.4、MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、16 个活动脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure` 与 `Build`（320/320）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 140.67 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 2,279 文件 / 185,979,708 字节；19 个直接依赖中 16 个随包部署，`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100% 与 150% 各 54/54 通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1516（nativeDpi=168），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 封包与正式目录审计 | `Stage → Publish → FormalAudit` 分别退出 0，零 ZIP；`RUNTIME_MANIFEST.txt` 与 `SOURCE_MANIFEST.txt` 逐文件校验通过。 |
| 最终目录 clean-PATH 验证 | 仅在 `Final_Releases/V5.01_20261201_074415/Compare` 执行 clean-PATH CLI 与 100%/150% GUI 验证，均通过并确认 `Compare.exe` SHA-256 与构建/安装一致。 |
