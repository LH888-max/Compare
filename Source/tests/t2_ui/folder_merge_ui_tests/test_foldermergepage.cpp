#include "foldermergepage.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

namespace {
bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) return 1;
    {
        FolderMergePage contractPage;
        QString contractError;
        if (!bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError)) {
            return 1;
        }
    }
    {
        FolderMergePage emptyDlg;
        emptyDlg.resize(960, 560);
        emptyDlg.show();
        QCoreApplication::processEvents();
        auto* emptyTable = emptyDlg.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
        auto* bL = emptyDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseLeft"));
        auto* bB = emptyDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseBase"));
        auto* bR = emptyDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseRight"));
        auto* bS = emptyDlg.findChild<QPushButton*>(QStringLiteral("folderMergeSkip"));
        if (!emptyTable || !emptyTable->model() || emptyTable->model()->columnCount() != 9
            || emptyDlg.findChild<QTableWidget*>() != nullptr
            || emptyTable->columnWidth(0) < 200 || emptyTable->columnWidth(1) <= 0
            || !emptyTable->isColumnHidden(3) || !emptyTable->isColumnHidden(8)
            || !bL || bL->isEnabled() || !bB || bB->isEnabled()
            || !bR || bR->isEnabled() || !bS || bS->isEnabled()) {
            return 1;
        }
    }
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    const QString left = temp.filePath("left");
    const QString base = temp.filePath("base");
    const QString right = temp.filePath("right");
    QDir().mkpath(left);
    QDir().mkpath(base);
    QDir().mkpath(right);
    if (!writeFile(base + "/a.txt", "base")
        || !writeFile(left + "/a.txt", "left")
        || !writeFile(right + "/a.txt", "base")
        || !writeFile(base + "/c1.txt", "base")
        || !writeFile(left + "/c1.txt", "left-1")
        || !writeFile(right + "/c1.txt", "right-1")
        || !writeFile(base + "/c2.txt", "base")
        || !writeFile(left + "/c2.txt", "left-2")
        || !writeFile(right + "/c2.txt", "right-2")) return 1;
    // v6.6.0-2: pre-filled paths auto-analyze without explicit analyze() call
    FolderMergePage dialog(base, left, right);
    const QString outDir = temp.filePath("out");
    dialog.findChild<QLineEdit*>(QStringLiteral("folderMergeOutputPath"))->setText(outDir);
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
    if (!QTest::qWaitFor([&]() {
            return table && table->model() && table->model()->rowCount() >= 3 && !dialog.busy();
        }, 5000)) return 1;
    QCoreApplication::processEvents();
    if (dialog.busy()) return 1;
    if (!table || !table->model() || table->model()->rowCount() != 3 || table->model()->columnCount() != 9) return 1;

    // v6.6.0-2: binary conflict double-click emits openFilesRequested, NOT openTextMergeRequested
    {
        if (!writeFile(base + "/img.png", QByteArray("\x89PNG\r\n\x1a\n\0\0\0\r", 12))
            || !writeFile(left + "/img.png", QByteArray("\x89PNG\r\n\x1a\n\0\0\0\x01", 12))
            || !writeFile(right + "/img.png", QByteArray("\x89PNG\r\n\x1a\n\0\0\0\x02", 12))) return 1;
        FolderMergePage binDlg(base, left, right);
        int textMergeEmitted = 0;
        int openFilesEmitted = 0;
        QObject::connect(&binDlg, &FolderMergePage::openTextMergeRequested, &binDlg, [&]() { ++textMergeEmitted; });
        QObject::connect(&binDlg, &FolderMergePage::openFilesRequested, &binDlg, [&]() { ++openFilesEmitted; });
        auto* binTable = binDlg.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
        if (!QTest::qWaitFor([&]() {
                return binTable && binTable->model() && binTable->model()->rowCount() >= 4 && !binDlg.busy();
            }, 5000)) return 1;
        int pngRow = -1;
        for (int r = 0; binTable && binTable->model() && r < binTable->model()->rowCount(); ++r) {
            if (binTable->model()->index(r, 0).data().toString() == QStringLiteral("img.png")) {
                pngRow = r;
                break;
            }
        }
        if (pngRow < 0) return 1;
        QMetaObject::invokeMethod(binTable, "doubleClicked", Qt::DirectConnection,
                                  Q_ARG(QModelIndex, binTable->model()->index(pngRow, 0)));
        QCoreApplication::processEvents();
        if (textMergeEmitted != 0 || openFilesEmitted != 1) return 1;
        QFile::remove(base + "/img.png");
        QFile::remove(left + "/img.png");
        QFile::remove(right + "/img.png");
    }

    // Filter to conflicts only (c1.txt and c2.txt)
    auto* filterCombo = dialog.findChild<QComboBox*>(QStringLiteral("folderMergeFilterCombo"));
    auto* useLeftBtn = dialog.findChild<QPushButton*>(QStringLiteral("folderMergeUseLeft"));
    auto* executeBtn = dialog.findChild<QPushButton*>(QStringLiteral("folderMergeExecute"));
    if (!filterCombo || !useLeftBtn || !executeBtn) return 1;
    if (executeBtn->isEnabled()) return 1; // 2 unresolved conflicts
    filterCombo->setCurrentIndex(1);
    QCoreApplication::processEvents();
    if (table->model()->rowCount() != 2) return 1;

    // Multi-select batch decision: select both conflict rows and click UseLeft.
    table->selectAll();
    useLeftBtn->click();
    QCoreApplication::processEvents();
    if (!executeBtn->isEnabled()) return 1;

    // Round-trip callback markRelativePathMerged updates c1.txt to Merged/UseMerged.
    const QString mergedFile = outDir + QStringLiteral("/c1.txt");
    if (!writeFile(mergedFile, "manual-merged")) return 1;
    if (!dialog.markRelativePathMerged(QStringLiteral("c1.txt"), mergedFile)) return 1;
    filterCombo->setCurrentIndex(2); // Changed filter (replaces unreachable manual-merged-only mode)
    QCoreApplication::processEvents();
    if (table->model()->rowCount() != 3) return 1;

    // v6.5.0-4: Filter patterns, symlink/junction skip without aborting batch, and session round-trip
    const QString extDir = temp.filePath(QStringLiteral("ext_target"));
    QDir().mkpath(extDir);
    if (!writeFile(left + QStringLiteral("/skip_me.tmp"), "tmp")
        || !writeFile(extDir + QStringLiteral("/ext.txt"), "ext")) return 1;
    const QString junctionPath = QDir::toNativeSeparators(left + QStringLiteral("/junc_dir"));
    QProcess::execute(QStringLiteral("cmd.exe"),
                      {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                       junctionPath, QDir::toNativeSeparators(extDir)});

    auto* includeEdit = dialog.findChild<QLineEdit*>(QStringLiteral("folderMergeIncludePatterns"));
    auto* excludeEdit = dialog.findChild<QLineEdit*>(QStringLiteral("folderMergeExcludePatterns"));
    auto* statusLbl = dialog.findChild<QLabel*>(QStringLiteral("folderMergeStatus"));
    if (!includeEdit || !excludeEdit || !statusLbl) return 1;
    filterCombo->setCurrentIndex(0);
    includeEdit->setText(QStringLiteral("*.txt"));
    excludeEdit->setText(QStringLiteral("*.tmp"));
    if (!QMetaObject::invokeMethod(&dialog, "analyze", Qt::DirectConnection)) return 1;
    if (!QTest::qWaitFor([&]() { return !dialog.busy(); }, 5000)) return 1;
    QCoreApplication::processEvents();
    const bool junctionCreated = QFileInfo::exists(left + QStringLiteral("/junc_dir"));
    if (junctionCreated) {
        QProcess::execute(QStringLiteral("cmd.exe"),
                          {QStringLiteral("/c"), QStringLiteral("rmdir"), junctionPath});
    }
    if (dialog.busy() || table->model()->rowCount() != 3) return 1;
    if (junctionCreated && !statusLbl->text().contains(QString::fromUtf8("符号链接"))) return 1;

    auto* diffOverview = dialog.findChild<QWidget*>(QStringLiteral("folderMergeDiffOverview"));
    if (!diffOverview || diffOverview->grab().isNull()) return 1;

    const QJsonObject st = dialog.sessionState();
    FolderMergePage restored;
    QString err;
    if (!restored.restoreState(st, &err)) return 1;
    auto* rInc = restored.findChild<QLineEdit*>(QStringLiteral("folderMergeIncludePatterns"));
    auto* rExc = restored.findChild<QLineEdit*>(QStringLiteral("folderMergeExcludePatterns"));
    if (!rInc || rInc->text() != QStringLiteral("*.txt")
        || !rExc || rExc->text() != QStringLiteral("*.tmp")) return 1;

    // Batch 4 deep interaction coverage:
    // 1. Segmented filter buttons, quick text search filter, double-click text conflict signal,
    //    real execute() merge to disk (UseLeft / UseRight / UseBase / Skip / ManualMerged), and PDF export.
    {
        const QString execBase = temp.filePath(QStringLiteral("exec_base"));
        const QString execLeft = temp.filePath(QStringLiteral("exec_left"));
        const QString execRight = temp.filePath(QStringLiteral("exec_right"));
        const QString execOut = temp.filePath(QStringLiteral("exec_out"));
        if (!writeFile(execBase + QStringLiteral("/auto.txt"), "base-auto")
            || !writeFile(execLeft + QStringLiteral("/auto.txt"), "left-auto")
            || !writeFile(execRight + QStringLiteral("/auto.txt"), "base-auto")
            || !writeFile(execBase + QStringLiteral("/pick_left.txt"), "b1")
            || !writeFile(execLeft + QStringLiteral("/pick_left.txt"), "chosen-left")
            || !writeFile(execRight + QStringLiteral("/pick_left.txt"), "r1")
            || !writeFile(execBase + QStringLiteral("/pick_right.txt"), "b2")
            || !writeFile(execLeft + QStringLiteral("/pick_right.txt"), "l2")
            || !writeFile(execRight + QStringLiteral("/pick_right.txt"), "chosen-right")
            || !writeFile(execBase + QStringLiteral("/pick_base.txt"), "chosen-base")
            || !writeFile(execLeft + QStringLiteral("/pick_base.txt"), "l3")
            || !writeFile(execRight + QStringLiteral("/pick_base.txt"), "r3")
            || !writeFile(execBase + QStringLiteral("/skip_me.txt"), "b4")
            || !writeFile(execLeft + QStringLiteral("/skip_me.txt"), "l4")
            || !writeFile(execRight + QStringLiteral("/skip_me.txt"), "r4")) {
            return 1;
        }

        FolderMergePage execDlg;
        execDlg.resize(1024, 640);
        execDlg.show();
        QCoreApplication::processEvents();
        execDlg.dropFolders({execLeft, execBase, execRight}, std::nullopt);
        auto* eOutEdit = execDlg.findChild<QLineEdit*>(QStringLiteral("folderMergeOutputPath"));
        auto* eTable = execDlg.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
        auto* eFilterEdit = execDlg.findChild<QLineEdit*>(QStringLiteral("folderMergeFilterEdit"));
        auto* eAllBtn = execDlg.findChild<QToolButton*>(QStringLiteral("folderMergeAll"));
        auto* eConfBtn = execDlg.findChild<QToolButton*>(QStringLiteral("folderMergeConflicts"));
        auto* eUseLeft = execDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseLeft"));
        auto* eUseBase = execDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseBase"));
        auto* eUseRight = execDlg.findChild<QPushButton*>(QStringLiteral("folderMergeUseRight"));
        auto* eSkip = execDlg.findChild<QPushButton*>(QStringLiteral("folderMergeSkip"));
        auto* eExecBtn = execDlg.findChild<QPushButton*>(QStringLiteral("folderMergeExecute"));
        if (!eOutEdit || !eTable || !eFilterEdit || !eAllBtn || !eConfBtn
            || !eUseLeft || !eUseBase || !eUseRight || !eSkip || !eExecBtn) {
            return 1;
        }
        eOutEdit->setText(execOut);
        execDlg.analyze();
        if (!QTest::qWaitFor([&]() {
                return !execDlg.busy() && eTable->model() && eTable->model()->rowCount() == 5;
            }, 5000)) {
            return 1;
        }

        // Segmented conflicts button narrows to 4 conflicts; text filter narrows to 1 row
        eConfBtn->click();
        QCoreApplication::processEvents();
        if (eTable->model()->rowCount() != 4) return 1;
        eFilterEdit->setText(QStringLiteral("pick_right"));
        QCoreApplication::processEvents();
        if (eTable->model()->rowCount() != 1) return 1;
        eFilterEdit->clear();
        eAllBtn->click();
        QCoreApplication::processEvents();
        if (eTable->model()->rowCount() != 5) return 1;

        // Double-click text conflict emits openTextMergeRequested with exact 5 arguments
        QString capturedRel;
        QString capturedOut;
        QObject::connect(&execDlg, &FolderMergePage::openTextMergeRequested, &execDlg,
                         [&](const QString&, const QString&, const QString&, const QString& outP, const QString& rel) {
                             capturedOut = outP;
                             capturedRel = rel;
                         });
        auto findRow = [&](const QString& rel) {
            for (int r = 0; r < eTable->model()->rowCount(); ++r) {
                if (eTable->model()->index(r, 0).data().toString() == rel) return r;
            }
            return -1;
        };
        const int rowPickLeft = findRow(QStringLiteral("pick_left.txt"));
        if (rowPickLeft < 0) return 1;
        QMetaObject::invokeMethod(eTable, "doubleClicked", Qt::DirectConnection,
                                  Q_ARG(QModelIndex, eTable->model()->index(rowPickLeft, 0)));
        QCoreApplication::processEvents();
        if (capturedRel != QStringLiteral("pick_left.txt")
            || !capturedOut.endsWith(QStringLiteral("pick_left.txt"))) {
            return 1;
        }

        // Apply per-row conflict decisions (UseLeft / UseRight / UseBase / Skip)
        auto chooseRow = [&](const QString& rel, QPushButton* btn) {
            const int r = findRow(rel);
            if (r < 0) return false;
            eTable->selectRow(r);
            QCoreApplication::processEvents();
            btn->click();
            QCoreApplication::processEvents();
            return true;
        };
        if (!chooseRow(QStringLiteral("pick_left.txt"), eUseLeft)
            || !chooseRow(QStringLiteral("pick_right.txt"), eUseRight)
            || !chooseRow(QStringLiteral("pick_base.txt"), eUseBase)
            || !chooseRow(QStringLiteral("skip_me.txt"), eSkip)) {
            return 1;
        }
        if (!eExecBtn->isEnabled()) return 1;

        // Confirm modal & execute real disk merge
        QTimer autoConfirm;
        autoConfirm.setInterval(10);
        QObject::connect(&autoConfirm, &QTimer::timeout, [&]() {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* yesBtn = box->button(QMessageBox::Yes)) {
                    yesBtn->click();
                } else {
                    box->accept();
                }
            }
        });
        autoConfirm.start();
        eExecBtn->click();
        if (!QTest::qWaitFor([&]() {
                return !execDlg.busy() && QFileInfo::exists(execOut + QStringLiteral("/pick_base.txt"));
            }, 5000)) {
            autoConfirm.stop();
            return 1;
        }
        autoConfirm.stop();

        auto readBytes = [](const QString& p) {
            QFile f(p);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        if (readBytes(execOut + QStringLiteral("/auto.txt")) != QByteArray("left-auto")
            || readBytes(execOut + QStringLiteral("/pick_left.txt")) != QByteArray("chosen-left")
            || readBytes(execOut + QStringLiteral("/pick_right.txt")) != QByteArray("chosen-right")
            || readBytes(execOut + QStringLiteral("/pick_base.txt")) != QByteArray("chosen-base")
            || QFileInfo::exists(execOut + QStringLiteral("/skip_me.txt"))) {
            return 1;
        }

        // Export PDF report
        const QString pdfPath = temp.filePath(QStringLiteral("folder_merge_report.pdf"));
        QString pdfErr;
        if (!execDlg.exportPdfReport(pdfPath, &pdfErr) || QFileInfo(pdfPath).size() <= 500) {
            return 1;
        }
    }

    return 0;
}
