#include "textcomparedialog_internal.h"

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
        setDropStatus(text("当前处于文本编辑模式，不能替换输入。请保存或放弃编辑，或在新会话中打开文件。"));
        return;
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
    s.options.orphansImportant = state.value(QStringLiteral("textOrphansImportant")).toBool(true);
    s.options.hideMinor = state.value(QStringLiteral("textHideMinor")).toBool(true);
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
    if (!restoreSessionState(s, error)) return false;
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
                QString out = cur.selectedText();
                out.replace(re, replacement);
                cur.insertText(out);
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
                    QString out = editCur.selectedText();
                    out.replace(re, replacement);
                    editCur.insertText(out);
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

void TextCompareDialog::saveInlineWithFormat(bool rightSide)
{
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }
    textedit::TextDocumentSnapshot* snapshot = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");

    QDialog dlg(this);
    dlg.setWindowTitle(text("保存%1文本（编码与换行格式）").arg(sideName));
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout;
    auto* pathEdit = new QLineEdit(snapshot->path, &dlg);
    auto* browseBtn = new QPushButton(text("浏览..."), &dlg);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn);
    connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, pathEdit, sideName]() {
        const QString p = QFileDialog::getSaveFileName(
            &dlg, text("选择%1保存路径").arg(sideName), pathEdit->text());
        if (!p.isEmpty()) pathEdit->setText(p);
    });

    auto* encCombo = new QComboBox(&dlg);
    encCombo->addItem(text("UTF-8（无 BOM）"), static_cast<int>(textcodec::Encoding::Utf8));
    encCombo->addItem(text("UTF-8（带 BOM）"), static_cast<int>(textcodec::Encoding::Utf8Bom));
    encCombo->addItem(text("UTF-16 LE"), static_cast<int>(textcodec::Encoding::Utf16Le));
    encCombo->addItem(text("UTF-16 BE"), static_cast<int>(textcodec::Encoding::Utf16Be));
    encCombo->addItem(text("GB18030"), static_cast<int>(textcodec::Encoding::Gb18030));
    const int curEncIdx = encCombo->findData(static_cast<int>(snapshot->encoding));
    if (curEncIdx >= 0) encCombo->setCurrentIndex(curEncIdx);

    auto* eolCombo = new QComboBox(&dlg);
    eolCombo->addItem(text("CRLF (Windows \\r\\n)"), QByteArray("\r\n"));
    eolCombo->addItem(text("LF (Unix \\n)"), QByteArray("\n"));
    eolCombo->setCurrentIndex(snapshot->lineEnding == "\n" ? 1 : 0);

    form->addRow(text("目标文件"), pathRow);
    form->addRow(text("字符编码"), encCombo);
    form->addRow(text("换行格式"), eolCombo);
    lay->addLayout(form);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(text("保存"), &dlg);
    auto* cancelBtn = new QPushButton(text("取消"), &dlg);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted) return;
    const QString targetPath = pathEdit->text().trimmed();
    if (targetPath.isEmpty()) return;

    const auto chosenEnc = static_cast<textcodec::Encoding>(encCombo->currentData().toInt());
    snapshot->encoding = chosenEnc;
    snapshot->hasBom = (chosenEnc == textcodec::Encoding::Utf8Bom
                        || chosenEnc == textcodec::Encoding::Utf16Le
                        || chosenEnc == textcodec::Encoding::Utf16Be);
    snapshot->utf8Bom = (chosenEnc == textcodec::Encoding::Utf8Bom);
    snapshot->lineEnding = eolCombo->currentData().toByteArray();

    if (!saveInlineTo(rightSide, targetPath)) {
        QMessageBox::critical(this, text("保存失败"), statusLabel_->text());
    }
}

void TextCompareDialog::goToLinePrompt()
{
    TextPreviewEdit* target = focusedPreview();
    if (!target) target = leftPreview_;
    const int maxLines = qMax(1, target->document()->blockCount());
    const int curLine = qBound(1, target->textCursor().blockNumber() + 1, maxLines);
    bool ok = false;
    const int chosen = QInputDialog::getInt(
        this, text("跳转到行"),
        text("请输入目标行号（1 – %1）：").arg(maxLines),
        curLine, 1, maxLines, 1, &ok);
    if (!ok) return;
    const QTextBlock block = target->document()->findBlockByNumber(chosen - 1);
    if (block.isValid()) {
        QTextCursor c(block);
        target->setTextCursor(c);
        target->centerCursor();
        TextPreviewEdit* peer = (target == leftPreview_) ? rightPreview_ : leftPreview_;
        const QTextBlock peerBlock = peer->document()->findBlockByNumber(
            qBound(0, chosen - 1, qMax(0, peer->document()->blockCount() - 1)));
        if (peerBlock.isValid()) {
            peer->setTextCursor(QTextCursor(peerBlock));
            peer->centerCursor();
        }
    }
}

void TextCompareDialog::updateCopyActions()
{
    const QPair<int, int> section = currentDifferenceSection();
    const bool hasSection = section.first >= 0 && section.second > 0;
    const bool enabled = hasSection && comparisonAvailable_ && previewDocumentsLoaded_
        && !maxDifferencesReached_ && !isComparisonRunning();
    QString reason;
    if (!hasSection) {
        reason = text("选择一处差异后复制当前连续差异段");
    } else if (maxDifferencesReached_) {
        reason = text("当前结果只保留了部分差异，不能安全复制差异段");
    } else if (!previewDocumentsLoaded_) {
        reason = text("当前文本未建立完整预览，不能安全复制差异段");
    } else if (inlineEditing_) {
        reason = text("当前连续差异段包含 %1 行；单击即可就地采纳（Ctrl+Z 撤销）").arg(section.second);
    } else {
        reason = text("当前连续差异段包含 %1 行；在有界编辑器中检查并保存").arg(section.second);
    }
    copyButton_->setEnabled(enabled);
    copyButton_->setToolTip(reason);
    copyButton_->setAccessibleDescription(reason);
    copyToRightAction_->setEnabled(enabled);
    copyToRightAction_->setToolTip(reason);
    copyToLeftAction_->setEnabled(enabled);
    copyToLeftAction_->setToolTip(reason);

    QVector<TextPreviewEdit::CopyMarker> leftMarkers;
    QVector<TextPreviewEdit::CopyMarker> rightMarkers;
    if (comparisonAvailable_ && previewDocumentsLoaded_) {
        int row = 0;
        while (row < differences_.size()) {
            int last = row;
            while (last + 1 < differences_.size()
                   && differenceBlockA_.value(last + 1, -1) == differenceBlockA_.value(last, -1) + 1
                   && differenceBlockB_.value(last + 1, -1) == differenceBlockB_.value(last, -1) + 1) {
                ++last;
            }
            const int sectionLength = last - row + 1;
            const QString markerReason = maxDifferencesReached_
                ? text("当前结果只保留了部分差异，不能安全复制差异段")
                : (inlineEditing_
                       ? text("此连续差异段包含 %1 行；单击即可就地采纳").arg(sectionLength)
                       : text("此连续差异段包含 %1 行；在有界编辑器中检查并保存").arg(sectionLength));
            const bool markerEnabled = !maxDifferencesReached_ && !isComparisonRunning();
            leftMarkers.append({differenceBlockA_.value(row, -1), row, markerEnabled,
                                text("将此差异段复制到右侧。") + markerReason});
            rightMarkers.append({differenceBlockB_.value(row, -1), row, markerEnabled,
                                 text("将此差异段复制到左侧。") + markerReason});
            row = last + 1;
        }
    }
    leftPreview_->setCopyActions(leftMarkers);
    rightPreview_->setCopyActions(rightMarkers);
    gutter_->setCopyEnabled(comparisonAvailable_ && previewDocumentsLoaded_
                            && !maxDifferencesReached_ && !isComparisonRunning());
}

void TextCompareDialog::startCompare()
{
    if (isComparisonRunning()) {
        return;
    }
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    if (inlineEditing_) {
        recompareInlineText();
        return;
    }
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个文本文件。"));
        return;
    }

    maybeClearAlignForCompare();
    rememberCurrentPaths();

    const textcompare::TextCompareOptions options = currentOptions();
    advancedButton_->setChecked(false);
    advancedWidget_->hide();
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    leftMetadataLabel_->setText(fileMetadataText(leftPath));
    rightMetadataLabel_->setText(fileMetadataText(rightPath));
    encodingLabel_->setText(encodingCapsuleText(leftPath, rightPath));
    comparedOptions_ = options;
    differencesFound_ = 0;
    maxDifferencesReached_ = false;
    model_->setRows({});
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    overviewUsesPreviewLines_ = false;
    overview_->clearDifferences();
    overview_->setProperty("textOverviewLineBased", false);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(quint64(0)));
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = false;
    currentDifference_ = -1;
    differenceListButton_->setChecked(false);
    showDifferencePreview(-1);
    progressBar_->setValue(0);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusIconLabel_->setToolTip(QString());
    statusIconLabel_->setAccessibleDescription(QString());
    statusLabel_->setText(text("正在流式比较文本..."));
    differencePositionLabel_->setText(text("正在比较"));
    comparisonStateLabel_->setText(text("扫描中"));
    editModeLabel_->setText(text("只读"));
    loadTimeLabel_->setText(text("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    setRunning(true);

    compareTimer_.start();
    texttask::TextTaskRequest request;
    request.taskId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.sessionId = taskSessionId_.isEmpty()
        ? QStringLiteral("standalone-text-session") : taskSessionId_;
    request.generation = ++taskGeneration_;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options = options;
    currentTaskSessionId_ = request.sessionId;
    currentTaskId_ = request.taskId;
    activeTaskRequest_ = request;
    taskResultHandled_ = false;
    updateTaskState(comparetask::TaskState::Created);

    auto resultBox = std::make_shared<texttask::TextTaskResult>();
    resultBox->taskId = request.taskId;
    resultBox->sessionId = request.sessionId;
    resultBox->generation = request.generation;
    compareTaskHost_->start(
        [this, request, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = texttask::executeTask(
                request,
                canceled,
                [this, request](comparetask::TaskState state) {
                    if (state != comparetask::TaskState::Queued
                        && state != comparetask::TaskState::Running) {
                        return;
                    }
                    QMetaObject::invokeMethod(
                        this,
                        [this, request, state]() {
                            handleTaskState(request.taskId, request.sessionId, request.generation,
                                            state);
                        },
                        Qt::QueuedConnection);
                },
                [this, request, &canceled](const textcompare::TextProgress& progress) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, request, progress]() {
                            handleTaskProgress(request.taskId, request.sessionId,
                                               request.generation, progress);
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->comparison.ok;
            out.canceled = resultBox->comparison.canceled;
            out.error = resultBox->comparison.error;
            return out;
        },
        [this, request, resultBox](const comparetask::AsyncTaskOutcome&) {
            handleTaskState(request.taskId, request.sessionId, request.generation,
                            resultBox->taskSummary.state);
            handleTaskResult(*resultBox);
            if (!taskResultHandled_ && taskState_ == comparetask::TaskState::CancelRequested) {
                taskResultHandled_ = true;
                updateTaskState(comparetask::TaskState::Canceled);
                comparisonCanceled();
            }
            setRunning(false);
        });
}

void TextCompareDialog::handleTaskState(const QString& taskId,
                                        const QString& sessionId,
                                        quint64 generation,
                                        comparetask::TaskState state)
{
    if (taskResultHandled_ || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    if (taskState_ == comparetask::TaskState::CancelRequested
        && (state == comparetask::TaskState::Queued || state == comparetask::TaskState::Running)) {
        return;
    }
    updateTaskState(state);
}

void TextCompareDialog::handleTaskProgress(const QString& taskId,
                                           const QString& sessionId,
                                           quint64 generation,
                                           const textcompare::TextProgress& progress)
{
    if (taskResultHandled_ || taskState_ == comparetask::TaskState::CancelRequested
        || taskId != currentTaskId_
        || sessionId != currentTaskSessionId_
        || generation != taskGeneration_) {
        return;
    }
    updateProgress(progress);
}

void TextCompareDialog::cancelCompare()
{
    requestCancel();
}

void TextCompareDialog::requestCancel()
{
    if (alignController_) alignController_->cancelAsyncRecompare();
    if (!isComparisonRunning()) {
        return;
    }
    if (taskState_ == comparetask::TaskState::Completed
        || taskState_ == comparetask::TaskState::Failed
        || taskState_ == comparetask::TaskState::Canceled) {
        return;
    }
    compareTaskHost_->requestCancel();
    updateTaskState(comparetask::TaskState::CancelRequested);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消文本比较..."));
}

void TextCompareDialog::updateTaskState(comparetask::TaskState state)
{
    if (taskState_ == state && state != comparetask::TaskState::Created) {
        return;
    }
    taskState_ = state;
    emit taskStateChanged(currentTaskId_,
                          currentTaskSessionId_,
                          taskGeneration_,
                          state);
}

void TextCompareDialog::updateProgress(const textcompare::TextProgress& progress)
{
    const quint64 total = progress.sizeA + progress.sizeB;
    const quint64 completed = progress.bytesReadA + progress.bytesReadB;
    progressBar_->setValue(total == 0
                               ? 1000
                               : static_cast<int>((completed * 1000ull) / total));
    statusLabel_->setText(text("已读取 %1 / %2 字节，发现 %3 处差异")
                              .arg(completed)
                              .arg(total)
                              .arg(progress.differencesFound));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::handleTaskResult(const texttask::TextTaskResult& taskResult)
{
    if (taskResultHandled_) {
        return;
    }
    if (currentTaskId_.isEmpty() || taskResult.taskId != currentTaskId_) {
        return;
    }
    if (taskResult.sessionId != currentTaskSessionId_) {
        return;
    }
    if (taskResult.generation != taskGeneration_) {
        return;
    }
    taskResultHandled_ = true;
    if (taskState_ == comparetask::TaskState::CancelRequested
        && taskResult.taskSummary.state != comparetask::TaskState::Canceled) {
        updateTaskState(comparetask::TaskState::Canceled);
        comparisonCanceled();
        return;
    }
    updateTaskState(taskResult.taskSummary.state);
    const textcompare::TextCompareResult& result = taskResult.comparison;
    if (result.canceled) {
        comparisonCanceled();
    } else if (!result.ok) {
        const QString error = result.error.isEmpty()
            ? taskResult.taskSummary.error : result.error;
        comparisonFailed(error.isEmpty() ? QStringLiteral("任务失败") : error);
    } else {
        comparisonCompleted(result.equal,
                            result.maxDifferencesReached,
                            result.progress.differencesFound,
                            result.differences);
        if (!result.notice.isEmpty()) {
            const QString tip = statusLabel_->toolTip().isEmpty()
                ? result.notice
                : (statusLabel_->toolTip() + QLatin1String("\n") + result.notice);
            statusLabel_->setToolTip(tip);
            comparisonStateLabel_->setText(comparisonStateLabel_->text() + text(" · ") + result.notice);
            comparisonStateLabel_->setToolTip(tip);
        }
    }
}

void TextCompareDialog::comparisonCompleted(
    bool equal,
    bool maxDifferencesReached,
    quint64 differencesFound,
    const QVector<textcompare::TextDifference>& differences)
{
    updateTaskState(comparetask::TaskState::Completed);
    differencesFound_ = differencesFound;
    maxDifferencesReached_ = maxDifferencesReached;
    comparisonAvailable_ = true;
    model_->setRows(differences);
    previewDocumentsLoaded_ = loadPreviewDocuments();
    QVector<bincompare::DifferenceRange> overviewRanges;
    overviewRanges.reserve(differences_.size());
    const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
    const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    overviewUsesPreviewLines_ = previewDocumentsLoaded_;
    quint64 overviewUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    if (overviewUsesPreviewLines_) {
        overviewUnits = static_cast<quint64>((std::max)(
            leftPreview_->document()->blockCount(),
            rightPreview_->document()->blockCount()));
    }
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        bincompare::DifferenceRange range;
        if (overviewUsesPreviewLines_) {
            const int block = differenceBlockA_.value(i, -1) >= 0
                ? differenceBlockA_.at(i)
                : differenceBlockB_.value(i, -1);
            const quint64 logicalLine = block >= 0 ? static_cast<quint64>(block) : 0;
            range.offsetA = logicalLine;
            range.offsetB = logicalLine;
            range.lengthA = 1;
            range.lengthB = 1;
            range.length = 1;
        } else {
            range.offsetA = difference.lineA != 0 ? difference.offsetA : difference.offsetB;
            range.offsetB = difference.lineB != 0 ? difference.offsetB : difference.offsetA;
            range.lengthA = static_cast<quint64>(difference.textA.toUtf8().size());
            range.lengthB = static_cast<quint64>(difference.textB.toUtf8().size());
            range.length = (std::max)(quint64(1), (std::max)(range.lengthA, range.lengthB));
        }
        overviewRanges.append(range);
    }
    overview_->setProperty("textOverviewLineBased", overviewUsesPreviewLines_);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(overviewUnits));
    overview_->setDifferences(overviewRanges, bincompare::CompareOptions(), overviewUnits);
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    applyPreviewFilter(previewFilter_);
    progressBar_->setValue(maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences
                               ? progressBar_->value()
                               : 1000);
    const int sectionCount = differenceSectionCount(
        differences_, differenceBlockA_, differenceBlockB_);
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    editModeLabel_->setText(text("只读"));
    if (equal) {
        statusIconLabel_->hide();
        statusIconLabel_->clear();
        statusLabel_->setText(text("0 个差异段"));
        comparisonStateLabel_->setText(text("相同"));
        statusLabel_->setToolTip(text("比较结论：左右文本内容相同。"));
    } else if (maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("扫描提前停止"));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。扫描提前停止，至少发现并保留前 %1 处；后续内容尚未扫描。")
                                     .arg(differences.size()));
    } else if (maxDifferencesReached) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("差异 · 显示前 %1").arg(differences.size()));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。已完整扫描，共发现 %1 处；当前保留前 %2 处，可在高级规则中调整上限或导出当前结果。")
                                     .arg(differencesFound)
                                     .arg(differences.size()));
    } else {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        int minorCount = 0;
        for (const textcompare::TextDifference& d : differences) {
            if (d.minor) ++minorCount;
        }
        const int importantCount = differences.size() - minorCount;
        statusLabel_->setText(text("%1 个差异段").arg(sectionCount));
        if (minorCount > 0) {
            comparisonStateLabel_->setText(
                importantCount == 0 ? text("仅次要差异") : text("差异"));
            statusLabel_->setToolTip(
                text("比较结论：共发现 %1 处差异（重要 %2 处，不重要 %3 处）；点击工具栏“次要”可一键忽略或显示不重要差异。")
                    .arg(differencesFound).arg(importantCount).arg(minorCount));
        } else {
            comparisonStateLabel_->setText(text("差异"));
            statusLabel_->setToolTip(text("比较结论：左右文本存在差异，共发现 %1 处；F7/F8 可定位上一差异区段或下一差异区段。")
                                         .arg(differencesFound));
        }
    }
    statusIconLabel_->setToolTip(statusLabel_->toolTip());
    statusIconLabel_->setAccessibleDescription(statusLabel_->toolTip());
    statusLabel_->setAccessibleDescription(statusLabel_->toolTip());
    for (QLabel* label : {comparisonStateLabel_, editModeLabel_, loadTimeLabel_}) {
        label->setToolTip(statusLabel_->toolTip());
        label->setAccessibleDescription(statusLabel_->toolTip());
    }
}

void TextCompareDialog::comparisonCanceled()
{
    updateTaskState(comparetask::TaskState::Canceled);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较已取消。"));
    comparisonStateLabel_->setText(text("已取消"));
    differencePositionLabel_->setText(text("已取消"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::comparisonFailed(const QString& error)
{
    updateTaskState(comparetask::TaskState::Failed);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较失败：") + error);
    comparisonStateLabel_->setText(text("失败"));
    differencePositionLabel_->setText(text("比较失败"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void TextCompareDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (!event) return;
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->rehighlight();
        if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->rehighlight();
    }
}

void TextCompareDialog::exportReport()
{
    if (!comparisonAvailable_) {
        return;
    }
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(this,
                                                      text("导出文本比较报告"),
                                                      text("text-comparison.html"),
                                                      text("HTML 差异报告 (*.html *.htm);;CSV 文件 (*.csv)"),
                                                      &selectedFilter);
    if (path.isEmpty()) {
        return;
    }
    const bool isCsv = path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive);
    const bool isHtml = !isCsv && (path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML")));
    QString error;
    const bool saved = isHtml
        ? textcompare::saveTextReportHtml(path,
                                          comparedLeftPath_,
                                          comparedRightPath_,
                                          comparedOptions_,
                                          differencesFound_,
                                          maxDifferencesReached_,
                                          differences_,
                                          &error)
        : textcompare::saveTextReportCsv(path,
                                         comparedLeftPath_,
                                         comparedRightPath_,
                                         comparedOptions_,
                                         differencesFound_,
                                         maxDifferencesReached_,
                                         differences_,
                                         &error);
    if (!saved) {
        QMessageBox::critical(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("文本比较报告已导出：") + path);
}

bool TextCompareDialog::canPrint() const
{
    return !isComparisonRunning() && comparisonAvailable_;
}

bool TextCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文本比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再进行打印预览。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    printbus::preview(this, job);
}

void TextCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再导出 PDF。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("文本比较 PDF 已保存：") + savedPath);
    }
}

void TextCompareDialog::openSelectedOffset(int row, int column)
{
    Q_UNUSED(column);
    if (row < 0 || row >= differences_.size()) {
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    quint64 offsetA = difference.offsetA;
    quint64 offsetB = difference.offsetB;
    const bool hasA = difference.lineA != 0;
    const bool hasB = difference.lineB != 0;
    if (!hasA) {
        offsetA = offsetB;
    }
    if (!hasB) {
        offsetB = offsetA;
    }
    emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, offsetA, offsetB);
}

void TextCompareDialog::setRunning(bool running)
{
    const bool wasRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    const bool configurationEnabled = !running && !inlineEditing_;
    leftEdit_->setEnabled(configurationEnabled);
    rightEdit_->setEnabled(configurationEnabled);
    leftButton_->setEnabled(configurationEnabled);
    rightButton_->setEnabled(configurationEnabled);
    ignoreWhitespaceCheck_->setEnabled(!running);
    ignoreLeadWsCheck_->setEnabled(!running);
    ignoreInnerWsCheck_->setEnabled(!running);
    ignoreTrailWsCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    compareEolCheck_->setEnabled(!running);
    ignoreCommentsCheck_->setEnabled(!running);
    orphansImportantCheck_->setEnabled(!running);
    ignoreRegexEdit_->setEnabled(!running);
    replacementRulesEdit_->setEnabled(!running);
    detectMovedCheck_->setEnabled(!running);
    structuredFormatCombo_->setEnabled(!running);
    const bool canExportNorm = !running && activeStructuredFormat_ != textcompare::StructuredFormat::None
        && (!normalizedLeftText_.isEmpty() || !normalizedRightText_.isEmpty());
    if (exportNormalizedButton_) exportNormalizedButton_->setEnabled(canExportNorm);
    if (exportNormalizedAction_) exportNormalizedAction_->setEnabled(canExportNorm);
    minorDifferencesButton_->setEnabled(!running);
    const auto alignMode = static_cast<textcompare::AlignMode>(
        alignModeCombo_->currentData().toInt());
    alignModeCombo_->setEnabled(!running);
    skewSpin_->setEnabled(!running && alignMode != textcompare::AlignMode::Unaligned);
    closenessCheck_->setEnabled(!running && alignMode == textcompare::AlignMode::Standard);
    neverAlignCheck_->setEnabled(!running);
    maxDifferencesSpin_->setEnabled(!running);
    stopAtMaxCheck_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapAction_->setEnabled(!running);
    if (pasteLeftAction_) pasteLeftAction_->setEnabled(!running);
    if (pasteRightAction_) pasteRightAction_->setEnabled(!running);
    if (compareClipAction_) compareClipAction_->setEnabled(!running);
    recompareAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    exportButton_->setEnabled(!running && comparisonAvailable_);
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    editButton_->setEnabled(!running);
    previousSectionAction_->setEnabled(!running && !differences_.isEmpty());
    nextSectionAction_->setEnabled(!running && !differences_.isEmpty());
    previousDifferenceAction_->setEnabled(!running && !differences_.isEmpty());
    nextDifferenceAction_->setEnabled(!running && !differences_.isEmpty());
    differenceListButton_->setEnabled(!running && comparisonAvailable_ && !differences_.isEmpty());
    for (QAction* action : filterActions_) {
        action->setEnabled(!running && comparisonAvailable_);
    }
    overview_->setEnabled(!running && comparisonAvailable_ && !differences_.isEmpty());
    progressBar_->setVisible(running);
    setInlineDirty();
    updateCopyActions();
    syncBookmarks();
    syncAlign();
    syncV63RunningState(running);
    const bool isRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    if (wasRecompareEnabled != isRecompareEnabled) {
        emit recompareAvailabilityChanged();
    }
}

