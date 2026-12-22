# Compare 对比大师 — 软件与测试顶层架构规范（V3 定型版）

> 定位：以“商业级零数据损坏、零已知高危 Bug、2026 现代流畅体验、高效率本地替代并超越 Beyond Compare 5”为核心的长期架构与研发宪章。产品展示名为 **Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容）。

## 1. 软件整体架构：二维矩阵模块化 + 五大统一底座

### 1.1 物理目录与 CMake 二维依赖矩阵（编译期 + 头文件双隔离）
- **无 UI 核心层（`Source/src/`，纵向 A5 守卫）**：
  - 单向依赖链：`bfc_domain → bfc_io → bfc_algorithms → bfc_execution → bfc_infrastructure → bfc_application`。
  - **物理隔离**：`Source/src/` 仅存放无 UI 头文件与实现，严禁出现任何 `QWidget`/QML 头；CMake 强制校验零 `Qt6::Widgets` / QML 链接，并由 `Source/cmake/legacy_guards.cmake` 校验 Qt 头文件白名单与核心层头文件单向可见性。
- **界面模块层（`Source/ui/<module>/`，横向 A6 守卫）**：
  - `Source/ui/kit/`（`bfc_ui_kit`）：公共控件、主题/调色盘/快捷键总线 `PreferencesBus`、`PrintBus`、`IWorkflowPage` 统一页面契约。
  - 6 个物理隔离业务模块库（各自头文件设为 `PRIVATE` 或仅向 `bfc_shell` 暴露工厂/契约，互不可见）：
    - `Source/ui/binary/`（`bfc_ui_binary`）：独立 `BinaryComparePage`（每标签独立实例与独立线程，废除共享 `binaryPage_` 上下文切换）、`HexViewWidget`、`HexSearchBar`、`BinaryReportDialog`。
    - `Source/ui/text/`（`bfc_ui_text`）：`TextCompareDialog`（统一主窗格实时编辑与流式只读对比）、`TextMergeDialog`、`TextFindBar`、`TextPatchDialog`、`TextRulePresetsDialog`。
    - `Source/ui/folder/`（`bfc_ui_folder`）：`FolderCompareDialog`、`FolderMergeDialog`、`FolderFilterBar`。
    - `Source/ui/table/`（`bfc_ui_table`）：`TableCompareDialog`。
    - `Source/ui/image/`（`bfc_ui_image`）：`ImageCompareDialog`。
    - `Source/ui/viewers/`（`bfc_ui_viewers`）：`Archive` / `Executable` / `Registry` / `Media` 四个专业比较页。
  - `Source/ui/shell/`（`bfc_shell`）：薄宿主 `CompareWindow`（仅管标签容器、主页 QML 桥接、跨工作流信号路由）、`SettingsDialog`、`HelpDialog`、`CmdPalette`。
  - **CMake A6 守卫**：严禁任何 `bfc_ui_<A>` 链接或 `#include` 另一个 `bfc_ui_<B>` 或 `bfc_shell`；跨工作流跳转（如 `Folder → Text`、`FolderMerge ↔ TextMerge`）统一发强类型请求信号由 `bfc_shell` 编排。

### 1.2 五大统一基础设施（消灭各页面重复手写高危代码）
1. **统一异步任务宿主（`AsyncTaskHost`，`bfc_execution`）**：收口取消令牌、析构自动 `requestCancel() + wait()`、先置空任务句柄再派发完成/错误回调，跨槽派发用 `QPointer` 防对象销毁/重入，并内建进度上报时间窗节流（防热循环打爆主线程事件队列）；与页面运行态控件禁用自动联动，禁止各页面手写裸 `QThread` 子类。
2. **统一原编码原子落盘器（`AtomicDocumentWriter`，复用 `textcodec` + `texteditfile`）**：所有文本、合并、CSV 单元格写回、补丁与报表统一经由“快照防外部篡改校验 → 保留原编码（UTF-8/BOM/UTF-16/GB18030）与换行符 → 临时文件原子提交 → 自然中文错误转换”落盘；**严禁从 UI 截断预览回读文本写盘**。
3. **统一页面生命周期契约（`IWorkflowPage`，`bfc_ui_kit`）**：全部 11 类工作流页面统一实现生命周期、未保存校验、会话存取与偏好刷新；遵循**最小契约原则（ISP）**，公共基类只放全员通用契约，少数页面专有能力（如文件夹子项导航、合并、偏移跳转）拆为可选能力接口；嵌入式工作流页统一继承 `QWidget`（仅独立弹窗继承 `QDialog`）。
4. **统一偏好总线与轻量三层 UI 样式架构（`PreferencesBus` + `apptheme`，`bfc_ui_kit`，详规见 [DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md)）**：集中管理深浅主题、按主题隔离的差异调色盘、应用字体与等宽缩放、全部可配置快捷键并实时广播至全部窗口与标签页；视觉层采用 **L1 Design Tokens 单一真源 → 四端适配（`QPalette` / 全局 QSS / QML `themeTokens` / 自绘与 HTML CSS）→ L2 语义角色属性契约 → L3 薄 UI 原语** 解耦“业务骨架”与“视觉皮肤”，严禁业务页手写局部 `setStyleSheet` 硬编码颜色、圆角或固定 `px` 字号，亦禁止在 `paintEvent`/Model/Delegate/HTML 中散落旧色板硬编码（仅运行时任意数据色块/字体实时预览可动态设内容色/字体且边框圆角仍走全局 Token）。
5. **规模、资产全覆盖与模块化治理红线（防巨石假拆分、防机械碎拆与盲区）**：分离“算”（无 UI 层状态机/对齐映射/词法扫描）与“画”（薄 UI 视图）；**全仓生产资产**（含 `Source/src/`、`Source/ui/`、`Source/compare_app/*.qml`、`Source/shell_ext/`）统一受 `1200` 行硬上限约束，且所有参与编译的 `.h` 必须显式登记进 CMake `SOURCES`；**坚持按职责拆、双端防偏移**：① **防假拆分**：严禁通过 `*_ops.cpp` 把 God Class 横向切片或把 >50 行非模板实现塞进 `.h` 绕过检查——单类聚合 > `2,500` 行或 `.h` > `300` 行时，禁止继续追加切片，必须先剥离拥有独立状态的正规 `.h + .cpp` 子控件/子控制器（只通过信号与数据结构通信，禁止反向持有 `Dialog*` 友元伪子类）；② **防机械碎拆**：仅当存在独立职责、独立状态、不同变更频率或明确编译隔离价值时才拆分（如按 Token / QSS / Icons / WinFrame 拆分 `apptheme`），高内聚的 300–900 行模块严禁按行号提前硬切为无独立边界的碎片文件。

---

## 2. 测试整体架构：四层金字塔 + 真实环境沙箱底座

> 核心准则：**不为现实中几乎不发生的极端理论冷门场景空耗测试；把火力 100% 集中在用户上手即感知、影响数据安全/核心体验或导致功能不可用的真实高频闭环上**。

### 2.1 统一 UI 测试沙箱底座（`bfc_ui_test_support`）
- 所有 UI 测试统一通过 `BfcUiTestApp` 启动，强制内建 3 项保障：
  1. **`QSettings` 临时 INI 沙箱隔离**：严禁读写或污染本机真实注册表 `HKCU\Software\LiHao\Compare`。
  2. **真实生产样式与字体挂载**：默认执行 `configureApplicationFont` 并加载真实 `apptheme::buildStyleSheet()` 全局 QSS，杜绝“裸控件单测绿灯、真实程序被 QSS 锁死”。
  3. **通用契约合规套件 `verifyWorkflowPageContract(IWorkflowPage*)`**：对全部 11 类页面自动统一断言 `sessionState` 存取往返一致性、真实 QSS 下 `Ctrl+滚轮` 缩放生效、主题/字号热更新无报错及析构安全。

### 2.2 四层测试分工与 CI/本地双轨对齐
1. **T1 无 UI 核心与数据安全测试（`bfc_domain..bfc_application`，毫秒~秒级）**：聚焦中文多编码（GBK/GB18030/UTF-16）、超长字段不截断、列错位映射、目录段剪枝、单文件无权限容错、跨行注释词法与 64 位流式边界。
2. **T2 单模块隔离 UI 测试（仅链接 `bfc_ui_<mod> + bfc_ui_test_support`）**：秒级增量编译链接；跑 `verifyWorkflowPageContract` + 本模块高频用户操作闭环（触发 UI → 验证底层文件/状态真实结果）。
3. **T3 宿主集成与跨工作流闭环测试（`bfc_shell`，单测文件超 1,500 行按专题拆分）**：专测多标签后台未保存关闭拦截、多窗口配置广播、全部自定义快捷键真实按键触发、`FolderMerge ↔ TextMerge` 跨页合并落盘全链路；优先通过公共契约与主入口驱动，避免直接依赖具体业务模块内部头。
4. **T4 实窗 DPI（100%/150%）、性能护栏、真实脏样本库与反假绿底线**：CTest 区分 `offscreen`（GitHub Actions Windows CI 与本地快跑 100% 绿灯，禁止在 `verify_runtime.ps1` 硬编码本机 Qt 路径）与物理桌面 `100%/150%` 实窗验收（`stderr=empty`）、4 GB / 5 万文件性能基线护栏，以及本地 `_real_samples/` 真实复杂样本库与显式边界/畸形脏样本集（0 字节、截断包、损坏库头、乱码混合编码、锁定文件，不入 Git）；**所有测试严禁条件静默跳过（如 `if (target)` 缺失直接返回 `true`）或丢弃 `QTest::qWaitFor` 等等待返回值**，每个独立核心解析/写盘模块应配独立 T1 单测。

### 2.3 自主测试与验收硬标准（替代 BC5 主力自用 → 开源演进，不折腾极端冷门）
> 执行纪律：以下验收闭环由实施者**主动执行并兜底**，无需用户逐步提醒；聚焦日常高频真实体验与数据安全，**不为极端冷门场景（如恶意畸形 Fuzz/企业域权限）空耗精力**。
- **全量真实复杂样本 + 主动联网扩库（严禁玩具假数）**：所有本地功能验证、回归、新特性测试及实窗验收，**严禁手造极简玩具文件冒充真实场景**，一律使用 `_real_samples/` 中的真实复杂文件驱动真实 `Compare.exe`；新格式/新场景覆盖不足时（如 `.xlsm`/`.ods`、复杂中文 `ToUnicode`/`/ObjStm` PDF 等），**动工前主动联网从公开来源下载大量多样真实文件**入 `_real_samples/`（不入 Git）。涉及目录尽量 **100% 全量覆盖**，交付汇报必须给出覆盖清单、`已测/总数` 覆盖率及新下载样本来源与数量（仅 GitHub Actions 云端无样本库的 `offscreen` CI 单测允许最小夹具）。
- **真值断言 + 主入口闭环（告别只看 `exit=1` 和“不崩溃”）**：不满足于退出码与无报错，必须校验关键真值（中文零乱码、数字/日期格式不丢、差异数与全文件概览覆盖正确、顶栏与底栏计数口径完全一致）；必须经真实 `Compare.exe` 启动入口验证 2 路径自动路由、3 路径标准 `left right base` 槽位、中文/空格路径及日常高频连招（`F8/F7` 跳转、过滤、缩放、编辑→撤销→保存重开）。
- **视觉几何、动态屏幕尺寸上限与双主题/多档 DPI 验图**：每次实窗验收、截屏或 DPI 测试前，**必须以 `PerMonitorV2` 实时动态读取当前电脑的真实物理屏幕尺寸（`Bounds` / `WorkingArea`）与原生 DPI**，严禁写死超出实际物理屏幕的窗口尺寸；任意测试窗口与截屏的最大物理尺寸**不得超过本次读取的真实物理屏幕/工作区尺寸**（按目标缩放 `scale` 钳制逻辑尺寸 `≤ floor(WorkingArea / scale)`），并在验收汇报中记录本次实测读取的物理尺寸与 DPI。实窗核查须肉眼确认：**表头/日期/类型/状态栏/Tab 左首字零截断**、**差异格有清晰高亮且选中态不被洗白**、**跳差异不把主键列滚飞**；同时覆盖**浅色 + 深色主题**与小窗/最大可用实屏两档尺寸（均不超过实测物理屏幕）。
- **本机 Beyond Compare 5 同样本双边实窗截屏对照**：当本机已安装 Beyond Compare 5（`D:\software\Beyond Compare 5\BCompare.exe`）且涉及 UI 布局/视觉样式、核心对比算法或默认展示策略改动时，**交付前自动选取 `_real_samples/` 真实复杂样本同屏拍摄 `Compare.exe` 与 `BCompare.exe` 实窗画面**，逐页核对**对比结果准确性**（差异数、对齐、编码/格式解析、有无漏报/误报）与 **UI 观感差距**（顶部占比、列宽、配色层次、高亮可读性），发现 P0/P1 硬伤当场返工复拍过关后再交付（100% 自研，仅做结果与体验对标，严禁抄袭源码或素材）。
- **写盘/补丁/同步安全闭环 + 导出验真 + L2 日常长稳**：凡涉及写盘、补丁、合并或双向同步，必须在真实样本副本上验证**写入后字节/SHA-256 与原编码无损、反向回滚可还原、外部篡改或文件占用时安全拦截、取消不留垃圾**；导出的 `.patch` 用真实 `git apply --check` 验真，`.reg`/报表核对可用不乱码；L2 发版前做一轮多标签连续开关（20–30 轮真实大样本）确认无明显内存/卡顿退化且旧版 `.bfcsession`/配置平滑兼容。

---

## 3. 八条 C++20 / Qt 6 工程安全红线

1. **Qt 生命周期、对象树与渲染安全**：`QObject` 对象树严禁与 `std::unique_ptr`/`std::shared_ptr` 混用（防 Double-Free），跨异步弱引用一律 `QPointer<T>`；`connect` lambda 必传 `receiver` 且异步严禁 `[&]` 捕获栈变量，彻底禁用旧式 `SIGNAL()`/`SLOT()`；范围 `for` 遍历非 `const` Qt 容器必用 `std::as_const` 防隐式深拷贝；`QThread::finished` 先置空句柄再发结果/弹窗，析构必 `requestCancel(); wait();`，Model 重置先 `beginResetModel()` 再清容器；**严禁在控件信号回调栈内同步 `clear()`/销毁自身或嵌套 `exec()` 重入**；**严禁在 `paintEvent` 或 GUI 主线程做同步磁盘 I/O 与全量哈希/扫描**；全局 QSS 禁止在通用 `QWidget` 上锁死 `font-size`/`font-family`。
2. **原编码原子写盘与路径安全**：落盘必校验外部修改快照、保留原文件编码并经临时文件原子提交，占用失败严禁误报成功；路径前缀判断兼容驱动器根（`E:\` 不拼 `E://`）且大小写不敏感。
3. **64 位算术与解析器边界**：偏移、行数乘积、滚动比例统一用 `qint64`/`quint64`；所有格式解析器校验缓冲区边界、递归深度与解码体积上限并配畸形样本测试；保护 >100 GB 有界流式内存与 `.bfcworkspace`/`.bfcsession`/CLI 兼容性。
4. **2026 全中文用户文案与状态诚实**：面向用户的提示与 CLI 报错统一自然简洁中文，**严禁泄露内部术语**（如“尚未验证”“有界流式”“原子保存”“流式临时文件”“Qt 解码器”“工作台”）；失败/取消提示不得被自动重比瞬间覆盖。
5. **仓库整洁与自研底线**：新增/修改标识符简短清晰（1–3 个语义词）；根目录仅保留 `AGENTS.md`、`CHANGELOG.md`、`ITERATION_PLAN.md`、`BUILD_FAILURE_LOG.md`、`README.md`、`LICENSE`、`CONTRIBUTING.md`；竞品对标优先参考 Beyond Compare 5 与成熟开源项目，产品代码与资源 100% 自研。
6. **PowerShell 7 与用户电脑边界**：统一用 `pwsh`，分步执行并检查退出码，复杂脚本写 `.ps1`（`$ErrorActionPreference = 'Stop'` + 语法校验），失败记入 `BUILD_FAILURE_LOG.md`；保持 `.iss`/`.isl` UTF-8 BOM；**不改系统缩放或全局用户设置，未经明确同意不覆盖 `D:\software\Compare\` 既有安装**。
7. **所有权语义、RAII 与防腐层隔离**：裸指针仅表示观察、永不传所有权；非内存资源（Win32 `HANDLE`/`HKEY`、互斥锁）与多线程 100% 使用 RAII 封装与 C++20 `std::jthread`，杜绝早退/异常漏释放或 `std::terminate()`；框架私有头（如 `*Private`）、过渡兼容层（`Core5Compat`）与平台 OS API 必须收敛至单一防腐层适配文件，严禁在业务模块中散落直调；多参数与状态开关使用强类型 `enum class` / 选项结构体，关键失败路径标注 `[[nodiscard]]`。
8. **编译期强防护、动态检测与崩溃可取证**：约束能交编译器的绝不只靠文档或正则——逐步将 MSVC `/W4 /we4062 /we4267 /we4834` 与 Qt 编译期防护宏（`QT_DISABLE_DEPRECATED_BEFORE=0x060600`、`QT_NO_CAST_FROM_ASCII`、`QT_NO_KEYWORDS`）从核心层扩至 `bfc_ui_*` / `bfc_shell` 与测试层，迁移旧接口优先标 `[[deprecated("...")]]` 由编译器零漏网列点（替代纯人工 grep 盘点）；辅以 `clang-tidy`/`clazy`（L0/L1）与 T1 无 UI 核心层 ASan（`/fsanitize=address`）动态查越界与 UAF（**当前工程尚未接入上述三项及 `sccache`，未接入前须如实标注“未接入”，不得假装已覆盖**）；发布版具备轻量级本地原生 `MiniDump` 崩溃转储，与主动诊断报告形成排障闭环。

---

## 4. 分级精准验证门禁（唯一规则出处）

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | **免测**（仅改 `Source/tools/*.ps1` 时跑 `Toolchain` 静态校验） |
| **纯注释 / 排版 / 文案微调** | 随当前批次顺带增量编译过编即可 | **免跑 CTest、免跑实窗** |
| **批次内局部修复（单算法/单业务模块库）** | 攒齐关联修改再编；仅编对应模块目标 `--target <test> Compare` | 只跑对应 T1/T2 `ctest -R "<模块>"`（自带真实 QSS 与沙箱）；**未改布局/渲染免跑实窗** |
| **L1 批次提交门禁（单业务模块 `bfc_ui_<mod>`）** | 复用 `_build` 增量 Release 构建 | 跑本模块 T1+T2 CTest + 对应 `_real_samples/` 目录尽量全场景样本验证（严禁自造数）；涉及界面布局/渲染改动时基于真实样本跑该页 100%/150% 实窗（`stderr=empty`） |
| **L1 批次提交门禁（底座 `bfc_ui_kit` / `bfc_shell` / `CMakeLists.txt`）** | 复用 `_build` 增量 Release 构建 | 跑全量 CTest（含 A5/A6 架构守卫 + T1/T2/T3）+ 受影响模块 `_real_samples/` 尽量全场景样本与 100%/150% 实窗（严禁自造数） |
| **L2 里程碑发布（阶段收官执行一次）** | 清理 `_build` / `_install` 后全量清洁构建 | `Toolchain → Configure → Build → 全量 CTest → QmlLint → Install → 依赖审计 → _real_samples/ 全库尽量全场景与 100%/150% 全量实窗（严禁自造数）` → `package_release.ps1`（零 ZIP）→ clean-PATH CLI/GUI 实窗 → 更新 `LATEST.txt`、两份 README 与 Git Tag 并清理构建目录 → **合并分支回 `main`、清理旧分支并推送 `main` + Tag 至双远端** |

### 4.1 研发提效、工具复用与防重复工作纪律
- **先单目标快验，收尾仅跑 1 次 `gate.ps1 -Mode Full`**：严禁一改完代码就直跑全量门禁；开发期统一经自动加载 `vcvars64` + `VSLANG=1033` 的构建脚本执行增量 `--target` 编译与 `ctest -R`/`-L`（待加标签后）快验，全绿后再跑 1 次完整 `gate.ps1` 与 `RevertCheck`。
- **脚本单一真源、拒绝每批重造轮子**：环境探测（`vswhere`/`vcvars64`/`VSLANG=1033`/Qt 自动定位）、样式/迁移盘点扫描（如 `scan_ui_styles.py`）、动态 `PerMonitorV2` 实窗截屏（参数化 `capture_ui.ps1`）统一沉淀至 `Source/tools/` 复用，严禁在临时目录反复重写或硬编码本机 Qt 路径；**新增依赖的 Qt 插件（如 SVG 图标依赖的 `qsvg.dll` / `qsvgicon.dll`）必须同步加入 `audit_install.ps1` 校验**。
- **测试断言语义化与资源去重**：UI 测试一律断言语义 Token（`apptheme::tokens(dark).*`），**严禁把旧色值/字面量 hex 写死进测试**造成主题演进时的无谓返工；多测试共用的 `.qrc` 与 link/include 集合应提取公共目标/CMake helper 避免重复编译。
- **小步提交 + 状态同步 + 门禁维护清单**：验收通过的子批次及时提交并同步更新 `ITERATION_PLAN.md` 状态，防止未提交 diff 堆积拖慢回滚与重复排查；以下**需维护者授权**的受保护文件/基础设施升级项集中跟踪、一次落地：`gate.ps1` 补 `build`/`ctest` `errorTail`、启用 `ctest -j` 并发、修复 `RevertCheck`（`CTest` 补 `offscreen`/`PATH`、还原刷新 mtime、还原后重编复测、兼容逗号分隔 `-RevertFiles`）、泛化 `Test-Honesty`；`ci.yml` 去重复 `qmllint`/`ctest`、移除未使用的 `qtshadertools`；`legacy_guards.cmake` 补 `setStyleSheet`/`Qt::BDiagPattern` 递减棘轮并收敛重复 `GLOB_RECURSE`；统一构建目录（消除 `gate-check`/`v3-msvc2022-release`/`ci-release` 三套孤立目录）、拆分耗时巨石 `test_comparewindow_ui`、评估公共 Qt PCH 与 `sccache`。

---

## 5. 交付完成定义（防“打勾式交付”硬门禁）

> 适用：新增/替换底座、契约、统一接口，迁移旧写法，或任何声称“统一 / 落地 / 清零 / 全部”的批次。**“新接口的测试变绿”只能证明新代码能跑，不能证明旧路径已经消失。**

### 5.1 开工前先盘点，禁止边做边缩范围
- 动手前先用可复现的检索命令列出**全部**旧调用点，写入 `Source/cmake/inventory/<批次>.json`（每条必须标明 `id`、`file`、`status`，`converted` 必须填 `old` 与目标新接口 `new`，`deferred` 必须填 `delete_in` 删除批次与 `reason`），并在 `ITERATION_PLAN.md` 登记总数。
- 范围只能按盘点清单拆成子批次推进，不得因“改动面大 / 旧页面本来能跑 / 怕返工”而私下跳过；删代码冲数未映射到新接口调用者一律判失败。

### 5.2 完成必须同时具备四项实证，缺一项即“未完成”
1. **机器产出报告（`gate_report.json` 唯真）**：运行 `pwsh -NoProfile -File Source/tools/gate.ps1`，所有计数、守卫状态与 CTest 摘要**只认 `gate_report.json` 原始输出**，严禁手打数字或抄用外部报告数字。
2. **配置期语义守卫与自检夹具**：[Source/cmake/legacy_guards.cmake](Source/cmake/legacy_guards.cmake) 对所有旧写法按**类型名/语义**登记棘轮（超额报错、低于额度也报错强制下调）、对 `QUOTA > 0` 强制要求 `DELETE_IN` 删除批次、对所有守卫正则运行 `Source/cmake/guard_selftest/*.txt` 自检（命中不了夹具直接 `FATAL_ERROR`）、对核心层执行递归 `GLOB_RECURSE` 隔离，并对全仓生产资产行数上限、类聚合规模与测试断言数下限（`QSKIP == 0`）执行棘轮锁定；CI 完整性校验须同步覆盖 `guard_selftest/*` 夹具全集。
3. **回滚必须变红（Revert-Must-Fail）**：每项修复与每条新守卫必须通过 `gate.ps1 -Mode RevertCheck`（或手工回滚对照）证明“将修复回滚后门禁/测试必定失败，恢复后重新通过”；回滚不变红视为测试/守卫空转，直接打回。
4. **真实主入口集成测试**：测试必须经由生产入口（`CompareWindow` / `main` / CLI 进程）驱动，例如由 `CompareWindow` 真实保存 `.bfcsession` 再加载并逐字段比对；**只直接调用新接口的契约单测不算数**。

### 5.3 状态诚实、所有权隔离与禁止事项
- **门禁文件所有权隔离**：`Source/cmake/legacy_guards.cmake`、`Source/cmake/guard_selftest/*`、`Source/tools/gate.ps1` 与 `.github/workflows/ci.yml` 由仓库维护者/独立审查方拥有并在 CI 中进行 SHA-256 完整性校验；**实施者只允许运行门禁，未经用户明确授权严禁修改上述文件或调整任何 `QUOTA`**。
- 计数 > 0 时，计划、提交信息和汇报中**禁止使用**“完成 / 落地 / 统一 / 清零 / 全部”，只能写“部分迁移 x/N，剩余见 `Source/cmake/inventory/` 清单及 `delete_in` 批次”。
- 禁止为了变绿而削弱门禁：调高额度、放宽守卫正则或换 cast 语法绕过、`QSKIP` / 注释 / 删除断言、改测试期望去迁就实现。
- 禁止“新旧并存、兼容保留”的半迁移：旧路径在同一批次删除；确需保留的，必须同时登记在 `legacy_guards.cmake` 额度表（带 `DELETE_IN` 批次）与 `Source/cmake/inventory/*.json` 中。
- 同一份数据只允许一个序列化来源（如会话 JSON 只由页面 `IWorkflowPage` 产出），发现两处实现时必须合并，不得只修其中一份。

### 5.4 汇报格式（只认 `gate_report.json` 与原始输出，禁止转述）
批次结束的汇报必须原样附上：① `gate.ps1` 产出的 `gate_report.json` 核心字段（守卫自检、棘轮/下限/行数读数、Inventory 与 Honesty 状态、CTest 摘要及新增主入口测试名）；② 回滚变红验证原始输出；③ `_real_samples/` 真实样本测试与 100%/150% 物理桌面 DPI 实窗的覆盖清单与覆盖率（`已测/总数`，严禁自造数）；④ 未执行项明确写“未执行 + 原因”。任何一项缺失或手填未经脚本实测的数字，视为该批次未交付。

---

## 6. 全局工程底线与跨领域治理准则（全生命周期视角）

> 与 §§1–5 互补：覆盖版本真源、安全边界、可观测性、文案/国际化、无障碍/跨屏恢复与规则自身诚实度，避免只盯局部脚本或单点 Bug。

1. **全仓版本单一真源**：`CMakeLists.txt`、`Source/src/appversion.h`、`Source/VERSION.txt`、`Source/shell_ext/AppxManifest.xml` 与安装包脚本必须在配置期/发版前自动校验一致（**现状实证：`AppxManifest.xml` 仍滞留在 `6.8.0.0`，未纳入校验，须在后续发版前修复并补守卫**）。
2. **安全、输入边界与供应链底线**：
   - 所有外部进程调用（`QProcess`）必须使用 `setProgram` + `setArguments` 参数数组、严禁拼 shell 字符串命令注入，并设超时与无弹窗选项；
   - 所有归档解压/写入必须防路径穿越（拒绝 `..`/绝对路径/越界符号链接，已有基础需持续配畸形样本）；
   - 所有 HTML/富文本报告导出必须转义不可信内容（文件名/路径/正文），配置包（`.bfcconfig`）与会话文件导入必须校验体积上限与字段白名单；
   - 发版链代码签名（Authenticode / `signtool`）与依赖漏洞/SBOM 自动审计**当前未接入**，正式公开发布前须如实标注或补齐。
3. **可观测性三位一体（日志 + 崩溃 + 诊断）**：已接入原生 `MiniDump`（`crashdump.cpp`），但**当前缺少 `.dmp` 保留上限清理**及**本地滚动日志（`qInstallMessageHandler` / `QLoggingCategory`）**；后续补齐时严禁记录文件内容或敏感路径，并统一汇总入 `diagnosticreport.cpp` 供用户一键导出排障。
4. **文案收口、无障碍与多屏/休眠健壮性**：
   - 禁止在各 `.cpp` 文件继续复制粘贴私有的 `zh(const char*)` / `text(const char*)` 辅助函数，新增/重构模块应统一公共 helper 或预留 `tr()` 国际化路径；
   - 交互控件须保证键盘可达（Tab 序、`Esc` 关闭、`Enter` 确认、可见焦点环）与基础 `accessibleName`；
   - 跨显示器热插拔/缩放变化（如 100% ↔ 150%）及系统休眠唤醒、网络盘/移动盘断开后须平滑降级，不得崩溃或卡死主线程；
   - `Source/ui/` 内不得在热路径或批量循环中同步调用 `QFileInfo`/`QDir`/`QFile`，重 I/O 一律下沉至 `bfc_execution` / `AsyncTaskHost`。
5. **配置并发与向后兼容**：多窗口/多进程共享 `QSettings` 注册表与最近会话，写入须窄范围、低频、可合并，且调整配置/会话结构时必须携带 schema 版本或平滑迁移逻辑，严禁破坏既有用户配置与旧版 `.bfcsession`/`.bfcworkspace`。
6. **规则自身的单一真源与状态诚实**：每条工程规范必须明确区分**已由机器守卫/CI 强制保障**与**尚未接入/待授权规划项**，严禁把未落地的工具或愿望写成“当前已覆盖”；发现规范与代码/脚本脱节时，当场修正或登记待办，避免后续会话反复误判与空耗 token。
7. **架构师“工具前置”分级决策准则（先交机器，人/AI 兜底）**：每当新增约束、重构迁移、排查反复出现的缺陷或沉淀规则时，必须**按以下优先级自上而下选最便宜、最可靠的自动化层承载**，禁止跳过上层直接靠文字叮嘱或反复人工 grep：
   - **① 类型系统与语言特性**：强类型 `enum class`/结构体、`RAII`、`[[nodiscard]]`、`static_assert`、迁移旧接口先标 `[[deprecated("...")]]` 由编译器直接吐出全部调用点；
   - **② 编译器与链接器**：`/W4 /we...` 告警转错、Qt 编译期防护宏（`QT_DISABLE_DEPRECATED_BEFORE` / `QT_NO_CAST_FROM_ASCII` / `QT_NO_KEYWORDS`）、`PRIVATE`/`PUBLIC` 物理隔离、PCH/`sccache`；
   - **③ 单一真源生成与复用**：用 `configure_file` 从一份模板派生版本/清单文件（如 `app_version.rc.in`、`AppxManifest.xml.in`），用 CMake helper 与 `_common.ps1` 消除重复配置与脚本；
   - **④ 静态分析与动态检测**：`clang-tidy` / `clazy` / MSVC `/analyze` / `qmllint` / T1 核心 ASan（未接入项须如实标明并按优先级引入）；
   - **⑤ 并发测试、守卫与机器报告**：CTest 分层 `LABELS` + `-j` 并发、语义化断言、失败直出 `errorTail`、配置期语义棘轮与 `RevertCheck`、参数化扫描/截屏脚本；
   - **⑥ 文档规范与人工/AI 审查（最后兜底）**：仅承载工具难以表达的架构取舍、交互体验与视觉美学；**凡同一类人工审查或 grep 重复出现 ≥ 2 次，必须评估上移至 ①–⑤ 层**。
