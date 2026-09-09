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

struct ImageCompareOptions {
    ImageCompareOptions();

    int channelTolerance;
    bool includeAlpha;
    bool createDifferenceImage;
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
    quint64 totalPixels;
    quint64 differingPixels;
    int maxChannelDifference;
    QRect differenceBounds;
    QVector<QRect> differenceRegions;
    int differenceRegionBlockWidth;
    int differenceRegionBlockHeight;
    QImage differenceImage;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const ImageProgress&)> ProgressCallback;

ImageCompareResult compareImages(const QString& pathA,
                                 const QString& pathB,
                                 const ImageCompareOptions& options = ImageCompareOptions(),
                                 CancelCallback shouldCancel = CancelCallback(),
                                 ProgressCallback onProgress = ProgressCallback());

bool saveDifferenceImage(const QString& path,
                         const QImage& image,
                         QString* error = 0);

} // namespace imagecompare

Q_DECLARE_METATYPE(imagecompare::ImageCompareResult)

#endif // IMAGECOMPARER_H
