#include "filereplacer.h"

#include "atomicdocumentwriter.h"
#include "maskedpattern.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>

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
    return replaceMasked(path, pattern, QByteArray(), replacement,
                         startOffset, endOffset, blockSize,
                         shouldCancel, onProgress);
}

ReplaceResult replaceMasked(const QString& path,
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
        result.error = QString::fromUtf8("替换文件路径为空。");
        return result;
    }
    if (pattern.isEmpty()) {
        result.error = QString::fromUtf8("查找内容为空。");
        return result;
    }
    if (!mask.isEmpty() && mask.size() != pattern.size()) {
        result.error = QString::fromUtf8("通配掩码长度与查找内容不一致。");
        return result;
    }
    if (pattern.size() > kMaximumPatternSize) {
        result.error = QString::fromUtf8("查找内容超过 1 MiB 上限。");
        return result;
    }
    if (replacement.size() > kMaximumPatternSize) {
        result.error = QString::fromUtf8("替换数据超过 1 MiB 上限。");
        return result;
    }

    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
        result.error = QString::fromUtf8("无法打开待替换文件。");
        return result;
    }
    const qint64 signedSize = input.size();
    if (signedSize < 0) {
        result.error = QString::fromUtf8("无法读取待替换文件大小。");
        return result;
    }
    result.fileSize = static_cast<quint64>(signedSize);
    const quint64 rangeEnd = endOffset == 0 ? result.fileSize
                                            : qMin(endOffset, result.fileSize);
    if (startOffset > rangeEnd) {
        result.error = QString::fromUtf8("替换起始偏移超出替换范围。");
        return result;
    }

    const QFileInfo initialInfo(path);
    const QDateTime initialModified = initialInfo.lastModified();
    const qint64 ioBlockSize = blockSize > 0 ? blockSize : kDefaultBlockSize;
    bool noChanges = false;
    QString writeErr;

    const bool committed = atomicwriter::writeStream(
        path,
        [&](QIODevice& output, QString* writerError) -> bool {
            const auto canceled = [&]() {
                if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    result.error = QString::fromUtf8("替换已取消。");
                    if (writerError) *writerError = result.error;
                    return true;
                }
                return false;
            };
            const auto publishProgress = [&]() {
                if (onProgress) {
                    onProgress(result.fileSize, result.bytesProcessed, result.replacements);
                }
            };
            const auto copyBytes = [&](quint64 count) {
                quint64 remaining = count;
                while (remaining > 0) {
                    if (canceled()) return false;
                    const qint64 want = static_cast<qint64>(
                        qMin(remaining, static_cast<quint64>(ioBlockSize)));
                    const QByteArray data = input.read(want);
                    if (data.size() != want || !writeAll(&output, data)) {
                        result.error = QString::fromUtf8("复制待替换文件内容时发生错误。");
                        if (writerError) *writerError = result.error;
                        return false;
                    }
                    remaining -= static_cast<quint64>(data.size());
                    result.bytesProcessed += static_cast<quint64>(data.size());
                    publishProgress();
                }
                return true;
            };

            if (!copyBytes(startOffset)) return false;

            QByteArray pending;
            quint64 position = startOffset;
            while (position < rangeEnd) {
                if (canceled()) return false;
                const quint64 remaining = rangeEnd - position;
                const qint64 want = static_cast<qint64>(
                    qMin(remaining, static_cast<quint64>(ioBlockSize)));
                const QByteArray chunk = input.read(want);
                if (chunk.size() != want) {
                    result.error = QString::fromUtf8("读取替换范围数据时发生错误。");
                    if (writerError) *writerError = result.error;
                    return false;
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
                        result.error = QString::fromUtf8("写入替换数据时发生错误。");
                        if (writerError) *writerError = result.error;
                        return false;
                    }
                    ++result.replacements;
                    cursor = match + pattern.size();
                }

                const int consume = finalChunk ? pending.size() : (std::max)(startLimit, cursor);
                if (!writeAll(&output, pending.mid(cursor, consume - cursor))) {
                    result.error = QString::fromUtf8("写入替换数据时发生错误。");
                    if (writerError) *writerError = result.error;
                    return false;
                }
                pending.remove(0, consume);
                result.bytesProcessed = position;
                publishProgress();
            }

            if (result.replacements == 0) {
                noChanges = true;
                return false;
            }
            if (!copyBytes(result.fileSize - rangeEnd)) return false;
            if (canceled()) return false;

            input.close();
            const QFileInfo currentInfo(path);
            if (currentInfo.size() != signedSize || currentInfo.lastModified() != initialModified) {
                result.error = QString::fromUtf8("文件在替换过程中已被外部修改。");
                if (writerError) *writerError = result.error;
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);

    if (noChanges) {
        result.error.clear();
        result.ok = true;
        return result;
    }
    if (!committed) {
        if (result.error.isEmpty()) {
            result.error = writeErr.isEmpty()
                ? QString::fromUtf8("保存替换结果失败。")
                : writeErr;
        }
        return result;
    }
    result.bytesProcessed = result.fileSize;
    result.ok = true;
    if (onProgress) {
        onProgress(result.fileSize, result.bytesProcessed, result.replacements);
    }
    return result;
}

} // namespace binreplace
