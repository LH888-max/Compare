# Compare V5.1 · Windows x64

构建号 `20261201_074415`。复制整个 **Compare** 文件夹到目标电脑，双击其中的 **Compare.exe** 即可使用。运行文件夹内含所需的 DLL、Qt 插件和 QML 资源。

本版是阶段 **A4 全页面统一壳体与任务迁移** 的里程碑正式版，在 V5.0（文件夹比较）基础上完成全部剩余工作流页面的统一接入：

- **A4-1 表格与文本编辑**：`TableCompareDialog` 与 `TextEditDialog` 统一接入 `CompareShell` / `AppMenus` / `ShellStatus` 与任务生命周期管理。
- **A4-2 五个只读查看器**：`Image`、`Archive`、`Executable`、`Media`、`Registry` 五个比较页面全部接入统一壳体、响应命令栏稳定行高（修复 960px 断点高度跳动）、主窗口脏态与关闭保护、以及终态 `busyChanged` 同步。
- **A4-3 三方合并工作流**：`TextMergeDialog`、`TextMergeThread` 与 `FolderMergeDialog` 统一接入 `CompareShell` / `CompareShellHeader` / `ShellStatus` / `AppMenus` / `TaskCancellation`，紧凑窗口（760×520）在 100%/150% 缩放下均保持正文区 ≥ 75% 高度。

至此，Compare 全部 11 个工作流页面均已统一至同一主窗口壳体、菜单与任务取消体系。

- [本机验收清单](TASK_CHECKLIST.md)
- [构建号与文件指纹](BUILD_INFO.txt)

`RUNTIME_MANIFEST.txt` 和 `SOURCE_MANIFEST.txt` 分别列出运行树和源码树的文件路径、长度与 SHA-256。
