# Compare 对比大师 — UI 设计规范（BC5 骨架 + Apple 皮肤）

> 核心准则：**布局密度与信息架构学 Beyond Compare 5（极简顶栏、最大化对比框、高频直达、差异一眼可见）；视觉语言与材质秩序学 Apple HIG（克制灰阶、极细分割线、统一圆角、线性图标、舒适的双主题与字体排版）。**

---

## 1. 设计目标与反模式

- **第一性原理**：对比软件的舞台永远是**对比框本身**，工具和装饰必须退到幕后（对应 Apple 的 Clarity / Deference / Depth）。
- **明确区分两个区域**：
  - **QML 首页（入口 / 最近会话）**：负责第一眼精致感——适度留白、柔和明度层级、圆角分组卡片。
  - **11 类对比工作流页（文本 / 文件夹 / 表格 / 二进制 / 图片 / 查看器等）**：负责安静高效——高信息密度、极小顶栏占比、高频按钮一行直达。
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
| `bg.window` | `#F5F5F7` | `#1C1C1E` | 窗口底色、工具栏、侧栏外框 |
| `bg.surface` | `#FFFFFF` | `#2C2C2E` | 对比框主面板、表格、编辑器 |
| `bg.elevated` | `#FFFFFF` | `#3A3A3C` | 弹窗、下拉菜单、`CmdPalette` 浮层 |
| `text.primary` | `#1D1D1F` | `#F5F5F7` | 主文字、常规 `QLabel`、文件名、代码正文 |
| `text.secondary` | `#6E6E73` | `#98989D` | 次要信息、表头、路径标签（白底 5.07:1 / 浅灰底 4.70:1，满足 ≥ 4.5:1） |
| `text.tertiary` | `#AEAEB2` | `#636366` | 占位符、禁用态文字 |
| `accent.primary` | `#007AFF` | `#0A84FF` | 主按钮、激活态、焦点环 |
| `accent.hover` | `#0066D6` | `#409CFF` | 主强调色悬浮态 |
| `border.hairline` | `rgba(0, 0, 0, 0.08)` | `rgba(255, 255, 255, 0.10)` | 极细分割线（替代 3D/厚边框） |
| `border.strong` | `rgba(0, 0, 0, 0.16)` | `rgba(255, 255, 255, 0.18)` | 输入框/下拉框焦点或强调边框 |
| `status.danger` | `#FF3B30`（文字 `#D70015`） | `#FF453A`（文字 `#FF6961`） | 错误横幅、冲突警告、危险操作与取消态 |
| `status.warning` | `#FF9500` | `#FF9F0A` | 提示横幅、尺寸不一致与容差警示 |
| `status.success` | `#34C759` | `#30D158` | 校验通过、匹配一致与成功反馈 |

### 轻量三层 UI 样式架构与单一真源落地约束
- **L1 · Design Tokens 真源与四端适配**：`apptheme` 按职责拆分为 `apptheme.cpp`（Token/调色盘/偏好缓存）、`apptheme_qss.cpp`（全局 QSS）、`apptheme_icons.cpp`（线性 SVG 图标）、`apptheme_win.cpp`（Win32 DWM 帧），由单一 Token 表派生四条渲染管线：`QPalette`、全局 QSS、QML `CompareWindow::themeTokens`（`QVariantMap`）以及自绘 `PaintTokens` / HTML CSS 辅助函数。
- **Qt 6.8 平台底座统一**：经由单一入口 `apptheme::applyApplicationStyle(QApplication&)`（生产 `main.cpp` 与测试沙箱 `BfcUiTestApp` 共用）统一配置 `Fusion` 扁平样式基线、`styleHints()->setShowShortcutsInContextMenus(true)`（右键菜单显示快捷键）及 Qt 6.8 `styleHints()->setColorScheme(Dark/Light)` / `unsetColorScheme()`（切回 `Mode::System` 前必须先 `unsetColorScheme()` 并防递归重入）；QML 动效仅使用零 Shader 依赖的 `Behavior` / `NumberAnimation`（禁用需 GPU Shader 的 `QtQuick.Effects.MultiEffect`，保障 `QT_QUICK_BACKEND=software` 离屏 CI 零报错与零额外 DLL）。
- **L2 · 语义角色属性契约**：业务页仅声明语义角色（`objectName` 或动态属性如 `role="dangerBanner"` / `keyCap` / `mutedHint`），视觉皮肤完全收敛到 `apptheme_qss.cpp`，实现“BC5 业务骨架”与“Apple 视觉皮肤”解耦；严禁在业务页手写局部 `setStyleSheet` 硬编码颜色、圆角或 `px` 字号，仅**运行时任意数据色块/字体实时预览**（如调色盘色块、图像吸管采样、设置页等宽字体预览）允许动态更新内容色/字体且边框圆角仍遵循全局 Token。
- **L3 · 薄 UI 原语层与全局收口**：高频重复样式沉淀为 `bfc_ui_kit` 薄原语/单一辅助函数——包括 `apptheme::missingHatchBrush(bool dark)`（收口全仓 10 处空缺斜线画刷）、错误/提示横幅、动态色块控件、设置页 Unified 分组面板，以及**顶层 `QDialog` 深色原生标题栏全局自动钩子**（消除深色主题下子弹窗白标题栏）与全 11 页热切主题联动。
- **QSS `rgba`、DWM 与 Mica Alt 边界**：`apptheme_qss.cpp` 输出半透明分割线必须经 `toCssRgba()` 序列化（严禁直接对带 Alpha 的 `QColor` 调 `.name()`，否则会静默丢弃 Alpha 变成纯黑/纯白）；Win32 `DWMWA_BORDER_COLOR` 使用与窗口底色混合后的不透明等效色；Win11 Mica Alt 仅限顶栏/窗口帧，严禁渗入对比工作区。
- **QML 主页、自绘 `QColor` 与导出报告边界**：QML 严禁硬编码底色、文字、边框与危险色，统一读取 `workspace.themeTokens`（首页 12 个工作流入口徽章可保留低饱和 Apple System 识别色以利快速辨识）；左右路径 `A/B` 徽章收敛为克制中性/浅蓝体系，禁用蓝+青绿强撞色；所有 `paintEvent` / Model / Delegate 统一取 `apptheme::tokens()`、`apptheme::accentColor()`、`apptheme::diffColor()` 与 `apptheme::missingHatchBrush()`；无 UI 核心层导出报告（`htmlreport2.cpp`、`commandline.cpp`）严守 A5 隔离，独立对齐本规范色值表。

### 差异语义色规范
- 使用**低饱和度柔和背景色**区分「新增 / 删除 / 修改 / 冲突」，配合精细的字符级高亮。
- **选中态与差异态解耦**：选中某行/某格时，差异高亮必须依然清晰可辨，严禁被选中背景色洗白或撞色。
- 所有正文文字与背景对比度目标 **≥ 4.5:1**。

---

## 3. 布局密度与屏占比（借鉴 Beyond Compare 5）

- **单行紧凑工具栏**：顶栏仅保留一行核心工具栏，常用操作（过滤/全显/差异/相同、上/下一个差异、合并方向、保存）平铺直达；低频设置收进菜单或对话框。
- **路径栏紧贴窗格**：左/右/基准路径框紧贴对应对比窗格顶部，清晰标识槽位归属。
- **差异缩略图条（Overview Bar）**：保留左侧/侧边全局差异概览条，一眼定位全文件差异分布。
- **4px 基准网格**：所有间距与内边距取 `4 / 8 / 12 / 16px`，对比工作页优先 `4 / 8px` 紧凑节奏。
- **小屏与 DPI 安全**：在 `1280×800` 及 `1920×1080@150%` 下，表头、日期、类型、状态栏、Tab 左首字**零截断**。

---

## 4. 面板、分割线与圆角（借鉴 Apple HIG）

- **Unified Panel + Hairline**：同类控件、列表行、设置项放在同一块面板内，用 **`1px` 极细分割线**分隔，不把每一行拆成带阴影的碎卡片。
- **层次靠明度差**：主界面通过 `bg.window` 与 `bg.surface` 的柔和色差区分层级；阴影仅用于悬浮弹窗、菜单和 `CmdPalette`。
- **统一圆角阶梯**（符合同心圆角 `inner = max(0, outer - padding)`）：
  - 表格选中行 / 菜单项：`4px`
  - 按钮 / 输入框 / 下拉框：`6px`
  - 工具栏分段器（Segmented Control）容器 / 搜索条：`8px`（既有 22px 过滤胶囊 `filterPill` 保持 `11px` 全圆角以兼容既有契约）
  - 弹窗 / 浮层（`CmdPalette`、`ToastWidget`）/ QML 首页卡片：`10px–12px`

---

## 5. 排版、图标与交互反馈

- **字体**：
  - UI 字体：遵循系统无衬线字体（Windows 下由 `configureApplicationFont` 统一配置）。
  - 对比正文 / Hex / 表格数字：等宽字体；**文件大小、行号、差异计数、偏移量等数字必须等宽对齐/右对齐**（对应 `tabular-nums`）。
  - 层级优先通过**字重（Regular / Medium / Semibold）和灰度**区分，避免乱改字号。
  - **DPI 字体单位**：Qt Widgets 全局 QSS 禁止对正文/状态栏/辅助提示硬编码 `px` 字号（避免 `150%` DPI 下不随系统缩放），统一继承应用字体或使用 `pt`；QML 主页正文取 `12px–13px`，最小辅助字号不低于 `11px`（淘汰 `10px` 过小字号）。
- **图标**：统一细线条线性风格（类 SF Symbols），工具栏图标默认单色随主题适配，仅在表达差异语义时使用低饱和强调色。
- **五态反馈**：所有可交互控件必须具备清晰的 `normal / hover / pressed / disabled / focus` 状态，过渡柔和克制。
- **文案**：面向用户的提示统一简洁自然中文，不泄露内部实现术语。

---

## 6. 落地与验收检查清单

- [ ] 新配色、语义状态色与圆角均收敛在 `apptheme` / `PreferencesBus` / QML `themeTokens`，无页面级硬编码散落色值或旧 Tailwind/Slate `QColor`。
- [ ] `apptheme` 样式表拆分与全部改动文件严守 `≤ 1,200` 行、`.h ≤ 300` 行及 7 大类聚合 `≤ 2,500` 行门禁红线，既有控件 `objectName` 与自动化测试契约零破坏。
- [ ] 浅色、深色双主题实窗检查：对比框屏占比高、顶栏紧凑、差异格高亮清晰、选中态不洗白。
- [ ] 每次实窗截屏与 `100%` / `150%` DPI 检查前均动态读取当前电脑真实物理屏幕与工作区尺寸，测试窗口最大物理尺寸绝不超过实测物理屏，核查表头、路径、Tab、状态栏、设置页无截断。
- [ ] 若改动核心对比页布局，按 `AGENTS.md` 与本机 Beyond Compare 5 同样本双边实窗对照。
