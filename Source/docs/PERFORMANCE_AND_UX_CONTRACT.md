# Compare 对比大师 — 性能架构、资源边界与交互体验契约（V2 · 单一真源）

> **定位**：与 [DESIGN_SYSTEM.md](../ui/DESIGN_SYSTEM.md)（视觉规范）及 [CODE_MAP.md](CODE_MAP.md)（源码索引）平级的按需架构手册，为 **`v7.10.0` 及全部后续迭代**确立永久性能、低开销、BC5 零配置边界与高频交互红线。
>
> **章节速览（按需切片读省 Token）**：§1 黄金三角北极星 · §2 五大共享底座与防旁路契约（A 配置/QSS · B 异步/缓冲 I/O · C 虚拟化/渲染 · D 12 页交互与零旁路 · E 原生融入）· §3 23 条机审反模式 · §4 自动化验收预算表 · §5 BC5 自动/用户边界、全仓人话、离线帮助与四大统一中枢契约。
>
> **自动化机审入口**：
> - 静态热路径与交互反模式扫描（`<0.5s`，极简摘要输出）：`python Source/tools/audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json`
> - 帧耗时 / 内存 / 交互契约实测门禁（`v7.10.0` 批次 5 落地）：`pwsh -NoProfile -File Source/tools/run_perf_budgets.ps1`

---

## 1. 黄金三角北极星原则（永久最高约束）

一切核心组件、新工作流与迭代改动必须同时满足以下三项，**严禁以暴涨内存换速度，也严禁为省代码把重活塞进 UI 线程**：

1. **高性能（高吞吐、零重复计算）**：
   - 重活（文件解码/文档提取、全量 `O(N log N)` 排序、目录汇总、表名/格式探测、CRC32 重命名检测、会话 JSON 扫描、文件外部变更检测）一律在后台线程完成，UI 线程只做 `O(1)` 指针/索引交换；
   - 结果通过 move-only 交付（严禁跨线程/交接时双份深拷贝大数组），单次加载最多 `1` 遍文档灌入与 `1` 遍排序。
2. **极流畅（`O(visible)` 恒定高帧率、零 UI 阻塞、零廉价闪烁）**：
   - 任意滚动、平移、缩放、选行、打字热路径复杂度必须严格绑定 **当前可见区域 `O(visible)`**，与文件总大小（`1 KB` 或 `100 GB`）和差异密度（`1` 处或 `100%` 全红）无关；
   - 目标单帧绘制 `< 2–4 ms`（轻松跑满 `120–240 Hz`），常规交互响应 `< 16 ms`，重比/切规则零闪白、不丢滚动位置与选区；
   - **延迟忙碌指示器（150ms 防闪烁）与首帧优先**：`< 150 ms` 的异步操作不弹加载遮罩/旋转图标，`150–300 ms` 仅显示轻量无遮挡进度，`> 300 ms` 展示明确阶段文案与可取消入口；冷启动窗口 `show()` 前严禁非首屏探测（外部工具/Git/Shell 状态/历史全量扫描一律延后至首帧之后）。
3. **低内存与低系统开销（有界缓存、DPR 锐利、确定回收、零空转 CPU）**：
   - **全部缓存必须显式有界且绑定 DPR**：概览条离屏缓存 `~50 KB`/条、二进制滑窗页缓存 `≤ 256 KB`/侧、图像只缓存视口可见缩放切片（绝不整张 4K×800% 进内存）、文本撤销快照按总字节封顶 `≤ 64 MiB`、`QPixmapCache` 显式设限 `48 MiB`；所有离屏 `QPixmap` 缓存必须将 `devicePixelRatioF()` 纳入缓存键并按物理像素渲染（`setDevicePixelRatio(dpr)`），跨 100%/150%/200% 多屏拖动自动失效重建、永不发糊；
   - **按需懒构建与关标签确定回收**：隐藏标签页/隐藏汇总视图不提前构建或重绘；关闭标签页或切换文件后必须确定释放大文档、解码图像、索引数组与文件句柄（禁止全局静态容器残留引用）；
   - **零多余系统调用与零空转**：空闲状态 `0% CPU`（无后台轮询定时器）、滚动期间 `0` 次 `CreateFileW/CloseHandle`、运行期高频读配置 `0` 次 `QSettings::open()`、全局仅挂 `1` 层缓存 QSS。

---

## 2. 五大永久共享底座设计（一次建设，全仓继承）

### 底座 A：`CachedPreferences` + 细粒度 `PreferencesBus` + 全局单层缓存 QSS
- **内存配置镜像**：`settingsstore` 维护进程内缓存镜像，所有高频读（主题/字体/快捷键/格式规则/会话默认状态）走 `O(1)` 内存读取，运行期热路径 `0` 次注册表/INI 打开；写入支持批量事务或 `300 ms` 合并 `sync()`（消灭保存设置 48 次连续 `sync()` 与恢复工作区 40 次 `sync()`）。
- **细粒度变更域**：`PreferencesBus` 拆分 `ThemeChanged` / `FontChanged` / `ShortcutChanged` / `FormatChanged`，告别单一核弹级全窗口重刷；隐藏工作流页收到变更仅标脏，切到前台时再刷新。
- **单层缓存 QSS**：`apptheme::buildStyleSheet(dark)` 按明暗缓存结果，全局**仅在 `qApp` 挂载一层 QSS**；严禁在 `CompareWindow` 或任意子页重复挂第二层 `setStyleSheet`。
- **全局事件过滤器前置早退**：`CompareWindow::eventFilter` 第一行必须先校验 `event->type()`，非目标拖拽事件 `O(1)` 立即返回 `false`。

### 底座 B：`AsyncTaskHost 2.0` + 后台呈现预处理 + 分页缓冲 I/O
- **泛型 33ms 节流进度**：扩展 `AsyncTaskHost` 统一支持任意载荷的结构化 33ms 节流回报，彻底消灭各 runner 绕过底座手写 `QMetaObject::invokeMethod`（消除同步 5 万文件 10 万+ 回调风暴及跨线程 `QPointer` 竞态）。
- **代际取消与非阻塞脱钩**：关标签/切文件通过代际取消令牌立刻脱钩，不强制卡死 UI 线程 `QThread::wait()`；支持 move-only `TaskResult<T>` 交付。
- **后台探针与缓冲 I/O**：表名探测（XLSX/ODS/SQLite/HTML）、`.bfcsession` 列表加载、`ExternalChangeBanner` 文件时间戳检查、文件夹同步预览/CRC32/`preparePlan`、归档写盘、Git 配置子进程全部异步化；`qhexedit2/Chunks` 升级长驻只读句柄 + `256 KiB` 滑窗页缓存 + 块级 `BlockCommand`。

### 底座 C：`O(visible)` 高帧率渲染与全虚拟化原语库（`bfc_ui_kit`）
- **`CachedOverviewLane` 统一离屏缓存**：供 `DiffOverviewWidget`、`RowDifferenceOverview`、`TableOverviewBar`、`TextMinimapWidget` 共享；静态差异轨道按像素行聚合渲染到 `QPixmap`（缓存键包含数据版本、逻辑尺寸、主题与 `devicePixelRatioF()`，仅变更时按物理像素重绘），滚动时只需 `drawPixmap` + 画 1 个视口框（`< 0.2 ms`）。
- **`SmoothScrollAnimator` 防打架协议**：监听 `QScrollBar::sliderPressed`、`actionTriggered` 与外部跳转即时停动画；双栏联动时停掉对侧动画避免互搏。
- **全虚拟化大视图与固定行高**：100+ 行的数据视图强制使用 `QAbstractItemModel` + `QTableView`/`QTreeView`（`PairedResultView` 锁定 `verticalHeader()->setSectionResizeMode(QHeaderView::Fixed)`），严禁 `QTableWidget`/`QTreeWidget` 与每差异块 `new QToolButton`；统一提供 `150 ms` 过滤防抖与预计算排序键工具。

### 底座 D：`WorkflowUxContract`（全 12 页统一交互、安全与心流契约）
- **统一路径规范化与右键能力**：`workflowux::normalizePathInput()` 统一剥离首尾空白与成对双引号（支持 Windows 资源管理器 `Ctrl+Shift+C` 复制路径），全 12 页路径栏统一提供「复制路径 / 在资源管理器中显示」；长路径显示统一中间省略（保盘符与文件名，悬停显示完整路径）。
- **无闪白原位重比（Viewport Anchor）**：按 F5 / 切规则 / 编辑保存触发重比时，**不清空旧画面、不闪出 `EmptyStateOverlay`**，超过 `150 ms` 再展示轻进度；结果返回后按锚点（最近行号/偏移/路径/区域索引）原位恢复滚动与选区，保留用户的视图过滤开关（如二进制“仅显示差异”）。
- **单一 `Esc` 责任链、局部快捷键与焦点永不悬空**：页面内快捷操作一律强制 `Qt::WidgetWithChildrenShortcut`（杜绝分屏串栏）；每页仅注册 1 条统一 `Esc` 责任链：`浮层/弹窗 → 查找栏（关闭后焦点回编辑器）→ 手工对齐态 → 取消运行中任务`，零歧义冲突；打开对比页、切换标签、关闭弹窗/查找栏及 `F7`/`F8` 跳差异后，焦点必须落回主对比视口，无需用户重新点击。
- **反模态打断与三级反馈分层**：
  1. **常规完成/状态反馈**（复制路径/差异块、保存/导出完成、差异绕回“已从头/尾继续”）→ 仅用非阻塞 `ToastWidget`（约 `1.8s`）或状态栏高亮，**严禁弹 `QMessageBox`**；
  2. **可恢复上下文状态**（外部文件变更、大文件截断预览、只读/被占用文件、二进制检测）→ 使用页内顶部信息条（如 `ExternalChangeBanner`），不打断用户当前阅读；
  3. **仅破坏性/不可逆操作**（覆盖、永久删除、批量同步、关闭未保存页）→ 使用模态确认弹窗，且**默认焦点必须在「取消」**并展示量化影响摘要（文件数、覆盖/删除数、总字节数）。
- **脏态守护与可行动报错**：
  - 任意可编辑页有未保存改动时，标签统一展示未保存标记（`•`）；关闭标签/窗口、拖入覆盖、左右互换或重比前统一走「保存 / 放弃 / 取消」三选一守护，绝不静默丢编辑；
  - 权限不足、文件占用、编码异常、损坏文件等错误严禁仅抛技术错误码，必须按 **「发生了什么 + 原因 + 下一步操作按钮（如重试/另存为）」** 用自然中文呈现。
- **输入设备、键盘流、剪贴板与智能记忆**：
  - **高精触控板与滚轮统一**：所有自绘视图与滚动/缩放控制器必须同时支持高精度触控板 `pixelDelta()`、鼠标 `angleDelta()`、横滚（`angleDelta().x()` 与 `Shift + 滚轮`）以及统一缩放手势（`Ctrl + 滚轮` 缩放、`Ctrl + 0` 复位）；
  - **中文输入法（IME）安全**：组合态（`QInputMethodEvent` / 拼音未上屏）期间，严禁被单键快捷键打断或触发提前过滤/重比；
  - **文件对话框智能目录记忆**：全仓所有 `QFileDialog` 必须按「当前路径父目录 → 对侧路径父目录 → 本工作流上次使用目录」打开，严禁落到无意义的程序目录或系统目录；
  - **Excel 友好复制与全页拖放**：表格与文件夹页 `Ctrl+C` 复制选区输出标准制表符分隔（TSV）文本（直接粘贴进 Excel/编辑器即对齐）；全 12 页支持左右/基准区精确拖放高亮；
  - **布局与状态持久化**：统一防抖持久化各页 `QSplitter` 比例（`workflowux::persistSplitter()`）与用户拖拽的表头列宽（`workflowux::persistHeaderWidths()`）；`ExternalChangeBanner` 覆盖单侧保存刷新与三方合并基准路径。
- **架构落地防旁路与全 11 页统一硬契约（Pit of Success，拒绝“纸面架构”）**：
  - **四层强制落地机制**：
    1. *默认即正确*：通过 `CompareShell` 统一托管 `CompareShellHeader`（`#sessionPathBar`）、`ShellStatus`、`EmptyStateOverlay`、`ToastWidget` 与单一 `Esc` 责任链，消除制造分叉的可选布尔开关，使“走底座”比“手写平行控件”代码更短；
    2. *零死工具与零坏先例*：新增 `bfc_ui_kit` / `bfc_execution` 公共辅助函数必须在同一批次接入全部目标工作流（严禁 `0` 生产调用点的“死工具”）；发现绕过底座的旧代码（如单页手写 `pathFrame`、覆写进度条高度、旧式可折叠 `rulesWidget_`）必须当场清理，杜绝后续 AI/开发者照抄坏先例；
    3. *静态机审零容忍*：凡可机械识别的旁路写法（裸 `QPrinter`/`QPrintPreviewDialog`/`QColorDialog`、绕过标准壳层组件、死 kit 辅助函数、新测试硬编码固定 `QTest::qWait`）一律沉入 `audit_perf_hotpaths.py` 并同步 `--self-test` 与 `PERF_UX_LEDGER.json`；
    4. *全工作流运行时契约矩阵*：自动化契约测试必须通过 `workflowfactory` 遍历全部已注册工作流（自动覆盖未来新增的第 12+ 个工作流），运行时验证统一口径。
  - **全 11 工作流统一硬口径**（禁止任何单页例外）：
    - *进度条*：统一 `ShellStatus` 右下角、`14px` 高度；`ShellStatus` 内置 `setRange(0, 0)` 不定态自动显隐与防闪烁，禁止业务页覆盖高度或另造居中进度条；
    - *取消按钮*：统一置顶主工具栏，禁止挪入底部状态栏；
    - *路径栏*：统一使用 `CompareShellHeader`（`#sessionPathBar`），禁止单页自建 `pathFrame`；
    - *必备底座能力*：全 11 页按适用性统一接入 `EmptyStateOverlay`、`SegmentedGroup`、`installStandardShortcuts()`、`installLinkedFontZoom()`、`Ctrl+F`（+ `Esc` 焦点回主视口）、`persistHeaderWidths()`/`persistSplitter()`、主视图右键菜单、`SessionRulesDialog` 与非阻塞 `ToastWidget`。

### 底座 E：系统原生融入、文件系统边界与零丢失保障（全项目通用底线）
- **Windows 原生清单（Manifest）**：主程序 `Compare.exe` 必须内嵌标准 Windows 应用清单，显式声明 **`longPathAware = true`**（全进程原生突破 260 字符 `MAX_PATH` 限制）与 **`dpiAwareness = PerMonitorV2`**；多屏窗口恢复时必须校验并钳制到当前可用屏幕工作区（拔掉外接显示器绝不跑出屏外）。
- **单实例标签复用**：从 Windows 资源管理器右键或外部命令再次发起对比时，默认支持复用已有 `Compare` 主窗口新建标签页（可配置单/多实例），避免每次右键都冷启动新进程抢内存。
- **文件系统极端边界安全**：
  - **被占用/只读文件共享只读打开**：所有只读对比与预览打开文件必须允许并发读写共享（Windows `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE`），确保对比正在写入的日志、Excel 打开中的表格或运行中的 `.exe/.dll` 不报“拒绝访问”；只读文件允许浏览并在页内提示，绝不静默失败或编辑崩溃；
  - **回收站优先**：文件夹删除/同步清理默认移入系统回收站（`moveToTrash`），永久物理删除必须由用户显式勾选并二次量化确认；
  - **符号链接/联接点防环**：目录递归与归档解压必须识别 Reparse Point / Symlink 循环与路径穿越，绝不死循环或越界写入。
- **意外崩溃自动恢复与零遥测本地诊断**：
  - **轻量会话防丢快照**：标签路径与工作区变更按防抖写入轻量恢复快照，进程异常退出或系统重启后可一键恢复未关闭的对比标签；
  - **纯本地零遥测诊断**：坚持 100% 纯本地运行、零联网遥测；配合 `crashdump` 与分级本地诊断日志（严禁未经授权记录用户文件正文），便于排障而不泄露隐私；
  - **CLI 严格无头静默**：命令行与脚本模式（`--cli` / `--*-compare` / 批处理）严禁弹出任何 GUI 窗口或 `QMessageBox`，严格返回确定退出码（`0` 相同 / `1` 有差异 / `2` 错误）并输出 UTF-8 文本或结构化报告。

---

## 3. 违禁反模式黑名单（全部由 `audit_perf_hotpaths.py` 自动机审）

| 规则 ID | 严禁写法 | 正确做法 |
| --- | --- | --- |
| `UI_DOUBLE_STYLESHEET` | 在 `CompareWindow` 等壳层窗口再次调用 `setStyleSheet(...)` | 全局仅由 `apptheme.cpp` 在 `qApp` 挂载单层缓存 QSS |
| `QAPP_FILTER_LATE_TYPE_CHECK` | 全局 `qApp` `eventFilter` 在判断 `event->type()` 前遍历父链或 `dynamic_cast` | 第一行先按 `event->type()` 白名单早退 |
| `UI_TO_PLAIN_TEXT_ISEMPTY` | `toPlainText().isEmpty()`（每调用深拷贝整个文档） | 改用 `document()->isEmpty()` 或 `blockCount() <= 1 && firstBlock().length() <= 1` |
| `UI_LARGE_VIEW_NON_VIRTUAL` | 大数据工作流主视图使用 `QTableWidget` / `QTreeWidget` | 改用 `QTableView` / `QTreeView` + 虚拟化 `QAbstractItemModel` |
| `UI_DATA_HOT_ALLOC_OR_IO` | `Model::data()` / `paintEvent()` 中调用 `QRegularExpression`、`QSettings`、`QFileInfo(`、`QFile`、`toCaseFolded(`、`formatTimestampMs(` | 预处理/缓存字段到行模型，热路径零分配零 I/O |
| `CHUNKS_PER_CALL_OPEN_CLOSE` | `qhexedit2/Chunks::data()` 每次读都 `_ioDevice->open()`/`close()` | 维护长驻只读句柄 + `256 KiB` 滑窗页缓存 |
| `HEX_PER_BYTE_UNDO_CMD` | `qhexedit2/UndoStack` 块操作循环逐字节 `new CharCommand` | 实现块级 `BlockCommand`（单对象覆盖整段） |
| `IMAGE_UNCACHED_CHECKERBOARD_LOOP` | 图像棋盘格用双重循环按 8×8 逐格 `fillRect` | 使用缓存的 `16×16` 瓦片 `QBrush` 一次 `fillRect` |
| `OVERVIEW_UNCACHED_PAINT_LOOP` | 概览条/小地图 `paintEvent()` 无 `QPixmap` 缓存全量遍历差异数组 | 经由 `CachedOverviewLane` 离屏缓存，滚动仅 `drawPixmap` + 视口框 |
| `TEXT_DUPLICATE_ESC_SHORTCUT` | 同一工作流页面树注册多个活跃 `Qt::Key_Escape` `QShortcut` | 收敛为单一 `Esc` 责任链 |
| `WORKFLOW_WINDOW_SCOPE_SHORTCUT` | 工作流内 `F7`/`F8`/`Alt+Shift+R`/`Alt+Up` 漏设 `WidgetWithChildrenShortcut` | 全部显式绑定 `Qt::WidgetWithChildrenShortcut` |
| `SMOOTH_SCROLL_NO_SLIDER_CANCEL` | `SmoothScrollAnimator` 未监听 `QScrollBar::sliderPressed` | 监听 `sliderPressed` 与外部跳转立即停止动画 |
| `PAIRED_VIEW_UNFIXED_ROW_HEIGHT` | `PairedResultView` 未锁 `verticalHeader()->setSectionResizeMode(QHeaderView::Fixed)` | 显式锁定固定行高保证 `O(1)` 滚动 |
| `UNBOUNDED_TREE_EXPAND_ALL` | 结构化树/归档树无节点上限直接调用 `expandAll()` | 设节点上限（如 `≤ 2,000`）或仅展开差异祖先路径 |
| `SMOOTH_SCROLL_PER_ITEM_MISMATCH` | 挂载 `smoothscroll` 的 `QTableView`/`QTreeView`/`QListView` 使用 `ScrollPerItem`、漏设固定/统一行高或双栏漏配 `smoothscroll::linkPair()` | 统一 `ScrollPerPixel` + `QHeaderView::Fixed`/`setUniformRowHeights(true)` + 双栏 `linkPair()` |
| `UI_FORBIDDEN_ENGINE_KNOB` | 会话规则弹窗或全局设置暴露底层引擎参数（块 MB、排序内存、前瞻行数、单记录字节上限、外部排序临时缓存、差异条数上限） | 彻底从 UI 下线，全部由后台按硬件与文件规模自动最优适配 |
| `THEME_SWITCH_REENTRANT_OR_UNCACHED` | 切主题时无条件清缓存击穿 QSS、双重 `syncColorScheme` 触发 `colorSchemeChanged` 重入、或同步全篇 `rehighlight()` | 加内部防重入守卫、同明暗零重刷（`setStyleSheet == 0`）、切明暗抑制中间重绘并延迟可见区高亮刷新 |
| `UNESCAPED_RICH_TOOLTIP` | `QToolTip::showText()` 直接传入未转义的不可信文件名/单元格内容 | 统一 HTML 转义或按纯文本包装，防 Qt 自动识别 RichText 触发注入 |
| `UNBOUNDED_VIEW_RESIZE_TO_CONTENTS` | 大数据列表/树视图（`>100` 行）使用 `QHeaderView::ResizeToContents` 或 `resizeColumnsToContents()` | 改为固定/按字体度量保底的交互列宽（`Interactive`/`Fixed`） |
| `UI_RAW_QPRINTER_CONSTRUCTION` | 在 `Source/ui/` 或 `Source/tests/`（除 `Source/ui/kit/printbus.cpp` 外）直接构造裸 `QPrinter` | 统一经由 `printbus.cpp` 惰性/安全打印总线处理，防止 Windows 离线 Print Spooler 阻塞 80 秒 |
| `WORKFLOWUX_DEAD_API` | 在 `Source/ui/kit/workflowux*.h` 中保留无生产调用点的死辅助 API | 新底座原语须同批接入目标页，或彻底删除零调用死工具 |
| `UI_BYPASS_SHELL_HEADER_OR_PROGRESS` | 业务页绕过 `CompareShellHeader` 自建 `pathFrame`、或私改 `ShellStatus` 进度条高度/布局 | 全工作流统一使用 `CompareShellHeader` 与右下角 `14px` `ShellStatus` |
| `TEST_HARDCODED_QWAIT` | 测试代码中使用固定时间阻塞 `QTest::qWait` / `QThread::msleep` / `sleep_for` | 改用确定性 `QTest::qWaitFor(...)` 事件等待并校验返回值 |

---

## 4. 自动化性能与交互验收预算表（`test_perf_budgets` + `test_ux_contracts` + `audit_install.ps1`）

| 测试类别 | 场景 / 断言项 | 硬预算红线 |
| --- | --- | --- |
| **帧耗时（二进制）** | `4.7 MB` 全差异双栏单帧 `paintEvent` + 滚动期 `Chunks` 文件打开数 + `1 MB` 块复制 | `< 2.0 ms/帧`；`open == 0`；`< 10 ms` |
| **帧耗时（文本）** | `50,000` 行高差异滚动单帧 + `1–8 MB` 加载 `setPlainText` 次数 + 百万字节合并打字 | `< 3.0 ms/帧`；`setPlainText == 1`；`< 5 ms` |
| **帧耗时（图像）** | `4K` 图像 `800%` 缩放平移单帧 + F7/F8 切换差异框 | `< 4.0 ms/帧`；`< 5 ms` |
| **帧耗时（表格/目录/概览）** | `50k` 行表格滚动/选行、`50k` 行文件夹选行、`20k` 差异概览条单帧 | 表格 `< 3 ms` / 选行 `< 1 ms`；目录 `< 2 ms`；概览 `< 0.5 ms` |
| **主题切换预算** | 主页及多标签满载下切换「系统 / 浅色 / 深色」：同明暗切换与跨明暗切换的 `setStyleSheet` 次数与总耗时 | 同明暗 `setStyleSheet == 0` 且 `< 15 ms`；主页跨明暗 `setStyleSheet == 1` 且 `< 120 ms`；4 标签满载跨明暗 `setStyleSheet == 1` 且无二次重入/重排风暴 |
| **低内存与低系统开销** | `CompareWindow::styleSheet().isEmpty()`；1,000 次读配置 `QSettings` 打开次数；16 MB 二进制复制命令对象数；200 次文本编辑撤销字节；隐藏表格汇总模型行数；关闭大文件标签后缓存/句柄回落；离屏缓存 DPR 切换重建 | 空串；`open == 0`；`cmds == 1`；`≤ 64 MiB`；未提前分配；无残留句柄/大缓存；DPR 匹配 |
| **高频交互、弹出层与列宽契约** | `Text`/`TextMerge` 按 `Esc` 关查找栏且焦点回主视口；全 12 页粘贴引号路径；全页 F5 重比不闪空态且保位置/过滤态；`SmoothScroll` 遇 `sliderPressed` 即停；分屏快捷键零串栏；脏态守护与破坏性弹窗默认焦点「取消」；`<150ms` 不闪遮罩；**动态 `showPopup()` 全部规则弹窗 `QComboBox` 零截断零滚动箭头**；**`SegmentedGroup` 点击无双焦点框**；**文件夹 `大小`/`修改时间` 列宽零省略** | 100% 通过，0 `AmbiguousShortcut`，0 弹出层截断，0 列宽省略 |
| **商业级稳定性与兼容性** | 全工作流参数化成熟度契约矩阵（遍历 `workflowfactory`）；冻结的 `v8.x`/`v9.0`/`v9.1` `.bfcsession`/`.ini` 迁移回归；50 轮全 11 类标签开合内存与 Win32 GDI/USER/文件句柄泄漏压测；Inno Setup 静默安装 → 升级 → 卸载 E2E；发版同步归档 `.pdb` 符号包 | 100% 契约通过，历史配置零损坏，内存与句柄零持续攀升，安装卸载零残留 |
| **测试隔离与成品总安检** | 全部自动化与 DPI 实窗测试强制使用 `COMPARE_CONFIG_FILE`（禁废弃 `BFC_PORTABLE_CONFIG*`）；`audit_install.ps1` 自动验 `LICENSE`、`CompareShellExt.dll`、`AppxManifest` PNG、`GUARD_CF` 与零本机源码路径泄露；安全对抗（命令注入/ZIP 炸弹/Tooltip XSS）与外围入口（Git/VS Code/SVN/双进程 IPC）自动化闭环 | 0 宿主机注册表污染，0 漏包许可，0 路径泄露，100% 闭环通过 |

---

## 5. BC5 零配置默认体系与 `v7.11.0+` 演进架构契约（按需详规）

> 总原则：全面以 **Beyond Compare 5（BC5）** 为交互与默认配置基线，**只能做得更顺手、零门槛**。底层算法参数（线程数、块大小、缓冲区、缓存上限、lookahead 行数）全部按硬件与文件规模自动适配，绝不甩给普通用户；全局设置只留外观/字体/右键/格式/快捷键等人话项。

### 5.1 三层零配置交互闭环
1. **出厂默认即最优**：90% 常见任务装完直接拖文件/右键对比即可获得最舒服结果，无需先学设置；
2. **随手改习惯（BC5 同款应用范围）**：全部 `SessionRulesDialog` 底部统一提供下拉框：`仅用于当前视图（默认）` / `同时更新为新建此类会话的默认值`（底层单一真源直连 `sessiondefaults`）；
3. **跨层统一状态对象**：各工作流选项与 BC5 默认值收敛到独立 `*SessionState` / `*Options`（作为 UI、规则弹窗、持久化与 CLI 的单一真源），防止 `*ComparePage` 状态与视图混居超软水位。

### 5.2 各工作流 BC5 默认对照基准

| 工作流 | 默认开箱策略（唯一真源目标） |
| --- | --- |
| **文件夹比较** | 快速比对（大小 + 修改时间，容差 `2 s` 兼容 FAT32）；**`ignoreDstHour = true`**（忽略夏令时 1 小时偏差）；包含隐藏文件；勾选内容比对时默认经由统一内容管线 `FileContentPipeline` 按格式自动分派（源码词法 / 结构化归一化 / DOCX·PPTX·ODT·RTF·PDF 文本抽取 / 外部转换器），禁止把 Office/PDF 误退化成纯字节比对；慢盘接入 `onBatch` + 33ms 节流实现渐进式“边扫边看”；内联快速预览栏默认折叠（不侵占满屏目录树），工具栏一键展开并记忆用户习惯 |
| **文件夹同步** | **安全优先默认**：默认同步方向为「更新右侧（只增改、绝不默认删除目标文件）」；删除/清理默认优先走 Windows 回收站（`moveToTrash`），仅显式切镜像/永久删除并二次量化确认才硬删 |
| **文本比较 & 三方合并** | 忽略 CRLF/LF 差异（写盘 100% 保留原编码与换行符）；自动探测编码、区分大小写、自动行号与同步滚动、默认关闭自动换行（一键可开）；落实“重要差异 vs 次要差异”分层（纯空白/行尾/注释默认淡色标次要，工具栏一键屏蔽）；空白草稿粘贴即自动实时比对与语法嗅探，无真实文件改动关标签不啰嗦弹窗 |
| **表格比较** | 首行作列标题（`hasHeader = true`）、区分大小写；打开 `.csv/.tsv/.txt` 自动嗅探分隔符（`,` / `\t` / `;` / `|`）；表头一致列序变动时默认按表头对齐，首列唯一率高时智能主键对齐防止插行全表爆红 |
| **二进制比较** | 16 字节/行 + 显示 ASCII 列 + 恒定低内存流式（`Chunks` 长驻共享只读句柄 + `256 KiB` 页缓存 + `QGlyphRun` 批绘） |
| **图像比较** | 适应窗口缩放 + 同步平移缩放 + 精确默认容差（一键切轻容差）；放大后右下角浮出 Navigator 缩略图；`>16 MP` 预览降采样时顶部给出温和中文提示（明确原始像素统计仍精确） |
| **系统入口** | 单实例标签复用默认开；Inno Setup 安装向导首装提供默认勾选的「集成到 Windows 资源管理器右键菜单」任务 |

### 5.3 超大文本分页虚拟视图（突破 `64 MiB`）与冷启动可观测性契约
- **双轨零风险分流**：`≤ 64 MiB` 保留现有成熟实时编辑、增量 Diff、三方合并与原子写盘链路；`> 64 MiB` 自动无缝切入自研 **`QGlyphRun` 分页虚拟双栏文本画布**（基于 64 位偏移分页索引 + 固定行高 + 有界页缓存 + `PagedTextPatch` 逐块采纳与后台流式原子写盘，恒定低内存、`< 2.0 ms/帧` 120Hz 滚动）。
- **冷启动探针与预算**：提供极轻量 `--profile-startup` 探针记录启动至首帧可交互各阶段毫秒拆解；非首屏探测一律延后至首帧后空闲队列，并在 `test_perf_budgets` 建立冷启动首帧硬预算防退化。

### 5.4 BC5「后台自动 vs 用户可配」硬边界、全软件人话与离线帮助契约
- **100% 后台自动适配（严禁进入任何 UI）**：I/O 读取块大小、缓冲区、排序内存上限、外部排序临时目录、差异保留条数上限/提前停止、前瞻行数/偏移容忍度、单条记录字节上限、扫描线程数、缓存上限、超大文件/超大图分页切换阈值。
- **仅保留 BC5 同款业务配置项（全部出厂即最优 + 支持“仅当前视图 / 同时设为以后默认”）**：
  - *全局选项*：外观/主题/字体/差异配色、启动与标签/单实例、文件格式掩码与编码、快捷键、右键与 Git 集成；
  - *文件夹 / 同步*：比较标准（大小+时间 2s+忽略夏令时 / 内容 / 版本 / 属性）、过滤与处理方式、同步方向（默认更新右侧）与回收站优先；
  - *文本 / 三方合并*：可视化语法重要度勾选 + 忽略空白/大小写/行尾 + 可视化不重要文本列表 + 对齐方式 + 可视化「查找 → 替换」表（禁单行手写 `;` 正则与 `foo=>bar` 微语法）；
  - *表格 / 二进制 / 图像 / 专有视图*：表格分隔符/表头/列配置/行对齐；二进制每行字节数/预览编码/极简可选范围；图像容差/通道/忽略色；归档/PE/媒体/注册表仅留业务比对开关。
- **全软件 100% 人话与仿 BC5 离线 `F1` 帮助中心**：全仓所有用户可见文本（含安装器、右键扩展、菜单、全部 12 页、设置、规则弹窗、Toast 与 `Source/src/` 错误提示）彻底禁开发者黑话与晦涩缩写；`F1` 打开单实例非模态独立离线帮助窗口（可与主窗口并排操作、左目录+搜索、右自适应浅/深 HTML、按当前工作流上下文直达章节，并内嵌完整 GPLv3 与第三方开源声明）。
- **多语言零返工架构边界（i18n-Ready）**：严禁拿中文展示文案做逻辑判等或作为持久化键存盘（逻辑用 `enum class`，存储用稳定英文/空键）；用户可见文案收口单一 `QCoreApplication::translate` 薄转发入口并用 `.arg()` 整句占位（杜绝 `+` 碎片拼接），安装器/主程序/右键扩展共用单一语言配置键，确保未来扩展多语言时仅需补 `.ts/.qm` 即可一次性切换。

### 5.5 跨工作流四大统一中枢、四层规则解析链与 BC5 固定分母账本契约（`v9.5.0+` 永久生效）
- **跨工作流四大统一中枢零旁路禁令**：
  1. **文件格式与语法规则中枢（`FileFormatRegistry`）**：掩码路由、自定义语法元素（正则/块/行）、默认重要度、默认编码/Tab/换行/表格分隔符与外部转换器统一收口单一真源，严禁各工作流维护平行格式/转换配置；
  2. **统一差异报告导出中心（`ReportExportDialog`）**：统一范围、布局、格式（含纯文本与剪贴板输出）与保存/打开反馈，各工作流仅实现薄数据回调，严禁单页手写平行导出弹窗或重复保存胶水；
  3. **统一过滤与忽略方案（`FilterPresetStore`）**：文件夹比较、三方文件夹合并、文件夹同步、归档比较与 `@script.txt` 共用同一份命名过滤预设真源，严禁仅在单页硬编码私用预设；
  4. **统一外部工具（Open With）与文件对话框入口**：自定义外部编辑器（支持 `%f`/`%l` 占位符与扩展名绑定，走无 Shell 注入参数数组）全 11 页右键共享；全仓文件打开/保存对话框统一经 `workflowux` 公共入口调用（自动继承目录记忆与格式过滤器），并在收口后将裸 `QFileDialog` 旁路沉入 `audit_perf_hotpaths.py` 永久机审。
- **四层规则解析链与透明展示契约**：全软件统一按 **`全局默认 → 会话分组继承 → 命中文件格式 → 当前标签覆盖`** 四层优先级裁决生效规则；状态栏或规则弹窗顶部必须显式呈现当前命中的文件格式与覆盖来源（支持一键直达编辑），杜绝“改了规则不知为何未生效”的黑盒体验。
- **管理器防“企业后台化”克制铁律**：任何新增中枢管理器默认零侵入主对比区（严守主区占比 `≥ 72%` 与 `OptionalPanel` 默认收起，90% 用户不点开管理器也能零配置直用）；管理器内每一条自定义规则（正则、过滤表达式、外部工具命令）必须提供**就地试跑预览**，且强制纳入 `.bfcconfig` 一键导入导出。
- **BC5 固定分母账本与理性取舍纪律**：纯本地对标进度与迭代消项唯一以 [BC5_PARITY_MATRIX.md](BC5_PARITY_MATRIX.md) 为真源——每完成 1 项当批把 `[ ]`/`[-]` 翻为 `[x]`（标版本号）并同步汇总计数，**禁用模糊百分比评估**；明确拒绝盲目跟进高危低收益历史包袱（如直改本机实时注册表、改写音频封装标签、兼容私有 `.bcss` 快照、无界跨卷覆盖回滚）。
