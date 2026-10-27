# Beyond Compare 4.1.9 Text 规则与行对齐 REA

日期：2026-10-27
文档状态：research
证据等级：L4 静态函数证据。没有运行 Beyond Compare，也没有修改它的安装文件。

本记录只补 2026-10-18 逆向报告里还缺的 Text 规则和行对齐入口。它不改变 A4 的 executing 状态，也不把索引号或模式字节命名成次要差异、语法或转换。

## 1. 目标身份

| 项目 | 事实 |
|---|---|
| 文件 | C:\Users\30643\Beyond Compare 4\BCompare.exe |
| 版本资源 | 4.1.9.21719（Windows FileVersionInfo；与同 SHA-256 的 2026-10-18 REA 身份一致） |
| 大小 | 27,337,488 bytes |
| SHA-256 | fc1d959af6d68d4afef97f7deb31c1c5d41f2801fbb6e6d0f2c08a60ace6a9a0 |
| REA | rea-agents 6.5.0，Ghidra 12.1.4 |
| 语言 | x86:LE:32:default，编译规格 borlanddelphi |
| 关闭的分析器 | Decompiler Parameter ID、Decompiler Switch Analysis、Call Convention ID |

当前 Codex 里的 REA MCP 进程没有继承 GHIDRA_INSTALL_DIR，所以本轮通过已配置的本机 Ghidra 走 REA CLI。原始 JSON 在 D:\software\BinaryFileComparer_Releases\work\rea-bcompare-20261027\。该目录是可重建证据，不是正式发布材料。

## 2. 证据

| 操作 | 结果 | Evidence |
|---|---|---|
| search_strings，8 个 Text/Align 单元路径 | 退出 0，374304 ms，119 条已定义字符串 | ev_43c1d2d3fb5437b94a781330f1df1c9c184fba55108091353e35a788ec61829e |
| trace_feature TextRules.pas | 退出 0，535190 ms，3 字符串、3 引用、未截断 | ev_03ab2782442ef26fea6305a2605cd830e4f4c3b2ff5712a2d2cdc1d963ffbcff |
| trace_feature BcAlignLines.pas | 退出 0，531559 ms，2 字符串、2 引用、未截断 | ev_edc890e5f478ca64f0762b9aacf671a381eac4906d3bba8750217d43f6592839 |
| trace_feature BcAlign.pas | 退出 0，533612 ms，3 字符串、3 引用均 not_in_procedure | ev_6009351059a356ca0db0b8f206c3611b542d5fda8fbf3ace39f75f8c8b297502 |
| analyze_function 0xa33d28 | 退出 0，568748 ms | ev_bad5f1fa5e872ef05e00cfa248641b98e00c5b903a64731bcf728038a5170a0a |
| analyze_function 0xa33e00 | 退出 0，578108 ms | ev_3ada08220b9f0fbad8bc07360b764d54bca952dac8dd7bc790d8fc957c50ad79 |
| analyze_function 0xa33fa0 | 退出 0，571731 ms | ev_91cd05b716e071cce9bcf44d3ac61ce3457860481983251dc466a9741cbdb34f |
| analyze_function 0xa3f02c | 退出 0，577434 ms | ev_d68f7894738622df293ebd57690b381ea484e2c106bf495c1d51c04f247d7aaf |

字符串搜索只说明这些单元路径被编译进主程序。计数是：TextMap.pas 63、TextContent.pas 26、TextSession.pas 13、TextFormat.pas 5、TextREParser.pas 4、TextRules.pas 3、BcAlign.pas 3、BcAlignLines.pas 2。除下面三个单元外，本轮没有做引用和反编译。

## 3. TextRules：规则索引列表

三个函数都引用 C:\BCBuild\BCompare\Source\Text\TextRules.pas，并在负索引时调用断言。行号实参分别是 0x134、0x13b、0x153。函数名仍是 Ghidra 的 FUN_*，不是恢复出来的 Delphi 方法名。

FUN_00a33fa0：索引不是 6 且不是 9 时返回 1；索引是 6 或 9 时返回 0。这是类别位，不是业务名称。

FUN_00a33d28：先取 FUN_00a33898 的字节，再与类别位异或后返回。调用者是 FUN_00a3d988（355 字节）和 FUN_01369118（1516 字节）。这两个调用者本轮没有反编译。

FUN_00a33e00：用同一套异或得到当前有效位。只有请求字节和当前有效位不同时才改列表。请求字节等于类别位时，从 param_1[3] 指向的整型数组删除该索引，并让 param_1[2] 减一；否则在容量不足时扩容，再把索引插入并加一。改动前后各调用对象虚方法 +0x24，参数分别是 1 和 0。

由此可以确定的结构是：规则状态是默认类别位 XOR 稀疏例外列表。6 和 9 是目前唯一观察到的默认返回 0 的索引。不能据此把 6 或 9 叫做次要差异、空白或大小写。

## 4. BcAlignLines：三个对齐对象

FUN_00a3f02c 同时引用 BcAlignLines.pas 的两处断言，行号实参是 0xe1 和 0xe2。

观察顺序：

1. 虚方法 +0x10 和 +0x24 同时为真时断言失败。
2. 虚方法 +0x1c 的返回值小于 1 时断言失败。
3. 虚方法槽 0 的返回字节选择构造对象：1 用 PTR_FUN_00a3efcc，2 用 PTR_FUN_00a3e930，其他值用 LAB_00a3ed30。
4. 新对象写入六个字段后调用它自己的默认方法。字段依次来自 param_2、原对象、param_3、param_6、param_5、param_4。

调用者是 FUN_00a456e8（1331 字节）和 FUN_00a4c8e0（580 字节），本轮没有反编译。三个被构造对象的函数体也没有反编译，所以还不知道模式 1、2 和其他分别做什么对齐。

BcAlign.pas 的三条路径字符串引用都落在 not_in_procedure。本轮不能把它们写成已定位的对齐函数。

## 5. 和 Compare 的差距

Compare 当前文本比较只实现了这些选项：忽略空白、忽略大小写、向前看行数、片段字节上限和最大差异。算法是规范化行文本后的向前看重同步，差异只有修改、仅左和仅右。这是本轮阅读 Source/src/textcomparer.h 和 textcomparer.cpp 的源码事实，不是 Beyond 的行为。

| 已观察行为 | Compare 当前 | 本轮不做 |
|---|---|---|
| 规则索引有默认类别，6 和 9 与其他索引不同，例外放在稀疏数组 | 没有规则索引 | 不把 6/9 命名成具体规则 |
| 行对齐先检查两个互斥条件和最小计数，再按模式字节构造三个对象 | 只有固定向前看重同步 | 不猜测三个对象的算法 |
| TextFormat.pas、TextREParser.pas、TextMap.pas、TextContent.pas 的路径存在 | 没有语法、替换和格式转换 | 不把路径存在写成功能已实现 |

## 6. 未知项

- 6 和 9 的用户可见含义。
- 模式字节 1、2 和其他分别对应哪一种对齐。
- PTR_FUN_00a3efcc、PTR_FUN_00a3e930、LAB_00a3ed30 的函数体。
- FUN_01369118、FUN_00a456e8、FUN_00a4c8e0 如何调用上述入口。
- 语法、替换、编码转换和次要差异的实际判定。
- 关闭调用约定和 switch 分析器后，伪代码的参数边界可能不完整。本轮结论只采用上面写出的分支和常量。

下一刀只反编译上一清单中的调用者和三个构造对象，不再重做全程序字符串普查。

## 7. 2026-10-27 补充

模式字节和三个构造地址的类名已经由同一可执行文件的 VMT 认出，见 `TEXT_RULES_ALIGN_MODEL_20261027.md`。本文件第 4 节和第 6 节里“还不知道三个对象是什么”的说法以那份记录为准：1 是 `TBcPatienceDiffAlign`，2 是 `TBcQuickAlign`，其他字节构造 `TBcSmartAlign`。索引 6 和 9 的名称仍然未知。