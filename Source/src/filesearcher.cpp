#include "filesearcher.h"

#include "maskedpattern.h"

#include <QFile>

#include <algorithm>
#include <limits>

namespace binsearch {

namespace {

const qint64 kDefaultBlockSize = 8ll * 1024ll * 1024ll;

} // namespace

SearchResult::SearchResult()
    : ok(false),
      canceled(false),
      found(false),
      offset(0),
      totalBytes(0),
      bytesScanned(0)
{
}

SearchResult searchFile(const QString& path,
                        const QByteArray& pattern,
                        quint64 startOffset,
                        quint64 endOffset,
                        qint64 blockSize,
                        CancelCallback shouldCancel,
                        ProgressCallback onProgress)
{
    return searchFileMasked(path, pattern, QByteArray(), startOffset, endOffset,
                            blockSize, shouldCancel, onProgress);
}

SearchResult searchFileMasked(const QString& path,
                              const QByteArray& pattern,
                              const QByteArray& mask,
                              quint64 startOffset,
                              quint64 endOffset,
                              qint64 blockSize,
                              CancelCallback shouldCancel,
                              ProgressCallback onProgress)
{
    SearchResult result;
    if (path.isEmpty()) {
        result.error = QStringLiteral("Search file path is empty");
        return result;
    }
    if (pattern.isEmpty()) {
        result.error = QStringLiteral("Search pattern is empty");
        return result;
    }
    if (!mask.isEmpty() && mask.size() != pattern.size()) {
        result.error = QStringLiteral("Search mask length differs from pattern length");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Cannot open search file");
        return result;
    }

    const qint64 signedSize = file.size();
    if (signedSize < 0) {
        result.error = QStringLiteral("Cannot read search file size");
        return result;
    }
    const quint64 fileSize = static_cast<quint64>(signedSize);
    const quint64 rangeEnd = endOffset == 0 ? fileSize : qMin(endOffset, fileSize);
    if (startOffset > rangeEnd) {
        result.error = QStringLiteral("Search start offset exceeds search range");
        return result;
    }
    if (startOffset > static_cast<quint64>((std::numeric_limits<qint64>::max)())
        || !file.seek(static_cast<qint64>(startOffset))) {
        result.error = QStringLiteral("Cannot seek to search start offset");
        return result;
    }

    result.totalBytes = rangeEnd - startOffset;
    const qint64 readBlockSize = blockSize > 0 ? blockSize : kDefaultBlockSize;
    QByteArray overlap;
    quint64 position = startOffset;

    while (position < rangeEnd) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            result.error = QStringLiteral("Canceled");
            return result;
        }

        const quint64 remaining = rangeEnd - position;
        const qint64 want = static_cast<qint64>(qMin(remaining, static_cast<quint64>(readBlockSize)));
        const QByteArray chunk = file.read(want);
        if (chunk.size() != want) {
            result.error = QStringLiteral("Error while reading search file");
            return result;
        }

        const QByteArray data = overlap + chunk;
        const quint64 dataOffset = position - static_cast<quint64>(overlap.size());
        const int startLimit = data.size() >= pattern.size()
            ? data.size() - pattern.size() + 1
            : 0;
        const int index = binpattern::findForward(data, pattern, mask, 0, startLimit);
        if (index >= 0) {
            const quint64 matchOffset = dataOffset + static_cast<quint64>(index);
            const quint64 matchEnd = matchOffset + static_cast<quint64>(pattern.size());
            if (matchEnd >= matchOffset && matchEnd <= rangeEnd) {
                result.found = true;
                result.offset = matchOffset;
                result.bytesScanned = matchEnd - startOffset;
                result.ok = true;
                if (onProgress) {
                    onProgress(result.totalBytes, result.bytesScanned);
                }
                return result;
            }
        }

        position += static_cast<quint64>(chunk.size());
        result.bytesScanned = position - startOffset;
        const int overlapBytes = qMin(pattern.size() - 1, data.size());
        overlap = overlapBytes > 0 ? data.right(overlapBytes) : QByteArray();
        if (onProgress) {
            onProgress(result.totalBytes, result.bytesScanned);
        }
    }

    result.ok = true;
    return result;
}

SearchResult searchFileBackward(const QString& path,
                                const QByteArray& pattern,
                                quint64 startOffset,
                                quint64 endOffset,
                                qint64 blockSize,
                                CancelCallback shouldCancel,
                                ProgressCallback onProgress)
{
    return searchFileBackwardMasked(path, pattern, QByteArray(), startOffset,
                                    endOffset, blockSize, shouldCancel, onProgress);
}

SearchResult searchFileBackwardMasked(const QString& path,
                                      const QByteArray& pattern,
                                      const QByteArray& mask,
                                      quint64 startOffset,
                                      quint64 endOffset,
                                      qint64 blockSize,
                                      CancelCallback shouldCancel,
                                      ProgressCallback onProgress)
{
    SearchResult result;
    if (path.isEmpty()) {
        result.error = QStringLiteral("Search file path is empty");
        return result;
    }
    if (pattern.isEmpty()) {
        result.error = QStringLiteral("Search pattern is empty");
        return result;
    }
    if (!mask.isEmpty() && mask.size() != pattern.size()) {
        result.error = QStringLiteral("Search mask length differs from pattern length");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Cannot open search file");
        return result;
    }

    const qint64 signedSize = file.size();
    if (signedSize < 0) {
        result.error = QStringLiteral("Cannot read search file size");
        return result;
    }
    const quint64 fileSize = static_cast<quint64>(signedSize);
    const quint64 rangeEnd = endOffset == 0 ? fileSize : qMin(endOffset, fileSize);
    if (startOffset > rangeEnd) {
        result.error = QStringLiteral("Search start offset exceeds search range");
        return result;
    }

    result.totalBytes = rangeEnd - startOffset;
    const qint64 readBlockSize = blockSize > 0 ? blockSize : kDefaultBlockSize;
    QByteArray overlap;
    quint64 position = rangeEnd;

    while (position > startOffset) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            result.error = QStringLiteral("Canceled");
            return result;
        }

        const quint64 available = position - startOffset;
        const quint64 readBytes = qMin(available, static_cast<quint64>(readBlockSize));
        const quint64 chunkStart = position - readBytes;
        if (chunkStart > static_cast<quint64>((std::numeric_limits<qint64>::max)())
            || !file.seek(static_cast<qint64>(chunkStart))) {
            result.error = QStringLiteral("Cannot seek in search file");
            return result;
        }

        const QByteArray chunk = file.read(static_cast<qint64>(readBytes));
        if (chunk.size() != static_cast<qint64>(readBytes)) {
            result.error = QStringLiteral("Error while reading search file");
            return result;
        }

        const QByteArray data = chunk + overlap;
        const int maximumStart = qMin(chunk.size() - 1,
                                      data.size() - pattern.size());
        const int index = binpattern::findBackward(data, pattern, mask, maximumStart);
        if (index >= 0) {
            const quint64 matchOffset = chunkStart + static_cast<quint64>(index);
            const quint64 matchEnd = matchOffset + static_cast<quint64>(pattern.size());
            if (matchEnd >= matchOffset && matchOffset >= startOffset && matchEnd <= rangeEnd) {
                result.found = true;
                result.offset = matchOffset;
                result.bytesScanned = rangeEnd - chunkStart;
                result.ok = true;
                if (onProgress) {
                    onProgress(result.totalBytes, result.bytesScanned);
                }
                return result;
            }
        }

        position = chunkStart;
        result.bytesScanned = rangeEnd - position;
        const int overlapBytes = qMin(pattern.size() - 1, data.size());
        overlap = overlapBytes > 0 ? data.left(overlapBytes) : QByteArray();
        if (onProgress) {
            onProgress(result.totalBytes, result.bytesScanned);
        }
    }

    result.ok = true;
    return result;
}

} // namespace binsearch
