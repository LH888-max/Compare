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
    QVERIFY(!topLeftOpts.expandMerged);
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
    // v6.6.0-1: Complex HTML with large <style>, <script>, base64 <img> data URIs, and nested tables
    {
        QByteArray bigImg(80000, 'A');
        QByteArray complexHtml = "<!DOCTYPE html><html><head>"
            "<style>:root{--border-single:1px solid #000;} table{width:402.6pt;}</style>"
            "<script>var s = '<table><tr><td>fake</td></tr></table>';</script>"
            "</head><body>"
            "<img src=\"data:image/png;base64," + bigImg + "\">"
            "<!-- <table><tr><td>comment</td></tr></table> -->"
            "<table><tr><th>项目</th><th>金额</th></tr>"
            "<tr><td>主项&amp;测试</td><td>&yen;100</td></tr></table>"
            "</body></html>";
        QVERIFY(writeFile(inputPath, complexHtml));
        const QStringList complexNames = htmltable::tableNames(inputPath, &error);
        QCOMPARE(complexNames.size(), 1);
        QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, true, &error),
                 qPrintable(error));
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString out = QString::fromUtf8(f.readAll());
        QVERIFY(out.contains(QStringLiteral("主项&测试")));
        QVERIFY(out.contains(QStringLiteral("¥100")));
        QVERIFY(!out.contains(QStringLiteral("fake")));
    }

    // Adversarial audit regression: self-closing <td/> must not hang, and 4096x4096 span bomb must not OOM
    {
        const QByteArray selfCloseHtml =
            "<html><body><table><tr><th colspan=\"2\"/><th>Col3</th></tr>"
            "<tr><td/><td>B</td><td>C</td></tr></table></body></html>";
        QVERIFY(writeFile(inputPath, selfCloseHtml));
        QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, true, &error),
                 qPrintable(error));
        const QByteArray bombHtml =
            "<html><body><table><tr><td rowspan=\"4096\" colspan=\"4096\">boom</td></tr></table></body></html>";
        QVERIFY(writeFile(inputPath, bombHtml));
        QString bombErr;
        QVERIFY(!htmltable::convertToTabSeparated(inputPath, outputPath, true, &bombErr));
        QVERIFY(!bombErr.isEmpty());
    }

    // v7.7.1 P1-1B: lexbor HTML5 implicit closing tags & extended HTML5 named entities
    {
        const QByteArray implicitHtml =
            "<!DOCTYPE html><table><thead><tr><th>Item<th>Price"
            "<tbody><tr><td>Caf&eacute; &mdash; Pro<td>&euro;49&copy;"
            "<tr><td>Tea<td>&pound;12</table>";
        QVERIFY(writeFile(inputPath, implicitHtml));
        QVERIFY2(htmltable::convertToTabSeparated(inputPath, outputPath, true, &error),
                 qPrintable(error));
        QFile f(outputPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString out = QString::fromUtf8(f.readAll());
        QVERIFY(out.contains(QString::fromUtf8("Café — Pro")));
        QVERIFY(out.contains(QString::fromUtf8("€49©")));
        QVERIFY(out.contains(QString::fromUtf8("£12")));
    }
}

QTEST_APPLESS_MAIN(HtmlTests)

#include "test_htmltableparser.moc"
