# Compare 对比大师 v7.4.0（构建号 `20261223_000500`）

> 里程碑主题：**深度 Apple UI 视觉与交互重塑（BC5 高效骨架 × 一眼可见的 Apple 设计语言 · 全仓 401 生产文件 `<= 1,200` 行 · `190/190` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 守卫自检 · `63/63` CTest · `4/4` QmlLint · 0 业务内联 `setStyleSheet` · 0 裸 `Qt::BDiagPattern` · 0 `QGroupBox` · 0 `Qt::RightArrow`）**

## 核心更新

1. **Apple 视觉基座、3 大 L3 原语、SF Symbols 图标重绘与顶栏/QSS 重塑（`v7.4.0-1`）**：
   - `apptheme::Tokens` 新增 `sidebar`（浅 `#F1F1F4` / 深 `#222225`）、`segmentedTrack`、`edgeLight` 与 `edgeShadow` 并透传至 QML `themeTokens`；`workflowux::configureApplicationFont()` 优先 `Segoe UI Variable Text` + `Microsoft YaHei UI` 中文回退；
   - 新增 3 个零破坏 L3 原语并登记 `Source/CMakeLists.txt`：`ToggleSwitch`（继承 `QCheckBox`，胶囊开关 + 滑块动效）、`SegmentedGroup`（凹槽滑块容器，包裹现有按钮零改 `objectName`，析构期 `destroying_` 防 UAF）、`EmptyStateOverlay`；
   - `TitleBar` 升级 `42px` 一体化顶栏 + 悬浮圆角胶囊 Tab（废除折耳与顶部 `2px` 蓝杠）+ 胶囊搜索入口；`apptheme_qss.cpp` 修正 `QWidget QToolButton` 与 `ResponsiveCommandBar QToolButton` 同优先级覆盖问题，实现全工具栏无边框透明按钮 + 分组细竖线；扁平 `QHeaderView::section`（`surface` 底色无竖线）、去除 `PairedResultView` Fluent `3px` 左侧蓝条、精炼 `RowDifferenceOverview`/`DiffOverviewWidget` 至 `15–16px`；
   - `apptheme_icons.cpp` 全量重绘 50 枚 `1.5px` SF Symbols 风格圆头 SVG 图标（含 `ChevronRight`/`ChevronDown`）；`ResponsiveCommandBar::addWidget` 计入 `SegmentedGroup` 宽度防止按钮裁切。
2. **Spotlight 命令面板、macOS 系统设置、现代帮助与全仓弹窗统一（`v7.4.0-2`）**：
   - `CmdPalette` 新增 `SpotlightItemDelegate`（大号无内框顶搜、`Esc` 徽章、左图标/标题/分类胶囊/右等宽 `keyCap`、实心 Apple 蓝选中行）；
   - `SettingsDialog` 重塑为 macOS 系统设置（独立灰底 `#settingsNav` + 组外 `groupHeader` + 纯白/深灰 `unifiedGroup` 分组盒 + `ToggleSwitch` + 视觉主题/强调色分段器双向同步底层既有 `settingsThemeMode`/`settingsAccentMode`）；
   - `HelpDialog` 升级左侧极简灰导航 + 现代 Apple 文档排版（修复 `%3`/`%9` CSS 模板，正文 `canvas` 与卡片表格 `surface` 分层零警告）；彻底清零全仓 `QGroupBox` 控件并移除死 CSS，统一全部 7 个业务弹窗。
3. **QML 会话主页深度重塑（`v7.4.0-3`）**：
   - 4 个 QML 文件确立 macOS 明暗反转层次（`sidebar` 灰侧栏 + `surface` 纯净画布），移除侧栏 `3px` Fluent 蓝条；
   - 去掉 12 色彩虹方框墙：4 张核心高频卡统一克制 Apple 蓝体系（优化副标题避免两字孤行），8 个次要工具收拢进 Unified `4×2` 细分割线面板（`>= 580` 断点确保 `1380×860 @ 150%` 一屏完整呈现无裁切）；通过 `4/4 qmllint` 零警告。
4. **五大核心工作流与四大专业查看器全面对齐（`v7.4.0-4` ~ `v7.4.0-5`）**：
   - 全 11 类工作流接入 `SegmentedGroup`、`workflowux::setDisclosureButton`（清零全部 7 处原生 `Qt::RightArrow`）；统一蓝色 `A` / 中性灰 `B` 紧凑徽章（修正二进制双蓝与表格/归档/图像冗长标签）；图像侧板轻量化为 `appleInspector`；隐藏归档默认平铺视图下多余的 `archiveTreeActionBar`；文本窗格时间补齐秒级显示（`HH:mm:ss`）；修复表格 `sourceInfoLabel` `stretchFactor(1)` 兼顾宽屏全显与窄屏零截断；
   - 严守行数红线：`textcomparedialog.cpp=1199`（净 `0`）、`textmergedialog.cpp=1181`（净 `-2`）、`textcomparewidgets.cpp=1177`（净 `0`）。
5. **L2 验收、视觉 QA 与正式封包**：
   - `gate.ps1 -Mode Full -OffscreenTests` 通过（`63/63` CTest、`4/4` QmlLint、`19/19` 自检、`22/22` 棘轮 `0/0`、`401` 文件 `<=1200`、`190/190` 头文件 `<=300`、`7` 大类 `<=2500`、`Tests_QtAssertion_Floor=3306>=2847`、`Tests_RequireAssertion_Floor=2353>=1674`）；
   - `RevertCheck` 验证回滚 `apptheme_qss.cpp` 至 `HEAD` 后 `test_apptheme_kit` 必红（`revertedExitCode=8`）、恢复后复绿（`restoredExitCode=0`）；
   - 空树清洁构建 + `audit_install.ps1`（`213` 文件、`127,749,523` 字节、`26` 直接依赖、`20` app-local 依赖、`references=excluded`）；
   - clean-PATH `--cli-version` 返回 `v7.4.0 20261223_000500`、`00_malformed_edge/` `27/27` 畸形脏样本零崩溃、`25` 轮真实样本实窗启停压测（`avgWsMB=258.9`、`maxWsMB=309.5`、`maxCloseMs=210`、`stderrNonEmpty=0`）；
   - 动态 `PerMonitorV2`（`2560×1440`、`WorkingArea=2560×1368`、`NativeDPI=96`）三轮浅/深双主题实窗截图独立审计 PASS 与 Beyond Compare 5 双边对照通过；并核实 `exif_orient1_normal.jpg` vs `exif_orient6_rot90.jpg` 差异图 `95.31%` 与 PIL EXIF 校正后逐像素真值（`2,058,629 / 2,160,000`）完全一致。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.4.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录（213 个文件）运行 `Compare.exe`（请勿单独复制 `.exe`）。
