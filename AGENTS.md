# Compare 对比大师 — 顶层架构与工程规范（V6 精炼版）

> 定位：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/云盘/VFS/VCS），以零数据损坏、BC5 高效骨架 + Apple 皮肤与专业算法深度替代并超越 Beyond Compare 5（可执行文件、CLI 与持久化契约保持 `Compare` 兼容）。
>
> **按需分层（控常驻 Token、零截断）**：入口文档严控 `≤ 12 KB`（常驻目标 `8–11 KB`）；详细手册见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)、[CODE_MAP.md](Source/docs/CODE_MAP.md)、[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md)、[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md)、[ITERATION_PLAN.md](ITERATION_PLAN.md)。

---

## 1. 环境与高频命令速查（零探测直调）

- **可移植环境**：VS2022 `v143` x64 + Ninja + Qt `6.8+`（`<7.0`）+ Inno Setup 6 + `clang-tidy`/`clang-format`/`qmllint`/MSVC ASan + 本机原生加速工具（`rg`/`python`/`sccache`/`7z`/`ffmpeg`/BC5，自动探测、缺失优雅降级）+ `_real_samples/`（不入 Git）。**所有项目 `.ps1` 一律用 `pwsh -NoProfile -File ...`（PS 7）执行，严禁用 `powershell.exe`**，禁在 PS 5.1 内嵌套 `pwsh -Command` 传双引号变量。
- **高频命令**（完整清单见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)）：
  - **增量编 + 定向测**（自动加载环境、`-Compact` 降噪、`-Asan` 跑 T1 内存检测）：
    `pwsh -NoProfile -File Source/tools/dev.ps1 -Targets <t1,t2> -TestRegex "<re>"` 或 `-Labels <t1_core|ui_text|ui_kit|shell>`
  - **增量静态体检**（版本一致 + BOM + 保护文件 + `qmllint`/`clang-tidy`）：`pwsh -NoProfile -File Source/tools/lint_diff.ps1`
  - **热路径与交互静态秒检**（`<0.5s` 紧凑摘要，防卡顿/低开销/交互退化）：`python Source/tools/audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json`
  - **真实样本回归**：`pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick`（发版前 `-Full -CleanPath` 与 `-Large`）
  - **完整门禁 & 回滚必红**（收尾各跑 1 次）：
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests`
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode RevertCheck -RevertCheckPhase CTest -RevertFiles <file> -RevertTestRegex <re> -OffscreenTests`

---

## 2. 二维模块架构与六大统一底座

- **纵向隔离（无 UI 核心层 `Source/src/`，A5 守卫）**：单向链 `bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`；零 `Qt6::Widgets`/QML 链接，无状态领域与纯算法层禁 `QSettings`/非必要 `Qt6::Gui` 与跨模块私有头 `*_internal.h`，由 `legacy_guards.cmake` 校验。
- **横向隔离（UI 层 `Source/ui/`，A6 守卫）**：底座 `bfc_ui_kit` + 6 个互不可见业务库（`binary`/`text`/`folder`/`table`/`image`/`viewers`）+ 薄宿主 `bfc_shell`；严禁跨业务库 `#include` 或链接，跨页跳转发强类型信号由 `bfc_shell` 编排。
- **六大底座**：
  1. `AsyncTaskHost`（`bfc_execution`）：统一取消/析构等待/`QPointer` 防重入与 33ms 进度节流，禁手写裸 `QThread` 子类；重活（大文件解码/排序/探针/CRC/同步校验）一律后台预处理并 move-only 交付。
  2. `AtomicDocumentWriter`：快照防篡改 → 保原编码/换行符 → 临时文件原子提交；**禁从截断预览回读写盘**。
  3. `IWorkflowPage`（ISP 最小契约）：11 类嵌入式工作流页继承 `QWidget`（仅独立弹窗继承 `QDialog`，命名名实一致），专项能力走可选接口。
  4. `PreferencesBus + apptheme`：L1 Design Tokens → L2 语义属性 → L3 薄原语（`ToggleSwitch`/`SegmentedGroup`/`ColorSwatchWidget`/`EmptyStateOverlay`）；**全局仅在 `qApp` 挂单层缓存 QSS，禁业务内联/窗口二层 `setStyleSheet` 与裸 `Qt::BDiagPattern`**。
  5. **性能、低开销、全交互与原生融入契约底座**（详规见 [PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md)）：守住 **高性能 × `O(visible)` 120Hz 流畅 × 有界低内存低开销**（严禁狂吃内存换速度）；内存配置镜像、DPR 感知离屏有界缓存、全虚拟化固定行高、150ms 防闪烁与关标签回收、统一 `Esc`/焦点/三级反馈/引号路径/原位重比、Windows 原生清单（`longPathAware`+`PerMonitorV2`）与单实例标签复用。
  6. **契约/实现解耦与反贴线治理**：
     - **声明与实现严禁串写**：`.h`/`.hpp` 只放稳定声明（类型、枚举、结构体、签名、`constexpr` 与语法必需模板，最多 1 行 trivial getter/setter 或 `= default`/`= delete`）；`.c`/`.cpp` 隐藏全部逻辑（禁非模板函数体塞 `.h`，禁裸 `extern` 散落跨文件契约）。
     - **硬红线 + 软水位减压**：守住实现（`.c`/`.cpp`/`.qml`/`shell_ext/`）`≤ 1,200` 行、头文件 `≤ 300` 行（全登记 `SOURCES`）、单类 `≤ 2,500` 行，**绝不放宽阈值**；软水位 `950–1,000` 行，触及 `> 1,050` 行须顺手抽 1 个高内聚子模块压回 `800–900` 行（禁 `*_ops.cpp` 假拆与机械碎拆）。

---

## 3. 六大工程与 AI 协作硬规则

1. **工具合并、成本漏斗与前置防返工**：
   - **合并工具调用降耗提速**：单回合将独立检索/读写/编辑合并为批量调用，多条无依赖检查/命令合并为一条并发执行；编译、测试、静态体检、正则扫描与批量重构优先交给本机原生工具（`dev.ps1 -Compact`、`sccache`、`rg`、`python`、`clang-format/tidy`、`ctest --parallel --output-on-failure`）并仅回传紧凑摘要，严禁手搓重复劳动与刷屏耗 Token。
   - 按 **编译/静态检查 → 增量 T1/T2 单测 → 自动 UI 断言 → 少量核心截图审审美 → 全量 L2 门禁** 推进；预计复用 ≥ 2 次脚本须参数化沉淀，查代码优先查 [CODE_MAP.md](Source/docs/CODE_MAP.md)；先复现锁红再改实现，改公共头或 ≥ 5 文件前先盘影响面。
2. **机审下沉与单一真源（无机械守卫，规范必退化）**：
   - 版本号（`bump_version.ps1`）、应用身份、工作流 ID、字节/时间格式化、暗色判据、Design Tokens、枚举文案全部**单一真源**，架构约束同步下沉 `legacy_guards.cmake` / `.clang-tidy` / 账单脚本机审。
   - 静态防护：`enum class`、RAII、`[[nodiscard]]`、`[[deprecated("...")]]`、`/W4 /we4062 /we4267 /we4834`、全层 Qt 防护与 `QT_DISABLE_DEPRECATED_BEFORE`、`clang-tidy` 与 T1 ASan；截断/越界/零尺寸/WCAG 对比度（≥ 4.5:1）/Win95 助记符交 `bfctest::auditWidgetTree()` 机审，看图只审审美与 BC5 对标。
3. **技术选型与零环境硬编码（换机即用、换机即迭代）**：
   - **实证先行 + 护城河自研，外围借力开源**：产品本体守住 `C++20 + C（静态开源库）+ Qt 6` 极致轻量，核心对比/合并/有界流式/原子写盘/Apple 体验自研；格式解析/压缩/哈希等外围能力优先选用许可安全（MIT/BSD/Apache-2.0/Zlib/MPL/Public Domain/LGPL，禁 GPL/AGPL）开源库**纯源码静态编入 `third_party/`**（0 预编译 `.dll/.lib`、留 `LICENSE`、走薄适配器）；置换旧实现禁留双套路径，热路径附量化对比。
   - **零环境/路径硬编码**：源码与工具链脚本禁写死绝对盘符、IDE 发行版（如 `Community`）、Qt 补丁号及宿主机外部 DLL/EXE（如系统 `tar.exe`/`winsqlite3.dll`）；工具链统一按「显式参数 → 环境变量/本地忽略配置 → 动态探测」解析，运行期支持便携/隔离配置模式。
4. **真实高压样本、全表面交互与写盘四重不变量**：
   - **真实样本严禁自造数据**：正常大样本与脏数据必须取自公开真实数据集/官方畸形测试集入 `_real_samples/`（不入 Git）；回归须覆盖大容量（含 `>4 GB`/万级目录峰值内存）与全量畸形集，禁跳过大文件或放宽合法配对退出码。
   - UI 验收覆盖 **全浮层 × 动态交互 × 浅深/100%–150% DPI 热切换**，不超 `PerMonitorV2` 工作区，改核心布局/算法须与 BC5 对照；写盘/合并/同步/归档守住：① 原编码/换行符零篡改；② 失败/取消原文件 SHA-256 零损坏零残留；③ 可撤销回滚；④ 畸形/超限输入零崩溃并自然中文提示。
5. **C++20 / Qt 6 安全底线与产品体验防腐**：
   - 禁 `QObject` 混用智能指针、裸手工 `new`/`delete`（一律 RAII/`unique_ptr`）、无上限 `file.readAll()`（走有界读）、`[&]` 异步捕获栈变量、旧式 `SIGNAL()`/`SLOT()`、回调自毁/嵌套 `exec()`、UI 线程同步 I/O、全局 QSS 锁字号；非 `const` Qt 容器遍历用 `std::as_const`，64 位算术用 `qint64`/`quint64`。
   - **热路径与低开销红线**：禁 `paintEvent`/`Model::data` 内执行正则、无缓存 `QSettings`、同步文件开关或高频字符串分配；禁大视图用 `QTableWidget`/`QTreeWidget` 或每块 `new QToolButton`；禁 `toPlainText().isEmpty()`；禁无上限撤销/图片整图缓存；全局 `qApp` 事件过滤器必前置 `event->type()` 早退；工作流快捷键必设 `WidgetWithChildrenShortcut` 且每页单 `Esc` 责任链。
   - Win32 句柄/注册表/线程 100% RAII 与 `std::jthread`；子进程用 `setProgram` + 参数数组并设超时；归档防路径穿越；HTML 转义不可信输入。
   - **向 BC5 看齐说人话**：算法升级优先无感提升默认效果，UI 禁泄露学术算法名/内部术语或留无效兼容控件；不改系统缩放，未经同意不覆盖正式安装目录；根目录仅留 7 文档（`AGENTS.md`/`CHANGELOG.md`/`ITERATION_PLAN.md`/`BUILD_FAILURE_LOG.md`/`README.md`/`LICENSE`/`CONTRIBUTING.md`），`.iss`/`.isl` 强制 UTF-8 BOM。
6. **门禁隔离、反偷懒闭环与诚实交付**：
   - `Source/cmake/legacy_guards.cmake`、`guard_selftest/*`、`Source/tools/gate.ps1`、`.github/workflows/ci.yml` 受 CI SHA-256 保护，**未经用户明确授权严禁修改或放宽 `QUOTA`**。
   - 禁静默跳过测试、`QSKIP` 或丢弃 `QTest::qWaitFor` 返回值；修复须通过 **`gate_report.json` + 语义守卫 + `RevertCheck` 回滚必红 + 主入口集成测试**；计数 > 0 严禁称“清零/全部”。
   - 跨阶段大改须落盘可机检总账单、分批停靠小步提交，阶段收官经独立只读对抗审查清零，并同步更新 `ITERATION_PLAN.md`。
   - **L2 发版前置独立对抗审查铁律**：每次进入 L2 里程碑发布前，**必须**先执行独立对抗审查，逐项核验当前版本所有迭代目标是否真实闭环落地（严禁敷衍应付或未达标硬发）；若仍有未完成项或 P0/P1 缺陷，必须继续修复补测直至 0 P0 / 0 P1 且目标全部达标，方可进入 L2。

---

## 4. 分级验证门禁（唯一规则出处）

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | 免测（改 `Source/tools/*.ps1` 跑 `verify_toolchain.ps1`） |
| **局部修复（单算法/单模块）** | `dev.ps1 -Targets <test,Compare>` | `dev.ps1 -Labels`/`-TestRegex` + `lint_diff.ps1`；未改布局免实窗 |
| **L1 单业务模块交付** | 复用 `_build` 增量 Release | 本模块 T1+T2 CTest + `_real_samples/`；改布局/渲染跑双主题 100%/150% 实窗 |
| **L1 底座 / `shell` / `CMakeLists.txt`** | 复用 `_build` 增量 Release | `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck` + 受影响实窗与真实样本 |
| **L2 里程碑发版（收官 1 次）** | 清 `_build`/`_install` 清洁构建 | **前置独立对抗审查核验目标闭环** → 完整 L2 流水线（见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)）→ 清临时目录 → 推双远端与 Tag |
