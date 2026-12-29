#include "imagecomparer.h"
#include "imagecomparer_internal.h"

#include "atomicdocumentwriter.h"
#include "imagecolordiff.h"
#include "i18n.h"

#include <QIODevice>
#include <QImageReader>
#include <QVector>

namespace imagecompare {

using detail::compareSinglePage;

ImageCompareOptions::ImageCompareOptions()
    : channelTolerance(0),
      includeAlpha(true),
      createDifferenceImage(true),
      ignoreColorEnabled(false),
      ignoreColor(qRgba(255, 0, 255, 255)),
      ignoreTolerance(0),
      offsetX(0),
      offsetY(0),
      diffMode(DiffMode::Highlight),
      channelMask(ChannelMask::AllRgba),
      perceptualTolerance(false),
      leftRotationDeg(0),
      rightRotationDeg(0),
      leftFlipH(false),
      leftFlipV(false),
      rightFlipH(false),
      rightFlipV(false)
{
}

PixelSample::PixelSample()
    : x(-1),
      y(-1),
      hasA(false),
      hasB(false),
      colorA(0),
      colorB(0),
      diffR(0),
      diffG(0),
      diffB(0),
      diffA(0),
      maxDiff(0),
      ignored(false),
      different(false)
{
}

ImageProgress::ImageProgress()
    : rowsTotal(0),
      rowsProcessed(0)
{
}

ImageCompareResult::ImageCompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      sameDimensions(false),
      widthA(0),
      heightA(0),
      widthB(0),
      heightB(0),
      totalPixels(0),
      differingPixels(0),
      ignoredPixels(0),
      maxChannelDifference(0),
      differenceRegionBlockWidth(0),
      regionHeight(0)
{
}

QImage applySideTransform(const QImage& image,
                          int rotationDeg,
                          bool flipH,
                          bool flipV)
{
    if (image.isNull()) {
        return image;
    }
    const int rot = ((rotationDeg % 360) + 360) % 360;
    if (!flipH && !flipV && rot == 0) {
        return image;
    }
    const QImage src = image.format() == QImage::Format_ARGB32
        ? image
        : image.convertToFormat(QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    const bool swapWH = (rot == 90 || rot == 270);
    QImage out(swapWH ? h : w, swapWH ? w : h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        const QRgb* srcRow = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        const int fy = flipV ? (h - 1 - y) : y;
        for (int x = 0; x < w; ++x) {
            const int fx = flipH ? (w - 1 - x) : x;
            int dx = fx;
            int dy = fy;
            if (rot == 90) {
                dx = h - 1 - fy;
                dy = fx;
            } else if (rot == 180) {
                dx = w - 1 - fx;
                dy = h - 1 - fy;
            } else if (rot == 270) {
                dx = fy;
                dy = w - 1 - fx;
            }
            reinterpret_cast<QRgb*>(out.scanLine(dy))[dx] = srcRow[x];
        }
    }
    return out;
}

ImageCompareResult compareImages(const QString& pathA,
                                 const QString& pathB,
                                 const ImageCompareOptions& options,
                                 CancelCallback shouldCancel,
                                 ProgressCallback onProgress)
{
    ImageCompareResult result;
    if (options.channelTolerance < 0 || options.channelTolerance > 255) {
        result.error = i18n::tr("图像通道容差必须在 0 到 255 之间。");
        return result;
    }
    if (options.ignoreTolerance < 0 || options.ignoreTolerance > 255) {
        result.error = i18n::tr("忽略色通道容差必须在 0 到 255 之间。");
        return result;
    }
    const int leftRot = ((options.leftRotationDeg % 360) + 360) % 360;
    const int rightRot = ((options.rightRotationDeg % 360) + 360) % 360;
    if ((leftRot % 90) != 0 || (rightRot % 90) != 0) {
        result.error = i18n::tr("单侧旋转角度必须为 0°、90°、180° 或 270°。");
        return result;
    }

    QImageReader countProbeA(pathA);
    QImageReader countProbeB(pathB);
    const int pageCountA = qMax(1, countProbeA.imageCount());
    const int pageCountB = qMax(1, countProbeB.imageCount());
    QImageReader probeA(pathA);
    QImageReader probeB(pathB);
    probeA.setAutoTransform(true);
    probeB.setAutoTransform(true);
    const QSize probeSizeA = probeA.size();
    const QSize probeSizeB = probeB.size();
    if (!probeSizeA.isValid()) {
        result.error = i18n::tr("无法读取左侧图像尺寸：") + probeA.errorString();
        return result;
    }
    if (!probeSizeB.isValid()) {
        result.error = i18n::tr("无法读取右侧图像尺寸：") + probeB.errorString();
        return result;
    }
    const int maxPages = qMin(256, qMax(pageCountA, pageCountB));
    if (maxPages <= 1) {
        return compareSinglePage(pathA, pathB, 0, 1, 1, options,
                                 options.createDifferenceImage, shouldCancel, onProgress);
    }

    if (QImageReader::allocationLimit() > 0 && QImageReader::allocationLimit() < 512) {
        QImageReader::setAllocationLimit(512);
    }
    QImageReader seqReaderA(pathA);
    QImageReader seqReaderB(pathB);
    seqReaderA.setAutoTransform(true);
    seqReaderB.setAutoTransform(true);
    // Populate QTiffHandler's directory count at device offset 0 BEFORE read()
    // so subsequent jumpToImage(p) never re-opens libtiff from a mid-strip offset.
    (void)seqReaderA.imageCount();
    (void)seqReaderB.imageCount();
    const quint64 estPixA = quint64(probeSizeA.width()) * quint64(probeSizeA.height());
    const quint64 estPixB = quint64(probeSizeB.width()) * quint64(probeSizeB.height());
    const bool useSeqStream = estPixA <= 64ull * 1024ull * 1024ull
        && estPixB <= 64ull * 1024ull * 1024ull;

    QVector<int> diffPages;
    ImageCompareResult firstDiffResult;
    bool haveFirstDiff = false;
    ImageCompareResult page0Result;
    const int requestedPage = (options.pageIndex >= 0 && options.pageIndex < maxPages)
        ? options.pageIndex : -1;
    ImageCompareResult requestedResult;
    bool haveRequested = false;

    const QByteArray fmtA = seqReaderA.format().toLower();
    const QByteArray fmtB = seqReaderB.format().toLower();
    const bool seqAdvanceA = (fmtA == "gif" || fmtA == "webp");
    const bool seqAdvanceB = (fmtB == "gif" || fmtB == "webp");

    for (int p = 0; p < maxPages; ++p) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        QImage frameA;
        QImage frameB;
        if (useSeqStream) {
            if (p < pageCountA) {
                if (p > 0 && !seqAdvanceA) seqReaderA.jumpToImage(p);
                frameA = seqReaderA.read();
                if (frameA.isNull()) {
                    result.error = i18n::tr("无法读取左侧图像第 %1 页：").arg(p + 1) + seqReaderA.errorString();
                    return result;
                }
            }
            if (p < pageCountB) {
                if (p > 0 && !seqAdvanceB) seqReaderB.jumpToImage(p);
                frameB = seqReaderB.read();
                if (frameB.isNull()) {
                    result.error = i18n::tr("无法读取右侧图像第 %1 页：").arg(p + 1) + seqReaderB.errorString();
                    return result;
                }
            }
        }
        const bool wantDiffImgNow = options.createDifferenceImage
            && ((requestedPage >= 0 && p == requestedPage)
                || (requestedPage < 0 && !haveFirstDiff));
        ImageCompareResult pageRes = compareSinglePage(
            pathA, pathB, p, pageCountA, pageCountB, options,
            wantDiffImgNow, shouldCancel,
            (requestedPage == p) ? onProgress : ProgressCallback(),
            useSeqStream ? &frameA : nullptr,
            useSeqStream ? &frameB : nullptr);
        if (pageRes.canceled) {
            result.canceled = true;
            return result;
        }
        if (!pageRes.ok) {
            return pageRes;
        }
        if (p == 0) {
            page0Result = pageRes;
        }
        if (requestedPage == p) {
            requestedResult = pageRes;
            haveRequested = true;
        }
        if (!pageRes.equal) {
            diffPages.append(p);
            if (!haveFirstDiff) {
                firstDiffResult = pageRes;
                haveFirstDiff = true;
            }
        }
    }

    const int focusPage = requestedPage >= 0
        ? requestedPage
        : (haveFirstDiff ? diffPages.first() : 0);
    if (haveRequested) {
        result = requestedResult;
    } else if (haveFirstDiff) {
        result = firstDiffResult;
    } else {
        result = page0Result;
    }
    result.pageCountA = pageCountA;
    result.pageCountB = pageCountB;
    result.comparedPageIndex = focusPage;
    result.differingPages = diffPages;
    result.differingPageCount = diffPages.size();
    result.equal = (diffPages.isEmpty() && pageCountA == pageCountB && result.differingPixels == 0);
    result.ok = true;
    return result;
}

PixelSample samplePixel(const QImage& left,
                        const QImage& right,
                        int x,
                        int y,
                        const ImageCompareOptions& options)
{
    PixelSample sample;
    sample.x = x;
    sample.y = y;
    sample.hasA = !left.isNull() && x >= 0 && y >= 0 && x < left.width() && y < left.height();
    const int bx = x - options.offsetX;
    const int by = y - options.offsetY;
    sample.hasB = !right.isNull() && bx >= 0 && by >= 0 && bx < right.width() && by < right.height();
    if (!sample.hasA && !sample.hasB) {
        return sample;
    }
    if (sample.hasA) {
        sample.colorA = left.pixel(x, y);
    }
    if (sample.hasB) {
        sample.colorB = right.pixel(bx, by);
    }
    sample.ignored = options.ignoreColorEnabled
        && ((sample.hasA && detail::matchesIgnoreColor(sample.colorA, options))
            || (sample.hasB && detail::matchesIgnoreColor(sample.colorB, options)));
    const detail::PixelDiffEval eval = detail::evaluatePixelDiff(
        sample.colorA, sample.colorB, sample.hasA, sample.hasB, options,
        sample.hasA ? &left : nullptr, sample.hasB ? &right : nullptr,
        x, y, bx, by);
    if (sample.hasA && sample.hasB) {
        const bool transparentZero = options.includeAlpha
            && options.channelMask == ChannelMask::AllRgba
            && (qAlpha(sample.colorA) == 0 || qAlpha(sample.colorB) == 0);
        sample.diffR = transparentZero ? 0 : qAbs(qRed(sample.colorA) - qRed(sample.colorB));
        sample.diffG = transparentZero ? 0 : qAbs(qGreen(sample.colorA) - qGreen(sample.colorB));
        sample.diffB = transparentZero ? 0 : qAbs(qBlue(sample.colorA) - qBlue(sample.colorB));
        sample.diffA = qAbs(qAlpha(sample.colorA) - qAlpha(sample.colorB));
    } else {
        sample.diffR = 255;
        sample.diffG = 255;
        sample.diffB = 255;
        sample.diffA = (options.includeAlpha || options.channelMask == ChannelMask::Alpha) ? 255 : 0;
    }
    sample.maxDiff = eval.metricDiff;
    sample.different = !sample.ignored && eval.exceedsTolerance;
    return sample;
}

bool saveDifferenceImage(const QString& path,
                         const QImage& image,
                         QString* error)
{
    if (path.trimmed().isEmpty() || image.isNull()) {
        if (error) {
            *error = i18n::tr("差异图或保存路径无效。");
        }
        return false;
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&image](QIODevice& output, QString* streamErr) {
            if (!image.save(&output, "PNG")) {
                if (streamErr) {
                    *streamErr = i18n::tr("PNG 图像编码失败。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) {
            *error = i18n::tr("无法保存 PNG 差异图：") + writeErr;
        }
        return false;
    }
    return true;
}

} // namespace imagecompare
