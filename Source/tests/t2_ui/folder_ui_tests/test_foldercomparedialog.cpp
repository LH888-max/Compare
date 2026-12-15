#include "foldercomparedialog.h"
#include "bfc_ui_test_support.h"
#include "apptheme.h"
#include "apptheme.h"
#include "pairedresultview.h"

#include <QApplication>
#include <QAction>
#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QScrollBar>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QStringList>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QColor backgroundColor(const QModelIndex& index)
{
    const QVariant background = index.data(Qt::BackgroundRole);
    if (background.canConvert<QBrush>()) {
        return background.value<QBrush>().color();
    }
    if (background.canConvert<QColor>()) {
        return background.value<QColor>();
    }
    return QColor();
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    {
        FolderCompareDialog contractPage;
        QString contractError;
        if (!require(bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString left = directory.filePath(QStringLiteral("left"));
    const QString right = directory.filePath(QStringLiteral("right"));
    QDir().mkpath(left);
    QDir().mkpath(right);
    if (!require(writeFile(left + QStringLiteral("/same.bin"), QByteArray("ok"))
                 && writeFile(right + QStringLiteral("/same.bin"), QByteArray("ok"))
                 && writeFile(left + QStringLiteral("/different.bin"), QByteArray("0123456789"))
                 && writeFile(right + QStringLiteral("/different.bin"), QByteArray("9876543210")),
                 "UI fixtures should be written")) {
        return 1;
    }

    FolderCompareDialog dialog;
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("folderRightPath"));
    QLineEdit* excludeEdit = dialog.findChild<QLineEdit*>(
        QStringLiteral("folderExcludePatterns"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("folderResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(
        QStringLiteral("folderRightResults"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("folderStatus"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("folderStartButton"));
    QComboBox* filter = dialog.findChild<QComboBox*>(QStringLiteral("folderFilter"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderExportButton"));
    QPushButton* copyToLeftButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderCopyToLeftButton"));
    QPushButton* copyToRightButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderCopyToRightButton"));
    QPushButton* moveToLeftButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderMoveToLeftButton"));
    QPushButton* moveToRightButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderMoveToRightButton"));
    QPushButton* deleteLeftButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderDeleteLeftButton"));
    QPushButton* deleteRightButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderDeleteRightButton"));
    QPushButton* renameLeftButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderRenameLeftButton"));
    QPushButton* renameRightButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderRenameRightButton"));
    QPushButton* pauseOperationsButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderPauseOperationsButton"));
    QPushButton* retryOperationsButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderRetryOperationsButton"));
    QPushButton* resumeOperationsButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderResumeOperationsButton"));
    QPushButton* discardRecoveryButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderDiscardRecoveryButton"));
    QPushButton* syncButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderSyncButton"));
    QPushButton* allButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderShowAllButton"));
    QPushButton* differencesButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderShowDifferencesButton"));
    QPushButton* sameButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderShowSameButton"));
    QPushButton* structureButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderStructureButton"));
    QPushButton* expandButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderExpandButton"));
    QPushButton* collapseButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderCollapseButton"));
    QPushButton* refreshButton = dialog.findChild<QPushButton*>(
        QStringLiteral("folderRefreshButton"));
    QPlainTextEdit* logView = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("folderLog"));
    QCheckBox* modifiedTimeCheck = dialog.findChild<QCheckBox*>(
        QStringLiteral("folderCompareModifiedTime"));
    QSpinBox* modifiedTimeTolerance = dialog.findChild<QSpinBox*>(
        QStringLiteral("folderModifiedTimeTolerance"));
    QToolButton* advancedToggle = dialog.findChild<QToolButton*>(
        QStringLiteral("folderAdvancedToggle"));
    QMenuBar* menuBar = dialog.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
    QWidget* advancedOptions = dialog.findChild<QWidget*>(
        QStringLiteral("folderAdvancedOptions"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("folderPairedResults"));
    QPushButton* previousDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedPreviousDifference"));
    QPushButton* nextDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedNextDifference"));
    QLabel* differencePosition = dialog.findChild<QLabel*>(
        QStringLiteral("pairedDifferencePosition"));
    if (!require(leftEdit && rightEdit && excludeEdit && table && rightTable
                 && status && start
                 && filter && exportButton && copyToLeftButton && copyToRightButton
                 && syncButton && modifiedTimeCheck && modifiedTimeTolerance,
                  "folder dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(advancedToggle && advancedOptions && pairedResults && previousDifference
                 && nextDifference && differencePosition && allButton
                 && differencesButton && sameButton && structureButton
                 && expandButton && collapseButton && refreshButton && logView,
                 "folder workflow and difference navigation should be discoverable")) {
        return 1;
    }
    const QStringList expectedMenuTitles = {
        QString::fromUtf8("会话(S)"),
        QString::fromUtf8("文件(F)"),
        QString::fromUtf8("编辑(E)"),
        QString::fromUtf8("搜索(R)"),
        QString::fromUtf8("视图(V)"),
        QString::fromUtf8("工具(T)"),
        QString::fromUtf8("帮助(H)")
    };
    QStringList actualMenuTitles;
    if (menuBar) {
        for (QAction* menuAction : menuBar->actions()) {
            actualMenuTitles.append(menuAction->text());
        }
    }
    if (!require(menuBar && actualMenuTitles == expectedMenuTitles,
                 "folder session shell should keep the fixed menu titles and order")) {
        return 1;
    }
    if (!require(moveToLeftButton && moveToRightButton
                     && deleteLeftButton && deleteRightButton
                     && renameLeftButton && renameRightButton
                     && pauseOperationsButton && retryOperationsButton
                     && resumeOperationsButton && discardRecoveryButton,
                 "V3.66 file operation and recovery commands should be discoverable")) {
        return 1;
    }
    if (!require(allButton->isChecked() && structureButton->isChecked()
                 && logView->isReadOnly() && logView->maximumHeight() <= 82,
                 "folder comparison should default to All and Structure with a compact read-only log")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                      && table->model() == rightTable->model()
                      && table->selectionModel() == rightTable->selectionModel()
                      && table->selectionMode() == QAbstractItemView::ExtendedSelection
                      && rightTable->selectionMode() == QAbstractItemView::ExtendedSelection
                      && table->model()->objectName() == QStringLiteral("folderResultsModel"),
                  "folder results should use aligned paired views with batch selection")) {
        return 1;
    }
    if (!require(!advancedOptions->isVisible()
                     && dialog.minimumWidth() == 760,
                 "advanced options should start collapsed in the compact window")) {
        return 1;
    }
    dialog.resize(760, 520);
    dialog.show();
    QApplication::processEvents();
    if (!require(qAbs(leftEdit->geometry().center().y()
                      - rightEdit->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2
                     && table->columnWidth(0) >= 64
                     && rightTable->columnWidth(1) >= 48,
                 "compact folder layout should keep both paths on one row and results dominant")) {
        return 1;
    }
    if (!require(!modifiedTimeCheck->isChecked()
                 && modifiedTimeTolerance->value() == 0
                 && modifiedTimeTolerance->maximum() == 315360000,
                 "timestamp controls should preserve default folder comparison behavior")) {
        return 1;
    }

    leftEdit->setText(left);
    rightEdit->setText(right);
    if (!require(writeFile(left + QStringLiteral("/ignored.tmp"), QByteArray("left-temp"))
                 && writeFile(right + QStringLiteral("/ignored.tmp"), QByteArray("right-temp")),
                 "excluded UI fixtures should be written")) {
        return 1;
    }
    excludeEdit->setText(QStringLiteral("*.tmp"));
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                  "folder comparison should start through the dialog")) {
        return 1;
    }
    const bool timestampDisabled = !modifiedTimeCheck->isEnabled()
        && !modifiedTimeTolerance->isEnabled();

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (table->model()->rowCount() == 2 && start->isEnabled()) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    int failures = 0;
    failures += !require(table->model()->rowCount() == 2 && start->isEnabled(),
                         "background folder results should reach the table");
    failures += !require(timestampDisabled
                         && modifiedTimeCheck->isEnabled()
                         && modifiedTimeTolerance->isEnabled(),
                         "timestamp controls should be locked only while comparison runs");
    failures += !require(status->text().contains(QString::fromUtf8("文件夹比较完成")),
                         "dialog should report completion");
    QToolButton* logToggle = dialog.findChild<QToolButton*>(
        QStringLiteral("folderLogToggle"));
    failures += !require(logToggle && !logView->isVisible()
                         && logToggle->text().contains(QString::fromUtf8("日志 (")),
                         "V5.5-U3b folder log drawer should start collapsed with a status bar toggle");
    if (logToggle) {
        logToggle->click();
        QApplication::processEvents();
        failures += !require(logView->isVisible() && logToggle->isChecked(),
                             "clicking folder log toggle should expand the log drawer");
        logToggle->click();
        QApplication::processEvents();
        failures += !require(!logView->isVisible() && !logToggle->isChecked(),
                             "clicking folder log toggle again should collapse the log drawer");
    }
    failures += !require(logView->toPlainText().contains(QString::fromUtf8("开始比较"))
                         && logView->toPlainText().contains(QString::fromUtf8("比较完成"))
                         && expandButton->isEnabled() && collapseButton->isEnabled()
                         && refreshButton->isEnabled(),
                         "folder log and structure commands should become available after comparison");
    failures += !require(table->model()->index(0, 0).data(PairedResultView::BadgeRole).toInt() > 0
                         && !table->model()->index(0, 1).data(Qt::DecorationRole).isNull(),
                         "V5.5-U3b folder rows should provide status badge role and file/folder icons");
    failures += !require(filter->isEnabled() && exportButton->isEnabled(),
                         "filter and report export should enable after completion");
    failures += !require(syncButton->isEnabled(),
                         "bidirectional sync review should enable when differences exist");
    failures += !require(table->model()->columnCount() == 8
                         && table->model()->headerData(2, Qt::Horizontal).toString()
                                == QString::fromUtf8("大小")
                         && table->model()->headerData(3, Qt::Horizontal).toString()
                                == QString::fromUtf8("大小")
                         && !table->model()->index(0, 4).data().toString().isEmpty()
                         && !table->model()->index(0, 6).data().toString().isEmpty(),
                         "folder results should show timestamps and synchronization advice");
    const bool darkPalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor expectedEqualBg = darkPalette ? QColor(24, 48, 36) : QColor(225, 245, 230);
    const QColor expectedDiffBg = darkPalette ? QColor(62, 30, 36) : QColor(255, 225, 228);
    bool sawEqualColor = false;
    bool sawDifferentColor = false;
    for (int row = 0; row < table->model()->rowCount(); ++row) {
        const QString statusText = table->model()->index(row, 0).data().toString();
        const QColor statusColor = backgroundColor(table->model()->index(row, 0));
        if (statusText == QString::fromUtf8("相同")) {
            sawEqualColor = sawEqualColor || statusColor == expectedEqualBg;
        } else if (statusText == QString::fromUtf8("不同")) {
            sawDifferentColor = sawDifferentColor || statusColor == expectedDiffBg;
        }
    }
    failures += !require(sawEqualColor && sawDifferentColor,
                         "folder result colors should distinguish equal and different rows");
    failures += !require(table->isColumnHidden(3) && table->isColumnHidden(5)
                         && table->isColumnHidden(6) && table->isColumnHidden(7)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(2)
                         && rightTable->isColumnHidden(4)
                         && rightTable->isColumnHidden(7)
                         && table->model()->index(0, 1).data(Qt::ToolTipRole)
                                .toString().contains(QString::fromUtf8("同步建议")),
                         "folder panes should avoid repeated common columns and retain details in tooltips");
    failures += !require(previousDifference->isEnabled()
                         && nextDifference->isEnabled()
                         && table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(QString::fromUtf8("差异 1 / 1")),
                         "folder comparison should open on the first available difference");
    table->sortByColumn(2, Qt::AscendingOrder);
    failures += !require(table->model()->index(0, 2).data().toString() == QStringLiteral("2 B")
                         && table->model()->index(1, 2).data().toString() == QStringLiteral("10 B"),
                         "folder sizes should sort by byte count rather than formatted text");
    const QString sortCaptureDir = qEnvironmentVariable("COMPARE_SORT_CAPTURE_DIR");
    if (!sortCaptureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 sortCaptureDir + QStringLiteral("/folder_size_ascending.png")),
                             "numeric folder sort capture should be saved");
    }
    table->sortByColumn(2, Qt::DescendingOrder);
    failures += !require(table->model()->index(0, 2).data().toString() == QStringLiteral("10 B")
                         && table->model()->index(1, 2).data().toString() == QStringLiteral("2 B"),
                         "folder size descending sort should reverse the numeric order");
    table->sortByColumn(0, Qt::AscendingOrder);
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() == rightTable->currentIndex().row()
                         && table->model()->index(table->currentIndex().row(), 0)
                                .data(Qt::UserRole + 1).toBool()
                         && differencePosition->text().contains(QString::fromUtf8("差异 1 / 1")),
                         "next difference should select the same highlighted row on both sides");
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/folder.png")),
                             "populated folder capture should be saved");
    }
    table->verticalScrollBar()->setRange(0, 100);
    rightTable->verticalScrollBar()->setRange(0, 100);
    table->verticalScrollBar()->setValue(37);
    failures += !require(rightTable->verticalScrollBar()->value() == 37,
                         "paired folder views should synchronize vertical scrolling");
    table->clearSelection();
    QApplication::processEvents();
    failures += !require(!copyToLeftButton->isEnabled() && !copyToRightButton->isEnabled(),
                         "copy actions should require an explicit selection");
    table->selectRow(0);
    QApplication::processEvents();
    failures += !require(renameLeftButton->isEnabled() && renameRightButton->isEnabled(),
                         "single common-file selection should enable explicit-side rename");
    table->selectionModel()->select(table->model()->index(1, 0),
                                    QItemSelectionModel::Select | QItemSelectionModel::Rows);
    QApplication::processEvents();
    failures += !require(table->selectionModel()->selectedRows().size() == 2
                          && rightTable->selectionModel()->selectedRows().size() == 2
                          && copyToLeftButton->isEnabled() && copyToRightButton->isEnabled()
                          && moveToLeftButton->isEnabled() && moveToRightButton->isEnabled()
                          && deleteLeftButton->isEnabled() && deleteRightButton->isEnabled()
                          && renameLeftButton->isEnabled() && renameRightButton->isEnabled(),
                          "batch selection should enable copy, move, delete and batch rename");
    QImage selectionImage(table->viewport()->size(), QImage::Format_RGB32);
    table->viewport()->render(&selectionImage);
    const QRect currentRect = table->visualRect(table->model()->index(0, 0));
    const QRect additionalRect = table->visualRect(table->model()->index(1, 0));
    const bool selDark = table->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor currentBarColor = selectionImage.pixelColor(currentRect.topLeft() + QPoint(1, 3));
    const QColor currentColor = selectionImage.pixelColor(
        QPoint(currentRect.right() - 2, currentRect.top() + 2));
    const QColor additionalColor = selectionImage.pixelColor(
        additionalRect.topLeft() + QPoint(3, 3));
    failures += !require(currentBarColor == apptheme::accentColor(selDark)
                          && currentColor == apptheme::accentSoftColor(selDark)
                          && additionalColor == table->palette().color(QPalette::Highlight)
                          && additionalColor != currentColor,
                          "batch selection should distinguish the accent current row from additional selections");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/folder_batch_selection.png")),
                             "folder batch selection capture should be saved");
    }
    bool confirmedTwoFiles = false;
    QTimer::singleShot(0, [&]() {
        QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box) {
            confirmedTwoFiles = box->text().contains(QString::fromUtf8("2 个文件"));
            box->done(QMessageBox::No);
        }
    });
    copyToRightButton->click();
    failures += !require(confirmedTwoFiles,
                          "batch copy confirmation should report both selected files");
    table->clearSelection();

    filter->setCurrentIndex(1);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 1
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("不同"),
                         "difference filter should hide equal rows");
    failures += !require(differencesButton->isChecked(),
                         "difference filter should synchronize the direct Diffs command state");
    filter->setCurrentIndex(2);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 1
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("相同"),
                         "equal filter should hide differences");
    failures += !require(sameButton->isChecked(),
                         "equal filter should synchronize the direct Same command state");
    filter->setCurrentIndex(5);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 0
                         && table->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果")
                         && rightTable->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果"),
                         "empty folder filter should explain the blank paired result");
    const QString emptyCaptureDir = qEnvironmentVariable("COMPARE_EMPTY_CAPTURE_DIR");
    if (!emptyCaptureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 emptyCaptureDir
                                     + QStringLiteral("/folder_filter_empty.png")),
                             "empty folder filter capture should be saved");
    }
    filter->setCurrentIndex(0);
    QApplication::processEvents();

    bool opened = false;
    QString openedLeft;
    QString openedRight;
    QObject::connect(&dialog, &FolderCompareDialog::openFilesRequested,
                     [&](const QString& leftPath, const QString& rightPath) {
        opened = true;
        openedLeft = leftPath;
        openedRight = rightPath;
    });
    QMetaObject::invokeMethod(&dialog,
                              "openSelectedFile",
                              Qt::DirectConnection,
                              Q_ARG(int, 0),
                              Q_ARG(int, 0));
    failures += !require(opened && !openedLeft.isEmpty() && !openedRight.isEmpty(),
                         "double-click handler should hand a common file pair to the main window");

    QTemporaryDir orphanDirectory;
    failures += !require(orphanDirectory.isValid(),
                         "orphan color temporary directory should be valid");
    const QString orphanLeft = orphanDirectory.filePath(QStringLiteral("left"));
    const QString orphanRight = orphanDirectory.filePath(QStringLiteral("right"));
    QDir().mkpath(orphanLeft);
    QDir().mkpath(orphanRight);
    failures += !require(writeFile(orphanLeft + QStringLiteral("/left-only.bin"),
                                   QByteArray("left"))
                         && writeFile(orphanRight + QStringLiteral("/right-only.bin"),
                                      QByteArray("right")),
                         "orphan color fixtures should be written");
    FolderCompareDialog orphanDialog;
    QLineEdit* orphanLeftEdit = orphanDialog.findChild<QLineEdit*>(
        QStringLiteral("folderLeftPath"));
    QLineEdit* orphanRightEdit = orphanDialog.findChild<QLineEdit*>(
        QStringLiteral("folderRightPath"));
    QPushButton* orphanStart = orphanDialog.findChild<QPushButton*>(
        QStringLiteral("folderStartButton"));
    QTableView* orphanTable = orphanDialog.findChild<QTableView*>(
        QStringLiteral("folderResults"));
    failures += !require(orphanLeftEdit && orphanRightEdit && orphanStart && orphanTable,
                         "orphan color dialog controls should be discoverable");
    if (orphanLeftEdit && orphanRightEdit && orphanStart && orphanTable) {
        orphanLeftEdit->setText(orphanLeft);
        orphanRightEdit->setText(orphanRight);
        orphanDialog.show();
        QApplication::processEvents();
        failures += !require(QMetaObject::invokeMethod(&orphanDialog,
                                                       "startCompare",
                                                       Qt::DirectConnection),
                             "orphan color comparison should start through the dialog");
        QEventLoop orphanLoop;
        QTimer orphanTimeout;
        orphanTimeout.setSingleShot(true);
        orphanTimeout.setInterval(5000);
        QObject::connect(&orphanTimeout,
                         &QTimer::timeout,
                         &orphanLoop,
                         &QEventLoop::quit);
        QTimer orphanPoll;
        orphanPoll.setInterval(20);
        QObject::connect(&orphanPoll, &QTimer::timeout, [&]() {
            if (orphanTable->model()->rowCount() == 2 && orphanStart->isEnabled()) {
                orphanLoop.quit();
            }
        });
        orphanTimeout.start();
        orphanPoll.start();
        orphanLoop.exec();

        bool sawLeftOnlyColor = false;
        bool sawRightOnlyColor = false;
        bool sawLeftMissingRole = false;
        bool sawRightMissingRole = false;
        const bool darkOrphanPalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
        const QColor leftOnlyColor = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, darkOrphanPalette);
        const QColor rightOnlyColor = apptheme::diffColor(apptheme::DiffColorRole::RightOnly, darkOrphanPalette);
        for (int row = 0; row < orphanTable->model()->rowCount(); ++row) {
            const QString statusText =
                orphanTable->model()->index(row, 0).data().toString();
            const QColor statusColor =
                backgroundColor(orphanTable->model()->index(row, 0));
            const int missingSide =
                orphanTable->model()->index(row, 1).data(PairedResultView::MissingSideRole).toInt();
            if (statusText == QString::fromUtf8("仅左侧")) {
                sawLeftOnlyColor = statusColor == leftOnlyColor;
                sawRightMissingRole = (missingSide == 2);
            } else if (statusText == QString::fromUtf8("仅右侧")) {
                sawRightOnlyColor = statusColor == rightOnlyColor;
                sawLeftMissingRole = (missingSide == 1);
            }
        }
        failures += !require(sawLeftOnlyColor && sawRightOnlyColor,
                             "folder result colors should distinguish orphan rows");
        failures += !require(sawLeftMissingRole && sawRightMissingRole,
                             "folder model should expose MissingSideRole for blank-side orphan rendering");

        QPushButton* syncPreviewButton = orphanDialog.findChild<QPushButton*>(
            QStringLiteral("folderSyncButton"));
        QWidget* syncPreview = orphanDialog.findChild<QWidget*>(
            QStringLiteral("folderSyncPreview"));
        QComboBox* syncOperation = orphanDialog.findChild<QComboBox*>(
            QStringLiteral("folderSyncOperation"));
        QLabel* syncSummary = orphanDialog.findChild<QLabel*>(
            QStringLiteral("folderSyncSummary"));
        QPushButton* syncAccept = orphanDialog.findChild<QPushButton*>(
            QStringLiteral("folderSyncAccept"));
        QPushButton* syncCancelPreview = orphanDialog.findChild<QPushButton*>(
            QStringLiteral("folderSyncCancelPreview"));
        QPushButton* syncNow = orphanDialog.findChild<QPushButton*>(
            QStringLiteral("folderSyncNow"));
        failures += !require(syncPreviewButton && syncPreview && syncOperation
                                 && syncSummary && syncAccept
                                 && syncCancelPreview && syncNow,
                             "Folder Sync preview controls should be discoverable");
        if (syncPreviewButton && syncPreview && syncOperation && syncSummary
            && syncAccept && syncCancelPreview && syncNow) {
            syncPreviewButton->click();
            QApplication::processEvents();
            failures += !require(syncPreview->isVisible()
                                     && syncSummary->text().contains(QStringLiteral("A → B 1"))
                                     && syncSummary->text().contains(QStringLiteral("B → A 1"))
                                     && syncSummary->palette().color(QPalette::WindowText)
                                            == QColor(QStringLiteral("#183247"))
                                     && !syncNow->isEnabled(),
                                 "Folder Sync should show a readable bidirectional preview before execution");
            syncOperation->setCurrentIndex(1);
            failures += !require(syncSummary->text().contains(QStringLiteral("执行 1 个")),
                                 "direction selection should immediately recalculate the preview");
            syncOperation->setCurrentIndex(3);
            failures += !require(syncSummary->text().contains(QStringLiteral("删除 B 1"))
                                     && syncSummary->text().contains(
                                         QString::fromUtf8("系统回收站")),
                                 "mirror-to-right preview should expose destructive delete semantics");
            syncOperation->setCurrentIndex(1);
            syncAccept->click();
            failures += !require(syncNow->isEnabled()
                                     && syncSummary->text().contains(QStringLiteral("预览已接受")),
                                 "Accept should explicitly unlock Sync Now");
            const QString syncCaptureDir = qEnvironmentVariable("COMPARE_SYNC_CAPTURE_DIR");
            if (!syncCaptureDir.isEmpty()) {
                failures += !require(orphanDialog.grab().save(
                                         syncCaptureDir
                                             + QStringLiteral("/folder_sync_preview.png")),
                                     "Folder Sync preview capture should be saved");
                if (qEnvironmentVariableIntValue("COMPARE_SYNC_CAPTURE_COMPACT") == 1) {
                    orphanDialog.resize(760, 520);
                    QApplication::processEvents();
                    failures += !require(syncPreview->isVisible()
                                             && syncOperation->isVisible()
                                             && syncAccept->isVisible()
                                             && syncCancelPreview->isVisible()
                                             && syncNow->isVisible()
                                             && orphanDialog.grab().save(
                                                 syncCaptureDir
                                                     + QStringLiteral(
                                                         "/folder_sync_preview_760x520.png")),
                                         "760x520 Folder Sync preview should remain visible and be saved");
                }
            }
            syncCancelPreview->click();
            failures += !require(!syncPreview->isVisible() && !syncNow->isEnabled(),
                                 "Cancel preview should close it without executing files");
            syncPreviewButton->click();
            syncAccept->click();
            const QString appeared = QDir(orphanRight).filePath("left-only.bin");
            failures += !require(writeFile(appeared, "created after preview"), "write late target");
            bool warned = false;
            QTimer dismiss;
            dismiss.setSingleShot(true);
            QObject::connect(&dismiss, &QTimer::timeout, [&] {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    warned = box->text().contains(QStringLiteral("重新比较并预览"));
                    box->accept();
                }
            });
            dismiss.start(0);
            syncNow->click();
            QFile retained(appeared);
            failures += !require(warned && retained.open(QIODevice::ReadOnly)
                                 && retained.readAll() == "created after preview",
                                 "accepted preview may not overwrite a newly created destination");
        }
    }

    QTemporaryDir treeDirectory;
    const QString treeLeft = treeDirectory.filePath(QStringLiteral("left"));
    const QString treeRight = treeDirectory.filePath(QStringLiteral("right"));
    QDir().mkpath(treeLeft + QStringLiteral("/src/core"));
    QDir().mkpath(treeRight + QStringLiteral("/src/core"));
    failures += !require(writeFile(treeLeft + QStringLiteral("/src/core/value.bin"),
                                   QByteArray("left"))
                         && writeFile(treeRight + QStringLiteral("/src/core/value.bin"),
                                      QByteArray("right")),
                         "nested folder fixtures should be written");
    FolderCompareDialog treeDialog;
    QLineEdit* treeLeftEdit = treeDialog.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"));
    QLineEdit* treeRightEdit = treeDialog.findChild<QLineEdit*>(QStringLiteral("folderRightPath"));
    QPushButton* treeStart = treeDialog.findChild<QPushButton*>(QStringLiteral("folderStartButton"));
    QTableView* treeView = treeDialog.findChild<QTableView*>(QStringLiteral("folderResults"));
    QPushButton* treeStructure = treeDialog.findChild<QPushButton*>(QStringLiteral("folderStructureButton"));
    QPushButton* treeExpand = treeDialog.findChild<QPushButton*>(QStringLiteral("folderExpandButton"));
    QPushButton* treeCollapse = treeDialog.findChild<QPushButton*>(QStringLiteral("folderCollapseButton"));
    treeLeftEdit->setText(treeLeft);
    treeRightEdit->setText(treeRight);
    QMetaObject::invokeMethod(&treeDialog, "startCompare", Qt::DirectConnection);
    QEventLoop treeLoop;
    QTimer treePoll;
    treePoll.setInterval(20);
    QObject::connect(&treePoll, &QTimer::timeout, [&]() {
        if (treeStart->isEnabled() && treeView->model()->rowCount() == 3) {
            treeLoop.quit();
        }
    });
    QTimer::singleShot(5000, &treeLoop, &QEventLoop::quit);
    treePoll.start();
    treeLoop.exec();
    failures += !require(treeView->model()->rowCount() == 3
                         && treeView->model()->index(0, 1).data().toString().contains(QStringLiteral("src"))
                         && treeView->model()->index(1, 1).data().toString().contains(QStringLiteral("core")),
                         "Structure should show nested folders in place on both aligned panes");
    const QString treeCaptureDir = qEnvironmentVariable("COMPARE_TREE_CAPTURE_DIR");
    if (!treeCaptureDir.isEmpty()) {
        treeDialog.show();
        QApplication::processEvents();
        failures += !require(treeDialog.grab().save(
                                 treeCaptureDir + QStringLiteral("/folder_structure.png")),
                             "nested folder structure capture should be saved");
    }
    treeCollapse->click();
    failures += !require(treeView->model()->rowCount() == 1,
                         "Collapse should retain only the top-level folder row");
    treeExpand->click();
    failures += !require(treeView->model()->rowCount() == 3,
                         "Expand should restore all nested folder and file rows");
    treeStructure->click();
    failures += !require(treeView->model()->rowCount() == 1
                         && treeView->model()->index(0, 1).data().toString()
                                == QStringLiteral("src/core/value.bin"),
                         "Structure off should show the complete relative-path list");

    // Directory-tree batch copy and batch rename tests (F2a-1).
    {
        QTemporaryDir batchDir;
        const QString bLeft = batchDir.filePath(QStringLiteral("left"));
        const QString bRight = batchDir.filePath(QStringLiteral("right"));
        QDir().mkpath(bLeft + QStringLiteral("/pkg/sub"));
        QDir().mkpath(bRight);
        failures += !require(writeFile(bLeft + QStringLiteral("/pkg/sub/a.txt"), "A1")
                             && writeFile(bLeft + QStringLiteral("/pkg/sub/b.txt"), "B2"),
                             "directory batch fixtures should be written");
        FolderCompareDialog batchDialog;
        auto* blEdit = batchDialog.findChild<QLineEdit*>(QStringLiteral("folderLeftPath"));
        auto* brEdit = batchDialog.findChild<QLineEdit*>(QStringLiteral("folderRightPath"));
        auto* bStart = batchDialog.findChild<QPushButton*>(QStringLiteral("folderStartButton"));
        auto* bTable = batchDialog.findChild<QTableView*>(QStringLiteral("folderResults"));
        auto* bCopyR = batchDialog.findChild<QPushButton*>(QStringLiteral("folderCopyToRightButton"));
        auto* bRenL = batchDialog.findChild<QPushButton*>(QStringLiteral("folderRenameLeftButton"));
        blEdit->setText(bLeft);
        brEdit->setText(bRight);
        QMetaObject::invokeMethod(&batchDialog, "startCompare", Qt::DirectConnection);
        QEventLoop loop;
        QTimer poll;
        poll.setInterval(20);
        QObject::connect(&poll, &QTimer::timeout, [&]() {
            if (bStart->isEnabled() && bTable->model()->rowCount() == 4) loop.quit();
        });
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        poll.start();
        loop.exec();

        // Select top-level folder row "pkg" (row 0, UserRole == -1): batch actions must enable.
        bTable->selectRow(0);
        QApplication::processEvents();
        failures += !require(bTable->model()->index(0, 0).data(Qt::UserRole).toInt() == -1
                             && bCopyR->isEnabled() && bRenL->isEnabled(),
                             "selecting a folder tree node should enable batch copy and batch rename");

        // Trigger directory batch copy to right and auto-accept confirmation dialog.
        QTimer confirmTimer;
        QObject::connect(&confirmTimer, &QTimer::timeout, [&]() {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* yesBtn = box->button(QMessageBox::Yes)) yesBtn->click();
            }
        });
        confirmTimer.start(25);
        bCopyR->click();
        QEventLoop copyLoop;
        QTimer copyPoll;
        copyPoll.setInterval(25);
        QObject::connect(&copyPoll, &QTimer::timeout, [&]() {
            if (!batchDialog.busy()
                && QFileInfo::exists(bRight + QStringLiteral("/pkg/sub/a.txt"))
                && QFileInfo::exists(bRight + QStringLiteral("/pkg/sub/b.txt"))) {
                copyLoop.quit();
            }
        });
        QTimer::singleShot(5000, &copyLoop, &QEventLoop::quit);
        copyPoll.start();
        copyLoop.exec();
        confirmTimer.stop();
        failures += !require(QFileInfo::exists(bRight + QStringLiteral("/pkg/sub/a.txt"))
                             && QFileInfo::exists(bRight + QStringLiteral("/pkg/sub/b.txt")),
                             "folder tree batch copy should copy all files under selected directory");

        // Trigger batch rename on folder node "pkg" (2 files on left) with prefix "ren_".
        bTable->selectRow(0);
        QApplication::processEvents();
        QTimer renameTimer;
        bool previewSeen = false;
        QObject::connect(&renameTimer, &QTimer::timeout, [&]() {
            if (auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                if (dlg->objectName() == QLatin1String("batchRenameDialog")) {
                    auto* prefix = dlg->findChild<QLineEdit*>(QStringLiteral("batchRenamePrefix"));
                    auto* accept = dlg->findChild<QPushButton*>(QStringLiteral("batchRenameAccept"));
                    if (prefix && accept) {
                        if (prefix->text() != QLatin1String("ren_")) {
                            prefix->setText(QStringLiteral("ren_"));
                            QApplication::processEvents();
                        }
                        if (accept->isEnabled()) {
                            previewSeen = true;
                            accept->click();
                        }
                    }
                }
            }
        });
        renameTimer.start(25);
        bRenL->click();
        QEventLoop renLoop;
        QTimer renPoll;
        renPoll.setInterval(25);
        QObject::connect(&renPoll, &QTimer::timeout, [&]() {
            if (!batchDialog.busy()
                && QFileInfo::exists(bLeft + QStringLiteral("/pkg/sub/ren_a.txt"))
                && QFileInfo::exists(bLeft + QStringLiteral("/pkg/sub/ren_b.txt"))) {
                renLoop.quit();
            }
        });
        QTimer::singleShot(5000, &renLoop, &QEventLoop::quit);
        renPoll.start();
        renLoop.exec();
        renameTimer.stop();
        failures += !require(previewSeen
                             && QFileInfo::exists(bLeft + QStringLiteral("/pkg/sub/ren_a.txt"))
                             && QFileInfo::exists(bLeft + QStringLiteral("/pkg/sub/ren_b.txt"))
                             && !QFileInfo::exists(bLeft + QStringLiteral("/pkg/sub/a.txt")),
                             "batch rename dialog should preview and rename all files under folder node");

        // v6.1.0-3: Select orphans, FolderFilterBar history persistence, and Sync conflict combo UAF safety
        const int orphanCount = batchDialog.selectOrphans(false);
        failures += !require(orphanCount >= 2,
                             "selectOrphans(false) should select left-only files");
        auto* quickFilter = batchDialog.findChild<QLineEdit*>(QStringLiteral("folderQuickFilter"));
        if (quickFilter) {
            quickFilter->setText(QStringLiteral("*.txt"));
            QMetaObject::invokeMethod(quickFilter, "returnPressed", Qt::DirectConnection);
        }
        FolderCompareDialog historyCheck;
        auto* historyCombo = historyCheck.findChild<QComboBox*>(QStringLiteral("folderQuickFilterCombo"));
        failures += !require(historyCombo && historyCombo->findText(QStringLiteral("*.txt")) >= 0,
                             "FolderFilterBar should persist filter history across instances via QSettings");
    }

    // --- v6.3.0-2: Folder rules (structured JSON + ignore regex), incremental subset refresh, cascade HTML & multi-file patch ---
    {
        QTemporaryDir v63Dir;
        failures += !require(v63Dir.isValid(), "v6.3 folder temp dir should be valid");
        const QString fLeft = v63Dir.filePath(QStringLiteral("v63_fleft"));
        const QString fRight = v63Dir.filePath(QStringLiteral("v63_fright"));
        QDir().mkpath(fLeft + QStringLiteral("/sub"));
        QDir().mkpath(fRight + QStringLiteral("/sub"));
        failures += !require(writeFile(fLeft + QStringLiteral("/cfg.json"), QByteArray("{\"b\":2,\"a\":1}\n"))
                             && writeFile(fRight + QStringLiteral("/cfg.json"), QByteArray("{\"a\": 1, \"b\": 2}\n"))
                             && writeFile(fLeft + QStringLiteral("/sub/code.txt"), QByteArray("hello\nold\n"))
                             && writeFile(fRight + QStringLiteral("/sub/code.txt"), QByteArray("hello\nnew\n")),
                             "v6.3 folder UI fixtures should be written");

        FolderCompareDialog v63Folder;
        v63Folder.setInputPath(false, fLeft);
        v63Folder.setInputPath(true, fRight);
        auto* rulesChk = v63Folder.findChild<QCheckBox*>(QStringLiteral("folderCompareRules"));
        auto* structChk = v63Folder.findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
        auto* regexEd = v63Folder.findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
        failures += !require(rulesChk && structChk && regexEd,
                             "FolderCompareDialog should expose rules structured checkbox and ignore regex edit");
        if (rulesChk && structChk && regexEd) {
            rulesChk->setChecked(true);
            structChk->setChecked(true);
            regexEd->setText(QStringLiteral("\\b\\d{4}-\\d{2}-\\d{2}\\b"));
        }
        v63Folder.recompare();
        failures += !require(QTest::qWaitFor([&v63Folder]() { return !v63Folder.busy(); }, 5000),
                             "v6.3 folder comparison should complete");
        failures += !require(v63Folder.findByRel(QStringLiteral("cfg.json")).status == foldercompare::Equal
                             && v63Folder.findByRel(QStringLiteral("sub/code.txt")).status == foldercompare::Different,
                             "structured JSON rule should classify cfg.json Equal while sub/code.txt remains Different");

        // Export cascade HTML and multi-file patch from FolderCompareDialog
        const QString cascadePath = v63Dir.filePath(QStringLiteral("v63_cascade.html"));
        const QString patchPath = v63Dir.filePath(QStringLiteral("v63_folder.patch"));
        QString exportErr;
        failures += !require(v63Folder.exportCascadeHtmlReportTo(cascadePath, &exportErr)
                             && QFileInfo::exists(cascadePath),
                             "exportCascadeHtmlReportTo should write cascade HTML report");
        failures += !require(v63Folder.exportFolderPatchTo(patchPath, &exportErr)
                             && QFileInfo::exists(patchPath),
                             "exportFolderPatchTo should write multi-file unified patch");

        // Mutate sub/code.txt on disk and run incremental subset refresh
        failures += !require(writeFile(fLeft + QStringLiteral("/sub/code.txt"), QByteArray("hello\nnew\n")),
                             "update left code.txt for incremental refresh");
        failures += !require(v63Folder.refreshRelativePaths({QStringLiteral("sub/code.txt")}, {}),
                             "refreshRelativePaths should start async subset refresh");
        failures += !require(QTest::qWaitFor([&v63Folder]() { return !v63Folder.busy(); }, 5000),
                             "incremental subset refresh should finish");
        failures += !require(v63Folder.findByRel(QStringLiteral("sub/code.txt")).status == foldercompare::Equal,
                             "incremental subset refresh should update sub/code.txt status to Equal in-place");

        // Session state round-trip for new folder rule fields
        const QJsonObject fState = v63Folder.sessionState();
        FolderCompareDialog restoredFolder;
        QString restoreErr;
        failures += !require(restoredFolder.restoreState(fState, &restoreErr),
                             "FolderCompareDialog::restoreState should succeed with v6.3 rule fields");
        auto* rStruct = restoredFolder.findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
        auto* rRegex = restoredFolder.findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
        failures += !require(rStruct && rStruct->isChecked()
                             && rRegex && rRegex->text() == QStringLiteral("\\b\\d{4}-\\d{2}-\\d{2}\\b"),
                             "folderRulesStructured and folderRulesIgnoreRegex should round-trip through sessionState");

        // v6.4.0 P0 regression: right-click context menu Copy To Right / Copy To Left direction
        const QString ctxLeftFile = fLeft + QStringLiteral("/ctx_left_only.txt");
        const QString ctxRightFile = fRight + QStringLiteral("/ctx_right_only.txt");
        failures += !require(writeFile(ctxLeftFile, QByteArray("from-left-ctx"))
                             && writeFile(ctxRightFile, QByteArray("from-right-ctx")),
                             "v6.4 context-menu copy direction fixtures should be written");
        v63Folder.show();
        QApplication::processEvents();
        v63Folder.recompare();
        failures += !require(QTest::qWaitFor([&v63Folder]() { return !v63Folder.busy(); }, 5000),
                             "v6.4 folder recompare should complete before context menu test");
        auto* ctxTable = v63Folder.findChild<QTableView*>(QStringLiteral("folderResults"));
        auto* paired = v63Folder.findChild<PairedResultView*>();
        QTableView* leftPaneView = paired ? paired->leftView() : nullptr;
        failures += !require(ctxTable && ctxTable->model() && leftPaneView,
                             "folderResults table view and PairedResultView should exist for context menu test");
        const auto triggerCtxCopy = [&](const QString& needleName, const QString& actionNeedle) -> bool {
            int targetRow = -1;
            for (int r = 0; r < ctxTable->model()->rowCount(); ++r) {
                for (int c = 0; c < ctxTable->model()->columnCount(); ++c) {
                    if (ctxTable->model()->index(r, c).data().toString().contains(needleName)) {
                        targetRow = r;
                        break;
                    }
                }
                if (targetRow >= 0) break;
            }
            if (targetRow < 0) return false;
            paired->selectRow(targetRow);
            QApplication::processEvents();
            QMenu ctxMenu;
            v63Folder.populateContextMenu(ctxMenu, targetRow, 1);
            QAction* targetAction = nullptr;
            for (QAction* act : ctxMenu.actions()) {
                if (act && act->isEnabled() && act->text().contains(actionNeedle)) {
                    targetAction = act;
                    break;
                }
            }
            if (!targetAction) return false;
            QTimer confirmGuard;
            confirmGuard.setInterval(15);
            QObject::connect(&confirmGuard, &QTimer::timeout, [&]() {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    if (auto* yesBtn = box->button(QMessageBox::Yes)) {
                        yesBtn->click();
                    } else {
                        box->accept();
                    }
                }
            });
            confirmGuard.start();
            targetAction->trigger();
            const bool settled = QTest::qWaitFor([&v63Folder]() {
                return !v63Folder.busy() && !QApplication::activeModalWidget();
            }, 5000);
            confirmGuard.stop();
            return settled;
        };
        failures += !require(triggerCtxCopy(QStringLiteral("ctx_left_only.txt"),
                                            QString::fromUtf8("复制到右侧")),
                             "context menu Copy To Right action should trigger and settle");
        failures += !require(QFileInfo::exists(fRight + QStringLiteral("/ctx_left_only.txt")),
                             "context menu Copy To Right must copy left file to right directory");
        failures += !require(triggerCtxCopy(QStringLiteral("ctx_right_only.txt"),
                                            QString::fromUtf8("复制到左侧")),
                             "context menu Copy To Left action should trigger and settle");
        failures += !require(QFileInfo::exists(fLeft + QStringLiteral("/ctx_right_only.txt")),
                             "context menu Copy To Left must copy right file to left directory");
    }

    if (failures == 0) {
        std::cout << "All folder compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
