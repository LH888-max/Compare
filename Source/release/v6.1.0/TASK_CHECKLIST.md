# v6.1.0 正式发布与验收清单

- [x] **v6.0.1 热修**：移除全局 `QWidget` QSS 字号锁死，全 11 类工作流接入 `Ctrl+滚轮` 联动缩放与真实 QSS 回归单测（提交 `489ba31`）
- [x] **v6.1.0-1**：二维物理目录与 8 UI 静态库拆库 + A5/A6 双向守卫、`bfc_ui_test_support` 沙箱底座、`IWorkflowPage`/`PreferencesBus`/`AsyncTaskHost`/`AtomicDocumentWriter`、13/13 快捷键接通与全局 P1 清零（提交 `a7e3d6c`）
- [x] **v6.1.0-2**：独立 `BinaryComparePage`/`HexSearchBar`/`HexInspectorBar`、虚拟空隙对齐、对侧内存实时比对、L↔R 复制合并与撤销、独立 T2 `test_binarycomparepage`（提交 `88f3c00`）
- [x] **v6.1.0-3**：Table 原编码无截断物理列 CSV 写回；Folder 目录段剪枝与 `FolderFilterBar`、`AsyncTaskHost` 后台化、空目录同步修复与 FolderMerge ↔ TextMerge 回传闭环（提交 `16682f7`）
- [x] **v6.1.0-4**：`bfc_algorithms` 统一跨行词法器 `textlexer`、`TextFindBar` 抽离、同行多处字符差异跳转、JSON/XML/INI 结构化标识与规范化导出、`TextMergeDialog` 动态区间 + 完整 `Ctrl+Z` + 三源行号与 `Ctrl+S`（提交 `2b17fa2`）
- [x] **v6.1.0-5**：拆分 `test_comparewindow.cpp` 巨石测试并新增 `test_shell_e2e` 端到端套件（同时修补 FolderMerge 双击冲突行打开 TextMerge 自动合并）；补齐 `README.md` 英文摘要与 `Source/release/v6.1.0/` 文档
- [x] **L2 清洁构建**：空树 `Toolchain → Configure (4.7s, A5+A6 双向守卫) → Release Build (399/399)`
- [x] **自动化测试**：全量 CTest `51/51` 通过（`151.45s`）
- [x] **QML 静态检查 & 安装审计**：`QmlLint` 通过，`Install` 产出 `211` 文件（`123,835,500` 字节），`audit_install.ps1` 零违规
- [x] **100% / 150% 实窗回归**：主窗 `UiTest` 各 `55/55` 通过（`108.36s` / `110.22s`，`stderr=empty`）；8 个核心模块 `WidgetTest`（含 `test_shell_e2e`、`test_binarycomparepage`、`test_textcomparedialog`、`test_textmergedialog`、`test_foldercomparedialog`、`test_foldermergedialog`、`test_tablecomparedialog`、`test_imagecomparedialog`）100%/150% 共 16 轮全部通过（`stderr=empty`）
- [x] **正式封包与审计**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 `Final_Releases/v6.1.0_20261209_124000/Compare` clean-PATH CLI/GUI 100%/150% 实窗验证
- [x] **发布收官与远端同步**：更新 `Final_Releases/LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.1.0` 并推送 GitHub 与 Gitee 双远端
