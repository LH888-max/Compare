# A5 + A6 迭代主记录：CMake 6 层拆分、兼容层清退、零学习总验收与本机性能基线

- **迭代编号**：`A5 + A6`
- **日期**：2026-12-06
- **状态**：`implemented`
- **架构依据**：[ARCHITECTURE_DIRECTION_20261014.md](../ARCHITECTURE_DIRECTION_20261014.md) §6、§7、§8、§8.1
- **计划依据**：[ITERATION_PLAN.md](../../../ITERATION_PLAN.md)

## 1. 主目标

1. **A5（构建边界和兼容层清退）**：
   - 将单体 `bfc_core` 拆分为 6 个严格单向依赖的 CMake 静态库目标：`bfc_domain` → `bfc_algorithms` → `bfc_execution` → `bfc_infrastructure` → `bfc_application` → `bfc_ui`。
   - 第三方库严格隔离在适配层：`bfc_qxlsx` 仅由 `bfc_infrastructure`（私有）链接，`bfc_qhexedit2` 仅由 `bfc_ui`（私有）链接。
   - 全部 Domain/Algorithm/Execution/Infrastructure/Application 非 UI 测试目标（32 个）及 `performance_benchmark`（`CompareLargeFileValidation`）均不链接 `Qt6::Widgets`、`Qt6::Qml`、`Qt6::Quick`，并在 CMake Configure 阶段通过 `bfc_assert_no_forbidden_deps()` 硬性阻止越层依赖。
   - 清退死兼容路径与已淘汰的控件反射兼容层，保留旧版 `.bfcworkspace` / `.bfcsession` 恢复兼容并提供明确清单与回归测试。
2. **A6（视觉、交互、零学习总验收与本机性能基线）**：
   - 按工作流逐项验证菜单、路径、正文、状态、键盘、100%/150% DPI、空态/运行/取消/失败/完成状态与中文提示。
   - 完成 A6 零学习 8 项任务端到端真实窗口自动化验收。
   - 实测并记录本机中规模性能基线（固定 **4 GB 非稀疏文件** 与 **50,000 小文件目录**，记录吞吐、峰值 `Private Bytes`、峰值 `Working Set`、首结果延迟与取消延迟）。

## 2. 不变语义

- 所有既有比较、合并、同步算法结果语义、64 位偏移与有界流式内存边界不变。
- 文件操作安全边界（拒绝符号链接/Junction/越界目标/嵌套根目录、删除仅入回收站、原子保存）不变。
- 历史 `.bfcworkspace` 与 `.bfcsession`（含旧版 Binary 独立格式与缺省字段文件）完整可恢复。
- 命令行参数、退出码、持久化键名、外部资源路径与中文用户提示不变。
- 不触发 L2 封包（按用户指令待后续迭代完成后统一封包）。

## 3. CMake 6 层单向拆分设计

```text
bfc_domain          (Qt6::Core; PRIVATE Qt6::Core5Compat)
  ├── appversion.h, maskedpattern.h
  └── formatregistry, binarysession, textcodec
        ▲
bfc_algorithms      (PUBLIC bfc_domain Qt6::Gui; PRIVATE Qt6::Core5Compat Qt6::GuiPrivate version)
  └── filecomparer, filesearcher, filereplacer, textcomparer, texteditfile, textmerger,
      foldercomparer, foldercopy, folderoperation, foldersync, foldermerge,
      tablecomparer, archivecomparer, executablecomparer, mediacomparer, registrycomparer, imagecomparer
        ▲
bfc_execution       (PUBLIC bfc_algorithms)
  └── taskframework, texttask, comparethread, filesearchthread, filereplacethread,
      textcomparethread, textmergethread, foldercomparethread, folderoperationthread,
      imagecomparethread, archivecomparethread, executablecomparethread,
      mediacomparethread, registrycomparethread
        ▲
bfc_infrastructure  (PUBLIC bfc_execution; PRIVATE bfc_qxlsx Qt6::Core5Compat)
  ├── xlsx_table_adapter, htmltableparser, tableadapter, tablecomparethread
  ├── compareworkspace, comparesession, explorerintegration, diagnosticreport
  └── binaryreport, textreport, folderreport, tablereport,
      archivereport, executablereport, mediareport, registryreport
        ▲
bfc_application     (PUBLIC bfc_infrastructure)
  └── commandline
        ▲
bfc_ui              (PUBLIC bfc_application Qt6::Widgets; PRIVATE Qt6::Qml Qt6::QuickControls2 Qt6::QuickWidgets Qt6::Svg bfc_qhexedit2)
  └── apptheme, cmdpalette, titlebar, workflowux, responsivecommandbar, pairedresultview,
      diffoverviewwidget, hexviewwidget, textsyntax, helpdialog, settingsdialog,
      binaryreportdialog, 10 个工作流/编辑 Dialog, comparewindow
```

### 解耦动作

- 将 `comparetask::TableCompareAdapter` 从 `taskframework.{h,cpp}` 拆出到 `src/tableadapter.{h,cpp}`，归属 `bfc_infrastructure`，消除 `bfc_execution` 对 `bfc_qxlsx` 与 `htmltableparser` 的反向依赖。
- `archivecomparer.cpp` 显式通过 `bfc_algorithms` 的 `PRIVATE Qt6::GuiPrivate` 访问 `<private/qzipreader_p.h>`，消除此前通过 `bfc_qxlsx` 意外传递的私有头依赖。
- 将 `third_party/qhexedit2/{chunks,commands}` 封装为独立静态库 `bfc_qhexedit2`，仅由 `bfc_ui` 私有链接。

## 4. 兼容层清退与保留清单

| 项 | 位置 | 状态 | 处置 / 退出条件 |
| --- | --- | --- | --- |
| `FolderCopyThread` | `Source/src/foldercopythread.{h,cpp}` | **本轮删除（A5-1）** | 0 处代码/测试引用，已完全被 `FolderOperationThread` 取代 |
| `CompareWindow::setViewActions` `startObjectName` `findChild` 回退 | `Source/src/comparewindow.cpp` | **本轮删除（A5-2）** | 全部 11 工作流已走 typed 分支，该回退已不可达 |
| `CompareWindow::trackDirty` `workspaceControls` `findChild` 循环 | `Source/src/comparewindow.cpp` | **本轮删除（A5-2）** | 仅剩 Binary 页；改为直接连接成员控件信号后删除反射循环 |
| `CompareWindow::workflowState` / `applyWorkflowState` `findChild` 反射循环 | `Source/src/comparewindow.cpp` | **本轮删除（A5-2）** | 10 个子页均已 typed 化，仅剩 Binary 页；改为直接读写成员控件并保持 JSON 键名 100% 不变 |
| `workflowux.h` 过时注释 `configureEmbeddedSessionShell` | `Source/src/workflowux.h` | **本轮更新（A5-2）** | 同步实际函数名 `embedShell` 与现状说明 |
| `legacyBinaryState` / 旧版 `.bfcsession` 二进制会话读取 | `Source/src/comparewindow.cpp` & `comparesession.cpp` | **明确保留（向后兼容）** | 保证 V3/V4 历史保存的 `.bfcsession` 文件可正常打开；退出条件：进入不兼容大版本且提供离线迁移工具后方可讨论 |
| `workflowux::embedShell` 统一样式属性标注 | `Source/src/workflowux.cpp` | **保留（样式/无障碍契约）** | 仅设置 QSS 样式属性与菜单快捷键绑定，不承担业务路由或会话持久化 |
| 旧版 qmake `.pro` 文件 | `Source/*/*.pro` | **保留观察（本轮不触碰）** | 历史资料，不参与 CMake/Ninja 构建与 L2 发布，后续如确认彻底不再使用可单批移除 |

## 5. 改动边界

- **允许修改**：`Source/CMakeLists.txt`、`Source/src/`（拆分 `tableadapter`、删 `foldercopythread`、清退 `CompareWindow` 死反射）、`Source/performance_benchmark/`（增加 5 万小文件目录基准模式）、相关测试文件、`Source/docs/iterations/A5_A6_PLAN.md`、`ITERATION_PLAN.md`。
- **禁止触碰**：`Final_Releases/`、比较核心算法语义、`.bfcworkspace`/`.bfcsession` 键名格式、安装包 `Compare.iss`（本轮不封包）。

## 6. 验收矩阵

| 目标 | 验收方法 |
| --- | --- |
| A5-1 6 层拆分与依赖守卫 | `build_release.ps1 -Phase Configure` 通过全部 `bfc_assert_no_forbidden_deps` 断言；`Build` + 47/47 CTest + `QmlLint` + 100%/150% 实窗通过 |
| A5-2 兼容层清退与旧工作区恢复 | `Build` + 47/47 CTest + 新增/增强旧版工作区与旧版 Binary 会话恢复测试 + 100%/150% 实窗通过 |
| A6-1 零学习 8 项任务与视觉/交互/DPI 总验收 | 8 项任务端到端实窗测试 + 全部 11 工作流实窗套件（100%/150%）+ `test_responsivecommands`（100%/150%/200%）全绿、`stderr=empty` |
| A6-2 本机中规模性能基线 | 实跑 4 GB 非稀疏文件（same / sparse / cancel）+ 50,000 小文件目录（same / diff / cancel），记录吞吐、峰值 Private Bytes、峰值 Working Set 与取消延迟，跑后彻底清理临时样本 |

## 7. 失败处理与退出条件

- 任一 Configure/Build/Test/实窗失败即停止下游，记录根因至根目录 `BUILD_FAILURE_LOG.md`，修复后从受影响步骤重跑。
- 退出条件：A5-1、A5-2、A6-1、A6-2 全部实测通过并分别 Git 提交，本记录更新为 `implemented`，`ITERATION_PLAN.md` 状态同步。

## 8. 实际证据与未完成项

- **A5-1 实测证据（CMake 6 层单向拆分与构建期边界守卫）**：
  - `build_release.ps1 -Phase Configure`：`-- A5 architecture guard: 6-layer unidirectional dependency boundaries verified.`（`RESULT=CONFIGURE_READY`）。
  - `build_release.ps1 -Phase Build`：全部 6 层静态库、`bfc_qxlsx`、`bfc_qhexedit2`、`Compare.exe`、`CompareLargeFileValidation.exe` 与 45 个测试可执行文件全部编译链接通过，Ninja 头文件依赖抽检通过（`RESULT=HEADER_DEPENDENCIES_READY`, `RESULT=BUILD_READY`）。
  - `build_release.ps1 -Phase Test`：**47/47 全部通过**（`95.22s`, `RESULT=TEST_READY`）。
  - `build_release.ps1 -Phase QmlLint`：0 警告（`RESULT=QMLLINT_READY`）。
  - PE 导入表 `dumpbin /dependents` 审计：全部 30 个非 UI 测试 EXE 及 `CompareLargeFileValidation.exe` 导入 `Qt6Widgets.dll` / `Qt6Qml.dll` / `Qt6Quick*.dll` / `Qt6Svg.dll` 数量为 **0**（`RESULT=PE_BOUNDARY_VERIFIED; checked=30; forbidden_imports=0`）。
  - 150% Windows 实窗冒烟（`u2ShellSkeletonRegression`, `folderChildLifecycle`, `workspaceRoundTrip`）：5 passed / 0 failed（`stderr=empty`, `RESULT=UI_TEST_READY`）。
  - Git 提交：`fcb3cd1`。
- **A5-2 实测证据（兼容层清退与旧工作区/会话恢复回归加固）**：
  - `CompareWindow` 清退 4 处已淘汰的 `findChild` 反射兼容层（`trackDirty`、`setViewActions`、`workflowState`、`applyWorkflowState`），净减 98 行；更新 `workflowux.h` 过时注释。
  - 新增 `WindowTests::legacyRestore` 实窗用例，验证 V2 `.bfcworkspace`（含 Binary 书签与缺省 `textMaxDifferences` 的老 Text 会话）及 V1 Binary 独立 `.bfcsession` 无损恢复。
  - `build_release.ps1 -Phase Build`：增量构建 46 步全绿（`RESULT=HEADER_DEPENDENCIES_READY`, `RESULT=BUILD_READY`）。
  - 100% & 150% Windows 实窗（`legacyRestore`, `workspaceRoundTrip`, `sessionCrudLock`, `recompareWorkflow`）：各 6 passed / 0 failed（`stderr=empty`）。
  - `build_release.ps1 -Phase Test`：**47/47 全部通过**（`91.35s`, `RESULT=TEST_READY`）。
  - Git 提交：`7b0f2f0`。
- **A6-1 实测证据（零学习 8 项任务与全 11 工作流 100%/150% 视觉/交互/DPI/状态总验收）**：
  - 全部 11 个工作流对话页（`Folder`、`FolderMerge`、`Text`、`TextEdit`、`TextMerge`、`Table`、`Image`、`Archive`、`Executable`、`Media`、`Registry`）+ `ResponsiveCommands` 在 100% 和 150% Windows 真实窗口下 **24/24 全部通过**（`RESULT=A6_WIDGET_REALWINDOW_ALL_PASSED; count=24`, 全部 `stderr=empty`）。
  - 主窗口 `test_comparewindow_ui` 默认全套 54 用例：100%（CTest `#34`）与 150%（`76.2s`）均为 **54 passed / 0 failed**（`stderr=empty`）。
  - 扩展 18 项零学习/子会话/Hex/报告/合并/命令面板/设置/剪贴板/侧别拖放专项（修正 `mergeLifecycle`/`tableLifecycle`/`clipboardCompare` 3 处历史滞后断言后复验）：100%（`10.1s`）与 150%（`10.5s`）均为 **20 passed / 0 failed**（`stderr=empty`）。
  - 8 项零学习核心任务实窗覆盖矩阵全部闭环：（1）新建/恢复文件夹比较（`folderLifecycle`/`sessionCrudLock`/`legacyRestore`）；（2）过滤展开打开差异文件（`test_foldercomparedialog`/`folderChildLifecycle`）；（3）差异导航/复制/刷新（`folderChildStepNavigation`/`folderChildOrphanCopyAndNext`/`recompareWorkflow`）；（4）文本比较/编辑保存（`test_textcomparedialog`/`test_texteditdialog`/`inlineSave`/`clipboardCompare`）；（5）三方文本合并（`test_textmergedialog`/`mergeLifecycle`/`mergeDirtyGuard`）；（6）二进制跳转/搜索/编辑/报告（`hexViewport`/`hexEdit`/`hexInsert`/`hexReplace`/`hexSaveGuard`/`binaryReport`）；（7）文件夹同步预览执行（`test_foldercomparedialog`）；（8）工作区保存与恢复（`workspaceRoundTrip`/`legacyRestore`）。
  - 宿主限制记录：`nativeDpi=144`、`physicalWork=2560x1368`，200% 标准大窗记为宿主限制（`test_responsivecommands_200` offscreen 200% 通过）。
  - Git 提交：`8ef0f97`。
- **A6-2 实测证据（本机中规模性能基线，Windows 11 26H2 / x64 / 18 逻辑核 / 31.6 GiB RAM）**：
  - 口径声明：**本机回归通过、已具备客户验证条件**；不代表或外推至客户目标机真实 100 GB / 300 GB 非稀疏大文件数据。
  - **4 GB 非稀疏文件基线**（每侧 4,294,967,296 字节，64 MiB 固定流式缓冲，`CompareLargeFileValidation --size-mib 4096 --buffer-mib 64`）：
    - `same`（全等）：耗时 `3,576 ms`，吞吐 **`1,145.4 MiB/s`**，峰值 `Private Bytes` **`130.1 MiB`**（136,425,472 B），峰值 `Working Set` **`138.1 MiB`**（144,809,984 B）。
    - `sparse`（3 处稀疏差异）：耗时 `3,524 ms`，吞吐 **`1,162.3 MiB/s`**，首差异延迟 **`970 ms`**（1 GiB 偏移处），峰值 `Private Bytes` **`130.1 MiB`**（136,454,144 B），峰值 `Working Set` **`138.2 MiB`**（144,941,056 B）。
    - `cancel`（中途取消）：取消延迟 **`4 ms`**，峰值 `Private Bytes` **`130.3 MiB`**（136,593,408 B），峰值 `Working Set` **`138.2 MiB`**（144,957,440 B）。
  - **50,000 小文件目录基线**（每侧 50,000 个真实小文件分布于 100 个子目录，共 100,005 个文件，`CompareLargeFileValidation --folder-files 50000`）：
    - `folder_quick`（元数据快速比对，50,005 项 / 5 单侧差异）：耗时 `15,215 ms`，吞吐 **`3,286.6 文件/秒`**，峰值 `Private Bytes` **`45.6 MiB`**（47,857,664 B），峰值 `Working Set` **`51.7 MiB`**（54,235,136 B）。
    - `folder_exact`（逐字节精确比对，50,005 项 / 505 处差异）：耗时 `23,305 ms`，吞吐 **`2,145.7 文件/秒`**，峰值 `Private Bytes` **`44.0 MiB`**（46,120,960 B），峰值 `Working Set` **`50.4 MiB`**（52,822,016 B）。
    - `folder_cancel`（比对满 5,000 文件取消）：取消延迟 **`11 ms`**，峰值 `Private Bytes` **`36.9 MiB`**（38,723,584 B），峰值 `Working Set` **`44.2 MiB`**（46,342,144 B）。
  - 回归验证：`test_large_file_validation_tool` 通过（`1.01s`），PE 导入表审计 30/30 通过（`RESULT=PE_BOUNDARY_VERIFIED; checked=30; forbidden_imports=0`），所有临时性能样本已彻底清理。
- **未完成项**：统一 L2 里程碑封包（按用户要求待后续迭代全部完成后执行）；客户目标机真实 100 GB / 300 GB 非稀疏大文件验证与 200% 标准大窗（受宿主限制，留待客户真机）。
