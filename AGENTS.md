# Compare 对比大师 — 顶层架构与工程规范（V4 精炼版）

> 产品名：**Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容）。定位：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/云盘/VFS/VCS），以零数据损坏、BC5 高效骨架 + Apple 皮肤与专业算法深度替代并超越 Beyond Compare 5。
>
> **文档分层（控常驻 Token、零截断）**：所有高频入口文档（`AGENTS.md`/`ITERATION_PLAN.md`/`CODE_MAP.md`）单文件严控 `≤ 12 KB`（1 次读完、历史明细滚存至 `Source/docs/`）；详细脚本参数与发版模板见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)，模块与测试映射见 [CODE_MAP.md](Source/docs/CODE_MAP.md)，UI 细则见 [DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md)，路线图见 [ITERATION_PLAN.md](ITERATION_PLAN.md)。

---

## 1. 环境与工具一行速查表（零探测直调，严禁临时重写）

- **本机固定环境**：`pwsh` 7（**禁止** Windows PowerShell 5.1 语法或 `powershell.exe`）、VS2022 `v143` x64 + Ninja + Qt `6.8.3` + Inno Setup 6 + `clang-tidy`/`clang-format`/`qmllint`/MSVC ASan + 本机 BC5（`D:\software\Beyond Compare 5\BCompare.exe`）+ 真实复杂样本库 `_real_samples/`（不入 Git）。
- **常用命令（直接执行，不再翻脚本或手动探测 Qt/VS 路径）**：
  - **增量编 + 定向测（自动加载 vcvars64/Qt/Ninja，缺 `_build` 自动 Configure，加 `-Compact` 降噪输出）**：
    `pwsh -NoProfile -File Source/tools/dev.ps1 -Targets <t1,t2> -TestRegex "<regex>"` 或 `-Labels <t1_core|ui_text|ui_kit|shell>`
  - **ASan 内存安全快测（T1 核心层）**：
    `pwsh -NoProfile -File Source/tools/dev.ps1 -Asan -Targets <t1_target> -TestRegex "<regex>"`
  - **增量静态体检（仅扫 `git diff` 改动 + 版本一致 + BOM + 保护文件）**：
    `pwsh -NoProfile -File Source/tools/lint_diff.ps1`
  - **版本号 5 处一键同步 / 校验**：
    `pwsh -NoProfile -File Source/tools/bump_version.ps1 -Version vX.Y.Z -Build YYYYMMDD_HHMMSS`（加 `-CheckOnly` 仅校验）
  - **真实复杂样本一键回归（27 脏样本 + 全工作流样本）**：
    `pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick`（发版前加 `-Full -CleanPath`）
  - **动态 `PerMonitorV2` 实屏截屏（自动读取真实物理屏/DPI 上限）**：
    `pwsh -NoProfile -File Source/tools/capture_ui.ps1 -CompareExe <exe> -OutDir <dir> -Theme both`
  - **完整门禁 & 回滚必红（收尾仅跑 1 次）**：
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests`
    `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode RevertCheck -RevertCheckPhase CTest -RevertFiles <file> -RevertTestRegex <re> -OffscreenTests`
  - **CMake 官方预设**（位于 `Source/CMakePresets.json`）：`cmake --preset dev` / `asan` / `v3-msvc2022-release`（本机若装有 `sccache` 自动启用缓存）。

---

## 2. 二维模块架构与五大统一底座

- **纵向隔离（无 UI 核心层 `Source/src/`，A5 守卫）**：单向链 `bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`；零 `Qt6::Widgets`/QML 链接，由 `legacy_guards.cmake` 校验白名单与头文件可见性。
- **横向隔离（UI 层 `Source/ui/`，A6 守卫）**：公共底座 `bfc_ui_kit` + 6 个互不可见业务库（`bfc_ui_binary`、`bfc_ui_text`、`bfc_ui_folder`、`bfc_ui_table`、`bfc_ui_image`、`bfc_ui_viewers`）+ 薄宿主 `bfc_shell`；严禁跨业务库 `#include` 或链接，跨页跳转发强类型信号由 `bfc_shell` 编排。
- **五大底座**：
  1. `AsyncTaskHost`（`bfc_execution`）：收口取消/析构等待/`QPointer` 防重入与 33ms 进度节流，禁手写裸 `QThread` 子类。
  2. `AtomicDocumentWriter`：快照防篡改 → 保原编码/换行符 → 临时文件原子提交；**禁从截断预览回读写盘**。
  3. `IWorkflowPage`（ISP 最小契约）：11 类嵌入式工作流页统一继承 `QWidget`（仅独立弹窗继承 `QDialog`），专项能力走可选接口。
  4. `PreferencesBus + apptheme`：L1 Design Tokens 四端适配 → L2 语义属性 → L3 薄原语（`ToggleSwitch`/`SegmentedGroup`/`ColorSwatchWidget`/`EmptyStateOverlay`）；**禁业务内联 `setStyleSheet` 硬编码与裸 `Qt::BDiagPattern`**。
  5. **边界清晰与反淤积治理（契约/实现分离 + 软水位减压）**：
     - **契约与实现彻底解耦（全局适用）**：接口契约层（`.h`/`.hpp`、协议、公共接口）只放稳定声明（类型、枚举、结构体、签名、`constexpr` 及语法必需模板，最多 1 行 trivial getter/setter 或 `= default`/`= delete`）；实现层（`.c`/`.cpp`/适配器）隐藏全部业务逻辑与私有细节，**严禁串写**（禁非模板函数体塞 `.h`，禁 `.c`/`.cpp` 用裸 `extern` 替代头文件或散落跨文件契约）。
     - **反贴线与留余量治理**：守住硬红线（生产实现 `.c`/`.cpp`/`.qml`/`shell_ext/` `≤ 1,200` 行、头文件 `≤ 300` 行且全登记 `SOURCES`、单类 `≤ 2,500` 行），**绝不靠放宽阈值掩盖结构淤积**；以 **`950–1,000` 行**为软水位线，触及已 `> 1,050` 行热点/枢纽文件时须顺手抽离 1 个高内聚子模块（200–300 行）压回 `800–900` 行留足余量（防 `*_ops.cpp` 假拆、防 300–900 行机械碎拆）。

---

## 3. 六大通用工程与 AI 协作硬规则

1. **成本漏斗、工具优先与前置防返工（防空耗 Token）**：
   - 严格按 **编译器/静态检查 → 增量 T1/T2 单测 → 自动 UI 几何/对比度断言 → 少量核心截图审审美 → 全量 L2 门禁** 逐级推进；严禁跳级全量编或批量看图找低级 Bug。
   - 凡 `Source/tools/` 已有脚本严禁临时重写；同类辅助脚本预计复用 ≥ 2 次必须参数化沉淀入 `Source/tools/` 并登记速查表；查文件/测试目标优先查 [CODE_MAP.md](Source/docs/CODE_MAP.md)。
   - **先复现锁红、再改实现**（修 Bug 先落 1 条最小失败回归）；触及公共头文件（`apptheme.h`/`iworkflowpage.h`/`CMakeLists.txt`）或 ≥ 5 个文件前先盘清影响面与精准验证命令再批量修改。
2. **能交机器绝不靠人/AI 肉眼（防错下沉）**：
   - **跨文件同步一律单源派生**：版本号 5 处（`VERSION.txt`/`CMakeLists.txt`/`appversion.h`/`Compare.iss`/`AppxManifest.xml`）、Design Tokens、枚举文案禁止人工多点手改。
   - **编译期与静态分析覆盖全生产**：优先用强类型 `enum class`、RAII、`[[nodiscard]]`、`[[deprecated("...")]]`（迁移期由编译器列全量调用点）、`/W4 /we4062 /we4267 /we4834`、Qt 防护宏、`clang-tidy` 增量扫描与 T1 ASan。
   - **可计算 UI 缺陷归代码断言**：文字截断、同层控件重叠/越界、零尺寸交互控件、深浅 WCAG 对比度（正文 ≥ 4.5:1）、Win95 助记符 `(S)(F)` 残留，统一用 `bfctest::auditWidgetTree()` 秒级扫描；视觉看图聚焦审美、呼吸感与 BC5 对标。
3. **全局投入产出律（实证规划 + 核心自研/外围开源 + 存量置换）**：
   - **实证短板驱动迭代**：每次立项先核查真实源码、性能基线与已落地能力，以“用户痛点 × 工程 ROI”排期，避免按陈旧路线图惯性开发或重复建设；依托 A5/A6 双轨交替（核心零 UI 先行过测 → UI 薄胶水接入）。
   - **护城河自研，外围借力成熟开源（含算法与 UI）**：把自研精力聚焦核心竞争力（对比/合并算法、有界流式内存边界、原子写盘与 Apple 体验）；复杂格式解析、压缩/哈希、通用 UI 分屏/停靠等外围设施，**开工前必先调研业内成熟且许可安全（MIT/BSD/Apache-2.0/Zlib/LGPL，禁 GPL/AGPL）的开源库**，隔离在 `third_party/` 独立静态库并保留 `LICENSE`，业务层仅走薄适配器。
   - **反沉没成本与反熵增**：定期审视既有手写模块——若某自研底层在规范覆盖或维护成本上明显弱于成熟开源替代，果断整块置换而非继续打补丁；禁止保留双套旧路径，新增兼容开关须标退出条件，热路径改动须附量化对比。
4. **真实样本、全表面交互与写盘四重不变量**：
   - 本地验收一律驱动 `_real_samples/` 真实复杂样本与真实 `Compare.exe`（严禁手造玩具数冒充真实场景，覆盖不足先主动联网扩库入 `_real_samples/`，不入 Git）；UI 验收必须覆盖 **全可点击浮层 × 动态交互（拖分割条/三档缩放/`Ctrl+滚轮`/排序）× 热切换（浅↔深、100%↔150% DPI）**，窗口尺寸严禁超过实时读取的 `PerMonitorV2` 物理工作区；涉及 UI 布局/核心算法改动须与本机 BC5 同样本双边实窗对照。
   - 写盘/合并/同步/归档修改必须满足四重不变量：① 原编码/换行符零静默篡改；② 失败/取消/占用时原文件 SHA-256 零损坏且零垃圾残留；③ 撤销/回滚可还原；④ 畸形/截断/超限输入零崩溃并输出自然中文提示。
5. **C++20 / Qt 6 安全底线与外部边界防腐**：
   - 严禁 `QObject` 对象树混用智能指针、`[&]` 异步捕获栈变量、旧式 `SIGNAL()`/`SLOT()`、回调栈内同步销毁自身或嵌套 `exec()`、主线程/绘制中同步磁盘 I/O、通用 `QWidget` QSS 锁死字号；非 `const` Qt 容器遍历必用 `std::as_const`；64 位算术用 `qint64`/`quint64`。
   - Win32 句柄/注册表/线程 100% RAII 与 `std::jthread`；子进程必须用 `setProgram` + 参数数组（禁拼 shell 串）并设超时；归档读写防路径穿越；HTML/富文本导出转义不可信文本；全中文用户文案严禁泄露内部术语（如“有界流式”“原子保存”）。
   - 不改系统缩放/全局设置，未经明确同意不覆盖 `D:\software\Compare\`；根目录仅保留 7 个文档（`AGENTS.md`/`CHANGELOG.md`/`ITERATION_PLAN.md`/`BUILD_FAILURE_LOG.md`/`README.md`/`LICENSE`/`CONTRIBUTING.md`），`.iss`/`.isl` 强制 UTF-8 BOM。
6. **门禁隔离、踩坑即固化与诚实交付**：
   - **门禁文件所有权隔离**：`Source/cmake/legacy_guards.cmake`、`Source/cmake/guard_selftest/*`、`Source/tools/gate.ps1`、`.github/workflows/ci.yml` 受 CI SHA-256 保护，**未经用户明确授权严禁修改或调高任何 `QUOTA`**。
   - 严禁条件静默跳过测试、`QSKIP` 或丢弃 `QTest::qWaitFor` 返回值；所有迁移/修复须通过 **机器报告 `gate_report.json` + 语义守卫 + `RevertCheck` 回滚必红 + 主入口集成测试** 四重实证；计数 > 0 时严禁称“完成/清零/全部”。
   - 踩过的真实坑必须固化为回归单测、构建校验或避坑工具；每个子批次验收通过即小步提交并更新 `ITERATION_PLAN.md`，确保新会话/新模型只读本文件 + `git log -5` 即可零摸索接力。

---

## 4. 分级验证门禁（唯一规则出处）

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | 免测（改 `Source/tools/*.ps1` 时跑 `verify_toolchain.ps1`） |
| **批次内局部修复（单算法/单模块）** | `dev.ps1 -Targets <test,Compare>` 增量编 | `dev.ps1 -Labels`/`-TestRegex` 快验 + `lint_diff.ps1`；未改布局免实窗 |
| **L1 单业务模块交付** | 复用 `_build` 增量 Release | 本模块 T1+T2 CTest + `_real_samples/` 全场景；改布局/渲染时跑双主题 100%/150% 实窗 |
| **L1 底座 / `shell` / `CMakeLists.txt`** | 复用 `_build` 增量 Release | 全量 `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck` + 受影响实窗与真实样本 |
| **L2 里程碑发版（收官 1 次）** | 清 `_build`/`_install` 清洁构建 | 完整 L2 流水线（详见 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)）→ 清理临时目录 → 推双远端与 Tag |
