#include "atomicdocumentwriter.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

QString cn(const char* value)
{
    return QString::fromUtf8(value);
}

QString friendlyWriteError(const QString& path, const QSaveFile& file)
{
    const QFileInfo info(path);
    if (!info.dir().exists()) {
        return cn("保存失败：目标文件夹不存在。");
    }
    const QString detail = file.errorString().trimmed();
    if (!detail.isEmpty()) {
        return cn("无法保存文件，请检查写入权限或确认文件未被其他程序占用（%1）。").arg(detail);
    }
    return cn("无法保存文件，请检查写入权限或确认文件未被其他程序占用。");
}

bool hashFilePrefix(const QString& path,
                    quint64 maxHashBytes,
                    QByteArray* outHash,
                    QByteArray* outSample,
                    QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = cn("无法读取文件，请检查权限或确认文件未被占用。");
        }
        return false;
    }
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    QByteArray sample;
    constexpr int kSampleLimit = 64 * 1024;
    quint64 totalRead = 0;
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(64 * 1024);
        if (chunk.isEmpty()) {
            if (file.error() != QFile::NoError) {
                if (error) {
                    *error = cn("读取文件失败，请重试。");
                }
                return false;
            }
            break;
        }
        if (sample.size() < kSampleLimit) {
            const int take = qMin(chunk.size(), kSampleLimit - sample.size());
            sample.append(chunk.constData(), take);
        }
        totalRead += static_cast<quint64>(chunk.size());
        if (maxHashBytes == 0 || totalRead <= maxHashBytes) {
            hasher.addData(chunk);
        } else {
            if (outHash) {
                outHash->clear();
            }
            if (outSample) {
                *outSample = sample;
            }
            return true;
        }
    }
    if (outHash) {
        *outHash = hasher.result();
    }
    if (outSample) {
        *outSample = sample;
    }
    return true;
}

} // namespace

namespace atomicwriter {

bool readBoundedFile(const QString& path,
                     qint64 maxBytes,
                     QByteArray* dataOut,
                     QString* error)
{
    if (!dataOut || maxBytes <= 0 || path.trimmed().isEmpty()) {
        if (error) {
            *error = cn("有界读取参数无效。");
        }
        return false;
    }
    dataOut->clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = cn("无法读取文件：%1").arg(file.errorString());
        }
        return false;
    }
    const qint64 knownSize = file.size();
    if (knownSize > maxBytes) {
        if (error) {
            *error = cn("文件体积超出安全读取上限。");
        }
        return false;
    }
    QByteArray buffer;
    if (knownSize > 0 && knownSize <= 16ll * 1024ll * 1024ll) {
        buffer.reserve(static_cast<qsizetype>(knownSize));
    }
    constexpr qint64 kChunkSize = 64ll * 1024ll;
    qint64 totalRead = 0;
    while (true) {
        const qint64 remaining = maxBytes - totalRead;
        const qint64 toRead = (remaining < kChunkSize) ? (remaining + 1) : kChunkSize;
        const QByteArray chunk = file.read(toRead);
        if (chunk.isEmpty()) {
            if (file.error() != QFile::NoError) {
                if (error) {
                    *error = cn("读取文件失败：%1").arg(file.errorString());
                }
                return false;
            }
            break;
        }
        totalRead += chunk.size();
        if (totalRead > maxBytes) {
            if (error) {
                *error = cn("文件体积超出安全读取上限。");
            }
            return false;
        }
        buffer.append(chunk);
    }
    if (file.error() != QFile::NoError) {
        if (error) {
            *error = cn("读取文件失败：%1").arg(file.errorString());
        }
        return false;
    }
    *dataOut = std::move(buffer);
    return true;
}

bool captureSnapshot(const QString& path,
                     FileSnapshot* out,
                     QString* error,
                     quint64 maxHashBytes)
{
    if (!out || path.trimmed().isEmpty()) {
        if (error) {
            *error = cn("保存快照参数无效。");
        }
        return false;
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (error) {
            *error = cn("目标文件不存在或无法访问。");
        }
        return false;
    }
    QByteArray hash;
    QByteArray sample;
    if (!hashFilePrefix(path, maxHashBytes, &hash, &sample, error)) {
        return false;
    }

    textcodec::Encoding encoding = textcodec::Encoding::Utf8;
    bool hasBom = false;
    const bool isPrefix = static_cast<quint64>(sample.size()) < static_cast<quint64>(info.size());
    textcodec::detectEncoding(sample, &encoding, &hasBom, isPrefix);

    QString decodedSample;
    if (!textcodec::decodeBytes(sample, &decodedSample)) {
        decodedSample = textcodec::decodePreview(sample, isPrefix);
    }
    QByteArray lineEnding = textcodec::detectLineEnding(decodedSample);
    if (lineEnding.isEmpty()) {
        lineEnding = QByteArrayLiteral("\n");
    }

    FileSnapshot snap;
    snap.path = info.absoluteFilePath();
    snap.sha256 = hash;
    snap.size = info.size();
    snap.modified = info.lastModified();
    snap.encoding = encoding;
    snap.hasBom = hasBom;
    snap.lineEnding = lineEnding;
    snap.valid = true;
    *out = snap;
    return true;
}

bool verifySnapshotUnchanged(const FileSnapshot& snapshot, QString* error)
{
    if (!snapshot.valid || snapshot.path.isEmpty()) {
        return true;
    }
    const QFileInfo info(snapshot.path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (error) {
            *error = cn("文件已被外部删除或移动，请重新加载后再保存。");
        }
        return false;
    }
    if (info.size() != snapshot.size) {
        if (error) {
            *error = cn("文件已在外部发生变化，为避免覆盖他人更改已取消保存，请重新加载。");
        }
        return false;
    }
    if (!snapshot.sha256.isEmpty()) {
        QByteArray currentHash;
        if (!hashFilePrefix(snapshot.path, 0, &currentHash, nullptr, error)) {
            return false;
        }
        if (currentHash != snapshot.sha256) {
            if (error) {
                *error = cn("文件已在外部发生变化，为避免覆盖他人更改已取消保存，请重新加载。");
            }
            return false;
        }
    } else if (info.lastModified() != snapshot.modified) {
        if (error) {
            *error = cn("文件已在外部发生变化，为避免覆盖他人更改已取消保存，请重新加载。");
        }
        return false;
    }
    return true;
}

bool writeBytes(const QString& path, const QByteArray& bytes, QString* error)
{
    return writeBytes(path, bytes, nullptr, nullptr, error);
}

bool writeBytes(const QString& path,
                const QByteArray& bytes,
                const FileSnapshot* expectedSnapshot,
                FileSnapshot* updatedSnapshot,
                QString* error)
{
    if (path.trimmed().isEmpty()) {
        if (error) {
            *error = cn("目标保存路径为空。");
        }
        return false;
    }
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!verifySnapshotUnchanged(*expectedSnapshot, error)) {
            return false;
        }
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = friendlyWriteError(path, file);
        }
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        if (error) {
            *error = friendlyWriteError(path, file);
        }
        return false;
    }
    if (!file.commit()) {
        if (error) {
            *error = friendlyWriteError(path, file);
        }
        return false;
    }
    if (updatedSnapshot) {
        const QFileInfo info(path);
        FileSnapshot refreshed = *updatedSnapshot;
        refreshed.path = info.absoluteFilePath();
        refreshed.sha256 = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
        refreshed.size = bytes.size();
        refreshed.modified = info.lastModified();
        refreshed.valid = true;
        *updatedSnapshot = refreshed;
    }
    return true;
}

bool writeStream(const QString& path,
                 const StreamWriter& writer,
                 const FileSnapshot* expectedSnapshot,
                 QString* error)
{
    if (path.trimmed().isEmpty() || !writer) {
        if (error) {
            *error = cn("目标保存路径为空。");
        }
        return false;
    }
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!verifySnapshotUnchanged(*expectedSnapshot, error)) {
            return false;
        }
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = friendlyWriteError(path, file);
        }
        return false;
    }
    QString writerErr;
    if (!writer(file, &writerErr)) {
        file.cancelWriting();
        if (error) {
            *error = writerErr.isEmpty() ? friendlyWriteError(path, file) : writerErr;
        }
        return false;
    }
    if (!file.commit()) {
        if (error) {
            *error = friendlyWriteError(path, file);
        }
        return false;
    }
    return true;
}

bool writeTextWithEncoding(const QString& path,
                           const QString& text,
                           textcodec::Encoding encoding,
                           bool hasBom,
                           const QByteArray& lineEnding,
                           QString* error)
{
    QChar badChar;
    if (!textcodec::canEncodeLosslessly(text, encoding, &badChar)) {
        if (error) {
            *error = QString::fromUtf8("当前内容包含目标编码 %1 无法无损表示的字符（U+%2），已中止写入以避免数据损坏。")
                         .arg(textcodec::encodingName(encoding),
                              QString::number(badChar.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0')));
        }
        return false;
    }
    const QByteArray eol = lineEnding.isEmpty() ? QByteArrayLiteral("\n") : lineEnding;
    const QByteArray encoded = textcodec::encodeText(text, encoding, hasBom, eol);
    return writeBytes(path, encoded, error);
}

bool writeTextDocument(const QString& path,
                       const QString& text,
                       const FileSnapshot* expectedSnapshot,
                       FileSnapshot* updatedSnapshot,
                       QString* error)
{
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!verifySnapshotUnchanged(*expectedSnapshot, error)) {
            return false;
        }
    }

    textcodec::Encoding encoding = textcodec::Encoding::Utf8;
    bool hasBom = false;
    QByteArray lineEnding = QByteArrayLiteral("\n");
    if (expectedSnapshot && expectedSnapshot->valid) {
        encoding = expectedSnapshot->encoding;
        hasBom = expectedSnapshot->hasBom;
        lineEnding = expectedSnapshot->lineEnding.isEmpty()
            ? QByteArrayLiteral("\n")
            : expectedSnapshot->lineEnding;
    }

    QChar badChar;
    if (!textcodec::canEncodeLosslessly(text, encoding, &badChar)) {
        if (error) {
            *error = QString::fromUtf8("当前内容包含原编码 %1 无法无损表示的字符（U+%2），已中止写入以避免数据损坏。")
                         .arg(textcodec::encodingName(encoding),
                              QString::number(badChar.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0')));
        }
        return false;
    }

    const QByteArray encoded = textcodec::encodeText(text, encoding, hasBom, lineEnding);
    if (!writeBytes(path, encoded, error)) {
        return false;
    }

    if (updatedSnapshot) {
        const QFileInfo info(path);
        FileSnapshot refreshed;
        refreshed.path = info.absoluteFilePath();
        refreshed.sha256 = QCryptographicHash::hash(encoded, QCryptographicHash::Sha256);
        refreshed.size = encoded.size();
        refreshed.modified = info.lastModified();
        refreshed.encoding = encoding;
        refreshed.hasBom = hasBom;
        refreshed.lineEnding = lineEnding;
        refreshed.valid = true;
        *updatedSnapshot = refreshed;
    }
    return true;
}

} // namespace atomicwriter
