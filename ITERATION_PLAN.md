# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-28 · 当前正式基线：**`v8.0.0`**（构建号 `20261228_074000`，Tag `v8.0.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：**先执行 `v8.0.1` 全局质量清零、全工作流对标 Beyond Compare 5 与丝滑体验封顶版**（彻底修通 `v8.0.0` 实机与全局 6 支柱体检暴露的安全、合规、滚屏/切主题卡顿、全局控件截断、外围系统入口、全仓人话与测试盲区），待单机/换机实体验达到无明显短板后，再进入 **`v8.1.0`** 中英双语、开源门面与自动化分发。
- **最高产品北极星**：**全面对标 Beyond Compare 5（BC5）用法、工具栏秩序、会话规则弹窗、全局默认边界、右键与 `F1` 离线帮助——只许向上优化超越，绝不降级**（完整保留结构化三方合并、50 万行 `TableTextArena`、`>64 MiB` `PagedTextPatch` 流式写盘、百 GB 流式二进制、5 万文件 0.32s 枚举与 Apple 浅/深皮肤等代差优势）。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”。
- **当前基线盘点（`v8.0.0` + 本地提交 `4b2feca`）**：
  - 核心算法与单帧 `O(visible)` 绘制引擎已达一线水准（二进制 `908 MiB/s`、文件夹 `15.7 万/s`、50 万行表格 `97.3 MiB / 0.065 ms/帧`、1.7 GB 文本 `18.4 MiB`、52 轮大标签零泄漏、全仓 `OVER_900_CPP = 0`）；
  - `4b2feca` 已修复 `Compare.iss` 升级时勾选框反勾与安装页黑话；其余 10 项 P0、19 项 P1、7 类 P2 与 5 条永久防漏规则统一纳入 **`v8.0.1`** 4-Batch 闭环清零。

---

## 2. 当前活跃迭代：`v8.0.1` — 全局质量清零 · BC5 体验对标 · 丝滑手感与测试防漏封顶版

> 推进节奏：基于 `main` 切出特性分支 `fix/v8.0.1`，按 Batch 1 → 2 → 3 → 4 顺序交付，每 Batch 验绿即小步提交；Batch 4 前置独立对抗复审（`0 P0 / 0 P1`）+ 全量门禁 + 真人装卸快检后合入发版。

### Batch 1 · 安全防线、开源合规、二进制加固与测试环境纯净隔离
- **安全清零（P0-1/2、P1-1/2/3/4）**：
  - 修复外部转换器 OS 命令注入（`Source/src/text/externalconverter.cpp`、`Source/ui/text/externalconverterdialog.cpp`：改用环境变量/安全参数传路径，去掉 `Get-Content '%s'` 拼接与 `cmd /c type "%s"` 注入模板）；
  - `.bfcconfig` 导入隔离（`Source/ui/kit/configbundle.cpp`、`Source/ui/shell/settingsintegrationpage.cpp`：导入的 `externalConverters` 默认强制禁用并弹窗警示用户逐条审核）；
  - 全局 `QToolTip::showText()` 不可信文件名/内容转义（`pairedresultview.cpp`、`pairedresultview_overview.cpp`、`folderwidgets.cpp`）；
  - XLSX / ODS / Office 文档真流式解压字节上限拦截（`xlsxzipreader.cpp`、`ods_table_adapter.cpp`、`xlsx_stream_reader.cpp`、`document_extractor.cpp`，消灭伪造 ZIP 头绕过与 8× 批次内存放大）；
  - Git 配置路径 POSIX Shell 元字符（`$` / `` ` `` / `"`）安全转义（`externaltoolconfig.cpp`）。
- **开源合规与成品二进制加固（P0-3、P1-12）**：
  - `Source/CMakeLists.txt`、`Source/tools/package_release.ps1`、`Source/installer/Compare.iss` 全部打包根目录 GPLv3 `LICENSE`；
  - MSVC 启用 `/guard:cf`、`/GUARD:CF`、`/CETCOMPAT`、`/Brepro`、`/PDBALTPATH:%_PDB%`、`/ffile-prefix-map`（验收 `Compare.exe` 零本机绝对路径/`CompareDev` 泄露）。
- **门禁与测试隔离修复（P1-13/14）**：
  - 全仓清理失效环境变量 `BFC_PORTABLE_CONFIG*`（`test_dpi_real_samples.ps1:361,446`、`test_perf_budgets.cpp:754`），统一改用生产真源 `COMPARE_CONFIG_FILE`，杜绝测试污染宿主机注册表；
  - 修正 `lint_diff.ps1` 先打印 `OK` 再跑 `audit_perf_hotpaths.py` 的顺序漏洞并新增本地 Markdown 死链检查；
  - 升级 `audit_install.ps1` 为成品总安检（自动校验 `LICENSE`、`CompareShellExt.dll` 依赖、`AppxManifest` PNG、`GUARD_CF` 与零本机路径泄露）。

### Batch 2 · 全局丝滑手感、通用控件 Bug 根治与 Windows 外围生命周期修通
- **全局控件与列宽 Bug（P0-7、P1-16/17/19）**：
  - 根治 `apptheme_qss.cpp:292-293` 导致的**全软件 `QComboBox` 下拉弹出菜单拦腰截断与误现 `▾` 滚动箭头**；
  - 消除 `QPushButton`/`QToolButton:focus` 鼠标点击后在全部 `SegmentedGroup`（如「系统/浅色/深色」「全部/差异/相同」「网格/摘要」）留下的双高亮焦点框，并修复 `QComboBox`/`QSpinBox` 聚焦 1px 抖动；
  - 放宽文件夹比较 `大小`/`修改时间` 及 `foldermergepage.cpp`、`registrycomparepage.cpp` 窄列宽，确保实机零省略（消灭 `129... KB` / `2026-12...8:16:44`）。
- **全仓流畅度与 UI `O(N)` 退化根治（P0-9/10、P1-19）**：
  - 统一将全仓大列表/大树/表格视图升为 **`QHeaderView::Fixed` / `setUniformRowHeights(true)` + `ScrollPerPixel` + 双栏 `smoothscroll::linkPair()`**（覆盖 `PairedResultView` 5 页、`TableGridView`、`ArchiveComparePage`、`FolderMergePage`、`FolderSyncPanel`、`StructuredTreePanel`、`StructuredMergePanel`、`BinaryReportDialog`）；
  - 清除 `foldersyncpanel.cpp` `ResizeToContents`、`textpatchdialog.cpp` `resizeColumnsToContents()`、`archivecomparepage_tree.cpp` / `structuredtreepanel_actions.cpp` 无上限 `expandAll()`，并将 `pairedresultview.cpp` `syncOverlay()` 移出 `paintEvent()`；
  - 根治「系统 / 浅色 / 深色」切换卡顿：`apptheme.cpp` 与 `comparewindow_events.cpp` 增加内部防重入守卫、同明暗零重刷（`setStyleSheet == 0`）、切明暗仅 1 遍全树更新并抑制中间重绘与异步写盘、消除 `textvisualhighlighter.cpp` / `textmergevisualcontroller_find.cpp` 同步 2×/4× 全篇 `rehighlight()` 风暴。
- **Windows 外围 7 大入口与生命周期闭环（P0-4/5/6、P1-5/6/7/8/9/10、P2-3/4/5）**：
  - Win11 `AppxManifest.xml` 补齐合规 `.png` Logo 资产（`Logo` / `Square150x150Logo` / `Square44x44Logo`）并随包安装；
  - `Compare.iss` 升级时若 `UninstallAllExisting` 失败则中止安装防止装出双副本，对 `CompareShellExt.dll` 启用 `restartreplace`，卸载同步清理 Sparse MSIX、`HKCU` 右键与 `selectedLeftPath`；设置页卸载右键感知 `HKLM`/`HKCU` 作用域；
  - `externaltoolconfig.cpp` `git difftool` 强制带 `--new-window` 防临时文件提前被删；`windowdroprouter.cpp` 支持任意后台标签忙碌时仍可响应 IPC 新开标签，兼容 VS Code 单文件/拖单文件与 SVN 5/7 参数；`main.cpp` 唤醒窗口保留最大化态；`settingsintegrationpage.cpp` 修复无 `pwsh` 时 PowerShell 5.1 CP936 乱码；`settingsstore.cpp` 检测只读便携目录并提示；`crashdump`/`diagnosticreport` 增加崩溃恢复引导、多标签防丢恢复并移除内部 QA 压测模板；补齐二进制保存快照防线、清理死函数 `writeAutoBinarySessionState()`、复用 `revealInExplorer()` 与归档中间目录规范校验。

### Batch 3 · 全工作流工具栏、会话规则与全局设置 100% 对标 BC5 + 全软件说人话通扫
- **全工作流工具栏 BC5 减负（P0-8）**：精简文件夹、表格等 16–22 项拥挤工具栏为 BC5 式高频核心栏，低频项规整入菜单/「更多」，保留全部高级功能零降级。
- **全部 9 个 `SessionRulesDialog` 严格按 [PERFORMANCE_AND_UX_CONTRACT.md §5](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) 重整（P0-8、P1-18）**：
  - **彻底从 UI 砍光全部底层引擎参数**（二进制 `块 MB`/差异上限、表格排序内存/前瞻/单记录字节/最大差异、文本 `上限与性能`、注册表外部排序与临时缓存等全部后台自动最优适配）；
  - **文本重要度与替换升级为 BC5 同款可视化交互**：语法勾选清单 + 可视化「查找 → 替换」表格，淘汰单行手写 `;` 正则与 `foo=>bar` 微语法及“孤立行重要”等黑话；
  - 全工作流规则弹窗统一保留“仅用于当前视图 / 同时设为以后默认”且默认即最优。
- **全软件 100% 用户可见界面说人话通扫（P2-1）**：覆盖安装器、`shell_ext`、顶栏菜单、`Ctrl+K`、全部 12 页、设置 6 页签、全部规则与二级弹窗、Toast/报错及 `Source/src/` 核心用户报错，清零 `IExplorerCommand`、`Sparse MSIX`、`BIFF8`、`原位写回`、`兜底视图`、`两项直比` 等开发者黑话，统一品牌称呼。
- **未来多语言（i18n）零返工架构护栏（只打地基、本版不做英文翻译）**：
  - 拆除 3 处“拿中文文案判逻辑/存配置”的架构地雷：`executablecomparepage_model.cpp:24-32`（PE 分组改 `enum class`）、`foldercomparepage_run.cpp:513`（改布尔状态而非读 `toolTip().startsWith(...)`）、`settingsstore.cpp:591` & `comparewindow_sessions.cpp:208`（默认会话目录持久化用稳定空串/英文键，仅展示层显示“默认”）；
  - 收口统一薄翻译转发入口（底层走 `QCoreApplication::translate`，纯中文零 `.qm` 时零开销原样返回中文），新改文案一律用 `.arg()` 整句占位符（杜绝 `+` 拼接碎片）；`shell_ext` 文案表集中管理并预留 `Compare.iss` / 主程序 / 右键共享的单一语言配置键（默认 `zh_CN`，暂不暴露切换 UI）。

### Batch 4 · 仿 BC5 离线 `F1` 帮助中心 + 永久防漏守卫 + 对抗复审与 `v8.0.1` 签收
- **仿 BC5 独立离线帮助中心（P1-11/19）**：升级 `Source/ui/shell/helpdialog.cpp` 为单实例非模态独立窗口（可与主窗口并排操作、左 8 章节目录+搜索、右离线自适应浅/深 HTML、`F1` 按当前工作流上下文直达章节），并在「关于与开源许可」完整展示 GPLv3、Qt LGPLv3 与全部 12 个静态开源库声明。
- **永久补齐本次测试盲区（5 条新规则 + `<1.5s` 新门禁，P1-15）**：
  - `audit_perf_hotpaths.py` 新增 5 条永久机审规则（见 `PERFORMANCE_AND_UX_CONTRACT.md §3` #15–#19），封死滚屏模式退化、UI 暴露底层引擎参数、切主题重入、未转义富文本 Tooltip 与大视图 `ResizeToContents`；
  - `test_perf_budgets` 新增多标签切换主题硬预算（同明暗 `setStyleSheet == 0` 且 `< 15ms`、跨明暗 `setStyleSheet == 1` 且 `< 120ms`）；
  - `test_ux_contracts` 新增动态弹出层与列宽零省略守卫（真实调用 `showPopup()` 巡检全部规则弹窗 `QComboBox` 零截断零滚动箭头、`SegmentedGroup` 零双焦点框、文件夹列宽零省略）；
  - 补齐安全对抗单测（命令注入/ZIP 炸弹/Tooltip XSS/配置隔离）、Git/VS Code/SVN 启动参数真闭环单测、双进程 `SingleInstanceIpc` / 便携子进程 / PS 5.1 编码回归；修复 `README.md` 死链、`THIRD_PARTY_NOTICES.md` 过时 Qt 模块声明，清理 `Final_Releases/` 陈年旧包。
- **L2 签收发布**：前置独立对抗复审（`0 P0 / 0 P1`）→ `check_refactor_ledger.ps1 -Mode All` → 完整 L2 门禁 + 清洁构建 + `audit_install.ps1` → 3 分钟真人覆盖装/右键/升级/卸载快检 → 发版 `v8.0.1`。

---

## 3. 下一里程碑：`v8.1.0` — 开源公开发布准备版（`v8.0.1` 完成后启动）

- **Batch 1 · 中英双语 i18n（基于 `v8.0.1` 预埋架构一次性切换）**：`Compare.iss` 开放安装语言选择并自动写入共享语言键，主程序/`CompareShellExt.dll`/`F1` 帮助中心按统一键联动，通过 `lupdate` 一键导出 `.ts`/`.qm` + 静态中文防漏扫脚本，扩展 4 窗热切换 DPI Harness 覆盖 **中/英 × 100%/150% DPI × 浅/深色** 零截断；
- **Batch 2 · 产品级开源门面**：基于 150% DPI 真实样本生成高颜值图集（浅/深双拼主图 + 核心工作流截图），重写面向外部用户的中/英 README、竞品对比表与 SmartScreen 说明；
- **Batch 3 · 自动化发包与分发**：补齐 `.github/ISSUE_TEMPLATE/`、`.github/workflows/release.yml`（Tag 自动产安装包 + 便携 ZIP + `SHA256SUMS.txt`）与 Winget / Scoop 清单。

---

## 4. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v8.0.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版，更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
