#include "binaryreport.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
    return condition;
}

QByteArray readAll(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;

    binaryreport::Data data;
    data.reportId = QStringLiteral("report-001");
    data.generatedAt = QDateTime::fromString(QStringLiteral("2026-08-08T12:30:00.000+08:00"), Qt::ISODateWithMs);
    data.leftPath = QString::fromUtf8("C:/输入/<左>.bin");
    data.rightPath = QString::fromUtf8("D:/输入/右.bin");
    data.modifiedA = QDateTime::fromString(QStringLiteral("2026-08-08T11:00:00.000+08:00"), Qt::ISODateWithMs);
    data.modifiedB = QDateTime::fromString(QStringLiteral("2026-08-08T11:01:00.000+08:00"), Qt::ISODateWithMs);
    data.status = binaryreport::StoppedAtLimit;
    data.sizeA = 700000000000ull;
    data.sizeB = 700000000002ull;
    data.totalBytes = 700000000000ull;
    data.bytesCompared = 6000000000ull;
    data.elapsedMs = 12345;
    data.maxDifferencesReached = true;
    data.options.startOffsetA = 5000000000ull;
    data.options.startOffsetB = 6000000000ull;
    data.options.maxDifferences = 3;
    data.options.stopAfterMaxDifferences = true;

    bincompare::DifferenceRange replacement;
    replacement.offsetA = 5000000001ull;
    replacement.offsetB = 6000000001ull;
    replacement.length = replacement.lengthA = replacement.lengthB = 2;
    replacement.sampleA = std::vector<unsigned char>{0x10, 0x20};
    replacement.sampleB = std::vector<unsigned char>{0x30, 0x40};
    bincompare::DifferenceRange insertion;
    insertion.offsetA = 5000000010ull;
    insertion.offsetB = 6000000010ull;
    insertion.length = insertion.lengthB = 2;
    insertion.sampleB = std::vector<unsigned char>{0xAA, 0xBB};
    bincompare::DifferenceRange deletion;
    deletion.offsetA = 5000000020ull;
    deletion.offsetB = 6000000020ull;
    deletion.length = deletion.lengthA = 1;
    deletion.sampleA = std::vector<unsigned char>{0xCC};
    data.differences << replacement << insertion << deletion;

    QString error;
    const QString htmlPath = directory.filePath(QStringLiteral("report.html"));
    const QString jsonPath = directory.filePath(QStringLiteral("report.json"));
    const QString csvPath = directory.filePath(QStringLiteral("report.csv"));
    int failures = 0;
    failures += !require(binaryreport::saveHtml(htmlPath, data, &error), "HTML report should save");
    failures += !require(binaryreport::saveJson(jsonPath, data, &error), "JSON report should save");
    failures += !require(binaryreport::saveCsv(csvPath, data, &error), "CSV report should save");

    const QByteArray html = readAll(htmlPath);
    failures += !require(html.startsWith("<!doctype html>")
                         && html.contains(QByteArray::fromStdString("达到差异上限后停止"))
                         && html.contains("0x000000012A05F201")
                         && html.contains("&lt;左&gt;")
                         && html.contains("data-filter='replacement'")
                         && html.contains("class='badge incomplete'")
                         && html.contains("2026-08-08T11:00:00.000+08:00")
                         && !html.contains("https://") && !html.contains("http://")
                         && html.contains("@media print")
                         && html.contains("#F5F5F7")
                         && !html.contains("#f4f7fb") && !html.contains("#1d4ed8"),
                         "HTML should be self-contained, escaped, Apple-tokenized, and print-reset");

    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(readAll(jsonPath), &parseError);
    const QJsonObject root = json.object();
    failures += !require(parseError.error == QJsonParseError::NoError
                         && root.value(QStringLiteral("schema")).toString() == QStringLiteral("compare.binary-report")
                         && !root.value(QStringLiteral("complete")).toBool()
                         && root.value(QStringLiteral("inputs")).toObject().value(QStringLiteral("sizeA")).toString() == QStringLiteral("700000000000")
                         && root.value(QStringLiteral("inputs")).toObject().value(QStringLiteral("modifiedA")).toString() == QStringLiteral("2026-08-08T11:00:00.000+08:00")
                         && root.value(QStringLiteral("differences")).toArray().at(0).toObject().value(QStringLiteral("offsetA")).toString() == QStringLiteral("5000000001"),
                         "JSON should preserve schema, completeness and 64-bit integers");

    const QByteArray csv = readAll(csvPath);
    failures += !require(csv.startsWith(QByteArray("\xEF\xBB\xBF", 3))
                         && csv.contains("5000000001")
                         && csv.contains(QByteArray::fromStdString("完整性提示")),
                         "CSV should keep BOM, 64-bit offsets and completeness metadata");

    data.options.maxDifferences = 0;
    data.options.stopAfterMaxDifferences = false;
    const QString allDifferencesPath = directory.filePath(QStringLiteral("all-differences.html"));
    failures += !require(binaryreport::saveHtml(allDifferencesPath, data, &error)
                             && readAll(allDifferencesPath).contains(
                                 QByteArray::fromStdString("全部差异；")),
                         "HTML should describe unlimited retention without showing a zero-item prefix");

    const QString invalidPath = directory.filePath(QStringLiteral("missing/report.html"));
    failures += !require(!binaryreport::saveHtml(invalidPath, data, &error) && !error.isEmpty(),
                         "unwritable HTML path should return a diagnostic");
    if (failures == 0) std::cout << "All binary report tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
