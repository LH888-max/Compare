# 源码命名收口记录

日期：2026-10-18  
规则依据：根目录 `AGENTS.md` 的自定义名称一至三个核心语义词要求。  
范围：项目自定义的 C++ 类、结构体、枚举、函数、成员字段、测试名称、源码测试文件名和活动构建引用。  
保留：Qt/Win32/标准库/第三方名称、持久化键、CLI 参数、外部协议、Qt 对象名、历史正式证据文件名。

本轮先执行 A4/CompareWindow/Text/任务框架相关批次；全源码其余模块继续按同一映射规则分批收口。每批改名后重新执行 Build、受影响专项和完整 CTest。

## 批次 N1：CompareWindow、Text、Shell、任务框架和相关测试

| 旧名 | 新名 | 说明 |
| --- | --- | --- |
| `openNewWorkflowSession` | `openSession` | 打开工作流会话 |
| `refreshBinaryViewsForPaths` | `refreshBinary` | 刷新 Binary 视图 |
| `updateSessionDirtyState` | `setSessionDirty` | 更新会话 dirty |
| `configureSessionStatusBar` | `setStatusBar` | 配置公共状态栏 |
| `updateManualAlignmentActions` | `syncAlign` | 同步手工对齐动作 |
| `updateTextBookmarkActions` | `syncBookmarks` | 同步文本书签动作 |
| `configureCompareShellAction` | `setShellAction` | 设置公共 Shell 动作 |
| `insertManualAlignmentGaps` | `addAlignGaps` | 插入对齐间隙 |
| `updateCopyButtonPosition` | `placeCopy` | 放置复制按钮 |
| `rebuildManualAlignmentPreview` | `buildAlignPreview` | 重建对齐预览 |
| `updateInlineModifiedState` | `setInlineDirty` | 设置内联编辑 dirty |
| `configureEmbeddedSessionShell` | `embedShell` | 嵌入公共 Shell |
| `updateHexDifferenceRanges` | `updateHexDiffs` | 更新 Hex 差异范围 |
| `clearManualAlignmentsForNewComparison` | `clearAlign` | 清空新比较的手工对齐 |
| `scrollToLogicalOffset` | `scrollOffset` | 按逻辑偏移滚动 |
| `updateViewActionModel` | `setViewActions` | 更新公共视图动作 |
| `updateCurrentLineDetails` | `setLineDetails` | 设置当前行详情 |
| `updateTextBookmarkMarkers` | `markBookmarks` | 更新书签标记 |
| `updateLineNumberAreaWidth` | `setLineWidth` | 设置行号区宽度 |
| `updateTopAreaHeight` | `setTopHeight` | 设置顶部区域高度 |
| `rememberSavedSessionPath` | `rememberSession` | 记录会话路径 |
| `updateManualAlignmentMarkers` | `markAlign` | 更新对齐标记 |
| `requestCancelAllWorkspaceTasks` | `cancelTasks` | 取消工作区任务 |
| `continueCloseAfterCancellation` | `finishClose` | 取消后继续关闭 |
| `setTaskSessionId` | `setSession` | 设置 Text 任务会话身份 |
| `updateBinaryPaneInfo` | `setBinaryInfo` | 设置 Binary 面板信息 |
| `setBinaryMenuActionsVisible` | `showBinaryMenu` | 显示/隐藏 Binary 菜单 |
| `textInputOriginName` | `originName` | 输入来源显示名 |
| `applyLightNativeCaption` | `applyCaption` | 应用浅色标题栏 |
| `invalidateBinaryResultForEdit` | `invalidateEdit` | 编辑后失效 Binary 结果 |
| `applyDirectDifferenceMapping` | `mapDiff` | 建立直接差异映射 |
| `lineNumberAreaWidth` | `lineWidth` | 计算行号区宽度 |
| `forgetSavedSessionPath` | `forgetSession` | 删除已保存路径 |
| `setEmptyStateText` | `setEmptyText` | 设置空态文本 |
| `resetBinaryViewForSession` | `resetBinary` | 重置 Binary 会话视图 |
| `verifySessionHeaderContract` | `checkHeader` | 检查 Shell 头部契约 |
| `configureCompareShellActionObject` | `setActionObject` | 设置动作对象属性 |
| `startBinaryDynamicRecompare` | `startRecompare` | 启动 Binary 动态重比 |
| `openDroppedUrlsForTarget` | `handleDrop` | 处理目标拖放 |
| `installSessionDirtyTracking` | `trackDirty` | 安装 dirty 跟踪 |
| `hasRunningWorkspaceTask` | `hasRunningTask` | 检查运行中任务 |
| `sessionHasRunningTask` | `taskRunning` | 检查会话任务状态 |
| `sessionHasUnsavedTextEdits` | `textDirty` | 检查文本未保存编辑 |
| `setBinaryToolbarVisible` | `showBinaryBar` | 显示/隐藏 Binary 工具栏 |
| `CompareShellActionSlot` | `ShellAction` | 公共动作槽位 |
| `CompareShellStatusBar` | `ShellStatus` | 公共状态栏 |
| `CompareShellActionId` | `ShellActionId` | 公共动作 ID |
| `TextCompareTitleBar` | `TextTitle` | Text 标题栏 |
| `SegmentedFileResultSink` | `FileSink` | 分片文件结果 sink |
| `InMemoryResultSink` | `MemorySink` | 内存结果 sink |
| `TaskResultViewModel` | `TaskView` | 任务结果视图模型 |
| `EmptyStateTableView` | `EmptyTable` | 空态表格视图 |
| `TextLineNumberArea` | `LineArea` | Text 行号区 |
| `CompareWindowUiTests` | `WindowTests` | CompareWindow UI 测试类 |
| `HtmlTableParserTests` | `HtmlTests` | HTML 表格测试类 |

测试名称同步收口：

| 旧名 | 新名 |
| --- | --- |
| `workflowPagesStayInsideMainWorkspace` | `pagesFit` |
| `textInputOriginsPersistAndLegacyDefaults` | `originDefaults` |
| `filesDroppedOnTextContentUseRealEvents` | `textDropEvents` |
| `textConcurrentSessionsKeepResultsIsolated` | `sessionIsolation` |
| `textSessionCloseCancelsAndDestroysPage` | `closeCancelsText` |
| `textRecompareActionTracksRunningState` | `recompareState` |
| `textCancelButtonCancelsRunningTask` | `cancelTask` |
| `textQueuedRecompareStartsOnce` | `queuedRecompare` |
| `textClosingSessionDiscardsQueuedRecompare` | `closeQueued` |
| `textRunningDropIsRejectedWithChineseBoundary` | `runningDrop` |
| `textWindowCloseCancelsInactiveSession` | `closeInactive` |
| `textSessionSwitchRequestsCancellation` | `switchCancel` |
| `textTaskRequestKeepsTypedOptionsAndIdentity` | `requestIdentity` |
| `textTaskPublishesTypedResultWithGeneration` | `resultGeneration` |
| `textTaskPreservesGoldenDifferenceFieldsAndProgress` | `resultFields` |
| `textTaskReportsFailedSummaryForInvalidInput` | `invalidInput` |
| `textTaskUsesSharedCancellationToken` | `sharedCancel` |
| `dragDropReplacementRequiresChineseConfirmation` | `dropConfirm` |
| `dragDropRejectsMixedAndExcessiveInputs` | `dropRejects` |
| `dragDropFeedbackUsesChineseStatus` | `dropStatus` |
| `filesDroppedOnRightBinaryPathPaneStayOnRight` | `binaryRightDrop` |
| `filesDroppedOnRightTablePathRegionStayOnRight` | `tableRightDrop` |
| `filesDroppedOnBinaryPathFieldUseRealEvents` | `binaryDropEvents` |
| `filesDroppedOnFolderContentUseRealEvents` | `folderDropEvents` |
| `filesDroppedOnHexContentUseRealEvents` | `hexDropEvents` |
| `filesDroppedOnStructuredWorkflowUseRealEvents` | `structuredDropEvents` |
| `allWorkflowSessionsSearchRenameDeleteAndLock` | `sessionCrudLock` |
| `dirtyWorkspaceReplacementRequiresConfirmation` | `dirtyReplace` |
| `sessionCountLimitUsesChineseWarning` | `sessionLimit` |
| `coreTaskActionsBelongToSessionShell` | `shellActions` |
| `completeWorkspaceRoundTripsAndRejectsPartialRestore` | `workspaceRoundTrip` |
| `multiTabSessionsSwitchCloseReorderAndRestore` | `tabRestore` |
| `emptyStartupOpensRecentOrNewComparePage` | `startupPage` |
| `queuedRecompareStaysWithOriginalSession` | `queuedSession` |
| `viewRecompareActionFollowsActiveWorkflow` | `recompareWorkflow` |
| `binarySelectingFilesLoadsAndAutoCompares` | `binaryAutoCompare` |
| `binarySessionTransitionsAndWindowCloseAreGuarded` | `binaryClose` |
| `binaryEditsDynamicallyRecompareWithoutSaving` | `binaryEdit` |
| `binaryDynamicRecompareLimitUsesChineseBoundary` | `binaryLimit` |
| `binaryProgressFeedbackUpdatesVisibleStatus` | `binaryProgress` |
| `binaryTabsIsolateSharedViewState` | `binaryTabs` |
| `binaryReportIsReadableFilterableAndNavigable` | `binaryReport` |

## 文件名批次 N1

| 旧路径 | 新路径 | 需要同步的引用 |
| --- | --- | --- |
| `xlsx_table_adapter_tests/test_xlsx_table_adapter.cpp` | `xlsx_adapter_tests/test_xlsx_adapter.cpp` | `Source/CMakeLists.txt` 测试目录、目标和源码引用 |

## 不改名的名称

- Qt、Win32、标准库和第三方 API，例如 `SetConsoleCtrlHandler`、`MultiByteToWideChar`、`QFileInfo`、`QToolButton`。
- 持久化键、CLI 参数、外部协议字段和 Qt 对象名，例如 `textLeftPath`、`textMaxDifferences`、`--cli-version`、`textWorkflowPage` 字符串兼容值。
- 历史正式版本目录、历史发布证据文件名和只用于复现历史版本的工具文件名；它们属于证据路径，不属于当前源码 API。

## N1 实际验证（2026-10-18，命名改名后）

- Configure：`pwsh -NoProfile -File .\\tools\\build_v3_release.ps1 -Phase Configure` 首次因 XLSX 测试文件 stem 残留退出码 1；修正 `Source/CMakeLists.txt` 后清理可重建目录并重跑，退出码 0，输出 `RESULT=CONFIGURE_READY`。
- Build：`pwsh -NoProfile -File .\\tools\\build_v3_release.ps1 -Phase Build` 退出码 0，输出 `RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`；改名后的 `test_xlsx_adapter.exe`、`test_comparewindow_ui.exe`、`test_textcomparedialog.exe` 和 `test_taskframework.exe` 均完成编译链接。
- 受影响专项按串行顺序执行并全部退出码 0：
  - `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_taskframework$' --output-on-failure`：1/1，通过，0.42 秒。
  - `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_textcomparedialog$' --output-on-failure`：1/1，通过，1.17 秒。
  - `ctest --test-dir ..\\_build\\v3-msvc2022-release -R '^test_comparewindow_ui$' --output-on-failure`：1/1，通过，112.68 秒。
- 当前状态：N1 的 Configure、Build 和三个受影响专项已通过；完整 CTest、QML lint、Install、安装树审计和 clean-PATH 门禁仍待执行。A4 仍为 `executing`，未更新版本号、正式目录或 `LATEST.txt`。
- 完整 CTest：`ctest --test-dir ..\\_build\\v3-msvc2022-release --output-on-failure` 退出码 0，`47/47` 通过，总耗时 135.83 秒；包含改名后的 `test_xlsx_adapter` 及三档响应式测试。
- 当前状态：N1 的 Configure、Build、受影响专项和完整 CTest 均通过；QML lint、Install、安装树审计和 clean-PATH 门禁仍待执行。
- QML lint：`pwsh -NoProfile -File .\\tools\\build_v3_release.ps1 -Phase QmlLint` 退出码 0，输出 `RESULT=QMLLINT_READY`。
- 当前状态：N1 的 QML lint 已通过；Install 和安装树审计仍待执行。
- Install：`pwsh -NoProfile -File .\\tools\\build_v3_release.ps1 -Phase Install` 退出码 0，输出 `RESULT=INSTALL_READY`；安装树为 `..\\_install\\v3-msvc2022-release`。
- 当前状态：N1 的 Install 已通过；安装树审计和 clean-PATH 门禁仍待执行。
- 安装树审计：`pwsh -NoProfile -File .\\tools\\audit_v3_install.ps1 -RuntimeDir ..\\_install\\v3-msvc2022-release` 退出码 0，输出 `RESULT=INSTALL_AUDIT_READY`；审计 2263 个文件、185314104 字节，app-local 依赖 16 个，Qt6Core SHA-256 为 `0CC62E841959FB8F6D366EA116C6F6BBC273E30F0EF90D8AA2E4ADEB81FD63F8`。
- 当前状态：N1 的 Configure、Build、专项、完整 CTest、QML lint、Install 和安装树审计已通过；clean-PATH 和剩余命名收口仍待执行。
- clean-PATH：先用 PowerShell 7 `[ScriptBlock]::Create()` 解析 `C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018.ps1`，输出 `SCRIPT_PARSE_READY`；随后串行执行脚本，退出码 0，输出 `RESULT=CLEAN_PATH_READY_WITH_HOST_SKIPS`。CLI/GUI 100%/150%/200% 通过；UiTest 与 WidgetTest 100% 通过；UiTest/WidgetTest 150%/200% 明确输出 `*_SKIPPED_HOST_LIMIT`，跳过项为 `ui_1_5,ui_2,widget_1_5,widget_2`。原始日志目录：`C:\Users\30643\AppData\Local\Temp\binarycomparer_a4_cleanpath_guarded_20261018_logs`。
- N1 当前状态：Configure、Build、三个受影响专项、完整 CTest 47/47、QML lint、Install、安装树审计和 clean-PATH 可达档均已通过；150%/200% 实窗门禁受宿主限制，剩余命名批次仍待处理。

## 批次 N2：全源码自定义长名第二批（映射先行）

本批只改项目自定义符号；Qt/Win32/标准库/第三方 API、持久化键和外部字段保持不变。

| 旧名 | 新名 |
| --- | --- |
| `adaptersValidateAndRun` | `runAdapters` |
| `autoSavedSessionEntries` | `savedEntries` |
| `binaryCompareUsesUnsavedEdits_` | `binaryUsesEdits_` |
| `binaryDropDecisionRejectsUnsafeInputInChinese` | `dropUnsafe` |
| `binaryDropDecisionUsesTypedSide` | `dropTargetSide` |
| `binaryDropSideForTarget` | `dropTargetSide` |
| `binaryLongShortComparisonUsesOverlapProgressAndKeepsTailDifference` | `longShortDiff` |
| `binaryShellCommandsMatchBeyondCompareHabits` | `shellHabits` |
| `binaryTelemetryIsBounded` | `binaryTelemetry` |
| `blockNumberForExactText` | `exactBlock` |
| `boundedHexLineDetail` | `hexDetail` |
| `breakpointsAndKeyboardAccessCoverEveryWorkflow` | `keyboardAccess` |
| `browseSortTemporaryDirectory` | `browseTempDir` |
| `clearAllManualAlignments` | `clearAlignAll` |
| `closeAfterCancelRequested_` | `closePending_` |
| `closingSessionDiscardsQueuedRecompare` | `closeQueued` |
| `compareShellActionPageSpecific` | `shellPageAction` |
| `compareShellActionSlots` | `shellSlots` |
| `compareThreadUsesSharedCancellationToken` | `sharedCancel` |
| `contentHasAtLeast75Percent` | `contentRatio` |
| `controllerAcceptsConfiguredSinkAndBudget` | `controllerConfig` |
| `controllerPublishesProgressAndCompletion` | `publishProgress` |
| `controllerRunsBinaryAdapter` | `runBinary` |
| `controllerRunsTextAndFolderAdapters` | `runTextFolder` |
| `convertsSingleTableForExistingComparer` | `singleTable` |
| `copyButtonObjectName_` | `copyName_` |
| `copyDifferenceLeftToRight` | `copyLeftSide` |
| `copyDifferenceRightToLeft` | `copyRightSide` |
| `copyLeftToRightButton_` | `copyLeftButton_` |
| `copyRightToLeftButton_` | `copyRightButton_` |
| `copySectionToLeftAction` | `copyLeftAction` |
| `copySectionToRightAction` | `copyRightAction` |
| `copySelectedToLeft` | `copyLeftSide` |
| `copySelectedToRight` | `copyRightSide` |
| `copyTextDifferenceLeftToRightButton` | `copyTextLeftButton` |
| `createSessionTitleBar` | `createTitle` |
| `decodeId3Text` | `decodeText` |
| `defaultsExposeCurrentBoundaries` | `defaults` |
| `differenceOnlyViewCollapsesEqualRegions` | `diffOnly` |
| `differenceRegionBlockHeight` | `regionHeight` |
| `displayLineForLogicalLine` | `toDisplayLine` |
| `effectiveNextInFocusChain` | `nextFocus` |
| `enabledStatePersistsAndResets` | `stateReset` |
| `ExtractModeFixedFrameNoSync` | `FixedNoSync` |
| `ExtractModeFixedFrameWithSync` | `FixedSync` |
| `filesDroppedIntoMainWindowLoadAndAutoCompare` | `dropLoad` |
| `firstFoldedPlaceholderPoint` | `firstFoldPoint` |
| `firstVisibleLogicalOffset` | `firstOffset` |
| `firstVisibleLogicalOffsetChanged` | `firstOffsetChanged` |
| `foldedLineCountForBlock` | `foldedCount` |
| `folderCancelButtonMenuAction` | `folderCancelAction` |
| `folderCopyToLeftButton` | `copyLeftButton` |
| `folderCopyToRightButton` | `copyRightButton` |
| `folderMoveToLeftButton` | `moveLeftButton` |
| `folderMoveToRightButton` | `moveRightButton` |
| `folderRightPathSideBadge` | `folderRightBadge` |
| `folderStartButtonMenuAction` | `folderStartAction` |
| `getExistingPathIdentity` | `existingPathId` |
| `getOpenFileIdentity` | `openFileId` |
| `goToTextBookmark` | `goToBookmark` |
| `goToTextLineButton` | `goToLineButton` |
| `hasExplorerShellOption` | `hasExplorerOption` |
| `hasInlineUnsavedChanges` | `hasInlineChanges` |
| `helpExplainsEveryFeatureAndShowsProductInformation` | `helpContent` |
| `hexCanInsertIntoEmptyFile` | `hexInsert` |
| `hexEditingIsSparseUndoableAndAtomic` | `hexEdit` |
| `hexMultiByteReplacementIsOneUndoStep` | `hexReplace` |
| `hexStructuralEditingIsUndoableAndAtomic` | `hexStructure` |
| `hexViewUsesCompactOffsetsAndVirtualScrolling` | `hexViewport` |
| `homeAutoSavedSession_0` | `homeSession0` |
| `homeAutoSavedSessionsEmpty` | `homeSessionsEmpty` |
| `homeAutoSavedSessionsList` | `homeSessions` |
| `homeSessionListsChanged` | `homeListsChanged` |
| `imageCurrentTransformedDifferenceRegion` | `currentDiffRegion` |
| `imageLastDifferenceSavePath` | `lastDiffPath` |
| `imageLeftPathSideBadge` | `imageLeftBadge` |
| `imagePreviewCommandBarOverflow` | `imageOverflow` |
| `imageRightPathSideBadge` | `imageRightBadge` |
| `inMemorySinkIsFinalized` | `memorySink` |
| `isCommandLineRequest` | `isCliRequest` |
| `isSupportedWorkspaceWorkflow` | `supportsWorkspace` |
| `kAlignmentFailureSuppressionThreshold` | `kAlignFailLimit` |
| `kAlignmentShortAttemptSuppressionThreshold` | `kAlignShortLimit` |
| `kBinaryDynamicRecompareDelayMs` | `kBinaryRecompareMs` |
| `kBinaryDynamicRecompareLimit` | `kBinaryRecompareLimit` |
| `kBinaryProgressUiIntervalMs` | `kBinaryProgressMs` |
| `kDefaultAlignmentAnchorBytes` | `kAlignAnchorBytes` |
| `kDefaultOutputBufferSize` | `kOutputBuffer` |
| `kEqualPrefixScanBlockSize` | `kEqualScanBlock` |
| `kMaximumAutomaticRecompareCharacters` | `kAutoRecompareMax` |
| `kMaximumStateArrayItems` | `kStateItemsMax` |
| `kMaximumStateStringLength` | `kStateStringMax` |
| `kMaximumWorkflowSessionBytes` | `kWorkflowBytes` |
| `kSelectedLeftPathKey` | `kLeftPathKey` |
| `kZip64EndSignature` | `kZip64EndSig` |
| `kZip64LocatorSignature` | `kZip64LocatorSig` |
| `largeFilesAndLimitsHtml` | `limitsHtml` |
| `LargeFilesAndLimitsPage` | `LimitsPage` |
| `lastProgressUiUpdateMs_` | `lastProgressMs_` |
| `leftPreviewHeightWithRuler` | `leftPreviewHeight` |
| `lineForVerticalValue` | `lineAtY` |
| `loadWorkspaceFromDialog` | `loadWorkspace` |
| `logicalLineForDisplayLine` | `toLogicalLine` |
| `logicalOffsetForViewportTop` | `topLogicalOffset` |
| `mapOffsetAToB` | `mapAtoB` |
| `mapOffsetBToA` | `mapBtoA` |
| `maybeWriteEmbeddedWorkflowEvidence` | `writeWorkflowEvidence` |
| `maybeWriteSessionEvidence` | `writeSessionEvidence` |
| `mediaLeftPathSideBadge` | `mediaLeftBadge` |
| `mediaRightPathSideBadge` | `mediaRightBadge` |
| `memoryBudgetIsBounded` | `memoryBound` |
| `modernNavigationLoadsLightTheme` | `lightTheme` |
| `moveSelectedToLeft` | `moveLeftSide` |
| `moveSelectedToRight` | `moveRightSide` |
| `mp3WithEmptyId3v1` | `mp3EmptyTag` |
| `mp4DataValue` | `mp4Value` |
| `mp4ExtendedAtom` | `extAtom` |
| `mp4TagName` | `readTagName` |
| `normalizePathForCompare` | `normalizePath` |
| `openDefaultStartupPage` | `openStartup` |
| `openEditorForCurrentSection` | `openSectionEditor` |
| `outputAlreadyPointsToInput` | `outputSelf` |
| `overviewViewportCanBeDragged` | `overviewDrag` |
| `paintLineNumberArea` | `paintLineArea` |
| `parseAdditionalKeyColumns` | `parseKeyColumns` |
| `parseId3v2` | `parseId3v2` |
| `parseUInt64` | `parseU64` |
| `pauseOrResumeOperations` | `togglePause` |
| `pauseResumeRoundTripInWorkerThread` | `pauseResume` |
| `pendingManualAlignmentFromLeft_` | `pendingAlignLeft_` |
| `processCpu100ns` | `cpuTime` |
| `publicShellActionSlotsAreStable` | `shellSlots` |
| `readDwmColorAttribute` | `readDwmColor` |
| `readSettingsUInt64` | `readSetting64` |
| `readWorkspaceUInt64` | `readWorkspace64` |
| `rejectsUnsupportedTableShapes` | `rejectShapes` |
| `replaceAllInFileMasked` | `replaceMasked` |
| `replaceAllSearchResults` | `replaceSearch` |
| `respondToNextMessageBox` | `nextMessageBox` |
| `restoreBookmarksOnNextCompare_` | `restoreBookmarks_` |
| `resultViewModelReadsVisibleRange` | `viewRange` |
| `rf64DataSizeFound` | `rf64SizeFound` |
| `rf64WithInfo` | `rf64Info` |
| `rightPreviewHeightWithRuler` | `rightPreviewHeight` |
| `runBenchmarkIfRequested` | `runBench` |
| `saveDifferenceImageToPath` | `saveDiffImage` |
| `schedulerRunsQueuedWork` | `queuedWork` |
| `segmentedSinkCanBeReplayed` | `sinkReplay` |
| `segmentedSinkDetectsCorruption` | `sinkCorrupt` |
| `segmentedSinkReadsRangeFromSparseCheckpoint` | `sinkRange` |
| `selectedSourceLineRange` | `selectedRange` |
| `sendLocalFileDrop` | `sendDrop` |
| `setApplicationDisplayName` | `setAppName` |
| `setBytesPerLine` | `setLineBytes` |
| `setCopyAccessibleName` | `setCopyName` |
| `setCopyActivatedHandler` | `setCopyHandler` |
| `setCurrentMarkerVisible` | `showMarker` |
| `setCurrentSessionLocked` | `lockSession` |
| `setDwmWindowColor` | `setDwmColor` |
| `setFirstVisibleLogicalOffset` | `setFirstOffset` |
| `setFoldActivatedHandler` | `setFoldHandler` |
| `setGenerateByteOrderMark` | `setBom` |
| `setHomeSessionLocked` | `lockHome` |
| `setLineNumbersVisible` | `setLineNumbers` |
| `setManualAlignmentLines` | `setAlignLines` |
| `setManualAlignmentTargetHandler` | `setAlignHandler` |
| `setPreviewControlsEnabled` | `setPreview` |
| `setSavedSessionLocked` | `lockSaved` |
| `setSelectionBehaviorOnRemove` | `setRemoveSelection` |
| `settingsExposeOnlyRealPersistedCapabilities` | `settingsScope` |
| `shortcutsAndCliHtml` | `shortcutsHtml` |
| `showInputDropStatus` | `setDropStatus` |
| `sourceLineForBlock` | `sourceLineAt` |
| `startupArgumentsRestoreRealSessionsAndPaths` | `startupRestore` |
| `staticExecuteReportsCancelAndFailure` | `staticCancelFail` |
| `staticExecuteRunsBinaryAdapterInWorkerThread` | `staticBinaryWorker` |
| `tableLeftPathSideBadge` | `tableLeftBadge` |
| `tableRightPathSideBadge` | `tableRightBadge` |
| `tableStopAtMaxDifferences` | `tableStopAtMax` |
| `testExtractsSingleFramePayload` | `singlePayload` |
| `testFindsSyncAcrossBufferBoundary` | `syncBoundary` |
| `testFixedFrameWithoutSyncExtractsEveryFrame` | `fixedNoSync` |
| `testFixedFrameWithSyncSkipsMismatchedFrame` | `fixedSyncMismatch` |
| `testIgnoresIncompleteTrailingFrame` | `trailingFrame` |
| `testMergesFramesAndSkipsSyncInsidePayload` | `mergePayload` |
| `testRejectsSameFileThroughRelativeAlias` | `rejectAlias` |
| `testSearchSyncUsesSyncOffsetAndStartOffset` | `searchSync` |
| `textCancelButtonMenuAction` | `textCancelAction` |
| `textClearManualAlignmentsAction` | `textClearAlign` |
| `textComparePageForDropTarget` | `textDropPage` |
| `textCopySectionLeftToRight` | `textCopyLeft` |
| `textCopySectionRightToLeft` | `textCopyRight` |
| `textCopySectionToLeftAction` | `textCopyLeftAction` |
| `textCopySectionToRightAction` | `textCopyRightAction` |
| `textDropBusyMessage` | `dropBusyText` |
| `textFilterAllMenuAction` | `textFilterAllAction` |
| `textFilterContextMenuAction` | `textFilterContextAction` |
| `textFilterDifferencesMenuAction` | `textFilterDiffAction` |
| `textFilterSameMenuAction` | `textFilterSameAction` |
| `textGoToBookmark3Action` | `textBookmark3GoAction` |
| `textInlineEditsMarkSessionDirtyAndSave` | `inlineSave` |
| `textLeftPathSavePlaceholder` | `textLeftPlaceholder` |
| `textLeftPathSideBadge` | `textLeftBadge` |
| `textManualAlignmentPending` | `manualAlignPending` |
| `textNextDifferenceMenuAction` | `textNextAction` |
| `textPreviousDifferenceMenuAction` | `textPrevAction` |
| `textRedoManualAlignmentAction` | `textRedoAlign` |
| `textRightPathSavePlaceholder` | `textRightPlaceholder` |
| `textRightPathSideBadge` | `textRightBadge` |
| `textStartButtonMenuAction` | `textStartAction` |
| `textStopAtMaxDifferences` | `textStopAtMax` |
| `textToggleBookmark2Action` | `textBookmark2Action` |
| `textToggleBookmark3Action` | `textBookmark3Action` |
| `textToggleBookmark4Action` | `textBookmark4Action` |
| `textUndoManualAlignmentAction` | `textUndoAlign` |
| `timestampControlsDisabledWhileRunning` | `timestampDisabled` |
| `utf16LittleEndian` | `utf16Le` |
| `utf8ToWide` | `toWide` |
| `validateWorkspaceEntryForWindow` | `validateWorkspaceEntry` |
| `verifyVisibleChildrenFit` | `fitChildren` |
| `verifyVisibleDirectChildrenAreManaged` | `childOwnership` |
| `verticalValueForLine` | `yAtLine` |
| `viewportWidthWithLineNumbers` | `viewportWidth` |
| `visibleCopyArrowCount` | `copyArrowCount` |
| `workspaceMessageBarDoesNotReserveEmptyRow` | `messageBar` |
| `yForLogicalOffset` | `yAtOffset` |
| `zip64ArchiveWithCount` | `zip64Count` |

保留审查项：`appendLittleEndian16/32/64`、`appendBigEndian32/64`、`readLittleEndian16/32/64`、`readBigEndian24/32/64`、`parseId3v1/parseId3v2` 等是带方向和宽度的紧凑格式辅助名；`SetConsoleCtrlHandler`、`MultiByteToWideChar`、Qt 方法/枚举和 Win32 常量属于外部 API。

## N2 实际静态复审（2026-10-18）

- 原位共享读写替换：`bfc_rename_batch_inplace.ps1` 通过 PowerShell 7 `[ScriptBlock]::Create()` 语法检查后执行，退出码 0，输出 `RENAME_READY; identifiers=227; files=0`。
- 静态检查：`git diff --check` 退出码 0；声明/定义候选由 N1 的 160 个降为 22 个；标识符候选总数由 801 个降为 640 个。剩余候选集中在 Qt/Win32/标准库 API、紧凑端序/宽度辅助名、系统样式枚举、持久化兼容字段和字符串对象名。
- 当时状态：N2 源码改名已完成静态复审；文件名批次随后按下文映射执行并完成回归。

### N2 误分类修正

Build 前检查发现以下三个名称属于 Qt API，已恢复原名并从自定义命名整改范围排除：`QApplication::setApplicationDisplayName`、`QTabBar::setSelectionBehaviorOnRemove`、`QTextStream::setGenerateByteOrderMark`。N2 的其余自定义映射保持不变。

## N2 文件名收口（2026-10-18）

本批只处理当前维护入口中的活动 PowerShell 脚本文件名；旧路径先记录，再同步活动引用。历史复现脚本、历史发布文档、失败日志中的旧路径保留为证据，不做批量改写。

| 旧路径 | 新路径 | 说明 |
| --- | --- | --- |
| `Source/tools/package_v3_release.ps1` | `Source/tools/package_release.ps1` | 当前发布封包入口，保留 `-Phase` 参数兼容 |
| `Source/tools/audit_v3_install.ps1` | `Source/tools/audit_install.ps1` | 当前安装树审计入口，保留参数兼容 |
| `Source/tools/verify_v3_runtime.ps1` | `Source/tools/verify_runtime.ps1` | 当前运行时验证入口，保留参数兼容 |
| `Source/tools/build_v3_release.ps1` | `Source/tools/build_release.ps1` | 当前构建入口，保留 `-Phase` 参数兼容 |
| `Source/tools/verify_v3_toolchain.ps1` | `Source/tools/verify_toolchain.ps1` | 当前工具链检查入口，保留参数兼容 |
| `Source/tools/test_large_file_validation.ps1` | `Source/tools/test_large_file.ps1` | CTest 大文件验证入口，保留参数兼容 |
| `Source/tools/run_customer_large_file_validation.ps1` | `Source/tools/run_large_file.ps1` | 发布包客户大文件验证入口，保留参数兼容 |

保留文件名：`capture_v383_folder.ps1`、`isolate_v399_invalid_build.ps1`、`clean_v399_rebuild_artifacts.ps1`、`clean_v389_build.ps1`、`promote_release_metadata_20261015.ps1`、`clean_release_workdirs_20261015.ps1`。这些文件是历史复现或历史元数据清理工具，不属于当前活动入口。
## N2 文件名收口回归（2026-10-18）

- 7 个活动入口均通过 PowerShell 7 语法检查；旧路径在活动源码、CMake、当前 A4 维护记录和构建入口中的引用已清零，历史失败日志和历史发布文档按证据要求保留旧路径。
- clean Configure：`pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Configure`（工作目录 `Source`，清理 `_build`/`_install` 后）退出码 0，输出 `RESULT=CONFIGURE_READY`。
- Build：`pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Build` 退出码 0，输出 `RESULT=BUILD_READY`。
- Test：`pwsh -NoProfile -File .\tools\build_release.ps1 -Phase Test` 退出码 0，完整 CTest `47/47` 通过。
- QML lint、Install、安装树审计分别退出码 0；重命名后的 `verify_runtime.ps1` CLI/GUI 100% 分别输出 `RESULT=CLI_READY`、`RESULT=GUI_READY`。
## N2 QML 桥接补漏（2026-10-18）

- 静态旧名扫描进一步发现两个实际 QML API 残留：`workspace.autoSavedSessionEntries` → `workspace.savedEntries`、`setHomeSessionLocked` → `lockHome`；已同步 QML 函数定义、调用点和 C++ 暴露的现有 API。
- 修复后 QML lint、Build、CTest `47/47`、Install、安装树审计及安装树 CLI/GUI 均通过；剩余旧名只位于 Qt/Win32/标准库 API、持久化/界面兼容字符串和历史记录。- QML 补漏后的最终安装树审计为 2263 个文件、185333896 字节，app-local 依赖 16 个，Qt6Core 哈希保持 `0CC62E841959FB8F6D366EA116C6F6BBC273E30F0EF90D8AA2E4ADEB81FD63F8`。

## A4 当前文档文件名收口（2026-10-18）

| 旧路径 | 新路径 | 说明 |
| --- | --- | --- |
| `Source/docs/iterations/A4_TEXT_PAGE_PLAN_20261015.md` | `Source/docs/iterations/A4_TEXT_PLAN.md` | A4 主记录，保留目标、边界、验收矩阵和历史证据 |
| `Source/docs/iterations/A4_UI_HOST_GEOMETRY_20261018.md` | `Source/docs/iterations/A4_UI_GEOMETRY.md` | A4 实窗宿主几何证据，日期保留在文件内容中 |
| （新增） | `Source/docs/iterations/A4_RUNBOOK.md` | A4 当前执行操作卡，按阶段执行并记录退出码 |

活动文档、`ITERATION_PLAN.md` 和 `Source/README.md` 已同步新路径；历史失败日志中的旧路径只作为改名证据保留。
