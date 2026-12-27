#ifndef BFC_IMAGECOLORDIFF_H
#define BFC_IMAGECOLORDIFF_H

#include "imagecomparer.h"

#include <QImage>
#include <QtGlobal>

namespace imagecompare {
namespace detail {

struct PixelDiffEval {
    int metricDiff = 0;
    bool exceedsTolerance = false;
};

double cieLabDeltaE76(QRgb left, QRgb right);
int rawChannelDifference(QRgb left, QRgb right, bool includeAlpha);
bool matchesIgnoreColor(QRgb pixel, const ImageCompareOptions& options);

PixelDiffEval evaluatePixelDiff(QRgb left,
                                QRgb right,
                                bool hasA,
                                bool hasB,
                                const ImageCompareOptions& options,
                                const QImage* fullA = nullptr,
                                const QImage* fullB = nullptr,
                                int ax = -1,
                                int ay = -1,
                                int bx = -1,
                                int by = -1);

QRgb mismatchHeatColor(int diff);

QRgb renderDiffPixel(QRgb pixelA,
                     QRgb pixelB,
                     bool hasA,
                     bool hasB,
                     const PixelDiffEval& eval,
                     const ImageCompareOptions& options);

QImage allocateBoundedPreview(int fullW, int fullH);
void blitStripToBoundedPreview(const QImage& strip,
                               int stripY0,
                               int fullW,
                               int fullH,
                               QImage* preview);

} // namespace detail
} // namespace imagecompare

#endif // BFC_IMAGECOLORDIFF_H
