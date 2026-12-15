#include "textcomparedialog_internal.h"
#include "textrulepresets.h"

using namespace textcomparedialog_detail;

void TextCompareDialog::showDifferencePreview(int row, bool moveCursor)
{
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (!previewDocumentsLoaded_) {
            leftPreview_->clear();
            rightPreview_->clear();
        } else {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            leftPreview_->setExtraSelections(
                inlineEditing_ && alignController_
                    ? alignController_->placeholderSelections(false, dark)
                    : QList<QTextEdit::ExtraSelection>());
            rightPreview_->setExtraSelections(
                inlineEditing_ && alignController_
                    ? alignController_->placeholderSelections(true, dark)
                    : QList<QTextEdit::ExtraSelection>());
        }
        differencePositionLabel_->setText(!comparisonAvailable_
                                              ? (isComparisonRunning() ? text("正在比较")
                                                         : text("尚未比较"))
                                              : (differences_.isEmpty()
                                                     ? text("没有差异")
                                                     : text("请选择差异")));
        differenceDetailLabel_->hide();
        leftLineDetailLabel_->setText(text("» -"));
        rightLineDetailLabel_->setText(text("» -"));
        leftRulerLabel_->setText(text("-:-"));
        rightRulerLabel_->setText(text("-:-"));
        overview_->setSelectedIndex(-1);
        gutter_->setCurrentRow(-1);
        updateCopyActions();
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    if (currentDifference_ != row) {
        currentInlineIndex_ = 0;
    }
    currentDifference_ = row;
    differencePositionLabel_->setText(
        text("差异 %1 / %2 · A 行 %3 · B 行 %4")
            .arg(row + 1)
            .arg(differences_.size())
            .arg(lineText(difference.lineA))
            .arg(lineText(difference.lineB)));
    overview_->setSelectedIndex(row);
    gutter_->setCurrentRow(row);
    setLineDetails(row);
    if (previewDocumentsLoaded_) {
        applyDifferenceHighlights(row, moveCursor);
        updateOverviewViewport();
        updateCopyActions();
        return;
    }
    leftPreview_->setPlainText(difference.textA);
    rightPreview_->setPlainText(difference.textB);
    leftPreview_->setSourceLines(QVector<quint64>(1, difference.lineA));
    rightPreview_->setSourceLines(QVector<quint64>(1, difference.lineB));
    applyDifferenceHighlights(row, moveCursor);
    updateOverviewViewport();
    updateCopyActions();
}

bool TextCompareDialog::loadPreviewDocuments()
{
    if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->setFilePath(comparedLeftPath_);
    if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->setFilePath(comparedRightPath_);
    differenceBlockA_.fill(-1, differences_.size());
    differenceBlockB_.fill(-1, differences_.size());
    const QFileInfo leftInfo(comparedLeftPath_);
    const QFileInfo rightInfo(comparedRightPath_);
    if (!leftInfo.exists() || !rightInfo.exists() || leftInfo.size() < 0 || rightInfo.size() < 0
        || static_cast<quint64>(leftInfo.size()) + static_cast<quint64>(rightInfo.size())
            > kMaximumPreviewBytes) {
        leftPreview_->setSourceLines(QVector<quint64>(1, 1));
        rightPreview_->setSourceLines(QVector<quint64>(1, 1));
        return false;
    }
    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(comparedLeftPath_, kMaximumPreviewBytes, &left, &error)
        || !textedit::loadTextDocument(comparedRightPath_, kMaximumPreviewBytes, &right, &error)) {
        return false;
    }
    inlineLeftSnapshot_ = left;
    inlineRightSnapshot_ = right;
    activeStructuredFormat_ = textcompare::StructuredFormat::None;
    normalizedLeftText_.clear();
    normalizedRightText_.clear();
    if (comparedOptions_.structuredFormat != textcompare::StructuredFormat::None) {
        textcompare::StructuredFormat effFormat = comparedOptions_.structuredFormat;
        if (effFormat == textcompare::StructuredFormat::Auto) {
            effFormat = textcompare::detectStructuredFormat(comparedLeftPath_);
            if (effFormat == textcompare::StructuredFormat::None) {
                effFormat = textcompare::detectStructuredFormat(comparedRightPath_);
            }
        }
        if (effFormat != textcompare::StructuredFormat::None) {
            bool anyFormatted = false;
            QString formatted;
            if (textcompare::preprocessStructuredText(left.text, effFormat, &formatted)) {
                left.text = formatted;
                normalizedLeftText_ = formatted;
                anyFormatted = true;
            }
            if (textcompare::preprocessStructuredText(right.text, effFormat, &formatted)) {
                right.text = formatted;
                normalizedRightText_ = formatted;
                anyFormatted = true;
            }
            if (anyFormatted) {
                activeStructuredFormat_ = effFormat;
            }
        }
    }
    updateStructuredUi();
    if (!maxDifferencesReached_) {
        AlignedTextPreview aligned = alignTextPreview(left.text, right.text, differences_);
        const bool manualAlignmentValid = manualAlignments_.isEmpty()
            || applyManualAlignments(&aligned, manualAlignments_);
        if (aligned.valid && manualAlignmentValid) {
            leftPreview_->setPlainText(aligned.textA);
            rightPreview_->setPlainText(aligned.textB);
            leftPreview_->setSourceLines(aligned.linesA);
            rightPreview_->setSourceLines(aligned.linesB);
            differenceBlockA_ = aligned.differenceBlocksA;
            differenceBlockB_ = aligned.differenceBlocksB;
            return true;
        }
    }

    leftPreview_->setPlainText(left.text);
    rightPreview_->setPlainText(right.text);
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
    return true;
}

void TextCompareDialog::applyPreviewFilter(int filter)
{
    previewFilter_ = filter;
    for (int i = 0; i < 4; ++i) filterActions_[i]->setChecked(filter == i);

    const int leftCount = leftPreview_->document()->blockCount();
    const int rightCount = rightPreview_->document()->blockCount();
    QVector<bool> leftVisible(leftCount, filter == 0 || filter == 2);
    QVector<bool> rightVisible(rightCount, filter == 0 || filter == 2);
    QVector<bool> leftDifference(leftCount, false);
    QVector<bool> rightDifference(rightCount, false);
    for (int i = 0; i < differences_.size(); ++i) {
        const int blockA = previewDocumentsLoaded_ ? differenceBlockA_.value(i, -1)
                                                   : (i == currentDifference_ ? 0 : -1);
        const int blockB = previewDocumentsLoaded_ ? differenceBlockB_.value(i, -1)
                                                   : (i == currentDifference_ ? 0 : -1);
        if (blockA >= 0 && blockA < leftCount) leftDifference[blockA] = true;
        if (blockB >= 0 && blockB < rightCount) rightDifference[blockB] = true;
    }
    if (filter == 1) {
        leftVisible = leftDifference;
        rightVisible = rightDifference;
    } else if (filter == 2) {
        for (int i = 0; i < leftCount; ++i) leftVisible[i] = !leftDifference.at(i);
        for (int i = 0; i < rightCount; ++i) rightVisible[i] = !rightDifference.at(i);
    } else if (filter == 3) {
        leftVisible.fill(false);
        rightVisible.fill(false);
        for (int i = 0; i < leftCount; ++i) {
            if (!leftDifference.at(i)) continue;
            for (int block = (std::max)(0, i - 3);
                 block <= (std::min)(leftCount - 1, i + 3); ++block) {
                leftVisible[block] = true;
            }
        }
        for (int i = 0; i < rightCount; ++i) {
            if (!rightDifference.at(i)) continue;
            for (int block = (std::max)(0, i - 3);
                 block <= (std::min)(rightCount - 1, i + 3); ++block) {
                rightVisible[block] = true;
            }
        }
    }
    const bool prevApplying = applyingInlineDocument_;
    applyingInlineDocument_ = true;
    leftPreview_->setVisibleBlocks(leftVisible);
    rightPreview_->setVisibleBlocks(rightVisible);
    applyingInlineDocument_ = prevApplying;
    gutter_->update();
    updateOverviewViewport();
    leftPreview_->placeCopy();
    rightPreview_->placeCopy();
}

void TextCompareDialog::updateOverviewViewport()
{
    quint64 totalUnits = 0;
    if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
        totalUnits = static_cast<quint64>((std::max)(
            leftPreview_->document()->blockCount(),
            rightPreview_->document()->blockCount()));
    } else {
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
        totalUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    }
    if (totalUnits == 0) {
        overview_->setViewport(0, 0);
        return;
    }
    QScrollBar* scroll = leftPreview_->verticalScrollBar();
    const quint64 extent = static_cast<quint64>(scroll->maximum() + scroll->pageStep());
    const quint64 logicalOffset = scroll->maximum() == 0
        ? 0
        : static_cast<quint64>(scroll->value()) * totalUnits
            / static_cast<quint64>(scroll->maximum());
    const quint64 visibleBytes = extent == 0
        ? totalUnits
        : (std::max)(quint64(1), static_cast<quint64>(scroll->pageStep())
            * totalUnits / extent);
    overview_->setViewport(logicalOffset, visibleBytes);
}

void TextCompareDialog::setLineDetails(int row)
{
    if (row < 0 || row >= differences_.size()) {
        leftLineDetailLabel_->setText(text("» -"));
        rightLineDetailLabel_->setText(text("» -"));
        leftRulerLabel_->setText(text("-:-"));
        rightRulerLabel_->setText(text("-:-"));
        if (detailAlignView_) {
            detailAlignView_->clear();
            detailAlignView_->setExtraSelections({});
        }
        currentInlineDiff_ = textcompare::InlineDifference();
        currentInlineIndex_ = -1;
        updateInlineNavControls();
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    const bool showHex = hexDetailsAction_->isChecked();
    const bool showAlignment = alignmentDetailsAction_->isChecked();
    QString leftText = difference.textA;
    QString rightText = difference.textB;
    if (previewDocumentsLoaded_) {
        const QTextBlock leftBlock = leftPreview_->document()->findBlockByNumber(
            differenceBlockA_.value(row, -1));
        const QTextBlock rightBlock = rightPreview_->document()->findBlockByNumber(
            differenceBlockB_.value(row, -1));
        if (difference.lineA > 0 && leftBlock.isValid()) leftText = leftBlock.text();
        if (difference.lineB > 0 && rightBlock.isValid()) rightText = rightBlock.text();
    }
    QString leftValue;
    QString rightValue;
    if (showAlignment && difference.lineA > 0 && difference.lineB > 0) {
        const textcompare::InlineAlignment alignment = textcompare::alignInlineText(
            leftText, rightText, comparedOptions_, 96);
        leftValue = alignment.textA;
        rightValue = alignment.textB;
    } else {
        leftValue = difference.lineA == 0 ? text("<缺失>")
            : (showHex ? hexDetail(leftText) : boundedLineDetail(leftText));
        rightValue = difference.lineB == 0 ? text("<缺失>")
            : (showHex ? hexDetail(rightText) : boundedLineDetail(rightText));
    }
    const QString valuePrefix = showHex ? text("» UTF-8 ")
        : (showAlignment ? text("» 对齐 ") : text("» "));
    leftLineDetailLabel_->setText(valuePrefix + leftValue);
    rightLineDetailLabel_->setText(valuePrefix + rightValue);
    leftRulerLabel_->setText(difference.lineA == 0
        ? text("-:-")
        : text("%1:1").arg(difference.lineA));
    rightRulerLabel_->setText(difference.lineB == 0
        ? text("-:-")
        : text("%1:1").arg(difference.lineB));
    const QString detailToolTip = showAlignment
        ? text("字符对齐详情；· 表示该侧缺少字符；编辑请使用编辑菜单中的主窗格编辑")
        : QString();
    leftLineDetailLabel_->setToolTip(showAlignment ? detailToolTip
        : text("A 行 %1：%2").arg(lineText(difference.lineA),
                                showHex ? leftValue : leftText));
    rightLineDetailLabel_->setToolTip(showAlignment ? detailToolTip
        : text("B 行 %1：%2").arg(lineText(difference.lineB),
                                showHex ? rightValue : rightText));
    if (detailAlignView_) {
        const QString fullA = difference.lineA == 0 ? text("<缺失>") : leftText;
        const QString fullB = difference.lineB == 0 ? text("<缺失>") : rightText;
        const QString movedTag = difference.moved
            ? text("[已移动↔L%1] ").arg(difference.movedPairLine)
            : QString();
        const QString prefixA = movedTag + text("A %1 | ").arg(lineText(difference.lineA));
        const QString prefixB = movedTag + text("B %1 | ").arg(lineText(difference.lineB));
        detailAlignView_->setPlainText(prefixA + fullA + QLatin1Char('\n') + prefixB + fullB);
        QList<QTextEdit::ExtraSelection> sels;
        if (difference.lineA > 0 && difference.lineB > 0) {
            const textcompare::InlineDifference rawInl = textcompare::compareInlineText(
                leftText, rightText, comparedOptions_);
            const textcompare::InlineDifference inl = difference.minor
                ? rawInl
                : textcompare::filterInlineByUnimportantRules(
                    leftText, rightText, rawInl, comparedOptions_.ignorePatterns);
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            QTextCharFormat redFmt;
            redFmt.setBackground(dark ? QColor(110, 38, 42) : QColor(255, 200, 204));
            redFmt.setForeground(dark ? QColor(255, 210, 210) : QColor(150, 20, 25));
            QTextCharFormat blueFmt;
            blueFmt.setBackground(dark ? QColor(30, 62, 108) : QColor(198, 226, 255));
            blueFmt.setForeground(dark ? QColor(208, 232, 255) : QColor(18, 70, 145));
            const QTextBlock b0 = detailAlignView_->document()->findBlockByNumber(0);
            const QTextBlock b1 = detailAlignView_->document()->findBlockByNumber(1);
            for (int idx = 0; idx < inl.rangesA.size(); ++idx) {
                const auto& r = inl.rangesA.at(idx);
                QTextEdit::ExtraSelection s;
                s.format = redFmt;
                if (idx == currentInlineIndex_) {
                    s.format.setFontUnderline(true);
                    s.format.setFontWeight(QFont::Bold);
                }
                s.cursor = QTextCursor(b0);
                s.cursor.setPosition(b0.position() + prefixA.size() + r.start);
                s.cursor.setPosition(b0.position() + prefixA.size() + r.start + r.length,
                                     QTextCursor::KeepAnchor);
                sels.append(s);
            }
            for (int idx = 0; idx < inl.rangesB.size(); ++idx) {
                const auto& r = inl.rangesB.at(idx);
                QTextEdit::ExtraSelection s;
                s.format = blueFmt;
                if (idx == currentInlineIndex_) {
                    s.format.setFontUnderline(true);
                    s.format.setFontWeight(QFont::Bold);
                }
                s.cursor = QTextCursor(b1);
                s.cursor.setPosition(b1.position() + prefixB.size() + r.start);
                s.cursor.setPosition(b1.position() + prefixB.size() + r.start + r.length,
                                     QTextCursor::KeepAnchor);
                sels.append(s);
            }
        }
        detailAlignView_->setExtraSelections(sels);
    }
}

int TextCompareDialog::inlineSegmentCount() const
{
    return qMax(currentInlineDiff_.rangesA.size(), currentInlineDiff_.rangesB.size());
}

void TextCompareDialog::updateInlineNavControls()
{
    const int total = inlineSegmentCount();
    const bool hasMultiple = total > 1;
    if (prevInlineDiffButton_) {
        prevInlineDiffButton_->setEnabled(hasMultiple);
        prevInlineDiffButton_->setVisible(hasMultiple);
    }
    if (nextInlineDiffButton_) {
        nextInlineDiffButton_->setEnabled(hasMultiple);
        nextInlineDiffButton_->setVisible(hasMultiple);
    }
    if (prevInlineDiffAction_) prevInlineDiffAction_->setEnabled(hasMultiple);
    if (nextInlineDiffAction_) nextInlineDiffAction_->setEnabled(hasMultiple);
    if (inlineDiffPosLabel_) {
        inlineDiffPosLabel_->setText(total > 0 && currentInlineIndex_ >= 0
            ? text("行内 %1 / %2").arg(currentInlineIndex_ + 1).arg(total)
            : text("行内 0 / 0"));
        inlineDiffPosLabel_->setVisible(hasMultiple);
    }
    if (detailArea_) {
        detailArea_->setFixedHeight(hasMultiple ? 124 : 104);
    }
}

void TextCompareDialog::stepInlineDifference(int delta)
{
    const int total = inlineSegmentCount();
    if (total <= 0 || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    if (currentInlineIndex_ < 0) currentInlineIndex_ = 0;
    else currentInlineIndex_ = (currentInlineIndex_ + delta + total) % total;
    setLineDetails(currentDifference_);
    applyDifferenceHighlights(currentDifference_);
    focusCurrentInlineSegment();
}

void TextCompareDialog::focusCurrentInlineSegment()
{
    updateInlineNavControls();
    const int total = inlineSegmentCount();
    if (total <= 0 || currentInlineIndex_ < 0
        || currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return;
    }
    const int idxA = currentInlineDiff_.rangesA.isEmpty()
        ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesA.size() - 1);
    const int idxB = currentInlineDiff_.rangesB.isEmpty()
        ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesB.size() - 1);
    if (idxA >= 0) {
        const auto& rA = currentInlineDiff_.rangesA.at(idxA);
        const QTextBlock blockA = previewDocumentsLoaded_
            ? leftPreview_->document()->findBlockByNumber(differenceBlockA_.value(currentDifference_, -1))
            : leftPreview_->document()->firstBlock();
        if (blockA.isValid()) {
            QTextCursor c(blockA);
            c.setPosition(blockA.position() + rA.start);
            leftPreview_->setTextCursor(c);
            leftPreview_->ensureCursorVisible();
        }
        leftRulerLabel_->setText(text("%1:%2")
            .arg(differences_.at(currentDifference_).lineA)
            .arg(rA.start + 1));
    }
    if (idxB >= 0) {
        const auto& rB = currentInlineDiff_.rangesB.at(idxB);
        const QTextBlock blockB = previewDocumentsLoaded_
            ? rightPreview_->document()->findBlockByNumber(differenceBlockB_.value(currentDifference_, -1))
            : rightPreview_->document()->firstBlock();
        if (blockB.isValid()) {
            QTextCursor c(blockB);
            c.setPosition(blockB.position() + rB.start);
            rightPreview_->setTextCursor(c);
            rightPreview_->ensureCursorVisible();
        }
        rightRulerLabel_->setText(text("%1:%2")
            .arg(differences_.at(currentDifference_).lineB)
            .arg(rB.start + 1));
    }
    if (detailAlignView_ && detailAlignView_->document()->blockCount() >= 2) {
        const int targetCol = idxA >= 0
            ? currentInlineDiff_.rangesA.at(idxA).start
            : (idxB >= 0 ? currentInlineDiff_.rangesB.at(idxB).start : 0);
        const QTextBlock b0 = detailAlignView_->document()->firstBlock();
        const int sep = b0.text().indexOf(QLatin1String(" | "));
        const int prefixLen = sep >= 0 ? sep + 3 : 0;
        QTextCursor dc(b0);
        dc.setPosition(qMin(b0.position() + prefixLen + targetCol,
                            b0.position() + b0.text().size()));
        detailAlignView_->setTextCursor(dc);
        detailAlignView_->ensureCursorVisible();
    }
}

void TextCompareDialog::updateStructuredUi()
{
    const bool active = activeStructuredFormat_ != textcompare::StructuredFormat::None
        && (!normalizedLeftText_.isEmpty() || !normalizedRightText_.isEmpty());
    if (structuredBadgeLabel_) {
        if (active) {
            QString fmtName;
            switch (activeStructuredFormat_) {
            case textcompare::StructuredFormat::Json: fmtName = QStringLiteral("JSON"); break;
            case textcompare::StructuredFormat::Xml: fmtName = QStringLiteral("XML"); break;
            case textcompare::StructuredFormat::Ini: fmtName = QStringLiteral("INI"); break;
            default: fmtName = textcompare::structuredFormatLabel(activeStructuredFormat_); break;
            }
            structuredBadgeLabel_->setText(text("结构化：%1").arg(fmtName));
            structuredBadgeLabel_->setToolTip(
                text("当前已按 %1 规范化排序与缩进对比，可通过“导出规范化文件”保存规范化结果").arg(fmtName));
            structuredBadgeLabel_->show();
        } else {
            structuredBadgeLabel_->hide();
            structuredBadgeLabel_->clear();
        }
    }
    const bool canExport = !isComparisonRunning() && active;
    if (exportNormalizedButton_) exportNormalizedButton_->setEnabled(canExport);
    if (exportNormalizedAction_) exportNormalizedAction_->setEnabled(canExport);
}

bool TextCompareDialog::exportNormalizedFiles(const QString& leftOutPath,
                                              const QString& rightOutPath,
                                              QString* error) const
{
    if (activeStructuredFormat_ == textcompare::StructuredFormat::None
        || (normalizedLeftText_.isEmpty() && normalizedRightText_.isEmpty())) {
        if (error) *error = text("当前未启用结构化预处理，没有可导出的规范化结果。");
        return false;
    }
    if (!leftOutPath.trimmed().isEmpty() && !normalizedLeftText_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                leftOutPath, normalizedLeftText_, textcodec::Encoding::Utf8, false,
                QByteArray("\n"), error)) {
            return false;
        }
    }
    if (!rightOutPath.trimmed().isEmpty() && !normalizedRightText_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                rightOutPath, normalizedRightText_, textcodec::Encoding::Utf8, false,
                QByteArray("\n"), error)) {
            return false;
        }
    }
    return true;
}

void TextCompareDialog::promptExportNormalized()
{
    if (activeStructuredFormat_ == textcompare::StructuredFormat::None
        || (normalizedLeftText_.isEmpty() && normalizedRightText_.isEmpty())) {
        QMessageBox::information(this, text("导出规范化文件"),
                                 text("当前未处于 JSON / XML / INI 结构化对比状态。"));
        return;
    }
    const QString dir = QFileDialog::getExistingDirectory(
        this, text("选择规范化文件导出目录"),
        QFileInfo(comparedLeftPath_).absolutePath());
    if (dir.isEmpty()) return;
    const QFileInfo li(comparedLeftPath_);
    const QFileInfo ri(comparedRightPath_);
    const QString ext = li.suffix().isEmpty() ? QStringLiteral("txt") : li.suffix();
    const QString leftBase = li.completeBaseName().isEmpty() ? QStringLiteral("left") : li.completeBaseName();
    const QString rightBase = ri.completeBaseName().isEmpty() ? QStringLiteral("right") : ri.completeBaseName();
    const QString leftOut = QDir(dir).filePath(leftBase + QStringLiteral(".normalized.") + ext);
    const QString rightOut = QDir(dir).filePath(rightBase + QStringLiteral(".normalized.") + ext);
    QString err;
    if (!exportNormalizedFiles(leftOut, rightOut, &err)) {
        QMessageBox::critical(this, text("导出规范化文件失败"), err);
        return;
    }
    statusLabel_->setText(text("已导出规范化文件到：%1").arg(QDir::toNativeSeparators(dir)));
}

void TextCompareDialog::applyDifferenceHighlights(int row, bool moveCursor)
{
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    QList<QTextEdit::ExtraSelection> leftSelections =
        inlineEditing_ && alignController_
            ? alignController_->placeholderSelections(false, dark)
            : QList<QTextEdit::ExtraSelection>();
    QList<QTextEdit::ExtraSelection> rightSelections =
        inlineEditing_ && alignController_
            ? alignController_->placeholderSelections(true, dark)
            : QList<QTextEdit::ExtraSelection>();
    int inlineStartA = -1;
    int inlineStartB = -1;
    const QColor differenceBackground = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor differenceText = dark ? QColor(255, 138, 138) : QColor(252, 48, 48);
    const QColor minorBackground = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    const QColor minorText = dark ? QColor(125, 211, 252) : QColor(29, 78, 216);
    const auto addSelection = [](QPlainTextEdit* preview,
                                 int blockNumber,
                                 const QColor& color,
                                 const QColor& foreground,
                                 bool missing,
                                 QList<QTextEdit::ExtraSelection>* selections) {
        if (blockNumber < 0 || blockNumber >= preview->document()->blockCount()) return;
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(preview->document()->findBlockByNumber(
            blockNumber));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.format.setBackground(missing
            ? QBrush(QColor(155, 155, 155), Qt::BDiagPattern)
            : QBrush(color));
        if (!missing && foreground.isValid()) {
            selection.format.setForeground(foreground);
        }
        selections->append(selection);
    };
    if (previewDocumentsLoaded_) {
        for (int i = 0; i < differences_.size(); ++i) {
            const textcompare::TextDifference& difference = differences_.at(i);
            const QColor bg = difference.minor ? minorBackground : differenceBackground;
            const QColor fgBase = difference.minor ? minorText : differenceText;
            const QColor foreground = difference.kind == textcompare::Modified
                ? QColor() : fgBase;
            addSelection(leftPreview_, differenceBlockA_.value(i, -1),
                         bg, foreground,
                         difference.lineA == 0, &leftSelections);
            addSelection(rightPreview_, differenceBlockB_.value(i, -1),
                         bg, foreground,
                         difference.lineB == 0, &rightSelections);
        }
    } else if (row >= 0 && row < differences_.size()) {
        const textcompare::TextDifference& difference = differences_.at(row);
        const QColor bg = difference.minor ? minorBackground : differenceBackground;
        const QColor fgBase = difference.minor ? minorText : differenceText;
        const QColor foreground = difference.kind == textcompare::Modified
            ? QColor() : fgBase;
        addSelection(leftPreview_, 0, bg, foreground,
                     difference.lineA == 0, &leftSelections);
        addSelection(rightPreview_, 0, bg, foreground,
                     difference.lineB == 0, &rightSelections);
    }
    if (row >= 0 && row < differences_.size()) {
        const textcompare::TextDifference& current = differences_.at(row);
        if (current.kind == textcompare::Modified) {
            const QTextBlock leftBlock = previewDocumentsLoaded_
                ? leftPreview_->document()->findBlockByNumber(differenceBlockA_.value(row, -1))
                : leftPreview_->document()->firstBlock();
            const QTextBlock rightBlock = previewDocumentsLoaded_
                ? rightPreview_->document()->findBlockByNumber(differenceBlockB_.value(row, -1))
                : rightPreview_->document()->firstBlock();
            const QString leftText = leftBlock.isValid() ? leftBlock.text() : current.textA;
            const QString rightText = rightBlock.isValid() ? rightBlock.text() : current.textB;
            const textcompare::TextCompareOptions inlineOpts = current.minor
                ? textcompare::TextCompareOptions() : comparedOptions_;
            const textcompare::InlineDifference rawInline = textcompare::compareInlineText(
                leftText, rightText, inlineOpts);
            const textcompare::InlineDifference inlineDifference = current.minor
                ? rawInline
                : textcompare::filterInlineByUnimportantRules(
                    leftText, rightText, rawInline, comparedOptions_.ignorePatterns);
            currentInlineDiff_ = inlineDifference;
            const int segmentCount = qMax(inlineDifference.rangesA.size(),
                                          inlineDifference.rangesB.size());
            if (segmentCount <= 0) {
                currentInlineIndex_ = -1;
            } else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= segmentCount) {
                currentInlineIndex_ = 0;
            }
            updateInlineNavControls();
            const QColor inlineBg = current.minor ? minorBackground : differenceBackground;
            const QColor inlineFg = current.minor ? minorText : differenceText;
            const int activeInlineIdx = currentInlineIndex_;
            const auto addInline = [activeInlineIdx](QPlainTextEdit* preview,
                                      const QTextBlock& block,
                                      const QVector<textcompare::InlineDifferenceRange>& ranges,
                                      const QColor& background,
                                      const QColor& foreground,
                                      QList<QTextEdit::ExtraSelection>* selections) {
                if (!block.isValid()) return;
                for (int idx = 0; idx < ranges.size(); ++idx) {
                    const textcompare::InlineDifferenceRange& range = ranges.at(idx);
                    QTextEdit::ExtraSelection selection;
                    selection.cursor = QTextCursor(preview->document());
                    selection.cursor.setPosition(block.position() + range.start);
                    selection.cursor.setPosition(block.position() + range.start + range.length,
                                                 QTextCursor::KeepAnchor);
                    selection.format.setBackground(background);
                    selection.format.setForeground(foreground);
                    if (idx == activeInlineIdx) {
                        selection.format.setFontUnderline(true);
                        selection.format.setFontWeight(QFont::Bold);
                    }
                    selections->append(selection);
                }
            };
            addInline(leftPreview_, leftBlock, inlineDifference.rangesA,
                      inlineBg, inlineFg, &leftSelections);
            addInline(rightPreview_, rightBlock, inlineDifference.rangesB,
                      inlineBg, inlineFg, &rightSelections);
            if (!inlineDifference.rangesA.isEmpty()) {
                const int idxA = activeInlineIdx >= 0
                    ? qMin(activeInlineIdx, inlineDifference.rangesA.size() - 1) : 0;
                inlineStartA = inlineDifference.rangesA.at(idxA).start;
            }
            if (!inlineDifference.rangesB.isEmpty()) {
                const int idxB = activeInlineIdx >= 0
                    ? qMin(activeInlineIdx, inlineDifference.rangesB.size() - 1) : 0;
                inlineStartB = inlineDifference.rangesB.at(idxB).start;
            }

            const textcompare::InlineDifferenceRange firstA = inlineDifference.rangesA.isEmpty()
                ? textcompare::InlineDifferenceRange() : inlineDifference.rangesA.first();
            const textcompare::InlineDifferenceRange firstB = inlineDifference.rangesB.isEmpty()
                ? textcompare::InlineDifferenceRange() : inlineDifference.rangesB.first();
            const QString columnA = firstA.length == 0 ? text("-")
                : QStringLiteral("%1-%2").arg(firstA.start + 1).arg(firstA.start + firstA.length);
            const QString columnB = firstB.length == 0 ? text("-")
                : QStringLiteral("%1-%2").arg(firstB.start + 1).arg(firstB.start + firstB.length);
            const QString detail = text("当前行内差异：%1 段 · A 列 %2 · B 列 %3%4")
                .arg(segmentCount)
                .arg(columnA)
                .arg(columnB)
                .arg(inlineDifference.boundedFallback ? text(" · 超长范围已采用有界高亮") : QString());
            differenceDetailLabel_->setText(detail);
            differenceDetailLabel_->setToolTip(detail);
        } else {
            currentInlineDiff_ = textcompare::InlineDifference();
            currentInlineIndex_ = -1;
            updateInlineNavControls();
            differenceDetailLabel_->setText(current.kind == textcompare::LeftOnly
                ? text("当前差异详情：整行仅左侧存在")
                : text("当前差异详情：整行仅右侧存在"));
            differenceDetailLabel_->setToolTip(differenceDetailLabel_->text());
        }
        differenceDetailLabel_->hide();
    }
    leftPreview_->setExtraSelections(leftSelections);
    rightPreview_->setExtraSelections(rightSelections);
    if (!moveCursor || row < 0 || row >= differences_.size()) return;
    navigatingDifference_ = true;
    const textcompare::TextDifference& selectedDiff = differences_.at(row);
    if (previewDocumentsLoaded_ && differenceBlockA_.value(row, -1) >= 0
        && (!inlineEditing_ || selectedDiff.lineA > 0)) {
        QTextCursor cursor(leftPreview_->document()->findBlockByNumber(
            differenceBlockA_.at(row)));
        if (inlineStartA >= 0) cursor.setPosition(cursor.position() + inlineStartA);
        leftPreview_->setTextCursor(cursor);
        leftPreview_->centerCursor();
    }
    if (previewDocumentsLoaded_ && differenceBlockB_.value(row, -1) >= 0
        && (!inlineEditing_ || selectedDiff.lineB > 0)) {
        QTextCursor cursor(rightPreview_->document()->findBlockByNumber(
            differenceBlockB_.at(row)));
        if (inlineStartB >= 0) cursor.setPosition(cursor.position() + inlineStartB);
        rightPreview_->setTextCursor(cursor);
        rightPreview_->centerCursor();
    }
    navigatingDifference_ = false;
}
