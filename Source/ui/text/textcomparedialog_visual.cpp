#include "textcomparedialog_internal.h"
#include "textrulepresets.h"

#include <memory>

using namespace textcomparedialog_detail;

namespace {

constexpr int kMaxInlineCacheEntries = 2048;
constexpr int kMaxVisibleInlineRows = 256;

QColor softModifiedLineBg(const QColor& baseDiffColor, bool dark)
{
    QColor soft = baseDiffColor;
    soft.setAlpha(dark ? 145 : 115);
    return soft;
}

QColor highContrastInlineBg(bool minor, bool dark)
{
    if (!dark) {
        return minor ? QColor(214, 233, 255) : QColor(254, 202, 202);
    }
    return apptheme::diffColor(
        minor ? apptheme::DiffColorRole::MinorDiff : apptheme::DiffColorRole::Different, dark);
}

QColor highContrastInlineFg(bool minor, bool dark)
{
    if (minor) {
        return dark ? QColor(125, 211, 252) : QColor(29, 78, 216);
    }
    return dark ? QColor(255, 138, 138) : QColor(185, 28, 28);
}

QVector<quint8> mapSourceEndingsToVisual(const TextPreviewEdit* preview,
                                         const QVector<quint8>& sourceEndings,
                                         quint8 defaultEnding)
{
    QVector<quint8> visual;
    if (!preview) return visual;
    const int blocks = preview->document()->blockCount();
    visual.resize(blocks);
    for (int b = 0; b < blocks; ++b) {
        const quint64 srcLine = preview->sourceLineAt(b);
        if (srcLine == 0) {
            visual[b] = textwindow::LineEndingNone;
            continue;
        }
        const int idx = static_cast<int>(srcLine - 1);
        if (idx >= 0 && idx < sourceEndings.size()) {
            visual[b] = sourceEndings.at(idx);
        } else {
            visual[b] = (b + 1 < blocks) ? defaultEnding : textwindow::LineEndingNone;
        }
    }
    return visual;
}

} // namespace

void TextCompareDialog::invalidateInlineDiffCache()
{
    inlineDiffCache_.clear();
}

void TextCompareDialog::refreshViewportHighlights()
{
    if (!previewDocumentsLoaded_ || differences_.isEmpty() || applyingInlineDocument_) {
        return;
    }
    applyDifferenceHighlights(currentDifference_, false);
}

void TextCompareDialog::syncLineEndingsToPreviews()
{
    if (!previewDocumentsLoaded_) return;
    const auto computeSideEndings = [](const TextPreviewEdit* preview,
                                       const textedit::TextDocumentSnapshot& snap) -> QVector<quint8> {
        const quint8 defKind = textwindow::lineEndingKindFromBytes(
            snap.lineEnding.isEmpty() ? QByteArray("\n") : snap.lineEnding);
        // When edited in-memory or saved via saveTextDocumentAs (which stores \n-normalized text),
        // or when snapshot text no longer carries raw CR bytes for a CRLF file, use uniform default ending.
        const bool useUniform = (preview && preview->document()->isModified())
            || (defKind == textwindow::LineEndingCrLf && !snap.text.contains(QLatin1Char('\r')));
        if (useUniform) {
            return QVector<quint8>();
        }
        return textwindow::extractPerLineEndings(snap.text);
    };
    sourceLineEndingsLeft_ = computeSideEndings(leftPreview_, inlineLeftSnapshot_);
    sourceLineEndingsRight_ = computeSideEndings(rightPreview_, inlineRightSnapshot_);
    const quint8 defLeft = textwindow::lineEndingKindFromBytes(
        inlineLeftSnapshot_.lineEnding.isEmpty() ? QByteArray("\n") : inlineLeftSnapshot_.lineEnding);
    const quint8 defRight = textwindow::lineEndingKindFromBytes(
        inlineRightSnapshot_.lineEnding.isEmpty() ? QByteArray("\n") : inlineRightSnapshot_.lineEnding);
    leftPreview_->setLineEndings(
        mapSourceEndingsToVisual(leftPreview_, sourceLineEndingsLeft_, defLeft), defLeft);
    rightPreview_->setLineEndings(
        mapSourceEndingsToVisual(rightPreview_, sourceLineEndingsRight_, defRight), defRight);
}

void TextCompareDialog::scheduleWrapHeightSync()
{
    if (!wrapSyncTimer_) return;
    if (!wordWrapAction_ || !wordWrapAction_->isChecked()) {
        wrapSyncTimer_->stop();
        syncSoftWrapHeights();
        return;
    }
    wrapSyncTimer_->start(0);
}

void TextCompareDialog::syncSoftWrapHeights()
{
    const bool wrapOn = wordWrapAction_ && wordWrapAction_->isChecked();
    textwrap::synchronizeWrappedPair(leftPreview_, rightPreview_, wrapOn);
    if (gutter_) gutter_->refreshLayout();
    leftPreview_->placeCopy();
    rightPreview_->placeCopy();
}

void TextCompareDialog::syncWrappedVerticalScroll(TextPreviewEdit* src, TextPreviewEdit* dst)
{
    if (!src || !dst) return;
    const bool wrapOn = wordWrapAction_ && wordWrapAction_->isChecked();
    if (wrapOn && src->document()->blockCount() == dst->document()->blockCount()) {
        auto* srcLayout = dynamic_cast<SyncedWrapLayout*>(src->document()->documentLayout());
        auto* dstLayout = dynamic_cast<SyncedWrapLayout*>(dst->document()->documentLayout());
        const int srcVal = src->verticalScrollBar()->value();
        const int srcMax = src->verticalScrollBar()->maximum();
        const int dstMax = dst->verticalScrollBar()->maximum();
        if (srcLayout && dstLayout) {
            int subLine = 0;
            const int blk = srcLayout->blockForVisualLine(srcVal, &subLine);
            const QTextBlock srcBlock = src->document()->findBlockByNumber(blk);
            const QTextBlock dstBlock = dst->document()->findBlockByNumber(blk);
            const int srcNat = (srcBlock.isValid() && srcBlock.layout() && srcBlock.layout()->lineCount() > 0)
                ? srcBlock.layout()->lineCount() : 1;
            const int dstNat = (dstBlock.isValid() && dstBlock.layout() && dstBlock.layout()->lineCount() > 0)
                ? dstBlock.layout()->lineCount() : 1;
            const int minNat = (std::min)(srcNat, dstNat);
            int alignedVal = srcVal;
            if (subLine >= minNat) {
                const bool scrollingUp = srcVal < lastWrapScrollVal_;
                const int nextBlkVal = (blk + 1 < src->document()->blockCount())
                    ? srcLayout->visualLineForBlock(blk + 1) : srcLayout->visualLineForBlock(blk);
                if (!scrollingUp && nextBlkVal <= (std::min)(srcMax, dstMax)) {
                    alignedVal = nextBlkVal;
                } else {
                    alignedVal = srcLayout->visualLineForBlock(blk);
                }
            }
            const int clampedSrc = qBound(0, alignedVal, srcMax);
            const int clampedDst = qBound(0, alignedVal, dstMax);
            if (src->verticalScrollBar()->value() != clampedSrc) {
                src->verticalScrollBar()->setValue(clampedSrc);
            }
            dst->verticalScrollBar()->setValue(clampedDst);
            lastWrapScrollVal_ = clampedSrc;
            return;
        }
        dst->verticalScrollBar()->setValue(qBound(0, srcVal, dstMax));
        lastWrapScrollVal_ = srcVal;
        return;
    }
    const int sourceMaximum = src->verticalScrollBar()->maximum();
    const int targetMaximum = dst->verticalScrollBar()->maximum();
    const int value = src->verticalScrollBar()->value();
    dst->verticalScrollBar()->setValue(
        sourceMaximum == 0 ? 0
                           : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
}

void TextCompareDialog::setInlineNavigationPending(bool pending)
{
    inlineRecomparePending_ = pending;
    const bool allowNav = !pending && !isComparisonRunning() && !differences_.isEmpty();
    if (previousSectionAction_) previousSectionAction_->setEnabled(allowNav);
    if (nextSectionAction_) nextSectionAction_->setEnabled(allowNav);
    if (previousDifferenceAction_) previousDifferenceAction_->setEnabled(allowNav);
    if (nextDifferenceAction_) nextDifferenceAction_->setEnabled(allowNav);
    updateCopyActions();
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
    const QColor differenceText = dark ? QColor(255, 138, 138) : QColor(185, 28, 28);
    const QColor minorBackground = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    const QColor minorText = dark ? QColor(125, 211, 252) : QColor(29, 78, 216);

    const auto addLineSelection = [](QPlainTextEdit* preview,
                                     int blockNumber,
                                     const QColor& color,
                                     const QColor& foreground,
                                     bool missing,
                                     QList<QTextEdit::ExtraSelection>* selections) {
        if (blockNumber < 0 || blockNumber >= preview->document()->blockCount()) return;
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(preview->document()->findBlockByNumber(blockNumber));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.format.setBackground(missing
            ? QBrush(QColor(155, 155, 155), Qt::BDiagPattern)
            : QBrush(color));
        if (!missing && foreground.isValid()) {
            selection.format.setForeground(foreground);
        }
        selections->append(selection);
    };

    const auto addInlineRanges = [](QPlainTextEdit* preview,
                                    const QTextBlock& block,
                                    const QVector<textcompare::InlineDifferenceRange>& ranges,
                                    const QColor& background,
                                    const QColor& foreground,
                                    int activeInlineIdx,
                                    QList<QTextEdit::ExtraSelection>* selections) {
        if (!block.isValid()) return;
        const int blockLen = block.text().size();
        for (int idx = 0; idx < ranges.size(); ++idx) {
            const textcompare::InlineDifferenceRange& range = ranges.at(idx);
            const int s = qBound(0, range.start, blockLen);
            const int e = qBound(s, range.start + range.length, blockLen);
            if (e <= s) continue;
            QTextEdit::ExtraSelection selection;
            selection.cursor = QTextCursor(preview->document());
            selection.cursor.setPosition(block.position() + s);
            selection.cursor.setPosition(block.position() + e, QTextCursor::KeepAnchor);
            selection.format.setBackground(background);
            selection.format.setForeground(foreground);
            if (idx == activeInlineIdx) {
                selection.format.setFontUnderline(true);
                selection.format.setFontWeight(QFont::Bold);
            }
            selections->append(selection);
        }
    };

    const auto computeInlineForRow = [this](int diffRow,
                                            const QTextBlock& leftBlock,
                                            const QTextBlock& rightBlock) -> textcompare::InlineDifference {
        if (inlineDiffCache_.contains(diffRow)) {
            return inlineDiffCache_.value(diffRow);
        }
        const textcompare::TextDifference& d = differences_.at(diffRow);
        const QString leftText = leftBlock.isValid() ? leftBlock.text() : d.textA;
        const QString rightText = rightBlock.isValid() ? rightBlock.text() : d.textB;
        if (leftText.size() > 16384 || rightText.size() > 16384) {
            return textcompare::InlineDifference();
        }
        const textcompare::TextCompareOptions inlineOpts = d.minor
            ? textcompare::TextCompareOptions() : comparedOptions_;
        const textcompare::InlineDifference rawInline = textcompare::compareInlineText(
            leftText, rightText, inlineOpts);
        const textcompare::InlineDifference filtered = d.minor
            ? rawInline
            : textcompare::filterInlineByUnimportantRules(
                leftText, rightText, rawInline, comparedOptions_.ignorePatterns);
        if (inlineDiffCache_.size() >= kMaxInlineCacheEntries) {
            inlineDiffCache_.clear();
        }
        inlineDiffCache_.insert(diffRow, filtered);
        return filtered;
    };

    int inlineHighlightedRows = 0;

    if (previewDocumentsLoaded_) {
        int visFirstA = 0, visLastA = -1, visFirstB = 0, visLastB = -1;
        const bool hasVisA = leftPreview_->visibleBlockRange(&visFirstA, &visLastA);
        const bool hasVisB = rightPreview_->visibleBlockRange(&visFirstB, &visLastB);
        const int margin = 4;

        QSet<QPair<int, int>> seenBlocks;
        for (int i = 0; i < differences_.size(); ++i) {
            const textcompare::TextDifference& difference = differences_.at(i);
            const QColor rawBg = difference.minor ? minorBackground : differenceBackground;
            const QColor bg = difference.kind == textcompare::Modified
                ? softModifiedLineBg(rawBg, dark) : rawBg;
            const QColor fgBase = difference.minor ? minorText : differenceText;
            const QColor foreground = difference.kind == textcompare::Modified
                ? QColor() : fgBase;
            const int blkA = differenceBlockA_.value(i, -1);
            const int blkB = differenceBlockB_.value(i, -1);
            const QPair<int, int> blkKey(blkA, blkB);
            const bool duplicateBlock = seenBlocks.contains(blkKey);
            if (!duplicateBlock) {
                seenBlocks.insert(blkKey);
                addLineSelection(leftPreview_, blkA, bg, foreground, difference.lineA == 0, &leftSelections);
                addLineSelection(rightPreview_, blkB, bg, foreground, difference.lineB == 0, &rightSelections);
            }

            if (difference.kind != textcompare::Modified) continue;
            const bool isCurrent = (i == row);
            if (duplicateBlock && !isCurrent) continue;
            const bool inVisA = hasVisA && blkA >= (visFirstA - margin) && blkA <= (visLastA + margin);
            const bool inVisB = hasVisB && blkB >= (visFirstB - margin) && blkB <= (visLastB + margin);
            if (!isCurrent && !inVisA && !inVisB) continue;
            if (!isCurrent && inlineHighlightedRows >= kMaxVisibleInlineRows) continue;

            const QTextBlock leftBlock = leftPreview_->document()->findBlockByNumber(blkA);
            const QTextBlock rightBlock = rightPreview_->document()->findBlockByNumber(blkB);
            const textcompare::InlineDifference inl = computeInlineForRow(i, leftBlock, rightBlock);
            const int activeIdx = isCurrent ? currentInlineIndex_ : -1;
            const QColor inlineBg = highContrastInlineBg(difference.minor, dark);
            const QColor inlineFg = highContrastInlineFg(difference.minor, dark);

            if (isCurrent) {
                currentInlineDiff_ = inl;
                const int segCount = qMax(inl.rangesA.size(), inl.rangesB.size());
                if (segCount <= 0) {
                    currentInlineIndex_ = -1;
                } else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= segCount) {
                    currentInlineIndex_ = 0;
                }
                updateInlineNavControls();
            }

            const int effectiveActiveIdx = isCurrent ? currentInlineIndex_ : -1;
            addInlineRanges(leftPreview_, leftBlock, inl.rangesA,
                            inlineBg, inlineFg, effectiveActiveIdx, &leftSelections);
            addInlineRanges(rightPreview_, rightBlock, inl.rangesB,
                            inlineBg, inlineFg, effectiveActiveIdx, &rightSelections);
            if (!inl.rangesA.isEmpty() || !inl.rangesB.isEmpty()) {
                ++inlineHighlightedRows;
            }
            if (isCurrent) {
                if (!inl.rangesA.isEmpty()) {
                    const int idxA = effectiveActiveIdx >= 0
                        ? qMin(effectiveActiveIdx, inl.rangesA.size() - 1) : 0;
                    inlineStartA = inl.rangesA.at(idxA).start;
                }
                if (!inl.rangesB.isEmpty()) {
                    const int idxB = effectiveActiveIdx >= 0
                        ? qMin(effectiveActiveIdx, inl.rangesB.size() - 1) : 0;
                    inlineStartB = inl.rangesB.at(idxB).start;
                }
                const int segCount = qMax(inl.rangesA.size(), inl.rangesB.size());
                const textcompare::InlineDifferenceRange firstA = inl.rangesA.isEmpty()
                    ? textcompare::InlineDifferenceRange() : inl.rangesA.first();
                const textcompare::InlineDifferenceRange firstB = inl.rangesB.isEmpty()
                    ? textcompare::InlineDifferenceRange() : inl.rangesB.first();
                const QString colA = firstA.length == 0 ? text("-")
                    : QStringLiteral("%1-%2").arg(firstA.start + 1).arg(firstA.start + firstA.length);
                const QString colB = firstB.length == 0 ? text("-")
                    : QStringLiteral("%1-%2").arg(firstB.start + 1).arg(firstB.start + firstB.length);
                const QString detail = text("当前行内差异：%1 段 · A 列 %2 · B 列 %3")
                    .arg(segCount).arg(colA, colB);
                differenceDetailLabel_->setText(detail);
                differenceDetailLabel_->setToolTip(detail);
            }
        }
    } else if (row >= 0 && row < differences_.size()) {
        const textcompare::TextDifference& difference = differences_.at(row);
        const QColor bg = difference.minor ? minorBackground : differenceBackground;
        const QColor fgBase = difference.minor ? minorText : differenceText;
        const QColor foreground = difference.kind == textcompare::Modified ? QColor() : fgBase;
        const int targetBlkA = largeWindowTargetBlockA_ >= 0 ? largeWindowTargetBlockA_ : 0;
        const int targetBlkB = largeWindowTargetBlockB_ >= 0 ? largeWindowTargetBlockB_ : 0;
        addLineSelection(leftPreview_, targetBlkA, bg, foreground,
                         difference.lineA == 0, &leftSelections);
        addLineSelection(rightPreview_, targetBlkB, bg, foreground,
                         difference.lineB == 0, &rightSelections);
        if (difference.kind == textcompare::Modified) {
            const QTextBlock leftBlock = leftPreview_->document()->findBlockByNumber(targetBlkA);
            const QTextBlock rightBlock = rightPreview_->document()->findBlockByNumber(targetBlkB);
            const textcompare::InlineDifference inl = computeInlineForRow(row, leftBlock, rightBlock);
            currentInlineDiff_ = inl;
            const int segCount = qMax(inl.rangesA.size(), inl.rangesB.size());
            if (segCount <= 0) currentInlineIndex_ = -1;
            else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= segCount) currentInlineIndex_ = 0;
            updateInlineNavControls();
            const QColor inlineBg = highContrastInlineBg(difference.minor, dark);
            const QColor inlineFg = highContrastInlineFg(difference.minor, dark);
            addInlineRanges(leftPreview_, leftBlock, inl.rangesA,
                            inlineBg, inlineFg, currentInlineIndex_, &leftSelections);
            addInlineRanges(rightPreview_, rightBlock, inl.rangesB,
                            inlineBg, inlineFg, currentInlineIndex_, &rightSelections);
            if (!inl.rangesA.isEmpty() || !inl.rangesB.isEmpty()) ++inlineHighlightedRows;
        }
    }

    if (row >= 0 && row < differences_.size() && differences_.at(row).kind != textcompare::Modified) {
        currentInlineDiff_ = textcompare::InlineDifference();
        currentInlineIndex_ = -1;
        updateInlineNavControls();
        differenceDetailLabel_->setText(differences_.at(row).kind == textcompare::LeftOnly
            ? text("当前差异详情：整行仅左侧存在")
            : text("当前差异详情：整行仅右侧存在"));
        differenceDetailLabel_->setToolTip(differenceDetailLabel_->text());
    }
    if (row >= 0 && row < differences_.size()) {
        differenceDetailLabel_->hide();
    }

    leftPreview_->setProperty("inlineHighlightedRowCount", inlineHighlightedRows);
    rightPreview_->setProperty("inlineHighlightedRowCount", inlineHighlightedRows);
    leftPreview_->setExtraSelections(leftSelections);
    rightPreview_->setExtraSelections(rightSelections);

    if (!moveCursor || row < 0 || row >= differences_.size()) return;
    navigatingDifference_ = true;
    const textcompare::TextDifference& selectedDiff = differences_.at(row);
    if (previewDocumentsLoaded_ && differenceBlockA_.value(row, -1) >= 0
        && (!inlineEditing_ || selectedDiff.lineA > 0)) {
        QTextCursor cursor(leftPreview_->document()->findBlockByNumber(differenceBlockA_.at(row)));
        if (inlineStartA >= 0) cursor.setPosition(cursor.position() + inlineStartA);
        leftPreview_->setTextCursor(cursor);
        leftPreview_->centerCursor();
    }
    if (previewDocumentsLoaded_ && differenceBlockB_.value(row, -1) >= 0
        && (!inlineEditing_ || selectedDiff.lineB > 0)) {
        QTextCursor cursor(rightPreview_->document()->findBlockByNumber(differenceBlockB_.at(row)));
        if (inlineStartB >= 0) cursor.setPosition(cursor.position() + inlineStartB);
        rightPreview_->setTextCursor(cursor);
        rightPreview_->centerCursor();
    }
    navigatingDifference_ = false;
}

void TextCompareDialog::cancelLargeFileWindow()
{
    ++largeWindowGen_;
    hasPendingLargeWindow_ = false;
    if (largeWindowHost_ && largeWindowHost_->isRunning()) {
        largeWindowHost_->requestCancel();
    }
}

void TextCompareDialog::requestLargeFileWindowForRow(int row)
{
    if (previewDocumentsLoaded_ || row < 0 || row >= differences_.size()) return;
    const textcompare::TextDifference& diff = differences_.at(row);
    const quint64 offA = diff.lineA != 0 ? diff.offsetA : diff.offsetB;
    const quint64 offB = diff.lineB != 0 ? diff.offsetB : diff.offsetA;
    requestLargeFileWindowAtOffset(offA, offB, diff.lineA, diff.lineB, row);
}

void TextCompareDialog::requestLargeFileWindowAtOffset(quint64 offsetA,
                                                       quint64 offsetB,
                                                       quint64 lineHintA,
                                                       quint64 lineHintB,
                                                       int highlightRow)
{
    if (previewDocumentsLoaded_ || !largeWindowHost_) return;
    if (comparedLeftPath_.isEmpty() || comparedRightPath_.isEmpty()) return;

    const quint64 gen = ++largeWindowGen_;
    largeWindowHighlightRow_ = highlightRow;
    if (largeWindowHost_->isRunning()) {
        hasPendingLargeWindow_ = true;
        pendingLargeWindow_ = {offsetA, offsetB, lineHintA, lineHintB, highlightRow};
        largeWindowHost_->requestCancel();
        return;
    }
    hasPendingLargeWindow_ = false;
    launchLargeFileWindowWorker(gen, offsetA, offsetB, lineHintA, lineHintB, highlightRow);
}

void TextCompareDialog::launchLargeFileWindowWorker(quint64 gen,
                                                    quint64 offsetA,
                                                    quint64 offsetB,
                                                    quint64 lineHintA,
                                                    quint64 lineHintB,
                                                    int highlightRow)
{
    const QString leftPath = comparedLeftPath_;
    const QString rightPath = comparedRightPath_;
    const QString leftEnc = leftEncodingOverride_;
    const QString rightEnc = rightEncodingOverride_;
    struct WindowPair {
        textwindow::TextWindowSlice left;
        textwindow::TextWindowSlice right;
    };
    auto box = std::make_shared<WindowPair>();
    largeWindowHost_->start(
        [leftPath, rightPath, leftEnc, rightEnc, offsetA, offsetB, lineHintA, lineHintB, box](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome outcome;
            if (canceled.load(std::memory_order_acquire)) {
                outcome.canceled = true;
                return outcome;
            }
            box->left = textwindow::readWindowAroundOffset(
                leftPath, offsetA, lineHintA, 40, 40, 256ull * 1024ull, leftEnc);
            if (canceled.load(std::memory_order_acquire)) {
                outcome.canceled = true;
                return outcome;
            }
            box->right = textwindow::readWindowAroundOffset(
                rightPath, offsetB, lineHintB, 40, 40, 256ull * 1024ull, rightEnc);
            outcome.ok = box->left.ok || box->right.ok;
            return outcome;
        },
        [this, gen, highlightRow, box](const comparetask::AsyncTaskOutcome& outcome) {
            if (hasPendingLargeWindow_) {
                const PendingLargeWindow next = pendingLargeWindow_;
                hasPendingLargeWindow_ = false;
                if (!previewDocumentsLoaded_) {
                    launchLargeFileWindowWorker(largeWindowGen_, next.offsetA, next.offsetB,
                                                next.lineHintA, next.lineHintB, next.highlightRow);
                }
                return;
            }
            if (gen != largeWindowGen_ || previewDocumentsLoaded_ || outcome.canceled || !outcome.ok) {
                return;
            }
            const bool prevApply = applyingInlineDocument_;
            applyingInlineDocument_ = true;
            if (box->left.ok) {
                leftPreview_->setPlainText(box->left.lines.join(QLatin1Char('\n')));
                leftPreview_->setSourceLines(box->left.lineNumbers);
                leftPreview_->setLineEndings(box->left.lineEndings, textwindow::LineEndingNone);
                largeWindowTargetBlockA_ = (highlightRow >= 0) ? box->left.targetLineIndex : -1;
            } else {
                leftPreview_->clear();
                leftPreview_->setSourceLines(QVector<quint64>());
                largeWindowTargetBlockA_ = -1;
            }
            if (box->right.ok) {
                rightPreview_->setPlainText(box->right.lines.join(QLatin1Char('\n')));
                rightPreview_->setSourceLines(box->right.lineNumbers);
                rightPreview_->setLineEndings(box->right.lineEndings, textwindow::LineEndingNone);
                largeWindowTargetBlockB_ = (highlightRow >= 0) ? box->right.targetLineIndex : -1;
            } else {
                rightPreview_->clear();
                rightPreview_->setSourceLines(QVector<quint64>());
                largeWindowTargetBlockB_ = -1;
            }
            applyingInlineDocument_ = prevApply;

            const int focusA = box->left.ok ? box->left.targetLineIndex : -1;
            const int focusB = box->right.ok ? box->right.targetLineIndex : -1;
            if (focusA >= 0 && focusA < leftPreview_->document()->blockCount()) {
                leftPreview_->setTextCursor(QTextCursor(leftPreview_->document()->findBlockByNumber(focusA)));
                leftPreview_->centerCursor();
            }
            if (focusB >= 0 && focusB < rightPreview_->document()->blockCount()) {
                rightPreview_->setTextCursor(QTextCursor(rightPreview_->document()->findBlockByNumber(focusB)));
                rightPreview_->centerCursor();
            }

            if (highlightRow >= 0 && highlightRow < differences_.size()) {
                applyDifferenceHighlights(highlightRow, false);
            } else {
                leftPreview_->setExtraSelections({});
                rightPreview_->setExtraSelections({});
                leftPreview_->setProperty("inlineHighlightedRowCount", 0);
                rightPreview_->setProperty("inlineHighlightedRowCount", 0);
            }
            const quint64 lFirst = box->left.lineNumbers.isEmpty() ? 0 : box->left.lineNumbers.first();
            const quint64 lLast = box->left.lineNumbers.isEmpty() ? 0 : box->left.lineNumbers.last();
            const quint64 rFirst = box->right.lineNumbers.isEmpty() ? 0 : box->right.lineNumbers.first();
            const quint64 rLast = box->right.lineNumbers.isEmpty() ? 0 : box->right.lineNumbers.last();
            statusLabel_->setText(
                text("大文件分窗只读预览：左第 %1–%2 行 · 右第 %3–%4 行（可在左侧概览条点击跳转）")
                    .arg(lFirst).arg(lLast).arg(rFirst).arg(rLast));
            quint64 winStart = 0;
            quint64 winLen = 1;
            if (box->left.ok && box->right.ok) {
                winStart = (std::min)(box->left.windowStartOffset, box->right.windowStartOffset);
                const quint64 lenA = box->left.windowEndOffset > box->left.windowStartOffset
                    ? box->left.windowEndOffset - box->left.windowStartOffset : 1;
                const quint64 lenB = box->right.windowEndOffset > box->right.windowStartOffset
                    ? box->right.windowEndOffset - box->right.windowStartOffset : 1;
                winLen = (std::max)(lenA, lenB);
            } else if (box->left.ok) {
                winStart = box->left.windowStartOffset;
                winLen = box->left.windowEndOffset > box->left.windowStartOffset
                    ? box->left.windowEndOffset - box->left.windowStartOffset : 1;
            } else if (box->right.ok) {
                winStart = box->right.windowStartOffset;
                winLen = box->right.windowEndOffset > box->right.windowStartOffset
                    ? box->right.windowEndOffset - box->right.windowStartOffset : 1;
            }
            overview_->setViewport(winStart, winLen);
            scheduleWrapHeightSync();
        });
}
