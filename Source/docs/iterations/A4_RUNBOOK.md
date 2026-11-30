# A4 执行操作卡

状态：**`released` · V4.02**（本机可达门禁完成，目录六步和正式运行复核通过；未测两项见[客户试用步骤](../customer/V4.02_TEXT_FIELD_TEST.md)）
主记录：[A4_TEXT_PLAN.md](A4_TEXT_PLAN.md)  
更新日期：2026-11-29

本文件只解决“下一步按什么顺序执行”。A4 的目标、设计理由、禁止触碰范围和验收定义以 `A4_TEXT_PLAN.md` 为准。后续操作按本文件执行，不依赖聊天记录，也不把计划中的勾选当成实际证据。

本页保留下文各阶段当时的命令和判断；发布后的权威结论见[验收清单](../../release/V4.02/TASK_CHECKLIST.md)，元数据封存后的独立复核见[收尾回执](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/seal-receipt.txt)。

## 1. 使用规则

1. 每次开始前按 `AGENTS.md` 的顺序读取根目录规则、README、迭代计划、失败日志、源码说明和上一正式版证据。
2. 一次只执行一个阶段。阶段失败后停止所有依赖它的阶段，保留原始输出，先把根因写入 `BUILD_FAILURE_LOG.md`，再从受影响阶段重跑。
3. 每个阶段完成后立即在本文件的状态表和 A4 主记录中写入：命令、退出码、证据路径、验证边界和下一步。
4. `implemented` 只表示 A4-TEXT-01 至 A4-REG-04 的实际证据齐全；`released` 还要求 Stage、Package、Audit、Extract、Publish、FormalAudit 和材料一致性全部通过。
5. 在 `released` 之前不修改 `Final_Releases/LATEST.txt`，不把候选目录写成正式版本。
6. 所有 Windows、Qt、构建、测试、安装和发布命令使用 PowerShell 7：`pwsh -NoProfile`。复杂脚本先用 `[ScriptBlock]::Create()` 做语法解析。

## 2. 本版验收边界与候选历史

2026-11-29 19:26 起采用用户确认的本机验收范围。新版本号重建后复验各层，本机能运行的测试不得以旧结果代替；200% 标准大窗整组及真实 Explorer 手势转外测，不写成通过。下列 18:59/19:20 是该决定之前的准备记录。

**2026-11-29 18:59：当前候选已到实窗验收，未进入发布。** 本节是接续入口；逐项命令和退出码在本文末尾，[主记录](A4_TEXT_PLAN.md#a4-candidate)集中列出原始日志。

- 已完成：A4-1 的任务三元身份、跨代/跨会话和迟到通知；A4-2 的 DACL、独占句柄、中文原因、重试和保存失败保护。五项关联测试 5/5；最后一次构建后完整 CTest 47/47，QML lint、安装及安装树审计退出 0。
- 已完成：clean-PATH 安装版 CLI/GUI 三档；100%/150% 主窗各 37 项通过、控件各 4 项通过。这两档的 Text 760×520、1200×720 和最大化均有实窗证据。200% 小窗和最大化已用最后候选[单独复验](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185908-122-Final200Subset.log)。
- **待 A4-3：** 隔离注册表和 Qt 事件通过，但没有从真实 Explorer 窗口按住文件并在 Compare 中释放的证据。试件已准备，不用客户文件。
- **待 A4-4：** 有效 200% 的完整 UiTest 和 WidgetTest 在本机均因 1280×684 工作区跳过。须在足够大的 Windows 桌面执行，取原始断言和截图；不能用最大化或单纯启动成功代替标准大窗。
- **恢复顺序：** 先核对[候选指纹](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185919-811-CandidateHash.log)，再按[现场复测单](A4_WINDOWS_RETEST.md)补上述两项。通过后复核验收矩阵、标记 `implemented`，再准备版本元数据并重验、Stage 至 FormalAudit；之前保留 V4.01 和全部证据。客户真实 100GB/300GB 没有数据、硬件和实测记录，不作已验证承诺。
- **19:20 现场入口：** 只需现有安装树、[FieldCheck](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FieldCheck) 和 ExplorerDrop，测试机有 pwsh 7 即可执行原来的验证器，不必搬源码或安装 Qt SDK。本机以该组合在 150% 完整通过；200% 的宿主跳过明确返回 3。现场操作和原始结果要求见同一复测单。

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
- 20261129-175016-336 Toolchain [passed]，退出码 0。全新配置前的本机工具链和脚本解析。后续为隔离旧产物和 Configure。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain。原始记录 work/a4_20261129/20261129-175016-336-Toolchain.log
- 20261129-175036-047 CleanTree [passed]，退出码 0。迁移旧构建与安装树，原有 10 月证据保留。下一步全新 Release Configure。 命令 pwsh -NoProfile -File ..\work\a4_20261129\fresh.ps1。原始记录 work/a4_20261129/20261129-175036-047-CleanTree.log
- 20261129-175045-408 Configure [passed]，退出码 0。全新独立 Release 配置。下一步 Build。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure。原始记录 work/a4_20261129/20261129-175045-408-Configure.log
- 20261129-175406-788 BuildRepro [passed]，退出码 0。生产修复前的全新 Release，包含新增专项，用于复现边界。下一步运行定向回归。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-175406-788-BuildRepro.log
- 20261129-175742-265 BeforeText [failed]，退出码 2。修复前定向诊断，覆盖跨代通知和真实临时文件 DACL；此结果不计实窗验收。 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o -,txt。原始记录 work/a4_20261129/20261129-175742-265-BeforeText.log
- 20261129-175824-225 ReproText [failed]，退出码 2。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproText.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproText.qtest.txt,txt。原始记录 work/a4_20261129/20261129-175824-225-ReproText.log
- 20261129-175906-898 ReproCancel [failed]，退出码 1。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproCancel.qtest.txt 命令 test_taskframework.exe cancelInvalid -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproCancel.qtest.txt,txt。原始记录 work/a4_20261129/20261129-175906-898-ReproCancel.log
- 20261129-180002-148 BuildFixture [passed]，退出码 0。修正测试对相同状态栏的观察点和子进程输出捕获，保留未修复生产代码进行定位。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-180002-148-BuildFixture.log
- 20261129-180045-491 ReproIdentity [failed]，退出码 2。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproIdentity.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/ReproIdentity.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180045-491-ReproIdentity.log
- 20261129-180149-990 BuildFixed [passed]，退出码 0。A4 任务终态、读取/保存提示、拒绝后重试和回归代码。随后先执行受影响专项。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-180149-990-BuildFixed.log
- 20261129-180312-143 FixedIdentity [passed]，退出码 0。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedIdentity.qtest.txt 命令 test_comparewindow_ui.exe textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedIdentity.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180312-143-FixedIdentity.log
- 20261129-180313-622 FixedCancel [passed]，退出码 0。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedCancel.qtest.txt 命令 test_taskframework.exe cancelInvalid invalidInput sharedCancel -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/FixedCancel.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180313-622-FixedCancel.log
- 20261129-180418-164 ScreenMeasure [passed]，退出码 0。只读测量当前会话可达屏幕的物理工作区与原生比例；专项仍由 Qt 实际窗口确认。 命令 pwsh -NoProfile -File ..\work\a4_20261129\display.ps1。原始记录 work/a4_20261129/20261129-180418-164-ScreenMeasure.log
- 20261129-180326-957 TextRegression [failed]，退出码 8。串行检查 Text、窗口、任务、编辑保存和报告。随后运行完整 CTest。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-180326-957-TextRegression.log
- 20261129-180636-562 WindowTiming [failed]，退出码 1。定向 QtTest，独立断言在 D:\software\BinaryFileComparer_Releases/work/a4_20261129/WindowTiming.qtest.txt 命令 test_comparewindow_ui.exe binaryEdit queuedRecompare -o D:\software\BinaryFileComparer_Releases/work/a4_20261129/WindowTiming.qtest.txt,txt。原始记录 work/a4_20261129/20261129-180636-562-WindowTiming.log
- 20261129-181024-113 BuildTiming [passed]，退出码 0。修正用例等待真实 Running 和窗口激活；接下来单跑两条断言。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-181024-113-BuildTiming.log
- 20261129-181102-555 FixedTiming [passed]，退出码 0。两项失败回归，原始断言见 work/a4_20261129/FixedTiming.qtest.txt；不代替整组与完整 CTest。 命令 test_comparewindow_ui.exe binaryEdit queuedRecompare -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\FixedTiming.qtest.txt,txt。原始记录 work/a4_20261129/20261129-181102-555-FixedTiming.log
- 20261129-181116-036 WindowRegression [passed]，退出码 0。保留一线程一代、真实 Running 及焦点断言；串行重跑五项。随后验证完整 CTest。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-181116-036-WindowRegression.log
- 20261129-181448-985 BuildViewport [passed]，退出码 0。构建实际 DPR 与 Text 小窗、大窗、最大化的几何回归；随后进行专项。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-181448-985-BuildViewport.log
- 20261129-181538-155 Viewport100 [passed]，退出码 0。有效 100% Text 实窗三种尺寸，日志含窗口 DPR 与客户区，截图在 viewport100。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-181538-155-Viewport100.log
- 20261129-181553-322 Viewport150 [passed]，退出码 0。有效 150% Text 760×520、1200×720、最大化；独立于 200% 整组门禁。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-181553-322-Viewport150.log
- 20261129-181625-686 Viewport200Partial [passed]，退出码 0。仅 200% 可达的小窗和最大化，不能替代 1200×720 或整套实窗；原生诊断在 Viewport200Partial.qtest.txt。 命令 test_comparewindow_ui.exe textViewport:compact textViewport:maximized -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\Viewport200Partial.qtest.txt,txt。原始记录 work/a4_20261129/20261129-181625-686-Viewport200Partial.log
- 20261129-181712-420 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-181712-420-TextSuite.log
- 20261129-181915-264 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-181915-264-Test.log
- 20261129-182231-945 BuildMenuTest [passed]，退出码 0。150%截图证实两行菜单，原图 BeforeMenus150.png；只补唯一性/祖先裁切断言，先在原生产代码复现。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182231-945-BuildMenuTest.log
- 20261129-182315-682 MenuRepro [failed]，退出码 1。以修复前代码验证截图中的重复菜单；不作发布依据。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182315-682-MenuRepro.log
- 20261129-182349-347 BuildMenus [passed]，退出码 0。构建 Text 单一菜单与复用的会话、设置、帮助入口；下一步复测实窗及祖先裁切。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182349-347-BuildMenus.log
- 20261129-182452-096 MenuCheck [failed]，退出码 1。实窗实际菜单数、宿主新建命令、三尺寸和裁切核对。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182452-096-MenuCheck.log
- 20261129-182537-058 BuildPathProbe [passed]，退出码 0。测试在裁切时打印真实控件与祖先尺寸，未改产品布局。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182537-058-BuildPathProbe.log
- 20261129-182620-665 PathProbe [failed]，退出码 1。仅打印路径栏裁切的实际控件/父框；等待复测，不代替整组。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport:compact。原始记录 work/a4_20261129/20261129-182620-665-PathProbe.log
- 20261129-182734-694 BuildPaths [passed]，退出码 0。修正嵌入 Text 路径框与图标按钮的尺寸冲突。随后复验菜单、控件裁切、独立页尺寸。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-182734-694-BuildPaths.log
- 20261129-182853-740 Paths150 [passed]，退出码 0。复核 150% 三种尺寸所有路径按钮和正文完整显示，且仅一套菜单；截图 checked150。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1.5 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182853-740-Paths150.log
- 20261129-182905-539 StandaloneText [passed]，退出码 0。单独验证 Text 独立页原有 22 像素路径、24/20 像素按钮和页头黄金尺寸。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^test_textcomparedialog$ --output-on-failure。原始记录 work/a4_20261129/20261129-182905-539-StandaloneText.log
- 20261129-182916-644 Paths100 [passed]，退出码 0。最终改动后有效 100% 的三尺寸与菜单实窗；截图 checked100。 命令 pwsh -NoProfile -File .\tools\verify_runtime.ps1 -Mode UiTest -TestExecutable ..\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe -ScaleFactor 1 -TestArguments textViewport。原始记录 work/a4_20261129/20261129-182916-644-Paths100.log
- 20261129-182935-044 Paths200Partial [passed]，退出码 0。仅复验可达小窗/最大化的单套菜单与不裁切；截图 checked200、原始断言 Paths200Partial.qtest.txt；不等于 200% 整套。 命令 test_comparewindow_ui.exe textViewport:compact textViewport:maximized -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\Paths200Partial.qtest.txt,txt。原始记录 work/a4_20261129/20261129-182935-044-Paths200Partial.log
- 20261129-182957-273 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-182957-273-TextSuite.log
- 20261129-183157-819 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-183157-819-Test.log
- 20261129-183444-304 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-183444-304-QmlLint.log
- 20261129-183448-099 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-183448-099-Install.log
- 20261129-183536-898 BuildDropTest [passed]，退出码 0。验证可见的运行中拒绝提示、与对象名无关的右侧输入、中性区域依次补齐和非法路径不泄露。下一步先重现。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183536-898-BuildDropTest.log
- 20261129-183606-410 DropRepro [failed]，退出码 2。改生产路由前的定向断言，原生 QtTest 诊断 DropRepro.qtest.txt。 命令 test_comparewindow_ui.exe textDropSides runningDrop -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\DropRepro.qtest.txt,txt。原始记录 work/a4_20261129/20261129-183606-410-DropRepro.log
- 20261129-183733-294 BuildDropFix [passed]，退出码 0。Text 输入使用自己的显式左右标记、缺侧规则与中文可见拒绝提示，保留未保存保护；后续定向和完整复验。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183733-294-BuildDropFix.log
- 20261129-183838-887 BuildDropCases [passed]，退出码 0。补双文件替换拒绝和接受、编辑时保留原路径和未保存正文。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-183838-887-BuildDropCases.log
- 20261129-183919-923 DropFixed [passed]，退出码 0。核对修复后两个失败用例，并覆盖编辑保护、双侧替换、身份和权限；原生断言 DropFixed.qtest.txt。 命令 test_comparewindow_ui.exe textDropSides textDropEvents runningDrop textTaskHistory textReadErrors -o D:\software\BinaryFileComparer_Releases\work\a4_20261129\DropFixed.qtest.txt,txt。原始记录 work/a4_20261129/20261129-183919-923-DropFixed.log
- 20261129-184050-496 ExplorerFixtures [passed]，退出码 0。隔离的三个文本、一个目录和空 Text 会话；只证明可重现输入已准备，不是 Explorer 手势证据。 命令 pwsh -NoProfile -File ..\work\a4_20261129\explorer_cases.ps1。原始记录 work/a4_20261129/20261129-184050-496-ExplorerFixtures.log
- 20261129-184114-664 DiffCheck [passed]，退出码 0。检查本轮跟踪文件差异的空白问题；不代表运行验证或发布审计。 命令 git.exe -C .. diff --check。原始记录 work/a4_20261129/20261129-184114-664-DiffCheck.log
- 20261129-183941-393 TextSuite [passed]，退出码 0。实际 100% 的窗口组包含新增三尺寸用例，并串行核对另外四个关联测试。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^(test_textcomparedialog|test_taskframework|test_comparewindow_ui|test_texteditfile|test_textreport)$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-183941-393-TextSuite.log
- 20261129-184220-520 RouteAudit [failed]，退出码 1。核对活动 Text 拖放契约、中文可见状态，以及构建/运行/封包入口不调用 5.1 或旧脚本；不是发布目录审计。 命令 pwsh -NoProfile -File ..\work\a4_20261129\routes.ps1。原始记录 work/a4_20261129/20261129-184220-520-RouteAudit.log
- 20261129-184302-585 RouteAuditFixed [passed]，退出码 0。限定真实拖放入口并记录仍保留的 Qt 信号/恢复绑定；审计活动脚本与未改的三处核心。 命令 pwsh -NoProfile -File ..\work\a4_20261129\routes.ps1。原始记录 work/a4_20261129/20261129-184302-585-RouteAuditFixed.log
- 20261129-184419-880 ExplorerInput [passed]，退出码 0。正式验收测试输入在 ExplorerDrop，空会话含窗口校验要求的 Text 状态字段；早期 ExplorerCases 不用作入口。 命令 pwsh -NoProfile -File ..\work\a4_20261129\explorer_cases.ps1。原始记录 work/a4_20261129/20261129-184419-880-ExplorerInput.log
- 20261129-184150-849 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-184150-849-Test.log
- 20261129-184424-639 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-184424-639-QmlLint.log
- 20261129-184429-079 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-184429-079-Install.log
- 20261129-184434-482 InstallAudit [passed]，退出码 0。逐项审计候选安装树，非正式发布目录。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184434-482-InstallAudit.log
- 20261129-184435-240 ExplorerRegistry [passed]，退出码 0。仅当前用户隔离的临时注册表和候选路径，不等于 Explorer 跨窗口物理拖放。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 work/a4_20261129/20261129-184435-240-ExplorerRegistry.log
- 20261129-184436-419 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184436-419-CleanCli100.log
- 20261129-184437-387 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-184437-387-CleanGui100.log
- 20261129-184438-660 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-184438-660-CleanUiTest100.log
- 20261129-184654-974 CleanWidgetTest100 [failed]，退出码 1。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-184654-974-CleanWidgetTest100.log
- 20261129-184902-917 BuildKeys [passed]，退出码 0。仅响应式 QtTest：确认真实窗口和路径焦点再发送 Escape，保留空闲窗口仍可见的断言。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build。原始记录 work/a4_20261129/20261129-184902-917-BuildKeys.log
- 20261129-184944-248 Keys100 [passed]，退出码 0。先复测发生失败的有效 100% Widget 全组、实测 DPR 和嵌入 Text 几何，不含 200% 宿主跳过。 命令 pwsh -NoProfile -File ..\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-184944-248-Keys100.log
- 20261129-185048-201 KeysRegression [passed]，退出码 0。三档 offscreen 响应式专项；它们不替代实窗。Text 五项上次通过后产品未变，随后重跑完整套件。 命令 ctest.exe --test-dir ..\_build\v3-msvc2022-release -R ^test_responsivecommands(_150|_200)?$ --output-on-failure -j 1。原始记录 work/a4_20261129/20261129-185048-201-KeysRegression.log
- 20261129-185138-631 InstalledText [failed]，退出码 1。安装版 CLI 实比 Explorer 测试输入；相同原生退出 0、不同为语义退出 1，仅第二行不同；不代替 GUI 手势。 命令 pwsh -NoProfile -File ..\work\a4_20261129\cli_sample.ps1。原始记录 work/a4_20261129/20261129-185138-631-InstalledText.log
- 20261129-185219-955 TextSample [passed]，退出码 0。以实际进程管道和退出码验证安装版真文本结果，并保留两份 JSON。 命令 pwsh -NoProfile -File ..\work\a4_20261129\cli_sample.ps1。原始记录 work/a4_20261129/20261129-185219-955-TextSample.log
- 20261129-185100-867 Test [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 work/a4_20261129/20261129-185100-867-Test.log
- 20261129-185337-594 QmlLint [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 work/a4_20261129/20261129-185337-594-QmlLint.log
- 20261129-185340-888 Install [passed]，退出码 0。候选独立门禁；完成此阶段不表示正式发布。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 work/a4_20261129/20261129-185340-888-Install.log
- 20261129-185346-192 InstallAudit [passed]，退出码 0。逐项审计候选安装树，非正式发布目录。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185346-192-InstallAudit.log
- 20261129-185346-868 ExplorerRegistry [passed]，退出码 0。仅当前用户隔离的临时注册表和候选路径，不等于 Explorer 跨窗口物理拖放。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 work/a4_20261129/20261129-185346-868-ExplorerRegistry.log
- 20261129-185347-952 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185347-952-CleanCli100.log
- 20261129-185348-952 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185348-952-CleanGui100.log
- 20261129-185350-366 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185350-366-CleanUiTest100.log
- 20261129-185557-345 CleanWidgetTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1。原始记录 work/a4_20261129/20261129-185557-345-CleanWidgetTest100.log
- 20261129-185609-911 CleanCli150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185609-911-CleanCli150.log
- 20261129-185610-662 CleanGui150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185610-662-CleanGui150.log
- 20261129-185612-012 CleanUiTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1.5 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185612-012-CleanUiTest150.log
- 20261129-185830-250 CleanWidgetTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 1.5。原始记录 work/a4_20261129/20261129-185830-250-CleanWidgetTest150.log
- 20261129-185846-611 CleanCli200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185846-611-CleanCli200.log
- 20261129-185847-487 CleanGui200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-185847-487-CleanGui200.log
- 20261129-185848-967 CleanUiTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 2 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 work/a4_20261129/20261129-185848-967-CleanUiTest200.log
- 20261129-185849-695 CleanWidgetTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\a4_20261129\widget.ps1 -Scale 2。原始记录 work/a4_20261129/20261129-185849-695-CleanWidgetTest200.log
- 20261129-185908-122 Final200Subset [passed]，退出码 0。最终候选，实际 200% 可达小窗与最大化；不计作 200% 的 UiTest 或 WidgetTest 整套。 命令 pwsh -NoProfile -File ..\work\a4_20261129\partial200.ps1。原始记录 work/a4_20261129/20261129-185908-122-Final200Subset.log
- 20261129-185919-811 CandidateHash [passed]，退出码 0。安装版 Compare 与同一构建完全一致，记录主窗与控件测试 SHA-256；不是正式发布。 命令 pwsh -NoProfile -File ..\work\a4_20261129\fingerprint.ps1。原始记录 work/a4_20261129/20261129-185919-811-CandidateHash.log
- 20261129-190450-114 StatusDocs [passed]，退出码 0。验证候选摘要链接、指纹和复测命令语法；不计入 Windows 或发布门禁。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-190450-114-StatusDocs.log
- 20261129-190706-371 ScanInputs [passed]，退出码 0。为 Explorer 运行中保护制作普通非稀疏文本试件；只写全新的试件目录，不是客户文件。 命令 pwsh -NoProfile -File ..\work\a4_20261129\scan_fixture.ps1 -Phase Prepare。原始记录 work/a4_20261129/20261129-190706-371-ScanInputs.log
- 20261129-190715-522 ScanTime [passed]，退出码 0。当前安装版 CLI 实测普通试件的时长和唯一差异行，只用于安排现场拖放时机。 命令 pwsh -NoProfile -File ..\work\a4_20261129\scan_fixture.ps1 -Phase Measure。原始记录 work/a4_20261129/20261129-190715-522-ScanTime.log
- 20261129-191050-435 FinalRecords [passed]，退出码 0。补试件实测后重查当前摘要链接、SHA-256、复测命令和正式目录启动说明；没有生成包。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-191050-435-FinalRecords.log
- 20261129-191607-646 FieldInputs [passed]，退出码 0。现场复测辅助文件，与当前候选同指纹；记录既有安装树清单，不进入正式 Stage。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_inputs.ps1。原始记录 work/a4_20261129/20261129-191607-646-FieldInputs.log
- 20261129-191731-359 FieldModules [passed]，退出码 0。只读采样本轮在跑的候选测试子进程的实际已加载模块路径；不启动或操纵另一个窗口。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_modules.ps1。原始记录 work/a4_20261129/20261129-191731-359-FieldModules.log
- 20261129-191713-423 FieldUi150 [passed]，退出码 0。在实际可达 150% 以安装树 DLL 验证现场复测入口；不代表 200% 或 Explorer。 命令 pwsh -NoProfile -File ..\work\a4_20261129\FieldCheck\run.ps1 -Mode UiTest -Scale 1.5 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-191713-423-FieldUi150.log
- 20261129-191951-787 FieldWidget150 [passed]，退出码 0。现场入口单独运行完整控件原生测试，校验当前 Text JSON 的实测 DPR。 命令 pwsh -NoProfile -File ..\work\a4_20261129\FieldCheck\run.ps1 -Mode WidgetTest -Scale 1.5 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 work/a4_20261129/20261129-191951-787-FieldWidget150.log
- 20261129-192049-789 FieldReject [skipped-host-limit]，退出码 0。反例验收：旧 EXE 在启动前被拒，工作区不足时两个现场整组必须返回 3；本阶段只验证误报保护。 命令 pwsh -NoProfile -File ..\work\a4_20261129\field_limit.ps1。原始记录 work/a4_20261129/20261129-192049-789-FieldReject.log
- 20261129-192230-144 FieldDocs [passed]，退出码 0。现场命令、原始记录链接、同一候选的指纹和本轮启动说明核对。 命令 pwsh -NoProfile -File ..\work\a4_20261129\records.ps1。原始记录 work/a4_20261129/20261129-192230-144-FieldDocs.log
- 20261129-192936-016 Toolchain [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Toolchain。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192936-016-Toolchain.log
- 20261129-192939-772 CleanTree [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\fresh.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192939-772-CleanTree.log
- 20261129-192940-321 Configure [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192940-321-Configure.log
- 20261129-192949-921 Build [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build -CleanFirst。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-192949-921-Build.log
- 20261129-193240-533 Test [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193240-533-Test.log
- 20261129-193447-902 QmlLint [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase QmlLint。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193447-902-QmlLint.log
- 20261129-193451-287 Install [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Install。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193451-287-Install.log
- 20261129-193458-604 InstallAudit [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\audit_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193458-604-InstallAudit.log
- 20261129-193459-264 ExplorerRegistry [passed]，退出码 0。V4.02 本机正式构建；当前仅断言本阶段。 命令 pwsh -NoProfile -File .\tools\test_explorer_integration.ps1 -ManagerScript .\tools\manage_explorer_integration.ps1 -TestExecutable ..\_install\v3-msvc2022-release\Compare.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193459-264-ExplorerRegistry.log
- 20261129-193530-649 CleanCli100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193530-649-CleanCli100.log
- 20261129-193531-593 CleanGui100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193531-593-CleanGui100.log
- 20261129-193533-031 CleanUiTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193533-031-CleanUiTest100.log
- 20261129-193701-628 CleanWidgetTest100 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193701-628-CleanWidgetTest100.log
- 20261129-193716-210 CleanCli150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193716-210-CleanCli150.log
- 20261129-193717-013 CleanGui150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193717-013-CleanGui150.log
- 20261129-193718-403 CleanUiTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 1.5 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193718-403-CleanUiTest150.log
- 20261129-193852-280 CleanWidgetTest150 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 1.5。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193852-280-CleanWidgetTest150.log
- 20261129-193910-420 CleanCli200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193910-420-CleanCli200.log
- 20261129-193911-232 CleanGui200 [passed]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193911-232-CleanGui200.log
- 20261129-193912-806 CleanUiTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode UiTest -ScaleFactor 2 -TestExecutable D:\software\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_comparewindow_ui.exe。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193912-806-CleanUiTest200.log
- 20261129-193913-647 CleanWidgetTest200 [skipped-host-limit]，退出码 0。有效目标比例和真实宿主工作区见输出；SKIPPED_HOST_LIMIT 不计通过。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\widget.ps1 -Scale 2。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193913-647-CleanWidgetTest200.log
- 20261129-193938-553 partial200 [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\partial200.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193938-553-partial200.log
- 20261129-193940-947 cli_sample [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\cli_sample.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193940-947-cli_sample.log
- 20261129-193941-552 fingerprint [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\fingerprint.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193941-552-fingerprint.log
- 20261129-193942-050 sparse_range [passed]，退出码 0。独立本机专项；原始结果明确其边界。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\sparse_range.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\_install\v3-msvc2022-release。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-193942-050-sparse_range.log
- 20261129-194051-445 Stage [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Stage -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194051-445-Stage.log
- 20261129-194058-507 Package [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Package -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194058-507-Package.log
- 20261129-194100-785 Audit [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Audit -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194100-785-Audit.log
- 20261129-194103-417 Extract [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Extract -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194103-417-Extract.log
- 20261129-194108-490 Publish [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Publish -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194108-490-Publish.log
- 20261129-194118-616 FormalAudit [passed]，退出码 0。目录发布，不产生 ZIP；LATEST 尚未切换。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase FormalAudit -ReleaseName V4.02_20261129_192657。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194118-616-FormalAudit.log
- 20261129-194134-107 FormalIdentity [passed]，退出码 0。复核 PE 版本、构建/安装/还原/正式 EXE、版本文件与目录结构。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\identity.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194134-107-FormalIdentity.log
- 20261129-194134-685 FormalDependencies [passed]，退出码 0。审计实际交付目录及 app-local Qt 依赖。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\audit_install.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194134-685-FormalDependencies.log
- 20261129-194135-306 FormalCli100 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194135-306-FormalCli100.log
- 20261129-194136-290 FormalGui100 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194136-290-FormalGui100.log
- 20261129-194137-631 FormalCli150 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194137-631-FormalCli150.log
- 20261129-194138-444 FormalGui150 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194138-444-FormalGui150.log
- 20261129-194139-932 FormalCli200 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194139-932-FormalCli200.log
- 20261129-194140-742 FormalGui200 [passed]，退出码 0。从正式目录以系统 PATH 运行；GUI 启动并正常关闭，非整组实窗测试。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194140-742-FormalGui200.log
- 20261129-194142-256 FormalText [passed]，退出码 0。正式程序比较三行文本；A/A=0，A/B=1（只在第二行不同）。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\cli_sample.ps1 -RuntimeDir D:\software\BinaryFileComparer_Releases\Final_Releases\V4.02_20261129_192657\Compare -Label formal。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194142-256-FormalText.log
