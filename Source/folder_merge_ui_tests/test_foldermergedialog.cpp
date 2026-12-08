#include "foldermergedialog.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLineEdit>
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
        || !writeFile(right + "/a.txt", "base")) return 1;
    FolderMergeDialog dialog(base, left, right);
    dialog.findChild<QLineEdit*>(QStringLiteral("folderMergeOutputPath"))->setText(temp.filePath("out"));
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
    return table && table->rowCount() == 1 ? 0 : 1;
}
