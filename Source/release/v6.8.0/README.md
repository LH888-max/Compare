# Compare 对比大师 v6.8.0（构建号 `20261220_164500`）

> 里程碑主题：**Windows 系统深度融入与自动化（原生 `IExplorerCommand` 外壳扩展 + `@script.txt` 自动化脚本引擎 + 原子可写 ZIP 归档）**

## 核心更新

1. **Windows 10/11 原生现代右键扩展（`CompareShellExt.dll`，`v6.8.0-1`）**：
   - 零 Qt 依赖纯原生 Win32/COM DLL，直接实现 `IExplorerCommand` / `IEnumExplorerCommand` / `IObjectWithSite`。
   - 动态显示 `与“<已选文件名>”比较`、2 项直比（根除 3 秒注册表配对竞态）、3 项三方合并（标准 `left right base`）、文件夹背景右键与“清除已选左侧”。
   - 默认方案 A（`ClassicCom`，纯 COM + 注册表，零证书）；可选方案 B（`shell_ext/AppxManifest.xml` Sparse MSIX，支持 Win11 顶层右键菜单）。
2. **`@script.txt` 批处理自动化脚本引擎 & 全能 CLI（`v6.8.0-2`）**：
   - 支持 `Compare.exe @script.txt` / `--script`、位置变量 `%1..%9` / `set` / `${var}` / `--var`、条件分支 `if-diff` / `if-equal`、`filter`、`load`、`sync`、`folder-merge` 与 `folder-report`。
   - 新增 `--folder-sync`（复用持久化双向状态库与重命名识别）、`--folder-merge`（含 `ConflictExit = 4` 细粒度退出码）及 **JSON / XML / JUnit XML / SARIF 2.1.0** 机器可读报告。
3. **原子可写 ZIP 归档与细节收口（`v6.8.0-3`）**：
   - 新增原子可写 ZIP 引擎 `archivewriter.{h,cpp}`：未改动条目零重压缩流式透传、防 ZipSlip 路径穿越、安全拒绝加密压缩包（原文件 SHA-256 零变化）、兼容 GBK 旧包。
   - 修复 Windows 下 UTF-8 中文名 ZIP 条目提取缺陷；归档比较页右键新增跨包复制、删除条目/目录与添加本地文件；收紧 Binary 进度条宽度以缓解 150% DPI 状态栏截断。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v6.8.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，自动注册原生 `IExplorerCommand` 右键扩展并清理旧版静态菜单，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
