#include "archivecomparer_internal.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include "archive.h"
#include "archive_entry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <cstring>
#include <string>

namespace archivecompare {
namespace detail {

namespace {

constexpr quint64 kMaxScanDecompressedBytes = 4ull * 1024ull * 1024ull * 1024ull;

struct ScopedArchiveRead {
    struct archive* a = nullptr;
    ~ScopedArchiveRead() { if (a) archive_read_free(a); }
};

QString archiveErrorText(struct archive* a, const QString& fallbackPath)
{
    const char* raw = a ? archive_error_string(a) : nullptr;
    const QString detail = raw ? QString::fromUtf8(raw).trimmed() : QString();
    return text("无法读取归档（可能已损坏、已加密或暂不支持该压缩方式）：")
        + (detail.isEmpty() ? fallbackPath : detail);
}

QString decodeEntryPath(struct archive_entry* entry)
{
    if (const char* u8 = archive_entry_pathname_utf8(entry)) {
        return QString::fromUtf8(u8);
    }
    if (const char* mb = archive_entry_pathname(entry)) {
        const QByteArray raw(mb);
        if (textcodec::isValidUtf8(raw)) {
            return QString::fromUtf8(raw);
        }
        return textcodec::decodeZipName(raw, 0);
    }
    if (const wchar_t* wp = archive_entry_pathname_w(entry)) {
        return QString::fromWCharArray(wp);
    }
    return QString();
}

bool isLikelySingleGzip(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))) {
        return false;
    }
    if (lower.endsWith(QLatin1String(".gz"))) {
        return true;
    }
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray magic = f.read(2);
        return magic.size() == 2
            && static_cast<unsigned char>(magic.at(0)) == 0x1fu
            && static_cast<unsigned char>(magic.at(1)) == 0x8bu;
    }
    return false;
}

bool openLibArchiveRead(const QString& path, ScopedArchiveRead* scoped, QString* error)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() == 0) {
        if (error) *error = text("无法读取归档（文件不存在或为空）：") + path;
        return false;
    }
    scoped->a = archive_read_new();
    if (!scoped->a) {
        if (error) *error = text("无法初始化归档读取引擎。");
        return false;
    }
    archive_read_support_filter_all(scoped->a);
    if (isLikelySingleGzip(path)) {
        // Avoid mtree misidentifying plain-text single-file .gz payloads while still supporting .tar.gz misnamed as .gz
        archive_read_support_format_tar(scoped->a);
        archive_read_support_format_raw(scoped->a);
    } else {
        archive_read_support_format_all(scoped->a);
    }
    archive_read_set_options(scoped->a, "hdrcharset=UTF-8");
    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    if (archive_read_open_filename_w(scoped->a, wpath.c_str(), static_cast<size_t>(kStreamChunk))
        != ARCHIVE_OK) {
        if (error) *error = archiveErrorText(scoped->a, path);
        return false;
    }
    return true;
}

QString resolveEntryPath(struct archive* a, struct archive_entry* entry, const QString& archivePath)
{
    if (archive_format(a) == ARCHIVE_FORMAT_RAW) {
        return normalizeTarPath(readGzipOriginalName(archivePath));
    }
    return normalizeTarPath(decodeEntryPath(entry));
}

} // namespace

ArchiveKind detectArchiveKind(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".tar.bz2")) || lower.endsWith(QLatin1String(".tbz2"))
        || lower.endsWith(QLatin1String(".tar.xz")) || lower.endsWith(QLatin1String(".txz"))
        || lower.endsWith(QLatin1String(".tar")) || lower.endsWith(QLatin1String(".gz"))
        || lower.endsWith(QLatin1String(".7z")) || lower.endsWith(QLatin1String(".rar"))) {
        return ArchiveKind::LibArchive;
    }
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray magic = f.read(6);
        if (magic.size() >= 4 && magic.at(0) == 'P' && magic.at(1) == 'K') {
            return ArchiveKind::Zip;
        }
        if (magic.size() >= 2
            && static_cast<unsigned char>(magic.at(0)) == 0x1fu
            && static_cast<unsigned char>(magic.at(1)) == 0x8bu) {
            return ArchiveKind::LibArchive;
        }
        if (magic.size() >= 6 && std::memcmp(magic.constData(), "7z\xbc\xaf\x27\x1c", 6) == 0) {
            return ArchiveKind::LibArchive;
        }
        if (magic.size() >= 4 && std::memcmp(magic.constData(), "Rar!", 4) == 0) {
            return ArchiveKind::LibArchive;
        }
        if (magic.size() >= 6 && std::memcmp(magic.constData(), "\xfd" "7zXZ\x00", 6) == 0) {
            return ArchiveKind::LibArchive;
        }
        if (magic.size() >= 3 && std::memcmp(magic.constData(), "BZh", 3) == 0) {
            return ArchiveKind::LibArchive;
        }
    }
    return ArchiveKind::Zip;
}

QString normalizeTarPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1String("./"))) path.remove(0, 2);
    while (path.startsWith(QLatin1Char('/'))) path.remove(0, 1);
    while (path.endsWith(QLatin1Char('/'))) path.chop(1);
    return path;
}

QString readGzipOriginalName(const QString& path)
{
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray hdr = f.read(10);
        if (hdr.size() == 10
            && static_cast<unsigned char>(hdr.at(0)) == 0x1fu
            && static_cast<unsigned char>(hdr.at(1)) == 0x8bu) {
            const unsigned char flg = static_cast<unsigned char>(hdr.at(3));
            if (flg & 0x04u) {
                const QByteArray xlenB = f.read(2);
                if (xlenB.size() == 2) {
                    const quint16 xlen = static_cast<quint16>(static_cast<unsigned char>(xlenB.at(0)))
                        | (static_cast<quint16>(static_cast<unsigned char>(xlenB.at(1))) << 8);
                    f.seek(f.pos() + xlen);
                }
            }
            if (flg & 0x08u) {
                QByteArray nameBytes;
                char ch = 0;
                while (nameBytes.size() < 512 && f.getChar(&ch) && ch != '\0') {
                    nameBytes.append(ch);
                }
                const QString fname = textcodec::decodeZipName(nameBytes, 0).trimmed();
                if (!fname.isEmpty()) return fname;
            }
        }
    }
    QString base = QFileInfo(path).fileName();
    if (base.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive) && base.size() > 3) {
        base.chop(3);
    }
    return base.isEmpty() ? QStringLiteral("content") : base;
}

bool readLibArchiveEntries(const QString& path,
                           const QString& phase,
                           QVector<ArchiveEntry>* entries,
                           QString* error,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceled)
{
    ScopedArchiveRead scoped;
    if (!openLibArchiveRead(path, &scoped, error)) {
        return false;
    }

    ArchiveProgress progress;
    progress.phase = phase;
    progress.entriesTotal = 0;
    progress.entriesProcessed = 0;

    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    quint64 totalScannedBytes = 0;
    struct archive_entry* entry = nullptr;
    while (true) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return false;
        }
        const int rc = archive_read_next_header(scoped.a, &entry);
        if (rc == ARCHIVE_EOF) {
            break;
        }
        if (rc == ARCHIVE_RETRY) {
            continue;
        }
        if (rc != ARCHIVE_OK && rc != ARCHIVE_WARN) {
            if (error) *error = archiveErrorText(scoped.a, path);
            return false;
        }
        if (static_cast<quint64>(entries->size()) >= kMaxEntries) {
            if (error) *error = text("归档条目数量超过安全上限（1000000）。");
            return false;
        }

        const bool isRaw = (archive_format(scoped.a) == ARCHIVE_FORMAT_RAW);
        const auto ftype = archive_entry_filetype(entry);
        const bool isDir = !isRaw && (ftype == AE_IFDIR);
        const bool isReg = isRaw || (ftype == AE_IFREG) || (ftype == 0);
        if (!isDir && !isReg) {
            archive_read_data_skip(scoped.a);
            continue;
        }

        const QString normPath = resolveEntryPath(scoped.a, entry, path);
        if (normPath.isEmpty()) {
            archive_read_data_skip(scoped.a);
            continue;
        }

        ArchiveEntry ae;
        ae.path = normPath;
        ae.directory = isDir;
        if (archive_entry_mtime_is_set(entry)) {
            ae.modifiedMs = static_cast<qint64>(archive_entry_mtime(entry)) * 1000ll;
        }
        if (archive_entry_is_encrypted(entry) > 0) {
            ae.flags |= 0x0001u;
        }

        uLong crc = calcCrc32(0L, Z_NULL, 0);
        quint64 actualSize = 0;
        if (!isDir && !isEntryEncrypted(ae)) {
            while (true) {
                if (shouldCancel && shouldCancel()) {
                    if (canceled) *canceled = true;
                    return false;
                }
                const la_ssize_t n = archive_read_data(
                    scoped.a, ioBuf.data(), static_cast<size_t>(ioBuf.size()));
                if (n < 0) {
                    if (error) *error = archiveErrorText(scoped.a, path);
                    return false;
                }
                if (n == 0) break;
                crc = calcCrc32(crc, reinterpret_cast<const Bytef*>(ioBuf.constData()),
                                static_cast<uInt>(n));
                const quint64 chunk = static_cast<quint64>(n);
                actualSize += chunk;
                if (totalScannedBytes > kMaxScanDecompressedBytes
                    || chunk > kMaxScanDecompressedBytes - totalScannedBytes) {
                    if (error) {
                        *error = text("归档累计解压体积超过 4 GiB 扫描安全上限（疑似解压炸弹），已中止读取。");
                    }
                    return false;
                }
                totalScannedBytes += chunk;
            }
            ae.uncompressedSize = actualSize;
            ae.crc32 = static_cast<quint32>(crc);
        } else {
            if (archive_entry_size_is_set(entry) && archive_entry_size(entry) > 0) {
                ae.uncompressedSize = static_cast<quint64>(archive_entry_size(entry));
            }
            archive_read_data_skip(scoped.a);
        }

        ae.compressedSize = ae.uncompressedSize;
        entries->append(ae);
        progress.entriesProcessed = static_cast<quint64>(entries->size());
        progress.entriesTotal = progress.entriesProcessed;
        if (onProgress && (progress.entriesProcessed % 32 == 0 || progress.entriesProcessed == 1)) {
            onProgress(progress);
        }
    }

    if (entries->isEmpty() && archive_read_has_encrypted_entries(scoped.a) > 0) {
        if (error) *error = text("无法读取归档（归档目录已加密，暂不支持无密码展开）：") + path;
        return false;
    }

    if (onProgress) onProgress(progress);
    return true;
}

bool extractLibArchiveBatch(const QString& path,
                            const QHash<QString, QString>& targetPathToOutPath,
                            quint64 maxFileBytes,
                            quint64 maxTotalBytes,
                            CancelCallback shouldCancel,
                            const std::function<void(const QString&, quint64)>& onFileExtracted,
                            QString* error,
                            bool* canceled)
{
    if (targetPathToOutPath.isEmpty()) return true;

    ScopedArchiveRead scoped;
    if (!openLibArchiveRead(path, &scoped, error)) {
        return false;
    }

    QSet<QString> remaining;
    remaining.reserve(targetPathToOutPath.size());
    for (auto it = targetPathToOutPath.cbegin(); it != targetPathToOutPath.cend(); ++it) {
        remaining.insert(it.key());
    }

    quint64 totalWritten = 0;
    struct archive_entry* entry = nullptr;
    while (!remaining.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return false;
        }
        const int rc = archive_read_next_header(scoped.a, &entry);
        if (rc == ARCHIVE_EOF) break;
        if (rc == ARCHIVE_RETRY) continue;
        if (rc != ARCHIVE_OK && rc != ARCHIVE_WARN) {
            if (error) *error = archiveErrorText(scoped.a, path);
            return false;
        }

        const bool isRaw = (archive_format(scoped.a) == ARCHIVE_FORMAT_RAW);
        const auto ftype = archive_entry_filetype(entry);
        const bool isReg = isRaw || (ftype == AE_IFREG) || (ftype == 0);
        const QString normPath = resolveEntryPath(scoped.a, entry, path);

        if (!isReg || !remaining.contains(normPath)) {
            archive_read_data_skip(scoped.a);
            continue;
        }

        if (archive_entry_is_encrypted(entry) > 0) {
            if (error) {
                *error = text("压缩包条目已加密（受密码保护），不支持直接提取内容：") + normPath;
            }
            return false;
        }

        const QString outPath = targetPathToOutPath.value(normPath);
        if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) {
            if (error) *error = text("无法创建提取目标目录：") + QFileInfo(outPath).absolutePath();
            return false;
        }

        quint64 fileWritten = 0;
        QString writeErr;
        const bool wroteOk = atomicwriter::writeStream(
            outPath,
            [&](QIODevice& out, QString* streamErr) -> bool {
                QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
                while (true) {
                    if (shouldCancel && shouldCancel()) {
                        if (canceled) *canceled = true;
                        return false;
                    }
                    const la_ssize_t n = archive_read_data(
                        scoped.a, ioBuf.data(), static_cast<size_t>(ioBuf.size()));
                    if (n < 0) {
                        if (streamErr) *streamErr = archiveErrorText(scoped.a, path);
                        return false;
                    }
                    if (n == 0) break;
                    const quint64 chunk = static_cast<quint64>(n);
                    if (maxFileBytes > 0 && (fileWritten >= maxFileBytes || chunk > maxFileBytes - fileWritten)) {
                        if (streamErr) *streamErr = text("压缩包条目超过单文件安全上限，无法展开。");
                        return false;
                    }
                    if (maxTotalBytes > 0 && (totalWritten >= maxTotalBytes || chunk > maxTotalBytes - totalWritten)) {
                        if (streamErr) *streamErr = text("累计解压体积超过总体积安全上限。");
                        return false;
                    }
                    if (out.write(ioBuf.constData(), n) != n) {
                        if (streamErr) *streamErr = text("写入提取文件失败。");
                        return false;
                    }
                    fileWritten += chunk;
                    totalWritten += chunk;
                }
                return true;
            },
            nullptr,
            &writeErr);

        if (!wroteOk) {
            if (error && !(canceled && *canceled)) {
                *error = writeErr.isEmpty() ? text("提取归档条目失败：") + normPath : writeErr;
            }
            return false;
        }

        remaining.remove(normPath);
        if (onFileExtracted) onFileExtracted(normPath, fileWritten);
    }

    if (!remaining.isEmpty()) {
        if (error) *error = text("压缩包中未找到条目：") + *remaining.constBegin();
        return false;
    }
    return true;
}

bool extractLibArchiveEntry(const QString& path,
                            const QString& targetPath,
                            const QString& outputPath,
                            quint64 maxBytes,
                            QString* error)
{
    QHash<QString, QString> targets;
    targets.insert(normalizeTarPath(targetPath), outputPath);
    bool canceled = false;
    return extractLibArchiveBatch(path, targets, maxBytes, maxBytes, {}, {}, error, &canceled);
}

} // namespace detail
} // namespace archivecompare
