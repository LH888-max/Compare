# Compare 对比大师 v8.0.1（构建号 `20261228_224800`）

> 里程碑主题：**全局质量清零、全工作流对标 Beyond Compare 5（BC5）与丝滑体验封顶版（Batch 1–4 全量交付 + 独立对抗审查复审 GO · 0 P0 / 0 P1）**

## 核心能力与体验升级

1. **安全防线、开源合规与成品二进制加固（Batch 1）**：
   - 根治外部转换器 OS 命令注入（改用环境变量 `COMPARE_INPUT_FILE` / `COMPARE_OUTPUT_FILE` 传参并拦截危险 `%s` / `%COMPARE_INPUT_FILE%` 拼接模板）；`.bfcconfig` 导入的外部转换器默认强制禁用并弹窗警示审核；全局 `QToolTip` 不可信内容 HTML 转义；XLSX/ODS/DOCX 升级真流式解压字节上限拦截伪造头 ZIP 炸弹；Git 配置路径全量转义 POSIX 元字符与 `.gitconfig` 引号；
   - 安装包、便携运行目录与源码包全部随包分发根目录 GPLv3 `LICENSE`；MSVC 启用 `/guard:cf`、`/CETCOMPAT`、`/Brepro`、`/PDBALTPATH:%_PDB%`、`/ffile-prefix-map`（零本机路径泄露）；`audit_install.ps1` 升级为成品总安检，测试隔离统一收口 `COMPARE_CONFIG_FILE`。
2. **全局丝滑手感、通用控件 Bug 根治与 Windows 外围生命周期闭环（Batch 2）**：
   - 根治全软件 `QComboBox` 下拉菜单拦腰截断与误现滚动箭头，消除全部 `SegmentedGroup` 鼠标点击双焦点框，放宽文件夹/合并/注册表窄列宽杜绝实机省略；
   - 全仓大视图统一 `QHeaderView::Fixed` / `uniformRowHeights(true)` + `ScrollPerPixel` + `smoothscroll::linkPair()`，清除 `ResizeToContents` 与无上限 `expandAll()`；根治「系统 / 浅色 / 深色」主题切换卡顿与重入（同明暗 `setStyleSheet == 0` 耗时 `0 ms`，跨明暗仅 1 遍更新并消除同步多遍 `rehighlight()` 风暴）；
   - 补齐 Win11 `AppxManifest.xml` 合规 PNG Logo、`Compare.iss` 升级卸载失败中止与 `restartreplace`、`git difftool --new-window`、忙碌标签不吞 IPC/拖入、唤醒保留最大化态、PowerShell 5.1 UTF-8 编码防乱码、只读便携目录提示与崩溃恢复引导。
3. **全工作流工具栏与会话规则 100% 对标 BC5 + 全软件人话通扫 + i18n 地基（Batch 3）**：
   - 精简拥挤工具栏为 BC5 高频核心栏，全部 9 个 `SessionRulesDialog` 彻底移除底层引擎参数（后台自动最优适配），文本重要度与替换升级为 BC5 同款可视化表格；
   - 全软件界面、报错、脚本与右键扩展 100% 说人话清零内部黑话；拆除 3 处中文文案判逻辑/存配置隐患并建立统一 `i18n` 翻译转发与共享语言键地基（默认 `zh_CN`）。
4. **仿 BC5 离线 `F1` 帮助中心与永久防漏守卫（Batch 4）**：
   - 升级 `F1` 离线帮助为单实例非模态独立窗口（8 章节目录、实时搜索高亮、按当前工作流上下文直达、浅/深主题联动与完整开源许可声明）；
   - `audit_perf_hotpaths.py` 扩展至 19/19 永久机审规则，`test_v801_ux_security` 与 `test_perf_budgets` 锁死下拉框、分段组、列宽、切主题、安全对抗与双进程 IPC。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v8.0.1_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC，支持首装可选勾选资源管理器右键菜单）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
