# Compare 源码维护说明

当前发布基线：V3.99（`Final_Releases/V3.99_20260915_000000`，公共 Compare Shell 视觉与实际所有权迁移）  
当前开发目标：V3.99 公共 Compare Shell 视觉与实际所有权迁移（先统一客户可见体验，再扩展功能）
主程序：`Compare.exe`

产品目标、当前发布事实和长期路线以根目录 `README.md` 与 `ITERATION_PLAN.md` 为准。本文件只记录源码侧入口和维护契约。

2026-09-08 架构调研和整改方案见 `docs/ARCHITECTURE_RESET_20260908.md`；当前只完成静态核查与官方资料调研，尚未修改生产代码或重新构建。V3.99 先迁移 Binary/Hex 的 Shell 所有权、任务入口和 typed 参数，后续再逐类清理页面外壳。

产品范围只覆盖本地工作流；远程、FTP、SFTP、VFS 和版本控制不属于后续目标，也不作为与 Beyond Compare 的待补差距。

## 开始迭代前

必须按顺序读取：

1. `../AGENTS.md`
2. `../README.md`
3. `../ITERATION_PLAN.md`
4. `../BUILD_FAILURE_LOG.md`
5. 本文件
6. 上一正式版 `TASK_CHECKLIST.md` 和 `BUILD_INFO.txt`
7. 当前界面的 `docs/` 调研记录与 `BEYOND_COMPARE_PARITY.md`

若计划、产品行为、Qt/Windows 机制或 Beyond Compare 操作不清楚，先联网查官方资料并记录来源，不得凭印象实现。

## 源码结构

| 路径 | 职责 |
| --- | --- |
| `compare_app/` | Qt Quick Home/导航入口和资源 |
| `src/` | Qt Widgets 窗口、工作流、比较核心、会话、完整工作区与报告 |
| `*_tests/` | CTest 自动测试和界面回归 |
| `tools/` | 工具链检查、正式构建和证据脚本 |
| `docs/` | 官方调研、视觉证据、性能和客户测试说明 |
| `assets/` | Compare 自有图标与资源 |
| `BEYOND_COMPARE_PARITY.md` | 能力对标；使用前必须以当前源码复核状态 |

## 当前技术基线

- V3.99 Binary 可复现基线记录：`docs/V3.99_BINARY_PERFORMANCE_BASELINE.json`（32 MiB/16 MiB 缓冲、8 场景；仅用于本机回归，不替代客户超大文件验证）。

- Qt 6.8.3 MSVC2022 x64
- MSVC 19.44 x64、Windows SDK 10.0.26100
- CMake 4.3.1、Ninja 1.12.1、C++20
- 当前测试基线：V3.98 全新 Configure、Release Build、CTest 47/47、QML lint、Install、依赖审计、三档 clean-PATH 和三档真实 Windows QtTest 拖放均已通过。V3.98 的拖放研究、路线和测试编号见 `docs/V3.98_DRAG_DROP_RESEARCH.md` 与 `docs/V3.98_V4_ROADMAP_TEST_CASES.md`。

正式构建优先使用项目脚本，不在普通 PowerShell 中直接猜测 VS/Qt 环境：

```powershell
cd D:\BinaryFileComparer_Releases\Source
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase Toolchain
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase Configure
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase Build
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase Test
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase QmlLint
pwsh -NoProfile -File .\tools\build_v3_release.ps1 -Phase Install
pwsh -NoProfile -File .\tools\audit_v3_install.ps1 -RuntimeDir ..\_install\v3-msvc2022-release
```

Configure 阶段要求 `_build` 和 `_install` 不存在；后续 Build、Test 和 Install 分阶段执行并分别检查退出码。

## 修改原则

- 每版只完成 `ITERATION_PLAN.md` 中一个完整主目标。
- 先写假设、不变语义和可验证成功条件，再修改代码。
- 只改与本轮目标直接相关的行，匹配既有风格，不新增推测性抽象。
- 已稳定的比较算法、报告数据和流式边界默认不变；需要改变时必须单列版本目标与 A/B 证据。
- 官方截图只作为研究证据，不复制第三方商标、图标或专有资源到产品包。
- 根 README 记录产品和正式发布事实；本文件记录工程入口，不重复版本过程日志。

## 每轮源码门禁

- 工具链 `RESULT=READY`，从空构建目录完成 Release。
- 完整 CTest、QML lint 和受影响界面的专项状态/几何/任务测试。
- Windows 100%/150%/200% 真实窗口；offscreen 结果不能冒充实窗证据。
- install、staging 和 formal 三层 clean-PATH CLI/GUI 分别验证。
- 重复安装 Qt6Core 哈希稳定并匹配官方原件。
- 源码包生成/二进制产物为 0；两个 ZIP 逐项路径、长度和 SHA-256 一致。
- 发布文档无 pending 后最后更新 `LATEST.txt`，再安全清理可重建目录；正式运行树复核通过后，本轮工作区外隔离目录也必须清除。

出现任何失败时，停止下游发布步骤，查 `../BUILD_FAILURE_LOG.md`；根因确认并复验后追加新记录。

## 当前版本

当前 `Final_Releases/LATEST.txt` 指向 `V3.99_20260914_000000`，EXE 的 PE 版本为 `3.99.0.0`。V3.99 的实际门禁和 FormalAudit 已写入正式目录；客户真实 100GB/300GB 验证仍未取得。

V3.97 唯一主目标是现有输入与文件操作安全边界：QXlsx 载入前及实际解压读取的资源限额、ZIP 中央目录和条目元数据限额、Move 从复制到删除期间的源对象保护，以及恢复日志读取/条目上限。普通 XLSX/ZIP/Folder 行为、Binary 算法和上百 GB 有界读取保持不变；所有新增拒绝信息用中文并有测试。实施前研究、成功条件和发布证据要求见 `docs/V3.97_INPUT_SAFETY_ACCEPTANCE.md`。

V3.98 唯一主目标是比较页统一拖放输入闭环：普通双文件工作流和 Folder Compare 在路径区、空态区、正文区及主要子控件接收本地输入，单输入填侧、双输入自动比较，混合类型/数量/非本地 URL/运行中拖放使用中文拒绝；替换已有输入需确认。Qt Windows 真实窗口测试在 100%/150%/200% 通过，资源管理器手工跨窗口拖放未因当前 Computer Use RPC 限制独立采集。V3.99–V4.02 的路线和 DD/SH/VP/M/E 测试编号见 `docs/V3.98_V4_ROADMAP_TEST_CASES.md`。

2026-09-08 当前代码、功能差距、视觉差距、冗余审查、GitHub 许可候选和 V3.99–V4.03 计划见 `docs/CURRENT_STATE_AUDIT_20260908.md`。

每个版本必须正式发布。V3.98 已完成 DD 用例、真实 Qt Windows 窗口、完整构建/测试/安装/封包/FormalAudit，并已更新 `LATEST.txt`；资源管理器手工跨窗口拖放因 Computer Use RPC 不可用未独立采集。

## 既有能力与历史证据

V3.88 Text 重同步、V3.89 Folder 元数据预筛选和 V3.90 Table 外部排序均有源码与专项测试证据；跨版本发布材料一致性审查见 `docs/V3.88_V3.89_V3.90_AUDIT.md`，其中记录了历史 BUILD_INFO、TASK_CHECKLIST、README 和 PE 版本字段残留，不能把它们作为后续发布模板。

V3.91 已将 QXlsx HEAD `4e82d6c0726dcc39020cc5491d0de77f787c18ef` 以 MIT 许可证集成到 Qt 6.8.3/MSVC2022 x64 构建。Compare 现在支持 `.xlsx` 选定工作表的只读比较：UI 可选择工作表，CLI 使用 `--xlsx-sheet`，默认取两侧第一个同名工作表；XLSX 包上限为 64 MiB、单工作表上限为 1000000 个单元格。公式和合并单元格使用中文拒绝，不支持 `.xls`、编辑/写回或公式计算；全新构建、CTest、QML lint、Install、clean-PATH、ZIP 审计和 FormalAudit 证据记录在正式目录。

V3.92–V3.95 已正式完成。V3.96 发布清单记载视觉操作脚本、公共 Shell、全工作流结构/动作/路径/正文/状态、键盘、DPI、响应式、长路径和状态矩阵已纳入验证；当前评分文件的分值列是验收权重，不作为逐项实得 100 分的独立证明。

V3.85 已建立独立统一任务契约骨架：`TaskState`、取消/暂停/恢复、进度、内存预算、内存/分片结果 sink、串行调度器以及 Binary/Text/Folder 兼容适配器均位于 `src/taskframework.*`。它们通过 `test_taskframework` 覆盖；V3.85 当轮未迁移既有页面线程。

V3.79 是 V3.78 验收回归修复版：Binary 运行态进度条必须按当前后台比较任务从 0% 实时推进到 100%，进度条文字和提示同步显示已比对字节、总量、速度、差异数、耗时和取消状态。长文件 vs 短文件时，进度分母为两侧重叠扫描范围，额外尾部作为长度差异/仅左或仅右差异记录，完成后长文件侧仍能在 Hex 视图中浏览完整数据。普通工作流不再显示主窗口顶部“工作台”工具栏行；工作台入口改在 `会话 > 工作台` 和 Home 保留。深色模式继续禁用。

V3.77 取消普通启动强制停在工作台：`openStartupArguments({})` 会先恢复有效自动保存的 Binary 会话；左右文件不存在或没有自动保存时，直接创建新的 Binary 比较页。工具栏“工作台”仍保留为可选 Home 入口；两个文件、两个文件夹、`.bfcsession`、`.bfcworkspace` 和 Explorer 两步比较继续直达目标页面，不先创建多余默认标签。

V3.78 已完成第一阶段操作习惯收口：主窗口新增 `会话 > 新建会话` 菜单，按类型列出当前真实支持的 Binary、Folder、Text、Text Merge、Folder Merge、Table、Picture、ZIP/ZIP64、EXE/DLL、Media 和 `.reg` Registry 导出比较；文件夹同步以禁用项说明仍在文件夹比较内使用。深色模式继续沿用 V3.76 的禁用策略。用户在 V3.78 正式版实窗中继续确认 Binary 进度条和工作台占行未达标，因此 V3.79 优先修复该回归。Excel/HTML 表格、更多归档、live registry、Text Patch、独立 Text Edit 和远程/VFS 留到后续格式/功能版本。

V3.76 先固定浅色主题并暂时禁用深色模式入口：Home Switch 和设置页主题选项不可启用，旧用户设置或旧工作区中的 `darkTheme=true` 会被忽略并写回浅色。主窗口浅色样式补齐普通 `QToolButton`，防止响应式命令栏在浅色界面下出现深色按钮和黑字不可读。

V3.75 已把 Binary、Folder、Text、三方 Text Merge、三方 Folder Merge、Picture、Archive、Table、EXE/DLL、Media 和 Registry 全部收口为“菜单→单行命令栏→路径/文件信息→正文→单行状态栏”。真实命令进入响应式命令栏，只用于菜单状态同步的代理控件显式隐藏；比较算法、文件格式、64 位偏移、有界流式读取、会话/工作区和文件写入语义不变。

窗口响应规则参考 Beyond Compare 官方 920×680 Text Compare 的公开内容优先层级，但使用 Compare 自己的 Qt 布局。普通工作流在 760×520、Text 在 760×480 到最大化之间可连续拖动；宽屏显示完整命令，中等宽度使用紧凑文字，窄窗把低频命令收入可聚焦的“更多命令”。三档响应专项对十一类工作流执行 32 步“宽屏→最小尺寸→宽屏”扫描，路径、正文、状态和主要操作不得消失、重叠、越界或裁字。

V3.81 已在当前电脑完成全新 Configure/Release Build、完整 CTest 45/45、QML lint、Install、安装树审计、clean-PATH CLI 三档、GUI 三档、CompareWindow UiTest 三档和 100% Windows WidgetTest。150%/200% 真实 WidgetTest 受当时屏幕物理宽度限制，记录在 `BUILD_FAILURE_LOG.md` 的 F260；客户真实 100GB/300GB 证据仍未取得。V3.81 的 HTML 单表边界与 Excel/QXlsx 初始核查见 `docs/V3.81_EXCEL_HTML_TABLE_RESEARCH.md`；`.xlsx` 只读工作表比较已在 V3.91 按受限边界落地。

