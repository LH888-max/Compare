#ifndef XLSX_TABLE_ADAPTER_H
#define XLSX_TABLE_ADAPTER_H

#include <QString>
#include <QStringList>

#include <functional>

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
    MergeMode mergeMode = MergeMode::ExpandFill;
    FormulaMode formulaMode = FormulaMode::CachedValue;
};

constexpr quint64 kMaxPackageBytes = 64ull * 1024ull * 1024ull;
constexpr quint64 kMaxCells = 1000000ull;

bool isXlsxPath(const QString& path);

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

} // namespace xlsxcompare

#endif // XLSX_TABLE_ADAPTER_H
