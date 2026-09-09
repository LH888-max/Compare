#include "filereplacer.h"

#include "maskedpattern.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>

namespace binreplace {

namespace {

const qint64 kDefaultBlockSize = 8ll * 1024ll * 1024ll;
const int kMaximumPatternSize = 1024 * 1024;

bool writeAll(QIODevice* output, const QByteArray& data)
{
    qint64 written = 0;
    while (written < data.size()) {
        const qint64 count = output->write(data.constData() + written,
                                           data.size() - written);
        if (count <= 0) return false;
        written += count;
    }
    return true;
}

} // namespace

ReplaceResult::ReplaceResult()
    : ok(false),
      canceled(false),
      fileSize(0),
      bytesProcessed(0),
      replacements(0)
{
}

ReplaceResult replaceAllInFile(const QString& path,
                               const QByteArray& pattern,
                               const QByteArray& replacement,
                               quint64 startOffset,
                               quint64 endOffset,
                               qint64 blockSize,
                               CancelCallback shouldCancel,
                               ProgressCallback onProgress)
{
    return replaceAllInFileMasked(path, pattern, QByteArray(), replacement,
                                  startOffset, endOffset, blockSize,
                                  shouldCancel, onProgress);
}

ReplaceResult replaceAllInFileMasked(const QString& path,
                                     const QByteArray& pattern,
                                     const QByteArray& mask,
                                     const QByteArray& replacement,
                                     quint64 startOffset,
                                     quint64 endOffset,
                                     qint64 blockSize,
                                     CancelCallback shouldCancel,
                                     ProgressCallback onProgress)
{
    ReplaceResult result;
    if (path.isEmpty()) {
        result.error = QStringLiteral("Replacement file path is empty");
        return result;
    }
    if (pattern.isEmpty()) {
        result.error = QStringLiteral("Replacement pattern is empty");
        return result;
    }
    if (!mask.isEmpty() && mask.size() != pattern.size()) {
        result.error = QStringLiteral("Replacement mask length differs from pattern length");
        return result;
    }
    if (pattern.size() > kMaximumPatternSize) {
        result.error = QStringLiteral("Replacement pattern exceeds 1 MiB");
        return result;
    }
    if (replacement.size() > kMaximumPatternSize) {
        result.error = QStringLiteral("Replacement data exceeds 1 MiB");
        return result;
    }

    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Cannot open replacement file");
        return result;
    }
    const qint64 signedSize = input.size();
    if (signedSize < 0) {
        result.error = QStringLiteral("Cannot read replacement file size");
        return result;
    }
    result.fileSize = static_cast<quint64>(signedSize);
    const quint64 rangeEnd = endOffset == 0 ? result.fileSize
                                            : qMin(endOffset, result.fileSize);
    if (startOffset > rangeEnd) {
        result.error = QStringLiteral("Replacement start offset exceeds replacement range");
        return result;
    }

    const QFileInfo initialInfo(path);
    const QDateTime initialModified = initialInfo.lastModified();
    const qint64 ioBlockSize = blockSize > 0 ? blockSize : kDefaultBlockSize;
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
        result.error = QStringLiteral("Cannot create atomic replacement file");
        return result;
    }

    const auto canceled = [&]() {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            result.error = QStringLiteral("Canceled");
            output.cancelWriting();
            return true;
        }
        return false;
    };
    const auto publishProgress = [&]() {
        if (onProgress)
            onProgress(result.fileSize, result.bytesProcessed, result.replacements);
    };
    const auto copyBytes = [&](quint64 count) {
        quint64 remaining = count;
        while (remaining > 0) {
            if (canceled()) return false;
            const qint64 want = static_cast<qint64>(
                qMin(remaining, static_cast<quint64>(ioBlockSize)));
            const QByteArray data = input.read(want);
            if (data.size() != want || !writeAll(&output, data)) {
                result.error = QStringLiteral("Error while copying replacement file");
                output.cancelWriting();
                return false;
            }
            remaining -= static_cast<quint64>(data.size());
            result.bytesProcessed += static_cast<quint64>(data.size());
            publishProgress();
        }
        return true;
    };

    if (!copyBytes(startOffset)) return result;

    QByteArray pending;
    quint64 position = startOffset;
    while (position < rangeEnd) {
        if (canceled()) return result;
        const quint64 remaining = rangeEnd - position;
        const qint64 want = static_cast<qint64>(
            qMin(remaining, static_cast<quint64>(ioBlockSize)));
        const QByteArray chunk = input.read(want);
        if (chunk.size() != want) {
            result.error = QStringLiteral("Error while reading replacement range");
            output.cancelWriting();
            return result;
        }
        pending += chunk;
        position += static_cast<quint64>(chunk.size());

        const bool finalChunk = position == rangeEnd;
        const int startLimit = pending.size() >= pattern.size()
            ? pending.size() - pattern.size() + 1
            : 0;
        int cursor = 0;
        while (cursor < startLimit) {
            const int match = binpattern::findForward(pending, pattern, mask,
                                                      cursor, startLimit);
            if (match < 0 || match >= startLimit) break;
            if (!writeAll(&output, pending.mid(cursor, match - cursor))
                    || !writeAll(&output, replacement)) {
                result.error = QStringLiteral("Error while writing replacement range");
                output.cancelWriting();
                return result;
            }
            ++result.replacements;
            cursor = match + pattern.size();
        }

        const int consume = finalChunk ? pending.size() : (std::max)(startLimit, cursor);
        if (!writeAll(&output, pending.mid(cursor, consume - cursor))) {
            result.error = QStringLiteral("Error while writing replacement range");
            output.cancelWriting();
            return result;
        }
        pending.remove(0, consume);
        result.bytesProcessed = position;
        publishProgress();
    }

    if (result.replacements == 0) {
        output.cancelWriting();
        result.ok = true;
        return result;
    }
    if (!copyBytes(result.fileSize - rangeEnd)) return result;
    if (canceled()) return result;

    input.close();
    const QFileInfo currentInfo(path);
    if (currentInfo.size() != signedSize || currentInfo.lastModified() != initialModified) {
        result.error = QStringLiteral("Replacement file changed during processing");
        output.cancelWriting();
        return result;
    }
    if (!output.commit()) {
        result.error = QStringLiteral("Cannot commit atomic replacement file: ")
            + output.errorString();
        return result;
    }
    result.bytesProcessed = result.fileSize;
    result.ok = true;
    publishProgress();
    return result;
}

} // namespace binreplace
