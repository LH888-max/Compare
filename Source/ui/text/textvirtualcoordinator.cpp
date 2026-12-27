#include "textvirtualcoordinator.h"
#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "formatutils.h"
#include "textfindbar.h"
#include "virtualtextpane.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QPointer>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

inline QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

struct BuiltIndexPair {
    std::shared_ptr<textwindow::PagedTextIndex> left;
    std::shared_ptr<textwindow::PagedTextIndex> right;
    QString error;
};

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
      findHost_(new comparetask::AsyncTaskHost(this))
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
}

TextVirtualCoordinator::~TextVirtualCoordinator()
{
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
    if (indexHost_) {
        indexHost_->cancelAndDetach();
    }

    leftPane_->clearSource();
    rightPane_->clearSource();

    active_ = true;
    indexReady_ = false;
    leftPath_ = leftPath;
    rightPath_ = rightPath;
    differences_ = differences;
    options_ = options;
    pendingDiffRow_ = initialDiffRow;

    const qint64 leftSz = (std::max)(qint64(0), QFileInfo(leftPath).size());
    const qint64 rightSz = (std::max)(qint64(0), QFileInfo(rightPath).size());
    banner_->setText(
        trText("超大文本分页虚拟只读视图（合计 %1，超过 64 MiB 编辑阈值）：正在构建 64 位分页索引，随后即可恒定低内存流畅滚屏、差异跳转、流式查找与选区复制。")
            .arg(formatutils::formatBytes(static_cast<quint64>(leftSz + rightSz))));

    leftPane_->setPlaceholderText(trText("正在构建左侧超大文本 64 位分页索引..."));
    rightPane_->setPlaceholderText(trText("正在构建右侧超大文本 64 位分页索引..."));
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
                return;
            }
            if (!outcome.ok || !box->left || !box->right) {
                const QString msg = !box->error.isEmpty()
                    ? box->error : trText("无法构建超大文本分页索引。");
                self->leftPane_->setPlaceholderText(msg);
                self->rightPane_->setPlaceholderText(msg);
                self->banner_->setText(msg);
                emit self->statusMessage(msg);
                return;
            }

            self->leftPane_->setSource(box->left);
            self->rightPane_->setSource(box->right);
            self->leftPane_->setDifferences(self->differences_, self->options_);
            self->rightPane_->setDifferences(self->differences_, self->options_);
            self->indexReady_ = true;
            self->updateBannerSummary();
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
        const QString msg = trText("超大文本索引任务忙，请稍后重试。");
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
    if (indexHost_) {
        indexHost_->cancelAndDetach();
    }
    active_ = false;
    indexReady_ = false;
    pendingDiffRow_ = -1;
    differences_ = nullptr;
    leftPath_.clear();
    rightPath_.clear();
    if (leftPane_) leftPane_->clearSource();
    if (rightPane_) rightPane_->clearSource();
}

void TextVirtualCoordinator::cancelAndWait()
{
    ++indexGen_;
    ++findGen_;
    if (findHost_) findHost_->cancelAndWait();
    if (indexHost_) indexHost_->cancelAndWait();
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
        leftPane_->scrollToLine(d.lineA - 1, true);
    } else if (d.insertionLineA > 0) {
        leftPane_->scrollToLine(d.insertionLineA - 1, true);
    } else {
        leftPane_->scrollToByteOffset(d.offsetA > 0 ? d.offsetA : d.offsetB, true);
    }
    if (d.lineB > 0) {
        rightPane_->scrollToLine(d.lineB - 1, true);
    } else if (d.insertionLineB > 0) {
        rightPane_->scrollToLine(d.insertionLineB - 1, true);
    } else {
        rightPane_->scrollToByteOffset(d.offsetB > 0 ? d.offsetB : d.offsetA, true);
    }
    syncingScroll_ = false;
    emitViewportMetrics();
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
        findBar->setStatusText(trText("分页索引构建中，请稍候..."));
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

    findBar->setStatusText(trText("正在流式查找..."));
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
                if (barPtr) barPtr->setStatusText(trText("未找到匹配项"));
                return;
            }
            VirtualTextPane* hitPane = outBox->rightSide ? self->rightPane_ : self->leftPane_;
            VirtualTextPane* peerPane = outBox->rightSide ? self->leftPane_ : self->rightPane_;
            self->lastFocusedRight_ = outBox->rightSide;
            peerPane->clearSearchHighlight();
            hitPane->setSearchHighlight(m.lineIndex0, m.column, m.length);
            self->emitViewportMetrics();
            if (barPtr) {
                const QString sideLabel = outBox->rightSide ? trText("右 ") : trText("左 ");
                const QString wrapSuffix = m.wrapped ? trText("（已绕回）") : QString();
                barPtr->setStatusText(
                    trText("已定位 · %1第 %2 行%3").arg(sideLabel).arg(m.lineIndex0 + 1).arg(wrapSuffix));
            }
        });
    if (!findStarted) {
        findBar->setStatusText(trText("流式查找任务忙，请稍后重试。"));
    }
}

void TextVirtualCoordinator::goToLinePrompt(QWidget* parent, QString* statusOut)
{
    if (!active_ || !indexReady_) {
        if (statusOut) *statusOut = trText("分页索引尚未就绪，请稍候再试。");
        return;
    }
    VirtualTextPane* activePane = lastFocusedRight_ ? rightPane_ : leftPane_;
    const auto src = activePane ? activePane->source() : nullptr;
    if (!src || src->totalLines() == 0) return;

    bool ok = false;
    const QString input = QInputDialog::getText(
        parent,
        trText("转到行（超大文本）"),
        trText("行号（1 – %1）：").arg(src->totalLines()),
        QLineEdit::Normal,
        QString::number(activePane->cursorLine() + 1),
        &ok);
    if (!ok || input.trimmed().isEmpty()) return;
    bool parsed = false;
    const quint64 target1 = input.trimmed().toULongLong(&parsed);
    if (!parsed || target1 == 0 || target1 > src->totalLines()) {
        if (statusOut) *statusOut = trText("行号超出范围（有效范围：1 – %1）。").arg(src->totalLines());
        return;
    }
    activePane->scrollToLine(target1 - 1, true);
    if (statusOut) {
        *statusOut = trText("已跳转到%1第 %2 行。")
                         .arg(lastFocusedRight_ ? trText("右侧") : trText("左侧"))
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
    const auto src = sourcePane->source();
    const auto dst = peerPane->source();
    if (!src || !dst || src->totalLines() == 0 || dst->totalLines() == 0) return;

    syncingScroll_ = true;
    const quint64 srcVis = static_cast<quint64>(sourcePane->visibleLineCount());
    const quint64 dstVis = static_cast<quint64>(peerPane->visibleLineCount());
    const quint64 srcMax = src->totalLines() > srcVis ? (src->totalLines() - srcVis) : 0;
    const quint64 dstMax = dst->totalLines() > dstVis ? (dst->totalLines() - dstVis) : 0;
    quint64 peerLine = firstLine;
    if (srcMax > 0 && dstMax > 0 && src->totalLines() != dst->totalLines()) {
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
    const quint64 lLines = lSrc ? lSrc->totalLines() : 0;
    const quint64 rLines = rSrc ? rSrc->totalLines() : 0;
    banner_->setText(
        trText("超大文本分页虚拟只读视图（合计 %1 · 左 %2 行 / 右 %3 行）：恒定低内存流畅滚屏，支持差异跳转、左侧地图条定位、Ctrl+F 流式查找、Ctrl+G 转到行与选区复制。")
            .arg(formatutils::formatBytes(totalBytes))
            .arg(lLines)
            .arg(rLines));
}
