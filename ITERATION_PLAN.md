# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-31 · 当前正式基线：**`v9.1.0`**（构建号 `20261231_113300`，Tag `v9.1.0`）· 下期活跃规划：**`v9.2.0`**（商业级成熟度跃迁，待开启 `feat/v9.2.0`）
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
  2. **架构防旁路与零死工具（Pit of Success）**：写任何 UI 控件、持久化、快捷键、异步任务或写盘前必先查 `CODE_MAP.md` 与六大底座；新底座原语须当批接入全部目标页（禁 `0` 调用死工具），清除历史坏先例，并下沉静态机审或全工作流运行时契约矩阵，使 AI/开发者无法绕过底座；
  3. **独立弹窗必出实窗图审图**：`HelpDialog`、`SettingsDialog`、规则弹窗、`ApplePrintPreviewDialog`、`QMessageBox`/`QInputDialog`/`AppleColorDialog` 必须纳入实窗截图视觉巡检，严禁只信离屏 `auditWidgetTree`；
  4. **高含金量单次 L2 与分批新会话**：遵循 [AGENTS.md §1.8](AGENTS.md)，先拆构建/解耦地基（Batch 1）→ 再全 11 页统一与防旁路门禁（Batch 2）→ 再补齐 BC5 纯本地最后短板（Batch 3）→ 再补强商业级 QA 体系（Batch 4）→ 再唯一 1 次双语/英文润色/帮助收口（Batch 5）→ 最后唯一 1 次双路独立对抗复审 + 1 次 L2 清洁发版（Batch 6）；建议每 Batch 独立新会话，开发期仅跑受影响增量 `dev.ps1 -Affected -Compact`。

---

## 2. 活跃规划里程碑：`v9.2.0` — 商业级成熟度跃迁（全 11 页零差异统一 × 防旁路解耦 × 商业 QA × BC5 最终补完）

> 状态：**规划定稿（待用户确认后先合入工具链提效基建至 `main`，再切 `feat/v9.2.0` 按批推进）** · 100% 向后兼容 `v9.*` 会话/配置/CLI。

### 前置基建（小步直合 `main`，免 L2）
- [x] 本机 `sccache` 迁至 `D:\software\.sccache`（`24 GiB`）+ `VSLANG=1033` + `setup_fast_host.ps1` / `dev.ps1`（自动 `lld-link`）/ `-Compact` 低 Token 输出 / `test_real_samples.ps1 -LargeWorkers` 并行 / `test_dpi_real_samples.ps1` 分层真实样本 / `audit_perf_hotpaths.py` 规则 #20 `UI_RAW_QPRINTER_CONSTRUCTION`。
- [ ] 本机管理员终端补装 `lld-link` 与 Windows Defender 排除项（`setup_fast_host.ps1 -InstallLldLink -ConfigureDefenderExclusions -WriteLocalConfig`），并将已验证的工具链与规范改动提交 `main`。

### Batch 1 · 架构手术式解耦、编译隔离与热点拆解（先打地基，降低后续所有批次增量编测成本）
- [x] **拆分 `Source/CMakeLists.txt`（1,911 行巨石）**：按模块拆入子 `CMakeLists.txt` 并同步升级 `dev.ps1 -Affected` 精准映射，消除单文件改动触发全量回退。**受保护门禁授权点（须用户明示授权）**：因 `Source/cmake/legacy_guards.cmake`（L846 仅读单一 `Source/CMakeLists.txt`、L173 硬编码 `bfc_ui_viewers`、L206 尚未禁 `bfc_ui_kit -> bfc_application`）及 `.github/workflows/ci.yml` 受 SHA-256 保护，需在获授权后**仅做收紧升级（零放宽 QUOTA）**并同步刷新 `EXPECTED_LEGACY_GUARDS_SHA256`。
- [x] **拆分高频扇出公共头**：`apptheme.h`（128 引用）拆为 `apptheme_tokens.h` / `apptheme_dialogs.h` / `apptheme.h`；`workflowux.h`（57 引用）拆出 `shellstatus.h`，砍掉改一处重编百文件的扇出爆炸。
- [x] **切断反向与过度打包依赖（克制拆分，禁微内核过设计）**：切断 `bfc_ui_kit -> bfc_application` 反向依赖；将 `bfc_ui_viewers` 拆为 4 个独立微库（`archive`/`executable`/`media`/`registry`）；仅从核心拆出重第三方依赖领域（`table`、`archive`），保留轻量互依算法与静态链接一体化优势（禁引入运行时 DLL 插件）。
- [x] **`IWorkflowPage` 演进隔离与热点文件提前拆解**：新增跨页能力严格走 ISP 子接口（参考 `IFolderChildHost`/`IMergeWorkflowPage`）；按职责拆解逼近 `1,050/300` 红线的热点文件：`folderactionexecutor.cpp`（1,029）、`helpdialog.cpp`（972）、`tablecomparepage.cpp`（968）、`textmergepage.h`（295）、`textcomparewidgets.h`（274）、`textcomparepage.h`（258）。

### Batch 2 · 全 11 工作流 100% 体验统一 × 架构防旁路机制落地（Pit of Success）
- [x] **一次性清零 11 项跨工作流 UI/交互不一致**：
  1. `ShellStatus` 废除 `centerProgress` 分叉与二进制 `22px` 高度覆写，全 11 页统一右下角 `14px` 且内置 `setRange(0, 0)` 不定态自动显隐（消灭仅 `FolderMergePage` 手动 `show()/hide()` 的特例）；
  2. 取消按钮全 11 页统一置顶主工具栏（将二进制页取消按钮从状态栏迁回工具栏）；
  3. 二进制页废除手写 `pathFrame`，全 11 页统一 `CompareShellHeader`（`#sessionPathBar`）；
  4. 全 11 页接入 `workflowux::persistHeaderWidths()`（清零 `0` 调用死工具）与 `persistSplitter()`（从仅 `TextMergePage` 推广至全适用页）；
  5. 二进制页接入 `installStandardShortcuts()` 与 `installLinkedFontZoom()`；`TextMergePage` / `FolderMergePage` 统一 `SegmentedGroup`；
  6. 归档 / PE / 媒体 / 注册表补齐统一 `Ctrl+F` 聚焦与 `Esc` 焦点回主视口；
  7. PE / 媒体 / 注册表 / 图像画布补齐主视图右键菜单；
  8. PE / 媒体 / 注册表补齐 `EmptyStateOverlay`；
  9. PE / 媒体补齐 `SessionRulesDialog`，彻底删除 `TextMergePage` 旧式 `rulesWidget_` 坏先例；全仓高频非破坏性反馈统一接入 `ToastWidget`。
- [x] **静态机审防旁路升级（`audit_perf_hotpaths.py` + `PERF_UX_LEDGER.json`）**：新增规则拦截 `workflowux` 零调用死 API、业务页手写 `pathFrame`/覆写 `ShellStatus` 进度条高度、以及新增测试硬编码 `QTest::qWait`；全部规则配套 `--self-test` 正反用例。
- [x] **全工作流运行时契约矩阵（`test_workflow_maturity_contracts`）**：基于 `workflowfactory` 遍历全部已注册工作流（自动锁死未来新增的第 12+ 个工作流），运行时断言路径栏、状态进度、取消按钮、空态遮罩、布局持久化、标准快捷键与右键菜单 100% 达标。

### Batch 3 · BC5 纯本地最后 ~10% 专业短板补完
- [x] **首页多级文件夹会话树与规则继承**：支持会话目录分组嵌套、拖拽整理与子会话继承父目录过滤/比较规则（向后兼容现有扁平会话文件）。
- [x] **文件夹批量操作进度抽屉**：升级批量复制/移动/同步进度为双进度条（总进度 + 当前文件）、实时吞吐速率、预估剩余时间（ETA）及可交互「已跳过/失败文件列表一键重试」。
- [x] **文本可视化手工对齐（`F6`）与行书签**：支持用户显式锚定左/右指定行强制对齐（覆盖自动对齐）及行级书签增删与快捷跳转。
- [x] **表格列显隐/拖拽重排与数值浮点容差**：支持隐藏/显示与重排对比列、按数值列配置绝对/相对误差容差（避免 `1.0000001` vs `1.0000002` 误报红）。

### Batch 4 · 商业级 QA 体系与可维护交付底座补齐
- [ ] **补齐薄弱 `t2_ui` 模块测试深度与消灭固定等待**：补强 `executable`（167 行）、`text_live_edit`（181 行）、`folder_merge`（188 行）、`registry`（272 行）、`media`（282 行）的真实交互断言；将全仓 `62` 处固定 `QTest::qWait`/`sleep`（优先根治 `test_textmergepage.cpp` 27 处）重构为确定性 `QTest::qWaitFor` 事件等待。
- [ ] **历史版本配置兼容冻结夹具（Migration Tests）**：冻结 `v8.x`、`v9.0.0`、`v9.1.0` 真实 `.bfcsession` 与 `.ini` 配置夹具并纳入 T1 回归，永久锁死升级零配置损坏。
- [ ] **长时间资源泄漏压测（50-Cycle Soak Test）**：自动化 50 轮全 11 类工作流标签创建、加载真实样本、切换与关闭，断言进程私有工作集内存与 Win32 GDI/USER/文件句柄数零持续攀升。
- [ ] **安装/升级/卸载静默 E2E + `.pdb` 符号随版归档**：在打包验证链增加 Inno Setup 静默安装 → 覆盖升级 → 干净卸载核验；发版自动按版本号归档 `.pdb` 符号包并完善 `crashdump` 崩溃恢复引导（预留 Authenticode 代码签名钩子）。

### Batch 5 · 唯一 1 次横切收口（商业英文润色 + 双语 + 帮助 + 地图同步）
- [ ] 对全仓 `5,495` 条英文文案做商业级母语润色（修正机翻/直译与术语不统一），一次性通过 `python Source/tools/sync_i18n.py --check`。
- [ ] 一次性同步更新 4 卷离线帮助文档、[CODE_MAP.md](Source/docs/CODE_MAP.md) 与 [TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md)。

### Batch 6 · 唯一 1 次双路独立对抗复审 + 唯一 1 次 `v9.2.0` L2 清洁发版
- [ ] 代码质量 + 双主题 × 100%/150% DPI 实窗（含独立弹窗实图）双路独立对抗复审双 **GO（0 P0 / 0 P1）**。
- [ ] `bump_version.ps1 -Version v9.2.0` → `check_refactor_ledger.ps1 -Mode All` + `audit_perf_hotpaths.py` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck`。
- [ ] `clean_workspace.ps1` → 清洁 L2 构建/测试/安检/封包/静默安装卸载 E2E → 归档 `.pdb` 符号 → 正式运行时全量验证（`verify_runtime` + `test_real_samples -Full -CleanPath` + `-Large` + `test_dpi_real_samples -Full` 104/104）。
- [ ] 回填基线与清单 → `clean_workspace.ps1` → 合并 `feat/v9.2.0` 回 `main`、删临时分支、打 Tag `v9.2.0`、推送双远端。

---

## 3. 历史版本索引与发布规范

- 当前已签收基线 **`v9.1.0`**（2026-12-31，构建号 `20261231_113300`，Tag `v9.1.0`）及更早里程碑（`v5.07–v9.1.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md) 与 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 与 `Final_Releases/` 仅保留最近 2 版（`v9.0.0`、`v9.1.0`），更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
