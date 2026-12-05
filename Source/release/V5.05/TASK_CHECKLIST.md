# Compare V5.5 里程碑验收清单

构建号 `20261205_194500`。上一正式版为 `V5.04_20261203_142500`。本版完成 **V5.5 2026 Win11 Fluent 2 现代旗舰版里程碑**（视觉底座与图标焕新、Win11 一体化窗口骨架与僵尸按钮清零、文本/合并/文件夹/表格/图像/Hex 核心视口升级、现代主页 + `Ctrl+K` 全局命令面板 + Win11 卡片式设置页）。

## V5.5 核心交付范围

| 批次 | 交付内容 | 验收证据 |
| --- | --- | --- |
| V5.5-U1 视觉底座 | 去底板 Win11 Fluent 2 双面板图标（含 16/24/32px 精调）、双态 SVG 图标集、浅/深 Design Tokens 与可选系统强调色、`Cascadia Mono` 字体栈及 7 项视觉硬伤清零。 | 47/47 CTest + QML lint + 100%/150% 实窗全通过（`stderr=empty`）。 |
| V5.5-U2 窗口骨架 | Win11 38px 一体化标题栏（会话标签入顶栏、Mica Alt / Win10 降级、原生 Snap Layouts）、紧凑 `≡` 主菜单（`Alt` 唤出/常驻切换）、全工作流 2 层极简顶栏、单层 26px 状态栏、默认启动进主页及全部 P2 永久置灰僵尸按钮清零。 | 47/47 CTest + QML lint + 100%/150% 实窗（默认 UiTest、U2 专项 26/26、ResponsiveCommands 与 8 对话页）全通过（`stderr=empty`）。 |
| V5.5-U3 核心视口 | U3-a 40px 贝塞尔 `DiffRibbon` + hover 复制胶囊 + 共享 9 语言语法高亮（含 `TextMergeDialog`）+ 轻盈折叠条；U3-b 圆角状态胶囊徽标 + 矢量文件图标 + 默认收起日志抽屉；U3-c 图像棋盘格底 + 卷帘滑块/洋葱皮三模式 + Hex 8+8 参考线与 ASCII 联动选框。 | 全量与受影响 CTest + 100%/150% 实窗（`Text`/`TextMerge`/`Folder`/`Table`/`Image`/`ResponsiveCommands`/`textViewport`/`hexViewport`）全通过（`stderr=empty`）。 |
| V5.5-U4 主页、命令面板与设置页 | QML 主页动态强调色与 Hero 拖放区、`Ctrl+K` 全局命令面板（`CmdPalette`）、Win11 左侧导航轨五分区卡片式设置页（含等宽字体/字号实时预览与持久化）。 | 47/47 CTest + QML lint + 100%/150% 实窗（`settingsScope`/`commandPalette`/`u2ShellSkeletonRegression`/`clipboardCompare`/`ResponsiveCommands`）全通过（`stderr=empty`）。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure`（3.9s）与 `Build`（325/325）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 107.01 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 **210 文件 / 122,103,634 字节**；22 个直接依赖中 18 个随包部署（含 Windows 核心系统 DLL `KERNEL32`/`USER32`/`SHELL32`/`VERSION`），`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100% 与 150% 全量通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1368（nativeDpi=144），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 简体中文安装包 E2E 闭环验证 | 实测 `Compare_V5.5_Setup_x64.exe` Per-User 静默安装到隔离临时目录 → 安装后 `Compare.exe` SHA-256 与构建树一致 → `manage_explorer_integration.ps1 -Action Audit` 与 `.bfcsession` 关联校验通过 → clean-PATH CLI 与 100% GUI 实跑通过 → `unins000.exe` 静默卸载清理完成（`RESULT=INSTALLER_E2E_VERIFIED`）。 |
| 封包与正式目录审计 | `Stage → Publish → FormalAudit` 分别退出 0，零 ZIP；`INSTALLER_SHA256.txt`、`RUNTIME_MANIFEST.txt` 与 `SOURCE_MANIFEST.txt` 逐文件校验通过。 |
| 最终目录 clean-PATH 验证 | 仅在 `Final_Releases/V5.05_20261205_194500/Compare` 执行 clean-PATH CLI 与 100%/150% GUI 验证，均通过并确认 `Compare.exe` SHA-256 与构建/安装一致。 |
