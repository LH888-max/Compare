#ifndef XLSX_TABLE_ADAPTER_H
#define XLSX_TABLE_ADAPTER_H

#include "atomicdocumentwriter.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace tablecompare {
struct BatchTableEdit;
}

namespace xlsxcompare {

using CancelCallback = std::function<bool()>;

enum class MergeMode {
    ExpandFill = 0,
    TopLeft = 1
};

enum class FormulaMode {
    CachedValue = 0,
    FormulaText = 1
};

struct ReadOptions {
    MergeMode mergeMode = MergeMode::TopLeft;
    FormulaMode formulaMode = FormulaMode::CachedValue;
};

struct SheetPair {
    QString left;
    QString right;
};

QVector<SheetPair> sheetPairs(const QStringList& left, const QStringList& right);

constexpr quint64 kMaxPackageBytes = 128ull * 1024ull * 1024ull;
constexpr quint64 kMaxCells = 5000000ull;

bool isXlsxPath(const QString& path);
bool isSpreadsheetPath(const QString& path);

QStringList sheetNames(const QString& path, QString* error);

QString chooseSingleSheet(const QString& xlsxPath,
                          const QString& requestedSheet,
                          QString* error);

QString chooseSheet(const QString& leftPath,
                    const QString& rightPath,
                    const QString& requestedSheet,
                    QString* error);

bool chooseSheetPair(const QString& leftPath,
                     const QString& rightPath,
                     const QString& requestedLeft,
                     const QString& requestedRight,
                     QString* leftSheet,
                     QString* rightSheet,
                     QString* error);

bool convertSheetToTsv(const QString& xlsxPath,
                       const QString& sheetName,
                       const QString& tsvPath,
                       QString* error,
                       CancelCallback shouldCancel = CancelCallback(),
                       const ReadOptions& options = ReadOptions());

bool sheetDimensionOrigin(const QString& xlsxPath,
                          const QString& sheetName,
                          int* firstRow1Based,
                          int* firstCol1Based,
                          QString* error = nullptr);

bool readCellFromXlsx(const QString& xlsxPath,
                      const QString& sheetName,
                      int row1Based,
                      int col1Based,
                      QString* valueOut,
                      QString* error = nullptr,
                      const ReadOptions& options = ReadOptions());

bool readRowFromXlsx(const QString& xlsxPath,
                     const QString& sheetName,
                     int row1Based,
                     int maxCols,
                     QStringList* rowOut,
                     QString* error = nullptr,
                     const ReadOptions& options = ReadOptions());

bool writeCellToXlsx(const QString& xlsxPath,
                     const QString& sheetName,
                     int row1Based,
                     int col1Based,
                     const QString& value,
                     const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                     atomicwriter::FileSnapshot* updatedSnapshot = nullptr,
                     QString* error = nullptr);

bool writeCellsToXlsx(const QString& xlsxPath,
                      const QString& sheetName,
                      int row1Based,
                      const QVector<QPair<int, QString>>& colValues1Based,
                      const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                      atomicwriter::FileSnapshot* updatedSnapshot = nullptr,
                      QString* error = nullptr);

bool insertRowToXlsx(const QString& xlsxPath,
                     const QString& sheetName,
                     int insertAtRow1Based,
                     const QVector<QPair<int, QString>>& colValues1Based,
                     const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                     atomicwriter::FileSnapshot* updatedSnapshot = nullptr,
                     QString* error = nullptr);

bool deleteRowFromXlsx(const QString& xlsxPath,
                       const QString& sheetName,
                       int row1Based,
                       const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                       atomicwriter::FileSnapshot* updatedSnapshot = nullptr,
                       QString* error = nullptr);

bool applyXlsxBatchEdits(const QString& xlsxPath,
                         const QString& sheetName,
                         int originRow,
                         int originCol,
                         const tablecompare::BatchTableEdit& batch,
                         const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                         atomicwriter::FileSnapshot* updatedSnapshot = nullptr,
                         QString* error = nullptr);

} // namespace xlsxcompare

#endif // XLSX_TABLE_ADAPTER_H
