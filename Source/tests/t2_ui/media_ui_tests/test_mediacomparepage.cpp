#include "mediacomparepage.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QImage>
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

void appendBigEndian32(QByteArray* data, quint32 value)
{
    data->append(static_cast<char>((value >> 24) & 0xffu));
    data->append(static_cast<char>((value >> 16) & 0xffu));
    data->append(static_cast<char>((value >> 8) & 0xffu));
    data->append(static_cast<char>(value & 0xffu));
}

QByteArray mp3(const QString& title)
{
    const QByteArray payload = QByteArray(1, '\3') + title.toUtf8();
    QByteArray frame("TIT2", 4);
    appendBigEndian32(&frame, payload.size());
    frame += QByteArray(2, '\0');
    frame += payload;
    QByteArray data("ID3\3\0\0", 6);
    data.append(static_cast<char>((frame.size() >> 21) & 0x7f));
    data.append(static_cast<char>((frame.size() >> 14) & 0x7f));
    data.append(static_cast<char>((frame.size() >> 7) & 0x7f));
    data.append(static_cast<char>(frame.size() & 0x7f));
    data += frame;
    return data;
}

QByteArray mp3EmptyTag(const QString& title)
{
    QByteArray data = mp3(title);
    data += QByteArray("TAG", 3) + QByteArray(125, '\0');
    return data;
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
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    {
        MediaComparePage contractPage{QString{}, QString{}};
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
    const QString left = directory.filePath(QString::fromUtf8("左侧 媒体.mp3"));
    const QString right = directory.filePath(QString::fromUtf8("右侧 媒体.mp3"));
    if (!require(writeFile(left, mp3(QString::fromUtf8("标题 A")))
                 && writeFile(right, mp3(QString::fromUtf8("标题 B"))),
                 "media UI fixtures should be written")) {
        return 1;
    }

    MediaComparePage dialog(left, right);
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("mediaLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("mediaRightPath"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("mediaStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("mediaCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("mediaExportButton"));
    QCheckBox* differencesOnly = dialog.findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("mediaStatus"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("mediaResults"));
    QTableView* rightTable = dialog.findChild<QTableView*>(QStringLiteral("mediaRightResults"));
    QWidget* pairedResults = dialog.findChild<QWidget*>(
        QStringLiteral("mediaPairedResults"));
    if (!require(leftEdit && rightEdit && start && cancel && exportButton
                 && differencesOnly && status && table && rightTable && pairedResults,
                 "media dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(table->property("emptyStateText").toString()
                     == QString::fromUtf8("尚未开始比较")
                 && rightTable->property("emptyStateText").toString()
                     == QString::fromUtf8("尚未开始比较"),
                 "empty media views should explain their initial state")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model() == rightTable->model()
                     && table->selectionModel() == rightTable->selectionModel()
                     && dialog.minimumWidth() == 760,
                 "media metadata should use compact paired views")) {
        return 1;
    }
    dialog.resize(760, 520);
    dialog.show();
    QApplication::processEvents();
    if (!require(qAbs(leftEdit->geometry().center().y()
                      - rightEdit->geometry().center().y()) <= 2
                     && pairedResults->height() > dialog.height() / 2
                     && table->columnWidth(0) >= 120
                     && rightTable->isColumnHidden(0)
                     && rightTable->columnWidth(2) >= 120,
                 "compact media layout should keep paths aligned and results dominant")) {
        return 1;
    }
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "media comparison should start")) {
        return 1;
    }
    const bool lockedWhileRunning = !leftEdit->isEnabled() && !rightEdit->isEnabled()
        && !start->isEnabled() && cancel->isEnabled();

    int failures = 0;
    failures += !require(
        QTest::qWaitFor([&]() { return start->isEnabled() && table->model()->rowCount() > 0 && !dialog.busy(); }, 5000),
        "media comparison should finish within timeout");
    failures += !require(lockedWhileRunning && start->isEnabled() && !cancel->isEnabled(),
                         "media controls should lock only while the worker runs");
    failures += !require(table->model()->columnCount() == 4
                         && table->model()->rowCount() >= 2
                         && status->text().contains(QString::fromUtf8("发现"))
                         && exportButton->isEnabled(),
                         "media differences should populate the table and enable report export");
    failures += !require(table->model()->headerData(1, Qt::Horizontal).toString()
                                 == QString::fromUtf8("值")
                         && !table->isColumnHidden(3)
                         && rightTable->isColumnHidden(0)
                         && rightTable->isColumnHidden(3)
                         && !table->horizontalHeader()->stretchLastSection(),
                         "media panes should eliminate duplicate tag column and disable last-section stretch");
    table->sortByColumn(0, Qt::AscendingOrder);
    const QString firstAscending = table->model()->index(0, 0).data().toString();
    table->sortByColumn(0, Qt::DescendingOrder);
    const QString firstDescending = table->model()->index(0, 0).data().toString();
    failures += !require(firstAscending != firstDescending
                         && QString::localeAwareCompare(firstAscending,
                                                       firstDescending) < 0,
                         "media headers should trigger a real model sort");
    table->sortByColumn(0, Qt::AscendingOrder);
    const QString captureDir = qEnvironmentVariable("COMPARE_POPULATED_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(captureDir + QStringLiteral("/media.png")),
                             "populated media capture should be saved");
    }
    differencesOnly->setChecked(true);
    QApplication::processEvents();
    failures += !require(table->model()->rowCount() == 1
                         && table->model()->index(0, 0).data().toString()
                                == QString::fromUtf8("标题")
                         && table->model()->index(0, 0).data(Qt::ToolTipRole).toString()
                                .contains(QStringLiteral("ID3v2/TIT2")),
                         "difference-only filter should show plain-language tag name with raw ID3v2/TIT2 in tooltip");

    differencesOnly->setChecked(false);
    failures += !require(writeFile(left, mp3EmptyTag(QString::fromUtf8("标题 A")))
                         && writeFile(right, mp3(QString::fromUtf8("标题 A"))),
                         "empty-versus-missing media fixtures should be written");
    failures += !require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                         "empty-versus-missing media comparison should start");
    failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                         "empty-versus-missing media comparison should finish");
    differencesOnly->setChecked(true);
    QApplication::processEvents();
    bool foundEmptyTitle = false;
    for (int row = 0; row < table->model()->rowCount(); ++row) {
        if (table->model()->index(row, 0).data(Qt::UserRole).toString()
            == QStringLiteral("ID3v1/Title")) {
            foundEmptyTitle = true;
            break;
        }
    }
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/media_empty_vs_missing.png")),
                             "empty-versus-missing media capture should be saved");
    }
    failures += !require(foundEmptyTitle,
                         "difference-only filter should keep an empty field missing on the other side");

    // v6.2.0-4b: Embedded cover art side-by-side preview panel
    {
        auto makePngMp3 = [](const QString& title, const QColor& color) {
            QImage img(12, 12, QImage::Format_ARGB32);
            img.fill(color);
            QByteArray png;
            QBuffer buf(&png);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG");

            const QByteArray tPayload = QByteArray(1, '\3') + title.toUtf8();
            QByteArray tFrame("TIT2", 4);
            appendBigEndian32(&tFrame, static_cast<quint32>(tPayload.size()));
            tFrame += QByteArray(2, '\0') + tPayload;

            QByteArray aPayload;
            aPayload.append('\0');
            aPayload.append("image/png");
            aPayload.append('\0');
            aPayload.append('\3');
            aPayload.append('\0');
            aPayload += png;
            QByteArray aFrame("APIC", 4);
            appendBigEndian32(&aFrame, static_cast<quint32>(aPayload.size()));
            aFrame += QByteArray(2, '\0') + aPayload;

            const QByteArray frames = tFrame + aFrame;
            QByteArray data("ID3\3\0\0", 6);
            data.append(static_cast<char>((frames.size() >> 21) & 0x7f));
            data.append(static_cast<char>((frames.size() >> 14) & 0x7f));
            data.append(static_cast<char>((frames.size() >> 7) & 0x7f));
            data.append(static_cast<char>(frames.size() & 0x7f));
            data += frames;
            return data;
        };
        failures += !require(writeFile(left, makePngMp3(QStringLiteral("Cover"), QColor(220, 40, 40)))
                                 && writeFile(right, makePngMp3(QStringLiteral("Cover"), QColor(40, 80, 220))),
                             "cover art MP3 UI fixtures should be written");
        failures += !require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                             "cover art comparison should start");
        failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                             "cover art comparison should finish");
        QApplication::processEvents();
        auto* coverPanel = dialog.findChild<QWidget*>(QStringLiteral("mediaCoverPanel"));
        auto* diffBadge = dialog.findChild<QLabel*>(QStringLiteral("mediaCoverDiffBadge"));
        auto* leftInfo = dialog.findChild<QLabel*>(QStringLiteral("mediaLeftCoverInfo"));
        auto* coverToggle = dialog.findChild<QToolButton*>(QStringLiteral("mediaCoverToggleButton"));
        failures += !require(coverPanel != nullptr && !coverPanel->isVisible()
                                 && coverToggle != nullptr,
                             "MediaComparePage cover panel must respect OptionalPanel default-hidden contract");
        if (coverToggle) {
            coverToggle->click();
            QApplication::processEvents();
        }
        failures += !require(coverPanel != nullptr && coverPanel->isVisible()
                                 && diffBadge != nullptr && diffBadge->text().contains(QString::fromUtf8("封面不同"))
                                 && leftInfo != nullptr && leftInfo->text().contains(QStringLiteral("12×12"))
                                 && leftInfo->text().contains(QStringLiteral("PNG")),
                             "MediaComparePage should show side-by-side cover panel when toggled with PNG dimensions and diff badge");

        // Batch 4 deep interaction coverage: cover toggle, quick filter, All/Diffs segment sync,
        // swap, dropFiles, sessionState round-trip, malformed non-media fallback, and PDF export.
        auto* quickFilter = dialog.findChild<QLineEdit*>(QStringLiteral("mediaQuickFilter"));
        auto* allBtn = dialog.findChild<QToolButton*>(QStringLiteral("mediaAll"));
        auto* diffsBtn = dialog.findChild<QToolButton*>(QStringLiteral("mediaDiffs"));
        auto* swapBtn = dialog.findChild<QToolButton*>(QStringLiteral("mediaSwap"));
        auto* rulesDlg = dialog.findChild<QWidget*>(QStringLiteral("mediaRulesDialog"));
        failures += !require(quickFilter && allBtn && diffsBtn && coverToggle && swapBtn && rulesDlg,
                             "media toolbar filter, cover toggle, swap, and rules dialog should exist");
        if (coverToggle && coverPanel) {
            coverToggle->click();
            QApplication::processEvents();
            failures += !require(!coverPanel->isVisible(),
                                 "clicking cover toggle should hide cover art preview panel");
            coverToggle->click();
            QApplication::processEvents();
            failures += !require(coverPanel->isVisible(),
                                 "clicking cover toggle again should restore cover art preview panel");
        }
        if (allBtn && diffsBtn && quickFilter && swapBtn) {
            allBtn->click();
            QApplication::processEvents();
            const int fullRows = table->model()->rowCount();
            failures += !require(!differencesOnly->isChecked() && fullRows >= 2,
                                 "All button should uncheck differencesOnly and show all media metadata rows");

            quickFilter->setText(QStringLiteral("TIT2"));
            QApplication::processEvents();
            failures += !require(table->model()->rowCount() == 1,
                                 "quick filter should isolate TIT2 row");
            quickFilter->clear();
            QApplication::processEvents();
            failures += !require(table->model()->rowCount() == fullRows,
                                 "clearing quick filter should restore all media metadata rows");

            // Swap exchanges left and right paths (triggers async recompare; wait until idle before next action)
            swapBtn->click();
            failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                                 "media swap recompare should complete cleanly");
            failures += !require(dialog.inputPath(false) == right && dialog.inputPath(true) == left,
                                 "media swap should exchange left and right paths");

            // Session state round-trip
            diffsBtn->click();
            QApplication::processEvents();
            const QJsonObject st = dialog.sessionState();
            MediaComparePage restored{QString(), QString()};
            QString restoreErr;
            failures += !require(restored.restoreState(st, &restoreErr)
                                     && restored.inputPath(false) == right
                                     && restored.inputPath(true) == left,
                                 "media sessionState/restoreState should round-trip paths");
            auto* rDiff = restored.findChild<QCheckBox*>(QStringLiteral("mediaDifferencesOnly"));
            failures += !require(rDiff && rDiff->isChecked(),
                                 "media restoreState should preserve differencesOnly state");

            // Export PDF report
            const QString pdfPath = directory.filePath(QStringLiteral("media_report.pdf"));
            QString pdfErr;
            failures += !require(dialog.exportPdfReport(pdfPath, &pdfErr) && QFileInfo(pdfPath).size() > 500,
                                 "media exportPdfReport should produce a non-empty PDF file");

            // Corrupt/non-media file fails gracefully
            const QString badMedia = directory.filePath(QStringLiteral("corrupt.mp3"));
            failures += !require(writeFile(badMedia, QByteArray("NOT_AN_MP3_STREAM_0000")),
                                 "corrupt media fixture should be written");
            dialog.dropFiles({badMedia, left}, std::nullopt);
            failures += !require(QTest::qWaitFor([&]() { return !dialog.busy() && start->isEnabled(); }, 5000),
                                 "corrupt media dropFiles comparison should complete cleanly");
            failures += !require(!status->text().isEmpty(),
                                 "corrupt media should display user-facing status without crash");
        }
    }

    if (failures == 0) {
        std::cout << "All media compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
