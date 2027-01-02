#include "registrycomparepage.h"
#include "bfc_ui_test_support.h"
#include "apptheme.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTreeView>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) return 1;
    {
        RegistryComparePage contractPage;
        QString contractError;
        if (!require(bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString left = directory.filePath(QString::fromUtf8("左侧.reg"));
    const QString right = directory.filePath(QString::fromUtf8("右侧.reg"));
    const QByteArray header("Windows Registry Editor Version 5.00\r\n\r\n");
    if (!require(writeFile(left,
                           header
                               + "[HKEY_CURRENT_USER\\Software\\UI]\r\n"
                                 "\"Alpha\"=\"A\"\r\n"
                                 "\"Beta\"=hex(1):aa\r\n"
                                 "\"Gamma\"=hex(1):aa\r\n"
                                 "\"Zulu\"=\"A\"\r\n")
                 && writeFile(right,
                              header
                                  + "[HKEY_CURRENT_USER\\Software\\UI]\r\n"
                                    "\"Alpha\"=\"B\"\r\n"
                                    "\"Beta\"=hex(2):aa\r\n"
                                    "\"Gamma\"=hex(2):bb\r\n"
                                    "\"Zulu\"=\"B\"\r\n"),
                 "registry UI fixtures should be written")) return 1;

    RegistryComparePage dialog(left, right);
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("registryLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("registryRightPath"));
    QLabel* leftPathLabel = dialog.findChild<QLabel*>(QStringLiteral("registryLeftPathLabel"));
    QLabel* rightPathLabel = dialog.findChild<QLabel*>(QStringLiteral("registryRightPathLabel"));
    QPushButton* rightBrowse = dialog.findChild<QPushButton*>(QStringLiteral("registryRightBrowse"));
    QCheckBox* ignoreCase = dialog.findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"));
    QCheckBox* ignoreWs = dialog.findChild<QCheckBox*>(QStringLiteral("registryIgnoreWhitespace"));
    if (!require(dialog.findChild<QSpinBox*>(QStringLiteral("registrySortMemory")) == nullptr
                 && dialog.findChild<QLineEdit*>(QStringLiteral("registryTemporaryPath")) == nullptr,
                 "forbidden registry engine knobs must not be exposed in UI")) return 1;
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("registryStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("registryCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("registryExportButton"));
    QToolButton* allButton = dialog.findChild<QToolButton*>(
        QStringLiteral("registryAll"));
    QToolButton* differencesButton = dialog.findChild<QToolButton*>(
        QStringLiteral("registryDifferences"));
    QToolButton* swapButton = dialog.findChild<QToolButton*>(QStringLiteral("registrySwap"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("registryStatus"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("registryResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(
        QStringLiteral("registryRightResults"));
    QPushButton* previousDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedPreviousDifference"));
    QPushButton* nextDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedNextDifference"));
    QLabel* differencePosition = dialog.findChild<QLabel*>(
        QStringLiteral("pairedDifferencePosition"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("registryPairedResults"));
    QTreeView* treeView = dialog.findChild<QTreeView*>(
        QStringLiteral("registryTreeView"));
    QToolButton* treeViewButton = dialog.findChild<QToolButton*>(
        QStringLiteral("registryTreeViewButton"));
    if (!require(leftEdit && rightEdit && leftPathLabel && rightPathLabel && rightBrowse
                  && ignoreCase && ignoreWs && start && cancel && exportButton
                  && allButton && differencesButton && swapButton
                 && status && table && rightTable && previousDifference && nextDifference
                 && differencePosition && pairedResults && treeView && treeViewButton,
                 "registry dialog controls should be discoverable")) return 1;
    if (!require(treeViewButton->isChecked() && !treeView->isHidden() && pairedResults->isHidden(),
                 "registry dialog should default to collapsible key tree view")) return 1;
    treeViewButton->setChecked(false);
    QApplication::processEvents();
    if (!require(allButton->isEnabled() && allButton->isChecked() && !differencesButton->isChecked()
                     && !previousDifference->isEnabled() && !nextDifference->isEnabled()
                     && start->isEnabled(),
                 "registry task layer should default to All view while exposing backed controls")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model() == rightTable->model()
                     && table->selectionModel() == rightTable->selectionModel()
                     && table->model()->objectName() == QStringLiteral("registryResultsModel"),
                 "registry results should use paired virtual views")) return 1;
    if (!require(dialog.minimumWidth() == 760,
                 "registry comparison should support the compact width")) return 1;
    dialog.resize(760, 520);
    dialog.show();
    QApplication::processEvents();
    if (!require(dialog.rect().contains(leftPathLabel->geometry())
                      && dialog.rect().contains(rightPathLabel->geometry())
                      && leftPathLabel->width() >= leftPathLabel->sizeHint().width()
                      && rightPathLabel->width() >= rightPathLabel->sizeHint().width()
                      && dialog.rect().contains(rightBrowse->geometry())
                      && qAbs(leftEdit->geometry().center().y()
                      - rightEdit->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2,
                  "compact registry layout should keep path controls visible and results dominant")) return 1;
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "registry comparison should start")) return 1;
    const bool locked = !leftEdit->isEnabled() && !rightEdit->isEnabled()
        && !start->isEnabled() && cancel->isEnabled();
    int failures = 0;
    failures += !require(
        QTest::qWaitFor([&]() { return start->isEnabled() && table->model()->rowCount() > 0 && !dialog.busy(); }, 5000),
        "registry comparison should finish within timeout");
    failures += !require(locked && start->isEnabled() && !cancel->isEnabled(),
                         "registry controls should lock only while the worker runs");
    failures += !require(table->model()->rowCount() == 5
                         && table->model()->headerData(1, Qt::Horizontal).toString()
                                == QString::fromUtf8("键路径 / 值名"),
                         "default All view should show equal key plus 4 diffs and use natural header text");
    differencesButton->click();
    QApplication::processEvents();
    const bool darkHost = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor expectedLeftBg = apptheme::diffColor(apptheme::DiffColorRole::Different, darkHost);
    const QColor expectedRightBg = apptheme::diffColor(apptheme::DiffColorRole::Different, darkHost);
    const bool semanticFieldsVisible = table->model()->columnCount() == 7
                         && table->model()->rowCount() == 4
                         && table->model()->index(0, 0).data().toString()
                                == QString::fromUtf8("值")
                         && table->model()->index(0, 1).data().toString()
                                == QStringLiteral("HKEY_CURRENT_USER\\Software\\UI\\Alpha")
                         && table->model()->index(0, 2).data().toString()
                                == QStringLiteral("REG_SZ")
                         && table->model()->index(0, 3).data().toString() == QStringLiteral("A")
                         && table->model()->index(0, 4).data().toString()
                                == QStringLiteral("REG_SZ")
                         && table->model()->index(0, 5).data().toString() == QStringLiteral("B")
                         && table->model()->index(0, 6).data().toString()
                                == QString::fromUtf8("数据已修改")
                         && table->model()->index(0, 3).data(Qt::BackgroundRole).value<QColor>()
                                == expectedLeftBg
                         && table->model()->index(0, 5).data(Qt::BackgroundRole).value<QColor>()
                                == expectedRightBg
                          && status->text().contains(QString::fromUtf8("发现"))
                         && exportButton->isEnabled();
    failures += !require(semanticFieldsVisible,
                         "registry differences should populate the table with preserved original casing and enable export");
    auto statusForPath = [&](const QString& pathFragment) {
        for (int row = 0; row < table->model()->rowCount(); ++row) {
            if (table->model()->index(row, 1).data().toString().contains(pathFragment, Qt::CaseInsensitive)) {
                return table->model()->index(row, 6).data().toString();
            }
        }
        return QString();
    };
    failures += !require(statusForPath(QStringLiteral("beta"))
                                == QString::fromUtf8("类型已修改")
                         && statusForPath(QStringLiteral("gamma"))
                                == QString::fromUtf8("类型和数据已修改"),
                         "registry status should distinguish type-only and type-plus-data changes");
    failures += !require(table->isColumnHidden(4) && table->isColumnHidden(5)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(1)
                         && rightTable->isColumnHidden(2)
                          && rightTable->isColumnHidden(3)
                          && rightTable->isColumnHidden(6)
                          && !table->horizontalHeader()->stretchLastSection()
                          && nextDifference->isEnabled() && previousDifference->isEnabled()
                          && table->currentIndex().row() == rightTable->currentIndex().row()
                          && differencePosition->text().contains(QString::fromUtf8("差异 1 / 4")),
                          "registry views should open on the first difference without repeated key or status columns");
    failures += !require(table->model()->headerData(2, Qt::Horizontal).toString()
                                 == QString::fromUtf8("类型")
                         && table->model()->headerData(3, Qt::Horizontal).toString()
                                 == QString::fromUtf8("数据"),
                         "registry panes should expose separate type, data and status semantics");
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/registry.png")),
                             "populated registry capture should be saved");
    }
    const QString structuredCaptureDir = qEnvironmentVariable(
        "STRUCTURED_FIELD_CAPTURE_DIR");
    if (!structuredCaptureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 structuredCaptureDir
                                     + QStringLiteral("/V3.31_REGISTRY_FIELDS_150.png")),
                             "structured registry field screenshot should be saved");
    }
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() == rightTable->currentIndex().row()
                          && differencePosition->text().contains(QString::fromUtf8("差异 2 / 4")),
                          "registry navigation should synchronize both sides");
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(differencePosition->text().contains(QString::fromUtf8("差异 3 / 4")),
                         "registry task-layer navigation should use the real paired navigation");
    table->sortByColumn(1, Qt::DescendingOrder);
    failures += !require(table->model()->index(0, 1).data().toString()
                                .contains(QStringLiteral("Zulu")),
                         "registry headers should trigger a real descending model sort");
    table->sortByColumn(1, Qt::AscendingOrder);

    // v6.2.0-4b: Live read-only Windows registry snapshot compare in RegistryComparePage
#ifdef Q_OS_WIN
    {
        auto* leftLiveBtn = dialog.findChild<QPushButton*>(QStringLiteral("registryLeftLiveButton"));
        auto* rightLiveBtn = dialog.findChild<QPushButton*>(QStringLiteral("registryRightLiveButton"));
        failures += !require(leftLiveBtn != nullptr && rightLiveBtn != nullptr,
                             "RegistryComparePage should expose live read-only key buttons");
        dialog.setInputPath(false, QStringLiteral("reg://HKCU\\Environment"));
        dialog.setInputPath(true, QStringLiteral("reg://HKCU\\Environment"));
        dialog.runCompare();
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy(); }, 10000),
                             "live HKCU\\Environment snapshot comparison should complete");
        failures += !require(!dialog.busy() && status->text().contains(QString::fromUtf8("相同")),
                             "RegistryComparePage should snapshot and compare live HKCU\\Environment equal");
    }
#endif

    // Batch 4 deep interaction coverage: quick filter, Same/All/Diff segmented buttons,
    // ignoreCase/ignoreWhitespace rule recomparison, swap, session round-trip, malformed .reg, PDF export.
    {
        auto* quickFilter = dialog.findChild<QLineEdit*>(QStringLiteral("registryQuickFilter"));
        auto* sameBtn = dialog.findChild<QToolButton*>(QStringLiteral("registrySame"));
        failures += !require(quickFilter != nullptr && sameBtn != nullptr,
                             "registry quick filter and Same segment button should exist");

        const QString ciLeft = directory.filePath(QStringLiteral("ci_left.reg"));
        const QString ciRight = directory.filePath(QStringLiteral("ci_right.reg"));
        failures += !require(
            writeFile(ciLeft, header + "[HKEY_CURRENT_USER\\Software\\RuleTest]\r\n\"Key1\"=\"hello   world\"\r\n\"Same\"=\"ok\"\r\n")
            && writeFile(ciRight, header + "[HKEY_CURRENT_USER\\Software\\RuleTest]\r\n\"Key1\"=\"HELLO world\"\r\n\"Same\"=\"ok\"\r\n"),
            "case/whitespace registry fixtures should be written");
        dialog.dropFiles({ciLeft, ciRight}, std::nullopt);
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                             "case/whitespace registry drop compare should finish");

        // Same / Diffs / All filter modes
        differencesButton->click();
        QApplication::processEvents();
        failures += !require(table->model()->rowCount() == 1,
                             "default case-sensitive diff mode should report 1 differing value");
        if (sameBtn) {
            sameBtn->click();
            QApplication::processEvents();
            failures += !require(table->model()->rowCount() >= 1,
                                 "Same filter mode should display matching registry entries");
        }
        allButton->click();
        QApplication::processEvents();
        const int allRows = table->model()->rowCount();
        if (quickFilter) {
            quickFilter->setText(QStringLiteral("Key1"));
            QApplication::processEvents();
            failures += !require(table->model()->rowCount() == 1,
                                 "quick filter should isolate Key1 row");
            quickFilter->clear();
            QApplication::processEvents();
            failures += !require(table->model()->rowCount() == allRows,
                                 "clearing quick filter should restore all registry rows");
        }

        // Enabling ignoreCase + ignoreWhitespace makes Key1 equal
        ignoreCase->setChecked(true);
        ignoreWs->setChecked(true);
        dialog.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                             "rule-adjusted registry recompare should finish");
        differencesButton->click();
        QApplication::processEvents();
        failures += !require(table->model()->rowCount() == 0,
                             "ignoreCase + ignoreWhitespace should eliminate case/whitespace-only difference");

        // Swap sides & session state round-trip
        swapButton->click();
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                             "registry swap recompare should finish");
        failures += !require(dialog.inputPath(false) == ciRight && dialog.inputPath(true) == ciLeft,
                             "registry swap should exchange left and right paths");
        const QJsonObject st = dialog.sessionState();
        RegistryComparePage restored;
        QString restoreErr;
        failures += !require(restored.restoreState(st, &restoreErr)
                                 && restored.inputPath(false) == ciRight
                                 && restored.inputPath(true) == ciLeft,
                             "registry sessionState/restoreState should round-trip paths");
        auto* rCase = restored.findChild<QCheckBox*>(QStringLiteral("registryIgnoreCase"));
        auto* rWs = restored.findChild<QCheckBox*>(QStringLiteral("registryIgnoreWhitespace"));
        failures += !require(rCase && rCase->isChecked() && rWs && rWs->isChecked(),
                             "registry restoreState should preserve ignoreCase and ignoreWhitespace");

        // PDF export
        const QString pdfPath = directory.filePath(QStringLiteral("registry_report.pdf"));
        QString pdfErr;
        failures += !require(dialog.exportPdfReport(pdfPath, &pdfErr) && QFileInfo(pdfPath).size() > 500,
                             "registry exportPdfReport should produce a non-empty PDF file");

        // Malformed .reg file fails gracefully
        const QString badReg = directory.filePath(QStringLiteral("bad.reg"));
        failures += !require(writeFile(badReg, QByteArray("GARBAGE_NOT_A_REG_HEADER\r\n")),
                             "malformed .reg fixture should be written");
        dialog.setInputPath(false, badReg);
        dialog.setInputPath(true, ciRight);
        dialog.recompare();
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                             "malformed .reg comparison should finish cleanly");
        failures += !require(!status->text().isEmpty() && !exportButton->isEnabled(),
                             "malformed .reg should report error status and disable export");
    }

    dialog.hide();
    QApplication::processEvents();
    if (failures == 0) std::cout << "All registry compare dialog tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
