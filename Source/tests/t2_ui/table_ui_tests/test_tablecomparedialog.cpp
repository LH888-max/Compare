#include "tablecomparedialog.h"
#include "bfc_ui_test_support.h"
#include "apptheme.h"
#include "apptheme.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFile>
#include <QHelpEvent>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>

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

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    {
        TableCompareDialog contractPage{QString{}, QString{}};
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
    const QString leftPath = directory.filePath(QStringLiteral("left.csv"));
    const QString rightPath = directory.filePath(QStringLiteral("right.csv"));
    if (!require(writeFile(leftPath, QByteArray(
                     "tenant,id,value,updated,note,name\n"
                     "A,1,10.00,2026-08-07T01:00:00Z,left,A\n"
                     "B,3,30.00,2026-08-07T03:00:00Z,same,B\n"
                     "D,4,40.00,2026-08-07T04:00:00Z,same,D\n"
                     "E,5,50.00,2026-08-07T05:00:00Z,same,E\n"
                     "F,6,60.00,2026-08-07T06:00:00Z,same,F\n"
                     "G,7,70.00,2026-08-07T07:00:00Z,same,G\n"
                     "H,8,80.00,2026-08-07T08:00:00Z,same,H\n"
                     "I,9,90.00,2026-08-07T09:00:00Z,same,I\n"
                     "C,2,20.00,2026-08-07T02:00:00Z,left,C\n"))
                 && writeFile(rightPath, QByteArray(
                     "memo,name,updated,id,value,tenant\n"
                     "right,B,2026-08-07T01:00:30Z,1,10.05,A\n"
                     "same,B,2026-08-07T03:00:00Z,3,30.00,B\n"
                     "same,D,2026-08-07T04:00:00Z,4,40.00,D\n"
                     "same,E,2026-08-07T05:00:00Z,5,50.00,E\n"
                     "same,F,2026-08-07T06:00:00Z,6,60.00,F\n"
                     "same,G,2026-08-07T07:00:00Z,7,70.00,G\n"
                     "same,H,2026-08-07T08:00:00Z,8,80.00,H\n"
                     "same,I,2026-08-07T09:00:00Z,9,90.00,I\n"
                     "right,D,2026-08-07T02:00:30Z,2,20.05,C\n")),
                 "table UI fixtures should be written")) {
        return 1;
    }

    TableCompareDialog dialog(leftPath, rightPath);
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("tableLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("tableRightPath"));
    QSpinBox* keyColumn = dialog.findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
    QLineEdit* additionalKeyColumns = dialog.findChild<QLineEdit*>(
        QStringLiteral("tableAdditionalKeyColumns"));
    QCheckBox* alignColumns = dialog.findChild<QCheckBox*>(QStringLiteral("tableAlignColumns"));
    QLineEdit* ignoredColumns = dialog.findChild<QLineEdit*>(QStringLiteral("tableIgnoredColumns"));
    QDoubleSpinBox* numericTolerance = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("tableNumericTolerance"));
    QSpinBox* dateTimeTolerance = dialog.findChild<QSpinBox*>(QStringLiteral("tableDateTimeTolerance"));
    QCheckBox* externalSort = dialog.findChild<QCheckBox*>(QStringLiteral("tableExternalSort"));
    QSpinBox* maxDifferences = dialog.findChild<QSpinBox*>(
        QStringLiteral("tableMaxDifferences"));
    QCheckBox* stopAtMax = dialog.findChild<QCheckBox*>(
        QStringLiteral("tableStopAtMaxDifferences"));
    QToolButton* advanced = dialog.findChild<QToolButton*>(
        QStringLiteral("tableAdvancedToggle"));
    QWidget* advancedOptions = dialog.findChild<QWidget*>(
        QStringLiteral("tableAdvancedOptions"));
    QSpinBox* sortMemory = dialog.findChild<QSpinBox*>(QStringLiteral("tableSortMemoryMb"));
    QLineEdit* sortTemporaryDirectory = dialog.findChild<QLineEdit*>(
        QStringLiteral("tableSortTemporaryDirectory"));
    QPushButton* sortBrowse = dialog.findChild<QPushButton*>(
        QStringLiteral("tableSortTemporaryBrowse"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("tableStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("tableCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("tableExportButton"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("tableStatus"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("tableResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(
        QStringLiteral("tableRightResults"));
    QPushButton* nextDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedNextDifference"));
    QLabel* differencePosition = dialog.findChild<QLabel*>(
        QStringLiteral("pairedDifferencePosition"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("tablePairedResults"));
    QToolButton* allButton = dialog.findChild<QToolButton*>(QStringLiteral("tableAllButton"));
    QToolButton* differencesButton = dialog.findChild<QToolButton*>(QStringLiteral("tableDifferencesButton"));
    QToolButton* sameButton = dialog.findChild<QToolButton*>(QStringLiteral("tableSameButton"));
    QToolButton* formatButton = dialog.findChild<QToolButton*>(QStringLiteral("tableFormatButton"));
    QToolButton* swapButton = dialog.findChild<QToolButton*>(QStringLiteral("tableSwapButton"));
    if (!require(leftEdit && rightEdit && keyColumn && additionalKeyColumns && alignColumns
                 && ignoredColumns && numericTolerance && dateTimeTolerance
                 && externalSort && maxDifferences && stopAtMax && advanced && advancedOptions
                 && sortMemory && sortTemporaryDirectory && sortBrowse
                 && start && cancel && exportButton && status && table && rightTable
                 && nextDifference && differencePosition && pairedResults
                 && allButton && differencesButton && sameButton
                 && formatButton && swapButton,
                 "table dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model() == rightTable->model()
                     && table->selectionModel() == rightTable->selectionModel()
                     && table->model()->objectName() == QStringLiteral("tableResultsModel"),
                 "table results should use paired virtual views")) {
        return 1;
    }
    if (!require(dialog.minimumWidth() == 760,
                 "table comparison should support the compact window width")) {
        return 1;
    }
    if (!require(allButton->isChecked() && differencesButton->isEnabled()
                     && sameButton->isEnabled() && formatButton->isEnabled()
                     && dialog.findChild<QComboBox*>(QStringLiteral("tableRightSheet")) != nullptr
                     && dialog.findChild<QComboBox*>(QStringLiteral("tableMergeMode")) != nullptr
                     && dialog.findChild<QComboBox*>(QStringLiteral("tableFormulaMode")) != nullptr,
                 "table command states should enable all/diff/same filters and expose sheet/merge/formula controls")) {
        return 1;
    }
    const QString originalLeft = leftEdit->text();
    const QString originalRight = rightEdit->text();
    swapButton->click();
    if (!require(leftEdit->text() == originalRight && rightEdit->text() == originalLeft,
                 "table swap should exchange the real input paths")) {
        return 1;
    }
    swapButton->click();
    dialog.resize(760, 520);
    dialog.show();
    QApplication::processEvents();
    if (!require(!advancedOptions->isVisible() && !maxDifferences->isVisible()
                     && !stopAtMax->isChecked()
                     && qAbs(leftEdit->geometry().center().y()
                      - rightEdit->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2
                     && table->columnWidth(0) >= 64
                     && rightTable->columnWidth(2) >= 48,
                 "compact table layout should keep paths aligned and results dominant")) {
        return 1;
    }
    advanced->click();
    QApplication::processEvents();
    if (!require(advancedOptions->isVisible() && maxDifferences->isVisible(),
                 "table retention and early-stop controls should remain available in comparison rules")) {
        return 1;
    }
    advanced->click();
    QApplication::processEvents();
    if (!require(!advancedOptions->isVisible(),
                 "table rules should return to the content-first collapsed state")) {
        return 1;
    }
    dialog.hide();
    QApplication::processEvents();
    keyColumn->setValue(0);
    additionalKeyColumns->setText(QStringLiteral("1"));
    alignColumns->setChecked(true);
    ignoredColumns->setText(QStringLiteral("4"));
    numericTolerance->setValue(0.1);
    dateTimeTolerance->setValue(60);
    externalSort->setChecked(true);
    sortMemory->setValue(1);
    sortTemporaryDirectory->setText(directory.path());
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "table comparison should start through the dialog")) {
        return 1;
    }

    int failures = 0;
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled()
                         && !externalSort->isEnabled() && !sortMemory->isEnabled()
                         && !sortTemporaryDirectory->isEnabled() && !sortBrowse->isEnabled(),
                         "table controls should lock while comparison is running");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (start->isEnabled() && table->model()->rowCount() == 9) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    const bool dark = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor sameBg = apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
    const QColor modLeftBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor modRightBg = apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
    const QColor diffRowBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    failures += !require(start->isEnabled() && !cancel->isEnabled()
                         && table->model()->rowCount() == 9,
                         "table all filter should display both differing and identical rows");
    sameButton->click();
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 7
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("相同")
                         && table->model()->index(0, 0).data(Qt::BackgroundRole).value<QColor>()
                                == sameBg,
                         "table same filter should display only identical rows with green background");
    differencesButton->click();
    QApplication::processEvents();
    failures += !require(start->isEnabled() && !cancel->isEnabled()
                         && table->model()->rowCount() == 2
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("修改")
                         && table->model()->index(0, 1).data().toString() == QStringLiteral("2")
                         && exportButton->isEnabled()
                         && table->model()->index(0, 5).data().toString() == QStringLiteral("A | 1")
                         && table->model()->columnCount() == 11
                         && table->model()->index(0, 6).data().toString()
                                == QStringLiteral("name [5]")
                         && table->model()->index(0, 7).data().toString()
                                == QStringLiteral("name [5] = A")
                         && table->model()->index(0, 8).data().toString()
                                == QStringLiteral("name [5] = B")
                         && table->model()->index(0, 7).data(Qt::BackgroundRole).value<QColor>()
                                == modLeftBg
                         && table->model()->index(0, 8).data(Qt::BackgroundRole).value<QColor>()
                                == modRightBg
                         && table->model()->index(0, 0).data(Qt::BackgroundRole).value<QColor>()
                                == diffRowBg
                         && table->isSortingEnabled(),
                         "dialog rules should align columns and suppress tolerated or ignored differences");
    failures += !require(table->isColumnHidden(2) && table->isColumnHidden(4)
                         && table->isColumnHidden(8) && table->isColumnHidden(10)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(1)
                         && rightTable->isColumnHidden(3)
                         && rightTable->isColumnHidden(5)
                         && rightTable->isColumnHidden(7)
                         && rightTable->isColumnHidden(9),
                         "table panes should show side values without repeating common metadata");
    failures += !require(table->model()->headerData(1, Qt::Horizontal).toString()
                                == QString::fromUtf8("行")
                         && table->model()->headerData(7, Qt::Horizontal).toString()
                                == QString::fromUtf8("变化字段"),
                         "table headers should avoid redundant side prefixes in narrow panes");
    failures += !require(nextDifference->isEnabled()
                         && table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(QString::fromUtf8("差异 1 / 2")),
                         "table comparison should open on the first difference");
    QImage paintedCell(96, 24, QImage::Format_ARGB32_Premultiplied);
    paintedCell.fill(Qt::transparent);
    QStyleOptionViewItem paintOption;
    paintOption.rect = paintedCell.rect();
    paintOption.state = QStyle::State_Enabled;
    paintOption.palette = table->palette();
    paintOption.font = table->font();
    paintOption.fontMetrics = table->fontMetrics();
    paintOption.widget = table;
    {
        QPainter painter(&paintedCell);
        table->itemDelegate()->paint(&painter, paintOption, table->model()->index(0, 0));
    }
    failures += !require(paintedCell.pixelColor(0, 0) == diffRowBg,
                         "difference backgrounds should fill the complete cell without rounded gaps");
    paintedCell.fill(Qt::transparent);
    paintOption.state |= QStyle::State_Selected;
    {
        QPainter painter(&paintedCell);
        table->itemDelegate()->paint(&painter, paintOption, table->model()->index(0, 0));
    }
    const bool cellDark = table->palette().color(QPalette::Base).lightnessF() < 0.5;
    failures += !require(paintedCell.pixelColor(0, 0) == apptheme::accentColor(cellDark),
                         "the current difference should draw an accent bar on the left edge");
    failures += !require(paintedCell.pixelColor(90, 2) == apptheme::accentSoftColor(cellDark),
                         "the current difference should use one continuous soft accent row background");
    table->horizontalHeader()->setSectionResizeMode(9, QHeaderView::Fixed);
    table->setColumnWidth(9, 72);
    QApplication::processEvents();
    const QModelIndex previewIndex = table->model()->index(0, 9);
    QStyleOptionViewItem tooltipOption;
    tooltipOption.rect = table->visualRect(previewIndex);
    const QPoint tooltipPoint = tooltipOption.rect.center();
    QHelpEvent tooltipEvent(QEvent::ToolTip,
                            tooltipPoint,
                            table->viewport()->mapToGlobal(tooltipPoint));
    failures += !require(table->itemDelegate(previewIndex)->helpEvent(
                             &tooltipEvent, table, tooltipOption, previewIndex)
                         && QToolTip::text() == previewIndex.data().toString(),
                         "an elided table preview should expose its complete text on hover");
    QToolTip::hideText();
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/table.png")),
                             "populated table capture should be saved");
    }
    const QString structuredCaptureDir = qEnvironmentVariable(
        "STRUCTURED_FIELD_CAPTURE_DIR");
    if (!structuredCaptureDir.isEmpty()) {
        dialog.show();
        QApplication::processEvents();
        failures += !require(dialog.grab().save(
                                 structuredCaptureDir
                                     + QStringLiteral("/V3.31_TABLE_FIELDS_150.png")),
                             "structured table field screenshot should be saved");
    }
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(QString::fromUtf8("差异 2 / 2")),
                         "table difference navigation should synchronize both sides");
    table->sortByColumn(5, Qt::DescendingOrder);
    failures += !require(table->model()->index(0, 5).data().toString() == QStringLiteral("C | 2")
                         && table->model()->index(1, 5).data().toString() == QStringLiteral("A | 1"),
                         "virtual table results should preserve descending string sorting");
    table->sortByColumn(5, Qt::AscendingOrder);
    failures += !require(table->model()->index(0, 5).data().toString() == QStringLiteral("A | 1")
                         && table->model()->index(1, 5).data().toString() == QStringLiteral("C | 2"),
                         "virtual table results should preserve ascending string sorting");
    table->sortByColumn(1, Qt::AscendingOrder);
    failures += !require(table->model()->index(0, 1).data().toString() == QStringLiteral("2")
                         && table->model()->index(1, 1).data().toString() == QStringLiteral("10"),
                         "table row numbers should sort numerically rather than lexically");
    const QString sortCaptureDir = qEnvironmentVariable("COMPARE_SORT_CAPTURE_DIR");
    if (!sortCaptureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 sortCaptureDir + QStringLiteral("/table_row_ascending.png")),
                             "numeric table row sort capture should be saved");
    }
    table->sortByColumn(1, Qt::DescendingOrder);
    failures += !require(table->model()->index(0, 1).data().toString() == QStringLiteral("10")
                         && table->model()->index(1, 1).data().toString() == QStringLiteral("2"),
                         "table descending row sort should reverse the numeric order");
    failures += !require(status->text().contains(QString::fromUtf8("表格比较完成")),
                         "table dialog should report completion");

    // F3a-2: Cell diff detail panel, column reorder/reset, quick keyword search, and ignore column helper
    QLineEdit* searchEdit = dialog.findChild<QLineEdit*>(QStringLiteral("tableSearchEdit"));
    QLabel* filterCount = dialog.findChild<QLabel*>(QStringLiteral("tableFilterCount"));
    QToolButton* detailButton = dialog.findChild<QToolButton*>(QStringLiteral("tableDetailButton"));
    QTreeWidget* detailTree = dialog.findChild<QTreeWidget*>(QStringLiteral("tableCellDetailTree"));
    failures += !require(searchEdit && filterCount && detailButton && detailTree,
                         "F3a-2 table controls (search, filter count, detail toggle, detail tree) should exist");
    if (detailTree) {
        failures += !require(detailTree->topLevelItemCount() >= 1
                                 && detailTree->topLevelItem(0)->text(0) == QStringLiteral("name [5]")
                                 && detailTree->topLevelItem(0)->text(1) == QStringLiteral("C")
                                 && detailTree->topLevelItem(0)->text(2) == QStringLiteral("D"),
                             "cell detail inspector should list changed column name and A/B values for current row");
    }
    failures += !require(table->horizontalHeader()->sectionsMovable()
                             && rightTable->horizontalHeader()->sectionsMovable(),
                         "table headers should allow user column reordering");
    table->setColumnHidden(3, true);
    dialog.resetColumnLayout();
    failures += !require(!table->isColumnHidden(3) && table->isColumnHidden(2),
                         "resetColumnLayout should restore default visible columns");
    dialog.setSearchFilter(QStringLiteral("C | 2"));
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 1
                             && table->model()->index(0, 5).data().toString() == QStringLiteral("C | 2")
                             && filterCount && filterCount->text().contains(QStringLiteral("1 / 2")),
                         "quick keyword search should filter rows in-place without rerunning compare");
    dialog.setSearchFilter(QString());
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 2,
                         "clearing keyword search should restore all filtered rows");
    failures += !require(!dialog.ignoreDataColumn(0, false)
                             && status->text().contains(QString::fromUtf8("关键列不能同时设为忽略列")),
                         "ignoreDataColumn should reject key columns with Chinese diagnostic");
    failures += !require(dialog.ignoreDataColumn(5, false)
                             && ignoredColumns->text().contains(QStringLiteral("5")),
                         "ignoreDataColumn should append non-key column to ignoredColumnsEdit");

    dialog.hide();
    QApplication::processEvents();

    if (failures == 0) {
        std::cout << "All table compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
