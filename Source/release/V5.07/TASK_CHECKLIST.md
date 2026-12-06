# Compare V5.7 里程碑验收清单

构建号 `20261206_163500`。上一正式版为 `V5.06_20261206_140500`。本版统一汇总并交付 **V5.7 文件夹子会话联动 + A5/A6 架构收口与性能基线 + F2a 目录批处理/多归档 + F3a 图像/表格进阶与统一打印 PDF 总线** 四大阶段成果，并升级安装向导的显式旧版检测与升级选择体验。

## V5.7 核心交付范围

| 阶段 / 批次 | 交付内容 | 验收证据 |
| --- | --- | --- |
| **V5.7-1 ~ V5.7-3** | 父子会话绑定与语义化子标签管理、子会话 `Ctrl+M` / `Ctrl+Alt+M` 原地连续翻页与 `Alt+Up` 返回父目录、文件夹缺失侧留空渲染、子会话 `Alt+Shift+R` / `Alt+Shift+L` 安全复制到对侧并前进、单侧文本斜线占位与右键常用入口。 | 47/47 CTest + 100%/150% Windows 实窗（`folderChildLifecycle` / `UiTest` / `FolderDialog` / `TextDialog`，`stderr=empty`）全部通过。 |
| **A5 + A6** | CMake 6 层单向静态库拆分与配置期依赖守卫、清理 4 处反射兼容层与 V1/V2 旧会话恢复回归、零学习全量实窗验收（11 控件页 + 主窗默认 54 项 + 扩展 18 项）、本机 4 GB 非稀疏二进制（1.15 GiB/s、130.1 MiB 峰值、4 ms 取消）与 5 万小文件目录（3,287/2,146 files/s、45 MiB 峰值、11 ms 取消）性能基线（见 `Source/docs/iterations/A5_A6_PLAN.md`）。 | 30 个非 UI 目标 PE 审计 `forbidden_imports=0` + 47/47 CTest + 100%/150% 全量实窗（24/24 + 54/54 + 20/20，`stderr=empty`）。 |
| **F2a-1 ~ F2a-3** | 文件夹目录树右键批处理与实时预览批量重命名（`folderrename`）、独立单文件 HTML 文件夹差异报告（GUI/CLI）、多格式只读归档比较与条目下钻（ZIP/ZIP64/TAR/TAR.GZ/TGZ/GZ/7z/RAR，零新增外部 DLL）。 | 48/48 CTest（90.31s）+ 30 非 UI PE 零越界 + 100%/150% `Folder`/`Archive` 实窗通过（`stderr=empty`）。 |
| **F3a-1 ~ F3a-3** | 图像实时像素详情条（原图坐标反变换）与忽略色/容差掩码及右键吸管；表格底部单元格级差异详情（自动数值差+一键忽略列）、表头拖拽重排/列显示与实时搜索过滤；统一 `PrintBus`（`QPrintPreviewDialog` + 高速 `QPdfWriter`）与 `Ctrl+P`/`Ctrl+K` 接入 5 大主力工作流 + Text 独立 HTML 报告；安装向导显式旧版检测/升级方式选择页与目标目录覆盖确认弹窗。 | 49/49 CTest（107.42s，`test_printbus` 0.16s）+ A5 守卫与 30 非 UI PE 零越界 + 100%/150% 实窗全部通过（`stderr=empty`）。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure`（4.3s，A5 6 层单向依赖守卫验证通过）与 `Build`（353/353）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | **49/49 全部通过**，0 失败，耗时 **107.42 秒**（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装、依赖与 PE 边界审计 | `Install` 退出 0，`audit_install.ps1` 审计 **211 文件 / 122,871,258 字节**；23 个直接依赖中 19 个随包部署（新增 app-local `Qt6PrintSupport.dll`），`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`；30 个非 UI PE 目标 `forbidden_imports=0`；`Compare.exe` 为 `4,858,368` 字节（SHA-256 `50D01880CA655C962DA4422D55F3843D638A5429A5818191D6760D4AAB6647FA`）。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100%（54/54，72.39s）与 150%（54/54，94.04s）全量通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1368（nativeDpi=144），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制（离屏 `test_responsivecommands_200` 已通过）。 |
| 封包、最终目录 clean-PATH 与旧版升级 E2E | 按 L2 门禁执行 `Stage → Publish → FormalAudit`（零 ZIP、清单与 `INSTALLER_SHA256.txt` 逐文件校验），并在 `Final_Releases/V5.07_20261206_163500` 完成 clean-PATH CLI/100%/150% GUI 及 V5.6 → V5.7 升级/卸载闭环实测（最终结果记录于根 `README.md` 与 `ITERATION_PLAN.md`）。 |
