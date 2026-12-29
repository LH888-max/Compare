// xlsxzipreader.cpp

#include "xlsxzipreader_p.h"

#include <QtZlib/zlib.h>

#include <algorithm>
#include <cstring>
#include <limits>

QT_BEGIN_NAMESPACE_XLSX

namespace {

constexpr quint32 kSigLocalHeader = 0x04034b50u;
constexpr quint32 kSigCentralDir = 0x02014b50u;
constexpr quint32 kSigEocd = 0x06054b50u;
constexpr quint32 kSigZip64Eocd = 0x06064b50u;
constexpr quint32 kSigZip64Locator = 0x07064b50u;
constexpr quint64 kMaxCentralDirBytes = 256ull * 1024ull * 1024ull;
constexpr quint64 kStreamChunkBytes = 64ull * 1024ull;

quint16 readLe16(const QByteArray &buf, qsizetype offset)
{
    const auto *b = reinterpret_cast<const unsigned char *>(buf.constData() + offset);
    return static_cast<quint16>(b[0]) | (static_cast<quint16>(b[1]) << 8);
}

quint32 readLe32(const QByteArray &buf, qsizetype offset)
{
    const auto *b = reinterpret_cast<const unsigned char *>(buf.constData() + offset);
    return static_cast<quint32>(b[0])
        | (static_cast<quint32>(b[1]) << 8)
        | (static_cast<quint32>(b[2]) << 16)
        | (static_cast<quint32>(b[3]) << 24);
}

quint64 readLe64(const QByteArray &buf, qsizetype offset)
{
    return static_cast<quint64>(readLe32(buf, offset))
        | (static_cast<quint64>(readLe32(buf, offset + 4)) << 32);
}

bool isValidUtf8Bytes(const QByteArray &bytes)
{
    const auto *p = reinterpret_cast<const unsigned char *>(bytes.constData());
    const qsizetype len = bytes.size();
    qsizetype i = 0;
    while (i < len) {
        const unsigned char c = p[i];
        if (c < 0x80u) {
            ++i;
            continue;
        }
        int extra = 0;
        quint32 cp = 0;
        if ((c & 0xE0u) == 0xC0u) {
            extra = 1;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0u) == 0xE0u) {
            extra = 2;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8u) == 0xF0u) {
            extra = 3;
            cp = c & 0x07u;
        } else {
            return false;
        }
        if (i + extra >= len) return false;
        for (int k = 1; k <= extra; ++k) {
            if ((p[i + k] & 0xC0u) != 0x80u) return false;
            cp = (cp << 6) | (p[i + k] & 0x3Fu);
        }
        if ((extra == 1 && cp < 0x80u)
            || (extra == 2 && cp < 0x800u)
            || (extra == 3 && (cp < 0x10000u || cp > 0x10FFFFu))
            || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return false;
        }
        i += extra + 1;
    }
    return true;
}

QString decodeEntryName(const QByteArray &raw, quint16 flags)
{
    if ((flags & 0x0800u) != 0 || isValidUtf8Bytes(raw)) {
        return QString::fromUtf8(raw.constData(), raw.size());
    }
    return QString::fromLocal8Bit(raw.constData(), raw.size());
}

struct InflateStreamGuard {
    z_stream *strm = nullptr;
    ~InflateStreamGuard()
    {
        if (strm) {
            ::inflateEnd(strm);
        }
    }
};

} // namespace

ZipReader::ZipReader(const QString &filePath)
    : m_ownedFile(std::make_unique<QFile>(filePath)),
      m_device(m_ownedFile.get())
{
    if (m_ownedFile->open(QIODevice::ReadOnly)) {
        init();
    }
}

ZipReader::ZipReader(QIODevice *device)
    : m_device(device)
{
    if (m_device) {
        if (!m_device->isOpen()) {
            m_device->open(QIODevice::ReadOnly);
        }
        if (m_device->isOpen()) {
            init();
        }
    }
}

ZipReader::~ZipReader() = default;

void ZipReader::init()
{
    if (!m_device || !m_device->isOpen() || m_device->isSequential()) {
        return;
    }
    const qint64 fileSize = m_device->size();
    if (fileSize < 22) {
        return;
    }

    const qint64 tailSize = qMin<qint64>(fileSize, 65535ll + 22ll);
    if (!m_device->seek(fileSize - tailSize)) {
        return;
    }
    const QByteArray tail = m_device->read(tailSize);
    if (tail.size() != tailSize) {
        return;
    }

    qsizetype eocdPos = -1;
    for (qsizetype i = tail.size() - 22; i >= 0; --i) {
        if (readLe32(tail, i) != kSigEocd) continue;
        const quint16 commentLen = readLe16(tail, i + 20);
        if (i + 22 + static_cast<qsizetype>(commentLen) == tail.size()) {
            eocdPos = i;
            break;
        }
    }
    if (eocdPos < 0) {
        return;
    }

    quint64 entryCount = readLe16(tail, eocdPos + 10);
    quint64 cdSize = readLe32(tail, eocdPos + 12);
    quint64 cdOffset = readLe32(tail, eocdPos + 16);

    const bool needsZip64 = (entryCount == 0xFFFFu
                             || cdSize == 0xFFFFFFFFu
                             || cdOffset == 0xFFFFFFFFu);
    if (needsZip64) {
        const qint64 eocdFileOffset = (fileSize - tailSize) + static_cast<qint64>(eocdPos);
        if (eocdFileOffset < 20 || !m_device->seek(eocdFileOffset - 20)) {
            return;
        }
        const QByteArray locator = m_device->read(20);
        if (locator.size() != 20 || readLe32(locator, 0) != kSigZip64Locator) {
            return;
        }
        const quint64 z64Offset = readLe64(locator, 8);
        if (z64Offset > static_cast<quint64>((std::numeric_limits<qint64>::max)())
            || !m_device->seek(static_cast<qint64>(z64Offset))) {
            return;
        }
        const QByteArray z64 = m_device->read(56);
        if (z64.size() != 56 || readLe32(z64, 0) != kSigZip64Eocd) {
            return;
        }
        entryCount = readLe64(z64, 32);
        cdSize = readLe64(z64, 40);
        cdOffset = readLe64(z64, 48);
    }

    if (entryCount > QXLSX_MAX_PACKAGE_ENTRIES
        || cdSize > kMaxCentralDirBytes
        || cdOffset > static_cast<quint64>(fileSize)
        || cdSize > static_cast<quint64>(fileSize) - cdOffset) {
        m_overflowed = (entryCount > QXLSX_MAX_PACKAGE_ENTRIES || cdSize > kMaxCentralDirBytes);
        return;
    }

    if (!m_device->seek(static_cast<qint64>(cdOffset))) {
        return;
    }
    const QByteArray cd = m_device->read(static_cast<qint64>(cdSize));
    if (static_cast<quint64>(cd.size()) != cdSize) {
        return;
    }

    m_exists = true;
    quint64 totalDeclared = 0;
    qsizetype pos = 0;
    quint64 parsedCount = 0;
    while (pos + 46 <= cd.size()) {
        if (readLe32(cd, pos) != kSigCentralDir) {
            break;
        }
        if (++parsedCount > QXLSX_MAX_PACKAGE_ENTRIES) {
            m_filePaths.clear();
            m_entries.clear();
            m_overflowed = true;
            return;
        }
        const quint16 flags = readLe16(cd, pos + 8);
        const quint16 method = readLe16(cd, pos + 10);
        quint64 compSize = readLe32(cd, pos + 20);
        quint64 uncompSize = readLe32(cd, pos + 24);
        const quint16 nameLen = readLe16(cd, pos + 28);
        const quint16 extraLen = readLe16(cd, pos + 30);
        const quint16 commentLen = readLe16(cd, pos + 32);
        const quint32 extAttr = readLe32(cd, pos + 38);
        quint64 localOff = readLe32(cd, pos + 42);

        const qsizetype recordTail = pos + 46
            + static_cast<qsizetype>(nameLen)
            + static_cast<qsizetype>(extraLen)
            + static_cast<qsizetype>(commentLen);
        if (recordTail > cd.size()) {
            m_filePaths.clear();
            m_entries.clear();
            return;
        }

        if (uncompSize == 0xFFFFFFFFu || compSize == 0xFFFFFFFFu || localOff == 0xFFFFFFFFu) {
            qsizetype ep = pos + 46 + static_cast<qsizetype>(nameLen);
            const qsizetype epEnd = ep + static_cast<qsizetype>(extraLen);
            while (ep + 4 <= epEnd) {
                const quint16 headerId = readLe16(cd, ep);
                const quint16 dataSize = readLe16(cd, ep + 2);
                ep += 4;
                if (ep + static_cast<qsizetype>(dataSize) > epEnd) break;
                if (headerId == 0x0001u) {
                    qsizetype zp = ep;
                    const qsizetype zpEnd = ep + static_cast<qsizetype>(dataSize);
                    if (uncompSize == 0xFFFFFFFFu && zp + 8 <= zpEnd) {
                        uncompSize = readLe64(cd, zp);
                        zp += 8;
                    }
                    if (compSize == 0xFFFFFFFFu && zp + 8 <= zpEnd) {
                        compSize = readLe64(cd, zp);
                        zp += 8;
                    }
                    if (localOff == 0xFFFFFFFFu && zp + 8 <= zpEnd) {
                        localOff = readLe64(cd, zp);
                    }
                    break;
                }
                ep += static_cast<qsizetype>(dataSize);
            }
        }

        if (uncompSize > m_maxPartBytes
            || totalDeclared > m_maxTotalBytes
            || uncompSize > m_maxTotalBytes - totalDeclared) {
            m_filePaths.clear();
            m_entries.clear();
            m_overflowed = true;
            return;
        }
        totalDeclared += uncompSize;

        const QByteArray rawName = cd.mid(pos + 46, static_cast<qsizetype>(nameLen));
        const QString filePath = decodeEntryName(rawName, flags);
        const bool isDir = filePath.endsWith(QLatin1Char('/'));
        const quint32 unixMode = (extAttr >> 16) & 0xF000u;
        const bool isSymLink = (unixMode == 0xA000u);

        if (!isDir && !isSymLink && !filePath.isEmpty()) {
            ZipEntry entry;
            entry.localHeaderOffset = localOff;
            entry.compressedSize = compSize;
            entry.declaredUncompressedSize = uncompSize;
            entry.method = method;
            entry.flags = flags;
            if (!m_entries.contains(filePath)) {
                m_filePaths.append(filePath);
            }
            m_entries.insert(filePath, entry);
        }

        pos = recordTail;
    }

    m_safe = true;
}

bool ZipReader::exists() const
{
    return m_exists && m_safe;
}

bool ZipReader::isSafe() const
{
    return m_safe;
}

bool ZipReader::overflowed() const
{
    return m_overflowed;
}

void ZipReader::setMaxPartBytes(quint64 maxBytes)
{
    if (maxBytes > 0) {
        m_maxPartBytes = qMin<quint64>(maxBytes, QXLSX_MAX_XML_PART_BYTES);
    }
}

void ZipReader::setMaxTotalBytes(quint64 maxBytes)
{
    if (maxBytes > 0) {
        m_maxTotalBytes = qMin<quint64>(maxBytes, QXLSX_MAX_PACKAGE_UNCOMPRESSED_BYTES);
    }
}

QStringList ZipReader::filePaths() const
{
    return m_filePaths;
}

QByteArray ZipReader::fileData(const QString &fileName, quint64 maxBytes) const
{
    if (!m_exists || !m_safe || !m_device || !m_device->isOpen()) {
        return QByteArray();
    }
    const auto it = m_entries.constFind(fileName);
    if (it == m_entries.constEnd()) {
        return QByteArray();
    }
    const ZipEntry &entry = it.value();

    const quint64 effectivePartCap = qMin<quint64>(maxBytes, m_maxPartBytes);
    if (m_totalExtractedBytes >= m_maxTotalBytes) {
        m_safe = false;
        m_overflowed = true;
        return QByteArray();
    }
    const quint64 remainingTotal = m_maxTotalBytes - m_totalExtractedBytes;
    const quint64 hardCap = qMin<quint64>(effectivePartCap, remainingTotal);

    const qint64 fileSize = m_device->size();
    if (entry.localHeaderOffset > static_cast<quint64>(fileSize)
        || static_cast<quint64>(fileSize) - entry.localHeaderOffset < 30ull) {
        return QByteArray();
    }
    if (!m_device->seek(static_cast<qint64>(entry.localHeaderOffset))) {
        return QByteArray();
    }
    const QByteArray localHeader = m_device->read(30);
    if (localHeader.size() != 30 || readLe32(localHeader, 0) != kSigLocalHeader) {
        return QByteArray();
    }
    const quint16 localNameLen = readLe16(localHeader, 26);
    const quint16 localExtraLen = readLe16(localHeader, 28);
    const quint64 dataOffset = entry.localHeaderOffset + 30ull
        + static_cast<quint64>(localNameLen) + static_cast<quint64>(localExtraLen);
    if (dataOffset > static_cast<quint64>(fileSize)
        || !m_device->seek(static_cast<qint64>(dataOffset))) {
        return QByteArray();
    }
    const quint64 availInFile = static_cast<quint64>(fileSize) - dataOffset;

    if (entry.method == 0u) {
        const quint64 storedSize = entry.compressedSize > 0
            ? entry.compressedSize
            : entry.declaredUncompressedSize;
        if (storedSize > hardCap) {
            m_safe = false;
            m_overflowed = true;
            return QByteArray();
        }
        if (storedSize > availInFile) {
            return QByteArray();
        }
        QByteArray out;
        out.reserve(static_cast<qsizetype>(qMin<quint64>(storedSize, 64ull * 1024ull * 1024ull)));
        quint64 remaining = storedSize;
        char buf[kStreamChunkBytes];
        while (remaining > 0) {
            const qint64 toRead = static_cast<qint64>(qMin<quint64>(remaining, kStreamChunkBytes));
            const qint64 got = m_device->read(buf, toRead);
            if (got <= 0) {
                return QByteArray();
            }
            const quint64 gotU = static_cast<quint64>(got);
            if (gotU > hardCap || static_cast<quint64>(out.size()) > hardCap - gotU) {
                m_safe = false;
                m_overflowed = true;
                return QByteArray();
            }
            out.append(buf, static_cast<qsizetype>(got));
            remaining -= gotU;
        }
        m_totalExtractedBytes += static_cast<quint64>(out.size());
        return out;
    }

    if (entry.method != 8u) {
        return QByteArray();
    }

    z_stream strm;
    std::memset(&strm, 0, sizeof(strm));
    if (::inflateInit2(&strm, -MAX_WBITS) != Z_OK) {
        return QByteArray();
    }
    InflateStreamGuard guard{&strm};

    const quint64 maxCompBytes = (entry.compressedSize > 0 && entry.compressedSize <= availInFile)
        ? entry.compressedSize
        : availInFile;

    QByteArray out;
    if (entry.declaredUncompressedSize > 0) {
        const quint64 reserveHint = qMin<quint64>(
            entry.declaredUncompressedSize,
            qMin<quint64>(hardCap, 16ull * 1024ull * 1024ull));
        out.reserve(static_cast<qsizetype>(reserveHint));
    }

    unsigned char inBuf[kStreamChunkBytes];
    unsigned char outBuf[kStreamChunkBytes];
    quint64 compRemaining = maxCompBytes;
    bool streamEnded = false;

    while (!streamEnded) {
        if (strm.avail_in == 0) {
            if (compRemaining == 0) {
                break;
            }
            const qint64 toRead = static_cast<qint64>(qMin<quint64>(compRemaining, kStreamChunkBytes));
            const qint64 got = m_device->read(reinterpret_cast<char *>(inBuf), toRead);
            if (got <= 0) {
                return QByteArray();
            }
            strm.next_in = inBuf;
            strm.avail_in = static_cast<uInt>(got);
            compRemaining -= static_cast<quint64>(got);
        }

        while (strm.avail_in > 0 && !streamEnded) {
            strm.next_out = outBuf;
            strm.avail_out = static_cast<uInt>(kStreamChunkBytes);
            const int rc = ::inflate(&strm, Z_NO_FLUSH);
            const quint64 produced = kStreamChunkBytes - static_cast<quint64>(strm.avail_out);
            if (produced > 0) {
                if (produced > hardCap || static_cast<quint64>(out.size()) > hardCap - produced) {
                    m_safe = false;
                    m_overflowed = true;
                    return QByteArray();
                }
                out.append(reinterpret_cast<const char *>(outBuf), static_cast<qsizetype>(produced));
            }
            if (rc == Z_STREAM_END) {
                streamEnded = true;
                break;
            }
            if (rc == Z_BUF_ERROR) {
                break;
            }
            if (rc != Z_OK) {
                return QByteArray();
            }
        }
    }

    while (!streamEnded) {
        strm.next_out = outBuf;
        strm.avail_out = static_cast<uInt>(kStreamChunkBytes);
        const int rc = ::inflate(&strm, Z_FINISH);
        const quint64 produced = kStreamChunkBytes - static_cast<quint64>(strm.avail_out);
        if (produced > 0) {
            if (produced > hardCap || static_cast<quint64>(out.size()) > hardCap - produced) {
                m_safe = false;
                m_overflowed = true;
                return QByteArray();
            }
            out.append(reinterpret_cast<const char *>(outBuf), static_cast<qsizetype>(produced));
        }
        if (rc == Z_STREAM_END) {
            streamEnded = true;
            break;
        }
        if (rc != Z_OK) {
            return QByteArray();
        }
    }

    m_totalExtractedBytes += static_cast<quint64>(out.size());
    return out;
}

QT_END_NAMESPACE_XLSX
