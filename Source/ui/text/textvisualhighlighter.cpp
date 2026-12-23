#include "textvisualhighlighter.h"
#include "textaligncontroller.h"
#include "textcomparewidgets.h"
#include "textpreviewedit.h"
#include "textrulepresets.h"
#include "textsessioncodec.h"
#include "textsyntax.h"
#include "textwindowreader.h"
#include "textwraplayout.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"

#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QToolButton>
#include <QVariant>

#include <algorithm>

namespace {

constexpr int kMaxInlineCacheEntries = 2048;
constexpr int kMaxVisibleInlineRows = 256;

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QColor softModifiedLineBg(const QColor& baseDiffColor, bool dark)
{
    QColor soft = baseDiffColor;
    soft.setAlpha(dark ? 145 : 115);
    return soft;
}

QColor highContrastInlineBg(bool minor, bool dark)
{
    if (!dark) {
        const apptheme::Tokens tk = apptheme::tokens(false);
        const QColor tint = minor ? tk.accent : tk.danger;
        return apptheme::blendOver(QColor(tint.red(), tint.green(), tint.blue(), minor ? 42 : 46), tk.surface);
    }
    return apptheme::diffColor(
        minor ? apptheme::DiffColorRole::MinorDiff : apptheme::DiffColorRole::Different, dark);
}

QColor highContrastInlineFg(bool minor, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    if (minor) return dark ? tk.accentHover : tk.accentFill;
    return tk.dangerText;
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
        visual[b] = (idx >= 0 && idx < sourceEndings.size())
            ? sourceEndings.at(idx)
            : ((b + 1 < blocks) ? defaultEnding : textwindow::LineEndingNone);
    }
    return visual;
}

} // namespace

TextVisualHighlighter::TextVisualHighlighter(const TextVisualWidgets& widgets)
    : w_(widgets)
{
}

void TextVisualHighlighter::initSyntaxHighlighters()
{
    leftSyntax_ = new TextSyntaxHighlighter(w_.leftPreview);
    leftSyntax_->setObjectName(QStringLiteral("textLeftSyntaxHighlighter"));
    rightSyntax_ = new TextSyntaxHighlighter(w_.rightPreview);
    rightSyntax_->setObjectName(QStringLiteral("textRightSyntaxHighlighter"));
}

void TextVisualHighlighter::setSyntaxPaths(const QString& leftPath, const QString& rightPath)
{
    if (leftSyntax_) leftSyntax_->setFilePath(leftPath);
    if (rightSyntax_) rightSyntax_->setFilePath(rightPath);
}

void TextVisualHighlighter::setHighlightingEnabled(bool enabled)
{
    if (leftSyntax_) leftSyntax_->setHighlightingEnabled(enabled);
    if (rightSyntax_) rightSyntax_->setHighlightingEnabled(enabled);
}

void TextVisualHighlighter::rehighlightAll()
{
    if (leftSyntax_) leftSyntax_->rehighlight();
    if (rightSyntax_) rightSyntax_->rehighlight();
}

void TextVisualHighlighter::invalidateInlineDiffCache()
{
    inlineDiffCache_.clear();
}

void TextVisualHighlighter::invalidateInlineDiffRange(int startRow, int oldEnd, int newEnd)
{
    if (inlineDiffCache_.isEmpty()) return;
    const int delta = newEnd - oldEnd;
    QHash<int, textcompare::InlineDifference> shifted;
    shifted.reserve(inlineDiffCache_.size());
    for (auto it = inlineDiffCache_.constBegin(); it != inlineDiffCache_.constEnd(); ++it) {
        const int key = it.key();
        if (key < startRow) {
            shifted.insert(key, it.value());
        } else if (key >= oldEnd) {
            shifted.insert(key + delta, it.value());
        }
    }
    inlineDiffCache_ = std::move(shifted);
}

int TextVisualHighlighter::inlineSegmentCount() const
{
    return qMax(currentInlineDiff_.rangesA.size(), currentInlineDiff_.rangesB.size());
}

void TextVisualHighlighter::syncLineEndings(const textedit::TextDocumentSnapshot& leftSnap,
                                            const textedit::TextDocumentSnapshot& rightSnap)
{
    const auto compute = [](const TextPreviewEdit* preview, const textedit::TextDocumentSnapshot& snap) {
        const quint8 defKind = textwindow::lineEndingKindFromBytes(
            snap.lineEnding.isEmpty() ? QByteArray("\n") : snap.lineEnding);
        const bool useUniform = (preview && preview->document()->isModified())
            || (defKind == textwindow::LineEndingCrLf && !snap.text.contains(QLatin1Char('\r')));
        return useUniform ? QVector<quint8>() : textwindow::extractPerLineEndings(snap.text);
    };
    sourceLineEndingsLeft_ = compute(w_.leftPreview, leftSnap);
    sourceLineEndingsRight_ = compute(w_.rightPreview, rightSnap);
    const quint8 defLeft = textwindow::lineEndingKindFromBytes(
        leftSnap.lineEnding.isEmpty() ? QByteArray("\n") : leftSnap.lineEnding);
    const quint8 defRight = textwindow::lineEndingKindFromBytes(
        rightSnap.lineEnding.isEmpty() ? QByteArray("\n") : rightSnap.lineEnding);
    w_.leftPreview->setLineEndings(mapSourceEndingsToVisual(w_.leftPreview, sourceLineEndingsLeft_, defLeft), defLeft);
    w_.rightPreview->setLineEndings(mapSourceEndingsToVisual(w_.rightPreview, sourceLineEndingsRight_, defRight), defRight);
}

void TextVisualHighlighter::syncSoftWrapHeights()
{
    const bool wrapOn = w_.wordWrapAction && w_.wordWrapAction->isChecked();
    textwrap::synchronizeWrappedPair(w_.leftPreview, w_.rightPreview, wrapOn);
    if (w_.gutter) w_.gutter->refreshLayout();
    w_.leftPreview->placeCopy();
    w_.rightPreview->placeCopy();
}

void TextVisualHighlighter::syncWrappedVerticalScroll(TextPreviewEdit* src, TextPreviewEdit* dst)
{
    if (!src || !dst) return;
    const bool wrapOn = w_.wordWrapAction && w_.wordWrapAction->isChecked();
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
            int alignedVal = srcVal;
            if (subLine >= (std::min)(srcNat, dstNat)) {
                const bool scrollingUp = srcVal < lastWrapScrollVal_;
                const int nextBlkVal = (blk + 1 < src->document()->blockCount())
                    ? srcLayout->visualLineForBlock(blk + 1) : srcLayout->visualLineForBlock(blk);
                alignedVal = (!scrollingUp && nextBlkVal <= (std::min)(srcMax, dstMax))
                    ? nextBlkVal : srcLayout->visualLineForBlock(blk);
            }
            const int clampedSrc = qBound(0, alignedVal, srcMax);
            if (src->verticalScrollBar()->value() != clampedSrc) src->verticalScrollBar()->setValue(clampedSrc);
            dst->verticalScrollBar()->setValue(qBound(0, alignedVal, dstMax));
            lastWrapScrollVal_ = clampedSrc;
            return;
        }
        dst->verticalScrollBar()->setValue(qBound(0, srcVal, dstMax));
        lastWrapScrollVal_ = srcVal;
        return;
    }
    const int srcMax = src->verticalScrollBar()->maximum();
    const int dstMax = dst->verticalScrollBar()->maximum();
    const int value = src->verticalScrollBar()->value();
    dst->verticalScrollBar()->setValue(
        srcMax == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * dstMax) / srcMax));
}

void TextVisualHighlighter::updateOverviewFromDifferences(
    const QVector<textcompare::TextDifference>& differences,
    const QVector<int>& blockA,
    const QVector<int>& blockB,
    bool previewLoaded,
    const QString& leftPath,
    const QString& rightPath)
{
    QVector<bincompare::DifferenceRange> overviewRanges;
    overviewRanges.reserve(differences.size());
    overviewUsesPreviewLines_ = previewLoaded;
    quint64 overviewUnits = 0;
    if (previewLoaded) {
        overviewUnits = static_cast<quint64>((std::max)(
            w_.leftPreview->document()->blockCount(), w_.rightPreview->document()->blockCount()));
    } else {
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(leftPath).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(rightPath).size());
        overviewUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    }
    for (int i = 0; i < differences.size(); ++i) {
        const auto& d = differences.at(i);
        bincompare::DifferenceRange range;
        if (previewLoaded) {
            const int block = blockA.value(i, -1) >= 0 ? blockA.at(i) : blockB.value(i, -1);
            const quint64 logicalLine = block >= 0 ? static_cast<quint64>(block) : 0;
            range.offsetA = logicalLine;
            range.offsetB = logicalLine;
            range.lengthA = 1;
            range.lengthB = 1;
            range.length = 1;
        } else {
            range.offsetA = d.lineA != 0 ? d.offsetA : d.offsetB;
            range.offsetB = d.lineB != 0 ? d.offsetB : d.offsetA;
            range.lengthA = static_cast<quint64>(d.textA.toUtf8().size());
            range.lengthB = static_cast<quint64>(d.textB.toUtf8().size());
            range.length = (std::max)(quint64(1), (std::max)(range.lengthA, range.lengthB));
        }
        overviewRanges.append(range);
    }
    w_.overview->setProperty("textOverviewLineBased", previewLoaded);
    w_.overview->setProperty("textOverviewUnitCount", QVariant::fromValue(overviewUnits));
    w_.overview->setDifferences(overviewRanges, bincompare::CompareOptions(), overviewUnits);
}

void TextVisualHighlighter::updateOverviewViewport(bool previewLoaded)
{
    if (!overviewUsesPreviewLines_ || !previewLoaded) return;
    const quint64 totalUnits = static_cast<quint64>((std::max)(
        w_.leftPreview->document()->blockCount(), w_.rightPreview->document()->blockCount()));
    if (totalUnits == 0) {
        w_.overview->setViewport(0, 0);
        return;
    }
    QScrollBar* scroll = w_.leftPreview->verticalScrollBar();
    const quint64 extent = static_cast<quint64>(scroll->maximum() + scroll->pageStep());
    const quint64 logicalOffset = scroll->maximum() == 0
        ? 0 : static_cast<quint64>(scroll->value()) * totalUnits / static_cast<quint64>(scroll->maximum());
    const quint64 visibleBytes = extent == 0
        ? totalUnits : (std::max)(quint64(1), static_cast<quint64>(scroll->pageStep()) * totalUnits / extent);
    w_.overview->setViewport(logicalOffset, visibleBytes);
}

void TextVisualHighlighter::applyPreviewFilter(int filter,
                                               const QVector<textcompare::TextDifference>& differences,
                                               const QVector<int>& blockA,
                                               const QVector<int>& blockB,
                                               bool previewLoaded,
                                               int currentDifference,
                                               int largeTargetA,
                                               int largeTargetB,
                                               bool* applyingFlag)
{
    const int leftCount = w_.leftPreview->document()->blockCount();
    const int rightCount = w_.rightPreview->document()->blockCount();
    QVector<bool> leftVisible(leftCount, filter == 0 || filter == 2);
    QVector<bool> rightVisible(rightCount, filter == 0 || filter == 2);
    QVector<bool> leftDiff(leftCount, false);
    QVector<bool> rightDiff(rightCount, false);
    for (int i = 0; i < differences.size(); ++i) {
        const int bA = previewLoaded
            ? blockA.value(i, -1)
            : (i == currentDifference ? (largeTargetA >= 0 ? largeTargetA : 0) : -1);
        const int bB = previewLoaded
            ? blockB.value(i, -1)
            : (i == currentDifference ? (largeTargetB >= 0 ? largeTargetB : 0) : -1);
        if (bA >= 0 && bA < leftCount) leftDiff[bA] = true;
        if (bB >= 0 && bB < rightCount) rightDiff[bB] = true;
    }
    if (filter == 1) {
        leftVisible = leftDiff;
        rightVisible = rightDiff;
    } else if (filter == 2) {
        for (int i = 0; i < leftCount; ++i) leftVisible[i] = !leftDiff.at(i);
        for (int i = 0; i < rightCount; ++i) rightVisible[i] = !rightDiff.at(i);
    } else if (filter == 3) {
        leftVisible.fill(false);
        rightVisible.fill(false);
        for (int i = 0; i < leftCount; ++i) {
            if (!leftDiff.at(i)) continue;
            for (int b = (std::max)(0, i - 3); b <= (std::min)(leftCount - 1, i + 3); ++b) leftVisible[b] = true;
        }
        for (int i = 0; i < rightCount; ++i) {
            if (!rightDiff.at(i)) continue;
            for (int b = (std::max)(0, i - 3); b <= (std::min)(rightCount - 1, i + 3); ++b) rightVisible[b] = true;
        }
    }
    const bool prev = applyingFlag ? *applyingFlag : false;
    if (applyingFlag) *applyingFlag = true;
    w_.leftPreview->setVisibleBlocks(leftVisible);
    w_.rightPreview->setVisibleBlocks(rightVisible);
    if (applyingFlag) *applyingFlag = prev;
    w_.gutter->update();
    updateOverviewViewport(previewLoaded);
    w_.leftPreview->placeCopy();
    w_.rightPreview->placeCopy();
}

void TextVisualHighlighter::setLineDetails(int row,
                                           const QVector<textcompare::TextDifference>& differences,
                                           const QVector<int>& blockA,
                                           const QVector<int>& blockB,
                                           const textcompare::TextCompareOptions& options,
                                           bool previewLoaded,
                                           bool inlineEditing,
                                           bool running)
{
    if (row < 0 || row >= differences.size()) {
        w_.leftLineDetailLabel->setText(text("» -"));
        w_.rightLineDetailLabel->setText(text("» -"));
        w_.leftRulerLabel->setText(text("-:-"));
        w_.rightRulerLabel->setText(text("-:-"));
        if (w_.detailAlignView) {
            w_.detailAlignView->clear();
            w_.detailAlignView->setExtraSelections({});
        }
        currentInlineDiff_ = textcompare::InlineDifference();
        currentInlineIndex_ = -1;
        updateInlineNavControls(-1, differences, previewLoaded, inlineEditing, running);
        return;
    }
    const auto& diff = differences.at(row);
    const bool showHex = w_.hexDetailsAction && w_.hexDetailsAction->isChecked();
    const bool showAlignment = w_.alignmentDetailsAction && w_.alignmentDetailsAction->isChecked();
    QString leftText = diff.textA;
    QString rightText = diff.textB;
    if (previewLoaded) {
        const QTextBlock lb = w_.leftPreview->document()->findBlockByNumber(blockA.value(row, -1));
        const QTextBlock rb = w_.rightPreview->document()->findBlockByNumber(blockB.value(row, -1));
        if (diff.lineA > 0 && lb.isValid()) leftText = lb.text();
        if (diff.lineB > 0 && rb.isValid()) rightText = rb.text();
    }
    QString leftVal, rightVal;
    if (showAlignment && diff.lineA > 0 && diff.lineB > 0) {
        const auto al = textcompare::alignInlineText(leftText, rightText, options, 96);
        leftVal = al.textA;
        rightVal = al.textB;
    } else {
        leftVal = diff.lineA == 0 ? text("<缺失>") : (showHex ? textsessioncodec::hexDetail(leftText) : textsessioncodec::boundedLineDetail(leftText));
        rightVal = diff.lineB == 0 ? text("<缺失>") : (showHex ? textsessioncodec::hexDetail(rightText) : textsessioncodec::boundedLineDetail(rightText));
    }
    const QString prefix = showHex ? text("» UTF-8 ") : (showAlignment ? text("» 对齐 ") : text("» "));
    w_.leftLineDetailLabel->setText(prefix + leftVal);
    w_.rightLineDetailLabel->setText(prefix + rightVal);
    w_.leftRulerLabel->setText(diff.lineA == 0 ? text("-:-") : text("%1:1").arg(diff.lineA));
    w_.rightRulerLabel->setText(diff.lineB == 0 ? text("-:-") : text("%1:1").arg(diff.lineB));
    const QString tip = showAlignment ? text("字符对齐详情；· 表示该侧缺少字符；编辑请使用编辑菜单中的主窗格编辑") : QString();
    w_.leftLineDetailLabel->setToolTip(showAlignment ? tip : textsessioncodec::clipTooltipText(text("A 行 %1：%2").arg(textsessioncodec::lineText(diff.lineA), showHex ? leftVal : leftText)));
    w_.rightLineDetailLabel->setToolTip(showAlignment ? tip : textsessioncodec::clipTooltipText(text("B 行 %1：%2").arg(textsessioncodec::lineText(diff.lineB), showHex ? rightVal : rightText)));

    if (w_.detailAlignView) {
        const bool movedWithEdit = diff.moved && diff.movedModified && diff.movedPairLine > 0 && previewLoaded;
        QString detailLeft = leftText;
        QString detailRight = rightText;
        quint64 displayLineA = diff.lineA;
        quint64 displayLineB = diff.lineB;
        if (movedWithEdit) {
            if (diff.kind == textcompare::LeftOnly) {
                const int peerBlk = w_.rightPreview->blockForSourceLine(diff.movedPairLine);
                const QTextBlock pb = w_.rightPreview->document()->findBlockByNumber(peerBlk);
                if (pb.isValid()) { detailRight = pb.text(); displayLineB = diff.movedPairLine; }
            } else if (diff.kind == textcompare::RightOnly) {
                const int peerBlk = w_.leftPreview->blockForSourceLine(diff.movedPairLine);
                const QTextBlock pb = w_.leftPreview->document()->findBlockByNumber(peerBlk);
                if (pb.isValid()) { detailLeft = pb.text(); displayLineA = diff.movedPairLine; }
            }
        }
        const QString dl = textsessioncodec::clipDetailLine(detailLeft);
        const QString dr = textsessioncodec::clipDetailLine(detailRight);
        const QString movedTag = !diff.moved ? QString()
            : (diff.movedModified
               ? text("[移动并修改 #%1↔L%2] ").arg(diff.movedBlockId).arg(diff.movedPairLine)
               : text("[已移动 #%1↔L%2] ").arg(diff.movedBlockId).arg(diff.movedPairLine));
        const QString pA = (diff.kind == textcompare::LeftOnly ? movedTag : QString()) + text("A %1 | ").arg(textsessioncodec::lineText(displayLineA));
        const QString pB = (diff.kind == textcompare::RightOnly ? movedTag : QString()) + text("B %1 | ").arg(textsessioncodec::lineText(displayLineB));
        w_.detailAlignView->setPlainText(
            pA + (displayLineA == 0 ? text("<缺失>") : dl) + QLatin1Char('\n')
            + pB + (displayLineB == 0 ? text("<缺失>") : dr));
        QList<QTextEdit::ExtraSelection> sels;
        if (displayLineA > 0 && displayLineB > 0) {
            const auto raw = textcompare::compareInlineText(dl, dr, options);
            const auto inl = diff.minor ? raw : textcompare::filterInlineByUnimportantRules(dl, dr, raw, options.ignorePatterns);
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            const apptheme::Tokens tk = apptheme::tokens(dark);
            QTextCharFormat redFmt, blueFmt;
            redFmt.setBackground(apptheme::blendOver(
                QColor(tk.danger.red(), tk.danger.green(), tk.danger.blue(), dark ? 82 : 48), tk.surface));
            redFmt.setForeground(tk.dangerText);
            blueFmt.setBackground(apptheme::blendOver(
                QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 80 : 42), tk.surface));
            blueFmt.setForeground(dark ? tk.accentHover : tk.accentFill);
            const QTextBlock b0 = w_.detailAlignView->document()->findBlockByNumber(0);
            const QTextBlock b1 = w_.detailAlignView->document()->findBlockByNumber(1);
            const auto pushRanges = [&](const QTextBlock& blk, int pLen, const auto& ranges, const QTextCharFormat& fmt) {
                for (int idx = 0; idx < ranges.size(); ++idx) {
                    const auto& r = ranges.at(idx);
                    QTextEdit::ExtraSelection s;
                    s.format = fmt;
                    if (idx == currentInlineIndex_) {
                        s.format.setFontUnderline(true);
                        s.format.setFontWeight(QFont::Bold);
                    }
                    s.cursor = QTextCursor(blk);
                    s.cursor.setPosition(blk.position() + pLen + r.start);
                    s.cursor.setPosition(blk.position() + pLen + r.start + r.length, QTextCursor::KeepAnchor);
                    sels.append(s);
                }
            };
            pushRanges(b0, pA.size(), inl.rangesA, redFmt);
            pushRanges(b1, pB.size(), inl.rangesB, blueFmt);
        }
        w_.detailAlignView->setExtraSelections(sels);
    }
}

void TextVisualHighlighter::updateInlineNavControls(int currentRow,
                                                    const QVector<textcompare::TextDifference>& differences,
                                                    bool previewLoaded,
                                                    bool inlineEditing,
                                                    bool running)
{
    const int total = inlineSegmentCount();
    const bool hasMultiple = total > 1;
    const bool validRow = currentRow >= 0 && currentRow < differences.size();
    const bool canEditLine = inlineEditing && previewLoaded && validRow && !running;
    const bool hasLeftLine = canEditLine && differences.at(currentRow).lineA > 0;
    const bool hasRightLine = canEditLine && differences.at(currentRow).lineB > 0;
    const bool canInlineCopy = hasLeftLine && hasRightLine && total > 0;
    const auto setBtn = [](QToolButton* btn, bool on) { if (btn) { btn->setEnabled(on); btn->setVisible(on); } };
    setBtn(w_.prevInlineDiffButton, hasMultiple);
    setBtn(w_.nextInlineDiffButton, hasMultiple);
    setBtn(w_.copyInlineLeftToRightButton, canInlineCopy);
    setBtn(w_.copyInlineRightToLeftButton, canInlineCopy);
    setBtn(w_.editDetailLeftButton, hasLeftLine);
    setBtn(w_.editDetailRightButton, hasRightLine);
    if (w_.prevInlineDiffAction) w_.prevInlineDiffAction->setEnabled(hasMultiple);
    if (w_.nextInlineDiffAction) w_.nextInlineDiffAction->setEnabled(hasMultiple);
    if (w_.inlineDiffPosLabel) {
        w_.inlineDiffPosLabel->setText(total > 0 && currentInlineIndex_ >= 0
            ? text("行内 %1 / %2").arg(currentInlineIndex_ + 1).arg(total) : text("行内 0 / 0"));
        w_.inlineDiffPosLabel->setVisible(hasMultiple);
    }
    if (w_.detailArea) {
        const bool showHeaderControls = hasMultiple || canInlineCopy || hasLeftLine || hasRightLine;
        w_.detailArea->setFixedHeight(showHeaderControls ? 124 : 108);
    }
}

void TextVisualHighlighter::applyDifferenceHighlights(
    int row,
    bool moveCursor,
    const QVector<textcompare::TextDifference>& differences,
    const QVector<int>& blockA,
    const QVector<int>& blockB,
    const textcompare::TextCompareOptions& options,
    bool previewLoaded,
    bool inlineEditing,
    bool running,
    int largeTargetA,
    int largeTargetB,
    TextAlignController* alignController,
    bool* navigatingFlag)
{
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    QList<QTextEdit::ExtraSelection> leftSels = (inlineEditing && alignController)
        ? alignController->placeholderSelections(false, dark) : QList<QTextEdit::ExtraSelection>();
    QList<QTextEdit::ExtraSelection> rightSels = (inlineEditing && alignController)
        ? alignController->placeholderSelections(true, dark) : QList<QTextEdit::ExtraSelection>();
    int inlineStartA = -1, inlineStartB = -1, inlineHighlightedRows = 0;
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QColor diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor leftOnlyBg = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
    const QColor rightOnlyBg = apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
    const QColor minorBg = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    const QColor movedBg = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
    const QBrush hatchBrush = apptheme::missingHatchBrush(dark);
    const auto lineBgForDiff = [&](const textcompare::TextDifference& d) -> QColor {
        if (d.moved) return movedBg;
        if (d.minor) return minorBg;
        if (d.kind == textcompare::LeftOnly) return leftOnlyBg;
        if (d.kind == textcompare::RightOnly) return rightOnlyBg;
        return softModifiedLineBg(diffBg, dark);
    };

    const auto addLineSel = [&hatchBrush](QPlainTextEdit* p, int blk, const QColor& bg, const QColor& fg,
                                          bool missing, QList<QTextEdit::ExtraSelection>* sels) {
        if (blk < 0 || blk >= p->document()->blockCount()) return;
        QTextEdit::ExtraSelection s;
        s.cursor = QTextCursor(p->document()->findBlockByNumber(blk));
        s.format.setProperty(QTextFormat::FullWidthSelection, true);
        s.format.setBackground(missing ? hatchBrush : QBrush(bg));
        if (!missing && fg.isValid()) s.format.setForeground(fg);
        sels->append(s);
    };
    const auto addInlineRanges = [](QPlainTextEdit* p, const QTextBlock& blk,
                                    const QVector<textcompare::InlineDifferenceRange>& ranges,
                                    const QColor& bg, const QColor& fg, int activeIdx,
                                    QList<QTextEdit::ExtraSelection>* sels) {
        if (!blk.isValid()) return;
        const int len = blk.text().size();
        for (int idx = 0; idx < ranges.size(); ++idx) {
            const auto& r = ranges.at(idx);
            const int s = qBound(0, r.start, len), e = qBound(s, r.start + r.length, len);
            if (e <= s) continue;
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(p->document());
            sel.cursor.setPosition(blk.position() + s);
            sel.cursor.setPosition(blk.position() + e, QTextCursor::KeepAnchor);
            sel.format.setBackground(bg);
            sel.format.setForeground(fg);
            if (idx == activeIdx) { sel.format.setFontUnderline(true); sel.format.setFontWeight(QFont::Bold); }
            sels->append(sel);
        }
    };
    const auto computeInline = [&](int diffRow, const QTextBlock& lb, const QTextBlock& rb) {
        if (inlineDiffCache_.contains(diffRow)) return inlineDiffCache_.value(diffRow);
        const auto& d = differences.at(diffRow);
        const QString lt = lb.isValid() ? lb.text() : d.textA;
        const QString rt = rb.isValid() ? rb.text() : d.textB;
        if (lt.size() > 16384 || rt.size() > 16384) return textcompare::InlineDifference();
        const textcompare::TextCompareOptions opts = d.minor ? textcompare::TextCompareOptions() : options;
        const auto raw = textcompare::compareInlineText(lt, rt, opts);
        const auto filtered = d.minor ? raw : textcompare::filterInlineByUnimportantRules(lt, rt, raw, options.ignorePatterns);
        if (inlineDiffCache_.size() >= kMaxInlineCacheEntries) inlineDiffCache_.clear();
        inlineDiffCache_.insert(diffRow, filtered);
        return filtered;
    };

    if (previewLoaded) {
        int visFA = 0, visLA = -1, visFB = 0, visLB = -1;
        const bool hasVisA = w_.leftPreview->visibleBlockRange(&visFA, &visLA);
        const bool hasVisB = w_.rightPreview->visibleBlockRange(&visFB, &visLB);
        QSet<QPair<int, int>> seenBlocks;
        for (int i = 0; i < differences.size(); ++i) {
            const auto& d = differences.at(i);
            const QColor bg = lineBgForDiff(d);
            const QColor fg;
            const int bA = blockA.value(i, -1), bB = blockB.value(i, -1);
            const QPair<int, int> key(bA, bB);
            const bool dup = seenBlocks.contains(key);
            if (!dup) {
                seenBlocks.insert(key);
                addLineSel(w_.leftPreview, bA, bg, fg, d.lineA == 0, &leftSels);
                addLineSel(w_.rightPreview, bB, bg, fg, d.lineB == 0, &rightSels);
            }
            if (d.kind != textcompare::Modified) {
                if (d.moved && d.movedModified && d.movedPairLine > 0) {
                    const bool isCurMoved = (i == row);
                    const bool inVisMoved = (hasVisA && bA >= visFA - 4 && bA <= visLA + 4)
                        || (hasVisB && bB >= visFB - 4 && bB <= visLB + 4);
                    if ((isCurMoved || (inVisMoved && inlineHighlightedRows < kMaxVisibleInlineRows))
                        && (!dup || isCurMoved)) {
                        const bool isLeftMoved = (d.kind == textcompare::LeftOnly);
                        TextPreviewEdit* srcEdit = isLeftMoved ? w_.leftPreview : w_.rightPreview;
                        TextPreviewEdit* dstEdit = isLeftMoved ? w_.rightPreview : w_.leftPreview;
                        const QTextBlock srcBlk = srcEdit->document()->findBlockByNumber(isLeftMoved ? bA : bB);
                        const QTextBlock dstBlk = dstEdit->document()->findBlockByNumber(dstEdit->blockForSourceLine(d.movedPairLine));
                        if (srcBlk.isValid() && dstBlk.isValid()
                            && srcBlk.text().size() <= 16384 && dstBlk.text().size() <= 16384) {
                            const auto raw = textcompare::compareInlineText(
                                isLeftMoved ? srcBlk.text() : dstBlk.text(),
                                isLeftMoved ? dstBlk.text() : srcBlk.text(), options);
                            const auto& ranges = isLeftMoved ? raw.rangesA : raw.rangesB;
                            if (!ranges.isEmpty()) {
                                addInlineRanges(srcEdit, srcBlk, ranges,
                                                highContrastInlineBg(false, dark),
                                                highContrastInlineFg(false, dark), -1,
                                                isLeftMoved ? &leftSels : &rightSels);
                                ++inlineHighlightedRows;
                            }
                        }
                    }
                }
                continue;
            }
            const bool isCur = (i == row);
            if (dup && !isCur) continue;
            const bool inVisA = hasVisA && bA >= visFA - 4 && bA <= visLA + 4;
            const bool inVisB = hasVisB && bB >= visFB - 4 && bB <= visLB + 4;
            if (!isCur && !inVisA && !inVisB) continue;
            if (!isCur && inlineHighlightedRows >= kMaxVisibleInlineRows) continue;
            const QTextBlock lb = w_.leftPreview->document()->findBlockByNumber(bA);
            const QTextBlock rb = w_.rightPreview->document()->findBlockByNumber(bB);
            const auto inl = computeInline(i, lb, rb);
            if (isCur) {
                currentInlineDiff_ = inl;
                const int cnt = qMax(inl.rangesA.size(), inl.rangesB.size());
                if (cnt <= 0) currentInlineIndex_ = -1;
                else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= cnt) currentInlineIndex_ = 0;
                updateInlineNavControls(row, differences, previewLoaded, inlineEditing, running);
            }
            const int actIdx = isCur ? currentInlineIndex_ : -1;
            const QColor ibg = highContrastInlineBg(d.minor, dark);
            const QColor ifg = highContrastInlineFg(d.minor, dark);
            addInlineRanges(w_.leftPreview, lb, inl.rangesA, ibg, ifg, actIdx, &leftSels);
            addInlineRanges(w_.rightPreview, rb, inl.rangesB, ibg, ifg, actIdx, &rightSels);
            if (!inl.rangesA.isEmpty() || !inl.rangesB.isEmpty()) ++inlineHighlightedRows;
            if (isCur) {
                if (!inl.rangesA.isEmpty()) inlineStartA = inl.rangesA.at(actIdx >= 0 ? qMin(actIdx, inl.rangesA.size() - 1) : 0).start;
                if (!inl.rangesB.isEmpty()) inlineStartB = inl.rangesB.at(actIdx >= 0 ? qMin(actIdx, inl.rangesB.size() - 1) : 0).start;
                const auto fA = inl.rangesA.isEmpty() ? textcompare::InlineDifferenceRange() : inl.rangesA.first();
                const auto fB = inl.rangesB.isEmpty() ? textcompare::InlineDifferenceRange() : inl.rangesB.first();
                const QString colA = fA.length == 0 ? text("-") : QStringLiteral("%1-%2").arg(fA.start + 1).arg(fA.start + fA.length);
                const QString colB = fB.length == 0 ? text("-") : QStringLiteral("%1-%2").arg(fB.start + 1).arg(fB.start + fB.length);
                const QString detail = text("当前行内差异：%1 段 · A 列 %2 · B 列 %3").arg(qMax(inl.rangesA.size(), inl.rangesB.size())).arg(colA, colB);
                w_.differenceDetailLabel->setText(detail);
                w_.differenceDetailLabel->setToolTip(detail);
            }
        }
    } else if (row >= 0 && row < differences.size()) {
        const auto& d = differences.at(row);
        const QColor bg = lineBgForDiff(d);
        const QColor fg;
        const int tA = largeTargetA >= 0 ? largeTargetA : 0;
        const int tB = largeTargetB >= 0 ? largeTargetB : 0;
        addLineSel(w_.leftPreview, tA, bg, fg, d.lineA == 0, &leftSels);
        addLineSel(w_.rightPreview, tB, bg, fg, d.lineB == 0, &rightSels);
        if (d.kind == textcompare::Modified) {
            const QTextBlock lb = w_.leftPreview->document()->findBlockByNumber(tA);
            const QTextBlock rb = w_.rightPreview->document()->findBlockByNumber(tB);
            const auto inl = computeInline(row, lb, rb);
            currentInlineDiff_ = inl;
            const int cnt = qMax(inl.rangesA.size(), inl.rangesB.size());
            if (cnt <= 0) currentInlineIndex_ = -1;
            else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= cnt) currentInlineIndex_ = 0;
            updateInlineNavControls(row, differences, previewLoaded, inlineEditing, running);
            const QColor ibg = highContrastInlineBg(d.minor, dark);
            const QColor ifg = highContrastInlineFg(d.minor, dark);
            addInlineRanges(w_.leftPreview, lb, inl.rangesA, ibg, ifg, currentInlineIndex_, &leftSels);
            addInlineRanges(w_.rightPreview, rb, inl.rangesB, ibg, ifg, currentInlineIndex_, &rightSels);
            if (!inl.rangesA.isEmpty() || !inl.rangesB.isEmpty()) ++inlineHighlightedRows;
        }
    }

    if (row >= 0 && row < differences.size() && differences.at(row).kind != textcompare::Modified) {
        currentInlineDiff_ = textcompare::InlineDifference();
        currentInlineIndex_ = -1;
        updateInlineNavControls(row, differences, previewLoaded, inlineEditing, running);
        w_.differenceDetailLabel->setText(differences.at(row).kind == textcompare::LeftOnly
            ? text("当前差异详情：整行仅左侧存在") : text("当前差异详情：整行仅右侧存在"));
        w_.differenceDetailLabel->setToolTip(w_.differenceDetailLabel->text());
    }
    if (row >= 0 && row < differences.size()) w_.differenceDetailLabel->hide();

    w_.leftPreview->setProperty("inlineHighlightedRowCount", inlineHighlightedRows);
    w_.rightPreview->setProperty("inlineHighlightedRowCount", inlineHighlightedRows);
    w_.leftPreview->setExtraSelections(leftSels);
    w_.rightPreview->setExtraSelections(rightSels);

    if (!moveCursor || row < 0 || row >= differences.size()) return;
    if (navigatingFlag) *navigatingFlag = true;
    const auto& sd = differences.at(row);
    if (previewLoaded && blockA.value(row, -1) >= 0 && (!inlineEditing || sd.lineA > 0)) {
        QTextCursor c(w_.leftPreview->document()->findBlockByNumber(blockA.at(row)));
        if (inlineStartA >= 0) c.setPosition(c.position() + inlineStartA);
        w_.leftPreview->setTextCursor(c);
        w_.leftPreview->centerCursor();
    }
    if (previewLoaded && blockB.value(row, -1) >= 0 && (!inlineEditing || sd.lineB > 0)) {
        QTextCursor c(w_.rightPreview->document()->findBlockByNumber(blockB.at(row)));
        if (inlineStartB >= 0) c.setPosition(c.position() + inlineStartB);
        w_.rightPreview->setTextCursor(c);
        w_.rightPreview->centerCursor();
    }
    if (navigatingFlag) *navigatingFlag = false;
}

void TextVisualHighlighter::focusCurrentInlineSegment(
    int currentRow,
    const QVector<textcompare::TextDifference>& differences,
    const QVector<int>& blockA,
    const QVector<int>& blockB,
    bool previewLoaded,
    bool inlineEditing,
    bool running,
    int largeTargetA,
    int largeTargetB)
{
    updateInlineNavControls(currentRow, differences, previewLoaded, inlineEditing, running);
    if (inlineSegmentCount() <= 0 || currentInlineIndex_ < 0
        || currentRow < 0 || currentRow >= differences.size()) return;
    const int idxA = currentInlineDiff_.rangesA.isEmpty() ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesA.size() - 1);
    const int idxB = currentInlineDiff_.rangesB.isEmpty() ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesB.size() - 1);
    if (idxA >= 0) {
        const auto& rA = currentInlineDiff_.rangesA.at(idxA);
        const int blkNum = previewLoaded ? blockA.value(currentRow, -1) : (largeTargetA >= 0 ? largeTargetA : 0);
        const QTextBlock b = w_.leftPreview->document()->findBlockByNumber(blkNum);
        if (b.isValid()) {
            QTextCursor c(b);
            c.setPosition(b.position() + qBound(0, rA.start, b.text().size()));
            w_.leftPreview->setTextCursor(c);
            w_.leftPreview->ensureCursorVisible();
        }
        w_.leftRulerLabel->setText(text("%1:%2").arg(differences.at(currentRow).lineA).arg(rA.start + 1));
    }
    if (idxB >= 0) {
        const auto& rB = currentInlineDiff_.rangesB.at(idxB);
        const int blkNum = previewLoaded ? blockB.value(currentRow, -1) : (largeTargetB >= 0 ? largeTargetB : 0);
        const QTextBlock b = w_.rightPreview->document()->findBlockByNumber(blkNum);
        if (b.isValid()) {
            QTextCursor c(b);
            c.setPosition(b.position() + qBound(0, rB.start, b.text().size()));
            w_.rightPreview->setTextCursor(c);
            w_.rightPreview->ensureCursorVisible();
        }
        w_.rightRulerLabel->setText(text("%1:%2").arg(differences.at(currentRow).lineB).arg(rB.start + 1));
    }
    if (w_.detailAlignView && w_.detailAlignView->document()->blockCount() >= 2) {
        const int targetCol = idxA >= 0 ? currentInlineDiff_.rangesA.at(idxA).start
            : (idxB >= 0 ? currentInlineDiff_.rangesB.at(idxB).start : 0);
        const QTextBlock b0 = w_.detailAlignView->document()->firstBlock();
        const int sep = b0.text().indexOf(QLatin1String(" | "));
        QTextCursor dc(b0);
        dc.setPosition(qMin(b0.position() + (sep >= 0 ? sep + 3 : 0) + targetCol, b0.position() + b0.text().size()));
        w_.detailAlignView->setTextCursor(dc);
        w_.detailAlignView->ensureCursorVisible();
    }
}

void TextVisualHighlighter::updateCopyMarkers(
    const QVector<textcompare::TextDifference>& differences,
    const QVector<int>& blockA,
    const QVector<int>& blockB,
    bool comparisonAvailable,
    bool previewLoaded,
    bool maxDiffReached,
    bool running,
    bool inlinePending,
    bool inlineEditing)
{
    QVector<TextPreviewEdit::CopyMarker> leftMarkers, rightMarkers;
    if (comparisonAvailable && previewLoaded) {
        int row = 0;
        while (row < differences.size()) {
            int last = row;
            while (last + 1 < differences.size()
                   && blockA.value(last + 1, -1) == blockA.value(last, -1) + 1
                   && blockB.value(last + 1, -1) == blockB.value(last, -1) + 1) {
                ++last;
            }
            const int len = last - row + 1;
            const QString reason = maxDiffReached
                ? text("当前结果只保留了部分差异，不能安全复制差异段")
                : (inlineEditing
                       ? text("此连续差异段包含 %1 行；单击即可就地采纳").arg(len)
                       : text("此连续差异段包含 %1 行；单击即可在主窗格采纳").arg(len));
            const bool enabled = !maxDiffReached && !running && !inlinePending;
            leftMarkers.append({blockA.value(row, -1), row, enabled, text("将此差异段复制到右侧。") + reason});
            rightMarkers.append({blockB.value(row, -1), row, enabled, text("将此差异段复制到左侧。") + reason});
            row = last + 1;
        }
    }
    w_.leftPreview->setCopyActions(leftMarkers);
    w_.rightPreview->setCopyActions(rightMarkers);
}

void TextVisualHighlighter::setRulerFormats(const QString& leftFmt, const QString& rightFmt)
{
    if (w_.leftRulerFormatLabel) {
        w_.leftRulerFormatLabel->setText(leftFmt);
        w_.leftRulerFormatLabel->setToolTip(leftFmt);
    }
    if (w_.rightRulerFormatLabel) {
        w_.rightRulerFormatLabel->setText(rightFmt);
        w_.rightRulerFormatLabel->setToolTip(rightFmt);
    }
}

void TextVisualHighlighter::setRulerCursor(bool rightSide, quint64 line, int col)
{
    QLabel* lbl = rightSide ? w_.rightRulerLabel : w_.leftRulerLabel;
    if (!lbl) return;
    lbl->setText(line == 0 ? text("-:-") : text("%1:%2").arg(line).arg(col));
}

void TextVisualHighlighter::setRulersVisible(bool visible)
{
    if (w_.leftRulerWidget) w_.leftRulerWidget->setVisible(visible);
    if (w_.rightRulerWidget) w_.rightRulerWidget->setVisible(visible);
}

void TextVisualHighlighter::mapDiffLinear(const QVector<textcompare::TextDifference>& differences,
                                          QVector<int>* blockA,
                                          QVector<int>* blockB)
{
    blockA->fill(-1, differences.size());
    blockB->fill(-1, differences.size());
    QVector<quint64> lA, lB;
    for (int l = 1; l <= w_.leftPreview->document()->blockCount(); ++l) lA.append(static_cast<quint64>(l));
    for (int l = 1; l <= w_.rightPreview->document()->blockCount(); ++l) lB.append(static_cast<quint64>(l));
    w_.leftPreview->setSourceLines(lA);
    w_.rightPreview->setSourceLines(lB);
    for (int i = 0; i < differences.size(); ++i) {
        const auto& d = differences.at(i);
        (*blockA)[i] = (d.lineA != 0 ? d.lineA : d.insertionLineA) == 0
            ? -1 : static_cast<int>((d.lineA != 0 ? d.lineA : d.insertionLineA) - 1);
        (*blockB)[i] = (d.lineB != 0 ? d.lineB : d.insertionLineB) == 0
            ? -1 : static_cast<int>((d.lineB != 0 ? d.lineB : d.insertionLineB) - 1);
    }
}

void TextVisualHighlighter::populateAlignedPreview(
    const QString& displayLeft,
    const QString& displayRight,
    const QVector<textcompare::TextDifference>& differences,
    bool maxDifferencesReached,
    QVector<int>* blockA,
    QVector<int>* blockB)
{
    if (!maxDifferencesReached) {
        QVector<textcompare::TextDifference> uniq;
        QVector<int> origToUniq(differences.size(), -1);
        quint64 mA = 0, mB = 0;
        for (int i = 0; i < differences.size(); ++i) {
            const auto& d = differences.at(i);
            if (!uniq.isEmpty() && ((d.lineA != 0 && d.lineA <= mA) || (d.lineB != 0 && d.lineB <= mB))) {
                origToUniq[i] = uniq.size() - 1;
            } else {
                origToUniq[i] = uniq.size();
                uniq.append(d);
            }
            mA = qMax(mA, d.lineA);
            mB = qMax(mB, d.lineB);
        }
        AlignedTextPreview aligned = textsessioncodec::alignTextPreview(displayLeft, displayRight, uniq);
        if (aligned.valid) {
            w_.leftPreview->setPlainText(aligned.textA);
            w_.rightPreview->setPlainText(aligned.textB);
            w_.leftPreview->setSourceLines(aligned.linesA);
            w_.rightPreview->setSourceLines(aligned.linesB);
            for (int i = 0; i < differences.size(); ++i) {
                (*blockA)[i] = aligned.differenceBlocksA.value(origToUniq.at(i), -1);
                (*blockB)[i] = aligned.differenceBlocksB.value(origToUniq.at(i), -1);
            }
            invalidateInlineDiffCache();
            return;
        }
    }
    w_.leftPreview->setPlainText(displayLeft);
    w_.rightPreview->setPlainText(displayRight);
    mapDiffLinear(differences, blockA, blockB);
    invalidateInlineDiffCache();
}

void TextVisualHighlighter::updateComparisonStatus(QLabel* iconLabel,
                                                   QLabel* statusLabel,
                                                   QLabel* stateLabel,
                                                   QLabel* timeLabel,
                                                   QLabel* editModeLabel,
                                                   bool equal,
                                                   bool maxDiffReached,
                                                   bool stopAtMax,
                                                   int sectionCount,
                                                   quint64 differencesFound,
                                                   const QVector<textcompare::TextDifference>& differences,
                                                   double elapsedSec,
                                                   bool autoLive,
                                                   const QString& notice)
{
    timeLabel->setText(text("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
    editModeLabel->setText(autoLive ? text("实时编辑") : text("只读"));
    QString tip;
    if (equal) {
        iconLabel->hide();
        statusLabel->setText(text("0 个差异段"));
        stateLabel->setText(text("相同"));
        tip = text("比较结论：左右文本内容相同。");
    } else if (maxDiffReached && stopAtMax) {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        statusLabel->setText(text("%1+ 个差异段").arg(sectionCount));
        stateLabel->setText(text("扫描提前停止"));
        tip = text("比较结论：左右文本存在差异。扫描提前停止，至少发现并保留前 %1 处；后续内容尚未扫描。")
                  .arg(differences.size());
    } else if (maxDiffReached) {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        statusLabel->setText(text("%1+ 个差异段").arg(sectionCount));
        stateLabel->setText(text("差异 · 显示前 %1").arg(differences.size()));
        tip = text("比较结论：左右文本存在差异。已完整扫描，共发现 %1 处；当前保留前 %2 处，可在高级规则中调整上限或导出当前结果。")
                  .arg(differencesFound).arg(differences.size());
    } else {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        int minorCount = 0;
        for (const auto& d : differences) if (d.minor) ++minorCount;
        const int importantCount = static_cast<int>(differences.size()) - minorCount;
        statusLabel->setText(text("%1 个差异段").arg(sectionCount));
        if (minorCount > 0) {
            stateLabel->setText(importantCount == 0 ? text("仅次要差异") : text("差异"));
            tip = text("比较结论：共发现 %1 处差异（重要 %2 处，不重要 %3 处）；点击工具栏“次要”可一键忽略或显示不重要差异。")
                      .arg(differencesFound).arg(importantCount).arg(minorCount);
        } else {
            stateLabel->setText(text("差异"));
            tip = text("比较结论：左右文本存在差异，共发现 %1 处；F7/F8 可定位上一差异区段或下一差异区段。")
                      .arg(differencesFound);
        }
    }
    if (!notice.isEmpty()) {
        stateLabel->setText(stateLabel->text() + text(" · ") + notice);
        tip = tip.isEmpty() ? notice : (tip + QLatin1Char('\n') + notice);
    }
    for (QLabel* lbl : {iconLabel, statusLabel, stateLabel, editModeLabel, timeLabel}) {
        lbl->setToolTip(tip);
        lbl->setAccessibleDescription(tip);
    }
}

void TextVisualHighlighter::updateInlineStatus(QLabel* iconLabel,
                                               QLabel* statusLabel,
                                               QLabel* stateLabel,
                                               QLabel* timeLabel,
                                               bool equal,
                                               quint64 diffFound,
                                               const QVector<textcompare::TextDifference>& differences)
{
    timeLabel->setText(text("动态"));
    QString tip;
    if (equal) {
        iconLabel->hide();
        statusLabel->setText(text("动态重比较完成：两侧当前编辑内容相同。"));
        stateLabel->setText(text("相同"));
        tip = statusLabel->text();
    } else {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        int minorCount = 0;
        for (const auto& d : differences) if (d.minor) ++minorCount;
        const int importantCount = static_cast<int>(differences.size()) - minorCount;
        if (minorCount > 0 && importantCount == 0) {
            stateLabel->setText(text("仅次要差异"));
            statusLabel->setText(text("动态重比较完成：当前编辑内容仅有 %1 处次要差异。").arg(diffFound));
        } else {
            stateLabel->setText(text("差异"));
            statusLabel->setText(text("动态重比较完成：当前编辑内容有 %1 处差异。").arg(diffFound));
        }
        tip = statusLabel->text();
    }
    for (QLabel* lbl : {iconLabel, statusLabel, stateLabel, timeLabel}) {
        lbl->setToolTip(tip);
        lbl->setAccessibleDescription(tip);
    }
}

void TextVisualHighlighter::updateCopyActionTooltips(QToolButton* copyBtn,
                                                     QAction* toRight,
                                                     QAction* toLeft,
                                                     int sectionLen,
                                                     bool maxDiffReached,
                                                     bool previewLoaded,
                                                     bool inlineEditing)
{
    QString reason;
    if (sectionLen <= 0) reason = text("选择一处差异后复制当前连续差异段");
    else if (maxDiffReached) reason = text("当前结果只保留了部分差异，不能安全复制差异段");
    else if (!previewLoaded) reason = text("当前文本未建立完整预览，不能安全复制差异段");
    else if (inlineEditing) reason = text("当前连续差异段包含 %1 行；单击即可就地采纳（Ctrl+Z 撤销）").arg(sectionLen);
    else reason = text("当前连续差异段包含 %1 行；单击即可在主窗格采纳").arg(sectionLen);
    copyBtn->setToolTip(reason);
    toRight->setToolTip(reason);
    toLeft->setToolTip(reason);
}

void TextVisualHighlighter::updateTaskProgress(QProgressBar* bar,
                                               QLabel* statusLabel,
                                               QLabel* timeLabel,
                                               quint64 done,
                                               quint64 total,
                                               quint64 diffsFound,
                                               double elapsedSec)
{
    bar->setValue(total == 0 ? 1000 : static_cast<int>((done * 1000ull) / total));
    statusLabel->setText(text("已读取 %1 / %2 字节，发现 %3 处差异").arg(done).arg(total).arg(diffsFound));
    timeLabel->setText(text("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
}

void TextVisualHighlighter::updateTaskStopped(QLabel* iconLabel,
                                              QLabel* statusLabel,
                                              QLabel* stateLabel,
                                              QLabel* timeLabel,
                                              bool canceled,
                                              const QString& error,
                                              double elapsedSec)
{
    iconLabel->hide();
    statusLabel->setText(canceled ? text("文本比较已取消。") : (text("文本比较失败：") + error));
    stateLabel->setText(canceled ? text("已取消") : text("失败"));
    timeLabel->setText(text("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
}

void TextVisualHighlighter::bindPreviewScrollAndFold(
    QWidget* owner,
    const bool* previewLoaded,
    bool* syncFlag,
    const std::function<void()>& onWrapSync,
    const std::function<void()>& onRefreshHighlights)
{
    const auto expandFold = [this, previewLoaded, onWrapSync, onRefreshHighlights](int blk) {
        const bool l = w_.leftPreview->expandFoldAt(blk);
        const bool r = w_.rightPreview->expandFoldAt(blk);
        if (l || r) {
            onWrapSync();
            w_.gutter->refreshLayout();
            updateOverviewViewport(*previewLoaded);
            onRefreshHighlights();
        }
    };
    w_.leftPreview->setFoldHandler(expandFold);
    w_.rightPreview->setFoldHandler(expandFold);
    const auto onLayoutChg = [this, onWrapSync, onRefreshHighlights]() {
        onWrapSync();
        w_.gutter->refreshLayout();
        onRefreshHighlights();
    };
    w_.leftPreview->setLayoutChangedHandler(onLayoutChg);
    w_.rightPreview->setLayoutChangedHandler(onLayoutChg);
    for (TextPreviewEdit* src : {w_.leftPreview, w_.rightPreview}) {
        TextPreviewEdit* dst = (src == w_.leftPreview) ? w_.rightPreview : w_.leftPreview;
        QObject::connect(src->verticalScrollBar(), &QScrollBar::valueChanged, owner,
                         [this, src, dst, previewLoaded, syncFlag, onRefreshHighlights](int) {
            if (!*previewLoaded || *syncFlag) return;
            *syncFlag = true;
            syncWrappedVerticalScroll(src, dst);
            *syncFlag = false;
            w_.gutter->refreshLayout();
            updateOverviewViewport(*previewLoaded);
            w_.leftPreview->placeCopy();
            w_.rightPreview->placeCopy();
            onRefreshHighlights();
        });
        QObject::connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, owner,
                         [dst, previewLoaded, syncFlag](int val) {
            if (!*previewLoaded || *syncFlag) return;
            *syncFlag = true;
            dst->horizontalScrollBar()->setValue(qBound(0, val, dst->horizontalScrollBar()->maximum()));
            *syncFlag = false;
        });
    }
}

bool TextVisualHighlighter::scrollToPreviewLine(quint64 lineOffset, bool previewLoaded)
{
    if (!overviewUsesPreviewLines_ || !previewLoaded) return false;
    const int maxV = w_.leftPreview->verticalScrollBar()->maximum();
    if (maxV <= 0) return true;
    const bool wrap = w_.wordWrapAction && w_.wordWrapAction->isChecked();
    w_.leftPreview->verticalScrollBar()->setValue(
        wrap ? textwrap::scrollValueForBlock(w_.leftPreview, static_cast<int>(lineOffset))
             : qBound(0, static_cast<int>(lineOffset), maxV));
    return true;
}
