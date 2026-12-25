#include "imagealign.h"

#include <QImageReader>
#include <QVector>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct RgbPlane {
    int width = 0;
    int height = 0;
    QVector<quint8> data; // interleaved R, G, B (3 bytes per pixel)
};

RgbPlane toRgbPlane(const QImage& source)
{
    RgbPlane plane;
    if (source.isNull() || source.width() <= 0 || source.height() <= 0) {
        return plane;
    }
    const QImage argb = source.format() == QImage::Format_ARGB32
        ? source
        : source.convertToFormat(QImage::Format_ARGB32);
    plane.width = argb.width();
    plane.height = argb.height();
    plane.data.resize(plane.width * plane.height * 3);
    quint8* dst = plane.data.data();
    for (int y = 0; y < plane.height; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < plane.width; ++x) {
            const QRgb px = row[x];
            if (qAlpha(px) == 0) {
                *dst++ = 0;
                *dst++ = 0;
                *dst++ = 0;
            } else {
                *dst++ = static_cast<quint8>(qRed(px));
                *dst++ = static_cast<quint8>(qGreen(px));
                *dst++ = static_cast<quint8>(qBlue(px));
            }
        }
    }
    return plane;
}

RgbPlane downsample2x(const RgbPlane& src)
{
    RgbPlane dst;
    dst.width = qMax(1, src.width / 2);
    dst.height = qMax(1, src.height / 2);
    dst.data.resize(dst.width * dst.height * 3);
    const quint8* s = src.data.constData();
    quint8* d = dst.data.data();
    for (int y = 0; y < dst.height; ++y) {
        const int sy0 = y * 2;
        const int sy1 = qMin(src.height - 1, sy0 + 1);
        for (int x = 0; x < dst.width; ++x) {
            const int sx0 = x * 2;
            const int sx1 = qMin(src.width - 1, sx0 + 1);
            const int i00 = (sy0 * src.width + sx0) * 3;
            const int i01 = (sy0 * src.width + sx1) * 3;
            const int i10 = (sy1 * src.width + sx0) * 3;
            const int i11 = (sy1 * src.width + sx1) * 3;
            const int out = (y * dst.width + x) * 3;
            for (int c = 0; c < 3; ++c) {
                d[out + c] = static_cast<quint8>(
                    (int(s[i00 + c]) + int(s[i01 + c]) + int(s[i10 + c]) + int(s[i11 + c]) + 2) >> 2);
            }
        }
    }
    return dst;
}

struct ShiftMetrics {
    bool valid = false;
    double score = std::numeric_limits<double>::infinity();
    double mad = 255.0;
    double ncc = 0.0;
    quint64 samples = 0;
};

ShiftMetrics evaluateShift(const RgbPlane& a,
                           const RgbPlane& b,
                           int dx,
                           int dy,
                           int stride)
{
    ShiftMetrics m;
    const int x0 = qMax(0, dx);
    const int y0 = qMax(0, dy);
    const int x1 = qMin(a.width, b.width + dx);
    const int y1 = qMin(a.height, b.height + dy);
    const int ovW = x1 - x0;
    const int ovH = y1 - y0;
    const int minW = qMin(a.width, b.width);
    const int minH = qMin(a.height, b.height);
    if (ovW <= 0 || ovH <= 0) {
        return m;
    }
    const quint64 minArea = quint64(minW) * quint64(minH);
    const quint64 ovArea = quint64(ovW) * quint64(ovH);
    if (ovW < qMax(1, minW / 3) || ovH < qMax(1, minH / 3)
        || ovArea * 100ull < minArea * 35ull) {
        return m;
    }

    const int step = qMax(1, stride);
    const quint8* pa = a.data.constData();
    const quint8* pb = b.data.constData();
    double sumAbs = 0.0;
    double sumA = 0.0;
    double sumB = 0.0;
    double sumA2 = 0.0;
    double sumB2 = 0.0;
    double sumAB = 0.0;
    quint64 count = 0;

    for (int y = y0; y < y1; y += step) {
        const int by = y - dy;
        const int rowA = y * a.width;
        const int rowB = by * b.width;
        for (int x = x0; x < x1; x += step) {
            const int bx = x - dx;
            const int ia = (rowA + x) * 3;
            const int ib = (rowB + bx) * 3;
            for (int c = 0; c < 3; ++c) {
                const double va = pa[ia + c];
                const double vb = pb[ib + c];
                sumAbs += std::abs(va - vb);
                sumA += va;
                sumB += vb;
                sumA2 += va * va;
                sumB2 += vb * vb;
                sumAB += va * vb;
            }
            ++count;
        }
    }
    if (count == 0) {
        return m;
    }

    const double n = static_cast<double>(count) * 3.0;
    const double mad = sumAbs / n;
    const double meanA = sumA / n;
    const double meanB = sumB / n;
    const double varA = qMax(0.0, sumA2 / n - meanA * meanA);
    const double varB = qMax(0.0, sumB2 / n - meanB * meanB);
    double ncc = 0.0;
    if (varA > 1e-3 && varB > 1e-3) {
        const double cov = sumAB / n - meanA * meanB;
        ncc = qBound(-1.0, cov / std::sqrt(varA * varB), 1.0);
    } else if (varA <= 1e-3 && varB <= 1e-3) {
        // Both overlapping regions are completely flat; rely purely on MAD
        // with a small penalty so textured true alignments always win.
        ncc = (mad <= 1e-6) ? 0.25 : 0.0;
    }

    // Combined objective: strongly rewards structural correlation + exact pixel
    // match while rejecting degenerate shifts that push features out of overlap.
    const double shiftTie = (std::abs(dx) + std::abs(dy)) * 1e-4;
    m.valid = true;
    m.mad = mad;
    m.ncc = ncc;
    m.samples = count;
    m.score = (1.0 - ncc) * 128.0 + mad + shiftTie;
    return m;
}

} // namespace

namespace imagecompare {

AutoAlignResult autoAlignOffset(const QImage& left,
                                const QImage& right,
                                int maxShift,
                                CancelCallback shouldCancel)
{
    AutoAlignResult out;
    if (left.isNull() || right.isNull() || left.width() <= 0 || left.height() <= 0
        || right.width() <= 0 || right.height() <= 0) {
        out.error = text("无法对齐空图像。");
        return out;
    }
    const int clampedMaxShift = qBound(0, maxShift, 1024);

    QVector<RgbPlane> pyrA;
    QVector<RgbPlane> pyrB;
    pyrA.append(toRgbPlane(left));
    pyrB.append(toRgbPlane(right));
    while (pyrA.size() < 5
           && qMax(pyrA.last().width, pyrA.last().height) > 96
           && qMax(pyrB.last().width, pyrB.last().height) > 96
           && qMin(pyrA.last().width, pyrA.last().height) >= 16
           && qMin(pyrB.last().width, pyrB.last().height) >= 16) {
        if (shouldCancel && shouldCancel()) {
            out.canceled = true;
            return out;
        }
        pyrA.append(downsample2x(pyrA.last()));
        pyrB.append(downsample2x(pyrB.last()));
    }

    int bestDx = 0;
    int bestDy = 0;
    const int coarsest = pyrA.size() - 1;
    for (int level = coarsest; level >= 0; --level) {
        const RgbPlane& a = pyrA.at(level);
        const RgbPlane& b = pyrB.at(level);
        const int scale = 1 << level;
        const int levelMaxShift = qMin(
            (clampedMaxShift + scale - 1) / scale,
            qMax(0, qMin(qMin(a.width, b.width), qMin(a.height, b.height)) / 2));

        int minDx = -levelMaxShift;
        int maxDx = levelMaxShift;
        int minDy = -levelMaxShift;
        int maxDy = levelMaxShift;
        if (level < coarsest) {
            const int radius = (level == 0) ? 4 : 3;
            const int centerDx = bestDx * 2;
            const int centerDy = bestDy * 2;
            minDx = qMax(-levelMaxShift, centerDx - radius);
            maxDx = qMin(levelMaxShift, centerDx + radius);
            minDy = qMax(-levelMaxShift, centerDy - radius);
            maxDy = qMin(levelMaxShift, centerDy + radius);
        }

        const int dimMax = qMax(qMax(a.width, a.height), qMax(b.width, b.height));
        const int stride = (level == 0 && dimMax <= 384)
            ? 1
            : qMax(1, dimMax / 192);

        ShiftMetrics best = evaluateShift(a, b, qBound(minDx, bestDx * (level < coarsest ? 2 : 1), maxDx),
                                          qBound(minDy, bestDy * (level < coarsest ? 2 : 1), maxDy),
                                          stride);
        int levelBestDx = best.valid ? qBound(minDx, bestDx * (level < coarsest ? 2 : 1), maxDx) : 0;
        int levelBestDy = best.valid ? qBound(minDy, bestDy * (level < coarsest ? 2 : 1), maxDy) : 0;
        if (level == coarsest) {
            best = evaluateShift(a, b, 0, 0, stride);
            levelBestDx = 0;
            levelBestDy = 0;
        }

        for (int dy = minDy; dy <= maxDy; ++dy) {
            if (shouldCancel && shouldCancel()) {
                out.canceled = true;
                return out;
            }
            for (int dx = minDx; dx <= maxDx; ++dx) {
                const ShiftMetrics m = evaluateShift(a, b, dx, dy, stride);
                if (m.valid && m.score < best.score) {
                    best = m;
                    levelBestDx = dx;
                    levelBestDy = dy;
                }
            }
        }
        bestDx = levelBestDx;
        bestDy = levelBestDy;

        // Exact pixel-level refinement on level 0 if stride > 1 was used
        if (level == 0 && stride > 1) {
            const int fineStride = (quint64(a.width) * quint64(a.height) <= 2000000ull) ? 1 : 2;
            const int fMinDx = qMax(-levelMaxShift, bestDx - 2);
            const int fMaxDx = qMin(levelMaxShift, bestDx + 2);
            const int fMinDy = qMax(-levelMaxShift, bestDy - 2);
            const int fMaxDy = qMin(levelMaxShift, bestDy + 2);
            ShiftMetrics fineBest = evaluateShift(a, b, bestDx, bestDy, fineStride);
            for (int dy = fMinDy; dy <= fMaxDy; ++dy) {
                if (shouldCancel && shouldCancel()) {
                    out.canceled = true;
                    return out;
                }
                for (int dx = fMinDx; dx <= fMaxDx; ++dx) {
                    const ShiftMetrics m = evaluateShift(a, b, dx, dy, fineStride);
                    if (m.valid && m.score < fineBest.score) {
                        fineBest = m;
                        bestDx = dx;
                        bestDy = dy;
                    }
                }
            }
        }
    }

    const int evalStride = (quint64(pyrA.first().width) * quint64(pyrA.first().height) <= 2000000ull) ? 1 : 2;
    const ShiftMetrics zeroM = evaluateShift(pyrA.first(), pyrB.first(), 0, 0, evalStride);
    const ShiftMetrics bestM = evaluateShift(pyrA.first(), pyrB.first(), bestDx, bestDy, evalStride);
    if (!bestM.valid || (zeroM.valid && bestM.score >= zeroM.score - 1e-4)) {
        bestDx = 0;
        bestDy = 0;
        out.meanAbsDiffBefore = zeroM.valid ? zeroM.mad : 0.0;
        out.meanAbsDiffAfter = out.meanAbsDiffBefore;
        out.confidence = 1.0;
    } else {
        out.meanAbsDiffBefore = zeroM.valid ? zeroM.mad : bestM.mad;
        out.meanAbsDiffAfter = bestM.mad;
        out.confidence = out.meanAbsDiffBefore > 1e-6
            ? qBound(0.0, (out.meanAbsDiffBefore - out.meanAbsDiffAfter) / out.meanAbsDiffBefore, 1.0)
            : 1.0;
    }
    out.offsetX = bestDx;
    out.offsetY = bestDy;
    out.ok = true;
    return out;
}

AutoAlignResult autoAlignFiles(const QString& pathA,
                               const QString& pathB,
                               const ImageCompareOptions& options,
                               int maxShift,
                               CancelCallback shouldCancel)
{
    AutoAlignResult out;
    if (shouldCancel && shouldCancel()) {
        out.canceled = true;
        return out;
    }
    const auto loadForAlign = [](const QString& path,
                                 int rotDeg,
                                 bool flipH,
                                 bool flipV,
                                 double* outScale,
                                 QString* err) -> QImage {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QSize sz = reader.size();
        if (!sz.isValid()) {
            if (err) *err = reader.errorString();
            return QImage();
        }
        double scale = 1.0;
        constexpr int kMaxAlignEdge = 2048;
        const int maxEdge = qMax(sz.width(), sz.height());
        if (maxEdge > kMaxAlignEdge) {
            scale = static_cast<double>(maxEdge) / kMaxAlignEdge;
            reader.setScaledSize(sz.scaled(kMaxAlignEdge, kMaxAlignEdge, Qt::KeepAspectRatio));
        }
        QImage img = reader.read();
        if (img.isNull()) {
            if (err) *err = reader.errorString();
            return QImage();
        }
        img = applySideTransform(img, rotDeg, flipH, flipV);
        if (outScale) *outScale = scale;
        return img;
    };

    double scaleA = 1.0;
    double scaleB = 1.0;
    QString err;
    const QImage imgA = loadForAlign(pathA, options.leftRotationDeg,
                                     options.leftFlipH, options.leftFlipV, &scaleA, &err);
    if (imgA.isNull()) {
        out.error = text("无法读取左侧图像：") + err;
        return out;
    }
    if (shouldCancel && shouldCancel()) {
        out.canceled = true;
        return out;
    }
    const QImage imgB = loadForAlign(pathB, options.rightRotationDeg,
                                     options.rightFlipH, options.rightFlipV, &scaleB, &err);
    if (imgB.isNull()) {
        out.error = text("无法读取右侧图像：") + err;
        return out;
    }

    const double scale = qMax(scaleA, scaleB);
    const int scaledMaxShift = qMax(1, qRound(maxShift / scale));
    out = autoAlignOffset(imgA, imgB, scaledMaxShift, shouldCancel);
    if (out.ok && scale > 1.0001) {
        out.offsetX = qRound(out.offsetX * scale);
        out.offsetY = qRound(out.offsetY * scale);
    }
    return out;
}

} // namespace imagecompare
