# Compare 对比大师 v9.4.0（构建号 `20270102_193800`）

> 里程碑主题：**UI 交互底座约束升级 × 全仓用户体验与 BC5 克制感精修专版（Batch 0–4 全量交付 × 独立代码与真 DPI 视觉克制双路对抗审查双 PASS · 0 P0 / 0 P1 · `OptionalPanel` / 严格事务态 `SessionRulesDialog` / `ResponsiveCommandBar` 溢出防丢失与 `Reload ↔ Cancel` 动态单槽位 / 5 条自动化 UX 架构硬守卫 · 全仓默认态彻底降噪、清零假动作/死胡同/反直觉 · 三方文件夹合并与注册表升级层级树视图 · 归档异步后台解压与解锁横幅 · 壳层细节与工程师腔清零 · `TextComparePage` 瘦身至 2,080 行）**

## 核心能力与体验升级

1. **UI 交互底座约束升级与 5 条 UX 契约硬守卫（Batch 0）**：
   - 落地 `OptionalPanel` 可选检视面板统一协议（默认隐藏、`视图` 菜单可勾选开关、自动记忆、与工具栏/关闭键双向同步且单一真源回调），`SessionRulesDialog` 严格事务态快照与静默回滚（支持 `应用于：` 范围与 `应用/确定/取消`），`ResponsiveCommandBar` 溢出防丢失与全 11 页 `Reload ↔ Cancel` 动态单槽位（150ms 防抖，彻底消除空闲态灰色取消键）；
   - `printbus` 引入统一 `PrintJobConfig` 驱动预览/打印/导出 PDF，`settingsstore` 升级最近 15 条 `autoSession` MRU 环形列表，按 BC5 取消首次启动打断弹窗（`OnboardingDialog`），`CmdPalette` 动态读取全部快捷键零硬编码，并沉入 5 条自动化 UX 架构硬守卫。
2. **全仓默认态降噪与 BC5 克制感精修（Batch 1）**：
   - **二进制页**：`HexInspectorBar` 接入 `OptionalPanel` 默认收起并重构为对齐结构化小表（消灭折行红字墙）；异尺寸概览按 `max(A, B)` 刻度计算，规则偏移支持 `0x` 十六进制，编辑防抖期保留旧差异淡化态不瞬闪；
   - **图像页**：左右双侧栏与元数据面板接入 `OptionalPanel` 默认收起，修复 `ImageNavigatorOverlay` 遮挡，统一 800% 几何缩放步进与 ROI/遮罩单条删除；
   - **三方文本合并 & 表格页 & 首页**：三方合并补齐 `视图` 菜单并将详情条与冲突表接入 `OptionalPanel`；表格页解除 `1380px` 隐藏阈值确保 `1280×800` 与分屏下搜索与切换始终可达、补齐 `视图/编辑/搜索` 菜单、空态与只读格式自动隐藏灰按钮操作条；首页去重 Logo / 主题开关 / `Ctrl+K` 胶囊，并将会话详情固定为首屏可见。
3. **清零全仓「假动作、死胡同与反直觉」（Batch 2）**：
   - 文件夹/表格/文本三大核心页 `SessionRulesDialog` 全面事务化；PE / 媒体规则弹窗补齐真实可用规则；
   - 打印预览 → 导出 PDF 所见即所得透传全部页面/边距/灰度/页码配置，修复 150% DPI 页边距裁切；
   - 接通 15 条自动保存历史、对齐 `Ctrl+S` 与 `Ctrl+Shift+S`、`SettingsDialog` 增设外部文件转换器直达管理入口；
   - 归档比较（ZIP/7z/RAR）补齐初始化树视图动作条、异步后台解压不卡顿、树视图与 `F7/F8` 选区联动、加密归档直显解锁横幅与完整 `视图` 菜单。
4. **顺手感打磨、双页树形视图升级、壳层收口与热点瘦身（Batch 3–4）**：
   - `FolderSyncPanel` 移除多余「接受预览」二段门禁；文件夹 8 项视图过滤接入互斥 `QActionGroup` 与状态胶囊；
   - `FolderMergePage`（拆分独立 `FolderMergeTableModel`）与 `RegistryComparePage` 升级层级树视图并默认收拢次要列，补全 `视图/编辑/搜索` 菜单与量化 `.reg` 补丁导出弹窗；
   - 媒体页协议键人话映射与封面大图/导出/图像对比；PE 页默认折叠无差异头/节表并支持 `F7/F8` 自动展开；
   - 壳层与文本细节收口（经典菜单栏自动隐藏汉堡菜单、去 `[比较中]` 标签横跳、`SplitSessionView` 激活高亮、单标签拖出保护、`ExternalChangeBanner` 明确左/右/双侧、`ToastWidget` 悬停暂停、`CmdPalette` 空态与多屏钳制、`SettingsDialog` 侧栏搜索/实时主题预览与析构安全回滚、解开 `Ctrl+Shift+F` → `Ctrl+Shift+L` 快捷键冲突、清零全仓工程师腔）；`TextComparePage` 瘦身至 `2,080 / 2,500` 行；全仓 `5,912/5,912` 中英双语零漏译。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v9.4.0_Setup_x64.exe`（简体中文 / English 双语零前置弹窗现代安装向导，默认当前用户安装免 UAC，支持可选加入用户 `PATH`、`App Paths`、资源管理器右键菜单与卸载保留/清除数据选项）。
- **绿色便携运行（零写注册表）**：复制整个 `Compare/` 目录（内置 `portable.flag`）运行 `Compare.exe` 或 `Compare.com`（请勿单独复制 `.exe`）。
