# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2027-01-02 · 当前正式基线：**`v9.4.0`**（构建号 `20270102_193800`，Tag `v9.4.0`）· 当前活跃规划：**`v9.5.0` 候选池已就绪（`v9.4.0` 已全量收官封版）**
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
  2. **架构防旁路、零死工具与 BC5 减法硬锁**：新原语当批接入全目标页，禁零调用死工具；严守 [DESIGN_SYSTEM.md §1.1](Source/ui/DESIGN_SYSTEM.md) BC5 减法与克制宪法，将“主对比区占比 `≥ 72%`、可选面板默认收起、菜单完备、规则弹窗必绑提交、默认宽/分屏控件零消失、快捷键零冲突”沉入 `audit_perf_hotpaths.py` 与全工作流运行时契约矩阵；
  3. **独立弹窗与默认态克制双审图**：所有弹窗、主题切换、双语布局与 **4 条实窗 P1 克制一票否决项**（无文字墙/红字墙/拥挤侧栏、无同屏重复控件、无空态常驻面板或灰死按钮、不比 BC5 更噪）纳入真 DPI 实窗截图巡检；
  4. **单批推进、增量编测、单次 L2**：建议每 Batch 独立新会话，开发期用 `pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact`，严禁私改 SHA-256 受保护门禁，严守 `.cpp ≤ 1,050`（`900–950` 提前拆）与 `.h ≤ 300`。

---

## 2. 已收官迭代：`v9.4.0` — UI 交互底座约束升级 × 全仓用户体验与 BC5 克制感精修专版（已封版）

> 定位：**不摊大饼堆新功能**，专注补齐 `bfc_ui_kit` 行为约束底座（Pit of Success）、彻底清零 `v9.3.0` 全面体验体检中暴露的全部视觉噪音/假动作/死胡同/不一致，并用 5 条自动化 UX 架构守卫 + 4 条实窗审美 P1 一票否决项永久锁死 Beyond Compare 5 的克制手感。
> **分支策略**：待用户确认后切出 `feat/v9.4.0` 按 Batch 0–4 推进，每批增测通过 `dev.ps1 -Affected -Compact`，收官统一执行 1 次 L2 清洁发版。

### Batch 0 · UI 交互底座约束升级与 5 条 UX 契约硬守卫（先立“想写吵都难”的轨道）
- [x] **可选检视面板统一协议（`OptionalPanel`）**：在 `workflowux` 新增 `registerOptionalPanel(...)`，统一管理全仓侧栏/底栏/检视器/详情/日志/冲突表——默认 `visible = false`、自动生成 `视图` 菜单可勾选开关、自动持久化用户习惯、与面板关闭按钮双向同步。
- [x] **`SessionRulesDialog` 升级严格事务态底座**：打开时拍完整快照（补齐 `QRadioButton`/`QSlider`/`QDateTimeEdit`/复选列表），底部统一「`应用于：` + 范围下拉 + `应用` / `确定` / `取消`」，`取消` 回滚内部用 `QSignalBlocker` 静默恢复零级联信号；提供 `isEditing()` 避免编辑期中途灰窗，并强制页面注册 `applyHandler`。
- [x] **`ResponsiveCommandBar` 溢出防丢失 + `Reload ↔ Cancel` 动态单槽位**：`WideOnly` 仅允许纯文本只读摘要，搜索框/过滤/视图切换等交互型辅助控件在窄窗与分屏溢出时必须提供「更多」菜单兜底（或按需 `Ctrl+F` 浮条）；壳层统一空闲隐藏灰色 `取消`、运行超 `150ms` 动态切换为 `取消`。
- [x] **消除平行双实现、收口 4 处单一真源**：
  - `printbus` 引入统一 `PrintJobConfig`（纸张/方向/页边距/色彩/页码范围），同时驱动预览、打印与导出 PDF；
  - `settingsstore` `autoSession` 从 1 条单槽升级为最近 15 条 MRU 环形列表（按工作流 + 路径去重），首页左栏与命令面板共用同一数据源；
  - 按 BC5 取消 `OnboardingDialog` 首启弹窗并同步移除死配置键（消除平行 PS 5.1 执行器分叉）；
  - `CmdPalette` 所有快捷键文本从 `apptheme::shortcutDefinitions()` 动态读取，零硬编码。
- [x] **沉入 5 条自动化 UX 架构硬守卫**（`test_workflow_maturity_contracts.cpp` + `audit_perf_hotpaths.py`；全 5 条守卫已全部激活闭环）：
  1. 默认 `1280×800` 下主对比区占可用面积 `≥ 72%`；
  2. 所有已登记 `OptionalPanel` 在新建页默认 `isVisible() == false`；
  3. 全 11 页 `SessionShellCommands` 提供非空 `视图` 菜单且覆盖全部可选面板；
  4. 凡挂载 `SessionRulesDialog` 的页面必须绑定有效 `applyHandler`，且状态栏禁 `setWordWrap(true)`；
  5. `1280×800` 与分屏 `640×800` 下无静默消失的交互控件、无 `Ctrl+F` 聚焦隐藏控件、无跨层快捷键冲突。

### Batch 1 · 全仓默认态降噪（按 BC5 克制感彻底清零视觉噪音）
- [x] **二进制对比页（彻底重构 `HexInspectorBar` + 状态/规则修复）**：
  - `HexInspectorBar` 接入 `OptionalPanel`（默认收起 + `视图` 菜单开关 + 记忆状态）；展开态改为**对齐的多列结构化小表**（核心整型/浮点/文本/位 + 可选更多类型 `FILETIME`/`GUID`），字段名中性灰、无效占位值淡灰弱化、仅对有效差异值温和强调，彻底消灭折行红字墙；
  - `filecomparer.cpp` 异尺寸文件概览刻度与进度改为按 `max(A, B)` 计算（消除 10KB vs 100MB 尾部全压进 1 像素与 `10 KB / 10 KB` 误导）；空闲时精简状态栏（隐藏无意义瞬时速率/耗时）；
  - 清理状态栏过时的“高级参数”文案与说教式提示；规则起始偏移/长度支持 `0x` 十六进制；对齐 `替换当前` 与 `全部替换` 的变长能力；隐藏空态冗余信息条、去掉重复 `"二进制 · 16 字节/行"`；编辑 350ms 防抖期保留旧差异淡化态不瞬闪清零。
- [x] **图像对比页（清除 406px 默认双侧栏与遮挡）**：
  - 左右双侧栏（`实时控制` / `差异摘要与区域`）接入 `OptionalPanel` 默认收起；移除与主工具栏重复的底栏控件；
  - 修复 `ImageNavigatorOverlay` 锚点改挂 `diffPane`（不再覆盖右侧栏）；`三栏并排` 与侧栏解耦不误杀开关；删除重复 `imageMetadataRow` 并用 `formatBytes` 格式化文件大小；取消 `statusLabel_` `setWordWrap(true)` 消除 26px 截断；
  - 差异图标题随 `diffMode` 动态切换；统一缩放滑块与滚轮至 `800%` 几何步进；ROI/遮罩支持单条删除、绘制期页内轻提示与全视图模式完成拖拽；偏移微调与输入框重比行为统一。
- [x] **三方文本合并页（补 `视图` 菜单 + 解除 3 层底栏锁死）**：
  - 补全与 `TextComparePage` 对齐的 `视图(&V)` 菜单；底部 `TextDetailBar` 与 `conflictTable_` 接入 `OptionalPanel` 默认收起并带关闭键；修复合并详情栏对齐逻辑（跟踪当前三方冲突/对齐段，不再乱配左右光标行）。
- [x] **表格对比页（修 `1280px` 控件消失 + 补全菜单 + 精简底栏）**：
  - 降低/移除 `1380px` 隐藏阈值，确保 `1280×800` 与分屏下搜索框、网格/摘要切换、行数统计始终可达且 `Ctrl+F` 永不聚焦隐藏框；
  - 补全 `视图 / 编辑 / 搜索` 菜单（含单元格详情、列显示、冻结关键列、差异概览条）；`详情` 面板接入 `OptionalPanel`；空态与只读格式（`.xls`/`.sqlite`/`.html`/`.jsonl`）自动隐藏底部 4 个灰按钮操作条。
- [x] **首页 & 左侧会话栏去重与首屏可见**：
  - 去除首页 Hero 重复 Logo 与重复深浅色切换；去除 `HomeDropZone` 重复的 `快速命令 Ctrl+K` 蓝按钮（改为实用快捷选择或极简拖放区）；
  - 移除左栏与下方文件夹树重复的多行过滤胶囊，移除树行内硬塞的 `规则`/`打开` 胶囊（保留悬停轻图标与右键菜单），解放文件夹名宽度；
  - 将 `HomeSessionDetailCard` 固定为首屏可见底栏（或上下文检视条），解决 150% DPI 下点左栏无可见反馈问题。
- [x] **全 11 页统一接入 `Reload ↔ Cancel` 动态单槽位**，彻底移除空闲态灰色 `取消` 按钮，并统一命名（`交换`、`规则`）与移除 `PairedResultView` 紧贴路径栏下方的冗余侧标题行。

### Batch 2 · 清零全仓「假动作、死胡同与反直觉」
- [x] **三大核心页 `SessionRulesDialog` 全面事务化**：
  - 为 `FolderComparePage`、`TableComparePage` 补齐 `setApplyHandler`，修正 `TextComparePage` 编辑期即时重比冲突，实现“编辑不中途灰窗、`确定/应用` 一次提交真生效、`取消` 静默回滚”；
  - 清理 PE / 媒体页仅包装 1 个工具栏已有开关的空壳规则弹窗（PE 补充忽略链接时间戳/校验和等实用规则，或直接收敛入口）。
- [x] **打印预览 → 导出 PDF 所见即所得闭环**：
  - `ApplePrintPreviewDialog` 导出 PDF 透传完整 `PrintJobConfig`（纸张、横纵向、页边距、色彩、页码范围）；右侧面板页边距改为宽松 2×2 布局，消除 150% DPI / 英文截断。
- [x] **自动保存 MRU + `Ctrl+S` + 外部转换器直达 + 首启收口**：
  - 首页左栏「自动保存」与命令面板接通最近 15 条真实历史记录；
  - 对齐 `Ctrl+S` 行为、提示文案与「保存会话」快捷键（如 `Ctrl+Shift+S`）；
  - 在 `SettingsDialog` 增设「管理外部文件转换器…」直达入口，消除导入 `.bfcconfig` 后的死路提示；
  - **按 BC5 取消首启弹窗**：移除首次启动 `OnboardingDialog` 弹窗（装完直达干净首页，右键集成由安装器与设置页统一承担，消除 PS 5.1 平行脚本坑与首次打断）。
- [x] **归档对比（ZIP/7z/RAR）4 处顺手断点修复**：
  - 初始化同步显示树视图 `展开/折叠` 条；树视图右键补「打开比较 / 查看内容」并接通 `Enter` 键；
  - `openSelectedEntry` 解压迁入 `AsyncTaskHost` 后台执行（消除 64MB 同步解压卡顿）；
  - 同步树视图选区与 `F7/F8` 跳差异；加密归档直显解锁横幅/按钮（不再埋在「更多」里）；ZIP 写入补忙碌进度反馈并补全 `视图` 菜单。

### Batch 3 · 顺手感打磨、双页树形视图升级、壳层收口与热点瘦身
- [x] **文件夹对比与同步顺手化**：
  - `FolderSyncPanel` 移除多余「接受预览」二段门禁（保留破坏性操作二次确认），精简汇总文案并放开决策列表高度限制；
  - 文件夹 `视图` 菜单 5 个高级过滤接入互斥勾选 `QActionGroup` 并在工具栏显示激活态；`快速预览` / `操作日志` 接入 `视图` 菜单；移除与 `重新比较` 重复的 `刷新` 按钮；`名称过滤` 精准定位规则页签 0。
- [x] **`FolderMergePage` & `RegistryComparePage` 升级层级树视图**：
  - `FolderMergePage` 升级层级目录树（并默认收拢 6 列次要大小/时间列，彻底解决 `相对路径` 被压到 `64px` 问题），补全 `视图/搜索` 菜单、打印入口与冲突导航，清理不可达的 `仅已手动合并`；
  - `RegistryComparePage` 升级可折叠注册表键树（保留可选平铺表切换），提升 `.reg` 补丁导出可见度并改用带量化摘要的确认弹窗，补全 `视图/编辑/搜索` 菜单。
- [x] **媒体 & PE 视图人话与顺手化**：
  - 媒体页将 `ID3v2/TIT2`、`FLAC/Vendor` 等原始协议键映射为人话名称（原始键放 Tooltip），封面栏接入 `OptionalPanel` 尊重用户开关，封面缩略图支持点击查看大图 / 启动图像对比 / 导出封面，格式化进度字节数；
  - PE 页默认折叠底层 `PE 头与数据目录`/`节表`（有差异自动展开）、格式化字节数、`F7/F8` 自动展开命中折叠分组、提供一键展开/折叠。
- [x] **壳层细节收口与工程师腔彻底清零**：
  - 开启「经典菜单栏」时隐藏标题栏汉堡菜单（消除双菜单）；标签页运行态去掉冗余 `[比较中] ` 前缀防横跳并放宽最小 tab 宽度；标题栏主题按钮支持轮换或菜单保留「跟随系统」；
  - `SplitSessionView` 增当前激活侧清晰高亮；单标签拖出不重复克隆窗口；
  - `ExternalChangeBanner` 在左右同名文件变更时明确标注「左侧 / 右侧 / 左右两侧」并防窄窗裁切；
  - `ToastWidget` 增鼠标悬停暂停计时，批量关标签合并单条撤销提示；
  - `CmdPalette` 增 0 命中空态提示、多屏边界钳制并同步自定义快捷键；
  - `SettingsDialog` 增侧栏搜索过滤、主题实时预览（取消回滚）、精简格式表为 4 列、Git 集成反馈改为非阻塞；
  - 解开 `Ctrl+Shift+F` 快捷键冲突（全局「三方合并文件夹」vs 文件夹页「搜索内容」）；
  - 文本页统一命名（`差异概览条` vs `代码缩略图`、`CRLF/LF/CR`）、去 3 重元数据重复、修复 `TextDetailBar` 22px 固定高度在字体缩放/150% DPI 下的裁切、修复 `StructuredTreePanel`/`StructuredMergePanel` 窄屏工具栏溢出；
  - 清零残余工程师腔与错名文案（`"虚拟补丁编辑"` → `"大文件编辑"`、`"原子保存"` → `"保存"`、`"Apple 蓝"` → `"默认蓝"`、`"现代主页"` → `"主页"`、`"新建主页标签"`、`"ZIP / ZIP64 比较"`、`"比较音频媒体标签"` 等）。
- [x] **`TextComparePage` 热点瘦身**：将 `TextComparePage` 类聚合行数由 `2,492 / 2,500` 拆解至 `≤ 2,100` 行，为后续版本释放安全演进空间。

### Batch 4 · 双语/帮助同步 + 审美对抗复检 + `v9.4.0` 清洁发版
- [x] 双语 `.ts` 全量同步（`python Source/tools/sync_i18n.py --check`：`5,912/5,912` 零漏译）+ 同步更新离线 `F1` 帮助文档、`CODE_MAP.md` 与 `TOOLS_GUIDE.md`。
- [x] **强制前置独立双路对抗审查**：代码审查（清零 1 P0 + 7 P1 + 3 P2 → **PASS**）+ **执行 4 条 P1 克制一票否决项的真 DPI 实窗视觉审查**（12 张 150% DPI 实窗截图 + 48/48 几何 → **VISUAL_PASS**，0 P0 / 0 P1）。
- [x] `bump_version.ps1 -Version v9.4.0 -Build 20270102_193800` → `check_refactor_ledger.ps1 -Mode All`（21/21）+ `audit_perf_hotpaths.py`（23/23）+ `gate.ps1 -Mode Full -OffscreenTests` + `RevertCheck`（`foldercomparepage.cpp` `exit=8 → 0`）。
- [x] `clean_workspace.ps1` → 清洁构建（0 告警 + 73/73 实窗 CTest）、总安检、三阶段封包（`16.87 MiB` 安装包 / `47.58 MiB` 便携目录）、沙盒静默安装/升级/卸载 E2E → 归档 3 个 `.pdb` → 运行时全量验证（`verify_runtime` CleanPath `Cli`+`100%/150% Gui`、`test_real_samples.ps1 -Full -CleanPath` `2,207+107` 全绿、`-Large` `35/35` 全绿、`test_dpi_real_samples.ps1 -Full` `104/104` 全绿）→ 更新基线与发版文档 → `clean_workspace.ps1` → 合并 `main`、打 Tag `v9.4.0`、推送双远端。

### 顺延至 `v9.5.0+` 候选池（待全仓体验彻底丝滑后推进）
- 独立「文件格式与自定义语法规则」管理器（自定义正则忽略元素、按格式绑定默认编码/Tab/外部转换器）；
- 文件夹可自定义显示列（CRC32 / NTFS 属性 / PE 版本 / 创建时间）、按侧时区偏移（`±N` 小时）与自定义同步规则矩阵；
- 二进制可选“内容重对齐（Fast Alignment）”比较模式（解决插删字节整篇偏移爆红）；
- `@script.txt` 支持 `load "<已保存会话>"` 与 `select / copy / delete`；
- Authenticode 正式代码签名证书接入与纯手动零遥测“检查更新”入口。

---

## 3. 已签收基线与历史索引

- **最新已签收里程碑：`v9.4.0`**（2027-01-02 · 构建号 `20270102_193800` · Tag `v9.4.0`）：完成 UI 交互底座约束升级（`OptionalPanel`、严格事务态 `SessionRulesDialog`、`ResponsiveCommandBar` 溢出防丢失与全 11 页 `Reload ↔ Cancel` 动态单槽位、`PrintJobConfig`、15 条 `autoSession` MRU、取消 `OnboardingDialog`、5 条 UX 架构硬守卫）、全仓默认态降噪与 BC5 克制感精修、三大核心页事务化与 PDF 预览/导出闭环、归档后台异步解压与加密横幅、三方文件夹合并（拆出 `FolderMergeTableModel`）与注册表层级树视图、媒体/PE 人话化与壳层细节/工程师腔清零、`TextComparePage` 瘦身至 `2,080` 行、双路独立对抗审查清零 1 P0 / 7 P1 / 3 P2 复审双 PASS 及全量 L2 清洁发版与实机验证。
- **前序已签收里程碑：`v9.3.0`**（2027-01-02 · 构建号 `20270102_150000` · Tag `v9.3.0`）：完成架构减法与历史包袱清零、全链路视觉零破窗/深浅色动态切换/默认跟随系统语言与全软件说人话/卸载清理选项、Win32 `ReadDirectoryChangesW`+IOCP 实时文件与目录变动监听双模式重载、表格内存脏缓冲/`Ctrl+S` CSV+XLSX 批量原子写盘/行删改撤回/格内字符级差异高亮/虚拟列头排序、文本/三方合并/二进制共享单侧只读锁、文本可视化书签浮层、`HexSearchBar` UTF-16/忽略大小写/两侧 A+B 查找与 `u64`/`FILETIME`/`GUID` 检视器、图像「仅比选区/忽略遮罩/异尺寸缩放对齐」、独立对抗审查清零 4 P0 / 7 P1 复审 PASS 及全量 L2 清洁发版与实机验证。
- 更早历史里程碑（`v5.07–v9.2.0`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md) 与 [CHANGELOG.md](CHANGELOG.md)；工作树仅保留最近版本归档，历史版本由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
