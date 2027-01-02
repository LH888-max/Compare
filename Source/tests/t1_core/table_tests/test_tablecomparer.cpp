#include "tablecomparer.h"
#include "tablefixedwidth.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <chrono>
#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

bool writeLargeKeyedFile(const QString& path,
                         int recordCount,
                         int payloadBytes,
                         bool descending)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || file.write("id,payload\n") != 11) {
        return false;
    }
    const QByteArray payload(payloadBytes, 'x');
    for (int i = 0; i < recordCount; ++i) {
        const int id = descending ? recordCount - i : i + 1;
        const QByteArray prefix = QByteArray::number(id) + ',';
        if (file.write(prefix) != prefix.size()
            || file.write(payload) != payload.size()
            || file.write("\n", 1) != 1) {
            return false;
        }
    }
    return file.flush();
}

tablecompare::TableCompareOptions noHeaderOptions()
{
    tablecompare::TableCompareOptions options;
    options.hasHeader = false;
    return options;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.csv"));
    const QString rightPath = directory.filePath(QStringLiteral("right.csv"));
    int failures = 0;

    failures += !require(writeFile(leftPath, QByteArray())
                         && writeFile(rightPath, QByteArray()),
                         "empty fixtures should be written");
    tablecompare::TableCompareResult result = tablecompare::compareTables(
        leftPath, rightPath, noHeaderOptions());
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "empty headerless tables should compare equal");

    const QByteArray bom = QByteArray::fromHex("efbbbf");
    for (const char delimiter : {',', '\t'}) {
        tablecompare::TableCompareOptions signedOptions;
        signedOptions.delimiter = delimiter;
        const QByteArray header = QByteArray("\"id") + delimiter + "part\"" + delimiter + "name\r\n";
        const QByteArray rows = header + "1" + delimiter + "Alpha\r\n";
        failures += !require(writeFile(leftPath, bom + rows) && writeFile(rightPath, rows),
                             "signed and unsigned table fixtures should be written");
        result = tablecompare::compareTables(leftPath, rightPath, signedOptions);
        failures += !require(result.ok && result.equal, "BOM must precede quoted CSV and TSV headers");
        failures += !require(writeFile(rightPath, header + "1" + delimiter + bom + "Alpha\r\n"),
                             "interior signature fixture should be written");
        result = tablecompare::compareTables(leftPath, rightPath, signedOptions);
        failures += !require(result.ok && result.differences.size() == 1
                             && result.differences.first().offsetA == quint64(header.size() + 3)
                             && result.differences.first().offsetB == quint64(header.size()),
                             "only the initial signature is ignored and offsets include its bytes");
        signedOptions.ignoreCase = true;
        signedOptions.ignoreWhitespace = true;
        result = tablecompare::compareTables(leftPath, rightPath, signedOptions);
        failures += !require(result.ok && !result.equal,
                             "case and whitespace normalization must preserve an interior U+FEFF");
    }

    const QByteArray quoted = "id,text,tail\r\n1,\"a,b\",\r\n2,\"line 1\nline \"\"2\"\"\",x\r\n";
    failures += !require(writeFile(leftPath, quoted) && writeFile(rightPath, quoted),
                         "quoted CSV fixtures should be written");
    QVector<tablecompare::TableProgress> progress;
    result = tablecompare::compareTables(
        leftPath,
        rightPath,
        tablecompare::TableCompareOptions(),
        tablecompare::CancelCallback(),
        [&progress](const tablecompare::TableProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal,
                         "quoted commas, escaped quotes, multiline fields and trailing delimiters should parse");
    failures += !require(!progress.isEmpty()
                         && progress.last().bytesReadA == progress.last().sizeA
                         && progress.last().bytesReadB == progress.last().sizeB,
                         "complete table comparison should reach both file sizes");

    failures += !require(writeFile(leftPath, QByteArray("id,name,value\n1,A,10\n2,B,20\n3,C,30\n"))
                         && writeFile(rightPath, QByteArray("id,name,value\n1,A,10\n3,C,30\n")),
                         "left insertion fixtures should be written");
    tablecompare::TableCompareOptions keyed;
    keyed.keyColumn = 0;
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::LeftOnly
                         && result.differences.first().rowA == 3
                         && result.differences.first().offsetA == 21,
                         "left-only keyed row should resynchronize with exact row and offset");

    failures += !require(writeFile(leftPath, QByteArray("id,name,value\n1,A,10\n3,C,30\n"))
                         && writeFile(rightPath, QByteArray("id,name,value\n1,A,10\n2,B,20\n3,C,30\n")),
                         "right insertion fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::RightOnly
                         && result.differences.first().rowB == 3
                         && result.differences.first().offsetB == 21,
                         "right-only keyed row should resynchronize with exact row and offset");

    failures += !require(writeFile(leftPath, QByteArray("tenant,id,value\nA,1,left\nA,2,same\n"))
                         && writeFile(rightPath, QByteArray("tenant,id,value\nA,2,same\n")),
                         "multi-key insertion fixtures should be written");
    tablecompare::TableCompareOptions multiKeyOptions;
    multiKeyOptions.keyColumn = 0;
    multiKeyOptions.keyColumns.append(1);
    result = tablecompare::compareTables(leftPath, rightPath, multiKeyOptions);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::LeftOnly
                         && result.differences.first().rowA == 2
                         && result.keyText(result.differences.first()) == QStringLiteral("A | 1"),
                         "multiple key columns should disambiguate repeated primary keys and resynchronize");

    failures += !require(writeFile(leftPath, QByteArray("id,name,value\n1,A,10\n"))
                         && writeFile(rightPath, QByteArray("id,name,value\n1,B,11\n")),
                         "modified row fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::Modified
                         && result.differences.first().changedColumns == (QVector<int>() << 1 << 2)
                         && result.differences.first().fieldCountA == 3
                         && result.differences.first().fieldCountB == 3
                         && result.differences.first().previewColumns()
                                == (QVector<int>() << 0 << 1 << 2)
                         && result.fieldPreviewText(result.differences.first(), 0, false) == QStringLiteral("1")
                         && result.fieldPreviewText(result.differences.first(), 1, false) == QStringLiteral("A")
                         && result.fieldPreviewText(result.differences.first(), 2, false) == QStringLiteral("10")
                         && result.fieldPreviewText(result.differences.first(), 0, true) == QStringLiteral("1")
                         && result.fieldPreviewText(result.differences.first(), 1, true) == QStringLiteral("B")
                         && result.fieldPreviewText(result.differences.first(), 2, true) == QStringLiteral("11"),
                         "modified keyed row should retain bounded previews for exact changed fields");

    const QByteArray longLeft(100, 'a');
    const QByteArray longRight(100, 'b');
    failures += !require(writeFile(leftPath,
                                   QByteArray("id,c1,c2,c3,c4,c5,c6,c7,c8,c9\n1,")
                                       + longLeft + ",a2,a3,a4,a5,a6,a7,a8,a9\n")
                         && writeFile(rightPath,
                                      QByteArray("id,c1,c2,c3,c4,c5,c6,c7,c8,c9\n1,")
                                          + longRight + ",b2,b3,b4,b5,b6,b7,b8,b9\n"),
                         "bounded field preview fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().previewColumns().size() == 8
                         && result.fieldPreviewText(result.differences.first(), 1, false)
                                == QString(96, QLatin1Char('a')) + QChar(0x2026),
                         "field previews should retain at most eight columns and 96 characters per value");

    failures += !require(writeFile(leftPath, QByteArray("id,name,value\n1,A,10\n"))
                         && writeFile(rightPath, QByteArray("id,name,value\n1,A\n")),
                         "missing field fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().fieldCountA == 3
                         && result.differences.first().fieldCountB == 2
                         && result.fieldPreviewText(result.differences.first(), 2, true).isEmpty(),
                         "field previews should preserve the missing-side boundary");

    failures += !require(writeFile(leftPath, QByteArray("id,name\n1,  Alpha   BETA \n"))
                         && writeFile(rightPath, QByteArray("ID,NAME\n1,alpha beta\n")),
                         "normalization fixtures should be written");
    keyed.ignoreWhitespace = true;
    keyed.ignoreCase = true;
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.equal,
                         "ignore whitespace and case should normalize headers and fields");

    failures += !require(writeFile(leftPath, QByteArray("id,value,updated,note\n1,10.00,2026-08-07T01:00:00Z,left\n"))
                         && writeFile(rightPath, QByteArray("id,value,updated,note\n1,10.05,2026-08-07T01:00:30Z,right\n")),
                         "tolerance and ignored-column fixtures should be written");
    tablecompare::TableCompareOptions toleranceOptions;
    toleranceOptions.keyColumn = 0;
    toleranceOptions.numericTolerance = 0.1;
    toleranceOptions.dateTimeToleranceSeconds = 60;
    toleranceOptions.ignoredColumns.insert(3);
    result = tablecompare::compareTables(leftPath, rightPath, toleranceOptions);
    failures += !require(result.ok && result.equal,
                         "numeric/date tolerances and ignored columns should suppress unimportant differences");
    toleranceOptions.numericTolerance = 0.01;
    result = tablecompare::compareTables(leftPath, rightPath, toleranceOptions);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().changedColumns == (QVector<int>() << 1),
                         "a value outside numeric tolerance should report only its canonical column");

    failures += !require(writeFile(leftPath, QByteArray("1,value\na,10.00\n"))
                         && writeFile(rightPath, QByteArray("1.05,value\na,10.05\n")),
                         "numeric-looking header fixtures should be written");
    toleranceOptions.ignoredColumns.clear();
    toleranceOptions.keyColumn = -1;
    toleranceOptions.numericTolerance = 0.1;
    result = tablecompare::compareTables(leftPath, rightPath, toleranceOptions);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::HeaderDifferent,
                         "numeric tolerance must apply to data fields but never to header names");

    failures += !require(writeFile(leftPath, QByteArray("id,name,value\n1,alpha,10\n"))
                         && writeFile(rightPath, QByteArray("value,id,name\n10,1,alpha\n")),
                         "reordered header fixtures should be written");
    tablecompare::TableCompareOptions alignedOptions;
    alignedOptions.keyColumn = 0;
    alignedOptions.alignColumnsByHeader = true;
    result = tablecompare::compareTables(leftPath, rightPath, alignedOptions);
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "header-name alignment should compare reordered columns using canonical key indices");

    failures += !require(writeFile(leftPath, QByteArray("id,id,value\n1,1,10\n"))
                         && writeFile(rightPath, QByteArray("id,value,id\n1,10,1\n")),
                         "duplicate header fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, alignedOptions);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "ambiguous duplicate headers should be rejected when aligning columns");

    failures += !require(writeFile(leftPath, QByteArray("a,b\n1,left\n"))
                         && writeFile(rightPath, QByteArray("a,b\n1,right\n")),
                         "row-order fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::Modified
                         && result.differences.first().rowA == 2
                         && result.differences.first().rowB == 2,
                         "row-order mode should compare corresponding records");

    failures += !require(writeFile(leftPath, QByteArray("a,b\n1,2\n"))
                         && writeFile(rightPath, QByteArray("a,b\n1,2\n")),
                         "missing key fixtures should be written");
    keyed = tablecompare::TableCompareOptions();
    keyed.keyColumn = 2;
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "key column outside the header should be rejected");

    failures += !require(writeFile(leftPath, QByteArray("id,v\n1,a\n2,b\n3,c\n4,d\n"))
                         && writeFile(rightPath, QByteArray("id,v\n5,e\n6,f\n7,g\n8,h\n")),
                         "difference limit fixtures should be written");
    keyed.keyColumn = 0;
    keyed.lookaheadRecords = 4;
    keyed.maxDifferences = 2;
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound == 2
                         && result.differences.size() == 2,
                         "resynchronization must stop exactly at the difference limit");

    keyed.stopAfterMaxDifferences = false;
    result = tablecompare::compareTables(leftPath, rightPath, keyed);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound > 2
                         && result.differences.size() == 2
                         && result.progress.bytesReadA == 21
                         && result.progress.bytesReadB == 21,
                         "automatic mode should scan all table records while retaining bounded differences");
    keyed.stopAfterMaxDifferences = true;

    failures += !require(writeFile(leftPath, QByteArray("id,value\n3,c\n1,a\n2,b\n"))
                         && writeFile(rightPath, QByteArray("id,value\n1,a\n2,b\n3,c\n")),
                         "unordered external-sort fixtures should be written");
    tablecompare::TableCompareOptions sortedOptions;
    sortedOptions.keyColumn = 0;
    sortedOptions.lookaheadRecords = 1;
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && !result.equal && !result.differences.isEmpty(),
                         "unordered tables should retain existing ordered behavior when sorting is disabled");
    sortedOptions.sortByKeyColumns = true;
    sortedOptions.sortMemoryBytes = 1024ll * 1024ll;
    sortedOptions.sortTemporaryDirectory = directory.path();
    progress.clear();
    result = tablecompare::compareTables(
        leftPath,
        rightPath,
        sortedOptions,
        tablecompare::CancelCallback(),
        [&progress](const tablecompare::TableProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "external sorting should make equal unordered keyed tables compare equal");
    failures += !require(!progress.isEmpty()
                         && progress.last().bytesReadA == progress.last().sizeA
                         && progress.last().bytesReadB == progress.last().sizeB,
                         "external sorting should report both source files fully read");
    bool reportedSorting = false;
    bool reportedSortedComparison = false;
    for (int i = 0; i < progress.size(); ++i) {
        reportedSorting = reportedSorting
            || progress.at(i).phase == tablecompare::SortingRuns;
        reportedSortedComparison = reportedSortedComparison
            || progress.at(i).phase == tablecompare::ComparingSortedRecords;
    }
    failures += !require(reportedSorting && reportedSortedComparison,
                         "external sorting should report sorting and comparison phases");
    failures += !require(
        QDir(directory.path()).entryList(
            QStringList() << QStringLiteral("Compare_table_sort_*"),
            QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(),
        "external sorting should remove its temporary directory after comparison");

    failures += !require(writeFile(leftPath, QByteArray("tenant,id,value\nB,2,b2\nA,2,a2\nA,1,a1\n"))
                         && writeFile(rightPath, QByteArray("tenant,id,value\nA,1,a1\nB,2,b2\nA,2,a2\n")),
                         "unordered multi-key sort fixtures should be written");
    tablecompare::TableCompareOptions sortedMultiKey;
    sortedMultiKey.keyColumn = 0;
    sortedMultiKey.keyColumns.append(1);
    sortedMultiKey.sortByKeyColumns = true;
    sortedMultiKey.sortMemoryBytes = 1024ll * 1024ll;
    result = tablecompare::compareTables(leftPath, rightPath, sortedMultiKey);
    failures += !require(result.ok && result.equal,
                         "external sorting should use the complete composite key");

    failures += !require(writeFile(leftPath, QByteArray("id,value\n3,same\n1,left\n2,left-only\n"))
                         && writeFile(rightPath, QByteArray("id,value\n4,right-only\n1,right\n3,same\n")),
                         "sorted difference fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.differences.size() == 3
                         && result.differences.at(0).kind == tablecompare::Modified
                         && result.keyText(result.differences.at(0)) == QStringLiteral("1")
                         && result.differences.at(1).kind == tablecompare::LeftOnly
                         && result.keyText(result.differences.at(1)) == QStringLiteral("2")
                         && result.differences.at(2).kind == tablecompare::RightOnly
                         && result.keyText(result.differences.at(2)) == QStringLiteral("4"),
                         "external sorting should report modified and one-sided rows in key order");

    failures += !require(writeFile(leftPath, QByteArray("id,value\n2,same\n1,first-left\n1,second-left\n"))
                         && writeFile(rightPath, QByteArray("id,value\n1,first-right\n2,same\n1,second-right\n")),
                         "duplicate-key stability fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.differences.size() == 2
                         && result.differences.at(0).kind == tablecompare::Modified
                         && result.differences.at(0).rowA == 3
                         && result.differences.at(0).rowB == 2
                         && result.differences.at(1).kind == tablecompare::Modified
                         && result.differences.at(1).rowA == 4
                         && result.differences.at(1).rowB == 4,
                         "duplicate keys should retain original row order within each table");

    failures += !require(writeFile(leftPath, QByteArray("id,value\n3,c\n2,b\n1,a\n"))
                         && writeFile(rightPath, QByteArray("id,value\n6,f\n5,e\n4,d\n")),
                         "external-sort difference-limit fixtures should be written");
    sortedOptions.maxDifferences = 2;
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound == 2
                         && result.differences.size() == 2,
                         "external sorting should stop exactly at the configured difference limit");
    sortedOptions.stopAfterMaxDifferences = false;
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound > 2
                         && result.differences.size() == 2,
                         "automatic mode should finish sorted comparison with bounded retained differences");
    sortedOptions.stopAfterMaxDifferences = true;
    sortedOptions.maxDifferences = 10000;

    failures += !require(writeFile(leftPath, QByteArray("id,value\n"))
                         && writeFile(rightPath, QByteArray("id,value\n")),
                         "header-only external-sort fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "header-only tables should compare equal with external sorting");
    tablecompare::TableCompareOptions sortedEmpty = noHeaderOptions();
    sortedEmpty.keyColumn = 0;
    sortedEmpty.sortByKeyColumns = true;
    sortedEmpty.sortMemoryBytes = 1024ll * 1024ll;
    failures += !require(writeFile(leftPath, QByteArray()) && writeFile(rightPath, QByteArray()),
                         "empty external-sort fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedEmpty);
    failures += !require(result.ok && result.equal,
                         "empty headerless tables should compare equal with external sorting");
    failures += !require(writeFile(rightPath, QByteArray("1,right\n")),
                         "one-sided empty external-sort fixture should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedEmpty);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == tablecompare::RightOnly,
                         "external sorting should report records when only one table is empty");

    tablecompare::TableCompareOptions invalidSort = sortedOptions;
    invalidSort.sortTemporaryDirectory = directory.filePath(QStringLiteral("missing-sort-root"));
    result = tablecompare::compareTables(leftPath, rightPath, invalidSort);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "external sorting should reject a missing temporary directory");
    invalidSort = tablecompare::TableCompareOptions();
    invalidSort.sortByKeyColumns = true;
    result = tablecompare::compareTables(leftPath, rightPath, invalidSort);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "external sorting should require at least one key column");

    failures += !require(writeLargeKeyedFile(leftPath, 4, 350 * 1024, false)
                         && writeLargeKeyedFile(rightPath, 4, 350 * 1024, true),
                         "external-sort cancellation fixtures should be written");
    bool sourcesFullyRead = false;
    result = tablecompare::compareTables(
        leftPath,
        rightPath,
        sortedOptions,
        [&sourcesFullyRead]() { return sourcesFullyRead; },
        [&sourcesFullyRead](const tablecompare::TableProgress& value) {
            sourcesFullyRead = value.bytesReadA == value.sizeA
                && value.bytesReadB == value.sizeB;
        });
    failures += !require(result.canceled && !result.ok && sourcesFullyRead,
                         "cancellation should interrupt external-run merging after source indexing");

    failures += !require(writeLargeKeyedFile(leftPath, 34, 1048200, true)
                         && writeLargeKeyedFile(rightPath, 34, 1048200, false),
                         "multi-pass external-sort fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, sortedOptions);
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "external sorting should merge more than 32 bounded-memory runs across multiple passes");

    // v6.6.0-1: Lenient CSV quote parsing (unterminated quote at EOF & post-quote trailing chars)
    failures += !require(writeFile(leftPath, QByteArray("a,\"unterminated"))
                         && writeFile(rightPath, QByteArray("a,b\n")),
                         "unclosed quote fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath, noHeaderOptions());
    failures += !require(result.ok && !result.equal && result.differences.size() == 1
                             && result.previewText(result.differences.first(), false).contains(QStringLiteral("unterminated")),
                         "unclosed quoted field at EOF should be parsed leniently");

    failures += !require(writeFile(leftPath, QByteArray("a,\"ok\"_MOD\n"))
                         && writeFile(rightPath, QByteArray("a,\"ok\"\n")),
                         "post-quote suffix fixture should be written");
    result = tablecompare::compareTables(leftPath, rightPath, noHeaderOptions());
    failures += !require(result.ok && !result.equal && result.differences.size() == 1
                             && result.previewText(result.differences.first(), false).contains(QStringLiteral("ok_MOD")),
                         "characters after closing quote should be preserved leniently");

    failures += !require(writeFile(leftPath, QByteArray("123456789\n"))
                         && writeFile(rightPath, QByteArray("123456789\n")),
                         "record limit fixtures should be written");
    tablecompare::TableCompareOptions limited = noHeaderOptions();
    limited.maxRecordBytes = 5;
    result = tablecompare::compareTables(leftPath, rightPath, limited);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "record size limit should reject oversized records");

    const QByteArray longRecord(256 * 1024, 'x');
    failures += !require(writeFile(leftPath, longRecord)
                         && writeFile(rightPath, longRecord),
                         "long cancellation fixtures should be written");
    int cancellationChecks = 0;
    result = tablecompare::compareTables(
        leftPath,
        rightPath,
        noHeaderOptions(),
        [&cancellationChecks]() { return ++cancellationChecks >= 3; });
    failures += !require(result.canceled && !result.ok
                         && result.progress.bytesReadA > 0
                         && result.progress.bytesReadA < static_cast<quint64>(longRecord.size()),
                         "cancellation should interrupt a long record before it is fully read");

    failures += !require(writeFile(leftPath, QByteArray("id,value\n1,a\n"))
                         && writeFile(rightPath, QByteArray("id,value\n1,a\n")),
                         "mutation fixtures should be written");
    bool mutated = false;
    result = tablecompare::compareTables(
        leftPath,
        rightPath,
        tablecompare::TableCompareOptions(),
        tablecompare::CancelCallback(),
        [&rightPath, &mutated](const tablecompare::TableProgress&) {
            if (!mutated) {
                QFile file(rightPath);
                mutated = file.open(QIODevice::Append) && file.write("2,b\n") == 4;
            }
        });
    failures += !require(mutated && !result.ok && !result.error.isEmpty(),
                         "file mutation during a complete scan should invalidate the result");

    result = tablecompare::compareTables(
        directory.filePath(QStringLiteral("missing.csv")), rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "missing table input should be rejected");
    tablecompare::TableCompareOptions invalid;
    invalid.delimiter = '"';
    result = tablecompare::compareTables(leftPath, rightPath, invalid);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "invalid table options should be rejected");
    invalid = tablecompare::TableCompareOptions();
    invalid.hasHeader = false;
    invalid.alignColumnsByHeader = true;
    result = tablecompare::compareTables(leftPath, rightPath, invalid);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "header alignment without a header should be rejected");
    invalid = tablecompare::TableCompareOptions();
    invalid.keyColumn = 0;
    invalid.keyColumns.append(0);
    result = tablecompare::compareTables(leftPath, rightPath, invalid);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "duplicate primary and additional key columns should be rejected");

    // Trailing space after closing quote tolerance + cross-delimiter + bounded equal rows
    failures += !require(writeFile(leftPath, QByteArray("id,name\n\"1\" ,\"Alice\" \n\"2\",\"Bob\"\n"))
                         && writeFile(rightPath, QByteArray("id\tname\n1\tAlice\n2\tChanged\n")),
                         "tolerant CSV and TSV fixtures should be written");
    tablecompare::TableCompareOptions crossOpts;
    crossOpts.delimiter = ',';
    crossOpts.delimiterB = '\t';
    crossOpts.maxEqualRows = 100;
    result = tablecompare::compareTables(leftPath, rightPath, crossOpts);
    failures += !require(result.ok && !result.equal
                             && result.differences.size() == 1
                             && result.equalRowsFound == 1
                             && result.equalRows.size() == 1
                             && result.equalRows.first().kind == tablecompare::Equal,
                         "trailing spaces after closing quote, cross-delimiter, and equal-row retention should work");

    // V5.4-2: GB18030 CSV vs UTF-8 CSV and UTF-16 LE TSV
    {
        const QByteArray gbCsv = textcodec::encodeText(
            QString::fromUtf8("编号,名称\n1,中文产品\n2,旧描述\n"),
            textcodec::Encoding::Gb18030, false, QByteArray("\n"));
        const QByteArray u8Csv = QString::fromUtf8("编号,名称\n1,中文产品\n2,新描述\n").toUtf8();
        failures += !require(writeFile(leftPath, gbCsv) && writeFile(rightPath, u8Csv),
                             "GB18030 vs UTF-8 CSV fixtures should be written");
        const auto gbRes = tablecompare::compareTables(leftPath, rightPath);
        failures += !require(gbRes.ok && !gbRes.equal && gbRes.differences.size() == 1
                                 && gbRes.previewText(gbRes.differences.first(), false).contains(QString::fromUtf8("旧描述"))
                                 && gbRes.previewText(gbRes.differences.first(), true).contains(QString::fromUtf8("新描述")),
                             "GB18030 CSV should decode Chinese cleanly when compared with UTF-8 CSV");

        const QByteArray u16Tsv = textcodec::encodeText(
            QString::fromUtf8("编号\t名称\r\n1\t中文产品\r\n"),
            textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
        const QByteArray u8Tsv = QString::fromUtf8("编号\t名称\n1\t中文产品\n").toUtf8();
        failures += !require(writeFile(leftPath, u16Tsv) && writeFile(rightPath, u8Tsv),
                             "UTF-16 LE TSV fixture should be written");
        tablecompare::TableCompareOptions tsvOpts;
        tsvOpts.delimiter = '\t';
        const auto u16Res = tablecompare::compareTables(leftPath, rightPath, tsvOpts);
        failures += !require(u16Res.ok && u16Res.equal,
                             "UTF-16 LE TSV and UTF-8 TSV with identical Chinese text should compare equal");
    }

    // V5.4-2: GB18030 CSV and UTF-16 LE TSV comparison with Chinese cells
    const QByteArray gbCsv = textcodec::encodeText(
        QString::fromUtf8("编号,名称\r\n1,中文产品\r\n2,旧描述\r\n"),
        textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
    const QByteArray utf8Csv = QString::fromUtf8("编号,名称\r\n1,中文产品\r\n2,新描述\r\n").toUtf8();
    failures += !require(writeFile(leftPath, gbCsv) && writeFile(rightPath, utf8Csv),
                         "GB18030 vs UTF-8 CSV fixtures should be written");
    result = tablecompare::compareTables(leftPath, rightPath);
    failures += !require(result.ok && !result.equal && result.differences.size() == 1
                         && result.previewText(result.differences.first(), false).contains(QString::fromUtf8("旧描述"))
                         && result.previewText(result.differences.first(), true).contains(QString::fromUtf8("新描述")),
                         "GB18030 CSV should compare cleanly against UTF-8 CSV without mojibake");

    const QByteArray u16Tsv = textcodec::encodeText(
        QString::fromUtf8("编号\t名称\r\n1\t中文产品\r\n2\t新描述\r\n"),
        textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
    failures += !require(writeFile(leftPath, u16Tsv) && writeFile(rightPath, utf8Csv),
                         "UTF-16 LE TSV vs UTF-8 CSV fixtures should be written");
    tablecompare::TableCompareOptions u16Cross;
    u16Cross.delimiter = '\t';
    u16Cross.delimiterB = ',';
    result = tablecompare::compareTables(leftPath, rightPath, u16Cross);
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "UTF-16 LE TSV should compare equal against equivalent UTF-8 CSV");

    // Fix-4 regression: GB18030 pipe-delimited table with Hanzi whose trail byte is 0x7C ('|')
    const QString pipeText = QString::fromUtf8("编号|名称\r\n1|伂倓\r\n");
    const QByteArray gbPipe = textcodec::encodeText(
        pipeText, textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
    failures += !require(writeFile(leftPath, gbPipe) && writeFile(rightPath, pipeText.toUtf8()),
                         "GB18030 pipe-delimited fixtures should be written");
    tablecompare::TableCompareOptions pipeOpts;
    pipeOpts.delimiter = '|';
    pipeOpts.delimiterB = '|';
    result = tablecompare::compareTables(leftPath, rightPath, pipeOpts);
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "GB18030 pipe-delimited file must not split inside multibyte Hanzi containing 0x7C");

    // V5.9-3: Cross-name column mapping, per-column type/tolerance rules, and atomic CSV cell writeback
    {
        const QString mapLeft = directory.filePath(QStringLiteral("map_left.csv"));
        const QString mapRight = directory.filePath(QStringLiteral("map_right.csv"));
        failures += !require(
            writeFile(mapLeft, QByteArray("id,price,code\n1,10.005,001\n2,20.000,002\n"))
                && writeFile(mapRight, QByteArray("code,amount,id\n001,10.000,1\n2,20.000,2\n")),
            "V5.9-3 mapping fixtures should be written");
        tablecompare::TableCompareOptions mapOpts;
        mapOpts.hasHeader = true;
        mapOpts.alignColumnsByHeader = true;
        mapOpts.keyColumn = 0;
        mapOpts.columnNameMapping.insert(QStringLiteral("price"), QStringLiteral("amount"));
        // Col 1 (price/amount): Number with tolerance 0.01; Col 2 (code): strict Text ("002" != "2")
        tablecompare::ColumnRule numRule;
        numRule.type = tablecompare::ColumnDataType::Number;
        numRule.numericTolerance = 0.01;
        tablecompare::ColumnRule textRule;
        textRule.type = tablecompare::ColumnDataType::Text;
        mapOpts.columnRules.insert(1, numRule);
        mapOpts.columnRules.insert(2, textRule);
        const auto mapRes = tablecompare::compareTables(mapLeft, mapRight, mapOpts);
        failures += !require(
            mapRes.ok && !mapRes.equal && mapRes.differences.size() == 1
                && mapRes.keyText(mapRes.differences.first()) == QStringLiteral("2")
                && mapRes.differences.first().changedColumns.contains(2),
            "V5.9-3 cross-name mapping + per-column Number tolerance + strict Text rule should match row 1 and flag row 2 code");

        // Atomic CSV cell writeback
        QString editErr;
        failures += !require(
            tablecompare::updateCsvCellAtomically(mapRight, ',', 3, 0, QStringLiteral("002"), &editErr),
            "updateCsvCellAtomically should update cell (row 3, col 0) atomically");
        const auto afterEdit = tablecompare::compareTables(mapLeft, mapRight, mapOpts);
        failures += !require(afterEdit.ok && afterEdit.equal,
                             "tables should compare equal after atomic CSV cell writeback");
    }

    // v6.1.0-3: Original-encoding (GB18030 / UTF-16LE) CSV writeback, >96-char non-truncating readCsvCell,
    // and unequal column count header alignment + rightColumnOrder mapping.
    {
        QTemporaryDir dir61;
        failures += !require(dir61.isValid(), "v6.1.0-3 table temp dir should be valid");

        // 1. GB18030 CSV round-trip writeback (must preserve GB18030 encoding and >96-char fields)
        const QString gbkPath = dir61.filePath(QStringLiteral("gbk.csv"));
        const QString longNote = QStringLiteral("中文长字段_") + QString(140, QLatin1Char('X')) + QStringLiteral("_尾部保留");
        const QString gbkCsv = QStringLiteral("编号,名称,备注\r\n1,甲,") + longNote + QStringLiteral("\r\n");
        QString writeErr;
        failures += !require(
            atomicwriter::writeTextWithEncoding(
                gbkPath, gbkCsv, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"), &writeErr),
            "GB18030 CSV fixture should be written");
        QString readFull;
        failures += !require(
            tablecompare::readCsvCell(gbkPath, ',', 2, 2, &readFull, &writeErr)
                && readFull == longNote && readFull.size() > 140,
            "readCsvCell should read full >96-char GB18030 cell without truncation");
        const QString updatedNote = longNote + QStringLiteral("_已编辑");
        failures += !require(
            tablecompare::updateCsvCellAtomically(gbkPath, ',', 2, 2, updatedNote, &writeErr),
            "updateCsvCellAtomically should preserve GB18030 encoding");
        atomicwriter::FileSnapshot afterSnap;
        QString verifyFull;
        failures += !require(
            atomicwriter::captureSnapshot(gbkPath, &afterSnap, &writeErr)
                && afterSnap.encoding == textcodec::Encoding::Gb18030
                && !afterSnap.hasBom
                && afterSnap.lineEnding == QByteArrayLiteral("\r\n")
                && tablecompare::readCsvCell(gbkPath, ',', 2, 2, &verifyFull, &writeErr)
                && verifyFull == updatedNote,
            "GB18030 CSV writeback should preserve encoding, CRLF, and full >96-char content");

        // 2. Unequal column count header alignment: Left=[id,name,price] vs Right=[id,price,name,extra]
        const QString eqLeft = dir61.filePath(QStringLiteral("u_left.csv"));
        const QString eqRight = dir61.filePath(QStringLiteral("u_right.csv"));
        failures += !require(
            writeFile(eqLeft, QByteArray("id,name,price\n1,Apple,10\n2,Banana,20\n"))
                && writeFile(eqRight, QByteArray("id,price,name,extra\n1,10,Apple,E1\n2,20,Banana,E2\n")),
            "unequal-column CSV fixtures should be written");
        tablecompare::TableCompareOptions eqOpts;
        eqOpts.hasHeader = true;
        eqOpts.alignColumnsByHeader = true;
        eqOpts.keyColumn = 0;
        const auto eqRes = tablecompare::compareTables(eqLeft, eqRight, eqOpts);
        failures += !require(
            eqRes.ok && eqRes.rightColumnOrder == QVector<int>({0, 2, 1, 3})
                && !eqRes.differences.isEmpty()
                && eqRes.differences.first().kind == tablecompare::HeaderDifferent,
            "unequal column counts should still align shared columns by header and expose rightColumnOrder");
        // Data rows should only flag col 3 (extra), NOT cols 1/2 (name/price).
        bool onlyExtraChanged = true;
        for (const auto& d : eqRes.differences) {
            if (d.kind == tablecompare::Modified && d.changedColumns != QVector<int>({3})) {
                onlyExtraChanged = false;
            }
        }
        failures += !require(onlyExtraChanged,
                             "aligned unequal-column rows should only report the extra column as changed");

        // v6.2.0-2: gridCellsA/B populated on both differences and equalRows, plus multi-cell snapshot-guarded CSV write
        const QString gridL = dir61.filePath(QStringLiteral("grid_l.csv"));
        const QString gridR = dir61.filePath(QStringLiteral("grid_r.csv"));
        failures += !require(
            writeFile(gridL, QByteArray("c0,c1,c2,c3,c4,c5\n1,a,b,mid1,mid2,old\n2,x,y,m3,m4,same\n"))
                && writeFile(gridR, QByteArray("c0,c1,c2,c3,c4,c5\n1,a,b,mid1,mid2,new\n2,x,y,m3,m4,same\n")),
            "grid cell fixtures should be written");
        tablecompare::TableCompareOptions gOpts;
        gOpts.hasHeader = true;
        gOpts.maxEqualRows = 100;
        const auto gRes = tablecompare::compareTables(gridL, gridR, gOpts);
        failures += !require(
            gRes.ok && gRes.differences.size() == 1 && gRes.equalRows.size() == 1
                && gRes.differences.first().cellCount(false) == 6
                && gRes.cellText(gRes.differences.first(), 3, false) == QStringLiteral("mid1")
                && gRes.cellText(gRes.differences.first(), 5, true) == QStringLiteral("new")
                && gRes.equalRows.first().cellCount(false) == 6
                && gRes.cellText(gRes.equalRows.first(), 3, false) == QStringLiteral("m3")
                && gRes.equalRows.first().cellsA.byteOffset == gRes.equalRows.first().cellsB.byteOffset,
            "compareTables should populate compact arena cells and deduplicate identical equal rows");

        atomicwriter::FileSnapshot staleSnap;
        failures += !require(atomicwriter::captureSnapshot(gbkPath, &staleSnap, &writeErr),
                             "captureSnapshot for GB18030 CSV should succeed");
        atomicwriter::FileSnapshot freshSnap;
        failures += !require(
            tablecompare::updateCsvCellsAtomically(
                gbkPath, ',', 2, {{1, QStringLiteral("乙")}, {2, QStringLiteral("批量更新")}},
                &writeErr, &staleSnap, &freshSnap)
                && freshSnap.valid,
            "updateCsvCellsAtomically should update multiple GB18030 cells with snapshot guard");
        QStringList rowCheck;
        failures += !require(
            tablecompare::readCsvRow(gbkPath, ',', 2, &rowCheck, &writeErr)
                && rowCheck.size() == 3 && rowCheck.at(1) == QStringLiteral("乙")
                && rowCheck.at(2) == QStringLiteral("批量更新"),
            "readCsvRow should return updated GB18030 row");
        QString staleCsvErr;
        failures += !require(
            !tablecompare::updateCsvCellAtomically(
                gbkPath, ',', 2, 1, QStringLiteral("应拦截"), &staleCsvErr, &staleSnap, nullptr)
                && staleCsvErr.contains(QStringLiteral("外部发生变化")),
            "updateCsvCellAtomically must reject stale FileSnapshot");
    }

    // v6.7.0-2: Advanced numeric/currency/percentage/multi-format date tolerance + formatted primary key sort
    {
        QTemporaryDir dir67;
        failures += !require(dir67.isValid(), "v6.7.0-2 table temp dir should be valid");
        const QString tolLeft = dir67.filePath(QStringLiteral("tol_left.csv"));
        const QString tolRight = dir67.filePath(QStringLiteral("tol_right.csv"));
        failures += !require(
            writeFile(tolLeft, QByteArray(
                "id,amount,rate,when\n"
                "\"2,000\",\"¥1,234.50\",12.5%,2026/01/05\n"
                "\"1,000\",$99.00,50%,2026年1月3日\n"))
                && writeFile(tolRight, QByteArray(
                    "id,amount,rate,when\n"
                    "1000,99.001,0.500,2026-01-03\n"
                    "2000,1234.502,0.125,2026-01-05\n")),
            "v6.7.0-2 tolerance fixtures should be written");
        tablecompare::TableCompareOptions tolOpts;
        tolOpts.hasHeader = true;
        tolOpts.keyColumn = 0;
        tolOpts.sortByKeyColumns = true;
        tolOpts.numericTolerance = 0.01;
        tolOpts.dateTimeToleranceSeconds = 60;
        const auto tolRes = tablecompare::compareTables(tolLeft, tolRight, tolOpts);
        failures += !require(
            tolRes.ok && tolRes.equal && tolRes.differences.isEmpty(),
            "v6.7.0-2 advanced tolerance should match formatted numbers/currency/percent/dates and sort keys consistently");

        // Auto delimiter detection (semicolon, tab, pipe, quoted comma, UTF-16LE TSV)
        const QString semiFile = dir67.filePath(QStringLiteral("semi.csv"));
        const QString tsvFile = dir67.filePath(QStringLiteral("tab.tsv"));
        const QString pipeFile = dir67.filePath(QStringLiteral("pipe.txt"));
        const QString quotedCommaFile = dir67.filePath(QStringLiteral("qcomma.csv"));
        const QString utf16TsvFile = dir67.filePath(QStringLiteral("u16.csv"));
        QByteArray u16Bytes("\xFF\xFE", 2);
        const QString u16Text = QStringLiteral("a\tb\tc\r\n1\t2\t3\r\n4\t5\t6\r\n");
        u16Bytes.append(reinterpret_cast<const char*>(u16Text.utf16()), u16Text.size() * 2);
        failures += !require(
            writeFile(semiFile, "a;b;c\n1;2;3\n4;5;6\n")
                && writeFile(tsvFile, "a,b\tc\n1,2\t3\n")
                && writeFile(pipeFile, "a|b|c\n1|2|3\n4|5|6\n")
                && writeFile(quotedCommaFile, "\"a;b\",c,d\n\"1;2\",3,4\n\"5;6\",7,8\n")
                && writeFile(utf16TsvFile, u16Bytes),
            "delimiter detection fixtures should be written");
        failures += !require(tablecompare::detectDelimiter(semiFile) == ';',
                             "detectDelimiter should recognize semicolon CSV");
        failures += !require(tablecompare::detectDelimiter(tsvFile) == '\t',
                             "detectDelimiter should recognize TSV by extension");
        failures += !require(tablecompare::detectDelimiter(pipeFile) == '|',
                             "detectDelimiter should recognize pipe-delimited files");
        failures += !require(tablecompare::detectDelimiter(quotedCommaFile) == ',',
                             "detectDelimiter should ignore semicolons inside quotes");
        failures += !require(tablecompare::detectDelimiter(utf16TsvFile) == '\t',
                             "detectDelimiter should recognize UTF-16LE tab-delimited files");
    }

    // v6.9.0-3: Fixed-width column splitting (explicit widths, auto-detect, Chinese UTF-8 safety)
    {
        QTemporaryDir dir69;
        failures += !require(dir69.isValid(), "v6.9.0-3 temp dir should be valid");
        const QString fwLeft = dir69.filePath(QStringLiteral("fw_left.txt"));
        const QString fwRight = dir69.filePath(QStringLiteral("fw_right.txt"));
        const QByteArray leftContent =
            "ID    Name        Amount    City\n"
            "001   Alice       1200.50   Beijing\n"
            "002   Bob         850.00    Shanghai\n"
            "003   张三        999.99    深圳\n";
        const QByteArray rightContent =
            "ID    Name        Amount    City\n"
            "001   Alice       1200.50   Beijing\n"
            "002   Bob         900.00    Shanghai\n"
            "003   张三        999.99    深圳\n";
        failures += !require(writeFile(fwLeft, leftContent) && writeFile(fwRight, rightContent),
                             "fixed-width fixtures should be written");

        QString fwErr;
        const QVector<int> parsed = tablecompare::parseFixedWidthsSpec(QStringLiteral("6, 12, 10, 12"), &fwErr);
        failures += !require(fwErr.isEmpty() && parsed == QVector<int>({6, 12, 10, 12}),
                             "parseFixedWidthsSpec should parse comma-separated widths");
        QString badErr;
        failures += !require(tablecompare::parseFixedWidthsSpec(QStringLiteral("6,abc"), &badErr).isEmpty()
                                 && !badErr.isEmpty(),
                             "parseFixedWidthsSpec should reject invalid tokens");

        // Auto-detect fixed widths
        const QVector<int> autoWidths = tablecompare::detectFixedWidthColumns(fwLeft);
        failures += !require(autoWidths.size() >= 3,
                             "detectFixedWidthColumns should identify whitespace-separated columns");

        tablecompare::TableCompareOptions fwOpts;
        fwOpts.delimiter = '\0';
        fwOpts.fixedColumnWidths = parsed;
        fwOpts.hasHeader = true;
        const tablecompare::TableCompareResult fwRes = tablecompare::compareTables(fwLeft, fwRight, fwOpts);
        failures += !require(fwRes.ok && !fwRes.equal && fwRes.differences.size() == 1
                                 && fwRes.headerA == QStringList({QStringLiteral("ID"), QStringLiteral("Name"),
                                                                  QStringLiteral("Amount"), QStringLiteral("City")})
                                 && fwRes.differences.at(0).changedColumns == QVector<int>({2}),
                             "fixed-width compareTables should detect single modified Amount column without breaking UTF-8 Chinese");

        // Auto-detect mode when delimiter == 0 and fixedColumnWidths is empty
        tablecompare::TableCompareOptions autoOpts;
        autoOpts.delimiter = '\0';
        autoOpts.hasHeader = true;
        const tablecompare::TableCompareResult autoRes = tablecompare::compareTables(fwLeft, fwRight, autoOpts);
        failures += !require(autoRes.ok && !autoRes.equal && autoRes.differences.size() == 1,
                             "auto fixed-width mode (delimiter==0) should detect columns and diff cleanly");
    }

    // Asymmetric-length table regression: short side at EOF must not trigger repeated
    // 4 MiB QFile::read allocations on every remaining row of the longer side.
    {
        QTemporaryDir asymDir;
        failures += !require(asymDir.isValid(), "asymmetric table temp dir should be valid");
        const QString longPath = asymDir.filePath(QStringLiteral("asym_long.tsv"));
        const QString shortPath = asymDir.filePath(QStringLiteral("asym_short.tsv"));
        QByteArray longData;
        longData.reserve(12001 * 48);
        QByteArray shortData;
        shortData.reserve(101 * 48);
        const QByteArray header = "id\tname\tstatus\tbytes\n";
        longData.append(header);
        shortData.append(header);
        for (int i = 1; i <= 12000; ++i) {
            const QByteArray row = QByteArray::number(i) + "\titem_" + QByteArray::number(i) + "\t200\t1024\n";
            longData.append(row);
            if (i <= 100) {
                shortData.append(row);
            }
        }
        failures += !require(writeFile(longPath, longData) && writeFile(shortPath, shortData),
                             "asymmetric table fixtures should be written");
        tablecompare::TableCompareOptions asymOpts;
        asymOpts.delimiter = '\t';
        asymOpts.hasHeader = true;
        int progressCalls = 0;
        const auto start = std::chrono::steady_clock::now();
        const tablecompare::TableCompareResult asymRes = tablecompare::compareTables(
            longPath, shortPath, asymOpts, {},
            [&](const tablecompare::TableProgress&) { ++progressCalls; });
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        failures += !require(asymRes.ok && !asymRes.equal
                                 && asymRes.progress.differencesFound == 11900
                                 && asymRes.equalRowsFound == 100
                                 && progressCalls >= 2 && progressCalls < 64
                                 && elapsedMs < 5000,
                             "asymmetric 12k-vs-100 table compare should finish rapidly without EOF refill thrashing");
    }

    // v7.8.0: Important vs Unimportant columns (minor differences) vs Ignored columns
    {
        QTemporaryDir minorDir;
        failures += !require(minorDir.isValid(), "minor-diff temp dir should be valid");
        const QString mLeft = minorDir.filePath(QStringLiteral("minor_l.csv"));
        const QString mRight = minorDir.filePath(QStringLiteral("minor_r.csv"));
        failures += !require(
            writeFile(mLeft, QByteArray(
                "id,price,timestamp,debug_note\n"
                "1,100,10:00,dbg1\n"
                "2,200,10:01,dbg2\n"
                "3,300,10:02,dbg3\n"
                "4,400,10:03,dbg4\n"))
                && writeFile(mRight, QByteArray(
                    "id,price,timestamp,debug_note\n"
                    "1,100,10:00,dbg1\n"
                    "2,200,10:59,dbg2_changed\n"
                    "3,350,10:59,dbg3_changed\n"
                    "4,400,10:03,dbg4_ignored\n")),
            "minor-diff fixtures should be written");

        tablecompare::TableCompareOptions mOpts;
        mOpts.hasHeader = true;
        mOpts.keyColumn = 0;
        mOpts.unimportantColumns.insert(2); // timestamp: unimportant (kept & compared, minor)
        mOpts.ignoredColumns.insert(3);     // debug_note: ignored completely
        mOpts.maxEqualRows = 100;
        const auto mRes = tablecompare::compareTables(mLeft, mRight, mOpts);
        failures += !require(
            mRes.ok && !mRes.equal
                && mRes.equalRowsFound == 2
                && mRes.differences.size() == 2
                && mRes.minorDifferencesFound == 1,
            "unimportant column diffs should be flagged minor while ignored column diffs become equal");
        if (mRes.differences.size() == 2) {
            const auto& row2 = mRes.differences.at(0);
            const auto& row3 = mRes.differences.at(1);
            failures += !require(
                mRes.keyText(row2) == QStringLiteral("2") && row2.kind == tablecompare::Modified
                    && row2.isMinor
                    && row2.changedColumns == QVector<int>({2})
                    && mRes.cellText(row2, 2, false) == QStringLiteral("10:01")
                    && mRes.cellText(row2, 2, true) == QStringLiteral("10:59"),
                "minor-only row should retain full cell data and mark isMinor=true");
            failures += !require(
                mRes.keyText(row3) == QStringLiteral("3") && row3.kind == tablecompare::Modified
                    && !row3.isMinor
                    && row3.changedColumns == QVector<int>({1, 2}),
                "row with both important and unimportant changes must remain major (isMinor=false)");
        }

        // Key column cannot be set as unimportant
        tablecompare::TableCompareOptions badUnimp = mOpts;
        badUnimp.unimportantColumns.insert(0);
        const auto badRes = tablecompare::compareTables(mLeft, mRight, badUnimp);
        failures += !require(!badRes.ok && badRes.error.contains(QStringLiteral("不重要列")),
                             "key column in unimportantColumns must be rejected with Chinese diagnostic");
    }

    // v7.8.0: Unsorted similar-row alignment (keyless xxHash exact match + bounded similarity pairing)
    {
        QTemporaryDir unsDir;
        failures += !require(unsDir.isValid(), "unsorted-align temp dir should be valid");
        const QString uLeft = unsDir.filePath(QStringLiteral("uns_l.csv"));
        const QString uRight = unsDir.filePath(QStringLiteral("uns_r.csv"));

        // 1. Shuffled identical rows without a key column
        failures += !require(
            writeFile(uLeft, QByteArray(
                "name,dept,city,salary\n"
                "Alice,Eng,Beijing,100\n"
                "Bob,Ops,Shanghai,200\n"
                "Carol,HR,Shenzhen,300\n"
                "Dave,Fin,Guangzhou,400\n"))
                && writeFile(uRight, QByteArray(
                    "name,dept,city,salary\n"
                    "Carol,HR,Shenzhen,300\n"
                    "Alice,Eng,Beijing,100\n"
                    "Dave,Fin,Guangzhou,400\n"
                    "Bob,Ops,Shanghai,200\n")),
            "shuffled keyless fixtures should be written");
        tablecompare::TableCompareOptions defaultOpts;
        defaultOpts.hasHeader = true;
        const auto defaultRes = tablecompare::compareTables(uLeft, uRight, defaultOpts);
        failures += !require(defaultRes.ok && !defaultRes.equal && defaultRes.differences.size() == 4,
                             "default keyless mode must preserve row-order behavior");
        tablecompare::TableCompareOptions unsOpts;
        unsOpts.hasHeader = true;
        unsOpts.alignUnsortedRows = true;
        unsOpts.maxEqualRows = 100;
        const auto shuffledRes = tablecompare::compareTables(uLeft, uRight, unsOpts);
        failures += !require(shuffledRes.ok && shuffledRes.equal
                                 && shuffledRes.equalRowsFound == 4
                                 && shuffledRes.differences.isEmpty(),
                             "alignUnsortedRows should pair shuffled identical rows via xxHash fingerprint");

        // 2. Insertion at top + middle deletion + modified row (no cascade misalignment!)
        failures += !require(
            writeFile(uLeft, QByteArray(
                "name,dept,city,salary,note\n"
                "Alice,Eng,Beijing,100,ok\n"
                "Bob,Ops,Shanghai,200,old\n"
                "DeletedRow,QA,Chengdu,250,gone\n"
                "Carol,HR,Shenzhen,300,ok\n"
                "Dave,Fin,Guangzhou,400,ok\n"))
                && writeFile(uRight, QByteArray(
                    "name,dept,city,salary,note\n"
                    "InsertedTop,Sec,Hangzhou,999,new\n"
                    "Alice,Eng,Beijing,100,ok\n"
                    "Bob,Ops,Shanghai,200,updated\n"
                    "Carol,HR,Shenzhen,300,ok\n"
                    "Dave,Fin,Guangzhou,400,ok\n")),
            "insert/delete/modify keyless fixtures should be written");
        unsOpts.unimportantColumns.insert(4); // note is unimportant
        const auto insRes = tablecompare::compareTables(uLeft, uRight, unsOpts);
        failures += !require(
            insRes.ok && !insRes.equal
                && insRes.equalRowsFound == 3
                && insRes.differences.size() == 3
                && insRes.minorDifferencesFound == 1,
            "alignUnsortedRows should match 3 unchanged rows, pair Bob as minor Modified, and isolate 1 LeftOnly + 1 RightOnly");
        bool sawBobMod = false, sawDelLeft = false, sawInsRight = false;
        for (const auto& d : insRes.differences) {
            if (d.kind == tablecompare::Modified && d.isMinor
                && d.changedColumns == QVector<int>({4})
                && insRes.cellText(d, 0, false) == QStringLiteral("Bob")
                && insRes.cellText(d, 0, true) == QStringLiteral("Bob")) {
                sawBobMod = true;
            } else if (d.kind == tablecompare::LeftOnly
                       && insRes.cellText(d, 0, false) == QStringLiteral("DeletedRow")) {
                sawDelLeft = true;
            } else if (d.kind == tablecompare::RightOnly
                       && insRes.cellText(d, 0, true) == QStringLiteral("InsertedTop")) {
                sawInsRight = true;
            }
        }
        failures += !require(sawBobMod && sawDelLeft && sawInsRight,
                             "alignUnsortedRows should pair modified row cleanly without cascading shift");

        // 3. Unrelated rows sharing mostly empty columns must NOT falsely pair
        failures += !require(
            writeFile(uLeft, QByteArray("c1,c2,c3,c4,c5\nAlpha,1,,,\n"))
                && writeFile(uRight, QByteArray("c1,c2,c3,c4,c5\nBeta,2,,,\n")),
            "sparse unrelated fixtures should be written");
        unsOpts.unimportantColumns.clear();
        const auto sparseRes = tablecompare::compareTables(uLeft, uRight, unsOpts);
        failures += !require(sparseRes.ok && sparseRes.differences.size() == 2
                                 && sparseRes.differences.at(0).kind == tablecompare::LeftOnly
                                 && sparseRes.differences.at(1).kind == tablecompare::RightOnly,
                             "unrelated sparse rows must not falsely pair on empty trailing columns");

        // 4. Bounded budget performance test: 2500 rows with insertions, deletions, and modifications
        QByteArray bigL = "id,user,region,tier,score,status\n";
        QByteArray bigR = "id,user,region,tier,score,status\n";
        bigR.append("INS0,new_u0,EU,gold,500,new\n");
        for (int i = 1; i <= 2500; ++i) {
            const QByteArray base = QByteArray("U") + QByteArray::number(i)
                + ",user_" + QByteArray::number(i)
                + ",CN,std," + QByteArray::number(i * 10);
            bigL.append(base + ",active\n");
            if (i == 500) {
                continue; // deleted on right
            }
            if (i == 1200 || i == 2000) {
                bigR.append(base + ",paused\n"); // modified on right
            } else {
                bigR.append(base + ",active\n");
            }
        }
        failures += !require(writeFile(uLeft, bigL) && writeFile(uRight, bigR),
                             "2500-row unsorted alignment fixtures should be written");
        const auto t0 = std::chrono::steady_clock::now();
        const auto bigRes = tablecompare::compareTables(uLeft, uRight, unsOpts);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        failures += !require(
            bigRes.ok && bigRes.equalRowsFound == 2497 && bigRes.differences.size() == 4 && ms < 3000,
            "2500-row unsorted alignment should pair 2497 equal + 2 modified + 1 leftOnly + 1 rightOnly within bounded budget");
    }

    // v9.0.0 Batch 2: Atomic CSV row insertion & deletion preserving CRLF and snapshot integrity
    {
        QTemporaryDir rowOpDir;
        failures += !require(rowOpDir.isValid(), "v9.0.0 row-op temp dir should be valid");
        const QString csvPath = rowOpDir.filePath(QStringLiteral("row_ops.csv"));
        failures += !require(writeFile(csvPath, QByteArray("id,name,val\r\n1,Alice,10\r\n3,Carol,30\r\n")),
                             "row_ops.csv fixture should be written");
        atomicwriter::FileSnapshot snap1, snap2, snap3;
        QString err;
        failures += !require(atomicwriter::captureSnapshot(csvPath, &snap1, &err),
                             "capture snapshot before insertCsvRowAtomically");
        failures += !require(
            tablecompare::insertCsvRowAtomically(csvPath, ',', 3,
                                                 {{0, QStringLiteral("2")}, {1, QStringLiteral("Bob,Jr")}, {2, QStringLiteral("20")}},
                                                 &err, &snap1, &snap2),
            "insertCsvRowAtomically should insert middle row with quoting and refresh snapshot");
        QFile f1(csvPath);
        failures += !require(f1.open(QIODevice::ReadOnly), "read back row_ops.csv after insert");
        const QByteArray afterInsert = f1.readAll();
        f1.close();
        failures += !require(afterInsert == QByteArray("id,name,val\r\n1,Alice,10\r\n2,\"Bob,Jr\",20\r\n3,Carol,30\r\n"),
                             "insertCsvRowAtomically must preserve CRLF and place row at exact 1-based position");

        // Stale snapshot must be rejected without corrupting file
        failures += !require(
            !tablecompare::deleteCsvRowAtomically(csvPath, ',', 3, &err, &snap1, &snap3),
            "deleteCsvRowAtomically must reject stale snapshot");
        failures += !require(
            tablecompare::deleteCsvRowAtomically(csvPath, ',', 3, &err, &snap2, &snap3),
            "deleteCsvRowAtomically should remove inserted row using refreshed snapshot");
        QFile f2(csvPath);
        failures += !require(f2.open(QIODevice::ReadOnly), "read back row_ops.csv after delete");
        const QByteArray afterDelete = f2.readAll();
        f2.close();
        failures += !require(afterDelete == QByteArray("id,name,val\r\n1,Alice,10\r\n3,Carol,30\r\n"),
                             "deleteCsvRowAtomically must cleanly restore original rows and preserve CRLF");
    }

    // v9.2.0 Batch 3: Floating-point absolute & relative numeric tolerance (global + per-column)
    {
        QTemporaryDir tolDir;
        failures += !require(tolDir.isValid(), "float tolerance temp dir should be valid");
        const QString fLeft = tolDir.filePath(QStringLiteral("float_l.csv"));
        const QString fRight = tolDir.filePath(QStringLiteral("float_r.csv"));
        failures += !require(
            writeFile(fLeft, QByteArray(
                "id,unit_val,large_val,strict_val\n"
                "1,1.0000001,1000000.0,10.000\n"
                "2,2.0000000,5000000.0,20.000\n"))
                && writeFile(fRight, QByteArray(
                    "id,unit_val,large_val,strict_val\n"
                    "1,1.0000002,1000000.5,10.000\n"
                    "2,2.0100000,5000000.0,20.000\n")),
            "float tolerance fixtures should be written");

        // Zero tolerance flags both row 1 and row 2
        tablecompare::TableCompareOptions strictOpts;
        strictOpts.hasHeader = true;
        strictOpts.keyColumn = 0;
        const auto strictRes = tablecompare::compareTables(fLeft, fRight, strictOpts);
        failures += !require(strictRes.ok && !strictRes.equal && strictRes.differences.size() == 2,
                             "zero tolerance must report floating-point jitter on both rows");

        // Relative tolerance 1e-6 absorbs 1.0000001 vs 1.0000002 and 1e6 vs 1e6+0.5, but still flags 2.0 vs 2.01
        tablecompare::TableCompareOptions relOpts = strictOpts;
        relOpts.numericRelativeTolerance = 1e-6;
        relOpts.maxEqualRows = 10;
        const auto relRes = tablecompare::compareTables(fLeft, fRight, relOpts);
        failures += !require(relRes.ok && !relRes.equal
                                 && relRes.equalRowsFound == 1
                                 && relRes.differences.size() == 1
                                 && relRes.keyText(relRes.differences.at(0)) == QStringLiteral("2"),
                             "relative tolerance 1e-6 should absorb tiny float jitter across scales while catching real diffs");

        // Per-column relative tolerance overrides global 0.0 for col 1 and col 2 only
        tablecompare::TableCompareOptions perColOpts = strictOpts;
        tablecompare::ColumnRule r1;
        r1.type = tablecompare::ColumnDataType::Number;
        r1.numericTolerance = 1e-6;
        tablecompare::ColumnRule r2;
        r2.type = tablecompare::ColumnDataType::Number;
        r2.numericTolerance = 0.0;
        r2.numericRelativeTolerance = 1e-6;
        perColOpts.columnRules.insert(1, r1);
        perColOpts.columnRules.insert(2, r2);
        perColOpts.maxEqualRows = 10;
        const auto perColRes = tablecompare::compareTables(fLeft, fRight, perColOpts);
        failures += !require(perColRes.ok && perColRes.equalRowsFound == 1
                                 && perColRes.differences.size() == 1
                                 && perColRes.keyText(perColRes.differences.at(0)) == QStringLiteral("2"),
                             "per-column abs/rel tolerance rules should absorb row 1 without hiding row 2");
    }

    if (failures == 0) {
        std::cout << "All table comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
