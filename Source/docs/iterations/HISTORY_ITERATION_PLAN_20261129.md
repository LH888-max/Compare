# Compare 长期迭代计划

更新日期：2026-11-29

**V5.0 / A4 Folder 文件夹比较已正式发布。** `Final_Releases/LATEST.txt` 已切换并复读为 `V5.00_20261129_224114`。正式程序从两个目录启动，窗口显示相同 0、不同或单侧 1，退出码 0。最终清单覆盖 2,278 个运行文件、2,504 个源码文件，正式目录合计 4,788 个文件。下一项规划为 A4 Table 页面迁移。[本版发布清单](Final_Releases/V5.00_20261129_224114/TASK_CHECKLIST.md) · [主记录](Source/docs/iterations/A4_FOLDER.md) · [操作卡](Source/docs/iterations/A4_FOLDER_RUN.md)

**V5.0 随版维护**　全源码审查的 10 项缺陷已纳入本版。维护候选的 Release 构建、专项 14/14、完整 CTest 47/47、QML lint、13 个 CLI 场景及三类 Windows 实窗已验证。[维护记录](Source/docs/iterations/REVIEW_FIXES.md)

V4.03 维护候选的两项客户反馈也纳入 V5.0。文件夹可拖入左、右结果列表，二进制正常完成后清除“比较中”状态。本版三档文件夹专项包含这两组回归。[原候选记录](Source/docs/iterations/V403_UI_FEEDBACK.md)

**上一个正式版为 V4.02 / A4 Text**。当时的指针为 `V4.02_20261129_192657`。该版范围为本机可达验收，200% 标准大窗整组及 Explorer 人工跨窗口拖放单列客户复测。全新构建、47/47、实窗与正式 EXE 结果见[当时的发布清单](Source/release/V4.02/TASK_CHECKLIST.md)。

**V4.02 缺陷记录（历史）：** A 已填、B 为空时，单目录拖到 B 路径框正确，拖到 B 结果表空白处却要求替换 A。该问题已在维护候选中修复，并补测左右两侧填入、确认和拒绝；已发布的 V4.02 未变。[本机复测](D:/software/BinaryFileComparer_Evidence/FolderDrop_20261129_202628_063/DIAGNOSIS.md)。

19:40 达到 implemented；19:41 六阶段与正式程序三档复跑、A/A 和 A/B 实比均退出 0。原始证据归档：`D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release`，旧候选及既存工作资料与本版分开保存。

### 此前候选记录（非当前结论）
当前迭代目标：完成 A4 Text 页面迁移并发布。**2026-11-29 18:59，仍为 `executing`，未发布。** 任务身份、中文权限/保存保护、Text 菜单与路径裁切、拖放侧别已修复并回归。最后一次构建后的完整 CTest 47/47；QML lint、安装树审计、安装版 clean-PATH CLI/GUI 三档通过。100% 和 150% 的 Windows 主窗/控件测试各为 37/4 项通过。200% 只实测了小窗和最大化；标准大窗与整组未通过验收，Explorer 到 Compare 的真实跨窗口拖放也未取证。

下一步只补上述两项实窗证据，再决定能否进入 `implemented` 和正式发布流程。正式基线仍是 `V4.01_20261015_000000`。见 [A4 候选实绩](Source/docs/iterations/A4_TEXT_PLAN.md#a4-candidate)、[剩余实窗复测](Source/docs/iterations/A4_WINDOWS_RETEST.md)；下文带旧日期的状态是当时的记录。

19:20 更新：现场只需已有 Windows 验收桌面和 pwsh 7，无需在现场重新编译或安装 Qt SDK。[现场入口](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/FieldCheck/run.ps1)已用安装树 DLL 在本机 150% 整组复验，主窗 37 项、控件 4 项通过。另一桌面的 200% 实窗和 Explorer 拖放仍不能记为通过。

19:23 接续复核：本机仍只有一个活动屏幕，未收到同一候选的现场结果，当前没有正在运行的验收进程。**发布受阻，A4 仍为 `executing`。** 恢复条件是取得可交互的大工作区测试桌面，或取得可核对指纹的 200% 两份整组日志、截图及 Explorer 跨窗口拖放记录；不需要在原环境重复构建。

2026-10-28 08:22 按发布门禁重跑了当前 A4 候选，没有发布。Test 阶段的 CTest 日志含 47 次 Test Passed，时间 08:13 至 08:15，日志为 _build/v3-msvc2022-release/Testing/Temporary/LastTest.log。QmlLint 退出码 0，结果 RESULT=QMLLINT_READY。安装树审计退出码 0，结果 RESULT=INSTALL_AUDIT_READY，2263 个文件、185333896 字节。clean-PATH 的 CLI 与 GUI 在 100%、150%、200% 退出码都是 0。UiTest 100% 为 31 passed、0 failed，耗时 109799 ms；WidgetTest 100% 退出码 0。UiTest 与 WidgetTest 的 150% 和 200% 是 SKIPPED_HOST_LIMIT：主屏工作区 1707x912，150% 可用逻辑尺寸 1138x608，200% 为 853x456，小于请求的 1200x760 和 1200x720。因此不能把这两档实窗写成通过，也不能更新 Final_Releases/LATEST.txt。A4 仍是 executing。

2026-10-28 08:27 `0x7a7b94` 的地址旁写着 `NextLine`。类引用 `0x7a7160` 之后 8 字节处的双字就是它。`0x7a7c80` 按读到的 `0x0A`、`0x0D` 和 `0x1A` 把输出字节写成 0 到 5，详见模型记录第 106 节和第 107 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:31 类引用 `0x7a7160` 的第一个双字 `0x7a82b0` 返回 64 位差值。`+8` 为 0 时先调用 `0x40d7c4`。差值不大于 0 就改成 0，再把 `+10h` 左移 16 位后加进去。详见模型记录第 108 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:32 第二个双字 `0x7a83ac` 在传入位置和差值不同时改写 `FStreamPosition`，并把传入高半右移 16 位写入 `+10h`。详见模型记录第 109 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:33 `0x7a7a28` 先把 `+10h` 写成 0。`+8` 为 0 时按 `0x8000` 读取并在代码页 `0x4B1` 时交换每个字的字节；否则按 `0x4000` 读取。详见模型记录第 110 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:34 `0x7a7a08` 旁边的名字字节是 `Copied`。`FTgtStream` 不是 0 时把 `FSrcStream` 写成 0，`+0x6Ah` 的字不是 0 时调用 `FOnCopied`。详见模型记录第 111 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:35 `0x71074c` 只看一个字节：`0xC0` 到 `0xDF` 返回 2，`0xE0` 到 `0xEF` 返回 3，`0xF0` 到 `0xF7` 返回 4，`0xF8` 到 `0xFB` 返回 5，`0xFC` 和 `0xFD` 返回 6，其余返回 1。详见模型记录第 112 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:37 `0x70fb40` 对 18 个代码页用 `EAX=0` 调用 `0x70fb10`，其余用 `EAX=8`。1200、1201 和 65001 属于后者。详见模型记录第 113 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:38 `0x710a08` 只对 1200 和 1201 返回 1。这两个代码页会先进入 `0x70fb40` 里 `ECX=0x38D` 的调用；只有该调用返回，第 113 节的 `EAX=8` 才执行。详见模型记录第 114 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:39 全局 `0x15168a8` 的表里，下标 1 到 4 的初始字符串是 `U+000D U+000A`、`U+000A`、`U+000D` 和 `U+000D U+000D U+000A`。下标 0 和 5 是空指针。详见模型记录第 115 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:40 `0x7a8578` 用同一张表取出字符串。代码页被 `0x710a08` 认成 1200 或 1201 时，写入长度是字符数乘 2；否则先调用 `0x710070`。详见模型记录第 116 节。A4 仍是 `executing`，没有发布。

2026-10-28 08:41 `0x710d40` 按字符长度交换每个字的两个字节。写回地址来自 `0x40ba70`。详见模型记录第 117 节。A4 仍是 `executing`，没有发布。

2026-10-27 已用 REA 补齐 Beyond Compare 4.1.9 TextRules 与 BcAlignLines 的定向函数证据，记录见 `Source/docs/research/TEXT_RULES_ALIGN_REA_20261027.md`。同日又从可执行文件的窗体资源和 VMT 认出三个对齐类，记录见 `Source/docs/research/TEXT_RULES_ALIGN_MODEL_20261027.md`。这些证据不改变 A4 的 `executing` 状态，也未进入发布。

2026-10-28 模型记录继续记下 Quick 路径里的 `TDiff`。`FUN_006da384`（Evidence `ev_891bdfb9df9d945b483bf65cb9592b0e22270ed85308be799f1db5a0a3276205`）先去掉两侧相同的整数前缀和后缀。`FUN_006da530`（Evidence `ev_bea9f5394f5689a6cbf6b926a19b1b83b1c55ecb67690b8c62788ef8dcabcd68`）按两侧长度差的奇偶分叉并递归调用自己。提交 `b6a9f0a` 已推送。A4 仍是 `executing`，没有发布。

同日 `FUN_006da2f4` 取较小值，`FUN_006da2fc` 取较大值，所以 `+0x40` 不超过 `0xffffff`。`FUN_006dac70` 把 0、1、2 送到 `FUN_006daa78` 和 `FUN_006dab7c`。这两个函数会延长 `+0x48`、`+0x4c` 或 `+0x50` 上的记录，对不上就先交出去再另起。详见模型记录第 15 节。新建的记录是 16 字节，首字节为 0、1 或 2，`+0xc` 从 1 开始。详见第 16 节。`FUN_004bdbf0` 把记录指针写进 `+0x44` 对象 `+4` 处的指针数组，并把 `+8` 加 1。详见第 17 节。`0x6dad14` 返回 `+0x44` 对象的 `+8`，也就是已写入的记录个数。`0x6dad1c` 用 `FUN_004bddd4` 取出指针并抄出 16 字节。`FUN_00a35e78` 读的种类字节就是这 16 字节的首字节。详见第 20 节。 `0x6d9430` 和 `0x6da37c` 不是指令。`0x6d950c` 在 `FUN_006d9438` 里把 `[EBX+0x64]` 写成 0。详见第 21 节。 `FUN_006d9438` 先去掉两侧相同字节的前缀和后缀，中间段交给 `FUN_006d95e4`。详见第 22 节。 `FUN_006d95e4` 的分支和整数版相同，但按单字节比较。详见第 23 节。 `FUN_006d9d28` 把 0、1、2 交给 `FUN_006d9b30` 和 `FUN_006d9c34`。详见第 24 节。 这两个函数延长或另起 `+0x48`、`+0x4c`、`+0x50`。详见第 25 节。 字节路径新建的 16 字节记录首字节也是 0、1、2。详见第 26 节。2026-10-28 02:28 逐条指令确认 `0xa36195` 调用 `0x6d9438`。这段代码从 `0xa36148` 开始，不是 Ghidra 过程。`TBcByteAlign`、`THexMapByteAlign` 和 `TFileSegByteAlign` 的槽 0 指向这里。文本侧已看过的 `TBcQuickIntAlign` 等类槽 0 仍是 `0xa362f8`。详见模型记录第 27 节。02:36 又看到 `0xa3ae1c` 装入 `TTextContentIntAlign`，`0xd1cd98` 和 `0xe0aff8` 分别装入 `THexMapByteAlign`、`TFileSegByteAlign`。详见第 28 节。02:43 `0xa36258` 带着刚装入的字节对象调用 `FUN_00a35e78`。详见第 29 节。已有伪代码里 `FUN_00a35e78` 的虚调用都在第一个参数上，所以字节对象的槽 0 会落到 `0xa36148`。详见第 30 节。02:52 `0xa3b021` 带着 `TTextContentIntAlign` 调用 `FUN_00a36408`，随后进入整数槽 `0xa362f8`。详见第 31 节。03:00 `TDataMapIntAlign` 同样经 `FUN_00a36408` 进入整数槽。详见第 32 节。Quick 的 Run 本体没有读 `FUseCloseness`，该字段在 `TBcSmartAlign` 的字段表里。详见第 33 节。03:10 两处调用把 `TBcIntAlignEx` 交给 `0xa365a0`，随后进入整数槽。`0x6ebd6f` 把某个对象的 `+0x64` 写成 1，对象还没对上。详见第 34 节。03:17 `0x6ebd6f` 属于 ID3 类，不是 diff 对象的 `+100`。详见第 35 节。模式字节来自文本对象槽 0。0 若返回，会和其它非 1、非 2 的值一样构造 Smart。详见第 36 节。03:40 槽 0 对源字节 0 返回 0，分发后构造 Smart。详见第 37 节。03:49 源字节是 `TTextRules.FAlignKind`。值 0 仍构造 Smart。详见第 38 节。文本类的 `+4` 是 `FSession`，`+0x48` 是会话上的 `FRules`。详见第 39 节。04:02 文本类虚方法 `+0x10` 读 `FBools` 的第 1 个字节。详见第 40 节。04:04 下标 1 的布尔属性是 `NeverAlignDiffs`，不是 `UseCloseness`。详见第 41 节。04:25 五个空白和大小写属性经 `0xa3468c` 读 `FBools` 的 4 到 8。语法元素索引 6 和 9 仍没有名字。详见第 42 节。04:40 负索引 -4 到 -1 读四个空白开关，开关为 0 时返回 0，否则返回 CaseSig。详见第 43 节。04:48 元素索引小于 11 时，TTextFormat 读 FBools 的索引加 6。语法元素 6 和 9 仍没有名字。详见第 44 节。04:53 文本会话槽 +0xc0 在参数低字节为 2 时返回 0，合并会话这个槽总是返回 1。详见第 45 节。04:59 十一项名称表从 Keyword 排到 Indent，但读取基址多了 4 字节，索引 6 和 9 仍没有名字。详见第 46 节。04:59 伪代码确认返回字的低字节是 CaseSig 或 1，高字节仍是标志。详见第 47 节。05:04 两个 TDiff 的 +0x64 都是布尔字段 fCancelled。谁把它写成非 0 还没有调用点。详见第 48 节。05:07 TDiff.Cancel 把 fCancelled 写成 1，Execute 把它写成 0。没有找到直接调用 Cancel 的指令。详见第 49 节。05:10 名称表下标来自 TUiProgressBar.FState，不是语法元素索引。6 和 9 仍没有名字。详见第 50 节。05:13 语法项 FElement 在 +8，Create 把它写成 -1。对齐用的元素索引就是这个整数。详见第 51 节。05:20 循环下标 0、1、2 取的是 TFileSession.FContents 里的三个指针。详见第 52 节。05:40 `GetContents` 的参数类型是 `TFileInSide`。0、1、2 的名字是 `fsLeft`、`fsRight`、`fsCenter`。`fsOutput` 走 `FOutput`。详见第 53 节。05:56 文本会话槽 `+0xc4` 在侧别 3 时先按 `FSpec` 和 `FConverted` 从 0、1、2 里选一格。详见第 54 节。05:58 槽 `+0x4c` 读 `FConvertKindInt`，低字节 3 的枚举名是 `convertDFM`。详见第 55 节。06:08 语法元素 6、9 是 `CommentCaseSig`、`LineNumCaseSig`。详见第 56 节。06:12 索引不小于 11 时，在 `FCustomElementCaseSigs` 里就返回 0。详见第 57 节。06:00 `FElementSigs.GetItems` 用名单和默认类别位异或，0 就不再读 `CaseSig`。详见第 58 节。06:05 `ProcessNeedRun` 把这个返回字写入 `FHandlings`。详见第 59 节。06:08 `GetIsSig` 按语法项下标从 `FHandlings` 抄出 `CaseSig` 和 `Sig`。详见第 60 节。06:11 `GetIsSig` 返回的是记录里的 `Sig` 字节是否非 0。两侧不同时读 `OrphansAlwaysSig`。详见第 61 节。06:13 两个标志都是 0 时等级字节直接是 5，函数仅在等级为 5 时返回 1。详见第 62 节。06:15 `CompareTo` 在 `CaseSig` 或 `Sig` 不一致时返回 4，等级表把它变成 5。详见第 63 节。06:17 行不存在时 `CompareTo` 经 `Exists` 返回 1，不比较 `CaseSig`。详见第 64 节。06:20 等级字节经 `SetCompareStatus` 写到 `FCompareInfo` 每条记录的偏移 6。详见第 65 节。06:36 `SetCompareStatus` 的 `AValue` 是 `TFileCompareStatus`。侧别 2（`fsCenter`）写到记录偏移 6，不是偏移 4 的 `Status`。值 4 在第二处改成 3。详见第 66 节。06:39 `GetCompareStatus` 调用槽 `+0xC0`。本类该槽在参数为 2 时返回 0，函数只交回偏移 6。详见第 67 节。06:42 24 字节记录偏移 `0x14` 是该行 UnicodeString 的一个 UTF-16 码元。两个字不同时 `CompareTo` 返回 4。详见第 68 节。06:44 等级不是 5 时，`0xa49ef0` 会按侧别把外层 `[EBP-8]` 或 `[EBP-4]` 往后推。详见第 69 节。06:45 对齐函数开始时等级字节是 3，`[EBP-8]` 和 `[EBP-4]` 都是 0。详见第 70 节。06:50 侧别 0 和 1 从 `TTextMap.FSession.FContents` 取出 `TTextContent.FLines`。详见第 71 节。06:53 两侧 `FStreamSize` 相加写入 `AJob.FProgressTotalSize`。详见第 72 节。06:55 两侧 `GetIsSig` 不同且 `OrphansAlwaysSig` 非 0 时，等级直接写成 5 并结束。详见第 73 节。06:56 等级未到 5 时，还存在的一侧会单独推进到结束或等级变成 5。详见第 74 节。06:59 `TTextSession` 的 `+0xAD` 为 1 时，用 `FMap` 和新的 `TSimpleJob` 调用 `ProcessInfoOnly2Run`。详见第 75 节。07:02 `FNeeds` 前 5 个字节有非 0 时，先把 `FJobErrorMsg` 清成空字符串。详见第 76 节。07:05 `FSpecRightDetect` 非 0 且当前内容是右侧时，可以把新字符串写入 `FSpec`。详见第 77 节。07:07 `FNeeds` 下标 0 到 4 里非 0 的字节会调用 `ProcessNeedRun`，然后被写成 0。只有 3 和 4 进入第 59 节的分支。详见第 78 节。07:08 父类 `ProcessNeedRun` 让下标 0 检查 `FClipStream` 和 `FSpec`，下标 1 检查 `FStream`。详见第 79 节。07:10 下标 2 把 `FIsBinary` 和 `FBinaryEditAllowed` 写成 0，并选择 `FCodePage`。详见第 80 节。07:12 代码页是 1200 或 1201 时保留；否则 `0x7b2e28` 返回非 0 会把 `FIsBinary` 写成 1。详见第 81 节。07:13 `0x710188` 先认 `FF FE`、`FE FF`、`EF BB BF`，否则按零字节比例返回 1200 或 1201。详见第 82 节。07:15 比例没有命中时，缓冲里的 `<?xm` 和 `encoding=` 可以替换默认的 65001，但 1200 和 1201 会被退回 65001。详见第 83 节。07:26 `0x7108a4` 先调用 `CoCreateInstance`，失败再用 `CompareStringW` 在 `0x1521028` 的名字表里找代码页。详见第 84 节。07:29 `0x7b2e28` 把控制字节比例和 0.02 比较，大于它才返回 1。`FF FE` 和 `FE FF` 直接返回 0。详见第 85 节。07:31 下标 1 认出 `clipboard://`、`pipe://`、`stdin://`。`FClipStream` 为 0 时调用 `0xdf90b8`。详见第 86 节。07:36 `TTextSession` 的 `+0xAD` 是 `FGenerateLevel`。值 1 叫 `genCompareInfo`。详见第 87 节。07:39 `TLineFileFormat` 把 `+0x30`、`+0x34` 叫做 `FCodePage`、`FCodePageDetect`。详见第 88 节。07:42 下标 2 结束时把 `FLines` 和两个流交给 `0x9ff390`。详见第 89 节。07:44 `TLineFileList` 的虚槽 `+0x30` 空返回，`+0x68` 是 `FHasBOM`。详见第 90 节。07:45 `0x9ff390` 把 `FParser.FHasBOM` 抄到行表的 `FHasBOM`。详见第 91 节。07:51 `0x9ff474` 从低字节 3 往下找同一份 `FLines`。详见第 92 节。07:54 `TFileOutput` 没有 `+0x1C` 和 `+0x20` 的字段名。详见第 93 节。07:55 `0x9ff45c` 取出格式对象，下一条指令读它的 `+0x48`。详见第 94 节。07:57 `0x7a77d8` 按 `TStreamLineParser` 写入 `FCodePage` 和 `FCtrlZIsEOF`。详见第 95 节。07:58 `0x7b8f94` 不读新解析器，只把 `FRangeCount` 写成 1。详见第 96 节。07:59 新解析器经 `0x7b6848` 写到 `FParser`，并把 `FCanFreeStream` 写成 1。详见第 97 节。07:59 `0x6fee80` 在重置行范围时返回 10。详见第 98 节。08:01 压栈的 10 是 `FRanges` 的新元素个数，元素大小是 12。详见第 99 节。08:02 `FRanges` 块头个数写成 10，`FRangeCount` 写成 1。详见第 100 节。08:03 `0x7b8ef8` 按 12 字节走 `FRanges`，偏移 4 的字节为 0 就跳过。详见第 101 节。08:03 `0x7bd9dc` 用下一项或 `FCount` 减去当前项的第一个双字。详见第 102 节。08:04 `0x7b8fe0` 把 `+0x10` 的 `FCount` 抄到 `+0x40`。详见第 103 节。08:05 读 `FCount` 前，`FIsLoaded` 为 0 就按 127 一组继续装。详见第 104 节。08:07 `0x7b6c30` 一组装 128 行，传入的 `0x7F` 是组内最后一项。详见第 105 节。A4 仍是 `executing`，没有发布。

当前 Git 基线为 `425ff51`，分支为 `iteration/v4.02-input-session-parity`；代码已完成 A1/A2/A3 Binary 架构收口。`Final_Releases/LATEST.txt` 已切换到正式发布版 `V4.01_20261015_000000`，其 `BUILD_INFO.txt` 标记为 `Release-Status: released`、`Formal-Audit: PASS`。A4 主记录为 `Source/docs/iterations/A4_TEXT_PLAN.md`，实际操作顺序见 `Source/docs/iterations/A4_RUNBOOK.md`；当前仅冻结 Text 页面迁移目标，不作为本版正式发布依据。历史正式目录永久保留。

后续先完成架构整改、GUI 事实取证和旧路径清理，再扩展功能。当前架构依据为 `Source/docs/ARCHITECTURE_DIRECTION_20261014.md`，GUI 研究依据为 `Source/docs/GUI_RESEARCH_20261014.md`；原 `ARCHITECTURE_RESET_20260908.md` 保留为历史设计证据。主路线为 A0 基线收口 → A1 Binary/Hex Shell 与会话所有权 → A2 任务生命周期 → A3 有界结果查询 → A4 页面逐类迁移 → A5 构建边界 → A6 视觉/交互验收 → F 功能深度。每个主目标固定分成规划回合和执行回合。

规划回合只更新 Markdown、研究和基线证据，不修改生产代码；执行回合只按照已冻结的单轮主记录修改代码和测试。A0 文档执行回合已完成，A1/A2/A3 已完成专项验收并已随 V4.01 正式发布，A4 Text 规划回合已完成并处于 `executing`，当前执行回合尚未完成。执行中发现的新需求或超范围架构分歧进入下一规划回合。

2026-10-15 当前代码、功能、视觉、冗余、GUI 官方资料、Qt 边界和 GitHub Skill 取舍见 `Source/docs/GUI_RESEARCH_20261014.md`、`Source/docs/CURRENT_STATE_AUDIT_20260908.md` 和 `Source/docs/ARCHITECTURE_DIRECTION_20261014.md`。A0 实际基线记录见 `Source/docs/iterations/A0_BASELINE_DOCS_PLAN_20261014.md`，A1 实际记录见 `Source/docs/iterations/A1_BINARY_SHELL_PLAN_20261014.md`，A2/A3 冻结计划见 `Source/docs/iterations/A2_BINARY_TASK_LIFECYCLE_PLAN_20261015.md` 和 `Source/docs/iterations/A3_BINARY_BOUNDED_RESULT_PLAN_20261015.md`。所有记录都区分代码存在、自动测试、实窗证据和正式发布，不把计划目标当成已实现功能。

版本完成定义：任何版本只有在源码目标、自动测试、实窗验证、Install、clean-PATH、Stage、Package、Audit、Extract、Publish、FormalAudit 和发布文档全部通过后，才算本轮完成并正式发布；随后才允许更新 `Final_Releases/LATEST.txt`。未完成版本不得标记为已完成或仅以候选包代替正式发布。

## 1. 产品目标

最低目标：让原 Beyond Compare 用户打开 Compare 后，不看说明书即可按既有习惯完成本地比较、合并和同步任务。

后续目标：在熟悉的界面与工作流基础上，以真实上百 GB 文件能力、更低内存、更快扫描、任务恢复和更清楚的性能反馈超越 Beyond Compare。

明确产品边界：远程、FTP、SFTP、VFS 和版本控制工作流不属于 Compare 的目标，不纳入 Beyond 差距评分、后续迭代或完成门禁。产品目标聚焦本地文件、文件夹、表格、图片、归档、注册表导出、可执行文件、媒体标签、合并和同步。

采用干净实现：可以复现公开可见的布局、信息层级、命令语义和交互流程；使用 Compare 自己的代码、名称、图标和素材，不复制第三方源代码、商标或专有资源。

## 2. 权威依据与查证顺序

界面和行为不明确时，禁止凭印象实现，依次查证：

1. Beyond Compare 官方 Screenshot Gallery：<https://www.scootersoftware.com/home/gallery>
2. Beyond Compare 官方 Feature List：<https://www.scootersoftware.com/kb/feature_compare>
3. Beyond Compare 官方帮助、命令说明和公开产品页面。
4. Qt 6.8 官方文档；涉及 Windows 行为时查 Microsoft 官方文档。
5. 仍不明确时，查成熟开源比较工具并明确记录差异，不能把推测写成产品事实。

每轮调研结论写入 `Source/docs/`，必须包含访问日期、来源 URL、可确认事实、无法确认事项和本轮取舍。

## 2.1 REA-first 研究与状态同步闭环

每个新的 Beyond 对标目标先进行定向 REA 取证，再进入 Compare 迭代。已有逆向报告和证据可以复用；本轮只补齐当前目标缺少的运行时、命令行、资源、配置或函数级证据，不重复进行无目标的全量逆向。

每轮固定按以下顺序执行：

1. 锁定 Beyond 版本、构建号、文件路径和 SHA-256；
2. 使用有效输入取得本轮目标所需的 REA 运行时或静态证据，并记录证据等级、未知项和限制；
3. 审查 Compare 当前源码、测试、正式发布证据和失败日志，形成“Beyond 已观察行为 / Compare 当前状态 / 本轮差距 / 明确不做”的矩阵；
4. 在 `Source/docs/iterations/<iteration-id>.md` 冻结唯一主目标、假设、改动边界、验收矩阵和停止条件，将状态设为 `planned`；
5. 开始修改生产代码或测试后，将主记录状态推进为 `executing`，只按冻结范围执行；
6. 每完成一个可验证阶段，立即把实际命令、退出码、证据路径、未完成项和状态写回主记录，并同步本文件的当前目标；任一失败立即追加 `BUILD_FAILURE_LOG.md`，停止依赖它的下游步骤；
7. 代码、专项测试和本轮回归证据全部满足退出条件后，将主记录设为 `implemented`；完整 Stage、Package、Audit、Extract、Publish、FormalAudit 和材料一致性全部通过后，才设为 `released`，再同步根 `README.md`、`Source/README.md`、版本目录和 `Final_Releases/LATEST.txt`。

这套同步是迭代执行的强制动作，不依赖事后记忆，也不把候选包、静态字符串、离屏结果、宿主限制跳过或打印的 PASS 当作完成证据。产品实现始终沿用 `Source/docs/ARCHITECTURE_DIRECTION_20261014.md` 固定的 C++/Qt 技术栈；REA/JDK 只提供研究证据。

## 3. 每轮开始前强制读取

按以下顺序读取，缺一不可：

1. 根目录 `AGENTS.md`。
2. 根目录 `README.md`。
3. 本文件 `ITERATION_PLAN.md`。
4. 根目录 `BUILD_FAILURE_LOG.md`。
5. `Source/README.md`。
6. 上一正式版的 `TASK_CHECKLIST.md` 和 `BUILD_INFO.txt`。
7. 当前界面对应的调研记录与 `Source/BEYOND_COMPARE_PARITY.md`；后者必须先核对是否过时。

## 4. 统一界面验收标准

每个完整界面都必须验证：

- 菜单名称、分组、顺序、快捷键和启用状态。
- 新建比较类型优先像 Beyond Compare 一样从“会话/新建会话”菜单选择；工作台可作为显眼的新手入口保留或重排，但必须经过本轮调研取舍，不能无依据地挤占比对页面顶部关键空间。
- 专用工具栏的按钮顺序、图标语义、显隐、checked/pressed/disabled 状态。
- 左右路径区、元信息、规则/过滤区、正文、差异概览和状态栏的结构与比例。
- 相同、差异、当前差异、仅左、仅右、冲突、选择和禁用状态。
- 左右对应行/字节、同步滚动、选择同步和上一处/下一处导航。
- 760×520、1200×720 和常用桌面尺寸；Windows 100%/150%/200% DPI。
- 浅色、键盘-only、窄窗、长路径、空态、错误态、运行态、取消态和完成态；深色模式已在 V3.83 彻底移除，不再作为现有产品验收项。
- 所有耗时比较、合并、同步、解析和报告过程都必须实时节流刷新进度、状态、耗时和可取消反馈；刷新本身不得阻塞界面或让取消失效。
- 内容区在完成态保持主要高度；不能为了参数和状态牺牲左右正文。
- 原 Beyond Compare 用户任务脚本无需说明书即可完成。

不以“截图看起来接近”代替交互、可访问性、失败恢复和性能验证。

## 5. 版本路线

| 版本 | 完整主目标 | 预计工期 | 关键验收 |
| --- | --- | ---: | --- |
| V3.46 | 界面基线和对标清单校准 | 已正式发布 | 官方 13 类、14 个画面、浅暗共 28 张基线；删除过时状态；形成统一界面规格 |
| V3.47 | Home View 整页重构 | 已正式发布 | 左侧 New/Auto-saved/保存会话层级；右侧详情/Open/Edit；真实新建和恢复任务 |
| V3.48 | 统一 Session Shell | 已正式发布 | 十类页面统一菜单、单会话标题、路径、命令、正文和紧凑状态栏；独立/嵌入与三档 DPI 已验证 |
| V3.49 | Folder Compare 整页重构 | 已正式发布 | 双树、All/Diffs/Same、Structure、Rules、Filters、Expand/Collapse、Copy、Refresh、日志 |
| V3.50 | Folder Sync 整页工作流 | 已正式发布 | 双向/A→B/B→A、预览摘要、显式接受、取消预览、原子执行、运行中取消、刷新和日志；不伪造删除/暂停/恢复 |
| V3.51 | Text Compare 整页重构 | 已正式发布 | 官方工具栏层级、默认 Diffs、文件信息、双栏正文、缩略图、复制沟槽、过滤、导航和有界编辑边界 |
| V3.52 | Text Merge 与 Text Edit | 已正式发布 | 左/基准（中心）/右三输入与下方可编辑输出；冲突导航和采用命令；双栏差异编辑器内容优先重排 |
| V3.53 | Hex/Binary Compare 整页重构 | 已正式发布 | 官方任务顺序、路径和元信息、偏移/HEX/字符正文、左侧概览、Rules/Format 与真实启用边界 |
| V3.54 | Table Compare 整页重构 | 已正式发布 | 官方任务层、真实启用边界、表头、关键列、容差、列对齐、外部排序和差异导航 |
| V3.55 | Picture Compare 整页重构 | 已正式发布 | 官方任务层、左右尺寸/字节元信息、三视图、变换、容差、导航和真实启用边界 |
| V3.56 | Registry Compare 整页重构 | 已正式发布 | 官方任务层、`.reg` 双栏差异、导航、交换、刷新、规则和真实禁用边界；不伪造 hive/树/编辑 |
| V3.57 | Version/Media/Archive 查看器 | 已正式发布 | 三类任务层、过滤、导航、交换、刷新和真实禁用边界统一；解析与报告语义不变 |
| V3.58 | 报告、设置、帮助和弹窗 | 已正式发布 | 真实主题设置、报告格式/范围/打印边界、帮助与诊断入口统一；不伪造完整设置中心或打印总线 |
| V3.59 | 会话启动与路径恢复 | 已正式发布 | `.bfcsession`、两个文件、两个目录的 GUI 启动恢复；错误状态；明确不冒充工作区或 Shell 扩展 |
| V3.60 | 零学习迁移入口校准 | 已正式发布 | 保存 Binary 会话的真实 Edit 入口与自动保存禁用边界；自动化任务路径通过；真人指标明确未验证 |
| V3.61 | 客户大文件验证工具包 | 已正式发布 | 客户已有文件只读比较；精确字节、耗时、吞吐、首差异、CPU、峰值内存和取消延迟；证据不包含或上传文件内容 |
| V3.62 | 完整工作区 | 已正式发布 | 保存并恢复全部已打开任务、窗口、比较类型和参数；恢复失败可诊断且不丢失原工作区 |
| V3.63 | 真正的多标签会话 | 已正式发布 | 新建、关闭、切换、重排和恢复；未保存状态、关闭提示和焦点行为完整 |
| V3.64 | 全工作流会话管理 | 已正式发布 | 十类工作流统一保存和恢复；Home 搜索、重命名、删除和锁定；工作区 V3 兼容 V1/V2 |
| V3.65 | Windows 资源管理器集成 | 已正式发布 | 文件和文件夹经典右键选择左侧、与选定项比较；当前用户安装、升级、审计和卸载可恢复；Windows 11 新式顶层菜单未冒充完成 |
| V3.66 | Folder Compare/Sync 补齐 | 已正式发布 | 文件级 Move/Delete/Rename；镜像删除预览；暂停、恢复、失败重试、崩溃恢复记录和完整中文日志；危险文件系统边界显式拒绝 |
| V3.67 | Text/Binary 深度交互第一阶段 | 已正式发布 | 独立双栏 Text 编辑器 4 Mi 字符内动态重比较、超限中文边界和 F5 手动重比 |
| V3.68 | Text 主窗格直接编辑 | 已正式发布 | 现有左右主窗格编辑原始文本；按侧保存、动态重比、未保存会话保护和中文确认 |
| V3.69 | Text 书签 | 已正式发布 | 在主比较窗格添加可保存的 Text 书签、菜单/快捷键、导航和多标签隔离；不改变比较算法 |
| V3.70 | Text 手工对齐 | 已正式发布 | 对齐/隔离命令、青绿色视觉标识、明确清空边界以及独立撤销/重做语义 |
| V3.71 | Binary 规则与动态重比 | 已正式发布 | 补齐规则/格式的真实边界和 4 MiB 内未保存内容动态重比，不破坏 64 位偏移及有界内存路径 |
| V3.72 | Folder Merge 三方文件夹合并 | 已正式发布 | 左/基准/右三个目录、三方树状结果、冲突分类、采用左/基准/右/跳过、合并预览、显式确认后执行、取消/失败恢复和中文日志；不改变既有 Folder Compare/Sync 语义 |
| V3.73 | 视觉止血与统一规范 | 已正式发布 | 暗色高亮、空态/运行态状态语义、中文布局和 DPI 可读性修复；冻结新增比较类型、文件格式和独立工作流 |
| V3.74 | 统一 Compare Shell | 已正式发布 | 固定 Text 与共享 Workflow Shell 菜单标题、顺序和助记符；复用既有工具栏、路径/文件信息、左右正文和状态栏契约 |
| V3.75 | 全工作流迁移 | 已正式发布 | 十一类既有工作流迁入统一响应式 Compare Shell；连续缩放下命令、路径、正文和状态不消失、不重叠 |
| V3.76 | 浅色主题稳定版 | 已正式发布 | 固定浅色主题，暂时禁用深色入口；旧深色设置和工作区写回浅色；补齐普通命令按钮浅色样式，防止浅色界面按钮发黑或文字不可读 |
| V3.77 | 取消强制工作台 | 已正式发布 | 资源管理器右键、命令行、会话和工作区直达比较页；普通启动恢复有效上次二进制比较或新建二进制比较；会话主页保留为可选入口 |
| V3.78 | Beyond Compare 各类型细节调研校准与 Binary 进度反馈修复 | 已正式发布 | 逐类型形成布局、命令、路径/信息栏、正文、状态、官方可确认后缀/输入来源、当前 Compare 支持边界和本轮取舍矩阵；`会话 > 新建会话` 类型入口可发现；工作台保留为工具栏/Home 入口且不挤占正文；Binary 比较实时刷新进度、字节、速度、差异、耗时和取消状态；三档窗口缩放不重叠 |

V3.78 已按 `Source/docs/V3.78_BEYOND_COMPARE_HABIT_RESEARCH.md` 的矩阵完成第一阶段收口：新增 `会话 > 新建会话` 类型入口，校准帮助和真实能力边界，修复 Binary 运行态进度反馈，并复核三档响应式缩放。V3.79 收口 Binary 进度与工作台回归，V3.80 收口格式规则配置，V3.81 再以 Qt 自带 HTML 单表只读转换路径补齐一条经过验证的表格格式路径；Excel/XLSX、更多归档、live registry、Text Patch、独立 Text Edit 或远程/VFS 仍不冒充已支持。

### 5.1 V3.73–V3.82 路线（冻结新增比较功能到 V3.79；后续格式系统单独立项）

| 版本 | 完整主目标 | 冻结边界 | 关键验收 |
| --- | --- | --- | --- |
| V3.73 | 视觉止血与统一规范 | 冻结新增比较功能；只修视觉、状态和文本布局 | 黑底黑字、禁用态、中文重叠、裁切和 DPI 挤压修复；760×520、1200×720、100%/150%/200% 文字清晰且不重叠；空输入不再显示“没有差异” |
| V3.74 | 统一 Compare Shell | 冻结新增比较功能；只统一壳体和正文承载 | 固定菜单、紧凑工具栏、路径和文件信息、左右正文和状态栏；Text/Binary/Folder 先迁移验证 |
| V3.75 | 全工作流迁移 | 已正式发布；冻结新增比较功能，只迁移既有工作流到统一外壳 | ZIP、表格、图片、注册表、EXE/DLL、媒体标签、三方文本合并、三方文件夹合并全部迁入；支持从最小窗口到最大化连续拖动，命令按宽屏/紧凑/更多命令自动重排，路径、正文、状态和主要操作不消失、不重叠；不支持命令统一禁用或隐藏并给中文说明 |
| V3.76 | 浅色主题稳定版 | 已正式发布；冻结新增比较功能，只做主题止血和浅色可读性修复 | Home 与设置页深色入口禁用；旧设置/旧工作区 `darkTheme=true` 被忽略并写回浅色；普通 `QToolButton` 在浅色界面下白底深色文字，截图中的深色按钮残留不再作为可交付状态 |
| V3.77 | 取消强制工作台 | 已正式发布；冻结新增比较功能，只改入口和默认落点 | 资源管理器右键、命令行、会话和工作区直达比较页；普通启动进入有效上次二进制比较或新建二进制比较；会话主页成为可选入口 |
| V3.78 | Beyond Compare 各类型细节调研校准与 Binary 进度反馈修复 | 已完成；冻结新增比较功能，只校准入口、帮助、真实边界、Binary 进度和响应式验收 | 每种比对类型已形成“Beyond 参考布局/命令/路径栏/正文/状态栏/官方可确认后缀或输入来源/当前 Compare 支持边界/本轮取舍”矩阵；新建类型入口收口到“会话/新建会话”菜单；工作台保留为工具栏/Home 入口；Binary 进度条、已处理字节、速度、差异数、耗时和取消状态实时节流刷新；100%/150%/200% 三档实窗响应式专项验证左侧不重叠、控件不遮挡、正文不消失 |
| V3.79 | Binary 进度条与工作台占行回归修复 | 已正式发布；只修 V3.78 已承诺但用户实窗确认未达标的两项；不新增格式、解析器或比较算法 | Binary 比较进度条按当前任务 0→100 实时从左向右移动，完成才为 100%；长短文件比较完成后长文件侧仍可浏览完整数据；普通比对页不再显示顶部“工作台”占行，工作台入口转入 `会话 > 工作台` |
| V3.80 | File Formats / Archive Types 可配置第一阶段 | 已发布本机验证版；高 DPI 1.5/2 倍真实 WidgetTest 受当前屏幕物理宽度限制并单独记录 | 当前 Binary/Text/Table/Picture/Registry/Version/Media/Archive 的后缀 mask、优先级、启用/禁用、手动指定能力和真实边界集中可查看；支持恢复默认和保存时提交；不新增解析器 |
| V3.81 | Excel / HTML Table Formats 只读第一阶段 | 已完成；本轮先落地 Qt 自带 HTML 单表只读转换，Excel/QXlsx 保留为后续核查 | `.html`/`.htm`、UTF-8、单个普通非合并表格、64 MiB 上限、临时 TSV 复用既有核心；混合格式、多表、合并单元格、非 UTF-8 使用中文拒绝；不承诺 Excel、编辑或写回 |
| V3.82 | 统一 Compare 外壳 + 全工作流零学习载入/自动比较审计（Binary 首个已确认样本） | 已正式发布本机验证版；150%/200% WidgetTest 按用户决定跳过并记录宿主屏幕限制；不改变比较算法、64 位偏移或有界流式读取 | 类型切换不再像打开多个软件；Binary/普通双文件工作流自动载入/比较；普通双文件主动作统一为“重新比较”；底部状态栏进度居中；非 Binary 隐藏重复全局状态栏；完整 Build、CTest、QML lint、Install、clean-PATH CLI/GUI/UiTest、100% WidgetTest、Package、FormalAudit 通过 |
| V3.83 | 全工作流统一 Compare 外壳与 Beyond Compare 视觉/交互校准第一阶段 | 已发布本机验证版；完成深色模式彻底移除、主窗口本地文件拖放、Binary/Hex Home/Sessions 工具栏、普通双文件“重新比较”语义和 Text 横向工具栏校准；保留各类型专属正文；不改变比较算法和文件格式边界 | Folder、Text、Binary、Table、Picture、Archive、Registry、Version、Media、Merge、Sync 现有工作流保持通过；全新 Configure/Build、CTest 45/45、QML lint、Install、clean-PATH 三档、Package/FormalAudit 通过；WidgetTest 150%/200% 因当前屏幕限制未执行并已记录 |
| V3.84 | Binary 高密度差异性能收口 | 已正式发布；只优化已支持的 Binary 比较最慢路径，不改变文件格式、偏移语义或有界内存边界 | 周期性/高密度差异不再逐段构造未保留对象；读取块与 UI 刷新解耦；同一截图输入 A/B 证据、周期性回归、完整 Build/CTest/Install 通过 |
| V3.85 | 统一任务契约与适配层基础 | 已正式发布 | 统一取消/暂停/恢复、进度、内存预算、结果 sink；Binary/Text/Folder 线程通过适配层运行 |
| V3.86 | Binary 流式引擎 telemetry 基础 | 已正式发布 | 读取次数与峰值缓冲 telemetry；全新 ABI 构建和本机门禁通过 |
| V3.87 | Binary 重同步与极端差异 | 已正式发布 | 64 位滚动哈希锚点预筛选；周期性高密度 A/B 提升约 13%；插入/删除/长度差异结果等价 |
| V3.88 | Text 流式 diff | 已正式发布；完成分段重同步索引和有界结果验证 | 超大文本、编码/换行、虚拟正文和取消/内存边界 |
| V3.89 | Folder 引擎 | 已正式发布；完成元数据预筛选和有界内容比较验证 | 大量文件、磁盘抖动、失败恢复和任务队列 |
| V3.90 | Table 外部执行 | 已正式发布；完成外部排序、归并连接和临时分片验证 | 超大表、键列、临时目录故障和内存预算 |
| V3.91 | Excel/XLSX | 已正式发布；完成 QXlsx MIT 集成、`.xlsx` 选定工作表只读读取、UI 工作表选择和 CLI `--xlsx-sheet` | 公式、合并单元格、多工作表、大表边界和中文拒绝均有测试；`.xls`、编辑/写回和公式计算不承诺 |
| V3.92 | Image/Archive | 已正式发布；Image clip tile、Archive 索引范围校验和有界读取 | 大图/大归档和分块输出；不新增归档格式或内容解压 |
| V3.93 | PE/Media/Registry | 已正式发布；PE COFF/Optional Header/Section/Data Directory 结构化字段，Media/Registry 边界回归 | 不全量读取媒体或加载整个 PE/hive |
| V3.94 | Merge/Sync 结果模型 | 已正式发布；统一计划摘要、冲突阻塞和可执行状态 | 保留确认/预览语义 |
| V3.95 | Beyond Compare 视觉公共 Shell | 已正式发布；公共动作槽位、所有权标记和结构测试 | Folder/Text/Binary/Hex 共享公共几何和动作槽位 |
| V3.96 | 视觉 100 分验收 | 已正式发布；官方操作脚本、逐页实窗证据和最终评分 | 键盘/DPI/响应式/长路径/状态矩阵全部有证据 |
| V3.97 | 输入安全边界收口 | 已正式发布；修复 XLSX/ZIP 资源消耗、Folder Move 源对象并发保护和恢复日志读取边界 | 恶意/临界输入在大分配和危险文件操作前以中文拒绝；正常工作流回归；完整本机门禁及版本、清单、最终评分、FormalAudit 证据一致 |

### 5.8 V3.98–V4.02 原路线（2026-09-08 已被架构整改路线取代）

以下保留原计划与测试编号供追溯，不再作为后续版本执行承诺。当前执行顺序和验收以本文开头与 `Source/docs/ARCHITECTURE_RESET_20260908.md` 为准，旧文档中的 V4.00–V4.03 排期不再生效。

| 版本 | 唯一主目标 | 主要交付 | 明确不做 | 完成信号 |
| --- | --- | --- | --- | --- |
| V3.98 | 比较页统一拖放输入闭环 | 已正式发布；普通双文件工作流和 Folder Compare 在路径区、空态区、正文区及主要子控件接收本地文件；单输入填侧、双输入自动比较、已有输入替换确认和中文边界 | 不迁移公共 Shell；不改变比较算法；三方 Merge/Sync 暂不接入三输入拖放；资源管理器手工跨窗口拖放受 Computer Use RPC 限制未独立采集 | 真实 Qt 事件测试、100%/150%/200% Windows 窗口、完整 CTest、QML lint、Install、clean-PATH 和发布门禁 |
| V3.99 | 公共 Compare Shell 实际所有权迁移 | 一个 Shell 持有菜单、会话标题、动作槽位、路径/文件信息、状态/进度；Folder/Text/Binary/Hex 只提供正文和专属动作 | 不新增格式；不迁移三方工作流；不通过运行时复制页面 QAction 实现 | `SH-01`–`SH-12` 结构、生命周期、焦点、几何和回归测试；V3.84 性能基线不退化 |
| V4.00 | 其余工作流接入公共 Shell 与逐页视觉校准 | Table、Picture、Archive、PE、Media、Registry 接入同一外壳；统一空态、载入、运行、取消、完成、失败和进度规则；逐页对齐官方公开层级 | 不宣称复制 Beyond 专有素材；不新增未验证格式 | `VP-01`–`VP-18` 逐类型状态/动作/几何测试；760×520、1200×720 和三档进程缩放 |
| V4.01（历史路线） | 三方 Merge/Sync 输入与冲突交互 | 已被 2026-10-14 架构路线取代；V4.01 现有候选只证明路径输入/会话默认值/视觉修复的一部分 | 不把候选包写成正式版本 | 以 `Final_Releases/V4.01_20260910_130000` 的实际候选材料为准 |
| V4.02（历史路线） | 发布与外部验证闭环 | 已被 A0→A1→A2→A3→A4→A5→A6→F 路线取代 | 不用小文件、稀疏文件或本机结果替代客户证据 | 后续阶段重新定义证据矩阵 |

上述路线中的 V3.98–V4.01 是产品实现版本，V4.02 是验证与发布闭环版本。若某版的唯一主目标未完成，后续版本顺延，不通过改名或提前发布掩盖未完成项。

V3.73 的设计基线来自 `Source/docs/ui-mockups/V3.73_TEXT_COMPARE_TARGET.{svg,png}`、`Source/docs/ui-mockups/V3.73_STRUCTURED_COMPARE_TARGET.{svg,png}` 和 `Source/docs/ui-mockups/V3.73_OPTIONAL_HOME_TARGET.{svg,png}`；V3.74 的固定菜单收口见 `Source/docs/V3.74_COMPARE_SHELL_RESEARCH.md` 与 `Source/docs/V3.74_COMPARE_SHELL_RELEASE.md`；V3.75 的全工作流响应式外壳收口见 `Source/docs/V3.75_FULL_WORKFLOW_SHELL_RESEARCH.md` 与 `Source/docs/V3.75_FULL_WORKFLOW_SHELL_RELEASE.md`；V3.76 的浅色主题止血见 `Source/docs/V3.76_LIGHT_THEME_STABILIZATION_RESEARCH.md` 与 `Source/docs/V3.76_LIGHT_THEME_STABILIZATION_RELEASE.md`；V3.77 的直接入口收口见 `Source/docs/V3.77_DIRECT_ENTRY_RESEARCH.md` 与 `Source/docs/V3.77_DIRECT_ENTRY_RELEASE.md`；V3.78 的逐类型细节、后缀/输入来源和全工作流进度要求见 `Source/docs/V3.78_BEYOND_COMPARE_HABIT_RESEARCH.md`。设计 SVG/PNG 只是效果图，不是已实现产品截图。

V3.79 的回归硬门禁已正式收口：Binary 进度条必须按当前后台比较任务从 0% 实时推进到 100%，不能只更新底部状态文字；长文件 vs 短文件时，重叠部分扫描完成后进度条到 100%，额外尾部作为长度差异/仅左侧或仅右侧差异记录，不拖住进度条，也不能截断长文件侧浏览。所有非 Binary 比对/合并/查看页面不得因为“工作台”按钮或空工具栏额外占用顶部高度；工作台只能作为 `会话 > 工作台` 或 Home 入口存在。

V3.82 的新调研入口为 `Source/docs/V3.82_BINARY_ZERO_LEARNING_AUTO_COMPARE_RESEARCH.md`：用户先提供 Binary 图样，但该样本不代表其他工作流没有同类问题；必须先完成全工作流单侧载入、双侧触发和进度位置审计，再实施公共规则或逐类型修复。

### 5.3 V3.83 执行顺序（根据新增用户反馈调整）

1. **先行清理：彻底删除深色模式**。移除 Home/设置页入口、QML 主题状态、`CompareWindow::setDarkTheme`、深色样式分支、`appearance/darkTheme` 持久化和工作区主题字段；旧工作区仍按既有版本兼容策略读取，但不再恢复或写回主题状态。同步更新单元/UI 测试，证明产品只保留浅色路径。
2. **零学习拖放入口**。将拖放处理从 Home 专属 `DropArea` 提升为 Compare 主窗口可接收的本地 URL 入口：两个普通文件进入 Binary，两个目录进入 Folder，混合类型/非本地 URL/数量不符显示中文原因；两侧文件载入后沿用 V3.82 自动比较，不改变三方 Merge/Sync 的确认流程。先补行为测试，再做 Windows 实窗拖放验证。
3. **继续公共外壳和逐页校准**。沿用 `V3.83_COMPARE_SHELL_PARITY_RESEARCH.md` 与 `V3.83_VIEW_ACTION_MODEL_DESIGN.md` 的动作所有权边界，完成公共动作模型、命令栏和路径/状态区的视觉校准；拖放和主题清理不得通过运行时复制页面 QAction 或扩大比较算法范围实现。

拖放问题此前未在计划中单列：现有代码只有 Home 页的 `DropArea`，比较页没有统一原生拖放事件，因此不能把现状描述成 Beyond Compare 式“拖到当前窗口即可比较”。本轮将以“比较页任意空态/正文区域可接收两个本地输入、运行中明确拒绝、失败原因中文可见”为验收边界，不承诺 Windows 资源管理器扩展或远程 URL。

### 5.4 V3.84 执行顺序

1. 先固定截图中的高密度差异复现：记录循环次数、对齐调用、差异段数量和吞吐，区分算法热点与磁盘基线。
2. 只在达到差异保留上限且继续扫描时合并未保留差异段；GUI 和性能工具按读取块推进，进度刷新独立节流。
3. 用周期性、稀疏、插入、长度差异和相同文件回归；完成全新 Build、CTest、Install、性能 A/B 后再进入发布门禁。

### 5.5 V3.85 执行顺序

详细架构与闸门见 `Source/docs/V3.85_TASK_FRAMEWORK_ARCHITECTURE.md` 和 `Source/docs/UNIFIED_COMPARE_PLATFORM_PLAN.md`。

1. 先建立 CompareTaskController、TaskScheduler、Cancellation、Progress、MemoryBudget、ResultSink 和 Adapter 契约；不改现有算法结果。
2. 用 Binary、Text、Folder 三个兼容适配器接入旧实现；先完成任务状态、进度、取消、错误和结果落盘单元测试。
3. 固定数据集执行同机 A/B，记录吞吐、首差异、峰值内存、取消延迟和结果区间；完整 CTest、Install、clean-PATH 和 UI 回归通过后，才进入 V3.86 Binary 200 GB 引擎。

### 5.6 V3.96 历史可执行迭代合同与回归矩阵（不作为当前迭代目标）

#### 主目标与不变项

- **历史唯一主目标**：Beyond Compare 视觉公共 Shell 第二阶段。
- **必须保持不变**：Binary/Text/Folder/Table/Picture/Archive/Registry/Version/Media/Merge/Sync 的比较结果、文件格式边界、会话/工作区语义、V3.84 的大差异性能保护和 64 位有界读取。
- **历史本轮不接入**：Excel/XLSX、远程/VFS、新归档格式、完整 File Formats、新的比较算法、第三方代码或资源。
- **完成定义**：Folder、Text、Binary/Hex 共享一个创建阶段 Shell 所有者和动作模型；公共几何、动作槽位、路径/文件信息、状态/进度和扩展行通过结构与交互测试；视觉证据覆盖宽屏、最小窗、键盘-only 和三档进程缩放。
- **复用优先门**：任何新增能力先检查 Qt 原生组件、现有项目模块和许可证兼容的成熟开源库；只有现有轮子无法满足当前语义、性能或许可证要求时，才写最小自有胶水或适配层，并在研究记录中说明理由。

#### 增量 A：模型与设计门

1. 设计 `CompareShell` 等价模型：公共菜单、会话标题、动作槽位、pane header、状态/进度容器；View 仅提供正文、路径字段描述、专属动作和扩展行。
2. 为动作定义稳定 ID、显示顺序、快捷键、启用/禁用规则和 View 归属；动作在创建阶段注册，禁止运行时复制页面 QAction。
3. 先写结构测试：公共 Shell 所有者数量、动作槽位顺序、View 专属动作隔离、Merge/Sync 扩展点存在且不串页。
4. 验证信号：模型测试通过；现有 45 项 CTest、响应式命令测试和 Text/Binary 专项在未迁移页面上保持通过。

#### 增量 B：Folder/Text 迁移

1. Folder 和 Text 迁入公共 Shell，保留各自双树/双编辑器正文；删除其重复菜单/状态壳体所有权，但不删除正文专属控件。
2. 结构测试：两页使用同一 Shell 类型/角色，公共动作顺序一致，View 动作只在当前页可见。
3. 交互测试：空态、单侧载入、双侧自动比较、重新比较、互换、下一处/上一处、取消、完成、失败、长路径 tooltip、键盘 tab 顺序。
4. 验证信号：Folder/Text 专项测试、完整 CTest、响应式三档均通过；任何菜单生命周期、sizeHint、文本路径高度或状态栏回归立即停止迁移。

#### 增量 C：Binary/Hex 迁移

1. Binary/Hex 迁入同一 Shell 动作模型，保留 V3.84 性能核心、底部进度条、差异概览和 HexView 正文。
2. 交互测试：单侧立即显示、双侧自动比较、规则/格式、All/Diffs/Same、Copy、Next/Prev、Swap、Recompare、取消和达到差异上限后的继续扫描。
3. 性能回归：使用 V3.84 截图输入、周期性高密度差异、稀疏差异、插入、长度差异和相同文件；记录吞吐、首差异、差异段数、峰值内存和取消延迟。
4. 验证信号：V3.84 2 MiB 诊断范围不得回退到秒级以上；性能结果与 V3.84 同机 A/B，不能用不同文件或不同缓存状态替代。

#### 增量 D：视觉与响应式证据

1. 每个首批 View 采集 760×520、1200×720、最大化三档几何 JSON 和实窗 PNG；PNG 只作辅助，结构/交互断言是主证据。
2. 覆盖 Windows 100%/150%/200% 进程缩放、窄窗“更多命令”、缩小再放大、长路径、空态/错误态/运行态/取消态/完成态。
3. 键盘-only：菜单助记符、动作快捷键、Tab 顺序、焦点可见性、Esc 取消和 Enter 确认；不得依赖鼠标截图通过。
4. 验证信号：控件不消失、不重叠、不越界、不裁字；公共槽位顺序和启用状态在三档缩放下保持一致。当前屏幕无法容纳的 WidgetTest 150%/200% 继续记录限制，不用 offscreen 冒充实窗证据。

#### 增量 E：全量回归与发布门禁

1. 静态与构建：PowerShell 7 Toolchain、全新 Configure、Release Build、源码生成产物审计、QML lint。
2. 自动测试：完整 CTest 45/45、Folder/Text/Binary/Hex 专项、响应式命令测试、CompareWindow UiTest。
3. 运行树：Install、依赖审计、clean-PATH CLI/GUI/UiTest 100%/150%/200%；WidgetTest 100%，150%/200%按宿主屏幕边界记录。
4. 封包：Stage、Package、Audit、Extract、Publish、FormalAudit；确认 ZIP/运行树/源码树文件数、长度、SHA-256 一致。
5. 只有全部门禁通过且发布文档无 pending 后更新 `Final_Releases/LATEST.txt`；历史正式目录永久保留，最后清理 `_build`、`_install`、暂存和解压目录。

#### 失败处理与回归规则

- 任一命令、构建、测试、实窗或封包失败，立即停止其下游步骤，先查 `BUILD_FAILURE_LOG.md`，追加 F 编号和原始错误，再从受影响阶段及全部下游门禁重跑。
- 不接受“截图看起来像”“单个测试通过”或“offscreen 通过”作为公共 Shell 完成证据。
- 不允许把 V3.84 性能修复、V3.83 拖放/浅色收口或既有比较结果回归隐藏在视觉重构中；每次增量都必须有可对照的 V3.84 基线。
- 不允许重复实现已有成熟能力：界面优先复用 Qt `QMainWindow/QMenuBar/QToolBar/QAction` 与 Model/View；Binary delta/同步先评估 xdelta3（Apache-2.0）、librsync（LGPL-2.1）、bsdiff（BSD 风格）和 ImHex 的公开分层，再决定是否保留自有比较核心。

V3.75 的响应式硬门禁：普通工作流支持在 `760×520` 到最大化之间连续拖动，Text 支持在 `760×480` 到最大化之间连续拖动；达到最小尺寸后由窗口约束阻止继续缩小，不在不可用尺寸内硬塞控件。必须覆盖宽屏、紧凑、更多命令三种模式及断点前后，验证缩小再放大后命令可恢复、路径与正文仍可见、Shell 各行不相交、可见命令不越界也不裁字。100%/150%/200% 进程缩放和用户拖动窗口是两类独立门禁，不能互相替代。

### 5.7 V3.97 已完成迭代合同与证据

**历史唯一主目标：现有本地输入与文件操作的安全边界收口。** 已以最小源码修改和可重复测试关闭三个静态审查风险；详细验收矩阵与发布材料见 `Source/docs/V3.97_INPUT_SAFETY_ACCEPTANCE.md`。

1. **XLSX 资源边界**：保留 64 MiB 包和 1000000 单元格工作表限制；在 QXlsx XML 全量读取前增加条目数、单条目/总解压数据及必要目录大小限制。上限须覆盖实际读取，不能只信任 ZIP 声明值；检查与加载须使用同一受控输入。超过限制或结构不一致时用中文拒绝，正常多工作表选择保持可用。
2. **ZIP 中央目录边界**：将接近 `INT_MAX` 的条目上限改为明确且可负担的有限值，同时限定中央目录与保留名称等元数据；在向结果容器追加前检查累计预算。继续只比较元数据，不新增解压写入或归档格式。
3. **Folder Move 与恢复记录**：复制、最终源校验和源删除必须绑定同一源文件对象，在并发写入或替换场景下安全失败；仅在删除前再次按路径检查大小/时间不足以关闭窗口。恢复日志在 JSON 全量读取前限制字节数，并限制可恢复条目数；超限和失败提示中文，合法旧日志继续兼容。
4. **针对性回归**：高压缩比、伪造解压大小、超量条目/中央目录、正常 ZIP/ZIP64/XLSX、Move 并发替换/写入、取消/复制失败保源，以及超大/边界恢复日志均有可重复用例；新增或修改错误验证中文可见。
5. **完整门禁与证据**：按第 7 节执行全新 Release、完整 CTest、QML lint、独立运行、三档实窗和 ZIP 审计；生成本轮 BUILD_INFO、TASK_CHECKLIST、逐项最终评分及 FormalAudit 日志，核对版本/构建号/产物哈希/状态。所有必须门禁完成且材料一致后才更新 `LATEST.txt`。

**不变项**：Binary 的比较结果、64 位偏移和有界流式读取；各工作流既有比较语义；普通文件确认/预览/取消；会话与工作区兼容性。禁止借此新增比较类型、格式、远程/VFS 或无关 UI 重构。客户真实 100GB/300GB 验证继续单列，不能由本轮恶意小输入测试外推。

### 5.2 大文件验证环境约束

- 开发机硬盘容量不足，不在本机创建或保留真实 100GB/300GB 测试输入。
- 不使用稀疏文件冒充真实占用空间的大文件，不用 16 GiB 或更小结果外推 100GB/300GB。
- 本机负责比较正确性、有界内存、采集工具和小规模回归；客户目标机负责真实 100GB/300GB、物理磁盘和实际负载验证。
- 发布状态必须严格区分：`本机回归通过`、`已具备客户验证条件`、`客户真实大文件验证通过`。没有完整客户证据时不得使用第三种表述。
- 客户数据返回后，可在 V3.71–V3.72 之间插入针对真实瓶颈的性能版本；优化必须有同机、同文件、同条件的串行 A/B 和客户复验。

## 6. 每轮实施流程

**用户新增发布要求（2026-08-30）：每一个版本在全部正式条件通过后必须正式发布。** 发布顺序固定为 Stage → Package → Audit → Extract → Publish → FormalAudit；只有 FormalAudit 通过且发布文档无 pending 时，才更新 `Final_Releases/LATEST.txt`。150%/200% WidgetTest 若仅因本机屏幕物理尺寸不可达，记录为环境限制，不阻塞本机可执行门禁、当前版本收口或下一版本迭代；不得把未执行写成通过，正式发布仍须满足可达的正式门禁条件。

1. 读取第 3 节全部文件并检查 `BUILD_FAILURE_LOG.md` 是否已有相关错误。
2. 只选择表格中一个完整主目标；V3.73–V3.78 期间冻结新增比较功能，并先定义不改变的算法和业务语义。
3. 联网调研并写本轮研究记录；模糊项未查清前不得实现。V3.78 必须逐类型覆盖 Folder、Text、Hex/Binary、Table、Picture、Registry、Archive、Version/EXE-DLL、Media、Text Merge、Folder Merge 和 Sync，并同步调研每类官方可确认的后缀、输入来源、可配置格式边界和当前 Compare 真实支持范围，不能用一个“统一 Shell”结论替代各类型细节。
4. 保存 Beyond Compare 官方参考图和当前 Compare 同尺寸基线，不把参考图打进运行包。
5. 做最小而完整的界面改动；不顺手重构无关代码。
6. 增加行为断言、几何证据、状态截图和用户任务脚本。
7. 通过第 7 节全部门禁后，更新两份 README 和发布证据。
8. 正式目录复验全部通过后才更新 `LATEST.txt`。
9. 安全清理本轮构建、安装、staging、日志和失败包；历史正式版本永久保留。若为避免覆盖而先移动到工作区外隔离目录，必须在正式版、ZIP、`LATEST.txt` 和正式运行门禁全部复核通过后清除这些隔离目录，不能长期占用磁盘。
10. 将本轮新出现且已查明根因的失败补充到 `BUILD_FAILURE_LOG.md`。

### 6.1 每轮操作卡

为避免依赖聊天记录，每轮都保留两份互相链接的 Markdown：

- **主记录**：说明唯一主目标、假设、不变语义、允许/禁止修改范围、验收矩阵、证据边界和最终状态。
- **操作卡**：说明当前剩余事项、严格执行顺序、完整命令、通过条件、失败后的重跑起点、发布顺序和证据模板。

主记录解决“做什么以及什么时候算完成”，操作卡解决“下一步怎么做”。每完成一个阶段，先在操作卡填入命令、退出码、证据路径和边界，再同步主记录和本文件。后续新迭代直接复制上一轮操作卡，替换目标、文件、验收编号和版本元数据；不得只复制计划勾选项。

A4 文件夹比较的[主记录](Source/docs/iterations/A4_FOLDER.md)和[操作卡](Source/docs/iterations/A4_FOLDER_RUN.md)含本机实窗回执。上一轮 Text 的材料保留在 `A4_TEXT_PLAN.md`、`A4_RUNBOOK.md` 和 `A4_UI_GEOMETRY.md`。

### 6.2 效率规则

允许把多个阶段放进一个 PowerShell 7 顺序编排入口，以减少重复启动、路径检查和日志收集；编排入口必须逐阶段检查退出码、遇到失败立即停止，并保留每阶段原始证据。阶段可以统一编排，证据不能合并成一个总的 `PASS`。

可以批处理一次完成：整轮资料/进程/脚本预检、完整命名映射和静态扫描、受影响 CTest 正则、三档运行时验证、发布阶段顺序调用。只改 Markdown 或证据说明时，只做文档和差异检查，不重跑源码门禁。工具链、Configure、完整 CTest、QML lint、Install、clean-PATH、实窗、安装树审计和 Stage/Package/Audit/Extract/Publish/FormalAudit 的实际要求不能删除；代码、测试、CMake、脚本、依赖或发布元数据变化后，从受影响阶段重新执行。

## 7. 每个正式版本的测试与发布门禁

### 7.1 源码与自动测试

- 工具链检查为 `RESULT=READY`。
- 从不存在的 `_build`、`_install` 开始全新 Release。
- 完整 CTest 全绿；不得只跑受影响单测替代全量测试。
- QML lint 退出码 0。
- 版本字符串、数值版本、构建号和 PE 资源一致。

### 7.2 界面与迁移测试

- 当前界面的官方参考、改前、改后三组证据。
- Windows 100%/150%/200% 真实窗口，不使用 offscreen 截图冒充实窗。
- 规定窗口尺寸、长路径、空/运行/取消/失败/完成状态。
- 菜单、工具栏、Tab 顺序、快捷键、焦点链、屏幕阅读名称和状态反馈。
- 按本轮 Beyond Compare 用户任务脚本逐步操作并记录成功率。

### 7.3 独立运行与封包

- Qt/VS 从 PATH 移除后的 install、staging、正式目录 CLI 和 GUI。
- 重复安装后 Qt6Core 哈希稳定并匹配官方原件。
- 运行包与源码包分开；源码包不得含 `.obj`、`.pdb`、EXE、DLL、缓存或构建目录。
- ZIP 条目全部使用 `/`；逐项审计路径、长度和 SHA-256；无绝对路径、重复项或缺失项。
- `TASK_CHECKLIST.md`、`BUILD_INFO.txt`、根 README 和 Source README 状态一致且无 pending。
- 最后更新 `Final_Releases/LATEST.txt`。

## 8. 零学习迁移任务

从 V3.47 起持续执行；V3.73–V3.78 以这些任务继续做正式真人用户验收脚本，V3.78 完成前不把“零学习替代 Beyond Compare”当作已完成：

1. 从 Home View 新建文件夹比较并恢复上次会话。
2. 过滤到差异项，展开目录并打开一个不同文件。
3. 跳到下一处/上一处差异，从一侧复制到另一侧并刷新结果。
4. 比较文本、切换 All/Diffs/Same、复制差异段、编辑并保存。
5. 执行三方文本合并并解决冲突。
6. 比较两个二进制文件，跳转偏移、搜索、编辑并导出报告。
7. 建立文件夹同步预览，检查方向后执行并查看日志。
8. 保存工作区，关闭程序，重新打开并恢复全部会话。

正式迁移目标：核心任务完成率 100%；关键命令无需口头提示；首次寻找关键命令的中位时间不超过 5 秒；无数据损坏或不可恢复状态；V3.78 完成后再据此复评零学习替代 Beyond Compare。

## 9. 超越阶段指标

- 100GB 与 300GB 真实文件由具备容量条件的客户目标机验证，不用小文件外推。
- 热缓存/冷缓存、同盘/跨物理盘、相同/稀疏差异/密集差异分别测试。
- 记录硬件、GB/GiB、吞吐、总耗时、首个结果时间、峰值私有内存、CPU、磁盘吞吐和取消延迟。
- 客户证据必须脱敏且不包含文件内容；缺少输入字节数、硬件、场景、正确性或日志的结果不能进入正式性能结论。
- UI 在后台比较、搜索、报告和取消期间持续响应。
- 支持任务暂停/恢复、崩溃恢复、输入变化检测和临时文件回收。
- 建立串行交替 A/B 基准与自动退化阈值，不使用并行磁盘争用数据。

## 10. 根目录永久结构

后续清理后的根目录固定保留：

- `Final_Releases/`
- `Source/`
- `AGENTS.md`
- `README.md`
- `ITERATION_PLAN.md`
- `BUILD_FAILURE_LOG.md`

除以上六项外，根目录中的构建、安装、staging 和临时证据必须在确认安全后清理；正式发布完成后，本轮工作区外的可重建隔离目录也必须清除。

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
- 20261129-194423-876 SealDocs [passed]，退出码 0。仅冻结复核文档，运行包不作任何写入。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\prepare_seal.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194423-876-SealDocs.log
- 20261129-194424-516 SealPackage [passed]，退出码 0。正式材料封存后再次完整复核；不修改正式运行树。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Package。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194424-516-SealPackage.log
- 20261129-194426-691 SealAudit [passed]，退出码 0。正式材料封存后再次完整复核；不修改正式运行树。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase Audit。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194426-691-SealAudit.log
- 20261129-194429-260 SealFormalAudit [passed]，退出码 0。正式材料封存后再次完整复核；不修改正式运行树。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\Source\tools\package_release.ps1 -Phase FormalAudit。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194429-260-SealFormalAudit.log
- 20261129-194433-932 SealTrees [passed]，退出码 0。独立将安装树和工作区源码逐文件对照正式清单，包括完整性和两份清单 SHA-256。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\trees_check.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194433-932-SealTrees.log
- 20261129-194504-946 Latest [passed]，退出码 0。在正式目录运行、元数据封存、完整清单复核全部通过后原子切换并回读指针。 命令 pwsh -NoProfile -File D:\software\BinaryFileComparer_Releases\work\v402_20261129_192657\latest.ps1。原始记录 D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/release/20261129-194504-946-Latest.log
- 20261129-194704 Archive [passed]，退出码 0。正式及历史候选原始证据已先逐文件核对归档；既存 774 个工作文件登记 SHA-256，不纳入新版本。归档：D:\software\BinaryFileComparer_Evidence\V4.02_20261129_192657
- 20261129-194733 Cleanup [passed]，退出码 0。已清除本轮构建、安装、暂存、还原及两份 prior 隔离；已验证的旧工作资料 774 个文件原样移至 D:\software\BinaryFileComparer_Evidence\V4.02_20261129_192657\preexisting-work，哈希复核一致。保留正式及历史版本，根目录无构建缓存。
## 2026-11-29 V4.03 维护候选：本机验证回执（非发布记录）

- 204212-351 Toolchain [passed] rc=0；新一轮工具链检查 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Toolchain；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204212-351-Toolchain.log
- 204216-361 Configure [passed] rc=0；全新配置；项目脚本拒绝重复使用已有构建树 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Configure；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204216-361-Configure.log
- 204407-007 BuildRepro [passed] rc=0；只增加回归用例，生产代码仍为原行为 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204407-007-BuildRepro.log
- 204613-541 Repro [failed] rc=6；旧实现用新断言复现；预期失败，不进行发布 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/focus.ps1 -Scale 1.5 -Label before；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204613-541-Repro.log
- 204818-932 CleanBuild [passed] rc=0；修复后全量重新编译，核验 Ninja 头依赖 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build -CleanFirst；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\204818-932-CleanBuild.log
- 205051-867 Fixed150 [passed] rc=0；修复后的 Windows 实窗、真实后台终态及列表投放 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/focus.ps1 -Scale 1.5 -Label fixed150；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205051-867-Fixed150.log
- 205148-918 Fixed100 [passed] rc=0；专项实窗：新场景、同线程真实结束、小窗和最大化，核对有效DPR 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\focus.ps1 -Scale 1 -Label fixed100；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205148-918-Fixed100.log
- 205155-031 Fixed200 [passed] rc=0；专项实窗：新场景、同线程真实结束、小窗和最大化，核对有效DPR 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\focus.ps1 -Scale 2 -Label fixed200；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205155-031-Fixed200.log
- 205202-920 Test [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Test；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205202-920-Test.log
- 205433-973 QmlLint [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase QmlLint；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205433-973-QmlLint.log
- 205437-890 Install [passed] rc=0；独立执行并检查原生退出码 命令：pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Install；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205437-890-Install.log
- 205448-954 InstallAudit [passed] rc=0；逐项审计安装树 命令：pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir _install/v3-msvc2022-release；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205448-954-InstallAudit.log
- 205449-983 ExplorerRegistry [passed] rc=0；仅隔离注册表，不操作用户 Explorer 命令：pwsh -NoProfile -File Source/tools/test_explorer_integration.ps1 -ManagerScript Source/tools/manage_explorer_integration.ps1 -TestExecutable _install/v3-msvc2022-release/Compare.exe；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205449-983-ExplorerRegistry.log
- 205451-738 RuntimeCli100 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205451-738-RuntimeCli100.log
- 205452-853 RuntimeGui100 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205452-853-RuntimeGui100.log
- 205535-385 IndependentUiReceipt [passed] rc=0；独立实窗复测 focus.ps1 -Scale 1.5 -Label independent-ui-1795956745927 退出 0，15 通过、0 失败、0 跳过，6619 ms。文件夹断言读两侧最终路径，二进制三组等待实际后台线程结束。拖放由 Qt 投入真实窗口，本条复核原始用例日志。 命令：rg -n ^Totals: 15 passed, 0 failed, 0 skipped, 0 blacklisted D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\independent-ui-1795956745927.qtest.txt；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205535-385-IndependentUiReceipt.log
- 205608-491 InstallSample [passed] rc=0；安装版实比同文件、长度不同文件；不使用客户数据 命令：pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V4.03_20261129_203709/binary_sample.ps1 -Runtime _install/v3-msvc2022-release -Label install；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205608-491-InstallSample.log
- 205454-471 UiTest100 [passed] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205454-471-UiTest100.log
- 205714-301 WidgetTest100 [passed] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205714-301-WidgetTest100.log
- 205729-998 RuntimeCli150 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205729-998-RuntimeCli150.log
- 205730-777 RuntimeGui150 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205730-777-RuntimeGui150.log
- 205732-233 UiTest150 [passed] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\205732-233-UiTest150.log
- 210010-143 WidgetTest150 [passed] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 1.5；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210010-143-WidgetTest150.log
- 210026-763 RuntimeCli200 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210026-763-RuntimeCli200.log
- 210027-603 RuntimeGui200 [passed] rc=0；只用系统 PATH；从对应实际 EXE 读取版本或打开、关闭实窗 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir _install/v3-msvc2022-release -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210027-603-RuntimeGui200.log
- 210029-229 UiTest200 [skipped-host-limit] rc=0；整组结果；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe -ScaleFactor 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210029-229-UiTest200.log
- 210030-047 WidgetTest200 [skipped-host-limit] rc=0；控件实窗；受工作区限制而跳过不算通过 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\widget.ps1 -Scale 2；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210030-047-WidgetTest200.log
- 210356-148 CandidateCleanup [passed] rc=0；仅清理本轮已验证的构建、安装副本。保留 CTest 原始日志和所有历史正式目录。 命令：pwsh -NoProfile -File D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\clean_candidate.ps1；记录：D:\software\BinaryFileComparer_Evidence\V4.03_20261129_203709\210356-148-CandidateCleanup.log
- 224510-090 Toolchain [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Toolchain · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\224510-090-Toolchain.log · 下一步全新配置。
- 224627-006 Configure [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Configure · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\224627-006-Configure.log · 空构建树，下一步编译改前断言。
- 224731-831 Research [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/refs.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\224731-831-Research.log · 留存本轮参考网页。
- 224647-142 BaselineBuild [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\224647-142-BaselineBuild.log · 下一步采集改前窗口。
- 225001-075 BaselineUi [failed] rc=4 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 1 -Label before100 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225001-075-BaselineUi.log · 改前真实窗口比较菜单与运行时投放。
- 225433-589 CleanBuild [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build -CleanFirst · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225433-589-CleanBuild.log · 从本次新配置的空树清理后重新完整编译。
- 225703-685 Focus100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 1 -Label after100 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225703-685-Focus100.log · 逐项重跑改前四个断言并验证中文拒绝、重试与旧功能。
- 225801-016 Focus150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 1.5 -Label after150 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225801-016-Focus150.log · 记录本机可达尺寸、真实 DPR 与截图。
- 225811-617 Focus200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 2 -Label after200 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225811-617-Focus200.log · 记录本机可达尺寸、真实 DPR 与截图。
- 225822-974 Affected [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/affected.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225822-974-Affected.log · Folder、任务、CLI、工作区回归。
- 225824-637 Test [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Test · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\225824-637-Test.log · 全量 CTest。
- 230158-277 FinalBuild [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build -CleanFirst · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230158-277-FinalBuild.log · 小窗状态、菜单可用性、Partial 结果和重试专项一并重编。
- 230419-991 FinalFocus100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 1 -Label final100 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230419-991-FinalFocus100.log · 复验结果文字、操作菜单、独占读与任务。
- 230429-307 FinalFocus150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 1.5 -Label final150 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230429-307-FinalFocus150.log · 修正后 150% 实窗。
- 230440-133 FinalFocus200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/focus.ps1 -Scale 2 -Label final200 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230440-133-FinalFocus200.log · 修正后 200% 可达实窗。
- 230451-708 Affected [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/affected.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230451-708-Affected.log · Folder、任务、CLI、工作区回归。
- 230453-444 Test [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Test · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230453-444-Test.log · 全量 CTest。
- 230733-169 QmlLint [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase QmlLint · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230733-169-QmlLint.log · QmlLint
- 230736-258 Install [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Install · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230736-258-Install.log · Install
- 230743-709 InstallAudit [passed] rc=0 · pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230743-709-InstallAudit.log · 安装树和官方 QtCore 核对。
- 230744-350 RepeatInstall [passed] rc=0 · pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Install · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230744-350-RepeatInstall.log · 同目录重复安装。
- 230749-262 RepeatAudit [passed] rc=0 · pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230749-262-RepeatAudit.log · 重复安装后再次核对 QtCore。
- 230749-906 Explorer [passed] rc=0 · pwsh -NoProfile -File Source/tools/test_explorer_integration.ps1 -ManagerScript Source/tools/manage_explorer_integration.ps1 -TestExecutable _install/v3-msvc2022-release/Compare.exe · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230749-906-Explorer.log · 隔离注册表集成回归。
- 230750-551 InstallSamples [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/sample.ps1 -Runtime _install/v3-msvc2022-release -Label install · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230750-551-InstallSamples.log · 同目录、有差异、过滤及错误实比。
- 230751-265 SparseRange [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/sparse_range.ps1 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230751-265-SparseRange.log · 100/300 GB 附近的 4 KiB 差异/相等查询。
- 230752-102 InstallCli100 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230752-102-InstallCli100.log · 独立 PATH 运行。
- 230752-914 InstallGui100 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230752-914-InstallGui100.log · 独立 PATH 运行。
- 230754-294 UiTest100 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -ScaleFactor 1 -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\230754-294-UiTest100.log · 完整已登记 Windows 主窗测试；宿主不足单列。
- 231010-930 WidgetTest100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/widget.ps1 -Scale 1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231010-930-WidgetTest100.log · 响应式控件实窗、验证日志、截图；宿主不足单列。
- 231023-042 InstallCli150 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231023-042-InstallCli150.log · 独立 PATH 运行。
- 231023-773 InstallGui150 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231023-773-InstallGui150.log · 独立 PATH 运行。
- 231025-070 UiTest150 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -ScaleFactor 1.5 -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231025-070-UiTest150.log · 完整已登记 Windows 主窗测试；宿主不足单列。
- 231246-834 WidgetTest150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/widget.ps1 -Scale 1.5 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231246-834-WidgetTest150.log · 响应式控件实窗、验证日志、截图；宿主不足单列。
- 231302-538 InstallCli200 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231302-538-InstallCli200.log · 独立 PATH 运行。
- 231303-306 InstallGui200 [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231303-306-InstallGui200.log · 独立 PATH 运行。
- 231304-675 UiTest200 [skipped-host-limit] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode UiTest -ScaleFactor 2 -TestExecutable _build/v3-msvc2022-release/bin/test_comparewindow_ui.exe · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231304-675-UiTest200.log · 完整已登记 Windows 主窗测试；宿主不足单列。
- 231305-361 WidgetTest200 [skipped-host-limit] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/widget.ps1 -Scale 2 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231305-361-WidgetTest200.log · 响应式控件实窗、验证日志、截图；宿主不足单列。
- 231342-977 FolderOperations [failed] rc=1 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode WidgetTest -ScaleFactor 1.5 -TestExecutable _build/v3-msvc2022-release/bin/test_foldercomparedialog.exe -QtBin _install/v3-msvc2022-release -ExpectedSummary All folder compare dialog tests passed · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231342-977-FolderOperations.log · 用临时目录实测双栏筛选、操作确认、同步预览、展开和刷新，留存窗口图。
- 231724-198 FolderOperations [passed] rc=0 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode WidgetTest -ScaleFactor 1.5 -TestExecutable _build/v3-msvc2022-release/bin/test_foldercomparedialog.exe -QtBin _install/v3-msvc2022-release -ExpectedSummary All folder compare dialog tests passed · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231724-198-FolderOperations.log · 用临时目录实测双栏筛选、操作确认、同步预览、展开和刷新，留存窗口图。
- 231725-972 InstallFolderGui [failed] rc=1 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/gui_sample.ps1 -Runtime _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231725-972-InstallFolderGui.log · 用安装版双目录启动，独立读取实际窗口结果并正常退出。
- 231930-907 InstallFolderGui [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/gui_sample.ps1 -Runtime _install/v3-msvc2022-release · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\231930-907-InstallFolderGui.log · 实测双目录启动的窗口结果及关闭。
- 232125-887 Stage [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Stage -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232125-887-Stage.log · 复制本版安装树、完整源码与发布资料。
- 232132-802 Package [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Package -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232132-802-Package.log · 逐文件长度、SHA-256 和相对路径写入两份清单。
- 232135-181 Audit [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Audit -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232135-181-Audit.log · 审计每个清单及源码生成物和 ZIP。
- 232138-192 Extract [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Extract -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232138-192-Extract.log · 独立还原目录逐文件比对。
- 232143-120 StageCli100 [failed] rc=1 · pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232143-120-StageCli100.log · 实际分发目录 clean-PATH。
- 232543-741 StageCli100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232543-741-StageCli100.log · 实际分发目录 clean-PATH。
- 232544-955 StageGui100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232544-955-StageGui100.log · 实际分发目录 clean-PATH。
- 232546-583 StageCli150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232546-583-StageCli150.log · 实际分发目录 clean-PATH。
- 232547-522 StageGui150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232547-522-StageGui150.log · 实际分发目录 clean-PATH。
- 232549-297 StageCli200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232549-297-StageCli200.log · 实际分发目录 clean-PATH。
- 232550-240 StageGui200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir _staging_V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232550-240-StageGui200.log · 实际分发目录 clean-PATH。
- 232551-942 ExtractCli100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir _extracted_V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232551-942-ExtractCli100.log · 实际分发目录 clean-PATH。
- 232552-966 ExtractGui100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir _extracted_V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232552-966-ExtractGui100.log · 实际分发目录 clean-PATH。
- 232554-599 Publish [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Publish -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232554-599-Publish.log · 复制当前已审计候选到新正式目录，保留旧默认指针。
- 232601-202 FormalAudit [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase FormalAudit -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232601-202-FormalAudit.log · 逐文件核对正式目录、两个清单和零 ZIP。
- 232606-075 FormalIdentity [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/identity.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232606-075-FormalIdentity.log · 五处 EXE、PE 与版本文件。
- 232606-611 FormalDependencies [passed] rc=0 · pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232606-611-FormalDependencies.log · 正式运行树 DLL 与官方 QtCore。
- 232607-224 FormalCli100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232607-224-FormalCli100.log · 正式程序版本与正常启闭。
- 232608-820 FormalGui100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232608-820-FormalGui100.log · 正式程序版本与正常启闭。
- 232610-450 FormalCli150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232610-450-FormalCli150.log · 正式程序版本与正常启闭。
- 232611-534 FormalGui150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232611-534-FormalGui150.log · 正式程序版本与正常启闭。
- 232613-343 FormalCli200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232613-343-FormalCli200.log · 正式程序版本与正常启闭。
- 232614-398 FormalGui200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232614-398-FormalGui200.log · 正式程序版本与正常启闭。
- 232616-032 FormalSamples [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/sample.ps1 -Runtime Final_Releases/V5.00_20261129_224114/Compare -Label formal · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232616-032-FormalSamples.log · 正式程序四组目录对照实比。
- 232616-776 FormalFolderGui [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/gui_sample.ps1 -Runtime Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232616-776-FormalFolderGui.log · 从发布 EXE 用双目录启动，读取自身窗口的实际差异计数。
- 232940-769 SealDocs [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/seal_docs.ps1 -Phase Docs · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232940-769-SealDocs.log · 把定稿文档同步至各个快照，并冻结源树阶段记录。
- 232941-406 SealPackage [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Package -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232941-406-SealPackage.log · 定稿后重新计算运行与源码清单。
- 232943-644 SealAudit [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase Audit -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232943-644-SealAudit.log · 从最终两份清单验证全部相对路径、长度和 SHA-256。
- 232946-195 SealManifests [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/seal_docs.ps1 -Phase Manifests · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232946-195-SealManifests.log · 将审计通过的两份清单同步至正式目录。
- 232946-726 SealFormalAudit [passed] rc=0 · pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase FormalAudit -ReleaseName V5.00_20261129_224114 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232946-726-SealFormalAudit.log · 正式目录与暂存、完整清单和 ZIP 排除逐项复核。
- 232951-413 SealIdentity [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/identity.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232951-413-SealIdentity.log · 再次检查五处发布程序、PE 版本、版本文件和正式目录的八项组成。
- 232951-950 SealDependencies [passed] rc=0 · pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232951-950-SealDependencies.log · 核对最终字节数、运行依赖与随包 QtCore。
- 232952-599 SealTrees [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/trees_check.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232952-599-SealTrees.log · 工作区源码、安装、独立还原、正式材料与最终清单匹配。
- 232956-721 SealCli100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232956-721-SealCli100.log · 从封存后的正式目录独立启闭。
- 232957-921 SealGui100 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232957-921-SealGui100.log · 从封存后的正式目录独立启闭。
- 232959-441 SealCli150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 1.5 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\232959-441-SealCli150.log · 从封存后的正式目录独立启闭。
- 233000-438 SealGui150 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 1.5 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233000-438-SealGui150.log · 从封存后的正式目录独立启闭。
- 233002-032 SealCli200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Cli -ScaleFactor 2 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233002-032-SealCli200.log · 从封存后的正式目录独立启闭。
- 233003-007 SealGui200 [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/runtime_dpi.ps1 -Mode Gui -ScaleFactor 2 -RuntimeDir Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233003-007-SealGui200.log · 从封存后的正式目录独立启闭。
- 233004-559 SealSamples [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/sample.ps1 -Runtime Final_Releases/V5.00_20261129_224114/Compare -Label sealed · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233004-559-SealSamples.log · 封存后再次核对四种实际目录输入。
- 233005-314 SealFolderGui [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/gui_sample.ps1 -Runtime Final_Releases/V5.00_20261129_224114/Compare · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233005-314-SealFolderGui.log · 封存后再次从实际文件夹窗口读取结果，正常关闭。
- 233213-404 ReleaseNotes [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/release_notes_check.ps1 · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233213-404-ReleaseNotes.log · 验证正式 README 与验收清单中的链接、文件数、PE 和 CTest 结论及旧指针。
- 233221-437 Latest [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/finish_release.ps1 -Phase Pointer · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233221-437-Latest.log · 原子切换正式指针，立即复读并核对两版程序的指纹。
- 233246-366 Cleanup [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/finish_release.ps1 -Phase Cleanup · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233246-366-Cleanup.log · 确认四个绝对路径、归档日志哈希及发布指针后，清除本轮可重建目录。
- 233334-231 Delivery [passed] rc=0 · pwsh -NoProfile -File D:/software/BinaryFileComparer_Evidence/V5.00_20261129_224114/finish_release.ps1 -Phase Verify · D:\software\BinaryFileComparer_Evidence\V5.00_20261129_224114\233334-231-Delivery.log · 复读当前指针、发布文件和历史 V4.02 指纹；检查根目录和证据保留。
