#include "tablecomparepage.h"
#include "tablegridview.h"
#include "atomicdocumentwriter.h"
#include "bfc_ui_test_support.h"
#include "apptheme.h"
#include "xls_table_adapter.h"
#include "xlsx_table_adapter.h"

#include "third_party/qxlsx/header/xlsxdocument.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFile>
#include <QHelpEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabBar>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>

#include <cstring>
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

bool writeMinimalMultiSheetXls(const QString& path, const QString& valB2)
{
    auto u16 = [](QByteArray& b, quint16 v) {
        b.append(static_cast<char>(v & 0xFF));
        b.append(static_cast<char>((v >> 8) & 0xFF));
    };
    auto u32 = [](QByteArray& b, quint32 v) {
        b.append(static_cast<char>(v & 0xFF));
        b.append(static_cast<char>((v >> 8) & 0xFF));
        b.append(static_cast<char>((v >> 16) & 0xFF));
        b.append(static_cast<char>((v >> 24) & 0xFF));
    };
    auto rec = [&](QByteArray& b, quint16 id, const QByteArray& p) {
        u16(b, id); u16(b, static_cast<quint16>(p.size())); b.append(p);
    };
    auto b8Str = [&](const QString& s, bool twoByte) {
        QByteArray o;
        if (twoByte) u16(o, static_cast<quint16>(s.size()));
        else o.append(static_cast<char>(static_cast<quint8>(s.size())));
        o.append(static_cast<char>(1)); // UTF-16LE
        for (QChar ch : s) u16(o, ch.unicode());
        return o;
    };
    auto bof = [&](quint16 type) {
        QByteArray p; u16(p, 0x0600); u16(p, type); u16(p, 0); u16(p, 0); u32(p, 0); u32(p, 0);
        return p;
    };
    auto lsst = [&](quint16 r, quint16 c, quint32 idx) {
        QByteArray p; u16(p, r); u16(p, c); u16(p, 0); u32(p, idx);
        return p;
    };

    const QStringList sst = {QStringLiteral("编号"), QStringLiteral("名称"), QStringLiteral("1"),
                             valB2, QStringLiteral("第二表"), QStringLiteral("一致值")};
    QByteArray s0, s1;
    rec(s0, 0x0809, bof(0x0010));
    rec(s0, 0x00FD, lsst(0, 0, 0)); rec(s0, 0x00FD, lsst(0, 1, 1));
    rec(s0, 0x00FD, lsst(1, 0, 2)); rec(s0, 0x00FD, lsst(1, 1, 3));
    rec(s0, 0x000A, QByteArray());
    rec(s1, 0x0809, bof(0x0010));
    rec(s1, 0x00FD, lsst(0, 0, 4)); rec(s1, 0x00FD, lsst(1, 0, 5));
    rec(s1, 0x000A, QByteArray());

    auto makeGlobals = [&](quint32 o0, quint32 o1) {
        QByteArray g;
        rec(g, 0x0809, bof(0x0005));
        QByteArray cp; u16(cp, 1200); rec(g, 0x0042, cp);
        QByteArray b0; u32(b0, o0); b0.append('\0'); b0.append('\0'); b0.append(b8Str(QStringLiteral("明细"), false));
        QByteArray b1; u32(b1, o1); b1.append('\0'); b1.append('\0'); b1.append(b8Str(QStringLiteral("附表"), false));
        rec(g, 0x0085, b0); rec(g, 0x0085, b1);
        QByteArray sb; u32(sb, static_cast<quint32>(sst.size())); u32(sb, static_cast<quint32>(sst.size()));
        for (const QString& t : sst) sb.append(b8Str(t, true));
        rec(g, 0x00FC, sb);
        rec(g, 0x000A, QByteArray());
        return g;
    };
    const quint32 gLen = static_cast<quint32>(makeGlobals(0, 0).size());
    QByteArray wb = makeGlobals(gLen, gLen + static_cast<quint32>(s0.size()));
    wb.append(s0); wb.append(s1);
    const int padded = qMax(4096, ((wb.size() + 511) / 512) * 512);
    wb.append(QByteArray(padded - wb.size(), '\0'));
    const quint32 secs = static_cast<quint32>(wb.size() / 512);

    QByteArray ole;
    u32(ole, 0xE011CFD0u); u32(ole, 0xE11AB1A1u); ole.append(QByteArray(16, '\0'));
    u16(ole, 0x003Eu); u16(ole, 0x0003u); u16(ole, 0xFFFEu); u16(ole, 9u); u16(ole, 6u);
    ole.append(QByteArray(10, '\0'));
    u32(ole, 1u); u32(ole, 1u); u32(ole, 0u); u32(ole, 4096u);
    u32(ole, 0xFFFFFFFEu); u32(ole, 0u); u32(ole, 0xFFFFFFFEu); u32(ole, 0u);
    u32(ole, 0u); for (int i = 1; i < 109; ++i) u32(ole, 0xFFFFFFFFu);
    u32(ole, 0xFFFFFFFDu); u32(ole, 0xFFFFFFFEu);
    for (quint32 k = 0; k < secs; ++k) u32(ole, (k + 1 < secs) ? (2u + k + 1u) : 0xFFFFFFFEu);
    for (quint32 k = 2 + secs; k < 128; ++k) u32(ole, 0xFFFFFFFFu);
    auto pss = [](const QString& name, quint8 type, quint32 child, quint32 start, quint32 size) {
        QByteArray e(128, '\0');
        for (int i = 0; i < name.size() && i < 31; ++i) {
            e[i * 2] = static_cast<char>(name.at(i).unicode() & 0xFF);
            e[i * 2 + 1] = static_cast<char>((name.at(i).unicode() >> 8) & 0xFF);
        }
        const quint16 bs = static_cast<quint16>((name.size() + 1) * 2);
        e[64] = static_cast<char>(bs & 0xFF); e[65] = static_cast<char>((bs >> 8) & 0xFF);
        e[66] = static_cast<char>(type); e[67] = 1;
        auto w32 = [&](int o, quint32 v) {
            e[o] = static_cast<char>(v & 0xFF); e[o + 1] = static_cast<char>((v >> 8) & 0xFF);
            e[o + 2] = static_cast<char>((v >> 16) & 0xFF); e[o + 3] = static_cast<char>((v >> 24) & 0xFF);
        };
        w32(68, 0xFFFFFFFFu); w32(72, 0xFFFFFFFFu); w32(76, child); w32(116, start); w32(120, size);
        return e;
    };
    ole.append(pss(QStringLiteral("Root Entry"), 5, 1, 0xFFFFFFFEu, 0));
    ole.append(pss(QStringLiteral("Workbook"), 2, 0xFFFFFFFFu, 2, static_cast<quint32>(wb.size())));
    ole.append(QByteArray(256, '\0'));
    ole.append(wb);
    return writeFile(path, ole);
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    {
        TableComparePage contractPage{QString{}, QString{}};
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

    TableComparePage dialog(leftPath, rightPath);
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
    QToolButton* advanced = dialog.findChild<QToolButton*>(
        QStringLiteral("tableAdvancedToggle"));
    QWidget* advancedOptions = dialog.findChild<QWidget*>(
        QStringLiteral("tableAdvancedOptions"));
    if (!require(dialog.findChild<QSpinBox*>(QStringLiteral("tableSortMemoryMb")) == nullptr
                 && dialog.findChild<QLineEdit*>(QStringLiteral("tableSortTemporaryDirectory")) == nullptr
                 && dialog.findChild<QPushButton*>(QStringLiteral("tableSortTemporaryBrowse")) == nullptr
                 && dialog.findChild<QSpinBox*>(QStringLiteral("tableLookahead")) == nullptr
                 && dialog.findChild<QSpinBox*>(QStringLiteral("tableRecordSizeMb")) == nullptr
                 && dialog.findChild<QSpinBox*>(QStringLiteral("tableMaxDifferences")) == nullptr
                 && dialog.findChild<QCheckBox*>(QStringLiteral("tableStopAtMaxDifferences")) == nullptr,
                 "forbidden low-level table engine knobs must not be exposed in UI")) {
        return 1;
    }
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
    QToolButton* gridViewButton = dialog.findChild<QToolButton*>(QStringLiteral("tableGridViewButton"));
    QToolButton* summaryViewButton = dialog.findChild<QToolButton*>(QStringLiteral("tableSummaryViewButton"));
    QWidget* gridView = dialog.findChild<QWidget*>(QStringLiteral("tableGridView"));
    QTableView* gridLeft = dialog.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
    QTableView* gridRight = dialog.findChild<QTableView*>(QStringLiteral("tableGridRight"));
    if (!require(leftEdit && rightEdit && keyColumn && additionalKeyColumns && alignColumns
                 && ignoredColumns && numericTolerance && dateTimeTolerance
                 && externalSort && advanced && advancedOptions
                 && start && cancel && exportButton && status && table && rightTable
                 && nextDifference && differencePosition && pairedResults
                 && allButton && differencesButton && sameButton
                 && formatButton && swapButton
                 && gridViewButton && summaryViewButton && gridView && gridLeft && gridRight,
                 "table dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(gridViewButton->isChecked() && !summaryViewButton->isChecked() && dialog.isGridMode(),
                 "table comparison should default to dual-pane spreadsheet grid view")) {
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
    if (!require(gridView->isVisible() && gridView->height() > dialog.height() / 2
                     && gridLeft->isVisible() && gridRight->isVisible(),
                 "compact table layout should show dual-pane spreadsheet grid by default")) {
        return 1;
    }
    summaryViewButton->click();
    QApplication::processEvents();
    if (!require(!advancedOptions->isVisible()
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
    auto* rulesTabBar = dialog.findChild<QTabBar*>(QStringLiteral("sessionRulesTabs"));
    if (!require(advancedOptions->isVisible() && rulesTabBar != nullptr && rulesTabBar->count() == 3,
                 "table comparison rules dialog should open with 3 structured tabs")) {
        return 1;
    }
    rulesTabBar->setCurrentIndex(1);
    QApplication::processEvents();
    if (!require(numericTolerance->isVisible() && dateTimeTolerance->isVisible(),
                 "table tolerance controls should remain available in comparison rules")) {
        return 1;
    }
    rulesTabBar->setCurrentIndex(0);
    advanced->click();
    QApplication::processEvents();
    if (!require(!advancedOptions->isVisible(),
                 "table rules should return to the content-first collapsed state")) {
        return 1;
    }
    dialog.hide();
    QApplication::processEvents();
    keyColumn->setValue(1);
    additionalKeyColumns->setText(QStringLiteral("2"));
    alignColumns->setChecked(true);
    ignoredColumns->setText(QStringLiteral("5"));
    numericTolerance->setValue(0.1);
    dateTimeTolerance->setValue(60);
    externalSort->setChecked(true);
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "table comparison should start through the dialog")) {
        return 1;
    }

    int failures = 0;
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled()
                         && !externalSort->isEnabled(),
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
    const QColor modLeftBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor modRightBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor diffRowBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    failures += !require(start->isEnabled() && !cancel->isEnabled()
                         && table->model()->rowCount() == 9,
                         "table all filter should display both differing and identical rows");
    sameButton->click();
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 7
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("相同")
                         && !table->model()->index(0, 0).data(Qt::BackgroundRole).isValid(),
                         "table same filter should display identical rows with neutral background");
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
                                == QStringLiteral("name [F]")
                         && table->model()->index(0, 7).data().toString()
                                == QStringLiteral("name [F] = A")
                         && table->model()->index(0, 8).data().toString()
                                == QStringLiteral("name [F] = B")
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
    // v7.4.0 Apple design: top hairline focus edge replaces 3px Fluent left bar
    failures += !require(paintedCell.pixelColor(0, 3) != apptheme::accentColor(cellDark)
                             && paintedCell.pixelColor(20, 0) != paintedCell.pixelColor(90, 2),
                         "the current difference should draw a subtle top hairline without 3px Fluent left bar");
    failures += !require(paintedCell.pixelColor(90, 2) != apptheme::accentSoftColor(cellDark)
                             && paintedCell.pixelColor(90, 2) != diffRowBg,
                         "the current difference should preserve diff tint instead of washing out to flat accentSoft");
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
    failures += !require(searchEdit && filterCount && detailButton && detailTree
                         && !detailButton->isChecked(),
                         "F3a-2 table controls should exist and detail pane should default collapsed");
    if (detailTree) {
        failures += !require(detailTree->topLevelItemCount() >= 1
                                 && detailTree->topLevelItem(0)->text(0) == QStringLiteral("name [F]")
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

    // v6.2.0-2: Dual-pane spreadsheet grid verification (full columns, scroll sync, GB18030 CSV & XLSX writeback + snapshot guard)
    dialog.show();
    gridViewButton->click();
    QApplication::processEvents();
    failures += !require(dialog.isGridMode() && gridView->isVisible()
                             && gridLeft->model()->rowCount() == 2
                             && gridLeft->model()->columnCount() == 7
                             && gridRight->model()->columnCount() == 7
                             && gridLeft->model()->index(0, 4).data().toString().startsWith(QStringLiteral("2026-08-07"))
                             && gridLeft->model()->headerData(5, Qt::Horizontal).toString().contains(QStringLiteral("[忽略]")),
                         "dual-pane grid should display all 6 data columns including middle columns and ignored marker");
    gridLeft->horizontalScrollBar()->setValue(40);
    QApplication::processEvents();
    failures += !require(gridLeft->horizontalScrollBar()->maximum() > 0
                             && gridLeft->horizontalScrollBar()->value() > 0
                             && gridLeft->horizontalScrollBar()->value() == gridRight->horizontalScrollBar()->value(),
                         "dual-pane grid should synchronize horizontal scrolling between panes");

    const auto waitIdle = [&](TableComparePage& dlg, int timeoutMs = 5000) {
        QEventLoop waitLoop;
        QTimer tLimit;
        tLimit.setSingleShot(true);
        tLimit.setInterval(timeoutMs);
        QObject::connect(&tLimit, &QTimer::timeout, &waitLoop, &QEventLoop::quit);
        QTimer tPoll;
        tPoll.setInterval(20);
        QObject::connect(&tPoll, &QTimer::timeout, [&]() {
            if (!dlg.busy()) waitLoop.quit();
        });
        tLimit.start();
        tPoll.start();
        waitLoop.exec();
    };

    // 1. GB18030 + CRLF CSV inline edit, row copy, and external modification rejection
    {
        const QString gbLeft = directory.filePath(QStringLiteral("gb_left.csv"));
        const QString gbRight = directory.filePath(QStringLiteral("gb_right.csv"));
        QString encErr;
        failures += !require(
            atomicwriter::writeTextWithEncoding(
                gbLeft, QStringLiteral("名称,价格,备注\r\n苹果,10,旧备注\r\n香蕉,20,相同\r\n"),
                textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"), &encErr)
                && atomicwriter::writeTextWithEncoding(
                    gbRight, QStringLiteral("名称,价格,备注\r\n苹果,12,新备注\r\n香蕉,20,相同\r\n"),
                    textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"), &encErr),
            "GB18030 CSV fixtures for grid editing should be written");
        TableComparePage csvDlg(gbLeft, gbRight);
        csvDlg.resize(1000, 620);
        csvDlg.show();
        csvDlg.runCompare();
        waitIdle(csvDlg);
        auto* gLeft = csvDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        auto* gRight = csvDlg.findChild<QTableView*>(QStringLiteral("tableGridRight"));
        auto* errBanner = csvDlg.findChild<QWidget*>(QStringLiteral("tableWriteErrorBanner"));
        auto* errLabel = csvDlg.findChild<QLabel*>(QStringLiteral("tableWriteErrorText"));
        auto* dlgStatus = csvDlg.findChild<QLabel*>(QStringLiteral("tableStatus"));
        failures += !require(gLeft && gRight && errBanner && errLabel && dlgStatus
                                 && gRight->model()->rowCount() == 2
                                 && gRight->model()->index(0, 2).data().toString() == QStringLiteral("12"),
                             "grid should load GB18030 CSV rows and cells");

        // Inline edit Right price 12 -> 10 stages in dirty buffer first, then saves atomically via Ctrl+S
        gRight->model()->setData(gRight->model()->index(0, 2), QStringLiteral("10"), Qt::EditRole);
        QApplication::processEvents();
        QString cellCheck;
        failures += !require(
            csvDlg.hasUnsavedChanges()
                && gRight->model()->index(0, 2).data().toString() == QStringLiteral("10")
                && tablecompare::readCsvCell(gbRight, ',', 2, 1, &cellCheck, &encErr)
                && cellCheck == QStringLiteral("12"),
            "grid inline edit should stage in dirty buffer before Ctrl+S save");
        failures += !require(csvDlg.savePendingEdits(), "savePendingEdits should start batch atomic CSV save");
        waitIdle(csvDlg);
        atomicwriter::FileSnapshot afterCsv;
        failures += !require(
            !csvDlg.hasUnsavedChanges()
                && atomicwriter::captureSnapshot(gbRight, &afterCsv, &encErr)
                && afterCsv.encoding == textcodec::Encoding::Gb18030
                && afterCsv.lineEnding == QByteArrayLiteral("\r\n")
                && tablecompare::readCsvCell(gbRight, ',', 2, 1, &cellCheck, &encErr)
                && cellCheck == QStringLiteral("10")
                && gRight->model()->index(0, 2).data().toString() == QStringLiteral("10"),
            "batch atomic save should update GB18030+CRLF CSV and refresh view");

        // Whole-row copy Left -> Right stages in buffer then resolves all row differences on save
        csvDlg.copyGridRow(0, true);
        QApplication::processEvents();
        failures += !require(csvDlg.hasUnsavedChanges() && csvDlg.savePendingEdits(),
                             "copyGridRow L->R should stage and save atomically");
        waitIdle(csvDlg);
        failures += !require(
            tablecompare::readCsvCell(gbRight, ',', 2, 2, &cellCheck, &encErr)
                && cellCheck == QStringLiteral("旧备注")
                && dlgStatus->text().contains(QStringLiteral("内容相同")),
            "grid copyGridRow L->R should copy full row atomically and resolve all row differences");

        // External modification MUST be blocked on save without overwriting external file
        failures += !require(
            atomicwriter::writeTextWithEncoding(
                gbRight, QStringLiteral("名称,价格,备注\r\n苹果,999,外部修改\r\n香蕉,20,相同\r\n"),
                textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"), &encErr),
            "external modification fixture should succeed");
        gRight->model()->setData(gRight->model()->index(0, 2), QStringLiteral("777"), Qt::EditRole);
        QApplication::processEvents();
        csvDlg.savePendingEdits();
        waitIdle(csvDlg);
        failures += !require(
            errBanner->isVisible()
                && errLabel->text().contains(QStringLiteral("外部发生变化"))
                && csvDlg.hasUnsavedChanges()
                && tablecompare::readCsvCell(gbRight, ',', 2, 1, &cellCheck, &encErr)
                && cellCheck == QStringLiteral("999"),
            "external modification must abort batch save without overwriting external changes");
        csvDlg.discardUnsavedChanges();
        csvDlg.hide();
    }

    // 2. Multi-sheet .xlsx dual-pane grid inline edit, cell copy, untouched sheet preservation, and external tampering guard
    {
        const QString xLeft = directory.filePath(QStringLiteral("grid_left.xlsx"));
        const QString xRight = directory.filePath(QStringLiteral("grid_right.xlsx"));
        const auto buildBook = [](const QString& path, const QString& valB2) {
            QXlsx::Document doc;
            doc.addSheet(QStringLiteral("Data"));
            doc.selectSheet(QStringLiteral("Data"));
            doc.write(1, 1, QStringLiteral("编号"));
            doc.write(1, 2, QStringLiteral("产品"));
            doc.write(2, 1, 1);
            doc.write(2, 2, valB2);
            doc.addSheet(QStringLiteral("Other"));
            doc.selectSheet(QStringLiteral("Other"));
            doc.write(1, 1, QStringLiteral("第二工作表完好"));
            return doc.saveAs(path);
        };
        failures += !require(buildBook(xLeft, QStringLiteral("左侧成品"))
                                 && buildBook(xRight, QStringLiteral("右侧旧值")),
                             "multi-sheet XLSX fixtures should be created");
        TableComparePage xlsxDlg(xLeft, xRight);
        xlsxDlg.resize(1000, 620);
        xlsxDlg.show();
        xlsxDlg.runCompare();
        waitIdle(xlsxDlg);
        auto* gRight = xlsxDlg.findChild<QTableView*>(QStringLiteral("tableGridRight"));
        auto* errBanner = xlsxDlg.findChild<QWidget*>(QStringLiteral("tableWriteErrorBanner"));
        auto* errLabel = xlsxDlg.findChild<QLabel*>(QStringLiteral("tableWriteErrorText"));
        auto* dlgStatus = xlsxDlg.findChild<QLabel*>(QStringLiteral("tableStatus"));
        failures += !require(gRight && errBanner && errLabel && dlgStatus
                                 && gRight->model()->rowCount() == 1
                                 && gRight->model()->index(0, 2).data().toString() == QStringLiteral("右侧旧值"),
                             "grid should load multi-sheet XLSX cells");

        // Inline edit .xlsx cell B2 through grid model setData + batch save
        gRight->model()->setData(gRight->model()->index(0, 2), QStringLiteral("右侧新值"), Qt::EditRole);
        QApplication::processEvents();
        failures += !require(xlsxDlg.hasUnsavedChanges() && xlsxDlg.savePendingEdits(),
                             "xlsx inline edit should stage and trigger batch save");
        waitIdle(xlsxDlg);
        QString checkVal, checkOther, xErr;
        failures += !require(
            !xlsxDlg.hasUnsavedChanges()
                && xlsxcompare::readCellFromXlsx(xRight, QStringLiteral("Data"), 2, 2, &checkVal, &xErr)
                && checkVal == QStringLiteral("右侧新值")
                && xlsxcompare::readCellFromXlsx(xRight, QStringLiteral("Other"), 1, 1, &checkOther, &xErr)
                && checkOther == QStringLiteral("第二工作表完好"),
            "grid inline edit should atomically update .xlsx cell while preserving other worksheets");

        // Copy cell Left -> Right makes both workbooks equal on save
        xlsxDlg.copyGridCell(0, 1, true);
        QApplication::processEvents();
        failures += !require(xlsxDlg.savePendingEdits(), "xlsx copyGridCell save should start");
        waitIdle(xlsxDlg);
        failures += !require(
            xlsxcompare::readCellFromXlsx(xRight, QStringLiteral("Data"), 2, 2, &checkVal, &xErr)
                && checkVal == QStringLiteral("左侧成品")
                && dlgStatus->text().contains(QStringLiteral("内容相同")),
            "grid copyGridCell L->R should write .xlsx cell atomically and resolve difference");

        // External .xlsx modification MUST be rejected on save
        failures += !require(buildBook(xRight, QStringLiteral("外部Excel修改")),
                             "external XLSX modification fixture should succeed");
        gRight->model()->setData(gRight->model()->index(0, 2), QStringLiteral("不应覆写"), Qt::EditRole);
        QApplication::processEvents();
        xlsxDlg.savePendingEdits();
        waitIdle(xlsxDlg);
        failures += !require(
            errBanner->isVisible()
                && errLabel->text().contains(QStringLiteral("外部发生变化"))
                && xlsxcompare::readCellFromXlsx(xRight, QStringLiteral("Data"), 2, 2, &checkVal, &xErr)
                && checkVal == QStringLiteral("外部Excel修改"),
            "external XLSX modification must be blocked without overwriting disk workbook");
        xlsxDlg.discardUnsavedChanges();
        xlsxDlg.hide();
    }

    // 3. v6.5.0-1: SSOT >64 columns (80 cols), >256-char cell (no truncation), multi-cell TSV Ctrl+C,
    //    CSV hides sheet selector row, and right changed cell is NOT painted green (DiffColorRole::Equal).
    {
        const QString wideL = directory.filePath(QStringLiteral("wide80_left.csv"));
        const QString wideR = directory.filePath(QStringLiteral("wide80_right.csv"));
        QStringList hdr, r1L, r1R, r2L, r2R;
        const QString longValL = QString(320, QLatin1Char('A')) + QStringLiteral("_LEFT_END");
        const QString longValR = QString(320, QLatin1Char('A')) + QStringLiteral("_RIGHT_END");
        for (int c = 0; c < 80; ++c) {
            hdr << QStringLiteral("c%1").arg(c + 1);
            r1L << (c == 79 ? QStringLiteral("col80_left") : (c == 1 ? longValL : QStringLiteral("v1_%1").arg(c)));
            r1R << (c == 79 ? QStringLiteral("col80_right") : (c == 1 ? longValR : QStringLiteral("v1_%1").arg(c)));
            r2L << QStringLiteral("v2_%1").arg(c);
            r2R << QStringLiteral("v2_%1").arg(c);
        }
        const QByteArray csvWideL = (hdr.join(',') + '\n' + r1L.join(',') + '\n' + r2L.join(',') + '\n').toUtf8();
        const QByteArray csvWideR = (hdr.join(',') + '\n' + r1R.join(',') + '\n' + r2R.join(',') + '\n').toUtf8();
        failures += !require(writeFile(wideL, csvWideL) && writeFile(wideR, csvWideR),
                             "80-column wide CSV fixtures should be written");
        TableComparePage wideDlg(wideL, wideR);
        wideDlg.resize(1000, 620);
        wideDlg.show();
        wideDlg.runCompare();
        waitIdle(wideDlg);

        auto* gLeft = wideDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        auto* gRight = wideDlg.findChild<QTableView*>(QStringLiteral("tableGridRight"));
        auto* leftSheet = wideDlg.findChild<QComboBox*>(QStringLiteral("tableXlsxSheet"));
        auto* rightSheet = wideDlg.findChild<QComboBox*>(QStringLiteral("tableRightSheet"));
        failures += !require(gLeft && gRight && leftSheet && rightSheet
                                 && !leftSheet->isVisible() && !rightSheet->isVisible(),
                             "CSV table comparison should hide XLSX/HTML sheet selector row");
        failures += !require(gLeft->model()->columnCount() == 81 && gRight->model()->columnCount() == 81,
                             "table grid should capture all 80 columns beyond legacy 64-col cap");
        const QString cell80L = gLeft->model()->index(0, 80).data(Qt::DisplayRole).toString();
        const QString cell80R = gRight->model()->index(0, 80).data(Qt::DisplayRole).toString();
        const QString cellLongR = gRight->model()->index(0, 2).data(Qt::DisplayRole).toString();
        failures += !require(cell80L == QStringLiteral("col80_left")
                                 && cell80R == QStringLiteral("col80_right")
                                 && cellLongR == longValR,
                             "80th column and >256-char cells must render completely without 64-col or 256-char truncation");

        const bool gridDark = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
        const QColor rightChangedBg = gRight->model()->index(0, 2).data(Qt::BackgroundRole).value<QColor>();
        failures += !require(rightChangedBg == apptheme::diffColor(apptheme::DiffColorRole::Different, gridDark)
                                 && rightChangedBg != apptheme::diffColor(apptheme::DiffColorRole::Equal, gridDark),
                             "right modified cell in grid must use Different color instead of Equal green");

        // Multi-cell selection Ctrl+C should copy full TSV block (2 rows x 2 cols)
        gLeft->selectionModel()->clearSelection();
        gLeft->selectionModel()->setCurrentIndex(gLeft->model()->index(0, 1), QItemSelectionModel::NoUpdate);
        QItemSelection blockSel(gLeft->model()->index(0, 1), gLeft->model()->index(1, 2));
        gLeft->selectionModel()->select(blockSel, QItemSelectionModel::Select);
        QKeyEvent copyEv(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier);
        QApplication::sendEvent(gLeft, &copyEv);
        QApplication::processEvents();
        const QString copied = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
        const QString expectedTsv = QStringLiteral("v1_0\t") + longValL + QStringLiteral("\nv2_0\tv2_1");
        failures += !require(copied == expectedTsv,
                             "Ctrl+C on multi-cell grid selection must copy full TSV matrix");
        wideDlg.hide();

        // v6.5.0-5 audit regression: .bfcsession tableKeyColumn / Additional / Ignored remain
        // canonical 0-based for full backwards compatibility with pre-v6.5.0 sessions.
        TableComparePage compatDlg{QString(), QString()};
        QJsonObject legacyState = compatDlg.sessionState();
        legacyState.insert(QStringLiteral("tableKeyColumn"), 0);              // legacy col 1
        legacyState.insert(QStringLiteral("tableAdditionalKeyColumns"), QStringLiteral("1, 2"));
        legacyState.insert(QStringLiteral("tableIgnoredColumns"), QStringLiteral("3"));
        QString compatErr;
        failures += !require(compatDlg.restoreState(legacyState, &compatErr),
                             "restoreState should accept legacy 0-based table column session fields");
        auto* cKey = compatDlg.findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
        auto* cAdd = compatDlg.findChild<QLineEdit*>(QStringLiteral("tableAdditionalKeyColumns"));
        auto* cIgn = compatDlg.findChild<QLineEdit*>(QStringLiteral("tableIgnoredColumns"));
        const QJsonObject reSaved = compatDlg.sessionState();
        failures += !require(
            cKey && cKey->value() == 1
                && cAdd && cAdd->text() == QStringLiteral("2, 3")
                && cIgn && cIgn->text() == QStringLiteral("4")
                && reSaved.value(QStringLiteral("tableKeyColumn")).toInt(-99) == 0
                && reSaved.value(QStringLiteral("tableAdditionalKeyColumns")).toString() == QStringLiteral("1, 2")
                && reSaved.value(QStringLiteral("tableIgnoredColumns")).toString() == QStringLiteral("3"),
            "1-based table UI must round-trip canonical 0-based .bfcsession keys without shifting legacy sessions");

        // v6.7.0-2: Overview bar, source info, 100k max-diff default, P0-2 horizontal scroll preservation,
        // and header quick-rule actions.
        auto* maxDiffSpin = compatDlg.findChild<QSpinBox*>(QStringLiteral("tableMaxDifferences"));
        auto* overview = compatDlg.findChild<QWidget*>(QStringLiteral("tableDifferenceOverview"));
        auto* sourceInfo = compatDlg.findChild<QLabel*>(QStringLiteral("tableSourceInfo"));
        failures += !require(
            maxDiffSpin == nullptr && overview && sourceInfo,
            "v8.0.1 table dialog should hide maxDifferences knob and expose overview bar & source info");

        // Verify horizontal scroll stays at 0 (row number + primary key visible) when first diff is in column 80
        TableComparePage scrollDlg(wideL, wideR);
        scrollDlg.resize(900, 540);
        scrollDlg.show();
        scrollDlg.runCompare();
        waitIdle(scrollDlg);
        auto* sLeft = scrollDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        auto* sSource = scrollDlg.findChild<QLabel*>(QStringLiteral("tableSourceInfo"));
        auto* nextDiffColBtn = scrollDlg.findChild<QToolButton*>(QStringLiteral("tableGridNextDiffCol"));
        auto* prevDiffColBtn = scrollDlg.findChild<QToolButton*>(QStringLiteral("tableGridPrevDiffCol"));
        failures += !require(
            sLeft && sLeft->horizontalScrollBar()->value() == 0
                && sSource && !sSource->text().isEmpty(),
            "jumping to first difference must preserve horizontal scroll so row-number and key columns stay visible");
        failures += !require(
            nextDiffColBtn && nextDiffColBtn->isVisible() && prevDiffColBtn && !prevDiffColBtn->isVisible(),
            "wide table with off-screen changed column should show right-side diff-column jump indicator");
        nextDiffColBtn->click();
        QApplication::processEvents();
        failures += !require(
            sLeft->horizontalScrollBar()->value() > 0,
            "clicking off-screen diff-column jump button must scroll horizontally to the differing column");
        failures += !require(
            scrollDlg.setPrimaryKeyColumn(2, false)
                && scrollDlg.setAdditionalKeyColumn(3, true, false)
                && scrollDlg.setDataColumnIgnored(4, true, false)
                && scrollDlg.setColumnRuleType(5, 2, false),
            "header context menu helpers should update primary/additional/ignored/type rules cleanly");
        scrollDlg.hide();

        // v6.9.0-3: Fixed-width UI controls + session round-trip + clipboard TSV direct compare
        TableComparePage clipDlg{QString{}, QString{}};
        auto* delimCombo = clipDlg.findChild<QComboBox*>(QStringLiteral("tableDelimiter"));
        auto* fwEdit = clipDlg.findChild<QLineEdit*>(QStringLiteral("tableFixedWidthsEdit"));
        failures += !require(delimCombo && fwEdit && delimCombo->findData(0) >= 0,
                             "TableComparePage should expose Fixed-Width delimiter option and widths editor");
        delimCombo->setCurrentIndex(delimCombo->findData(0));
        fwEdit->setText(QStringLiteral("8, 12, 10"));
        const QJsonObject fwSession = clipDlg.sessionState();
        failures += !require(fwSession.value(QStringLiteral("tableFixedWidths")).toString() == QStringLiteral("8, 12, 10"),
                             "sessionState should persist tableFixedWidths");
        TableComparePage fwRestoreDlg{QString{}, QString{}};
        QString fwRestoreErr;
        failures += !require(fwRestoreDlg.restoreState(fwSession, &fwRestoreErr),
                             "restoreState should restore tableFixedWidths");
        auto* fwEdit2 = fwRestoreDlg.findChild<QLineEdit*>(QStringLiteral("tableFixedWidthsEdit"));
        failures += !require(fwEdit2 && fwEdit2->text() == QStringLiteral("8, 12, 10"),
                             "restored TableComparePage should preserve fixed-width spec");

        // Clipboard TSV paste direct compare
        failures += !require(
            clipDlg.pasteTableText(false, QStringLiteral("Name\tScore\nAlice\t90\nBob\t80\n"), false)
                && clipDlg.pasteTableText(true, QStringLiteral("Name\tScore\nAlice\t90\nBob\t95\n"), true),
            "pasteTableText should load left & right TSV clipboard tables and trigger compare");
        waitIdle(clipDlg);
        auto* clipGrid = clipDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        failures += !require(clipGrid && clipGrid->model() && clipGrid->model()->rowCount() >= 2,
                             "clipboard table compare should populate dual-pane spreadsheet grid");

        // v7.1.0-3: Dynamic bottom edit hint (CSV vs JSONL vs Fixed-Width) + colored dot sheet tab icons
        auto* clipHint = clipDlg.findChild<QLabel*>(QStringLiteral("tableGridEditHint"));
        failures += !require(clipHint && clipHint->text().contains(QStringLiteral("CSV / TSV")),
                             "editable CSV/TSV grid should show CSV/TSV edit hint");

        const QString jsonlL = directory.filePath(QStringLiteral("hint_l.jsonl"));
        const QString jsonlR = directory.filePath(QStringLiteral("hint_r.jsonl"));
        writeFile(jsonlL, QByteArray("{\"id\":1,\"name\":\"a\"}\n"));
        writeFile(jsonlR, QByteArray("{\"id\":1,\"name\":\"b\"}\n"));
        TableComparePage jsonlDlg(jsonlL, jsonlR);
        jsonlDlg.runCompare();
        waitIdle(jsonlDlg);
        auto* jsonlHint = jsonlDlg.findChild<QLabel*>(QStringLiteral("tableGridEditHint"));
        failures += !require(jsonlHint && jsonlHint->text().contains(QStringLiteral("JSONL"))
                                 && jsonlHint->text().contains(QString::fromUtf8("只读")),
                             "JSONL grid should dynamically show read-only JSONL hint");

        const QString fwL = directory.filePath(QStringLiteral("hint_fw_l.txt"));
        const QString fwR = directory.filePath(QStringLiteral("hint_fw_r.txt"));
        writeFile(fwL, QByteArray("AAA     10\nBBB     20\n"));
        writeFile(fwR, QByteArray("AAA     10\nBBB     25\n"));
        TableComparePage fwHintDlg(fwL, fwR);
        auto* fwDelim = fwHintDlg.findChild<QComboBox*>(QStringLiteral("tableDelimiter"));
        auto* fwWidths = fwHintDlg.findChild<QLineEdit*>(QStringLiteral("tableFixedWidthsEdit"));
        if (fwDelim && fwWidths) {
            fwDelim->setCurrentIndex(fwDelim->findData(0));
            fwWidths->setText(QStringLiteral("8, 2"));
        }
        fwHintDlg.runCompare();
        waitIdle(fwHintDlg);
        auto* fwHint = fwHintDlg.findChild<QLabel*>(QStringLiteral("tableGridEditHint"));
        failures += !require(fwHint && fwHint->text().contains(QString::fromUtf8("固定宽度"))
                                 && fwHint->text().contains(QString::fromUtf8("只读")),
                             "fixed-width grid should dynamically show read-only fixed-width hint");

        const QString dotXlsxL = directory.filePath(QStringLiteral("dots_l.xlsx"));
        const QString dotXlsxR = directory.filePath(QStringLiteral("dots_r.xlsx"));
        {
            QXlsx::Document dl;
            dl.renameSheet(dl.sheetNames().value(0), QStringLiteral("SameSheet"));
            dl.write(1, 1, QStringLiteral("K"));
            dl.write(2, 1, QStringLiteral("1"));
            dl.addSheet(QStringLiteral("DiffSheet"));
            dl.selectSheet(QStringLiteral("DiffSheet"));
            dl.write(1, 1, QStringLiteral("K"));
            dl.write(2, 1, QStringLiteral("old"));
            dl.saveAs(dotXlsxL);

            QXlsx::Document dr;
            dr.renameSheet(dr.sheetNames().value(0), QStringLiteral("SameSheet"));
            dr.write(1, 1, QStringLiteral("K"));
            dr.write(2, 1, QStringLiteral("1"));
            dr.addSheet(QStringLiteral("DiffSheet"));
            dr.selectSheet(QStringLiteral("DiffSheet"));
            dr.write(1, 1, QStringLiteral("K"));
            dr.write(2, 1, QStringLiteral("new"));
            dr.saveAs(dotXlsxR);
        }
        TableComparePage dotDlg(dotXlsxL, dotXlsxR);
        dotDlg.resize(1100, 680);
        dotDlg.show();
        dotDlg.runCompare();
        waitIdle(dotDlg);
        auto* dotTabs = dotDlg.findChild<QTabBar*>(QStringLiteral("tableSheetTabs"));
        failures += !require(dotTabs && dotTabs->count() == 2,
                             "multi-sheet xlsx compare should populate 2 sheet tabs");
        if (dotTabs && dotTabs->count() == 2) {
            bool sawDiffIcon = false;
            bool sawEqualIcon = false;
            bool noBulletPrefix = true;
            for (int ti = 0; ti < dotTabs->count(); ++ti) {
                const QString t = dotTabs->tabText(ti);
                if (t.startsWith(QString::fromUtf8("● ")) || t.startsWith(QStringLiteral("! "))) {
                    noBulletPrefix = false;
                }
                const QString state = dotTabs->tabData(ti).toString();
                if (state == QLatin1String("diff") && !dotTabs->tabIcon(ti).isNull()) sawDiffIcon = true;
                if (state == QLatin1String("equal") && !dotTabs->tabIcon(ti).isNull()) sawEqualIcon = true;
            }
            failures += !require(noBulletPrefix && sawDiffIcon && sawEqualIcon,
                                 "sheet tabs must render colored icon dots without text bullet prefixes");
        }
        dotDlg.hide();

        // v7.8.0-1: Important vs Unimportant columns + "忽略次要" toggle + MinorDiff semantic color + session round-trip
        const QString minorL = directory.filePath(QStringLiteral("ui_minor_l.csv"));
        const QString minorR = directory.filePath(QStringLiteral("ui_minor_r.csv"));
        failures += !require(
            writeFile(minorL, QByteArray(
                "id,name,note\n"
                "1,Alice,old_note\n"
                "2,Bob,same_note\n"
                "3,Carol,old_c\n"))
                && writeFile(minorR, QByteArray(
                    "id,name,note\n"
                    "1,Alice,new_note\n"
                    "2,Bob,same_note\n"
                    "3,Carol_Mod,new_c\n")),
            "UI minor-diff fixtures should be written");
        TableComparePage minorDlg(minorL, minorR);
        minorDlg.resize(1100, 640);
        minorDlg.show();
        auto* unimpEdit = minorDlg.findChild<QLineEdit*>(QStringLiteral("tableUnimportantColumns"));
        auto* ignoreMinorBtn = minorDlg.findChild<QToolButton*>(QStringLiteral("tableIgnoreMinorButton"));
        auto* minorDiffBtn = minorDlg.findChild<QToolButton*>(QStringLiteral("tableDifferencesButton"));
        auto* minorAllBtn = minorDlg.findChild<QToolButton*>(QStringLiteral("tableAllButton"));
        auto* minorSameBtn = minorDlg.findChild<QToolButton*>(QStringLiteral("tableSameButton"));
        auto* minorGridL = minorDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        auto* minorStatus = minorDlg.findChild<QLabel*>(QStringLiteral("tableStatus"));
        auto* alignUnsortedChk = minorDlg.findChild<QCheckBox*>(QStringLiteral("tableAlignUnsortedRows"));
        failures += !require(unimpEdit && ignoreMinorBtn && minorDiffBtn && minorAllBtn && minorSameBtn
                                 && minorGridL && minorStatus && alignUnsortedChk,
                             "v7.8.0 unimportant-column, ignore-minor, and align-unsorted controls should exist");
        failures += !require(minorDlg.setPrimaryKeyColumn(0, false)
                                 && !minorDlg.setDataColumnUnimportant(0, true, false)
                                 && minorDlg.setDataColumnUnimportant(2, true, true),
                             "setDataColumnUnimportant should reject key col and mark col 3 as unimportant");
        waitIdle(minorDlg);
        const bool mDark = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
        const QColor expectedMinorBg = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, mDark);
        const QColor expectedMajorBg = apptheme::diffColor(apptheme::DiffColorRole::Different, mDark);
        failures += !require(
            minorGridL->model()->rowCount() == 3
                && !minorGridL->isColumnHidden(3)
                && minorGridL->model()->headerData(3, Qt::Horizontal).toString().contains(QStringLiteral("[次要]"))
                && minorGridL->model()->index(0, 3).data(Qt::BackgroundRole).value<QColor>() == expectedMinorBg
                && minorGridL->model()->index(2, 2).data(Qt::BackgroundRole).value<QColor>() == expectedMajorBg
                && minorStatus->text().contains(QStringLiteral("次要差异")),
            "unimportant column should stay visible with [次要] header and paint minor diffs using MinorDiff semantic color");

        minorDiffBtn->click();
        QApplication::processEvents();
        failures += !require(minorGridL->model()->rowCount() == 2,
                             "with Ignore Minor OFF, Diff filter should show both minor and major differing rows");
        ignoreMinorBtn->click();
        QApplication::processEvents();
        failures += !require(minorDlg.isIgnoringMinorDifferences() && minorGridL->model()->rowCount() == 1,
                             "with Ignore Minor ON, Diff filter should hide minor-only rows and keep major differing rows");
        minorAllBtn->click();
        QApplication::processEvents();
        failures += !require(
            minorGridL->model()->rowCount() == 3
                && !minorGridL->isColumnHidden(3)
                && minorGridL->model()->index(0, 3).data(Qt::DisplayRole).toString() == QStringLiteral("old_note")
                && !minorGridL->model()->index(0, 3).data(Qt::BackgroundRole).isValid(),
            "with Ignore Minor ON in All mode, unimportant column content remains visible with neutral background");
        minorSameBtn->click();
        QApplication::processEvents();
        failures += !require(minorGridL->model()->rowCount() == 2,
                             "with Ignore Minor ON, Same filter should include both equal and minor-only rows");

        // Session round-trip for unimportant columns, ignoreMinorDifferences, and alignUnsortedRows
        const QJsonObject minorSess = minorDlg.sessionState();
        failures += !require(
            minorSess.value(QStringLiteral("tableUnimportantColumns")).toString() == QStringLiteral("2")
                && minorSess.value(QStringLiteral("tableIgnoreMinorDifferences")).toBool(false),
            "sessionState should persist canonical 0-based tableUnimportantColumns and tableIgnoreMinorDifferences");
        TableComparePage minorRestored{QString{}, QString{}};
        QString mRestErr;
        failures += !require(minorRestored.restoreState(minorSess, &mRestErr),
                             "restoreState should restore minor-diff session state");
        auto* unimpEdit2 = minorRestored.findChild<QLineEdit*>(QStringLiteral("tableUnimportantColumns"));
        failures += !require(unimpEdit2 && unimpEdit2->text() == QStringLiteral("3")
                                 && minorRestored.isIgnoringMinorDifferences(),
                             "restored TableComparePage should preserve 1-based unimportant edit and ignoreMinor toggle");
        minorDlg.hide();

        // v7.8.0-2: Unsorted similar-row alignment UI toggle (keyless)
        const QString unsUiL = directory.filePath(QStringLiteral("ui_uns_l.csv"));
        const QString unsUiR = directory.filePath(QStringLiteral("ui_uns_r.csv"));
        writeFile(unsUiL, QByteArray("name,dept,city,val\nAlice,Eng,BJ,10\nBob,Ops,SH,20\nCarol,HR,SZ,30\n"));
        writeFile(unsUiR, QByteArray("name,dept,city,val\nInserted,Sec,HZ,99\nAlice,Eng,BJ,10\nBob,Ops,SH,25\nCarol,HR,SZ,30\n"));
        TableComparePage unsDlg(unsUiL, unsUiR);
        auto* unsChk = unsDlg.findChild<QCheckBox*>(QStringLiteral("tableAlignUnsortedRows"));
        auto* unsDiffBtn = unsDlg.findChild<QToolButton*>(QStringLiteral("tableDifferencesButton"));
        auto* unsGridL = unsDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        failures += !require(unsChk && unsChk->isEnabled() && unsDiffBtn && unsGridL,
                             "alignUnsortedRows checkbox should be enabled when no key column is set");
        unsChk->setChecked(true);
        unsDlg.runCompare();
        waitIdle(unsDlg);
        unsDiffBtn->click();
        QApplication::processEvents();
        failures += !require(unsGridL->model()->rowCount() == 2,
                             "keyless alignUnsortedRows in UI should isolate 1 RightOnly + 1 Modified row instead of cascading 4 diffs");

        // v7.8.0-3: Real multi-sheet .xls (BIFF8) in TableComparePage + read-only writeback guard
        const QString xlsUiL = directory.filePath(QStringLiteral("ui_book_l.xls"));
        const QString xlsUiR = directory.filePath(QStringLiteral("ui_book_r.xls"));
        failures += !require(writeMinimalMultiSheetXls(xlsUiL, QStringLiteral("旧产品"))
                                 && writeMinimalMultiSheetXls(xlsUiR, QStringLiteral("新产品")),
                             "multi-sheet BIFF8 .xls UI fixtures should be written");
        atomicwriter::FileSnapshot xlsSnapBefore, xlsSnapAfter;
        QString xlsSnapErr;
        failures += !require(atomicwriter::captureSnapshot(xlsUiR, &xlsSnapBefore, &xlsSnapErr),
                             "capture .xls snapshot before UI test");
        TableComparePage xlsDlg(xlsUiL, xlsUiR);
        xlsDlg.resize(1100, 660);
        xlsDlg.show();
        xlsDlg.runCompare();
        waitIdle(xlsDlg);
        auto* xlsTabs = xlsDlg.findChild<QTabBar*>(QStringLiteral("tableSheetTabs"));
        auto* xlsGridL = xlsDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        auto* xlsGridR = xlsDlg.findChild<QTableView*>(QStringLiteral("tableGridRight"));
        auto* xlsHint = xlsDlg.findChild<QLabel*>(QStringLiteral("tableGridEditHint"));
        auto* xlsErrBanner = xlsDlg.findChild<QWidget*>(QStringLiteral("tableWriteErrorBanner"));
        auto* xlsErrText = xlsDlg.findChild<QLabel*>(QStringLiteral("tableWriteErrorText"));
        failures += !require(
            xlsTabs && xlsTabs->count() == 2
                && xlsGridL && xlsGridR && xlsGridL->model()->rowCount() == 1
                && xlsGridL->model()->index(0, 2).data(Qt::DisplayRole).toString() == QStringLiteral("旧产品")
                && xlsGridR->model()->index(0, 2).data(Qt::DisplayRole).toString() == QStringLiteral("新产品")
                && xlsHint && xlsHint->text().contains(QStringLiteral(".xls"), Qt::CaseInsensitive)
                && xlsHint->text().contains(QStringLiteral("只读")),
            "TableComparePage should display multi-sheet .xls tabs, Chinese cells, and read-only XLS hint");
        xlsDlg.editGridCell(true, 0, 1, QStringLiteral("不应写回"));
        waitIdle(xlsDlg);
        failures += !require(
            xlsErrBanner && xlsErrBanner->isVisible()
                && xlsErrText && xlsErrText->text().contains(QStringLiteral("只读"))
                && atomicwriter::captureSnapshot(xlsUiR, &xlsSnapAfter, &xlsSnapErr)
                && xlsSnapAfter.sha256 == xlsSnapBefore.sha256,
            "editing read-only .xls in UI must be rejected cleanly with error banner and untouched disk file");
        xlsDlg.hide();

        // v7.11.0 Batch 2: auto delimiter sniffing, smart header alignment, and smart primary-key alignment
        const QString semiL = directory.filePath(QStringLiteral("auto_semi_l.csv"));
        const QString semiR = directory.filePath(QStringLiteral("auto_semi_r.csv"));
        failures += !require(
            writeFile(semiL, QByteArray("id;name;score\n1;Alice;90\n2;Bob;85\n3;Carol;92\n4;Dave;88\n"))
                && writeFile(semiR, QByteArray("id;score;name\n1;90;Alice\n2;85;Bob\n2b;77;Inserted\n3;92;Carol\n4;88;Dave\n")),
            "v7.11.0 smart table fixtures should be written");
        TableComparePage smartDlg(semiL, semiR);
        smartDlg.runCompare();
        waitIdle(smartDlg);
        auto* smartDelim = smartDlg.findChild<QComboBox*>(QStringLiteral("tableDelimiter"));
        auto* smartAlign = smartDlg.findChild<QCheckBox*>(QStringLiteral("tableAlignColumns"));
        auto* smartKey = smartDlg.findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
        auto* smartGridL = smartDlg.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
        failures += !require(smartDelim && smartDelim->currentData().toInt() == static_cast<int>(';')
                                 && smartAlign && smartAlign->isChecked()
                                 && smartKey && smartKey->value() == 1
                                 && smartGridL && smartGridL->model()->rowCount() == 5,
                             "TableComparePage should auto-sniff semicolon delimiter, align reordered headers, and align inserted row via unique first-column key");

        // v7.11.0 P1-7 regression: switching to another CSV in the same tab must NOT leak auto-inferred alignColumns/keyColumn
        const QString plainL = directory.filePath(QStringLiteral("plain_switch_l.csv"));
        const QString plainR = directory.filePath(QStringLiteral("plain_switch_r.csv"));
        failures += !require(
            writeFile(plainL, QByteArray("dup,val\n1,a\n1,b\n2,c\n"))
                && writeFile(plainR, QByteArray("dup,val\n1,a\n1,x\n2,c\n")),
            "v7.11.0 plain switch fixtures should be written");
        smartDlg.openWorkflowPair(plainL, plainR, true);
        waitIdle(smartDlg);
        failures += !require(smartDelim && smartDelim->currentData().toInt() == static_cast<int>(',')
                                 && smartAlign && !smartAlign->isChecked()
                                 && smartKey && smartKey->value() == 0,
                             "Switching files in TableComparePage must reset prior auto-inferred alignColumns and keyColumn");

        // v9.0.0 Batch 2: Visual TableColumnRulesPanel (checkboxes, type/tolerance, mapping) + orphan row insert/delete
        const QString visL = directory.filePath(QStringLiteral("v9_vis_l.csv"));
        const QString visR = directory.filePath(QStringLiteral("v9_vis_r.csv"));
        failures += !require(
            writeFile(visL, QByteArray("id,price,note,debug\n1,10.00,a,x1\n2,20.00,b,x2\n3,30.00,c,x3\n"))
                && writeFile(visR, QByteArray("id,amount,note,debug\n1,10.02,a,y1\n3,30.00,c_minor,y3\n4,40.00,d,y4\n")),
            "v9.0.0 visual rules & orphan merge fixtures should be written");
        TableComparePage v9Page(visL, visR);
        v9Page.runCompare();
        waitIdle(v9Page);

        auto* colTable = v9Page.findChild<QTableView*>(QStringLiteral("tableColumnRulesTable"));
        auto* mapTable = v9Page.findChild<QTableView*>(QStringLiteral("tableColumnMappingTable"));
        auto* addMapBtn = v9Page.findChild<QPushButton*>(QStringLiteral("tableAddColumnMappingButton"));
        auto* v9Align = v9Page.findChild<QCheckBox*>(QStringLiteral("tableAlignColumns"));
        auto* v9Key = v9Page.findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
        auto* v9Ign = v9Page.findChild<QLineEdit*>(QStringLiteral("tableIgnoredColumns"));
        auto* v9Unimp = v9Page.findChild<QLineEdit*>(QStringLiteral("tableUnimportantColumns"));
        auto* v9Rules = v9Page.findChild<QLineEdit*>(QStringLiteral("tableColumnRules"));
        auto* v9Map = v9Page.findChild<QLineEdit*>(QStringLiteral("tableColumnMapping"));
        auto* colModel = colTable ? qobject_cast<QStandardItemModel*>(colTable->model()) : nullptr;
        auto* mapModel = mapTable ? qobject_cast<QStandardItemModel*>(mapTable->model()) : nullptr;
        failures += !require(colModel && colModel->rowCount() >= 4 && mapModel && addMapBtn,
                             "TableColumnRulesPanel should populate detected columns and header mapping table");
        if (colModel && mapModel && v9Align && v9Key && v9Ign && v9Unimp && v9Rules && v9Map) {
            v9Align->setChecked(true);
            // Col 1 (id) -> Key; Col 2 (price) -> Number tol 0.05; Col 3 (note) -> Unimportant; Col 4 (debug) -> Ignored
            colModel->item(0, 1)->setCheckState(Qt::Checked);
            colModel->item(1, 4)->setData(TableSheetCoordinator::NumberKind, Qt::UserRole);
            colModel->item(1, 4)->setText(QStringLiteral("数字"));
            colModel->item(1, 5)->setText(QStringLiteral("0.05"));
            colModel->item(2, 2)->setCheckState(Qt::Checked);
            colModel->item(3, 3)->setCheckState(Qt::Checked);
            // Mutual exclusion check: toggling Col 3 to Ignored then back to Unimportant
            colModel->item(2, 3)->setCheckState(Qt::Checked);
            failures += !require(colModel->item(2, 2)->checkState() == Qt::Unchecked,
                                 "TableColumnRulesPanel should enforce mutual exclusion between Ignored and Unimportant");
            colModel->item(2, 2)->setCheckState(Qt::Checked);
            // Visual header mapping price -> amount
            addMapBtn->click();
            mapModel->item(0, 0)->setText(QStringLiteral("price"));
            mapModel->item(0, 1)->setText(QStringLiteral("amount"));
            failures += !require(v9Key->value() == 1
                                     && v9Unimp->text() == QStringLiteral("3")
                                     && v9Ign->text() == QStringLiteral("4")
                                     && v9Rules->text().contains(QStringLiteral("2:number:0.05"))
                                     && v9Map->text() == QStringLiteral("price=amount"),
                                 "TableColumnRulesPanel edits must sync bidirectionally into backing controls");

            v9Page.runCompare();
            waitIdle(v9Page);
            auto* v9GridL = v9Page.findChild<QTableView*>(QStringLiteral("tableGridLeft"));
            auto* v9GridR = v9Page.findChild<QTableView*>(QStringLiteral("tableGridRight"));
            auto* copyRowLtoR = v9Page.findChild<QToolButton*>(QStringLiteral("tableGridCopyRowLtoR"));
            failures += !require(v9GridL && v9GridR && copyRowLtoR && v9GridL->model()->rowCount() == 4,
                                 "Visual column rules should align price=amount and produce 4 rows");
            // Row index 1 is LeftOnly (id=2); row index 3 is RightOnly (id=4)
            int leftOnlyRow = -1, rightOnlyRow = -1;
            for (int r = 0; r < v9GridL->model()->rowCount(); ++r) {
                const QString lv = v9GridL->model()->index(r, 1).data(Qt::DisplayRole).toString();
                const QString rv = v9GridR->model()->index(r, 1).data(Qt::DisplayRole).toString();
                if (lv == QStringLiteral("2") && rv.isEmpty()) leftOnlyRow = r;
                if (lv.isEmpty() && rv == QStringLiteral("4")) rightOnlyRow = r;
            }
            failures += !require(leftOnlyRow >= 0 && rightOnlyRow >= 0,
                                 "Should locate LeftOnly (id=2) and RightOnly (id=4) orphan rows");
            if (leftOnlyRow >= 0) {
                v9GridL->setCurrentIndex(v9GridL->model()->index(leftOnlyRow, 1));
                QApplication::processEvents();
                failures += !require(copyRowLtoR->isEnabled() && copyRowLtoR->text().contains(QStringLiteral("插入")),
                                     "Orphan LeftOnly row must enable Copy/Insert Row L->R action button");
                v9Page.copyGridRow(leftOnlyRow, true);
                QApplication::processEvents();
                failures += !require(v9Page.hasUnsavedChanges() && v9Page.savePendingEdits(),
                                     "copyGridRow on LeftOnly row must stage insert and save atomically");
                waitIdle(v9Page);
                QFile rf(visR);
                failures += !require(rf.open(QIODevice::ReadOnly)
                                         && QString::fromUtf8(rf.readAll()).contains(QStringLiteral("2,20.00,b,x2")),
                                     "copyGridRow on LeftOnly row must insert missing row into right CSV");
            }
            // Re-locate RightOnly (id=4) and test delete confirmation, Ctrl+Z undo of row deletion, redo, and Ctrl+S save
            rightOnlyRow = -1;
            for (int r = 0; r < v9GridR->model()->rowCount(); ++r) {
                const QString lv = v9GridL->model()->index(r, 1).data(Qt::DisplayRole).toString();
                const QString rv = v9GridR->model()->index(r, 1).data(Qt::DisplayRole).toString();
                if (lv.isEmpty() && rv == QStringLiteral("4")) rightOnlyRow = r;
            }
            failures += !require(rightOnlyRow >= 0, "Should still locate RightOnly (id=4) after inserting id=2");
            if (rightOnlyRow >= 0) {
                // First verify Cancel is the default action and preserves the row untouched
                QTimer::singleShot(30, [&]() {
                    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        if (QAbstractButton* defBtn = box->defaultButton()) {
                            defBtn->click();
                        } else {
                            box->reject();
                        }
                    }
                });
                v9Page.deleteGridRow(rightOnlyRow, true);
                QApplication::processEvents();
                failures += !require(!v9Page.hasUnsavedChanges(),
                                     "deleteGridRow default Cancel button must preserve the row untouched");
                // Confirm deletion -> staged in memory, reversible with Ctrl+Z, persisted on Ctrl+S
                QTimer::singleShot(30, [&]() {
                    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        for (QAbstractButton* b : box->buttons()) {
                            if (box->buttonRole(b) == QMessageBox::DestructiveRole) {
                                b->click();
                                break;
                            }
                        }
                    }
                });
                v9Page.deleteGridRow(rightOnlyRow, true);
                QApplication::processEvents();
                failures += !require(v9Page.hasUnsavedChanges() && v9Page.undoLastCellEdit()
                                         && !v9Page.hasUnsavedChanges() && v9Page.redoLastCellEdit()
                                         && v9Page.hasUnsavedChanges(),
                                     "Row deletion must support full in-memory Ctrl+Z undo and Ctrl+Y redo");
                failures += !require(v9Page.savePendingEdits(), "savePendingEdits must persist staged row deletion");
                waitIdle(v9Page);
                QFile rf(visR);
                failures += !require(rf.open(QIODevice::ReadOnly)
                                         && !QString::fromUtf8(rf.readAll()).contains(QStringLiteral("4,40.00")),
                                     "deleteGridRow on RightOnly row must delete extra row from right CSV after confirmation and save");
            }
        }

        // XLSX orphan row insert & delete round-trip
        const QString xOrphan = directory.filePath(QStringLiteral("v9_orphan.xlsx"));
        {
            QXlsx::Document xdoc;
            xdoc.write(1, 1, QStringLiteral("id"));
            xdoc.write(1, 2, QStringLiteral("val"));
            xdoc.write(2, 1, QStringLiteral("1"));
            xdoc.write(2, 2, QStringLiteral("A"));
            xdoc.write(3, 1, QStringLiteral("3"));
            xdoc.write(3, 2, QStringLiteral("C"));
            failures += !require(xdoc.saveAs(xOrphan), "save v9_orphan.xlsx fixture");
        }
        QString xErr;
        failures += !require(
            xlsxcompare::insertRowToXlsx(xOrphan, QString(), 3,
                                         {{1, QStringLiteral("2")}, {2, QStringLiteral("B")}},
                                         nullptr, nullptr, &xErr),
            "insertRowToXlsx should insert middle row into XLSX sheet");
        QString xCell2, xCell3;
        failures += !require(
            xlsxcompare::readCellFromXlsx(xOrphan, QString(), 3, 2, &xCell2, &xErr) && xCell2 == QStringLiteral("B")
                && xlsxcompare::readCellFromXlsx(xOrphan, QString(), 4, 2, &xCell3, &xErr) && xCell3 == QStringLiteral("C"),
            "insertRowToXlsx should shift existing rows down cleanly");
        failures += !require(
            xlsxcompare::deleteRowFromXlsx(xOrphan, QString(), 3, nullptr, nullptr, &xErr),
            "deleteRowFromXlsx should remove target row from XLSX sheet");
        failures += !require(
            xlsxcompare::readCellFromXlsx(xOrphan, QString(), 3, 2, &xCell3, &xErr) && xCell3 == QStringLiteral("C"),
            "deleteRowFromXlsx should shift trailing rows back up cleanly");
        // v9.1.0 Batch 2: True in-cell editing (Enter/Esc) + Ctrl+Z undo/redo + Key column freeze
        {
            const QString editL = directory.filePath(QStringLiteral("v91_incell_l.csv"));
            const QString editR = directory.filePath(QStringLiteral("v91_incell_r.csv"));
            failures += !require(writeFile(editL, QByteArray("id,name,c3,c4,c5,c6\n1,Alpha,x,y,z,w\n2,Beta,a,b,c,d\n"))
                                     && writeFile(editR, QByteArray("id,name,c3,c4,c5,c6\n1,Alpha,x,y,z,w\n2,BetaOld,a,b,c,d\n")),
                                 "write v9.1.0 in-cell edit & freeze fixtures");
            v9Page.resize(900, 560);
            v9Page.show();
            v9Page.openWorkflowPair(editL, editR, true);
            waitIdle(v9Page);

            // Key column freeze toggle
            auto* freezeBtn = v9Page.findChild<QToolButton*>(QStringLiteral("tableGridFreezeKeyColsBtn"));
            auto* frozenL = v9Page.findChild<QTableView*>(QStringLiteral("tableGridFrozenLeft"));
            auto* frozenR = v9Page.findChild<QTableView*>(QStringLiteral("tableGridFrozenRight"));
            failures += !require(freezeBtn && frozenL && frozenR && !frozenL->isVisible(),
                                 "Freeze key columns button and overlays must exist and start hidden");
            if (freezeBtn && frozenL && frozenR) {
                v9Page.setPrimaryKeyColumn(0, true);
                waitIdle(v9Page);
                v9Page.setFreezeKeyColumns(true);
                QApplication::processEvents();
                failures += !require(v9Page.isFreezeKeyColumnsEnabled() && frozenL->isVisible() && frozenR->isVisible()
                                         && frozenL->width() > 60
                                         && !frozenL->isColumnHidden(0) && !frozenL->isColumnHidden(1)
                                         && frozenL->isColumnHidden(2),
                                     "Freezing key columns must show row# and key column in frozen overlays and hide non-key columns");
                v9Page.setFreezeKeyColumns(false);
                QApplication::processEvents();
                failures += !require(!v9Page.isFreezeKeyColumnsEnabled() && !frozenL->isVisible(),
                                     "Disabling key column freeze must hide frozen overlays cleanly");
            }

            // v9.3.0 Batch 2: In-memory dirty buffer + Ctrl+Z/Y + Ctrl+S batch atomic save + inline diff role + header sorting
            auto* v9GridView = v9Page.findChild<TableGridView*>(QStringLiteral("tableGridView"));
            auto* v9GridRight = v9Page.findChild<QTableView*>(QStringLiteral("tableGridRight"));
            failures += !require(v9GridView && v9GridRight
                                     && v9GridRight->model()->index(1, 2).data(TableGridModel::IsDiffCellRole).toBool()
                                     && v9GridRight->model()->index(1, 2).data(TableGridModel::CounterpartTextRole).toString() == QStringLiteral("Beta"),
                                 "Differing cells must expose inline diff role and counterpart text for character-level highlight");

            // Header click sorting (ascending -> descending -> natural order)
            v9GridView->sortBySection(1, Qt::DescendingOrder, false);
            QApplication::processEvents();
            failures += !require(v9GridRight->model()->index(0, 1).data().toString() == QStringLiteral("2")
                                     && v9GridRight->model()->index(1, 1).data().toString() == QStringLiteral("1"),
                                 "TableGridView header sort descending must reorder virtualized row refs");
            v9GridView->clearSort();
            QApplication::processEvents();
            failures += !require(v9GridRight->model()->index(0, 1).data().toString() == QStringLiteral("1"),
                                 "clearSort must restore natural row order");

            // In-memory edit + Ctrl+Z undo & Ctrl+Y redo + Ctrl+S atomic save
            v9Page.editGridCell(true, 1, 1, QStringLiteral("BetaNew"));
            QApplication::processEvents();
            failures += !require(v9Page.hasUnsavedChanges() && v9Page.undoDepth() >= 1
                                     && v9GridRight->model()->index(1, 2).data().toString() == QStringLiteral("BetaNew"),
                                 "editGridCell must stage BetaNew in memory dirty buffer and push undo entry");
            failures += !require(v9Page.undoLastCellEdit() && !v9Page.hasUnsavedChanges()
                                     && v9GridRight->model()->index(1, 2).data().toString() == QStringLiteral("BetaOld"),
                                 "Ctrl+Z undo must immediately restore BetaOld in memory and clear dirty state");
            failures += !require(v9Page.redoLastCellEdit() && v9Page.hasUnsavedChanges()
                                     && v9GridRight->model()->index(1, 2).data().toString() == QStringLiteral("BetaNew"),
                                 "Ctrl+Y redo must re-apply BetaNew in memory");
            failures += !require(v9Page.savePendingEdits(), "Ctrl+S batch save must start");
            waitIdle(v9Page);
            {
                QFile rf(editR);
                failures += !require(!v9Page.hasUnsavedChanges() && rf.open(QIODevice::ReadOnly)
                                         && QString::fromUtf8(rf.readAll()).contains(QStringLiteral("BetaNew")),
                                     "Ctrl+S batch save must atomically persist BetaNew to disk");
            }
            // Switching files must clear undo/redo stack so Ctrl+Z never corrupts another file
            const QString otherL = directory.filePath(QStringLiteral("other_l.csv"));
            const QString otherR = directory.filePath(QStringLiteral("other_r.csv"));
            {
                QFile fl(otherL); QFile fr(otherR);
                fl.open(QIODevice::WriteOnly); fl.write("ID,Val\n1,SafeL\n");
                fr.open(QIODevice::WriteOnly); fr.write("ID,Val\n1,SafeR\n");
            }
            v9Page.openWorkflowPair(otherL, otherR, true);
            waitIdle(v9Page);
            failures += !require(v9Page.undoDepth() == 0 && !v9Page.undoLastCellEdit(),
                                 "Switching files must clear cell undo history and block stale Ctrl+Z");
            {
                QFile fr(otherR);
                failures += !require(fr.open(QIODevice::ReadOnly)
                                         && QString::fromUtf8(fr.readAll()) == QByteArray("ID,Val\n1,SafeR\n"),
                                     "Stale undo after file switch must leave new file untouched on disk");
            }

            // v9.2.0 Batch 3: Column visibility, synchronized drag-reorder, relative float tolerance & session persistence
            const QString tolL = directory.filePath(QStringLiteral("b3_tol_l.csv"));
            const QString tolR = directory.filePath(QStringLiteral("b3_tol_r.csv"));
            {
                QFile fl(tolL); QFile fr(tolR);
                fl.open(QIODevice::WriteOnly);
                fl.write("ID,SameCol,FloatCol,NoteCol\n1,X,1.0000001,Alpha\n2,Y,1000000.0,Beta\n");
                fr.open(QIODevice::WriteOnly);
                fr.write("ID,SameCol,FloatCol,NoteCol\n1,X,1.0000002,Alpha\n2,Y,1000000.5,BetaDiff\n");
            }
            TableComparePage b3Page(tolL, tolR);
            b3Page.resize(1100, 700);
            b3Page.show();
            b3Page.recompare();
            waitIdle(b3Page);
            auto* b3Grid = b3Page.findChild<TableGridView*>(QStringLiteral("tableGridView"));
            auto* relSpin = b3Page.findChild<QDoubleSpinBox*>(QStringLiteral("tableNumericRelativeTolerance"));
            failures += !require(b3Grid && relSpin,
                                 "TableComparePage must expose TableGridView and tableNumericRelativeTolerance spinbox");
            if (b3Grid && relSpin) {
                // Synchronized drag-reorder: move data col 3 (NoteCol) before col 1 (SameCol)
                failures += !require(b3Grid->moveDataColumn(3, 1),
                                     "moveDataColumn should reorder data columns across both panes");
                QApplication::processEvents();
                failures += !require(b3Grid->leftView()->horizontalHeader()->logicalIndex(0) == 0
                                         && b3Grid->rightView()->horizontalHeader()->logicalIndex(0) == 0
                                         && b3Grid->leftView()->horizontalHeader()->logicalIndex(2) == 4
                                         && b3Grid->rightView()->horizontalHeader()->logicalIndex(2) == 4,
                                     "drag-reordering column must sync left/right headers while keeping row# pinned at visual 0");

                // Column visibility: showOnlyDiffColumns hides identical SameCol (col 1) while keeping diff cols
                b3Grid->showOnlyDiffColumns();
                QApplication::processEvents();
                failures += !require(b3Grid->isColumnHidden(1) && !b3Grid->isColumnHidden(2) && !b3Grid->isColumnHidden(3),
                                     "showOnlyDiffColumns should hide identical columns and keep changed columns visible");

                // Relative float tolerance 1e-6 absorbs FloatCol jitter on both rows (row 1 becomes equal!)
                relSpin->setValue(1e-6);
                b3Page.recompare();
                waitIdle(b3Page);
                failures += !require(b3Grid->differenceRows().size() == 1,
                                     "tableNumericRelativeTolerance=1e-6 should eliminate row 1 float jitter diff while keeping row 2 NoteCol diff");

                // Session state round-trip of hidden columns, visual column order & relative tolerance
                const QJsonObject savedB3 = b3Page.sessionState();
                TableComparePage restoredB3{QString(), QString()};
                QString b3Err;
                failures += !require(restoredB3.restoreState(savedB3, &b3Err),
                                     "TableComparePage should restore hidden columns, column order, and relative float tolerance");
                auto* restoredSpin = restoredB3.findChild<QDoubleSpinBox*>(QStringLiteral("tableNumericRelativeTolerance"));
                auto* restoredGrid = restoredB3.findChild<TableGridView*>(QStringLiteral("tableGridView"));
                failures += !require(restoredSpin && qAbs(restoredSpin->value() - 1e-6) < 1e-12
                                         && restoredGrid && restoredGrid->isColumnHidden(1)
                                         && restoredGrid->dataColumnOrder() == b3Grid->dataColumnOrder(),
                                     "restored TableComparePage should preserve relative float tolerance, hidden cols, and visual col order");

                // Reset column layout restores visibility & natural visual order
                b3Page.resetColumnLayout();
                QApplication::processEvents();
                failures += !require(!b3Grid->isColumnHidden(1) && b3Grid->dataColumnOrder().isEmpty(),
                                     "resetColumnLayout must unhide all columns and restore natural column order");
            }

            // Regression (v9.2.0 P1-2): per-column relative tolerance without per-column abs tolerance
            // must inherit global absolute numeric tolerance instead of clobbering it to 0.
            const QString inheritL = directory.filePath(QStringLiteral("inherit_tol_l.csv"));
            const QString inheritR = directory.filePath(QStringLiteral("inherit_tol_r.csv"));
            {
                QFile fl(inheritL); QFile fr(inheritR);
                fl.open(QIODevice::WriteOnly);
                fl.write("ID,Val\n1,0.0\n2,1000000.0\n");
                fr.open(QIODevice::WriteOnly);
                fr.write("ID,Val\n1,0.005\n2,1000000.5\n");
            }
            TableComparePage inheritPage(inheritL, inheritR);
            auto* absSpin = inheritPage.findChild<QDoubleSpinBox*>(QStringLiteral("tableNumericTolerance"));
            auto* colRulesEdit = inheritPage.findChild<QLineEdit*>(QStringLiteral("tableColumnRules"));
            auto* inheritGrid = inheritPage.findChild<TableGridView*>(QStringLiteral("tableGridView"));
            failures += !require(absSpin && colRulesEdit && inheritGrid,
                                 "TableComparePage must expose tableNumericTolerance and tableColumnRules");
            if (absSpin && colRulesEdit && inheritGrid) {
                absSpin->setValue(0.01);
                colRulesEdit->setText(QStringLiteral("2:number::1e-5"));
                inheritPage.recompare();
                waitIdle(inheritPage);
                failures += !require(inheritGrid->differenceRows().isEmpty(),
                                     "2:number::1e-5 must inherit global numericTolerance=0.01 for 0.0 vs 0.005 AND apply 1e-5 rel tolerance for 1e6 vs 1000000.5");
            }

            // Regression (v9.3.0 P0-2 / P0-4): TableDirtyBuffer >200 edits never drop earliest edits,
            // and deleting a row then copying/restoring over it un-deletes cleanly without deleting on save.
            {
                TableDirtyBuffer buf;
                for (int i = 0; i < 230; ++i) {
                    buf.pushCellEdit(true, false, i, static_cast<quint64>(i + 2), 0,
                                     QStringLiteral("old"), QStringLiteral("new_%1").arg(i));
                }
                const auto batch = buf.buildBatchForSide(true, [](int c) { return c; });
                failures += !require(batch.cellUpdates.size() == 230
                                         && buf.cellOverride(true, false, 0, 0) == QStringLiteral("new_0")
                                         && buf.cellOverride(true, false, 229, 0) == QStringLiteral("new_229"),
                                     "TableDirtyBuffer must fold evicted ops past kMaxUndoDepth without dropping earliest edits");

                TableDirtyBuffer delRestore;
                delRestore.pushRowDelete(true, false, 3, 5);
                failures += !require(delRestore.isRowDeleted(true, false, 3), "row 3 should be marked deleted");
                delRestore.pushRowReplace(true, false, 3, 5, {{0, QStringLiteral("restored")}});
                const auto drBatch = delRestore.buildBatchForSide(true, [](int c) { return c; });
                failures += !require(!delRestore.isRowDeleted(true, false, 3)
                                         && drBatch.deletedRows1Based.isEmpty()
                                         && drBatch.cellUpdates.contains(5),
                                     "replacing a deleted row must clear its deletion flag so Ctrl+S updates instead of deleting");
                failures += !require(delRestore.undo() && delRestore.isRowDeleted(true, false, 3),
                                     "undoing RowReplace must restore pending deletion in 1 step");
            }
        }
    }

    dialog.hide();
    QApplication::processEvents();

    if (failures == 0) {
        std::cout << "All table compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
