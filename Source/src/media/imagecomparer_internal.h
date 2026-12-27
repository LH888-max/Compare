#ifndef BFC_IMAGECOMPARER_INTERNAL_H
#define BFC_IMAGECOMPARER_INTERNAL_H

#include "imagecomparer.h"

#include <QImage>
#include <QRect>
#include <QString>
#include <QVector>

namespace imagecompare {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct BlockStats {
    quint32 diffCount = 0;
    quint64 diffSum = 0;
    quint8 maxDiff = 0;
};

void extractDifferenceRegions(const QVector<BlockStats>& blocks,
                              int blockColumns,
                              int blockRows,
                              int blockWidth,
                              int blockHeight,
                              int imageWidth,
                              int imageHeight,
                              QVector<QRect>* regionsOut,
                              QRect* salientBoundsOut);

ImageCompareResult compareSinglePage(const QString& pathA,
                                     const QString& pathB,
                                     int pageIndex,
                                     int pageCountA,
                                     int pageCountB,
                                     const ImageCompareOptions& options,
                                     bool buildDiffImage,
                                     const CancelCallback& shouldCancel,
                                     const ProgressCallback& onProgress,
                                     const QImage* predecodedA = nullptr,
                                     const QImage* predecodedB = nullptr);

} // namespace detail
} // namespace imagecompare

#endif // BFC_IMAGECOMPARER_INTERNAL_H
