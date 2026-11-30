# V4.03 客户反馈维护：比较界面与实际操作一致

2026-11-29；基线 V4.02_20261129_192657；候选 V4.03_20261129_203709。唯一主目标是修复此次客户实际操作暴露的两处界面错误，不是 Folder 全页迁移。先复现、再修正。发布前仍以 LATEST 为准。

- Folder：一个本地目录投到左/右结果表，应与投到同侧路径框等价。空侧直接填；已有不同目录只确认目标侧；拒绝保留两侧。双目录、非目录、列表外和其他页面保持原行为。已有 V4.02 Windows 窗口级复现两次，见上次 FolderDrop 诊断。
- Binary：真实后台比较结束、结果可读后，进度和标签不能还显示“比较中”；任务在运行时不能提前报完成。区分完整完成、取消、失败和达到上限提前停止；保留差异导航。复用原比较、扫描范围、内存和文件安全规则。
- 仅用临时目录和文件，不接触客户数据、不修改系统缩放。拖放用 Qt 事件投到真实 Windows 窗口，不是从资源管理器手动跨窗拖放。
- 状态：**两项修复已验证；不单独发布 V4.03。** 按用户决定，待下一个大版本迭代完成并通过发布验收后一起发布。本轮不生成客户包、不改正式目录或 LATEST、不向远端推送本候选。正式版仍为 V4.02。

## 本机结论

| 验证项 | 实际结果 |
| --- | --- |
| 原问题与修复 | 生产逻辑未改时，右栏和二进制终态共 6 个断言失败。修复后，100%、150%、200% 的专项实窗每档 15 项通过，0 失败、0 跳过。左右列表覆盖填入、拒绝、确认；长短文件、相同文件、两个空文件均等到真实比较线程销毁，再核对标签与进度。另用控件测试核对取消、失败和提前停止的文字与进度。 |
| 构建和运行 | 全新配置、清理后 Release 构建、完整 CTest（47/47，147.65 秒）、QML lint、安装及依赖审计分别通过。安装版三档缩放的 clean-PATH 命令行和实窗启动均通过；用临时文件实比，相同退出 0，不同退出 1。 |
| 额外实窗与边界 | 100%、150% 每档完整主窗 48 项、控件 4 项通过，无失败或跳过。200% 可用工作区为 1280×684，小窗与最大化专项通过；标准大窗所需高度超过工作区，整组主窗和控件测试均跳过，不计通过。未做 Explorer 手工跨窗口拖放，未用客户原始文件。 |

[原始阶段与日志](D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/STAGES.md)（含各阶段退出码）。

## 逐阶段回执

- 204212-351 Toolchain [passed] rc=0；新一轮工具链检查 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Toolchain；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204212-351-Toolchain.log
- 204216-361 Configure [passed] rc=0；全新配置；项目脚本拒绝重复使用已有构建树 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Configure；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204216-361-Configure.log
- 204407-007 BuildRepro [passed] rc=0；只增加回归用例，生产代码仍为原行为 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204407-007-BuildRepro.log
- 204613-541 Repro [failed] rc=6；旧实现用新断言复现；预期失败，不进行发布 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/focus.ps1 -Scale 1.5 -Label before；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204613-541-Repro.log
- 204818-932 CleanBuild [passed] rc=0；修复后全量重新编译，核验 Ninja 头依赖 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build -CleanFirst；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204818-932-CleanBuild.log
- 205051-867 Fixed150 [passed] rc=0；修复后的 Windows 实窗、真实后台终态及列表投放 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/focus.ps1 -Scale 1.5 -Label fixed150；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205051-867-Fixed150.log
- 205148-918 Fixed100 [passed] rc=0；专项实窗：新场景、同线程真实结束、小窗和最大化，核对有效DPR 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\focus.ps1 -Scale 1 -Label fixed100；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205148-918-Fixed100.log
- 205155-031 Fixed200 [passed] rc=0；专项实窗：新场景、同线程真实结束、小窗和最大化，核对有效DPR 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\focus.ps1 -Scale 2 -Label fixed200；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205155-031-Fixed200.log
- 205202-920 Test [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Test；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205202-920-Test.log
- 205433-973 QmlLint [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase QmlLint；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205433-973-QmlLint.log
- 205437-890 Install [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Install；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205437-890-Install.log
- 205448-954 InstallAudit [passed] rc=0；逐项审计安装树 命令：pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir _install/v3-msvc2022-release；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205448-954-InstallAudit.log
- 205449-983 ExplorerRegistry [passed] rc=0；仅隔离注册表，不操作用户 Explorer 命令：pwsh -NoProfile -File Source/tools/test_explorer_integration.ps1 -ManagerScript Source/tools/manage_explorer_integration.ps1 -TestExecutable _install/v3-msvc2022-release/Compare.exe；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205449-983-ExplorerRegistry.log
- 205451-738 RuntimeCli100 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205451-738-RuntimeCli100.log
- 205452-853 RuntimeGui100 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205452-853-RuntimeGui100.log
- 205535-385 IndependentUiReceipt [passed] rc=0；独立实窗复测 focus.ps1 -Scale 1.5 -Label independent-ui-1795956745927 退出 0，15 通过、0 失败、0 跳过，6619 ms。文件夹断言读两侧最终路径，二进制三组等待实际后台线程结束。拖放由 Qt 投入真实窗口，本条复核原始用例日志。 命令：rg -n ^Totals: 15 passed, 0 failed, 0 skipped, 0 blacklisted D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\independent-ui-1795956745927.qtest.txt；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205535-385-IndependentUiReceipt.log
- 205608-491 InstallSample [passed] rc=0；安装版实比同文件、长度不同文件；不使用客户数据 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/binary_sample.ps1 -Runtime _install/v3-msvc2022-release -Label install；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205608-491-InstallSample.log
- 205454-471 UiTest100 [passed] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205454-471-UiTest100.log
- 205714-301 WidgetTest100 [passed] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205714-301-WidgetTest100.log
- 205729-998 RuntimeCli150 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205729-998-RuntimeCli150.log
- 205730-777 RuntimeGui150 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205730-777-RuntimeGui150.log
- 205732-233 UiTest150 [passed] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205732-233-UiTest150.log
- 210010-143 WidgetTest150 [passed] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210010-143-WidgetTest150.log
- 210026-763 RuntimeCli200 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210026-763-RuntimeCli200.log
- 210027-603 RuntimeGui200 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210027-603-RuntimeGui200.log
- 210029-229 UiTest200 [skipped-host-limit] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210029-229-UiTest200.log
- 210030-047 WidgetTest200 [skipped-host-limit] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210030-047-WidgetTest200.log
- 210356-148 CandidateCleanup [passed] rc=0；仅清理本轮已验证的构建、安装副本。保留 CTest 原始日志和所有历史正式目录。 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\clean_candidate.ps1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210356-148-CandidateCleanup.log
