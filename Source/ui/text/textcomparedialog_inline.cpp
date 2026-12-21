#include "textcomparedialog_internal.h"

using namespace textcomparedialog_detail;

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
        && alignController_->realText(false).isEmpty();
    const bool rightEmpty = pathText(rightEdit_).trimmed().isEmpty()
        && alignController_->realText(true).isEmpty();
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
        otherBytes = static_cast<quint64>(alignController_->realText(!rightSide).toUtf8().size());
    }
    if (newBytes + otherBytes > kMaximumPreviewBytes) {
        statusLabel_->setText(
            text("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限，请改用大文件对比模式。"));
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
    const QString preservedOtherReal = inlineEditing_ ? alignController_->realText(!rightSide) : QString();
    const bool preservedOtherMod = inlineEditing_
        && (rightSide ? leftPreview_->document()->isModified() : rightPreview_->document()->isModified());
    if (alignController_) alignController_->cancelAsyncRecompare();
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
    } else {
        TextPreviewEdit* otherPreview = rightSide ? leftPreview_ : rightPreview_;
        otherPreview->setPlainText(preservedOtherReal);
        otherPreview->document()->setModified(preservedOtherMod);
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
    if (alignController_) {
        alignController_->setActive(true);
        alignController_->syncLinearFromEditors(true);
    }
    applyingInlineDocument_ = false;
    setProperty("textClipboardMode", true);
    previewFilter_ = 0;
    setInlineDirty();
    setRunning(false);
    runInlineRecompare(true, !preservedOtherMod, false);
    if (!rightSide && alignController_->realText(true).isEmpty()) {
        rightPreview_->setFocus();
    } else if (rightSide && alignController_->realText(false).isEmpty()) {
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
    const QString realContent = alignController_->realText(rightSide);
    if (!textedit::saveTextDocumentAs(path, snapshot, realContent, &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        return false;
    }
    editor->document()->setModified(false);
    alignController_->markSideSaved(rightSide);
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
    if (!hasUnsavedChanges()) {
        return true;
    }
    bool ok = true;
    if (inlineEditing_) {
        if (leftPreview_->document()->isModified()) {
            ok = saveInlineSide(&inlineLeftSnapshot_, leftPreview_, text("左侧")) && ok;
        }
        if (rightPreview_->document()->isModified()) {
            ok = saveInlineSide(&inlineRightSnapshot_, rightPreview_, text("右侧")) && ok;
        }
    }
    if (structuredTreePanel_) {
        if (structuredTreePanel_->hasDirtySide(false)) {
            ok = saveStructuredTreeSide(false) && ok;
        }
        if (structuredTreePanel_->hasDirtySide(true)) {
            ok = saveStructuredTreeSide(true) && ok;
        }
    }
    return ok && !hasUnsavedChanges();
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
    const bool isRight = (editor == rightPreview_);
    if (!textedit::saveTextDocument(snapshot, alignController_->realText(isRight), &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    editor->document()->setModified(false);
    alignController_->markSideSaved(isRight);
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
        && !alignController_->realText(false).isEmpty();
    const bool rightCanSaveAs = inlineRightSnapshot_.path.isEmpty()
        && !alignController_->realText(true).isEmpty();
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
        editModeLabel_->setText(text("实时编辑"));
    }
}

void TextCompareDialog::invalidateInlineDifferences()
{
    inlineRecomparePending_ = false;
    invalidateInlineDiffCache();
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
    if (!inlineEditing_ || applyingInlineDocument_
        || (alignController_ && alignController_->isSuppressingTracking())) {
        return;
    }
    inlineRecompareTimer_->stop();
    if (alignController_) alignController_->cancelAsyncRecompare();
    setInlineDirty();
    const int characterCount = leftPreview_->document()->characterCount()
        + rightPreview_->document()->characterCount();
    if (characterCount > kAutoRecompareMax) {
        invalidateInlineDifferences();
        statusLabel_->setText(text("当前编辑内容较大，为避免界面停顿已暂停自动重比较；按 F5 可手动重比较。"));
        return;
    }
    // Keep existing highlights, overview, and gutter visually intact while debouncing (zero typing flash).
    setInlineNavigationPending(true);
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
    runInlineRecompare(false, false, true);
}

void TextCompareDialog::recompareInlineAsync()
{
    if (!inlineEditing_ || !alignController_) return;
    inlineRecompareTimer_->stop();
    comparedOptions_ = currentOptions();
    const QString realLeft = alignController_->realText(false);
    const QString realRight = alignController_->realText(true);
    if (inlineLeftSnapshot_.path.isEmpty()) {
        leftMetadataLabel_->setText(bufferMetaText(realLeft, true));
    }
    if (inlineRightSnapshot_.path.isEmpty()) {
        rightMetadataLabel_->setText(bufferMetaText(realRight, true));
    }
    statusLabel_->setText(text("正在重新比较当前未保存内容…"));
    alignController_->requestAsyncRecompare(
        realLeft, realRight, comparedOptions_,
        [this](const textcompare::TextCompareResult& result) {
            if (!inlineEditing_) return;
            applyInlineCompareResult(result, false, false, true);
        });
}

void TextCompareDialog::runInlineRecompare(bool forceRebuildDocs,
                                           bool resetUndo,
                                           bool preserveCursor)
{
    if (!inlineEditing_ || !alignController_) return;
    inlineRecompareTimer_->stop();
    alignController_->cancelAsyncRecompare();
    comparedOptions_ = currentOptions();
    const QString realLeft = alignController_->realText(false);
    const QString realRight = alignController_->realText(true);
    if (inlineLeftSnapshot_.path.isEmpty()) {
        leftMetadataLabel_->setText(bufferMetaText(realLeft, true));
    }
    if (inlineRightSnapshot_.path.isEmpty()) {
        rightMetadataLabel_->setText(bufferMetaText(realRight, true));
    }
    statusLabel_->setText(text("正在重新比较当前未保存内容…"));
    if (realLeft.size() + realRight.size() > 256 * 1024 && !forceRebuildDocs) {
        alignController_->requestAsyncRecompare(
            realLeft, realRight, comparedOptions_,
            [this, preserveCursor](const textcompare::TextCompareResult& result) {
                if (!inlineEditing_) return;
                applyInlineCompareResult(result, false, false, preserveCursor);
            });
        return;
    }
    const textcompare::TextCompareResult result = textcompare::compareTextContents(
        realLeft, realRight, comparedOptions_);
    applyInlineCompareResult(result, forceRebuildDocs, resetUndo, preserveCursor);
}

void TextCompareDialog::applyInlineCompareResult(const textcompare::TextCompareResult& result,
                                                 bool forceRebuildDocs,
                                                 bool resetUndo,
                                                 bool preserveCursor)
{
    if (!result.ok) {
        invalidateInlineDifferences();
        statusLabel_->setText(text("动态重比较失败：") + result.error);
        return;
    }

    inlineRecomparePending_ = false;
    invalidateInlineDiffCache();
    const QString realLeft = alignController_->realText(false);
    const QString realRight = alignController_->realText(true);
    const bool allowPlaceholders = !result.maxDifferencesReached
        && (!realLeft.isEmpty() || !inlineLeftSnapshot_.path.isEmpty())
        && (!realRight.isEmpty() || !inlineRightSnapshot_.path.isEmpty());

    const bool prevLeftUpd = leftPreview_->viewport()->updatesEnabled();
    const bool prevRightUpd = rightPreview_->viewport()->updatesEnabled();
    leftPreview_->viewport()->setUpdatesEnabled(false);
    rightPreview_->viewport()->setUpdatesEnabled(false);
    const auto restoreViewportUpdates = qScopeGuard([this, prevLeftUpd, prevRightUpd]() {
        leftPreview_->viewport()->setUpdatesEnabled(prevLeftUpd);
        rightPreview_->viewport()->setUpdatesEnabled(prevRightUpd);
        leftPreview_->viewport()->update();
        rightPreview_->viewport()->update();
    });

    applyingInlineDocument_ = true;
    const TextAlignController::RecompareOutput aligned = alignController_->applyCompareResult(
        result, allowPlaceholders, forceRebuildDocs, resetUndo);
    applyingInlineDocument_ = false;

    differencesFound_ = result.progress.differencesFound;
    maxDifferencesReached_ = result.maxDifferencesReached;
    comparisonAvailable_ = true;
    previewDocumentsLoaded_ = true;
    currentDifference_ = -1;
    model_->setRows(result.differences);
    differenceBlockA_ = aligned.diffBlocksA;
    differenceBlockB_ = aligned.diffBlocksB;
    updateInlineOverview();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(previewFilter_);
    syncLineEndingsToPreviews();

    int targetRow = differences_.isEmpty() ? -1 : 0;
    if (preserveCursor && !differences_.isEmpty()) {
        TextPreviewEdit* focused = focusedPreview();
        const int curBlock = focused ? focused->textCursor().blockNumber() : 0;
        const QVector<int>& blocks = (focused == rightPreview_) ? differenceBlockB_ : differenceBlockA_;
        int bestDist = INT_MAX;
        for (int i = 0; i < blocks.size(); ++i) {
            const int dist = qAbs(blocks.at(i) - curBlock);
            if (dist < bestDist) {
                bestDist = dist;
                targetRow = i;
            }
        }
    }
    showDifferencePreview(targetRow, !preserveCursor);
    scheduleWrapHeightSync();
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
        comparisonStateLabel_->setText(text("差异 · 显示前 %1").arg(result.differences.size()));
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

void TextCompareDialog::applyCurrentSectionCopy(bool leftToRight)
{
    if (isComparisonRunning() || inlineRecomparePending_) return;
    const int row = currentDifference_;
    if (row < 0 || row >= differences_.size()) {
        updateCopyActions();
        return;
    }
    if (!inlineEditing_ && !loadInlineDocuments()) {
        return;
    }
    applyHunkInline(qBound(0, row, differences_.size() - 1), leftToRight);
}

void TextCompareDialog::attachAutoLiveEdit(bool equal)
{
    if (!alignController_) return;
    textcompare::TextCompareResult result;
    result.ok = true;
    result.equal = equal;
    result.maxDifferencesReached = maxDifferencesReached_;
    result.differences = differences_;
    result.progress.differencesFound = differencesFound_;

    applyingInlineDocument_ = true;
    leftPreview_->setPlainText(inlineLeftSnapshot_.text);
    rightPreview_->setPlainText(inlineRightSnapshot_.text);
    enterInlineBuffers();
    alignController_->reset();
    alignController_->setActive(true);
    alignController_->syncLinearFromEditors(true);
    const TextAlignController::RecompareOutput aligned = alignController_->applyCompareResult(
        result, true, true, true);
    differenceBlockA_ = aligned.diffBlocksA;
    differenceBlockB_ = aligned.diffBlocksB;
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    setInlineDirty();
}

void TextCompareDialog::previewSingleSide(bool rightSide, const QString& path)
{
    if (isComparisonRunning() || path.trimmed().isEmpty()) return;
    leaveInline();
    setInputPath(rightSide, path);
    setInputPath(!rightSide, QString());
    textedit::TextDocumentSnapshot loaded;
    QString error;
    const QString& overrideEnc = rightSide ? rightEncodingOverride_ : leftEncodingOverride_;
    bool ok = false;
    if (textcompare::isDocumentTextPath(path)) {
        ok = textcompare::extractDocumentText(path, &loaded.text, &error);
        loaded.encoding = textcodec::Encoding::Utf8;
        loaded.lineEnding = QByteArray("\n");
    } else {
        ok = textedit::loadTextDocument(path, kMaximumPreviewBytes, &loaded, &error, overrideEnc);
        if (!ok && overrideEnc.trimmed().isEmpty()) {
            ok = textedit::loadTextDocument(path, kMaximumPreviewBytes, &loaded, &error,
                                            QStringLiteral("windows-1252"));
        }
    }
    if (!ok) {
        statusLabel_->setText(text("无法加载单侧文本预览：") + error);
        return;
    }
    bool truncated = false;
    const QString displayText = truncateLongLinesForPreview(loaded.text, &truncated);
    previewReadOnlyFallback_ = truncated || textcompare::isDocumentTextPath(path)
        || loaded.encoding == textcodec::Encoding::Windows1252;
    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    if (rightSide) {
        comparedLeftPath_.clear();
        comparedRightPath_ = path;
        inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
        inlineRightSnapshot_ = loaded;
        leftPreview_->clear();
        rightPreview_->setPlainText(displayText);
        leftPreview_->setEmptySide(true);
        rightPreview_->setEmptySide(false);
        leftPreview_->setPlaceholderText(
            text("左侧不存在此文件（按 Alt+Shift+L 可将右侧文件复制到左侧）"));
        rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
        leftMetadataLabel_->setText(text("左侧：空"));
        rightMetadataLabel_->setText(fileMetadataText(path, rightEncodingOverride_));
    } else {
        comparedLeftPath_ = path;
        comparedRightPath_.clear();
        inlineLeftSnapshot_ = loaded;
        inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
        leftPreview_->setPlainText(displayText);
        rightPreview_->clear();
        leftPreview_->setEmptySide(false);
        rightPreview_->setEmptySide(true);
        leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
        rightPreview_->setPlaceholderText(
            text("右侧不存在此文件（按 Alt+Shift+R 可将左侧文件复制到右侧）"));
        leftMetadataLabel_->setText(fileMetadataText(path, leftEncodingOverride_));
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
    encodingLabel_->setText(encodingCapsuleText(
        comparedLeftPath_, comparedRightPath_, leftEncodingOverride_, rightEncodingOverride_));
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = true;
    syncLineEndingsToPreviews();
    statusLabel_->setText(text("单侧内容预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
    setRunning(false);
}

void TextCompareDialog::applyHunkInline(int row, bool leftToRight)
{
    if (isComparisonRunning() || inlineRecomparePending_ || maxDifferencesReached_ || !previewDocumentsLoaded_
        || !alignController_ || row < 0 || row >= differences_.size()) {
        return;
    }
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_ || differences_.isEmpty()) return;
        row = qBound(0, row, differences_.size() - 1);
    }
    currentDifference_ = row;
    const QPair<int, int> section = currentDifferenceSection();
    if (section.first < 0 || section.second <= 0) return;
    if (!alignController_->adoptHunk(section.first, section.first + section.second - 1,
                                     differences_, differenceBlockA_, differenceBlockB_,
                                     leftToRight)) {
        return;
    }
    setInlineDirty();
    runInlineRecompare(false, false, true);
    statusLabel_->setText(leftToRight
        ? text("已就地采纳差异段到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。")
        : text("已就地采纳差异段到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。"));
}

void TextCompareDialog::copySelectedLinesInline(bool leftToRight)
{
    if (isComparisonRunning() || !previewDocumentsLoaded_ || !alignController_) return;
    TextPreviewEdit* source = leftToRight ? leftPreview_ : rightPreview_;
    const QTextCursor savedSel = source ? source->textCursor() : QTextCursor();
    const int savedAnchor = savedSel.anchor();
    const int savedPos = savedSel.position();
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
        if (source) {
            QTextCursor restored(source->document());
            const int maxPos = (std::max)(0, source->document()->characterCount() - 1);
            restored.setPosition(qBound(0, savedAnchor, maxPos));
            restored.setPosition(qBound(0, savedPos, maxPos), QTextCursor::KeepAnchor);
            source->setTextCursor(restored);
        }
    }
    const int copied = alignController_->copySelectedLines(leftToRight);
    if (copied < 0) return;
    setInlineDirty();
    runInlineRecompare(false, false, true);
    statusLabel_->setText(leftToRight
        ? text("已复制所选 %1 行到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(copied)
        : text("已复制所选 %1 行到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(copied));
}

