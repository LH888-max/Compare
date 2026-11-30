# A4：剩余 Windows 实窗验收

**V4.02 客户试用入口：** [V4.02 文本试用与反馈](../customer/V4.02_TEXT_FIELD_TEST.md)。下文为改版本号前的 V4.1 候选现场流程；下表指纹及 FieldCheck 只适用于它，不能用来判定 V4.02 正式程序。旧记录保留作历史证据，不向客户分发旧验证器或旧测试 EXE。

本页是复测步骤，不是通过证明。只使用本轮候选 Compare、公开的测试数据和可见的 Windows 桌面；不更改系统缩放，不根据退出码 0 把宿主跳过记为通过。

开始前核对本轮[候选指纹原始记录](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-185919-811-CandidateHash.log)。从同一候选读取以下三个 SHA-256，任一不符就停止；不要用旧正式版或另一轮编译的测试程序代替。

| 文件 | SHA-256 |
| --- | --- |
| 安装树 Compare.exe | `54BE3F7297B189810B13449127E237C4D72075CFE4E929FDFD5BAAE7C9622A21` |
| 构建树 test_comparewindow_ui.exe | `9F3A6C3B8D630D08205A334ABF139888C402FFDD133D5D995FE36076F50175D2` |
| 构建树 test_responsivecommands.exe | `AE8419150AA8CAE3C23289AF5B590609A44529C254733E2C283521C6AFD83ADF` |

## 1. 200% 大窗口和整套回归

- 使用已有、可交互且工作区足够的 Windows 验收桌面。1200×760 的客户区在有效 200% 时就需要 2400×1520 个物理像素，标题栏/边框另占空间。宜留出至少 2560×1600 的**物理工作区**。本机已实测仅 2560×1368。
- 现场不必另装 Qt SDK、编译器或复制源码。使用有 **pwsh 7 x64** 的已登录 Windows 测试桌面，准备同一父目录下的三项：
  1. `CompareCandidate/`：原样复制本轮现有 `_install/v3-msvc2022-release/` 的全部内容，含 DLL、plugins、qml 等。不要用同版本号的旧正式版替代。
  2. [FieldCheck/](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FieldCheck)：只取根层六个文件（run.ps1、verify_runtime.ps1、runtime.json、两个测试 EXE、Qt6Test.dll）；不复制本机已有的 evidence/。此目录只用于测试，**不要并入 Compare 安装目录**。
  3. [ExplorerDrop/](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/ExplorerDrop)：原样复制公开试件和子目录，供下面的跨窗口操作使用。不要使用客户文件。
- 在这三个目录的父目录打开 pwsh。执行每条命令时都会核对三个 EXE、验证器、测试 DLL 和全部 2271 个安装文件；本机已验证旧正式版在启动前即被拒绝。每次执行都会产生独立的 `FieldCheck/evidence/<模式和时间戳>/`，不存在旧截图被当作新证据的问题。脚本只给测试子进程设置倍率，不改 Windows 桌面设置。

```powershell
$ErrorActionPreference = 'Stop'
$runner = (Resolve-Path -LiteralPath '.\FieldCheck\run.ps1').Path
[void][scriptblock]::Create([IO.File]::ReadAllText($runner))
pwsh -NoProfile -File $runner -Mode UiTest -Scale 2 -RuntimeDir .\CompareCandidate
if ($LASTEXITCODE -ne 0) { throw "主窗整组未通过：退出 $LASTEXITCODE（3 表示宿主限制）。" }
```

```powershell
pwsh -NoProfile -File $runner -Mode WidgetTest -Scale 2 -RuntimeDir .\CompareCandidate
if ($LASTEXITCODE -ne 0) { throw "控件整组未通过：退出 $LASTEXITCODE（3 表示宿主限制）。" }
```

两段分开执行；只有第一段完整通过才执行第二段。保留两份 gate.log，及控件组的 QtTest.txt、embedded_page_text.json；两段都应返回 0 并产生 `RESULT=FIELD_TEST_READY`。当前指纹的 UiTest 应为 37 passed、WidgetTest 4 passed，两者均为零失败、零跳过。核对 UiTest 三条 `textViewport` 的平台是 windows、DPR=2，wide 客户区确为 1200×720；查看 compact/wide/maximized 截图中的单一菜单、左右路径、浏览/保存按钮、正文和状态区。不要用本机 1280×667 的最大化客户区替代 wide。

## 2. Explorer 到 Text 的真实拖放

固定输入位于上面的 `ExplorerDrop/`：A.txt、B.txt 各三行，只有第二行不同；C.txt 和 folder 分别用于超量、混合拒绝。在测试桌面从 `CompareCandidate/Compare.exe` 启动，新建空白 Text 会话（也可从软件中载入 Empty.bfcsession）。另开一个 Windows 资源管理器窗口，仅打开试件目录。无需注册全局右键菜单或更改文件关联。

运行中场景用该目录下 `Scan/Left.txt` 和 `Scan/Right.txt`，均为普通文本，各 33554434 字节。[试件指纹](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-190706-371-ScanInputs.log)和[安装版实比 JSON](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/scan-190722727.json)可核对；本机 CLI 用时 6654 ms，唯一差异在第 8388609 行。在测试桌面预先载入这对文件并让 Explorer 停在 C.txt 所在目录，点击“重新比较”，看到扫描正在进行再拖入 C。**现场必须观察到运行中状态**；其他机器的耗时可能不同，任务已结束就重试，不能用 CLI 时长证明 GUI 拖放成功。

| 操作（从 Explorer 按住文件并跨窗口释放） | 应观察到的结果 |
| --- | --- |
| 在空白会话先把 B 拖入右侧路径框，再把 A 拖入左正文 | 首次只有 B 侧有文件；第二次 A/B 路径正确并自动比较，差异是第二行。 |
| 另建空会话；在中性位置（例如状态栏）依次拖 A、B | 先填左再补右，原左侧不被覆盖；无需重选比较类型。 |
| 已比较时同时拖入两个替换文件（可使用不同文件名的 A/B 试件副本，两条路径均不同于旧输入）；先选“否”，再重复并选“是” | 拒绝后旧路径和结果保留；确认后两侧一起换，且只重比一次。记录 Explorer 实际交付的顺序，不根据鼠标点选先后推断左右。 |
| 同时拖 A、folder；再同时拖 A、B、C | Text 页面可见中文提示混合类型或最多两个；原路径不变。 |
| 正在比较时拖入 C；编辑正文后再次拖入 | 可见 Text 状态栏解释不能替换；正在运行的任务、当前路径和未保存正文不丢失。运行中场景需使用能观察到扫描的普通测试文件，不用小文件瞬时完成冒充。 |

不要将从 Explorer 拖入的本地 `.url` 文件当成非本地 URL：它本身仍是本地文件。非本地 URL 拒绝已有 Qt URL 事件断言；若报告外部 URL 拖放，须单列真实来源、原始输入和观察结果。

每项保存候选 exe 的 SHA-256、窗口尺寸、实测 DPR、操作前后截图或录像，并记录是否改变输入；成功结果可另存测试会话，核对 `textLeftInputOrigin`、`textRightInputOrigin` 为 `file-drop`。隔离注册表通过、应用内 Qt 事件通过、跨窗口 Explorer 手势是三种不同证据。
