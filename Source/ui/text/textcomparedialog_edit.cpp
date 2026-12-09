#include "textcomparedialog_internal.h"

using namespace textcomparedialog_detail;

bool TextCompareDialog::hasUnsavedChanges() const
{
    return hasInlineChanges();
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
    QWidget* focus = QApplication::focusWidget();
    TextPreviewEdit* preview = focus
        && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))
        ? rightPreview_ : leftPreview_;
    const int blockNumber = preview->textCursor().blockNumber();
    return blockNumber >= 0 ? static_cast<quint64>(blockNumber) + 1 : 0;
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
    bool positioned = false;
    for (TextPreviewEdit* preview : {leftPreview_, rightPreview_}) {
        if (line > static_cast<quint64>(preview->document()->blockCount())) {
            continue;
        }
        const int blockNumber = static_cast<int>(line - 1);
        const QTextBlock block = preview->document()->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        preview->setTextCursor(QTextCursor(block));
        preview->centerCursor();
        positioned = true;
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
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || inlineEditing_ || isComparisonRunning()) {
        statusLabel_->setText(text("当前没有可进行手工对齐的只读文本结果。"));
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
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || inlineEditing_ || isComparisonRunning()) {
        statusLabel_->setText(text("当前没有可隔离的只读文本结果。"));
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
        && previewDocumentsLoaded_ && !inlineEditing_;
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
    if (existing >= 0) {
        combo->removeItem(existing);
    }
    combo->insertItem(0, normalized);
    while (combo->count() > 12) {
        combo->removeItem(combo->count() - 1);
    }
    setPathText(combo, normalized);
}

void TextCompareDialog::rememberCurrentPaths()
{
    rememberPath(leftEdit_, pathText(leftEdit_));
    rememberPath(rightEdit_, pathText(rightEdit_));
}

void TextCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文本文件"));
    if (!path.isEmpty()) {
        setPathText(leftEdit_, path);
        setInputOrigin(false, texttask::TextInputOrigin::DirectPage);
        rememberPath(leftEdit_, path);
        leftMetadataLabel_->setText(fileMetadataText(path));
        if (!pathText(rightEdit_).trimmed().isEmpty()) startCompare();
    }
}

void TextCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文本文件"));
    if (!path.isEmpty()) {
        setPathText(rightEdit_, path);
        setInputOrigin(true, texttask::TextInputOrigin::DirectPage);
        rememberPath(rightEdit_, path);
        rightMetadataLabel_->setText(fileMetadataText(path));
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

    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(comparedLeftPath_, kMaximumPreviewBytes, &left, &error)
        || !textedit::loadTextDocument(comparedRightPath_, kMaximumPreviewBytes, &right, &error)) {
        statusLabel_->setText(error);
        QMessageBox::critical(this, text("无法进入主窗格编辑"), error);
        return false;
    }

    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    inlineLeftSnapshot_ = left;
    inlineRightSnapshot_ = right;
    leftPreview_->setPlainText(left.text);
    rightPreview_->setPlainText(right.text);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    enterInlineBuffers();
    applyingInlineDocument_ = false;
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    recompareInlineText();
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
        applyingInlineDocument_ = false;
    }
    setProperty("textClipboardMode", true);
    leftMetadataLabel_->setText(bufferMetaText(leftPreview_->toPlainText(), true));
    rightMetadataLabel_->setText(bufferMetaText(rightPreview_->toPlainText(), true));
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    leftPreview_->setFocus();
    statusLabel_->setText(text("剪贴板当前为空；请直接粘贴或输入左右两段文本即可实时比较。"));
}

bool TextCompareDialog::pasteClipboard(bool rightSide)
{
    const QClipboard* clipboard = QApplication::clipboard();
    const QString clipText = clipboard ? clipboard->text() : QString();
    if (clipText.isEmpty()) {
        statusLabel_->setText(text("剪贴板中没有可比较的文本内容。"));
        return false;
    }
    return setBufferText(rightSide, clipText, true);
}

void TextCompareDialog::compareClipboard()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前文本比较结束后再载入剪贴板文本。"));
        return;
    }
    const bool leftEmpty = pathText(leftEdit_).trimmed().isEmpty()
        && leftPreview_->toPlainText().isEmpty();
    const bool rightEmpty = pathText(rightEdit_).trimmed().isEmpty()
        && rightPreview_->toPlainText().isEmpty();
    bool targetRight = true;
    if (leftEmpty) {
        targetRight = false;
    } else if (rightEmpty) {
        targetRight = true;
    } else if (focusedPreview() == leftPreview_) {
        targetRight = false;
    }
    pasteClipboard(targetRight);
}

bool TextCompareDialog::setBufferText(bool rightSide,
                                      const QString& content,
                                      bool fromClipboard)
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前文本比较结束后再载入剪贴板文本。"));
        return false;
    }
    const quint64 newBytes = static_cast<quint64>(content.toUtf8().size());
    const QString otherPath = rightSide ? pathText(leftEdit_).trimmed()
                                        : pathText(rightEdit_).trimmed();
    quint64 otherBytes = 0;
    textedit::TextDocumentSnapshot otherLoaded;
    bool loadOtherFromDisk = false;
    if (!inlineEditing_ && !otherPath.isEmpty()) {
        const QFileInfo otherInfo(otherPath);
        if (!otherInfo.exists() || !otherInfo.isFile() || otherInfo.size() < 0) {
            statusLabel_->setText(text("另一侧文件路径无效，无法与剪贴板联合比较。"));
            return false;
        }
        otherBytes = static_cast<quint64>(otherInfo.size());
        loadOtherFromDisk = true;
    } else if (inlineEditing_) {
        TextPreviewEdit* otherPreview = rightSide ? leftPreview_ : rightPreview_;
        otherBytes = static_cast<quint64>(otherPreview->toPlainText().toUtf8().size());
    }
    if (newBytes + otherBytes > kMaximumPreviewBytes) {
        statusLabel_->setText(
            text("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限，请改用文件流式比较。"));
        return false;
    }
    if (loadOtherFromDisk) {
        QString error;
        if (!textedit::loadTextDocument(otherPath, kMaximumPreviewBytes, &otherLoaded, &error)) {
            statusLabel_->setText(error);
            return false;
        }
    }

    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    if (!inlineEditing_) {
        if (loadOtherFromDisk) {
            if (rightSide) {
                inlineLeftSnapshot_ = otherLoaded;
                comparedLeftPath_ = otherPath;
                leftPreview_->setPlainText(otherLoaded.text);
                leftPreview_->document()->setModified(false);
                leftMetadataLabel_->setText(fileMetadataText(otherPath));
            } else {
                inlineRightSnapshot_ = otherLoaded;
                comparedRightPath_ = otherPath;
                rightPreview_->setPlainText(otherLoaded.text);
                rightPreview_->document()->setModified(false);
                rightMetadataLabel_->setText(fileMetadataText(otherPath));
            }
        } else {
            if (rightSide) {
                inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
                inlineLeftSnapshot_.lineEnding = QByteArray("\n");
                comparedLeftPath_.clear();
                leftPreview_->clear();
                leftPreview_->document()->setModified(false);
                leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
                leftMetadataLabel_->setText(bufferMetaText(QString(), fromClipboard));
            } else {
                inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
                inlineRightSnapshot_.lineEnding = QByteArray("\n");
                comparedRightPath_.clear();
                rightPreview_->clear();
                rightPreview_->document()->setModified(false);
                rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
                rightMetadataLabel_->setText(bufferMetaText(QString(), fromClipboard));
            }
        }
        enterInlineBuffers();
    }

    textedit::TextDocumentSnapshot targetSnapshot;
    targetSnapshot.text = content;
    targetSnapshot.lineEnding = QByteArray("\n");
    targetSnapshot.size = static_cast<qint64>(newBytes);
    targetSnapshot.encoding = textcodec::Encoding::Utf8;
    targetSnapshot.hasBom = false;
    targetSnapshot.utf8Bom = false;
    if (rightSide) {
        inlineRightSnapshot_ = targetSnapshot;
        comparedRightPath_.clear();
        setPathText(rightEdit_, QString());
        rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        rightPreview_->setPlainText(content);
        rightPreview_->document()->setModified(false);
        rightMetadataLabel_->setText(bufferMetaText(content, fromClipboard));
    } else {
        inlineLeftSnapshot_ = targetSnapshot;
        comparedLeftPath_.clear();
        setPathText(leftEdit_, QString());
        leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        leftPreview_->setPlainText(content);
        leftPreview_->document()->setModified(false);
        leftMetadataLabel_->setText(bufferMetaText(content, fromClipboard));
    }
    applyingInlineDocument_ = false;
    setProperty("textClipboardMode", true);
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    recompareInlineText();
    if (!rightSide && rightPreview_->toPlainText().isEmpty()) {
        rightPreview_->setFocus();
    } else if (rightSide && leftPreview_->toPlainText().isEmpty()) {
        leftPreview_->setFocus();
    }
    return true;
}

bool TextCompareDialog::saveInlineTo(bool rightSide, const QString& path)
{
    if (!inlineEditing_ || path.trimmed().isEmpty()) return false;
    textedit::TextDocumentSnapshot* snapshot = rightSide
        ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    QString error;
    if (!textedit::saveTextDocumentAs(path, snapshot, editor->toPlainText(), &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        return false;
    }
    editor->document()->setModified(false);
    if (rightSide) {
        comparedRightPath_ = path;
        setPathText(rightEdit_, path);
        rememberPath(rightEdit_, path);
        rightMetadataLabel_->setText(fileMetadataText(path));
    } else {
        comparedLeftPath_ = path;
        setPathText(leftEdit_, path);
        rememberPath(leftEdit_, path);
        leftMetadataLabel_->setText(fileMetadataText(path));
    }
    encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
    setInlineDirty();
    statusLabel_->setText(sideName + text("文本已保存：") + path);
    return true;
}

void TextCompareDialog::saveInlineLeft()
{
    saveInlineSide(&inlineLeftSnapshot_, leftPreview_, text("左侧"));
}

void TextCompareDialog::saveInlineRight()
{
    saveInlineSide(&inlineRightSnapshot_, rightPreview_, text("右侧"));
}

bool TextCompareDialog::saveDirty()
{
    if (!hasInlineChanges()) {
        return true;
    }
    bool ok = true;
    if (leftPreview_->document()->isModified()) {
        ok = saveInlineSide(&inlineLeftSnapshot_, leftPreview_, text("左侧")) && ok;
    }
    if (rightPreview_->document()->isModified()) {
        ok = saveInlineSide(&inlineRightSnapshot_, rightPreview_, text("右侧")) && ok;
    }
    return ok && !hasInlineChanges();
}

bool TextCompareDialog::saveInlineSide(textedit::TextDocumentSnapshot* snapshot,
                                       TextPreviewEdit* editor,
                                       const QString& sideName)
{
    if (!inlineEditing_ || !snapshot || !editor) return false;
    if (snapshot->path.isEmpty()) {
        const QString targetPath = QFileDialog::getSaveFileName(
            this,
            text("另存") + sideName + text("文本"),
            QString(),
            text("文本文件 (*.txt *.md *.cpp *.h *.py *.json *.xml *.log);;所有文件 (*.*)"));
        if (targetPath.isEmpty()) return false;
        if (!saveInlineTo(editor == rightPreview_, targetPath)) {
            QMessageBox::critical(this, text("保存失败"), statusLabel_->text());
            return false;
        }
        return true;
    }
    if (!editor->document()->isModified()) {
        statusLabel_->setText(sideName + text("没有未保存修改。"));
        return true;
    }
    QString error;
    if (!textedit::saveTextDocument(snapshot, editor->toPlainText(), &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    editor->document()->setModified(false);
    if (editor == leftPreview_) {
        leftMetadataLabel_->setText(fileMetadataText(comparedLeftPath_));
    } else {
        rightMetadataLabel_->setText(fileMetadataText(comparedRightPath_));
    }
    setInlineDirty();
    statusLabel_->setText(sideName + text("文本已保存。"));
    return true;
}

bool TextCompareDialog::hasInlineChanges() const
{
    return inlineEditing_
        && (leftPreview_->document()->isModified()
            || rightPreview_->document()->isModified());
}

void TextCompareDialog::setInlineDirty()
{
    if (!inlineEditing_) {
        leftSaveButton_->setEnabled(false);
        rightSaveButton_->setEnabled(false);
        return;
    }
    const bool leftModified = leftPreview_->document()->isModified();
    const bool rightModified = rightPreview_->document()->isModified();
    const bool leftCanSaveAs = inlineLeftSnapshot_.path.isEmpty()
        && !leftPreview_->toPlainText().isEmpty();
    const bool rightCanSaveAs = inlineRightSnapshot_.path.isEmpty()
        && !rightPreview_->toPlainText().isEmpty();
    const bool wasDirty = property("textInlineUnsaved").toBool();
    const bool dirty = leftModified || rightModified;
    leftSaveButton_->setEnabled(!isComparisonRunning() && (leftModified || leftCanSaveAs));
    rightSaveButton_->setEnabled(!isComparisonRunning() && (rightModified || rightCanSaveAs));
    setProperty("textInlineUnsaved", dirty);
    if (wasDirty != dirty) {
        emit inlineDirtyChanged(dirty);
    }
    if (leftModified && rightModified) {
        editModeLabel_->setText(text("编辑 · 左右未保存"));
    } else if (leftModified) {
        editModeLabel_->setText(text("编辑 · 左未保存"));
    } else if (rightModified) {
        editModeLabel_->setText(text("编辑 · 右未保存"));
    } else if (inlineLeftSnapshot_.path.isEmpty() || inlineRightSnapshot_.path.isEmpty()) {
        editModeLabel_->setText(text("编辑 · 剪贴板"));
    } else {
        editModeLabel_->setText(text("编辑 · 已保存"));
    }
}

void TextCompareDialog::invalidateInlineDifferences()
{
    model_->setRows({});
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    differencesFound_ = 0;
    maxDifferencesReached_ = false;
    comparisonAvailable_ = false;
    currentDifference_ = -1;
    overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(-1);
    comparisonStateLabel_->setText(text("待重比"));
    updateCopyActions();
    setRunning(false);
}

void TextCompareDialog::scheduleInlineRecompare()
{
    if (!inlineEditing_ || applyingInlineDocument_) return;
    inlineRecompareTimer_->stop();
    invalidateInlineDifferences();
    setInlineDirty();
    const int characterCount = leftPreview_->document()->characterCount()
        + rightPreview_->document()->characterCount();
    if (characterCount > kAutoRecompareMax) {
        statusLabel_->setText(text("当前编辑内容较大，为避免界面停顿已暂停自动重比较；按 F5 可手动重比较。"));
        return;
    }
    statusLabel_->setText(text("文本已修改，旧差异导航已失效；正在动态重新比较…"));
    inlineRecompareTimer_->start();
}

void TextCompareDialog::mapDiff()
{
    differenceBlockA_.fill(-1, differences_.size());
    differenceBlockB_.fill(-1, differences_.size());
    QVector<quint64> linesA;
    QVector<quint64> linesB;
    linesA.reserve(leftPreview_->document()->blockCount());
    linesB.reserve(rightPreview_->document()->blockCount());
    for (int line = 1; line <= leftPreview_->document()->blockCount(); ++line) {
        linesA.append(static_cast<quint64>(line));
    }
    for (int line = 1; line <= rightPreview_->document()->blockCount(); ++line) {
        linesB.append(static_cast<quint64>(line));
    }
    leftPreview_->setSourceLines(linesA);
    rightPreview_->setSourceLines(linesB);
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        const quint64 lineA = difference.lineA != 0
            ? difference.lineA : difference.insertionLineA;
        const quint64 lineB = difference.lineB != 0
            ? difference.lineB : difference.insertionLineB;
        differenceBlockA_[i] = lineA == 0 ? -1 : static_cast<int>(lineA - 1);
        differenceBlockB_[i] = lineB == 0 ? -1 : static_cast<int>(lineB - 1);
    }
}

void TextCompareDialog::updateInlineOverview()
{
    QVector<bincompare::DifferenceRange> ranges;
    ranges.reserve(differences_.size());
    for (int i = 0; i < differences_.size(); ++i) {
        const int block = differenceBlockA_.value(i, -1) >= 0
            ? differenceBlockA_.at(i) : differenceBlockB_.value(i, -1);
        bincompare::DifferenceRange range;
        range.offsetA = block >= 0 ? static_cast<quint64>(block) : 0;
        range.offsetB = range.offsetA;
        range.lengthA = 1;
        range.lengthB = 1;
        range.length = 1;
        ranges.append(range);
    }
    const quint64 totalLines = static_cast<quint64>((std::max)(
        leftPreview_->document()->blockCount(), rightPreview_->document()->blockCount()));
    overviewUsesPreviewLines_ = true;
    overview_->setProperty("textOverviewLineBased", true);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(totalLines));
    overview_->setDifferences(ranges, bincompare::CompareOptions(), totalLines);
}

void TextCompareDialog::recompareInlineText()
{
    if (!inlineEditing_) return;
    inlineRecompareTimer_->stop();
    comparedOptions_ = currentOptions();
    if (inlineLeftSnapshot_.path.isEmpty()) {
        leftMetadataLabel_->setText(bufferMetaText(leftPreview_->toPlainText(), true));
    }
    if (inlineRightSnapshot_.path.isEmpty()) {
        rightMetadataLabel_->setText(bufferMetaText(rightPreview_->toPlainText(), true));
    }
    statusLabel_->setText(text("正在重新比较当前未保存内容…"));
    const textcompare::TextCompareResult result = textcompare::compareTextContents(
        leftPreview_->toPlainText(), rightPreview_->toPlainText(), comparedOptions_);
    if (!result.ok) {
        invalidateInlineDifferences();
        statusLabel_->setText(text("动态重比较失败：") + result.error);
        return;
    }

    differencesFound_ = result.progress.differencesFound;
    maxDifferencesReached_ = result.maxDifferencesReached;
    comparisonAvailable_ = true;
    previewDocumentsLoaded_ = true;
    currentDifference_ = -1;
    model_->setRows(result.differences);
    mapDiff();
    updateInlineOverview();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(0);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    progressBar_->setValue(1000);
    loadTimeLabel_->setText(text("动态"));
    if (result.equal) {
        statusIconLabel_->hide();
        statusIconLabel_->clear();
        statusLabel_->setText(text("动态重比较完成：两侧当前编辑内容相同。"));
        comparisonStateLabel_->setText(text("相同"));
    } else if (result.maxDifferencesReached) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("动态重比较完成：至少发现 %1 处差异，当前保留前 %2 处。")
                                  .arg(result.progress.differencesFound)
                                  .arg(result.differences.size()));
        comparisonStateLabel_->setText(text("差异 · 有界"));
    } else {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        const quint64 minorCount = result.progress.minorFound;
        const quint64 importantCount = result.progress.differencesFound >= minorCount
            ? result.progress.differencesFound - minorCount : 0;
        if (minorCount > 0) {
            statusLabel_->setText(
                text("动态重比较完成：重要差异 %1 处，不重要差异 %2 处。")
                    .arg(importantCount).arg(minorCount));
            comparisonStateLabel_->setText(
                importantCount == 0 ? text("仅次要差异") : text("差异"));
        } else {
            statusLabel_->setText(text("动态重比较完成：当前编辑内容有 %1 处差异。")
                                      .arg(result.progress.differencesFound));
            comparisonStateLabel_->setText(text("差异"));
        }
    }
    statusLabel_->setToolTip(statusLabel_->text());
    statusLabel_->setAccessibleDescription(statusLabel_->text());
    statusIconLabel_->setToolTip(statusLabel_->text());
    statusIconLabel_->setAccessibleDescription(statusLabel_->text());
    setInlineDirty();
    setRunning(false);
}

TextEditDialog* TextCompareDialog::createEditor()
{
    TextEditDialog* editor = new TextEditDialog(pathText(leftEdit_).trimmed(),
                                                pathText(rightEdit_).trimmed(),
                                                differences_, this);
    editor->setCompareOptions(comparedOptions_);
    connect(editor, &TextEditDialog::filesSaved, this, [this]() {
        comparisonAvailable_ = false;
        previewDocumentsLoaded_ = false;
        model_->setRows({});
        differenceBlockA_.clear();
        differenceBlockB_.clear();
        overview_->clearDifferences();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
        showDifferencePreview(-1);
        statusLabel_->setText(text("文本已保存，旧比较结果已失效；请重新开始文本比较。"));
        setRunning(false);
    });
    return editor;
}

QPair<int, int> TextCompareDialog::currentDifferenceSection() const
{
    if (currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return qMakePair(-1, 0);
    }
    int first = currentDifference_;
    while (first > 0
           && differenceBlockA_.value(first, -1)
               == differenceBlockA_.value(first - 1, -1) + 1
           && differenceBlockB_.value(first, -1)
               == differenceBlockB_.value(first - 1, -1) + 1) {
        --first;
    }
    int last = currentDifference_;
    while (last + 1 < differences_.size()
           && differenceBlockA_.value(last + 1, -1)
               == differenceBlockA_.value(last, -1) + 1
           && differenceBlockB_.value(last + 1, -1)
               == differenceBlockB_.value(last, -1) + 1) {
        ++last;
    }
    return qMakePair(first, last - first + 1);
}

void TextCompareDialog::openSectionEditor(bool leftToRight)
{
    if (inlineEditing_) {
        statusLabel_->setText(text("主窗格编辑期间差异复制已停用，请直接修改目标侧文本。"));
        updateCopyActions();
        return;
    }
    const QPair<int, int> section = currentDifferenceSection();
    const bool canCopy = section.first >= 0 && section.second > 0
        && comparisonAvailable_ && previewDocumentsLoaded_
        && !maxDifferencesReached_ && !isComparisonRunning();
    if (!canCopy) {
        updateCopyActions();
        return;
    }
    TextEditDialog* editor = createEditor();
    if (!editor->copyDifferenceSection(section.first, section.second, leftToRight)) {
        statusLabel_->setText(text("当前差异段无法完整复制；源文件未修改。"));
    }
    editor->show();
    apptheme::applyWindowFrame(editor, apptheme::isDark());
    editor->raise();
    editor->activateWindow();
}

void TextCompareDialog::previewSingleSide(bool rightSide, const QString& path)
{
    if (isComparisonRunning() || path.trimmed().isEmpty()) return;
    leaveInline();
    setInputPath(rightSide, path);
    setInputPath(!rightSide, QString());
    textedit::TextDocumentSnapshot loaded;
    QString error;
    if (!textedit::loadTextDocument(path, kMaximumPreviewBytes, &loaded, &error)) {
        statusLabel_->setText(text("无法加载单侧文本预览：") + error);
        return;
    }
    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    if (rightSide) {
        comparedLeftPath_.clear();
        comparedRightPath_ = path;
        inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
        inlineRightSnapshot_ = loaded;
        leftPreview_->clear();
        rightPreview_->setPlainText(loaded.text);
        leftPreview_->setEmptySide(true);
        rightPreview_->setEmptySide(false);
        leftPreview_->setPlaceholderText(
            text("左侧不存在此文件（按 Alt+Shift+L 可将右侧文件复制到左侧）"));
        rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
        leftMetadataLabel_->setText(text("左侧：空"));
        rightMetadataLabel_->setText(fileMetadataText(path));
    } else {
        comparedLeftPath_ = path;
        comparedRightPath_.clear();
        inlineLeftSnapshot_ = loaded;
        inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
        leftPreview_->setPlainText(loaded.text);
        rightPreview_->clear();
        leftPreview_->setEmptySide(false);
        rightPreview_->setEmptySide(true);
        leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
        rightPreview_->setPlaceholderText(
            text("右侧不存在此文件（按 Alt+Shift+R 可将左侧文件复制到右侧）"));
        leftMetadataLabel_->setText(fileMetadataText(path));
        rightMetadataLabel_->setText(text("右侧：空"));
    }
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    differences_.clear();
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    model_->setRows({});
    overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->setFilePath(comparedLeftPath_);
    if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->setFilePath(comparedRightPath_);
    encodingLabel_->setText(encodingCapsuleText(comparedLeftPath_, comparedRightPath_));
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = true;
    statusLabel_->setText(text("单侧内容预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
    setRunning(false);
}

void TextCompareDialog::applyHunkInline(int row, bool leftToRight)
{
    if (isComparisonRunning() || maxDifferencesReached_ || !previewDocumentsLoaded_) {
        return;
    }
    if (row < 0 || row >= differences_.size()) {
        return;
    }
    currentDifference_ = row;
    const QPair<int, int> section = currentDifferenceSection();
    if (section.first < 0 || section.second <= 0) {
        return;
    }
    const int first = section.first;
    const int last = first + section.second - 1;

    QVector<quint64> srcLineNums;
    QStringList fallbackSrcLines;
    quint64 tgtStart = 0;
    quint64 tgtEnd = 0;
    quint64 srcStart = 0;
    quint64 explicitInsertAt = 0;
    for (int i = first; i <= last; ++i) {
        const textcompare::TextDifference& d = differences_.at(i);
        const quint64 sLine = leftToRight ? d.lineA : d.lineB;
        const quint64 tLine = leftToRight ? d.lineB : d.lineA;
        const quint64 insLine = leftToRight ? d.insertionLineB : d.insertionLineA;
        if (sLine > 0) {
            if (srcStart == 0) srcStart = sLine;
            srcLineNums.append(sLine);
            fallbackSrcLines.append(leftToRight ? d.textA : d.textB);
        }
        if (tLine > 0) {
            if (tgtStart == 0) tgtStart = tLine;
            tgtEnd = tLine;
        }
        if (explicitInsertAt == 0 && insLine > 0) {
            explicitInsertAt = insLine;
        }
    }
    quint64 insertAt = tgtStart;
    if (insertAt == 0) {
        if (explicitInsertAt > 0) {
            insertAt = explicitInsertAt;
        } else {
            for (int i = first - 1; i >= 0; --i) {
                const quint64 prevT = leftToRight ? differences_.at(i).lineB : differences_.at(i).lineA;
                if (prevT > 0) { insertAt = prevT + 1; break; }
            }
            if (insertAt == 0) insertAt = (std::max)(quint64(1), srcStart);
        }
    }

    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) {
            return;
        }
    }
    TextPreviewEdit* source = leftToRight ? leftPreview_ : rightPreview_;
    TextPreviewEdit* target = leftToRight ? rightPreview_ : leftPreview_;
    QStringList srcLines;
    srcLines.reserve(srcLineNums.size());
    QTextDocument* srcDoc = source->document();
    const int srcBlockCount = srcDoc->blockCount();
    for (int i = 0; i < srcLineNums.size(); ++i) {
        const quint64 ln = srcLineNums.at(i);
        if (ln >= 1 && ln <= static_cast<quint64>(srcBlockCount)) {
            srcLines.append(srcDoc->findBlockByNumber(static_cast<int>(ln - 1)).text());
        } else {
            srcLines.append(fallbackSrcLines.at(i));
        }
    }
    QTextDocument* doc = target->document();
    const int totalBlocks = doc->blockCount();
    QTextCursor cur(doc);
    cur.beginEditBlock();
    if (tgtStart > 0 && tgtEnd >= tgtStart) {
        const int startIdx = qBound(0, static_cast<int>(tgtStart - 1), totalBlocks - 1);
        const int endIdx = qBound(startIdx, static_cast<int>(tgtEnd - 1), totalBlocks - 1);
        const QTextBlock startBlock = doc->findBlockByNumber(startIdx);
        const QTextBlock endBlock = doc->findBlockByNumber(endIdx);
        cur.setPosition(startBlock.position());
        if (srcLines.isEmpty()) {
            if (endIdx + 1 < totalBlocks) {
                cur.setPosition(doc->findBlockByNumber(endIdx + 1).position(), QTextCursor::KeepAnchor);
            } else if (startIdx > 0) {
                cur.setPosition(doc->findBlockByNumber(startIdx - 1).position()
                                + doc->findBlockByNumber(startIdx - 1).length() - 1);
                cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            } else {
                cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            }
            cur.removeSelectedText();
        } else {
            cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            cur.insertText(srcLines.join(QLatin1Char('\n')));
        }
    } else if (!srcLines.isEmpty()) {
        const int insIdx = qBound(0, static_cast<int>(insertAt - 1), totalBlocks);
        if (insIdx < totalBlocks) {
            const QTextBlock blk = doc->findBlockByNumber(insIdx);
            cur.setPosition(blk.position());
            cur.insertText(srcLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        } else {
            cur.movePosition(QTextCursor::End);
            if (!doc->isEmpty() && !doc->toPlainText().endsWith(QLatin1Char('\n'))) {
                cur.insertText(QStringLiteral("\n"));
            }
            cur.insertText(srcLines.join(QLatin1Char('\n')));
        }
    }
    cur.endEditBlock();
    target->setTextCursor(cur);
    setInlineDirty();
    recompareInlineText();
    statusLabel_->setText(leftToRight
        ? text("已就地采纳差异段到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。")
        : text("已就地采纳差异段到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。"));
}

void TextCompareDialog::copySelectedLinesInline(bool leftToRight)
{
    if (isComparisonRunning() || !previewDocumentsLoaded_) return;
    TextPreviewEdit* source = leftToRight ? leftPreview_ : rightPreview_;
    TextPreviewEdit* target = leftToRight ? rightPreview_ : leftPreview_;
    if (!source || !target) return;

    QTextCursor srcCur = source->textCursor();
    const int selStart = srcCur.selectionStart();
    const int selEnd = srcCur.selectionEnd();
    const int startBlock = source->document()->findBlock(selStart).blockNumber();
    int endBlock = source->document()->findBlock(selEnd).blockNumber();
    if (selEnd > selStart && endBlock > startBlock
        && source->document()->findBlockByNumber(endBlock).position() == selEnd) {
        --endBlock;
    }
    if (startBlock < 0 || endBlock < startBlock) return;

    QStringList chosenLines;
    quint64 tgtStart = 0;
    quint64 tgtEnd = 0;
    for (int b = startBlock; b <= endBlock; ++b) {
        const quint64 sLine = source->sourceLineAt(b);
        if (sLine > 0) {
            chosenLines.append(source->document()->findBlockByNumber(b).text());
        }
        const quint64 tLine = target->sourceLineAt(b);
        if (tLine > 0) {
            if (tgtStart == 0) tgtStart = tLine;
            tgtEnd = tLine;
        }
    }
    if (chosenLines.isEmpty() && tgtStart == 0) return;

    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }

    QTextDocument* doc = target->document();
    const int totalBlocks = doc->blockCount();
    QTextCursor cur(doc);
    cur.beginEditBlock();
    if (tgtStart > 0 && tgtEnd >= tgtStart) {
        const int sIdx = qBound(0, static_cast<int>(tgtStart - 1), totalBlocks - 1);
        const int eIdx = qBound(sIdx, static_cast<int>(tgtEnd - 1), totalBlocks - 1);
        const QTextBlock sb = doc->findBlockByNumber(sIdx);
        const QTextBlock eb = doc->findBlockByNumber(eIdx);
        cur.setPosition(sb.position());
        if (chosenLines.isEmpty()) {
            if (eIdx + 1 < totalBlocks) {
                cur.setPosition(doc->findBlockByNumber(eIdx + 1).position(), QTextCursor::KeepAnchor);
            } else if (sIdx > 0) {
                cur.setPosition(doc->findBlockByNumber(sIdx - 1).position()
                                + doc->findBlockByNumber(sIdx - 1).length() - 1);
                cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            } else {
                cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            }
            cur.removeSelectedText();
        } else {
            cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            cur.insertText(chosenLines.join(QLatin1Char('\n')));
        }
    } else if (!chosenLines.isEmpty()) {
        const int insIdx = qBound(0, startBlock, totalBlocks);
        if (insIdx < totalBlocks) {
            cur.setPosition(doc->findBlockByNumber(insIdx).position());
            cur.insertText(chosenLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        } else {
            cur.movePosition(QTextCursor::End);
            if (!doc->isEmpty() && !doc->toPlainText().endsWith(QLatin1Char('\n'))) {
                cur.insertText(QStringLiteral("\n"));
            }
            cur.insertText(chosenLines.join(QLatin1Char('\n')));
        }
    }
    cur.endEditBlock();
    target->setTextCursor(cur);
    setInlineDirty();
    recompareInlineText();
    statusLabel_->setText(leftToRight
        ? text("已复制所选 %1 行到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(chosenLines.size())
        : text("已复制所选 %1 行到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(chosenLines.size()));
}

