#include "archivecomparedialog.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QBrush>
#include <QComboBox>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

void append16(QByteArray* data, quint16 value)
{
    data->append(static_cast<char>(value & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
}

void append32(QByteArray* data, quint32 value)
{
    append16(data, static_cast<quint16>(value & 0xffffu));
    append16(data, static_cast<quint16>(value >> 16));
}

QByteArray archive(int entryCount, quint32 crc32)
{
    QByteArray central;
    for (int i = 0; i < entryCount; ++i) {
        const quint32 size = i == 0 ? 10u : i == 1 ? 2u : 4u;
        const QByteArray name = QStringLiteral("inside_%1.bin")
            .arg(i, 5, 10, QLatin1Char('0')).toUtf8();
        append32(&central, 0x02014b50u);
        append16(&central, 20);
        append16(&central, 20);
        append16(&central, 0x0800u);
        append16(&central, 0);
        append16(&central, 0);
        append16(&central, 0);
        append32(&central, crc32);
        append32(&central, size);
        append32(&central, size);
        append16(&central, static_cast<quint16>(name.size()));
        append16(&central, 0);
        append16(&central, 0);
        append16(&central, 0);
        append16(&central, 0);
        append32(&central, 0);
        append32(&central, 0);
        central += name;
    }
    QByteArray data = central;
    append32(&data, 0x06054b50u);
    append16(&data, 0);
    append16(&data, 0);
    append16(&data, static_cast<quint16>(entryCount));
    append16(&data, static_cast<quint16>(entryCount));
    append32(&data, static_cast<quint32>(central.size()));
    append32(&data, 0);
    append16(&data, 0);
    return data;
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
        ArchiveCompareDialog contractPage{QString{}, QString{}};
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
    const QString leftPath = directory.filePath(QStringLiteral("left.zip"));
    const QString rightPath = directory.filePath(QStringLiteral("right.zip"));
    const int entryCount = 5000;
    if (!require(writeFile(leftPath, archive(entryCount, 1))
                     && writeFile(rightPath, archive(entryCount - 1, 2)),
                 "archive UI fixtures should be written")) {
        return 1;
    }

    ArchiveCompareDialog dialog(leftPath, rightPath);
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("archiveLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("archiveRightPath"));
    QLabel* leftPathLabel = dialog.findChild<QLabel*>(QStringLiteral("archiveLeftPathLabel"));
    QLabel* rightPathLabel = dialog.findChild<QLabel*>(QStringLiteral("archiveRightPathLabel"));
    QPushButton* rightBrowse = dialog.findChild<QPushButton*>(QStringLiteral("archiveRightBrowse"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("archiveStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("archiveCancelButton"));
    QComboBox* filter = dialog.findChild<QComboBox*>(QStringLiteral("archiveFilter"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("archiveStatus"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("archiveResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(
        QStringLiteral("archiveRightResults"));
    QPushButton* nextDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("pairedNextDifference"));
    QLabel* differencePosition = dialog.findChild<QLabel*>(
        QStringLiteral("pairedDifferencePosition"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("archivePairedResults"));
    QWidget* overview = dialog.findChild<QWidget*>(
        QStringLiteral("pairedDifferenceOverview"));
    if (!require(leftEdit && rightEdit && leftPathLabel && rightPathLabel && rightBrowse
                  && start && cancel && filter && status
                 && table && rightTable && nextDifference && differencePosition
                 && pairedResults && overview,
                 "archive dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model() == rightTable->model()
                     && table->selectionModel() == rightTable->selectionModel()
                     && table->model()->objectName() == QStringLiteral("archiveResultsModel"),
                 "archive results should use two aligned virtual views")) {
        return 1;
    }
    if (!require(dialog.minimumWidth() == 760,
                 "archive comparison should support the compact window width")) {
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
                     && qAbs(leftEdit->geometry().center().y()
                     - rightEdit->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2
                     && overview->width() == 18
                     && !overview->accessibleName().isEmpty()
                     && table->columnWidth(0) >= 64
                     && rightTable->columnWidth(1) >= 48,
                  "compact archive layout should keep path controls visible and expose a dominant paired result view")) {
        return 1;
    }
    const QPalette originalTablePalette = table->palette();
    QPalette darkTablePalette = originalTablePalette;
    darkTablePalette.setColor(QPalette::Base, QColor(15, 23, 42));
    darkTablePalette.setColor(QPalette::AlternateBase, QColor(30, 41, 59));
    table->setPalette(darkTablePalette);
    QImage overviewImage(overview->size(), QImage::Format_RGB32);
    overview->render(&overviewImage);
    if (!require(overviewImage.pixelColor(0, 0) == QColor(15, 23, 42)
                     && overviewImage.pixelColor(6, 3) == QColor(30, 41, 59),
                 "paired difference overview should follow the result-view palette")) {
        return 1;
    }
    table->setPalette(originalTablePalette);
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "archive comparison should start through the dialog")) {
        return 1;
    }
    int failures = 0;
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled(),
                         "archive controls should lock while comparison is running");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (start->isEnabled() && table->model()->rowCount() == entryCount) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    failures += !require(start->isEnabled() && filter->isEnabled()
                         && table->model()->rowCount() == entryCount
                         && table->model()->index(0, 0).data().toString() == QString::fromUtf8("不同")
                         && table->model()->index(0, 1).data().toString() == QStringLiteral("inside_00000.bin"),
                         "large background archive result should reach the virtual table");
    failures += !require(status->text().contains(QString::fromUtf8("压缩包比较完成")),
                         "archive dialog should report completion");
    failures += !require(table->isColumnHidden(3) && table->isColumnHidden(5)
                         && table->isColumnHidden(7)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(2)
                         && rightTable->isColumnHidden(4)
                         && rightTable->isColumnHidden(6),
                         "archive sides should show one status plus their own size, CRC and method");
    failures += !require(table->model()->headerData(2, Qt::Horizontal).toString()
                                == QString::fromUtf8("大小")
                         && table->model()->headerData(4, Qt::Horizontal).toString()
                                == QStringLiteral("CRC32")
                         && table->model()->headerData(6, Qt::Horizontal).toString()
                                == QString::fromUtf8("方法"),
                         "archive headers should avoid redundant side prefixes in narrow panes");
    failures += !require(table->model()->index(entryCount - 1, 3)
                                .data(Qt::BackgroundRole).value<QBrush>().style()
                              == Qt::BDiagPattern,
                         "a missing right-side archive entry should use a striped placeholder");
    failures += !require(nextDifference->isEnabled()
                         && table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(
                             QString::fromUtf8("差异 1 / ") + QString::number(entryCount)),
                         "archive comparison should open on the first visible difference");
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/archive.png")),
                             "populated archive capture should be saved");
    }
    nextDifference->click();
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() == rightTable->currentIndex().row()
                         && differencePosition->text().contains(QString::fromUtf8("差异 2 / ")),
                         "archive next-difference navigation should synchronize both sides");
    table->sortByColumn(2, Qt::AscendingOrder);
    failures += !require(table->model()->index(0, 1).data().toString()
                                == QStringLiteral("inside_00001.bin")
                         && table->model()->index(0, 2).data().toString()
                                == QStringLiteral("2"),
                         "archive sizes should sort numerically instead of lexically");
    table->sortByColumn(2, Qt::DescendingOrder);
    failures += !require(table->model()->index(0, 1).data().toString()
                                == QStringLiteral("inside_00000.bin")
                         && table->model()->index(0, 2).data().toString()
                                == QStringLiteral("10"),
                         "archive descending size sort should reverse the numeric order");
    table->sortByColumn(0, Qt::AscendingOrder);
    if (!captureDir.isEmpty()) {
        table->selectRow(entryCount - 1);
        table->scrollTo(table->model()->index(entryCount - 1, 0),
                        QAbstractItemView::PositionAtCenter);
        QApplication::processEvents();
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/archive_missing.png")),
                             "selected missing-side archive capture should be saved");
    }
    const QPointF overviewPoint(overview->width() / 2.0,
                                overview->height() * 0.75);
    QMouseEvent overviewClick(QEvent::MouseButtonPress,
                              overviewPoint,
                              Qt::LeftButton,
                              Qt::LeftButton,
                              Qt::NoModifier);
    QApplication::sendEvent(overview, &overviewClick);
    QApplication::processEvents();
    failures += !require(table->currentIndex().row() > entryCount / 2
                         && table->currentIndex().row()
                             == rightTable->currentIndex().row(),
                         "clicking the difference overview should jump both views near that position");
    table->verticalScrollBar()->setValue(200);
    failures += !require(rightTable->verticalScrollBar()->value()
                             == table->verticalScrollBar()->value(),
                         "archive views should synchronize scrolling");
    filter->setCurrentIndex(2);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 0
                         && table->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果")
                         && rightTable->property("emptyStateText").toString()
                                == QString::fromUtf8("当前筛选没有匹配结果"),
                         "equal-only archive filter should hide different entries");
    filter->setCurrentIndex(1);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == entryCount,
                         "difference archive filter should retain different entries");

    if (failures == 0) {
        std::cout << "All archive compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
