#ifndef IMAGEMETADATA_H
#define IMAGEMETADATA_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QtGlobal>

namespace imagecompare {

struct ImageMetadata {
    bool valid = false;
    QString path;
    qint64 fileSize = 0;
    QString format;
    int width = 0;
    int height = 0;
    int pageCount = 1;
    int bitDepth = 0;
    QString pixelFormat;
    bool hasAlpha = false;
    int dpiX = 0;
    int dpiY = 0;
    QString colorSpace;
    QString exifOrientation;
    QString exifDateTime;
    QString cameraModel;
    QString exifSoftware;
};

// Reads bounded file/image/EXIF/ICC metadata without blocking on large pixel decodes.
ImageMetadata readImageMetadata(const QString& path,
                                const QImage& decodedHint = QImage());

// Bounded parsers exposed for direct unit and malformed-input testing.
void parseExifFromBuffer(const QByteArray& data, ImageMetadata* out);
void parseColorSpaceFromBuffer(const QByteArray& data, ImageMetadata* out);

} // namespace imagecompare

#endif // IMAGEMETADATA_H
