#include "imagecolordiff.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace imagecompare {
namespace detail {

namespace {

const std::array<double, 256>& sRgbLinearLut()
{
    static const std::array<double, 256> lut = []() {
        std::array<double, 256> table{};
        for (int i = 0; i < 256; ++i) {
            const double u = static_cast<double>(i) / 255.0;
            table[static_cast<size_t>(i)] = (u <= 0.04045)
                ? (u / 12.92)
                : std::pow((u + 0.055) / 1.055, 2.4);
        }
        return table;
    }();
    return lut;
}

inline double labTransfer(double t)
{
    constexpr double kEpsilon = 0.008856451679035631; // 216 / 24389
    constexpr double kKappaOver116 = 7.787037037037037; // 841 / 108
    constexpr double kOffset = 16.0 / 116.0;
    return (t > kEpsilon) ? std::cbrt(t) : (kKappaOver116 * t + kOffset);
}

struct CieLab {
    double l;
    double a;
    double b;
};

CieLab rgbToLab(QRgb rgb)
{
    const auto& lut = sRgbLinearLut();
    const double r = lut[static_cast<size_t>(qRed(rgb))];
    const double g = lut[static_cast<size_t>(qGreen(rgb))];
    const double b = lut[static_cast<size_t>(qBlue(rgb))];

    // sRGB D65 to XYZ normalized by reference white (Xn=0.95047, Yn=1.0, Zn=1.08883)
    const double x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
    const double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;

    const double fx = labTransfer(x);
    const double fy = labTransfer(y);
    const double fz = labTransfer(z);
    return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
}

double perceptualChannelDeltaE(QRgb left, QRgb right, const ImageCompareOptions& options)
{
    switch (options.channelMask) {
    case ChannelMask::Red: {
        const int a = qRed(left);
        const int b = qRed(right);
        if (a == b) return 0.0;
        return cieLabDeltaE76(qRgba(a, a, a, 255), qRgba(b, b, b, 255));
    }
    case ChannelMask::Green: {
        const int a = qGreen(left);
        const int b = qGreen(right);
        if (a == b) return 0.0;
        return cieLabDeltaE76(qRgba(a, a, a, 255), qRgba(b, b, b, 255));
    }
    case ChannelMask::Blue: {
        const int a = qBlue(left);
        const int b = qBlue(right);
        if (a == b) return 0.0;
        return cieLabDeltaE76(qRgba(a, a, a, 255), qRgba(b, b, b, 255));
    }
    case ChannelMask::Alpha:
        return std::abs(qAlpha(left) - qAlpha(right)) * (100.0 / 255.0);
    case ChannelMask::AllRgba:
        break;
    }

    if (options.includeAlpha && (qAlpha(left) == 0 || qAlpha(right) == 0)) {
        return std::abs(qAlpha(left) - qAlpha(right)) * (100.0 / 255.0);
    }
    double dE = cieLabDeltaE76(left, right);
    if (options.includeAlpha) {
        const double dA = std::abs(qAlpha(left) - qAlpha(right)) * (100.0 / 255.0);
        dE = std::max(dE, dA);
    }
    return dE;
}

double channelIntensity(QRgb px, ChannelMask mask)
{
    switch (mask) {
    case ChannelMask::Red: return static_cast<double>(qRed(px));
    case ChannelMask::Green: return static_cast<double>(qGreen(px));
    case ChannelMask::Blue: return static_cast<double>(qBlue(px));
    case ChannelMask::Alpha: return static_cast<double>(qAlpha(px));
    case ChannelMask::AllRgba:
        return 0.2126 * qRed(px) + 0.7152 * qGreen(px) + 0.0722 * qBlue(px);
    }
    return 0.0;
}

inline QRgb readPixelSafe(const QImage& img, int x, int y)
{
    if (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_RGB32) {
        return reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
    }
    return img.pixel(x, y);
}

bool isInterpolatedAlongSharpEdge(const QImage& edgeImg,
                                  int ex,
                                  int ey,
                                  QRgb candidatePixel,
                                  const QImage& otherImg,
                                  int ox,
                                  int oy,
                                  const ImageCompareOptions& options,
                                  double effThreshold)
{
    double minVal = 256.0;
    double maxVal = -1.0;
    QRgb minPx = 0;
    QRgb maxPx = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const QRgb p = readPixelSafe(edgeImg, ex + dx, ey + dy);
            const double v = channelIntensity(p, options.channelMask);
            if (v < minVal) {
                minVal = v;
                minPx = p;
            }
            if (v > maxVal) {
                maxVal = v;
                maxPx = p;
            }
        }
    }
    if (maxVal - minVal < 48.0) {
        return false;
    }

    int darkCount = 0;
    int lightCount = 0;
    int agreeingNeighbors = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const QRgb ep = readPixelSafe(edgeImg, ex + dx, ey + dy);
            const QRgb op = readPixelSafe(otherImg, ox + dx, oy + dy);
            const double ev = channelIntensity(ep, options.channelMask);
            if (ev - minVal <= 8.0) ++darkCount;
            if (maxVal - ev <= 8.0) ++lightCount;
            if (perceptualChannelDeltaE(ep, op, options) <= effThreshold) {
                ++agreeingNeighbors;
            }
        }
    }
    if (darkCount < 2 || lightCount < 2 || agreeingNeighbors < 5) {
        return false;
    }

    auto liesOnEdgeSegment = [&](QRgb px) -> bool {
        const double val = channelIntensity(px, options.channelMask);
        if (val < minVal - 2.0 || val > maxVal + 2.0) {
            return false;
        }
        const double t = qBound(0.0, (val - minVal) / (maxVal - minVal), 1.0);
        const auto lerpByte = [t](int a, int b) -> int {
            return qBound(0, static_cast<int>(std::lround(a + (b - a) * t)), 255);
        };
        const QRgb interp = qRgba(
            lerpByte(qRed(minPx), qRed(maxPx)),
            lerpByte(qGreen(minPx), qGreen(maxPx)),
            lerpByte(qBlue(minPx), qBlue(maxPx)),
            lerpByte(qAlpha(minPx), qAlpha(maxPx)));
        return perceptualChannelDeltaE(px, interp, options) <= effThreshold + 3.5;
    };

    const QRgb edgeCenter = readPixelSafe(edgeImg, ex, ey);
    return liesOnEdgeSegment(candidatePixel) && liesOnEdgeSegment(edgeCenter);
}

bool isOnePixelAntiAliasedEdge(const QImage* fullA,
                               const QImage* fullB,
                               int ax,
                               int ay,
                               int bx,
                               int by,
                               QRgb pixelA,
                               QRgb pixelB,
                               const ImageCompareOptions& options,
                               double effThreshold)
{
    if (!fullA || !fullB || fullA->isNull() || fullB->isNull()) {
        return false;
    }
    if (ax < 1 || ay < 1 || ax + 1 >= fullA->width() || ay + 1 >= fullA->height()
        || bx < 1 || by < 1 || bx + 1 >= fullB->width() || by + 1 >= fullB->height()) {
        return false;
    }
    return isInterpolatedAlongSharpEdge(*fullA, ax, ay, pixelB, *fullB, bx, by, options, effThreshold)
        || isInterpolatedAlongSharpEdge(*fullB, bx, by, pixelA, *fullA, ax, ay, options, effThreshold);
}

} // namespace

double cieLabDeltaE76(QRgb left, QRgb right)
{
    if ((left & 0x00FFFFFFu) == (right & 0x00FFFFFFu)) {
        return 0.0;
    }
    const CieLab a = rgbToLab(left);
    const CieLab b = rgbToLab(right);
    const double dl = a.l - b.l;
    const double da = a.a - b.a;
    const double db = a.b - b.b;
    return std::sqrt(dl * dl + da * da + db * db);
}

int rawChannelDifference(QRgb left, QRgb right, bool includeAlpha)
{
    if (includeAlpha && (qAlpha(left) == 0 || qAlpha(right) == 0)) {
        return qAbs(qAlpha(left) - qAlpha(right));
    }
    int difference = qMax(qAbs(qRed(left) - qRed(right)),
                          qAbs(qGreen(left) - qGreen(right)));
    difference = qMax(difference, qAbs(qBlue(left) - qBlue(right)));
    if (includeAlpha) {
        difference = qMax(difference, qAbs(qAlpha(left) - qAlpha(right)));
    }
    return difference;
}

bool matchesIgnoreColor(QRgb pixel, const ImageCompareOptions& options)
{
    if (!options.ignoreColorEnabled) {
        return false;
    }
    return rawChannelDifference(pixel, options.ignoreColor, options.includeAlpha)
        <= options.ignoreTolerance;
}

PixelDiffEval evaluatePixelDiff(QRgb left,
                                QRgb right,
                                bool hasA,
                                bool hasB,
                                const ImageCompareOptions& options,
                                const QImage* fullA,
                                const QImage* fullB,
                                int ax,
                                int ay,
                                int bx,
                                int by)
{
    if (!hasA || !hasB) {
        return {255, true};
    }
    if (left == right) {
        return {0, false};
    }

    if (!options.perceptualTolerance) {
        int diff = 0;
        switch (options.channelMask) {
        case ChannelMask::AllRgba:
            diff = rawChannelDifference(left, right, options.includeAlpha);
            break;
        case ChannelMask::Red:
            diff = qAbs(qRed(left) - qRed(right));
            break;
        case ChannelMask::Green:
            diff = qAbs(qGreen(left) - qGreen(right));
            break;
        case ChannelMask::Blue:
            diff = qAbs(qBlue(left) - qBlue(right));
            break;
        case ChannelMask::Alpha:
            diff = qAbs(qAlpha(left) - qAlpha(right));
            break;
        }
        return {diff, diff > options.channelTolerance};
    }

    const double dE = perceptualChannelDeltaE(left, right, options);
    const int metricDiff = qBound(0, static_cast<int>(std::lround(dE * 2.55)), 255);
    if (options.channelTolerance >= 255) {
        return {metricDiff, false};
    }
    const double effThreshold = 2.3 + static_cast<double>(options.channelTolerance) * (100.0 / 255.0);
    bool exceeds = (dE > effThreshold);
    if (exceeds && isOnePixelAntiAliasedEdge(fullA, fullB, ax, ay, bx, by, left, right, options, effThreshold)) {
        exceeds = false;
    }
    return {metricDiff, exceeds};
}

QRgb mismatchHeatColor(int diff)
{
    const int d = qBound(0, diff, 255);
    if (d == 0) return qRgba(12, 16, 26, 255);
    if (d < 85) {
        const int t = d * 3;
        return qRgba(0, t, 255 - t / 2, 255);
    }
    if (d < 170) {
        const int t = (d - 85) * 3;
        return qRgba(t, 255, 128 - t / 2, 255);
    }
    const int t = (d - 170) * 3;
    return qRgba(255, qMax(0, 255 - t), 0, 255);
}

QRgb renderDiffPixel(QRgb pixelA,
                     QRgb pixelB,
                     bool hasA,
                     bool hasB,
                     const PixelDiffEval& eval,
                     const ImageCompareOptions& options)
{
    if (options.diffMode == DiffMode::MismatchIntensity) {
        return mismatchHeatColor(eval.exceedsTolerance ? eval.metricDiff : 0);
    }
    if (options.diffMode == DiffMode::Xor) {
        const QRgb a = hasA ? pixelA : 0;
        const QRgb b = hasB ? pixelB : 0;
        switch (options.channelMask) {
        case ChannelMask::AllRgba:
            if (options.includeAlpha && hasA && hasB && qAlpha(a) == 0 && qAlpha(b) == 0) {
                return qRgba(0, 0, 0, 255);
            }
            return qRgba(qRed(a) ^ qRed(b), qGreen(a) ^ qGreen(b), qBlue(a) ^ qBlue(b), 255);
        case ChannelMask::Red:
            return qRgba(qRed(a) ^ qRed(b), 0, 0, 255);
        case ChannelMask::Green:
            return qRgba(0, qGreen(a) ^ qGreen(b), 0, 255);
        case ChannelMask::Blue:
            return qRgba(0, 0, qBlue(a) ^ qBlue(b), 255);
        case ChannelMask::Alpha: {
            const int xa = qAlpha(a) ^ qAlpha(b);
            return qRgba(xa, xa, xa, 255);
        }
        }
    }
    if (eval.exceedsTolerance) {
        return qRgba(255, 45, 45, 255);
    }
    if (eval.metricDiff > 0) {
        return qRgba(59, 130, 246, 255);
    }
    int baseGray = 0;
    switch (options.channelMask) {
    case ChannelMask::AllRgba: baseGray = qGray(pixelA); break;
    case ChannelMask::Red: baseGray = qRed(pixelA); break;
    case ChannelMask::Green: baseGray = qGreen(pixelA); break;
    case ChannelMask::Blue: baseGray = qBlue(pixelA); break;
    case ChannelMask::Alpha: baseGray = qAlpha(pixelA); break;
    }
    const int bright = qBound(48, baseGray / 2 + 96, 232);
    return qRgba(bright, bright, bright, 255);
}

QImage allocateBoundedPreview(int fullW, int fullH)
{
    if (fullW <= 0 || fullH <= 0) {
        return QImage();
    }
    QSize scaled(fullW, fullH);
    scaled.scale(4096, 4096, Qt::KeepAspectRatio);
    scaled.setWidth(qMax(1, scaled.width()));
    scaled.setHeight(qMax(1, scaled.height()));
    QImage preview(scaled, QImage::Format_ARGB32_Premultiplied);
    if (!preview.isNull()) {
        preview.fill(0);
    }
    return preview;
}

void blitStripToBoundedPreview(const QImage& strip,
                               int stripY0,
                               int fullW,
                               int fullH,
                               QImage* preview)
{
    if (!preview || preview->isNull() || strip.isNull()
        || fullW <= 0 || fullH <= 0 || strip.height() <= 0 || strip.width() <= 0) {
        return;
    }
    const int pw = preview->width();
    const int ph = preview->height();
    const int stripY1 = stripY0 + strip.height();
    const int pyStart = qBound(0, static_cast<int>((static_cast<qint64>(stripY0) * ph) / fullH), ph);
    const int pyEnd = qBound(0, static_cast<int>((static_cast<qint64>(stripY1) * ph + fullH - 1) / fullH), ph);
    const int maxSrcX = strip.width() - 1;
    for (int py = pyStart; py < pyEnd; ++py) {
        const int srcY = static_cast<int>((static_cast<qint64>(py) * fullH) / ph);
        if (srcY < stripY0 || srcY >= stripY1) {
            continue;
        }
        const QRgb* srcRow = reinterpret_cast<const QRgb*>(strip.constScanLine(srcY - stripY0));
        QRgb* dstRow = reinterpret_cast<QRgb*>(preview->scanLine(py));
        for (int px = 0; px < pw; ++px) {
            const int srcX = qMin(maxSrcX, static_cast<int>((static_cast<qint64>(px) * fullW) / pw));
            dstRow[px] = qPremultiply(srcRow[srcX]);
        }
    }
}

} // namespace detail
} // namespace imagecompare
