# Compare 对比大师 v7.9.1（构建号 `20261225_211800`）

> 补丁主题：**全软件可点击 UI 表面穷举巡检与深度体验精修版（12 大工作流满载真实样本 × 全部 13 个独立弹窗 + 2 个内联弹窗 × 全部 9 个 `SessionRulesDialog` 全子页签 × `SettingsDialog` 全 6 页签 × `HelpDialog` 全 5 页签 × 菜单与运行时浮层 · 双主题 × 100%/150% DPI 独立视觉审图与机审 0 P0 / 0 P1 清零）**

## 核心修复与精修

1. **4 项 P0 严重缺陷彻底根治**：
   - **深色模式三方文件夹合并表格可读性**：`FolderMergePage::applyPreferences()` 在深浅主题切换时自动重刷行背景色，根治白字配浅色马卡龙底；
   - **PE / 版本比较分组标题缺字豆腐块**：`ExecutableResultModel` 分组行改用 `Qt::DecorationRole` 矢量 `ChevronRight`/`ChevronDown` 图标（并同步清理 `FolderResultModel` 的 `U+2304` 字符），彻底消除微软雅黑 Bold 缺失字形导致的 `▯` 豆腐块；
   - **拖放引导浮层 `DropOverlay` 渲染恢复**：将 `DropOverlay` 移出 `QSplitter`（`SplitSessionView`）改挂至 `workspaceShell` 顶层容器，2 区与 3 区虚线引导浮层清晰可见；
   - **主页切回当前激活标签页**：连接 `QTabBar::tabBarClicked`，从主页点击当前已选中的标签页即可立即切回对应比较工作流。
2. **10 大类 P1 对比度、窄栏自适应、150% DPI 零溢流与弹窗一致性**：
   - 重构 `QProgressBar` 纯 QSS 配色达到全区间 WCAG AAA 对比度，消除浅色模式 100% 饱和蓝条上黑字发暗；
   - `ResponsiveCommandBar::updateMode()` 支持按自身容器宽度折叠，配合统一 `ElidedStatusLabel`（状态消息与指标）彻底消除分屏窄栏工具栏压扁与状态栏折行裁切；
   - 提升暗色 `dangerText`/`textDisabled`，修复 `BinaryReportDialog` 与 `TextRulePresetsDialog` 暗色对比度，并在 `AppleProxyStyle` 统一全软件弹窗底栏为 `[取消] [主操作]`；
   - 修复 `HomeSessionRail` 分组筛选芯片换行省略、文件夹/表格 `SessionRulesDialog`（含 150% DPI）零双向滚动条、`SettingsDialog` 格式表列宽与 Tab 4 标题字重、图像比较折叠侧栏后视口居中、归档表列间距与 `ToastWidget` 位置避让；
   - 新增永久性 CTest 全表面穷举守卫 `WindowTests::exhaustiveClickableUiAudit`。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.9.1_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
