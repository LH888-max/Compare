#include "textcomparedialog_internal.h"
#include "textlexer.h"

using namespace textcomparedialog_detail;

bool TextCompareDialog::canRecompare() const
{
    return recompareAction_ && recompareAction_->isEnabled();
}

bool TextCompareDialog::isComparisonRunning() const
{
    return compareTaskHost_ && compareTaskHost_->isRunning();
}

comparetask::TaskState TextCompareDialog::taskState() const
{
    return taskState_;
}

void TextCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
    statusLabel_->setToolTip(message);
    statusLabel_->setAccessibleDescription(message);
}

void TextCompareDialog::dropFiles(const QStringList& paths, QWidget* target, const QPointF& position)
{
    if (paths.isEmpty() || paths.size() > 2) return;
    const bool pair = paths.size() == 2;
    if (QFileInfo(paths.first()).isDir() || QFileInfo(paths.last()).isDir()) {
        setDropStatus(pair && QFileInfo(paths.first()).isDir() != QFileInfo(paths.last()).isDir()
            ? text("拖放的两个项目必须同为文件或同为文件夹。")
            : text("文本比较只接收文件，不能用文件夹替换文本输入。"));
        return;
    }
    if (inlineEditing_) {
        if (hasInlineChanges()) {
            setDropStatus(text("当前处于编辑模式且有未保存修改，不能直接替换输入。请先保存或放弃编辑，或在新会话中打开文件。"));
            return;
        }
        leaveInline();
    }
    bool right = !inputPath(false).isEmpty() && inputPath(true).isEmpty();
    if (!pair && target) {
        bool resolvedByProperty = false;
        QWidget* hit = target->childAt(position.toPoint());
        if (!hit) hit = target;
        if (isAncestorOf(hit)) {
            for (; hit && hit != this; hit = hit->parentWidget()) {
                const QVariant side = hit->property("textDropRight");
                if (side.isValid()) {
                    right = side.toBool();
                    resolvedByProperty = true;
                    break;
                }
            }
        }
        if (!resolvedByProperty && position.x() >= 0 && position.y() >= 0) {
            const QPoint globalPos = target->mapToGlobal(position.toPoint());
            if (const auto resolved = workflowux::resolveDropSide(
                    this, globalPos,
                    {leftEdit_, leftButton_, leftPreview_},
                    {rightEdit_, rightButton_, rightPreview_})) {
                right = *resolved;
            }
        }
    }
    for (qsizetype index = 0; index < paths.size(); ++index) {
        const bool side = pair ? index == 1 : right;
        setInputPath(side, paths.at(index));
        setInputOrigin(side, texttask::TextInputOrigin::FileDrop);
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

QString TextCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->currentText().trimmed();
}

void TextCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    (rightSide ? rightEdit_ : leftEdit_)->setCurrentText(path);
}

void TextCompareDialog::setInputOrigin(bool rightSide,
                                        texttask::TextInputOrigin origin)
{
    if (rightSide) {
        rightInputOrigin_ = origin;
    } else {
        leftInputOrigin_ = origin;
    }
    emit sessionStateChanged();
}

void TextCompareDialog::setSessionOrigin(texttask::TextSessionOrigin origin)
{
    sessionOrigin_ = origin;
    emit sessionStateChanged();
}

void TextCompareDialog::setSession(const QString& sessionId)
{
    taskSessionId_ = sessionId;
}

textcompare::TextCompareOptions TextCompareDialog::currentOptions() const
{
    textcompare::TextCompareOptions options;
    options.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked();
    options.ignoreLeadWs = ignoreLeadWsCheck_->isChecked();
    options.ignoreInnerWs = ignoreInnerWsCheck_->isChecked();
    options.ignoreTrailWs = ignoreTrailWsCheck_->isChecked();
    options.ignoreCase = ignoreCaseCheck_->isChecked();
    options.compareEol = compareEolCheck_->isChecked();
    options.ignoreComments = ignoreCommentsCheck_->isChecked();
    options.ignoreStrings = ignoreStrings_;
    options.ignoreNumbers = ignoreNumbers_;
    options.ignoreIdentifiers = ignoreIdentifiers_;
    options.ignorePreprocessor = ignorePreprocessor_;
    options.orphansImportant = orphansImportantCheck_->isChecked();
    options.hideMinor = minorDifferencesButton_->isChecked();
    const QString rawRegex = ignoreRegexEdit_->text().trimmed();
    if (!rawRegex.isEmpty()) {
        for (const QString& part : rawRegex.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) options.ignorePatterns.append(trimmed);
        }
    }
    const QString rawRep = replacementRulesEdit_->text().trimmed();
    if (!rawRep.isEmpty()) {
        for (const QString& part : rawRep.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) options.replacementRules.append(trimmed);
        }
    }
    options.detectMovedBlocks = detectMovedCheck_->isChecked();
    options.structuredFormat = static_cast<textcompare::StructuredFormat>(
        structuredFormatCombo_->currentData().toInt());
    options.alignMode = static_cast<textcompare::AlignMode>(
        alignModeCombo_->currentData().toInt());
    options.skewTolerance = skewSpin_->value();
    options.useCloseness = closenessCheck_->isChecked();
    options.neverAlignDiffs = neverAlignCheck_->isChecked();
    options.maxDifferences = static_cast<quint64>(maxDifferencesSpin_->value());
    options.stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();
    options.lookaheadLines = comparedOptions_.lookaheadLines;
    options.maxSegmentBytes = comparedOptions_.maxSegmentBytes;
    const QString leftP = inputPath(false).trimmed();
    const QString rightP = inputPath(true).trimmed();
    options.languageHintPath =
        textlexer::detectLanguage(leftP) != textlexer::Language::Plain ? leftP : rightP;
    options.leftEncodingOverride = leftEncodingOverride_;
    options.rightEncodingOverride = rightEncodingOverride_;
    return options;
}

texttask::TextSessionState TextCompareDialog::sessionState() const
{
    texttask::TextSessionState state;
    state.leftPath = inputPath(false);
    state.rightPath = inputPath(true);
    state.options = currentOptions();
    state.bookmarks = textBookmarks();
    state.dirty = hasUnsavedChanges();
    state.generation = taskGeneration_;
    state.leftInputOrigin = leftInputOrigin_;
    state.rightInputOrigin = rightInputOrigin_;
    state.sessionOrigin = sessionOrigin_;
    return state;
}

QJsonObject TextCompareDialog::workflowSessionState() const
{
    const auto originName = [](texttask::TextInputOrigin origin) {
        switch (origin) {
        case texttask::TextInputOrigin::DirectPage:
            return QStringLiteral("direct-page");
        case texttask::TextInputOrigin::FileDrop:
            return QStringLiteral("file-drop");
        case texttask::TextInputOrigin::Unknown:
            break;
        }
        return QStringLiteral("unknown");
    };
    const texttask::TextSessionState s = sessionState();
    QJsonObject state;
    state.insert(QStringLiteral("textLeftPath"), s.leftPath);
    state.insert(QStringLiteral("textRightPath"), s.rightPath);
    state.insert(QStringLiteral("textIgnoreWhitespace"), s.options.ignoreWhitespace);
    state.insert(QStringLiteral("textIgnoreLeadWs"), s.options.ignoreLeadWs);
    state.insert(QStringLiteral("textIgnoreInnerWs"), s.options.ignoreInnerWs);
    state.insert(QStringLiteral("textIgnoreTrailWs"), s.options.ignoreTrailWs);
    state.insert(QStringLiteral("textIgnoreCase"), s.options.ignoreCase);
    state.insert(QStringLiteral("textCompareEol"), s.options.compareEol);
    state.insert(QStringLiteral("textIgnoreComments"), s.options.ignoreComments);
    state.insert(QStringLiteral("textIgnoreStrings"), s.options.ignoreStrings);
    state.insert(QStringLiteral("textIgnoreNumbers"), s.options.ignoreNumbers);
    state.insert(QStringLiteral("textIgnoreIdentifiers"), s.options.ignoreIdentifiers);
    state.insert(QStringLiteral("textIgnorePreprocessor"), s.options.ignorePreprocessor);
    state.insert(QStringLiteral("textOrphansImportant"), s.options.orphansImportant);
    state.insert(QStringLiteral("textHideMinor"), s.options.hideMinor);
    state.insert(QStringLiteral("textIgnoreRegex"), s.options.ignorePatterns.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textReplacementRules"), s.options.replacementRules.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textDetectMovedBlocks"), s.options.detectMovedBlocks);
    state.insert(QStringLiteral("textAlignMode"), textcompare::alignModeKey(s.options.alignMode));
    state.insert(QStringLiteral("textStructuredFormat"),
                 textcompare::structuredFormatKey(s.options.structuredFormat));
    state.insert(QStringLiteral("textSkewTolerance"), s.options.skewTolerance);
    state.insert(QStringLiteral("textUseCloseness"), s.options.useCloseness);
    state.insert(QStringLiteral("textNeverAlignDiffs"), s.options.neverAlignDiffs);
    state.insert(QStringLiteral("textMaxDifferences"), static_cast<int>(s.options.maxDifferences));
    state.insert(QStringLiteral("textStopAtMaxDifferences"), s.options.stopAfterMaxDifferences);
    QJsonArray bookmarks;
    for (const QPair<int, quint64>& bm : s.bookmarks) {
        QJsonObject obj;
        obj.insert(QStringLiteral("number"), bm.first);
        obj.insert(QStringLiteral("line"), QString::number(bm.second));
        bookmarks.append(obj);
    }
    state.insert(QStringLiteral("textBookmarks"), bookmarks);
    saveManualAlignmentsToJson(&state);
    state.insert(QStringLiteral("textLeftInputOrigin"), originName(s.leftInputOrigin));
    state.insert(QStringLiteral("textRightInputOrigin"), originName(s.rightInputOrigin));
    if (!s.options.leftEncodingOverride.isEmpty()) {
        state.insert(QStringLiteral("textLeftEncoding"), s.options.leftEncodingOverride);
    }
    if (!s.options.rightEncodingOverride.isEmpty()) {
        state.insert(QStringLiteral("textRightEncoding"), s.options.rightEncodingOverride);
    }
    if (fileInfoAction_) {
        state.insert(QStringLiteral("textShowFileInfo"), fileInfoAction_->isChecked());
    }
    return state;
}

bool TextCompareDialog::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    const auto parseOrigin = [](const QJsonValue& value, texttask::TextInputOrigin* out) {
        if (!out || !value.isString()) return false;
        const QString raw = value.toString();
        if (raw == QLatin1String("unknown")) { *out = texttask::TextInputOrigin::Unknown; return true; }
        if (raw == QLatin1String("direct-page")) { *out = texttask::TextInputOrigin::DirectPage; return true; }
        if (raw == QLatin1String("file-drop")) { *out = texttask::TextInputOrigin::FileDrop; return true; }
        return false;
    };
    texttask::TextSessionState s;
    s.leftPath = state.value(QStringLiteral("textLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("textRightPath")).toString();
    s.options.ignoreWhitespace = state.value(QStringLiteral("textIgnoreWhitespace")).toBool();
    s.options.ignoreLeadWs = state.value(QStringLiteral("textIgnoreLeadWs")).toBool(false);
    s.options.ignoreInnerWs = state.value(QStringLiteral("textIgnoreInnerWs")).toBool(false);
    s.options.ignoreTrailWs = state.value(QStringLiteral("textIgnoreTrailWs")).toBool(false);
    s.options.ignoreCase = state.value(QStringLiteral("textIgnoreCase")).toBool();
    s.options.compareEol = state.value(QStringLiteral("textCompareEol")).toBool(false);
    s.options.ignoreComments = state.value(QStringLiteral("textIgnoreComments")).toBool(false);
    s.options.ignoreStrings = state.value(QStringLiteral("textIgnoreStrings")).toBool(false);
    s.options.ignoreNumbers = state.value(QStringLiteral("textIgnoreNumbers")).toBool(false);
    s.options.ignoreIdentifiers = state.value(QStringLiteral("textIgnoreIdentifiers")).toBool(false);
    s.options.ignorePreprocessor = state.value(QStringLiteral("textIgnorePreprocessor")).toBool(false);
    s.options.orphansImportant = state.value(QStringLiteral("textOrphansImportant")).toBool(true);
    s.options.hideMinor = state.value(QStringLiteral("textHideMinor")).toBool(false);
    const QString rawRegex = state.value(QStringLiteral("textIgnoreRegex")).toString();
    for (const QString& part : rawRegex.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.ignorePatterns.append(trimmed);
    }
    const QString rawRepl = state.value(QStringLiteral("textReplacementRules")).toString();
    for (const QString& part : rawRepl.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.replacementRules.append(trimmed);
    }
    s.options.detectMovedBlocks = state.value(QStringLiteral("textDetectMovedBlocks")).toBool(false);
    if (state.value(QStringLiteral("textAlignMode")).isString()) {
        s.options.alignMode = textcompare::parseAlignMode(state.value(QStringLiteral("textAlignMode")).toString());
    }
    if (state.value(QStringLiteral("textStructuredFormat")).isString()) {
        s.options.structuredFormat = textcompare::parseStructuredFormat(
            state.value(QStringLiteral("textStructuredFormat")).toString());
    }
    if (!state.value(QStringLiteral("textSkewTolerance")).isUndefined()) {
        s.options.skewTolerance = qBound(1, state.value(QStringLiteral("textSkewTolerance")).toInt(2000), 100000);
    }
    if (!state.value(QStringLiteral("textUseCloseness")).isUndefined()) {
        s.options.useCloseness = state.value(QStringLiteral("textUseCloseness")).toBool(true);
    }
    if (!state.value(QStringLiteral("textNeverAlignDiffs")).isUndefined()) {
        s.options.neverAlignDiffs = state.value(QStringLiteral("textNeverAlignDiffs")).toBool(false);
    }
    if (!state.value(QStringLiteral("textMaxDifferences")).isUndefined()) {
        s.options.maxDifferences = static_cast<quint64>(state.value(QStringLiteral("textMaxDifferences")).toInt(10000));
    }
    s.options.stopAfterMaxDifferences = state.value(QStringLiteral("textStopAtMaxDifferences")).toBool();
    const QJsonValue leftInputOrigin = state.value(QStringLiteral("textLeftInputOrigin"));
    if (!leftInputOrigin.isUndefined() && !parseOrigin(leftInputOrigin, &s.leftInputOrigin)) {
        if (error) *error = text("工作区文本左侧输入来源无效。");
        return false;
    }
    const QJsonValue rightInputOrigin = state.value(QStringLiteral("textRightInputOrigin"));
    if (!rightInputOrigin.isUndefined() && !parseOrigin(rightInputOrigin, &s.rightInputOrigin)) {
        if (error) *error = text("工作区文本右侧输入来源无效。");
        return false;
    }
    const QJsonArray bookmarks = state.value(QStringLiteral("textBookmarks")).toArray();
    for (const QJsonValue& item : bookmarks) {
        const QJsonObject obj = item.toObject();
        bool ok = false;
        const quint64 line = obj.value(QStringLiteral("line")).toString().toULongLong(&ok);
        const int number = obj.value(QStringLiteral("number")).toInt(-1);
        if (ok && number >= 0 && number <= 9 && line > 0) {
            s.bookmarks.append(qMakePair(number, line));
        }
    }
    if (!state.value(QStringLiteral("textLeftEncoding")).isUndefined()) {
        s.options.leftEncodingOverride = state.value(QStringLiteral("textLeftEncoding")).toString().trimmed();
    }
    if (!state.value(QStringLiteral("textRightEncoding")).isUndefined()) {
        s.options.rightEncodingOverride = state.value(QStringLiteral("textRightEncoding")).toString().trimmed();
    }
    if (!restoreSessionState(s, error)) return false;
    if (fileInfoAction_ && state.value(QStringLiteral("textShowFileInfo")).isBool()) {
        fileInfoAction_->setChecked(state.value(QStringLiteral("textShowFileInfo")).toBool());
    }
    restoreManualAlignmentsFromJson(state);
    return true;
}

bool TextCompareDialog::rejectBusyDrop()
{
    if (!isComparisonRunning()) {
        return false;
    }
    setDropStatus(text("文本比较正在运行，暂不能替换输入；请等待当前比较结束。"));
    return true;
}

bool TextCompareDialog::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) {
        return true;
    }
    if (forcedSide.has_value()) {
        const QFileInfo info(paths.constFirst());
        if (info.isDir()) {
            return false;
        }
        setInputPath(*forcedSide, paths.constFirst());
        if (!inputPath(false).trimmed().isEmpty() && !inputPath(true).trimmed().isEmpty()) {
            recompare();
        }
        return true;
    }
    dropFiles(paths, target, position);
    return true;
}

void TextCompareDialog::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onDirtyChanged) {
        connect(this, &TextCompareDialog::inlineDirtyChanged, receiver, [onDirtyChanged](bool) {
            onDirtyChanged();
        });
    }
    if (onInputsChanged) {
        connect(this, &TextCompareDialog::sessionStateChanged, receiver, [onInputsChanged]() {
            onInputsChanged();
        });
    }
    if (onBusyChanged) {
        connect(this, &TextCompareDialog::taskStateChanged, receiver,
                [onBusyChanged](const QString& taskId, const QString& sessionId,
                                quint64 generation, comparetask::TaskState) {
                    if (taskId.isEmpty() || sessionId.isEmpty() || generation == 0) return;
                    onBusyChanged();
                });
        connect(this, &TextCompareDialog::recompareAvailabilityChanged, receiver, [onBusyChanged]() {
            onBusyChanged();
        });
    }
}

void TextCompareDialog::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (structuredTreePanel_) {
        structuredTreePanel_->applyThemePalette();
    }
    if (previewDocumentsLoaded_) {
        applyDifferenceHighlights(currentDifference_);
    }
}

bool TextCompareDialog::restoreSessionState(const texttask::TextSessionState& state,
                                            QString* error)
{
    if (state.options.maxDifferences == 0
        || state.options.maxDifferences > 1000000) {
        if (error) *error = QStringLiteral("文本会话的最大差异数超出有效范围。");
        return false;
    }
    if (state.bookmarks.size() > 10) {
        if (error) *error = QStringLiteral("文本会话书签数量超出上限。");
        return false;
    }
    setInputPath(false, state.leftPath);
    setInputPath(true, state.rightPath);
    ignoreWhitespaceCheck_->setChecked(state.options.ignoreWhitespace);
    ignoreLeadWsCheck_->setChecked(state.options.ignoreLeadWs);
    ignoreInnerWsCheck_->setChecked(state.options.ignoreInnerWs);
    ignoreTrailWsCheck_->setChecked(state.options.ignoreTrailWs);
    ignoreCaseCheck_->setChecked(state.options.ignoreCase);
    compareEolCheck_->setChecked(state.options.compareEol);
    ignoreCommentsCheck_->setChecked(state.options.ignoreComments);
    ignoreStrings_ = state.options.ignoreStrings;
    ignoreNumbers_ = state.options.ignoreNumbers;
    ignoreIdentifiers_ = state.options.ignoreIdentifiers;
    ignorePreprocessor_ = state.options.ignorePreprocessor;
    orphansImportantCheck_->setChecked(state.options.orphansImportant);
    minorDifferencesButton_->setChecked(state.options.hideMinor);
    ignoreRegexEdit_->setText(state.options.ignorePatterns.join(QStringLiteral("; ")));
    replacementRulesEdit_->setText(state.options.replacementRules.join(QStringLiteral("; ")));
    detectMovedCheck_->setChecked(state.options.detectMovedBlocks);
    const int structuredIndex = structuredFormatCombo_->findData(
        static_cast<int>(state.options.structuredFormat));
    if (structuredIndex >= 0) structuredFormatCombo_->setCurrentIndex(structuredIndex);
    const int alignIndex = alignModeCombo_->findData(static_cast<int>(state.options.alignMode));
    if (alignIndex >= 0) alignModeCombo_->setCurrentIndex(alignIndex);
    skewSpin_->setValue(qBound(1, state.options.skewTolerance, 100000));
    closenessCheck_->setChecked(state.options.useCloseness);
    neverAlignCheck_->setChecked(state.options.neverAlignDiffs);
    maxDifferencesSpin_->setValue(static_cast<int>(state.options.maxDifferences));
    stopAtMaxCheck_->setChecked(state.options.stopAfterMaxDifferences);
    comparedOptions_ = state.options;
    leftEncodingOverride_ = state.options.leftEncodingOverride;
    rightEncodingOverride_ = state.options.rightEncodingOverride;
    refreshEncodingLabels();
    setTextBookmarks(state.bookmarks);
    leftInputOrigin_ = state.leftInputOrigin;
    rightInputOrigin_ = state.rightInputOrigin;
    sessionOrigin_ = state.sessionOrigin;
    return true;
}

void TextCompareDialog::recompare()
{
    if (canRecompare()) recompareAction_->trigger();
}

void TextCompareDialog::showFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) {
        lastFocusedRight_ = true;
    } else if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) {
        lastFocusedRight_ = false;
    }
    TextPreviewEdit* focused = lastFocusedRight_ ? rightPreview_ : leftPreview_;
    const QString selected = focused ? focused->textCursor().selectedText() : QString();
    if (!selected.isEmpty() && !selected.contains(QChar(0x2029)) && selected.size() <= 200) {
        findBar_->setNeedle(selected);
    }
    findBar_->open(withReplace);
    updateFindMatchSummary();
}

namespace {

bool buildFindMatcher(const QString& needle,
                      bool caseSensitive,
                      bool wholeWord,
                      bool useRegex,
                      QRegularExpression* regexOut,
                      QString* errorOut)
{
    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    if (useRegex) {
        const QString pattern = wholeWord
            ? QStringLiteral("\\b(?:%1)\\b").arg(needle)
            : needle;
        QRegularExpression re(pattern, opts);
        if (!re.isValid()) {
            if (errorOut) *errorOut = re.errorString();
            return false;
        }
        *regexOut = re;
        return true;
    }
    const QString escaped = QRegularExpression::escape(needle);
    const QString pattern = wholeWord
        ? QStringLiteral("\\b%1\\b").arg(escaped)
        : escaped;
    *regexOut = QRegularExpression(pattern, opts);
    return true;
}

struct FindMatchHit {
    bool isRight = false;
    int start = 0;
    int end = 0;
};

bool rangeTouchesPlaceholder(TextPreviewEdit* editor, int start, int end)
{
    QTextDocument* doc = editor->document();
    const int sBlk = doc->findBlock(start).blockNumber();
    const int eBlk = doc->findBlock(end > start ? end - 1 : start).blockNumber();
    for (int b = sBlk; b <= eBlk; ++b) {
        if (editor->sourceLineAt(b) == 0) return true;
    }
    return false;
}

QVector<FindMatchHit> collectPaneMatches(TextPreviewEdit* editor,
                                         bool isRight,
                                         const QRegularExpression& re,
                                         int maxCount = 50000)
{
    QVector<FindMatchHit> hits;
    if (!editor || !editor->document()) return hits;
    const QString content = editor->toPlainText();
    if (content.isEmpty()) return hits;
    QRegularExpressionMatchIterator it = re.globalMatch(content);
    while (it.hasNext() && hits.size() < maxCount) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedLength() <= 0) continue;
        const int s = static_cast<int>(m.capturedStart());
        const int e = static_cast<int>(m.capturedEnd());
        if (rangeTouchesPlaceholder(editor, s, e)) continue;
        hits.append(FindMatchHit{isRight, s, e});
    }
    return hits;
}

} // namespace

void TextCompareDialog::updateFindMatchSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                          findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    int total = 0;
    const TextFindBar::Scope scope = findBar_->scope();
    if (scope == TextFindBar::Scope::BothPanes) {
        total = collectPaneMatches(leftPreview_, false, re).size()
              + collectPaneMatches(rightPreview_, true, re).size();
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        total = collectPaneMatches(leftPreview_, false, re).size();
    } else if (scope == TextFindBar::Scope::RightOnly) {
        total = collectPaneMatches(rightPreview_, true, re).size();
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        total = collectPaneMatches(active, active == rightPreview_, re).size();
    }
    findBar_->setStatusText(total > 0 ? text("共 %1 处匹配").arg(total) : text("未找到匹配项"));
}

void TextCompareDialog::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                          findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    const TextFindBar::Scope scope = findBar_->scope();
    QVector<FindMatchHit> hits;
    if (scope == TextFindBar::Scope::BothPanes) {
        hits = collectPaneMatches(leftPreview_, false, re);
        hits += collectPaneMatches(rightPreview_, true, re);
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        hits = collectPaneMatches(leftPreview_, false, re);
    } else if (scope == TextFindBar::Scope::RightOnly) {
        hits = collectPaneMatches(rightPreview_, true, re);
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        hits = collectPaneMatches(active, active == rightPreview_, re);
    }

    if (hits.isEmpty()) {
        findBar_->setStatusText(text("未找到匹配项"));
        return;
    }

    const bool curIsRight = (scope == TextFindBar::Scope::RightOnly)
        ? true
        : ((scope == TextFindBar::Scope::LeftOnly) ? false : lastFocusedRight_);
    TextPreviewEdit* anchorPane = curIsRight ? rightPreview_ : leftPreview_;
    const QTextCursor cur = anchorPane->textCursor();
    const int curStart = cur.selectionStart();
    const int curEnd = cur.selectionEnd();

    int chosen = -1;
    if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            const FindMatchHit& h = hits.at(i);
            if (scope == TextFindBar::Scope::BothPanes) {
                if ((h.isRight && !curIsRight)
                    || (h.isRight == curIsRight && h.start >= curEnd)) {
                    chosen = i;
                    break;
                }
            } else if (h.start >= curEnd) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            const FindMatchHit& h = hits.at(i);
            if (scope == TextFindBar::Scope::BothPanes) {
                if ((!h.isRight && curIsRight)
                    || (h.isRight == curIsRight && h.end <= curStart)) {
                    chosen = i;
                    break;
                }
            } else if (h.end <= curStart) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }

    const FindMatchHit& hit = hits.at(chosen);
    TextPreviewEdit* target = hit.isRight ? rightPreview_ : leftPreview_;
    lastFocusedRight_ = hit.isRight;
    QTextCursor sel(target->document());
    sel.setPosition(hit.start);
    sel.setPosition(hit.end, QTextCursor::KeepAnchor);
    target->setTextCursor(sel);
    target->centerCursor();
    const int blockNum = target->document()->findBlock(hit.start).blockNumber();
    const quint64 fileLine = target->sourceLineAt(blockNum);
    const quint64 displayLine = fileLine > 0 ? fileLine : static_cast<quint64>(blockNum + 1);
    const QString sideTag = hit.isRight ? text("右 ") : text("左 ");
    findBar_->setStatusText(text("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1)
                                .arg(hits.size())
                                .arg(sideTag)
                                .arg(displayLine));
}

void TextCompareDialog::runReplace(bool replaceAll)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->setStatusText(text("请输入查找内容"));
        return;
    }
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }
    const QString replacement = findBar_->replacement();
    const bool caseSensitive = findBar_->caseSensitive();
    const bool wholeWord = findBar_->wholeWord();
    const bool useRegex = findBar_->useRegex();

    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, caseSensitive, wholeWord, useRegex, &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    const TextFindBar::Scope scope = findBar_->scope();
    QVector<TextPreviewEdit*> targets;
    if (scope == TextFindBar::Scope::LeftOnly) {
        targets.append(leftPreview_);
    } else if (scope == TextFindBar::Scope::RightOnly) {
        targets.append(rightPreview_);
    } else if (scope == TextFindBar::Scope::BothPanes && replaceAll) {
        targets.append(leftPreview_);
        targets.append(rightPreview_);
    } else {
        targets.append(lastFocusedRight_ ? rightPreview_ : leftPreview_);
    }

    int replaced = 0;
    if (!replaceAll) {
        TextPreviewEdit* target = targets.first();
        QTextCursor cur = target->textCursor();
        bool matchesSelection = false;
        if (cur.hasSelection() && !rangeTouchesPlaceholder(target, cur.selectionStart(), cur.selectionEnd())) {
            const QString sel = cur.selectedText();
            const QRegularExpressionMatch m = re.match(sel);
            matchesSelection = m.hasMatch() && m.capturedLength() == sel.size();
        }
        if (matchesSelection) {
            cur.beginEditBlock();
            if (useRegex) {
                const QString sel = cur.selectedText();
                const QRegularExpressionMatch m = re.match(sel);
                cur.insertText(m.hasMatch()
                                   ? TextFindBar::expandRegexReplacement(replacement, m)
                                   : replacement);
            } else {
                cur.insertText(replacement);
            }
            cur.endEditBlock();
            target->setTextCursor(cur);
            replaced = 1;
        }
        runFind(false);
    } else {
        for (TextPreviewEdit* target : targets) {
            const QVector<FindMatchHit> hits = collectPaneMatches(target, target == rightPreview_, re);
            if (hits.isEmpty()) continue;
            QTextCursor editCur(target->document());
            editCur.beginEditBlock();
            for (int i = hits.size() - 1; i >= 0; --i) {
                const FindMatchHit& h = hits.at(i);
                editCur.setPosition(h.start);
                editCur.setPosition(h.end, QTextCursor::KeepAnchor);
                if (useRegex) {
                    const QString sel = editCur.selectedText();
                    const QRegularExpressionMatch m = re.match(sel);
                    editCur.insertText(m.hasMatch()
                                           ? TextFindBar::expandRegexReplacement(replacement, m)
                                           : replacement);
                } else {
                    editCur.insertText(replacement);
                }
                ++replaced;
            }
            editCur.endEditBlock();
        }
    }

    if (replaced > 0) {
        setInlineDirty();
        scheduleInlineRecompare();
        findBar_->setStatusText(text("已替换 %1 处").arg(replaced));
    } else if (replaceAll) {
        findBar_->setStatusText(text("未找到匹配项"));
    }
}
