# Compare V5.6 · Windows x64

构建号 `20261206_140500`。

## 获取与安装

- **推荐方式（全简体中文单文件安装包，支持旧版自动无缝覆盖升级）**：直接分发并双击运行 **`Compare_V5.6_Setup_x64.exe`**。安装包内置完整简体中文向导语言文件（`ChineseSimplified.isl`，默认 `Microsoft YaHei UI`），安装前自动检测正在运行的 Compare 并静默卸载旧版、清理残留 DLL/QML/翻译文件后再写入新版；默认按当前用户安装（无需管理员权限，不弹 UAC，也可在安装向导中切换为“为所有用户安装”），支持一键勾选桌面快捷方式、Windows 资源管理器右键比较菜单以及 `.bfcsession` 会话文件与 `.bfcworkspace` 工作区文件双击关联，并在卸载时自动清理全部快捷方式与注册表项。安装包校验见 [INSTALLER_SHA256.txt](INSTALLER_SHA256.txt)。
- **绿色便携方式**：也可复制整个 **`Compare/`** 运行目录到目标电脑后直接双击 `Compare.exe` 运行（已移除内部研发 `docs/`，精简为 210 个文件）。

## 本版更新亮点（丝滑体验、全链路安全与无缝升级里程碑）

1. **性能与拖拽丝滑化（V5.6-1）**：
   - `apptheme` 引入内存令牌/字体/SVG 缓存与 `QPixmapCache`，彻底消除高频重绘时的系统注册表查询与字体枚举开销；
   - `FolderResultModel` 重构为单遍 $O(N)$ 哈希分桶建树，移除树折叠/展开与 `data()` 中的冗余 `QFileInfo` 调用，解决文件夹展开关闭卡顿；
   - 8 类结果表格全部移除无界 `ResizeToContents`，`RowDifferenceOverview` 缓存差异行位置，`HexViewWidget` 复用持久只读句柄并提升绘制循环变量，`ImageCompareDialog` 缩放事件防抖并跳过无操作镜像深拷贝；
   - 全局 `QSplitter` 拖拽热区加宽至 6px 并提供清晰悬浮反馈，文本比较页双栏支持水平分栏拖拽；
   - `FolderMergeDialog` 分析扫描与合并执行全面迁移至后台线程，提供实时进度条与取消按钮，不再阻塞界面。
2. **P0 安全、快捷键修复、全中文化与深色可读性（V5.6-2）**：
   - 修复 `Ctrl+K` 快捷键冲突并打通一体化标题栏搜索入口；`Ctrl+S` 优先保存当前活动文本/合并/十六进制脏文件编辑；收窄 Binary 编辑快捷键作用域防止误拦截；
   - 修复文件夹合并取消浏览清空路径的缺陷；关闭存在未保存文件修改的标签页或窗口时提供“保存并关闭 / 放弃并关闭 / 取消”三态确认；单文件拖入 Binary 前增加未保存修改保护；
   - 启动时自动加载 `qt_zh_CN` / `qtbase_zh_CN` 翻译使全部 Qt 原生弹窗与标准按钮完全简体中文化，清零界面残余英文；
   - 修复文本编辑、注册表、归档、可执行文件与媒体比较 5 个视图在深色主题下的硬编码浅色背景，补齐帮助、二进制报告与文本编辑弹窗的 Win11 原生深色边框。
3. **2026 主页重构与 Beyond Compare 肌肉记忆（V5.6-3）**：
   - 重构 `ModernNavigation.qml` 现代主页：移除冗余第 3 层顶栏，左侧栏专注搜索与自动/已保存会话，右侧工作区 960px 居中平衡呈现柔化虚线 Hero 拖放区、4 张高频主卡片与补齐第 11 项工作流（文件夹合并）的紧凑启动网格，提升深色主按钮对比度；
   - 优化 `CmdPalette` 透明圆角渲染与列表 28px 舒适行高；
   - 全工作流补齐 `Ctrl+W`（关标签）、`Ctrl+Tab` / `Ctrl+Shift+Tab`（切标签）、`Ctrl+R`（重比）、`Ctrl+L`（聚焦路径栏）与 11 页路径回车即重比；
   - 为 `HexViewWidget` 与 `PairedResultView` 增加 `Ctrl+C` 复制与右键上下文菜单；无未保存编辑时拖放新路径实现无缝替换并自动重比；切离 Binary 标签页完整保留已加载视图现场。
4. **内容下钻预览与安装包无缝升级（V5.6-4）**：
   - 文件夹比较双击单侧独有（`LeftOnly`/`RightOnly`）文件可直接按文本、图像或二进制打开预览；
   - ZIP/ZIP64 归档比较双击压缩包内条目自动临时解压（单文件 64 MiB 边界、退出自动清理）并按文件类型路由至对应比较视图；
   - 文本比较点击贝塞尔 `DiffRibbon` 悬停复制胶囊改为就地原子采纳单差异块（支持 `Ctrl+Z` 撤销与 `Ctrl+S` 保存），并新增窗格内增量查找栏（`Ctrl+F` / `F3` / `Shift+F3` / `Esc`）与跳转行号（`Ctrl+G`）；
   - 新增 Win32 应用互斥锁 `CompareAppMutex_7E8E6F2B`，安装包升级时自动提示关闭运行实例、静默卸载旧版、通过 `[InstallDelete]` 清理陈旧二进制/QML 文件，并同步注册 `.bfcworkspace` 双击关联。

## 验收与构建文档

- [本机验收清单](TASK_CHECKLIST.md)
- [构建号与文件指纹](BUILD_INFO.txt)
- [安装包 SHA-256 校验](INSTALLER_SHA256.txt)

`RUNTIME_MANIFEST.txt` 和 `SOURCE_MANIFEST.txt` 分别列出运行树和源码树的文件路径、长度与 SHA-256。
