#include "binarycomparepage.h"
#include "asynctaskhost.h"
#include "binarypatch.h"
#include "hexviewwidget.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>

namespace {

constexpr int kMaxNavHistoryEntries = 128;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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
