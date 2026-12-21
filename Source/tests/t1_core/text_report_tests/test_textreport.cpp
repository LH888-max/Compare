#include "textreport.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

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
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    textcompare::TextCompareOptions options;
    options.ignoreWhitespace = true;
    options.ignoreCase = true;
    textcompare::TextDifference modified;
    modified.kind = textcompare::Modified;
    modified.lineA = 7;
    modified.lineB = 8;
    modified.offsetA = 5000000000ull;
    modified.offsetB = 6000000000ull;
    modified.textA = QString::fromUtf8("左,\"旧\"");
    modified.textB = QString::fromUtf8("右\n新");
    textcompare::TextDifference leftOnly;
    leftOnly.kind = textcompare::LeftOnly;
    leftOnly.lineA = 9;
    leftOnly.offsetA = 7000000000ull;
    leftOnly.textA = QString::fromUtf8("仅左侧");

    const QString path = directory.filePath(QStringLiteral("text-report.csv"));
    QString error;
    const bool saved = textcompare::saveTextReportCsv(
        path,
        QString::fromUtf8("C:/左/a.txt"),
        QString::fromUtf8("D:/右/b.txt"),
        options,
        2,
        false,
        QVector<textcompare::TextDifference>() << modified << leftOnly,
        &error);
    if (!require(saved, "text report should save atomically")) {
        return 1;
    }

    QFile file(path);
    if (!require(file.open(QIODevice::ReadOnly), "saved report should be readable")) {
        return 1;
    }
    const QByteArray data = file.readAll();
    int failures = 0;
    failures += !require(data.startsWith(QByteArray("\xEF\xBB\xBF", 3)),
                         "text report should contain a UTF-8 BOM");
    const QString content = QString::fromUtf8(data.constData() + 3, data.size() - 3);
    QString normalizedContent = content;
    normalizedContent.remove(QLatin1Char('\r'));
    failures += !require(content.contains(QString::fromUtf8("忽略空白"))
                         && content.contains(QString::fromUtf8("C:/左/a.txt"))
                         && content.contains(QString::fromUtf8("已完整扫描输入范围")),
                         "text report should include options, paths and Unicode text");
    failures += !require(content.contains(QStringLiteral("5000000000"))
                         && content.contains(QStringLiteral("7000000000")),
                         "text report should preserve 64-bit byte offsets");
    failures += !require(content.contains(QString::fromUtf8("\"左,\"\"旧\"\"\""))
                         && normalizedContent.contains(QString::fromUtf8("右\n新")),
                         "CSV commas, quotes and multiline previews should be escaped");
    failures += !require(content.contains(QString::fromUtf8("仅左侧"))
                         && content.contains(QString::fromUtf8(
                             "\"9\",\"\",\"7000000000\",\"\",\"仅左侧\"")),
                         "missing-side line and offset fields should remain empty");

    const QString invalidPath = directory.filePath(QStringLiteral("missing/report.csv"));
    failures += !require(!textcompare::saveTextReportCsv(
                             invalidPath,
                             QString(),
                             QString(),
                             options,
                             0,
                             false,
                             QVector<textcompare::TextDifference>(),
                             &error)
                         && error.contains(QStringLiteral("写入")) && !error.contains(invalidPath),
                         "unwritable report path should return a diagnostic");

    const QString htmlPath = directory.filePath(QStringLiteral("text-report.html"));
    failures += !require(textcompare::saveTextReportHtml(
                             htmlPath,
                             QString::fromUtf8("C:/左/<a>.txt"),
                             QString::fromUtf8("D:/右/b.txt"),
                             options,
                             2,
                             false,
                             QVector<textcompare::TextDifference>() << modified << leftOnly,
                             &error),
                         "HTML text report should save atomically");
    QFile htmlFile(htmlPath);
    failures += !require(htmlFile.open(QIODevice::ReadOnly), "HTML text report should be readable");
    const QString html = QString::fromUtf8(htmlFile.readAll());
    failures += !require(html.contains(QStringLiteral("<!DOCTYPE html>"))
                             && html.contains(QStringLiteral("&lt;a&gt;.txt"))
                             && html.contains(QStringLiteral("themeToggleBtn"))
                             && html.contains(QStringLiteral("searchInput"))
                             && html.contains(QStringLiteral("diffMinimap"))
                             && html.contains(QStringLiteral("copyVisibleBtn"))
                             && html.contains(QStringLiteral("data-copy-row"))
                             && html.contains(QStringLiteral("F8 / F7")),
                         "HTML text report 2.0 should escape paths and include interactive controls");

    if (failures == 0) {
        std::cout << "All text report tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
