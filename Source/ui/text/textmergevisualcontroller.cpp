#include "textmergevisualcontroller.h"
#include "textmergestatecontroller.h"

#include "diffoverviewwidget.h"
#include "printbus.h"
#include "textcomparer.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textminimapwidget.h"
#include "textsyntax.h"

#include <QApplication>
#include <QCheckBox>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace {

inline QString trUtf8(const char* value)
{
    return QString::fromUtf8(value);
}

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
    const auto upper = std::upper_bound(
        sections.cbegin(), sections.cend(), line1,
        [fromPane](int targetLine1, const textmerge::TextMergeSection& sec) {
            return targetLine1 < sectionStartLine1(sec, fromPane);
        });

    const int upperIdx = static_cast<int>(upper - sections.cbegin());
    int lastValidBefore = -1;
    for (int i = upperIdx - 1; i >= 0; --i) {
        const auto& sec = sections.at(i);
        const int fStart = sectionStartLine1(sec, fromPane);
        const int fCount = sectionLineCount(sec, fromPane);
        const int tStart = sectionStartLine1(sec, toPane);
        const int tCount = sectionLineCount(sec, toPane);
        if (fStart <= 0 || tStart <= 0) continue;
        if (lastValidBefore < 0) lastValidBefore = i;
        if (fCount > 0) {
            if (line1 >= fStart && line1 < fStart + fCount) {
                if (tCount <= 0) return qMax(0, tStart - 1);
                const double ratio = static_cast<double>(line1 - fStart) / static_cast<double>(fCount);
                const int mapped1 = tStart + qBound(0, qRound(ratio * tCount), qMax(0, tCount - 1));
                return qMax(0, mapped1 - 1);
            }
            break;
        }
    }

    for (int i = upperIdx; i < sections.size(); ++i) {
        const auto& sec = sections.at(i);
        const int fStart = sectionStartLine1(sec, fromPane);
        const int tStart = sectionStartLine1(sec, toPane);
        if (fStart <= 0 || tStart <= 0) continue;
        if (line1 < fStart) {
            return qMax(0, tStart - 1);
        }
    }

    if (lastValidBefore >= 0) {
        const auto& sec = sections.at(lastValidBefore);
        const int tStart = sectionStartLine1(sec, toPane);
        const int tCount = sectionLineCount(sec, toPane);
        return qMax(0, (tStart + qMax(0, tCount - 1)) - 1);
    }
    return 0;
}

bool buildMergeFindRegex(const QString& needle,
                         bool caseSensitive,
                         bool wholeWord,
                         bool useRegex,
                         QRegularExpression* outRegex,
                         QString* outError)
{
    QString pattern = useRegex ? needle : QRegularExpression::escape(needle);
    if (wholeWord) {
        pattern = QStringLiteral("\\b(?:") + pattern + QStringLiteral(")\\b");
    }
    QRegularExpression::PatternOptions opts = QRegularExpression::UseUnicodePropertiesOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        if (outError) *outError = re.errorString();
        return false;
    }
    *outRegex = re;
    return true;
}

} // namespace

TextMergeVisualController::TextMergeVisualController(const TextMergeVisualPanes& panes)
    : panes_(panes)
{
}

bool TextMergeVisualController::hasBasePath() const
{
    return panes_.baseEdit && !panes_.baseEdit->text().trimmed().isEmpty();
}

void TextMergeVisualController::initSyntaxHighlighters()
{
    baseSyntax_ = new TextSyntaxHighlighter(panes_.basePreview);
    baseSyntax_->setObjectName(QStringLiteral("mergeBaseSyntaxHighlighter"));
    leftSyntax_ = new TextSyntaxHighlighter(panes_.leftPreview);
    leftSyntax_->setObjectName(QStringLiteral("mergeLeftSyntaxHighlighter"));
    rightSyntax_ = new TextSyntaxHighlighter(panes_.rightPreview);
    rightSyntax_->setObjectName(QStringLiteral("mergeRightSyntaxHighlighter"));
    outputSyntax_ = new TextSyntaxHighlighter(panes_.outputEdit);
    outputSyntax_->setObjectName(QStringLiteral("mergeOutputSyntaxHighlighter"));
}

void TextMergeVisualController::setSourceSyntaxPath(int slot, const QString& path, qint64 fileSize)
{
    TextSyntaxHighlighter* syntax = nullptr;
    if (slot == 0) syntax = baseSyntax_;
    else if (slot == 1) syntax = leftSyntax_;
    else if (slot == 2) syntax = rightSyntax_;
    if (!syntax) return;
    constexpr qint64 kSyntaxHighlightLimitBytes = 2ll * 1024ll * 1024ll;
    syntax->setFilePath((!path.isEmpty() && fileSize <= kSyntaxHighlightLimitBytes) ? path : QString());
}

void TextMergeVisualController::setOutputSyntaxPath(const QString& langPath, int mergedSize)
{
    if (!outputSyntax_) return;
    constexpr int kOutputSyntaxLimitBytes = 2 * 1024 * 1024;
    outputSyntax_->setFilePath(mergedSize <= kOutputSyntaxLimitBytes ? langPath : QString());
}

void TextMergeVisualController::rebuildSourceDiffTags(const TextMergeStateController& state)
{
    const auto& sections = state.sections();
    const auto buildForPane = [&sections](MergeCodeEdit* editor, int pane) {
        if (!editor) return;
        const int lineCount = editor->document()->blockCount();
        QVector<MergeLineTag> tags(qMax(0, lineCount), MergeLineTag::Normal);
        for (const auto& sec : sections) {
            if (sec.source == textmerge::SectionSource::Common) continue;
            const int start1 = sectionStartLine1(sec, pane);
            const int count = sectionLineCount(sec, pane);
            if (start1 <= 0 || count <= 0) continue;

            MergeLineTag tag = MergeLineTag::Normal;
            if (sec.source == textmerge::SectionSource::Conflict) {
                tag = MergeLineTag::Conflict;
            } else if (sec.source == textmerge::SectionSource::BothSame) {
                tag = (pane == 0) ? MergeLineTag::BaseDiff : MergeLineTag::BothDiff;
            } else if (sec.source == textmerge::SectionSource::AutoMerged) {
                tag = (pane == 0) ? MergeLineTag::BaseDiff : MergeLineTag::AutoMerged;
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

    const bool hasBase = hasBasePath();
    if (hasBase) buildForPane(panes_.basePreview, 0);
    else panes_.basePreview->setLineDiffTags({});
    buildForPane(panes_.leftPreview, 1);
    buildForPane(panes_.rightPreview, 2);

    QHash<int, QVector<textcompare::InlineDifferenceRange>> leftInline;
    QHash<int, QVector<textcompare::InlineDifferenceRange>> baseInline;
    QHash<int, QVector<textcompare::InlineDifferenceRange>> rightInline;
    textcompare::TextCompareOptions inlOpts;
    inlOpts.ignoreWhitespace = panes_.ignoreWhitespaceCheck && panes_.ignoreWhitespaceCheck->isChecked();
    inlOpts.ignoreCase = panes_.ignoreCaseCheck && panes_.ignoreCaseCheck->isChecked();
    inlOpts.inlineDiffMode = textcompare::InlineDiffMode::Word;
    int budget = 512;
    for (const auto& sec : sections) {
        if (sec.source == textmerge::SectionSource::Common || budget <= 0) continue;
        const int lStart = qMax(0, static_cast<int>(sec.leftStartLine) - 1);
        const int bStart = qMax(0, static_cast<int>(sec.baseStartLine) - 1);
        const int rStart = qMax(0, static_cast<int>(sec.rightStartLine) - 1);
        if (hasBase && sec.baseLineCount > 0) {
            const int pairsL = qMin<int>(qMin<int>(sec.leftLineCount, sec.baseLineCount), budget);
            for (int k = 0; k < pairsL; ++k) {
                const QTextBlock lb = panes_.leftPreview->document()->findBlockByNumber(lStart + k);
                const QTextBlock bb = panes_.basePreview->document()->findBlockByNumber(bStart + k);
                if (!lb.isValid() || !bb.isValid()) break;
                if (lb.text() == bb.text()) continue;
                const auto d = textcompare::compareInlineText(bb.text(), lb.text(), inlOpts);
                if (!d.rangesB.isEmpty()) leftInline.insert(lStart + k, d.rangesB);
                if (!d.rangesA.isEmpty() && !baseInline.contains(bStart + k)) baseInline.insert(bStart + k, d.rangesA);
                --budget;
            }
            const int pairsR = qMin<int>(qMin<int>(sec.rightLineCount, sec.baseLineCount), budget);
            for (int k = 0; k < pairsR; ++k) {
                const QTextBlock rb = panes_.rightPreview->document()->findBlockByNumber(rStart + k);
                const QTextBlock bb = panes_.basePreview->document()->findBlockByNumber(bStart + k);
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
                const QTextBlock lb = panes_.leftPreview->document()->findBlockByNumber(lStart + k);
                const QTextBlock rb = panes_.rightPreview->document()->findBlockByNumber(rStart + k);
                if (!lb.isValid() || !rb.isValid()) break;
                if (lb.text() == rb.text()) continue;
                const auto d = textcompare::compareInlineText(lb.text(), rb.text(), inlOpts);
                if (!d.rangesA.isEmpty()) leftInline.insert(lStart + k, d.rangesA);
                if (!d.rangesB.isEmpty()) rightInline.insert(rStart + k, d.rangesB);
                --budget;
            }
        }
    }
    panes_.leftPreview->setInlineDiffRanges(leftInline);
    panes_.basePreview->setInlineDiffRanges(
        hasBase ? baseInline : QHash<int, QVector<textcompare::InlineDifferenceRange>>());
    panes_.rightPreview->setInlineDiffRanges(rightInline);
}

void TextMergeVisualController::rebuildOutputSectionMetas(const TextMergeStateController& state)
{
    if (!panes_.outputEdit) return;
    QTextDocument* doc = panes_.outputEdit->document();
    const int blockCount = qMax(0, doc->blockCount());
    QVector<OutputLineMeta> metas(blockCount);
    const int maxPos = qMax(0, doc->characterCount() - 1);
    const auto& trackedSections = state.trackedSections();
    const auto& trackedConflicts = state.trackedConflicts();

    for (int i = 0; i < trackedSections.size(); ++i) {
        const MergeTrackedSection& ts = trackedSections.at(i);
        const int s = qBound(0, ts.startPos, maxPos);
        const int e = qBound(s, ts.endPos, maxPos);
        if (s >= e) continue;

        const QTextBlock startBlock = doc->findBlock(s);
        const QTextBlock endBlock = doc->findBlock(qMax(s, e - 1));
        if (!startBlock.isValid() || !endBlock.isValid()) continue;

        MergeLineTag tag = MergeLineTag::Normal;
        const bool isConflict = ts.data.conflictIndex >= 0
            && ts.data.conflictIndex < trackedConflicts.size()
            && trackedConflicts.at(ts.data.conflictIndex).active;
        if (isConflict) {
            tag = MergeLineTag::Conflict;
        } else if (ts.data.source == textmerge::SectionSource::Common) {
            tag = MergeLineTag::Normal;
        } else {
            QTextCursor c(doc);
            c.setPosition(s);
            c.setPosition(e, QTextCursor::KeepAnchor);
            const QString curText = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            const QString leftNorm = TextMergeStateController::normalizeNewlinesToLf(ts.data.leftText);
            const QString rightNorm = TextMergeStateController::normalizeNewlinesToLf(ts.data.rightText);
            const QString baseNorm = TextMergeStateController::normalizeNewlinesToLf(ts.data.baseText);
            const QString bothLR = TextMergeStateController::normalizeNewlinesToLf(
                state.buildChoiceReplacement(ts.data.baseText, ts.data.leftText, ts.data.rightText,
                                             MergeConflictChoice::UseBoth));
            const QString bothRL = TextMergeStateController::normalizeNewlinesToLf(
                state.buildChoiceReplacement(ts.data.baseText, ts.data.leftText, ts.data.rightText,
                                             MergeConflictChoice::UseBothRightFirst));
            const auto matches = &TextMergeStateController::textMatchesNormalized;

            const QString autoNorm = ts.data.source == textmerge::SectionSource::AutoMerged
                ? TextMergeStateController::normalizeNewlinesToLf(ts.data.mergedText) : QString();

            if (ts.hasManualChoice) {
                if (ts.lastChoice == MergeConflictChoice::UseLeft && matches(curText, leftNorm)) tag = MergeLineTag::LeftDiff;
                else if (ts.lastChoice == MergeConflictChoice::UseBase && matches(curText, baseNorm)) tag = MergeLineTag::BaseDiff;
                else if (ts.lastChoice == MergeConflictChoice::UseRight && matches(curText, rightNorm)) tag = MergeLineTag::RightDiff;
                else if ((ts.lastChoice == MergeConflictChoice::UseBoth && matches(curText, bothLR))
                         || (ts.lastChoice == MergeConflictChoice::UseBothRightFirst && matches(curText, bothRL))) {
                    tag = MergeLineTag::BothDiff;
                } else if (!autoNorm.isEmpty() && matches(curText, autoNorm)) {
                    tag = MergeLineTag::AutoMerged;
                } else {
                    tag = MergeLineTag::Manual;
                }
            } else if (ts.data.source == textmerge::SectionSource::BothSame && matches(curText, leftNorm)) {
                tag = MergeLineTag::BothDiff;
            } else if (ts.data.source == textmerge::SectionSource::AutoMerged && !autoNorm.isEmpty() && matches(curText, autoNorm)) {
                tag = MergeLineTag::AutoMerged;
            } else if (ts.data.source == textmerge::SectionSource::Left && matches(curText, leftNorm)) {
                tag = MergeLineTag::LeftDiff;
            } else if (ts.data.source == textmerge::SectionSource::Right && matches(curText, rightNorm)) {
                tag = MergeLineTag::RightDiff;
            } else if (!leftNorm.isEmpty() && matches(curText, leftNorm)) {
                tag = MergeLineTag::LeftDiff;
            } else if (!rightNorm.isEmpty() && matches(curText, rightNorm)) {
                tag = MergeLineTag::RightDiff;
            } else if (!baseNorm.isEmpty() && matches(curText, baseNorm)) {
                tag = MergeLineTag::BaseDiff;
            } else if (matches(curText, bothLR) || matches(curText, bothRL)) {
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

    panes_.outputEdit->setHasBaseSource(hasBasePath());
    panes_.outputEdit->setOutputLineMetas(metas);
    if (panes_.outputMinimap) {
        QHash<int, TextMinimapWidget::DiffMark> marks;
        for (int b = 0; b < metas.size(); ++b) {
            const MergeLineTag t = metas.at(b).tag;
            if (t == MergeLineTag::Conflict) marks.insert(b, TextMinimapWidget::DiffMark::Different);
            else if (t == MergeLineTag::LeftDiff || t == MergeLineTag::RightDiff) marks.insert(b, TextMinimapWidget::DiffMark::Missing);
            else if (t == MergeLineTag::Manual) marks.insert(b, TextMinimapWidget::DiffMark::Moved);
            else if (t != MergeLineTag::Normal) marks.insert(b, TextMinimapWidget::DiffMark::Minor);
        }
        panes_.outputMinimap->setBlockMarks(marks);
    }
    updateMergeOverview(state);
}

void TextMergeVisualController::updateMergeOverview(const TextMergeStateController& state)
{
    if (!panes_.mergeOverview || !panes_.outputEdit) return;
    QTextDocument* doc = panes_.outputEdit->document();
    const int blockCount = qMax(1, doc->blockCount());
    const int maxPos = qMax(0, doc->characterCount() - 1);
    QVector<bincompare::DifferenceRange> ranges;
    overviewSectionBlocks_.clear();
    int selectedOverviewIdx = -1;
    const auto& activeIndices = state.activeConflictIndices();
    const int cur = state.currentConflict();
    const int activeConfId = (cur >= 0 && cur < activeIndices.size()) ? activeIndices.at(cur) : -1;
    for (const MergeTrackedSection& ts : state.trackedSections()) {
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
    panes_.mergeOverview->setDifferences(ranges, bincompare::CompareOptions(), static_cast<quint64>(blockCount));
    panes_.mergeOverview->setSelectedIndex(selectedOverviewIdx);
}

void TextMergeVisualController::updateMergeSummaryLabel(const TextMergeStateController& state)
{
    if (!panes_.mergeSummaryLabel) return;
    const QString summary = state.buildSummaryText();
    panes_.mergeSummaryLabel->setText(summary);
    panes_.mergeSummaryLabel->setToolTip(summary);
}

void TextMergeVisualController::configureConflictTable(QTableView* table,
                                                       MergeConflictTableModel* model) const
{
    if (!table || !model) return;
    table->setModel(model);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table->verticalHeader()->setDefaultSectionSize(24);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    table->setColumnWidth(0, 88);
    table->setColumnWidth(1, 132);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setMaximumHeight(84);
    table->hide();
}

void TextMergeVisualController::showOutputGutterMenu(
    QWidget* parent,
    int sectionIndex,
    const QPoint& globalPos,
    const std::function<void(int, MergeConflictChoice)>& onChoice,
    const QString& resolutionNote) const
{
    QMenu menu(parent);
    if (!resolutionNote.isEmpty()) {
        QAction* noteAct = menu.addAction(trUtf8("智能消解：%1").arg(resolutionNote));
        noteAct->setEnabled(false);
        menu.addSeparator();
    }
    menu.addAction(trUtf8("采用左侧"), parent, [onChoice, sectionIndex]() { onChoice(sectionIndex, MergeConflictChoice::UseLeft); });
    if (hasBasePath()) {
        menu.addAction(trUtf8("采用基准"), parent, [onChoice, sectionIndex]() { onChoice(sectionIndex, MergeConflictChoice::UseBase); });
    }
    menu.addAction(trUtf8("采用右侧"), parent, [onChoice, sectionIndex]() { onChoice(sectionIndex, MergeConflictChoice::UseRight); });
    menu.addSeparator();
    menu.addAction(trUtf8("采用两侧（先左后右）"), parent, [onChoice, sectionIndex]() { onChoice(sectionIndex, MergeConflictChoice::UseBoth); });
    menu.addAction(trUtf8("采用两侧（先右后左）"), parent, [onChoice, sectionIndex]() { onChoice(sectionIndex, MergeConflictChoice::UseBothRightFirst); });
    menu.exec(globalPos);
}

void TextMergeVisualController::showOutputContextMenu(
    QWidget* parent,
    const QPoint& localPos,
    bool canChooseConflict,
    bool hasBase,
    const std::function<void(MergeConflictChoice)>& onChoice,
    const std::function<void()>& onPrevConflict,
    const std::function<void()>& onNextConflict)
{
    if (!panes_.outputEdit) return;
    QMenu* menu = panes_.outputEdit->createStandardContextMenu(localPos);
    if (!menu) return;
    menu->addSeparator();
    if (canChooseConflict) {
        menu->addAction(trUtf8("采用左侧 (Alt+L)"), parent, [onChoice]() { onChoice(MergeConflictChoice::UseLeft); });
        if (hasBase) {
            menu->addAction(trUtf8("采用基准 (Alt+B)"), parent, [onChoice]() { onChoice(MergeConflictChoice::UseBase); });
        }
        menu->addAction(trUtf8("采用右侧 (Alt+R)"), parent, [onChoice]() { onChoice(MergeConflictChoice::UseRight); });
        menu->addAction(trUtf8("采用两侧：先左后右 (Alt+Shift+B)"), parent, [onChoice]() { onChoice(MergeConflictChoice::UseBoth); });
        menu->addAction(trUtf8("采用两侧：先右后左 (Alt+Shift+R)"), parent, [onChoice]() { onChoice(MergeConflictChoice::UseBothRightFirst); });
        menu->addSeparator();
    }
    menu->addAction(trUtf8("查找 (Ctrl+F)"), parent, [this]() { openFindBar(false); });
    menu->addAction(trUtf8("替换 (Ctrl+H)"), parent, [this]() { openFindBar(true); });
    menu->addSeparator();
    menu->addAction(trUtf8("上一冲突 (F7)"), parent, [onPrevConflict]() { onPrevConflict(); });
    menu->addAction(trUtf8("下一冲突 (F8)"), parent, [onNextConflict]() { onNextConflict(); });
    QPointer<QMenu> menuGuard(menu);
    menu->exec(panes_.outputEdit->mapToGlobal(localPos));
    if (menuGuard) {
        menuGuard->deleteLater();
    }
}

void TextMergeVisualController::rebuildConflictTable(QTableView* table,
                                                     MergeConflictTableModel* model,
                                                     const TextMergeStateController& state) const
{
    if (!table || !model || !panes_.outputEdit) return;
    const auto& active = state.activeConflictIndices();
    const auto& tracked = state.trackedConflicts();
    QVector<MergeConflictTableRow> rows;
    rows.reserve(active.size());
    QTextDocument* doc = panes_.outputEdit->document();
    const int maxPos = qMax(0, doc->characterCount() - 1);
    for (int row = 0; row < active.size(); ++row) {
        const MergeTrackedConflict& tc = tracked.at(active.at(row));
        const int s = qBound(0, tc.startPos, maxPos);
        const int e = qBound(s, tc.endPos, maxPos);
        const int startLine = doc->findBlock(s).blockNumber() + 1;
        const int endLine = doc->findBlock(qMax(s, e - 1)).blockNumber() + 1;
        rows.append(MergeConflictTableRow{
            row + 1,
            tc.data.baseStartLine,
            tc.data.baseEndLine,
            startLine,
            qMax(startLine, endLine)
        });
    }
    model->setRows(std::move(rows));
    table->setVisible(!active.isEmpty());
}

void TextMergeVisualController::updateAnchorMarks(const TextMergeStateController& state,
                                                  QWidget* propertyHost)
{
    const bool hasBase = hasBasePath();
    QVector<int> baseLines0;
    QVector<int> leftLines0;
    QVector<int> rightLines0;
    for (const textmerge::MergeAnchor& a : state.anchors()) {
        if (hasBase) {
            if (a.baseLine > 0) baseLines0.append(static_cast<int>(a.baseLine - 1));
            if (a.sideLine > 0) {
                if (a.rightSide) rightLines0.append(static_cast<int>(a.sideLine - 1));
                else leftLines0.append(static_cast<int>(a.sideLine - 1));
            }
        } else {
            if (a.baseLine > 0) leftLines0.append(static_cast<int>(a.baseLine - 1));
            if (a.sideLine > 0) rightLines0.append(static_cast<int>(a.sideLine - 1));
        }
    }
    const bool hasConflictHl = state.hasSourceConflictHighlight();
    const auto& hl = state.highlightedConflict();
    const auto applyRange = [hasConflictHl](MergeCodeEdit* ed, quint64 start1, quint64 end1) {
        if (hasConflictHl && start1 > 0) {
            const int s0 = static_cast<int>(start1 - 1);
            const int e0 = (end1 >= start1) ? static_cast<int>(end1 - 1) : s0;
            ed->setActiveHighlightRange(s0, e0);
        } else {
            ed->clearActiveHighlight();
        }
    };
    panes_.basePreview->setAnchorLines(baseLines0);
    panes_.leftPreview->setAnchorLines(leftLines0);
    panes_.rightPreview->setAnchorLines(rightLines0);
    applyRange(panes_.basePreview, hasBase ? hl.baseStartLine : 0, hasBase ? hl.baseEndLine : 0);
    applyRange(panes_.leftPreview,
               hl.leftStartLine > 0 ? hl.leftStartLine : hl.baseStartLine,
               hl.leftStartLine > 0 ? hl.leftEndLine : hl.baseEndLine);
    applyRange(panes_.rightPreview,
               hl.rightStartLine > 0 ? hl.rightStartLine : hl.baseStartLine,
               hl.rightStartLine > 0 ? hl.rightEndLine : hl.baseEndLine);
    if (propertyHost) {
        propertyHost->setProperty("mergeAnchorCount", state.anchorCount());
    }
}

void TextMergeVisualController::highlightSourceConflict(TextMergeStateController& state,
                                                        const textmerge::TextMergeConflict& conflict,
                                                        QWidget* propertyHost)
{
    state.setSourceConflictHighlight(conflict);
    updateAnchorMarks(state, propertyHost);

    const bool prevSync = syncingSourceScroll_;
    syncingSourceScroll_ = true;
    const auto scrollToLine = [](QPlainTextEdit* editor, quint64 line1Based) {
        if (!editor || line1Based == 0 || editor->document()->blockCount() <= 0) return;
        const int blkNum = qBound(0, static_cast<int>(line1Based - 1),
                                  editor->document()->blockCount() - 1);
        editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(blkNum)));
        editor->centerCursor();
    };
    if (hasBasePath()) {
        scrollToLine(panes_.basePreview, conflict.baseStartLine);
    }
    scrollToLine(panes_.leftPreview,
                 conflict.leftStartLine > 0 ? conflict.leftStartLine : conflict.baseStartLine);
    scrollToLine(panes_.rightPreview,
                 conflict.rightStartLine > 0 ? conflict.rightStartLine : conflict.baseStartLine);
    syncingSourceScroll_ = prevSync;
}

void TextMergeVisualController::clearSourceConflictHighlights(TextMergeStateController& state,
                                                              QWidget* propertyHost)
{
    if (!state.hasSourceConflictHighlight()) return;
    state.clearSourceConflictHighlight();
    updateAnchorMarks(state, propertyHost);
}

void TextMergeVisualController::syncSourceScrollFrom(const TextMergeStateController& state,
                                                     MergeCodeEdit* source)
{
    if (syncingSourceScroll_ || !source
        || (panes_.syncScrollCheck && !panes_.syncScrollCheck->isChecked())) {
        return;
    }
    syncingSourceScroll_ = true;
    const int fromPane = (source == panes_.basePreview) ? 0 : (source == panes_.leftPreview ? 1 : 2);
    const int line0 = source->verticalScrollBar()->value();
    const bool hasBase = hasBasePath();

    const auto syncTarget = [&](MergeCodeEdit* target, int toPane) {
        if (!target || target == source) return;
        if (toPane == 0 && !hasBase) return;
        const int mapped = mapLineAcrossPanes(state.sections(), fromPane, toPane, line0);
        QScrollBar* sb = target->verticalScrollBar();
        const int clamped = qBound(sb->minimum(), mapped, sb->maximum());
        if (sb->value() != clamped) sb->setValue(clamped);
    };
    syncTarget(panes_.basePreview, 0);
    syncTarget(panes_.leftPreview, 1);
    syncTarget(panes_.rightPreview, 2);
    syncingSourceScroll_ = false;
}

void TextMergeVisualController::syncSourceHScrollFrom(MergeCodeEdit* source)
{
    if (syncingSourceScroll_ || !source
        || (panes_.syncScrollCheck && !panes_.syncScrollCheck->isChecked())) {
        return;
    }
    syncingSourceScroll_ = true;
    const int val = source->horizontalScrollBar()->value();
    const bool hasBase = hasBasePath();
    for (MergeCodeEdit* target : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview}) {
        if (!target || target == source) continue;
        if (target == panes_.basePreview && !hasBase) continue;
        QScrollBar* sb = target->horizontalScrollBar();
        const int clamped = qBound(sb->minimum(), val, sb->maximum());
        if (sb->value() != clamped) sb->setValue(clamped);
    }
    syncingSourceScroll_ = false;
}

void TextMergeVisualController::scrollToOverviewDifference(int idx)
{
    if (idx < 0 || idx >= overviewSectionBlocks_.size() || !panes_.outputEdit) return;
    const int blk = overviewSectionBlocks_.at(idx);
    const QTextBlock b = panes_.outputEdit->document()->findBlockByNumber(blk);
    if (b.isValid()) {
        panes_.outputEdit->setTextCursor(QTextCursor(b));
        panes_.outputEdit->centerCursor();
        panes_.outputEdit->setFocus();
    }
}

void TextMergeVisualController::scrollToOverviewLine(quint64 line0)
{
    if (!panes_.outputEdit) return;
    const int blk = qBound(0, static_cast<int>(line0),
                           qMax(0, panes_.outputEdit->document()->blockCount() - 1));
    const QTextBlock b = panes_.outputEdit->document()->findBlockByNumber(blk);
    if (b.isValid()) {
        panes_.outputEdit->setTextCursor(QTextCursor(b));
        panes_.outputEdit->centerCursor();
    }
}

void TextMergeVisualController::clearSearchHighlights()
{
    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
        if (ed) ed->clearSearchHighlight();
    }
    resetFindAnchor();
}

void TextMergeVisualController::resetFindAnchor()
{
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
}

void TextMergeVisualController::openFindBar(bool withReplace)
{
    if (!panes_.findBar) return;
    QWidget* fw = QApplication::focusWidget();
    MergeCodeEdit* focused = nullptr;
    for (MergeCodeEdit* ed : {panes_.outputEdit, panes_.leftPreview, panes_.basePreview, panes_.rightPreview}) {
        if (ed && (fw == ed || ed->isAncestorOf(fw))) {
            focused = ed;
            break;
        }
    }
    if (focused) {
        const QString sel = focused->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
            panes_.findBar->setNeedle(sel);
        }
    }
    panes_.findBar->open(withReplace);
    updateFindSummary();
}

void TextMergeVisualController::updateFindSummary()
{
    if (!panes_.findBar || !panes_.findBar->isVisible()) return;
    resetFindAnchor();
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        panes_.findBar->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(trUtf8("正则无效：") + err);
        return;
    }
    const int scope = panes_.findBar->scopeId();
    QVector<MergeCodeEdit*> targets;
    if (scope == 0) targets = {panes_.outputEdit, panes_.leftPreview, panes_.basePreview, panes_.rightPreview};
    else if (scope == 1) targets = {panes_.outputEdit};
    else if (scope == 2) targets = {panes_.leftPreview};
    else if (scope == 3) targets = {panes_.basePreview};
    else targets = {panes_.rightPreview};

    constexpr int kMaxSummaryHits = 10000;
    int total = 0;
    bool capped = false;
    for (MergeCodeEdit* ed : targets) {
        if (!ed || capped) continue;
        if (ed->document()->characterCount() > 2 * 1024 * 1024) {
            panes_.findBar->setStatusText(trUtf8("按 Enter 查找"));
            return;
        }
        auto it = re.globalMatch(ed->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            if (++total > kMaxSummaryHits) {
                capped = true;
                break;
            }
        }
    }
    panes_.findBar->setStatusText(
        capped ? trUtf8("共 10000+ 处匹配")
               : (total > 0 ? trUtf8("共 %1 处匹配").arg(total) : trUtf8("未找到匹配项")));
}

void TextMergeVisualController::runFind(bool backwards)
{
    if (!panes_.findBar) return;
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        panes_.findBar->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(trUtf8("正则无效：") + err);
        return;
    }

    struct PaneEntry { MergeCodeEdit* edit; QString label; };
    const int scope = panes_.findBar->scopeId();
    QVector<PaneEntry> panes;
    if (scope == 0) {
        panes = {{panes_.outputEdit, trUtf8("输出")}, {panes_.leftPreview, trUtf8("左侧")},
                 {panes_.basePreview, trUtf8("基准")}, {panes_.rightPreview, trUtf8("右侧")}};
    } else if (scope == 1) {
        panes = {{panes_.outputEdit, trUtf8("输出")}};
    } else if (scope == 2) {
        panes = {{panes_.leftPreview, trUtf8("左侧")}};
    } else if (scope == 3) {
        panes = {{panes_.basePreview, trUtf8("基准")}};
    } else {
        panes = {{panes_.rightPreview, trUtf8("右侧")}};
    }

    struct MatchHit { int paneIdx; int start; int len; };
    QVector<MatchHit> hits;
    for (int p = 0; p < panes.size(); ++p) {
        if (!panes.at(p).edit) continue;
        auto it = re.globalMatch(panes.at(p).edit->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            hits.append({p, static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength())});
            if (hits.size() >= 10000) break;
        }
        if (hits.size() >= 10000) break;
    }
    if (hits.isEmpty()) {
        clearSearchHighlights();
        panes_.findBar->setStatusText(trUtf8("未找到匹配项"));
        return;
    }

    int curPane = -1;
    int curPos = 0;
    if (lastFindPane_) {
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit == lastFindPane_) {
                curPane = p;
                curPos = backwards ? lastFindStart_ : lastFindEnd_;
                break;
            }
        }
    }
    if (curPane < 0) {
        QWidget* fw = QApplication::focusWidget();
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit && (fw == panes.at(p).edit || panes.at(p).edit->isAncestorOf(fw))) {
                curPane = p;
                curPos = backwards ? panes.at(p).edit->textCursor().selectionStart()
                                   : panes.at(p).edit->textCursor().selectionEnd();
                break;
            }
        }
    }

    int chosen = -1;
    if (curPane < 0) {
        chosen = backwards ? (hits.size() - 1) : 0;
    } else if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            if (hits.at(i).paneIdx > curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start >= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            if (hits.at(i).paneIdx < curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start + hits.at(i).len <= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }

    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
        if (ed) ed->clearSearchHighlight();
    }
    const MatchHit& hit = hits.at(chosen);
    MergeCodeEdit* target = panes.at(hit.paneIdx).edit;
    QTextCursor c(target->document());
    c.setPosition(hit.start);
    c.setPosition(hit.start + hit.len, QTextCursor::KeepAnchor);
    target->setTextCursor(c);
    target->centerCursor();
    target->setSearchHighlight(hit.start, hit.start + hit.len);
    lastFindPane_ = target;
    lastFindStart_ = hit.start;
    lastFindEnd_ = hit.start + hit.len;
    const int lineNum = target->document()->findBlock(hit.start).blockNumber() + 1;
    panes_.findBar->setStatusText(trUtf8("%1 / %2 · %3第 %4 行")
                                      .arg(chosen + 1).arg(hits.size())
                                      .arg(panes.at(hit.paneIdx).label).arg(lineNum));
}

void TextMergeVisualController::runReplace(bool replaceAll, bool isBusy)
{
    if (!panes_.findBar || !panes_.outputEdit || isBusy) return;
    if (panes_.findBar->scopeId() >= 2) {
        panes_.findBar->setStatusText(trUtf8("源窗格为只读，请切至“合并结果”或“全部窗格”后替换"));
        return;
    }
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        panes_.findBar->setStatusText(trUtf8("请输入查找内容"));
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(trUtf8("正则无效：") + err);
        return;
    }
    const QString replacement = panes_.findBar->replacement();
    const bool useRegex = panes_.findBar->useRegex();
    const QString docText = panes_.outputEdit->toPlainText();

    if (replaceAll) {
        QVector<QRegularExpressionMatch> matches;
        auto it = re.globalMatch(docText);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() > 0) matches.append(m);
        }
        if (matches.isEmpty()) {
            panes_.findBar->setStatusText(trUtf8("合并结果中未找到匹配项"));
            return;
        }
        QTextCursor edit(panes_.outputEdit->document());
        edit.beginEditBlock();
        for (int i = matches.size() - 1; i >= 0; --i) {
            const auto& m = matches.at(i);
            const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement;
            edit.setPosition(static_cast<int>(m.capturedStart()));
            edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
            edit.insertText(rep);
        }
        edit.endEditBlock();
        panes_.outputEdit->setTextCursor(edit);
        panes_.findBar->setStatusText(trUtf8("已在合并结果中替换 %1 处").arg(matches.size()));
        return;
    }

    QTextCursor cur = panes_.outputEdit->textCursor();
    auto findNextNonEmpty = [&](int startPos) -> QRegularExpressionMatch {
        int pos = startPos;
        while (pos <= docText.size()) {
            QRegularExpressionMatch cand = re.match(docText, pos);
            if (!cand.hasMatch()) return {};
            if (cand.capturedLength() > 0) return cand;
            pos = static_cast<int>(cand.capturedStart()) + 1;
        }
        return {};
    };
    QRegularExpressionMatch m = findNextNonEmpty(cur.selectionStart());
    if (!m.hasMatch()) m = findNextNonEmpty(0);
    if (!m.hasMatch()) {
        panes_.findBar->setStatusText(trUtf8("合并结果中未找到匹配项"));
        return;
    }
    const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement;
    QTextCursor edit(panes_.outputEdit->document());
    edit.beginEditBlock();
    edit.setPosition(static_cast<int>(m.capturedStart()));
    edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
    edit.insertText(rep);
    edit.endEditBlock();
    panes_.outputEdit->setTextCursor(edit);
    panes_.outputEdit->centerCursor();
    panes_.findBar->setStatusText(trUtf8("已在合并结果中替换 1 处"));
}

void TextMergeVisualController::refreshOnPaletteChange()
{
    if (baseSyntax_) baseSyntax_->rehighlight();
    if (leftSyntax_) leftSyntax_->rehighlight();
    if (rightSyntax_) rightSyntax_->rehighlight();
    if (outputSyntax_) outputSyntax_->rehighlight();
    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
        if (ed) {
            ed->refreshViewportHighlights();
            if (ed->gutterWidget()) ed->gutterWidget()->update();
        }
    }
}

bool TextMergeVisualController::canPrint() const
{
    return panes_.outputEdit && !panes_.outputEdit->document()->isEmpty();
}

bool TextMergeVisualController::exportPdfReport(const TextMergeStateController& state,
                                                const QString& path,
                                                QString* error) const
{
    if (!canPrint()) {
        if (error) *error = trUtf8("当前没有可导出的三方合并结果。");
        return false;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    const int limit = qMin(lines.size(), 1500);
    for (int i = 0; i < limit; ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = trUtf8("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{trUtf8("基准文件"), panes_.baseEdit->text()},
         {trUtf8("左侧文件"), panes_.leftEdit->text()},
         {trUtf8("右侧文件"), panes_.rightEdit->text()},
         {trUtf8("冲突数"), QString::number(state.conflicts().size())}},
        {trUtf8("行号"), trUtf8("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextMergeVisualController::printPreview(QWidget* parent) const
{
    if (!canPrint()) {
        QMessageBox::information(parent, trUtf8("打印预览"), trUtf8("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = trUtf8("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{trUtf8("基准文件"), panes_.baseEdit->text()},
         {trUtf8("左侧文件"), panes_.leftEdit->text()},
         {trUtf8("右侧文件"), panes_.rightEdit->text()}},
        {trUtf8("行号"), trUtf8("合并输出内容")},
        rows);
    printbus::preview(parent, job);
}

void TextMergeVisualController::promptExportPdf(QWidget* parent) const
{
    if (!canPrint()) {
        QMessageBox::information(parent, trUtf8("导出 PDF"), trUtf8("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = trUtf8("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{trUtf8("基准文件"), panes_.baseEdit->text()},
         {trUtf8("左侧文件"), panes_.leftEdit->text()},
         {trUtf8("右侧文件"), panes_.rightEdit->text()}},
        {trUtf8("行号"), trUtf8("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    printbus::promptExportPdf(parent, job);
}
