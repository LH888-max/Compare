#include "textvisualhighlighter.h"
#include "textaligncontroller.h"
#include "textcomparewidgets.h"
#include "textpreviewedit.h"
#include "textrulepresets.h"
#include "textsessioncodec.h"
#include "textsyntax.h"
#include "textwindowreader.h"
#include "textwraplayout.h"

#include "apptheme_tokens.h"
#include "diffoverviewwidget.h"
#include "i18n.h"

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


} // namespace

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
    lbl->setText(line == 0 ? i18n::tr("-:-") : i18n::tr("%1:%2").arg(line).arg(col));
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

void TextVisualHighlighter::applyPrecomputedAlignedPreview(
    const QString& displayLeft,
    const QString& displayRight,
    const AlignedTextPreview& aligned,
    const QVector<int>& preBlockA,
    const QVector<int>& preBlockB,
    const QVector<textcompare::TextDifference>& differences,
    QVector<int>* blockA,
    QVector<int>* blockB)
{
    if (aligned.valid && preBlockA.size() == differences.size() && preBlockB.size() == differences.size()) {
        w_.leftPreview->setPlainText(aligned.textA);
        w_.rightPreview->setPlainText(aligned.textB);
        w_.leftPreview->setSourceLines(aligned.linesA);
        w_.rightPreview->setSourceLines(aligned.linesB);
        *blockA = preBlockA;
        *blockB = preBlockB;
        invalidateInlineDiffCache();
        return;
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
    timeLabel->setText(i18n::tr("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
    editModeLabel->setText(autoLive ? i18n::tr("实时编辑") : i18n::tr("只读"));
    QString tip;
    if (equal) {
        iconLabel->hide();
        statusLabel->setText(i18n::tr("0 个差异段"));
        stateLabel->setText(i18n::tr("相同"));
        tip = i18n::tr("比较结论：左右文本内容相同。");
    } else if (maxDiffReached && stopAtMax) {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        statusLabel->setText(i18n::tr("%1+ 个差异段").arg(sectionCount));
        stateLabel->setText(i18n::tr("扫描提前停止"));
        tip = i18n::tr("比较结论：左右文本存在差异。扫描提前停止，至少发现并保留前 %1 处；后续内容尚未扫描。")
                  .arg(differences.size());
    } else if (maxDiffReached) {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        statusLabel->setText(i18n::tr("%1+ 个差异段").arg(sectionCount));
        stateLabel->setText(i18n::tr("差异 · 显示前 %1").arg(differences.size()));
        tip = i18n::tr("比较结论：左右文本存在差异。已完整扫描，共发现 %1 处；当前保留前 %2 处，可在高级规则中调整上限或导出当前结果。")
                  .arg(differencesFound).arg(differences.size());
    } else {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        int minorCount = 0;
        for (const auto& d : differences) if (d.minor) ++minorCount;
        const int importantCount = static_cast<int>(differences.size()) - minorCount;
        statusLabel->setText(i18n::tr("%1 个差异段").arg(sectionCount));
        if (minorCount > 0) {
            stateLabel->setText(importantCount == 0 ? i18n::tr("仅次要差异") : i18n::tr("差异"));
            tip = i18n::tr("比较结论：共发现 %1 处差异（重要 %2 处，不重要 %3 处）；点击工具栏“次要”可一键忽略或显示不重要差异。")
                      .arg(differencesFound).arg(importantCount).arg(minorCount);
        } else {
            stateLabel->setText(i18n::tr("差异"));
            tip = i18n::tr("比较结论：左右文本存在差异，共发现 %1 处；F7/F8 可定位上一差异区段或下一差异区段。")
                      .arg(differencesFound);
        }
    }
    if (!notice.isEmpty()) {
        stateLabel->setText(stateLabel->text() + i18n::tr(" · ") + notice);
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
    timeLabel->setText(i18n::tr("动态"));
    QString tip;
    if (equal) {
        iconLabel->hide();
        statusLabel->setText(i18n::tr("动态重比较完成：两侧当前编辑内容相同。"));
        stateLabel->setText(i18n::tr("相同"));
        tip = statusLabel->text();
    } else {
        iconLabel->setText(QString::fromUtf8("≠"));
        iconLabel->show();
        int minorCount = 0;
        for (const auto& d : differences) if (d.minor) ++minorCount;
        const int importantCount = static_cast<int>(differences.size()) - minorCount;
        if (minorCount > 0 && importantCount == 0) {
            stateLabel->setText(i18n::tr("仅次要差异"));
            statusLabel->setText(i18n::tr("动态重比较完成：当前编辑内容仅有 %1 处次要差异。").arg(diffFound));
        } else {
            stateLabel->setText(i18n::tr("差异"));
            statusLabel->setText(i18n::tr("动态重比较完成：当前编辑内容有 %1 处差异。").arg(diffFound));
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
    if (sectionLen <= 0) reason = i18n::tr("选择一处差异后复制当前连续差异段");
    else if (maxDiffReached) reason = i18n::tr("当前结果只保留了部分差异，不能安全复制差异段");
    else if (!previewLoaded) reason = i18n::tr("当前文本未建立完整预览，不能安全复制差异段");
    else if (inlineEditing) reason = i18n::tr("当前连续差异段包含 %1 行；单击即可就地采纳（Ctrl+Z 撤销）").arg(sectionLen);
    else reason = i18n::tr("当前连续差异段包含 %1 行；单击即可在主窗格采纳").arg(sectionLen);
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
    statusLabel->setText(i18n::tr("已读取 %1 / %2 字节，发现 %3 处差异").arg(done).arg(total).arg(diffsFound));
    timeLabel->setText(i18n::tr("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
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
    statusLabel->setText(canceled ? i18n::tr("文本比较已取消。") : (i18n::tr("文本比较失败：") + error));
    stateLabel->setText(canceled ? i18n::tr("已取消") : i18n::tr("失败"));
    timeLabel->setText(i18n::tr("用时 %1 秒").arg(elapsedSec, 0, 'f', 1));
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
