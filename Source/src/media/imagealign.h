#ifndef IMAGEALIGN_H
#define IMAGEALIGN_H

#include "imagecomparer.h"

#include <QImage>
#include <QString>

namespace imagecompare {

struct AutoAlignResult {
    bool ok = false;
    bool canceled = false;
    int offsetX = 0;
    int offsetY = 0;
    double confidence = 0.0;
    double meanAbsDiffBefore = 0.0;
    double meanAbsDiffAfter = 0.0;
    QString error;
};

// Estimates optimal (offsetX, offsetY) aligning `right` onto `left` using a
// coarse-to-fine multi-scale pyramid with RGB normalized cross-correlation and
// mean absolute difference. Follows ImageCompareOptions offset convention:
// left(x, y) aligns with right(x - offsetX, y - offsetY).
AutoAlignResult autoAlignOffset(const QImage& left,
                                const QImage& right,
                                int maxShift = 256,
                                CancelCallback shouldCancel = CancelCallback());

AutoAlignResult autoAlignFiles(const QString& pathA,
                               const QString& pathB,
                               const ImageCompareOptions& options = ImageCompareOptions(),
                               int maxShift = 256,
                               CancelCallback shouldCancel = CancelCallback());

} // namespace imagecompare

#endif // IMAGEALIGN_H
