#include "mediacover.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QImageReader>
#include <QVector>

namespace {

quint32 be32(const QByteArray& d, int off)
{
    return (static_cast<quint32>(static_cast<unsigned char>(d.at(off))) << 24)
        | (static_cast<quint32>(static_cast<unsigned char>(d.at(off + 1))) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(d.at(off + 2))) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(d.at(off + 3)));
}

quint32 be24(const QByteArray& d, int off)
{
    return (static_cast<quint32>(static_cast<unsigned char>(d.at(off))) << 16)
        | (static_cast<quint32>(static_cast<unsigned char>(d.at(off + 1))) << 8)
        | static_cast<quint32>(static_cast<unsigned char>(d.at(off + 2)));
}

quint64 be64(const QByteArray& d, int off)
{
    return (static_cast<quint64>(be32(d, off)) << 32) | static_cast<quint64>(be32(d, off + 4));
}

quint32 synchsafe32(const QByteArray& d, int off)
{
    return ((static_cast<quint32>(static_cast<unsigned char>(d.at(off))) & 0x7fu) << 21)
        | ((static_cast<quint32>(static_cast<unsigned char>(d.at(off + 1))) & 0x7fu) << 14)
        | ((static_cast<quint32>(static_cast<unsigned char>(d.at(off + 2))) & 0x7fu) << 7)
        | (static_cast<quint32>(static_cast<unsigned char>(d.at(off + 3))) & 0x7fu);
}

int findEncodedTerminator(const QByteArray& data, int start, int encoding)
{
    if (encoding == 1 || encoding == 2) {
        for (int i = start; i + 1 < data.size(); i += 2) {
            if (data.at(i) == '\0' && data.at(i + 1) == '\0') {
                return i;
            }
        }
        return -1;
    }
    return data.indexOf('\0', start);
}

void finalizeCover(mediacompare::CoverArtInfo* info)
{
    if (!info || info->imageBytes.isEmpty()) return;
    info->present = true;
    info->sha256Hex = QString::fromLatin1(
        QCryptographicHash::hash(info->imageBytes, QCryptographicHash::Sha256).toHex().toUpper());
    QBuffer buf(&info->imageBytes);
    if (buf.open(QIODevice::ReadOnly)) {
        QImageReader reader(&buf);
        const QByteArray fmt = reader.format();
        if (!fmt.isEmpty()) {
            info->imageFormat = QString::fromLatin1(fmt).toUpper();
        }
        const QSize sz = reader.size();
        if (sz.isValid() && sz.width() > 0 && sz.height() > 0
            && sz.width() <= 16384 && sz.height() <= 16384) {
            info->width = sz.width();
            info->height = sz.height();
        }
    }
    if (info->imageFormat.isEmpty()) {
        if (info->imageBytes.startsWith("\x89PNG\r\n\x1a\n")) info->imageFormat = QStringLiteral("PNG");
        else if (info->imageBytes.size() >= 3 && static_cast<unsigned char>(info->imageBytes[0]) == 0xFF
                 && static_cast<unsigned char>(info->imageBytes[1]) == 0xD8) {
            info->imageFormat = QStringLiteral("JPEG");
        } else if (info->imageBytes.startsWith("GIF8")) info->imageFormat = QStringLiteral("GIF");
        else if (info->imageBytes.startsWith("BM")) info->imageFormat = QStringLiteral("BMP");
    }
    if (info->mimeType.isEmpty() && !info->imageFormat.isEmpty()) {
        info->mimeType = QStringLiteral("image/") + info->imageFormat.toLower();
    }
}

bool parseId3v2Cover(QFile& file, quint64 maxBytes, mediacompare::CoverArtInfo* out)
{
    if (!file.seek(0)) return false;
    const QByteArray hdr = file.read(10);
    if (hdr.size() != 10 || hdr.left(3) != "ID3") return false;
    const int major = static_cast<unsigned char>(hdr.at(3));
    if (major < 2 || major > 4) return false;
    const unsigned char flags = static_cast<unsigned char>(hdr.at(5));
    const quint64 tagSize = synchsafe32(hdr, 6);
    const quint64 readCap = qMin<quint64>(tagSize, maxBytes + 256ull * 1024ull);
    const QByteArray body = file.read(static_cast<qint64>(readCap));
    int pos = 0;

    if ((flags & 0x40u) != 0 && major >= 3 && pos + 4 <= body.size()) {
        const quint32 extSize = (major == 4) ? synchsafe32(body, pos) : (be32(body, pos) + 4u);
        if (extSize > static_cast<quint32>(body.size() - pos)) return false;
        pos += static_cast<int>(extSize);
    }

    int framesWalked = 0;
    while (pos < body.size() && framesWalked < 4096) {
        ++framesWalked;
        if (body.at(pos) == '\0') break;
        if (major == 2) {
            if (pos + 6 > body.size()) break;
            const QByteArray id = body.mid(pos, 3);
            const quint32 fsize = be24(body, pos + 3);
            pos += 6;
            if (fsize == 0 || fsize > static_cast<quint32>(body.size() - pos)) break;
            if (id == "PIC" && fsize >= 6) {
                const QByteArray frame = body.mid(pos, static_cast<int>(fsize));
                const int enc = static_cast<unsigned char>(frame.at(0));
                const QString fmt3 = QString::fromLatin1(frame.mid(1, 3)).trimmed().toUpper();
                const int descEnd = findEncodedTerminator(frame, 5, enc);
                if (descEnd >= 5) {
                    const int imgOff = descEnd + ((enc == 1 || enc == 2) ? 2 : 1);
                    if (imgOff < frame.size()) {
                        out->containerFormat = QStringLiteral("ID3v2 PIC");
                        out->mimeType = fmt3 == QLatin1String("PNG")
                            ? QStringLiteral("image/png")
                            : (fmt3 == QLatin1String("JPG") ? QStringLiteral("image/jpeg") : fmt3);
                        QByteArray img = frame.mid(imgOff);
                        if (static_cast<quint64>(img.size()) > maxBytes) {
                            out->truncated = true;
                            img.truncate(static_cast<int>(maxBytes));
                        }
                        out->imageBytes = img;
                        finalizeCover(out);
                        return out->present;
                    }
                }
            }
            pos += static_cast<int>(fsize);
        } else {
            if (pos + 10 > body.size()) break;
            const QByteArray id = body.mid(pos, 4);
            const quint32 fsize = (major == 4) ? synchsafe32(body, pos + 4) : be32(body, pos + 4);
            pos += 10;
            if (fsize == 0 || fsize > static_cast<quint32>(body.size() - pos)) break;
            if (id == "APIC" && fsize >= 5) {
                const QByteArray frame = body.mid(pos, static_cast<int>(fsize));
                const int enc = static_cast<unsigned char>(frame.at(0));
                const int mimeEnd = frame.indexOf('\0', 1);
                if (mimeEnd >= 1 && mimeEnd + 2 < frame.size()) {
                    const QString mime = QString::fromLatin1(frame.mid(1, mimeEnd - 1)).trimmed();
                    const int descStart = mimeEnd + 2;
                    const int descEnd = findEncodedTerminator(frame, descStart, enc);
                    if (descEnd >= descStart) {
                        const int imgOff = descEnd + ((enc == 1 || enc == 2) ? 2 : 1);
                        if (imgOff < frame.size()) {
                            out->containerFormat = QStringLiteral("ID3v2 APIC");
                            out->mimeType = mime;
                            if (enc == 0 || enc == 3) {
                                out->description = QString::fromUtf8(frame.mid(descStart, descEnd - descStart));
                            }
                            QByteArray img = frame.mid(imgOff);
                            if (static_cast<quint64>(img.size()) > maxBytes) {
                                out->truncated = true;
                                img.truncate(static_cast<int>(maxBytes));
                            }
                            out->imageBytes = img;
                            finalizeCover(out);
                            return out->present;
                        }
                    }
                }
            }
            pos += static_cast<int>(fsize);
        }
    }
    return false;
}

bool parseFlacCover(QFile& file, quint64 maxBytes, mediacompare::CoverArtInfo* out)
{
    if (!file.seek(0)) return false;
    if (file.read(4) != "fLaC") return false;
    int blocks = 0;
    while (!file.atEnd() && blocks < 1024) {
        ++blocks;
        const QByteArray hdr = file.read(4);
        if (hdr.size() != 4) break;
        const unsigned char b0 = static_cast<unsigned char>(hdr.at(0));
        const bool isLast = (b0 & 0x80u) != 0;
        const int blockType = b0 & 0x7fu;
        const quint32 blockLen = be24(hdr, 1);
        if (blockType == 6 && blockLen >= 32) {
            const quint64 readLen = qMin<quint64>(blockLen, maxBytes + 64ull * 1024ull);
            const QByteArray blk = file.read(static_cast<qint64>(readLen));
            int p = 4; // skip picture type
            if (p + 4 > blk.size()) return false;
            const quint32 mimeLen = be32(blk, p); p += 4;
            if (mimeLen > static_cast<quint32>(blk.size() - p)) return false;
            const QString mime = QString::fromLatin1(blk.mid(p, static_cast<int>(mimeLen)));
            p += static_cast<int>(mimeLen);
            if (p + 4 > blk.size()) return false;
            const quint32 descLen = be32(blk, p); p += 4;
            if (descLen > static_cast<quint32>(blk.size() - p)) return false;
            const QString desc = QString::fromUtf8(blk.mid(p, static_cast<int>(descLen)));
            p += static_cast<int>(descLen);
            if (p + 20 > blk.size()) return false;
            const quint32 w = be32(blk, p);
            const quint32 h = be32(blk, p + 4);
            const quint32 dataLen = be32(blk, p + 16);
            p += 20;
            if (dataLen > 0 && p < blk.size()) {
                const quint64 avail = static_cast<quint64>(blk.size() - p);
                const quint64 take = qMin<quint64>(qMin<quint64>(dataLen, avail), maxBytes);
                out->containerFormat = QStringLiteral("FLAC PICTURE");
                out->mimeType = mime;
                out->description = desc;
                out->truncated = (dataLen > take);
                out->imageBytes = blk.mid(p, static_cast<int>(take));
                if (w > 0 && h > 0 && w <= 16384 && h <= 16384) {
                    out->width = static_cast<int>(w);
                    out->height = static_cast<int>(h);
                }
                finalizeCover(out);
                return out->present;
            }
            return false;
        }
        if (!file.seek(file.pos() + blockLen)) break;
        if (isLast) break;
    }
    return false;
}

bool parseMp4Cover(QFile& file, quint64 maxBytes, mediacompare::CoverArtInfo* out)
{
    if (!file.seek(0)) return false;
    const QByteArray probe = file.read(12);
    if (probe.size() < 12 || probe.mid(4, 4) != "ftyp") return false;
    const quint64 fileSize = static_cast<quint64>(file.size());

    struct BoxRange { quint64 start; quint64 end; int depth; bool inCovr; };
    QVector<BoxRange> stack;
    stack.append({0, fileSize, 0, false});
    int boxesVisited = 0;

    while (!stack.isEmpty() && boxesVisited < 4096) {
        const BoxRange range = stack.takeLast();
        quint64 cursor = range.start;
        while (cursor + 8 <= range.end && boxesVisited < 4096) {
            ++boxesVisited;
            if (!file.seek(static_cast<qint64>(cursor))) break;
            const QByteArray hdr = file.read(8);
            if (hdr.size() != 8) break;
            quint64 sz = be32(hdr, 0);
            const QByteArray type = hdr.mid(4, 4);
            quint64 hdrBytes = 8;
            if (sz == 1) {
                const QByteArray ext = file.read(8);
                if (ext.size() != 8) break;
                sz = be64(ext, 0);
                hdrBytes = 16;
            } else if (sz == 0) {
                sz = range.end - cursor;
            }
            if (sz < hdrBytes || sz > range.end - cursor) break;
            const quint64 payloadStart = cursor + hdrBytes;
            const quint64 boxEnd = cursor + sz;

            if (range.inCovr && type == "data" && boxEnd - payloadStart > 8) {
                if (!file.seek(static_cast<qint64>(payloadStart))) return false;
                const QByteArray dhdr = file.read(8);
                if (dhdr.size() == 8) {
                    const quint32 dataType = be32(dhdr, 0);
                    const quint64 imgLen = boxEnd - payloadStart - 8;
                    const quint64 take = qMin(imgLen, maxBytes);
                    out->containerFormat = QStringLiteral("MP4 covr");
                    if (dataType == 13) out->mimeType = QStringLiteral("image/jpeg");
                    else if (dataType == 14) out->mimeType = QStringLiteral("image/png");
                    else if (dataType == 27) out->mimeType = QStringLiteral("image/bmp");
                    out->truncated = (imgLen > take);
                    out->imageBytes = file.read(static_cast<qint64>(take));
                    finalizeCover(out);
                    return out->present;
                }
                return false;
            }

            if (range.depth < 16) {
                if (type == "moov" || type == "udta" || type == "ilst") {
                    stack.append({payloadStart, boxEnd, range.depth + 1, false});
                } else if (type == "meta" && payloadStart + 4 <= boxEnd) {
                    stack.append({payloadStart + 4, boxEnd, range.depth + 1, false});
                } else if (type == "covr") {
                    stack.append({payloadStart, boxEnd, range.depth + 1, true});
                }
            }
            cursor = boxEnd;
        }
    }
    return false;
}

} // namespace

namespace mediacompare {

CoverArtInfo extractCoverArt(const QString& path, quint64 maxBytes)
{
    CoverArtInfo info;
    if (path.trimmed().isEmpty() || maxBytes == 0) return info;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return info;
    if (parseId3v2Cover(file, maxBytes, &info)) return info;
    if (parseFlacCover(file, maxBytes, &info)) return info;
    if (parseMp4Cover(file, maxBytes, &info)) return info;
    return info;
}

} // namespace mediacompare
