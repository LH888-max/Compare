#include "binarycomparepage.h"
#include "apptheme.h"
#include "binarypatchcontroller.h"
#include "diffoverviewwidget.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "settingsstore.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

constexpr int kBinaryRecompareMs = 350;
constexpr qint64 kBinaryProgressMs = 150;
constexpr quint64 kBinaryRecompareLimit = 4ull * 1024ull * 1024ull;

} // namespace

BinaryComparePage::BinaryComparePage(QWidget* parent, const workflowux::AppMenus& menus)
    : QWidget(parent),
      runner_(new BinaryCompareRunner(this)),
      recompareTimer_(new QTimer(this))
{
    qRegisterMetaType<QVector<bincompare::DifferenceRange> >("QVector<bincompare::DifferenceRange>");
    setObjectName(QStringLiteral("binaryWorkflowPage"));

    binarywidgets::buildControls(this, &ui_);
    binarywidgets::ActionCallbacks cb{
        [this]() { browseLeftFile(); }, [this]() { browseRightFile(); },
        [this]() { startCompare(); }, [this]() { cancelTask(); },
        [this]() { swapSides(); }, [this]() { copyLeftToRight(); },
        [this]() { copyRightToLeft(); }, [this]() { jumpToOffset(); },
        [this]() { showReport(); }, [this]() { exportReport(); },
        [this](bool r) { openFindBar(r); }, [this]() { findNext(); },
        [this]() { findPrevious(); }, [this]() { replaceSearchResult(); },
        [this]() { replaceAllSearch(); }, [this]() { toggleBookmark(); },
        [this]() { previousBookmark(); }, [this]() { nextBookmark(); },
        [this]() { clearBookmarks(); }, [this]() { saveLeftEdits(); },
        [this]() { saveRightEdits(); }, [this]() { insertSelectedByte(); },
        [this]() { deleteSelectedByte(); }, [this]() { undoActiveEdit(); },
        [this]() { redoActiveEdit(); }, [this]() { promptExportBinaryPatch(); },
        [this]() { promptApplyBinaryPatch(); }, [this]() { navigateHistoryBack(); },
        [this]() { navigateHistoryForward(); }, [this](int idx) { showDifference(idx); }
    };
    binarywidgets::buildMenus(this, menus, &ui_, cb);
    binarywidgets::buildLayout(this, &ui_);
    updateBinaryInfo();

    wireControls();
    wireHexViews();
    wireRunner();
    loadHexPreferences();
    applyAutoLineBytes();
    binarywidgets::updateParameterSummary(ui_, autoLineBytes_, effectiveLineBytes());
    applyPreferences();
    workflowux::setTabSequence({ui_.leftFileEdit, ui_.leftFileButton, ui_.rightFileEdit,
                                ui_.rightFileButton, ui_.parameterToggle,
                                ui_.leftHexEdit, ui_.rightHexEdit});
    setRunning(false);
}

BinaryComparePage::~BinaryComparePage()
{
    if (recompareTimer_) recompareTimer_->stop();
    if (runner_) {
        disconnect(runner_, nullptr, this, nullptr);
        runner_->cancelAndWait();
    }
    disconnect(ui_.leftHexEdit, nullptr, this, nullptr);
    disconnect(ui_.rightHexEdit, nullptr, this, nullptr);
}

void BinaryComparePage::wireControls()
{
    connect(ui_.leftFileButton, &QPushButton::clicked, this, &BinaryComparePage::browseLeftFile);
    connect(ui_.rightFileButton, &QPushButton::clicked, this, &BinaryComparePage::browseRightFile);
    const auto discardLoadedBookmarks = [this](const QString&) {
        if (runner_->restoreBookmarks()) {
            runner_->clearBookmarks();
            syncBookmarksToViews();
            setRunning(false);
        }
    };
    connect(ui_.leftFileEdit, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(ui_.rightFileEdit, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(ui_.leftFileEdit, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(ui_.rightFileEdit, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(ui_.lineBytesEdit, &QLineEdit::textEdited, this, [this]() { autoLineBytes_ = false; });
    connect(ui_.lineBytesEdit, &QLineEdit::textChanged, this, [this](const QString& raw) {
        updateBinaryInfo();
        bool ok = false;
        const int val = raw.trimmed().toInt(&ok);
        if (ok && val >= 1 && val <= 256) {
            ui_.leftHexEdit->setLineBytes(val);
            ui_.rightHexEdit->setLineBytes(val);
            if (!restoringState_) settingsstore::writeBinaryBytesPerLine(val);
        }
    });
    const auto updateSummary = [this]() {
        binarywidgets::updateParameterSummary(ui_, autoLineBytes_, effectiveLineBytes());
    };
    const auto notifyInputChange = [this]() {
        if (!restoringState_) emit inputsChanged();
    };
    for (QLineEdit* edit : {ui_.leftFileEdit, ui_.rightFileEdit, ui_.leftStartEdit, ui_.rightStartEdit,
                            ui_.compareLengthEdit, ui_.lineBytesEdit, ui_.blockSizeEdit, ui_.maxDiffEdit}) {
        connect(edit, &QLineEdit::textChanged, this, notifyInputChange);
        connect(edit, &QLineEdit::editingFinished, this, [this]() {
            if (!restoringState_) emit autoSessionRequested();
        });
    }
    for (QLineEdit* edit : {ui_.compareLengthEdit, ui_.lineBytesEdit, ui_.blockSizeEdit, ui_.maxDiffEdit}) {
        connect(edit, &QLineEdit::textChanged, this, updateSummary);
    }
    for (QCheckBox* box : {ui_.showAllDiffCheck, ui_.stopAtMaxCheck}) {
        connect(box, &QCheckBox::toggled, this, notifyInputChange);
        connect(box, &QCheckBox::toggled, this, updateSummary);
        connect(box, &QCheckBox::toggled, this, [this]() {
            if (!restoringState_) emit autoSessionRequested();
        });
    }
    connect(ui_.showAsciiCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (ui_.showAsciiAction && ui_.showAsciiAction->isChecked() != checked) {
            const QSignalBlocker b(ui_.showAsciiAction);
            ui_.showAsciiAction->setChecked(checked);
        }
        ui_.leftHexEdit->setShowAsciiColumn(checked);
        ui_.rightHexEdit->setShowAsciiColumn(checked);
        if (!restoringState_) settingsstore::writeBinaryShowAsciiColumn(checked);
    });
    connect(ui_.leftFileEdit, &QLineEdit::returnPressed, this, [this]() {
        const QFileInfo info(ui_.leftFileEdit->text().trimmed());
        if (info.exists() && info.isFile()) refreshBinary(true);
    });
    connect(ui_.rightFileEdit, &QLineEdit::returnPressed, this, [this]() {
        const QFileInfo info(ui_.rightFileEdit->text().trimmed());
        if (info.exists() && info.isFile()) refreshBinary(true);
    });
    connect(ui_.startButton, &QPushButton::clicked, ui_.startAction, &QAction::trigger);
    connect(ui_.cancelButton, &QPushButton::clicked, ui_.cancelAction, &QAction::trigger);
    connect(ui_.showAllDiffCheck, &QCheckBox::toggled, this, [this](bool checked) {
        ui_.maxDiffEdit->setEnabled(!checked && !busy());
        ui_.stopAtMaxCheck->setEnabled(!checked && !busy());
    });
    recompareTimer_->setSingleShot(true);
    recompareTimer_->setInterval(kBinaryRecompareMs);
    connect(recompareTimer_, &QTimer::timeout, this, &BinaryComparePage::startRecompare);
    BinaryPatchAndExportController::wireSearchAndOverview(
        this, ui_.searchBar, ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit,
        runner_, &synchronizingScroll_,
        [this](int idx) { showDifference(idx); },
        [this](bool backwards) { beginSearch(false, backwards); },
        [this]() { replaceSearchResult(); },
        [this]() { replaceAllSearch(); },
        [this]() { return activeHexView(); });
}

void BinaryComparePage::wireHexViews()
{
    auto zoomPair = [this](int delta) {
        if (delta == 0) {
            hexFontSizeOverride_ = 0;
        } else {
            const int cur = ui_.leftHexEdit->font().pointSize() > 0
                ? ui_.leftHexEdit->font().pointSize() : apptheme::monoFontSize();
            hexFontSizeOverride_ = qBound(8, cur + delta, 24);
        }
        settingsstore::writeBinaryHexFontSize(hexFontSizeOverride_);
        binarywidgets::applyThemeAndFont(&ui_, hexFontSizeOverride_);
    };
    const auto syncEditActions = [this]() {
        const bool isRunning = busy();
        ui_.saveLeftEditsAction->setEnabled(!isRunning && ui_.leftHexEdit->hasEdits());
        ui_.saveRightEditsAction->setEnabled(!isRunning && ui_.rightHexEdit->hasEdits());
        ui_.undoEditAction->setEnabled(!isRunning && (ui_.leftHexEdit->canUndoEdit() || ui_.rightHexEdit->canUndoEdit()));
        ui_.redoEditAction->setEnabled(!isRunning && (ui_.leftHexEdit->canRedoEdit() || ui_.rightHexEdit->canRedoEdit()));
        emit dirtyChanged(hasUnsavedEdits());
    };
    BinaryPatchAndExportController::wireHexViewSync(
        this, ui_.leftHexEdit, ui_.rightHexEdit, ui_.inspectorBar, ui_.diffOverview,
        runner_, &synchronizingScroll_, zoomPair,
        [this]() { binaryContentEdited(); },
        [this]() { copyLeftToRight(); },
        [this]() { copyRightToLeft(); },
        syncEditActions,
        [this]() { ui_.toggleBookmarkAction->setEnabled(!busy()); });
    if (ui_.leftHexEdit->viewport()) ui_.leftHexEdit->viewport()->installEventFilter(this);
}

void BinaryComparePage::wireRunner()
{
    connect(runner_, &BinaryCompareRunner::compareProgress,
            this, &BinaryComparePage::updateCompareProgress);
    connect(runner_, &BinaryCompareRunner::compareFinished,
            this, &BinaryComparePage::handleCompareFinished);
    connect(runner_, &BinaryCompareRunner::searchProgress, this, [this](int cur, int total, const QString& msg) {
        ui_.progressBar->setRange(0, total);
        ui_.progressBar->setValue(cur);
        ui_.statusLabel->setText(msg);
    });
    connect(runner_, &BinaryCompareRunner::searchFinished,
            this, [this](bool ok, bool canceled, bool found, quint64 offset,
                         quint64 scanned, const QString& error, bool repeat, bool backwards) {
        if (!canceled && ok) ui_.progressBar->setValue(ui_.progressBar->maximum());
        if (!canceled && ok && found) {
            const quint64 logicalOffset = offset - runner_->searchBaseOffset();
            showOffset(logicalOffset, runner_->searchTargetLeft(), !runner_->searchTargetLeft(),
                       offset, static_cast<quint64>(runner_->searchPattern().size()));
        }
        QString statusMsg;
        BinaryPatchAndExportController::formatSearchOutcome(
            ui_.searchBar, ok, canceled, found, offset, scanned, error, repeat, backwards, runner_, &statusMsg);
        ui_.statusLabel->setText(statusMsg);
        setRunning(false);
    });
    connect(runner_, &BinaryCompareRunner::replaceProgress, this, [this](int cur, int total, const QString& msg) {
        ui_.progressBar->setRange(0, total);
        ui_.progressBar->setValue(cur);
        ui_.statusLabel->setText(msg);
    });
    connect(runner_, &BinaryCompareRunner::replaceFinished,
            this, [this](bool ok, bool canceled, quint64 replacements,
                         quint64 processed, const QString& error, const QString& sideName) {
        if (!canceled && ok) ui_.progressBar->setValue(ui_.progressBar->maximum());
        QString statusMsg;
        BinaryPatchAndExportController::formatReplaceOutcome(
            ok, canceled, replacements, processed, error, sideName, &recompareAfterReplace_, &statusMsg);
        ui_.statusLabel->setText(statusMsg);
        setRunning(false);
        if (recompareAfterReplace_) {
            recompareAfterReplace_ = false;
            startCompare();
        }
    });
    connect(runner_, &BinaryCompareRunner::patchExportFinished,
            this, [this](bool ok, bool canceled, const QString& outPath,
                         int chunks, quint64 changedBytes, const QString& error) {
        ui_.progressBar->setRange(0, 1000);
        ui_.progressBar->setValue(1000);
        setRunning(false);
        if (canceled) {
            setStatusMessage(text("导出二进制补丁已取消。"));
        } else if (!ok) {
            QMessageBox::warning(this, text("导出二进制补丁失败"), error);
            setStatusMessage(error);
        } else {
            setStatusMessage(text("已导出二进制补丁（%1 个字节段，共 %2 字节）：%3")
                                 .arg(chunks).arg(changedBytes).arg(QDir::toNativeSeparators(outPath)));
        }
    });
    connect(runner_, &BinaryCompareRunner::busyChanged, this, &BinaryComparePage::busyChanged);
}

void BinaryComparePage::loadHexPreferences()
{
    const settingsstore::BinaryHexPreferences prefs = settingsstore::readBinaryHexPreferences();
    hexFontSizeOverride_ = prefs.fontSize;
    restoringState_ = true;
    ui_.lineBytesEdit->setText(QString::number(prefs.bytesPerLine));
    ui_.showAsciiCheck->setChecked(prefs.showAsciiColumn);
    if (ui_.showAsciiAction) ui_.showAsciiAction->setChecked(prefs.showAsciiColumn);
    autoLineBytes_ = (prefs.bytesPerLine == 16);
    ui_.leftHexEdit->setLineBytes(prefs.bytesPerLine);
    ui_.rightHexEdit->setLineBytes(prefs.bytesPerLine);
    ui_.leftHexEdit->setShowAsciiColumn(prefs.showAsciiColumn);
    ui_.rightHexEdit->setShowAsciiColumn(prefs.showAsciiColumn);
    restoringState_ = false;
    binarywidgets::applyThemeAndFont(&ui_, hexFontSizeOverride_);
}

void BinaryComparePage::applyPreferences()
{
    binarywidgets::applyThemeAndFont(&ui_, hexFontSizeOverride_);
    workflowux::refreshCustomShortcuts(this);
}

void BinaryComparePage::applyAutoLineBytes()
{
    if (!autoLineBytes_ || !ui_.leftHexEdit || !ui_.rightHexEdit) return;
    const int rec = binarywidgets::recommendedLineBytes(ui_.leftHexEdit, ui_.showAsciiCheck && ui_.showAsciiCheck->isChecked());
    if (ui_.leftHexEdit->bytesPerLine() != rec || ui_.rightHexEdit->bytesPerLine() != rec) {
        ui_.leftHexEdit->setLineBytes(rec);
        ui_.rightHexEdit->setLineBytes(rec);
        updateBinaryInfo();
        binarywidgets::updateParameterSummary(ui_, autoLineBytes_, rec);
    }
}

int BinaryComparePage::effectiveLineBytes() const
{
    if (autoLineBytes_) {
        return binarywidgets::recommendedLineBytes(ui_.leftHexEdit, ui_.showAsciiCheck && ui_.showAsciiCheck->isChecked());
    }
    bool ok = false;
    const int val = ui_.lineBytesEdit->text().trimmed().toInt(&ok);
    return (ok && val >= 1 && val <= 256) ? val : 16;
}

void BinaryComparePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    applyAutoLineBytes();
}

bool BinaryComparePage::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::Resize && ui_.leftHexEdit && watched == ui_.leftHexEdit->viewport()) {
        applyAutoLineBytes();
    }
    return QWidget::eventFilter(watched, event);
}

void BinaryComparePage::updateBinaryInfo()
{
    binarywidgets::updateBinaryInfo(ui_, effectiveLineBytes());
}

void BinaryComparePage::refreshBinary(bool autoCompare)
{
    if (busy()) return;
    runner_->clearResult();
    ui_.diffOverview->clearDifferences();
    ui_.differencesOnlyAction->setChecked(false);
    ui_.differencesOnlyAction->setEnabled(false);
    ui_.progressBar->setValue(0);
    binarywidgets::updateProgressLabels(ui_, runner_->lastReportStatus(), runner_->lastOptions(),
                                        runner_->lastSizeA(), runner_->lastSizeB(),
                                        runner_->lastMaxDifferencesReached(), runner_->elapsedMs(), 0, 0, 0);
    bool shouldStart = false;
    QString statusMsg;
    BinaryPatchAndExportController::applyBinaryRefresh(
        ui_.leftHexEdit, ui_.rightHexEdit, ui_.inspectorBar, ui_.diffOverview,
        ui_.leftFileEdit->text().trimmed(), ui_.rightFileEdit->text().trimmed(),
        ui_.leftStartEdit->text().trimmed().toULongLong(),
        ui_.rightStartEdit->text().trimmed().toULongLong(),
        ui_.compareLengthEdit->text().trimmed().toULongLong(),
        effectiveLineBytes(), autoCompare, &statusMsg, &shouldStart);
    if (shouldStart) { startCompare(); return; }
    ui_.statusLabel->setText(statusMsg);
    setRunning(false);
    emit autoSessionRequested();
}

void BinaryComparePage::startCompare()
{
    if (busy()) {
        QMessageBox::warning(this, text("任务正在运行"), text("请等待当前比对或搜索任务结束。"));
        return;
    }
    const bool pending = recompareTimer_->isActive();
    recompareTimer_->stop();
    auto restoreTimer = [this, pending]() { if (pending) recompareTimer_->start(); };
    const QString pathA = ui_.leftFileEdit->text().trimmed();
    const QString pathB = ui_.rightFileEdit->text().trimmed();
    if (!BinaryPatchAndExportController::validateManualCompare(this, hasUnsavedEdits(), pathA, pathB)) {
        restoreTimer();
        return;
    }
    bincompare::CompareOptions options;
    QString error;
    if (!binarywidgets::buildCompareOptions(ui_, &options, &error)) {
        QMessageBox::warning(this, text("参数无效"), error);
        restoreTimer();
        return;
    }
    const QFileInfo infoA(pathA), infoB(pathB);
    recompareTimer_->stop();
    runner_->resetDynamicTempDir();
    ui_.diffOverview->clearDifferences();
    ui_.diffOverview->clearBookmarks();
    ui_.differencesOnlyAction->setChecked(false);
    ui_.differencesOnlyAction->setEnabled(false);
    if (!runner_->restoreBookmarks()) runner_->clearBookmarks();
    runner_->setRestoreBookmarks(false);
    syncBookmarksToViews();
    ui_.leftHexEdit->setFiles(pathA, pathB, options.startOffsetA, options.startOffsetB, options.compareLength);
    ui_.rightHexEdit->setFiles(pathB, pathA, options.startOffsetB, options.startOffsetA, options.compareLength);
    ui_.leftHexEdit->setLineBytes(effectiveLineBytes());
    ui_.rightHexEdit->setLineBytes(effectiveLineBytes());
    ui_.diffOverview->setViewport(0, ui_.leftHexEdit->visibleByteCount());
    ui_.progressBar->setValue(0);
    ui_.progressBar->setFormat(text("比较中 %p%"));
    ui_.progressBar->setToolTip(ui_.progressBar->format());
    ui_.statusLabel->setText(text("正在比较文件，请勿关闭窗口"));
    workflowux::setRetryState(ui_.startButton, text("重新比较"), false);
    emit autoSessionRequested();

    BinaryCompareRunner::CompareLaunchParams params;
    params.pathA = pathA;
    params.pathB = pathB;
    params.options = options;
    params.modifiedA = infoA.lastModified();
    params.modifiedB = infoB.lastModified();
    params.sizeA = static_cast<quint64>(infoA.size());
    params.sizeB = static_cast<quint64>(infoB.size());
    runner_->startCompareTask(std::move(params));
    binarywidgets::updateProgressLabels(ui_, binaryreport::Running, options, params.sizeA, params.sizeB, false, 0, 0, 0, 0);
    setRunning(true);
}

void BinaryComparePage::invalidateEdit()
{
    const quint64 leftOffset = ui_.leftHexEdit->firstOffset();
    const quint64 rightOffset = ui_.rightHexEdit->firstOffset();
    runner_->invalidateForEdit();
    ui_.diffOverview->clearDifferences();
    ui_.differencesOnlyAction->setChecked(false);
    ui_.leftHexEdit->clearAlignmentRanges();
    ui_.rightHexEdit->clearAlignmentRanges();
    updateHexDiffs();
    ui_.leftHexEdit->setFirstOffset(leftOffset);
    ui_.rightHexEdit->setFirstOffset(rightOffset);
    ui_.leftHexEdit->setCurrentRange(0, 0);
    ui_.rightHexEdit->setCurrentRange(0, 0);
    ui_.progressBar->setValue(0);
    ui_.comparedLabel->setText(text("-"));
    ui_.speedLabel->setText(text("-"));
    ui_.diffCountLabel->setText(text("0"));
    ui_.elapsedLabel->setText(text("0 s"));
    setRunning(false);
}

void BinaryComparePage::binaryContentEdited()
{
    if (busy()) return;
    recompareTimer_->stop();
    invalidateEdit();
    if (ui_.leftFileEdit->text().trimmed() != runner_->lastLeftPath()
        || ui_.rightFileEdit->text().trimmed() != runner_->lastRightPath()) {
        ui_.statusLabel->setText(text("字节已修改，旧差异已失效；文件路径也已改变，请先保存修改，再按 F5 使用当前路径重新比较。"));
        return;
    }
    const quint64 leftSize = ui_.leftHexEdit->logicalFileSize();
    const quint64 rightSize = ui_.rightHexEdit->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit || rightSize > kBinaryRecompareLimit - leftSize) {
        ui_.statusLabel->setText(text("字节已修改，旧差异已失效；左右未保存内容合计超过 4 MiB，不自动重比。请先保存修改，再按 F5 重新比较。"));
        return;
    }
    ui_.statusLabel->setText(text("字节已修改，旧差异已失效；将在停止输入 350 ms 后动态重新比较未保存内容…"));
    recompareTimer_->start();
}

void BinaryComparePage::startRecompare()
{
    if (!runner_->binaryResultStale() || busy()) return;
    bincompare::CompareOptions options;
    QString error;
    if (!binarywidgets::buildCompareOptions(ui_, &options, &error)) {
        ui_.statusLabel->setText(text("无法动态重比：") + error);
        return;
    }
    BinaryCompareRunner::CompareLaunchParams params;
    if (!BinaryPatchAndExportController::prepareDynamicRecompare(
            ui_.leftFileEdit->text().trimmed(), ui_.rightFileEdit->text().trimmed(),
            runner_, ui_.leftHexEdit, ui_.rightHexEdit, kBinaryRecompareLimit,
            options, &params, &error)) {
        ui_.statusLabel->setText(error);
        return;
    }
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(params.usesEdits ? text("正在动态重新比较当前未保存的二进制内容…")
                                              : text("正在动态恢复原文件的二进制比较结果…"));
    workflowux::setRetryState(ui_.startButton, text("重新比较"), false);
    const quint64 leftSize = params.sizeA, rightSize = params.sizeB;
    runner_->startCompareTask(std::move(params));
    binarywidgets::updateProgressLabels(ui_, binaryreport::Running, options, leftSize, rightSize, false, 0, 0, 0, 0);
    setRunning(true);
}

void BinaryComparePage::cancelTask()
{
    bool isSearch = false;
    bool isReplace = false;
    if (!busy()) return;
    runner_->cancelActiveTask(&isSearch, &isReplace);
    ui_.cancelAction->setEnabled(false);
    const QString cancelText = isReplace ? text("正在取消全部替换...")
        : (isSearch ? text("正在取消搜索...") : text("正在取消比对..."));
    ui_.progressBar->setFormat(cancelText + text(" %p%"));
    ui_.progressBar->setToolTip(cancelText + text("。已比对 ") + ui_.comparedLabel->text()
                                + text("，耗时 ") + ui_.elapsedLabel->text());
    ui_.statusLabel->setText(cancelText);
}

void BinaryComparePage::swapSides()
{
    if (busy()) return;
    if (hasUnsavedEdits()
        && QMessageBox::question(this, text("放弃未保存字节修改"),
                                 text("当前二进制视图包含未保存的字节修改，互换文件将丢失这些修改。是否继续？"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = ui_.leftFileEdit->text();
    ui_.leftFileEdit->setText(ui_.rightFileEdit->text());
    ui_.rightFileEdit->setText(path);
    const QString start = ui_.leftStartEdit->text();
    ui_.leftStartEdit->setText(ui_.rightStartEdit->text());
    ui_.rightStartEdit->setText(start);
    runner_->clearResult();
    runner_->resetSearch();
    runner_->clearBookmarks();
    runner_->clearCurrentLogicalOffset();
    ui_.diffOverview->clearDifferences();
    ui_.leftHexEdit->clearView();
    ui_.rightHexEdit->clearView();
    ui_.differencesOnlyAction->setChecked(false);
    ui_.differencesOnlyAction->setEnabled(false);
    syncBookmarksToViews();
    ui_.statusLabel->setText(text("左右文件及起始位置已互换。"));
    setRunning(false);
    emit autoSessionRequested();
    if (!ui_.leftFileEdit->text().trimmed().isEmpty() && !ui_.rightFileEdit->text().trimmed().isEmpty()) {
        startCompare();
    }
}

void BinaryComparePage::updateCompareProgress(quint64 totalBytes, quint64 bytesCompared, quint64 differencesFound)
{
    runner_->setLastCounts(totalBytes, bytesCompared);
    const qint64 elapsedMs = runner_->elapsedMs();
    const bool first = runner_->lastProgressMs() < 0 && bytesCompared > 0;
    const bool done = totalBytes > 0 && bytesCompared >= totalBytes;
    if (!first && !done && runner_->lastProgressMs() >= 0 && elapsedMs - runner_->lastProgressMs() < kBinaryProgressMs) {
        return;
    }
    runner_->setLastProgressMs(elapsedMs);
    binarywidgets::updateProgressLabels(ui_, runner_->lastReportStatus(), runner_->lastOptions(),
                                        runner_->lastSizeA(), runner_->lastSizeB(),
                                        runner_->lastMaxDifferencesReached(), elapsedMs,
                                        totalBytes, bytesCompared, differencesFound);
    ui_.statusLabel->setText(text("正在比较文件，请勿关闭窗口"));
    ui_.statusLabel->setToolTip(ui_.progressBar->toolTip());
}

void BinaryComparePage::handleCompareFinished(int status, quint64 totalBytes, quint64 bytesCompared,
                                              bool equal, bool sizeDifferent, bool maxDifferencesReached,
                                              const QString& error, bool isDynamic, bool usesEdits)
{
    const auto st = static_cast<binaryreport::Status>(status);
    if (st == binaryreport::Canceled) {
        updateHexDiffs();
        updateDifferenceOverview(totalBytes);
        syncBookmarksToViews();
        binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                            false, runner_->elapsedMs(), totalBytes, bytesCompared,
                                            static_cast<quint64>(runner_->differences().size()));
        ui_.statusLabel->setText(isDynamic ? text("动态重比已取消；旧差异仍然失效，请继续编辑或保存后按 F5 重新比较。")
                                           : text("已取消比对，当前列表保留已找到的差异段。"));
        setRunning(false);
        return;
    }
    if (st == binaryreport::Failed) {
        updateHexDiffs();
        updateDifferenceOverview(totalBytes);
        syncBookmarksToViews();
        binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                            false, runner_->elapsedMs(), totalBytes, bytesCompared,
                                            static_cast<quint64>(runner_->differences().size()));
        ui_.statusLabel->setText(isDynamic ? text("动态重比失败，旧差异仍然失效：") + error : text("比对失败：") + error);
        workflowux::setRetryState(ui_.startButton, text("重新比较"), true);
        setRunning(false);
        return;
    }
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    syncBookmarksToViews();
    const QString msg = BinaryPatchAndExportController::formatCompareFinishedMessage(
        equal, sizeDifferent, maxDifferencesReached, runner_->differences().size(),
        runner_->lastOptions().stopAfterMaxDifferences, isDynamic, usesEdits);
    ui_.statusLabel->setText(msg);
    binarywidgets::updateProgressLabels(ui_, st, runner_->lastOptions(), runner_->lastSizeA(), runner_->lastSizeB(),
                                        maxDifferencesReached, runner_->elapsedMs(), totalBytes, bytesCompared,
                                        static_cast<quint64>(runner_->differences().size()));
    setRunning(false);
    if (!runner_->differences().isEmpty() && !isDynamic) {
        showDifference(0);
        const auto& firstDiff = runner_->differences().first();
        const quint64 logicalA = firstDiff.offsetA >= runner_->lastOptions().startOffsetA
            ? firstDiff.offsetA - runner_->lastOptions().startOffsetA : 0;
        const quint64 logicalB = firstDiff.offsetB >= runner_->lastOptions().startOffsetB
            ? firstDiff.offsetB - runner_->lastOptions().startOffsetB : 0;
        if (logicalA < ui_.leftHexEdit->availableLogicalBytes()) {
            const QSignalBlocker blockRight(ui_.rightHexEdit);
            if (logicalB < ui_.rightHexEdit->availableLogicalBytes()) ui_.rightHexEdit->selectLogicalOffset(logicalB);
            ui_.leftHexEdit->selectLogicalOffset(logicalA);
            ui_.inspectorBar->updateFromView(ui_.leftHexEdit, false);
        }
    } else if (!isDynamic && ui_.leftHexEdit->hasLoadedFile() && ui_.leftHexEdit->availableLogicalBytes() > 0) {
        const QSignalBlocker blockRight(ui_.rightHexEdit);
        if (ui_.rightHexEdit->hasLoadedFile() && ui_.rightHexEdit->availableLogicalBytes() > 0) ui_.rightHexEdit->selectLogicalOffset(0);
        ui_.leftHexEdit->selectLogicalOffset(0);
        ui_.inspectorBar->updateFromView(ui_.leftHexEdit, false);
    }
    if (isDynamic) ui_.statusLabel->setText(msg);
}

void BinaryComparePage::compareCompleted(quint64 totalBytes, quint64 bytesCompared, bool equal,
                                         bool sizeDifferent, bool maxDifferencesReached,
                                         const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    const int st = equal ? binaryreport::CompletedEqual
        : (maxDifferencesReached && runner_->lastOptions().stopAfterMaxDifferences ? binaryreport::StoppedAtLimit : binaryreport::CompletedDifferent);
    handleCompareFinished(st, totalBytes, bytesCompared, equal, sizeDifferent, maxDifferencesReached, QString(), false, false);
}

void BinaryComparePage::compareCanceled(quint64 totalBytes, quint64 bytesCompared,
                                        const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    handleCompareFinished(binaryreport::Canceled, totalBytes, bytesCompared, false, false, false, QString(), false, false);
}

void BinaryComparePage::compareFailed(const QString& error, quint64 totalBytes, quint64 bytesCompared,
                                      const QVector<bincompare::DifferenceRange>& differences)
{
    Q_UNUSED(differences);
    handleCompareFinished(binaryreport::Failed, totalBytes, bytesCompared, false, false, false, error, false, false);
}

void BinaryComparePage::setRunning(bool running)
{
    binarywidgets::applyRunningState(&ui_, runner_, running, hasUnsavedEdits());
    emit busyChanged();
}

void BinaryComparePage::syncPatchAndNavActions(bool running)
{
    const bool hasBoth = !leftPath().isEmpty() && !rightPath().isEmpty();
    const bool hasAny = !leftPath().isEmpty() || !rightPath().isEmpty();
    if (ui_.exportPatchAction) ui_.exportPatchAction->setEnabled(!running && hasBoth && !hasUnsavedEdits());
    if (ui_.applyPatchAction) ui_.applyPatchAction->setEnabled(!running && hasAny && !hasUnsavedEdits());
    updateNavHistoryActions(running);
}

void BinaryComparePage::updateNavHistoryActions(bool running)
{
    if (ui_.navBackAction) ui_.navBackAction->setEnabled(!running && runner_->canNavigateBack());
    if (ui_.navForwardAction) ui_.navForwardAction->setEnabled(!running && runner_->canNavigateForward());
}

void BinaryComparePage::showDifference(int index)
{
    if (index < 0 || index >= runner_->differences().size()) return;
    ui_.diffOverview->setSelectedIndex(index);
    showBytes(runner_->differences().at(index));
}

void BinaryComparePage::updateDifferenceOverview(quint64 totalBytes)
{
    ui_.diffOverview->setDifferences(runner_->differences(), runner_->lastOptions(), totalBytes);
    if (!runner_->overviewBins().isEmpty()) {
        ui_.diffOverview->setOverviewBins(runner_->overviewBins(), totalBytes);
    }
}

void BinaryComparePage::updateHexDiffs()
{
    BinaryPatchAndExportController::updateDiffOverviewAndHexRanges(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, ui_.differencesOnlyAction, runner_);
}

void BinaryComparePage::showBytes(const bincompare::DifferenceRange& range)
{
    const QString status = BinaryPatchAndExportController::applyShowBytes(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_, &synchronizingScroll_,
        effectiveLineBytes(), range);
    updateNavHistoryActions(busy());
    ui_.statusLabel->setText(status);
}

void BinaryComparePage::showOffset(quint64 logicalOffset, bool highlightLeft, bool highlightRight,
                                   quint64 highlightOffset, quint64 highlightLength, quint64 currentLength)
{
    BinaryPatchAndExportController::applyShowOffset(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_, &synchronizingScroll_,
        effectiveLineBytes(), logicalOffset, highlightLeft, highlightRight,
        highlightOffset, highlightLength, currentLength);
    updateNavHistoryActions(busy());
}

void BinaryComparePage::jumpToOffset()
{
    quint64 logicalOffset = 0;
    if (!BinaryPatchAndExportController::promptJumpToOffset(
            this, runner_, ui_.leftHexEdit, ui_.rightHexEdit,
            ui_.diffOverview->selectedIndex(), &logicalOffset)) {
        return;
    }
    showOffset(logicalOffset);
    ui_.statusLabel->setText(text("已跳转到逻辑偏移 ") + BinaryCompareRunner::formatHexOffset(logicalOffset));
}

void BinaryComparePage::syncBookmarksToViews()
{
    BinaryPatchAndExportController::syncBookmarksToViews(
        ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_);
}

void BinaryComparePage::toggleBookmark()
{
    QString status;
    if (!BinaryPatchAndExportController::toggleBookmarkAtActiveSelection(
            activeHexView(), ui_.leftHexEdit, ui_.rightHexEdit, runner_, &status)) return;
    ui_.statusLabel->setText(status);
    syncBookmarksToViews();
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

void BinaryComparePage::previousBookmark()
{
    QString status;
    if (BinaryPatchAndExportController::jumpToBookmark(
            false, ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            [this](quint64 off) { showOffset(off); }, &status)) {
        ui_.statusLabel->setText(status);
    }
}

void BinaryComparePage::nextBookmark()
{
    QString status;
    if (BinaryPatchAndExportController::jumpToBookmark(
            true, ui_.diffOverview, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            [this](quint64 off) { showOffset(off); }, &status)) {
        ui_.statusLabel->setText(status);
    }
}

void BinaryComparePage::clearBookmarks()
{
    runner_->clearBookmarks();
    syncBookmarksToViews();
    ui_.statusLabel->setText(text("已清空全部书签。"));
    setRunning(false);
    emit inputsChanged();
    emit autoSessionRequested();
}

HexViewWidget* BinaryComparePage::activeHexView() const
{
    if (ui_.rightHexEdit->hasFocus() || ui_.rightHexEdit->viewport()->hasFocus()) return ui_.rightHexEdit;
    if (ui_.leftHexEdit->hasFocus() || ui_.leftHexEdit->viewport()->hasFocus() || ui_.leftHexEdit->hasLoadedFile()) return ui_.leftHexEdit;
    return nullptr;
}

void BinaryComparePage::copyLeftToRight() { copyRangeBetweenSides(true); }
void BinaryComparePage::copyRightToLeft() { copyRangeBetweenSides(false); }

void BinaryComparePage::copyRangeBetweenSides(bool leftToRight)
{
    if (busy()) return;
    QString status;
    BinaryPatchAndExportController::copyRangeBetweenSides(
        this, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
        ui_.diffOverview->selectedIndex(),
        ui_.differencesOnlyAction->isChecked(),
        [this]() { ui_.differencesOnlyAction->setChecked(false); },
        leftToRight, &status);
    if (!status.isEmpty()) ui_.statusLabel->setText(status);
}

void BinaryComparePage::saveLeftEdits() { saveHexEdits(ui_.leftHexEdit, text("左侧")); }
void BinaryComparePage::saveRightEdits() { saveHexEdits(ui_.rightHexEdit, text("右侧")); }

void BinaryComparePage::saveHexEdits(HexViewWidget* view, const QString& sideName)
{
    if (!view || !view->hasEdits() || busy()) return;
    QString error;
    if (!view->saveEdits(&error)) { QMessageBox::critical(this, text("保存失败"), error); return; }
    if (!hasUnsavedEdits()) startCompare();
    else ui_.statusLabel->setText(text("%1字节修改已保存；另一侧仍有未保存修改。 ").arg(sideName));
}

void BinaryComparePage::insertSelectedByte()
{
    HexViewWidget* v = activeHexView();
    if (!v || !v->hasSelection() || busy()) return;
    if (ui_.differencesOnlyAction->isChecked()) ui_.differencesOnlyAction->setChecked(false);
    if (v->insertBytes(v->selectedLogicalOffset(), QByteArray(1, char(0)))) setRunning(false);
}

void BinaryComparePage::deleteSelectedByte()
{
    HexViewWidget* v = activeHexView();
    if (!v || !v->hasSelection() || busy()) return;
    if (ui_.differencesOnlyAction->isChecked()) ui_.differencesOnlyAction->setChecked(false);
    if (v->removeBytes(v->selectionStart(), v->selectionLength())) setRunning(false);
}

void BinaryComparePage::undoActiveEdit()
{
    if (HexViewWidget* v = activeHexView(); v && v->undoEdit()) setRunning(false);
}

void BinaryComparePage::redoActiveEdit()
{
    if (HexViewWidget* v = activeHexView(); v && v->redoEdit()) setRunning(false);
}

void BinaryComparePage::openFindBar(bool showReplace)
{
    if (busy()) return;
    ui_.searchBar->setTargetLeft(activeHexView() != ui_.rightHexEdit);
    ui_.searchBar->open(showReplace);
}

void BinaryComparePage::findNext()
{
    if (runner_->searchPattern().isEmpty() || !runner_->hasSearchResult()) {
        if (!ui_.searchBar->patternText().trimmed().isEmpty()) beginSearch(false, false);
        else openFindBar(false);
        return;
    }
    beginSearch(true, false);
}

void BinaryComparePage::findPrevious()
{
    if (runner_->searchPattern().isEmpty() || !runner_->hasSearchResult()) {
        if (!ui_.searchBar->patternText().trimmed().isEmpty()) beginSearch(false, true);
        else openFindBar(false);
        return;
    }
    beginSearch(true, true);
}

void BinaryComparePage::beginSearch(bool repeat, bool backwards)
{
    if (busy()) return;
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        ui_.searchBar->setStatusMessage(text("请先完成一次比对后再搜索"), true);
        ui_.statusLabel->setText(text("请先完成一次比对，再搜索指定范围。"));
        return;
    }
    BinaryCompareRunner::SearchLaunchParams sp;
    QString statusMsg;
    bool reachedBoundary = false;
    if (!BinaryPatchAndExportController::prepareSearchLaunch(
            ui_.searchBar, ui_.leftHexEdit, ui_.rightHexEdit, runner_,
            repeat, backwards, &sp, &statusMsg, &reachedBoundary)) {
        if (!statusMsg.isEmpty()) ui_.statusLabel->setText(statusMsg);
        if (reachedBoundary) setRunning(false);
        return;
    }
    ui_.progressBar->setValue(0);
    ui_.searchBar->setStatusMessage(text("搜索中..."));
    ui_.statusLabel->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                             + (runner_->searchTargetLeft() ? text("左侧 A：") : text("右侧 B："))
                             + runner_->searchDescription());
    runner_->startSearchTask(sp);
    setRunning(true);
}

void BinaryComparePage::replaceSearchResult()
{
    if (!runner_->hasSearchResult() || runner_->searchPattern().isEmpty() || busy()) return;
    if (BinaryPatchAndExportController::replaceCurrentMatch(
            ui_.searchBar, ui_.leftHexEdit, ui_.rightHexEdit, runner_)) {
        setRunning(false);
    }
}

void BinaryComparePage::replaceAllSearch()
{
    if (!runner_->hasSearchResult() || runner_->searchPattern().isEmpty() || busy()) { openFindBar(true); return; }
    if (hasUnsavedEdits()) { ui_.searchBar->setStatusMessage(text("请先保存或撤销两侧字节修改"), true); return; }
    QByteArray replacement;
    if (!BinaryPatchAndExportController::parseReplaceAllBytes(ui_.searchBar, &replacement)) return;
    const QString sideName = runner_->searchTargetLeft() ? text("左侧 A") : text("右侧 B");
    if (QMessageBox::question(this, text("确认全部替换"),
                              text("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？").arg(sideName),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    ui_.progressBar->setValue(0);
    ui_.statusLabel->setText(text("正在全部替换 ") + sideName + text("..."));
    recompareAfterReplace_ = false;
    runner_->startReplaceAllTask(replacement, sideName);
    setRunning(true);
}

void BinaryComparePage::openPair(const QString& leftPath, const QString& rightPath, bool autoCompare)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(leftPath);
    ui_.rightFileEdit->setText(rightPath);
    ui_.leftStartEdit->setText(QStringLiteral("0"));
    ui_.rightStartEdit->setText(QStringLiteral("0"));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    runner_->clearBookmarks();
    ui_.diffOverview->clearBookmarks();
    refreshBinary(autoCompare);
}

void BinaryComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(rightSide ? QString() : path);
    ui_.rightFileEdit->setText(rightSide ? path : QString());
    ui_.leftStartEdit->setText(QStringLiteral("0"));
    ui_.rightStartEdit->setText(QStringLiteral("0"));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    runner_->clearResult();
    runner_->clearBookmarks();
    ui_.diffOverview->clearDifferences();
    ui_.diffOverview->clearBookmarks();
    if (rightSide) { ui_.leftHexEdit->clearView(); ui_.rightHexEdit->setFiles(path, QString(), 0, 0, 0); }
    else { ui_.leftHexEdit->setFiles(path, QString(), 0, 0, 0); ui_.rightHexEdit->clearView(); }
    setRunning(false);
}

void BinaryComparePage::openAtOffsets(const QString& leftPath, const QString& rightPath, quint64 offsetA, quint64 offsetB)
{
    if (busy()) return;
    ui_.leftFileEdit->setText(leftPath);
    ui_.rightFileEdit->setText(rightPath);
    ui_.leftStartEdit->setText(QString::number(offsetA));
    ui_.rightStartEdit->setText(QString::number(offsetB));
    ui_.compareLengthEdit->setText(QStringLiteral("0"));
    bincompare::CompareOptions opts;
    opts.startOffsetA = offsetA;
    opts.startOffsetB = offsetB;
    runner_->clearResult();
    runner_->setLastEndpoints(leftPath, rightPath, opts);
    runner_->clearBookmarks();
    ui_.diffOverview->clearDifferences();
    ui_.diffOverview->clearBookmarks();
    ui_.leftHexEdit->setFiles(leftPath, rightPath, offsetA, offsetB, 0);
    ui_.rightHexEdit->setFiles(rightPath, leftPath, offsetB, offsetA, 0);
    showOffset(0, false, false, 0, 0, 1);
    ui_.statusLabel->setText(text("已从文本差异跳转到二进制偏移：A %1，B %2")
                                 .arg(BinaryCompareRunner::formatHexOffset(offsetA),
                                      BinaryCompareRunner::formatHexOffset(offsetB)));
    setRunning(false);
    emit autoSessionRequested();
}

QJsonObject BinaryComparePage::sessionState() const
{
    return binarywidgets::buildSessionState(ui_, runner_);
}

bool BinaryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoringState_ = true;
    binarywidgets::restoreSessionState(&ui_, runner_, state, &autoLineBytes_);
    syncBookmarksToViews();
    restoringState_ = false;
    setRunning(false);
    return true;
}

bool BinaryComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("当前任务正在运行，请等待完成或取消后再拖放。"));
    return true;
}

void BinaryComparePage::setDropStatus(const QString& message)
{
    if (ui_.statusLabel) ui_.statusLabel->setText(message);
}

std::optional<bool> BinaryComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(this, globalPos,
                                       {ui_.leftPathPane, ui_.leftFileEdit, ui_.leftHexEdit},
                                       {ui_.rightPathPane, ui_.rightFileEdit, ui_.rightHexEdit});
}

bool BinaryComparePage::handleDropPaths(const QStringList& paths, QWidget* target,
                                        const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    const auto side = BinaryPatchAndExportController::resolveTargetDropSide(
        this, target, position, forcedSide,
        [this](const QPoint& gp) { return dropSide(gp); });
    dropFiles(paths, side);
    return true;
}

void BinaryComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) connect(this, &BinaryComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    if (onBusyChanged) connect(this, &BinaryComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    if (onDirtyChanged) connect(this, &BinaryComparePage::dirtyChanged, receiver, [onDirtyChanged](bool) { onDirtyChanged(); });
}

void BinaryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop() || paths.isEmpty()) return;
    QString newLeft, newRight, status;
    if (!BinaryPatchAndExportController::handleDropFiles(
            this, paths, side, ui_.leftFileEdit->text(), ui_.rightFileEdit->text(),
            ui_.leftHexEdit, ui_.rightHexEdit, &newLeft, &newRight, &status)) {
        if (!status.isEmpty()) setDropStatus(status);
        return;
    }
    if (!newLeft.isEmpty()) ui_.leftFileEdit->setText(newLeft);
    if (!newRight.isEmpty()) ui_.rightFileEdit->setText(newRight);
    refreshBinary(true);
}

void BinaryComparePage::browseLeftFile()
{
    if (ui_.leftHexEdit->hasEdits() && !BinaryPatchAndExportController::confirmDiscardEditsForReplace(this, text("左侧"))) return;
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文件 A"));
    if (!path.isEmpty()) { ui_.leftFileEdit->setText(path); refreshBinary(true); }
}

void BinaryComparePage::browseRightFile()
{
    if (ui_.rightHexEdit->hasEdits() && !BinaryPatchAndExportController::confirmDiscardEditsForReplace(this, text("右侧"))) return;
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文件 B"));
    if (!path.isEmpty()) { ui_.rightFileEdit->setText(path); refreshBinary(true); }
}

bool BinaryComparePage::navigateHistoryBack()
{
    quint64 target = 0;
    if (busy() || !runner_->stepHistoryBack(&target)) return false;
    showOffset(target);
    updateNavHistoryActions(false);
    setStatusMessage(text("已后退到偏移 %1（历史 %2/%3）。")
                         .arg(BinaryCompareRunner::formatHexOffset(target))
                         .arg(runner_->navHistoryIndex() + 1).arg(runner_->navHistorySize()));
    return true;
}

bool BinaryComparePage::navigateHistoryForward()
{
    quint64 target = 0;
    if (busy() || !runner_->stepHistoryForward(&target)) return false;
    showOffset(target);
    updateNavHistoryActions(false);
    setStatusMessage(text("已前进到偏移 %1（历史 %2/%3）。")
                         .arg(BinaryCompareRunner::formatHexOffset(target))
                         .arg(runner_->navHistoryIndex() + 1).arg(runner_->navHistorySize()));
    return true;
}

bool BinaryComparePage::busy() const { return runner_->isBusy(); }
bool BinaryComparePage::hasUnsavedEdits() const { return (ui_.leftHexEdit && ui_.leftHexEdit->hasEdits()) || (ui_.rightHexEdit && ui_.rightHexEdit->hasEdits()); }
bool BinaryComparePage::saveAllEdits() { if (ui_.leftHexEdit->hasEdits()) saveLeftEdits(); if (ui_.rightHexEdit->hasEdits()) saveRightEdits(); return !hasUnsavedEdits(); }
void BinaryComparePage::discardEdits() { recompareTimer_->stop(); ui_.leftHexEdit->clearView(); ui_.rightHexEdit->clearView(); emit dirtyChanged(false); }
bool BinaryComparePage::canRecompare() const { return !busy(); }
void BinaryComparePage::recompare() { startCompare(); }
void BinaryComparePage::setStatusMessage(const QString& msg) { if (ui_.statusLabel) ui_.statusLabel->setText(msg); }
void BinaryComparePage::focusLeftPath() { ui_.leftFileEdit->setFocus(Qt::ShortcutFocusReason); ui_.leftFileEdit->selectAll(); }
QString BinaryComparePage::leftPath() const { return ui_.leftFileEdit->text().trimmed(); }
QString BinaryComparePage::rightPath() const { return ui_.rightFileEdit->text().trimmed(); }
bool BinaryComparePage::canPrint() const { return ui_.viewReportAction && ui_.viewReportAction->isEnabled(); }

bool BinaryComparePage::resolveUnsavedChanges()
{
    if (!hasUnsavedEdits()) return true;
    const int chosen = BinaryPatchAndExportController::promptUnsavedDecision(this);
    if (chosen == QMessageBox::Cancel) return false;
    if (chosen == QMessageBox::Save) return saveAllEdits();
    discardEdits();
    return true;
}

void BinaryComparePage::showReport()
{
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再查看差异报告。"));
        return;
    }
    BinaryPatchAndExportController::showReportDialog(this, runner_->currentReportData(),
                                                     [this](int idx) { showDifference(idx); });
}

void BinaryComparePage::exportReport()
{
    if (runner_->lastLeftPath().isEmpty() || runner_->lastRightPath().isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再导出差异报告。"));
        return;
    }
    QString savedPath;
    if (BinaryPatchAndExportController::promptExportReport(this, runner_->currentReportData(), &savedPath)) {
        ui_.statusLabel->setText(text("差异报告已导出：") + savedPath);
    }
}

void BinaryComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    BinaryPatchAndExportController::printPreview(this, runner_->currentReportData());
}

void BinaryComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
        return;
    }
    QString savedPath;
    if (BinaryPatchAndExportController::promptExportPdf(this, runner_->currentReportData(), &savedPath)) {
        ui_.statusLabel->setText(text("二进制差异 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}

bool BinaryComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前二进制会话暂无可导出的比较结果。");
        return false;
    }
    return BinaryPatchAndExportController::exportPdfReport(runner_->currentReportData(), path, error);
}

bool BinaryComparePage::exportBinaryPatchTo(const QString& patchPath, QString* error) const
{
    return BinaryPatchAndExportController::exportBinaryPatchTo(leftPath(), rightPath(), patchPath, error);
}

bool BinaryComparePage::applyBinaryPatchFile(const QString& patchPath, bool targetRightSide, bool reverse, QString* error)
{
    if (busy()) { if (error) *error = text("当前任务正在运行，请稍后再应用补丁。"); return false; }
    if (hasUnsavedEdits()) { if (error) *error = text("当前存在未保存的十六进制修改，请先保存或放弃后再应用补丁。"); return false; }
    int chunks = 0;
    if (!BinaryPatchAndExportController::applyBinaryPatchFile(targetRightSide ? rightPath() : leftPath(),
                                                              patchPath, reverse, &chunks, error)) return false;
    setStatusMessage(text("已安全应用二进制补丁到%1（%2 个字节段）。")
                         .arg(targetRightSide ? text("右侧文件") : text("左侧文件")).arg(chunks));
    if (!leftPath().isEmpty() && !rightPath().isEmpty()) recompare();
    return true;
}

void BinaryComparePage::promptExportBinaryPatch()
{
    if (busy() || leftPath().isEmpty() || rightPath().isEmpty()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, text("导出二进制补丁"), text("请先保存当前未保存的十六进制修改后再导出补丁。"));
        return;
    }
    const QString suggested = QFileInfo(leftPath()).completeBaseName() + QStringLiteral(".bfcpatch");
    const QString outPath = QFileDialog::getSaveFileName(this, text("导出二进制补丁"), suggested,
                                                         text("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;
    ui_.progressBar->setRange(0, 0);
    setStatusMessage(text("正在后台生成二进制补丁..."));
    runner_->startBuildPatchTask(leftPath(), rightPath(), outPath);
    setRunning(true);
}

void BinaryComparePage::promptApplyBinaryPatch()
{
    if (busy()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, text("应用二进制补丁"), text("请先保存或放弃当前十六进制修改后再应用补丁。"));
        return;
    }
    QString patchPath;
    bool targetRight = false;
    if (!BinaryPatchAndExportController::confirmApplyBinaryPatch(this, leftPath(), rightPath(), &patchPath, &targetRight)) return;
    QString err;
    if (!applyBinaryPatchFile(patchPath, targetRight, false, &err)) {
        QMessageBox::warning(this, text("应用二进制补丁失败"), err);
    }
}
