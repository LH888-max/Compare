# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2027-01-02 · 当前正式基线：**`v9.3.0`**（构建号 `20270102_150000`，Tag `v9.3.0`）· 下期候选规划：**`v9.4.0+` 候选池（待启动）**
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、战略决策与推进纪律

- **定位与开源协议**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS）；坚持 **GPLv3 开源免费**，守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 轻量本体。
- **对标 BC5 与“全软件说人话”契约（学骨不学皮、超而不降）**：
  - **严格 Clean-Room**：严禁对 Beyond Compare 5 进行任何逆向工程（禁 REA），严禁逐字抄袭 BC5 文案/帮助/图标；仅对标其公开文档、功能心智、默认行为与快捷键肌肉记忆。
  - **100% 对齐 BC5 的“骨”**：核心功能闭环、默认规则、快捷键（`F7/F8`、`Ctrl+L/R`、`F5` 等）、会话规则「仅当前视图 / 同步为以后默认」、文件夹规则继承、安全默认同步、单侧只读锁、实时监听与表格内联差异。
  - **100% 说人话 + Apple 审美的“皮与魂”**：全软件所有用户可见文案（含安装器、右键、菜单、工具栏、规则弹窗、设置、状态栏、Toast 与三段式报错「发生了什么 + 原因 + 下一步操作」）杜绝开发者黑话与 BC5 晦涩老术语（如 `Orphans` → 「仅单侧存在」、`Touch` → 「统一修改时间」、`ROI` → 「仅比较选中区域」）；底层引擎参数全自动适配；产品表面 100% Apple HIG，系统原生领地（`QFileDialog`、Win11 右键菜单、UAC、右上角三键、虚拟表格 `▸/▾`）尊重 Windows 习惯。
- **技术选型边界**：重格式解析/压缩/算法优先静态集成成熟开源库（仓内已有 `xdiff`/`xxHash`/`QXlsx`/`libxls`/`SQLite`/`yyjson`/`ryml`/`toml++`/`lexbor`/`libarchive`/`TagLib`/`QHexEdit2`）；UI 交互与系统原生集成精简自研；**`v9.3.0` 零新增三方库**。
- **无存量用户红利（仅限本次 `v9.3.0` Batch 0）**：当前尚未有外部存量用户，允许趁早彻底删除历史兼容层与迁移夹具，轻装前进。
- **`vX.Y.Z` 版本号升位硬规则**：主版本 `X` 仅用于核心范式换代或协议不兼容大跃迁；次版本 `Y` 用于含金量达标的功能/体验跃迁并触发 1 次 L2；补丁号 `Z` 用于零新主功能修复与内部重构。
- **反盲区与防返工纪律**：
  1. **同类全仓盘点再动手**：修 1 处 UI/样式/文案/主题问题先全仓扫同类，从 `bfc_ui_kit` 单一真源根治；
  2. **架构防旁路与零死工具**：新原语当批接入全目标页，禁零调用死工具，下沉 `audit_perf_hotpaths.py` 与运行时契约矩阵；
  3. **独立弹窗必出实窗图审图**：所有弹窗、主题切换与双语布局纳入真 DPI 实窗截图巡检；
  4. **单批推进、增量编测、单次 L2**：建议每 Batch 独立新会话，开发期用 `pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact`，严禁私改 SHA-256 受保护门禁，严守 `.cpp ≤ 1,050`（`900–950` 提前拆）与 `.h ≤ 300`。

---

## 2. 已签收迭代：`v9.3.0` — 商业级体验跃迁（瘦身 × 全链路零破窗 × 人话 × BC5 高频闭环）

> 状态：**已签收发布（`v9.3.0` · 构建号 `20270102_150000` · Tag `v9.3.0`）** · Batch 0–3 全量交付、独立对抗审查清零 4 P0 / 7 P1 复审 PASS、清洁 L2 全门禁与正式包全量验证全绿。

### Batch 0 · 架构减法与历史包袱清零（预计 1–2 天，先行轻装上阵）
- [x] **移除旧版静态右键菜单与 `--shell-*` 兼容链路（~380 行，现行 COM `CompareShellExt.dll` 已完全替代）**：
  - 删除 `Source/src/platform/explorerintegration.{h,cpp}`（同步 `Source/src/CMakeLists.txt`）与 `Source/tests/t1_core/explorer_integration_tests/test_explorerintegration.cpp`（同步 `Source/tests/CMakeLists.txt`）；
  - 清理 `Source/compare_app/main.cpp` 与 `compare_com_main.cpp` 中 `hasExplorerOption` / `explorerintegration` / `kShellPairMutexName` 分支（保留 `CompareWindow::openExplorerComparison`；移除 `test_cli_process.cpp` `--shell-select-left` 用例）；
  - 删除仅为其服务的 `settingsstore::KeyValueStore` / `SettingsKeyValueStore`（`settingsstore.{h,cpp}`）与 `appidentity.h` 旧互斥量常量；
  - 清理 `Source/installer/Compare.iss`（须保留 UTF-8 BOM）与 `Source/tools/manage_explorer_integration.ps1`（同步 `test_explorer_integration.ps1`）的 6 条旧静态动词清理项与旧扁平键（**保留**现行 COM 用的 `HKCU\Software\LiHao\Compare\explorer` `selectedLeftPath`）。
- [x] **移除历史版本配置迁移夹具与旧兼容分支（~370 行 / 9 文件）**：
  - 删除 `Source/tests/t1_core/session_tests/test_config_migration.cpp` + `fixtures/migration/` 下 8 个冻结文件（同步 `Source/tests/CMakeLists.txt`、`test_workflow_maturity_contracts.cpp`）；
  - 删除 `Source/src/core/settingsstore.cpp:603` 旧中文 `"默认"` 持久化标签迁移分支；
  - 移除 `Source/src/binary/binarypatch.cpp` v1 兼容分支（仅认 `formatVersion == 2`，同步 `test_binarypatch.cpp`）。
- [x] **移除 UI 隐藏兼容镜像与冗余 QSS**：
  - 删除 `TextDetailBar` 背后隐藏的 `leftDetail`/`rightDetail`/`textDetailAlignView`（`textcomparewidgets_builders.cpp`、`textvisualhighlighter.cpp`、`textcomparepage.cpp`、`apptheme_qss.cpp`；迁移 `test_textcomparepage.cpp`、`test_textcomparepage_advanced.cpp`）；
  - 删除 `HexInspectorBar` 隐藏镜像 `valuesLabel_` / `hexInspectorValues`（`hexinspectorbar.cpp`；迁移 `test_binarycomparepage.cpp` 3 处）；
  - 收敛 `apptheme_qss.cpp` 4 重主按钮选择器为单一 `[primaryAction="true"]`（同步 ~8 处 UI 与 `test_comparewindow.cpp`），删除 2 条死 QSS（`textLineDetail`、`dialogTitle`）。
- [x] **清零 100% 零调用死符号与工作树陈旧归档**：
  - 删除 15 个零调用函数/常量（`tabsessionstore`、`settingsstore`、`helpdialog`、`windowmenuactionbinder`、`startupprofiler`、`textalignmap`、`foldercomparer`、`folderscancache`、`tabletextarena`、`pagedtextpatch`、`i18n`）、9 个不可达 SVG 图标别名（`apptheme_icons.cpp`）、14 组死 `setProperty`；将 15 个仅本 `.cpp` 调用的过宽公开 API（含 `workflowux.h:createSessionMenuBar()`）收紧至内部实现；
  - 删除 `Final_Releases/v9.1.0_20261231_113300/`（-106 MB）与 `Source/release/v9.1.0/`；核验 `gate.ps1:182` 后删除 3 份已归零历史账单 `Source/cmake/inventory/{qsavefile_core_debt,shell_concrete_refs,v7.3.0_ui_styles}.json`（**严禁删** `REFACTOR_LEDGER.json`、`PERF_UX_LEDGER.json`、`_real_samples/`）。
- [x] **Batch 0 验收**：`dev.ps1 -Affected -Compact`、`lint_diff.ps1`、`check_refactor_ledger.ps1 -Mode All`、`audit_perf_hotpaths.py` 全绿。

### Batch 1 · 商业门面、安装器、深浅色、双语与「全软件说人话」零破窗清零
- [x] **安装器零前置弹窗现代精简（Inno Setup 方案 A，`.iss`/`.isl` 保持 UTF-8 BOM）**：
  - `Source/installer/Compare.iss` 启用 `ShowLanguageDialog=no`、`PrivilegesRequiredOverridesAllowed=commandline`，修正英文环境下 `AppName`/`AppPublisher`/`UninstallDisplayName` 双语显示，清理失效的 `UpdateReadyMemo` 错配，卸载增加「保留 / 同时清除用户设置与会话」勾选；
  - `Source/shell_ext/AppxManifest.xml` 补齐 `en-US` 多语言资源与本地化展示名。
- [x] **UI 视觉破窗全仓清零**：
  - 一次性修正全仓 22 处失效样式属性（6 处 `secondaryText` → `role="mutedHint"`、7 处裸布尔 `mutedHint` → `role="mutedHint"`、1 处 `accentAction` → `primaryAction=true`、2 处 `role="surfaceCard"` → `unifiedGroup=true` 并移除 `StyledPanel`、清理 5 处 `statusPill` 与 1 处 `paneMeta`）；
  - 为 `ApplePrintPreviewDialog` 增加右侧 Apple 打印 Inspector（打印机、份数、页码、纸张、边距），彻底消灭深色模式下炸出的纯白 Win7 原生打印/页面设置窗（底部保留「系统驱动属性…」兜底）；
  - 重构 3 个裸内联弹窗（`foldercomparepage_actions.cpp` 2 处、`texteditcontroller.cpp` 1 处）对齐 Apple 弹窗规范；替换最后 3 处裸 `QCheckBox`（`sessionfolderrulesdialog.cpp`、`sessionscriptexportdialog.cpp`、`folderfindinfilespanel.cpp`）为 `ToggleSwitch`；`apptheme_dialogs.cpp` 补 `QDoubleSpinBox` `28px` 高度；替换字符 `"×"` / `"★ "` 为线性矢量图标；
  - 升级 `ToastWidget` 支持自动换行（消除 `460px` 单行硬截断），并将崩溃恢复、便携只读等关键告警升格为不互相覆盖的持久化页内横幅（接入 `crashdump` 恢复指引）。
- [x] **白天 / 黑夜 / 跟随系统动态切换根治**：
  - 给 `ExternalChangeBanner`、`CmdPalette`、`DiffOverviewWidget`（`laneCache_` 纳入 `AccentMode` / `diffPalette` 且解除外部传色锁死）、`RowDifferenceOverview`、隐藏标签页、`SplitSessionView`、`TableEditController` 详情树补齐 `PaletteChange` / `PreferencesBus` 动态刷新；
  - 监听 Win32 `WM_DWMCOLORIZATIONCOLORCHANGED`，切回 `Mode::System` 强制失效系统暗色缓存，消除主窗口深色模式首帧闪白，并确保 `applyApplicationStyle` 早于任何启动报错框。
- [x] **中英文体验收口与「全软件说人话」审计**：
  - `Source/src/core/i18n.h` 将 `kDefaultLanguage` 改为 `"auto"`（跟随系统语言）；
  - 清零 6 处全角中文标点泄露（`externalchangebanner.cpp`、`printbus.cpp`、`settingsdialog_persistence.cpp`、`tablegridview_interaction.cpp`、`commandline_reports.cpp`）、字符串拼接缺空格（`homepagewidget.cpp` 等）、`BINARY_FILE_COMPARER_AUTHOR` 宏漏翻、`commandline.cpp:525` `.ts` 换行错配及过窄固定宽度控件；`manage_explorer_integration.ps1` 接入双语输出；修复导入配置错误提示的外部转换器路径；
  - 全仓通筛用户可见文案（菜单/工具栏/规则弹窗/设置/状态栏/Toast/报错/安装器），统一消灭开发者黑话与 BC5 晦涩老术语，落地「发生了什么 + 原因 + 下一步操作」三段式人话报错。
- [x] **数据安全防呆与首次上手心流**：
  - **P0 防误删**：`TableComparePage::deleteGridRow` 补齐二次确认弹窗（默认焦点「取消」）；
  - 右键「选择左侧」增加明确轻量通知反馈（告别静默退出）；
  - 首次启动提供 1 屏极简可选引导（外观/语言 + 右键/Git 一键集成），精简无保存会话时的首页视觉噪音（含“继承规则 / 独立规则”新手人话引导）。
- [x] **Batch 1 验收**：`dev.ps1 -Affected -Compact` + `test_dpi_real_samples.ps1 -Quick`（覆审中/英 × 浅/深 × 100%/150% DPI 实窗图）+ `sync_i18n.py --check`。

### Batch 2 · 高频核心工作流 BC5 体验断点补齐（防单文件超 1,050 行，独立拆模块）
- [x] **统一实时文件/目录变动监听底座（`FileWatchService`，`bfc_execution` / `bfc_io`）**：
  - 基于 Win32 `ReadDirectoryChangesW` + `OVERLAPPED` + 防抖封装轻量监听服务（目录树仅占 1 句柄、空闲 0% CPU、关标签确定释放）；
  - 接入文本、表格、二进制、图像与 **文件夹对比页** 的 `ExternalChangeBanner`，支持「有未保存改动时横幅提醒 / 未修改时可选自动静默重载」双模式。
- [x] **表格比较商业级体验升级**：
  - 改格/删行/增行全部改为**内存脏缓冲 + 标签 `•` 未保存标记 + `Ctrl+S` 批量原子写盘 + 完整 `Ctrl+Z/Y`（含行删改撤销）**，关闭/重比/切文件走统一三选一脏态守护；
  - `TableCellDelegate` 与底部单元格详情栏复用 `compareInlineText` 实现格内字符级差异高亮；
  - `TableGridView` 支持点击列头排序（保持 `O(visible)` 虚拟化与大表流畅度）。
- [x] **单侧只读锁 + 文本 / 二进制 / 图像高频微操**：
  - 文本、三方文本合并、二进制路径栏新增「单侧只读锁」（防误改基线文件，状态清晰直观）；
  - `TextMergePage` 接入底部 `TextDetailBar`；文本新增可视化书签列表/快速跳转浮层；
  - `HexSearchBar` 补齐 **UTF-16LE / UTF-16BE / 忽略大小写 / 双侧查找**，`HexInspectorBar` 补 `u64` / `FILETIME` / `GUID`；
  - 图像对比新增交互式 **「仅比较选中区域 / 忽略遮罩」** 与异尺寸自适应缩放对比（注意 `imagecomparepage.cpp` 949 行、`imageviewportcontroller.cpp` 972 行，新增逻辑必须拆独立控制器文件）。
- [x] **Batch 2 验收**：新增全套真实边界与对抗回归测试（含监听句柄释放、表格脏缓冲撤销与原子写盘、只读锁拦截、UTF-16 搜索、图像区域遮罩），通过 `dev.ps1 -Affected -Compact` + `audit_perf_hotpaths.py`。

### Batch 3 · 唯一 1 次横切收口 + 独立对抗复审 + `v9.3.0` L2 清洁发版
- [x] 双语 `.ts` 全量同步润色（`python Source/tools/sync_i18n.py --check`）+ 同步更新离线 `F1` 帮助文档、`CODE_MAP.md` 与 `TOOLS_GUIDE.md`。
- [x] **强制前置独立对抗审查（[AGENTS.md §1.6](AGENTS.md)）**：代码质量 + 双主题 × 双语 × 100%/150% DPI 实窗（含独立弹窗与打印 Inspector）双路核验全部目标真实闭环且 **0 P0 / 0 P1**。
- [x] `bump_version.ps1 -Version v9.3.0` → `check_refactor_ledger.ps1 -Mode All` + `audit_perf_hotpaths.py` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck`。
- [x] `clean_workspace.ps1` → 清洁构建、安检、封包、静默安装/升级/卸载 E2E → 归档 `.pdb` → 运行时全量验证（`test_real_samples.ps1 -Full -CleanPath` & `-Large` + `test_dpi_real_samples.ps1 -Full`）→ 更新文档与基线 → `clean_workspace.ps1` → 合并 `main`、打 Tag `v9.3.0`、推送双远端。

### 顺延至 `v9.4.0+` 候选池（本版严控范围，不摊大饼）
- 独立「文件格式与自定义语法规则」管理器（自定义正则忽略元素、按格式绑定默认编码/Tab/转换器）；
- 文件夹可自定义显示列（CRC32 / NTFS 属性 / PE 版本 / 创建时间）、按侧时区偏移（±N 小时）与自定义同步规则矩阵；
- `FolderMergePage` & `RegistryComparePage` 升级层级树视图；
- `@script.txt` 支持 `load "<已保存会话>"` 与 `select/copy/delete`；
- Authenticode 正式代码签名证书接入与纯手动零遥测“检查更新”入口。

---

## 3. 已签收基线与历史索引

- **最新已签收里程碑：`v9.3.0`**（2027-01-02 · 构建号 `20270102_150000` · Tag `v9.3.0`）：完成架构减法与历史包袱清零、全链路视觉零破窗/深浅色动态切换/默认跟随系统语言与全软件说人话/首次极简非模态引导/卸载清理选项、Win32 `ReadDirectoryChangesW`+IOCP 实时文件与目录变动监听双模式重载、表格内存脏缓冲/`Ctrl+S` CSV+XLSX 批量原子写盘/行删改撤回/格内字符级差异高亮/虚拟列头排序、文本/三方合并/二进制共享单侧只读锁、文本可视化书签浮层、`HexSearchBar` UTF-16/忽略大小写/两侧 A+B 查找与 `u64`/`FILETIME`/`GUID` 检视器、图像「仅比选区/忽略遮罩/异尺寸缩放对齐」、独立对抗审查清零 4 P0 / 7 P1 复审 PASS 及全量 L2 清洁发版与实机验证。
- 更早历史里程碑（`v5.07–v9.2.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md) 与 [CHANGELOG.md](CHANGELOG.md)；工作树仅保留最近版本归档，历史版本由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
