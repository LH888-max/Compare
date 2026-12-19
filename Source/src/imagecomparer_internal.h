#ifndef BFC_IMAGECOMPARER_INTERNAL_H
#define BFC_IMAGECOMPARER_INTERNAL_H

#include <QRect>
#include <QVector>
#include <QtGlobal>

namespace imagecompare {
namespace detail {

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

} // namespace detail
} // namespace imagecompare

#endif // BFC_IMAGECOMPARER_INTERNAL_H
