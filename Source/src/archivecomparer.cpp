#include "archivecomparer.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QProcess>
#include <QStandardPaths>
#include <QTextCodec>
#include <QTimeZone>
#include <QtZlib/zlib.h>
#include <private/qzipreader_p.h>

namespace {
inline uLong calcCrc32(uLong crc, const Bytef* buf, uInt len)
{
    return crc32(crc, buf, len);
}
} // namespace
#ifdef crc32
#undef crc32
#endif

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>

namespace {

const quint32 kEndSignature = 0x06054b50u;
const quint32 kZip64EndSig = 0x06064b50u;
const quint32 kZip64LocatorSig = 0x07064b50u;
const quint32 kCentralSignature = 0x02014b50u;
// Keep metadata-only archive comparison bounded even when the central
// directory advertises a very large number of entries.
const quint64 kMaxEntries = 1000000ull;
const quint64 kMaxDirectoryBytes = 256ull * 1024ull * 1024ull;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

quint16 little16(const QByteArray& data, int offset)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint16>(bytes[0])
        | (static_cast<quint16>(bytes[1]) << 8);
}

quint32 little32(const QByteArray& data, int offset)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint32>(bytes[0])
        | (static_cast<quint32>(bytes[1]) << 8)
        | (static_cast<quint32>(bytes[2]) << 16)
        | (static_cast<quint32>(bytes[3]) << 24);
}

quint64 little64(const QByteArray& data, int offset)
{
    return static_cast<quint64>(little32(data, offset))
        | (static_cast<quint64>(little32(data, offset + 4)) << 32);
}

bool readAt(QFile* file, quint64 offset, qint64 size, QByteArray* data)
{
    if (offset > static_cast<quint64>((std::numeric_limits<qint64>::max)())
        || size < 0
        || !file->seek(static_cast<qint64>(offset))) {
        return false;
    }
    *data = file->read(size);
    return data->size() == size;
}

struct DirectoryInfo {
    quint64 entryCount;
    quint64 directorySize;
    quint64 directoryOffset;
};

bool findDirectory(QFile* file, DirectoryInfo* info, QString* error)
{
    const qint64 fileSize = file->size();
    if (fileSize < 22) {
        *error = text("ZIP 文件太小，缺少中央目录结束记录。");
        return false;
    }
    const qint64 tailSize = qMin<qint64>(fileSize, 65535ll + 22ll);
    QByteArray tail;
    if (!readAt(file, static_cast<quint64>(fileSize - tailSize), tailSize, &tail)) {
        *error = text("无法读取 ZIP 文件尾部。");
        return false;
    }

    int endIndex = -1;
    for (int index = tail.size() - 22; index >= 0; --index) {
        if (little32(tail, index) != kEndSignature) {
            continue;
        }
        const int commentLength = little16(tail, index + 20);
        if (index + 22 + commentLength == tail.size()) {
            endIndex = index;
            break;
        }
    }
    if (endIndex < 0) {
        *error = text("找不到 ZIP 中央目录结束记录。");
        return false;
    }
    const quint64 endOffset = static_cast<quint64>(fileSize - tailSize + endIndex);
    const quint16 diskNumber = little16(tail, endIndex + 4);
    const quint16 directoryDisk = little16(tail, endIndex + 6);
    const quint16 entriesOnDisk = little16(tail, endIndex + 8);
    const quint16 entryCount = little16(tail, endIndex + 10);
    const quint32 directorySize = little32(tail, endIndex + 12);
    const quint32 directoryOffset = little32(tail, endIndex + 16);
    if (diskNumber != 0 || directoryDisk != 0 || entriesOnDisk != entryCount) {
        *error = text("暂不支持跨卷 ZIP 文件。");
        return false;
    }

    const bool needsZip64 = entryCount == 0xffffu
        || directorySize == 0xffffffffu
        || directoryOffset == 0xffffffffu;
    if (!needsZip64) {
        info->entryCount = entryCount;
        info->directorySize = directorySize;
        info->directoryOffset = directoryOffset;
    } else {
        if (endOffset < 20) {
            *error = text("ZIP64 文件缺少定位记录。");
            return false;
        }
        QByteArray locator;
        if (!readAt(file, endOffset - 20, 20, &locator)
            || little32(locator, 0) != kZip64LocatorSig) {
            *error = text("ZIP64 定位记录无效。");
            return false;
        }
        if (little32(locator, 4) != 0 || little32(locator, 16) != 1) {
            *error = text("暂不支持跨卷 ZIP64 文件。");
            return false;
        }
        const quint64 zip64EndOffset = little64(locator, 8);
        QByteArray zip64End;
        if (!readAt(file, zip64EndOffset, 56, &zip64End)
            || little32(zip64End, 0) != kZip64EndSig
            || little64(zip64End, 4) < 44) {
            *error = text("ZIP64 中央目录结束记录无效。");
            return false;
        }
        if (little32(zip64End, 16) != 0 || little32(zip64End, 20) != 0
            || little64(zip64End, 24) != little64(zip64End, 32)) {
            *error = text("暂不支持跨卷 ZIP64 文件。");
            return false;
        }
        info->entryCount = little64(zip64End, 32);
        info->directorySize = little64(zip64End, 40);
        info->directoryOffset = little64(zip64End, 48);
    }

    const quint64 archiveSize = static_cast<quint64>(fileSize);
    if (info->entryCount > kMaxEntries) {
        *error = text("ZIP 中央目录条目数量超过 1000000 项读取上限。");
        return false;
    }
    if (info->directorySize > kMaxDirectoryBytes) {
        *error = text("ZIP 中央目录超过 256 MiB 读取上限。");
        return false;
    }
    if (info->directoryOffset > archiveSize
        || info->directorySize > archiveSize - info->directoryOffset
        || info->entryCount > static_cast<quint64>((std::numeric_limits<int>::max)())) {
        *error = text("ZIP 中央目录范围或条目数量无效。");
        return false;
    }
    return true;
}

bool readZip64Extra(const QByteArray& extra,
                    bool needUncompressed,
                    bool needCompressed,
                    bool needOffset,
                    bool needDisk,
                    quint64* uncompressed,
                    quint64* compressed,
                    quint64* offset,
                    QString* error)
{
    int position = 0;
    while (position + 4 <= extra.size()) {
        const quint16 identifier = little16(extra, position);
        const int size = little16(extra, position + 2);
        position += 4;
        if (size > extra.size() - position) {
            break;
        }
        if (identifier == 0x0001u) {
            int cursor = position;
            const int end = position + size;
            const auto take64 = [&](quint64* value) -> bool {
                if (cursor + 8 > end) {
                    return false;
                }
                *value = little64(extra, cursor);
                cursor += 8;
                return true;
            };
            if ((needUncompressed && !take64(uncompressed))
                || (needCompressed && !take64(compressed))
                || (needOffset && !take64(offset))) {
                *error = text("ZIP64 扩展字段长度不足。");
                return false;
            }
            if (needDisk) {
                if (cursor + 4 > end || little32(extra, cursor) != 0) {
                    *error = text("暂不支持跨卷 ZIP64 条目。");
                    return false;
                }
            }
            return true;
        }
        position += size;
    }
    if (needUncompressed || needCompressed || needOffset || needDisk) {
        *error = text("ZIP64 条目缺少必需的扩展字段。");
        return false;
    }
    return true;
}

QString decodePath(const QByteArray& bytes, quint16 flags)
{
    return textcodec::decodeZipName(bytes, flags);
}

bool readZipEntries(const QString& path,
                    const QString& phase,
                    QVector<archivecompare::ArchiveEntry>* entries,
                    QString* error,
                    archivecompare::CancelCallback shouldCancel,
                    archivecompare::ProgressCallback onProgress,
                    bool* canceled)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = text("无法打开 ZIP 文件：") + path;
        return false;
    }
    DirectoryInfo directory;
    if (!findDirectory(&file, &directory, error)) {
        return false;
    }
    quint64 position = directory.directoryOffset;
    const quint64 directoryEnd = directory.directoryOffset + directory.directorySize;
    archivecompare::ArchiveProgress progress;
    progress.phase = phase;
    progress.entriesTotal = directory.entryCount;
    for (quint64 index = 0; index < directory.entryCount; ++index) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        if (position > directoryEnd || directoryEnd - position < 46) {
            *error = text("ZIP 中央目录条目超出声明范围。");
            return false;
        }
        QByteArray fixed;
        if (!readAt(&file, position, 46, &fixed)
            || little32(fixed, 0) != kCentralSignature) {
            *error = text("ZIP 中央目录条目无效。");
            return false;
        }
        const quint16 nameLength = little16(fixed, 28);
        const quint16 extraLength = little16(fixed, 30);
        const quint16 commentLength = little16(fixed, 32);
        QByteArray variable;
        const qint64 variableSize = static_cast<qint64>(nameLength)
            + extraLength + commentLength;
        if (static_cast<quint64>(variableSize) > directoryEnd - position - 46) {
            *error = text("ZIP 中央目录可变字段超出声明范围。");
            return false;
        }
        if (!readAt(&file, position + 46, variableSize, &variable)) {
            *error = text("ZIP 中央目录可变字段读取失败。");
            return false;
        }

        archivecompare::ArchiveEntry entry;
        entry.flags = little16(fixed, 8);
        entry.compressionMethod = little16(fixed, 10);
        entry.dosTimestamp = (static_cast<quint32>(little16(fixed, 14)) << 16)
            | little16(fixed, 12);
        entry.crc32 = little32(fixed, 16);
        const quint32 compressed32 = little32(fixed, 20);
        const quint32 uncompressed32 = little32(fixed, 24);
        const quint16 diskStart = little16(fixed, 34);
        const quint32 offset32 = little32(fixed, 42);
        entry.compressedSize = compressed32;
        entry.uncompressedSize = uncompressed32;
        entry.localHeaderOffset = offset32;
        const QByteArray nameBytes = variable.left(nameLength);
        const QByteArray extra = variable.mid(nameLength, extraLength);
        if (!readZip64Extra(extra,
                            uncompressed32 == 0xffffffffu,
                            compressed32 == 0xffffffffu,
                            offset32 == 0xffffffffu,
                            diskStart == 0xffffu,
                            &entry.uncompressedSize,
                            &entry.compressedSize,
                            &entry.localHeaderOffset,
                            error)) {
            return false;
        }
        if (diskStart != 0 && diskStart != 0xffffu) {
            *error = text("暂不支持跨卷 ZIP 条目。");
            return false;
        }
        entry.path = decodePath(nameBytes, entry.flags);
        entry.path.replace(QLatin1Char('\\'), QLatin1Char('/'));
        entry.directory = entry.path.endsWith(QLatin1Char('/'));
        entries->append(entry);
        position += 46 + static_cast<quint64>(variableSize);
        progress.entriesProcessed = index + 1;
        if (onProgress) {
            onProgress(progress);
        }
    }
    if (position > directory.directoryOffset + directory.directorySize) {
        *error = text("ZIP 中央目录条目超出声明范围。");
        return false;
    }
    return true;
}

enum class ArchiveKind {
    Zip,
    Tar,
    Gzip,
    External
};

constexpr qint64 kStreamChunk = 64 * 1024;

quint32 unixToDosTime(qint64 secs)
{
    if (secs <= 0) return 0;
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::utc());
    if (!dt.isValid()) return 0;
    const QDate d = dt.date();
    const QTime t = dt.time();
    if (d.year() < 1980 || d.year() > 2107) return 0;
    const quint16 dosDate = static_cast<quint16>(((d.year() - 1980) << 9) | (d.month() << 5) | d.day());
    const quint16 dosTime = static_cast<quint16>((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
    return (static_cast<quint32>(dosDate) << 16) | dosTime;
}

bool isZeroBlock(const char* block)
{
    for (int i = 0; i < 512; ++i) {
        if (block[i] != 0) return false;
    }
    return true;
}

bool parseTarOctal(const char* field, int len, quint64* out)
{
    if (!out || len <= 0) return false;
    if ((static_cast<unsigned char>(field[0]) & 0x80u) != 0) {
        if (static_cast<unsigned char>(field[0]) != 0x80u) {
            return false;
        }
        quint64 val = 0;
        for (int i = 1; i < len; ++i) {
            const unsigned char byte = static_cast<unsigned char>(field[i]);
            if (val > ((std::numeric_limits<quint64>::max)() >> 8)) {
                return false;
            }
            val = (val << 8) | byte;
        }
        *out = val;
        return true;
    }
    int i = 0;
    while (i < len && (field[i] == ' ' || field[i] == '\0')) ++i;
    quint64 val = 0;
    bool hasDigit = false;
    while (i < len && field[i] >= '0' && field[i] <= '7') {
        hasDigit = true;
        val = (val << 3) | static_cast<quint64>(field[i] - '0');
        ++i;
    }
    if (!hasDigit) {
        *out = 0;
        return true;
    }
    *out = val;
    return true;
}

bool isValidTarHeader(const char* block)
{
    if (isZeroBlock(block)) return false;
    quint64 stored = 0;
    bool hasDigit = false;
    for (int i = 148; i < 156; ++i) {
        if (block[i] >= '0' && block[i] <= '7') {
            hasDigit = true;
            stored = (stored << 3) | static_cast<quint64>(block[i] - '0');
        }
    }
    if (!hasDigit) return false;
    quint64 unsignedSum = 0;
    qint64 signedSum = 0;
    for (int i = 0; i < 512; ++i) {
        const unsigned char u = (i >= 148 && i < 156) ? ' ' : static_cast<unsigned char>(block[i]);
        const signed char s = (i >= 148 && i < 156) ? ' ' : static_cast<signed char>(block[i]);
        unsignedSum += u;
        signedSum += s;
    }
    return stored == unsignedSum || (signedSum >= 0 && stored == static_cast<quint64>(signedSum));
}

ArchiveKind detectArchiveKind(const QString& path)
{
    QFile file(path);
    QByteArray head;
    if (file.open(QIODevice::ReadOnly)) {
        head = file.read(512);
    }
    if (head.size() >= 4) {
        const unsigned char b0 = static_cast<unsigned char>(head[0]);
        const unsigned char b1 = static_cast<unsigned char>(head[1]);
        const unsigned char b2 = static_cast<unsigned char>(head[2]);
        const unsigned char b3 = static_cast<unsigned char>(head[3]);
        if (b0 == 0x50 && b1 == 0x4b && ((b2 == 0x03 && b3 == 0x04)
            || (b2 == 0x05 && b3 == 0x06) || (b2 == 0x07 && b3 == 0x08))) {
            return ArchiveKind::Zip;
        }
        if (b0 == 0x1f && b1 == 0x8b) {
            return ArchiveKind::Gzip;
        }
        if (head.size() >= 6 && b0 == 0x37 && b1 == 0x7a && b2 == 0xbc && b3 == 0xaf
            && static_cast<unsigned char>(head[4]) == 0x27
            && static_cast<unsigned char>(head[5]) == 0x1c) {
            return ArchiveKind::External;
        }
        if (head.size() >= 6 && head.startsWith("Rar!\x1a\x07")) {
            return ArchiveKind::External;
        }
    }
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".7z")) || lower.endsWith(QLatin1String(".rar"))
        || lower.endsWith(QLatin1String(".tar.bz2")) || lower.endsWith(QLatin1String(".tbz2"))
        || lower.endsWith(QLatin1String(".tar.xz")) || lower.endsWith(QLatin1String(".txz"))
        || lower.endsWith(QLatin1String(".tar.zst"))) {
        return ArchiveKind::External;
    }
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".gz"))) {
        return ArchiveKind::Gzip;
    }
    if (lower.endsWith(QLatin1String(".tar"))
        || (head.size() == 512 && isValidTarHeader(head.constData()))) {
        return ArchiveKind::Tar;
    }
    return ArchiveKind::Zip;
}

class ByteStream {
public:
    virtual ~ByteStream() = default;
    virtual qint64 read(char* dst, qint64 maxLen,
                        archivecompare::CancelCallback shouldCancel,
                        bool* canceled,
                        QString* error) = 0;
    virtual bool finish(QString* error) { Q_UNUSED(error); return true; }
};

bool readExact(ByteStream& stream, char* dst, qint64 len,
               archivecompare::CancelCallback shouldCancel,
               bool* canceled, QString* error, qint64* gotOut)
{
    qint64 got = 0;
    while (got < len) {
        const qint64 n = stream.read(dst + got, len - got, shouldCancel, canceled, error);
        if (n < 0) return false;
        if (n == 0) break;
        got += n;
    }
    if (gotOut) *gotOut = got;
    return true;
}

class FileStream final : public ByteStream {
public:
    explicit FileStream(const QString& path) : file_(path) {}
    bool open(QString* error)
    {
        if (!file_.open(QIODevice::ReadOnly)) {
            if (error) *error = text("无法打开归档文件：") + file_.fileName();
            return false;
        }
        return true;
    }
    qint64 read(char* dst, qint64 maxLen,
                archivecompare::CancelCallback shouldCancel,
                bool* canceled, QString* error) override
    {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return -1;
        }
        const qint64 n = file_.read(dst, maxLen);
        if (n < 0) {
            if (error) *error = text("读取归档文件失败：") + file_.errorString();
            return -1;
        }
        return n;
    }

private:
    QFile file_;
};

class GzipStream final : public ByteStream {
public:
    explicit GzipStream(const QString& path) : file_(path) {}
    ~GzipStream() override
    {
        if (initialized_) inflateEnd(&zs_);
    }
    bool open(QString* error)
    {
        if (!file_.open(QIODevice::ReadOnly)) {
            if (error) *error = text("无法打开 GZIP 归档：") + file_.fileName();
            return false;
        }
        std::memset(&zs_, 0, sizeof(zs_));
        if (inflateInit2(&zs_, 16 + MAX_WBITS) != Z_OK) {
            if (error) *error = text("无法初始化 GZIP 解压器。");
            return false;
        }
        initialized_ = true;
        inBuf_.resize(static_cast<int>(kStreamChunk));
        return true;
    }
    qint64 read(char* dst, qint64 maxLen,
                archivecompare::CancelCallback shouldCancel,
                bool* canceled, QString* error) override
    {
        if (eof_) return 0;
        zs_.next_out = reinterpret_cast<Bytef*>(dst);
        zs_.avail_out = static_cast<uInt>(qMin<qint64>(maxLen, 1024 * 1024));
        while (zs_.avail_out > 0) {
            if (shouldCancel && shouldCancel()) {
                if (canceled) *canceled = true;
                return -1;
            }
            if (zs_.avail_in == 0) {
                const qint64 r = file_.read(inBuf_.data(), inBuf_.size());
                if (r < 0) {
                    if (error) *error = text("读取 GZIP 文件失败：") + file_.errorString();
                    return -1;
                }
                if (r == 0) {
                    if (error) *error = text("GZIP 归档数据截断或格式损坏。");
                    return -1;
                }
                zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
                zs_.avail_in = static_cast<uInt>(r);
            }
            const uInt before = zs_.avail_out;
            const int rc = inflate(&zs_, Z_NO_FLUSH);
            if (rc == Z_STREAM_END) {
                if (zs_.avail_in < 2 && !file_.atEnd()) {
                    const uInt carry = zs_.avail_in;
                    if (carry > 0) {
                        std::memmove(inBuf_.data(), zs_.next_in, carry);
                    }
                    const qint64 r = file_.read(inBuf_.data() + carry, inBuf_.size() - static_cast<int>(carry));
                    if (r > 0) {
                        zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
                        zs_.avail_in = carry + static_cast<uInt>(r);
                    }
                }
                if (zs_.avail_in >= 2 && zs_.next_in[0] == 0x1f && zs_.next_in[1] == 0x8b) {
                    if (inflateReset(&zs_) != Z_OK) {
                        if (error) *error = text("重置多段 GZIP 解压状态失败。");
                        return -1;
                    }
                    continue;
                }
                eof_ = true;
                break;
            }
            if (rc != Z_OK && rc != Z_BUF_ERROR) {
                if (error) *error = text("GZIP 归档已损坏或不是有效的 GZIP 流。");
                return -1;
            }
            if (zs_.avail_out < before) {
                break;
            }
        }
        return static_cast<qint64>(reinterpret_cast<char*>(zs_.next_out) - dst);
    }

private:
    QFile file_;
    z_stream zs_ = {};
    bool initialized_ = false;
    bool eof_ = false;
    QByteArray inBuf_;
};

class PrefixedStream final : public ByteStream {
public:
    PrefixedStream(QByteArray prefix, ByteStream* inner)
        : prefix_(std::move(prefix)), inner_(inner) {}

    qint64 read(char* dst, qint64 maxLen,
                archivecompare::CancelCallback shouldCancel,
                bool* canceled, QString* error) override
    {
        if (pos_ < prefix_.size()) {
            const qint64 n = qMin<qint64>(maxLen, prefix_.size() - pos_);
            std::memcpy(dst, prefix_.constData() + pos_, static_cast<std::size_t>(n));
            pos_ += n;
            return n;
        }
        return inner_->read(dst, maxLen, shouldCancel, canceled, error);
    }

    bool finish(QString* error) override { return inner_->finish(error); }

private:
    QByteArray prefix_;
    qint64 pos_ = 0;
    ByteStream* inner_ = nullptr;
};

QString findSystemTarExecutable()
{
#ifdef Q_OS_WIN
    const QString sysTar = QStringLiteral("C:/Windows/System32/tar.exe");
    if (QFileInfo::exists(sysTar)) return sysTar;
#endif
    return QStandardPaths::findExecutable(QStringLiteral("tar"));
}

class TarPipeStream final : public ByteStream {
public:
    explicit TarPipeStream(const QString& archivePath) : archivePath_(archivePath) {}
    ~TarPipeStream() override
    {
        if (proc_.state() != QProcess::NotRunning) {
            proc_.kill();
            proc_.waitForFinished(1000);
        }
    }

    bool start(QString* error)
    {
        const QString tarExe = findSystemTarExecutable();
        if (tarExe.isEmpty()) {
            if (error) *error = text("未找到系统 tar 归档组件，无法读取 7z / RAR 归档。");
            return false;
        }
        const QString nativePath = QDir::toNativeSeparators(archivePath_);
        proc_.setProgram(tarExe);
        proc_.setArguments({
            QStringLiteral("-cf"), QStringLiteral("-"),
            QStringLiteral("--format=pax"),
            QStringLiteral("@") + nativePath
        });
        proc_.start(QIODevice::ReadOnly);
        if (!proc_.waitForStarted(5000)) {
            if (error) *error = text("无法启动系统归档组件读取：") + archivePath_;
            return false;
        }
        return true;
    }

    qint64 read(char* dst, qint64 maxLen,
                archivecompare::CancelCallback shouldCancel,
                bool* canceled, QString* error) override
    {
        while (true) {
            if (shouldCancel && shouldCancel()) {
                proc_.kill();
                proc_.waitForFinished(1000);
                if (canceled) *canceled = true;
                return -1;
            }
            if (proc_.bytesAvailable() > 0) {
                return proc_.read(dst, maxLen);
            }
            if (proc_.state() == QProcess::NotRunning) {
                if (proc_.bytesAvailable() > 0) {
                    return proc_.read(dst, maxLen);
                }
                if (!finishedChecked_) {
                    finishedChecked_ = true;
                    if (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0) {
                        const QByteArray rawErr = proc_.readAllStandardError();
                        const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
                        if (error) {
                            *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                                + (detail.isEmpty() ? archivePath_ : detail);
                        }
                        return -1;
                    }
                }
                return 0;
            }
            proc_.waitForReadyRead(50);
        }
    }

    bool finish(QString* error) override
    {
        if (proc_.state() != QProcess::NotRunning) {
            proc_.waitForFinished(3000);
        }
        if (!finishedChecked_) {
            finishedChecked_ = true;
            if (proc_.state() == QProcess::NotRunning
                && (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0)) {
                const QByteArray rawErr = proc_.readAllStandardError();
                const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
                if (error) {
                    *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                        + (detail.isEmpty() ? archivePath_ : detail);
                }
                return false;
            }
        }
        return true;
    }

private:
    QString archivePath_;
    QProcess proc_;
    bool finishedChecked_ = false;
};

void parsePaxRecords(const QByteArray& payload, QString* pathOut, quint64* sizeOut, bool* hasSize, qint64* mtimeOut, bool* hasMtime)
{
    int pos = 0;
    const int total = payload.size();
    while (pos < total) {
        const int sp = payload.indexOf(' ', pos);
        if (sp <= pos) break;
        bool ok = false;
        const int recLen = payload.mid(pos, sp - pos).toInt(&ok);
        if (!ok || recLen <= 0 || pos + recLen > total) break;
        const QByteArray body = payload.mid(sp + 1, pos + recLen - (sp + 1));
        QByteArray trimmed = body;
        if (trimmed.endsWith('\n')) trimmed.chop(1);
        const int eq = trimmed.indexOf('=');
        if (eq > 0) {
            const QByteArray key = trimmed.left(eq);
            const QByteArray val = trimmed.mid(eq + 1);
            if (key == "path") {
                *pathOut = QString::fromUtf8(val);
            } else if (key == "size") {
                bool sizeOk = false;
                const quint64 v = val.toULongLong(&sizeOk);
                if (sizeOk) { *sizeOut = v; *hasSize = true; }
            } else if (key == "mtime") {
                const int dot = val.indexOf('.');
                const QByteArray secPart = dot >= 0 ? val.left(dot) : val;
                bool mOk = false;
                const qint64 sec = secPart.toLongLong(&mOk);
                if (mOk) { *mtimeOut = sec; *hasMtime = true; }
            }
        }
        pos += recLen;
    }
}

QString readGzipOriginalName(const QString& path)
{
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray head = file.read(1024);
        if (head.size() >= 10 && static_cast<unsigned char>(head[0]) == 0x1f
            && static_cast<unsigned char>(head[1]) == 0x8b) {
            const unsigned char flg = static_cast<unsigned char>(head[3]);
            int pos = 10;
            if ((flg & 0x04u) != 0 && pos + 2 <= head.size()) {
                const int xlen = static_cast<unsigned char>(head[pos])
                    | (static_cast<unsigned char>(head[pos + 1]) << 8);
                pos += 2 + xlen;
            }
            if ((flg & 0x08u) != 0 && pos < head.size()) {
                const int nul = head.indexOf('\0', pos);
                if (nul > pos) {
                    const QString name = textcodec::decodeZipName(head.mid(pos, nul - pos), 0).trimmed();
                    if (!name.isEmpty()) return QFileInfo(name).fileName();
                }
            }
        }
    }
    QString base = QFileInfo(path).fileName();
    if (base.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive) && base.size() > 3) {
        base.chop(3);
    }
    return base;
}

QString normalizeTarPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1String("./"))) {
        path.remove(0, 2);
    }
    while (path.startsWith(QLatin1Char('/'))) {
        path.remove(0, 1);
    }
    return path;
}

bool readTarStreamEntries(ByteStream& stream,
                          const QString& phase,
                          QVector<archivecompare::ArchiveEntry>* entries,
                          QString* error,
                          archivecompare::CancelCallback shouldCancel,
                          archivecompare::ProgressCallback onProgress,
                          bool* canceled)
{
    char header[512];
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    QString nextLongPath;
    QString nextPaxPath;
    quint64 nextPaxSize = 0;
    bool hasPaxSize = false;
    qint64 nextPaxMtime = 0;
    bool hasPaxMtime = false;
    bool sawAnyBlock = false;
    quint64 count = 0;

    archivecompare::ArchiveProgress progress;
    progress.phase = phase;

    while (true) {
        qint64 got = 0;
        if (!readExact(stream, header, 512, shouldCancel, canceled, error, &got)) {
            return false;
        }
        if (got == 0) break;
        if (got < 512) {
            if (!sawAnyBlock) {
                *error = text("归档内容为空或头部不足 512 字节。");
                return false;
            }
            break;
        }
        if (isZeroBlock(header)) {
            break;
        }
        if (!isValidTarHeader(header)) {
            *error = text("归档 TAR 头校验失败，文件可能已损坏。");
            return false;
        }
        sawAnyBlock = true;

        quint64 size = 0;
        quint64 mtime = 0;
        if (!parseTarOctal(header + 124, 12, &size)) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        parseTarOctal(header + 136, 12, &mtime);
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        const char typeFlag = header[156];
        const quint64 paddedSize = ((size + 511ull) / 512ull) * 512ull;

        if (typeFlag == 'L' || typeFlag == 'x' || typeFlag == 'g') {
            if (size > 4ull * 1024ull * 1024ull) {
                *error = text("归档扩展元数据头超过 4 MiB 安全上限。");
                return false;
            }
            QByteArray meta(static_cast<int>(size), Qt::Uninitialized);
            qint64 metaGot = 0;
            if (size > 0 && (!readExact(stream, meta.data(), static_cast<qint64>(size),
                                        shouldCancel, canceled, error, &metaGot)
                             || static_cast<quint64>(metaGot) != size)) {
                if (error->isEmpty()) *error = text("归档扩展元数据被截断。");
                return false;
            }
            const qint64 pad = static_cast<qint64>(paddedSize - size);
            if (pad > 0) {
                char padBuf[512];
                qint64 padGot = 0;
                if (!readExact(stream, padBuf, pad, shouldCancel, canceled, error, &padGot)) {
                    return false;
                }
            }
            if (typeFlag == 'L') {
                while (meta.endsWith('\0')) meta.chop(1);
                nextLongPath = textcodec::decodeZipName(meta, 0);
            } else if (typeFlag == 'x') {
                parsePaxRecords(meta, &nextPaxPath, &nextPaxSize, &hasPaxSize,
                                &nextPaxMtime, &hasPaxMtime);
            }
            continue;
        }

        if (hasPaxSize) size = nextPaxSize;
        if (hasPaxMtime) mtime = static_cast<quint64>(qMax<qint64>(0, nextPaxMtime));
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            *error = text("TAR 条目大小超出有效范围。");
            return false;
        }
        const quint64 effectivePadded = ((size + 511ull) / 512ull) * 512ull;

        QString entryPath;
        if (!nextPaxPath.isEmpty()) {
            entryPath = nextPaxPath;
        } else if (!nextLongPath.isEmpty()) {
            entryPath = nextLongPath;
        } else {
            const int nameLen = static_cast<int>(strnlen(header, 100));
            const QByteArray rawName(header, nameLen);
            QByteArray fullRaw = rawName;
            if (std::memcmp(header + 257, "ustar", 5) == 0) {
                const int prefLen = static_cast<int>(strnlen(header + 345, 155));
                if (prefLen > 0) {
                    fullRaw = QByteArray(header + 345, prefLen) + '/' + rawName;
                }
            }
            entryPath = textcodec::decodeZipName(fullRaw, 0);
        }
        nextLongPath.clear();
        nextPaxPath.clear();
        hasPaxSize = false;
        hasPaxMtime = false;

        entryPath = normalizeTarPath(entryPath);
        const bool isDir = (typeFlag == '5') || entryPath.endsWith(QLatin1Char('/'));
        if (isDir && !entryPath.isEmpty() && !entryPath.endsWith(QLatin1Char('/'))) {
            entryPath.append(QLatin1Char('/'));
        }

        uLong crc = calcCrc32(0L, Z_NULL, 0);
        quint64 remaining = size;
        while (remaining > 0) {
            const qint64 want = static_cast<qint64>(qMin<quint64>(remaining, static_cast<quint64>(ioBuf.size())));
            qint64 chunkGot = 0;
            if (!readExact(stream, ioBuf.data(), want, shouldCancel, canceled, error, &chunkGot)
                || chunkGot != want) {
                if (error->isEmpty() && (!canceled || !*canceled)) {
                    *error = text("归档条目数据不完整或已被截断。");
                }
                return false;
            }
            crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(ioBuf.constData()),
                            static_cast<uInt>(chunkGot));
            remaining -= static_cast<quint64>(chunkGot);
        }
        const qint64 pad = static_cast<qint64>(effectivePadded - size);
        if (pad > 0) {
            char padBuf[512];
            qint64 padGot = 0;
            if (!readExact(stream, padBuf, pad, shouldCancel, canceled, error, &padGot)) {
                return false;
            }
        }

        if (entryPath.isEmpty() || typeFlag == 'V' || typeFlag == 'K') {
            continue;
        }
        ++count;
        if (count > kMaxEntries) {
            *error = text("归档条目数量超过 1000000 项读取上限。");
            return false;
        }

        archivecompare::ArchiveEntry entry;
        entry.path = entryPath;
        entry.uncompressedSize = isDir ? 0 : size;
        entry.compressedSize = entry.uncompressedSize;
        entry.crc32 = isDir ? 0 : static_cast<quint32>(crc);
        entry.dosTimestamp = unixToDosTime(static_cast<qint64>(mtime));
        entry.directory = isDir;
        entries->append(entry);

        progress.entriesProcessed = count;
        progress.entriesTotal = count;
        if (onProgress) onProgress(progress);
    }

    if (!stream.finish(error)) return false;
    return true;
}

bool extractTarStreamEntry(ByteStream& stream,
                           const QString& targetPath,
                           const QString& outputPath,
                           quint64 maxBytes,
                           QString* error)
{
    const QString normTarget = normalizeTarPath(targetPath);
    char header[512];
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    QString nextLongPath;
    QString nextPaxPath;
    quint64 nextPaxSize = 0;
    bool hasPaxSize = false;
    qint64 nextPaxMtime = 0;
    bool hasPaxMtime = false;

    while (true) {
        qint64 got = 0;
        if (!readExact(stream, header, 512, {}, nullptr, error, &got)) {
            return false;
        }
        if (got < 512 || isZeroBlock(header)) break;
        if (!isValidTarHeader(header)) {
            if (error) *error = text("归档 TAR 头校验失败，无法提取条目。");
            return false;
        }
        quint64 size = 0;
        if (!parseTarOctal(header + 124, 12, &size)
            || size > (std::numeric_limits<quint64>::max)() - 511ull) {
            if (error) *error = text("归档 TAR 条目大小字段无效或超出上限。");
            return false;
        }
        const char typeFlag = header[156];
        const quint64 paddedSize = ((size + 511ull) / 512ull) * 512ull;

        if (typeFlag == 'L' || typeFlag == 'x' || typeFlag == 'g') {
            if (size > 4ull * 1024ull * 1024ull) {
                if (error) *error = text("归档扩展元数据头超过安全上限。");
                return false;
            }
            QByteArray meta(static_cast<int>(size), Qt::Uninitialized);
            qint64 metaGot = 0;
            if (size > 0 && (!readExact(stream, meta.data(), static_cast<qint64>(size),
                                        {}, nullptr, error, &metaGot)
                             || static_cast<quint64>(metaGot) != size)) {
                return false;
            }
            const qint64 pad = static_cast<qint64>(paddedSize - size);
            if (pad > 0) {
                char padBuf[512];
                qint64 padGot = 0;
                if (!readExact(stream, padBuf, pad, {}, nullptr, error, &padGot)) return false;
            }
            if (typeFlag == 'L') {
                while (meta.endsWith('\0')) meta.chop(1);
                nextLongPath = textcodec::decodeZipName(meta, 0);
            } else if (typeFlag == 'x') {
                parsePaxRecords(meta, &nextPaxPath, &nextPaxSize, &hasPaxSize,
                                &nextPaxMtime, &hasPaxMtime);
            }
            continue;
        }

        if (hasPaxSize) size = nextPaxSize;
        if (size > (std::numeric_limits<quint64>::max)() - 511ull) {
            if (error) *error = text("归档 TAR/PAX 条目大小超出安全上限。");
            return false;
        }
        const quint64 effectivePadded = ((size + 511ull) / 512ull) * 512ull;

        QString entryPath;
        if (!nextPaxPath.isEmpty()) {
            entryPath = nextPaxPath;
        } else if (!nextLongPath.isEmpty()) {
            entryPath = nextLongPath;
        } else {
            const int nameLen = static_cast<int>(strnlen(header, 100));
            QByteArray fullRaw(header, nameLen);
            if (std::memcmp(header + 257, "ustar", 5) == 0) {
                const int prefLen = static_cast<int>(strnlen(header + 345, 155));
                if (prefLen > 0) fullRaw = QByteArray(header + 345, prefLen) + '/' + fullRaw;
            }
            entryPath = textcodec::decodeZipName(fullRaw, 0);
        }
        nextLongPath.clear();
        nextPaxPath.clear();
        hasPaxSize = false;
        hasPaxMtime = false;

        entryPath = normalizeTarPath(entryPath);
        const bool isDir = (typeFlag == '5') || entryPath.endsWith(QLatin1Char('/'));

        if (entryPath == normTarget) {
            if (isDir) {
                if (error) *error = text("所选压缩包条目是目录，无法按文件内容打开。");
                return false;
            }
            if (size > maxBytes) {
                if (error) *error = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
                return false;
            }
            if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
                if (error) *error = text("无法创建临时预览目录。");
                return false;
            }
            QString writeErr;
            const bool ok = atomicwriter::writeStream(
                outputPath,
                [&stream, &ioBuf, size](QIODevice& out, QString* streamErr) {
                    quint64 remaining = size;
                    while (remaining > 0) {
                        const qint64 want = static_cast<qint64>(qMin<quint64>(remaining, static_cast<quint64>(ioBuf.size())));
                        qint64 chunkGot = 0;
                        if (!readExact(stream, ioBuf.data(), want, {}, nullptr, streamErr, &chunkGot)
                            || chunkGot != want) {
                            if (streamErr && streamErr->isEmpty()) *streamErr = text("提取归档条目时数据中断。");
                            return false;
                        }
                        if (out.write(ioBuf.constData(), chunkGot) != chunkGot) {
                            if (streamErr) *streamErr = text("写入临时预览文件失败。");
                            return false;
                        }
                        remaining -= static_cast<quint64>(chunkGot);
                    }
                    return true;
                },
                nullptr,
                &writeErr);
            if (!ok) {
                if (error) *error = writeErr;
                return false;
            }
            return true;
        }

        quint64 skip = effectivePadded;
        while (skip > 0) {
            const qint64 want = static_cast<qint64>(qMin<quint64>(skip, static_cast<quint64>(ioBuf.size())));
            qint64 chunkGot = 0;
            if (!readExact(stream, ioBuf.data(), want, {}, nullptr, error, &chunkGot)
                || chunkGot != want) {
                return false;
            }
            skip -= static_cast<quint64>(chunkGot);
        }
    }

    if (error && error->isEmpty()) {
        *error = text("压缩包中未找到条目：") + targetPath;
    }
    return false;
}

bool readGzipArchiveEntries(const QString& path,
                            const QString& phase,
                            QVector<archivecompare::ArchiveEntry>* entries,
                            QString* error,
                            archivecompare::CancelCallback shouldCancel,
                            archivecompare::ProgressCallback onProgress,
                            bool* canceled)
{
    GzipStream gz(path);
    if (!gz.open(error)) return false;

    QByteArray head(512, Qt::Uninitialized);
    qint64 headGot = 0;
    if (!readExact(gz, head.data(), 512, shouldCancel, canceled, error, &headGot)) {
        return false;
    }
    head.resize(static_cast<int>(headGot));

    if (headGot == 512 && isValidTarHeader(head.constData())) {
        PrefixedStream prefixed(std::move(head), &gz);
        return readTarStreamEntries(prefixed, phase, entries, error, shouldCancel, onProgress, canceled);
    }

    uLong crc = calcCrc32(0L, Z_NULL, 0);
    quint64 totalSize = 0;
    if (headGot > 0) {
        crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(head.constData()), static_cast<uInt>(headGot));
        totalSize += static_cast<quint64>(headGot);
    }
    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    while (true) {
        const qint64 n = gz.read(ioBuf.data(), ioBuf.size(), shouldCancel, canceled, error);
        if (n < 0) return false;
        if (n == 0) break;
        crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(ioBuf.constData()), static_cast<uInt>(n));
        totalSize += static_cast<quint64>(n);
    }
    archivecompare::ArchiveEntry entry;
    entry.path = readGzipOriginalName(path);
    entry.uncompressedSize = totalSize;
    entry.compressedSize = static_cast<quint64>(qMax<qint64>(0, QFileInfo(path).size()));
    entry.crc32 = static_cast<quint32>(crc);
    entry.dosTimestamp = unixToDosTime(QFileInfo(path).lastModified().toSecsSinceEpoch());
    entry.directory = false;
    entries->append(entry);
    if (onProgress) {
        archivecompare::ArchiveProgress p;
        p.phase = phase;
        p.entriesTotal = 1;
        p.entriesProcessed = 1;
        onProgress(p);
    }
    return true;
}

bool readEntries(const QString& path,
                 const QString& phase,
                 QVector<archivecompare::ArchiveEntry>* entries,
                 QString* error,
                 archivecompare::CancelCallback shouldCancel,
                 archivecompare::ProgressCallback onProgress,
                 bool* canceled)
{
    const ArchiveKind kind = detectArchiveKind(path);
    if (kind == ArchiveKind::Zip) {
        return readZipEntries(path, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    if (kind == ArchiveKind::Tar) {
        FileStream fs(path);
        if (!fs.open(error)) return false;
        return readTarStreamEntries(fs, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    if (kind == ArchiveKind::Gzip) {
        return readGzipArchiveEntries(path, phase, entries, error, shouldCancel, onProgress, canceled);
    }
    TarPipeStream pipe(path);
    if (!pipe.start(error)) return false;
    return readTarStreamEntries(pipe, phase, entries, error, shouldCancel, onProgress, canceled);
}

bool entryEqual(const archivecompare::ArchiveEntry& left,
                const archivecompare::ArchiveEntry& right,
                const archivecompare::ArchiveCompareOptions& options)
{
    return left.directory == right.directory
        && left.uncompressedSize == right.uncompressedSize
        && left.crc32 == right.crc32
        && (!options.compareTimestamps || left.dosTimestamp == right.dosTimestamp);
}

} // namespace

namespace archivecompare {

ArchiveEntry::ArchiveEntry()
    : compressedSize(0),
      uncompressedSize(0),
      localHeaderOffset(0),
      crc32(0),
      dosTimestamp(0),
      compressionMethod(0),
      flags(0),
      directory(false)
{
}

ArchiveDifference::ArchiveDifference()
    : status(Equal),
      hasLeft(false),
      hasRight(false)
{
}

ArchiveCompareOptions::ArchiveCompareOptions()
    : compareTimestamps(false)
{
}

ArchiveProgress::ArchiveProgress()
    : entriesTotal(0),
      entriesProcessed(0)
{
}

ArchiveCompareResult::ArchiveCompareResult()
    : ok(false),
      canceled(false)
{
}

QString statusName(DifferenceStatus status)
{
    switch (status) {
    case Equal:
        return text("相同");
    case Different:
        return text("不同");
    case LeftOnly:
        return text("仅左侧");
    case RightOnly:
        return text("仅右侧");
    }
    return QString();
}

bool isSupportedArchivePath(const QString& path)
{
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".zip"))
        || lower.endsWith(QLatin1String(".tar"))
        || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".tar.gz"))
        || lower.endsWith(QLatin1String(".gz"))
        || lower.endsWith(QLatin1String(".7z"))
        || lower.endsWith(QLatin1String(".rar"));
}

bool isEntryEncrypted(const ArchiveEntry& entry)
{
    return (entry.flags & 0x0001u) != 0;
}

qint64 dosTimestampToMs(quint32 dosTimestamp)
{
    if (dosTimestamp == 0) {
        return -1;
    }
    const quint16 dosDate = static_cast<quint16>((dosTimestamp >> 16) & 0xffffu);
    const quint16 dosTime = static_cast<quint16>(dosTimestamp & 0xffffu);
    const int year = 1980 + ((dosDate >> 9) & 0x7f);
    const int month = (dosDate >> 5) & 0x0f;
    const int day = dosDate & 0x1f;
    const int hour = (dosTime >> 11) & 0x1f;
    const int minute = (dosTime >> 5) & 0x3f;
    const int second = (dosTime & 0x1f) * 2;
    const QDate date(year, month, day);
    const QTime time(hour, minute, second);
    if (!date.isValid() || !time.isValid()) {
        return -1;
    }
    return QDateTime(date, time, QTimeZone::utc()).toMSecsSinceEpoch();
}

bool listArchiveEntries(const QString& archivePath,
                        QVector<ArchiveEntry>* entries,
                        QString* error,
                        CancelCallback shouldCancel,
                        bool* canceled)
{
    if (!entries) {
        if (error) *error = text("归档条目输出目标为空。");
        return false;
    }
    entries->clear();
    bool localCanceled = false;
    QString localError;
    const bool ok = readEntries(archivePath,
                                text("读取归档条目"),
                                entries,
                                &localError,
                                shouldCancel,
                                ProgressCallback(),
                                &localCanceled);
    if (canceled) *canceled = localCanceled;
    if (!ok) {
        if (error) *error = localError;
        return false;
    }
    return true;
}

ArchiveCompareResult compareArchives(const QString& leftPath,
                                     const QString& rightPath,
                                     const ArchiveCompareOptions& options,
                                     CancelCallback shouldCancel,
                                     ProgressCallback onProgress)
{
    ArchiveCompareResult result;
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !leftInfo.isFile()
        || !rightInfo.exists() || !rightInfo.isFile()) {
        result.error = text("左侧或右侧压缩包文件不存在。");
        return result;
    }

    QVector<ArchiveEntry> left;
    QVector<ArchiveEntry> right;
    bool canceled = false;
    if (!readEntries(leftPath,
                     text("读取左侧目录"),
                     &left,
                     &result.error,
                     shouldCancel,
                     onProgress,
                     &canceled)
        || !readEntries(rightPath,
                        text("读取右侧目录"),
                        &right,
                        &result.error,
                        shouldCancel,
                        onProgress,
                        &canceled)) {
        result.canceled = canceled;
        return result;
    }
    std::stable_sort(left.begin(), left.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });
    std::stable_sort(right.begin(), right.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });

    ArchiveProgress progress;
    progress.phase = text("合并比较");
    progress.entriesTotal = static_cast<quint64>(left.size())
        + static_cast<quint64>(right.size());
    int leftIndex = 0;
    int rightIndex = 0;
    while (leftIndex < left.size() || rightIndex < right.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        ArchiveDifference difference;
        if (rightIndex >= right.size()
            || (leftIndex < left.size()
                && left.at(leftIndex).path < right.at(rightIndex).path)) {
            difference.status = LeftOnly;
            difference.hasLeft = true;
            difference.left = left.at(leftIndex++);
        } else if (leftIndex >= left.size()
                   || right.at(rightIndex).path < left.at(leftIndex).path) {
            difference.status = RightOnly;
            difference.hasRight = true;
            difference.right = right.at(rightIndex++);
        } else {
            difference.hasLeft = true;
            difference.hasRight = true;
            difference.left = left.at(leftIndex++);
            difference.right = right.at(rightIndex++);
            difference.status = entryEqual(difference.left, difference.right, options)
                ? Equal
                : Different;
        }
        result.differences.append(difference);
        progress.entriesProcessed = static_cast<quint64>(leftIndex)
            + static_cast<quint64>(rightIndex);
        if (onProgress) {
            onProgress(progress);
        }
    }
    result.ok = true;
    return result;
}

bool extractEntry(const QString& archivePath,
                  const QString& entryPath,
                  const QString& outputPath,
                  quint64 maxBytes,
                  QString* error)
{
    if (archivePath.isEmpty() || entryPath.isEmpty() || outputPath.isEmpty()) {
        if (error) *error = text("压缩包或条目路径为空。");
        return false;
    }
    const ArchiveKind kind = detectArchiveKind(archivePath);
    if (kind == ArchiveKind::Tar) {
        FileStream fs(archivePath);
        if (!fs.open(error)) return false;
        return extractTarStreamEntry(fs, entryPath, outputPath, maxBytes, error);
    }
    if (kind == ArchiveKind::Gzip) {
        GzipStream gz(archivePath);
        if (!gz.open(error)) return false;
        QByteArray head(512, Qt::Uninitialized);
        qint64 headGot = 0;
        if (!readExact(gz, head.data(), 512, {}, nullptr, error, &headGot)) return false;
        head.resize(static_cast<int>(headGot));
        if (headGot == 512 && isValidTarHeader(head.constData())) {
            PrefixedStream prefixed(std::move(head), &gz);
            return extractTarStreamEntry(prefixed, entryPath, outputPath, maxBytes, error);
        }
        const QString singleName = readGzipOriginalName(archivePath);
        if (normalizeTarPath(entryPath) != normalizeTarPath(singleName)) {
            if (error) *error = text("压缩包中未找到条目：") + entryPath;
            return false;
        }
        if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
            if (error) *error = text("无法创建临时预览目录。");
            return false;
        }
        QString writeErr;
        const bool ok = atomicwriter::writeStream(
            outputPath,
            [&gz, &head, headGot, maxBytes](QIODevice& out, QString* streamErr) {
                quint64 written = 0;
                if (headGot > 0) {
                    if (static_cast<quint64>(headGot) > maxBytes) {
                        if (streamErr) *streamErr = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
                        return false;
                    }
                    if (out.write(head) != headGot) {
                        if (streamErr) *streamErr = text("写入临时预览文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(headGot);
                }
                QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
                while (true) {
                    const qint64 n = gz.read(ioBuf.data(), ioBuf.size(), {}, nullptr, streamErr);
                    if (n < 0) return false;
                    if (n == 0) break;
                    if (written + static_cast<quint64>(n) > maxBytes) {
                        if (streamErr) *streamErr = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
                        return false;
                    }
                    if (out.write(ioBuf.constData(), n) != n) {
                        if (streamErr) *streamErr = text("写入临时预览文件失败。");
                        return false;
                    }
                    written += static_cast<quint64>(n);
                }
                return true;
            },
            nullptr,
            &writeErr);
        if (!ok) {
            if (error) *error = writeErr;
            return false;
        }
        return true;
    }
    if (kind == ArchiveKind::External) {
        TarPipeStream pipe(archivePath);
        if (!pipe.start(error)) return false;
        return extractTarStreamEntry(pipe, entryPath, outputPath, maxBytes, error);
    }
    QZipReader reader(archivePath, QIODevice::ReadOnly);
    if (!reader.exists() || !reader.isReadable()) {
        if (error) *error = text("无法打开压缩包进行提取：") + archivePath;
        return false;
    }
    const QString targetNorm = QDir::fromNativeSeparators(entryPath);
    QZipReader::FileInfo matched;
    bool found = false;
    const QList<QZipReader::FileInfo> infos = reader.fileInfoList();
    for (const QZipReader::FileInfo& info : infos) {
        if (QDir::fromNativeSeparators(info.filePath) == targetNorm) {
            matched = info;
            found = true;
            break;
        }
    }
    if (!found) {
        if (error) *error = text("压缩包中未找到条目：") + entryPath;
        return false;
    }
    if (matched.isDir) {
        if (error) *error = text("所选压缩包条目是目录，无法按文件内容打开。");
        return false;
    }
    if (matched.size < 0 || static_cast<quint64>(matched.size) > maxBytes) {
        if (error) *error = text("压缩包条目超过 64 MiB 预览上限，无法展开比较。");
        return false;
    }
    {
        QVector<ArchiveEntry> zipEntries;
        QString listErr;
        if (listArchiveEntries(archivePath, &zipEntries, &listErr)) {
            for (const ArchiveEntry& ze : zipEntries) {
                if (QDir::fromNativeSeparators(ze.path) == targetNorm && isEntryEncrypted(ze)) {
                    if (error) {
                        *error = text("压缩包条目已加密（受密码保护），当前仅支持查看目录与元数据，不支持直接提取内容。");
                    }
                    return false;
                }
            }
        }
    }
    const QByteArray bytes = reader.fileData(matched.filePath);
    if (matched.size > 0 && bytes.isEmpty()) {
        if (error) *error = text("提取压缩包条目失败（可能已加密或采用不支持的压缩方式）。");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
        if (error) *error = text("无法创建临时预览目录。");
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(outputPath, bytes, &writeErr)) {
        if (error) *error = text("写入临时预览文件失败：") + writeErr;
        return false;
    }
    return true;
}

} // namespace archivecompare
