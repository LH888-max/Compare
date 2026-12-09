# Compare 对比大师 v6.1.1（构建号 `20261209_144500`）

> 里程碑主题：**全库架构清债与五大统一底座 100% 收口、CMake 棘轮机械守卫落地、`bfc_io` 分层补齐、CLI/GUI 共享自动路由与测试金字塔物理重组**

## 核心更新

1. **宿主全面契约化与单源会话持久化（`Arch-1`）**：
   - 扩展 `IWorkflowPage` 契约并让全部 11 类工作流页面完整实现；`CompareWindow` 全面切换至 `IWorkflowPage*` 统一调度，彻底删除 `*CancelButton` 控件名扫描、字符串 `static_cast` 与平行接口 `TextPageContract`。
   - 消除文本会话双份序列化分叉，统一以页面 `IWorkflowPage::saveSessionState()` 为唯一真源（含 `textLeftInputOrigin`/`textRightInputOrigin`），新增覆盖全部 12 种工作流的真实主窗口 `.bfcsession` 保存→磁盘核验→重载往返端到端测试。
2. **`AsyncTaskHost` 全库 100% 统一（`Arch-2` + `Arch-5`）**：
   - 将剩余全部 10 个页面（`Archive`/`Executable`/`Media`/`Registry`/`Image`/`Table`/`TextMerge`/`Binary`/`Folder`/`Text`）及关联测试统一迁移至 `AsyncTaskHost`，彻底删除全部 13 个历史裸 `QThread` 子类（共 26 个源码文件，同时移除错层 `tablecomparethread`），全库仅 `AsyncTaskHost::WorkerThread` 为唯一 `QThread` 子类。
3. **`AtomicDocumentWriter` 统一落盘与表格异步写回（`Arch-3`）**：
   - 扩展 `atomicwriter` 支持 `writeBytes`/`writeStream`；`textedit::TextDocumentSnapshot` 继承 `atomicwriter::FileSnapshot` 消除双快照重复；为 `textmerge::saveMergedText` 与 `TextMergeDialog` 补齐外部修改快照校验；迁移 `HexViewWidget`、`PrintBus` 与 4 份核心报告/会话写盘；将 `TableCompareDialog::writeDetailCell` 移出 GUI 主线程至 `AsyncTaskHost` 后台执行，彻底消除大 CSV 写回主线程卡顿。
4. **巨型文件模块化拆分（`Arch-4` + `Arch-5`）**：
   - 拆分 `comparewindow.cpp`（5683 行 → 5 个内聚领域文件，主文件 1130 行）与 `textcomparedialog.cpp`（6984 行 → 4 个内聚领域文件，单文件均 <1800 行）。
5. **分层纠偏、机械棘轮守卫、共享路由与目录治理（`Arch-6`）**：
   - 抽离纯无 UI 基础层 `bfc_io`（`atomicdocumentwriter`），完善 6 层单向核心链：`bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`。
   - 抽离 `workflowrouter` 至 `bfc_application`（CLI 与 GUI 共享），新增 CLI `--auto-compare` 自动格式路由与真实进程端到端测试；将 Windows `SetConsoleCtrlHandler` 下沉至 `bfc_infrastructure` 的 RAII `consolecancel::ScopedCancelGuard`（顺带修复原表格 CLI 早退漏卸载句柄缺陷）；全 UI 用户设置统一收口至 `settingsstore::open()`。
   - 抽离 `Source/cmake/legacy_guards.cmake`：落地 **A5 严格 Qt 头文件白名单**、**核心层头文件单向可见性守卫**、**A6 横向隔离守卫**及 **9 条只降不升的棘轮守卫**（超额或低于额度均 `FATAL_ERROR`）。
   - 将原平铺于 `Source/` 下的 40 个测试目录与 5 个混合测试文件按四层金字塔物理重组为 `Source/tests/{t1_core,t2_ui,t3_shell}/`；修复 `.github/workflows/ci.yml`（采用 `ilammy/msvc-dev-cmd@v1` 自动定位 VS 2022 并补齐 `qmllint` 门禁）。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v6.1.1_Setup_x64.exe`（全简体中文安装/升级/卸载向导，支持资源管理器右键双选直比与两步法，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
