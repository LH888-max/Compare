#include "binarypatchcontroller.h"
#include "apptheme.h"
#include "binarypatch.h"
#include "binaryreportdialog.h"
#include "binarysession.h"
#include "diffoverviewwidget.h"
#include "formatutils.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "printbus.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTemporaryDir>
#include <QWidget>

#include <algorithm>
#include <limits>

namespace {
inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}
} // namespace

bool BinaryPatchAndExportController::prepareSearchLaunch(HexSearchBar* searchBar,
                                                         HexViewWidget* leftHex,
                                                         HexViewWidget* rightHex,
                                                         BinaryCompareRunner* runner,
                                                         bool repeat,
                                                         bool backwards,
                                                         BinaryCompareRunner::SearchLaunchParams* paramsOut,
                                                         QString* statusOut,
                                                         bool* reachedBoundaryOut)
{
    if (reachedBoundaryOut) *reachedBoundaryOut = false;
    bool targetLeft = repeat ? runner->searchTargetLeft() : searchBar->targetLeft();
    HexViewWidget* targetView = targetLeft ? leftHex : rightHex;
    if (!repeat) {
        const QString input = searchBar->patternText();
        QByteArray pattern, mask;
        QString error;
        if (searchBar->isHexFormat()) {
            if (!HexSearchBar::parseHexSearchPattern(input, &pattern, &mask, &error)) {
                searchBar->setStatusMessage(error, true);
                return false;
            }
        } else {
            pattern = input.toUtf8();
            if (pattern.isEmpty()) { searchBar->setStatusMessage(text("搜索文本不能为空"), true); return false; }
        }
        if (pattern.size() > 1024 * 1024) {
            searchBar->setStatusMessage(text("单次搜索内容不能超过 1 MB"), true);
            return false;
        }
        const QString targetPath = targetLeft ? runner->lastLeftPath() : runner->lastRightPath();
        const quint64 baseOff = targetLeft ? runner->lastOptions().startOffsetA : runner->lastOptions().startOffsetB;
        const qint64 diskSize = QFileInfo(targetPath).size();
        const quint64 fileSize = (targetView && targetView->hasEdits())
            ? targetView->logicalFileSize() : (diskSize >= 0 ? static_cast<quint64>(diskSize) : 0);
        if (((!targetView || !targetView->hasEdits()) && diskSize < 0) || fileSize < baseOff) {
            searchBar->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return false;
        }
        const quint64 avail = fileSize - baseOff;
        const quint64 endOff = runner->lastOptions().compareLength == 0
            ? fileSize : baseOff + qMin(runner->lastOptions().compareLength, avail);
        const bool same = runner->hasSearchResult() && runner->searchPattern() == pattern
            && runner->searchMask() == mask && runner->searchPath() == targetPath
            && runner->searchBaseOffset() == baseOff && runner->searchEndOffset() == endOff;
        if (same) repeat = true;
        else runner->setSearchQuery(pattern, mask, input, targetPath, baseOff, endOff, targetLeft);
    } else if (runner->searchPattern().isEmpty() || !runner->hasSearchResult()) {
        return false;
    }

    std::shared_ptr<QTemporaryDir> snapDir;
    QString effectivePath = runner->searchPath();
    quint64 endOffset = runner->searchEndOffset();
    const quint64 baseOffset = runner->searchBaseOffset();
    if (targetView && targetView->hasEdits()) {
        const bool reuse = runner->searchSnapDir() && runner->searchSnapDir()->isValid()
            && runner->searchSnapLeft() == runner->searchTargetLeft()
            && !runner->searchSnapPath().isEmpty() && QFileInfo::exists(runner->searchSnapPath());
        if (!reuse) {
            auto fresh = std::make_shared<QTemporaryDir>();
            if (!fresh->isValid()) { searchBar->setStatusMessage(text("无法创建临时目录以搜索未保存修改"), true); return false; }
            const QString snapPath = fresh->filePath(QStringLiteral("search_edited.bin"));
            QString err;
            if (!targetView->writeSnapshot(snapPath, &err)) {
                searchBar->setStatusMessage(err.isEmpty() ? text("准备未保存搜索内容失败") : err, true);
                return false;
            }
            runner->setSearchSnapshot(fresh, snapPath, runner->searchTargetLeft());
        }
        snapDir = runner->searchSnapDir();
        effectivePath = runner->searchSnapPath();
        const quint64 snapSize = static_cast<quint64>(QFileInfo(effectivePath).size());
        const quint64 avail = snapSize >= baseOffset ? (snapSize - baseOffset) : 0;
        endOffset = runner->lastOptions().compareLength == 0
            ? snapSize : baseOffset + qMin(runner->lastOptions().compareLength, avail);
    }
    quint64 startOffset = baseOffset;
    if (repeat) {
        const quint64 lastOff = runner->lastSearchOffset();
        if (backwards) {
            if (lastOff <= baseOffset) {
                searchBar->setStatusMessage(text("已到范围开头"));
                if (statusOut) *statusOut = text("已到搜索范围开头，没有更早的匹配。");
                if (reachedBoundaryOut) *reachedBoundaryOut = true;
                return false;
            }
            const quint64 overlap = static_cast<quint64>(runner->searchPattern().size() - 1);
            const quint64 cand = lastOff > (std::numeric_limits<quint64>::max)() - overlap
                ? (std::numeric_limits<quint64>::max)() : lastOff + overlap;
            endOffset = qMin(endOffset, cand);
        } else {
            if (lastOff == (std::numeric_limits<quint64>::max)() || lastOff + 1 >= endOffset) {
                searchBar->setStatusMessage(text("已到范围末尾"));
                if (statusOut) *statusOut = text("已到搜索范围末尾，没有更晚的匹配。");
                if (reachedBoundaryOut) *reachedBoundaryOut = true;
                return false;
            }
            startOffset = lastOff + 1;
        }
    }
    paramsOut->effectivePath = effectivePath;
    paramsOut->logicalPath = runner->searchPath();
    paramsOut->pattern = runner->searchPattern();
    paramsOut->mask = runner->searchMask();
    paramsOut->description = runner->searchDescription();
    paramsOut->baseOffset = baseOffset;
    paramsOut->endOffset = endOffset;
    paramsOut->startOffset = startOffset;
    paramsOut->targetLeft = runner->searchTargetLeft();
    paramsOut->repeat = repeat;
    paramsOut->backwards = backwards;
    paramsOut->tempSnapDir = snapDir;
    return true;
}

bool BinaryPatchAndExportController::replaceCurrentMatch(HexSearchBar* searchBar,
                                                         HexViewWidget* leftHex,
                                                         HexViewWidget* rightHex,
                                                         BinaryCompareRunner* runner)
{
    HexViewWidget* view = runner->searchTargetLeft() ? leftHex : rightHex;
    QByteArray replacement;
    QString error;
    const QString raw = searchBar->replacementText();
    if (searchBar->isHexFormat()) {
        if (!HexSearchBar::parseHexPattern(raw, &replacement, &error)) { searchBar->setStatusMessage(error, true); return false; }
        if (replacement.size() != runner->searchPattern().size()) {
            searchBar->setStatusMessage(text("十六进制替换当前仅支持等长字节"), true);
            return false;
        }
    } else {
        replacement = raw.toUtf8();
        if (replacement.isEmpty()) {
            searchBar->setStatusMessage(text("替换文本不能为空（如需删除请使用全部替换）"), true);
            return false;
        }
    }
    const quint64 logicalOffset = runner->lastSearchOffset() - runner->searchBaseOffset();
    const bool ok = (replacement.size() == runner->searchPattern().size())
        ? view->replaceBytes(logicalOffset, replacement)
        : view->replaceRange(logicalOffset, static_cast<quint64>(runner->searchPattern().size()), replacement);
    if (!ok) {
        searchBar->setStatusMessage(text("匹配范围已失效，请重新搜索"), true);
        runner->setHasSearchResult(false);
        return true;
    }
    view->setSearchRange(0, 0);
    runner->setHasSearchResult(false);
    searchBar->setStatusMessage(text("已替换当前匹配"));
    return true;
}

bool BinaryPatchAndExportController::parseReplaceAllBytes(HexSearchBar* searchBar, QByteArray* replacementOut)
{
    const QString input = searchBar->replacementText();
    QString error;
    if (searchBar->isHexFormat()) {
        if (!input.trimmed().isEmpty() && !HexSearchBar::parseHexPattern(input, replacementOut, &error)) {
            searchBar->setStatusMessage(error, true);
            return false;
        }
    } else {
        *replacementOut = input.toUtf8();
    }
    return true;
}

bool BinaryPatchAndExportController::copyRangeBetweenSides(QWidget* parent,
                                                           HexViewWidget* leftHex,
                                                           HexViewWidget* rightHex,
                                                           const BinaryCompareRunner* runner,
                                                           int selectedDiff,
                                                           bool diffsOnlyChecked,
                                                           const std::function<void()>& clearDiffsOnly,
                                                           bool leftToRight,
                                                           QString* statusOut)
{
    HexViewWidget* src = leftToRight ? leftHex : rightHex;
    HexViewWidget* dst = leftToRight ? rightHex : leftHex;
    if (!src->hasLoadedFile() || !dst->hasLoadedFile()) {
        if (statusOut) *statusOut = text("请先载入左右两个文件后再执行复制合并。");
        return false;
    }
    const auto& diffs = runner->differences();
    const auto& opts = runner->lastOptions();
    const bool useSel = src->hasSelection() && (src->selectionLength() > 1 || selectedDiff < 0 || selectedDiff >= diffs.size());
    quint64 srcOff = 0, srcLen = 0, dstOff = 0, dstRem = 0;
    QString scope;
    if (useSel) {
        srcOff = src->selectionStart();
        srcLen = src->selectionLength();
        dstOff = leftToRight ? runner->mapAtoB(srcOff) : runner->mapBtoA(srcOff);
        const quint64 dstAvail = dst->availableLogicalBytes();
        if (dstOff > dstAvail) dstOff = dstAvail;
        dstRem = (std::min)(srcLen, dstAvail - dstOff);
        scope = text("选区 (%1 字节)").arg(srcLen);
    } else if (selectedDiff >= 0 && selectedDiff < diffs.size()) {
        const auto& d = diffs.at(selectedDiff);
        if (d.offsetA < opts.startOffsetA || d.offsetB < opts.startOffsetB) return false;
        srcOff = leftToRight ? (d.offsetA - opts.startOffsetA) : (d.offsetB - opts.startOffsetB);
        srcLen = leftToRight ? d.lengthA : d.lengthB;
        dstOff = leftToRight ? (d.offsetB - opts.startOffsetB) : (d.offsetA - opts.startOffsetA);
        dstRem = leftToRight ? d.lengthB : d.lengthA;
        scope = text("差异块 #%1").arg(selectedDiff + 1);
    } else {
        if (statusOut) *statusOut = text("请先选中要复制的字节选区，或定位到一处差异块。");
        return false;
    }
    constexpr quint64 kMaxInlineCopy = 16ull * 1024ull * 1024ull;
    if (srcLen > kMaxInlineCopy || dstRem > kMaxInlineCopy) {
        QMessageBox::warning(parent, text("块体积过大"), text("单次内存复制合并上限为 16 MB，请缩小选区后重试。"));
        return false;
    }
    const QByteArray payload = srcLen > 0 ? src->readBytesAt(srcOff, static_cast<int>(srcLen)) : QByteArray();
    if (static_cast<quint64>(payload.size()) != srcLen) {
        if (statusOut) *statusOut = text("无法读取源侧字节内容。");
        return false;
    }
    if (diffsOnlyChecked && clearDiffsOnly) clearDiffsOnly();
    if (!dst->replaceRange(dstOff, dstRem, payload)) {
        if (statusOut) *statusOut = text("无法写入目标侧内存修改。");
        return false;
    }
    if (statusOut) {
        *statusOut = (leftToRight ? text("已将左侧%1复制到右侧（按 Ctrl+Z 可撤销，Ctrl+S 保存）")
                                  : text("已将右侧%1复制到左侧（按 Ctrl+Z 可撤销，Ctrl+S 保存）")).arg(scope);
    }
    return true;
}

bool BinaryPatchAndExportController::promptJumpToOffset(QWidget* parent,
                                                        const BinaryCompareRunner* runner,
                                                        HexViewWidget* leftHex,
                                                        HexViewWidget* rightHex,
                                                        int selectedDiff,
                                                        quint64* offsetOut)
{
    if (runner->lastLeftPath().isEmpty() || runner->lastRightPath().isEmpty()) {
        QMessageBox::information(parent, text("尚无比对结果"), text("请先完成一次比对，再跳转查看偏移位置。"));
        return false;
    }
    quint64 initial = 0;
    const auto& diffs = runner->differences();
    if (selectedDiff >= 0 && selectedDiff < diffs.size()
        && diffs.at(selectedDiff).offsetA >= runner->lastOptions().startOffsetA) {
        initial = diffs.at(selectedDiff).offsetA - runner->lastOptions().startOffsetA;
    }
    bool accepted = false;
    QString raw = QInputDialog::getText(
        parent, text("跳转到偏移"), text("相对于比对起点的偏移（十进制或 0x 十六进制）："),
        QLineEdit::Normal, BinaryCompareRunner::formatHexOffset(initial), &accepted).trimmed();
    if (!accepted) return false;
    int base = 10;
    if (raw.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) { raw.remove(0, 2); base = 16; }
    bool ok = false;
    const quint64 logicalOffset = raw.toULongLong(&ok, base);
    if (!ok) {
        QMessageBox::warning(parent, text("偏移无效"), text("请输入非负的十进制数，或以 0x 开头的十六进制数。"));
        return false;
    }
    if (logicalOffset >= leftHex->availableLogicalBytes() && logicalOffset >= rightHex->availableLogicalBytes()) {
        QMessageBox::warning(parent, text("偏移超出范围"), text("该偏移已经超出左右文件的可查看范围。"));
        return false;
    }
    if (offsetOut) *offsetOut = logicalOffset;
    return true;
}

std::optional<bool> BinaryPatchAndExportController::resolveTargetDropSide(
    QWidget* page, QWidget* target, const QPointF& position, std::optional<bool> forcedSide,
    const std::function<std::optional<bool>(const QPoint&)>& sideFromGlobal)
{
    std::optional<bool> side = forcedSide;
    if (!side) {
        if (target && position.x() >= 0 && position.y() >= 0 && sideFromGlobal) {
            side = sideFromGlobal(target->mapToGlobal(position.toPoint()));
        }
        if (!side && target) {
            for (QWidget* cur = target; cur && cur != page; cur = cur->parentWidget()) {
                const QVariant prop = cur->property("binaryInputSide");
                if (prop.isValid()) {
                    const auto bs = static_cast<bincompare::BinaryInputSide>(prop.toInt());
                    if (bs == bincompare::BinaryInputSide::Right) return true;
                    if (bs == bincompare::BinaryInputSide::Left) return false;
                }
                const QString name = cur->objectName();
                if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) return true;
                if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) return false;
            }
        }
    }
    return side;
}

bool BinaryPatchAndExportController::handleDropFiles(QWidget* parent,
                                                     const QStringList& paths,
                                                     std::optional<bool> side,
                                                     const QString& leftPath,
                                                     const QString& rightPath,
                                                     HexViewWidget* leftHex,
                                                     HexViewWidget* rightHex,
                                                     QString* newLeftOut,
                                                     QString* newRightOut,
                                                     QString* statusOut)
{
    if (paths.size() == 1) {
        const bool rightSide = side.value_or(false);
        const bincompare::BinaryDropRequest req = {
            paths, rightSide ? bincompare::BinaryInputSide::Right : bincompare::BinaryInputSide::Left,
            false, !leftPath.trimmed().isEmpty(), !rightPath.trimmed().isEmpty()
        };
        const auto dec = bincompare::decideBinaryDrop(req);
        if (!dec.accepted) { if (statusOut) *statusOut = dec.error; return false; }
        HexViewWidget* sideHex = rightSide ? rightHex : leftHex;
        if (sideHex && sideHex->hasEdits()
            && QMessageBox::question(parent, text("放弃未保存字节修改"),
                                     text("当前%1文件包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？")
                                         .arg(rightSide ? text("右侧") : text("左侧")),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return false;
        }
        if (rightSide && newRightOut) *newRightOut = paths.constFirst();
        if (!rightSide && newLeftOut) *newLeftOut = paths.constFirst();
        return true;
    }
    const QFileInfo first(paths.at(0)), second(paths.at(1));
    if (first.isDir() != second.isDir()) { if (statusOut) *statusOut = text("拖放的两个项目必须同为文件或同为文件夹。"); return false; }
    if (first.isDir() || second.isDir()) { if (statusOut) *statusOut = text("二进制比较仅支持拖放本地文件。"); return false; }
    const bool anyEdits = (leftHex && leftHex->hasEdits()) || (rightHex && rightHex->hasEdits());
    if (anyEdits
        && QMessageBox::question(parent, text("放弃未保存字节修改"),
                                 text("当前二进制视图包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return false;
    }
    if (newLeftOut) *newLeftOut = paths.at(0);
    if (newRightOut) *newRightOut = paths.at(1);
    return true;
}

bool BinaryPatchAndExportController::validateManualCompare(QWidget* parent,
                                                           bool hasUnsavedEdits,
                                                           const QString& pathA,
                                                           const QString& pathB)
{
    if (hasUnsavedEdits
        && QMessageBox::question(parent, text("放弃未保存修改"),
                                 text("重新比对会放弃尚未保存的字节修改，是否继续？"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return false;
    }
    if (pathA.isEmpty() || pathB.isEmpty()) {
        QMessageBox::warning(parent, text("缺少文件"), text("请先选择左侧文件 A 和右侧文件 B。"));
        return false;
    }
    const QFileInfo infoA(pathA), infoB(pathB);
    if (!infoA.exists() || !infoA.isFile()) {
        QMessageBox::warning(parent, text("文件 A 无效"), text("左侧文件 A 不存在或不是普通文件。"));
        return false;
    }
    if (!infoB.exists() || !infoB.isFile()) {
        QMessageBox::warning(parent, text("文件 B 无效"), text("右侧文件 B 不存在或不是普通文件。"));
        return false;
    }
    return true;
}

bool BinaryPatchAndExportController::prepareDynamicRecompare(const QString& pathA,
                                                             const QString& pathB,
                                                             const BinaryCompareRunner* runner,
                                                             HexViewWidget* leftHex,
                                                             HexViewWidget* rightHex,
                                                             quint64 maxBytes,
                                                             const bincompare::CompareOptions& options,
                                                             BinaryCompareRunner::CompareLaunchParams* paramsOut,
                                                             QString* statusOut)
{
    if (pathA != runner->lastLeftPath() || pathB != runner->lastRightPath()
        || !QFileInfo(pathA).isFile() || !QFileInfo(pathB).isFile()) {
        if (statusOut) *statusOut = text("无法动态重比：原始文件路径已改变或文件不可用。请先保存可保留的修改，再按 F5 重新比较。");
        return false;
    }
    const quint64 leftSize = leftHex->logicalFileSize();
    const quint64 rightSize = rightHex->logicalFileSize();
    if (leftSize > maxBytes || rightSize > maxBytes - leftSize) {
        if (statusOut) *statusOut = text("左右未保存内容合计超过 4 MiB，无法动态重比。请先保存修改，再按 F5 重新比较。");
        return false;
    }
    auto tempDir = std::make_unique<QTemporaryDir>();
    if (!tempDir->isValid()) {
        if (statusOut) *statusOut = text("无法创建对比临时目录：") + tempDir->errorString();
        return false;
    }
    const QString snapA = tempDir->filePath(QStringLiteral("left.bin"));
    const QString snapB = tempDir->filePath(QStringLiteral("right.bin"));
    QString err;
    if (!leftHex->writeSnapshot(snapA, &err) || !rightHex->writeSnapshot(snapB, &err)) {
        if (statusOut) *statusOut = text("无法准备对比临时文件：") + err;
        return false;
    }
    paramsOut->pathA = snapA;
    paramsOut->pathB = snapB;
    paramsOut->options = options;
    paramsOut->modifiedA = QFileInfo(pathA).lastModified();
    paramsOut->modifiedB = QFileInfo(pathB).lastModified();
    paramsOut->sizeA = leftSize;
    paramsOut->sizeB = rightSize;
    paramsOut->isDynamic = true;
    paramsOut->usesEdits = leftHex->hasEdits() || rightHex->hasEdits();
    paramsOut->tempDir = std::move(tempDir);
    return true;
}

QString BinaryPatchAndExportController::formatCompareFinishedMessage(bool equal,
                                                                     bool sizeDifferent,
                                                                     bool maxDiffReached,
                                                                     int diffCount,
                                                                     bool stopAfterMax,
                                                                     bool isDynamic,
                                                                     bool usesEdits)
{
    QString msg;
    if (equal) msg = text("比对完成：两个文件在指定范围内完全相同。");
    else if (maxDiffReached && stopAfterMax)
        msg = text("比对提前停止：至少发现并保留前 %1 处差异，后续范围尚未扫描。可关闭“达到保留上限后提前停止”后重新完整扫描。").arg(diffCount);
    else if (maxDiffReached)
        msg = text("比对完成：已扫描全部范围；至少发现 %1 处差异，当前保留前 %2 处。可在高级参数中调整保留上限或导出当前结果。").arg(diffCount).arg(diffCount);
    else if (sizeDifferent) msg = text("比对完成：内容或长度不同，已列出差异段。");
    else msg = text("比对完成：内容不同，已列出差异段。");
    if (isDynamic) msg = (usesEdits ? text("动态重比完成（当前未保存内容）：") : text("动态重比完成：")) + msg;
    return msg;
}

int BinaryPatchAndExportController::promptUnsavedDecision(QWidget* parent)
{
    QMessageBox box(QMessageBox::Question, text("保存字节修改"),
                    text("当前二进制会话包含未保存的字节修改，是否先保存？"),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, parent);
    box.setDefaultButton(QMessageBox::Cancel);
    if (auto* b = box.button(QMessageBox::Save)) b->setText(text("保存"));
    if (auto* b = box.button(QMessageBox::Discard)) b->setText(text("放弃"));
    if (auto* b = box.button(QMessageBox::Cancel)) b->setText(text("取消"));
    return box.exec();
}

bool BinaryPatchAndExportController::confirmDiscardEditsForReplace(QWidget* parent, const QString& sideName)
{
    return QMessageBox::question(
               parent, text("放弃未保存字节修改"),
               text("当前%1文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？").arg(sideName),
               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void BinaryPatchAndExportController::wireSearchAndOverview(QWidget* page,
                                                           HexSearchBar* searchBar,
                                                           DiffOverviewWidget* diffOverview,
                                                           HexViewWidget* leftHex,
                                                           HexViewWidget* rightHex,
                                                           BinaryCompareRunner* runner,
                                                           bool* synchronizingScroll,
                                                           const std::function<void(int)>& onShowDiff,
                                                           const std::function<void(bool)>& onBeginSearch,
                                                           const std::function<void()>& onReplaceCurrent,
                                                           const std::function<void()>& onReplaceAll,
                                                           const std::function<HexViewWidget*()>& getActiveHex)
{
    QObject::connect(diffOverview, &DiffOverviewWidget::differenceActivated, page, [onShowDiff](int idx) {
        if (onShowDiff) onShowDiff(idx);
    });
    QObject::connect(diffOverview, &DiffOverviewWidget::logicalOffsetActivated, page,
                     [diffOverview, leftHex, rightHex, runner, synchronizingScroll](quint64 logicalOffset) {
        *synchronizingScroll = true;
        leftHex->setFirstOffset(logicalOffset);
        if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
        else rightHex->setFirstOffset(runner->mapAtoB(logicalOffset));
        *synchronizingScroll = false;
        diffOverview->setViewport(leftHex->firstOffset(), leftHex->visibleByteCount());
        runner->setCurrentLogicalOffset(leftHex->firstOffset());
    });
    QObject::connect(searchBar, &HexSearchBar::findRequested, page, [onBeginSearch](bool backwards) {
        if (onBeginSearch) onBeginSearch(backwards);
    });
    QObject::connect(searchBar, &HexSearchBar::replaceCurrentRequested, page, [onReplaceCurrent]() {
        if (onReplaceCurrent) onReplaceCurrent();
    });
    QObject::connect(searchBar, &HexSearchBar::replaceAllRequested, page, [onReplaceAll]() {
        if (onReplaceAll) onReplaceAll();
    });
    QObject::connect(searchBar, &HexSearchBar::closed, page, [getActiveHex]() {
        if (getActiveHex) {
            if (HexViewWidget* v = getActiveHex()) v->setFocus(Qt::OtherFocusReason);
        }
    });
}

void BinaryPatchAndExportController::formatSearchOutcome(HexSearchBar* searchBar,
                                                         bool ok, bool canceled, bool found,
                                                         quint64 offset, quint64 scanned,
                                                         const QString& error, bool repeat, bool backwards,
                                                         const BinaryCompareRunner* runner,
                                                         QString* statusOut)
{
    if (canceled) {
        searchBar->setStatusMessage(text("已取消"));
        if (statusOut) *statusOut = text("搜索已取消，已扫描 ") + formatutils::formatBytes(scanned, formatutils::ByteUnitStyle::Short);
    } else if (!ok) {
        searchBar->setStatusMessage(text("搜索失败"), true);
        if (statusOut) *statusOut = text("搜索失败：") + error;
    } else if (found) {
        const quint64 logicalOffset = offset - runner->searchBaseOffset();
        const QString hitMsg = (runner->searchTargetLeft() ? text("A ") : text("B "))
            + BinaryCompareRunner::formatHexOffset(offset);
        searchBar->setStatusMessage(text("命中 ") + hitMsg);
        if (statusOut) {
            *statusOut = text("搜索命中：") + hitMsg
                + text("，逻辑偏移 ") + BinaryCompareRunner::formatHexOffset(logicalOffset);
        }
    } else {
        searchBar->setStatusMessage(repeat ? text("无更多匹配") : text("未找到"), !repeat);
        if (statusOut) {
            *statusOut = repeat
                ? (backwards ? text("已到搜索范围开头，没有更早的匹配。") : text("已到搜索范围末尾，没有更晚的匹配。"))
                : text("搜索完成：指定范围内没有找到匹配内容。");
        }
    }
}

void BinaryPatchAndExportController::formatReplaceOutcome(bool ok, bool canceled,
                                                          quint64 replacements, quint64 processed,
                                                          const QString& error, const QString& sideName,
                                                          bool* shouldRecompareOut,
                                                          QString* statusOut)
{
    if (shouldRecompareOut) *shouldRecompareOut = false;
    if (canceled) {
        if (statusOut) *statusOut = text("全部替换已取消，原文件未修改；已处理 ") + formatutils::formatBytes(processed, formatutils::ByteUnitStyle::Short);
    } else if (!ok) {
        if (statusOut) *statusOut = text("全部替换失败，原文件未修改：") + error;
    } else if (replacements == 0) {
        if (statusOut) *statusOut = sideName + text("没有找到可替换的匹配，原文件未修改。");
    } else {
        if (statusOut) *statusOut = sideName + text("已替换 ") + QString::number(replacements) + text(" 处，正在重新比对。");
        if (shouldRecompareOut) *shouldRecompareOut = true;
    }
}

void BinaryPatchAndExportController::applyBinaryRefresh(HexViewWidget* leftHex,
                                                        HexViewWidget* rightHex,
                                                        HexInspectorBar* inspectorBar,
                                                        DiffOverviewWidget* diffOverview,
                                                        const QString& pathA,
                                                        const QString& pathB,
                                                        quint64 startA,
                                                        quint64 startB,
                                                        quint64 compareLength,
                                                        int lineBytes,
                                                        bool autoCompare,
                                                        QString* statusOut,
                                                        bool* shouldStartCompareOut)
{
    const bool validA = QFileInfo(pathA).exists() && QFileInfo(pathA).isFile();
    const bool validB = QFileInfo(pathB).exists() && QFileInfo(pathB).isFile();
    if (validA) leftHex->setFiles(pathA, validB ? pathB : QString(), startA, startB, compareLength);
    else leftHex->clearView();
    if (validB) rightHex->setFiles(pathB, validA ? pathA : QString(), startB, startA, compareLength);
    else rightHex->clearView();
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    if (!autoCompare && validA && leftHex->availableLogicalBytes() > 0) {
        leftHex->selectLogicalOffset(0);
        inspectorBar->updateFromView(leftHex, false);
    } else if (!autoCompare && validB && rightHex->availableLogicalBytes() > 0) {
        rightHex->selectLogicalOffset(0);
        inspectorBar->updateFromView(rightHex, true);
    } else {
        inspectorBar->reset();
    }
    diffOverview->setViewport(0, (std::max)(leftHex->visibleByteCount(), rightHex->visibleByteCount()));
    if (shouldStartCompareOut) *shouldStartCompareOut = (validA && validB && autoCompare);
    if (statusOut) {
        *statusOut = (validA && validB) ? text("左右文件已载入，等待比较。")
            : (validA ? text("已载入左侧文件，等待右侧文件。")
                      : (validB ? text("已载入右侧文件，等待左侧文件。")
                                : text("请选择左右两个二进制文件")));
    }
}

void BinaryPatchAndExportController::wireHexViewSync(QWidget* page,
                                                     HexViewWidget* leftHex,
                                                     HexViewWidget* rightHex,
                                                     HexInspectorBar* inspectorBar,
                                                     DiffOverviewWidget* diffOverview,
                                                     BinaryCompareRunner* runner,
                                                     bool* synchronizingScroll,
                                                     const std::function<void(int)>& onFontZoom,
                                                     const std::function<void()>& onEdited,
                                                     const std::function<void()>& onCopyLtoR,
                                                     const std::function<void()>& onCopyRtoL,
                                                     const std::function<void()>& onEditStateChanged,
                                                     const std::function<void()>& onBookmarkEnabledSync)
{
    QObject::connect(leftHex, &HexViewWidget::fontZoomRequested, page, [onFontZoom](int d) { if (onFontZoom) onFontZoom(d); });
    QObject::connect(rightHex, &HexViewWidget::fontZoomRequested, page, [onFontZoom](int d) { if (onFontZoom) onFontZoom(d); });
    QObject::connect(leftHex, &HexViewWidget::contentsEdited, page, [onEdited, inspectorBar, leftHex]() {
        if (onEdited) onEdited();
        inspectorBar->updateFromView(leftHex, false);
    });
    QObject::connect(rightHex, &HexViewWidget::contentsEdited, page, [onEdited, inspectorBar, rightHex]() {
        if (onEdited) onEdited();
        inspectorBar->updateFromView(rightHex, true);
    });
    QObject::connect(leftHex, &HexViewWidget::copyToOtherRequested, page, [onCopyLtoR]() { if (onCopyLtoR) onCopyLtoR(); });
    QObject::connect(rightHex, &HexViewWidget::copyToOtherRequested, page, [onCopyRtoL]() { if (onCopyRtoL) onCopyRtoL(); });
    QObject::connect(leftHex, &HexViewWidget::editStateChanged, page, [onEditStateChanged](bool) { if (onEditStateChanged) onEditStateChanged(); });
    QObject::connect(rightHex, &HexViewWidget::editStateChanged, page, [onEditStateChanged](bool) { if (onEditStateChanged) onEditStateChanged(); });
    QObject::connect(leftHex, &HexViewWidget::firstOffsetChanged, page,
                     [leftHex, rightHex, diffOverview, runner, synchronizingScroll, onBookmarkEnabledSync](quint64 logicalOffset) {
        if (*synchronizingScroll) return;
        *synchronizingScroll = true;
        if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
        else rightHex->setFirstOffset(runner->mapAtoB(logicalOffset));
        *synchronizingScroll = false;
        diffOverview->setViewport(logicalOffset, leftHex->visibleByteCount());
        runner->setCurrentLogicalOffset(logicalOffset);
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
    });
    QObject::connect(rightHex, &HexViewWidget::firstOffsetChanged, page,
                     [leftHex, rightHex, diffOverview, runner, synchronizingScroll, onBookmarkEnabledSync](quint64 logicalOffset) {
        if (*synchronizingScroll) return;
        const quint64 leftOff = runner->mapBtoA(logicalOffset);
        *synchronizingScroll = true;
        if (rightHex->hasAlignmentGaps()) leftHex->setFirstVisualLine(rightHex->firstVisualLine());
        else leftHex->setFirstOffset(leftOff);
        *synchronizingScroll = false;
        diffOverview->setViewport(leftHex->firstOffset(), rightHex->visibleByteCount());
        runner->setCurrentLogicalOffset(leftHex->firstOffset());
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
    });
    QObject::connect(leftHex, &HexViewWidget::selectionChanged, page,
                     [leftHex, inspectorBar, runner, onBookmarkEnabledSync](quint64 logicalOffset, quint64) {
        runner->setCurrentLogicalOffset(logicalOffset);
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
        inspectorBar->updateFromView(leftHex, false);
    });
    QObject::connect(rightHex, &HexViewWidget::selectionChanged, page,
                     [rightHex, inspectorBar, runner, onBookmarkEnabledSync](quint64 logicalOffset, quint64) {
        runner->setCurrentLogicalOffset(runner->mapBtoA(logicalOffset));
        if (onBookmarkEnabledSync) onBookmarkEnabledSync();
        inspectorBar->updateFromView(rightHex, true);
    });
}

void BinaryPatchAndExportController::updateDiffOverviewAndHexRanges(DiffOverviewWidget* diffOverview,
                                                                      HexViewWidget* leftHex,
                                                                      HexViewWidget* rightHex,
                                                                      QAction* diffsOnlyAction,
                                                                      const BinaryCompareRunner* runner)
{
    QVector<QPair<quint64, quint64> > leftRanges;
    QVector<QPair<quint64, quint64> > rightRanges;
    const auto& diffs = runner->differences();
    const auto& opts = runner->lastOptions();
    leftRanges.reserve(diffs.size());
    rightRanges.reserve(diffs.size());
    for (int i = 0; i < diffs.size(); ++i) {
        const auto& d = diffs.at(i);
        if (d.offsetA >= opts.startOffsetA && d.lengthA > 0) leftRanges.append(qMakePair(d.offsetA - opts.startOffsetA, d.lengthA));
        if (d.offsetB >= opts.startOffsetB && d.lengthB > 0) rightRanges.append(qMakePair(d.offsetB - opts.startOffsetB, d.lengthB));
    }
    leftHex->setDifferenceRanges(leftRanges);
    rightHex->setDifferenceRanges(rightRanges);
    leftHex->setAlignmentRanges(diffs, opts.startOffsetA, opts.startOffsetB, false);
    rightHex->setAlignmentRanges(diffs, opts.startOffsetA, opts.startOffsetB, true);
    diffsOnlyAction->setEnabled(!leftRanges.isEmpty() || !rightRanges.isEmpty());
    if (leftRanges.isEmpty() && rightRanges.isEmpty()) diffsOnlyAction->setChecked(false);
    Q_UNUSED(diffOverview);
}

QString BinaryPatchAndExportController::applyShowBytes(DiffOverviewWidget* diffOverview,
                                                       HexViewWidget* leftHex,
                                                       HexViewWidget* rightHex,
                                                       BinaryCompareRunner* runner,
                                                       bool* synchronizingScroll,
                                                       int lineBytes,
                                                       const bincompare::DifferenceRange& range)
{
    const auto& opts = runner->lastOptions();
    const quint64 logicalA = range.offsetA >= opts.startOffsetA ? range.offsetA - opts.startOffsetA : 0;
    const quint64 logicalB = range.offsetB >= opts.startOffsetB ? range.offsetB - opts.startOffsetB : 0;
    runner->recordLogicalOffset(logicalA);
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    leftHex->setCurrentRange(logicalA, range.lengthA);
    rightHex->setCurrentRange(logicalB, range.lengthB);
    leftHex->setSearchRange(0, 0);
    rightHex->setSearchRange(0, 0);
    *synchronizingScroll = true;
    leftHex->scrollOffset(logicalA);
    if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
    else rightHex->scrollOffset(logicalB);
    *synchronizingScroll = false;
    diffOverview->setViewport(leftHex->firstOffset(), leftHex->visibleByteCount());
    const quint64 lineNumber = (logicalA / static_cast<quint64>(lineBytes)) + 1;
    return text("差异：第 ") + QString::number(lineNumber)
        + text(" 行 · A ") + BinaryCompareRunner::formatHexOffset(range.offsetA)
        + text(" · B ") + BinaryCompareRunner::formatHexOffset(range.offsetB)
        + text(" · ") + formatutils::formatBytes(range.lengthA, formatutils::ByteUnitStyle::Short)
        + text(" / ") + formatutils::formatBytes(range.lengthB, formatutils::ByteUnitStyle::Short);
}

void BinaryPatchAndExportController::applyShowOffset(DiffOverviewWidget* diffOverview,
                                                     HexViewWidget* leftHex,
                                                     HexViewWidget* rightHex,
                                                     BinaryCompareRunner* runner,
                                                     bool* synchronizingScroll,
                                                     int lineBytes,
                                                     quint64 logicalOffset,
                                                     bool highlightLeft,
                                                     bool highlightRight,
                                                     quint64 highlightOffset,
                                                     quint64 highlightLength,
                                                     quint64 currentLength)
{
    runner->recordLogicalOffset(logicalOffset);
    const quint64 leftLogical = highlightRight ? runner->mapBtoA(logicalOffset) : logicalOffset;
    const quint64 rightLogical = highlightRight ? logicalOffset : runner->mapAtoB(logicalOffset);
    leftHex->setLineBytes(lineBytes);
    rightHex->setLineBytes(lineBytes);
    leftHex->setCurrentRange(leftLogical, currentLength);
    rightHex->setCurrentRange(rightLogical, currentLength);
    leftHex->setSearchRange(highlightLeft ? highlightOffset : 0, highlightLeft ? highlightLength : 0);
    rightHex->setSearchRange(highlightRight ? highlightOffset : 0, highlightRight ? highlightLength : 0);
    *synchronizingScroll = true;
    leftHex->scrollOffset(leftLogical);
    if (leftHex->hasAlignmentGaps()) rightHex->setFirstVisualLine(leftHex->firstVisualLine());
    else rightHex->scrollOffset(rightLogical);
    *synchronizingScroll = false;
    diffOverview->setViewport(leftHex->firstOffset(), leftHex->visibleByteCount());
}

void BinaryPatchAndExportController::syncBookmarksToViews(DiffOverviewWidget* diffOverview,
                                                          HexViewWidget* leftHex,
                                                          HexViewWidget* rightHex,
                                                          const BinaryCompareRunner* runner)
{
    const auto& marks = runner->bookmarks();
    diffOverview->setBookmarks(marks);
    if (leftHex) leftHex->setBookmarks(marks);
    if (rightHex) {
        QVector<quint64> rightMarks;
        rightMarks.reserve(marks.size());
        for (quint64 leftOff : marks) rightMarks.append(runner->mapAtoB(leftOff));
        rightHex->setBookmarks(rightMarks);
    }
}

bool BinaryPatchAndExportController::toggleBookmarkAtActiveSelection(HexViewWidget* activeHex,
                                                                     HexViewWidget* leftHex,
                                                                     HexViewWidget* rightHex,
                                                                     BinaryCompareRunner* runner,
                                                                     QString* statusOut)
{
    quint64 target = runner->currentLogicalOffset();
    bool hasTarget = runner->hasCurrentLogicalOffset();
    if (activeHex && activeHex->hasSelection()) {
        target = (activeHex == rightHex) ? runner->mapBtoA(activeHex->selectedLogicalOffset()) : activeHex->selectedLogicalOffset();
        hasTarget = true;
    } else if (leftHex->hasSelection()) {
        target = leftHex->selectedLogicalOffset();
        hasTarget = true;
    } else if (rightHex->hasSelection()) {
        target = runner->mapBtoA(rightHex->selectedLogicalOffset());
        hasTarget = true;
    }
    if (!hasTarget) return false;
    const bool added = runner->toggleBookmark(target);
    if (statusOut) {
        *statusOut = (added ? text("已添加书签：逻辑偏移 ") : text("已删除书签：逻辑偏移 "))
            + BinaryCompareRunner::formatHexOffset(target);
    }
    return true;
}

bool BinaryPatchAndExportController::jumpToBookmark(bool next,
                                                    DiffOverviewWidget* diffOverview,
                                                    HexViewWidget* leftHex,
                                                    HexViewWidget* rightHex,
                                                    BinaryCompareRunner* runner,
                                                    const std::function<void(quint64)>& showOffsetFn,
                                                    QString* statusOut)
{
    quint64 target = 0;
    const bool found = next ? runner->nextBookmark(&target) : runner->prevBookmark(&target);
    if (!found) return false;
    Q_UNUSED(diffOverview);
    if (showOffsetFn) showOffsetFn(target);
    {
        const QSignalBlocker blockRight(rightHex);
        rightHex->selectLogicalOffset(runner->mapAtoB(target));
    }
    leftHex->selectLogicalOffset(target);
    runner->setCurrentLogicalOffset(target);
    if (statusOut) *statusOut = text("书签：逻辑偏移 ") + BinaryCompareRunner::formatHexOffset(target);
    return true;
}

bool BinaryPatchAndExportController::exportBinaryPatchTo(const QString& leftPath,
                                                         const QString& rightPath,
                                                         const QString& patchPath,
                                                         QString* error)
{
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        if (error) *error = text("请先选择左右两个二进制文件。");
        return false;
    }
    const binpatch::BuildPatchResult built = binpatch::buildBinaryPatch(leftPath, rightPath);
    if (!built.ok) {
        if (error) *error = built.error;
        return false;
    }
    return binpatch::saveBinaryPatch(patchPath, built.patch, error);
}

bool BinaryPatchAndExportController::applyBinaryPatchFile(const QString& targetPath,
                                                          const QString& patchPath,
                                                          bool reverse,
                                                          int* appliedChunksOut,
                                                          QString* error)
{
    binpatch::BinaryPatch patch;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, error)) {
        return false;
    }
    const binpatch::ApplyPatchResult res = binpatch::applyBinaryPatchToFile(
        targetPath, patch, reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    if (appliedChunksOut) *appliedChunksOut = res.appliedChunks;
    return true;
}

bool BinaryPatchAndExportController::confirmApplyBinaryPatch(QWidget* parent,
                                                             const QString& leftPath,
                                                             const QString& rightPath,
                                                             QString* patchPathOut,
                                                             bool* targetRightOut)
{
    const QString patchPath = QFileDialog::getOpenFileName(
        parent, text("选择二进制补丁文件"), QString(),
        text("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (patchPath.isEmpty()) return false;

    binpatch::BinaryPatch patch;
    QString err;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, &err)) {
        QMessageBox::warning(parent, text("读取补丁失败"), err);
        return false;
    }
    const QString targetPath = !leftPath.isEmpty() ? leftPath : rightPath;
    const binpatch::ApplyPatchResult dry = binpatch::applyBinaryPatchToFile(
        targetPath, patch, false, true);
    if (!dry.ok) {
        QMessageBox::warning(parent, text("补丁预检未通过"), dry.error);
        return false;
    }
    const QMessageBox::StandardButton ans = QMessageBox::question(
        parent,
        text("确认应用二进制补丁"),
        text("校验通过：将把 %1 个差异字节段安全写入：\n%2\n\n是否继续？")
            .arg(dry.appliedChunks)
            .arg(QDir::toNativeSeparators(targetPath)),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return false;
    if (patchPathOut) *patchPathOut = patchPath;
    if (targetRightOut) *targetRightOut = leftPath.isEmpty();
    return true;
}

void BinaryPatchAndExportController::showReportDialog(QWidget* parent,
                                                      const binaryreport::Data& data,
                                                      const std::function<void(int)>& onDiffActivated)
{
    auto* dialog = new BinaryReportDialog(data, parent);
    QObject::connect(dialog, &BinaryReportDialog::differenceActivated, parent,
                     [dialog, onDiffActivated](int index) {
                         if (onDiffActivated) onDiffActivated(index);
                         dialog->close();
                     });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

bool BinaryPatchAndExportController::promptExportReport(QWidget* parent,
                                                        const binaryreport::Data& data,
                                                        QString* savedPathOut)
{
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        parent, text("导出差异报告"),
        QStringLiteral("Compare_Difference_Report.html"),
        text("HTML 报告 (*.html);;JSON 报告 (*.json);;CSV 报告 (*.csv)"),
        &selectedFilter);
    if (path.isEmpty()) return false;

    QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("html") && suffix != QLatin1String("json") && suffix != QLatin1String("csv")) {
        suffix = selectedFilter.startsWith(QStringLiteral("JSON")) ? QStringLiteral("json")
            : (selectedFilter.startsWith(QStringLiteral("CSV")) ? QStringLiteral("csv") : QStringLiteral("html"));
        path += QLatin1Char('.') + suffix;
    }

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
        QMessageBox::warning(parent, text("导出失败"), error);
        return false;
    }
    if (savedPathOut) *savedPathOut = path;
    return true;
}

void BinaryPatchAndExportController::printPreview(QWidget* parent,
                                                  const binaryreport::Data& data)
{
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    printbus::preview(parent, job);
}

bool BinaryPatchAndExportController::promptExportPdf(QWidget* parent,
                                                     const binaryreport::Data& data,
                                                     QString* savedPathOut)
{
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    return printbus::promptExportPdf(parent, job, savedPathOut);
}

bool BinaryPatchAndExportController::exportPdfReport(const binaryreport::Data& data,
                                                     const QString& path,
                                                     QString* error)
{
    printbus::PrintJob job;
    job.title = text("二进制差异报告");
    job.html = binaryreport::buildHtml(data);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    return printbus::exportPdf(job, path, error);
}
