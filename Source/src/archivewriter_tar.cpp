#include "archivewriter.h"

#include "atomicdocumentwriter.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace archivewriter {
namespace detail {

namespace {

constexpr quint64 kMaxTarBytes = 256ull * 1024ull * 1024ull;
constexpr int kTarBlockSize = 512;

bool isGzipTarPath(const QString& path)
{
    const QString lower = path.trimmed().toLower();
    return lower.endsWith(QStringLiteral(".tar.gz")) || lower.endsWith(QStringLiteral(".tgz"));
}

bool readOctal(const char* buf, int len, quint64* out)
{
    int i = 0;
    while (i < len && (buf[i] == ' ' || buf[i] == '\0')) ++i;
    if (i < len && (static_cast<unsigned char>(buf[i]) & 0x80u)) {
        // GNU base-256 big-endian
        quint64 val = static_cast<unsigned char>(buf[i]) & 0x7Fu;
        for (int k = i + 1; k < len; ++k) {
            val = (val << 8) | static_cast<unsigned char>(buf[k]);
        }
        *out = val;
        return true;
    }
    quint64 val = 0;
    for (; i < len && buf[i] != '\0' && buf[i] != ' '; ++i) {
        if (buf[i] < '0' || buf[i] > '7') return false;
        val = (val << 3) | static_cast<quint64>(buf[i] - '0');
    }
    *out = val;
    return true;
}

void writeOctal(char* dst, int fieldLen, quint64 value)
{
    std::memset(dst, '0', static_cast<size_t>(fieldLen - 1));
    dst[fieldLen - 1] = '\0';
    int pos = fieldLen - 2;
    while (pos >= 0 && value > 0) {
        dst[pos--] = static_cast<char>('0' + (value & 7ull));
        value >>= 3;
    }
}

void writeTarHeader(QByteArray* out,
                    const QByteArray& nameUtf8,
                    quint64 size,
                    qint64 mtimeSec,
                    char typeFlag)
{
    if (nameUtf8.size() > 100 && typeFlag != 'L') {
        QByteArray longName = nameUtf8;
        longName.append('\0');
        writeTarHeader(out, QByteArrayLiteral("././@LongLink"),
                       static_cast<quint64>(longName.size()), 0, 'L');
        out->append(longName);
        const int pad = (kTarBlockSize - (longName.size() % kTarBlockSize)) % kTarBlockSize;
        if (pad > 0) out->append(QByteArray(pad, '\0'));
    }

    char hdr[kTarBlockSize];
    std::memset(hdr, 0, sizeof(hdr));
    const int copyName = std::min<int>(nameUtf8.size(), 100);
    std::memcpy(hdr, nameUtf8.constData(), static_cast<size_t>(copyName));
    writeOctal(hdr + 100, 8, typeFlag == '5' ? 0755u : 0644u);
    writeOctal(hdr + 108, 8, 0);
    writeOctal(hdr + 116, 8, 0);
    writeOctal(hdr + 124, 12, size);
    writeOctal(hdr + 136, 12, mtimeSec > 0 ? static_cast<quint64>(mtimeSec) : 0ull);
    std::memset(hdr + 148, ' ', 8);
    hdr[156] = typeFlag;
    std::memcpy(hdr + 257, "ustar", 6);
    hdr[263] = '0';
    hdr[264] = '0';

    quint64 chksum = 0;
    for (int i = 0; i < kTarBlockSize; ++i) {
        chksum += static_cast<unsigned char>(hdr[i]);
    }
    writeOctal(hdr + 148, 7, chksum);
    hdr[155] = ' ';
    out->append(hdr, kTarBlockSize);
}

bool normalizeExistingTarPath(const QString& raw, QString* normalizedOut, bool* isRootDot)
{
    if (isRootDot) *isRootDot = false;
    QString p = raw;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.contains(QLatin1Char(':')) || p.contains(QChar(0)) || p.startsWith(QLatin1Char('/'))) {
        return false;
    }
    const QStringList rawParts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList parts;
    parts.reserve(rawParts.size());
    for (const QString& seg : rawParts) {
        if (seg == QLatin1String(".")) continue;
        if (seg == QLatin1String("..")) return false;
        parts.append(seg);
    }
    if (parts.isEmpty()) {
        if (isRootDot) *isRootDot = true;
        return false;
    }
    QString clean = parts.join(QLatin1Char('/'));
    if (p.endsWith(QLatin1Char('/'))) clean.append(QLatin1Char('/'));
    if (normalizedOut) *normalizedOut = clean;
    return true;
}

bool appendTarChecked(QByteArray* outTar, const char* data, qint64 len, QString* error)
{
    if (len <= 0) return true;
    if (static_cast<quint64>(outTar->size()) > kMaxTarBytes
        || static_cast<quint64>(len) > kMaxTarBytes - static_cast<quint64>(outTar->size())) {
        if (error) *error = QStringLiteral("输出 TAR 归档体积超过 256 MiB 上限。");
        return false;
    }
    outTar->append(data, static_cast<qsizetype>(len));
    return true;
}

bool appendZeroPad(QByteArray* outTar, qint64 payloadSize, QString* error)
{
    const int rem = static_cast<int>(payloadSize % kTarBlockSize);
    if (rem == 0) return true;
    const QByteArray pad(kTarBlockSize - rem, '\0');
    return appendTarChecked(outTar, pad.constData(), pad.size(), error);
}

bool gunzipBytes(const QByteArray& gzData, QByteArray* tarOut, QString* error)
{
    if (static_cast<quint64>(gzData.size()) > static_cast<quint64>(std::numeric_limits<uInt>::max())) {
        if (error) *error = QStringLiteral("TAR.GZ 压缩包体积超过单次处理上限。");
        return false;
    }
    z_stream zs{};
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) {
        if (error) *error = QStringLiteral("无法初始化 GZIP 解压引擎。");
        return false;
    }
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(gzData.constData()));
    zs.avail_in = static_cast<uInt>(gzData.size());
    QByteArray chunk(64 * 1024, Qt::Uninitialized);
    tarOut->clear();
    while (true) {
        zs.next_out = reinterpret_cast<Bytef*>(chunk.data());
        zs.avail_out = static_cast<uInt>(chunk.size());
        const int rc = inflate(&zs, Z_NO_FLUSH);
        const int produced = chunk.size() - static_cast<int>(zs.avail_out);
        if (produced > 0) {
            if (static_cast<quint64>(tarOut->size()) > kMaxTarBytes
                || static_cast<quint64>(produced) > kMaxTarBytes - static_cast<quint64>(tarOut->size())) {
                inflateEnd(&zs);
                if (error) *error = QStringLiteral("TAR.GZ 解压后体积超过 256 MiB 写入上限。");
                return false;
            }
            tarOut->append(chunk.constData(), produced);
        }
        if (rc == Z_STREAM_END) break;
        if (rc != Z_OK) {
            inflateEnd(&zs);
            if (error) *error = QStringLiteral("TAR.GZ 压缩包已损坏或无法解压。");
            return false;
        }
    }
    inflateEnd(&zs);
    return true;
}

bool gzipWriteStream(const QByteArray& tarBytes, QIODevice& out, QString* error)
{
    if (static_cast<quint64>(tarBytes.size()) > static_cast<quint64>(std::numeric_limits<uInt>::max())) {
        if (error) *error = QStringLiteral("TAR 归档体积超过压缩上限。");
        return false;
    }
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        if (error) *error = QStringLiteral("无法初始化 GZIP 压缩引擎。");
        return false;
    }
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(tarBytes.constData()));
    zs.avail_in = static_cast<uInt>(tarBytes.size());
    QByteArray chunk(64 * 1024, Qt::Uninitialized);
    int rc = Z_OK;
    while (rc != Z_STREAM_END) {
        zs.next_out = reinterpret_cast<Bytef*>(chunk.data());
        zs.avail_out = static_cast<uInt>(chunk.size());
        rc = deflate(&zs, Z_FINISH);
        if (rc != Z_OK && rc != Z_STREAM_END) {
            deflateEnd(&zs);
            if (error) *error = QStringLiteral("压缩 TAR.GZ 数据失败。");
            return false;
        }
        const qint64 produced = chunk.size() - static_cast<qint64>(zs.avail_out);
        if (produced > 0 && out.write(chunk.constData(), produced) != produced) {
            deflateEnd(&zs);
            if (error) *error = QStringLiteral("写入 TAR.GZ 临时文件失败。");
            return false;
        }
    }
    deflateEnd(&zs);
    return true;
}

struct TarEntryItem {
    QString path;
    QByteArray rawHeader;
    QByteArray rawMetaBlocks;
    QByteArray payload;
    qint64 mtimeSec = 0;
    char typeFlag = '0';
};

QByteArray extractPaxPath(const QByteArray& paxData)
{
    qsizetype p = 0;
    while (p < paxData.size()) {
        const qsizetype sp = paxData.indexOf(' ', p);
        if (sp <= p) break;
        bool ok = false;
        const int recLen = paxData.mid(p, sp - p).toInt(&ok);
        if (!ok || recLen <= 0 || p + recLen > paxData.size()) break;
        const QByteArray rec = paxData.mid(sp + 1, recLen - (sp - p) - 1);
        if (rec.startsWith("path=")) {
            QByteArray val = rec.mid(5);
            if (val.endsWith('\n')) val.chop(1);
            return val;
        }
        p += recLen;
    }
    return {};
}

bool parseTarEntries(const QByteArray& tarBytes,
                     QVector<TarEntryItem>* entries,
                     QVector<QByteArray>* globalHeaders,
                     QString* error)
{
    entries->clear();
    if (globalHeaders) globalHeaders->clear();
    qint64 pos = 0;
    QString pendingLongName;
    QByteArray pendingMetaBlocks;
    while (pos + kTarBlockSize <= tarBytes.size()) {
        const char* hdr = tarBytes.constData() + pos;
        bool allZero = true;
        for (int i = 0; i < kTarBlockSize; ++i) {
            if (hdr[i] != '\0') { allZero = false; break; }
        }
        if (allZero) break;

        quint64 size = 0;
        quint64 mtime = 0;
        if (!readOctal(hdr + 124, 12, &size)) {
            if (error) *error = QStringLiteral("TAR 归档头长度字段无效。");
            return false;
        }
        readOctal(hdr + 136, 12, &mtime);
        const char typeFlag = hdr[156] == '\0' ? '0' : hdr[156];

        QByteArray nameRaw(hdr, static_cast<int>(::strnlen(hdr, 100)));
        QByteArray prefixRaw(hdr + 345, static_cast<int>(::strnlen(hdr + 345, 155)));
        QString entryName = pendingLongName;
        pendingLongName.clear();
        if (entryName.isEmpty()) {
            const QByteArray full = prefixRaw.isEmpty() ? nameRaw : (prefixRaw + '/' + nameRaw);
            entryName = QString::fromUtf8(full);
        }

        const qint64 headerPos = pos;
        pos += kTarBlockSize;
        const quint64 avail = static_cast<quint64>(tarBytes.size() - pos);
        if (size > avail) {
            if (error) *error = QStringLiteral("TAR 归档数据被截断。");
            return false;
        }
        const quint64 rem = size % static_cast<quint64>(kTarBlockSize);
        const quint64 pad = rem == 0 ? 0 : (static_cast<quint64>(kTarBlockSize) - rem);
        if (pad > avail - size) {
            if (error) *error = QStringLiteral("TAR 归档数据块对齐被截断。");
            return false;
        }
        const QByteArray rawHdr = tarBytes.mid(static_cast<qsizetype>(headerPos), kTarBlockSize);
        const QByteArray data = tarBytes.mid(static_cast<qsizetype>(pos), static_cast<qsizetype>(size));
        const QByteArray rawBlockAndData = tarBytes.mid(
            static_cast<qsizetype>(headerPos),
            static_cast<qsizetype>(static_cast<quint64>(kTarBlockSize) + size + pad));
        pos += static_cast<qint64>(size + pad);

        if (typeFlag == 'L') {
            QByteArray ln = data;
            while (ln.endsWith('\0')) ln.chop(1);
            pendingLongName = QString::fromUtf8(ln);
            pendingMetaBlocks.append(rawBlockAndData);
            continue;
        }
        if (typeFlag == 'x') {
            const QByteArray paxPath = extractPaxPath(data);
            if (!paxPath.isEmpty()) pendingLongName = QString::fromUtf8(paxPath);
            pendingMetaBlocks.append(rawBlockAndData);
            continue;
        }
        if (typeFlag == 'g') {
            if (globalHeaders) globalHeaders->append(rawBlockAndData);
            continue;
        }
        bool isRootDot = false;
        QString norm;
        if (!normalizeExistingTarPath(entryName, &norm, &isRootDot)) {
            if (isRootDot) {
                TarEntryItem item;
                item.path = QStringLiteral(".");
                item.rawHeader = rawHdr;
                item.rawMetaBlocks = std::move(pendingMetaBlocks);
                pendingMetaBlocks.clear();
                item.payload = data;
                item.mtimeSec = static_cast<qint64>(mtime);
                item.typeFlag = typeFlag;
                entries->append(std::move(item));
                continue;
            }
            if (error) *error = QStringLiteral("TAR 归档包含不安全路径条目，已中止修改以防数据损坏：") + entryName;
            return false;
        }
        TarEntryItem item;
        item.path = norm;
        item.rawHeader = rawHdr;
        item.rawMetaBlocks = std::move(pendingMetaBlocks);
        pendingMetaBlocks.clear();
        item.payload = data;
        item.mtimeSec = static_cast<qint64>(mtime);
        item.typeFlag = typeFlag;
        entries->append(std::move(item));
    }
    return true;
}

bool matchesTarDelete(const QString& entryPath, const QString& deleteTarget, bool dirPrefix)
{
    if (entryPath.compare(deleteTarget, Qt::CaseSensitive) == 0) return true;
    if (dirPrefix) {
        QString prefix = deleteTarget;
        if (!prefix.endsWith(QLatin1Char('/'))) prefix.append(QLatin1Char('/'));
        return entryPath.startsWith(prefix, Qt::CaseSensitive);
    }
    return false;
}

} // namespace

bool isTarArchivePath(const QString& archivePath)
{
    const QString lower = archivePath.trimmed().toLower();
    return lower.endsWith(QStringLiteral(".tar"))
           || lower.endsWith(QStringLiteral(".tar.gz"))
           || lower.endsWith(QStringLiteral(".tgz"));
}

bool modifyTarArchive(const QString& archivePath,
                      const QVector<WriteOperation>& operations,
                      QString* error)
{
    if (operations.isEmpty()) return true;

    struct PreparedPut {
        QString path;
        QByteArray payload;
        qint64 mtimeSec = 0;
    };
    struct PreparedDel {
        QString path;
        bool dirPrefix = false;
    };
    QVector<PreparedPut> puts;
    QVector<PreparedDel> dels;
    QHash<QString, int> putIndexByPath;

    for (const WriteOperation& op : operations) {
        QString norm;
        if (!validateEntryPath(op.entryPath, &norm, error)) return false;
        if (op.kind == WriteOperation::DeletePath) {
            dels.append({norm, op.deleteDirectoryPrefix || norm.endsWith(QLatin1Char('/'))});
            continue;
        }
        PreparedPut put;
        put.path = norm;
        if (op.kind == WriteOperation::PutFile) {
            QFile f(op.localSourcePath);
            if (!f.open(QIODevice::ReadOnly)) {
                if (error) *error = QStringLiteral("无法读取要添加的本地文件：") + op.localSourcePath;
                return false;
            }
            if (static_cast<quint64>(f.size()) > kMaxTarBytes) {
                if (error) *error = QStringLiteral("单个文件超过 TAR 写入体积上限（256 MiB）。");
                return false;
            }
            put.payload = f.readAll();
            const QDateTime dt = op.modifiedUtc.isValid()
                ? op.modifiedUtc.toUTC()
                : QFileInfo(op.localSourcePath).lastModified().toUTC();
            put.mtimeSec = dt.toSecsSinceEpoch();
        } else {
            put.payload = op.payload;
            put.mtimeSec = (op.modifiedUtc.isValid() ? op.modifiedUtc.toUTC() : QDateTime::currentDateTimeUtc())
                               .toSecsSinceEpoch();
        }
        if (putIndexByPath.contains(norm)) {
            puts[putIndexByPath.value(norm)] = std::move(put);
        } else {
            putIndexByPath.insert(norm, puts.size());
            puts.append(std::move(put));
        }
    }

    const bool exists = QFileInfo::exists(archivePath);
    atomicwriter::FileSnapshot snap;
    QVector<TarEntryItem> existing;
    QVector<QByteArray> globalHeaders;
    if (exists) {
        if (!atomicwriter::captureSnapshot(archivePath, &snap)) {
            if (error) *error = QStringLiteral("无法读取目标归档文件快照：") + archivePath;
            return false;
        }
        QFile inFile(archivePath);
        if (!inFile.open(QIODevice::ReadOnly)) {
            if (error) *error = QStringLiteral("无法打开目标归档文件：") + archivePath;
            return false;
        }
        if (static_cast<quint64>(inFile.size()) > kMaxTarBytes) {
            if (error) *error = QStringLiteral("目标 TAR 归档超过 256 MiB 写入上限。");
            return false;
        }
        const QByteArray raw = inFile.readAll();
        inFile.close();
        QByteArray tarBytes;
        if (isGzipTarPath(archivePath)) {
            if (!gunzipBytes(raw, &tarBytes, error)) return false;
        } else {
            tarBytes = raw;
        }
        if (!parseTarEntries(tarBytes, &existing, &globalHeaders, error)) return false;
    }

    QByteArray outTar;
    outTar.reserve(64 * 1024);
    for (const QByteArray& gh : globalHeaders) {
        if (!appendTarChecked(&outTar, gh.constData(), gh.size(), error)) return false;
    }
    for (const TarEntryItem& item : existing) {
        bool drop = putIndexByPath.contains(item.path);
        if (!drop) {
            for (const PreparedDel& d : dels) {
                if (matchesTarDelete(item.path, d.path, d.dirPrefix)) {
                    drop = true;
                    break;
                }
            }
        }
        if (drop) continue;
        if (!item.rawHeader.isEmpty()) {
            if (!appendTarChecked(&outTar, item.rawMetaBlocks.constData(), item.rawMetaBlocks.size(), error)) return false;
            if (!appendTarChecked(&outTar, item.rawHeader.constData(), item.rawHeader.size(), error)) return false;
        } else {
            writeTarHeader(&outTar, item.path.toUtf8(), static_cast<quint64>(item.payload.size()),
                           item.mtimeSec, item.typeFlag);
        }
        if (!appendTarChecked(&outTar, item.payload.constData(), item.payload.size(), error)) return false;
        if (!appendZeroPad(&outTar, item.payload.size(), error)) return false;
    }
    for (const PreparedPut& put : puts) {
        QByteArray hdrBuf;
        writeTarHeader(&hdrBuf, put.path.toUtf8(), static_cast<quint64>(put.payload.size()),
                       put.mtimeSec, '0');
        if (!appendTarChecked(&outTar, hdrBuf.constData(), hdrBuf.size(), error)) return false;
        if (!appendTarChecked(&outTar, put.payload.constData(), put.payload.size(), error)) return false;
        if (!appendZeroPad(&outTar, put.payload.size(), error)) return false;
    }
    const QByteArray trailer(kTarBlockSize * 2, '\0');
    if (!appendTarChecked(&outTar, trailer.constData(), trailer.size(), error)) return false;

    const bool gzip = isGzipTarPath(archivePath);
    const auto writer = [&](QIODevice& out, QString* writeErr) -> bool {
        if (gzip) return gzipWriteStream(outTar, out, writeErr);
        if (out.write(outTar) != outTar.size()) {
            if (writeErr) *writeErr = QStringLiteral("写入 TAR 归档数据失败。");
            return false;
        }
        return true;
    };
    return atomicwriter::writeStream(archivePath, writer, exists ? &snap : nullptr, error);
}

} // namespace detail
} // namespace archivewriter
