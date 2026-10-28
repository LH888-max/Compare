# A4 执行操作卡

状态：`executing`  
主记录：[A4_TEXT_PLAN.md](A4_TEXT_PLAN.md)  
更新日期：2026-10-28

本文件只解决“下一步按什么顺序执行”。A4 的目标、设计理由、禁止触碰范围和验收定义以 `A4_TEXT_PLAN.md` 为准。后续操作按本文件执行，不依赖聊天记录，也不把计划中的勾选当成实际证据。

## 1. 使用规则

1. 每次开始前按 `AGENTS.md` 的顺序读取根目录规则、README、迭代计划、失败日志、源码说明和上一正式版证据。
2. 一次只执行一个阶段。阶段失败后停止所有依赖它的阶段，保留原始输出，先把根因写入 `BUILD_FAILURE_LOG.md`，再从受影响阶段重跑。
3. 每个阶段完成后立即在本文件的状态表和 A4 主记录中写入：命令、退出码、证据路径、验证边界和下一步。
4. `implemented` 只表示 A4-TEXT-01 至 A4-REG-04 的实际证据齐全；`released` 还要求 Stage、Package、Audit、Extract、Publish、FormalAudit 和材料一致性全部通过。
5. 在 `released` 之前不修改 `Final_Releases/LATEST.txt`，不把候选目录写成正式版本。
6. 所有 Windows、Qt、构建、测试、安装和发布命令使用 PowerShell 7：`pwsh -NoProfile`。复杂脚本先用 `[ScriptBlock]::Create()` 做语法解析。

## 2. 当前基线

已经具备的证据：

- Text typed session、来源、Workspace/Session 恢复和第二代 generation 回归。
- Text 任务的 TaskId、SessionId、generation、取消、关闭、切换、queued recompare 和迟到终态丢弃的本机部分证据。
- Text 拖放的正文落点、混合文件/文件夹、超量输入、非本地 URL 和运行中替换中文边界。
- 规范 Build、完整 CTest `47/47`、QML lint、Install、安装树审计、clean-PATH CLI/GUI，以及 100% UiTest/WidgetTest。
- N1/N2 命名收口和活动入口脚本文件名收口后的回归证据。

仍未闭合的事项：

- 客户级旧结果组合和完整 TaskId/SessionId/generation 生命周期矩阵。
- ACL/权限拒绝和完整中文错误诊断矩阵。
- 资源管理器跨窗口手工拖放的独立证据。
- 760×520、1200×720、最大化及 100%/150%/200% 的可达实窗证据；当前宿主对部分 150%/200% 用例有限制。
- Stage、Package、Audit、Extract、Publish、FormalAudit。
- 客户真实 100GB/300GB 数据证据。没有客户输入、硬件和完整日志时只能写“已具备客户验证条件”。

## 3. A4 功能收口顺序

### A4-1：完成任务身份生命周期矩阵

补齐并实际运行以下组合，测试名称和证据必须能定位到三元身份：

| 场景 | 必须断言 |
| --- | --- |
| 首次任务 | `Created → Queued → Running → Completed/Failed/Canceled`，TaskId、SessionId、generation 全程一致 |
| 第二次重比 | generation 递增；第一代迟到结果不能覆盖第二代页面 |
| 双会话并发 | 两个 SessionId 的结果互不写入 |
| 关闭/切换 | 统一走 `requestCancel()`，页面销毁后不再更新 UI |
| queued recompare | 只创建一个任务；关闭后队列中的调用被丢弃 |
| 重复终态 | 同一任务的第二个终态不覆盖已完成结果 |
| 客户级旧结果组合 | 错误 TaskId、SessionId、generation 分别被拒绝，并保留中文状态 |

完成条件：`test_taskframework`、`test_textcomparedialog`、`test_comparewindow_ui` 定向通过，并在完整 CTest 中再次通过。

### A4-2：补齐 ACL/权限错误矩阵

至少覆盖不存在输入、目录代替文件、无读取权限、Windows 独占句柄、输出保存失败和取消中的错误。每项都要断言：

- 用户看到中文原因；
- 任务进入 `Failed` 或 `Canceled`，不悬挂；
- 重试动作能够恢复；
- 不泄露客户绝对路径或文件内容；
- 不影响其他会话和已完成结果。

如果当前环境不能稳定制造 ACL 错误，记录原始限制和可运行的共享冲突证据，不把未执行写成通过。

### A4-3：取得资源管理器跨窗口证据

先执行自动注册表隔离回归：

```powershell
Set-Location D:\software\BinaryFileComparer_Releases\Source
pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 `
  -ManagerScript .\tools\manage_explorer_integration.ps1 `
  -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe
```

自动回归通过只证明注册表安装、升级、审计和卸载边界。还必须在可见 Windows 实窗中记录：Explorer 文件拖到左侧、右侧、正文和中性区域；第二个文件拖入形成比较；混合文件/文件夹、非本地 URL、超量输入和运行中替换均出现预期中文边界。保留窗口尺寸、缩放、操作顺序、结果和原始日志/截图。

### A4-4：取得实窗和 DPI 证据

不修改 Windows 全局缩放。按可达宿主依次执行：

1. `760×520`；
2. `1200×720`；
3. 最大化；
4. 100%；
5. 150%；
6. 200%。

每档检查菜单、路径区、正文、状态/进度、取消、错误、完成、焦点和主要动作没有重叠或被裁切。宿主物理尺寸不可达时，保留原始跳过日志和原因，写明“宿主限制”，不能写成实窗通过。

### A4-5：A4 实现状态收口

只有 A4-1 至 A4-4 和主记录验收矩阵全部有实际证据，且完整 CTest、A4 回归和静态旧路径审查通过，才把主记录状态从 `executing` 改为 `implemented`。此时仍不能更新 `LATEST.txt`。

## 4. 源码门禁顺序

以下命令必须在 `Source` 目录执行，并分别检查退出码。Configure 前确认 Compare、CTest 和测试进程已退出，再校验绝对路径后清理可重建目录。

```powershell
Set-Location D:\software\BinaryFileComparer_Releases\Source

pwsh -NoProfile -File .\tools\verify_toolchain.ps1

# 只有确认没有构建/测试进程后执行；脚本要求两个目录不存在
Remove-Item -LiteralPath ..\_build, ..\_install -Recurse -Force
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint
pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install
pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release
```

`Remove-Item` 只能用于已验证位于仓库根目录下的 `_build` 和 `_install`，不能把计算得到的未知路径直接递归删除。任一步失败，停止后续命令并写入 `BUILD_FAILURE_LOG.md`。

然后执行 clean-PATH 的 CLI、GUI、UiTest 和 WidgetTest。该阶段必须保存脚本解析结果、每个退出码、100%/150%/200% 的实际状态和原始日志目录；宿主跳过必须单独标记为 `SKIPPED_HOST_LIMIT`。

## 5. 发布前材料准备

A4 通过并标记 `implemented` 后，才进入发布材料阶段：

1. 为新版本选择新的版本号和构建号，不能复用 V4.01 的 `20261015_000000`。
2. 更新 `Source/VERSION.txt`、新版本发布检查清单、`package_release.ps1` 的默认元数据和主目标描述；检查脚本中没有把 V4.01 的目标写入新包。
3. 更新发布前所需的根 README、Source README、A4 主记录和当前执行记录。历史正式目录和历史失败证据保持不变。
4. 先用 PowerShell 7 解析所有活动 `.ps1`，再开始 Stage；不把脚本语法错误留到封包阶段。

## 6. 正式发布顺序

发布名称、版本号和清单准备好后，仍在 `Source` 目录执行，每一步独立记录退出码：

```powershell
Set-Location D:\software\BinaryFileComparer_Releases\Source
$release = 'V4.02_YYYYMMDD_HHMMSS'

pwsh -NoProfile -File .\tools\package_release.ps1 -Phase Stage -ReleaseName $release
pwsh -NoProfile -File .\tools\package_release.ps1 -Phase Package -ReleaseName $release
pwsh -NoProfile -File .\tools\package_release.ps1 -Phase Audit -ReleaseName $release
pwsh -NoProfile -File .\tools\package_release.ps1 -Phase Extract -ReleaseName $release
pwsh -NoProfile -File .\tools\package_release.ps1 -Phase Publish -ReleaseName $release
pwsh -NoProfile -File .\tools\package_release.ps1 -Phase FormalAudit -ReleaseName $release
```

发布脚本拒绝覆盖已有暂存目录、解压目录和正式目录；任一阶段失败必须停止，不得手工跳过。`FormalAudit` 通过后再核对正式目录中的 `BUILD_INFO.txt`、`TASK_CHECKLIST.md`、`VERSION.txt`、运行树、源码树、清单、文件数量、字节数和关键哈希。

只有以上材料一致、没有 `pending`、没有 ZIP、没有源码生成物、正式目录复验通过，才更新 `Final_Releases/LATEST.txt`，然后把 A4 主记录和 `ITERATION_PLAN.md` 状态改为 `released`。

## 7. 发布后清理和下一轮入口

确认 Compare、CTest 和所有测试进程已关闭后，验证绝对路径并清理本轮 `_build`、`_install`、`_staging_<release>`、`_extracted_<release>` 和临时日志。历史正式版本永久保留。根目录最终只保留 `AGENTS.md`、`README.md`、`ITERATION_PLAN.md`、`BUILD_FAILURE_LOG.md`、`Source/` 和 `Final_Releases/`。

正式发布完成后，下一轮必须新建一份主记录，复制本文件作为操作卡，替换以下字段：

- 主目标和不变语义；
- 允许修改/禁止触碰文件；
- 验收编号和证据矩阵；
- 当前版本、构建号和发布清单；
- 失败日志入口和未完成项。

## 8. 每阶段证据记录模板

```text
### 阶段名称（YYYY-MM-DD）
- 状态：`passed` / `failed` / `blocked` / `skipped-host-limit`
- 命令：完整 pwsh 命令
- 退出码：整数
- 原始证据：日志、截图或报告的绝对路径
- 结论：本阶段实际证明了什么
- 边界：没有证明什么，是否存在宿主或客户条件限制
- 下一步：只写受当前证据允许的下一阶段
```

### 状态含义

| 状态 | 允许的结论 |
| --- | --- |
| `passed` | 本阶段命令和证据实际通过，可进入依赖阶段 |
| `failed` | 已停止下游，先定位并从受影响阶段重跑 |
| `blocked` | 外部条件未满足，不能改写为通过 |
| `skipped-host-limit` | 只记录宿主不可达边界，不能冒充实窗通过 |
| `implemented` | A4 代码和验收矩阵闭合，尚未完成发布链 |
| `released` | FormalAudit 和发布材料全部通过，且已更新 LATEST |

## 9. 快速路径：合并编排，不合并证据

提速的原则是把重复的启动、路径检查和日志收集统一做掉，但保留每个项目规则要求的独立退出码。不能用“一个总命令返回 0”替代 Build、Test、Install、审计和发布阶段各自的证据。

### 可以合并或批处理

| 操作 | 快速做法 | 保留的证据 |
| --- | --- | --- |
| 开始前读取和状态检查 | 一次性读取规则、README、计划、失败日志、源码说明和上一版证据；随后一次做 Git 状态、活动脚本语法、旧路径和进程检查 | 每个输入文件的读取结果、脚本逐文件解析结果和异常路径 |
| 命名整改 | 先生成完整旧名→新名映射，再一次性修改声明、实现、调用点、测试和文件名；最后统一做静态旧名扫描 | 映射表、扫描结果、冲突结果和一次完整回归 |
| A4 受影响专项 | 用一个 CTest 正则串行执行 `test_taskframework`、`test_textcomparedialog`、`test_comparewindow_ui` | 三个测试名称和各自结果，不能只记录总退出码 |
| 三档运行时验证 | 用一个 PowerShell 7 编排循环依次执行 CLI、GUI、UiTest、WidgetTest 的 100%/150%/200%；每个子进程结束后立即保存退出码和日志 | 每个 Mode、ScaleFactor、摘要、stderr 和宿主跳过原因 |
| 源码门禁 | 用一个顺序编排入口调用 Toolchain、Configure、Build、Test、QML lint、Install、安装树审计；任一失败立即停止 | 每个阶段的独立退出码、原始日志和重跑起点 |
| 发布门禁 | 用一个顺序编排入口调用 Stage、Package、Audit、Extract、Publish、FormalAudit；不并行，防止目录和元数据互相覆盖 | 每个发布阶段的 `RESULT`、正式目录清单和 FormalAudit 结果 |
| 文档同步 | 阶段结束时先写操作卡证据，再从操作卡摘要同步主记录和 `ITERATION_PLAN.md` | 命令、退出码、证据路径、边界和下一步保持一致 |

### 可以省略的重复操作

- 仅修改 Markdown、证据路径或历史说明时，不重新 Build、CTest、QML lint、Install；只做 Markdown 链接、旧路径和 `git diff --check` 检查。
- 工具链没有变化时，不在每个阶段重复执行 Toolchain；每轮开始执行一次，发生工具链、Qt、MSVC 或 PATH 变化后再重跑。
- CMake 输入、源文件和测试目标没有变化时，不重复 Configure；清理后首次 Configure 通过即可进入 Build。
- 受影响专项已经通过且源码没有继续变化时，不重复跑同一个专项；代码再次修改后从受影响专项开始重跑。
- 安装树、运行时和发布目录没有变化时，不重复审计同一棵树；任何源码、依赖、版本元数据或安装内容变化都必须重新审计。
- 客户 100GB/300GB 只按客户环境实际条件执行，不在本机反复用小文件或稀疏文件代替真实验证。

### 不得省略的门禁

- Configure、Build、Test、Install、运行时验证和安装树审计仍然是不同阶段，必须分别检查退出码。
- 受影响专项通过后仍必须执行完整 CTest；完整 CTest 不能被三个专项替代。
- QML lint、clean-PATH、真实 Windows 实窗、宿主限制记录和发布目录 FormalAudit 不能用离屏结果或历史日志替代。
- Stage、Package、Audit、Extract、Publish、FormalAudit 不能跳过或并行；`LATEST.txt` 永远是最后一步。
- 代码、CMake、测试、脚本或发布元数据发生变化后，不能沿用修改前的下游证据。

### 推荐的 A4 最短执行链

```text
S0 资料/进程/脚本/旧路径一次预检
  → S1 一次完成 A4 代码与测试改动
  → S2 一个 CTest 正则跑三个受影响专项
  → S3 Build → 完整 CTest → QML lint → Install → 安装树审计
  → S4 一个串行编排跑 clean-PATH 和三档运行时验证
  → S5 可见实窗与资源管理器证据
  → S6 implemented
  → S7 Stage → Package → Audit → Extract → Publish → FormalAudit
  → S8 更新 LATEST、同步文档、清理可重建产物
```

这条链减少的是重复启动和重复扫描；任何一个阶段失败，仍从失败阶段重跑，不从头重复已经通过且未受影响的阶段。

## 2026-10-28 08:22 门禁记录

### 重新执行 Test、QmlLint、安装审计和 clean-PATH
- 状态：`passed`（100% 实窗和 CLI/GUI 三档） / `skipped-host-limit`（150% 与 200% UiTest、WidgetTest）
- 命令：`pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test`；同脚本 `-Phase QmlLint`；`pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release`；`work/a4_runtime_gate.ps1`
- 退出码：已完成命令均为 0。150%/200% 实窗脚本也返回 0，但结果文本是 `SKIPPED_HOST_LIMIT`，不是通过。
- 原始证据：CTest 日志在 `_build/v3-msvc2022-release/Testing/Temporary/LastTest.log`。安装审计为 2263 个文件、185333896 字节。
- 结论：自动测试、QML、安装树、clean-PATH CLI/GUI 三档和 100% 实窗通过。
- 边界：主屏工作区 1707x912，不能容纳 150%/200% 的最大请求窗口。资源管理器跨窗口手工拖放和客户 100GB/300GB 仍未取得。Stage 及之后未执行。
- 下一步：不更新 `LATEST.txt`。A4 保持 `executing`。
