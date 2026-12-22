# Compare 对比大师 v7.3.0（构建号 `20261222_211000`）

> 里程碑主题：**全仓视觉统一、三层样式解耦与 Apple 风格重塑（BC5 骨架 + Apple 皮肤 · 全仓 395 生产文件 `<= 1,200` 行 · 187 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮归零 · `19/19` 守卫自检 · `68/68` 样式清单清零 · 0 业务内联 `setStyleSheet` · 0 裸 `Qt::BDiagPattern` · 0 门禁豁免）**

## 核心更新

1. **三层 UI 样式底座、Qt 6.8 平台收口与 `kit` / `shell` 清零（`v7.3.0-1` ~ `v7.3.0-2`）**：
   - 将 `apptheme.cpp` 按职责拆分为 `apptheme.cpp`（Token/调色盘/偏好）、`apptheme_qss.cpp`（全局 QSS）与 `apptheme_win.cpp`（Win32 DWM 帧），建立 `L1 Design Tokens → L2 语义角色属性 → L3 薄原语` 架构；
   - 新增单一入口 `apptheme::applyApplicationStyle(QApplication&)`（`main.cpp` 与 `BfcUiTestApp` 共用），统一 `Fusion` 样式、右键快捷键显示与 Qt 6.8 `colorScheme` 防递归同步；
   - 补齐 6 类基础控件 QSS（`QSlider` / `QCheckBox` / `QRadioButton` / `QTableCornerButton` / `QComboBox`/`QSpinBox` / `QTreeView::branch` / `QFrame` Hairline），新增 `ColorSwatchWidget` 自绘原语、`apptheme::missingHatchBrush(dark)`、`apptheme::bookmarkColor(dark)` 及顶层 `QDialog` 深色原生标题栏全局钩子；
   - 升级 `SmoothScroll`（高精度触控板 `pixelDelta()` + 帧率无关阻尼）与 `ResponsiveCommandBar`（真实子项宽度动态折叠）；为 `CmdPalette`/`ToastWidget` 补柔和阴影与轻量淡入动效；`SettingsDialog` 右侧分页接入无边框 `QScrollArea`；`CompareWindow` 主题切换经 `PreferencesBus` 广播全窗口并同步更新 `qApp->setStyleSheet(qss)`。
2. **QML 主页重塑与五大核心工作流对齐（`v7.3.0-3` ~ `v7.3.0-4`）**：
   - 4 个 QML 主页文件全量接入 `themeTokens` 单一真源，补齐 `QQuickWidget::setClearColor()` 防闪屏、键盘导航与零 Shader 轻动效（通过 `4/4 qmllint`）；
   - `text` / `folder` / `table` / `binary` / `image` 全量清理旧 Tailwind/Slate 色值、局部 `setStyleSheet`、硬编码 `Consolas` 与小屏/150% DPI 定高裁切隐患，补齐 `QSplitter::setChildrenCollapsible(false)` 与 `smoothscroll::install()`；
   - 重校深浅主/取消按钮与活跃标签文字至 WCAG AA（浅色 `accentFill=#0066D6`，`#FFFFFF` 对比度 `5.42:1`；深色 `#1C1C1E` on `#0A84FF` `4.66:1`）。
3. **四大专业查看器、三处核心 HTML 报告与对抗审计闭环（`v7.3.0-5`）**：
   - 4 个专业查看器（`Archive`/`Executable`/`Registry`/`Media`）统一切换 `missingHatchBrush(dark)`、动态 `QFontMetrics` 列宽与 HiDPI 封面缩放；
   - 修复实窗视觉 QA 捕获的 2 个真实 Archive P1：`TAR.GZ` 中目录项 `Source/` 先于子文件出现时错误停留在 `相同`（改为单一真源 `folderHasDiff` 聚合显示 `含差异`），以及 `1280×800` 下 `路径 / 目录` 列被挤压（改为 `Interactive` + `260..380` + 按需横向滚动条）；
   - `htmlreport2.cpp`、`commandline.cpp`、`binaryreport.cpp` 在严守 A5 无 UI 隔离前提下对齐 Apple 浅/深色 Token，并补全完整 `@media print` 浅色打印重置；
   - `scan_ui_styles.py` 实测业务模块 `setStyleSheet: 0`、`BDiagPattern: 0`、`FluentLabel: 0`、`ConsolasFont: 0`；`HexColor: 73`（仅位于 `apptheme.cpp`/`apptheme_qss.cpp`/`colorswatchwidget.cpp`）。
4. **L2 正式验证与门禁归零收官**：
   - `Source/cmake/legacy_guards.cmake` 两项 UI 棘轮（`UI_Inline_SetStyleSheet` 与 `UI_Raw_BDiagPattern`）正式下调至 **`0/0`**，并同步更新 `.github/workflows/ci.yml` SHA-256 校验值；
   - 通过空树清洁构建、`gate.ps1 -Mode Full`（`63/63` CTest、`4/4` QML、`22/22` 棘轮 `0/0`、`19/19` 自检、`68/68` 清单、`deferred: 0`）、语义 `RevertCheck`、clean-PATH `27/27` 畸形脏样本零崩溃、`20/20` 实窗启停压测（`avgWsMB=325.8`、`maxWsMB=380.4`、`maxCloseMs=270`）、`25/25` 真实样本 CLI 稳定性、浅/深双主题 `100%/150%` 实窗（含浅/深 HTML 与 `v7.3.0` 徽章、`左侧 A v`/`十六进制 v` 复拍）及 Beyond Compare 5 `/solo` 同屏双边对照。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.3.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录（213 个文件）运行 `Compare.exe`（请勿单独复制 `.exe`）。
