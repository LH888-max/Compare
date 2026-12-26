# Compare 对比大师 — 顶层架构与工程规范（V6.1 精炼版）

> 定位：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/云盘/VFS/VCS），以零数据损坏、BC5 高效骨架 + Apple 皮肤与专业算法深度**全面对标并超越 Beyond Compare 5**（`Compare` CLI/持久化兼容）。
>
> **按需分层（控常驻 Token、零截断）**：本入口严控 `≤ 12 KB`（目标 `8–10.5 KB`）；详规见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)、[CODE_MAP.md](Source/docs/CODE_MAP.md)、[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md)、[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md)、[ITERATION_PLAN.md](ITERATION_PLAN.md)。

---

## 1. 环境与高频命令速查（零探测直调）

- **可移植环境**：VS2022 `v143` x64 + Ninja + Qt `6.8+`（`<7.0`）+ Inno Setup 6 + `clang-tidy`/`clang-format`/MSVC ASan + 本机原生工具（`rg`/`python`/`sccache`/`7z`/`ffmpeg`/BC5，自动探测优雅降级）+ `_real_samples/`（不入 Git）。**所有项目 `.ps1` 一律用 `pwsh -NoProfile -File ...`（PS 7）执行，严禁用 `powershell.exe`**，禁在 PS 5.1 内嵌套 `pwsh -Command` 传双引号变量。
- **高频命令**（全表见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)）：
  - **增量编测**（`-Compact` 降噪、`-Asan` 跑 T1 内存检测）：`pwsh -NoProfile -File Source/tools/dev.ps1 -Targets <t1,t2> -TestRegex "<re>"` 或 `-Labels <t1_core|ui_text|ui_kit|shell>`
  - **增量静态 + CI 总账单体检**：`pwsh -NoProfile -File Source/tools/lint_diff.ps1` + `pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode All`
  - **热路径与交互秒检**：`python Source/tools/audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json`
  - **真实样本与 DPI 实窗回归**：`pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick`（发版前 `-Full -CleanPath` 与 `-Large`）+ `pwsh -NoProfile -File Source/tools/test_dpi_real_samples.ps1 -Quick`（或 `-Full`）
  - **完整门禁 & 回滚必红**：
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests`
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode RevertCheck -RevertCheckPhase CTest -RevertFiles <file> -RevertTestRegex <re> -OffscreenTests`

---

## 2. 二维模块架构与六大统一底座

- **纵向隔离（无 UI 核心层 `Source/src/`，A5 守卫）**：单向链 `bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`；零 `Qt6::Widgets`/QML，无状态领域与纯算法层禁 `QSettings`/非必要 `Qt6::Gui` 与跨模块 `*_internal.h`（`legacy_guards.cmake` 机审）。
- **横向隔离（UI 层 `Source/ui/`，A6 守卫）**：底座 `bfc_ui_kit` + 6 互不可见业务库（`binary`/`text`/`folder`/`table`/`image`/`viewers`）+ 薄宿主 `bfc_shell`；禁跨业务库 `#include`/链接，跨页跳转发强类型信号由 `bfc_shell` 编排。
- **六大底座**：
  1. `AsyncTaskHost`（`bfc_execution`）：统一取消/析构等待/`QPointer` 防重入与 33ms 进度节流，禁手写裸 `QThread`；重活一律后台预处理并 move-only 交付。
  2. `AtomicDocumentWriter`：快照防篡改 → 保原编码/换行符 → 临时文件原子提交；**禁从截断预览回读写盘**。
  3. `IWorkflowPage`（ISP 最小契约）：11 类嵌入式工作流页继承 `QWidget`（仅独立弹窗 `QDialog`，名实一致），专项能力走可选接口；**页面选项状态/BC5 默认值与内容提取管线须单一真源解耦**，防止 `*ComparePage` 状态与视图混居膨胀。
  4. `PreferencesBus + apptheme`：L1 Design Tokens → L2 语义属性 → L3 薄原语；**全局仅在 `qApp` 挂单层缓存 QSS，禁内联/窗口二层 `setStyleSheet` 与裸 `Qt::BDiagPattern`**。
  5. **性能、低开销、BC5 零配置与原生底座**（详规见 [PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md)）：
     - 守住 **高性能 × `O(visible)` 120Hz 流畅 × 有界低内存**（大视图一律分页虚拟化与有界缓存，禁往内存控件硬塞大文件）；内存配置镜像、DPR 离屏缓存、固定行高、150ms 防闪烁、关标签回收、单 `Esc` 链、引号路径、原位重比、`longPathAware+PerMonitorV2` 与单实例复用。
     - **BC5 零配置默认铁律**：交互与默认体验以 Beyond Compare 5 为参考基准并只许超越；出厂默认即最优（90% 场景零配置直用），线程数/块大小/缓冲/缓存上限自动适配禁甩给用户；规则弹窗统一提供「仅当前视图 / 同时设为以后默认」。
  6. **契约/实现解耦与反贴线治理**：`.h`/`.hpp` 只放稳定声明（最多 1 行 trivial getter/setter 或 `= default`/`= delete`，禁函数体塞 `.h` 与裸 `extern`）；**与 CI 同口径硬红线**：实现 `.cpp ≤ 1,050` 行（受 CI `p2_hotspot_over_1050` 强卡，`900–950` 行即软预警提前按高内聚职责拆出，禁 `*_ops.cpp` 假拆；`legacy_guards` `1,200` 仅作兜底阀）、`.h ≤ 300` 行（全登记 `SOURCES`）、单类 `≤ 2,500` 行、`0` 处裸 `delete`（绝不放宽阈值）。

---

## 3. 六大工程与 AI 协作硬规则

1. **批量提效、量化先行与成本漏斗**：
   - 独立检索/读写/检查合并并发；编译/测试/扫描交本机原生工具并紧凑回传；按 **编译/静态 → 增量 T1/T2 → 自动 UI 断言 → 少量截图审审美 → 全量 L2** 推进；查代码优先查 [CODE_MAP.md](Source/docs/CODE_MAP.md)；先复现锁红再改，改公共头或 `≥ 5` 文件先盘影响面。
   - **量化探针先行**：性能与冷启动优化须先实测定位瓶颈，再改实现并下沉 `test_perf_budgets` / 静态秒检锁死，禁拍脑袋盲调。
2. **机审下沉、单一真源与务实边界**：
   - 版本号（`bump_version.ps1`）、身份、工作流 ID、格式化、暗色判据、Tokens、枚举文案**单一真源**，规则同步下沉 `legacy_guards`/`.clang-tidy`/账单机审；静态防护 `/W4 /we4062 /we4267 /we4834`、`enum class`、RAII、`[[nodiscard]]`、`QT_DISABLE_DEPRECATED_BEFORE`、`clang-tidy`、T1 ASan 与 `bfctest::auditWidgetTree()`（WCAG `≥ 4.5:1`）。
   - **反过早复杂化 + 零成本前瞻边界**：禁为假想场景做重型抽象（无存量不写迁移框架、不提前硬拆 i18n）；守住两条零成本边界——逻辑分支一律用 `enum class`（禁中文文案判等），新增 Win32 代码严格收口入 `src/platform/` 与 `ui/kit/*_win.cpp`。
3. **技术选型与零环境硬编码（换机即用）**：
   - **实证先行 + 护城河自研，外围借力开源**：本体守住 `C++20 + C（静态开源库）+ Qt 6` 极致轻量；外围解析/压缩/哈希优先选许可安全库（MIT/BSD/Apache-2.0/Zlib/MPL/Public Domain/LGPL，禁 GPL/AGPL）**纯源码静态编入 `third_party/`**（0 预编译二进制、留 `LICENSE`、薄适配器、禁留双套路径）。
   - **零硬编码**：源码与脚本禁写死绝对盘符、IDE 发行版、Qt 补丁号及宿主机外部 DLL/EXE（如 `tar.exe`/`winsqlite3.dll`）；按「显式参数 → 环境变量 → 动态探测」解析，运行期支持便携配置。
4. **全真实样本（禁自造）、DPI 实窗与写盘四重不变量**：
   - **禁自造假数据**：回归、大文件/性能压测与 100%/150% DPI 实窗巡检一律使用 `_real_samples/` 公开真实样本（12 套官方畸形集 + 全工作流 GB 级样本），经 `test_real_samples.ps1` 与 `test_dpi_real_samples.ps1` 验证，禁跳过大文件或放宽合法退出码。
   - UI 验收覆盖 **全浮层 × 动态交互 × 浅深/100%–150% DPI 热切换**，不超 `PerMonitorV2` 工作区；写盘/合并/同步/归档守四重不变量：① 原编码/换行零篡改；② 失败/取消原文件 SHA-256 零损坏零残留；③ 可撤销回滚；④ 畸形/超限零崩溃并自然中文提示。
5. **C++20 / Qt 6 安全底线、热路径红线与体验防腐**：
   - 禁 `QObject` 混用智能指针、裸 `new`/`delete`、无上限 `file.readAll()`、`[&]` 异步捕获栈变量、旧式 `SIGNAL()`/`SLOT()`、回调自毁/嵌套 `exec()`、UI 线程同步 I/O、全局 QSS 锁字号；非 `const` 容器遍历用 `std::as_const`，64 位算术用 `qint64`/`quint64`。
   - **热路径红线**：禁 `paintEvent`/`Model::data` 正则、无缓存 `QSettings`、同步文件开关、高频分配；禁大视图 `QTableWidget`/`QTreeWidget` 或每块 `new QToolButton`；禁 `toPlainText().isEmpty()`、无上限撤销/整图缓存；`qApp` 事件过滤器必前置 `event->type()` 早退；工作流快捷键必设 `WidgetWithChildrenShortcut` 且每页单 `Esc` 链。
   - Win32 句柄/注册表/线程 100% RAII + `std::jthread`；子进程 `setProgram` + 参数数组 + 超时；归档防路径穿越；HTML 转义不可信输入；UI 说人话禁学术/内部术语；不改系统缩放、未经同意不覆正式安装目录；根目录仅留 7 文档（`AGENTS`/`CHANGELOG`/`ITERATION_PLAN`/`BUILD_FAILURE_LOG`/`README`/`LICENSE`/`CONTRIBUTING`），`.iss`/`.isl` 强制 UTF-8 BOM。
6. **门禁隔离、反偷懒闭环与 L2 前置审查铁律**：
   - `legacy_guards.cmake`、`guard_selftest/*`、`gate.ps1`、`.github/workflows/ci.yml` 受 CI SHA-256 保护，**未经授权严禁修改或放宽 `QUOTA`**。
   - 禁静默跳过、`QSKIP` 或丢弃 `QTest::qWaitFor` 返回值；修复必过 `gate_report.json` + 语义守卫 + `RevertCheck` + 主入口集成测试；计数 `> 0` 禁称“清零/全部”；大改落盘可机检总账单、小步提交并同步 `ITERATION_PLAN.md`。
   - **L2 发版前置独立对抗审查铁律**：每次进入 L2 里程碑发布前，**必须**先执行独立对抗审查，逐项核验当前版本所有迭代目标真实闭环落地（严禁敷衍或未达标硬发）；有未完成项或 P0/P1 缺陷必续修补测至 0 P0 / 0 P1 且目标全达标，方可进 L2。

---

## 4. 分级验证门禁（唯一规则出处）

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | 免测（改 `Source/tools/*.ps1` 跑 `verify_toolchain.ps1`） |
| **局部修复（单算法/单模块）** | `dev.ps1 -Targets <test,Compare>` | `dev.ps1 -Labels`/`-TestRegex` + `lint_diff.ps1`；未改布局免实窗 |
| **L1 单业务模块交付** | 复用 `_build` 增量 Release | 本模块 T1+T2 CTest + `_real_samples/`；改布局/渲染必跑 `test_dpi_real_samples.ps1`（真实样本双主题 100%/150% 实窗） |
| **L1 底座 / `shell` / `CMakeLists.txt`** | 复用 `_build` 增量 Release | `check_refactor_ledger.ps1 -Mode All` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck` + 受影响实窗与真实样本 |
| **L2 里程碑发版（收官 1 次）** | 清 `_build`/`_install` 清洁构建 | **前置独立对抗审查核验目标闭环** → `check_refactor_ledger.ps1 -Mode All` + 完整 L2 流水线（见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)）→ 清临时目录 → 推双远端与 Tag |
