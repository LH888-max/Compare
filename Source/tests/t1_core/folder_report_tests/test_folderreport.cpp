#include "folderreport.h"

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

    foldercompare::FolderEntry equal;
    equal.relativePath = QString::fromUtf8("子目录/a,b\"c.bin");
    equal.leftPath = QString::fromUtf8("C:/左/a,b\"c.bin");
    equal.rightPath = QString::fromUtf8("D:/右/a,b\"c.bin");
    equal.leftSize = 123;
    equal.rightSize = 123;
    equal.leftModifiedMs = 1700000000000ll;
    equal.rightModifiedMs = 1700000001000ll;
    equal.status = foldercompare::Equal;

    foldercompare::FolderEntry leftOnly;
    leftOnly.relativePath = QStringLiteral("left-only.bin");
    leftOnly.leftPath = QStringLiteral("C:/left-only.bin");
    leftOnly.leftSize = 7;
    leftOnly.status = foldercompare::LeftOnly;
    leftOnly.detail = QString::fromUtf8("第一行\n第二行");

    const QString path = directory.filePath(QStringLiteral("folder-report.csv"));
    QString error;
    const bool saved = foldercompare::saveFolderReportCsv(
        path,
        QString::fromUtf8("C:/左根目录"),
        QString::fromUtf8("D:/右根目录"),
        QVector<foldercompare::FolderEntry>() << equal << leftOnly,
        &error);
    if (!require(saved, "folder report should save atomically")) {
        return 1;
    }

    QFile file(path);
    if (!require(file.open(QIODevice::ReadOnly), "saved report should be readable")) {
        return 1;
    }
    const QByteArray data = file.readAll();
    int failures = 0;
    failures += !require(data.startsWith(QByteArray("\xEF\xBB\xBF", 3)),
                         "folder report should contain a UTF-8 BOM");
    const QString content = QString::fromUtf8(data.constData() + 3, data.size() - 3);
    QString normalizedContent = content;
    normalizedContent.remove(QLatin1Char('\r'));
    failures += !require(content.contains(QString::fromUtf8("左侧根目录"))
                         && content.contains(QString::fromUtf8("C:/左根目录")),
                         "folder report should include both roots and Unicode text");
    failures += !require(content.contains(QString::fromUtf8("\"子目录/a,b\"\"c.bin\"")),
                         "CSV commas and quotes should be escaped");
    failures += !require(content.contains(QString::fromUtf8("仅左侧"))
                         && normalizedContent.contains(QString::fromUtf8("第一行\n第二行")),
                         "status and quoted multiline detail should be exported");
    failures += !require(content.contains(QStringLiteral("2023-11-14T22:13:20.000Z"))
                         && content.contains(QStringLiteral("2023-11-14T22:13:21.000Z")),
                         "folder report should preserve both UTC modification timestamps");

    const QString invalidPath = directory.filePath(QStringLiteral("missing/report.csv"));
    failures += !require(!foldercompare::saveFolderReportCsv(
                             invalidPath,
                             QString(),
                             QString(),
                             QVector<foldercompare::FolderEntry>(),
                             &error)
                         && !error.isEmpty(),
                         "unwritable report path should return a diagnostic");

    // HTML report export & XSS escaping verification (F2a-2).
    foldercompare::FolderEntry xssEntry;
    xssEntry.relativePath = QString::fromUtf8("目录/<script>alert(1)</script>&\"'.txt");
    xssEntry.leftPath = QStringLiteral("C:/left/xss.txt");
    xssEntry.rightPath = QStringLiteral("D:/right/xss.txt");
    xssEntry.leftSize = 2048;
    xssEntry.rightSize = 4096;
    xssEntry.status = foldercompare::Different;
    xssEntry.detail = QString::fromUtf8("内容<不同>&\"");
    const QString htmlPath = directory.filePath(QStringLiteral("folder-report.html"));
    failures += !require(foldercompare::saveFolderReportHtml(
                             htmlPath,
                             QString::fromUtf8("C:/左<根>"),
                             QString::fromUtf8("D:/右&根"),
                             QVector<foldercompare::FolderEntry>() << equal << leftOnly << xssEntry,
                             &error),
                         "HTML folder report should save atomically");
    QFile htmlFile(htmlPath);
    failures += !require(htmlFile.open(QIODevice::ReadOnly),
                         "saved HTML report should be readable");
    const QString html = QString::fromUtf8(htmlFile.readAll());
    failures += !require(html.startsWith(QStringLiteral("<!DOCTYPE html>"))
                         && html.contains(QString::fromUtf8("Compare 文件夹比较报告"))
                         && html.contains(QStringLiteral("&lt;script&gt;alert(1)&lt;/script&gt;&amp;&quot;&#39;.txt"))
                         && !html.contains(QStringLiteral("<script>alert(1)</script>"))
                         && html.contains(QString::fromUtf8("C:/左&lt;根&gt;"))
                         && html.contains(QString::fromUtf8("D:/右&amp;根"))
                         && html.contains(QStringLiteral("2.00 KiB"))
                         && html.contains(QString::fromUtf8("仅左侧"))
                         && html.contains(QStringLiteral("themeToggleBtn"))
                         && html.contains(QStringLiteral("collapseEqBtn"))
                         && html.contains(QStringLiteral("searchInput"))
                         && html.contains(QStringLiteral("diffMinimap"))
                         && html.contains(QStringLiteral("copyVisibleBtn"))
                         && html.contains(QStringLiteral("data-copy-row")),
                         "HTML folder report 2.0 should escape special chars and include interactive controls");
    failures += !require(!foldercompare::saveFolderReportHtml(
                             directory.filePath(QStringLiteral("missing/report.html")),
                             QString(),
                             QString(),
                             QVector<foldercompare::FolderEntry>(),
                             &error)
                         && error.contains(QString::fromUtf8("无法写入文件夹 HTML 报告")),
                         "unwritable HTML report path should return Chinese diagnostic");

    if (failures == 0) {
        std::cout << "All folder report tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
