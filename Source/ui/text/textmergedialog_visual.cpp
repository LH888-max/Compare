#include "textmergedialog.h"
#include "textmergedialog_internal.h"
#include "textmergewidgets.h"
#include "diffoverviewwidget.h"
#include "textcomparer.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <algorithm>

using namespace textmergedialog_detail;

namespace {

int sectionStartLine1(const textmerge::TextMergeSection& sec, int pane)
{
    if (pane == 0) return static_cast<int>(sec.baseStartLine);
    if (pane == 1) return static_cast<int>(sec.leftStartLine);
    return static_cast<int>(sec.rightStartLine);
}

int sectionLineCount(const textmerge::TextMergeSection& sec, int pane)
{
    if (pane == 0) return static_cast<int>(sec.baseLineCount);
    if (pane == 1) return static_cast<int>(sec.leftLineCount);
    return static_cast<int>(sec.rightLineCount);
}

int mapLineAcrossPanes(const QVector<textmerge::TextMergeSection>& sections,
                       int fromPane,
                       int toPane,
                       int line0)
{
    if (sections.isEmpty()) return line0;
    const int line1 = line0 + 1;
    int lastTarget0 = 0;
    for (const auto& sec : sections) {
        const int fStart = sectionStartLine1(sec, fromPane);
        const int fCount = sectionLineCount(sec, fromPane);
        const int tStart = sectionStartLine1(sec, toPane);
        const int tCount = sectionLineCount(sec, toPane);
        if (fStart <= 0 || tStart <= 0) continue;

        if (fCount > 0 && line1 >= fStart && line1 < fStart + fCount) {
            if (tCount <= 0) return qMax(0, tStart - 1);
            const double ratio = static_cast<double>(line1 - fStart) / static_cast<double>(fCount);
            const int mapped1 = tStart + qBound(0, qRound(ratio * tCount), qMax(0, tCount - 1));
            return qMax(0, mapped1 - 1);
        }
        if (line1 < fStart) {
            return qMax(0, tStart - 1);
        }
        lastTarget0 = qMax(0, (tStart + qMax(0, tCount - 1)) - 1);
    }
    return lastTarget0;
}

template <typename IntervalVec>
void adjustOrderedIntervals(IntervalVec& items, int pos, int removed, int added, int maxPos)
{
    const int editStart = pos;
    const int editEnd = pos + removed;
    const int delta = added - removed;

    if (removed == 0 && added > 0) {
        int owner = -1;
        // Prefer an empty interval at pos (e.g. Ctrl+Z restoring a previously cleared block)
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i).startPos == pos && items.at(i).endPos == pos) {
                owner = i;
                break;
            }
        }
        if (owner < 0) {
            for (int i = 0; i < items.size(); ++i) {
                if (items.at(i).startPos <= pos && pos < items.at(i).endPos) {
                    owner = i;
                    break;
                }
            }
        }
        if (owner < 0 && !items.isEmpty() && items.last().endPos == pos) {
            owner = items.size() - 1;
        }
        for (int i = 0; i < items.size(); ++i) {
            auto& it = items[i];
            if (i == owner) {
                it.endPos = qBound(it.startPos, it.endPos + added, maxPos);
            } else if (i > owner && it.startPos >= pos) {
                it.startPos = qBound(0, it.startPos + added, maxPos);
                it.endPos = qBound(it.startPos, it.endPos + added, maxPos);
            }
        }
        return;
    }

    bool addedAssigned = false;
    for (int i = 0; i < items.size(); ++i) {
        auto& it = items[i];
        const int s = it.startPos;
        const int e = it.endPos;
        if (e <= editStart) {
            continue;
        }
        if (s >= editEnd) {
            it.startPos = qBound(0, s + delta, maxPos);
            it.endPos = qBound(it.startPos, e + delta, maxPos);
            continue;
        }
        if (s <= editStart && editEnd <= e) {
            it.endPos = qBound(s, e + delta, maxPos);
            addedAssigned = true;
            continue;
        }
        int newS = (s <= editStart) ? s : (s < editEnd ? editStart : s + delta);
        int newE = (e <= editStart) ? e : (e < editEnd ? editStart : e + delta);
        if (!addedAssigned && s <= editStart && e > editStart) {
            newE = qMax(newS, newE + added);
            addedAssigned = true;
        } else if (addedAssigned && newS == editStart && newE == editStart) {
            newS = editStart + added;
            newE = newS;
        }
        it.startPos = qBound(0, newS, maxPos);
        it.endPos = qBound(it.startPos, newE, maxPos);
    }
}

bool textMatchesNormalized(const QString& curText, const QString& expectedNorm)
{
    if (curText == expectedNorm) return true;
    if (!expectedNorm.isEmpty() && !expectedNorm.endsWith(QLatin1Char('\n'))
        && curText == expectedNorm + QLatin1Char('\n')) {
        return true;
    }
    return false;
}

} // namespace

QByteArray TextMergeDialog::buildChoiceReplacement(const QByteArray& baseTxt,
                                                   const QByteArray& leftTxt,
                                                   const QByteArray& rightTxt,
                                                   ConflictChoice choice) const
{
    if (choice == UseBase) return baseTxt;
    if (choice == UseLeft) return leftTxt;
    if (choice == UseRight) return rightTxt;
    const QByteArray& first = (choice == UseBothRightFirst) ? rightTxt : leftTxt;
    const QByteArray& second = (choice == UseBothRightFirst) ? leftTxt : rightTxt;
    QByteArray out = first;
    if (!out.isEmpty() && !second.isEmpty()
        && !out.endsWith('\n') && !out.endsWith('\r')) {
        out += detectedLineEnding_;
    }
    out += second;
    return out;
}

void TextMergeDialog::onOutputContentsChange(int position, int charsRemoved, int charsAdded)
{
    if (updatingOutput_) return;
    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    if (!trackedSections_.isEmpty()) {
        adjustOrderedIntervals(trackedSections_, position, charsRemoved, charsAdded, maxPos);
    }
    if (!trackedConflicts_.isEmpty()) {
        adjustOrderedIntervals(trackedConflicts_, position, charsRemoved, charsAdded, maxPos);
    }
}

void TextMergeDialog::rebuildSourceDiffTags()
{
    const auto buildForPane = [this](MergeCodeEdit* editor, int pane) {
        if (!editor) return;
        const int lineCount = editor->document()->blockCount();
        QVector<MergeLineTag> tags(qMax(0, lineCount), MergeLineTag::Normal);
        for (const auto& sec : sections_) {
            if (sec.source == textmerge::SectionSource::Common) continue;
            const int start1 = sectionStartLine1(sec, pane);
            const int count = sectionLineCount(sec, pane);
            if (start1 <= 0 || count <= 0) continue;

            MergeLineTag tag = MergeLineTag::Normal;
            if (sec.source == textmerge::SectionSource::Conflict) {
                tag = MergeLineTag::Conflict;
            } else if (sec.source == textmerge::SectionSource::BothSame) {
                tag = (pane == 0) ? MergeLineTag::BaseDiff : MergeLineTag::BothDiff;
            } else if (sec.source == textmerge::SectionSource::Left) {
                tag = (pane == 1) ? MergeLineTag::LeftDiff
                    : (pane == 0 ? MergeLineTag::BaseDiff : MergeLineTag::Normal);
            } else if (sec.source == textmerge::SectionSource::Right) {
                tag = (pane == 2) ? MergeLineTag::RightDiff
                    : (pane == 0 ? MergeLineTag::BaseDiff : MergeLineTag::Normal);
            }
            if (tag == MergeLineTag::Normal) continue;
            const int begin0 = qBound(0, start1 - 1, lineCount);
            const int end0 = qBound(begin0, begin0 + count, lineCount);
            for (int i = begin0; i < end0; ++i) {
                tags[i] = tag;
            }
        }
        editor->setLineDiffTags(tags);
    };

    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    if (hasBase) buildForPane(basePreview_, 0);
    else basePreview_->setLineDiffTags({});
    buildForPane(leftPreview_, 1);
    buildForPane(rightPreview_, 2);

    // Compute word-level inline diff highlights for modified/conflicted source lines
    QHash<int, QVector<textcompare::InlineDifferenceRange>> leftInline;
    QHash<int, QVector<textcompare::InlineDifferenceRange>> baseInline;
    QHash<int, QVector<textcompare::InlineDifferenceRange>> rightInline;
    textcompare::TextCompareOptions inlOpts;
    inlOpts.ignoreWhitespace = ignoreWhitespaceCheck_ && ignoreWhitespaceCheck_->isChecked();
    inlOpts.ignoreCase = ignoreCaseCheck_ && ignoreCaseCheck_->isChecked();
    inlOpts.inlineDiffMode = textcompare::InlineDiffMode::Word;
    int budget = 512;
    for (const auto& sec : sections_) {
        if (sec.source == textmerge::SectionSource::Common || budget <= 0) continue;
        const int lStart = qMax(0, static_cast<int>(sec.leftStartLine) - 1);
        const int bStart = qMax(0, static_cast<int>(sec.baseStartLine) - 1);
        const int rStart = qMax(0, static_cast<int>(sec.rightStartLine) - 1);
        if (hasBase && sec.baseLineCount > 0) {
            const int pairsL = qMin<int>(qMin<int>(sec.leftLineCount, sec.baseLineCount), budget);
            for (int k = 0; k < pairsL; ++k) {
                const QTextBlock lb = leftPreview_->document()->findBlockByNumber(lStart + k);
                const QTextBlock bb = basePreview_->document()->findBlockByNumber(bStart + k);
                if (!lb.isValid() || !bb.isValid()) break;
                if (lb.text() == bb.text()) continue;
                const auto d = textcompare::compareInlineText(bb.text(), lb.text(), inlOpts);
                if (!d.rangesB.isEmpty()) leftInline.insert(lStart + k, d.rangesB);
                if (!d.rangesA.isEmpty() && !baseInline.contains(bStart + k)) baseInline.insert(bStart + k, d.rangesA);
                --budget;
            }
            const int pairsR = qMin<int>(qMin<int>(sec.rightLineCount, sec.baseLineCount), budget);
            for (int k = 0; k < pairsR; ++k) {
                const QTextBlock rb = rightPreview_->document()->findBlockByNumber(rStart + k);
                const QTextBlock bb = basePreview_->document()->findBlockByNumber(bStart + k);
                if (!rb.isValid() || !bb.isValid()) break;
                if (rb.text() == bb.text()) continue;
                const auto d = textcompare::compareInlineText(bb.text(), rb.text(), inlOpts);
                if (!d.rangesB.isEmpty()) rightInline.insert(rStart + k, d.rangesB);
                if (!d.rangesA.isEmpty() && !baseInline.contains(bStart + k)) baseInline.insert(bStart + k, d.rangesA);
                --budget;
            }
        } else {
            const int pairsLR = qMin<int>(qMin<int>(sec.leftLineCount, sec.rightLineCount), budget);
            for (int k = 0; k < pairsLR; ++k) {
                const QTextBlock lb = leftPreview_->document()->findBlockByNumber(lStart + k);
                const QTextBlock rb = rightPreview_->document()->findBlockByNumber(rStart + k);
                if (!lb.isValid() || !rb.isValid()) break;
                if (lb.text() == rb.text()) continue;
                const auto d = textcompare::compareInlineText(lb.text(), rb.text(), inlOpts);
                if (!d.rangesA.isEmpty()) leftInline.insert(lStart + k, d.rangesA);
                if (!d.rangesB.isEmpty()) rightInline.insert(rStart + k, d.rangesB);
                --budget;
            }
        }
    }
    leftPreview_->setInlineDiffRanges(leftInline);
    basePreview_->setInlineDiffRanges(hasBase ? baseInline : QHash<int, QVector<textcompare::InlineDifferenceRange>>());
    rightPreview_->setInlineDiffRanges(rightInline);
}

void TextMergeDialog::rebuildOutputSectionMetas()
{
    if (!outputEdit_) return;
    QTextDocument* doc = outputEdit_->document();
    const int blockCount = qMax(0, doc->blockCount());
    QVector<OutputLineMeta> metas(blockCount);
    const int maxPos = qMax(0, doc->characterCount() - 1);

    for (int i = 0; i < trackedSections_.size(); ++i) {
        const TrackedSection& ts = trackedSections_.at(i);
        const int s = qBound(0, ts.startPos, maxPos);
        const int e = qBound(s, ts.endPos, maxPos);
        if (s >= e) continue;

        const QTextBlock startBlock = doc->findBlock(s);
        const QTextBlock endBlock = doc->findBlock(qMax(s, e - 1));
        if (!startBlock.isValid() || !endBlock.isValid()) continue;

        MergeLineTag tag = MergeLineTag::Normal;
        const bool isConflict = ts.data.conflictIndex >= 0
            && ts.data.conflictIndex < trackedConflicts_.size()
            && trackedConflicts_.at(ts.data.conflictIndex).active;
        if (isConflict) {
            tag = MergeLineTag::Conflict;
        } else if (ts.data.source == textmerge::SectionSource::Common) {
            tag = MergeLineTag::Normal;
        } else {
            QTextCursor c(doc);
            c.setPosition(s);
            c.setPosition(e, QTextCursor::KeepAnchor);
            const QString curText = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            const QString leftNorm = normalizeNewlinesToLf(ts.data.leftText);
            const QString rightNorm = normalizeNewlinesToLf(ts.data.rightText);
            const QString baseNorm = normalizeNewlinesToLf(ts.data.baseText);
            const QString bothLR = normalizeNewlinesToLf(
                buildChoiceReplacement(ts.data.baseText, ts.data.leftText, ts.data.rightText, UseBoth));
            const QString bothRL = normalizeNewlinesToLf(
                buildChoiceReplacement(ts.data.baseText, ts.data.leftText, ts.data.rightText, UseBothRightFirst));

            if (ts.hasManualChoice) {
                if (ts.lastChoice == UseLeft && textMatchesNormalized(curText, leftNorm)) tag = MergeLineTag::LeftDiff;
                else if (ts.lastChoice == UseBase && textMatchesNormalized(curText, baseNorm)) tag = MergeLineTag::BaseDiff;
                else if (ts.lastChoice == UseRight && textMatchesNormalized(curText, rightNorm)) tag = MergeLineTag::RightDiff;
                else if ((ts.lastChoice == UseBoth && textMatchesNormalized(curText, bothLR))
                         || (ts.lastChoice == UseBothRightFirst && textMatchesNormalized(curText, bothRL))) {
                    tag = MergeLineTag::BothDiff;
                } else {
                    tag = MergeLineTag::Manual;
                }
            } else if (ts.data.source == textmerge::SectionSource::BothSame && textMatchesNormalized(curText, leftNorm)) {
                tag = MergeLineTag::BothDiff;
            } else if (ts.data.source == textmerge::SectionSource::Left && textMatchesNormalized(curText, leftNorm)) {
                tag = MergeLineTag::LeftDiff;
            } else if (ts.data.source == textmerge::SectionSource::Right && textMatchesNormalized(curText, rightNorm)) {
                tag = MergeLineTag::RightDiff;
            } else if (!leftNorm.isEmpty() && textMatchesNormalized(curText, leftNorm)) {
                tag = MergeLineTag::LeftDiff;
            } else if (!rightNorm.isEmpty() && textMatchesNormalized(curText, rightNorm)) {
                tag = MergeLineTag::RightDiff;
            } else if (!baseNorm.isEmpty() && textMatchesNormalized(curText, baseNorm)) {
                tag = MergeLineTag::BaseDiff;
            } else if (textMatchesNormalized(curText, bothLR) || textMatchesNormalized(curText, bothRL)) {
                tag = MergeLineTag::BothDiff;
            } else {
                tag = MergeLineTag::Manual;
            }
        }

        const bool clickable = (ts.data.source != textmerge::SectionSource::Common);
        const int firstBlk = startBlock.blockNumber();
        const int lastBlk = qMin(blockCount - 1, endBlock.blockNumber());
        for (int b = firstBlk; b <= lastBlk; ++b) {
            metas[b].tag = tag;
            metas[b].sectionIndex = i;
            metas[b].sectionFirstLine = (b == firstBlk);
            metas[b].clickable = clickable;
        }
    }

    outputEdit_->setHasBaseSource(!baseEdit_->text().trimmed().isEmpty());
    outputEdit_->setOutputLineMetas(metas);
    updateMergeOverview();
}

void TextMergeDialog::updateMergeOverview()
{
    if (!mergeOverview_ || !outputEdit_) return;
    QTextDocument* doc = outputEdit_->document();
    const int blockCount = qMax(1, doc->blockCount());
    const int maxPos = qMax(0, doc->characterCount() - 1);
    QVector<bincompare::DifferenceRange> ranges;
    overviewSectionBlocks_.clear();
    int selectedOverviewIdx = -1;
    const int activeConfId = (currentConflict_ >= 0 && currentConflict_ < activeConflictIndices_.size())
        ? activeConflictIndices_.at(currentConflict_) : -1;
    for (const TrackedSection& ts : trackedSections_) {
        if (ts.data.source == textmerge::SectionSource::Common) continue;
        const int s = qBound(0, ts.startPos, maxPos);
        const int e = qBound(s, ts.endPos, maxPos);
        const int firstBlk = doc->findBlock(s).blockNumber();
        const int lastBlk = doc->findBlock(qMax(s, e - 1)).blockNumber();
        bincompare::DifferenceRange r;
        r.offsetA = static_cast<quint64>(qMax(0, firstBlk));
        r.offsetB = r.offsetA;
        r.length = static_cast<quint64>(qMax(1, lastBlk - firstBlk + 1));
        if (activeConfId >= 0 && ts.data.conflictIndex == activeConfId) {
            selectedOverviewIdx = ranges.size();
        }
        ranges.append(r);
        overviewSectionBlocks_.append(firstBlk);
    }
    mergeOverview_->setDifferences(ranges, bincompare::CompareOptions(), static_cast<quint64>(blockCount));
    mergeOverview_->setSelectedIndex(selectedOverviewIdx);
}

void TextMergeDialog::syncSectionsAfterEdit()
{
    QTextDocument* doc = outputEdit_->document();
    const int maxPos = qMax(0, doc->characterCount() - 1);
    for (TrackedSection& ts : trackedSections_) {
        if (ts.data.conflictIndex >= 0 && ts.data.conflictIndex < trackedConflicts_.size()) {
            const TrackedConflict& tc = trackedConflicts_.at(ts.data.conflictIndex);
            if (tc.active) {
                ts.startPos = qBound(0, tc.startPos, maxPos);
                ts.endPos = qBound(ts.startPos, tc.endPos, maxPos);
                ts.hasManualChoice = false;
            }
        }
    }
    rebuildOutputSectionMetas();
    updateMergeSummaryLabel();
}

bool TextMergeDialog::applySectionChoice(int sectionIndex, ConflictChoice choice)
{
    if (busy() || sectionIndex < 0 || sectionIndex >= trackedSections_.size()) return false;
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    if (choice == UseBase && !hasBase) return false;

    TrackedSection& ts = trackedSections_[sectionIndex];
    if (ts.data.source == textmerge::SectionSource::Common) return false;

    QTextDocument* doc = outputEdit_->document();
    const int maxPos = qMax(0, doc->characterCount() - 1);
    const int startPos = qBound(0, ts.startPos, maxPos);
    const int endPos = qBound(startPos, ts.endPos, maxPos);
    if (startPos > endPos) return false;

    const bool wasActiveConflict = ts.data.conflictIndex >= 0
        && ts.data.conflictIndex < trackedConflicts_.size()
        && trackedConflicts_.at(ts.data.conflictIndex).active;

    const QByteArray replacement = buildChoiceReplacement(
        ts.data.baseText, ts.data.leftText, ts.data.rightText, choice);
    QString replacementText = normalizeNewlinesToLf(replacement);

    // Preserve line separator when replacing a non-EOF block that currently ends with '\n'
    if (endPos < maxPos && endPos > startPos && !replacementText.isEmpty()
        && !replacementText.endsWith(QLatin1Char('\n'))) {
        QTextCursor chk(doc);
        chk.setPosition(endPos - 1);
        chk.setPosition(endPos, QTextCursor::KeepAnchor);
        if (chk.selectedText() == QString(QChar::ParagraphSeparator)) {
            replacementText.append(QLatin1Char('\n'));
        }
    }

    ts.lastChoice = choice;
    ts.hasManualChoice = true;
    QTextCursor edit(doc);
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);

    choicesModified_ = true;
    syncConflictsAfterEdit();
    syncSectionsAfterEdit();
    notifyDirty();

    const auto choiceName = [choice]() -> QString {
        switch (choice) {
        case UseLeft: return text("左侧");
        case UseBase: return text("基准");
        case UseRight: return text("右侧");
        case UseBoth: return text("先左后右");
        case UseBothRightFirst: return text("先右后左");
        }
        return QString();
    };
    if (activeConflictIndices_.isEmpty()) {
        outputEdit_->clearActiveHighlight();
        clearSourceConflictHighlights();
        statusLabel_->setText(
            text("已采纳%1内容（Ctrl+Z 可撤销）；当前无待解冲突，可检查结果并保存。").arg(choiceName()));
    } else if (wasActiveConflict) {
        selectConflict(currentConflict_);
        statusLabel_->setText(
            text("已采纳%1内容，剩余 %2 个冲突（Ctrl+Z 可撤销）。")
                .arg(choiceName()).arg(activeConflictIndices_.size()));
    } else {
        statusLabel_->setText(
            text("已切换此区块为%1内容（Ctrl+Z 可撤销），仍有 %2 个冲突待处理。")
                .arg(choiceName()).arg(activeConflictIndices_.size()));
    }
    return true;
}

void TextMergeDialog::handleOutputGutterClick(int blockNumber, int column)
{
    if (busy() || blockNumber < 0) return;
    const int secIdx = outputEdit_->sectionIndexAtBlock(blockNumber);
    if (secIdx < 0 || secIdx >= trackedSections_.size()) return;

    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    ConflictChoice target = UseLeft;
    if (column == 0) {
        target = UseLeft;
    } else if (column == 1) {
        if (!hasBase) return;
        target = UseBase;
    } else if (column == 2) {
        target = UseRight;
    } else {
        const TrackedSection& ts = trackedSections_.at(secIdx);
        const bool isConflict = ts.data.conflictIndex >= 0
            && ts.data.conflictIndex < trackedConflicts_.size()
            && trackedConflicts_.at(ts.data.conflictIndex).active;
        if (isConflict) {
            target = UseLeft;
        } else {
            ConflictChoice cur = ts.hasManualChoice ? ts.lastChoice
                : (ts.data.source == textmerge::SectionSource::Right ? UseRight
                   : (ts.data.source == textmerge::SectionSource::BothSame ? UseBoth : UseLeft));
            if (cur == UseLeft) target = hasBase ? UseBase : UseRight;
            else if (cur == UseBase) target = UseRight;
            else if (cur == UseRight) target = UseBoth;
            else if (cur == UseBoth) target = UseBothRightFirst;
            else target = UseLeft;
        }
    }
    applySectionChoice(secIdx, target);
}

void TextMergeDialog::showOutputGutterMenu(int blockNumber, const QPoint& globalPos)
{
    if (busy() || blockNumber < 0) return;
    const int secIdx = outputEdit_->sectionIndexAtBlock(blockNumber);
    if (secIdx < 0 || secIdx >= trackedSections_.size()) return;

    QMenu menu(this);
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    menu.addAction(text("采用左侧"), this, [this, secIdx]() { applySectionChoice(secIdx, UseLeft); });
    if (hasBase) {
        menu.addAction(text("采用基准"), this, [this, secIdx]() { applySectionChoice(secIdx, UseBase); });
    }
    menu.addAction(text("采用右侧"), this, [this, secIdx]() { applySectionChoice(secIdx, UseRight); });
    menu.addSeparator();
    menu.addAction(text("采用两侧（先左后右）"), this, [this, secIdx]() { applySectionChoice(secIdx, UseBoth); });
    menu.addAction(text("采用两侧（先右后左）"), this, [this, secIdx]() { applySectionChoice(secIdx, UseBothRightFirst); });
    menu.exec(globalPos);
}

void TextMergeDialog::updateMergeSummaryLabel()
{
    if (!mergeSummaryLabel_) return;
    if (originalMergedText_.isNull()) {
        mergeSummaryLabel_->setText(QString());
        return;
    }
    const int autoTotal = mergeSummary_.autoLeftCount + mergeSummary_.autoRightCount
        + mergeSummary_.autoBothSameCount;
    const int totalConflicts = conflicts_.size();
    const int remaining = activeConflictIndices_.size();
    const int resolved = qMax(0, totalConflicts - remaining);

    QString summary;
    if (totalConflicts > 0) {
        summary = text("自动合并 %1（左 %2 · 右 %3%4） · 冲突 %5 / %6（待解 %7）")
                      .arg(autoTotal)
                      .arg(mergeSummary_.autoLeftCount)
                      .arg(mergeSummary_.autoRightCount)
                      .arg(mergeSummary_.autoBothSameCount > 0
                               ? text(" · 同改 %1").arg(mergeSummary_.autoBothSameCount)
                               : QString())
                      .arg(resolved)
                      .arg(totalConflicts)
                      .arg(remaining);
    } else if (autoTotal > 0) {
        summary = text("已自动合并 %1 处（左 %2 · 右 %3%4） · 零冲突")
                      .arg(autoTotal)
                      .arg(mergeSummary_.autoLeftCount)
                      .arg(mergeSummary_.autoRightCount)
                      .arg(mergeSummary_.autoBothSameCount > 0
                               ? text(" · 同改 %1").arg(mergeSummary_.autoBothSameCount)
                               : QString());
    } else {
        summary = text("内容一致 · 零冲突");
    }
    mergeSummaryLabel_->setText(summary);
    mergeSummaryLabel_->setToolTip(summary);
}

void TextMergeDialog::syncSourceScrollFrom(MergeCodeEdit* source)
{
    if (syncingSourceScroll_ || !source || (syncScrollCheck_ && !syncScrollCheck_->isChecked())) {
        return;
    }
    syncingSourceScroll_ = true;
    const int fromPane = (source == basePreview_) ? 0 : (source == leftPreview_ ? 1 : 2);
    const int line0 = source->verticalScrollBar()->value();
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();

    const auto syncTarget = [&](MergeCodeEdit* target, int toPane) {
        if (!target || target == source) return;
        if (toPane == 0 && !hasBase) return;
        const int mapped = mapLineAcrossPanes(sections_, fromPane, toPane, line0);
        QScrollBar* sb = target->verticalScrollBar();
        const int clamped = qBound(sb->minimum(), mapped, sb->maximum());
        if (sb->value() != clamped) {
            sb->setValue(clamped);
        }
    };
    syncTarget(basePreview_, 0);
    syncTarget(leftPreview_, 1);
    syncTarget(rightPreview_, 2);
    syncingSourceScroll_ = false;
}

void TextMergeDialog::syncSourceHScrollFrom(MergeCodeEdit* source)
{
    if (syncingSourceScroll_ || !source || (syncScrollCheck_ && !syncScrollCheck_->isChecked())) {
        return;
    }
    syncingSourceScroll_ = true;
    const int val = source->horizontalScrollBar()->value();
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    for (MergeCodeEdit* target : {basePreview_, leftPreview_, rightPreview_}) {
        if (!target || target == source) continue;
        if (target == basePreview_ && !hasBase) continue;
        QScrollBar* sb = target->horizontalScrollBar();
        const int clamped = qBound(sb->minimum(), val, sb->maximum());
        if (sb->value() != clamped) sb->setValue(clamped);
    }
    syncingSourceScroll_ = false;
}
