# Compare 源码维护说明

当前源码为 **V5.0 文件夹比较**，构建号 `20261129_224114`。传入两个目录自动比较，扫描、取消与结果交付属于发起任务的页签。目录投放保护和小窗布局的试用步骤见[文件夹比较验证](docs/customer/V5.00_FOLDER_FIELD_TEST.md)。

本版包含此前的文件夹拖放、二进制结束状态及十项审查修复。修订范围分别见[客户反馈复测](docs/customer/V4.03_FIELD_TEST.md)和[审查回归](docs/iterations/REVIEW_FIXES.md)。[V5.0 主记录](docs/iterations/A4_FOLDER.md) · [操作卡](docs/iterations/A4_FOLDER_RUN.md)

主程序：`Compare.exe`

本文件只记录源码入口、构建方式和维护约束。产品功能说明以根目录 [README.md](../README.md) 为准，历史版本证据保留在 `Final_Releases/`，不在这里重复展开。

## 开始迭代前

按以下顺序读取：

1. `../AGENTS.md`
2. `../README.md`
3. `../ITERATION_PLAN.md`
4. `../BUILD_FAILURE_LOG.md`
5. 上一正式版的 `TASK_CHECKLIST.md` 和 `BUILD_INFO.txt`
6. 当前迭代的 `docs/iterations/` 主记录
7. 当前界面的研究记录和 [BEYOND_COMPARE_PARITY.md](BEYOND_COMPARE_PARITY.md)

如果计划、产品行为、Qt/Windows 机制或第三方依赖不清楚，先查官方资料并记录来源，不凭印象实现。

## 源码结构

| 路径 | 职责 |
| --- | --- |
| `compare_app/` | Qt Quick Home、导航入口和资源 |
| `src/` | Qt Widgets 窗口、工作流、比较核心、会话、工作区和报告 |
| `*_tests/` | CTest 自动测试和界面回归 |
| `tools/` | 工具链检查、构建、安装和审计脚本 |
| `docs/` | 研究记录、迭代主记录、性能和客户测试说明 |
| `assets/` | Compare 自有图标和资源 |
| `BEYOND_COMPARE_PARITY.md` | Beyond Compare 对标矩阵；使用前必须以当前源码和测试复核状态 |

## 技术基线

- Qt 6.8.3、MSVC 19.44 x64、Windows SDK 10.0.26100。
- CMake 4.3.1、Ninja 1.12.1、C++20。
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

Configure、Build、Test、QML lint、Install 和审计必须分开执行并分别检查退出码。Configure 前应清理 `_build` 和 `_install`；任一步失败后先检查 `../BUILD_FAILURE_LOG.md`，确认根因并重新验证受影响步骤，再继续下游门禁。

## 修改原则

- 每版只完成 `ITERATION_PLAN.md` 中的一个完整主目标。
- 修改前先写清假设、不变语义、改动边界和可验证成功条件。
- 只修改当前目标需要的代码和测试，不重构无关模块，不增加需求未支持的抽象。
- 所有项目自定义的类名、类型名、结构体名、枚举名、变量名、成员字段、函数名、成员函数名和测试辅助名称遵循根目录 `AGENTS.md`：优先使用一至三个核心语义词，避免把模块、业务、对象、状态和动作拼成长名称；能更短表达时使用短名称。
- 已有源码中的长名称也必须逐步整改；命名收口按批次列出旧名/新名并完成编译和测试，持久化键、CLI 参数、外部协议和第三方名称保持兼容。
- 保留已经稳定的比较算法、文件格式、64 位偏移、有界读取、取消、未保存保护和旧会话/工作区兼容。
- 用户可见的警告、错误、失败原因和操作阻塞提示使用中文。

## 发布门禁

正式发布前必须实际通过：

- 工具链检查、全新 Configure、Release Build、完整 CTest 和 QML lint。
- Install、安装树审计、clean-PATH CLI/GUI 和受影响界面的真实 Windows 实窗验证。
- 受影响工作流的状态、几何、任务生命周期、取消、关闭保护和旧数据兼容回归。
- Stage、Package、Audit、Extract、Publish 和 FormalAudit。

只有正式门禁全部通过后，才更新 `Final_Releases/LATEST.txt` 并把版本标记为 released。候选构建、历史日志、离屏结果和打印的 PASS 标记不能单独作为正式发布证据。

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
