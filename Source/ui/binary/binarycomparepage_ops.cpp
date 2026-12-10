#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binaryreportdialog.h"
#include "diffoverviewwidget.h"
#include "filereplacer.h"
#include "filesearcher.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "printbus.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QUuid>

#include <algorithm>
#include <limits>

namespace {
inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}
} // namespace

void BinaryComparePage::showDifference(int index)
{
    if (index < 0 || index >= differences_.size()) {
        return;
    }
    diffOverview_->setSelectedIndex(index);
    showBytes(differences_.at(index));
}

void BinaryComparePage::updateDifferenceOverview(quint64 totalBytes)
{
    diffOverview_->setDifferences(differences_, lastOptions_, totalBytes);
}

void BinaryComparePage::updateHexDiffs()
{
    QVector<QPair<quint64, quint64> > leftRanges;
    QVector<QPair<quint64, quint64> > rightRanges;
    leftRanges.reserve(differences_.size());
    rightRanges.reserve(differences_.size());
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA >= lastOptions_.startOffsetA && difference.lengthA > 0) {
            leftRanges.append(qMakePair(difference.offsetA - lastOptions_.startOffsetA,
                                        difference.lengthA));
        }
        if (difference.offsetB >= lastOptions_.startOffsetB && difference.lengthB > 0) {
            rightRanges.append(qMakePair(difference.offsetB - lastOptions_.startOffsetB,
                                         difference.lengthB));
        }
    }
    leftHexEdit_->setDifferenceRanges(leftRanges);
    rightHexEdit_->setDifferenceRanges(rightRanges);
    leftHexEdit_->setAlignmentRanges(differences_, lastOptions_.startOffsetA, lastOptions_.startOffsetB, false);
    rightHexEdit_->setAlignmentRanges(differences_, lastOptions_.startOffsetA, lastOptions_.startOffsetB, true);
    differencesOnlyAction_->setEnabled(!leftRanges.isEmpty() || !rightRanges.isEmpty());
    if (leftRanges.isEmpty() && rightRanges.isEmpty()) {
        differencesOnlyAction_->setChecked(false);
    }
}

quint64 BinaryComparePage::mapAtoB(quint64 logicalOffset) const
{
    quint64 anchorA = 0;
    quint64 anchorB = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA < lastOptions_.startOffsetA
            || difference.offsetB < lastOptions_.startOffsetB) {
            continue;
        }
        const quint64 startA = difference.offsetA - lastOptions_.startOffsetA;
        const quint64 startB = difference.offsetB - lastOptions_.startOffsetB;
        if (logicalOffset < startA) {
            return anchorB + (logicalOffset - anchorA);
        }
        if (difference.lengthA > 0 && logicalOffset - startA < difference.lengthA) {
            return startB;
        }
        anchorA = startA + difference.lengthA;
        anchorB = startB + difference.lengthB;
    }
    return anchorB + (logicalOffset - anchorA);
}

quint64 BinaryComparePage::mapBtoA(quint64 logicalOffset) const
{
    quint64 anchorA = 0;
    quint64 anchorB = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA < lastOptions_.startOffsetA
            || difference.offsetB < lastOptions_.startOffsetB) {
            continue;
        }
        const quint64 startA = difference.offsetA - lastOptions_.startOffsetA;
        const quint64 startB = difference.offsetB - lastOptions_.startOffsetB;
        if (logicalOffset < startB) {
            return anchorA + (logicalOffset - anchorB);
        }
        if (difference.lengthB > 0 && logicalOffset - startB < difference.lengthB) {
            return startA;
        }
        anchorA = startA + difference.lengthA;
        anchorB = startB + difference.lengthB;
    }
    return anchorA + (logicalOffset - anchorB);
}

void BinaryComparePage::showBytes(const bincompare::DifferenceRange& range)
{
    const quint64 logicalOffsetA = range.offsetA >= lastOptions_.startOffsetA
        ? range.offsetA - lastOptions_.startOffsetA
        : 0;
    const quint64 logicalOffsetB = range.offsetB >= lastOptions_.startOffsetB
        ? range.offsetB - lastOptions_.startOffsetB
        : 0;
    currentLogicalOffset_ = logicalOffsetA;
    hasCurrentLogicalOffset_ = true;

    bool ok = false;
    const quint64 lineBytes64 = lineBytesEdit_->text().trimmed().toULongLong(&ok);
    const int lineBytes = ok && lineBytes64 > 0 && lineBytes64 <= 256
        ? static_cast<int>(lineBytes64)
        : 16;

    leftHexEdit_->setLineBytes(lineBytes);
    rightHexEdit_->setLineBytes(lineBytes);
    leftHexEdit_->setCurrentRange(logicalOffsetA, range.lengthA);
    rightHexEdit_->setCurrentRange(logicalOffsetB, range.lengthB);
    leftHexEdit_->setSearchRange(0, 0);
    rightHexEdit_->setSearchRange(0, 0);
    synchronizingScroll_ = true;
    leftHexEdit_->scrollOffset(logicalOffsetA);
    if (leftHexEdit_->hasAlignmentGaps()) {
        rightHexEdit_->setFirstVisualLine(leftHexEdit_->firstVisualLine());
    } else {
        rightHexEdit_->scrollOffset(logicalOffsetB);
    }
    synchronizingScroll_ = false;
    diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                               leftHexEdit_->visibleByteCount());

    const quint64 lineLogical = (logicalOffsetA / static_cast<quint64>(lineBytes))
        * static_cast<quint64>(lineBytes);
    const quint64 lineNumber = lineLogical / static_cast<quint64>(lineBytes) + 1;
    statusLabel_->setText(text("当前差异：第 ")
                          + QString::number(lineNumber)
                          + text(" 行，A ")
                          + formatHexOffset(range.offsetA)
                          + text("，B ")
                          + formatHexOffset(range.offsetB)
                          + text("，A 长度 ")
                          + formatBytes(range.lengthA)
                          + text("，B 长度 ")
                          + formatBytes(range.lengthB));
}

void BinaryComparePage::showOffset(quint64 logicalOffset,
                                   bool highlightLeft,
                                   bool highlightRight,
                                   quint64 highlightOffset,
                                   quint64 highlightLength,
                                   quint64 currentLength)
{
    currentLogicalOffset_ = logicalOffset;
    hasCurrentLogicalOffset_ = true;
    bool ok = false;
    const quint64 lineBytes64 = lineBytesEdit_->text().trimmed().toULongLong(&ok);
    const int lineBytes = ok && lineBytes64 > 0 && lineBytes64 <= 256
        ? static_cast<int>(lineBytes64)
        : 16;

    const quint64 leftLogical = highlightRight ? mapBtoA(logicalOffset) : logicalOffset;
    const quint64 rightLogical = highlightRight ? logicalOffset : mapAtoB(logicalOffset);
    leftHexEdit_->setLineBytes(lineBytes);
    rightHexEdit_->setLineBytes(lineBytes);
    leftHexEdit_->setCurrentRange(leftLogical, currentLength);
    rightHexEdit_->setCurrentRange(rightLogical, currentLength);
    leftHexEdit_->setSearchRange(highlightLeft ? highlightOffset : 0,
                                 highlightLeft ? highlightLength : 0);
    rightHexEdit_->setSearchRange(highlightRight ? highlightOffset : 0,
                                  highlightRight ? highlightLength : 0);
    synchronizingScroll_ = true;
    leftHexEdit_->scrollOffset(leftLogical);
    if (leftHexEdit_->hasAlignmentGaps()) {
        rightHexEdit_->setFirstVisualLine(leftHexEdit_->firstVisualLine());
    } else {
        rightHexEdit_->scrollOffset(rightLogical);
    }
    synchronizingScroll_ = false;
    diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                               leftHexEdit_->visibleByteCount());
}

void BinaryComparePage::jumpToOffset()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再跳转查看偏移位置。"));
        return;
    }

    quint64 initialOffset = 0;
    const int selected = diffOverview_->selectedIndex();
    if (selected >= 0 && selected < differences_.size()
        && differences_.at(selected).offsetA >= lastOptions_.startOffsetA) {
        initialOffset = differences_.at(selected).offsetA - lastOptions_.startOffsetA;
    }

    bool accepted = false;
    QString raw = QInputDialog::getText(this,
                                        text("跳转到偏移"),
                                        text("相对于比对起点的偏移（十进制或 0x 十六进制）："),
                                        QLineEdit::Normal,
                                        formatHexOffset(initialOffset),
                                        &accepted).trimmed();
    if (!accepted) return;

    int base = 10;
    if (raw.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        raw.remove(0, 2);
        base = 16;
    }
    bool ok = false;
    const quint64 logicalOffset = raw.toULongLong(&ok, base);
    if (!ok) {
        QMessageBox::warning(this, text("偏移无效"), text("请输入非负的十进制数，或以 0x 开头的十六进制数。"));
        return;
    }

    const quint64 remainA = leftHexEdit_->availableLogicalBytes();
    const quint64 remainB = rightHexEdit_->availableLogicalBytes();
    if (logicalOffset >= remainA && logicalOffset >= remainB) {
        QMessageBox::warning(this, text("偏移超出范围"), text("该偏移已经超出左右文件的可查看范围。"));
        return;
    }

    showOffset(logicalOffset);
    statusLabel_->setText(text("已跳转到逻辑偏移 ") + formatHexOffset(logicalOffset));
}

void BinaryComparePage::openFindBar(bool showReplace)
{
    if (busy()) return;
    searchBar_->setTargetLeft(activeHexView() != rightHexEdit_);
    searchBar_->open(showReplace);
}

void BinaryComparePage::findNext()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, false);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, false);
}

void BinaryComparePage::findPrevious()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, true);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, true);
}

void BinaryComparePage::beginSearch(bool repeat, bool backwards)
{
    if (busy()) return;
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        searchBar_->setStatusMessage(text("请先完成一次比对后再搜索"), true);
        statusLabel_->setText(text("请先完成一次比对，再搜索指定范围。"));
        return;
    }
    if (hasUnsavedEdits()) {
        searchBar_->setStatusMessage(text("搜索读取磁盘文件，请先保存或撤销字节修改"), true);
        statusLabel_->setText(text("搜索读取磁盘文件。请先保存或撤销字节修改，再开始搜索。"));
        return;
    }

    if (!repeat) {
        const QString input = searchBar_->patternText();
        searchTargetLeft_ = searchBar_->targetLeft();
        QByteArray pattern;
        QByteArray mask;
        QString error;
        if (searchBar_->isHexFormat()) {
            if (!HexSearchBar::parseHexSearchPattern(input, &pattern, &mask, &error)) {
                searchBar_->setStatusMessage(error, true);
                return;
            }
        } else {
            pattern = input.toUtf8();
            if (pattern.isEmpty()) {
                searchBar_->setStatusMessage(text("搜索文本不能为空"), true);
                return;
            }
        }
        if (pattern.size() > 1024 * 1024) {
            searchBar_->setStatusMessage(text("单次搜索内容不能超过 1 MB"), true);
            return;
        }
        const QString targetPath = searchTargetLeft_ ? lastLeftPath_ : lastRightPath_;
        const quint64 baseOffset = searchTargetLeft_ ? lastOptions_.startOffsetA : lastOptions_.startOffsetB;
        const qint64 signedSize = QFileInfo(targetPath).size();
        if (signedSize < 0 || static_cast<quint64>(signedSize) < baseOffset) {
            searchBar_->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return;
        }
        const quint64 fileSize = static_cast<quint64>(signedSize);
        const quint64 available = fileSize - baseOffset;
        const quint64 endOffset = lastOptions_.compareLength == 0
            ? fileSize
            : baseOffset + qMin(lastOptions_.compareLength, available);

        const bool sameQuery = hasSearchResult_
            && searchPattern_ == pattern
            && searchMask_ == mask
            && searchPath_ == targetPath
            && searchBaseOffset_ == baseOffset
            && searchEndOffset_ == endOffset;
        if (sameQuery) {
            repeat = true;
        } else {
            searchPattern_ = pattern;
            searchMask_ = mask;
            searchDescription_ = input;
            searchPath_ = targetPath;
            searchBaseOffset_ = baseOffset;
            searchEndOffset_ = endOffset;
            hasSearchResult_ = false;
        }
    } else if (searchPattern_.isEmpty() || !hasSearchResult_) {
        return;
    }

    quint64 startOffset = searchBaseOffset_;
    quint64 endOffset = searchEndOffset_;
    if (repeat) {
        if (backwards) {
            if (lastSearchOffset_ <= searchBaseOffset_) {
                searchBar_->setStatusMessage(text("已到范围开头"));
                statusLabel_->setText(text("已到搜索范围开头，没有更早的匹配。"));
                setRunning(false);
                return;
            }
            const quint64 overlap = static_cast<quint64>(searchPattern_.size() - 1);
            const quint64 candidateEnd = lastSearchOffset_ > (std::numeric_limits<quint64>::max)() - overlap
                ? (std::numeric_limits<quint64>::max)()
                : lastSearchOffset_ + overlap;
            endOffset = qMin(searchEndOffset_, candidateEnd);
        } else {
            if (lastSearchOffset_ == (std::numeric_limits<quint64>::max)()
                || lastSearchOffset_ + 1 >= searchEndOffset_) {
                searchBar_->setStatusMessage(text("已到范围末尾"));
                statusLabel_->setText(text("已到搜索范围末尾，没有更晚的匹配。"));
                setRunning(false);
                return;
            }
            startOffset = lastSearchOffset_ + 1;
        }
    }

    progressBar_->setValue(0);
    searchBar_->setStatusMessage(text("搜索中..."));
    statusLabel_->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                          + (searchTargetLeft_ ? text("左侧 A：") : text("右侧 B："))
                          + searchDescription_);

    auto resultBox = std::make_shared<binsearch::SearchResult>();
    const QString path = searchPath_;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const bool targetLeft = searchTargetLeft_;
    searchTaskHost_->start(
        [path, pattern, mask, startOffset, endOffset, backwards, targetLeft, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            const binsearch::CancelCallback cancel = [&canceled]() {
                return canceled.load(std::memory_order_acquire);
            };
            const binsearch::ProgressCallback progress = [backwards, targetLeft, &report](
                                                             quint64 totalBytes,
                                                             quint64 bytesScanned) {
                const int pct = totalBytes == 0 ? 0
                    : static_cast<int>(qMin<quint64>(1000, bytesScanned * 1000 / totalBytes));
                report(pct, 1000,
                       (backwards ? text("正在反向搜索") : text("正在搜索"))
                           + (targetLeft ? text("左侧 A，已扫描 ") : text("右侧 B，已扫描 "))
                           + formatBytes(bytesScanned) + text(" / ") + formatBytes(totalBytes));
            };
            *resultBox = backwards
                ? binsearch::searchFileBackwardMasked(path, pattern, mask,
                                                      startOffset, endOffset,
                                                      8ll * 1024ll * 1024ll,
                                                      cancel, progress)
                : binsearch::searchFileMasked(path, pattern, mask,
                                              startOffset, endOffset,
                                              8ll * 1024ll * 1024ll,
                                              cancel, progress);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, repeat, backwards, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                searchBar_->setStatusMessage(text("已取消"));
                statusLabel_->setText(text("搜索已取消，已扫描 ") + formatBytes(resultBox->bytesScanned));
            } else if (!out.ok || !resultBox->ok) {
                hasSearchResult_ = false;
                searchBar_->setStatusMessage(text("搜索失败"), true);
                statusLabel_->setText(text("搜索失败：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->found || !repeat) {
                    hasSearchResult_ = resultBox->found;
                }
                if (resultBox->found) {
                    lastSearchOffset_ = resultBox->offset;
                    const quint64 logicalOffset = resultBox->offset - searchBaseOffset_;
                    showOffset(logicalOffset,
                               searchTargetLeft_, !searchTargetLeft_,
                               resultBox->offset, static_cast<quint64>(searchPattern_.size()));
                    const QString hitMsg = (searchTargetLeft_ ? text("A ") : text("B "))
                        + formatHexOffset(resultBox->offset);
                    searchBar_->setStatusMessage(text("命中 ") + hitMsg);
                    statusLabel_->setText(text("搜索命中：") + hitMsg
                                          + text("，逻辑偏移 ") + formatHexOffset(logicalOffset));
                } else {
                    const QString missMsg = repeat
                        ? (backwards ? text("已到搜索范围开头，没有更早的匹配。") : text("已到搜索范围末尾，没有更晚的匹配。"))
                        : text("搜索完成：指定范围内没有找到匹配内容。");
                    searchBar_->setStatusMessage(repeat ? text("无更多匹配") : text("未找到"), !repeat);
                    statusLabel_->setText(missMsg);
                }
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void BinaryComparePage::replaceSearchResult()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) return;
    HexViewWidget* view = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
    if (view->hasEdits()) {
        searchBar_->setStatusMessage(text("请先保存或撤销当前一侧修改"), true);
        return;
    }
    QByteArray replacement;
    QString error;
    if (!HexSearchBar::parseHexPattern(searchBar_->replacementText(), &replacement, &error)) {
        searchBar_->setStatusMessage(error, true);
        return;
    }
    if (replacement.size() != searchPattern_.size()) {
        searchBar_->setStatusMessage(text("替换当前仅支持等长字节"), true);
        return;
    }
    const quint64 logicalOffset = lastSearchOffset_ - searchBaseOffset_;
    if (!view->replaceBytes(logicalOffset, replacement)) {
        searchBar_->setStatusMessage(text("匹配范围已失效，请重新搜索"), true);
        hasSearchResult_ = false;
        setRunning(false);
        return;
    }
    view->setSearchRange(0, 0);
    hasSearchResult_ = false;
    searchBar_->setStatusMessage(text("已替换当前匹配"));
    setRunning(false);
}

void BinaryComparePage::replaceAllSearch()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) {
        openFindBar(true);
        return;
    }
    if (hasUnsavedEdits()) {
        searchBar_->setStatusMessage(text("请先保存或撤销两侧字节修改"), true);
        return;
    }
    const QString input = searchBar_->replacementText();
    QByteArray replacement;
    QString error;
    if (!input.trimmed().isEmpty()
            && !HexSearchBar::parseHexPattern(input, &replacement, &error)) {
        searchBar_->setStatusMessage(error, true);
        return;
    }
    const QString sideName = searchTargetLeft_ ? text("左侧 A") : text("右侧 B");
    if (QMessageBox::question(this,
                              text("确认全部替换"),
                              text("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。"
                                   "此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？")
                                  .arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    progressBar_->setValue(0);
    statusLabel_->setText(text("正在全部替换 ") + sideName + text("..."));
    hasSearchResult_ = false;
    recompareAfterReplace_ = false;
    auto resultBox = std::make_shared<binreplace::ReplaceResult>();
    const QString path = searchPath_;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const quint64 baseOffset = searchBaseOffset_;
    const quint64 endOffset = searchEndOffset_;
    replaceTaskHost_->start(
        [path, pattern, mask, replacement, baseOffset, endOffset, sideName, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = binreplace::replaceMasked(
                path, pattern, mask, replacement, baseOffset, endOffset,
                8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [sideName, &report](quint64 totalBytes, quint64 bytesProcessed, quint64 replacements) {
                    const int pct = totalBytes == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, bytesProcessed * 1000 / totalBytes));
                    report(pct, 1000,
                           text("正在全部替换 ") + sideName + text("：")
                               + formatBytes(bytesProcessed) + text(" / ")
                               + formatBytes(totalBytes) + text("，已替换 ")
                               + QString::number(replacements) + text(" 处"));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, sideName, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(text("全部替换已取消，原文件未修改；已处理 ")
                                      + formatBytes(resultBox->bytesProcessed));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(text("全部替换失败，原文件未修改：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->replacements == 0) {
                    statusLabel_->setText(sideName + text("没有找到可替换的匹配，原文件未修改。"));
                } else {
                    statusLabel_->setText(sideName + text("已替换 ")
                                          + QString::number(resultBox->replacements)
                                          + text(" 处，正在重新比对。"));
                    recompareAfterReplace_ = true;
                }
            }
            setRunning(false);
            if (recompareAfterReplace_) {
                recompareAfterReplace_ = false;
                startCompare();
            }
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void BinaryComparePage::toggleBookmark()
{
    if (!hasCurrentLogicalOffset_) return;
    auto position = std::lower_bound(bookmarks_.begin(), bookmarks_.end(), currentLogicalOffset_);
    if (position != bookmarks_.end() && *position == currentLogicalOffset_) {
        bookmarks_.erase(position);
        statusLabel_->setText(text("已删除书签：逻辑偏移 ") + formatHexOffset(currentLogicalOffset_));
    } else {
        bookmarks_.insert(position, currentLogicalOffset_);
        statusLabel_->setText(text("已添加书签：逻辑偏移 ") + formatHexOffset(currentLogicalOffset_));
    }
    diffOverview_->setBookmarks(bookmarks_);
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

void BinaryComparePage::previousBookmark()
{
    if (bookmarks_.isEmpty()) return;
    auto position = std::lower_bound(bookmarks_.constBegin(), bookmarks_.constEnd(), currentLogicalOffset_);
    if (position == bookmarks_.constBegin()) position = bookmarks_.constEnd();
    --position;
    showOffset(*position);
    statusLabel_->setText(text("书签：逻辑偏移 ") + formatHexOffset(*position));
}

void BinaryComparePage::nextBookmark()
{
    if (bookmarks_.isEmpty()) return;
    auto position = std::upper_bound(bookmarks_.constBegin(), bookmarks_.constEnd(), currentLogicalOffset_);
    if (position == bookmarks_.constEnd()) position = bookmarks_.constBegin();
    showOffset(*position);
    statusLabel_->setText(text("书签：逻辑偏移 ") + formatHexOffset(*position));
}

void BinaryComparePage::clearBookmarks()
{
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    statusLabel_->setText(text("已清空全部书签。"));
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

HexViewWidget* BinaryComparePage::activeHexView() const
{
    if (rightHexEdit_->hasFocus() || rightHexEdit_->viewport()->hasFocus()) {
        return rightHexEdit_;
    }
    if (leftHexEdit_->hasFocus() || leftHexEdit_->viewport()->hasFocus()
            || leftHexEdit_->hasLoadedFile()) {
        return leftHexEdit_;
    }
    return nullptr;
}

void BinaryComparePage::copyLeftToRight()
{
    copyRangeBetweenSides(true);
}

void BinaryComparePage::copyRightToLeft()
{
    copyRangeBetweenSides(false);
}

void BinaryComparePage::copyRangeBetweenSides(bool leftToRight)
{
    if (busy()) return;
    HexViewWidget* src = leftToRight ? leftHexEdit_ : rightHexEdit_;
    HexViewWidget* dst = leftToRight ? rightHexEdit_ : leftHexEdit_;
    if (!src->hasLoadedFile() || !dst->hasLoadedFile()) {
        statusLabel_->setText(text("请先载入左右两个文件后再执行复制合并。"));
        return;
    }

    const int selectedDiff = diffOverview_->selectedIndex();
    const bool useSelection = src->hasSelection()
        && (src->selectionLength() > 1 || selectedDiff < 0 || selectedDiff >= differences_.size());

    quint64 srcOffset = 0;
    quint64 srcLength = 0;
    quint64 dstOffset = 0;
    quint64 dstRemoveLength = 0;
    QString scopeLabel;

    if (useSelection) {
        srcOffset = src->selectionStart();
        srcLength = src->selectionLength();
        dstOffset = leftToRight ? mapAtoB(srcOffset) : mapBtoA(srcOffset);
        const quint64 dstAvail = dst->availableLogicalBytes();
        if (dstOffset > dstAvail) {
            dstOffset = dstAvail;
        }
        dstRemoveLength = (std::min)(srcLength, dstAvail - dstOffset);
        scopeLabel = text("选区 (%1 字节)").arg(srcLength);
    } else if (selectedDiff >= 0 && selectedDiff < differences_.size()) {
        const bincompare::DifferenceRange& d = differences_.at(selectedDiff);
        if (d.offsetA < lastOptions_.startOffsetA || d.offsetB < lastOptions_.startOffsetB) {
            return;
        }
        srcOffset = leftToRight ? (d.offsetA - lastOptions_.startOffsetA) : (d.offsetB - lastOptions_.startOffsetB);
        srcLength = leftToRight ? d.lengthA : d.lengthB;
        dstOffset = leftToRight ? (d.offsetB - lastOptions_.startOffsetB) : (d.offsetA - lastOptions_.startOffsetA);
        dstRemoveLength = leftToRight ? d.lengthB : d.lengthA;
        scopeLabel = text("差异块 #%1").arg(selectedDiff + 1);
    } else {
        statusLabel_->setText(text("请先选中要复制的字节选区，或定位到一处差异块。"));
        return;
    }

    constexpr quint64 kMaxInlineCopy = 16ull * 1024ull * 1024ull;
    if (srcLength > kMaxInlineCopy || dstRemoveLength > kMaxInlineCopy) {
        QMessageBox::warning(this, text("块体积过大"),
                             text("单次内存复制合并上限为 16 MB，请缩小选区后重试。"));
        return;
    }

    const QByteArray payload = srcLength > 0
        ? src->readBytesAt(srcOffset, static_cast<int>(srcLength))
        : QByteArray();
    if (static_cast<quint64>(payload.size()) != srcLength) {
        statusLabel_->setText(text("无法读取源侧字节内容。"));
        return;
    }
    if (differencesOnlyAction_->isChecked()) {
        differencesOnlyAction_->setChecked(false);
    }
    if (!dst->replaceRange(dstOffset, dstRemoveLength, payload)) {
        statusLabel_->setText(text("无法写入目标侧内存修改。"));
        return;
    }
    statusLabel_->setText(
        (leftToRight ? text("已将左侧%1复制到右侧（按 Ctrl+Z 可撤销，Ctrl+S 保存）")
                     : text("已将右侧%1复制到左侧（按 Ctrl+Z 可撤销，Ctrl+S 保存）"))
            .arg(scopeLabel));
}

void BinaryComparePage::saveLeftEdits()
{
    saveHexEdits(leftHexEdit_, text("左侧"));
}

void BinaryComparePage::saveRightEdits()
{
    saveHexEdits(rightHexEdit_, text("右侧"));
}

void BinaryComparePage::saveHexEdits(HexViewWidget* view, const QString& sideName)
{
    if (!view || !view->hasEdits() || busy()) return;
    if (QMessageBox::question(this,
                              text("保存字节修改"),
                              text("将安全覆盖保存%1文件。原文件仅在完整写入成功后替换，是否继续？").arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!view->saveEdits(&error)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return;
    }
    statusLabel_->setText(text("%1字节修改已保存。 ").arg(sideName));
    if (!hasUnsavedEdits()) {
        startCompare();
    } else {
        statusLabel_->setText(text("%1字节修改已保存；另一侧仍有未保存修改。 ").arg(sideName));
    }
}

void BinaryComparePage::insertSelectedByte()
{
    HexViewWidget* view = activeHexView();
    if (!view || !view->hasSelection() || busy()) return;
    if (differencesOnlyAction_->isChecked()) differencesOnlyAction_->setChecked(false);
    if (view->insertBytes(view->selectedLogicalOffset(), QByteArray(1, char(0)))) {
        setRunning(false);
    }
}

void BinaryComparePage::deleteSelectedByte()
{
    HexViewWidget* view = activeHexView();
    if (!view || !view->hasSelection() || busy()) return;
    if (differencesOnlyAction_->isChecked()) differencesOnlyAction_->setChecked(false);
    if (view->removeBytes(view->selectedLogicalOffset(), 1)) {
        setRunning(false);
    }
}

void BinaryComparePage::undoActiveEdit()
{
    HexViewWidget* view = activeHexView();
    if (view && view->undoEdit()) {
        setRunning(false);
    }
}

void BinaryComparePage::redoActiveEdit()
{
    HexViewWidget* view = activeHexView();
    if (view && view->redoEdit()) {
        setRunning(false);
    }
}

binaryreport::Data BinaryComparePage::currentReportData() const
{
    binaryreport::Data data;
    data.reportId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    data.generatedAt = QDateTime::currentDateTime();
    data.leftPath = lastLeftPath_;
    data.rightPath = lastRightPath_;
    data.modifiedA = lastModifiedA_;
    data.modifiedB = lastModifiedB_;
    data.error = lastReportError_;
    data.status = lastReportStatus_;
    data.sizeA = lastSizeA_;
    data.sizeB = lastSizeB_;
    data.totalBytes = lastTotalBytes_;
    data.bytesCompared = lastBytesCompared_;
    data.elapsedMs = lastElapsedMs_;
    data.sizeDifferent = lastSizeDifferent_;
    data.maxDifferencesReached = lastMaxDifferencesReached_;
    data.options = lastOptions_;
    data.differences = differences_;
    return data;
}

void BinaryComparePage::showReport()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再查看差异报告。"));
        return;
    }
    auto* dialog = new BinaryReportDialog(currentReportData(), this);
    connect(dialog, &BinaryReportDialog::differenceActivated, this,
            [this, dialog](int index) {
                showDifference(index);
                dialog->close();
            });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void BinaryComparePage::exportReport()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再导出差异报告。"));
        return;
    }

    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        this, text("导出差异报告"),
        QStringLiteral("Compare_Difference_Report.html"),
        text("HTML 报告 (*.html);;JSON 报告 (*.json);;CSV 报告 (*.csv)"),
        &selectedFilter);
    if (path.isEmpty()) return;

    QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("html") && suffix != QLatin1String("json") && suffix != QLatin1String("csv")) {
        suffix = selectedFilter.startsWith(QStringLiteral("JSON")) ? QStringLiteral("json")
            : (selectedFilter.startsWith(QStringLiteral("CSV")) ? QStringLiteral("csv") : QStringLiteral("html"));
        path += QLatin1Char('.') + suffix;
    }

    const binaryreport::Data data = currentReportData();
    QString error;
    bool saved = false;
    if (suffix == QLatin1String("json")) {
        saved = binaryreport::saveJson(path, data, &error);
    } else if (suffix == QLatin1String("csv")) {
        saved = binaryreport::saveCsv(path, data, &error);
    } else {
        saved = binaryreport::saveHtml(path, data, &error);
    }
    if (!saved) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("差异报告已导出：") + path);
}

bool BinaryComparePage::canPrint() const
{
    return viewReportAction_ && viewReportAction_->isEnabled();
}

void BinaryComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"),
                                 text("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(currentReportData());
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    printbus::preview(this, job);
}

void BinaryComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"),
                                 text("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(currentReportData());
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("二进制差异 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}

bool BinaryComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前二进制会话暂无可导出的比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(currentReportData());
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

bool BinaryComparePage::buildCompareOptions(bincompare::CompareOptions* options, QString* error) const
{
    quint64 value = 0;
    if (!parseU64(leftStartEdit_, text("A 起始位置"), &value, error)) return false;
    options->startOffsetA = value;

    if (!parseU64(rightStartEdit_, text("B 起始位置"), &value, error)) return false;
    options->startOffsetB = value;

    if (!parseU64(compareLengthEdit_, text("比对长度"), &value, error)) return false;
    options->compareLength = value;

    if (!parseU64(lineBytesEdit_, text("每行字节数"), &value, error)) return false;
    if (value == 0 || value > 256) {
        if (error) *error = text("每行字节数必须在 1 到 256 之间。");
        return false;
    }

    if (!parseU64(blockSizeEdit_, text("读取块大小 MB"), &value, error)) return false;
    if (value == 0 || value > 1024) {
        if (error) *error = text("读取块大小必须在 1 到 1024 MB 之间。");
        return false;
    }
    options->bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    options->progressIntervalBytes = static_cast<std::uint64_t>(options->bufferSize);

    if (showAllDiffCheck_->isChecked()) {
        options->maxDifferences = 0;
        options->stopAfterMaxDifferences = false;
    } else {
        if (!parseU64(maxDiffEdit_, text("最大差异段"), &value, error)) return false;
        if (value == 0) {
            if (error) *error = text("最大差异段必须大于 0，或勾选“显示全部差异段”。");
            return false;
        }
        if (value > static_cast<quint64>((std::numeric_limits<std::size_t>::max)())) {
            if (error) *error = text("最大差异段过大。");
            return false;
        }
        options->maxDifferences = static_cast<std::size_t>(value);
        options->stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();
    }
    options->sampleBytes = 64;
    return true;
}

bool BinaryComparePage::parseU64(const QLineEdit* edit,
                                 const QString& name,
                                 quint64* value,
                                 QString* error) const
{
    bool ok = false;
    const QString raw = edit->text().trimmed();
    *value = raw.toULongLong(&ok, 10);
    if (!ok) {
        if (error) *error = name + text("必须是非负整数。");
        return false;
    }
    return true;
}

void BinaryComparePage::updateLabels(quint64 totalBytes,
                                     quint64 bytesCompared,
                                     quint64 differencesFound)
{
    if (totalBytes > 0) {
        const quint64 value = qMin<quint64>(lastReportStatus_ == binaryreport::Running ? 999 : 1000, bytesCompared * 1000 / totalBytes);
        progressBar_->setValue(static_cast<int>(value));
        comparedLabel_->setText(formatBytes(bytesCompared) + text(" / ") + formatBytes(totalBytes));
    } else {
        progressBar_->setValue(0);
        comparedLabel_->setText(formatBytes(bytesCompared));
    }

    if (lastReportStatus_ == binaryreport::CompletedEqual
        || lastReportStatus_ == binaryreport::CompletedDifferent) {
        progressBar_->setValue(progressBar_->maximum());
    }
    const double elapsedMs = timer_.isValid() ? timer_.elapsed() : 0.0;
    const double seconds = qMax(0.001, elapsedMs / 1000.0);
    const double mbPerSecond = (bytesCompared / 1024.0 / 1024.0) / seconds;
    speedLabel_->setText(QString::number(mbPerSecond, 'f', 2) + text(" MB/s"));
    diffCountLabel_->setText(QString::number(differencesFound));
    elapsedLabel_->setText(QString::number(seconds, 'f', 1) + text(" s"));
    QString lengthDifferenceText;
    if (lastOptions_.compareLength == 0 && lastReportStatus_ == binaryreport::Running) {
        const quint64 remainA = lastOptions_.startOffsetA <= lastSizeA_
            ? lastSizeA_ - lastOptions_.startOffsetA : 0;
        const quint64 remainB = lastOptions_.startOffsetB <= lastSizeB_
            ? lastSizeB_ - lastOptions_.startOffsetB : 0;
        const quint64 shorter = qMin(remainA, remainB);
        const quint64 longer = qMax(remainA, remainB);
        if (longer > shorter) {
            lengthDifferenceText = text("，长度差异 ") + formatBytes(longer - shorter)
                + text(" 将在完成时标记");
        }
    }
    const int percent = progressBar_->maximum() > 0
        ? progressBar_->value() * 100 / progressBar_->maximum()
        : 0;
    QString progressFormat;
    switch (lastReportStatus_) {
    case binaryreport::Running: progressFormat = text("比较中 %p%"); break;
    case binaryreport::CompletedEqual:
    case binaryreport::CompletedDifferent: progressFormat = text("已完成 %p%"); break;
    case binaryreport::StoppedAtLimit: progressFormat = text("已提前停止 %p%"); break;
    case binaryreport::Canceled: progressFormat = text("已取消 %p%"); break;
    case binaryreport::Failed: progressFormat = text("比较失败 %p%"); break;
    }
    const QString progressToolTip = totalBytes > 0
        ? text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5%6")
              .arg(percent)
              .arg(comparedLabel_->text(), speedLabel_->text(),
                   diffCountLabel_->text(), elapsedLabel_->text(), lengthDifferenceText)
        : text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5")
              .arg(percent)
              .arg(formatBytes(bytesCompared), speedLabel_->text(),
                   diffCountLabel_->text(), elapsedLabel_->text());
    progressBar_->setFormat(progressFormat);
    progressBar_->setToolTip(progressToolTip);
}

QString BinaryComparePage::formatHexOffset(quint64 value) const
{
    return QString::number(value, 16).rightJustified(8, QLatin1Char('0')).toUpper();
}

QString BinaryComparePage::formatBytes(quint64 bytes)
{
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    return QString::number(value, 'f', unit == 0 ? 0 : 2)
        + QLatin1Char(' ')
        + QLatin1String(units[unit]);
}
