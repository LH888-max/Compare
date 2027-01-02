#include "archivecomparepage.h"
#include "archivesessionstate.h"

#include "apptheme_tokens.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "smoothscroll.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QTimeZone>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

#include "archiveresultmodel.h"
#include "archivepassworddialog.h"
#include "archivewriteactions.h"
#include "i18n.h"

namespace {


QString passwordCacheKey(const QString& archivePath)
{
    const QString trimmed = archivePath.trimmed();
    if (trimmed.isEmpty()) return QString();
    return QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath()).toLower();
}

} // namespace

void ArchiveComparePage::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出压缩包比较报告"), QString(), i18n::tr("JSON 报告 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    archivecompare::ArchiveCompareResult result;
    result.ok = comparisonComplete_;
    result.differences = differences_;
    result.authStatus = lastAuthStatus_;
    result.leftNeedsPassword = leftNeedsPassword_;
    result.rightNeedsPassword = rightNeedsPassword_;
    QString error;
    if (!archivecompare::saveArchiveReportJson(path, leftEdit_->text().trimmed(),
                                               rightEdit_->text().trimmed(), result, &error)) {
        QMessageBox::critical(this, i18n::tr("导出失败"), error);
        return;
    }
    const QString msg = i18n::tr("压缩包比较报告已保存：") + path;
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
}

void ArchiveComparePage::runCompare()
{
    startCompare();
}

void ArchiveComparePage::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(i18n::tr("请选择左右两个压缩包文件后再开始比较。"));
        return;
    }
    archivecompare::ArchiveCompareOptions options;
    options.compareTimestamps = timestampsCheck_->isChecked();
    options.leftPassphrase = sessionPasswordFor(leftPath);
    options.rightPassphrase = sessionPasswordFor(rightPath);
    const bool sameFiles = (leftPath == property("bfcLastLeftPath").toString()
                            && rightPath == property("bfcLastRightPath").toString()
                            && !differences_.isEmpty());
    setProperty("bfcLastLeftPath", leftPath);
    setProperty("bfcLastRightPath", rightPath);
    comparisonComplete_ = false;
    leftNeedsPassword_ = false;
    rightNeedsPassword_ = false;
    lastAuthStatus_ = archivecompare::ArchiveAuthStatus::None;
    if (!sameFiles) {
        model_->clearAndReset(&differences_);
        rebuildTreeView();
    }
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在读取压缩包目录..."));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    auto resultBox = std::make_shared<archivecompare::ArchiveCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = archivecompare::compareArchives(
                leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const archivecompare::ArchiveProgress& progress) {
                    const int pct = progress.entriesTotal == 0
                        ? 1000
                        : static_cast<int>(qMin<quint64>(1000, progress.entriesProcessed * 1000 / progress.entriesTotal));
                    report(pct, 1000,
                           i18n::tr("%1：%2 / %3 个条目")
                               .arg(progress.phase)
                               .arg(progress.entriesProcessed)
                               .arg(progress.entriesTotal));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? i18n::tr("无法完成归档比较。") : resultBox->error;
            return out;
        },
        [this, leftPath, rightPath, resultBox](const comparetask::AsyncTaskOutcome& out) {
            leftNeedsPassword_ = resultBox->leftNeedsPassword;
            rightNeedsPassword_ = resultBox->rightNeedsPassword;
            lastAuthStatus_ = resultBox->authStatus;
            setProperty("archiveLastAuthStatus", static_cast<int>(lastAuthStatus_));
            if (lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword) {
                if (leftNeedsPassword_) evictSessionPassword(leftPath);
                if (rightNeedsPassword_) evictSessionPassword(rightPath);
            }
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(resultBox->differences);
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void ArchiveComparePage::cancelCompare()
{
    if (!busy()) {
        return;
    }
    if (taskHost_ && taskHost_->isRunning()) {
        taskHost_->requestCancel();
    }
    if (writeBusy_) {
        if (auto* writeHost = findChild<comparetask::AsyncTaskHost*>(
                QStringLiteral("archiveWriteTaskHost"), Qt::FindDirectChildrenOnly)) {
            writeHost->requestCancel();
        }
    }
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(i18n::tr("正在取消压缩包比较..."));
}

void ArchiveComparePage::updateProgress(const QString& phase,
                                          quint64 entriesTotal,
                                          quint64 entriesProcessed)
{
    progressBar_->setValue(entriesTotal == 0
                               ? 1000
                               : static_cast<int>(entriesProcessed * 1000 / entriesTotal));
    statusLabel_->setText(i18n::tr("%1：%2 / %3 个条目")
                              .arg(phase)
                              .arg(entriesProcessed)
                              .arg(entriesTotal));
}

void ArchiveComparePage::comparisonCompleted(
    const QVector<archivecompare::ArchiveDifference>& differences)
{
    differences_ = differences;
    comparisonComplete_ = true;
    int equalCount = 0;
    int encryptedCount = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const auto& d = differences_.at(i);
        equalCount += d.status == archivecompare::Equal ? 1 : 0;
        if ((d.hasLeft && archivecompare::isEntryEncrypted(d.left))
            || (d.hasRight && archivecompare::isEntryEncrypted(d.right))) {
            ++encryptedCount;
        }
    }
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(1000);
    const QString leftFmt = archivecompare::archiveFormatName(leftEdit_->text().trimmed());
    const QString rightFmt = archivecompare::archiveFormatName(rightEdit_->text().trimmed());
    const QString crcBasis = (leftFmt == rightFmt && !leftFmt.isEmpty())
        ? i18n::tr("%1 CRC32").arg(leftFmt)
        : (!leftFmt.isEmpty() && !rightFmt.isEmpty())
            ? i18n::tr("%1 / %2 CRC32").arg(leftFmt, rightFmt)
            : i18n::tr("CRC32");
    QString summary = i18n::tr("压缩包比较完成：相同 %1，差异或单侧 %2。内容依据未压缩大小与 %3 判断。")
        .arg(equalCount)
        .arg(differences_.size() - equalCount)
        .arg(crcBasis);
    if (encryptedCount > 0) {
        if (leftNeedsPassword_ || rightNeedsPassword_) {
            summary += i18n::tr("（含 %1 个已加密条目，点击“输入密码”或双击/提取条目输入密码解密）").arg(encryptedCount);
        } else if (lastAuthStatus_ == archivecompare::ArchiveAuthStatus::Unlocked) {
            summary += i18n::tr("（已解密验证 %1 个加密条目）").arg(encryptedCount);
        } else {
            summary += i18n::tr("（含 %1 个已加密条目，仅显示目录与元数据）").arg(encryptedCount);
        }
    }
    statusLabel_->setText(summary);
    updateEncryptedBanner();
}

void ArchiveComparePage::updateEncryptedBanner()
{
    if (!encryptedBanner_ || !encryptedBannerLabel_) return;
    const bool needsUnlock = leftNeedsPassword_ || rightNeedsPassword_
        || lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword;
    if (!needsUnlock) {
        encryptedBanner_->setVisible(false);
        return;
    }
    if (lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword) {
        encryptedBannerLabel_->setText(i18n::tr("压缩包密码验证失败，请点击右侧按钮重新输入密码以解密并核验内容。"));
    } else if (leftNeedsPassword_ && rightNeedsPassword_) {
        encryptedBannerLabel_->setText(i18n::tr("左右两侧压缩包均含加密条目；输入密码后可完整验证差异并打开内容。"));
    } else if (leftNeedsPassword_) {
        encryptedBannerLabel_->setText(i18n::tr("左侧压缩包包含加密条目；输入密码后可完整验证差异并打开内容。"));
    } else {
        encryptedBannerLabel_->setText(i18n::tr("右侧压缩包包含加密条目；输入密码后可完整验证差异并打开内容。"));
    }
    if (encryptedBannerUnlockBtn_) encryptedBannerUnlockBtn_->setEnabled(!busy());
    encryptedBanner_->setVisible(true);
}

void ArchiveComparePage::setWriteBusy(bool running, const QString& statusText)
{
    writeBusy_ = running;
    if (running) {
        progressBar_->setRange(0, 0);
        if (!statusText.isEmpty()) statusLabel_->setText(statusText);
    } else {
        progressBar_->setRange(0, 1000);
        progressBar_->setValue(0);
    }
    setRunning(busy());
}

void ArchiveComparePage::comparisonCanceled()
{
    comparisonComplete_ = false;
    statusLabel_->setText(i18n::tr("压缩包比较已取消。"));
}

void ArchiveComparePage::comparisonFailed(const QString& error)
{
    comparisonComplete_ = false;
    statusLabel_->setText(i18n::tr("压缩包比较失败：") + error);
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true);
}

void ArchiveComparePage::applyFilter(int)
{
    populateTable();
    if (!differences_.isEmpty()) {
        statusLabel_->setText(i18n::tr("当前显示 %1 / %2 个压缩包条目。")
                                  .arg(model_->rowCount())
                                  .arg(differences_.size()));
    }
}

void ArchiveComparePage::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    timestampsCheck_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, running);
    filterCombo_->setEnabled(!running && !differences_.isEmpty());
    exportButton_->setEnabled(!running && comparisonComplete_);
    extractLeftButton_->setEnabled(!running && comparisonComplete_);
    extractRightButton_->setEnabled(!running && comparisonComplete_);
    unlockButton_->setEnabled(!running && (leftNeedsPassword_ || rightNeedsPassword_
                                           || lastAuthStatus_ == archivecompare::ArchiveAuthStatus::WrongPassword));
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && comparisonComplete_);
    advancedAction_->setEnabled(!running);
    updateEncryptedBanner();
    emit busyChanged();
}

void ArchiveComparePage::populateTable()
{
    model_->setSearchText(quickFilterEdit_->text());
    model_->setFilter(filterCombo_->currentIndex());
    const bool filtered = filterCombo_->currentIndex() != 0 || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyText(
        !differences_.isEmpty() && filtered && model_->rowCount() == 0
            ? i18n::tr("当前筛选没有匹配结果")
            : i18n::tr("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
    if (treeView_->isVisible()) {
        rebuildTreeView();
    }
}

