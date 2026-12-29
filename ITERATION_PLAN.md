# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-29 · 当前正式基线：**`v9.0.0`**（构建号 `20261229_114745`，Tag `v9.0.0`）· 下期活跃版本：**`v9.1.0`**（分支 `feat/v9.1.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、版本号升位硬规则与推进纪律

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **最高产品北极星**：**全面对标 Beyond Compare 5（BC5）用法、工具栏秩序、会话规则弹窗、全局默认边界、右键与 `F1` 离线帮助——只许向上优化超越，绝不降级**；视觉表面 100% 统一 Apple 设计语言（零 Qt/Windows 原生穿帮）。
- **`vX.Y.Z` 版本号升位硬规则（严禁拍脑袋跳号）**：
  - **主版本 `X`（`vX.0.0`）**：必须满足其一——① 核心引擎/存储/架构范式换代；② 产品形态大跨步（如全链路双语 + 开源公开发布）；③ 会话/配置/CLI 协议不兼容变更。**禁止**仅因任务量多或 UI 打磨就硬升 `X`。
  - **次版本 `Y`（`vX.Y.0`）**：向后兼容（100% 兼容 `vX.*` 会话/配置/CLI）的新增功能、重度微操体验跃迁或全表面视觉升级，含金量足以触发 1 次完整 L2 发版。
  - **补丁号 `Z`（`vX.Y.Z`）**：零新主功能的缺陷修复、安全加固、视觉瑕疵修补、紧急热修或纯内部重构。
- **反盲区与防返工纪律（`v9.1.0+` 永久执行）**：
  1. **同类全仓盘点再动手**：每发现 1 处 UI/交互问题，必须先全仓扫同类控件/同类弹窗/同类 QSS 规则，从 `bfc_ui_kit` 单一真源根治，禁止单点打补丁；
  2. **独立弹窗必出实窗图审图**：`HelpDialog`、`SettingsDialog`、规则弹窗、`ApplePrintPreviewDialog`、`QMessageBox`/`QInputDialog`/`AppleColorDialog` 必须纳入实窗截图视觉巡检，严禁只信离屏 `auditWidgetTree`；
  3. **高含金量单次 L2**：遵循 [AGENTS.md §1.7](AGENTS.md)，先建新功能（Batch 1–2）→ 再全仓统一 Apple 视觉（Batch 3–4）→ 再 1 次性双语/帮助/防复发测试（Batch 5）→ 最后只跑 1 次双路独立对抗复审 + 1 次 L2 清洁发版（Batch 6）；开发期仅跑受影响增量 `dev.ps1 -Targets`。

---

## 2. 活跃规划里程碑：`v9.1.0` — 全表面 100% Apple 视觉统一 × BC5 纯本地重度微操封顶版

> 状态：**待启动（分支 `feat/v9.1.0`）** · 按依赖顺序 6 批推进，全程零返工、单次 L2 签收。

### Batch 1 · 文本与三方合并“BC5 重度微操”封顶
- [ ] **交互式底部 `Text Details` 字符对齐面板**：替换当前截断静态 `QLabel`，升级为可横向同步滚动、可选中复制、逐字符上下精确对齐高亮的双行详情条（支持字符对齐 / UTF-8 Hex 切换）。
- [ ] **三方文本合并就地决策流**：冲突块提供就地快捷采纳入口（左 / 右 / 左+右 / 右+左）；点击底部输出行即时反亮其来源侧（左 / 右 / 基准）。
- [ ] **局部选区比较（Compare Selection）**：文本页右键/命令面板将选中片段直接拉起轻量草稿对比，无需另存临时文件。
- [ ] **中央 `18px` 沟槽平滑差异连接带（Bezier Ribbon）**：双栏文本 & 三方合并绘制低透明度平滑映射带，锁定 `test_perf_budgets` 单帧 `< 2 ms`。

### Batch 2 · 文件夹 / 表格 / 二进制 / 图像“BC5 剩余短板”封顶
- [ ] **文件夹「在差异文件中搜索内容（Find in Files）」**：后台异步流式搜索（支持正则/大小写/范围：仅差异、孤立或全部），虚拟化结果树一键定位并打开文本对比直达匹配行。
- [ ] **文件夹批量操作容错队列**：复制/移动/同步遇到单个文件被占用或权限受限时，支持单文件「重试 / 跳过 / 全部跳过 / 取消」，不因单文件中断整批任务。
- [ ] **会话一键导出 `@script.txt` 向导**：从当前文件夹/同步/文本/表格会话一键生成带注释的 `@script.txt` 与 `Compare.com` 命令行（预览/复制/保存）。
- [ ] **表格比较真·单元格内直接编辑 & 关键列冻结**：告别 `QInputDialog` 弹窗改格，实现双击格内直接编辑（`Enter`/`Tab`/`Esc` + `Ctrl+Z`）与超宽表冻结关键列。
- [ ] **二进制左右双边对照 `HexInspectorBar`**：升级为同屏并排解码左/右 `Int8/16/32/64`、`Float/Double`、`UTF-8/16`、时间与位标志，差异字段标红。
- [ ] **图像比较专业增强**：局部像素框选测量（坐标 / 尺寸 / ΔRGB / ΔE / 放大镜）与多帧 GIF / WebP / 多页 TIFF 逐帧对比。

### Batch 3 · 全仓 100% Apple 化底座扫平（同类全清，一次覆盖新老控件）
- [ ] **全仓 `QTreeView` / `QListWidget` 选中与悬停态统一**：根治 `apptheme_qss.cpp` 中 `QTreeView::branch` 选中直角蓝块与悬停错位（覆盖帮助目录 `#helpNav`、归档树、结构化差异/合并树、同步树、图像元数据树、Find-in-Files 结果树、规则预设/区域列表及 `:selected:!active` 失焦态）。
- [ ] **全仓“硬边框与盒套盒”清扫**：修正全局 `QWidget QToolButton` 误伤无边框工具栏与 `autoRaise` 按钮的问题；修正全局 `QTextEdit/QPlainTextEdit/QTextBrowser` 强行给 `QFrame::NoFrame` 视口套外边框的问题；清查 `paneInfoLabel` 等多余双线盒框。
- [ ] **控件质感对齐 `QMenu`**：通过 `AppleProxyStyle` 将 `QComboBox` 下拉项升级为圆角选中胶囊 + 左侧线性 `✓` 标记；替换 Fusion 实心黑三角表头排序箭头；优化 `QSpinBox` 微调按钮与轻盈悬浮感滚动条。
- [ ] **全仓 4 大“穿帮”Qt 原生系统弹窗升级**：
  - 全新 **`ApplePrintPreviewDialog`** 替换 `printbus.cpp` 中的 `QPrintPreviewDialog`（保留 `QPrintPreviewWidget`，重写 SF Symbols 无边框工具栏 + `SegmentedGroup` + 蓝色主按钮）；
  - 新建现代 **Apple 选色弹窗**替换 2 处复古 `QColorDialog`（图像忽略色 + 设置页差异高亮色）；
  - 在 `apptheme_dialogs.cpp` 单一钩子统一升级全仓 **`QMessageBox`**（macOS Alert 圆形 SF 语义徽章 + 标题/正文层级 + macOS 按钮序）与 **`QInputDialog`**（Apple 轻量输入窗），零业务侵入、零破坏测试契约。
- [ ] **全仓窗口标题重复后缀清零**：清理 `helpdialog.cpp`、`printbus.cpp`、`textcomparepage*.cpp` 等处与 Qt `applicationDisplayName` 重复拼接的 `- Compare`。

### Batch 4 · 帮助中心精修 + 外围触点（报告 / 安装器）+ 工程清尾
- [ ] **帮助中心（`HelpDialog`）全面精修**：去重复面包屑、顶栏改 Apple 无边框工具栏（后退/前进成组）、左侧目录默认宽扩至 `300px` + 截断自动 Tooltip + 未选中图标降噪中性灰、正文支持 `Ctrl+F` 页内高亮跳转与 `Ctrl+滚轮` 缩放、HTML 卡片排版柔化。
- [ ] **暗色高密度差异观感微调**：复核大段连续红/绿差异与选中态叠加对比度（WCAG `≥ 4.5:1`）。
- [ ] **PDF 打印与 HTML 报告收口**：`printbus.cpp` 图像 PDF 报告升级柔和圆角卡片，对齐 `htmlreport2.cpp`。
- [ ] **Inno Setup 安装器 Apple 极简精装**：为 `Source/installer/Compare.iss` 定制 100%/150%/200% 高 DPI + 浅/深色自适应侧图与顶栏图（彻底替换默认蓝盒子图），精简冗余确认页为 3 步直达安装（0 外部 DLL、保留 UTF-8 BOM）。
- [ ] **工程小尾巴清零**：将 `local-source-path` 路径泄露正则下沉至 `lint_diff.ps1`；校准 Scoop/Winget 清单 SHA-256 同步机制。

### Batch 5 · 唯一 1 次横切收口（双语 + 帮助 + 永久防复发测试）
- [ ] 全量增量文案一次性通过 `python Source/tools/sync_i18n.py --check`（0 漏译、0 占位符错配）。
- [ ] 一次性同步更新 4 卷离线帮助文档（补齐新功能与操作说明）。
- [ ] 补齐新功能单元测试，并在 `test_apptheme_kit` / `test_ux_contracts` / `test_perf_budgets` 永久锁死防复发红线（无重复标题后缀、无裸用 `QPrintPreviewDialog`/`QColorDialog`、`QTreeView::branch` 选中一致、`NoFrame` 主视口零双框、连接带 `< 2 ms/帧`）。

### Batch 6 · 唯一 1 次双路独立对抗复审 + 唯一 1 次 `v9.1.0` L2 清洁发版
- [ ] 代码质量 + 双主题 × 100%/150% DPI 实窗（含独立弹窗实图）双路独立对抗复审双 **GO（0 P0 / 0 P1）**。
- [ ] `bump_version.ps1 -Version v9.1.0` → `check_refactor_ledger.ps1 -Mode All` + `audit_perf_hotpaths.py` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck`。
- [ ] `clean_workspace.ps1` → 清洁 L2 构建/测试/安检/封包 → 正式运行时全量验证（`verify_runtime` + `test_real_samples -Full -CleanPath` + `-Large` + `test_dpi_real_samples -Full` 104/104）。
- [ ] 回填基线与清单 → `clean_workspace.ps1` → 合并 `feat/v9.1.0` 回 `main`、删临时分支、打 Tag `v9.1.0`、推送双远端。

---

## 3. 历史版本索引与发布规范

- 上期已签收基线 **`v9.0.0`**（2026-12-29，构建号 `20261229_114745`，Tag `v9.0.0`）及更早里程碑（`v5.07–v9.0.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md) 与 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 与 `Final_Releases/` 仅保留最近 2 版（`v8.0.1`、`v9.0.0`），更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
