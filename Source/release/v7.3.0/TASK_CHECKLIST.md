# v7.3.0 L2 发布验收清单

- [x] v7.3.0-1: 盘点清单 `Source/cmake/inventory/v7.3.0_ui_styles.json`（最终 `68/68`、`deferred: 0`）；按职责拆 `apptheme`（`apptheme.cpp` / `apptheme_qss.cpp` / `apptheme_win.cpp`）；Qt 6.8 `applyApplicationStyle()`、6 类基础控件 QSS、`ColorSwatchWidget`、`missingHatchBrush()`、`SmoothScroll`、`ResponsiveCommandBar` 与 `kit` 清零
- [x] v7.3.0-2: 宿主壳层 `bfc_shell` 视觉统一、`themeTokens` 透传、`QQuickWidget::setClearColor()`、`IWorkflowPage::canRecompare()`、浮层阴影/轻量动效、`SettingsDialog` 滚动区与热切换广播
- [x] v7.3.0-3: 4 个 QML 主页全量接入 `themeTokens`、键盘导航与零 Shader 动效（`4/4 qmllint` 零警告）
- [x] v7.3.0-4: 五大核心工作流（`text`/`folder`/`table`/`binary`/`image`）清理局部 `setStyleSheet`/旧色板/定高裁切、`QSplitter::setChildrenCollapsible(false)` 与 `smoothscroll::install()`
- [x] v7.3.0-5: 四大查看器与三处无 UI 核心 HTML 报告（`htmlreport2`/`commandline`/`binaryreport`）对齐 Apple 浅/深色 Token 与 `@media print` 浅色重置；根治 2 个 Archive 真实 P1 并补齐无条件单测；完成独立对抗审计、两轮实窗 QA 与 Beyond Compare 5 `/solo` 同屏对照
- [x] L2 门禁归零与封包验收: `UI_Inline_SetStyleSheet` 与 `UI_Raw_BDiagPattern` 下调至 `0/0` 并同步 CI 哈希；空树清洁构建、`gate.ps1 -Mode Full`（`63/63` CTest、`395` 文件 `<=1200`、`187` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检）；`audit_install.ps1`（`213` 文件、`127,686,547` 字节）；clean-PATH `--cli-version`、`27/27` 畸形脏样本零崩溃、`20/20` 实窗启停（`maxCloseMs=270`, `stderr=empty`）、`7/7` 最终截图 QA PASS（含 `v7.3.0` 徽章、`左侧 A v`/`十六进制 v` 与 3 份浅色 HTML）、Inno Setup 封包、`FormalAudit` 与双远端同步
