#ifndef REGISTRYCOMPARER_H
#define REGISTRYCOMPARER_H

#include <QMetaType>
#include <QString>
#include <QVector>

#include <functional>

namespace registrycompare {

enum DifferenceKind {
    Modified,
    LeftOnly,
    RightOnly,
    Equal
};

enum ProgressPhase {
    ReadingLeft,
    ReadingRight,
    Sorting,
    Comparing
};

struct RegistryDifference {
    RegistryDifference();

    DifferenceKind kind;
    QString identity;
    QString keyPath;
    QString valueName;
    QString typeA;
    QString valueA;
    QString rawHexA;
    QString typeB;
    QString valueB;
    QString rawHexB;
    QString previewA;
    QString previewB;
};

struct RegistryCompareOptions {
    RegistryCompareOptions();

    qint64 sortMemoryBytes;
    QString sortTemporaryDirectory;
    qint64 maxLogicalLineBytes;
    quint64 maxDifferences;
    bool ignoreValueCase = false;
    bool ignoreValueWhitespace = false;
};

struct RegistryProgress {
    RegistryProgress();

    ProgressPhase phase;
    quint64 sizeA;
    quint64 sizeB;
    quint64 bytesReadA;
    quint64 bytesReadB;
    quint64 entriesA;
    quint64 entriesB;
    quint64 differencesFound;
};

struct RegistryCompareResult {
    RegistryCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    bool maxDifferencesReached;
    QString error;
    QString pathA;
    QString pathB;
    RegistryProgress progress;
    QVector<RegistryDifference> differences;
    QVector<RegistryDifference> equalEntries;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const RegistryProgress&)> ProgressCallback;

RegistryCompareResult compareRegistryExports(
    const QString& pathA,
    const QString& pathB,
    const RegistryCompareOptions& options = RegistryCompareOptions(),
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

QString differenceKindName(DifferenceKind kind);

bool exportRegistryPatch(const QVector<RegistryDifference>& differences,
                         bool applyRightToLeft,
                         const QString& outputPath,
                         QString* error);

} // namespace registrycompare

Q_DECLARE_METATYPE(registrycompare::RegistryCompareResult)

#endif // REGISTRYCOMPARER_H
