# Compare 源码维护说明

当前源码基线为 **v7.10.0**（`20261226_120500`）。本文件记录源码结构、技术基线与标准构建验证命令；产品说明见根目录 [README.md](../README.md)，工程规则与门禁见 [AGENTS.md](../AGENTS.md)，迭代路线见 [ITERATION_PLAN.md](../ITERATION_PLAN.md)，开源贡献指南见 [CONTRIBUTING.md](../CONTRIBUTING.md)。

## 源码结构

| 路径 | 职责 |
| --- | --- |
| `compare_app/` | 应用主入口与图标资源（纯 Qt Widgets，零 QtQuick/QML 运行时） |
| `src/` | 6 层无 UI 核心库（9 业务子目录：`core`/`binary`/`text`/`folder`/`table`/`archive`/`media`/`platform`/`cli`；A5 守卫：`bfc_domain` → `bfc_io` → `bfc_algo_{core,media,platform}` → `bfc_execution` → `bfc_infrastructure` → `bfc_application`） |
| `src/third_party/` | 纯源码静态编入的许可安全开源库（`xxHash`/`libxdiff`/`SQLite3`/`toml++`/`ryml`/`yyjson`/`lexbor`/`TagLib`/`libarchive`/`libxls` 等 12 库，零预编译二进制） |
| `ui/` | 8 个物理隔离 UI 模块静态库（A6 守卫：`kit` / `binary` / `text` / `folder` / `table` / `image` / `viewers` / `shell`；11 类内嵌工作流页均继承 `QWidget`） |
| `cmake/legacy_guards.cmake` | 编译/配置期架构与 26 条棘轮/下限机械守卫（A5 递归与 Qt 白名单、核心层头文件单向可见性、A6 `PRIVATE` 隔离、23/23 夹具自检、全库生产文件 `<=1200` 行、头文件 `<=300` 行零豁免、13 类 `<=2500` 硬锁、`UI_Inline_SetStyleSheet`/`UI_Raw_BDiagPattern` 全 `0/0` 与测试断言下限锁） |
| `test_support/` | 统一 UI 测试沙箱底座 `bfc_ui_test_support`（临时 INI 隔离 + 生产 QSS/字体挂载 + `verifyWorkflowPageContract`） |
| `tests/{t1_core,t2_ui,t3_shell}/` | 分层 CTest 单元测试（T1/T2/T3）与 100%/150% 实窗 UI 回归 |
| `performance_benchmark/` | 4 GB / 5 万文件本机性能基线工具 |
| `tools/` | 工具链检查、构建、安装、安装包打包与审计脚本（全部基于 `pwsh 7`） |
| `installer/` | Inno Setup 6 全简体中文单文件安装包脚本（`Compare.iss`） |
| `assets/` & `licenses/` | 自有矢量/位图图标与第三方开源许可声明 |
| `docs/PERFORMANCE_BASELINE.md` | 本机 4 GB / 5 万文件实测基线 |

## 技术基线

- **工具链**：Qt 6.8.3、MSVC 19.44 x64、Windows SDK 10.0.26100、CMake 4.3.1、Ninja 1.12.1、C++20、PowerShell 7.6.4、Inno Setup 6.7.3（仅封包期依赖）。
- **核心边界**：Binary 使用 64 位偏移与有界流式读取；所有文件操作（复制/移动/删除/保存）以数据安全与原子落盘为第一底线；全界面面向用户提示均为简体中文。

## 构建与测试（PowerShell 7）

从 `Source/` 目录分步执行并检查每步退出码：

```powershell
Set-Location .\Source
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install
pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release
pwsh -NoProfile -File .\tools\check_refactor_ledger.ps1 -Mode All
pwsh -NoProfile -File .\tools\test_real_samples.ps1 -Full -CleanPath
pwsh -NoProfile -File .\tools\test_dpi_real_samples.ps1 -Quick
```

- **L1 日常开发**：复用 `_build` 增量 `Build`，跑受影响/全量 CTest 与受影响页面 100%/150% 实窗，通过后直接 Git 提交。
- **L2 里程碑发布**：清理 `_build`/`_install` 后走完清洁构建、全量测试、Install 与审计，定稿文档后执行 `package_release.ps1`（`Stage → Publish → FormalAudit`），并在最终正式目录跑 clean-PATH CLI/GUI 实窗验证后更新 `LATEST.txt`。
