#include "archivecomparepage.h"

#include "apptheme_tokens.h"
#include "archiveextract.h"
#include "archivereport.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "smoothscroll.h"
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

QString sizeText(bool available, quint64 size)
{
    return available ? formatutils::formatBytes(size, formatutils::ByteUnitStyle::Short, -1) : i18n::tr("-");
}

QString timeText(bool available, const archivecompare::ArchiveEntry& entry)
{
    if (!available) return i18n::tr("-");
    const qint64 ms = entry.modifiedMs >= 0
        ? entry.modifiedMs
        : archivecompare::dosTimestampToMs(entry.dosTimestamp);
    if (ms < 0) return i18n::tr("-");
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::systemTimeZone())
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString crcText(bool available, quint32 crc32)
{
    return available
        ? i18n::tr("0x") + QString::number(crc32, 16).rightJustified(8, QLatin1Char('0')).toUpper()
        : i18n::tr("-");
}

printbus::PrintJob buildArchivePrintJob(
    const QString& leftPath,
    const QString& rightPath,
    const QVector<archivecompare::ArchiveDifference>& differences,
    bool includeCount)
{
    QVector<QStringList> rows;
    rows.reserve(differences.size());
    for (const auto& d : differences) {
        const QString p = d.hasLeft ? d.left.path : d.right.path;
        rows.append(QStringList{
            archivecompare::statusName(d.status), p,
            d.hasLeft ? QString::number(d.left.uncompressedSize) : QStringLiteral("-"),
            d.hasRight ? QString::number(d.right.uncompressedSize) : QStringLiteral("-"),
            d.hasLeft && d.hasRight
                ? QStringLiteral("CRC32: %1 / %2")
                      .arg(d.left.crc32, 8, 16, QLatin1Char('0'))
                      .arg(d.right.crc32, 8, 16, QLatin1Char('0'))
                : QString()});
    }
    QVector<QPair<QString, QString>> meta = {
        {i18n::tr("左侧归档"), leftPath},
        {i18n::tr("右侧归档"), rightPath}
    };
    if (includeCount) {
        meta.append({i18n::tr("条目数"), QString::number(differences.size())});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("归档比较报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {i18n::tr("状态"), i18n::tr("条目路径"), i18n::tr("左侧大小"), i18n::tr("右侧大小"), i18n::tr("说明")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Archive_Report.pdf");
    return job;
}

} // namespace

void ArchiveComparePage::setupExtractContextMenus()
{
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int) {
        if (busy() || !comparisonComplete_) return;
        pairedResults_->selectRow(row);
        QString targetPath;
        bool isDir = false;
        bool hasLeft = false;
        bool hasRight = false;
        if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) return;
        if (!isDir) {
            QAction* openAct = menu.addAction(i18n::tr("打开比较 / 查看内容 (Enter)"));
            connect(openAct, &QAction::triggered, this, [this, row]() { openSelectedEntry(row, 0); });
            menu.addSeparator();
        }
        QAction* leftAct = menu.addAction(
            isDir ? i18n::tr("提取左侧目录子树到...") : i18n::tr("提取左侧条目到..."));
        leftAct->setEnabled(hasLeft);
        connect(leftAct, &QAction::triggered, this, [this]() { promptExtractSelected(false); });
        QAction* rightAct = menu.addAction(
            isDir ? i18n::tr("提取右侧目录子树到...") : i18n::tr("提取右侧条目到..."));
        rightAct->setEnabled(hasRight);
        connect(rightAct, &QAction::triggered, this, [this]() { promptExtractSelected(true); });
        archivewriteactions::populateContextMenu(
            menu,
            this,
            {leftEdit_->text().trimmed(), rightEdit_->text().trimmed(), targetPath, isDir, hasLeft, hasRight},
            [this]() { recompare(); },
            [this](bool running, const QString& text) { setWriteBusy(running, text); });
    });

    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(treeView_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (busy() || !comparisonComplete_) return;
        const QModelIndex clickedIdx = treeView_->indexAt(pos);
        if (clickedIdx.isValid()) {
            treeView_->setCurrentIndex(clickedIdx);
        }
        QString targetPath;
        bool isDir = false;
        bool hasLeft = false;
        bool hasRight = false;
        if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) return;
        QMenu menu(this);
        if (!isDir) {
            const QModelIndex curIdx = treeView_->currentIndex();
            QAction* openAct = menu.addAction(i18n::tr("打开比较 / 查看内容 (Enter)"));
            connect(openAct, &QAction::triggered, this, [this, curIdx]() { openTreeIndex(curIdx); });
            menu.addSeparator();
        }
        QAction* leftAct = menu.addAction(
            isDir ? i18n::tr("提取左侧目录子树到...") : i18n::tr("提取左侧条目到..."));
        leftAct->setEnabled(hasLeft);
        connect(leftAct, &QAction::triggered, this, [this]() { promptExtractSelected(false); });
        QAction* rightAct = menu.addAction(
            isDir ? i18n::tr("提取右侧目录子树到...") : i18n::tr("提取右侧条目到..."));
        rightAct->setEnabled(hasRight);
        connect(rightAct, &QAction::triggered, this, [this]() { promptExtractSelected(true); });
        archivewriteactions::populateContextMenu(
            menu,
            this,
            {leftEdit_->text().trimmed(), rightEdit_->text().trimmed(), targetPath, isDir, hasLeft, hasRight},
            [this]() { recompare(); },
            [this](bool running, const QString& text) { setWriteBusy(running, text); });
        menu.exec(treeView_->viewport()->mapToGlobal(pos));
    });
}

void ArchiveComparePage::syncPairedRowFromTreeIndex(const QModelIndex& idx)
{
    if (!idx.isValid() || !model_ || !pairedResults_) return;
    const QModelIndex col0 = idx.siblingAtColumn(0);
    if (col0.data(Qt::UserRole + 1).toBool()) return;
    const int diffIdx = col0.data(Qt::UserRole + 2).toInt();
    if (diffIdx < 0 || diffIdx >= differences_.size()) return;
    for (int r = 0; r < model_->rowCount(); ++r) {
        if (model_->index(r, 0).data(Qt::UserRole).toInt() == diffIdx) {
            syncingSelection_ = true;
            pairedResults_->selectRow(r);
            syncingSelection_ = false;
            return;
        }
    }
}

void ArchiveComparePage::openTreeIndex(const QModelIndex& idx)
{
    if (!idx.isValid() || busy()) return;
    const QModelIndex col0 = idx.siblingAtColumn(0);
    if (col0.data(Qt::UserRole + 1).toBool()) return;
    const int diffIdx = col0.data(Qt::UserRole + 2).toInt();
    openDiffEntryAsync(diffIdx, 0);
}

void ArchiveComparePage::openDiffEntryAsync(int diffIndex, int attempt)
{
    if (busy() || diffIndex < 0 || diffIndex >= differences_.size()) return;
    const archivecompare::ArchiveDifference diff = differences_.at(diffIndex);
    if ((diff.hasLeft && diff.left.directory) || (diff.hasRight && diff.right.directory)) {
        return;
    }
    if (!diff.hasLeft && !diff.hasRight) return;
    if (!extractDir_) {
        extractDir_ = std::make_unique<QTemporaryDir>();
    }
    if (!extractDir_->isValid()) {
        statusLabel_->setText(i18n::tr("无法创建压缩包条目临时预览目录。"));
        return;
    }
    constexpr quint64 kMaxExtractBytes = 64ull * 1024ull * 1024ull;
    const int seq = ++extractSeq_;
    const QString leftArchive = leftEdit_->text().trimmed();
    const QString rightArchive = rightEdit_->text().trimmed();
    const QString leftPwd = diff.hasLeft ? sessionPasswordFor(leftArchive) : QString();
    const QString rightPwd = diff.hasRight ? sessionPasswordFor(rightArchive) : QString();
    QString leftOut;
    QString rightOut;
    if (diff.hasLeft) {
        const QString name = QFileInfo(diff.left.path).fileName();
        leftOut = extractDir_->filePath(
            QStringLiteral("left_%1/%2").arg(seq).arg(name.isEmpty() ? QStringLiteral("entry.bin") : name));
    }
    if (diff.hasRight) {
        const QString name = QFileInfo(diff.right.path).fileName();
        rightOut = extractDir_->filePath(
            QStringLiteral("right_%1/%2").arg(seq).arg(name.isEmpty() ? QStringLiteral("entry.bin") : name));
    }
    struct OpenExtractResult {
        bool ok = false;
        bool failedOnRight = false;
        archivecompare::ArchiveAuthStatus auth = archivecompare::ArchiveAuthStatus::None;
        QString error;
    };
    auto resBox = std::make_shared<OpenExtractResult>();
    progressBar_->setRange(0, 0);
    statusLabel_->setText(i18n::tr("正在后台提取压缩包条目以便打开..."));
    taskHost_->start(
        [diff, leftArchive, rightArchive, leftPwd, rightPwd, leftOut, rightOut, kMaxExtractBytes, resBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
            if (diff.hasLeft) {
                archivecompare::ArchiveAuthStatus auth = archivecompare::ArchiveAuthStatus::None;
                QString err;
                if (!archivecompare::extractEntry(leftArchive, diff.left.path, leftOut, kMaxExtractBytes,
                                                  &err, leftPwd, {}, &auth)) {
                    resBox->auth = auth;
                    resBox->failedOnRight = false;
                    resBox->error = err;
                    out.canceled = canceled.load(std::memory_order_acquire);
                    out.ok = false;
                    out.error = err;
                    return out;
                }
                resBox->auth = auth;
            }
            if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
            if (diff.hasRight) {
                archivecompare::ArchiveAuthStatus auth = archivecompare::ArchiveAuthStatus::None;
                QString err;
                if (!archivecompare::extractEntry(rightArchive, diff.right.path, rightOut, kMaxExtractBytes,
                                                  &err, rightPwd, {}, &auth)) {
                    resBox->auth = auth;
                    resBox->failedOnRight = true;
                    resBox->error = err;
                    out.canceled = canceled.load(std::memory_order_acquire);
                    out.ok = false;
                    out.error = err;
                    return out;
                }
                resBox->auth = auth;
            }
            resBox->ok = true;
            out.ok = true;
            return out;
        },
        [this, diffIndex, attempt, leftArchive, rightArchive, leftOut, rightOut, resBox](
            const comparetask::AsyncTaskOutcome& out) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(out.ok ? 1000 : 0);
            setProperty("archiveLastAuthStatus", static_cast<int>(resBox->auth));
            setRunning(false);
            if (out.canceled) {
                statusLabel_->setText(i18n::tr("已取消打开压缩包条目。"));
                return;
            }
            if (!out.ok || !resBox->ok) {
                const QString targetArchive = resBox->failedOnRight ? rightArchive : leftArchive;
                if (resBox->auth == archivecompare::ArchiveAuthStatus::WrongPassword) {
                    evictSessionPassword(targetArchive);
                    if (resBox->failedOnRight) rightNeedsPassword_ = true;
                    else leftNeedsPassword_ = true;
                    updateEncryptedBanner();
                } else if (resBox->auth == archivecompare::ArchiveAuthStatus::PasswordRequired) {
                    if (resBox->failedOnRight) rightNeedsPassword_ = true;
                    else leftNeedsPassword_ = true;
                    updateEncryptedBanner();
                }
                if ((resBox->auth == archivecompare::ArchiveAuthStatus::PasswordRequired
                     || resBox->auth == archivecompare::ArchiveAuthStatus::WrongPassword)
                    && attempt < 3) {
                    const QString errHint = (resBox->auth == archivecompare::ArchiveAuthStatus::WrongPassword)
                        ? i18n::tr("密码错误，请重新输入压缩包密码。")
                        : QString();
                    QString entered;
                    if (ArchivePasswordDialog::promptPassword(this, targetArchive, errHint, &entered)) {
                        storeSessionPassword(targetArchive, entered);
                        openDiffEntryAsync(diffIndex, attempt + 1);
                        return;
                    }
                    statusLabel_->setText(i18n::tr("已取消密码输入。"));
                    return;
                }
                statusLabel_->setText(
                    (resBox->failedOnRight ? i18n::tr("提取右侧压缩包条目失败：")
                                           : i18n::tr("提取左侧压缩包条目失败："))
                    + resBox->error);
                return;
            }
            statusLabel_->setText(i18n::tr("已提取压缩包条目内容并在新标签页打开。"));
            emit openFilesRequested(leftOut, rightOut);
        });
    setRunning(true);
}

bool ArchiveComparePage::selectedArchiveTarget(QString* outPath,
                                                 bool* outIsDir,
                                                 bool* outHasLeft,
                                                 bool* outHasRight) const
{
    if (treeView_->isVisible()) {
        const QModelIndex idx = treeView_->currentIndex();
        if (!idx.isValid()) return false;
        const QModelIndex col0 = idx.siblingAtColumn(0);
        const QString p = col0.data(Qt::UserRole).toString();
        const bool isDir = col0.data(Qt::UserRole + 1).toBool();
        const int diffIdx = col0.data(Qt::UserRole + 2).toInt();
        if (p.isEmpty()) return false;
        if (outPath) *outPath = p;
        if (outIsDir) *outIsDir = isDir;
        if (!isDir && diffIdx >= 0 && diffIdx < differences_.size()) {
            if (outHasLeft) *outHasLeft = differences_.at(diffIdx).hasLeft;
            if (outHasRight) *outHasRight = differences_.at(diffIdx).hasRight;
        } else {
            bool anyLeft = false;
            bool anyRight = false;
            const QString prefixSlash = p + QLatin1Char('/');
            for (const auto& d : differences_) {
                if (d.hasLeft && (QDir::fromNativeSeparators(d.left.path).startsWith(prefixSlash, Qt::CaseInsensitive)
                                  || QString::compare(QDir::fromNativeSeparators(d.left.path), p, Qt::CaseInsensitive) == 0)) {
                    anyLeft = true;
                }
                if (d.hasRight && (QDir::fromNativeSeparators(d.right.path).startsWith(prefixSlash, Qt::CaseInsensitive)
                                   || QString::compare(QDir::fromNativeSeparators(d.right.path), p, Qt::CaseInsensitive) == 0)) {
                    anyRight = true;
                }
            }
            if (outHasLeft) *outHasLeft = anyLeft;
            if (outHasRight) *outHasRight = anyRight;
        }
        return true;
    }

    const QModelIndex idx = table_ ? table_->currentIndex() : QModelIndex();
    const int diffIdx = idx.isValid() ? idx.siblingAtColumn(0).data(Qt::UserRole).toInt() : -1;
    if (diffIdx < 0 || diffIdx >= differences_.size()) return false;
    const auto& d = differences_.at(diffIdx);
    const auto& entry = d.hasLeft ? d.left : d.right;
    if (outPath) *outPath = entry.path;
    if (outIsDir) *outIsDir = entry.directory;
    if (outHasLeft) *outHasLeft = d.hasLeft;
    if (outHasRight) *outHasRight = d.hasRight;
    return true;
}

void ArchiveComparePage::promptExtractSelected(bool rightSide)
{
    if (busy() || !comparisonComplete_) return;
    QString targetPath;
    bool isDir = false;
    bool hasLeft = false;
    bool hasRight = false;
    if (!selectedArchiveTarget(&targetPath, &isDir, &hasLeft, &hasRight)) {
        statusLabel_->setText(i18n::tr("请先在列表或树形视图中选中要提取的条目或目录。"));
        return;
    }
    if ((rightSide && !hasRight) || (!rightSide && !hasLeft)) {
        statusLabel_->setText(rightSide ? i18n::tr("选中条目仅存在于左侧归档。")
                                        : i18n::tr("选中条目仅存在于右侧归档。"));
        return;
    }
    const QString outDir = QFileDialog::getExistingDirectory(
        this, rightSide ? i18n::tr("选择右侧提取目标目录") : i18n::tr("选择左侧提取目标目录"));
    if (outDir.isEmpty()) return;
    const QString archivePath = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    const bool needsPwd = rightSide ? rightNeedsPassword_ : leftNeedsPassword_;
    if (needsPwd && sessionPasswordFor(archivePath).isEmpty()) {
        QString entered;
        if (!ArchivePasswordDialog::promptPassword(this, archivePath, QString(), &entered)) {
            statusLabel_->setText(i18n::tr("已取消密码输入。"));
            return;
        }
        storeSessionPassword(archivePath, entered);
    }
    extractPathTo(rightSide, targetPath, isDir, outDir);
}

bool ArchiveComparePage::extractPathTo(bool rightSide,
                                         const QString& entryPath,
                                         bool isDirectory,
                                         const QString& targetDir)
{
    if (busy()) return false;
    const QString archivePath = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (archivePath.isEmpty() || targetDir.trimmed().isEmpty()) return false;

    const QString passphrase = sessionPasswordFor(archivePath);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在提取归档条目..."));
    auto resultBox = std::make_shared<archivecompare::ArchiveExtractResult>();
    taskHost_->start(
        [archivePath, entryPath, isDirectory, targetDir, passphrase, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            archivecompare::ArchiveExtractOptions opts;
            opts.passphrase = passphrase;
            *resultBox = archivecompare::extractSubtree(
                archivePath, entryPath, isDirectory, targetDir, opts,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const archivecompare::ArchiveProgress& p) {
                    const int pct = p.entriesTotal == 0
                        ? 1000
                        : static_cast<int>(qMin<quint64>(1000, p.entriesProcessed * 1000 / p.entriesTotal));
                    report(pct, 1000,
                           i18n::tr("正在提取：%1 / %2 个条目").arg(p.entriesProcessed).arg(p.entriesTotal));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? i18n::tr("归档提取失败。") : resultBox->error;
            return out;
        },
        [this, archivePath, rightSide, resultBox, targetDir](const comparetask::AsyncTaskOutcome& out) {
            lastAuthStatus_ = resultBox->authStatus;
            setProperty("archiveLastAuthStatus", static_cast<int>(lastAuthStatus_));
            if (resultBox->authStatus == archivecompare::ArchiveAuthStatus::WrongPassword) {
                evictSessionPassword(archivePath);
                if (rightSide) rightNeedsPassword_ = true;
                else leftNeedsPassword_ = true;
            } else if (resultBox->authStatus == archivecompare::ArchiveAuthStatus::PasswordRequired) {
                if (rightSide) rightNeedsPassword_ = true;
                else leftNeedsPassword_ = true;
            }
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(i18n::tr("归档提取已取消。"));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(i18n::tr("归档提取失败：") + out.error);
            } else {
                progressBar_->setValue(1000);
                QString msg = i18n::tr("提取完成：已提取 %1 个文件到 %2")
                    .arg(resultBox->filesExtracted).arg(targetDir);
                if (resultBox->encryptedSkipped > 0) {
                    msg += i18n::tr("（跳过 %1 个已加密条目）").arg(resultBox->encryptedSkipped);
                }
                statusLabel_->setText(msg);
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
    return true;
}


bool ArchiveComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的归档比较结果。");
        return false;
    }
    return printbus::exportPdf(
        buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, true), path, error);
}

void ArchiveComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先完成归档比较。"));
        return;
    }
    printbus::preview(
        this, buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, false));
}

void ArchiveComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先完成归档比较。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildArchivePrintJob(leftEdit_->text(), rightEdit_->text(), differences_, false));
}

