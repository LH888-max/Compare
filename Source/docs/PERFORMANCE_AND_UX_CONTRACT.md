# Compare 对比大师 — 性能架构、资源边界与交互体验契约（V1 · 单一真源）

> **定位**：与 [DESIGN_SYSTEM.md](../ui/DESIGN_SYSTEM.md)（视觉规范）及 [CODE_MAP.md](CODE_MAP.md)（源码索引）平级的按需架构手册，为 **`v7.10.0` 及全部后续迭代**确立永久性能、低开销与高频交互红线。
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
- **细粒度变更域**：`PreferencesBus` 拆分 `ThemeChanged` / `FontChanged` / `ShortcutChanged` / `FormatChanged` / `SessionListChanged`，告别单一核弹级全窗口重刷；隐藏工作流页收到变更仅标脏，切到前台时再刷新。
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
  - **布局与状态持久化**：统一防抖持久化各页 `QSplitter` 比例与用户拖拽的表头列宽；`ExternalChangeBanner` 覆盖单侧保存刷新与三方合并基准路径。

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
| `UNBOUNDED_TREE_EXPAND_ALL` | 结构化树 `applyFilterAndSearch()`/`rebuildDiff()` 无节点上限直接调用 `expandAll()` | 设节点上限（如 `≤ 2,000`）或仅展开差异祖先路径 |

---

## 4. `v7.10.0` 五批次详细落地台账（已核实源码定位，新会话直达）

### 批次 1：壳层、配置、全局事件与基础交互底座
- **壳层全局热路径**：
  - `Source/ui/shell/comparewindow_events.cpp:582-591` & `Source/ui/shell/windowdroprouter.cpp:57-67, 149-214`：`eventFilter` 前置拖拽事件类型早退，消除全进程每事件双倍父链遍历与 RTTI。
  - `Source/compare_app/main.cpp:122`、`Source/ui/kit/apptheme.cpp:978`、`Source/ui/kit/apptheme_qss.cpp:20-482`、`Source/ui/shell/comparewindow_events.cpp:827-863`：缓存 `buildStyleSheet(dark)`、删除 `CompareWindow` 第二层 `setStyleSheet(qss)`、消除启动 3 遍解析 57 KB QSS。
  - `Source/ui/shell/comparewindow.cpp:355-363, 705-734, 842-889`：消除切换标签重复 `embedWorkflowPage()` 与双次 `syncMenus()`。
  - `Source/ui/shell/comparewindow_events.cpp:604-627`：`updateTabSpinners()` 仅更新真正忙碌的标签图标，不再 8.3 Hz 重绘全部空闲标签；`Source/ui/kit/responsivecommandbar.cpp:74-240` 构造批处理 + resize 幂等守卫；`Source/ui/shell/homepagewidget.cpp:367, 853-861` & `homesessionrail.cpp:344-399` 去 1024px 启动缩图、加 resize 与过滤栏签名防重绘。
- **内存配置中心与细粒度总线**：
  - `Source/src/core/formatregistry.cpp:121-187, 483-516`：将 `rules()` 接入已有缓存，消灭 144 次 `QSettings::open()`。
  - `Source/ui/kit/apptheme.cpp:200-220, 464-535, 898-908`：缓存 `systemPrefersDark()`、`customShortcut()`、`monoFontSize()`、`classicMenu()`；设置 `QPixmapCache::setCacheLimit(48 * 1024)`。
  - `Source/src/core/settingsstore.cpp` + `Source/ui/shell/settingsdialog.cpp:809-1042` + `Source/ui/kit/pathhistory.cpp:25-135` + `Source/ui/kit/sessiondefaults.cpp:85-110`：建立进程内缓存与批量/防抖 `sync()`，拆分 `PreferencesBus` 变更域（隐藏标签标脏延迟刷新）；`SettingsDialog` 字体列表按需懒枚举（切到 Tab 2 时再枚举）。
  - `Source/ui/shell/tabsessionstore.cpp:340-424` + `Source/ui/shell/comparewindow.cpp:586-700`：`.bfcsession` 元数据索引异步化/缓存，`autoSessionRequested` 不再重读全盘重建隐藏主页；`trackDirty` / `refreshExternalFileSnapshot` 防抖去重。
- **共用滚动、原生融入与基础交互**：
  - `Source/compare_app/` & `Source/CMakeLists.txt`：为 `Compare.exe` 嵌入标准 Windows 应用清单（声明 `longPathAware=true` + `dpiAwareness=PerMonitorV2`）；为 `CompareWindow` 补齐单实例 `QLocalServer` 标签复用与可配置开关（资源管理器右键/外部拉起优先新开标签）。
  - `Source/ui/kit/smoothscroll.cpp:32-168` & `Source/ui/kit/workflowux.cpp`：监听 `sliderPressed` / `actionTriggered` / 外部跳转停动画并双栏互斥；提供统一 `150 ms` 延迟忙碌防闪烁、智能 `QFileDialog` 目录记忆助手、长路径中间省略工具与全 12 页 `workflowux::normalizePathInput()` 引号路径去噪。
  - `Source/ui/kit/pairedresultview.cpp:345-346, 703-768`：锁 `QHeaderView::Fixed` 固定行高 + 缓存 `differenceRows_` 消除选行 `O(N)` 扫描。
  - 统一 `Esc` 责任链与焦点回归（修复 `textcomparepage.cpp:509, 521` / `textcomparemenubar.cpp:304` / `textfindbar.cpp:153` / `textmergepage.cpp:446` / `hexsearchbar.cpp:265`）。

### 批次 2：通用概览缓存 + 二进制与图像极致丝滑
- **通用 `CachedOverviewLane`（`bfc_ui_kit`）**：
  - `Source/ui/kit/diffoverviewwidget.cpp:178-186`、`Source/ui/kit/pairedresultview_overview.cpp:58-129`、`Source/ui/table/tableoverviewbar.cpp:52-88`、`Source/ui/text/textminimapwidget.cpp:80-177` 全部切换离屏 `QPixmap` 缓存（缓存键含 `devicePixelRatioF()` 按物理像素绘制、按像素行去重，滚动仅 `drawPixmap` + 视口框，单条约 `~50 KB`）。
- **二进制比较（彻底根治用户实测卡顿）**：
  - `Source/src/third_party/qhexedit2/chunks.cpp:85-146, 212-220`：长驻只读文件句柄（共享读兼容被占用文件）+ `256 KiB` 滑动页缓存 + `dataChanged` 范围二分/快速空检查（彻底消灭每帧 4~160 次 `CreateFileW/CloseHandle` 与 `HexInspectorBar` 光标移动读盘）。
  - `Source/src/third_party/qhexedit2/commands.cpp:95-209`：实现块级 `BlockCommand`，替换循环逐字节 `new CharCommand`（16 MiB 复制从 1,670 万堆对象/系统调用降为 `1` 个对象）。
  - `Source/ui/binary/hexviewwidget.cpp:576-654, 801-950`：静态 `00..FF` 查表 + 合并同行同色连续背景 `fillRect` + 整段批绘文本 + `differencesOnly_`/`hasAlignmentGaps_` 整视口一次预取；`Source/ui/binary/hexviewwidget_edit.cpp:617` 补齐高精度触控板 `pixelDelta()` 与横滚支持；`Source/ui/binary/binarycomparerunner.cpp:479-520` (`mapAtoB`/`mapBtoA`) 与 `hexviewwidget_edit.cpp:439-466` (`toLogicalLine`/`toDisplayLine`) 全部二分化；大文件保存/快照迁入后台并保留原子写盘。
- **图像比较**：
  - `Source/ui/image/imageblendcanvas.cpp:25-44, 152, 211-363`：棋盘格改 `16×16` 瓦片 `QBrush`；按可见视口裁剪源矩形绘制 + DPR 感知视口级 `QPixmap` 缓存（不整图 800% 进内存）；统一采用 `Format_ARGB32_Premultiplied` 走 SSE2/AVX2 快路径；补齐触控板 `pixelDelta()` 平移/缩放。
  - `Source/ui/image/imageviewportcontroller.cpp:277-436` & `imagecomparepage.cpp:463-531, 711`：`refreshPreviews` 跳过隐藏页、差异框改为轻量叠加层（F7/F8 不再重缩 3 张 16MP 大图）、缩放滑块与 resize 防抖、单侧预览异步化、消除 worker 二次重复解码（`imagecomparerunner.cpp:100-120`）。

### 批次 3：文本比较 & 三方文本合并引擎边界与滚动重构
- `Source/ui/text/textvisualhighlighter.cpp:432-580, 774-810` & `textcomparepage.cpp:412, 842-847`：`applyDifferenceHighlights()` 严格视口切片（仅可见行 ± 缓冲行生成 `ExtraSelections`）；滚动不再调用 `setDifferences` 重建双侧小地图。
- `Source/ui/text/textpreviewedit.cpp:74-117, 321-420`：消灭每差异块 `new QToolButton`（改为行号区轻量自绘箭头 + 命中测试或固定可见池复用）；`setLineWidth()` 缓存 `maximumLine` 与旧宽，未变时不调 `setViewportMargins`。
- `Source/ui/text/textcomparewidgets.cpp:208-337`：`TextDiffGutter` 二分查找可见差异段，消除滚动双遍历；`Source/ui/text/textwraplayout.cpp:102-213` 限制同步排版范围/按视口惰性同步；`Source/ui/text/structuredtreepanel.cpp:659` 限流展开（`≤ 2,000` 节点或仅展开差异祖先）。
- `Source/ui/text/textcomparepage.cpp:727-810` & `textsessioncodec.cpp:283-299` & `textcomparepage_editing.cpp:92, 148, 259-269`：预览读盘/文档提取/结构化预处理/对齐文本构建下沉后台一次交付，消除 `<=8 MiB` 3 遍 `setPlainText` 与废弃 `split('\n')`；全入口（含剪贴板/行内编辑/三方合并）统一超长单行截断保护。
- `Source/ui/text/textsyntax.cpp:54-154`：加语法高亮体积上限（如 `≤ 4 MiB`）并按主题缓存 6 个 `QTextCharFormat`；`Source/ui/text/textaligncontroller.cpp:189-215` 撤销快照改为总字节上限 `≤ 64 MiB`。
- `Source/ui/text/textmergepage_conflicts.cpp:134, 212-222, 328-376` & `textmergevisualcontroller.cpp:48-73, 224-342`：消灭 `toPlainText().isEmpty()` 全文拷贝、合并输出编辑改为增量/防抖更新冲突元信息、`mapLineAcrossPanes` 二分化、4 MiB 内源预览迁入异步。

### 批次 4：表格 + 文件夹/同步/合并/归档 + `AsyncTaskHost 2.0`
- **`AsyncTaskHost 2.0`**：`Source/src/core/asynctaskhost.{h,cpp}` 扩展泛型 33ms 节流进度回报 + 代际非阻塞取消 + move-only 结果交付；接入 `FolderActionExecutor`（消除 10 万+ 进度回调风暴）、`BinaryCompareRunner`、`TextCompareTaskRunner`、`FolderComparePage`；消除结果交接多余值拷贝。
- **表格比较**：`Source/ui/table/tablegridmodel.cpp:19-27, 259-350` & `tablecelldelegate.cpp:14-64` 预计算数字/日期对齐标志（消灭每帧 2,400 次正则）、`changedColumns` 改 bitset/有序查找、消除双重 `BackgroundRole` 绘制；`tablecomparepage.cpp:544-565` 消除加载 3 遍 ICU 排序、隐藏汇总模型按需懒构建、消除选行 3 次 `O(N)` 扫描；`tablesheetcoordinator.cpp:174-194` 表名探测异步化；搜索加 150ms 防抖。
- **文件夹 / 同步 / 合并 / 归档 / 查看器**：
  - `Source/ui/folder/foldermergepage*.cpp`：替换 `QTableWidget` 为 `QTableView` + 虚拟化模型，单行改决策仅 `dataChanged` 该行，右键检测异步/轻量化。
  - `Source/ui/folder/foldersyncpanel.cpp:198-291`、`Source/ui/viewers/archivewriteactions.cpp:54-154`、`Source/ui/shell/settingsintegrationpage.cpp:421-466`：同步预览（含 JSON/CRC32/`preparePlan`）、归档写入、Git 配置全迁后台线程。
  - `Source/ui/folder/folderresultmodel.cpp:262, 299, 388, 541-656` & `foldercomparepage_run.cpp:136-156`：`data()` 仅在需要角色且覆盖非空时查 `syncOverrides_`（消灭每帧 3,000+ `toCaseFolded`）、缓存时间戳文本、流式刷新退避节流避免 `O(N²)` 全表重置。
  - `Source/ui/viewers/archivecomparepage_tree.cpp` 树模式虚拟化或批量抑制重绘 + 过滤防抖；`registry`/`executable`/`media` 过滤防抖 + 预计算排序键 + 消除重复 `selectFirstDifference()`；媒体封面解码加 `setScaledSize` 保护。

### 批次 5：全 12 页体验收口 + 永久自动化门禁上线
- **无闪白原位重比（12/12 页）**：
  - 修复 `tablecomparepage.cpp:431` 误清 `ui_.gridView->clearResults()`；
  - 修复 `foldercomparepage_run.cpp:94, 211-214`、`textcomparepage.cpp:695-797`、`imagecomparepage.cpp:857, 915, 946`、`binarycomparepage.cpp:389, 599-615`、`archive`/`executable`/`media`/`registry` 重比闪空与跳回第 0 项；
  - 修复 `foldermergepage.cpp:416-445` 过滤键入清空已选冲突决策。
- **交互细节、三级反馈、安全默认与快捷键收口**：
  - 修复分屏下 `F7`/`F8`、`Alt+Shift+R`、`Alt+Up` 局部作用域与 `Ctrl+L` 目标焦点（`comparewindow.cpp:416-420`）；工具栏高频按钮 Tooltip 动态附带当前快捷键；
  - 将常规提示/差异绕回类阻塞 `QMessageBox` 迁移至非阻塞 `ToastWidget`/状态栏，核查全仓破坏性确认弹窗默认焦点落「取消」且含量化摘要；全页 `QFileDialog` 接入智能目录记忆助手；
  - 校验关标签页/切文件后大文档、解码图像、索引与句柄确定性释放，补齐轻量会话防丢快照恢复；
  - `ExternalChangeBanner` 补齐 `BinaryComparePage` 单侧保存回调刷新与 `TextMergePage` 基准文件路径监控；
  - 统一 `QSplitter` 比例与表头列宽防抖持久化；路径栏与标签右键统一提供「在资源管理器中显示」；注册表/PE/媒体/归档树补齐双击查看与键盘快捷键；表格/文件夹 `Ctrl+C` 输出标准 TSV。
- **永久自动化门禁与基线**：
  - 将 `audit_perf_hotpaths.py --check-ledger` 接入 `Source/tools/lint_diff.ps1` 与 `pre_commit_hook.ps1`；
  - 新增 CTest `test_perf_budgets` & `test_ux_contracts` 并落地封装脚本 `Source/tools/run_perf_budgets.ps1`；
  - 更新 `Source/docs/CODE_MAP.md` 与 `Source/docs/PERFORMANCE_BASELINE.md`（写入真实优化前/后毫秒与峰值内存数据）。

---

## 5. 自动化性能与交互验收预算表（`test_perf_budgets` + `test_ux_contracts`）

| 测试类别 | 场景 / 断言项 | 硬预算红线 |
| --- | --- | --- |
| **帧耗时（二进制）** | `4.7 MB` 全差异双栏单帧 `paintEvent` + 滚动期 `Chunks` 文件打开数 + `1 MB` 块复制 | `< 2.0 ms/帧`；`open == 0`；`< 10 ms` |
| **帧耗时（文本）** | `50,000` 行高差异滚动单帧 + `1–8 MB` 加载 `setPlainText` 次数 + 百万字节合并打字 | `< 3.0 ms/帧`；`setPlainText == 1`；`< 5 ms` |
| **帧耗时（图像）** | `4K` 图像 `800%` 缩放平移单帧 + F7/F8 切换差异框 | `< 4.0 ms/帧`；`< 5 ms` |
| **帧耗时（表格/目录/概览）** | `50k` 行表格滚动/选行、`50k` 行文件夹选行、`20k` 差异概览条单帧 | 表格 `< 3 ms` / 选行 `< 1 ms`；目录 `< 2 ms`；概览 `< 0.5 ms` |
| **低内存与低系统开销** | `CompareWindow::styleSheet().isEmpty()`；1,000 次读配置 `QSettings` 打开次数；16 MB 二进制复制命令对象数；200 次文本编辑撤销字节；隐藏表格汇总模型行数；关闭大文件标签后缓存/句柄回落；离屏缓存 DPR 切换重建 | 空串；`open == 0`；`cmds == 1`；`≤ 64 MiB`；未提前分配；无残留句柄/大缓存；DPR 匹配 |
| **高频交互与安全契约** | `Text`/`TextMerge` 按 `Esc` 关查找栏且焦点回主视口；全 12 页粘贴 `"C:\..."` 引号路径；全页 F5 重比不闪空态且保留位置/过滤态；`SmoothScroll` 遇 `sliderPressed` 立即停止；分屏快捷键零串栏；未保存脏态拦截与破坏性弹窗默认焦点「取消」；`<150ms` 任务不闪加载遮罩 | 100% 通过，0 `AmbiguousShortcut` |

---

## 6. BC5 零配置默认体系与 `v7.11.0+` 演进架构契约（按需详规）

> 总原则：全面以 **Beyond Compare 5（BC5）** 为交互与默认配置基线，**只能做得更顺手、零门槛**。底层算法参数（线程数、块大小、缓冲区、缓存上限、lookahead 行数）全部按硬件与文件规模自动适配，绝不甩给普通用户；全局设置只留外观/字体/右键/格式/快捷键等人话项。

### 6.1 三层零配置交互闭环
1. **出厂默认即最优**：90% 常见任务装完直接拖文件/右键对比即可获得最舒服结果，无需先学设置；
2. **随手改习惯（BC5 同款应用范围）**：全部 `SessionRulesDialog` 底部统一提供下拉框：`仅用于当前视图（默认）` / `同时更新为新建此类会话的默认值`（底层单一真源直连 `sessiondefaults`）；
3. **跨层统一状态对象**：各工作流选项与 BC5 默认值收敛到独立 `*SessionState` / `*Options`（作为 UI、规则弹窗、持久化与 CLI 的单一真源），防止 `*ComparePage` 状态与视图混居超软水位。

### 6.2 各工作流 BC5 默认对照基准

| 工作流 | 默认开箱策略（唯一真源目标） |
| --- | --- |
| **文件夹比较** | 快速比对（大小 + 修改时间，容差 `2 s` 兼容 FAT32）；**`ignoreDstHour = true`**（忽略夏令时 1 小时偏差）；包含隐藏文件；勾选内容比对时默认经由统一内容管线 `FileContentPipeline` 按格式自动分派（源码词法 / 结构化归一化 / DOCX·PPTX·ODT·RTF·PDF 文本抽取 / 外部转换器），禁止把 Office/PDF 误退化成纯字节比对；慢盘接入 `onBatch` + 33ms 节流实现渐进式“边扫边看”；内联快速预览栏默认折叠（不侵占满屏目录树），工具栏一键展开并记忆用户习惯 |
| **文件夹同步** | **安全优先默认**：默认同步方向为「更新右侧（只增改、绝不默认删除目标文件）」；删除/清理默认优先走 Windows 回收站（`moveToTrash`），仅显式切镜像/永久删除并二次量化确认才硬删 |
| **文本比较 & 三方合并** | 忽略 CRLF/LF 差异（写盘 100% 保留原编码与换行符）；自动探测编码、区分大小写、自动行号与同步滚动、默认关闭自动换行（一键可开）；落实“重要差异 vs 次要差异”分层（纯空白/行尾/注释默认淡色标次要，工具栏一键屏蔽）；空白草稿粘贴即自动实时比对与语法嗅探，无真实文件改动关标签不啰嗦弹窗 |
| **表格比较** | 首行作列标题（`hasHeader = true`）、区分大小写；打开 `.csv/.tsv/.txt` 自动嗅探分隔符（`,` / `\t` / `;` / `|`）；表头一致列序变动时默认按表头对齐，首列唯一率高时智能主键对齐防止插行全表爆红 |
| **二进制比较** | 16 字节/行 + 显示 ASCII 列 + 恒定低内存流式（`Chunks` 长驻共享只读句柄 + `256 KiB` 页缓存 + `QGlyphRun` 批绘） |
| **图像比较** | 适应窗口缩放 + 同步平移缩放 + 精确默认容差（一键切轻容差）；放大后右下角浮出 Navigator 缩略图；`>16 MP` 预览降采样时顶部给出温和中文提示（明确原始像素统计仍精确） |
| **系统入口** | 单实例标签复用默认开；Inno Setup 安装向导首装提供默认勾选的「集成到 Windows 资源管理器右键菜单」任务 |

### 6.3 超大文本分页虚拟视图（突破 `64 MiB`）与冷启动可观测性契约
- **双轨零风险分流**：`≤ 64 MiB` 保留现有成熟实时编辑、增量 Diff、三方合并与原子写盘链路；`> 64 MiB` 自动无缝切入自研 **`QGlyphRun` 分页虚拟双栏只读文本画布**（基于 64 位偏移分页索引 + 固定行高 + 有界页缓存，恒定低内存、`< 2.0 ms/帧` 120Hz 滚动，支持行号、差异/行内高亮、地图条跳转、流式查找、选区复制、关标签瞬间释放句柄，并顶部温和中文提示）。
- **冷启动探针与预算**：提供极轻量 `--profile-startup` 探针记录启动至首帧可交互各阶段毫秒拆解；非首屏探测一律延后至首帧后空闲队列，并在 `test_perf_budgets` 建立冷启动首帧硬预算防退化。
