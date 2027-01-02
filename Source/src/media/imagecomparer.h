#ifndef IMAGECOMPARER_H
#define IMAGECOMPARER_H

#include <QImage>
#include <QMetaType>
#include <QRect>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace imagecompare {

enum class DiffMode {
    Highlight = 0,
    MismatchIntensity = 1,
    Xor = 2
};

enum class ChannelMask {
    AllRgba = 0,
    Red = 1,
    Green = 2,
    Blue = 3,
    Alpha = 4
};

struct ImageCompareOptions {
    ImageCompareOptions();

    int channelTolerance;
    bool includeAlpha;
    bool createDifferenceImage;
    bool ignoreColorEnabled;
    QRgb ignoreColor;
    int ignoreTolerance;
    int offsetX;
    int offsetY;
    DiffMode diffMode;
    ChannelMask channelMask = ChannelMask::AllRgba;
    bool perceptualTolerance = false;
    int leftRotationDeg;
    int rightRotationDeg;
    bool leftFlipH;
    bool leftFlipV;
    bool rightFlipH;
    bool rightFlipV;
    int pageIndex = -1;
    bool capturePreviews = false;
    QRect roiRect;
    QVector<QRect> ignoreMasks;
    bool scaleToFitMismatch = false;
};

struct PixelSample {
    PixelSample();

    int x;
    int y;
    bool hasA;
    bool hasB;
    QRgb colorA;
    QRgb colorB;
    int diffR;
    int diffG;
    int diffB;
    int diffA;
    int maxDiff;
    bool ignored;
    bool different;
};

struct ImageProgress {
    ImageProgress();

    int rowsTotal;
    int rowsProcessed;
};

struct ImageCompareResult {
    ImageCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    bool sameDimensions;
    QString error;
    int widthA;
    int heightA;
    int widthB;
    int heightB;
    int originalWidthB = 0;
    int originalHeightB = 0;
    bool scaledRightToMatchLeft = false;
    quint64 totalPixels;
    quint64 differingPixels;
    quint64 ignoredPixels;
    double differingPercent = 0.0;
    int maxChannelDifference;
    int canvasOriginX = 0;
    int canvasOriginY = 0;
    int pageCountA = 1;
    int pageCountB = 1;
    int comparedPageIndex = 0;
    int differingPageCount = 0;
    QVector<int> differingPages;
    QRect differenceBounds;
    QVector<QRect> differenceRegions;
    int differenceRegionBlockWidth;
    int regionHeight;
    QImage differenceImage;
    QImage previewA;
    QImage previewB;
    QString colorSpaceA;
    QString colorSpaceB;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const ImageProgress&)> ProgressCallback;

ImageCompareResult compareImages(const QString& pathA,
                                 const QString& pathB,
                                 const ImageCompareOptions& options = ImageCompareOptions(),
                                 CancelCallback shouldCancel = CancelCallback(),
                                 ProgressCallback onProgress = ProgressCallback());

PixelSample samplePixel(const QImage& left,
                        const QImage& right,
                        int x,
                        int y,
                        const ImageCompareOptions& options = ImageCompareOptions());

QImage applySideTransform(const QImage& image,
                          int rotationDeg,
                          bool flipH,
                          bool flipV);

bool saveDifferenceImage(const QString& path,
                         const QImage& image,
                         QString* error = 0);

} // namespace imagecompare

Q_DECLARE_METATYPE(imagecompare::ImageCompareResult)

#endif // IMAGECOMPARER_H
