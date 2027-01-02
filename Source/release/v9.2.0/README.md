# Compare 对比大师 v9.2.0（构建号 `20270102_100500`）

> 里程碑主题：**商业级成熟度跃迁版（全 11 工作流 100% 统一 × 防旁路解耦 × BC5 纯本地最终补完 × 商业级 QA 体系 × 全仓商业英文润色与死代码清扫 · 三路独立对抗复审全 GO · 0 P0 / 0 P1）**

## 核心能力与体验升级

1. **架构模块化隔离与编译提速（Batch 1）**：
   - 将巨石 `Source/CMakeLists.txt` 按模块拆为 12 个子文件并联动 `dev.ps1 -Affected` 精准构建；拆出 `apptheme_tokens.h`、`apptheme_dialogs.h` 与 `shellstatus.h` 砍断公共头扇出；
   - 切断 `bfc_ui_kit -> bfc_application` 反向依赖，将 `bfc_ui_viewers` 拆为 4 个独立微库（`archive`/`executable`/`media`/`registry`），核心层拆出 `bfc_algo_archive` / `bfc_algo_table` / `bfc_table_adapters`。
2. **全 11 工作流零差异统一与防旁路门禁（Batch 2）**：
   - 全 11 类工作流 100% 统一 `CompareShellHeader` 路径栏、顶栏取消按钮、右下角 `14px` 自适应 `ShellStatus`、布局宽度/分割条持久化、`Ctrl+F`/`Esc` 焦点闭环、右键菜单、`EmptyStateOverlay`、`SessionRulesDialog`（补齐 PE 与媒体规则弹窗）与非阻塞 `ToastWidget`；
   - `audit_perf_hotpaths.py` 扩展至 23 条永久机审规则，新增 `test_workflow_maturity_contracts` 自动覆盖全部已注册工作流。
3. **BC5 纯本地专业体验最终补完（Batch 3）**：
   - **首页多级文件夹会话树与规则继承**：嵌套分组、拖拽整理、子会话继承父级过滤与比较规则，100% 兼容历史扁平会话；
   - **文件夹批量操作进度抽屉**：总进度 + 当前文件双进度条、实时吞吐速率、预估剩余时间（ETA）及可交互失败/跳过文件列表一键重试；
   - **文本可视化手工对齐（`F6`）与行书签**：跨栏显式锚定强制对齐、沟槽点击与 `Ctrl+F2`/`F2`/`Shift+F2`/编号书签快捷跳转；
   - **表格列显隐/拖拽重排与数值浮点容差**：双栏同步拖拽重排、一键仅显示差异列，以及全局与单列绝对/相对浮点容差。
4. **商业级 QA 体系、英文润色与全仓精简（Batch 4–6）**：
   - 全仓清零固定 `QTest::qWait`/`sleep`、冻结 `v8.x`/`v9.0`/`v9.1` 历史配置迁移夹具、50 轮全 11 工作流资源零泄漏压测、Inno Setup 静默安装/升级/卸载沙盒 E2E 与 `.pdb` 符号归档；
   - 全仓 `5,682` 条英文文案母语润色（零漏译、零助记符异常、零 CJK 泄漏）、4 卷 22 主题双语离线帮助全量同步；三路独立对抗复审全 **GO（0 P0 / 0 P1）**。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v9.2.0_Setup_x64.exe`（简体中文 / English 双语 3 步极简安装向导，默认当前用户安装免 UAC，支持可选加入用户 `PATH`、`App Paths` 与资源管理器右键菜单）。
- **绿色便携运行（零写注册表）**：复制整个 `Compare/` 目录（内置 `portable.flag`）运行 `Compare.exe` 或 `Compare.com`（请勿单独复制 `.exe`）。
