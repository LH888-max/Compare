#ifndef MEDIACOVER_H
#define MEDIACOVER_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace mediacompare {

struct CoverArtInfo {
    bool present = false;
    bool truncated = false;
    QString containerFormat;
    QString mimeType;
    QString description;
    QByteArray imageBytes;
    QString sha256Hex;
    QString imageFormat;
    int width = 0;
    int height = 0;
};

// Bounded read-only extraction of embedded album cover art from MP3 (ID3v2 APIC/PIC),
// FLAC (METADATA_BLOCK_PICTURE), or MP4/M4A/M4B (moov/udta/meta/ilst/covr/data).
CoverArtInfo extractCoverArt(const QString& path,
                             quint64 maxBytes = 8ull * 1024ull * 1024ull);

} // namespace mediacompare

#endif // MEDIACOVER_H
