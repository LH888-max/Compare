#include "comparewindow_internal.h"

using namespace comparewindow_detail;

bincompare::CompareWorkspace CompareWindow::currentWorkspace()
{
    captureSessionState(activeSessionIndex());
    bincompare::CompareWorkspace workspace;
    QRect windowGeometry = isMaximized() ? normalGeometry() : geometry();
    if (!windowGeometry.isValid()) {
        windowGeometry = geometry();
    }
    workspace.windowX = windowGeometry.x();
    workspace.windowY = windowGeometry.y();
    workspace.windowWidth = windowGeometry.width();
    workspace.windowHeight = windowGeometry.height();
    workspace.maximized = isMaximized();
    workspace.activeSessionId = activeSessionId_.isEmpty()
        ? QStringLiteral("workbench")
        : activeSessionId_;

    for (int index = 0; index < sessions_.size(); ++index) {
        OpenSession& session = sessions_[index];
        session.state = workflowState(session.workflowId, session.page);
        bincompare::WorkspaceEntry entry;
        entry.sessionId = session.sessionId;
        entry.workflowId = session.workflowId;
        entry.title = session.title;
        entry.state = session.state;
        entry.locked = session.locked;
        workspace.entries.append(entry);
    }
    return workspace;
}

bool CompareWindow::validateWorkspaceForWindow(
    const bincompare::CompareWorkspace& workspace,
    QString* error) const
{
    if (!bincompare::validateCompareWorkspace(workspace, error)) {
        return false;
    }

    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        const QVector<WorkspaceControl> controls = workspaceControls(entry.workflowId);
        QSet<QString> expectedKeys;
        for (const WorkspaceControl& control : controls) {
            const QString key = QString::fromLatin1(control.objectName);
            const QJsonValue value = entry.state.value(key);
            const bool missingLegacyTextMax =
                entry.workflowId == QLatin1String("text")
                && key == QLatin1String("textMaxDifferences")
                && value.isUndefined();
            if (!missingLegacyTextMax) {
                expectedKeys.insert(key);
            }
            if (missingLegacyTextMax) {
                continue;
            }
            if ((control.type == WorkspaceLineEdit || control.type == WorkspaceComboText)
                && !value.isString()) {
                if (error) *error = text("工作区文本参数无效：") + key;
                return false;
            }
            if (control.type == WorkspaceCheckBox && !value.isBool()) {
                if (error) *error = text("工作区开关参数无效：") + key;
                return false;
            }
            if (control.type == WorkspaceSpinBox
                || control.type == WorkspaceComboIndex
                || control.type == WorkspaceDoubleSpinBox) {
                if (!value.isDouble() || !std::isfinite(value.toDouble())
                    || value.toDouble() < control.minimum
                    || value.toDouble() > control.maximum
                    || ((control.type == WorkspaceSpinBox
                         || control.type == WorkspaceComboIndex)
                        && std::floor(value.toDouble()) != value.toDouble())) {
                    if (error) *error = text("工作区数值参数超出有效范围：") + key;
                    return false;
                }
            }
        }

        if (entry.workflowId == QLatin1String("binary")) {
            expectedKeys.insert(QStringLiteral("binaryBookmarks"));
            quint64 value = 0;
            if (!readWorkspace64(entry.state, QStringLiteral("binaryStartOffsetA"), &value)
                || !readWorkspace64(entry.state, QStringLiteral("binaryStartOffsetB"), &value)
                || !readWorkspace64(entry.state, QStringLiteral("binaryCompareLength"), &value)) {
                if (error) *error = text("工作区二进制范围参数无效。");
                return false;
            }
            quint64 lineBytes = 0;
            quint64 blockSizeMb = 0;
            quint64 maxDifferences = 0;
            if (!readWorkspace64(entry.state, QStringLiteral("binaryLineBytes"), &lineBytes)
                || lineBytes < 1 || lineBytes > 256
                || !readWorkspace64(entry.state,
                                        QStringLiteral("binaryBlockSizeMb"),
                                        &blockSizeMb)
                || blockSizeMb < 1 || blockSizeMb > 1024
                || !readWorkspace64(entry.state,
                                        QStringLiteral("maxDifferences"),
                                        &maxDifferences)
                || maxDifferences == 0) {
                if (error) *error = text("工作区二进制显示参数超出有效范围。");
                return false;
            }
            const QJsonValue bookmarkValue = entry.state.value(
                QStringLiteral("binaryBookmarks"));
            if (!bookmarkValue.isArray()) {
                if (error) *error = text("工作区二进制书签列表无效。");
                return false;
            }
            for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
                bool ok = false;
                const QString raw = bookmark.isString() ? bookmark.toString() : QString();
                raw.toULongLong(&ok, 10);
                if (!ok || raw.startsWith(QLatin1Char('-'))) {
                    if (error) *error = text("工作区二进制书签值无效。");
                    return false;
                }
            }
        } else if (entry.workflowId == QLatin1String("text")) {
            const auto validateInputOrigin = [&](const QString& key,
                                                 const QString& sideName) {
                const QJsonValue value = entry.state.value(key);
                if (value.isUndefined()) {
                    return true;
                }
                expectedKeys.insert(key);
                texttask::TextInputOrigin origin;
                if (!parseTextInputOrigin(value, &origin)) {
                    if (error) {
                        *error = text("工作区文本") + sideName
                            + text("输入来源无效。");
                    }
                    return false;
                }
                return true;
            };
            if (!validateInputOrigin(QStringLiteral("textLeftInputOrigin"),
                                     text("左侧"))
                || !validateInputOrigin(QStringLiteral("textRightInputOrigin"),
                                        text("右侧"))) {
                return false;
            }
            for (const char* optBoolKey : {"textIgnoreLeadWs", "textIgnoreInnerWs",
                                           "textIgnoreTrailWs", "textCompareEol",
                                           "textIgnoreComments", "textOrphansImportant",
                                           "textHideMinor"}) {
                const QString key = QString::fromLatin1(optBoolKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isBool()) {
                        if (error) *error = text("工作区文本规则开关参数无效：") + key;
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            const QJsonValue ignoreRegexValue = entry.state.value(
                QStringLiteral("textIgnoreRegex"));
            if (!ignoreRegexValue.isUndefined()) {
                if (!ignoreRegexValue.isString() || ignoreRegexValue.toString().size() > 4096) {
                    if (error) *error = text("工作区文本不重要正则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textIgnoreRegex"));
            }
            const QJsonValue replacementRulesValue = entry.state.value(
                QStringLiteral("textReplacementRules"));
            if (!replacementRulesValue.isUndefined()) {
                if (!replacementRulesValue.isString() || replacementRulesValue.toString().size() > 4096) {
                    if (error) *error = text("工作区文本等价替换规则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textReplacementRules"));
            }
            const QJsonValue detectMovedValue = entry.state.value(
                QStringLiteral("textDetectMovedBlocks"));
            if (!detectMovedValue.isUndefined()) {
                if (!detectMovedValue.isBool()) {
                    if (error) *error = text("工作区文本移动块检测参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textDetectMovedBlocks"));
            }
            const QJsonValue alignModeValue = entry.state.value(
                QStringLiteral("textAlignMode"));
            if (!alignModeValue.isUndefined()) {
                bool alignOk = false;
                if (!alignModeValue.isString()
                    || (textcompare::parseAlignMode(alignModeValue.toString(), &alignOk), !alignOk)) {
                    if (error) *error = text("工作区文本对齐算法无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textAlignMode"));
            }
            const QJsonValue structuredValue = entry.state.value(
                QStringLiteral("textStructuredFormat"));
            if (!structuredValue.isUndefined()) {
                bool structuredOk = false;
                if (!structuredValue.isString()
                    || (textcompare::parseStructuredFormat(structuredValue.toString(), &structuredOk),
                        !structuredOk)) {
                    if (error) *error = text("工作区文本结构化预处理模式无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textStructuredFormat"));
            }
            const QJsonValue skewValue = entry.state.value(
                QStringLiteral("textSkewTolerance"));
            if (!skewValue.isUndefined()) {
                const int skew = skewValue.toInt(-1);
                if (!skewValue.isDouble() || skewValue.toDouble() != skew
                    || skew < 1 || skew > 100000) {
                    if (error) *error = text("工作区文本歪斜容差超出有效范围。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textSkewTolerance"));
            }
            const QJsonValue closeValue = entry.state.value(
                QStringLiteral("textUseCloseness"));
            if (!closeValue.isUndefined()) {
                if (!closeValue.isBool()) {
                    if (error) *error = text("工作区文本接近匹配参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textUseCloseness"));
            }
            const QJsonValue neverAlignValue = entry.state.value(
                QStringLiteral("textNeverAlignDiffs"));
            if (!neverAlignValue.isUndefined()) {
                if (!neverAlignValue.isBool()) {
                    if (error) *error = text("工作区文本绝不对齐差异行参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textNeverAlignDiffs"));
            }
            const QJsonValue bookmarkValue = entry.state.value(
                QStringLiteral("textBookmarks"));
            if (!bookmarkValue.isUndefined()) {
                expectedKeys.insert(QStringLiteral("textBookmarks"));
            }
            if (!bookmarkValue.isUndefined()
                && (!bookmarkValue.isArray() || bookmarkValue.toArray().size() > 10)) {
                if (error) *error = text("工作区文本书签列表无效。");
                return false;
            }
            QSet<int> numbers;
            QSet<quint64> lines;
            for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
                if (!bookmark.isObject()) {
                    if (error) *error = text("工作区文本书签项无效。");
                    return false;
                }
                const QJsonObject value = bookmark.toObject();
                const QStringList keyList = value.keys();
                const QSet<QString> keys(keyList.cbegin(), keyList.cend());
                if (keys != QSet<QString>{QStringLiteral("number"),
                                          QStringLiteral("line")}) {
                    if (error) *error = text("工作区文本书签字段无效。");
                    return false;
                }
                const QJsonValue numberValue = value.value(QStringLiteral("number"));
                const int number = numberValue.toInt(-1);
                bool lineOk = false;
                const QString rawLine = value.value(QStringLiteral("line")).isString()
                    ? value.value(QStringLiteral("line")).toString() : QString();
                const quint64 line = rawLine.toULongLong(&lineOk, 10);
                if (!numberValue.isDouble() || number < 0 || number > 9
                    || numberValue.toDouble() != number || !lineOk || line == 0
                    || rawLine.startsWith(QLatin1Char('-'))
                    || numbers.contains(number) || lines.contains(line)) {
                    if (error) *error = text("工作区文本书签编号或行号无效。");
                    return false;
                }
                numbers.insert(number);
                lines.insert(line);
            }
            if (!validateTextManualAlignments(entry.state, &expectedKeys, error)) return false;
        }

        if (entry.workflowId == QLatin1String("folder")
            || entry.workflowId == QLatin1String("foldersync")) {
            for (const char* optKey : {"folderIncludeHidden", "folderCompareEmptyDirs",
                                       "folderIgnoreDstHour", "folderCompareRules",
                                       "folderRulesIgnoreWs", "folderRulesIgnoreCase",
                                       "folderRulesIgnoreEol", "folderRulesIgnoreComments",
                                       "folderExpandArchives", "folderSyncBackup"}) {
                const QString key = QString::fromLatin1(optKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isBool()) {
                        if (error) *error = text("工作区文件夹隐藏/空目录选项参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            const QJsonValue quickFilterVal = entry.state.value(QStringLiteral("folderQuickFilter"));
            if (!quickFilterVal.isUndefined()) {
                if (!quickFilterVal.isString() || quickFilterVal.toString().size() > 1024) {
                    if (error) *error = text("工作区文件夹快速过滤参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("folderQuickFilter"));
            }
            if (!validateFolderV63State(entry.state, &expectedKeys, error)) return false;
            const QJsonValue syncOpVal = entry.state.value(QStringLiteral("folderSyncOperation"));
            if (!syncOpVal.isUndefined()) {
                const int v = syncOpVal.toInt(-1);
                if (!syncOpVal.isDouble() || syncOpVal.toDouble() != v || v < 0 || v > 16) {
                    if (error) *error = text("工作区文件夹同步模式参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("folderSyncOperation"));
            }
        }

        if (entry.workflowId == QLatin1String("table")) {
            const auto checkStr = [&](const char* k, int maxLen, const char* msg) {
                const QString key = QString::fromLatin1(k);
                const QJsonValue val = entry.state.value(key);
                if (val.isUndefined()) return true;
                if (!val.isString() || val.toString().size() > maxLen) { if (error) *error = text(msg); return false; }
                expectedKeys.insert(key);
                return true;
            };
            if (!checkStr("tableLeftSheet", 512, "工作区表格工作表参数无效。")
                || !checkStr("tableRightSheet", 512, "工作区表格工作表参数无效。")
                || !checkStr("tableColumnMapping", 4096, "工作区表格列映射或列规则参数无效。")
                || !checkStr("tableColumnRules", 4096, "工作区表格列映射或列规则参数无效。")) return false;
            for (const char* modeKey : {"tableMergeMode", "tableFormulaMode"}) {
                const QString key = QString::fromLatin1(modeKey);
                if (const QJsonValue val = entry.state.value(key); !val.isUndefined()) {
                    const int v = val.toInt(-1);
                    if (!val.isDouble() || val.toDouble() != v || v < 0 || v > 1) {
                        if (error) *error = text("工作区表格合并或公式模式参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            if (const QJsonValue vm = entry.state.value(QStringLiteral("tableViewMode")); !vm.isUndefined()) {
                const QString s = vm.toString();
                if (!vm.isString() || (s != QLatin1String("grid") && s != QLatin1String("summary"))) {
                    if (error) *error = text("工作区表格视图模式参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("tableViewMode"));
            }
        }

        if (entry.workflowId == QLatin1String("merge")) {
            const QJsonValue commentVal = entry.state.value(
                QStringLiteral("mergeIgnoreComments"));
            if (!commentVal.isUndefined()) {
                if (!commentVal.isBool()) {
                    if (error) *error = text("工作区三方合并注释规则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("mergeIgnoreComments"));
            }
        }

        if (entry.workflowId == QLatin1String("image")) {
            const auto checkBool = [&](const char* k, const char* msg) {
                const QString key = QString::fromLatin1(k);
                const QJsonValue val = entry.state.value(key);
                if (val.isUndefined()) return true;
                if (!val.isBool()) { if (error) *error = text(msg); return false; }
                expectedKeys.insert(key);
                return true;
            };
            const auto checkInt = [&](const char* k, int minV, int maxV, const char* msg) {
                const QString key = QString::fromLatin1(k);
                const QJsonValue val = entry.state.value(key);
                if (val.isUndefined()) return true;
                const int v = val.toInt(minV - 1);
                if (!val.isDouble() || val.toDouble() != v || v < minV || v > maxV) {
                    if (error) *error = text(msg);
                    return false;
                }
                expectedKeys.insert(key);
                return true;
            };
            if (!checkBool("imageIgnoreColorEnabled", "工作区图像忽略色开关参数无效。")
                || !checkBool("imageFitToWindow", "工作区图像适应窗口参数无效。")
                || !checkBool("imageLeftFlipH", "工作区图像单侧翻转参数无效。")
                || !checkBool("imageLeftFlipV", "工作区图像单侧翻转参数无效。")
                || !checkBool("imageRightFlipH", "工作区图像单侧翻转参数无效。")
                || !checkBool("imageRightFlipV", "工作区图像单侧翻转参数无效。")) {
                return false;
            }
            if (const QJsonValue igColorVal = entry.state.value(QStringLiteral("imageIgnoreColor")); !igColorVal.isUndefined()) {
                if (!igColorVal.isString()) { if (error) *error = text("工作区图像忽略色值参数无效。"); return false; }
                expectedKeys.insert(QStringLiteral("imageIgnoreColor"));
            }
            if (!checkInt("imageIgnoreTolerance", 0, 255, "工作区图像忽略色容差参数无效。")
                || !checkInt("imageOffsetX", -4096, 4096, "工作区图像偏移参数无效。")
                || !checkInt("imageOffsetY", -4096, 4096, "工作区图像偏移参数无效。")
                || !checkInt("imageDiffMode", 0, 8, "工作区图像模式参数无效。")
                || !checkInt("imageChannel", 0, 8, "工作区图像模式参数无效。")
                || !checkInt("imageZoomPercent", 25, 800, "工作区图像缩放参数无效。")
                || !checkInt("imageFlickerIntervalMs", 150, 2000, "工作区图像闪烁间隔参数无效。")) {
                return false;
            }
            for (const char* rotKey : {"imageLeftRotation", "imageRightRotation"}) {
                const QString key = QString::fromLatin1(rotKey);
                if (const QJsonValue val = entry.state.value(key); !val.isUndefined()) {
                    const int v = val.toInt(-1);
                    if (!val.isDouble() || val.toDouble() != v || (v != 0 && v != 90 && v != 180 && v != 270)) {
                        if (error) *error = text("工作区图像单侧旋转参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
        }

        const QStringList stateKeys = entry.state.keys();
        const QSet<QString> actualKeys(stateKeys.cbegin(), stateKeys.cend());
        if (actualKeys != expectedKeys) {
            if (error) {
                *error = text("工作区页面参数缺失或包含未知字段：") + entry.workflowId;
            }
            return false;
        }
    }
    return true;
}

bool CompareWindow::validateWorkspaceEntry(
    const bincompare::WorkspaceEntry& entry,
    QString* error) const
{
    bincompare::CompareWorkspace workspace;
    workspace.activeSessionId = entry.sessionId;
    workspace.entries.append(entry);
    return validateWorkspaceForWindow(workspace, error);
}

bool CompareWindow::applyWorkflowState(const QString& workflowId,
                                       QWidget* page,
                                       const QJsonObject& state,
                                       QString* error)
{
    if (!page) {
        if (error) *error = text("无法创建工作区页面：") + workflowId;
        return false;
    }
    auto* wf = workflowContract(page);
    if (!wf) {
        if (error) *error = text("不支持恢复工作流：") + workflowId;
        return false;
    }
    return wf->restoreWorkflowSessionState(state, error);
}

bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& workspace,
                                   QString* error)
{
    QVector<OpenSession> stagedSessions;
    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        QWidget* page = createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = text("无法创建工作区页面：") + entry.workflowId;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (!applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            delete page;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (auto* wf = workflowContract(page)) {
            wf->onRestoredFromPersistence(true);
        }
        QJsonObject restoredState = entry.state;
        if (entry.workflowId == QLatin1String("text")
            && !restoredState.contains(QStringLiteral("textBookmarks"))) {
            restoredState.insert(QStringLiteral("textBookmarks"), QJsonArray());
        }
        OpenSession session;
        session.sessionId = entry.sessionId;
        session.workflowId = entry.workflowId;
        session.title = entry.title;
        session.page = page;
        session.contract = workflowContract(page);
        session.state = restoredState;
        session.baselineState = restoredState;
        session.locked = entry.locked;
        session.dirty = false;
        stagedSessions.append(session);
    }

    clearOpenSessions();
    for (const OpenSession& session : stagedSessions) {
        addSession(session.sessionId,
                   session.workflowId,
                   session.title,
                   session.page,
                   session.state,
                   false,
                   session.locked);
    }

    if (isMaximized()) {
        showNormal();
    }
    resize(workspace.windowWidth, workspace.windowHeight);
    move(workspace.windowX, workspace.windowY);
    if (workspace.maximized) {
        showMaximized();
    }

    if (workspace.activeSessionId == QLatin1String("workbench")) {
        showWorkbench();
    } else {
        const int index = sessionIndex(workspace.activeSessionId);
        if (!activateSession(index)) {
            if (error) *error = text("无法激活工作区会话：")
                + workspace.activeSessionId;
            return false;
        }
    }
    return true;
}

bool CompareWindow::hasRunningTask() const
{
    for (const OpenSession& session : sessions_) {
        if (taskRunning(session)) {
            return true;
        }
    }
    return false;
}

bool CompareWindow::saveWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能保存稳定工作区。");
        return false;
    }
    const bincompare::CompareWorkspace workspace = currentWorkspace();
    if (!validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    if (!bincompare::saveCompareWorkspace(path, workspace, error)) {
        return false;
    }
    for (int index = 0; index < sessions_.size(); ++index) {
        sessions_[index].baselineState = sessions_.at(index).state;
        sessions_[index].dirty = false;
        updateSessionTab(index);
    }
    return true;
}

bool CompareWindow::loadWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能载入工作区。");
        return false;
    }
    bincompare::CompareWorkspace workspace;
    if (!bincompare::loadCompareWorkspace(path, &workspace, error)
        || !validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasBinaryEdits = false;
    for (const OpenSession& session : sessions_) {
        if (session.workflowId == QLatin1String("binary") && pageHasUnsavedEdits(session)) {
            hasBinaryEdits = true;
        }
        if (session.dirty || pageHasUnsavedEdits(session)) {
            ++dirtyCount;
        }
    }
    if ((dirtyCount > 0 || hasBinaryEdits)
        && QMessageBox::question(
               this,
               text("载入工作区"),
               text("载入会关闭当前 %1 个未保存会话（参数或文本修改）%2。继续并放弃这些修改吗？")
                   .arg(dirtyCount)
                   .arg(hasBinaryEdits ? text("，以及未保存的字节修改") : QString()),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        if (error) error->clear();
        return false;
    }
    return applyWorkspace(workspace, error);
}

void CompareWindow::saveWorkspaceAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this,
        text("保存完整工作区"),
        text("compare-workspace.bfcworkspace"),
        text("Compare 工作区 (*.bfcworkspace)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!saveWorkspaceFile(path, &error)) {
        QMessageBox::warning(this, text("保存工作区失败"), error);
        return;
    }
    showStatus(text("完整工作区已保存：") + path, 10000);
}

void CompareWindow::loadWorkspace()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        text("载入完整工作区"),
        QString(),
        text("Compare 工作区 (*.bfcworkspace);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadWorkspaceFile(path, &error)) {
        if (!error.isEmpty()) {
            QMessageBox::warning(this, text("载入工作区失败"), error);
        }
        return;
    }
    showStatus(text("完整工作区已恢复：") + path, 10000);
}

