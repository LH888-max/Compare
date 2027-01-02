# 更新日志（Changelog）

本文件归档 **Compare 对比大师** 自 `V5.7` 至最新正式版的完整里程碑演进记录；未来路线规划见 [ITERATION_PLAN.md](ITERATION_PLAN.md)，各版性能实测数据见 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)。

---

## v9.4.0（2027-01-02 · 构建号 `20270102_193800` · Tag `v9.4.0`）

> 主题：**UI 交互底座约束升级 × 全仓用户体验与 BC5 克制感精修专版（Batch 0–4 全量交付 + 双路独立对抗复审双 PASS · 0 P0 / 0 P1 · `OptionalPanel` / 严格事务态 `SessionRulesDialog` / `ResponsiveCommandBar` 溢出防丢失与全 11 页 `Reload ↔ Cancel` 动态单槽位 / 5 条自动化 UX 架构硬守卫 · 全仓默认态降噪与假动作/死胡同清零 · 三方文件夹合并与注册表升级层级树视图 · 归档异步后台解压与解锁横幅 · 壳层细节收口与工程师腔彻底清零 · `TextComparePage` 瘦身至 `2,080` 行 · 73/73 实窗 CTest + `5,912/5,912` 零漏译 + `2,207` 畸形 + `107` 工作流 + `35` GB 级大样本 + `104/104` 双语 DPI 实窗全绿 · 安装包 `16.87 MiB` / 便携目录 `47.58 MiB`）**

- **UI 交互底座约束升级与 5 条 UX 契约硬守卫（Batch 0）**：
  - 落地 `workflowux::registerOptionalPanel(...)` 可选检视面板统一协议（默认隐藏、`视图` 菜单可勾选开关、自动持久化、与工具栏/关闭键双向同步与单一真源 `onChanged`/`QAction::toggled` 回调）；
  - 升级 `SessionRulesDialog` 严格事务态快照（含 `QRadioButton`/`QSlider`/`QDateTimeEdit`/复选列表）、统一底部「`应用于：` + 范围 + `应用`/`确定`/`取消`」与 `isEditing()` 静默回滚；升级 `ResponsiveCommandBar` 窄屏「更多」溢出防丢失与全 11 页 `Reload ↔ Cancel` 动态单槽位；
  - 收口 4 处单一真源：`printbus::PrintJobConfig` 驱动预览/打印/PDF 导出、`settingsstore` 升级 15 条 `autoSession` MRU 环形历史、取消首启打断弹窗 `OnboardingDialog`、`CmdPalette` 动态读取自定义快捷键；在 `test_workflow_maturity_contracts` 激活全部 5 条 UX 架构硬守卫。
- **全仓默认态降噪与 BC5 克制感精修（Batch 1）**：
  - 二进制 `HexInspectorBar` 接入 `OptionalPanel` 默认收起并重构为对齐结构化小表（消灭折行红字墙），异尺寸概览按 `max(A, B)` 刻度、偏移支持 `0x` 十六进制、编辑防抖保留旧差异淡化态；图像左右双侧栏与元数据接入 `OptionalPanel`、修 `ImageNavigatorOverlay` 遮挡并统一 `800%` 缩放与 ROI 单条删除；三方文本合并补齐 `视图` 菜单并将详情条/冲突表接入 `OptionalPanel`；表格页解除 `1380px` 隐藏阈值、补齐菜单并隐藏空态/只读灰按钮条；首页去重并固定会话详情首屏可见。
- **清零全仓「假动作、死胡同与反直觉」（Batch 2）**：
  - 文件夹/表格/文本三大核心页规则弹窗全面事务化，PE/媒体补齐真实规则；打印预览 → 导出 PDF 完整透传页面/边距/灰度/页码配置（修 150% DPI 页边距裁切与灰度 CSS/多页裁剪）；接通 15 条自动保存 MRU、对齐 `Ctrl+S`/`Ctrl+Shift+S`、`SettingsDialog` 增外部转换器直达入口；归档对比补齐树动作条、异步后台解压、树视图 `F7/F8` 联动、加密归档解锁横幅与 `视图` 菜单。
- **顺手感打磨、双页树形视图升级、壳层收口与热点瘦身（Batch 3–4）**：
  - 文件夹同步移除多余「接受预览」门禁，8 项视图过滤接入互斥 `QActionGroup` 与状态胶囊；`FolderMergePage`（拆出高内聚 `FolderMergeTableModel`）与 `RegistryComparePage` 升级层级树视图并默认收拢次要列，补齐菜单与量化 `.reg` 补丁弹窗；媒体页协议键人话映射与封面大图/导出/图像对比；PE 页默认折叠无差异头/节表并支持 `F7/F8` 自动展开（`PairedResultView::setBeforeNavigateHook`）；
  - 壳层与文本细节收口（经典菜单栏隐汉堡键、去 `[比较中]` 横跳、`SplitSessionView` 激活高亮、单标签拖出防克隆、`ExternalChangeBanner` 明确左/右/双侧、`ToastWidget` 悬停暂停、`CmdPalette` 空态与多屏钳制、`SettingsDialog` 侧栏搜索/实时主题预览与析构安全回滚/4 列格式表/非阻塞 Git 反馈、解开 `Ctrl+Shift+F` → `Ctrl+Shift+L` 冲突、`TextDetailBar` 字体度量行高与全仓工程师腔清零）；`TextComparePage` 瘦身至 `2,080 / 2,500` 行；全仓 `5,912/5,912` 中英双语零漏译；独立代码与真 DPI 视觉克制双路对抗审查清零全部 1 P0 + 7 P1 + 3 P2，最终签收双 **PASS（0 P0 / 0 P1）**。

---

## v9.3.0（2027-01-02 · 构建号 `20270102_150000` · Tag `v9.3.0`）

> 主题：**商业级体验跃迁版（Batch 0–3 全量交付 + 独立对抗审查复审 PASS · 0 P0 / 0 P1 · 架构减法与历史兼容清零 · 全链路零视觉破窗 / 深浅色动态切换根治 / 默认跟随系统语言 & 全软件说人话 / 首次引导与删行防呆 · Win32 实时文件/目录监听 `FileWatchService` 双模式自动重载 · 表格内存脏缓冲 / `Ctrl+S` CSV+XLSX 批量原子写盘 / 行删改撤回 / 格内字符级差异高亮 / 虚拟列头排序 · 文本/三方合并/二进制单侧只读锁 + 可视化书签浮层 + UTF-16/忽略大小写/两侧 A+B 二进制查找 + `u64`/`FILETIME`/`GUID` 检视器 + 图像「仅比选区/忽略遮罩/异尺寸缩放对齐」 · 76/76 离屏 + 73/73 实窗 CTest + `5,801/5,801` 零漏译 + `2,207` 畸形 + `107` 工作流 + `34` GB 级大样本 + `104/104` 双语 DPI 实窗全绿 · 安装包 `16.80 MiB` / 便携目录 `47.33 MiB`）**

- **架构减法与历史包袱清零（Batch 0）**：
  - 移除旧版静态右键菜单与 `--shell-*` 兼容链路、历史配置迁移夹具与二进制 v1 兼容分支、隐藏 UI 兼容镜像、`4` 重冗余主按钮 QSS 及全部零调用死符号与陈旧归档。
- **商业门面、安装器、双主题动态切换与全软件说人话（Batch 1）**：
  - Inno Setup 6 安装器启用 `ShowLanguageDialog=no`、中英双语应用名及卸载可选保留或清除个人设置/会话，补齐 Win11 `AppxManifest.xml` `en-US` 资源；
  - 全仓清零 22 处失效样式属性、裸内联弹窗与最后 3 处裸 `QCheckBox`；`ApplePrintPreviewDialog` 新增右侧 Apple 打印 Inspector 消灭深色模式纯白原生打印弹窗；`ToastWidget` 支持自动换行与关键告警持久化页内横幅；
  - 监听 Win32 `WM_DWMCOLORIZATIONCOLORCHANGED` 根治深浅色与跟随系统动态切换并消除深色首帧闪白；默认语言切为 `"auto"`（跟随系统），全软件文案与报错说人话；新增首次启动极简非模态引导（`OnboardingDialog`）与表格删行二次确认防呆。
- **高频核心工作流 BC5 体验断点补齐（Batch 2）**：
  - **统一实时文件/目录变动监听底座（`FileWatchService`）**：基于 Win32 `ReadDirectoryChangesW` + `OVERLAPPED` + IOCP（目录树仅占 1 句柄、空闲 0% CPU、关标签确定释放），接入文本、三方合并、表格、二进制、图像与文件夹对比页的 `ExternalChangeBanner`，支持「无未保存改动时可选自动静默重载 / 有未保存改动时横幅安全提醒」双模式；
  - **表格比较商业级体验升级**：改格/复制/增行/删行统一进入内存脏缓冲（`TableDirtyBuffer`，超 200 步撤销自动折算基底零丢弃 + 标签 `•` 标记 + `Ctrl+Z/Y` 含行删改撤回 + `Ctrl+S` CSV/XLSX 批量原子写盘 + 统一三选一未保存守护）；`TableCellDelegate` 与底部详情栏复用 `compareInlineText` 实现格内字符级差异高亮；`TableGridView` 支持点击列头虚拟化排序；
  - **单侧只读锁与全工作流高频微操**：文本、三方文本合并、二进制路径栏新增共享单侧只读锁；`TextMergePage` 接入底部 `TextDetailBar`；文本新增可视化书签浮层（`Alt+F2`）；`HexSearchBar` 补齐 `UTF-16LE` / `UTF-16BE` / 忽略大小写 / 两侧 `A+B` 查找，`HexInspectorBar` 补齐 `u64` / Windows `FILETIME` / `GUID`；图像对比拆出独立 `ImageRegionController` 支持交互式「仅比选区 / 忽略遮罩 / 异尺寸自适应缩放」。
- **双语收口、离线帮助与独立对抗复审（Batch 3）**：
  - 完成全仓 `5,801/5,801` 中英双语零漏译、14 份双语离线 `F1` 帮助文档、`CODE_MAP.md` 与 `TOOLS_GUIDE.md` 同步；独立对抗审查发现并全量清零 4 P0 + 7 P1（commit `b29657f`），二次复审签收 **PASS（0 P0 / 0 P1）**，视觉巡检签收 **VISUAL_PASS（0 P0 / 0 P1）**。

---

## v9.2.0（2027-01-02 · 构建号 `20270102_100500` · Tag `v9.2.0`）

> 主题：**商业级成熟度跃迁版（Batch 1–6 全量交付 + 三路独立对抗复审全 GO · 0 P0 / 0 P1 · 模块化 12 子 `CMakeLists` 与 `bfc_ui_viewers` 4 微库解耦 · 全 11 工作流 100% 体验统一与 23 条防旁路机审 + 运行时契约矩阵 · BC5 纯本地短板最终补完：多级文件夹会话树与规则继承 / 文件夹双进度条批量抽屉与一键重试 / 文本 `F6` 可视化手工对齐与行书签 / 表格列显隐拖拽重排与浮点相对容差 · 零固定等待测试 / `v8.x–v9.1.0` 迁移冻结夹具 / 50 轮全 11 工作流零泄漏压测 / 沙盒静默安装 E2E / `.pdb` 符号归档 · 全仓 `5,682/5,682` 英文商业级润色与死代码清扫 · 77/77 离屏 + 74/74 实窗 CTest + `2,197` 畸形 + `67` 工作流 + `21` GB 级大样本 + `104/104` 双语 DPI 实窗全绿 · 安装包 `16.73 MiB` / 便携目录 `47.05 MiB`）**

- **架构手术式解耦、编译隔离与热点拆解（Batch 1）**：
  - 将 `Source/CMakeLists.txt`（1,911 行巨石）拆分为根文件 + 11 个模块化子 `CMakeLists.txt` 并联动 `dev.ps1 -Affected` 精准映射受影响构建目标；拆出 `apptheme_tokens.h` / `apptheme_dialogs.h` / `shellstatus.h` 砍断高频公共头扇出；
  - 切断 `bfc_ui_kit -> bfc_application` 反向依赖，将 `bfc_ui_viewers` 拆为 4 个物理隔离微库（`archive`/`executable`/`media`/`registry`），核心层拆出 `bfc_algo_archive` / `bfc_algo_table` / `bfc_table_adapters`；提前拆解 6 个临红线热点文件。
- **全 11 工作流 100% 体验统一与架构防旁路落地（Batch 2）**：
  - 一次性清零 11 项跨工作流不一致：全 11 页统一右下角 `14px` 自适应 `ShellStatus`、顶栏取消按钮、`CompareShellHeader` 路径栏、`persistHeaderWidths()`/`persistSplitter()`、`installStandardShortcuts()`/`installLinkedFontZoom()`、`SegmentedGroup`、`Ctrl+F`/`Esc` 焦点闭环、主视图右键菜单、`EmptyStateOverlay`、`ToastWidget` 与全 11 套 `SessionRulesDialog`（补齐 PE / 媒体规则弹窗并清除 `TextMergePage` 旧式 `rulesWidget_` 坏先例）；
  - `audit_perf_hotpaths.py` 新增 3 条防旁路机审规则（**23/23 规则 0 违规** + 23/23 `--self-test` 全绿），新增基于 `workflowfactory` 的全工作流运行时契约矩阵 `test_workflow_maturity_contracts`。
- **BC5 纯本地专业短板最终补完（Batch 3）**：
  - **首页多级文件夹会话树与规则继承**：支持多级嵌套目录、拖拽整理与子会话继承父目录过滤/比较规则（100% 兼容历史扁平会话）；
  - **文件夹批量操作进度抽屉（`FolderBatchProgressDrawer`）**：总进度 + 当前文件双进度条、实时吞吐速率、预估剩余时间（ETA）及可交互失败/跳过文件列表一键重试；
  - **文本可视化手工对齐（`F6`）与行书签**：跨栏锚定强制对齐（覆盖自动对齐）以及 `Ctrl+F2` / `F2` / `Shift+F2` / 编号书签与沟槽点击跳转；
  - **表格列显隐/拖拽重排与数值浮点容差**：双栏表头同步拖拽重排、一键仅显示差异列/恢复默认列布局，以及全局与单列绝对/相对浮点容差。
- **商业级 QA 体系、英文商业润色、死代码清扫与三路对抗复审（Batch 4–6）**：
  - 补强 5 个薄弱 `t2_ui` 套件并全仓清零 `62` 处固定 `QTest::qWait`/`sleep`；冻结 `v8.x`/`v9.0.0`/`v9.1.0` 迁移夹具（`test_config_migration`）；新增 50 轮全 11 工作流资源零泄漏压测；落地 Inno Setup 沙盒静默安装/升级/卸载 E2E（`test_installer_e2e.ps1`）、`.pdb` 符号随版归档（`archive_symbols.ps1`）、崩溃恢复引导与 Authenticode 签名钩子（`sign_artifacts.ps1`）；
  - 完成全仓 `5,682/5,682` 条英文文案母语润色与 4 卷 22 主题双语离线帮助同步；三路独立对抗复审 + 全仓死代码/过时文档审计清零全部 8 P1 + 7 P2（含批量重试日志保护、表格相对容差继承、拖拽 `QDrag` 生命周期、分组冲突防覆写、规则弹窗溢裁、`en_US` 零 CJK / 零 `&` 助记符异常与暗色 WCAG `≥ 6.3:1`）及过时配置/脚本/死 QSS/0 调用接口（`79a994b`），复审三路均签收 **GO（0 P0 / 0 P1）**。

---

## v9.1.0（2026-12-31 · 构建号 `20261231_113300` · Tag `v9.1.0`）

> 主题：**全表面 100% Apple 视觉统一 × BC5 纯本地重度微操封顶版（Batch 1–6 全量交付 + 双路独立对抗复审双 GO · 0 P0 / 0 P1 · 交互式 Text Details / 三方就地决策流 / 选区草稿对比 / 18px Bezier 差异连接带 · 文件夹差异搜内容 / 批量容错队列 / `@script.txt` 导出向导 / 表格格内直编与关键列冻结 / 双边 HexInspectorBar / 图像框选测量与多帧动图 · 全仓 QTreeView/工具栏/4 大原生弹窗 100% Apple 化 · 帮助中心精修 / 暗色高密度 WCAG 校准 / Apple 极简双主题安装器 · 75/75 离屏 + 72/72 实窗 CTest + `5,495/5,495` 零漏译 + `2,197` 畸形 + `67` 工作流 + `21` GB 级大样本 + `104/104` 双语 DPI 实窗全绿 · 安装包 `16.65 MiB` / 便携目录 `46.82 MiB`）**

- **文本与三方合并“BC5 重度微操”封顶（Batch 1）**：
  - 交互式底部 **`TextDetailBar`**：替换静态截断标签，实现横向同步滚动、无占位符选中复制、UCS-4 码点级上下字符精确对齐与「字符对齐 / UTF-8 Hex」切换；
  - **三方文本合并就地决策流**：在冲突块头直接绘制就地快捷采纳胶囊（左 / 右 / 左+右 / 右+左），点击底部输出行即时反亮其来源侧（左 / 右 / 基准）；
  - **局部选区比较（Compare Selection）**与 **中央 `18px` 平滑差异连接带（Bezier Ribbon）**：选中片段零临时文件拉起纯内存草稿对比，双栏与三方合并映射带帧耗时锁死 `< 2.0 ms/帧`（实测 `1.08–1.20 ms/帧`）。
- **文件夹 / 表格 / 二进制 / 图像“BC5 剩余短板”封顶（Batch 2）**：
  - 文件夹新增异步流式 **「在差异文件中搜索内容（Find in Files）」**（正则/大小写/UTF-8/UTF-16/范围筛选 + 结果树一键直达目标行）与 **单文件容错队列**（遇占用或权限异常支持重试 / 跳过 / 全部跳过 / 取消并记入日志）；
  - 新增 **会话一键导出 `@script.txt` 向导**（预览/复制/保存脚本与 `Compare.com` 命令行，支持参数化路径、演练模式与 Windows 路径反斜杠安全转义）；
  - 表格比较升级 **真·格内直接编辑**（`Enter`/`Tab`/`Esc` + 绑定文件与工作表的 `Ctrl+Z`/`Ctrl+Y` 安全撤销重做）与 **关键列冻结**；
  - 二进制 **`HexInspectorBar`** 升级为同屏左右双边对照解码并标红差异字段；图像比较新增 **8× A/B 放大镜**、支持旋转/翻转变换的 **局部像素框选测量（ΔRGB / CIE Lab ΔE / 差异率）** 与 **多帧 GIF / WebP / 多页 TIFF 逐帧对比**。
- **全仓 100% Apple 化底座与 4 大原生弹窗升级（Batch 3）**：
  - 统一全仓 `QTreeView` / `QListWidget` 选中、悬停与失焦态（`INACTIVE_SELECT_BG` 浅/深色 WCAG `≥ 4.5:1`），消除 `ArchiveComparePage` 与 `#helpNav` 缩进槽断裂；清扫工具栏与 `NoFrame` 视口多余硬边框；通过 `AppleProxyStyle` 升级下拉框胶囊、排序箭头、微调器与滚动条；
  - 替换 4 类 Qt 原生系统弹窗：全新 **`ApplePrintPreviewDialog`**（引入 `printbus::createPreviewPrinter()` 本地虚拟打印机单一真源彻底根治离线物理打印机 Print Spooler 阻塞弹窗 + 暗色画布适配）、现代 **`AppleColorDialog`**、统一 Apple Alert 语义徽章 **`QMessageBox`** 与轻量 **`QInputDialog`**；清零全仓重复 `- Compare` 窗口标题后缀。
- **帮助中心精修、外围触点、横切收口与对抗审查（Batch 4–6）**：
  - 精修 `HelpDialog`（无边框分组顶栏、300px 目录树自绘单一圆角胶囊与中性灰图标、`Ctrl+F` 页内高亮查找与 `Ctrl+滚轮` 缩放）；校准暗色高密度差异叠加态 WCAG `≥ 4.5:1`；升级 PDF 图像圆角卡片；定制 100%/150%/200% × 浅/深色自适应 3 步极简 Inno Setup 安装器；
  - `local-source-path` 正则下沉 `lint_diff.ps1`，新增 `sync_package_manifests.ps1` 自动校验 Winget/Scoop 清单；全量 `5,495/5,495` 中英双语零漏译、4 卷中英帮助文档同步更新并新增永久防复发单测；双路独立对抗审查清零全部 1 P0 + 13 P1 + 6 P2（`826e184`），双路复审 **GO（0 P0 / 0 P1）**。

---

## v9.0.0（2026-12-29 · 构建号 `20261229_114745` · Tag `v9.0.0`）

> 主题：**开源完全体大版本（Batch 1–6 全量交付 + 双路独立对抗复审双 GO · 0 P0 / 0 P1 · 架构解套与 10 项静默缺陷清零 + 静态 `ZSTD`/`LZ4` · BC5 最后 4 块高频日用短板封顶 · `Compare.com` 控制台转发器与真零写注册表便携模式 · 全链路中英双语 i18n · 4 卷 22 主题 BC5 级双语离线 `F1` 帮助中心 · 150% DPI 开源门面、自动发包与 Winget/Scoop 清单 · 75/75 离屏 + 72/72 实窗 CTest + `5,356/5,356` 零漏译 + `2,197` 畸形 + `67` 工作流 + `21` GB 级大样本 + `104/104` 双语 DPI 实窗全绿 · 安装包 `16.43 MiB` / 便携目录 `46.48 MiB`）**

- **架构解套、10 项静默缺陷清零与 `ZSTD`/`LZ4` 支持（Batch 1）**：
  - 抽离 `WindowSessionController`、`ArchiveResultModel` 与 `ArchiveTreeModel`，彻底解套 `CompareWindow` 与 `ArchiveComparePage` 单类行数预算；
  - 一次性根治 10 项核心与外围静默缺陷并配回归单测：① `foldermerge` 拒访目录记录 `ReadError` 不再静默跳过；② `@script.txt` `sync` 完整透传 `criteria`、`folder-merge` 保留 `filter` 并拒绝未知 `option`；③ `Compare.iss` 静默升级防旧版卸载弹窗挂死；④ TortoiseGit 补 `--new-window`、修清理与 SVN 含空格路径提示；⑤ `PagedTextPatch` 采纳复用单只读句柄消除 `CreateFileW` 风暴；⑥ 分屏打印取聚焦页、消除 `TextMergePage` `Alt+Shift+R` 冲突与 `"save"` 死 ID；⑦ `RegSnapshot` 转义多行 `REG_SZ`、图像补 WIC EXIF 方向与 `>64 MP` `allocationLimit`；⑧ 双向同步接入 `prev.crc32` 冲突检测；⑨ VBR MP3 启用 Xing/VBRI 解析与 `\\?\` 长路径；⑩ `AtomicDocumentWriter` 深化编码嗅探并贯通快照防篡改校验；
  - 静态 `libarchive` 启用原生 `ZSTD` / `LZ4` 支持（`.tar.zst` / `.zst` / `.tar.lz4` / `.lz4` / Zstd-ZIP）。
- **Beyond Compare 5 最后 4 块高频日用短板封顶（Batch 2）**：
  - 表格比较升级可视化列规则面板（勾选键列/忽略/不重要、列映射、单列类型与容差），解除孤立行拦截支持跨侧插入缺失行与删除多余行；
  - 文件夹比较新增右键「与…对齐（Align With）」与「仅对选中项按内容比较（Compare Contents…）」、规则复用可视化 `TextImportanceRulesPanel`、同步升级为可筛选并逐项勾选取消的完整动作预览视图；
  - 三方文本合并新增独立「上一处/下一处差异」导航（与「冲突」区分）并补齐不重要文本与等价替换规则；
  - 壳层新增可选经典菜单栏开关（支持 `Alt+F/E/S/V`）、核心快捷键扩充至 39 项、无修改临时只读标签静默关闭。
- **Windows 专业终端与零注册表便携生态（Batch 3）**：
  - 新增纯 Win32 轻量控制台转发器 **`Compare.com`**（自动优先 `.COM > .EXE`，CLI 同步 stdout/stderr、`Ctrl+C` 与 `0/1/2/3` 退出码，GUI 启动即释放终端，`--merge`/`--wait` 阻塞等待）；CLI 支持 `-h` / `--help` / `/?` / `-v` / `--version`；
  - `Compare.iss` 新增可选「添加到用户环境变量 `PATH`」与 Windows `App Paths\Compare.exe`（`Win+R` 直启）；补齐 `CompareShellExt.dll` `VERSIONINFO`、`Compare.manifest` CMake 版本同步与 `<activeCodePage>UTF-8</activeCodePage>`；便携包内置 `portable.flag` 实现真零写注册表便携模式并在设置页展示状态。
- **全链路中英双语 i18n（Batch 4）**：
  - 统一收口全仓 GUI、核心报错、CLI、`Compare.com`、`CompareShellExt.dll`、HTML 报告与双语安装向导至 `i18n::tr()`，建立 `Source/translations/compare_en_US.ts` → `lrelease` 内嵌 `.qm` 与 `sync_i18n.py --check` 零漏译守卫；
  - `QTranslator`（`compare_<lang>.qm` + `qtbase_<lang>.qm`）前置到 `CompareWindow` 构造前加载；设置页落地一键无损重启切换语言（保存工作区 `<0.3s` 恢复，零中英混杂），英文态自动切 `Segoe UI Variable`，右键扩展每次弹出实时读取语言；扩展中/英 × 100%/150% DPI 实窗矩阵验收。
- **BC5 级双语离线 `F1` 帮助中心与开源发布门面（Batch 5–6 & Audit）**：
  - 交付进程级真单实例非模态双语离线 `F1` 帮助中心（后退/前进/主页/打印、可拖拽 4 卷 · 22 实操主题 `QTreeView` 目录树、全文搜索高亮、面包屑、章节内目录、相关主题跳转、弹窗级 `F1` 上下文直达、浅/深主题自适应与「关于」页 GitHub 纯外链，100% 离线零联网）；
  - 交付 150% DPI 真实样本图集、中英双语 `README.md` / `README.zh-CN.md`、`SECURITY.md`、双语 `CONTRIBUTING.md`、GitHub Issue/PR 模板、`.github/workflows/release.yml` 自动发包流水线与 Winget / Scoop 清单模板；双路独立对抗审查清零全部 P0/P1/P2（`ea0a37e`），双路复审 **GO（0 P0 / 0 P1）**。

---

## v8.0.1（2026-12-28 · 构建号 `20261228_224800` · Tag `v8.0.1`）

> 主题：**全局质量清零、全工作流对标 Beyond Compare 5（BC5）与丝滑体验封顶版（Batch 1–4 全量交付 + 独立对抗审查复审 GO 0 P0 / 0 P1 · 安全防线/GPLv3 `LICENSE`/MSVC `GUARD_CF+CETCOMPAT` 零路径泄露 · 全局 `QComboBox`/`SegmentedGroup`/窄列宽与主题切换卡顿根治 · 9 个 `SessionRulesDialog` 去引擎黑话与 BC5 可视化规则表 + 离线 `F1` 帮助中心 + 19/19 热路径永久机审 · 75/75 离屏 + 72/72 实窗 CTest + 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿 · 安装包 `16.01 MiB` / 运行目录 `45.44 MiB`）**

- **安全防线、开源合规、二进制加固与测试纯净隔离（Batch 1）**：
  - 根治外部转换器 OS 命令注入（`externalconverter.cpp` / `externalconverterdialog.cpp`：全面切至环境变量 `COMPARE_INPUT_FILE` / `COMPARE_OUTPUT_FILE` 传参并主动拦截危险 `%s` / `%COMPARE_INPUT_FILE%` 模板）；`.bfcconfig` 导入的外部转换器默认强制禁用并弹窗警示审核；补齐全局 `QToolTip` HTML 转义、XLSX/ODS/DOCX 64 KiB 真流式解压上限防伪造头 ZIP 炸弹，以及 Git 配置 POSIX 元字符与 `.gitconfig` 引号安全转义；
  - 随包分发根目录 GPLv3 `LICENSE`，MSVC 启用 `/guard:cf`、`/CETCOMPAT`、`/Brepro`、`/PDBALTPATH:%_PDB%`、`/ffile-prefix-map`（`audit_install.ps1` 成品总安检实测 `GUARD_CF+CETCOMPAT`、`pathLeak=0`、`appxPng=OK`）；全仓测试隔离统一收口 `COMPARE_CONFIG_FILE`，`lint_diff.ps1` 修正顺序并新增本地 Markdown 死链校验。
- **全局丝滑手感、通用控件 Bug 根治与 Windows 外围生命周期闭环（Batch 2）**：
  - 根治 `apptheme_qss.cpp` 导致的全局 `QComboBox` 弹出菜单截断与误现滚动箭头，消除全部 `SegmentedGroup` 鼠标点击双焦点框，放宽文件夹/三方合并/注册表窄列宽杜绝省略；
  - 全仓大视图统一 `QHeaderView::Fixed` / `uniformRowHeights(true)` + `ScrollPerPixel` + `smoothscroll::linkPair()`，清零 `ResizeToContents`、无上限 `expandAll()` 与 `paintEvent` 耦合；根治主题切换重入卡顿（同明暗 `setStyleSheet == 0` 耗时 `0 ms`，跨明暗仅 1 遍更新并消除同步多遍 `rehighlight()` 风暴）；
  - 补齐 Win11 `AppxManifest.xml` PNG Logo、`Compare.iss` 卸载失败中止与 `restartreplace`、`git difftool --new-window`、忙碌标签不丢 IPC/拖入、唤醒保留最大化态、PowerShell 5.1 UTF-8 防乱码、只读便携目录提示与崩溃恢复引导。
- **BC5 工具栏与会话规则 100% 对标、全软件人话通扫与 i18n 地基（Batch 3）**：
  - 精简高频工具栏为 BC5 秩序，全部 9 个 `SessionRulesDialog` 彻底移除底层引擎参数（后台自动最优适配），文本重要度与替换升级为 BC5 同款可视化表格并同步运行态禁用与取消还原；
  - 全软件界面、报错、安装器、右键脚本与弹窗 100% 说人话清零内部黑话；拆除 3 处中文文案判逻辑/持久化地雷并建立 `i18n` 薄翻译转发与共享语言键地基（默认 `zh_CN`）。
- **仿 BC5 离线 `F1` 帮助中心、永久守卫与对抗审查（Batch 4 & Audit）**：
  - 升级 `HelpDialog` 为仿 BC5 非模态单实例独立离线帮助中心（8 章节目录、实时搜索高亮、按当前工作流上下文直达、浅/深主题自适应与完整 GPLv3/Qt LGPLv3/12 静态库许可声明）；
  - `audit_perf_hotpaths.py` 新增 5 条永久机审规则（**19/19 规则 0 违规**），新增 `test_v801_ux_security` 覆盖动态弹出层/列宽/安全对抗/双进程 IPC/真 `git config` 往返；前置独立对抗审查抓出并清零 1 P0（`Compare.iss` `[Code]` 注释）与 4 P1 及 3 P2，复审 **GO（0 P0 / 0 P1）**。

---

## v8.0.0（2026-12-28 · 构建号 `20261228_074000` · Tag `v8.0.0`）

> 主题：**架构瘦身、BC5 高频微操封顶、代差双引擎（树级三方结构化语义合并 + 百万行表格 UTF-8 Arena & `>64 MiB` 大文本流式采纳写盘）与魔鬼边界终极稳健版（Batch 1–4 全量交付 + 双路独立对抗审查复审 GO 0 P0 / 0 P1 · 全仓 569 `.cpp` `OVER_900_CPP = 0` · 50 万行 CSV 内存降约 86% 至 `97.34 MiB` / `0.065 ms/帧` · `>64 MiB` 补丁层流式原子写盘 · 实窗 52 轮大标签 GDI `23→23` / 句柄 `833→834` / 存活堆 `13.27→13.67 MiB` 零泄漏 · 74/74 离屏 + 71/71 实窗 CTest + 44/44 T1 ASan + 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿 · 安装包 `15.92 MiB`）**

- **临红线瘦身、除刺与 BC5 高频微操封顶（Batch 1）**：
  - 将全部 12 个 `1,001–1,048L` 核心 `.cpp` 按高内聚职责拆至 `≤ 850L`，全仓 569 个生产 `.cpp` 与 249 个 `.h` 实现 `OVER_900_CPP = 0` / `OVER_300_H = 0`；补齐全部剩余 `*SessionState` 强类型会话状态并清零归档只读过时文案与快照交互断点；
  - 落地 BC5 高频微操封顶：文件夹右键一键排除扩展名/文件名/目录、一键仅展差异目录、目录快照显性工作流、树内展开归档操作优化；表格列头右键直配键列/忽略/不重要/容差；文本“框选一键标为不重要差异”与“仅在差异行内查找替换”。
- **代差壁垒 #1：多文档 YAML 树视图 + 树级三方结构化语义合并 + `git mergetool`（Batch 2）**：
  - 补齐多文档 YAML（`---`）树形语义视图，落地键序无关、数组智能匹配、格式化噪音免疫的树级 3-Way Semantic Merge 引擎（JSON / YAML 含多文档 / XML / TOML / INI）与注释/格式保留回写；
  - 交付三方合并树节点级交互面板 `StructuredMergePanel`、CLI `--text-merge --structured` 与 `git mergetool` 阻塞/退出码契约（支持自动合并 `Ctrl+S` 直存、4 参数文件夹合并回调与缺失 `$BASE` 兼容）。
- **代差壁垒 #2：百万行表格 UTF-8 Arena + `>64 MiB` 大文本流式采纳写盘 + ZIP64 写回（Batch 3）**：
  - 新增紧凑连续 UTF-8 字节池 `TableTextArena`（50 万 × 6 CSV 峰值估算内存 **`97.34 MiB`**，较旧 `QStringList` 降约 **86%**，虚拟视口 **`0.065 ms/帧`**）；
  - 为 `>64 MiB` 分页虚拟文本画布引入行级 Piece Table 补丁层 `PagedTextPatch`（逐差异块左↔右精确采纳、256 步撤销/重做、`std::mutex` 线程安全索引、后台 `AsyncTaskHost` 128 KiB 零重编码流式原子写盘，100% 守护原 BOM/编码/换行符与写盘四重不变量）；
  - 产品化 `--cli-batch-stdin` 高速 JSONL 管道协议；补齐原生 ZIP64 读写与自动升级写回；`>64 MP` 超大图流式支持水平/垂直翻转与 180° 旋转，90°/270° 友好降级并保留画布。
- **魔鬼边界终极压测与双路独立对抗审查收官（Batch 4 & Audit）**：
  - 新增永久套件 `test_devil_boundaries_core` 与 `test_devil_boundaries_shell`，覆盖真实 Win32 窗口 52 轮大标签开合内存/GDI/USER/OS 句柄零泄漏、高频 `F5`/取消/关标签/拖入竞态、`>280` 字符超长路径、Emoji/CJK Ext-B、Win32 独占锁、只读/ACL 拒访目录与 NTFS 联接环；跑通 `run_corpus_stress.ps1` 真实语料压测零崩溃零挂死；
  - 压测与双路独立对抗审查抓出并根治 `QTabBar` `CloseButton` 每标签泄漏、`bincompare` 超长路径打开失败以及 5 项 P0（`PagedTextPatch` UTF-8 BOM 注入、多文档 YAML 自赋值 UAF、`StructuredMergePanel` 撤销 UAF、保存失败索引破坏、`PagedTextIndex` 跨线程竞争）与 10 项 P1，双路复审 **GO（0 P0 / 0 P1）**。

---

## v7.11.0（2026-12-27 · 构建号 `20261227_191500` · Tag `v7.11.0`）

> 主题：**BC5 零配置全面超越、文件夹跨格式管线与边扫边看、12/12 全工作流差异地图、突破 `64 MiB` 超大文本分页虚拟画布与冷启动加速版（Batch 1–4 全量交付 + 独立对抗审查 7 P1 清零复审 GO · 173k 文件流式 JSON 峰值 WS `739 → 130.2 MiB` · 324 MP 天文原图流式比对零超时 · `>64 MiB` `QGlyphRun` 分页双栏流畅滚屏 · 首帧延迟初始化与冷启动硬预算 · 72/72 CTest · 43/43 T1 ASan · 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿）**

- **文件夹反超 BC5 与跨格式内容管线（Batch 1：`Source/src/{text,folder,cli}/` + `Source/ui/folder/`）**：
  - 新增统一内容提取与结构化归一化管线 `FileContentPipeline`（`filecontentpipeline.{h,cpp}`），贯通文件夹规则比对、文本比对与 CLI（`--compare-rules` / `--no-rules-structured`），自动覆盖 DOCX/PPTX/ODT/RTF/PDF 文本提取（无可提取文本的扫描 PDF 自动回退原始字节比对）、JSON/YAML/XML/TOML 结构化归一化、源码词法与外部转换器，严守 A5 隔离；
  - 文件夹扫描升级慢盘渐进式「边扫边看」（`foldercomparer_stream.cpp` + `onBatch` 33 ms / 64 条节流与 `FolderScanCache::hasCached()` 缓存命中直出）；CLI 文件夹 JSON 报告改为流式输出（`writeFolderResultJson`），173,240 文件真实样本 `linux_large_pair` 峰值工作集由 `739 MiB` 压降至 **`130.2 MiB`**（`3.54s`）；
  - 新增默认折叠、记忆状态、一键展开的文件夹内联快速预览栏 `FolderQuickPreviewPane`；收口 BC5 零配置默认（`ignoreDstHour=true`、`rulesStructuredNormalize=true`、同步默认安全更新右侧 `UpdateLeftToRight` + 含删除项二次量化确认）；抽薄 `foldercomparepage.h` 至 `177` 行。
- **12/12 差异地图、BC5 零配置默认收口与 324 MP 图像流式修复（Batch 2：`Source/ui/` + `Source/src/{table,media}/` + `Source/installer/`）**：
  - 补齐 12/12 全工作流差异地图：文本一键缩略图、三方合并缩略图、图像缩放悬浮 Navigator（`NavigatorSourceKey` 平移免重绘 + 旋转/翻转差异框同步）与三方文件夹合并右侧差异地图条；
  - 全部 `SessionRulesDialog` 统一底部「仅当前视图 / 同时设为以后默认」（直连 `sessiondefaults`）；表格新增分隔符自动嗅探与智能表头/键列对齐（同标签切换文件自动复位推断态）；文本新增次要差异分层与空白草稿粘贴即比；
  - 修复 `324 MP` 超高分辨率图像 `--image-compare` 超时卡死缺陷（WIC 滑窗分条流式解码 + 单遍 `<=4096×4096` 有界预览图 + 按侧独立 EXIF 旋转解码 + `>16 MP` 温和提示）；Inno Setup 新增首装可选右键菜单任务（`checkedonce`）；抽离 `ImageSessionState`、抽薄 `textcomparepage.h`、清理 `CompareWindow` 历史 QML 遗留胶水。
- **突破 `64 MiB` 超大文本分页虚拟双栏画布（Batch 3：`Source/src/text/` + `Source/ui/text/`）**：
  - `≤64 MiB` 保留原有成熟实时编辑与原子写盘链路零回归；`>64 MiB` 自动切入自研 `QGlyphRun` 恒定低内存分页虚拟双栏只读视图（`sharedreadfile_win` / `pagedtextindex` / `virtualtextpainter` / `virtualtextpane` / `textvirtualcoordinator`），支持 64 位偏移分页索引、`>2 MiB` 超长单行滚动块安全解码、行号、差异/行内高亮、地图条跳转、无重入竞态流式查找、选区复制、F5 同文件原位刷新、`prevSection`/`nextSection` 导航及切出/关标签秒释 OS 句柄。
- **冷启动提速、可观测性与独立对抗审查收官（Batch 4 & Audit：`Source/ui/shell/` + `Source/compare_app/` + `Source/tests/`）**：
  - 新增 `--profile-startup` / `--profile-startup-exit` 轻量启动探针 `StartupProfiler` 与首帧后延迟初始化队列（延迟 `QTranslator`、主页首帧前 0 次 `.bfcsession` 磁盘读取、延迟创建隐藏菜单图标，并将 `SingleInstanceIpc` 移至窗口显示前）；新增永久冷启动预算测试于 `test_perf_budgets`；抽薄 `winhandle.h` 至 `192` 行；
  - 授权加固 `gate.ps1` 增加 `ctest --no-tests=error` 并同步 `.github/workflows/ci.yml` SHA-256；完成前置独立对抗审查，清零 7 项 P1 缺陷与 EXIF+324 MP 混比问题，复审 **GO（0 P0 / 0 P1）**。

---

## v7.10.0（2026-12-26 · 构建号 `20261226_120500` · Tag `v7.10.0`）

> 主题：**高性能 × 120Hz 极致流畅 × 低内存低开销架构与全交互精修版（5 批全量交付 + 两轮独立对抗审查 0 P0 / 0 P1 · 14 条热路径静态规则 69 → 0 违规清零并接入 `lint_diff`/pre-commit · `HexViewPainter` `QGlyphRun` 批绘 `1.05 ms/帧` · 4K `800%` 图像卷帘 `0.509 ms/帧` · 20k 差异概览条 `0.013 ms/帧` · 50k 高差异文本滚动 `1.628 ms/帧` · 12 页防闪白原位重比与统一交互闭环 · 新增永久性 `test_perf_budgets` & `test_ux_contracts` 套件 · 72/72 CTest 全绿）**

- **壳层、配置镜像与原生融入底座（Batch 1）**：
  - `SettingsStore` 建立线程安全内存镜像与批量写回防抖，4,000 次热读配置仅 `5 ms` 且磁盘打开 `0` 次；全仓统一单层 `qApp` 缓存 QSS（窗口 `styleSheet()` 为空串）；`CompareWindow` 全局 `qApp` 事件过滤器前置 `O(1)` `event->type()` 早退；
  - 嵌入 Windows 原生清单（`longPathAware` + `PerMonitorV2`）与单实例 IPC 标签复用；`SmoothScrollAnimator` 响应滑块拖拽/外部滚动立即让位不再打架；引入 `150 ms` 防闪烁忙碌提示与全 12 页 `smartDialogDir` 智能目录记忆；统一全页单 `Esc` 责任链与引号路径规范化；`PairedResultView` 固定行高与异步会话预取。
- **通用 DPR 概览缓存、二进制与图像 120Hz 热路径（Batch 2）**：
  - 新增通用 DPR 感知 `CachedOverviewLane` 离屏缓存，`DiffOverviewWidget` 20,000 差异单帧渲染压至 **`0.013 ms/帧`**（含 1.0→2.0 DPR 精确像素重建）；
  - 二进制 `Chunks` 升级持久共享只读句柄（4 MiB 200 次随机读 `0 ms`、`deviceOpens = 0`）+ `256 KiB` 滑窗页缓存 + Windows 关标签句柄确定性释放（含挂起后恢复路径修复）；`UndoStack` 新增块级 `BlockCommand`（1 MiB/16 MiB 覆盖 `1 ms`、`undoCount = 1`）；抽出 `HexViewPainter` 采用 `QRawFont` + `QGlyphRun` 按色批绘，4.7 MB 全差异视口单帧从 `2.57 ms`（并发 `6.13 ms`）优化至 **`1.05 ms/帧`**；`>4 MiB` 保存升级后台原子流式写盘（启动失败安全解锁恢复）；
  - 图像对比升级单次解码、瓦片棋盘格画刷、视口裁剪 DPR 缓存与隐藏并排页跳过渲染，4K 图像 `800%` 卷帘 **`0.509 ms/帧`**、F7/F8 差异框叠加切换 **`0.165 ms/步`**，单侧预览全异步化。
- **文本与三方合并视口切片与内存封顶（Batch 3）**：
  - 文本高亮升级视口切片 `ExtraSelections`（10k 行 / 5k 差异仅 **`32`** 个）、后台对齐预处理后单次 `setPlainText`（`== 1`）、50k 行高差异滚动 **`1.628 ms/帧`**；消除 `toPlainText().isEmpty()` 整文档拷贝、大文件软换行惰性排版、结构化树自动展开上限 `≤ 2,000` 节点（超限仅展开差异）、三方合并冲突区虚拟化与异步合并预览。
- **表格、文件夹/同步/归档与 `AsyncTaskHost 2.0`（Batch 4）**：
  - `AsyncTaskHost` 统一 33 ms 进度节流（100,000 次紧循环仅放行 **`1`** 次 + 终态必达）与非阻塞取消；
  - `TableGridModel` 去正则扫描对齐与单次背景绘制（50k 行 1,250 格 **`0.228 ms`**）、`TableResultModel` 同列排序幂等短路（**`0.0001 ms`**）、懒建摘要表；
  - `FolderResultModel` 去 `QFileInfo`/重复时间格式化/热分配（50k 项 2,000 格 **`1.463 ms`**）；清零全仓非虚拟 `QTableWidget`/`QTreeWidget`；`FolderSyncPanel` 冲突覆写改为纯内存态刷新并清理取消/隐藏竞态；全仓过滤防抖与归档/预览异步化。
- **全 12 页体验收口、永久性能/交互门禁与两轮对抗审查（Batch 5 & Audit）**：
  - 全 12 页防闪白原位重比、三级反馈、破坏性确认默认取消、关标签回收、`WidgetWithChildrenShortcut` 分屏快捷键隔离；
  - 新增静态热路径秒检 `audit_perf_hotpaths.py`（14 条规则清零 **`69 → 0`** 违规并接入 `lint_diff.ps1`/pre-commit）与永久 CTest 套件 `test_perf_budgets`、`test_ux_contracts`；完成两轮独立对抗审查，清零全部 4 P0 / 6 P1 缺陷并确立「L2 发布前置独立对抗审查」长期工程铁律。

---

## v7.9.1（2026-12-25 · 构建号 `20261225_211800` · Tag `v7.9.1`）

> 主题：**全软件可点击 UI 表面穷举巡检与深度体验精修补丁版（12 大工作流满载真实样本 × 全部 13 个独立弹窗 + 2 个内联弹窗 × 全部 9 个 `SessionRulesDialog` 全子页签 × `SettingsDialog` 全 6 页签 × `HelpDialog` 全 5 页签 × 菜单与运行时浮层 · 浅/深双主题 × 100%/150% DPI 累计 154+58 张截图独立视觉审计与机审 0 P0 / 0 P1 清零）**

- **4 项 P0 严重体验与渲染缺陷根治**：
  - **深色模式三方文件夹合并行背景修复**：覆写 `FolderMergePage::applyPreferences()`，切换深浅主题时实时重刷表格行背景色，彻底消除深色模式下白字配浅色马卡龙底不可读问题；
  - **PE / 版本比较分组标题缺字豆腐块根治**：将 `ExecutableResultModel` 分组行展开指示由易触发微软雅黑 Bold 缺字（`glyph=2785`）的 Unicode 符号升级为 `Qt::DecorationRole` 矢量 `apptheme::IconId::ChevronRight/ChevronDown` 图标（并同步替换 `FolderResultModel` 的 `U+2304` 字符为 `▾`/`▸`）；
  - **拖放引导浮层 `DropOverlay` 挂载修复**：将 `DropOverlay` 父级从 `SplitSessionView`（`QSplitter` 会接管子控件导致浮层被吞）迁移至顶层 `workspaceShell` 并同步窗口缩放几何，恢复 2 区 / 3 区虚线落区浮层清晰渲染；
  - **主页切回当前激活标签页修复**：连接 `QTabBar::tabBarClicked`，从主页点击当前已选中的标签页即可立即切回对应工作流，不再因 `currentChanged` 未触发而无响应；
  - **文本比较页关闭析构 Use-After-Free 修复**：在 `TextComparePage::~TextComparePage()` 中于 `std::unique_ptr` 成员销毁前先断开 `leftEdit_`/`rightEdit_`/`ignoreRegexEdit_`/`replacementRulesEdit_` 的 `editingFinished` 信号（并在 `refreshEncodingLabels()` 补空指针守卫），根治焦点停留在路径输入框时关闭文本页偶发触发 `0xC0000005` 崩溃的问题。
- **10 大类 P1 视觉对比度、窄栏自适应与弹窗一致性精修**：
  - **进度条 WCAG AAA 全区间对比度**：重构 `QProgressBar` 纯 QSS 配色（浅色柔和冰蓝填充 + 深字 11:1+、深色深蓝填充 + 亮白字 6.1:1+），根治 Binary / Table / Image / TextMerge / Media / Registry 浅色 100% 饱和蓝条黑字低对比度；
  - **分屏窄栏工具栏与状态栏精修**：修正 `ResponsiveCommandBar::updateMode()` 仅参考主窗口总宽的缺陷，在分屏窄栏下自动按自身容器宽度折叠次要按钮至「更多」菜单，杜绝按钮压扁为 `重...较`；在 `workflowux::ShellStatus` 统一引入 `ElidedStatusLabel`（覆盖主状态消息与全部指标项）并关闭文本状态栏折行，杜绝窄栏截断与纵向裁切；
  - **深色模式弹窗对比度与按钮顺序一统**：提升暗色 `Tokens::dangerText`（`#FF9B95`）与 `Tokens::textDisabled`（`#84848A`），修复 `BinaryReportDialog`（`{{ACCENT_TEXT}}` + 长路径换行）与 `TextRulePresetsDialog`（`tk.accentText` + 列表加宽）；在 `AppleProxyStyle::styleHint(SH_DialogButtonLayout)` 统一返回 `QDialogButtonBox::MacLayout` 并对齐全部手写弹窗底栏为一致的 `[取消] [主操作]`；
  - **高密度弹窗与 150% DPI 零溢流**：重构 `HomeSessionRail` 分组筛选芯片按真实像素宽度自动折行并省略；拆行优化文件夹规则 Tab 2（扩展属性与版本）与表格规则 Tab 1/2（`QGridLayout` 列映射/列规则 + 内存上限双行）并适配 `SessionRulesDialog` 150% DPI 尺寸，彻底消除双向滚动条；加宽 `SettingsDialog`（`1040×620`）与格式表列宽消除 8/8 行截断，统一 Tab 4 标题字重；
  - **图像视口、归档列距、Toast 与工程守卫**：`ImageComparePage::applyPreferences()` 同步刷新差异视口与棋盘格，消除折叠/展开侧栏后的视口偏右与多余滚动条；`ArchiveComparePage` `压缩后` 居中拉开列间呼吸带；`ToastWidget` 抬高避开 `TextFindBar` 按钮；`workflowux::setTabSequence` 增加同窗口守卫消除 Qt `setTabOrder` 跨窗口警告；新增永久性 CTest 全表面穷举守卫 `WindowTests::exhaustiveClickableUiAudit`。

---

## v7.9.0（2026-12-25 · 构建号 `20261225_201500` · Tag `v7.9.0`）

> 主题：**BC5 无缝手感统一、100% 纯 Apple 精修、本地高频闭环与极致瘦身版（四批完整交付 · 全 11 页工具栏统一 + Apple 分 Tab `SessionRulesDialog` · 纯 Qt Widgets Apple 主页卸载全部 QML/QtQuick/D3D 使绿色包瘦身约 `-65%` · 文本双栏代码缩略图 Minimap · 主窗口多标签左右分屏 Split View · Win11 Sparse MSIX 一级右键菜单设置卡 · 文件夹平铺/外部导出/打开方式 · 扩展 7 编码 + 无损 `Windows-1252` 写回 · 外部文件修改检测横幅 · 全可点击表面 100%/150% DPI 机审+视觉 0 P0/0 P1 · 独立只读对抗审查 20 项发现清零）**

- **全 11 页 UI 统一与纯 Apple 精修（Batch 1：`Source/ui/`）**：
  - 统一全 11 类工作流单行紧凑工具栏 4 段秩序与文案；沉淀 Apple 风格分 Tab `SessionRulesDialog` 取代旧式下砸抽屉；
  - 文本页路径栏下方升级为 20px 可点击元信息条（时间 · 大小 · 语言▾ · 编码▾ · LF/CRLF）；全 11 类工作流 100% 覆盖 `EmptyStateOverlay`（含毛玻璃底衬与精确双行换行）；图像比较支持侧栏一键折叠；
  - 全仓 45+ 处规则与弹窗开关升级 `ToggleSwitch`；标签栏升级 13px 图标 + 柔和圆点 `●` + 中键关闭；文件夹图标接入 `formatregistry` 单一真源；`DropOverlay` 支持三方合并三区拖拽；清零 UI 硬编码色值与固定尺寸。
- **纯本地高频功能闭环（Batch 2：`Source/src/` + `Source/ui/`）**：
  - 文本编码扩充 `Shift-JIS`、`Big5`、`EUC-KR`、`ISO-8859-1`、`UTF-32 LE/BE`，放开 `Windows-1252` 无损编辑写回并在 `AtomicDocumentWriter` 全通道前置不可表示字符检查，杜绝静默降级 `?`；
  - 文件夹比较补齐 **忽略目录结构（Flatten 平铺视图，同路径优先确定性配对 + 跨目录精确复制/移动）**、**复制/移动到外部文件夹（保留目录结构或平铺导出并防重名覆盖与日志冲突）** 及 Win32 `SHOpenWithDialog` **外部程序打开（Open With）**；
  - 新增窗口切回外部文件修改检测与顶部柔和横幅 `ExternalChangeBanner`（支持一键重载/忽略、自有单侧保存刷新基线、含 `#`/`!` 合法本地路径、非活动标签切换与分屏副标签检测）。
- **纯 Qt Widgets Apple 主页与包体极致瘦身（Batch 3：`Source/ui/shell/` + `Source/CMakeLists.txt`）**：
  - 将原 4 文件 QML 主页 1:1 重写为纯 Qt Widgets Apple 主页（`HomePageWidget`/`HomeSessionRail`/`HomeSessionDetailCard`/`HomeDropZone`，支持就地选中更新保双击与焦点、中间省略长路径 `ElidedPathLabel`），彻底删除 `QtQuick`/`QtQml`/`QtQuickControls2`/`QtQuickWidgets`/`d3dcompiler_47`/`dxcompiler` 依赖，并将 `vc_redist.x64.exe` 与压测工具移出绿色便携目录 `Compare/`，实现绿色便携包体 **~`-65%` 瘦身（`~127 MiB → ~44 MiB`）**。
- **高阶交互、Win11 一级右键、全表面巡检与独立对抗审查（Batch 4 & Audit）**：
  - 文本比较新增双栏可选 **代码缩略图（`TextMinimapWidget`）**（直接绘制全量 `diffMarks_` 杜绝大文件漏标、半透明视口透镜与点击/拖拽定位、会话持久化）；
  - 主窗口新增 **同窗多标签左右分屏（`SplitSessionView`）**（标签右键/命令面板一键分屏、50/50 布局、聚焦副屏 `Ctrl+S`/`F5` 与分屏区域 `DropOverlay` 精准定位）；
  - 修复 `AppxManifest.xml` `TargetDeviceFamily MinVersion="10.0.19041.0"` 与 `bump_version.ps1` 锚定校验，在设置集成页新增 **资源管理器与 Win11 一级右键菜单（ClassicCom / SparseMsix / 卸载）** 卡片（支持无 `pwsh` 机器自动回退系统 PowerShell 并即时响应取消）；`SmoothScroll` 同步原生显示器刷新率（60–240 Hz）；
  - 新增 `WindowTests::splitViewAndUiSurfaceAudit` 遍历全可点击表面并运行 `bfctest::auditWidgetTree()`（0 违规）与 100%/150% DPI 真字体视觉审验（0 P0 / 0 P1）；独立只读对抗审查定位 2 P0 / 9 P1 / 9 P2 共 20 项缺陷并全部修复固化单测。

---

## v7.8.0（2026-12-25 · 构建号 `20261225_171500` · Tag `v7.8.0`）

> 主题：**格式广度、专业对比维度与极限性能版（四轨并行自研 + 许可安全静态开源库融合 · 原生 Win32 文件夹引擎 10.9× 提速 · `.xls`/`.pptx`/`.odt`/`.rtf`/复杂 PDF 坐标重排 · 纯 `libarchive` 加密 ZIP 解密 · 图像单通道与感知色差 · 独立只读对抗审查 11 项发现清零 · `70/70` CTest · `43/43` T1 ASan · `4/4` QmlLint · `23/23` 自检 · `26` 棘轮/下限 · `21/21` 重构总账 · `1,518` 畸形 + `66` 工作流对 + `7` 超大样本全绿）**

- **文件夹极限性能与专业对比维度（Track A：`src/folder/` + `src/platform/` + `ui/folder/`）**：
  - 全新 Win32 `FindFirstFileExW`（`FindExInfoBasic` + `FIND_FIRST_EX_LARGE_FETCH` + `\\?\` 长路径）多线程扫描与 50 万级内存扫描缓存 `FolderScanCache`（切换规则/过滤零重扫、手动 `F5` 与磁盘变更自动失效）：5 万文件/侧快速扫描由 `3.46s` 降至 **`0.317s`（10.9× 提速、`157,744 files/s`）**，峰值私有内存由 `54.13 MiB` 降至 **`25.93 MiB`（-52%）**，取消延迟 `4ms`；50 万文件/侧 `1.55s`（`287.85 MiB`）；
  - 新增 **PE 文件版本**（`executablecompare::readPeFileVersionFast`，支持 `\\?\` 长路径与 `bfc_algo_core`/`bfc_algo_platform` 回调解耦）、**NTFS 文件/空目录属性（R/H/S/A）**、**符号链接/目录联接目标与硬链接比对**，以及 **高级文件夹过滤器 `FolderAdvancedFilterDialog`**（最小/最大文件大小、修改日期区间、NTFS 属性包含/排除）与全套 CLI/脚本选项（`--compare-versions`/`--compare-attributes`/`--compare-symlinks`/`--min-size`/`--max-size`/`--min-modified`/`--max-modified`/`--include-attributes`/`--exclude-attributes`）。
- **办公富文档广度、PDF 坐标重排与文本乱序对齐（Track B：`src/text/` + `ui/text/`）**：
  - 新增纯流式有界提取器：`.pptx`（按幻灯片序号提取正文、表格与演讲者备注）、`.odt`（`content.xml` 段落/列表/表格）、`.rtf`（完整状态机、`\uN` Unicode、`\ansicpg` 与 `\fonttbl` 字体字符集映射、跳过图片/对象等可忽略目标），并升级 `.docx` 提取覆盖页眉/页脚/脚注/尾注/批注；
  - 新增 PDF 页面坐标重排引擎 `document_extractor_pdf_layout.{h,cpp}`：追踪 `q`/`Q`/`cm`/`BT`/`Tm`/`Td`/`TD`/`T*`/`TJ` 坐标矩阵，正确处理多栏正文阅读序、表格 `\t` 分列、倒置 CTM 与内联图像（`BI ... ID ... EI`）跳过，同时独立 CMap 解压预算防挤占正文页；
  - 新增文本 **乱序对齐（`AlignMode::Unsorted`）**（GUI 下拉框、CLI `--align unsorted`、`@script` `criteria unsorted` 与会话往返全贯通）。
- **旧版 `.xls` 静态开源接入与表格高阶规则（Track C：`third_party/libxls/` + `src/table/` + `ui/table/`）**：
  - 纯源码静态编入 **`libxls v1.6.4`（BSD-2-Clause，0 预编译二进制）** 与 Win32 原生转码适配（替代 `libiconv`），补齐旧版 Excel `.xls`（BIFF5/BIFF8）多工作表、日期序列号/数字格式、合并单元格与 CP936/Latin-1/UTF-16LE 只读表格对比（单表 1,000,000 单元格安全上限守卫）；
  - 新增表格 **不重要列（Unimportant Columns）** 次要差异（`isMinor`）标记与“隐藏次要差异”一键切换、**无键乱序行对齐（`alignUnsortedRows`）** 及全套 CLI 参数（`--unimportant-column`/`--align-unsorted-rows`）。
- **纯 `libarchive` 加密 ZIP 解密与图像专业差异（Track D：`src/archive/` + `src/media/` + `ui/{viewers,image}/`）**：
  - 彻底删除 `archivecomparer_tar.cpp` 中残留的手写 ZIP 中央目录回退逻辑，实现 **100% 纯 `libarchive` 单轨**；启用 Windows CNG 支持 **ZipCrypto 与 WinZip AES-128 / AES-256 加密 ZIP** 会话级内存密码解密比对与安全提取（无密码对比绝不误判为相同；口令绝不落盘、绝不入报告、CLI 零回显）；加密 `.7z`/`.rar` 清晰返回中文解压指引；新增元数据免解压列表接口 `listArchiveEntryMetadata()` 保护 DOCX/PPTX/子树提取；
  - 图像对比新增 **单通道独立差异（R/G/B/A/RGBA）** 与 **人眼感知色差容差（CIE76 / Redmean）** 及 CLI `--image-channel` / `--image-perceptual`。
- **独立对抗审查与真实样本高压验收**：
  - 独立只读对抗审查定位 11 项跨层与边界问题（含无密码加密 ZIP 假相同、空目录属性丢失、扫描缓存失效、`libxls` BIFF8 拉丁字节错码、DOCX/PPTX 解压越界、PDF 双重解压与局部刷新遗漏）并全部清零固化单测；
  - 新增 63 份来自官方上游解析器测试集的真实 `.xls`/`.pptx`/`.odt`/`.rtf`/`.docx` 样本，`verify_v780_real_samples` 66/66 全绿、`test_real_samples.ps1 -Full -Large` 1,518/1,518 畸形 + 66/66 跨工作流配对 + 7/7 超大样本 0 失败通过。

---

## v7.7.1（2026-12-25 · 构建号 `20261225_132500` · Tag `v7.7.1`）

> 主题：**内部架构纯化与开源底座彻底重构版（零 UI 布局变动 · 9 个许可安全开源库纯源码静态编入 · 零外部 `tar.exe`/`winsqlite3.dll` 依赖 · 10 页正名 `*Page` 与 `Source/src/` 9 子目录物理重构 · 重构总账 `21/21` 清零 · `23/23` 自检 · `26` 条棘轮/下限 · `70/70` CTest · `43/43` T1 ASan · `4/4` QmlLint）**

- **开源底座全面静态置换（`third_party/` + `Source/src/`）**：
  - 纯源码静态编入 `xxHash`、`libxdiff`、`SQLite3`、`toml++`、`rapidyaml (ryml)`、`yyjson`、`lexbor`、`TagLib` 与 `libarchive`（含 `zlib`/`liblzma`/`bzip2`/`zstd`），彻底移除手写解析器与外部 `tar.exe`/`winsqlite3.dll` 运行时依赖；默认标准文本对齐无感升级为 Histogram + 缩进启发式；
  - `Compare.exe` 实测仅增重 `+3.46 MiB`（预算 `≤ 8 MiB`），完整运行包瘦身至 ~`87 MiB`，同步补齐 18 份 `Source/licenses/` 许可文件与 `Source/THIRD_PARTY_NOTICES.md`。
- **全仓契约清债、安全加固与零硬编码（`Source/src/` + `Source/ui/` + `Source/tools/`）**：
  - 5 个纯头文件拆 `.cpp`；核心层 `QSettings` 收口至 `bfc_infrastructure`；清理死兼容控件与历史旧键（含 `lookaheadSpin_`）；确立 `appidentity`/`workflowid`/`formatutils`/`isDarkPalette`/HTML 报告色单一真源并新增便携 INI 配置模式；
  - 新增 `toolchain_env.psm1` 与 `Qt6 6.8...<7.0` 实现换机零硬编码；封堵无界 `readAll()`、裸 `delete`、裸 Win32 句柄、`detach` 线程与 CLI `OrganizationName` 缺陷；全仓热点文件压回 `≤ 1,050` 行、消灭 `*_ops.cpp` 假拆；修复 `DelimitedRecordReader` 不对称行数 EOF 4 MiB 反复分配瓶颈（`nginx_json_logs.jsonl` 由 >45s 超时压至 `2.16s`）；补齐根目录 `.clang-tidy` 并修正 QML `10→11px` 与语法色单源。
- **结构正名、算法解耦与门禁升级（`Source/ui/` + `Source/src/` + `Source/cmake/` + `.github/`）**：
  - 10 个内嵌工作流页正名 `*Page`（49 文件重命名）；`Source/src/` 归入 9 个业务子目录并消除跨模块 `*_internal.h`；拆出 `bfc_algo_core`/`bfc_algo_media`/`bfc_algo_platform` 3 个依赖解耦算法库；
  - 升级 `legacy_guards.cmake`（`23/23` 自检、`26` 条棘轮/下限、`13` 类硬锁含 `HexViewWidget`）、`REFACTOR_LEDGER.json`（`21/21` 清零并接入 CI `-Mode All`）与 `.github/workflows/ci.yml` SHA-256 校验。
- **高压真实样本与全量验收**：
  - 通过 T1 MSVC ASan（`43/43`）、`test_real_samples.ps1 -Full -CleanPath`（`1,511/1,511` 官方畸形集 + `66/66` 真实配对与三方合并，`0` 失败）及 `-Large`（5.91/3.71 GiB ISO 恒定 `146 MiB` 峰值工作集，141 MiB `.tar.xz` 归档全量解压校验 `PeakWs ≤ 107 MiB`）。

---

## v7.7.0（2026-12-23 · 构建号 `20261223_194500` · Tag `v7.7.0`）

> 主题：**算法深度版（代码块移动检测 2.0 + 核心层真·手工行对齐 2.0 + 32 MiB 实时编辑增量局部 Diff 引擎 + 三方合并块内智能消解 · 独立对抗审计 3 P0 / 6 P1 / 6 P2 清零 · 80,000 行局部编辑 7–10 ms · 全库 409 生产文件 `<= 1,200` 行 · `194/194` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 自检 · `70/70` CTest · `4/4` QmlLint）**

- **文本代码块移动检测 2.0（`Source/src/textmovedetect.{h,cpp}` + `ui/text/` + `ui/kit/`）**：
  - 实现三阶段检测管线（Phase 1 精确子块提取 → Phase 1.5 相邻同向片段合并与边界扩展 → Phase 2 近似“移动并轻微修改”块 Myers 对齐 → 紧凑 `1..K` 顺序编号），修复跨函数单行改写导致的块断裂与编号跳号；
  - 新增 `DiffColorRole::Moved` 独立淡紫/薰衣草语义色（浅色 `#F2ECFF` / 深色 `#382C4E`，WCAG ≥ 4.5:1），接通 `configbundle`、`SettingsDialog` 调色盘、文本双栏着色、中央沟槽 `↕#N`、真实移动侧右键跳转与 HTML 报告 2.0。
- **核心层真·手工强制行对齐 2.0（`Source/src/textcomparer.{h,cpp}` + `ui/text/`）**：
  - 将 `ManualAlignment` 与冲突校验下沉核心层单一真源，移除旧版 UI 假补空行逻辑 `applyManualAlignments()`；新增 `detail::compareSegmentRange()` 实现锚点/隔离点真分段独立 Diff；
  - 打通手工对齐与对齐态实时编辑共存（编辑与 `Ctrl+Z` 撤销/重做自动联动平移锚点行号），修复 `TextPreviewEdit` 占位空行点击被光标吸附回弹问题。
- **大文件实时编辑增量局部 Diff 引擎（`Source/src/textincrementaldiff.{h,cpp}` + `test_textincrementaldiff`）**：
  - 新增有状态 `IncrementalDiffSession` 按锚定编辑窗口局部重算 Diff 与移动块，自动重比上限由 4 MiB 跃升至 **32 MiB**，保留完整 Qt `Ctrl+Z` 撤销栈与未改动区词级差异缓存；
  - 120 步随机差异模糊测试 100% 等价于全量 `compareTextContents`，覆盖跨行 `/*` 词法变更、CRLF/EOF 边界与选项回退，实测 80,000 行（~10 MiB）单行编辑增量重算 **7–10 ms**。
- **三方合并块内智能消解（`Source/src/textmerger_resolve.{h,cpp}` + `textmerger.cpp` + `ui/text/` + `commandline.cpp`）**：
  - 实现 L1 `zdiff3` 公共前后缀与块内锚点拆分（带跨行词法状态）、L2 严格非重叠词元级同行三方合并（任一侧触及引号/转义/注释定界符或 EOL 分歧保守回退冲突，零误合并）、L3 可选空白让步（默认关）；
  - 新增 `SectionSource::AutoMerged`、`autoMergedCount`（含 CLI JSON）、`resolutionNote`、输出窗格紫蓝归属条、汇总计数 `"· 智能合并 N"`、沟槽右键消解说明与一键回退（手改转 `Manual`，`Ctrl+Z` 还原 `AutoMerged`）。
- **独立对抗审计与门禁实证**：
  - 清零 3 P0 / 6 P1 / 6 P2 全部缺陷并固化回归单测；`gate.ps1 -Mode Full -OffscreenTests`（`70/70` CTest、`4/4` QmlLint、`Tests_QtAssertion_Floor=3325`、`Tests_RequireAssertion_Floor=2412`）、双项核心 `RevertCheck`（`8/0`）、4 项 T1 ASan 与 `_real_samples/` 全量（`27/27` 脏样本 + `58/58` 工作流对，`0` 失败）全绿。

---

## v7.6.0（2026-12-23 · 构建号 `20261223_113000` · Tag `v7.6.0`）

> 主题：**全软件可点击表面深度 Apple 视觉与交互收口（`AppleProxyStyle` 原生级弹出菜单 + Win11 DWM 弹窗圆角 + Plan A 扁平主页菜单 + 全仓去 Win95 助记符/双箭头 + 深色纯白主按钮与 Apple 日历 + 40 项实窗交互硬断言与 90 张浅/深双主题对抗审计 0 P0 / 0 P1 · 全仓 403 生产文件 `<= 1,200` 行 · `191/191` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 自检 · `63/63` CTest · `4/4` QmlLint）**

- **弹出菜单与全站浮层引擎（`Source/ui/kit/`）**：
  - 新增 `AppleProxyStyle` 全面接管 `QMenu` 渲染（实心 Apple 蓝选中胶囊、纯白反白文本与图标、右对齐快捷键、1.5px SF Symbols 细箭头与勾选标记）；
  - 升级 `DialogFrameEventFilter`：为全站 `QMenu`/`QComboBox` 下拉/`QCalendarWidget` 启用 Win11 DWM 原生圆角与描边，自动保持级联子菜单 `+6px` 呼吸间距，自动中文化 `QMessageBox`/`QInputDialog` 按钮与全部文本框右键内置菜单项（消除英文 `Undo/Copy/Yes/OK` 与下划线助记符）并自动挂载蓝底主 CTA；
  - 新增 `AppleCalendarDayDelegate` 与日历统一样式（单色 Apple `<`/`>` 箭头、柔和深色周末珊瑚红 `#FF6961`、6px 圆角蓝胶囊选中日零残边）；
  - 修复 `apptheme_icons.cpp` 选中态 SVG 对已有 `fill=` 元素重复注入属性导致的 `?`/`i` 图标隐身缺陷；升级深色 `accentFill`（`#0070E0`）与 `cancelBg`（`#C92A2A`），实现全站深色主/取消按钮纯白清晰文字且满足 WCAG ≥ 4.5:1；
  - 修复 6+ 标签溢出时 `QTabBar#sessionTabs` 滚动 `<`/`>` 按钮变空白胶囊、`QSplitter::handle` 1px 极细发丝分割线、深色 `Toast` 关闭按钮可见性与底栏避让、深色 `SegmentedGroup` 对比度。
- **Plan A 顶栏菜单与全仓旧助记符/箭头清零（`shell`/`kit`/`binary`/`text`/`folder`/`viewers`）**：
  - 主页 `≡` 展开 7 项扁平可用菜单（零套娃、零灰选项），工作页保留无助记符分类菜单并按上下文隐藏未激活的父文件夹子会话项；打开 `CmdPalette` 时自动关闭活跃菜单并垂直对齐分类徽章；
  - 清零全仓 Win95 `(S)(F)(E)(R)(V)(T)(H)(N)` 助记符、清零「常用预设」「示例模板」双箭头，日志抽屉/行内差异/分组行统一线性图标与细箭头。
- **全工作页与全业务弹窗像素级收口**：
  - 修复 `SettingsDialog` Tab 2/3/4 表格行高（36–38px）、单元格内边距与列宽消除边框碰撞与右侧截断，补强 `ModernNavigation.qml` 深色主题分段器对比度；
  - 精修 `TextMergeDialog`、`FolderMergeDialog`、`FolderSyncPanel`（`ToggleSwitch` + Apple 表面卡）、`RegistryCompareDialog`（紧凑 `A/B` 徽章与本机键弹窗）、`HexInspectorBar`/`HexSearchBar`/`TextFindBar`、`TextRulePresetsDialog`（30px 列表行高与深色复选框）、`TextPatchDialog`、`BinaryReportDialog`（加宽 64 位偏移列零 `...`）、`HelpDialog`（`Keyboard` 图标与 Qt RichText 提示框）、`FolderTouchDialog`（下拉框对齐）与 `SettingsIntegrationPage`。

---

## v7.5.0（2026-12-23 · 构建号 `20261223_091500` · Tag `v7.5.0`）

> 主题：**全仓深度 Apple 视觉质感精修与实窗硬伤彻底清零（4 轮实窗像素级对抗 QA + Beyond Compare 5 双边对照全面过关 · 浅/深双主题零割裂、零白边、零双套框、零截断）**

- **主题底座与全仓视觉语言统一（`Source/ui/kit/`）**：
  - **标题栏与 Tab 胶囊**：修复空 `QTabBar` 占位将 `+` 按钮推远至中部的布局问题；去除选中 Tab 底部生硬灰黑线，明确标题栏/工具栏/路径栏 1px 分层；
  - **全仓路径栏、滚动条与底栏统一**：路径栏升级为 Apple 柔和内嵌槽与无框 ghost 按钮，`B` 徽章改为高对比中性胶囊并覆盖全部 11 类工作流；清零全仓 `QAbstractScrollArea::corner` 白色空心角块；新增 `statusBarControl` 与 `flatActionBar` 语义角色消灭底栏白框控件与底部厚框传统按钮；移除工具栏 `:focus:enabled` 误刷灰底（彻底消除 `树形`/`规则` 突兀浅灰底）；
  - **全站图标与原语收口**：修复 `SvgIconEngine` `QIcon::Selected` 蓝上画蓝隐形缺陷，统一反白 `#FFFFFF`（覆盖设置/帮助左侧导航）；`workflowux::setDisclosureButton` 折叠态统一为 `IconId::Rules`，新增 `ZoomIn`/`ZoomOut`/`FitView`/`RotateLeft`/`RotateRight`/`FlipHorizontal`/`FlipVertical`/`Keyboard` 8 枚 1.5px SF Symbols 图标；给 `ResponsiveCommandBar` 新增响应式 `addSeparator()` 分组竖线；盘活 `EmptyStateOverlay` 接入 `PairedResultView` 空态；优化 `PairedResultView` 状态胶囊净底与左右色相统一（`LeftBadge` 琥珀 / `RightBadge` 蓝）并隐藏左表中缝冗余竖滚动条；柔化 `DiffOverviewWidget` / `RowDifferenceOverview` / `TableOverviewBar` 差异条。
- **QML 现代主页 1:1 对齐 Apple 设计层级（`Source/compare_app/*.qml`）**：
  - 修正浅/深主题画布与卡片层级颠倒问题（恢复 `#F5F5F7` 画布 + `#FFFFFF` 微影浮卡 / `#1C1C1E` 深空画布 + `#2C2C2E` 浮卡）；
  - 4 张核心卡片重构为 `114px` 纵排呼吸感浮卡；拖放区右侧补齐 Apple 蓝 `快速命令 Ctrl+K` 主按钮；左侧会话边栏升级为 `44px` 双行信息项 + 3px 左侧蓝指示条；底部详情卡瘦身为横向紧凑单行快速恢复栏。
- **全工作页像素级硬伤清零（`text`/`folder`/`table`/`image`/`binary`/`viewers`/`shell`）**：
  - **文本比较**：`全部/差异/相同/上下文` 接入 `SegmentedGroup` + 分组竖线 + 补 `信息` 图标；去双层 `StyledPanel` 套框与焦点蓝粗框；重绘 `TextDiffGutter`（平齐单行用贴边 2px 语义色标，错位/悬停绘柔光 Bezier 丝带）；行号列改用 `#F3F3F6`/`#232326` 柔和分界；修复整行差异抹杀代码语法高亮及深色热切换时语法高亮与左侧概览条白边残留；底栏 `切换编码` 去白框；
  - **文件夹比较**：`FolderFilterBar` 移至工具栏右侧修复路径栏左右不对称及中线与 `⇄` 错位；统一中间脊柱表头底色为 `surface`；补 `内容比对` 图标；底栏 `日志` 按钮去白框；
  - **表格比较**：`ScrollPerItem` 根治表头下方第 2 行文字滚动裁切残影；隐藏左表冗余竖滚动条并在 `TableGridView::resizeEvent` 中精确补偿右表滚动条宽度彻底消除右表 `数量` 列数字切边；舒展行高至 `28px` + `TableCellDelegate` 左右留白；补齐工具栏图标与分组线；底部 5 个复制按钮转为无框极简工具条；
  - **图像比较**：移除双层套框最大化画布占比；顶部与底部全部控制按钮补齐 SF Symbols 图标并扁平分组；像素拾色块放大至 `16×16` 圆角；
  - **压缩包 & 专业查看器 & 二进制**：修复压缩包树表右侧 300px 截断死白墙（列 0 `Stretch` 铺满全宽）；`压缩后` 列改为左对齐拉开与时间列呼吸间距；统一工具栏分组线、搜索框高度与 `A/B` 路径徽章；设置页快捷键导航换用键盘图标。

---

## v7.4.0（2026-12-23 · 构建号 `20261223_000500` · Tag `v7.4.0`）

> 主题：**深度 Apple UI 视觉与交互重塑（BC5 高效骨架 × 一眼可见的 Apple 设计语言 · 401 生产文件 `≤ 1,200` 行 · `190/190` 头文件 `≤ 300` 行且全量登记 · `22/22` 棘轮全部 `0/0` · `19/19` 自检夹具 · `4/4` QmlLint · `63/63` CTest · 0 业务内联 `setStyleSheet` · 0 裸 `Qt::BDiagPattern` · 0 `QGroupBox` · 0 `Qt::RightArrow`）**

- **`v7.4.0-1`（Apple 视觉基座、3 大 L3 原语、SF Symbols 图标重绘与顶栏/QSS）**：
  - `apptheme::Tokens` 新增 `sidebar`/`segmentedTrack`/`edgeLight`/`edgeShadow` 并透传至 QML；升级 `configureApplicationFont()`（优先 `Segoe UI Variable Text` + 雅黑中文回退）；
  - 新增 `ToggleSwitch`（继承 `QCheckBox`）、`SegmentedGroup`（凹槽滑块包裹既有按钮，析构期 `destroying_` 防 UAF）、`EmptyStateOverlay` 并登记 `Source/CMakeLists.txt`；
  - `42px` 一体化顶栏 + 悬浮圆角胶囊 Tab（去折耳与顶部 `2px` 蓝杠）+ 胶囊搜索；修正 `QWidget QToolButton` 与 `ResponsiveCommandBar QToolButton` 同优先级覆盖问题实现真无边框工具栏；扁平表头、去 Fluent `3px` 左侧蓝条、`15–16px` 纤细概览条；全量重绘 50 枚 `1.5px` SF Symbols 风格圆头 SVG 图标。
- **`v7.4.0-2` ~ `v7.4.0-3`（Spotlight 命令面板、macOS 系统设置、全仓弹窗与 QML 主页重塑）**：
  - `CmdPalette` 新增 `SpotlightItemDelegate` 浮层；`SettingsDialog` 重塑为 macOS 系统设置（独立灰侧栏 + `groupHeader` + `unifiedGroup` + `ToggleSwitch` + 主题/强调色分段器双向同步既有契约）；`HelpDialog` 升级现代文档排版（修复 CSS 模板 `%3`/`%9`，`canvas`/`surface` 分层零警告）；彻底清零全仓 `QGroupBox` 与死 CSS，统一 7 个业务弹窗；
  - QML 主页 4 文件确立 `sidebar` 灰侧栏 + `surface` 纯净画布层次，移除 12 色彩虹方框墙（4 蓝系核心卡 + 4×2 Unified 细线面板，`1380×860` 一屏完整无裁切），优化副标题防两字孤行，通过 `4/4 qmllint`。
- **`v7.4.0-4` ~ `v7.4.0-5` & L2 收官（11 类工作流对齐、双主题实窗 QA 与正式发布）**：
  - 全 11 类工作流接入 `SegmentedGroup` 与线性 Chevron（清零 7 处原生 `Qt::RightArrow`），统一蓝 `A`/灰 `B` 徽章，轻量化图像侧板为 `appleInspector`，隐藏归档默认平铺视图多余 `archiveTreeActionBar`，文本时间补齐秒级 `HH:mm:ss`，表格 `sourceInfoLabel` 设为 `stretchFactor(1)` 兼顾宽窄屏；严格守住 `textcomparedialog.cpp=1199` / `textmergedialog.cpp=1181` / `textcomparewidgets.cpp=1177`；
  - 通过 `gate.ps1 -Mode Full`（`63/63` CTest、`4/4` QmlLint、`19/19` 自检、`22/22` 棘轮 `0/0`、`Tests_QtAssertion_Floor=3306>=2847`、`Tests_RequireAssertion_Floor=2353>=1674`）、`RevertCheck`（回滚 `apptheme_qss.cpp` 必红 `8` / 恢复 `0`）、空树清洁构建 + `audit_install.ps1`（`213` 文件、`127,749,523` 字节）、clean-PATH `--cli-version`、`27/27` 畸形脏样本零崩溃、`25` 轮实窗启停压测（`avgWsMB=258.9`、`maxWsMB=309.5`、`maxCloseMs=210`、`stderrNonEmpty=0`）、三轮浅/深双主题 `PerMonitorV2` 实窗独立审计 PASS 与 BC5 双边对照及 Inno Setup 封包。

---

## v7.3.0（2026-12-22 · 构建号 `20261222_211000` · Tag `v7.3.0`）

> 主题：**全仓视觉统一、三层样式解耦与 Apple 风格重塑（BC5 骨架 + Apple 皮肤 · 395 生产文件 `≤ 1,200` 行 · 187 头文件 `≤ 300` 行且全量登记 · `22/22` 棘轮全部 `0/0` · `19/19` 自检夹具 · `68/68` 样式清单清零 · 0 业务内联 `setStyleSheet` · 0 裸 `Qt::BDiagPattern`）**

- **`v7.3.0-1` ~ `v7.3.0-2`（三层 UI 样式底座、Qt 6.8 收口与 `kit`/`shell` 清零）**：
  - 将 `apptheme.cpp` 按职责拆分为 `apptheme.cpp`、`apptheme_qss.cpp`、`apptheme_win.cpp`；新增单一入口 `apptheme::applyApplicationStyle(QApplication&)`（启用 `Fusion`、右键快捷键与 Qt 6.8 `colorScheme` 防递归同步）；
  - 补齐 6 类基础控件 QSS（`QSlider`/`QCheckBox`/`QRadioButton`/`QTableCornerButton`/`QComboBox`/`QSpinBox`/`QTreeView::branch`/`QFrame` Hairline）、`ColorSwatchWidget` 原语、`missingHatchBrush(dark)`、`bookmarkColor(dark)` 与顶层 `QDialog` 深色标题栏全局钩子；
  - 升级 `SmoothScroll` 与 `ResponsiveCommandBar`；为 `CmdPalette`/`ToastWidget` 补柔和阴影与轻量淡入动效；`SettingsDialog` 右侧 6 页补无边框 `QScrollArea`；`CompareWindow` 通过 `PreferencesBus` 广播全窗口主题并同步更新 `qApp->setStyleSheet(qss)`。
- **`v7.3.0-3` ~ `v7.3.0-4`（QML 主页重塑与五大核心工作流对齐）**：
  - 4 个 QML 主页全量接入 `themeTokens` 单一真源、`QQuickWidget::setClearColor()`、键盘流与零 Shader 轻动效（`4/4 qmllint`）；
  - `text`/`folder`/`table`/`binary`/`image` 清零局部 `setStyleSheet`/旧色板/硬编码 `Consolas`/定高裁切，补齐 `QSplitter::setChildrenCollapsible(false)` 与 `smoothscroll::install()`；校色浅/深主/取消按钮至 WCAG AA。
- **`v7.3.0-5` & L2 收官（四大查看器、三处核心 HTML 报告、对抗审计、棘轮归零与正式发布）**：
  - 四大查看器统一切换 `missingHatchBrush(dark)` 与动态 `QFontMetrics` 列宽；**修复 2 个真实 Archive P1**（`TAR.GZ` 目录项 `Source/` 聚合 `含差异`、`1280×800` 路径列挤压空白）并补齐无条件单测与语义 `RevertCheck`；
  - `htmlreport2.cpp`、`commandline.cpp`、`binaryreport.cpp` 在 A5 无 UI 隔离下对齐 Apple 浅/深色 Token 并补齐完整 `@media print` 浅色打印重置；
  - 受保护棘轮 `UI_Inline_SetStyleSheet` 与 `UI_Raw_BDiagPattern` 下调至 **`0/0`** 并同步 `.github/workflows/ci.yml` SHA-256；通过空树清洁构建、`gate.ps1 -Mode Full`（`63/63` CTest、`4/4` QML、`22/22` 棘轮 `0/0`、`19/19` 自检、`68/68` 清单、`deferred: 0`）、`audit_install.ps1`（`213` 文件 / `127,686,547` 字节）、clean-PATH `27/27` 畸形脏样本零崩溃、`20/20` 实窗启停（`maxCloseMs=270`）、`7/7` 最终截图 QA PASS（含 `v7.3.0` 徽章、`左侧 A v`/`十六进制 v` 与 3 份浅色 HTML）、BC5 `/solo` 双边对照与 Inno Setup 封包。

---

## v7.2.0（2026-12-22 · 构建号 `20261222_152000` · Tag `v7.2.0`）

> 主题：**架构健康、编译期防线与全仓“真·0 残留”彻底清零（冻结新功能 · 390 生产文件 `≤ 1,200` 行 · 185 头文件 `≤ 300` 行且全量登记 · 7 大历史类全部 `≤ 2,500` 行 · 11/11 嵌入式页 `QWidget` · 18/18 棘轮归零 · 0 门禁豁免 · 0 自研 Qt 私有 ZIP 头）**

- **`v7.2.0-1`（门禁全覆盖、编译期防线与入口卫生）**：
  - 将 `Source/compare_app/`（含 `.qml`）与 `Source/shell_ext/` 纳入行数与红线守卫，CI 增加 `guard_selftest/*.txt`（17/17）SHA-256 校验；
  - 拆分 `ModernNavigation.qml` 为独立子组件（`qmllint` 全绿）；修复 `main.cpp` 改走 `settingsstore::open()` 与 RAII 互斥锁句柄；
  - 核心 6 层库启用 MSVC `/W4` + `/we4062`/`/we4267`/`/we4834` 并清零阻断告警。
- **`v7.2.0-2`（并发/资源安全底座加固 + 崩溃现场捕获 + T1 ASan）**：
  - `foldercomparer.cpp`/`foldercomparer_parallel.cpp` 裸 `std::thread` 升级 `std::jthread`；新增 `ScopedWinHandle`/`ScopedRegKey` 收口全部 OS 句柄；
  - 加固 `AsyncTaskHost`（`QPointer<AsyncTaskHost>` 防重入 + 33ms 进度节流 + 单测）；新增零依赖原生 `MiniDump` 崩溃转储（`crashdump.{h,cpp}`）；完成 T1 ASan 独立构建验证。
- **`v7.2.0-3` ~ `v7.2.0-6`（头文件清零、拆胖接口、7 大历史类彻底瘦身与 `QWidget` 归位）**：
  - 4 个头文件实现（`executable`/`archive`/`registry`/`image`）全部拆为正规 `.h + .cpp`；`IWorkflowPage` 拆分可选能力接口（`IFolderChildHost`/`IMergeWorkflowPage`/`IBinaryOffsetPage`/`IClipboardWorkflowPage`）；
  - 7 大历史类从 32,790 行压降至 **9,995 行**（零 `friend class` 反向指针，全部硬锁 `≤ 2,500` 行）：`CompareWindow` `1,967`、`TextCompareDialog` `1,480`、`FolderCompareDialog` `1,451`、`TextMergeDialog` `1,442`、`BinaryComparePage` `1,392`、`TableCompareDialog` `1,176`、`ImageCompareDialog` `1,093`；
  - 全 11 类嵌入式工作流页 100% 统一继承 `QWidget`（仅独立弹窗保留 `QDialog`）；`legacy_guards.cmake` 全部豁免表彻底归零。
- **`v7.2.0-7`（测试反假绿加固、脱 Qt 私有头、脏样本库与 L2 里程碑正式发布）**：
  - 加固 `verifyWorkflowPageContract`（新增显式 `expectZoomable` 契约，非图像页强制命中 `bfcZoomTarget`）；清零测试中丢弃 `QTest::qWaitFor` 返回值；
  - 无损拆分 `test_textcomparedialog.cpp`（3,907 行 → `common`/`main`/`nav`/`editing`/`advanced`，均 `≤ 1,269` 行）；重命名 `test_texteditdialog` → `test_textliveedit`；
  - 新增 4 项独立 T1 单测（`test_atomicdocumentwriter`、`test_structured_diff`、`test_sqlite_table_adapter`、`test_document_extractor`），全量 **`62/62` CTest**，`Tests_RequireAssertion_Floor = 2346 >= 1674`；
  - 自研 ZIP 读取引擎替换 `archivecomparer`/`archiveextract`/`document_extractor` 中全部 `<private/qzipreader_p.h>`；新增 `textcodec::decodeGb18030Strict` 将 `QTextCodec` 完全收敛在 `textcodec.cpp` 内；
  - 建立 `_real_samples/00_malformed_edge/`（27 个边界脏样本），clean-PATH 实测 **16/16 零崩溃**；通过空树清洁构建、`gate.ps1 -Mode Full` & `RevertCheck`、12/12 真实样本 CLI 扫描、22/22 100%/150% DPI 实窗与 BC5 `/solo` 对照、Inno Setup 封包与 clean-PATH 验机。

---

## v7.1.0（2026-12-21 · 构建号 `20261221_193500` · Tag `v7.1.0`）

> 主题：**精修 + 深度反超（注释/格式保留语义回写 + 多文档 YAML + SQLite 长连接与整库 DDL 差异 + 视觉 P2 清零 + 独立对抗审计清零）**

- **`v7.1.0-1`（结构化语义对比 2.0）**：
  - 新增 `structured_patch.cpp` 注释/原格式保留 Span/行级回写（JSON / JSONC / YAML / TOML / INI，写前二次解析语义验证与诚实回退）；
  - 新增多文档 YAML 切分、标签识别与无损槽位切换/保存（`structuredYamlDocCombo`）；
  - 新增增量快照 `HistoryBatch` 撤销/重做（100 步）与防索引偏移多选节点合并；加固 JSONC 未闭合块注释、XML 混合内容空白/DTD 往返、`#comment`/`#pi`/`#dtd` 索引定位、INI 行内注释与未闭合节头；拆分 `semanticdiffmodel.{h,cpp}`。
- **`v7.1.0-2`（现代数据格式 2.0）**：
  - SQLite 新增 RAII 长连接游标缓存（`ConnectionScope`）、`<NULL>` 与空字符串 `""` 视觉/文本区分、`.db` 16 字节魔数嗅探防误路由（`Thumbs.db` 正确路由到二进制）与整库 DDL **`结构差异`** 页签（表/视图/索引/触发器）；
  - 表格宽表新增离屏差异列指示与一键跳转（`← 差异列` / `差异列 →`）；
  - 文件夹比较展开归档写入/删除改为按目标归档批量单次原子 `modifyArchive` 提交。
- **`v7.1.0-3`（视觉 QA P2 清零与细节打磨）**：
  - 表格底部编辑提示按格式/只读动态切换、多表页签升级 2× HiDPI 彩色圆点图标；
  - 归档状态栏按实际格式显示（如 `TAR.GZ CRC32`）、展开归档提取按钮精简为 `提取左侧` / `提取右侧` 消除省略号截断；
  - 文本工具栏新增可选紧凑元信息条开关 `信息` 并持久化至会话（白名单校验）；Windows 会话分类/置顶键完成路径分隔符/大小写/`.` 归一化哈希。
- **`v7.1.0-4`（独立对抗审计清零 + L2 里程碑正式发布）**：
  - 清零对抗审查 **2 P0 + 5 P1 + 7 P2**（显式 `PatchOp::Kind` 防数组/XML 删除撤销覆写兄弟节点、非对称多文档 YAML 新增槽位写回并更新多文档标记、`patchYaml` 保留下一键前注释、SQLite 表页签缓存保留、语义树深浅主题全子树重绘、旧版原始路径 SHA-1 会话键向后兼容读取与迁移、文件夹归档批处理中途失败/取消提示已提交数量并刷新视图、`highlightNullToken` 与表页签圆点主题热刷、`结构差异` 页签清空下拉框、`diffSchemas` 清空旧错误、`splitYamlDocuments` 忽略前导 `%YAML`/`%TAG` 指令并逐片校验、JSON 单行删末加键去双逗号、INI `[foo] bar=baz` 防误判节头、YAML 带引号键冒号解析）；
  - 通过空树清洁构建、`gate.ps1 -Mode Full`（`58/58` CTest + `QmlLint`，**351 个生产文件 100% ≤ 1200 行**零豁免）、双 P0 `RevertCheck`、真实样本回归（18/18 + 20/20 + 15/15 + 21/21）、25/25 长稳压测（`maxWsMB=302.9`）、`2582×1390` 100%/150% DPI 实窗与 Beyond Compare 5 `/solo` 双边对照、Inno Setup 封包与 clean-PATH 验机。

---

## v7.0.0（2026-12-21 · 构建号 `20261221_105000` · Tag `v7.0.0`）

> 主题：**从追平迈向全面反超 Beyond Compare 5（树形结构化语义对比 + JSONL/SQLite 现代格式 + 交互式 HTML 报告 2.0 + 多级会话分组树 + 原子可写 TAR/TAR.GZ）**

- **`v7.0.0-1`（BC5 最后 5% 高频手感细节 + 原子可写 TAR/TAR.GZ + 文件夹展开归档写入）**：
  - 文本中央 18px 差异连接桥嵌柄拖动、隐藏左栏冗余垂直滚动条、顶部路径栏联动；底部详情栏支持就地编辑与词级局部采纳；
  - 新增无外部依赖原子可写 TAR / TAR.GZ 归档引擎与文件夹展开归档跨侧写入；拆分逼近 `1200` 行红线的历史大文件。
- **`v7.0.0-2`（原生结构化语义对比）**：
  - 新增 `StructuredTreePanel` 原生树形语义对比模式（JSON / JSONC / YAML / TOML / XML / INI，可与纯文本一键切换）：忽略键顺序与无意义格式、按 JSONPath / XPath 精准定位增删改节点，支持按节点/子树 L↔R 合并、撤销重做与原编码原子回写。
- **`v7.0.0-3`（JSONL/SQLite 现代格式 + 交互式 HTML 报告 2.0 + 多级会话分组树）**：
  - 新增 `jsonl_table_adapter`（两遍有界流式、异构列并集、64 位大整数无损保留与 C++20 `std::to_chars` 最短无损浮点）与 `sqlite_table_adapter`（系统 `winsqlite3.dll` 线程安全只读直开、`LOAD_LIBRARY_SEARCH_SYSTEM32` 防劫持、BLOB 8 位 SHA-1 摘要防误判）；
  - 全 4 类报告升级单文件离线 `htmlreport2` 交互式 HTML 报告 2.0（浅/深色切换、折叠相同行、过滤胶囊、搜索、粘性跳转条、一键复制与 5,000 行省略横幅）；
  - 主页/侧边栏新增多级文件夹分组会话树（分类/置顶/搜索/批量打开）。
- **`v7.0.0-4`（独立对抗审计清零 + 视觉精修 + L2 里程碑正式发布）**：
  - 修复对抗审计全部 P0/P1（TAR `./` 前缀与 PAX `'g'`/`'x'`/`'L'`/软链保留、无符号 64 位长度校验、YAML 多文档/尾行/制表符/别名展开预算、TOML `[[arr]]` 子表 `[arr.sub]` 与 `\U` 校验、XML 注释/PI/DTD 语义对比、树视图放弃/保存状态联动、撤销栈封顶 20 步、QML 会话树 `Object.create(null)`、Archive 树目录去重与列索引偏移 `6/7→5/6`、SQLite 线程安全/DLL 搜索/BLOB 摘要、JSONL 字符串空格保留与 `std::to_chars` 浮点噪音清零）；
  - 抽离 `archivecomparedialog_tree.cpp`（全库 **347 个生产文件 100% ≤ 1200 行**零豁免）；通过 `gate.ps1 -Mode Full`（`58/58` CTest + QmlLint）与 `RevertCheck`、21/21 新真实复杂样本校验、25/25 长稳压测、`2582×1390` DPI 感知实窗与 BC5 双边对照、Inno Setup 封包与 clean-PATH 验机。

---

## v6.9.0（2026-12-20 · 构建号 `20261220_211000` · Tag `v6.9.0`）

> 主题：**补齐 Beyond Compare 5 最后 10% 高频护城河 + 开发者生态闭环（文件夹对齐覆盖/批量 Touch + 外部转换器/26 语言文法/正则捕获组 + Git/IDE 集成与 `@script.txt` 2.0 + 便携配置包 + 固定宽度/剪贴板表格与超大 CSV 提速）**

- **`v6.9.0-1`（文件夹对齐覆盖 / 批量 Touch + 文本外部转换器 / 26 语言文法 / 正则捕获组替换）**：
  - 新增 `folderalignoverride.{h,cpp}` 与 `FolderAlignOverrideDialog`，支持正则表达式（含 `$1`/`$2` 捕获组）与通配符文件名/路径映射覆盖对齐并持久化会话；
  - 新增 `FolderTouchDialog` 与批量 Touch 动作，支持多选文件批量对齐对侧修改时间、设为当前/指定时间及切换只读属性；
  - 新增 `externalconverter.{h,cpp}` 与 `ExternalConverterDialog`，按通配符掩码调用外部命令行预处理任意格式为纯文本比较（含 16 MiB 输出上限、超时/取消安全与后台异步测试）；
  - 跨行词法语言库由 14 种扩充至 **26 种**（补齐 Rust/Go/Kotlin/Swift/YAML/TOML/SQL/PowerShell/CMake/Lua/Dockerfile/Shell 等），并在 `TextFindBar` / `TextMergeDialog` 统一支持正则捕获组替换（`$0..$9`、`\1..\9`、`$$`）。
- **`v6.9.0-2`（开发者生态一键集成、`@script.txt` 脚本 2.0 与配置便携打包）**：
  - 新增 `externaltoolconfig.{h,cpp}` 与设置页 `SettingsIntegrationPage`：支持一键配置/移除 **`git difftool` / `git mergetool`**（启动 GUI 并支持 `--merge left right base output` 4 参），以及 Git / VS Code / SVN / TortoiseGit 命令模板一键复制；
  - 新增 `scriptengine_reports.{h,cpp}` 升级 `@script.txt` 2.0：补齐 `text-report` / `table-report` / `hex-report` / `picture-report`（含 HTML/CSV/JSON/XML/JUnit/SARIF 与 `diff-image:`/`tolerance:`）、`criteria` 细粒度规则与 `--dry-run` 预演；GUI 菜单与 `Ctrl+K` 命令面板支持“将当前会话导出为 `@script.txt` 脚本”；
  - 新增 `configbundle.{h,cpp}` 支持原子导出/导入 `.bfcconfig` 便携配置包（外观、浅/深差异调色盘、13 项快捷键、格式掩码、外部转换器与会话模板）。
- **`v6.9.0-3`（表格固定宽度切分、剪贴板表格直比、超大 CSV 流式提速与基线刷新）**：
  - 新增 `tablefixedwidth.{h,cpp}`：支持自定义固定宽度列切分与空白列自动探测（双侧统一探测对齐、只读写保护、会话持久化）；
  - 表格比较页支持从剪贴板直接粘贴 TSV/CSV/Excel 选区进入左右网格对比；
  - 重构 `DelimitedRecordReader` 为 4 MiB 读缓冲 + 64 KiB 分块快路径指针扫描（每 64 KiB 响应取消），50 万行 × 10 列（194.34 MiB）CSV 全量比对仅 `4.68 s`（`106,837 rows/s`），并刷新 `PERFORMANCE_BASELINE.md`。
- **`v6.9.0-4`（独立对抗审计清零 + L2 里程碑正式发布）**：独立只读对抗审计清零 3 P0 + 6 P1 + 6 P2 及 2 项工作区会话白名单缺口；完成空树清洁构建、`gate.ps1 -Mode Full & RevertCheck`、全库真实样本验收、25 轮长稳压测、100%/150% 物理实窗与 BC5 双边对照、Inno Setup 封包与 clean-PATH 验机。

---

## v6.8.0（2026-12-20 · 构建号 `20261220_164500` · Tag `v6.8.0`）

> 主题：**Windows 系统深度融入与自动化（原生 `IExplorerCommand` 外壳扩展 + `@script.txt` 批处理自动化脚本引擎 + 可写 ZIP 原子归档）**

- **前置质量加固与模块化治理**：在 `AGENTS.md §1.2.5` 固化 `1200` 行上限与渐进式真器官剥离规范；抽离独立 `FolderSyncPanel`、拆分 `TextPreviewEdit` / `TextCompareWidgets`；修复 PE 顶部导航差异总数、保留无输出路径的 `FolderMerge` 汇总、拓宽 Table 状态栏；修复 GitHub CI `WindowTests::startupRestore` 3 路径槽位断言并纳入本地 `verify_runtime.ps1`。
- **`v6.8.0-1`（Windows 10/11 原生现代右键扩展 `CompareShellExt.dll`）**：新增零 Qt 依赖纯原生 Win32/COM DLL（仅依赖系统 Win32 DLL 与 CRT），实现 `IExplorerCommand` / `IEnumExplorerCommand` / `IObjectWithSite`；支持动态显示 `与“<已选文件名>”比较`、2 项直比（根除 3 秒配对竞态）、3 项三方合并（标准 `left right base`）、文件夹背景入口与清除已选左侧；提供默认方案 A（纯 COM + 注册表，零证书）与可选方案 B（`shell_ext/AppxManifest.xml` Sparse MSIX，支持 Win11 顶层右键菜单）；同步更新 `manage_explorer_integration.ps1` 与 `Compare.iss`（自动清理旧静态右键项）。
- **`v6.8.0-2`（`@script.txt` 批处理自动化脚本引擎 & 全能 CLI）**：新增 `scriptengine.{h,cpp}` 与 `cliautomation.{h,cpp}`，支持 `Compare.exe @script.txt` / `--script`、位置变量 `%1..%9`、`set`/`${var}`/`--var`、条件分支 `if-diff`/`if-equal`、`filter`、`load`、`sync`、`folder-merge` 与 `folder-report`；新增 `--folder-sync`（持久化双向状态库与重命名检测）、`--folder-merge`（含 `ConflictExit = 4` 细粒度退出码）以及 **JSON / XML / JUnit XML / SARIF 2.1.0** 机器可读报告。
- **`v6.8.0-3`（可写 ZIP 归档原子操作与细节收口 + L2 发版）**：新增原子可写 ZIP 引擎 `archivewriter.{h,cpp}`（未改动条目零重压缩流式透传、保留原始 GBK 编码与 CRC32、防 ZipSlip 路径穿越、安全拒绝加密包且原文件 SHA-256 零损坏）；顺带用原生 Central Directory + `zlib inflate` 替换 `archivecompare::extractEntry` 的 `QZipReader`，根治 Windows 下 UTF-8 中文名 ZIP 条目提取失败缺陷；新增 `ArchiveWriteActions` 接入归档页跨包复制/删除/添加本地文件；收紧 Binary 进度条最大宽度以缓解 150% DPI 状态栏截断。

---

## v6.7.0（2026-12-20 · 构建号 `20261220_142000` · Tag `v6.7.0`）

> 主题：**专业算法深度护城河补齐 + Beyond Compare 5 双边实窗审计 P0/P1 清零**

- **`v6.7.0-1`（全局 UI 底座 P0/P1 清零 + `.bfcpatch` v2 与 Hex 升级）**：修复激活标签首字裁切（`P0-7`）、三路径 CLI 槽位 `left right base`（`P0-1`）、选中行防洗白与 100% 进度块收起；升级流式 `.bfcpatch` v2（支持插入/删除/复制区间、SHA-256 校验、同偏移稳定排序与 `dryRun` 连续性预检）；解除 Hex `差异 2000` 概览条封锁（`P0-4`）、支持宽屏自适应 `16/24/32` 字节/行与默认数据解析器。
- **`v6.7.0-2`（表格整簿多工作表、`.xlsm`/`.ods`、高级容差 + P0/P1 清零）**：修复差异单元格背景色隐身与跳差异滚飞主键列（`P0-2`）、恢复 Excel `numFmt` 与数值右对齐、底部紧凑多工作表配对页签、新增 `.xlsm`/`.ods` 解析（单遍解压与上限提前中止）、高级数字/日期容差、表头右键快捷规则与 `.xlsx` 原日期类型写回。
- **`v6.7.0-3`（语法元素级规则、词级行内 Diff、PDF 中文完整提取）**：落地 BC5 风格语法元素级“重要/不重要”规则编辑器、词级行内 Diff、PDF `ToUnicode` CMap + `/ObjStm` 对象流中文完整提取（含严格边界与有界解压预算）、底部当前行上下对齐详情栏、状态栏元信息与三方合并面板标题/词级高亮/概览条。
- **`v6.7.0-4`（真双向同步 + 文件夹/图像/4 查看器 P0/P1 清零 + L2 发版）**：落地持久化双向同步状态库、重命名/移动 CRC32 精确识别（UI 预览 32 MiB 哈希防卡顿）与 `.gitignore` 过滤语法；文件夹修改时间列零截断（`P0-3`）、`FolderMerge` 基准列与 150% DPI 相对路径列宽优化；注册表防撞车与键路径加宽（`P0-5`）、PE 差异口径与标志解码（`P0-6`）、图像双色差异图与三区下栏、归档宽屏目录聚合与媒体全中文化封面并排；独立对抗审计清零 2 P0 + 2 P1 + 2 P2；空树清洁构建、`300` 生产文件 100% `≤ 1200` 行零豁免、CTest `55/55`、`gate.ps1 -Mode Full & RevertCheck` 全绿、`_real_samples/` 全库 `128/128` CLI（`3,695/3,695` 文件 100% 覆盖）与全 11 类工作流 `100%/150%` 实窗 + 9 组 BC5 双边对照全绿。

---

## v6.6.0（2026-12-17 · 构建号 `20261217_210000` · Tag `v6.6.0`）

> 主题：**全工作流 716 MB 真实文件硬伤彻底清零 + Beyond Compare 5 默认对齐 + Content-First 视觉瘦身与 Fluent 2.0 丝滑体验底座**

- **`v6.6.0-1`（P0 路由、表格、文本与三方合并硬伤清零）**：修复 `.docx`/`.pdf`/`.svg` 路由、已开标签跨类拖放与 3 路径启动三方合并；修复 1.3 MB HTML 表格闪退、微软 14.3 MB `.xlsx` 打不开与 120 列公式表漏差、30 MB CSV 引号拒读、GBK 财务 CSV 内嵌换行与 1 MiB 截停，`.xlsx` 默认锚点合并与智能列宽；修复 1 MB 单行 JS / 160 KB 尾 GBK 阻塞、Win-1252 相同白板、PDF/DOCX 提取与 55 MB 日志流式对比提速至 `0.27s`；三方合并自动启动、三源路径栏对齐与密集冲突漏报清零。
- **`v6.6.0-2`（文件夹、二进制、图片与 4 查看器硬伤清零）**：文件夹默认 BC5 大小+修改时间（2s）快比、单锁文件局部 `ReadError`、`.compare_backup` 自动排除与 `FolderMerge` 7 项高危缺陷清零；二进制取消永久熔断并支持“修改+插删”邻近重对齐与 UTF-8/UTF-16 解码；图片 24 MP 显著区域不塌缩、多页 TIFF/动图 GIF 逐页检测、顶对齐与 `alpha==0` 透明忽略；Media（MP4/M4A/MOV/MKV/MP3 流与旋转角/GBK ID3v1）、Archive（8h 时差/方法名/默认树）、Registry（原始大小写/无损补丁往返/全类型解码）、PE（导出/导入分组折叠与按节名对齐）全线硬伤清零并通过 18 项独立对抗审查整改。
- **`v6.6.0-3`（Content-First 空间瘦身、列宽纠偏与配色语义统一）**：全 11 页顶部 Chrome 压缩至 2 排（Table 工作表迁底栏且详情默认折叠、Image 改默认 2 上 1 下并支持切换三栏、Binary 折叠静态图例、FolderMerge 筛选入命令栏、Folder 根藏面包屑并收紧 `22px` 行高、Text 嵌入态默认精简）；`SessionTabBar` 根治激活标签首字被吞；取消全局 `setStretchLastSection(true)` 并消除 PE/Media/Registry 右侧重复键列；去除满屏薄荷绿与右侧 `Equal` 误涂，4 查看器统一接入用户差异调色盘。
- **`v6.6.0-4`（Fluent 2.0 丝滑体验底座 + 716 MB 全量实测 + L2 正式发布）**：落地 Win11 Mica Alt 无缝标签、6px→10px 悬停展宽细滚动条、22px 胶囊过滤、60/120Hz 惯性平滑滚动与 `F7`/`F8` 缓动跳转（可设开关）、浮层查找卡片、全 11 页紧凑路径历史下拉、双侧发光拖放遮罩、可撤销关闭标签 Toast、标签后台旋转进度环、总览条悬停快览气泡与 `Ctrl+K` 子序列模糊匹配；空树清洁构建 `520` 目标、`328` 生产文件 100% `≤ 800` 行零豁免、CTest `55/55`、`gate.ps1 -Mode Full & RevertCheck` 全绿、716 MB 真实样本库 `96/96` CLI（11/11 目录 `3,133/3,133` 文件 100% 覆盖）与 `44/44` 轮 100%/150% 物理桌面实窗验收全绿。

---

## v6.5.0（2026-12-16 · 构建号 `20261216_110000` · Tag `v6.5.0`）

> 主题：**全库欠账与高危缺陷彻底清零 + 文本比较 / 三方合并 / 文件夹三大高频核心引擎与体验质变**

- **`v6.5.0-1`（全库迭代欠账与高危缺陷清零）**：
  - **表格**：底层 `captureGridCells` 与 UI 统一单一真源 `kMaxGridColumns = 512`（移除 64 列与 256 字截断）；主键/列规则 UI 统一 1-based 同时保持 `.bfcsession` 规范 0-based 兼容；网格多选 `Ctrl+C` 复制整块 TSV；非 XLSX 自动隐藏选表行；修复右侧改动单元格误染绿色。
  - **二进制**：统一普通与空隙合并绘制原语（修复默认视图首半字节 `A_` 不可见）、画布绘制 `◆ 书签`、新增 `00..0F` 列头、放宽 `HexInspectorBar` 防截断、修复 `Ctrl+Shift+P` 快捷键冲突。
  - **壳层 / 归档 / 图片 / 注册表 / 核心**：主页 `Enter`/`Space` 历史打开与深色筛选按钮修复；标签页显示当前文件名与补全右键；设置页开放系统全部等宽字体；双选右键改用命名 Windows 互斥锁；归档子树批量提取改为单次流式/单次 `tar.exe` 消除 $O(N^2)$；图片高倍缩放切最近邻像素视图 + 融合画布右键吸色；**修复 P0 级注册表补丁导出使用 96 字截断预览写盘**；修复 **P1 级 CLI 三方合并丢原编码/BOM** 与 **文本内存比对 `ignoreComments` 漏传语言**。
- **`v6.5.0-2`（文本比较视觉连贯性与编辑手感跃升）**：中心沟槽差异连接桥按视口裁剪绘制（滚出 1px 不消失）+ 点击选块；全视口所有可见修改行统一渲染高对比度字符级行内差异；实时编辑改为后台异步差量刷新根除打字全屏闪烁；补齐 `CRLF`/`LF` 换行可视化标志、可点击差异总览条与软换行视觉行高同步。
- **`v6.5.0-3`（三方文本合并引擎换血与 BC5 级可视化消解）**：将 `TextMerger` 从 64 行贪心窗口重写为 **Myers / Patience 算法**（任意跨度大块增删不失步，两方支持手工锚点）；输出窗格左侧新增左/中/右彩色来源归属条 + 沟槽点击切换采纳；三源窗格实现同步滚动、全篇差异着色、解除 1 MiB 截断、`Ctrl+F` 搜索、冲突汇总统计与“先右后左”采纳。
- **`v6.5.0-4`（文件夹“类资源管理器”核心引擎与交互跃升）**：目录行汇总子目录差异状态/文件数/总字节数并着色；左右栏中间新增 BC5 风格状态与同步方向脊柱列（`=` / `≠` / `→` / `←` / `×`）；升级为多线程并发枚举比对 + 渐进式流式显示；补齐子目录“设为基准文件夹”+ 可点击面包屑、跨侧拖拽复制/移动、`F2` 原地内联改名、右键快捷排除免全盘重扫；修复 `FolderMerge` 遇符号链接/目录联接整批报错、无过滤及 3 倍冗余读盘（单遍三方流式比较）。
- **`v6.5.0-5`（全量对抗审计 + L2 正式发布）**：独立只读审查清零 4 项 P1 与 2 项文案 P2；空树清洁构建 `507/507`、CTest `55/55`、QmlLint、`gate.ps1 -Mode Full & RevertCheck`（`300` 生产文件 `0` 豁免 `≤ 800` 行）、4 GB（`4.51s` / `907.8 MiB/s`）与 5 万小文件/侧（快速 `7.21s` / 精确 `10.76s`）基线复测、28 轮 100%/150% 物理实窗（`stderr=empty`）、Inno Setup 封包与 clean-PATH 验机全绿。

---

## v6.4.0（2026-12-14 · 构建号 `20261214_155000` · Tag `v6.4.0`）

> 主题：**插件化彻底解耦 + Beyond Compare 5 级全线交互体验重塑**

- **`v6.4.0-0` ~ `v6.4.0-1`（旧格式清零与架构插件化封口）**：废除 V1 `.bfcsession`、V1/V2 `.bfcworkspace` 与 `formatVersion == 1` 恢复日志双轨兼容；删除 `CompareWindow` 全部 `findChild` 路径回退并新增 `Shell_FindChildPath_Forbidden = 0/0` 守卫；将 `bfc_shell` 约 716 行硬编码工作流描述/校验/标题全部下沉至各业务模块 `workflowfactory` 注册表。
- **`v6.4.0-2`（Shell/主页 + 文本 + 文件夹核心交互重构）**：取消临时标签伪 `*` 与冗余关闭弹窗、切离运行中文本标签不再强杀、支持中键关标签与 `Ctrl+T`；**彻底删除 `TextEditDialog` 弹窗**，常规文件（≤ 8 MiB）默认统一进入主窗格实时编辑并默认显示“全部”视图与底部字符对齐详情；**修复文件夹右键“复制到右侧/左侧”方向接反 P0 缺陷**；补齐全部快捷键、右键菜单、规则自动重比与 `FolderMergeDialog` 拖放/跳转。
- **`v6.4.0-3`（二进制 / 表格 / 图片 / 4 类专业查看器交互齐平）**：Binary 首半字节反馈、350ms 动态重比不跳回 Diff #0 与连续替换；Table 网格 `F7`/`F8`/`Ctrl+F`/`ExtendedSelection` 与重比保持滚动；Image 180ms 防抖预览、800% 缩放与 0–100% 卷帘；4 类专业查看器统一 `Ctrl+F` 快滤与右键/列宽修复。
- **`v6.4.0-4`（L2 正式发布）**：空树构建 `497/497`、CTest `55/55`、`284` 生产文件 `0` 豁免、28 轮 100%/150% 物理实窗全绿。

---

## v6.3.1（2026-12-13 · 构建号 `20261213_180000` · Tag `v6.3.1`）

> 主题：**全库零老残留与架构彻底纯化专项**

- 删除 `taskframework.{h,cpp}` 双轨老执行器（全库统一 `AsyncTaskHost`）；`test_comparewindow_ui` 与 `test_responsivecommands` 接入 `BfcUiTestApp`；业务 UI/Shell 零散 `QSettings` 全部收口至 `settingsstore`。
- 6 个业务 UI 库内部头文件改为 `PRIVATE` + 工厂解耦，`Shell_ConcretePageTypeRefs`（`57→0`）与 `Shell_ConcretePageIncludes`（`11→0`）彻底清零。
- 拆解全部 24 个历史 `> 800` 行大文件，清空 `BFC_LEGACY_LINE_CEILINGS`（`24→0`），`286` 生产文件 100% `≤ 800` 行并完成 L2 正式发布。

---

## v6.3.0（2026-12-13 · 构建号 `20261213_160500` · Tag `v6.3.0`）

> 主题：**全能 BC5 深度超越与生产力飞跃**

- **`v6.3.0-1`（Text）**：标准 Unified Diff（`.patch`/`.diff`）导出与正反向应用向导（±50 行模糊偏移与冲突预览）、10 项不重要文本规则预设与内联差异降级、`F2`/`Shift+F2` 书签循环与手工对齐持久化。
- **`v6.3.0-2`（Folder）**：选中项/子目录 `Shift+F5` 局部增量刷新、可折叠子文件差异级联 HTML 报告、目录级多文件 `.patch` 导出、规则比较联动 JSON/XML/INI 结构化规范化与不重要正则。
- **`v6.3.0-3`（Binary + CLI）**：Hex 通配符掩码搜索（`??`）、`Alt+Left`/`Alt+Right` 偏移导航历史、`.bfcpatch` 二进制补丁导出/应用；CLI 支持 `--patch` 与 `--include-file-diffs`。
- **`v6.3.0-4`（L2 正式发布）**：空树构建 `455/455`、CTest `55/55`、性能基线复测与 26 轮 100%/150% 物理实窗全绿。

---

## v6.2.0（2026-12-11 · 构建号 `20261211_110000` · Tag `v6.2.0`）

> 主题：**基于模块化新底座的四大 BC5 护城河超越专项**

- **`v6.2.0-1`（Text 对齐实时编辑）**：落地 `TextAlignMap` 与 `TextAlignController` 实现虚拟占位行映射、斜线底纹、300ms 异步重比与编辑期筛选；拆分 `foldercomparedialog.cpp`（3516 行→7 文件）。
- **`v6.2.0-2`（Table 真双栏网格与 `.xlsx` 原位写回）**：新增保留多工作表与格式的 `.xlsx` 单元格/整行写回与默认 `TableGridView` 双栏电子表格网格；拆分 `tablecomparedialog.cpp`（2092 行）。
- **`v6.2.0-3`（Picture 专业视觉检视）**：多尺度自动像素对齐、有界 EXIF/ICC 元数据差异面板、单侧独立旋转/翻转与自动闪烁（Flicker）模式；拆分 `imagecomparedialog.cpp`（2116 行）。
- **`v6.2.0-4a / 4b`（债务清零 + 模板掩码 + 4 查看器深度升级）**：核心 `QSaveFile` 债务 `18/18` 清零；新增按工作流会话默认模板与自定义文件格式掩码；Archive 安全树形提取、PE 深度导出表与离线只读 Authenticode 证书解析、Media 内嵌封面并排对比、Windows 注册表树只读快照对比（`reg://`）。
- **`v6.2.0-5`（L2 正式发布）**：空树构建 `432/432`、CTest `52/52`、性能基线刷新与 26 轮物理实窗全绿。

---

## v6.1.1（2026-12-09 · 构建号 `20261209_144500` · Tag `v6.1.1`）

> 主题：**架构清债与机械棘轮守卫收口（Arch-1 ~ Arch-6）**

- `CompareWindow` 全面切至 `IWorkflowPage*`，拆分 `comparewindow.cpp`（5683→多域文件）与 `textcomparedialog.cpp`（6837→多域文件）。
- 全部 11 类工作流从裸 `QThread` 子类迁至 `AsyncTaskHost`，写盘统一收口至 `AtomicDocumentWriter`，用户设置收口至 `settingsstore`。
- 拆分 `bfc_io` 层与 `Source/tests/{t1_core,t2_ui,t3_shell}/`，抽离 `Source/cmake/legacy_guards.cmake` 机械守卫并完成 L2 发布。

---

## v6.1.0（2026-12-09 · 构建号 `20261209_124000` · Tag `v6.1.0`）

> 主题：**二维模块化架构与测试底座落地、全量 P1 清零及 BC5 高频差距补齐（含 `v6.0.1` 缩放热修）**

- 建立 `Source/ui/{kit,binary,text,folder,table,image,viewers,shell}/` 8 模块库（A5 + A6 双隔离）、`bfc_ui_test_support` 沙箱测试底座与 `IWorkflowPage` / `PreferencesBus` / `AsyncTaskHost` / `AtomicDocumentWriter` 四大底座；全量接通 13/13 项自定义快捷键与全局 `Ctrl+滚轮` 缩放。
- 废除共享 `binaryPage_` 拆出独立 `BinaryComparePage`（增删字节虚拟空隙对齐、选区一键复制合并、内联查找栏）；Table 原编码无截断 CSV 写回；Folder 拆出 `FolderFilterBar` 与打通 `FolderMerge ↔ TextMerge` 回传闭环；Text 落地 14 语言跨行状态机词法扫描器、独立 `TextFindBar` 与动态 `QTextBlock` 三方合并冲突区间。

---

## v6.0.0（2026-12-07 · 构建号 `20261207_152000` · Tag `v6.0.0`）

> 主题：**全库历史遗留清扫、结构化配置比对、两方直发合并与开源就绪（SemVer 统一）**

- 完成全库三路遗留审计清理，统一 SemVer 2.0 版本号；Hex 紧凑 16 列排版与全局缩放；JSON/XML/INI 结构化配置预处理比对；两方文本比较直发合并与空基准两方合并；主窗口多屏几何记忆；补齐 GPLv3 `LICENSE`、`CONTRIBUTING.md`、GitHub Actions CI 与性能基线刷新。

---

## V5.8 – V5.9（2026-12-06 ~ 2026-12-07 · Tag `v5.08` / `v5.09`）

- **V5.8（`v5.08`）**：修复 V5.7 审查定位的全部 **100 项缺陷（14 P0 + 52 P1 + 34 P2）** 与 2026 品牌文案焕新；Folder 较新/较旧、快滤、规则内容比对与逐项冲突裁决；Text 底部逐字对齐条、`Ctrl+H` 替换与编码转换；Picture 缩放平移/像素偏移/XOR/单通道；Hex 独立标签现场与 Data Inspector；资源管理器双选直比、多窗口、会话分组、命令面板（`Ctrl+K`）、差异调色盘、快捷键编辑器与 11/11 打印/CLI `--report`。
- **V5.9（`v5.09`）**：移除常驻经典菜单栏；Folder 归档原地展开、`.bfcsnap` 快照与独立 Folder Sync 卡片；Text 移动块检测、等价替换与 `.docx`/`.pdf` 纯文本提取对比；Table 可编辑电子表格视图与列映射；PE 导入/导出表与签名、Registry 相同项与 `.reg` 补丁、Archive 树形视图与 4 查看器统一快滤。

---

## V4.0 – V5.7（历史基线归档）

- 对应源码与历史记录由 Git Tag（`v5.01` ~ `v5.07`）永久留存；`V5.7` 确立了 6 层无 UI 核心架构、49/49 CTest、100%/150% 物理实窗与 4 GB / 5 万文件本机性能基线。
