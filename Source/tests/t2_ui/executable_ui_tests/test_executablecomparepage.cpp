#include "executablecomparepage.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    const QString self = QCoreApplication::applicationFilePath();
    ExecutableComparePage dialog(self, self);
    {
        QString contractError;
        if (!require(bfctest::verifyWorkflowPageContract(&dialog, &dialog, &contractError),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QLineEdit* left = dialog.findChild<QLineEdit*>(QStringLiteral("executableLeftPath"));
    QLineEdit* right = dialog.findChild<QLineEdit*>(QStringLiteral("executableRightPath"));
    QLabel* leftPathLabel = dialog.findChild<QLabel*>(QStringLiteral("executableLeftPathLabel"));
    QLabel* rightPathLabel = dialog.findChild<QLabel*>(QStringLiteral("executableRightPathLabel"));
    QPushButton* rightBrowse = dialog.findChild<QPushButton*>(QStringLiteral("executableRightBrowse"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("executableStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("executableCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("executableExportButton"));
    QCheckBox* differencesOnly = dialog.findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("executableStatus"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("executableResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(
        QStringLiteral("executableRightResults"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("executablePairedResults"));
    if (!require(left && right && leftPathLabel && rightPathLabel && rightBrowse
                  && start && cancel && exportButton
                 && differencesOnly && status && table && rightTable && pairedResults,
                 "executable dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model() == rightTable->model()
                     && table->selectionModel() == rightTable->selectionModel()
                     && dialog.minimumWidth() == 760,
                 "executable metadata should use compact paired views")) {
        return 1;
    }
    dialog.resize(760, 520);
    dialog.show();
    QApplication::processEvents();
    if (!require(dialog.rect().contains(leftPathLabel->geometry())
                     && dialog.rect().contains(rightPathLabel->geometry())
                     && leftPathLabel->width() >= leftPathLabel->sizeHint().width()
                     && rightPathLabel->width() >= rightPathLabel->sizeHint().width()
                     && dialog.rect().contains(rightBrowse->geometry())
                     && qAbs(left->geometry().center().y() - right->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2
                     && table->columnWidth(0) >= 120
                     && rightTable->isColumnHidden(0)
                     && rightTable->columnWidth(2) >= 120,
                  "compact executable layout should keep path controls visible and results dominant")) {
        return 1;
    }
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "executable comparison should start through the dialog")) {
        return 1;
    }
    int failures = 0;
    failures += !require(!left->isEnabled() && !right->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled(),
                         "executable dialog controls should lock while comparing");

    failures += !require(
        QTest::qWaitFor([&]() { return start->isEnabled() && exportButton->isEnabled() && !dialog.busy(); }, 5000),
        "executable comparison should complete within timeout");

    failures += !require(start->isEnabled() && !cancel->isEnabled()
                         && exportButton->isEnabled() && table->model()->rowCount() >= 4,
                         "executable dialog should display extracted PE and version fields (with low-level groups collapsed by default when equal)");
    if (auto* expandAct = dialog.findChild<QAction*>(QStringLiteral("executableExpandAllAction"))) {
        const int beforeExpand = table->model()->rowCount();
        expandAct->trigger();
        QApplication::processEvents();
        failures += !require(table->model()->rowCount() > beforeExpand && table->model()->rowCount() >= 10,
                             "expandAllAction should unfold collapsed PE header and section groups");
    }
    failures += !require(table->model()->headerData(1, Qt::Horizontal).toString()
                                == QString::fromUtf8("值")
                         && !table->isColumnHidden(3)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(3)
                         && !table->horizontalHeader()->stretchLastSection(),
                         "executable panes should eliminate duplicate key column and disable last-section stretch");
    failures += !require(status->text().contains(QString::fromUtf8("所有已读取属性相同")),
                         "identical executable metadata should be reported as equal");
    // v6.6.0-2 Track 4D & v7.9.1: verify collapsible group header row, vector icon & toggle
    const int expandedRows = table->model()->rowCount();
    const QString group0Before = table->model()->index(0, 0).data().toString();
    const QIcon iconBefore = table->model()->index(0, 0).data(Qt::DecorationRole).value<QIcon>();
    QMetaObject::invokeMethod(table, "clicked", Qt::DirectConnection,
                              Q_ARG(QModelIndex, table->model()->index(0, 0)));
    const int collapsedRows = table->model()->rowCount();
    const QString group0After = table->model()->index(0, 0).data().toString();
    const QIcon iconAfter = table->model()->index(0, 0).data(Qt::DecorationRole).value<QIcon>();
    failures += !require(!iconBefore.isNull() && !iconAfter.isNull()
                         && !group0Before.contains(QChar(0x2304))
                         && !group0After.contains(QChar(0x2304))
                         && collapsedRows < expandedRows,
                         "clicking executable group header should collapse and hide its child rows");
    QMetaObject::invokeMethod(table, "clicked", Qt::DirectConnection,
                              Q_ARG(QModelIndex, table->model()->index(0, 0)));
    table->sortByColumn(0, Qt::AscendingOrder);
    const QString firstAscending = table->model()->index(0, 0).data().toString();
    table->sortByColumn(0, Qt::DescendingOrder);
    const QString firstDescending = table->model()->index(0, 0).data().toString();
    failures += !require(firstAscending != firstDescending
                         && QString::localeAwareCompare(firstAscending,
                                                       firstDescending) < 0,
                         "executable headers should trigger a real model sort");
    table->sortByColumn(0, Qt::AscendingOrder);
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/executable.png")),
                             "populated executable capture should be saved");
    }
    differencesOnly->setChecked(true);
    failures += !require(table->model()->rowCount() == 0
                         && table->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果")
                         && rightTable->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果"),
                         "differences-only filter should hide equal executable fields");

    // Batch 4 deep interaction coverage: quick filter, differing PE binaries, swap, rules dialog,
    // session state round-trip, dropFiles, malformed PE fallback, and PDF export.
    auto* quickFilter = dialog.findChild<QLineEdit*>(QStringLiteral("executableQuickFilter"));
    auto* allBtn = dialog.findChild<QToolButton*>(QStringLiteral("executableAll"));
    auto* diffsBtn = dialog.findChild<QToolButton*>(QStringLiteral("executableDiffs"));
    auto* swapBtn = dialog.findChild<QToolButton*>(QStringLiteral("executableSwap"));
    auto* rulesToggle = dialog.findChild<QToolButton*>(QStringLiteral("executableRulesToggle"));
    auto* rulesDlg = dialog.findChild<QWidget*>(QStringLiteral("executableRulesDialog"));
    failures += !require(quickFilter && allBtn && diffsBtn && swapBtn && rulesToggle && rulesDlg,
                         "executable toolbar filter, swap, and rules dialog controls should exist");
    if (quickFilter && allBtn && diffsBtn && swapBtn) {
        allBtn->click();
        QApplication::processEvents();
        const int fullCount = table->model()->rowCount();
        failures += !require(!differencesOnly->isChecked() && fullCount >= 10,
                             "clicking All segment button should restore all executable fields");

        // Quick filter narrows rows and restores when cleared
        QString filterNeedle;
        for (int r = 0; r < fullCount; ++r) {
            const QModelIndex idx = table->model()->index(r, 0);
            if (!idx.data(Qt::UserRole).toBool()) {
                filterNeedle = idx.data().toString().trimmed();
                if (!filterNeedle.isEmpty()) break;
            }
        }
        failures += !require(!filterNeedle.isEmpty(), "executable model should have a non-empty field name");
        quickFilter->setText(filterNeedle);
        QApplication::processEvents();
        const int filteredCount = table->model()->rowCount();
        failures += !require(filteredCount >= 1 && filteredCount < fullCount,
                             "quick filter should narrow executable rows to matching field");
        quickFilter->clear();
        QApplication::processEvents();
        failures += !require(table->model()->rowCount() == fullCount,
                             "clearing quick filter should restore full executable row count");

        // Differing PE binary comparison (mutated copy of self with altered timestamp)
        QTemporaryDir tempDir;
        failures += !require(tempDir.isValid(), "temp dir for mutated PE should be valid");
        if (tempDir.isValid()) {
            const QString leftPe = tempDir.filePath(QStringLiteral("pe_left.exe"));
            const QString rightPe = tempDir.filePath(QStringLiteral("pe_right.exe"));
            QFile selfFile(self);
            const QByteArray origBytes = selfFile.open(QIODevice::ReadOnly) ? selfFile.readAll() : QByteArray();
            QByteArray modBytes = origBytes;
            if (modBytes.size() > 0x100) {
                const quint32 peOff = static_cast<unsigned char>(modBytes[0x3C])
                    | (static_cast<quint32>(static_cast<unsigned char>(modBytes[0x3D])) << 8)
                    | (static_cast<quint32>(static_cast<unsigned char>(modBytes[0x3E])) << 16)
                    | (static_cast<quint32>(static_cast<unsigned char>(modBytes[0x3F])) << 24);
                if (static_cast<qsizetype>(peOff + 12) < modBytes.size()) {
                    // Flip COFF TimeDateStamp byte (PE header + 8)
                    modBytes[static_cast<qsizetype>(peOff + 8)] =
                        static_cast<char>(modBytes[static_cast<qsizetype>(peOff + 8)] ^ 0x5A);
                }
            }
            auto writePe = [](const QString& p, const QByteArray& b) {
                QFile f(p);
                return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(b) == b.size();
            };
            failures += !require(!origBytes.isEmpty() && writePe(leftPe, origBytes) && writePe(rightPe, modBytes),
                                 "mutated PE comparison fixtures should be written");
            dialog.dropFiles({leftPe, rightPe}, std::nullopt);
            failures += !require(
                QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                "dropFiles on differing PE binaries should finish comparison");
            diffsBtn->click();
            QApplication::processEvents();
            failures += !require(differencesOnly->isChecked() && table->model()->rowCount() >= 1,
                                 "differing PE binaries should report >=1 difference under Diffs filter");

            // Swap reverses left/right paths cleanly and triggers recompare
            swapBtn->click();
            failures += !require(
                QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                "executable swap recompare should finish");
            failures += !require(dialog.inputPath(false) == rightPe && dialog.inputPath(true) == leftPe,
                                 "executable swap should exchange left and right paths");

            // Session state round-trip
            const QJsonObject st = dialog.sessionState();
            ExecutableComparePage restored{QString(), QString()};
            QString restoreErr;
            failures += !require(restored.restoreState(st, &restoreErr)
                                     && restored.inputPath(false) == rightPe
                                     && restored.inputPath(true) == leftPe,
                                 "executable sessionState/restoreState should round-trip paths and options");
            auto* rDiff = restored.findChild<QCheckBox*>(QStringLiteral("executableDifferencesOnly"));
            failures += !require(rDiff && rDiff->isChecked(),
                                 "executable restoreState should restore differencesOnly state");

            // PDF report export
            const QString pdfPath = tempDir.filePath(QStringLiteral("pe_report.pdf"));
            QString pdfErr;
            failures += !require(dialog.exportPdfReport(pdfPath, &pdfErr) && QFileInfo(pdfPath).size() > 500,
                                 "executable exportPdfReport should produce a non-empty PDF file");

            // Malformed non-PE binary fails gracefully without crash
            const QString corruptPe = tempDir.filePath(QStringLiteral("not_a_pe.exe"));
            failures += !require(writePe(corruptPe, QByteArray("NOT_A_VALID_PE_FILE_HEADER_123456")),
                                 "corrupt PE fixture should be written");
            dialog.setInputPath(false, corruptPe);
            dialog.setInputPath(true, leftPe);
            dialog.recompare();
            failures += !require(
                QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                "malformed PE comparison should finish gracefully without hanging");
            failures += !require(status->text().contains(QString::fromUtf8("失败"))
                                     || !exportButton->isEnabled(),
                                 "malformed PE should report error status gracefully");
        }
    }

    if (failures == 0) {
        std::cout << "All executable compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
