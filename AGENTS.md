# Compare 对比大师 — 顶层架构与工程规范（V6.4 全局宪法版）

> 定位：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/云盘/VFS/VCS），以零数据损坏、BC5 零配置高效骨架 + Apple 皮肤与专业算法深度**全面对标并超越 Beyond Compare 5**（`Compare` CLI/持久化兼容）。
>
> **单一真源与分层文档原则**：本入口由 `lint_diff.ps1` 硬卡 **`≤ 10 KiB`**，仅承载跨版本长期成立的全局红线与架构宪法；具体控件形态、默认参数、脚本细则与活跃路线分别下沉至 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)、[CODE_MAP.md](Source/docs/CODE_MAP.md)、[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md)、[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) 与 [ITERATION_PLAN.md](ITERATION_PLAN.md)，同一事实全仓只留一份真源。

---

## 1. 不可违背全局红线（置顶防截断）

1. **受保护门禁零私改**：`Source/cmake/legacy_guards.cmake`、`guard_selftest/*`、`Source/tools/gate.ps1`、`.github/workflows/ci.yml` 受 SHA-256 保护，未经授权禁改或放宽 `QUOTA`。
2. **与 CI 同口径代码规模红线（`lint_diff.ps1` 提交前强拦）**：实现 `.cpp ≤ 1,050` 行（`900–950` 行提前按高内聚职责拆分，严禁无意义假拆；`legacy_guards` `1,200` 仅作兜底）、`.h ≤ 300` 行（只放稳定声明，禁非模板函数体塞 `.h` 与裸 `extern`，全登记 `SOURCES`）、单类 `≤ 2,500` 行、`0` 处裸 `delete`。
3. **全真实样本（禁自造）与真 DPI 实窗**：回归、大文件压测与 100%/150% DPI 实窗巡检一律使用 `_real_samples/` 公开真实样本库（官方畸形集 + 全工作流 GB 级样本），经 `test_real_samples.ps1` 与 `test_dpi_real_samples.ps1` 验证；禁跳过大文件、放宽合法退出码、`QSKIP` 或丢弃 `QTest::qWaitFor` 返回值；计数 `> 0` 禁称“清零/全部”。
4. **写盘四重不变量**：写盘/合并/同步/归档须守住①原编码/换行零篡改；②失败/取消原文件 SHA-256 零损坏零残留；③可撤销回滚；④畸形/超限输入零崩溃并给出清晰自然的用户向提示；**禁从截断预览回读写盘**。
5. **BC5 零配置体验与人话铁律**（详表见 `PERFORMANCE_AND_UX_CONTRACT.md §5`）：全部工作流交互、工具栏、规则与默认配置全面对标 Beyond Compare 5 且**只许超越绝不降级**；底层引擎参数全自动适配禁甩给用户，全软件界面与报错 100% 说人话，会话级调整支持沉淀为默认。
6. **L2 前置独立对抗审查铁律**：每次进入 L2 里程碑发布前，**必须**先做独立对抗审查核验全部迭代目标真实闭环且 `0 P0 / 0 P1`；未达标必续修补测并通过 `check_refactor_ledger.ps1 -Mode All` + Full 门禁，方可进 L2。
7. **底座强制复用与零旁路铁律（防“建而不用”）**：写 UI 控件、进度条、空态、快捷键、持久化、异步任务或写盘前，**必先查 `CODE_MAP.md` 与六大底座**，优先复用/扩展共享原语，禁造平行控件或复制坏先例；新底座工具须当批接入全部目标页（**禁零调用死工具**），并沉入 `audit_perf_hotpaths.py` 或全工作流契约矩阵，使绕过架构在编译/CI 直接失败。
8. **工程经济性与防返工铁律**：基建/文档可小步直合 `main`，L2 发版须有可见跃迁、高风险换血或严重热修；验证成本匹配风险（局部增量、跨层全量、清洁构建与封包仅收官 1 次）；按依赖排顺序（热点随主线拆、双语/门面滞后于核心交互、压测放收口）；工作树只留活跃真源（Git Tag 即永久归档）。

---

## 2. 二维模块架构与六大统一底座

- **纵向隔离（无 UI 核心层 `Source/src/`，A5 守卫）**：单向链 `bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`；零 `Qt6::Widgets`/QML，领域与纯算法层禁 `QSettings`/非必要 `Qt6::Gui` 与跨模块 `*_internal.h`。
- **横向隔离（UI 层 `Source/ui/`，A6 守卫）**：底座 `bfc_ui_kit` + 9 互不可见业务库（`binary`/`text`/`folder`/`table`/`image`/`archive`/`executable`/`media`/`registry`）+ 薄宿主 `bfc_shell`；禁跨业务库 `#include`/链接，跨页跳转由 `bfc_shell` 编排。
- **六大底座**：
  1. `AsyncTaskHost`（`bfc_execution`）：统一取消、析构等待、`QPointer` 防重入与高频进度节流，禁手写裸 `QThread`；重活后台预处理并 move-only 交付。
  2. `AtomicDocumentWriter`：快照防篡改 → 保原编码/换行 → 临时文件原子提交。
  3. `IWorkflowPage`（ISP 最小契约）：全部嵌入式工作流页继承 `QWidget`（仅独立弹窗 `QDialog`，名实一致）；页面选项状态/默认值与内容提取管线单一真源解耦，防页面膨胀。
  4. `PreferencesBus + apptheme`：L1 Tokens → L2 语义属性 → L3 薄原语；全局仅 `qApp` 挂单层缓存 QSS，严禁业务内联/窗口二层 `setStyleSheet` 与绕过主题原语的自绘硬编码。
  5. **性能、低开销与原生底座**：守住高性能 × `O(visible)` 高帧率 × 有界低内存（大视图一律分页虚拟化与有界缓存，禁硬塞内存控件）；热路径反模式由 `audit_perf_hotpaths.py` 永久机审。
  6. **单一真源与机审下沉**：版本号（`bump_version.ps1`）、身份、工作流 ID、格式化、暗色判据、Tokens、枚举文案与文档事实均只保留一份权威定义；凡可机械校验的禁令与底座复用契约一律下沉至 CMake / `audit_perf_hotpaths.py` / 全工作流契约测试，不靠记忆自律。

---

## 3. 安全底线、技术选型与务实演进边界

- **C++20 / Qt 6 安全底线**：`/W4 /we4062 /we4267 /we4834`、`enum class`、RAII、`[[nodiscard]]`、`QT_DISABLE_DEPRECATED_BEFORE`、T1 ASan 与 `bfctest::auditWidgetTree()`（WCAG `≥ 4.5:1`）。禁 `QObject` 混用智能指针、裸 `new`/`delete`、无上限 `file.readAll()`、`[&]` 异步捕获栈变量、旧式 `SIGNAL()`/`SLOT()`、回调自毁/嵌套 `exec()`、UI 线程同步 I/O、全局 QSS 锁字号；非 `const` 容器遍历用 `std::as_const`，64 位用 `qint64`/`quint64`；Win32 句柄/注册表/线程 100% RAII + `std::jthread`；子进程参数数组 + 超时；归档防路径穿越；HTML 转义不可信输入。
- **量化先行与务实演进边界**：性能/冷启动改动先实测定位瓶颈，再改并下沉 `test_perf_budgets` 锁死；不为未经验证的假想场景过度设计（跨平台、国际化、迁移层均按真实阶段需求推进），仅常守两条零成本演进边界——逻辑分支用 `enum class`（禁用户文案判等），平台专属 API 收口入 `src/platform/` 与 `ui/kit/*_win.cpp`。
- **技术选型、合规与零硬编码**：本体守住 `C++20 + C（静态开源库）+ Qt 6` 轻量路线；外围能力优先许可安全库（MIT/BSD/Apache-2.0/Zlib/MPL/Public Domain/LGPL，禁 GPL/AGPL）**纯源码静态编入 `src/third_party/`**（0 预编译二进制、留 `LICENSE`、薄适配器、禁留双套路径）。成品必随包分发根目录 `LICENSE`、启用 `/guard:cf`/`/CETCOMPAT`/`/Brepro`/`/ffile-prefix-map` 零本机路径泄露并经 `audit_install.ps1` 总安检；源码与脚本零盘符/IDE/Qt 补丁号/宿主机工具硬编码；不改系统缩放、未经同意不覆正式安装目录；`.iss`/`.isl` 强制 UTF-8 BOM。

---

## 4. 环境、高频命令与分级门禁

- **执行环境**：全部项目 `.ps1` 一律用 `pwsh -NoProfile -File ...`（PS 7，严禁用 `powershell.exe`，禁 PS 5.1 内嵌 `pwsh -Command` 传双引号变量）；查代码优先查 `CODE_MAP.md`，先复现锁红再改，改公共头或 `≥ 5` 文件先盘影响面。
- **高频命令**（全表见 `TOOLS_GUIDE.md`）：
  - 最小受影响增量编测：`pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact`（或 `-Targets <t1,t2> -TestRegex "<re>"` / `-Labels` / `-Asan`）
  - 静态 + CI 账单 + 热路径秒检：`pwsh -NoProfile -File Source/tools/lint_diff.ps1` · `pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode All` · `python Source/tools/audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json`
  - 真实样本 + DPI 实窗：`pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick`（发版 `-Full -CleanPath` / `-Large`）· `pwsh -NoProfile -File Source/tools/test_dpi_real_samples.ps1 -Quick`（或 `-Full`）
  - 完整门禁、回滚必红与极速清理：`pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests` · `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode RevertCheck -RevertCheckPhase CTest -RevertFiles <file> -RevertTestRegex <re> -OffscreenTests` · `pwsh -NoProfile -File Source/tools/clean_workspace.ps1`

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | `lint_diff.ps1`（改 `Source/tools/*.ps1` 跑 `verify_toolchain.ps1`） |
| **局部修复（单算法/单模块）** | `dev.ps1 -Affected`（或 `-Targets`） | 受影响 CTest + `lint_diff.ps1`；未改布局免实窗 |
| **L1 单业务模块交付** | 复用 `_build` 增量 Release | 本模块 T1+T2 CTest + `_real_samples/`；改布局/渲染必跑 `test_dpi_real_samples.ps1` |
| **L1 底座 / `shell` / `CMakeLists.txt`** | 复用 `_build` 增量 Release | `check_refactor_ledger.ps1 -Mode All` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck` + 受影响实窗与真实样本 |
| **L2 里程碑发版（收官 1 次）** | `clean_workspace.ps1` 清洁构建 | **前置独立对抗审查** → `check_refactor_ledger.ps1 -Mode All` + 完整 L2 流水线（见 `TOOLS_GUIDE.md §5`）→ `clean_workspace.ps1` → 推双远端与 Tag |
