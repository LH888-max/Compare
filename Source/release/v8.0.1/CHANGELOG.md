# Compare 对比大师 v8.0.1 更新日志

构建号：`20261228_224800` · 发布日期：2026-12-28

## 安全防线、开源合规与二进制加固（Batch 1）
- 根治外部转换器 OS 命令注入风险（改用 `COMPARE_INPUT_FILE` / `COMPARE_OUTPUT_FILE` 环境变量并主动拒绝 `%s` / `%COMPARE_INPUT_FILE%` 拼接模板）；`.bfcconfig` 导入的外部转换器默认禁用并弹窗警示逐条审核。
- 补齐全局 `QToolTip` 不可信内容 HTML 转义、XLSX/ODS/DOCX 64 KiB 流式解压字节上限防伪造头 ZIP 炸弹与 Git 配置 POSIX/INI 安全转义。
- 随包分发根目录 GPLv3 `LICENSE`，MSVC 启用 `/guard:cf`、`/CETCOMPAT`、`/Brepro`、`/ffile-prefix-map`（零本机路径泄露），升级 `audit_install.ps1` 成品总安检并统一 `COMPARE_CONFIG_FILE` 测试隔离。

## 全局丝滑手感、控件 Bug 根治与 Windows 外围生命周期（Batch 2）
- 根治全软件 `QComboBox` 下拉菜单截断与误现滚动箭头、`SegmentedGroup` 双焦点框及文件夹/合并/注册表窄列宽省略。
- 全仓大列表/树/表统一 `ScrollPerPixel` + 固定/等高行 + `smoothscroll` 联动并清除 `ResizeToContents` / 无上限 `expandAll()`；根治主题切换重入卡顿（同明暗 `0 ms / 0 setStyleSheet`，跨明暗仅 1 遍重刷并消除重复 `rehighlight()`）。
- 补齐 Win11 `AppxManifest` PNG Logo、`Compare.iss` 卸载失败中止与 `restartreplace`、`git difftool --new-window`、忙碌标签不丢 IPC/拖入、唤醒保留最大化态、PowerShell 5.1 UTF-8 防乱码、只读便携目录提示与崩溃恢复引导。

## BC5 工具栏/规则对标、全软件说人话与 i18n 架构护栏（Batch 3）
- 精简高频工具栏，9 个 `SessionRulesDialog` 彻底移除底层引擎参数（后台自动最优适配），文本重要度与替换升级为 BC5 同款可视化表格并支持运行态同步禁用与取消还原。
- 通扫全软件界面/报错/右键脚本说人话；拆除 3 处中文文案判逻辑/持久化地雷并建立 `i18n` 薄转发与共享语言键地基。

## 仿 BC5 离线 `F1` 帮助中心、永久守卫与对抗审查（Batch 4）
- 交付仿 BC5 非模态独立离线 `F1` 帮助中心（8 章节、实时搜索、按工作流上下文直达、浅/深自适应与完整开源许可声明）。
- 新增 5 条热路径机审规则（19/19 零违规）与 `test_v801_ux_security` 永久回归套件；前置独立对抗审查复审 **GO（0 P0 / 0 P1）**。
