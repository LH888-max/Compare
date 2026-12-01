# Compare V5.2 里程碑验收清单

构建号 `20261201_171500`。上一正式版为 `V5.01_20261201_074415`。本版完成 **2026 现代 Fluent UI 与深浅双主题全面升级**、**运行树精简** 以及 **Inno Setup 6 单文件安装包分发体系**。

## V5.2 核心交付范围

| 模块 | 交付内容 | 验收证据 |
| --- | --- | --- |
| 现代视觉与主题引擎（`apptheme`） | 新增 `apptheme.{h,cpp}`，支持 `System / Light / Dark` 三档主题（`QSettings("LiHao", "Compare")` 持久化 `appearance/themeMode`）、Win11 Fluent 浅/深 `QPalette` 与 QSS、Win32 DWM 深浅沉浸式标题栏（`DwmSetWindowAttribute`）。 | 主窗与设置页实时响应系统/手动切换；9 张真实 Windows 浅/深对比截图（主页、二进制、文本、文件夹、设置）均通过人工与视觉审核。 |
| 矢量 SVG 图标与 QML 现代主页 | 引入 `Qt6::Svg` 自绘矢量图标引擎与 `image://themeicon/` QML Provider，替换全部 `QStyle::SP_*` 旧图标；重构 `ModernNavigation.qml` 快捷卡片、会话详情卡、拖拽区与主题切换器；收口核心比较视图浅/深对比度与细滚动条。 | 修复深色列表文字对比度、菜单栏 `会话(S)` 图标遮挡、浅色进度条文字对比与紧凑命令栏按钮截断；全量主窗 UI 回归 54/54 通过。 |
| 运行目录精简与单文件安装包 | 剔除运行目录中的内部研发 `docs/`（2,000+ 文件）；新增全中文 `Source/installer/Compare.iss` 与 `Source/tools/build_installer.ps1`，接入 `package_release.ps1` 的 `Stage` / `FormalAudit`。 | 运行树从 V5.1 的 2,279 文件 / 185,979,708 字节精简至 **210 文件 / 121,371,986 字节**；生成单文件安装包 `Compare_V5.2_Setup_x64.exe`（约 48.6 MB）。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，pwsh 7.6.4、MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure` 与 `Build`（321/321）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 87.66 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 **210 文件 / 121,371,986 字节**；21 个直接依赖中 18 个随包部署（含 `Qt6Svg.dll` 与 `Qt6Core.dll`），`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100% 与 150% 各 54/54 通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1516（nativeDpi=168），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 安装包 E2E 闭环验证 | 实测 `Compare_V5.2_Setup_x64.exe`（50,947,735 字节）Per-User 静默安装到隔离临时目录 → 安装后 `Compare.exe` SHA-256 与构建树完全一致 → `manage_explorer_integration.ps1 -Action Audit` 通过 → `.bfcsession` 关联校验通过 → clean-PATH CLI 与 100% GUI 实跑通过 → `unins000.exe` 静默卸载后临时目录及全部 5 项 HKCU 注册表键自动清除（`RESULT=INSTALLER_E2E_VERIFIED`）。 |
| 封包与正式目录审计 | `Stage → Publish → FormalAudit` 分别退出 0，零 ZIP；`INSTALLER_SHA256.txt`、`RUNTIME_MANIFEST.txt` 与 `SOURCE_MANIFEST.txt` 逐文件校验通过。 |
| 最终目录 clean-PATH 验证 | 仅在 `Final_Releases/V5.02_20261201_171500/Compare` 执行 clean-PATH CLI 与 100%/150% GUI 验证，均通过并确认 `Compare.exe` SHA-256 与构建/安装一致。 |
