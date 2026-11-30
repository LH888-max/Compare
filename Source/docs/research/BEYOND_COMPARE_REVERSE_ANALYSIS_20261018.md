# Beyond Compare 4.1.9 逆向分析与 Compare 对标方向

日期：2026-10-18

文档状态：`research`

本文是面向 BinaryFileComparer 后续规划的逆向研究和第一批行为重写记录，覆盖 Beyond Compare 的 UI 外壳、比较工作流、合并/同步、报告、命令行、Shell Extension、设置和状态持久化。本轮只在 Compare 中实现了公共 Shell/Text 的 typed contract 切片，不把 Beyond Compare 的专有代码、商标、图标或资源复制到本项目。

本文是 2026-10-18 的研究快照。报告生成后的 A4 执行、文档重构和失败复验不回写为本报告的当前状态；当前迭代状态以 `ITERATION_PLAN.md`、对应 `Source/docs/iterations/` 主记录和 `BUILD_FAILURE_LOG.md` 为准。

## 1. 目标与证据身份

本轮选择的目标是本机已安装的 Beyond Compare 4.1.9，而不是网上其他版本或 Beyond Compare 5：

| 项目 | 事实 |
|---|---|
| 主程序 | `C:\Users\30643\Beyond Compare 4\BCompare.exe` |
| 版本 | `4.1.9.21719` |
| 大小 | `27,337,488` bytes |
| SHA-256 | `fc1d959af6d68d4afef97f7deb31c1c5d41f2801fbb6e6d0f2c08a60ace6a9a0` |
| PE | PE32/x86，GUI subsystem，11 个 section |
| 编译技术线索 | `Embarcadero Delphi for Win32 compiler version 28.0 (21.0.17707.5020)` |
| REA 资源证据 | `ev_9ebcde5367a6c113135683a85c32f2b9c141411a8583e2c07045f15a060d6027` |
| REA managed 识别 | `ev_bdf5e7e42188617c65d81fadd8b85dba511851e7e3057f82d542653b770ae0db` |
| REA artifact inventory | `ev_a3af103a13f980a33c17d67b81d60532fd939b59f5e2ad3708c80f21ef7b3767` |

本轮还分析了相邻组件：

| 组件 | 作用线索 | 架构/版本事实 |
|---|---|---|
| `BComp.com` | console/batch 命令行入口 | PE32/x86，4.1.0 |
| `BComp.exe` | GUI 启动入口 | PE32/x86，4.1.0 |
| `BCShellEx.dll` | Windows Shell Extension | PE32/x86，4.0.0.18670 |
| `BCShellEx64.dll` | Windows Shell Extension | PE32+/x64，4.0.0.18670 |
| `7z.dll` | 归档处理组件 | 7-Zip 16.02，x86 |
| `PdfToText.exe` | PDF 文本转换组件 | Xpdf 3.0.4.0，x86 |
| `BCompare.tr` | 独立本地化资源模块 | PE32/x86，466 个资源 |
| `BCompare.chm` | 帮助文档 | 2,032,852 bytes |

REA 资源证据：

- `BCompare.tr`：`ev_b668f640f1bc5c533830c3139c2a3cb4a062abb9073737dcc7bbc8d1b71919ca`
- `BComp.exe`：`ev_a9a246e6421a73adad26114a727d948329290bbb9004129be04ca7e6c2127230`
- `BComp.com`：`ev_ec7a38e345331dd3643f6dd0109f81bf6f8dec69862d5443c5bb899194ab126b`

## 2. 证据分层与限制

本文按证据强度分层，后续 Compare 实现也必须沿用这套边界：

| 层级 | 证据来源 | 可以证明什么 | 不能证明什么 |
|---|---|---|---|
| L0 | 官方公开帮助、命令页、功能页、截图资料 | 公开的工作流、命令名称、产品定位和操作习惯 | 当前 4.1.9 安装包一定包含所有最新能力 |
| L1 | REA shipped-artifact PE/资源/字符串 | 编译进目标的资源、命令、窗体、格式和组件线索 | 运行时一定加载、所有许可证路径都启用 |
| L2 | `BComp.com` 实际命令、退出码、文件输出 | 当前机器上的命令行和合并行为 | 完整 GUI 行为、所有文件格式边界 |
| L3 | Windows 实窗/Computer Use | 具体窗口、焦点、布局、DPI、操作反馈 | 未执行过的隐藏路径和客户数据行为 |
| L4 | Ghidra/IDA 函数、伪代码、xrefs | 函数级调用关系、原生控制流、候选数据流 | 原始 Delphi 源码和完整语义等价 |
| L5 | Compare 自身源码、测试、发布证据 | 当前 Compare 的实际状态 | Beyond Compare 的内部实现 |

本轮 L1/L2 已完成。Ghidra 12.1.4 已安装并能够导入目标，使用 Delphi x86 语言 `x86:LE:32:default:borlanddelphi`。REA 的一次全量 `analyze` 在 330 秒启动截止时间内返回 `provider_timeout`；随后改用本机 `analyzeHeadless` 的单文件有界分析保存中间工程，并对重点函数做了受限反编译。当前得到的是部分函数级证据，不是完整调用图或完整 Delphi 源码恢复。

REA Windows 原生 UI provider 仍不支持 Windows；Windows 实窗证据应使用 Codex Computer Use。静态资源名称不能代替截图、控件状态或实际用户操作证据。

同一安装目录内的 `BCompare.chm` 也作为 L0 功能契约读取：SHA-256 为 `758a1034a631089f239ee64a18553c75c40888e996c9a9e152b232ff668543b5`，与本报告目标 `BCompare.exe` 同包。CHM 能说明产品公开的菜单、工作流、格式和设置语义，但仍是文档声明，不能代替本机每条运行路径的成功证据。

## 3. 原生程序与资源架构

### 3.1 PE、Delphi/VCL 和 DPI

主程序 manifest 和 PE 头显示：

- `asInvoker`，默认用户权限运行。
- Common Controls v6，使用系统主题控件基础。
- `dpiAware=true`，由程序自行处理 DPI 缩放。
- PE32/x86，ImageBase `0x00400000`。
- `.text`、`.itext`、`.idata`、`.didata`、`.tls`、`.rsrc` 等 section 组合符合 Delphi 原生程序特征。
- 资源中存在 `TPF0`、`TUiActionList`、`TUiAction`、`T*Dialog`、`T*Frame`、`T*ViewFrame` 等 Delphi/VCL 资源线索。

### 3.2 资源目录

REA 完整扫描了 1203 个资源目录项和 596 个资源，其中包括：

- 287 个字符串块。
- 204 个 RCDATA。
- 38 个 bitmap。
- 20 个 icon。
- 14 个 icon group。
- 14 个 cursor group。
- 1 个 version resource。
- 1 个 manifest。

资源中的图像变体包括：

- `TBCIMAGES`
- `TBCIMAGES_125`
- `TBCIMAGES_150`
- `TBCIMAGES_200`

这可以直接支持一个 UI 观察：Beyond Compare 从发布资源层就准备了 125%、150%、200% 的图像变体，DPI 不是事后把 100% 图标简单拉伸的附加功能。

### 3.3 动作、窗体和页面分层

RCDATA 名称按工作流分组，能看到以下结构：

- 公共/主窗口：`TBASEACTIONS`、`THOMEACTIONS`、`TSESSIONACTIONS`、`TSESSIONFRAME`、`TSESSIONVIEWFRAME`、`TWORKSPACEMANAGERDIALOG`。
- Text：`TTEXTACTIONS`、`TTEXTVIEWFRAME`、`TTEXTREPORTDIALOG`、`TTEXTSESSIONALIGNMENTFRAME`、`TTEXTSESSIONIMPORTANCEFRAME`、`TTEXTSESSIONREPLACEMENTSFRAME`。
- Folder：`TDIRACTIONS`、`TDIRVIEWFRAME`、`TDIRSESSIONCOMPARISONFRAME`、`TDIRSESSIONHANDLINGFRAME`、`TDIRSESSIONNAMEFILTERFRAME`、`TDIRSESSIONOTHERFILTERSFRAME`。
- Folder Sync：`TDIRSYNCACTIONS`、`TDIRSYNCVIEWFRAME`、`TDIRSYNCSESSIONOPSFRAME`、`TDIRSYNCSESSIONHANDLINGFRAME`。
- Hex：`THEXACTIONS`、`THEXVIEWFRAME`、`THEXSESSIONFRAME`、`THEXLAYOUTDIALOG`。
- Table/Data：`TDATAACTIONS`、`TDATAVIEWFRAME`、`TDATASESSIONFRAME`、`TDATACOLHANDLINGDIALOG`、`TDATACOLINSERTDIALOG`、`TDATAFORMATTYPEFRAME`、`TDATAFORMATREGIONALFRAME`、`TDATAFORMATCONVERSIONFRAME`。
- Picture：`TPIXACTIONS`、`TPIXVIEWFRAME`、`TPIXSESSIONREPLACEMENTSFRAME`、`TPIXFULLSCREENDIALOG`。
- MP3/Media：`TMP3ACTIONS`、`TMP3VIEWFRAME`、`TMP3REPORTDIALOG`。
- Registry：`TREGACTIONS`、`TREGVIEWFRAME`、`TREGFINDFRAME`、`TREGVALDIALOG`、`TREGREPORTDIALOG`。
- Version/PE：`TVERACTIONS`、`TVERVIEWFRAME`、`TVERREPORTDIALOG`。
- 报告：`TREPORTDIALOG`、`TREPORTPREVIEWDIALOG`、`TREPORTSETUPDIALOG`、各工作流的 `*REPORTDIALOG`。
- 文件操作：复制、移动、删除、重命名、新建目录、替换确认、同步、取消等 `TOP*` 对话框资源。

这说明 Beyond Compare 的结构不是一个所有页面共用同一套按钮的“大比较页面”，而是：

```text
公共 Shell / Session
        ↓
当前工作流的 ActionList
        ↓
当前工作流的 ViewFrame / SessionFrame
        ↓
当前工作流的规则、报告、操作和状态对话框
```

这条结构是后续 Compare UI 对标最重要的参考。

### 3.4 受限 Ghidra 函数级证据

函数级证据来自本机保存的 Ghidra 工程和定向反编译输出：

- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_selected.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_more.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_bc.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\bcompare-analyzed-facts.tsv`
- `C:\Users\30643\AppData\Local\Temp\bcomp-ghidra-entry-20261018\headless.out`
- `C:\Users\30643\AppData\Local\Temp\bcomp-ghidra-helpers-20261018\headless.out`

有界自动分析在单文件 240 秒上限内保存了 `38,235` 个函数、`22,229` 条定义字符串和 `17,395` 条引用；全量分析在上限处停止，但 post-script 成功保存了这些中间结果。对重点函数的反编译事实如下，地址是 PE ImageBase `0x00400000` 下的 image VA：

| Ghidra 函数 | 单元/大小线索 | 反编译观察 | 对 Compare 重写的意义 |
|---|---|---|---|
| `FUN_008a7170` | `UiEditorWindow.pas`，470 bytes | 以 index 定位/装载行对象；做边界断言，走缓存命中/未命中路径，调用多个行数据 helper | Text 行模型不是简单 `QTextEdit` 文本替换，需要稳定的行对象/缓存边界 |
| `FUN_008aa608` | `UiEditorWindow.pas`，1296 bytes | 处理 line/column 定位，更新对齐/差异范围、selection/marker 和重绘状态 | Next/Goto/选择与差异范围更新属于同一个状态转移 |
| `FUN_008b0f44` | `UiEditorWindow.pas`，899 bytes | 插入/删除 delta 同时维护总行数、当前行、anchor 和 difference offset，并触发映射/渲染 | 编辑后差异位置不能只靠重新设置光标，必须同步更新锚点和差异映射 |
| `FUN_008c8b38` | `UiGrid.pas`，1142 bytes | 28 个 action 分支处理滚动、行列导航、Home/End/Page、选择和 busy guard | Grid 命令应有统一 action dispatcher，并在任务忙时锁定交互 |
| `FUN_008cfb80` | `UiHexEditor.pas`，774 bytes | 修改 byte offset、可见行和 selection 后，统一刷新 Hex、ASCII 和滚动状态 | Hex 的偏移、选区、可见窗口和双视图必须原子更新 |
| `FUN_00a4fbb8` | `TextFiltered.pas`，638 bytes | 插入/删除过滤行，计算实际/重要行数，维护 filtered-to-source 映射和总数 | Text 的 All/Diffs/Same/Unimportant 过滤需要独立映射层 |
| `FUN_00a52fa4` | `TextOutput.pas`，1286 bytes | 构造输出行的 status/index 数组，递归处理多段，区分 insert/delete 并维护输出游标 | 差异正文应先生成带状态的结果模型，再由 View 渲染 |
| `FUN_0137cc04` | `ViewText.pas` 附近，1137 bytes | 循环四个 side，按差异范围和类别更新各侧控件及颜色/状态，最后刷新 | 多栏/双栏视图可以共享差异分类，但每侧显示状态要独立落位 |
| `FUN_0137f1c8` | `ViewText.pas` 附近，464 bytes | 按差异类别设置 `0x8..0x400` bitmask，区分 left/right/orphan/important/ignored/binary | “全部/差异/相同/次要”是结构化 bitmask 过滤，不是单一 bool |
| `FUN_00db17a0` | `ViewHome.pas` 附近，1505 bytes | 解析命令/会话入口，创建或复用 Home 子控件，恢复 active session | Home、Session 和工作流入口是状态机，不应由页面按钮各自拼装 |
| `FUN_00dfdff8` | `BcSession.pas`，719 bytes | 解析 `TSessionFolder`、`Value` 字段，处理父/子 session 路径、silent 和 fallback 分支 | Session 设置有层级作用域；Compare 应保持 typed session/父子恢复边界 |

这些函数的 Ghidra 名称仍是 `FUN_*`，不能把嵌入的 Delphi 单元路径改写成“已经恢复了原方法名”。单元名、行号和字段名是反编译中出现的高置信线索；四个 side 的具体业务含义、资源表调用者和完整 VMT 关系仍需结合更多运行时证据。

原始输出中的可复核位置包括：`decomp_selected.out` 的 `008a7170`、`008aa608`、`008b0f44`、`008c8b38`、`008cfb80`、`00db17a0`、`00dfdff8` 和 `0137f1c8` 段，以及 `decomp_more.out` 的 `00a4fbb8`、`00a52fa4`、`0137cc04` 和 `00db17a0` 段；`decomp_bc.out` 包含命令状态、规则/编码、Session tree 和偏好加载函数。

同一轮还对安装包内的独立 launcher 做了分开分析。`BComp.exe` 的版本资源是 4.1.0.0，不能把它的地址当成 4.1.9 主程序地址；但它的入口契约可以与本机 CLI 运行矩阵交叉验证：

- `0x00414040`：解析命令行；帮助/版本条件打开 `BCompare.chm::/Command_Line_Reference.html`；正常路径创建隐藏的 `Beyond Compare Waiter (BComp)` 窗口，启动 BCompare，运行 `MsgWaitForMultipleObjects`/消息泵，等待子进程并返回 exit code。
- `0x00413018`：在 Unicode/ANSI 两条路径调用 `CreateProcessW/A`，使用隐藏窗口的 `STARTUPINFO`，把子进程/线程句柄交给入口函数。
- `0x00413e50`：定位安装目录并用 `ShellExecuteA` 打开随包命令行帮助。

命令状态和设置也取得了重点函数级证据：`FUN_00de59a4` 按 `DropDown/Favorites/Toggles` 分类更新 Action 的 enabled/visible 状态；`FUN_00deb338` 读取 Rules/Specs、左右编码覆盖和 AlignQuick；`FUN_00dece2c` 递归加载 `TSessionFolder`、`Items` 和 `Locked`；`FUN_00def7bc` 读取 `TBcPrefs` 的缓冲区大小、比较优先级、EscClose、NewTabNext、CloseTabCanCloseWindow、HideSingleTabBar、ShowCaptions 等设置。它们支撑“命令状态、比较规则、会话树和舒适性设置是同一状态模型”的判断，但仍不是原始 Pascal 源码。

## 4. 为什么 Beyond Compare 的 UI 感觉舒服

“舒服”不是单个颜色或图标造成的，而是多个层级同时稳定。

### 4.1 用户先看到任务，不先看到实现细节

产品把工作流命名成 Text Compare、Folder Compare、Hex Compare、Table Compare、Picture Compare、Registry Compare、Version Compare 等用户任务。用户先选择“我要比较什么”，再进入该类型自己的规则和命令。

Compare 后续应继续保持：

- 新建会话按工作流类型分组。
- 页面标题、路径区、主要命令和正文类型保持一致。
- 不把不同查看器的特有设置塞进一个万能设置页。
- 不用对象名或内部页面类名作为用户可见概念。

### 4.2 外壳稳定，正文随工作流变化

从 `TSESSIONFRAME`、`TSESSIONVIEWFRAME` 和各类 `T*VIEWFRAME` 可以推断出稳定外壳与工作流正文之间有明确边界：

1. 主窗口和会话层承载公共状态。
2. 当前查看器承载专属正文和专属命令。
3. 规则、报告和操作对话框从当前查看器继续展开。

这会让用户在 Text、Folder、Hex、Table 之间切换时仍然知道路径区、差异区、状态区大致在哪里，同时不会看到一套与当前任务无关的按钮。

### 4.3 高频动作总是接近正文

资源中重复出现的动作和字符串包括：

- Next Difference
- Previous Difference
- Show All
- Show Differences
- Show Same
- Swap Sides
- Refresh
- Find
- Report
- Copy/Take Left/Take Right
- Merge Left/Merge Right/Merge Center

这些动作与比较正文直接相关，适合放在当前工作流的命令栏、菜单和快捷键中。低频操作如配置文件格式、Profile、导入导出设置和高级过滤则继续放入菜单、设置或对话框。

### 4.4 左右对称降低学习成本

Text、Hex、Picture、Registry 和 Version 的资源命名都围绕左右输入、交换、采用左侧/右侧和差异导航展开。用户可以把“左边”和“右边”当作稳定的空间概念。

Compare 后续需要保持：

- 左侧输入永远落到左侧，右侧输入永远落到右侧。
- 单侧输入不偷偷覆盖另一侧。
- Swap Sides 不改变比较规则和会话身份，只交换输入角色。
- 复制、采用、合并动作明确显示作用方向。

### 4.5 状态反馈靠近任务结果

资源中可以看到复制、移动、删除、同步、合并、报告、取消、重试、操作进度和失败对话框。用户能知道：

- 当前是否正在比较。
- 当前是否正在执行文件操作。
- 当前任务是否已完成。
- 是否存在差异、冲突或可合并项。
- 是否已经写入输出文件。
- 失败后能否重试。

Compare 对标时必须把状态、进度、取消、失败和恢复当作工作流的一部分，不能只做“按钮点击后正文变色”。

### 4.6 复杂设置采用渐进展开

资源中出现了：

- `TPROGOPTIONSDIALOG`
- `TOPTIONSFRAME`
- `TFILEFORMATMANAGERDIALOG`
- `TWORKSPACEMANAGERDIALOG`
- `TPROFILEMANAGERDIALOG`
- `TFILESESSIONFORMATSFRAME`
- `TTEXTSESSIONALIGNMENTFRAME`
- `TTEXTSESSIONIMPORTANCEFRAME`
- `TDIRSESSIONCOMPARISONFRAME`
- `TDIRSESSIONHANDLINGFRAME`

这些名称说明设置被拆为多个对象和作用域，而不是一次显示所有开关。Compare 后续应区分：

- 当前视图临时设置。
- 当前类型新会话默认值。
- Folder 子会话继承设置。
- 全局启动、标签页、主题、工具栏和快捷键设置。

### 4.7 DPI、主题和本地化属于产品结构

125/150/200 图像资源、Common Controls v6、`dpiAware=true`、独立 `BCompare.tr` 翻译模块共同说明：

- 高 DPI 是资源、布局、字体和交互的整体问题。
- 本地化不是把英文字符串临时替换成中文。
- 用户可见提示必须保持统一语言、长度和上下文。
- 图标、按钮和正文需要在 100%/150%/200% 下分别验证。

### 4.8 本机实窗观察：同一外壳承载不同比较类型

本轮用本机 Beyond Compare 4.1.9.21719 启动并观察了 Home、Text Compare、Folder Compare 和 Hex Compare。实窗证据属于 L3；它能证明当前安装包的窗口标题、菜单、命令顺序、路径区和正文层级，不能替代所有 DPI 档位、辅助功能和每种格式的完整验收。

- **Home**：标题为“主页 - Beyond Compare”。顶端只有“会话/视图/工具/帮助”，左侧是会话导航树，右侧保留大面积留白和“文件夹比较/文件夹合并/文件夹同步”三个大入口，并有拖放提示。空态先给任务选择，避免把所有设置和低频功能铺满首屏。
- **Text Compare**：标题包含左右文件和“文本比较(T)”。菜单下面是一行命令栏，实测可见“主页、会话、全部、差别、相同、上下文、次要、规则、格式、复制、编辑、下一段、上一个、交换、重载”。再下方是左右路径编辑框、时间/大小/格式信息行、左右同步滚动正文和中间复制沟槽。差异同时使用行背景、字色、空位和方向箭头表达。
- **Folder Compare**：外壳和路径区保持一致，只替换为“全部/差别/相同/结构/次要/规则/复制/展开/折叠/选择/文件/刷新/交换/停止”等动作；正文为左右文件列表，列出名称/大小/已修改，左右独有项保留空位对齐。
- **Hex Compare**：菜单、路径和元数据层级不变，正文替换成偏移、十六进制和 ASCII 三段；当前字节与差异字节有独立视觉状态，学习成本来自同一外壳而不是重新学习一套导航。

本机观察到的窗口尺寸约为 1450×775；四张可复核的临时实窗材料位于 `C:\Users\30643\AppData\Local\Temp\beyondcompare_ui_captures_20261018\home.png`、`text.png`、`folder.png` 和 `hex.png`，批量脚本为 `C:\Users\30643\AppData\Local\Temp\capture_bcompare_variants.ps1`。这些 PNG 的尺寸还受到 PrintWindow、MoveWindow 和当前 DPI 环境影响，不能据此断言默认 pane 比例。REA Windows 原生 UI provider 不可用，因此像素级结论仍应通过 Computer Use 或本机实窗脚本逐页补证。

从这些窗口可以迁移到 Compare 的原则：固定“菜单 → 单行高频命令 → 左右路径/元数据 → 正文 → 状态”的骨架；比较类型只注册自己的动作和正文；左右输入、缺失侧空位、差异导航和交换动作保持相同空间语义；停止/取消与长任务状态放在任务层，不用模态对话框遮住正文；差异至少同时使用背景、字色、空位或方向线索，不能只靠红绿色。

设置也应有明确作用域。当前资源和状态文件出现 Startup、Tabs、Colors and Fonts、Text Editing、Next Difference、File Operations、Archive Types、Toolbar/Shortcut/Menu、Open With、Tweaks、Session Settings、Workspace 和 MRU 线索；Compare 后续应区分“当前视图”“新会话默认”和“父 Folder 会话继承”，不能把一次性视图设置意外写成全局设置。

## 5. 全比较功能矩阵

以下矩阵按“输入 → 规则/比较 → 结果操作 → 报告/持久化 → 证据边界”整理。每一项都应区分三种标签：`静态已观察`（REA 资源/字符串/同目录组件，证明编译或配置线索存在）、`本机入口已验证`（viewer probe 标题、BComp 退出码或脚本输出）和 `行为未验证`（具体算法、格式边界、许可证/配置开关、运行时加载顺序）。REA 资源是 L1，BComp 命令和文件输出是 L2，当前 Compare 状态必须另外以源码、测试、实窗和正式发布证据复核。

### 5.0 本机 `/fv` 视图入口路由

为避免把资源字符串误写成运行事实，本轮还用 `BComp.com`/GUI 入口做了最小夹具探针。下表的“标题确认”只证明 4.1.9 能把输入路由到对应视图；它不证明该视图已经完成合法文件解析、完整比较、编辑、报告或大文件验收。

| `/fv` 视图 | 本机标题/路由观察 | 当前证据边界 |
|---|---|---|
| Text Compare | `文本比较(T)` | 入口与 CLI 退出码已实测；完整规则/编码/超大文本未逐项验收 |
| Text Merge | `文本合并(E)` | 入口及三方合并探针已实测；选择级合并规则仍需验证 |
| Table Compare | `表格比较(B)` | CSV 入口已实测；全部列类型、XLSX、多 Sheet 未逐项验收 |
| Hex Compare | `16 进制比较(H)` | 入口已实测；编辑、格式和大文件视图未逐项验收 |
| MP3 Compare | `MP3 比较` | 路由已实测；探针不是合法 MP3，不能证明标签解析成功 |
| Picture Compare | 非法/极小 PNG 进入“快速比较”路径 | 只证明入口解析和错误处理线索，不证明有效图片比较成功 |
| Registry Compare | `注册表比较(R)` | `.reg`/注册表入口已实测；在线 hive 和编辑未验收 |
| Version Compare | `版本比较(V)` | PE 版本入口已实测；完整字段和规则未逐项验收 |
| Folder Compare | `文件夹比较(F)` | 实窗标题已确认；`/qc` 目录输入返回 100，不能当作 Folder View 成功证据 |
| Folder Merge | `文件夹合并(L)` | 入口已实测；三方目录高级规则未逐项验收 |
| Folder Sync | `文件夹同步(O)` | 入口已实测；冲突、时间和恢复规则未逐项验收 |
| Text Edit | `文本编辑(D)` | 入口已实测；编辑、撤销/重做和保存语义未系统测试 |
| Text Patch | `文本补丁(A)` | 入口已实测；补丁应用、失败恢复和报告未系统测试 |

探针脚本曾因 GUI 子进程句柄在 PowerShell 调用窗口内超时，但 JSON 已写出，随后已确认 `BCompare`/`BComp` 残留进程为 0。因此上述标题可以作为“本机入口路由实测”，不能写成“完整功能通过”。

### 5.0.1 同版本官方帮助给出的功能契约

为覆盖“资源里出现了什么”和“产品对用户承诺了什么”之间的差距，本轮用 `hh.exe -decompile` 只读解包同目录 `BCompare.chm`，汇总材料位于：

- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\chm_extract\`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\chm_selected.txt`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\chm_commands.txt`

CHM 对各工作流的公开契约可以归纳为：

- **Text Compare**：双栏或上下布局、同步滚动、重要/不重要差异、缩略图、Text/Hex/Alignment Details、对齐/隔离/替换、编辑、查找替换、Goto、书签、空白/行号/语法/网页视图、父目录比较和报告。
- **Text Merge**：二/三源窗口和可编辑输出，Take Left/Center/Right、冲突导航、Favor Left/Right、忽略相同变化、显示 Changes/Conflicts/Mergeable/Unchanged、统计和保存输出。
- **Text Edit / Text Patch**：单窗编辑和撤销语义；从 patch 文件重建比较，`Apply Patch`，并保留查找、书签、空白/行号、Text/Hex/Alignment Details 及左右/上下布局。
- **Folder Compare**：Explorer 式双树、子目录递归、硬盘/网络/远程/归档/快照等价输入；打开/关闭子目录、基准和对齐、Quick Compare、复制/移动/删除/重命名/属性/Touch/排除/新建目录/刷新、Source Control 动作和报告。
- **Folder Sync / Merge**：同步提供 Leave Alone、双向复制、按项 Delete Left/Delete Right、Run Sync、冲突导航、日志和 Legend；Folder Merge 支持二/三目录和独立输出。这里的 Delete Left/Delete Right 是独立操作命令，不能误读成默认自动双向删除策略。
- **Folder 过滤**：All、Differences、Same、No Orphans、Diff-No-Orphans、Orphans、Left/Right Newer+Orphans、None，以及 Always Show Folders、Files Only、Ignore Folder Structure、Ignore Unimportant、Suppress Filters；过滤状态可持久化，锁定会话后应保持稳定。
- **Table/Data**：网格逐 cell 比较，显示列可重排，按 key 对齐，支持默认排序或保持未排序对齐；报告和显示过滤属于同一工作流模型。
- **Hex/Binary**：Current Byte Address、little/big endian 值、offset/layout、编辑、复制、查找替换和报告；可双栏或上下显示。
- **Picture**：Tolerance、Mismatch Range、Blend、自动缩放、旋转/翻转/重置偏移、差异混合、全屏和缩放；默认 GIF/ICO/JPEG/PNG/TIFF/BMP，PDF/RAW/PSD 等依赖额外 codec。
- **Registry**：live registry、网络 registry 和 `.reg`；按 key/value 排序对齐，区分差异与 orphan，可编辑、复制、删除、重命名、新增 key/value、修改 type/data、导出，并可切换 Text/Hex details。
- **Version/PE 与 MP3/Media**：版本字段、Session 保存/锁定/清除/交换/重载/重比较/报告、Open With、Next/Previous、All/Differences/Same 和 Ignore Unimportant；MP3 额外提供 Play/Play Both，Version 提供字段报告。
- **Archive/File Formats**：归档显示为 Folder，双击展开并比较/复制/重命名；CHM 列出 7z、bz/bz2、tbz/tbz2、tar、chm、deb、gz、cab、rar、rpm、zip/zipx/jar/ear/war/bcpkg 等，另可通过插件扩展 ISO/MSI。这个列表是官方声明，必须逐格式验证加载、嵌套、读写和密码边界。
- **公共 Shell、会话和报告**：New Session/New Tab/New Window、Open/Load/Manage/Save Workspace、Close Tab/Exit、Options、File Formats、Profiles、Source Control、Import/Export/Factory Defaults、Snapshot、Edit Text、View Patch；报告可输出到打印机、剪贴板或文件，支持 side-by-side/interleaved/patch/XML。
- **设置作用域**：CHM 明确区分当前 view only、session defaults、child pair 和 parent 下所有文件；File Formats 决定 view 类型、转换、grammar、tab stops、line weights，规则和文件格式还区分全局、当前 view、Folder child 层级。

这些 CHM 条目是同版本的用户契约，优先级高于孤立资源字符串；但仍不能把“文档中有命令”直接写成“本机已成功执行”。

### 5.1 Text Compare

**观察到的能力线索：**

- `TTEXTACTIONS`
- `TTEXTVIEWFRAME`
- `TTEXTFINDINFILESDIALOG`
- `TTEXTGOTODIALOG`
- `TTEXTFORMATGRAMMARFRAME`
- `TTEXTFORMATCONVERSIONFRAME`
- `TTEXTFORMATMISCFRAME`
- `TTEXTSESSIONALIGNMENTFRAME`
- `TTEXTSESSIONIMPORTANCEFRAME`
- `TTEXTSESSIONREPLACEMENTSFRAME`
- `TTEXTREPORTDIALOG`

**功能模型：**

| 阶段 | 对标功能 |
|---|---|
| 输入 | 两个文本文件、命令行、Shell Extension、会话恢复 |
| 格式 | 编码、换行、语法/Grammar、转换、替换、重要性/Minor 差异 |
| 比较 | 行级差异、字符级差异、对齐、相同/差异/上下文过滤 |
| 导航 | Next/Previous Difference、Find、Goto、差异概览 |
| 编辑/合并 | 行内编辑、采用左侧/右侧、复制差异、Text Merge 输出 |
| 报告 | Text Report、预览、保存、打印/浏览器输出线索 |
| 持久化 | Session、Workspace、格式设置、最近输入 |
| 失败 | 编码错误、格式转换错误、文件占用、取消、重试 |

### 5.2 Text Edit、Text Merge、Text Patch

资源和字符串可以确认 Text 编辑/合并相关路径：

- `Merge left`
- `Merge right`
- `Merge center`
- `Merge output`
- `TSESSIONSAVEASDIALOG`
- `TOPMERGEDIALOG`
- `TTEXTSESSIONALIGNMENTFRAME`

Text Merge 应作为三方输入和独立输出工作流分析，不能用普通两栏 Text Compare 改名代替。`Text Patch` 的本机入口标题“文本补丁(A)”已经实测，但补丁应用、冲突、失败恢复和报告语义仍未完成系统验证；资源/标题证据不能升级为完整功能通过。

### 5.3 Folder Compare

**资源证据：**

- `TDIRACTIONS`
- `TDIRVIEWFRAME`
- `TDIRBASEVIEWFRAME`
- `TDIRSESSIONCOMPARISONFRAME`
- `TDIRSESSIONHANDLINGFRAME`
- `TDIRSESSIONMISCFRAME`
- `TDIRSESSIONNAMEFILTERFRAME`
- `TDIRSESSIONOTHERFILTERSFRAME`
- `TDIRFINDDIALOG`
- `TDIRLEGENDDIALOG`
- `TDIRREPORTDIALOG`

**功能模型：**

- 左右目录树和递归层级。
- 文件名、大小、时间、内容和属性规则。
- Name Filter、Other Filters、Legend。
- All/Diffs/Same/Uncompared 过滤。
- 文件夹展开、折叠、定位和差异导航。
- 文件复制、移动、删除、重命名、新建目录。
- 操作预览、确认、进度、取消、失败、重试和日志。
- Folder Report、CSV/HTML/其他报告边界需要按 4.1.9 实测。

### 5.4 Folder Sync

**资源证据：**

- `TDIRSYNCACTIONS`
- `TDIRSYNCVIEWFRAME`
- `TDIRSYNCSESSIONOPSFRAME`
- `TDIRSYNCSESSIONHANDLINGFRAME`
- `TOPSYNCDIALOG`

**功能模型：**

- 双向同步。
- 单向镜像。
- 按时间、大小、内容和方向生成操作计划。
- 复制/删除/移动/冲突处理。
- 预览后确认执行。
- 操作队列、取消、失败恢复和结果日志。

Compare 当前 Folder Sync 仍属于现有 Folder 工作流中的部分能力，后续应继续保留现有的预览、确认、原子操作和恢复边界。

### 5.5 Folder Merge

资源和字符串出现 `Folder Merge`、合并文件夹变化、独立输出目录以及冲突处理线索。应单独验证：

- 左/基准/右三方目录输入。
- 新增、删除、修改、冲突和可合并分类。
- 冲突选择、输出目录、预览和确认。
- 独立操作记录和失败恢复。

当前 Compare 已有 Folder Merge 方向，但后续仍需按独立工作流验收，不能用 Folder Sync 的双向规则覆盖三方语义。

### 5.6 Hex/Binary Compare

**资源证据：**

- `THEXACTIONS`
- `THEXVIEWFRAME`
- `THEXSESSIONFRAME`
- `THEXFINDFRAME`
- `THEXGOTODIALOG`
- `THEXLAYOUTDIALOG`
- `THEXREPORTDIALOG`

**功能模型：**

- 二进制文件输入和格式识别。
- 十六进制/ASCII 双视图。
- 64 位偏移和定位。
- 字节级差异、差异导航和视图布局。
- 查找、Goto、编辑、替换、复制差异。
- 报告和输出边界。
- 大文件有界读取、进度、取消和差异结果限制。

BComp.com 实测退出码：二进制相同为 `1`，二进制差异为 `11`。这只证明 4.1.9 命令行矩阵，不等于 Compare 已经兼容该退出码。

### 5.7 Table/Data Compare

**资源证据：**

- `TDATAACTIONS`
- `TDATAVIEWFRAME`
- `TDATASESSIONFRAME`
- `TDATACOLHANDLINGDIALOG`
- `TDATACOLINSERTDIALOG`
- `TDATASHOWCOLSDIALOG`
- `TDATAFORMATTYPEFRAME`
- `TDATAFORMATREGIONALFRAME`
- `TDATAFORMATCONVERSIONFRAME`
- `TDATAGOTODIALOG`
- `TDATAREPORTDIALOG`

**功能模型：**

- CSV、TSV、分隔格式和其他列式文本。
- 列插入、删除、隐藏、显示和重排。
- 关键列/复合键。
- 数值、日期、区域和类型转换。
- 容差和格式规则。
- 行/列导航、排序、报告和会话设置。
- Excel/HTML 等外部格式需要按当前版本实际边界逐项确认。

当前 Compare 已有 CSV/TSV 和受限 XLSX 能力；XLSX 64 MiB 包上限、1,000,000 单元格上限、公式/合并单元格拒绝边界必须继续保留。

### 5.8 Picture Compare

**资源证据：**

- `TPIXACTIONS`
- `TPIXVIEWFRAME`
- `TPIXFULLSCREENDIALOG`
- `TPIXREPLACEMENTITEMDIALOG`
- `TPIXSESSIONREPLACEMENTSFRAME`
- `TPIXREPORTDIALOG`

**功能模型：**

- 多格式图片输入。
- 左图、右图、差异图和叠加视图。
- 缩放、旋转、翻转、适应窗口。
- RGB/颜色差异和替换颜色。
- 全屏查看、像素/区域定位线索。
- 报告和差异图输出。

当前 Compare 已有图片比较、变换和 RGB 容差；鼠标像素详情、替换颜色等差距需单独验证。

本机 Picture 探针使用的是非法或极小 PNG，最终进入“快速比较”路径。因此这里的“当前 Compare 已有图片比较”只来自当前项目源码/历史测试边界，不能用该探针证明 Beyond 的有效图像解码或像素差异成功。

### 5.9 Registry Compare

**资源证据：**

- `TREGACTIONS`
- `TREGVIEWFRAME`
- `TREGBROWSEDIALOG`
- `TREGFINDFRAME`
- `TREGVALDIALOG`
- `TREGREPORTDIALOG`

**功能模型：**

- Registry dump 或注册表数据输入。
- Root、Key、Value 层级。
- 查找、定位、值详情和结果报告。
- 左右差异、相同项、独有项和类型差异。

当前 Compare 的 `.reg` 文件比较属于已验证范围；本地/远程 hive、递归树、在线编辑仍需要单独的功能证据，不能因为 Beyond 有 `Registry Compare` 就自动扩大本地项目范围。

### 5.10 Version/PE Compare

**资源证据：**

- `TVERACTIONS`
- `TVERVIEWFRAME`
- `TVERREPORTDIALOG`
- 字符串 `Version Compare`、`Compares executable version information.`

**功能模型：**

- EXE/DLL 版本资源输入。
- Product/File version、Company、Description、Copyright 等属性。
- 属性树比较、版本导航和报告。

当前 Compare 已有 PE 版本元数据工作流，但完整属性树和规则深度仍需复核。

### 5.11 MP3/Media Compare

**资源证据：**

- `TMP3ACTIONS`
- `TMP3VIEWFRAME`
- `TMP3REPORTDIALOG`
- 字符串 `MP3 Compare`、`Visually compare MP3 files to find differences.`

**功能模型：**

- MP3 标签、媒体元数据和同步字段。
- 标签差异、报告、导航和刷新。
- 其他媒体格式的实际支持范围需要根据当前 4.1.9 文件格式资源和运行时输入矩阵确认。

当前 Compare 已有 MP3/FLAC/MP4/OGG/Opus 等标签型工作流，但 AAC 和播放控制仍属于差距项。

### 5.12 Archive/File Formats

**资源证据：**

- `BCFILEFORMATS`
- `TFILEFORMATFRAME`
- `TFILEFORMATGENERALFRAME`
- `TFILEFORMATCONVERSIONFRAME`
- `TFILEFORMATMANAGERDIALOG`
- `TFILESESSIONFORMATSFRAME`
- `7z.dll`
- 归档字符串：7z、zip、tar、gz、bz2、rar、cab、iso、wim、xar、squashfs、chm、dmg、vhd 等。

**功能模型：**

- 文件扩展名到比较类型的匹配。
- 文件格式、编码、转换和外部工具。
- 归档展开、归档内文件浏览和递归比较。
- 密码/加密归档线索。
- Archive Types 可配置。

当前 Compare 的 ZIP/ZIP64 能力是中央目录只读比较，资源限额和不修改归档边界必须保留。Beyond 的完整 7z/rar/tar/iso/wim 等能力只能作为长期差距，不能用静态字符串写成已实现。

### 5.13 Reports、File Operations 和任务状态

资源中有公共报告和操作资源：

- `TREPORTDIALOG`
- `TREPORTPREVIEWDIALOG`
- `TREPORTSETUPDIALOG`
- `TOPCOPYDIALOG`
- `TOPCOPYTODIALOG`
- `TOPCOPYTOOUTPUTDIALOG`
- `TOPDELETEDIALOG`
- `TOPMOVEDIALOG`
- `TOPMOVETODIALOG`
- `TOPRENAMEDIALOG`
- `TOPSYNCDIALOG`
- `TOPCONFIRMREPLACEFILEDIALOG`
- `TJOBSCANCELDIALOG`
- `TDIRREPORTDIALOG`
- `TTEXTREPORTDIALOG`
- `THEXREPORTDIALOG`
- `TPIXREPORTDIALOG`
- `TREGREPORTDIALOG`
- `TVERREPORTDIALOG`

这说明报告和文件操作是横切平台，而不是某一个页面临时附加的按钮。后续 Compare 需要统一：

- 操作前预览。
- 替换/删除/覆盖确认。
- 任务进度、剩余时间、速度和结果数。
- 取消、失败、重试和恢复日志。
- 报告范围、保存位置和输出格式。

### 5.14 Profile、VFS、Source Control 和远程能力

资源还发现了以下远程和配置线索：

- `TPROFILEMANAGERDIALOG`
- `TPROFILEFRAME`
- `TPROFILEBROWSEREMOTEFRAME`
- `TVFSFTP*`
- `TVFSSFTP*`
- `TVFSHTTPLOGINDIALOG`
- `TVFSAMAZONS3LOGINDIALOG`
- `TVFSDROPBOXPROFILEGENERALFRAME`
- `TVFSONEDRIVEPROFILEGENERALFRAME`
- `TVFSWEBDAVPROFILEGENERALFRAME`
- `TVFSSVNLOGIN...`
- `TSCCCHOOSEPROVIDERDIALOG`
- `TSCCOPDIALOG`
- `TSOURCECONTROLMANAGERDIALOG`

这些是当前目标版本编译入包的远程、VFS、FTP/SFTP、云存储和 Source Control 线索。BinaryFileComparer 当前产品范围明确以本地工作流为主，远程、FTP、SFTP、VFS 和版本控制属于后置范围；本轮文档记录它们作为 Beyond 的能力边界，不把它们变成当前实现目标。

## 6. BComp 命令行与合并语义

运行时矩阵保存在：

- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\bcomp_runtime_matrix.summary.json`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\official_command_line_reference.txt`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\viewer_probe\viewer_probe.json`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\matrix_results\`
- `C:\Users\30643\AppData\Local\Temp\beyondcompare_rea_runtime_20261018\matrix\`

实测结果：

| 场景 | 退出码 | 事实 |
|---|---:|---|
| 文本相同 `/qc` | 1 | Binary same |
| 文本规则差异 `/qc` | 12 | Similar |
| 二进制相同 `/qc` | 1 | Binary same |
| 二进制差异 `/qc` | 11 | Binary differences |
| 左/右路径不存在 | 100 | Error |
| 目录作为 `/qc` 输入 | 100 | 该入口不是 Folder View 成功路径 |
| 三方无冲突自动合并 | 0 | 写出 merge output |
| 冲突自动合并 | 101 | 不写 merge output |
| 冲突 `/force` | 14 | 写出冲突标记 |
| 脚本语法错误 | 106 | Script syntax error |
| 脚本加载失败 | 107 | Script failed to load |

`BComp.exe` 是 GUI launcher；`BComp.com` 是 console/batch 入口。后续如果 Compare 要做兼容层，应先定义一个有证据的兼容子集，不要把退出码表直接写成完整 Beyond 兼容。

## 7. 状态、会话和设置

状态文件实际观察到：

- `%APPDATA%\Scooter Software\Beyond Compare 4\BCState.xml`
- `%APPDATA%\Scooter Software\Beyond Compare 4\BCState.xml.bak`
- 本轮启动方式还在程序目录产生 `BCState.xml`/`.bak`

XML 节点记录了：

- 窗口几何。
- Home 展开状态。
- 更新检查状态。
- 文本比较 MRU 路径。
- MRU 字体。

资源和字符串还确认了：

- New Session。
- Close Tab。
- Close Other Tabs。
- Load Workspace。
- Manage Workspaces。
- Session Settings。
- Program Options。
- Startup。
- Tabs。
- Colors and Fonts。
- Toolbars, Shortcuts, Menus。
- File Operations。
- Archive Types。
- Open With。
- Tweaks。

后续 Compare 应把会话/工作区/设置作用域作为产品模型，而不是把状态散落在 QWidget 对象名或隐藏的页面分支中。

## 8. Compare 对标方向

### 8.1 已稳定部分继续保护

以下现有 Compare 语义不应因为 UI 对标回退：

- Binary/Hex 64 位偏移。
- 有界流式读取和结果分片。
- 长文件/短文件尾部差异和完整浏览。
- 取消 token、任务代数、迟到结果丢弃。
- Text 的 4 MiB 动态重比和 64 MiB 编辑边界。
- Table 外部排序和 XLSX/ZIP 资源上限。
- Folder Move/Delete 的源保护、预览、确认、回收站和恢复记录。
- Merge/Sync 的预览、确认、独立输出和恢复记录。
- 中文错误、取消、超限、失败和重试提示。
- 会话/工作区格式兼容和失败时不污染当前标签。

### 8.1.1 当前 Compare 的本地代码/测试底座

为了避免“Beyond 有该功能”被误写成“Compare 已经完成”，本轮只把当前仓库中能看到的代码和测试入口作为独立对照层。它们证明项目有对应的本地实现或验证入口，不自动证明零学习成本、完整规则或正式发布状态。

| 工作流 | 当前仓库可见底座 | 对标时仍需补的证据 |
|---|---|---|
| Text / Text Edit / Text Merge | `Source/src/textcomparer*`、`textedit*`、`textmerger*`、对应 `text_*_tests` 和报告测试 | A4 typed session、公共 Shell、规则深度、实窗零裁切和正式发布门禁 |
| Folder / Sync / Merge | `foldercomparer*`、`foldersync*`、`foldermerge*`、复制/操作/报告和 UI 测试 | Beyond 式过滤、预览、冲突恢复、三方语义和状态层级 |
| Binary / Hex | `binarysession*`、Binary/Hex view/report 代码及测试 | 统一 Hex 外壳、查找/布局/报告和大文件实窗证据 |
| Table / XLSX | `tablecomparer*`、`xlsx_table_adapter*`、Table/XLSX/report 测试 | key/typed/tolerance、排序、XLSX 多 Sheet 与资源上限的完整 UI 验收 |
| Picture / Archive / Version / Media / Registry | `image*`、`archive*`、`executable*`、`media*`、`registry*` 对应比较器、对话框和测试 | 格式矩阵、结构化结果、报告、错误恢复和各类型实窗证据 |
| CLI / Session / Workspace / Task | `commandline*`、`session_tests`、`workspace_tests`、`task_framework_tests`、`compare_window_ui_tests` | 兼容子集、会话恢复边界、任务取消/迟到结果和 clean-PATH 发布证据 |

仓库还明确把远程、FTP、SFTP、VFS 和 VCS 排除在当前本地产品范围之外。它们可以记录为 Beyond 的能力边界，但不能在本轮改造成 Compare 的隐含需求。

### 8.2 Shell 和交互优先级

**第一优先：公共 Shell 和任务结构**

- Home、Session、New Session、Close Tab、Workspace。
- 每类工作流自己的 ActionList。
- 路径区、文件信息、规则摘要、正文、概览、状态/进度。
- 左右对称、明确拖放侧别和输入来源。
- 运行、取消、完成、失败、重试、保存和关闭 dirty 状态。

**第二优先：高频比较动作**

- Next/Previous Difference。
- All/Diffs/Same/Context。
- Swap Sides。
- Find/Goto。
- Copy/Take Left/Take Right。
- Report。
- Refresh/Recompare。

**第三优先：类型深度**

- Text 规则、编码、换行、对齐、编辑、合并、书签和报告。
- Folder 规则、过滤、批量动作、Sync 和 Merge。
- Hex 格式、偏移、查找替换、大文件和报告。
- Table 列/键/容差/格式转换/XLSX。
- Picture 替换/像素/差异图。
- Registry/Version/Media 的结构化结果。
- Archive/File Formats 的受限扩展。

**第四优先：远程和外部生态**

- FTP/SFTP/WebDAV/云存储/VFS。
- Source Control。
- 完整第三方插件和远程 Profile。

这些不属于当前本地替代阶段的首要目标。

### 8.3 UI 实现契约和验收重点

后续如果开始改 Compare，建议把下面的项目作为首轮可审查契约，而不是直接追逐某一张截图的像素：

- **P0 公共 Shell**：菜单、单行高频命令、左右路径/元数据、正文和状态的层级固定；Text、Folder、Binary/Hex 只替换自己的 ActionList 和正文，不另起一套导航模型。
- **P0 输入对齐**：左右路径框和拖放目标使用各自唯一的对象语义；单侧拖放不能落错边；缺失侧保留空位，路径、时间/大小/格式信息和正文顶端保持同一纵向节奏。
- **P0 差异可读性**：背景、字色、中央沟槽/方向、空位和当前选择共同表达差异，不能只依赖红绿色；同/差/左独/右独/当前差异都要能截图复核。
- **P0 任务状态**：Queued、Running、Progress、Completed、Canceled、Failed、Retry 和 dirty 状态使用短中文反馈；停止/取消在任务层可达，不能用模态窗口遮住正文；关闭时保护未保存结果。
- **P0 会话身份**：标签标题包含比较类型和两侧摘要；新建空会话、加载保存会话、MRU 恢复和 Close Tab 的边界明确，不能因启动默认页误恢复旧输入。
- **P1 空态和设置**：Home 使用留白、拖放提示和少量大入口；设置标明当前视图、类型默认、父 Folder 子会话继承或全局作用域，Apply/OK/恢复默认必须有真实可验证行为。
- **P1 DPI、键盘和可达性**：100%/150%/200% 逐档检查图标、文字、路径、状态和命令栏；保留稳定助记键、可见焦点和左路径→右路径→命令→正文的 Tab 顺序，并用非颜色差异验证。
- **P1 证据记录**：每种工作流保存窗口尺寸、DPI、字体、命令顺序、几何、状态和 PNG/JSON 证据；PrintWindow 或离屏结果只能作为辅助，不能代替真实 Windows 实窗门禁。

## 9. 按现有 A0→A1→A2→A3→A4→A5→A6→F 阶段映射

不另造新的版本编号，沿用项目已经冻结的架构阶段线：

| 阶段 | Beyond 对标任务 |
|---|---|
| A0 | 研究证据、目标版本/hash、UI/功能矩阵、证据层分级 |
| A1 | Binary/Hex 输入边界、结果范围、窗口命令和路径落点不回退 |
| A2 | 取消 token、任务生命周期、关闭/切换/迟到结果行为不回退 |
| A3 | 结果查询、正文读取、差异导航和报告范围不回退 |
| A4 | Text 页面 typed session/task/result、公共 Shell、拖放和会话边界收口 |
| A5 | 构建边界、兼容路径清退、公共 Shell 所有权和旧路由清理 |
| A6 | 逐页 UI/交互验收：布局、DPI、键盘、焦点、状态、按钮、错误和持久化 |
| F | 按具体工作流做 Text/Folder/Table/Hex/Archive 等功能深度，并进入完整发布门禁 |

当前 A4 按项目状态标记为 `executing`，不能因为本报告完成就标记为 `implemented` 或 `released`。

## 10. 后续修改的建议顺序

### 回合 1：只收口研究和 UI 契约

- 建立每类工作流的 ActionList 和公共 Shell 所有权表。
- 固定 Session/Home/Tab/Workspace/Settings 语义。
- 固定路径区、正文、状态/进度和报告入口位置。
- 记录 760×520、1200×720、最大化及 Windows 100%/150%/200% 的真实窗口验收。

### 回合 2：Text 深度

- 编码、换行、Grammar、Importance、Alignment、Replacement。
- Text Edit、Text Merge、书签、过滤、差异导航和报告。
- 保留现有 4 MiB 动态重比、64 MiB 编辑、有界结果和中文错误边界。

### 回合 3：Folder Compare/Sync/Merge

- 规则、过滤、递归、批量文件操作。
- Sync 计划、镜像、双向更新、冲突和恢复。
- 三方 Folder Merge 的独立输出、预览和确认。

### 回合 4：Hex/Binary 深度

- File Formats、偏移、布局、查找替换、编辑、报告。
- 保留大文件有界读取和 A1/A2/A3 结果/取消契约。

### 回合 5：Table/Archive/PE/Registry/Media/Picture

- 每回合只收口一个格式族或一个明确的结构化结果模型。
- XLSX、ZIP、Archive 的资源上限和只读边界继续有效。

### 回合 6：CLI、Shell Extension、Profile 和报告

- 先定义 Compare 自己的兼容子集。
- 再考虑命令行退出码、脚本、Shell verb、报告和配置导入导出。

## 11. 每类工作流的验收模板

后续每个工作流都应至少覆盖以下证据：

| 类别 | 必须检查 |
|---|---|
| 输入 | 空会话、单侧输入、双侧输入、拖放、命令行、会话恢复、替换确认 |
| 比较 | 相同、差异、规则差异、过滤、导航、概览、最大差异边界 |
| 操作 | 编辑、复制、采用左/右、合并、同步、报告、保存、刷新 |
| 状态 | Queued、Running、Progress、Completed、Canceled、Failed、Retry |
| 视觉 | 760×520、1200×720、最大化、100%/150%/200%、长路径、浅色、焦点、禁用、pressed |
| 键盘 | Tab、快捷键、左右输入、Next/Previous、Escape、取消和关闭 |
| 持久化 | Session、Workspace、MRU、dirty、关闭保护、旧版本读取、失败不污染 |
| 资源 | 内存、临时磁盘、速度、取消延迟、大文件边界、结果稳定性 |
| 发布 | Configure、Build、CTest、QML lint、Install、clean-PATH、Stage、Package、Audit、Extract、Publish、FormalAudit |

证据状态只使用：`planned`、`implemented`、`automated-pass`、`window-pass`、`released`。候选目录、打印 PASS、静态字符串存在和离屏结果不能单独写成正式发布证据。

## 12. 风险和未知项

- Beyond 4.1.9 与 Beyond Compare 5 的功能、默认设置和外观可能不同，本文只针对本机 4.1.9 目标。
- 资源名和字符串证明能力线索，不证明所有运行路径都启用。
- `BCUnrar.dll`、`unrar.dll` 等动态字符串是候选引用，不是本次运行加载证明。
- Ghidra 全量分析在 330 秒启动截止时间内超时；本机有界分析和定向反编译已经得到部分函数/调用者/数据流证据，但仍没有完整函数/调用图或原始 Delphi 源码。
- Windows REA native UI provider 不可用，像素级 UI 结论需要 Computer Use 实窗证据。
- 当前项目不把 FTP/SFTP/VFS/Source Control/远程比较列为本地替代阶段主目标。
- 当前开发机没有客户真实 100GB/300GB 数据；大文件结论仍只能写“本机回归通过”或“已具备客户验证条件”。

## 13. 本轮结果、实现切片和不变项

本轮已完成：

- REA MCP 注册。
- Ghidra 12.1.4 下载、SHA-256 校验和解压。
- Temurin JDK 21.0.12.1 下载、官方 API SHA-256 校验和解压。
- `GHIDRA_INSTALL_DIR`、用户级 `JAVA_HOME` 和用户级 PATH 配置。
- scoped REA doctor：Codex registration、REA skill、Ghidra 12.1.4、JDK 21、native decompiler 全部通过。
- 当前活动 Codex 进程可能尚未刷新 `mcp__rea` 工具列表；重启/重连 Codex 后才能在本会话工具面板中看到新注册的 MCP。配置文件已写入 `C:\Users\30643\.codex\config.toml`，命令为 `cmd.exe /d /c npx -y rea-agents@6.5.0 mcp`。
- IDA Pro/IDA MCP 当前未配置，也未在常见安装目录发现 `ida64.exe`；IDA 属于另一个需要本机授权和上游 MCP 注册的分析引擎，本轮没有把它伪装成已安装。
- Ghidra 有界自动分析和定向反编译：导出函数/字符串/xref 统计，并对 UiEditorWindow、TextFiltered、TextOutput、ViewText、ViewHome、BcSession、UiGrid、UiHexEditor 等重点路径取得部分函数级证据。
- Beyond Compare PE/资源/字符串/状态/命令行和比较功能证据整理。
- A4 Text 第一批源码切片：在 `workflowux::TextPageContract` 中收口 Text 的重比、取消、运行状态、dirty、会话绑定和 session state restore；`CompareWindow` 的 Text 公共动作/会话保存恢复改走 typed contract，旧 JSON 键和 Text 算法保持不变。
- 构建验证：PowerShell 7 `build_v3_release.ps1 -Phase Build` 退出码 0。
- 测试验证：完整 CTest 47/47 通过；最后一轮 `CompareSession/CompareWorkspace/TextComparer/TextCompareDialog/TaskFramework` 定向测试 5/5 通过。

本报告采集快照时未修改以下发布边界：

- `README.md`、`ITERATION_PLAN.md`、`BUILD_FAILURE_LOG.md`。
- `Final_Releases/`、`LATEST.txt` 和正式发布材料。
- Beyond Compare 原始安装文件。

本轮实际修改的 Compare 源码和回归测试包括：

- `Source/src/workflowux.h`
- `Source/src/workflowux.cpp`
- `Source/src/textcomparedialog.h`
- `Source/src/textcomparedialog.cpp`
- `Source/src/comparewindow.cpp`
- `Source/compare_window_ui_tests/test_comparewindow.cpp`

第一批 typed contract 和本轮公共 Shell action 注册仍只覆盖 Text；A4 处于 `executing`，不能因为这一批代码和测试通过就标记为 `released`。

## 13.1 公共 Shell 增量 Ghidra 证据

本节是对现有有界 Ghidra 工程的增量整理，范围是 Beyond Compare 4.1.9.21719 的公共 Shell：菜单/弹出菜单、命令状态、标题和窗口辅助状态、Home/Session/Tab/Workspace 组装、设置作用域以及持久化字符串线索。本节证据整理本身没有重新运行全量分析；后续源码切片记录在 13.2。函数名保留 Ghidra 的 `FUN_*` 形式；嵌入的 Pascal 单元路径是高置信反编译线索，不能当作恢复了原始 Delphi 方法名。

### 13.1.1 函数级事实与可迁移契约

下表中的 `L4` 表示本机 Ghidra 反编译/调用者证据。它证明了控制流和调用关系，不能单独证明运行时一定走到每个分支。

| 地址 | 原始证据 | 反编译事实 | 对 Compare 公共 Shell 的映射 |
|---|---|---|---|
| `0x006a7c24` | `bcompare-callers.tsv:33-36` | 只有对象字段 `+0xbc` 为空时才创建菜单；按对象分类选择 `CreateMenu` 或 `CreatePopupMenu`；句柄为空走错误处理，成功后调用 `FUN_006a79a8` 填充。 | Shell 只拥有一个延迟创建的菜单模型/句柄；重复显示页面不能重复注册同一批动作。 |
| `0x006a767c` | `bcompare-callers.tsv:47-49` | 根据动作字段、父动作和回调计算菜单状态；有子项时调用 `FUN_006a7c24` 建立子菜单；按系统分支使用 `InsertMenuW` 或 `InsertMenuItemW`。 | `ShellAction` 应至少有 enabled、checked/radio、visible、submenu、caption/shortcut 等 typed 状态，菜单和工具栏从同一实例渲染。 |
| `0x008fb7a4` | `bcompare-callers.tsv:38-40` | 先把输出句柄清零，只有虚调用未设置高位标志时才创建临时 popup，并调用生成菜单对象的 VMT 回调。 | Context menu 需要显式的 supported/empty 结果和所有权，不能把上一次弹出菜单句柄留在当前会话。 |
| `0x008fc2ec` | `bcompare-callers.tsv:45-46` | 菜单只有占位项时删除占位项，取得动态列表后使用连续 ID 通过 `AppendMenuW` 追加项目。 | Favorites、最近会话等动态列表应由模型原子替换占位内容，而不是扫描控件后拼接按钮。 |
| `0x0090513c` | `bcompare-callers.tsv:41-44` | 从集合构造 popup，使用 `1000` 起始的项目 ID，调用虚菜单处理器；处理器不保留菜单时销毁临时菜单。 | Workspace/Session 选择器可以采用带作用域的临时菜单和稳定的 ID→项目映射。该地址本身没有证明它就是 Workspace 菜单。 |
| `0x009ece84` | `bcompare-callers.tsv:40-42` | 为嵌套对象创建 popup，调用虚函数填充，并恢复调用前的错误模式。 | 公共 Shell 的菜单构造必须在成功、空菜单和异常路径都恢复环境状态。 |
| `0x00696ee8` | `bcompare-callers.tsv:9-10` | 布尔状态切换 `+0x188` HWND 的扩展样式 `0x80`；活动状态使用缓存标题 `+0xa4`，并在子窗口是前台窗口时协调 `SetForegroundWindow`。 | 标题、辅助/后台窗口状态和焦点策略要分开；只有替换的子窗口原来是前台窗口时才恢复焦点。 |
| `0x00694bb0` | `bcompare-callers.tsv:11-12` | 先缓存标题；窗口可见且未被抑制时更新真实 HWND，否则只更新缓存；之后总是刷新缓存值。 | 标签/会话标题要有独立缓存，窗口重新可见时可以重放，不让隐藏页丢失标题。 |
| `0x00505958` | `bcompare-callers.tsv:15-16` | 把标题片段追加到动态数组，维护聚合计数，并在首个片段到达时更新 HWND 标题；含 Unicode/ANSI 兼容分支。 | 标题应由有序片段统一生成后交给单一 title sink；页面不得各自直接覆盖主窗口标题。该函数也可能是通用 VCL caption helper。 |
| `0x00db17a0` | `decomp_selected.out:1720-2124` | 读取全局/当前 session 状态，解析请求的或活动的 session，清理并重建树状视图节点，遍历 session 条目并记录选中节点，同时处理默认/临时条目和视图状态恢复。 | Home、Session、Tab 激活应是一个状态转移：输入 typed session，重建导航树，返回 active session；不要让每个页面按钮独立拼接导航。 |
| `0x00dfdff8` | `decomp_more.out:1320-1502` | 对 session 参数做非空断言，解析路径/名称；特殊 folder kind `3` 使用 `+0x48` 的父节点回退；循环处理 `TSessionFolder`，从 session registry 找父/子节点；创建模式写入 `Value`，未解析的必需路径触发断言。 | Session/Workspace 恢复要保留父子作用域、回退和显式 unresolved 状态；保存格式不能把父 Folder 继承扁平化为全局开关。 |
| `0x00de59a4` | `decomp_bc.out:42-225`；`shell-facts.out:90` | 遍历 Action 集合，按 `DropDown`、`Favorites`、`Toggles` 分类，结合 group index 和 per-action status 更新 enabled/visible 位；处理 `DisplayFiltersDropDownBtn` 子项，调用 action callback，最后通过 `FUN_008964f8` 发布集合状态。 | 公共 Shell 需要一个命令状态 dispatcher；菜单、工具栏、快捷键订阅同一结果，状态由 active session/view/task 重新计算。 |
| `0x00deb338` | `decomp_bc.out:233-796`；`shell-facts.out:92` | 解析 `Rules`、`Specs`、左右/中心 code page override、orphan sync op、`AlignQuick`、`V2UserURL`、`DiffPicture/Tolerance` 和 `Filters`（Relative/NewerThan/OlderThan/Includes/Excludes/LargerThan/SmallerThan/FindText）。 | 规则/格式/过滤必须是 typed、可继承的 session state；Shell 只路由设置变更给当前 workflow，不能把这些字段散落到窗口布尔值。 |
| `0x00dece2c` | `decomp_bc.out:797-968` | 递归解析 `Items`，识别 `TSessionFolder`，从 session registry 解析 folder，调用 `FUN_00deb338` 读取规则，读取 `Locked`，再递归子项。 | Workspace/session tree loader 要同时恢复层级、继承规则和 locked 状态，再创建 Tab。 |
| `0x00def7bc` | `decomp_bc.out:968-1050` | 从 `TBcPrefs` 读取 `BinaryCompareBufSize`、`ComparisonPriority`、`EscClose`、`ClearCDReadOnlyAttr`、`RulesBasedQuickCompare`、`ShowQuickCompare`、`ShowDiffViewAlways`、`NewTabNext`、`CloseTabCanCloseWindow`、`HideSingleTabBar` 和 `ShowCaptions`。 | 全局偏好与 session state 分离；Tab 创建、Tab bar 可见性、标题和关闭策略从同一个 typed preference snapshot 读取。 |

### 13.1.2 菜单、标签、Workspace 和工具栏的字符串线索

这些行是定义字符串/资源事实（L1），不是菜单已在当前运行中显示的证明。`shell-facts.out` 是本次复用现有工程的字符串筛选输出；完整原始字符串上下文仍保留在 `bcompare-facts.tsv`。

| 地址/范围 | 证据行 | 观察到的公共 Shell 语义 | 实现边界 |
|---|---|---|---|
| `0x017c4c24-0x017c5090` | `bcompare-facts.tsv:2917-2940` | `Window`、`Search`、`&Session`、`New %0:s Session`、`Actions`、`Edit`、`File`、`Help`、`Tools`、`View` 等顶层标签。 | 固定主菜单顺序；助记符属于显示层，动作 ID 不应以中文/英文标题作为身份。 |
| `0x017c509c-0x017c5228` | `bcompare-facts.tsv:2941-2950`；`shell-facts.out:143-145` | `Close All Windows`、`Close Other Tabs`、`Close Tab`、`Close Window`、Preferences，以及 Workspace 删除/替换冲突提示。 | Tab/window close 和 Workspace conflict 必须有可测试的确认、取消和 dirty 保护。 |
| `0x017c5616-0x017c5984` | `bcompare-facts.tsv:2969-2989`；`shell-facts.out:146-147` | Session/Profile/Program State 导入、更新、删除提示，以及 Colors/Fonts、Toolbars/Shortcuts/Menus、File Formats、Program Options、Profiles、Sessions 分类。 | 设置恢复按类别分步，不用一次性万能设置对象覆盖当前 session。 |
| `0x017c5e5c-0x017c6a8c` | `bcompare-facts.tsv:3005-3079`；`shell-facts.out:148-157` | `Move Tab to New Window`、`New Tab`、外部 session changed on disk 的 Reopen/Save warning、Frequent sessions、New session、Workspaces、面板 Pin/Maximize/Restore，以及 session delete/replace。 | Tab 移动、外部变化、面板停靠和 session 冲突应进入 Shell 状态机，而不是只做按钮回调。 |
| `0x017c73e8-0x017c85ba` | `bcompare-facts.tsv:3102-3197`；`shell-facts.out:158-160` | `Session Settings`、父 session 下所有文件/指定文件的作用域选择、source-control status 文案和 `Favorites`。 | 明确当前 view、child pair、parent Folder 和全局 Favorites 的作用域。 |
| `0x017c9964-0x017ca590` | `bcompare-facts.tsv:3266-3377`；`shell-facts.out:161-164` | `Status`、`Startup`、`Tabs`、`Text Editing`、`Tweaks`、File Manager Integration、`Main menu`、`Submenu`。 | Startup/Tab/Menu 配置归 settings manager；状态栏只消费 task/session 状态。 |
| `0x017d0d78-0x017d13c0` | `bcompare-facts.tsv:3954-4049`；`shell-facts.out:166-173` | `GET.TOOLBAR`、`WINDOW.TITLE`、`SAVE.TOOLBAR`、`ADD/DELETE/RESET.TOOLBAR`、`GET.WINDOW`、`GET.WORKSPACE`。 | 只能作为布局/自动化名称线索；不能据此声称已恢复布局文件格式或脚本协议。 |
| `0x017dc75c-0x017dcd70` | `bcompare-facts.tsv:4615-4704`；`shell-facts.out:186-187` | `Home`、All/None/Differences/Same/Report、Favorites/Toggles/DropDown toolbar descriptions、Hide Toolbar、Icons Only、Icons and Text、Toolbar Options。 | 公共 Shell 可以共享显示模式和过滤组，但仍由每个 workflow 注册自己的 ActionList。 |

### 13.1.3 当前 Compare 源码映射

本节没有修改源码。现有第一批重写切片与这些证据的对应关系如下：

| 当前文件 | 现有边界 | 与本节证据的关系 |
|---|---|---|
| `Source/src/workflowux.h` | `workflowux::TextPageContract` 提供 `canRecompare()`、运行态/取消、`recompare()`、dirty、task/session ID 绑定和 session state save/restore。 | 对应 `0x00de59a4` 所示“命令状态统一分发”和 `0x00db17a0/0x00dfdff8` 所示“会话身份边界”，但目前只覆盖 Text typed contract。 |
| `Source/src/textcomparedialog.h` | Text 页面实现上述 contract，保留已有比较算法、取消 token、generation 和 4 MiB/64 MiB 边界。 | 可作为后续 ShellAction/SessionState 适配器的最小实例；本节没有改变算法或结果模型。 |
| `Source/src/comparewindow.cpp` | Text 公共重比、任务绑定、启动比较、session 保存/恢复和动作状态改走 typed contract。 | 为后续 Home/Session/Tab/Workspace 状态机提供宿主入口；尚不能据此声称已经复制 Beyond 的完整菜单/停靠/布局实现。 |
| 其他 workflow | Binary、Folder、Table、Picture、Archive 等本轮未改。 | 需要按本节 action dispatcher、父子 session scope 和状态/持久化边界逐页接入，不能用字符串扫描代替行为实现。 |

### 13.1.4 未知项和后续验证边界

- `FUN_*` 的原始 Delphi 类名、VMT 所属对象和完整菜单/工具栏调用图仍未恢复；本节只记录可复核的函数地址和伪代码事实。
- `SetWindowPlacement`/`SetWindowPos`、TTBDock 停靠树的完整读写函数没有进入本次定向反编译；因此不能从 `GET.WINDOW`/`GET.WORKSPACE` 字符串推导精确的窗口几何、DPI 转换或布局版本迁移规则。
- `FUN_0090513c`、`FUN_00505958` 的具体业务归属未被独立证明；它们只能作为通用 popup/title 机制线索，不能直接命名为 WorkspaceManager 或 MainWindow 方法。
- 字符串存在不等于当前 workflow 一定显示该菜单；要证明可见顺序、禁用态、焦点和外部 session 变化，仍需 Windows 实窗/Computer Use 和可复验测试。
- 当前 Compare 尚未因本节而新增实现、测试或发布版本；A4 处于 `executing`，本节仍只提供研究证据。

### 13.1.5 增量证据文件与验证

本节使用并保留以下文件：

- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\bcompare-callers.tsv`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_selected.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_more.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\decomp_bc.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-ghidra-bounded-20261018\shell-facts.out`
- `C:\Users\30643\AppData\Local\Temp\bcompare-public-shell-facts-20261018.tsv`

增量 TSV 由 PowerShell 7 结构化脚本写出，并在执行前通过 `[ScriptBlock]::Create()` 语法解析。验证结果：UTF-8 无 BOM、26 行（含表头）、每行 9 列、无替换字符、无尾随空白；增量证据整理阶段没有修改 `Source/`、测试、`Final_Releases/` 或 Beyond Compare 安装文件。`shell-facts.out` 末尾包含 `Save succeeded for processed file: /BCompare.exe`，但这只证明 Ghidra 工程保存成功，不能扩展为完整 Shell 运行验证。

## 13.2 公共 Shell action 注册源码切片与验证

本节记录在 13.1 证据之后实施的最小行为重写。假设是：现有 Text 页面已经拥有正确的 QAction/QToolButton 和父级 `CompareShell`，本轮只补显式稳定身份，不改变动作触发、比较算法、任务生命周期或持久化格式。

- `workflowux::configureCompareShellAction()` 为 `QAction` 和 `QAbstractButton` 写入稳定 action ID、owner、pageSpecific 和来自 `compareShellActionSlots()` 的快捷键元数据。
- `TextCompareDialog` 显式登记 Home、Sessions、Reload、All、Differences、Same、PreviousDifference、NextDifference 和 Swap；`configureEmbeddedSessionShell()` 只对尚未登记的旧页面保留对象名启发式回退。
- `test_comparewindow_ui` 的 `coreTaskActionsBelongToSessionShell` 增加 Text action ID、owner、pageSpecific 和快捷键元数据断言。该测试仍同时检查 action 的唯一性和父对象是 `compareSessionShell`。

本次源码门禁证据：

| 门禁 | 命令/结果 |
|---|---|
| PowerShell 语法解析 | `build_v3_release.ps1` 通过 `[ScriptBlock]::Create()` 预解析 |
| Release Build | `pwsh -NoLogo -NoProfile -File .\\Source\\tools\\build_v3_release.ps1 -Phase Build`，`BUILD_EXIT=0` |
| Text UI 定向 | `ctest -R '^test_textcomparedialog$'`，`TEXT_UI_EXIT=0` |
| CompareWindow UI | `test_comparewindow_ui`，27 passed，0 failed；本轮新增 action metadata 断言通过 |
| 完整 CTest | 47/47 passed，`FULL_CTEST_EXIT=0`，总用时约 144 秒 |
| 源码/文档空白审计 | `git diff --check` 通过 |

这段切片仍属于 A4 `executing` 证据；没有执行 Stage、Package、Audit、Extract、Publish、FormalAudit，也没有更新版本号或 `Final_Releases/LATEST.txt`。
