#ifndef TABLECOMPARER_H
#define TABLECOMPARER_H

#include "atomicdocumentwriter.h"

#include <QHash>
#include <QMetaType>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace tablecompare {

constexpr int kMaxGridColumns = 512;
constexpr int kMaxGridCellChars = 65536;

enum DifferenceKind {
    Modified,
    LeftOnly,
    RightOnly,
    HeaderDifferent,
    Equal
};

enum TableProgressPhase {
    ReadingRecords,
    SortingRuns,
    ComparingSortedRecords
};

struct TableDifference {
    TableDifference();

    DifferenceKind kind;
    bool isMinor;
    quint64 rowA;
    quint64 rowB;
    quint64 offsetA;
    quint64 offsetB;
    QString key;
    QVector<int> changedColumns;
    int fieldCountA;
    int fieldCountB;
    QVector<int> fieldPreviewColumns;
    QStringList fieldPreviewsA;
    QStringList fieldPreviewsB;
    QStringList gridCellsA;
    QStringList gridCellsB;
    QString previewA;
    QString previewB;
};

enum class ColumnDataType {
    Auto,
    Text,
    Number,
    DateTime
};

struct ColumnRule {
    ColumnDataType type = ColumnDataType::Auto;
    double numericTolerance = -1.0;
    qint64 dateTimeToleranceSeconds = -1;
};

struct TableCompareOptions {
    TableCompareOptions();

    char delimiter;
    char delimiterB;
    QVector<int> fixedColumnWidths;
    bool hasHeader;
    int keyColumn;
    QVector<int> keyColumns;
    bool ignoreWhitespace;
    bool ignoreCase;
    bool alignColumnsByHeader;
    QHash<QString, QString> columnNameMapping;
    QHash<int, ColumnRule> columnRules;
    QSet<int> ignoredColumns;
    QSet<int> unimportantColumns;
    double numericTolerance;
    qint64 dateTimeToleranceSeconds;
    QString xlsxSheetName;
    QString leftSheetName;
    QString rightSheetName;
    bool leftSheetMissing;
    bool rightSheetMissing;
    int leftHtmlTable;
    int rightHtmlTable;
    int mergeMode;
    int formulaMode;
    bool sortByKeyColumns;
    bool alignUnsortedRows;
    qint64 sortMemoryBytes;
    QString sortTemporaryDirectory;
    int lookaheadRecords;
    qint64 maxRecordBytes;
    quint64 maxDifferences;
    quint64 maxEqualRows;
    bool stopAfterMaxDifferences;
};

struct TableProgress {
    TableProgress();

    quint64 sizeA;
    quint64 sizeB;
    quint64 bytesReadA;
    quint64 bytesReadB;
    quint64 differencesFound;
    TableProgressPhase phase;
};

struct TableCompareResult {
    TableCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    bool maxDifferencesReached;
    quint64 equalRowsFound;
    quint64 minorDifferencesFound;
    QString error;
    QStringList headerA;
    QStringList headerB;
    QVector<int> rightColumnOrder;
    TableProgress progress;
    QVector<TableDifference> differences;
    QVector<TableDifference> equalRows;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const TableProgress&)> ProgressCallback;

TableCompareResult compareTables(
    const QString& pathA,
    const QString& pathB,
    const TableCompareOptions& options = TableCompareOptions(),
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

char detectDelimiter(const QString& filePath, char fallback = ',');

QString differenceKindName(DifferenceKind kind);

bool readCsvCell(const QString& filePath,
                 char delimiter,
                 quint64 oneBasedRow,
                 int zeroBasedCol,
                 QString* valueOut,
                 QString* error = nullptr);

bool readCsvRow(const QString& filePath,
                char delimiter,
                quint64 oneBasedRow,
                QStringList* rowOut,
                QString* error = nullptr);

bool updateCsvCellAtomically(const QString& filePath,
                             char delimiter,
                             quint64 oneBasedRow,
                             int zeroBasedCol,
                             const QString& newValue,
                             QString* error = nullptr,
                             const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                             atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

bool updateCsvCellsAtomically(const QString& filePath,
                              char delimiter,
                              quint64 oneBasedRow,
                              const QVector<QPair<int, QString>>& colValuesZeroBased,
                              QString* error = nullptr,
                              const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                              atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

} // namespace tablecompare

Q_DECLARE_METATYPE(QVector<tablecompare::TableDifference>)
Q_DECLARE_METATYPE(tablecompare::TableCompareResult)

#endif // TABLECOMPARER_H
