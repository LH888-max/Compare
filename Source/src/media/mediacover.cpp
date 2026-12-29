#include "mediacover.h"
#include "mediacomparer_internal.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "attachedpictureframe.h"
#include "fileref.h"
#include "flacfile.h"
#include "flacpicture.h"
#include "id3v2tag.h"
#include "mp4coverart.h"
#include "mp4file.h"
#include "mp4tag.h"
#include "mpegfile.h"
#include "tfilestream.h"
#include "tpropertymap.h"
#include "wavfile.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>

#include <string>

namespace {

QString fromTagString(const TagLib::String& s)
{
    const std::string utf8 = s.to8Bit(true);
    return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size()));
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

void assignBoundedImage(const TagLib::ByteVector& raw,
                        quint64 maxBytes,
                        mediacompare::CoverArtInfo* out)
{
    const quint64 rawSize = static_cast<quint64>(raw.size());
    const quint64 take = qMin(rawSize, maxBytes);
    out->truncated = (rawSize > take);
    out->imageBytes = QByteArray(raw.data(), static_cast<qsizetype>(take));
}

bool extractId3v2Cover(TagLib::ID3v2::Tag* tag,
                       quint64 maxBytes,
                       mediacompare::CoverArtInfo* out)
{
    if (!tag) return false;
    const auto& frames = tag->frameListMap()["APIC"];
    for (auto* frame : frames) {
        auto* apic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);
        if (!apic || apic->picture().isEmpty()) continue;
        out->containerFormat = QStringLiteral("ID3v2 APIC");
        out->mimeType = fromTagString(apic->mimeType()).trimmed();
        out->description = fromTagString(apic->description());
        assignBoundedImage(apic->picture(), maxBytes, out);
        finalizeCover(out);
        if (out->present) return true;
    }
    return false;
}

bool extractFlacPictureBlockDirect(const QString& path,
                                   quint64 maxBytes,
                                   mediacompare::CoverArtInfo* out)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.read(4) != "fLaC") return false;
    int blocks = 0;
    while (!file.atEnd() && blocks < 1024) {
        ++blocks;
        const QByteArray hdr = file.read(4);
        if (hdr.size() != 4) break;
        const unsigned char b0 = static_cast<unsigned char>(hdr.at(0));
        const bool isLast = (b0 & 0x80u) != 0;
        const int blockType = b0 & 0x7fu;
        const quint32 blockLen = (static_cast<quint32>(static_cast<unsigned char>(hdr.at(1))) << 16)
            | (static_cast<quint32>(static_cast<unsigned char>(hdr.at(2))) << 8)
            | static_cast<quint32>(static_cast<unsigned char>(hdr.at(3)));
        if (blockType == 6 && blockLen >= 32 && blockLen <= maxBytes + 256ull * 1024ull) {
            const QByteArray blk = file.read(static_cast<qint64>(blockLen));
            TagLib::FLAC::Picture pic;
            if (pic.parse(TagLib::ByteVector(blk.constData(), static_cast<unsigned int>(blk.size())))
                && !pic.data().isEmpty()) {
                out->containerFormat = QStringLiteral("FLAC PICTURE");
                out->mimeType = fromTagString(pic.mimeType()).trimmed();
                out->description = fromTagString(pic.description());
                if (pic.width() > 0 && pic.height() > 0
                    && pic.width() <= 16384 && pic.height() <= 16384) {
                    out->width = pic.width();
                    out->height = pic.height();
                }
                assignBoundedImage(pic.data(), maxBytes, out);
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

bool extractFlacCover(TagLib::FLAC::File& flac,
                      quint64 maxBytes,
                      mediacompare::CoverArtInfo* out)
{
    const auto pics = flac.pictureList();
    for (auto* pic : pics) {
        if (!pic || pic->data().isEmpty()) continue;
        out->containerFormat = QStringLiteral("FLAC PICTURE");
        out->mimeType = fromTagString(pic->mimeType()).trimmed();
        out->description = fromTagString(pic->description());
        if (pic->width() > 0 && pic->height() > 0
            && pic->width() <= 16384 && pic->height() <= 16384) {
            out->width = pic->width();
            out->height = pic->height();
        }
        assignBoundedImage(pic->data(), maxBytes, out);
        finalizeCover(out);
        if (out->present) return true;
    }
    return false;
}

bool extractMp4Cover(TagLib::MP4::File& mp4,
                     quint64 maxBytes,
                     mediacompare::CoverArtInfo* out)
{
    if (!mp4.tag() || !mp4.tag()->contains("covr")) return false;
    const TagLib::MP4::CoverArtList list = mp4.tag()->item("covr").toCoverArtList();
    for (const auto& art : list) {
        if (art.data().isEmpty()) continue;
        out->containerFormat = QStringLiteral("MP4 covr");
        switch (art.format()) {
        case TagLib::MP4::CoverArt::JPEG: out->mimeType = QStringLiteral("image/jpeg"); break;
        case TagLib::MP4::CoverArt::PNG:  out->mimeType = QStringLiteral("image/png"); break;
        case TagLib::MP4::CoverArt::BMP:  out->mimeType = QStringLiteral("image/bmp"); break;
        case TagLib::MP4::CoverArt::GIF:  out->mimeType = QStringLiteral("image/gif"); break;
        default: break;
        }
        assignBoundedImage(art.data(), maxBytes, out);
        finalizeCover(out);
        if (out->present) return true;
    }
    return false;
}

bool extractGenericComplexCover(TagLib::Tag* tag,
                                const QString& label,
                                quint64 maxBytes,
                                mediacompare::CoverArtInfo* out)
{
    if (!tag) return false;
    const auto pics = tag->complexProperties("PICTURE");
    for (const auto& map : pics) {
        auto it = map.find("data");
        if (it == map.end()) continue;
        const TagLib::ByteVector raw = it->second.toByteVector();
        if (raw.isEmpty()) continue;
        out->containerFormat = label;
        auto mimeIt = map.find("mimeType");
        if (mimeIt != map.end()) {
            out->mimeType = fromTagString(mimeIt->second.toString()).trimmed();
        }
        auto descIt = map.find("description");
        if (descIt != map.end()) {
            out->description = fromTagString(descIt->second.toString());
        }
        assignBoundedImage(raw, maxBytes, out);
        finalizeCover(out);
        if (out->present) return true;
    }
    return false;
}

} // namespace

namespace mediacompare {

CoverArtInfo extractCoverArt(const QString& path, quint64 maxBytes)
{
    CoverArtInfo info;
    if (path.isEmpty() || maxBytes == 0) return info;

    QFile probeFile(path);
    if (!probeFile.open(QIODevice::ReadOnly)) return info;
    const QByteArray head = probeFile.read(16);
    probeFile.close();
    if (head.size() < 4) return info;

    const std::wstring wpath = mediacompare::detail::toWin32LongPath(path);
    TagLib::FileStream stream(wpath.c_str(), true);
    if (!stream.isOpen()) return info;

    const QString suffix = QFileInfo(path).suffix().toLower();
    if (head.startsWith("ID3") || suffix == QLatin1String("mp3")) {
        if (head.startsWith("ID3") && head.size() < 10) return info;
        TagLib::MPEG::File mp3(&stream, false);
        if (mp3.isValid() && mp3.hasID3v2Tag()) {
            if (extractId3v2Cover(mp3.ID3v2Tag(false), maxBytes, &info)) return info;
        }
        return info;
    }

    if (head.startsWith("fLaC") || suffix == QLatin1String("flac")) {
        TagLib::FLAC::File flac(&stream, false);
        if (flac.isValid()) {
            if (extractFlacCover(flac, maxBytes, &info)) return info;
            if (flac.hasID3v2Tag() && extractId3v2Cover(flac.ID3v2Tag(false), maxBytes, &info)) {
                return info;
            }
        } else if (head.startsWith("fLaC")) {
            extractFlacPictureBlockDirect(path, maxBytes, &info);
        }
        return info;
    }

    if ((head.size() >= 8 && head.mid(4, 4) == "ftyp")
        || suffix == QLatin1String("mp4") || suffix == QLatin1String("m4a")
        || suffix == QLatin1String("m4b") || suffix == QLatin1String("mov")) {
        TagLib::MP4::File mp4(&stream, false);
        if (mp4.isValid() && extractMp4Cover(mp4, maxBytes, &info)) {
            return info;
        }
        return info;
    }

    if (head.startsWith("RIFF") && head.size() >= 12 && head.mid(8, 4) == "WAVE") {
        TagLib::RIFF::WAV::File wav(&stream, false);
        if (wav.isValid() && wav.hasID3v2Tag()) {
            if (extractId3v2Cover(wav.ID3v2Tag(), maxBytes, &info)) return info;
        }
        return info;
    }

    // Universal fallback for Ogg Vorbis/Opus, WMA/ASF, APE, WavPack, AIFF, Matroska, etc.
    TagLib::FileRef ref(&stream, false);
    if (!ref.isNull() && ref.tag()) {
        extractGenericComplexCover(ref.tag(), QStringLiteral("TagLib PICTURE"), maxBytes, &info);
    }
    return info;
}

} // namespace mediacompare
