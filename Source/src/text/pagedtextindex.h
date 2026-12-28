#ifndef BFC_PAGEDTEXTINDEX_H
#define BFC_PAGEDTEXTINDEX_H

#include "textcodec.h"
#include "textwindowreader.h"

#include <QFile>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <atomic>
#include <memory>
#include <mutex>

namespace textwindow {

struct PagedLineInfo {
    QString text;
    quint64 lineNumber1 = 0;
    quint64 byteOffset = 0;
    quint64 byteLength = 0;
    quint8 lineEnding = LineEndingNone;
    bool truncated = false;
};

struct PagedFindOptions {
    QString needle;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool useRegex = false;
    bool backwards = false;
};

struct PagedFindMatch {
    bool found = false;
    bool wrapped = false;
    bool canceled = false;
    QString error;
    quint64 lineIndex0 = 0;
    int column = 0;
    int length = 0;
    quint64 byteOffset = 0;
};

class PagedTextIndex {
public:
    static constexpr quint64 kLinesPerPage = 256;
    static constexpr int kMaxCachedPages = 8;
    static constexpr quint64 kMaxPageReadBytes = 2ull * 1024ull * 1024ull;
    static constexpr int kMaxLineChars = 16384;

    PagedTextIndex();
    ~PagedTextIndex();

    PagedTextIndex(const PagedTextIndex&) = delete;
    PagedTextIndex& operator=(const PagedTextIndex&) = delete;

    bool buildIndex(const QString& path,
                    const QString& encodingOverride = QString(),
                    const std::atomic_bool* canceled = nullptr,
                    QString* errorOut = nullptr);
    void close();
    void releaseFileHandle();
    bool reopenFileHandle(QString* errorOut = nullptr);

    bool isOpen() const;
    QString filePath() const { return filePath_; }
    quint64 fileSize() const { return fileSize_; }
    quint64 totalLines() const { return totalLines_; }
    quint64 bomBytes() const { return bomBytes_; }
    textcodec::Encoding encoding() const { return encoding_; }
    const QVector<quint64>& checkpoints() const { return checkpoints_; }

    quint64 openCount() const { return openCount_; }
    void resetOpenCount() { openCount_ = 0; }
    int cachedPageCount() const;

    bool readLine(quint64 lineIndex0, PagedLineInfo* out) const;
    quint64 lineForByteOffset(quint64 byteOffset) const;
    quint64 byteOffsetForLine(quint64 lineIndex0) const;

    QString copyRange(quint64 startLine0,
                      int startCol,
                      quint64 endLine0,
                      int endCol,
                      qint64 maxBytes = 8ll * 1024ll * 1024ll,
                      bool* truncatedOut = nullptr) const;

    static PagedFindMatch findStreaming(const QString& path,
                                        textcodec::Encoding encoding,
                                        quint64 bomBytes,
                                        quint64 fileSize,
                                        const QVector<quint64>& checkpoints,
                                        quint64 totalLines,
                                        quint64 startLine0,
                                        int startCol,
                                        const PagedFindOptions& options,
                                        const std::atomic_bool& canceled);

private:
    struct CachedPage {
        quint64 pageIndex = 0;
        quint64 lruTick = 0;
        QVector<PagedLineInfo> lines;
    };

    const CachedPage* fetchPage(quint64 pageIndex) const;
    bool decodePageFromFile(QFile& file, quint64 pageIndex, CachedPage* out) const;

    QString filePath_;
    textcodec::Encoding encoding_ = textcodec::Encoding::Utf8;
    quint64 fileSize_ = 0;
    quint64 bomBytes_ = 0;
    quint64 totalLines_ = 0;
    QVector<quint64> checkpoints_;

    mutable std::mutex ioMutex_;
    mutable QFile file_;
    mutable quint64 openCount_ = 0;
    mutable quint64 lruCounter_ = 0;
    mutable QVector<CachedPage> cache_;
};

} // namespace textwindow

#endif // BFC_PAGEDTEXTINDEX_H
