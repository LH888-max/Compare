# Compare 对比大师 v7.5.0（构建号 `20261223_091500`）

> 里程碑主题：**全仓深度 Apple 视觉质感精修与实窗像素级硬伤清零（4 轮浅/深双主题对抗 QA × Beyond Compare 5 双边实窗对照 · 全仓 401 生产文件 `<= 1,200` 行 · `190/190` 头文件 `<= 300` 行且全量登记 · `22/22` 棘轮 `0/0` · `19/19` 守卫自检 · `63/63` 实窗/离屏 CTest · `4/4` QmlLint · `gate.ps1` / `RevertCheck` 全绿）**

## 核心更新

1. **主题底座、SF Symbols 图标库与全局 QSS 视觉精修**：
   - `apptheme_icons.cpp` 新增 8 枚 1.5px SF Symbols 风格线性 SVG 图标（`ZoomIn`/`ZoomOut`/`FitView`/`RotateLeft`/`RotateRight`/`FlipHorizontal`/`FlipVertical`/`Keyboard`），全库共 58 枚；修复 `resolveIconColor` 中 `QIcon::Selected` 蓝底蓝标隐身问题（改为纯白 `#FFFFFF`），彻底解决设置页与帮助页选中导航图标不可见；
   - `apptheme_qss.cpp` 根治 `QAbstractScrollArea::corner` 滚动条白角块、去除激活标签页底部黑线、`flushViewport="true"` 消除双层框线与刺眼焦框、新增 `statusBarControl` / `flatActionBar` / `commandSeparator` 语义属性，收敛全站 11 类工作流柔和路径槽与无框按钮；移除 `:focus:enabled` 误染灰底（修复 `树形`/`规则` 残留灰块）；
   - `SessionTabBar` 修复空标签栏返回 `200px` 占位宽导致 `+` 远离 `主页` 的断层；`ResponsiveCommandBar` 优先折叠装饰竖线再折叠功能按钮，修复 `QSizePolicy::Maximum` 宽度估算同时保留 `requestedMinWidth` 护栏，100%/150%/200% DPI 全绿；
   - `PairedResultView` 接入 `EmptyStateOverlay`（消除零调用死代码）、隐藏左侧冗余中缝滚条、统一半透明状态徽章与 `LeftBadge`/`RightBadge` 柔和色阶。
2. **QML 会话主页重构（真正 Apple 浮卡层次）**：
   - 修正 `ModernNavigation.qml` 浅/深主题画布与卡片明暗反转（浅色 `#F5F5F7` 画布托起 `#FFFFFF` 浮卡，深色 `#1C1C1E` 画布托起 `#2C2C2E` 浮卡），升级 4 张核心卡片为 `114px` 纵向呼吸卡片并加柔和底影；
   - `HomeDropZone.qml` 右侧新增 Apple 蓝主操作按钮（`快速命令 Ctrl+K`）直达 `CmdPalette`；`HomeSessionRail.qml` 升级 `44px` 双行会话条目与左侧 `3px` 蓝指示条；`HomeSessionDetailCard.qml` 精简为紧凑单行续接底栏。
3. **文本、文件夹、表格、图片、二进制与专业查看器逐页像素级清零**：
   - **文本对比**：`全部/差异/相同/上下文` 收入 `SegmentedGroup`、`TextDiffGutter` 升级克制 2px 边胶囊 + 错位/悬停柔和贝塞尔桥、柔和行号槽着色、停止插入/删除行红字覆写 14 语言语法高亮；修复深色模式下左侧概览条被 `embeddedMode` 写死浅色 `QPalette` 造成的白边与切换主题实时重刷；
   - **文件夹对比**：将 `FolderFilterBar` 移至 `folderCommandBar` 右侧恢复 50%/50% 路径中线对齐 `⇄` 脊柱；统一脊柱表头底色与 `内容比对` 图标；
   - **表格对比**：纤细 `12px` 柔和概览条、`ScrollPerItem` 根治表头下首行裁切残影、隐藏左侧冗余滚条并在 `TableGridView::resizeEvent` 补偿右侧滚条宽度彻底根治右列数字切边、28px 行高与左右内边距优化、底部 5 个复制按钮升级 `flatActionBar`；
   - **图片对比**：剥离画布双层框线、顶栏/底栏全量补齐线性图标与分组竖线、像素拾色块放大至 `16×16`；
   - **归档/可执行/媒体/注册表/二进制**：修复归档右侧 300px 死白墙（`header()->setSectionResizeMode(0, Stretch)`）与 `压缩后` 列粘连，约束快滤框高度 `24px`，统一全站 `A`/`B` 徽章与 `IconId::Rules` 展开图标。
4. **L2 全量验收、实窗双主题视觉 QA 与正式封包**：
   - `gate.ps1 -Mode Full -OffscreenTests` 通过（`63/63` CTest、`4/4` QmlLint、`19/19` 自检、`22/22` 棘轮 `0/0`、`401` 文件 `<=1200`、`190/190` 头文件 `<=300`、`7` 大类 `<=2500`）；
   - `RevertCheck` 验证回滚 `textcomparewidgets.cpp` 至 `HEAD` 后 `test_textcomparedialog` 必红（`revertedExitCode=8`）、恢复后复绿（`restoredExitCode=0`）；
   - 空树清洁构建 + 实窗 `63/63` CTest 全绿 + `audit_install.ps1`（`213` 文件、`127,786,899` 字节、`26` 直接依赖、`20` app-local、`references=excluded`）；
   - 动态 `PerMonitorV2`（`Bounds=2560×1440`、`WorkingArea=2560×1368`、`DPI=144` / 150%，实测窗体 `1920×1140` 与 `1462×926`）4 轮浅/深双主题实窗截图独立审计 PASS 与 Beyond Compare 5 双边实窗对照全部过关。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.5.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录（213 个文件）运行 `Compare.exe`（请勿单独复制 `.exe`）。
