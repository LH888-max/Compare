# Compare 对比大师 — UI 设计规范（V2 · BC5 高效骨架 × Apple 视觉语言）

> 核心准则：**布局密度、屏占比与专业效率对标并超越 Beyond Compare 5（极简顶栏、≥85% 对比区占比、高频操作一行直达、差异一眼清晰）；视觉语言、材质秩序与交互手感全面落地 Apple HIG（灰阶侧栏与纯净主区明暗层次、悬浮胶囊标签、无边框工具栏 + 凹槽分段器、通栏 1px Hairline 零盒套盒、胶囊拨动开关、SF Symbols 线性图标与 Spotlight 浮层）。**
>
> **章节速览（按需切片读）**：§1 设计目标与反模式 · §2 色彩系统 Token · §3 字体与高 DPI 策略 · §4 控件与组件规范 · §5 差异可视化与工作流布局规范 · §6 验收自检。

---

## 1. 设计目标、BC5 减法宪法与反模式

- **第一性原理**：对比软件的舞台永远是**对比框本身**，工具和装饰必须退到幕后（对应 Apple 的 Clarity / Deference / Depth）。
- **明确区分两个区域**：
  - **Apple 风格首页（`HomePageWidget` 入口 / 最近会话）**：纯 Qt Widgets 渲染，负责第一眼精致感——适度留白、柔和明度层级、圆角分组卡片、零 QtQuick/QML 运行时开销。
  - **11 类对比工作流页（文本 / 文件夹 / 表格 / 二进制 / 图片 / 查看器等）**：负责安静高效——高信息密度、极小顶栏占比、高频按钮一行直达。

### 1.1 BC5 减法与克制宪法（6 条永久铁律，全仓与跨会话生效）
1. **数据是绝对主角（视口面积预算 `≥ 72%`）**：默认窗口（`1280×800`）打开任意对比页时，第一眼只留「单行顶栏 + 路径 + 主对比数据区 + 1 行状态栏」；其余一切检视器、侧栏、详情栏、冲突表与日志抽屉一律经由 `OptionalPanel` 协议**默认收起**，由用户按需展开。
2. **同屏一件事只留一个入口**：标题栏已有的（主题切换、`Ctrl+K` 搜索、开启经典菜单后的主菜单），首页与子页严禁摆第二个；工具栏已有的过滤开关，规则弹窗绝不为了凑数套一层空壳重复包装。
3. **只标真差异，绝不造红字墙**：多字段数据检视严禁横排折行拼成长串富文本；字段标签保持中性灰，无效/不适用占位值（如 `FILETIME:—`、`UTC:—`）直接淡灰弱化或隐藏，只对**有效且不同**的值做温和强调。
4. **加法必须配收口与菜单归属**：严禁往已有单行条里硬拼接新字段或私自往主布局塞常驻面板；超过 4–5 项的扩展信息必须改为可折叠的对齐网格/表格，并自动挂入 `视图` 菜单与持久化；禁止重要交互控件在窄窗/分屏下静默消失。
5. **空态与空闲态极简**：未加载文件或空闲时，不露空侧栏、不留无意义的灰色 `取消` 按钮（`重新比较 ↔ 取消` 共用动态槽位）、不塞长段教学提示语。
6. **操作必闭环、少废话**：取消多余的二段中转确认（如“接受预览”）；规则弹窗严格事务化（编辑中不中途灰窗、`确定/应用` 一次提交、`取消` 静默回滚）；状态栏严格单行（禁 `wordWrap`），只报清晰结果，杜绝说教式长句与开发者黑话。

- **禁止的反模式**：
  - 禁止在对比工作页使用大留白、大字号、大圆角展示卡片（挤压可阅读行数）。
  - 禁止在 Windows Qt Widgets 上强行铺大面积毛玻璃/模糊（影响性能、对比度与差异阅读）。
  - 禁止为了“极简”把高频对比操作（差异过滤、`F7/F8` 跳差异、合并/复制、保存）藏进二级菜单。
  - 禁止在通用 `QWidget` 上锁死 `font-size` / `font-family`（必须走 `configureApplicationFont` 与 `PreferencesBus`）。

---

## 2. 色彩系统（单一真源：`PreferencesBus` + `apptheme::buildStyleSheet()`）

除差异语义色外，界面严格使用**灰阶 + 单一 Apple 蓝强调色**，避免“调色盘式”视觉噪音。

| 语义 Token | 浅色模式 (Light) | 深色模式 (Dark) | 用途 |
| :--- | :--- | :--- | :--- |
| `bg.window` | `#F5F5F7` | `#1C1C1E` | 窗口外框、顶栏基底、设置页外底色 |
| `bg.sidebar` | `#F1F1F4` | `#222225` | macOS 风格独立侧边栏（首页会话栏、设置页导航栏、Inspector 侧板） |
| `bg.surface` | `#FFFFFF` | `#19191B` / `#262629` | 对比框主面板、表格、编辑器、纯白卡片分组盒（与侧栏形成清晰明暗层次） |
| `bg.elevated` | `#FFFFFF` | `#2E2E32` | 弹窗、下拉菜单、Spotlight `CmdPalette` 与 `ToastWidget` 浮层 |
| `bg.segmented` | `rgba(0, 0, 0, 0.06)` | `rgba(255, 255, 255, 0.08)` | `SegmentedGroup` 凹槽底色与顶部无硬框搜索胶囊底 |
| `text.primary` | `#1D1D1F` | `#F5F5F7` | 主文字、常规 `QLabel`、文件名、代码正文 |
| `text.secondary` | `#6E6E73` | `#A1A1A6` | 次要信息、表头、路径标签、分组说明（满足 ≥ 4.5:1） |
| `text.tertiary` | `#98989D` | `#6E6E73` | 占位符、禁用态文字、组外小标题 |
| `accent.primary` | `#007AFF` | `#0A84FF` | 主按钮、激活态、焦点环、拨动开关开启态 |
| `accent.hover` | `#0066D6` | `#409CFF` | 主强调色悬浮态 |
| `border.hairline` | `rgba(0, 0, 0, 0.08)` | `rgba(255, 255, 255, 0.09)` | 通栏 1px 极细发丝分割线（替代 3D/双线盒框） |
| `border.strong` | `rgba(0, 0, 0, 0.15)` | `rgba(255, 255, 255, 0.16)` | 按钮底边微影、输入框边界、浮层描边 |
| `status.danger` | `#FF3B30`（文字 `#D70015`） | `#FF453A`（文字 `#FF6961`） | 错误横幅、冲突警告、危险操作与取消态 |
| `status.warning` | `#FF9500` | `#FF9F0A` | 提示横幅、尺寸不一致与容差警示 |
| `status.success` | `#34C759` | `#30D158` | 校验通过、匹配一致与成功反馈 |

### 轻量三层 UI 样式架构与单一真源落地约束
- **L1 · Design Tokens 真源与多端适配**：`apptheme` 按职责拆分为 `apptheme.cpp`（Token/调色盘/偏好缓存）、`apptheme_qss.cpp`（全局 QSS）、`apptheme_icons.cpp`（线性 SVG 图标）、`apptheme_win.cpp`（Win32 DWM 帧），由单一 Token 表派生 `QPalette`、全局 QSS、自绘 `PaintTokens` 与 HTML 报告 CSS。
- **Qt 6.8 平台底座统一**：经由单一入口 `apptheme::applyApplicationStyle(QApplication&)`（生产 `main.cpp` 与测试沙箱 `BfcUiTestApp` 共用）统一配置 `Fusion` 扁平样式基线、`styleHints()->setShowShortcutsInContextMenus(true)`（右键菜单显示快捷键）及 Qt 6.8 `styleHints()->setColorScheme(Dark/Light)` / `unsetColorScheme()`（切回 `Mode::System` 前必须先 `unsetColorScheme()` 并防递归重入）；全站纯 Qt Widgets 零 QtQuick/QML 与零 GPU Shader 依赖，保障冷启动速度、安装包轻量化与离屏 CI 零报错。
- **L2 · 语义角色属性契约**：业务页仅声明语义角色（`objectName` 或动态属性如 `role="dangerBanner"` / `keyCap` / `mutedHint`），视觉皮肤完全收敛到 `apptheme_qss.cpp`，实现“BC5 业务骨架”与“Apple 视觉皮肤”解耦；严禁在业务页手写局部 `setStyleSheet` 硬编码颜色、圆角或 `px` 字号，仅**运行时任意数据色块/字体实时预览**（如调色盘色块、图像吸管采样、设置页等宽字体预览）允许动态更新内容色/字体且边框圆角仍遵循全局 Token。
- **L3 · 薄 UI 原语层与全局收口**：高频核心控件沉淀为 `bfc_ui_kit` 正规自绘原语（全部遵循零破坏契约）——包括：
  1. **`ToggleSwitch`（继承 `QCheckBox`）**：`36×20px` Apple 胶囊拨动开关 + `140ms OutCubic` 滑块平移（`offscreen` 跳过动画），天生兼容既有 `QCheckBox` 信号、`findChild<QCheckBox*>()` 与无障碍测试；
  2. **`SegmentedGroup`（包裹容器）**：`QFrame` 凹槽底 + 白色/深灰微投影滑块，直接包裹现有 `QPushButton`/`QToolButton` 互斥过滤组，零修改按钮 `objectName` 与自动化契约；
  3. **`EmptyStateOverlay`**：居中柔和图标圆角盒 + 主标题 + 次要提示 + 可选主操作按钮，统一取代各对比页正中的孤立裸灰字“尚未开始比较”；
  4. **`ColorSwatchWidget`、`apptheme::missingHatchBrush(bool dark)`、`apptheme::bookmarkColor(bool dark)`** 与**顶层 `QDialog` 深色原生标题栏全局自动钩子**；
  5. **全工作流零旁路与行为约束底座（Pit of Success）**：所有对比工作流页必须统一通过 `CompareShell` 挂载 `CompareShellHeader`（`#sessionPathBar`）、统一右下角 `14px` 单行 `ShellStatus`、`EmptyStateOverlay`、`SegmentedGroup`、`ToastWidget` 及以下 4 项硬性交互原语——严禁单页绕过底座手写平行控件：
     - **`OptionalPanel` 可选检视面板协议**（`workflowux::registerOptionalPanel`）：所有侧栏/底栏/检视器/详情/日志/冲突表统一登记，默认 `visible = false`，自动挂入 `视图` 菜单可勾选开关、自动持久化并同步面板关闭键；
     - **事务化 `SessionRulesDialog`**：打开拍完整快照、编辑期不中途灰窗、底部统一「`应用于：` + 范围下拉 + `应用` / `确定` / `取消`」、取消时静默回滚，凡挂载弹窗必绑有效 `applyHandler`；
     - **`ResponsiveCommandBar` 防静默丢失 + `Reload ↔ Cancel` 动态单槽位**：`WideOnly` 仅限纯文本摘要，交互型辅助控件溢出必须进「更多」菜单或按需 `Ctrl+F` 浮条；空闲隐藏灰色 `取消`，运行超 `150ms` 自动切换为 `取消`；
     - **全 11 页 `SessionShellCommands` 完备契约**：每页必须提供非空 `视图` 菜单且与已登记 `OptionalPanel` 一一对应。
- **QSS `rgba`、DWM 与 Mica Alt 边界**：`apptheme_qss.cpp` 输出半透明分割线必须经 `toCssRgba()` 序列化（严禁直接对带 Alpha 的 `QColor` 调 `.name()`，否则会静默丢弃 Alpha 变成纯黑/纯白）；Win32 `DWMWA_BORDER_COLOR` 使用与窗口底色混合后的不透明等效色；Win11 Mica Alt 仅限顶栏/窗口帧，严禁渗入对比工作区。
- **首页、自绘 `QColor` 与导出报告边界**：首页（`HomePageWidget`/`HomeSessionRail`/`HomeSessionDetailCard`/`HomeDropZone`）严禁硬编码底色、文字、边框与危险色，统一读取 `apptheme::tokens()` 与全局 QSS；首页确立**灰阶侧边栏（`bg.sidebar`）+ 纯净主内容区（`bg.surface`）**层次，禁用 12 色彩虹方框墙（4 个高频主工作流收敛为克制 Apple 蓝单色体系，8 个次要/合并工具收拢进 Unified 4×2 细分割线面板）；全 11 页左右路径 `A / B / 基准` 徽章统一为克制蓝/中性灰规范；所有 `paintEvent` / Model / Delegate 统一取 `apptheme::tokens()`、`apptheme::accentColor()`、`apptheme::diffColor()` 与 `apptheme::missingHatchBrush()`；无 UI 核心层导出报告（`htmlreport2.cpp`、`commandline.cpp`、`binaryreport.cpp`）严守 A5 隔离，独立对齐本规范色值表。

### 差异语义色与视觉降噪规范
- 使用**低饱和度柔和背景色**区分「新增 / 删除 / 修改 / 冲突」，配合精细的字符级高亮；当全屏出现高密度连续差异（如大面积不同的二进制/大文本）时，深浅双色背景饱和度必须保持克制不刺眼，确保长时间浏览不产生视觉疲劳。
- **选中态与差异态解耦**：选中某行/某格时，差异高亮必须依然清晰可辨，严禁被选中背景色洗白或撞色。
- **非纯色区分（色觉无障碍）**：差异类型严禁仅靠红/绿底色区分，必须辅以语义标记（如 `+` / `-` / `~` / `≠`、行首色条或状态图标）确保色弱用户也能一眼分辨。
- 所有正文文字与背景对比度目标 **≥ 4.5:1**。

---

## 3. 布局密度与屏占比（借鉴 Beyond Compare 5）

- **单行紧凑工具栏**：顶栏仅保留一行核心工具栏，常用操作（过滤/全显/差异/相同、上/下一个差异、合并方向、保存）平铺直达；低频设置收进菜单或对话框。
- **路径栏紧贴窗格**：左/右/基准路径框紧贴对应对比窗格顶部，清晰标识槽位归属。
- **差异缩略图条（Overview Bar）**：保留左侧/侧边全局差异概览条，一眼定位全文件差异分布。
- **4px 基准网格**：所有间距与内边距取 `4 / 8 / 12 / 16px`，对比工作页优先 `4 / 8px` 紧凑节奏。
- **小屏与 DPI 安全**：在 `1280×800` 及 `1920×1080@150%` 下，表头、日期、类型、状态栏、Tab 左首字**零截断**。

---

## 4. 顶栏、面板、分割线与圆角（深度落地 Apple HIG）

- **一体化顶栏与悬浮胶囊 Tab**：废除 Edge/Fluent 折耳上圆角与顶部 `2px` 蓝杠；顶栏统一柔和灰阶底，激活标签为带微妙立体边缘的悬浮圆角卡片（`8px` 圆角），右侧命令面板入口采用无硬边框胶囊搜索条。
- **无边框工具栏（Borderless Toolbar）+ 凹槽分段器**：工作页命令栏常规按钮默认透明无边框（仅 Hover/Pressed/Checked 浮现柔和圆角底），不同职责组以 `1px` 短竖线分隔；互斥过滤/视图组（全部/差异/相同等）统一收拢进 `SegmentedGroup`（凹槽灰底 + 白色/深灰滑块）；淘汰原生 `Qt::RightArrow` 小黑三角，统一线性 Chevron 图标。
- **通栏无缝 Hairline（消灭“盒套盒”双线框）**：对比主工作区视口（编辑器、树表、Hex 视图）去掉冗余外层盒状边框与多余外灰缝，整页仅以通栏 `1px` 极细分割线切分层次；表格表头去厚重灰底与冗余竖线噪音，行选中态禁用 Fluent `3px` 左侧蓝条，状态徽章改为无描边柔和语义胶囊；差异概览条精炼至 `14–16px` 纤细圆角条。
- **Unified Panel + 组外小标题 + Spotlight 浮层**：设置页与业务弹窗全面淘汰老式 `QGroupBox`（标题压边框线），改为 macOS 风格的“组外浅灰小标题 + 纯白圆角分组盒 + 条目间 `1px` 缩进分割线 + 右侧 `ToggleSwitch`/分段控件”；`CmdPalette` 采用真正 Spotlight 分栏 Delegate（大号无内框顶搜 + 左图标/主标题/独立分类标签 + 右对齐按键徽章 + 实心 Apple 蓝选中行）。
- **自然重力光影与统一圆角阶梯**（符合同心圆角 `inner = max(0, outer - padding)`）：
  - 浅色模式下普通按钮采用极轻上浅下略深细边（`bottom 0.16` 模拟自然微影），深色模式采用极轻顶边高光（`top 0.14`）；柔和阴影仅用于悬浮弹窗、菜单、`CmdPalette` 与 `ToastWidget`。
  - 表格选中行 / 菜单项：`4px–6px`
  - 按钮 / 输入框 / 下拉框 / 悬浮 Tab：`6px–8px`
  - `SegmentedGroup` 容器 / 搜索条：`8px`（既有 `filterPill` 兼容契约不受破坏）
  - 弹窗 / 浮层（`CmdPalette`、`ToastWidget`）/ 设置分组盒 / 首页卡片：`10px–14px`

---

## 5. 排版、图标与交互反馈

- **字体**：
  - UI 字体：Windows 11 优先 `Segoe UI Variable Text` / `Segoe UI`（中文优雅回退 `Microsoft YaHei UI`），由 `configureApplicationFont` 统一配置；明确建立页面标题 / 分组标题 / 正文 / 辅助说明四级字重与灰度节奏。
  - 对比正文 / Hex / 表格数字：等宽字体；**文件大小、行号、差异计数、偏移量、修改时间等数字必须等宽对齐/右对齐**（对应 `tabular-nums`）。
  - **DPI 字体单位**：Qt Widgets 全局 QSS 禁止对正文/状态栏/辅助提示硬编码 `px` 字号（避免 `150%` DPI 下不随系统缩放），统一继承应用字体或使用 `pt`。
- **图标（SF Symbols 几何校准）**：全量线性 SVG 图标统一 `1.5px` 光学校准圆头描边（`round` cap/join），重绘杂乱/老式图形（齿轮、软盘、尖角播放、文件夹加号、双箭头等），工具栏图标默认单色随主题适配，激活态采用柔和双色填充层次（Hierarchical Tint）。
- **长路径中间省略（Middle Elide）**：路径展示标签、历史会话条目与面包屑在窄窗/分屏空间不足时，统一采用**中间省略**优先保住盘符与末尾文件名（如 `D:\...\d3dcompiler_47.dll`），严禁把文件名截断消失，且悬停 Tooltip 始终展示完整路径。
- **快捷键可发现性与无障碍焦点**：所有高频工具栏图标按钮的 Tooltip 必须动态附带当前生效快捷键（如 `下一处差异 (F8)`，跟随用户自定义快捷键同步）；交互控件统一配备自然中文 `accessibleName` 与顺畅的 `Tab` 键顺序，确保纯键盘与读屏用户零障碍操作。
- **五态反馈与克制微交互**：所有可交互控件必须具备清晰的 `normal / hover / pressed / disabled / focus` 状态；`ToggleSwitch`、`SegmentedGroup`、浮层弹出与面板展开采用 `120–160ms OutCubic` 轻量缓动（`offscreen` 平台自动跳过动画保测试零延迟）；严格区分三级反馈（常规结果走非阻塞 `ToastWidget`/状态栏、可恢复上下文走顶部内联横幅、仅破坏性确认用模态弹窗且默认聚焦「取消」）。
- **文案与报错**：面向用户的提示统一简洁自然中文，不泄露内部实现术语；错误提示按「发生了什么 + 原因 + 可执行下一步（如重试/另存为）」呈现。

---

## 6. 落地与验收检查清单（含 UX 契约硬守卫与实窗 P1 一票否决项）

- [ ] 新配色、语义状态色与圆角均收敛在 `apptheme` / `PreferencesBus`，无页面级硬编码散落色值或旧 Tailwind/Slate `QColor`。
- [ ] `apptheme` 样式表拆分与全部改动文件严守 `.cpp ≤ 1,050` 行（`1,200` 仅作门禁兜底）、`.h ≤ 300` 行及单类聚合 `≤ 2,500` 行门禁红线，既有控件 `objectName` 与自动化测试契约零破坏。
- [ ] **5 条自动化 UX 架构硬守卫全绿**（`test_workflow_maturity_contracts` + `audit_perf_hotpaths.py`）：① 默认 `1280×800` 下主对比区面积占比 `≥ 72%`；② 已登记 `OptionalPanel` 默认隐藏；③ 全 11 页具备非空 `视图` 菜单且覆盖全部可选面板；④ 全部 `SessionRulesDialog` 绑定有效 `applyHandler` 且状态栏禁 `wordWrap`；⑤ `1280×800` 与分屏 `640×800` 下无静默消失的交互控件、无 `Ctrl+F` 指向隐藏控件、无跨层快捷键冲突。
- [ ] 每次实窗截屏与 `100%` / `150%` DPI 检查前均动态读取当前电脑真实物理屏幕与工作区尺寸，测试窗口最大物理尺寸绝不超过实测物理屏，核查表头、路径、Tab、状态栏、设置页无截断。
- [ ] **独立实窗视觉 QA 4 条 P1 一票否决项全清零**（命中任一条打回不准发版）：
  1. 任意页面第一眼出现文字墙、整段高饱和红字墙或拥挤双侧栏；
  2. 同屏出现 2 个做同一件事的重复入口/控件；
  3. 空态或默认态存在无意义的常驻侧栏/底栏或灰色死按钮；
  4. 对比 BC5 同类视图的默认行为，信息层级明显更噪或默认露出过多。
- [ ] 新建或改造工作流页均优先复用 `bfc_ui_kit` 标准原语，无平行手写控件、无零调用死工具，严守 Clean-Room 原则仅对标公开文档与体验心智。
