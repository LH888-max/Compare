#include "textcomparedialog_internal.h"
#include "textrulepresets.h"

using namespace textcomparedialog_detail;

void TextCompareDialog::showDifferencePreview(int row, bool moveCursor)
{
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (!previewDocumentsLoaded_) {
            if (comparisonAvailable_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty()
                && QFileInfo::exists(comparedLeftPath_) && QFileInfo::exists(comparedRightPath_)) {
                requestLargeFileWindowAtOffset(0, 0, 1, 1, -1);
            } else {
                leftPreview_->clear();
                rightPreview_->clear();
            }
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
        leftPreview_->setProperty("inlineHighlightedRowCount", 0);
        rightPreview_->setProperty("inlineHighlightedRowCount", 0);
        setLineDetails(-1);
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
    largeWindowTargetBlockA_ = 0;
    largeWindowTargetBlockB_ = 0;
    leftPreview_->setPlainText(difference.textA);
    rightPreview_->setPlainText(difference.textB);
    leftPreview_->setSourceLines(QVector<quint64>(1, difference.lineA));
    rightPreview_->setSourceLines(QVector<quint64>(1, difference.lineB));
    applyDifferenceHighlights(row, moveCursor);
    updateOverviewViewport();
    updateCopyActions();
    requestLargeFileWindowForRow(row);
}

bool TextCompareDialog::loadPreviewDocuments()
{
    previewReadOnlyFallback_ = false;
    if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->setFilePath(comparedLeftPath_);
    if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->setFilePath(comparedRightPath_);
    updateRulerFormatLabels();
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
    const auto loadSide = [this](const QString& path,
                                 const QString& overrideEnc,
                                 textedit::TextDocumentSnapshot* snap) -> bool {
        QString err;
        if (textcompare::isDocumentTextPath(path)) {
            if (!textcompare::extractDocumentText(path, &snap->text, &err)) return false;
            snap->path = path;
            snap->encoding = textcodec::Encoding::Utf8;
            snap->lineEnding = QByteArray("\n");
            previewReadOnlyFallback_ = true;
            return true;
        }
        if (textedit::loadTextDocument(path, kMaximumPreviewBytes, snap, &err, overrideEnc)) {
            if (snap->encoding == textcodec::Encoding::Windows1252) {
                previewReadOnlyFallback_ = true;
            }
            return true;
        }
        if (overrideEnc.trimmed().isEmpty()
            && textedit::loadTextDocument(path, kMaximumPreviewBytes, snap, &err,
                                          QStringLiteral("windows-1252"))) {
            previewReadOnlyFallback_ = true;
            return true;
        }
        return false;
    };
    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    if (!loadSide(comparedLeftPath_, leftEncodingOverride_, &left)
        || !loadSide(comparedRightPath_, rightEncodingOverride_, &right)) {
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
    bool leftTruncated = false;
    bool rightTruncated = false;
    const QString displayLeft = truncateLongLinesForPreview(left.text, &leftTruncated);
    const QString displayRight = truncateLongLinesForPreview(right.text, &rightTruncated);
    if (leftTruncated || rightTruncated) {
        previewReadOnlyFallback_ = true;
    }
    updateStructuredUi();
    if (!maxDifferencesReached_) {
        QVector<textcompare::TextDifference> uniqueDiffs;
        QVector<int> origToUnique(differences_.size(), -1);
        uniqueDiffs.reserve(differences_.size());
        quint64 maxLineA = 0;
        quint64 maxLineB = 0;
        for (int i = 0; i < differences_.size(); ++i) {
            const textcompare::TextDifference& d = differences_.at(i);
            const bool overlapsA = (d.lineA != 0 && d.lineA <= maxLineA);
            const bool overlapsB = (d.lineB != 0 && d.lineB <= maxLineB);
            if (!uniqueDiffs.isEmpty() && (overlapsA || overlapsB)) {
                origToUnique[i] = uniqueDiffs.size() - 1;
                if (d.lineA > maxLineA) maxLineA = d.lineA;
                if (d.lineB > maxLineB) maxLineB = d.lineB;
                continue;
            }
            origToUnique[i] = uniqueDiffs.size();
            uniqueDiffs.append(d);
            if (d.lineA > maxLineA) maxLineA = d.lineA;
            if (d.lineB > maxLineB) maxLineB = d.lineB;
        }
        AlignedTextPreview aligned = alignTextPreview(displayLeft, displayRight, uniqueDiffs);
        const bool manualAlignmentValid = manualAlignments_.isEmpty()
            || applyManualAlignments(&aligned, manualAlignments_);
        if (aligned.valid && manualAlignmentValid) {
            leftPreview_->setPlainText(aligned.textA);
            rightPreview_->setPlainText(aligned.textB);
            leftPreview_->setSourceLines(aligned.linesA);
            rightPreview_->setSourceLines(aligned.linesB);
            differenceBlockA_.resize(differences_.size());
            differenceBlockB_.resize(differences_.size());
            for (int i = 0; i < differences_.size(); ++i) {
                const int u = origToUnique.at(i);
                differenceBlockA_[i] = aligned.differenceBlocksA.value(u, -1);
                differenceBlockB_[i] = aligned.differenceBlocksB.value(u, -1);
            }
            invalidateInlineDiffCache();
            return true;
        }
    }

    leftPreview_->setPlainText(displayLeft);
    rightPreview_->setPlainText(displayRight);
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
    invalidateInlineDiffCache();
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
        const int blockA = previewDocumentsLoaded_
            ? differenceBlockA_.value(i, -1)
            : (i == currentDifference_ ? (largeWindowTargetBlockA_ >= 0 ? largeWindowTargetBlockA_ : 0) : -1);
        const int blockB = previewDocumentsLoaded_
            ? differenceBlockB_.value(i, -1)
            : (i == currentDifference_ ? (largeWindowTargetBlockB_ >= 0 ? largeWindowTargetBlockB_ : 0) : -1);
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
    scheduleWrapHeightSync();
    refreshViewportHighlights();
}

void TextCompareDialog::updateOverviewViewport()
{
    if (!overviewUsesPreviewLines_ || !previewDocumentsLoaded_) {
        // In large-file windowed mode, the async window loader owns the byte-range overview viewport.
        return;
    }
    const quint64 totalUnits = static_cast<quint64>((std::max)(
        leftPreview_->document()->blockCount(),
        rightPreview_->document()->blockCount()));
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
        : clipTooltipText(text("A 行 %1：%2").arg(lineText(difference.lineA),
                                                  showHex ? leftValue : leftText)));
    rightLineDetailLabel_->setToolTip(showAlignment ? detailToolTip
        : clipTooltipText(text("B 行 %1：%2").arg(lineText(difference.lineB),
                                                  showHex ? rightValue : rightText)));
    if (detailAlignView_) {
        const QString detailLeft = clipDetailLine(leftText);
        const QString detailRight = clipDetailLine(rightText);
        const QString fullA = difference.lineA == 0 ? text("<缺失>") : detailLeft;
        const QString fullB = difference.lineB == 0 ? text("<缺失>") : detailRight;
        const QString movedTag = difference.moved
            ? text("[已移动↔L%1] ").arg(difference.movedPairLine)
            : QString();
        const QString prefixA = movedTag + text("A %1 | ").arg(lineText(difference.lineA));
        const QString prefixB = movedTag + text("B %1 | ").arg(lineText(difference.lineB));
        detailAlignView_->setPlainText(prefixA + fullA + QLatin1Char('\n') + prefixB + fullB);
        QList<QTextEdit::ExtraSelection> sels;
        if (difference.lineA > 0 && difference.lineB > 0) {
            const textcompare::InlineDifference rawInl = textcompare::compareInlineText(
                detailLeft, detailRight, comparedOptions_);
            const textcompare::InlineDifference inl = difference.minor
                ? rawInl
                : textcompare::filterInlineByUnimportantRules(
                    detailLeft, detailRight, rawInl, comparedOptions_.ignorePatterns);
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
    const bool validRow = currentDifference_ >= 0 && currentDifference_ < differences_.size();
    const bool canEditLine = inlineEditing_ && previewDocumentsLoaded_ && validRow && !isComparisonRunning();
    const bool hasLeftLine = canEditLine && differences_.at(currentDifference_).lineA > 0;
    const bool hasRightLine = canEditLine && differences_.at(currentDifference_).lineB > 0;
    const bool canInlineCopy = hasLeftLine && hasRightLine && total > 0;
    if (prevInlineDiffButton_) {
        prevInlineDiffButton_->setEnabled(hasMultiple);
        prevInlineDiffButton_->setVisible(hasMultiple);
    }
    if (nextInlineDiffButton_) {
        nextInlineDiffButton_->setEnabled(hasMultiple);
        nextInlineDiffButton_->setVisible(hasMultiple);
    }
    if (copyInlineLeftToRightButton_) {
        copyInlineLeftToRightButton_->setEnabled(canInlineCopy);
        copyInlineLeftToRightButton_->setVisible(canInlineCopy);
    }
    if (copyInlineRightToLeftButton_) {
        copyInlineRightToLeftButton_->setEnabled(canInlineCopy);
        copyInlineRightToLeftButton_->setVisible(canInlineCopy);
    }
    if (editDetailLeftButton_) {
        editDetailLeftButton_->setEnabled(hasLeftLine);
        editDetailLeftButton_->setVisible(hasLeftLine);
    }
    if (editDetailRightButton_) {
        editDetailRightButton_->setEnabled(hasRightLine);
        editDetailRightButton_->setVisible(hasRightLine);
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
        const bool showHeaderControls = hasMultiple || canInlineCopy || hasLeftLine || hasRightLine;
        detailArea_->setFixedHeight(showHeaderControls ? 124 : 104);
    }
}

void TextCompareDialog::copyCurrentInlineSegment(bool leftToRight)
{
    if (!inlineEditing_ || !previewDocumentsLoaded_ || isComparisonRunning()
        || currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return;
    }
    const textcompare::TextDifference& diff = differences_.at(currentDifference_);
    if (diff.lineA == 0 || diff.lineB == 0) return;
    const int blkNumA = differenceBlockA_.value(currentDifference_, -1);
    const int blkNumB = differenceBlockB_.value(currentDifference_, -1);
    const QTextBlock blockA = leftPreview_->document()->findBlockByNumber(blkNumA);
    const QTextBlock blockB = rightPreview_->document()->findBlockByNumber(blkNumB);
    if (!blockA.isValid() || !blockB.isValid()) return;

    const QString textA = blockA.text();
    const QString textB = blockB.text();
    const textcompare::InlineDifference inl = textcompare::compareInlineText(textA, textB, comparedOptions_);
    const int total = qMax(inl.rangesA.size(), inl.rangesB.size());
    if (total <= 0) return;
    const int segIdx = qBound(0, currentInlineIndex_ < 0 ? 0 : currentInlineIndex_, total - 1);

    const bool hasA = segIdx < inl.rangesA.size();
    const bool hasB = segIdx < inl.rangesB.size();
    using RangeType = decltype(inl.rangesA)::value_type;
    const RangeType rA = hasA ? inl.rangesA.at(segIdx) : RangeType{};
    const RangeType rB = hasB ? inl.rangesB.at(segIdx) : RangeType{};

    TextPreviewEdit* targetEdit = leftToRight ? rightPreview_ : leftPreview_;
    const QTextBlock targetBlock = leftToRight ? blockB : blockA;
    const QString replacement = leftToRight
        ? (hasA ? textA.mid(rA.start, rA.length) : QString())
        : (hasB ? textB.mid(rB.start, rB.length) : QString());
    const bool leftToRightInsertion = leftToRight && hasA && !hasB;
    const bool rightToLeftInsertion = !leftToRight && hasB && !hasA;
    int dstStart = 0;
    int dstLen = 0;
    if (leftToRight) {
        if (hasB) {
            dstStart = rB.start;
            dstLen = rB.length;
        } else if (leftToRightInsertion) {
            // Derive insertion position in B from preceding equal span after previous range.
            int prevEndA = 0;
            int prevEndB = 0;
            if (segIdx > 0 && segIdx - 1 < inl.rangesA.size()) {
                prevEndA = inl.rangesA.at(segIdx - 1).start + inl.rangesA.at(segIdx - 1).length;
            }
            if (segIdx > 0 && segIdx - 1 < inl.rangesB.size()) {
                prevEndB = inl.rangesB.at(segIdx - 1).start + inl.rangesB.at(segIdx - 1).length;
            }
            dstStart = qBound(0, prevEndB + qMax(0, rA.start - prevEndA), targetBlock.text().size());
            dstLen = 0;
        }
    } else {
        if (hasA) {
            dstStart = rA.start;
            dstLen = rA.length;
        } else if (rightToLeftInsertion) {
            int prevEndA = 0;
            int prevEndB = 0;
            if (segIdx > 0 && segIdx - 1 < inl.rangesA.size()) {
                prevEndA = inl.rangesA.at(segIdx - 1).start + inl.rangesA.at(segIdx - 1).length;
            }
            if (segIdx > 0 && segIdx - 1 < inl.rangesB.size()) {
                prevEndB = inl.rangesB.at(segIdx - 1).start + inl.rangesB.at(segIdx - 1).length;
            }
            dstStart = qBound(0, prevEndA + qMax(0, rB.start - prevEndB), targetBlock.text().size());
            dstLen = 0;
        }
    }

    const int safeStart = qBound(0, dstStart, targetBlock.text().size());
    const int safeEnd = qBound(safeStart, safeStart + dstLen, targetBlock.text().size());
    QTextCursor cur(targetEdit->document());
    cur.beginEditBlock();
    cur.setPosition(targetBlock.position() + safeStart);
    cur.setPosition(targetBlock.position() + safeEnd, QTextCursor::KeepAnchor);
    cur.insertText(replacement);
    cur.endEditBlock();
    targetEdit->setTextCursor(cur);
    statusLabel_->setText(leftToRight
        ? text("已将当前行内差异片段采纳到右侧（可 Ctrl+Z 撤销）。")
        : text("已将当前行内差异片段采纳到左侧（可 Ctrl+Z 撤销）。"));
}

void TextCompareDialog::editCurrentDetailLine(bool rightSide)
{
    if (!inlineEditing_ || !previewDocumentsLoaded_ || isComparisonRunning()
        || currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return;
    }
    const textcompare::TextDifference& diff = differences_.at(currentDifference_);
    const quint64 lineNo = rightSide ? diff.lineB : diff.lineA;
    if (lineNo == 0) return;
    const int blkNum = rightSide
        ? differenceBlockB_.value(currentDifference_, -1)
        : differenceBlockA_.value(currentDifference_, -1);
    TextPreviewEdit* targetEdit = rightSide ? rightPreview_ : leftPreview_;
    const QTextBlock block = targetEdit->document()->findBlockByNumber(blkNum);
    if (!block.isValid()) return;

    const QString currentText = block.text();
    bool ok = false;
    const QString updated = QInputDialog::getText(
        this,
        rightSide ? text("就地编辑右侧第 %1 行").arg(lineNo) : text("就地编辑左侧第 %1 行").arg(lineNo),
        text("完整行内容（确认后直接更新主窗格，支持 Ctrl+Z 撤销）："),
        QLineEdit::Normal,
        currentText,
        &ok);
    if (!ok || updated == currentText) return;

    QTextCursor cur(targetEdit->document());
    cur.beginEditBlock();
    cur.setPosition(block.position());
    cur.setPosition(block.position() + currentText.size(), QTextCursor::KeepAnchor);
    cur.insertText(updated);
    cur.endEditBlock();
    targetEdit->setTextCursor(cur);
    statusLabel_->setText(rightSide
        ? text("已更新右侧第 %1 行内容（可 Ctrl+Z 撤销）。").arg(lineNo)
        : text("已更新左侧第 %1 行内容（可 Ctrl+Z 撤销）。").arg(lineNo));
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
        const int blkNumA = previewDocumentsLoaded_
            ? differenceBlockA_.value(currentDifference_, -1)
            : (largeWindowTargetBlockA_ >= 0 ? largeWindowTargetBlockA_ : 0);
        const QTextBlock blockA = leftPreview_->document()->findBlockByNumber(blkNumA);
        if (blockA.isValid()) {
            QTextCursor c(blockA);
            c.setPosition(blockA.position() + qBound(0, rA.start, blockA.text().size()));
            leftPreview_->setTextCursor(c);
            leftPreview_->ensureCursorVisible();
        }
        leftRulerLabel_->setText(text("%1:%2")
            .arg(differences_.at(currentDifference_).lineA)
            .arg(rA.start + 1));
    }
    if (idxB >= 0) {
        const auto& rB = currentInlineDiff_.rangesB.at(idxB);
        const int blkNumB = previewDocumentsLoaded_
            ? differenceBlockB_.value(currentDifference_, -1)
            : (largeWindowTargetBlockB_ >= 0 ? largeWindowTargetBlockB_ : 0);
        const QTextBlock blockB = rightPreview_->document()->findBlockByNumber(blkNumB);
        if (blockB.isValid()) {
            QTextCursor c(blockB);
            c.setPosition(blockB.position() + qBound(0, rB.start, blockB.text().size()));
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
            case textcompare::StructuredFormat::Yaml: fmtName = QStringLiteral("YAML"); break;
            case textcompare::StructuredFormat::Toml: fmtName = QStringLiteral("TOML"); break;
            case textcompare::StructuredFormat::Xml:  fmtName = QStringLiteral("XML"); break;
            case textcompare::StructuredFormat::Ini:  fmtName = QStringLiteral("INI"); break;
            default: fmtName = textcompare::structuredFormatLabel(activeStructuredFormat_); break;
            }
            structuredBadgeLabel_->setText(text("结构化：%1").arg(fmtName));
            structuredBadgeLabel_->setToolTip(
                text("当前已按 %1 规范化排序与缩进对比，可通过“导出规范化文件”保存规范化结果或切换“树形语义”视图").arg(fmtName));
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

void TextCompareDialog::toggleStructuredTreeMode(bool enabled)
{
    if (!viewStack_ || !structuredTreePanel_) return;
    if (structuredTreeMode_ == enabled) {
        if (structuredTreeToggle_ && structuredTreeToggle_->isChecked() != enabled) {
            QSignalBlocker b(structuredTreeToggle_);
            structuredTreeToggle_->setChecked(enabled);
        }
        if (structuredTreeToggleAction_ && structuredTreeToggleAction_->isChecked() != enabled) {
            QSignalBlocker b(structuredTreeToggleAction_);
            structuredTreeToggleAction_->setChecked(enabled);
        }
        return;
    }
    if (!enabled && (structuredTreePanel_->hasDirtySide(false) || structuredTreePanel_->hasDirtySide(true))) {
        const auto choice = QMessageBox::question(
            this, text("未保存的语义合并"),
            text("树形语义视图中存在未保存的节点合并修改，切回纯文本视图前是否保存？"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (choice == QMessageBox::Cancel) {
            if (structuredTreeToggle_) { QSignalBlocker b(structuredTreeToggle_); structuredTreeToggle_->setChecked(true); }
            if (structuredTreeToggleAction_) { QSignalBlocker b(structuredTreeToggleAction_); structuredTreeToggleAction_->setChecked(true); }
            return;
        }
        if (choice == QMessageBox::Save) {
            bool ok = true;
            if (structuredTreePanel_->hasDirtySide(false)) ok = saveStructuredTreeSide(false) && ok;
            if (structuredTreePanel_->hasDirtySide(true)) ok = saveStructuredTreeSide(true) && ok;
            if (!ok) {
                if (structuredTreeToggle_) { QSignalBlocker b(structuredTreeToggle_); structuredTreeToggle_->setChecked(true); }
                if (structuredTreeToggleAction_) { QSignalBlocker b(structuredTreeToggleAction_); structuredTreeToggleAction_->setChecked(true); }
                return;
            }
        } else if (choice == QMessageBox::Discard) {
            structuredTreePanel_->clear();
            emit inlineDirtyChanged(hasUnsavedChanges());
        }
    }

    const bool hadSavedChanges = !enabled && structuredTreeMode_ && structuredTreeSaved_;
    structuredTreeMode_ = enabled;
    if (enabled) structuredTreeSaved_ = false;
    if (structuredTreeToggle_) {
        QSignalBlocker b(structuredTreeToggle_);
        structuredTreeToggle_->setChecked(enabled);
    }
    if (structuredTreeToggleAction_) {
        QSignalBlocker b(structuredTreeToggleAction_);
        structuredTreeToggleAction_->setChecked(enabled);
    }
    viewStack_->setCurrentIndex(enabled ? 1 : 0);
    if (enabled) {
        structuredTreePanel_->applyThemePalette();
        reloadStructuredTree();
    } else if (hadSavedChanges && comparisonAvailable_ && !isComparisonRunning()) {
        recompare();
    }
}

bool TextCompareDialog::reloadStructuredTree()
{
    if (!structuredTreePanel_) return false;
    const QString leftPath = !comparedLeftPath_.isEmpty() ? comparedLeftPath_ : inputPath(false);
    const QString rightPath = !comparedRightPath_.isEmpty() ? comparedRightPath_ : inputPath(true);
    QString leftRaw;
    QString rightRaw;
    if (inlineEditing_ && alignController_) {
        leftRaw = alignController_->realText(false);
        rightRaw = alignController_->realText(true);
    } else if (!inlineLeftSnapshot_.text.isEmpty() && inlineLeftSnapshot_.path == leftPath
               && inlineRightSnapshot_.path == rightPath) {
        leftRaw = inlineLeftSnapshot_.text;
        rightRaw = inlineRightSnapshot_.text;
    } else if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
        QString err;
        if (!textedit::loadTextDocument(leftPath, kMaximumPreviewBytes, &inlineLeftSnapshot_, &err, leftEncodingOverride_)
            || !textedit::loadTextDocument(rightPath, kMaximumPreviewBytes, &inlineRightSnapshot_, &err, rightEncodingOverride_)) {
            statusLabel_->setText(text("无法加载结构化树视图：") + err);
            return false;
        }
        leftRaw = inlineLeftSnapshot_.text;
        rightRaw = inlineRightSnapshot_.text;
    }
    const auto reqFmt = static_cast<textcompare::StructuredFormat>(
        structuredFormatCombo_->currentData().toInt());
    const bool ok = structuredTreePanel_->loadTexts(leftRaw, rightRaw, reqFmt, leftPath, rightPath);
    if (ok) {
        statusLabel_->setText(
            text("已进入原生树形语义对比视图（%1 处语义差异）。")
                .arg(structuredTreePanel_->totalLeafDiffs()));
    }
    return ok;
}

bool TextCompareDialog::saveStructuredTreeSide(bool rightSide)
{
    if (!structuredTreePanel_ || !structuredTreePanel_->isLoaded()) return false;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    QString serialized;
    QString err;
    bool usedFallback = false;
    if (!structuredTreePanel_->patchedText(rightSide, &serialized, &usedFallback, &err)) {
        statusLabel_->setText(sideName + text("保存准备失败：") + err);
        QMessageBox::critical(this, text("保存失败"), err);
        return false;
    }
    // Safety verification: re-parse output before touching disk (skip single-doc check for multi-doc YAML)
    const bool isMultiDocYaml = (structuredTreePanel_->activeFormat() == textcompare::StructuredFormat::Yaml
                                 && structuredTreePanel_->yamlDocCount() > 1);
    if (!isMultiDocYaml) {
        semantic::Document verifyDoc;
        if (!semantic::parseDocument(serialized, structuredTreePanel_->activeFormat(), &verifyDoc)) {
            const QString msg = text("合并后的 %1 内容语法校验未通过，已取消写盘：%2")
                                    .arg(sideName, verifyDoc.error);
            statusLabel_->setText(msg);
            QMessageBox::critical(this, text("保存失败"), msg);
            return false;
        }
    } else {
        QVector<semantic::YamlDocSlice> verifySlices;
        if (!semantic::splitYamlDocuments(serialized, &verifySlices) || verifySlices.isEmpty()) {
            const QString msg = text("合并后的 %1 多文档 YAML 校验未通过，已取消写盘。").arg(sideName);
            statusLabel_->setText(msg);
            QMessageBox::critical(this, text("保存失败"), msg);
            return false;
        }
        for (const semantic::YamlDocSlice& slice : verifySlices) {
            if (slice.rawText.trimmed().isEmpty()) continue;
            semantic::Document verifyDoc;
            if (!semantic::parseDocument(slice.rawText, textcompare::StructuredFormat::Yaml, &verifyDoc)) {
                const QString msg = text("合并后的 %1 多文档 YAML（第 %2 份）语法校验未通过，已取消写盘：%3")
                                        .arg(sideName)
                                        .arg(slice.index + 1)
                                        .arg(verifyDoc.error);
                statusLabel_->setText(msg);
                QMessageBox::critical(this, text("保存失败"), msg);
                return false;
            }
        }
    }

    textedit::TextDocumentSnapshot* snapshot = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    if (snapshot->path.isEmpty()) {
        const QString targetPath = QFileDialog::getSaveFileName(
            this, text("保存") + sideName + text("结构化文件"),
            rightSide ? inputPath(true) : inputPath(false),
            text("结构化文件 (*.json *.jsonc *.yaml *.yml *.toml *.xml *.ini);;所有文件 (*.*)"));
        if (targetPath.isEmpty()) return false;
        if (!textedit::saveTextDocumentAs(targetPath, snapshot, serialized, &err)) {
            statusLabel_->setText(sideName + text("保存失败：") + err);
            QMessageBox::critical(this, text("保存失败"), err);
            return false;
        }
        setInputPath(rightSide, targetPath);
        if (rightSide) comparedRightPath_ = targetPath;
        else comparedLeftPath_ = targetPath;
    } else {
        if (!textedit::saveTextDocument(snapshot, serialized, &err)) {
            statusLabel_->setText(sideName + text("保存失败：") + err);
            QMessageBox::critical(this, text("保存失败"), err);
            return false;
        }
    }
    snapshot->text = serialized;
    structuredTreeSaved_ = true;
    structuredTreePanel_->markSideSaved(rightSide);
    if (TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_) {
        if (editor->document()) {
            editor->document()->setModified(false);
        }
    }
    if (rightSide) rightMetadataLabel_->setText(fileMetadataText(comparedRightPath_));
    else leftMetadataLabel_->setText(fileMetadataText(comparedLeftPath_));
    emit inlineDirtyChanged(hasUnsavedChanges());
    statusLabel_->setText(usedFallback
        ? sideName + text("结构化文件已保留原编码安全保存（部分结构变更已规范化格式）。")
        : sideName + text("结构化文件已保留原编码、注释与格式安全保存。"));
    return true;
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
                                 text("当前未处于 JSON / YAML / TOML / XML / INI 结构化对比状态。"));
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
