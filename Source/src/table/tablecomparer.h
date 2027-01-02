#ifndef TABLECOMPARER_H
#define TABLECOMPARER_H

#include "atomicdocumentwriter.h"
#include "tabletextarena.h"

#include <QHash>
#include <QMetaType>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <functional>
#include <memory>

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
    int fieldCountA;
    int fieldCountB;
    quint64 rowA;
    quint64 rowB;
    quint64 offsetA;
    quint64 offsetB;
    TableTextArena::Span keySpan;
    TableTextArena::RowSlice cellsA;
    TableTextArena::RowSlice cellsB;
    QVector<int> changedColumns;

    QString keyText(const TableTextArena* arena) const;
    int cellCount(bool rightSide) const { return static_cast<int>(rightSide ? cellsB.cellCount : cellsA.cellCount); }
    QString cellText(const TableTextArena* arena, int col, bool rightSide) const;
    QString previewText(const TableTextArena* arena, bool rightSide, int maxChars = 240) const;
    QString fieldPreviewText(const TableTextArena* arena, int col, bool rightSide, int maxChars = 96) const;
    QVector<int> previewColumns() const;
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
    double numericRelativeTolerance = -1.0;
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
    double numericRelativeTolerance;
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
    std::shared_ptr<TableTextArena> arena;
    QVector<TableDifference> differences;
    QVector<TableDifference> equalRows;

    TableTextArena* ensureArena();
    QString keyText(const TableDifference& diff) const;
    QString cellText(const TableDifference& diff, int col, bool rightSide) const;
    QString previewText(const TableDifference& diff, bool rightSide, int maxChars = 240) const;
    QString fieldPreviewText(const TableDifference& diff, int col, bool rightSide, int maxChars = 96) const;
    quint64 estimatedMemoryBytes() const;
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

bool insertCsvRowAtomically(const QString& filePath,
                            char delimiter,
                            quint64 insertAtOneBasedRow,
                            const QVector<QPair<int, QString>>& colValuesZeroBased,
                            QString* error = nullptr,
                            const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                            atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

bool deleteCsvRowAtomically(const QString& filePath,
                            char delimiter,
                            quint64 oneBasedRow,
                            QString* error = nullptr,
                            const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                            atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

struct BatchTableEdit {
    QHash<quint64, QVector<QPair<int, QString>>> cellUpdates;
    QVector<QPair<quint64, QVector<QPair<int, QString>>>> insertedRows;
    QVector<quint64> deletedRows1Based;

    bool isEmpty() const
    {
        return cellUpdates.isEmpty() && insertedRows.isEmpty() && deletedRows1Based.isEmpty();
    }
};

bool applyCsvBatchEditsAtomically(const QString& filePath,
                                  char delimiter,
                                  const BatchTableEdit& batch,
                                  QString* error = nullptr,
                                  const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                                  atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

} // namespace tablecompare

Q_DECLARE_METATYPE(QVector<tablecompare::TableDifference>)
Q_DECLARE_METATYPE(tablecompare::TableCompareResult)

#endif // TABLECOMPARER_H
