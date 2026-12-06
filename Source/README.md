# Compare 源码维护说明

当前源码为 **V5.6 丝滑体验、全链路安全与无缝升级里程碑**，构建号 `20261206_140500`。本版在 V5.5 基础上完成全链路性能与拖拽丝滑化（`apptheme` 令牌/字体/SVG 缓存、`FolderResultModel` 单遍 $O(N)$ 建树、8 表去无界列宽、6px 拖拽分栏与文本水平分栏、`FolderMerge` 后台线程化）、P0 安全与深色可读性收口（`Ctrl+K`/`Ctrl+S`/Binary 快捷键修复、脏编辑三态保存确认、`qt_zh_CN` 全中文化与 5 视图深色背景修复）、2026 现代主页重构与 Beyond Compare 肌肉记忆快捷键、内容下钻预览（文件夹单侧双击、ZIP 条目临时解压比较、文本就地采纳单差异块与窗格内 `Ctrl+F`/`Ctrl+G`）以及 Inno Setup 自动检测卸载旧版无缝覆盖升级。

此前阶段修订记录见[V5.0 主记录](docs/iterations/A4_FOLDER.md)、[客户反馈复测](docs/customer/V4.03_FIELD_TEST.md)和[审查回归](docs/iterations/REVIEW_FIXES.md)。

主程序：`Compare.exe`

本文件只记录源码入口、构建方式和维护约束。产品功能说明以根目录 [README.md](../README.md) 为准，历史版本证据保留在 `Final_Releases/`，不在这里重复展开。

## 开始迭代前

按以下顺序读取：

1. `../AGENTS.md`
2. `../README.md`
3. `../ITERATION_PLAN.md`
4. `../BUILD_FAILURE_LOG.md`
5. 进入 L2 正式发布前再复核上一正式版的 `TASK_CHECKLIST.md` 和 `BUILD_INFO.txt`
6. 如涉及功能对标，核对当前界面的研究记录和 [BEYOND_COMPARE_PARITY.md](BEYOND_COMPARE_PARITY.md)

如果计划、产品行为、Qt/Windows 机制或第三方依赖不清楚，先查官方资料并记录来源，不凭印象实现。

## 源码结构

| 路径 | 职责 |
| --- | --- |
| `compare_app/` | Qt Quick Home、导航入口和资源 |
| `src/` | Qt Widgets 窗口、工作流、比较核心、会话、工作区和报告 |
| `*_tests/` | CTest 自动测试和界面回归 |
| `tools/` | 工具链检查、构建、安装、安装包打包和审计脚本 |
| `installer/` | Inno Setup 6 全中文单文件安装包脚本（`Compare.iss`） |
| `docs/` | 研究记录、迭代主记录、性能和客户测试说明 |
| `assets/` | Compare 自有图标和资源 |
| `BEYOND_COMPARE_PARITY.md` | Beyond Compare 对标矩阵；使用前必须以当前源码和测试复核状态 |

## 技术基线

- Qt 6.8.3、MSVC 19.44 x64、Windows SDK 10.0.26100。
- CMake 4.3.1、Ninja 1.12.1、C++20、Inno Setup 6（仅构建期封包依赖，非运行时依赖）。
- REA/Ghidra 使用用户级 Temurin JDK 21 作为研究旁路；Java 不属于 Compare 的编译、运行或发布依赖，Compare 构建不得依赖 `JAVA_HOME`、`JDK_HOME` 或 Java 命令。
- Binary 使用 64 位偏移和有界流式读取；已稳定的比较结果、报告数据和取消语义默认不变。
- 大文件和客户目标机性能只能按实际数据和目标环境单独验证，不能用小文件或离屏测试替代。

## 构建与测试

从仓库根目录执行，使用 PowerShell 7：

```powershell
Set-Location .\Source
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install
pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release
```

Configure、Build、Test、QML lint、Install 和审计必须分开执行并检查退出码；任一步失败先查 `../BUILD_FAILURE_LOG.md`。开发规范、命名约束及 **L1 日常迭代 / L2 里程碑发布** 两级门禁统一以 [AGENTS.md](../AGENTS.md) 为准，这里不重复展开。

- **L1 日常开发**：复用 `_build` 增量 `Build`，跑受影响 CTest 与页面 100%/150% 实窗，通过后直接 Git 提交。
- **L2 里程碑发布**：清理 `_build`/`_install` 后走完全新构建、全量测试、Install 与审计，定稿文档后执行 `package_release.ps1` 的 `Stage → Publish → FormalAudit`，并在最终正式目录跑一次 clean-PATH 验证后再更新 `LATEST.txt`。

## 当前证据

- 正式发布指针是仓库外发目录中的 `Final_Releases/LATEST.txt`；版本归档内的 `BUILD_INFO.txt`、`TASK_CHECKLIST.md` 是该次交付的验收结论。
- A4 文件夹比较见[迭代记录](docs/iterations/A4_FOLDER.md)和[实跑回执](docs/iterations/A4_FOLDER_RUN.md)。此前 Text 的记录保留在 `docs/iterations/A4_TEXT_PLAN.md` 和 `docs/iterations/A4_RUNBOOK.md`。

## 相关文档

- [产品 README](../README.md)
- [迭代计划](../ITERATION_PLAN.md)
- [架构方向与责任边界](docs/ARCHITECTURE_DIRECTION_20261014.md)
- [GUI 与 Qt 研究记录](docs/GUI_RESEARCH_20261014.md)
- [构建失败日志](../BUILD_FAILURE_LOG.md)
- [Beyond Compare 对标矩阵](BEYOND_COMPARE_PARITY.md)
- [REA/Beyond Compare 逆向研究快照](docs/research/BEYOND_COMPARE_REVERSE_ANALYSIS_20261018.md)
- [2026-10-27 Text 规则与行对齐 REA](docs/research/TEXT_RULES_ALIGN_REA_20261027.md)
- [2026-10-27 文本规则模型与三个对齐类](docs/research/TEXT_RULES_ALIGN_MODEL_20261027.md)
- [第三方声明](THIRD_PARTY_NOTICES.md)
