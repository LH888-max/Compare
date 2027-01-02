#include "binarycomparepage.h"
#include "apptheme_tokens.h"
#include "binarypatchcontroller.h"
#include "diffoverviewwidget.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "sessionrulesdialog.h"
#include "settingsstore.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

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

    if (ui_.rulesDialog) {
        ui_.rulesDialog->setApplyHandler([this]() {
            applyAutoLineBytes();
            binarywidgets::updateParameterSummary(ui_, autoLineBytes_, effectiveLineBytes());
            if (!leftPath().isEmpty() && !rightPath().isEmpty() && !busy() && !hasUnsavedEdits()) {
                startCompare();
            }
        });
    }
    wireControls();
    wireHexViews();
    wireRunner();
    loadHexPreferences();
    applyAutoLineBytes();
    binarywidgets::updateParameterSummary(ui_, autoLineBytes_, effectiveLineBytes());
    applyPreferences();
    workflowux::installStandardShortcuts(
        this, ui_.startButton, ui_.cancelButton, nullptr, nullptr,
        [this]() {
            if (ui_.searchBar && ui_.searchBar->isVisible()) {
                ui_.searchBar->hide();
                if (HexViewWidget* active = activeHexView()) {
                    active->setFocus(Qt::ShortcutFocusReason);
                }
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {ui_.leftHexEdit, ui_.rightHexEdit});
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
    if (ui_.leftReadOnlyButton) {
        connect(ui_.leftReadOnlyButton, &QToolButton::toggled, this, [this](bool locked) {
            setRunning(busy());
            ui_.statusLabel->setText(locked ? i18n::tr("左侧文件已设为只读锁定。") : i18n::tr("已解除左侧文件只读锁定。"));
        });
    }
    if (ui_.rightReadOnlyButton) {
        connect(ui_.rightReadOnlyButton, &QToolButton::toggled, this, [this](bool locked) {
            setRunning(busy());
            ui_.statusLabel->setText(locked ? i18n::tr("右侧文件已设为只读锁定。") : i18n::tr("已解除右侧文件只读锁定。"));
        });
    }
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
                            ui_.compareLengthEdit, ui_.lineBytesEdit}) {
        connect(edit, &QLineEdit::textChanged, this, notifyInputChange);
        connect(edit, &QLineEdit::editingFinished, this, [this]() {
            if (!restoringState_) emit autoSessionRequested();
        });
    }
    for (QLineEdit* edit : {ui_.compareLengthEdit, ui_.lineBytesEdit}) {
        connect(edit, &QLineEdit::textChanged, this, updateSummary);
    }
    connect(ui_.showAsciiCheck, &QCheckBox::toggled, this, [this, updateSummary](bool checked) {
        if (ui_.showAsciiAction && ui_.showAsciiAction->isChecked() != checked) {
            const QSignalBlocker b(ui_.showAsciiAction);
            ui_.showAsciiAction->setChecked(checked);
        }
        ui_.leftHexEdit->setShowAsciiColumn(checked);
        ui_.rightHexEdit->setShowAsciiColumn(checked);
        if (!restoringState_) settingsstore::writeBinaryShowAsciiColumn(checked);
        updateSummary();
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
        ui_.saveLeftEditsAction->setEnabled(!isRunning && !isSideReadOnly(false) && ui_.leftHexEdit->hasEdits());
        ui_.saveRightEditsAction->setEnabled(!isRunning && !isSideReadOnly(true) && ui_.rightHexEdit->hasEdits());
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
    if (ui_.leftHexEdit) ui_.leftHexEdit->installEventFilter(this);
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
            bothSideSearchFallbackActive_ = false;
            const quint64 logicalOffset = offset - runner_->searchBaseOffset();
            showOffset(logicalOffset, runner_->searchTargetLeft(), !runner_->searchTargetLeft(),
                       offset, static_cast<quint64>(runner_->searchPattern().size()));
        } else if (!canceled && ok && !found
                   && ui_.searchBar->targetMode() == HexSearchBar::TargetMode::Both
                   && !bothSideSearchFallbackActive_) {
            const bool otherSideLeft = !runner_->searchTargetLeft();
            bothSideSearchFallbackActive_ = true;
            setRunning(false);
            beginSearch(false, backwards, otherSideLeft);
            return;
        } else {
            bothSideSearchFallbackActive_ = false;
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
        ui_.leftHexEdit->setFileAccessSuspended(false);
        ui_.rightHexEdit->setFileAccessSuspended(false);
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
            setStatusMessage(i18n::tr("导出二进制补丁已取消。"));
        } else if (!ok) {
            QMessageBox::warning(this, i18n::tr("导出二进制补丁失败"), error);
            setStatusMessage(error);
        } else {
            const QString msg = i18n::tr("已导出二进制补丁（%1 个字节段，共 %2 字节）：%3")
                                    .arg(chunks).arg(changedBytes).arg(QDir::toNativeSeparators(outPath));
            setStatusMessage(msg);
            ToastWidget::showToast(this, msg);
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
    } else if (event && event->type() == QEvent::FontChange && watched == ui_.leftHexEdit && !restoringState_) {
        const int pt = ui_.leftHexEdit->font().pointSize();
        const int basePt = apptheme::monoFontSize();
        const int targetOverride = (pt == basePt) ? 0 : qBound(8, pt, 24);
        if (pt > 0 && targetOverride != hexFontSizeOverride_) {
            hexFontSizeOverride_ = targetOverride;
            settingsstore::writeBinaryHexFontSize(hexFontSizeOverride_);
            applyAutoLineBytes();
        }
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
    ui_.leftHexEdit->setStaleDiffs(false);
    ui_.rightHexEdit->setStaleDiffs(false);
    bool shouldStart = false;
    QString statusMsg;
    BinaryPatchAndExportController::applyBinaryRefresh(
        ui_.leftHexEdit, ui_.rightHexEdit, ui_.inspectorBar, ui_.diffOverview,
        ui_.leftFileEdit->text().trimmed(), ui_.rightFileEdit->text().trimmed(),
        binarywidgets::parseOffsetOrZero(ui_.leftStartEdit->text()),
        binarywidgets::parseOffsetOrZero(ui_.rightStartEdit->text()),
        binarywidgets::parseOffsetOrZero(ui_.compareLengthEdit->text()),
        effectiveLineBytes(), autoCompare, &statusMsg, &shouldStart);
    if (shouldStart) { startCompare(); return; }
    ui_.statusLabel->setText(statusMsg);
    setRunning(false);
    emit autoSessionRequested();
}

void BinaryComparePage::startCompare()
{
    if (busy()) {
        QMessageBox::warning(this, i18n::tr("任务正在运行"), i18n::tr("请等待当前比对或搜索任务结束。"));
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
        QMessageBox::warning(this, i18n::tr("参数无效"), error);
        restoreTimer();
        return;
    }
    ui_.leftHexEdit->setStaleDiffs(false);
    ui_.rightHexEdit->setStaleDiffs(false);
    const QFileInfo infoA(pathA), infoB(pathB);
    recompareTimer_->stop();
    runner_->resetDynamicTempDir();
    const bool sameFiles = (pathA == runner_->lastLeftPath() && pathB == runner_->lastRightPath()
                            && ui_.leftHexEdit->hasLoadedFile());
    const quint64 savedOffset = sameFiles ? ui_.leftHexEdit->firstOffset() : 0;
    setProperty("bfcSameFileRecompare", sameFiles);
    setProperty("bfcSavedRecompareOffset", QVariant::fromValue(savedOffset));
    if (!sameFiles) {
        ui_.diffOverview->clearDifferences();
        ui_.diffOverview->clearBookmarks();
        ui_.differencesOnlyAction->setChecked(false);
    }
    ui_.differencesOnlyAction->setEnabled(false);
    if (!runner_->restoreBookmarks() && !sameFiles) runner_->clearBookmarks();
    runner_->setRestoreBookmarks(false);
    syncBookmarksToViews();
    if (!sameFiles) {
        ui_.leftHexEdit->setFiles(pathA, pathB, options.startOffsetA, options.startOffsetB, options.compareLength);
        ui_.rightHexEdit->setFiles(pathB, pathA, options.startOffsetB, options.startOffsetA, options.compareLength);
        ui_.leftHexEdit->setLineBytes(effectiveLineBytes());
        ui_.rightHexEdit->setLineBytes(effectiveLineBytes());
        ui_.diffOverview->setViewport(0, ui_.leftHexEdit->visibleByteCount());
    }
    ui_.progressBar->setValue(0);
    ui_.progressBar->setFormat(i18n::tr("比较中 %p%"));
    ui_.progressBar->setToolTip(ui_.progressBar->format());
    ui_.statusLabel->setText(i18n::tr("正在比较文件，请勿关闭窗口"));
    workflowux::setRetryState(ui_.startButton, i18n::tr("重新比较"), false);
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
    ui_.leftHexEdit->setStaleDiffs(false);
    ui_.rightHexEdit->setStaleDiffs(false);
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
    ui_.comparedLabel->setText(i18n::tr("-"));
    ui_.speedLabel->setText(i18n::tr("-"));
    ui_.diffCountLabel->setText(i18n::tr("0"));
    ui_.elapsedLabel->setText(i18n::tr("0 s"));
    setRunning(false);
}

void BinaryComparePage::binaryContentEdited()
{
    if (busy()) return;
    recompareTimer_->stop();
    if (ui_.leftFileEdit->text().trimmed() != runner_->lastLeftPath()
        || ui_.rightFileEdit->text().trimmed() != runner_->lastRightPath()) {
        invalidateEdit();
        ui_.statusLabel->setText(i18n::tr("字节已修改，文件路径已改变；请保存后按 F5 重新比较。"));
        return;
    }
    const quint64 leftSize = ui_.leftHexEdit->logicalFileSize();
    const quint64 rightSize = ui_.rightHexEdit->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit || rightSize > kBinaryRecompareLimit - leftSize) {
        invalidateEdit();
        ui_.statusLabel->setText(i18n::tr("字节已修改（未保存内容超过 4 MiB），不自动重比；请先保存修改，再按 F5 重新比较。"));
        return;
    }
    // Keep previous diff highlights dimmed during the 350ms debounce instead of flashing to zero.
    runner_->invalidateForEdit();
    ui_.leftHexEdit->setStaleDiffs(true);
    ui_.rightHexEdit->setStaleDiffs(true);
    ui_.differencesOnlyAction->setChecked(false);
    setRunning(false);
    ui_.statusLabel->setText(i18n::tr("字节已修改，旧差异已失效（淡化保留），即将自动更新差异…"));
    recompareTimer_->start();
}

void BinaryComparePage::startRecompare()
{
    if (!runner_->binaryResultStale() || busy()) return;
    bincompare::CompareOptions options;
    QString error;
    if (!binarywidgets::buildCompareOptions(ui_, &options, &error)) {
        ui_.statusLabel->setText(i18n::tr("无法动态重比：") + error);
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
    ui_.statusLabel->setText(params.usesEdits ? i18n::tr("正在动态重新比较当前未保存的二进制内容…")
                                              : i18n::tr("正在动态恢复原文件的二进制比较结果…"));
    workflowux::setRetryState(ui_.startButton, i18n::tr("重新比较"), false);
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
    const QString cancelText = isReplace ? i18n::tr("正在取消全部替换...")
        : (isSearch ? i18n::tr("正在取消搜索...") : i18n::tr("正在取消比对..."));
    ui_.progressBar->setFormat(cancelText + i18n::tr(" %p%"));
    ui_.progressBar->setToolTip(cancelText + i18n::tr("。已比对 ") + ui_.comparedLabel->text()
                                + i18n::tr("，耗时 ") + ui_.elapsedLabel->text());
    ui_.statusLabel->setText(cancelText);
}

void BinaryComparePage::swapSides()
{
    if (busy()) return;
    if (hasUnsavedEdits()
        && QMessageBox::question(this, i18n::tr("放弃未保存字节修改"),
                                 i18n::tr("当前二进制视图包含未保存的字节修改，互换文件将丢失这些修改。是否继续？"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = ui_.leftFileEdit->text();
    ui_.leftFileEdit->setText(ui_.rightFileEdit->text());
    ui_.rightFileEdit->setText(path);
    if (ui_.leftReadOnlyButton && ui_.rightReadOnlyButton) {
        const bool lro = ui_.leftReadOnlyButton->isChecked();
        const bool rro = ui_.rightReadOnlyButton->isChecked();
        QSignalBlocker bl(ui_.leftReadOnlyButton), br(ui_.rightReadOnlyButton);
        ui_.leftReadOnlyButton->setChecked(rro);
        ui_.rightReadOnlyButton->setChecked(lro);
    }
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
    ui_.statusLabel->setText(i18n::tr("左右文件及起始位置已互换。"));
    setRunning(false);
    emit autoSessionRequested();
    if (!ui_.leftFileEdit->text().trimmed().isEmpty() && !ui_.rightFileEdit->text().trimmed().isEmpty()) {
        startCompare();
    }
}
