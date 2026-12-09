# v6.1.1 正式发布与验收清单

- [x] **Arch-1（P0-1 Shell 契约化）**：`CompareWindow` 全面切换至 `IWorkflowPage*`，清零 `*CancelButton` 扫描、页面 `static_cast`、`TextPageContract` 与双份 Text 会话序列化；新增 12 工作流真实 Shell `.bfcsession` 保存→重载 E2E 测试（提交 `5ca03b8`）
- [x] **Arch-2（P0-2 AsyncTaskHost 迁移 Part 1）**：迁移 7 个页面（`Archive`/`Executable`/`Media`/`Registry`/`Image`/`Table`/`TextMerge`）至 `AsyncTaskHost`，删除 7 个旧线程类共 14 文件（提交 `0ebc70d`）
- [x] **Arch-3（P1 AtomicDocumentWriter 统一与表格异步写回）**：合并快照结构、补齐三方合并外部修改校验、统一 UI 与 4 份核心写盘、`TableCompareDialog::writeDetailCell` 移入 `AsyncTaskHost` 后台执行（提交 `eec4ad3`）
- [x] **Arch-4（P1 宿主拆分）**：拆分 `comparewindow.cpp`（5683→1130 行）为 5 个内聚域文件 + `comparewindow_internal.h`（提交 `9d9293c`）
- [x] **Arch-5（P0-2 全库 AsyncTaskHost 100% 迁移 + 文本页拆分）**：迁移 `Binary`/`Folder`/`Text` 至 `AsyncTaskHost` 并删除剩余 6 个旧线程类共 12 文件；拆分 `textcomparedialog.cpp`（6984 行）为 4 个内聚域文件（提交 `6dfd6cd`）
- [x] **Arch-6（P2 分层纠偏、机械棘轮守卫、目录治理与 CI 修复）**：拆分 `bfc_io` 层；抽离共享 `workflowrouter` 并新增 CLI `--auto-compare`；`SetConsoleCtrlHandler` 下沉 `consolecancel::ScopedCancelGuard`；UI 用户设置收口 `settingsstore::open()`；落地 `Source/cmake/legacy_guards.cmake`（A5 Qt 白名单 + 核心层头文件单向可见性 + 9/9 棘轮守卫）；测试目录物理重组为 `Source/tests/{t1_core,t2_ui,t3_shell}/`；修复 `.github/workflows/ci.yml` 并新增 `qmllint`
- [x] **L2 清洁构建**：空树 `Toolchain → Configure (12.8s, A5(Whitelist+LayerHeaders)+A6+Ratchet(9/9)) → Release Build (398/398)`
- [x] **自动化测试**：全量 CTest `51/51` 通过（`152.44s`）
- [x] **QML 静态检查 & 安装审计**：`QmlLint` 通过，`Install` 产出 `211` 文件（`123,829,356` 字节），`audit_install.ps1` 零违规
- [x] **100% / 150% 实窗回归**：主窗 `UiTest` 各 `55/55` 通过（`95.42s` / `97.64s`，`stderr=empty`）；8 个核心模块 `WidgetTest` 100%/150% 共 16 轮全部通过（`stderr=empty`）
- [x] **正式封包与审计**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 `Final_Releases/v6.1.1_20261209_144500/Compare` clean-PATH CLI/GUI 100%/150% 实窗验证
- [x] **发布收官与远端同步**：更新 `Final_Releases/LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.1.1` 并推送 GitHub 与 Gitee 双远端
