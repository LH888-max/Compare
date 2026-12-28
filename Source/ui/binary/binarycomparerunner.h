#ifndef BFC_BINARYCOMPARERUNNER_H
#define BFC_BINARYCOMPARERUNNER_H

#include "atomicdocumentwriter.h"
#include "binaryreport.h"
#include "filecomparer.h"

#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTemporaryDir>
#include <QVector>
#include <functional>
#include <memory>

class QIODevice;

namespace comparetask {
class AsyncTaskHost;
}

class BinaryCompareRunner : public QObject {
    Q_OBJECT

public:
    struct CompareLaunchParams {
        QString pathA;
        QString pathB;
        bincompare::CompareOptions options;
        QDateTime modifiedA;
        QDateTime modifiedB;
        quint64 sizeA = 0;
        quint64 sizeB = 0;
        bool isDynamic = false;
        bool usesEdits = false;
        std::unique_ptr<QTemporaryDir> tempDir;
    };

    struct SearchLaunchParams {
        QString effectivePath;
        QString logicalPath;
        QByteArray pattern;
        QByteArray mask;
        QString description;
        quint64 baseOffset = 0;
        quint64 endOffset = 0;
        quint64 startOffset = 0;
        bool targetLeft = true;
        bool repeat = false;
        bool backwards = false;
        std::shared_ptr<QTemporaryDir> tempSnapDir;
    };

    explicit BinaryCompareRunner(QObject* parent = nullptr);
    ~BinaryCompareRunner() override;

    bool isBusy() const;
    bool isCompareRunning() const;
    bool isSearchRunning() const;
    bool isReplaceRunning() const;
    void cancelActiveTask(bool* isSearchOut = nullptr, bool* isReplaceOut = nullptr);
    void cancelAndWait();

    void startCompareTask(CompareLaunchParams&& params);
    void startSearchTask(const SearchLaunchParams& params);
    void startReplaceAllTask(const QByteArray& replacement, const QString& sideName);
    bool startSaveEditsTask(
        const QString& targetPath,
        const std::function<bool(QIODevice&,
                                 const std::function<bool()>&,
                                 const std::function<void(qint64, qint64)>&)>& writer,
        const QString& sideName,
        const std::function<void(bool ok, bool canceled, const QString& error)>& onFinished,
        const atomicwriter::FileSnapshot& expectedSnapshot = {});
    void startBuildPatchTask(const QString& leftPath,
                             const QString& rightPath,
                             const QString& outPath);

    void clearResult();
    void invalidateForEdit();
    void resetSearch();
    void resetSearchSnapshot();

    quint64 mapAtoB(quint64 logicalOffset) const;
    quint64 mapBtoA(quint64 logicalOffset) const;

    void recordLogicalOffset(quint64 logicalOffset);
    bool canNavigateBack() const { return navHistoryIndex_ > 0; }
    bool canNavigateForward() const { return navHistoryIndex_ >= 0 && navHistoryIndex_ + 1 < navHistory_.size(); }
    bool stepHistoryBack(quint64* offsetOut);
    bool stepHistoryForward(quint64* offsetOut);
    int navHistorySize() const { return navHistory_.size(); }
    int navHistoryIndex() const { return navHistoryIndex_; }

    bool toggleBookmark(quint64 targetOffset);
    bool prevBookmark(quint64* offsetOut) const;
    bool nextBookmark(quint64* offsetOut) const;
    void clearBookmarks();
    void setBookmarks(const QVector<quint64>& marks);
    const QVector<quint64>& bookmarks() const { return bookmarks_; }
    bool restoreBookmarks() const { return restoreBookmarks_; }
    void setRestoreBookmarks(bool value) { restoreBookmarks_ = value; }

    binaryreport::Data currentReportData() const;

    const QVector<bincompare::DifferenceRange>& differences() const { return differences_; }
    const QVector<quint8>& overviewBins() const { return lastOverviewBins_; }
    const bincompare::CompareOptions& lastOptions() const { return lastOptions_; }
    const QString& lastLeftPath() const { return lastLeftPath_; }
    const QString& lastRightPath() const { return lastRightPath_; }
    binaryreport::Status lastReportStatus() const { return lastReportStatus_; }
    quint64 lastSizeA() const { return lastSizeA_; }
    quint64 lastSizeB() const { return lastSizeB_; }
    quint64 lastTotalBytes() const { return lastTotalBytes_; }
    quint64 lastBytesCompared() const { return lastBytesCompared_; }
    bool lastMaxDifferencesReached() const { return lastMaxDifferencesReached_; }
    qint64 elapsedMs() const { return timer_.isValid() ? timer_.elapsed() : 0; }
    qint64 lastProgressMs() const { return lastProgressMs_; }
    void setLastProgressMs(qint64 ms) { lastProgressMs_ = ms; }
    void setLastCounts(quint64 totalBytes, quint64 bytesCompared);

    bool binaryResultStale() const { return binaryResultStale_; }
    void setBinaryResultStale(bool stale) { binaryResultStale_ = stale; }
    bool binaryUsesEdits() const { return binaryUsesEdits_; }

    const QByteArray& searchPattern() const { return searchPattern_; }
    const QByteArray& searchMask() const { return searchMask_; }
    const QString& searchPath() const { return searchPath_; }
    const QString& searchDescription() const { return searchDescription_; }
    quint64 searchBaseOffset() const { return searchBaseOffset_; }
    quint64 searchEndOffset() const { return searchEndOffset_; }
    quint64 lastSearchOffset() const { return lastSearchOffset_; }
    bool searchTargetLeft() const { return searchTargetLeft_; }
    bool hasSearchResult() const { return hasSearchResult_; }
    void setHasSearchResult(bool value) { hasSearchResult_ = value; }
    std::shared_ptr<QTemporaryDir> searchSnapDir() const { return searchSnapDir_; }
    const QString& searchSnapPath() const { return searchSnapPath_; }
    bool searchSnapLeft() const { return searchSnapLeft_; }
    void setSearchSnapshot(std::shared_ptr<QTemporaryDir> dir, const QString& path, bool left);
    void setSearchQuery(const QByteArray& pattern,
                        const QByteArray& mask,
                        const QString& description,
                        const QString& path,
                        quint64 baseOffset,
                        quint64 endOffset,
                        bool targetLeft);

    quint64 currentLogicalOffset() const { return currentLogicalOffset_; }
    bool hasCurrentLogicalOffset() const { return hasCurrentLogicalOffset_; }
    void setCurrentLogicalOffset(quint64 offset);
    void clearCurrentLogicalOffset() { hasCurrentLogicalOffset_ = false; }

    void setLastEndpoints(const QString& leftPath,
                          const QString& rightPath,
                          const bincompare::CompareOptions& options);
    void markRunningForCompare();
    bool hasDynamicTempDir() const { return recompareTempDir_ != nullptr; }
    void resetDynamicTempDir();

    static QString formatHexOffset(quint64 value);

signals:
    void compareProgress(quint64 totalBytes, quint64 bytesCompared, quint64 differencesFound);
    void compareFinished(int status,
                         quint64 totalBytes,
                         quint64 bytesCompared,
                         bool equal,
                         bool sizeDifferent,
                         bool maxDifferencesReached,
                         const QString& error,
                         bool isDynamic,
                         bool usesEdits);
    void searchProgress(int current, int total, const QString& message);
    void searchFinished(bool ok,
                        bool canceled,
                        bool found,
                        quint64 offset,
                        quint64 bytesScanned,
                        const QString& error,
                        bool repeat,
                        bool backwards);
    void replaceProgress(int current, int total, const QString& message);
    void replaceFinished(bool ok,
                         bool canceled,
                         quint64 replacements,
                         quint64 bytesProcessed,
                         const QString& error,
                         const QString& sideName);
    void patchExportFinished(bool ok,
                             bool canceled,
                             const QString& outPath,
                             int chunks,
                             quint64 changedBytes,
                             const QString& error);
    void busyChanged();

private:
    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* searchTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* replaceTaskHost_ = nullptr;
    std::unique_ptr<QTemporaryDir> recompareTempDir_;
    QElapsedTimer timer_;

    QVector<bincompare::DifferenceRange> differences_;
    QVector<quint8> lastOverviewBins_;
    bincompare::CompareOptions lastOptions_;
    QString lastLeftPath_;
    QString lastRightPath_;
    QDateTime lastModifiedA_;
    QDateTime lastModifiedB_;
    binaryreport::Status lastReportStatus_ = binaryreport::Running;
    quint64 lastSizeA_ = 0;
    quint64 lastSizeB_ = 0;
    quint64 lastTotalBytes_ = 0;
    quint64 lastBytesCompared_ = 0;
    quint64 lastElapsedMs_ = 0;
    qint64 lastProgressMs_ = -1;
    bool lastSizeDifferent_ = false;
    bool lastMaxDifferencesReached_ = false;
    QString lastReportError_;

    QByteArray searchPattern_;
    QByteArray searchMask_;
    QString searchPath_;
    QString searchDescription_;
    quint64 searchBaseOffset_ = 0;
    quint64 searchEndOffset_ = 0;
    quint64 lastSearchOffset_ = 0;
    bool searchTargetLeft_ = true;
    bool hasSearchResult_ = false;
    std::shared_ptr<QTemporaryDir> searchSnapDir_;
    QString searchSnapPath_;
    bool searchSnapLeft_ = true;

    QVector<quint64> bookmarks_;
    QVector<quint64> navHistory_;
    int navHistoryIndex_ = -1;
    bool navHistoryReplaying_ = false;
    quint64 currentLogicalOffset_ = 0;
    bool hasCurrentLogicalOffset_ = false;
    bool restoreBookmarks_ = false;
    bool binaryResultStale_ = false;
    bool binaryUsesEdits_ = false;
};

#endif // BFC_BINARYCOMPARERUNNER_H
