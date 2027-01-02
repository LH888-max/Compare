# Compare 对比大师 v9.2.0 更新日志

构建号：`20270102_100500` · 发布日期：2027-01-02

## 架构手术式解耦、编译隔离与热点拆解（Batch 1）
- 将 `Source/CMakeLists.txt`（1,911 行巨石）按模块拆分为根文件 + 11 个子 `CMakeLists.txt`，并升级 `dev.ps1 -Affected` 精准映射受影响目标。
- 拆分高频扇出公共头：`apptheme.h` 拆出 `apptheme_tokens.h` / `apptheme_dialogs.h`，`workflowux.h` 拆出 `shellstatus.h`；切断 `bfc_ui_kit -> bfc_application` 反向依赖。
- 将 `bfc_ui_viewers` 拆为 4 个独立微库（`archive` / `executable` / `media` / `registry`），核心层拆出重三方依赖模块 `bfc_algo_archive`、`bfc_algo_table` 与 `bfc_table_adapters`；提前拆解 6 个临红线热点文件。

## 全 11 工作流 100% 体验统一与防旁路门禁（Batch 2）
- 一次性清零 11 项跨工作流 UI/交互不一致：全 11 页统一右下角 `14px` `ShellStatus`（内置 `setRange(0, 0)` 不定态自动显隐）、顶栏取消按钮、`CompareShellHeader` 路径栏、`persistHeaderWidths()` / `persistSplitter()`、`installStandardShortcuts()` / `installLinkedFontZoom()`、`SegmentedGroup`、`Ctrl+F`/`Esc` 焦点闭环、主视图右键菜单、`EmptyStateOverlay`、`ToastWidget`，并为 PE / 媒体补齐 `SessionRulesDialog`（彻底清除 `TextMergePage` 旧式 `rulesWidget_` 坏先例）。
- `audit_perf_hotpaths.py` 新增 3 条防旁路规则（23/23 规则 0 违规 + 23/23 `--self-test` 全绿），新增基于 `workflowfactory` 的全工作流运行时契约矩阵 `test_workflow_maturity_contracts`。

## BC5 纯本地专业短板最终补完（Batch 3）
- **首页多级文件夹会话树与规则继承**：支持会话分组目录嵌套、拖拽整理与子会话继承父目录过滤/比较规则（100% 向后兼容旧版扁平会话文件）。
- **文件夹批量操作进度抽屉（`FolderBatchProgressDrawer`）**：升级为总进度 + 当前文件双进度条、实时吞吐速率、预估剩余时间（ETA）及可交互「已跳过/失败文件列表一键重试」。
- **文本可视化手工对齐（`F6`）与行书签**：支持左/右显式锚定行强制对齐（覆盖自动对齐）以及 `Ctrl+F2` / `F2` / `Shift+F2` / 编号书签增删与快捷跳转。
- **表格列显隐/拖拽重排与数值浮点容差**：支持表头拖拽同步重排、仅显示差异列/恢复默认列布局，以及全局与单列绝对/相对浮点容差。

## 商业级 QA 体系、英文润色、死代码清扫与双路对抗复审（Batch 4–6）
- 补强 5 个薄弱 `t2_ui` 套件并全仓清零 `62` 处固定 `QTest::qWait`/`sleep`；冻结 `v8.x`/`v9.0.0`/`v9.1.0` 真实配置迁移夹具（`test_config_migration`）；新增 50 轮全 11 工作流资源泄漏压测（Soak Test）；交付 Inno Setup 沙盒静默安装/升级/卸载 E2E（`test_installer_e2e.ps1`）、`.pdb` 符号归档（`archive_symbols.ps1`）、崩溃恢复引导与 Authenticode 签名钩子（`sign_artifacts.ps1`）。
- 完成全仓 `5,682` 条英文文案商业级母语润色与 `sync_i18n.py --check` 零漏译验收；同步更新 4 卷 22 主题双语离线帮助文档（9 → 11 规则弹窗全覆盖）、`CODE_MAP.md` 与 `TOOLS_GUIDE.md`。
- 三路独立对抗复审与全仓死代码/文档审查清零全部 8 项 P1、7 项 P2 及过时脚本/重复配置/死 QSS/0 调用接口（commit `79a994b`），复审全部签收 **GO（0 P0 / 0 P1）**。
