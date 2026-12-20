#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarypatch.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "responsivecommandbar.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include "settingsstore.h"
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

} // namespace

void BinaryComparePage::openPair(const QString& leftPath,
                                 const QString& rightPath,
                                 bool autoCompare)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    refreshBinary(autoCompare);
}

void BinaryComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy()) return;
    leftFileEdit_->setText(rightSide ? QString() : path);
    rightFileEdit_->setText(rightSide ? path : QString());
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    if (rightSide) {
        leftHexEdit_->clearView();
        rightHexEdit_->setFiles(path, QString(), 0, 0, 0);
    } else {
        leftHexEdit_->setFiles(path, QString(), 0, 0, 0);
        rightHexEdit_->clearView();
    }
    setRunning(false);
}

void BinaryComparePage::openAtOffsets(const QString& leftPath,
                                      const QString& rightPath,
                                      quint64 offsetA,
                                      quint64 offsetB)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QString::number(offsetA));
    rightStartEdit_->setText(QString::number(offsetB));
    compareLengthEdit_->setText(QStringLiteral("0"));
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = bincompare::CompareOptions();
    lastOptions_.startOffsetA = offsetA;
    lastOptions_.startOffsetB = offsetB;
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    leftHexEdit_->setFiles(leftPath, rightPath, offsetA, offsetB, 0);
    rightHexEdit_->setFiles(rightPath, leftPath, offsetB, offsetA, 0);
    showOffset(0, false, false, 0, 0, 1);
    statusLabel_->setText(text("已从文本差异跳转到二进制偏移：A %1，B %2")
                              .arg(formatHexOffset(offsetA), formatHexOffset(offsetB)));
    setRunning(false);
    emit autoSessionRequested();
}

QJsonObject BinaryComparePage::sessionState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), leftFileEdit_->text());
    state.insert(QStringLiteral("binaryRightPath"), rightFileEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetA"), leftStartEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetB"), rightStartEdit_->text());
    state.insert(QStringLiteral("binaryCompareLength"), compareLengthEdit_->text());
    state.insert(QStringLiteral("binaryLineBytes"), lineBytesEdit_->text());
    state.insert(QStringLiteral("binaryBlockSizeMb"), blockSizeEdit_->text());
    state.insert(QStringLiteral("maxDifferences"), maxDiffEdit_->text());
    state.insert(QStringLiteral("showAllDifferences"), showAllDiffCheck_->isChecked());
    state.insert(QStringLiteral("stopAtMaxDifferences"), stopAtMaxCheck_->isChecked());
    QJsonArray bookmarks;
    for (quint64 bookmark : bookmarks_) {
        bookmarks.append(QString::number(bookmark));
    }
    state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
    return state;
}

bool BinaryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoringState_ = true;
    leftFileEdit_->setText(state.value(QStringLiteral("binaryLeftPath")).toString());
    rightFileEdit_->setText(state.value(QStringLiteral("binaryRightPath")).toString());
    if (state.contains(QStringLiteral("binaryStartOffsetA"))) {
        leftStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetA")).toString());
    }
    if (state.contains(QStringLiteral("binaryStartOffsetB"))) {
        rightStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetB")).toString());
    }
    if (state.contains(QStringLiteral("binaryCompareLength"))) {
        compareLengthEdit_->setText(state.value(QStringLiteral("binaryCompareLength")).toString());
    }
    if (state.contains(QStringLiteral("binaryLineBytes"))) {
        const QString savedBpl = state.value(QStringLiteral("binaryLineBytes")).toString();
        lineBytesEdit_->setText(savedBpl);
        bool ok = false;
        const int parsedBpl = savedBpl.trimmed().toInt(&ok);
        autoLineBytes_ = (!ok || parsedBpl == 16);
    }
    if (state.contains(QStringLiteral("binaryBlockSizeMb"))) {
        blockSizeEdit_->setText(state.value(QStringLiteral("binaryBlockSizeMb")).toString());
    }
    if (state.contains(QStringLiteral("maxDifferences"))) {
        maxDiffEdit_->setText(state.value(QStringLiteral("maxDifferences")).toString());
    }
    if (state.contains(QStringLiteral("showAllDifferences"))) {
        showAllDiffCheck_->setChecked(state.value(QStringLiteral("showAllDifferences")).toBool());
    }
    if (state.contains(QStringLiteral("stopAtMaxDifferences"))) {
        stopAtMaxCheck_->setChecked(state.value(QStringLiteral("stopAtMaxDifferences")).toBool());
    }
    bookmarks_.clear();
    for (const QJsonValue& bookmark : state.value(QStringLiteral("binaryBookmarks")).toArray()) {
        bookmarks_.append(bookmark.toString().toULongLong());
    }
    std::sort(bookmarks_.begin(), bookmarks_.end());
    bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()), bookmarks_.end());
    syncBookmarksToViews();
    restoreBookmarks_ = !bookmarks_.isEmpty();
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
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

std::optional<bool> BinaryComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {leftPathPane_, leftFileEdit_, leftHexEdit_},
        {rightPathPane_, rightFileEdit_, rightHexEdit_});
}

bool BinaryComparePage::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    std::optional<bool> side = forcedSide;
    if (!side) {
        const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
            ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
            : std::nullopt;
        if (globalPos) {
            side = dropSide(*globalPos);
        }
        if (!side && target) {
            QWidget* cur = target;
            while (cur && cur != this) {
                const QVariant prop = cur->property("binaryInputSide");
                if (prop.isValid()) {
                    const auto bs = static_cast<bincompare::BinaryInputSide>(prop.toInt());
                    if (bs == bincompare::BinaryInputSide::Right) { side = true; break; }
                    if (bs == bincompare::BinaryInputSide::Left) { side = false; break; }
                }
                const QString name = cur->objectName();
                if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) { side = true; break; }
                if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) { side = false; break; }
                cur = cur->parentWidget();
            }
        }
    }
    dropFiles(paths, side);
    return true;
}

void BinaryComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) {
        connect(this, &BinaryComparePage::inputsChanged, receiver, [onInputsChanged]() {
            onInputsChanged();
        });
    }
    if (onBusyChanged) {
        connect(this, &BinaryComparePage::busyChanged, receiver, [onBusyChanged]() {
            onBusyChanged();
        });
    }
    if (onDirtyChanged) {
        connect(this, &BinaryComparePage::dirtyChanged, receiver, [onDirtyChanged](bool) {
            onDirtyChanged();
        });
    }
}

void BinaryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop() || paths.isEmpty()) return;
    if (paths.size() == 1) {
        const bool rightSide = side.value_or(false);
        const bincompare::BinaryDropRequest req = {
            paths,
            rightSide ? bincompare::BinaryInputSide::Right : bincompare::BinaryInputSide::Left,
            false,
            !leftFileEdit_->text().trimmed().isEmpty(),
            !rightFileEdit_->text().trimmed().isEmpty()
        };
        const bincompare::BinaryDropDecision dec = bincompare::decideBinaryDrop(req);
        if (!dec.accepted) {
            setDropStatus(dec.error);
            return;
        }
        HexViewWidget* sideHex = rightSide ? rightHexEdit_ : leftHexEdit_;
        if (sideHex && sideHex->hasEdits()
            && QMessageBox::question(
                   this,
                   text("放弃未保存字节修改"),
                   text("当前%1文件包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？")
                       .arg(rightSide ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        (rightSide ? rightFileEdit_ : leftFileEdit_)->setText(paths.constFirst());
        refreshBinary(true);
        return;
    }

    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        setDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }
    if (first.isDir() || second.isDir()) {
        setDropStatus(text("二进制比较仅支持拖放本地文件。"));
        return;
    }
    if (hasUnsavedEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前二进制视图包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    leftFileEdit_->setText(paths.at(0));
    rightFileEdit_->setText(paths.at(1));
    refreshBinary(true);
}

void BinaryComparePage::setStatusMessage(const QString& message)
{
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

void BinaryComparePage::focusLeftPath()
{
    leftFileEdit_->setFocus(Qt::ShortcutFocusReason);
    leftFileEdit_->selectAll();
}

QString BinaryComparePage::leftPath() const
{
    return leftFileEdit_->text().trimmed();
}

QString BinaryComparePage::rightPath() const
{
    return rightFileEdit_->text().trimmed();
}

void BinaryComparePage::browseLeftFile()
{
    if (leftHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前左侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文件 A"));
    if (!path.isEmpty()) {
        leftFileEdit_->setText(path);
        refreshBinary(true);
    }
}

void BinaryComparePage::browseRightFile()
{
    if (rightHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前右侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文件 B"));
    if (!path.isEmpty()) {
        rightFileEdit_->setText(path);
        refreshBinary(true);
    }
}

namespace {
constexpr int kMaxNavHistoryEntries = 128;
} // namespace

void BinaryComparePage::setupV63BinaryActions(QMenu* fileMenu, QMenu* searchMenu)
{
    if (fileMenu) {
        fileMenu->addSeparator();
        exportPatchAction_ = fileMenu->addAction(text("导出二进制补丁 (.bfcpatch)..."));
        exportPatchAction_->setObjectName(QStringLiteral("binaryExportPatchAction"));
        exportPatchAction_->setToolTip(text("将当前左右二进制文件差异导出为带校验的二进制补丁"));
        exportPatchAction_->setEnabled(false);
        connect(exportPatchAction_, &QAction::triggered,
                this, &BinaryComparePage::promptExportBinaryPatch);

        applyPatchAction_ = fileMenu->addAction(text("应用二进制补丁 (.bfcpatch)..."));
        applyPatchAction_->setObjectName(QStringLiteral("binaryApplyPatchAction"));
        applyPatchAction_->setToolTip(text("校验并安全应用二进制补丁到左侧或右侧文件"));
        applyPatchAction_->setEnabled(false);
        connect(applyPatchAction_, &QAction::triggered,
                this, &BinaryComparePage::promptApplyBinaryPatch);
    }

    if (searchMenu) {
        searchMenu->addSeparator();
        navBackAction_ = searchMenu->addAction(text("后退到上一个偏移"));
        navBackAction_->setObjectName(QStringLiteral("binaryNavBackAction"));
        navBackAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Left")));
        navBackAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        navBackAction_->setEnabled(false);
        connect(navBackAction_, &QAction::triggered,
                this, &BinaryComparePage::navigateHistoryBack);

        navForwardAction_ = searchMenu->addAction(text("前进到下一个偏移"));
        navForwardAction_->setObjectName(QStringLiteral("binaryNavForwardAction"));
        navForwardAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Right")));
        navForwardAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        navForwardAction_->setEnabled(false);
        connect(navForwardAction_, &QAction::triggered,
                this, &BinaryComparePage::navigateHistoryForward);
    }
}

void BinaryComparePage::syncV63BinaryActions(bool running)
{
    const bool hasBothFiles = !leftPath().isEmpty() && !rightPath().isEmpty();
    const bool hasAnyFile = !leftPath().isEmpty() || !rightPath().isEmpty();
    if (exportPatchAction_) {
        exportPatchAction_->setEnabled(!running && hasBothFiles && !hasUnsavedEdits());
    }
    if (applyPatchAction_) {
        applyPatchAction_->setEnabled(!running && hasAnyFile && !hasUnsavedEdits());
    }
    updateNavHistoryActions(running);
}

void BinaryComparePage::recordLogicalOffsetForV63(quint64 logicalOffset)
{
    currentLogicalOffset_ = logicalOffset;
    hasCurrentLogicalOffset_ = true;
    if (navHistoryReplaying_) {
        return;
    }
    if (navHistoryIndex_ >= 0 && navHistoryIndex_ < navHistory_.size()
        && navHistory_.at(navHistoryIndex_) == logicalOffset) {
        return;
    }
    if (navHistoryIndex_ + 1 < navHistory_.size()) {
        navHistory_.resize(navHistoryIndex_ + 1);
    }
    navHistory_.append(logicalOffset);
    if (navHistory_.size() > kMaxNavHistoryEntries) {
        navHistory_.removeFirst();
    }
    navHistoryIndex_ = navHistory_.size() - 1;
    updateNavHistoryActions(busy());
}

void BinaryComparePage::updateNavHistoryActions(bool running)
{
    if (navBackAction_) {
        navBackAction_->setEnabled(!running && navHistoryIndex_ > 0);
    }
    if (navForwardAction_) {
        navForwardAction_->setEnabled(
            !running && navHistoryIndex_ >= 0 && navHistoryIndex_ + 1 < navHistory_.size());
    }
}

bool BinaryComparePage::navigateHistoryBack()
{
    if (busy() || navHistoryIndex_ <= 0) {
        return false;
    }
    --navHistoryIndex_;
    const quint64 target = navHistory_.at(navHistoryIndex_);
    navHistoryReplaying_ = true;
    showOffset(target);
    navHistoryReplaying_ = false;
    updateNavHistoryActions(false);
    setStatusMessage(text("已后退到偏移 %1（历史 %2/%3）。")
                         .arg(formatHexOffset(target))
                         .arg(navHistoryIndex_ + 1)
                         .arg(navHistory_.size()));
    return true;
}

bool BinaryComparePage::navigateHistoryForward()
{
    if (busy() || navHistoryIndex_ < 0 || navHistoryIndex_ + 1 >= navHistory_.size()) {
        return false;
    }
    ++navHistoryIndex_;
    const quint64 target = navHistory_.at(navHistoryIndex_);
    navHistoryReplaying_ = true;
    showOffset(target);
    navHistoryReplaying_ = false;
    updateNavHistoryActions(false);
    setStatusMessage(text("已前进到偏移 %1（历史 %2/%3）。")
                         .arg(formatHexOffset(target))
                         .arg(navHistoryIndex_ + 1)
                         .arg(navHistory_.size()));
    return true;
}

bool BinaryComparePage::exportBinaryPatchTo(const QString& patchPath, QString* error) const
{
    const QString lp = leftPath();
    const QString rp = rightPath();
    if (lp.isEmpty() || rp.isEmpty()) {
        if (error) *error = text("请先选择左右两个二进制文件。");
        return false;
    }
    const binpatch::BuildPatchResult built = binpatch::buildBinaryPatch(lp, rp);
    if (!built.ok) {
        if (error) *error = built.error;
        return false;
    }
    return binpatch::saveBinaryPatch(patchPath, built.patch, error);
}

bool BinaryComparePage::applyBinaryPatchFile(const QString& patchPath,
                                             bool targetRightSide,
                                             bool reverse,
                                             QString* error)
{
    if (busy()) {
        if (error) *error = text("当前任务正在运行，请稍后再应用补丁。");
        return false;
    }
    if (hasUnsavedEdits()) {
        if (error) *error = text("当前存在未保存的十六进制修改，请先保存或放弃后再应用补丁。");
        return false;
    }
    binpatch::BinaryPatch patch;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, error)) {
        return false;
    }
    const QString targetPath = targetRightSide ? rightPath() : leftPath();
    const binpatch::ApplyPatchResult res = binpatch::applyBinaryPatchToFile(
        targetPath, patch, reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    setStatusMessage(text("已安全应用二进制补丁到%1（%2 个字节段）。")
                         .arg(targetRightSide ? text("右侧文件") : text("左侧文件"))
                         .arg(res.appliedChunks));
    if (!leftPath().isEmpty() && !rightPath().isEmpty()) {
        recompare();
    }
    return true;
}

void BinaryComparePage::promptExportBinaryPatch()
{
    if (busy() || leftPath().isEmpty() || rightPath().isEmpty()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, text("导出二进制补丁"),
                                 text("请先保存当前未保存的十六进制修改后再导出补丁。"));
        return;
    }
    const QString suggested = QFileInfo(leftPath()).completeBaseName() + QStringLiteral(".bfcpatch");
    const QString outPath = QFileDialog::getSaveFileName(
        this, text("导出二进制补丁"), suggested,
        text("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;

    const QString lp = leftPath();
    const QString rp = rightPath();
    auto builtBox = std::make_shared<binpatch::BuildPatchResult>();
    auto errBox = std::make_shared<QString>();
    progressBar_->setRange(0, 0);
    setStatusMessage(text("正在后台生成二进制补丁..."));

    compareTaskHost_->start(
        [lp, rp, outPath, builtBox, errBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *builtBox = binpatch::buildBinaryPatch(
                lp, rp, 16ull * 1024ull * 1024ull,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            if (builtBox->canceled || canceled.load(std::memory_order_acquire)) {
                out.canceled = true;
                return out;
            }
            if (!builtBox->ok) {
                out.error = builtBox->error;
                return out;
            }
            if (!binpatch::saveBinaryPatch(outPath, builtBox->patch, errBox.get())) {
                out.error = *errBox;
                return out;
            }
            out.ok = true;
            return out;
        },
        [this, outPath, builtBox](const comparetask::AsyncTaskOutcome& out) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(1000);
            setRunning(false);
            if (out.canceled) {
                setStatusMessage(text("导出二进制补丁已取消。"));
            } else if (!out.ok) {
                QMessageBox::warning(this, text("导出二进制补丁失败"), out.error);
                setStatusMessage(out.error);
            } else {
                setStatusMessage(
                    text("已导出二进制补丁（%1 个字节段，共 %2 字节）：%3")
                        .arg(builtBox->patch.chunks.size())
                        .arg(builtBox->changedBytes)
                        .arg(QDir::toNativeSeparators(outPath)));
            }
        });
    setRunning(true);
}

void BinaryComparePage::promptApplyBinaryPatch()
{
    if (busy()) return;
    if (hasUnsavedEdits()) {
        QMessageBox::information(this, text("应用二进制补丁"),
                                 text("请先保存或放弃当前十六进制修改后再应用补丁。"));
        return;
    }
    const QString patchPath = QFileDialog::getOpenFileName(
        this, text("选择二进制补丁文件"), QString(),
        text("Compare 二进制补丁 (*.bfcpatch);;所有文件 (*.*)"));
    if (patchPath.isEmpty()) return;

    binpatch::BinaryPatch patch;
    QString err;
    if (!binpatch::loadBinaryPatch(patchPath, &patch, &err)) {
        QMessageBox::warning(this, text("读取补丁失败"), err);
        return;
    }
    const QString targetPath = !leftPath().isEmpty() ? leftPath() : rightPath();
    const binpatch::ApplyPatchResult dry = binpatch::applyBinaryPatchToFile(
        targetPath, patch, false, true);
    if (!dry.ok) {
        QMessageBox::warning(this, text("补丁预检未通过"), dry.error);
        return;
    }
    const QMessageBox::StandardButton ans = QMessageBox::question(
        this,
        text("确认应用二进制补丁"),
        text("校验通过：将把 %1 个差异字节段安全写入：\n%2\n\n是否继续？")
            .arg(dry.appliedChunks)
            .arg(QDir::toNativeSeparators(targetPath)),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    if (!applyBinaryPatchFile(patchPath, leftPath().isEmpty(), false, &err)) {
        QMessageBox::warning(this, text("应用二进制补丁失败"), err);
    }
}
