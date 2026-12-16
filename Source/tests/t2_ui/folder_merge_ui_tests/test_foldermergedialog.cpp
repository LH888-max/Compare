#include "foldermergedialog.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>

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
        FolderMergeDialog contractPage;
        QString contractError;
        if (!bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError)) {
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
    FolderMergeDialog dialog(base, left, right);
    const QString outDir = temp.filePath("out");
    dialog.findChild<QLineEdit*>(QStringLiteral("folderMergeOutputPath"))->setText(outDir);
    if (!QMetaObject::invokeMethod(&dialog, "analyze", Qt::DirectConnection)) return 1;
    QElapsedTimer timer;
    timer.start();
    while (dialog.busy() && timer.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    if (dialog.busy()) return 1;
    QTableWidget* table = dialog.findChild<QTableWidget*>();
    if (!table || table->rowCount() != 3) return 1;

    // Filter to conflicts only (c1.txt and c2.txt)
    auto* filterCombo = dialog.findChild<QComboBox*>(QStringLiteral("folderMergeFilterCombo"));
    auto* useLeftBtn = dialog.findChild<QPushButton*>(QStringLiteral("folderMergeUseLeft"));
    auto* executeBtn = dialog.findChild<QPushButton*>(QStringLiteral("folderMergeExecute"));
    if (!filterCombo || !useLeftBtn || !executeBtn) return 1;
    if (executeBtn->isEnabled()) return 1; // 2 unresolved conflicts
    filterCombo->setCurrentIndex(1);
    QCoreApplication::processEvents();
    if (table->rowCount() != 2) return 1;

    // Multi-select batch decision: select both conflict rows and click UseLeft.
    table->selectAll();
    useLeftBtn->click();
    QCoreApplication::processEvents();
    if (!executeBtn->isEnabled()) return 1;

    // Round-trip callback markRelativePathMerged updates c1.txt to Merged/UseMerged.
    const QString mergedFile = outDir + QStringLiteral("/c1.txt");
    if (!writeFile(mergedFile, "manual-merged")) return 1;
    if (!dialog.markRelativePathMerged(QStringLiteral("c1.txt"), mergedFile)) return 1;
    filterCombo->setCurrentIndex(2); // Merged filter
    QCoreApplication::processEvents();
    if (table->rowCount() != 1) return 1;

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
    timer.restart();
    while (dialog.busy() && timer.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    const bool junctionCreated = QFileInfo::exists(left + QStringLiteral("/junc_dir"));
    if (junctionCreated) {
        QProcess::execute(QStringLiteral("cmd.exe"),
                          {QStringLiteral("/c"), QStringLiteral("rmdir"), junctionPath});
    }
    if (dialog.busy() || table->rowCount() != 3) return 1;
    if (junctionCreated && !statusLbl->text().contains(QString::fromUtf8("符号链接"))) return 1;

    const QJsonObject st = dialog.sessionState();
    FolderMergeDialog restored;
    QString err;
    if (!restored.restoreState(st, &err)) return 1;
    auto* rInc = restored.findChild<QLineEdit*>(QStringLiteral("folderMergeIncludePatterns"));
    auto* rExc = restored.findChild<QLineEdit*>(QStringLiteral("folderMergeExcludePatterns"));
    return (rInc && rInc->text() == QStringLiteral("*.txt")
            && rExc && rExc->text() == QStringLiteral("*.tmp")) ? 0 : 1;
}
