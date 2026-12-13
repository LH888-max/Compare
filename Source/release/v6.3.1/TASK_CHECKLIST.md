# v6.3.1 正式发布与验收清单

- [x] **v6.3.1-1（三大底座纯化）**：删除 `taskframework.{h,cpp}`（统一 `AsyncTaskHost`）；`test_comparewindow_ui` 与 `test_responsivecommands` 接入 `BfcUiTestApp`；业务 UI/Shell 全部 `QSettings` 收口至 `settingsstore`；新增 3 条零额度守卫及夹具自检（已合入 `main@d1292e6`）
- [x] **v6.3.1-2（Shell 与 6 业务 UI 模块工厂解耦）**：6 个业务 UI 库内部头文件改为 `PRIVATE` 并通过 `workflowfactory.h` + `IWorkflowPage` 桥接，`Shell_ConcretePageTypeRefs 57→0`、`Shell_ConcretePageIncludes 11→0`（已合入 `main@3e4b3d1`）
- [x] **v6.3.1-3（无 UI 核心层 8 个大文件拆解）**：拆解 `textcomparer` / `commandline` / `archivecomparer` / `tablecomparer` / `textlexer` / `mediacomparer` / `folderoperation` / `foldercomparer` 全部 ≤ 800 行，豁免表 `24→16`（已合入 `main@cabf882`）
- [x] **v6.3.1-4（Binary + Text UI 9 个大文件拆解）**：拆解 `binarycomparepage` / `hexviewwidget` / `binarycomparepage_ops` / `textmergedialog` / `textcomparedialog` / `_internal.h` / `_edit` / `_task` / `texteditdialog` 全部 ≤ 800 行，豁免表 `16→7`（已合入 `main@10f151b`）
- [x] **v6.3.1-5（最后 7 个大文件拆解与豁免表清零）**：拆解 `apptheme` / `workflowux` / `comparewindow` / `_sessions` / `_navigation` / `archivecomparedialog` / `foldermergedialog` 全部 ≤ 800 行，清空 `BFC_LEGACY_LINE_CEILINGS`（`7→0`），抬高 `Tests_QtAssertion_Floor = 2847` 与 `Tests_RequireAssertion_Floor = 1674`（已合入 `main@6516255`）
- [x] **L2 清洁构建与门禁**：空树 `Toolchain → Configure (8.31s, A5+A6+SelfTest 13/13+Ratchet 16/16+LineCeilings 286 prod files / 0 legacy ceilings) → Release Build (498/498, 151.73s, HEADER_DEPENDENCIES_READY)`，`gate.ps1 -Mode Full -OffscreenTests` 全绿（`overallOk=true`、SHA-256 校验通过、全部 14 条棘轮 `0/0`）
- [x] **自动化测试与静态检查**：全量 CTest `55/55` 通过（预设 `156.68s` / gate offscreen `118.50s`）；`QmlLint` 通过；`Install` 产出 `211` 文件（`124,493,935` 字节），`audit_install.ps1` 零违规（`25` 直接依赖 / `19` app-local）
- [x] **26 轮 100% / 150% 物理实窗回归**：主窗 `UiTest` 100%/150% 各 `55/55` 通过（`103.38s` / `90.80s`，`stderr=empty`）；全部 12 个 UI/Shell 测试可执行程序 100%/150% 共 `24/24` 轮全部通过（`stderr=empty`）
- [x] **正式封包与验机**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 `Final_Releases/v6.3.1_20261213_180000/Compare` clean-PATH CLI/GUI 100%/150% 实窗验证
- [x] **发布收官与双远端同步**：更新 `Final_Releases/LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.3.1` 并推送双远端
