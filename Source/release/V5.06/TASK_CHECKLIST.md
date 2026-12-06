# Compare V5.6 里程碑验收清单

构建号 `20261206_140500`。上一正式版为 `V5.05_20261205_194500`。本版完成 **V5.6 丝滑体验、全链路安全与无缝升级里程碑**（性能与拖拽丝滑化、P0 安全/快捷键/全中文化/深色可读性、2026 现代主页重构与 Beyond Compare 肌肉记忆、内容下钻预览与安装包自动检测卸载旧版无缝升级）。

## V5.6 核心交付范围

| 批次 | 交付内容 | 验收证据 |
| --- | --- | --- |
| V5.6-1 性能与拖拽丝滑化 | `apptheme` 令牌/字体/SVG 缓存化、`FolderResultModel` 单遍 $O(N)$ 哈希分桶建树去卡顿、8 表去无界 `ResizeToContents`、`RowDifferenceOverview` 差异行缓存、`HexViewWidget` 持久只读句柄、`ImageCompareDialog` 缩放防抖去冗余拷贝、全局 `QSplitter` 6px 拖拽热区与文本水平分栏、`FolderMergeDialog` 扫描/执行后台线程化与取消支持。 | 47/47 CTest（108.36s）+ 100%/150% 实窗（Folder/Image/FolderMerge/Text/Responsive + UiTest 12/12）全部通过（`stderr=empty`）。 |
| V5.6-2 P0 安全、快捷键与深色可读性 | 修复 `Ctrl+K` 冲突与顶栏搜索入口、`Ctrl+S` 优先保存活动脏编辑、收窄 Binary 编辑快捷键作用域、修复 `FolderMerge` 取消清空路径、升级脏标签保存并关闭/放弃/取消三态确认与 Binary 拖入保护、加载 `qt_zh_CN`/`qtbase_zh_CN` 翻译并清零残余英文、修复 5 视图深色硬编码浅色背景与 3 弹窗原生边框。 | 47/47 CTest（102.89s）+ 100%/150% 实窗（TextEdit/Registry/Archive/Executable/Media/Responsive + UiTest 7/7）全部通过（`stderr=empty`）。 |
| V5.6-3 2026 主页重构与 BC 肌肉记忆 | 移除 `ModernNavigation.qml` 冗余第 3 顶栏、960px 居中平衡布局、左侧专注会话、补齐第 11 工作流、深色主按钮高对比、`CmdPalette` 透明圆角、28px 舒适行高、11 页路径回车即重比、`Ctrl+W`/`Ctrl+Tab`/`Ctrl+R`/`Ctrl+L`、`Hex`/`PairedResultView` `Ctrl+C` 与右键菜单、干净态无缝拖放替换、切离 Binary 完整保留现场。 | 47/47 CTest + QML lint（0 警告）+ 100%/150% 实窗（`ResponsiveCommands` + `UiTest` 19/19）全部通过（`stderr=empty`）。 |
| V5.6-4 内容下钻预览与安装包无缝升级 | 文件夹单侧独有文件双击打开内容（文本/图像/二进制）、ZIP/ZIP64 条目临时解压（64 MiB 边界、退出清理）下钻路由比较、文本 `DiffRibbon` 悬停胶囊就地原子采纳（`Ctrl+Z`/`Ctrl+S`）与窗格内 `Ctrl+F`/`F3`/`Shift+F3`/`Ctrl+G`、`Compare.iss` 互斥锁 + 自动静默卸载旧版 + `[InstallDelete]` + `.bfcworkspace` 关联。 | 47/47 CTest（98.15s）+ 100%/150% 实窗（Archive/Folder/Text/Image/Responsive + UiTest 12/12）全部通过（`stderr=empty`）。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure`（4.6s）与 `Build`（325/325）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 99.75 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 **210 文件 / 122,175,314 字节**；22 个直接依赖中 18 个随包部署，`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`；`Compare.exe` 为 `4,610,048` 字节（SHA-256 `C2C36C8E3DE8CE7F1A58093C779B770FEA393E73DEE4C2852BE667B5A9EA8361`）。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100%（54/54，78.29s）与 150%（54/54，89.38s）全量通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1368（nativeDpi=144），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 封包、最终目录 clean-PATH 与旧版升级 E2E | 按 L2 门禁执行 `Stage → Publish → FormalAudit`（零 ZIP、清单与 `INSTALLER_SHA256.txt` 逐文件校验），并在 `Final_Releases/V5.06_20261206_140500` 完成 clean-PATH CLI/100%/150% GUI 及 V5.5 → V5.6 覆盖升级/卸载闭环实测（最终结果记录于根 `README.md` 与 `ITERATION_PLAN.md`）。 |
