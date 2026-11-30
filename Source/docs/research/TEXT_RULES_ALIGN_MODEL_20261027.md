# Beyond Compare 4.1.9 文本规则模型与三个对齐类

日期：2026-10-27
文档状态：research
证据等级：同一可执行文件中的资源、RTTI 和 VMT 字节，不是运行结果。第 8 节起另有 Ghidra 伪代码，只记看得见的调用、常量和分支。

本记录补 `TEXT_RULES_ALIGN_REA_20261027.md`。那里已经反编译了规则列表和 `FUN_00a3f02c` 的分发，但没有类名。这次直接解析 `BCompare.exe` 的 PE，把三个构造目标认到 Delphi 类，并把界面单选按钮认到枚举名。A4 仍是 `executing`，没有改生产代码，也没有发布。

## 1. 目标

文件、版本、大小和 SHA-256 与 2026-10-27 的 REA 记录相同：`C:\Users\30643\Beyond Compare 4\BCompare.exe`，4.1.9.21719，27,337,488 字节，SHA-256 `fc1d959af6d68d4afef97f7deb31c1c5d41f2801fbb6e6d0f2c08a60ace6a9a0`。

PE32，ImageBase `0x400000`。本轮用节表把虚拟地址换回文件偏移，不启动 Beyond Compare，也不写它的安装文件。

## 2. 界面对齐选项

文件偏移 `0x19ff800` 起的窗体资源里有 `TTextSessionAlignmentFrame`，HelpKeyword 是 `SessionTextAlignment`。控件名和标题是：

| 控件 | 标题 |
|---|---|
| NeverAlignDiffsEdit | Never align differences |
| AlignNoneEdit | Unaligned |
| AlignSmartEdit | Standard alignment |
| AlignQuickEdit | Myers O(ND) alignment |
| AlignPatienceEdit | Patience Diff alignment |
| SkewToleranceLbl | Skew tolerance |
| SkewToleranceDescLbl | lines (default 2000) |
| UseClosenessEdit | Use closeness matching |

同一段资源后面是 Importance 页和 Replacements 页。Importance 页有 unimportant text、grammar elements、`OrphansAlwaysSigEdit`（Orphan lines are always important）和 `CompareEndingsEdit`（Compare line endings）。Replacements 页是左右替换表。

官方帮助同日核对，页面是 <https://www.scootersoftware.com/v4help/sessiontextalignment.html>。帮助把 Standard 描述为逐段缩小的对齐，Myers 描述为一次做完的最长公共子序列，并且不支持 similarity；Patience 写的是 Bram Cohen 的算法。帮助还写了歪斜容差是寻找匹配时最多检查的行数，加大后可能改善大间隙，也会更慢；接近匹配用来对齐剩下的不相似行。这些是帮助说明，不证明内部类的函数体。

## 3. RTTI 名称

文件偏移 `0x63191d` 附近的 TextRules RTTI：

- `TTextAlignKind`：`alignNone`、`alignPatience`、`alignQuick`、`alignSmart`
- `TTextDefaultSig`：`sigLeadWS`、`sigEmbeddedWS`、`sigTrailWS`、`sigNonWS`、`sigCase`
- `TTextRules` 属性包括 `AlignKind`、`ElementSigs`、`LeadWSSig`、`EmbeddedWSSig`、`TrailWSSig`、`NonWSSig`、`CaseSig`、`Insigs`、`Replacements`、`NeverAlignDiffs`、`OrphansAlwaysSig`、`SkewTolerance`、`UseCloseness`、`CompareEndings`
- `TTextInsigItem` 有 `FindText`、`IsRegExp`、`WholeWords`、`CaseSensitive`
- `TTextReplacementItem` 另有 `ReplaceText`、`LeftIsSrc`

文件偏移 `0x63d392` 附近的 BcAlignLines RTTI：

- `TBcAlignAlgorithm`：`aaNone`、`aaPatience`、`aaQuick`、`aaSmart`
- `TBcAlign` 有 `Output` 和 `Run`
- `TBcQuickAlign`、`TBcSmartAlign`、`TBcPatienceDiffAlign` 都有 `Run`
- `TBcSmartAlign` 字段包括 `FSkewTolerance`、`FNeverAlignDiffs`、`FUseCloseness`、`FClosenessCache`、`FHashes`、`FWeights`、`FRuns`、`FTable`
- `TBcAlignLines` 字段包括 `AlignAlgorithm`、`SkewTolerance`、`NeverAlignDiffs`、`UseCloseness`、`ClosenessSameOnly`、`OrphansAlwaysSig`

这些名称来自可执行文件里的类型描述，不是从帮助回推的。

## 4. 三个构造目标

`FUN_00a3f02c` 已有伪代码：虚方法槽 0 的返回字节是 1 时构造 `PTR_FUN_00a3efcc`，是 2 时构造 `PTR_FUN_00a3e930`，其他值构造 `LAB_00a3ed30`。这三个地址的 VMT 自指针在 `-88`，类名短字符串在 `-56`：

| 地址 | 类 | 实例字节 | 槽 0 |
|---|---|---|---|
| `0xa3efcc` | TBcPatienceDiffAlign | 120 | `0xa3ff10` |
| `0xa3e930` | TBcQuickAlign | 32 | `0xa3f3e0` |
| `0xa3ed30` | TBcSmartAlign | 120 | `0xa3ff10` |

因此模式字节 1 构造 Patience Diff 类，模式字节 2 构造 Quick 类。其他字节构造的是 Smart 类，不是一个未命名的第三算法。

RTTI 枚举从 `aaNone` 开始，所以序号 1 是 `aaPatience`，序号 2 是 `aaQuick`，序号 3 是 `aaSmart`。这和上面两个显式比较一致。序号 0 如果也进入 `FUN_00a3f02c`，同样会构造 `TBcSmartAlign`。第 8 节的调用者没有比较这个字节，所以仍不能断定 Unaligned 会不会走到这里。

Delphi 的 parent 槽是指向父 VMT 指针的指针。按这个布局再解一次：`TBcPatienceDiffAlign` 的父目标是 `TBcSmartAlign`；`TBcSmartAlign` 和 `TBcQuickAlign` 的父目标都是 `TBcAlign`。Patience 和 Smart 的槽 0 是同一个地址，Patience 的槽 4 才是 `0xa41a14`，Smart 的槽 4 是 `0xa40724`。Quick 的槽 0 是独立的 `0xa3f3e0`。槽 0 和它们调用的扫描入口见第 9 节和第 10 节。

## 5. 和上次规则索引的边界

`FUN_00a33fa0` 仍然只说明索引 6 和 9 的默认类别位是 0，其他已检查索引是 1。`TTextDefaultSig` 只有五个枚举，对不上 6 和 9。6 和 9 仍是未命名的语法元素索引，不能叫做空白或大小写。空白和大小写在 RTTI 里是 `LeadWSSig`、`EmbeddedWSSig`、`TrailWSSig`、`NonWSSig`、`CaseSig` 这些独立属性。

## 6. Compare 当前差距

Compare 的 `TextCompareOptions` 只有 `ignoreWhitespace`、`ignoreCase` 和 `lookaheadLines`。`ignoreWhitespace` 走 `QString::simplified()`，会同时收掉行首、行中和行尾空白，不能分开开关。Beyond 的文本会话在这个版本里分开保存对齐种类、歪斜行数、接近匹配、四类空白、大小写、孤立行、换行、不重要文本和替换列表。A4 的执行边界仍然是页面和任务所有权，不把这套模型写进比较算法。

## 7. 仍未知

- 字节外层 `FUN_006d9438` 由 `0xa36148` 在 `0xa36195` 直接调用。整数外层仍由 `0xa362f8` 调用。文本侧一处装入 `TTextContentIntAlign`，十六进制和文件段装入字节类。见第 27 节和第 28 节。
- 谁把 diff 对象的 `+100` 写成非 0。`0x6ebd6f` 写的是 ID3 对象，不是那两个 116 字节的 `TDiff`。见第 35 节。
- 源字节是 `TTextSession.FRules` 上的 `TTextRules.FAlignKind`。文本类只在 `+4` 放 `FSession`。见第 39 节。
- 索引 6 和 9 的语法元素名称。第 42 节的 `FBools` 下标 6 是 `TrailWSSig`，不是这个语法元素索引。
- 文本类虚方法 `+0x10` 读的是 `FBools` 下标 1。同 getter、下标 1 的布尔属性是 `NeverAlignDiffs`。`UseCloseness` 的下标是 3。见第 41 节。

## 8. 已反编译的调用者

2026-10-27 23:18 的同一次 Ghidra 会话在自动分析结束后反编译了三个调用者。参数边界仍然受关闭的调用约定分析器影响，下面只记调用和常量。

| 函数 | Evidence | 观察 |
|---|---|---|
| FUN_01369118 | ev_32cfbeb915f1df82edb02566e69b8201bb64a6aad7a2ba4e51f379bd72a06cb6 | 按索引调用 `FUN_00a33d28`，把返回字节写入缓冲区。随后以 `local_31 != 5` 为结束条件调用 `FUN_00a3468c`。函数栈上有 5 字节的 `local_30`。5 与 `TTextDefaultSig` 的项数相同，但这次没有看到这 5 项的名称字符串。 |
| FUN_00a456e8 | ev_ac6b2ea3fc43813c648242d1a21ebe012e90b21d41c349f99aa616a57dbcf9c6 | 引用 `TextMap.pas`，调用 `FUN_00a3f02c`。 |
| FUN_00a4c8e0 | ev_075e0c864697e327947153cb42f5a7943ed650789d9b7be2568ec99e40c1d9c6 | 引用 `TextMap.pas`，断言行号实参是 `0xb00`。它先构造 `PTR_LAB_00a43c1c`，再调用 `FUN_00a3f02c`。 |

这三个调用者没有直接比较模式字节。模式字节仍来自 `FUN_00a3f02c` 里那个对象的虚方法槽 0。
## 9. 两个槽 0 的伪代码

Ghidra 在 23:26 反编译了两个槽 0。`0xa40724` 不是函数入口，本轮没有把它写成方法。

`FUN_00a3f3e0` 是 `TBcQuickAlign` 的槽 0，Evidence `ev_17660dd68868d3f1ffa8bde1867db20749bfecc85c4a58ab5184f35507aaacde`。它按 0 和 1 两侧循环。结束下标是 -1 时，先调用对象 `+8` 的虚方法 `+0x28` 和 `+0xc`；`+0xc` 为真才取出一个值并返回，否则调用 `FUN_0040ab9c`。结束下标不是 -1 且与起始下标的差值不小于 0 时，取出一个值并返回。两侧都没有从这两个分支返回时，构造 `PTR_LAB_00a3ea00`，把虚方法 `+0x10` 的字节写到新对象 `+4`，再调用 `FUN_00a36408`。Quick 的主要比较不在这个槽里。

`FUN_00a3ff10` 是 `TBcSmartAlign` 和 `TBcPatienceDiffAlign` 共用的槽 0，Evidence `ev_97119797c2953ba8eee9a5d3225bc8874cde9bad436e78fb25a587a085ec0ae8`。它再次读取 `FUN_00a3f02c` 用来选择类的那个虚方法槽 0。返回值是 0 时，把 `+0x58` 写成 1，并把 `+0x68` 清零，不读取虚方法 `+0x1c`。返回值不是 0 时，把虚方法 `+0x1c` 的整数抄到 `+0x58`；只有虚方法 `+0x24` 返回 0 且虚方法 `+0x10` 的字节也是 0，才把 `+0x68` 设为 1。两侧如果结束下标是 -1，就改成 `0x7ffffffd`，然后调用 `FUN_00a40530`。


因此模式字节 0 虽然会构造 `TBcSmartAlign`，但这个槽会走单独的初始化：上限固定为 1，并且清掉 `+0x68`。这仍不证明字节 0 就是界面上的 Unaligned，因为调用者没有把枚举值直接传进来。
## 10. 扫描入口

23:34 的 Ghidra 会话反编译了三个小函数。

`FUN_00a3fe90`，Evidence `ev_1807972b0a2ce5b86d17dacb8fc75729129d2b4b242037e507844c065abf5278`。它只在模式字节不是 0 的初始化里被调用。`+0x58` 小于 4096 时，从 2 开始翻倍，直到不小于 `+0x58`；否则用 4096。结果减 1 存到 `+0x1c`，然后分配两个动态数组，首元素都写成 -1。这是表大小，不是匹配循环。

`FUN_00a40530`，Evidence `ev_ac73979bdc4ede4bfc5a92d00d9e521513c2d4d5bb26e42a26f3fefdf1c1f0f8`。这是 Smart 和 Patience 共用槽 0 最后调用的扫描。两侧都要让 `FUN_00a3f6c8` 返回 1，并且下标没有退回，循环才继续。`FUN_00a3fefc` 判断某一侧当前行。两侧都不是时，比较 `FUN_00a3fe7c` 的返回值；相等就调用 `FUN_00a3f37c` 记一条长度为 1 的对齐，不相等就记住这段差异的起点。只有一侧成立时，对象 `+8` 的虚方法 `+0x14` 为真就停止，否则只推进这一侧。两侧都成立且两个返回值相等时，先用虚方法槽 `+4` 吐出前面记住的差异段，再记一条长度为 1 的对齐。循环结束后，再用虚方法槽 `+4` 吐出剩余范围。

`FUN_00a36408`，Evidence `ev_37e38635cb46eb4647bfabb7087f19a8a331ab96405f35c75c63d37854fbc1af`。它只读取 Quick 槽 0 准备好的两个动态数组的长度和指针，然后调用 `FUN_00a35e78`。Quick 把两个数组交给 `FUN_00a35e78`。该函数再调用辅助对象的虚方法槽 0，比较步骤不在 `FUN_00a35e78` 本体。见第 11 节。
## 11. 判断函数和 Quick 的内层类

23:42 的 Ghidra 会话反编译了扫描用的四个函数。调用约定分析器仍关闭，所以只采用下面写明的读写。

`FUN_00a3f6c8`，Evidence `ev_2053058bbbf5895bf14ed333bac6693c13e6bf6c12edb6c68fd65baaab8343e4`。当前下标小于调用者给出的终点，或者小于对象 `+0x14` 处该侧的终点时，不调用别的函数，并把调用者的终点收紧到两者中较小的一个。当前下标已经超过对象 `+0x20` 处该侧的值时，调用 `FUN_00a3fbf0`。伪代码没有显式返回值。

`FUN_00a3fefc`，Evidence `ev_8e0c6d417f4360d88fa3e8968c1984218d43da6f10adf6ca9458afd1fe60b279`。按侧别读取 `+0x40` 上的字节数组，下标是当前行减去 `+0xc` 的起始行。这是每行一个字节，名称未知。

`FUN_00a3fe7c`，Evidence `ev_5b8bbe1e4687f63f5552486958199e6be5da3b923fd4319724d48f90b253b98a`。按侧别读取 `+0x38` 上的整数数组，下标算法与上面相同。扫描用这两个整数是否相等来决定记一条对齐。不能据此把它叫做哈希。

`FUN_00a3f37c`，Evidence `ev_d75508ed8587bec9ca86d687fc7c50e62c953729d7f0e5c7a808f72404ba1225`。长度大于 0 时，调用对象 `+8` 的虚方法 `+0x2c`，参数含任务、两个下标和长度。任务对象非空时，把长度加进任务 `+0x38`；下标不小于 0 的每一侧都加一次。

`FUN_00a35e78`，Evidence `ev_2ed243197a4c4fb75030b1cabfac7d7dfcd6c61d915e6bb1e1b85dd16507da40`。它消费 Quick 准备好的两个动态数组：

- 两侧长度都是 0 时，调用 `FUN_00a35dfc(&DAT_00a3612c, 1, 0)`。
- 只有第二侧有长度时，调用 `FUN_00a35dfc(&DAT_00a36130, 1, 1)`。
- 只有第一侧有长度时，调用 `FUN_00a35dfc(&DAT_00a36134, 1, 1)`。
- 两侧长度相等，并且 `FUN_004291a8` 认为两块缓冲区相同时，调用 `FUN_00a35dfc(&LAB_00a36138, 1, 0)` 后返回。
- 其余情况先调用辅助对象自己的虚方法槽 0。然后按虚方法 `+0x10` 给出的次数读取记录。记录种类字节是 0 时走 `0xa36130`，是 1 时走 `0xa36134`，是 2 时走 `0xa36138`。辅助对象 `+4` 的字节非 0 时，种类 2 改成先后走 `0xa36134` 和 `0xa36130`。这个字节是 Quick 槽 0 从行对象虚方法 `+0x10` 抄来的。

`0xa3612c`、`0xa36130`、`0xa36134`、`0xa36138` 的自指针都不是自身，不是类的 VMT。

`PTR_LAB_00a3ea00` 的自指针是自身，类名是 `TBcQuickIntAlign`，实例 20 字节，槽 0 在 `0xa362f8`。`FUN_00a35e78` 调用的就是这个槽。`0xa362f8` 的文件字节以 `55 8B EC` 开头，是函数入口，但这次 Ghidra 的函数表里没有这个过程，`analyze_function` 拒绝了它。`resolve_containing_procedure` 在分析完成后返回 `found=false`、`reason=not_in_procedure`，Evidence `ev_262f47a319f1bbd97daac176802d2505aaf3b24501a9d5e9599be38517906eab`。

`0xa362f8` 到 `0xa36368` 的 43 条指令没有循环。它用 `0x6d9f40` 处的 VMT 调用 `0x6da304`，把返回的对象放到 `+8`。这个 VMT 在 `0x6d9f98`，自指针是自身，类名是 `TDiff`，实例 116 字节。`0x6da304` 是它的虚方法槽 14。随后调用 `0xe62fb4`，把两个整数写到 `TDiff` 的 `+0x68` 和 `+0x6c`。再把两个数组指针和两个整数直接调用 `0x6da384`。返回字节为 0 时调用 `FUN_0040b2f0`，两个字符串是 `Assertion failure` 和 `C:\BCBuild\BCompare\Source\Bc\BcAlign.pas`，行号实参是 `0x1c4`。`0x6da384` 不在 `TDiff` 前 40 个虚方法槽中。逐条指令来自同一次 `inspect_native_instruction`，没有单独的 Evidence ID。

`FUN_00a35dfc`，Evidence `ev_08a3d4231f66b4aee9f9fa4542f9d763c1a9ecf9f9fadda5ddd654e5b820d1e9`。长度不是 0 时，它看标签的前两个字节。字节是 0 就把该侧下标写成 -1；字节不是 0 就沿用当前下标并加上长度。然后调用虚方法 `+0x18`。四个标签的前两个字节是：

| 地址 | 前两个字节 | 观察 |
|---|---|---|
| `0xa3612c` | `00 00` | 两侧都不推进 |
| `0xa36130` | `00 01` | 只推进第二侧 |
| `0xa36134` | `01 00` | 只推进第一侧 |
| `0xa36138` | `01 01` | 两侧都推进 |

这只说明记录落在哪一侧，不把它们命名成插入、删除或修改。
## 12. TDiff 的直接调用

`FUN_006da384`，Evidence `ev_891bdfb9df9d945b483bf65cb9592b0e22270ed85308be799f1db5a0a3276205`。任一数组指针为 0 时直接返回 0。两个指针都非 0 时：

- 把它们存到 `+0x5c` 和 `+0x60`。
- 用 `FUN_006da2fc(param_5, param_4)` 再经 `FUN_006da2f4(..., 0xffffff)`，结果存到 `+0x40`。
- 按这个值分配 `(值 * 2 + 1) * 4` 字节的两块内存，指针再加 `(0xffffff - 值) * -4`，分别存到 `+0x58` 和 `+0x54`。
- 从下标 1 起，两侧整数相等就一起前进。再从两侧长度往回，整数相等就一起后退。
- 中间已经空了就把成功字节设为 1。否则调用 `FUN_006da530(this, 前缀终点 - 1, 另一侧前缀终点 - 1, 后缀起点, 另一侧后缀起点)`。
- 然后调用 `FUN_006da938` 和 `FUN_006da95c`。成功字节为 0 时再调用 `+0x44` 对象的虚方法 `+8`。

调用方测试的是 AL。这段伪代码没有把成功字节写进 AL，所以返回寄存器不以这里的 `return` 为准。中间段搜索是 `FUN_006da530`，见第 13 节。

## 13. 中间段 `FUN_006da530`

`FUN_006da530`，Evidence `ev_bea9f5394f5689a6cbf6b926a19b1b83b1c55ecb67690b8c62788ef8dcabcd68`。五个整数参数。局部成功字节从 1 开始。两条提前分支没有改它，函数末尾返回这个字节，所以那两条路径的返回字节是 1。

`FUN_006da384` 的调用是 `FUN_006da530(对象, iVar3 - 1, iVar5 - 1, local_18, local_14)`。`iVar3` 和 `local_14` 走 `+0x5c`，`iVar5` 和 `local_18` 走 `+0x60`。因此第二、第五个参数是 `+0x5c` 侧的两个边界，第三、第四个参数是 `+0x60` 侧的两个边界。

- 第五个参数等于第二个参数时，调用 `FUN_006dac70(对象, 第二, 第三, 0, 第四, 第五)`。
- 否则第四个参数等于第三个参数时，同样调用，第三个整数换成 1。
- 否则 `uVar4 = (第五 - 第二) - (第四 - 第三)`。向 `+0x58` 和 `+0x54` 写四个位置，偏移都含 `0x3fffffc`：`+0x58` 的 0 偏移写第二个参数；`+0x54` 的 `uVar4` 偏移写第五个参数；两侧在 `(第五 - 第二)` 这个偏移都写第五个参数。`uVar4 > 0` 时，再按 `((第四 - 第三) + 1)` 的负偏移，两侧都写第二个参数。`0x3fffff8` 比 `0x3fffffc` 少 4 字节，`0x4000000` 比它多 4 字节。
- 对象 `+0x40` 大于 0 才循环。轮次从 1 开始。每轮先调用 `FUN_006dad3c(对象)`。对象 `+100`（十进制，即 `+0x64`）的字节不是 0 就返回 0。`FUN_006da384` 在进入这里之前把该字节写成 0。
- 第一段下标步长是 2，用的数组是 `+0x58`。起点是负的轮次，上界是 `FUN_006da2f4(轮次, (第五 - 第二) - 1)`。上界循环前还有一个空循环，伪代码条件是 `-local_20 != 第四 - 第三 && local_20 <= -(第四 - 第三)`。
- 选值：`-下标 == 轮次`，或者下标小于轮次且少 4 字节的槽小于多 4 字节的槽时，取得分是多 4 字节的槽；否则是少 4 字节的槽再加 1。配对下标写成 `((得分 - 第二) + 第三) - 下标`。只要得分还小于第五个参数、配对下标还小于第四个参数，并且 `+0x60` 与 `+0x5c` 在 `下标 * 4`（没有 `-4`）处的整数相等，两个下标就一起加 1。结果写回 `+0x58` 的中心槽。
- `uVar4` 最低位是 1，并且 `(uVar4 - 轮次) < 下标 < (轮次 + uVar4)`，同时 `+0x54` 同下标的值小于或等于刚写的 `+0x58` 值时：先按带 `-4` 的整数相等往回走。然后递归 `FUN_006da530(对象, 原第二, 原第三, 往回的配对下标, 往回的得分)`。这次返回 0 就返回 0。接着直接返回 `FUN_006da530(对象, 往前的得分, 往前的配对下标, 原第四, 原第五)`。
- 第二段下标步长也是 2，用的数组是 `+0x54`。起点是 `uVar4 - 轮次`，上界是 `FUN_006da2f4(轮次 + uVar4, (第五 - 第二) - 1)`。前面同样有一个空循环，条件与第一段相同。`轮次 + uVar4 == 下标`，或者 `(uVar4 - 轮次) < 下标` 且少 4 字节的槽小于多 4 字节的槽时，取得分是少 4 字节的槽；否则是多 4 字节的槽再减 1。相等整数时两个下标一起减 1，比较式带 `-4`。
- `uVar4` 最低位是 0，并且伪代码条件 `-local_20 == local_1c || -local_1c < local_20` 成立，下标又小于或等于轮次，同时 `+0x54` 的值小于或等于 `+0x58` 同下标时：若第二加 1 等于第五且第三加 1 等于第四，调用 `FUN_006dac70`，第三个整数是 2，然后返回 1。否则先递归 `FUN_006da530(对象, 原第二, 原第三, 当前配对下标, 当前得分)`；返回 0 就返回 0。这次会再按不带 `-4` 的整数相等往前走，然后返回后一段递归。
- 轮次加 1，`+0x40` 的副本减 1。减到 0 还没有从上面返回，成功字节改成 0。

0、1、2 的去向见第 14 节。仍不把它们叫做插入、删除或修改。

## 14. 长度上限和 0、1、2 的去向

`FUN_006da2fc`，Evidence `ev_c12f509e04e96fdf75bd20f1103768860afa23afec76bcacdc877c3fc139716b`。返回两个整数里较大的一个。

`FUN_006da2f4`，Evidence `ev_4abddbda0097dbd22000ea13e3d75d433863e03a77f3bec4cfc3bd1ac5d56a69`。返回两个整数里较小的一个。

因此 `FUN_006da384` 写到 `+0x40` 的值是两侧长度的较大者，并且不超过 `0xffffff`。调用顺序是先 `FUN_006da2fc(param_5, param_4)`，再 `FUN_006da2f4(结果, 0xffffff)`。

`FUN_006dac70`，Evidence `ev_c6cd7555bdf15f4e972249c472d5a4081fc193391f95d7917f0bd4feea1853f9`。第四个参数按字节比较：

- 0：第三个参数的整数值小于或等于第五个参数减 1 时，按这个区间逐次调用 `FUN_006daa78`，并把第三个参数加 1。伪代码里传给 `FUN_006daa78` 的第三个实参只有第一轮看得到原值，之后变成栈地址，不把它当成输入。
- 1：第二个参数小于或等于第六个参数减 1 时，按这个区间逐次调用 `FUN_006dab7c(第二个参数)`，并把第二个参数加 1。
- 2：调用一次 `FUN_006daa78(第二, 第三)`，再调用一次 `FUN_006dab7c(第六 - 1)`。
- 其他值直接返回。

参数边界仍受关闭的调用约定分析器影响。这里只记伪代码里的比较和调用，不把 0、1、2 叫做插入、删除或修改。

`FUN_006dad3c`，Evidence `ev_136db56449b09e49b8872b01ce91b9d8cb50ef6cafd47f752e41e42b543fc8f7`。`+0x6a` 的 16 位值不是 0 时，调用 `+0x68` 处的代码，实参是 `+0x6c` 的值和对象自己。这个函数没有写 `+100`。

`FUN_006dace0`，Evidence `ev_5e9454eacf6a05a11e8ddc381de7fd322bf6506b28306e904af0b5b6e65b2d0a`。读取 `*(+0x44)+8`。这个数减 1 不小于 0 时，从 0 起逐个调用 `FUN_004bddd4(+0x44, 下标)` 和 `FUN_00406bd8`。然后调用 `+0x44` 对象的虚方法 `+8`。`FUN_006da384` 在搜索前调用它。

`FUN_006da938`，Evidence `ev_7c3c81326effdcfaecc9e87219707960393e8d26029344dcfdf942d8729fe80d`。先调用 `FUN_006da980`。`+0x48` 不是 0 时再调用 `FUN_004bdbf0(+0x44, +0x48)`，然后把 `+0x48` 写成 0。

`FUN_006da95c`，Evidence `ev_87155f28b6631672de304a2dc6dc1a2d020056ef36470675aa106d9899f18ed2`。同样先调用 `FUN_006da980`。非 0 字段换成 `+0x4c`。`FUN_006da384` 在中间段返回之后、释放两块缓冲区之前调用这两个函数。

## 15. 记录是延长还是另起

`FUN_006daa78`，Evidence `ev_022709f9dcf13aa64795bbdebb6c5536d241072b15cd5c810e9251d9c348b425`。`FUN_006dab7c`，Evidence `ev_d8aabfdc826f859bc0f4b818a1f457fcd5d6dbb00cd850344afab2d3d3af5cae`。两个函数都从 `*(param_4 - 4)` 取对象。参数边界仍受关闭的调用约定分析器影响，`extraout_EDX` 不作为证据。

对象上的三个指针是 `+0x48`、`+0x4c`、`+0x50`。非空时读记录里的 `+4`、`+8`、`+0xc`。

`FUN_006daa78`：

- `+0x48` 不是 0，并且第一个参数等于记录 `+4`，第二个参数等于 `+8 + +0xc` 时，只把 `+0xc` 加 1。
- 否则如果 `+0x48` 不是 0，先调用 `FUN_006da938`，再调用 `FUN_006da9dc`。
- `+0x48` 和 `+0x4c` 都是 0 时，调用 `FUN_006da9dc`。
- `+0x48` 是 0、`+0x4c` 不是 0，但第一个参数不等于该记录的 `+4` 时，先调用 `FUN_006da95c`，再调用 `FUN_006da9dc`。
- 第一个参数等于 `+0x4c` 记录的 `+4` 时再看 `+0x50`。记录非空，并且第一个参数等于 `+4 + +0xc - 1`、第二个参数等于 `+8 + +0xc - 1` 时，只把 `+0x50` 的 `+0xc` 加 1。否则先调用 `FUN_006da980`，再调用 `FUN_006daa10(第一, 第二)`。随后如果 `+0x4c` 记录的 `+0xc` 等于 1，调用 `FUN_006da9bc`；否则把该 `+0xc` 减 1，并把记录 `+4` 加 1。

`FUN_006dab7c`：

- `+0x4c` 不是 0，并且第一个参数等于 `+4 + +0xc` 时，只把 `+0xc` 加 1。这里没有减 1。不相等时先调用 `FUN_006da95c`，再调用 `FUN_006daa44`，然后返回。
- `+0x4c` 和 `+0x48` 都是 0 时，调用 `FUN_006daa44`。
- `+0x48` 不是 0，但第一个参数不等于它的 `+4` 时，先调用 `FUN_006da938`，再调用 `FUN_006daa44`。
- 第一个参数等于 `+0x48` 的 `+4` 时再看 `+0x50`。记录非空且第一个参数等于 `+4 + +0xc` 时，把 `+0xc` 加 1。否则先调用 `FUN_006da980`，再调用 `FUN_006daa10(第一, +0x48 记录的 +8)`。随后如果 `+0x48` 的 `+0xc` 等于 1，调用 `FUN_006da99c`；否则把该 `+0xc` 减 1，并把 `+4` 和 `+8` 各加 1。

`FUN_006da980`，Evidence `ev_6329cb43c32c33b294abd2f97420745655d5e0529a05351396091d43ef4dab3c`。`+0x50` 不是 0 时调用 `FUN_004bdbf0(+0x44, +0x50)`，再把 `+0x50` 写成 0。这和 `FUN_006da938` 对 `+0x48`、`FUN_006da95c` 对 `+0x4c` 相同。

直接读 `BCompare.exe`：`0x6d9f98` 起的前 80 个虚方法槽里没有这三个地址。同一处槽 14 仍是 `0x6da304`。

不把这些记录叫做插入、删除或修改。新建记录的五个函数还没有反编译。

## 16. 16 字节记录

三个新建函数都调用 `FUN_00406bbc(0x10)`。对象仍从 `*(param_4 - 4)` 取出。

`FUN_006da9dc`，Evidence `ev_462d55e7034c7cc101ed1dfce6dab5d9ffe1e77d9d06a4d2908190bef8086e1c`。指针写到 `+0x48`。首字节是 0，`+4` 是第一个参数，`+8` 是第二个参数，`+0xc` 是 1。

`FUN_006daa44`，Evidence `ev_5dd6fa31a58908d08a81b00473faed2eb8a3ec063e070e6660b4e4a7289a608e`。指针写到 `+0x4c`。首字节是 1，`+4` 是第一个参数，`+8` 写成 0，`+0xc` 是 1。第二个参数没有写入。

`FUN_006daa10`，Evidence `ev_e90b9fbd9f795579d63eff888092970ea8ec5ffe29616218a66d36b6649a66f0`。指针写到 `+0x50`。首字节是 2，`+4` 是第一个参数，`+8` 是第二个参数，`+0xc` 是 1。

`FUN_006da9bc`，Evidence `ev_a13734d966c66872a5759adeabe2410bb077560d60e19289400cdadec8cbac46`。对 `+0x4c` 调用 `FUN_00406bd8`，再把该槽写成 0。对象来自栈上 `in_stack_00000004 - 4`。

`FUN_006da99c`，Evidence `ev_cc11cb7b467af4c95c8298e6d940ce00fd2f26157f2c972bd50c4a63dfe9311c`。同样释放并清掉 `+0x48`。

`FUN_00406bbc` 和 `FUN_00406bd8` 也是 `FUN_006da384` 分配、释放 `+0x54` 与 `+0x58` 时调用的那一对。这里只说明是同两个函数。

首字节的 0、1、2 与 `FUN_006dac70` 的第四个参数相同，也是 `FUN_00a35e78` 读到的种类字节。见第 20 节。不把它们叫做插入、删除或修改。

`FUN_006da938`、`FUN_006da95c`、`FUN_006da980` 把指针交给 `FUN_004bdbf0` 后只清槽，不在那里调用 `FUN_00406bd8`。`FUN_004bdbf0` 见第 17 节。

## 17. 指针数组

`FUN_004bdbf0`，Evidence `ev_176db8117e7dc07fcb957e7bb0fbdc8dc3b91640d119a0bc22d1ddf39082e227`。

- 读取对象 `+8`。它等于 `+0xc` 时，先调用虚方法槽 0。
- 把第二个参数写到 `*(+4 + 旧的 +8 * 4)`。
- 把 `+8` 加 1。
- 第二个参数不是 0，并且对象的第一个双字不是 `0x497e30` 时，再调用虚方法 `+4`，三个实参是对象、第二个参数和 0。
- 返回写入前的 `+8`。

`FUN_006da938`、`FUN_006da95c`、`FUN_006da980` 把 `+0x44` 里的对象和记录指针传给它，伪代码没有使用返回值。

`FUN_004bddd4`，Evidence `ev_8bc05e050945ba60b80723b2530dba7d63a69e6d08e20859d198185678704999`。下标大于或等于 `+8` 时调用 `FUN_004bdce8`。否则返回 `*(+4 + 下标 * 4)`。`FUN_006dace0` 用 `*(+0x44 对象的 +8)` 作为循环次数来调用它。

`FUN_004be084`，Evidence `ev_62322b00e795497c7e57d02b4476ab7d5ae1e96c20c25abbb2943f5a9948ac36`。新值小于 `+8` 时调用 `FUN_004bdce8`。新值不等于 `+0xc` 时调用 `FUN_0040de88` 改 `+4` 所指的存储，再把 `+0xc` 写成新值。`FUN_006da384` 在搜索前对 `+0x44` 的对象调用它。

直接读文件：`0xa3ea00` 的第一个双字是 `0xa362f8`，与已经看过的 `TBcQuickIntAlign` 槽 0 相同。该表偏移 `+0x10` 的双字是 `0xa3647c`。这还不是该地址的伪代码。

不把 `FUN_004bdbf0` 叫做插入。

## 18. Quick 虚表槽没有被收成过程

`analyze_function` 对 `0xa363fc`、`0xa36474`、`0xa3647c`、`0xa36488` 都拒绝：该地址没有过程，Ghidra image base 是 `0x400000`。这和早先 `0xa362f8` 未被收成过程是同一类结果。

直接读文件，这四个地址的前 16 字节是：

| 地址 | 前 16 字节 |
|---|---|
| `0xa363fc` | `8B 40 08 E8 FC 31 9D FF C3 8D 40 00 55 8B EC 83` |
| `0xa36474` | `B8 04 00 00 00 C3 8B C0 8B 40 08 E8 90 48 CA FF` |
| `0xa3647c` | `8B 40 08 E8 90 48 CA FF C3 8D 40 00 53 56 57 8B` |
| `0xa36488` | `53 56 57 8B F9 8B F2 8B D8 8B CF 8B D6 8B 43 08` |

指令解码见第 19 节。

## 19. 四个槽的指令

`resolve_containing_procedure` 对这四个地址都是 `found=false`、`reason=not_in_procedure`。

| 地址 | Evidence |
|---|---|
| `0xa363fc` | `ev_5fb8274a9b6ba40eb5af2a1e4ab64952c60d4d3954b3245566d3cfcf38eb8c68` |
| `0xa36474` | `ev_466483f6dc47014b2311d040313706c9e34013812738f58ee348c88fecd4180d` |
| `0xa3647c` | `ev_40f026e3980c321835f627268646125aa19c5374fe6ccdf8a60e6be997d03467` |
| `0xa36488` | `ev_b023bf2decc73ec661bd0b103a14ab79b843ebea7b26ea67f537b5283eb81ef5` |

同一次会话的 `inspect_native_instruction` 逐条结果没有单独的 Evidence ID。

`0xa363fc`，虚表 `+4`：`MOV EAX, [EAX+8]`，`CALL 0x409600`，`RET`。

`0xa36474`，虚表 `+8`：`MOV EAX, 4`，`RET`。EAX 被写成 4。不把 4 叫做记录条数。

`0xa3647c`，虚表 `+0x10`：`MOV EAX, [EAX+8]`，`CALL 0x6dad14`，`RET`。

`0xa36488`，虚表 `+0x14`：先保存 EBX、ESI、EDI。EDI 抄 ECX，ESI 抄 EDX，EBX 抄 EAX，然后把 ECX、EDX 设回原值。接着 `MOV EAX, [EBX+8]`，`CALL 0x6dad1c`，再恢复三个寄存器并 `RET`。

`0x6dad14` 和 `0x6dad1c` 这次没有解码。

## 20. 个数和 16 字节抄出

`FUN_006dad14`，Evidence `ev_02e9ed00bb5da90c9f902bb20eb6b91703253da369ac8f2849d2bf96a8dcc325`。`found=true`，过程名 `FUN_006dad14`，过程体 `0x6dad14` 到 `0x6dad1a`，7 字节。指令没有单独的 Evidence ID：

- `MOV EAX, [EAX+0x44]`
- `MOV EAX, [EAX+8]`
- `RET`

`+0x44` 的 `+8` 就是 `FUN_004bdbf0` 每次加 1 的计数字段。`0xa3647c` 先执行 `MOV EAX, [EAX+8]` 再调用这里。槽 0 把新建对象写在调用者的 `+8`。所以虚方法 `+0x10` 返回的是该对象里已经写入的记录个数。

`FUN_006dad1c`，Evidence `ev_a7a52adc27dfb21a6296c4854f056b42dab1f124b6c2d6b242edabbb05c5302c`。`found=true`，过程体 `0x6dad1c` 到 `0x6dad38`，29 字节。它把进入时的 EAX、EDX、ECX 分别留在 EBX、ESI、EDI，再把 EDX 设回原值，把 EAX 换成 `[EBX+0x44]`，调用 `FUN_004bddd4`。返回值放入 ESI 后，连续四次 `MOVSD`，从 ESI 抄到 EDI。四次各 4 字节，共 16 字节。

`0xa36488` 调用它之前把 EAX 换成 `[EBX+8]`，EDX 和 ECX 保持进入时的值。

`FUN_00a35e78` 的伪代码已经在 Evidence `ev_2ed243197a4c4fb75030b1cabfac7d7dfcd6c61d915e6bb1e1b85dd16507da40`。它用虚方法 `+0x10` 取次数，再用虚方法 `+0x14` 把第 i 条写到 `local_28`。循环里没有别的赋值，接着读 `local_28[0]`、`local_24`、`local_1c`。按这些名字里的栈偏移，`local_24` 在 `local_28` 之后 4 字节，`local_1c` 在之后 12 字节。`local_28[0]` 为 0 走 `0xa36130`，为 1 走 `0xa36134`，为 2 走 `0xa36138`。对象 `+4` 的字节非 0 时，2 改成先后走 `0xa36134` 和 `0xa36130`。

因此读到的种类字节就是这条 16 字节记录的首字节。仍不把 0、1、2 叫做插入、删除或修改。

## 21. 三处字节里只有一处是指令

`0x6d9430`，Evidence `ev_3d7f1b4080352f2cbb1829ae37db0ea7a9a6d35468e4c83c81b0f283c9ddd13c`。`found=false`，`reason=not_in_procedure`。`inspect_native_instruction` 返回 undecodable。文件里的 `C6 40 64 01` 不是这条指令。

`0x6da37c`，Evidence `ev_6328d3782ff8eeac71be33fc51f2ed9adcd763f273444ef62f59af2bf30bc70a`。同样 `not_in_procedure`，并且 undecodable。它在 `FUN_006da384` 入口前 8 字节，不能当成给 `+100` 写 1。

`0x6d950c`，Evidence `ev_adf21f395d943681cec6d27b9bca74ab7f58ad27e66d91fa9ee2abf875e753d1`。`found=true`，落在 `FUN_006d9438`，入口 `0x6d9438`。过程体两段：`0x6d9438`–`0x6d95cf` 和 `0x6d95d7`–`0x6d95e3`，共 421 字节。从 `0x6d950c` 起的指令没有单独 Evidence ID。第一条是 `MOV byte ptr [EBX+0x64], 0`。这是把 `+100` 写成 0，不是写成非 0。

同一段后面可见：用 `[EBX+0x5c]` 和 `[EBX+0x60]` 上的字节做相等比较，下标从 1 起，比较式带 `-1`。随后调用 `0x6d95e4`、`0x6d99f0`、`0x6d9a14`。栈上一个字节为 0 时，对 `[EBX+0x44]` 调用虚方法 `+8`。`0x6d9438` 到 `0x6d950c` 这一段不在这次列表里。

## 22. 字节路径的外层

`FUN_006d9438`，Evidence `ev_845de23400f0c460004561082c8e1835e52c062477913aca271c49943f49d58b`。任一指针为 0 时返回 0。两个指针都非 0 时：

- 先调用 `FUN_006d9d98`。
- 把两个指针存到 `+0x5c` 和 `+0x60`。
- `FUN_006d93b0(param_5, param_4)` 再经 `FUN_006d93a8(..., 0xffffff)`，结果存到 `+0x40`。见第 23 节：前者取较大值，后者取较小值。
- 用 `FUN_004be084` 调整 `+0x44`，再按 `(+0x40 * 2 + 1) * 4` 分配两块内存，指针加上 `(0xffffff - +0x40) * -4`，分别存到 `+0x58` 和 `+0x54`。
- 把 `+100`（十进制，即 `+0x64`）写成 0。这和 `0x6d950c` 的 `MOV byte ptr [EBX+0x64], 0` 是同一处。
- 从下标 1 起，`+0x5c` 与 `+0x60` 上的字节相等就一起前进。再从两侧长度往回，字节相等就一起后退。比较式都带 `-1`。
- 中间已经空了就把成功字节设为 1。否则调用 `FUN_006d95e4(this, 前缀终点 - 1, 另一侧前缀终点 - 1, 后缀起点, 另一侧后缀起点)`。
- 然后调用 `FUN_006d99f0` 和 `FUN_006d9a14`。成功字节为 0 时再调用 `+0x44` 的虚方法 `+8`。
- 最后用 `FUN_00406bd8` 释放两块缓冲区。伪代码返回的是这次释放的结果，不是成功字节。

形状和 `FUN_006da384` 相同，但这里比较的是字节，不是整数。中间段见第 23 节。

## 23. 字节路径的中间段

`FUN_006d93b0`，Evidence `ev_8db0e64175c1e5fe59721629bf9ad503e73b07027c20797bb90aaebffbeaa07e`。返回两个整数里较大的一个。

`FUN_006d93a8`，Evidence `ev_79a5de35a0f749ad58ac21cba125e115aff91bd10105ab42ed2e43737e53ac75`。返回两个整数里较小的一个。因此 `+0x40` 是两侧长度的较大者，并且不超过 `0xffffff`。

`FUN_006d95e4`，Evidence `ev_dbcaf7e3f8240d292ebf9b4b14e8eb2ff60eb27c3305f1b44b7816ed502632cc`。控制和 `FUN_006da530` 相同：成功字节从 1 开始；第五个参数等于第二个时调用 `FUN_006d9d28`，第四个整数是 0；否则第四个等于第三个时，第四个整数是 1；长度差为奇数或偶数时递归；两个区间长度都是 1 时第四个整数是 2 并返回 1。`+100` 不是 0 就返回 0。轮次用完则成功字节改成 0。

和整数版不同的是比较宽度。这里用 `char`，下标是 `基址 + 下标` 或 `基址 - 1 + 下标`，不是 `下标 * 4`。向前走时没有 `-1`，向回走时有 `-1`。每轮先调用 `FUN_006d9df4`。上界用 `FUN_006d93a8`。

`FUN_006d9d28` 和 `FUN_006d9df4` 见第 24 节。0、1、2 仍不叫做插入、删除或修改。

## 24. 字节路径把 0、1、2 交出去

`FUN_006d9d28`，Evidence `ev_f723da27506596d0c24ce3afea4a86b41ccabf283d380e758ca2542a7f6a4a87`。第四个参数按字节比较，控制和 `FUN_006dac70` 相同。参数边界仍受关闭的调用约定分析器影响。

- 0：第三个参数的整数值小于或等于第五个参数减 1 时，逐次调用 `FUN_006d9b30`，并把第三个参数加 1。传给它的第三个实参只有第一轮看得到原值，之后变成栈地址，不把它当成输入。
- 1：第二个参数小于或等于第六个参数减 1 时，逐次调用 `FUN_006d9c34(第二个参数)`，并把第二个参数加 1。
- 2：调用一次 `FUN_006d9b30(第二, 第三)`，再调用一次 `FUN_006d9c34(第六 - 1)`。
- 其他值直接返回。

`FUN_006d9df4`，Evidence `ev_b59299f8811570c25f3a7102ac54a94ddcab65b9f409c91b701655cfeaee4942`。`+0x6a` 的 16 位值不是 0 时，调用 `+0x68` 处的代码，实参是 `+0x6c` 的值和对象自己。它不写 `+100`。

`FUN_006d99f0`，Evidence `ev_3e436d2c1f2e92c1b7ddce7757a1037a59cba492154bb9370396261059cde8c1`。先调用 `FUN_006d9a38`。`+0x48` 不是 0 时再调用 `FUN_004bdbf0(+0x44, +0x48)`，然后把 `+0x48` 写成 0。

`FUN_006d9a14`，Evidence `ev_ac4226c6997997a1d519d21ab8da7a09a338eb39a6cca9eeae6efe3fd278c47c`。同样先调用 `FUN_006d9a38`。非 0 字段换成 `+0x4c`。

`FUN_006d9b30`、`FUN_006d9c34` 和 `FUN_006d9a38` 见第 25 节。真正写入 16 字节的函数还没有反编译。

## 25. 字节路径延长或另起记录

`FUN_006d9b30`，Evidence `ev_4fbd7116560a1cf5a14533438293f2e9bb52e9d41363693021bc72ae43e575d8`。对象从 `*(param_4 - 4)` 取出。控制和 `FUN_006daa78` 相同：`+0x48` 对得上就把它的 `+0xc` 加 1，否则先 `FUN_006d99f0` 再 `FUN_006d9a94`。`+0x4c` 为空时也调用 `FUN_006d9a94`。对不上 `+0x4c` 的 `+4` 时先 `FUN_006d9a14` 再 `FUN_006d9a94`。对得上 `+0x50` 的连续条件时只把 `+0xc` 加 1，否则先 `FUN_006d9a38` 再 `FUN_006d9ac8`。`+0x4c` 的 `+0xc` 等于 1 时调用 `FUN_006d9a74`，否则把该 `+0xc` 减 1 并把 `+4` 加 1。`extraout_EDX` 不作为证据。

`FUN_006d9c34`，Evidence `ev_cbfc9c20977f95d58f491ffae66e1f5d8a3452c3d8efd459c524cb6237e40376`。控制和 `FUN_006dab7c` 相同。`+0x4c` 对得上 `+4 + +0xc` 时只加 `+0xc`，这里没有减 1。否则先 `FUN_006d9a14` 再 `FUN_006d9afc`。两侧都空时调用 `FUN_006d9afc`。`+0x48` 对不上 `+4` 时先 `FUN_006d99f0` 再 `FUN_006d9afc`。`+0x50` 对得上时加 `+0xc`，否则先 `FUN_006d9a38` 再 `FUN_006d9ac8`。`+0x48` 的 `+0xc` 等于 1 时调用 `FUN_006d9a54`，否则把 `+0xc` 减 1，并把 `+4` 和 `+8` 各加 1。

`FUN_006d9a38`，Evidence `ev_effe878b81ffb32d9fa08b69d630ad36a4ff008b89481f7bead87c3d5c9cd3d2`。`+0x50` 不是 0 时调用 `FUN_004bdbf0(+0x44, +0x50)`，再把 `+0x50` 写成 0。

新建记录的三个函数见第 26 节。字节路径的首字节也是 0、1、2。

## 26. 字节路径的 16 字节记录

`FUN_006d9a94`，Evidence `ev_d3592c8233e296c93ad11b6352db41a40a9a75e78e27c6ca0a7b8ec6dabc2836`。`FUN_00406bbc(0x10)` 得到 16 字节，指针写到 `+0x48`。首字节是 0，`+4` 是第一个参数，`+8` 是第二个参数，`+0xc` 是 1。

`FUN_006d9afc`，Evidence `ev_277d55fdd41d693d763ca4254389557050a5224fa673d1ffcfe638f364de37f8`。指针写到 `+0x4c`。首字节是 1，`+4` 是第一个参数，`+8` 写成 0，`+0xc` 是 1。第二个参数没有写入。

`FUN_006d9ac8`，Evidence `ev_6c86aec69a10051ae0af59aa1011c00d13d9cdee89c106b05c0112e5245b8b5a`。指针写到 `+0x50`。首字节是 2，`+4` 是第一个参数，`+8` 是第二个参数，`+0xc` 是 1。

`FUN_006d9a74`，Evidence `ev_99fabfb3872bf0e2339bfa6385dd5b4182d08170cc757a2f46174ffe346495df`。对 `+0x4c` 调用 `FUN_00406bd8`，再把该槽写成 0。

`FUN_006d9a54`，Evidence `ev_a78532234f00cabbe8d53db2436ac140dc73fe8ab399a1592ad81dd4fa78727d`。同样释放并清掉 `+0x48`。

字段和整数路径的 `FUN_006da9dc`、`FUN_006daa44`、`FUN_006daa10` 一致。字节路径的首字节同样是 0、1、2。仍不把它们叫做插入、删除或修改。谁选择整数路径、谁选择字节路径，这次没有查调用者。

## 27. 字节外层的调用点

2026-10-28 02:28 的 Ghidra 会话逐条解码了 `0xa36148`。`resolve_containing_procedure` 返回 `found=false`、`reason=not_in_procedure`，Evidence `ev_186cecc84ee598bad2eb02a0c0ef97d956b3773889f22bcce9a8be9a4811f4e4`。因此 `procedure_callers` 不会把这里算进 `FUN_006d9438` 的调用者。下面 43 条指令没有循环，没有单独的 Evidence ID。

`0xa3615f` 是 `MOV EAX, [0x6d8ff0]`，接着 `0xa36164` 调用 `0x6d93b8`，返回值写入 `[EBX+8]`。随后调用 `0xe62fb4`，并把两个整数写到该对象的 `+0x68` 和 `+0x6c`。`0xa36195` 无条件调用 `0x6d9438`。返回字节为 0 时调用 `FUN_0040b2f0`，行号实参是 `0x18b`，两个地址是 `0xa361c8` 和 `0xa36228`。然后 `RET 0xc`。

同一会话里 `0xa3613c` 只有两条指令：`MOV EAX, 1`，然后 `RET`。整数侧对应槽把 EAX 写成 4。这里不把 1 或 4 叫做记录条数。

`0xa362c4` 和 `0xa362d0` 不能解码。不把文件字节写成指令。

直接读同一可执行文件的 VMT，布局与第 4 节相同。槽 0 为 `0xa36148` 的类是 `TBcByteAlign`（`0xa352b0`，16 字节）、`THexMapByteAlign`（`0xd19a20`）和 `TFileSegByteAlign`（`0xe0ad2c`）。`TBcIntAlign`、`TBcIntAlignEx`、`TTextContentIntAlign`、`TDataMapIntAlign` 和 `TBcQuickIntAlign` 的槽 0 仍是 `0xa362f8`。全文件没有别的双字等于 `0xa36148`。文本 Quick 这条已经看过的路径不进入 `FUN_006d9438`。

`0x6d8ff0` 是另一个类名短字符串同为 `TDiff` 的 VMT `0x6d9048` 的自指针，实例也是 116 字节。`0x6d93b8` 是它的槽 14。它和整数路径使用的 `0x6d9f98` 不是同一个 VMT。

## 28. 谁装入整数类，谁装入字节类

2026-10-28 02:36 的同一次会话继续逐条解码。下面的地址没有单独的 Evidence ID。

`0xa3ae1c` 起先看了 90 条，走读在范围上限停下，没有看到返回。其中 `0xa3aebb` 把 DL 写成 1，`0xa3aebd` 是 `MOV EAX, [0xa37f40]`，`0xa3aec2` 调用 `0x4095d0`，返回值写入 `[EBP-0x28]`。`0xa37f40` 是 `TTextContentIntAlign` 的自指针，这个类的槽 0 仍是 `0xa362f8`。这 90 条里没有调用 `0xa36148`、`0xa362f8`、`0x6d9438` 或 `0x6da384`。

`0xd1cd98` 在 `CMP BL, 2` 之后，`0xd1ce9e` 把 DL 写成 1，`0xd1cea0` 是 `MOV EAX, [0xd199c8]`，`0xd1cea5` 调用 `0x4095d0`。`0xd199c8` 是 `THexMapByteAlign` 的自指针。`0xd1ced5` 调用 `0xa36258`。函数在 `0xd1ceef` 执行 `RET`。

`0xe0aff8` 的前 40 条在 `0xe0b066` 停下。`0xe0b01b` 把 DL 写成 1，`0xe0b01d` 是 `MOV EAX, [0xe0acd4]`，`0xe0b022` 调用 `0x4095d0`。`0xe0acd4` 是 `TFileSegByteAlign` 的自指针。`0xe0b066` 调用 `0xa36258`。

`0xa3624c` 是 `TBcByteAlign` 的槽 4，三条指令：`MOV EAX, [EAX+8]`，调用 `0x409600`，然后 `RET`。整数侧 `0xa363fc` 是同一形状。

`0xa36258` 的逐条指令见第 29 节。不把 `0x4095d0` 叫做构造函数名。

## 29. 字节对象进入 FUN_00a35e78

2026-10-28 02:43 的会话解码了 `0xa36258`，45 条指令后 `RET 4`。入口把 EAX、EDX、ECX 存到栈上。EAX 从 2 减到 0，循环两次。每次若指针不是 0，就先减 4 再读出那个双字，否则写成 0。然后 `PUSH 1`，再把两个局部地址之一入栈，再 `PUSH 1`。ECX 和 EDX 换成另两个局部，EAX 换回入口时的 EAX，调用 `FUN_00a35e78`。

两个调用点把这个 EAX 设成刚装入的对象。`0xd1ced2` 使用 `[EBP-0x24]`，那是 `0xd1cea5` 调用 `0x4095d0` 之后写下的值，类引用是 `THexMapByteAlign`。`0xe0b063` 使用 `[EBP-0xc]`，那是 `0xe0b022` 调用 `0x4095d0` 之后写下的值，类引用是 `TFileSegByteAlign`。

因此这两处是带着字节对齐对象去调用 `FUN_00a35e78`。Quick 路径也调用这个函数，但对象是 `TBcQuickIntAlign`。这次没有重开 `FUN_00a35e78` 的伪代码，所以只确认调用前的 EAX，不重新描述它内部的虚调用。

同一会话从 `0xa3af27` 又看了 80 条，仍没有调用 `0xa36148`、`0xa362f8`、`0x6d9438` 或 `0x6da384`。走读没有到返回。

## 30. 虚调用落在第一个参数上

第 29 节没有重开伪代码。这里用的是已经保存的 `FUN_00a35e78`，Evidence `ev_2ed243197a4c4fb75030b1cabfac7d7dfcd6c61d915e6bb1e1b85dd16507da40`。`local_8 = param_1`。槽 0、槽 `+8`、槽 `+0xc`、槽 `+0x10`、槽 `+0x14` 和槽 `+4` 都从 `*local_8` 取出。槽 0 的调用是 `(**(code **)*local_8)(local_8, local_14, param_3)`。

`0xa362b6` 把入口 EAX 原样放回 EAX 再调用它。那份 EAX 在 `0xd1ced5` 和 `0xe0b066` 是刚装入的字节对齐对象，槽 0 为 `0xa36148`。因此这两处进入 `FUN_00a35e78` 后，槽 0 落到字节外层。

`FUN_00a36408`，Evidence `ev_37e38635cb46eb4647bfabb7087f19a8a331ab96405f35c75c63d37854fbc1af`，把自己的第一个参数放在同样的位置调用 `FUN_00a35e78`。Quick 路径上这个对象是 `TBcQuickIntAlign`，槽 0 为 `0xa362f8`。

两侧长度相等时，槽 `+8` 的返回值乘 `*param_5`，再作为 `FUN_004291a8` 的第三个参数。字节槽 `0xa3613c` 把 EAX 写成 1，整数槽 `0xa36474` 把 EAX 写成 4。这里仍不把 1 和 4 叫做记录条数。

## 31. 文本对象进入整数路径

2026-10-28 02:52 的会话补了四段短指令。

从 `0xa3aec7` 到 `0xa3b021` 的已解码指令里，`[EBP-0x28]` 只有一次写入。`0xa3aebd` 读取 `[0xa37f40]`，`0xa3aec2` 调用 `0x4095d0`，`0xa3aec7` 把返回值写入 `[EBP-0x28]`。`0xa37f40` 是 `TTextContentIntAlign` 的自指针。之后到调用前都是读取。`0xa3b017` 把 1 入栈，`0xa3b019` 把 `[EBP-8]` 的地址放进 ECX，`0xa3b01c` 把 EDX 写成 0，`0xa3b01e` 把 `[EBP-0x28]` 放进 EAX，`0xa3b021` 调用 `FUN_00a36408`。

`TTextContentIntAlign` 的槽 0 是 `0xa362f8`。`FUN_00a36408` 把第一个参数交给 `FUN_00a35e78`，后者对第一个参数做槽 0 虚调用。这条文本路径因此进入整数外层，不进入 `0xa36148`。

`0xa36463` 把 `[EBP-4]` 放进 EAX，`0xa36466` 调用 `FUN_00a35e78`。这是 `FUN_00a36408` 体内的那次调用。

`0xa365f7` 把 `[EBP-4]` 放进 EAX，`0xa365fa` 调用 `FUN_00a36408`。`0xd0d439` 把 `[EBP-0x28]` 放进 EAX，`0xd0d43c` 调用 `FUN_00a36408`。这两次各只解码了 6 条，没有看到栈槽里原来装的是哪个对象。

## 32. 数据图也进入整数路径

2026-10-28 03:00 的会话从 `0xd0d3f0` 解码到返回。`MOV DL, 1`，`MOV EAX, [0xd0a488]`，调用 `0x4095d0`，返回值写入 `[EBP-0x28]`。`0xd0a488` 是 `TDataMapIntAlign` 的自指针，它的槽 0 是 `0xa362f8`。中间把 `[EBX+4]` 写到对象 `+0xc`，并把一次比较的结果写到对象 `+4`。`0xd0d439` 再把这个对象放进 EAX，`0xd0d43c` 调用 `FUN_00a36408`。`[EBP-0x28]` 在这之前没有第二次写入。因此数据图这条也进入整数外层。

`0xa365a0` 在调用 `0x4095d0` 之前没有改 EAX，类引用是入口时已经在 EAX 里的值。返回值写入 `[EBP-4]`，`0xa365fa` 用它调用 `FUN_00a36408`。这次没有看到是谁调用 `0xa365a0`，所以不给这个对象起类名。

## 33. Quick 的 Run 没有读 UseCloseness 字段

直接读 VMT。`TBcQuickAlign` 的字段表指针是 0。父类 `TBcAlign` 的字段名是 `FJob`、`FLines`、`FStartIndex`、`FStopIndex`。`FUseCloseness` 出现在 `TBcSmartAlign` 的字段表里，地址 `0xa3eedd`。`TBcQuickAlign` 自己的字段表里没有这个名字。

`FUN_00a3f3e0` 仍是 Evidence `ev_17660dd68868d3f1ffa8bde1867db20749bfecc85c4a58ab5184f35507aaacde`。它构造 `TBcQuickIntAlign` 之后，只调用对象 `+8` 的虚方法 `+0x10`，把返回字节写到新对象 `+4`，然后调用 `FUN_00a36408`。这段伪代码里没有第二个标志，也没有 `UseCloseness` 这个名字。

因此只能说这个 Run 本体没有读该字段。虚方法 `+0x10` 返回的字节后来被 `FUN_00a35e78` 当成对象 `+4` 来测，它是不是界面上的接近匹配，这次仍然没有证据。

## 34. TBcIntAlignEx 和一处 +0x64 写入

2026-10-28 03:10 的会话解码了两处调用。`0xa3589f` 和 `0xa35d21` 都是 `MOV EAX, [0xa35488]`，随后分别在 `0xa358a4` 和 `0xa35d26` 调用 `0xa365a0`。`0xa35488` 是 `TBcIntAlignEx` 的自指针，它的槽 0 是 `0xa362f8`。`0xa365a0` 不改 EAX 就把这个类交给 `0x4095d0`，再把返回的对象交给 `FUN_00a36408`。这两处因此也进入整数外层。

`0x6ebd6f` 是 `MOV byte ptr [EAX+0x64], 1`。`resolve_containing_procedure` 返回 `found=false`、`reason=not_in_procedure`，Evidence `ev_0be65311e5dfb4df1688c75874a45b00f276470d2d605fd4db3e3156380847d2`。下一条指令把 EAX 改成 `[EBP-4]`，所以被写入的是这条指令之前的 EAX。这次没有解码前一条，不能把它说成 `FUN_006da384` 那个对象的 `+100`。

## 35. 0x6ebd6f 不是 diff 对象

2026-10-28 03:17 从 `0x6ebd24` 逐条解码到 `RET`。入口把 EAX 存进 `[EBP-4]`。它读这个对象的 `+0x6c`；是 0 时用 `+0x68` 作 ECX，装入 `[0x49e424]` 所指的 `TFileStream`，调用 `0x4c4c7c`。然后 EAX 仍取 `[EBP-4]`，调用 `0x6ec3b0`。`0x6ebd6c` 再次把 `[EBP-4]` 放进 EAX，`0x6ebd6f` 把 `[EAX+0x64]` 写成 1。后面还读 `+0x78`。

直接读 VMT，`0x6ebd24` 是 `TJvID3Controller`（`0x6e78e4`，132 字节）和 `TJvID3v2`（`0x6f6768`，172 字节）的槽 14。116 字节的 `TDiff` 放不下 `+0x78`。所以这次写成 1 的 `+0x64` 不是 diff 对象的 `+100`。全文件没有直接 `E8` 调用 `0x6ebd24`。

## 36. 模式字节来自文本对象的槽 0

已有伪代码 Evidence `ev_d68f7894738622df293ebd57690b381ea484e2c106bf495c1d51c04f247d7aaf`。`FUN_00a3f02c` 的第一个参数做槽 0 虚调用。返回字节是 1 就构造 `TBcPatienceDiffAlign`，是 2 就构造 `TBcQuickAlign`，其余值构造 `TBcSmartAlign`。这里没有单独比较 0。0 会落到其余值。

`FUN_00a456e8` 的两处调用都先用 `FUN_00a4c6fc(&PTR_LAB_00a43710, 1, ...)` 造出对象，再把这个对象交给 `FUN_00a3f02c`。`0xa43710` 是 `TTextMap2RealignLines`。它和 `TTextMapAlignLines`、`TTextMap2GlobalAlignLines`、`TTextMap3GlobalAlignLines`、`TTextMap3LocalAlignLines` 的槽 0 都是 `0xa4c540`。这两处调用前面没有比较模式字节。

因此还缺的是 `0xa4c540` 会不会返回 0，不是调用者会不会把 0 挡在函数外面。

同一轮在两个 `TDiff` 虚表槽起的 0x800 字节里找 `+0x64` 的字节写入。非 0 的只有 `0x6d9430` 和 `0x6da37c` 的 `C6 40 64 01`，这两处先前已经不能解码成指令。写成 0 的是 `0x6d950c` 和 `0x6da458` 的 `C6 43 64 00`。这不是全程序搜索。

## 37. 槽 0 把源字节 0 原样返回

2026-10-28 03:34 和 03:40 的两次会话解码了 `0xa4c540`。这是第 36 节那些文本类的槽 0。

`MOV EAX, [EBX+4]`，调用 `0xa5d924`，再读返回对象的 `+0x1c` 字节。然后 `SUB AL, 1`：

- 源字节是 0 时进位，`0xa4c55b` 把 EAX 清成 0 并返回。
- 源字节是 1 时 `0xa4c55f` 把 AL 写成 1 并返回。
- 源字节是 2 时 `0xa4c563` 把 AL 写成 2 并返回。
- 其他值 `0xa4c567` 把 AL 写成 3 并返回。

`FUN_00a3f02c` 只把 1 和 2 分开。返回 0 或 3 都构造 `TBcSmartAlign`。所以源字节 0 不会在槽 0 被改成别的算法号，它进入分发后走 Smart。

`0xa5d924` 这次没有解码。`+0x1c` 上的字节还不能叫做 `aaNone` 或 Unaligned，只是数值和枚举顺序一致。

## 38. 源字节是 FAlignKind

2026-10-28 03:49 的会话解码了 `0xa5d924` 和 `0x4098f4`。

`0xa5d924` 把入口 EAX 保存后读取 `[EAX+0x48]`，再把 `[0xa33180]` 放进 EDX，调用 `0x4098f4`，然后返回。`[0xa33180]` 的双字是 `0xa331d8`，类名是 `TTextRules`。

`0x4098f4` 保存入口 EAX。对象是 0 时直接返回它。否则用这个对象和 EDX 里的类再调用 `0x4098d0`。返回字节不是 0 就跳过后面的调用。是 0 时把 AL 写成 `0xa`，调用 `0x406d58`。两条路最后都把保存的 EAX 返回。

所以检查通过时，`0xa5d924` 返回的仍是 `[self+0x48]` 那个指针。槽 0 接着读它的 `+0x1c`。

`TTextRules` 的字段表在名字 `FAlignKind` 前面放着偏移 `0x1c`。类型指针 `0xa324ec` 指向的记录里，种类字节是 3，短字符串是 `TTextAlignKind`。第 3 节已经记下这个枚举从 `alignNone` 开始。值 0 因此对应枚举的第一项，槽 0 返回 0，分发构造 `TBcSmartAlign`。

五个槽 0 为 `0xa4c540` 的类，实例字节分别是 12、12、36、24、16，都小于 `0x48`。指令却读 `[EAX+0x48]`。还不能把这个偏移说成这些小类声明出来的字段。

## 39. +0x48 在会话上，不在小类上

`0xa4c540` 的第一条数据读取是 `[EBX+4]`，然后把这个指针交给 `0xa5d924`。`TTextMapAlignLines` 的字段 `FSession` 偏移是 4，类型记录的名字是 `TTextSession`。`TTextMap2GlobalAlignLines`、`TTextMap2RealignLines`、`TTextMap3GlobalAlignLines`、`TTextMap3LocalAlignLines` 的父类都是它。

`0xa5d924` 读的 `[EAX+0x48]` 是这个会话对象，不是那五个小类。`TTextSession` 实例 404 字节。它的父类链经过 `TLineFileSession`、`TFileSession` 到 `TSession`。`TSession` 的字段 `FRules` 偏移是 `0x48`，类型记录的名字是 `TBaseRules`。`TTextRules` 的父类就是 `TBaseRules`。

因此第 38 节的检查是在会话的 `FRules` 上做的。通过后仍返回这个指针，槽 0 读到的 `+0x1c` 是 `TTextRules.FAlignKind`。五个小类放不下 `+0x48`，是因为那个偏移不在它们身上。

## 40. Quick 抄走的字节

2026-10-28 04:02 的会话解码了三个短函数。

五个 `TTextMap` 类的虚方法 `+0x10` 都是 `0xa4c5c0`。它把 `[EAX+4]` 交给 `0xa5d924`，再把 EDX 写成 1，调用 `0x82eec8`。`+4` 是第 39 节的 `FSession`。

`0x82eec8` 用 EDX 作下标。它先调用对象虚方法 `+0x30`，再用原下标减去返回值，然后读 `[EAX+8]` 所指的那个字节。`TTextRules`、`TBaseRules`、`TSsPropListPersistent` 的槽 `+0x30` 都是 `0x82eec4`，指令是 `XOR EAX, EAX` 后返回。没有子类改这个槽。因此下标仍是 1。

`TSsPropListPersistent` 偏移 8 的字段名是 `FBools`。`TTextRules` 继承它。所以文本这条读的是 `FBools` 的第 1 个字节。Quick 的 Run 把行对象虚方法 `+0x10` 的返回字节写到新对齐对象 `+4`。这里还没有名字对上 `UseCloseness`。

`TBcAlignLines` 自己的槽 `+0x10` 是 `0xa3f35c`，只把 EAX 清成 0 后返回。行对象如果不是那五个文本类，Quick 抄到的就是 0。

## 41. 下标 1 是 NeverAlignDiffs

`TTextRules` 的属性记录里，名字前面依次是 `Index`、`Default`、`NameIndex`。`SkewTolerance` 的 `Default` 是 2000，和帮助里的默认歪斜容差相同，用来核对这个布局。

类型名是 `Boolean`、取值函数是 `0x82eec8` 的属性：

| 属性 | Index | Default |
|---|---|---|
| `CompareEndings` | 0 | 0 |
| `NeverAlignDiffs` | 1 | 0 |
| `OrphansAlwaysSig` | 2 | 0 |
| `UseCloseness` | 3 | 1 |

第 40 节的指令把 EDX 写成 1 再调用 `0x82eec8`，虚方法 `+0x30` 返回 0，所以读的是下标 1。上表里只有 `NeverAlignDiffs` 是这个下标。`UseCloseness` 不是。

另外一组布尔属性 `CaseSig`、`EmbeddedWSSig`、`LeadWSSig`、`NonWSSig`、`TrailWSSig` 的取值函数是 `0xa3468c`，不走这条。

## 42. 空白和大小写读 `FBools` 的 4 到 8

2026-10-28 04:25 的指令和属性记录对上了。

`0xa3468c` 的四条指令是 `AND EDX, 0x7f`、`ADD EDX, 4`、`CALL 0x82eec8`、`RET`。五个调用点都在 `FUN_00a3d988` 里。这个函数的已记录范围是 `[0xa3d988, 0xa3daea)`，共 355 字节。

| 调用点 | 传入 DL | 写入 |
|---|---|---|
| `0xa3d9d6` | 0，`XOR EDX, EDX` | `[EBP-1]` |
| `0xa3d9f5` | 1 | `[EBP-1]` |
| `0xa3da11` | 2 | `[EBP-1]` |
| `0xa3d9b7` | 3 | `[EBP-1]` |
| `0xa3da92` | 4 | `[EBP-2]` |

同一套属性记录里，名字长度字节前面依次是 `NameIndex`、`Default`、`Index`。`SkewTolerance` 的 `Default` 仍是 2000，`NeverAlignDiffs` 的 `Index` 仍是 1，和第 41 节核对过的布局相同。取值函数是 `0xa3468c` 的五个布尔属性：

| 属性 | `Index` | `Default` | 加 4 后的 `FBools` |
|---|---|---|---|
| `LeadWSSig` | 0 | 0 | 4 |
| `EmbeddedWSSig` | 1 | 0 | 5 |
| `TrailWSSig` | 2 | 0 | 6 |
| `NonWSSig` | 3 | 1 | 7 |
| `CaseSig` | 4 | 0 | 8 |

第 40 节已经看到虚方法 `+0x30` 返回 0，所以 `ADD EDX, 4` 之后的下标没有再被改掉。这五个调用点传入的 DL 就是上表的 `Index`。

`FUN_00a33fa0` 对语法元素索引 6 和 9 返回 0。这里的 6 只是 `TrailWSSig` 调整后的 `FBools` 下标，两边数字相同，没有调用者把这个下标交进 `FUN_00a33fa0`。索引 6 和 9 仍然没有名字。`NonWSSig` 的 `Default` 字段是 1，只说明属性记录里的默认值，还没有看到构造时写入的字节。

## 43. 四个负索引读空白，0 则直接返回

2026-10-28 04:40 对照指令。`FUN_00a3d988` 的范围仍是先前记录的 355 字节函数。入口把 `ESI` 设成 -1。它从调用者压进来的 EBP 读取两个值：`[EBP-4]` 是索引，`[EBP-8]` 是对象。

索引先加 4。结果是 0、1、2、3 时分别走下面四段，其他值跳到 `0xa3da1d`。四段都是同一串调用：`0x9ffd78`、`0xa5d924`、`0xa3468c`，然后把 AL 写入 `[EBP-1]`，再跳到 `0xa3da73`。`0x9ffd78` 只有 `MOV EAX, [EAX+0x28]` 和 `RET`。`0xa5d924` 仍是第 39 节那个读 `FRules` 的函数。

| 索引 | DL | 属性 |
|---|---|---|
| -4 | 3 | `NonWSSig` |
| -3 | 0 | `LeadWSSig` |
| -2 | 1 | `EmbeddedWSSig` |
| -1 | 2 | `TrailWSSig` |

`0xa3da73` 把 `[EBP-2]` 写成 0。`[EBP-1]` 是 0 就返回。否则 `ESI` 仍是 -1 时，用 DL=4 再读一次 `CaseSig`，把结果放进 `[EBP-2]`。函数最后用 `MOVZX EAX, word [EBP-2]` 返回。所以这四个负索引不是把空白开关原样返回：开关是 0 时返回 0，不是 0 时返回 `CaseSig`。

其他索引才进入 `0xa3da1d`。那里调用 `FUN_00a33d28`，并把 AL 写入 `[EBP-1]`，然后也进入 `0xa3da73`。这条路径会先改 `ESI`，所以不会再走上面的 `CaseSig` 短路。`ESI` 不是 -1 时还有后续分支，这一节没有往下命名。

唯一的直接调用点是 `0xa3dc4e`。调用前把索引写入调用者的 `[EBP-4]`，从 -4 开始，每圈加 1，返回值按字写入 `[base+index*2+8]`。进入这个循环的条件还没有命名。语法元素索引 6 和 9 仍然没有名字。

## 44. 元素索引小于 11 时读 `TTextFormat` 的 `FBools`

2026-10-28 04:48。`ESI` 不是 -1 时，`FUN_00a3d988` 不走第 43 节的 `CaseSig` 短路。`EBX` 从 0 增加到 2。每一圈把会话对象虚方法 `+0xc0` 的 `EDX` 设成当前 `EBX`。返回字节是 0 就试下一个。不是 0 时，用同一个 `EBX` 调用 `0xa5d244`。

`0xa5d244` 先调用 `0xa010ec`，再把返回的对象和类型指针 `0xa2a088` 交给 `0x4098f4`。`0xa2a088` 的类名是 `TTextFormat`，实例 0x60 字节。父类依次是 `TLineFileFormat`、`TFileFormat`、`TSsPropListPersistent`。检查通过后，`0x4098f4` 仍返回这个对象。`0xa2c2b0` 的 `EAX` 是它，`EDX` 是 `ESI` 里的元素索引。这个索引也是交给 `FUN_00a33d28` 的那个索引。

`0xa2c2b0` 在索引小于 0 时断言。索引小于 11 时把 `EDX` 改成索引加 15，调用 `0x82eec8`。`TTextFormat` 把虚方法 `+0x30` 放在 `0xa2c12c`，指令是 `MOV EAX, 9` 后返回。上面三个父类的这个槽仍是 `0x82eec4`，返回 0。因此这里的下标是索引加 15 再减 9，也就是索引加 6，读的是 `TTextFormat` 从 `TSsPropListPersistent` 继承的 `FBools`。

索引大于等于 11 时进入 `0xa2ae28`。这一节不命名那个函数，也不命名 `EBX` 的 0、1、2。语法元素 6 和 9 仍没有名字。这两个数都小于 11，所以若 `ESI` 就是它们，读到的是 `FBools` 的 12 和 15。这只是下标，不是名称。而且只有某一圈的 `+0xc0` 返回非 0 时才会读。

## 45. 会话槽 `+0xc0` 对 2 返回 0

2026-10-28 04:53。第 44 节调用的是会话对象虚方法 `+0xc0`。槽上的函数按类分开：

| 类 | 地址 |
|---|---|
| `TTextSession`、`TTextCompareSession`、`TTextEditSession`、`TLineFileSession`、`TFileSession` | `0xe0996c` |
| `TTextMergeSession` | `0xa5dd7c` |
| `TSession` | `0xdfb414` |

`0xe0996c` 只有三条指令：`SUB DL, 2`、`SETB AL`、`RET`。`EDX` 的低字节小于 2 时返回 1，等于 2 时返回 0。第 44 节把 `EBX` 当作这个 `EDX`。所以 `EBX` 是 0 或 1 时会继续去读 `FBools`，`EBX` 是 2 时这一圈被跳过。

`0xa5dd7c` 是 `MOV AL, 1` 后返回。合并会话不会用这个槽挡下 0、1、2 里的任何一圈。`0xdfb414` 是 `XOR EAX, EAX` 后返回，`TSession` 自己的这一圈直接是 0。

对齐对象 `+0x28` 上的会话到底是比较会话还是合并会话，这一节还不能断定。0、1、2 仍然没有名字。

## 46. 十一名称表还对不上索引 6 和 9

2026-10-28 04:59。数据里有一张 11 项的字符串指针表，从 `0x145c224` 起，每项相隔 4 字节。字面量都以 `U+0002` 开头，后面的字符是：

| 表下标 | 字符 |
|---|---|
| 0 | `Keyword` |
| 1 | `Identifier` |
| 2 | `Number` |
| 3 | `String` |
| 4 | `Directive` |
| 5 | `EnvironmentVar` |
| 6 | `Comment` |
| 7 | `Operator` |
| 8 | `Label` |
| 9 | `LineNum` |
| 10 | `Indent` |

`0x894d15` 的指令是 `MOV EBX, [EAX*4 + 0x145c228]`。`EAX` 来自对象 `+0x2c8` 的那个字节，中间没有减 1。基址比表头多 4 字节，所以字节 0 取到的是 `Identifier`，不是 `Keyword`。字节 5 才取到 `Comment`，字节 8 才取到 `LineNum`。

第 44 节的分支界限也是 11，和这张表的项数相同。但这里的下标已经错了一格，还没有指令把 `FUN_00a33fa0` 的索引 6 或 9 送进这张表。6 和 9 仍然没有名字。

## 47. 返回的是一个字，高字节仍是标志

2026-10-28 04:59 的伪代码证据是 `ev_a04b32decb8ca951a52da7a643b709cfd590762f06debe2b34294995ec36969e`。它和前面的指令一致，并补上返回值的高字节。

入口把局部索引用 -1。调用者栈上的索引是 -4、-3、-2、-1 时，传给 `0xa3468c` 的第二参数分别是 3、0、1、2。其它负数会用 `TextContent.pas` 的行号 `0x993` 断言。其余索引走 `0xa2bbd4` 和 `FUN_00a33d28`，和 43、44 节相同。

返回前的指令是 `MOVZX EAX, word [EBP-2]`。低字节是 `[EBP-2]`，高字节是 `[EBP-1]`。`[EBP-1]` 里一直是刚才读到的标志。标志是 0 时两个字节都是 0。标志不是 0 且局部索引仍是 -1 时，低字节改成 `CaseSig`，高字节仍是那个标志。元素路径命中时，低字节改成 1，高字节也仍是那个标志。循环从 0 到 2，和伪代码里的 `iVar4` 一致。

所以第 43 节说负索引非 0 时返回 `CaseSig`，只说中了低字节。调用点 `0xa3dc4e` 用 `MOV word ptr [EDX], AX` 把整个字写进去。

## 48. `TDiff` 的 +100 是 `fCancelled`

2026-10-28 05:04。有两个类名都是 `TDiff` 的 VMT，`0x6d9048` 和 `0x6d9f98`，实例都是 `0x74` 字节。字段表分别在 `0x6d9088` 和 `0x6d9fd8`，布局相同。记录是类型指针、偏移、短名称。偏移 `0x64` 的名字是 `fCancelled`，类型指针 `0x401000`，指向的类型名是 `Boolean`。`0x64` 就是十进制 100。

所以先前说的 116 字节对象 +100，字段名是 `fCancelled`，不是一个未命名的差异种类。`0x6ebd6f` 仍然不是它。谁把这个布尔量写成非 0，这一节还没有调用点。

## 49. `Cancel` 把 `fCancelled` 写成 1

2026-10-28 05:07。两个 `TDiff` 的发布方法表里，名字 `Cancel` 前面的代码指针分别是 `0x6d9430` 和 `0x6da37c`。这两处都是 `MOV byte ptr [EAX+0x64], 1` 然后 `RET`。`EAX` 是这个方法的 Self，0x64 是第 48 节的 `fCancelled`。

同一个表里，`Execute` 的代码指针是 `0x6d9438` 和 `0x6da384`。两个函数开头都把 `EAX` 抄进 `EBX`。`0x6d950c` 和 `0x6da458` 把 [`EBX`+0x64] 写成 0。所以 `Execute` 会把取消标志清掉。

在代码段里没有找到直接 CALL 到这两个 `Cancel` 函数的指令。目前只看到方法表里的指针。

## 50. 读名称表的字节是进度条的 FState

2026-10-28 05:10。第 46 节那个字节来自对象偏移 `0x2c8`。字段记录里，类型指针 `0x88857c` 后面就是这个偏移，短名称是 `FState`。字段表属于类 `TUiProgressBar`，实例大小 `0x2d4`。读它的函数从 `0x894c7c` 开始，方法指针在 `0x888794`。

所以这个字节不是 `FUN_00a33fa0` 使用的语法元素索引。不能凭这张表把 6 叫成 `Comment`，也不能把 9 叫成 `LineNum`。

## 51. 元素索引是语法项的 `FElement`

2026-10-28 05:13。`TFileContent` 的字段里，+0x20 是 `FFormat`，声明类型 `TFileFormat`；+0x28 是 `FSession`，声明类型 `TFileSession`。`0xa3dc64` 只做 `MOV EAX, [EAX+0x20]` 后返回，`0x9ffd78` 只做 `MOV EAX, [EAX+0x28]` 后返回。`TTextContent` 继承这两个字段。第 45 节的虚调用对象，声明类型是 `TFileSession`，还不能据此分成比较会话或合并会话。

`TTextFormat` 的 +0x54 是 `FGrammar`，类型 `TTextGrammar`。`TTextGrammar` 和父类 `TSsPropPersistentList` 的实例都是 `0x14` 字节，`TTextGrammar` 自己的字段表指针是 0。父类 `FCount` 在 +8，`FItems` 在 +0xc。`0x82e9d0` 先读 +0xc，再取 [EAX+EDX*4]。`0xa2bbd4` 用 +8 做上界，然后调用它。

`TTextGrammarItem`.`FElement` 是 +8 的整数，类型指针 `0x40109c`。它的 `Create` 在 `0xa2b08c`，里面有 `MOV dword ptr [ESI+8], -1`。对齐函数从语法列表项的 +8 取值，交给 `FUN_00a33d28`；局部索引的初值也是 -1，用来走空白路径。6 和 9 仍是这个整数里的两个值，还没有名字。

## 52. 0、1、2 是 `FContents` 的三个指针

2026-10-28 05:20。`0xa010ec` 把会话和索引原样交给 `0xe08d4c`。索引不是 3 时，后者调用 `0xe088e0`，再读返回对象的 +0x20。`0xe088e0` 只有 `AND EDX, 0x7f` 和 `MOV EAX, [EAX+EDX*4+0x90]`。

`TFileSession` 的字段表里，`FContents` 的偏移是 `0x90`，下一个字段 `FCritSect` 的偏移是 `0x9c`。中间 12 字节正好是三个指针。所以索引 0、1、2 取出的是这三个指针，不是插入、删除或修改。随后的 +0x20 是 `TFileContent`.`FFormat`。

索引 3 会落到 `0x9c`，`0xe08d4c` 对 3 走另一条，不使用这张表。0、1、2 各自对应哪一侧，这一节还没有名字。

## 53. 0、1、2 是 `fsLeft`、`fsRight`、`fsCenter`

2026-10-28 05:40。直接读 `BCompare.exe` 的发布方法表、类型记录和这三处指令，不是 Ghidra 伪代码。

`TFileSession` 的发布方法从 `0xdf69cf` 的 `Create` 起，按每条记录开头的长度字串下去。这条链里有三个和侧别有关的方法：

| 方法 | 代码 | 和第二参数有关的类型 |
|---|---|---|
| `GetContents` | `0xe088e0` | 参数 `ASide`，`0xdf16f4` 指向 `TFileInSide` |
| `SideToPtr` | `0xe08170` | 参数 `ASide`，`0xdf1644` 指向 `TFileSide` |
| `PtrToSide` | `0xe07c00` | 返回类型同样是 `0xdf1644`；参数名是 `APtr` |

`GetContents` 的返回类型指针 `0xdf5608` 指向 `TFileContent`。`SideToPtr` 的返回类型和 `PtrToSide` 的 `APtr` 都是 `Pointer`（`0x4010e4` 指向 `0x4010e8`）。

`TFileSide` 的类型记录在 `0xdf1648`。种类字节是 3，最小值 0，最大值 3。记录里按这个范围写下的短名字是 `fsLeft`、`fsRight`、`fsCenter`、`fsOutput`，单元名是 `BcSession`。`0xdf1644` 里的指针指回 `0xdf1648`。

`TFileInSide` 的类型记录在 `0xdf16f8`。种类字节也是 3，最小值 0，最大值 2。它的 BaseType 槽就是 `0xdf1644`，所以 0、1、2 用的是上一张表的前三个名字，不含 `fsOutput`。

`GetContents` 只有三条指令：`83 E2 7F`、`8B 84 90 90 00 00 00`、`C3`。先 `AND EDX, 0x7f`，再 `MOV EAX, [EAX+EDX*4+0x90]`。`EDX` 的低字节是这个方法的第二参数。因此 `TFileInSide` 的 0、1、2 分别取 `+0x90`、`+0x94`、`+0x98`。字段表里起点 `+0x90` 的名字是 `FContents`，下一项 `FCritSect` 在 `+0x9c`。`FContents` 的类型指针是 0，这条字段记录没有给出数组类型名。

`SideToPtr` 先 `CMP DL, 3`。相等时读 `[EAX+0xb0]`，字段名是 `FOutput`，类型名是 `TFileOutput`。不相等时同样把 `EDX` 和 `0x7f` 相与，再读 `[EAX+EDX*4+0x90]`。`TFileSide` 里 3 的名字是 `fsOutput`。这条指令没有把 3 当成 `FContents` 的第四格。读到的指针是 0 时调用断言，字符串是 `Assertion failure` 和 `C:\BCBuild\BCompare\Source\Bc\BcSession.pas`，行号立即数是 `0x17e2`。

`PtrToSide` 先把参数和 `[EAX+0xb0]` 比较，相等就返回 3。否则从 0 起比较 `[EAX+index*4+0x90]`。找到之后如果下标大于 2，就用同一源文件断言，行号立即数是 `0x177d`。能正常返回的内容下标只有 0、1、2。

所以第 52 节的三个指针可以对上名字：0 是 `fsLeft`，1 是 `fsRight`，2 是 `fsCenter`。`fsOutput` 在 `FOutput`，不在这三格里。`AND EDX, 0x7f` 清掉的高位，这一节还没有别的指令说明它是什么。语法元素 6 和 9 仍然没有名字。

## 54. 侧别 3 会先在 0、1、2 里选一格

2026-10-28 05:56。`dumpbin /DISASM` 读 `0xa5aa28` 和 `GetSpecs`，不是 Ghidra 伪代码。

五个文本会话的虚方法槽 `+0xc4` 都是 `0xa5aa28`：`TTextSession`（`0xa562dc`）、`TTextEditSession`（`0xa59510`）、`TTextCompareSession`（`0xa5989c`）、`TTextMergeSession`（`0xa59cf4`）、`TTextPatchSession`（`0xa5a3a4`）。父类 `TFileSession` 和 `TLineFileSession` 的同一槽是 `0xe05528`，只有 `XOR EAX, EAX` 和 `RET`，返回 0。这个槽没有发布方法名。

第二参数的低字节是侧别。不是 3 时，`0xa5aafc` 直接用这个侧别调用 `GetConverted`（`0xe088ec`）。是 3 时先选出 0、1 或 2，再调用它。`GetConverted` 先调用 `GetContents`，再返回对象 `+4` 的字节。字段表里内容 `+4` 的名字是 `FConverted`，类型是 Boolean。

选出用的是 `GetSpecs`（`0xe096e4`）。发布记录里参数名是 `ASide`，类型指针 `0xdf1644` 指向 `TFileSide`；返回类型和第三个参数都指向 `string`（`0x4012b8`）。侧别不是 3 时，它调用 `GetContents`。内容指针是 0 就对第三个参数调用 `0x40b4a4`；否则把内容 `+0x2c` 交给 `0x40b884`，这个字段是 `FSpec`。侧别是 3 时，把 `FOutput`（`+0xb0`）的 `+0x10` 交给同一个函数，`TFileOutput` 的这个字段也叫 `FSpec`。槽 `+0xc4` 随后比较写回去的双字是不是 0。

侧别是 3 时的选择：

1. `fsLeft` 的 `FSpec` 是 0，`fsRight` 的也是 0，选 2。左是 0、右不是 0，选 1。
2. 左不是 0。`fsCenter` 或 `fsRight` 的 `FSpec` 是 0，选 0。
3. 三个 `FSpec` 都不是 0 时比较 `FConverted`。左和右相等，选 0。否则中间和右相等，也选 0。否则左和中相等，选 1；不相等，选 2。

选出的侧别交给 `GetConverted`。字节是 0 时，槽返回 0。不是 0 时再调用 `0xa5d244` 和 `0xa2c17c`。前者先调用第 52 节的 `0xa010ec`。后者对返回对象做虚调用 `+0x4c`。这个字节等于 3 时槽返回 1，否则返回 0。`+0x4c` 返回 3 的含义还没有名字。

## 55. 低字节 3 是 `convertDFM`

2026-10-28 05:58。`dumpbin /DISASM` 读 `0xa2c17c`、`0xa003c8` 和 `0xa5d244`，属性记录直接读可执行文件。不是 Ghidra 伪代码。

`0xa2a030` 里的双字是 `0xa2a088`，自指针指向自己，类名是 `TTextFormat`。`0xa5d244` 先调用第 52 节的 `0xa010ec`，再把这个虚表交给 `0x4098f4`。返回对象接着被 `0xa2c17c` 使用。

`0xa2c17c` 只有一条实质指令：`CALL dword ptr [EDX+0x4C]`，`EDX` 是对象自己的虚表。`TTextFormat`、`TLineFileFormat` 和 `TDataFormat` 的槽 `+0x4c` 都是 `0xa003c8`。这个函数是 `MOV EAX, [EAX+0x38]` 后返回。`TLineFileFormat` 的字段表里，`+0x38` 的名字是 `FConvertKindInt`，类型记录是 `Integer`。`TTextFormat` 继承这个字段。

`TTextFormat` 的发布属性 `ConvertKind` 在 `0xa2a4ea` 一带。类型槽 `0xa28904` 指向 `0xa28908`，种类字节 3，短名字 `TTextConvertKind`。取值函数就是 `0xa2c17c`。这个枚举最小值 0，最大值 12。按记录顺序，3 的名字是 `convertDFM`，前后两项是 `convertAppAnsi` 和 `convertMSWord`。

所以第 54 节里“虚调用 `+0x4c` 的低字节等于 3 才返回 1”，比的就是 `FConvertKindInt` 的低字节。枚举第 3 项是 `convertDFM`。字段类型记录仍是 `Integer`，这条指令没有先把整数收成枚举范围。

## 56. 6 是 `CommentCaseSig`，9 是 `LineNumCaseSig`

2026-10-28 06:08。`dumpbin /DISASM` 读 `0xa2c2b0`、`0x82eec8`、`0xa3d988` 和 `0xa33d28`。属性记录直接读 `TTextFormat` 的类型信息。不是 Ghidra 伪代码，也不是第 46 节那张进度条名称表。

`TTextFormat` 有 11 个属性的取值函数都是 `0xa2c2b0`。属性记录里的 `Index` 是：

| `Index` | 属性 |
|---|---|
| 0 | `KeywordCaseSig` |
| 1 | `IdentifierCaseSig` |
| 2 | `NumberCaseSig` |
| 3 | `StringCaseSig` |
| 4 | `DirectiveCaseSig` |
| 5 | `EnvironVarCaseSig` |
| 6 | `CommentCaseSig` |
| 7 | `OperatorCaseSig` |
| 8 | `LabelCaseSig` |
| 9 | `LineNumCaseSig` |
| 10 | `IndentCaseSig` |

`0xa2c2b0` 在索引小于 0 时断言，行号立即数是 `0x4fc`，源文件字符串是 `TextFormat.pas`。索引小于 11 时执行 `LEA EDX, [EBX+0x0F]`，再调用 `0x82eec8`。`0x82eec8` 先调用虚方法 `+0x30`，再用传入的 `EDX` 减去那个返回值，然后读 `FBools` 的这个下标。`TTextFormat` 的槽 `+0x30` 是 `0xa2c12c`，只有 `MOV EAX, 9` 和 `RET`。所以实际下标是索引加 6。索引不小于 11 时改读 `+0x50` 的 `FCustomElementCaseSigs`。

`0xa3d988` 在 `0xa3da53` 把 `MOV ESI, [EAX+8]`。这个 `EAX` 来自 `0xa2bbd4`，第 51 节的 `+8` 是 `FElement`。`0xa3dacb` 把 `ESI` 放进 `EDX`，`0xa3dacd` 调用 `0xa2c2b0`。因此 `FElement` 是 6 时读的是 `CommentCaseSig`，是 9 时读的是 `LineNumCaseSig`。

同一个 `FElement` 还在 `0xa3da69` 交给 `0xa33d28`。`0xa33d53` 把它放进 `EDX`，`0xa33d57` 调用 `0xa33fa0`。发布方法名是 `TTextElementSigList.GetItemsDefault`，代码指针就在 `0xa326be`。它先减 6，相等就返回 0；再减 3，相等也返回 0；其余非负索引返回 1。所以 6 和 9 的默认类别位是 0，这两项就是 `CommentCaseSig` 和 `LineNumCaseSig`。

## 57. 索引不小于 11 时，在名单里就返回 0

2026-10-28 06:12。`dumpbin /DISASM` 读 `0xa2ae28` 和 `0xa2a914`。字段名来自 `TTextCustomElementCaseSigList` 的字段表。不是 Ghidra 伪代码。

`GetElementCaseSigs`（`0xa2c2b0`）在索引不小于 11 时，把 `EDX` 保持为这个索引，把 `EAX` 换成 `[ESI+0x50]`，再调用 `0xa2ae28`。`TTextFormat` 的 `+0x50` 是 `FCustomElementCaseSigs`，类型是 `TTextCustomElementCaseSigList`。

`0xa2ae28` 的发布名字是这个列表类的 `GetItems`，代码指针在 `0xa28adc`。索引小于 11 时它先断言，行号立即数是 `0x1de`，源文件是 `TextFormat.pas`。通过之后调用 `0xa2a914`，再执行 `XOR AL, 1`。

`0xa2a914` 读列表的 `FCount`（`+8`）和 `FItems`（`+0xc`，`TIntegerDynArray`）。它按折半把索引和 `FItems` 里的整数比较：大于就往右，小于就往左，相等就把返回字节写成 1。找不到就保持 0。所以索引在这张整数表里时，`GetItems` 返回 0；不在时返回 1。这里没有给大于等于 11 的索引另起名字。

## 58. 类别位是名单和默认值的异或

2026-10-28 06:00。`dumpbin /DISASM` 读 `0xa33d28`、`0xa33898` 和 `0xa3da6b` 到 `0xa3daea`。不是 Ghidra 伪代码。

`0xa5d924` 读会话 `+0x48`，再把虚表 `0xa331d8` 交给 `0x4098f4`。这个虚表的类名是 `TTextRules`，`+0x48` 是它继承的 `FRules`。`0xa3da66` 接着读这个对象的 `+0x20`，字段名是 `FElementSigs`，类型是 `TTextElementSigList`。`0xa3da6b` 把 `FElement` 交给 `0xa33d28`。

`0xa33d28` 的发布名字是这个列表的 `GetItems`，代码指针在 `0xa3263a`。它先调用 `0xa33898`。那一段和上一节的折半一样，读的是列表自己的 `FCount`（`+8`）和 `FItems`（`+0xc`）。索引在表里返回 1，不在返回 0。然后 `0xa33d57` 用同一个索引调用 `GetItemsDefault`，再 `XOR AL, DL`。所以返回字节是“在名单里”和默认类别位的异或。6 和 9 的默认值是 0，其余已检查的非负索引默认值是 1。在名单里就把这个默认值翻过来。

`0xa3da70` 把这个字节写到 `[EBP-1]`。`0xa3da73` 先把 `[EBP-2]` 写成 0。`[EBP-1]` 是 0 时直接跳到 `0xa3dae2`，不再调用 `GetElementCaseSigs`。不是 0 时才走第 56 节那个按侧别读 `CaseSig` 的循环，命中就把 `[EBP-2]` 写成 1。函数最后 `MOVZX EAX, word [EBP-2]`。低字节是这个 `CaseSig` 结果，高字节仍是刚才的异或结果。

## 59. 返回字写入 `FHandlings`

2026-10-28 06:05。`dumpbin /DISASM` 读 `0xa3db88`。字段和记录来自类型信息。不是 Ghidra 伪代码。

`TTextContent` 的发布方法 `ProcessNeedRun` 在 `0xa3db88`。第三参数是 3 时，对 `FFormat` 调用 `0x82eff4`，`EDX` 是 `0x1a`。`TTextFormat` 的属性 `TabSize` 就是这个取值函数，`Index` 是 26。结果写入 `FLines` 的 `+0x8c`。第三参数是 4 时，取 `FFormat` 的 `+0x54`，也就是 `FGrammar`，用它的 `FCount` 加 4 再乘 2，调用 `0x406bbc` 分配这块字节，指针写入 `FLines` 的 `+0x88`。

`FLines` 在 `TLineFileContent` 的 `+0x58`，声明类型是 `TLineFileList`。那个类的实例只有 `0x7c` 字节。`TTextContent.LinesClass`（`0xa3de40`）返回 `0xa37668`，这是 `TTextContentLineList` 的自指针。这个子类的实例是 `0x94` 字节，`+0x88` 的名字是 `FHandlings`，类型 `PTextHandlingArray`；`+0x8c` 的名字是 `FTabSize`。上面两个写入偏移和这两个字段一致。

循环从 -4 写到语法项个数减 1。每一项调用 `0xa3d988`，把返回的字写进 `[基址+索引*2+8]`。索引 -4 正好落在分配块的开头。`TTextHandling` 是 2 字节的记录，偏移 0 的字段名是 `CaseSig`，偏移 1 的字段名是 `Sig`，类型记录都是 `Boolean`。返回字的低字节因此对着 `CaseSig`，高字节对着 `Sig`。

## 60. `GetIsSig` 按语法项下标读 `FHandlings`

2026-10-28 06:08。`dumpbin /DISASM` 读 `0xa3a050` 和 `0xa3a10f`。不是 Ghidra 伪代码。

`TTextContentLineList` 的发布方法链里有 `GetIsSig`（`0xa3cfe4`）。它把 Self 交给 `0xa3a050`。这个函数没有单独的发布名字。`0xa3a117` 从一张表里取出 `EBX`。`EBX` 不小于 0 时，`0xa3a134` 用它调用 `0xa2bbd4`，再读语法项的 `+8`，也就是 `FElement`。

`0xa3a194` 读 Self 的 `+0x88`，这是 `FHandlings`。`0xa3a19a` 取 `[基址+EBX*2+8]` 的那个字节，`0xa3a1d3` 取 `[基址+EBX*2+9]`。第 59 节的分配把索引 -4 放在块首，所以索引 `EBX` 的字就从 `+8` 开始。低字节是 `CaseSig`，高字节是 `Sig`。这两个字节被抄进 `GetIsSig` 正在填的输出记录。这里还没有看到它们怎样决定一行是否对齐。

## 61. `GetIsSig` 看的是 `Sig` 字节

2026-10-28 06:11。`dumpbin /DISASM` 读 `0xa3cfe4`、`0xa3a19a` 和 `0xa4a037`。不是 Ghidra 伪代码。

`GetIsSig` 的行号参数小于 0 时断言，行号立即数是 `0x8eb`，源文件是 `TextContent.pas`。它调用 `0xa3a050` 填一张动态数组，再从最后一条记录往前看。每条记录 24 字节。字节 `+0xD` 不是 0 就停，返回 1；一路都是 0 就返回 0。

`0xa3a050` 把 `CaseSig` 写到 `数据指针 + EDI*24 - 0x18`，把 `Sig` 写到 `数据指针 + EDI*24 - 0x0B`。前者是第 `EDI-1` 条记录的偏移 0，后者是同一条记录的偏移 `0xD`。所以 `GetIsSig` 停下来看的那个字节，就是这里写下的 `Sig`。它没有读 `CaseSig` 所在的偏移 0。

`0xa4a042` 和 `0xa4a054` 对两个行号各调用一次 `GetIsSig`。两次返回的字节不同时，`0xa4a07d` 把 `EDX` 设成 2，对 `TTextRules` 调用 `0x82eec8`。这个类的槽 `+0x30` 是 `0x82eec4`，只有 `XOR EAX, EAX` 和 `RET`，所以读的是 `FBools` 下标 2。属性 `OrphansAlwaysSig` 的 `Index` 是 2，取值函数也是 `0x82eec8`。随后调用 `0xa49ef0`。这一节还没有展开那个函数。

## 62. 两个标志都是 0 时，等级字节直接是 5

2026-10-28 06:13。`dumpbin /DISASM` 读 `0xa49ef0`。表字节直接读 `.data`。不是 Ghidra 伪代码。

`0xa49ef0` 把入口的 `AL` 留在 `[EBP-1]`，`DL` 留在 `[EBP-2]`。它先对两侧各取一次行列表，调用 `0x7b71d8`，把两个 64 位返回值相加，写到调用者帧上那个对象的 `+0x38` 和 `+0x3c`。`0x7b71d8` 在对象 `+0x38` 是 0 时返回低双字 `0x7fffffff`、高双字 0；不是 0 时返回那个指针的 `+0x50` 和 `+0x54`。

两个入口字节都是 0 时，等级字节直接写成 5，不再比较。否则调用 `TTextContentLineList.CompareTo`（`0xa3bd44`），把返回值 `AND EAX, 0x7f`，再查 `0x145dd94` 的字节表。表的前五项是：

| 下标 | 字节 |
|---|---|
| 0 | 0 |
| 1 | 3 |
| 2 | 4 |
| 3 | 4 |
| 4 | 5 |

这个等级字节若大于调用者 `[EBP-11]` 里的旧值，就替换旧值。函数返回 1 当且仅当等级字节等于 5，否则返回 0。`CompareTo` 的返回值除了被这张表使用，这一节还没有命名。

## 63. `CompareTo` 返回 4 时等级表给出 5

2026-10-28 06:15。`dumpbin /DISASM` 读 `0xa3bd44` 和 `0xa38248`。不是 Ghidra 伪代码。

`CompareTo` 最后是 `MOV EAX, EBX` 再 `RET 4`。看到的 `BL` 只有 1 和 4。`0xa3bdbd` 把 `BL` 写成 1 后跳到 `0xa3bf81`，那里直接返回。进入这条的条件是：对第一侧调用 `0x7bdbe0` 得到非 0，并且栈上的参数小于 0，或者对另一侧再调用 `0x7bdbe0` 也得到非 0。`0x7bdbe0` 在行号小于 0，或虚方法 `+0x1c` 返回 0 时自己返回 1。

记录条数不同时，`0xa3be97` 把 `BL` 写成 4。条数相同就逐条调用 `0xa38248`。它比较两条 24 字节记录的 `+4`；`+4` 是 -1 时还比较 `+8`；再比较偏移 0 的字节和偏移 `0xD` 的字节。有一项不同就返回 0。`CompareTo` 看到 0，或两条记录偏移 `0x14` 的字不同，就把 `BL` 写成 4。偏移 0 是上一节的 `CaseSig`，偏移 `0xD` 是 `Sig`。

第 62 节的表把返回值 1 映成等级 3，把返回值 4 映成等级 5。所以记录里的 `CaseSig` 或 `Sig` 不一致时，等级字节成为 5，`0xa49ef0` 返回 1。返回值 1 映成的等级 3 不等于 5，那次调用返回 0。

## 64. 行不存在时 `CompareTo` 走返回 1

2026-10-28 06:17。`dumpbin /DISASM` 读 `0x7bdbe0` 和 `0x7bdd24`。发布方法名来自 `TSsEditLineList` 的方法表。不是 Ghidra 伪代码。

`TTextContentLineList`、`TTextLineList`、`TLineFileList` 和 `TSsEditLineList` 的虚方法槽 `+0x1c` 都是 `0x7b8f80`。方法表里这个代码指针后面的名字是 `Exists`。

`0x7bdbe0` 在行号小于 0，或 `Exists` 返回 0 时，自己返回 1。否则再对行号加 1 调用 `Exists`。这次返回非 0，函数返回 0。返回 0 时，行号必须等于 `0x7bd908` 的结果减 1，不然用 `SsEditLineList.pas` 断言，行号立即数是 `0x5fc`。通过之后调用 `0x7bdd24`，把它的返回值交出去。

`0x7bdd24` 用 `0x7bdd80` 取那一行。对象第一个双字不是 0，或 `+4` 的字节不是 0，就返回 0；两个都是 0 才返回 1。

第 63 节那条提前返回 1 的路径，就是 `0x7bdbe0` 返回非 0。它不比较 `CaseSig` 和 `Sig`。

## 65. 等级字节写进 `FCompareInfo` 每条记录的偏移 6

2026-10-28 06:20。`dumpbin /DISASM` 读 `0xa4a171` 和 `0xe087dc`。不是 Ghidra 伪代码。

对齐函数在 `0xa4a171` 结束。它把 `[EBP-11]` 的等级字节放进 `EDX`，取对象 `+0x58`，调用 `0xe08810`。`0xe08810` 把这个字节放进 `CL`，把 `DL` 改成 2，再调用 `0xe087dc`。

`0xe087dc` 的发布名字是 `TFileSession.SetCompareStatus`。它先把索引和 `0x7f` 相与。然后把 `CL` 写到 `[Self+索引+0x84]`。`CL` 等于 4 时，第二处改写 3，否则仍写 `CL`，地址是 `[Self+索引+0x8c]`。这次索引是 2，所以两个地址是 `+0x86` 和 `+0x8e`。

`FCompareInfo` 在 `+0x80`，下一项 `FContents` 在 `+0x90`，中间 16 字节。元素类型 `TFileCompareInfo` 的记录长度是 8，所以这是两项。`+0x86` 是第一项的偏移 6，`+0x8e` 是第二项的偏移 6。记录里有名字的字段只有偏移 0 的 `ConflictCount` 和偏移 4 的 `Status`。偏移 6 没有字段名。


## 66. 侧别 2 写入的字节是 `TFileCompareStatus`，但不是 `Status` 字段

2026-10-28 06:36。类型记录来自 `BCompare.exe` 的 `TFileCompareStatus`、`TFileSide`、`TFileInSide` 和 `TFileCompareInfo`。`dumpbin /DISASM` 读 `0xe087dc`、`0xe08810` 和 `0xe08780`。不是 Ghidra 伪代码。

`TFileCompareStatus` 在 `0xdf5c00`。种类字节是 3，序数类型字节是 1，最小值 0，最大值 5，基类型槽指向它自己。按序数排列的名字是 `fcsUnknownMod`、`fcsBinaryNoMod`、`fcsBinaryMod`、`fcsNoMod`、`fcsInsigMod`、`fcsSigMod`。单位名是 `BcSession`。

`SetCompareStatus` 的代码在 `0xe087dc`。方法签名紧跟在这个地址后面：结果类型槽是 0；参数 `ASide` 的类型槽指向 `TFileInSide`；参数 `AValue` 的类型槽指向 `TFileCompareStatus`。`TFileInSide` 在 `0xdf16f8`，最小值 0，最大值 2，基类型是 `TFileSide`。`TFileSide` 的 0 到 3 是 `fsLeft`、`fsRight`、`fsCenter`、`fsOutput`，所以侧别 2 是 `fsCenter`。

指令把 `EDX` 和 `0x7f` 相与，把 `CL` 写到 `[Self+侧别+0x84]`。`CL` 等于 4 时先改成 3，再写到 `[Self+侧别+0x8c]`。对齐收尾的 `0xe08810` 把进来的值放进 `ECX`，把侧别写成 2，然后调用它。侧别 2 的两个地址是 `+0x86` 和 `+0x8e`。

`TFileCompareInfo` 长度是 8。字段表有两项：偏移 0 的 `ConflictCount`，类型槽指向 `Integer`；偏移 4 的 `Status`，类型槽是 0。`+0x86` 是第一条的偏移 6，`+0x8e` 是第二条的偏移 6。偏移 6 没有字段名。侧别 0 才会写到偏移 4 那个名叫 `Status` 的字段。这条对齐路径用的是侧别 2，所以没有写那个字段。

`AValue` 的低字节按 `TFileCompareStatus` 的序数存放。4 是 `fcsInsigMod`，第二处改写后的 3 是 `fcsNoMod`。第一处保持调用时的低字节。这条指令没有把序数 1 或 2 单独写出来。

`GetCompareStatus` 在 `0xe08780`，签名里的返回类型槽也是 `TFileCompareStatus`。它先读 `[Self+EDX低字节*8+0x86]`。`EDX` 低字节是 0 时，读到的就是上面第一处写入的字节；是 1 时，读到的是第二处。

## 67. 本类的 `GetCompareStatus` 只交回偏移 6

2026-10-28 06:39。`dumpbin /DISASM` 读 `0xe08780` 和 `0xe0996c`。VMT 用类型信息核对。不是 Ghidra 伪代码。

`GetCompareStatus` 先把 `[Self+EDX低字节*8+0x86]` 放进栈上的返回字节。接着把 `DL` 写成 2，用对象第一个双字调用槽 `+0xC0`。返回值不是 0 才继续读偏移 4 和偏移 5，并留下较大的那个字节。

`TFileSession` 的类型信息在 `0xdf7f20`，紧跟着的类指针是 `0xdf622c`。这块表自己的自指针也是 `0xdf622c`，所以这就是它的 VMT。槽 `+0xC0` 的代码是 `0xe0996c`：`SUB DL, 2`，然后 `SETB AL`。`DL` 小于 2 时 `AL` 为 1，否则为 0。这次 `DL` 是 2，`AL` 为 0。

`AL` 为 0 时，`GetCompareStatus` 跳到 `0xe087d2`，把刚才那个偏移 6 的字节作为返回值。偏移 4 和偏移 5 的比较不会执行。整个文件里指向 `0xdf622c` 的只有这个自指针和类型信息里的类指针，没有看到另一个 VMT 把父类指到这里。

## 68. 记录偏移 `0x14` 的字是行内一个 UTF-16 码元

2026-10-28 06:42。`dumpbin /DISASM` 读 `0xa3a050`、`0xa3a147`、`0x7be1e0`、`0x40b884`、`0x40b3f8` 和 `0xa3bed2`。不是 Ghidra 伪代码。

`0x7bdd80` 取回的那一行，第一个双字交给 `0x40b884`。这个函数在需要新副本时调用 `0x40b3f8`。`0x40b3f8` 按字符数乘 2 分配，把 `[EAX-8]` 写成 1，`[EAX-4]` 写成字符数，在字符区末尾写一个 0 字，并把 `[EAX-0Ah]` 写成 2。这是 UnicodeString 的分配，不是普通的双字节动态数组。

行对象 `+5` 是另一块动态数组，元素 8 字节。`+0` 是第 60 节用来读 `FHandlings` 的那个整数；小于 0 时不查语法项。`+4` 是内层循环的起点。还有下一项时，终点是下一项的 `+4`；最后一项的终点是字符串长度加 1。循环变量从这个起点走到终点，不含终点。

每一圈把 `[字符串+(循环变量-1)*2]` 的一个字写进 24 字节记录的偏移 `0x14`。按 Delphi 字符串从 1 起算，这就是该下标上的 UTF-16 码元。同一段语法项里的连续下标共用第 60 节那个整数，但每个下标各有一条记录。

`CompareTo` 在 `0xa3bed2` 用 `MOVZX` 取出这个字，再和另一侧同一条记录的偏移 `0x14` 比较。`0xa38248` 已经返回非 0、而这两个字不同时，`0xa3bee4` 把 `BL` 写成 4。第 62 节的表把返回值 4 变成等级 5。第 66 节里等级 5 的枚举名是 `fcsSigMod`。这一节没有给这个字另起字段名。

## 69. 等级不是 5 时，`0xa49ef0` 还改两个行号双字

2026-10-28 06:44。`dumpbin /DISASM` 读 `0xa49ef0`、`0xa49e88` 和 `0xa4a0b1`。不是 Ghidra 伪代码。

`0xa49ef0` 把刚算出的等级和 5 比较。等于 5 时不调用 `0xa49e88`，返回 1。不等于 5 时，入口 `AL` 不是 0 就用 `AL=0` 调用 `0xa49e88`，入口 `DL` 不是 0 就用 `AL=1` 再调用一次。

`0xa4a0b1` 在 `GetIsSig` 返回 0 时用 `AL=1`、`DL=0` 调用 `0xa49ef0`。`0xa4a0c2` 在 `GetIsSig` 返回非 0 时用 `AL=0`、`DL=1` 调用。返回值不是 0 就跳到 `0xa4a0f9`。那里如果 `[EBP-11]` 已是 5，就离开循环，到 `0xa4a171` 去写等级。

`0xa49e88` 的参数低字节是 0 或 1。它把外层函数的 `[EBP-8+参数*4]` 加 1。等级字节是 3 时，这次加 1 之后就返回。不是 3 时，把这个双字和 `0x7f` 相与，当作行号调用虚槽 `+0x1C`，再调用 `GetIsSig`。槽 `+0x1C` 返回 0，或 `GetIsSig` 返回非 0，循环就停。否则再把同一个双字加 1，继续用新行号调用这两个函数。

## 70. 对齐函数开始时等级是 3，两个行号都是 0

2026-10-28 06:45。`dumpbin /DISASM` 读 `0xa49fe0`、`0x7b720c` 和 `0xa3dc70`。不是 Ghidra 伪代码。

`0xa49fe0` 是第 65 节那个在 `0xa4a171` 结束的函数。入口先把 `[EBP-11]` 写成 3，再把 `[EBP-8]` 和 `[EBP-4]` 都写成 0。第 66 节里序数 3 的名字是 `fcsNoMod`。第 62 节只在新等级字节更大时才替换旧值，所以后来的 0 或 3 不会盖掉这个 3，大于 3 的才会盖掉。

接着对 `DL=0` 和 `DL=1` 各调用一次 `0xa4bfbc`，再调用 `0x7b720c`，把两个 64 位返回值相加，写到入口 `EDX` 所指对象的 `+0x40` 和 `+0x44`。`0xa4bfbc` 取 `Self+0x58`，交给 `0xa5d0c8`，再返回那个结果的 `+0x58`；`0xa3dc70` 就是这一条 `MOV EAX, [EAX+0x58]`。`0x7b720c` 在对象 `+0x38` 为 0 时返回 0；不是 0 时返回那个指针所指对象的 `+0x58` 和 `+0x5c`。

## 71. 侧别 0 和 1 取的是 `FSession.FContents` 里的 `FLines`

2026-10-28 06:50。`dumpbin /DISASM` 读 `0xa49fe0`、`0xa4bfbc`、`0xa01070`、`0xe088e0`、`0x4098f4` 和 `0x4099d8`。字段表来自类型记录。不是 Ghidra 伪代码。

`0xa49fe0` 的方法名是 `TTextMap.ProcessInfoOnly2Run`。`TTextMap` 的字段 `FSession` 在 `+0x58`，类型槽指向 `TFileSession`。`0xa4bfbc` 把这个字段和侧别交给 `0xa5d0c8`。`0xa01070` 再调用 `0xe088e0`：侧别和 `0x7f` 相与后，返回 `[对象+侧别*4+0x90]`。这就是 `FContents` 的对应格。入口用的侧别是 0 和 1，也就是 `fsLeft` 和 `fsRight`。

`0x4098f4` 用 `TTextContent` 的 VMT 调用 `0x4098d0`。对象是空就返回空。`0x4099d8` 沿着 `[VMT-0x30]` 再取一次指针去比较；对上了返回原对象，对不上就用 `AL=0x0a` 调用 `0x406d58`。`TTextContent` 的这条父链落到 `TLineFileContent`。该类实例长度是 `0x64`，所以 `+0x58` 还在父类范围内。字段表把这个偏移叫做 `FLines`，类型是 `TLineFileList`。`0xa3dc70` 读的就是这个双字。

## 72. 两侧 `FStreamSize` 相加写入 `AJob.FProgressTotalSize`

2026-10-28 06:53。`dumpbin /DISASM` 读 `0x7b720c`。字段和父类来自类型记录与 VMT。不是 Ghidra 伪代码。

`TLineFileList` 的父类链是 `TSsEditLineList`、`TSsLineList`。`TSsLineList` 的实例长度是 `0x44`，字段 `FParser` 在 `+0x38`，类型是 `TStreamLineParser`。`0x7b720c` 在这个指针为 0 时返回 0。不是 0 时返回 `FParser` 的 `+0x58` 和 `+0x5c`。该字段名是 `FStreamSize`，类型种类字节是 16，名字是 `Int64`。下一项 `FTgtStream` 在 `+0x60`，所以这 8 个字节就是这一个整数。

`ProcessInfoOnly2Run` 的第二个参数名是 `AJob`，类型是 `TJob`。两侧取回的 `Int64` 相加后写到 `AJob` 的 `+0x40` 和 `+0x44`。这个字段名是 `FProgressTotalSize`，类型槽和 `FStreamSize` 相同，也是 `Int64`。下一项 `FResult` 在 `+0x48`。

## 73. 两侧 `GetIsSig` 不同且 `OrphansAlwaysSig` 非 0 时，等级直接成为 5

2026-10-28 06:55。`dumpbin /DISASM` 读 `0xa4a037`、`0xa4a0cc` 和 `0xa5d924`。不是 Ghidra 伪代码。

`0xa4a0cc` 用 `[EBP-8]` 对侧别 0 的行列表调用虚槽 `+0x1C`。返回 0 就离开循环。再用 `[EBP-4]` 对侧别 1 调用同一个槽。返回非 0 才回到 `0xa4a037`。

`0xa4a037` 对这两个行号各调用一次 `GetIsSig`。两个返回字节相同就用 `AL=1`、`DL=1` 调用 `0xa49ef0`。返回非 0 就跳到 `0xa4a0f9`；是 0 就回到 `0xa4a0cc`。第 69 节说过，入口两个字节都不是 0 且等级不是 5 时，`[EBP-8]` 和 `[EBP-4]` 都会被推进。

两个返回字节不同时，取 `FSession` 的 `+0x48`。字段名是 `FRules`，类型槽指向 `TBaseRules`。`0xa5d924` 再用 `TTextRules` 的 VMT 做第 71 节那种检查。然后 `EDX=2` 调用 `0x82eec8`，这就是第 61 节的 `OrphansAlwaysSig`。这个字节不是 0 时，用 `AL=0`、`DL=0` 调用 `0xa49ef0`。第 62 节里这两个入口字节都是 0，等级直接写成 5，并且不会调用 `0xa49e88`。随后无条件跳到 `0xa4a0f9`。那里看到等级已是 5，就到 `0xa4a171` 结束。

## 74. 等级未到 5 时，先把还存在的一侧单独走完

2026-10-28 06:56。`dumpbin /DISASM` 读 `0xa4a0f9` 到 `0xa4a171`。不是 Ghidra 伪代码。

`0xa4a0f9` 看到 `[EBP-11]` 已经是 5，就直接到 `0xa4a171` 写等级。不是 5 时，先用 `[EBP-8]` 对侧别 0 调用虚槽 `+0x1C`。

这一侧返回非 0，就用 `AL=1`、`DL=0` 调用 `0xa49ef0`。返回非 0 就去写等级。返回 0 就再查这一侧；还在就重复同一次调用，不在就去写等级。第 69 节里，只有 `AL` 不是 0 时才会推进 `[EBP-8]`。

侧别 0 已经不在时，改用 `[EBP-4]` 对侧别 1 做同样的事，调用参数是 `AL=0`、`DL=1`。这一侧也不在，就不再调用，直接写等级。所以配对循环停下以后，只有还存在的那一侧会继续被单独推进。

## 75. `TTextSession` 在 `+0xAD` 为 1 时调用 `ProcessInfoOnly2Run`

2026-10-28 06:59。`dumpbin /DISASM` 读 `0xa5b1b4`、`0xe06c84` 和 `0xe06b3c`。类和字段来自 VMT 与类型记录。不是 Ghidra 伪代码。

`0xa5b1b4` 是虚方法槽 `+0xE4`。`TTextSession`、`TTextEditSession`、`TTextCompareSession`、`TTextMergeSession` 和 `TTextPatchSession` 的这个槽都指向它。前四个类的实例长度是 `0x194`，`TTextPatchSession` 是 `0x1A4`。

除 `TTextMergeSession` 外，这些类的槽 `+0xC0` 都是 `0xe0996c`。`DL` 为 2 时它返回 0，所以 `0xa5b1e3` 的跳转不会发生。`TTextMergeSession` 的槽 `+0xC0` 是 `0xa5dd7c`，这一节没有展开。

返回 0 之后还要看对象 `+0xAD` 的字节是不是 1。不是 1 就转到 `0xa5b23d`，那里循环的是 0、1、2 三个侧别，不会调用 `ProcessInfoOnly2Run`。是 1 时，只对侧别 0 和 1 调用 `0xa5d0c8` 与 `0xe04a08`。`0xe04a08` 先调用虚槽 `+0x18`；返回值小于 0 就返回 0。否则从对象 `+0x3C` 起检查这个数加 1 个字节，有一个不是 0 才返回 1。返回 1 时再调用 `0xe03ca8`，`CL` 为 1。

然后取 `+0x14C`。这个字段名是 `FMap`，类型是 `TTextMap`。`0xe06b3c` 在 `CL` 为 1 时用 `0xe575c8` 所指的类建立对象，该类是 `TSimpleJob`，父类是 `TJob`。调用前把新对象的 `+0x58` 写成 0，再以 `EAX=FMap`、`EDX=新对象` 调用 `ProcessInfoOnly2Run`。这就是第 72 节的 `Self` 和 `AJob`。

## 76. `FNeeds` 前 5 个字节有非 0 时，先清空 `FJobErrorMsg`

2026-10-28 07:02。`dumpbin /DISASM` 读 `0xe04a08`、`0xa3de48`、`0xe03ca8` 和 `0x40b4a4`。字段来自 `TFileContent`。不是 Ghidra 伪代码。

`TTextContent` 继承 `TLineFileContent`，再继承 `TFileContent`。`FNeeds` 在 `+0x3C`，类型名是 `TBooleanDynArray`。`TTextContent` 的虚槽 `+0x18` 是 `0xa3de48`，它把 `EAX` 写成 4 后返回。

`0xe04a08` 调用这个槽。返回值小于 0 就返回 0。否则把返回值加 1，从 `FNeeds` 的第 0 个字节查到第 4 个字节。有一个不是 0 就返回 1，五个都是 0 才返回 0。

第 75 节在这个返回值不是 0 时调用 `0xe03ca8`。该函数先取内容对象的 `+0x44`，调用 `0x40b4a4`。这个偏移的字段名是 `FJobErrorMsg`，类型名是 `string`。`0x40b4a4` 把存放字符串的双字写成 0，再把原字符串 `[-8]` 处的引用计数减 1。减到 0 才释放。

## 77. 右侧内容在 `FSpecRightDetect` 非 0 时改写 `FSpec`

2026-10-28 07:05。`dumpbin /DISASM` 读 `0xe03e28`、`0xe04b48` 和 `0xe04c10`。字段来自 `TFileContent` 和 `TFileSession`。不是 Ghidra 伪代码。

`0xe03ca8` 经 `0xe06b3c` 调用 `0xe03e28`，`EAX` 是刚才那个 `TTextContent`。它先看 `FSession` 的 `+0xB8`。这个字段名是 `FSpecRightDetect`，类型是 `Boolean`。是 0 就跳过后面的改写。

不是 0 时调用 `0xe04b48`。该函数从侧别 2 开始向下调用 `0xe088e0`，看 `FContents[侧别]` 是不是当前内容，相等就把这个侧别留在 `EBX` 里返回。`0xe03e28` 要求返回值的低字节是 1，也就是当前内容必须是 `fsRight`。不是 1 同样跳过。

`FSpec` 在内容的 `+0x2C`。它不是 0 时，用行号 `0x11fd` 调用 `0x40b2f0`。是 0 时，再取 `FContents[0]`。左侧的 `FJobErrorMsg` 不是 0，就把局部字符串清掉；是 0 就调用当前内容的虚槽 `+4` 来填写这个字符串。

局部字符串不是 0 时，`0xe04c10` 用 `0x40c950` 和现有 `FSpec` 比较。不相等就用 `0x40b884` 把新字符串写进 `FSpec`，再对 `FSession` 调用 `0x82f064`，`DL` 为 1。随后把 `FNeedsSpecChecked` 写成 1。最后无论字符串是否为空，都把 `FSpecRightDetect` 写成 0。

## 78. `FNeeds` 的非 0 字节会调用 `ProcessNeedRun`，然后被清掉

2026-10-28 07:07。`dumpbin /DISASM` 读 `0xe03f01` 和 `0xa3db88`。不是 Ghidra 伪代码。

`0xe03e28` 写完 `FSpecRightDetect` 之后，或者前面的条件直接跳过来时，都执行 `0xe03f01`。它调用虚槽 `+0x18`。`TTextContent` 这里返回 4，于是循环下标是 0 到 4。

每一项先看 `FNeeds` 的对应字节。是 0 就跳过。不是 0 就用 `ECX` 等于这个下标，调用虚槽 `+8`。`TTextContent` 的这个槽是 `0xa3db88`，也就是第 59 节的 `ProcessNeedRun`。`EDX` 是 `0xe03e28` 的第二个参数，即 `0xe06b3c` 新建的 `TSimpleJob`。调用返回后，把这个字节写成 0。

`ProcessNeedRun` 先调用 `0x9ff748`，那是 `TLineFileContent` 的同一个槽。然后把 `ECX` 减 3。结果是 0 才进入下标 3 的分支，再减 1 变成 0 才进入下标 4 的分支。下标 0、1、2 直接到 `0xa3dc5e` 返回，不进入第 59 节那两个分支。

## 79. 父类 `ProcessNeedRun` 按下标 0、1、2 分发

2026-10-28 07:08。`dumpbin /DISASM` 读 `0x9ff748`、`0xe0411c` 和 `0xdf8f4c`。不是 Ghidra 伪代码。

`TLineFileContent` 的槽 `+8` 在 `0x9ff748`。它先调用 `TFileContent` 的同一个槽 `0xe0411c`。那里把下标减 1：减出借位就是下标 0，进入 `0xe04155`；结果为 0 就是下标 1，进入 `0xe0452f`；其余下标进入 `0xe045ad`。这一节没有展开后两个地址。

下标 0 时，`FClipStream`（`+0x38`）不是 0 就用行号 `0x123d` 调用 `0x40b2f0`。然后把 `FSpec` 交给 `0xdf8f4c`。它用 `0x40c950` 和 Unicode 字符串 `clipboard://` 比较，不相等再和 `pipe://` 比较。

回到 `0x9ff748` 后，下标再减 1。结果为 0 是下标 1，进入 `0x9ff790`；再减成 0 是下标 2，进入 `0x9ffa10`。其他下标，包括 0、3、4，直接到 `0x9ffb37` 做清理并返回。

下标 1 在 `0x9ff790` 看 `FStream`（`+0x5c`）。不是 0 就用行号 `0x1d0` 调用 `0x40b2f0`。然后取 `FLines` 的 `+0x74`，也就是 `FTmpStream`。

## 80. 下标 2 清掉二进制标志，并选择 `FCodePage`

2026-10-28 07:10。`dumpbin /DISASM` 读 `0x9ffa10`。字符串和字段来自 `TLineFileContent` 与字面量。不是 Ghidra 伪代码。

`FStream` 为 0 时，`EBX` 取自 `0x9ff510(FLines)`。不是 0 时，`EBX` 就是 `FStream`；若 `FSession` 的 `+0xAD` 不是 1，再把 `0x9ff510(FLines)` 的结果放进 `ESI`。`0x9ff510` 先看 `FTmpStream`。这一节没有继续展开它建出的对象。

接着把 `FIsBinary`（`+0x54`）和 `FBinaryEditAllowed`（`+0x48`）都写成 0。`FSpec` 与 Unicode 字符串 `clipboard://` 相等时，`FCodePage`（`+0x4c`）写成 `0xfde9`，也就是 65001，然后跳过后面的选择。

不相等时看 `FCodePageOverride`（`+0x50`）。不是 `-1` 就把这个值抄进 `FCodePage`。是 `-1` 才调用 `0x9ffd74`，它返回 `FFormat`（`+0x20`，类型 `TFileFormat`）。`FFormat` 的 `+0x34` 为 0 时，`FCodePage` 改取 `FFormat` 的 `+0x30`。不是 0 的检测分支这一节没有命名。

## 81. 代码页是 1200 或 1201 时保留，否则可能置 `FIsBinary`

2026-10-28 07:12。`dumpbin /DISASM` 读 `0x9ffa9e` 和 `0x710a08`。不是 Ghidra 伪代码。

`FFormat` 的发布字段停在 `+0x2f` 的 `FNeedsReopen`。`+0x30` 和 `+0x34` 不在这份字段表里。下标 2 在覆盖值是 `-1` 且 `FFormat+0x34` 不是 0 时，用 `EDX=0` 调用 `0x710188`，把返回值写入 `FCodePage`。

`0x710a08` 先把这个代码页减去 `0x4b0`（1200），再减 2。没有借位就返回 0，有借位就返回 1。所以只有代码页等于 1200 或 1201 时返回 1。返回 1 就跳到 `0x9ffb15`，`FIsBinary` 保持刚才写成的 0。

返回 0 时调用 `0x7b2e28`。它再返回 0 也跳到 `0x9ffb15`。不是 0 才把 `FIsBinary` 写成 1，然后继续看 `FSession` 的虚槽 0。`0x710188` 和 `0x7b2e28` 的内部这一节没有展开。

## 82. `0x710188` 先看文件头，再按零字节比例选择 1200 或 1201

2026-10-28 07:13。`dumpbin /DISASM` 读 `0x7100fc` 和 `0x710188`。常量来自 `0x710578`、`0x710584`。不是 Ghidra 伪代码。

`0x7100fc` 把流定位到 0，用虚槽 `+0xC` 读 2 个字节，必要时再读 1 个。前两字节是 `FF FE` 时返回 `0x4b0`（1200）；是 `FE FF` 时返回 `0x4b1`（1201）。前两字节是 `EF BB` 且第三个字节是 `BF` 时返回 `0xfde9`（65001）。都不是就返回 0。返回前再次把流定位到 0。

`0x710188` 先调用它。结果不是 0 就直接作为返回值。调用者传入的 `EDX` 是 0，所以这里不写那个可选输出字节。结果是 0 时，再读流长度。高位是 0 且低位小于 4，就保持返回 0。否则最多读 `0x10000` 个字节到栈缓冲区，读完再把流定位到 0。

然后统计偶数下标和奇数下标上的 0 字节个数。偶数比例是 `2 * 偶数零个数 / 长度`，奇数比例同样计算。`0x710578` 的扩展精度常量是 0.02，`0x710584` 是 0.6。偶数比例小于 0.02 且奇数比例大于 0.6 时，返回 1200。偶数比例大于 0.6 且奇数比例小于 0.02 时，返回 1201。两个都不成立时，继续调用 `0x7105ec`；这一节没有展开那个函数。

## 83. 没有比例命中时，`<?xm` 可以改掉默认的 65001

2026-10-28 07:15。`dumpbin /DISASM` 读 `0x7105ec`、`0x7105a8` 和 `0x7106e6`。字面量在 `0x71072c`、`0x710740`。不是 Ghidra 伪代码。

`0x7105ec` 一开始把返回值设成 `0xfde9`（65001）。它用 `0x7105a8` 在缓冲里找 `<?xm`。找不到就保持 65001，并且输出字节是 0。`0x710188` 看到这个输出字节是 0，就不采用这次返回值，继续后面的判断。

找到 `<?xm` 时，输出字节写成 1，调用者会采用返回值。函数再找 `>`。找不到仍返回 65001。找到后跳过这 4 个字节，再找 `encoding=`。找不到也返回 65001。找到后跳过这 9 个字节和紧跟着的一个引号字节，把引号之间的字节收成字符串，交给 `0x7108a4`。

`0x7108a4` 返回 0，或者它给出的代码页被 `0x710a08` 判成 1200 或 1201 时，返回值仍是 65001。否则返回 `0x7108a4` 写出的那个代码页。`0x7108a4` 的名字表这一节没有展开。

## 84. `0x7108a4` 用 `CompareStringW` 在名字表里找代码页

2026-10-28 07:26。`dumpbin /DISASM` 读 `0x7108a4`、`0x429438`、`0x414fdc`、`0x4468ac`、`0x40c658`、`0x40b65c` 和 `0x40c54c`。导入名来自 `.idata` 的 Hint/Name。不是 Ghidra 伪代码。

`0x4468ac` 是 `jmp dword ptr [0x153809c]`。这个槽的导入名是 `ole32.dll!CoCreateInstance`。调用前，`0x40f574` 若发现 `[EBP-4]` 已有指针，就调用它的虚槽 `+8` 并把这个槽写成 0，返回值仍是 `[EBP-4]` 的地址。随后压入这个地址、`0x1514914` 指向的 GUID、立即数 1、立即数 0，以及 `0x15141b0` 指向的 GUID。两个 GUID 的字节是 `275C23E1-3747-11D0-9FEA-00AA003F8646` 和 `275C23E2-3747-11D0-9FEA-00AA003F8646`。返回值高位不是 0 就离开这条路。

高位是 0 时调用 `0x40c658`。它把 `ECX` 设成源字符串 `[-4]` 的长度，再跳到 `0x40b65c`。那里调用 `0x404e08`，也就是 `oleaut32.dll!SysAllocStringLen`，参数是源指针和这个长度。结果不是 0 才写进 `[EBP-8Ch]`，并用 `0x404e18`（`SysFreeString`）放掉旧值。调用 `0x40c658` 之前压入的缓冲区指针没有被这两个函数弹出。接着压入新字符串和接口指针，调用接口虚槽 `+0x1C`。这一节不给这个槽起方法名。高位是 0 时，把缓冲区起始地址加 4 的那个双字写到调用者传入的代码页指针，返回字节保持进入时的 1。

两条路的高位都不是 0 时，改查全局 `0x1521028`。它在 `.bss`，静态文件里没有这张表。指针不是 0 时，项数取自它前面的双字。下标乘 20 得到一项：`[ESI]` 是名字个数，`[ESI+4]` 是名字指针数组，`[ESI+8]` 是代码页双字。

每个名字交给 `0x429438`。它从两个字符串的 `[-4]` 取出长度。`0x40c54c` 在指针不是 0 时原样返回，是 0 时另取一个指针再加 `0xC`。然后依次压入第二个长度、第二个指针、第一个长度、第一个指针、立即数 1 和 `0x400`。`0x414fdc` 跳到 IAT `0x1537f4c`，导入名是 `kernel32.dll!CompareStringW`。返回值减 2，结果是 0 才算相等。

相等时把该项 `[ESI+8]` 写到代码页指针，返回 1。一项里的名字和后面的项都没有相等结果时，把代码页指针写成 0，返回 0。

## 85. `0x7b2e28` 在控制字节比例大于 0.02 时返回 1

2026-10-28 07:29。`dumpbin /DISASM` 读 `0x7b2e28`、`0x7b2f48` 和 `0x4c26b4`。常量由这 10 个字节按 80 位扩展精度解出。不是 Ghidra 伪代码。

第 81 节的调用把当时的 `EBX` 放进 `EAX`。函数先用两个 0 调用 `0x4c26b4`。它再以 `EDX=0` 和这两个 0 调用对象虚槽 `+0x20`，然后返回。接着调用虚槽 0，长度在 `EDX:EAX`。`EDX` 大于 0，或者 `EDX` 是 0 且 `EAX` 大于 `0xF000` 时，准备读的个数改成 `0xF000`。`EDX` 小于 0 时用刚才第二次调用虚槽 0 得到的 `EAX`，不再封顶。准备读的个数是 0 就返回 0。

虚槽 `+0xC` 按这个个数把字节读进栈缓冲，返回值没有使用。读完再调用一次 `0x4c26b4`。个数大于 1，且前两字节是 `FF FE` 或 `FE FF` 时，直接返回 0。

否则从最后一个字节往前看，不看第 0 个字节。大于等于 `0x20` 的字节不计。`0x09`、`0x0A`、`0x0C`、`0x0D` 也不计。`0x00` 只有前一字节也是 `0x00` 才加 1。`0x1A` 第一次出现不加 1，只留下标记；再次出现才加 1。其余落到 `0x00` 至 `0x08`、`0x0B` 和 `0x0E` 至 `0x1F` 的字节每个加 1。

计数除以准备读的字节数。`0x7b2f48` 的 10 个字节是 `0A D7 A3 70 3D 0A D7 A3 F9 3F`，值是 0.02。商大于 0.02 返回 1，否则返回 0。

## 86. 下标 1 在特殊 `FSpec` 且 `FClipStream` 为 0 时调用 `0xdf90b8`

2026-10-28 07:31。`dumpbin /DISASM` 读 `0xe0452f`、`0xdf8f4c`、`0xdf90b8` 和 `0x7a2728`。字面量是 UTF-16。不是 Ghidra 伪代码。

`0xdf8f4c` 把传入字符串依次和 `clipboard://`、`pipe://`、`stdin://` 比较。有一个相等就返回 1。都不相等时调用 `0x7a2728`。那个函数只有 `XOR EAX, EAX` 和 `RET`，所以这条路返回 0。第 79 节只写了前两个字面量。

下标 1 从 `0xe0452f` 开始。先对 `FSpec` 调用 `0xdf8f4c`。返回 1，并且 `FClipStream`（`+0x38`）是 0 时，把 `FSpec` 交给 `0xdf90b8`。它和 `clipboard://` 相等就装入标识 `0xDF8C54`，和 `stdin://` 相等就装入 `0xDF8CC4`，否则装入 `0xDF8CA4`。装入使用 `0x40fd20`。然后 `DL` 为 1，全局 `0x6fb6c0` 交给 `0x431350`，再调用 `0x40aaa8`。这一节没有证明这两个调用返回后还会执行后面的跳转。

没有进入上面的条件时，再把 `FSpec` 和 `0xE047DC` 处的 `clipboard://` 比较。不相等就到 `0xe045ad`。相等时取 `FSession`（`+0x28`），调用虚槽 `+0x16C`。返回字节是 2 也到 `0xe045ad`。不是 2 时调用 `FClipStream` 的虚槽 0，长度在 `EDX:EAX`。不是 0 就离开。是 0 时用同一个标识 `0xDF8C54`，再走 `0x431350` 和 `0x40aaa8`。

`0xe045ad` 本身是这段函数的清理：弹出异常帧，清掉局部字符串和接口，然后返回。第 79 节说其余下标进入这里。那里没有再读 `FSpec`。

## 87. `+0xAD` 是 `TFileSession.FGenerateLevel`

2026-10-28 07:36。字段来自 `TFileSession` 的发布字段表，类型来自 `0xdf5d40` 的枚举记录。父类链沿用第 39 节。不是 Ghidra 伪代码。

`TFileSession` 在 `+0xAC` 放 `FGenerateFromScript`，在 `+0xAD` 放 `FGenerateLevel`，在 `+0xB0` 放 `FOutput`。`FGenerateLevel` 前面的类型指针是 `0xdf5d3c`，它指向 `0xdf5d40`。那里的种类字节是 3，名字是 `TFileGenerateLevel`。最小值是 0，最大值是 3。四个名字依次是 `genCompareFull`、`genCompareInfo`、`genMergeOutput`、`genMergeOutputForce`。类型数据的第一个字节是 1。下一项字段在 `+0xB0`，所以这个值只占 `+0xAD` 的一个字节，后面两个字节是空隙。

第 39 节已经记下 `TTextSession` 的父类链经过 `TLineFileSession`、`TFileSession`。这两个类自己的字段表里没有另一个偏移 `0xAD`。因此第 75 节比较的那个字节就是 `FGenerateLevel`。等于 1 时，枚举名是 `genCompareInfo`。

## 88. `FFormat` 的 `+0x30`、`+0x34` 在子类字段表里

2026-10-28 07:39。`dumpbin /DISASM` 读 `0x9ffa90`。字段表从各类 VMT 减 `0x38` 的指针读出，实例长度在 VMT 减 `0x28`。父类链沿用已有记录。不是 Ghidra 伪代码。

`TFileFormat` 的实例长度是 `0x34`。它自己的字段停在 `+0x2f` 的 `FNeedsReopen`，没有 `+0x30` 或 `+0x34`。

`TLineFileFormat` 的实例长度是 `0x50`。它自己的字段表把 `+0x30` 叫做 `FCodePage`，把 `+0x34` 叫做 `FCodePageDetect`。它的类型记录名字是 `Boolean`。下一项 `FConvertKindInt` 在 `+0x38`。`TTextFormat` 的实例长度是 `0x60`，自己的字段从 `+0x4c` 的 `FCharPerLine` 开始，这两个偏移不在它自己的表里。

`0x9ffd74` 返回 `FFormat` 之后，`0x9ffa98` 用 `cmp byte ptr [eax+34h], 0` 看这一个字节。是 0 就到 `0x9ffb04`，把 `[eax+30h]` 这个双字抄进内容的 `FCodePage`。不是 0 才用 `EDX=0` 调用 `0x710188`。

## 89. 下标 2 结束时调用 `0x9ff390`

2026-10-28 07:42。`dumpbin /DISASM` 读 `0x9ffa10`、`0x9ffb15` 和 `0x9ff390`。`FLines` 来自 `TLineFileContent` 的字段表，偏移 `+0x58`。不是 Ghidra 伪代码。

`0x9ffa12` 先把 `ESI` 写成 0，再看 `FStream`（`+0x5C`）。是 0 时，`EBX` 只取 `0x9ff510(FLines)`。不是 0 时，`EBX` 就是 `FStream`；随后读 `FSession` 的 `FGenerateLevel`。这个字节不是 1，才把 `0x9ff510(FLines)` 放进 `ESI`。是 1 时 `ESI` 保持 0。

`0x9ffb15` 没有调用会话的虚槽 0。它压入内容对象、`0x9ff65c`、内容对象，以及内容 VMT 的 `+0x1C`。`EAX` 取 `FLines`，`EDX` 取 `EBX`，`ECX` 取 `ESI`，然后调用 `0x9ff390`。`0x9ff390` 先把 `ECX` 里的流压栈，调用 `FLines` 的虚槽 `+0x30`。函数末尾是 `RET 10h`，正好弹掉进入时的 4 个栈参数。

## 90. `TLineFileList` 的虚槽 `+0x30` 是空返回，`+0x68` 叫 `FHasBOM`

2026-10-28 07:44。VMT `0x9fda30` 的类名是 `TLineFileList`，实例长度是 124。虚槽和字段表从这张 VMT 读出。`dumpbin /DISASM` 读 `0x7b8ef0` 和 `0x9ff3e9`。不是 Ghidra 伪代码。

`TLineFileList` 自己的虚槽 `+0x30` 指向 `0x7b8ef0`。那里只做 `PUSH EBP`、`MOV EBP, ESP`、`POP EBP`、`RET 4`，不读被丢掉的那个栈参数。第 89 节的调用走的是对象当时的 VMT。这一节没有枚举子类有没有换成别的函数。

这个类自己的字段表从 `+0x68` 开始，名字是 `FHasBOM`。`0x9ff390` 在返回前执行 `MOV EAX, [EBX+38h]`，再把 `[EAX+21h]` 的一个字节写到 `[EBX+68h]`。`EBX` 是第 89 节的 `FLines`。`+0x38` 上的对象这一节没有命名。

## 91. `0x9ff390` 把解析器的 `FHasBOM` 抄到行表

2026-10-28 07:45。字段来自 `TSsLineList` 和 `TStreamLineParser` 的字段表。`dumpbin /DISASM` 读 `0x9ff3e9`。不是 Ghidra 伪代码。

`TLineFileList` 的父类 `TSsEditLineList` 再继承 `TSsLineList`。`TSsLineList` 的实例长度是 68，`+0x38` 的字段名是 `FParser`。`TStreamLineParser` 的 `+0x21` 是 `FHasBOM`，前一个字段 `FCtrlZIsEOF` 在 `+0x20`，后一个 `FIsMBCS` 在 `+0x22`，所以它是一个字节。

`0x9ff390` 的 `EBX` 是 `FLines`。返回前把 `[EBX+38h]` 的 `[+21h]` 写进 `[EBX+68h]`。前者是 `FParser.FHasBOM`，后者是第 90 节行表自己的 `FHasBOM`。

## 92. `0x9ff474` 从低字节 3 往下找同一份 `FLines`

2026-10-28 07:51。`dumpbin /DISASM` 读 `0x9ff474`、`0xa01148`、`0xa01070`、`0xe088e0`、`0xe0996c` 和 `0xa00f84`。不是 Ghidra 伪代码。

`0x9ff390` 用 `EAX` 等于 `FLines` 调用 `0x9ff474`。函数把这个指针留在 `ESI`，并且只把 `BL` 写成 3。`EBX` 的高字节保持进入时的值；调用前 `EBX` 就是这份 `FLines`，所以数值是原指针的低字节被换成 3，然后每次减 1。

每一步用 `EAX=[FLines+6Ch]`（`FSession`）、`EDX=EBX` 调用 `0xa01148`。返回值等于 `ESI` 才结束，并把当时的整个 `EBX` 当作返回值。`DEC` 后面是 `TEST BL, BL` 和 `JB`。`TEST` 会清掉进位，所以这条 `JB` 不会结束循环。前几次对不上时，低字节会绕回去继续减。

`0xa01148` 先调用会话虚槽 `+0xC0`。`TTextSession` 的这个槽是 `0xe0996c`，指令是 `SUB DL, 2`、`SETB AL`。低字节是 0 或 1 时返回 1，是 2 或更大时返回 0。`TTextMergeSession` 的槽 `0xa5dd7c` 始终返回 1。槽返回 0 时，`0xa01148` 直接返回 0。

槽返回非 0 且 `BL` 是 3 时，`0xa01184` 取会话 `+0xB0` 的 `FOutput`，再返回它 `+0x20` 的双字。否则调用 `0xa01070`。`0xe088e0` 先把 `EDX` 和 `0x7F` 相与，再读 `FContents`（`+0x90`）的对应格。`0xa01148` 返回这格内容的 `+0x58`，也就是 `FLines`。

因此文本会话里，低字节 3 和 2 会被槽挡掉，对不上这份 `FLines`。低字节 1 和 0 才拿 `FContents` 里的 `FLines` 来比。合并会话还会用低字节 3 去比 `FOutput+0x20`。

对上之后，`0x9ff390` 把返回的整个 `EBX` 放进 `EDX`，调用会话虚槽 `+0xF4`。`TTextSession` 和 `TTextMergeSession` 这个槽都是 `0xa00f84`。`BL` 不是 3 时，它仍用 `EDX & 0x7F` 取内容，返回 `+0x4C` 的 `FCodePage`。`BL` 是 3 时，返回 `FOutput+0x1C` 的双字。`+0x1C` 和 `FOutput+0x20` 这一节都没有字段名。

## 93. `TFileOutput` 没有 `+0x1C` 和 `+0x20` 的字段名

2026-10-28 07:54。类来自 VMT `0xdf58cc`，字段表在 `0xdf590a`。实例长度在 VMT 减 `0x28`。不是 Ghidra 伪代码。

`TFileOutput` 的实例长度是 32，父类是 `TObject`。它自己的字段是 `+4` 的 `FFormat`、`+8` 的 `FNeedsSave`、`+0xC` 的 `FSession`、`+0x10` 的 `FSpec`、`+0x14` 的 `FTitle`、`+0x18` 的 `FVcsSpec`。类型记录分别是 `TFileFormat`、`Boolean`、`TFileSession` 和三个 `string`。

`+0x1C` 到 `+0x1F` 还在这 32 个字节里，但字段表没有名字。`+0x20` 已经等于实例长度，不在这个类里面。

第 92 节的 `0xa00f84` 在 `BL` 为 3 时，返回的是 `FOutput+0x1C` 那个没有名字的双字。`0xa01148` 在 `BL` 为 3 时，返回的是 `FOutput+0x20`。那个地址超出 `TFileOutput` 本身。这一节不把它写成字段。

## 94. `0x9ff45c` 取出格式对象，再读 `+0x48`

2026-10-28 07:55。`dumpbin /DISASM` 读 `0x9ff3ba`、`0x9ff45c`、`0xe08d4c` 和 `0xe088e0`。字段沿用 `TFileContent`、`TFileOutput` 和 `TLineFileFormat` 的字段表。不是 Ghidra 伪代码。

`0x9ff45c` 先调用第 92 节的 `0x9ff474`，再把返回值放进 `EDX`，用 `FLines` 的 `FSession` 调用 `0xa010ec`。那个函数只转到 `0xe08d4c`。

`BL` 不是 3 时，`0xe08d4c` 用 `0xe088e0` 取 `FContents[EDX & 0x7F]`，返回内容 `+0x20` 的 `FFormat`。`BL` 是 3 时，返回 `FOutput+4`。`TFileOutput` 的 `+4` 也是 `FFormat`。

回到 `0x9ff390` 后，下一条指令是 `MOVZX EAX, BYTE PTR [EAX+48h]`，然后把这个字节压栈。`TFileFormat` 的实例长度是 `0x34`，自身字段停在 `+0x2f`，所以 `+0x48` 不是它的字段。`TLineFileFormat` 的实例长度是 `0x50`，字段表把 `+0x48` 叫做 `FCtrlZIsEOF`。`TTextFormat` 自己的字段从 `+0x4c` 开始，这个偏移不在它自己的表里。这一节只确定读取的是格式对象的这个字节，没有证明运行时的对象一定是 `TTextFormat`。

## 95. `0x7a77d8` 按 `TStreamLineParser` 的字段填入代码页和 `FCtrlZIsEOF`

2026-10-28 07:57。`dumpbin /DISASM` 读 `0x9ff3c6` 和 `0x7a77d8`。字段来自 `TStreamLineParser` 的字段表，VMT 是 `0x7a7154`，实例长度 124。不是 Ghidra 伪代码。

`0x9ff390` 把 `DL` 设成 1，`ECX` 设成一开始放在 `EDX` 里的那个流，再调用 `0x7a77d8`。`EAX` 取自全局 `0x7a7108`，里面的值是 `0x7a7160`，比 `TStreamLineParser` 的 VMT 晚 12 个字节。`DL` 不是 0 时，函数先调用 `0x409c54`。新对象放在 `EBX`。

`ECX` 写到 `+0x48` 的 `FSrcStream`。随后从栈上取值：一个双字写到 `+0x1C` 的 `FCodePage`；一个字节写到 `+0x20` 的 `FCtrlZIsEOF`；另一个双字先和 `0x10000` 比较，不小于就改成 `0x10000`，再写到 `+0x18` 的 `FCharPerLine`；还有一个双字写到 `+0x60` 的 `FTgtStream`。`+0x68` 的 `FOnCopied` 和 `+0x70` 的 `FOnEndingIgnored` 也从栈上抄入。`+0x6C` 和 `+0x74` 同样被写入，字段表没有这两个名字。

调用点在压入自己的 4 个栈参数之前，先压入虚槽 `+0xF4` 的返回值，再压入第 94 节那个格式字节。按这个压栈顺序，它们分别落到 `FCodePage` 和 `FCtrlZIsEOF`。`FCharPerLine` 和 `FTgtStream` 来自更早的栈值。`FLines` 虚槽 `+0x30` 可能弹掉一个参数，所以这一节不确定那两个更高的参数各是哪一次压栈。

写完字段后，用两个 0 调用 `0x4c26b4` 处理 `FSrcStream`。`FTgtStream` 不是 0 时也对它调用一次。`0x4c268c` 的 `EDX:EAX` 写入 `+0x50` 的 `FStreamPosition`。`FSrcStream` 虚槽 0 的 `EDX:EAX` 写入 `+0x58` 的 `FStreamSize`。然后按 `FCharPerLine` 的两倍调用 `0x406bbc`，结果放到 `+0x44` 的 `FLineBufW`。`0x710a08` 认为代码页是 1200 或 1201 时，把 `+0x22` 的 `FIsMBCS` 写成 0，再分配 `0x8000` 个字节。

## 96. `0x7b8f94` 不读新解析器，只重置 `FRangeCount`

2026-10-28 07:58。`dumpbin /DISASM` 读 `0x9ff3e0` 和 `0x7b8f94`。`+0x60`、`+0x64` 来自父类 `TSsEditLineList` 的字段表。不是 Ghidra 伪代码。

`0x9ff390` 把 `0x7a77d8` 的返回值放进 `EDX`，`EAX` 仍是 `FLines`，然后调用 `0x7b8f94`。`0x7b8f94` 只把 `EAX` 存进 `EBX`，后面没有再读 `EDX`。新解析器没有被这个函数使用。

它先调用 `0x7b6848`。然后 `EDX=0x0A`、`EAX=0` 调用 `0x6fee80`，把返回值压栈。`ECX=1`，`EDX` 取全局 `0x7b7384`，`EAX` 指向 `FLines+0x64`，调用 `0x40de88`，再把刚才压入的值弹出。

`+0x64` 的名字是 `FRanges`。函数把这块里的第一个双字、偏移 4 的字节和偏移 8 的双字都写成 0。然后把 `+0x60` 写成 1。这个字段名是 `FRangeCount`。`0x7b6848` 和 `0x6fee80` 的内部这一节没有展开。

## 97. 新解析器经 `0x7b6848` 写到 `FParser`

2026-10-28 07:59。`dumpbin /DISASM` 读 `0x7b8f94` 和 `0x7b6848`。字段来自 `TSsLineList`。不是 Ghidra 伪代码。

第 96 节只看到 `0x7b8f94` 自己没有读 `EDX`。它在调用 `0x7b6848` 之前也没有改 `EDX`，而进入 `0x7b8f94` 时 `EDX` 就是新解析器。所以这个指针原样传给 `0x7b6848`。

`0x7b6848` 把 `EDX` 留在 `ESI`，把 `EAX` 留在 `EBX`。`ESI` 是 0 时，用 `ECX=0xEC` 调用 `0x40b2f0`，然后继续。它把 `+4` 写成 1。`TSsLineList` 的这个字节是 `FCanFreeStream`。`+0x28` 不是 0 时，用 `ECX=0xEE` 再调用 `0x40b2f0`。这个双字是 `FMRUChunks`。

然后 `DL=1`，`EAX` 取全局 `0x497dd8`。里面的值是 `0x497e30`，比 `TList` 的 VMT `0x497e24` 晚 12 个字节。调用 `0x4095d0` 后，把返回值写进 `FMRUChunks`，再把 `ESI` 写进 `+0x38`。这个字段名是 `FParser`。

## 98. `0x6fee80` 在这里返回 10

2026-10-28 07:59。`dumpbin /DISASM` 读 `0x6fee80` 和 `0x7b8f9e`。不是 Ghidra 伪代码。

`0x6fee80` 先把 `EAX` 乘 2。结果不小于 `EDX` 就直接返回；小于就把 `EDX` 抄进 `EAX` 再返回。`0x7b8f94` 用 `EAX=0`、`EDX=0x0A` 调用它，所以返回值是 10。

这个 10 被压栈，交给 `0x40de88`，调用后立刻弹出。弹出之后，函数才把 `FRanges` 第一项的 12 个字节清掉，并把 `FRangeCount` 写成 1。10 和后来的 1 都出现了，这一节没有证明 10 就是分配长度。

## 99. 压栈的 10 是新的元素个数，元素大小是 12

2026-10-28 08:01。`dumpbin /DISASM` 读 `0x40de88` 和 `0x40dc7c`。类型字节来自 `0x7b7388`。不是 Ghidra 伪代码。

`0x40de88` 先 `PUSH ESP`，再把刚压入的值加 4。这样栈顶变成上一个参数的地址，也就是第 98 节那个 10 的地址。然后调用 `0x40dc7c`。

`0x40dc7c` 把 `EAX`、`EDX`、`ECX` 分别留下。`EAX` 是 `FRanges` 的地址，`EDX` 是全局 `0x7b7384` 里的 `0x7b7388`，`ECX` 是 1。它从 `EDX` 所指类型的第 1 个字节读出 `0x11`，把指针加上这个长度，再从其后 2 个字节处读取双字 `0x0C`。类型第 0 个字节是 17，后面的短字符串是 `:TSsEditLineList.:1`。

栈参数指向的双字进入 `EBX`。这里就是 10。它大于 0，于是 `EBX` 乘上刚才的 `0x0C`，再加 8。已有数组不是空时，旧个数取自数据指针前面 4 个字节。负数个数会把 `AL` 设成 4 再调用 `0x406da4`。这一节没有继续跟分配调用，所以还不能把 128 写成已经分配出去的字节数。

## 100. 块头里的个数被写成 10，调用者只清第一项

2026-10-28 08:02。`dumpbin /DISASM` 读 `0x40dd17` 到 `0x40ddcf`。不是 Ghidra 伪代码。

`0x40dc7c` 把第 99 节的 `ESI` 留作字节数。旧数据的引用计数不是 1 时，用这个 `ESI` 调用 `0x406bbc`。引用计数已经是 1 时，改用 `EDX=ESI` 调用 `0x406bf0`。两条路随后都把块头的第一个双字写成 1，把第二个双字写成 `EBX`，也就是 10，再把指针加 8 当作数据地址。

因此这次调整之后，数组头里的个数是 10，请求的块大小是 `10 * 12 + 8`。回到 `0x7b8f94` 时，它只把第一项的 12 个字节清掉，并把 `FRangeCount` 写成 1。头里的 10 和使用计数 1 不是同一个数。

## 101. `0x7b8ef8` 按 12 字节走 `FRanges`

2026-10-28 08:03。`dumpbin /DISASM` 读 `0x7b8ef8`。`+0x60` 和 `+0x64` 仍是 `FRangeCount`、`FRanges`。不是 Ghidra 伪代码。

循环个数来自 `FRangeCount`。基址来自 `FRanges`。下标先乘 3 再乘 4，所以一项是 12 字节。项内偏移 4 的字节是 0 就跳过这一项。不是 0 时，偏移 8 的双字被当成指针。`0x7bd9dc` 返回内层个数。内层每项 8 字节，偏移 4 的双字小于 0 时被写成 0。这 12 字节的第一个双字，这个函数没有读。

在 `TLineFileList`、`TSsEditLineList`、`TSsLineList` 的 VMT 前 `0x180` 字节里，没有找到指向 `0x7b8ef8` 的槽。因此这里只说明记录布局，不给这个函数起方法名。

## 102. `0x7bd9dc` 用下一项的第一个双字减当前项

2026-10-28 08:03。`dumpbin /DISASM` 读 `0x7bd9dc`。不是 Ghidra 伪代码。

`EAX` 是行表，`EDX` 是项下标。它先看下标加 1 是否还小于 `FRangeCount`。小于时，从 `FRanges` 取出下一项的第一个双字。一项仍是 12 字节，所以下一项的起点就是当前项地址加 `0xC`。不小于时，改用 `+0x40`。`TSsEditLineList` 的这个字段名是 `FCount`。

返回值是这个终点减去当前项的第一个双字。第 101 节的 `0x7b8ef8` 没有读这个双字，但 `0x7bd9dc` 会读。它把结果当作内层循环的个数。

## 103. `0x7b8fe0` 把 `+0x10` 的 `FCount` 抄到 `+0x40`

2026-10-28 08:04。`dumpbin /DISASM` 读 `0x7b8fe0` 和 `0x7b7030`。两个 `FCount` 来自 `TSsLineList` 和 `TSsEditLineList` 的字段表。不是 Ghidra 伪代码。

`0x7b8fe0` 先调用 `0x7b6aac`，再调用 `0x7b7030`。后者把 `EDX` 设成 `0x7FFFFFFF`，调用 `0x7b67bc`，然后返回 `+0x10`。`TSsLineList` 的这个字段名是 `FCount`。

返回值写入 `+0x40`。`TSsEditLineList` 的这个字段名也是 `FCount`。值不大于 0 时，用 `ECX=0x197` 调用 `0x40b2f0`。`0x7b6aac` 和 `0x7b67bc` 的内部这一节没有展开。

## 104. 读 `FCount` 之前，未装完就按 127 一组继续装

2026-10-28 08:05。`dumpbin /DISASM` 读 `0x7b7030` 和 `0x7b67bc`。字段来自 `TSsLineList`。不是 Ghidra 伪代码。

`0x7b7030` 把 `EDX` 设成 `0x7FFFFFFF` 后调用 `0x7b67bc`，然后才返回 `+0x10` 的 `FCount`。`0x7b67bc` 的返回值没有被使用。

`0x7b67bc` 在 `+0x24` 的字节是 0，并且 `EDX` 不小于 `FCount` 时，反复调用 `0x7b6c30`。`ECX` 固定是 `0x7F`，`EDX` 取 `+0x0C`。这个字段名是 `FChunkCount`。`+0x24` 的字段名是 `FIsLoaded`。字节变成非 0，或者 `FCount` 已经大于传入的下标，循环才停。随后用 `SETL` 返回下标是否仍小于 `FCount`。`0x7b6c30` 的内部这一节没有展开。

## 105. `0x7b6c30` 一组装 128 行，`0x7F` 是组内最后一项

2026-10-28 08:07。`dumpbin /DISASM` 读 `0x7b6c30` 到 `0x7b7005`。字段来自 `TSsLineList`。不是 Ghidra 伪代码。

`ECX` 留在 `[EBP-10h]`，调用点传入的是 `0x7F`。`EDX` 留在 `[EBP-0Ch]`，调用点传入的是当时的 `FChunkCount`。

`FParser`（`+0x38`）是 0 时，若 `FIsLoaded` 也是 0，就调用行表虚槽 `+8`，然后返回 0。不是 0 时，先准备一个 64 位位置。`+0x34` 和 `+0x30` 都是 `0xFFFFFFFF` 时，这个位置来自 `FParser` 虚槽 0 的 `EDX:EAX`；否则直接抄这两个双字。`+0x30` 的字段名是 `FMRULinePos`。

若 `FChunkCount` 仍等于进入时的值，就把 `FChunks`（`+8`）按需要加长，分配 `0x10` 字节，放到 `FChunks[旧个数]`，并把它的前两个双字写成刚才的位置，然后把 `FChunkCount` 加 1。接着把该块里偏移 8 的数组长度设成 `0x80`。

组内下标从 0 增加。行号是组号左移 7 位再加组内下标。行号等于 `FCount` 时，`FCount` 加 1。组内下标等于 `0x7F` 时，再调用 `FParser` 虚槽 0，把 `EDX:EAX` 写回 `FMRULinePos`。标志字节不是 0，或下标加到 `0x80`，这一组才停。`FIsLoaded` 仍是 0 时还会再调用行表虚槽 `+8`。

最后，若这一组的指针数组长度大于传入的 `0x7F`，返回值是下标 `0x7F` 处的指针。第 104 节的 `0x7b67bc` 没有使用这个返回值。


## 106. `0x7a7b94` 的地址旁边写着 `NextLine`

2026-10-28 08:27。`dumpbin /DISASM` 读 `0x7a7b94` 到 `0x7a7c56`，并读了类引用后的三个双字。字段名沿用第 95 节。不是 Ghidra 伪代码。

第 95 节里，全局 `0x7a7108` 的值是 `0x7a7160`。从这个地址起的三个双字依次是 `0x7a82b0`、`0x7a83ac`、`0x7a7b94`。第三个双字在类引用之后 8 个字节。

`0x7a7466` 处的 4 个字节也是 `0x7a7b94`，但那里不是指令。紧接着的长度字节是 8，后面 8 个 ASCII 字节是 `NextLine`。本节只记录这个名字，不用它解释函数行为。

`EAX` 是 `TStreamLineParser`，`EDX` 是输出字符串槽，`ECX` 是输出字节。`EDX` 不是 0 时，先把这个槽写成 0。随后把 `+0x18` 的 `FCharPerLine` 抄到局部双字，对输出槽和另一个局部字符串调用 `0x40b4a4`，再调用 `0x7a7c80`。栈参数是这个局部双字的地址，`ECX` 仍是输出字节，`EDX` 是局部字符串。

返回后调用 `0x40c760`。它在 `EDX` 为 0 时离开当前块。目标槽是 0 时跳到第 75 节的 `0x40b884`。目标槽不是 0 时，把两边 `[-4]` 的字符数相加，再把来源字符拷到目标已有字符之后。`0x40c760` 的后半没有展开。

输出字节不是 0，并且 `[EBX+72h]` 这个字不是 0 时，才 `CALL [EBX+70h]`。第 95 节把 `+0x70` 叫做 `FOnEndingIgnored`；这里的指令是把存放在那里的双字当作函数地址。`EAX` 取 `+0x74`，字段表没有这个名字。`EDX` 是解析器，`ECX` 是当前输出字符串。栈上先压一个局部字节的地址，再压输出字节。

那个局部字节不是 0 时，用输出字节做下标，从全局 `0x15168a8` 指向的指针表取出一项，交给 `0x40c760`，再跳回 `0x7a7bcf`。于是 `0x7a7c80` 会再被调用。局部字节是 0 时不取这张表。表项指向的内容这一节没有读。

## 107. `0x7a7c80` 按 `0x0A`、`0x0D`、`0x1A` 写输出字节

2026-10-28 08:28。`dumpbin /DISASM` 读 `0x7a7c80` 到 `0x7a8212`，以及 `0x7a7c58`。字段名沿用第 95 节。不是 Ghidra 伪代码。

`EAX` 是解析器，`EDX` 是输出字符串槽，`ECX` 是输出字节，栈上是一个双字指针。函数以 `RET 4` 结束。进入后若输出槽不是 0，先把它写成 0，再把输出字节写成 0。两个局部计数也写成 0。

`0x7a7c58` 看解析器 `+8`。这个双字不是 0 时，按字节读取它加上下标；是 0 时，按字读取 `+14h` 加上下标乘 2。`+8` 和 `+14h` 没有字段名。

循环比较 `+10h` 和 `+0Ch`。相等时调用 `0x7a7a28`。`+0Ch` 是 0 就离开循环。`+1Ch` 的 `FCodePage` 等于 `0xFDE9`，也就是 65001 时，调用 `0x71074c`；否则把一个局部双字设成 2。剩余长度小于这个双字时，把没有字段名的 `+4` 写成 1 并离开循环。`0x71074c` 和 `0x7a7a28` 的内部没有展开。

`+8` 不是 0 且 `+22h` 的 `FIsMBCS` 是 0 时，从字节里减 `0x0A`，再减 3，减到 0 就停。`+20h` 的 `FCtrlZIsEOF` 不是 0 时，字节 `0x1A` 也同样停。`+8` 是 0 时改看 `+14h` 上的字，比较的是 `0x0A`、`0x0D`，并在 `FCtrlZIsEOF` 不是 0 时比较 `0x1A`。`FIsMBCS` 不是 0 且 `FCodePage` 仍是 `0xFDE9` 时，另有一条会调用 `0x71074c` 的字节路径。

停住以后调用 `0x70fb40`。`EDX` 是 `FCodePage`，`EAX` 指向解析器 `+4`，并用到 `+44h` 的 `FLineBufW`。返回值加进局部计数。`0x70fb40` 没有展开。

离开循环后，如果栈上的双字小于局部计数，就用 `ECX=0x1E5` 调用 `0x40b2f0`。`EDX` 指向的 UTF-16 文本是 `C:\BCBuild\BCompare\Source\Ss\SsLineParse.pas`，`EAX` 指向的 UTF-16 文本是 `Assertion failure`。

`+0Ch` 大于 0 时才继续看结束字节。栈上的双字等于局部计数时，输出字节写成 5。然后用 `0x7a7c58` 读取当时的 `+10h`。读到 `0x0A` 就写成 2，并把 `+10h` 加 1。读到 `0x0D` 就写成 3，也把 `+10h` 加 1。下一个单元是 `0x0A` 时改写成 1，再把 `+10h` 加 1。下一个单元仍是 `0x0D`，且再下一个单元是 `0x0A` 时改写成 4，并把 `+10h` 加 2。下标不够时，先调用对象虚表的第一个槽，保存 `EDX:EAX`，调用 `0x7a7a28`，再读当前 `+10h`；读到 `0x0A` 仍写成 4 并把 `+10h` 加 1，否则把保存的两个双字交给虚表 `+4`。第 106 节里这两个槽的地址是 `0x7a82b0` 和 `0x7a83ac`。

最后从栈上的双字减去局部计数。`EDX` 取 `FLineBufW`，`ECX` 取局部计数，调用 `0x40b62c`，再调用 `0x40b884` 把局部字符串写到原来的输出槽。`0x40b62c` 没有展开。

## 108. 类引用的第一个双字 `0x7a82b0` 返回 64 位差值

2026-10-28 08:31。`dumpbin /DISASM` 读 `0x7a82b0` 到 `0x7a83ab`。`FStreamPosition` 沿用第 95 节。不是 Ghidra 伪代码。

第 106 节已经记下，类引用 `0x7a7160` 的第一个双字是 `0x7a82b0`。`EAX` 是解析器。`+8` 是 0 和不是 0 走两条路，最后都到 `0x7a8387`。

`+8` 是 0 时，先把 `+0x50` 和 `+0x54` 压栈。第 95 节把 `EDX:EAX` 写进 `+0x50` 的 `FStreamPosition`，所以 `+0x54` 是它的高半。随后压入 0 和 2，把 `+0Ch` 做符号扩展，调用 `0x40d7c4`。返回的 `EDX:EAX` 从刚压入的 64 位位置里减去。`+8` 不是 0 时没有这次调用，直接用符号扩展后的 `+0Ch` 去减 `FStreamPosition`。`+8` 和 `+0Ch` 没有字段名。`0x40d7c4` 没有展开。

差值的高半是 0 且低半不大于 0，或者高半为负时，改成 0。否则保留差值。然后把 `+10h` 放进 `EDX`，左移 16 位，把 `EAX` 清成 0，再加到这个 64 位结果上。`+10h` 没有字段名。函数用 `EDX:EAX` 返回，`RET` 在 `0x7a83ab`。

类引用的第二个双字 `0x7a83ac` 也先比较 `+8`，这一节没有把它读完。

## 109. 类引用的第二个双字 `0x7a83ac` 会改 `FStreamPosition`

2026-10-28 08:32。`dumpbin /DISASM` 读 `0x7a83ac` 到 `0x7a84cc`。字段名沿用第 95 节。不是 Ghidra 伪代码。

第 106 节里，类引用 `0x7a7160` 的第二个双字是 `0x7a83ac`。`EAX` 是解析器，栈上有两个双字，函数以 `RET 8` 结束。第 107 节把保存的 `EDX:EAX` 交给虚表 `+4`，顺序是先压高半、再压低半，所以这里的 `[EBP+8]` 是低半，`[EBP+0Ch]` 是高半。

它先按第 108 节的方式算出 64 位差值：`+8` 是 0 时调用 `0x40d7c4`，否则直接减 `FStreamPosition`，不大于 0 就写成 0。这次没有再把 `+10h` 左移后加进去。

传入高半只保留低 16 位，再和这个差值比较。相等时，把传入高半右移 16 位写入 `+10h`，然后返回。不相等时，把传入低半写入 `+0x50`，把保留后的高 16 位写入 `+0x54`。`+0x48` 的 `FSrcStream` 是 0 时，用 `+0x60` 的 `FTgtStream` 调用 `0x4c26b4`；不是 0 时，用 `FSrcStream` 调用它。两次调用都先压入刚写好的 `FStreamPosition`。随后调用 `0x7a7a28`，再把传入高半右移 16 位写入 `+10h`。`0x4c26b4` 和 `0x7a7a28` 的内部没有展开。

## 110. `0x7a7a28` 把 `+10h` 清成 0 后再读一块

2026-10-28 08:33。`dumpbin /DISASM` 读 `0x7a7a28` 到 `0x7a7b91`。字段名沿用第 95 节。不是 Ghidra 伪代码。

`EAX` 是解析器。它先把 `+10h` 写成 0。`+8` 是 0 时，读取长度用 `0x8000`，指针用 `+14h`。`+8` 不是 0 时，读取长度用 `0x4000`，指针用 `+8`。这两个偏移没有字段名。

`+0x48` 的 `FSrcStream` 是 0 时，对 `+0x60` 的 `FTgtStream` 调用虚槽 `+0Ch`。不是 0 时，对 `FSrcStream` 调用同一个槽。返回值写入 `+0Ch`。`FTgtStream` 不是 0 时，再用 `0x4c268c` 分别取两个流的 `EDX:EAX`，从源的结果里减去符号扩展后的 `+0Ch`。两个 64 位值相等，才调用 `0x4c41ac`：`EAX` 是 `FTgtStream`，`ECX` 是 `+0Ch`，`EDX` 是上面选出的那块指针。

`+8` 是 0 的路径在这之后把 `+0Ch` 算术右移 1 位。结果为负时，把移出的那一位加回去，再写回 `+0Ch`。`FCodePage` 等于 `0x4B1`，也就是 1201 时，从 `+14h` 起按字交换高低字节，个数是当时的 `+0Ch`。然后压入 0 和 2，把 `+0Ch` 做符号扩展，调用 `0x40d7c4`，把返回值加进 `FStreamPosition`。

`+8` 不是 0 的路径不做这次右移，也不调用 `0x40d7c4`。它把符号扩展后的 `+0Ch` 直接加进 `FStreamPosition`。

两条路径汇合后，如果 `FSrcStream` 和 `FTgtStream` 都不是 0，并且 `+0Ch` 是 0，就调用 `0x7a7a08`。这个函数以 `RET` 结束。`0x4c268c`、`0x4c41ac` 和 `0x7a7a08` 的内部没有展开。

## 111. `0x7a7a08` 的地址旁边写着 `Copied`

2026-10-28 08:34。`dumpbin /DISASM` 读 `0x7a7a08` 到 `0x7a7a26`。字段名沿用第 95 节。不是 Ghidra 伪代码。

`0x7a7440` 处的 4 个字节是 `0x7a7a08`，那里不是指令。紧接着的长度字节是 6，后面的 ASCII 是 `Copied`。第 110 节在 `FSrcStream`、`FTgtStream` 都不是 0 且 `+0Ch` 是 0 时调用它。

`EAX` 是解析器。`+0x60` 的 `FTgtStream` 不是 0 时，把 `+0x48` 的 `FSrcStream` 写成 0。`+0x6Ah` 处的字不是 0 时，`CALL [EAX+68h]`。第 95 节把 `+0x68` 叫做 `FOnCopied`，这里是把这个双字当作函数地址。`EAX` 改取 `+0x6Ch`，字段表没有这个名字，`EDX` 仍是解析器。字是 0 时不调用。

## 112. `0x71074c` 按首字节返回 1 到 6

2026-10-28 08:35。`dumpbin /DISASM` 读 `0x71074c` 到 `0x7107a0`。不是 Ghidra 伪代码。第 107 节在 `FCodePage` 为 `0xFDE9` 时，把当前字节交给它。

它只看 `AL`。`0xC0` 到 `0xDF` 返回 2。`0xE0` 到 `0xEF` 返回 3。`0xF0` 到 `0xF7` 返回 4。`0xF8` 到 `0xFB` 返回 5。`0xFC` 和 `0xFD` 返回 6。其余字节返回 1。函数在这些 `RET` 处结束，不读内存。

紧接着的 `0x7107a4` 是另一个函数。这一节没有把它算进 `0x71074c`。

## 113. `0x70fb40` 按代码页选择 `0x70fb10` 的第一个参数

2026-10-28 08:37。`dumpbin /DISASM` 读 `0x70fb40` 到 `0x70fc40`，以及 `0x70fb10`。不是 Ghidra 伪代码。

`EDX` 是代码页，`EAX` 是一个字节指针，`ECX` 被保存。函数以 `RET 0Ch` 结束。第 107 节把 `FCodePage` 放在 `EDX`，把解析器 `+4` 放在 `EAX`。

`[EBP+10h]` 不大于 0 时，用 `ECX=0x38C` 调用 `0x40b2f0`。`EDX` 指向 `C:\BCBuild\BCompare\Source\Ss\SsCodePage.pas`，`EAX` 指向 `Assertion failure`。接着用代码页调用 `0x710a08`。返回的 `AL` 不是 0 时，再用 `ECX=0x38D` 调用 `0x40b2f0`，两段 UTF-16 文本相同。`0x710a08` 没有展开。

字节指针里的字节不是 0 时，用 `EAX=0` 调用 `0x70fb10`，并返回它的 `EAX`。字节是 0 时，代码页若是 50220、50221、50222、50225、50227、50229、52936、54936，或 57002 到 57011，也用 `EAX=0` 调用 `0x70fb10`。这次返回 0 就把那个字节写成 1。1200、1201 和 65001 不在这 18 个数里。

其余代码页用 `EAX=8` 调用 `0x70fb10`。返回不是 0 就结束。返回是 0 时，先把字节写成 1，再调用 `0x41536c`。它返回 `0x3EC` 时，改用 `EAX=0` 再调用 `0x70fb10`，返回 0 也把字节写成 1。不是 `0x3EC` 时字节仍写成 1，并再调用 `0x41536c`；这次返回 `0x459` 才用 `EAX=0` 调用 `0x70fb10`。`0x41536c` 没有展开。

`0x70fb10` 把调用方栈上的三个双字、保存的 `ECX`、传入的 `EAX` 和代码页交给 `0x4156e0`，并返回它的 `EAX`。`0x4156e0` 没有展开。

## 114. `0x710a08` 只在 1200 和 1201 时返回 1

2026-10-28 08:38。`dumpbin /DISASM` 读 `0x710a08` 到 `0x710a17`。不是 Ghidra 伪代码。

它把 `EAX` 减去 `0x4B0`，再减 2。没有借位就把 `EAX` 清成 0 并返回。有借位就把 `AL` 写成 1 并返回。借位只发生在原值是 1200 或 1201 时。第 95 节说过这个函数认出这两个代码页，这里是对应的指令。

第 113 节里，`0x70fb40` 在进入 18 个数的分发之前调用它。`AL` 不是 0 时先用 `ECX=0x38D` 调用 `0x40b2f0`。因此 1200 和 1201 会先进入这次调用。第 113 节说它们使用 `EAX=8`，那只在这次调用返回之后才成立。这一节没有证明 `0x40b2f0` 是否返回。

## 115. `0x15168a8` 的前六项是空指针或两个字节的字符

2026-10-28 08:39。直接读 `BCompare.exe` 的 `.data` 初始值，不是 Ghidra 伪代码。第 106 节用输出字节做下标，从全局 `0x15168a8` 指向的表里取指针。

这个全局的初始值是 `0x14264d0`。表的前六项是：0 为空；1 的 `[-4]` 是 2，字符是 `U+000D`、`U+000A`；2 的长度是 1，字符是 `U+000A`；3 的长度是 1，字符是 `U+000D`；4 的长度是 3，字符是 `U+000D`、`U+000D`、`U+000A`；5 为空。长度按第 75 节的 UnicodeString，放在字符区前面 4 个字节。再往后的表项这一节没有使用。

## 116. `0x7a8578` 用同一个表把字符写进缓冲

2026-10-28 08:40。`dumpbin /DISASM` 读 `0x7a8578` 到 `0x7a8654`，以及它调用的 `0x7a8658`。不是 Ghidra 伪代码。没有看到第 106 节的 `CALL [EBX+70h]` 直接进入这里；那个调用压了两个栈值，而这个函数是 `RET 4`。

`EAX` 的 `+0Ch` 被 `0x710a08` 当作代码页。因此它不是第 107 节那个把 `FCodePage` 放在 `+1Ch` 的解析器。`EDX` 和 `ECX` 都是字符串槽。栈上的字节做下标，从 `0x15168a8` 的表取出第 115 节的字符串，连同 `ECX` 交给 `0x40c7b8`，结果放在局部字符串。局部字符串是 0 就不再写入。

`0x710a08` 返回 1 时，代码页若是 `0x4B1` 就先调用 `0x710d40`。然后用字符区前面 4 字节的长度乘 2，作为字节数调用 `0x7a8658`。返回不是 1 时，改调用 `0x710070`，`ECX` 是 `+0Ch`。它的输出字符串不是 0 时，用那个长度本身，不再乘 2，调用 `0x7a8658`。`0x40c7b8`、`0x710d40` 和 `0x710070` 没有展开。

`0x7a8658` 把 `ECX` 个字节从 `EDX` 拷到 `[EAX+4]` 的 `[EAX+8]` 处，并把 `+8` 加上拷贝的字节数。`+8` 到 `0x4000` 就用 `+10h`、`+4` 和这个长度调用 `0x4c41ac`，再把 `+8` 写成 0。`+4`、`+8` 和 `+10h` 没有字段名。

## 117. `0x710d40` 交换字符串里每个字的两个字节

2026-10-28 08:41。`dumpbin /DISASM` 读 `0x710d40` 到 `0x710d77`。不是 Ghidra 伪代码。第 116 节在代码页为 `0x4B1` 时调用它。

`EAX` 是字符串槽。槽是 0 时长度按 0。否则长度取字符区前面 4 个字节。长度大于 0 时，从第 1 个字到最后一个字，读出 `U+XXXX`，交换高低字节，再写到 `0x40ba70` 返回的指针上。`0x40ba70` 没有展开，所以不能只凭这里断定写回的是原缓冲。
