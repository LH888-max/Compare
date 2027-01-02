# Compare 源码维护说明

> **单一真源索引**：当前版本号见 [VERSION.txt](VERSION.txt)，产品说明见根目录 [README.md](../README.md)，工程红线见 [AGENTS.md](../AGENTS.md)，工具链/脚本/构建与发版流水线见 [TOOLS_GUIDE.md](tools/TOOLS_GUIDE.md)，模块与测试速查见 [CODE_MAP.md](docs/CODE_MAP.md)，迭代路线见 [ITERATION_PLAN.md](../ITERATION_PLAN.md)（本文件不重复抄写版本号与命令副本，防多处修改漂移）。

## 源码目录职责

| 路径 | 职责 |
| --- | --- |
| `compare_app/` | 应用主入口与图标资源（纯 Qt Widgets，零 QtQuick/QML 运行时） |
| `src/` | 6 层无 UI 核心库（`core`/`binary`/`text`/`folder`/`table`/`archive`/`media`/`platform`/`cli`；A5 守卫单向隔离） |
| `src/third_party/` | 纯源码静态编入的许可安全开源库（零预编译二进制，完整清单与声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)） |
| `ui/` | 11 个物理隔离 UI 静态库（A6 守卫：`kit` / `binary` / `text` / `folder` / `table` / `image` / `archive` / `executable` / `media` / `registry` / `shell`；11 类内嵌工作流页均继承 `QWidget`） |
| `cmake/` | `legacy_guards.cmake`（26 条棘轮/下限机械守卫）、`guard_selftest/` 与 `inventory/` 账单 |
| `test_support/` & `tests/` | `bfc_ui_test_support` 沙箱底座与分层 CTest（`t1_core` / `t2_ui` / `t3_shell`） |
| `performance_benchmark/` | 4 GB / 5 万文件本机性能基线工具（实测数据见 [PERFORMANCE_BASELINE.md](docs/PERFORMANCE_BASELINE.md)） |
| `tools/` | 全部 PowerShell 7 开发、门禁、真实样本、DPI 实窗、构建与封包脚本（详表见 [TOOLS_GUIDE.md](tools/TOOLS_GUIDE.md)） |
| `installer/` & `shell_ext/` | Inno Setup 6 中英双语安装包脚本与 Win10/11 原生 `IExplorerCommand` 右键扩展 |
| `assets/`、`licenses/`、`docs/`、`help/`、`translations/`、`packaging/`、`release/` | 自有图标、三方许可声明、架构文档、4 卷双语离线帮助、Qt 翻译目录、包管理器清单与历代发版归档 |
