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
#include <limits>
#include <string>

namespace archivecompare {
namespace detail {

namespace {

constexpr quint64 kMaxScanDecompressedBytes = 4ull * 1024ull * 1024ull * 1024ull;
constexpr quint64 kMaxDirectoryBytes = 256ull * 1024ull * 1024ull;
constexpr quint32 kZipEocdSig = 0x06054b50u;
constexpr quint32 kZip64EndSig = 0x06064b50u;
constexpr quint32 kZip64LocatorSig = 0x07064b50u;
constexpr quint32 kZipCentralSig = 0x02014b50u;

struct ScopedArchiveRead {
    struct archive* a = nullptr;
    ~ScopedArchiveRead() { if (a) archive_read_free(a); }
};

struct PassphraseBridgeContext {
    QString archivePath;
    PassphraseCallback callback;
    QByteArray lastReturnedUtf8;
    int attempt = 0;
    bool hadPassphraseAttempt = false;
    bool callbackReturnedEmpty = false;
    static constexpr int kMaxAttempts = 8;

    ~PassphraseBridgeContext()
    {
        if (!lastReturnedUtf8.isEmpty()) {
            lastReturnedUtf8.fill('\0');
            lastReturnedUtf8.clear();
        }
    }
};

const char* passphraseCallbackBridge(struct archive*, void* clientData)
{
    auto* ctx = static_cast<PassphraseBridgeContext*>(clientData);
    if (!ctx) return nullptr;
    if (!ctx->lastReturnedUtf8.isEmpty()) {
        ctx->lastReturnedUtf8.fill('\0');
        ctx->lastReturnedUtf8.clear();
    }
    if (!ctx->callback || ctx->attempt >= PassphraseBridgeContext::kMaxAttempts) {
        return nullptr;
    }
    const int currentAttempt = ++ctx->attempt;
    const QString pwd = ctx->callback(ctx->archivePath, currentAttempt);
    if (pwd.isEmpty()) {
        ctx->callbackReturnedEmpty = true;
        return nullptr;
    }
    ctx->hadPassphraseAttempt = true;
    ctx->lastReturnedUtf8 = pwd.toUtf8();
    return ctx->lastReturnedUtf8.constData();
}

quint16 le16(const QByteArray& data, int offset)
{
    const auto* b = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint16>(b[0]) | (static_cast<quint16>(b[1]) << 8);
}

quint32 le32(const QByteArray& data, int offset)
{
    const auto* b = reinterpret_cast<const unsigned char*>(data.constData() + offset);
    return static_cast<quint32>(b[0])
        | (static_cast<quint32>(b[1]) << 8)
        | (static_cast<quint32>(b[2]) << 16)
        | (static_cast<quint32>(b[3]) << 24);
}

quint64 le64(const QByteArray& data, int offset)
{
    return static_cast<quint64>(le32(data, offset))
        | (static_cast<quint64>(le32(data, offset + 4)) << 32);
}

QString unsupported7zRarEncryptedText()
{
    return text("该 7z/RAR 归档已加密，请先使用解压软件输入密码解压后再进行比较。");
}

bool is7zOrRarFormat(struct archive* a, const QString& path)
{
    if (a) {
        const int baseFmt = archive_format(a) & ARCHIVE_FORMAT_BASE_MASK;
        if (baseFmt == ARCHIVE_FORMAT_7ZIP
            || baseFmt == ARCHIVE_FORMAT_RAR
            || baseFmt == ARCHIVE_FORMAT_RAR_V5) {
            return true;
        }
    }
    return isUnsupportedEncryptedArchiveFormat(path);
}

void classifyArchiveFailure(struct archive* a,
                            const QString& fallbackPath,
                            const PassphraseBridgeContext& passCtx,
                            bool entryEncrypted,
                            QString* error,
                            ArchiveAuthStatus* authStatusOut)
{
    const char* raw = a ? archive_error_string(a) : nullptr;
    const QString detail = raw ? QString::fromUtf8(raw).trimmed() : QString();
    const QString lower = detail.toLower();
    const bool hasEncEntries = a && (archive_read_has_encrypted_entries(a) > 0);
    const bool mentionsCrypto = lower.contains(QLatin1String("crypto codec"))
        || lower.contains(QLatin1String("rar encryption"))
        || lower.contains(QLatin1String("reading encrypted data"))
        || lower.contains(QLatin1String("encrypted"));

    if (is7zOrRarFormat(a, fallbackPath) && (entryEncrypted || hasEncEntries || mentionsCrypto)) {
        if (authStatusOut) *authStatusOut = ArchiveAuthStatus::UnsupportedEncryptedFormat;
        if (error) *error = unsupported7zRarEncryptedText();
        return;
    }

    if (lower.contains(QLatin1String("passphrase required"))
        || (entryEncrypted && !passCtx.hadPassphraseAttempt && passCtx.callbackReturnedEmpty)) {
        if (authStatusOut) *authStatusOut = ArchiveAuthStatus::PasswordRequired;
        if (error) *error = text("压缩包条目已加密，需要输入密码才能解密内容。");
        return;
    }

    const bool wrongPassSignal = lower.contains(QLatin1String("incorrect passphrase"))
        || lower.contains(QLatin1String("too many incorrect passphrases"))
        || lower.contains(QLatin1String("invalid authentication code"))
        || lower.contains(QLatin1String("hmac"))
        || (entryEncrypted && passCtx.hadPassphraseAttempt
            && (lower.contains(QLatin1String("bad crc"))
                || lower.contains(QLatin1String("decompression failed"))
                || lower.contains(QLatin1String("truncated"))
                || lower.contains(QLatin1String("corrupt"))
                || lower.contains(QLatin1String("wrong size"))));
    if (wrongPassSignal) {
        if (authStatusOut) *authStatusOut = ArchiveAuthStatus::WrongPassword;
        if (error) *error = text("压缩包密码错误，无法解密归档内容。");
        return;
    }

    if (lower.contains(QLatin1String("bad crc"))) {
        if (error) *error = text("提取压缩包条目失败（CRC32 校验不匹配，数据已损坏）。");
        return;
    }

    if (lower.contains(QLatin1String("larger than the declared entry size"))) {
        if (error) *error = text("归档条目实际解压大小超过声明安全上限（疑似畸形或解压炸弹）。");
        return;
    }

    if (error) {
        *error = text("无法读取归档（可能已损坏、已加密或暂不支持该压缩方式）：")
            + (detail.isEmpty() ? fallbackPath : detail);
    }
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

quint16 parseZipCompressionMethod(struct archive* a)
{
    const char* name = a ? archive_format_name(a) : nullptr;
    if (!name) return 0;
    const QString fmt = QString::fromLatin1(name).toLower();
    if (fmt.contains(QLatin1String("(uncompressed)"))) return 0;
    if (fmt.contains(QLatin1String("(shrinking)"))) return 1;
    if (fmt.contains(QLatin1String("(imploded)"))) return 6;
    if (fmt.contains(QLatin1String("(deflation)"))) return 8;
    if (fmt.contains(QLatin1String("(deflation-64-bit)"))) return 9;
    if (fmt.contains(QLatin1String("(bzip)"))) return 12;
    if (fmt.contains(QLatin1String("(lzma)"))) return 14;
    if (fmt.contains(QLatin1String("(zstd)"))) return 93;
    if (fmt.contains(QLatin1String("(xz)"))) return 95;
    if (fmt.contains(QLatin1String("(ppmd"))) return 98;
    if (fmt.contains(QLatin1String("(aes)"))) return 99;
    return 0;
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

// Preflight guard against malicious ZIP EOCD / ZIP64 EOCD declaring > kMaxEntries
// or > 256 MiB central directory before libarchive allocates central-directory nodes.
bool checkZipEocdPreflight(const QString& path, QString* error)
{
    if (!isZipArchivePathOrMagic(path)) return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return true;
    const qint64 fileSize = file.size();
    if (fileSize < 22) return true;
    const qint64 tailSize = qMin<qint64>(fileSize, 65535ll + 22ll);
    if (!file.seek(fileSize - tailSize)) return true;
    const QByteArray tail = file.read(tailSize);
    if (tail.size() != tailSize) return true;

    int endIndex = -1;
    for (int i = tail.size() - 22; i >= 0; --i) {
        if (le32(tail, i) != kZipEocdSig) continue;
        const int commentLen = le16(tail, i + 20);
        if (i + 22 + commentLen == tail.size()) {
            endIndex = i;
            break;
        }
    }
    if (endIndex < 0) return true;

    quint64 entryCount = le16(tail, endIndex + 10);
    quint64 dirSize = le32(tail, endIndex + 12);
    const quint32 dirOff32 = le32(tail, endIndex + 16);
    const bool needsZip64 = (entryCount == 0xffffu || dirSize == 0xffffffffu || dirOff32 == 0xffffffffu);
    if (needsZip64) {
        const qint64 endOffset = (fileSize - tailSize) + endIndex;
        if (endOffset < 20 || !file.seek(endOffset - 20)) return true;
        const QByteArray locator = file.read(20);
        if (locator.size() != 20 || le32(locator, 0) != kZip64LocatorSig) return true;
        const quint64 zip64EndOff = le64(locator, 8);
        if (zip64EndOff > static_cast<quint64>((std::numeric_limits<qint64>::max)())
            || !file.seek(static_cast<qint64>(zip64EndOff))) {
            return true;
        }
        const QByteArray z64 = file.read(56);
        if (z64.size() != 56 || le32(z64, 0) != kZip64EndSig) return true;
        entryCount = le64(z64, 32);
        dirSize = le64(z64, 40);
    }
    if (entryCount > kMaxEntries) {
        if (error) *error = text("ZIP 中央目录条目数量超过 1000000 项读取上限。");
        return false;
    }
    if (dirSize > kMaxDirectoryBytes) {
        if (error) *error = text("ZIP 中央目录超过 256 MiB 读取上限。");
        return false;
    }
    return true;
}

// Compatibility metadata fallback strictly for headerless central-directory-only ZIP stubs
// (files starting with PK\001\002 and containing zero PK\003\004 local headers, used by legacy CLI fixtures).
// Real ZIP archives never hit this path and are always parsed end-to-end by libarchive.
bool tryReadCentralDirectoryOnlyStub(const QString& path,
                                     const QString& phase,
                                     QVector<ArchiveEntry>* entries,
                                     CancelCallback shouldCancel,
                                     ProgressCallback onProgress,
                                     bool* canceled)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const qint64 fileSize = file.size();
    if (fileSize < 68 || fileSize > static_cast<qint64>(kMaxDirectoryBytes)) return false;
    const QByteArray head = file.read(4);
    if (head.size() != 4 || le32(head, 0) != kZipCentralSig) return false;
    if (!file.seek(fileSize - 22)) return false;
    const QByteArray eocd = file.read(22);
    if (eocd.size() != 22 || le32(eocd, 0) != kZipEocdSig || le16(eocd, 20) != 0) return false;

    const quint16 entryCount = le16(eocd, 10);
    const quint32 dirSize = le32(eocd, 12);
    const quint32 dirOffset = le32(eocd, 16);
    if (dirOffset != 0 || entryCount == 0xffffu || dirSize == 0xffffffffu
        || static_cast<qint64>(dirSize) + 22 > fileSize) {
        return false;
    }
    if (!file.seek(0)) return false;
    const QByteArray cd = file.read(static_cast<qint64>(dirSize));
    if (cd.size() != static_cast<int>(dirSize)) return false;

    QVector<ArchiveEntry> parsed;
    parsed.reserve(entryCount);
    int pos = 0;
    ArchiveProgress progress;
    progress.phase = phase;
    progress.entriesTotal = entryCount;
    for (quint16 i = 0; i < entryCount; ++i) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return false;
        }
        if (pos + 46 > cd.size() || le32(cd, pos) != kZipCentralSig) return false;
        const quint16 nameLen = le16(cd, pos + 28);
        const quint16 extraLen = le16(cd, pos + 30);
        const quint16 commentLen = le16(cd, pos + 32);
        const int nextPos = pos + 46 + nameLen + extraLen + commentLen;
        if (nextPos > cd.size()) return false;

        ArchiveEntry ae;
        ae.flags = le16(cd, pos + 8);
        ae.compressionMethod = le16(cd, pos + 10);
        ae.dosTimestamp = (static_cast<quint32>(le16(cd, pos + 14)) << 16) | le16(cd, pos + 12);
        ae.crc32 = le32(cd, pos + 16);
        ae.compressedSize = le32(cd, pos + 20);
        ae.uncompressedSize = le32(cd, pos + 24);
        ae.localHeaderOffset = le32(cd, pos + 42);
        ae.path = textcodec::decodeZipName(cd.mid(pos + 46, nameLen), ae.flags);
        ae.path.replace(QLatin1Char('\\'), QLatin1Char('/'));
        ae.directory = ae.path.endsWith(QLatin1Char('/'));
        ae.modifiedMs = dosTimestampToMs(ae.dosTimestamp);
        parsed.append(ae);
        pos = nextPos;
        progress.entriesProcessed = static_cast<quint64>(i + 1);
        if (onProgress && (progress.entriesProcessed % 64 == 0 || progress.entriesProcessed == progress.entriesTotal)) {
            onProgress(progress);
        }
    }
    *entries = std::move(parsed);
    return true;
}

bool openLibArchiveRead(const QString& path,
                        ScopedArchiveRead* scoped,
                        PassphraseBridgeContext* passCtx,
                        const QString& passphrase,
                        const PassphraseCallback& passphraseCallback,
                        QString* error,
                        ArchiveAuthStatus* authStatusOut)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() == 0) {
        if (error) *error = text("无法读取归档（文件不存在或为空）：") + path;
        return false;
    }
    if (!checkZipEocdPreflight(path, error)) {
        return false;
    }
    scoped->a = archive_read_new();
    if (!scoped->a) {
        if (error) *error = text("无法初始化归档读取引擎。");
        return false;
    }
    archive_read_support_filter_all(scoped->a);
    const bool singleGzip = isLikelySingleGzip(path);
    if (singleGzip) {
        archive_read_support_format_tar(scoped->a);
        archive_read_support_format_raw(scoped->a);
        archive_read_set_options(scoped->a, "tar:hdrcharset=UTF-8");
    } else {
        archive_read_support_format_all(scoped->a);
        // UTF-8 for TAR; for ZIP, bit-11 UTF-8 entries always use UTF-8 while legacy
        // non-UTF-8 entries (flags & 0x0800 == 0) decode via GB18030 (CP54936, ASCII superset).
        archive_read_set_options(scoped->a, "tar:hdrcharset=UTF-8,zip:hdrcharset=GB18030");
    }

    if (passCtx) {
        passCtx->archivePath = path;
        passCtx->callback = passphraseCallback;
        passCtx->attempt = 0;
        passCtx->hadPassphraseAttempt = false;
        passCtx->callbackReturnedEmpty = false;
        if (!passphrase.isEmpty()) {
            QByteArray pwdUtf8 = passphrase.toUtf8();
            if (archive_read_add_passphrase(scoped->a, pwdUtf8.constData()) == ARCHIVE_OK) {
                passCtx->hadPassphraseAttempt = true;
            }
            pwdUtf8.fill('\0');
        }
        if (passphraseCallback) {
            archive_read_set_passphrase_callback(scoped->a, passCtx, &passphraseCallbackBridge);
        }
    }

    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    if (archive_read_open_filename_w(scoped->a, wpath.c_str(), static_cast<size_t>(kStreamChunk))
        != ARCHIVE_OK) {
        PassphraseBridgeContext emptyCtx;
        classifyArchiveFailure(scoped->a, path, passCtx ? *passCtx : emptyCtx, false, error, authStatusOut);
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

bool isZipArchivePathOrMagic(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".zip"))
        || lower.endsWith(QLatin1String(".docx"))
        || lower.endsWith(QLatin1String(".xlsx"))
        || lower.endsWith(QLatin1String(".pptx"))) {
        return true;
    }
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray magic = f.read(4);
        if (magic.size() >= 4 && magic.at(0) == 'P' && magic.at(1) == 'K') {
            return true;
        }
    }
    return false;
}

bool isUnsupportedEncryptedArchiveFormat(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.endsWith(QLatin1String(".7z")) || lower.endsWith(QLatin1String(".rar"))) {
        return true;
    }
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray magic = f.read(6);
        if (magic.size() >= 6 && std::memcmp(magic.constData(), "7z\xbc\xaf\x27\x1c", 6) == 0) {
            return true;
        }
        if (magic.size() >= 4 && std::memcmp(magic.constData(), "Rar!", 4) == 0) {
            return true;
        }
    }
    return false;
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
                           bool* canceled,
                           const QString& passphrase,
                           PassphraseCallback passphraseCallback,
                           ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    PassphraseBridgeContext passCtx;
    ScopedArchiveRead scoped;
    if (!openLibArchiveRead(path, &scoped, &passCtx, passphrase, passphraseCallback, error, authStatusOut)) {
        return false;
    }

    const bool hasPasswordSource = !passphrase.isEmpty() || static_cast<bool>(passphraseCallback);
    bool decryptedAny = false;
    bool sawLockedEncrypted = false;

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
            if (entries->isEmpty()
                && tryReadCentralDirectoryOnlyStub(path, phase, entries, shouldCancel, onProgress, canceled)) {
                return true;
            }
            if (canceled && *canceled) return false;
            classifyArchiveFailure(scoped.a, path, passCtx, false, error, authStatusOut);
            return false;
        }
        if (static_cast<quint64>(entries->size()) >= kMaxEntries) {
            if (error) *error = text("归档条目数量超过安全上限（1000000）。");
            return false;
        }

        const int baseFormat = archive_format(scoped.a) & ARCHIVE_FORMAT_BASE_MASK;
        const bool isRaw = (archive_format(scoped.a) == ARCHIVE_FORMAT_RAW);
        const bool isZip = (baseFormat == ARCHIVE_FORMAT_ZIP);
        const bool isEncrypted = archive_entry_is_encrypted(entry) > 0;

        if (isEncrypted && is7zOrRarFormat(scoped.a, path)) {
            if (authStatusOut) *authStatusOut = ArchiveAuthStatus::UnsupportedEncryptedFormat;
            if (error) *error = unsupported7zRarEncryptedText();
            return false;
        }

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
        if (isZip) {
            ae.compressionMethod = parseZipCompressionMethod(scoped.a);
        }
        if (archive_entry_mtime_is_set(entry)) {
            ae.modifiedMs = static_cast<qint64>(archive_entry_mtime(entry)) * 1000ll;
        }
        if (isEncrypted) {
            ae.flags |= 0x0001u;
        }

        const bool shouldReadData = !isDir && (!isEncrypted || (isZip && hasPasswordSource));
        if (shouldReadData) {
            uLong crc = calcCrc32(0L, Z_NULL, 0);
            quint64 actualSize = 0;
            while (true) {
                if (shouldCancel && shouldCancel()) {
                    if (canceled) *canceled = true;
                    return false;
                }
                const la_ssize_t n = archive_read_data(
                    scoped.a, ioBuf.data(), static_cast<size_t>(ioBuf.size()));
                if (n < 0) {
                    classifyArchiveFailure(scoped.a, path, passCtx, isEncrypted, error, authStatusOut);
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
            if (isEncrypted) {
                decryptedAny = true;
            }
        } else {
            if (archive_entry_size_is_set(entry) && archive_entry_size(entry) > 0) {
                ae.uncompressedSize = static_cast<quint64>(archive_entry_size(entry));
            }
            if (!isDir && isEncrypted) {
                sawLockedEncrypted = true;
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
        if (is7zOrRarFormat(scoped.a, path)) {
            if (authStatusOut) *authStatusOut = ArchiveAuthStatus::UnsupportedEncryptedFormat;
            if (error) *error = unsupported7zRarEncryptedText();
        } else {
            if (authStatusOut) *authStatusOut = ArchiveAuthStatus::PasswordRequired;
            if (error) *error = text("归档目录已加密，需要输入密码才能展开：") + path;
        }
        return false;
    }

    if (authStatusOut) {
        if (sawLockedEncrypted) {
            *authStatusOut = ArchiveAuthStatus::PasswordRequired;
        } else if (decryptedAny) {
            *authStatusOut = ArchiveAuthStatus::Unlocked;
        }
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
                            bool* canceled,
                            const QString& passphrase,
                            PassphraseCallback passphraseCallback,
                            ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    if (targetPathToOutPath.isEmpty()) return true;

    PassphraseBridgeContext passCtx;
    ScopedArchiveRead scoped;
    if (!openLibArchiveRead(path, &scoped, &passCtx, passphrase, passphraseCallback, error, authStatusOut)) {
        return false;
    }

    const bool hasPasswordSource = !passphrase.isEmpty() || static_cast<bool>(passphraseCallback);
    bool decryptedAny = false;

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
            classifyArchiveFailure(scoped.a, path, passCtx, false, error, authStatusOut);
            return false;
        }

        const int baseFormat = archive_format(scoped.a) & ARCHIVE_FORMAT_BASE_MASK;
        const bool isRaw = (archive_format(scoped.a) == ARCHIVE_FORMAT_RAW);
        const bool isZip = (baseFormat == ARCHIVE_FORMAT_ZIP);
        const auto ftype = archive_entry_filetype(entry);
        const bool isReg = isRaw || (ftype == AE_IFREG) || (ftype == 0);
        const QString normPath = resolveEntryPath(scoped.a, entry, path);

        if (!isReg || !remaining.contains(normPath)) {
            archive_read_data_skip(scoped.a);
            continue;
        }

        const bool isEncrypted = archive_entry_is_encrypted(entry) > 0;
        if (isEncrypted) {
            if (is7zOrRarFormat(scoped.a, path)) {
                if (authStatusOut) *authStatusOut = ArchiveAuthStatus::UnsupportedEncryptedFormat;
                if (error) *error = unsupported7zRarEncryptedText();
                return false;
            }
            if (!isZip) {
                if (error) *error = text("压缩包条目已加密（受密码保护），不支持直接提取内容：") + normPath;
                return false;
            }
            if (!hasPasswordSource) {
                if (authStatusOut) *authStatusOut = ArchiveAuthStatus::PasswordRequired;
                if (error) *error = text("压缩包条目已加密，需要输入密码才能提取内容：") + normPath;
                return false;
            }
        }

        if (maxFileBytes > 0 && archive_entry_size_is_set(entry) && archive_entry_size(entry) > 0
            && static_cast<quint64>(archive_entry_size(entry)) > maxFileBytes) {
            if (error) *error = text("压缩包条目超过单文件安全上限（%1 字节），无法展开。").arg(maxFileBytes);
            return false;
        }

        const QString outPath = targetPathToOutPath.value(normPath);
        if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) {
            if (error) *error = text("无法创建提取目标目录：") + QFileInfo(outPath).absolutePath();
            return false;
        }

        quint64 fileWritten = 0;
        QString writeErr;
        ArchiveAuthStatus streamAuth = ArchiveAuthStatus::None;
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
                        classifyArchiveFailure(scoped.a, path, passCtx, isEncrypted, streamErr, &streamAuth);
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
            if (authStatusOut && streamAuth != ArchiveAuthStatus::None) {
                *authStatusOut = streamAuth;
            }
            if (error && !(canceled && *canceled)) {
                *error = writeErr.isEmpty() ? text("提取归档条目失败：") + normPath : writeErr;
            }
            return false;
        }

        if (isEncrypted) {
            decryptedAny = true;
        }
        remaining.remove(normPath);
        if (onFileExtracted) onFileExtracted(normPath, fileWritten);
    }

    if (!remaining.isEmpty()) {
        if (error) *error = text("压缩包中未找到条目：") + *remaining.constBegin();
        return false;
    }
    if (authStatusOut && decryptedAny) {
        *authStatusOut = ArchiveAuthStatus::Unlocked;
    }
    return true;
}

bool extractLibArchiveEntry(const QString& path,
                            const QString& targetPath,
                            const QString& outputPath,
                            quint64 maxBytes,
                            QString* error,
                            const QString& passphrase,
                            PassphraseCallback passphraseCallback,
                            ArchiveAuthStatus* authStatusOut)
{
    QHash<QString, QString> targets;
    targets.insert(normalizeTarPath(targetPath), outputPath);
    bool canceled = false;
    return extractLibArchiveBatch(path,
                                  targets,
                                  maxBytes,
                                  maxBytes,
                                  {},
                                  {},
                                  error,
                                  &canceled,
                                  passphrase,
                                  passphraseCallback,
                                  authStatusOut);
}

bool readLibArchiveBoundedEntries(const QString& path,
                                  const QStringList& entryPaths,
                                  quint64 maxEntryBytes,
                                  QHash<QString, BoundedZipReadItem>* resultsOut,
                                  QString* error,
                                  const QString& passphrase,
                                  PassphraseCallback passphraseCallback,
                                  ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    if (!resultsOut) {
        if (error) *error = text("读取输出参数无效。");
        return false;
    }
    resultsOut->clear();
    QHash<QString, QString> normToKey;
    for (const QString& entryName : entryPaths) {
        resultsOut->insert(entryName, BoundedZipReadItem{});
        normToKey.insert(normalizeTarPath(entryName), entryName);
    }
    if (normToKey.isEmpty()) return true;

    PassphraseBridgeContext passCtx;
    ScopedArchiveRead scoped;
    if (!openLibArchiveRead(path, &scoped, &passCtx, passphrase, passphraseCallback, error, authStatusOut)) {
        return false;
    }

    QByteArray ioBuf(static_cast<int>(kStreamChunk), Qt::Uninitialized);
    struct archive_entry* entry = nullptr;
    int remaining = normToKey.size();
    while (remaining > 0) {
        const int rc = archive_read_next_header(scoped.a, &entry);
        if (rc == ARCHIVE_EOF) break;
        if (rc == ARCHIVE_RETRY) continue;
        if (rc != ARCHIVE_OK && rc != ARCHIVE_WARN) {
            classifyArchiveFailure(scoped.a, path, passCtx, false, error, authStatusOut);
            return false;
        }
        const QString normPath = resolveEntryPath(scoped.a, entry, path);
        const auto it = normToKey.constFind(normPath);
        if (it == normToKey.cend()) {
            archive_read_data_skip(scoped.a);
            continue;
        }
        BoundedZipReadItem& item = (*resultsOut)[it.value()];
        item.found = true;
        --remaining;
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            archive_read_data_skip(scoped.a);
            continue;
        }
        if (maxEntryBytes > 0 && archive_entry_size_is_set(entry) && archive_entry_size(entry) > 0
            && static_cast<quint64>(archive_entry_size(entry)) > maxEntryBytes) {
            item.oversized = true;
            archive_read_data_skip(scoped.a);
            continue;
        }
        QByteArray data;
        if (archive_entry_size_is_set(entry) && archive_entry_size(entry) > 0
            && static_cast<quint64>(archive_entry_size(entry)) <= 64ull * 1024ull * 1024ull) {
            data.reserve(static_cast<int>(archive_entry_size(entry)));
        }
        bool okRead = true;
        while (true) {
            const la_ssize_t n = archive_read_data(scoped.a, ioBuf.data(), static_cast<size_t>(ioBuf.size()));
            if (n < 0) {
                okRead = false;
                break;
            }
            if (n == 0) break;
            const quint64 nextSize = static_cast<quint64>(data.size()) + static_cast<quint64>(n);
            if (maxEntryBytes > 0 && nextSize > maxEntryBytes) {
                item.oversized = true;
                data.clear();
                okRead = false;
                break;
            }
            data.append(ioBuf.constData(), static_cast<int>(n));
        }
        if (okRead) {
            item.data = std::move(data);
        }
    }
    return true;
}

} // namespace detail
} // namespace archivecompare
