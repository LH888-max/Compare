#include "textvirtualcoordinator.h"
#include "apptheme_tokens.h"
#include "diffoverviewwidget.h"
#include "formatutils.h"
#include "textfindbar.h"
#include "virtualtextpane.h"
#include "i18n.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QPointer>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {


struct BuiltIndexPair {
    std::shared_ptr<textwindow::PagedTextIndex> left;
    std::shared_ptr<textwindow::PagedTextIndex> right;
    atomicwriter::FileSnapshot leftSnap;
    atomicwriter::FileSnapshot rightSnap;
    QString error;
};

bool areAdjacentDiffRows(const textcompare::TextDifference& prev,
                         const textcompare::TextDifference& next)
{
    const bool adjA = (prev.lineA > 0 && next.lineA == prev.lineA + 1)
        || (prev.lineA == 0 && next.lineA == 0 && prev.insertionLineA == next.insertionLineA);
    const bool adjB = (prev.lineB > 0 && next.lineB == prev.lineB + 1)
        || (prev.lineB == 0 && next.lineB == 0 && prev.insertionLineB == next.insertionLineB);
    return adjA && adjB;
}

struct StreamingFindSide {
    bool rightSide = false;
    QString path;
    textcodec::Encoding encoding = textcodec::Encoding::Utf8;
    quint64 bomBytes = 0;
    quint64 fileSize = 0;
    QVector<quint64> checkpoints;
    quint64 totalLines = 0;
    quint64 startLine0 = 0;
    int startCol = 0;
};

struct StreamingFindOutcome {
    bool rightSide = false;
    textwindow::PagedFindMatch match;
};

} // namespace

TextVirtualCoordinator::TextVirtualCoordinator(QWidget* parent)
    : QObject(parent),
      container_(new QWidget(parent)),
      banner_(new QLabel(container_)),
      splitter_(new QSplitter(Qt::Horizontal, container_)),
      leftPane_(new VirtualTextPane(false, splitter_)),
      rightPane_(new VirtualTextPane(true, splitter_)),
      indexHost_(new comparetask::AsyncTaskHost(this)),
      findHost_(new comparetask::AsyncTaskHost(this)),
      saveHost_(new comparetask::AsyncTaskHost(this))
{
    container_->setObjectName(QStringLiteral("textVirtualViewContainer"));

    banner_->setObjectName(QStringLiteral("textLargeVirtualBanner"));
    banner_->setProperty("role", QStringLiteral("warningBanner"));
    banner_->setWordWrap(true);
    banner_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    splitter_->setObjectName(QStringLiteral("textVirtualPaneSplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->setHandleWidth(6);
    splitter_->addWidget(leftPane_);
    splitter_->addWidget(rightPane_);
    splitter_->setStretchFactor(0, 1);
    splitter_->setStretchFactor(1, 1);

    auto* layout = new QVBoxLayout(container_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(banner_);
    layout->addWidget(splitter_, 1);

    connect(leftPane_, &VirtualTextPane::scrolledVertical, this, [this](quint64 line) {
        if (syncingScroll_) return;
        syncPeerVerticalScroll(leftPane_, rightPane_, line);
        emitViewportMetrics();
    });
    connect(rightPane_, &VirtualTextPane::scrolledVertical, this, [this](quint64 line) {
        if (syncingScroll_) return;
        syncPeerVerticalScroll(rightPane_, leftPane_, line);
        emitViewportMetrics();
    });
    connect(leftPane_, &VirtualTextPane::scrolledHorizontal, this, [this](int px) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        rightPane_->setHorizontalScrollExternal(px);
        syncingScroll_ = false;
    });
    connect(rightPane_, &VirtualTextPane::scrolledHorizontal, this, [this](int px) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftPane_->setHorizontalScrollExternal(px);
        syncingScroll_ = false;
    });

    connect(leftPane_, &VirtualTextPane::focused, this, [this]() { lastFocusedRight_ = false; });
    connect(rightPane_, &VirtualTextPane::focused, this, [this]() { lastFocusedRight_ = true; });
    connect(leftPane_, &VirtualTextPane::cursorMoved, this, [this](quint64 ln, int col, quint64) {
        emit cursorPositionChanged(false, ln, col);
    });
    connect(rightPane_, &VirtualTextPane::cursorMoved, this, [this](quint64 ln, int col, quint64) {
        emit cursorPositionChanged(true, ln, col);
    });
    connect(leftPane_, &VirtualTextPane::diffRowClicked, this, &TextVirtualCoordinator::differenceSelected);
    connect(rightPane_, &VirtualTextPane::diffRowClicked, this, &TextVirtualCoordinator::differenceSelected);
    connect(leftPane_, &VirtualTextPane::findRequested, this, &TextVirtualCoordinator::findRequested);
    connect(rightPane_, &VirtualTextPane::findRequested, this, &TextVirtualCoordinator::findRequested);
    connect(leftPane_, &VirtualTextPane::goToLineRequested, this, &TextVirtualCoordinator::goToLineRequested);
    connect(rightPane_, &VirtualTextPane::goToLineRequested, this, &TextVirtualCoordinator::goToLineRequested);
    connect(leftPane_, &VirtualTextPane::copyFeedback, this, &TextVirtualCoordinator::statusMessage);
    connect(rightPane_, &VirtualTextPane::copyFeedback, this, &TextVirtualCoordinator::statusMessage);
    connect(leftPane_, &VirtualTextPane::fontZoomRequested, this, &TextVirtualCoordinator::adjustFontSize);
    connect(rightPane_, &VirtualTextPane::fontZoomRequested, this, &TextVirtualCoordinator::adjustFontSize);
    connect(leftPane_, &VirtualTextPane::openBinaryOffsetRequested, this, [this](quint64 off) {
        const quint64 rightOff = rightPane_->topByteOffset();
        emit openBinaryOffsetsRequested(off, rightOff);
    });
    connect(rightPane_, &VirtualTextPane::openBinaryOffsetRequested, this, [this](quint64 off) {
        const quint64 leftOff = leftPane_->topByteOffset();
        emit openBinaryOffsetsRequested(leftOff, off);
    });
    connect(leftPane_, &VirtualTextPane::adoptCurrentDiffRequested, this, &TextVirtualCoordinator::adoptDifferenceRequested);
    connect(rightPane_, &VirtualTextPane::adoptCurrentDiffRequested, this, &TextVirtualCoordinator::adoptDifferenceRequested);
    connect(leftPane_, &VirtualTextPane::undoRequested, this, [this]() {
        QString st;
        if (undoSide(false, &st) && !st.isEmpty()) emit statusMessage(st);
    });
    connect(rightPane_, &VirtualTextPane::undoRequested, this, [this]() {
        QString st;
        if (undoSide(true, &st) && !st.isEmpty()) emit statusMessage(st);
    });
    connect(leftPane_, &VirtualTextPane::redoRequested, this, [this]() {
        QString st;
        if (redoSide(false, &st) && !st.isEmpty()) emit statusMessage(st);
    });
    connect(rightPane_, &VirtualTextPane::redoRequested, this, [this]() {
        QString st;
        if (redoSide(true, &st) && !st.isEmpty()) emit statusMessage(st);
    });
    connect(leftPane_, &VirtualTextPane::saveRequested, this, [this]() { emit saveSideRequested(false); });
    connect(rightPane_, &VirtualTextPane::saveRequested, this, [this]() { emit saveSideRequested(true); });
}

TextVirtualCoordinator::~TextVirtualCoordinator()
{
    blockSignals(true);
    cancelAndWait();
    deactivate();
}

bool TextVirtualCoordinator::isIndexing() const
{
    return indexHost_ && indexHost_->isRunning();
}

bool TextVirtualCoordinator::isFinding() const
{
    return findHost_ && findHost_->isRunning();
}

void TextVirtualCoordinator::activate(const QString& leftPath,
                                      const QString& rightPath,
                                      const QString& leftEncodingOverride,
                                      const QString& rightEncodingOverride,
                                      const QVector<textcompare::TextDifference>* differences,
                                      const textcompare::TextCompareOptions& options,
                                      int initialDiffRow)
{
    cancelStreamingFind();
    ++indexGen_;
    ++saveGen_;
    if (indexHost_) {
        indexHost_->cancelAndDetach();
    }
    if (saveHost_) {
        saveHost_->cancelAndWait();
    }

    const bool wasDirty = hasUnsavedChanges();
    leftPane_->clearSource();
    rightPane_->clearSource();
    leftPatch_.reset();
    rightPatch_.reset();
    if (wasDirty) {
        emit dirtyChanged(false);
    }

    active_ = true;
    indexReady_ = false;
    leftPath_ = leftPath;
    rightPath_ = rightPath;
    leftEncodingOverride_ = leftEncodingOverride;
    rightEncodingOverride_ = rightEncodingOverride;
    differences_ = differences;
    options_ = options;
    pendingDiffRow_ = initialDiffRow;

    const qint64 leftSz = (std::max)(qint64(0), QFileInfo(leftPath).size());
    const qint64 rightSz = (std::max)(qint64(0), QFileInfo(rightPath).size());
    banner_->setText(
        i18n::tr("超大文本分页虚拟编辑视图（合计 %1，超过 64 MiB 内存编辑阈值）：正在构建 64 位分页索引，随后即可低内存滚屏、逐块采纳与流式原子写盘。")
            .arg(formatutils::formatBytes(static_cast<quint64>(leftSz + rightSz))));

    leftPane_->setPlaceholderText(i18n::tr("正在构建左侧超大文本 64 位分页索引..."));
    rightPane_->setPlaceholderText(i18n::tr("正在构建右侧超大文本 64 位分页索引..."));
    leftPane_->setDifferences(differences_, options_);
    rightPane_->setDifferences(differences_, options_);
    emit indexReadyChanged(false);

    const quint64 gen = indexGen_;
    auto box = std::make_shared<BuiltIndexPair>();
    QPointer<TextVirtualCoordinator> self(this);
    const bool started = indexHost_->start(
        [leftPath, rightPath, leftEncodingOverride, rightEncodingOverride, box](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            auto leftIdx = std::make_shared<textwindow::PagedTextIndex>();
            QString err;
            if (!leftIdx->buildIndex(leftPath, leftEncodingOverride, &canceled, &err)) {
                out.canceled = canceled.load(std::memory_order_acquire);
                out.error = err;
                box->error = err;
                return out;
            }
            if (canceled.load(std::memory_order_acquire)) {
                leftIdx->close();
                out.canceled = true;
                return out;
            }
            auto rightIdx = std::make_shared<textwindow::PagedTextIndex>();
            if (!rightIdx->buildIndex(rightPath, rightEncodingOverride, &canceled, &err)) {
                leftIdx->close();
                out.canceled = canceled.load(std::memory_order_acquire);
                out.error = err;
                box->error = err;
                return out;
            }
            leftIdx->resetOpenCount();
            rightIdx->resetOpenCount();
            atomicwriter::captureSnapshot(leftPath, &box->leftSnap, nullptr);
            atomicwriter::captureSnapshot(rightPath, &box->rightSnap, nullptr);
            box->left = std::move(leftIdx);
            box->right = std::move(rightIdx);
            out.ok = true;
            return out;
        },
        [self, gen, box](const comparetask::AsyncTaskOutcome& outcome) {
            if (!self) {
                if (box->left) box->left->close();
                if (box->right) box->right->close();
                return;
            }
            if (!self->active_ || gen != self->indexGen_ || outcome.canceled) {
                if (box->left) box->left->close();
                if (box->right) box->right->close();
                emit self->indexReadyChanged(false);
                return;
            }
            if (!outcome.ok || !box->left || !box->right) {
                const QString msg = !box->error.isEmpty()
                    ? box->error : i18n::tr("无法构建超大文本分页索引。");
                self->leftPane_->setPlaceholderText(msg);
                self->rightPane_->setPlaceholderText(msg);
                self->banner_->setText(msg);
                emit self->statusMessage(msg);
                emit self->indexReadyChanged(false);
                return;
            }

            self->leftPatch_ = std::make_shared<textwindow::PagedTextPatch>();
            self->leftPatch_->reset(box->left, box->leftSnap);
            self->rightPatch_ = std::make_shared<textwindow::PagedTextPatch>();
            self->rightPatch_->reset(box->right, box->rightSnap);
            self->leftPane_->setSource(box->left);
            self->rightPane_->setSource(box->right);
            self->leftPane_->setPatchLayer(self->leftPatch_);
            self->rightPane_->setPatchLayer(self->rightPatch_);
            self->leftPane_->setDifferences(self->differences_, self->options_);
            self->rightPane_->setDifferences(self->differences_, self->options_);
            self->indexReady_ = true;
            self->updateBannerSummary();
            emit self->dirtyChanged(false);
            emit self->indexReadyChanged(true);

            if (self->pendingDiffRow_ >= 0) {
                const int targetRow = self->pendingDiffRow_;
                self->pendingDiffRow_ = -1;
                self->showDifference(targetRow);
            } else {
                self->emitViewportMetrics();
            }
        });
    if (!started) {
        const QString msg = i18n::tr("超大文本索引任务忙，请稍后重试。");
        leftPane_->setPlaceholderText(msg);
        rightPane_->setPlaceholderText(msg);
        banner_->setText(msg);
        emit statusMessage(msg);
    }
}

void TextVirtualCoordinator::deactivate()
{
    cancelStreamingFind();
    ++indexGen_;
    ++saveGen_;
    if (indexHost_) {
        indexHost_->cancelAndDetach();
    }
    if (saveHost_) {
        saveHost_->cancelAndWait();
    }
    const bool wasDirty = hasUnsavedChanges();
    active_ = false;
    indexReady_ = false;
    pendingDiffRow_ = -1;
    differences_ = nullptr;
    leftPath_.clear();
    rightPath_.clear();
    leftEncodingOverride_.clear();
    rightEncodingOverride_.clear();
    leftPatch_.reset();
    rightPatch_.reset();
    if (leftPane_) leftPane_->clearSource();
    if (rightPane_) rightPane_->clearSource();
    if (wasDirty) {
        emit dirtyChanged(false);
    }
}

void TextVirtualCoordinator::cancelAndWait()
{
    ++indexGen_;
    ++findGen_;
    ++saveGen_;
    if (findHost_) findHost_->cancelAndWait();
    if (indexHost_) indexHost_->cancelAndWait();
    if (saveHost_) saveHost_->cancelAndWait();
}

bool TextVirtualCoordinator::isSaving() const
{
    return saveHost_ && saveHost_->isRunning();
}

void TextVirtualCoordinator::showDifference(int row)
{
    if (!active_) return;
    if (!indexReady_) {
        pendingDiffRow_ = row;
        return;
    }
    leftPane_->setCurrentDiffRow(row);
    rightPane_->setCurrentDiffRow(row);
    if (!differences_ || row < 0 || row >= differences_->size()) {
        emitViewportMetrics();
        return;
    }
    const auto& d = differences_->at(row);
    syncingScroll_ = true;
    if (d.lineA > 0) {
        const quint64 vA = (leftPatch_ && leftPatch_->isOpen())
            ? leftPatch_->mapOriginalLineToVirtual(d.lineA - 1) : (d.lineA - 1);
        leftPane_->scrollToLine(vA, true);
    } else if (d.insertionLineA > 0) {
        const quint64 vA = (leftPatch_ && leftPatch_->isOpen())
            ? leftPatch_->mapOriginalLineToVirtual(d.insertionLineA - 1) : (d.insertionLineA - 1);
        leftPane_->scrollToLine(vA, true);
    } else {
        leftPane_->scrollToByteOffset(d.offsetA > 0 ? d.offsetA : d.offsetB, true);
    }
    if (d.lineB > 0) {
        const quint64 vB = (rightPatch_ && rightPatch_->isOpen())
            ? rightPatch_->mapOriginalLineToVirtual(d.lineB - 1) : (d.lineB - 1);
        rightPane_->scrollToLine(vB, true);
    } else if (d.insertionLineB > 0) {
        const quint64 vB = (rightPatch_ && rightPatch_->isOpen())
            ? rightPatch_->mapOriginalLineToVirtual(d.insertionLineB - 1) : (d.insertionLineB - 1);
        rightPane_->scrollToLine(vB, true);
    } else {
        rightPane_->scrollToByteOffset(d.offsetB > 0 ? d.offsetB : d.offsetA, true);
    }
    syncingScroll_ = false;
    emitViewportMetrics();
}

bool TextVirtualCoordinator::isSideDirty(bool rightSide) const
{
    const auto& p = rightSide ? rightPatch_ : leftPatch_;
    return active_ && p && p->isOpen() && p->isDirty();
}

bool TextVirtualCoordinator::hasUnsavedChanges() const
{
    return isSideDirty(false) || isSideDirty(true);
}

bool TextVirtualCoordinator::canUndo(bool rightSide) const
{
    const auto& p = rightSide ? rightPatch_ : leftPatch_;
    return active_ && indexReady_ && p && p->isOpen() && p->canUndo();
}

bool TextVirtualCoordinator::canRedo(bool rightSide) const
{
    const auto& p = rightSide ? rightPatch_ : leftPatch_;
    return active_ && indexReady_ && p && p->isOpen() && p->canRedo();
}

bool TextVirtualCoordinator::adoptDifferenceSection(int diffRow, bool leftToRight, QString* statusOut)
{
    if (!active_ || !indexReady_ || isSaving() || !differences_ || !leftPatch_ || !rightPatch_
        || diffRow < 0 || diffRow >= differences_->size()) {
        if (statusOut) *statusOut = i18n::tr("超大文本分页索引尚未就绪或未选中有效差异块。");
        return false;
    }

    int secStart = diffRow;
    while (secStart > 0 && areAdjacentDiffRows(differences_->at(secStart - 1), differences_->at(secStart))) {
        --secStart;
    }
    int secEnd = diffRow;
    while (secEnd + 1 < differences_->size()
           && areAdjacentDiffRows(differences_->at(secEnd), differences_->at(secEnd + 1))) {
        ++secEnd;
    }

    quint64 firstOrigA = 0, lastOrigA = 0, insA = 0;
    quint64 firstOrigB = 0, lastOrigB = 0, insB = 0;
    bool hasA = false, hasB = false;
    for (int i = secStart; i <= secEnd; ++i) {
        const auto& d = differences_->at(i);
        if (d.lineA > 0) {
            if (!hasA) firstOrigA = d.lineA - 1;
            lastOrigA = d.lineA - 1;
            hasA = true;
        } else if (insA == 0 && d.insertionLineA > 0) {
            insA = d.insertionLineA;
        }
        if (d.lineB > 0) {
            if (!hasB) firstOrigB = d.lineB - 1;
            lastOrigB = d.lineB - 1;
            hasB = true;
        } else if (insB == 0 && d.insertionLineB > 0) {
            insB = d.insertionLineB;
        }
    }

    const quint64 origStartA = hasA ? firstOrigA : (insA > 0 ? (insA - 1) : leftPatch_->baseIndex()->totalLines());
    const quint64 countA = hasA ? (lastOrigA - firstOrigA + 1) : 0;
    const quint64 origStartB = hasB ? firstOrigB : (insB > 0 ? (insB - 1) : rightPatch_->baseIndex()->totalLines());
    const quint64 countB = hasB ? (lastOrigB - firstOrigB + 1) : 0;

    const auto& srcPatch = leftToRight ? leftPatch_ : rightPatch_;
    const auto& dstPatch = leftToRight ? rightPatch_ : leftPatch_;
    VirtualTextPane* dstPane = leftToRight ? rightPane_ : leftPane_;
    const quint64 srcOrigStart = leftToRight ? origStartA : origStartB;
    const quint64 srcCount = leftToRight ? countA : countB;
    const quint64 dstOrigStart = leftToRight ? origStartB : origStartA;
    const quint64 dstCount = leftToRight ? countB : countA;

    const quint64 srcVirtStart = srcPatch->mapOriginalLineToVirtual(srcOrigStart);
    bool dstAlreadyReplaced = false;
    const quint64 dstVirtStart = dstPatch->mapOriginalLineToVirtual(dstOrigStart, &dstAlreadyReplaced);
    const bool pureInsertAlreadyApplied = (dstCount == 0 && srcCount > 0
        && dstVirtStart < dstPatch->totalLines() && dstPatch->isLinePatched(dstVirtStart));
    if ((dstAlreadyReplaced && dstCount > 0) || pureInsertAlreadyApplied) {
        if (statusOut) *statusOut = i18n::tr("该差异块已采纳过；如需调整请先撤销（Ctrl+Z）或保存后重比。");
        return false;
    }

    QVector<QString> adoptedLines;
    QString err;
    if (srcCount > 0 && !srcPatch->readExactLinesForAdoption(srcVirtStart, srcCount, &adoptedLines, &err)) {
        if (statusOut) *statusOut = i18n::tr("超大文本采纳失败：") + err;
        return false;
    }

    if (!dstPatch->replaceLineRange(dstVirtStart, dstCount, adoptedLines)) {
        if (statusOut) *statusOut = i18n::tr("未能应用差异块补丁。");
        return false;
    }
    dstPane->notifyPatchChanged();
    dstPane->scrollToLine(dstVirtStart, true);
    updateBannerSummary();
    emit dirtyChanged(hasUnsavedChanges());
    if (statusOut) {
        *statusOut = leftToRight
            ? i18n::tr("已轻量采纳差异块到右侧（共 %1 行；Ctrl+Z 撤销，Ctrl+S 流式原子保存）。").arg(secEnd - secStart + 1)
            : i18n::tr("已轻量采纳差异块到左侧（共 %1 行；Ctrl+Z 撤销，Ctrl+S 流式原子保存）。").arg(secEnd - secStart + 1);
    }
    return true;
}

bool TextVirtualCoordinator::undoSide(bool rightSide, QString* statusOut)
{
    const auto& patch = rightSide ? rightPatch_ : leftPatch_;
    VirtualTextPane* pane = rightSide ? rightPane_ : leftPane_;
    if (!active_ || !indexReady_ || isSaving() || !patch || !patch->undo()) return false;
    pane->notifyPatchChanged();
    updateBannerSummary();
    emit dirtyChanged(hasUnsavedChanges());
    if (statusOut) {
        *statusOut = rightSide ? i18n::tr("已撤销右侧虚拟补丁。") : i18n::tr("已撤销左侧虚拟补丁。");
    }
    return true;
}

bool TextVirtualCoordinator::redoSide(bool rightSide, QString* statusOut)
{
    const auto& patch = rightSide ? rightPatch_ : leftPatch_;
    VirtualTextPane* pane = rightSide ? rightPane_ : leftPane_;
    if (!active_ || !indexReady_ || isSaving() || !patch || !patch->redo()) return false;
    pane->notifyPatchChanged();
    updateBannerSummary();
    emit dirtyChanged(hasUnsavedChanges());
    if (statusOut) {
        *statusOut = rightSide ? i18n::tr("已重做右侧虚拟补丁。") : i18n::tr("已重做左侧虚拟补丁。");
    }
    return true;
}

bool TextVirtualCoordinator::saveSide(bool rightSide, QString* statusOut, QString* errorOut)
{
    const auto& patch = rightSide ? rightPatch_ : leftPatch_;
    VirtualTextPane* pane = rightSide ? rightPane_ : leftPane_;
    const QString path = rightSide ? rightPath_ : leftPath_;
    const QString encOverride = rightSide ? rightEncodingOverride_ : leftEncodingOverride_;
    if (!active_ || !indexReady_ || isSaving() || !patch || !patch->isOpen() || path.isEmpty()) {
        if (errorOut) *errorOut = i18n::tr("超大文本分页索引未就绪或正在保存，请稍候。");
        return false;
    }
    if (!patch->isDirty()) {
        if (statusOut) *statusOut = i18n::tr("当前侧没有未保存的补丁修改。");
        return true;
    }
    cancelStreamingFind();
    atomicwriter::FileSnapshot freshSnap;
    QString err;
    if (!patch->writeAtomically(path, &freshSnap, &err)) {
        if (errorOut) *errorOut = err;
        if (statusOut) *statusOut = i18n::tr("流式原子保存失败：") + err;
        return false;
    }
    auto freshIdx = std::make_shared<textwindow::PagedTextIndex>();
    if (freshIdx->buildIndex(path, encOverride, nullptr, &err)) {
        freshIdx->resetOpenCount();
        patch->reset(freshIdx, freshSnap);
        pane->setSource(freshIdx);
        pane->setPatchLayer(patch);
    } else {
        patch->clear();
        pane->clearSource();
    }
    updateBannerSummary();
    emit dirtyChanged(hasUnsavedChanges());
    emit sideSaved(rightSide);
    if (statusOut) {
        *statusOut = rightSide
            ? i18n::tr("右侧超大文本已流式原子保存（保持原编码与换行符，按 F5 可重新比较）。")
            : i18n::tr("左侧超大文本已流式原子保存（保持原编码与换行符，按 F5 可重新比较）。");
    }
    return true;
}

void TextVirtualCoordinator::saveSideAsync(bool rightSide)
{
    const auto patch = rightSide ? rightPatch_ : leftPatch_;
    const QString path = rightSide ? rightPath_ : leftPath_;
    const QString encOverride = rightSide ? rightEncodingOverride_ : leftEncodingOverride_;
    if (!active_ || !indexReady_ || isSaving() || !patch || !patch->isOpen() || path.isEmpty()) {
        emit statusMessage(i18n::tr("超大文本分页索引未就绪或正在保存，请稍候。")); return;
    }
    if (!patch->isDirty()) { emit statusMessage(i18n::tr("当前侧没有未保存的补丁修改。")); return; }
    cancelStreamingFind();
    const quint64 gen = ++saveGen_;
    emit statusMessage(rightSide ? i18n::tr("正在后台流式原子保存右侧超大文本...") : i18n::tr("正在后台流式原子保存左侧超大文本..."));
    struct SaveOut { atomicwriter::FileSnapshot snap; std::shared_ptr<textwindow::PagedTextIndex> freshIdx; QString err; bool writeOk = false; };
    auto box = std::make_shared<SaveOut>();
    QPointer<TextVirtualCoordinator> self(this);
    saveHost_->start(
        [patch, path, encOverride, box](const std::atomic_bool& canceled, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            box->writeOk = patch->writeAtomically(path, &box->snap, &box->err);
            out.ok = box->writeOk;
            if (!box->writeOk) { out.error = box->err; return out; }
            auto idx = std::make_shared<textwindow::PagedTextIndex>();
            if (idx->buildIndex(path, encOverride, &canceled, &box->err)) { idx->resetOpenCount(); box->freshIdx = std::move(idx); }
            return out;
        },
        [self, gen, rightSide, patch, box](const comparetask::AsyncTaskOutcome&) {
            if (!self || gen != self->saveGen_ || !self->active_) return;
            VirtualTextPane* pane = rightSide ? self->rightPane_ : self->leftPane_;
            if (!box->writeOk) { emit self->statusMessage(i18n::tr("流式原子保存失败：") + box->err); emit self->saveFailed(rightSide, box->err); return; }
            if (box->freshIdx) { patch->reset(box->freshIdx, box->snap); pane->setSource(box->freshIdx); pane->setPatchLayer(patch); }
            else { patch->clear(); pane->clearSource(); }
            self->updateBannerSummary();
            emit self->dirtyChanged(self->hasUnsavedChanges());
            emit self->sideSaved(rightSide);
            emit self->statusMessage(rightSide ? i18n::tr("右侧超大文本已流式原子保存（保持原编码与换行符，按 F5 可重新比较）。")
                                               : i18n::tr("左侧超大文本已流式原子保存（保持原编码与换行符，按 F5 可重新比较）。"));
        });
}

void TextVirtualCoordinator::scrollToByteOffset(quint64 byteOffset)
{
    if (!active_ || !indexReady_) return;
    syncingScroll_ = true;
    leftPane_->scrollToByteOffset(byteOffset, true);
    rightPane_->scrollToByteOffset(byteOffset, true);
    syncingScroll_ = false;
    emitViewportMetrics();
}

void TextVirtualCoordinator::cancelStreamingFind()
{
    ++findGen_;
    if (findHost_) {
        findHost_->cancelAndDetach();
    }
}

void TextVirtualCoordinator::runStreamingFind(TextFindBar* findBar, bool backwards)
{
    if (!active_ || !findBar) return;
    const QString needle = findBar->needle();
    if (needle.isEmpty()) {
        findBar->clearStatus();
        leftPane_->clearSearchHighlight();
        rightPane_->clearSearchHighlight();
        return;
    }
    if (!indexReady_) {
        findBar->setStatusText(i18n::tr("分页索引构建中，请稍候..."));
        return;
    }

    cancelStreamingFind();

    textwindow::PagedFindOptions opts;
    opts.needle = needle;
    opts.caseSensitive = findBar->caseSensitive();
    opts.wholeWord = findBar->wholeWord();
    opts.useRegex = findBar->useRegex();
    opts.backwards = backwards;

    const auto makeSide = [&](bool right, bool fromCurrentCursor) -> StreamingFindSide {
        VirtualTextPane* pane = right ? rightPane_ : leftPane_;
        const auto src = pane->source();
        StreamingFindSide s;
        s.rightSide = right;
        if (!src || !src->isOpen()) return s;
        s.path = src->filePath();
        s.encoding = src->encoding();
        s.bomBytes = src->bomBytes();
        s.fileSize = src->fileSize();
        s.checkpoints = src->checkpoints();
        s.totalLines = src->totalLines();
        if (fromCurrentCursor) {
            s.startLine0 = pane->cursorLine();
            s.startCol = backwards ? pane->cursorCol() : (pane->cursorCol() + (pane->hasSearchHighlight() ? 1 : 0));
            if (pane->hasSearchHighlight() && pane->searchHighlightLine() == s.startLine0) {
                s.startCol = backwards ? pane->searchHighlightCol()
                                       : (pane->searchHighlightCol() + pane->searchHighlightLen());
            }
        } else {
            s.startLine0 = backwards && s.totalLines > 0 ? (s.totalLines - 1) : 0;
            s.startCol = backwards ? INT_MAX : 0;
        }
        return s;
    };

    QVector<StreamingFindSide> sides;
    const auto scope = findBar->scope();
    if (scope == TextFindBar::Scope::LeftOnly) {
        sides.append(makeSide(false, true));
    } else if (scope == TextFindBar::Scope::RightOnly) {
        sides.append(makeSide(true, true));
    } else if (scope == TextFindBar::Scope::BothPanes) {
        sides.append(makeSide(lastFocusedRight_, true));
        sides.append(makeSide(!lastFocusedRight_, false));
    } else {
        sides.append(makeSide(lastFocusedRight_, true));
    }

    findBar->setStatusText(i18n::tr("正在流式查找..."));
    const quint64 gen = ++findGen_;
    auto outBox = std::make_shared<StreamingFindOutcome>();
    QPointer<TextVirtualCoordinator> self(this);
    QPointer<TextFindBar> barPtr(findBar);

    const bool findStarted = findHost_->start(
        [sides, opts, outBox](const std::atomic_bool& canceled,
                              const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            for (const StreamingFindSide& s : sides) {
                if (canceled.load(std::memory_order_acquire)) {
                    out.canceled = true;
                    return out;
                }
                if (s.path.isEmpty() || s.totalLines == 0) continue;
                const textwindow::PagedFindMatch m = textwindow::PagedTextIndex::findStreaming(
                    s.path, s.encoding, s.bomBytes, s.fileSize, s.checkpoints, s.totalLines,
                    s.startLine0, s.startCol, opts, canceled);
                if (m.canceled) {
                    out.canceled = true;
                    return out;
                }
                if (!m.error.isEmpty()) {
                    outBox->match = m;
                    out.ok = true;
                    return out;
                }
                if (m.found) {
                    outBox->rightSide = s.rightSide;
                    outBox->match = m;
                    out.ok = true;
                    return out;
                }
            }
            out.ok = true;
            return out;
        },
        [self, gen, barPtr, outBox](const comparetask::AsyncTaskOutcome& outcome) {
            if (!self || !self->active_ || gen != self->findGen_ || outcome.canceled) {
                return;
            }
            const auto& m = outBox->match;
            if (!m.error.isEmpty()) {
                if (barPtr) barPtr->setStatusText(m.error);
                return;
            }
            if (!m.found) {
                self->leftPane_->clearSearchHighlight();
                self->rightPane_->clearSearchHighlight();
                if (barPtr) barPtr->setStatusText(i18n::tr("未找到匹配项"));
                return;
            }
            VirtualTextPane* hitPane = outBox->rightSide ? self->rightPane_ : self->leftPane_;
            VirtualTextPane* peerPane = outBox->rightSide ? self->leftPane_ : self->rightPane_;
            self->lastFocusedRight_ = outBox->rightSide;
            peerPane->clearSearchHighlight();
            hitPane->setSearchHighlight(m.lineIndex0, m.column, m.length);
            self->emitViewportMetrics();
            if (barPtr) {
                const QString sideLabel = outBox->rightSide ? i18n::tr("右 ") : i18n::tr("左 ");
                const QString wrapSuffix = m.wrapped ? i18n::tr("（已绕回）") : QString();
                barPtr->setStatusText(
                    i18n::tr("已定位 · %1第 %2 行%3").arg(sideLabel).arg(m.lineIndex0 + 1).arg(wrapSuffix));
            }
        });
    if (!findStarted) {
        findBar->setStatusText(i18n::tr("流式查找任务忙，请稍后重试。"));
    }
}

void TextVirtualCoordinator::goToLinePrompt(QWidget* parent, QString* statusOut)
{
    if (!active_ || !indexReady_) {
        if (statusOut) *statusOut = i18n::tr("分页索引尚未就绪，请稍候再试。");
        return;
    }
    VirtualTextPane* activePane = lastFocusedRight_ ? rightPane_ : leftPane_;
    const quint64 totalLines = activePane ? activePane->displayTotalLines() : 0;
    if (totalLines == 0) return;

    bool ok = false;
    const QString input = QInputDialog::getText(
        parent,
        i18n::tr("转到行（超大文本）"),
        i18n::tr("行号（1 – %1）：").arg(totalLines),
        QLineEdit::Normal,
        QString::number(activePane->cursorLine() + 1),
        &ok);
    if (!ok || input.trimmed().isEmpty()) return;
    bool parsed = false;
    const quint64 target1 = input.trimmed().toULongLong(&parsed);
    if (!parsed || target1 == 0 || target1 > totalLines) {
        if (statusOut) *statusOut = i18n::tr("行号超出范围（有效范围：1 – %1）。").arg(totalLines);
        return;
    }
    activePane->scrollToLine(target1 - 1, true);
    if (statusOut) {
        *statusOut = i18n::tr("已跳转到%1第 %2 行。")
                         .arg(lastFocusedRight_ ? i18n::tr("右侧") : i18n::tr("左侧"))
                         .arg(target1);
    }
}

void TextVirtualCoordinator::syncOverviewViewport(DiffOverviewWidget* overview) const
{
    if (!active_ || !indexReady_ || !overview) return;
    overview->setViewport(leftPane_->topByteOffset(), leftPane_->visibleByteSpan());
}

void TextVirtualCoordinator::applyFont(const QFont& monoFont)
{
    if (leftPane_) leftPane_->setFont(monoFont);
    if (rightPane_) rightPane_->setFont(monoFont);
}

void TextVirtualCoordinator::adjustFontSize(int deltaSteps)
{
    if (!leftPane_ || deltaSteps == 0) return;
    QFont f = leftPane_->font();
    const int cur = f.pointSize() > 0 ? f.pointSize() : 10;
    f.setPointSize(qBound(7, cur + deltaSteps, 28));
    applyFont(f);
}

void TextVirtualCoordinator::applyTheme()
{
    if (leftPane_) leftPane_->viewport()->update();
    if (rightPane_) rightPane_->viewport()->update();
}

void TextVirtualCoordinator::focusActivePane()
{
    VirtualTextPane* pane = lastFocusedRight_ ? rightPane_ : leftPane_;
    if (pane) pane->setFocus();
}

void TextVirtualCoordinator::syncPeerVerticalScroll(VirtualTextPane* sourcePane,
                                                    VirtualTextPane* peerPane,
                                                    quint64 firstLine)
{
    if (!sourcePane || !peerPane) return;
    const quint64 srcTotal = sourcePane->displayTotalLines();
    const quint64 dstTotal = peerPane->displayTotalLines();
    if (srcTotal == 0 || dstTotal == 0) return;

    syncingScroll_ = true;
    const quint64 srcVis = static_cast<quint64>(sourcePane->visibleLineCount());
    const quint64 dstVis = static_cast<quint64>(peerPane->visibleLineCount());
    const quint64 srcMax = srcTotal > srcVis ? (srcTotal - srcVis) : 0;
    const quint64 dstMax = dstTotal > dstVis ? (dstTotal - dstVis) : 0;
    quint64 peerLine = firstLine;
    if (srcMax > 0 && dstMax > 0 && srcTotal != dstTotal) {
        peerLine = static_cast<quint64>(
            (static_cast<long double>(firstLine) / static_cast<long double>(srcMax))
            * static_cast<long double>(dstMax));
    }
    peerPane->setFirstVisibleLineExternal((std::min)(peerLine, dstMax));
    syncingScroll_ = false;
}

void TextVirtualCoordinator::emitViewportMetrics()
{
    if (!active_ || !indexReady_ || !leftPane_) return;
    emit overviewViewportChanged(leftPane_->topByteOffset(), leftPane_->visibleByteSpan());
}

void TextVirtualCoordinator::updateBannerSummary()
{
    const auto lSrc = leftPane_->source();
    const auto rSrc = rightPane_->source();
    const quint64 totalBytes = (lSrc ? lSrc->fileSize() : 0) + (rSrc ? rSrc->fileSize() : 0);
    const quint64 lLines = leftPane_->displayTotalLines();
    const quint64 rLines = rightPane_->displayTotalLines();
    const bool lDirty = isSideDirty(false);
    const bool rDirty = isSideDirty(true);
    QString dirtyTag;
    if (lDirty && rDirty) dirtyTag = i18n::tr(" · 左右有未保存采纳补丁");
    else if (lDirty) dirtyTag = i18n::tr(" · 左侧有未保存采纳补丁");
    else if (rDirty) dirtyTag = i18n::tr(" · 右侧有未保存采纳补丁");
    banner_->setText(
        i18n::tr("超大文本分页虚拟编辑视图（合计 %1 · 左 %2 行 / 右 %3 行%4）：恒定低内存滚屏，支持逐块左↔右采纳、Ctrl+Z 撤销、Ctrl+S 流式原子保存与 Ctrl+F 流式查找。")
            .arg(formatutils::formatBytes(totalBytes))
            .arg(lLines)
            .arg(rLines)
            .arg(dirtyTag));
}
