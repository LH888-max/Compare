#ifndef EXECUTABLECOMPARER_H
#define EXECUTABLECOMPARER_H

#include <QMap>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <functional>

namespace executablecompare {

struct ExportSymbol {
    QString name;
    quint32 ordinal = 0;
    quint32 rva = 0;
    QString forwarder;
    bool byOrdinalOnly = false;
};

struct ImportModule {
    QString dllName;
    QStringList functions;
};

struct SymbolDifference {
    QString group;
    QString symbol;
    QString leftValue;
    QString rightValue;
};

enum class FieldGroup {
    Basic,
    PeHeader,
    Sections,
    Signature,
    ExportsMeta,
    ImportsMeta
};

struct ExecutableMetadata {
    QString path;
    QMap<QString, QString> fields;
    QMap<QString, FieldGroup> fieldGroups;
    QVector<ExportSymbol> exports;
    QVector<ImportModule> imports;
};

struct ExecutableDifference {
    QString field;
    QString leftValue;
    QString rightValue;
};

struct ExecutableProgress {
    ExecutableProgress();

    int filesProcessed;
    int filesTotal;
};

struct ExecutableCompareResult {
    ExecutableCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    QString error;
    ExecutableMetadata left;
    ExecutableMetadata right;
    QVector<ExecutableDifference> differences;
    QVector<SymbolDifference> exportDifferences;
    QVector<SymbolDifference> importDifferences;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const ExecutableProgress&)> ProgressCallback;

ExecutableCompareResult compareExecutables(
    const QString& leftPath,
    const QString& rightPath,
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

// Fast read-only extraction of PE FileVersion (fixed VS_FIXEDFILEINFO or StringFileInfo fallback).
[[nodiscard]] bool readPeFileVersionFast(const QString& path, QString* versionOut);

} // namespace executablecompare

Q_DECLARE_METATYPE(executablecompare::ExecutableCompareResult)

#endif // EXECUTABLECOMPARER_H
