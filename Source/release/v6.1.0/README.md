# Compare 对比大师 v6.1.0（构建号 `20261209_124000`）

> 里程碑主题：**二维模块化架构与测试沙箱底座落地、全量 P1 缺陷清零、含 `v6.0.1` 缩放热修与 Beyond Compare 5 核心高频能力全面对标**

## 核心更新

1. **`v6.0.1` 全局缩放热修（已合入本版统一发布）**：
   - 移除全局 `QWidget` QSS 字号锁死，交回 `QApplication::setFont()` 管理；全 11 类工作流全面接入 `Ctrl+滚轮` 及 `Ctrl+`/`Ctrl-`/`Ctrl+0` 联动等宽缩放，设置页字号即时生效。
2. **二维矩阵模块化架构与五大统一底座（`v6.1.0-1`）**：
   - 物理拆分为 5 层无 UI 核心库（A5 守卫）+ 8 个物理隔离 UI 模块库（`bfc_ui_kit`、`bfc_ui_binary`、`bfc_ui_text`、`bfc_ui_folder`、`bfc_ui_table`、`bfc_ui_image`、`bfc_ui_viewers`、`bfc_shell`，A6 横向守卫）。
   - 统一落地 `AsyncTaskHost`、`AtomicDocumentWriter`、`IWorkflowPage`、`PreferencesBus`；切主题调色盘彻底隔离、多窗口偏好实时广播、**13/13 项自定义快捷键全部接通真实触发**。
   - 建立 `bfc_ui_test_support` 真实环境沙箱底座（自动隔离 `QSettings` 临时 INI + 加载生产 QSS 与应用字体 + 11 页面通用契约断言），修复 GitHub Actions CI 与验证脚本路径兼容性。
3. **二进制 / Hex 独立工作页与 BC5 专业升级（`v6.1.0-2`）**：
   - 彻底废除共享 `binaryPage_`，每标签页独立实例与独立比对/搜索线程，消除多标签并发串台与关闭漏检后台未保存字节修改。
   - 新增**增删字节虚拟空隙对齐渲染**、**对侧未保存内存修改实时联动比对**（取消绘制期每帧磁盘打开）、**选区/差异块左↔右一键复制合并（支持 `Ctrl+Z` 撤销）**与内联查找替换栏 `HexSearchBar`、独立数值解码栏 `HexInspectorBar`，持久化 Hex 字号/列宽/ASCII 偏好。
4. **目录对比 / 同步 / 合并与表格写回安全升级（`v6.1.0-3`）**：
   - **Table Compare**：CSV 单元格写回全面接入 `AtomicDocumentWriter`，按原编码（UTF-8/GBK/GB18030/UTF-16）与映射后物理列无损写回完整原始字段，根治 96 字截断、错列与中文编码乱码。
   - **Folder / Sync / Merge**：新增独立 `FolderFilterBar`（支持 `node_modules`/`.git` 目录段匹配与扫描期剪枝、内置预设与历史记忆）；修复空目录跳过、自定义时间容差与同步下拉回调安全；快照与文件夹合并全部迁移至后台可取消 `AsyncTaskHost`；双击归档/快照条目自动解压只读临时文件直开比对；通过 `bfc_shell` 协议打通 **Folder Merge ↔ Text Merge 完整闭环**（双击冲突行自动开始三方合并，按 `Ctrl+S` 保存后自动回传“已手动合并”状态）。
5. **文本对比与三方合并对标 BC5 升级（`v6.1.0-4`）**：
   - 在 `bfc_algorithms` 建立统一跨行状态机词法器 `textlexer`（覆盖 14 种语言，含 YAML/Shell/PowerShell/CMake 及跨行块注释），统一驱动语法高亮与语言感知“忽略注释”，不干扰代码块折叠状态。
   - 抽离独立内联 `TextFindBar`（支持双侧/左/右/当前范围、整词、正则、匹配计数与真实源文件行号），修复右侧失焦；新增**同行多处字符差异跳转**与 **JSON/XML/INI 结构化状态徽章及一键规范化导出**。
   - **Text Merge** 以动态 `QTextCursor` 区间替代静态字节偏移（自由手改不破坏剩余冲突导航），采用冲突与选区采纳走原子局部编辑并完整保留 `Ctrl+Z` 撤销栈，三源窗格补齐行号并随冲突联动滚动，绑定输出路径一键 `Ctrl+S` 保存。
6. **宿主端到端测试拆分与 L2 全量验证（`v6.1.0-5`）**：
   - 拆分 6366 行 `test_comparewindow.cpp` 为模块化专题文件，新增独立 `test_shell_e2e` 套件覆盖 `FolderMerge ↔ TextMerge` 全链路、后台多标签未保存关闭拦截、13/13 自定义快捷键真实触发与多窗口广播及 11 类页面契约。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v6.1.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，支持资源管理器右键双选直比与两步法，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
