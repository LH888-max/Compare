#include "foldercomparepage.h"
#include "folderactionexecutor.h"
#include "folderbatchprogressdrawer.h"
#include "folderadvancedfilterdialog.h"
#include "bfc_ui_test_support.h"
#include "apptheme.h"
#include "foldersync.h"
#include "pairedresultview.h"
#include "settingsstore.h"

#include <QApplication>
#include <QAction>
#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QEventLoop>
#include <QFile>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QMimeData>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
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
        FolderComparePage contractPage;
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

    FolderComparePage dialog;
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
        QString::fromUtf8("会话(&S)"),
        QString::fromUtf8("文件(&F)"),
        QString::fromUtf8("编辑(&E)"),
        QString::fromUtf8("搜索(&R)"),
        QString::fromUtf8("视图(&V)"),
        QString::fromUtf8("工具(&T)"),
        QString::fromUtf8("帮助(&H)")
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
    if (!require(modifiedTimeCheck->isChecked()
                 && modifiedTimeTolerance->value() == 2
                 && modifiedTimeTolerance->maximum() == 315360000,
                 "timestamp controls should default to BC5-style 2s tolerance fast compare")) {
        return 1;
    }
    QPushButton* contentBtn = dialog.findChild<QPushButton*>(QStringLiteral("folderContentCompareButton"));
    if (!require(contentBtn && contentBtn->isCheckable() && !contentBtn->isChecked(),
                 "1-click content compare toggle should exist and default OFF")) {
        return 1;
    }
    contentBtn->click();
    QApplication::processEvents();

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
    const QColor expectedDiffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, darkPalette);
    bool sawEqualNeutral = false;
    bool sawDifferentColor = false;
    for (int row = 0; row < table->model()->rowCount(); ++row) {
        const QString statusText = table->model()->index(row, 0).data().toString();
        const QColor statusColor = backgroundColor(table->model()->index(row, 0));
        if (statusText == QString::fromUtf8("相同")) {
            sawEqualNeutral = sawEqualNeutral || !statusColor.isValid();
        } else if (statusText == QString::fromUtf8("不同")) {
            sawDifferentColor = sawDifferentColor || statusColor == expectedDiffBg;
        }
    }
    failures += !require(sawEqualNeutral && sawDifferentColor,
                         "folder equal rows should stay neutral while different rows use palette highlight");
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
                         && table->verticalScrollBar()->value() == 0
                         && differencePosition->text().contains(QString::fromUtf8("共 1 处差异")),
                         "folder comparison should start at root top with difference count ready");
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(QString::fromUtf8("差异 1 / 1")),
                         "next-difference button should jump cleanly to the first difference");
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
    // v7.4.0 Apple design: no 3px solid Fluent left accent bar; top hairline marks current row
    const QColor currentBarColor = selectionImage.pixelColor(currentRect.topLeft() + QPoint(1, 3));
    const QColor currentTopEdge = selectionImage.pixelColor(currentRect.topLeft() + QPoint(10, 0));
    const QColor currentColor = selectionImage.pixelColor(
        QPoint(currentRect.right() - 2, currentRect.top() + 2));
    const QColor additionalColor = selectionImage.pixelColor(
        additionalRect.topLeft() + QPoint(3, 3));
    failures += !require(currentBarColor != apptheme::accentColor(selDark)
                          && currentTopEdge != currentColor
                          && currentColor != apptheme::accentSoftColor(selDark)
                          && additionalColor != currentColor,
                          "batch selection should distinguish current row via Apple hairline without 3px Fluent bar or washing out diff tint");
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
    QObject::connect(&dialog, &FolderComparePage::openFilesRequested,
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
    FolderComparePage orphanDialog;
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
                                     && syncOperation->currentIndex() == static_cast<int>(foldersync::UpdateLeftToRight)
                                     && syncSummary->text().contains(QStringLiteral("A → B 1"))
                                     && syncSummary->text().contains(QStringLiteral("B → A 0"))
                                     && syncSummary->text().contains(QStringLiteral("删除 B 0"))
                                     && syncSummary->text().contains(QStringLiteral("执行 1 个"))
                                     && syncSummary->palette().color(QPalette::WindowText)
                                            == apptheme::tokens(apptheme::isDark()).textPrimary
                                     && !syncNow->isEnabled(),
                                 "Folder Sync default should show safe Update Right preview without deletions");
            syncOperation->setCurrentIndex(static_cast<int>(foldersync::UpdateBoth));
            failures += !require(syncSummary->text().contains(QStringLiteral("A → B 1"))
                                     && syncSummary->text().contains(QStringLiteral("B → A 1")),
                                 "switching to UpdateBoth should show bidirectional preview");
            syncOperation->setCurrentIndex(static_cast<int>(foldersync::MirrorLeftToRight));
            failures += !require(syncSummary->text().contains(QStringLiteral("删除 B 1"))
                                     && syncSummary->text().contains(
                                         QString::fromUtf8("系统回收站")),
                                 "mirror-to-right preview should expose destructive delete semantics");
            syncOperation->setCurrentIndex(static_cast<int>(foldersync::UpdateLeftToRight));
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
    FolderComparePage treeDialog;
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
        FolderComparePage batchDialog;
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
        FolderComparePage historyCheck;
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

        FolderComparePage v63Folder;
        v63Folder.setInputPath(false, fLeft);
        v63Folder.setInputPath(true, fRight);
        auto* rulesChk = v63Folder.findChild<QCheckBox*>(QStringLiteral("folderCompareRules"));
        auto* structChk = v63Folder.findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
        auto* regexEd = v63Folder.findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
        failures += !require(rulesChk && structChk && regexEd,
                             "FolderComparePage should expose rules structured checkbox and ignore regex edit");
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

        // Export cascade HTML and multi-file patch from FolderComparePage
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
        FolderComparePage restoredFolder;
        QString restoreErr;
        failures += !require(restoredFolder.restoreState(fState, &restoreErr),
                             "FolderComparePage::restoreState should succeed with v6.3 rule fields");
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

    // --- v6.5.0-4: Directory aggregation, center status spine, set-as-base + breadcrumbs,
    //               instant quick exclude (no disk rescan), F2 inline rename, and cross-side drag/drop ---
    {
        QTemporaryDir expDir;
        failures += !require(expDir.isValid(), "v6.5.0-4 explorer temp dir");
        const QString eLeft = expDir.filePath(QStringLiteral("left"));
        const QString eRight = expDir.filePath(QStringLiteral("right"));
        QDir().mkpath(eLeft + QStringLiteral("/eq_dir"));
        QDir().mkpath(eRight + QStringLiteral("/eq_dir"));
        QDir().mkpath(eLeft + QStringLiteral("/diff_dir"));
        QDir().mkpath(eRight + QStringLiteral("/diff_dir"));
        QDir().mkpath(eLeft + QStringLiteral("/left_only_dir"));
        failures += !require(
            writeFile(eLeft + QStringLiteral("/eq_dir/same.txt"), QByteArray("1234"))
                && writeFile(eRight + QStringLiteral("/eq_dir/same.txt"), QByteArray("1234"))
                && writeFile(eLeft + QStringLiteral("/diff_dir/a.txt"), QByteArray("left-a"))
                && writeFile(eRight + QStringLiteral("/diff_dir/a.txt"), QByteArray("right-a"))
                && writeFile(eLeft + QStringLiteral("/diff_dir/noise.log"), QByteArray("log1"))
                && writeFile(eRight + QStringLiteral("/diff_dir/noise.log"), QByteArray("log2"))
                && writeFile(eLeft + QStringLiteral("/left_only_dir/only.txt"), QByteArray("orphan"))
                && writeFile(eLeft + QStringLiteral("/drag_copy.txt"), QByteArray("drag-copy"))
                && writeFile(eLeft + QStringLiteral("/drag_move.txt"), QByteArray("drag-move"))
                && writeFile(eLeft + QStringLiteral("/rename_me.txt"), QByteArray("rename-body")),
            "v6.5.0-4 explorer fixtures should be written");

        FolderComparePage expDialog;
        expDialog.resize(960, 620);
        expDialog.show();
        expDialog.setInputPath(false, eLeft);
        expDialog.setInputPath(true, eRight);
        expDialog.recompare();
        failures += !require(QTest::qWaitFor([&expDialog]() { return !expDialog.busy(); }, 5000),
                             "v6.5.0-4 explorer comparison should finish");

        auto* spine = expDialog.findChild<QWidget*>(QStringLiteral("folderStatusSpine"));
        auto* crumbBar = expDialog.findChild<QWidget*>(QStringLiteral("folderBreadcrumbBar"));
        auto* eTable = expDialog.findChild<QTableView*>(QStringLiteral("folderResults"));
        auto* eRightTable = expDialog.findChild<QTableView*>(QStringLiteral("folderRightResults"));
        auto* eExclude = expDialog.findChild<QLineEdit*>(QStringLiteral("folderExcludePatterns"));
        failures += !require(spine && spine->isVisible() && crumbBar && !crumbBar->isVisible()
                             && eTable && eRightTable && eExclude,
                             "status spine should be visible and breadcrumb bar hidden at root");

        // Verify directory aggregation (status, counts, total bytes, and center spine symbols)
        int eqDirRow = -1, diffDirRow = -1, leftDirRow = -1;
        for (int r = 0; r < eTable->model()->rowCount(); ++r) {
            if (eTable->model()->index(r, 0).data(Qt::UserRole).toInt() != -1) continue;
            const QString dirRel = eTable->model()->index(r, 0).data(Qt::UserRole + 2).toString();
            if (dirRel == QLatin1String("eq_dir")) eqDirRow = r;
            else if (dirRel == QLatin1String("diff_dir")) diffDirRow = r;
            else if (dirRel == QLatin1String("left_only_dir")) leftDirRow = r;
        }
        QString eqSym, diffSym, leftSym;
        if (spine && eqDirRow >= 0 && diffDirRow >= 0 && leftDirRow >= 0) {
            QMetaObject::invokeMethod(spine, "symbolAtRow", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, eqSym), Q_ARG(int, eqDirRow));
            QMetaObject::invokeMethod(spine, "symbolAtRow", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, diffSym), Q_ARG(int, diffDirRow));
            QMetaObject::invokeMethod(spine, "symbolAtRow", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, leftSym), Q_ARG(int, leftDirRow));
        }
        failures += !require(
            eqDirRow >= 0 && diffDirRow >= 0 && leftDirRow >= 0
                && eqSym == QStringLiteral("=")
                && diffSym == QString::fromUtf8("≠")
                && leftSym == QString::fromUtf8("→")
                && eTable->model()->index(eqDirRow, 2).data().toString() == QStringLiteral("4 B")
                && eTable->model()->index(diffDirRow, 1).data().toString().contains(QString::fromUtf8("2 项"))
                && eTable->model()->index(leftDirRow, 1).data(PairedResultView::MissingSideRole).toInt() == 2,
            "directory rows should aggregate child counts, sizes, statuses, and center spine symbols");

        // Subfolder "Set as Base Folder" + clickable breadcrumb return to root
        failures += !require(expDialog.setSubfolderAsBase(QStringLiteral("diff_dir")),
                             "setSubfolderAsBase(diff_dir) should start subfolder comparison");
        failures += !require(QTest::qWaitFor([&expDialog]() { return !expDialog.busy(); }, 5000),
                             "subfolder comparison should complete");
        QStringList segs;
        if (crumbBar) {
            QMetaObject::invokeMethod(crumbBar, "segments", Qt::DirectConnection,
                                      Q_RETURN_ARG(QStringList, segs));
        }
        failures += !require(segs.size() == 2 && segs.last() == QStringLiteral("diff_dir")
                             && expDialog.findByRel(QStringLiteral("a.txt")).valid()
                             && !expDialog.findByRel(QStringLiteral("eq_dir/same.txt")).valid(),
                             "Set as Base Folder should scope comparison to subfolder and show breadcrumb trail");

        auto* rootCrumbBtn = crumbBar ? crumbBar->findChild<QToolButton*>(QStringLiteral("folderBreadcrumbSeg_0")) : nullptr;
        failures += !require(rootCrumbBtn && rootCrumbBtn->isEnabled(),
                             "breadcrumb root segment should be clickable");
        if (rootCrumbBtn) {
            rootCrumbBtn->click();
            failures += !require(QTest::qWaitFor([&expDialog]() { return !expDialog.busy(); }, 5000),
                                 "clicking root breadcrumb should recompare root");
        }
        failures += !require(expDialog.findByRel(QStringLiteral("eq_dir/same.txt")).valid(),
                             "returning via breadcrumb should restore root folder comparison");

        // Context-menu quick exclude WITHOUT full disk rescan
        failures += !require(writeFile(eLeft + QStringLiteral("/unscanned_probe.txt"), QByteArray("probe")),
                             "write post-compare disk probe");
        failures += !require(expDialog.applyQuickExclude(QStringLiteral("*.log"))
                             && !expDialog.busy()
                             && eExclude->text().contains(QStringLiteral("*.log"))
                             && !expDialog.findByRel(QStringLiteral("diff_dir/noise.log")).valid()
                             && !expDialog.findByRel(QStringLiteral("unscanned_probe.txt")).valid(),
                             "quick exclude should filter in-memory immediately without rescanning disk");

        // F2 inline rename on rename_me.txt
        int renRow = -1;
        for (int r = 0; r < eTable->model()->rowCount(); ++r) {
            const int ei = eTable->model()->index(r, 0).data(Qt::UserRole).toInt();
            if (ei >= 0 && eTable->model()->index(r, 1).data().toString().contains(QStringLiteral("rename_me.txt"))) {
                renRow = r;
                break;
            }
        }
        failures += !require(renRow >= 0 && expDialog.beginInlineRename(renRow, false),
                             "beginInlineRename should arm inline editing for rename_me.txt");
        if (renRow >= 0) {
            const QModelIndex editIdx = eTable->model()->index(renRow, 1);
            failures += !require((eTable->model()->flags(editIdx) & Qt::ItemIsEditable) != 0
                                 && eTable->model()->data(editIdx, Qt::EditRole).toString() == QStringLiteral("rename_me.txt"),
                                 "armed inline rename cell should be editable with bare filename");
            eTable->model()->setData(editIdx, QStringLiteral("renamed_f2.txt"), Qt::EditRole);
            failures += !require(QTest::qWaitFor([&]() {
                return !expDialog.busy()
                    && QFileInfo::exists(eLeft + QStringLiteral("/renamed_f2.txt"))
                    && !QFileInfo::exists(eLeft + QStringLiteral("/rename_me.txt"));
            }, 5000),
                                 "inline F2 rename should rename file on disk without confirmation dialog");
        }

        // Cross-side drag-and-drop copy (real QDropEvent) & move (Shift)
        const auto selectFileRow = [&](const QString& name) -> bool {
            for (int r = 0; r < eTable->model()->rowCount(); ++r) {
                if (eTable->model()->index(r, 0).data(Qt::UserRole).toInt() >= 0
                    && eTable->model()->index(r, 1).data().toString().contains(name)) {
                    eTable->selectRow(r);
                    QApplication::processEvents();
                    return true;
                }
            }
            return false;
        };
        if (selectFileRow(QStringLiteral("drag_copy.txt"))) {
            eRightTable->viewport()->setAcceptDrops(true);
            // Cross-window drop (foreign dialog token) must be rejected
            QMimeData foreignMime;
            foreignMime.setData(QStringLiteral("application/x-compare-folder-rows"),
                                QByteArray("999999:1"));
            QDragEnterEvent foreignEnter(QPoint(10, 10), Qt::CopyAction | Qt::MoveAction,
                                         &foreignMime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(eRightTable->viewport(), &foreignEnter);
            failures += !require(!foreignEnter.isAccepted(),
                                 "cross-window folder drag enter must be rejected");
            QDropEvent foreignDrop(QPointF(10, 10), Qt::CopyAction | Qt::MoveAction,
                                   &foreignMime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(eRightTable->viewport(), &foreignDrop);
            failures += !require(!foreignDrop.isAccepted(),
                                 "cross-window folder drop must be rejected");

            QMimeData mime;
            mime.setData(QStringLiteral("application/x-compare-folder-rows"),
                         QByteArray::number(reinterpret_cast<quintptr>(&expDialog)) + ":1");
            QDragEnterEvent enterEv(QPoint(10, 10), Qt::CopyAction | Qt::MoveAction,
                                    &mime, Qt::LeftButton, Qt::NoModifier);
            QDropEvent dropEv(QPointF(10, 10), Qt::CopyAction | Qt::MoveAction,
                              &mime, Qt::LeftButton, Qt::NoModifier);
            QTimer confirmGuard;
            confirmGuard.setInterval(15);
            QObject::connect(&confirmGuard, &QTimer::timeout, [&]() {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    if (auto* yesBtn = box->button(QMessageBox::Yes)) yesBtn->click();
                }
            });
            confirmGuard.start();
            QApplication::sendEvent(eRightTable->viewport(), &enterEv);
            QApplication::sendEvent(eRightTable->viewport(), &dropEv);
            QApplication::processEvents();
            const bool settled = QTest::qWaitFor([&]() {
                return !expDialog.busy() && !QApplication::activeModalWidget()
                    && QFileInfo::exists(eRight + QStringLiteral("/drag_copy.txt"));
            }, 5000);
            confirmGuard.stop();
            eRightTable->viewport()->setAcceptDrops(false);
            failures += !require(enterEv.isAccepted() && dropEv.isAccepted() && settled
                                 && QFileInfo::exists(eLeft + QStringLiteral("/drag_copy.txt"))
                                 && QFileInfo::exists(eRight + QStringLiteral("/drag_copy.txt")),
                                 "cross-side drop event should copy file from left to right");
        }
        if (selectFileRow(QStringLiteral("drag_move.txt"))) {
            QTimer confirmGuard;
            confirmGuard.setInterval(15);
            QObject::connect(&confirmGuard, &QTimer::timeout, [&]() {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    if (auto* yesBtn = box->button(QMessageBox::Yes)) yesBtn->click();
                }
            });
            confirmGuard.start();
            failures += !require(expDialog.handleCrossSideDrop(1, 2, true),
                                 "cross-side move drop should trigger move operation");
            const bool settled = QTest::qWaitFor([&]() {
                return !expDialog.busy() && !QApplication::activeModalWidget()
                    && QFileInfo::exists(eRight + QStringLiteral("/drag_move.txt"));
            }, 5000);
            confirmGuard.stop();
            failures += !require(settled
                                 && !QFileInfo::exists(eLeft + QStringLiteral("/drag_move.txt"))
                                 && QFileInfo::exists(eRight + QStringLiteral("/drag_move.txt")),
                                 "cross-side Shift-drop should move file from left to right");
        }
    }

    // v6.7.0: Bidirectional UpdateBoth sync MUST persist sync state after refresh
    // so deleting a synced file on one side proposes Delete (not resurrection Copy).
    {
        QTemporaryDir syncDir;
        failures += !require(syncDir.isValid(), "bidirectional sync persistence temp dir should be valid");
        const QString sLeft = syncDir.filePath(QStringLiteral("L"));
        const QString sRight = syncDir.filePath(QStringLiteral("R"));
        QDir().mkpath(sLeft);
        QDir().mkpath(sRight);
        const QString seededFile = sLeft + QStringLiteral("/shared.txt");
        QFile sf(seededFile);
        failures += !require(sf.open(QIODevice::WriteOnly) && sf.write("sync-payload") == 12,
                             "seed file for bidirectional sync should be written");
        sf.close();

        FolderComparePage syncDlg;
        syncDlg.setInputPath(false, sLeft);
        syncDlg.setInputPath(true, sRight);
        QMetaObject::invokeMethod(&syncDlg, "startCompare", Qt::DirectConnection);
        failures += !require(QTest::qWaitFor([&]() { return !syncDlg.busy(); }, 5000),
                             "initial bidirectional compare should finish");

        auto* syncBtn = syncDlg.findChild<QPushButton*>(QStringLiteral("folderSyncButton"));
        auto* syncModeCombo = syncDlg.findChild<QComboBox*>(QStringLiteral("folderSyncOperation"));
        auto* syncAcceptBtn = syncDlg.findChild<QPushButton*>(QStringLiteral("folderSyncAccept"));
        auto* syncNowBtn = syncDlg.findChild<QPushButton*>(QStringLiteral("folderSyncNow"));
        failures += !require(syncBtn && syncModeCombo && syncAcceptBtn && syncNowBtn,
                             "bidirectional sync controls must exist");
        if (syncBtn && syncModeCombo && syncAcceptBtn && syncNowBtn) {
            const QString stateFile = foldersync::syncStatePath(sLeft, sRight);
            QFile::remove(stateFile);
            syncModeCombo->setCurrentIndex(static_cast<int>(foldersync::UpdateBoth));
            syncBtn->click();
            QApplication::processEvents();
            syncAcceptBtn->click();
            QApplication::processEvents();
            failures += !require(syncNowBtn->isEnabled(), "syncNow must enable after accepting preview");
            syncNowBtn->click();
            failures += !require(QTest::qWaitFor([&]() {
                return !syncDlg.busy()
                    && QFileInfo::exists(sRight + QStringLiteral("/shared.txt"))
                    && QFileInfo::exists(stateFile);
            }, 8000), "UpdateBoth sync must copy shared.txt and persist sync-state json after refresh");

            foldersync::SyncState persisted;
            failures += !require(foldersync::loadSyncState(stateFile, &persisted)
                                 && persisted.entries.contains(QStringLiteral("shared.txt")),
                                 "persisted sync state must record synced shared.txt");

            // Now delete shared.txt on the left side -> next UpdateBoth preview must propose DeleteRight (no resurrection)
            failures += !require(QFile::remove(seededFile), "left shared.txt removal should succeed");
            QMetaObject::invokeMethod(&syncDlg, "startCompare", Qt::DirectConnection);
            failures += !require(QTest::qWaitFor([&]() { return !syncDlg.busy(); }, 5000),
                                 "post-delete recompare should finish");
            syncBtn->click();
            QApplication::processEvents();
            auto* syncSummary = syncDlg.findChild<QLabel*>(QStringLiteral("folderSyncSummary"));
            failures += !require(syncSummary && syncSummary->text().contains(QString::fromUtf8("删除 B 1")),
                                 "after persisted UpdateBoth sync, deleting left file must propose deleting right (not resurrecting)");
            QFile::remove(stateFile);
        }
    }

    // v6.9.0-1: FolderComparePage alignment overrides session round-trip & live compare
    {
        QTemporaryDir alDir;
        failures += !require(alDir.isValid(), "v6.9.0-1 alignment UI temp dir");
        const QString aLeft = alDir.filePath(QStringLiteral("L"));
        const QString aRight = alDir.filePath(QStringLiteral("R"));
        QDir().mkpath(aLeft);
        QDir().mkpath(aRight);
        failures += !require(
            writeFile(aLeft + QStringLiteral("/item_old.txt"), QByteArray("same-body"))
                && writeFile(aRight + QStringLiteral("/item_new.txt"), QByteArray("same-body")),
            "v6.9.0-1 alignment UI fixtures should be written");

        FolderComparePage alDlg;
        alDlg.setInputPath(false, aLeft);
        alDlg.setInputPath(true, aRight);
        alDlg.setAlignmentOverrides({{QStringLiteral("*_old.*"), QStringLiteral("*_new.*"), false, true}});
        const QJsonObject saved = alDlg.sessionState();
        FolderComparePage alRestored;
        QString restoreErr;
        failures += !require(alRestored.restoreState(saved, &restoreErr)
                                 && alRestored.alignmentOverrides().size() == 1
                                 && alRestored.alignmentOverrides().first().leftPattern == QStringLiteral("*_old.*"),
                             "folderAlignmentOverrides must round-trip through FolderComparePage sessionState");
        alRestored.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !alRestored.busy(); }, 5000),
                             "alignment override folder compare should complete");
        const auto item = alRestored.findByRel(QStringLiteral("item_old.txt"));
        failures += !require(item.valid() && !item.rightPath.isEmpty()
                                 && item.rightPath.endsWith(QStringLiteral("item_new.txt")),
                             "alignment override in FolderComparePage must pair item_old.txt with item_new.txt");
    }

    // v7.8.0: Advanced Filter Dialog (zero QGroupBox / zero inline QSS), Session Persistence,
    // Session Scan Cache reuse vs F5 refresh, Quick Select (diffs/newer/orphans), and Pro Dimensions.
    {
        FolderAdvancedFilterConfig initCfg;
        initCfg.minFileSizeBytes = 2048;
        initCfg.maxFileSizeBytes = 1048576;
        initCfg.minModifiedMs = QDateTime(QDate(2024, 1, 1), QTime(0, 0), Qt::UTC).toMSecsSinceEpoch();
        initCfg.maxModifiedMs = QDateTime(QDate(2026, 12, 31), QTime(23, 59), Qt::UTC).toMSecsSinceEpoch();
        initCfg.attributeFilter.includeMask = foldercompare::AttrReadOnly;
        initCfg.attributeFilter.excludeMask = foldercompare::AttrHidden;

        FolderAdvancedFilterDialog fltDlg(initCfg);
        fltDlg.show();
        QApplication::processEvents();
        const FolderAdvancedFilterConfig roundCfg = fltDlg.config();
        failures += !require(fltDlg.findChild<QGroupBox*>() == nullptr
                             && roundCfg.minFileSizeBytes == 2048
                             && roundCfg.maxFileSizeBytes == 1048576
                             && roundCfg.attributeFilter.includeMask == foldercompare::AttrReadOnly
                             && roundCfg.attributeFilter.excludeMask == foldercompare::AttrHidden,
                             "FolderAdvancedFilterDialog must use zero QGroupBox and round-trip size/date/attribute config");
        if (auto* resetBtn = fltDlg.findChild<QPushButton*>(QStringLiteral("folderFilterResetButton"))) {
            resetBtn->click();
            QApplication::processEvents();
            failures += !require(!fltDlg.config().isActive(),
                                 "FolderAdvancedFilterDialog reset button must clear all constraints");
        } else {
            failures += !require(false, "folderFilterResetButton should exist");
        }
        fltDlg.close();

        QTemporaryDir v78Dir;
        failures += !require(v78Dir.isValid(), "v7.8.0 UI temp dir");
        const QString uLeft = v78Dir.filePath(QStringLiteral("L"));
        const QString uRight = v78Dir.filePath(QStringLiteral("R"));
        QDir().mkpath(uLeft);
        QDir().mkpath(uRight);
        failures += !require(
            writeFile(uLeft + QStringLiteral("/small.txt"), QByteArray(5, 'a'))
                && writeFile(uRight + QStringLiteral("/small.txt"), QByteArray(5, 'a'))
                && writeFile(uLeft + QStringLiteral("/diff.txt"), QByteArray(120, 'L'))
                && writeFile(uRight + QStringLiteral("/diff.txt"), QByteArray(140, 'R'))
                && writeFile(uLeft + QStringLiteral("/only_l.txt"), QByteArray(100, '1'))
                && writeFile(uRight + QStringLiteral("/only_r.txt"), QByteArray(100, '2')),
            "v7.8.0 UI folder fixtures");

        FolderComparePage proPage;
        auto* attrChk = proPage.findChild<QCheckBox*>(QStringLiteral("folderCompareAttributes"));
        auto* symChk = proPage.findChild<QCheckBox*>(QStringLiteral("folderCompareSymlinks"));
        auto* verChk = proPage.findChild<QCheckBox*>(QStringLiteral("folderCompareFileVersions"));
        auto* advFltBtn = proPage.findChild<QPushButton*>(QStringLiteral("folderAdvancedFiltersButton"));
        failures += !require(attrChk && symChk && verChk && advFltBtn,
                             "v7.8.0 pro dimension checkboxes and advanced filter button must be discoverable");

        proPage.setInputPath(false, uLeft);
        proPage.setInputPath(true, uRight);
        if (attrChk) attrChk->setChecked(true);
        if (symChk) symChk->setChecked(true);
        if (verChk) verChk->setChecked(true);
        proPage.setAdvancedFilterConfig(initCfg);

        const QJsonObject savedV78 = proPage.sessionState();
        FolderComparePage restoredV78;
        QString errV78;
        failures += !require(restoredV78.restoreState(savedV78, &errV78)
                             && restoredV78.findChild<QCheckBox*>(QStringLiteral("folderCompareAttributes"))->isChecked()
                             && restoredV78.findChild<QCheckBox*>(QStringLiteral("folderCompareSymlinks"))->isChecked()
                             && restoredV78.findChild<QCheckBox*>(QStringLiteral("folderCompareFileVersions"))->isChecked()
                             && restoredV78.advancedFilterConfig().minFileSizeBytes == 2048
                             && restoredV78.advancedFilterConfig().attributeFilter.includeMask == foldercompare::AttrReadOnly
                             && restoredV78.advancedFilterConfig().attributeFilter.excludeMask == foldercompare::AttrHidden,
                             "v7.8.0 pro options and advanced filters must round-trip via sessionState/restoreState");

        // Live compare + session scan cache hit on filter toggle + F5 refresh bypass
        FolderComparePage cachePage;
        cachePage.setInputPath(false, uLeft);
        cachePage.setInputPath(true, uRight);
        cachePage.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !cachePage.busy(); }, 5000),
                             "initial v7.8.0 compare should complete");
        failures += !require(cachePage.findByRel(QStringLiteral("small.txt")).valid()
                             && cachePage.findByRel(QStringLiteral("diff.txt")).valid()
                             && cachePage.findByRel(QStringLiteral("only_l.txt")).valid()
                             && cachePage.findByRel(QStringLiteral("only_r.txt")).valid(),
                             "initial compare should display all 4 entries");

        // Quick-select commands: differences, all orphans
        failures += !require(cachePage.selectDifferences() == 1
                             && cachePage.selectAllOrphans() == 2,
                             "selectDifferences and selectAllOrphans should select exact matching rows");

        // Write a disk probe and toggle includeHidden (which triggers reapplyFiltersFromCache)
        failures += !require(writeFile(uLeft + QStringLiteral("/post_cache.txt"), QByteArray(100, 'P')),
                             "write post-cache UI probe");
        const int hitsBefore = cachePage.scanCacheHits();
        if (auto* hidChk = cachePage.findChild<QCheckBox*>(QStringLiteral("folderIncludeHidden"))) {
            hidChk->setChecked(false);
        }
        failures += !require(QTest::qWaitFor([&]() { return !cachePage.busy(); }, 5000),
                             "cached filter toggle recompare should complete");
        failures += !require(cachePage.scanCacheHits() > hitsBefore
                             && !cachePage.findByRel(QStringLiteral("post_cache.txt")).valid(),
                             "toggling filter option should hit session scan cache without re-walking disk");

        // F5 / recompare() must bypass scan cache and discover post_cache.txt
        cachePage.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !cachePage.busy(); }, 5000),
                             "F5 recompare should complete");
        failures += !require(cachePage.findByRel(QStringLiteral("post_cache.txt")).valid(),
                             "manual F5 recompare must bypass scan cache and pick up new files");

        // Apply size filter >= 50 bytes -> small.txt (5 bytes) filtered out
        FolderAdvancedFilterConfig sizeOnlyCfg;
        sizeOnlyCfg.minFileSizeBytes = 50;
        cachePage.setAdvancedFilterConfig(sizeOnlyCfg);
        cachePage.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !cachePage.busy(); }, 5000),
                             "size-filtered compare should complete");
        failures += !require(!cachePage.findByRel(QStringLiteral("small.txt")).valid()
                             && cachePage.findByRel(QStringLiteral("diff.txt")).valid(),
                             "minFileSizeBytes=50 must hide 5-byte small.txt while keeping 120-byte diff.txt");
    }

    // --- v7.9.0 Batch 2B: Ignore Folder Structure (Flatten), Copy/Move to External Folder, Open With menu ---
    {
        QTemporaryDir b2Dir;
        failures += !require(b2Dir.isValid(), "v7.9.0 Batch 2B temp dir");
        const QString lRoot = b2Dir.filePath(QStringLiteral("left"));
        const QString rRoot = b2Dir.filePath(QStringLiteral("right"));
        const QString extKeep = b2Dir.filePath(QStringLiteral("export_keep"));
        const QString extFlat = b2Dir.filePath(QStringLiteral("export_flat"));
        const QString extMove = b2Dir.filePath(QStringLiteral("export_move"));
        QDir().mkpath(lRoot + QStringLiteral("/subA"));
        QDir().mkpath(rRoot + QStringLiteral("/subB"));
        failures += !require(
            writeFile(lRoot + QStringLiteral("/subA/cross.txt"), QByteArray("same-body"))
                && writeFile(rRoot + QStringLiteral("/subB/cross.txt"), QByteArray("same-body"))
                && writeFile(lRoot + QStringLiteral("/subA/movable.txt"), QByteArray("move-me")),
            "v7.9.0 Batch 2B folder fixtures");

        FolderComparePage flatPage;
        flatPage.resize(960, 620);
        flatPage.show();
        flatPage.setInputPath(false, lRoot);
        flatPage.setInputPath(true, rRoot);
        flatPage.setIgnoreFolderStructure(true);
        flatPage.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !flatPage.busy(); }, 5000),
                             "flatten folder compare should finish");
        const auto crossItem = flatPage.findByRel(QStringLiteral("subA/cross.txt"));
        failures += !require(flatPage.ignoreFolderStructure()
                             && crossItem.valid()
                             && !crossItem.leftPath.isEmpty() && !crossItem.rightPath.isEmpty()
                             && flatPage.sessionState().value(QStringLiteral("folderIgnoreStructure")).toBool(false),
                             "ignoreFolderStructure UI should pair cross-dir files and persist in sessionState");
        // Verify cross-dir flatten copyRel updates existing rightRelativePath (subB/cross.txt), NOT subA/cross.txt
        failures += !require(writeFile(lRoot + QStringLiteral("/subA/cross.txt"), QByteArray("updated-left-body")),
                             "update cross-dir left fixture");
        flatPage.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !flatPage.busy(); }, 5000),
                             "flatten recompare before copyRel should finish");
        QString copyRelErr;
        failures += !require(flatPage.copyRel(QStringLiteral("subA/cross.txt"), true, &copyRelErr)
                             && !QFileInfo::exists(rRoot + QStringLiteral("/subA/cross.txt")),
                             "flatten copyRel must copy into paired rightRelativePath instead of creating left relativePath");
        {
            QFile rf(rRoot + QStringLiteral("/subB/cross.txt"));
            failures += !require(rf.open(QIODevice::ReadOnly) && rf.readAll() == "updated-left-body",
                                 "flatten copyRel must update paired subB/cross.txt content");
        }

        auto* fTable = flatPage.findChild<QTableView*>(QStringLiteral("folderResults"));
        auto* fPaired = flatPage.findChild<PairedResultView*>();
        failures += !require(fTable && fTable->model() && fPaired, "folder table must exist");
        int crossRow = -1, moveRow = -1;
        for (int r = 0; r < fTable->model()->rowCount(); ++r) {
            const QString txt = fTable->model()->index(r, 1).data().toString();
            if (txt.contains(QStringLiteral("cross.txt"))) crossRow = r;
            if (txt.contains(QStringLiteral("movable.txt"))) moveRow = r;
        }
        failures += !require(crossRow >= 0 && moveRow >= 0, "flatten rows should be present");
        if (crossRow >= 0) {
            QMenu ctxMenu;
            flatPage.populateContextMenu(ctxMenu, crossRow, 1);
            bool hasCopyExt = false, hasMoveExt = false, hasOpenWith = false;
            for (QAction* a : ctxMenu.actions()) {
                if (!a) continue;
                if (a->objectName() == QLatin1String("folderCopyToExternalAction")) hasCopyExt = a->isEnabled();
                if (a->objectName() == QLatin1String("folderMoveToExternalAction")) hasMoveExt = a->isEnabled();
                if (a->objectName() == QLatin1String("folderOpenWithAction")) hasOpenWith = a->isEnabled();
            }
            failures += !require(hasCopyExt && hasMoveExt && hasOpenWith,
                                 "folder file context menu must expose enabled Copy/Move to External Folder and Open With");

            // Copy to external folder keeping relative structure
            fPaired->selectRow(crossRow);
            QApplication::processEvents();
            failures += !require(flatPage.transferSelectedToExternalFolder(extKeep, false, false, true)
                                     && QTest::qWaitFor([&]() { return !flatPage.busy(); }, 5000)
                                     && QFileInfo::exists(extKeep + QStringLiteral("/subA/cross.txt")),
                                 "copy to external folder (keep structure) must create subA/cross.txt");
            // Copy to external folder flat
            fPaired->selectRow(crossRow);
            QApplication::processEvents();
            failures += !require(flatPage.transferSelectedToExternalFolder(extFlat, false, false, false)
                                     && QTest::qWaitFor([&]() { return !flatPage.busy(); }, 5000)
                                     && QFileInfo::exists(extFlat + QStringLiteral("/cross.txt")),
                                 "copy to external folder (flat) must create cross.txt at root");
        }
        if (moveRow >= 0) {
            fPaired->selectRow(moveRow);
            QApplication::processEvents();
            failures += !require(flatPage.transferSelectedToExternalFolder(extMove, true, false, false)
                                     && QTest::qWaitFor([&]() { return !flatPage.busy(); }, 5000)
                                     && QFileInfo::exists(extMove + QStringLiteral("/movable.txt"))
                                     && !QFileInfo::exists(lRoot + QStringLiteral("/subA/movable.txt")),
                                 "move to external folder must move source file cleanly");
        }
    }

    // v7.11.0 Batch 1: BC5 UI defaults + collapsible inline quick preview pane
    {
        settingsstore::writeCachedValue(QLatin1String(settingsstore::kFolderInlinePreview), false);
        QTemporaryDir prevDir;
        const QString pLeft = prevDir.filePath(QStringLiteral("L"));
        const QString pRight = prevDir.filePath(QStringLiteral("R"));
        QDir().mkpath(pLeft);
        QDir().mkpath(pRight);
        QFile fl(pLeft + QStringLiteral("/sample.json"));
        QFile fr(pRight + QStringLiteral("/sample.json"));
        failures += !require(fl.open(QIODevice::WriteOnly) && fl.write("{\"b\":2,\"a\":1}\n") > 0
                             && fr.open(QIODevice::WriteOnly) && fr.write("{\"a\":1,\"b\":3}\n") > 0,
                             "quick preview fixtures should be written");
        fl.close();
        fr.close();

        FolderComparePage pvPage;
        auto* dstChk = pvPage.findChild<QCheckBox*>(QStringLiteral("folderIgnoreDstHour"));
        auto* structChk = pvPage.findChild<QCheckBox*>(QStringLiteral("folderRulesStructured"));
        auto* syncCombo = pvPage.findChild<QComboBox*>(QStringLiteral("folderSyncOperation"));
        auto* prevToggle = pvPage.findChild<QPushButton*>(QStringLiteral("folderPreviewToggleButton"));
        auto* prevPane = pvPage.findChild<QWidget*>(QStringLiteral("folderQuickPreviewPane"));
        auto* prevLeft = pvPage.findChild<QPlainTextEdit*>(QStringLiteral("folderQuickPreviewLeft"));
        auto* prevRight = pvPage.findChild<QPlainTextEdit*>(QStringLiteral("folderQuickPreviewRight"));
        auto* prevClose = pvPage.findChild<QToolButton*>(QStringLiteral("folderQuickPreviewClose"));
        auto* pvPaired = pvPage.findChild<PairedResultView*>(QStringLiteral("folderPairedResults"));
        failures += !require(
            dstChk && dstChk->isChecked()
            && structChk && structChk->isChecked()
            && syncCombo && syncCombo->currentIndex() == static_cast<int>(foldersync::UpdateLeftToRight)
            && prevToggle && !prevToggle->isChecked()
            && prevPane && !pvPage.isInlinePreviewVisible()
            && prevLeft && prevRight && prevClose && pvPaired,
            "BC5 defaults (ignoreDstHour, structured rules, UpdateLeftToRight, collapsed quick preview) must hold");

        pvPage.setInputPath(false, pLeft);
        pvPage.setInputPath(true, pRight);
        QMetaObject::invokeMethod(&pvPage, "startCompare", Qt::DirectConnection);
        failures += !require(QTest::qWaitFor([&]() { return !pvPage.busy(); }, 5000),
                             "quick preview compare should finish");

        if (pvPaired && prevToggle && prevLeft && prevRight && prevClose) {
            pvPaired->selectRow(0);
            prevToggle->click();
            failures += !require(pvPage.isInlinePreviewVisible() && prevToggle->isChecked(),
                                 "toolbar toggle must expand inline quick preview");
            failures += !require(QTest::qWaitFor([&]() {
                return prevLeft->toPlainText().contains(QStringLiteral("\"a\""))
                    && prevRight->toPlainText().contains(QStringLiteral("3"));
            }, 4000), "expanded inline preview must asynchronously load content via FileContentPipeline");
            failures += !require(settingsstore::readCachedValue(
                                     QLatin1String(settingsstore::kFolderInlinePreview), false).toBool(),
                                 "expanding inline preview via toolbar must persist preference");
            prevClose->click();
            failures += !require(!pvPage.isInlinePreviewVisible()
                                 && !prevToggle->isChecked()
                                 && prevLeft->toPlainText().isEmpty()
                                 && !settingsstore::readCachedValue(
                                     QLatin1String(settingsstore::kFolderInlinePreview), true).toBool(),
                                 "closing inline preview must collapse, clear text, and persist collapsed state");
        }
        settingsstore::writeCachedValue(QLatin1String(settingsstore::kFolderInlinePreview), false);
    }

    // v9.0.0 Batch 2: Align With, Compare Contents on selection, visual TextImportanceRulesPanel, and full-action FolderSyncPanel
    {
        QTemporaryDir v9Dir;
        const QString lDir = v9Dir.filePath(QStringLiteral("L"));
        const QString rDir = v9Dir.filePath(QStringLiteral("R"));
        QDir().mkpath(lDir);
        QDir().mkpath(rDir);
        const QDateTime fixedDt = QDateTime::fromSecsSinceEpoch(1780315200);
        auto writeWithTime = [&](const QString& p, const QByteArray& data) {
            if (!writeFile(p, data)) return false;
            QFile f(p);
            if (!f.open(QIODevice::ReadWrite)) return false;
            const bool ok = f.setFileTime(fixedDt, QFileDevice::FileModificationTime);
            f.close();
            return ok;
        };
        failures += !require(
            writeWithTime(lDir + QStringLiteral("/same_meta_a.txt"), "AAAA")
                && writeWithTime(rDir + QStringLiteral("/same_meta_a.txt"), "BBBB")
                && writeWithTime(lDir + QStringLiteral("/same_meta_b.txt"), "CCCC")
                && writeWithTime(rDir + QStringLiteral("/same_meta_b.txt"), "DDDD")
                && writeWithTime(lDir + QStringLiteral("/orphan_left.txt"), "hello align")
                && writeWithTime(rDir + QStringLiteral("/orphan_right.txt"), "hello align")
                && writeWithTime(rDir + QStringLiteral("/extra_right_delete.txt"), "delete me only"),
            "v9.0.0 Batch 2 folder fixtures should be written with identical timestamps");

        FolderComparePage v9Folder;
        v9Folder.resize(1100, 680);
        v9Folder.show();
        v9Folder.setInputPath(false, lDir);
        v9Folder.setInputPath(true, rDir);
        QMetaObject::invokeMethod(&v9Folder, "startCompare", Qt::DirectConnection);
        failures += !require(QTest::qWaitFor([&]() { return !v9Folder.busy(); }, 5000),
                             "v9 folder initial fast compare should finish");

        // 1. Visual TextImportanceRulesPanel in FolderComparePage rules dialog
        auto* rulesCmpChk = v9Folder.findChild<QCheckBox*>(QStringLiteral("folderCompareRules"));
        auto* folderImpPanel = v9Folder.findChild<QWidget*>(QStringLiteral("folderImportanceRulesPanel"));
        auto* unimpTable = folderImpPanel ? folderImpPanel->findChild<QTableView*>(QStringLiteral("textUnimportantRulesTable")) : nullptr;
        auto* addRuleBtn = folderImpPanel ? folderImpPanel->findChild<QPushButton*>(QStringLiteral("textAddUnimportantRuleButton")) : nullptr;
        auto* backingRegex = v9Folder.findChild<QLineEdit*>(QStringLiteral("folderRulesIgnoreRegex"));
        auto* unimpModel = unimpTable ? qobject_cast<QStandardItemModel*>(unimpTable->model()) : nullptr;
        failures += !require(rulesCmpChk && folderImpPanel && unimpModel && addRuleBtn && backingRegex,
                             "FolderComparePage must host TextImportanceRulesPanel synced to folderRulesIgnoreRegex");
        if (rulesCmpChk && unimpModel && addRuleBtn && backingRegex) {
            rulesCmpChk->setChecked(true);
            failures += !require(QTest::qWaitFor([&]() { return !v9Folder.busy(); }, 5000),
                                 "recompare after enabling folderCompareRules should finish");
            failures += !require(addRuleBtn->isEnabled(),
                                 "Checking folderCompareRules must enable TextImportanceRulesPanel controls");
            addRuleBtn->click();
            failures += !require(unimpModel->rowCount() == 1 && unimpModel->item(0, 1) != nullptr,
                                 "Clicking add rule button should append an editable row");
            if (unimpModel->rowCount() == 1 && unimpModel->item(0, 1)) {
                unimpModel->item(0, 1)->setText(QStringLiteral("^#timestamp=.*"));
                failures += !require(backingRegex->text() == QStringLiteral("^#timestamp=.*"),
                                     "Visual TextImportanceRulesPanel row edit must sync to backing folderRulesIgnoreRegex");
            }
            rulesCmpChk->setChecked(false);
            failures += !require(QTest::qWaitFor([&]() { return !v9Folder.busy(); }, 5000),
                                 "recompare after disabling folderCompareRules should finish");
        }

        // 2. Context menu exposes Align With & Compare Contents; Compare Contents only inspects selected item
        auto* v9Paired = v9Folder.findChild<PairedResultView*>(QStringLiteral("folderPairedResults"));
        auto* v9Exact = v9Folder.findChild<QCheckBox*>(QStringLiteral("folderExactContent"));
        failures += !require(v9Paired && v9Exact && !v9Exact->isChecked(),
                             "fast compare should keep global exactCheck unchecked");
        const auto itemABefore = v9Folder.findByRel(QStringLiteral("same_meta_a.txt"));
        const auto itemBBefore = v9Folder.findByRel(QStringLiteral("same_meta_b.txt"));
        failures += !require(itemABefore.status == foldercompare::Equal && itemBBefore.status == foldercompare::Equal,
                             "same-size same-mtime files should initially report Equal in fast mode");
        int rowA = -1;
        for (int r = 0; r < v9Paired->leftView()->model()->rowCount(); ++r) {
            if (v9Paired->leftView()->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("same_meta_a.txt"))) {
                rowA = r;
                break;
            }
        }
        failures += !require(rowA >= 0, "should locate same_meta_a.txt row");
        if (rowA >= 0) {
            QMenu ctx;
            v9Folder.populateContextMenu(ctx, rowA, 1);
            bool hasAlign = false, hasCmpContents = false;
            for (QAction* act : ctx.actions()) {
                if (act->objectName() == QStringLiteral("folderAlignWithAction")) hasAlign = true;
                if (act->objectName() == QStringLiteral("folderCompareContentsAction")) hasCmpContents = true;
            }
            failures += !require(hasAlign && hasCmpContents,
                                 "FolderContextMenuBuilder must expose Align With and Compare Contents actions");
            failures += !require(v9Folder.compareSelectedContents(false, {QStringLiteral("same_meta_a.txt")}, {})
                                     && QTest::qWaitFor([&]() { return !v9Folder.busy(); }, 5000),
                                 "compareSelectedContents should complete asynchronously");
            const auto itemAAfter = v9Folder.findByRel(QStringLiteral("same_meta_a.txt"));
            const auto itemBAfter = v9Folder.findByRel(QStringLiteral("same_meta_b.txt"));
            failures += !require(itemAAfter.status == foldercompare::Different
                                     && itemBAfter.status == foldercompare::Equal
                                     && !v9Exact->isChecked(),
                                 "compareSelectedContents must flip only selected file to Different without toggling global exactCheck");
        }

        // 3. Full-action FolderSyncPanel with filter & per-item check/uncheck (before aligning orphans so Copy + Delete exist)
        auto* syncBtn = v9Folder.findChild<QPushButton*>(QStringLiteral("folderSyncButton"));
        auto* syncOp = v9Folder.findChild<QComboBox*>(QStringLiteral("folderSyncOperation"));
        auto* syncSummary = v9Folder.findChild<QLabel*>(QStringLiteral("folderSyncSummary"));
        auto* syncTree = v9Folder.findChild<QTreeView*>(QStringLiteral("folderSyncDecisions"));
        auto* syncFilterCombo = v9Folder.findChild<QComboBox*>(QStringLiteral("folderSyncFilterCombo"));
        auto* syncSearch = v9Folder.findChild<QLineEdit*>(QStringLiteral("folderSyncSearchEdit"));
        failures += !require(syncBtn && syncOp && syncSummary && syncTree && syncFilterCombo && syncSearch,
                             "FolderSyncPanel must expose full-action tree and filter controls");
        if (syncBtn && syncOp && syncSummary && syncTree && syncFilterCombo && syncSearch) {
            syncBtn->click();
            QApplication::processEvents();
            syncOp->setCurrentIndex(static_cast<int>(foldersync::MirrorLeftToRight));
            QApplication::processEvents();
            // Mirror A->B has Copy (same_meta_a + orphan_left) + Delete (orphan_right) = 3 actionable items
            failures += !require(syncTree->isVisible() && syncTree->model()->rowCount() >= 2,
                                 "FolderSyncPanel should list all copy/delete actions even with zero conflicts");
            // Filter to Only Delete (index 2)
            syncFilterCombo->setCurrentIndex(2);
            QApplication::processEvents();
            failures += !require(syncTree->model()->rowCount() == 1
                                     && syncTree->model()->index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("extra_right_delete.txt")
                                     && syncTree->model()->index(0, 0).data(Qt::CheckStateRole).toInt() == Qt::Checked,
                                 "FolderSyncPanel delete filter should isolate extra_right_delete.txt checked by default");
            // Uncheck extra_right_delete.txt delete action -> delete count drops to 0!
            failures += !require(syncTree->model()->setData(syncTree->model()->index(0, 0), Qt::Unchecked, Qt::CheckStateRole),
                                 "unchecking a sync action item should succeed");
            failures += !require(QTest::qWaitFor([&]() {
                return syncSummary->text().contains(QStringLiteral("删除 B 0"));
            }, 3000), "unchecking delete item must remove it from planned sync operations");
            // Re-check -> delete count returns to 1!
            syncFilterCombo->setCurrentIndex(0);
            syncSearch->setText(QStringLiteral("extra_right_delete"));
            QApplication::processEvents();
            failures += !require(syncTree->model()->rowCount() == 1
                                     && syncTree->model()->setData(syncTree->model()->index(0, 0), Qt::Checked, Qt::CheckStateRole),
                                 "search filter should locate unchecked item and allow re-checking");
            failures += !require(QTest::qWaitFor([&]() {
                return syncSummary->text().contains(QStringLiteral("删除 B 1"));
            }, 3000), "re-checking item must restore it into planned sync operations");
        }

        // 4. Align With aligns orphan_left.txt <-> orphan_right.txt onto one paired row
        failures += !require(v9Folder.alignEntryWith(QStringLiteral("orphan_left.txt"), QStringLiteral("orphan_right.txt"))
                                 && QTest::qWaitFor([&]() { return !v9Folder.busy(); }, 5000),
                             "alignEntryWith should add alignment override and recompare");
        const auto aligned = v9Folder.findByRel(QStringLiteral("orphan_left.txt"));
        failures += !require(!aligned.leftPath.isEmpty() && !aligned.rightPath.isEmpty()
                                 && aligned.rightPath.endsWith(QStringLiteral("orphan_right.txt")),
                             "alignEntryWith must pair orphan_left.txt with orphan_right.txt on the same entry");
        // 5. v9.1.0 Batch 2: Folder Find in Files (async streaming search + 1-click jump to matched line)
        {
            v9Folder.setFindInFilesVisible(true);
            QApplication::processEvents();
            auto* queryEdit = v9Folder.findChild<QLineEdit*>(QStringLiteral("folderFindInFilesQueryEdit"));
            auto* scopeCombo = v9Folder.findChild<QComboBox*>(QStringLiteral("folderFindInFilesScopeCombo"));
            auto* startBtn = v9Folder.findChild<QPushButton*>(QStringLiteral("folderFindInFilesStartBtn"));
            auto* resTree = v9Folder.findChild<QTreeView*>(QStringLiteral("folderFindInFilesTree"));
            failures += !require(v9Folder.isFindInFilesVisible() && queryEdit && scopeCombo && startBtn && resTree,
                                 "FolderFindInFilesPanel controls must be discoverable and visible when toggled");
            if (queryEdit && scopeCombo && startBtn && resTree) {
                // Scope = AllFiles (index 3) and search for "BBBB" (only in right side of same_meta_a.txt)
                scopeCombo->setCurrentIndex(3);
                queryEdit->setText(QStringLiteral("BBBB"));
                startBtn->click();
                failures += !require(QTest::qWaitFor([&]() {
                    return resTree->model() && resTree->model()->rowCount() >= 1;
                }, 5000), "Find in Files async search should populate virtualized result tree");

                QString jumpedL, jumpedR;
                bool jumpedRight = false;
                quint64 jumpedLine = 0;
                QObject::connect(&v9Folder, &FolderComparePage::openAsTextAtLineRequested, &v9Folder,
                                 [&](const QString& l, const QString& r, bool rightSide, quint64 line1) {
                                     jumpedL = l;
                                     jumpedR = r;
                                     jumpedRight = rightSide;
                                     jumpedLine = line1;
                                 });
                const QModelIndex fileIdx = resTree->model()->index(0, 0);
                const QModelIndex matchIdx = resTree->model()->index(0, 0, fileIdx);
                failures += !require(matchIdx.isValid(), "Find in Files result tree must contain child match row");
                if (matchIdx.isValid()) {
                    QMetaObject::invokeMethod(resTree, "activated", Q_ARG(QModelIndex, matchIdx));
                    QApplication::processEvents();
                    failures += !require(jumpedLine == 1 && jumpedRight
                                             && jumpedR.endsWith(QStringLiteral("same_meta_a.txt")),
                                         "Activating a Find-in-Files match must emit openAsTextAtLineRequested with exact side and line");
                }
                // v9.1.0 P1 regression: stopSearch must restore enabled UI controls and never deadlock the panel
                auto* stopBtn = v9Folder.findChild<QPushButton*>(QStringLiteral("folderFindInFilesStopBtn"));
                if (stopBtn) {
                    startBtn->click();
                    stopBtn->click();
                    failures += !require(QTest::qWaitFor([&]() { return startBtn->isEnabled(); }, 5000),
                                         "stopSearch must re-enable Start button cleanly without permanent UI deadlock");
                }
            }
            v9Folder.setFindInFilesVisible(false);
        }

        // 6. v9.2.0 Batch 3: Batch Operation Progress Drawer (dual progress + metrics + one-click retry)
        {
            QTemporaryDir drawerDir;
            failures += !require(drawerDir.isValid(), "drawer test temp dir should be valid");
            const QString dLeft = drawerDir.filePath(QStringLiteral("left"));
            const QString dRight = drawerDir.filePath(QStringLiteral("right"));
            QDir().mkpath(dLeft);
            QDir().mkpath(dRight);
            const QString okSrc = dLeft + QStringLiteral("/ok.txt");
            const QString flakySrc = dLeft + QStringLiteral("/flaky.txt");
            const QString okDst = dRight + QStringLiteral("/ok.txt");
            const QString flakyDst = dRight + QStringLiteral("/flaky.txt");
            failures += !require(writeFile(okSrc, QByteArray("GOOD_DATA"))
                                     && writeFile(flakySrc, QByteArray("RETRY_DATA")),
                                 "batch drawer test fixtures should be written");

            FolderComparePage drawerPage;
            drawerPage.resize(1100, 720);
            drawerPage.show();
            drawerPage.setInputPath(false, dLeft);
            drawerPage.setInputPath(true, dRight);
            drawerPage.recompare();
            failures += !require(QTest::qWaitFor([&]() { return !drawerPage.busy(); }, 5000),
                                 "drawer page initial compare should finish");

            auto* exec = drawerPage.findChild<FolderActionExecutor*>();
            auto* drawer = drawerPage.findChild<FolderBatchProgressDrawer*>(QStringLiteral("folderBatchProgressDrawer"));
            auto* overallBar = drawerPage.findChild<QProgressBar*>(QStringLiteral("batchOverallProgressBar"));
            auto* fileBar = drawerPage.findChild<QProgressBar*>(QStringLiteral("batchCurrentFileProgressBar"));
            auto* metricsLbl = drawerPage.findChild<QLabel*>(QStringLiteral("batchDrawerMetricsLabel"));
            auto* issuesTbl = drawerPage.findChild<QTableView*>(QStringLiteral("batchIssuesTable"));
            auto* retryAllBtn = drawerPage.findChild<QPushButton*>(QStringLiteral("batchRetryAllButton"));
            failures += !require(exec && drawer && overallBar && fileBar && metricsLbl && issuesTbl && retryAllBtn,
                                 "FolderBatchProgressDrawer and all dual-progress/retry widgets must exist");

            if (exec && drawer && overallBar && fileBar && metricsLbl && issuesTbl && retryAllBtn) {
                folderoperation::Plan plan;
                plan.leftRoot = dLeft;
                plan.rightRoot = dRight;
                folderoperation::Operation op1;
                op1.type = folderoperation::CopyFile;
                op1.sourcePath = okSrc;
                op1.destinationPath = okDst;
                op1.relativePath = QStringLiteral("ok.txt");
                folderoperation::Operation op2;
                op2.type = folderoperation::CopyFile;
                op2.sourcePath = flakySrc;
                op2.destinationPath = flakyDst;
                op2.relativePath = QStringLiteral("flaky.txt");
                plan.operations << op1 << op2;
                QString prepErr;
                failures += !require(folderoperation::preparePlan(&plan, &prepErr),
                                     "batch drawer test plan should prepare");
                failures += !require(QFile::remove(flakySrc), "simulate transient missing flaky.txt");
                exec->setErrorResolver([](const folderoperation::Operation&, int, const QString&) {
                    return folderoperation::ErrorResolution::SkipAll;
                });
                exec->startOperationPlan(plan, QString(), false, false);
                failures += !require(QTest::qWaitFor([&]() {
                    return !drawerPage.busy() && drawer->isVisible()
                        && issuesTbl->model() && issuesTbl->model()->rowCount() == 1;
                }, 5000), "drawer should stay open showing 1 skipped issue after fault-tolerant batch run");
                failures += !require(overallBar->value() == 1000
                                         && !metricsLbl->text().trimmed().isEmpty()
                                         && issuesTbl->model()->index(0, 1).data().toString() == QStringLiteral("flaky.txt")
                                         && QFileInfo::exists(okDst)
                                         && !QFileInfo::exists(flakyDst),
                                     "drawer should display dual progress, metrics, and flaky.txt in skipped list");

                // Restore flaky.txt and trigger one-click retry from the drawer
                failures += !require(writeFile(flakySrc, QByteArray("RETRY_DATA")),
                                     "restore flaky.txt before one-click retry");
                retryAllBtn->click();
                failures += !require(QTest::qWaitFor([&]() {
                    return !drawerPage.busy() && QFileInfo::exists(flakyDst);
                }, 5000), "one-click retry from drawer should copy restored flaky.txt cleanly");
                failures += !require(issuesTbl->model()->rowCount() == 0 && !drawer->isVisible(),
                                     "drawer should clear issues and auto-collapse after retry succeeds");
            }
        }
    }

    if (failures == 0) {
        std::cout << "All folder compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
