#include "textcomparedialog_internal.h"

using namespace textcomparedialog_detail;

bool TextCompareDialog::hasUnsavedChanges() const
{
    return hasInlineChanges()
        || (structuredTreePanel_
            && (structuredTreePanel_->hasDirtySide(false)
                || structuredTreePanel_->hasDirtySide(true)));
}

QVector<QPair<int, quint64> > TextCompareDialog::textBookmarks() const
{
    QVector<QPair<int, quint64> > result;
    for (auto bookmark = textBookmarks_.cbegin();
         bookmark != textBookmarks_.cend(); ++bookmark) {
        result.append(qMakePair(bookmark.key(), bookmark.value()));
    }
    return result;
}

void TextCompareDialog::setTextBookmarks(
    const QVector<QPair<int, quint64> >& bookmarks)
{
    QMap<int, quint64> validated;
    for (const QPair<int, quint64>& bookmark : bookmarks) {
        if (bookmark.first < 0 || bookmark.first > 9 || bookmark.second == 0
            || validated.contains(bookmark.first)
            || validated.values().contains(bookmark.second)) {
            continue;
        }
        validated.insert(bookmark.first, bookmark.second);
    }
    if (textBookmarks_ == validated) {
        return;
    }
    textBookmarks_ = validated;
    markBookmarks();
    syncBookmarks();
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

quint64 TextCompareDialog::currentBookmarkLine() const
{
    if (!previewDocumentsLoaded_) {
        return 0;
    }
    TextPreviewEdit* preview = focusedPreview();
    if (!preview) preview = leftPreview_;
    const int blockNumber = preview->textCursor().blockNumber();
    if (blockNumber < 0) return 0;
    const quint64 line = preview->sourceLineAt(blockNumber);
    if (line > 0) return line;
    TextPreviewEdit* peer = (preview == leftPreview_) ? rightPreview_ : leftPreview_;
    return peer->sourceLineAt(blockNumber);
}

void TextCompareDialog::toggleTextBookmark(int number)
{
    if (number < 0 || number > 9) {
        statusLabel_->setText(text("文本书签编号必须在 0 到 9 之间。"));
        return;
    }
    const quint64 line = currentBookmarkLine();
    if (line == 0) {
        statusLabel_->setText(text("当前没有可添加文本书签的比较行。"));
        return;
    }

    if (textBookmarks_.value(number, 0) == line) {
        textBookmarks_.remove(number);
        statusLabel_->setText(text("已删除文本书签 %1（第 %2 行）。")
                                  .arg(number).arg(line));
    } else {
        int existingNumber = -1;
        for (auto bookmark = textBookmarks_.cbegin();
             bookmark != textBookmarks_.cend(); ++bookmark) {
            if (bookmark.value() == line) {
                existingNumber = bookmark.key();
                break;
            }
        }
        if (existingNumber >= 0) {
            textBookmarks_.remove(existingNumber);
        }
        textBookmarks_.insert(number, line);
        statusLabel_->setText(text("已添加文本书签 %1：第 %2 行。")
                                  .arg(number).arg(line));
    }
    markBookmarks();
    syncBookmarks();
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

void TextCompareDialog::goToBookmark(int number)
{
    if (!textBookmarks_.contains(number)) {
        statusLabel_->setText(text("文本书签 %1 不存在。").arg(number));
        return;
    }
    if (previewFilter_ != 0) {
        applyPreviewFilter(0);
    }

    const quint64 line = textBookmarks_.value(number);
    TextPreviewEdit* primary = focusedPreview();
    if (!primary) primary = leftPreview_;
    TextPreviewEdit* peer = (primary == leftPreview_) ? rightPreview_ : leftPreview_;
    int targetBlock = primary->blockForSourceLine(line);
    if (targetBlock < 0) targetBlock = peer->blockForSourceLine(line);
    bool positioned = false;
    if (targetBlock >= 0) {
        for (TextPreviewEdit* preview : {primary, peer}) {
            const int blk = qBound(0, targetBlock, qMax(0, preview->document()->blockCount() - 1));
            const QTextBlock block = preview->document()->findBlockByNumber(blk);
            if (!block.isValid()) continue;
            preview->setTextCursor(QTextCursor(block));
            preview->centerCursor();
            positioned = true;
        }
    }
    if (!positioned) {
        statusLabel_->setText(text("文本书签 %1 的第 %2 行已超出当前文本范围。")
                                  .arg(number).arg(line));
        return;
    }
    statusLabel_->setText(text("文本书签 %1：第 %2 行。")
                              .arg(number).arg(line));
    syncBookmarks();
}

void TextCompareDialog::clearTextBookmarks(bool showStatus)
{
    if (textBookmarks_.isEmpty()) {
        return;
    }
    textBookmarks_.clear();
    markBookmarks();
    syncBookmarks();
    if (showStatus) {
        statusLabel_->setText(text("已清空全部文本书签。"));
    }
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

void TextCompareDialog::syncBookmarks()
{
    const bool idle = !isComparisonRunning();
    const bool canToggle = idle && currentBookmarkLine() != 0;
    for (int number = 0; number < toggleBookmarkActions_.size(); ++number) {
        toggleBookmarkActions_.at(number)->setEnabled(canToggle);
    }
    for (int number = 0; number < goToBookmarkActions_.size(); ++number) {
        goToBookmarkActions_.at(number)->setEnabled(
            idle && textBookmarks_.contains(number));
    }
    clearBookmarksAction_->setEnabled(idle && !textBookmarks_.isEmpty());
    if (nextBookmarkAction_) nextBookmarkAction_->setEnabled(idle && !textBookmarks_.isEmpty());
    if (prevBookmarkAction_) prevBookmarkAction_->setEnabled(idle && !textBookmarks_.isEmpty());
}

void TextCompareDialog::markBookmarks()
{
    leftPreview_->setBookmarks(textBookmarks_);
    rightPreview_->setBookmarks(textBookmarks_);
}

int TextCompareDialog::manualAlignmentCount() const
{
    return manualAlignments_.size();
}

TextPreviewEdit* TextCompareDialog::focusedPreview() const
{
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) {
        return rightPreview_;
    }
    if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) {
        return leftPreview_;
    }
    const bool leftSelected = leftPreview_->textCursor().hasSelection();
    const bool rightSelected = rightPreview_->textCursor().hasSelection();
    if (leftSelected != rightSelected) {
        return leftSelected ? leftPreview_ : rightPreview_;
    }
    return lastFocusedRight_ ? rightPreview_ : leftPreview_;
}

QPair<quint64, quint64> TextCompareDialog::selectedRange(
    TextPreviewEdit* preview) const
{
    if (!preview || !previewDocumentsLoaded_) return qMakePair(quint64(0), quint64(0));
    const QTextCursor cursor = preview->textCursor();
    const int firstPosition = cursor.selectionStart();
    const int lastPosition = cursor.selectionEnd() > firstPosition
        ? cursor.selectionEnd() - 1 : firstPosition;
    QTextBlock block = preview->document()->findBlock(firstPosition);
    const QTextBlock lastBlock = preview->document()->findBlock(lastPosition);
    if (!block.isValid() || !lastBlock.isValid()) {
        return qMakePair(quint64(0), quint64(0));
    }

    quint64 firstLine = 0;
    quint64 previousLine = 0;
    while (block.isValid()) {
        const quint64 sourceLine = preview->sourceLineAt(block.blockNumber());
        if (sourceLine == 0 || (previousLine != 0 && sourceLine != previousLine + 1)) {
            return qMakePair(quint64(0), quint64(0));
        }
        if (firstLine == 0) firstLine = sourceLine;
        previousLine = sourceLine;
        if (block == lastBlock) break;
        block = block.next();
    }
    return qMakePair(firstLine, previousLine);
}

void TextCompareDialog::beginManualAlignment()
{
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || hasInlineChanges() || isComparisonRunning()) {
        statusLabel_->setText(text("当前存在未保存编辑或尚未完成比较，无法进行手工对齐。"));
        return;
    }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    TextPreviewEdit* source = focusedPreview();
    const QPair<quint64, quint64> range = selectedRange(source);
    if (range.first == 0) {
        statusLabel_->setText(text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。"));
        return;
    }
    pendingManualAlignmentRange_ = range;
    pendingAlignLeft_ = source == leftPreview_;
    manualAlignmentPending_ = true;
    setProperty("textManualAlignmentPending", true);
    statusLabel_->setText(text("已选择%1第 %2–%3 行；请单击%4目标行完成手工对齐。")
                              .arg(pendingAlignLeft_ ? text("左侧") : text("右侧"))
                              .arg(range.first).arg(range.second)
                              .arg(pendingAlignLeft_ ? text("右侧") : text("左侧")));
    syncAlign();
}

bool TextCompareDialog::completeManualAlignment(bool targetIsLeft, quint64 targetLine)
{
    if (!manualAlignmentPending_) return false;
    if (targetIsLeft == pendingAlignLeft_) {
        statusLabel_->setText(text("手工对齐目标必须位于另一侧；请单击另一侧实际源文件行。"));
        return true;
    }
    if (targetLine == 0) {
        statusLabel_->setText(text("对齐占位行不能作为手工对齐目标，请选择实际源文件行。"));
        return true;
    }

    const quint64 selectedCount = pendingManualAlignmentRange_.second
        - pendingManualAlignmentRange_.first + 1;
    TextPreviewEdit* target = targetIsLeft ? leftPreview_ : rightPreview_;
    const quint64 targetMaximum = target->maximumSourceLine();
    if (targetLine > targetMaximum) {
        statusLabel_->setText(text("手工对齐目标行已超出当前文本范围。"));
        return true;
    }

    TextManualAlignment alignment;
    alignment.kind = TextManualAlignment::AlignLines;
    if (pendingAlignLeft_) {
        alignment.firstLineA = pendingManualAlignmentRange_.first;
        alignment.lastLineA = pendingManualAlignmentRange_.second;
        alignment.firstLineB = targetLine;
        alignment.lastLineB = (std::min)(targetMaximum,
            targetLine + selectedCount - 1);
    } else {
        alignment.firstLineB = pendingManualAlignmentRange_.first;
        alignment.lastLineB = pendingManualAlignmentRange_.second;
        alignment.firstLineA = targetLine;
        alignment.lastLineA = (std::min)(targetMaximum,
            targetLine + selectedCount - 1);
    }
    if (manualAlignmentConflicts(alignment)) {
        statusLabel_->setText(text("新的手工对齐与现有规则交叉或重叠；请先撤销或清除冲突规则。"));
        return true;
    }

    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(alignment);
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已手工对齐：左侧第 %1–%2 行 ↔ 右侧第 %3–%4 行；文件内容未修改。")
                              .arg(alignment.firstLineA).arg(alignment.lastLineA)
                              .arg(alignment.firstLineB).arg(alignment.lastLineB));
    return true;
}

void TextCompareDialog::isolateSelectedLines()
{
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || hasInlineChanges() || isComparisonRunning()) {
        statusLabel_->setText(text("当前存在未保存编辑或尚未完成比较，无法隔离选中行。"));
        return;
    }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    TextPreviewEdit* preview = focusedPreview();
    const QPair<quint64, quint64> range = selectedRange(preview);
    if (range.first == 0) {
        statusLabel_->setText(text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。"));
        return;
    }

    TextManualAlignment alignment;
    if (preview == leftPreview_) {
        alignment.kind = TextManualAlignment::IsolateLeftLines;
        alignment.firstLineA = range.first;
        alignment.lastLineA = range.second;
    } else {
        alignment.kind = TextManualAlignment::IsolateRightLines;
        alignment.firstLineB = range.first;
        alignment.lastLineB = range.second;
    }
    if (manualAlignmentConflicts(alignment)) {
        statusLabel_->setText(text("选中行与现有手工对齐规则重叠；请先撤销或清除冲突规则。"));
        return;
    }

    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(alignment);
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已隔离%1第 %2–%3 行；文件内容未修改。")
                              .arg(preview == leftPreview_ ? text("左侧") : text("右侧"))
                              .arg(range.first).arg(range.second));
}

void TextCompareDialog::undoManualAlignment()
{
    if (manualAlignmentUndo_.isEmpty()) return;
    manualAlignmentRedo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentUndo_.takeLast();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已撤销上一次手工对齐显示调整。"));
}

void TextCompareDialog::redoManualAlignment()
{
    if (manualAlignmentRedo_.isEmpty()) return;
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentRedo_.takeLast();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已重做手工对齐显示调整。"));
}

void TextCompareDialog::clearAlignAll()
{
    if (manualAlignments_.isEmpty()) {
        manualAlignmentPending_ = false;
        setProperty("textManualAlignmentPending", false);
        syncAlign();
        return;
    }
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.clear();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已清空全部手工对齐；文件内容未修改。"));
}

void TextCompareDialog::clearAlign()
{
    manualAlignments_.clear();
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    pendingManualAlignmentRange_ = qMakePair(quint64(0), quint64(0));
    setProperty("textManualAlignmentCount", 0);
    setProperty("textManualAlignmentPending", false);
    markAlign();
    syncAlign();
}

bool TextCompareDialog::manualAlignmentConflicts(
    const TextManualAlignment& alignment) const
{
    const auto overlaps = [](quint64 firstA, quint64 lastA,
                             quint64 firstB, quint64 lastB) {
        return firstA != 0 && firstB != 0
            && firstA <= lastB && firstB <= lastA;
    };
    for (const TextManualAlignment& existing : manualAlignments_) {
        if (overlaps(alignment.firstLineA, alignment.lastLineA,
                     existing.firstLineA, existing.lastLineA)
            || overlaps(alignment.firstLineB, alignment.lastLineB,
                        existing.firstLineB, existing.lastLineB)) {
            return true;
        }
        if (alignment.kind == TextManualAlignment::AlignLines
            && existing.kind == TextManualAlignment::AlignLines) {
            const bool beforeA = alignment.lastLineA < existing.firstLineA;
            const bool beforeB = alignment.lastLineB < existing.firstLineB;
            const bool afterA = alignment.firstLineA > existing.lastLineA;
            const bool afterB = alignment.firstLineB > existing.lastLineB;
            if ((beforeA && !beforeB) || (afterA && !afterB)) return true;
        }
    }
    return false;
}

void TextCompareDialog::buildAlignPreview()
{
    const int selectedDifference = currentDifference_;
    if (inlineEditing_ && !hasInlineChanges()) {
        leaveInline();
    }
    previewDocumentsLoaded_ = loadPreviewDocuments();
    if (previewDocumentsLoaded_) {
        updateInlineOverview();
    }
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(0);
    showDifferencePreview(selectedDifference >= 0 ? selectedDifference
                                                   : (differences_.isEmpty() ? -1 : 0));
    markAlign();
    syncAlign();
}

void TextCompareDialog::syncAlign()
{
    const bool available = !isComparisonRunning() && comparisonAvailable_
        && previewDocumentsLoaded_ && !hasInlineChanges();
    alignWithAction_->setEnabled(available);
    isolateLinesAction_->setEnabled(available);
    undoManualAlignmentAction_->setEnabled(available && !manualAlignmentUndo_.isEmpty());
    redoManualAlignmentAction_->setEnabled(available && !manualAlignmentRedo_.isEmpty());
    clearManualAlignmentsAction_->setEnabled(available && !manualAlignments_.isEmpty());
    setProperty("textManualAlignmentCount", manualAlignments_.size());
    setProperty("textManualAlignmentPending", manualAlignmentPending_);
}

void TextCompareDialog::markAlign()
{
    QSet<quint64> leftLines;
    QSet<quint64> rightLines;
    for (const TextManualAlignment& alignment : manualAlignments_) {
        for (quint64 line = alignment.firstLineA;
             line != 0 && line <= alignment.lastLineA; ++line) {
            leftLines.insert(line);
        }
        for (quint64 line = alignment.firstLineB;
             line != 0 && line <= alignment.lastLineB; ++line) {
            rightLines.insert(line);
        }
    }
    leftPreview_->setAlignLines(leftLines);
    rightPreview_->setAlignLines(rightLines);
}

void TextCompareDialog::closeEvent(QCloseEvent* event)
{
    if (!hasInlineChanges()) {
        requestCancel();
        QDialog::closeEvent(event);
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        text("放弃未保存修改"),
        text("文本主窗格仍有未保存修改，确定关闭吗？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        requestCancel();
        event->accept();
    } else {
        event->ignore();
    }
}

void TextCompareDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if (isWindow()) {
        titleBar_->updateMaximizeButton();
#ifdef Q_OS_WIN
        applyCaption(this);
#endif
    }
}

QString TextCompareDialog::pathText(const QComboBox* combo) const
{
    return combo ? combo->currentText() : QString();
}

void TextCompareDialog::setPathText(QComboBox* combo, const QString& path)
{
    if (!combo) {
        return;
    }
    combo->setEditText(path);
    if (combo->lineEdit()) {
        combo->lineEdit()->setCursorPosition(0);
    }
    if (combo == leftEdit_) {
        updateWindowTitle();
    }
}

void TextCompareDialog::updateWindowTitle()
{
    QString fileName = QFileInfo(pathText(leftEdit_).trimmed()).fileName();
    if (fileName.isEmpty()) {
        fileName = text("未命名");
    }
    setWindowTitle(fileName + text(" - 文本比较 - Compare"));
    titleBar_->setTitle(windowTitle());
}

void TextCompareDialog::rememberPath(QComboBox* combo, const QString& path)
{
    if (!combo) {
        return;
    }
    const QString normalized = path.trimmed();
    if (normalized.isEmpty()) {
        setPathText(combo, normalized);
        return;
    }
    const int existing = combo->findText(normalized, Qt::MatchFixedString);
    {
        QSignalBlocker blocker(combo);
        if (existing >= 0) {
            combo->removeItem(existing);
        }
        while (combo->count() >= 12) {
            combo->removeItem(combo->count() - 1);
        }
        combo->insertItem(0, normalized);
    }
    setPathText(combo, normalized);
    QStringList items;
    for (int i = 0; i < combo->count(); ++i) {
        const QString item = combo->itemText(i).trimmed();
        if (!item.isEmpty()) items.append(item);
    }
    if (combo == leftEdit_) {
        settingsstore::writeFilterHistory(QStringLiteral("text/leftPathHistory"), items);
    } else if (combo == rightEdit_) {
        settingsstore::writeFilterHistory(QStringLiteral("text/rightPathHistory"), items);
    }
}

void TextCompareDialog::rememberCurrentPaths()
{
    rememberPath(leftEdit_, pathText(leftEdit_));
    rememberPath(rightEdit_, pathText(rightEdit_));
}

void TextCompareDialog::browseLeft()
{
    if (!confirmDiscardInlineEdits(text("更换左侧文件"))) return;
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文本文件"));
    if (!path.isEmpty()) {
        leaveInline();
        setPathText(leftEdit_, path);
        setInputOrigin(false, texttask::TextInputOrigin::DirectPage);
        rememberPath(leftEdit_, path);
        leftMetadataLabel_->setText(fileMetadataText(path, leftEncodingOverride_));
        if (!pathText(rightEdit_).trimmed().isEmpty()) startCompare();
    }
}

void TextCompareDialog::browseRight()
{
    if (!confirmDiscardInlineEdits(text("更换右侧文件"))) return;
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文本文件"));
    if (!path.isEmpty()) {
        leaveInline();
        setPathText(rightEdit_, path);
        setInputOrigin(true, texttask::TextInputOrigin::DirectPage);
        rememberPath(rightEdit_, path);
        rightMetadataLabel_->setText(fileMetadataText(path, rightEncodingOverride_));
        if (!pathText(leftEdit_).trimmed().isEmpty()) startCompare();
    }
}

void TextCompareDialog::openEditor()
{
    if (inlineEditing_) {
        statusLabel_->setText(text("主窗格已处于编辑模式；F5 重新比较当前未保存内容。"));
        leftPreview_->setFocus();
        return;
    }
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个文本文件。"));
        return;
    }
    if (isComparisonRunning()) {
        QMessageBox::warning(this, text("正在比较"),
                             text("请等待当前文本比较结束后再进入主窗格编辑。"));
        return;
    }
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    comparedOptions_ = currentOptions();
    if (loadInlineDocuments()) {
        leftPreview_->setFocus();
    }
}

bool TextCompareDialog::loadInlineDocuments()
{
    const QFileInfo leftInfo(comparedLeftPath_);
    const QFileInfo rightInfo(comparedRightPath_);
    if (!leftInfo.exists() || !rightInfo.exists() || leftInfo.size() < 0 || rightInfo.size() < 0
        || static_cast<quint64>(leftInfo.size()) + static_cast<quint64>(rightInfo.size())
            > kMaximumPreviewBytes) {
        const QString error = text("主窗格编辑要求两个文本文件存在且总计不超过 64 MiB。");
        statusLabel_->setText(error);
        QMessageBox::warning(this, text("无法进入主窗格编辑"), error);
        return false;
    }

    if (textcompare::isDocumentTextPath(comparedLeftPath_)
        || textcompare::isDocumentTextPath(comparedRightPath_)) {
        const QString error = text("Word / PDF 文档当前仅支持只读提取对比，不支持直接文本写回。");
        statusLabel_->setText(error);
        QMessageBox::information(this, text("只读文档"), error);
        return false;
    }
    if (previewReadOnlyFallback_) {
        const QString error = text("当前为只读预览模式（Windows-1252 编码或包含超长行），为避免损坏原文件暂不支持主窗格直接编辑。");
        statusLabel_->setText(error);
        QMessageBox::information(this, text("只读预览"), error);
        return false;
    }

    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(comparedLeftPath_, kMaximumPreviewBytes, &left, &error, leftEncodingOverride_)
        || !textedit::loadTextDocument(comparedRightPath_, kMaximumPreviewBytes, &right, &error, rightEncodingOverride_)) {
        statusLabel_->setText(error);
        QMessageBox::critical(this, text("无法进入主窗格编辑"), error);
        return false;
    }
    if (left.encoding == textcodec::Encoding::Windows1252
        || right.encoding == textcodec::Encoding::Windows1252) {
        const QString wErr = text("Windows-1252 编码文件当前仅支持只读预览，不支持直接写回以免丢失非拉丁字符。");
        statusLabel_->setText(wErr);
        QMessageBox::information(this, text("只读预览"), wErr);
        return false;
    }

    clearAlign();
    inlineRecompareTimer_->stop();
    if (alignController_) alignController_->reset();
    applyingInlineDocument_ = true;
    inlineLeftSnapshot_ = left;
    inlineRightSnapshot_ = right;
    leftPreview_->setPlainText(left.text);
    rightPreview_->setPlainText(right.text);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    enterInlineBuffers();
    if (alignController_) {
        alignController_->setActive(true);
        alignController_->syncLinearFromEditors(true);
    }
    applyingInlineDocument_ = false;
    previewFilter_ = 0;
    setInlineDirty();
    setRunning(false);
    runInlineRecompare(true, true, false);
    return true;
}

void TextCompareDialog::enterInlineBuffers()
{
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setReadOnly(false);
    rightPreview_->setReadOnly(false);
    inlineEditing_ = true;
    setProperty("textInlineEditing", true);
    leftPreview_->setProperty("textInlineEditing", true);
    rightPreview_->setProperty("textInlineEditing", true);
    editButton_->setText(text("主窗格编辑中"));
    editButton_->setToolTip(text("主窗格正在直接编辑；F5 重新比较当前未保存内容。"));
    startButton_->setToolTip(text("重新比较当前未保存内容 (F5)"));
}

void TextCompareDialog::leaveInline()
{
    inlineRecompareTimer_->stop();
    inlineRecomparePending_ = false;
    if (alignController_) {
        alignController_->setActive(false);
        alignController_->reset();
    }
    if (!inlineEditing_) {
        return;
    }
    inlineEditing_ = false;
    applyingInlineDocument_ = true;
    leftPreview_->setReadOnly(true);
    rightPreview_->setReadOnly(true);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    setProperty("textInlineEditing", false);
    leftPreview_->setProperty("textInlineEditing", false);
    rightPreview_->setProperty("textInlineEditing", false);
    editButton_->setText(text("编辑"));
    editButton_->setToolTip(text("在主窗格中直接编辑文本"));
    startButton_->setToolTip(text("重新比较 (F5)"));
    setInlineDirty();
    setRunning(false);
}

void TextCompareDialog::openPair(const QString& leftPath, const QString& rightPath)
{
    if (isComparisonRunning()) {
        return;
    }
    leaveInline();
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    setInputPath(false, leftPath);
    setInputPath(true, rightPath);
    startCompare();
}

void TextCompareDialog::enterClipboardMode()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前文本比较结束后再切换到剪贴板比较。"));
        return;
    }
    const QClipboard* clipboard = QApplication::clipboard();
    const QString clipText = clipboard ? clipboard->text() : QString();
    if (!clipText.isEmpty()) {
        if (setBufferText(false, clipText, true)) {
            rightPreview_->setFocus();
            statusLabel_->setText(
                text("已将剪贴板内容载入左侧，请在右侧粘贴（Ctrl+V / Ctrl+Alt+R）或输入对比文本。"));
        }
        return;
    }
    if (!inlineEditing_) {
        clearAlign();
        inlineRecompareTimer_->stop();
        applyingInlineDocument_ = true;
        inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
        inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
        inlineLeftSnapshot_.lineEnding = QByteArray("\n");
        inlineRightSnapshot_.lineEnding = QByteArray("\n");
        comparedLeftPath_.clear();
        comparedRightPath_.clear();
        setPathText(leftEdit_, QString());
        setPathText(rightEdit_, QString());
        leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        leftPreview_->clear();
        rightPreview_->clear();
        leftPreview_->document()->setModified(false);
        rightPreview_->document()->setModified(false);
        enterInlineBuffers();
        if (alignController_) {
            alignController_->setActive(true);
            alignController_->syncLinearFromEditors(true);
        }
        applyingInlineDocument_ = false;
    }
    setProperty("textClipboardMode", true);
    leftMetadataLabel_->setText(bufferMetaText(alignController_->realText(false), true));
    rightMetadataLabel_->setText(bufferMetaText(alignController_->realText(true), true));
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    leftPreview_->setFocus();
    statusLabel_->setText(text("剪贴板当前为空；请直接粘贴或输入左右两段文本即可实时比较。"));
}
