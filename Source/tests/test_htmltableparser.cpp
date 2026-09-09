#include "htmltableparser.h"
#include "tablecomparer.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class HtmlTableParserTests : public QObject {
    Q_OBJECT

private slots:
    void recognizesHtmlPaths();
    void convertsSingleTableForExistingComparer();
    void rejectsUnsupportedTableShapes();
};

namespace {

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

}

void HtmlTableParserTests::recognizesHtmlPaths()
{
    QVERIFY(htmltable::isHtmlPath(QStringLiteral("report.html")));
    QVERIFY(htmltable::isHtmlPath(QStringLiteral("REPORT.HTM")));
    QVERIFY(!htmltable::isHtmlPath(QStringLiteral("report.csv")));
}

void HtmlTableParserTests::convertsSingleTableForExistingComparer()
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

void HtmlTableParserTests::rejectsUnsupportedTableShapes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString inputPath = directory.filePath(QStringLiteral("input.html"));
    const QString outputPath = directory.filePath(QStringLiteral("output.tsv"));
    QString error;

    QVERIFY(writeFile(inputPath,
                      "<table><tr><td>A</td></tr></table>"
                      "<table><tr><td>B</td></tr></table>"));
    QVERIFY(!htmltable::convertToTabSeparated(inputPath, outputPath, false, &error));
    QVERIFY(error.contains(QStringLiteral("多个表格")));

    QVERIFY(writeFile(inputPath,
                      "<table><tr><td rowspan='2'>A</td><td>B</td></tr>"
                      "<tr><td>C</td></tr></table>"));
    QVERIFY(!htmltable::convertToTabSeparated(inputPath, outputPath, false, &error));
    QVERIFY(error.contains(QStringLiteral("合并单元格")));
}

QTEST_APPLESS_MAIN(HtmlTableParserTests)

#include "test_htmltableparser.moc"
