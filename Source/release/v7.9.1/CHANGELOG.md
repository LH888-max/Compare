# Compare 对比大师 v7.9.1 更新日志

构建号：`20261225_211800` · 发布日期：2026-12-25

## P0 缺陷修复
- 修复深色模式下三方文件夹合并表格行保留浅色背景导致白字不可读的问题（`FolderMergePage::applyPreferences()` 实时重刷）。
- 修复可执行/PE 比较首个分组标题在微软雅黑 Bold 字体下渲染缺字豆腐块 `▯` 的问题（升级为 `Qt::DecorationRole` 矢量 `ChevronRight`/`ChevronDown` 图标，并清理目录树 `U+2304` 字符）。
- 修复 `DropOverlay` 挂载于 `QSplitter` 导致 2 区 / 3 区拖拽引导浮层被吞噬不渲染的问题。
- 修复从主页点击当前已激活标签页无法切回工作流页面的问题（连接 `QTabBar::tabBarClicked`）。
- 修复焦点停留在路径输入框时关闭文本比较页可能触发 `editingFinished` 访问已析构 `edit_` 成员的 Use-After-Free 崩溃（`TextComparePage::~TextComparePage()` 前置断开子输入信号并守卫 `refreshEncodingLabels()`）。

## P1 / P2 视觉与交互精修
- 优化 `QProgressBar` 浅/深双主题填充与文字对比度（全区间 WCAG AAA），消除浅色 100% 蓝条黑字低对比度。
- 优化 `ResponsiveCommandBar` 在分屏窄栏下的自动折叠逻辑，并在 `ShellStatus` 统一采用 `ElidedStatusLabel` 自动省略长状态消息与指标。
- 提升暗色模式破坏性按钮/错误横幅（`dangerText`）、禁用态文本（`textDisabled`）、`BinaryReportDialog` 与 `TextRulePresetsDialog` 对比度。
- 通过 `AppleProxyStyle::styleHint(SH_DialogButtonLayout)` 统一全软件弹窗底栏按钮顺序为 `[取消] [主操作]`。
- 修复 `HomeSessionRail` 分组筛选芯片左右裁切、文件夹/表格 `SessionRulesDialog`（含 150% DPI）横向与纵向溢流、`SettingsDialog` 格式表 8/8 行截断与快捷键页标题字重、`ImageComparePage` 侧栏切换后视口偏右、`ArchiveComparePage` 列间距与 `ToastWidget` 遮挡查找栏等问题。
- 新增 `workflowux::setTabSequence` 同窗口守卫，消除 Qt `setTabOrder` 跨窗口警告；沉淀 `WindowTests::exhaustiveClickableUiAudit` 永久全表面自动化守卫。
