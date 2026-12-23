# Compare 对比大师 v7.6.0（构建号 `20261223_113000`）

> 里程碑主题：**全软件可点击表面深度 Apple 视觉与交互收口（`AppleProxyStyle` 原生级弹出菜单 + Win11 DWM 弹窗圆角 + Plan A 扁平主页菜单 + 全仓去 Win95 助记符/双箭头 + 深色纯白 CTA 与 Apple 日历 + 40 项实窗交互硬断言与 90 张双主题零遮挡对抗审计 0 P0 / 0 P1 · 全库 403 生产文件 `<= 1,200` 行 · `191/191` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 自检 · `63/63` 实窗/离屏 CTest · `4/4` QmlLint）**

## 核心更新

1. **弹出菜单与全站浮层渲染引擎升级（`AppleProxyStyle` + Win11 DWM 原生圆角）**：
   - 新增 `Source/ui/kit/appleproxystyle.{h,cpp}`：全面接管 `QMenu` 绘制，采用实心 Apple 蓝选中胶囊、纯白反白文本与图标、严格右对齐快捷键、1.5px SF Symbols 细箭头与勾选标记、清晰分组分割线；
   - 升级 `DialogFrameEventFilter`：为全部 `QMenu`、`QComboBox` 下拉列表与 `QCalendarWidget` 弹窗启用 Windows 11 原生 DWM 圆角（`DWMWCP_ROUND`）与柔和细描边；自动保持二级级联子菜单 `+6px` 呼吸间距防压边切圆角；自动中文化 `QMessageBox`、`QInputDialog` 按钮与所有文本框右键内置动作（撤销/重做/剪切/复制/粘贴/删除/全选）并消除 Win32 下划线助记符，同时自动挂载主按钮蓝底强调样式；
   - 彻底根治 `apptheme_icons.cpp` 选中态 `active` 给已有 `fill=` 元素重复注入属性导致的 SVG XML 解析失败（修复帮助页选中「快速上手」「关于」时 `?` / `i` 图标隐身）；
   - 深色模式 `accentFill` 升级为 `#0070E0`、`cancelBg` 为 `#C92A2A`，实现深色模式全部主 CTA 与取消按钮纯白清晰文字并保持 WCAG ≥ 4.5:1 对比度。
2. **Plan A 顶栏菜单重构与全仓旧助记符/箭头清零**：
   - 主页点击左上角 `≡` 展开 7 项扁平 100% 可用菜单（零套娃、零灰选项），工作页保留干净分类菜单并在非父文件夹子会话时自动隐藏未激活子导航项；
   - 全仓清除 `windowmenuactionbinder.cpp`、`workflowux.cpp`、`binarywidgets.cpp`、`textcomparemenubar.cpp` 中的 Win95 `(S)(F)(E)(R)(V)(T)(H)(N)` 助记符；
   - 修复 `FolderAlignOverrideDialog`（「常用预设」）与 `ExternalConverterDialog`（「示例模板」）双箭头问题；替换 `FolderCompareDialog` 日志抽屉、`TextCompareWidgets` 行内差异、`ExecutableCompareDialog` 与 `FolderResultModel` 的粗黑硬编码三角为 SF Symbols 线性图标与细箭头。
3. **剩余工作页、独立业务弹窗、日历与全局组件像素级精修**：
   - **Apple 日历弹窗（`QCalendarWidget`）**：替换 2005 年代 Qt 绿圆箭头为单色 Apple 左右细箭头、柔和深色周末珊瑚红 `#FF6961`、新增 `AppleCalendarDayDelegate` 绘制 6px 圆角蓝胶囊选中日期（透明底零残边）；
   - **设置页与业务弹窗**：重修 `SettingsDialog` Tab 2/3/4 表格行高（36–38px）、单元格内边距容器与列宽彻底消除边框碰撞与右侧截断，补强深色 `SegmentedGroup` 与主页主题切换器对比度；修复 `TextRulePresetsDialog` 30px 列表行高与深色复选框；优化 `TextPatchDialog` 卡片与全宽列宽、加宽 `BinaryReportDialog` 64 位偏移列零 `...` 截断、修复 `HelpDialog` `Keyboard` 图标与 Qt RichText 提示框边距、对齐 `FolderTouchDialog` 下拉框宽度、补齐 `SettingsIntegrationPage` 主/危按钮层级；
   - **工作页与全局微调**：精修 `TextMergeDialog`（四窗格 `flushViewport`、冲突条胶囊按钮、工具栏图标）、`FolderMergeDialog`（加宽 `三方状态` 列与图标）、`FolderSyncPanel`（`ToggleSwitch` + Apple 表面卡片）、`RegistryCompareDialog`（紧凑 `A/B` 徽章与只读本机键弹窗）、`HexInspectorBar` / `HexSearchBar` / `TextFindBar`；修复 6+ 标签时 `QTabBar` 滚动箭头 `<` `>` 变白块、`QSplitter::handle` 1px 发丝分割线、深色 `Toast` 关闭按钮可见性、文本底栏 `≠` 左边距及打开 `CmdPalette` 自动关闭活跃菜单。
4. **全表面实窗交互验收与 L2 门禁实证**：
   - 动态 `PerMonitorV2` 读取物理屏幕（`2560×1440`、`WorkingArea=2560×1368`、`150% DPI`），完成 40/40 真实交互硬断言（菜单级联 `+6px`、分割条左右拖拽、窄/标准/最大三档缩放、`Ctrl+滚轮` 跨页放大缩小、概览点击跳转、日历与下拉展开、浅/深双主题热切）与 90 张零遮挡浅/深双主题实窗截图的 3 轮独立对抗视觉审计（0 P0 / 0 P1）；
   - `gate.ps1 -Mode Full -OffscreenTests` 与 `RevertCheck`（回滚 `apptheme.cpp` 必红 `8` / 恢复 `0`）双绿；空树 L2 清洁构建、`63/63` 实窗 CTest、`4/4` QmlLint、`audit_install.ps1`（`213` 文件、`127,829,907` 字节）、Inno Setup 单文件封包、`FormalAudit` 及 clean-PATH / `27/27` 畸形脏样本零崩溃验证全部通过。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.6.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录（213 个文件）运行 `Compare.exe`（请勿单独复制 `.exe`）。
