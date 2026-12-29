#include "imagemetadata.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QtMath>

#include <cstring>

namespace {


quint16 readU16(const uchar* p, bool bigEndian)
{
    return bigEndian
        ? static_cast<quint16>((quint16(p[0]) << 8) | p[1])
        : static_cast<quint16>((quint16(p[1]) << 8) | p[0]);
}

quint32 readU32(const uchar* p, bool bigEndian)
{
    return bigEndian
        ? ((quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3])
        : ((quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0]);
}

QString orientationLabel(quint16 v)
{
    switch (v) {
    case 1: return i18n::tr("正常 (1)");
    case 2: return i18n::tr("水平翻转 (2)");
    case 3: return i18n::tr("旋转 180° (3)");
    case 4: return i18n::tr("垂直翻转 (4)");
    case 5: return i18n::tr("转置 (5)");
    case 6: return i18n::tr("顺时针 90° (6)");
    case 7: return i18n::tr("横向转置 (7)");
    case 8: return i18n::tr("逆时针 90° (8)");
    default: return QString();
    }
}

QString formatName(QImage::Format fmt)
{
    switch (fmt) {
    case QImage::Format_ARGB32: return QStringLiteral("ARGB32");
    case QImage::Format_ARGB32_Premultiplied: return QStringLiteral("ARGB32_Premultiplied");
    case QImage::Format_RGB32: return QStringLiteral("RGB32");
    case QImage::Format_RGB888: return QStringLiteral("RGB888");
    case QImage::Format_RGBA8888: return QStringLiteral("RGBA8888");
    case QImage::Format_Grayscale8: return QStringLiteral("Grayscale8");
    case QImage::Format_Grayscale16: return QStringLiteral("Grayscale16");
    case QImage::Format_Indexed8: return QStringLiteral("Indexed8");
    case QImage::Format_Mono: return QStringLiteral("Mono");
    case QImage::Format_RGBX64: return QStringLiteral("RGBX64");
    case QImage::Format_RGBA64: return QStringLiteral("RGBA64");
    default: return fmt == QImage::Format_Invalid ? QString() : i18n::tr("格式 #%1").arg(int(fmt));
    }
}

QString cleanAscii(const QByteArray& raw)
{
    int len = raw.indexOf('\0');
    const QByteArray trimmed = (len >= 0 ? raw.left(len) : raw).trimmed();
    QString out;
    out.reserve(trimmed.size());
    for (char ch : trimmed) {
        const uchar u = static_cast<uchar>(ch);
        if (u >= 0x20 && u < 0x7F) {
            out.append(QLatin1Char(ch));
        }
    }
    return out.trimmed();
}

QString readTiffAscii(const uchar* tiff, int tiffLen, quint32 count, quint32 valueOff,
                      const uchar* entryValuePtr, bool /*bigEndian*/)
{
    if (count == 0 || count > 256) return QString();
    if (count <= 4) {
        return cleanAscii(QByteArray(reinterpret_cast<const char*>(entryValuePtr), int(count)));
    }
    if (valueOff > static_cast<quint32>(tiffLen) || count > static_cast<quint32>(tiffLen) - valueOff) {
        return QString();
    }
    return cleanAscii(QByteArray(reinterpret_cast<const char*>(tiff + valueOff), int(count)));
}

int readTiffRationalRounded(const uchar* tiff, int tiffLen, quint32 offset, bool bigEndian)
{
    if (offset > static_cast<quint32>(tiffLen) || 8u > static_cast<quint32>(tiffLen) - offset) {
        return 0;
    }
    const quint32 num = readU32(tiff + offset, bigEndian);
    const quint32 den = readU32(tiff + offset + 4, bigEndian);
    if (den == 0) return 0;
    const double val = static_cast<double>(num) / static_cast<double>(den);
    return (val > 0.5 && val < 100000.0) ? qRound(val) : 0;
}

void parseIfd(const uchar* tiff, int tiffLen, quint32 ifdOffset, bool bigEndian,
              int depth, imagecompare::ImageMetadata* out,
              QString* makeOut, QString* modelOut)
{
    if (depth > 2 || !out || ifdOffset > static_cast<quint32>(tiffLen)
        || 2u > static_cast<quint32>(tiffLen) - ifdOffset) {
        return;
    }
    const quint16 entryCount = readU16(tiff + ifdOffset, bigEndian);
    const int capped = qMin<int>(entryCount, 128);
    const quint32 base = ifdOffset + 2u;
    for (int i = 0; i < capped; ++i) {
        const quint32 pos = base + static_cast<quint32>(i) * 12u;
        if (pos > static_cast<quint32>(tiffLen) || 12u > static_cast<quint32>(tiffLen) - pos) {
            break;
        }
        const uchar* e = tiff + pos;
        const quint16 tag = readU16(e, bigEndian);
        const quint16 type = readU16(e + 2, bigEndian);
        const quint32 count = readU32(e + 4, bigEndian);
        const quint32 valOff = readU32(e + 8, bigEndian);

        if (tag == 0x0112 && type == 3 && count >= 1) {
            const quint16 orient = readU16(e + 8, bigEndian);
            const QString lbl = orientationLabel(orient);
            if (!lbl.isEmpty() && out->exifOrientation.isEmpty()) out->exifOrientation = lbl;
        } else if (tag == 0x010F && type == 2 && makeOut) {
            const QString s = readTiffAscii(tiff, tiffLen, count, valOff, e + 8, bigEndian);
            if (!s.isEmpty()) *makeOut = s;
        } else if (tag == 0x0110 && type == 2 && modelOut) {
            const QString s = readTiffAscii(tiff, tiffLen, count, valOff, e + 8, bigEndian);
            if (!s.isEmpty()) *modelOut = s;
        } else if (tag == 0x0131 && type == 2 && out->exifSoftware.isEmpty()) {
            out->exifSoftware = readTiffAscii(tiff, tiffLen, count, valOff, e + 8, bigEndian);
        } else if ((tag == 0x9003 || tag == 0x0132) && type == 2) {
            const QString dt = readTiffAscii(tiff, tiffLen, count, valOff, e + 8, bigEndian);
            if (!dt.isEmpty() && (tag == 0x9003 || out->exifDateTime.isEmpty())) {
                out->exifDateTime = dt;
            }
        } else if (tag == 0x011A && type == 5 && count >= 1 && out->dpiX <= 0) {
            out->dpiX = readTiffRationalRounded(tiff, tiffLen, valOff, bigEndian);
        } else if (tag == 0x011B && type == 5 && count >= 1 && out->dpiY <= 0) {
            out->dpiY = readTiffRationalRounded(tiff, tiffLen, valOff, bigEndian);
        } else if (tag == 0x8769 && (type == 4 || type == 13) && count == 1 && depth == 0) {
            parseIfd(tiff, tiffLen, valOff, bigEndian, depth + 1, out, nullptr, nullptr);
        }
    }
}

void parseTiffBlock(const uchar* tiff, int tiffLen, imagecompare::ImageMetadata* out)
{
    if (!tiff || tiffLen < 8 || !out) return;
    bool bigEndian = false;
    if (tiff[0] == 'I' && tiff[1] == 'I') bigEndian = false;
    else if (tiff[0] == 'M' && tiff[1] == 'M') bigEndian = true;
    else return;
    if (readU16(tiff + 2, bigEndian) != 42) return;
    const quint32 ifd0 = readU32(tiff + 4, bigEndian);
    QString make;
    QString model;
    parseIfd(tiff, tiffLen, ifd0, bigEndian, 0, out, &make, &model);
    if (!model.isEmpty()) {
        out->cameraModel = (!make.isEmpty() && !model.startsWith(make, Qt::CaseInsensitive))
            ? (make + QLatin1Char(' ') + model)
            : model;
    } else if (!make.isEmpty()) {
        out->cameraModel = make;
    }
}

QString parseIccDescription(const uchar* icc, int iccLen)
{
    if (!icc || iccLen < 132) return QString();
    const quint32 tagCount = readU32(icc + 128, true);
    const int capped = qMin<int>(static_cast<int>(tagCount), 64);
    for (int i = 0; i < capped; ++i) {
        const int entryOff = 132 + i * 12;
        if (entryOff + 12 > iccLen) break;
        if (std::memcmp(icc + entryOff, "desc", 4) != 0) continue;
        const quint32 dataOff = readU32(icc + entryOff + 4, true);
        const quint32 dataSize = readU32(icc + entryOff + 8, true);
        if (dataOff > static_cast<quint32>(iccLen) || dataSize < 12
            || dataSize > static_cast<quint32>(iccLen) - dataOff) {
            return QString();
        }
        const uchar* td = icc + dataOff;
        if (std::memcmp(td, "desc", 4) == 0) {
            const quint32 strLen = qMin<quint32>(readU32(td + 8, true), qMin<quint32>(dataSize - 12, 128u));
            return cleanAscii(QByteArray(reinterpret_cast<const char*>(td + 12), int(strLen)));
        }
        if (std::memcmp(td, "mluc", 4) == 0 && dataSize >= 28) {
            const quint32 recCount = readU32(td + 8, true);
            if (recCount >= 1) {
                const quint32 strBytes = readU32(td + 20, true);
                const quint32 strOff = readU32(td + 24, true);
                if (strOff <= dataSize && strBytes <= dataSize - strOff && strBytes >= 2 && strBytes <= 256) {
                    QString utf16;
                    const int chars = static_cast<int>(strBytes / 2);
                    for (int k = 0; k < chars; ++k) {
                        const ushort ch = readU16(td + strOff + k * 2, true);
                        if (ch == 0) break;
                        utf16.append(QChar(ch));
                    }
                    return utf16.trimmed();
                }
            }
        }
    }
    return QString();
}

} // namespace

namespace imagecompare {

void parseExifFromBuffer(const QByteArray& data, ImageMetadata* out)
{
    if (!out || data.size() < 8) return;
    const uchar* raw = reinterpret_cast<const uchar*>(data.constData());
    const int len = data.size();

    // Direct TIFF / EXIF header
    if ((raw[0] == 'I' && raw[1] == 'I') || (raw[0] == 'M' && raw[1] == 'M')) {
        parseTiffBlock(raw, len, out);
        return;
    }

    // JPEG segments
    if (len >= 4 && raw[0] == 0xFF && raw[1] == 0xD8) {
        int pos = 2;
        int segments = 0;
        while (pos + 4 <= len && segments < 128) {
            ++segments;
            if (raw[pos] != 0xFF) break;
            while (pos < len && raw[pos] == 0xFF) ++pos;
            if (pos >= len) break;
            const uchar marker = raw[pos++];
            if (marker == 0xDA || marker == 0xD9) break; // SOS / EOI
            if (pos + 2 > len) break;
            const int segLen = readU16(raw + pos, true);
            if (segLen < 2 || pos + segLen > len) break;
            if (marker == 0xE1 && segLen > 8
                && std::memcmp(raw + pos + 2, "Exif\0\0", 6) == 0) {
                parseTiffBlock(raw + pos + 8, segLen - 8, out);
                return;
            }
            pos += segLen;
        }
        return;
    }

    // PNG eXIf chunk
    static const uchar kPngSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (len >= 16 && std::memcmp(raw, kPngSig, 8) == 0) {
        int pos = 8;
        int chunks = 0;
        while (pos + 12 <= len && chunks < 256) {
            ++chunks;
            const quint32 chunkLen = readU32(raw + pos, true);
            if (chunkLen > static_cast<quint32>(len - pos - 12)) break;
            if (std::memcmp(raw + pos + 4, "eXIf", 4) == 0 && chunkLen >= 8) {
                parseTiffBlock(raw + pos + 8, static_cast<int>(chunkLen), out);
                return;
            }
            if (std::memcmp(raw + pos + 4, "IDAT", 4) == 0
                || std::memcmp(raw + pos + 4, "IEND", 4) == 0) {
                break;
            }
            pos += 12 + static_cast<int>(chunkLen);
        }
    }
}

void parseColorSpaceFromBuffer(const QByteArray& data, ImageMetadata* out)
{
    if (!out || data.size() < 12) return;
    const uchar* raw = reinterpret_cast<const uchar*>(data.constData());
    const int len = data.size();

    // PNG iCCP / sRGB chunks
    static const uchar kPngSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (std::memcmp(raw, kPngSig, 8) == 0) {
        int pos = 8;
        int chunks = 0;
        while (pos + 12 <= len && chunks < 256) {
            ++chunks;
            const quint32 chunkLen = readU32(raw + pos, true);
            if (chunkLen > static_cast<quint32>(len - pos - 12)) break;
            if (std::memcmp(raw + pos + 4, "iCCP", 4) == 0 && chunkLen > 2) {
                const QString name = cleanAscii(
                    QByteArray(reinterpret_cast<const char*>(raw + pos + 8),
                               qMin<int>(int(chunkLen), 80)));
                if (!name.isEmpty()) {
                    out->colorSpace = name;
                    return;
                }
            } else if (std::memcmp(raw + pos + 4, "sRGB", 4) == 0) {
                out->colorSpace = QStringLiteral("sRGB");
                return;
            } else if (std::memcmp(raw + pos + 4, "IDAT", 4) == 0
                       || std::memcmp(raw + pos + 4, "IEND", 4) == 0) {
                break;
            }
            pos += 12 + static_cast<int>(chunkLen);
        }
        return;
    }

    // JPEG APP2 ICC_PROFILE
    if (raw[0] == 0xFF && raw[1] == 0xD8) {
        int pos = 2;
        int segments = 0;
        while (pos + 4 <= len && segments < 128) {
            ++segments;
            if (raw[pos] != 0xFF) break;
            while (pos < len && raw[pos] == 0xFF) ++pos;
            if (pos >= len) break;
            const uchar marker = raw[pos++];
            if (marker == 0xDA || marker == 0xD9) break;
            if (pos + 2 > len) break;
            const int segLen = readU16(raw + pos, true);
            if (segLen < 2 || pos + segLen > len) break;
            if (marker == 0xE2 && segLen > 16
                && std::memcmp(raw + pos + 2, "ICC_PROFILE\0", 12) == 0) {
                const QString desc = parseIccDescription(raw + pos + 16, segLen - 16);
                if (!desc.isEmpty()) {
                    out->colorSpace = desc;
                    return;
                }
            }
            pos += segLen;
        }
    }
}

ImageMetadata readImageMetadata(const QString& path, const QImage& decodedHint)
{
    ImageMetadata meta;
    meta.path = path;
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        return meta;
    }
    meta.fileSize = fi.size();

    QImageReader countProbe(path);
    meta.pageCount = qMax(1, countProbe.imageCount());
    const QByteArray fmt = QImageReader::imageFormat(path);
    if (!fmt.isEmpty()) {
        meta.format = QString::fromLatin1(fmt).toUpper();
    }
    const auto imgTransform = QImageReader(path).transformation();
    if (!decodedHint.isNull()) {
        meta.width = decodedHint.width();
        meta.height = decodedHint.height();
        meta.valid = true;
        meta.bitDepth = decodedHint.depth();
        meta.hasAlpha = decodedHint.hasAlphaChannel();
        meta.pixelFormat = formatName(decodedHint.format());
        if (decodedHint.dotsPerMeterX() > 0) {
            meta.dpiX = qRound(decodedHint.dotsPerMeterX() * 0.0254);
        }
        if (decodedHint.dotsPerMeterY() > 0) {
            meta.dpiY = qRound(decodedHint.dotsPerMeterY() * 0.0254);
        }
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QSize sz = reader.size();
        if (sz.isValid() && (imgTransform & QImageIOHandler::TransformationRotate90)) {
            sz.transpose();
        }
        if (sz.isValid()) {
            meta.width = sz.width();
            meta.height = sz.height();
            meta.valid = true;
        }
        QImageReader fmtReader(path);
        if (fmtReader.imageFormat() != QImage::Format_Invalid) {
            meta.pixelFormat = formatName(fmtReader.imageFormat());
        }
    }

    // Bounded header read (<= 256 KiB) for EXIF & ICC extraction
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        constexpr qint64 kMaxHeaderBytes = 256 * 1024;
        const QByteArray header = file.read(kMaxHeaderBytes);
        parseExifFromBuffer(header, &meta);
        parseColorSpaceFromBuffer(header, &meta);
    }
    if (meta.exifOrientation.isEmpty() && imgTransform != QImageIOHandler::TransformationNone) {
        if (imgTransform == QImageIOHandler::TransformationRotate90) meta.exifOrientation = i18n::tr("顺时针 90° (6)");
        else if (imgTransform == QImageIOHandler::TransformationRotate180) meta.exifOrientation = i18n::tr("旋转 180° (3)");
        else if (imgTransform == QImageIOHandler::TransformationRotate270) meta.exifOrientation = i18n::tr("逆时针 90° (8)");
        else if (imgTransform == QImageIOHandler::TransformationMirror) meta.exifOrientation = i18n::tr("水平翻转 (2)");
        else if (imgTransform == QImageIOHandler::TransformationFlip) meta.exifOrientation = i18n::tr("垂直翻转 (4)");
    }
    return meta;
}

} // namespace imagecompare
