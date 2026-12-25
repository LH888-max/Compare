#include "executablecomparepage.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QCheckBox>
#include <QEventLoop>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>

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

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (start->isEnabled() && exportButton->isEnabled()) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    failures += !require(start->isEnabled() && !cancel->isEnabled()
                         && exportButton->isEnabled() && table->model()->rowCount() >= 10,
                         "executable dialog should display extracted PE and version fields");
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

    if (failures == 0) {
        std::cout << "All executable compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
