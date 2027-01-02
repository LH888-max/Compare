# Compare 对比大师 v9.4.0 更新日志

构建号：`20270102_193800` · 发布日期：2027-01-02

## UI 交互底座约束升级与 5 条 UX 契约硬守卫（Batch 0）
- 在 `workflowux` 新增 `registerOptionalPanel(...)` 可选检视面板统一协议（默认隐藏、自动挂载 `视图` 菜单可勾选开关、自动持久化并与面板关闭键/工具栏双向同步，统一 `onChanged` 与 `QAction::toggled` 单一真源通知）。
- 升级 `SessionRulesDialog` 严格事务态快照（含 `QRadioButton`/`QSlider`/`QDateTimeEdit`/复选列表），统一底部「`应用于：` + 范围 + `应用`/`确定`/`取消`」与静默回滚（`isEditing()` 守卫防编辑期中途灰窗）。
- 升级 `ResponsiveCommandBar` 窄窗/分屏辅助控件「更多」菜单防丢失兜底与 `bindReloadCancelSlot` 动态单槽位（150ms 延迟切换，消除空闲态灰色取消键）。
- 收口 4 处单一真源：`printbus::PrintJobConfig` 统一预览/打印/PDF 导出、`settingsstore` 升级 15 条 `autoSession` MRU 环形历史、取消 `OnboardingDialog` 首启弹窗、`CmdPalette` 动态读取全部自定义快捷键；沉入 5 条自动化 UX 架构硬守卫至 `test_workflow_maturity_contracts`。

## 全仓默认态降噪与 BC5 克制感精修（Batch 1）
- **二进制对比页**：`HexInspectorBar` 接入 `OptionalPanel` 默认收起并重构为对齐多列结构化小表（消除折行红字墙）；异尺寸文件概览刻度与进度改为按 `max(A, B)` 计算；起始偏移/长度支持 `0x` 十六进制；对齐单次/全部替换变长能力；编辑防抖期保留旧差异淡化态不瞬闪。
- **图像对比页**：左右双侧栏与元数据面板接入 `OptionalPanel` 默认收起；`ImageNavigatorOverlay` 改挂 `diffPane` 消除遮挡；统一缩放滑块与滚轮至 `800%` 几何步进；支持 ROI/遮罩单条删除与状态栏防裁切。
- **三方文本合并、表格页与首页**：三方文本合并补齐 `视图(&V)` 菜单并将 `TextDetailBar` 与冲突表接入 `OptionalPanel`；表格页消除 `1380px` 隐藏阈值确保 `1280×800` 与分屏下搜索与切换常显、补齐 `视图/编辑/搜索` 菜单、空态与只读格式自动隐藏灰按钮操作条；首页去重 Logo/主题切换/重复 `Ctrl+K` 按钮并固定会话详情首屏可见；全 11 页统一接入 `Reload ↔ Cancel` 动态单槽位并移除冗余侧标题行。

## 清零全仓「假动作、死胡同与反直觉」（Batch 2）
- 文件夹/表格/文本三大核心页 `SessionRulesDialog` 全面事务化，PE / 媒体页补齐真实可用规则（忽略时间戳/校验和、忽略大小写/首尾空白）。
- `ApplePrintPreviewDialog` 导出 PDF 完整透传纸张/方向/页边距/灰度/页码范围（修复灰度样式插入位置与多页裁剪区域），页边距改为 2×2 布局防 150% DPI 截断。
- 接通 15 条自动保存 MRU 历史、统一 `Ctrl+S` 与 `Ctrl+Shift+S`、`SettingsDialog` 增设「管理外部文件转换器…」直达入口；归档对比补齐初始化树视图动作条、异步后台解压（支持取消写作宿主）、树视图与 `F7/F8` 同步、加密归档直显解锁横幅与完整 `视图` 菜单。

## 顺手感打磨、双页树形视图升级、壳层收口与热点瘦身（Batch 3–4）
- 文件夹同步移除多余「接受预览」二段门禁；文件夹 8 项视图过滤接入互斥 `QActionGroup` 与状态胶囊；`快速预览`/`操作日志` 接入 `视图` 菜单；移除重复刷新键。
- `FolderMergePage` 升级层级目录树（拆出独立高内聚 `FolderMergeTableModel`）并默认收拢 6 列次要列，补齐冲突导航与完整菜单；`RegistryComparePage` 升级可折叠键树并提升 `.reg` 补丁导出可见度与量化确认弹窗。
- 媒体页协议键人话映射（原始键置 Tooltip）与封面大图/图像对比/导出；PE 页默认折叠无差异头/节表并支持 `F7/F8` 自动展开（`PairedResultView::setBeforeNavigateHook`）。
- 壳层与文本细节收口：经典菜单栏自动隐藏汉堡菜单、去标签页 `[比较中]` 前缀防横跳、`SplitSessionView` 激活侧高亮、单标签拖出防克隆、`ExternalChangeBanner` 明确左/右/双侧、`ToastWidget` 悬停暂停、`CmdPalette` 空态与多屏边界钳制、`SettingsDialog` 侧栏搜索/实时主题预览/析构安全回滚/4 列格式表/非阻塞 Git 反馈；解开 `Ctrl+Shift+F` → `Ctrl+Shift+L` 冲突；修复 `TextDetailBar` 字体度量行高与结构化树工具栏溢出，清零残余工程师腔；`TextComparePage` 瘦身至 `2,080 / 2,500` 行。
- 完成全仓 `5,912/5,912` 中英双语零漏译与离线 `F1` 帮助同步；前置独立代码与真 DPI 视觉克制双路对抗审查清零全部 1 P0 + 7 P1 + 3 P2，最终签收双 **PASS（0 P0 / 0 P1）**。
