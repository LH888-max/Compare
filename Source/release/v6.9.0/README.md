# Compare 对比大师 v6.9.0（构建号 `20261220_211000`）

> 里程碑主题：**补齐 Beyond Compare 5 最后 10% 高频护城河 + 开发者生态闭环**

## 核心更新

1. **文件夹对齐覆盖 & 批量 Touch（`v6.9.0-1`）**：
   - 支持正则表达式（`$1`/`$2` 捕获组）与通配符文件名/路径对齐覆盖规则，支持会话持久化与可视化规则弹窗。
   - 支持多选文件批量对齐对侧修改时间、设为当前/指定时间与切换只读属性。
2. **外部文件转换器 & 26 语言词法 & 正则捕获组替换（`v6.9.0-1`）**：
   - 按通配符掩码调用外部命令行程序预处理任意专有格式为纯文本对比（16 MiB 输出保护、超时与取消安全、后台异步测试）。
   - 内置跨行词法语言库扩充至 **26 种**（补齐 Rust / Go / Kotlin / Swift / YAML / TOML / SQL / PowerShell / CMake / Lua / Dockerfile / Shell 等），文本与合并查找替换统一支持 `$0..$9` / `\1..\9` / `$$` 正则捕获组。
3. **开发者生态一键集成、`@script.txt` 2.0 与便携配置包（`v6.9.0-2`）**：
   - 设置页新增“集成与配置迁移”：支持一键配置/移除 Git `difftool` / `mergetool`（支持 GUI `--merge left right base output` 4 参）与 VS Code / SVN / TortoiseGit 模板复制。
   - `@script.txt` 2.0 补齐 `text-report` / `table-report` / `hex-report` / `picture-report`（含 `diff-image:`/`tolerance:`）、`criteria` 细粒度规则与 `--dry-run` 预演；GUI 支持一键导出当前会话为 `@script.txt` 脚本。
   - 新增 `.bfcconfig` 便携配置包原子导出/导入（外观、浅/深差异调色盘、13 项快捷键、格式掩码、外部转换器与会话模板）。
4. **表格固定宽度切分、剪贴板直比与 50 万行 CSV 流式提速（`v6.9.0-3`）**：
   - 新增固定宽度（Fixed-Width）列切分与双侧统一空白列自动探测，支持剪贴板直接粘贴 TSV/CSV/Excel 选区进入左右对比。
   - 重构 CSV/TSV 流式读取器（4 MiB 缓冲 + 64 KiB 分块快路径扫描），50 万行 × 10 列（194.34 MiB）CSV 比对仅需 `4.68 s`（`106,837 rows/s`）。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v6.9.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
