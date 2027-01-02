# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2027-01-02 · 当前正式基线：**`v9.4.0`**（构建号 `20270102_193800`，Tag `v9.4.0`）· 当前活跃规划：**`v9.5.0` 统一中枢 × 高频清零版（已定案，待切 `feat/v9.5.0` 启动 Batch 1）**
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · BC5 逐项对标账本：[BC5_PARITY_MATRIX.md](Source/docs/BC5_PARITY_MATRIX.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、战略决策与推进纪律

- **定位与开源协议**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS）；坚持 **GPLv3 开源免费**，守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 轻量本体。
- **对标 BC5 与“全软件说人话”契约（学骨不学皮、超而不降）**：
  - **严格 Clean-Room**：严禁对 Beyond Compare 5 进行任何逆向工程（禁 REA），严禁逐字抄袭 BC5 文案/帮助/图标；仅对标其公开文档、功能心智、默认行为与快捷键肌肉记忆。
  - **100% 对齐 BC5 的“骨”**：核心功能闭环、默认规则、快捷键（`F7/F8`、`Ctrl+L/R`、`F5` 等）、会话规则「仅当前视图 / 同步为以后默认」、文件夹规则继承、安全默认同步、单侧只读锁、实时监听与表格内联差异。
  - **100% 说人话 + Apple 审美的“皮与魂”**：全软件所有用户可见文案（含安装器、右键、菜单、工具栏、规则弹窗、设置、状态栏、Toast 与三段式报错「发生了什么 + 原因 + 下一步操作」）杜绝开发者黑话与 BC5 晦涩老术语（如 `Orphans` → 「仅单侧存在」、`Touch` → 「统一修改时间」、`ROI` → 「仅比较选中区域」）；底层引擎参数全自动适配；产品表面 100% Apple HIG，系统原生领地（`QFileDialog`、Win11 右键菜单、UAC、右上角三键、虚拟表格 `▸/▾`）尊重 Windows 习惯。
- **技术选型边界**：重格式解析/压缩/算法优先静态集成成熟开源库（仓内已有 `xdiff`/`xxHash`/`QXlsx`/`libxls`/`SQLite`/`yyjson`/`ryml`/`toml++`/`lexbor`/`libarchive`/`TagLib`/`QHexEdit2`）；UI 交互与系统原生集成精简自研；**`v9.5.0` 零新增三方库**。
- **BC5 固定分母账本与理性取舍**：纯本地对标进度以 [BC5_PARITY_MATRIX.md](Source/docs/BC5_PARITY_MATRIX.md) 为唯一真源（每批做完直接翻 `[x]` 并同步汇总计数，禁用模糊百分比）；明确不做高危低收益历史包袱（直改本机实时注册表、改写音频封装、私有 `.bcss`、无界跨卷磁盘覆盖回滚）。
- **`vX.Y.Z` 版本号升位硬规则**：主版本 `X` 仅用于核心范式换代或协议不兼容大跃迁；次版本 `Y` 用于含金量达标的功能/体验跃迁并触发 1 次 L2；补丁号 `Z` 用于零新主功能修复与内部重构。
- **反盲区与防返工纪律**：
  1. **同类全仓盘点再动手**：修 1 处 UI/样式/文案/主题问题先全仓扫同类，从 `bfc_ui_kit` 单一真源根治；
  2. **架构防旁路、零死工具与 BC5 减法硬锁**：新原语当批接入全目标页，禁零调用死工具；严守 [DESIGN_SYSTEM.md §1.1](Source/ui/DESIGN_SYSTEM.md) BC5 减法与克制宪法，将“主对比区占比 `≥ 72%`、可选面板默认收起、菜单完备、规则弹窗必绑提交、默认宽/分屏控件零消失、快捷键零冲突”沉入 `audit_perf_hotpaths.py` 与全工作流运行时契约矩阵；
  3. **独立弹窗与默认态克制双审图**：所有弹窗、主题切换、双语布局与 **4 条实窗 P1 克制一票否决项**（无文字墙/红字墙/拥挤侧栏、无同屏重复控件、无空态常驻面板或灰死按钮、不比 BC5 更噪）纳入真 DPI 实窗截图巡检；
  4. **单批推进、增量编测、单次 L2**：建议每 Batch 独立新会话，开发期用 `pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact`，严禁私改 SHA-256 受保护门禁，严守 `.cpp ≤ 1,050`（`900–950` 提前拆）与 `.h ≤ 300`。

---

## 2. 当前活跃迭代：`v9.5.0` — 统一中枢 × BC5 高频专业能力清零版

> **定位**：彻底根治跨工作流“各自手写、配置分散”的系统分裂感，落地四大统一中枢（文件格式与语法规则 / 差异报告导出 / 过滤预设 / 外部工具与文件对话框），并一次性清零 [BC5_PARITY_MATRIX.md](Source/docs/BC5_PARITY_MATRIX.md) 中 **18 项高优差距 + 二进制收口**，严守 [PERFORMANCE_AND_UX_CONTRACT.md §5.5](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) 零旁路与克制铁律（默认零侵入主对比区、每项规则可就地试跑预览、全部接入 `.bfcconfig`）。
> **分支策略**：新会话从 `main` 切出 `feat/v9.5.0`，按 Batch 1–5 逐批增量编测（`dev.ps1 -Affected -Compact`）并逐批翻绿 `BC5_PARITY_MATRIX.md`，收官统一执行 1 次 L2 清洁发版。

### Batch 1 · 文件格式与规则中枢（`FF-01`–`FF-05`, `G-08`）
- [ ] **统一 `FileFormatRegistry` 与独立「文件格式」管理器（`FF-01`, `FF-03`）**：将分散在 `formatregistry`、`externalconverter`、`textrulepresets` 与各页 `*SessionState` 的格式规则收口为单一真源；支持按通配符掩码新建/克隆/删除自定义格式、拖拽调匹配优先级，并在同一格式条目内统一绑定默认编码、Tab 宽度、换行符、表格分隔符与外部转换器（加载/保存命令 + 就地试跑）。
- [ ] **按格式自定义语法元素与默认重要度（`FF-02`）**：支持为任意文件格式定义自定义语法元素（正则 / 界定块 / 行前缀 / 固定列）并勾选默认「不重要差异」，内置实时文本试跑预览；贯通文本比较、三方合并、文件夹「按规则比较」与 CLI。
- [ ] **四层规则解析链与透明展示（`FF-04`）**：建立统一 `EffectiveRuleResolver`（`全局默认 → 会话分组继承 → 命中文件格式 → 当前标签覆盖`），在状态栏/规则弹窗顶部直显当前命中格式与规则来源，支持一键直达编辑。
- [ ] **单格式独立导入导出与会话分组细粒度覆写（`FF-05`, `G-08`）**：支持勾选单条/多条自定义格式独立导出与导入分享；补齐 `SessionFolderRulesDialog` 对各子工作流规则的细粒度覆写界面。

### Batch 2 · 统一报告导出中心 + 过滤预设共享 + 对话框收口（`RP-02`, `RP-03`, `FC-04`, `FM-04`, `AR-05`, `G-10`）
- [ ] **全仓统一 `ReportExportDialog`（`RP-02`, `RP-03`）**：照 `ApplePrintPreviewDialog` 范式提供统一差异报告导出框（范围「全部/仅差异/仅选中」+ 布局 + 格式「HTML / **纯文本 `.txt`** / CSV / JSON / XML / JUnit / SARIF / Patch」+ 输出目标「保存文件 / **复制到剪贴板** / 导出后打开」），彻底删除 9 个工作流各自手写的导出弹窗与保存胶水。
- [ ] **统一 `FilterPresetStore` 跨页共享（`FC-04`, `FM-04`, `AR-05`）**：落地可新建/编辑/删除/复用的命名过滤预设库（内置精选开发/归档模板 + 用户自定义 + 就地匹配试跑），打通文件夹比较、三方文件夹合并、文件夹同步、归档比较与 `@script.txt` 共享同一真源。
- [ ] **收口全仓 20+ 处零散 `QFileDialog`（`G-10`）**：统一迁入 `workflowux` 文件对话框公共入口（一致的目录记忆策略 + 自动读 `FileFormatRegistry` 生成过滤器），并将裸 `QFileDialog` 旁路沉入 `audit_perf_hotpaths.py` 永久机审。

### Batch 3 · 文件夹高频硬需求补完 + 热点瘦身（`FC-02`, `FC-03`, `FC-07`, `FC-08`, `FC-09`, `FS-03`）
- [ ] **文件夹自定义显示列、独立 CRC 准则与按侧时区偏移（`FC-02`, `FC-03`）**：`FolderResultModel` / `PairedResultView` 补齐右键列头显隐与拖拽排序列（CRC32、创建时间、NTFS 属性、PE 版本、扩展名、链接目标，默认仍保精简列集）；普通磁盘对比支持勾选独立 CRC32 准则；时间比较新增按侧时区偏移（`±N` 小时）。
- [ ] **文件夹 vs 压缩包顶层直接对比（`FC-07`）**：支持一侧放本地目录、另一侧放 `.zip`/`.tar` 等压缩包直接顶层展开比对、查看与写回（可写归档）。
- [ ] **文件夹动作闭环与增量包交付（`FC-08`, `FC-09`）**：删除操作在默认回收站之外提供显式勾选「永久删除」（配二次量化确认）；Touch 补全隐藏/系统/存档 DOS 属性修改；「复制到外部文件夹」补齐 3 种目录结构模式并支持**一键输出为差异增量 ZIP 包**。
- [ ] **自定义同步规则矩阵（`FS-03`）**：在 5 种安全预设之外，支持按「左新 / 右新 / 仅左 / 仅右 / 冲突 / 空目录」逐项自定义动作并保存为可复用方案。
- [ ] **热点随主线拆解**：按高内聚职责拆分逼近红线的 `Source/src/folder/folderoperation.cpp`（当前 `985` 行）至 `≤ 750` 行。

### Batch 4 · 外部工具（Open With）+ `@script.txt` 闭环 + 二进制封顶（`G-09`, `RP-05`, `RP-06`, `HX-04`, `HX-06`）
- [ ] **全局「外部工具 / 打开方式」管理器（`G-09`）**：集中配置外部编辑器/查看器（工具名、可执行路径、参数模板 `%f`/`%l`/`%r`、适用扩展名 + 一键试跑），基于无 Shell 注入参数数组执行，全 11 个工作流右键菜单统一共享。
- [ ] **`@script.txt` 自动化批处理闭环（`RP-05`, `RP-06`）**：扩展 `scriptengine` 支持 `load "<已保存会话>"`、`expand`、`select`、`copy`、`copyto`、`move`、`delete`（配 `--dry-run` 预演防误删）与 `folder-report` 输出 HTML/CSV/纯文本，并同步升级 `SessionScriptExportDialog` 向导。
- [ ] **二进制对齐开关暴露与暗色微调（`HX-04`, `HX-06`）**：在二进制规则弹窗暴露「严格逐字节偏移 / 快速重对齐」模式切换（直连已有 `filecomparer_resync` 与 `HexView` 虚空行对齐），微调暗色模式未选中差异红字十六进制前景色对比度。
- [ ] **`.bfcconfig` 全量打通**：将文件格式、过滤预设、自定义同步方案与外部工具全部接入 `configbundle` 一键导入导出。

### Batch 5 · 双语/帮助同步 + 账本翻绿 + 双路对抗审查 + `v9.5.0` L2 清洁发版
- [ ] 同步 `Source/translations/compare_en_US.ts`（`sync_i18n.py --check` 零漏译）、离线 `F1` 帮助文档、`CODE_MAP.md` 与 `BC5_PARITY_MATRIX.md`（翻绿本版 18 项并更新总表计数）。
- [ ] **强制前置独立双路对抗审查**：代码对抗审查 + 真 DPI 实窗视觉克制审查（确保新中枢与弹窗 `0 P0 / 0 P1`、主区 `≥ 72%`）。
- [ ] `bump_version.ps1 -Version v9.5.0` → `check_refactor_ledger.ps1 -Mode All` + `audit_perf_hotpaths.py` + `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck` → `clean_workspace.ps1` → 清洁构建、总安检、三阶段封包、沙盒 E2E、`.pdb` 归档、全量真实样本 + 104 双语 DPI 实窗全绿 → 更新基线与发版文档 → `clean_workspace.ps1` → 合并 `main`、打 Tag `v9.5.0`、推送双远端。

### 顺延与独立并行项（不阻塞 `v9.5.0`）
- **独立并行（分发侧）**：`G-11` Authenticode 正式代码签名（开源项目可申请免费 SignPath 或接入证书，直接对接 `sign_artifacts.ps1`）。
- **`v9.6.0` 候选池（建议在 `v9.5.0` 真实日常自用 1–2 周后按反馈排期）**：`FM-03`（文件夹三方无冲突自动合并）、`TB-04/05/06`（表格按列忽略大小写空白、指定第 N 行为表头/跳过行、插入空白行）、`AR-02/03`（归档间目录复制、加密 7z/RAR）、`TC-08`（语法高亮自定义配色）、`FC-10` 轻量可逆撤销（仅重命名/属性/回收站），并顺手拆解 `imagecomparepage.cpp`（1,026 行）与 `imageviewportcontroller.cpp`（1,012 行）。

---

## 3. 已签收基线与历史索引

- **最新已签收里程碑：`v9.4.0`**（2027-01-02 · 构建号 `20270102_193800` · Tag `v9.4.0`）：完成 UI 交互底座约束升级（`OptionalPanel`、严格事务态 `SessionRulesDialog`、`ResponsiveCommandBar` 溢出防丢失与全 11 页 `Reload ↔ Cancel` 动态单槽位、`PrintJobConfig`、15 条 `autoSession` MRU、取消 `OnboardingDialog`、5 条 UX 架构硬守卫）、全仓默认态降噪与 BC5 克制感精修、三大核心页事务化与 PDF 预览/导出闭环、归档后台异步解压与加密横幅、三方文件夹合并（拆出 `FolderMergeTableModel`）与注册表层级树视图、媒体/PE 人话化与壳层细节/工程师腔清零、`TextComparePage` 瘦身至 `2,080` 行、双路独立对抗审查清零 1 P0 / 7 P1 / 3 P2 复审双 PASS 及全量 L2 清洁发版与实机验证。
- **前序已签收里程碑：`v9.3.0`**（2027-01-02 · 构建号 `20270102_150000` · Tag `v9.3.0`）：完成架构减法与历史包袱清零、全链路视觉零破窗/深浅色动态切换/默认跟随系统语言与全软件说人话/卸载清理选项、Win32 `ReadDirectoryChangesW`+IOCP 实时文件与目录变动监听双模式重载、表格内存脏缓冲/`Ctrl+S` CSV+XLSX 批量原子写盘/行删改撤回/格内字符级差异高亮/虚拟列头排序、文本/三方合并/二进制共享单侧只读锁、文本可视化书签浮层、`HexSearchBar` UTF-16/忽略大小写/两侧 A+B 查找与 `u64`/`FILETIME`/`GUID` 检视器、图像「仅比选区/忽略遮罩/异尺寸缩放对齐」、独立对抗审查清零 4 P0 / 7 P1 复审 PASS 及全量 L2 清洁发版与实机验证。
- 更早历史里程碑（`v5.07–v9.2.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md) 与 [CHANGELOG.md](CHANGELOG.md)；工作树仅保留最近版本归档，历史版本由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
