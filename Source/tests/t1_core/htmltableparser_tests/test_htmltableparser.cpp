#include "htmltableparser.h"
#include "tablecomparer.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTextCodec>
#include <QtTest>

class HtmlTests : public QObject {
    Q_OBJECT

private slots:
    void recognizesHtmlPaths();
    void singleTable();
    void rejectShapes();
};

namespace {

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

}

void HtmlTests::recognizesHtmlPaths()
{
    QVERIFY(htmltable::isHtmlPath(QStringLiteral("report.html")));
    QVERIFY(htmltable::isHtmlPath(QStringLiteral("REPORT.HTM")));
    QVERIFY(!htmltable::isHtmlPath(QStringLiteral("report.csv")));
}

void HtmlTests::singleTable()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.html"));
    const QString rightPath = directory.filePath(QStringLiteral("right.html"));
    const QString leftTsv = directory.filePath(QStringLiteral("left.tsv"));
    const QString rightTsv = directory.filePath(QStringLiteral("right.tsv"));
    const QByteArray leftHtml =
        "<html><body><table><tr><th>Name</th><th>Value</th></tr>"
        "<tr><td>A</td><td>1</td></tr>"
        "<tr><td>B</td><td>two<br>lines</td></tr></table></body></html>";
    const QByteArray rightHtml =
        "<html><body><table><tr><th>Name</th><th>Value</th></tr>"
        "<tr><td>A</td><td>1</td></tr>"
        "<tr><td>B</td><td>changed</td></tr></table></body></html>";
    QVERIFY(writeFile(leftPath, leftHtml));
    QVERIFY(writeFile(rightPath, rightHtml));

    QString error;
    QVERIFY2(htmltable::convertToTabSeparated(leftPath, leftTsv, true, &error),
             qPrintable(error));
    QVERIFY2(htmltable::convertToTabSeparated(rightPath, rightTsv, true, &error),
             qPrintable(error));

    tablecompare::TableCompareOptions options;
    options.delimiter = '\t';
    options.hasHeader = true;
    const tablecompare::TableCompareResult result = tablecompare::compareTables(
        leftTsv, rightTsv, options);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(!result.equal);
    QCOMPARE(result.headerA, QStringList() << QStringLiteral("Name")
                                           << QStringLiteral("Value"));
    QCOMPARE(result.differences.size(), 1);
    QVERIFY(result.differences.first().previewA.contains(QStringLiteral("two")));
    QCOMPARE(result.differences.first().previewB, QStringLiteral("B | changed"));
}

void HtmlTests::rejectShapes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString inputPath = directory.filePath(QStringLiteral("input.html"));
    const QString outputPath = directory.filePath(QStringLiteral("output.tsv"));
    QString error;

    // Multi-table selection + out-of-range diagnostic
    QVERIFY(writeFile(inputPath,
                      "<table><tr><td>A</td></tr></table>"
                      "<table><tr><td>B</td><td>2</td></tr></table>"));
    const QStringList names = htmltable::tableNames(inputPath, &error);
    QCOMPARE(names.size(), 2);
    htmltable::ParseOptions secondTable;
    secondTable.tableIndex = 1;
    QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, false, &error, secondTable),
             qPrintable(error));
    {
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll().trimmed(), QByteArray("B\t2"));
    }
    htmltable::ParseOptions badIndex;
    badIndex.tableIndex = 5;
    QVERIFY(!htmltable::convertToTabSeparated(inputPath, outputPath, false, &error, badIndex));
    QVERIFY(error.contains(QStringLiteral("序号超出范围")));

    // Merged cells (rowspan / colspan): expand and top-left modes
    QVERIFY(writeFile(inputPath,
                      "<table><tr><td rowspan='2'>A</td><td>B</td></tr>"
                      "<tr><td>C</td></tr></table>"));
    htmltable::ParseOptions expandOpts;
    expandOpts.expandMerged = true;
    QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, false, &error, expandOpts),
             qPrintable(error));
    {
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("A\tB\nA\tC"));
    }
    htmltable::ParseOptions topLeftOpts;
    topLeftOpts.expandMerged = false;
    QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, false, &error, topLeftOpts),
             qPrintable(error));
    {
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("A\tB\n\tC"));
    }

    // GB18030 Chinese HTML table fallback
    QTextCodec* gb = QTextCodec::codecForName("GB18030");
    QVERIFY(gb != nullptr);
    const QByteArray gbHtml = gb->fromUnicode(
        QStringLiteral("<html><body><table><tr><th>名称</th><th>数量</th></tr>"
                       "<tr><td>中文测试</td><td>42</td></tr></table></body></html>"));
    QVERIFY(writeFile(inputPath, gbHtml));
    QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, true, &error),
             qPrintable(error));
    {
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString textOut = QString::fromUtf8(f.readAll());
        QVERIFY(textOut.contains(QStringLiteral("中文测试")));
    }
}

QTEST_APPLESS_MAIN(HtmlTests)

#include "test_htmltableparser.moc"
