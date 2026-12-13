# Compare 对比大师 v6.3.1（构建号 `20261213_180000`）

> 里程碑主题：**全库零老残留与架构彻底纯化版（统一 `AsyncTaskHost`、全量 UI 测试沙箱底座、集中化 `settingsstore`、6 业务 UI 模块 `PRIVATE` 头文件 + 工厂解耦、全库 286 个生产文件 100% ≤ 800 行且 `BFC_LEGACY_LINE_CEILINGS = 0`、13/13 守卫自检与 16/16 棘轮/下限全绿）**

## 核心更新

1. **三大底座彻底纯化（`v6.3.1-1`）**：
   - 删除旧双轨异步执行器 `taskframework.{h,cpp}`，全库统一收口至 `AsyncTaskHost` 并新增零额度守卫 `Src_Legacy_TaskFramework_Forbidden`。
   - 将 `test_comparewindow_ui`、`test_responsivecommands` 全部迁入 `BfcUiTestApp` 测试沙箱底座（零裸 `QTEST_MAIN`），并新增 `Tests_UI_Raw_QTestMain_Forbidden` 零额度守卫。
   - 业务 UI 与 Shell 散落 `QSettings` 全部收口至 `bfc_ui_kit/settingsstore`，新增 `UI_Feature_Direct_QSettings` 零额度守卫。
2. **Shell 与 6 大业务 UI 模块彻底解耦（`v6.3.1-2`）**：
   - 通过 `workflowfactory.h` 工厂注册与 `IWorkflowPage` 统一契约，彻底切断 `bfc_shell` 对具体页面类的直接类型引用与头文件包含（`Shell_ConcretePageTypeRefs 57 → 0`、`Shell_ConcretePageIncludes 11 → 0`）。
   - `bfc_ui_binary`、`bfc_ui_text`、`bfc_ui_folder`、`bfc_ui_table`、`bfc_ui_image`、`bfc_ui_viewers` 全部 6 个业务 UI 库头文件改为 `PRIVATE` 物理隔离。
3. **24 个历史大文件清零与单文件红线全面落地（`v6.3.1-3` ~ `v6.3.1-5`）**：
   - `v6.3.1-3`：拆解无 UI 核心层 8 个大文件（`textcomparer` / `commandline` / `archivecomparer` / `tablecomparer` / `textlexer` / `mediacomparer` / `folderoperation` / `foldercomparer`），豁免表 `24 → 16`。
   - `v6.3.1-4`：拆解 Binary 与 Text UI 9 个大文件（`binarycomparepage` / `hexviewwidget` / `binarycomparepage_ops` / `textmergedialog` / `textcomparedialog` / `textcomparedialog_internal.h` / `_edit` / `_task` / `texteditdialog`），豁免表 `16 → 7`。
   - `v6.3.1-5`：拆解最后 7 个大文件（`apptheme` / `workflowux` / `comparewindow` / `_sessions` / `_navigation` / `archivecomparedialog` / `foldermergedialog`），正式清空 `BFC_LEGACY_LINE_CEILINGS`（`24 → 0`），全库 **286 个生产文件 100% ≤ 800 行**，同步抬高测试断言下限（`Tests_QtAssertion_Floor 2728 → 2847`、`Tests_RequireAssertion_Floor 1460 → 1674`）。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v6.3.1_Setup_x64.exe`（全简体中文安装/升级/卸载向导，支持资源管理器右键双选直比与两步法，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
