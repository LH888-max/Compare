#include "mediacomparer_internal.h"
#include "i18n.h"

#include <QCryptographicHash>
#include <QtMath>

#include <cmath>
#include <cstring>

namespace mediacompare {
namespace detail {

namespace {

bool readEbmlId(const QByteArray& buf, int pos, quint32* idOut, int* lenOut)
{
    if (pos >= buf.size()) return false;
    const uchar first = static_cast<uchar>(buf.at(pos));
    if (first == 0) return false;
    int len = 1;
    uchar mask = 0x80;
    while (len <= 4 && (first & mask) == 0) {
        mask >>= 1;
        ++len;
    }
    if (len > 4 || pos + len > buf.size()) return false;
    quint32 id = 0;
    for (int i = 0; i < len; ++i) {
        id = (id << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    *idOut = id;
    *lenOut = len;
    return true;
}

bool readEbmlSize(const QByteArray& buf, int pos, quint64* sizeOut, int* lenOut, bool* unknownOut = nullptr)
{
    if (pos >= buf.size()) return false;
    const uchar first = static_cast<uchar>(buf.at(pos));
    if (first == 0) return false;
    int len = 1;
    uchar mask = 0x80;
    while (len <= 8 && (first & mask) == 0) {
        mask >>= 1;
        ++len;
    }
    if (len > 8 || pos + len > buf.size()) return false;
    quint64 val = static_cast<quint64>(first & (mask - 1));
    const quint64 allOnes = (1ull << (7 * len)) - 1ull;
    for (int i = 1; i < len; ++i) {
        val = (val << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    if (unknownOut) *unknownOut = (val == allOnes);
    *sizeOut = val;
    *lenOut = len;
    return true;
}

quint64 readEbmlUint(const QByteArray& buf, int pos, int len)
{
    quint64 v = 0;
    const int n = qMin(len, 8);
    for (int i = 0; i < n && pos + i < buf.size(); ++i) {
        v = (v << 8) | static_cast<uchar>(buf.at(pos + i));
    }
    return v;
}

double readEbmlFloat(const QByteArray& buf, int pos, int len)
{
    if (len == 4 && pos + 4 <= buf.size()) {
        const quint32 u = readBigEndian32(buf.constData() + pos);
        float f = 0.0f;
        std::memcpy(&f, &u, sizeof(float));
        return static_cast<double>(f);
    }
    if (len == 8 && pos + 8 <= buf.size()) {
        const quint64 u = readBigEndian64(buf.constData() + pos);
        double d = 0.0;
        std::memcpy(&d, &u, sizeof(double));
        return d;
    }
    return 0.0;
}

QString readEbmlUtf8(const QByteArray& buf, int pos, int len)
{
    const int safeLen = qMin(len, buf.size() - pos);
    QByteArray raw = buf.mid(pos, safeLen);
    while (!raw.isEmpty() && raw.endsWith('\0')) raw.chop(1);
    return QString::fromUtf8(raw).trimmed();
}

QString translateMkvCodec(const QString& codecId)
{
    if (codecId == QLatin1String("V_MPEG4/ISO/AVC")) return i18n::tr("H.264 / AVC (V_MPEG4/ISO/AVC)");
    if (codecId == QLatin1String("V_MPEGH/ISO/HEVC")) return i18n::tr("H.265 / HEVC (V_MPEGH/ISO/HEVC)");
    if (codecId == QLatin1String("V_VP9")) return i18n::tr("VP9 (V_VP9)");
    if (codecId == QLatin1String("V_VP8")) return i18n::tr("VP8 (V_VP8)");
    if (codecId == QLatin1String("V_AV1")) return i18n::tr("AV1 (V_AV1)");
    if (codecId.startsWith(QLatin1String("A_AAC"))) return i18n::tr("AAC (%1)").arg(codecId);
    if (codecId == QLatin1String("A_OPUS")) return i18n::tr("Opus (A_OPUS)");
    if (codecId == QLatin1String("A_VORBIS")) return i18n::tr("Vorbis (A_VORBIS)");
    if (codecId == QLatin1String("A_FLAC")) return i18n::tr("FLAC 无损 (A_FLAC)");
    if (codecId == QLatin1String("A_AC3")) return i18n::tr("Dolby AC-3 (A_AC3)");
    if (codecId == QLatin1String("A_EAC3")) return i18n::tr("Dolby E-AC-3 (A_EAC3)");
    if (codecId == QLatin1String("A_MPEG/L3")) return i18n::tr("MP3 (A_MPEG/L3)");
    if (codecId == QLatin1String("A_PCM/INT/LIT")) return i18n::tr("PCM 音频 (A_PCM/INT/LIT)");
    return codecId;
}

void parseMkvInfo(const QByteArray& buf, int start, int end, MediaMetadata* metadata)
{
    quint64 timecodeScale = 1000000ull;
    double durationRaw = 0.0;
    int pos = start;
    while (pos < end) {
        quint32 id = 0;
        quint64 sz = 0;
        int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen)) break;
        if (!readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataLen = static_cast<int>(sz);
        if (id == 0x2AD7B1u) timecodeScale = readEbmlUint(buf, dataPos, dataLen);
        else if (id == 0x4489u) durationRaw = readEbmlFloat(buf, dataPos, dataLen);
        else if (id == 0x7BA9u) metadata->fields.insert(i18n::tr("MKV/标题"), readEbmlUtf8(buf, dataPos, dataLen));
        else if (id == 0x4D80u) metadata->fields.insert(i18n::tr("MKV/封装工具"), readEbmlUtf8(buf, dataPos, dataLen));
        else if (id == 0x5741u) metadata->fields.insert(i18n::tr("MKV/写入程序"), readEbmlUtf8(buf, dataPos, dataLen));
        pos = dataPos + dataLen;
    }
    if (durationRaw > 0.0 && timecodeScale > 0) {
        const quint64 ms = static_cast<quint64>((durationRaw * static_cast<double>(timecodeScale)) / 1000000.0);
        if (ms > 0) metadata->fields.insert(i18n::tr("MKV/总时长"), formatDurationMs(ms));
    }
}

void parseMkvTracks(const QByteArray& buf, int start, int end, MediaMetadata* metadata)
{
    int pos = start;
    int videoIdx = 0;
    int audioIdx = 0;
    int subIdx = 0;
    while (pos < end) {
        quint32 id = 0;
        quint64 sz = 0;
        int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen)) break;
        if (!readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataEnd = dataPos + static_cast<int>(sz);
        if (id == 0xAEu) {
            quint64 trackType = 0;
            QString codecId;
            quint64 defaultDurationNs = 0;
            int pixW = 0, pixH = 0;
            double sampleFreq = 0.0;
            int channels = 0, bitDepth = 0;
            int tp = dataPos;
            while (tp < dataEnd) {
                quint32 tid = 0;
                quint64 tsz = 0;
                int tidLen = 0, tszLen = 0;
                if (!readEbmlId(buf, tp, &tid, &tidLen)) break;
                if (!readEbmlSize(buf, tp + tidLen, &tsz, &tszLen)) break;
                const int td = tp + tidLen + tszLen;
                if (tsz > static_cast<quint64>(dataEnd - td)) break;
                const int tdLen = static_cast<int>(tsz);
                if (tid == 0x83u) trackType = readEbmlUint(buf, td, tdLen);
                else if (tid == 0x86u) codecId = readEbmlUtf8(buf, td, tdLen);
                else if (tid == 0x23E383u) defaultDurationNs = readEbmlUint(buf, td, tdLen);
                else if (tid == 0xE0u) {
                    int vp = td;
                    while (vp < td + tdLen) {
                        quint32 vid = 0; quint64 vsz = 0; int vl = 0, vsl = 0;
                        if (!readEbmlId(buf, vp, &vid, &vl) || !readEbmlSize(buf, vp + vl, &vsz, &vsl)) break;
                        const int vd = vp + vl + vsl;
                        if (vsz > static_cast<quint64>(td + tdLen - vd)) break;
                        if (vid == 0xB0u) pixW = static_cast<int>(readEbmlUint(buf, vd, static_cast<int>(vsz)));
                        else if (vid == 0xBAu) pixH = static_cast<int>(readEbmlUint(buf, vd, static_cast<int>(vsz)));
                        vp = vd + static_cast<int>(vsz);
                    }
                } else if (tid == 0xE1u) {
                    int ap = td;
                    while (ap < td + tdLen) {
                        quint32 aid = 0; quint64 asz = 0; int al = 0, asl = 0;
                        if (!readEbmlId(buf, ap, &aid, &al) || !readEbmlSize(buf, ap + al, &asz, &asl)) break;
                        const int ad = ap + al + asl;
                        if (asz > static_cast<quint64>(td + tdLen - ad)) break;
                        if (aid == 0xB5u) sampleFreq = readEbmlFloat(buf, ad, static_cast<int>(asz));
                        else if (aid == 0x9Fu) channels = static_cast<int>(readEbmlUint(buf, ad, static_cast<int>(asz)));
                        else if (aid == 0x6264u) bitDepth = static_cast<int>(readEbmlUint(buf, ad, static_cast<int>(asz)));
                        ap = ad + static_cast<int>(asz);
                    }
                }
                tp = td + tdLen;
            }
            if (trackType == 1) {
                ++videoIdx;
                const QString pfx = videoIdx == 1 ? i18n::tr("MKV/视频/") : i18n::tr("MKV/视频#%1/").arg(videoIdx);
                if (!codecId.isEmpty()) metadata->fields.insert(pfx + i18n::tr("编码"), translateMkvCodec(codecId));
                if (pixW > 0 && pixH > 0) metadata->fields.insert(pfx + i18n::tr("分辨率"), QStringLiteral("%1×%2").arg(pixW).arg(pixH));
                if (defaultDurationNs > 0) {
                    const double fps = 1000000000.0 / static_cast<double>(defaultDurationNs);
                    metadata->fields.insert(pfx + i18n::tr("帧率"), QStringLiteral("%1 fps").arg(fps, 0, 'f', 2));
                }
            } else if (trackType == 2) {
                ++audioIdx;
                const QString pfx = audioIdx == 1 ? i18n::tr("MKV/音频/") : i18n::tr("MKV/音频#%1/").arg(audioIdx);
                if (!codecId.isEmpty()) metadata->fields.insert(pfx + i18n::tr("编码"), translateMkvCodec(codecId));
                if (sampleFreq > 0.0) metadata->fields.insert(pfx + i18n::tr("采样率"), QStringLiteral("%1 Hz").arg(qRound(sampleFreq)));
                if (channels > 0) metadata->fields.insert(pfx + i18n::tr("声道"), QString::number(channels));
                if (bitDepth > 0) metadata->fields.insert(pfx + i18n::tr("位深"), QStringLiteral("%1 bit").arg(bitDepth));
            } else if (trackType == 17) {
                ++subIdx;
            }
        }
        pos = dataEnd;
    }
    if (subIdx > 0) {
        metadata->fields.insert(i18n::tr("MKV/字幕轨数"), QString::number(subIdx));
    }
}

void parseMkvTags(const QByteArray& buf, int start, int end, QMap<QString, QStringList>* values, int depth = 0)
{
    if (depth > 8) return;
    int pos = start;
    while (pos < end) {
        quint32 id = 0; quint64 sz = 0; int idLen = 0, szLen = 0;
        if (!readEbmlId(buf, pos, &id, &idLen) || !readEbmlSize(buf, pos + idLen, &sz, &szLen)) break;
        const int dataPos = pos + idLen + szLen;
        if (sz > static_cast<quint64>(end - dataPos)) break;
        const int dataEnd = dataPos + static_cast<int>(sz);
        if (id == 0x7373u) {
            parseMkvTags(buf, dataPos, dataEnd, values, depth + 1);
        } else if (id == 0x67C8u) {
            QString tagName;
            QString tagVal;
            int sp = dataPos;
            while (sp < dataEnd) {
                quint32 sid = 0; quint64 ssz = 0; int sl = 0, ssl = 0;
                if (!readEbmlId(buf, sp, &sid, &sl) || !readEbmlSize(buf, sp + sl, &ssz, &ssl)) break;
                const int sd = sp + sl + ssl;
                if (ssz > static_cast<quint64>(dataEnd - sd)) break;
                if (sid == 0x45A3u) tagName = readEbmlUtf8(buf, sd, static_cast<int>(ssz));
                else if (sid == 0x4487u) tagVal = readEbmlUtf8(buf, sd, static_cast<int>(ssz));
                sp = sd + static_cast<int>(ssz);
            }
            if (!tagName.isEmpty() && !tagVal.isEmpty()) {
                appendValue(values, QStringLiteral("MKV/Tag/") + tagName, tagVal);
            }
        }
        pos = dataEnd;
    }
}

bool readElementHeaderAt(QFile* file, qint64 offset, qint64 limit,
                         quint32* idOut, qint64* payloadPosOut, qint64* endPosOut)
{
    if (offset < 0 || offset >= limit || !file->seek(offset)) return false;
    const QByteArray hdr = file->read(static_cast<qint64>(qMin<qint64>(12, limit - offset)));
    if (hdr.size() < 2) return false;
    quint32 id = 0; quint64 sz = 0; int idLen = 0, szLen = 0; bool unknown = false;
    if (!readEbmlId(hdr, 0, &id, &idLen) || !readEbmlSize(hdr, idLen, &sz, &szLen, &unknown)) {
        return false;
    }
    const qint64 payloadPos = offset + idLen + szLen;
    if (payloadPos > limit) return false;
    const qint64 endPos = unknown
        ? limit
        : ((sz > static_cast<quint64>(limit - payloadPos)) ? limit : (payloadPos + static_cast<qint64>(sz)));
    *idOut = id;
    *payloadPosOut = payloadPos;
    *endPosOut = endPos;
    return true;
}

} // namespace

bool parseMkv(QFile* file,
              MediaMetadata* metadata,
              CancelCallback shouldCancel,
              QString* error)
{
    metadata->format = QStringLiteral("MKV");
    metadata->fields.insert(QStringLiteral("Format"), metadata->format);
    metadata->metadataBytesRead = 0;
    if (metadata->fileSize < 12) {
        *error = i18n::tr("MKV/Matroska 文件被截断。");
        return false;
    }

    quint32 ebmlId = 0;
    qint64 ebmlPayload = 0, ebmlEnd = 0;
    if (!readElementHeaderAt(file, 0, metadata->fileSize, &ebmlId, &ebmlPayload, &ebmlEnd)
        || ebmlId != 0x1A45DFA3u) {
        *error = i18n::tr("无效的 MKV/EBML 文件头。");
        return false;
    }
    if (!addMetadataBytes(ebmlEnd, metadata, error)) return false;

    quint32 segId = 0;
    qint64 segPayload = 0, segEnd = 0;
    if (!readElementHeaderAt(file, ebmlEnd, metadata->fileSize, &segId, &segPayload, &segEnd)
        || segId != 0x18538067u) {
        *error = i18n::tr("MKV 文件缺少 Segment 容器。");
        return false;
    }

    QMap<QString, QStringList> values;
    bool foundInfo = false;
    bool foundTracks = false;
    qint64 firstClusterStart = -1;
    qint64 clusterBytesTotal = 0;
    int topLevelScanned = 0;
    qint64 pos = segPayload;
    while (pos < segEnd && topLevelScanned < 4096) {
        if (shouldCancel && shouldCancel()) return false;
        quint32 id = 0;
        qint64 payloadPos = 0, endPos = 0;
        if (!readElementHeaderAt(file, pos, segEnd, &id, &payloadPos, &endPos)) break;
        ++topLevelScanned;
        const qint64 len = endPos - payloadPos;
        if (id == 0x1549A966u || id == 0x1654AE6Bu || id == 0x1254C367u) {
            if (len > 0 && len <= 4ll * 1024ll * 1024ll) {
                if (!addMetadataBytes(len, metadata, error) || !file->seek(payloadPos)) return false;
                const QByteArray buf = file->read(len);
                if (id == 0x1549A966u) { parseMkvInfo(buf, 0, buf.size(), metadata); foundInfo = true; }
                else if (id == 0x1654AE6Bu) { parseMkvTracks(buf, 0, buf.size(), metadata); foundTracks = true; }
                else if (id == 0x1254C367u) { parseMkvTags(buf, 0, buf.size(), &values); }
            }
        } else if (id == 0x1F43B675u) {
            if (firstClusterStart < 0) firstClusterStart = payloadPos;
            clusterBytesTotal += qMax<qint64>(0, len);
        }
        if (endPos <= pos) break;
        pos = endPos;
    }
    if (!foundInfo && !foundTracks && firstClusterStart < 0) {
        *error = i18n::tr("MKV 文件缺少有效的 Info/Tracks 轨道信息。");
        return false;
    }
    const qint64 streamStart = firstClusterStart >= 0 ? firstClusterStart : segPayload;
    const qint64 streamSpan = qMax<qint64>(0, segEnd - streamStart);
    if (clusterBytesTotal > 0 || streamSpan > 0) {
        metadata->fields.insert(i18n::tr("MKV/媒体流大小"),
                                QString::number(clusterBytesTotal > 0 ? clusterBytesTotal : streamSpan));
        const QString sum = computeSampledStreamChecksum(file, streamStart, streamSpan, metadata);
        if (!sum.isEmpty()) {
            metadata->fields.insert(i18n::tr("MKV/媒体流校验"), sum);
        }
    }
    finalizeValues(values, &metadata->fields);
    return true;
}

} // namespace detail
} // namespace mediacompare
