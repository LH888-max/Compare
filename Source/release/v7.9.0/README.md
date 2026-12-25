# Compare 对比大师 v7.9.0（构建号 `20261225_201500`）

> 里程碑主题：**BC5 无缝手感统一、100% 纯 Apple 精修、本地高频闭环与极致瘦身版（全 11 页工具栏统一 + Apple 分 Tab `SessionRulesDialog` · 45+ 控件升级 `ToggleSwitch` · 纯本地文件夹平铺/外部导出/打开方式 · 扩展 7 编码 + 无损 `Windows-1252` 写回 · 窗口切回外部修改横幅 · 纯 Qt Widgets Apple 主页卸载全部 QML/QtQuick/D3D 依赖使绿色包瘦身约 `-65%` · 双栏代码缩略图 Minimap · 主窗口多标签左右分屏 Split View · Win11 Sparse MSIX 一级右键菜单与原生刷新率滚动 · 全可点击 UI 表面自动化巡检 + 独立对抗审查 20 项发现清零）**

## 核心更新

1. **全 11 页 UI 彻底统一与纯 Apple 精修（Batch 1）**：
   - 统一全 11 类工作流单行紧凑工具栏 4 段秩序与口径；沉淀 Apple 分 Tab `SessionRulesDialog` 取代旧式下砸抽屉，释放 ≥85% 主视口给对比内容；
   - 文本页路径栏下方升级为 20px 可点击元信息胶囊（时间 · 大小 · 语言▾ · 编码▾ · LF/CRLF）；补齐 100% 工作流页 `EmptyStateOverlay` 与图像可折叠侧栏；
   - 45+ 处规则与弹窗开关统一升级 `ToggleSwitch`；标签栏升级 13px 类型图标 + 柔和圆点 `●` + 中键关闭；文件夹图标接入 `formatregistry` 单一真源；`DropOverlay` 升级支持三方合并三区拖拽；清零 UI 残余硬编码色值与固定尺寸。
2. **纯本地 BC5 高频功能闭环（Batch 2）**：
   - 文本引擎扩充 `Shift-JIS`、`Big5`、`EUC-KR`、`ISO-8859-1`、`UTF-32 LE/BE` 编码，并开放 `Windows-1252` 无损写回守卫（含 `AtomicDocumentWriter` 全通道不可表示字符保护，绝不静默替换 `?`）；
   - 文件夹比较新增 **忽略目录结构（Flatten 平铺视图，确定性同路径优先配对 + 跨目录精确复制/移动目标）**、**复制/移动到外部文件夹（保留结构与平铺冲突保护）** 与 Win32 `SHOpenWithDialog` **外部程序打开（Open With）**；
   - 新增窗口切回外部文件修改检测与顶部柔和横幅 `ExternalChangeBanner`（一键重载/忽略、自有保存自动刷新基线、支持含 `#`/`!` 路径与文件替换为目录检测）。
3. **纯 Qt Widgets Apple 主页与绿色包极致瘦身（Batch 3）**：
   - 将原 4 文件 QML 主页 1:1 重写为纯 Qt Widgets 组件（`HomePageWidget` / `HomeSessionRail` / `HomeSessionDetailCard` / `HomeDropZone`），彻底卸载 `QtQuick` / `QtQml` / `QtQuickControls2` / `QtQuickWidgets` / `d3dcompiler_47` / `dxcompiler`；
   - 将 `vc_redist.x64.exe` 与压测工具移出绿色便携目录 `Compare/`，绿色便携运行包由 ~`127 MiB` 瘦身至 **`~44 MiB`（`-65%`）**，单文件安装包同步大幅瘦身。
4. **高阶交互、Win11 一级右键与全可点击表面巡检（Batch 4 & 独立对抗审查）**：
   - 文本比较新增双栏可选 **代码缩略图（Minimap）**（直接映射全量差异标记，十万行大文件零漏标、视口透镜拖拽联动、会话持久化）；
   - 主窗口新增 **同窗多标签左右分屏（`SplitSessionView`）**（标签右键/命令面板一键分屏、50/50 布局、聚焦副屏 `Ctrl+S`/`F5` 与拖放精准响应、提升为主屏/取消分屏）；
   - 修复 `AppxManifest.xml` `TargetDeviceFamily MinVersion="10.0.19041.0"` 与 `bump_version.ps1` 锚定守卫，在设置页新增 **资源管理器与 Win11 一级右键菜单（ClassicCom / SparseMsix / 卸载）** 卡片（支持无 `pwsh` 终端回退系统 Windows PowerShell、可即时取消不卡顿）；平滑滚动自动匹配原生显示器刷新率（60–240 Hz）；
   - 建立全可点击 UI 表面自动化遍历 + `auditWidgetTree()` 机审 + 100%/150% DPI 真字体视觉验收（0 P0 / 0 P1），独立只读对抗审查定位 2 P0 / 9 P1 / 9 P2 共 20 项发现并全部修复固化回归单测。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.9.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
