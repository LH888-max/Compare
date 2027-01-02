#include "textmergepage.h"
#include "structuredmergepanel.h"
#include "textmergestatecontroller.h"
#include "textmergevisualcontroller.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textminimapwidget.h"

#include "apptheme_tokens.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


bool TextMergePage::saveUnsavedChanges() { return saveResult(); }
QString TextMergePage::workflowId() const { return workflowid::id(workflowid::kTextMerge); }
bool TextMergePage::isBusy() const { return busy(); }
void TextMergePage::requestCancel() { cancelMerge(); }
QJsonObject TextMergePage::workflowSessionState() const { return sessionState(); }
bool TextMergePage::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    return restoreState(state, error);
}
void TextMergePage::onRestoredFromPersistence(bool isWorkspace)
{
    Q_UNUSED(isWorkspace);
    scheduleAutoMerge();
}
bool TextMergePage::supportsMenuRecompare() const { return false; }
int TextMergePage::maxDropCount() const { return 3; }
bool TextMergePage::handleDropPaths(const QStringList& paths,
                                    QWidget* target,
                                    const QPointF& position,
                                    std::optional<bool> forcedSide)
{
    if (forcedSide.has_value()) return false;
    const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
        ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
        : std::nullopt;
    dropFiles(paths, globalPos ? dropSlot(*globalPos) : std::nullopt);
    return true;
}
bool TextMergePage::supportsPrint() const { return true; }
void TextMergePage::printWorkflowPreview() { printPreview(); }
void TextMergePage::promptWorkflowExportPdf() { promptExportPdf(); }
void TextMergePage::bindHostSignals(QObject* receiver,
                                    const std::function<void()>& onInputsChanged,
                                    const std::function<void()>& onBusyChanged,
                                    const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) connect(this, &TextMergePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    if (onBusyChanged) connect(this, &TextMergePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    if (onDirtyChanged) connect(this, &TextMergePage::dirtyChanged, receiver, [onDirtyChanged](bool) { onDirtyChanged(); });
}
void TextMergePage::bindDocumentSavedSignal(QObject* receiver,
                                            const std::function<void()>& onSaved)
{
    if (!receiver || !onSaved) return;
    connect(this, &TextMergePage::mergedFileSaved, receiver, [onSaved](const QString&) { onSaved(); });
}
bool TextMergePage::startWorkflowTwoWayMerge(const QString& leftPath, const QString& rightPath)
{
    startTwoWayMerge(leftPath, rightPath);
    return true;
}
bool TextMergePage::startWorkflowThreeWayMerge(
    const QString& basePath,
    const QString& leftPath,
    const QString& rightPath,
    const QString& outputPath,
    QObject* receiver,
    const std::function<void(const QString&)>& onMergedSaved)
{
    if (!basePath.isEmpty()) setInputPath(0, basePath);
    if (!leftPath.isEmpty()) setInputPath(1, leftPath);
    if (!rightPath.isEmpty()) setInputPath(2, rightPath);
    if (!outputPath.isEmpty()) setOutputPath(outputPath);
    if (receiver && onMergedSaved) {
        connect(this, &TextMergePage::mergedFileSaved, receiver,
                [onMergedSaved](const QString& savedPath) { onMergedSaved(savedPath); });
    }
    if (!leftPath.isEmpty() && !rightPath.isEmpty()) startMerge();
    return true;
}

bool TextMergePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

bool TextMergePage::canRecompare() const
{
    return !busy() && !leftEdit_->text().trimmed().isEmpty()
        && !rightEdit_->text().trimmed().isEmpty();
}

bool TextMergePage::triggerRecompare()
{
    if (!canRecompare()) return false;
    startMerge();
    return true;
}

bool TextMergePage::shouldAutoRunMerge() const
{
    if (busy() || hasUnsavedChanges()) return false;
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) return false;
    return QFileInfo(left).isFile() && QFileInfo(right).isFile() && (base.isEmpty() || QFileInfo(base).isFile());
}

void TextMergePage::scheduleAutoMerge()
{
    if (autoMergeScheduled_ || !shouldAutoRunMerge()) return;
    autoMergeScheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        autoMergeScheduled_ = false;
        if (shouldAutoRunMerge()) startMerge();
    });
}

void TextMergePage::notifyInputsChanged()
{
    updateStructuredTreeAvailability();
    if (!restoring_) emit inputsChanged();
}

QString TextMergePage::inputPath(int slot) const
{
    if (slot == 0) return baseEdit_->text().trimmed();
    if (slot == 1) return leftEdit_->text().trimmed();
    return rightEdit_->text().trimmed();
}

void TextMergePage::setInputPath(int slot, const QString& path)
{
    if (busy()) return;
    QLineEdit* edit = (slot == 0) ? baseEdit_ : (slot == 1 ? leftEdit_ : rightEdit_);
    MergeCodeEdit* preview = (slot == 0) ? basePreview_ : (slot == 1 ? leftPreview_ : rightPreview_);
    edit->setText(path);
    loadSourcePreview(path, preview);
    updateStructuredTreeAvailability();
}

bool TextMergePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(i18n::tr("三方合并正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void TextMergePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<int> TextMergePage::dropSlot(const QPoint& globalPos) const
{
    const QPoint local = mapFromGlobal(globalPos);
    if (!rect().contains(local) || width() <= 0) return std::nullopt;
    if (const QWidget* hit = childAt(local)) {
        const QList<QPair<int, QList<const QWidget*>>> slotsList = {
            {0, {basePathField_, basePreview_}},
            {1, {leftPathField_, leftPreview_}},
            {2, {rightPathField_, rightPreview_}}
        };
        for (const auto& entry : slotsList) {
            for (const QWidget* widget : entry.second) {
                if (widget && (widget == hit || widget->isAncestorOf(hit))) return entry.first;
            }
        }
        if (workflowux::isNeutralDropTarget(this, hit)
            || outputEdit_ == hit || outputEdit_->isAncestorOf(hit)
            || conflictTable_ == hit || conflictTable_->isAncestorOf(hit)
            || conflictActionsWidget_ == hit || conflictActionsWidget_->isAncestorOf(hit)) {
            return std::nullopt;
        }
    }
    const int third = qBound(0, local.x() * 3 / width(), 2);
    if (third == 0) return 1;
    if (third == 1) return 0;
    return 2;
}

void TextMergePage::dropFiles(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3
        || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isFile(); })) {
        setDropStatus(i18n::tr("请拖入一个至三个本地文本文件。"));
        return;
    }
    const auto canReplaceSourceSlot = [this](int inputSlot) -> bool {
        if (inputSlot == 1 && isSlotReadOnly(0)) {
            setDropStatus(i18n::tr("左侧源路径已设为只读锁定，无法通过拖放替换。请先解除锁定。"));
            return false;
        }
        if (inputSlot == 2 && isSlotReadOnly(1)) {
            setDropStatus(i18n::tr("右侧源路径已设为只读锁定，无法通过拖放替换。请先解除锁定。"));
            return false;
        }
        return true;
    };
    if (paths.size() == 3) {
        if (!canReplaceSourceSlot(1) || !canReplaceSourceSlot(2)) return;
        setInputPath(1, paths.at(0)); setInputPath(0, paths.at(1)); setInputPath(2, paths.at(2));
    } else if (paths.size() == 2) {
        if (!canReplaceSourceSlot(1) || !canReplaceSourceSlot(2)) return;
        setInputPath(1, paths.at(0)); setInputPath(2, paths.at(1));
    } else {
        const int targetSlot = slot.value_or(inputPath(1).isEmpty() ? 1 : (inputPath(0).isEmpty() ? 0 : 2));
        if (!canReplaceSourceSlot(targetSlot)) return;
        setInputPath(targetSlot, paths.first());
    }
    if (!inputPath(1).isEmpty() && !inputPath(2).isEmpty() && !hasUnsavedChanges()) startMerge();
}

QJsonObject TextMergePage::sessionState() const
{
    QJsonObject obj = state_->buildSessionState(baseEdit_->text(), leftEdit_->text(), rightEdit_->text(),
                                                ignoreWhitespaceCheck_->isChecked(), ignoreCaseCheck_->isChecked(),
                                                ignoreCommentsCheck_->isChecked());
    if (minimapButton_) {
        obj.insert(QStringLiteral("mergeShowMinimap"), minimapButton_->isChecked());
    }
    if (ignoreRegexEdit_) {
        obj.insert(QStringLiteral("mergeIgnoreRegex"), ignoreRegexEdit_->text());
    }
    if (replacementRulesEdit_) {
        obj.insert(QStringLiteral("mergeReplacementRules"), replacementRulesEdit_->text());
    }
    return obj;
}

bool TextMergePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) { if (error) *error = i18n::tr("三方合并任务仍在运行，请等待结束后再恢复会话。"); return false; }
    restoring_ = true; state_->clearAll(); state_->setUpdatingOutput(true);
    outputEdit_->clear(); outputEdit_->document()->setModified(false); outputEdit_->setOutputLineMetas({});
    if (outputMinimap_) outputMinimap_->clearDifferences();
    state_->setUpdatingOutput(false); rebuildConflictTable(); updateConflictControls();
    visual_->updateMergeSummaryLabel(*state_); notifyDirty();
    const QString base = state.value(QStringLiteral("basePathEdit")).toString();
    const QString left = state.value(QStringLiteral("leftPathEdit")).toString();
    const QString right = state.value(QStringLiteral("rightPathEdit")).toString();
    baseEdit_->setText(base); leftEdit_->setText(left); rightEdit_->setText(right);
    ignoreWhitespaceCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreWhitespace")).toBool());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreCase")).toBool());
    ignoreCommentsCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreComments")).toBool(false));
    if (minimapButton_ && state.contains(QStringLiteral("mergeShowMinimap"))) {
        minimapButton_->setChecked(state.value(QStringLiteral("mergeShowMinimap")).toBool(false));
    }
    if (ignoreRegexEdit_) {
        ignoreRegexEdit_->setText(state.value(QStringLiteral("mergeIgnoreRegex")).toString());
    }
    if (replacementRulesEdit_) {
        replacementRulesEdit_->setText(state.value(QStringLiteral("mergeReplacementRules")).toString());
    }
    loadSourcePreview(base, basePreview_); loadSourcePreview(left, leftPreview_); loadSourcePreview(right, rightPreview_);
    visual_->updateAnchorMarks(*state_, this); syncAnchorActions(); restoring_ = false;
    updateStructuredTreeAvailability();
    scheduleAutoMerge();
    return true;
}

int TextMergePage::anchorCount() const
{
    return state_->anchorCount();
}

QString TextMergePage::outputPath() const
{
    return state_->outputPath();
}

void TextMergePage::runFind(bool backwards) { if (visual_) visual_->runFind(backwards); }
void TextMergePage::runReplace(bool replaceAll) { if (visual_) visual_->runReplace(replaceAll, busy()); }

bool TextMergePage::addAnchor(bool rightSide, quint64 baseLine, quint64 sideLine, QString* error)
{
    if (busy()) {
        if (error) *error = i18n::tr("合并任务正在运行，请等待结束后再添加手工对齐。");
        return false;
    }
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstMax = static_cast<quint64>(
        TextMergeStateController::effectiveDocumentLineCount((twoWay ? leftPreview_ : basePreview_)->document()));
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondMax = static_cast<quint64>(
        TextMergeStateController::effectiveDocumentLineCount(secondEdit->document()));
    QString status;
    if (!state_->addAnchor(twoWay, rightSide, firstMax, secondMax, baseLine, sideLine, &status, error)) {
        return false;
    }
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(status);
    return true;
}

bool TextMergePage::pinCurrentLine(bool rightSide)
{
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstLine = static_cast<quint64>(
        (twoWay ? leftPreview_ : basePreview_)->textCursor().blockNumber() + 1);
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondLine = static_cast<quint64>(secondEdit->textCursor().blockNumber() + 1);
    QString err;
    if (!addAnchor(twoWay ? true : rightSide, firstLine, secondLine, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    return true;
}

void TextMergePage::undoAnchor()
{
    QString status;
    if (busy() || !state_->undoAnchor(&status)) return;
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(status);
}

void TextMergePage::clearAnchors()
{
    if (busy()) return;
    state_->clearAnchors();
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(i18n::tr("已清空全部三方合并手工对齐锚点。"));
}

void TextMergePage::syncAnchorActions()
{
    const bool enabled = !busy();
    pinLeftAction_->setEnabled(enabled);
    pinRightAction_->setEnabled(enabled);
    undoAlignAction_->setEnabled(enabled && state_->canUndoAnchor());
    clearAlignAction_->setEnabled(enabled && state_->anchorCount() > 0);
}

void TextMergePage::setOutputPath(const QString& path)
{
    if (state_->setOutputPath(path)) {
        statusLabel_->setText(i18n::tr("已绑定输出路径（Ctrl+S 直接保存）：")
                              + QDir::toNativeSeparators(state_->outputPath()));
    }
}

bool TextMergePage::saveResult()
{
    if (isSlotReadOnly(2)) {
        statusLabel_->setText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return false;
    }
    if (outputEditSyncTimer_ && outputEditSyncTimer_->isActive()) {
        outputEditSyncTimer_->stop();
        syncUiAfterOutputEdit();
    }
    const QString textToSave = outputEdit_->toPlainText();
    const QByteArray utf8Check = textToSave.toUtf8();
    if (isStructuredTreeMode() && structuredMergePanel_ && structuredMergePanel_->isLoaded()
        && structuredMergePanel_->conflictCount() > 0) {
        if (QMessageBox::question(
                this, i18n::tr("仍有未解决语义冲突"),
                i18n::tr("结构化树合并中仍有 %1 处语义冲突未显式解决（当前按默认采纳输出）。确定仍要保存吗？")
                    .arg(structuredMergePanel_->conflictCount()),
                QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Save) {
            return false;
        }
    } else if (TextMergeStateController::hasConflictMarker(utf8Check)
        && QMessageBox::question(this, i18n::tr("仍有冲突标记"),
                                 i18n::tr("合并结果中仍有冲突标记。确定仍要保存吗？"),
                                 QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
               != QMessageBox::Save) {
        return false;
    }
    QString path = state_->outputPath();
    if (path.isEmpty()) path = QFileDialog::getSaveFileName(this, i18n::tr("保存合并结果"));
    if (path.isEmpty()) return false;
    QString error;
    if (!state_->commitSavedText(path, textToSave, utf8Check, &error)) {
        QMessageBox::critical(this, i18n::tr("保存失败"), error);
        return false;
    }
    outputEdit_->document()->setModified(false);
    boundOutputUnsaved_ = false;
    notifyDirty();
    const QString msg = i18n::tr("已保存合并结果：") + path;
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
    emit mergedFileSaved(path);
    return true;
}

bool TextMergePage::hasUnsavedChanges() const
{
    return state_->hasUnsavedChanges(outputEdit_->document()) || boundOutputUnsaved_;
}

void TextMergePage::notifyDirty()
{
    bool dirty = false;
    if (state_->consumeDirtyChange(outputEdit_->document(), &dirty)) {
        emit dirtyChanged(dirty);
    }
}

void TextMergePage::closeEvent(QCloseEvent* event)
{
    const auto cancelAllHosts = [this]() {
        if (taskHost_) taskHost_->requestCancel();
        for (int i = 0; i < 3; ++i) {
            if (previewHosts_[i]) previewHosts_[i]->requestCancel();
        }
    };
    if (!isWindow() || !hasUnsavedChanges()) {
        cancelAllHosts();
        QWidget::closeEvent(event);
        return;
    }
    int choice = QMessageBox::Cancel;
    TextMergeStateController::confirmUnsavedMerge(
        this, i18n::tr("合并结果尚未保存"), i18n::tr("当前合并结果仍有未保存修改。关闭前是否先保存？"), &choice);
    if (choice == QMessageBox::Cancel || (choice == QMessageBox::Save && !saveResult())) {
        event->ignore();
        return;
    }
    cancelAllHosts();
    event->accept();
}

void TextMergePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (isWindow() && shell_ && shell_->layout()) {
        const bool compact = height() < 640;
        shell_->layout()->setContentsMargins(8, compact ? 0 : 2, 8, compact ? 0 : 2);
        shell_->layout()->setSpacing(compact ? 0 : 4);
        if (statusBar_) statusBar_->setMinimumHeight(compact ? qMax(24, statusBar_->sizeHint().height()) : 28);
    }
    updatePathLayout();
}

void TextMergePage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        visual_->refreshOnPaletteChange();
        if (state_->conflictNavigationValid() && state_->currentConflict() >= 0
            && state_->currentConflict() < state_->activeConflictIndices().size()) {
            selectConflict(state_->currentConflict());
        }
    }
}

void TextMergePage::browseBase()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择基准文本"), baseEdit_->text(), leftEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    baseEdit_->setText(path); loadSourcePreview(path, basePreview_);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}
void TextMergePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧文本"), leftEdit_->text(), rightEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    leftEdit_->setText(path); loadSourcePreview(path, leftPreview_);
    if (!rightEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}
void TextMergePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧文本"), rightEdit_->text(), leftEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    rightEdit_->setText(path); loadSourcePreview(path, rightPreview_);
    if (!leftEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}

